// Tabela de parametros e presets compartilhada entre o VST3 (JUCE) e o VST2 (wrapper proprio). Apenas std.
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "Dsp.h"

namespace opx
{
struct ParamDef
{
    std::string id, name;
    int kind = 0;                       // 0 = float, 1 = bool, 2 = choice
    float lo = 0, hi = 1, def = 0, step = 0.01f, skew = 1;
    std::vector<std::string> choices;

    float toNorm (float v) const
    {
        if (kind != 0) { const float c = kind == 1 ? 1.0f : (float) choices.size() - 1.0f; return c > 0 ? clampf (v / c, 0, 1) : 0; }
        float p = clampf ((v - lo) / (hi - lo), 0.0f, 1.0f);
        if (skew != 1.0f && p > 0.0f) p = std::pow (p, skew);
        return p;
    }
    float fromNorm (float n) const
    {
        n = clampf (n, 0.0f, 1.0f);
        if (kind != 0) { const float c = kind == 1 ? 1.0f : (float) choices.size() - 1.0f; return std::round (n * c); }
        if (skew != 1.0f) n = std::pow (n, 1.0f / skew);
        float v = lo + n * (hi - lo);
        if (step > 0) v = lo + std::round ((v - lo) / step) * step;
        return clampf (v, lo, hi);
    }
    std::string display (float v) const
    {
        if (kind == 1) return v > 0.5f ? "On" : "Off";
        if (kind == 2) { const int i = (int) std::lround (v); return choices.empty() ? "" : choices[(size_t) std::max (0, std::min (i, (int) choices.size() - 1))]; }
        char buf[32];
        std::snprintf (buf, sizeof buf, step >= 1.0f ? "%.0f" : (hi - lo <= 12 ? "%.2f" : "%.1f"), (double) v);
        return buf;
    }
};

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = []
    {
        std::vector<ParamDef> d;
        auto F = [&] (std::string id, std::string name, float lo, float hi, float def, float step = 0.01f, float skew = 1.0f)
        { ParamDef p; p.id = id; p.name = name; p.kind = 0; p.lo = lo; p.hi = hi; p.def = def; p.step = step; p.skew = skew; d.push_back (p); };
        auto B = [&] (std::string id, std::string name, bool def)
        { ParamDef p; p.id = id; p.name = name; p.kind = 1; p.lo = 0; p.hi = 1; p.def = def ? 1.f : 0.f; p.step = 1; d.push_back (p); };
        auto C = [&] (std::string id, std::string name, std::vector<std::string> ch, int def)
        { ParamDef p; p.id = id; p.name = name; p.kind = 2; p.lo = 0; p.hi = (float) ch.size() - 1; p.def = (float) def; p.step = 1; p.choices = ch; d.push_back (p); };
        auto N = [] (int i) { return std::to_string (i); };

        F ("in_db", "Input Reference (dB)", -24, 24, 0, 0.1f);
        F ("less_more", "Less-More", 0, 10, 5, 0.1f);
        B ("dc", "DC Removal (0.1 Hz)", true);
        B ("proc_on", "Processing ON (off = Pass-through)", true);
        F ("pass_db", "Pass-through Gain (dB)", -12, 12, 0, 0.1f);

        B ("hpf_on", "Bass HPF On", true);
        F ("hpf_hz", "Bass HPF Freq (Hz)", 15, 120, 30, 1, 0.5f);
        B ("bmono_on", "Bass Mono On", false);
        C ("bmono_hz", "Bass Mono Crossover", { "80 Hz", "100 Hz" }, 0);
        F ("sub_amt", "Subharmonic Synth", 0, 1, 0, 0.01f);
        B ("eq_on", "Parametric EQ On", true);
        const float ef[4] { 100, 400, 2000, 8000 };
        const char* en[4] { "EQ1 LowShelf", "EQ2 Peak", "EQ3 Peak", "EQ4 HighShelf" };
        for (int i = 0; i < 4; ++i)
        {
            F ("eq" + N (i + 1) + "_f", std::string (en[i]) + " Freq", 20, 18000, ef[i], 1, 0.35f);
            F ("eq" + N (i + 1) + "_g", std::string (en[i]) + " Gain", -12, 12, 0, 0.1f);
            F ("eq" + N (i + 1) + "_q", std::string (en[i]) + " Q", 0.3f, 4, 0.7f, 0.01f);
        }
        C ("st_mode", "Stereo Enhancer", { "Off", "Narrow", "Wide", "Auto (R-silence)" }, 0);
        F ("st_amt", "Stereo Enhancer Amount", 0, 1, 0.5f, 0.01f);
        B ("hf_on", "HF Enhancer On", false);
        F ("hf_tgt", "HF Enhancer Target (dB HF/BB)", -30, -6, -16, 0.1f);
        F ("hf_max", "HF Enhancer Max Boost (dB)", 0, 12, 6, 0.1f);

        B ("agc_on", "AGC On", true);
        F ("agc_thr", "AGC Threshold (dB)", -50, -10, -30, 0.1f);
        F ("agc_rng", "AGC Range (dB, max 25)", 0, 25, 25, 0.1f);
        F ("agc_ratio", "AGC Ratio", 1, 20, 8, 0.1f, 0.5f);
        F ("agc_mk", "AGC Makeup (dB)", 0, 25, 10, 0.1f);
        F ("agc_xo", "AGC Crossover (Hz)", 80, 500, 200, 1);
        F ("agc_win", "AGC Window (dB)", 0, 10, 3, 0.1f);
        F ("agc_atk", "AGC Attack (ms)", 20, 2000, 200, 1, 0.4f);
        F ("agc_rel", "AGC Release (ms)", 200, 10000, 2500, 1, 0.4f);
        F ("agc_gate", "AGC Gate (dB)", -80, -30, -55, 0.1f);
        F ("agc_cpl", "AGC Band Coupling (dB)", 0, 25, 10, 0.1f);

        B ("mb_on", "5-Band Compressor On", true);
        B ("mb_par", "Compressor Parallel Mode", false);
        F ("mb_pmix", "Parallel Dry Level", 0, 1, 1, 0.01f);
        const float xf[4] { 150, 600, 2200, 7500 };
        for (int i = 0; i < 4; ++i) F ("mb_x" + N (i + 1), "MB Crossover " + N (i + 1) + " (Hz)", 40, 16000, xf[i], 1, 0.35f);
        const float thr[5] { -22, -24, -26, -28, -30 }, atk[5] { 20, 12, 8, 5, 3 }, rel[5] { 250, 180, 140, 110, 90 };
        for (int i = 0; i < 5; ++i)
        {
            const std::string n = N (i + 1), b = "MB" + n + " ";
            F ("mb_thr" + n, b + "Threshold (dB)", -60, 0, thr[i], 0.1f);
            F ("mb_rat" + n, b + "Ratio", 1, 20, 3, 0.1f, 0.5f);
            F ("mb_atk" + n, b + "Attack (ms)", 0.5f, 200, atk[i], 0.1f, 0.4f);
            F ("mb_rel" + n, b + "Release (ms)", 10, 2000, rel[i], 1, 0.4f);
            F ("mb_gain" + n, b + "Gain (dB)", -12, 12, 0, 0.1f);
        }
        F ("mb_knee", "MB Knee (dB)", 0, 24, 6, 0.1f);
        F ("mb_cpl", "MB Band Coupling (dB, 20=off)", 0, 20, 20, 0.1f);

        B ("ld_on", "Loudness Control On", true);
        F ("ld_tgt", "Target Loudness (LUFS)", -36, -6, -23, 0.1f);
        F ("ld_rng", "Loudness Max Boost (dB)", 0, 20, 15, 0.1f);
        B ("bs_on", "BS.1770 Safety Limiter On", true);
        F ("bs_tol", "BS.1770 Safety Tolerance (LU)", 0, 3, 0, 0.1f);

        F ("lim_ceil", "100% Output Level (dBFS)", -12, 0, -1, 0.1f);
        F ("lim_rel", "Limiter Release (ms)", 10, 500, 80, 1, 0.5f);
        C ("lim_mode", "Limiter Mode", { "Standard", "MX-style (band-split)" }, 1);
        return d;
    }();
    return defs;
}

