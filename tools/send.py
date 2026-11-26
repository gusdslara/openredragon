#!/usr/bin/env python3
"""Envia o comando de iluminação (Feature Report 7) ao Kumara pelo cabo.
Uso: tools/send.py <modo 0-19> [brilho 0-4] [velocidade 0-4] [b6] [b7]
     tools/send.py raw 07 ff ff 00 04 03 00 02"""
import fcntl, glob, os, sys
def SFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06
def node():
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007504' in ue and 'input1' in ue: return '/dev/' + os.path.basename(h)
    sys.exit('teclado com fio (1a2c:7504 if1) não encontrado; ele está na VM?')
a = sys.argv[1:]
if a and a[0] == 'raw': pkt = bytes(int(x, 16) for x in a[1:])
else:
    v = [int(x, 0) for x in a] + [4, 3, 0, 2][len(a) - 1:] if a else sys.exit(__doc__)
    pkt = bytes([0x07, 0xff, 0xff, v[0], v[1], v[2], v[3], v[4]])
fd = os.open(node(), os.O_RDWR)
buf = bytearray(pkt); fcntl.ioctl(fd, SFEATURE(len(buf)), buf)
print('enviado', pkt.hex(' '))
