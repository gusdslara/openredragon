#!/usr/bin/env python3
"""Espectro por colunas para o Kumara: o lado do PC, pronto para quando o teclado aceitar
um comando por coluna. Divide o áudio em zonas (colunas de N teclas), calcula a altura de
cada uma (0 a 6 fileiras) e entrega a um destino:

  --destino tela      desenha o teclado no terminal (pré-visualização)
  --destino teclado   o que o firmware original permite hoje: barra por fileiras (Music 2)
                      com a média das zonas
  --destino ambos     os dois (padrão)
  --destino emulador  firmware com o patch de zonas rodando no emulador (emu/): o quadro vai pelo
                      USB emulado (07 A0) e o que aparece é o brilho medido nos pinos dos LEDs

Para ligar um comando novo de coluna, basta escrever uma classe com o método
quadro(alturas) (lista de inteiros 0..6, da esquerda para a direita) e registrá-la em DESTINOS.

Uso: tools/espectro.py [--largura 2] [--fmin 40] [--fmax 12000] [--destino ambos] [--teste]
"""
import argparse, colorsys, math, os, subprocess, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

FILEIRAS, COLUNAS = 6, 18                  # TKL: 15 colunas do bloco principal + 3 de navegação
RATE, HOP, WIN = 44100, 735, 4096          # 60 quadros/s; janela longa para separar os graves

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('--largura', type=int, default=2, help='teclas por coluna do espectro (1, 2 ou 3)')
ap.add_argument('--fmin', type=float, default=40)
ap.add_argument('--fmax', type=float, default=12000)
ap.add_argument('--destino', default='ambos', choices=('tela', 'teclado', 'ambos', 'emulador'))
ap.add_argument('--queda', type=float, default=0.85, help='suavização da descida')
ap.add_argument('--ganho', type=float, default=1.0)
ap.add_argument('--saida', help='sink do PipeWire (padrão: o que está tocando)')
ap.add_argument('--teste', action='store_true', help='sem áudio: onda sintética passando pelas zonas')
a = ap.parse_args()
ZONAS = math.ceil(COLUNAS / a.largura)

class Tela:
    """Desenha o teclado no terminal, cada zona na cor fixa da sua coluna (vermelho -> roxo)."""
    def __init__(self):
        self.cor = [tuple(int(c * 255) for c in colorsys.hsv_to_rgb(0.78 * z / max(1, ZONAS - 1), 1, 1)) for z in range(ZONAS)]
        self.primeiro = True
    def quadro(self, alturas):
        linhas = []
        for f in range(FILEIRAS, 0, -1):                       # fileira de cima primeiro
            s = ''
            for z, h in enumerate(alturas):
                r, g, b = self.cor[z]; larg = min(a.largura, COLUNAS - z * a.largura) * 2
                s += (f'\x1b[38;2;{r};{g};{b}m' + '█' * larg if h >= f else '\x1b[38;5;238m' + '·' * larg) + ' '
            linhas.append(s + '\x1b[0m')
        linhas.append(' '.join(f'{b:>{min(a.largura, COLUNAS - z * a.largura) * 2}}' for z, b in enumerate(ROTULOS)))
        if not self.primeiro: sys.stdout.write(f'\x1b[{len(linhas)}A')
        self.primeiro = False
        sys.stdout.write('\n'.join(linhas) + '\n'); sys.stdout.flush()
    def fim(self): pass

class TecladoFileiras:
    """Firmware original: não há comando por coluna; manda a média como barra por fileiras."""
    def __init__(self):
        from kb import KB
        self.k = KB(0.002); self.k.modo(1, 4, 3, 1)
    def quadro(self, alturas):
        self.k.music(2, round(sum(alturas) / len(alturas) / FILEIRAS * 0x64))
    def fim(self):
        self.k.music(2, 0); time.sleep(0.05); self.k.steady(4)