inline int paramIndex (const std::string& id)
{
    static const std::unordered_map<std::string, int> m = [] { std::unordered_map<std::string, int> r;
        const auto& d = paramDefs(); for (size_t i = 0; i < d.size(); ++i) r[d[i].id] = (int) i; return r; }();
    auto it = m.find (id);
    return it == m.end() ? -1 : it->second;
}

inline std::vector<float> defaultValues()
{
    std::vector<float> v; for (auto& d : paramDefs()) v.push_back (d.def); return v;
}

// ---- Presets ----
using KV = std::vector<std::pair<std::string, float>>;
struct Preset { std::string name; KV v; };

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p = []
    {
        std::vector<Preset> r;
        auto all5 = [] (KV& k, const std::string& base, float v) { for (int i = 1; i <= 5; ++i) k.push_back ({ base + std::to_string (i), v }); };
        auto add = [&] (const char* n, auto fn) { KV k; fn (k); r.push_back ({ n, k }); };

        add ("Generic - Medium", [] (KV&) {});
        add ("Generic - Open (Less Processing)", [&] (KV& k) { k.push_back ({ "less_more", 2.5f }); all5 (k, "mb_rat", 2.0f); k.push_back ({ "agc_ratio", 4.0f }); k.push_back ({ "ld_tgt", -20.0f }); });
        add ("Generic - Dense (More Processing)", [&] (KV& k) { k.push_back ({ "less_more", 7.0f }); all5 (k, "mb_rat", 4.5f); k.push_back ({ "hf_on", 1 }); k.push_back ({ "ld_tgt", -16.0f }); });
        add ("Pop / CHR", [&] (KV& k) { k.push_back ({ "less_more", 7.5f }); all5 (k, "mb_rat", 4.0f); k.push_back ({ "sub_amt", 0.25f }); k.push_back ({ "eq1_g", 2.0f }); k.push_back ({ "eq4_g", 1.5f }); k.push_back ({ "hf_on", 1 }); k.push_back ({ "st_mode", 1 }); k.push_back ({ "ld_tgt", -14.0f }); });
        add ("Rock / Alternative", [&] (KV& k) { k.push_back ({ "less_more", 6.5f }); all5 (k, "mb_rat", 3.5f); k.push_back ({ "eq2_g", -1.5f }); k.push_back ({ "eq3_g", 1.0f }); k.push_back ({ "ld_tgt", -15.0f }); });
        add ("Urban / Hip-Hop (Bass Focus)", [&] (KV& k) { k.push_back ({ "less_more", 7.0f }); k.push_back ({ "sub_amt", 0.5f }); k.push_back ({ "bmono_on", 1 }); k.push_back ({ "eq1_g", 3.0f }); k.push_back ({ "mb_rat1", 4.0f }); k.push_back ({ "ld_tgt", -14.0f }); });
        add ("Adult Contemporary", [&] (KV& k) { k.push_back ({ "less_more", 5.0f }); all5 (k, "mb_rat", 2.8f); k.push_back ({ "st_mode", 1 }); k.push_back ({ "ld_tgt", -18.0f }); });
        add ("Talk / News (Voice)", [&] (KV& k) { k.push_back ({ "less_more", 6.0f }); k.push_back ({ "hpf_hz", 80.0f }); k.push_back ({ "eq2_f", 250.0f }); k.push_back ({ "eq2_g", -2.0f }); k.push_back ({ "eq3_f", 3000.0f }); k.push_back ({ "eq3_g", 2.0f }); k.push_back ({ "st_mode", 0 }); all5 (k, "mb_rat", 4.0f); k.push_back ({ "agc_atk", 100.0f }); k.push_back ({ "ld_tgt", -18.0f }); });
        add ("Classical / Jazz (Open)", [&] (KV& k) { k.push_back ({ "less_more", 1.5f }); k.push_back ({ "agc_rng", 12.0f }); k.push_back ({ "mb_par", 1 }); all5 (k, "mb_rat", 1.8f); k.push_back ({ "ld_tgt", -23.0f }); k.push_back ({ "lim_ceil", -1.0f }); });
        add ("Streaming -14 LUFS", [] (KV& k) { k.push_back ({ "ld_tgt", -14.0f }); k.push_back ({ "lim_ceil", -1.0f }); k.push_back ({ "bs_on", 1 }); });
        add ("EBU R128 (-23 LUFS)", [] (KV& k) { k.push_back ({ "ld_tgt", -23.0f }); k.push_back ({ "lim_ceil", -1.0f }); k.push_back ({ "bs_on", 1 }); k.push_back ({ "bs_tol", 0.5f }); });
        add ("ATSC A/85 (-24 LKFS)", [] (KV& k) { k.push_back ({ "ld_tgt", -24.0f }); k.push_back ({ "lim_ceil", -2.0f }); k.push_back ({ "bs_on", 1 }); k.push_back ({ "bs_tol", 1.0f }); });
        add ("Mastering - Gentle (no AGC)", [&] (KV& k) { k.push_back ({ "agc_on", 0 }); k.push_back ({ "mb_par", 1 }); all5 (k, "mb_rat", 2.0f); k.push_back ({ "mb_knee", 12.0f }); k.push_back ({ "mb_cpl", 6.0f }); k.push_back ({ "ld_on", 0 }); k.push_back ({ "bs_on", 0 }); k.push_back ({ "in_db", 3.0f }); k.push_back ({ "lim_ceil", -0.3f }); k.push_back ({ "hpf_on", 0 }); });
        add ("Mastering - Punch (no AGC)", [&] (KV& k) { k.push_back ({ "agc_on", 0 }); k.push_back ({ "mb_par", 1 }); all5 (k, "mb_rat", 3.5f); all5 (k, "mb_atk", 25.0f); k.push_back ({ "mb_knee", 8.0f }); k.push_back ({ "mb_cpl", 5.0f }); k.push_back ({ "ld_on", 0 }); k.push_back ({ "bs_on", 0 }); k.push_back ({ "in_db", 5.0f }); k.push_back ({ "lim_ceil", -0.3f }); k.push_back ({ "hpf_on", 0 }); });
        add ("Peak Limiter Only", [] (KV& k) { k.push_back ({ "agc_on", 0 }); k.push_back ({ "mb_on", 0 }); k.push_back ({ "ld_on", 0 }); k.push_back ({ "bs_on", 0 }); k.push_back ({ "eq_on", 0 }); k.push_back ({ "hpf_on", 0 }); k.push_back ({ "lim_ceil", -1.0f }); k.push_back ({ "lim_rel", 60.0f }); });
        return r;
    }();
    return p;
}

