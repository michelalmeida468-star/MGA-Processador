// Tabela de parametros, predefinicoes e layout de interface compartilhados entre o VST3 (JUCE) e o VST2 (Win32). Apenas std.
#pragma once
#include <atomic>
#include <chrono>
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

    std::string label() const { const size_t p = name.find (" - "); return p == std::string::npos ? name : name.substr (p + 3); }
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
        if (kind == 1) return v > 0.5f ? "Ligado" : "Desligado";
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

        // Convencao: "Grupo - Rotulo". A interface mostra so o rotulo; o host mostra o nome completo.
        F ("less_more", "Geral - Menos-Mais", 0, 10, 5, 0.1f);
        C ("struct_mode", "Geral - Estrutura", { "Cinco bandas", "Duas bandas (purista)" }, 0);
        B ("bypass", "Geral - BYPASS total", false);
        B ("proc_on", "Geral - Processamento ligado", true);
        F ("pass_db", "Geral - Ganho da passagem (dB)", -12, 12, 0, 0.1f);
        F ("in_db", "Entrada - Nível de referência (dB)", -24, 24, 0, 0.1f);
        B ("dc", "Entrada - Remoção de DC", true);
        B ("hpf_on", "Entrada - Passa-altas ligado", true);
        F ("hpf_hz", "Entrada - Freq. passa-altas (Hz)", 15, 200, 30, 1, 0.5f);
        B ("phase_rot", "Entrada - Rotador de fase", true);
        B ("tst_on", "Teste - Tom de teste", false);
        F ("tst_hz", "Teste - Frequência (Hz)", 50, 16000, 1000, 1, 0.3f);
        F ("tst_db", "Teste - Nível (dBFS)", -60, 0, -20, 0.5f);

        C ("st_mode", "Estéreo - Realçador", { "Desligado", "222 (transientes)", "Delay (Max)", "Sintetizador mono" }, 0);
        F ("st_amt", "Estéreo - Intensidade", 0, 1, 0.5f, 0.01f);
        F ("st_ratio", "Estéreo - Limite de razão L-R/L+R", 0.2f, 1, 0.7f, 0.01f);
        F ("st_depth", "Estéreo - Profundidade do delay (ms)", 0.5f, 12, 3, 0.1f);
        B ("bmono_on", "Graves - Graves em mono", false);
        C ("bmono_hz", "Graves - Corte do mono", { "80 Hz", "100 Hz" }, 0);
        F ("sub_amt", "Graves - Sub-harmônicos", 0, 1, 0, 0.01f);

        B ("eq_on", "EQ - Equalizador ligado", true);
        F ("eq1_f", "EQ - Shelf de graves Hz", 30, 400, 100, 1, 0.5f);
        F ("eq1_g", "EQ - Shelf de graves dB", -12, 12, 0, 0.1f);
        C ("eq_slope", "EQ - Inclinação do shelf", { "6 dB/oitava", "12 dB/oitava", "18 dB/oitava" }, 1);
        const float ef[4] { 100, 250, 1500, 6000 }, elo[4] { 30, 60, 300, 2000 }, ehi[4] { 400, 1000, 5000, 16000 };
        for (int i = 1; i < 4; ++i)
        {
            const std::string n = N (i + 1), nm = i == 1 ? "Paramétrico grave" : (i == 2 ? "Paramétrico médio" : "Paramétrico agudo");
            F ("eq" + n + "_f", "EQ - " + nm + " Hz", elo[i], ehi[i], ef[i], 1, 0.35f);
            F ("eq" + n + "_g", "EQ - " + nm + " dB", -12, 12, 0, 0.1f);
            F ("eq" + n + "_q", "EQ - " + nm + " Q", 0.3f, 4, 0.7f, 0.01f);
        }
        B ("hf_on", "Realce - Realce dinâmico de agudos", false);
        F ("hf_tgt", "Realce - Alvo HF/total (dB)", -30, -6, -16, 0.1f);
        F ("hf_max", "Realce - Realce máximo (dB)", 0, 12, 6, 0.1f);
        F ("dj_bass", "Realce - Reforço de graves p/ voz (dB)", 0, 12, 0, 0.1f);

        B ("agc_on", "AGC - AGC ligado", true);
        F ("agc_thr", "AGC - Drive: limiar (dB)", -50, -10, -30, 0.1f);
        F ("agc_rng", "AGC - Faixa de ação (dB)", 0, 25, 25, 0.1f);
        F ("agc_ratio", "AGC - Razão", 1, 20, 8, 0.1f, 0.5f);
        F ("agc_mk", "AGC - Compensação (dB)", 0, 25, 10, 0.1f);
        F ("agc_xo", "AGC - Crossover (Hz)", 80, 500, 200, 1);
        F ("agc_atk", "AGC - Ataque mestre (ms)", 20, 2000, 200, 1, 0.4f);
        F ("agc_rel", "AGC - Release mestre (ms)", 200, 10000, 2500, 1, 0.4f);
        F ("agc_batk", "AGC - Ataque graves (ms)", 20, 2000, 300, 1, 0.4f);
        F ("agc_brel", "AGC - Release graves (ms)", 200, 10000, 3500, 1, 0.4f);
        F ("agc_bthr", "AGC - Limiar dos graves (dB)", -10, 10, 0, 0.1f);
        F ("agc_win", "AGC - Janela alvo (dB)", 0, 10, 3, 0.1f);
        F ("agc_winrel", "AGC - Release na janela (dB/s)", 0.5f, 20, 0.5f, 0.1f);
        F ("agc_gate", "AGC - Gate de silêncio (dB)", -80, -30, -55, 0.1f);
        F ("agc_cpl", "AGC - Acoplamento (dB)", 0, 25, 10, 0.1f);

        B ("mb_on", "Multibanda - Compressor ligado", true);
        F ("mb_drive", "Multibanda - Drive (dB)", -12, 12, 0, 0.1f);
        F ("mb_relscale", "Multibanda - Release geral (%)", 25, 400, 100, 1, 0.5f);
        F ("mb_knee", "Multibanda - Joelho (dB)", 0, 24, 6, 0.1f);
        F ("mb_exp", "Multibanda - Expansor descendente (dB)", -70, -30, -70, 0.5f);
        F ("mb_gate", "Multibanda - Gate de silêncio (dB)", -80, -30, -60, 0.5f);
        B ("mb_par", "Multibanda - Modo paralelo", false);
        F ("mb_pmix", "Multibanda - Seco no paralelo", 0, 1, 1, 0.01f);
        const float xf[4] { 150, 600, 2200, 7500 };
        for (int i = 0; i < 4; ++i) F ("mb_x" + N (i + 1), "Crossover - Corte " + N (i + 1) + " (Hz)", 40, 16000, xf[i], 1, 0.35f);
        F ("mb_c12", "Acoplamento - B1 segue B2 (dB)", 0, 20, 20, 0.1f);
        F ("mb_c23", "Acoplamento - B2 segue B3 (dB)", 0, 20, 20, 0.1f);
        F ("mb_c34", "Acoplamento - B3 segue B4 (dB)", 0, 20, 20, 0.1f);
        F ("mb_c43", "Acoplamento - B4 segue B3 (dB)", 0, 20, 20, 0.1f);
        F ("mb_c54", "Acoplamento - B5 segue B4 (dB)", 0, 20, 6, 0.1f);
        const float thr[5] { -22, -24, -26, -28, -30 }, atk[5] { 20, 12, 8, 5, 3 }, rel[5] { 250, 180, 140, 110, 90 };
        for (int i = 0; i < 5; ++i)
        {
            const std::string n = N (i + 1), b = "Banda " + n + " - ";
            F ("mb_thr" + n, b + "Limiar (dB)", -60, 0, thr[i], 0.1f);
            F ("mb_rat" + n, b + "Razão", 1, 20, 3, 0.1f, 0.5f);
            F ("mb_atk" + n, b + "Ataque (ms)", 0.5f, 200, atk[i], 0.1f, 0.4f);
            F ("mb_rel" + n, b + "Release (ms)", 10, 2000, rel[i], 1, 0.4f);
            F ("mb_gain" + n, b + "Bandmix ganho (dB)", -12, 12, 0, 0.1f);
            B ("bm_on" + n, b + "Bandmix ligada", true);
        }

        F ("tb_drive", "2 Bandas - Drive (dB)", -12, 12, 0, 0.1f);
        F ("tb_x", "2 Bandas - Crossover (Hz)", 80, 800, 250, 1);
        F ("tb_rat", "2 Bandas - Razão", 1, 8, 2, 0.1f);
        F ("tb_knee", "2 Bandas - Joelho (dB)", 0, 24, 12, 0.1f);
        F ("tb_atkb", "2 Bandas - Ataque graves (ms)", 5, 1000, 100, 1, 0.4f);
        F ("tb_atkm", "2 Bandas - Ataque mestre (ms)", 5, 1000, 60, 1, 0.4f);
        F ("tb_rel", "2 Bandas - Release (ms)", 50, 5000, 800, 1, 0.4f);
        F ("tb_thrb", "2 Bandas - Limiar graves (dB)", -50, 0, -24, 0.1f);
        F ("tb_thrm", "2 Bandas - Limiar mestre (dB)", -50, 0, -24, 0.1f);
        F ("tb_cpl", "2 Bandas - Acoplamento dos graves (dB)", 0, 20, 6, 0.1f);
        F ("tb_gate", "2 Bandas - Gate de silêncio (dB)", -80, -30, -60, 0.5f);

        C ("sp_mode", "Fala - Detector fala/música", { "Auto", "Música", "Fala" }, 0);
        F ("sp_thr", "Fala - Limiares na fala (dB)", -12, 12, -3, 0.1f);
        F ("sp_atk", "Fala - Ataques na fala (%)", 25, 200, 70, 1);

        C ("bc_mode", "Distorção - Clipper de graves", { "Desligado", "Suave", "Médio", "Duro" }, 0);
        F ("bc_db", "Distorção - Limiar do clipper (dB abaixo)", 0, 12, 6, 0.1f);
        F ("hf_lim", "Distorção - Limitador de HF (dBFS)", -20, 0, 0, 0.1f);
        F ("pc_lp", "PreCode - Corte de agudos (Hz)", 8000, 20000, 20000, 100);
        F ("pc_width", "PreCode - Largura estéreo máx. (S/M)", 0.2f, 1, 1, 0.01f);

        B ("ld_on", "Loudness - Controle ligado", true);
        F ("ld_tgt", "Loudness - Alvo (LUFS)", -36, -3, -23, 0.1f);
        F ("ld_rng", "Loudness - Ganho máximo (dB)", 0, 20, 15, 0.1f);
        B ("bs_on", "Loudness - Segurança BS.1770", true);
        F ("bs_tol", "Loudness - Tolerância (LU)", 0, 3, 0, 0.1f);

        F ("lim_ceil", "Limitador - Nível de saída 100% (dBFS)", -12, 0, -1, 0.1f);
        F ("lim_rel", "Limitador - Release (ms)", 10, 500, 80, 1, 0.5f);
        C ("lim_mode", "Limitador - Modo", { "Padrão", "MX (bandas)" }, 1);
        B ("lim_tp", "Limitador - Detecção true-peak", true);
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
inline std::vector<float> defaultValues() { std::vector<float> v; for (auto& d : paramDefs()) v.push_back (d.def); return v; }

