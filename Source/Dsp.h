// OptiPCx - DSP engine (inspirado em processadores broadcast multibanda)
// Projeto independente; nao contem codigo nem algoritmos proprietarios da Orban.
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
inline float coefMs (float ms, double fs)
{
    return ms <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (0.001 * (double) ms * fs));
}

//==============================================================================
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    inline float process (float x)
    {
        const double xd = x;
        const double y = b0 * xd + z1;
        z1 = b1 * xd - a1 * y + z2;
        z2 = b2 * xd - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }

    static double lim (double f, double fs) { return std::min (std::max (f, 10.0), 0.45 * fs); }

    void lowpass (double fs, double f, double q)
    {
        const double w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), s = std::sin (w), al = s / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass (double fs, double f, double q)
    {
        const double w = 2 * kPi * lim (f, fs) / fs, c = std::cos (w), s = std::sin (w), al = s / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peaking (double fs, double f, double q, double gDb)
    {
        const double A = std::pow (10.0, gDb / 40), w = 2 * kPi * lim (f, fs) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double fs, double f, double q, double gDb)
    {
        const double A = std::pow (10.0, gDb / 40), w = 2 * kPi * lim (f, fs) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2 * q), be = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + be), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - be),
             (A + 1) + (A - 1) * c + be, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - be);
    }
    void highShelf (double fs, double f, double q, double gDb)
    {
        const double A = std::pow (10.0, gDb / 40), w = 2 * kPi * lim (f, fs) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2 * q), be = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + be), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - be),
             (A + 1) - (A - 1) * c + be, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - be);
    }
    // Ponderacao K (ITU-R BS.1770), estagio 1: shelf de alta
    void kShelf (double fs)
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1 + K / Q + K * K;
        set ((Vh + Vb * K / Q + K * K), 2 * (K * K - Vh), (Vh - Vb * K / Q + K * K), a0, 2 * (K * K - 1), (1 - K / Q + K * K));
    }
    // estagio 2: passa-altas RLB
    void kHp (double fs)
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (kPi * f0 / fs);
        const double a0 = 1 + K / Q + K * K;
        set (a0, -2 * a0, a0, a0, 2 * (K * K - 1), (1 - K / Q + K * K)); // b = [1,-2,1] nao normalizado
        b0 = 1; b1 = -2; b2 = 1;
    }
};

// Crossover Linkwitz-Riley de 4a ordem (lo+hi = all-pass, soma plana em magnitude)
struct LR4
{
    Biquad lp1, lp2, hp1, hp2;
    void set (double fs, double f)
    {
        const double q = 0.70710678118;
        lp1.lowpass (fs, f, q); lp2.lowpass (fs, f, q);
        hp1.highpass (fs, f, q); hp2.highpass (fs, f, q);
    }
    inline void process (float x, float& lo, float& hi)
    {
        lo = lp2.process (lp1.process (x));
        hi = hp2.process (hp1.process (x));
    }
    inline float ap (float x) { float lo, hi; process (x, lo, hi); return lo + hi; }
};

//==============================================================================
struct EqBand { float f = 1000, g = 0, q = 0.7f; };

struct Params
{
    bool  dc = true;
    float inDb = 0, lessMore = 5;
    bool  procOn = true; float passDb = 0;

    bool  hpfOn = true; float hpfHz = 30;
    bool  bassMono = false; int bassMonoSel = 0;   // 0 = 80 Hz, 1 = 100 Hz
    float sub = 0;
    bool  eqOn = true; EqBand eq[4];

    int   stMode = 0; float stAmt = 0.5f;          // 0 off, 1 narrow, 2 wide, 3 auto
    bool  hfOn = false; float hfTarget = -16, hfMax = 6;

    bool  agcOn = true;
    float agcThr = -30, agcRange = 25, agcRatio = 8, agcMakeup = 10, agcXo = 200;
    float agcWin = 3, agcAtk = 200, agcRel = 2500, agcGate = -55, agcCpl = 10;

    bool  mbOn = true, mbParallel = false; float mbPmix = 1;
    float mbX[4] { 150, 600, 2200, 7500 };
    float mbThr[5] { -22, -24, -26, -28, -30 };
    float mbRat[5] { 3, 3, 3, 3, 3 };
    float mbAtk[5] { 20, 12, 8, 5, 3 };
    float mbRel[5] { 250, 180, 140, 110, 90 };
    float mbGain[5] { 0, 0, 0, 0, 0 };
    float mbKnee = 6, mbCpl = 20;

