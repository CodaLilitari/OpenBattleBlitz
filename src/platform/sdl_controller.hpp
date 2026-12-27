#pragma once

#include "live_input.hpp"
#include <SDL2/SDL.h>
#include <array>

namespace bb {

// Use the SDL event stream, not just a once-per-frame button snapshot. A tap
// can start and end while the renderer is busy presenting the previous frame.
class SdlController {
public:
    SdlController() = default;
    SdlController(const SdlController&) = delete;
    SdlController& operator=(const SdlController&) = delete;
    ~SdlController() { close(); }

    void close() {
        if (pad_) SDL_GameControllerClose(pad_);
        pad_ = nullptr;
        id_ = -1;
    }

    void handle(const SDL_Event& ev, LiveInput& input, double ms) {
        if (ev.type == SDL_CONTROLLERDEVICEADDED) {
            if (!pad_) open(ev.cdevice.which, input, ms);
        } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && ev.cdevice.which == id_) {
            close();
            GamepadState{}.apply(input, ms);
            // Another controller may already be plugged in.
            for (int i = 0; !pad_ && i < SDL_NumJoysticks(); ++i) open(i, input, ms);
        } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            focused_ = false;
            input.release(ms);
        } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
            focused_ = true;
            if (pad_) readState(input, ms);
        } else if (pad_ && focused_) {
            if ((ev.type == SDL_CONTROLLERBUTTONDOWN || ev.type == SDL_CONTROLLERBUTTONUP) &&
                ev.cbutton.which == id_ && ev.cbutton.button < buttons_.size()) {
                buttons_[ev.cbutton.button] = ev.type == SDL_CONTROLLERBUTTONDOWN;
                publish(input, ms);
            } else if (ev.type == SDL_CONTROLLERAXISMOTION && ev.caxis.which == id_) {
                if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) x_ = ev.caxis.value;
                else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) y_ = ev.caxis.value;
                else return;
                publish(input, ms);
            }
        }
    }

private:
    SDL_GameController* pad_ = nullptr;
    SDL_JoystickID id_ = -1;
    bool focused_ = true;
    std::array<bool, SDL_CONTROLLER_BUTTON_MAX> buttons_{};
    int x_ = 0, y_ = 0;

    void open(int index, LiveInput& input, double ms) {
        if (!SDL_IsGameController(index)) return;
        pad_ = SDL_GameControllerOpen(index);
        if (!pad_) return;
        id_ = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad_));
        if (focused_) readState(input, ms);
    }

    void readState(LiveInput& input, double ms) {
        for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; ++i)
            buttons_[i] = SDL_GameControllerGetButton(pad_, static_cast<SDL_GameControllerButton>(i));
        x_ = SDL_GameControllerGetAxis(pad_, SDL_CONTROLLER_AXIS_LEFTX);
        y_ = SDL_GameControllerGetAxis(pad_, SDL_CONTROLLER_AXIS_LEFTY);
        publish(input, ms);
    }

    void publish(LiveInput& input, double ms) const {
        GamepadState{
            .horizontal = x_, .vertical = y_,
            .left = buttons_[SDL_CONTROLLER_BUTTON_DPAD_LEFT],
            .right = buttons_[SDL_CONTROLLER_BUTTON_DPAD_RIGHT],
            .up = buttons_[SDL_CONTROLLER_BUTTON_DPAD_UP],
            .down = buttons_[SDL_CONTROLLER_BUTTON_DPAD_DOWN],
            .shoulder = buttons_[SDL_CONTROLLER_BUTTON_LEFTSHOULDER] || buttons_[SDL_CONTROLLER_BUTTON_RIGHTSHOULDER],
            .punch = buttons_[SDL_CONTROLLER_BUTTON_A] || buttons_[SDL_CONTROLLER_BUTTON_X],
            .kick = buttons_[SDL_CONTROLLER_BUTTON_B] || buttons_[SDL_CONTROLLER_BUTTON_Y],
            .pause = buttons_[SDL_CONTROLLER_BUTTON_START],
            .back = buttons_[SDL_CONTROLLER_BUTTON_BACK],
            .menu = buttons_[SDL_CONTROLLER_BUTTON_RIGHTSTICK]
        }.apply(input, ms);
    }
};

} // namespace bb
