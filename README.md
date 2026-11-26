# openredragon

Engenharia reversa do RGB do **Redragon Kumara Elite Pro Wireless** para controlá-lo pelo [OpenRGB](https://openrgb.org).

## Dispositivos encontrados (2026-11-25)

| Aparelho | VID:PID | Fabricante (USB) | Interfaces HID | OpenRGB |
|---|---|---|---|---|
| Kumara Elite Pro (cabo) | `1a2c:7504` | SEMICO "USB Gaming Keyboard" | if0 teclado (8 B) · if1 composto: consumer, system, **0xFF00** (IDs 3–6) e **0xFF01 Report ID 7** (Feature/Output de 7 B) | ❌ não suportado |
| Kumara Elite Pro (dongle 2.4G) | `1a2c:7fff` | "2.4G Wireless Device" | if0 teclado · if1 mouse/consumer · **if2 vendor 0xFF01**, Input/Output de 64 B (EP 0x83 IN / 0x04 OUT) | ❌ não suportado |
| "Receiver Update" | `1a34:f517` | ACRUX | if0 vendor 0xFF00, 64 B | — (provável atualizador de firmware de um receptor) |
| M813 Pro Wireless (dongle) | `25a7:fa7c` | Compx | mouse + teclado | ✅ detectado como **Redragon M914 NIX (Wireless)** (mesmo PID) |

Os descritores HID brutos estão em [`captures/descriptors/`](captures/descriptors/); decodifique com `python3 tools/hid_desc.py captures/descriptors/*.bin`.

### Hipóteses

- **Com fio:** o RGB provavelmente vai por `SET_REPORT` Feature/Output com **Report ID 7** (página 0xFF01), em pacotes de 8 bytes (ID + 7). Pacotes curtos assim costumam ser comandos (modo/cor/brilho), e um mapa por tecla seria enviado em vários blocos.
- **2.4G:** o canal de 64 B na if2 (0xFF01) deve repassar os mesmos comandos ao teclado, talvez com um cabeçalho a mais.
- O VID `1a2c` também aparece no **Red Square Keyrox** (já suportado pelo OpenRGB), mas aquele usa Feature Reports de 520 B na página 0xFF00. **É outro protocolo**, então serve só de modelo de código.

### Achados da sondagem (2026-11-25)

- **Feature report do cabo:** sempre devolve `07 00 04 00 00 00 00 00`, qualquer que seja o Report ID pedido (os IDs pares falham com EPIPE). Parece um buffer de status fixo, talvez a resposta do último comando.
- **Dongle (if2):** não tem feature reports, só o canal interrupt de 64 B.
- **Atalhos Fn de iluminação** (no cabo): geram só relatórios de teclado vazios (`00 00 00…`) e **nada no canal vendor**. O efeito é trocado no próprio firmware e o PC não é avisado. Captura: [`captures/listen-fn-effects.txt`](captures/listen-fn-effects.txt).
- Conclusão: os comandos de RGB só vão aparecer capturando o software oficial.

## Protocolo descoberto (cabo, 1a2c:7504)

Captura: [`captures/01-modos-brilho-velocidade-cabo.pcap`](captures/01-modos-brilho-velocidade-cabo.pcap) (software oficial **K552-KRS v1.0.4.4**).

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

Captura: [`captures/02-music-cabo-bus3.pcap`](captures/02-music-cabo-bus3.pcap) (barramento 3 inteiro; o teclado é o endereço 112).

O software **não manda cor por tecla**: a cada intervalo (33/66/99 ms, o "Frequency Rate") ele manda só o nível do áudio, e o firmware desenha o efeito:

```
07 23 45 67 89 MM LL 00
   └─assinatura─┘ │  └─ nível do áudio, só valores pares (visto de 00 a 2e)
                  └──── modo do Music: 01 ou 02
```

Logo, o Music Sync no Linux é só medir o volume e mandar esse pacote: [`tools/musicsync.py`](tools/musicsync.py). **Testado e funcionando** (2026-11-25): o teclado reage à música tocada no Linux.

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

[`tools/send.py`](tools/send.py) manda o comando de efeito: `python3 tools/send.py <modo> [brilho] [velocidade]` (ex.: `send.py 2 4 4` = Breathing no máximo, confirmado), ou `send.py raw 07 ...` para pacotes arbitrários.

Ainda falta descobrir se existe cor por tecla (o modo `01` nunca usado é o candidato).

## OpenRGB (controlador pronto, modos de hardware)

Código em [`openrgb/`](openrgb/) (`Controllers/RedragonKumaraController` no OpenRGB). Detecta o cabo (`1a2c:7504`, if1, página `0xFF01`) e o dongle (`1a2c:7fff`, if2). Tem os 19 efeitos do software, mais **Rainbow Static** (`0x14`), **Custom (WASD preset)** (modo `01`, slot 2) e **Off** (modo `01`, slot 1 vazio). Brilho e velocidade vão de 0 a 4, e 0 é o mais lento. Ainda não tem cor por tecla (Direct).

Testado em 2026-11-26 pela webcam: modos, Off, brilho (Static 0→100%) e velocidade (Breathing) funcionando pela CLI do OpenRGB compilado.

```bash
cd ref/OpenRGB && cp -r ../../openrgb Controllers/RedragonKumaraController   # se ainda não estiver lá
mkdir -p build && cd build && qmake6 ../OpenRGB.pro CONFIG+=release && make -j10
./openrgb                     # interface gráfica
./openrgb -d 0 -m Breathing -b 100 -s 50
```

Cuidado no build: depois de rodar o `qmake6` de novo, apague `build/openrgb` e `build/openrgb.gch`. O cabeçalho pré-compilado se chama `openrgb`, o mesmo nome do binário, e o gcc tenta incluir o binário.

### Slots Custom e bytes extras (cabo)

Teste guiado: [`tools/explorar.py`](tools/explorar.py), log em [`captures/explorar-log.txt`](captures/explorar-log.txt).

- `07 ff ff 01 BB SS NN 02`: modo Custom com o **slot NN** gravado no firmware. Slot 1 vem vazio (tudo apagado). Slots 2 e 3 trazem um preset de fábrica: WASD e Esc em vermelho, setas em roxo.
- Byte 6 ≠ 0 no Breathing dá um breathing de cor fixa. Byte 7 = 0 vira rainbow estático, igual ao modo `0x14`.
- No modo `0x14` o brilho é ignorado.

### Cor por tecla: o que já se sabe

- **Dongle 2.4G** (captura [`04-dongle.pcap`](captures/04-dongle.pcap)):
  - Modo: `bb aa 99 88 aa MM BB SS 00 00 02`.
  - Quadro: 8 blocos `8b LEN OFF_LO OFF_HI` + 110 LEDs × `R G B FF`.
  - O modo `01` pelo dongle apaga o teclado, então o comando chega. O byte 8 do pacote é o slot (byte 8 = 2 mostra o preset WASD, como no cabo).
  - **Os quadros `8b` não têm efeito neste teclado.** Testado com a webcam (26/11/2026): modos `00`, `01` e `02`, formatos `8b` (RGBFF) e `f0 f4 01` + `f1` (RGB), bytes 8 e 10 variados, quadros em branco, ciano, verde, azul e vermelho, e quadro parcial. No modo `02` o teclado só faz o Breathing normal; na captura o software mandava os quadros nesse modo, mas o KRS os ignora. Teste automático pela webcam: [`tools/dongle_auto.py`](tools/dongle_auto.py).
- **DeviceDriver.exe** tem um segundo formato:
  - Init `f0 f4 01`, depois 6 blocos `f1 LEN OFF_LO OFF_HI` + 110 × `R G B` (funções `0x4255a0` e `0x43caa0`), sempre 64 bytes com Report ID 0.
  - **No cabo isso não funciona:** o teclado aceita alguns pacotes e depois o endpoint de controle trava (EPROTO). Só volta com um reset USB (`USBDEVFS_RESET` no `/dev/bus/usb/...`).
  - Não use [`tools/cabo_quadro.py`](tools/cabo_quadro.py) sem saber disso.
- **Cabo:** só existe o report 7 (8 bytes). A função que manda `07 f1` + `07 00` × 27 é o upload de **macros**, não de luz. No XML do software, o modo Custom vem comentado para este modelo.

### Webcam como sensor

Com o Kamoso aberto, a câmera fica no PipeWire. Os scripts abaixo leem dela sem fechar o app:

- [`tools/cam.sh`](tools/cam.sh): uma foto.
- [`tools/camseq.py`](tools/camseq.py): brilho médio quadro a quadro, útil para medir velocidade e brilho.
- [`tools/camred.py`](tools/camred.py): cor e saturação das teclas acesas.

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
- `vm/`: Windows em Docker (`compose.yml`) ou QEMU manual (`vm.sh`)
- `udev/`: regras de permissão
- `captures/`: descritores e capturas USB
- `ref/`: clone esparso do OpenRGB para consulta (ignorado no git)

## Windows em Docker (recomendado)

[`vm/compose.yml`](vm/compose.yml) usa o [dockur/windows](https://github.com/dockur/windows), que baixa a ISO sozinho e repassa o teclado para o Windows.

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

Só usa comandos já conhecidos (modo, brilho, slot e nível do Music); nada é gravado no teclado.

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
