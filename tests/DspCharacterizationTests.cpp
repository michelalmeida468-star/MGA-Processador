#include "Dsp.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace
{
using namespace opx;
constexpr double fs = 48000.0;

void require (bool ok, const std::string& name, double value = 0.0)
{
    if (! ok)
    {
        std::cerr << "FAIL," << name << "," << value << "\n";
        std::exit (1);
    }
}

struct ToneResult { double gainDb = 0.0, phase = 0.0, thd = 0.0; };

template <typename Processor>
ToneResult measureTone (double hz, Processor processor)
{
    constexpr int warm = 48000, count = 48000;
    double inSin = 0, inCos = 0, outSin = 0, outCos = 0;
    std::vector<float> samples;
    samples.reserve (count);
    for (int i = 0; i < warm + count; ++i)
    {
        const double phase = 2.0 * kPi * hz * i / fs;
        const float input = 0.2f * (float) std::sin (phase);
        const float output = processor (input);
        if (i >= warm)
        {
            const double ref = 2.0 * kPi * hz * i / fs;
            inSin += input * std::sin (ref); inCos += input * std::cos (ref);
            outSin += output * std::sin (ref); outCos += output * std::cos (ref);
            samples.push_back (output);
        }
    }
    const double inAmp = 2.0 * std::hypot (inSin, inCos) / count;
    const double outAmp = 2.0 * std::hypot (outSin, outCos) / count;
    const double phaseIn = std::atan2 (inCos, inSin);
    const double phaseOut = std::atan2 (outCos, outSin);
    double fundamentalPower = outAmp * outAmp * 0.5;
    double harmonicPower = 0.0;
    for (int h = 2; h <= 10; ++h)
    {
        double si = 0, co = 0;
        for (int i = 0; i < count; ++i)
        {
            const double a = 2.0 * kPi * hz * (warm + i) / fs * h;
            si += samples[(size_t) i] * std::sin (a);
            co += samples[(size_t) i] * std::cos (a);
        }
        const double amp = 2.0 * std::hypot (si, co) / count;
        harmonicPower += amp * amp * 0.5;
    }
    return { 20.0 * std::log10 (std::max (outAmp / std::max (inAmp, 1.0e-12), 1.0e-12)),
             std::remainder (phaseOut - phaseIn, 2.0 * kPi),
             std::sqrt (harmonicPower / std::max (fundamentalPower, 1.0e-20)) };
}

double rms (const std::vector<float>& x, int start, int count)
{
    double sum = 0.0;
    for (int i = start; i < start + count; ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (sum / count);
}

void frequencyPhaseTests()
{
    std::cout << "section,frequency_hz,gain_db,phase_rad,thd_percent\n";
    const double freqs[] { 20, 31.5, 50, 100, 150, 250, 600, 1000, 2200, 4000, 7500, 10000, 15000, 18000 };
    for (double hz : freqs)
    {
        LR4 crossover; crossover.set (fs, 250.0);
        auto lr = measureTone (hz, [&] (float x) { float lo, hi; crossover.process (x, lo, hi); return lo + hi; });
        require (std::isfinite (lr.gainDb) && std::isfinite (lr.phase), "lr4_phase_finite", hz);
        require (std::fabs (lr.gainDb) < 0.12, "lr4_allpass_magnitude", lr.gainDb);
        std::cout << "lr4_sum," << hz << "," << lr.gainDb << "," << lr.phase << ",0\n";

        EqBank eq; Params ep; ep.eq[0] = { 100.0f, 0.0f, 0.7f }; 
        for (int b = 1; b < 4; ++b) ep.eq[b] = { 1000.0f * b, 0.0f, 0.7f };
        eq.setup (fs, ep);
        auto er = measureTone (hz, [&] (float x) { float l=x, r=x; eq.process(l,r); return l; });
        require (std::fabs (er.gainDb) < 0.03, "eq_flat_response", er.gainDb);
        std::cout << "eq_flat," << hz << "," << er.gainDb << "," << er.phase << ",0\n";

        PhaseRotator rot; rot.prepare (fs);
        auto pr = measureTone (hz, [&] (float x) { float l=x, r=x; rot.process(l,r); return l; });
        require (std::fabs (pr.gainDb) < 0.03, "phase_rotator_allpass_magnitude", pr.gainDb);
        std::cout << "phase_rotator," << hz << "," << pr.gainDb << "," << pr.phase << ",0\n";
    }
}

void nonlinearDistortionTests()
{
    Params p;
    p.mbGate = -90.0f; p.mbExp = -100.0f; p.mbDrive = 0.0f;
    for (int k = 0; k < 5; ++k)
    {
        p.mbThr[k] = -36.0f; p.mbRat[k] = 6.0f; p.mbKnee = 3.0f;
        p.mbAtk[k] = 5.0f; p.mbRel[k] = 120.0f; p.mbGain[k] = 0.0f;
    }
    MultiBand five; five.update (p, fs, 1.0f);
    auto fiveTone = measureTone (997.0, [&] (float x) { float l=x, r=x; five.process(l,r,p,false,dbToLin(-1)); return l; });
    require (std::isfinite (fiveTone.thd) && fiveTone.thd < 0.35, "five_band_thd_bound", fiveTone.thd);
    std::cout << "five_band_compressor_thd," << fiveTone.thd * 100.0 << ",percent\n";

    Params t = p; t.tbGate = -90.0f; t.tbDrive = 0.0f; t.tbThrB = -36.0f; t.tbThrM = -36.0f;
    t.tbRat = 6.0f; t.tbKnee = 3.0f; t.tbAtkB = 5.0f; t.tbAtkM = 5.0f; t.tbRel = 120.0f;
    TwoBand two; two.update (t, fs, 1.0f);
    auto twoTone = measureTone (997.0, [&] (float x) { float l=x, r=x; two.process(l,r,t,1.0f); return l; });
    require (std::isfinite (twoTone.thd) && twoTone.thd < 0.35, "two_band_thd_bound", twoTone.thd);
    std::cout << "two_band_compressor_thd," << twoTone.thd * 100.0 << ",percent\n";

    Biquad linear; linear.peaking (fs, 997.0, 1.0, 0.0);
    auto clean = measureTone (997.0, [&] (float x) { return linear.process(x); });
    require (clean.thd < 0.0001, "biquad_linear_thd", clean.thd);
    std::cout << "linear_biquad_thd," << clean.thd * 100.0 << ",percent\n";
}

void dynamicsTests()
{
    Params p;
    p.mbGate = -90.0f; p.mbExp = -100.0f; p.mbKnee = 2.0f;
    for (int k = 0; k < 5; ++k)
    { p.mbThr[k] = -32.0f; p.mbRat[k] = 8.0f; p.mbAtk[k] = 8.0f; p.mbRel[k] = 250.0f; }
    MultiBand five; five.update (p, fs, 1.0f);
    std::vector<float> fiveOut (fs * 4);
    for (int i = 0; i < (int) fiveOut.size(); ++i)
    {
        const float amp = i < fs ? 0.03f : (i < 2 * fs ? 0.75f : 0.03f);
        float l = amp * std::sin (2.0f * (float) kPi * 1000.0f * i / (float) fs), r = l;
        five.process (l, r, p, false, dbToLin(-1)); fiveOut[(size_t) i] = l;
    }
    const double fiveQuiet = rms (fiveOut, (int) (0.7 * fs), (int) (0.2 * fs));
    const double fiveLoud = rms (fiveOut, (int) (1.7 * fs), (int) (0.2 * fs));
    const double fiveRecovered = rms (fiveOut, (int) (3.7 * fs), (int) (0.2 * fs));
    require (fiveLoud < fiveQuiet * 12.0, "five_band_step_no_explosive_gain", fiveLoud / fiveQuiet);
    require (fiveRecovered > 0.0 && std::isfinite (fiveRecovered), "five_band_release_finite", fiveRecovered);
    std::cout << "five_band_step_quiet_rms," << fiveQuiet << ",linear\n";
    std::cout << "five_band_step_loud_rms," << fiveLoud << ",linear\n";
    std::cout << "five_band_release_rms," << fiveRecovered << ",linear\n";

    Params t = p; t.tbGate = -90.0f; t.tbThrB = -32.0f; t.tbThrM = -32.0f; t.tbRat = 8.0f;
    t.tbAtkB = 8.0f; t.tbAtkM = 8.0f; t.tbRel = 250.0f;
    TwoBand two; two.update (t, fs, 1.0f);
    std::vector<float> twoOut (fs * 4);
    for (int i = 0; i < (int) twoOut.size(); ++i)
    {
        const float amp = i < fs ? 0.03f : (i < 2 * fs ? 0.75f : 0.03f);
        float l = amp * std::sin (2.0f * (float) kPi * 1000.0f * i / (float) fs), r = l;
        two.process (l, r, t, 1.0f); twoOut[(size_t) i] = l;
    }
    const double twoQuiet = rms (twoOut, (int) (0.7 * fs), (int) (0.2 * fs));
    const double twoLoud = rms (twoOut, (int) (1.7 * fs), (int) (0.2 * fs));
    const double twoRecovered = rms (twoOut, (int) (3.7 * fs), (int) (0.2 * fs));
    require (twoLoud < twoQuiet * 12.0, "two_band_step_no_explosive_gain", twoLoud / twoQuiet);
    require (twoRecovered > 0.0 && std::isfinite (twoRecovered), "two_band_release_finite", twoRecovered);
    std::cout << "two_band_step_quiet_rms," << twoQuiet << ",linear\n";
    std::cout << "two_band_step_loud_rms," << twoLoud << ",linear\n";
    std::cout << "two_band_release_rms," << twoRecovered << ",linear\n";
}

void structureSweepTests()
{
    const double rates[] { 44100.0, 48000.0, 96000.0 };
    for (double rate : rates)
    {
        Params p; p.agcOn = false; p.eqOn = false; p.hfOn = false; p.ldOn = false; p.bsOn = false;
        p.phaseRot = false; p.hpfOn = false; p.dc = false; p.limTp = false; p.limMx = false;
        p.mbOn = true; p.structure = 0; p.mbGate = -90.0f; p.mbExp = -100.0f;
        Engine five; five.prepare(rate); five.setParams(p);
        p.structure = 1; Engine two; two.prepare(rate); two.setParams(p);
        for (double hz : { 40.0, 100.0, 250.0, 1000.0, 5000.0, 12000.0 })
        {
            double power5 = 0, power2 = 0;
            const int n = (int) rate;
            for (int i = 0; i < n * 2; ++i)
            {
                const float x = 0.08f * std::sin (2.0 * kPi * hz * i / rate);
                float aL = x, aR = x, bL = x, bR = x;
                five.process (&aL, &aR, 1); two.process (&bL, &bR, 1);
                if (i >= n) { power5 += (double) aL * aL; power2 += (double) bL * bL; }
            }
            const double rms5 = std::sqrt (power5 / n), rms2 = std::sqrt (power2 / n);
            require (std::isfinite (rms5) && std::isfinite (rms2) && rms5 > 0 && rms2 > 0,
                     "structure_frequency_sweep_finite", hz);
            std::cout << "engine_structure_sweep," << rate << "," << hz << "," << 20.0 * std::log10 (rms5 / 0.08) << "," << 20.0 * std::log10 (rms2 / 0.08) << "\n";
        }
    }
}
}

int main()
{
    std::cout << std::setprecision (10);
    frequencyPhaseTests();
    nonlinearDistortionTests();
    dynamicsTests();
    structureSweepTests();
    std::cout << "RESULT,PASS\n";
    return 0;
}
