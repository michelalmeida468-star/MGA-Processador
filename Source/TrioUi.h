// Interface unica (VST2 e VST3) no estilo do painel web de processadores broadcast "Trio": barra de medidores,
// abas superiores, menu lateral azul, linhas escuras com slider fino. Desenha por uma interface Canvas abstrata.
#pragma once
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>
#include "ParamTable.h"

namespace opx
{
using Color = std::uint32_t;   // 0xRRGGBB

struct Canvas
{
    virtual ~Canvas() = default;
    virtual void fillRect (int x, int y, int w, int h, Color c) = 0;
    virtual void frameRect (int x, int y, int w, int h, Color c) = 0;
    virtual void line (int x1, int y1, int x2, int y2, Color c, int thick) = 0;
    virtual void polyline (const std::vector<int>& xy, Color c, int thick) = 0;       // x0,y0,x1,y1,...
    virtual void circle (int cx, int cy, int r, Color c, bool filled) = 0;
    virtual void text (const std::string& utf8, int x, int y, int w, int h, Color c, int size, bool bold, int align) = 0;   // align: 0 esq, 1 centro, 2 dir
    virtual int textWidth (const std::string& utf8, int size, bool bold) = 0;
    virtual void clip (int x, int y, int w, int h) = 0;
    virtual void unclip() = 0;
};

struct UiHost
{
    virtual ~UiHost() = default;
    virtual float get (int paramIndex) = 0;
    virtual void set (int paramIndex, float value) = 0;
    virtual void gesture (int, bool) {}
    virtual int program() = 0;
    virtual void setProgram (int index) = 0;
    virtual const Meters& meters() = 0;
    virtual const ChangeTracker& changes() = 0;
    virtual const Analyzer& analyzer() = 0;
    virtual double sampleRate() = 0;
    virtual int latency() = 0;
    virtual std::string formatName() = 0;
};

namespace ui
{
constexpr Color bgContent = 0x272926, bgSide = 0x20221F, bgRow = 0x393B38, blue = 0x0A639B, white = 0xE8E8E8, dim = 0x8A8C89,
                yellow = 0xE2BD44, barBlue = 0x3F5CA8, orange = 0xD9A23B, green = 0x79AE4E, track = 0x9A9C99, black = 0x000000,
                lightBox = 0xD4D6D3, ink = 0x1A1A1A, hot = 0xD8742A;
constexpr int W = 1100, H = 700, statusH = 20, meterTop = 20, meterBot = 200, tabY = 208, tabH = 30, sideW = 150, contentY = 262, rowStep = 28, rowH = 26, maxRows = 15;
inline Color mix (Color a, Color b, float t)
{
    auto ch = [&] (int s) { return (Color) ((int) (((a >> s) & 0xff) * (1 - t) + ((b >> s) & 0xff) * t)); };
    return (ch (16) << 16) | (ch (8) << 8) | ch (0);
}
}

class TrioUi
{
public:
    static int width() { return ui::W; }
    static int height() { return ui::H; }
    void select (int t, int p) { tab = t; page[t] = p; }
    int selectedTab() const { return tab; }
    explicit TrioUi (UiHost& h) : host (h) { build(); for (auto& a : holdV) for (auto& v : a) v = -1000; }

    //------------------------------------------------------------------ desenho
    void paint (Canvas& c)
    {
        using namespace ui;
        c.fillRect (0, 0, W, H, bgContent);
        paintStatus (c); paintMeters (c); paintTabs (c);
        if (tab == 1) paintPresets (c);
        else
        {
            paintSidebar (c);
            const Page& pg = currentPage();
            if (pg.special == 1) paintAnalyzer (c);
            else if (pg.special == 2) paintSysInfo (c);
            else paintParams (c);
        }
        if (dropParam >= 0) paintDropdown (c);
    }

