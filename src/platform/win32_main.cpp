#ifdef _WIN32

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../extract/director_loader.hpp"
#include "../extract/zip_reader.hpp"
#include "../runtime/director_engine.hpp"
#include "../runtime/enhancements.hpp"
#include "../setup/launcher.hpp"
#include "input_time.hpp"
#include "player_ui.hpp"
#include "updater.hpp"
#include "win32_gamepad.hpp"

namespace {

// Dynamic XInput loader (works on Win7/8/10/11 & Wine even if xinput1_4 is missing)
using XInputGetStateFn = bb::XInputRead;
XInputGetStateFn g_xinputGetState = nullptr;

void initXInput() {
    const char* dlls[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
    for (const char* name : dlls) {
        HMODULE h = LoadLibraryA(name);
        if (h) {
            g_xinputGetState = reinterpret_cast<XInputGetStateFn>(
                reinterpret_cast<void*>(GetProcAddress(h, "XInputGetState")));
            if (g_xinputGetState) return;
        }
    }
}

// Windows VK -> Director Mac virtual key code (from Iml32.dll table 0x69086BD4)
int vkToMacCode(WPARAM vk) {
    switch (vk) {
        case VK_F8: return bb::PlayerUi::VersusKey;
        case VK_OEM_PERIOD: return 47;
        case VK_OEM_MINUS: return 27;
        case VK_F10: return bb::PlayerUi::MenuKey;
        case VK_LEFT: return 123;
        case VK_RIGHT: return 124;
        case VK_DOWN: return 125;
        case VK_UP: return 126;
        case VK_SPACE: return 49;
        case VK_ESCAPE: return 53;
        case VK_RETURN: return 36;
        case VK_TAB: return 48;
        case VK_BACK: return 51;
        case 'A': return 0;   case 'S': return 1;   case 'D': return 2;   case 'F': return 3;
        case 'H': return 4;   case 'G': return 5;   case 'Z': return 6;   case 'X': return 7;
        case 'C': return 8;   case 'V': return 9;   case 'B': return 11;  case 'Q': return 12;
        case 'W': return 13;  case 'E': return 14;  case 'R': return 15;  case 'Y': return 16;
        case 'T': return 17;  case '1': return 18;  case '2': return 19;  case '3': return 20;
        case '4': return 21;  case '6': return 22;  case '5': return 23;  case '9': return 25;
        case '7': return 26;  case '8': return 28;  case '0': return 29;  case 'O': return 31;
        case 'U': return 32;  case 'I': return 34;  case 'P': return 35;  case 'L': return 37;
        case 'J': return 38;  case 'K': return 40;  case 'N': return 45;  case 'M': return 46;
        default: return -1;
    }
}

double nowMs() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) * 1000.0 / double(freq.QuadPart);
}

// Keep input dispatch responsive between render deadlines. A separate
// sampler retains XInput edges even while this thread is drawing.
DWORD inputWaitMs(double remaining, bool connected) {
    const DWORD delay = remaining > 2.0 ? static_cast<DWORD>(remaining - 1.0) : 1;
    return connected ? std::min<DWORD>(delay, 8) : delay;
}

double messageTimeMs() {
    DWORD stamp = static_cast<DWORD>(GetMessageTime());
    return bb::eventTimeMs(nowMs(), GetTickCount(), stamp);
}

std::string utf16ToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), len, nullptr, nullptr);
    return s;
}

std::wstring utf8ToUtf16(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), len);
    return w;
}

std::string exeDir() {
    wchar_t buf[MAX_PATH * 4]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH * 4);
    std::filesystem::path p(buf);
    return utf16ToUtf8(p.parent_path().wstring());
}

std::filesystem::path configPath(bool write = false) {
    if (auto p = _wgetenv(L"OBB_HOME"); p && *p) return std::filesystem::path(p) / L"config.ini";
    wchar_t appData[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData))) {
        std::filesystem::path dir = std::filesystem::path(appData) / L"OpenBattleBlitz";
        std::error_code ec;
        if (write) std::filesystem::create_directories(dir, ec);
        return dir / L"config.ini";
    }
    return bb::nativePath(exeDir()) / L"OpenBattleBlitz.ini";
}

std::string readSavedDataPath() {
    std::ifstream f(configPath());
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("data=", 0) == 0) {
            std::string p = line.substr(5);
            while (!p.empty() && (p.back() == '\r' || p.back() == '\n')) p.pop_back();
            return p;
        }
    }
    return "";
}