class Emulador:
    """Firmware com patch rodando no emulador. O display do firmware são 21 zonas numa grade de
    fileiras com 4, 4, 4, 3, 4 e 2 zonas, então o espectro vira 4 bandas (colunas de zonas)."""
    BANDAS = 4
    def __init__(self):
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'emu'))
        import k552, patch_zonas
        self.k552, self.pz = k552, patch_zonas
        if not k552.IMAGEM.exists(): sys.exit('falta emu/fw/k552krs.bin: rode python3 emu/extrair_fw.py')
        patch_zonas.SAIDA.write_bytes(patch_zonas.aplica(k552.IMAGEM.read_bytes())[0])
        print('ligando o firmware com patch no emulador...'); self.k = k552.K552(patch_zonas.SAIDA)
        self.k.liga(); self.k.enumera(); self.k.modo(0, 4); self.k.roda(300_000)
        self.primeiro = True; self.livre = 0.0
    def quadro(self, alturas):
        t0 = time.perf_counter()
        if t0 < self.livre: return                               # emulador mais lento que o áudio: pula quadros
        n = len(alturas)
        bandas = [max(alturas[j * n // self.BANDAS:max((j + 1) * n // self.BANDAS, j * n // self.BANDAS + 1)]) for j in range(self.BANDAS)]
        niveis = [0] * 21
        for f, linha in enumerate(self.k552.GRADE):              # f = 0 é a fileira de cima
            for i, z in enumerate(linha):
                h = max(bandas[i * self.BANDAS // len(linha):(i + 1) * self.BANDAS // len(linha)])
                niveis[z] = 3 if h >= FILEIRAS - f else 0
        self.k.feature(self.pz.empacota(niveis))
        self.k.brilho(); self.k.roda(26_000)                     # uma varredura completa dos 5 grupos
        linhas = self.k552.desenha(self.k.brilho()) + ['bandas: ' + ' '.join(str(b) for b in bandas) + '   (brilho medido nos pinos do chip emulado)']
        if not self.primeiro: sys.stdout.write(f'\x1b[{len(linhas)}A')
        self.primeiro = False
        sys.stdout.write('\n'.join(l + '\x1b[K' for l in linhas) + '\n'); sys.stdout.flush()
        self.livre = time.perf_counter() + (time.perf_counter() - t0) * 0.3
    def fim(self): pass

DESTINOS = {'tela': [Tela], 'teclado': [TecladoFileiras], 'ambos': [Tela, TecladoFileiras], 'emulador': [Emulador]}

# faixas logarítmicas: zona 0 = graves (canto do Ctrl/Esc), última = agudos
bordas = np.geomspace(a.fmin, a.fmax, ZONAS + 1)
ROTULOS = [f'{b:.0f}' if b < 1000 else f'{b / 1000:.0f}k' for b in bordas[:-1]]
freqs = np.fft.rfftfreq(WIN, 1 / RATE)
mascaras = [(freqs >= lo) & (freqs < hi) for lo, hi in zip(bordas, bordas[1:])]
for i, m in enumerate(mascaras):                                # zona estreita demais: pega o bin mais próximo
    if not m.any(): m[np.argmin(np.abs(freqs - (bordas[i] + bordas[i + 1]) / 2))] = True
inclinacao = np.array([(z + 1) ** 0.5 for z in range(ZONAS)])   # compensa a queda natural dos agudos

def espectros():
    if a.teste:
        t0 = time.time()
        while True:
            t = time.time() - t0
            yield np.array([0.5 + 0.5 * math.sin(t * 3 - z * 0.7) for z in range(ZONAS)])
            time.sleep(HOP / RATE)
    sinks = [l.split('\t') for l in subprocess.run(['pactl', 'list', 'short', 'sinks'], capture_output=True, text=True).stdout.splitlines()]
    tocando = [x[1] for x in sinks if x[-1] == 'RUNNING']
    sink = a.saida or (tocando[0] if tocando else subprocess.run(['pactl', 'get-default-sink'], capture_output=True, text=True).stdout.strip())
    print(f'capturando "{sink}"; Ctrl+C para parar')
    rec = subprocess.Popen(['parec', f'--device={sink}.monitor', '--format=s16le', '--channels=1', f'--rate={RATE}', '--latency-msec=15'], stdout=subprocess.PIPE)
    janela = np.hanning(WIN); buf = np.zeros(WIN, dtype=np.float32); pico = 1e-4
    try:
        while True:
            raw = rec.stdout.read(HOP * 2)
            if len(raw) < HOP * 2: break
            buf = np.concatenate((buf[HOP:], np.frombuffer(raw, dtype='<i2').astype(np.float32) / 32768))
            esp = np.abs(np.fft.rfft(buf * janela)) / WIN
            e = np.array([esp[m].max() for m in mascaras]) * inclinacao
            pico = max(float(e.max()), pico * 0.9995, 1e-4)     # um pico só para todas: preserva o formato do espectro
            yield np.minimum(1.0, a.ganho * e / pico) ** 0.6
    finally:
        rec.terminate()

def main():
    destinos = [d() for d in DESTINOS[a.destino]]
    nivel = np.zeros(ZONAS)
    try:
        for x in espectros():
            nivel = np.where(x > nivel, x, nivel * a.queda + x * (1 - a.queda))
            alturas = [int(round(v * FILEIRAS)) for v in nivel]
            for d in destinos: d.quadro(alturas)
    except KeyboardInterrupt:
        pass
    finally:
        for d in destinos: d.fim()

main()