    bool  ldOn = true; float ldTarget = -23, ldRange = 15;
    bool  bsOn = true; float bsTol = 0;

    float ceilDb = -1, limRel = 80; bool limMx = true;
};

//==============================================================================
struct DcBlock
{
    double x1[2] {}, y1[2] {}, R = 0.9999;
    void prepare (double fs) { R = 1.0 - 2.0 * kPi * 0.1 / fs; } // -3 dB em 0,1 Hz
    inline void process (float& l, float& r)
    {
        float* io[2] { &l, &r };
        for (int c = 0; c < 2; ++c)
        {
            const double x = *io[c], y = x - x1[c] + R * y1[c];
            x1[c] = x; y1[c] = y; *io[c] = (float) y;
        }
    }
};

struct SubSynth   // sintetizador subharmonico: divide por 2 a fundamental do grave
{
    Biquad lp, o1, o2; float env = 0, aC = 0, rC = 0; bool wasPos = false, state = false;
    void prepare (double fs)
    {
        lp.lowpass (fs, 120, 0.7071); o1.lowpass (fs, 70, 0.7071); o2.lowpass (fs, 70, 0.7071);
        aC = coefMs (5, fs); rC = coefMs (60, fs);
    }
    inline float process (float mono)
    {
        const float b = lp.process (mono), a = std::fabs (b);
        env = a > env ? a + (env - a) * aC : a + (env - a) * rC;
        const float h = 0.002f;
        if (b > h && ! wasPos) { wasPos = true; state = ! state; }
        else if (b < -h) wasPos = false;
        return o2.process (o1.process ((state ? 1.0f : -1.0f) * env));
    }
};

struct EqBank
{
    Biquad f[2][4];
    void setup (double fs, const Params& p)
    {
        for (int c = 0; c < 2; ++c)
        {
            f[c][0].lowShelf  (fs, p.eq[0].f, p.eq[0].q, p.eq[0].g);
            f[c][1].peaking   (fs, p.eq[1].f, p.eq[1].q, p.eq[1].g);
            f[c][2].peaking   (fs, p.eq[2].f, p.eq[2].q, p.eq[2].g);
            f[c][3].highShelf (fs, p.eq[3].f, p.eq[3].q, p.eq[3].g);
        }
    }
    inline void process (float& l, float& r)
    {
        for (int b = 0; b < 4; ++b) { l = f[0][b].process (l); r = f[1][b].process (r); }
    }
};

struct AP1 { float a = 0, x1 = 0, y1 = 0;
    inline float process (float x) { const float y = -a * x + x1 + a * y1; x1 = x; y1 = y; return y; } };

struct StereoSynth   // sintese de estereo (estilo "wide/narrow") com gating anti-exagero em mono desbalanceado
{
    AP1 A[3], B[3]; float pM = 0, pS = 0, pR = 0, gate = 0, cP = 0; int silent = 0, silentLimit = 12000; bool rSil = false;
    void prepare (double fs)
    {
        const float ca[3] { 0.25f, 0.70f, 0.93f }, cb[3] { -0.15f, 0.50f, 0.86f };
        for (int i = 0; i < 3; ++i) { A[i].a = ca[i]; B[i].a = cb[i]; }
        cP = coefMs (50, fs); silentLimit = (int) (0.3 * fs);
    }
    inline void process (float& l, float& r, int mode, float amt)
    {
        pR = cP * pR + (1 - cP) * r * r;
        if (pR < 1.0e-9f) { if (++silent > silentLimit) rSil = true; } else if (pR > 1.0e-7f) { silent = 0; rSil = false; }

        bool wide = (mode == 2);
        if (mode == 3) { if (rSil) { r = l; wide = true; } else wide = false; }

        const float M = 0.5f * (l + r); float S = 0.5f * (l - r);
        float a = M, b = M;
        for (int i = 0; i < 3; ++i) { a = A[i].process (a); b = B[i].process (b); }
        if (mode == 0) return;

        pM = cP * pM + (1 - cP) * M * M; pS = cP * pS + (1 - cP) * S * S;
        const float ratioDb = pwrToDb (pS) - pwrToDb (pM);
        const float gT = clampf ((-10.0f - ratioDb) / 10.0f, 0.0f, 1.0f);  // so sintetiza se o material for (quase) mono
        gate += (gT - gate) * 0.001f;
        S += amt * (wide ? 0.9f : 0.4f) * gate * (a - b);
        l = M + S; r = M - S;
    }
};

