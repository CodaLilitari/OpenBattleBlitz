// Synthetic Windows presentation and input tests. No game, visible windows,
// desktop pixels, system input or sound device needed.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

// Only this translation unit replaces WinMM. The real worker, event and
// release path run against four synthetic headers and no audio hardware.
namespace stream {
enum Failure { None, Open, Prepare, Queue, Refill, Stall };
Failure fail = None;
int prepares = 0, writes = 0, resets = 0, releases = 0, closes = 0;
HANDLE signal = nullptr;
WAVEHDR* first = nullptr;
MMRESULT open(LPHWAVEOUT out, UINT, LPCWAVEFORMATEX, DWORD_PTR callback, DWORD_PTR, DWORD) {
    if (fail == Open) return MMSYSERR_NODRIVER;
    *out = reinterpret_cast<HWAVEOUT>(1);
    signal = reinterpret_cast<HANDLE>(callback);
    return MMSYSERR_NOERROR;
}
MMRESULT prepare(HWAVEOUT, LPWAVEHDR header, UINT) {
    if (++prepares == 2 && fail == Prepare) return MMSYSERR_ERROR;
    if (prepares == 1) first = header;
    return MMSYSERR_NOERROR;
}
MMRESULT write(HWAVEOUT, LPWAVEHDR header, UINT) {
    ++writes;
    if ((fail == Queue && writes == 2) || (fail == Refill && writes > 4))
        return MMSYSERR_ERROR;
    header->dwFlags &= ~WHDR_DONE;
    if (writes == 4 && fail == Refill) {
        first->dwFlags |= WHDR_DONE;
        SetEvent(signal);
    }
    return MMSYSERR_NOERROR;
}
MMRESULT reset(HWAVEOUT) { ++resets; return 0; }
MMRESULT unprepare(HWAVEOUT, LPWAVEHDR, UINT) { ++releases; return 0; }
MMRESULT close(HWAVEOUT) { ++closes; return 0; }
}
#define waveOutOpen stream::open
#define waveOutPrepareHeader stream::prepare
#define waveOutWrite stream::write
#define waveOutReset stream::reset
#define waveOutUnprepareHeader stream::unprepare
#define waveOutClose stream::close
#undef NOMINMAX
#include "platform/win32_main.cpp"
#undef waveOutOpen
#undef waveOutPrepareHeader
#undef waveOutWrite
#undef waveOutReset
#undef waveOutUnprepareHeader
#undef waveOutClose

#include <stdexcept>

namespace {

void checkAt(bool ok, int line, const char* expression) {
    if (!ok) throw std::runtime_error("Windows test line " + std::to_string(line) + " failed: " + expression);
}
#define check(expr) checkAt(bool(expr), __LINE__, #expr)

void testAudio(AppState& app) {
    for (auto error : {stream::Open, stream::Prepare, stream::Queue, stream::Refill, stream::Stall, stream::None}) {
        stream::fail = error;
        stream::prepares = stream::writes = stream::resets = stream::releases = stream::closes = 0;
        const bool lose = error == stream::Refill || error == stream::Stall;
        app.ui.audio.route(app.engine->audio());
        const bool ok = app.audioOut.start(&app.ui.audio);
        check(ok == (lose || error == stream::None));
        if (lose) {
            const DWORD start = GetTickCount();
            while (app.audioOut.available() && GetTickCount() - start < 3000) Sleep(2);
            check(!app.audioOut.available() && app.audioOut.lostDevice());
            app.serviceAudio();
            check(!app.audioOut.lostDevice() && stream::closes == 1);
            wchar_t title[256] = {};
            GetWindowTextW(app.hwnd, title, 256);
            check(std::wstring(title).find(L"No audio device") != std::wstring::npos);
        }
        app.audioOut.stop();
        app.audioOut.stop();
        check(!app.audioOut.available());
        int prepared = error == stream::Open ? 0 : error == stream::Prepare ? 1 :
                       error == stream::Queue ? 2 : WinAudioOut::kNumBufs;
        check(stream::releases == prepared);
        check(stream::resets == int(error != stream::Open) && stream::closes == stream::resets);
        if (error == stream::Refill) check(stream::writes == WinAudioOut::kNumBufs + 1);
    }
}

void testQueuedInput(AppState& app) {
    // A private message queue is enough to exercise GetMessageTime without
    // sending system input or relying on a real foreground window.
    WNDCLASSW wc{};
    wc.lpfnWndProc = wndProc;
    wc.lpszClassName = L"OpenBattleBlitzQueueTest";
    wc.hInstance = GetModuleHandleW(nullptr);
    check(RegisterClassW(&wc));
    HWND dest = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                nullptr, wc.hInstance, nullptr);
    check(dest);
    check(PostMessageW(dest, WM_KEYDOWN, 'P', 0));
    Sleep(75);
    check(PostMessageW(dest, WM_KEYUP, 'P', 0));
    Sleep(45);
    MSG msg{};
    DWORD stamps[2]{};
    int n = 0;
    while (PeekMessageW(&msg, dest, WM_KEYDOWN, WM_KEYUP, PM_REMOVE)) {
        check(n < 2);
        stamps[n++] = msg.time;
        DispatchMessageW(&msg);
    }
    check(n == 2);
    double now = nowMs();
    DWORD mid = stamps[0] + (stamps[1] - stamps[0]) / 2;
    auto press = app.input.take(*app.engine, bb::eventTimeMs(now, GetTickCount(), mid));
    auto release = app.input.take(*app.engine, now);
    check(press.size() == 1 && press[0].down && press[0].macCode == 35);
    check(release.size() == 1 && !release[0].down && release[0].macCode == 35);
    check(DestroyWindow(dest));
    check(UnregisterClassW(wc.lpszClassName, wc.hInstance));
}

