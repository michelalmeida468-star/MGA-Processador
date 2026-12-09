// Via FM: pre-enfase, gerador MPX estereo (piloto 19 kHz, L-R em 38 kHz DSB-SC, RDS 57 kHz) e controlador de potencia ITU-R BS.412.
#pragma once
#include <cmath>
#include "Dsp.h"
#include "Rds.h"

namespace opx
{
struct PreEmphasis   // H(s) = (1 + s*tau) / (1 + s*tau/10), por transformada bilinear; tau = 0 desliga
{
    double b0 = 1, b1 = 0, a1 = 0; float x1[2] {}, y1[2] {}; bool on = false;
    void set (double fs, double tauUs)
    {
        on = tauUs > 0.5; if (! on) return;
        const double K = 2.0 * fs, t1 = tauUs * 1e-6, t2 = std::max (t1 / 10.0, 1.0 / (6.283185307 * 0.35 * fs));
        b0 = (1 + K * t1) / (1 + K * t2); b1 = (1 - K * t1) / (1 + K * t2); a1 = (1 - K * t2) / (1 + K * t2);
    }
    inline void process (float& l, float& r)
    {
        if (! on) return;
        float* io[2] { &l, &r };
        for (int c = 0; c < 2; ++c) { const float x = *io[c]; const float y = (float) (b0 * x + b1 * x1[c] - a1 * y1[c]); x1[c] = x; y1[c] = y; *io[c] = y; }
    }
};

struct Bs412   // potencia MPX: referencia 0 dBr = senoide que causa +-19 kHz de desvio (25,33% de 75 kHz); integracao de ~10 s
{
    static constexpr double kRef = 0.25333333 * 0.25333333 / 2.0;
    double fs = 192000; float thrDb = 0.0f; bool on = true;
    double pRaw = 0, pConst = 0, acc = 0; int cnt = 0, blk = 1920; float gain = 1.0f, target = 1.0f, grDb = 0, dbr = -60;
    std::vector<double> ring60 = std::vector<double> (60, 0.0); int ringPos = 0, secCnt = 0; double secAcc = 0; float dbr60 = -60;
    void prepare (double sr) { fs = sr; blk = std::max (1, (int) (0.01 * fs)); pRaw = acc = 0; cnt = 0; gain = target = 1.0f; secAcc = 0; secCnt = 0; std::fill (ring60.begin(), ring60.end(), 0.0); }
    // m, s (antes do ganho), audioScale: ganho do audio no MPX; pilot/rds: amplitudes constantes
    inline float process (float m, float s, float audioScale, float pilot, float rds)
    {
        const double raw = (double) audioScale * audioScale * ((double) m * m + 0.5 * (double) s * s);
        acc += raw; secAcc += raw * gain * gain;
        if (++secCnt >= (int) fs) { ring60[(size_t) ringPos] = secAcc / secCnt; ringPos = (ringPos + 1) % 60; secAcc = 0; secCnt = 0;
            double sum = 0; for (double v : ring60) sum += v; const double pc = 0.5 * pilot * pilot + 0.25 * rds * rds; dbr60 = (float) (10.0 * std::log10 (std::max (1e-12, sum / 60.0 + pc) / kRef)); }
        if (++cnt >= blk)
        {
            const double pa = acc / cnt; acc = 0; cnt = 0;
            pRaw += (pa - pRaw) * (1.0 - std::exp (-(double) blk / (fs * 10.0)));        // integracao ~10 s
            pConst = 0.5 * (double) pilot * pilot + 0.25 * (double) rds * rds;
            const double pThr = kRef * std::pow (10.0, (double) thrDb / 10.0);
            double g = 1.0;
            if (on && pRaw > 1e-12 && pRaw + pConst > pThr) g = std::sqrt (std::max (0.0, (pThr - pConst) / pRaw));
            target = (float) std::min (1.0, g);
            dbr = (float) (10.0 * std::log10 (std::max (1e-12, pRaw * target * target + pConst) / kRef));
        }
        // ganho segue o alvo: ataque ~100 ms, release lento (~3 s)
        const float a = target < gain ? 1.0f - (float) std::exp (-1.0 / (0.1 * fs)) : 1.0f - (float) std::exp (-1.0 / (3.0 * fs));
        gain += (target - gain) * a; grDb = -20.0f * std::log10 (std::max (gain, 1e-4f));
        return on ? gain : 1.0f;
    }
};

class MpxGen
{
public:
    struct Params2 { bool lpf15 = true, bs412On = true, rdsOn = false; float bs412Thr = 0.0f, pilotAmp = 0.09f, rdsAmp = 0.0267f; };
    explicit MpxGen (RdsEncoder& r) : rdsMod (r) {}
    void prepare (double sr)
    {
        fs = sr; cycles = 0; const double qs[4] { 0.5098, 0.6013, 0.9000, 2.5629 };   // Butterworth de 8a ordem em 15 kHz
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) { lpf[c][i].lowpass (fs, 15000.0, qs[i]); lpf[c][i].reset(); }
        bs.prepare (fs);
    }
    bool usable() const { return fs >= 120000.0; }
    // l, r: audio (pre-enfatizado e limitado). Devolve a amostra MPX (1.0 = +-75 kHz)
    inline float process (float l, float r, const Params2& p)
    {
        if (p.lpf15) for (int i = 0; i < 4; ++i) { l = lpf[0][i].process (l); r = lpf[1][i].process (r); }
        const float m = 0.5f * (l + r), s = 0.5f * (l - r);
        const float rdsAmp = p.rdsOn ? p.rdsAmp : 0.0f;
        const float audioScale = std::max (0.0f, 1.0f - p.pilotAmp - rdsAmp - 0.002f);
        bs.on = p.bs412On; bs.thrDb = p.bs412Thr;
        const float g = bs.process (m, s, audioScale, p.pilotAmp, rdsAmp);
        const double ph = 6.283185307179586 * (cycles - std::floor (cycles));
        const float s1 = (float) std::sin (ph), c1 = (float) std::cos (ph), s2 = 2.0f * s1 * c1, c3 = 4.0f * c1 * c1 * c1 - 3.0f * c1;
        float mpx = audioScale * g * (m + s * s2) + p.pilotAmp * s1;
        if (rdsAmp > 0.0f) mpx += rdsAmp * rdsMod.baseband (cycles / 8.0) * c3;
        cycles += 19000.0 / fs;
        return mpx;
    }
    Bs412 bs;
    double pilotCycles() const { return cycles; }
private:
    double fs = 192000, cycles = 0; Biquad lpf[2][4]; RdsModulator rdsMod;
};
}
