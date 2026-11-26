#!/usr/bin/env python3
"""Sonda segura (somente leitura) dos hidraw do Kumara Elite Pro.
- Lê feature reports (GET_FEATURE) — não altera o estado do teclado.
- Opcional: --listen N escuta N segundos os inputs da interface vendor.
Uso: python3 tools/probe.py [--listen 10]
"""
import fcntl, glob, os, select, sys, time

def IOC(d, t, nr, size): return (d << 30) | (size << 16) | (ord(t) << 8) | nr
def HIDIOCGFEATURE(n): return IOC(3, 'H', 0x07, n)

TARGETS = {("1A2C", "7504"): "Kumara (cabo)", ("1A2C", "7FFF"): "Kumara (dongle 2.4G)"}

def nodes():
    for h in sorted(glob.glob('/sys/class/hidraw/hidraw*')):
        ue = dict(l.split('=', 1) for l in open(h + '/device/uevent').read().splitlines() if '=' in l)
        _, vid, pid = ue['HID_ID'].split(':')
        key = (vid[-4:], pid[-4:])
        if key in TARGETS:
            yield '/dev/' + os.path.basename(h), TARGETS[key], ue.get('HID_PHYS', '').rsplit('/', 1)[-1]

def get_feature(fd, rid, size):
    buf = bytearray([rid]) + bytearray(size)
    try:
        n = fcntl.ioctl(fd, HIDIOCGFEATURE(len(buf)), buf, True)
        return bytes(buf[:n])
    except OSError as e:
        return e

listen = float(sys.argv[sys.argv.index('--listen') + 1]) if '--listen' in sys.argv else 0
fds = []
for path, name, iface in nodes():
    try:
        fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)
    except PermissionError:
        print(f'{path} {name} {iface}: sem permissão (instale udev/60-openredragon.rules)'); continue
    print(f'== {path} {name} {iface}')
    for rid in range(0, 16):
        r = get_feature(fd, rid, 64)
        if isinstance(r, bytes): print(f'  feature {rid:#04x}: {r.hex(" ")}')
    fds.append((fd, path))

if listen and fds:
    print(f'-- escutando {listen}s (mexa no teclado / troque efeito com Fn) --')
    end = time.time() + listen
    while time.time() < end:
        r, _, _ = select.select([f for f, _ in fds], [], [], 0.5)
        for f in r:
            data = os.read(f, 64)
            print(f'{time.time():.3f} {dict(fds)[f]} {data.hex(" ")}')
