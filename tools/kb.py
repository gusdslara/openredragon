"""Envio de comandos já conhecidos ao Kumara pelo cabo (Feature Report 7), com espaçamento
mínimo entre pacotes: mandar dois seguidos sem pausa devolve EPROTO."""
import fcntl, glob, os, sys, time
def SFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06
def node():
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007504' in ue and 'input1' in ue: return '/dev/' + os.path.basename(h)
    sys.exit('teclado com fio (1a2c:7504 if1) não encontrado')
class KB:
    def __init__(self, gap=0.004):
        self.fd = os.open(node(), os.O_RDWR); self.gap = gap; self.last = 0; self.erros = 0
    def raw(self, pkt):
        d = self.gap - (time.perf_counter() - self.last)
        if d > 0: time.sleep(d)
        try: fcntl.ioctl(self.fd, SFEATURE(len(pkt)), bytearray(pkt)); ok = True
        except OSError: self.erros += 1; ok = False
        self.last = time.perf_counter(); return ok
    def modo(self, m, brilho=4, vel=3, slot=0): return self.raw([7, 0xff, 0xff, m, brilho, vel, slot, 2])
    def music(self, modo, nivel): return self.raw([7, 0x23, 0x45, 0x67, 0x89, modo, nivel, 0])
    def off(self): return self.modo(1, slot=1)
    def wasd(self, brilho=4): return self.modo(1, brilho, slot=2)
    def steady(self, brilho=4): return self.modo(0, brilho)
