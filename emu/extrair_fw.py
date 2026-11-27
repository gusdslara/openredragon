#!/usr/bin/env python3
"""Extrai a imagem de firmware (32 KB) de dentro do atualizador oficial.

O atualizador "700N(0X3B4F)defineV9_20230316.exe" guarda a imagem inteira,
sem criptografia nem compressão, no recurso PE BIN/115. A imagem não vai para
o git (é da Redragon); este script a recria a partir do instalador.

    python3 emu/extrair_fw.py [atualizador.exe] [saida.bin]
"""
import hashlib
import pathlib
import struct
import sys

RAIZ = pathlib.Path(__file__).resolve().parent
PADRAO_EXE = (RAIZ.parent / "vm/shared/Redragon  K552-KRS  MECHANICAL GAMING KEYBOARD"
              / "firmware/700N(0X3B4F)defineV9_20230316.exe")
PADRAO_BIN = RAIZ / "fw/k552krs.bin"
SHA256 = "d9b3ef8c78ed14c72ddaf951644b760ff78b77754116ff2e092fc57178fb0fa6"


def recursos(d):
    """Gera (caminho, offset, tamanho) de cada recurso do PE."""
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    tab = pe + 24 + struct.unpack_from("<H", d, pe + 20)[0]
    for i in range(nsec):
        nome, _, va, _, off = struct.unpack_from("<8sIIII", d, tab + i * 40)
        if nome.rstrip(b"\0") == b".rsrc":
            break
    else:
        raise SystemExit("PE sem seção .rsrc")

    def anda(rel, caminho):
        nn, ni = struct.unpack_from("<HH", d, off + rel + 12)
        for i in range(nn + ni):
            nome, filho = struct.unpack_from("<II", d, off + rel + 16 + i * 8)
            if nome & 0x80000000:
                p = off + (nome & 0x7FFFFFFF)
                n = struct.unpack_from("<H", d, p)[0]
                nome = d[p + 2:p + 2 + n * 2].decode("utf-16le")
            if filho & 0x80000000:
                yield from anda(filho & 0x7FFFFFFF, caminho + [str(nome)])
            else:
                rva, tam = struct.unpack_from("<II", d, off + filho)
                yield "/".join(caminho + [str(nome)]), rva - va + off, tam

    yield from anda(0, [])


def main():
    exe = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else PADRAO_EXE
    saida = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else PADRAO_BIN
    d = exe.read_bytes()
    for caminho, pos, tam in recursos(d):
        if caminho.startswith("BIN/") and tam == 0x8000:
            img = d[pos:pos + tam]
            break
    else:
        raise SystemExit("recurso BIN de 32768 bytes não encontrado")
    h = hashlib.sha256(img).hexdigest()
    saida.parent.mkdir(parents=True, exist_ok=True)
    saida.write_bytes(img)
    aviso = "" if h == SHA256 else "  (ATENÇÃO: difere da versão V9_20230316 analisada)"
    print(f"{caminho}: {tam} bytes -> {saida}\nsha256 {h}{aviso}")


if __name__ == "__main__":
    main()
