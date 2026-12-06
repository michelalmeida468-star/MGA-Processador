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
               cPeak = RGB (240, 190, 40), cGr = RGB (60, 160, 235), cLoud = RGB (60, 200, 90), cScale = RGB (150, 150, 160),
               cByp = RGB (205, 60, 60), cFlash = RGB (235, 140, 40);

COLORREF mix (COLORREF a, COLORREF b, float t)
{
    auto ch = [&] (int s) { return (int) (((a >> s) & 0xff) * (1 - t) + ((b >> s) & 0xff) * t); };
    return RGB (ch (0), ch (8), ch (16));
}
std::wstring widen (const std::string& s)
{
    if (s.empty()) return L"";
    const int n = MultiByteToWideChar (CP_UTF8, 0, s.c_str(), (int) s.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, s.c_str(), (int) s.size(), &w[0], n);
    return w;
}

struct Win
{
    HWND hwnd = nullptr; Host* host = nullptr; HFONT font = nullptr, fontB = nullptr, fontBig = nullptr, fontS = nullptr;
    int dragParam = -1; int dragX0 = 0, dragW = 1;
    const std::vector<opx::ParamDef>& defs = opx::paramDefs();
    const std::vector<opx::UiPage>& pages = opx::uiPages();
    std::vector<opx::UiItem> items; int itemsPage = -1;
    int bypassIdx = opx::paramIndex ("bypass");
    opx::AnalyzerView view; int viewTick = 0;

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
    static void split (const RECT& r, RECT& lab, RECT& ctl, RECT& val)
    {
        const int w = r.right - r.left, lw = std::max (80, (int) (w * 0.44)), vw = 50;
        lab = { r.left, r.top, r.left + lw, r.bottom };
        ctl = { r.left + lw + 2, r.top, r.right - vw - 2, r.bottom };
        val = { r.right - vw, r.top, r.right, r.bottom };
    }
    static RECT tabRect (int i) { return { opx::kUiMargin + i * (opx::kUiTabW + 2), opx::kUiTabY, opx::kUiMargin + i * (opx::kUiTabW + 2) + opx::kUiTabW, opx::kUiTabY + opx::kUiTabH }; }
    static RECT presetPrev() { return { 10, 7, 34, 35 }; }
    static RECT presetName() { return { 38, 7, 400, 35 }; }
    static RECT presetNext() { return { 404, 7, 428, 35 }; }
    static RECT bypassBtn()  { return { 440, 7, 590, 35 }; }
    static RECT presetDesc() { return { 602, 3, opx::kUiW - 10, opx::kUiBarH - 1 }; }

