#include "recipe.hpp"
#include "fir.hpp"
#include "../extract/zip_reader.hpp"
#include "../runtime/audio_mixer.hpp"
#include "../third_party/stb_image.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace bb::setup {
namespace {

constexpr char recipeId[] = "3f11d2459b3287b1fc020b76887660fea3efcacd";
using Pcm = std::span<const int16_t>;

struct Reader {
    View data;
    View take(size_t count) {
        if (count > data.size()) throw std::runtime_error("Incomplete HD sound recipe");
        auto block = data.first(count);
        data = data.subspan(count);
        return block;
    }
    template<class T> T little() {
        T result = 0;
        size_t shift = 0;
        for (auto b : take(sizeof(T))) {
            result |= T(b) << shift;
            shift += 8;
        }
        return result;
    }
    std::string digest() {
        constexpr char digits[] = "0123456789abcdef";
        std::string hex;
        for (auto b : take(20)) {
            hex += digits[b >> 4];
            hex += digits[b & 15];
        }
        return hex;
    }
};

void put16(Bytes& out, int sample) {
    if (sample < -32768 || sample > 32767) throw std::runtime_error("Invalid HD audio level");
    out.push_back(uint8_t(sample));
    out.push_back(uint8_t(uint16_t(sample) >> 8));
}

Bytes header(uint32_t frames) {
    Bytes out;
    out.reserve(44 + frames * 2);
    auto tag = [&](const char* t) { out.insert(out.end(), t, t+4); };
    auto u32 = [&](uint32_t n) {
        for (int i = 0; i < 4; ++i) out.push_back(uint8_t(n >> (8*i)));
    };
    tag("RIFF"); u32(frames * 2 + 36); tag("WAVE"); tag("fmt "); u32(16);
    put16(out, 1); put16(out, 1); u32(44100); u32(88200);
    put16(out, 2); put16(out, 16); tag("data"); u32(frames * 2);
    return out;
}

int index(int i, int n) {
    return i < 0 ? i + n : i >= n ? i - n : i;
}

// Two residuals per source sample. Stable bucket order depends on the actual
// decoded sample pair. The two byte planes are compressed as a single stream.
void effect(Pcm x, bool loop, View body, Bytes& out) {
    const int n = int(x.size());
    const int frames = n * 2;
    Bytes planes(frames * 2);
    if (stbi_zlib_decode_buffer(reinterpret_cast<char*>(planes.data()), int(planes.size()),
                                reinterpret_cast<const char*>(body.data()), int(body.size()))
        != int(planes.size()))
        throw std::runtime_error("Invalid HD correction data");

    auto original = [&](int i) -> int {
        if (i >= 0 && i < n) return x[i];
        return loop ? x[index(i, n)] : 0;
    };
    auto bucket = [&](int i) {
        return uint16_t(x[i]) ^ std::rotl(uint16_t(original(i-1)), 7);
    };
    std::vector<int> cursor(65536);
    for (int i = 0; i < n; ++i) cursor[bucket(i)] += 2;
    int start = 0;
    for (int& count : cursor) {
        int next = start + count;
        count = start;
        start = next;
    }
    auto residual = [&](int i) {
        int z = planes[i] | (int(planes[i + frames]) << 8);
        return (z >> 1) ^ -(z & 1);
    };

    // Fixed-point interpolation keeps all correction predictors bit-exact.
    int64_t k[41];
    for (int i = 0; i <= 40; ++i) k[i] = std::llround(fir::doubleRate[i] * (1 << 30));
    auto round30 = [](int64_t v) { return int((v + (1 << 29)) >> 30); };
    for (int i = 0; i < n; ++i) {
        int& pos = cursor[bucket(i)];
        int64_t odd = 0;
        for (int j = -9; j <= 10; ++j) odd += original(i+j) * k[21 - 2*j];
        put16(out, round30(x[i] * k[20]) + residual(pos++));
        put16(out, round30(odd) + residual(pos++));
    }
}

// 4x intersample peak check, 0.8 ms lookahead and 5 ms release. Only smooth
// when needed and wrap the gain envelope at the boundary of a looping sound.
void limitLoop(std::vector<double>& y) {
    constexpr double ceiling = 0.9440608762859234; // -0.5 dB
    constexpr double release = 0.9954751208601006;
    constexpr double cap = 0.9828788730000322;
    const int n = int(y.size());
    std::vector<double> required(n, 1.0);
    bool needsLimit = false;
    for (int i = 0; i < n; ++i) {
        double peak = 0;
        for (int phase = 0; phase < 4; ++phase) {
            double v = 0;
            for (int j = phase ? -9 : -10; j <= 10; ++j) {
                if (i+j >= 0 && i+j < n) v += y[i+j] * fir::truePeak[40+phase-4*j];
            }
            peak = std::max(peak, std::abs(v));
        }
        if (peak > ceiling) {
            required[i] = ceiling / peak;
            needsLimit = true;
        }
    }
    if (!needsLimit) return;
    std::vector<double> env(n, 1.0);
    for (int i = 0; i < n; ++i)
        for (int j = -35; j <= 35; ++j)
            env[i] = std::min(env[i], required[index(i+j, n)]);
    auto smoothed = env;
    for (int i = 1; i < n; ++i)
        if (smoothed[i] > smoothed[i-1])
            smoothed[i] = release * smoothed[i-1] + (1.0-release) * smoothed[i];
    for (int i = 0; i < n; ++i) {
        double gain = 0;
        for (int j = -17; j <= 17; ++j)
            gain += smoothed[index(i+j, n)] * fir::smooth[17+j];
        y[i] = std::clamp(y[i] * std::min(gain, env[i]), -cap, cap);
    }
}

// Music records contain only two dither positions and a stream increment.
// All musical samples come from the local cast, including across loop seams.
void music(Pcm x, View body, Bytes& out) {
    if (body.size() != 48) throw std::runtime_error("Invalid loop parameters");
    const int n = int(x.size());
    std::vector<double> y(n*2);
    for (int i = 0; i < n; ++i)
        for (int phase = 0; phase < 2; ++phase)
            for (int j = phase ? -9 : -10; j <= 10; ++j)
                y[i*2+phase] += (x[index(i+j, n)] / 32768.0) * fir::doubleRate[20+phase-2*j];
    limitLoop(y);

    using State = __uint128_t;
    Reader params{body};
    State a = params.little<State>(), b = params.little<State>();
    const State increment = params.little<State>();
    auto uniform = [&](State& state) {
        // PCG XSL RR 128/64, matching the offline master's triangular dither.
        constexpr State factor = (State(0x2360ed051fc65da4ULL) << 64) | 0x4385df649fccf645ULL;
        state = state * factor + increment;
        auto word = std::rotr(uint64_t(state >> 64) ^ uint64_t(state), int(state >> 122));
        return double(word >> 11) * 0x1p-53;
    };
    for (double sample : y) {
        double dither = uniform(a) - uniform(b);
        if (std::abs(sample) <= 1.e-6) dither = 0;
        put16(out, int(std::nearbyint(sample * 32768.0 + dither)));
    }
}

} // namespace

