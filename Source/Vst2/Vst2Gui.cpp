#include "Vst2Gui.h"
#include "../MgaEncoderLogo.h"

#if defined (_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <cstring>
#include <objidl.h>
#include <gdiplus.h>
#include <wincrypt.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gui
{
namespace
{
const char* kClass = "MGAProcessadorEditorWnd";

std::wstring widen (const std::string& s)
{
    if (s.empty()) return L"";
    const int n = MultiByteToWideChar (CP_UTF8, 0, s.c_str(), (int) s.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, s.c_str(), (int) s.size(), &w[0], n);
    return w;
}
inline COLORREF rgb (opx::Color c) { return RGB ((c >> 16) & 0xff, (c >> 8) & 0xff, c & 0xff); }

// Canvas -> GDI (fontes, pinceis e canetas em cache)
struct GdiCanvas : opx::Canvas
{
    HDC dc = nullptr; std::map<int, HFONT> fonts; std::map<unsigned, HBRUSH> brushes; std::map<unsigned long long, HPEN> pens;
    ~GdiCanvas() override
    { for (auto& f : fonts) DeleteObject (f.second); for (auto& b : brushes) DeleteObject (b.second); for (auto& p : pens) DeleteObject (p.second); }
    HFONT font (int size, bool bold)
    {
        const int key = size * 2 + (bold ? 1 : 0); auto it = fonts.find (key);
        if (it != fonts.end()) return it->second;
        HFONT f = CreateFontW (-size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        fonts[key] = f; return f;
    }
    HBRUSH brush (opx::Color c) { auto it = brushes.find (c); if (it != brushes.end()) return it->second; HBRUSH b = CreateSolidBrush (rgb (c)); brushes[c] = b; return b; }
    HPEN pen (opx::Color c, int t)
    { const unsigned long long k = ((unsigned long long) c << 8) | (unsigned) t; auto it = pens.find (k); if (it != pens.end()) return it->second;
      HPEN p = CreatePen (PS_SOLID, t, rgb (c)); pens[k] = p; return p; }

    void drawMGAEncoderLogo (int x, int y, int w, int h) override
    {
        struct LogoCache
        {
            ULONG_PTR token = 0;
            IStream* stream = nullptr;
            std::unique_ptr<Gdiplus::Bitmap> bitmap;
            LogoCache()
            {
                Gdiplus::GdiplusStartupInput input;
                if (Gdiplus::GdiplusStartup (&token, &input, nullptr) != Gdiplus::Ok) return;
                DWORD bytesNeeded = 0;
                if (! CryptStringToBinaryA (mga_logo::pngBase64, 0, CRYPT_STRING_BASE64, nullptr, &bytesNeeded, nullptr, nullptr)) return;
                std::vector<BYTE> bytes (bytesNeeded);
                if (! CryptStringToBinaryA (mga_logo::pngBase64, 0, CRYPT_STRING_BASE64, bytes.data(), &bytesNeeded, nullptr, nullptr)) return;
                HGLOBAL memory = GlobalAlloc (GMEM_MOVEABLE, bytesNeeded);
                if (! memory) return;
                void* destination = GlobalLock (memory);
                if (! destination) { GlobalFree (memory); return; }
                memcpy (destination, bytes.data(), bytesNeeded);
                GlobalUnlock (memory);
                if (CreateStreamOnHGlobal (memory, TRUE, &stream) != S_OK) { GlobalFree (memory); return; }
                bitmap.reset (Gdiplus::Bitmap::FromStream (stream, FALSE));
                if (bitmap && bitmap->GetLastStatus() != Gdiplus::Ok) bitmap.reset();
            }
            ~LogoCache()
            {
                bitmap.reset();
                if (stream) stream->Release();
                if (token) Gdiplus::GdiplusShutdown (token);
            }
        };
        static LogoCache logo;
        if (logo.bitmap && dc) { Gdiplus::Graphics graphics (dc); graphics.DrawImage (logo.bitmap.get(), x, y, w, h); }
    }
    void fillRect (int x, int y, int w, int h, opx::Color c) override { if (w <= 0 || h <= 0) return; RECT r { x, y, x + w, y + h }; FillRect (dc, &r, brush (c)); }
    void frameRect (int x, int y, int w, int h, opx::Color c) override { if (w <= 0 || h <= 0) return; RECT r { x, y, x + w, y + h }; FrameRect (dc, &r, brush (c)); }
    void line (int x1, int y1, int x2, int y2, opx::Color c, int t) override { SelectObject (dc, pen (c, t)); MoveToEx (dc, x1, y1, nullptr); LineTo (dc, x2, y2); }
    void polyline (const std::vector<int>& xy, opx::Color c, int t) override
    {
        std::vector<POINT> pts; for (size_t i = 0; i + 1 < xy.size(); i += 2) pts.push_back ({ xy[i], xy[i + 1] });
        if (pts.size() < 2) return;
        SelectObject (dc, pen (c, t)); Polyline (dc, pts.data(), (int) pts.size());
    }
    void circle (int cx, int cy, int r, opx::Color c, bool filled) override
    {
        SelectObject (dc, pen (c, 1)); SelectObject (dc, filled ? (HGDIOBJ) brush (c) : GetStockObject (NULL_BRUSH));
        Ellipse (dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    }
    void text (const std::string& s, int x, int y, int w, int h, opx::Color c, int size, bool bold, int align) override
    {
        if (s.empty() || w <= 0) return;
        SelectObject (dc, font (size, bold)); SetBkMode (dc, TRANSPARENT); SetTextColor (dc, rgb (c));
        const std::wstring ws = widen (s); RECT r { x, y, x + w, y + h };
        DrawTextW (dc, ws.c_str(), (int) ws.size(), &r, (align == 0 ? DT_LEFT : (align == 1 ? DT_CENTER : DT_RIGHT)) | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    int textWidth (const std::string& s, int size, bool bold) override
    {
        const std::wstring ws = widen (s); SIZE sz { 0, 0 }; SelectObject (dc, font (size, bold));
        GetTextExtentPoint32W (dc, ws.c_str(), (int) ws.size(), &sz); return (int) sz.cx;
    }
    void clip (int x, int y, int w, int h) override { SaveDC (dc); IntersectClipRect (dc, x, y, x + w, y + h); }
    void unclip() override { RestoreDC (dc, -1); }
};

struct Win
{
    HWND hwnd = nullptr; opx::UiHost* host = nullptr; std::unique_ptr<opx::TrioUi> ui; GdiCanvas canvas; bool dragging = false;

    LRESULT proc (UINT msg, WPARAM wp, LPARAM lp)
    {
        const bool shift = (GetKeyState (VK_SHIFT) & 0x8000) != 0;
        switch (msg)
        {
            case WM_CREATE: SetTimer (hwnd, 1, 40, nullptr); return 0;
            case WM_DESTROY: KillTimer (hwnd, 1); return 0;
            case WM_TIMER: InvalidateRect (hwnd, nullptr, FALSE); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT:
            {
                PAINTSTRUCT ps; HDC dc = BeginPaint (hwnd, &ps);
                RECT rc; GetClientRect (hwnd, &rc);
                HDC mem = CreateCompatibleDC (dc); HBITMAP bmp = CreateCompatibleBitmap (dc, rc.right, rc.bottom);
                HGDIOBJ old = SelectObject (mem, bmp);
                canvas.dc = mem; ui->paint (canvas);
                BitBlt (dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                SelectObject (mem, old); DeleteObject (bmp); DeleteDC (mem);
                EndPaint (hwnd, &ps); return 0;
            }
            case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
                SetCapture (hwnd); dragging = true;
                ui->mouseDown (GET_X_LPARAM (lp), GET_Y_LPARAM (lp), false, msg == WM_LBUTTONDBLCLK, shift); return 0;
            case WM_RBUTTONDOWN: ui->mouseDown (GET_X_LPARAM (lp), GET_Y_LPARAM (lp), true, false, shift); return 0;
            case WM_MOUSEMOVE: if (dragging) ui->mouseDrag (GET_X_LPARAM (lp), GET_Y_LPARAM (lp)); return 0;
            case WM_LBUTTONUP: if (dragging) { dragging = false; ReleaseCapture(); } ui->mouseUp(); return 0;
            case WM_MOUSEWHEEL:
            {
                POINT pt { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) }; ScreenToClient (hwnd, &pt);
                ui->wheel (pt.x, pt.y, (float) GET_WHEEL_DELTA_WPARAM (wp), shift); return 0;
            }
        }
        return DefWindowProcA (hwnd, msg, wp, lp);
    }
};

LRESULT CALLBACK wndProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE) { auto* w = (Win*) ((CREATESTRUCTA*) lp)->lpCreateParams; w->hwnd = h; SetWindowLongPtrA (h, GWLP_USERDATA, (LONG_PTR) w); }
    if (auto* w = (Win*) GetWindowLongPtrA (h, GWLP_USERDATA))
    {
        const LRESULT r = w->proc (msg, wp, lp);
        if (msg == WM_NCDESTROY) { SetWindowLongPtrA (h, GWLP_USERDATA, 0); w->hwnd = nullptr; }
        return r;
    }
    return DefWindowProcA (h, msg, wp, lp);
}
HINSTANCE moduleHandle()
{
    HMODULE m = nullptr;
    GetModuleHandleExA (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR) &wndProc, &m);
    return (HINSTANCE) m;
}
} // namespace

bool available() { return true; }
int width()  { return opx::TrioUi::width(); }
int height() { return opx::TrioUi::height(); }

void* open (opx::UiHost* host, void* parent)
{
    static bool registered = false;
    if (! registered)
    {
        WNDCLASSEXA wc {}; wc.cbSize = sizeof wc; wc.style = CS_DBLCLKS; wc.lpfnWndProc = wndProc;
        wc.hInstance = moduleHandle(); wc.hCursor = LoadCursorA (nullptr, MAKEINTRESOURCEA (32512)); wc.lpszClassName = kClass;
        RegisterClassExA (&wc); registered = true;
    }
    auto* w = new Win(); w->host = host; w->ui.reset (new opx::TrioUi (*host));
    CreateWindowExA (0, kClass, "MGA Processador", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, width(), height(), (HWND) parent, nullptr, moduleHandle(), w);
    if (! w->hwnd) { delete w; return nullptr; }
    return w;
}

void close (void* handle)
{
    auto* w = (Win*) handle;
    if (! w) return;
    if (w->hwnd && IsWindow (w->hwnd)) DestroyWindow (w->hwnd);
    delete w;
}
} // namespace gui

#else  // sem Windows: sem editor nativo

namespace gui
{
bool available() { return false; }
int width() { return 0; }
int height() { return 0; }
void* open (opx::UiHost*, void*) { return nullptr; }
void close (void*) {}
}
#endif
