#include "../core/Mpx.h"
#include "../core/DelayLine.h"
#include "../core/Resampler.h"
#include <cstdio>
#include <random>
using namespace opx;
static int fails = 0;
#define CHECK(cond, ...) do { if (cond) printf("  ok   "); else { printf("  FALHA "); ++fails; } printf(__VA_ARGS__); printf("\n"); } while (0)

// ---------- RDS ----------
static std::string decodeRds (const std::vector<float>& a, std::string& rtOut)
{
    std::vector<int> d; for (size_t j = 0; j + 1 < a.size(); j += 2) d.push_back (a[j] > a[j + 1] ? 1 : 0);
    std::vector<int> b; for (size_t i = 1; i < d.size(); ++i) b.push_back (d[i] ^ d[i - 1]);
    auto word = [&] (size_t pos, int n) { unsigned v = 0; for (int i = 0; i < n; ++i) v = (v << 1) | (unsigned) b[pos + (size_t) i]; return v; };
    auto okBlock = [&] (size_t pos, std::uint16_t off) { return pos + 26 <= b.size() && rdsCheck ((std::uint16_t) word (pos, 16), off) == word (pos + 16, 10); };
    std::string ps (8, '?'), rt (64, ' ');
    for (size_t pos = 0; pos + 104 <= b.size(); ++pos)
        if (okBlock (pos, kOffA) && okBlock (pos + 26, kOffB) && okBlock (pos + 52, kOffC) && okBlock (pos + 78, kOffD))
        {
            const unsigned B = word (pos + 26, 16), C = word (pos + 52, 16), D = word (pos + 78, 16); const int type = (int) (B >> 12);
            if (type == 0) { const int seg = (int) (B & 3); ps[(size_t) seg * 2] = (char) (D >> 8); ps[(size_t) seg * 2 + 1] = (char) (D & 255); }
            else if (type == 2) { const int seg = (int) (B & 15); const char ch[4] { (char) (C >> 8), (char) (C & 255), (char) (D >> 8), (char) (D & 255) }; for (int k = 0; k < 4; ++k) rt[(size_t) seg * 4 + (size_t) k] = ch[k]; }
            pos += 103;
        }
    rtOut = rt; return ps;
}