// ---- Predefinicoes: familias inspiradas nas de processadores broadcast "Trio" (Protecao, Country, Dance, Gold, Gregg, Jazz, Loud, News-Talk, Sports, Rock, Urban, Streaming) ----
using KV = std::vector<std::pair<std::string, float>>;
struct Preset { std::string name, desc; KV v; };

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p = []
    {
        std::vector<Preset> r;
        auto S = [] (KV& k, const char* id, float v) { k.push_back ({ id, v }); };
        auto all5 = [] (KV& k, const char* base, float v) { for (int i = 1; i <= 5; ++i) k.push_back ({ std::string (base) + std::to_string (i), v }); };
        auto add = [&] (const char* n, const char* d, auto fn) { KV k; fn (k); r.push_back ({ n, d, k }); };

        // cinco bandas: menos-mais, loudness alvo, release geral (%), razao, drive, grave dB, presenca dB, ar dB, realce HF, estereo(modo, qtd), clipper de graves
        auto five = [&] (const char* n, const char* d, float lm, float ld, float rel, float rat, float drive, float bass, float pres, float air,
                         bool hf, int st, float stAmt, int bc)
        {
            add (n, d, [&] (KV& k) { S (k, "less_more", lm); S (k, "ld_tgt", ld); S (k, "mb_relscale", rel); all5 (k, "mb_rat", rat); S (k, "mb_drive", drive);
                S (k, "eq1_g", bass); S (k, "eq3_f", 2500); S (k, "eq3_g", pres); S (k, "eq4_g", air); S (k, "hf_on", hf ? 1.f : 0.f);
                S (k, "st_mode", (float) st); S (k, "st_amt", stAmt); S (k, "bc_mode", (float) bc); S (k, "mb_c54", 6); S (k, "mb_c43", 12); });
        };

        add ("Padrão (Médio)", "Ponto de partida equilibrado: AGC + 5 bandas + loudness -23 LUFS.", [] (KV&) {});

        // --- proteção e duas bandas (purista) ---
        add ("Proteção 0 dB", "Duas bandas com acoplamento alto, para ficar abaixo do limiar quase sempre: só protege o pico. Ideal para clássica.", [&] (KV& k)
            { S (k, "struct_mode", 1); S (k, "agc_on", 0); S (k, "tb_thrb", -6); S (k, "tb_thrm", -6); S (k, "tb_cpl", 1); S (k, "tb_rat", 3); S (k, "less_more", 3);
              S (k, "ld_on", 0); S (k, "bs_on", 0); S (k, "phase_rot", 0); S (k, "lim_mode", 0); });
        add ("Clássica 2 Bandas", "Duas bandas com AGC suave e razão baixa: não re-equaliza os agudos, som natural.", [&] (KV& k)
            { S (k, "struct_mode", 1); S (k, "less_more", 4); S (k, "ld_tgt", -20); S (k, "agc_ratio", 2); S (k, "agc_rng", 12); S (k, "agc_atk", 400);
              S (k, "tb_rat", 1.8f); S (k, "tb_rel", 1500); S (k, "tb_cpl", 3); S (k, "phase_rot", 0); S (k, "lim_mode", 0); });
        add ("Jazz Purista 2 Bandas", "Duas bandas, release longo, EQ limpo e quente.", [&] (KV& k)
            { S (k, "struct_mode", 1); S (k, "less_more", 5); S (k, "ld_tgt", -18); S (k, "agc_ratio", 3); S (k, "tb_rat", 2.2f); S (k, "tb_rel", 1200); S (k, "eq1_g", 1); S (k, "phase_rot", 0); });

        // --- família Country / Folk / Gold / Gregg / Jazz ---
        five ("Country Médio", "Grave suave, agudo macio e presença para a voz se destacar.", 7, -12, 130, 3.2f, 0, 1.5f, 1.0f, -0.5f, false, 1, 0.3f, 0);
        five ("Country Leve", "Mais leve e aberto que o Country Médio.", 5, -14, 170, 2.6f, 0, 1.0f, 0.8f, -0.5f, false, 1, 0.3f, 0);
        five ("Dance Energy", "Preserva o punch dos bumbos (cliques), brilho alto e grave duro.", 8, -9, 80, 4.5f, 1, 2.5f, 1.0f, 1.5f, true, 1, 0.4f, 3);
        five ("Folk Tradicional", "Processamento discreto para gravações recentes: AGC moderado, pouca compensação e loudness limitado.", 5, -18, 180, 2.2f, 0, 0.5f, 0.3f, -0.5f, false, 0, 0, 0);
        S (r.back().v, "agc_thr", -26); S (r.back().v, "agc_rng", 8); S (r.back().v, "agc_ratio", 2.0f); S (r.back().v, "agc_mk", 3);
        S (r.back().v, "agc_atk", 500); S (r.back().v, "agc_rel", 4000); S (r.back().v, "agc_batk", 500); S (r.back().v, "agc_brel", 5000);
        S (r.back().v, "ld_rng", 4); all5 (r.back().v, "mb_rat", 2.2f);
        five ("Gold Aberto", "Relaxado e limpo, menos sensível à fonte; bom para oldies de 1954 a 1979.", 5, -13, 180, 2.8f, 0, 1.0f, 0.5f, -1.0f, false, 0, 0, 0);
        five ("Gold Pesado", "Mais denso, sabor 'Top-40 clássico' (anos 60 e 70).", 8, -11, 100, 4.0f, 0, 2.0f, 1.5f, -0.5f, false, 0, 0, 1);
        five ("Gold Pesado + Grave", "Reforça o grave em torno de 60 Hz para gravações com pouco grave. Cuidado com ruído de baixa frequência.", 8, -11, 100, 4.0f, 0, 5.0f, 1.5f, -0.5f, false, 0, 0, 2);
        add ("Gregg (corte 200 Hz)", "Banda 1/2 em 200 Hz: mais energia abaixo de 100 Hz e menos em 160 Hz, som de graves clássico das 5 bandas.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -10); S (k, "mb_x1", 200); S (k, "eq1_g", 2.5f); S (k, "eq2_f", 160); S (k, "eq2_g", -2.0f); S (k, "eq2_q", 0.9f);
              all5 (k, "mb_rat", 4.0f); S (k, "mb_relscale", 110); S (k, "bc_mode", 2); S (k, "hf_on", 1); });
        add ("Gregg Aberto", "Mesmo grave do Gregg, com release lento e menos densidade.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -12); S (k, "mb_x1", 200); S (k, "eq1_g", 2.5f); S (k, "eq2_f", 160); S (k, "eq2_g", -2.0f); S (k, "eq2_q", 0.9f);
              all5 (k, "mb_rat", 3.2f); S (k, "mb_relscale", 170); S (k, "hf_on", 1); });
        five ("Jazz / Instrumental", "Silencioso, agudo limpo e macio (sem estridência em saxes), baixa fadiga de audição.", 4, -16, 190, 2.4f, 0, 0.5f, 0.0f, -1.0f, false, 0, 0, 0);
        five ("Jazz Suave", "Jazz suave com mais densidade e grave quente.", 6, -13, 150, 3.0f, 0, 1.5f, 0.5f, -0.5f, false, 1, 0.2f, 0);

        // --- família Loud ---
        five ("Loud Hot + Bass", "Muito brilhante e presente, voz à frente, grave máximo sem distorção óbvia.", 8, -7, 90, 4.8f, 1, 4.0f, 2.0f, 1.5f, true, 1, 0.4f, 2);
        five ("Loud Slam", "Como o Hot + Bass, com clipper de graves duro: 'pancada' no grave.", 8.5f, -7, 90, 5.0f, 1, 4.5f, 2.0f, 1.5f, true, 1, 0.4f, 3);
        five ("Loud Compressed", "Densidade extrema com bombeamento audível, textura 'esmagada'.", 9, -6, 60, 6.0f, 2, 3.5f, 1.5f, 1.0f, true, 1, 0.3f, 3);
        five ("Loud Punchy", "O mais quieto da família Loud: topo brilhante e graves com punch.", 7.5f, -8, 100, 4.2f, 1, 3.0f, 1.5f, 1.5f, true, 1, 0.3f, 2);

        // --- Notícias, esportes e voz ---
        add ("Notícias / Talk", "Release rápido e distorção controlada: corrige fontes ruins (telefone, externas) com som uniforme e inteligível.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -14); S (k, "hpf_hz", 80); S (k, "mb_relscale", 40); all5 (k, "mb_rat", 4.0f); S (k, "sp_mode", 0); S (k, "dj_bass", 0);
              S (k, "eq2_f", 250); S (k, "eq2_g", -1.5f); S (k, "eq3_f", 3000); S (k, "eq3_g", 2.0f); S (k, "agc_atk", 100); S (k, "agc_rel", 1500); S (k, "st_mode", 0); S (k, "lim_mode", 0); });
        add ("Esportes", "Como Notícias/Talk, com AGC mais lento e limiares de gate mais altos. Abaixo desses limiares, o DSP mantém os ganhos anteriores; não é um supressor de ruído.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -14); S (k, "hpf_hz", 70); S (k, "mb_relscale", 45); all5 (k, "mb_rat", 3.6f); S (k, "agc_rel", 4000); S (k, "agc_gate", -45); S (k, "mb_gate", -50);
              S (k, "eq3_f", 3000); S (k, "eq3_g", 1.5f); S (k, "lim_mode", 0); });
        add ("Podcast / Voz online", "Voz limpa para internet: passa-altas em 80 Hz, presença, release rápido e -16 LUFS.", [&] (KV& k)
            { S (k, "less_more", 6); S (k, "ld_tgt", -16); S (k, "hpf_hz", 80); S (k, "sp_mode", 2); S (k, "mb_relscale", 50); all5 (k, "mb_rat", 3.5f);
              S (k, "eq2_f", 220); S (k, "eq2_g", -1.5f); S (k, "eq3_f", 3200); S (k, "eq3_g", 2.0f); S (k, "st_mode", 0); S (k, "pc_lp", 16000); S (k, "lim_mode", 0); });

        // --- família Rock / Urban ---
        five ("Rock Denso", "Brilho e punch, presença para as vozes; densidade alta.", 7.5f, -10, 70, 4.2f, 0, 2.0f, 1.5f, 0.5f, false, 1, 0.3f, 1);
        five ("Rock Médio", "Rock geral com densidade média.", 7, -11, 100, 3.8f, 0, 2.0f, 1.5f, 0.5f, false, 1, 0.3f, 1);
        five ("Rock Aberto", "Mais aberto e relaxado, release lento.", 6, -12, 160, 3.2f, 0, 1.5f, 1.0f, 0.5f, false, 0, 0, 0);
        five ("Rock Suave", "Agudo macio e agradável, para formatos femininos / 'love songs'.", 6, -12, 120, 3.2f, 0, 2.0f, 1.0f, -1.0f, false, 0, 0, 0);
        five ("Rock Liso", "Mesmo agudo macio do Rock Suave, com mais densidade.", 7, -11, 90, 3.8f, 0, 2.0f, 1.0f, -1.0f, false, 0, 0, 1);
        five ("Rock Médio + Grave Baixo", "Aberto, com muito punch no grave e release lento 'Slow2'.", 7, -11, 220, 3.4f, 0, 4.0f, 1.5f, 0.5f, false, 0, 0, 1);
        five ("Urbano Leve", "Grave forte e centrado (graves em mono), agudo discreto.", 7, -10, 120, 3.8f, 1, 4.0f, 1.0f, 0.0f, false, 0, 0, 2);
        r.back().v.push_back ({ "bmono_on", 1.0f });

        // --- ampliacao: variacoes das familias e formatos brasileiros (valores proprios; o caratere segue as descricoes do manual) ---
        five ("Uso Geral Médio", "Versátil: soa bem em voz e música. Release médio-rápido, adaptável a fontes diferentes.", 7, -14, 110, 3.4f, 0, 1.0f, 0.8f, 0.0f, false, 0, 0, 0);
        five ("Uso Geral Pesado", "Mais denso e alto que o Médio; bom quando o ouvinte tem ruído de fundo.", 7, -12, 75, 4.2f, 0, 1.5f, 1.0f, 0.0f, false, 0, 0, 1);
        five ("Música Média", "Música variada com densidade média e estéreo levemente realçado.", 7, -13, 110, 3.6f, 0, 1.5f, 0.8f, 0.5f, false, 1, 0.3f, 0);
        five ("Música Pesada", "Música densa e alta, brilho e punch.", 7.5f, -10, 80, 4.4f, 0, 2.0f, 1.0f, 0.5f, true, 1, 0.3f, 1);
        five ("Belas Artes", "Clássica e ópera: preserva a dinâmica original, sem AGC nem normalização de loudness; EQ plano e limitador apenas para segurança de pico.", 3.5f, -18, 240, 1.5f, 0, 0.0f, 0.0f, 0.0f, false, 0, 0, 0);
        S (r.back().v, "agc_on", 0); S (r.back().v, "ld_on", 0); S (r.back().v, "bs_on", 0);
        all5 (r.back().v, "mb_rat", 1.5f); S (r.back().v, "mb_gate", -70);
        five ("Presença", "Realça os médios-altos para fontes escuras e abafadas; Menos-Mais alto.", 9, -11, 95, 4.4f, 0, 1.0f, 3.0f, 1.0f, true, 0, 0, 1);
        add ("Notícias (gate alto)", "Como Notícias/Talk, com limiares de gate mais altos. Abaixo deles, mantém as reduções de ganho anteriores; não corta nem remove o ruído de fundo.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -14); S (k, "hpf_hz", 80); S (k, "mb_relscale", 40); all5 (k, "mb_rat", 4.0f); S (k, "mb_gate", -42); S (k, "agc_gate", -42);
              S (k, "dj_bass", 3); S (k, "eq3_f", 3000); S (k, "eq3_g", 2.0f); S (k, "agc_atk", 100); S (k, "st_mode", 0); S (k, "lim_mode", 0); });
        five ("Rock Médio + Médios", "Rock médio com reforço em 250 Hz para corpo de guitarras e voz.", 7, -11, 100, 3.8f, 0, 2.0f, 1.5f, 0.5f, false, 1, 0.3f, 1);
        S (r.back().v, "eq2_f", 250); S (r.back().v, "eq2_g", 2.5f); S (r.back().v, "eq2_q", 0.8f);
        add ("Gregg LL (clipper duro)", "Gregg com clipper de graves duro e release rápido do limitador: mais punch no grave, menos 'respiração'.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -10); S (k, "mb_x1", 200); S (k, "eq1_g", 2.5f); S (k, "eq2_f", 160); S (k, "eq2_g", -2.0f); S (k, "eq2_q", 0.9f);
              all5 (k, "mb_rat", 4.0f); S (k, "mb_relscale", 110); S (k, "bc_mode", 3); S (k, "lim_rel", 50); S (k, "hf_on", 1); });
        five ("Loud Hot + Bass (clipper duro)", "Loud Hot+Bass com clipper de graves duro para o máximo de punch.", 8, -7, 90, 4.8f, 1, 4.0f, 2.0f, 1.5f, true, 1, 0.4f, 3);
        five ("Urbano Médio", "Grave forte e centrado, agudo discreto, densidade média.", 7.5f, -9, 110, 4.0f, 1, 3.5f, 1.0f, 0.5f, false, 0, 0, 2);
        r.back().v.push_back ({ "bmono_on", 1.0f });
        five ("Urbano Pesado + Sub", "Muito grave com sub-harmônicos e graves em mono; pesado e alto.", 8.5f, -8, 90, 4.6f, 1, 4.5f, 1.0f, 0.5f, false, 0, 0, 3);
        r.back().v.push_back ({ "bmono_on", 1.0f }); r.back().v.push_back ({ "sub_amt", 0.4f });
        add ("Clássica 2 Bandas (Aberto)", "Duas bandas com release longo e razão baixa: o mais natural da família.", [&] (KV& k)
            { S (k, "struct_mode", 1); S (k, "less_more", 4); S (k, "ld_tgt", -20); S (k, "agc_ratio", 2); S (k, "agc_rng", 12); S (k, "agc_atk", 500);
              S (k, "tb_rat", 1.6f); S (k, "tb_rel", 2000); S (k, "tb_cpl", 3); S (k, "phase_rot", 0); S (k, "lim_mode", 0); });
        add ("Clássica 2 Bandas (Médio)", "Duas bandas um pouco mais firmes: bom para ouvir em ambientes ruidosos.", [&] (KV& k)
            { S (k, "struct_mode", 1); S (k, "less_more", 6); S (k, "ld_tgt", -17); S (k, "agc_ratio", 3); S (k, "tb_rat", 2.6f); S (k, "tb_rel", 900); S (k, "tb_cpl", 4); S (k, "phase_rot", 0); });
        add ("Instrumental", "Mesmo caráter do Jazz: silencioso, agudo limpo e macio, baixa fadiga de audição.", [&] (KV& k)
            { S (k, "less_more", 4); S (k, "ld_tgt", -16); S (k, "mb_relscale", 190); all5 (k, "mb_rat", 2.4f); S (k, "eq1_g", 0.5f); S (k, "eq4_g", -1.0f); S (k, "bc_mode", 0); });
        five ("Country Moderno", "Mais brilhante e frontal que o Country Médio, para o country atual.", 7.5f, -10, 100, 3.8f, 0, 2.0f, 1.5f, 0.5f, false, 1, 0.3f, 1);

        // --- formatos brasileiros (desenho proprio) ---
        five ("Sertanejo Universitário", "Voz e violão brilhantes à frente, bumbo forte, bem alto.", 8, -9, 100, 4.0f, 1, 2.0f, 1.5f, 1.0f, true, 1, 0.3f, 1);
        five ("Sertanejo Raiz", "Natural e aberto: preserva viola e voz sem excesso de densidade.", 6, -12, 150, 3.0f, 0, 1.0f, 1.0f, 0.0f, false, 0, 0, 0);
        five ("Funk Brasileiro (grave pesado)", "Grave profundo e duro, centrado (graves em mono) com sub-harmônicos.", 9, -8, 80, 4.8f, 1, 4.5f, 0.5f, 1.0f, false, 0, 0, 3);
        r.back().v.push_back ({ "bmono_on", 1.0f }); r.back().v.push_back ({ "sub_amt", 0.5f });
        five ("Pagode / Samba", "Percussão nítida e voz presente, densidade média, estéreo aberto.", 7, -11, 120, 3.4f, 0, 2.0f, 1.0f, 0.5f, false, 1, 0.3f, 0);
        five ("Gospel / Louvor", "Voz coletiva e teclados com corpo; agudo macio, densidade média.", 7, -11, 130, 3.4f, 0, 1.5f, 1.5f, 0.0f, false, 1, 0.3f, 0);
        five ("Forró / Baião", "Sanfona e zabumba com brilho e punch no grave.", 7.5f, -10, 110, 3.8f, 0, 2.0f, 1.5f, 1.0f, true, 1, 0.2f, 1);
        five ("MPB / Bossa Nova", "Som natural para instrumentos acústicos: AGC suave, release longo, EQ discreto e controle de loudness moderado.", 4.5f, -18, 180, 2.0f, 0, 0.5f, 0.5f, 0.0f, false, 1, 0.2f, 0);
        S (r.back().v, "agc_thr", -26); S (r.back().v, "agc_rng", 7); S (r.back().v, "agc_ratio", 2.0f); S (r.back().v, "agc_mk", 3);
        S (r.back().v, "agc_atk", 350); S (r.back().v, "agc_rel", 4500); S (r.back().v, "agc_batk", 450); S (r.back().v, "agc_brel", 5000);
        S (r.back().v, "ld_rng", 4); all5 (r.back().v, "mb_rat", 2.0f);
        five ("Pop Nacional", "Denso, brilhante e alto, estéreo realçado.", 8, -8, 100, 4.2f, 1, 2.5f, 1.5f, 1.0f, true, 1, 0.4f, 1);
        five ("Rock Nacional", "Guitarras com presença e bateria com punch.", 7.5f, -9, 100, 4.0f, 0, 2.0f, 1.5f, 0.5f, false, 0, 0, 1);

        // --- web, live e masterizacao ---
        add ("Live / OBS Voz + Música", "Para transmissões ao vivo: detector fala/música automático, voz clara e loudness de -16 LUFS.", [&] (KV& k)
            { S (k, "less_more", 6); S (k, "ld_tgt", -16); S (k, "hpf_hz", 70); S (k, "mb_relscale", 70); all5 (k, "mb_rat", 3.6f); S (k, "sp_mode", 0);
              S (k, "eq3_f", 3000); S (k, "eq3_g", 1.5f); S (k, "lim_ceil", -1.0f); });
        add ("Locução de Rádio Web", "Voz de locutor: passa-altas em 90 Hz, presença e release rápido; sem realce estéreo.", [&] (KV& k)
            { S (k, "less_more", 7); S (k, "ld_tgt", -15); S (k, "hpf_hz", 90); S (k, "sp_mode", 2); S (k, "mb_relscale", 45); all5 (k, "mb_rat", 4.0f); S (k, "dj_bass", 2);
              S (k, "eq2_f", 220); S (k, "eq2_g", -1.0f); S (k, "eq3_f", 3200); S (k, "eq3_g", 2.5f); S (k, "st_mode", 0); S (k, "lim_mode", 0); });
        add ("Masterização Suave (sem AGC)", "Compressão paralela suave de 5 bandas, com mistura 65% processado / 35% seco; sem AGC e sem controle de loudness.", [&] (KV& k)
            { S (k, "agc_on", 0); S (k, "mb_par", 1); S (k, "mb_pmix", 0.35f); all5 (k, "mb_rat", 2.0f); S (k, "mb_knee", 12); S (k, "mb_c54", 6); S (k, "ld_on", 0); S (k, "bs_on", 0);
              S (k, "in_db", 3); S (k, "lim_ceil", -0.3f); S (k, "hpf_on", 0); S (k, "phase_rot", 0); S (k, "less_more", 4); });
        add ("Masterização Punch (sem AGC)", "Compressão paralela firme de 5 bandas, com mistura 55% processado / 45% seco e ataques mais lentos para preservar transientes; sem AGC e sem controle de loudness.", [&] (KV& k)
            { S (k, "agc_on", 0); S (k, "mb_par", 1); S (k, "mb_pmix", 0.45f); all5 (k, "mb_rat", 3.5f); all5 (k, "mb_atk", 25); S (k, "mb_knee", 8); S (k, "mb_c54", 5); S (k, "ld_on", 0); S (k, "bs_on", 0);
              S (k, "in_db", 5); S (k, "lim_ceil", -0.3f); S (k, "hpf_on", 0); S (k, "phase_rot", 0); S (k, "less_more", 6); });

        // --- streaming / PreCode / normas ---
        add ("Streaming AAC 64 kbps (PreCode)", "Condiciona o sinal para codec de baixo bitrate: corte em 15 kHz, estéreo mais estreito, limitador de HF e teto -1,5 dBFS.", [&] (KV& k)
            { S (k, "less_more", 5); S (k, "ld_tgt", -16); S (k, "pc_lp", 15000); S (k, "pc_width", 0.6f); S (k, "hf_lim", -6); S (k, "lim_ceil", -1.5f); S (k, "hf_on", 0); S (k, "st_mode", 0); });
        add ("Streaming MP3 128 kbps (PreCode)", "PreCode moderado: corte em 17,5 kHz, largura estéreo 0,8 e teto -1,2 dBFS.", [&] (KV& k)
            { S (k, "less_more", 5); S (k, "ld_tgt", -14); S (k, "pc_lp", 17500); S (k, "pc_width", 0.8f); S (k, "hf_lim", -4); S (k, "lim_ceil", -1.2f); });
        add ("Alvo -14 LUFS (aproximado)", "Referência de controle momentâneo/curto prazo para streaming; não mede loudness integrado nem garante normalização de plataforma.", [] (KV& k) { k.push_back ({ "ld_tgt", -14.0f }); k.push_back ({ "lim_ceil", -1.0f }); });
        add ("Referência -23 LUFS (não certificada)", "Ajusta o alvo do controlador para -23 LUFS; não implementa medição integrada com gating nem certifica conformidade EBU R128.", [] (KV& k) { k.push_back ({ "ld_tgt", -23.0f }); k.push_back ({ "bs_tol", 0.5f }); });
        add ("Referência -24 LKFS (não certificada)", "Ajusta o alvo do controlador para -24 LKFS e o teto para -2 dBFS; não certifica conformidade ATSC A/85.", [] (KV& k) { k.push_back ({ "ld_tgt", -24.0f }); k.push_back ({ "lim_ceil", -2.0f }); k.push_back ({ "bs_tol", 1.0f }); });
        return r;
    }();
    return p;
}

