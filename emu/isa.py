"""Conjunto de instruções do MCU do K552-KRS.

Núcleo de 8 bits com acumulador, semântica da família Elan EM78, alargado para
palavras de 16 bits (little-endian na imagem): registrador de 9 bits, literal de
8 bits, endereço de CALL/JMP de 13 bits. A imagem guarda cada palavra com os três
bits de cima invertidos (XOR 0xE000), então NOP = 0xE000 e flash apagada (0xFFFF)
não é uma instrução válida de propósito.

decodifica(palavra) -> (mnemônico, a, b)
"""

XOR = 0xE000

# Operações com registrador: índice = bits 13..9 da palavra "natural".
OPS_REG = [
    None, "MOV_RA", "CLRA", "CLR", "SUB_AR", "SUB_RA", "DECA", "DEC",
    "OR_AR", "OR_RA", "AND_AR", "AND_RA", "XOR_AR", "XOR_RA", "ADD_AR", "ADD_RA",
    "MOV_AR", "MOV_RR", "COMA", "COM", "INCA", "INC", "DJZA", "DJZ",
    "RRCA", "RRC", "RLCA", "RLC", "SWAPA", "SWAP", "JZA", "JZ",
]
OPS_BIT = ["BC", "BS", "JBC", "JBS"]
OPS_LIT = {0xC0: "MOV_AK", 0xC8: "OR_AK", 0xD0: "AND_AK", 0xD8: "XOR_AK",
           0xE0: "RETL", 0xE8: "SUB_AK", 0xF8: "ADD_AK"}
OPS_ZERO = {0x00: "NOP", 0x01: "DAA", 0x02: "CONTW", 0x03: "SLEP", 0x04: "WDTC",
            0x20: "ENI", 0x21: "DISI", 0x22: "RET", 0x23: "RETI", 0x24: "CONTR",
            0x40: "TBL"}

# Instruções que pulam a próxima quando a condição vale.
PULA = {"JBC", "JBS", "DJZ", "DJZA", "JZ", "JZA"}


def decodifica(palavra):
    t = palavra ^ XOR
    topo = t >> 13
    if topo < 2:
        op, r = (t >> 9) & 0x1F, t & 0x1FF
        if op == 0:
            if r in OPS_ZERO:
                return OPS_ZERO[r], None, None
            if 0x05 <= r <= 0x1F:
                return "IOW", r, None
            if 0x25 <= r <= 0x3F:
                return "IOR", r - 0x20, None
            return "???", palavra, None
        return OPS_REG[op], r, None
    if topo < 4:
        return OPS_BIT[(t >> 12) & 3 ^ 0], t & 0x1FF, (t >> 9) & 7
    if topo == 4:
        return "CALL", t & 0x1FFF, None
    if topo == 5:
        return "JMP", t & 0x1FFF, None
    nome = OPS_LIT.get(t >> 8)
    if nome:
        return nome, t & 0xFF, None
    return "???", palavra, None


FORMATO = {
    "MOV_RA": "mov  {r}, a", "CLRA": "clr  a", "CLR": "clr  {r}",
    "SUB_AR": "sub  a, {r}", "SUB_RA": "sub  {r}, a", "DECA": "deca {r}", "DEC": "dec  {r}",
    "OR_AR": "or   a, {r}", "OR_RA": "or   {r}, a", "AND_AR": "and  a, {r}", "AND_RA": "and  {r}, a",
    "XOR_AR": "xor  a, {r}", "XOR_RA": "xor  {r}, a", "ADD_AR": "add  a, {r}", "ADD_RA": "add  {r}, a",
    "MOV_AR": "mov  a, {r}", "MOV_RR": "mov  {r}, {r}", "COMA": "coma {r}", "COM": "com  {r}",
    "INCA": "inca {r}", "INC": "inc  {r}", "DJZA": "djza {r}", "DJZ": "djz  {r}",
    "RRCA": "rrca {r}", "RRC": "rrc  {r}", "RLCA": "rlca {r}", "RLC": "rlc  {r}",
    "SWAPA": "swapa {r}", "SWAP": "swap {r}", "JZA": "jza  {r}", "JZ": "jz   {r}",
    "BC": "bc   {r}.{b}", "BS": "bs   {r}.{b}", "JBC": "jbc  {r}.{b}", "JBS": "jbs  {r}.{b}",
    "MOV_AK": "mov  a, #{k}", "OR_AK": "or   a, #{k}", "AND_AK": "and  a, #{k}",
    "XOR_AK": "xor  a, #{k}", "RETL": "retl #{k}", "SUB_AK": "sub  a, #{k}", "ADD_AK": "add  a, #{k}",
    "IOW": "iow  ioc{n}", "IOR": "ior  ioc{n}",
}


def texto(palavra, nomes=None, pagina=0):
    """Instrução em texto. `nomes` mapeia registrador -> nome simbólico."""
    m, a, b = decodifica(palavra)
    if m in ("CALL", "JMP"):
        return f"{m.lower():4} {a | pagina:04x}"
    if m == "???":
        return f"dw   {palavra:04x}"
    f = FORMATO.get(m)
    if f is None:
        return m.lower()
    r = (nomes or {}).get(a, f"[{a:02x}]") if a is not None else ""
    return f.format(r=r, b=b, k=f"{a:02x}" if a is not None else "", n=f"{a:x}" if a is not None else "")


def monta(m, a=None, b=None):
    """Inverso de decodifica(): monta uma palavra a partir do mnemônico e operandos."""
    if m in OPS_REG:
        t = OPS_REG.index(m) << 9 | (a or 0)
    elif m in OPS_BIT:
        t = 0x4000 | OPS_BIT.index(m) << 12 | b << 9 | a
    elif m == "CALL":
        t = 0x8000 | a & 0x1FFF
    elif m == "JMP":
        t = 0xA000 | a & 0x1FFF
    elif m == "IOW":
        t = a
    elif m == "IOR":
        t = 0x20 | a
    else:
        for k, v in OPS_LIT.items():
            if v == m:
                t = k << 8 | a
                break
        else:
            t = {v: k for k, v in OPS_ZERO.items()}[m]
    w = t ^ XOR
    assert decodifica(w) == (m, a, b), (m, a, b, decodifica(w))
    return w
