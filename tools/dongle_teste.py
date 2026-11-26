#!/usr/bin/env python3
"""Teste interativo de caminhos pelo dongle 2.4G: um efeito por Enter."""
import fcntl, glob, os, sys
def SF(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06
def node(i):
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007FFF' in ue and f'input{i}' in ue: return '/dev/' + os.path.basename(h)
pk = lambda m: bytes([7, 0xff, 0xff, m, 4, 4, 0, 2])
TESTES = [('if0 feature -> Breathing', 0, 'f', 0x02), ('if1 feature -> Stars twinkle', 1, 'f', 0x10),
          ('if2 feature -> Sine wave', 2, 'f', 0x13), ('if2 output 64B -> Streamer', 2, 'o', 0x05),
          ('if1 output -> Retro snake', 1, 'o', 0x11)]
log = open(os.path.join(os.path.dirname(__file__), '..', 'captures', 'dongle-teste-log.txt'), 'a')
for desc, i, tipo, m in TESTES:
    input(f'\nEnter para mandar: {desc} ')
    fd = os.open(node(i), os.O_RDWR)
    try:
        if tipo == 'f': fcntl.ioctl(fd, SF(8), bytearray(pk(m)))
        else: os.write(fd, (b'\x00' if i == 2 else b'') + pk(m) + bytes(56))
        r = input('  enviado. o que o teclado fez? > ')
    except Exception as e: r = f'erro {e}'; print(r)
    log.write(f'{desc}\t{r or "nada"}\n'); log.flush()
