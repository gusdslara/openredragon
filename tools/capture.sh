#!/usr/bin/env bash
# Grava o tráfego USB do teclado (cabo ou dongle) enquanto a VM usa o software oficial.
# Uso: tools/capture.sh <nome-da-acao> [cabo|dongle]
#   ex.: tools/capture.sh cor-fixa-vermelho cabo   (Ctrl+C para parar)
set -euo pipefail
NAME="${1:?nome da captura}"; MODE="${2:-cabo}"
PID=$([[ $MODE == dongle ]] && echo 7fff || echo 7504)
LINE=$(lsusb -d 1a2c:$PID) || { echo "dispositivo 1a2c:$PID não encontrado"; exit 1; }
BUS=$((10#$(awk '{print $2}' <<<"$LINE"))); DEV=$((10#$(awk '{print $4}' <<<"$LINE" | tr -d :)))
OUT="$(dirname "$0")/../captures/$(date +%H%M%S)-$NAME-$MODE.pcapng"
echo "capturando bus $BUS dev $DEV em ${OUT%.pcapng}.pcap (Ctrl+C para parar)"
echo "$BUS $DEV" > "${OUT%.pcapng}.dev"   # endereço para filtrar depois
exec python3 "$(dirname "$0")/usbmon_cap.py" "$BUS" "$DEV" "${OUT%.pcapng}.pcap"
