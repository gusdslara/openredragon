#!/usr/bin/env python3
"""Roda o firmware do K552-KRS no emulador e mostra as 21 zonas de LED medidas nos pinos.

    python3 emu/emular.py [--patch] comando [comando ...]

Cada comando é um pacote do Feature Report 7 em hex ("07 ff ff 02 04 03 00 02") ou um atalho:
    modo M [brilho] [vel]      efeito do firmware            music M NIVEL      Music
    zonas v0,v1,...            quadro 07 A0 (só com --patch; níveis 0..3, 21 valores)
    espera MS                  deixa o firmware rodar (tempo emulado aproximado)
Exemplo:  python3 emu/emular.py --patch "modo 0" "zonas 3,0,3,0,3,0,3,0,3,0,3,0,3,0,3,0,3,0,3,0,3"
"""
import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import k552  # noqa: E402
import patch_zonas  # noqa: E402

INSTR_POR_MS = 3000        # escala de tempo aproximada (o relógio real do chip é desconhecido)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--patch", action="store_true", help="usa a imagem com o patch de zonas")
    ap.add_argument("--imagem", help="outra imagem de firmware")
    ap.add_argument("comandos", nargs="*")
    a = ap.parse_args()
    imagem = pathlib.Path(a.imagem) if a.imagem else k552.IMAGEM
    if not imagem.exists():
        sys.exit(f"falta {imagem}: rode python3 emu/extrair_fw.py")
    if a.patch:
        patch_zonas.SAIDA.write_bytes(patch_zonas.aplica(imagem.read_bytes())[0])
        imagem = patch_zonas.SAIDA
    k = k552.K552(imagem)
    print(f"ligando {imagem.name}...", end="", flush=True)
    k.liga()
    d = k.enumera()
    k.roda(500_000)
    print(f" pronto: USB {d['dispositivo'][9]:02x}{d['dispositivo'][8]:02x}:{d['dispositivo'][11]:02x}{d['dispositivo'][10]:02x},"
          f" modo {k.ram[0xFC]:02x}, brilho {k.ram[0xFD]}")
    for c in a.comandos or ["espera 0"]:
        p = c.replace(",", " ").split()
        if p[0] == "modo":
            ok = k.modo(*(int(x, 0) for x in p[1:]))
        elif p[0] == "music":
            ok = k.music(int(p[1], 0), int(p[2], 0))
        elif p[0] == "zonas":
            ok = k.feature(patch_zonas.empacota([int(x) for x in p[1:]]))
        elif p[0] == "espera":
            k.roda(int(float(p[1]) * INSTR_POR_MS))
            ok = True
        else:
            ok = k.feature([int(x, 16) for x in p])
        k.roda(120_000)
        k.brilho()
        k.roda(60_000)
        print(f"\n> {c}  ({'aceito' if ok else 'STALL'})   RAM das zonas: {k.zonas_ram().hex()}")
        print("\n".join(k552.desenha(k.brilho())))


if __name__ == "__main__":
    main()
