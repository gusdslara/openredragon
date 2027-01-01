# openredragon

Reverse engineering of the RGB lighting of the **Redragon Kumara Elite Pro Wireless (K552-KRS)** on Linux: the USB protocol (cable and 2.4G dongle), an [OpenRGB](https://openrgb.org) controller, and a music visualizer that drives the keyboard from whatever is playing on the PC.

Nothing here flashes or modifies the keyboard firmware. Every tool only sends the same lighting commands as the vendor software.

| Device | USB ID | Interface used |
|---|---|---|
| Keyboard, wired | `1a2c:7504` | if1, usage page `0xFF01`, Feature report ID 7 (8 bytes) |
| Keyboard, 2.4G dongle | `1a2c:7fff` | if2, usage page `0xFF01`, 64-byte output reports |

## Status

| Feature | Wired | 2.4G dongle |
|---|---|---|
| 19 hardware effects, Rainbow Static, WASD preset, Off | yes | yes |
| Brightness (0 to 4) and speed (0 to 4) | yes | yes |
| Music effects (level sent by the PC, drawn by the firmware) | yes | no (the firmware only accepts it over USB) |
| Color selection | no | no |
| Per-key / per-column control | no | no |

The LEDs have a fixed color per column (red on the left to purple on the right), so every effect comes out in the hardware rainbow and there is no color to set. No known command addresses single keys or columns; what was tried is in the [notes](docs/NOTAS.md).

## Protocol

Wired, `SET_REPORT` Feature, report ID 7:

```
07 FF FF MM BB SS SL 02      mode MM, brightness BB (0-4), speed SS (0-4), custom slot SL
07 23 45 67 89 EE LL 00      Music: effect EE, level LL
```

- Modes `00` to `13` are the effects of the vendor software and `14` is a static rainbow. Mode `01` is Custom: slot 1 is empty (keyboard off), slots 2 and 3 hold the WASD + arrows preset.
- Music effect `01` opens from the center outwards (all keys lit at level `0x28`). Effects with bit 1 set draw a bar that rises row by row (all 6 rows at `0x64`). The others dim the whole keyboard with the level (peak at `0x80`).
- The keyboard takes one report every 2 ms or so; reports sent back to back can fail with `EPROTO`.
- In the emulator (firmware of a sibling board), every mode command is written to EEPROM and Music level packets are not. This was not checked with a power cycle on the real keyboard; assume it holds and do not stream mode changes.

Dongle, 64-byte output report on interface 2:

```
BB AA 99 88 AA MM BB SS SL 00 02
```

## Quick start

Access without root:

```bash
sudo cp udev/60-openredragon.rules /etc/udev/rules.d/ && sudo udevadm control --reload && sudo udevadm trigger
```

Set an effect (wired): mode number, then brightness and speed. This one is Breathing (`02`) at full brightness:

```bash
python3 tools/send.py 2 4 3
```

Music visualizer (wired, needs `parec` from PulseAudio/PipeWire and NumPy):

```bash
python3 tools/visualizer.py --efeito barra
```

Other effects: `pulso`, `centro`, `duplo`. `--faixa grave|medio|agudo|tudo` picks the frequency band.

Spectrum preview in the terminal, 9 bands of 2 key columns each (the keyboard itself only gets the average as a row bar):

```bash
python3 tools/espectro.py --destino tela
```

## OpenRGB controller

[`openrgb/`](openrgb/) is a controller for OpenRGB (`Controllers/RedragonKumaraController`). It detects both the cable and the dongle and exposes the hardware effects with brightness and speed. Wired, it adds a Direct mode that works as a level meter for the Effects plugin (one bar of rows, not per-key color) and, on Linux, three Music Visualizer modes that follow the default audio output (PulseAudio/PipeWire, `libpulse-simple` loaded at runtime) while OpenRGB is running. Three more, **Music Bars + Dripping Ripples**, **Music Bars + Ripples Shining** and **Music Bars + Shadow Disappear**, draw the bars while something plays and fall back to that reactive effect after 2 s of silence, so the keys still light up when pressed (the firmware cannot show both at once). Entering Direct or a Music mode replaces the effect stored in the keyboard.

The dongle ID `1a2c:7fff` belongs to a generic Semico receiver that other brands also use (AULA S98, Langtu L98, AOC GK210), so another keyboard can show up as a Kumara.

A ready-to-build tree is on the `redragon-kumara` branch of [gusdslara/OpenRGB](https://github.com/gusdslara/OpenRGB). To build it from an OpenRGB checkout instead:

```bash
cp -r openrgb /path/to/OpenRGB/Controllers/RedragonKumaraController
cd /path/to/OpenRGB && mkdir -p build && cd build && qmake6 ../OpenRGB.pro CONFIG+=release && make -j"$(nproc)"
./openrgb --list-devices
```

This controller is not part of upstream OpenRGB. A reduced version meant for upstream (wired, hardware effects only) is on the `add-redragon-kumara` branch of the same fork; see [docs/UPSTREAM.md](docs/UPSTREAM.md).

## Mouse: Redragon M813 RGB PRO (work in progress)

| Device | USB ID | Interface used |
|---|---|---|
| Mouse, wired | `25a7:fa7b` | if1, usage page `0xFF02`, Feature report 8 (17 bytes) out, Input report 9 in |
| Mouse, 2.4G receiver | `25a7:fa7c` | same |
| CompX bootloader | `25a7:fabc` | Feature report 6 / Input report 7 (48 bytes) |

Areson / CompX CX52850 platform, the same protocol as the Redragon M693 documented by [redragon-mouse-linux](https://github.com/rajchauhan28/redragon-mouse-linux): `08 CMD 00 AH AL LEN D0..D9 CHK`, `CHK = 0x55 - sum`, command `07` writes configuration memory, `08` reads it, `0A` is an unsolicited event when the DPI button is pressed. Main lighting group at `0xA0` (bottom LED), DPI stage colors at `0x2C` (the scroll wheel shows the active stage's color).

[`openrgb/RedragonM813Controller/`](openrgb/RedragonM813Controller/) adds two OpenRGB devices: the bottom LED (hardware effects, Direct for the Effects plugin, Music) and the DPI stage colors. Pressing the DPI button shows the new stage color on the bottom LED for 1.2 s, then it returns to the current effect. Copy it to `Controllers/RedragonM813Controller` and remove `0xFA7B`/`0xFA7C` from `AresonControllerDetect.cpp`, which otherwise detects the same mouse as "M914 NIX" (this breaks support for a real M914, so it is for personal builds only).

- The mouse has no live color command: every write goes to flash (about 80 ms each). Direct and Music only write when the color changes, at most every 100 ms, but long sessions of software effects still wear the flash. The driver can also rewrite the lighting at startup, without any user action, when the stored speed is not in its table or the mouse does not answer the first read.
- **Never send commands `0x0B`, `0x0C` or `0x0D`.** One of them puts the mouse in the CompX bootloader, and it only leaves after a full firmware flash. See [`captures/m813/BOOTLOADER.md`](captures/m813/BOOTLOADER.md).

## Repository layout

| Path | Contents |
|---|---|
| `openrgb/` | OpenRGB controller |
| `tools/` | Python tools: send commands, visualizers, USB capture, webcam measurements |
| `emu/` | Emulator and disassembler for the firmware image shipped in the vendor updater (research only, see the notes) |
| `captures/` | HID descriptors, USB captures of the vendor software, test logs |
| `udev/` | udev rules |
| `vm/` | Windows VM setup used to capture the vendor software |
| `docs/NOTAS.md` | Full investigation notes (Portuguese) |

The firmware image is not included; `emu/extrair_fw.py` extracts it from the vendor updater if you have it. That image belongs to a sibling board with 21 LED zones, not to this keyboard, and must not be flashed to it.

## Disclaimer

Not affiliated with Redragon. Tested on a single K552-KRS. Use at your own risk.

## License

GPL-2.0-or-later, the same as OpenRGB. See [LICENSE](LICENSE).