// Valores (ordem de paramDefs) de um preset: padroes + overrides
inline std::vector<float> presetValues (int index)
{
    auto v = defaultValues();
    const auto& ps = presets();
    if (index >= 0 && index < (int) ps.size())
        for (auto& kv : ps[(size_t) index].v) { const int i = paramIndex (kv.first); if (i >= 0) v[(size_t) i] = kv.second; }
    return v;
}

// Converte o vetor de valores no struct de parametros do motor
inline Params buildParams (const std::vector<float>& vals)
{
    auto f = [&] (const std::string& id) { const int i = paramIndex (id); return i >= 0 ? vals[(size_t) i] : 0.0f; };
    auto b = [&] (const std::string& id) { return f (id) > 0.5f; };
    auto n = [] (int i) { return std::to_string (i); };
    Params p;
    p.inDb = f ("in_db"); p.lessMore = f ("less_more"); p.dc = b ("dc"); p.procOn = b ("proc_on"); p.passDb = f ("pass_db");
    p.hpfOn = b ("hpf_on"); p.hpfHz = f ("hpf_hz"); p.bassMono = b ("bmono_on"); p.bassMonoSel = (int) f ("bmono_hz");
    p.sub = f ("sub_amt"); p.eqOn = b ("eq_on");
    for (int i = 0; i < 4; ++i) { p.eq[i].f = f ("eq" + n (i + 1) + "_f"); p.eq[i].g = f ("eq" + n (i + 1) + "_g"); p.eq[i].q = f ("eq" + n (i + 1) + "_q"); }
    p.stMode = (int) f ("st_mode"); p.stAmt = f ("st_amt");
    p.hfOn = b ("hf_on"); p.hfTarget = f ("hf_tgt"); p.hfMax = f ("hf_max");
    p.agcOn = b ("agc_on"); p.agcThr = f ("agc_thr"); p.agcRange = f ("agc_rng"); p.agcRatio = f ("agc_ratio");
    p.agcMakeup = f ("agc_mk"); p.agcXo = f ("agc_xo"); p.agcWin = f ("agc_win"); p.agcAtk = f ("agc_atk");
    p.agcRel = f ("agc_rel"); p.agcGate = f ("agc_gate"); p.agcCpl = f ("agc_cpl");
    p.mbOn = b ("mb_on"); p.mbParallel = b ("mb_par"); p.mbPmix = f ("mb_pmix");
    for (int i = 0; i < 4; ++i) p.mbX[i] = f ("mb_x" + n (i + 1));
    for (int i = 0; i < 5; ++i)
    {
        const std::string s = n (i + 1);
        p.mbThr[i] = f ("mb_thr" + s); p.mbRat[i] = f ("mb_rat" + s); p.mbAtk[i] = f ("mb_atk" + s);
        p.mbRel[i] = f ("mb_rel" + s); p.mbGain[i] = f ("mb_gain" + s);
    }
    p.mbKnee = f ("mb_knee"); p.mbCpl = f ("mb_cpl");
    p.ldOn = b ("ld_on"); p.ldTarget = f ("ld_tgt"); p.ldRange = f ("ld_rng"); p.bsOn = b ("bs_on"); p.bsTol = f ("bs_tol");
    p.ceilDb = f ("lim_ceil"); p.limRel = f ("lim_rel"); p.limMx = ((int) f ("lim_mode")) == 1;
    return p;
}
// ---- Layout de interface compartilhado (VST2 Win32 e VST3 JUCE): ponte de medidores + abas ----
constexpr int kUiW = 1100, kUiMargin = 10, kUiRowH = 22, kUiBarH = 38, kUiBridgeH = 196, kUiTabH = 26, kUiPageH = 204, kUiTabW = 150;
constexpr int kUiBridgeY = kUiBarH, kUiTabY = kUiBarH + kUiBridgeH, kUiPageY = kUiTabY + kUiTabH;
constexpr int kUiH = kUiPageY + kUiPageH + 6;

