#!/bin/bash
# cut.sh <efi> <outdir> <img MB> <ms after "removed now"> : power cut while the older dumps are removed, then one normal start
EFI=$1; OUT=$2; MB=$3; MS=$4
W=$(mktemp -d /tmp/qr.XXXX); rm -rf "$OUT"; mkdir -p "$OUT/cut" "$OUT/after"
truncate -s ${MB}M $W/esp.img; mformat -i $W/esp.img $FATF -v DUMP ::
mmd -i $W/esp.img ::/EFI ::/EFI/BOOT; mcopy -i $W/esp.img "$EFI" ::/EFI/BOOT/BOOTX64.EFI; mcopy -s -i $W/esp.img "$PREDIR"/* ::/
cp /usr/share/OVMF/OVMF_VARS_4M.fd $W/vars.fd
vm() { exec qemu-system-x86_64 -uuid 5a1c7e02-94d3-4b6f-8e21-0c9d3b7f6a11 -machine q35 -cpu Skylake-Client-v1 -m 2048 -nographic -vga none -device VGA,edid=on -net none \
 -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$W/vars.fd \
 -device qemu-xhci,id=x -device usb-storage,bus=x.0,drive=d0,bootindex=0 -drive if=none,id=d0,format=raw,cache=writethrough,file=$W/esp.img \
 -device intel-hda -device hda-duplex -serial file:$W/ser.txt -monitor none > $W/con.txt 2>&1 < /dev/null; }
vm & P=$!
for i in $(seq 1 800); do grep -qa 'removed now' $W/ser.txt 2>/dev/null && break; sleep 0.1; done
sleep $(printf '0.%03d' $MS); kill -9 $P; wait $P 2>/dev/null
mcopy -s -n -i $W/esp.img ::/LAPTOP-DUMP "$OUT/cut/"; fsck.fat -n $W/esp.img > $OUT/cut/fsck.txt 2>&1
( vm ) & P=$!; for i in $(seq 1 900); do grep -qa 'Press a key to go back' $W/ser.txt 2>/dev/null && break; sleep 0.1; done; sleep 1; kill -9 $P $(pgrep -P $P) 2>/dev/null; wait 2>/dev/null
mcopy -s -n -i $W/esp.img ::/LAPTOP-DUMP "$OUT/after/"; cp $W/ser.txt "$OUT/after/"; mdir -i $W/esp.img ::/ | tail -1 > $OUT/after/free.txt; rm -rf $W
