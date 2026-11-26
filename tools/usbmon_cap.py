#!/usr/bin/env python3
"""Captura usbmon (API binária) direto para .pcap (LINKTYPE_USB_LINUX=189), sem dumpcap.
Uso: tools/usbmon_cap.py <bus> <devnum|0=todos> <saida.pcap>   (Ctrl+C / SIGTERM para parar)
Filtra só o dispositivo pedido. Abre-se no Wireshark/tshark normalmente."""
import os, signal, struct, sys
bus, dev, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
fd = os.open(f'/dev/usbmon{bus}', os.O_RDONLY)
f = open(out, 'wb')
f.write(struct.pack('<IHHiIII', 0xa1b2c3d4, 2, 4, 0, 0, 65535, 189))
stop = False
def handler(*_):
    global stop; stop = True
signal.signal(signal.SIGTERM, handler); signal.signal(signal.SIGINT, handler)
n = 0
while not stop:
    try:
        pkt = os.read(fd, 65536 + 48)
    except InterruptedError:
        continue
    if len(pkt) < 48 or (dev and pkt[11] != dev):
        continue
    sec, usec = struct.unpack_from('<qi', pkt, 16)
    f.write(struct.pack('<IIII', sec & 0xffffffff, usec, len(pkt), len(pkt)) + pkt)
    f.flush(); n += 1
print(f'{n} pacotes em {out}', file=sys.stderr)
