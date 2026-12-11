// OptiPCx - motor de DSP (estrutura inspirada em processadores broadcast "Trio": AGC de 2 bandas ->
// EQ -> 5 bandas (ou 2 bandas purista) -> loudness -> limitador de pico). Projeto independente.
#pragma once
#include <atomic>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace opx
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }
inline float linToDb (float x)  { return 20.0f * std::log10 (std::max (x, 1.0e-9f)); }
inline float pwrToDb (float p)  { return 10.0f * std::log10 (std::max (p, 1.0e-12f)); }
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float coefMs (float ms, double fs) { return ms <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (0.001 * (double) ms * fs)); }

//==============================================================================
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    inline float process (float x)
    {
        const double xd = x, y = b0 * xd + z1;
        z1 = b1 * xd - a1 * y + z2; z2 = b2 * xd - a2 * y; return (float) y;
    }
    void reset() { z1 = z2 = 0; }
    static double lim (double f, double fs) { return std::min (std::max (f, 10.0), 0.45 * fs); }

    void lowpass (double fs, double f, double q)
    { const double w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double fs, double f, double q)
    { const double w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void allpass (double fs, double f, double q)
    { const double w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q); set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    void peaking (double fs, double f, double q, double gDb)
    { const double A = std::pow (10.0, gDb / 40), w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
      set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void lowShelf (double fs, double f, double q, double gDb)
    { const double A = std::pow (10.0, gDb / 40), w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), be = 2 * std::sqrt (A) * al;
      set (A * ((A + 1) - (A - 1) * c + be), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - be),
           (A + 1) + (A - 1) * c + be, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - be); }
    void highShelf (double fs, double f, double q, double gDb)
    { const double A = std::pow (10.0, gDb / 40), w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), be = 2 * std::sqrt (A) * al;
      set (A * ((A + 1) + (A - 1) * c + be), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - be),
           (A + 1) - (A - 1) * c + be, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - be); }
    void kShelf (double fs)   // ponderacao K (ITU-R BS.1770), estagio 1
    { const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
      const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
      set ((Vh + Vb * K / Q + K * K), 2 * (K * K - Vh), (Vh - Vb * K / Q + K * K), a0, 2 * (K * K - 1), (1 - K / Q + K * K)); }
    void kHp (double fs)      // estagio 2 (RLB)
    { const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / fs), a0 = 1 + K / Q + K * K;
      set (a0, -2 * a0, a0, a0, 2 * (K * K - 1), (1 - K / Q + K * K)); b0 = 1; b1 = -2; b2 = 1; }
};

struct LR4   // Linkwitz-Riley 4a ordem: lo+hi = all-pass
{
    Biquad lp1, lp2, hp1, hp2;
    void set (double fs, double f)
    { const double q = 0.70710678118; lp1.lowpass (fs, f, q); lp2.lowpass (fs, f, q); hp1.highpass (fs, f, q); hp2.highpass (fs, f, q); }
    inline void process (float x, float& lo, float& hi) { lo = lp2.process (lp1.process (x)); hi = hp2.process (hp1.process (x)); }
    inline float ap (float x) { float lo, hi; process (x, lo, hi); return lo + hi; }
};

//==============================================================================
struct EqBand { float f = 1000, g = 0, q = 0.7f; };

struct Params
{
    // geral
    bool dc = true; float inDb = 0, lessMore = 5; bool procOn = true; float passDb = 0; bool bypass = false;
    bool tstOn = false; float tstHz = 1000, tstDb = -20;
    // condicionamento de entrada
    bool hpfOn = true; float hpfHz = 30; bool phaseRot = true; int structure = 0;   // 0 = 5 bandas, 1 = 2 bandas
    // estereo / graves
    int stMode = 0; float stAmt = 0.5f, stRatio = 0.7f, stDepth = 3.0f;
    bool bassMono = false; int bassMonoSel = 0; float sub = 0;
    // EQ
    bool eqOn = true; EqBand eq[4]; int eqSlope = 1; float djBass = 0;
    bool hfOn = false; float hfTarget = -16, hfMax = 6;
    // AGC
    bool agcOn = true;
    float agcThr = -30, agcRange = 25, agcRatio = 8, agcMakeup = 10, agcXo = 200, agcWin = 3, agcWinRel = 0.5f;
    float agcAtk = 200, agcBAtk = 300, agcRel = 2500, agcBRel = 3500, agcBThr = 0, agcGate = -55, agcCpl = 10;
    // multibanda
    bool mbOn = true, mbParallel = false; float mbPmix = 1;
    float mbX[4] { 150, 600, 2200, 7500 };
    float mbThr[5] { -22, -24, -26, -28, -30 }, mbRat[5] { 3, 3, 3, 3, 3 }, mbAtk[5] { 20, 12, 8, 5, 3 }, mbRel[5] { 250, 180, 140, 110, 90 };
    float mbGain[5] { 0, 0, 0, 0, 0 }; bool bmOn[5] { true, true, true, true, true };
    float mbKnee = 6, mbDrive = 0, mbRelScale = 100, mbExp = -70, mbGate = -60;
    float mbC[5] { 20, 20, 20, 20, 6 };          // B1<-B2, B2<-B3, B3<-B4, B4<-B3, B5<-B4 (dB; 20 = sem acoplamento)
    // 2 bandas (purista)
    float tbX = 250, tbDrive = 0, tbThrB = -24, tbThrM = -24, tbRat = 2, tbKnee = 12, tbAtkB = 100, tbAtkM = 60, tbRel = 800, tbCpl = 6, tbGate = -60;
    // modo fala
    int spMode = 0; float spThr = -3, spAtk = 70;
    // distorcao / precode
    int bClipMode = 0; float bClipDb = 6; float hfLimDb = 0;
    float pcLp = 20000, pcWidth = 1.0f;
    // loudness / limitador
    bool ldOn = true; float ldTarget = -23, ldRange = 15; bool bsOn = true; float bsTol = 0;
    float ceilDb = -1, limRel = 80; bool limMx = true, limTp = true;
};

