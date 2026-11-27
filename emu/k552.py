"""Placa do Redragon K552-KRS em volta da CPU: GPIO, temporizador, USB, EEPROM e LEDs.

Tudo aqui foi deduzido do próprio firmware (não há datasheet do chip):

  Registradores    R1 TCC · R5..RC portas 5..C (IOC5..IOCC = direção, 1 = entrada) ·
                   RD índice e RE dado do controlador USB · RF flags de interrupção
                   (bit 0 TCC, bit 3 EP0) · IOCF máscara de interrupção · R10.7 página de ROM
  USB (RD/RE)      índice 0 = controle/estado do EP0 (bit 5 SETUP, bit 4 IN concluído,
                   bit 3 zera o ponteiro da FIFO, bit 6 STALL; escrever sem o bit 3 arma a
                   resposta com o que está na FIFO) · 3 = endereço · 5 = FIFO do EP0
  EEPROM           24Cxx por I2C em software: SDA = PA.3, SCL = PC.3 (ajustes em A0:00..0D)
  Teclas           6 fileiras (P8.1, P7.7, P7.6, P7.2, P7.1, P8.2) x 18 colunas
                   (P5.2-6, P6.0-7, P8.3-7), fileira ativa = saída em nível baixo
  LEDs             21 canais com PWM por software numa matriz 5x5: o grupo k fica ativo com
                   suas três linhas como saída em nível baixo, e cada linha P5.2-6 em nível
                   alto acende um canal. O valor de cada canal mora em RAM[A0..B4].
                   No K552-KRS cada canal alimenta um grupo de teclas (zona).
"""
import pathlib

from cpu import CPU

RAIZ = pathlib.Path(__file__).resolve().parent
IMAGEM = RAIZ / "fw/k552krs.bin"

# (porta, máscara) das três linhas de cada grupo e, por bit de P5, o canal aceso (RAM - 0xA0).
GRUPOS = [
    (0xB, 0x1C, {6: 0x00, 5: 0x01, 4: 0x02, 3: 0x03}),
    (0xB, 0xE0, {6: 0x04, 5: 0x05, 4: 0x06, 3: 0x07, 2: 0x0B}),
    (0xA, 0x70, {6: 0x0C, 5: 0x0D, 4: 0x08, 3: 0x09, 2: 0x0A}),
    (0x9, 0x1C, {6: 0x0F, 5: 0x10, 4: 0x11, 3: 0x0E}),
    (0x9, 0xE0, {5: 0x13, 3: 0x14, 2: 0x12}),
]
# Canais na ordem em que o firmware os trata como grade (fileira de cima primeiro).
GRADE = [[0, 1, 2, 3], [4, 5, 6, 7], [8, 9, 10, 11], [12, 13, 14], [15, 16, 17, 18], [19, 20]]
N_ZONAS = 21

FILEIRAS = [(8, 1), (7, 7), (7, 6), (7, 2), (7, 1), (8, 2)]
COLUNAS = [(5, b) for b in (2, 3, 4, 5, 6)] + [(6, b) for b in range(8)] + [(8, b) for b in (3, 4, 5, 6, 7)]

EEPROM_FABRICA = bytes([0x54, 0x55, 0x56, 0x57, 0x58,   # assinatura
                        0x00, 0x04, 0x02,               # modo, brilho, velocidade
                        0x00, 0x00, 0x08, 0x00, 0x00, 0x00])  # 0x0A = 0x08: conexão por cabo


