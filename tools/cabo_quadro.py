#!/usr/bin/env python3
"""Teste: quadro por tecla no cabo usando o formato do caminho 'vhidev' do DeviceDriver.exe
(funções 0x4255a0/0x43caa0): init 'f0 f4 01' e 6 blocos 'f1 LEN OFF_LO OFF_HI' + RGB (3 B/LED),
110 LEDs = 330 B (5x60 + 30). Cada pacote: Report ID 0 + 64 B.
Uso: cabo_quadro.py <if> R G B [--modo]"""
import glob, os, sys, time
def node(iface):
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007504' in ue and f'input{iface}' in ue: return '/dev/' + os.path.basename(h)
iface = int(sys.argv[1]); r, g, b = (int(x) for x in sys.argv[2:5])
fd = os.open(node(iface), os.O_RDWR)
def w(data):
    data = bytes(data); pkt = b'\x00' + data + bytes(64 - len(data))
    try: n = os.write(fd, pkt); print('ok', n, data[:6].hex(' '))
    except OSError as e: print('ERRO', e, data[:6].hex(' '))
w([0xf0, 0xf4, 0x01])
buf = bytes([r, g, b]) * 110
for i in range(6):
    blk = buf[i*60:(i+1)*60]
    w(bytes([0xf1, len(blk), (i*60) & 0xff, (i*60) >> 8]) + blk); time.sleep(0.001)
