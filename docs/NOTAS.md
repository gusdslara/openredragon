# Notas de engenharia reversa (K552-KRS)

> Diário completo da investigação, em português. O resumo fica no [README](../README.md). As capturas `.pcap` publicadas contêm só os comandos trocados com o teclado: os relatórios de teclas digitadas e o tráfego de outros aparelhos foram removidos.

Engenharia reversa do RGB do **Redragon Kumara Elite Pro Wireless** para controlá-lo pelo [OpenRGB](https://openrgb.org).

## Dispositivos encontrados (2026-11-25)

| Aparelho | VID:PID | Fabricante (USB) | Interfaces HID | OpenRGB |
|---|---|---|---|---|
| Kumara Elite Pro (cabo) | `1a2c:7504` | SEMICO "USB Gaming Keyboard" | if0 teclado (8 B) · if1 composto: consumer, system, **0xFF00** (IDs 3–6) e **0xFF01 Report ID 7** (Feature/Output de 7 B) | ❌ não suportado |
| Kumara Elite Pro (dongle 2.4G) | `1a2c:7fff` | "2.4G Wireless Device" | if0 teclado · if1 mouse/consumer · **if2 vendor 0xFF01**, Input/Output de 64 B (EP 0x83 IN / 0x04 OUT) | ❌ não suportado |
| "Receiver Update" | `1a34:f517` | ACRUX | if0 vendor 0xFF00, 64 B | — (provável atualizador de firmware de um receptor) |
| M813 Pro Wireless (dongle) | `25a7:fa7c` | Compx | mouse + teclado | ✅ detectado como **Redragon M914 NIX (Wireless)** (mesmo PID) |

Os descritores HID brutos estão em [`captures/descriptors/`](../captures/descriptors/); decodifique com `python3 tools/hid_desc.py captures/descriptors/*.bin`.

### Hipóteses

- **Com fio:** o RGB provavelmente vai por `SET_REPORT` Feature/Output com **Report ID 7** (página 0xFF01), em pacotes de 8 bytes (ID + 7). Pacotes curtos assim costumam ser comandos (modo/cor/brilho), e um mapa por tecla seria enviado em vários blocos.
- **2.4G:** o canal de 64 B na if2 (0xFF01) deve repassar os mesmos comandos ao teclado, talvez com um cabeçalho a mais.
- O VID `1a2c` também aparece no **Red Square Keyrox** (já suportado pelo OpenRGB), mas aquele usa Feature Reports de 520 B na página 0xFF00. **É outro protocolo**, então serve só de modelo de código.

### Achados da sondagem (2026-11-25)

- **Feature report do cabo:** sempre devolve `07 00 04 00 00 00 00 00`, qualquer que seja o Report ID pedido (os IDs pares falham com EPIPE). Parece um buffer de status fixo, talvez a resposta do último comando.
- **Dongle (if2):** não tem feature reports, só o canal interrupt de 64 B.
- **Atalhos Fn de iluminação** (no cabo): geram só relatórios de teclado vazios (`00 00 00…`) e **nada no canal vendor**. O efeito é trocado no próprio firmware e o PC não é avisado. Captura: [`captures/listen-fn-effects.txt`](../captures/listen-fn-effects.txt).
- Conclusão: os comandos de RGB só vão aparecer capturando o software oficial.

## Protocolo descoberto (cabo, 1a2c:7504)

Captura: [`captures/01-modos-brilho-velocidade-cabo.pcap`](../captures/01-modos-brilho-velocidade-cabo.pcap) (software oficial **K552-KRS v1.0.4.4**).

Todo comando de iluminação é um **SET_REPORT Feature, Report ID 7, interface 1** (`bmRequestType=0x21`, `bRequest=0x09`, `wValue=0x0307`, `wIndex=1`) com 8 bytes:

```
07 ff ff MM BB SS 00 02
│  └─┬─┘ │  │  │  │  └─ fixo 02 (?)
│    │   │  │  │  └──── fixo 00 (? direção/cor)
│    │   │  │  └─────── velocidade 00–04
│    │   │  └────────── brilho 00–04
│    │   └───────────── modo (tabela abaixo)
│    └───────────────── fixo ff ff (?)
└────────────────────── Report ID
```

| MM | Modo | MM | Modo |
|---|---|---|---|
| 00 | Steady | 0b | Ripples shining |
| 01 | (não usado pelo software, testar) | 0c | Rich and honored |
| 02 | Breathing | 0d | Marquee effect |
| 03 | Press and destroy | 0e | Rotating storm |
| 04 | Neon stream | 0f | Serpentine horse race |
| 05 | Streamer | 10 | Stars twinkle |
| 06 | Flowing light and color | 11 | Retro snake |
| 07 | Dripping ripples | 12 | Diagonal transformation |
| 08 | Brilliant point | 13 | Sine wave |
| 09 | Flash away | — | Music: calculado no PC (ver abaixo) |
| 0a | Shadow disappear | | |

- O software **não tem seletor de cor**; os efeitos usam a paleta do firmware.
- Trocar de perfil (Profile 1–3) não envia nada.
### Modo Music

Captura: [`captures/02-music-cabo-bus3.pcap`](../captures/02-music-cabo-bus3.pcap) (só o tráfego do teclado, endereço 112).

O software **não manda cor por tecla**: a cada intervalo (33/66/99 ms, o "Frequency Rate") ele manda só o nível do áudio, e o firmware desenha o efeito:

```
07 23 45 67 89 MM LL 00
   └─assinatura─┘ │  └─ nível do áudio, só valores pares (visto de 00 a 2e)
                  └──── modo do Music: 01 ou 02
```

Logo, o Music Sync no Linux é só medir o volume e mandar esse pacote: [`tools/musicsync.py`](../tools/musicsync.py). **Testado e funcionando** (2026-11-25): o teclado reage à música tocada no Linux.

```bash
python3 tools/musicsync.py --medidor            # escolhe sozinho a saída que está tocando
python3 tools/musicsync.py --modo 2 --max 0x64  # segundo efeito, teto de nível maior
```

| Opção | Padrão | O que faz |
|---|---|---|
| `--modo` | `1` | efeito do Music (`1` ou `2`) |
| `--intervalo` | `0.033` | segundos entre pacotes (33/66/99 ms no software oficial) |
| `--max` | `0x2e` | nível máximo enviado (maior visto na captura; o teto real ainda é desconhecido) |
| `--ganho` | `1.0` | multiplica o nível depois do AGC |
| `--saida` | auto | sink do PipeWire; sem ela usa o primeiro `RUNNING` ou o padrão |
| `--medidor` | — | mostra o nível no terminal |

Ao sair (Ctrl+C) manda nível 0.

### Controle direto pelo Linux

[`tools/send.py`](../tools/send.py) manda o comando de efeito: `python3 tools/send.py <modo> [brilho] [velocidade]` (ex.: `send.py 2 4 4` = Breathing no máximo, confirmado), ou `send.py raw 07 ...` para pacotes arbitrários.

Ainda falta descobrir se existe cor por tecla (o modo `01` nunca usado é o candidato).

## OpenRGB (controlador pronto, modos de hardware)

Código em [`openrgb/`](../openrgb/) (`Controllers/RedragonKumaraController` no OpenRGB). Detecta o cabo (`1a2c:7504`, if1, página `0xFF01`) e o dongle (`1a2c:7fff`, if2). Tem os 19 efeitos do software, mais **Rainbow Static** (`0x14`), **Custom (WASD preset)** (modo `01`, slot 2) e **Off** (modo `01`, slot 1 vazio). Brilho e velocidade vão de 0 a 4, e 0 é o mais lento. Não há seletor de cor: os LEDs são de cor fixa (arco-íris por coluna), então todos os modos saem nas cores do hardware.

**Music Visualizer 1 (Center)** e **Music Visualizer 2 (Bars)** (só no cabo): o próprio OpenRGB mede o que está tocando na saída de áudio padrão (PulseAudio/PipeWire, via `libpulse-simple` carregada em tempo de execução) e manda o nível do Music ao teclado, como o software oficial. O 1 abre do centro para as bordas (nível até `0x28`); o 2 é a barra por fileiras, de baixo para cima (até `0x64`, as 6 fileiras). O brilho (0 a 4) vale para o efeito, e a velocidade (0 a 2) é o intervalo entre envios: 99, 66 ou 33 ms. Valem enquanto o OpenRGB estiver aberto (interface gráfica ou `--server`); ao fechar, o teclado volta para o Static. Pelo dongle 2.4G esses dois modos não aparecem: o software oficial só manda o Music por Feature Report (cabo), e nenhum formato testado pelo canal do dongle teve efeito.

**Por que não há Music no 2.4G** (26/11/2026): na imagem do atualizador, o tratador do rádio (`2CD0`–`2D17`) lê 7 bytes e só aceita `AA MM BB SS slot …`, que é o pacote de modo do dongle sem o cabeçalho `bb aa 99 88`; o nível do Music só é tratado no despacho USB (`0E0D`–`0E29`). A alternativa seria o PC trocar o brilho do Static conforme o som, mas **cada comando de modo é gravado na EEPROM** (3 bytes, A0:05–07, uns 100 mil ciclos de instrução depois do comando, mesmo sem mudança de valor; medido no emulador). A algumas trocas por segundo isso gasta a vida nominal da memória (~1 milhão de gravações) em dezenas de horas de música, então ficou de fora. O mesmo vale para o efeito `estados` e a opção `--brilho-dinamico` do `tools/visualizer.py`: use-os com moderação. O Music de verdade (pacote de nível) não grava nada.

**Revisão de 28/11/2026 (medidor novo e modo Pulso):** o medidor antigo usava o volume da mistura inteira, que em música quase não varia (numa simulação com baixo contínuo e bumbo ficava entre 57% e 100%), então o Centro ficava quase sempre aberto. O novo segue só o grave (passa-baixas em ~200 Hz), desconta metade da média do último segundo para as batidas se destacarem, sobe na hora e desce suave; na mesma simulação vai de 29% a 100%, e silêncio dá zero. Entrou o **Music Visualizer 3 (Pulse)** (efeito `00`, teclado inteiro com intensidade até `0x80`) e a velocidade agora vai de 0 a 3: 99, 66, 33 ou 16 ms entre envios. Rodou 12 s em Centro e em Pulso com música tocando, sem erro de envio; o resultado visual ainda não foi conferido.

**Modo Direct e plugin Effects (28/11/2026):** o plugin OpenRGB Effects só lista aparelhos com modo Direct, por isso o Kumara não aparecia nele (só o HyperX). O controlador ganhou um Direct no cabo: uma zona "Rows" com 6 LEDs em coluna, um por fileira. Ele não é cor por tecla: o brilho médio dos 6 LEDs vira o nível do Music 2, e o firmware desenha a barra por fileiras (branco = 6 fileiras, cinza = metade, preto = apagado, conferido pela webcam). O nível é reenviado a cada 100 ms para o firmware não voltar ao efeito anterior. Testado com o efeito Breathing do plugin: o Kumara aparece na lista, a barra sobe e desce, sem queda de USB. Como só vão pacotes de nível, não grava na EEPROM (só o Static de base, uma vez ao entrar no modo). Pelo dongle não há Direct.

**Direct com o Audio Visualizer do plugin (28/11/2026):** com a zona 6×1, o Audio Visualizer (padrão do usuário: fundo preto, barras arco-íris, amplitude 155) amostrava uma única coluna no meio do espectro, onde a música quase não chega, e o Kumara ficava apagado: 90 quadros da webcam (~9 s) com brilho constante. O plugin desenha o grave na coluna da esquerda e as barras sobem da fileira de baixo; numa música de teste (bumbo a cada 1 s, caixa, chimbal, acordes) só a primeira coluna passava de uma fileira, até 3 de 6. Mudança: a zona virou uma grade 6×18 (formato das teclas), o plugin desenha o quadro inteiro, e o nível é a altura da coluna mais alta do terço esquerdo (o grave). Com isso os níveis vão de 0 a 0x42 nas batidas e o Kumara pisca as fileiras de baixo a cada bumbo (brilho medido pela webcam sobe a cada 10 quadros, ~1 s). Um efeito uniforme (Breathing) continua dando o próprio brilho, porque todas as colunas têm a mesma altura; esse caso não foi refeito pela webcam depois da mudança. Colunas por frequência como no HyperX continuam impossíveis: o firmware só desenha um nível.

**Revisão (28/11/2026, a pedido do usuário):** o nível passou a ser a coluna mais alta do quadro inteiro, não só do terço do grave, para a barra do Kumara chegar à mesma altura do pico do espectro no HyperX. Compilado e rodado com o Audio Visualizer, mas o resultado não foi conferido pela webcam (quarto claro, LEDs invisíveis na imagem).

**O Music não acende mais que o Static 4 (28/11/2026):** o usuário achou o Kumara mais forte nas batidas do Music. Medido no teclado real, quarto escuro, webcam a 5 quadros/s, mediana de cada etapa e só pixels sem saturar: nas teclas que a barra baixa acende, Static brilho 4 = 71,7, barra cheia (`0x64`) = 71,1, barra baixa (`0x20`) = 69,9, pulso (`0x80`) = 72,1; pixels saturados: Static 4761, barra cheia 4510, pulso 4528. Tudo dentro de ~3%, então não há um nível "acima do máximo": o Music desenha no mesmo teto de PWM do Static 4 (no emulador também: 99% nos dois). O pico que chama atenção é o contraste de sair do apagado para o máximo a cada batida. Ressalva: a webcam tem exposição automática, que pode mascarar diferenças pequenas.

**Instalação no menu:** `tools/instalar_openrgb.sh` liga `~/.local/bin/openrgb-kumara` ao binário compilado e cria o atalho "OpenRGB (Kumara)" com o ícone do OpenRGB (`openrgb-kumara.png` em `~/.local/share/icons`). O atalho antigo apontava para `Icon=OpenRGB`, que não existe, por isso ficava sem ícone; `StartupWMClass=openrgb` liga a janela ao atalho no Wayland. Depois de recompilar não precisa reinstalar: o atalho e o comando apontam para `ref/OpenRGB/build/openrgb`.

**Music + ondas ao teclar (01/12/2026):** pedido do usuário: barras do Music e, sem música, o efeito reativo (tecla e vizinhas acendem em onda) para achar as teclas no escuro. Os dois juntos não existem (ver "Efeito reativo + Music" abaixo: o Music toma o teclado inteiro), então o OpenRGB alterna: modos **Music Bars + Dripping Ripples**, **Music Bars + Ripples Shining** e **Music Bars + Shadow Disappear** (este acrescentado a pedido no mesmo dia). A base deixa de ser o Static e passa a ser o efeito reativo (com o brilho e a velocidade do modo; os níveis vão a cada 33 ms). Com som, manda o nível da barra como no Music 2; depois de 2 s de silêncio (a banda inteira abaixo de ~-60 dBFS) para de mandar, e o temporizador do firmware devolve o efeito reativo ~1 s depois. O primeiro som traz as barras de volta na hora. Se o áudio não abrir, fica no reativo. Grava na EEPROM só o modo base, ao entrar no modo ou mudar brilho/velocidade. Compilado; **falta conferir no teclado** (no dia ele não estava ligado pelo cabo).

**Só um programa por vez no Music:** com o OpenRGB aberto num modo Music e o `tools/visualizer.py` mandando níveis ao mesmo tempo, o teclado saiu do barramento USB e voltou 4 s depois (28/11/2026, 20:31). Sozinho, o mesmo teste não deu erro. Depois de uma queda dessas o OpenRGB fica com o dispositivo antigo e precisa de "Rescan Devices" ou ser reaberto.

**EEPROM:** os pacotes de nível do Music não são gravados. O que grava é o comando de modo, e os modos Music mandam um só (Static com o brilho escolhido) ao entrar no modo ou ao mudar o brilho.

Testado em 2026-11-26 pela webcam: modos, Off, brilho (Static 0→100%) e velocidade (Breathing) funcionando pela CLI do OpenRGB compilado.

Os modos Music foram compilados e o medidor de áudio foi testado isolado (segue um tom que sobe e desce); **falta testar no teclado pelo cabo** (no dia o teclado estava só no dongle). O pacote é o mesmo do `tools/musicsync.py`, já testado no cabo.

```bash
cd ref/OpenRGB && cp -r ../../openrgb Controllers/RedragonKumaraController   # se ainda não estiver lá
mkdir -p build && cd build && qmake6 ../OpenRGB.pro CONFIG+=release && make -j10
./openrgb                     # interface gráfica
./openrgb -d 0 -m Breathing -b 100 -s 50
```

Cuidado no build: depois de rodar o `qmake6` de novo, apague `build/openrgb` e `build/openrgb.gch`. O cabeçalho pré-compilado se chama `openrgb`, o mesmo nome do binário, e o gcc tenta incluir o binário.

### Slots Custom e bytes extras (cabo)

Teste guiado: [`tools/explorar.py`](../tools/explorar.py), log em [`captures/explorar-log.txt`](../captures/explorar-log.txt).

- `07 ff ff 01 BB SS NN 02`: modo Custom com o **slot NN** gravado no firmware. Slot 1 vem vazio (tudo apagado). Slots 2 e 3 trazem um preset de fábrica: WASD e Esc em vermelho, setas em roxo.
- Byte 6 ≠ 0 no Breathing dá um breathing de cor fixa. Byte 7 = 0 vira rainbow estático, igual ao modo `0x14`.
- No modo `0x14` o brilho é ignorado.

### Cor por tecla: o que já se sabe

- **Dongle 2.4G** (captura [`04-dongle.pcap`](../captures/04-dongle.pcap)):
  - Modo: `bb aa 99 88 aa MM BB SS 00 00 02`.
  - Quadro: 8 blocos `8b LEN OFF_LO OFF_HI` + 110 LEDs × `R G B FF`.
  - O modo `01` pelo dongle apaga o teclado, então o comando chega. O byte 8 do pacote é o slot (byte 8 = 2 mostra o preset WASD, como no cabo).
  - **Os quadros `8b` não têm efeito neste teclado.** Testado com a webcam (26/11/2026): modos `00`, `01` e `02`, formatos `8b` (RGBFF) e `f0 f4 01` + `f1` (RGB), bytes 8 e 10 variados, quadros em branco, ciano, verde, azul e vermelho, e quadro parcial. No modo `02` o teclado só faz o Breathing normal; na captura o software mandava os quadros nesse modo, mas o KRS os ignora. Teste automático pela webcam: [`tools/dongle_auto.py`](../tools/dongle_auto.py).
- **DeviceDriver.exe** tem um segundo formato:
  - Init `f0 f4 01`, depois 6 blocos `f1 LEN OFF_LO OFF_HI` + 110 × `R G B` (funções `0x4255a0` e `0x43caa0`), sempre 64 bytes com Report ID 0.
  - **No cabo isso não funciona:** o teclado aceita alguns pacotes e depois o endpoint de controle trava (EPROTO). Só volta com um reset USB (`USBDEVFS_RESET` no `/dev/bus/usb/...`).
  - Não use [`tools/cabo_quadro.py`](../tools/cabo_quadro.py) sem saber disso.
- **Cabo:** só existe o report 7 (8 bytes). A função que manda `07 f1` + `07 00` × 27 é o upload de **macros**, não de luz. No XML do software, o modo Custom vem comentado para este modelo.

### Webcam como sensor

Com o Kamoso aberto, a câmera fica no PipeWire. Os scripts abaixo leem dela sem fechar o app:

- [`tools/cam.sh`](../tools/cam.sh): uma foto.
- [`tools/camseq.py`](../tools/camseq.py): brilho médio quadro a quadro, útil para medir velocidade e brilho.
- [`tools/camred.py`](../tools/camred.py): cor e saturação das teclas acesas.

## Plano

Status: passos 1–6 feitos para modos, brilho e velocidade (cabo e dongle) e Music. Falta a cor por tecla (Direct), que vai permitir o visualizador de barras.

1. **Acesso sem root**: instalar `udev/60-openredragon.rules` (veja abaixo).
2. **Sondagem passiva**: `python3 tools/probe.py --listen 20`, enquanto troca efeitos com Fn+teclas, para ver o que o teclado relata sozinho.
3. **Captura do software oficial** (o método decisivo): VM Windows (QEMU/virt-manager) com passthrough USB do teclado, rodando o driver oficial da Redragon, e `usbmon` + Wireshark no Linux gravando cada mudança (uma cor fixa por vez, um modo por vez, brilho, velocidade, cor por tecla). Salvar `.pcapng` em `captures/`.
4. **Decodificar**: diffs entre capturas para isolar bytes de modo, cor, brilho, velocidade e checksum.
5. **Replay**: script Python que reenvia os pacotes e confirma o controle.
6. **Controlador OpenRGB**: `RedragonKumaraEliteProController` (cabo + dongle), layout de teclas e regra udev; enviar um MR upstream.

## Instalar a regra udev

```bash
sudo cp udev/60-openredragon.rules /etc/udev/rules.d/ && sudo udevadm control --reload && sudo udevadm trigger
```

## Estrutura

- `tools/hid_desc.py`: decodificador simples de report descriptor
- `tools/probe.py`: leitura de feature reports e escuta de inputs (somente leitura)
- `tools/send.py`: envia comandos de efeito/brilho/velocidade (cabo)
- `tools/musicsync.py`: Music Sync no Linux (PipeWire → nível → teclado)
- `tools/capture.sh`, `tools/usbmon_cap.py`: captura USB via usbmon sem Wireshark
- `tools/cmds.py`: lista os SET_REPORT de uma captura
- `emu/`: emulador do firmware, desmontador e patch de zonas (veja "Emulador do firmware")
- `vm/`: Windows em Docker (`compose.yml`) ou QEMU manual (`vm.sh`)
- `udev/`: regras de permissão
- `captures/`: descritores e capturas USB
- `ref/`: clone do OpenRGB para consulta (ignorado no git)

## Windows em Docker (recomendado)

[`vm/compose.yml`](../vm/compose.yml) usa o [dockur/windows](https://github.com/dockur/windows), que baixa a ISO sozinho e repassa o teclado para o Windows.

1. `sudo systemctl start docker` (e `sudo usermod -aG docker $USER` + novo login para não precisar de sudo)
2. Captura no host: `sudo pacman -S --needed wireshark-cli && echo usbmon | sudo tee /etc/modules-load.d/usbmon.conf && sudo modprobe usbmon`
3. `docker compose -f vm/compose.yml up -d` e abrir http://localhost:8006. A primeira subida baixa e instala o Windows sozinha (demora).
4. Colocar o instalador da Redragon em `vm/shared/` (aparece como "Shared" no Windows).
5. Capturar com `tools/capture.sh <acao> cabo`, igual ao fluxo abaixo.

## VM Windows manual (alternativa)

O disco da VM manual fica em `~/.local/share/openredragon-vm/`; o do Docker em `vm/storage/` (ignorado no git).

1. Pacotes: `sudo pacman -S --needed qemu-img qemu-ui-gtk qemu-hw-usb-host swtpm wireshark-cli`
2. usbmon no boot: `echo usbmon | sudo tee /etc/modules-load.d/usbmon.conf && sudo modprobe usbmon`
3. Reinstalar a regra udev (agora cobre o nó USB e o usbmon).
4. Instalar o Windows 11 a partir da ISO oficial: `vm/vm.sh install ~/Downloads/Win11_*.iso`
5. Rodar com o teclado repassado: `vm/vm.sh run cabo` (ou `dongle`). Enquanto a VM está com o teclado, o Linux não recebe as teclas dele.
6. Para cada mudança no software: `tools/capture.sh <acao> cabo`, aplicar a mudança, e Ctrl+C. Uma ação por arquivo.

## Visualizador de música pelo cabo (`tools/visualizer.py`)

Só usa comandos já conhecidos (modo, brilho, slot e nível do Music); o nível do Music não é gravado, mas os comandos de modo são (ver EEPROM acima).

Medições (webcam):
- O teclado aceita um Feature Report a cada ~2 ms sem erro; dois pacotes sem pausa nenhuma podem devolver EPROTO (`tools/kb.py` garante o espaçamento).
- **Music 2** (`07 23 45 67 89 02 NN 00`) é uma barra por fileiras, de baixo para cima. O software oficial só manda até `0x2e` (2 fileiras); até `0x64` acende as 6 fileiras.
- **Music 1** abre do centro (região K/L/O/P) para as bordas; `0x28` já cobre o teclado inteiro.
- **Music 0** (também 4 e 5) acende o teclado inteiro com intensidade contínua pelo nível: sobe até `0x80` e depois volta a cair (`0xff` apaga). É um dimmer bem mais fino que os 5 brilhos.
- **Music 3 e 6** desenham a mesma barra por fileiras do Music 2.
- O **brilho (0–4) do último pacote de modo vale para o Music**: dá para mandar `07 ff ff 01 BB 03 01 02` (base apagada com brilho BB) e depois o nível; altura e intensidade viram duas dimensões.
- As cores são sempre o arco-íris fixo por coluna do firmware. Varri os 19 efeitos com o byte 6 de 0 a 8 pela webcam: nenhum muda a cor (esquerda sempre vermelha, direita sempre azul).

Efeitos: `barra` (Music 2), `centro` (Music 1), `pulso` (Music 0, teclado inteiro com intensidade contínua), `duplo` (alterna os dois a cada pacote: grave na barra, agudo no centro) e `estados` (brilho do Steady segue o grave, apaga no silêncio, preset WASD pisca no agudo).

```bash
python3 tools/visualizer.py --efeito duplo --medidor
```

`--faixa grave|medio|agudo|tudo` escolhe a faixa de `barra`/`centro`; `--brilho-dinamico` faz o brilho seguir o agudo em `barra`/`centro`/`duplo`; `--teste` roda sem áudio. Limite: não há barras por coluna nem cor por tecla; isso depende do caminho por tecla, que segue em aberto.

### Barras por coluna: o que foi tentado só com comandos conhecidos (sem sucesso)

Objetivo: uma barra por coluna, cada coluna uma faixa de frequência. Nenhum caminho abaixo chega lá.

- **Byte de efeito do Music, 0 a 0x0e:** só existem três desenhos. `1` = centro; valores com o bit 1 ligado (2, 3, 6, 7, 0a, 0b, 0e) = barra por fileiras; os demais (0, 4, 5, 8, 9, 0c, 0d) = dimmer do teclado inteiro.
- **Efeitos animados como "quadros":** todo pacote de modo reinicia a animação (reenviar o Sine Wave a cada 25 ms congela a imagem no quadro 0, mesmo trocando só brilho ou velocidade). Não dá para escolher a fase nem esconder as fases intermediárias.
- **Multiplexação rápida (~270 pacotes/s):** o firmware suaviza o nível do Music, então alternar níveis dá a média (0x14/0x3c/0x64 alternados = 3 fileiras, igual a 0x3c fixo), não a soma das imagens. Alternar centro e barra nessa taxa só escurece os dois.
- **Congelar o início dos efeitos (reiniciar a cada 20/40/80/160 ms):** os efeitos que crescem (Marquee, Rotating Storm, Serpentine, Retro Snake, Sine Wave) ficam apagados até ~80–160 ms depois do reinício; o passo da animação é lento demais para "varrer" fases. Os demais (Neon, Streamer, Flowing, Ripples) já começam com tudo aceso. Stars Twinkle reiniciado mostra sempre o mesmo conjunto fixo de teclas. Nenhum dá zona ou coluna controlável.
- **Efeito reativo + Music:** o Music toma o teclado inteiro; os modos são exclusivos (gravações em `captures/gifs/`, fora do git).
- **Cor:** fixa por coluna em todos os efeitos; o preset WASD usa as cores das colunas onde as teclas estão, o que indica LEDs de cor fixa (hardware "rainbow").

Conclusão: com o Feature Report 7 o firmware só aceita modo, brilho, velocidade, slot e nível. Coluna independente exige o caminho por tecla (quadros pelo dongle 2.4G, ainda sem acender, ou os slots Custom do firmware).

## Espectro por colunas: lado do PC pronto (`tools/espectro.py`)

Divide o áudio em zonas logarítmicas (por padrão 9 colunas de 2 teclas, 40 Hz a 12 kHz, graves no canto do Ctrl/Esc) e calcula a altura de cada uma (0 a 6 fileiras) a 60 quadros/s. Desenha a pré-visualização no terminal e, no teclado, manda o que o firmware original aceita hoje: a média das zonas como barra por fileiras.

```bash
python3 tools/espectro.py --largura 2
```

Quando existir um comando por coluna, basta escrever uma classe com `quadro(alturas)` e registrá-la em `DESTINOS`; o resto (captura, faixas, suavização) não muda.

## Emulador do firmware (`emu/`)

Roda a imagem de firmware do atualizador oficial instrução por instrução, sem tocar no teclado, e mede os LEDs nos pinos do chip emulado. Serve para testar patches antes de pensar em gravar qualquer coisa.

**Aviso:** a imagem que vem no atualizador é de uma placa irmã, com 21 zonas de LED; o K552-KRS real acende tecla por tecla (veja "Limites" no fim). O emulador reproduz o protocolo e o Music do teclado, mas não o display dele.

```bash
python3 emu/extrair_fw.py        # tira a imagem (32 KB) de dentro do atualizador; não vai para o git
python3 emu/teste_zonas.py       # 50 verificações: firmware original e com patch
python3 emu/emular.py "modo 2" "music 2 0x30"
python3 emu/emular.py --patch "zonas 3,0,0,1 3,2,0,1 3,2,1,1 3,2,1 3,2,1,3 3,3"
python3 tools/espectro.py --destino emulador        # visualizador de música no firmware emulado
```

### O que a imagem é

- Recurso PE `BIN/115` de `firmware/700N(0X3B4F)defineV9_20230316.exe`, sem criptografia. O `3B4F` do nome é a soma das 0x3000 palavras, e confere.
- CPU de 8 bits com acumulador, **instruções da família Elan EM78 alargadas para 16 bits** (registrador de 9 bits, literal de 8, salto de 13 e página no bit 7 do R10). A imagem guarda cada palavra com XOR `0xE000`. O chip é da China Resources Semico ("xike" = 矽科), vendido pela Shinetek como SX83099/SX93F93B e parecidos; não há datasheet público. O mais próximo documentado é o Elan EM78M611E, que tem o mesmo mapa (RD/RE = FIFO USB, RF = interrupções, vetor de interrupção em 0x0001).
- Palavras `0000–07FF`: bootloader de atualização por USB. `0800–2FFF`: aplicativo. `2FFF = A55A` é o marcador de "atualização em andamento".
- Nenhum emulador existente serve de base: não há núcleo EM78 em MAME, uCsim, Renode ou Ghidra. O mais parecido em estrutura é o modelo do SH68F90 no uCsim do projeto [smk](https://github.com/karstx/smk); o `emu/` segue a mesma ideia (MCU + placa + host USB que injeta SETUP/OUT), em Python puro.

### O que o emulador modela

| Parte | Como |
|---|---|
| CPU ([`emu/cpu.py`](../emu/cpu.py), [`emu/isa.py`](../emu/isa.py)) | todas as instruções usadas pela imagem, pilha, interrupções, leitura de flash (`F2rr`) |
| GPIO e teclas | portas 5–C com direção (IOC) e pull-ups; a matriz de teclas 6×18 está ligada aos pinos, mas não foi validada |
| Temporizador | TCC com estouro em RF.0 (o divisor real é desconhecido; só muda a escala de tempo) |
| USB | EP0 completo pelo par RD/RE: enumeração, descritores, `SET_REPORT`/`GET_REPORT` |
| EEPROM | 24Cxx por I2C em software (SDA = PA.3, SCL = PC.3); ajustes em `A0:00–0D` |
| LEDs | tempo aceso de cada canal medido nos pinos, normalizado pelo tempo do grupo |

`emu/desmonta.py [início] [fim]` desmonta qualquer trecho.

Conferido contra o teclado real: os descritores HID das duas interfaces saem **idênticos** aos de `captures/descriptors/`; as strings são "SEMICO" / "USB Gaming Keyboard"; o brilho 0/2/4 dá 33/64/100%; o Music 2 acende 1 a 6 fileiras nos níveis `10`…`64`; o Music 0 é um dimmer que sobe até `80` e volta a cair. Tudo isso bate com as medições por webcam das seções acima.

### Achados do firmware

- **O display são 21 canais de PWM por software**, em `RAM[A0..B4]`, numa matriz 5×5 de GPIO (5 grupos de 3 linhas em PB/PA/P9 × linhas P5.2–6). Os efeitos, o Music e o Custom escrevem só nesses 21 bytes. O firmware trata os canais como uma grade de fileiras com 4, 4, 4, 3, 4 e 2 zonas.
- **Music** (`07 23 45 67 89 MM LL 00`): `MM & 2 == 0` copia `LL` para as 21 zonas (valores acima de `80` são invertidos, daí o dimmer em triângulo); `MM & 2 != 0` acende de 0 a 6 grupos de zonas de baixo para cima, um a cada `0x10`, tudo a partir de `0x60`. Um temporizador (`RAM[EF]`) devolve o efeito normal quando os pacotes param.
- **Não existe quadro por tecla nesta imagem.** Dela só saem colunas de zonas (4 bandas × 6 alturas).
- Comandos do Feature Report 7 que o software oficial não usa neste modelo: `07 01 23 45 67` abre um envio para a EEPROM em `A2:00` (dados em pacotes `07 88` + 6 bytes, fim com `07 AB CD EF`); `07 76 54 32 10` abre outro em `A0:30` (pacotes `07 99`, fim `07 FE DC BA`); `07 F0 AA` liga um sinalizador cuja função não foi confirmada. Nenhum foi testado no teclado, e todos gravam na EEPROM.
- **`07 EE DD` nunca deve ser enviado:** grava o marcador e deixa o teclado no bootloader até uma atualização completa terminar.

### Patch de zonas ([`emu/patch_zonas.py`](../emu/patch_zonas.py))

65 palavras novas numa área de NOPs, mais um desvio no despacho de comandos. Acrescenta, com o mesmo temporizador do Music e sem gravar na EEPROM:

```
07 A0 p0 p1 p2 p3 p4 p5     quadro inteiro: 2 bits por zona (0 apagada, 1 fraca, 2 média, 3 cheia)
07 A1 II v0 v1 v2 v3 v4     5 valores crus de PWM (00..80) a partir da zona II
```

No emulador o patch passa em todos os testes: os comandos originais continuam iguais, os quadros aparecem nos pinos com o brilho esperado, índices fora da faixa não escrevem fora de `A0..B4`.

### Limites: a imagem não é o firmware deste teclado

Medido em 26/11/2026 com [`tools/zonas_cam.py`](../tools/zonas_cam.py) (teclado no dongle 2.4G, webcam): no **teclado real o Serpentine anda tecla por tecla**, com um rastro de umas 8 teclas, cerca de 10 teclas por segundo na velocidade 0, em ziguezague pelas fileiras (a fileira dos números da direita para a esquerda, a do QWERTY da esquerda para a direita passando por Del/End/PgDn, e assim por diante). Na imagem emulada o mesmo efeito anda em 21 passos, uma zona por vez. Logo:

- **O firmware de fábrica do K552-KRS tem display por tecla; a imagem do atualizador, não.** A imagem é uma compilação irmã da mesma plataforma (mesmo protocolo, mesmos descritores HID, mesma lógica de Music), feita para outra placa. O mesmo atualizador vem no pacote do AJAZZ AK992.
- Outras diferenças já vistas: a imagem se enumera como `1a2c:7f08` (o teclado é `7504`) e responde `07 01 00…` ao `GET_REPORT`, enquanto o teclado responde `07 00 04…`.
- **O hardware aceita barras por coluna de tecla.** O que falta é o firmware certo: o modelo de 21 zonas e o patch de zonas valem para a imagem, não para este teclado.
- **Nada aqui deve ser gravado no teclado.** Gravar esta imagem, com ou sem patch, trocaria o firmware por um de outra placa; não existe ferramenta de gravação, e não foi feita de propósito.
- O software oficial não oferece firmware para este modelo: em `layouts/kb-k600t.xml` o campo `<firmware url=".../keyboard-700/704K-7/firmware/" version="" file="">` vem vazio, e o `DeviceDriver.exe` procuraria `FirmwareUpdateTool-<versão>.exe` nesse endereço. Consultado em 26/11/2026: o servidor não lista o conteúdo (403), `firmware/` e `software/` não têm manifesto (`config.xml`, `version.xml`, `update.xml` dão 404) e nenhum nome provável de `FirmwareUpdateTool-*.exe` existe. A página oficial de downloads do K552-KRS (redragonshop.com) aparece na busca só com o software para Windows; não deu para abri-la daqui (o domínio não resolveu nesta rede). Ou seja: não há firmware deste modelo publicado por esse caminho.
- Na imagem, o canal 19 (zona de baixo à esquerda) é usado como LED indicador de modo quando está no cabo, então pisca sozinho.
- Não modelado: rádio 2.4G/Bluetooth, endpoints de interrupção (relatórios de tecla) e o relógio real do chip.

O que continua valendo para o teclado real: o conjunto de instruções, o desmontador, o emulador como bancada (basta trocar a imagem e ajustar a placa) e os comandos escondidos do Feature Report 7, que são candidatos a existir também no firmware de fábrica.