    //------------------------------------------------------------------ eventos
    void mouseDown (int x, int y, bool right, bool dbl, bool shift)
    {
        using namespace ui; (void) shift;
        if (dropParam >= 0)   // dropdown aberto: clique escolhe ou fecha
        {
            const auto& d = paramDefs()[(size_t) dropParam];
            for (size_t i = 0; i < d.choices.size(); ++i)
                if (inside (x, y, dropRect.x, dropRect.y + 22 * (int) i, dropRect.w, 22)) { host.set (dropParam, (float) i); break; }
            dropParam = -1; return;
        }
        if (y >= tabY && y < tabY + tabH)   // abas superiores
        {
            int px = 160; static const char* names[4] { "Parâmetros de Processamento", "Predefinições", "Configuração de E/S", "Sistema" };
            static const int wd[4] { 236, 130, 190, 90 };
            for (int i = 0; i < 4; ++i) { if (x >= px && x < px + wd[i]) { tab = i; return; } px += wd[i] + 8; (void) names; }
        }
        if (tab != 1 && x < sideW && y >= contentY - 4)   // menu lateral
        {
            const int i = (y - (contentY - 4)) / 30;
            if (i >= 0 && i < (int) tabs[(size_t) tab].size()) page[tab] = i;
            return;
        }
        if (tab == 1) { presetsMouse (x, y, dbl); return; }
        const Page& pg = currentPage(); if (pg.special != 0) return;
        for (auto& r : rows())
        {
            if (r.header || ! inside (x, y, r.x, r.y, r.w, rowH)) continue;
            const auto& d = paramDefs()[(size_t) r.param];
            if (d.kind == 0)
            {
                if (dbl || right) { host.gesture (r.param, true); host.set (r.param, d.def); host.gesture (r.param, false); return; }
                dragParam = r.param; dragX0 = r.x + geo (r.w).sx; dragW = geo (r.w).sw;
                host.gesture (r.param, true); dragTo (x); return;
            }
            const auto opts = optionLabels (d);
            if (isRadio (d))
            {
                int ox = r.x + geo (r.w).sx;
                for (size_t i = 0; i < opts.size(); ++i)
                { const int ow = 26 + estWidth (opts[i]); if (x >= ox && x < ox + ow) { host.set (r.param, (float) i); return; } ox += ow + 18; }
            }
            else { dropParam = r.param; dropRect = { r.x + geo (r.w).sx, r.y + 24, std::min (260, r.w - geo (r.w).sx - 8), 0 }; }
            return;
        }
    }
    void mouseDrag (int x, int) { if (dragParam >= 0) dragTo (x); }
    void mouseUp() { if (dragParam >= 0) { host.gesture (dragParam, false); dragParam = -1; } }
    void wheel (int x, int y, float delta, bool shift)
    {
        using namespace ui;
        if (tab == 1) { presetScroll = std::max (0, std::min (std::max (0, (int) presets().size() - 16), presetScroll - (delta > 0 ? 3 : -3))); return; }
        const Page& pg = currentPage(); if (pg.special != 0) return;
        for (auto& r : rows())
        {
            if (r.header || ! inside (x, y, r.x, r.y, r.w, rowH)) continue;
            const auto& d = paramDefs()[(size_t) r.param]; const int dir = delta > 0 ? 1 : -1;
            host.gesture (r.param, true);
            if (d.kind == 0) host.set (r.param, d.fromNorm (d.toNorm (host.get (r.param)) + dir * (shift ? 0.002f : 0.02f)));
            else { const int n = d.kind == 1 ? 2 : (int) d.choices.size(); host.set (r.param, (float) (((int) std::lround (host.get (r.param)) + dir + n) % n)); }
            host.gesture (r.param, false); return;
        }
    }

private:
    struct Section { std::string title; std::vector<int> params; std::vector<std::string> labels; };
    struct Page { std::string title; std::vector<Section> sections; int special = 0; };   // 1 analisador, 2 diagnostico
    struct Row { bool header; int param; int x, y, w; std::string label; };
    struct Rect { int x = 0, y = 0, w = 0, h = 0; };

    UiHost& host;
    std::vector<std::vector<Page>> tabs;
    int tab = 0, page[4] { 0, 0, 0, 0 };
    int dragParam = -1, dragX0 = 0, dragW = 1, dropParam = -1; Rect dropRect;
    int presetSel = -1, presetScroll = 0;
    AnalyzerView view; float holdV[16][5]; long long holdT[16][5] {};
    std::vector<Row> rowCache; int cacheTab = -1, cachePage = -1;

    struct Geo { int lab, sx, sw; };
    static Geo geo (int w) { const bool narrow = w < 500; return { (int) (w * (narrow ? 0.40f : 0.33f)), (int) (w * (narrow ? 0.42f : 0.34f)), (int) (w * (narrow ? 0.44f : 0.52f)) }; }
    static bool inside (int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }
    static int estWidth (const std::string& s) { int n = 0; for (unsigned char ch : s) if ((ch & 0xC0) != 0x80) ++n; return n * 7; }
    const Page& currentPage() const { return tabs[(size_t) tab][(size_t) page[tab]]; }

    static std::vector<std::string> optionLabels (const ParamDef& d)
    {
        if (d.kind == 2) return d.choices;
        if (d.id == "bypass") return { "Processando", "Bypass" };
        if (d.id == "proc_on") return { "Passagem", "Processando" };
        if (d.id.rfind ("bm_on", 0) == 0) return { "Mudo", "Ligado" };
        return { "Desligado", "Ligado" };
    }
    static bool isRadio (const ParamDef& d) { return d.kind == 1 || (d.kind == 2 && d.choices.size() <= 3); }