//==============================================================================
struct DcBlock
{
    double x1[2] {}, y1[2] {}, R = 0.9999;
    void prepare (double fs) { R = 1.0 - 2.0 * kPi * 0.1 / fs; }
    inline void process (float& l, float& r)
    {
        float* io[2] { &l, &r };
        for (int c = 0; c < 2; ++c) { const double x = *io[c], y = x - x1[c] + R * y1[c]; x1[c] = x; y1[c] = y; *io[c] = (float) y; }
    }
};

struct PhaseRotator   // torna a voz mais simetrica (reduz o fator de crista) sem distorcao nao linear
{
    Biquad a[2][2];
    void prepare (double fs) { for (int c = 0; c < 2; ++c) { a[c][0].allpass (fs, 160, 0.6); a[c][1].allpass (fs, 420, 0.7); } }
    inline void process (float& l, float& r) { l = a[0][1].process (a[0][0].process (l)); r = a[1][1].process (a[1][0].process (r)); }
};

struct SubSynth
{
    Biquad lp, o1, o2; float env = 0, aC = 0, rC = 0; bool wasPos = false, state = false;
    void prepare (double fs) { lp.lowpass (fs, 120, 0.7071); o1.lowpass (fs, 70, 0.7071); o2.lowpass (fs, 70, 0.7071); aC = coefMs (5, fs); rC = coefMs (60, fs); }
    inline float process (float mono)
    {
        const float b = lp.process (mono), a = std::fabs (b);
        env = a > env ? a + (env - a) * aC : a + (env - a) * rC;
        const float h = 0.002f;
        if (b > h && ! wasPos) { wasPos = true; state = ! state; } else if (b < -h) wasPos = false;
        return o2.process (o1.process ((state ? 1.0f : -1.0f) * env));
    }
};

struct EqBank   // shelf de graves (6/12/18 dB/oitava) + 3 bandas parametricas em sino
{
    Biquad f[2][4];
    void setup (double fs, const Params& p)
    {
        const double qs[3] { 0.40, 0.707, 1.0 };
        for (int c = 0; c < 2; ++c)
        {
            f[c][0].lowShelf (fs, p.eq[0].f, qs[std::max (0, std::min (2, p.eqSlope))], p.eq[0].g);
            for (int b = 1; b < 4; ++b) f[c][b].peaking (fs, p.eq[b].f, p.eq[b].q, p.eq[b].g);
        }
    }
    inline void process (float& l, float& r) { for (int b = 0; b < 4; ++b) { l = f[0][b].process (l); r = f[1][b].process (r); } }
};

struct HfEnhancer   // shelf de 6 dB/oit em 4 kHz que mantem constante a razao energia-HF / banda larga
{
    Biquad hp, sh[2]; double pHf = 0, pBb = 0; float boost = 0, lastBoost = -99, c = 0, sl = 0; int cnt = 0; double fs = 48000;
    void prepare (double sr) { fs = sr; hp.highpass (fs, 4000, 0.7071); c = coefMs (300, fs); sl = 1.0f / (float) (0.5 * fs);
        sh[0].highShelf (fs, 4000, 0.7, 0); sh[1].highShelf (fs, 4000, 0.7, 0); }
    inline void process (float& l, float& r, bool on, float target, float maxDb)
    {
        const float m = 0.5f * (l + r), h = hp.process (m);
        pHf = c * pHf + (1 - c) * h * h; pBb = c * pBb + (1 - c) * m * m;
        float want = boost;
        if (! on) want = 0;
        else if (pwrToDb ((float) pBb) > -60.0f) want = clampf (target - (pwrToDb ((float) pHf) - pwrToDb ((float) pBb)), 0.0f, maxDb);
        boost += (want - boost) * sl;
        if (++cnt >= 16) { cnt = 0;
            if (std::fabs (boost - lastBoost) > 0.02f) { sh[0].highShelf (fs, 4000, 0.7, boost); sh[1].highShelf (fs, 4000, 0.7, boost); lastBoost = boost; } }
        l = sh[0].process (l); r = sh[1].process (r);
    }
};

//==============================================================================
struct AP1 { float a = 0, x1 = 0, y1 = 0; inline float process (float x) { const float y = -a * x + x1 + a * y1; x1 = x; y1 = y; return y; } };

