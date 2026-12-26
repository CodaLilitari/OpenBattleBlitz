#ifndef _WIN32
#include <SDL2/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../extract/director_loader.hpp"
#include "../extract/zip_reader.hpp"
#include "../runtime/director_engine.hpp"
#include "input_time.hpp"

namespace {

int sdlScancodeToMac(SDL_Scancode sc) {
    switch (sc) {
        case SDL_SCANCODE_LEFT: return 123;
        case SDL_SCANCODE_RIGHT: return 124;
        case SDL_SCANCODE_DOWN: return 125;
        case SDL_SCANCODE_UP: return 126;
        case SDL_SCANCODE_SPACE: return 49;
        case SDL_SCANCODE_ESCAPE: return 53;
        case SDL_SCANCODE_RETURN: return 36;
        case SDL_SCANCODE_TAB: return 48;
        case SDL_SCANCODE_BACKSPACE: return 51;
        case SDL_SCANCODE_A: return 0;   case SDL_SCANCODE_S: return 1;
        case SDL_SCANCODE_D: return 2;   case SDL_SCANCODE_F: return 3;
        case SDL_SCANCODE_H: return 4;   case SDL_SCANCODE_G: return 5;
        case SDL_SCANCODE_Z: return 6;   case SDL_SCANCODE_X: return 7;
        case SDL_SCANCODE_C: return 8;   case SDL_SCANCODE_V: return 9;
        case SDL_SCANCODE_B: return 11;  case SDL_SCANCODE_Q: return 12;
        case SDL_SCANCODE_W: return 13;  case SDL_SCANCODE_E: return 14;
        case SDL_SCANCODE_R: return 15;  case SDL_SCANCODE_Y: return 16;
        case SDL_SCANCODE_T: return 17;  case SDL_SCANCODE_1: return 18;
        case SDL_SCANCODE_2: return 19;  case SDL_SCANCODE_3: return 20;
        case SDL_SCANCODE_4: return 21;  case SDL_SCANCODE_6: return 22;
        case SDL_SCANCODE_5: return 23;  case SDL_SCANCODE_9: return 25;
        case SDL_SCANCODE_7: return 26;  case SDL_SCANCODE_8: return 28;
        case SDL_SCANCODE_0: return 29;  case SDL_SCANCODE_O: return 31;
        case SDL_SCANCODE_U: return 32;  case SDL_SCANCODE_I: return 34;
        case SDL_SCANCODE_P: return 35;  case SDL_SCANCODE_L: return 37;
        case SDL_SCANCODE_J: return 38;  case SDL_SCANCODE_K: return 40;
        case SDL_SCANCODE_N: return 45;  case SDL_SCANCODE_M: return 46;
        default: return -1;
    }
}

void sdlAudioCallback(void* userdata, Uint8* stream, int len) {
    auto* mixer = static_cast<bb::AudioMixer*>(userdata);
    mixer->mixStereoS16(reinterpret_cast<int16_t*>(stream), len / 4);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: OpenBattleBlitz <ttbattleblitz.zip | game_dir>\n");
        return 1;
    }
    bb::ZipArchive pkg;
    std::string err;
    if (!bb::loadGamePackage(argv[1], pkg, err)) {
        std::fprintf(stderr, "Failed to load package: %s\n", err.c_str());
        return 1;
    }
    bb::GameData game;
    if (!bb::loadGameData(pkg, game, err)) {
        std::fprintf(stderr, "Failed to load game data: %s\n", err.c_str());
        return 1;
    }