    void build()
    {
        auto S = [] (const std::string& t, const std::vector<std::string>& ids, const std::vector<std::string>& labels = {})
        { Section s; s.title = t; s.labels = labels; for (auto& i : ids) { const int k = paramIndex (i); if (k >= 0) s.params.push_back (k); } return s; };
        auto n = [] (int i) { return std::to_string (i); };
        auto bands = [&] (const char* base) { std::vector<std::string> v; for (int i = 1; i <= 5; ++i) v.push_back (std::string (base) + n (i)); return v; };
        const std::vector<std::string> bl { "Banda 1", "Banda 2", "Banda 3", "Banda 4", "Banda 5" };

        std::vector<Page> proc;
        proc.push_back ({ "Menos-Mais", { S ("", { "less_more", "struct_mode" }) } });
        proc.push_back ({ "Realçador Estéreo", { S ("", { "st_mode", "st_amt", "st_ratio", "st_depth" }), S ("PRECODE", { "pc_width" }) } });
        proc.push_back ({ "AGC", { S ("AGC DE 2 BANDAS", { "agc_on", "agc_thr", "agc_rng", "agc_ratio", "agc_mk", "agc_xo" }),
                                   S ("MESTRE E GRAVES", { "agc_atk", "agc_rel", "agc_batk", "agc_brel", "agc_bthr" }),
                                   S ("JANELA E GATE", { "agc_win", "agc_winrel", "agc_gate", "agc_cpl" }) } });
        proc.push_back ({ "EQ", { S ("SHELF DE GRAVES", { "eq_on", "eq1_f", "eq1_g", "eq_slope" }),
                                  S ("EQ PARAMÉTRICO", { "eq2_f", "eq2_g", "eq2_q", "eq3_f", "eq3_g", "eq3_q", "eq4_f", "eq4_g", "eq4_q" }),
                                  S ("REALCE DE AGUDOS E VOZ", { "hf_on", "hf_tgt", "hf_max", "dj_bass" }),
                                  S ("GRAVES EXTRAS", { "bmono_on", "bmono_hz", "sub_amt" }) } });
        proc.push_back ({ "Multibanda", { S ("MULTIBANDA", { "mb_on", "mb_drive", "mb_relscale", "mb_knee" }),
                                          S ("EXPANSOR E GATE", { "mb_exp", "mb_gate" }), S ("PARALELO", { "mb_par", "mb_pmix" }),
                                          S ("CROSSOVERS", { "mb_x1", "mb_x2", "mb_x3", "mb_x4" }),
                                          S ("ACOPLAMENTO DE BANDAS", { "mb_c12", "mb_c23", "mb_c34", "mb_c43", "mb_c54" }) } });
        proc.push_back ({ "Compressores", { S ("LIMIARES", bands ("mb_thr"), bl), S ("RAZÕES", bands ("mb_rat"), bl),
                                            S ("ATAQUES", bands ("mb_atk"), bl), S ("RELEASES", bands ("mb_rel"), bl) } });
        proc.push_back ({ "Modo Fala", { S ("", { "sp_mode", "sp_thr", "sp_atk" }) } });
        proc.push_back ({ "Bandmix", { S ("GANHO DE SAÍDA", bands ("mb_gain"), bl), S ("LIGA / MUDO", bands ("bm_on"), bl) } });
        proc.push_back ({ "Limitação", { S ("CONTROLE DE LOUDNESS", { "ld_on", "ld_tgt", "ld_rng" }), S ("SEGURANÇA BS.1770", { "bs_on", "bs_tol" }),
                                         S ("CLIPPER DE GRAVES", { "bc_mode", "bc_db" }), S ("LIMITADOR DE HF", { "hf_lim" }),
                                         S ("LIMITADOR DE PICO", { "lim_ceil", "lim_rel", "lim_mode", "lim_tp" }), S ("PRECODE", { "pc_lp" }) } });
        proc.push_back ({ "2 Bandas", { S ("COMPRESSOR 2 BANDAS", { "tb_drive", "tb_x", "tb_rat", "tb_knee", "tb_atkb", "tb_atkm", "tb_rel", "tb_thrb", "tb_thrm", "tb_cpl", "tb_gate" }) } });
        tabs.push_back (proc);
        tabs.push_back ({});   // predefinicoes: tela propria
        std::vector<Page> io;
        io.push_back ({ "Entrada", { S ("", { "in_db", "dc", "hpf_on", "hpf_hz", "phase_rot" }) } });
        io.push_back ({ "Passagem", { S ("", { "bypass", "proc_on", "pass_db" }) } });
        io.push_back ({ "Teste", { S ("", { "tst_on", "tst_hz", "tst_db" }) } });
        Page an { "Analisador", {}, 1 }; io.push_back (an);
        tabs.push_back (io);
        std::vector<Page> sys; Page di { "Diagnóstico", {}, 2 }; sys.push_back (di);
        tabs.push_back (sys);
    }

