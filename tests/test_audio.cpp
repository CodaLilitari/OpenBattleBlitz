// Optional test with a local reference package. No device, playback or PCM files.
#include "extract/zip_reader.hpp"
#include "runtime/audio_mixer.hpp"
#include "runtime/enhancements.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

namespace {
using Id = std::pair<int, int>;

// Measured repeat periods in the original Projector's 44.1 kHz stream.
// These are observations, independent of the mixer's duration calculation.
// See docs/verification.md for the measurement method and its limitations.
const std::map<Id, size_t> periods = {
    {{8, 49}, 129258}, {{8, 50}, 250664}, {{8, 51}, 500006}, {{8, 52}, 192408}, {{8, 53}, 162774},
    {{8, 55}, 256442}, {{8, 56}, 1412348}, {{16, 143}, 16538}, {{18, 50}, 25314},
    {{19, 132}, 376924}, {{20, 166}, 477472},
    {{21, 123}, 264688}, {{22, 82}, 329736}, {{23, 67}, 384994}
};

// Compare the actual mixer to the selected source, including the last
// half-sample, chunk boundaries and the loop/release decision.
bool testRoute(const std::shared_ptr<bb::MemberData>& member, bool hd) {
    bb::AudioMixer mixer;
    mixer.setEnhanced(hd);
    mixer.play(1,member);
    const auto& s = *member->sound;
    const size_t n = bb::AudioMixer::playbackFrames(s);
    if (!n || (hd && s.hdPcm.size()!=2*n)) return false;
    int16_t block[2*503];
    for (size_t i=0; i<2*n;) {
        const size_t count=std::min<size_t>(503,2*n-i);
        if (!mixer.isBusy(1)) return false;
        mixer.mixStereoS16(block,int(count));
        for (size_t j=0; j<count; ++j) {
            const size_t k=(i+j)/2;
            const int a=s.pcm[k], b=s.pcm[k+1<n ? k+1 : s.loop ? 0 : k];
            const int expected=hd ? s.hdPcm[i+j] : ((i+j)%2 ? (a+b)/2 : a);
            if (block[2*j]!=expected || block[2*j+1]!=expected) return false;
        }
        i += count;
    }
    if (mixer.isBusy(1)!=s.loop) return false;
    mixer.mixStereoS16(block,1);
    const int first = hd ? s.hdPcm.front() : s.pcm.front();
    return block[0]==block[1] && block[0]==(s.loop ? first : 0);
}

bool testLoop(const std::shared_ptr<bb::MemberData>& member, size_t expected, bool hd) {
    bb::AudioMixer mixer;
    mixer.setEnhanced(hd);
    mixer.play(1, member);
    const size_t full = 2 * member->sound->pcm.size(); // 22.05 kHz -> 44.1 kHz
    const size_t frames = 2 * full + 1024;
    std::vector<int16_t> output(frames * 2);
    for (size_t pos = 0; pos < frames; pos += 512)
        mixer.mixStereoS16(output.data() + pos * 2, int(std::min<size_t>(512, frames - pos)));

    // Find the exact lag across both channels for an entire repetition.
    // Search a wider interval than the sub-millisecond tail of a region.
    size_t measured = 0;
    int matches = 0;
    for (size_t lag = full - 90; lag <= full + 2; ++lag) {
        if (std::equal(output.begin() + 2 * lag, output.end(), output.begin())) {
            measured = lag;
            ++matches;
        }
    }

    // Mute across a loop boundary and resume off the regular block boundary.
    mixer.play(1, member);
    mixer.setMuted(true);
    const int skip = int(full) + 137;
    std::vector<int16_t> section(skip * 2);
    mixer.mixStereoS16(section.data(), skip);
    bool silent = std::all_of(section.begin(), section.end(), [](int16_t x) { return !x; });
    mixer.setMuted(false);
    mixer.mixStereoS16(section.data(), skip);
    bool phase = std::equal(section.begin(), section.end(), output.begin() + 2 * skip);
    // Keep one CSV row per original loop when a replacement is supplied.
    if (!hd)
        std::printf("%d,%d,%zu,%zu,%zu,%d,%d,%d\n", member->castLib, member->number,
                    full, expected, measured, matches, int(silent), int(phase));
    return matches == 1 && measured == expected && silent && phase && mixer.isBusy(1);
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) {
        std::fprintf(stderr, "Usage: bb_audio_tests <original game ZIP or directory> [sound pack directory]\n");
        return 2;
    }
    bb::ZipArchive zip;
    bb::GameData game;
    std::string error;
    if (!bb::loadGamePackage(argv[1], zip, error) || !bb::loadGameData(zip, game, error) ||
        !game.referenceData) {
        std::fprintf(stderr, "Reference data required. %s\n", error.c_str());
        return 2;
    }

    if (argc == 3) {
        bb::EnhancementOptions opts;
        opts.sounds = argv[2];
        if (!bb::loadEnhancements(game,opts,error)) {
            std::fprintf(stderr, "Invalid sound pack: %s\n",error.c_str());
            return 2;
        }
    }
    int sounds = 0, loops = 0, failed = 0, routed = 0;
    auto pending = periods;
    std::puts("cast,member,fullFrames,projectorFramesOrZero,nativeFrames,matches,silent,phase");
    for (const auto& lib : game.castLibs) {
        for (const auto& [id, m] : lib.members) {
            if (!m->sound) continue;
            ++sounds;
            auto& s = *m->sound;
            s.ensureDecoded();
            if (s.pcm.empty() || s.pcm.size() != size_t(s.sampleCount) || s.sampleRate != 22050) {
                std::fprintf(stderr, "Unexpected decoded length or rate in %d.%d\n", m->castLib, id);
                ++failed;
                continue;
            }
            if (!testRoute(m,false) || (!s.hdPcm.empty() && !testRoute(m,true))) {
                std::fprintf(stderr, "Wrong output samples in %d.%d\n",m->castLib,id);
                ++failed;
            } else if (!s.hdPcm.empty()) {
                ++routed;
            }
            if (!s.loop) continue;
            ++loops;
            auto observed = pending.extract(Id{m->castLib, id});
            if (observed.empty() || s.pcm.size() < 128 || !testLoop(m, observed.mapped(), false) ||
                (!s.hdPcm.empty() && !testLoop(m, observed.mapped(), true))) {
                std::fprintf(stderr, "Loop check failed in %d.%d\n", m->castLib, id);
                ++failed;
            }
        }
    }
    std::fprintf(stderr, "Decoded %d, loops %d, Projector references %zu, missing %zu, failures %d\n",
                 sounds, loops, periods.size(), pending.size(), failed);
    std::fprintf(stderr, "Replacement routes %d/%zu\n",routed,game.soundCount);
    return failed || size_t(routed) != game.soundCount || sounds != 135 || loops != 14 || !pending.empty();
}
