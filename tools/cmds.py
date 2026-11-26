#!/usr/bin/env python3
"""Lista os comandos enviados ao teclado (SET_REPORT e interrupt OUT) de um .pcap, com horário.
Uso: tools/cmds.py captura.pcap [--since EPOCH]"""
import subprocess, sys, datetime
f = sys.argv[1]; since = float(sys.argv[sys.argv.index('--since')+1]) if '--since' in sys.argv else 0
out = subprocess.run(['tshark','-r',f,'-Y','(usb.bmRequestType==0x21 && usb.data_fragment) || (usb.transfer_type==1 && usb.endpoint_address.direction==0 && usb.urb_type==83)',
    '-T','fields','-e','frame.time_epoch','-e','usbhid.setup.wValue','-e','usbhid.setup.wIndex','-e','usb.data_fragment','-e','usb.capdata'],
    capture_output=True, text=True).stdout
for line in out.splitlines():
    t, wv, wi, frag, cap = (line.split('\t') + ['']*5)[:5]
    if float(t) < since: continue
    data = frag or cap
    hh = datetime.datetime.fromtimestamp(float(t)).strftime('%H:%M:%S.%f')[:-3]
    print(f'{hh}  wValue={wv or "-":>6} if={wi or "-"}  {" ".join(data[i:i+2] for i in range(0,len(data),2))}')
