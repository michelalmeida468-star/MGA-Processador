// Encoder + envio para o servidor (Icecast / SHOUTcast), em thread propria, com reconexao automatica.
#pragma once
#include <atomic>
#include <memory>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include "../core/Encoders.h"
#include "../core/Resampler.h"
#include "../core/StreamProto.h"

struct StreamSettings
{
    bool enabled = false;
    int source = 0;                    // 0 = HD1 (cadeia A), 1 = HD2 (cadeia B), 2 = audio FM da cadeia A (pre-enfatizado)
    int codec = opx::kMp3;             // 0 MP3, 1 AAC, 2 Vorbis
    int bitrate = 128, sampleRate = 44100;
    opx::StreamConfig net;
    bool record = false; juce::String recordPath;
};

class StreamWorker : public juce::Thread
{
public:
    explicit StreamWorker (int index);
    ~StreamWorker() override;

    void configure (const StreamSettings& s, double deviceRate);   // thread da interface
    void connect();                                                 // inicia (e mantem) a transmissao
    void disconnect();
    bool wantsAudio() const { return wantRun.load(); }
    void pushAudio (const float* l, const float* r, int n);         // thread de audio (sem alocacao)
    juce::String statusText() const;
    int state() const { return stateValue.load(); }                 // 0 desligado, 1 conectando, 2 no ar, 3 erro
    std::atomic<long long> bytesSent { 0 };
    std::atomic<int> overruns { 0 };
    static bool codecAvailable (int codec);

private:
    void run() override;
    bool runSession();
    void setStatus (const juce::String& s, int st);
    std::unique_ptr<opx::IEncoder> makeEncoder (int codec);

    int idx; juce::CriticalSection lock; StreamSettings cfg; double devRate = 48000.0;
    std::atomic<bool> wantRun { false }; std::atomic<int> stateValue { 0 }; juce::String status = "Desligado";
    static constexpr int kFifo = 1 << 18; juce::AbstractFifo fifo { kFifo }; std::vector<float> fl, fr;
    long long startedMs = 0;
};
