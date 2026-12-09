// Nucleo do aplicativo: dispositivo de audio, duas cadeias independentes (FM/HD1 e HD2), roteamento, player de arquivo,
// duas saidas de streaming e persistencia das configuracoes.
#pragma once
#include <atomic>
#include <memory>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_data_structures/juce_data_structures.h>
#include "../core/Chain.h"
#include "StreamWorker.h"

struct ChainState
{
    std::vector<std::atomic<float>> v; std::atomic<int> version { 0 }, program { 0 }; opx::ChangeTracker tracker;
    ChainState() : v (opx::paramDefs().size()) { reset(); }
    void reset() { const auto d = opx::defaultValues(); for (size_t i = 0; i < d.size(); ++i) v[i].store (d[i]); ++version; }
    std::vector<float> snapshot() const { std::vector<float> s (v.size()); for (size_t i = 0; i < v.size(); ++i) s[i] = v[i].load(); return s; }
    void applyPreset (int idx) { const auto nv = opx::presetValues (idx); tracker.markChanges (snapshot(), nv); for (size_t i = 0; i < nv.size(); ++i) v[i].store (nv[i]); program = idx; ++version; }
    void setValue (int i, float x) { v[(size_t) i].store (x); ++version; }
};

struct Routing   // posicoes de canal comecam em 0 (0 = canais 1-2, 2 = canais 3-4 ...)
{
    std::atomic<int> in1 { 0 }, in2 { 2 }, srcA { 0 }, srcB { 3 }, out1Src { 0 }, out2Src { 2 }, out1Ch { 0 }, out2Ch { 2 };
    // srcA: 0 entrada 1, 1 entrada 2, 2 arquivo | srcB: igual + 3 = mesma fonte da cadeia A
    // saidas: 0 HD1, 1 audio FM (cadeia A), 2 HD2, 3 MPX (cadeia A), 4 entrada seca, 5 silencio
};

class AppCore : public juce::AudioIODeviceCallback
{
public:
    AppCore();
    ~AppCore() override;
    void start();                       // abre o dispositivo salvo (ou o padrao) e liga o processamento
    void shutdown();
    void saveSettings();
    void loadSettings();

    juce::AudioDeviceManager deviceManager;
    ChainState chanA, chanB;
    Routing routing;
    opx::Chain chainA, chainB;
    std::unique_ptr<StreamWorker> stream[2]; StreamSettings streamSettings[2]; std::atomic<int> streamSource[2] { 0, 1 };
    void applyStream (int i);           // envia as configuracoes ao worker

    opx::ChainExtras extras (int chain) const { const juce::SpinLock::ScopedLockType l (exLock); return chain == 0 ? exA : exB; }
    void setExtras (int chain, const opx::ChainExtras& x) { { const juce::SpinLock::ScopedLockType l (exLock); (chain == 0 ? exA : exB) = x; } ++exVersion; }
    opx::RdsConfig rdsConfig() const { return rdsCfg; }
    void setRds (const opx::RdsConfig& c) { rdsCfg = c; chainA.rds.setConfig (c); }

    // arquivo de teste
    bool openFile (const juce::File& f); void playFile (bool play); bool filePlaying() const { return transport.isPlaying(); } void setFileLoop (bool l) { loopFile = l; if (readerSource) readerSource->setLooping (l); }
    juce::String fileName() const { return currentFile.getFileName(); }

    // medidores (picos lineares, 0..1)
    std::atomic<float> pkIn1[2] { 0, 0 }, pkIn2[2] { 0, 0 }, pkHd1[2] { 0, 0 }, pkHd2[2] { 0, 0 }; std::atomic<float> pkMpx { 0 };
    std::atomic<double> sampleRate { 48000.0 }; std::atomic<int> blockSize { 0 }, numIn { 0 }, numOut { 0 };

    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext (const float* const* in, int numInCh, float* const* out, int numOutCh, int n, const juce::AudioIODeviceCallbackContext&) override;

private:
    void processChunk (const float* const* in, int nIn, float* const* out, int nOut, int off, int m);
    mutable juce::SpinLock exLock; opx::ChainExtras exA, exB, exCacheA, exCacheB; std::atomic<int> exVersion { 0 }; int exSeen = -1;
    opx::RdsConfig rdsCfg;
    opx::Params paramsA, paramsB; int verA = -1, verB = -1; std::vector<float> snap;
    std::vector<float> zeros; juce::AudioBuffer<float> fileBuf; int maxBlock = 4096; bool prepared = false;
    juce::AudioFormatManager formats; juce::AudioTransportSource transport; std::unique_ptr<juce::AudioFormatReaderSource> readerSource; juce::File currentFile; bool loopFile = false;
    juce::ApplicationProperties props;
};
