#!/bin/sh
# USB Installer Maker for the XPS 15 9550: x86_64 only, macOS 10.9 and later (make-installer-usb.command needs 10.9 to download).
# Usage: build-usbmaker.sh <build dir from derive_app.py> [debug]. Needs clang-18 and lld-18; no Apple SDK.
set -e
cd "$1"
CF="-O2 -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-common -ffreestanding -Wall -Wno-unused-parameter"
P="USB Installer Maker.app"; F=release
[ "$2" = debug ] && { CF="$CF -DACER_DEBUG=1"; P="Debug/$P"; F=debug; mkdir -p Debug; }
clang-18 -target x86_64-apple-macosx10.6 $CF -c usbmaker/usb_maker.c -o um.o
clang-18 -target x86_64-apple-macosx10.6 -c menubar/start.s -o start.o
ld64.lld-18 -arch x86_64 -execute -platform_version macos 10.6.0 26.0.0 -no_data_const -headerpad 0x400 -e start -o um.bin start.o um.o \
  apptbd/libSystem.tbd apptbd/libobjc.tbd apptbd/CoreFoundation.tbd apptbd/AppKit.tbd
python3 -I menubar/mkthread.py um.bin
mkdir -p "$P/Contents/MacOS" "$P/Contents/Resources"
cp um.bin "$P/Contents/MacOS/USBInstallerMaker"
sed "s|<string>release</string><!-- AcerBuildFlavour -->|<string>$F</string><!-- AcerBuildFlavour -->|" usbmaker/Info.plist > "$P/Contents/Info.plist"
printf 'APPL????' > "$P/Contents/PkgInfo"
cp icons/usb.icns "$P/Contents/Resources/AppIcon.icns"; cp icons/SdCard.icns "$P/Contents/Resources/SdCard.icns"
chmod 755 "$P/Contents/MacOS/USBInstallerMaker"
echo "built $P"
