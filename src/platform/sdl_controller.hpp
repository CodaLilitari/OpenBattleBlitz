#pragma once
#include "live_input.hpp"
#include <SDL2/SDL.h>
#include <array>

namespace bb {

// Publish each edge even if a whole tap fits between two frames. Keep the
// other player's instance bound to its seat when a controller is unplugged.
class SdlController {
public:
    SdlController() = default;
    SdlController(const SdlController&) = delete;
    SdlController& operator=(const SdlController&) = delete;
    ~SdlController() { close(); }

    void close() { for (auto& device:devices_) device.close(); }
    void paired(bool enable,LiveInput& input,double ms) {
        if (paired_==enable) return;
        paired_=enable;
        if (!enable) {
            devices_[1].close();
            GamepadState{}.apply(input,ms,1);
        }
        scan(input,ms);
    }
    void handle(const SDL_Event& ev, LiveInput& input, double ms) {
        if (ev.type==SDL_CONTROLLERDEVICEADDED) {
            scan(input,ms);
        } else if (ev.type==SDL_CONTROLLERDEVICEREMOVED) {
            for (int i=0;i<2;++i) if (devices_[i].id==ev.cdevice.which) {
                devices_[i].close();
                GamepadState{}.apply(input,ms,i);
            }
            scan(input,ms);
        } else if (ev.type==SDL_WINDOWEVENT && ev.window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
            focused_=false;
            input.release(ms);
        } else if (ev.type==SDL_WINDOWEVENT && ev.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) {
            focused_=true;
            for (int i=0;i<2;++i) if (devices_[i].pad) devices_[i].sample(input,ms,i);
        } else if (focused_) {
            for (int i=0;i<2;++i) if (devices_[i].pad) devices_[i].handle(ev,input,ms,i);
        }
    }

private:
    struct Device {
        SDL_GameController* pad=nullptr;
        SDL_JoystickID id=-1;
        std::array<bool,SDL_CONTROLLER_BUTTON_MAX> down{};
        std::array<int,SDL_CONTROLLER_AXIS_MAX> axes{};
        void close() {
            if (pad) SDL_GameControllerClose(pad);
            pad=nullptr;
            id=-1;
        }
        void handle(const SDL_Event& ev,LiveInput& input,double ms,int seat) {
            if ((ev.type==SDL_CONTROLLERBUTTONDOWN || ev.type==SDL_CONTROLLERBUTTONUP) &&
                ev.cbutton.which==id && ev.cbutton.button<down.size()) {
                down[ev.cbutton.button]=ev.type==SDL_CONTROLLERBUTTONDOWN;
            } else if (ev.type==SDL_CONTROLLERAXISMOTION && ev.caxis.which==id && ev.caxis.axis<axes.size()) {
                axes[ev.caxis.axis]=ev.caxis.value;
            } else return;
            publish(input,ms,seat);
        }
        void sample(LiveInput& input,double ms,int seat) {
            for (int i=0;i<SDL_CONTROLLER_BUTTON_MAX;++i)
                down[i]=SDL_GameControllerGetButton(pad,static_cast<SDL_GameControllerButton>(i));
            for (int i=0;i<SDL_CONTROLLER_AXIS_MAX;++i)
                axes[i]=SDL_GameControllerGetAxis(pad,static_cast<SDL_GameControllerAxis>(i));
            publish(input,ms,seat);
        }
        void publish(LiveInput& input,double ms,int seat) const {
            GamepadState{
                .horizontal=axes[SDL_CONTROLLER_AXIS_LEFTX], .vertical=axes[SDL_CONTROLLER_AXIS_LEFTY],
                .left=down[SDL_CONTROLLER_BUTTON_DPAD_LEFT], .right=down[SDL_CONTROLLER_BUTTON_DPAD_RIGHT],
                .up=down[SDL_CONTROLLER_BUTTON_DPAD_UP], .down=down[SDL_CONTROLLER_BUTTON_DPAD_DOWN],
                .shoulder=down[SDL_CONTROLLER_BUTTON_LEFTSHOULDER] || down[SDL_CONTROLLER_BUTTON_RIGHTSHOULDER],
                .punch=down[SDL_CONTROLLER_BUTTON_A] || down[SDL_CONTROLLER_BUTTON_X],
                .kick=down[SDL_CONTROLLER_BUTTON_B] || down[SDL_CONTROLLER_BUTTON_Y],
                .pause=down[SDL_CONTROLLER_BUTTON_START], .back=down[SDL_CONTROLLER_BUTTON_BACK],
                .menu=down[SDL_CONTROLLER_BUTTON_RIGHTSTICK],
                .power=axes[SDL_CONTROLLER_AXIS_TRIGGERLEFT]>16000 || axes[SDL_CONTROLLER_AXIS_TRIGGERRIGHT]>16000
            }.apply(input,ms,seat);
        }
    };
    Device devices_[2];
    bool focused_=true,paired_=false;
    void scan(LiveInput& input,double ms) {
        for (int i=0;i<SDL_NumJoysticks();++i) {
            int seat=devices_[0].pad?1:0;
            if (seat && (!paired_ || devices_[1].pad)) break;
            if (!SDL_IsGameController(i)) continue;
            auto id=SDL_JoystickGetDeviceInstanceID(i);
            if (id<0 || devices_[0].id==id || devices_[1].id==id) continue;
            auto& d=devices_[seat];
            d.pad=SDL_GameControllerOpen(i);
            if (!d.pad) continue;
            d.id=id;
            if (focused_) d.sample(input,ms,seat);
        }
    }
};

} // namespace bb
