#!/usr/bin/env python3
"""Visualizador de música para o Redragon Kumara K552-KRS pelo cabo, só com comandos já
conhecidos (modo/brilho/slot e nível do Music). O firmware desenha; o PC manda ~60 pacotes/s.

Efeitos (--efeito):
  barra    Music 2: fileiras acendem de baixo para cima (nível até 0x64 = 6 fileiras)
  centro   Music 1: abre do centro para as bordas (nível até 0x28 = teclado inteiro)
  duplo    alterna barra (grave) e centro (agudo) a cada pacote; o olho soma os dois
  pulso    Music 0: teclado inteiro com intensidade contínua (nível até 0x80)
  estados  troca de estado: brilho do Steady segue o grave, apagado no silêncio,
           preset WASD pisca nas batidas de agudo
Faixa usada em barra/centro: --faixa grave|medio|agudo|tudo
Uso: tools/visualizer.py --efeito barra --faixa grave [--medidor] [--teste]
"""
import argparse, math, os, subprocess, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kb import KB

FAIXAS = {'grave': (40, 250), 'medio': (250, 2000), 'agudo': (2000, 12000), 'tudo': (40, 12000)}
MAX_BARRA, MAX_CENTRO, MAX_PULSO = 0x64, 0x28, 0x80
RATE, HOP, WIN = 44100, 735, 2048            # 60 análises por segundo

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('--efeito', default='barra', choices=('barra', 'centro', 'duplo', 'pulso', 'estados'))
ap.add_argument('--faixa', default='grave', choices=FAIXAS)
ap.add_argument('--ganho', type=float, default=1.0)
ap.add_argument('--brilho-dinamico', action='store_true', help='em barra/centro/duplo: o brilho (1-4) segue o agudo')
ap.add_argument('--queda', type=float, default=0.80, help='suavização da descida (0 = seca, 0.95 = lenta)')
ap.add_argument('--saida', help='sink do PipeWire (padrão: o que está tocando)')
ap.add_argument('--medidor', action='store_true')
ap.add_argument('--teste', action='store_true', help='sem áudio: gera uma rampa de nível para conferir o teclado')
a = ap.parse_args()

def pick_sink():
    sinks = [l.split('\t') for l in subprocess.run(['pactl', 'list', 'short', 'sinks'], capture_output=True, text=True).stdout.splitlines()]
    tocando = [x[1] for x in sinks if x[-1] == 'RUNNING']
    return tocando[0] if tocando else subprocess.run(['pactl', 'get-default-sink'], capture_output=True, text=True).stdout.strip()

class Faixa:
    """Energia de uma faixa de frequência, normalizada 0..1 com pico automático e descida suave."""
    def __init__(self, nome):
        lo, hi = FAIXAS[nome]; f = np.fft.rfftfreq(WIN, 1 / RATE)
        self.sel = (f >= lo) & (f < hi); self.pico = 1e-4; self.v = 0.0; self.media = 0.0
    def passo(self, espectro):
        e = float(np.sqrt(np.mean(espectro[self.sel] ** 2)))
        self.pico = max(e, self.pico * 0.999, 1e-4)
        x = min(1.0, a.ganho * e / self.pico) ** 0.7
        self.batida = x > 0.35 and x > self.media * 1.6          # subida brusca
        self.media = self.media * 0.9 + x * 0.1
        self.v = x if x > self.v else self.v * a.queda + x * (1 - a.queda)
        return self.v

def espectros():
    if a.teste:
        t0 = time.time()
        while True:
            t = time.time() - t0
            yield None, (0.5 - 0.5 * math.cos(t * 2.0), 0.5 + 0.5 * math.cos(t * 3.1))
            time.sleep(HOP / RATE)
    sink = a.saida or pick_sink()
    print(f'capturando "{sink}"; Ctrl+C para parar')
    rec = subprocess.Popen(['parec', f'--device={sink}.monitor', '--format=s16le', '--channels=1',
                            f'--rate={RATE}', '--latency-msec=15'], stdout=subprocess.PIPE)
    janela = np.hanning(WIN); buf = np.zeros(WIN, dtype=np.float32)
    try:
        while True:
            raw = rec.stdout.read(HOP * 2)
            if len(raw) < HOP * 2: break
            buf = np.concatenate((buf[HOP:], np.frombuffer(raw, dtype='<i2').astype(np.float32) / 32768))
            yield np.abs(np.fft.rfft(buf * janela)) / WIN, None
    finally:
        rec.terminate()

def main():
    k = KB(0.002)
    principal = Faixa(a.faixa); grave, agudo = Faixa('grave'), Faixa('agudo')
    estado = None; wasd_ate = 0; n = 0; brilho = None
    k.modo(1, 4, 3, 1)                              # base apagada com brilho máximo
    try:
        for esp, fixo in espectros():
            if fixo: p = g = fixo[0]; ag = fixo[1]; bat = ag > 0.95
            else: p, g, ag = principal.passo(esp), grave.passo(esp), agudo.passo(esp); bat = agudo.batida
            n += 1
            if a.brilho_dinamico and a.efeito != 'estados':
                b = 1 + min(3, int(ag * 4))
                if b != brilho: brilho = b; k.modo(1, b, 3, 1)   # o brilho do modo base vale para o Music
            if a.efeito == 'barra': k.music(2, round(p * MAX_BARRA))
            elif a.efeito == 'centro': k.music(1, round(p * MAX_CENTRO))
            elif a.efeito == 'pulso': k.music(0, round(p * MAX_PULSO))
            elif a.efeito == 'duplo':
                if n % 2: k.music(2, round(g * MAX_BARRA))
                else: k.music(1, round(ag * MAX_CENTRO))
            else:
                agora = time.time()
                if bat: wasd_ate = agora + 0.07
                novo = ('wasd',) if agora < wasd_ate else ('off',) if g < 0.06 else ('steady', min(4, int(g * 5)))
                if novo != estado:                      # só manda quando muda
                    estado = novo
                    k.wasd() if novo[0] == 'wasd' else k.off() if novo[0] == 'off' else k.steady(novo[1])
            if a.medidor:
                print(f'\r{a.efeito} grave {"#" * int(g * 20):20s} agudo {"#" * int(ag * 20):20s} erros {k.erros}', end='', flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        k.music(2, 0); time.sleep(0.05); k.steady(4); print()

main()
