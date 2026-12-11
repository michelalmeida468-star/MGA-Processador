#include "ParamTable.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <string>
#include <vector>

namespace
{
using namespace opx;
constexpr double kFs = 48000.0;
constexpr int kSeconds = 4;
constexpr int kSamples = static_cast<int> (kFs * kSeconds);

struct Metrics
{
    int index = 0;
    std::string name, family, signal;
    double inputRms = 0, outputRms = 0, gainDb = 0;
    double inputPeak = 0, outputPeak = 0, crestDb = 0, correlation = 0, thd = 0, frequencyHz = 0, phaseDeg = 0;
    double familyDeltaDb = 0, deltaVsDefaultDb = 0;
};

void require (bool ok, const std::string& test, double value = 0.0)
{
    if (! ok)
    {
        std::cerr << "FAIL," << test << "," << value << "\n";
        std::exit (1);
    }
}

std::string familyOf (const std::string& n)
{
    if (n.find ("Proteção") != std::string::npos || n.find ("Clássica 2 Bandas") != std::string::npos) return "Proteção/2 bandas";
    if (n.find ("Country") != std::string::npos) return "Country";
    if (n.find ("Dance") != std::string::npos) return "Dance";
    if (n.find ("Folk") != std::string::npos) return "Folk";
    if (n == "Presença") return "Presença";
    if (n.find ("Gold") != std::string::npos) return "Gold";
    if (n.find ("Gregg") != std::string::npos) return "Gregg";
    if (n.find ("Jazz") != std::string::npos || n == "Instrumental") return "Jazz/Instrumental";
    if (n.find ("Loud") != std::string::npos) return "Loud";
    if (n.find ("Notícias") != std::string::npos || n.find ("Esportes") != std::string::npos ||
        n.find ("Podcast") != std::string::npos || n.find ("Locução") != std::string::npos ||
        n.find ("Live / OBS") != std::string::npos) return "Voz/Locução";
    if (n.find ("Rock") != std::string::npos) return "Rock";
    if (n.find ("Urbano") != std::string::npos) return "Urbano";
    if (n.find ("Sertanejo") != std::string::npos || n.find ("Funk") != std::string::npos ||
        n.find ("Pagode") != std::string::npos || n.find ("Gospel") != std::string::npos ||
        n.find ("Forró") != std::string::npos || n.find ("MPB") != std::string::npos ||
        n.find ("Pop Nacional") != std::string::npos || n.find ("Rock Nacional") != std::string::npos) return "Formatos brasileiros";
    if (n.find ("Masterização") != std::string::npos) return "Masterização";
    if (n.find ("Streaming") != std::string::npos) return "Streaming";
    if (n.find ("LUFS") != std::string::npos || n.find ("LKFS") != std::string::npos) return "Referências de loudness";
    if (n.find ("Uso Geral") != std::string::npos) return "Uso geral";
    if (n.find ("Música") != std::string::npos || n.find ("Belas Artes") != std::string::npos) return "Música/Instrumental";
    if (n == "Padrão (Médio)") return "Base";
    return "Outros";
}

double signalAt (const std::string& kind, int i, int channel)
{
    const double t = static_cast<double> (i) / kFs;
    const double pan = channel == 0 ? 1.0 : 0.91;
    if (kind == "tone997")
        return 0.12 * std::sin (2.0 * kPi * 997.0 * t);
    if (kind.rfind ("sweep_", 0) == 0)
    {
        const double hz = std::stod (kind.substr (6));
        return 0.12 * std::sin (2.0 * kPi * hz * t);
    }
    if (kind == "music_mix")
    {
        const double env = 0.72 + 0.18 * std::sin (2.0 * kPi * 0.37 * t);
        const double x = 0.075 * std::sin (2.0 * kPi * 110.0 * t) +
                         0.050 * std::sin (2.0 * kPi * 440.0 * t + 0.3) +
                         0.035 * std::sin (2.0 * kPi * 880.0 * t + 0.7) +
                         0.022 * std::sin (2.0 * kPi * 3520.0 * t + 0.2) +
                         0.012 * std::sin (2.0 * kPi * 9000.0 * t);
        return pan * env * x;
    }
    if (kind == "speech_like")
    {
        const double syllable = 0.18 + 0.82 * std::pow (0.5 + 0.5 * std::sin (2.0 * kPi * 3.4 * t), 2.0);
        const double carrier = 0.10 * std::sin (2.0 * kPi * 125.0 * t) +
                               0.055 * std::sin (2.0 * kPi * 250.0 * t + 0.2) +
                               0.035 * std::sin (2.0 * kPi * 750.0 * t + 0.5) +
                               0.020 * std::sin (2.0 * kPi * 1800.0 * t + 0.7) +
                               0.010 * std::sin (2.0 * kPi * 3400.0 * t);
        return pan * syllable * carrier;
    }
    // Leito musical com ataques curtos a cada meio segundo.
    const double bed = 0.035 * std::sin (2.0 * kPi * 82.4 * t) +
                       0.025 * std::sin (2.0 * kPi * 329.6 * t) +
                       0.018 * std::sin (2.0 * kPi * 1318.5 * t);
    const int period = static_cast<int> (0.5 * kFs);
    const int phase = i % period;
    const double transient = phase < 180 ? 0.55 * std::exp (-static_cast<double> (phase) / 34.0) : 0.0;
    return pan * (bed + transient);
}

double rmsOf (const std::vector<float>& x, int start)
{
    double sum = 0.0;
    for (int i = start; i < kSamples; ++i) sum += static_cast<double> (x[static_cast<size_t> (i)]) * x[static_cast<size_t> (i)];
    return std::sqrt (sum / (kSamples - start));
}

double peakOf (const std::vector<float>& x, int start)
{
    double peak = 0.0;
    for (int i = start; i < kSamples; ++i) peak = std::max (peak, std::fabs (static_cast<double> (x[static_cast<size_t> (i)])));
    return peak;
}

double toneThd (const std::vector<float>& x, int start, double hz)
{
    const int count = kSamples - start;
    auto amp = [&] (int harmonic)
    {
        double si = 0.0, co = 0.0;
        for (int j = 0; j < count; ++j)
        {
            const double a = 2.0 * kPi * hz * harmonic * (start + j) / kFs;
            const double v = x[static_cast<size_t> (start + j)];
            si += v * std::sin (a); co += v * std::cos (a);
        }
        return 2.0 * std::hypot (si, co) / count;
    };
    const double fundamental = amp (1);
    double harmonicPower = 0.0;
    for (int h = 2; h <= 10; ++h) { const double a = amp (h); harmonicPower += a * a; }
    return std::sqrt (harmonicPower) / std::max (fundamental, 1.0e-12);
}

Metrics runOne (int index, const Preset& preset, const std::string& signal)
{
    const auto values = presetValues (index);
    const Params params = buildParams (values);
    Engine engine;
    engine.prepare (kFs);
    engine.setParams (params);

    std::vector<float> in (kSamples), left (kSamples), right (kSamples);
    for (int i = 0; i < kSamples; ++i)
    {
        const double xL = signalAt (signal, i, 0), xR = signalAt (signal, i, 1);
        in[static_cast<size_t> (i)] = static_cast<float> (xL);
        left[static_cast<size_t> (i)] = static_cast<float> (xL);
        right[static_cast<size_t> (i)] = static_cast<float> (xR);
    }
    engine.process (left.data(), right.data(), kSamples);

    constexpr int start = static_cast<int> (2.5 * kFs);
    double cross = 0.0, inPower = 0.0, outPower = 0.0;
    const int latency = engine.latency();
    for (int i = start; i < kSamples; ++i)
    {
        const int source = std::max (0, i - latency);
        const double a = in[static_cast<size_t> (source)], b = left[static_cast<size_t> (i)];
        require (std::isfinite (b), preset.name + "_" + signal + "_finite", b);
        cross += a * b; inPower += a * a; outPower += b * b;
    }
    Metrics m;
    m.index = index; m.name = preset.name; m.family = familyOf (preset.name); m.signal = signal;
    m.inputRms = std::sqrt (inPower / (kSamples - start));
    m.outputRms = std::sqrt (outPower / (kSamples - start));
    m.gainDb = 20.0 * std::log10 (std::max (m.outputRms, 1.0e-12) / std::max (m.inputRms, 1.0e-12));
    m.inputPeak = peakOf (in, start);
    m.outputPeak = std::max (peakOf (left, start), peakOf (right, start));
    m.crestDb = 20.0 * std::log10 (std::max (m.outputPeak / std::max (m.outputRms, 1.0e-12), 1.0e-12));
    m.correlation = cross / std::sqrt (std::max (inPower * outPower, 1.0e-24));
    if (signal == "tone997" || signal.rfind ("sweep_", 0) == 0)
    {
        m.frequencyHz = signal == "tone997" ? 997.0 : std::stod (signal.substr (6));
        const int delay = engine.latency();
        double inSin = 0.0, inCos = 0.0, outSin = 0.0, outCos = 0.0;
        int count = 0;
        for (int i = start; i < kSamples; ++i)
        {
            const int source = i - delay;
            if (source < 0) continue;
            const double a = 2.0 * kPi * m.frequencyHz * source / kFs;
            const double x = in[static_cast<size_t> (source)], y = left[static_cast<size_t> (i)];
            inSin += x * std::sin (a); inCos += x * std::cos (a);
            outSin += y * std::sin (a); outCos += y * std::cos (a); ++count;
        }
        const double inAmp = 2.0 * std::hypot (inSin, inCos) / std::max (count, 1);
        const double outAmp = 2.0 * std::hypot (outSin, outCos) / std::max (count, 1);
        m.gainDb = 20.0 * std::log10 (std::max (outAmp, 1.0e-12) / std::max (inAmp, 1.0e-12));
        m.phaseDeg = std::remainder (std::atan2 (outCos, outSin) - std::atan2 (inCos, inSin), 2.0 * kPi) * 180.0 / kPi;
    }
    if (signal == "tone997") m.thd = toneThd (left, start, 997.0);
    require (m.outputPeak < 1.25, preset.name + "_" + signal + "_peak_sanity", m.outputPeak);
    return m;
}

void parallelBlendTest()
{
    Params wetParams, dryParams, blendParams;
    for (Params* p : { &wetParams, &dryParams, &blendParams })
    {
        p->mbGate = -90.0f; p->mbExp = -100.0f; p->mbParallel = true; p->mbDrive = 0.0f;
        for (int k = 0; k < 5; ++k) { p->mbThr[k] = -34.0f; p->mbRat[k] = 4.0f; p->mbAtk[k] = 5.0f; p->mbRel[k] = 120.0f; }
    }
    wetParams.mbPmix = 0.0f; dryParams.mbPmix = 1.0f; blendParams.mbPmix = 0.35f;
    MultiBand wet, dry, blend;
    wet.update (wetParams, kFs, 1.0f);
    dry.update (dryParams, kFs, 1.0f);
    blend.update (blendParams, kFs, 1.0f);
    double maxBlendError = 0.0, maxDryError = 0.0;
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        const float x = static_cast<float> (0.28 * std::sin (2.0 * kPi * 110.0 * i / kFs) +
                                            0.12 * std::sin (2.0 * kPi * 997.0 * i / kFs));
        float wl=x, wr=x, dl=x, dr=x, bl=x, br=x;
        wet.process (wl, wr, wetParams, false, dbToLin (-1.0f));
        dry.process (dl, dr, dryParams, false, dbToLin (-1.0f));
        blend.process (bl, br, blendParams, false, dbToLin (-1.0f));
        maxDryError = std::max (maxDryError, std::fabs (static_cast<double> (dl - x)));
        maxBlendError = std::max (maxBlendError, std::fabs (static_cast<double> (bl - (0.65f * wl + 0.35f * x))));
    }
    require (maxDryError < 1.0e-6, "parallel_100_percent_dry", maxDryError);
    require (maxBlendError < 2.0e-5, "parallel_weighted_crossfade", maxBlendError);
    const auto& ps = presets();
    const auto soft = presetValues (56), punch = presetValues (57);
    require (std::fabs (soft[static_cast<size_t> (paramIndex ("mb_pmix"))] - 0.35f) < 1.0e-6f,
             "master_soft_dry_mix", soft[static_cast<size_t> (paramIndex ("mb_pmix"))]);
    require (std::fabs (punch[static_cast<size_t> (paramIndex ("mb_pmix"))] - 0.45f) < 1.0e-6f,
             "master_punch_dry_mix", punch[static_cast<size_t> (paramIndex ("mb_pmix"))]);
    (void) ps;
}


