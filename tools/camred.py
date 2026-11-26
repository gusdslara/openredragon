#!/usr/bin/env python3
"""Foto da webcam e índice de cor da área das teclas: imprime R, G, B médios (pixels mais brilhantes)."""
import subprocess, sys, os
from PIL import Image
import numpy as np
out = sys.argv[1]
subprocess.run([os.path.join(os.path.dirname(__file__), 'cam.sh'), out], check=False)
a = np.asarray(Image.open(out).convert('RGB'), dtype=np.float32)
h, w, _ = a.shape
reg = a[int(h*.12):int(h*.95), 0:int(w*.95)].reshape(-1, 3)
sat = reg.max(1) - reg.min(1)                     # saturação: LED aceso tem cor forte
top = reg[sat > np.percentile(sat, 98)]
print(f'sat98={np.percentile(sat,98):.0f} R={top[:,0].mean():.0f} G={top[:,1].mean():.0f} B={top[:,2].mean():.0f}')