struct StereoEnhancer   // estilos: 1 = "222" (realca L-R nos transientes), 2 = "Delay" (L-R atrasado/decorrelacionado), 3 = sintetizador mono->estereo
{
    AP1 A[3], B[3]; std::vector<float> dly; int dp = 0, dN = 1;
    float pM = 0, pS = 0, pR = 0, gate = 0, cP = 0, fast = 0, slow = 0, fC = 0, sC = 0; int silent = 0, silentLimit = 12000; bool rSil = false; double fs = 48000;
    void prepare (double sr)
    {
        fs = sr; const float ca[3] { 0.25f, 0.70f, 0.93f }, cb[3] { -0.15f, 0.50f, 0.86f };
        for (int i = 0; i < 3; ++i) { A[i].a = ca[i]; B[i].a = cb[i]; }
        cP = coefMs (50, fs); silentLimit = (int) (0.3 * fs); fC = coefMs (3, fs); sC = coefMs (120, fs);
        dly.assign ((size_t) (0.02 * fs) + 8, 0.0f); dp = 0;
    }
    inline void process (float& l, float& r, int mode, float amt, float ratio, float depthMs)
    {
        pR = cP * pR + (1 - cP) * r * r;
        if (pR < 1.0e-9f) { if (++silent > silentLimit) rSil = true; } else if (pR > 1.0e-7f) { silent = 0; rSil = false; }
        const float M = 0.5f * (l + r); float S = 0.5f * (l - r);

        // sempre atualiza os estados
        float a = M, b = M; for (int i = 0; i < 3; ++i) { a = A[i].process (a); b = B[i].process (b); }
        const int n = (int) dly.size(); dly[(size_t) dp] = S;
        const int d = std::max (1, std::min (n - 2, (int) (depthMs * 0.001 * fs)));
        const float Sd = dly[(size_t) ((dp - d + n) % n)]; dp = (dp + 1) % n;
        pM = cP * pM + (1 - cP) * M * M; pS = cP * pS + (1 - cP) * S * S;
        fast = fC * fast + (1 - fC) * std::fabs (M); slow = sC * slow + (1 - sC) * std::fabs (M);
        if (mode == 0) return;

        const float ratioDb = pwrToDb (pS) - pwrToDb (pM);
        float gT = clampf ((ratioDb + 24.0f) / 8.0f, 0.0f, 1.0f);     // quase-mono desbalanceado -> sem realce
        if (mode == 3) gT = clampf ((-10.0f - ratioDb) / 10.0f, 0.0f, 1.0f);   // sintetizador: so atua em mono
        gate += (gT - gate) * 0.001f;

        if (mode == 1)   // "222": mais L-R quando ha transiente em L+R, limitado a razao S/M
        {
            const float tr = clampf ((fast - slow) / (slow + 1.0e-4f), 0.0f, 1.0f);
            float g = 1.0f + amt * 2.0f * tr * gate;
            const float sE = std::sqrt (pS) + 1.0e-6f, mE = std::sqrt (pM) + 1.0e-6f;
            const float cap = std::max (1.0f, ratio * mE / sE);              // nao reduz o que ja excede o limite
            S *= std::min (g, cap);
        }
        else if (mode == 2) S += amt * 0.8f * gate * Sd;
        else if (mode == 3)
        {
            bool wide = rSil;
            if (rSil) { r = l; }
            S = 0.5f * (l - r);
            S += amt * (wide ? 0.9f : 0.5f) * gate * (a - b);
        }
        l = M + S; r = M - S;
    }
};

struct WidthLimit    // PreCode: limita a razao S/M para reduzir artefatos de estereo em codecs de baixo bitrate
{
    float pM = 0, pS = 0, c = 0, sc = 1; void prepare (double fs) { c = coefMs (30, fs); }
    inline void process (float& l, float& r, float w)
    {
        if (w >= 0.999f) { sc += (1 - sc) * 0.01f; return; }
        const float M = 0.5f * (l + r), S = 0.5f * (l - r);
        pM = c * pM + (1 - c) * M * M; pS = c * pS + (1 - c) * S * S;
        const float mE = std::sqrt (pM) + 1.0e-6f, sE = std::sqrt (pS) + 1.0e-6f;
        const float target = sE > w * mE ? (w * mE / sE) : 1.0f;
        sc += (target - sc) * 0.02f;
        l = M + S * sc; r = M - S * sc;
    }
};

struct SpeechDetector   // detector fala/musica: centrado + pausas silabicas + fluxo de energia
{
    int frameN = 960, cnt = 0, hp = 0, filled = 0, up = 0, down = 0; double aM = 0, aS = 0;
    static constexpr int H = 75; float hM[H] {}, hS[H] {}; bool speech = false;
    void prepare (double fs) { frameN = (int) (0.02 * fs); cnt = 0; aM = aS = 0; hp = filled = up = down = 0; speech = false; }
    inline void push (float m, float s)
    {
        aM += (double) m * m; aS += (double) s * s;
        if (++cnt < frameN) return;
        hM[hp] = (float) (aM / cnt); hS[hp] = (float) (aS / cnt); aM = aS = 0; cnt = 0;
        hp = (hp + 1) % H; filled = std::min (filled + 1, H);
        if (filled < 50) return;
        float mx = -200, flux = 0, prev = 0; double sumM = 0, sumS = 0;
        for (int i = 0; i < filled; ++i) { const float db = pwrToDb (hM[i]); mx = std::max (mx, db); sumM += hM[i]; sumS += hS[i]; }
        int dips = 0, n = 0;
        for (int i = 0; i < filled; ++i) { const float db = pwrToDb (hM[(hp + i) % H]); if (i) flux += std::fabs (db - prev); prev = db; if (db < mx - 15.0f) ++dips; ++n; }
        flux /= (float) std::max (1, n - 1);
        const bool centered = pwrToDb ((float) (sumS / (sumM + 1e-12))) < -14.0f;
        const bool cond = mx > -55.0f && centered && flux > 1.8f && (float) dips / (float) n > 0.10f;
        if (cond) { ++up; down = 0; } else { ++down; up = 0; }
        if (up > 20) speech = true; else if (down > 100) speech = false;
    }
};

//==============================================================================
inline float compGainDb (float lvDb, float thr, float ratio, float knee)   // <= 0
{
    const float over = lvDb - thr, slope = 1.0f / std::max (1.0f, ratio) - 1.0f, k = std::max (knee, 0.01f);
    if (2 * over < -k) return 0.0f;
    if (2 * std::fabs (over) <= k) { const float t = over + k * 0.5f; return slope * t * t / (2 * k); }
    return slope * over;
}

