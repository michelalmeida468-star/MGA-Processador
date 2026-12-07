# OptiPCx

Processador de áudio estilo *broadcast* em **VST3** e **VST2 (.dll)**, inspirado em processadores
multibanda de rádio/streaming (AGC, compressor de 5 bandas, controle de loudness, limitador de picos).

> Projeto independente. Não é afiliado à Orban nem contém código ou algoritmos proprietários dela.
> "Orban" e "OPTIMOD" são marcas registradas de seus respectivos donos.

**Status: experimental (v0.1).** O código ainda precisa de testes de compilação e de ajuste de som por ouvido.

## Recursos (estrutura inspirada em processadores broadcast "Trio")

- **AGC de 2 bandas** (mestre/graves) com janela de zona-alvo (release lento dentro da janela), gate de silêncio, razão de 1 a 20:1, acoplamento graves/mestre
- **Duas estruturas de processamento:** **Cinco bandas** (denso e consistente) ou **Duas bandas "purista"** (natural, sem re-equalização dinâmica dos agudos)
- **Compressor de 5 bandas** com expansor descendente, gate, drive, release geral, joelho suave, acoplamento entre bandas (B1←B2, B2←B3, B3←B4, B4←B3, B5←B4), modo paralelo
- **Modo Fala:** detector automático de fala/música; limiares e ataques específicos para fala, sub-harmônicos desativados na fala
- **Bandmix:** ganho e liga/desliga por banda
- **EQ:** shelf de graves (6/12/18 dB/oitava) + 3 bandas paramétricas, **realce dinâmico de agudos** (shelf de 4 kHz que mantém constante a razão HF/total), reforço de graves p/ voz
- **Realçador estéreo** em 2 estilos ("222": reforça L-R nos transientes; "Delay": L-R atrasado) com gate para mono desbalanceado e limite de razão; sintetizador mono→estéreo
- **Rotador de fase** e passa-altas de entrada
- **Distorção:** clipper de graves (suave/médio/duro), limitador de HF
- **PreCode (codecs de baixo bitrate):** corte de agudos, largura estéreo máxima, limitador de HF
- **Loudness BS.1770** (alvo em LUFS) + limitador de segurança; **limitador de pico true-peak** (sobreamostragem 4x), modos Padrão e MX
- **Bypass total** com mesma latência e **passagem** (só limitador); **tom de teste**
- **63 predefinições** em português: Proteção e 2 bandas, Uso Geral, Música, Belas Artes, Presença, Country, Dance, Folk, Gold, Gregg (inclui LL), Jazz/Instrumental, Loud (Hot+Bass, Slam, Compressed, Punchy), Notícias/Talk, Esportes, Rock (Denso, Médio, Aberto, Suave, Liso, +Grave, +Médios), Urbano, formatos brasileiros (Sertanejo, Funk, Pagode, Gospel, Forró, MPB, Pop e Rock nacional), Live/OBS, Rádio Web, Masterização, Streaming com PreCode, EBU R128 e ATSC A/85
- **Interface única nos dois formatos (VST2 e VST3)**, no estilo do painel web de processadores broadcast "Trio": faixa de status, barra de medidores (entrada, AGC, realce HF, redução do multibanda, limitador, GR e LU do BS.1770, saída) com marcas de pico, espectro ao vivo no cabeçalho, abas "Parâmetros de Processamento / Predefinições / Configuração de E/S / Sistema", menu lateral azul, linhas escuras com slider fino, botões de opção e menus suspensos; lista de predefinições com a descrição e o que cada uma altera; osciloscópio e analisador FFT; destaque em laranja do que a predefinição mudou

## VST2 (.dll) — wrapper próprio, sem JUCE

O VST2 é gerado por `Source/Vst2/Vst2Plugin.cpp`, que usa o mesmo motor e a mesma tabela de parâmetros do VST3
e declara a ABI VST 2.x por conta própria (`vst2_abi.h`) — **não é preciso o SDK da Steinberg**.
Tem **interface própria** (Win32/GDI, sem dependências), no estilo de painel de processador broadcast: ponte de medidores verticais no topo (Input, AGC, HF, Stereo, Gain Reduction das 5 bandas, Loudness GR, Limiter, Bass Limiter, Loudness, Output) e 7 abas (Less-More, AGC, EQ, Stereo Enhancer, Multiband, Compressors, Limiters). O VST3 usa o mesmo layout.
Controles: arrastar = ajustar · roda do mouse = ajuste (Shift = fino) · duplo clique / botão direito = valor padrão · clique em liga/desliga e listas = alterna.
As predefinições também aparecem como *programs* do host (nomes sem acento, truncados em 24 caracteres, por limitação do VST2).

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