void buildSounds(const GameData& game, const fs::path& output, const Progress& progress) {
    static_assert(std::endian::native == std::endian::little);
    auto bytes = readFile(executableDirectory() / "recipes" / "hd-v1.obr", 5 * 1024 * 1024);
    if (computeSha1Hex(bytes.data(), bytes.size()) != recipeId)
        throw std::runtime_error("Wrong HD sound recipe. Restore recipes/hd-v1.obr from this build.");
    Reader in{bytes};
    if (std::memcmp(in.take(8).data(), "OBBHD1\r\n", 8)) throw std::runtime_error("Bad recipe header");
    std::string manifest = "OBB-SOUNDS-1 " + game.contentSha1 + "\n";
    int count = 0, loops = 0;
    for (const auto& cast : game.castLibs) {
        for (const auto& [id, m] : cast.members) {
            if (!m || !m->sound) continue;
            const auto& s = *m->sound;
            s.ensureDecoded();
            const auto frames = AudioMixer::playbackFrames(s);
            auto key = std::to_string(m->castLib) + "-" + std::to_string(id);
            if (in.little<uint16_t>() != m->castLib || in.little<uint16_t>() != id ||
                s.sampleRate != 22050 || frames < 36 || frames > 1000000 || frames > s.pcm.size() ||
                in.little<uint32_t>() != frames * 2)
                throw std::runtime_error("Unexpected original sound " + key);
            Pcm x(s.pcm.data(), frames);
            if (in.digest() != computeSha1Hex(reinterpret_cast<const uint8_t*>(x.data()), x.size_bytes()))
                throw std::runtime_error("Original sound differs for " + key);
            const auto target = in.digest();
            const auto data = in.take(in.little<uint32_t>());
            Bytes wav = header(uint32_t(frames * 2));
            if (m->name.starts_with("music_") && s.loop) {
                music(x, data, wav);
                ++loops;
            } else if (m->name.starts_with("sfx_")) {
                effect(x, s.loop, data, wav);
            } else {
                throw std::runtime_error("Unknown sound class for " + key);
            }
            if (target != computeSha1Hex(wav.data(), wav.size()))
                throw std::runtime_error("Rebuilt audio differs for " + key);
            writeFile(output / (key + ".wav"), wav);
            manifest += std::to_string(m->castLib) + " " + std::to_string(id) + "\n";
            progress(30 + (++count * 60 / 135));
        }
    }
    if (!in.data.empty() || count != 135 || loops != 7)
        throw std::runtime_error("Incomplete sound set");
    writeText(output / "sounds.txt", manifest);
}

} // namespace bb::setup
