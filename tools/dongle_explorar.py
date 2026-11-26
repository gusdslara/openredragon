#!/usr/bin/env python3
"""Testes guiados do dongle 2.4G: variações do pacote de modo + quadros por tecla.
Cada teste manda o modo, depois 3 s de quadros vermelhos, e pergunta o que o teclado fez.
Log em captures/dongle-explorar-log.txt. Enter vazio = "nada mudou".
Uso: python3 tools/dongle_explorar.py [primeiro_teste]"""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__))
import dongle as d

VERM = [(255, 0, 0)] * d.N_LEDS
def modo_raw(m, b8=0, b9=0, b10=2, brilho=4, vel=3):
    d.send([0xbb, 0xaa, 0x99, 0x88, 0xaa, m, brilho, vel, b8, b9, b10])

def stream(cores=VERM, seg=3.0):
    t0 = time.time()
    while time.time() - t0 < seg: d.quadro(cores); time.sleep(0.05)

TESTES = []
def t(desc, fn): TESTES.append((desc, fn))

t('base: modo 01 + vermelho', lambda: (modo_raw(1), stream()))
for v in (1, 2, 3): t(f'modo 01, byte8={v}, SEM quadros', lambda v=v: modo_raw(1, b8=v))
for v in (1, 2, 3): t(f'modo 01, byte8={v} + vermelho', lambda v=v: (modo_raw(1, b8=v), stream()))
for v in (1, 2, 3): t(f'modo 01, byte9={v} + vermelho', lambda v=v: (modo_raw(1, b9=v), stream()))
for v in (0, 1, 3): t(f'modo 01, byte10={v} + vermelho', lambda v=v: (modo_raw(1, b10=v), stream()))
t('quadros ANTES do modo 01', lambda: (stream(seg=1.5), modo_raw(1), time.sleep(1.5)))
t('modo 01 + vermelho com 4º byte=00', lambda: (modo_raw(1), [
    (d.send(bytes([0x8b, 60 if o < 420 else 20, o & 0xff, o >> 8]) + bytes([255, 0, 0, 0]) * (15 if o < 420 else 5)),)
    for _ in range(40) for o in range(0, 440, 60)]))
t('modo 01 + vermelho com 4º byte=01', lambda: (modo_raw(1), [
    (d.send(bytes([0x8b, 60 if o < 420 else 20, o & 0xff, o >> 8]) + bytes([255, 0, 0, 1]) * (15 if o < 420 else 5)),)
    for _ in range(40) for o in range(0, 440, 60)]))
t('modo 01 + vermelho em ordem ff R G B', lambda: (modo_raw(1), [
    (d.send(bytes([0x8b, 60 if o < 420 else 20, o & 0xff, o >> 8]) + bytes([255, 255, 0, 0]) * (15 if o < 420 else 5)),)
    for _ in range(40) for o in range(0, 440, 60)]))

def main():
    ini = int(sys.argv[1]) if len(sys.argv) > 1 else 0
    log = open(os.path.join(os.path.dirname(__file__), '..', 'captures', 'dongle-explorar-log.txt'), 'a')
    log.write(f'\n# {time.strftime("%F %T")}\n')
    try:
        for i, (desc, fn) in enumerate(TESTES[ini:], ini):
            modo_raw(0); time.sleep(0.5)          # volta para Steady entre testes
            print(f'\n[{i}/{len(TESTES)-1}] {desc} ... (olhe o teclado)', flush=True)
            fn()
            r = input('   o que mudou? (Enter = nada, q = sair) > ').strip()
            if r.lower() == 'q': break
            log.write(f'{i}\t{desc}\t{r or "nada"}\n'); log.flush()
    finally:
        modo_raw(0); print('\nvoltou para Steady. Log em captures/dongle-explorar-log.txt')

main()
