#include "Dsp.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

namespace
{
void check (bool ok, const char* name)
{
    if (! ok) { std::cerr << "FAIL," << name << '\n'; std::exit (1); }
}
bool finite (float x) { return std::isfinite (x); }

// Referência independente: FIR sinc de 64 taps, janela Blackman-Harris,
// 8x de sobreamostragem. Não reutiliza coeficientes nem código do limitador.
double referenceTruePeak (const std::vector<float>& x)
{
    constexpr int taps = 64, phases = 7;
    double coeff[phases][taps] {};
    for (int ph = 0; ph < phases; ++ph)
    {
        const double frac = (double) (ph + 1) / 8.0;
        double sum = 0.0;
        for (int j = 0; j < taps; ++j)
        {
            const double delta = (double) (j - 31) - frac;
            const double ad = std::fabs (delta), z = ad / 32.0;
            const double w = z < 1.0 ? 0.35875 + 0.48829 * std::cos (opx::kPi * z)
                                               + 0.14128 * std::cos (2.0 * opx::kPi * z)
                                               + 0.01168 * std::cos (3.0 * opx::kPi * z) : 0.0;
            const double sinc = ad < 1.0e-12 ? 1.0 : std::sin (opx::kPi * delta) / (opx::kPi * delta);
            coeff[ph][j] = sinc * w;
            sum += coeff[ph][j];
        }
        for (int j = 0; j < taps; ++j) coeff[ph][j] /= sum;
    }

    double pk = 0.0;
    for (float v : x) pk = std::max (pk, std::fabs ((double) v));
    for (int n = taps; n < (int) x.size() - taps; ++n)
        for (int ph = 0; ph < phases; ++ph)
        {
            double y = 0.0;
            for (int j = 0; j < taps; ++j)
                y += coeff[ph][j] * x[(size_t) (n + j - 31)];
            pk = std::max (pk, std::fabs (y));
        }
    return pk;
}

double runTruePeakCeilingTest (double fs, bool multiband)
{
    using namespace opx;
    Limiter limiter;
    limiter.prepare (fs);
    const float ceiling = dbToLin (-1.0f);
    std::vector<float> outL, outR;
    const int active = (int) (fs * 0.12);
    const int total = active + (int) (fs * 0.10); // drena o look-ahead e o FIR
    outL.reserve ((size_t) total);
    outR.reserve ((size_t) total);
    float gr = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        float l = 0.0f, r = 0.0f;
        if (i < active)
        {
            const float ramp = i < 64 ? (float) i / 64.0f : (i > active - 65 ? (float) (active - i) / 64.0f : 1.0f);
            const double t = (double) i / fs;
            l = ramp * (2.1f * std::sin (2.0 * opx::kPi * 18731.0 * t) + 0.35f * std::sin (2.0 * opx::kPi * 997.0 * t));
            r = ramp * (1.8f * std::sin (2.0 * opx::kPi * 19317.0 * t + 0.41) + 0.28f * std::sin (2.0 * opx::kPi * 1301.0 * t));
            if (i == (int) (fs * 0.071)) { l += 1.25f; r -= 1.05f; }
        }
        limiter.process (l, r, ceiling, 80.0f, multiband, true, fs, gr);
        check (finite (l) && finite (r) && finite (gr), "truepeak_finite");
        outL.push_back (l);
        outR.push_back (r);
    }
    const double tpL = referenceTruePeak (outL);
    const double tpR = referenceTruePeak (outR);
    const double measured = std::max (tpL, tpR);
    const double dbtp = 20.0 * std::log10 (std::max (measured, 1.0e-12));
    const double ceilingDbtp = -1.0;
    if (dbtp > ceilingDbtp + 0.02)
    {
        std::cerr << "FAIL,truepeak_ceiling_" << (int) fs << "_mx" << (multiband ? 1 : 0)
                  << ",measured_dBTP=" << dbtp << ",ceiling_dBTP=" << ceilingDbtp << '\n';
        std::exit (1);
    }
    std::cout << "truepeak_reference_" << (int) fs << "_mx" << (multiband ? 1 : 0)
              << "," << dbtp << ",dBTP\n";
    return dbtp;
}
}

