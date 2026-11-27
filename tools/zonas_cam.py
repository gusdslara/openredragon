#!/usr/bin/env python3
"""Descobre pela webcam quantas zonas de LED o teclado real tem e quais teclas cada uma acende.

Usa só comandos de efeito já conhecidos (nada é gravado além do modo, como em qualquer troca
de efeito): apaga o teclado para tirar uma foto de referência, liga o Serpentine na velocidade
mais lenta e filma. No firmware emulado (emu/) esse efeito acende uma zona por vez, na ordem
    fileira 0 da esquerda para a direita, fileira 1 da direita para a esquerda, e assim por diante,
com um rastro de ~3 zonas. Se o teclado real andar em ~21 passos de várias teclas, ele tem as
mesmas 21 zonas da imagem; se andar tecla por tecla, o firmware de fábrica é outro.

    python3 tools/zonas_cam.py [--quadros 300] [--efeito 0x0f] [--pasta captures/zonas-cam]

Precisa do Kamoso aberto (câmera no PipeWire), do teclado acordado e, de preferência, de pouca luz.
Saída: quadros em --pasta, um mosaico (mosaico.jpg) e, por quadro, a área acesa e a posição da
"cabeça" (região mais forte). No fim, estima quantas posições diferentes a cabeça ocupou.
"""
import argparse, glob, os, subprocess, sys, time
import numpy as np
from PIL import Image
AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('--quadros', type=int, default=300, help='quadros a gravar (~30 por segundo)')
ap.add_argument('--efeito', type=lambda x: int(x, 0), default=0x0f)
ap.add_argument('--vel', type=int, default=0)
ap.add_argument('--pasta', default=os.path.join(AQUI, '..', 'captures', 'zonas-cam'))
ap.add_argument('--limiar', type=float, default=45, help='diferença mínima (0-765) para um pixel contar como aceso')
ap.add_argument('--so-analisar', action='store_true', help='não manda comandos nem grava: reanalisa a pasta')
a = ap.parse_args()

def transporte():
    """Cabo se estiver ligado, senão o dongle 2.4G. Devolve (nome, modo(m, brilho, vel, slot))."""
    for h in glob.glob('/sys/class/hidraw/hidraw*'):
        if '00001A2C:00007504' in open(h + '/device/uevent').read():
            from kb import KB
            k = KB(); return 'cabo', lambda m, b=4, v=3, s=0: k.modo(m, b, v, s)
    import dongle
    dongle.node()
    return 'dongle 2.4G', lambda m, b=4, v=3, s=0: dongle.send([0xbb, 0xaa, 0x99, 0x88, 0xaa, m, b, v, s, 0, 2])

def camera():
    r = subprocess.run("pw-cli ls Node | awk '/^[[:space:]]*id/{id=$2} /node.name = \"v4l2_input/{print id}' | tr -d ',' | head -1",
                       shell=True, capture_output=True, text=True).stdout.strip()
    if not r: sys.exit('webcam não encontrada no PipeWire (abra o Kamoso)')
    return r

def grava(n, prefixo):
    for f in glob.glob(os.path.join(a.pasta, prefixo + '*.jpg')): os.remove(f)
    subprocess.run(['timeout', str(30 + n // 10), 'gst-launch-1.0', '-q', 'pipewiresrc', f'target-object={camera()}', f'num-buffers={n}',
                    '!', 'videoconvert', '!', 'jpegenc', 'quality=92', '!', 'multifilesink', f'location={a.pasta}/{prefixo}%04d.jpg'], check=False)
    return sorted(glob.glob(os.path.join(a.pasta, prefixo + '*.jpg')))

def carrega(f): return np.asarray(Image.open(f).convert('RGB'), dtype=np.int16)

os.makedirs(a.pasta, exist_ok=True)
if not a.so_analisar:
    nome, modo = transporte()
    print(f'usando o {nome}')
    modo(1, 4, 3, 1); time.sleep(1.2)                 # Custom slot 1: tudo apagado
    escuro = grava(12, 'ref')
    modo(0, 4, 3); time.sleep(1.2)                    # Steady: tudo aceso, para saber se o teclado responde
    claro = grava(12, 'lig')
    modo(a.efeito, 4, a.vel); time.sleep(0.2)
    grava(a.quadros, 'q')
    modo(0, 4, 3)                                     # deixa em Steady no fim

ref = np.median(np.stack([carrega(f) for f in sorted(glob.glob(os.path.join(a.pasta, 'ref*.jpg')))[4:]]), 0)
lig = np.median(np.stack([carrega(f) for f in sorted(glob.glob(os.path.join(a.pasta, 'lig*.jpg')))[4:]]), 0)
ganho = np.clip(lig - ref, 0, None)                    # LED aceso só soma luz, e luz colorida
teclado = (ganho.sum(2) > a.limiar) & (ganho.max(2) - ganho.min(2) > a.limiar / 3)
if teclado.mean() < 0.01:
    sys.exit('o teclado não respondeu ao Steady (está dormindo, desligado ou fora do quadro?): '
             f'só {teclado.mean():.2%} da imagem mudou. Aperte uma tecla para acordá-lo e rode de novo.')
ys, xs = np.nonzero(teclado)
print(f'área com LEDs: {teclado.mean():.1%} da imagem, x {xs.min()}..{xs.max()}, y {ys.min()}..{ys.max()}')

quadros = sorted(glob.glob(os.path.join(a.pasta, 'q*.jpg')))
cabecas, areas = [], []
for f in quadros:
    d = np.clip(carrega(f) - ref, 0, None).sum(2) * teclado
    aceso = d > a.limiar
    areas.append(aceso.mean() / teclado.mean())
    if aceso.sum() < 30: cabecas.append(None); continue
    forte = d >= np.percentile(d[aceso], 85)          # a cabeça é o trecho mais brilhante do rastro
    y, x = np.nonzero(forte)
    cabecas.append((float(x.mean()), float(y.mean())))
print('fração do teclado acesa por quadro:', ' '.join(f'{v:.2f}' for v in areas))

# posições distintas da cabeça: junta pontos a menos de `raio` pixels do centro de um grupo já visto
raio = 0.03 * (xs.max() - xs.min())
grupos = []
for i, c in enumerate(cabecas):
    if c is None: continue
    for g in grupos:
        if (g[0] - c[0]) ** 2 + (g[1] - c[1]) ** 2 < raio ** 2: g[2].append(i); break
    else: grupos.append([c[0], c[1], [i]])
grupos = [g for g in grupos if len(g[2]) >= 2]
print(f'\nposições distintas da cabeça: {len(grupos)}  (a imagem emulada daria até 21; bem mais que isso = tecla por tecla)')
for g in grupos: print(f'  x={g[0]:6.0f} y={g[1]:6.0f}  quadros {g[2][0]}..{g[2][-1]} ({len(g[2])})')

# mosaico de 16 quadros espalhados, já como diferença para o escuro (só o que acendeu)
if quadros:
    idx = np.linspace(0, len(quadros) - 1, 16).astype(int)
    h, w = ref.shape[:2]; m = Image.new('RGB', (w // 2 * 4, h // 2 * 4))
    for n, i in enumerate(idx):
        d = np.clip((carrega(quadros[i]) - ref) * 2 + 20, 0, 255).astype(np.uint8)
        m.paste(Image.fromarray(d).resize((w // 2, h // 2)), ((n % 4) * (w // 2), (n // 4) * (h // 2)))
    m.save(os.path.join(a.pasta, 'mosaico.jpg'), quality=88)
    print('mosaico em', os.path.relpath(os.path.join(a.pasta, 'mosaico.jpg')))
