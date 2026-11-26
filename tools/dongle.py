#!/usr/bin/env python3
"""Controle pelo dongle 2.4G (1a2c:7fff, interface 2, Output de 64 B sem Report ID).
Protocolo capturado do software oficial (captures/04-dongle.pcap):
  modo:   bb aa 99 88 aa MM BB SS 00 00 02
  quadro: 8b LEN OFF_LO OFF_HI + dados; 110 LEDs x 4 B (R G B FF) = 440 B,
          blocos de 60 B (o último de 20). LED = light_index de layouts/kb-k600t.xml
Uso:
  dongle.py modo <MM> [brilho] [vel]
  dongle.py cor R G B                  # teclado inteiro
  dongle.py tecla IDX R G B            # um LED, o resto apagado
  dongle.py varrer                     # acende um LED por vez (0..109)
  dongle.py raw bb aa ...              # pacote arbitrário (até 64 B)"""
import glob, os, sys, time

N_LEDS, BLOCO = 110, 60

def node():
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007FFF' in ue and 'input2' in ue: return '/dev/' + os.path.basename(h)
    sys.exit('dongle 1a2c:7fff if2 não encontrado (está na VM?)')

_fd = None
def send(data):
    global _fd
    if _fd is None: _fd = os.open(node(), os.O_RDWR)
    data = bytes(data)[:64]
    os.write(_fd, b'\x00' + data + bytes(64 - len(data)))  # 1º byte = Report ID 0

def modo(m, brilho=4, vel=3):
    send([0xbb, 0xaa, 0x99, 0x88, 0xaa, m, brilho, vel, 0, 0, 2])

def quadro(cores):
    """cores: lista de até 110 tuplas (R, G, B); None = LED sem cor."""
    buf = bytearray()
    for i in range(N_LEDS):
        c = cores[i] if i < len(cores) else None
        buf += bytes([*c, 0xff]) if c else b'\x00\x00\x00\xff'
    for off in range(0, len(buf), BLOCO):
        blk = buf[off:off + BLOCO]
        send(bytes([0x8b, len(blk), off & 0xff, off >> 8]) + blk)

if __name__ == '__main__':
    a = sys.argv[1:]
    if not a: sys.exit(__doc__)
    cmd = a[0]
    if cmd == 'raw': send(int(x, 16) for x in a[1:])
    else:
        v = [int(x, 0) for x in a[1:]]
        if cmd == 'modo': modo(*v)
        elif cmd == 'cor': quadro([tuple(v[:3])] * N_LEDS)
        elif cmd == 'tecla':
            c = [None] * N_LEDS; c[v[0]] = tuple(v[1:4]); quadro(c)
        elif cmd == 'varrer':
            for k in range(N_LEDS):
                c = [None] * N_LEDS; c[k] = (255, 255, 255)
                print('LED', k, flush=True); quadro(c); time.sleep(0.15)
        else: sys.exit(__doc__)
    print('ok')