struct Agc   // AGC de 2 bandas (mestre/graves), janela de zona-alvo com release lento, gate de silencio, acoplamento
{
    LR4 xo[2]; float pw[2] { 1e-6f, 1e-6f }, gr[2] { 10, 10 }, pwC = 0, atk[2] {}, rel[2] {}, depth = 1, winStep = 0, meter = 10; bool gated = false;
    void update (const Params& p, double fs, float d)
    {
        xo[0].set (fs, p.agcXo); xo[1].set (fs, p.agcXo); pwC = coefMs (80, fs); depth = d;
        atk[0] = coefMs (p.agcBAtk, fs); atk[1] = coefMs (p.agcAtk, fs); rel[0] = coefMs (p.agcBRel, fs); rel[1] = coefMs (p.agcRel, fs);
        winStep = p.agcWinRel / (float) fs;
    }
    inline void process (float& l, float& r, const Params& p)
    {
        float lo[2], hi[2]; xo[0].process (l, lo[0], hi[0]); xo[1].process (r, lo[1], hi[1]);
        gated = false;
        for (int b = 0; b < 2; ++b)
        {
            const float x0 = b == 0 ? lo[0] : hi[0], x1 = b == 0 ? lo[1] : hi[1];
            pw[b] = pwC * pw[b] + (1 - pwC) * 0.5f * (x0 * x0 + x1 * x1);
            const float lvl = pwrToDb (pw[b]), thr = p.agcThr + (b == 0 ? p.agcBThr : 0.0f);
            const float ratio = 1.0f + (p.agcRatio - 1.0f) * depth;
            float want = clampf ((lvl - thr) * (1.0f - 1.0f / ratio), 0.0f, p.agcRange);
            if (lvl < p.agcGate) { want = gr[b]; if (b == 1) gated = true; }
            if (b == 1)   // mestre: janela
            {
                const float d = want - gr[b], half = 0.5f * p.agcWin;
                if (std::fabs (d) <= half) gr[b] += clampf (d, -winStep, winStep);          // dentro da janela: deriva lentamente
                else { const float tgt = d > half ? want - half : want + half; const float c = tgt > gr[b] ? atk[b] : rel[b]; gr[b] = tgt + (gr[b] - tgt) * c; }
            }
            else { const float c = want > gr[b] ? atk[b] : rel[b]; gr[b] = want + (gr[b] - want) * c; }
        }
        float e0 = gr[0], e1 = gr[1];
        const float diff = gr[0] - gr[1], ex = std::fabs (diff) - p.agcCpl;
        if (ex > 0) { const float s = diff > 0 ? 1.f : -1.f; e0 -= s * ex * 0.5f; e1 += s * ex * 0.5f; }
        meter = 0.5f * (e0 + e1);
        const float g0 = dbToLin (-e0 + p.agcMakeup), g1 = dbToLin (-e1 + p.agcMakeup);
        l = lo[0] * g0 + hi[0] * g1; r = lo[1] * g0 + hi[1] * g1;
    }
};

inline float shapedClip (float x, float t, float knee)   // 0 = duro ... 1 = suave
{
    const float a = std::fabs (x), k = std::max (0.001f, t * knee), lo = t - k, hi = t + k;
    if (a <= lo) return x;
    if (a >= hi) return x < 0 ? -t : t;
    const float u = (a - lo) / (hi - lo), y = lo + (t - lo) * std::sin (u * 1.5707963f);
    return x < 0 ? -y : y;
}

struct MultiBand   // compressor de 5 bandas: expansor descendente, gate, acoplamentos B1<-B2..., bandmix, clipper de graves, limitador de HF
{
    LR4 split[2][4], comp[2][6];
    float env[5] {}, atkN[5] {}, atkS[5] {}, rel[5] {}, depth = 1, smC = 0.01f, relC = 0.0005f;
    float grMeter[5] {}, held[5] {}, gs[5] { 1, 1, 1, 1, 1 }, hfEnv = 0, hfRel = 0; bool gated = false; double fs = 48000;
    void update (const Params& p, double sr, float d)
    {
        fs = sr; depth = d;
        const int cf[6] { 1, 2, 3, 2, 3, 3 };
        for (int c = 0; c < 2; ++c)
        { for (int k = 0; k < 4; ++k) split[c][k].set (fs, p.mbX[k]); for (int k = 0; k < 6; ++k) comp[c][k].set (fs, p.mbX[cf[k]]); }
        for (int k = 0; k < 5; ++k)
        { atkN[k] = coefMs (p.mbAtk[k], fs); atkS[k] = coefMs (p.mbAtk[k] * p.spAtk / 100.0f, fs); rel[k] = coefMs (p.mbRel[k] * p.mbRelScale / 100.0f, fs); }
        smC = 1.0f - coefMs (2.0f, fs); hfRel = coefMs (40, fs);
    }
    inline void process (float& l, float& r, const Params& p, bool speech, float ceilLin)
    {
        const float dryL = l, dryR = r;
        float b[2][5], in[2] { l, r };
        for (int c = 0; c < 2; ++c) { float rest = in[c], lo, hi; for (int k = 0; k < 4; ++k) { split[c][k].process (rest, lo, hi); b[c][k] = lo; rest = hi; } b[c][4] = rest; }

        const float thrOff = (speech ? p.spThr : 0.0f) - p.mbDrive;
        double es = 0;
        for (int k = 0; k < 5; ++k)
        {
            const float lv = std::max (std::fabs (b[0][k]), std::fabs (b[1][k])), a = speech ? atkS[k] : atkN[k];
            env[k] = lv > env[k] ? lv + (env[k] - lv) * a : lv + (env[k] - lv) * rel[k];
            es += (double) env[k] * env[k];
        }
        gated = linToDb ((float) std::sqrt (es)) < p.mbGate;

        float gr[5];
        for (int k = 0; k < 5; ++k)
        {
            if (! gated)
            {
                const float lvDb = linToDb (env[k]);
                const float ratio = 1.0f + (p.mbRat[k] - 1.0f) * depth;
                float g = compGainDb (lvDb, p.mbThr[k] + thrOff, ratio, p.mbKnee);
                if (p.mbExp > -69.0f && lvDb < p.mbExp) g += std::max (-12.0f, 0.5f * (lvDb - p.mbExp));   // expansor descendente
                held[k] = g;
            }
            gr[k] = held[k];
        }
        if (gated) gr[0] = std::min (0.0f, gr[1] + p.djBass);   // graves da voz: banda 1 segue a vizinha (+ reforco DJ opcional)
        const int fol[5] { 0, 1, 2, 3, 4 }, led[5] { 1, 2, 3, 2, 3 };
        for (int pass = 0; pass < 2; ++pass)
            for (int j = 0; j < 5; ++j) if (p.mbC[j] < 20.0f) gr[fol[j]] = std::min (gr[fol[j]], gr[led[j]] + p.mbC[j]);

        float g[5];
        for (int k = 0; k < 5; ++k)
        {
            const float tgt = p.bmOn[k] ? dbToLin (gr[k] + p.mbGain[k]) : 0.0f;
            gs[k] += (tgt - gs[k]) * smC;
            g[k] = gs[k]; grMeter[k] += (-gr[k] - grMeter[k]) * 0.0005f;
        }
        const float bcT = ceilLin * dbToLin (-p.bClipDb);
        const float bcKnee = p.bClipMode == 1 ? 0.8f : (p.bClipMode == 2 ? 0.45f : 0.02f); // modo duro: joelho de 2%
        const float hfT = p.hfLimDb < -0.05f ? dbToLin (p.hfLimDb) : 0.0f;
        // Detector HF estéreo-linkado: mede o maior pico dos dois canais uma única vez
        // por amostra. Evita que o resultado dependa da ordem L/R do loop de recomposição.
        float hfGain = 1.0f;
        if (hfT > 0.0f)
        {
            const float hfPeak = std::max (std::fabs (b[0][4] * g[4]), std::fabs (b[1][4] * g[4]));
            hfEnv = hfPeak > hfEnv ? hfPeak : hfPeak + (hfEnv - hfPeak) * hfRel;
            if (hfEnv > hfT) hfGain = hfT / hfEnv;
        }

        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            float y0 = b[c][0] * g[0], y1 = b[c][1] * g[1], y2 = b[c][2] * g[2], y3 = b[c][3] * g[3], y4 = b[c][4] * g[4];
            if (p.bClipMode > 0) y0 = shapedClip (y0, bcT, bcKnee);                          // clipper de graves embutido
            y4 *= hfGain;
            y1 = comp[c][4].ap (comp[c][3].ap (y1));
            y2 = comp[c][5].ap (y2);
            out[c] = y0 + y1 + y2 + y3 + y4;
        }
        if (p.mbParallel)
        {
            // mbPmix representa a proporcao do sinal seco (0 = 100% processado,
            // 1 = 100% seco). Soma ponderada evita o aumento de nivel de uma
            // soma seca + processada em ganho integral.
            const float dryMix = clampf (p.mbPmix, 0.0f, 1.0f);
            const float wetMix = 1.0f - dryMix;
            l = wetMix * out[0] + dryMix * dryL;
            r = wetMix * out[1] + dryMix * dryR;
        }
        else { l = out[0]; r = out[1]; }
    }
};