int main()
{
    using namespace opx;
    std::cout << "metric,value,unit\n";

    // Curva estática: abaixo do limiar não comprime; acima deve ser monotônica
    // e respeitar a inclinação assintótica 1/ratio.
    check (std::fabs (compGainDb (-30.0f, -20.0f, 4.0f, 0.0f)) < 1.0e-5f, "compressor_below_threshold");
    const float g1 = compGainDb (-10.0f, -20.0f, 4.0f, 0.0f);
    const float g2 = compGainDb (0.0f, -20.0f, 4.0f, 0.0f);
    check (g2 < g1 && std::fabs ((g2 - g1) - (-7.5f)) < 0.02f, "compressor_ratio_law");
    std::cout << "compressor_gain_at_0dbfs," << g2 << ",dB\n";

    Params p;
    Agc agc;
    agc.update (p, 48000.0, 1.0f);
    float l = 0.0f, r = 0.0f;
    for (int i = 0; i < 48000 * 3; ++i)
    {
        const float x = 0.25f * std::sin (2.0f * (float) opx::kPi * 997.0f * i / 48000.0f);
        l = r = x;
        agc.process (l, r, p);
        check (finite (l) && finite (r) && finite (agc.meter), "agc_finite");
    }
    check (agc.meter >= 0.0f && agc.meter <= p.agcRange + 0.1f, "agc_reduction_range");
    std::cout << "agc_reduction_steady," << agc.meter << ",dB\n";

    LoudMeter meter;
    meter.prepare (48000.0);
    for (int i = 0; i < 48000 * 4; ++i)
    {
        const float x = 0.1f * std::sin (2.0f * (float) opx::kPi * 1000.0f * i / 48000.0f);
        meter.push (x, x);
    }
    check (finite (meter.momentary()) && finite (meter.shortTerm()), "loudness_meter_finite");
    check (std::fabs (meter.momentary() - meter.shortTerm()) < 0.15f, "loudness_windows_converge");
    std::cout << "loudness_momentary," << meter.momentary() << ",LUFS_approx\n";
    std::cout << "loudness_short_term," << meter.shortTerm() << ",LUFS_approx\n";

    // Aferição do limitador em três taxas e nos dois modos de recomposição.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (bool mx : { false, true })
            runTruePeakCeilingTest (fs, mx);

    MultiBand mb;
    mb.update (p, 48000.0, 1.0f);
    float maxMb = 0.0f;
    for (int i = 0; i < 48000 * 2; ++i)
    {
        float a = 0.18f * std::sin (2.0f * (float) opx::kPi * 90.0f * i / 48000.0f)
                + 0.12f * std::sin (2.0f * (float) opx::kPi * 900.0f * i / 48000.0f)
                + 0.08f * std::sin (2.0f * (float) opx::kPi * 9000.0f * i / 48000.0f);
        float b = 0.9f * a;
        mb.process (a, b, p, false, dbToLin (p.ceilDb));
        check (finite (a) && finite (b), "multiband_finite");
        maxMb = std::max (maxMb, std::max (std::fabs (a), std::fabs (b)));
    }
    std::cout << "multiband_peak," << linToDb (maxMb) << ",dBFS\n";
    // O limitador HF deve ser estéreo-linkado e invariável à troca dos canais.
    Params hp = p;
    hp.mbGate = -90.0f;
    hp.hfLimDb = -6.0f;
    for (int k = 0; k < 5; ++k) { hp.mbThr[k] = 10.0f; hp.mbRat[k] = 1.0f; }
    MultiBand hfA, hfB;
    hfA.update (hp, 48000.0, 1.0f);
    hfB.update (hp, 48000.0, 1.0f);
    float swapError = 0.0f;
    for (int i = 0; i < 48000; ++i)
    {
        const float phase = 2.0f * (float) opx::kPi * 12000.0f * (float) i / 48000.0f;
        float aL = 2.0f * std::sin (phase), aR = 0.10f * std::sin (phase + 0.37f);
        float bL = aR, bR = aL;
        hfA.process (aL, aR, hp, false, dbToLin (-1.0f));
        hfB.process (bL, bR, hp, false, dbToLin (-1.0f));
        swapError = std::max (swapError, std::max (std::fabs (aL - bR), std::fabs (aR - bL)));
    }
    check (swapError < 1.0e-5f, "hf_limiter_stereo_channel_swap_invariance");
    std::cout << "hf_limiter_channel_swap_error," << swapError << ",linear\\n";

    std::cout << "RESULT,PASS,\n";
    return 0;
}
