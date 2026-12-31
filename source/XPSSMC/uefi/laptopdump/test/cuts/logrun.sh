#!/bin/bash
# logrun.sh <efi> <outdir> <img MB> <secs> : one start, every write to the disk logged (blklogwrites); keeps base.img and log
EFI=$1; OUT=$2; MB=$3; T=$4
rm -rf "$OUT"; mkdir -p "$OUT"
if [ -n "$IMG" ]; then cp "$IMG" $OUT/base.img; else
truncate -s ${MB}M $OUT/base.img; mformat -i $OUT/base.img $FATF -v DUMP ::
mmd -i $OUT/base.img ::/EFI ::/EFI/BOOT; [ -n "$PREDIR" ] && mcopy -s -i $OUT/base.img "$PREDIR"/* ::/; fi
[ -n "$NOCOPY" ] || mcopy -o -i $OUT/base.img "$EFI" ::/EFI/BOOT/BOOTX64.EFI
cp $OUT/base.img $OUT/esp.img; truncate -s 1M $OUT/log.img; cp /usr/share/OVMF/OVMF_VARS_4M.fd $OUT/vars.fd
qemu-system-x86_64 -uuid 5a1c7e02-94d3-4b6f-8e21-0c9d3b7f6a11 -machine q35 -cpu Skylake-Client-v1 -m 2048 -nographic -vga none -device VGA,edid=on -net none \
 -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$OUT/vars.fd \
 -blockdev driver=file,filename=$OUT/esp.img,node-name=f0 -blockdev driver=file,filename=$OUT/log.img,node-name=l0 \
 -blockdev driver=blklogwrites,file=f0,log=l0,node-name=d0 $RTC \
 -device qemu-xhci,id=x -device usb-storage,bus=x.0,drive=d0,bootindex=0 \
 -device intel-hda -device hda-duplex -serial file:$OUT/ser.txt -monitor none > $OUT/con.txt 2>&1 < /dev/null & P=$!
for i in $(seq 1 $((T*10))); do grep -qaE "${STOP:-Press a key to go back|start again}" $OUT/ser.txt 2>/dev/null && break; kill -0 $P 2>/dev/null || break; sleep 0.1; done; sleep 1; kill $P; wait $P 2>/dev/null
mkdir -p $OUT/d/LAPTOP-DUMP; mcopy -n -i $OUT/esp.img "::/LAPTOP-DUMP/*.txt" $OUT/d/LAPTOP-DUMP/ < /dev/null 2>/dev/null; for q in $(mdir -b -i $OUT/esp.img ::/LAPTOP-DUMP 2>/dev/null | grep "/$" | sed "s,.*DUMP/,,; s,/,,"); do mcopy -s -n -i $OUT/esp.img ::/LAPTOP-DUMP/$q $OUT/d/LAPTOP-DUMP/ < /dev/null 2>/dev/null; done; fsck.fat -n $OUT/esp.img > $OUT/fsck.txt 2>&1; ls -la $OUT | tail -9
