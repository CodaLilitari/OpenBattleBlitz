#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include "launcher.hpp"
#include "art.hpp"

#include <stdexcept>

namespace bb::setup {
namespace {
using namespace ui;

std::wstring wide(const std::string& text) {
    int count = MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0);
    std::wstring out(count,L'\0');
    MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),out.data(),count);
    return out;
}

COLORREF rgb(Color c) { return RGB(c>>16,(c>>8)&255,c&255); }

// Supersample the small, fixed illustration, then present the completed
// surface in a single blit. The system edit control remains a native child.
struct Painter final : Canvas {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ previous;
    Box region;

    explicit Painter(HDC target, Box box) : region(box) {
        dc = CreateCompatibleDC(target);
        bitmap = CreateCompatibleBitmap(target,box.w*2,box.h*2);
        previous = SelectObject(dc,bitmap);
        SetViewportOrgEx(dc,-box.x*2,-box.y*2,nullptr);
        SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SetBkMode(dc,TRANSPARENT);
    }
    ~Painter() override {
        SelectObject(dc,previous);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    void show(HDC target) {
        int saved = SaveDC(target);
        SetStretchBltMode(target,HALFTONE);
        SetBrushOrgEx(target,0,0,nullptr);
        StretchBlt(target,0,0,region.w,region.h,dc,region.x*2,region.y*2,
                   region.w*2,region.h*2,SRCCOPY);
        RestoreDC(target,saved);
    }
    void rect(int x, int y, int w, int h, Color c) override {
        RECT box{x*2,y*2,(x+w)*2,(y+h)*2};
        SetDCBrushColor(dc,rgb(c));
        FillRect(dc,&box,HBRUSH(GetStockObject(DC_BRUSH)));
    }
    void oval(int x, int y, int w, int h, Color c) override {
        SetDCBrushColor(dc,rgb(c));
        Ellipse(dc,x*2,y*2,(x+w)*2,(y+h)*2);
    }
    void polygon(Color c, std::span<const Point> points) override {
        std::vector<POINT> shape;
        for (auto p : points) shape.push_back({p.x*2,p.y*2});
        SetDCBrushColor(dc,rgb(c));
        Polygon(dc,shape.data(),int(shape.size()));
    }
    void text(Box area, const std::string& s, int pixels, Color c, bool bold, bool centered) override {
        auto font = CreateFontW(-pixels*2,0,0,0,bold ? FW_BOLD : FW_NORMAL,FALSE,FALSE,FALSE,
                                DEFAULT_CHARSET,OUT_TT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
                                DEFAULT_PITCH,L"Segoe UI");
        auto old = SelectObject(dc,font);
        auto string = wide(s);
        RECT box{area.x*2,area.y*2,(area.x+area.w)*2,(area.y+area.h)*2};
        SetTextColor(dc,rgb(c));
        DrawTextW(dc,string.c_str(),-1,&box,DT_SINGLELINE|DT_NOPREFIX|DT_VCENTER|DT_END_ELLIPSIS|
                  (centered ? DT_CENTER : DT_LEFT));
        SelectObject(dc,old);
        DeleteObject(font);
    }
};

constexpr int firstId = 100;
constexpr wchar_t className[] = L"OpenBattleBlitzSetup";

struct Window {
    Launcher& model;
    HWND handle = nullptr, controls[Count]{};
    HFONT editFont = nullptr;
    HBRUSH editBrush = nullptr;
    int previousProgress = 0;
    HWND hot = nullptr;

    explicit Window(Launcher& model) : model(model) {}
    ~Window() {
        if (handle) DestroyWindow(handle);
        if (editBrush) DeleteObject(editBrush);
        if (editFont) DeleteObject(editFont);
    }

    State state() const {
        return {model.options, model.installed, model.error, model.busy() ? model.progress.load() : 0};
    }