DWORD activeSlot = 2;
WORD held = XINPUT_GAMEPAD_START;
DWORD WINAPI readPad(DWORD index, XINPUT_STATE* state) {
    if (index != activeSlot) return ERROR_DEVICE_NOT_CONNECTED;
    state->Gamepad.wButtons = held;
    return ERROR_SUCCESS;
}

DWORD WINAPI readBothPads(DWORD index,XINPUT_STATE* state) {
    if (index!=1 && index!=3) return ERROR_DEVICE_NOT_CONNECTED;
    if (index==1) state->Gamepad.wButtons=XINPUT_GAMEPAD_A;
    else state->Gamepad.bRightTrigger=220;
    return ERROR_SUCCESS;
}
void testPad(AppState& app) {
    bb::XInputDevice device;
    bb::XInputQueue queue;
    auto poll = [&](double stamp) {
        queue.push(device.read(readPad), stamp);
        return queue.drain(app.input, stamp);
    };
    check(poll(0));
    auto start = app.input.take(*app.engine, 1);
    check(start.size() == 1 && start[0].macCode == 35 && start[0].down);
    activeSlot = 3;
    held = XINPUT_GAMEPAD_X;
    check(poll(10));
    auto change = app.input.take(*app.engine, 11);
    check(change.size() == 2);
    app.input.keyboard(6, true, 12);
    activeSlot = XUSER_MAX_COUNT;
    check(!poll(18));
    check(app.input.take(*app.engine, 19).empty());
    app.input.keyboard(6, false, 22);
    auto up = app.input.take(*app.engine, 24);
    check(up.size() == 1 && !up[0].down && up[0].macCode == 6);
    activeSlot = 0;
    held = XINPUT_GAMEPAD_LEFT_SHOULDER;
    check(poll(1100));
    app.input.release(1110);
    auto lost = app.input.take(*app.engine, 1111);
    check(lost.size() == 2 && lost.front().macCode == 125 && !lost.back().down);
    held = XINPUT_GAMEPAD_RIGHT_THUMB;
    check(poll(1120));
    auto settings = app.input.take(*app.engine, 1121);
    check(settings.size()==1 && settings.front().macCode==bb::PlayerUi::MenuKey && settings.front().down);
    held = 0;
    check(poll(1130));
    auto released = app.input.take(*app.engine, 1131);
    check(released.size()==1 && !released.front().down);

    bb::XInputDevice first,second;
    auto a=first.read(readBothPads);
    auto b=second.read(readBothPads,a.slot);
    check(a.slot==1 && b.slot==3);
    queue.push(a,1200);
    queue.push(b,1201,1);
    queue.drain(app.input,1202);
    auto pair=app.input.take(*app.engine,1202);
    check(pair.size()==2 && pair[0].macCode==6 && pair[1].macCode==209);
    activeSlot=3;
    check(!first.read(readPad,b.slot).connected());
    queue.push({},1210); queue.push({},1211,1);
    queue.drain(app.input,1212);
    auto clear=app.input.take(*app.engine,1212);
    check(clear.size()==2 && !clear[0].down && !clear[1].down);
}

