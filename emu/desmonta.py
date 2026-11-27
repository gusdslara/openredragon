#!/usr/bin/env python3
"""Desmonta a imagem do firmware.  python3 emu/desmonta.py [imagem] [inicio] [fim] (endereços em palavras, hex)"""
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import isa  # noqa: E402


def carrega(caminho=None):
    caminho = caminho or pathlib.Path(__file__).resolve().parent / "fw/k552krs.bin"
    d = pathlib.Path(caminho).read_bytes()
    return list(struct.unpack(f"<{len(d) // 2}H", d))


def main():
    arg = sys.argv[1:]
    rom = carrega(arg.pop(0) if arg and not all(c in "0123456789abcdefABCDEF" for c in arg[0]) else None)
    ini = int(arg[0], 16) if arg else 0
    fim = int(arg[1], 16) if len(arg) > 1 else 0x3000
    alvos = {}
    for pc, w in enumerate(rom[:0x3000]):
        m, a, _ = isa.decodifica(w)
        if m in ("CALL", "JMP"):
            alvos.setdefault(a, set()).add(m)
            alvos.setdefault(a | 0x2000, set()).add(m)
    for pc in range(ini, fim):
        w = rom[pc]
        marca = ("S" if "CALL" in alvos.get(pc, ()) else " ") + ("L" if "JMP" in alvos.get(pc, ()) else " ")
        print(f"{pc:04x} {marca} {w:04x}  {isa.texto(w, pagina=pc & 0x2000)}")


if __name__ == "__main__":
    main()
