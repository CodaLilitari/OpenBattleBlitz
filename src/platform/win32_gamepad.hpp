#pragma once

#include "live_input.hpp"
#include <windows.h>
#include <xinput.h>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace bb {

using XInputRead = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

struct XInputSample {
    DWORD slot = XUSER_MAX_COUNT;
    GamepadState pad;
    bool connected() const { return slot != XUSER_MAX_COUNT; }
};

// Retain the selected slot through idle periods and pick another on unplug.
class XInputDevice {
public:
    XInputSample read(XInputRead getState) {
        XINPUT_STATE st{};
        if (slot_ == XUSER_MAX_COUNT || getState(slot_, &st) != ERROR_SUCCESS) {
            const DWORD previous = slot_;
            slot_ = XUSER_MAX_COUNT;
            for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
                if (i != previous && getState(i, &st) == ERROR_SUCCESS) {
                    slot_ = i;
                    break;
                }
            }
            if (slot_ == XUSER_MAX_COUNT) return {};
        }
        const WORD b = st.Gamepad.wButtons;
        return {slot_, GamepadState{
            .horizontal = st.Gamepad.sThumbLX,
            .vertical = -int(st.Gamepad.sThumbLY),
            .left = bool(b & XINPUT_GAMEPAD_DPAD_LEFT),
            .right = bool(b & XINPUT_GAMEPAD_DPAD_RIGHT),
            .up = bool(b & XINPUT_GAMEPAD_DPAD_UP),
            .down = bool(b & XINPUT_GAMEPAD_DPAD_DOWN),
            .shoulder = bool(b & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER)),
            .punch = bool(b & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_X)),
            .kick = bool(b & (XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_Y)),
            .pause = bool(b & XINPUT_GAMEPAD_START),
            .back = bool(b & XINPUT_GAMEPAD_BACK),
            .menu = bool(b & XINPUT_GAMEPAD_RIGHT_THUMB)
        }};
    }
private:
    DWORD slot_ = XUSER_MAX_COUNT;
};

// Retain both edges of a tap even when no frame can consume it immediately.
class XInputQueue {
public:
    void push(XInputSample sample, double ms) {
        if (prior_.connected() && sample.slot != prior_.slot)
            changes_.push_back({{}, ms});
        if (sample.connected() && (sample.slot != prior_.slot || sample.pad.pressed() != prior_.pad.pressed()))
            changes_.push_back({sample.pad, ms});
        prior_ = sample;
    }
    bool drain(LiveInput& input, double throughMs) {
        while (!changes_.empty() && changes_.front().ms <= throughMs) {
            auto& ev = changes_.front();
            ev.pad.apply(input, ev.ms);
            changes_.pop_front();
        }
        return prior_.connected();
    }
private:
    struct Change { GamepadState pad; double ms; };
    XInputSample prior_;
    std::deque<Change> changes_;
};

// XInput has no event queue. Sample it independently of rendering and decoding.
// Only the game thread touches LiveInput or the Director engine.
class XInputSampler {
public:
    static constexpr int sampleMs = 4;
    void start(XInputRead read, double (*now)()) {
        if (!read || worker_.joinable()) return;
        worker_ = std::thread([this, read, now] {
            // A normal timed wait can round 4 ms up to the Windows timer
            // quantum. Use a one-shot high-resolution timer when supported.
            // Older systems reject the flag and use the interruptible wait.
            constexpr DWORD highResolution = 0x00000002; // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
            HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, highResolution,
                                                  TIMER_MODIFY_STATE | SYNCHRONIZE);
            XInputDevice device;
            std::unique_lock lock(mutex_);
            while (!done_) {
                wake_.wait(lock, [this] { return done_ || focused_; });
                if (done_) break;
                const auto before = generation_;
                lock.unlock();
                auto sample = device.read(read);
                lock.lock();
                if (done_ || before != generation_) continue;
                pending_.push(sample, now());
                if (timer && sample.connected()) {
                    LARGE_INTEGER due{};
                    due.QuadPart = -10000LL * sampleMs; // relative 100 ns units
                    if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
                        lock.unlock();
                        const DWORD result = WaitForSingleObject(timer, 50);
                        lock.lock();
                        if (result == WAIT_OBJECT_0) continue;
                    }
                    CloseHandle(timer);
                    timer = nullptr;
                }
                auto delay = std::chrono::milliseconds(sample.connected() ? sampleMs : 500);
                wake_.wait_for(lock, delay, [&] { return done_ || before != generation_; });
            }
            if (timer) CloseHandle(timer);
        });
    }
    void focus(bool active) {
        std::lock_guard lock(mutex_);
        // Ignore an in-flight read from a prior focus or a previous game.
        ++generation_;
        focused_ = active;
        pending_ = {};
        wake_.notify_one();
    }
    bool drain(LiveInput& input, double throughMs) {
        std::lock_guard lock(mutex_);
        return pending_.drain(input, throughMs);
    }
    ~XInputSampler() {
        {
            std::lock_guard lock(mutex_);
            done_ = true;
            wake_.notify_one();
        }
        if (worker_.joinable()) worker_.join();
    }
private:
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool done_ = false, focused_ = false;
    unsigned generation_ = 0;
    XInputQueue pending_;
};

} // namespace bb