struct UiGroup { std::string title; int col; std::vector<int> params; };
struct UiPage  { std::string title; int cols; std::vector<UiGroup> groups; };
struct UiItem  { int type; int param; int group; int x, y, w, h; };   // type: 0 moldura, 1 controle

inline const std::vector<UiPage>& uiPages()
{
    static const std::vector<UiPage> pages = []
    {
        std::vector<UiPage> r;
        auto n = [] (int i) { return std::to_string (i); };
        auto grp = [] (const std::string& t, int col, const std::vector<std::string>& ids)
        { UiGroup g; g.title = t; g.col = col; for (auto& i : ids) { const int k = paramIndex (i); if (k >= 0) g.params.push_back (k); } return g; };

        r.push_back ({ "Less-More", 3, { grp ("Less-More", 0, { "less_more", "in_db", "dc" }),
                                         grp ("Pass-through", 1, { "proc_on", "pass_db" }),
                                         grp ("Target Loudness", 2, { "ld_on", "ld_tgt", "ld_rng" }),
                                         grp ("BS.1770 Safety Limiter", 2, { "bs_on", "bs_tol" }) } });
        r.push_back ({ "AGC", 3, { grp ("2-Band AGC", 0, { "agc_on", "agc_thr", "agc_rng", "agc_ratio", "agc_mk" }),
                                   grp ("Timing", 1, { "agc_atk", "agc_rel", "agc_win", "agc_gate" }),
                                   grp ("Bands", 2, { "agc_xo", "agc_cpl" }) } });
        r.push_back ({ "EQ", 3, { grp ("Bass", 0, { "hpf_on", "hpf_hz", "bmono_on", "bmono_hz", "sub_amt" }),
                                  grp ("Parametric EQ - Bands 1/2", 1, { "eq_on", "eq1_f", "eq1_g", "eq1_q", "eq2_f", "eq2_g", "eq2_q" }),
                                  grp ("Parametric EQ - Bands 3/4", 2, { "eq3_f", "eq3_g", "eq3_q", "eq4_f", "eq4_g", "eq4_q" }) } });
        r.push_back ({ "Stereo Enhancer", 3, { grp ("Stereo Enhancer", 0, { "st_mode", "st_amt" }),
                                               grp ("HF Enhancer", 1, { "hf_on", "hf_tgt", "hf_max" }) } });
        r.push_back ({ "Multiband", 3, { grp ("5-Band Compressor", 0, { "mb_on", "mb_par", "mb_pmix", "mb_knee", "mb_cpl" }),
                                         grp ("Crossovers", 1, { "mb_x1", "mb_x2", "mb_x3", "mb_x4" }) } });
        UiPage comp { "Compressors", 5, {} };
        for (int b = 1; b <= 5; ++b)
            comp.groups.push_back (grp ("Band " + n (b), b - 1, { "mb_thr" + n (b), "mb_rat" + n (b), "mb_atk" + n (b), "mb_rel" + n (b), "mb_gain" + n (b) }));
        r.push_back (comp);
        r.push_back ({ "Limiters", 3, { grp ("Peak Limiter", 0, { "lim_ceil", "lim_rel", "lim_mode" }) } });
        return r;
    }();
    return pages;
}

