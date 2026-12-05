#include "Vst2Gui.h"

#if defined (_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <cstdio>
#include <string>
#include <vector>

namespace gui
{
namespace
{
const char* kClass = "OptiPCxEditorWnd";
const COLORREF cBg = RGB (24, 24, 28), cPanel = RGB (36, 36, 42), cFrame = RGB (96, 96, 108), cHeadTxt = RGB (235, 165, 60),
               cTxt = RGB (208, 208, 214), cDim = RGB (130, 130, 142), cTrack = RGB (62, 62, 72), cAccent = RGB (150, 90, 200),
               cOn = RGB (70, 185, 110), cBox = RGB (44, 44, 52), cTabOn = RGB (58, 58, 72), cTabOff = RGB (34, 34, 40),
               cPeak = RGB (240, 190, 40), cGr = RGB (60, 160, 235), cLoud = RGB (60, 200, 90), cScale = RGB (150, 150, 160);

struct Win
{
    HWND hwnd = nullptr; Host* host = nullptr; HFONT font = nullptr, fontB = nullptr, fontBig = nullptr, fontS = nullptr;
    int dragParam = -1; int dragX0 = 0, dragW = 1;
    const std::vector<opx::ParamDef>& defs = opx::paramDefs();
    const std::vector<opx::UiPage>& pages = opx::uiPages();
    std::vector<opx::UiItem> items; int itemsPage = -1;

    static int areaW() { return opx::kUiW - 2 * opx::kUiMargin; }
    const std::vector<opx::UiItem>& pageItems()
    {
        const int pg = host->currentPage();
        if (pg != itemsPage) { items = opx::uiPageItems (pg, areaW()); itemsPage = pg; }
        return items;
    }
    static RECT shifted (const opx::UiItem& it)
    {
        const int ox = opx::kUiMargin, oy = opx::kUiPageY;
        return { ox + it.x, oy + it.y, ox + it.x + it.w, oy + it.y + it.h };
    }
    // divisao da linha: rotulo | controle | valor
    static void split (const RECT& r, RECT& lab, RECT& ctl, RECT& val)
    {
        const int w = r.right - r.left, lw = std::max (70, (int) (w * 0.40)), vw = 46;
        lab = { r.left, r.top, r.left + lw, r.bottom };
        ctl = { r.left + lw + 2, r.top, r.right - vw - 2, r.bottom };
        val = { r.right - vw, r.top, r.right, r.bottom };
    }
    static RECT tabRect (int i) { return { opx::kUiMargin + i * (opx::kUiTabW + 2), opx::kUiTabY, opx::kUiMargin + i * (opx::kUiTabW + 2) + opx::kUiTabW, opx::kUiTabY + opx::kUiTabH }; }
    static RECT presetPrev() { return { 10, 6, 34, 32 }; }
    static RECT presetName() { return { 38, 6, 460, 32 }; }
    static RECT presetNext() { return { 464, 6, 488, 32 }; }

