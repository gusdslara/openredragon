#!/usr/bin/env python3
"""Teste automático do dongle 2.4G com a webcam: para cada variante manda modo + quadros
vermelhos por alguns segundos, fotografa e mede a cor das teclas (tools/camred.py).
Variantes cobrem os dois formatos de quadro achados no DeviceDriver.exe:
  8b LEN OFF_LO OFF_HI + RGBFF x110  (0x426e62, visto na captura do dongle)
  f0 f4 01 (init) + f1 LEN OFF_LO OFF_HI + RGB x110  (0x4255a0, caminho 'com fio')
Uso: dongle_auto.py [filtro]   -> resultados em captures/dongle-auto-log.txt"""
import os, subprocess, sys, threading, time
sys.path.insert(0, os.path.dirname(__file__))
import dongle as d

AQUI = os.path.dirname(os.path.abspath(__file__))
FOTO = 'captures/dongle-auto/v.jpg'

def modo_raw(m, b8=0, b9=0, b10=2, brilho=4, vel=3):
    d.send([0xbb, 0xaa, 0x99, 0x88, 0xaa, m, brilho, vel, b8, b9, b10])

def q8b(rgb=(255, 0, 0)):
    buf = bytes([*rgb, 0xff]) * d.N_LEDS
    for off in range(0, len(buf), 60):
        blk = buf[off:off + 60]; d.send(bytes([0x8b, len(blk), off & 0xff, off >> 8]) + blk); time.sleep(0.001)

def qf1(rgb=(255, 0, 0), init=True):
    if init: d.send([0xf0, 0xf4, 0x01])
    buf = bytes(rgb) * d.N_LEDS
    for off in range(0, len(buf), 60):
        blk = buf[off:off + 60]; d.send(bytes([0xf1, len(blk), off & 0xff, off >> 8]) + blk); time.sleep(0.001)

def medir(nome='v'):
    global FOTO; FOTO = 'captures/dongle-auto/' + nome.replace(' ', '_').replace('+', 'p') + '.jpg'
    r = subprocess.run([sys.executable, os.path.join(AQUI, 'camred.py'), FOTO], capture_output=True, text=True)
    return r.stdout.strip()

def stream(fn, seg):
    fim = time.time() + seg
    while time.time() < fim: fn(); time.sleep(0.03)

VARIANTES = [
    ('ref steady',               lambda: modo_raw(0),                        None),
    ('ref modo01',               lambda: modo_raw(1),                        None),
    ('modo01 + 8b',              lambda: modo_raw(1),                        q8b),
    ('modo01 + f1',              lambda: modo_raw(1),                        qf1),
    ('modo01 b8=1 + 8b',         lambda: modo_raw(1, b8=1),                  q8b),
    ('modo01 b8=1 + f1',         lambda: modo_raw(1, b8=1),                  qf1),
    ('modo01 b8=2 sem quadro',   lambda: modo_raw(1, b8=2),                  None),
    ('modo01 b10=0 + 8b',        lambda: modo_raw(1, b10=0),                 q8b),
    ('modo01 b10=1 + 8b',        lambda: modo_raw(1, b10=1),                 q8b),
    ('modo01 b10=0 + f1',        lambda: modo_raw(1, b10=0),                 qf1),
    ('modo00 + 8b',              lambda: modo_raw(0),                        q8b),
    ('modo02 + 8b (software)',   lambda: modo_raw(2),                        q8b),
]

def main():
    os.makedirs('captures/dongle-auto', exist_ok=True)
    filtro = sys.argv[1] if len(sys.argv) > 1 else ''
    log = open(os.path.join(AQUI, '..', 'captures', 'dongle-auto-log.txt'), 'a')
    log.write(f'\n# {time.strftime("%F %T")}\n')
    for nome, setup, quadro in VARIANTES:
        if filtro not in nome: continue
        modo_raw(0); time.sleep(0.6)
        setup(); time.sleep(0.4)
        res = {}
        if quadro:
            t = threading.Thread(target=stream, args=(quadro, 6)); t.start()
            time.sleep(2.5); res['m'] = medir(nome); t.join()
        else:
            time.sleep(1.0); res['m'] = medir(nome)
        linha = f'{nome:28s} {res["m"]}'
        print(linha, flush=True); log.write(linha + '\n'); log.flush()
    modo_raw(0)

main()