    for (const auto& warning : game.warnings)
        std::fprintf(stderr, "Warning: %s\n", warning.c_str());
    bb::DirectorEngine engine(&game);
    bb::registerStaticRecompiledScripts(engine);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    int sw = engine.stage().width();
    int sh = engine.stage().height();
    std::string title = engine.handlerCoverage().complete() ? "OpenBattleBlitz (Static Recomp"
                                                           : "OpenBattleBlitz (Native Engine";
    if (!game.referenceData) title += ", modified data";
    title += ") — [F5: Mute | F11: Fullscreen]";
    SDL_Window* win = SDL_CreateWindow(title.c_str(),
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, sw * 2, sh * 2,
        SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture* tex = nullptr;
    if (ren && SDL_RenderSetLogicalSize(ren, sw, sh) == 0)
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, sw, sh);
    if (!tex) {
        std::fprintf(stderr, "Could not initialize stage display: %s\n", SDL_GetError());
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    SDL_AudioSpec want{}, have{};
    want.freq = bb::AudioMixer::kOutputRate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = sdlAudioCallback;
    want.userdata = &engine.audio();
    SDL_AudioDeviceID adev = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0
                             ? SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0) : 0;
    if (!adev) {
        std::fprintf(stderr, "Audio unavailable, using virtual timing: %s\n", SDL_GetError());
        engine.audio().setVirtualClock(true, 0.0);
    }
    engine.startMovie();
    if (adev) SDL_PauseAudioDevice(adev, 0);

    bool running = true;
    bool fullscreen = false;
    bool liveKeys[256]{};
    struct RawKey { double ms; int mac; bool down; };
    std::vector<RawKey> rawKeys;

    double prevReal = double(SDL_GetTicks64());
    double nextTick = prevReal;

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                if (ev.key.keysym.sym == SDLK_F11) {
                    fullscreen = !fullscreen;
                    SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                } else if (ev.key.keysym.sym == SDLK_F5) {
                    engine.audio().setMuted(!engine.audio().isMuted());
                } else {
                    int mac = sdlScancodeToMac(ev.key.keysym.scancode);
                    if (mac >= 0 && !liveKeys[mac]) {
                        liveKeys[mac] = true;
                        auto now = SDL_GetTicks64();
                        rawKeys.push_back({bb::eventTimeMs(double(now), uint32_t(now), ev.key.timestamp), mac, true});
                    }
                }
            } else if (ev.type == SDL_KEYUP) {
                int mac = sdlScancodeToMac(ev.key.keysym.scancode);
                if (mac >= 0 && liveKeys[mac]) {
                    liveKeys[mac] = false;
                    auto now = SDL_GetTicks64();
                    rawKeys.push_back({bb::eventTimeMs(double(now), uint32_t(now), ev.key.timestamp), mac, false});
                }
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                for (int code = 0; code < 256; ++code) {
                    if (liveKeys[code]) rawKeys.push_back({double(SDL_GetTicks64()), code, false});
                    liveKeys[code] = false;
                }
            } else if (ev.type == SDL_MOUSEMOTION) {
                engine.setMousePos(ev.motion.x, ev.motion.y);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                engine.queueMouseEvent(bb::MouseEvent::Type::Down, ev.button.x, ev.button.y);
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                engine.queueMouseEvent(bb::MouseEvent::Type::Up, ev.button.x, ev.button.y);
            }
        }

        double now = double(SDL_GetTicks64());
        if (now >= nextTick) {
            const int tick = engine.frameTickCount();
            const double prevGame = bb::DirectorEngine::frameTimeMs(tick);
            const double gameClock = bb::DirectorEngine::frameTimeMs(tick + 1);
            double span = std::max(1.0, now - prevReal);
            std::vector<bb::KeyTransition> kts;
            for (const auto& rk : rawKeys) {
                double frac = std::clamp((rk.ms - prevReal) / span, 0.0, 1.0);
                kts.push_back({std::lerp(prevGame, gameClock, frac), rk.mac, rk.down});
            }
            rawKeys.clear();
            prevReal = now;

            engine.runTick(gameClock, kts);
            SDL_UpdateTexture(tex, nullptr, engine.stage().framebuffer().data(), sw * 4);
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, nullptr, nullptr);
            SDL_RenderPresent(ren);

            nextTick += bb::DirectorEngine::kFrameMs;
            if (now - nextTick > 200.0) nextTick = now;
        } else {
            SDL_Delay(1);
        }
    }

    if (adev) SDL_CloseAudioDevice(adev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
#endif