struct HfEnhancer   // reequaliza dinamicamente a razao energia-HF / energia-banda-larga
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
        else if (pwrToDb ((float) pBb) > -60.0f)
            want = clampf (target - (pwrToDb ((float) pHf) - pwrToDb ((float) pBb)), 0.0f, maxDb);
        boost += (want - boost) * sl;
        if (++cnt >= 16)
        {
            cnt = 0;
            if (std::fabs (boost - lastBoost) > 0.02f)
            { sh[0].highShelf (fs, 4000, 0.7, boost); sh[1].highShelf (fs, 4000, 0.7, boost); lastBoost = boost; }
        }
        l = sh[0].process (l); r = sh[1].process (r);
    }
};

//==============================================================================
struct Agc   // CAG de 2 bandas com acoplamento e janela de modulacao
{
    LR4 xo[2]; float pw[2] { 1e-6f, 1e-6f }, gr[2] { 10, 10 }, pwC = 0, atkC = 0, relC = 0, depth = 1; float meter = 10;
    void update (const Params& p, double fs, float d)
    {
        xo[0].set (fs, p.agcXo); xo[1].set (fs, p.agcXo);
        pwC = coefMs (80, fs); atkC = coefMs (p.agcAtk, fs); relC = coefMs (p.agcRel, fs); depth = d;
    }
    inline void process (float& l, float& r, const Params& p)
    {
        float lo[2], hi[2];
        xo[0].process (l, lo[0], hi[0]); xo[1].process (r, lo[1], hi[1]);
        for (int b = 0; b < 2; ++b)
        {
            const float x0 = b == 0 ? lo[0] : hi[0], x1 = b == 0 ? lo[1] : hi[1];
            pw[b] = pwC * pw[b] + (1 - pwC) * 0.5f * (x0 * x0 + x1 * x1);
            const float lvl = pwrToDb (pw[b]);
            const float ratio = 1.0f + (p.agcRatio - 1.0f) * depth;
            float want = clampf ((lvl - p.agcThr) * (1.0f - 1.0f / ratio), 0.0f, p.agcRange);
            if (lvl < p.agcGate) want = gr[b];                         // gate: congela o ganho
            const float d = want - gr[b], half = 0.5f * p.agcWin;      // janela de modulacao
            const float tgt = d > half ? want - half : (d < -half ? want + half : gr[b]);
            const float c = tgt > gr[b] ? atkC : relC;
            gr[b] = tgt + (gr[b] - tgt) * c;
        }
        float e0 = gr[0], e1 = gr[1];
        const float diff = gr[0] - gr[1], ex = std::fabs (diff) - p.agcCpl;   // acoplamento de bandas
        if (ex > 0) { const float s = diff > 0 ? 1.f : -1.f; e0 -= s * ex * 0.5f; e1 += s * ex * 0.5f; }
        meter = 0.5f * (e0 + e1);
        const float g0 = dbToLin (-e0 + p.agcMakeup), g1 = dbToLin (-e1 + p.agcMakeup);
        l = lo[0] * g0 + hi[0] * g1;
        r = lo[1] * g0 + hi[1] * g1;
    }
};

