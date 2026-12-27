#include "enhancements.hpp"
#include "audio_mixer.hpp"
#include "../third_party/stb_image.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>

namespace bb {
namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
constexpr size_t MiB = 1024 * 1024;

Bytes readBytes(const fs::path& file, size_t limit) {
    auto name = file.filename().string();
    if (!fs::is_regular_file(fs::symlink_status(file)))
        throw std::runtime_error("Missing pack file or unexpected link: " + name);
    auto n = fs::file_size(file);
    if (!n || n > limit) throw std::runtime_error("Invalid pack file size: " + name);
    Bytes data(static_cast<size_t>(n));
    std::ifstream f(file, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(data.data()), std::streamsize(n)) || f.peek() != EOF)
        throw std::runtime_error("Cannot read pack file: " + name);
    return data;
}

// Exact filenames come from the numeric cast/member pair, never from a path in a manifest.
template<class Load>
void readList(const GameData& game, const std::string& directory, bool texture, int& scale, Load load) {
    const fs::path root(std::u8string(directory.begin(), directory.end()));
    const std::string header = texture ? "OBB-TEXTURES-1" : "OBB-SOUNDS-1";
    const std::string name = texture ? "textures.txt" : "sounds.txt";
    const auto bytes = readBytes(root / name, MiB);
    std::istringstream manifest(std::string(bytes.begin(), bytes.end()));
    std::string line, tag, content, extra;
    std::getline(manifest, line);
    std::istringstream head(line);
    if (!(head >> tag >> content) || tag != header || content != game.contentSha1 ||
        (texture && (!(head >> scale) || scale < 2 || scale > 4)) || head >> extra)
        throw std::runtime_error("Wrong game identity, format or scale in " + name);

    std::set<std::pair<int,int>> seen;
    for (size_t lineNo = 2; std::getline(manifest, line); ++lineNo) {
        std::istringstream row(line);
        row >> std::ws;
        if (row.eof() || row.peek() == '#') continue;
        int cast = 0, id = 0;
        if (!(row >> cast >> id) || row >> extra || cast < 1 || id < 1 ||
            size_t(cast) > game.castLibs.size() || !seen.emplace(cast, id).second)
            throw std::runtime_error("Invalid or duplicate entry in " + name + " at line " + std::to_string(lineNo));
        const auto& members = game.castLibs[cast - 1].members;
        auto it = members.find(id);
        const auto key = std::to_string(cast) + "-" + std::to_string(id);
        if (it == members.end() || !it->second || it->second->castLib != cast || it->second->number != id ||
            (texture ? !it->second->bitmap : !it->second->sound))
            throw std::runtime_error("Unknown " + std::string(texture ? "bitmap " : "sound ") + key);
        load(*it->second, root / (key + (texture ? ".png" : ".wav")));
    }
    if (seen.empty()) throw std::runtime_error("No entries in " + name);
}

std::shared_ptr<HdTexture> readTexture(const fs::path& path, const BitmapData& bitmap, int scale, size_t& budget) {
    const auto data = readBytes(path, 64 * MiB);
    int w = 0, h = 0, channels = 0;
    // Only an 8-bit RGB or RGBA PNG. RGB inherits Director's matte/key rules.
    if (data.size() < 45 || std::memcmp(data.data(), "\x89PNG\r\n\x1a\n", 8) ||
        data[24] != 8 || (data[25] != 2 && data[25] != 6) ||
        !stbi_info_from_memory(data.data(), int(data.size()), &w, &h, &channels) ||
        w <= 0 || h <= 0 || w > 16384 || h > 16384 || size_t(w)*h > 16*MiB ||
        w != int64_t(bitmap.width)*scale || h != int64_t(bitmap.height)*scale ||
        size_t(w)*h*4 > budget)
        throw std::runtime_error("Invalid texture dimensions, format or pack limit: " + path.filename().string());
    budget -= size_t(w)*h*4;
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> src(
        stbi_load_from_memory(data.data(), int(data.size()), &w, &h, &channels, 4), stbi_image_free);
    if (!src) throw std::runtime_error("Invalid PNG: " + path.filename().string());
    auto result = std::make_shared<HdTexture>();
    result->width = w;
    result->height = h;
    result->explicitAlpha = channels == 4;
    result->pixels.resize(size_t(w)*h);
    const auto* p = src.get();
    for (auto& out : result->pixels) {
        out = (uint32_t(p[3]) << 24) | (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2];
        p += 4;
    }
    return result;
}

