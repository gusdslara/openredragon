#!/usr/bin/env python3
"""Music Sync no Linux para o Redragon Kumara Pro (K552-KRS), sem o software oficial.
Captura o que está tocando (monitor da saída padrão via parec), mede o volume a cada
intervalo e envia ao teclado o mesmo pacote do modo Music do software:
    Feature Report 7: 07 23 45 67 89 <modo 1|2> <nível> 00
O firmware desenha o efeito; o PC só manda o nível.
Uso: tools/musicsync.py [--modo 1|2] [--intervalo 0.033] [--max 0x2e] [--ganho 1.0]
"""
import argparse, array, fcntl, glob, math, os, subprocess, sys, time

def SFEATURE(n): return (3 << 30) | (n << 16) | (ord('H') << 8) | 0x06
def node():
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        ue = open(h + '/device/uevent').read()
        if '00001A2C:00007504' in ue and 'input1' in ue: return '/dev/' + os.path.basename(h)
    sys.exit('teclado com fio (1a2c:7504) não encontrado no Linux (está na VM?)')

ap = argparse.ArgumentParser()
ap.add_argument('--modo', type=int, default=1, choices=(1, 2))
ap.add_argument('--intervalo', type=float, default=0.033)
ap.add_argument('--max', type=lambda x: int(x, 0), default=0x2e, help='nível máximo enviado (o software chegou a 0x2e)')
ap.add_argument('--ganho', type=float, default=1.0)
ap.add_argument('--saida', help='sink do PipeWire (padrão: a saída padrão); liste com: pactl list short sinks')
ap.add_argument('--medidor', action='store_true', help='mostra o nível no terminal')
a = ap.parse_args()

RATE = 44100; chunk = int(RATE * a.intervalo)
def pick_sink():
    sinks = [l.split('\t') for l in subprocess.run(['pactl', 'list', 'short', 'sinks'], capture_output=True, text=True).stdout.splitlines()]
    running = [x[1] for x in sinks if x[-1] == 'RUNNING']     # a saída que está tocando agora
    return running[0] if running else subprocess.run(['pactl', 'get-default-sink'], capture_output=True, text=True).stdout.strip()
sink = a.saida or pick_sink()
rec = subprocess.Popen(['parec', f'--device={sink}.monitor', '--format=s16le', '--channels=1', f'--rate={RATE}', '--latency-msec=20'],
                       stdout=subprocess.PIPE)
fd = os.open(node(), os.O_RDWR)
def send(level):
    buf = bytearray([0x07, 0x23, 0x45, 0x67, 0x89, a.modo, level, 0x00])
    fcntl.ioctl(fd, SFEATURE(len(buf)), buf)

peak = 1e-3
print(f'Music Sync: saída "{sink}", modo {a.modo}, Ctrl+C para parar')
try:
    while True:
        raw = rec.stdout.read(chunk * 2)
        if not raw: break
        s = array.array('h', raw)
        rms = math.sqrt(sum(x * x for x in s) / len(s)) / 32768
        peak = max(rms, peak * 0.995)                    # normalização automática (AGC simples)
        lvl = min(1.0, a.ganho * rms / peak)
        level = int(lvl * a.max) & ~1                    # o software só manda valores pares
        send(level)
        if a.medidor: print(f'\r{level:3d} ' + '#' * (level // 2) + ' ' * 30, end='', flush=True)
except KeyboardInterrupt:
    pass
finally:
    send(0); rec.terminate()