struct TwoBand   // estrutura "purista" de 2 bandas (graves/mestre): sem re-equalizacao dinamica dos agudos
{
    LR4 xo[2]; float env[2] {}, atk[2] {}, rel = 0, held[2] {}, gs[2] { 1, 1 }, smC = 0.01f; float grMeter[2] {}; bool gated = false;
    void update (const Params& p, double fs, float depthLM)
    {
        (void) depthLM; xo[0].set (fs, p.tbX); xo[1].set (fs, p.tbX);
        atk[0] = coefMs (p.tbAtkB, fs); atk[1] = coefMs (p.tbAtkM, fs); rel = coefMs (p.tbRel, fs); smC = 1.0f - coefMs (2.0f, fs);
    }
    inline void process (float& l, float& r, const Params& p, float depth)
    {
        float lo[2], hi[2]; xo[0].process (l, lo[0], hi[0]); xo[1].process (r, lo[1], hi[1]);
        const float lv[2] { std::max (std::fabs (lo[0]), std::fabs (lo[1])), std::max (std::fabs (hi[0]), std::fabs (hi[1])) };
        for (int k = 0; k < 2; ++k) env[k] = lv[k] > env[k] ? lv[k] + (env[k] - lv[k]) * atk[k] : lv[k] + (env[k] - lv[k]) * rel;
        gated = linToDb (std::sqrt (env[0] * env[0] + env[1] * env[1])) < p.tbGate;
        float gr[2];
        for (int k = 0; k < 2; ++k)
        {
            if (! gated) held[k] = compGainDb (linToDb (env[k]), (k == 0 ? p.tbThrB : p.tbThrM) - p.tbDrive, 1.0f + (p.tbRat - 1.0f) * depth, p.tbKnee);
            gr[k] = held[k];
        }
        gr[0] = std::min (gr[0], gr[1] + p.tbCpl);       // acoplamento graves <- mestre
        for (int k = 0; k < 2; ++k) { gs[k] += (dbToLin (gr[k]) - gs[k]) * smC; grMeter[k] += (-gr[k] - grMeter[k]) * 0.0005f; }
        l = lo[0] * gs[0] + hi[0] * gs[1]; r = lo[1] * gs[0] + hi[1] * gs[1];
    }
};

struct LoudMeter   // BS.1770: momentaneo (400 ms) e curto prazo (3 s)
{
    Biquad sh[2], hp[2]; std::vector<float> ring; int n3 = 1, n4 = 1, pos = 0; double sumS = 0, sumM = 0;
    void prepare (double fs)
    { for (int c = 0; c < 2; ++c) { sh[c].kShelf (fs); hp[c].kHp (fs); sh[c].reset(); hp[c].reset(); }
      n3 = (int) (3.0 * fs); n4 = (int) (0.4 * fs); ring.assign ((size_t) n3, 0.0f); pos = 0; sumS = sumM = 0; }
    inline void push (float l, float r)
    {
        const float a = hp[0].process (sh[0].process (l)), b = hp[1].process (sh[1].process (r)), v = a * a + b * b;
        int q = pos - n4; if (q < 0) q += n3;
        sumS += v - ring[(size_t) pos]; sumM += v - ring[(size_t) q]; ring[(size_t) pos] = v; if (++pos >= n3) pos = 0;
    }
    float momentary() const { return -0.691f + pwrToDb ((float) (std::max (sumM, 0.0) / n4)); }
    float shortTerm() const { return -0.691f + pwrToDb ((float) (std::max (sumS, 0.0) / n3)); }
};