// Rotulo curto para a linha (remove prefixos como "MB1 ", "AGC ", "EQ2 ")
inline std::string uiLabel (const ParamDef& d)
{
    const std::string& s = d.name;
    const size_t sp = s.find (' ');
    if (sp != std::string::npos)
    {
        const std::string h = s.substr (0, sp);
        if (h == "AGC" || h == "MB" || (h.size() == 3 && h[0] == 'M' && h[1] == 'B') || (h.size() == 3 && h[0] == 'E' && h[1] == 'Q'))
            return s.substr (sp + 1);
    }
    return s;
}

// Posicoes (relativas a area da pagina) de molduras e controles
inline std::vector<UiItem> uiPageItems (int page, int areaW)
{
    const auto& pg = uiPages()[(size_t) page];
    const int colW = areaW / pg.cols;
    std::vector<int> ycur ((size_t) pg.cols, 4);
    std::vector<UiItem> out;
    for (size_t gi = 0; gi < pg.groups.size(); ++gi)
    {
        const auto& g = pg.groups[gi];
        const int x = g.col * colW + 4, y = ycur[(size_t) g.col], w = colW - 8;
        const int h = 24 + (int) g.params.size() * kUiRowH + 6;
        out.push_back ({ 0, -1, (int) gi, x, y, w, h });
        for (size_t i = 0; i < g.params.size(); ++i)
            out.push_back ({ 1, g.params[i], (int) gi, x + 8, y + 24 + (int) i * kUiRowH, w - 16, kUiRowH - 2 });
        ycur[(size_t) g.col] += h + 6;
    }
    return out;
}