void saveDataPath(const std::string& path) {
    std::ofstream f(configPath(true));
    if (f) f << "data=" << path << "\n";
}

std::string browseForGameData(HWND owner) {
    wchar_t fileBuf[MAX_PATH * 4]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Battle Blitz Archive / Movie (ttbattleblitz.zip; game.dcr)\0*.zip;*.dcr\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.lpstrTitle = L"OpenBattleBlitz — Select ttbattleblitz.zip or game.dcr";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        return utf16ToUtf8(fileBuf);
    }
    return "";
}

std::string autoFindDataPath() {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string base = exeDir();
    std::vector<std::string> candidates = {
        base + "\\ttbattleblitz.zip",
        base + "\\game.dcr",
        base + "\\ttbattleblitz\\game.dcr",
        base + "\\data\\ttbattleblitz.zip",
        base + "\\data\\game.dcr",
    };
    std::string saved = readSavedDataPath();
    if (!saved.empty()) candidates.push_back(saved);

    for (const auto& c : candidates) {
        if (fs::exists(utf8ToUtf16(c), ec)) return c;
    }
    return "";
}

// =========================================================================
// WinMM WaveOut Streaming Audio Thread (44100 Hz stereo S16)
// =========================================================================
class WinAudioOut {
public:
    static constexpr int kNumBufs = 4;
    static constexpr int kFramesPerBuf = 512;

    bool start(bb::PlayerAudio* mixer) {
        mixer_ = mixer;
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event_) return false;
        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 2;
        wf.nSamplesPerSec = bb::AudioMixer::kOutputRate;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = 4;
        wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

