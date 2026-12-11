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
float peak (const std::vector<float>& x)
{
    float p = 0.0f;
    for (float v : x) p = std::max (p, std::fabs (v));
    return p;
}
bool finite (float x) { return std::isfinite (x); }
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

    // AGC: sinal contínuo deve permanecer finito e a redução deve estabilizar.
    Params p;
    Agc agc;
    agc.update (p, 48000.0, 1.0f);
    float l = 0.0f, r = 0.0f;
    for (int i = 0; i < 48000 * 3; ++i)
    {
        const float x = 0.25f * std::sin (2.0f * (float) kPi * 997.0f * i / 48000.0f);
        l = r = x;
        agc.process (l, r, p);
        check (finite (l) && finite (r) && finite (agc.meter), "agc_finite");
    }
    check (agc.meter >= 0.0f && agc.meter <= p.agcRange + 0.1f, "agc_reduction_range");
    std::cout << "agc_reduction_steady," << agc.meter << ",dB\n";

    // Medidor K-weighted: valores devem convergir e não produzir NaN/Inf.
    LoudMeter meter;
    meter.prepare (48000.0);
    for (int i = 0; i < 48000 * 4; ++i)
    {
        const float x = 0.1f * std::sin (2.0f * (float) kPi * 1000.0f * i / 48000.0f);
        meter.push (x, x);
    }
    check (finite (meter.momentary()) && finite (meter.shortTerm()), "loudness_meter_finite");
    check (std::fabs (meter.momentary() - meter.shortTerm()) < 0.15f, "loudness_windows_converge");
    std::cout << "loudness_momentary," << meter.momentary() << ",LUFS_approx\n";
    std::cout << "loudness_short_term," << meter.shortTerm() << ",LUFS_approx\n";

    // Limitador: rajadas assimétricas L/R, true-peak ligado/desligado, vários SR.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (bool tp : { false, true })
        {
            Limiter limiter;
            limiter.prepare (fs);
            const float ceiling = dbToLin (-1.0f);
            float maxOut = 0.0f, gr = 0.0f;
            for (int i = 0; i < (int) (fs * 0.5); ++i)
            {
                const float env = (i > (int) (fs * 0.08) && i < (int) (fs * 0.32)) ? 1.8f : 0.0f;
                float a = env * std::sin (2.0f * (float) kPi * 997.0f * i / (float) fs);
                float b = 0.65f * env * std::sin (2.0f * (float) kPi * 1301.0f * i / (float) fs + 0.37f);
                limiter.process (a, b, ceiling, 80.0f, false, tp, fs, gr);
                check (finite (a) && finite (b) && finite (gr), "limiter_finite");
                maxOut = std::max (maxOut, std::max (std::fabs (a), std::fabs (b)));
            }
            check (maxOut <= ceiling + 1.0e-4f, "limiter_sample_ceiling");
            std::cout << "limiter_peak_" << (int) fs << "_tp" << (tp ? 1 : 0) << ","
                      << linToDb (maxOut) << ",dBFS\n";
        }

    // Multi-banda: todas as cinco bandas ativas, sinal multitone e teste de estabilidade.
    MultiBand mb;
    mb.update (p, 48000.0, 1.0f);
    float maxMb = 0.0f;
    for (int i = 0; i < 48000 * 2; ++i)
    {
        float a = 0.18f * std::sin (2.0f * (float) kPi * 90.0f * i / 48000.0f)
                + 0.12f * std::sin (2.0f * (float) kPi * 900.0f * i / 48000.0f)
                + 0.08f * std::sin (2.0f * (float) kPi * 9000.0f * i / 48000.0f);
        float b = 0.9f * a;
        mb.process (a, b, p, false, dbToLin (p.ceilDb));
        check (finite (a) && finite (b), "multiband_finite");
        maxMb = std::max (maxMb, std::max (std::fabs (a), std::fabs (b)));
    }
    std::cout << "multiband_peak," << linToDb (maxMb) << ",dBFS\n";

    std::cout << "RESULT,PASS,\n";
    return 0;
}