// The renderer never pumps input while this worker observes a whole tap.
std::atomic<WORD> asynchronousButtons{0};
HANDLE observed = nullptr;
DWORD WINAPI asynchronousRead(DWORD slot, XINPUT_STATE* out) {
    if (slot != 0) return ERROR_DEVICE_NOT_CONNECTED;
    out->Gamepad.wButtons = asynchronousButtons.load();
    SetEvent(observed);
    return ERROR_SUCCESS;
}

void testIndependentSampling(AppState& app) {
    observed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    check(observed);
    {
        bb::XInputSampler sampler;
        sampler.start(asynchronousRead, nowMs);
        sampler.focus(true);
        // Allow for an old wakeup, an in-flight read, a new read, and the
        // next iteration proving the prior read was delivered to the queue.
        auto waitForQueuedSample = [] {
            for (int i = 0; i < 4; ++i)
                check(WaitForSingleObject(observed, 2000) == WAIT_OBJECT_0);
        };
        asynchronousButtons = XINPUT_GAMEPAD_B;
        waitForQueuedSample();
        asynchronousButtons = 0;
        waitForQueuedSample();
        const double end = nowMs();
        check(sampler.drain(app.input, end));
        auto tap = app.input.take(*app.engine, end);
        check(tap.size() == 2 && tap[0].macCode == 7 && tap[0].down && !tap[1].down);
        asynchronousButtons = XINPUT_GAMEPAD_A;
        waitForQueuedSample();
        sampler.focus(false);
        check(!sampler.drain(app.input, nowMs()));
        check(app.input.take(*app.engine, nowMs()).empty());
        sampler.focus(true);
        waitForQueuedSample();
        check(sampler.drain(app.input, nowMs()));
        auto focus = app.input.take(*app.engine, nowMs());
        check(focus.size() == 1 && focus[0].macCode == 6 && focus[0].down);
        wndProc(app.hwnd, WM_KILLFOCUS, 0, 0);
        auto release = app.input.take(*app.engine, nowMs());
        check(release.size() == 1 && release[0].macCode == 6 && !release[0].down);
    }
    CloseHandle(observed);
    observed = nullptr;
}

struct Counts {
    int layouts = 0, clientPixels = 0;
    int badBorder = 0, badImage = 0, badHit = 0, badRepeat = 0;
};

void measure(AppState& app, int w, int h, Counts& totals) {
    check(SetWindowPos(app.hwnd, nullptr, 0, 0, w, h, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE));
    RECT rect{};
    check(GetClientRect(app.hwnd, &rect) && rect.right == w && rect.bottom == h);
    auto dc = CreateCompatibleDC(nullptr);
    check(dc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* memory = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &memory, nullptr, 0);
    check(bitmap && memory);
    auto old = SelectObject(dc, bitmap);
    check(old);
    auto pixels = static_cast<uint32_t*>(memory);
    std::fill_n(pixels, w*h, 0x00221133u);
    app.present(dc);
    GdiFlush();

    // Compare every rendered and clickable pixel to the mathematical viewport.
    const int width = std::clamp(h * 3 / 2, 1, w);
    const int height = std::clamp(w * 2 / 3, 1, h);
    const int left = (w - width) / 2, top = (h - height) / 2;
    for (int y = -1; y <= h; ++y) {
        for (int x = -1; x <= w; ++x) {
            int sx = -1, sy = -1;
            bool hit = app.clientToStage(x, y, sx, sy);
            bool in = x >= left && x < left + width && y >= top && y < top + height;
            if (hit != in || (in && (sx != (x-left)*600/width || sy != (y-top)*400/height)))
                ++totals.badHit;
            if (x >= 0 && x < w && y >= 0 && y < h) {
                uint32_t color = pixels[y*w+x] & 0xffffff;
                if (in && color != (app.game.score.stageBgColor & 0xffffff)) ++totals.badImage;
                if (!in && color != 0) ++totals.badBorder;
                ++totals.clientPixels;
            }
        }
    }
    ++totals.layouts;
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

} // namespace

