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
#include "../runtime/enhancements.hpp"
#include "../setup/launcher.hpp"
#include "player_ui.hpp"
#include "updater.hpp"
#include "input_time.hpp"
#include "sdl_controller.hpp"

namespace {

int sdlScancodeToMac(SDL_Scancode sc) {
    switch (sc) {
        case SDL_SCANCODE_F8: return bb::PlayerUi::VersusKey;
        case SDL_SCANCODE_PERIOD: return 47;
        case SDL_SCANCODE_MINUS: return 27;
        case SDL_SCANCODE_F10: return bb::PlayerUi::MenuKey;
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
    auto* mixer = static_cast<bb::PlayerAudio*>(userdata);
    mixer->mixStereoS16(reinterpret_cast<int16_t*>(stream), len / 4);
}

} // namespace

int main(int argc, char** argv) {
    bb::EnhancementOptions options;
    std::string gamePath, err;
    const bool offline=argc>1 && std::string_view(argv[1])=="--no-update";
    if (!offline && bb::updates::handoff(argv)) return 0;
    auto action = bb::setup::preparePlayer({argv+(offline?2:1),argv+argc}, gamePath, options, err);
    if (action == bb::setup::Action::Cancel) return 0;
    if (action == bb::setup::Action::Error) {
        std::fprintf(stderr, "%s\nUsage: OpenBattleBlitz [--no-update] [--setup [SOURCE] | GAME [--hd] [--textures DIR] [--sounds DIR]]\n", err.c_str());
        return 1;
    }
    bb::ZipArchive pkg;
    if (!bb::loadGamePackage(gamePath, pkg, err)) {
        std::fprintf(stderr, "Failed to load package: %s\n", err.c_str());
        return 1;
    }
    bb::GameData game;
    if (!bb::loadGameData(pkg, game, err) || !bb::loadEnhancements(game, options, err)) {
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
    title += ")";
    SDL_Window* win = SDL_CreateWindow(title.c_str(),
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, sw * 2, sh * 2,
        SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture* tex = nullptr;
    using Action=bb::PlayerUi::Action;
    bb::PlayerUi ui;
    try { ui.configure(bb::setup::home(),engine,options.hd); }
    catch (const std::exception&) { ui.configure({},engine,options.hd); }
    bb::updates::Client updates;
    updates.start(ui,!offline && !engine.handlerCoverage().complete());
    const bool& sharp=ui.prefs.sharp;
    auto selectView = [&](bool hd) {
        const int scale=engine.stage().displayScale(hd);
        auto* next = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                       sw*scale, sh*scale);
        if (!next) return false;
        SDL_SetTextureScaleMode(next, sharp ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
        if (tex) SDL_DestroyTexture(tex);
        tex = next;
        options.hd = hd;
        return true;
    };
    if (ren) selectView(options.hd);
    if (!tex) {
        std::fprintf(stderr, "Could not initialize stage display: %s\n", SDL_GetError());
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    SDL_Texture* art[2]{};
    for (int i=0;i<2;++i) {
        art[i]=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,
                                 bb::PlayerUi::PanelWidth,bb::PlayerUi::PanelHeight);
        if (art[i]) SDL_UpdateTexture(art[i],nullptr,bb::PlayerUi::panel(i).data(),bb::PlayerUi::PanelWidth*4);
    }
    auto viewport=[&](int w,int h) {
        int vw=int(std::min<int64_t>(w,int64_t(h)*sw/sh));
        int vh=int(std::min<int64_t>(h,int64_t(w)*sh/sw));
        return SDL_Rect{(w-vw)/2,(h-vh)/2,vw,vh};
    };

    SDL_AudioSpec want{}, have{};
    want.freq = bb::AudioMixer::kOutputRate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = sdlAudioCallback;
    want.userdata = &ui.audio;
    SDL_AudioDeviceID adev = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0
                             ? SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0) : 0;
    auto updateTitle = [&]() {
        // X11 may leave the initial title unchanged on a non-UTF-8 locale.
        std::string text = title + (sharp ? " | F2: Sharp" : " | F2: Smooth");
        text += !options.hd ? " | F3: Original" : game.textureCount ? " | F3: HD pack" : " | F3: Ink 2x";
        if (game.soundCount) text += engine.audio().isEnhanced() ? " | F4: HD audio" : " | F4: Original audio";
        text += !adev ? " | No audio device" : engine.audio().isMuted() ? " | F5: Muted" : " | F5: Audio On";
        text += ui.prefs.panels ? " | F6: Panels" : " | F6: Classic";
        text += ui.versus() ? " | Versus" : ui.open() ? " | Quick settings" : " | F8: Versus | F10: Settings";
        SDL_SetWindowTitle(win, (text+" | F11: Fullscreen").c_str());
    };
    auto silentTiming = [&]() {
        if (adev) SDL_CloseAudioDevice(adev); // finish any callback before changing clocks
        adev = 0;
        engine.audio().setVirtualClock(true, engine.clockMs());
        updateTitle();
    };
    if (!adev) {
        std::fprintf(stderr, "Audio unavailable, using virtual timing: %s\n", SDL_GetError());
        silentTiming();
    }
    updateTitle();
    engine.startMovie();
    if (adev) SDL_PauseAudioDevice(adev, 0);

    bool running = true;
    bb::LiveInput input;
    auto mouse=[&](bb::MouseEvent::Type type, int x, int y, double ms) {
        int w=0,h=0;
        SDL_GetWindowSize(win,&w,&h);
        auto v=viewport(w,h);
        x-=v.x; y-=v.y;
        if (x<0 || x>=v.w || y<0 || y>=v.h) input.mouse(type,-1,-1,ms);
        else input.mouse(type,x*sw/v.w,y*sh/v.h,ms);
    };
    auto apply=[&](Action opt) {
        if (opt==Action::Quit) { running=false; return; }
        if (opt==Action::Fullscreen) {
            if (!SDL_SetWindowFullscreen(win,ui.fullscreen?0:SDL_WINDOW_FULLSCREEN_DESKTOP))
                ui.fullscreen=!ui.fullscreen;
        } else if (opt==Action::Picture) {
            if (!selectView(!options.hd)) std::fprintf(stderr,"Could not switch view: %s\n",SDL_GetError());
            ui.hd=options.hd;
        } else if (opt!=Action::Filter ||
                   !SDL_SetTextureScaleMode(tex, sharp ? SDL_ScaleModeLinear : SDL_ScaleModeNearest)) {
            updates.change(ui,engine,opt);
        }
        updateTitle();
    };
    bb::SdlController controller;
    bb::FrameSchedule schedule{double(SDL_GetTicks64())};

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            const auto stamp = SDL_GetTicks64();
            const double ms = bb::eventTimeMs(double(stamp), uint32_t(stamp), ev.common.timestamp);
            if (ev.type == SDL_QUIT) running = false;
            else if (ev.type == SDL_AUDIODEVICEREMOVED && !ev.adevice.iscapture &&
                     adev && ev.adevice.which == adev) {
                std::fprintf(stderr, "Audio device lost, using virtual timing\n");
                silentTiming();
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                switch (ev.key.keysym.sym) {
                case SDLK_F2: apply(Action::Filter); break;
                case SDLK_F3: apply(Action::Picture); break;
                case SDLK_F4: apply(Action::Sound); break;
                case SDLK_F5: apply(Action::Mute); break;
                case SDLK_F6: apply(Action::Panels); break;
                case SDLK_F11: apply(Action::Fullscreen); break;
                default: input.keyboard(sdlScancodeToMac(ev.key.keysym.scancode),true,ms); break;
                }
            } else if (ev.type == SDL_KEYUP) {
                input.keyboard(sdlScancodeToMac(ev.key.keysym.scancode), false, ms);
            } else if (ev.type == SDL_MOUSEMOTION) {
                mouse(bb::MouseEvent::Type::Move, ev.motion.x, ev.motion.y, ms);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                mouse(bb::MouseEvent::Type::Down, ev.button.x, ev.button.y, ms);
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                mouse(bb::MouseEvent::Type::Up, ev.button.x, ev.button.y, ms);
            } else {
                controller.handle(ev, input, ms);
            }
        }

        const double now = double(SDL_GetTicks64());
        const int tick = engine.frameTickCount();
        const double nextTick = schedule.deadline(tick, now);
        if (now >= nextTick) {
            const double gameClock = bb::DirectorEngine::frameTimeMs(tick + 1);
            updates.poll(ui);
            const bool wasOpen=ui.open(), wasVersus=ui.versus()!=nullptr;
            auto kts = ui.take(input,engine,nextTick);
            for (auto opt=ui.pop();opt!=Action::None;opt=ui.pop()) apply(opt);
            controller.paired(ui.versus() && ui.versus()->localPair(),input,now);
            if (wasOpen!=ui.open() || wasVersus!=(ui.versus()!=nullptr)) updateTitle();
            if (ui.open()) schedule.hold(tick,nextTick);
            else engine.runTick(gameClock,kts);
            SDL_UpdateTexture(tex,nullptr,ui.pixels(engine,options.hd).data(),sw*engine.stage().displayScale(options.hd)*4);
            SDL_RenderClear(ren);
            int w=0,h=0;
            SDL_GetRendererOutputSize(ren,&w,&h);
            auto v=viewport(w,h);
            if (ui.prefs.panels && v.w<w) {
                SDL_Rect left{0,v.y,v.x,v.h}, right{v.x+v.w,v.y,w-v.x-v.w,v.h};
                if (art[0]) SDL_RenderCopy(ren,art[0],nullptr,&left);
                if (art[1]) SDL_RenderCopy(ren,art[1],nullptr,&right);
            }
            SDL_RenderCopy(ren,tex,nullptr,&v);
            SDL_RenderPresent(ren);
        } else {
            SDL_Delay(1);
        }
    }

    controller.close();
    for (auto panel:art) if (panel) SDL_DestroyTexture(panel);
    if (adev) SDL_CloseAudioDevice(adev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
#endif
