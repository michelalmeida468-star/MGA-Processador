# OptiPCx Studio

Programa **instalável para Windows** que processa áudio ao vivo e transmite pela internet. A ideia de processamento é inspirada em
processadores de rádio FM/HD de alta qualidade; a interface e o código são próprios e independentes.

## O que ele faz

- **Duas cadeias de processamento independentes:** **FM/HD1** e **HD2**, cada uma com seu preset, parâmetros e fonte de áudio.
- **Seis estruturas por cadeia:** Cinco bandas, Cinco bandas de baixa latência, Cinco bandas de latência ultrabaixa, Duas bandas, Cinco bandas MX e Duas bandas MX.
- **AGC inteligente de duas bandas** com janela de controle e acoplamento mestre/graves; três estilos de realce estéreo; EQ avançado, realce de agudos, modo fala, bandmix, clipper de graves.
- **Limitador MX** e limitador **true-peak** (sobreamostragem 4x); controle de loudness **ITU-R BS.1770-4** em cada saída.
- **Atraso de diversidade** (até 12 s) separado para o áudio FM, HD1 e HD2.
- **Via FM:** pré-ênfase (50/75 µs), limitador, gerador **MPX estéreo** (piloto 19 kHz, L-R 38 kHz), controle de potência **ITU-R BS.412** e gerador **RDS** (PS estático ou rolando, RadioText, PI, PTY, TP, TA, M/S).
- **Encoder de áudio embutido** com envio para **Icecast 2, Icecast legado e SHOUTcast v1**: MP3 (LAME), AAC/HE-AAC (FDK-AAC) e Ogg Vorbis, com reconexão automática e gravação de cópia em arquivo. Duas transmissões simultâneas, cada uma com a fonte que você escolher.
- 63 predefinições de fábrica em português; tela de processamento com medidores, osciloscópio e analisador de espectro.
- Roteamento de entradas e saídas, player de arquivo para testes, configurações salvas automaticamente.

## Instalação (usuário final)

Baixe o `OptiPCxStudio-Setup-0.1.0.exe` (veja "Como obter o instalador" abaixo), dê duplo clique, escolha a pasta de instalação
(padrão `C:\Program Files\OptiPCx Studio`), atalhos e conclua. O desinstalador fica no menu Iniciar e em *Configurações → Aplicativos*.

## Como usar

1. **Áudio e roteamento:** escolha o dispositivo (WASAPI ou "Windows Audio (Exclusive Mode)"). Para entrada do que toca no computador use um cabo virtual (por exemplo, VB-Cable) ou uma placa com loopback.
2. **Painel:** escolha a fonte de cada cadeia (Entrada 1, Entrada 2 ou arquivo de teste) e veja os medidores.
3. **Cadeia A / B:** escolha a estrutura, uma predefinição na aba *Predefinições* e ajuste os parâmetros.
4. **Encoder / Streaming:** preencha servidor, porta, mountpoint e senha de fonte, escolha codec e bitrate e clique em **Conectar**.
5. **MPX, RDS e atraso:** para MPX abra a placa a **192 kHz** (o MPX precisa de pelo menos 128 kHz) e envie a saída "MPX" para um canal.

## Limitações desta versão

- **Não inclui:** µMPX (MPX por IP), UECP/IP do RDS, SHOUTcast v2, transmissão por TLS (https) e driver ASIO (use WASAPI).
- O som **não é idêntico** ao de nenhum equipamento: os algoritmos são próprios, afinados a partir de descrições públicas. Ajuste por ouvido.
- A ponte do controle BS.412 é uma implementação própria (integração de ~10 s, referência de ±19 kHz): confirme a conformidade com um medidor de MPX antes de usar em transmissão.
- O MP3 e o AAC só estão presentes se as bibliotecas forem instaladas na compilação (o CI tenta via vcpkg). Ogg Vorbis sempre está disponível.
- AAC (FDK-AAC) tem licença própria: confira antes de distribuir binários.

## Como obter o instalador (GitHub)

1. Crie um repositório no GitHub e envie o conteúdo desta pasta (mantendo `CMakeLists.txt` na raiz e a pasta `.github`).
2. Aba **Actions** → execução do workflow *Build* → seção **Artifacts**:
   - `OptiPCxStudio-Instalador`: o instalador `.exe`;
   - `OptiPCxStudio-Portatil`: o programa sem instalação.
3. O job `core-tests` roda os testes do núcleo (RDS, MPX, BS.412, reamostrador, atraso, protocolos, cadeias).

## Compilar localmente

```
cmake -B build -A x64 -DOPTIPCX_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release        # testes do núcleo
```
Instalador: instale o Inno Setup 6, copie o `.exe` para `stage\` e compile `installer\OptiPCxStudio.iss`.

## Estrutura

```
core/   motor de DSP, cadeias, MPX/RDS/BS.412, atraso, reamostrador, protocolos e interface dos encoders (sem JUCE, testado)
app/    aplicativo JUCE: dispositivo de áudio, roteamento, streaming, telas
tests/  testes do núcleo
installer/  script do instalador (Inno Setup)
```

## Licença

Usa o framework JUCE (AGPLv3 ou comercial); ao distribuir o programa, publique o código-fonte sob AGPLv3. Veja `AVISO-LICENCAS.txt`.
