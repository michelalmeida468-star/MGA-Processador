// Cadeia de processamento completa: motor (AGC + EQ + 5 bandas/2 bandas + loudness BS.1770) -> via HD (limitador true-peak, atraso)
// e via FM (pre-enfase -> limitador -> atraso -> MPX com BS.412 e RDS). Duas instancias independentes formam FM/HD1 e HD2.
#pragma once
#include <atomic>
#include <vector>
#include "DelayLine.h"
#include "Mpx.h"
#include "ParamTable.h"

namespace opx
{
struct ChainExtras
{
    bool fmEnabled = false; int preEmph = 1;            // 0 desligada, 1 = 50 us, 2 = 75 us
    float fmCeilDb = -0.3f; float fmRelMs = 60.0f; bool fmMx = true;
    bool mpxOn = false, lpf15 = true, bs412On = true, rdsOn = false; float bs412Thr = 0.0f, pilotPct = 9.0f, rdsPct = 2.67f;   // % de 75 kHz
    float divFmMs = 0.0f, divHdMs = 0.0f;               // atraso de diversidade (0 a 12000 ms)
};

class Chain
{
public:
    Chain() : mpxGen (rds) {}
    Engine engine; RdsEncoder rds;
    std::vector<float> hdL, hdR, fmL, fmR, mpx;                        // saidas do ultimo bloco
    std::atomic<float> mpxPeak { 0 }, bs412Dbr { -60 }, bs412Dbr60 { -60 }, bs412Gr { 0 }, fmGr { 0 };

    void prepare (double sr, int maxBlock, const Params& initial, const ChainExtras& x)
    {
        fs = sr; hdL.assign ((size_t) maxBlock, 0.0f); hdR = fmL = fmR = mpx = hdL;
        engine.setParams (initial); engine.prepare (fs); engine.setParams (initial);
        curLat = initial.latClass; limFM.prepare (fs, Engine::lookaheadMs (curLat));
        dlyHd.prepare (fs, 12.0); dlyFm.prepare (fs, 12.0); mpxGen.prepare (fs);
        setParams (initial, x);
    }
    int latencyHdSamples() const { return engine.latency(); }
    int latencyFmSamples() const { return engine.latency() + limFM.D; }
    bool mpxAvailable() const { return mpxGen.usable(); }

    void setParams (const Params& p, const ChainExtras& x)
    {
        if (p.latClass != curLat) { curLat = p.latClass; limFM.prepare (fs, Engine::lookaheadMs (curLat)); }
        engine.setParams (p); ex = x; relMs = x.fmRelMs;
        preEm.set (fs, x.preEmph == 1 ? 50.0 : (x.preEmph == 2 ? 75.0 : 0.0));
        dlyHd.setDelaySamples ((int) (x.divHdMs * 0.001 * fs)); dlyFm.setDelaySamples ((int) (x.divFmMs * 0.001 * fs));
        mp.lpf15 = x.lpf15; mp.bs412On = x.bs412On; mp.bs412Thr = x.bs412Thr; mp.rdsOn = x.rdsOn;
        mp.pilotAmp = x.pilotPct / 100.0f; mp.rdsAmp = x.rdsPct / 100.0f; ceilLin = dbToLin (x.fmCeilDb);
    }

    void process (const float* inL, const float* inR, int n)
    {
        if ((int) hdL.size() < n) { hdL.resize ((size_t) n); hdR.resize ((size_t) n); fmL.resize ((size_t) n); fmR.resize ((size_t) n); mpx.resize ((size_t) n); }
        std::copy (inL, inL + n, hdL.begin()); std::copy (inR, inR + n, hdR.begin());
        engine.process (hdL.data(), hdR.data(), n, ex.fmEnabled ? fmL.data() : nullptr, ex.fmEnabled ? fmR.data() : nullptr);
        for (int i = 0; i < n; ++i) dlyHd.process (hdL[(size_t) i], hdR[(size_t) i]);
        float pk = 0, gr = 0;
        if (ex.fmEnabled)
        {
            const bool doMpx = ex.mpxOn && mpxGen.usable();
            for (int i = 0; i < n; ++i)
            {
                float l = fmL[(size_t) i], r = fmR[(size_t) i];
                preEm.process (l, r);
                limFM.process (l, r, ceilLin, relMs, ex.fmMx, false, fs, gr);
                dlyFm.process (l, r);
                fmL[(size_t) i] = l; fmR[(size_t) i] = r;
                if (doMpx) { const float v = mpxGen.process (l, r, mp); mpx[(size_t) i] = v; pk = std::max (pk, std::fabs (v)); }
                else mpx[(size_t) i] = 0.0f;
            }
            fmGr = gr;
            if (doMpx) { mpxPeak = pk; bs412Dbr = mpxGen.bs.dbr; bs412Dbr60 = mpxGen.bs.dbr60; bs412Gr = mpxGen.bs.grDb; }
        }
    }
private:
    double fs = 48000; int curLat = 0; ChainExtras ex; PreEmphasis preEm; Limiter limFM; DelayLine dlyHd, dlyFm; MpxGen mpxGen; MpxGen::Params2 mp; float ceilLin = 0.97f, relMs = 60.0f;
};
}
