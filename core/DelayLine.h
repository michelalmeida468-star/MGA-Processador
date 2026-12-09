// Atraso de diversidade (ate ~12 s) com troca suave (crossfade de 30 ms) ao mudar o valor.
#pragma once
#include <algorithm>
#include <vector>

namespace opx
{
class DelayLine
{
public:
    void prepare (double fs, double maxSeconds)
    {
        size = (int) (maxSeconds * fs) + 4; buf[0].assign ((size_t) size, 0.0f); buf[1].assign ((size_t) size, 0.0f);
        w = 0; cur = tgt = 0; fadePos = fadeLen = 0; xfN = std::max (1, (int) (0.03 * fs));
    }
    void setDelaySamples (int n)
    {
        n = std::max (0, std::min (n, size - 4));
        if (n == tgt) return;
        from = cur; tgt = n; fadePos = 0; fadeLen = xfN;   // cur = valor corrente durante o fade
        if (cur == tgt) fadeLen = 0;
    }
    int delaySamples() const { return tgt; }
    inline void process (float& l, float& r)
    {
        buf[0][(size_t) w] = l; buf[1][(size_t) w] = r;
        if (fadeLen > 0)
        {
            const float t = (float) fadePos / (float) fadeLen;
            const int a = from, b = tgt;
            l = (1.0f - t) * read (0, a) + t * read (0, b); r = (1.0f - t) * read (1, a) + t * read (1, b);
            if (++fadePos >= fadeLen) { fadeLen = 0; cur = tgt; }
        }
        else if (cur > 0) { l = read (0, cur); r = read (1, cur); }
        if (++w >= size) w = 0;
    }
private:
    inline float read (int c, int d) const { int i = w - d; if (i < 0) i += size; return buf[c][(size_t) i]; }
    std::vector<float> buf[2]; int size = 8, w = 0, cur = 0, tgt = 0, from = 0, fadePos = 0, fadeLen = 0, xfN = 1;
};
}
