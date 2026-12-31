#!/bin/bash
# XPSUnlock.efi: clang + lld-link (no EDK2, no gnu-efi), a UEFI driver for OpenCore UEFI > Drivers.
set -e
cd "$(dirname "$0")"
CF="-target x86_64-unknown-windows -ffreestanding -fshort-wchar -mno-red-zone -fno-stack-protector -fno-builtin
    -mno-stack-arg-probe -fno-asynchronous-unwind-tables -O2 -Wall -Wno-pointer-sign"
clang $CF -c xpsunlock.c -o xpsunlock.o
lld-link -Brepro -subsystem:efi_boot_service_driver -entry:efi_main -nodefaultlib -out:XPSUnlock.efi xpsunlock.o
ls -l XPSUnlock.efi