inline float softClip (float x, float c)
{
    const float a = std::fabs (x), t = 0.95f * c;
    if (a <= t) return x;
    const float k = c - t, y = t + k * std::tanh ((a - t) / k);
    return x < 0 ? -y : y;
}

struct Limiter   // limitador look-ahead com estimativa true-peak 4x por FIR sinc de 32 taps
{
    static constexpr int TAPS = 32, PHASES = 3, LAG = 16;
    int N = 96, D = 110, dp = 0, rp = 0;
    std::vector<float> dly[2], rh;
    float env = 1, envLo = 1, grLoDb = 0, hist[2][TAPS] {}, tp[PHASES][TAPS] {};
    LR4 xo[2];

    void prepare (double fs)
    {
        N = std::max (2, (int) std::lround (fs * 0.002));
        D = N - 1 + LAG;
        dly[0].assign ((size_t) D, 0.f);
        dly[1].assign ((size_t) D, 0.f);
        rh.assign ((size_t) N, 1.f);
        dp = rp = 0;
        env = envLo = 1;
        grLoDb = 0;
        std::memset (hist, 0, sizeof hist);
        xo[0].set (fs, 250);
        xo[1].set (fs, 250);

        // Interpolador polifásico 4x: fases 1/4, 1/2 e 3/4.
        // FIR sinc de 32 taps com janela Blackman-Harris de 4 termos.
        // Cada fase é normalizada para ganho DC unitário.
        for (int ph = 0; ph < PHASES; ++ph)
        {
            const double frac = 0.25 * (ph + 1);
            double sum = 0.0;
            for (int j = 0; j < TAPS; ++j)
            {
                const double delta = (double) j - (15.0 + frac);
                const double ad = std::fabs (delta);
                const double x = ad / 16.0;
                double w = 0.0;
                if (x < 1.0)
                    w = 0.35875 + 0.48829 * std::cos (kPi * x)
                                  + 0.14128 * std::cos (2.0 * kPi * x)
                                  + 0.01168 * std::cos (3.0 * kPi * x);
                const double sinc = ad < 1.0e-12 ? 1.0 : std::sin (kPi * delta) / (kPi * delta);
                tp[ph][j] = (float) (sinc * w);
                sum += tp[ph][j];
            }
            const double inv = 1.0 / sum;
            for (int j = 0; j < TAPS; ++j)
                tp[ph][j] = (float) (tp[ph][j] * inv);
        }
    }

    inline float peakOf (int c, float x, bool useTp)
    {
        float* h = hist[c];
        std::memmove (h, h + 1, sizeof (float) * (TAPS - 1));
        h[TAPS - 1] = x;

        // O índice 15 é o instante inteiro alinhado com o atraso LAG.
        float pk = std::fabs (h[15]);
        if (useTp)
            for (int ph = 0; ph < PHASES; ++ph)
            {
                double v = 0.0;
                for (int j = 0; j < TAPS; ++j)
                    v += (double) tp[ph][j] * h[j];
                pk = std::max (pk, (float) std::fabs (v));
            }
        return pk;
    }

    inline void process (float& l, float& r, float ceil, float relMs, bool mx, bool useTp, double fs, float& grDb)
    {
        const float pk = std::max (peakOf (0, l, useTp), peakOf (1, r, useTp));
        // Reserva conservadora de 0,5 dB para erro residual do estimador,
        // alterações de forma de onda e tolerâncias de ponto flutuante.
        const float cd = useTp ? ceil * dbToLin (-0.5f) : ceil;
        rh[(size_t) rp] = pk > cd ? cd / pk : 1.0f;
        if (++rp >= N) rp = 0;

        // Menor ganho requerido na janela look-ahead; não fazer média dos mínimos.
        float g = 1.0f;
        for (float v : rh) g = std::min (g, v);

        const float depth = -linToDb (env);
        env = g < env ? g : g + (env - g) * coefMs (relMs * (1.0f + depth / 6.0f), fs);
        envLo = g < envLo ? g : g + (envLo - g) * coefMs (relMs * 3.0f * (1.0f + depth / 6.0f), fs);

        const float xl = dly[0][(size_t) dp], xr = dly[1][(size_t) dp];
        dly[0][(size_t) dp] = l;
        dly[1][(size_t) dp] = r;
        if (++dp >= D) dp = 0;

        float lo[2], hi[2];
        xo[0].process (xl, lo[0], hi[0]);
        xo[1].process (xr, lo[1], hi[1]);
        if (mx && ! useTp)
        {
            // MX uses independent low/high envelope behavior only in sample-peak mode.
            // In True Peak mode, use the wideband delayed signal: the detector and gain
            // then act on the exact waveform presented to the output, avoiding
            // inter-sample overshoot introduced by crossover recombination.
            const float gl = std::min (env, envLo);
            l = env * hi[0] + gl * lo[0];
            r = env * hi[1] + gl * lo[1];
        }
        else
        {
            // True Peak safety takes priority over MX split-band release behavior.
            l = env * xl;
            r = env * xr;
        }
        l = softClip (l, ceil);
        r = softClip (r, ceil);
        grDb = linToDb (env);
        grLoDb = mx ? linToDb (std::min (env, envLo)) : grDb;
    }
};

