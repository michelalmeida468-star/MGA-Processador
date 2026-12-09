// Gerador RDS (EN 50067): grupos 0A (PS, TP, TA, M/S, DI) e 2A (RadioText), CRC com palavras de offset, codificacao
// diferencial, bifasico e filtro cosseno-elevado (roll-off 100%). O relogio de simbolos e derivado da fase do piloto de 19 kHz.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace opx
{
struct RdsConfig
{
    std::uint16_t pi = 0x1234; int pty = 0; bool tp = false, ta = false, music = true, stereo = true, compressed = false, artificialHead = false, dynPty = false;
    std::string ps = "OPTIPCX";          // PS estatico (8 caracteres)
    bool scrollPs = false; std::string psScroll; int scrollMs = 1500;   // PS dinamico: rola o texto de 8 em 8 caracteres... 1 caractere por passo
    std::string rt;                      // RadioText (ate 64 caracteres)
};

inline std::uint16_t rdsCheck (std::uint16_t info, std::uint16_t offset)   // 10 bits: resto de info*x^10 / g(x), somado ao offset
{
    std::uint32_t v = (std::uint32_t) info << 10;
    for (int i = 25; i >= 10; --i) if (v & (1u << i)) v ^= (0x5B9u << (i - 10));   // g(x) = x^10+x^8+x^7+x^5+x^4+x^3+1
    return (std::uint16_t) ((v & 0x3FF) ^ offset);
}
constexpr std::uint16_t kOffA = 0x0FC, kOffB = 0x198, kOffC = 0x168, kOffCp = 0x350, kOffD = 0x1B4;

class RdsEncoder
{
public:
    void setConfig (const RdsConfig& c) { std::lock_guard<std::mutex> lk (m); pending = c; dirty.store (true); }

    int nextBit()
    {
        if (bitq.empty()) { applyPending(); buildGroup(); }
        const int b = bitq.front(); bitq.pop_front(); ++bits; return b;
    }
    double seconds() const { return (double) bits / 1187.5; }

private:
    RdsConfig cfg, pending; std::mutex m; std::atomic<bool> dirty { true };
    std::deque<std::uint8_t> bitq; long long bits = 0; int slot = 0, psSeg = 0, rtSeg = 0; bool rtAB = false; std::string lastRt; int scrollPos = 0; double lastScroll = 0;

    void applyPending() { if (dirty.load()) { std::unique_lock<std::mutex> lk (m, std::try_to_lock); if (lk.owns_lock()) { cfg = pending; dirty.store (false); } } }
    static char fold (char c) { return (c >= 0x20 && c < 0x7F) ? c : '?'; }
    std::string psText()
    {
        std::string p;
        if (cfg.scrollPs && ! cfg.psScroll.empty())
        {
            const std::string s = std::string (8, ' ') + cfg.psScroll + std::string (8, ' ');
            if (seconds() - lastScroll >= cfg.scrollMs / 1000.0) { lastScroll = seconds(); scrollPos = (scrollPos + 1) % (int) (s.size() - 7); }
            p = s.substr ((size_t) scrollPos, 8);
        }
        else p = cfg.ps;
        p.resize (8, ' '); for (auto& c : p) c = fold (c); return p;
    }
    void pushBlock (std::uint16_t info, std::uint16_t offset)
    {
        const std::uint16_t chk = rdsCheck (info, offset);
        for (int i = 15; i >= 0; --i) bitq.push_back ((std::uint8_t) ((info >> i) & 1));
        for (int i = 9; i >= 0; --i) bitq.push_back ((std::uint8_t) ((chk >> i) & 1));
    }
    void buildGroup()
    {
        const bool wantPs = (slot % 2 == 0); ++slot;
        const std::uint16_t common = (std::uint16_t) (((cfg.tp ? 1 : 0) << 10) | ((cfg.pty & 31) << 5));
        if (wantPs || cfg.rt.empty())
        {
            const std::string ps = psText(); const int seg = psSeg; psSeg = (psSeg + 1) & 3;
            const int di = seg == 0 ? cfg.dynPty : (seg == 1 ? cfg.compressed : (seg == 2 ? cfg.artificialHead : cfg.stereo));
            const std::uint16_t b = (std::uint16_t) ((0u << 12) | common | ((cfg.ta ? 1 : 0) << 4) | ((cfg.music ? 1 : 0) << 3) | ((di ? 1 : 0) << 2) | seg);
            pushBlock (cfg.pi, kOffA); pushBlock (b, kOffB); pushBlock (0xCDCD, kOffC);
            pushBlock ((std::uint16_t) (((unsigned char) ps[(size_t) seg * 2] << 8) | (unsigned char) ps[(size_t) seg * 2 + 1]), kOffD);
        }
        else
        {
            if (cfg.rt != lastRt) { lastRt = cfg.rt; rtAB = ! rtAB; rtSeg = 0; }
            std::string t = cfg.rt.substr (0, 64); for (auto& c : t) c = fold (c);
            if (t.size() < 64) t.push_back ('\r');
            const int segs = (int) ((t.size() + 3) / 4); t.resize ((size_t) segs * 4, ' ');
            const int seg = rtSeg % segs; rtSeg = (rtSeg + 1) % segs;
            const std::uint16_t b = (std::uint16_t) ((2u << 12) | common | ((rtAB ? 1 : 0) << 4) | seg);
            pushBlock (cfg.pi, kOffA); pushBlock (b, kOffB);
            pushBlock ((std::uint16_t) (((unsigned char) t[(size_t) seg * 4] << 8) | (unsigned char) t[(size_t) seg * 4 + 1]), kOffC);
            pushBlock ((std::uint16_t) (((unsigned char) t[(size_t) seg * 4 + 2] << 8) | (unsigned char) t[(size_t) seg * 4 + 3]), kOffD);
        }
    }
};

class RdsModulator   // banda base do RDS em funcao da posicao u (em meios-simbolos = ciclos de piloto / 8)
{
public:
    explicit RdsModulator (RdsEncoder& e) : enc (e) { buildTable(); }
    float baseband (double u)
    {
        const long long k = (long long) std::floor (u); ensure (k + 6);
        float acc = 0;
        for (long long j = k - 4; j <= k + 5; ++j)
        {
            const double x = std::fabs (u - (double) j); const double fx = x * kRes; const int ix = (int) fx;
            if (ix + 1 >= (int) table.size()) continue;
            const float p = table[(size_t) ix] + (float) (fx - ix) * (table[(size_t) ix + 1] - table[(size_t) ix]);
            acc += (float) sym (j) * p;
        }
        trim (k - 8);
        return acc;
    }
private:
    static constexpr int kRes = 128;
    RdsEncoder& enc; std::vector<float> table; std::deque<std::int8_t> symq; long long base = 0; std::uint8_t lastDiff = 0;
    void buildTable()
    {
        table.resize ((size_t) (6 * kRes + 2));
        for (size_t i = 0; i < table.size(); ++i)
        {
            const double x = (double) i / kRes, den = 1.0 - 4.0 * x * x;
            const double sinc = x < 1e-9 ? 1.0 : std::sin (3.14159265358979 * x) / (3.14159265358979 * x);
            table[i] = (float) (std::fabs (den) < 1e-6 ? 0.5 : sinc * std::cos (3.14159265358979 * x) / den);   // cosseno elevado, roll-off 100%
        }
    }
    void ensure (long long idx) { while (base + (long long) symq.size() <= idx) { const int bit = enc.nextBit(); const std::uint8_t d = (std::uint8_t) (bit ^ lastDiff); lastDiff = d; symq.push_back (d ? 1 : -1); symq.push_back (d ? -1 : 1); } }
    std::int8_t sym (long long j) const { return (j < base || j >= base + (long long) symq.size()) ? 0 : symq[(size_t) (j - base)]; }
    void trim (long long keepFrom) { while (base < keepFrom && ! symq.empty()) { symq.pop_front(); ++base; } }
};
}
