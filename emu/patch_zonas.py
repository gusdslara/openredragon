#!/usr/bin/env python3
"""Patch do firmware do K552-KRS: comando USB que escreve as 21 zonas de LED direto.

O firmware original só deixa o PC mandar um nível (Music), que ele espalha pelas zonas.
O patch acrescenta dois comandos ao mesmo Feature Report 7, tratados como o Music (valem
enquanto chegam pacotes; sem pacotes o efeito normal volta sozinho):

    07 A0 p0 p1 p2 p3 p4 p5     quadro inteiro, 2 bits por zona (zona i = bits 2*(i%4) de p[i//4]):
                                0 apagada, 1 fraca, 2 média, 3 cheia
    07 A1 II v0 v1 v2 v3 v4     5 valores crus de PWM (00..80) a partir da zona II (0..20)

Onde mexe (endereços em palavras):
    0E10  jmp 0052 -> jmp 1AFB    último teste do despacho de comandos ("byte 1 não é 23")
    1AFB  2 palavras              trampolim para a página 1 (eram NOPs de alinhamento)
    2E50  ~60 palavras            o tratador novo (era área de NOPs no fim do aplicativo)
O bootloader (0000-07FF) e a página do marcador de atualização (2F80-2FFF) não são tocados.

    python3 emu/patch_zonas.py [entrada.bin] [saida.bin]

ATENÇÃO: isto gera uma imagem para o EMULADOR. Não existe (ainda) ferramenta para gravá-la
no teclado, e gravar firmware modificado pode inutilizar o aparelho.
"""
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import isa  # noqa: E402

RAIZ = pathlib.Path(__file__).resolve().parent
ENTRADA = RAIZ / "fw/k552krs.bin"
SAIDA = RAIZ / "fw/k552krs-zonas.bin"

GANCHO, TRAMPOLIM, CODIGO = 0x0E10, 0x1AFB, 0x2E50
OP_QUADRO, OP_CRU = 0xA0, 0xA1
NIVEIS = (0x00, 0x10, 0x38, 0x80)        # PWM de cada valor de 2 bits
Z0, ZFIM = 0xA0, 0xB5                    # RAM das zonas: [A0, B5)
STATUS, RSR, IND, FIFO = 0x03, 0x04, 0x00, 0x0E
TMP_OP, TMP_N, TMP_V, TEMPO = 0x70, 0x84, 0x85, 0xEF   # temporários já usados só dentro da ISR USB
SAIR = 0x0052                            # fim comum dos comandos (página 0)


def monta_programa(origem, linhas):
    """Montador de duas passadas: linhas são rótulos (str terminada em ':') ou
    (mnemônico, a, b), onde `a` pode ser o nome de um rótulo."""
    rotulos, pc = {}, origem
    for l in linhas:
        if isinstance(l, str):
            rotulos[l[:-1]] = pc
        else:
            pc += 1
    palavras = []
    for l in linhas:
        if isinstance(l, str):
            continue
        m, a, b = (l + (None, None))[:3]
        if isinstance(a, str):
            a = rotulos[a] & 0x1FFF
        palavras.append(isa.monta(m, a, b))
    return palavras, rotulos


