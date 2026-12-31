#!/bin/sh
# LaptopDump: clang 18 + lld-link, no SDK. X64 for every tree, IA32 for TIGER (32-bit OpenCore).
# 1.4: two builds of the one source - LaptopDump*.efi (EFI application: the picker's Tools entry, or BOOTX64.efi on a
# plain UEFI stick) and LaptopDumpDrv*.efi (boot-service driver: UEFI > Drivers, runs by itself at every start and
# stays loaded for the input-late snapshots).
set -e  # LaptopDump and PickerPower
cd "$(dirname "$0")"
CF="-ffreestanding -fno-builtin -fshort-wchar -mno-red-zone -mno-sse -mno-mmx -fno-stack-protector -O1 -Wall -Wextra -Wshadow"
for kind in app drv full xps; do
    D=""; SUB=efi_application; N=LaptopDump
    [ $kind = drv ] && { D=-DDUMP_DRIVER; SUB=efi_boot_service_driver; N=LaptopDumpDrv; }
    [ $kind = full ] && { D="-DDUMP_DRIVER -DFULL_ONCE"; SUB=efi_boot_service_driver; N=LaptopDumpOnce; }     # 1.6.3: every step once, for a picker that takes no keys
    [ $kind = xps ] && { D="-DDUMP_DRIVER -DFULL_ONCE -DXPS_ONCE"; SUB=efi_boot_service_driver; N=LaptopDumpXPS; }     # xps-1224t: one whole dump by itself, then nothing
    clang -target x86_64-unknown-windows $CF $D -c LaptopDump.c -o $N.x64.obj
    lld-link /subsystem:$SUB /entry:efi_main /nodefaultlib /out:$N.efi $N.x64.obj
    clang -target i386-unknown-windows $CF $D -c LaptopDump.c -o $N.ia32.obj
    lld-link /machine:x86 /subsystem:$SUB /entry:efi_main /nodefaultlib /safeseh:no /out:$N-IA32.efi $N.ia32.obj
done
rm -f *.obj
[ -f PickerPower.c ] || exit 0
# 26 Nov: PickerPower (OpenDuet Restart / Shut Down), a boot-service driver for UEFI > Drivers
clang -target x86_64-unknown-windows $CF -c PickerPower.c -o PickerPower.x64.obj
lld-link /subsystem:efi_boot_service_driver /entry:efi_main /nodefaultlib /out:PickerPower.efi PickerPower.x64.obj
clang -target i386-unknown-windows $CF -c PickerPower.c -o PickerPower.ia32.obj
lld-link /machine:x86 /subsystem:efi_boot_service_driver /entry:efi_main /nodefaultlib /safeseh:no /out:PickerPower-IA32.efi PickerPower.ia32.obj
rm -f *.obj
