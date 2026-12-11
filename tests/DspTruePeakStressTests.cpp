#include "Dsp.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
constexpr double pi = opx::kPi;
constexpr double ceilingDb = -1.0;
constexpr double toleranceDb = 0.02;

int failureCount = 0;

void require (bool ok, const std::string& label, double measured = 0.0)
{
    if (! ok)
    {
        ++failureCount;
        std::cerr << "FAIL," << label << ",measured_dBTP=" << measured
                  << ",ceiling_dBTP=" << ceilingDb << '\n';
    }
}

// Independently estimates true peak with a 64-tap, 8x windowed-sinc interpolator.
// This deliberately does not reuse the limiter's 32-tap/4x coefficients.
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
            const double z = std::fabs (delta) / 32.0;
            const double w = z < 1.0
                ? 0.35875 + 0.48829 * std::cos (pi * z)
                            + 0.14128 * std::cos (2.0 * pi * z)
                            + 0.01168 * std::cos (3.0 * pi * z)
                : 0.0;
            const double sinc = std::fabs (delta) < 1.0e-12
                ? 1.0 : std::sin (pi * delta) / (pi * delta);
            coeff[ph][j] = sinc * w;
            sum += coeff[ph][j];
        }
        for (int j = 0; j < taps; ++j)
            coeff[ph][j] /= sum;
    }

    double peak = 0.0;
    for (float v : x)
        peak = std::max (peak, std::fabs ((double) v));

    for (int n = taps; n < (int) x.size() - taps; ++n)
        for (int ph = 0; ph < phases; ++ph)
        {
            double y = 0.0;
            for (int j = 0; j < taps; ++j)
                y += coeff[ph][j] * x[(size_t) (n + j - 31)];
            peak = std::max (peak, std::fabs (y));
        }
    return peak;
}

double measureDbTp (const std::vector<float>& l, const std::vector<float>& r)
{
    const double peak = std::max (referenceTruePeak (l), referenceTruePeak (r));
    return 20.0 * std::log10 (std::max (peak, 1.0e-15));
}

float signal (int kind, int i, int active, double fs, int variant)
{
    const double t = (double) i / fs;
    const double fadeIn = std::min (1.0, (double) i / 128.0);
    const double fadeOut = std::min (1.0, (double) (active - 1 - i) / 128.0);
    const double fade = std::max (0.0, std::min (fadeIn, fadeOut));
    double x = 0.0;

    if (kind == 0) // Sustained sine: sweep through bass, midrange and upper treble.
    {
        const double frequencies[] { 31.0, 60.0, 997.0, 5000.0, 10000.0, 15000.0, 18000.0 };
        const double f = std::min (frequencies[variant], fs * 0.47);
        x = 2.4 * std::sin (2.0 * pi * f * t + 0.37);
    }
    else if (kind == 1) // Multi-tone with deterministic, non-aligned phases.
    {
        const double frequencies[] { 43.0, 311.0, 997.0, 2309.0, 4999.0, 7993.0, 11003.0, 14977.0, 18731.0 };
        for (int k = 0; k < 9; ++k)
        {
            const double f = std::min (frequencies[k], fs * 0.47);
            x += (2.0 / 9.0) * std::sin (2.0 * pi * f * t + 0.713 * (k + 1));
        }
        x *= 2.2;
    }
    else if (kind == 2) // Repeated asymmetric impulses and short bursts.
    {
        const int period = std::max (16, (int) (fs * 0.017));
        const int pos = i % period;
        if (pos == 0) x = 3.2;
        else if (pos == 1) x = -1.7;
        else if (pos < 12) x = 1.15 * std::exp (-0.42 * (pos - 2)) * std::sin (0.71 * pos);
    }
    else if (kind == 3) // Linear chirp from 40 Hz to 0.46 Fs.
    {
        const double duration = (double) active / fs;
        const double f0 = 40.0, f1 = fs * 0.46;
        const double phase = 2.0 * pi * (f0 * t + 0.5 * (f1 - f0) * t * t / duration);
        x = 2.5 * std::sin (phase);
    }
    else // Complex program-like signal: tones, modulated carrier and transient clicks.
    {
        x = 0.85 * std::sin (2.0 * pi * 73.0 * t)
          + 0.72 * std::sin (2.0 * pi * 997.0 * t + 0.21)
          + 0.55 * std::sin (2.0 * pi * std::min (fs * 0.43, 17321.0) * t + 1.13)
          + 0.9 * std::sin (2.0 * pi * 6400.0 * t) * (0.35 + 0.65 * std::sin (2.0 * pi * 3.7 * t));
        if ((i % std::max (1, (int) (fs * 0.031))) < 2)
            x += (i % 2 == 0 ? 1.8 : -1.4);
    }
    return (float) (x * fade);
}

void runCase (double fs, bool mx, int kind, int variant)
{
    opx::Limiter limiter;
    limiter.prepare (fs);
    const float ceiling = opx::dbToLin ((float) ceilingDb);
    const int active = (int) (fs * 0.22);
    const int total = active + (int) (fs * 0.12); // drain look-ahead and interpolation history
    std::vector<float> left, right;
    left.reserve ((size_t) total);
    right.reserve ((size_t) total);
    float gr = 0.0f;

    for (int i = 0; i < total; ++i)
    {
        float l = 0.0f, r = 0.0f;
        if (i < active)
        {
            l = signal (kind, i, active, fs, variant);
            // Deliberately different channel phase/amplitude to stress linked stereo detection.
            r = signal (kind, i, active, fs, variant) * 0.83f
              + 0.31f * std::sin (2.0 * pi * std::min (fs * 0.44, 13777.0) * (double) i / fs + 0.49);
        }
        limiter.process (l, r, ceiling, 80.0f, mx, true, fs, gr);
        require (std::isfinite (l) && std::isfinite (r) && std::isfinite (gr),
                 "finite_output_fs" + std::to_string ((int) fs));
        left.push_back (l);
        right.push_back (r);
    }

    const double dbtp = measureDbTp (left, right);
    const std::string name = "stress_fs" + std::to_string ((int) fs)
        + "_mode" + (mx ? "mx" : "wide") + "_kind" + std::to_string (kind)
        + "_variant" + std::to_string (variant);
    require (dbtp <= ceilingDb + toleranceDb, name, dbtp);
    std::cout << name << "," << dbtp << ",dBTP\n";
}
}

int main()
{
    std::cout << "case,measured,unit\n";
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (bool mx : { false, true })
        {
            for (int v = 0; v < 7; ++v) runCase (fs, mx, 0, v);
            runCase (fs, mx, 1, 0);
            runCase (fs, mx, 2, 0);
            runCase (fs, mx, 3, 0);
            runCase (fs, mx, 4, 0);
        }
    if (failureCount == 0)
        std::cout << "RESULT,PASS,66_true_peak_stress_cases\n";
    else
        std::cout << "RESULT,FAIL," << failureCount << "_failed_of_66_true_peak_stress_cases\n";
    return failureCount == 0 ? 0 : 1;
}