    //------------------------------------------------------------------ layout de linhas
    const std::vector<Row>& rows()
    {
        if (cacheTab == tab && cachePage == page[tab]) return rowCache;
        cacheTab = tab; cachePage = page[tab]; rowCache.clear();
        const Page& pg = currentPage(); if (pg.special != 0) return rowCache;
        const auto& secs = pg.sections; const int n = (int) secs.size();
        std::vector<int> h; int total = 0;
        for (auto& s : secs) { const int k = (s.title.empty() ? 0 : 1) + (int) s.params.size(); h.push_back (k); total += k; }
        int brk = n;   // indice onde comeca a 2a coluna
        if (total > ui::maxRows)
        {
            int best = 1 << 30;
            for (int b = 1; b < n; ++b)
            { int a = 0, c = 0; for (int i = 0; i < b; ++i) a += h[(size_t) i]; for (int i = b; i < n; ++i) c += h[(size_t) i];
              if (std::max (a, c) < best) { best = std::max (a, c); brk = b; } }
        }
        const int cx0 = 165, single = 567, colW = 455;
        int row = 0, col = 0;
        for (int si = 0; si < n; ++si)
        {
            if (si == brk) { col = 1; row = 0; }
            const int x = brk < n ? (col == 0 ? cx0 : cx0 + colW + 15) : cx0, w = brk < n ? colW : single;
            if (! secs[(size_t) si].title.empty()) { rowCache.push_back ({ true, -1, x, ui::contentY + row * ui::rowStep, w, secs[(size_t) si].title }); ++row; }
            for (size_t i = 0; i < secs[(size_t) si].params.size(); ++i)
            {
                const int p = secs[(size_t) si].params[i];
                const std::string lab = i < secs[(size_t) si].labels.size() ? secs[(size_t) si].labels[i] : paramDefs()[(size_t) p].label();
                rowCache.push_back ({ false, p, x, ui::contentY + row * ui::rowStep, w, lab }); ++row;
            }
        }
        return rowCache;
    }
    void dragTo (int x) { const auto& d = paramDefs()[(size_t) dragParam]; host.set (dragParam, d.fromNorm ((float) (x - dragX0) / (float) std::max (1, dragW))); }

    //------------------------------------------------------------------ faixas fixas
    void paintStatus (Canvas& c)
    {
        using namespace ui;
        c.fillRect (0, 0, W, statusH, bgSide);
        c.text ("MGA PROCESSADOR", 6, 0, 220, statusH, white, 12, true, 0);
        const int dv[] { 232, 336, 396, 770, 930 };
        for (int x : dv) c.fillRect (x, 0, 1, statusH, 0x3A3C39);
        c.text ("Entrada: Estéreo", 236, 0, 100, statusH, white, 12, false, 1);
        const bool sp = host.meters().speech.load() > 0.5f;
        c.text (sp ? "Fala" : "Música", 340, 0, 56, statusH, white, 12, false, 1);
        c.text ("Predefinição ativa: " + presets()[(size_t) host.program()].name, 404, 0, 360, statusH, white, 12, false, 0);
        c.text (host.formatName() + "  |  " + std::to_string (host.latency()) + " amostras", 774, 0, 152, statusH, dim, 11, false, 1);
        const std::time_t t = std::time (nullptr); char buf[48]; std::tm tmv {};
#if defined (_WIN32)
        localtime_s (&tmv, &t);
#else
        localtime_r (&t, &tmv);
#endif
        std::strftime (buf, sizeof buf, "%d/%m/%Y  %H:%M:%S", &tmv);
        c.text (buf, 934, 0, 162, statusH, white, 11, false, 1);
    }

    // posicao 0..1 (0 = topo da escala) de um valor, interpolando entre rotulos igualmente espacados
    static float tickPos (const std::vector<float>& ticks, float v)
    {
        const int n = (int) ticks.size();
        const bool desc = ticks.front() > ticks.back();
        if (desc ? v >= ticks.front() : v <= ticks.front()) return 0.0f;
        if (desc ? v <= ticks.back() : v >= ticks.back()) return 1.0f;
        for (int i = 0; i + 1 < n; ++i)
        {
            const float a = ticks[(size_t) i], b = ticks[(size_t) i + 1];
            if (desc ? (v <= a && v >= b) : (v >= a && v <= b)) return ((float) i + (v - a) / (b - a)) / (float) (n - 1);
        }
        return 1.0f;
    }