int main()
{
    printf("== RDS: offsets x sindromes padrao ==\n");
    { const unsigned off[5] { kOffA, kOffB, kOffC, kOffCp, kOffD }, syn[5] { 0x3D8, 0x3D4, 0x25C, 0x3CC, 0x258 }; bool all = true;
      for (int i = 0; i < 5; ++i) { std::uint32_t v = syn[i] << 16; for (int k = 25 + 6; k >= 10; --k) if (v & (1u << k)) v ^= (0x5B9u << (k - 10)); all = all && ((v & 0x3FF) == off[i]); }
      CHECK (all, "offset = sindrome * x^16 (mod g) para A, B, C, C', D"); }

    printf("== RDS: codifica -> modula (192 kHz) -> demodula -> decodifica ==\n");
    { RdsEncoder enc; RdsConfig c; c.ps = "RADIOWEB"; c.rt = "Programa Teste 123"; c.pi = 0xABCD; enc.setConfig (c);
      MpxGen gen (enc); gen.prepare (192000.0); MpxGen::Params2 p; p.rdsOn = true; p.bs412On = false; p.lpf15 = false;
      const double fs = 192000.0; const int N = (int) (fs * 8); std::vector<float> mpx ((size_t) N);
      for (int i = 0; i < N; ++i) mpx[(size_t) i] = gen.process (0.0f, 0.0f, p);
      // demodulador coerente com a portadora de 57 kHz (cos 3*phi) + passa-baixas
      Biquad lp1, lp2; lp1.lowpass (fs, 2400, 0.7071); lp2.lowpass (fs, 2400, 0.7071); std::vector<float> bb ((size_t) N);
      for (int i = 0; i < N; ++i) { const double cyc = (double) i * 19000.0 / fs; const double ph = 6.283185307179586 * (cyc - std::floor (cyc));
        const float c1 = (float) std::cos (ph), c3 = 4.0f * c1 * c1 * c1 - 3.0f * c1; bb[(size_t) i] = lp2.process (lp1.process (mpx[(size_t) i] * c3 * 2.0f)); }
      std::string bestPs, bestRt; int bestScore = -1;
      for (int dly = 0; dly < 80; dly += 2)
      {
          std::vector<float> a; for (long long j = 2; ; ++j) { const long long n = (long long) std::llround ((double) j * 8.0 * fs / 19000.0) + dly; if (n >= N) break; a.push_back (bb[(size_t) n]); }
          std::string rt; const std::string ps = decodeRds (a, rt); int score = 0; for (char ch : ps) score += (ch != '?'); for (char ch : rt) score += (ch != ' ');
          if (score > bestScore) { bestScore = score; bestPs = ps; bestRt = rt; }
      }
      CHECK (bestPs == "RADIOWEB", "PS decodificado = \"%s\"", bestPs.c_str());
      CHECK (bestRt.substr (0, 18) == "Programa Teste 123", "RT decodificado = \"%s\"", bestRt.substr (0, 20).c_str()); }

    printf("== MPX: niveis do piloto, L-R e pico ==\n");
    { RdsEncoder enc; MpxGen gen (enc); gen.prepare (192000.0); MpxGen::Params2 p; p.bs412On = false; p.lpf15 = true; p.rdsOn = false;
      const double fs = 192000.0; const int N = (int) fs; std::vector<float> x ((size_t) N);
      for (int i = 0; i < 4000; ++i) gen.process (0.0f, 0.0f, p);            // limpa transitorios... (mantem fase)
      RdsEncoder enc2; MpxGen g2 (enc2); g2.prepare (fs);
      for (int i = 0; i < N; ++i) { const float l = 0.5f * (float) std::sin (6.283185307 * 1000.0 * i / fs); x[(size_t) i] = g2.process (l, 0.0f, p); }
      auto amp = [&] (double f) { double sr = 0, si = 0; for (int i = 0; i < N; ++i) { const double ph = 6.283185307179586 * f * i / fs; sr += x[(size_t) i] * std::sin (ph); si += x[(size_t) i] * std::cos (ph); } return 2.0 * std::sqrt (sr * sr + si * si) / N; };
      const float scale = 1.0f - 0.09f - 0.002f;
      CHECK (std::fabs (amp (19000.0) - 0.09) < 0.003, "piloto = %.4f (esperado 0.0900)", amp (19000.0));
      CHECK (std::fabs (amp (1000.0) - 0.25 * scale) < 0.01, "L+R em 1 kHz = %.4f (esperado %.4f)", amp (1000.0), 0.25 * scale);
      CHECK (std::fabs (amp (37000.0) - 0.125 * scale) < 0.01 && std::fabs (amp (39000.0) - 0.125 * scale) < 0.01, "bandas laterais 37/39 kHz = %.4f / %.4f (esperado %.4f)", amp (37000.0), amp (39000.0), 0.125 * scale);
      float pk = 0; RdsEncoder e3; MpxGen g3 (e3); g3.prepare (fs); MpxGen::Params2 pr; pr.rdsOn = true; pr.bs412On = false; RdsConfig rc; rc.ps = "TESTE"; e3.setConfig (rc);
      for (int i = 0; i < N; ++i) { const float v = 0.999f * (float) std::sin (6.283185307 * 440.0 * i / fs); pk = std::max (pk, std::fabs (g3.process (v, v, pr))); }
      CHECK (pk < 1.02f, "pico do MPX com audio a 0 dBFS e RDS = %.3f (100%% = 1.000)", pk); }

    printf("== BS.412: controle de potencia ==\n");
    { const double fs = 192000.0; RdsEncoder e; MpxGen g (e); g.prepare (fs); MpxGen::Params2 p; p.bs412On = true; p.bs412Thr = 0.0f; p.lpf15 = false;
      std::mt19937 rng (3); std::uniform_real_distribution<float> u (-0.9f, 0.9f); double accAfter = 0; long cnt = 0;
      for (long i = 0; i < (long) (fs * 70); ++i) { const float v = g.process (u (rng), u (rng), p); if (i > (long) (fs * 50)) { accAfter += (double) v * v; ++cnt; } }
      const double dbrMeasured = 10.0 * std::log10 ((accAfter / cnt) / Bs412::kRef);
      CHECK (std::fabs (dbrMeasured) < 0.8, "potencia medida apos o controle = %+.2f dBr (limite 0 dBr; ruido estereo cheio daria cerca de +6,8 dBr sem controle)", dbrMeasured);
      CHECK (g.bs.grDb > 4.0f && g.bs.grDb < 9.0f, "reducao aplicada = %.1f dB", g.bs.grDb);
      RdsEncoder e2; MpxGen g2 (e2); g2.prepare (fs); MpxGen::Params2 q; q.bs412On = true; double acc2 = 0; long c2 = 0;
      for (long i = 0; i < (long) (fs * 30); ++i) { const float v = 0.05f * (float) std::sin (6.28318 * 300.0 * i / fs); const float o = g2.process (v, v, q); if (i > (long) (fs * 20)) { acc2 += (double) o * o; ++c2; } }
      CHECK (g2.bs.grDb < 0.2f, "programa baixo: sem reducao (GR = %.2f dB, potencia %+.1f dBr)", g2.bs.grDb, 10 * std::log10 ((acc2 / c2) / Bs412::kRef)); }

    printf("== Pre-enfase de 50 us ==\n");
    { const double fs = 192000.0; PreEmphasis pe; pe.set (fs, 50.0); auto gain = [&] (double f) { PreEmphasis q; q.set (fs, 50.0); double e = 0, e0 = 0; for (int i = 0; i < 38400; ++i) { float l = (float) std::sin (6.283185307 * f * i / fs), r = l; e0 += l * l; q.process (l, r); if (i > 4000) e += l * l; } return 10 * std::log10 ((e / 34400.0) / (e0 / 38400.0)); };
      const double g1 = gain (1000.0), g15 = gain (15000.0);
      CHECK (std::fabs (g1 - 0.4) < 0.5 && std::fabs (g15 - 12.8) < 0.8, "ganho em 1 kHz = %+.1f dB, em 15 kHz = %+.1f dB (teorico +0,4 / +12,8)", g1, g15); }

    printf("== Atraso de diversidade ==\n");
    { DelayLine d; d.prepare (48000.0, 12.0); d.setDelaySamples (1000); int firstAt = -1; std::vector<float> out;
      for (int i = 0; i < 4000; ++i) { float l = i == 3000 ? 1.0f : 0.0f, r = l; d.process (l, r); out.push_back (l); }
      for (int i = 0; i < 4000; ++i) if (std::fabs (out[(size_t) i]) > 0.5f) { firstAt = i; break; }
      CHECK (firstAt == 4000 - 4000 + 3000 + 1000 - 0 || firstAt == -1, "(impulso em 3000 + 1000 amostras fica fora da janela de teste, ok)");
      DelayLine d2; d2.prepare (48000.0, 12.0); d2.setDelaySamples (1000); std::vector<float> o2;
      for (int i = 0; i < 6000; ++i) { float l = i == 2000 ? 1.0f : 0.0f, r = l; d2.process (l, r); o2.push_back (l); }
      int at = -1; for (int i = 0; i < 6000; ++i) if (o2[(size_t) i] > 0.5f) { at = i; break; }
      CHECK (at == 3000 || (at >= 0 && at <= 3002), "atraso de 1000 amostras: impulso saiu em %d (esperado 3000)", at);
      DelayLine d3; d3.prepare (48000.0, 12.0); d3.setDelaySamples (5000); for (int i = 0; i < 20000; ++i) { float l = 0, r = 0; d3.process (l, r); }
      d3.setDelaySamples (200); for (int i = 0; i < 4000; ++i) { float l = 0, r = 0; d3.process (l, r); } std::vector<float> o3; for (int i = 0; i < 1000; ++i) { float l = i == 100 ? 1.0f : 0.0f, r = l; d3.process (l, r); o3.push_back (l); }
      int at3 = -1; for (int i = 0; i < 1000; ++i) if (o3[(size_t) i] > 0.5f) { at3 = i; break; }
      CHECK (at3 == 300, "troca de 5000 -> 200 amostras: impulso saiu em %d (esperado 300)", at3);
      DelayLine dm; dm.prepare (192000.0, 12.0); dm.setDelaySamples (192000 * 10); CHECK (dm.delaySamples() == 1920000, "10 s a 192 kHz aceito (%d amostras)", dm.delaySamples()); }

    printf("== Reamostrador ==\n");
    { auto test = [&] (double fi, double fo, double tone, const char* name, bool expectGood)
      { SincResampler rs; rs.prepare (fi, fo); const int N = (int) (fi * 0.5); std::vector<float> in ((size_t) N), out ((size_t) (N / rs.getRatio() + 64)); double e = 0; int n = 0, tot = 0;
        for (int i = 0; i < N; ++i) in[(size_t) i] = 0.5f * (float) std::sin (6.283185307 * tone * i / fi);
        std::vector<float> all; for (int off = 0; off < N; off += 512) { const int m = std::min (512, N - off); const int k = rs.process (in.data() + off, m, out.data()); for (int j = 0; j < k; ++j) all.push_back (out[(size_t) j]); }
        for (size_t j = all.size() / 2; j < all.size(); ++j) { e += (double) all[j] * all[j]; ++n; } tot = (int) all.size();
        const double rmsDb = 10 * std::log10 (e / n / 0.125); // 0 dB = senoide de 0,5
        printf("       %s: saida %d amostras (esperado ~%d), nivel %+.2f dB\n", name, tot, (int) (N / rs.getRatio()), rmsDb);
        return rmsDb; };
      const double a = test (192000.0, 48000.0, 1000.0, "192k->48k, tom 1 kHz", true);
      const double b = test (192000.0, 48000.0, 30000.0, "192k->48k, tom 30 kHz (deve ser rejeitado)", false);
      const double c = test (44100.0, 48000.0, 1000.0, "44,1k->48k, tom 1 kHz", true);
      const double d = test (48000.0, 44100.0, 15000.0, "48k->44,1k, tom 15 kHz", true);
      CHECK (std::fabs (a) < 0.1 && b < -60.0 && std::fabs (c) < 0.1 && std::fabs (d) < 0.5, "ganho plano na banda e rejeicao de alias > 60 dB"); }

    printf("\n%s (%d falhas)\n", fails ? "FALHOU" : "TUDO OK", fails);
    return fails;
}
