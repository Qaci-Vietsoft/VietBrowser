#!/bin/bash
# Starts the Windows VM inside the container (see Dockerfile). Environment:
#   VB_VM_CPUS      virtual processors (default 8)
#   VB_VM_MEMORY    memory, QEMU syntax (default 16G)
#   VB_VM_INSTALL   1: attach the Windows ISO and the unattended-install disc,
#                   and press a key at the "Press any key to boot from CD"
#                   prompt of the first boot (boot_key.py)
#   VB_VM_ISO       the Windows ISO under /vm (default iso/windows.iso)
set -euo pipefail

VM=/vm
CPUS="${VB_VM_CPUS:-8}"
MEMORY="${VB_VM_MEMORY:-16G}"
ISO="$VM/${VB_VM_ISO:-iso/windows.iso}"

mkdir -p "$VM/tpm" "$VM/exchange"
[ -f "$VM/disk.qcow2" ] || { echo "start-vm.sh: no $VM/disk.qcow2" >&2; exit 2; }
[ -f "$VM/OVMF_VARS.fd" ] || cp /usr/share/OVMF/OVMF_VARS_4M.ms.fd "$VM/OVMF_VARS.fd"

swtpm socket --tpm2 --tpmstate dir="$VM/tpm" \
  --ctrl type=unixio,path="$VM/tpm/swtpm-sock" \
  --log file="$VM/tpm/swtpm.log" --daemon

python3 /opt/vbvm/exchange_server.py --dir "$VM/exchange" --port 8080 \
  >>"$VM/exchange-server.log" 2>&1 &

args=(
  -name vb-windows
  -machine q35,accel=kvm,smm=on
  -cpu host,hv_relaxed,hv_vapic,hv_spinlocks=0x1fff,hv_time
  -smp "$CPUS" -m "$MEMORY"
  -rtc base=utc
  -global driver=cfi.pflash01,property=secure,value=on
  -drive if=pflash,format=raw,unit=0,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.ms.fd
  -drive if=pflash,format=raw,unit=1,file="$VM/OVMF_VARS.fd"
  -chardev socket,id=chrtpm,path="$VM/tpm/swtpm-sock"
  -tpmdev emulator,id=tpm0,chardev=chrtpm -device tpm-tis,tpmdev=tpm0
  -drive file="$VM/disk.qcow2",if=none,id=disk0,format=qcow2,discard=unmap
  -device nvme,drive=disk0,serial=vbdisk0
  -netdev user,id=net0,hostfwd=tcp::5985-:5985,hostfwd=tcp::3389-:3389
  -device e1000e,netdev=net0
  -device qemu-xhci -device usb-tablet
  -vga none -device VGA,edid=on,xres=1920,yres=1080
  -display none -vnc 0.0.0.0:0
  -monitor unix:"$VM/monitor.sock",server,nowait
)
if [ "${VB_VM_INSTALL:-0}" = 1 ]; then
  [ -f "$ISO" ] || { echo "start-vm.sh: no $ISO" >&2; exit 2; }
  args+=(
    -drive file="$ISO",media=cdrom,if=none,id=cd0,readonly=on
    -device ide-cd,drive=cd0,bus=ide.0,bootindex=1
    -drive file="$VM/unattend.iso",media=cdrom,if=none,id=cd1,readonly=on
    -device ide-cd,drive=cd1,bus=ide.1
  )
  # Windows' boot loader on the ISO waits for a key. Press one only while
  # that prompt is on screen: a key pressed later reaches Windows Setup.
  python3 /opt/vbvm/boot_key.py >>"$VM/boot-key.log" 2>&1 &
fi

echo "start-vm.sh: $CPUS processors, $MEMORY, install=${VB_VM_INSTALL:-0}"
exec qemu-system-x86_64 "${args[@]}"
