#!/bin/bash
# XPSBios.efi: clang + lld-link (no EDK2, no gnu-efi); host_ifr: the same IFR reader for a desktop
set -e
cd "$(dirname "$0")"
CF="-target x86_64-unknown-windows -ffreestanding -fshort-wchar -mno-red-zone -fno-stack-protector -fno-builtin
    -mno-stack-arg-probe -fno-asynchronous-unwind-tables -O2 -Wall -Wno-pointer-sign"
clang $CF -c xpsbios.c -o xpsbios.o
clang $CF -c ifr.c -o ifr.o
lld-link -Brepro -subsystem:efi_application -entry:efi_main -nodefaultlib -out:XPSBios.efi xpsbios.o ifr.o
clang $CF -DXPSBIOS_TEST -c xpsbios.c -o xpsbios-test.o
lld-link -Brepro -subsystem:efi_application -entry:efi_main -nodefaultlib -out:XPSBios-test.efi xpsbios-test.o ifr.o
cc -O1 -Wall -o host_ifr host_ifr.c ifr.c
ls -l XPSBios.efi host_ifr
