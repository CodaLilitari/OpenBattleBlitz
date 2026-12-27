#include "audio_mixer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace bb {
namespace {

// DirectSound requests from the original Projector use whole decibels,
// rounded toward greater attenuation. Keep the 0..255 value visible to
// Lingo. Precompute the linear multipliers outside the audio callback.
const auto volumeGain = [] {
    std::array<double, 256> gains{}; // volume zero is silence
    for (size_t i = 1; i < gains.size(); ++i) {
        const double db = std::floor(20.0 * std::log10(double(i) / 255.0));
        gains[i] = std::pow(10.0, db / 20.0);
    }
    return gains;
}();

} // namespace

// The Projector repeats at a whole-millisecond duration, rounded to the
// nearest output frame, then advanced to a complete source sample. Keeping
// every decoded tail sample makes the next repetition drift later each time.
// See docs/verification.md for measured periods and limits of this model.
size_t AudioMixer::playbackFrames(const SoundData& sound) {
    const auto full = sound.pcm.size();
    if (!sound.loop || sound.sampleRate <= 0 || sound.sampleCount <= 0) return full;
    constexpr int64_t rate = AudioMixer::kOutputRate;
    const int64_t ms = int64_t(sound.sampleCount) * 1000 / sound.sampleRate;
    if (!ms) return full;
    const int64_t frames = (ms * rate + 500) / 1000;
    const auto samples = size_t((frames * sound.sampleRate + rate - 1) / rate);
    return std::min(samples, full);
}

AudioMixer::AudioMixer() {
    reset();
}

void AudioMixer::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    hdWeight_ = isEnhanced() ? kSwitchFrames : 0;
    for (int i = 0; i <= kChannels; ++i) {
        ch_[i] = Channel{};
    }
}

void AudioMixer::setVirtualClock(bool enabled, double nowMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (enabled && !virtualMode_) {
        // A live device can disappear mid-effect. Carry the mixer position
        // over to the game clock so sound().isBusy keeps its meaning.
        for (int i = 1; i <= kChannels; ++i) {
            auto& c = ch_[i];
            if (!c.playing || !c.sound) continue;
            const double remaining = std::max(0.0, double(c.sound->pcm.size()) - c.samplePos);
            const int rate = c.sound->sampleRate > 0 ? c.sound->sampleRate : 22050;
            c.virtualBusyUntilMs = c.loop ? std::numeric_limits<double>::infinity()
                                          : nowMs + remaining * 1000.0 / rate;
        }
    }
    virtualMode_ = enabled;
    virtualNowMs_ = nowMs;
}

void AudioMixer::updateVirtualClock(double nowMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    virtualNowMs_ = nowMs;
}

void AudioMixer::setMuted(bool muted) {
    muted_.store(muted, std::memory_order_relaxed);
}

void AudioMixer::setEnhanced(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    enhanced_.store(enabled, std::memory_order_relaxed);
    // Crossfade in place only when switching a playing sample. A new game
    // or a silent mixer can take the selected source immediately.
    if (!virtualMode_ && !isMuted()) {
        for (const auto& c : ch_)
            if (c.playing && c.sound && !c.sound->hdPcm.empty()) return;
    }
    hdWeight_ = enabled ? kSwitchFrames : 0;
}

void AudioMixer::play(int channel, std::shared_ptr<MemberData> member) {
    if (channel < 1 || channel > kChannels) return;
    // Decode outside the audio lock when not in virtual mode so audio thread never stalls.
    if (!virtualMode_ && member && member->sound) {
        member->sound->ensureDecoded();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto& c = ch_[channel];
    c.playing = false;
    c.member.reset();
    c.sound.reset();
    c.samplePos = 0.0;
    c.virtualBusyUntilMs = 0.0;

    if (!member || member->type != MemberType::Sound || !member->sound) return;
    c.member = member;
    c.sound = member->sound;
    c.loop = member->sound->loop;

    if (virtualMode_) {
        if (c.loop) {
            c.virtualBusyUntilMs = std::numeric_limits<double>::infinity();
        } else {
            double durMs = (c.sound->sampleRate > 0 && c.sound->sampleCount > 0)
                               ? (double(c.sound->sampleCount) * 1000.0 / double(c.sound->sampleRate))
                               : 0.0;
            c.virtualBusyUntilMs = virtualNowMs_ + durMs;
        }
        c.playing = true;
    } else {
        c.frames = playbackFrames(*c.sound);
        c.playing = c.frames > 0;
    }
}

void AudioMixer::stop(int channel) {
    if (channel < 1 || channel > kChannels) return;
    std::lock_guard<std::mutex> lock(mutex_);
    auto& c = ch_[channel];
    c.playing = false;
    c.member.reset();
    c.sound.reset();
    c.samplePos = 0.0;
    c.virtualBusyUntilMs = 0.0;
}

void AudioMixer::stopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 1; i <= kChannels; ++i) {
        ch_[i].playing = false;
        ch_[i].member.reset();
        ch_[i].sound.reset();
        ch_[i].samplePos = 0.0;
        ch_[i].virtualBusyUntilMs = 0.0;
    }
}

