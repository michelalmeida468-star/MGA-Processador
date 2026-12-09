// Reamostrador de sinc janelada (Blackman) para o encoder: converte do clock da placa de som para 44,1/48 kHz.
#pragma once
#include <cmath>
#include <vector>

namespace opx
{
class SincResampler
{
public:
    // ratio = taxaEntrada / taxaSaida
    void prepare (double inRate, double outRate)
    {
        ratio = inRate / outRate; fc = std::min (1.0, outRate / inRate) * 0.97;
        halfTaps = (int) std::ceil (12.0 / fc);
        table.resize ((size_t) (kHalf * kRes + 2));
        for (int i = 0; i < (int) table.size(); ++i)
        {
            const double x = (double) i / kRes;                         // distancia em amostras de entrada * fc
            const double s = std::fabs (x) < 1e-9 ? 1.0 : std::sin (3.14159265358979 * x) / (3.14159265358979 * x);
            const double u = x / kHalf, w = u >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos (3.14159265358979 * u) + 0.08 * std::cos (2.0 * 3.14159265358979 * u);
            table[(size_t) i] = (float) (s * w);
        }
        buf.assign ((size_t) halfTaps * 2, 0.0f); pos = (double) halfTaps; reset();
    }
    void reset() { buf.assign ((size_t) halfTaps * 2, 0.0f); pos = (double) halfTaps; }
    // processa um bloco; devolve o numero de amostras escritas em out (que deve ter folga: nIn/ratio + 8)
    int process (const float* in, int nIn, float* out)
    {
        buf.insert (buf.end(), in, in + nIn);
        int nOut = 0;
        while (pos + halfTaps + 1 < (double) buf.size())
        {
            const int c = (int) std::floor (pos); const double frac = pos - c; double acc = 0;
            for (int k = -halfTaps; k <= halfTaps + 1; ++k)
            {
                const double x = std::fabs (((double) (c + k) - pos) * fc) * kRes; const int ix = (int) x; const double f = x - ix;
                if (ix + 1 >= (int) table.size()) continue;
                acc += (double) buf[(size_t) (c + k)] * (table[(size_t) ix] * (1.0 - f) + table[(size_t) ix + 1] * f);
            }
            (void) frac; out[nOut++] = (float) (acc * fc); pos += ratio;
        }
        const int drop = std::max (0, (int) std::floor (pos) - halfTaps);   // mantem so o historico necessario
        if (drop > 0) { buf.erase (buf.begin(), buf.begin() + drop); pos -= drop; }
        return nOut;
    }
    double getRatio() const { return ratio; }
private:
    static constexpr int kRes = 512, kHalf = 12;
    double ratio = 1.0, fc = 1.0, pos = 0; int halfTaps = 12; std::vector<float> table, buf;
};
}
