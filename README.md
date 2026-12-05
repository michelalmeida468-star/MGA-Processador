# OptiPCx

Processador de áudio estilo *broadcast* em **VST3** e **VST2 (.dll)**, inspirado em processadores
multibanda de rádio/streaming (AGC, compressor de 5 bandas, controle de loudness, limitador de picos).

> Projeto independente. Não é afiliado à Orban nem contém código ou algoritmos proprietários dela.
> "Orban" e "OPTIMOD" são marcas registradas de seus respectivos donos.

**Status: experimental (v0.1).** O código ainda precisa de testes de compilação e de ajuste de som por ouvido.

## Recursos

- Filtro DC (0,1 Hz), Input Reference e controle **Less-More**
- Passa-altas de graves, mono de graves (80/100 Hz), sintetizador subharmônico
- EQ paramétrico de 4 bandas
- Sintetizador estéreo (Narrow / Wide / Auto por silêncio no canal direito) com gate
- Intensificador dinâmico de HF
- **CAG de 2 bandas** (até 25 dB, acoplamento, janela de modulação, gate)
- **Compressor de 5 bandas** (joelho suave, razão paramétrica, acoplamento, modos inline e paralelo)
- **Controle de loudness** (ponderação K, ITU-R BS.1770) com alvo em LUFS e **Limitador de Segurança BS.1770**
- Modo **pass-through** suave com atraso igualado (só o limitador de segurança atua)
- Limitador de picos look-ahead (2 ms), modos Standard e "MX-style"
- 15 presets de fábrica (genéricos, por formato, EBU R128, ATSC A/85, streaming, masterização, só limitador)
- Medidores: entrada, saída, CAG, 5 bandas, limitador, LUFS momentâneo e de curto prazo

## VST2 (.dll) — wrapper próprio, sem JUCE

O VST2 é gerado por `Source/Vst2/Vst2Plugin.cpp`, que usa o mesmo motor e a mesma tabela de parâmetros do VST3
e declara a ABI VST 2.x por conta própria (`vst2_abi.h`) — **não é preciso o SDK da Steinberg**.
Tem **interface própria** (Win32/GDI, sem dependências), no estilo de painel de processador broadcast: ponte de medidores verticais no topo (Input, AGC, HF, Stereo, Gain Reduction das 5 bandas, Loudness GR, Limiter, Bass Limiter, Loudness, Output) e 7 abas (Less-More, AGC, EQ, Stereo Enhancer, Multiband, Compressors, Limiters). O VST3 usa o mesmo layout.
Controles: arrastar = ajustar · roda do mouse = ajuste (Shift = fino) · duplo clique / botão direito = valor padrão · clique em liga/desliga e listas = alterna.
Os 15 presets também aparecem como *programs* do host.

Onde copiar o `.dll` (varia por programa): OBS e a maioria dos DAWs procuram em `C:\Program Files\VSTPlugins` ou `C:\Program Files\Steinberg\VSTPlugins`; Sound Forge e Radiocaster permitem adicionar a pasta nas configurações de plugins.

```bash
# só o VST2, 64 bits (rápido, sem baixar o JUCE)
cmake -B build -DOPTIPCX_BUILD_VST3=OFF
cmake --build build --config Release
# saída: build/vst2/Release/OptiPCx.dll

# VST2 de 32 bits (hosts antigos)
cmake -B build32 -A Win32 -DOPTIPCX_BUILD_VST3=OFF
cmake --build build32 --config Release
```

**Aviso legal:** a Steinberg encerrou o licenciamento do VST2 em 2018 e "VST" é marca registrada dela.
Use o `.dll` VST2 para uso pessoal; para distribuir binários VST2 publicamente, verifique sua situação de licença.
O VST3 não tem essa restrição.

## Compilar

Requisitos: CMake ≥ 3.22 e um compilador C++17 (Visual Studio 2022, Xcode ou GCC/Clang).
O JUCE é baixado automaticamente via `FetchContent`.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Saída: `build/OptiPCx_artefacts/Release/VST3/OptiPCx.vst3`

- Windows: copie para `C:\Program Files\Common Files\VST3`
- macOS: `~/Library/Audio/Plug-Ins/VST3`
- Linux: `~/.vst3`

A latência (~2 ms, do look-ahead) é informada ao host.

## Estrutura

```
Source/Dsp.h              motor de DSP (filtros, AGC, multibanda, loudness, limitador)
Source/ParamTable.h       parâmetros e presets (compartilhado VST2/VST3)
Source/PluginProcessor.*  ligação VST3 (JUCE)
Source/Vst2/              wrapper VST2 sem JUCE
Source/PluginEditor.*     interface (editor genérico + medidores)
.github/workflows/        CI: compila em Windows, macOS e Linux
```

## Limitações conhecidas

- Crossovers Linkwitz-Riley de fase mínima (sem opção de fase linear)
- O modo "MX-style" é uma aproximação simples, não um modelo psicoacústico
- Sem loudness integrado (gated) e sem GUI própria com knobs
- Sem suporte a mono; apenas estéreo

## Licença

Este projeto usa o framework [JUCE](https://juce.com), disponível sob **AGPLv3** ou licença comercial.
Ao distribuir binários com a licença gratuita do JUCE, o projeto deve ser publicado sob **AGPL-3.0**.
Sugestão: adicione `LICENSE` com o texto da AGPL-3.0 (botão *Add file → Create new file → LICENSE*
no GitHub oferece o modelo pronto), ou adquira uma licença comercial do JUCE.
