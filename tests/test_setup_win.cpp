// Drive only our hidden window and memory bitmap. No desktop input, device
// playback or user settings. Optional real-game install uses a fresh root.
#include "../src/setup/win_window.cpp"
#include "third_party/stb_image_write.h"
#include <shlobj.h>
#include <iostream>
#include <chrono>
#include <cstring>

using namespace bb::setup;
using namespace bb::setup::ui;

static void expect(bool ok, const char* error) {
    if (!ok) throw std::runtime_error(error);
}

static void drop(HWND window, const std::wstring& path) {
    size_t bytes = sizeof(DROPFILES) + (path.size()+2)*sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GHND,bytes);
    auto data = static_cast<DROPFILES*>(GlobalLock(memory));
    expect(data,"No drop buffer");
    data->pFiles = sizeof(DROPFILES);
    data->fWide = TRUE;
    std::memcpy(data+1,path.data(),path.size()*sizeof(wchar_t));
    GlobalUnlock(memory);
    SendMessageW(window,WM_DROPFILES,reinterpret_cast<WPARAM>(memory),0);
}

static void finish(Window& window) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (window.model.busy()) {
        expect(std::chrono::steady_clock::now() < deadline,"Timed out");
        window.tick();
        Sleep(10);
    }
}

static void drawOffscreen(Window& w, const fs::path& output) {
    auto dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    uint8_t* pixels = nullptr;
    auto bitmap = CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
    expect(bitmap && pixels,"DIB allocation failed");
    auto old = SelectObject(dc,bitmap);
    {
        Painter painter(dc,{0,0,width,height});
        auto state = w.state();
        backdrop(painter,state,false);
        for (int id = Browse; id < Count; ++id) button(painter,Control(id),state,false,false,false);
        painter.show(dc);
    }
    GdiFlush();
    std::vector<uint8_t> rgb;
    for (int i = 0; i < width*height*4; i += 4) {
        rgb.push_back(pixels[i+2]);
        rgb.push_back(pixels[i+1]);
        rgb.push_back(pixels[i]);
    }
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    expect(rgb[0] != 0,"Blank graphic");
    if (!output.empty()) {
        if (fs::exists(output)) throw std::runtime_error("Choose a new preview path");
        std::string file = output.string();
        expect(stbi_write_png(file.c_str(),width,height,3,rgb.data(),width*3),"Could not write preview");
    }
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 2 && argc != 3 && argc != 4)
            throw std::runtime_error("Expected NEW_ROOT [PREVIEW.png [ORIGINAL]]");
        Launcher model;
        model.root = argv[1];
        expect(!fs::exists(model.root),"Expected a new root");
        Window window(model);
        window.create();
        expect(!IsWindowVisible(window.handle),"Test window must stay hidden");
        auto click = [&](Control id) { SendMessageW(window.controls[id],BM_CLICK,0,0); };
        click(Play);
        expect(!model.error.empty() && !model.busy(),"Missing path should fail");
        auto bad = model.root / L"missing.zip";
        drop(window.handle,bad.wstring());
        expect(model.error.empty() && GetWindowTextLengthW(window.controls[Source])==int(bad.native().size()),
               "Drop failed");
        expect(model.options.picture && model.options.sound,"Fresh setup must offer both HD packs by default");
        click(Sound);
        expect(model.options.picture && !model.options.sound,"Sound can be disabled independently");
        click(Picture);
        expect(!model.options.picture && !model.options.sound,"Original presentation remains available");
        click(Sound);
        expect(!model.options.picture && model.options.sound,"Picture can be disabled independently");
        click(Picture);
        expect(model.options.picture && model.options.sound,"Both packs can be restored");
        drawOffscreen(window,argc >= 3 ? fs::path(argv[2]) : fs::path{});
        click(Play);
        finish(window);
        expect(!model.accepted && !model.error.empty() && !fs::exists(model.root),"Invalid input must not install");
        if (argc == 4) {
            {
                Launcher interrupted;
                interrupted.root = model.root;
                Window second(interrupted);
                second.create();
                drop(second.handle,argv[3]);
                expect(interrupted.options.sound && interrupted.options.picture,"Fresh install must build both packs");
                second.activate(Play);
                auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
                while (interrupted.progress.load() < 30 && interrupted.busy()) {
                    expect(std::chrono::steady_clock::now() < deadline,"Setup never reached audio stage");
                    second.tick();
                    Sleep(1);
                }
                second.activate(Cancel);
                finish(second);
                expect(interrupted.cancelled() && !interrupted.accepted && !second.handle &&
                       fs::is_empty(model.root),"In-flight cancellation did not roll back");
            }
            drop(window.handle,argv[3]);
            click(Play);
            finish(window);
            if (!model.accepted) throw std::runtime_error(model.error);
            auto loaded = readInstallation(model.root);
            expect(loaded.enabled.picture && loaded.enabled.sound && !window.handle,"Saved HD choices");
        } else {
            click(Cancel);
            expect(!window.handle && !fs::exists(model.root),"Cancel failed");
        }
        std::cout << "Hidden Win32 setup checks passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