    struct MeterGroup { std::string title; std::vector<float> ticks; int n; float v[5]; std::string labels[5]; bool fromTop; Color col; bool hold; int gate; };

    void paintMeters (Canvas& c)
    {
        using namespace ui;
        const Meters& m = host.meters();
        c.fillRect (0, meterTop, W, meterBot - meterTop, bgContent);
        const bool two = m.structure.load() > 0.5f;
        const float target = host.get (paramIndex ("ld_tgt"));
        const std::vector<float> tIn { 0, -3, -6, -9, -12, -15, -18, -24, -30, -36 }, tOut { 3, 0, -3, -6, -9, -12, -15, -18, -24, -30 },
            tGr { 0, 3, 6, 9, 12, 15, 18, 21, 24 }, tHf { 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 }, tLim { 0, 2, 4, 6, 8, 10, 12 }, tLu { 6, 3, 0, -3, -6, -9, -12, -15 };
        std::vector<MeterGroup> g;
        g.push_back ({ "Entrada", tIn, 2, { m.inL.load(), m.inR.load() }, { "L", "R" }, false, yellow, true, 0 });
        g.push_back ({ "AGC", tGr, 2, { m.agcB.load(), m.agcGr.load() }, { "G", "M" }, true, barBlue, true, 1 });
        g.push_back ({ "Realce HF", tHf, 2, { m.hfBoost.load(), m.hfBoost.load() }, { "L", "R" }, false, orange, false, 0 });
        if (two) g.push_back ({ "Redução 2 bandas", tGr, 2, { m.mb[0].load(), m.mb[1].load() }, { "G", "M" }, true, barBlue, true, 2 });
        else g.push_back ({ "Redução de ganho MB", tGr, 5, { m.mb[0].load(), m.mb[1].load(), m.mb[2].load(), m.mb[3].load(), m.mb[4].load() }, { "1", "2", "3", "4", "5" }, true, barBlue, true, 2 });
        g.push_back ({ "Limitador", tLim, 2, { -m.limGr.load(), m.bassGr.load() }, { "A", "G" }, true, barBlue, true, 0 });
        g.push_back ({ "GR", tLim, 1, { m.ldGr.load() }, { "dB" }, true, barBlue, false, 0 });
        g.push_back ({ "BS.1770 I/S", tLu, 1, { m.shortT.load() - target }, { "LU" }, false, green, false, 0 });
        g.push_back ({ "Saída", tOut, 2, { m.outL.load(), m.outR.load() }, { "L", "R" }, false, yellow, true, 0 });

        const int top = 40, bot = 180, hgt = bot - top; int x = 8; int gi = 0;
        const long long now = ChangeTracker::nowMs();
        for (auto& mg : g)
        {
            const int scaleW = 34, barW = 13, gap = 8, gw = scaleW + mg.n * (barW + gap);
            c.text (mg.title, x, 22, std::max (gw, 70), 16, white, 11, false, 0);
            const int nt = (int) mg.ticks.size();
            for (int i = 0; i < nt; ++i)
            {
                const int y = top + (int) ((float) hgt * (float) i / (float) (nt - 1));
                char b[16]; std::snprintf (b, sizeof b, "%.0f", (double) mg.ticks[(size_t) i]);
                c.text (std::string (b) + " --", x, y - 7, scaleW - 2, 14, white, 10, false, 2);
            }
            for (int i = 0; i < mg.n; ++i)
            {
                const int bx = x + scaleW + i * (barW + gap);
                c.fillRect (bx, top, barW, hgt, black);
                const float pos = tickPos (mg.ticks, mg.v[i]);
                const int len = (int) ((float) hgt * (mg.fromTop ? pos : 1.0f - pos));
                if (mg.fromTop) c.fillRect (bx, top, barW, len, mg.col); else c.fillRect (bx, bot - len, barW, len, mg.col);
                if (mg.hold)   // marca de pico (hold)
                {
                    float& hv = holdV[gi][i]; long long& ht = holdT[gi][i];
                    const bool better = mg.fromTop ? (mg.v[i] > hv || hv < -500) : (mg.v[i] > hv || hv < -500);
                    if (better || now - ht > 1500) { hv = mg.v[i]; ht = now; }
                    const float hp = tickPos (mg.ticks, hv); const int hy = mg.fromTop ? top + (int) (hgt * hp) : bot - (int) (hgt * (1.0f - hp));
                    c.fillRect (bx, std::max (top, std::min (bot - 1, hy)), barW, 1, mg.fromTop ? 0x9DB4F0 : 0xFFF2A8);
                }
                c.text (mg.labels[i], bx - 6, bot + 3, barW + 12, 14, white, 11, false, 1);
            }
            if (mg.gate > 0)   // "GATED" quando o gate esta ativo
            {
                const bool on = mg.gate == 1 ? m.agcGate.load() > 0.5f : m.mbGate.load() > 0.5f;
                const char* ch[5] { "G", "A", "T", "E", "D" };
                const int gx = x + scaleW + (mg.n == 5 ? 2 : 0) * (barW + gap) + barW;   // na fresta entre barras
                for (int k = 0; k < 5; ++k) c.text (ch[k], gx - 1, top + 22 + k * 11, gap + 2, 11, on ? hot : 0x33362F, 9, true, 1);
            }
            x += gw + 16; ++gi;
        }
        // espectro compacto no espaco livre do cabecalho
        const int sx = std::max (x + 6, 760), sw = W - sx - 12;
        if (sw > 120)
        {
            view.update (host.analyzer(), host.sampleRate());
            c.fillRect (sx, top, sw, hgt, black);
            drawSpectrum (c, sx, top, sw, hgt, false);
            c.text ("Espectro (saída)", sx, 22, sw, 16, white, 11, false, 0);
        }
    }