// ---- Ponte de medidores (estilo painel de processador broadcast) ----
struct BridgeGroup
{
    const char* title; int type;      // 0 = nivel (de baixo p/ cima), 1 = reducao (de cima p/ baixo), 2 = centrado
    float lo, hi; int n; float v[5]; const char* labels[5];
};

inline std::vector<BridgeGroup> bridgeGroups (const Meters& m, float targetLufs)
{
    const float mom = m.mom.load();
    return {
        { "Input",        0, -36, 0, 2, { m.inL.load(), m.inR.load() }, { "L", "R" } },
        { "2.0 AGC",      1, 0, 24, 2, { m.agcB.load(), m.agcGr.load() }, { "B", "M" } },
        { "HF Enhancer",  0, 0, 10, 1, { m.hfBoost.load() }, { "" } },
        { "Stereo Enh.",  0, 0, 1, 1, { m.stAct.load() }, { "" } },
        { "Gain Reduction", 1, 0, 24, 5, { m.mb[0].load(), m.mb[1].load(), m.mb[2].load(), m.mb[3].load(), m.mb[4].load() }, { "1", "2", "3", "4", "5" } },
        { "Loudness GR",  1, 0, 12, 1, { m.ldGr.load() }, { "" } },
        { "Limiter",      1, 0, 12, 1, { -m.limGr.load() }, { "" } },
        { "Bass Limiter", 1, 0, 12, 1, { m.bassGr.load() }, { "" } },
        { "Loudness",     0, -36, 0, 1, { mom }, { "LUFS" } },
        { "LU",           2, -12, 12, 1, { mom - targetLufs }, { "LU" } },
        { "Output",       0, -36, 0, 2, { m.outL.load(), m.outR.load() }, { "L", "R" } },
    };
}
inline float bridgeNorm (const BridgeGroup& g, float v)
{
    if (g.type == 1) return clampf (v / g.hi, 0.0f, 1.0f);
    return clampf ((v - g.lo) / (g.hi - g.lo), 0.0f, 1.0f);
}
} // namespace opx