PROGRAMA = [
    ("MOV_AR", TMP_OP), ("XOR_AK", OP_QUADRO), ("JBC", STATUS, 2), ("JMP", "quadro"),
    ("MOV_AR", TMP_OP), ("XOR_AK", OP_CRU), ("JBC", STATUS, 2), ("JMP", "cru"),
    "sai:",
    ("BC", 0x10, 7), ("JMP", SAIR),

    "cru:",                                   # 07 A1 II v0..v4
    ("MOV_AR", FIFO), ("AND_AK", 0x1F), ("ADD_AK", Z0), ("MOV_RA", RSR),
    ("MOV_AK", 5), ("MOV_RA", TMP_N),
    "cru_laco:",
    ("MOV_AR", FIFO), ("MOV_RA", TMP_V),
    ("MOV_AK", ZFIM), ("SUB_AR", RSR), ("JBC", STATUS, 0), ("JMP", "fim"),   # ponteiro >= B5: para
    ("MOV_AR", TMP_V), ("MOV_RA", IND), ("INC", RSR),
    ("DJZ", TMP_N), ("JMP", "cru_laco"),
    "fim:",
    ("MOV_AK", 0xFA), ("MOV_RA", TEMPO),      # mesmo temporizador do Music
    ("JMP", "sai"),

    "quadro:",                                # 07 A0 p0..p5
    ("MOV_AK", Z0), ("MOV_RA", RSR),
    ("MOV_AK", 6), ("MOV_RA", TMP_OP),
    "q_byte:",
    ("MOV_AR", FIFO), ("MOV_RA", TMP_V),
    ("MOV_AK", 4), ("MOV_RA", TMP_N),
    "q_campo:",
    ("MOV_AK", ZFIM), ("SUB_AR", RSR), ("JBC", STATUS, 0), ("JMP", "fim"),
    ("MOV_AR", TMP_V), ("AND_AK", 3), ("TBL",),
    "tabela:",
    ("JMP", "n0"), ("JMP", "n1"), ("JMP", "n2"), ("JMP", "n3"),
    "n0:", ("MOV_AK", NIVEIS[0]), ("JMP", "grava"),
    "n1:", ("MOV_AK", NIVEIS[1]), ("JMP", "grava"),
    "n2:", ("MOV_AK", NIVEIS[2]), ("JMP", "grava"),
    "n3:", ("MOV_AK", NIVEIS[3]),
    "grava:",
    ("MOV_RA", IND), ("INC", RSR),
    ("RRC", TMP_V), ("RRC", TMP_V),
    ("DJZ", TMP_N), ("JMP", "q_campo"),
    ("DJZ", TMP_OP), ("JMP", "q_byte"),
    ("JMP", "fim"),
]


def aplica(imagem):
    rom = list(struct.unpack(f"<{len(imagem) // 2}H", imagem))
    nop, jmp_sair = isa.monta("NOP"), isa.monta("JMP", SAIR)
    codigo, rot = monta_programa(CODIGO, PROGRAMA)
    assert rot["tabela"] >> 8 == (rot["tabela"] + 3) >> 8, "a tabela do TBL cruzou um bloco de 256 palavras"
    assert CODIGO + len(codigo) <= 0x2F80, "o patch invadiu a página do marcador do bootloader"
    trampolim = [isa.monta("BS", 0x10, 7), isa.monta("JMP", CODIGO & 0x1FFF)]
    if rom[GANCHO] != jmp_sair:
        raise SystemExit(f"gancho em {GANCHO:04x}: esperava jmp 0052, achei {rom[GANCHO]:04x} (outra versão de firmware?)")
    for ini, bloco in ((TRAMPOLIM, trampolim), (CODIGO, codigo)):
        if any(w != nop for w in rom[ini:ini + len(bloco)]):
            raise SystemExit(f"área {ini:04x} não está livre (outra versão de firmware?)")
        rom[ini:ini + len(bloco)] = bloco
    rom[GANCHO] = isa.monta("JMP", TRAMPOLIM)
    return struct.pack(f"<{len(rom)}H", *rom), len(codigo)


def soma(imagem):
    """Soma de verificação que o fabricante põe no nome do atualizador (700N(0X3B4F)...)."""
    return sum(struct.unpack("<12288H", imagem[:0x6000])) & 0xFFFF


def empacota(niveis):
    """21 níveis 0..3 -> pacote 07 A0 ... (para quem manda o quadro)."""
    p = [0] * 6
    for i, v in enumerate(niveis[:21]):
        p[i // 4] |= (v & 3) << 2 * (i % 4)
    return [7, OP_QUADRO] + p


def main():
    ent = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ENTRADA
    sai = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else SAIDA
    original = ent.read_bytes()
    nova, n = aplica(original)
    sai.write_bytes(nova)
    mudou = sum(a != b for a, b in zip(original, nova))
    print(f"{sai}: {n} palavras de código novo, {mudou} bytes alterados")
    print(f"soma original {soma(original):04X}, nova {soma(nova):04X}")


if __name__ == "__main__":
    main()
