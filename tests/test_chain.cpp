#include "../core/Chain.h"
#include "../core/StreamProto.h"
#include "../core/Encoders.h"
#include <cstdio>
#include <random>
using namespace opx;
static int fails = 0;
#define CHECK(cond, ...) do { if (cond) printf("  ok   "); else { printf("  FALHA "); ++fails; } printf(__VA_ARGS__); printf("\n"); } while (0)

static void music (std::vector<float>& L, std::vector<float>& R, long start, int n, int fs, std::mt19937& g)
{
    std::uniform_real_distribution<float> u (-1, 1);
    for (int k = 0; k < n; ++k) { const float t = (float) (start + k) / fs; const float lvl = 0.45f + 0.3f * std::sin (6.28f * 0.4f * t);
        const float s = lvl * (0.5f * std::sin (6.2832f * 90 * t) + 0.3f * std::sin (6.2832f * 900 * t) + 0.15f * std::sin (6.2832f * 4500 * t) + 0.12f * u (g) * 0.5f);
        L[(size_t) k] = s; R[(size_t) k] = 0.8f * s + 0.1f * std::sin (6.2832f * 3000 * t); }
}

int main()
{
    printf("== Protocolos de streaming ==\n");
    { StreamConfig c; c.password = "hackme"; c.mount = "radio.mp3"; c.host = "meu.servidor.com"; c.port = 8000; c.name = "Minha Radio"; c.isPublic = true;
      CHECK (base64 ("source:hackme") == "c291cmNlOmhhY2ttZQ==", "base64(source:hackme) = %s", base64 ("source:hackme").c_str());
      const std::string h = handshake (c);
      CHECK (h.rfind ("PUT /radio.mp3 HTTP/1.1\r\n", 0) == 0 && h.find ("Authorization: Basic c291cmNlOmhhY2ttZQ==") != std::string::npos && h.find ("ice-public: 1") != std::string::npos && h.find ("Expect: 100-continue") != std::string::npos && h.substr (h.size() - 4) == "\r\n\r\n", "Icecast 2 (PUT): cabecalhos corretos");
      c.server = 1; CHECK (handshake (c).rfind ("SOURCE /radio.mp3 HTTP/1.0\r\n", 0) == 0, "Icecast legado: SOURCE");
      c.server = 2; CHECK (handshake (c) == "hackme\r\n" && connectPort (c) == 8001, "SHOUTcast v1: senha + porta %d", connectPort (c));
      CHECK (shoutcastHeaders (c).find ("icy-name:Minha Radio") == 0 && shoutcastHeaders (c).find ("icy-pub:1") != std::string::npos, "SHOUTcast: cabecalhos ICY");
      CHECK (handshakeAccepted ("HTTP/1.1 200 OK\r\n", 0) && handshakeAccepted ("HTTP/1.1 100 Continue\r\n", 0) && ! handshakeAccepted ("HTTP/1.0 401 Unauthorized", 0) && handshakeAccepted ("OK2\r\nicy-caps:11", 2), "aceite/recusa do handshake");
      CHECK (describeRejection ("HTTP/1.0 401 Authorization Required").find ("401") != std::string::npos, "mensagem de erro: %s", describeRejection ("HTTP/1.0 403 Forbidden").c_str());
      c.server = 0; CHECK (metadataPath (c, "Artista - Musica") == "/admin/metadata?mount=%2Fradio.mp3&mode=updinfo&song=Artista%20-%20Musica", "metadados: %s", metadataPath (c, "Artista - Musica").c_str()); }

    printf("== Codecs compilados neste teste ==\n");
    CHECK (true, "MP3 (LAME): %s | AAC (FDK): %s (na compilacao do instalador as bibliotecas sao ligadas pelo vcpkg)", coreCodecAvailable (kMp3) ? "sim" : "nao", coreCodecAvailable (kAac) ? "sim" : "nao");

    for (double fs : { 48000.0, 192000.0 })
    {
        printf("== Cadeia FM/HD1 a %.0f Hz ==\n", fs);
        std::mt19937 g (1); int loud = 0; for (size_t i = 0; i < presets().size(); ++i) if (presets()[i].name == "Loud Hot + Bass") loud = (int) i;
        auto v = presetValues (loud); v[(size_t) paramIndex ("lat_mode")] = 1; const Params p = buildParams (v, true);
        ChainExtras x; x.fmEnabled = true; x.mpxOn = true; x.rdsOn = true; x.divHdMs = 100; x.divFmMs = 250;
        Chain c; c.rds.setConfig ([] { RdsConfig r; r.ps = "TESTE"; r.rt = "Ola"; return r; }()); c.prepare (fs, 512, p, x);
        std::vector<float> L (512), R (512); float peakHd = 0, peakFm = 0, peakMpx = 0; long done = 0; const long total = (long) (fs * 6);
        while (done < total) { music (L, R, done, 512, (int) fs, g); c.setParams (p, x); c.process (L.data(), R.data(), 512); done += 512;
            if (done > fs * 3) for (int i = 0; i < 512; ++i) { peakHd = std::max (peakHd, std::max (std::fabs (c.hdL[(size_t) i]), std::fabs (c.hdR[(size_t) i]))); peakFm = std::max (peakFm, std::max (std::fabs (c.fmL[(size_t) i]), std::fabs (c.fmR[(size_t) i]))); peakMpx = std::max (peakMpx, std::fabs (c.mpx[(size_t) i])); } }
        CHECK (peakHd <= dbToLin (-1.0f) + 0.002f && peakHd > 0.5f, "via HD (preset Loud Hot + Bass): pico %.3f, encosta no teto de -1 dBFS (%.3f) sem passar", peakHd, dbToLin (-1.0f));
        CHECK (peakFm <= dbToLin (-0.3f) + 0.002f && peakFm > 0.5f, "via FM (pre-enfase + limitador): pico %.3f, teto %.3f", peakFm, dbToLin (-0.3f));
        if (fs >= 120000) CHECK (peakMpx > 0.7f && peakMpx < 1.03f, "MPX: pico %.3f (100%% = 1.000), BS.412 = %+.1f dBr", peakMpx, c.bs412Dbr.load());
        else CHECK (peakMpx == 0.0f, "a %.0f Hz o MPX fica desligado (precisa de >= 128 kHz); via FM de audio funciona", fs);
        printf("       latencias: HD %d amostras (%.2f ms), FM %d amostras (%.2f ms); atraso de diversidade HD 100 ms, FM 250 ms\n", c.latencyHdSamples(), 1000.0 * c.latencyHdSamples() / fs, c.latencyFmSamples(), 1000.0 * c.latencyFmSamples() / fs);
    }

    printf("== Cadeia HD2 independente (parametros diferentes) ==\n");
    { const double fs = 48000.0; auto va = presetValues (1), vb = presetValues (13); Chain a, b; ChainExtras x; a.prepare (fs, 512, buildParams (va, true), x); b.prepare (fs, 512, buildParams (vb, true), x);
      std::mt19937 g (2); std::vector<float> L (512), R (512); double ea = 0, eb = 0; long done = 0;
      while (done < (long) (fs * 5)) { music (L, R, done, 512, (int) fs, g); a.process (L.data(), R.data(), 512); b.process (L.data(), R.data(), 512); done += 512;
          if (done > fs * 2) for (int i = 0; i < 512; ++i) { ea += (double) a.hdL[(size_t) i] * a.hdL[(size_t) i]; eb += (double) b.hdL[(size_t) i] * b.hdL[(size_t) i]; } }
      CHECK (std::fabs (10 * std::log10 (ea / eb)) > 0.5, "mesma fonte, presets '%s' e '%s' -> niveis diferentes (%.1f dB)", presets()[1].name.c_str(), presets()[13].name.c_str(), 10 * std::log10 (ea / eb)); }

    printf("\n%s (%d falhas)\n", fails ? "FALHOU" : "TUDO OK", fails);
    return fails;
}
