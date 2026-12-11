#include "ParamTable.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
void require (bool ok, const char* message)
{
    if (! ok) { std::cerr << "FALHA: " << message << '\n'; std::exit (1); }
}
bool finiteBuffer (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}
}

int main()
{
    using namespace opx;
    const double rates[] { 44100.0, 48000.0, 96000.0 };
    const int blockSizes[] { 1, 64, 128, 512, 4096 };
    const auto& allPresets = presets();
    require (! allPresets.empty(), "lista de presets vazia");
    const auto& definitions = paramDefs();
    for (size_t preset = 0; preset < allPresets.size(); ++preset)
    {
        const auto values = presetValues ((int) preset);
        require (values.size() == definitions.size(), "quantidade de parametros inconsistente");
        for (size_t i = 0; i < definitions.size(); ++i)
        {
            require (std::isfinite (values[i]), "preset contem parametro nao finito");
            require (values[i] >= definitions[i].lo - 1.0e-4f && values[i] <= definitions[i].hi + 1.0e-4f,
                     "preset contem parametro fora dos limites");
        }
    }
    for (double fs : rates)
    {
        Engine engine;
        engine.prepare (fs);
        std::vector<float> left (4096), right (4096), scope (1024);
        for (size_t preset = 0; preset < allPresets.size(); ++preset)
        {
            const auto values = presetValues ((int) preset);
            engine.setParams (buildParams (values));
            for (int block : blockSizes)
            {
                int offset = 0;
                while (offset < block)
                {
                    const int n = std::min (block - offset, 4096);
                    for (int i = 0; i < n; ++i)
                    {
                        const double t = (double) (offset + i) / fs;
                        const float signal = (float) (0.18 * std::sin (2.0 * 3.141592653589793 * 440.0 * t)
                                                     + 0.04 * std::sin (2.0 * 3.141592653589793 * 997.0 * t));
                        left[(size_t) i] = signal;
                        right[(size_t) i] = signal * 0.93f;
                    }
                    engine.process (left.data(), right.data(), n);
                    require (finiteBuffer (left), "amostras L nao finitas");
                    require (finiteBuffer (right), "amostras R nao finitas");
                    offset += n;
                }
            }
        }
        engine.analyzer.snapshot (true, (int) scope.size(), scope.data());
        require (finiteBuffer (scope), "analisador retornou amostras nao finitas");
        require (std::isfinite (engine.meters.inPk.load()), "medidor de entrada nao finito");
        require (std::isfinite (engine.meters.outPk.load()), "medidor de saida nao finito");
        require (std::isfinite (engine.meters.limGr.load()), "medidor do limitador nao finito");
    }
    std::cout << "OK: " << allPresets.size() << " presets, 3 taxas de amostragem e 5 tamanhos de bloco.\n";
    return 0;
}
