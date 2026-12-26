#include "audio_mixer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bb {

AudioMixer::AudioMixer() {
    reset();
}

void AudioMixer::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i <= kChannels; ++i) {
        ch_[i] = Channel{};
    }
}

void AudioMixer::setVirtualClock(bool enabled, double nowMs) {
    std::lock_guard<std::mutex> lock(mutex_);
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
        if (!c.sound->pcm.empty()) {
            c.playing = true;
        }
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
        for (int i = 1; i <= kChannels; ++i) {
            auto& c = ch_[i];
            if (!c.playing || !c.sound || c.sound->pcm.empty()) continue;
            double step = double(c.sound->sampleRate > 0 ? c.sound->sampleRate : 22050) / double(kOutputRate);
            c.samplePos += step * double(numFrames);
            double len = double(c.sound->pcm.size());
            if (c.samplePos >= len) {
                if (c.loop && len > 0.0) c.samplePos = std::fmod(c.samplePos, len);
                else { c.playing = false; c.samplePos = 0.0; }
            }
        }
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    for (int f = 0; f < numFrames; ++f) {
        int32_t acc = 0;
        for (int i = 1; i <= kChannels; ++i) {
            auto& c = ch_[i];
            if (!c.playing || !c.sound || c.sound->pcm.empty()) continue;
            const auto& pcm = c.sound->pcm;
            const size_t n = pcm.size();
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
            acc += static_cast<int32_t>((sample * double(c.volume)) / 255.0);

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
