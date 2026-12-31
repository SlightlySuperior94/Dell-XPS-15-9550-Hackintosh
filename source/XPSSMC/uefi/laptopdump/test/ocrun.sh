#!/bin/bash
# ocrun.sh <LaptopDump.efi> <outdir> <secs> [cpu] : started from a real OpenCore picker (the XPS's own OpenCore.efi) by its time-out
EFI=$1; OUT=$2; T=$3
W=$(mktemp -d /tmp/qr.XXXX); rm -rf "$OUT"; mkdir -p "$OUT" $W/d/EFI/BOOT $W/d/EFI/OC/{Drivers,Tools,ACPI,Kexts,Resources}
X=/home/user/w/xb/xb/src/EFI; cp $X/BOOT/BOOTx64.efi $W/d/EFI/BOOT/BOOTX64.EFI; cp $X/OC/OpenCore.efi $W/d/EFI/OC/; cp $X/OC/Drivers/OpenRuntime.efi $W/d/EFI/OC/Drivers/; cp "$EFI" $W/d/EFI/OC/Tools/LaptopDump.efi
python3 - $W/d/EFI/OC/config.plist <<'PY'
import plistlib,sys
c=plistlib.load(open('/home/user/w/xb/xb/src/EFI/OC/config.plist','rb'))
c['ACPI'].update(Add=[],Delete=[],Patch=[]); c['Booter']['Patch']=[]; c['Booter']['MmioWhitelist']=[]
for k in c['Booter']['Quirks']:
    if isinstance(c['Booter']['Quirks'][k],bool): c['Booter']['Quirks'][k]=False
for k in ('Add','Block','Force','Patch'): c['Kernel'][k]=[]
c['Misc']['Boot'].update(PickerMode='Builtin',HideAuxiliary=False,Timeout=60,ShowPicker=True,HibernateMode='None',LauncherOption='Disabled',PickerAttributes=0,PollAppleHotKeys=False)
c['Misc']['Security']['ScanPolicy']=0; c['Misc']['Entries']=[]; c['Misc']['BlessOverride']=[]
t=[x for x in c['Misc']['Tools'] if x['Path']=='LaptopDump.efi'][0]; t['Auxiliary']=False; c['Misc']['Tools']=[t]
d=[x for x in c['UEFI']['Drivers'] if x['Path']=='OpenRuntime.efi']; c['UEFI']['Drivers']=d
c['UEFI']['Output']['TextRenderer']='SystemText'; c['UEFI']['Audio']['AudioSupport']=False; c['UEFI']['APFS']['EnableJumpstart']=False
c['Misc']['Debug'].update(Target=3 | 64); print(t)
plistlib.dump(c,open(sys.argv[1],'wb'))
PY
truncate -s 300M $W/esp.img; mformat -i $W/esp.img -F -v EFI ::; mcopy -s -i $W/esp.img $W/d/EFI ::/; mcopy -s -i $W/esp.img "$PREDIR"/* ::/
cp /usr/share/OVMF/OVMF_VARS_4M.fd $W/vars.fd
(for i in $(seq 1 300); do grep -qa 'Choose the Operating' $W/ser.txt 2>/dev/null && break; sleep 0.2; done; sleep 1; python3 -c "import socket,time;s=socket.socket(socket.AF_UNIX);s.connect('$W/mon');time.sleep(.3);s.send(b'sendkey 2\n');time.sleep(.3)") &
timeout $T qemu-system-x86_64 -uuid 5a1c7e02-94d3-4b6f-8e21-0c9d3b7f6a11 -machine q35 -cpu Skylake-Client-v1 -m 2048 -display none -device VGA,edid=on -net none \
 -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$W/vars.fd \
 -device qemu-xhci,id=x -device usb-storage,bus=x.0,drive=d0,bootindex=0 -drive if=none,id=d0,format=raw,file=$W/esp.img \
 -device usb-kbd,bus=x.0 -device usb-tablet,bus=x.0 -device intel-hda -device hda-duplex -serial file:$W/ser.txt -monitor unix:$W/mon,server,nowait > $W/con.txt 2>&1 < /dev/null
mcopy -s -n -i $W/esp.img ::/LAPTOP-DUMP "$OUT/" || echo "no dump"; mcopy -n -i $W/esp.img '::/opencore*.txt' "$OUT/" 2>/dev/null
cp $W/ser.txt "$OUT/"; fsck.fat -n $W/esp.img > $OUT/fsck.txt 2>&1; rm -rf $W