    void update() {
        auto view = state();
        for (int i = 0; i < Count; ++i) {
            if (i != Source) SetWindowTextW(controls[i],wide(label(Control(i),view)).c_str());
            EnableWindow(controls[i],!model.busy() || i == Cancel);
            InvalidateRect(controls[i],nullptr,FALSE);
        }
        InvalidateRect(handle,nullptr,FALSE);
    }

    void changeSource(const std::wstring& path) {
        if (model.busy()) return;
        SetWindowTextW(controls[Source],path.c_str());
        SendMessageW(controls[Source],EM_SETSEL,WPARAM(-1),-1);
        SendMessageW(controls[Source],EM_SCROLLCARET,0,0);
        SetFocus(controls[Play]);
    }

    void browse() {
        wchar_t path[32768]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = handle;
        dialog.lpstrTitle = L"Choose your original ZIP or DCR movie";
        dialog.lpstrFilter = L"Battle Blitz game data\0*.zip;*.dcr\0All files\0*.*\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = DWORD(std::size(path));
        dialog.Flags = OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
        if (GetOpenFileNameW(&dialog)) changeSource(path);
    }

    void activate(int id) {
        if (id == Cancel) {
            if (model.requestClose()) DestroyWindow(handle);
            return;
        }
        if (model.busy()) return;
        switch (id) {
        case Browse: browse(); return;
        case Picture: model.options.picture = !model.options.picture; break;
        case Sound: model.options.sound = !model.options.sound; break;
        case Play: {
            std::wstring input(GetWindowTextLengthW(controls[Source])+1,L'\0');
            input.resize(GetWindowTextW(controls[Source],input.data(),int(input.size())));
            model.start(utf8Path(fs::path(input)));
            break;
        }
        default: return;
        }
        update();
    }

    void tick() {
        if (model.poll()) {
            if (model.accepted || model.cancelled()) { DestroyWindow(handle); return; }
            update();
            SetFocus(controls[Source]);
            return;
        }
        if (model.busy()) {
            int p = model.progress.load();
            if (previousProgress != p) {
                previousProgress = p;
                RECT status{0,420,width,height};
                InvalidateRect(handle,&status,FALSE);
            }
            return;
        }
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(handle,&pt);
        HWND hover = ChildWindowFromPoint(handle,pt);
        if (hover == handle || hover == controls[Source]) hover = nullptr;
        if (hover != hot) {
            if (hot) InvalidateRect(hot,nullptr,FALSE);
            if (hover) InvalidateRect(hover,nullptr,FALSE);
            hot = hover;
        }
    }

    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->handle = hwnd;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(hwnd,msg,wp,lp);
        return self->message(msg,wp,lp);
    }