    // ---------- desenho ----------
    void fill (HDC dc, const RECT& r, COLORREF c) { HBRUSH b = CreateSolidBrush (c); FillRect (dc, &r, b); DeleteObject (b); }
    void frame (HDC dc, const RECT& r, COLORREF c) { HBRUSH b = CreateSolidBrush (c); FrameRect (dc, &r, b); DeleteObject (b); }
    void text (HDC dc, const std::string& s, RECT r, COLORREF col, UINT fmt = DT_LEFT)
    {
        SetTextColor (dc, col);
        DrawTextA (dc, s.c_str(), (int) s.size(), &r, fmt | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    void paintBridge (HDC dc)
    {
        const auto& m = host->meters();
        const float target = host->get (opx::paramIndex ("ld_tgt"));
        const auto groups = opx::bridgeGroups (m, target);
        const int top = opx::kUiBridgeY + 22, bot = opx::kUiBridgeY + opx::kUiBridgeH - 22, h = bot - top;
        int x = opx::kUiMargin;
        for (const auto& g : groups)
        {
            const int barW = 15, gap = 4, scaleW = 26;
            const int gw = scaleW + g.n * (barW + gap);
            SelectObject (dc, fontS);
            RECT t { x, opx::kUiBridgeY + 2, x + std::max (gw, 70), opx::kUiBridgeY + 20 };
            text (dc, g.title, t, cTxt);
            // escala
            for (int k = 0; k <= 4; ++k)
            {
                const float v = g.type == 1 ? g.hi * k / 4.0f : g.hi - (g.hi - g.lo) * k / 4.0f;
                char b[16]; std::snprintf (b, sizeof b, "%.0f", (double) (g.type == 1 ? v : v));
                const int y = top + (h * k) / 4;
                text (dc, b, { x, y - 7, x + scaleW - 2, y + 7 }, cScale, DT_RIGHT);
            }
            for (int i = 0; i < g.n; ++i)
            {
                RECT br { x + scaleW + i * (barW + gap), top, x + scaleW + i * (barW + gap) + barW, bot };
                fill (dc, br, cBox);
                const float nrm = opx::bridgeNorm (g, g.v[i]);
                RECT f = br; COLORREF col = g.type == 1 ? cGr : (g.title[0] == 'L' ? cLoud : cPeak);
                if (g.type == 1) { f.bottom = br.top + (int) (h * nrm); }
                else if (g.type == 2)
                {
                    const int mid = (br.top + br.bottom) / 2, y = br.bottom - (int) (h * nrm);
                    f.top = std::min (mid, y); f.bottom = std::max (mid, y); col = cLoud;
                }
                else f.top = br.bottom - (int) (h * nrm);
                if (g.title[0] == 'L' && g.type == 0) col = cLoud;           // Loudness
                fill (dc, f, col);
                text (dc, g.labels[i], { br.left - 4, bot + 2, br.right + 4, bot + 18 }, cDim, DT_CENTER);
            }
            x += gw + 14;
        }
        SelectObject (dc, fontBig);
        text (dc, "OptiPCx", { opx::kUiW - 190, opx::kUiBridgeY + 50, opx::kUiW - 10, opx::kUiBridgeY + 84 }, cTxt, DT_RIGHT);
        SelectObject (dc, fontB);
        text (dc, "N A T I V E", { opx::kUiW - 190, opx::kUiBridgeY + 84, opx::kUiW - 10, opx::kUiBridgeY + 104 }, cHeadTxt, DT_RIGHT);
        SelectObject (dc, fontS);
        text (dc, "Broadcast Audio Processor", { opx::kUiW - 230, opx::kUiBridgeY + 106, opx::kUiW - 10, opx::kUiBridgeY + 124 }, cDim, DT_RIGHT);
    }

    void paint (HDC dc, int W, int H)
    {
        RECT all { 0, 0, W, H }; fill (dc, all, cBg);
        SetBkMode (dc, TRANSPARENT);

        // barra de presets
        const RECT pp = presetPrev(), pn = presetName(), px = presetNext();
        fill (dc, pp, cTabOn); fill (dc, pn, cBox); fill (dc, px, cTabOn);
        SelectObject (dc, fontB);
        text (dc, "<", pp, cTxt, DT_CENTER); text (dc, ">", px, cTxt, DT_CENTER);
        RECT pt = pn; pt.left += 8;
        text (dc, "Active Preset:  " + opx::presets()[(size_t) host->program()].name, pt, cTxt);

        fill (dc, { 0, opx::kUiBridgeY, W, opx::kUiTabY }, cPanel);
        paintBridge (dc);

        // abas
        for (size_t i = 0; i < pages.size(); ++i)
        {
            const RECT r = tabRect ((int) i); const bool on = (int) i == host->currentPage();
            fill (dc, r, on ? cTabOn : cTabOff);
            SelectObject (dc, on ? fontB : font);
            text (dc, pages[i].title, r, on ? cHeadTxt : cDim, DT_CENTER);
        }
        fill (dc, { 0, opx::kUiPageY - 2, W, H }, cTabOn);
        fill (dc, { 4, opx::kUiPageY, W - 4, H - 4 }, cBg);

        // pagina atual
        const auto& pg = pages[(size_t) host->currentPage()];
        for (auto& it : pageItems())
        {
            const RECT r = shifted (it);
            if (it.type == 0)
            {
                frame (dc, r, cFrame);
                SelectObject (dc, fontB);
                const std::string& t = pg.groups[(size_t) it.group].title;
                RECT tr { r.left + 8, r.top + 3, r.right - 8, r.top + 21 };
                text (dc, t, tr, cHeadTxt);
                continue;
            }
            const auto& d = defs[(size_t) it.param]; const float v = host->get (it.param);
            RECT lab, ctl, val; split (r, lab, ctl, val);
            SelectObject (dc, font);
            if (d.kind == 1)
            {
                text (dc, opx::uiLabel (d), lab, cTxt);
                const bool on = v > 0.5f;
                RECT pill { ctl.left, ctl.top + 4, ctl.left + 32, ctl.bottom - 4 };
                fill (dc, pill, on ? cOn : cTrack);
                const int kx = on ? pill.right - 13 : pill.left + 2;
                fill (dc, { kx, pill.top + 2, kx + 11, pill.bottom - 2 }, RGB (235, 235, 240));
                text (dc, on ? "On" : "Off", { pill.right + 8, ctl.top, ctl.right, ctl.bottom }, on ? cOn : cDim);
            }
            else if (d.kind == 2)
            {
                text (dc, opx::uiLabel (d), lab, cTxt);
                RECT box { ctl.left, ctl.top + 1, val.right, ctl.bottom - 1 };
                fill (dc, box, cBox); frame (dc, box, cFrame);
                RECT t = box; t.left += 6; t.right -= 6; text (dc, d.display (v), t, cTxt);
            }
            else
            {
                text (dc, opx::uiLabel (d), lab, cTxt);
                RECT tr { ctl.left, (ctl.top + ctl.bottom) / 2 - 2, ctl.right, (ctl.top + ctl.bottom) / 2 + 2 };
                fill (dc, tr, cTrack);
                const int kx = ctl.left + (int) ((ctl.right - ctl.left) * d.toNorm (v));
                RECT fl = tr; fl.right = kx; fill (dc, fl, cAccent);
                fill (dc, { kx - 4, ctl.top + 4, kx + 4, ctl.bottom - 4 }, RGB (225, 200, 255));
                RECT vb = val; fill (dc, vb, cBox);
                text (dc, d.display (v), vb, cTxt, DT_CENTER);
            }
        }
    }

    // ---------- interacao ----------
    void setNorm (int p, float n) { host->set (p, defs[(size_t) p].fromNorm (n)); }
    void cycle (int p, int dir)
    {
        const auto& d = defs[(size_t) p]; const int n = d.kind == 1 ? 2 : (int) d.choices.size();
        int v = ((int) std::lround (host->get (p)) + dir) % n; if (v < 0) v += n;
        host->set (p, (float) v);
    }
    const opx::UiItem* hit (int x, int y)
    {
        POINT pt { x, y };
        for (auto& it : pageItems()) if (it.type == 1) { RECT r = shifted (it); if (PtInRect (&r, pt)) return &it; }
        return nullptr;
    }
    void dragTo (int x) { setNorm (dragParam, (float) (x - dragX0) / (float) std::max (1, dragW)); }
    void presetMenu()
    {
        HMENU menu = CreatePopupMenu();
        const auto& ps = opx::presets();
        for (size_t i = 0; i < ps.size(); ++i)
            AppendMenuA (menu, MF_STRING | ((int) i == host->program() ? MF_CHECKED : 0), (UINT_PTR) (i + 1), ps[i].name.c_str());
        POINT pt { 38, 32 }; ClientToScreen (hwnd, &pt);
        const int cmd = (int) TrackPopupMenu (menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
        DestroyMenu (menu);
        if (cmd > 0) host->setProgram (cmd - 1);
    }
    void stepPreset (int dir) { const int n = (int) opx::presets().size(); host->setProgram ((host->program() + dir + n) % n); }

    LRESULT proc (UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
            case WM_CREATE:
                font = CreateFontA (-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
                fontB = CreateFontA (-13, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
                fontBig = CreateFontA (-28, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
                fontS = CreateFontA (-11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
                SetTimer (hwnd, 1, 40, nullptr);
                return 0;
            case WM_DESTROY:
                KillTimer (hwnd, 1);
                DeleteObject (font); DeleteObject (fontB); DeleteObject (fontBig); DeleteObject (fontS);
                return 0;
            case WM_TIMER: InvalidateRect (hwnd, nullptr, FALSE); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT:
            {
                PAINTSTRUCT ps; HDC dc = BeginPaint (hwnd, &ps);
                RECT rc; GetClientRect (hwnd, &rc);
                HDC mem = CreateCompatibleDC (dc); HBITMAP bmp = CreateCompatibleBitmap (dc, rc.right, rc.bottom);
                HGDIOBJ old = SelectObject (mem, bmp);
                paint (mem, rc.right, rc.bottom);
                BitBlt (dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                SelectObject (mem, old); DeleteObject (bmp); DeleteDC (mem);
                EndPaint (hwnd, &ps); return 0;
            }
            case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
            {
                const int x = GET_X_LPARAM (lp), y = GET_Y_LPARAM (lp); POINT pt { x, y };
                RECT a = presetPrev(), b = presetName(), c2 = presetNext();
                if (PtInRect (&a, pt)) { stepPreset (-1); return 0; }
                if (PtInRect (&c2, pt)) { stepPreset (1); return 0; }
                if (PtInRect (&b, pt)) { presetMenu(); return 0; }
                for (size_t i = 0; i < pages.size(); ++i) { RECT t = tabRect ((int) i); if (PtInRect (&t, pt)) { host->setPage ((int) i); return 0; } }
                if (auto* it = hit (x, y))
                {
                    const auto& d = defs[(size_t) it->param];
                    if (d.kind == 1 || d.kind == 2) { cycle (it->param, 1); return 0; }
                    if (msg == WM_LBUTTONDBLCLK) { host->set (it->param, d.def); return 0; }
                    RECT lab, ctl, val; split (shifted (*it), lab, ctl, val);
                    dragParam = it->param; dragX0 = ctl.left; dragW = ctl.right - ctl.left;
                    SetCapture (hwnd); dragTo (x);
                }
                return 0;
            }
            case WM_RBUTTONDOWN:
                if (auto* it = hit (GET_X_LPARAM (lp), GET_Y_LPARAM (lp)))
                {
                    const auto& d = defs[(size_t) it->param];
                    if (d.kind == 2) cycle (it->param, -1); else if (d.kind == 0) host->set (it->param, d.def);
                }
                return 0;
            case WM_MOUSEMOVE: if (dragParam >= 0) dragTo (GET_X_LPARAM (lp)); return 0;
            case WM_LBUTTONUP: if (dragParam >= 0) { dragParam = -1; ReleaseCapture(); } return 0;
            case WM_MOUSEWHEEL:
            {
                POINT pt { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) }; ScreenToClient (hwnd, &pt);
                if (auto* it = hit (pt.x, pt.y))
                {
                    const auto& d = defs[(size_t) it->param]; const int dir = GET_WHEEL_DELTA_WPARAM (wp) > 0 ? 1 : -1;
                    if (d.kind == 0) setNorm (it->param, d.toNorm (host->get (it->param)) + dir * ((GetKeyState (VK_SHIFT) & 0x8000) ? 0.002f : 0.02f));
                    else cycle (it->param, dir);
                }
                return 0;
            }
        }
        return DefWindowProcA (hwnd, msg, wp, lp);
    }
};

LRESULT CALLBACK wndProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE)
    {
        auto* w = (Win*) ((CREATESTRUCTA*) lp)->lpCreateParams;
        w->hwnd = h; SetWindowLongPtrA (h, GWLP_USERDATA, (LONG_PTR) w);
    }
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
int width()  { return opx::kUiW; }
int height() { return opx::kUiH; }

void* open (Host* host, void* parent)
{
    static bool registered = false;
    if (! registered)
    {
        WNDCLASSEXA wc {}; wc.cbSize = sizeof wc; wc.style = CS_DBLCLKS; wc.lpfnWndProc = wndProc;
        wc.hInstance = moduleHandle(); wc.hCursor = LoadCursorA (nullptr, MAKEINTRESOURCEA (32512)); wc.lpszClassName = kClass;
        RegisterClassExA (&wc); registered = true;
    }
    auto* w = new Win(); w->host = host;
    CreateWindowExA (0, kClass, "OptiPCx", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, width(), height(),
                     (HWND) parent, nullptr, moduleHandle(), w);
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
void* open (Host*, void*) { return nullptr; }
void close (void*) {}
}
#endif