    void drawSpectrum (Canvas& c, int x, int y, int w, int h, bool grid)
    {
        using namespace ui;
        if (grid)
        {
            for (int db = 0; db >= -90; db -= 20) { const int yy = y + (int) (h * (-db / 90.0f)); c.fillRect (x, yy, w, 1, 0x3A3D39); c.text (std::to_string (db), x + 3, yy - 12, 40, 12, dim, 10, false, 0); }
            for (double f : { 50.0, 100.0, 500.0, 1000.0, 5000.0, 10000.0, 20000.0 })
            { const int xx = x + (int) (w * std::log (f / 20.0) / std::log (1000.0)); c.fillRect (xx, y, 1, h, 0x3A3D39);
              c.text (f >= 1000 ? std::to_string ((int) (f / 1000)) + "k" : std::to_string ((int) f), xx - 16, y + h + 2, 32, 12, dim, 10, false, 1); }
        }
        const int P = AnalyzerView::P;
        auto curve = [&] (const std::vector<float>& s, Color col, int th)
        {
            std::vector<int> xy; for (int i = 0; i < P; ++i) { xy.push_back (x + w * i / (P - 1)); xy.push_back (y + (int) (h * clampf (-s[(size_t) i] / 90.0f, 0.0f, 1.0f))); }
            c.polyline (xy, col, th);
        };
        curve (view.specIn, 0x6A6C69, 1); curve (view.specOut, green, 2);
    }

    void paintTabs (Canvas& c)
    {
        using namespace ui;
        c.fillRect (0, meterBot, W, H - meterBot, bgContent);
        c.fillRect (0, meterBot, sideW, H - meterBot, bgSide);
        // Identidade visual MGA Encoder: fundo violeta, ondas azuis, núcleo branco e sinal vermelho.
        c.fillRect (14, tabY + 2, 30, 26, 0x382B83);
        auto arc = [&] (int radius, int start, int end, Color color, int thickness)
        {
            std::vector<int> points;
            for (int deg = start; deg <= end; deg += 12)
            {
                const float a = (float) deg * 3.14159265f / 180.0f;
                points.push_back (29 + (int) std::lround (radius * std::cos (a)));
                points.push_back (tabY + 15 + (int) std::lround (radius * std::sin (a)));
            }
            c.polyline (points, color, thickness);
        };
        arc (11, 125, 235, 0x66BCEB, 2);
        arc (8, 125, 235, 0x66BCEB, 2);
        arc (5, 125, 235, 0x66BCEB, 2);
        c.circle (29, tabY + 15, 3, 0xFFFFFF, true);
        c.circle (40, tabY + 24, 4, 0xFF4057, true);
        c.text ("MGA", 50, tabY + 2, 90, 12, white, 12, true, 0);
        c.text ("Processador", 50, tabY + 14, 96, 13, white, 10, false, 0);
        static const char* names[4] { "Parâmetros de Processamento", "Predefinições", "Configuração de E/S", "Sistema" };
        static const int wd[4] { 236, 130, 190, 90 };
        int px = 160;
        for (int i = 0; i < 4; ++i)
        {
            if (i == tab) c.fillRect (px, tabY, wd[i], tabH, blue);
            c.text (names[i], px, tabY, wd[i], tabH, white, 14, false, 1);
            px += wd[i] + 8;
        }
    }

    void paintSidebar (Canvas& c)
    {
        using namespace ui;
        const auto& pgs = tabs[(size_t) tab];
        for (size_t i = 0; i < pgs.size(); ++i)
        {
            const int y = contentY - 4 + (int) i * 30;
            if ((int) i == page[tab]) c.fillRect (0, y, sideW - 3, 28, blue);
            c.text (pgs[i].title, 16, y, sideW - 20, 28, white, 14, false, 0);
        }
    }