void presetParameterGuardTests()
{
    const auto folk = presetValues (static_cast<int> (std::distance (presets().begin(),
        std::find_if (presets().begin(), presets().end(), [] (const Preset& p) { return p.name == "Folk Tradicional"; }))));
    const auto belas = presetValues (static_cast<int> (std::distance (presets().begin(),
        std::find_if (presets().begin(), presets().end(), [] (const Preset& p) { return p.name == "Belas Artes"; }))));
    const auto mpb = presetValues (static_cast<int> (std::distance (presets().begin(),
        std::find_if (presets().begin(), presets().end(), [] (const Preset& p) { return p.name == "MPB / Bossa Nova"; }))));
    auto value = [] (const std::vector<float>& v, const char* id) { return v[static_cast<size_t> (paramIndex (id))]; };
    require (value (folk, "agc_mk") <= 3.01f && value (folk, "ld_rng") <= 4.01f, "folk_gain_staging");
    require (value (belas, "agc_on") < 0.5f && value (belas, "ld_on") < 0.5f, "belas_preserve_dynamics");
    require (value (mpb, "agc_mk") <= 3.01f && value (mpb, "ld_rng") <= 4.01f, "mpb_gain_staging");
}

void gateAndClipperStressTests()
{
    Params p;
    p.agcGate = -40.0f; p.agcThr = -30.0f; p.agcRatio = 4.0f; p.agcRange = 20.0f;
    p.agcMakeup = 0.0f; p.agcCpl = 25.0f; p.agcWin = 0.0f; p.agcWinRel = 20.0f;
    p.agcAtk = 20.0f; p.agcRel = 150.0f; p.agcBAtk = 20.0f; p.agcBRel = 150.0f;
    Agc agc; agc.update (p, kFs, 1.0f);
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        float l = 0.18f * (std::sin (2.0 * kPi * 80.0 * i / kFs) + std::sin (2.0 * kPi * 997.0 * i / kFs)), r = l;
        agc.process (l, r, p);
    }
    const float agcHeldLow = agc.gr[0], agcHeldHigh = agc.gr[1];
    require (agcHeldLow > 0.1f && agcHeldHigh > 0.1f, "agc_stimulus_compresses_both_bands");
    for (int i = 0; i < static_cast<int> (2 * kFs); ++i) { float l = 0, r = 0; agc.process (l, r, p); }
    require (agc.gated, "agc_gate_detects_silence");
    const float agcGateLow = agc.gr[0], agcGateHigh = agc.gr[1];
    for (int i = 0; i < static_cast<int> (0.5 * kFs); ++i) { float l = 0, r = 0; agc.process (l, r, p); }
    const float agcSilenceDeltaLow = std::fabs (agc.gr[0] - agcGateLow), agcSilenceDeltaHigh = std::fabs (agc.gr[1] - agcGateHigh);
    std::cout << std::setprecision (10) << "AGC_SILENCE,initial_low=" << agcHeldLow << ",initial_high=" << agcHeldHigh << ",gate_low=" << agcGateLow << ",gate_high=" << agcGateHigh << ",delta_low=" << agcSilenceDeltaLow << ",delta_high=" << agcSilenceDeltaHigh << ",gate=" << agc.gated << "\\n";
    require (agcSilenceDeltaLow < 1.0e-4f && agcSilenceDeltaHigh < 1.0e-4f, "agc_gate_holds_gain_after_gate");
    double agcNoisePower = 0.0;
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        const float n = 0.0001f * (std::sin (2.0 * kPi * 997.0 * i / kFs) + 0.4f * std::sin (2.0 * kPi * 1733.0 * i / kFs));
        float l = n, r = n; agc.process (l, r, p); agcNoisePower += static_cast<double> (l) * l;
    }
    require (agc.gated, "agc_gate_detects_low_noise");
    const float agcNoiseDeltaLow = std::fabs (agc.gr[0] - agcGateLow), agcNoiseDeltaHigh = std::fabs (agc.gr[1] - agcGateHigh);
    std::cout << "AGC_NOISE,delta_low=" << agcNoiseDeltaLow << ",delta_high=" << agcNoiseDeltaHigh << ",noise_power=" << agcNoisePower / kFs << ",gate=" << agc.gated << "\\n";
    require (agcNoiseDeltaLow < 1.0e-4f && agcNoiseDeltaHigh < 1.0e-4f, "agc_gate_holds_gain_during_noise");
    require (agcNoisePower / kFs > 1.0e-16, "agc_gate_does_not_suppress_noise", agcNoisePower / kFs);
    std::cout << "AGC_HOLD,low_db=" << agcHeldLow << ",high_db=" << agcHeldHigh << ",silence_delta_low=" << agcSilenceDeltaLow << ",silence_delta_high=" << agcSilenceDeltaHigh << ",noise_delta_low=" << agcNoiseDeltaLow << ",noise_delta_high=" << agcNoiseDeltaHigh << ",noise_power=" << agcNoisePower / kFs << "\\n";

    p.mbGate = -40.0f; p.mbKnee = 0.0f; p.mbExp = -70.0f; p.mbDrive = 0.0f; p.mbRelScale = 100.0f;
    for (int k = 0; k < 5; ++k) { p.mbThr[k] = -24.0f; p.mbRat[k] = 4.0f; p.mbAtk[k] = 5.0f; p.mbRel[k] = 120.0f; p.mbC[k] = 20.0f; p.mbGain[k] = 0.0f; p.bmOn[k] = true; }
    MultiBand mb; mb.update (p, kFs, 1.0f);
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        float l = 0.25f * std::sin (2.0 * kPi * 80.0 * i / kFs), r = l;
        mb.process (l, r, p, false, dbToLin (-1.0f));
    }
    float mbHeld[5]; for (int k = 0; k < 5; ++k) mbHeld[k] = mb.held[k];
    for (int i = 0; i < static_cast<int> (kFs); ++i) { float l = 0, r = 0; mb.process (l, r, p, false, dbToLin (-1.0f)); }
    require (mb.gated, "multiband_gate_detects_silence");
    float mbGateHeld[5]; for (int k = 0; k < 5; ++k) mbGateHeld[k] = mb.held[k];
    for (int i = 0; i < static_cast<int> (0.5 * kFs); ++i) { float l = 0, r = 0; mb.process (l, r, p, false, dbToLin (-1.0f)); }
    std::cout << "MB_GATE_HOLD"; for (int k = 0; k < 5; ++k) std::cout << "," << mbGateHeld[k] << ":" << std::fabs (mb.held[k] - mbGateHeld[k]); std::cout << "\\n";
    for (int k = 0; k < 5; ++k) require (std::fabs (mb.held[k] - mbGateHeld[k]) < 1.0e-4f, "multiband_gate_holds_gain_" + std::to_string (k));
    double mbNoisePower = 0.0;
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        const float n = 0.0001f * (std::sin (2.0 * kPi * 997.0 * i / kFs) + 0.4f * std::sin (2.0 * kPi * 1733.0 * i / kFs));
        float l = n, r = n; mb.process (l, r, p, false, dbToLin (-1.0f)); mbNoisePower += static_cast<double> (l) * l;
    }
    require (mb.gated, "multiband_gate_detects_low_noise");
    for (int k = 0; k < 5; ++k) require (std::fabs (mb.held[k] - mbGateHeld[k]) < 1.0e-4f, "multiband_gate_holds_gain_during_noise_" + std::to_string (k));
    require (mbNoisePower / kFs > 1.0e-16, "multiband_gate_does_not_suppress_noise", mbNoisePower / kFs);

    p.tbGate = -40.0f; p.tbThrB = -24.0f; p.tbThrM = -24.0f; p.tbRat = 4.0f;
    p.tbAtkB = 5.0f; p.tbAtkM = 5.0f; p.tbRel = 120.0f; p.tbCpl = 20.0f;
    TwoBand tb; tb.update (p, kFs, 1.0f);
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        float l = 0.25f * std::sin (2.0 * kPi * 80.0 * i / kFs), r = l; tb.process (l, r, p, 1.0f);
    }
    const float tbHeld0 = tb.held[0], tbHeld1 = tb.held[1];
    for (int i = 0; i < static_cast<int> (kFs); ++i) { float l = 0, r = 0; tb.process (l, r, p, 1.0f); }
    require (tb.gated, "two_band_gate_detects_silence");
    const float tbGateHeld0 = tb.held[0], tbGateHeld1 = tb.held[1];
    for (int i = 0; i < static_cast<int> (0.5 * kFs); ++i) { float l = 0, r = 0; tb.process (l, r, p, 1.0f); }
    const float tbSilenceDelta0 = std::fabs (tb.held[0] - tbGateHeld0), tbSilenceDelta1 = std::fabs (tb.held[1] - tbGateHeld1);
    std::cout << "TB_GATE_HOLD,initial=" << tbHeld0 << ":" << tbHeld1 << ",gate=" << tbGateHeld0 << ":" << tbGateHeld1 << ",delta=" << tbSilenceDelta0 << ":" << tbSilenceDelta1 << "\\n";
    require (tbSilenceDelta0 < 1.0e-4f && tbSilenceDelta1 < 1.0e-4f, "two_band_gate_holds_gain_after_gate");
    double tbNoisePower = 0.0;
    for (int i = 0; i < static_cast<int> (kFs); ++i)
    {
        const float n = 0.0001f * (std::sin (2.0 * kPi * 997.0 * i / kFs) + 0.4f * std::sin (2.0 * kPi * 1733.0 * i / kFs));
        float l = n, r = n; tb.process (l, r, p, 1.0f); tbNoisePower += static_cast<double> (l) * l;
    }
    require (tb.gated, "two_band_gate_detects_low_noise");
    require (std::fabs (tb.held[0] - tbGateHeld0) < 1.0e-4f && std::fabs (tb.held[1] - tbGateHeld1) < 1.0e-4f,
             "two_band_gate_holds_gain_during_noise");
    require (tbNoisePower / kFs > 1.0e-16, "two_band_gate_does_not_suppress_noise", tbNoisePower / kFs);

    auto clipPeak = [] (int mode)
    {
        Params cp; cp.bClipMode = mode; cp.bClipDb = 3.0f; cp.mbGate = -90.0f; cp.mbKnee = 0.0f;
        cp.mbExp = -70.0f; cp.mbDrive = 0.0f; cp.mbRelScale = 100.0f;
        for (int k = 0; k < 5; ++k) { cp.mbThr[k] = 0.0f; cp.mbRat[k] = 1.0f; cp.mbAtk[k] = 5.0f; cp.mbRel[k] = 120.0f; cp.mbC[k] = 20.0f; cp.mbGain[k] = 0.0f; cp.bmOn[k] = true; }
        MultiBand proc; proc.update (cp, kFs, 1.0f);
        double peak = 0.0;
        for (int i = 0; i < static_cast<int> (kFs); ++i)
        {
            float l = 0.98f * std::sin (2.0 * kPi * 60.0 * i / kFs), r = l;
            proc.process (l, r, cp, false, dbToLin (-1.0f));
            if (i > static_cast<int> (0.5 * kFs)) peak = std::max (peak, std::fabs (static_cast<double> (l)));
        }
        return peak;
    };
    const double noClip = clipPeak (0), soft = clipPeak (1), medium = clipPeak (2), hard = clipPeak (3);
    const double threshold = dbToLin (-4.0f);
    std::cout << std::setprecision (10) << "CLIPPER_RAW,no_clip=" << noClip << ",soft=" << soft << ",medium=" << medium << ",hard=" << hard << ",threshold=" << threshold << "\\n";
    require (noClip > hard + 0.02, "hard_clipper_is_actually_triggered", noClip - hard);
    require (soft < medium && medium < hard, "clipper_modes_have_ordered_knees", hard - soft);
    require (hard <= threshold + 0.03, "hard_clipper_respects_low_band_threshold", hard);
    std::cout << "GATE_TESTS,AGC;5-band;2-band;silence;low-noise;gain-hold;noise-passes\n";
    std::cout << "CLIPPER_STRESS,no-clip=" << noClip << ",soft=" << soft << ",medium=" << medium << ",hard=" << hard << ",threshold=" << threshold << "\n";
}

