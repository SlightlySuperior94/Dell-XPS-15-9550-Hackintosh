#!/bin/bash
# run3.sh <efi> <outdir> <img MB> <starts> <secs> : the same disk started several times. env: PREDIR = contents copied to the disk first, FATF
set -e
EFI=$1; OUT=$2; MB=$3; N=$4; T=$5
W=$(mktemp -d /tmp/qr.XXXX); rm -rf "$OUT"; mkdir -p "$OUT"
truncate -s ${MB}M $W/esp.img; mformat -i $W/esp.img $FATF -v DUMP ::
mmd -i $W/esp.img ::/EFI ::/EFI/BOOT; mcopy -i $W/esp.img "$EFI" ::/EFI/BOOT/BOOTX64.EFI
[ -n "$PREDIR" ] && mcopy -s -i $W/esp.img "$PREDIR"/* ::/
cp /usr/share/OVMF/OVMF_VARS_4M.fd $W/vars.fd
for i in $(seq 1 $N); do
timeout $T qemu-system-x86_64 -uuid 5a1c7e02-94d3-4b6f-8e21-0c9d3b7f6a11 -machine q35 -cpu Skylake-Client-v1 -m 2048 -nographic -vga none -device VGA,edid=on -net none \
 -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$W/vars.fd \
 -device qemu-xhci,id=x -device usb-storage,bus=x.0,drive=d0,bootindex=0 -drive if=none,id=d0,format=raw,file=$W/esp.img \
 -device intel-hda -device hda-duplex -serial file:$W/ser.txt -monitor none > $W/con.txt 2>&1 < /dev/null || true
mkdir $OUT/$i; mcopy -s -n -i $W/esp.img ::/LAPTOP-DUMP "$OUT/$i/" 2>/dev/null || echo "no dump"
cp $W/ser.txt "$OUT/$i/"; mdir -i $W/esp.img ::/ | tail -1 > $OUT/$i/free.txt; fsck.fat -n $W/esp.img > $OUT/$i/fsck.txt 2>&1 || true
done
rm -rf $W