    void paintParams (Canvas& c)
    {
        using namespace ui;
        const auto& ch = host.changes();
        for (auto& r : rows())
        {
            if (r.header) { c.text (r.label, r.x, r.y, r.w, rowH, white, 14, true, 0); continue; }
            const auto& d = paramDefs()[(size_t) r.param]; const float v = host.get (r.param), glow = ch.glow (r.param);
            const Color bg = glow > 0 ? mix (bgRow, hot, 0.65f * glow) : bgRow;
            c.fillRect (r.x, r.y, r.w, rowH, bg);
            const Geo gm = geo (r.w);
            c.text (r.label, r.x + 12, r.y, gm.lab, rowH, white, 13, false, 0);
            const int cx = r.x + gm.sx, cw = gm.sw;
            if (d.kind == 0)
            {
                c.fillRect (cx, r.y + rowH / 2 - 1, cw, 2, track);
                const int kx = cx + (int) (cw * d.toNorm (v));
                c.fillRect (kx - 3, r.y + 4, 7, rowH - 8, white);
                c.text (d.display (v), r.x + r.w - 76, r.y, 66, rowH, white, 13, false, 2);
            }
            else if (isRadio (d))
            {
                const auto opts = optionLabels (d); const int sel = (int) std::lround (v); int ox = cx;
                for (size_t i = 0; i < opts.size(); ++i)
                {
                    c.circle (ox + 8, r.y + rowH / 2, 6, white, false);
                    if ((int) i == sel) c.circle (ox + 8, r.y + rowH / 2, 3, white, true);
                    const int ow = 26 + estWidth (opts[i]);
                    c.text (opts[i], ox + 20, r.y, ow, rowH, white, 13, false, 0);
                    ox += ow + 18;
                }
            }
            else
            {
                const int bw = std::min (260, r.w - gm.sx - 8);
                c.fillRect (cx, r.y + 3, bw, rowH - 6, lightBox);
                c.text (d.display (v), cx + 8, r.y + 3, bw - 28, rowH - 6, ink, 13, false, 0);
                c.text ("▾", cx + bw - 20, r.y + 3, 16, rowH - 6, ink, 13, false, 1);
            }
        }
    }

    void paintDropdown (Canvas& c)
    {
        using namespace ui;
        const auto& d = paramDefs()[(size_t) dropParam]; const int cur = (int) std::lround (host.get (dropParam));
        for (size_t i = 0; i < d.choices.size(); ++i)
        {
            const int y = dropRect.y + 22 * (int) i;
            c.fillRect (dropRect.x, y, dropRect.w, 22, (int) i == cur ? blue : lightBox);
            c.text (d.choices[i], dropRect.x + 8, y, dropRect.w - 12, 22, (int) i == cur ? white : ink, 13, false, 0);
        }
        c.frameRect (dropRect.x, dropRect.y, dropRect.w, 22 * (int) d.choices.size(), 0x606260);
    }