    LRESULT message(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(handle,&ps);
            Painter page(dc,{0,0,width,height});
            backdrop(page,state(),GetFocus()==controls[Source]);
            page.show(dc);
            EndPaint(handle,&ps);
            return 0;
        }
        case WM_DRAWITEM: {
            auto draw = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (draw->CtlID <= firstId || draw->CtlID >= firstId + Count) break;
            auto id = Control(draw->CtlID-firstId);
            Painter item(draw->hDC,bounds[id]);
            button(item,id,state(),hot==controls[id],draw->itemState & ODS_FOCUS,draw->itemState & ODS_SELECTED);
            item.show(draw->hDC);
            return TRUE;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:
            SetTextColor(HDC(wp),rgb(white));
            SetBkColor(HDC(wp),rgb(field));
            return reinterpret_cast<LRESULT>(editBrush);
        case WM_COMMAND: {
            int id = LOWORD(wp)-firstId;
            if (id == Source) {
                if (HIWORD(wp)==EN_CHANGE && controls[Source]) model.error.clear();
                InvalidateRect(handle,nullptr,FALSE);
            } else if (HIWORD(wp)==BN_CLICKED) activate(id);
            return 0;
        }
        case WM_DROPFILES: {
            auto drop = reinterpret_cast<HDROP>(wp);
            if (DragQueryFileW(drop,0xffffffff,nullptr,0) == 1) {
                std::wstring file(DragQueryFileW(drop,0,nullptr,0)+1,L'\0');
                file.resize(DragQueryFileW(drop,0,file.data(),UINT(file.size())));
                changeSource(file);
            } else if (!model.busy()) {
                model.error = "Drop one ZIP, DCR movie or game folder.";
                update();
            }
            DragFinish(drop);
            return 0;
        }
        case WM_TIMER: tick(); return 0;
        case WM_CLOSE: activate(Cancel); return 0;
        case WM_DESTROY: KillTimer(handle,1); return 0;
        case WM_NCDESTROY: {
            auto old = handle;
            SetWindowLongPtrW(old,GWLP_USERDATA,0);
            handle = nullptr;
            return DefWindowProcW(old,msg,wp,lp);
        }
        }
        return DefWindowProcW(handle,msg,wp,lp);
    }

    void create() {
        HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.hInstance = instance;
        wc.lpfnWndProc = proc;
        wc.hCursor = LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName = className;
        wc.hIcon = LoadIconW(nullptr,IDI_APPLICATION);
        if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Cannot register the setup window.");
        RECT area{0,0,width,height}, desktop{};
        DWORD style = WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
        AdjustWindowRect(&area,style,FALSE);
        SystemParametersInfoW(SPI_GETWORKAREA,0,&desktop,0);
        int w = area.right-area.left, h = area.bottom-area.top;
        int x = desktop.left+std::max(0L,(desktop.right-desktop.left-w)/2);
        int y = desktop.top+std::max(0L,(desktop.bottom-desktop.top-h)/2);
        handle = CreateWindowExW(WS_EX_ACCEPTFILES,className,L"OpenBattleBlitz | Setup",
                                 style,x,y,w,h,nullptr,nullptr,instance,this);
        if (!handle) throw std::runtime_error("Cannot create the setup window.");
        editFont = CreateFontW(-17,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_TT_PRECIS,
                               CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        editBrush = CreateSolidBrush(rgb(field));
        for (int i = 0; i < Count; ++i) {
            Box b = bounds[i];
            bool edit = i == Source;
            auto control = CreateWindowExW(0,edit ? L"EDIT" : L"BUTTON",
                edit ? model.initial.c_str() : wide(labels[i]).c_str(),
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|(edit ? ES_AUTOHSCROLL : BS_OWNERDRAW),
                b.x,b.y+(edit ? 6 : 0),b.w,b.h-(edit ? 10 : 0),handle,
                reinterpret_cast<HMENU>(INT_PTR(firstId+i)),instance,nullptr);
            if (!control) throw std::runtime_error("Cannot create setup controls.");
            controls[i] = control;
        }
        SendMessageW(controls[Source],WM_SETFONT,reinterpret_cast<WPARAM>(editFont),TRUE);
        SendMessageW(controls[Source],EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(8,8));
        SendMessageW(controls[Source],EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Paste a file or folder path"));
        if (!SetTimer(handle,1,40,nullptr)) throw std::runtime_error("Cannot start setup timer.");
        update();
    }

    void dispatch(MSG& msg) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) { activate(Cancel); return; }
            if (msg.wParam == VK_TAB) {
                SetFocus(model.busy() ? controls[Cancel] : GetNextDlgTabItem(handle,GetFocus(),GetKeyState(VK_SHIFT)<0));
                return;
            }
            if (msg.wParam == VK_RETURN) {
                int id = GetDlgCtrlID(GetFocus())-firstId;
                activate(id > Source && id < Count ? id : Play);
                return;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
};
} // namespace

bool showWindow(Launcher& model) {
    Window view(model);
    view.create();
    ShowWindow(view.handle,SW_SHOWNORMAL);
    SetFocus(view.controls[model.initial.empty() ? Source : Play]);
    MSG msg;
    while (view.handle && GetMessageW(&msg,nullptr,0,0)>0) view.dispatch(msg);
    return model.accepted;
}

} // namespace bb::setup
#endif