int main() {
    try {
        check(inputWaitMs(33.3, false) == 32 && inputWaitMs(33.3, true) == 8);
        check(inputWaitMs(6.5, true) == 5 && inputWaitMs(0.5, true) == 1);
        // A 21 ms press and release can both occur between consecutive frames.
        for (int phase = 1; phase <= 11; ++phase) {
            bool down = false;
            int edges = 0;
            for (int ms = 0; ms < 34; ms += int(inputWaitMs(33.3 - ms, true))) {
                const bool pressed = phase <= ms && ms < phase + 21;
                if (pressed != down) ++edges;
                down = pressed;
            }
            check(edges == 2 && !down);
        }

        AppState app;
        app.game.score.stageBgColor = 0xffb06030;
        app.engine = std::make_unique<bb::DirectorEngine>(&app.game);
        app.hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"",
                                  WS_POPUP, 0, 0, 600, 400, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        check(app.hwnd && !IsWindowVisible(app.hwnd));
        g_app = &app;
        testQueuedInput(app);
        testPad(app);
        testIndependentSampling(app);
        testAudio(app);
        Counts totals;
        const std::pair<int, int> sizes[] = {{600,400}, {1200,800}, {1201,800}, {1200,801},
            {1600,900}, {800,600}, {1280,720}, {720,1280}, {1001,701}, {1919,1079}, {320,201}};
        Counts decorated;
        measure(app,1600,900,decorated);
        check(decorated.badBorder==(1600-1350)*900 && !decorated.badImage && !decorated.badHit);
        wndProc(app.hwnd, WM_KEYDOWN, VK_F6, 1);
        wndProc(app.hwnd, WM_KEYDOWN, VK_F6, (1L << 30) | 1);
        for (auto [w,h] : sizes) measure(app, w, h, totals);

        app.options.hd = true;
        for (auto [w,h] : sizes) measure(app, w, h, totals);
        app.options.hd = false;

        // Bit 30 flags a key that was already down. It must not toggle again.
        auto key = [&](WPARAM code, bool repeat) {
            wndProc(app.hwnd, WM_KEYDOWN, code, (repeat ? (1L << 30) : 0) | 1);
        };
        key(VK_F10,false);
        key(VK_F10,true);
        wndProc(app.hwnd,WM_KEYUP,VK_F10,1);
        app.ui.take(app.input,*app.engine,nowMs()+100);
        check(app.ui.open());
        wndProc(app.hwnd,WM_SYSKEYDOWN,VK_F10,1);
        wndProc(app.hwnd,WM_SYSKEYUP,VK_F10,1);
        app.ui.take(app.input,*app.engine,nowMs()+100);
        check(!app.ui.open());
        key(VK_F2, false);
        check(!app.ui.prefs.sharp);
        key(VK_F2, true);
        if (app.ui.prefs.sharp) ++totals.badRepeat;
        key(VK_F3, false);
        check(app.options.hd);
        key(VK_F3, true);
        if (!app.options.hd) ++totals.badRepeat;
        app.game.soundCount = 1;
        key(VK_F4, false);
        check(!app.engine->audio().isEnhanced());
        key(VK_F4, true);
        if (app.engine->audio().isEnhanced()) ++totals.badRepeat;
        key(VK_F5, false);
        check(app.engine->audio().isMuted());
        key(VK_F5, true);
        if (!app.engine->audio().isMuted()) ++totals.badRepeat;
        g_app = nullptr;
        DestroyWindow(app.hwnd);
        std::printf("{\"layouts\":%d,\"clientPixels\":%d,\"badBorder\":%d,\"badImage\":%d,"
                    "\"badHit\":%d,\"badRepeat\":%d}\n", totals.layouts, totals.clientPixels,
                    totals.badBorder, totals.badImage, totals.badHit, totals.badRepeat);
        return totals.badBorder || totals.badImage || totals.badHit || totals.badRepeat;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
}