inline std::vector<float> presetValues (int index)
{
    auto v = defaultValues(); const auto& ps = presets();
    if (index >= 0 && index < (int) ps.size())
        for (auto& kv : ps[(size_t) index].v) { const int i = paramIndex (kv.first); if (i >= 0) v[(size_t) i] = kv.second; }
    return v;
}

inline Params buildParams (const std::vector<float>& vals)
{
    auto f = [&] (const std::string& id) { const int i = paramIndex (id); return i >= 0 ? vals[(size_t) i] : 0.0f; };
    auto b = [&] (const std::string& id) { return f (id) > 0.5f; };
    auto n = [] (int i) { return std::to_string (i); };
    Params p;
    p.lessMore = f ("less_more"); p.structure = (int) f ("struct_mode"); p.bypass = b ("bypass"); p.procOn = b ("proc_on"); p.passDb = f ("pass_db");
    p.inDb = f ("in_db"); p.dc = b ("dc"); p.hpfOn = b ("hpf_on"); p.hpfHz = f ("hpf_hz"); p.phaseRot = b ("phase_rot");
    p.tstOn = b ("tst_on"); p.tstHz = f ("tst_hz"); p.tstDb = f ("tst_db");
    p.stMode = (int) f ("st_mode"); p.stAmt = f ("st_amt"); p.stRatio = f ("st_ratio"); p.stDepth = f ("st_depth");
    p.bassMono = b ("bmono_on"); p.bassMonoSel = (int) f ("bmono_hz"); p.sub = f ("sub_amt");
    p.eqOn = b ("eq_on"); p.eqSlope = (int) f ("eq_slope");
    p.eq[0].f = f ("eq1_f"); p.eq[0].g = f ("eq1_g"); p.eq[0].q = 0.707f;
    for (int i = 1; i < 4; ++i) { p.eq[i].f = f ("eq" + n (i + 1) + "_f"); p.eq[i].g = f ("eq" + n (i + 1) + "_g"); p.eq[i].q = f ("eq" + n (i + 1) + "_q"); }
    p.hfOn = b ("hf_on"); p.hfTarget = f ("hf_tgt"); p.hfMax = f ("hf_max"); p.djBass = f ("dj_bass");
    p.agcOn = b ("agc_on"); p.agcThr = f ("agc_thr"); p.agcRange = f ("agc_rng"); p.agcRatio = f ("agc_ratio"); p.agcMakeup = f ("agc_mk"); p.agcXo = f ("agc_xo");
    p.agcAtk = f ("agc_atk"); p.agcRel = f ("agc_rel"); p.agcBAtk = f ("agc_batk"); p.agcBRel = f ("agc_brel"); p.agcBThr = f ("agc_bthr");
    p.agcWin = f ("agc_win"); p.agcWinRel = f ("agc_winrel"); p.agcGate = f ("agc_gate"); p.agcCpl = f ("agc_cpl");
    p.mbOn = b ("mb_on"); p.mbDrive = f ("mb_drive"); p.mbRelScale = f ("mb_relscale"); p.mbKnee = f ("mb_knee"); p.mbExp = f ("mb_exp"); p.mbGate = f ("mb_gate");
    p.mbParallel = b ("mb_par"); p.mbPmix = f ("mb_pmix");
    for (int i = 0; i < 4; ++i) p.mbX[i] = f ("mb_x" + n (i + 1));
    p.mbC[0] = f ("mb_c12"); p.mbC[1] = f ("mb_c23"); p.mbC[2] = f ("mb_c34"); p.mbC[3] = f ("mb_c43"); p.mbC[4] = f ("mb_c54");
    for (int i = 0; i < 5; ++i)
    {
        const std::string s = n (i + 1);
        p.mbThr[i] = f ("mb_thr" + s); p.mbRat[i] = f ("mb_rat" + s); p.mbAtk[i] = f ("mb_atk" + s); p.mbRel[i] = f ("mb_rel" + s);
        p.mbGain[i] = f ("mb_gain" + s); p.bmOn[i] = b ("bm_on" + s);
    }
    p.tbDrive = f ("tb_drive"); p.tbX = f ("tb_x"); p.tbRat = f ("tb_rat"); p.tbKnee = f ("tb_knee"); p.tbAtkB = f ("tb_atkb"); p.tbAtkM = f ("tb_atkm");
    p.tbRel = f ("tb_rel"); p.tbThrB = f ("tb_thrb"); p.tbThrM = f ("tb_thrm"); p.tbCpl = f ("tb_cpl"); p.tbGate = f ("tb_gate");
    p.spMode = (int) f ("sp_mode"); p.spThr = f ("sp_thr"); p.spAtk = f ("sp_atk");
    p.bClipMode = (int) f ("bc_mode"); p.bClipDb = f ("bc_db"); p.hfLimDb = f ("hf_lim"); p.pcLp = f ("pc_lp"); p.pcWidth = f ("pc_width");
    p.ldOn = b ("ld_on"); p.ldTarget = f ("ld_tgt"); p.ldRange = f ("ld_rng"); p.bsOn = b ("bs_on"); p.bsTol = f ("bs_tol");
    p.ceilDb = f ("lim_ceil"); p.limRel = f ("lim_rel"); p.limMx = ((int) f ("lim_mode")) == 1; p.limTp = b ("lim_tp");
    return p;
}