    //------------------------------------------------------------------ predefinicoes
    void presetsMouse (int x, int y, bool dbl)
    {
        const int lx = 173, ly = 262, lw = 340, rh = 20;
        if (inside (x, y, lx, ly, lw, rh * 16))
        {
            const int i = presetScroll + (y - ly) / rh;
            if (i >= 0 && i < (int) presets().size()) { presetSel = i; if (dbl) host.setProgram (i); }
            return;
        }
        if (inside (x, y, lx, ly + rh * 16 + 12, 220, 30) && presetSel >= 0) host.setProgram (presetSel);
    }
    void paintPresets (Canvas& c)
    {
        using namespace ui;
        const auto& ps = presets(); const int lx = 173, ly = 262, lw = 340, rh = 20;
        if (presetSel < 0) presetSel = host.program();
        c.fillRect (lx, ly, lw, rh * 16, bgRow);
        for (int k = 0; k < 16; ++k)
        {
            const int i = presetScroll + k; if (i >= (int) ps.size()) break;
            const int y = ly + k * rh;
            if (i == presetSel) c.fillRect (lx, y, lw, rh, blue);
            c.text ((i == host.program() ? "● " : "   ") + ps[(size_t) i].name, lx + 4, y, lw - 12, rh, white, 13, false, 0);
        }
        const int total = (int) ps.size();   // barra de rolagem
        if (total > 16) { const int th = std::max (24, rh * 16 * 16 / total), ty = ly + (rh * 16 - th) * presetScroll / std::max (1, total - 16); c.fillRect (lx + lw - 6, ty, 5, th, 0x7C7E7B); }
        const int by = ly + rh * 16 + 12;
        c.fillRect (lx, by, 220, 30, bgRow);
        c.text ("Recarregar Predefinição", lx, by, 220, 30, presetSel >= 0 ? white : dim, 14, false, 1);
        c.fillRect (lx, by + 42, lw, 24, lightBox);
        c.text (ps[(size_t) host.program()].name, lx + 6, by + 42, lw - 12, 24, ink, 13, false, 0);

        // painel de descricao
        const int px = 540, pw = W - px - 16; const auto& sel = ps[(size_t) presetSel];
        c.text (sel.name, px, 262, pw, 28, white, 18, true, 0);
        std::string line, word, text = sel.desc; int yy = 296; std::vector<std::string> lines;
        for (size_t i = 0; i <= text.size(); ++i)
        {
            if (i == text.size() || text[i] == ' ')
            { if (c.textWidth (line + (line.empty() ? "" : " ") + word, 14, false) > pw && ! line.empty()) { lines.push_back (line); line = word; } else line += (line.empty() ? "" : " ") + word; word.clear(); }
            else word += text[i];
        }
        if (! line.empty()) lines.push_back (line);
        for (auto& l : lines) { c.text (l, px, yy, pw, 20, white, 14, false, 0); yy += 22; }
        yy += 10;
        const auto vals = presetValues (presetSel); const auto def = defaultValues(); int cnt = 0;
        c.text ("Ajustes que esta predefinição altera em relação ao padrão:", px, yy, pw, 20, dim, 12, false, 0); yy += 24;
        for (size_t i = 0; i < vals.size() && yy < H - 20; ++i)
            if (std::fabs (vals[i] - def[i]) > 1e-4f)
            { const auto& d = paramDefs()[i]; ++cnt;
              c.text (d.name, px, yy, pw * 3 / 5, 17, white, 12, false, 0); c.text (d.display (vals[i]), px + pw * 3 / 5, yy, pw * 2 / 5, 17, 0xE8C070, 12, false, 0); yy += 17; }
        if (cnt == 0) c.text ("(nenhum: é o ponto de partida)", px, yy, pw, 17, dim, 12, false, 0);
    }

    //------------------------------------------------------------------ analisador e diagnostico
    void paintAnalyzer (Canvas& c)
    {
        using namespace ui;
        view.update (host.analyzer(), host.sampleRate());
        const int y0 = 270, h = 370;
        c.text ("Osciloscópio (saída)", 165, 246, 340, 20, white, 14, true, 0);
        c.fillRect (165, y0, 350, h, black);
        const int cy = y0 + h / 2, amp = h / 2 - 8; c.fillRect (165, cy, 350, 1, 0x3A3D39);
        std::vector<int> xy; const int n = (int) view.scope.size();
        for (int i = 0; i < n; ++i) { xy.push_back (170 + 340 * i / (n - 1)); xy.push_back (cy - (int) (amp * clampf (view.scope[(size_t) i], -1.0f, 1.0f))); }
        c.polyline (xy, yellow, 1);
        c.text ("Analisador de espectro (verde = saída, cinza = entrada)", 540, 246, 540, 20, white, 14, true, 0);
        c.fillRect (540, y0, W - 556, h, black);
        drawSpectrum (c, 540, y0, W - 556, h - 16, true);
    }
    void paintSysInfo (Canvas& c)
    {
        using namespace ui;
        const Meters& m = host.meters();
        const double fs = host.sampleRate();
        const std::vector<std::pair<std::string, std::string>> info {
            { "Produto", "MGA Processador" }, { "Formato", host.formatName() },
            { "Taxa de amostragem", std::to_string ((int) fs) + " Hz" },
            { "Latência", std::to_string (host.latency()) + " amostras (" + std::to_string ((int) (1000.0 * host.latency() / std::max (1.0, fs))) + " ms)" },
            { "Estrutura ativa", m.structure.load() > 0.5f ? "Duas bandas (purista)" : "Cinco bandas" },
            { "Detector fala/música", m.speech.load() > 0.5f ? "Fala" : "Música" },
            { "Gate do AGC", m.agcGate.load() > 0.5f ? "Ativo" : "Inativo" }, { "Gate do multibanda", m.mbGate.load() > 0.5f ? "Ativo" : "Inativo" },
            { "Predefinição ativa", presets()[(size_t) host.program()].name },
            { "Parâmetros", std::to_string (paramDefs().size()) + " | predefinições: " + std::to_string (presets().size()) } };
        int y = contentY;
        for (auto& kv : info)
        {
            c.fillRect (165, y, 567, rowH, bgRow);
            c.text (kv.first, 177, y, 200, rowH, white, 13, false, 0); c.text (kv.second, 380, y, 340, rowH, white, 13, false, 0); y += rowStep;
        }
    }
};
} // namespace opx
