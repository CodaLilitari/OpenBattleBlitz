#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

#include "../extract/director_loader.hpp"

namespace bb {

class AudioMixer {
public:
    static constexpr int kChannels = 8; // channels 1..8 (index 0 unused)
    static constexpr int kOutputRate = 44100;

    AudioMixer();

    void reset();
    // In a synchronized match the game clock governs busy queries even
    // with an active audio device. Set this before starting playback.
    void setVirtualClock(bool enabled, double nowMs = 0.0, bool alsoPlay = false);
    void updateVirtualClock(double nowMs);
    void setMuted(bool muted);
    void suspend(bool on) { suspended_ = on; }
    void setMaster(int percent) { master_ = percent < 0 ? 0 : percent > 100 ? 100 : percent; }
    void setEnhanced(bool enabled);
    bool isEnhanced() const { return enhanced_.load(std::memory_order_relaxed); }
    static size_t playbackFrames(const SoundData& sound);
    bool isMuted() const { return muted_.load(std::memory_order_relaxed); }

    void play(int channel, std::shared_ptr<MemberData> member);
    void stop(int channel);
    void stopAll();
    bool isBusy(int channel) const;
    int getVolume(int channel) const;
    void setVolume(int channel, int vol);
    std::shared_ptr<MemberData> getMember(int channel) const;

    // Mixes numFrames stereo interleaved int16 samples at kOutputRate. Thread-safe.
    void mixStereoS16(int16_t* out, int numFrames);

private:
    struct Channel {
        std::shared_ptr<MemberData> member;
        std::shared_ptr<SoundData> sound;
        double samplePos = 0.0; // in source samples
        size_t frames = 0; // playable region, including Director's loop boundary
        int volume = 255;       // 0..255
        bool playing = false;
        bool loop = false;
        double virtualBusyUntilMs = 0.0;
    };

    mutable std::mutex mutex_;
    Channel ch_[kChannels + 1];
    bool virtualMode_ = false;
    bool timedPlayback_ = false;
    double virtualNowMs_ = 0.0;
    std::atomic<bool> muted_{false}, suspended_{false};
    std::atomic<int> master_{100};
    static constexpr int kSwitchFrames = kOutputRate / 200; // about 5 ms
    int hdWeight_ = kSwitchFrames;
    int peakCut_ = 0; // fractional reduction of the enhanced mix, Q16
    std::atomic<bool> enhanced_{true}; // only takes effect for an explicitly loaded sound pack
};

} // namespace bb
