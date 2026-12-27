#pragma once

#include "../runtime/director_engine.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace bb {

// Tick one runs immediately. Later deadlines are fixed to the same wall-clock
// origin even when presenting a frame or decoding a sound delays the player.
class FrameSchedule {
public:
    explicit FrameSchedule(double originMs) : originMs_(originMs) {}

    void hold(int completed, double now) {
        originMs_ = now + DirectorEngine::kFrameMs - DirectorEngine::frameTimeMs(completed);
    }

    double deadline(int completed, double nowMs) {
        const double offset = DirectorEngine::frameTimeMs(completed);
        const double due = originMs_ + offset;
        // After a long suspension, resume with one tick and the held state.
        // Never simulate minutes of missed frames or discard a release.
        if (nowMs - due > 200.0 + DirectorEngine::kFrameMs) {
            originMs_ = nowMs - offset;
            return nowMs;
        }
        return due;
    }

private:
    double originMs_;
};

// Keep the event's wall time until the matching game tick. Keyboard and pad
// state are tracked separately so releasing one cannot release the other.
class LiveInput {
public:
    void keyboard(int code, bool down, double ms) { change(keys_, pad_, code, down, ms); }
    void controller(int code, bool down, double ms) { change(pad_, keys_, code, down, ms); }

    void release(double ms) {
        for (int code = 0; code < 256; ++code) {
            if (keys_[code] || pad_[code]) {
                keys_[code] = pad_[code] = false;
                append({ms, code, false, {}});
            }
        }
    }

    void mouse(MouseEvent::Type type, int x, int y, double ms) {
        append({ms, -1, false, {type, x, y}});
    }

    std::vector<KeyTransition> take(DirectorEngine& engine, double deadlineMs) {
        return take(engine, deadlineMs, [](int, bool, MouseEvent){ return false; });
    }

    template<class Filter>
    std::vector<KeyTransition> take(DirectorEngine& engine, double deadlineMs, Filter filter) {
        const int tick = engine.frameTickCount();
        const double start = DirectorEngine::frameTimeMs(tick);
        const double end = DirectorEngine::frameTimeMs(tick + 1);
        std::vector<KeyTransition> keys;
        auto next = pending_.begin();
        while (next != pending_.end() && next->ms <= deadlineMs) {
            const auto& ev = *next++;
            if (filter(ev.code, ev.down, ev.mouse)) continue;
            if (ev.code >= 0) {
                const double gameMs = std::clamp(end - (deadlineMs - ev.ms), start, end);
                keys.push_back({gameMs, ev.code, ev.down});
            } else if (ev.mouse.type == MouseEvent::Type::Move) {
                engine.setMousePos(ev.mouse.x, ev.mouse.y);
            } else {
                engine.queueMouseEvent(ev.mouse.type, ev.mouse.x, ev.mouse.y);
            }
        }
        pending_.erase(pending_.begin(), next);
        return keys;
    }

private:
    using State = std::array<bool, 256>;
    State keys_{}, pad_{};
    struct Event {
        double ms;
        int code;
        bool down;
        MouseEvent mouse;
    };
    std::vector<Event> pending_;

    void append(Event ev) {
        // A late platform message must not move a release ahead of its press.
        if (!pending_.empty()) ev.ms = std::max(ev.ms, pending_.back().ms);
        pending_.push_back(ev);
    }

    void change(State& source, const State& other, int code, bool down, double ms) {
        if (code < 0 || code >= 256 || source[code] == down) return;
        source[code] = down;
        if (!other[code]) append({ms, code, down, {}});
    }
};

// Adapters normalize the left stick to positive right and positive down.
// Publish the combined state, so releasing A while holding X keeps Punch held.
struct GamepadState {
    int horizontal = 0, vertical = 0;
    bool left = false, right = false, up = false, down = false, shoulder = false;
    bool punch = false, kick = false, pause = false, back = false, menu = false;

    std::array<bool, 9> pressed() const {
        constexpr int deadzone = 10000;
        return {left || horizontal < -deadzone, right || horizontal > deadzone,
                down || shoulder || vertical > deadzone, up || vertical < -deadzone,
                punch, kick, pause, back, menu};
    }

    void apply(LiveInput& input, double ms) const {
        constexpr std::array<int, 9> codes{123, 124, 125, 126, 6, 7, 35, 53, 240};
        const auto state = pressed();
        for (size_t i = 0; i < codes.size(); ++i) input.controller(codes[i], state[i], ms);
    }
};

} // namespace bb
