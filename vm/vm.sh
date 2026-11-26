#!/usr/bin/env bash
# VM Windows para rodar o software oficial da Redragon e capturar o tráfego USB.
# Uso:
#   vm/vm.sh install /caminho/Win11.iso   # primeira vez (cria disco de 64G)
#   vm/vm.sh run [cabo|dongle]            # roda com o teclado (ou dongle) repassado à VM
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
IMG="${VM_DIR:-$HOME/.local/share/openredragon-vm}"
mkdir -p "$IMG"
DISK="$IMG/win.qcow2"; VARS="$IMG/OVMF_VARS.fd"; TPM="$IMG/tpm"
RAM="${VM_RAM:-4G}"

[[ -f "$VARS" ]] || cp /usr/share/edk2/x64/OVMF_VARS.4m.fd "$VARS"
[[ -f "$DISK" ]] || qemu-img create -f qcow2 "$DISK" 64G

# TPM 2.0 emulado (exigido pelo Windows 11)
mkdir -p "$TPM"
swtpm socket --tpm2 --tpmstate dir="$TPM" --ctrl type=unixio,path="$TPM/sock" --daemon
sleep 0.5

ARGS=(
  -enable-kvm -machine q35,smm=on -cpu host -smp 4 -m "$RAM"
  -global driver=cfi.pflash01,property=secure,value=on
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/edk2/x64/OVMF_CODE.secboot.4m.fd
  -drive if=pflash,format=raw,file="$VARS"
  -chardev socket,id=chrtpm,path="$TPM/sock" -tpmdev emulator,id=tpm0,chardev=chrtpm -device tpm-tis,tpmdev=tpm0
  -drive file="$DISK",if=none,id=d0,format=qcow2 -device nvme,drive=d0,serial=redragon
  -device qemu-xhci,id=xhci -device usb-tablet
  -nic user,model=e1000e
  -display gtk -vga virtio
  -name openredragon-win
)

case "${1:-}" in
  install)
    ISO="${2:?informe o caminho da ISO do Windows}"
    ARGS+=(-drive file="$ISO",media=cdrom,if=none,id=cd0 -device ide-cd,drive=cd0,bootindex=0)
    ;;
  run)
    case "${2:-cabo}" in
      cabo)   ARGS+=(-device usb-host,bus=xhci.0,vendorid=0x1a2c,productid=0x7504) ;;
      dongle) ARGS+=(-device usb-host,bus=xhci.0,vendorid=0x1a2c,productid=0x7fff) ;;
      *) echo "use: cabo|dongle"; exit 1 ;;
    esac
    # pasta compartilhada simples: ISO de dados opcional com o instalador da Redragon
    [[ -f "$DIR/redragon.iso" ]] && ARGS+=(-drive file="$DIR/redragon.iso",media=cdrom,if=none,id=cd1 -device ide-cd,drive=cd1)
    ;;
  *) sed -n 2,5p "$0"; exit 1 ;;
esac

exec qemu-system-x86_64 "${ARGS[@]}"