std::vector<int16_t> readSound(const fs::path& path, const SoundData& sound, size_t& budget) {
    sound.ensureDecoded();
    const auto frames = AudioMixer::playbackFrames(sound) * 2;
    constexpr unsigned rate = AudioMixer::kOutputRate;
    if (sound.sampleRate * int64_t(2) != rate || !frames || sound.pcm.size() != size_t(sound.sampleCount)
        || frames > 16*MiB || frames*2 > budget)
        throw std::runtime_error("Unsupported source sound or pack limit: " + path.filename().string());
    budget -= frames*2;
    const auto data = readBytes(path, frames*2 + MiB);
    auto le16 = [&](size_t i) { return unsigned(data[i]) | unsigned(data[i+1]) << 8; };
    auto le32 = [&](size_t i) { return le16(i) | le16(i+2) << 16; };
    auto tag = [&](size_t i, const char* name) { return std::memcmp(data.data()+i, name, 4)==0; };
    std::vector<int16_t> samples;
    bool fmt = false;
    bool ok = data.size() >= 44 && tag(0,"RIFF") && tag(8,"WAVE") && le32(4) == data.size()-8;
    for (size_t i=12; ok && i<data.size();) {
        if (data.size()-i < 8) { ok=false; break; }
        const size_t n = le32(i+4), block = n + (n&1);
        const size_t start = i+8;
        if (block > data.size()-start) { ok=false; break; }
        if (tag(i,"fmt ")) {
            ok = !fmt && n>=16 && le16(start)==1 && le16(start+2)==1 && le32(start+4)==rate &&
                 le32(start+8)==2*rate && le16(start+12)==2 && le16(start+14)==16;
            fmt = true;
        } else if (tag(i,"data")) {
            if (!fmt || !samples.empty() || n!=frames*2) { ok=false; break; }
            samples.resize(frames);
            for (size_t j=0; j<frames; ++j)
                samples[j] = std::bit_cast<int16_t>(uint16_t(le16(start+2*j)));
        }
        i = start+block;
    }
    if (!ok || samples.empty())
        throw std::runtime_error("Expected 44100 Hz mono PCM16 WAV, " + std::to_string(frames) +
                                 " frames: " + path.filename().string());
    return samples;
}
} // namespace

bool loadEnhancements(GameData& game, const EnhancementOptions& opts, std::string& error) {
    error.clear();
    if (opts.textures.empty() && opts.sounds.empty()) return true;
    try {
        int scale = 1;
        size_t textureBudget = 1024*MiB;
        size_t soundBudget = 128*MiB;
        std::vector<std::pair<BitmapData*,std::shared_ptr<HdTexture>>> textures;
        std::vector<std::pair<SoundData*,std::vector<int16_t>>> sounds;
        if (!opts.textures.empty()) {
            readList(game, opts.textures, true, scale, [&](MemberData& m, const fs::path& path) {
                textures.emplace_back(m.bitmap.get(), readTexture(path, *m.bitmap, scale, textureBudget));
            });
            const auto w=game.score.stageWidth, h=game.score.stageHeight;
            if (w<=0 || h<=0 || w>16384/scale || h>16384/scale || size_t(w)*h*scale*scale>16*MiB)
                throw std::runtime_error("Unsupported HD stage dimensions");
        }
        if (!opts.sounds.empty()) {
            readList(game, opts.sounds, false, scale, [&](MemberData& m, const fs::path& path) {
                sounds.emplace_back(m.sound.get(), readSound(path, *m.sound, soundBudget));
            });
        }
        for (auto& [bmp, tex] : textures) bmp->texture = std::move(tex);
        for (auto& [sound, pcm] : sounds) sound->hdPcm = std::move(pcm);
        game.textureScale = scale;
        game.textureCount = textures.size();
        game.soundCount = sounds.size();
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

bool playerArguments(const std::vector<std::string>& args, std::string& gamePath,
                     EnhancementOptions& opts, std::string& error) {
    for (size_t i=0; i<args.size(); ++i) {
        const auto& arg = args[i];
        if (arg == "--hd") {
            opts.hd = true;
        } else if (arg == "--textures" || arg == "--sounds") {
            auto& dir = arg == "--textures" ? opts.textures : opts.sounds;
            if (!dir.empty() || ++i==args.size() || args[i].empty() || args[i].starts_with("--")) {
                error = "Expected one pack directory for " + arg;
                return false;
            }
            dir = args[i];
            if (arg == "--textures") opts.hd = true;
        } else if (!arg.starts_with("--") && gamePath.empty()) {
            gamePath = arg;
        } else {
            error = "Unexpected argument: " + arg;
            return false;
        }
    }
    return true;
}

void listAssets(const GameData& game, std::ostream& stream) {
    stream << "# contentSha1 " << game.contentSha1 << '\n';
    stream << "type\tcast\tmember\twidth\theight\tframes44100\tloop\tname\n";
    for (const auto& lib : game.castLibs) {
        for (const auto& [id, m] : lib.members) {
            if (!m || (!m->bitmap && !m->sound)) continue;
            const auto& bmp = m->bitmap;
            std::string name = m->name;
            std::replace_if(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c >= 127; }, '_');
            if (m->sound) m->sound->ensureDecoded();
            stream << (bmp ? "texture" : "sound") << '\t' << m->castLib << '\t' << id << '\t'
                   << (bmp ? bmp->width : 0) << '\t' << (bmp ? bmp->height : 0) << '\t'
                   << (m->sound && m->sound->sampleRate == 22050 ? 2*AudioMixer::playbackFrames(*m->sound) : 0)
                   << '\t' << (m->sound && m->sound->loop ? 1 : 0) << '\t' << name << '\n';
        }
    }
}

} // namespace bb
