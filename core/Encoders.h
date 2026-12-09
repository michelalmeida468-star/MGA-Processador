// Interface dos codificadores de audio para streaming. MP3 (LAME) e AAC (FDK-AAC) entram quando as bibliotecas estao disponiveis;
// Ogg Vorbis e implementado no aplicativo com o JUCE. Os macros OPTIPCX_HAVE_LAME / OPTIPCX_HAVE_FDK sao definidos pelo CMake.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#if defined (OPTIPCX_HAVE_LAME)
 #include <lame/lame.h>
#endif
#if defined (OPTIPCX_HAVE_FDK)
 #include <fdk-aac/aacenc_lib.h>
#endif

namespace opx
{
enum Codec { kMp3 = 0, kAac = 1, kVorbis = 2 };

struct EncoderConfig { int codec = kMp3; int sampleRate = 44100; int bitrateKbps = 128; };

class IEncoder
{
public:
    virtual ~IEncoder() = default;
    virtual bool open (const EncoderConfig& cfg, std::string& error) = 0;
    virtual void encode (const float* l, const float* r, int n, std::vector<std::uint8_t>& out) = 0;   // acrescenta os bytes gerados em out
    virtual void flush (std::vector<std::uint8_t>& out) = 0;
    virtual const char* contentType() const = 0;
    virtual const char* name() const = 0;
};

#if defined (OPTIPCX_HAVE_LAME)
class LameEncoder : public IEncoder
{
public:
    ~LameEncoder() override { if (g) lame_close (g); }
    bool open (const EncoderConfig& c, std::string& err) override
    {
        g = lame_init(); if (! g) { err = "falha ao iniciar o LAME"; return false; }
        lame_set_in_samplerate (g, c.sampleRate); lame_set_out_samplerate (g, c.sampleRate); lame_set_num_channels (g, 2);
        lame_set_mode (g, JOINT_STEREO); lame_set_brate (g, c.bitrateKbps); lame_set_VBR (g, vbr_off); lame_set_quality (g, 2);
        if (lame_init_params (g) < 0) { err = "parametros invalidos para o LAME (taxa/bitrate)"; return false; }
        return true;
    }
    void encode (const float* l, const float* r, int n, std::vector<std::uint8_t>& out) override
    {
        buf.resize ((size_t) (1.25 * n + 7200));
        const int k = lame_encode_buffer_ieee_float (g, l, r, n, buf.data(), (int) buf.size());
        if (k > 0) out.insert (out.end(), buf.begin(), buf.begin() + k);
    }
    void flush (std::vector<std::uint8_t>& out) override { buf.resize (8192); const int k = lame_encode_flush (g, buf.data(), (int) buf.size()); if (k > 0) out.insert (out.end(), buf.begin(), buf.begin() + k); }
    const char* contentType() const override { return "audio/mpeg"; }
    const char* name() const override { return "MP3 (LAME)"; }
private:
    lame_t g = nullptr; std::vector<std::uint8_t> buf;
};
#endif

#if defined (OPTIPCX_HAVE_FDK)
class FdkAacEncoder : public IEncoder
{
public:
    ~FdkAacEncoder() override { if (h) aacEncClose (&h); }
    bool open (const EncoderConfig& c, std::string& err) override
    {
        if (aacEncOpen (&h, 0, 2) != AACENC_OK) { err = "falha ao abrir o FDK-AAC"; return false; }
        const int aot = c.bitrateKbps <= 48 ? 29 : (c.bitrateKbps <= 96 ? 5 : 2);   // HE-AAC v2, HE-AAC ou AAC-LC conforme o bitrate
        if (aacEncoder_SetParam (h, AACENC_AOT, (UINT) aot) != AACENC_OK || aacEncoder_SetParam (h, AACENC_SAMPLERATE, (UINT) c.sampleRate) != AACENC_OK ||
            aacEncoder_SetParam (h, AACENC_CHANNELMODE, 2) != AACENC_OK || aacEncoder_SetParam (h, AACENC_BITRATE, (UINT) (c.bitrateKbps * 1000)) != AACENC_OK ||
            aacEncoder_SetParam (h, AACENC_TRANSMUX, 2) != AACENC_OK || aacEncoder_SetParam (h, AACENC_AFTERBURNER, 1) != AACENC_OK)
        { err = "parametros AAC recusados (bitrate/taxa incompativeis)"; return false; }
        if (aacEncEncode (h, nullptr, nullptr, nullptr, nullptr) != AACENC_OK) { err = "falha ao inicializar o FDK-AAC"; return false; }
        AACENC_InfoStruct info {}; if (aacEncInfo (h, &info) != AACENC_OK) { err = "falha ao ler informacoes do FDK-AAC"; return false; }
        frame = (int) info.frameLength * 2; pcm.clear(); return true;
    }
    void encode (const float* l, const float* r, int n, std::vector<std::uint8_t>& out) override
    {
        for (int i = 0; i < n; ++i) { pcm.push_back (toS16 (l[i])); pcm.push_back (toS16 (r[i])); }
        while ((int) pcm.size() >= frame) { run (pcm.data(), frame, out); pcm.erase (pcm.begin(), pcm.begin() + frame); }
    }
    void flush (std::vector<std::uint8_t>& out) override
    {
        if (! pcm.empty()) { pcm.resize ((size_t) frame, 0); run (pcm.data(), frame, out); pcm.clear(); }
        for (int k = 0; k < 8; ++k) if (! run (nullptr, -1, out)) break;
    }
    const char* contentType() const override { return "audio/aac"; }
    const char* name() const override { return "AAC (FDK-AAC)"; }
private:
    HANDLE_AACENCODER h = nullptr; int frame = 2048; std::vector<INT_PCM> pcm;
    static INT_PCM toS16 (float v) { const float s = v * 32767.0f; return (INT_PCM) (s > 32767.0f ? 32767 : (s < -32768.0f ? -32768 : s)); }
    bool run (INT_PCM* data, int nSamples, std::vector<std::uint8_t>& out)
    {
        std::uint8_t ob[8192]; void* ip[1] { data }; void* op[1] { ob };
        INT iid = IN_AUDIO_DATA, isz = nSamples > 0 ? nSamples * 2 : 0, iel = 2, oid = OUT_BITSTREAM_DATA, osz = (INT) sizeof ob, oel = 1;
        AACENC_BufDesc ib {}, obd {}; ib.numBufs = nSamples >= 0 ? 1 : 0; ib.bufs = ip; ib.bufferIdentifiers = &iid; ib.bufSizes = &isz; ib.bufElSizes = &iel;
        obd.numBufs = 1; obd.bufs = op; obd.bufferIdentifiers = &oid; obd.bufSizes = &osz; obd.bufElSizes = &oel;
        AACENC_InArgs ia {}; ia.numInSamples = nSamples; AACENC_OutArgs oa {};
        const AACENC_ERROR e = aacEncEncode (h, nSamples >= 0 ? &ib : nullptr, &obd, &ia, &oa);
        if (e == AACENC_ENCODE_EOF) return false;
        if (e == AACENC_OK && oa.numOutBytes > 0) out.insert (out.end(), ob, ob + oa.numOutBytes);
        return e == AACENC_OK;
    }
};
#endif

// MP3 e AAC aqui; Vorbis e criado pelo aplicativo (JUCE). Devolve nullptr se o codec nao foi compilado.
inline std::unique_ptr<IEncoder> makeCoreEncoder (int codec)
{
#if defined (OPTIPCX_HAVE_LAME)
    if (codec == kMp3) return std::unique_ptr<IEncoder> (new LameEncoder());
#endif
#if defined (OPTIPCX_HAVE_FDK)
    if (codec == kAac) return std::unique_ptr<IEncoder> (new FdkAacEncoder());
#endif
    (void) codec; return nullptr;
}
inline bool coreCodecAvailable (int codec)
{
#if defined (OPTIPCX_HAVE_LAME)
    if (codec == kMp3) return true;
#endif
#if defined (OPTIPCX_HAVE_FDK)
    if (codec == kAac) return true;
#endif
    (void) codec; return false;
}
}