// ---- Rastreador de mudancas: destaca na interface o que uma predefinicao alterou ----
struct ChangeTracker
{
    std::vector<std::atomic<long long>> t; std::atomic<int> lastCount { 0 }; std::atomic<long long> lastAt { 0 };
    ChangeTracker() : t (paramDefs().size()) { for (auto& a : t) a.store (0); }
    static long long nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void mark (int i) { t[(size_t) i].store (nowMs()); }
    float glow (int i, int durMs = 3500) const
    { const long long a = t[(size_t) i].load(); if (a == 0) return 0.0f; const long long d = nowMs() - a; return d >= durMs ? 0.0f : 1.0f - (float) d / (float) durMs; }
    int markChanges (const std::vector<float>& oldV, const std::vector<float>& newV)
    { int n = 0; for (size_t i = 0; i < newV.size(); ++i) if (std::fabs (oldV[i] - newV[i]) > 1.0e-4f) { mark ((int) i); ++n; }
      lastCount.store (n); lastAt.store (nowMs()); return n; }
};

// ---- Vista do analisador (osciloscopio + espectro FFT) compartilhada pelas duas interfaces ----
struct AnalyzerView
{
    static constexpr int P = 240;               // pontos do espectro (eixo logaritmico 20 Hz - 20 kHz)
    std::vector<float> specOut = std::vector<float> (P, -100.0f), specIn = std::vector<float> (P, -100.0f), scope = std::vector<float> (512, 0.0f);
    void update (const Analyzer& an, double fs)
    {
        const int n = 4096; std::vector<float> buf ((size_t) n), db ((size_t) n / 2);
        for (int pass = 0; pass < 2; ++pass)
        {
            an.snapshot (pass == 0, n, buf.data());
            fftMagDb (buf.data(), n, db.data());
            auto& dst = pass == 0 ? specOut : specIn;
            for (int p = 0; p < P; ++p)
            {
                const double f0 = 20.0 * std::pow (1000.0, (double) p / P), f1 = 20.0 * std::pow (1000.0, (double) (p + 1) / P);
                int b0 = (int) std::floor (f0 * n / fs), b1 = (int) std::ceil (f1 * n / fs);
                b0 = std::max (1, std::min (b0, n / 2 - 1)); b1 = std::max (b0, std::min (b1, n / 2 - 1));
                float m = -120; for (int b = b0; b <= b1; ++b) m = std::max (m, db[(size_t) b]);
                dst[(size_t) p] = m > dst[(size_t) p] ? m : std::max (m, dst[(size_t) p] - 1.2f);   // ataque rapido, queda lenta
            }
        }
        std::vector<float> s ((size_t) 1024); an.snapshot (true, 1024, s.data());
        int start = 0; for (int i = 0; i < 480; ++i) if (s[(size_t) i] < 0 && s[(size_t) i + 1] >= 0) { start = i; break; }
        for (int i = 0; i < 512; ++i) scope[(size_t) i] = s[(size_t) (start + i)];
    }
};
} // namespace opx