bool AudioMixer::isBusy(int channel) const {
    if (channel < 1 || channel > kChannels) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& c = ch_[channel];
    if (!c.playing) return false;
    if (virtualMode_) return virtualNowMs_ < c.virtualBusyUntilMs;
    return true;
}

int AudioMixer::getVolume(int channel) const {
    if (channel < 1 || channel > kChannels) return 0;
    std::lock_guard<std::mutex> lock(mutex_);
    return ch_[channel].volume;
}

void AudioMixer::setVolume(int channel, int vol) {
    if (channel < 1 || channel > kChannels) return;
    std::lock_guard<std::mutex> lock(mutex_);
    ch_[channel].volume = std::clamp(vol, 0, 255);
}

std::shared_ptr<MemberData> AudioMixer::getMember(int channel) const {
    if (channel < 1 || channel > kChannels) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    return ch_[channel].member;
}

void AudioMixer::mixStereoS16(int16_t* out, int numFrames) {
    if (muted_.load(std::memory_order_relaxed)) {
        std::fill(out, out + size_t(numFrames) * 2, int16_t(0));
        // Still advance playback positions so sounds finish naturally while muted!
        std::lock_guard<std::mutex> lock(mutex_);
        hdWeight_ = isEnhanced() ? kSwitchFrames : 0;
        for (int i = 1; i <= kChannels; ++i) {
            auto& c = ch_[i];
            if (!c.playing || !c.sound || c.sound->pcm.empty()) continue;
            double step = double(c.sound->sampleRate > 0 ? c.sound->sampleRate : 22050) / double(kOutputRate);
            c.samplePos += step * double(numFrames);
            double len = double(c.frames);
            if (c.samplePos >= len) {
                if (c.loop && len > 0.0) c.samplePos = std::fmod(c.samplePos, len);
                else { c.playing = false; c.samplePos = 0.0; }
            }
        }
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const int target = isEnhanced() ? kSwitchFrames : 0;
    for (int f = 0; f < numFrames; ++f) {
        if (hdWeight_ != target) hdWeight_ += target ? 1 : -1;
        int32_t acc = 0;
        for (int i = 1; i <= kChannels; ++i) {
            auto& c = ch_[i];
            if (!c.playing || !c.sound || c.sound->pcm.empty()) continue;
            const auto& pcm = c.sound->pcm;
            const size_t n = c.frames;
            const double step = double(c.sound->sampleRate > 0 ? c.sound->sampleRate : 22050) / double(kOutputRate);

            size_t idx0 = static_cast<size_t>(c.samplePos);
            if (idx0 >= n) {
                if (c.loop && n > 0) {
                    c.samplePos = std::fmod(c.samplePos, double(n));
                    idx0 = static_cast<size_t>(c.samplePos);
                } else {
                    c.playing = false;
                    continue;
                }
            }
            size_t idx1 = idx0 + 1;
            if (idx1 >= n) idx1 = c.loop ? 0 : (n - 1);
            double frac = c.samplePos - double(idx0);
            double sample = double(pcm[idx0]) + (double(pcm[idx1]) - double(pcm[idx0])) * frac;
            // All supported pack sources are 22.05 kHz. Keep the original half-sample
            // clock, loop, member and busy state even when switching partway through.
            if (hdWeight_ && !c.sound->hdPcm.empty()) {
                const size_t frame = size_t(c.samplePos * 2);
                if (frame < c.sound->hdPcm.size()) {
                    double hd = c.sound->hdPcm[frame];
                    sample = hdWeight_ == kSwitchFrames ? hd : sample + (hd-sample)*hdWeight_/kSwitchFrames;
                }
            }
            acc += static_cast<int32_t>(sample * volumeGain[c.volume]);

            c.samplePos += step;
            if (c.samplePos >= double(n)) {
                if (c.loop) c.samplePos -= double(n);
                else c.playing = false;
            }
        }
        int16_t clamped = static_cast<int16_t>(std::clamp(acc, -32768, 32767));
        out[size_t(f) * 2 + 0] = clamped;
        out[size_t(f) * 2 + 1] = clamped;
    }
}

} // namespace bb
