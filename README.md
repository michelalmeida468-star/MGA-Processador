# MGA Processador

Plugin de processamento de áudio para radiodifusão e streaming, com formatos **VST3** e **VST2 (DLL)**. Projeto independente, em estágio experimental (v0.1).

> Não é afiliado à Orban e não contém código ou algoritmos proprietários da Orban. “Orban” e “OPTIMOD” são marcas de seus respectivos titulares.

## Recursos

- AGC de duas bandas e estruturas de processamento de duas ou cinco bandas.
- Compressor multibanda com expansor, gate, drive, joelho suave, acoplamento entre bandas e modo paralelo.
- Modo fala, Bandmix, equalização, realce dinâmico de agudos e reforço de graves.
- Realce estéreo, rotador de fase e passa-altas de entrada.
- Clipper de graves, limitador de HF, PreCode e limitadores de loudness/true-peak.
- 63 predefinições em português.
- Interface compartilhada pelos formatos VST2 e VST3.

## Status e uso em emissoras

**Experimental.** O código requer validação em hosts Windows, testes auditivos e avaliação prolongada antes de uso contínuo em uma emissora. As descrições de recursos não substituem medições de conformidade, ensaios de estabilidade ou avaliação técnica do sinal no sistema de transmissão.

## VST2

O wrapper VST2 está em `Source/Vst2/`, usa ABI declarada no próprio projeto e não inclui o SDK da Steinberg. “VST” é marca registrada da Steinberg. A distribuição pública de binários VST2 pode estar sujeita a condições de licenciamento específicas; verifique-as antes de distribuir.

## Compilar

Requisitos: CMake 3.22 ou superior e compilador C++17. A compilação VST3 baixa JUCE 8.0.4 automaticamente por meio de `FetchContent`.

### VST3 e testes DSP

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DMGA_PROCESSADOR_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Saída VST3: `build/MGA_Processador_artefacts/Release/VST3/MGA Processador.vst3`.

### Apenas VST2

```bash
cmake -S . -B build-vst2 -DMGA_PROCESSADOR_BUILD_VST3=OFF -DMGA_PROCESSADOR_BUILD_VST2=ON
cmake --build build-vst2 --config Release
```

No Windows, a DLL é gerada em `build-vst2/vst2/`.

## Testes e integração contínua

A suíte `MGA_Processador_DSP_Smoke` verifica os presets, limites de parâmetros e diferentes taxas/tamanhos de bloco. A suíte `MGA_Processador_DSP_Quality` mede curvas do compressor, estabilidade do AGC e multibanda, convergência das janelas do medidor K-weighted e teto de saída do limitador em 44,1/48/96 kHz e nos dois modos de recomposição. O detector true-peak usa interpolação polifásica 4x com FIR sinc de 32 taps e janela Blackman-Harris; a margem interna é 0,5 dB abaixo do teto configurado. O teste de teto usa uma referência independente 8x/64 taps sobre o áudio já processado e exige até 0,02 dB de tolerância. Os resultados quantitativos são emitidos em CSV no log do CTest para comparação entre commits. Esses ensaios são regressões determinísticas com sinais sintéticos, não certificação de conformidade ITU-R BS.1770/EBU R128 nem garantia matemática para toda forma de onda possível. O workflow do GitHub Actions compila o VST3 x64 no Windows, executa CTest e tenta validar o plugin com `pluginval` em strictness 5. O status real de cada execução deve ser consultado na aba **Actions**; a existência do workflow não significa que a validação já passou.

## Estrutura

```
Source/Dsp.h              motor de processamento DSP
Source/ParamTable.h       parâmetros e predefinições
Source/PluginProcessor.*  integração VST3 com JUCE
Source/PluginEditor.*     editor do plugin
Source/Vst2/              wrapper VST2
tests/                    testes automatizados do DSP
.github/workflows/        compilação e validação contínuas
```

## Limitações conhecidas

- Crossovers Linkwitz-Riley de fase mínima; a estrutura de duas bandas ainda não reproduz a arquitetura de fase linear do 5950 HD.
- O controle “Menos-Mais” atualmente escala principalmente as razões de compressão/AGC; ainda não é um macro de intensidade que coordena todos os estágios.
- O modo “MX-style” é uma aproximação. Quando True Peak está ligado, a recomposição MX dividida em bandas é desativada para priorizar o teto interamostral.
- O controlador de loudness usa janelas momentânea e short-term; não há loudness integrado com gating. Presets de -14/-23/-24 LUFS/LKFS são referências de alvo, não modos de conformidade.
- Não há suporte a mono; o processamento atual é estéreo.
- A latência e o comportamento devem ser conferidos no host e no fluxo de áudio reais.

## Licença

O código deste projeto é disponibilizado sob **GNU Affero General Public License, versão 3 (AGPL-3.0-only)**. Consulte o arquivo `LICENSE` para o texto integral e `AVISO-LICENCAS.txt` para os avisos de terceiros. JUCE também oferece uma licença comercial; quem optar por ela deve cumprir os termos comerciais aplicáveis. A licença de componentes de terceiros não é alterada por este aviso.