class K552(CPU):
    PRE = 8          # instruções por contagem do TCC (hipótese; só muda a escala de tempo)

    def __init__(self, imagem=None, eeprom=None):
        super().__init__(pathlib.Path(imagem or IMAGEM).read_bytes())
        self.eeprom = bytearray(b"\xFF" * 2048)
        self.eeprom[:len(EEPROM_FABRICA)] = EEPROM_FABRICA
        if eeprom:
            self.eeprom[:len(eeprom)] = eeprom
        self.ext = {p: 0xFF for p in range(5, 13)}
        self.ext[7] &= ~0x10                    # D+ em repouso, como num barramento conectado
        self.teclas = set()                     # (fileira, coluna) pressionadas
        for p in range(5, 13):
            self.ioc[p] = 0xFF
        self._tcc = 0
        # USB
        self.st0 = 0
        self.fifo = {5: bytearray(64), 6: bytearray(64), 7: bytearray(64)}
        self.rp = self.wp = 0
        self.tx = None
        self.stall = False
        self.sie = bytearray(16)
        self.in_ep = {1: [], 2: []}             # relatórios enviados pelos endpoints de interrupção
        # I2C
        self._i2c = dict(scl=1, sda=1, st="idle", bits=0, sh=0, ptr=0, dev=0, drive=1, nx="", nack=0, cur=0)
        self.eeprom_escritas = 0
        # LEDs
        self._aceso = ()
        self._t_led = 0
        self._grupo = None
        self.acum = [0] * N_ZONAS               # instruções com o canal aceso
        self.sel = [0] * 5                      # instruções com o grupo selecionado

    # ------------------------------------------------------------------ GPIO
    def _nivel(self, p):
        """Nível visto de fora em cada pino da porta p."""
        ioc, v = self.ioc[p], self.ram[p]
        ext = self.ext[p]
        if p == 0xA:
            ext = ext & ~8 | self._i2c["drive"] << 3
        if self.teclas and p in (5, 6, 8):
            for f, c in self.teclas:
                fp, fb = FILEIRAS[f]
                cp, cb = COLUNAS[c]
                if cp == p and not (self.ioc[fp] >> fb | self.ram[fp] >> fb) & 1:
                    ext &= ~(1 << cb)
        return (v & ~ioc | ext & ioc) & 0xFF

    def le(self, r):
        if 5 <= r <= 0xC:
            return self._nivel(r)
        if r == 1:
            return self._tcc // self.PRE & 0xFF
        if r == 0xE:
            return self._sie_le()
        return self.ram[r]

    def escreve(self, r, v):
        if 5 <= r <= 0xC:
            self.ram[r] = v
            self._pinos(r)
        elif r == 1:
            self._tcc = v * self.PRE
        elif r == 0xE:
            self._sie_escreve(v)
        else:
            self.ram[r] = v

    def iow(self, r, v):
        self.ioc[r] = v
        if 5 <= r <= 0xC:
            self._pinos(r)

    def _pinos(self, p):
        if p in (0xA, 0xC):
            self._i2c_passo()
        if p in (5, 9, 0xA, 0xB):
            self._leds()

    # ------------------------------------------------------------------ LEDs
    def _leds(self):
        dt = self.n - self._t_led
        if dt:
            for z in self._aceso:
                self.acum[z] += dt
            if self._grupo is not None:
                self.sel[self._grupo] += dt
            self._t_led = self.n
        aceso, grupo = [], None
        alto = self.ram[5] & ~self.ioc[5]
        for k, (porta, masc, canais) in enumerate(GRUPOS):
            if self.ioc[porta] & masc:
                continue                        # linhas do grupo como entrada: grupo desligado
            grupo = k
            if not self.ram[porta] & masc:      # as três em nível baixo: drenando corrente
                aceso += [z for bit, z in canais.items() if alto >> bit & 1]
        self._aceso, self._grupo = tuple(aceso), grupo

    def brilho(self, zera=True):
        """Fração do tempo em que cada canal ficou aceso enquanto seu grupo estava selecionado
        (0.0 a 1.0), medida nos pinos desde a última chamada."""
        self._leds()
        r = [self.acum[z] / self.sel[k] if self.sel[k] else 0.0
             for z, k in sorted((z, k) for k, g in enumerate(GRUPOS) for z in g[2].values())]
        if zera:
            self.acum = [0] * N_ZONAS
            self.sel = [0] * 5
        return r

    def zonas_ram(self):
        return bytes(self.ram[0xA0:0xB5])

    # ------------------------------------------------------------------ I2C / EEPROM
    def _i2c_passo(self):
        e = self._i2c
        sda = self._nivel(0xA) >> 3 & 1
        scl = self.ram[0xC] >> 3 & 1 if not self.ioc[0xC] >> 3 & 1 else 1
        psda, pscl = e["sda"], e["scl"]
        e["sda"], e["scl"] = sda, scl
        if pscl and scl and psda != sda:
            if not sda:                         # START
                e.update(st="dev", bits=0, sh=0, drive=1)
            else:                               # STOP
                e.update(st="idle", drive=1)
            return
        if e["st"] == "idle" or pscl == scl:
            return
        if scl:                                 # subida: o barramento é amostrado
            if e["st"] == "rd":
                e["bits"] += 1
                if e["bits"] == 9:
                    e["nack"] = sda
            else:
                if e["bits"] < 8:
                    e["sh"] = (e["sh"] << 1 | sda) & 0xFF
                e["bits"] += 1
            return
        if e["st"] == "rd":                     # descida: a EEPROM troca o dado
            if e["bits"] < 8:
                e["drive"] = e["cur"] >> (7 - e["bits"]) & 1
            elif e["bits"] == 8:
                e["drive"] = 1
            else:
                e["bits"] = 0
                if e["nack"]:
                    e["st"] = "idle"
                else:
                    e["ptr"] = e["ptr"] + 1 & 2047
                    e["cur"] = self.eeprom[e["ptr"]]
                    e["drive"] = e["cur"] >> 7
        elif e["bits"] == 8:
            e["drive"] = 0                      # ACK
            v = e["sh"]
            if e["st"] == "dev":
                e["dev"] = v
                e["nx"] = "rd" if v & 1 else "addr"
            elif e["st"] == "addr":
                e["ptr"] = (e["dev"] >> 1 & 7) << 8 | v
                e["nx"] = "wr"
            else:
                self.eeprom[e["ptr"]] = v
                self.eeprom_escritas += 1
                e["ptr"] = e["ptr"] + 1 & 2047
        elif e["bits"] == 9:
            e.update(st=e["nx"], bits=0, sh=0, drive=1)
            if e["st"] == "rd":
                e["ptr"] = (e["dev"] >> 1 & 7) << 8 | e["ptr"] & 0xFF
                e["cur"] = self.eeprom[e["ptr"]]
                e["drive"] = e["cur"] >> 7

    # ------------------------------------------------------------------ USB (lado do dispositivo)
    def _sie_le(self):
        i = self.ram[0xD] & 0x0F
        if i == 0:
            return self.st0
        if i in self.fifo:
            v = self.fifo[i][self.rp & 63]
            self.rp += 1
            return v
        return self.sie[i]

    def _sie_escreve(self, v):
        i = self.ram[0xD] & 0x0F
        if i == 0:
            if v & 0x08:
                self.rp = self.wp = 0
            elif v & 0x40:
                self.stall = True
            else:
                self.tx = bytes(self.fifo[5][:self.wp])
                self.stall = False
        elif i in self.fifo:
            self.fifo[i][self.wp & 63] = v
            self.wp += 1
        else:
            self.sie[i] = v
            if i in (1, 2):
                if v & 0x08:
                    self.rp = self.wp = 0
                elif self.wp:
                    self.in_ep[i].append(bytes(self.fifo[5 + i][:self.wp]))

    # ------------------------------------------------------------------ execução
    def roda(self, n):
        """Executa n instruções, com o TCC contando e as interrupções atendidas."""
        ram, ioc, passo = self.ram, self.ioc, self.passo
        limite = 256 * self.PRE
        for _ in range(n):
            if not self.dormindo:
                passo()
            else:
                self.n += 1
            self._tcc += 1
            if self._tcc >= limite:
                self._tcc -= limite
                ram[0xF] |= 1
            if self.ie and ram[0xF] & ioc[0xF]:
                self.interrompe()

    def liga(self, limite=60_000_000):
        """Roda do reset até o firmware entrar no modo de conexão gravado na EEPROM."""
        feito = 0
        pronto = lambda: self.ram[0x28] & 9 and self.ioc[0xF] & 1     # modo escolhido e TCC religado
        while feito < limite and not pronto():
            self.roda(100_000)
            feito += 100_000
        if not pronto():
            raise RuntimeError("o firmware não entrou em nenhum modo de conexão")
        self.roda(300_000)                      # deixa o efeito inicial assentar
        return feito

    # ------------------------------------------------------------------ USB (lado do host)
    def _evento(self, estado, rx=b""):
        self.st0 = estado
        self.fifo[5][:len(rx)] = rx
        self.rp = self.wp = 0
        self.tx = None
        self.stall = False
        self.ram[0xF] |= 8
        for _ in range(100):                    # até a ISR do EP0 atender e devolver o controle
            self.roda(200)
            if not self.ram[0xF] & 8 and self.ie:
                break

    def controle(self, bm, req, valor, indice, tam, dados=b""):
        """Transferência de controle completa. Devolve os bytes lidos (IN), True (OUT aceito)
        ou None (STALL)."""
        self._evento(0x20, bytes([bm, req, valor & 255, valor >> 8, indice & 255, indice >> 8, tam & 255, tam >> 8]))
        if self.stall:
            return None
        if bm & 0x80:
            lido = b""
            while True:
                if self.tx is None:
                    return None
                parte = self.tx
                lido += parte
                if len(parte) < 8 or len(lido) >= tam:
                    break
                self._evento(0x10)
            self._evento(0x10)
            self._evento(0x00)
            return lido[:tam]
        if tam:
            self._evento(0x00, bytes(dados))
            if self.stall:
                return None
        self._evento(0x10)
        return True

    def enumera(self):
        """O que um host faz ao conectar; devolve os descritores lidos."""
        d = {"dispositivo": self.controle(0x80, 6, 0x0100, 0, 18)}
        self.controle(0x00, 5, 1, 0, 0)
        conf = self.controle(0x80, 6, 0x0200, 0, 9)
        d["configuracao"] = self.controle(0x80, 6, 0x0200, 0, conf[2] | conf[3] << 8)
        self.controle(0x00, 9, 1, 0, 0)
        for i in (0, 1):
            self.controle(0x21, 0x0A, 0, i, 0)
        d["hid0"] = self.controle(0x81, 6, 0x2200, 0, 0x41)
        d["hid1"] = self.controle(0x81, 6, 0x2200, 1, 0xCD)
        return d

    def feature(self, pacote):
        """SET_REPORT Feature na interface 1, igual ao que tools/kb.py manda pelo hidraw."""
        return self.controle(0x21, 9, 0x0300 | pacote[0], 1, len(pacote), bytes(pacote))

    def modo(self, m, brilho=4, vel=3, slot=0):
        return self.feature([7, 0xFF, 0xFF, m, brilho, vel, slot, 2])

    def music(self, modo, nivel):
        return self.feature([7, 0x23, 0x45, 0x67, 0x89, modo, nivel, 0])


def desenha(brilhos, largura=36):
    """Linhas de terminal com as 21 zonas na grade do firmware; cada zona na cor da sua
    posição horizontal (o K552-KRS tem LEDs de cor fixa, do vermelho ao roxo) e na intensidade medida."""
    import colorsys
    linhas = []
    for fileira in GRADE:
        s, w = "", largura // len(fileira)
        for i, z in enumerate(fileira):
            v = max(0.0, min(1.0, brilhos[z]))
            r, g, b = (int(c * 255) for c in colorsys.hsv_to_rgb(0.78 * (i + 0.5) / len(fileira), 1, 0.12 + 0.88 * v))
            s += f"\x1b[48;2;{r};{g};{b}m\x1b[38;2;0;0;0m{f'{round(v * 100):3d}%':^{w - 1}}\x1b[0m "
        linhas.append(s)
    return linhas