//==============================================================================
struct Analyzer   // buffers circulares (escrita no audio, leitura na interface) para osciloscopio e FFT
{
    static constexpr int N = 8192;
    std::array<float, N> in {}, out {}; std::atomic<int> wp { 0 };
    inline void push (float i, float o) { const int w = wp.load (std::memory_order_relaxed); in[(size_t) w] = i; out[(size_t) w] = o; wp.store ((w + 1) & (N - 1), std::memory_order_release); }
    void snapshot (bool output, int n, float* dst) const
    { const int w = wp.load (std::memory_order_acquire); const auto& s = output ? out : in; for (int i = 0; i < n; ++i) dst[i] = s[(size_t) ((w - n + i) & (N - 1))]; }
};

// FFT radix-2 -> magnitude em dB (janela de Hann). n = potencia de 2; saida com n/2 valores.
inline void fftMagDb (const float* x, int n, float* outDb)
{
    std::vector<float> re ((size_t) n), im ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i) re[(size_t) i] = x[i] * (0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) (n - 1)));
    for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap (re[(size_t) i], re[(size_t) j]); } }
    for (int len = 2; len <= n; len <<= 1)
    {
        const float ang = -2.0f * (float) kPi / (float) len, wr = std::cos (ang), wi = std::sin (ang);
        for (int i = 0; i < n; i += len)
        {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; ++k)
            {
                const size_t a = (size_t) (i + k), b = (size_t) (i + k + len / 2);
                const float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                const float ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr;
            }
        }
    }
    for (int i = 0; i < n / 2; ++i) outDb[i] = pwrToDb ((re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i]) * 4.0f / ((float) n * (float) n) * 4.0f);
}

//==============================================================================
struct Meters
{
    std::atomic<float> inPk { -90 }, outPk { -90 }, agcGr { 0 }, limGr { 0 }, mom { -90 }, shortT { -90 }, ldGain { 0 };
    std::atomic<float> inL { -90 }, inR { -90 }, outL { -90 }, outR { -90 };
    std::atomic<float> agcB { 0 }, hfBoost { 0 }, stAct { 0 }, bassGr { 0 }, ldGr { 0 };
    std::atomic<float> speech { 0 }, agcGate { 0 }, mbGate { 0 }, structure { 0 };
    std::atomic<float> mb[5] {};
};

class Engine
{
public:
    Meters meters; Analyzer analyzer;

    void prepare (double sr)
    {
        fs = sr; dc.prepare (fs); rot.prepare (fs); sub.prepare (fs); st.prepare (fs); hf.prepare (fs); lim.prepare (fs); wl.prepare (fs);
        pre.prepare (fs); post.prepare (fs); spd.prepare (fs);
        sc = 1.0f - coefMs (20, fs); mixC = 1.0f - coefMs (50, fs); pkDecay = coefMs (300, fs);
        ldGain = bsGain = ldDes = bsDes = 0; mixSm = P.procOn ? 1.0f : 0.0f; inSm = 1.0f; passSm = 1.0f; tick = 0; mMom = mShort = -90; tonePh = 0;
        rawDly[0].assign ((size_t) lim.D, 0.0f); rawDly[1].assign ((size_t) lim.D, 0.0f); rawPos = 0; bypSm = P.bypass ? 1.0f : 0.0f;
        for (int c = 0; c < 2; ++c) { pcLp[c].reset(); }
    }
    int latency() const { return lim.D; }
    double sampleRate() const { return fs; }

    void setParams (const Params& p)
    {
        P = p; const float depth = clampf (P.lessMore / 5.0f, 0.0f, 2.0f);
        for (int c = 0; c < 2; ++c)
        { hpf[c].highpass (fs, P.hpfHz, 0.7071); bass[c].set (fs, P.bassMonoSel == 0 ? 80.0 : 100.0);
          const double f = std::min ((double) P.pcLp, 0.45 * fs); pcLp[c].lowpass (fs, f, 0.7071); pcLp2[c].lowpass (fs, f, 0.7071); }
        eq.setup (fs, P); agc.update (P, fs, depth); mb.update (P, fs, depth); tb.update (P, fs, depth);
        inTarget = dbToLin (P.inDb); passTarget = dbToLin (P.passDb); ceilLin = dbToLin (P.ceilDb);
        ldAtk = coefMs (40, fs); ldRel = coefMs (1500, fs); bsAtk = coefMs (8, fs); bsRel = coefMs (400, fs);
        depthLM = depth;
    }

