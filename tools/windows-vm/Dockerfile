# VietBrowser Windows test VM (establish-chromium-fork task 7.1, decision
# 0.4(a) in docs/architecture/fork-decisions.md).
#
# Runs a Windows 11 virtual machine with QEMU and KVM, UEFI Secure Boot
# (OVMF with Microsoft's keys) and a software TPM 2.0 (swtpm). The machine's
# files live in a host folder mounted at /vm: its disk, UEFI variables, TPM
# state, the Windows ISO, the unattended-install disc and a file-exchange
# folder. Use fork/scripts/winvm.py rather than calling docker directly:
#
#   fork/scripts/winvm.py image      # build this image
#   fork/scripts/winvm.py install    # create the disk and install Windows
#   fork/scripts/winvm.py start | stop | status | screenshot
#   fork/scripts/winvm.py ps -- 'Get-ComputerInfo'
#
# Inside the container:
#   start-vm.sh          starts swtpm, the exchange server and QEMU
#   winrm_run.py         runs PowerShell in the guest over WinRM (port 5985,
#                        forwarded from the guest by QEMU's user network)
#   exchange_server.py   serves /vm/exchange to the guest at
#                        http://10.0.2.2:8080/ (GET and PUT)
#   monitor.py           sends a command to the QEMU monitor
#   boot_key.py          presses a key at the ISO's boot prompt, and only there
#
# Pins: Ubuntu 24.04 by digest, and its packages (QEMU 8.2). Ubuntu 22.04's
# QEMU 6.2 crashed (segmentation fault) during a large download in the guest
# on 2026-12-13.

FROM ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      ca-certificates genisoimage ovmf procps python3 python3-winrm \
      qemu-system-x86 qemu-utils swtpm swtpm-tools \
 && rm -rf /var/lib/apt/lists/*

COPY start-vm.sh winrm_run.py exchange_server.py monitor.py boot_key.py /opt/vbvm/
RUN chmod 755 /opt/vbvm/start-vm.sh /opt/vbvm/*.py

WORKDIR /vm
CMD ["/opt/vbvm/start-vm.sh"]
