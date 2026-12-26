// Synthetic Windows presentation and input tests. No game, visible windows,
// desktop pixels, system input or sound device needed.
#include "platform/win32_main.cpp"

#include <stdexcept>

namespace {

void check(bool ok) {
    if (!ok) throw std::runtime_error("Windows test setup failed");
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
        Counts totals;
        const std::pair<int, int> sizes[] = {{600,400}, {1200,800}, {1201,800}, {1200,801},
            {1600,900}, {800,600}, {1280,720}, {720,1280}, {1001,701}, {1919,1079}, {320,201}};
        for (auto [w,h] : sizes) measure(app, w, h, totals);

        // Bit 30 flags a key that was already down. It must not toggle again.
        auto key = [&](WPARAM code, bool repeat) {
            wndProc(app.hwnd, WM_KEYDOWN, code, (repeat ? (1L << 30) : 0) | 1);
        };
        key(VK_F2, false);
        check(!app.sharpPixels);
        key(VK_F2, true);
        if (app.sharpPixels) ++totals.badRepeat;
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
