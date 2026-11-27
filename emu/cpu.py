"""Núcleo da CPU do K552-KRS (ver isa.py). Só o processador: registradores especiais,
portas e periféricos ficam na placa (k552.py), que sobrescreve le()/escreve()/iow()/ior().

Convenções confirmadas pelo próprio firmware:
  - R0 = acesso indireto pelo R4; R2 = byte baixo do PC; R3 = STATUS (C=bit0, DC=bit1, Z=bit2).
  - SUB A,R faz A = R - A, com C=1 quando não há empréstimo.
  - JMP/CALL têm 13 bits; o bit 7 do R10 escolhe a página de 8K palavras.
  - TBL soma A ao byte baixo do PC (salto por tabela dentro do bloco de 256 palavras).
  - Vetor de reset na palavra 0, de interrupção na palavra 1; pilha de retorno em hardware.
  - 0xF2rr (natural): lê um byte da flash apontado por R2C/R2D para o registrador rr.
"""
import struct

import isa

C, DC, Z = 1, 2, 4


class CPU:
    def __init__(self, imagem):
        n = len(imagem) // 2
        self.rom = list(struct.unpack(f"<{n}H", imagem))
        self.dec = [isa.decodifica(w) for w in self.rom]
        self.reset()

    def reset(self):
        self.ram = bytearray(0x200)
        self.ioc = bytearray(0x40)
        self.a = self.pc = self.cont = 0
        self.pilha = []
        self.ie = False
        self.n = 0                      # instruções executadas (relógio do emulador)
        self.dormindo = False

    # --- pontos de extensão da placa ---
    def le(self, r):
        return self.ram[r]

    def escreve(self, r, v):
        self.ram[r] = v

    def iow(self, r, v):
        self.ioc[r] = v

    def ior(self, r):
        return self.ioc[r]

    # --- acesso a registradores ---
    def rd(self, r):
        if r == 0:
            r = self.ram[4]
        if r >= 0x20:
            return self.ram[r]
        if r == 2:
            return self.pc & 0xFF
        if r in (3, 4):
            return self.ram[r]
        return self.le(r)

    def wr(self, r, v):
        v &= 0xFF
        if r == 0:
            r = self.ram[4]
        if r >= 0x20 or r in (3, 4):
            self.ram[r] = v
        elif r == 2:
            self.pc = (self.pc & ~0xFF) | v
        else:
            self.escreve(r, v)

    def _z(self, v):
        if v & 0xFF:
            self.ram[3] &= ~Z
        else:
            self.ram[3] |= Z

    def _soma(self, x, y):
        r = x + y
        f = self.ram[3] & ~7
        if r > 0xFF:
            f |= C
        if (x & 15) + (y & 15) > 15:
            f |= DC
        if not r & 0xFF:
            f |= Z
        self.ram[3] = f
        return r & 0xFF

    def _sub(self, x, y):
        r = x - y
        f = self.ram[3] & ~7
        if r >= 0:
            f |= C
        if (x & 15) >= (y & 15):
            f |= DC
        if not r & 0xFF:
            f |= Z
        self.ram[3] = f
        return r & 0xFF

    def interrompe(self):
        self.pilha.append(self.pc)
        self.pc = 1
        self.ie = False
        self.dormindo = False

    def passo(self):
        pc = self.pc
        m, a, b = self.dec[pc]
        self.pc = pc + 1
        self.n += 1
        if m == "MOV_AK":
            self.a = a
        elif m == "MOV_RA":
            self.wr(a, self.a)
        elif m == "MOV_AR":
            self.a = v = self.rd(a)
            self._z(v)
        elif m == "JMP":
            self.pc = a | (self.ram[0x10] & 0x80) << 6
        elif m == "JBS":
            if self.rd(a) >> b & 1:
                self.pc += 1
        elif m == "JBC":
            if not self.rd(a) >> b & 1:
                self.pc += 1
        elif m == "CALL":
            self.pilha.append(self.pc)
            self.pc = a | (self.ram[0x10] & 0x80) << 6
        elif m == "RET":
            self.pc = self.pilha.pop()
        elif m == "RETL":
            self.a = a
            self.pc = self.pilha.pop()
        elif m == "BS":
            self.wr(a, self.rd(a) | 1 << b)
        elif m == "BC":
            self.wr(a, self.rd(a) & ~(1 << b))
        elif m in ("NOP", "WDTC"):
            pass
        elif m == "XOR_AK":
            self.a ^= a
            self._z(self.a)
        elif m == "AND_AK":
            self.a &= a
            self._z(self.a)
        elif m == "OR_AK":
            self.a |= a
            self._z(self.a)
        elif m == "ADD_AK":
            self.a = self._soma(self.a, a)
        elif m == "SUB_AK":
            self.a = self._sub(a, self.a)
        elif m == "SUB_AR":
            self.a = self._sub(self.rd(a), self.a)
        elif m == "SUB_RA":
            self.wr(a, self._sub(self.rd(a), self.a))
        elif m == "ADD_AR":
            self.a = self._soma(self.rd(a), self.a)
        elif m == "ADD_RA":
            self.wr(a, self._soma(self.rd(a), self.a))
        elif m == "CLR":
            self.wr(a, 0)
            self.ram[3] |= Z
        elif m == "CLRA":
            self.a = 0
            self.ram[3] |= Z
        elif m == "INC":
            v = self.rd(a) + 1 & 0xFF
            self.wr(a, v)
            self._z(v)
        elif m == "INCA":
            self.a = self.rd(a) + 1 & 0xFF
            self._z(self.a)
        elif m == "DEC":
            v = self.rd(a) - 1 & 0xFF
            self.wr(a, v)
            self._z(v)
        elif m == "DECA":
            self.a = self.rd(a) - 1 & 0xFF
            self._z(self.a)
        elif m == "DJZ":
            v = self.rd(a) - 1 & 0xFF
            self.wr(a, v)
            if not v:
                self.pc += 1
        elif m == "DJZA":
            self.a = self.rd(a) - 1 & 0xFF
            if not self.a:
                self.pc += 1
        elif m == "JZ":
            v = self.rd(a) + 1 & 0xFF
            self.wr(a, v)
            if not v:
                self.pc += 1
        elif m == "JZA":
            self.a = self.rd(a) + 1 & 0xFF
            if not self.a:
                self.pc += 1
        elif m == "XOR_AR":
            self.a ^= self.rd(a)
            self._z(self.a)
        elif m == "XOR_RA":
            v = self.rd(a) ^ self.a
            self.wr(a, v)
            self._z(v)
        elif m == "AND_AR":
            self.a &= self.rd(a)
            self._z(self.a)
        elif m == "AND_RA":
            v = self.rd(a) & self.a
            self.wr(a, v)
            self._z(v)
        elif m == "OR_AR":
            self.a |= self.rd(a)
            self._z(self.a)
        elif m == "OR_RA":
            v = self.rd(a) | self.a
            self.wr(a, v)
            self._z(v)
        elif m == "COM":
            v = self.rd(a) ^ 0xFF
            self.wr(a, v)
            self._z(v)
        elif m == "COMA":
            self.a = self.rd(a) ^ 0xFF
            self._z(self.a)
        elif m == "MOV_RR":
            v = self.rd(a)
            self.wr(a, v)
            self._z(v)
        elif m in ("RRC", "RRCA"):
            v = self.rd(a)
            r = v >> 1 | (self.ram[3] & 1) << 7
            self.ram[3] = self.ram[3] & ~1 | v & 1
            if m == "RRC":
                self.wr(a, r)
            else:
                self.a = r
        elif m in ("RLC", "RLCA"):
            v = self.rd(a)
            r = (v << 1 | self.ram[3] & 1) & 0xFF
            self.ram[3] = self.ram[3] & ~1 | v >> 7
            if m == "RLC":
                self.wr(a, r)
            else:
                self.a = r
        elif m in ("SWAP", "SWAPA"):
            v = self.rd(a)
            r = (v << 4 | v >> 4) & 0xFF
            if m == "SWAP":
                self.wr(a, r)
            else:
                self.a = r
        elif m == "TBL":
            self.pc = self.pc & ~0xFF | self.pc + self.a & 0xFF
        elif m == "IOW":
            self.iow(a, self.a)
        elif m == "IOR":
            self.a = self.ior(a)
        elif m == "RETI":
            self.pc = self.pilha.pop()
            self.ie = True
        elif m == "ENI":
            self.ie = True
        elif m == "DISI":
            self.ie = False
        elif m == "CONTW":
            self.cont = self.a
        elif m == "CONTR":
            self.a = self.cont
        elif m == "SLEP":
            self.dormindo = True
        elif m == "???" and (self.rom[pc] ^ isa.XOR) >> 8 == 0xF2:
            alto = self.ram[0x2C]
            palavra = self.rom[(alto & 0x3F) << 8 | self.ram[0x2D]]
            self.wr(self.rom[pc] & 0xFF, palavra >> 8 if alto & 0x80 else palavra & 0xFF)
        else:
            raise RuntimeError(f"instrução desconhecida {self.rom[pc]:04x} em {pc:04x}")
