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
#include "input_time.hpp"

namespace {

// Dynamic XInput loader (works on Win7/8/10/11 & Wine even if xinput1_4 is missing)
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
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

// The message queue remembers keyboard edges, but XInput only supplies a
// snapshot. Sample a connected foreground pad during the long 30 Hz wait.
DWORD inputWaitMs(double remaining, bool connected) {
    const DWORD delay = remaining > 2.0 ? static_cast<DWORD>(remaining - 1.0) : 1;
    return connected ? std::min<DWORD>(delay, 8) : delay;
}

double keyEventMs() {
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

std::string configPath() {
    wchar_t appData[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData))) {
        std::filesystem::path dir = std::filesystem::path(appData) / L"OpenBattleBlitz";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return utf16ToUtf8((dir / L"config.ini").wstring());
    }
    return exeDir() + "\\OpenBattleBlitz.ini";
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
    std::ofstream f(configPath());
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
    static constexpr int kFramesPerBuf = 1024;

    bool start(bb::AudioMixer* mixer) {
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
        if (!running_.exchange(false)) return;
        if (event_) SetEvent(event_);
        if (thread_.joinable()) thread_.join();
        releaseDevice();
    }

    bool available() const { return running_.load(); }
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
        while (running_.load()) {
            WaitForSingleObject(event_, 50);
            if (!running_.load()) break;
            for (int i = 0; i < kNumBufs; ++i) {
                if (hdr_[i].dwFlags & WHDR_DONE) {
                    if (mixer_) mixer_->mixStereoS16(pcm_[i].data(), kFramesPerBuf);
                    else std::fill(pcm_[i].begin(), pcm_[i].end(), int16_t(0));
                    waveOutWrite(hwo_, &hdr_[i], sizeof(WAVEHDR));
                }
            }
        }
    }

    bb::AudioMixer* mixer_ = nullptr;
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

    bool sharpPixels = true;
    bool fullscreen = false;
    WINDOWPLACEMENT savedPlacement{};
    DWORD savedStyle = WS_OVERLAPPEDWINDOW;

    int viewX = 0, viewY = 0, viewW = 600, viewH = 400;
    int cursorId = -1;

    struct RawKeyEvent { double realMs; int macCode; bool down; };
    std::vector<RawKeyEvent> rawKeyQueue;
    bool liveKeys[256]{};
    bool padKeys[256]{};
    bool quit = false;
    std::string pendingDropPath;

    void updateTitle() {
        if (!hwnd || !engine) return;
        const char* mode = engine->handlerCoverage().complete() ? "Static Recomp" : "Native Engine";
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "OpenBattleBlitz (%s%s) — [F2: %s | F5: %s | F11: Fullscreen]",
                      mode, game.referenceData ? "" : ", modified data",
                      sharpPixels ? "Sharp" : "Smooth",
                      !audioOut.available() ? "No audio device" : engine->audio().isMuted() ? "Muted" : "Audio On");
        SetWindowTextW(hwnd, utf8ToUtf16(buf).c_str());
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

    bool pollGamepad(double tNow) {
        if (!g_xinputGetState) return false;
        XINPUT_STATE st{};
        bool connected = GetForegroundWindow() == hwnd && g_xinputGetState(0, &st) == ERROR_SUCCESS;
        bool want[256]{};
        if (connected) {
            WORD b = st.Gamepad.wButtons;
            SHORT lx = st.Gamepad.sThumbLX;
            SHORT ly = st.Gamepad.sThumbLY;
            constexpr SHORT dz = 10000;
            want[123] = (b & XINPUT_GAMEPAD_DPAD_LEFT) || (lx < -dz);   // Left
            want[124] = (b & XINPUT_GAMEPAD_DPAD_RIGHT) || (lx > dz);   // Right
            want[126] = (b & XINPUT_GAMEPAD_DPAD_UP) || (ly > dz);      // Up
            want[125] = (b & XINPUT_GAMEPAD_DPAD_DOWN) || (ly < -dz) ||
                        (b & XINPUT_GAMEPAD_LEFT_SHOULDER) || (b & XINPUT_GAMEPAD_RIGHT_SHOULDER); // Down / Block
            want[6] = (b & XINPUT_GAMEPAD_A) || (b & XINPUT_GAMEPAD_X); // Z Punch
            want[7] = (b & XINPUT_GAMEPAD_B) || (b & XINPUT_GAMEPAD_Y); // X Kick
            want[35] = (b & XINPUT_GAMEPAD_START) != 0;                 // P Pause
            want[53] = (b & XINPUT_GAMEPAD_BACK) != 0;                  // Esc
        }
        const int watched[] = {123, 124, 125, 126, 6, 7, 35, 53};
        for (int code : watched) {
            if (want[code] != padKeys[code]) {
                padKeys[code] = want[code];
                if (!liveKeys[code]) rawKeyQueue.push_back({tNow, code, padKeys[code]});
            }
        }
        return connected;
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

        int sw = engine->stage().width();
        int sh = engine->stage().height();
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = sw;
        bmi.bmiHeader.biHeight = -sh; // top-down DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        SetStretchBltMode(hdc, sharpPixels ? COLORONCOLOR : HALFTONE);
        if (!sharpPixels) SetBrushOrgEx(hdc, 0, 0, nullptr);
        StretchDIBits(hdc, viewX, viewY, viewW, viewH, 0, 0, sw, sh,
                      engine->stage().framebuffer().data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
    }

    bool loadData(const std::string& path, std::string& err) {
        bb::ZipArchive pkg;
        if (!bb::loadGamePackage(path, pkg, err)) return false;
        bb::GameData newGame;
        if (!bb::loadGameData(pkg, newGame, err)) return false;

        // The current session and audio remain alive if a dropped file is rejected.
        audioOut.stop();
        engine.reset();
        rawKeyQueue.clear();
        std::fill(std::begin(liveKeys), std::end(liveKeys), false);
        std::fill(std::begin(padKeys), std::end(padKeys), false);
        game = std::move(newGame);
        engine = std::make_unique<bb::DirectorEngine>(&game);
        bb::registerStaticRecompiledScripts(*engine);
        engine->setCursorCallback([this](int id) {
            cursorId = id;
            if (hwnd) PostMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
        });
        if (!audioOut.start(&engine->audio())) engine->audio().setVirtualClock(true, 0.0);
        engine->startMovie();
        saveDataPath(path);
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
                if (app->cursorId == 200) SetCursor(nullptr);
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
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN && (lp & (1 << 29))) {
                if (app && !(lp & (1L << 30))) app->toggleFullscreen();
                return 0;
            }
            break;
        case WM_KEYDOWN: {
            if (!app) break;
            // Toggle shortcuts only on the initial keydown (previous state bit 30).
            if ((lp & (1L << 30)) && (wp == VK_F11 || wp == VK_F2 || wp == VK_F5)) return 0;
            if (wp == VK_F11) { app->toggleFullscreen(); return 0; }
            if (wp == VK_F2) {
                app->sharpPixels = !app->sharpPixels;
                app->updateTitle();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_F5 && app->engine) {
                app->engine->audio().setMuted(!app->engine->audio().isMuted());
                app->updateTitle();
                return 0;
            }
            int mac = vkToMacCode(wp);
            if (mac >= 0 && !app->liveKeys[mac]) {
                app->liveKeys[mac] = true;
                if (!app->padKeys[mac]) app->rawKeyQueue.push_back({keyEventMs(), mac, true});
            }
            return 0;
        }
        case WM_KEYUP: {
            if (!app) break;
            int mac = vkToMacCode(wp);
            if (mac >= 0 && app->liveKeys[mac]) {
                app->liveKeys[mac] = false;
                if (!app->padKeys[mac]) app->rawKeyQueue.push_back({keyEventMs(), mac, false});
            }
            return 0;
        }
        case WM_KILLFOCUS: {
            if (!app) break;
            double t = nowMs();
            for (int c = 0; c < 256; ++c) {
                if (app->liveKeys[c] || app->padKeys[c]) {
                    app->liveKeys[c] = false;
                    app->padKeys[c] = false;
                    app->rawKeyQueue.push_back({t, c, false});
                }
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!app || !app->engine) break;
            int sx = -1, sy = -1;
            int cx = static_cast<int>(static_cast<int16_t>(LOWORD(lp)));
            int cy = static_cast<int>(static_cast<int16_t>(HIWORD(lp)));
            if (app->clientToStage(cx, cy, sx, sy)) app->engine->setMousePos(sx, sy);
            else app->engine->setMousePos(-1, -1);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (!app || !app->engine) break;
            SetCapture(hwnd);
            int sx = 0, sy = 0;
            int cx = static_cast<int>(static_cast<int16_t>(LOWORD(lp)));
            int cy = static_cast<int>(static_cast<int16_t>(HIWORD(lp)));
            if (app->clientToStage(cx, cy, sx, sy)) {
                app->engine->queueMouseEvent(bb::MouseEvent::Type::Down, sx, sy);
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
            app->engine->queueMouseEvent(bb::MouseEvent::Type::Up, sx, sy);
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
    if (argv && argc >= 2) dataPath = utf16ToUtf8(argv[1]);
    if (argv) LocalFree(argv);

    if (dataPath.empty()) dataPath = autoFindDataPath();
    if (dataPath.empty()) {
        MessageBoxW(nullptr,
                    L"OpenBattleBlitz requires your own copy of Teen Titans: Battle Blitz "
                    L"(ttbattleblitz.zip or an extracted folder containing game.dcr).\n\n"
                    L"Click OK to select ttbattleblitz.zip or game.dcr.",
                    L"OpenBattleBlitz — Select Game Data",
                    MB_OK | MB_ICONINFORMATION);
        dataPath = browseForGameData(nullptr);
        if (dataPath.empty()) {
            timeEndPeriod(1);
            return 0;
        }
    }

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

    ShowWindow(app.hwnd, nCmdShow);
    UpdateWindow(app.hwnd);

    double prevReal = nowMs();
    double nextTickReal = prevReal;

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
                prevReal = nowMs();
                nextTickReal = prevReal;
            } else {
                MessageBoxW(app.hwnd, utf8ToUtf16("Failed to load dropped file:\n" + derr).c_str(),
                            L"OpenBattleBlitz", MB_OK | MB_ICONERROR);
            }
        }

        double curReal = nowMs();
        const bool padConnected = app.pollGamepad(curReal);

        if (curReal >= nextTickReal && app.engine) {
            const int tick = app.engine->frameTickCount();
            const double prevGame = bb::DirectorEngine::frameTimeMs(tick);
            const double gameClock = bb::DirectorEngine::frameTimeMs(tick + 1);
            double span = std::max(1.0, curReal - prevReal);

            std::vector<bb::KeyTransition> kts;
            kts.reserve(app.rawKeyQueue.size());
            for (const auto& ev : app.rawKeyQueue) {
                double frac = std::clamp((ev.realMs - prevReal) / span, 0.0, 1.0);
                kts.push_back({std::lerp(prevGame, gameClock, frac), ev.macCode, ev.down});
            }
            app.rawKeyQueue.clear();
            prevReal = curReal;

            app.engine->runTick(gameClock, kts);

            if (!app.engine->stage().lastUpdateRegion().empty()) {
                HDC hdc = GetDC(app.hwnd);
                app.present(hdc);
                ReleaseDC(app.hwnd, hdc);
            }

            nextTickReal += bb::DirectorEngine::kFrameMs;
            if (curReal - nextTickReal > 200.0) nextTickReal = curReal;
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
