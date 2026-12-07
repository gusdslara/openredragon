"""Acesso ao Redragon M813 RGB PRO (Areson 25a7:fa7b cabo / 25a7:fa7c dongle) pelo Feature Report 8.

Pacote de 17 bytes: 08 CMD 00 AH AL LEN D0..D9 CHK, com CHK = 0x55 - soma(bytes 0..15).
CMD 07 grava LEN bytes na memória de configuração no endereço AH:AL; CMD 08 lê.
"""
import fcntl, glob, os, select, sys, time

def SFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06
def GFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x07

PIDS = {'cabo': '0000FA7B', 'dongle': '0000FA7C'}

def node(via=None):
    for nome in ([via] if via else ['cabo', 'dongle']):
        for h in sorted(glob.glob('/sys/class/hidraw/hidraw*')):
            ue = open(h + '/device/uevent').read()
            if f'000025A7:{PIDS[nome]}' in ue and 'input1' in ue:
                return '/dev/' + os.path.basename(h)
    sys.exit('mouse 25a7:fa7b/fa7c (if1) não encontrado')

def chk(pkt): return (0x55 - sum(pkt[:16])) & 0xFF

class Mouse:
    def __init__(self, via=None, gap=0.01):
        self.path = node(via); self.fd = os.open(self.path, os.O_RDWR); self.gap = gap

    def xfer(self, cmd, addr=0, data=b'', ln=None):
        p = bytearray(17); p[0] = 8; p[1] = cmd; p[3] = addr >> 8; p[4] = addr & 0xFF
        p[5] = len(data) if ln is None else ln
        p[6:6 + len(data)] = data; p[16] = chk(p)
        while select.select([self.fd], [], [], 0)[0]: os.read(self.fd, 64)
        fcntl.ioctl(self.fd, SFEATURE(17), p)
        t = time.time() + 0.5
        while time.time() < t:
            if select.select([self.fd], [], [], 0.05)[0]:
                r = os.read(self.fd, 64)
                if r[0] == 9 and r[1] == cmd: return r
        return b''

    def read(self, addr, n=10):
        out = b''
        while n > 0:
            k = min(10, n); r = self.xfer(0x08, addr, ln=k)
            out += r[6:6 + k]; addr += k; n -= k
        return out

    def write(self, addr, data):
        return self.xfer(0x07, addr, bytes(data))

def bloco(*vals):
    """Bloco de dados com o byte final fazendo a soma dar 0x55 (formato das entradas de config)."""
    v = list(vals); return bytes(v + [(0x55 - sum(v)) & 0xFF])

if __name__ == '__main__':
    m = Mouse(sys.argv[1] if len(sys.argv) > 1 else None)
    print(m.path)
    d = m.read(0, int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x200)
    for i in range(0, len(d), 16): print(f'{i:04x}: ' + d[i:i + 16].hex(' '))