    void process (float* pl, float* pr, int n)
    {
        float limGr = 0;
        for (int i = 0; i < n; ++i)
        {
            float L = pl[i], R = pr[i];
            const float rawL = L, rawR = R;
            inPk = std::max (inPk * pkDecay, std::max (std::fabs (L), std::fabs (R)));
            inPkL = std::max (inPkL * pkDecay, std::fabs (L)); inPkR = std::max (inPkR * pkDecay, std::fabs (R));

            passSm += (passTarget - passSm) * sc;
            const float passL = L * passSm, passR = R * passSm;

            if (P.tstOn) { tonePh += 2.0 * kPi * P.tstHz / fs; if (tonePh > 2 * kPi) tonePh -= 2 * kPi; L = R = (float) std::sin (tonePh) * dbToLin (P.tstDb); }

            // ---- condicionamento de entrada ----
            if (P.dc) dc.process (L, R);
            inSm += (inTarget - inSm) * sc; L *= inSm; R *= inSm;
            if (P.hpfOn) { L = hpf[0].process (L); R = hpf[1].process (R); }
            if (P.phaseRot) rot.process (L, R);
            spd.push (0.5f * (L + R), 0.5f * (L - R));
            const bool isSp = P.spMode == 2 || (P.spMode == 0 && spd.speech);

            // ---- AGC de 2 bandas -> estereo -> graves -> EQ -> HF ----
            if (P.agcOn) agc.process (L, R, P);
            st.process (L, R, P.stMode, P.stAmt, P.stRatio, P.stDepth);
            wl.process (L, R, P.pcWidth);
            if (P.bassMono)
            {
                float loL, hiL, loR, hiR; bass[0].process (L, loL, hiL); bass[1].process (R, loR, hiR);
                const float m = 0.5f * (loL + loR); L = m + hiL; R = m + hiR;
            }
            if (P.sub > 0.0f && ! isSp) { const float s = sub.process (0.5f * (L + R)) * P.sub; L += s; R += s; }
            if (P.eqOn) eq.process (L, R);
            hf.process (L, R, P.hfOn, P.hfTarget, P.hfMax);

            // ---- dinamica: 5 bandas OU 2 bandas ----
            if (P.structure == 1) tb.process (L, R, P, depthLM);
            else if (P.mbOn) mb.process (L, R, P, isSp, ceilLin);

            // ---- controle de loudness (feed-forward, K-weighted) ----
            pre.push (L, R);
            if (++tick >= 64)
            {
                tick = 0;
                const float Lm = pre.momentary(), Ls = pre.shortTerm(), Lc = 0.4f * Lm + 0.6f * Ls; const bool active = Lm > -60.0f;
                if (! P.ldOn) ldDes = 0; else if (active) ldDes = clampf (P.ldTarget - Lc, -20.0f, P.ldRange);
                bsDes = (P.bsOn && active) ? std::min (0.0f, (P.ldTarget + P.bsTol) - (Lm + ldGain)) : 0.0f;
                mMom = post.momentary(); mShort = post.shortTerm();
            }
            ldGain = ldDes + (ldGain - ldDes) * (ldDes < ldGain ? ldAtk : ldRel);
            bsGain = bsDes + (bsGain - bsDes) * (bsDes < bsGain ? bsAtk : bsRel);
            const float g = dbToLin (ldGain + bsGain); L *= g; R *= g;

            // ---- passagem suave: processado <-> pass-through (ambos seguem para o limitador) ----
            mixSm += ((P.procOn ? 1.0f : 0.0f) - mixSm) * mixC;
            L = passL * (1.0f - mixSm) + L * mixSm; R = passR * (1.0f - mixSm) + R * mixSm;

            // ---- PreCode: passa-baixas para codecs de baixo bitrate; depois limitador de pico ----
            if (P.pcLp < 19900.0f) { L = pcLp2[0].process (pcLp[0].process (L)); R = pcLp2[1].process (pcLp[1].process (R)); }
            lim.process (L, R, ceilLin, P.limRel, P.limMx, P.limTp, fs, limGr);

            // ---- bypass total (mesma latencia) ----
            const float dryL = rawDly[0][(size_t) rawPos], dryR = rawDly[1][(size_t) rawPos];
            rawDly[0][(size_t) rawPos] = rawL; rawDly[1][(size_t) rawPos] = rawR; if (++rawPos >= (int) rawDly[0].size()) rawPos = 0;
            bypSm += ((P.bypass ? 1.0f : 0.0f) - bypSm) * sc;
            L = L * (1.0f - bypSm) + dryL * bypSm; R = R * (1.0f - bypSm) + dryR * bypSm;

            post.push (L, R);
            outPk = std::max (outPk * pkDecay, std::max (std::fabs (L), std::fabs (R)));
            outPkL = std::max (outPkL * pkDecay, std::fabs (L)); outPkR = std::max (outPkR * pkDecay, std::fabs (R));
            analyzer.push (0.5f * (dryL + dryR), 0.5f * (L + R));
            pl[i] = L; pr[i] = R;
        }
        meters.inPk = linToDb (inPk); meters.outPk = linToDb (outPk);
        meters.agcGr = agc.meter; meters.limGr = limGr; meters.mom = mMom; meters.shortT = mShort; meters.ldGain = ldGain + bsGain;
        meters.inL = linToDb (inPkL); meters.inR = linToDb (inPkR); meters.outL = linToDb (outPkL); meters.outR = linToDb (outPkR);
        meters.agcB = agc.gr[0]; meters.hfBoost = hf.boost; meters.stAct = st.gate;
        meters.bassGr = -lim.grLoDb; meters.ldGr = std::max (0.0f, -(ldGain + bsGain));
        meters.speech = (P.spMode == 2 || (P.spMode == 0 && spd.speech)) ? 1.0f : 0.0f;
        meters.agcGate = agc.gated ? 1.0f : 0.0f; meters.mbGate = (P.structure == 1 ? tb.gated : mb.gated) ? 1.0f : 0.0f; meters.structure = (float) P.structure;
        for (int k = 0; k < 5; ++k) meters.mb[k] = P.structure == 1 ? (k < 2 ? tb.grMeter[k] : 0.0f) : mb.grMeter[k];
    }

private:
    double fs = 48000; Params P;
    DcBlock dc; PhaseRotator rot; Biquad hpf[2], pcLp[2], pcLp2[2]; LR4 bass[2]; SubSynth sub; EqBank eq; StereoEnhancer st; WidthLimit wl; HfEnhancer hf; SpeechDetector spd;
    Agc agc; MultiBand mb; TwoBand tb; LoudMeter pre, post; Limiter lim;
    float inPkL = 0, inPkR = 0, outPkL = 0, outPkR = 0, inPk = 0, outPk = 0, pkDecay = 0.9999f, sc = 0.001f, mixC = 0.001f, mixSm = 1, inSm = 1, passSm = 1;
    std::vector<float> rawDly[2]; int rawPos = 0; float bypSm = 0, depthLM = 1; double tonePh = 0;
    float inTarget = 1, passTarget = 1, ceilLin = 0.89f;
    float ldGain = 0, bsGain = 0, ldDes = 0, bsDes = 0, ldAtk = 0, ldRel = 0, bsAtk = 0, bsRel = 0, mMom = -90, mShort = -90;
    int tick = 0;
};
} // namespace opx
