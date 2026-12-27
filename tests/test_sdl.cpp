// Synthetic SDL2 controller tests. No display, audio, package or physical input.
#include "platform/sdl_controller.hpp"
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
int checks = 0;
void require(bool success, const char* what) {
    if (!success) throw std::runtime_error(std::string(what) + " " + SDL_GetError());
}
struct VirtualPad {
    int index;
    SDL_Joystick* device;
    VirtualPad() {
        index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                          SDL_CONTROLLER_BUTTON_MAX, 0);
        require(index >= 0 && SDL_IsGameController(index), "virtual gamepad");
        device = SDL_JoystickOpen(index);
        require(device != nullptr, "open gamepad");
    }
    void button(SDL_GameControllerButton b, bool on) {
        require(SDL_JoystickSetVirtualButton(device, b, on) == 0, "set button");
        SDL_JoystickUpdate();
    }
    void axis(SDL_GameControllerAxis a, Sint16 value) {
        require(SDL_JoystickSetVirtualAxis(device, a, value) == 0, "set stick");
        SDL_JoystickUpdate();
    }
    void unplug() {
        require(SDL_JoystickDetachVirtual(index) == 0, "unplug gamepad");
    }
    ~VirtualPad() { SDL_JoystickClose(device); }
};

void test() {
    bb::GameData game;
    bb::DirectorEngine engine(&game);
    bb::LiveInput input;
    bb::SdlController controller;
    double ms = 0;
    // Log every edge. Checking only the final state would miss a short tap.
    auto expect = [&](const char* name, std::initializer_list<std::pair<int, bool>> wanted) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) controller.handle(ev, input, ms);
        auto edges = input.take(engine, ms++);
        require(edges.size() == wanted.size(), name);
        size_t i = 0;
        for (auto [key, down] : wanted) {
            require(edges[i].macCode == key && edges[i].down == down, name);
            ++i;
        }
        ++checks;
    };
    auto focus = [&](bool active) {
        SDL_Event ev{};
        ev.type = SDL_WINDOWEVENT;
        ev.window.event = active ? SDL_WINDOWEVENT_FOCUS_GAINED : SDL_WINDOWEVENT_FOCUS_LOST;
        controller.handle(ev, input, ms);
    };
    VirtualPad one;
    expect("connect", {});
    one.button(SDL_CONTROLLER_BUTTON_START, true);
    one.button(SDL_CONTROLLER_BUTTON_START, false);
    expect("short Start tap", {{35, true}, {35, false}});
    one.button(SDL_CONTROLLER_BUTTON_RIGHTSTICK, true);
    expect("settings", {{240, true}});
    one.button(SDL_CONTROLLER_BUTTON_RIGHTSTICK, false);
    expect("close switch release", {{240, false}});
    one.button(SDL_CONTROLLER_BUTTON_A, true);
    one.button(SDL_CONTROLLER_BUTTON_X, true);
    one.button(SDL_CONTROLLER_BUTTON_A, false);
    expect("alternate punch buttons", {{6, true}});
    input.keyboard(6, true, ms);
    one.button(SDL_CONTROLLER_BUTTON_X, false);
    expect("keyboard still holding punch", {});
    input.keyboard(6, false, ms);
    expect("last punch owner releases", {{6, false}});
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 9000);
    expect("dead zone", {});
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 30000);
    expect("stick right", {{124, true}});
    one.button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, true);
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 0);
    expect("d-pad holds right", {});
    one.button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false);
    one.axis(SDL_CONTROLLER_AXIS_LEFTY, -30000);
    expect("release and jump", {{124, false}, {126, true}});
    focus(false);
    expect("release on focus loss", {{126, false}});
    one.axis(SDL_CONTROLLER_AXIS_LEFTY, 0);
    one.button(SDL_CONTROLLER_BUTTON_BACK, true);
    expect("ignore input out of focus", {});
    focus(true);
    expect("resample on focus", {{53, true}});
    one.button(SDL_CONTROLLER_BUTTON_BACK, false);
    one.button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
    expect("block", {{53, false}, {125, true}});
    VirtualPad two;
    two.button(SDL_CONTROLLER_BUTTON_Y, true);
    expect("second controller idle outside local play", {});
    controller.paired(true,input,ms);
    expect("P2 holds kick", {{205,true}});
    one.button(SDL_CONTROLLER_BUTTON_A,true);
    two.button(SDL_CONTROLLER_BUTTON_X,true);
    expect("independent punches", {{6,true},{204,true}});
    one.button(SDL_CONTROLLER_BUTTON_A,false);
    two.button(SDL_CONTROLLER_BUTTON_X,false);
    expect("independent releases", {{6,false},{204,false}});
    two.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT,30000);
    expect("second pad power", {{209,true}});
    two.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32767);
    expect("release power", {{209,false}});
    controller.paired(false,input,ms);
    expect("P2 releases on exit", {{205,false}});
    one.unplug();
    expect("swap on unplug", {{125, false}, {7, true}});
    two.button(SDL_CONTROLLER_BUTTON_Y, false);
    expect("second controller release", {{7, false}});
    // After removal the joystick index changes, while its instance ID stays fixed.
    two.index = 0;
    two.button(SDL_CONTROLLER_BUTTON_B, true);
    expect("kick", {{7, true}});
    two.unplug();
    expect("no more devices", {{7, false}});
}
} // namespace

int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    int status = 0;
    try {
        if (SDL_NumJoysticks() == 0) {
            test();
            std::printf("SDL2 virtual gamepad: %d passed\n", checks);
        } else {
            std::puts("SKIP: unplug physical controllers to exercise virtual controller failover");
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "SDL check %d failed: %s\n", checks + 1, e.what());
        status = 1;
    }
    SDL_Quit();
    return status;
}