struct MultiBand   // compressor de 5 bandas (crossovers LR4 + compensacao all-pass)
{
    LR4 split[2][4], comp[2][6];
    float env[5] {}, atk[5] {}, rel[5] {}, depth = 1; float grMeter[5] {};
    void update (const Params& p, double fs, float d)
    {
        depth = d;
        const int cf[6] { 1, 2, 3, 2, 3, 3 };
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 4; ++k) split[c][k].set (fs, p.mbX[k]);
            for (int k = 0; k < 6; ++k) comp[c][k].set (fs, p.mbX[cf[k]]);
        }
        for (int k = 0; k < 5; ++k) { atk[k] = coefMs (p.mbAtk[k], fs); rel[k] = coefMs (p.mbRel[k], fs); }
    }
    inline void process (float& l, float& r, const Params& p)
    {
        const float dryL = l, dryR = r;
        float b[2][5], in[2] { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float rest = in[c], lo, hi;
            for (int k = 0; k < 4; ++k) { split[c][k].process (rest, lo, hi); b[c][k] = lo; rest = hi; }
            b[c][4] = rest;
        }
        float gr[5];
        const float knee = std::max (p.mbKnee, 0.01f);
        for (int k = 0; k < 5; ++k)
        {
            const float lv = std::max (std::fabs (b[0][k]), std::fabs (b[1][k]));
            env[k] = lv > env[k] ? lv + (env[k] - lv) * atk[k] : lv + (env[k] - lv) * rel[k];
            const float over = linToDb (env[k]) - p.mbThr[k];
            const float slope = 1.0f / (1.0f + (p.mbRat[k] - 1.0f) * depth) - 1.0f;
            float g;
            if (2 * over < -knee) g = 0;
            else if (2 * std::fabs (over) <= knee) { const float t = over + knee * 0.5f; g = slope * t * t / (2 * knee); }
            else g = slope * over;
            gr[k] = g;
        }
        if (p.mbCpl < 20.0f)    // acoplamento: nenhuma banda fica mais de "cpl" dB menos comprimida que a vizinha
        {
            for (int k = 1; k < 5; ++k) gr[k] = std::min (gr[k], gr[k - 1] + p.mbCpl);
            for (int k = 3; k >= 0; --k) gr[k] = std::min (gr[k], gr[k + 1] + p.mbCpl);
        }
        float g[5];
        for (int k = 0; k < 5; ++k) { g[k] = dbToLin (gr[k] + p.mbGain[k]); grMeter[k] += (-gr[k] - grMeter[k]) * 0.0005f; }
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            float y0 = b[c][0] * g[0], y1 = b[c][1] * g[1], y2 = b[c][2] * g[2];
            y0 = comp[c][2].ap (comp[c][1].ap (comp[c][0].ap (y0)));
            y1 = comp[c][4].ap (comp[c][3].ap (y1));
            y2 = comp[c][5].ap (y2);
            out[c] = y0 + y1 + y2 + b[c][3] * g[3] + b[c][4] * g[4];
        }
        if (p.mbParallel) { l = out[0] + p.mbPmix * dryL; r = out[1] + p.mbPmix * dryR; }
        else { l = out[0]; r = out[1]; }
    }
};