        if (waveOutOpen(&hwo_, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(event_), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            hwo_ = nullptr;
            CloseHandle(event_);
            event_ = nullptr;
            return false;
        }
        for (int i = 0; i < kNumBufs; ++i) {
            pcm_[i].assign(size_t(kFramesPerBuf) * 2, 0);
            std::memset(&hdr_[i], 0, sizeof(WAVEHDR));
            hdr_[i].lpData = reinterpret_cast<LPSTR>(pcm_[i].data());
            hdr_[i].dwBufferLength = static_cast<DWORD>(pcm_[i].size() * sizeof(int16_t));
            if (waveOutPrepareHeader(hwo_, &hdr_[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                releaseDevice();
                return false;
            }
            ++prepared_;
            if (waveOutWrite(hwo_, &hdr_[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                releaseDevice();
                return false;
            }
        }
        running_.store(true);
        thread_ = std::thread([this] { run(); });
        return true;
    }

    void stop() {
        // A failed worker can already have stopped. It still owns a joinable
        // thread and prepared device buffers until the owner collects them.
        running_.store(false);
        if (event_) SetEvent(event_);
        if (thread_.joinable()) thread_.join();
        releaseDevice();
    }

    bool available() const { return running_.load(); }
    bool lostDevice() const { return hwo_ && !available(); } // owner thread only
    ~WinAudioOut() { stop(); }

private:
    void releaseDevice() {
        if (hwo_) {
            waveOutReset(hwo_);
            for (int i = 0; i < prepared_; ++i) waveOutUnprepareHeader(hwo_, &hdr_[i], sizeof(WAVEHDR));
            prepared_ = 0;
            waveOutClose(hwo_);
            hwo_ = nullptr;
        }
        if (event_) {
            CloseHandle(event_);
            event_ = nullptr;
        }
    }

    void run() {
        DWORD lastProgress = GetTickCount();
        while (running_.load()) {
            if (WaitForSingleObject(event_, 50) == WAIT_FAILED) break;
            if (!running_.load()) break;
            for (int i = 0; i < kNumBufs; ++i) {
                if (hdr_[i].dwFlags & WHDR_DONE) {
                    if (mixer_) mixer_->mixStereoS16(pcm_[i].data(), kFramesPerBuf);
                    else std::fill(pcm_[i].begin(), pcm_[i].end(), int16_t(0));
                    if (waveOutWrite(hwo_, &hdr_[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                        running_.store(false);
                        return;
                    }
                    lastProgress = GetTickCount();
                }
            }
            // A disconnected driver can also stop signalling buffers entirely.
            if (GetTickCount() - lastProgress > 1000) break;
        }
        running_.store(false);
    }

    bb::PlayerAudio* mixer_ = nullptr;
    int prepared_ = 0;
    HWAVEOUT hwo_ = nullptr;
    HANDLE event_ = nullptr;
    WAVEHDR hdr_[kNumBufs]{};
    std::vector<int16_t> pcm_[kNumBufs];
    std::atomic<bool> running_{false};
    std::thread thread_;
};

// =========================================================================
// App state + Window Procedure
// =========================================================================
struct AppState {
    bb::GameData game;
    std::unique_ptr<bb::DirectorEngine> engine;
    WinAudioOut audioOut;
    HWND hwnd = nullptr;

    bb::EnhancementOptions options;
    bool rememberSource = false;
    bool packError = false;
    bb::PlayerUi ui;
    bb::updates::Client updates;
    bool offline=false;
    using Option = bb::PlayerUi::Action;
    bool fullscreen = false;
    WINDOWPLACEMENT savedPlacement{};
    DWORD savedStyle = WS_OVERLAPPEDWINDOW;

    int viewX = 0, viewY = 0, viewW = 600, viewH = 400;
    int cursorId = -1;

    bb::LiveInput input;
    bb::XInputSampler controller;
    bool quit = false;
    std::string pendingDropPath;

    void updateTitle() {
        if (!hwnd || !engine) return;
        const char* mode = engine->handlerCoverage().complete() ? "Static Recomp" : "Native Engine";
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "OpenBattleBlitz (%s%s) — [F2: %s | F3: %s%s | F5: %s | F6: %s | %s | F11: Fullscreen]",
                      mode, game.referenceData ? "" : ", modified data", ui.prefs.sharp ? "Sharp" : "Smooth",
                      !options.hd ? "Original" : game.textureCount ? "HD pack" : "Ink 2x",
                      !game.soundCount ? "" : engine->audio().isEnhanced() ? " | F4: HD audio" : " | F4: Original audio",
                      !audioOut.available() ? "No audio device" : engine->audio().isMuted() ? "Muted" : "Audio On",
                      ui.prefs.panels ? "Panels" : "Classic", ui.versus() ? "Versus" : ui.open() ? "Quick settings" : "F8: Versus | F10: Settings");
        SetWindowTextW(hwnd, utf8ToUtf16(buf).c_str());
    }

    void apply(Option opt) {
        if (!engine) return;
        if (opt==Option::Quit) { quit=true; return; }
        if (opt==Option::Fullscreen) toggleFullscreen();
        else updates.change(ui,*engine,opt);
        if (opt==Option::Picture) options.hd=ui.hd;
        updateTitle();
        InvalidateRect(hwnd,nullptr,FALSE);
    }

    void serviceAudio() {
        if (!audioOut.lostDevice()) return;
        audioOut.stop();
        engine->audio().setVirtualClock(true, engine->clockMs());
        updateTitle();
    }

    void toggleFullscreen() {
        if (!hwnd) return;
        if (!fullscreen) {
            savedStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
            savedPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(hwnd, &savedPlacement);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
            SetWindowLongPtrW(hwnd, GWL_STYLE, savedStyle & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            fullscreen = true;
        } else {
            SetWindowLongPtrW(hwnd, GWL_STYLE, savedStyle);
            SetWindowPlacement(hwnd, &savedPlacement);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            fullscreen = false;
        }
        ui.fullscreen=fullscreen;
    }

    void computeViewport(int clientW, int clientH) {
        int sw = engine ? engine->stage().width() : 600;
        int sh = engine ? engine->stage().height() : 400;
        if (clientW <= 0 || clientH <= 0) return;
        // Round down only once. Floating-point scaling can lose a pixel even
        // on the limiting axis, shifting the image and its mouse targets.
        viewW = int(std::clamp<int64_t>(int64_t(clientH) * sw / sh, 1, clientW));
        viewH = int(std::clamp<int64_t>(int64_t(clientW) * sh / sw, 1, clientH));
        viewX = (clientW - viewW) / 2;
        viewY = (clientH - viewH) / 2;
    }

    bool clientToStage(int cx, int cy, int& sx, int& sy) const {
        // Reject the bars before division. A negative fraction truncates to
        // stage coordinate zero when the image is enlarged.
        if (cx < viewX || cy < viewY || cx >= viewX + viewW || cy >= viewY + viewH) {
            sx = sy = -1;
            return false;
        }
        int sw = engine ? engine->stage().width() : 600;
        int sh = engine ? engine->stage().height() : 400;
        sx = int(int64_t(cx - viewX) * sw / viewW);
        sy = int(int64_t(cy - viewY) * sh / viewH);
        return true;
    }

    double inputStamp() {
        // Merge controller changes through this message's original timestamp
        // before processing keyboard ownership of the same Director key.
        const double ms = messageTimeMs();
        controller.drain(input, ms);
        return ms;
    }

    void present(HDC hdc) {
        if (!engine) return;
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int cw = rc.right - rc.left;
        int ch = rc.bottom - rc.top;
        if (cw <= 0 || ch <= 0) return;
        computeViewport(cw, ch);

        HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        if (viewH < ch) {
            RECT top{0, 0, cw, viewY};
            RECT bot{0, viewY + viewH, cw, ch};
            FillRect(hdc, &top, black);
            FillRect(hdc, &bot, black);
        }
        if (viewW < cw) {
            RECT lft{0, viewY, viewX, viewY + viewH};
            RECT rgt{viewX + viewW, viewY, cw, viewY + viewH};
            FillRect(hdc, &lft, black);
            FillRect(hdc, &rgt, black);
        }

        const auto& stage = engine->stage();
        const int scale = stage.displayScale(options.hd);
        int sw = stage.width() * scale;
        int sh = stage.height() * scale;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = sw;
        bmi.bmiHeader.biHeight = -sh; // top-down DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        SetStretchBltMode(hdc, ui.prefs.sharp ? COLORONCOLOR : HALFTONE);
        if (!ui.prefs.sharp) SetBrushOrgEx(hdc, 0, 0, nullptr);
        if (ui.prefs.panels && viewW<cw) {
            auto panel=bmi;
            const int pw=bb::PlayerUi::PanelWidth, ph=bb::PlayerUi::PanelHeight;
            panel.bmiHeader.biWidth=pw;
            panel.bmiHeader.biHeight=-ph;
            for (bool right:{false,true}) {
                int x=right?viewX+viewW:0, w=right?cw-x:viewX;
                if (w) StretchDIBits(hdc,x,viewY,w,viewH,0,0,pw,ph,bb::PlayerUi::panel(right).data(),
                                     &panel,DIB_RGB_COLORS,SRCCOPY);
            }
        }
        StretchDIBits(hdc, viewX, viewY, viewW, viewH, 0, 0, sw, sh,
                      ui.pixels(*engine,options.hd).data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
    }

    bool loadData(const std::string& path, std::string& err) {
        packError = false;
        bb::ZipArchive pkg;
        if (!bb::loadGamePackage(path, pkg, err)) return false;
        bb::GameData newGame;
        if (!bb::loadGameData(pkg, newGame, err)) return false;
        if (!bb::loadEnhancements(newGame, options, err)) {
            packError = true;
            return false;
        }

        // The current session and audio remain alive if a dropped file is rejected.
        audioOut.stop();
        ui={};
        engine.reset();
        controller.focus(GetForegroundWindow() == hwnd);
        input = {};
        game = std::move(newGame);
        engine = std::make_unique<bb::DirectorEngine>(&game);
        bb::registerStaticRecompiledScripts(*engine);
        try { ui.configure(bb::setup::home(),*engine,options.hd); }
        catch (const std::exception&) { ui.configure({},*engine,options.hd); }
        ui.fullscreen=fullscreen;
        updates.start(ui,!offline && !engine->handlerCoverage().complete());
        engine->setCursorCallback([this](int id) {
            cursorId = id;
            if (hwnd) PostMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
        });
        if (!audioOut.start(&ui.audio)) engine->audio().setVirtualClock(true, 0.0);
        engine->startMovie();
        if (rememberSource) saveDataPath(path);
        updateTitle();
        return true;
    }
};

AppState* g_app = nullptr;

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AppState* app = g_app;
    switch (msg) {
        case WM_CLOSE:
            if (app) app->quit = true;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SETCURSOR:
            if (app && LOWORD(lp) == HTCLIENT) {
                if (app->ui.open()) SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                else if (app->cursorId == 200) SetCursor(nullptr);
                else if (app->cursorId == 280) SetCursor(LoadCursorW(nullptr, IDC_HAND));
                else if (app->cursorId == 4) SetCursor(LoadCursorW(nullptr, IDC_WAIT));
                else SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (app) app->present(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SYSKEYUP:
            if (wp==VK_F10 && app) { app->input.keyboard(bb::PlayerUi::MenuKey,false,app->inputStamp()); return 0; }
            break;
        case WM_SYSKEYDOWN:
            if (wp==VK_F10 && app) { app->input.keyboard(bb::PlayerUi::MenuKey,true,app->inputStamp()); return 0; }
            if (wp == VK_RETURN && (lp & (1 << 29))) {
                if (app && !(lp & (1L << 30))) app->toggleFullscreen();
                return 0;
            }
            break;
        case WM_KEYDOWN: {
            if (!app) break;
            if ((lp & (1L << 30)) && wp>=VK_F1 && wp<=VK_F12) return 0;
            switch (wp) {
                case VK_F2: app->apply(AppState::Option::Filter); return 0;
                case VK_F3: app->apply(AppState::Option::Picture); return 0;
                case VK_F4: app->apply(AppState::Option::Sound); return 0;
                case VK_F5: app->apply(AppState::Option::Mute); return 0;
                case VK_F6: app->apply(AppState::Option::Panels); return 0;
                case VK_F11: app->apply(AppState::Option::Fullscreen); return 0;
            }
            app->input.keyboard(vkToMacCode(wp), true, app->inputStamp());
            return 0;
        }
        case WM_KEYUP: {
            if (!app) break;
            app->input.keyboard(vkToMacCode(wp), false, app->inputStamp());
            return 0;
        }
        case WM_SETFOCUS:
            if (app) app->controller.focus(true);
            break;
        case WM_KILLFOCUS: {
            if (!app) break;
            const double ms = nowMs();
            app->controller.drain(app->input, ms);
            app->controller.focus(false);
            app->input.release(ms);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!app || !app->engine) break;
            int sx = -1, sy = -1;
            int cx = static_cast<int>(static_cast<int16_t>(LOWORD(lp)));
            int cy = static_cast<int>(static_cast<int16_t>(HIWORD(lp)));
            app->clientToStage(cx, cy, sx, sy);
            app->input.mouse(bb::MouseEvent::Type::Move, sx, sy, app->inputStamp());
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (!app || !app->engine) break;
            SetCapture(hwnd);
            int sx = 0, sy = 0;
            int cx = static_cast<int>(static_cast<int16_t>(LOWORD(lp)));
            int cy = static_cast<int>(static_cast<int16_t>(HIWORD(lp)));
            if (app->clientToStage(cx, cy, sx, sy)) {
                app->input.mouse(bb::MouseEvent::Type::Down, sx, sy, app->inputStamp());
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (!app || !app->engine) break;
            ReleaseCapture();
            int sx = 0, sy = 0;
            int cx = static_cast<int>(static_cast<int16_t>(LOWORD(lp)));
            int cy = static_cast<int>(static_cast<int16_t>(HIWORD(lp)));
            app->clientToStage(cx, cy, sx, sy);
            app->input.mouse(bb::MouseEvent::Type::Up, sx, sy, app->inputStamp());
            return 0;
        }
        case WM_DROPFILES: {
            if (!app) break;
            HDROP hdrop = reinterpret_cast<HDROP>(wp);
            wchar_t path[MAX_PATH * 4]{};
            if (DragQueryFileW(hdrop, 0, path, MAX_PATH * 4) > 0) {
                app->pendingDropPath = utf16ToUtf8(path);
            }
            DragFinish(hdrop);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    timeBeginPeriod(1);
    initXInput();

    AppState app;
    g_app = &app;

    // Locate game package (CLI arg, local folder, saved config, or native file picker)
    std::string dataPath;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> args;
    if (argv) {
        for (int i=1; i<argc; ++i) args.push_back(utf16ToUtf8(argv[i]));
        LocalFree(argv);
    }
    app.offline=!args.empty() && args.front()=="--no-update";
    if (app.offline) args.erase(args.begin());
    else if (bb::updates::handoff()) { timeEndPeriod(1); return 0; }
    std::string why;
    auto action = bb::setup::preparePlayer(args,dataPath,app.options,why,autoFindDataPath);
    if (action != bb::setup::Action::Play) {
        if (action == bb::setup::Action::Error)
            MessageBoxW(nullptr, utf8ToUtf16(why).c_str(), L"OpenBattleBlitz", MB_OK | MB_ICONERROR);
        timeEndPeriod(1);
        return action == bb::setup::Action::Cancel ? 0 : 1;
    }
    app.rememberSource = !args.empty() && args.front() != "--setup";

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"OpenBattleBlitzWnd";
    RegisterClassExW(&wc);

    RECT wr{0, 0, 1200, 800};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    app.hwnd = CreateWindowExW(
        WS_EX_ACCEPTFILES, wc.lpszClassName, L"OpenBattleBlitz",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        wr.right - wr.left, wr.bottom - wr.top, nullptr, nullptr, hInst, nullptr);

    std::string err;
    while (!app.loadData(dataPath, err)) {
        if (app.packError) {
            MessageBoxW(app.hwnd, utf8ToUtf16(err).c_str(), L"OpenBattleBlitz pack error", MB_OK | MB_ICONERROR);
            DestroyWindow(app.hwnd);
            timeEndPeriod(1);
            return 1;
        }
        std::wstring msg = L"Could not load Battle Blitz data:\n" + utf8ToUtf16(err) +
                           L"\n\nSelect another ttbattleblitz.zip or game.dcr?";
        if (MessageBoxW(app.hwnd, msg.c_str(), L"OpenBattleBlitz", MB_YESNO | MB_ICONERROR) != IDYES) {
            DestroyWindow(app.hwnd);
            timeEndPeriod(1);
            return 1;
        }
        dataPath = browseForGameData(app.hwnd);
        if (dataPath.empty()) {
            DestroyWindow(app.hwnd);
            timeEndPeriod(1);
            return 0;
        }
    }

    app.controller.start(g_xinputGetState, nowMs);
    ShowWindow(app.hwnd, nCmdShow);
    UpdateWindow(app.hwnd);

    bb::FrameSchedule schedule(nowMs());

    MSG msg{};
    while (!app.quit) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { app.quit = true; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (app.quit) break;

        if (!app.pendingDropPath.empty()) {
            std::string dp = std::move(app.pendingDropPath);
            app.pendingDropPath.clear();
            std::string derr;
            if (app.loadData(dp, derr)) {
                schedule = bb::FrameSchedule(nowMs());
            } else {
                MessageBoxW(app.hwnd, utf8ToUtf16("Failed to load dropped file:\n" + derr).c_str(),
                            L"OpenBattleBlitz", MB_OK | MB_ICONERROR);
            }
        }

        app.serviceAudio();
        double curReal = nowMs();
        const bool padConnected = app.controller.drain(app.input, curReal);

        const int tick = app.engine->frameTickCount();
        const double nextTickReal = schedule.deadline(tick, curReal);
        if (curReal >= nextTickReal) {
            const double gameClock = bb::DirectorEngine::frameTimeMs(tick + 1);
            app.updates.poll(app.ui);
            const bool wasOpen=app.ui.open(), hadFocus=app.ui.focusedSprite()!=0, wasVersus=app.ui.versus()!=nullptr;
            auto kts = app.ui.take(app.input,*app.engine,nextTickReal);
            for (auto opt=app.ui.pop();opt!=AppState::Option::None;opt=app.ui.pop()) app.apply(opt);
            app.controller.paired(app.ui.versus() && app.ui.versus()->localPair());
            if (wasOpen!=app.ui.open() || wasVersus!=(app.ui.versus()!=nullptr)) {
                app.updateTitle();
                PostMessageW(app.hwnd,WM_SETCURSOR,reinterpret_cast<WPARAM>(app.hwnd),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
            }
            if (app.ui.open()) schedule.hold(tick,nextTickReal);
            else app.engine->runTick(gameClock,kts);

            if (wasOpen || app.ui.open() || hadFocus || app.ui.focusedSprite() ||
                !app.engine->stage().lastUpdateRegion().empty()) {
                HDC hdc = GetDC(app.hwnd);
                app.present(hdc);
                ReleaseDC(app.hwnd, hdc);
            }
        } else {
            double waitMs = nextTickReal - curReal;
            Sleep(inputWaitMs(waitMs, padConnected));
        }
    }

    app.audioOut.stop();
    timeEndPeriod(1);
    return 0;
}

#endif // _WIN32