void writeAudit()
{
    const auto& ps = presets();
    require (ps.size() == 63, "expected_63_presets", static_cast<double> (ps.size()));
    const std::vector<std::string> signals { "tone997", "sweep_40", "sweep_100", "sweep_250", "sweep_1000", "sweep_5000", "sweep_12000", "music_mix", "speech_like", "transients" };
    std::vector<Metrics> all;
    all.reserve (ps.size() * signals.size());
    for (size_t i = 0; i < ps.size(); ++i)
        for (const auto& signal : signals)
            all.push_back (runOne (static_cast<int> (i), ps[i], signal));

    std::map<std::pair<std::string, std::string>, std::vector<double>> familyGains;
    for (const auto& m : all) familyGains[{m.family, m.signal}].push_back (m.gainDb);
    std::map<std::pair<std::string, std::string>, double> medians;
    for (auto& entry : familyGains)
    {
        auto& v = entry.second;
        std::sort (v.begin(), v.end());
        medians[entry.first] = v[v.size() / 2];
    }
    std::map<std::string, double> defaultGain;
    for (const auto& m : all) if (m.index == 0) defaultGain[m.signal] = m.gainDb;
    for (auto& m : all)
    {
        m.familyDeltaDb = m.gainDb - medians[{m.family, m.signal}];
        m.deltaVsDefaultDb = m.gainDb - defaultGain[m.signal];
    }

    std::ofstream csv ("preset-audit.csv", std::ios::binary);
    require (csv.good(), "open_preset_audit_csv");
    csv << "preset_index,preset_name,family,signal,frequency_hz,input_rms,output_rms,gain_db,phase_deg,input_peak,output_peak,crest_db,correlation,tone_thd_percent,delta_vs_default_db,delta_vs_family_median_db\n";
    csv << std::setprecision (10);
    for (const auto& m : all)
        csv << (m.index + 1) << "," << m.name << "," << m.family << "," << m.signal << ","
            << m.frequencyHz << "," << m.inputRms << "," << m.outputRms << "," << m.gainDb << "," << m.phaseDeg << ","
            << m.inputPeak << "," << m.outputPeak << "," << m.crestDb << ","
            << m.correlation << "," << (m.thd * 100.0) << "," << m.deltaVsDefaultDb << "," << m.familyDeltaDb << "\n";
    require (csv.good(), "write_preset_audit_csv");

    std::cout << "PRESETS," << ps.size() << "\n";
    std::cout << "RENDERED_CASES," << all.size() << "\n";
    std::cout << "SIGNALS,tone997;sweep_40;sweep_100;sweep_250;sweep_1000;sweep_5000;sweep_12000;music_mix;speech_like;transients\n";
    std::cout << "REPORT,preset-audit.csv\n";
    std::cout << "RESULT,PASS\n";
}
}

int main()
{
    parallelBlendTest();
    presetParameterGuardTests();
    gateAndClipperStressTests();
    writeAudit();
    return 0;
}
