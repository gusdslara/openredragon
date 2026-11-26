#!/usr/bin/env python3
"""Grava N quadros da webcam (PipeWire) e imprime o brilho médio de cada um.
Uso: camseq.py N [pasta]  -> lista de brilho (0-255) por quadro, ~30 fps"""
import subprocess, sys, tempfile, glob, os
from PIL import Image
import numpy as np
n = int(sys.argv[1]); d = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp()
os.makedirs(d, exist_ok=True)
nid = subprocess.run("pw-cli ls Node | awk '/^[[:space:]]*id/{id=$2} /node.name = \"v4l2_input/{print id}' | tr -d ',' | head -1",
                     shell=True, capture_output=True, text=True).stdout.strip()
subprocess.run(['timeout', '60', 'gst-launch-1.0', '-q', 'pipewiresrc', f'target-object={nid}', f'num-buffers={n}',
                '!', 'videoconvert', '!', 'jpegenc', '!', 'multifilesink', f'location={d}/f%03d.jpg'], check=False)
for f in sorted(glob.glob(d + '/f*.jpg')):
    a = np.asarray(Image.open(f).convert('L'), dtype=np.float32)
    h, w = a.shape
    print(round(float(a[int(h*.42):int(h*.95), 0:int(w*.75)].mean()), 1), end=' ')
print()
