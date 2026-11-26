#!/bin/sh
# Tira uma foto da webcam pelo PipeWire (funciona com o Kamoso aberto). Uso: tools/cam.sh saida.jpg
ID=$(pw-cli ls Node | awk '/^[[:space:]]*id/{id=$2} /node.name = "v4l2_input/{print id}' | tr -d ',' | head -1)
D=$(mktemp -d); timeout 15 gst-launch-1.0 -q pipewiresrc target-object=$ID num-buffers=8 ! videoconvert ! jpegenc ! multifilesink location=$D/f%02d.jpg
mv "$(ls $D/*.jpg | tail -1)" "${1:-cam.jpg}"; rm -rf $D