struct LoudMeter   // BS.1770 (K-weighting): momentaneo 400 ms e curto prazo 3 s
{
    Biquad sh[2], hp[2]; std::vector<float> ring; int n3 = 1, n4 = 1, pos = 0; double sumS = 0, sumM = 0;
    void prepare (double fs)
    {
        for (int c = 0; c < 2; ++c) { sh[c].kShelf (fs); hp[c].kHp (fs); sh[c].reset(); hp[c].reset(); }
        n3 = (int) (3.0 * fs); n4 = (int) (0.4 * fs); ring.assign ((size_t) n3, 0.0f); pos = 0; sumS = sumM = 0;
    }
    inline void push (float l, float r)
    {
        const float a = hp[0].process (sh[0].process (l)), b = hp[1].process (sh[1].process (r));
        const float v = a * a + b * b;
        int q = pos - n4; if (q < 0) q += n3;
        sumS += v - ring[(size_t) pos]; sumM += v - ring[(size_t) q];
        ring[(size_t) pos] = v; if (++pos >= n3) pos = 0;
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

struct Limiter   // limitador look-ahead (2 ms); modo "MX-style": release do grave mais lento que o do agudo
{
    int N = 96, D = 95, dp = 0, rp = 0, mp = 0; std::vector<float> dly[2], rh, mh; double msum = 0;
    float env = 1, envLo = 1, grLoDb = 0; LR4 xo[2];
    void prepare (double fs)
    {
        N = std::max (2, (int) std::lround (fs * 0.002)); D = N - 1;
        dly[0].assign ((size_t) D, 0.f); dly[1].assign ((size_t) D, 0.f);
        rh.assign ((size_t) N, 1.f); mh.assign ((size_t) N, 1.f); msum = N; dp = rp = mp = 0; env = envLo = 1;
        xo[0].set (fs, 250); xo[1].set (fs, 250);
    }
    inline void process (float& l, float& r, float ceil, float relMs, bool mx, double fs, float& grDb)
    {
        const float pk = std::max (std::fabs (l), std::fabs (r));
        rh[(size_t) rp] = pk > ceil ? ceil / pk : 1.0f; if (++rp >= N) rp = 0;
        float m = 1.0f; for (float v : rh) m = std::min (m, v);
        msum += m - mh[(size_t) mp]; mh[(size_t) mp] = m; if (++mp >= N) mp = 0;
        const float g = (float) (msum / N);

        const float depth = -linToDb (env);
        const float c = coefMs (relMs * (1.0f + depth / 6.0f), fs);       // release dependente do programa
        env = g < env ? g : g + (env - g) * c;
        const float cLo = coefMs (relMs * 3.0f * (1.0f + depth / 6.0f), fs);
        envLo = g < envLo ? g : g + (envLo - g) * cLo;

        const float xl = dly[0][(size_t) dp], xr = dly[1][(size_t) dp];
        dly[0][(size_t) dp] = l; dly[1][(size_t) dp] = r; if (++dp >= D) dp = 0;

        float lo[2], hi[2];
        xo[0].process (xl, lo[0], hi[0]); xo[1].process (xr, lo[1], hi[1]);
        if (mx) { const float gl = std::min (env, envLo); l = env * hi[0] + gl * lo[0]; r = env * hi[1] + gl * lo[1]; }
        else    { l = env * xl; r = env * xr; }
        l = softClip (l, ceil); r = softClip (r, ceil);
        grDb = linToDb (env);
        grLoDb = mx ? linToDb (std::min (env, envLo)) : grDb;
    }
};

//==============================================================================
struct Meters
{
    std::atomic<float> inPk { -90 }, outPk { -90 }, agcGr { 0 }, limGr { 0 }, mom { -90 }, shortT { -90 }, ldGain { 0 };
    std::atomic<float> inL { -90 }, inR { -90 }, outL { -90 }, outR { -90 };
    std::atomic<float> agcB { 0 }, hfBoost { 0 }, stAct { 0 }, bassGr { 0 }, ldGr { 0 };
    std::atomic<float> mb[5] {};
};

class Engine
{
public:
    Meters meters;

    void prepare (double sr)
    {
        fs = sr; dc.prepare (fs); sub.prepare (fs); st.prepare (fs); hf.prepare (fs); lim.prepare (fs);
        pre.prepare (fs); post.prepare (fs);
        for (auto& b : hpf) b.reset();
        sc = 1.0f - coefMs (20, fs); mixC = 1.0f - coefMs (50, fs);
        pkDecay = coefMs (300, fs);
        ldGain = bsGain = ldDes = bsDes = 0; mixSm = P.procOn ? 1.0f : 0.0f; inSm = 1.0f; passSm = 1.0f;
        tick = 0; mMom = mShort = -90;
    }
    int latency() const { return lim.D; }

    void setParams (const Params& p)
    {
        P = p; const float depth = clampf (P.lessMore / 5.0f, 0.0f, 2.0f);
        for (int c = 0; c < 2; ++c)
        {
            hpf[c].highpass (fs, P.hpfHz, 0.7071);
            bass[c].set (fs, P.bassMonoSel == 0 ? 80.0 : 100.0);
        }
        eq.setup (fs, P);
        agc.update (P, fs, depth);
        mb.update (P, fs, depth);
        inTarget = dbToLin (P.inDb); passTarget = dbToLin (P.passDb); ceilLin = dbToLin (P.ceilDb);
        ldAtk = coefMs (40, fs); ldRel = coefMs (1500, fs); bsAtk = coefMs (8, fs); bsRel = coefMs (400, fs);
    }

    void process (float* pl, float* pr, int n)
    {
        float limGr = 0;
        for (int i = 0; i < n; ++i)
        {
            float L = pl[i], R = pr[i];
            inPk = std::max (inPk * pkDecay, std::max (std::fabs (L), std::fabs (R)));
            inPkL = std::max (inPkL * pkDecay, std::fabs (L)); inPkR = std::max (inPkR * pkDecay, std::fabs (R));

            passSm += (passTarget - passSm) * sc;
            const float passL = L * passSm, passR = R * passSm;

            // ---- cadeia de processamento ----
            if (P.dc) dc.process (L, R);
            inSm += (inTarget - inSm) * sc; L *= inSm; R *= inSm;
            if (P.hpfOn) { L = hpf[0].process (L); R = hpf[1].process (R); }
            if (P.bassMono)
            {
                float loL, hiL, loR, hiR;
                bass[0].process (L, loL, hiL); bass[1].process (R, loR, hiR);
                const float m = 0.5f * (loL + loR); L = m + hiL; R = m + hiR;
            }
            if (P.sub > 0.0f) { const float s = sub.process (0.5f * (L + R)) * P.sub; L += s; R += s; }
            if (P.eqOn) eq.process (L, R);
            st.process (L, R, P.stMode, P.stAmt);
            hf.process (L, R, P.hfOn, P.hfTarget, P.hfMax);
            if (P.agcOn) agc.process (L, R, P);
            if (P.mbOn)  mb.process (L, R, P);

            // ---- controle de loudness (feed-forward, K-weighted) ----
            pre.push (L, R);
            if (++tick >= 64)
            {
                tick = 0;
                const float Lm = pre.momentary(), Ls = pre.shortTerm(), Lc = 0.4f * Lm + 0.6f * Ls;
                const bool active = Lm > -60.0f;
                if (! P.ldOn) ldDes = 0;
                else if (active) ldDes = clampf (P.ldTarget - Lc, -20.0f, P.ldRange);
                bsDes = (P.bsOn && active) ? std::min (0.0f, (P.ldTarget + P.bsTol) - (Lm + ldGain)) : 0.0f;
                mMom = post.momentary(); mShort = post.shortTerm();
            }
            ldGain = ldDes + (ldGain - ldDes) * (ldDes < ldGain ? ldAtk : ldRel);
            bsGain = bsDes + (bsGain - bsDes) * (bsDes < bsGain ? bsAtk : bsRel);
            const float g = dbToLin (ldGain + bsGain); L *= g; R *= g;

            // ---- passagem suave: processado <-> pass-through (ambos seguem para o limitador de seguranca) ----
            mixSm += ((P.procOn ? 1.0f : 0.0f) - mixSm) * mixC;
            L = passL * (1.0f - mixSm) + L * mixSm;
            R = passR * (1.0f - mixSm) + R * mixSm;

            // ---- limitador de picos ----
            lim.process (L, R, ceilLin, P.limRel, P.limMx, fs, limGr);
            post.push (L, R);
            outPk = std::max (outPk * pkDecay, std::max (std::fabs (L), std::fabs (R)));
            outPkL = std::max (outPkL * pkDecay, std::fabs (L)); outPkR = std::max (outPkR * pkDecay, std::fabs (R));
            pl[i] = L; pr[i] = R;
        }
        meters.inPk = linToDb (inPk); meters.outPk = linToDb (outPk);
        meters.agcGr = agc.meter; meters.limGr = limGr; meters.mom = mMom; meters.shortT = mShort;
        meters.ldGain = ldGain + bsGain;
        meters.inL = linToDb (inPkL); meters.inR = linToDb (inPkR); meters.outL = linToDb (outPkL); meters.outR = linToDb (outPkR);
        meters.agcB = agc.gr[0]; meters.hfBoost = hf.boost; meters.stAct = st.gate;
        meters.bassGr = -lim.grLoDb; meters.ldGr = std::max (0.0f, -(ldGain + bsGain));
        for (int k = 0; k < 5; ++k) meters.mb[k] = mb.grMeter[k];
    }

private:
    double fs = 48000; Params P;
    DcBlock dc; Biquad hpf[2]; LR4 bass[2]; SubSynth sub; EqBank eq; StereoSynth st; HfEnhancer hf;
    Agc agc; MultiBand mb; LoudMeter pre, post; Limiter lim;
    float inPkL = 0, inPkR = 0, outPkL = 0, outPkR = 0;
    float inPk = 0, outPk = 0, pkDecay = 0.9999f, sc = 0.001f, mixC = 0.001f, mixSm = 1, inSm = 1, passSm = 1;
    float inTarget = 1, passTarget = 1, ceilLin = 0.89f;
    float ldGain = 0, bsGain = 0, ldDes = 0, bsDes = 0, ldAtk = 0, ldRel = 0, bsAtk = 0, bsRel = 0, mMom = -90, mShort = -90;
    int tick = 0;
};
} // namespace opx