    // ---------- desenho ----------
    void fill (HDC dc, const RECT& r, COLORREF c) { HBRUSH b = CreateSolidBrush (c); FillRect (dc, &r, b); DeleteObject (b); }
    void frame (HDC dc, const RECT& r, COLORREF c) { HBRUSH b = CreateSolidBrush (c); FrameRect (dc, &r, b); DeleteObject (b); }
    void text (HDC dc, const std::string& s, RECT r, COLORREF col, UINT fmt = DT_LEFT, bool wrap = false)
    {
        SetTextColor (dc, col);
        const std::wstring w = widen (s);
        DrawTextW (dc, w.c_str(), (int) w.size(), &r, fmt | (wrap ? DT_WORDBREAK : (DT_SINGLELINE | DT_VCENTER)) | DT_END_ELLIPSIS | DT_NOPREFIX);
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
            const int barW = 15, gap = 4, scaleW = 26, gw = opx::bridgeGroupW (g);
            SelectObject (dc, fontS);
            text (dc, g.title, { x, opx::kUiBridgeY + 2, x + gw, opx::kUiBridgeY + 20 }, cTxt);
            for (int k = 0; k <= 4; ++k)
            {
                const float v = g.type == 1 ? g.hi * k / 4.0f : g.hi - (g.hi - g.lo) * k / 4.0f;
                char b[16]; std::snprintf (b, sizeof b, "%.0f", (double) v);
                const int y = top + (h * k) / 4;
                text (dc, b, { x, y - 7, x + scaleW - 2, y + 7 }, cScale, DT_RIGHT);
            }
            for (int i = 0; i < g.n; ++i)
            {
                RECT br { x + scaleW + i * (barW + gap), top, x + scaleW + i * (barW + gap) + barW, bot };
                fill (dc, br, cBox);
                const float nrm = opx::bridgeNorm (g, g.v[i]);
                RECT f = br; COLORREF col = g.type == 1 ? cGr : (opx::bridgeIsLoud (g) ? cLoud : cPeak);
                if (g.type == 1) f.bottom = br.top + (int) (h * nrm);
                else if (g.type == 2)
                {
                    const int mid = (br.top + br.bottom) / 2, y = br.bottom - (int) (h * nrm);
                    f.top = std::min (mid, y); f.bottom = std::max (mid, y); col = cLoud;
                }
                else f.top = br.bottom - (int) (h * nrm);
                fill (dc, f, col);
                text (dc, g.labels[i], { br.left - 6, bot + 2, br.right + 6, bot + 18 }, cDim, DT_CENTER);
            }
            x += gw + 8;
        }
        SelectObject (dc, fontBig);
        text (dc, "OptiPCx", { opx::kUiW - 190, opx::kUiBridgeY + 50, opx::kUiW - 10, opx::kUiBridgeY + 84 }, cTxt, DT_RIGHT);
        SelectObject (dc, fontB);
        text (dc, "N A T I V O", { opx::kUiW - 190, opx::kUiBridgeY + 84, opx::kUiW - 10, opx::kUiBridgeY + 104 }, cHeadTxt, DT_RIGHT);
        SelectObject (dc, fontS);
        text (dc, "Processador de áudio para broadcast", { opx::kUiW - 250, opx::kUiBridgeY + 106, opx::kUiW - 10, opx::kUiBridgeY + 124 }, cDim, DT_RIGHT);
        // LEDs: gates, fala/musica e estrutura
        const auto leds = opx::bridgeLeds (m);
        for (size_t i = 0; i < leds.size(); ++i)
        {
            const int lx = opx::kUiW - 262 + (int) i * 64, ly = opx::kUiBridgeY + 140;
            fill (dc, { lx, ly, lx + 10, ly + 10 }, leds[i].on ? (i < 2 ? RGB (240, 170, 40) : cOn) : cTrack);
            text (dc, leds[i].label, { lx + 13, ly - 4, lx + 62, ly + 14 }, leds[i].on ? cTxt : cDim);
        }
        text (dc, m.structure.load() > 0.5f ? "ESTRUTURA: 2 BANDAS" : "ESTRUTURA: 5 BANDAS", { opx::kUiW - 262, opx::kUiBridgeY + 158, opx::kUiW - 10, opx::kUiBridgeY + 176 }, cHeadTxt, DT_RIGHT);
    }

    void paintAnalyzer (HDC dc)
    {
        if (++viewTick % 1 == 0) view.update (host->analyzer(), host->sampleRate());
        const int y0 = opx::kUiPageY + 8, h = opx::kUiPageH - 20;
        const RECT sc { 10, y0, 400, y0 + h }, sp { 412, y0, opx::kUiW - 10, y0 + h };
        fill (dc, sc, cBox); fill (dc, sp, cBox); frame (dc, sc, cFrame); frame (dc, sp, cFrame);
        SelectObject (dc, fontB);
        text (dc, "Osciloscópio (saída)", { sc.left + 8, sc.top + 2, sc.right, sc.top + 20 }, cHeadTxt);
        text (dc, "Analisador de espectro (verde = saída, cinza = entrada)", { sp.left + 8, sp.top + 2, sp.right, sp.top + 20 }, cHeadTxt);
        SelectObject (dc, fontS);

        HPEN grid = CreatePen (PS_SOLID, 1, RGB (62, 62, 72)), pOut = CreatePen (PS_SOLID, 2, cLoud), pIn = CreatePen (PS_SOLID, 1, RGB (130, 130, 140)), pSc = CreatePen (PS_SOLID, 1, cPeak);
        HGDIOBJ old = SelectObject (dc, grid);
        const int sy0 = sp.top + 24, sy1 = sp.bottom - 18, sw = sp.right - sp.left - 16, sx0 = sp.left + 8;
        for (int db = 0; db >= -90; db -= 20)   // grade de dB
        { const int y = sy0 + (int) ((sy1 - sy0) * (-db / 90.0f)); MoveToEx (dc, sx0, y, nullptr); LineTo (dc, sx0 + sw, y);
          text (dc, std::to_string (db), { sx0 + 2, y - 12, sx0 + 40, y }, cScale); }
        const double fr[7] { 50, 100, 500, 1000, 5000, 10000, 20000 };
        for (double f : fr)   // grade de frequencia (log)
        { const int x = sx0 + (int) (sw * std::log (f / 20.0) / std::log (1000.0)); MoveToEx (dc, x, sy0, nullptr); LineTo (dc, x, sy1);
          text (dc, f >= 1000 ? std::to_string ((int) (f / 1000)) + "k" : std::to_string ((int) f), { x - 16, sy1 + 2, x + 16, sy1 + 16 }, cScale, DT_CENTER); }
        auto draw = [&] (const std::vector<float>& s, HPEN pen)
        {
            std::vector<POINT> pts; const int P = opx::AnalyzerView::P;
            for (int i = 0; i < P; ++i) pts.push_back ({ sx0 + sw * i / (P - 1), sy0 + (int) ((sy1 - sy0) * clampf2 (-s[(size_t) i] / 90.0f)) });
            SelectObject (dc, pen); Polyline (dc, pts.data(), (int) pts.size());
        };
        draw (view.specIn, pIn); draw (view.specOut, pOut);

        // osciloscopio
        const int cy = (sc.top + 24 + sc.bottom - 8) / 2, amp = (sc.bottom - sc.top - 40) / 2;
        SelectObject (dc, grid); MoveToEx (dc, sc.left + 6, cy, nullptr); LineTo (dc, sc.right - 6, cy);
        std::vector<POINT> pts; const int n = (int) view.scope.size();
        for (int i = 0; i < n; ++i) pts.push_back ({ sc.left + 6 + (sc.right - sc.left - 12) * i / (n - 1), cy - (int) (amp * std::max (-1.0f, std::min (1.0f, view.scope[(size_t) i]))) });
        SelectObject (dc, pSc); Polyline (dc, pts.data(), (int) pts.size());
        SelectObject (dc, old); DeleteObject (grid); DeleteObject (pOut); DeleteObject (pIn); DeleteObject (pSc);
    }
    static float clampf2 (float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

    void paint (HDC dc, int W, int H)
    {
        RECT all { 0, 0, W, H }; fill (dc, all, cBg);
        SetBkMode (dc, TRANSPARENT);
        const auto& ch = host->changes();
        const bool byp = host->get (bypassIdx) > 0.5f;

        // barra superior: predefinicao + bypass
        const RECT pp = presetPrev(), pn = presetName(), px = presetNext(), bb = bypassBtn();
        fill (dc, pp, cTabOn); fill (dc, pn, cBox); fill (dc, px, cTabOn);
        SelectObject (dc, fontB);
        text (dc, "<", pp, cTxt, DT_CENTER); text (dc, ">", px, cTxt, DT_CENTER);
        RECT pt = pn; pt.left += 8;
        const auto& ps = opx::presets();
        text (dc, "Predefinição:  " + ps[(size_t) host->program()].name, pt, cTxt);
        fill (dc, bb, byp ? cByp : RGB (40, 120, 70));
        text (dc, byp ? "BYPASS ATIVO" : "PROCESSANDO", bb, RGB (255, 255, 255), DT_CENTER);

        // descricao da predefinicao + resumo do que mudou
        SelectObject (dc, fontS);
        std::string d = ps[(size_t) host->program()].desc;
        const long long age = opx::ChangeTracker::nowMs() - ch.lastAt.load();
        if (ch.lastAt.load() != 0 && age < 6000) d += "   [" + std::to_string (ch.lastCount.load()) + " ajustes alterados - destacados em laranja]";
        text (dc, d, presetDesc(), cDim, DT_LEFT, true);

        fill (dc, { 0, opx::kUiBridgeY, W, opx::kUiTabY }, cPanel);
        paintBridge (dc);

        // abas (ponto laranja = a predefinicao mexeu em algo naquela aba)
        for (size_t i = 0; i < pages.size(); ++i)
        {
            const RECT r = tabRect ((int) i); const bool on = (int) i == host->currentPage();
            float g = 0; for (auto& gr : pages[i].groups) for (int p : gr.params) g = std::max (g, ch.glow (p));
            fill (dc, r, on ? cTabOn : cTabOff);
            if (g > 0) fill (dc, { r.left, r.top, r.right, r.top + 3 }, mix (cTabOff, cFlash, g));
            SelectObject (dc, on ? fontB : font);
            SelectObject (dc, fontS); text (dc, (g > 0 && ! on ? "● " : "") + pages[i].title, r, on ? cHeadTxt : (g > 0 ? cFlash : cDim), DT_CENTER);
        }
        fill (dc, { 0, opx::kUiPageY - 2, W, H }, cTabOn);
        fill (dc, { 4, opx::kUiPageY, W - 4, H - 4 }, cBg);

        // pagina atual
        const auto& pg = pages[(size_t) host->currentPage()];
        if (pg.analyzer) { paintAnalyzer (dc); return; }
        for (auto& it : pageItems())
        {
            const RECT r = shifted (it);
            if (it.type == 0)
            {
                frame (dc, r, cFrame);
                SelectObject (dc, fontB);
                RECT tr { r.left + 8, r.top + 3, r.right - 8, r.top + 21 };
                text (dc, pg.groups[(size_t) it.group].title, tr, cHeadTxt);
                continue;
            }
            const auto& d2 = defs[(size_t) it.param]; const float v = host->get (it.param);
            const float glow = ch.glow (it.param);
            if (glow > 0) { RECT hl { r.left - 3, r.top - 1, r.right + 3, r.bottom + 1 }; fill (dc, hl, mix (cBg, cFlash, 0.45f * glow)); }
            RECT lab, ctl, val; split (r, lab, ctl, val);
            SelectObject (dc, font);
            text (dc, opx::uiLabel (d2), lab, glow > 0 ? mix (cTxt, RGB (255, 220, 160), glow) : cTxt);
            if (d2.kind == 1)
            {
                const bool on = v > 0.5f;
                RECT pill { ctl.left, ctl.top + 4, ctl.left + 32, ctl.bottom - 4 };
                fill (dc, pill, on ? cOn : cTrack);
                const int kx = on ? pill.right - 13 : pill.left + 2;
                fill (dc, { kx, pill.top + 2, kx + 11, pill.bottom - 2 }, RGB (235, 235, 240));
                text (dc, on ? "Ligado" : "Desligado", { pill.right + 8, ctl.top, val.right, ctl.bottom }, on ? cOn : cDim);
            }
            else if (d2.kind == 2)
            {
                RECT box { ctl.left, ctl.top + 1, val.right, ctl.bottom - 1 };
                fill (dc, box, cBox); frame (dc, box, glow > 0 ? cFlash : cFrame);
                RECT t = box; t.left += 6; t.right -= 6; text (dc, d2.display (v), t, cTxt);
            }
            else
            {
                RECT tr { ctl.left, (ctl.top + ctl.bottom) / 2 - 2, ctl.right, (ctl.top + ctl.bottom) / 2 + 2 };
                fill (dc, tr, cTrack);
                const int kx = ctl.left + (int) ((ctl.right - ctl.left) * d2.toNorm (v));
                RECT fl = tr; fl.right = kx; fill (dc, fl, glow > 0 ? cFlash : cAccent);
                fill (dc, { kx - 4, ctl.top + 4, kx + 4, ctl.bottom - 4 }, RGB (225, 200, 255));
                fill (dc, val, cBox);
                text (dc, d2.display (v), val, glow > 0 ? RGB (255, 220, 160) : cTxt, DT_CENTER);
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
        {
            const std::wstring w = widen (ps[i].name);
            AppendMenuW (menu, MF_STRING | ((int) i == host->program() ? MF_CHECKED : 0), (UINT_PTR) (i + 1), w.c_str());
        }
        POINT pt { 38, 35 }; ClientToScreen (hwnd, &pt);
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
                RECT a = presetPrev(), b = presetName(), c2 = presetNext(), by = bypassBtn();
                if (PtInRect (&a, pt)) { stepPreset (-1); return 0; }
                if (PtInRect (&c2, pt)) { stepPreset (1); return 0; }
                if (PtInRect (&b, pt)) { presetMenu(); return 0; }
                if (PtInRect (&by, pt)) { host->set (bypassIdx, host->get (bypassIdx) > 0.5f ? 0.0f : 1.0f); return 0; }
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
