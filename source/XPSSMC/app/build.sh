#!/bin/sh
# XPSSMC.app (menu bar item) - CLOUD CHECK BUILD (clang 18 + ld64.lld, hand-written .tbd stubs, LC_MAIN, macOS 10.15+).
# The product is built on a Mac with Xcode by ../build-xps.command; this one only proves the sources compile and link.
set -e
cd "$(dirname "$0")"
CF="-target x86_64-apple-macosx10.13 -O2 -fno-stack-protector -fno-common -ffreestanding -Wall -Wno-unused-parameter
    -Wno-unused-function -Wno-unused-but-set-variable"
for f in mon_model mon_io mon_draw mon_audio mon_stats mon_disp ddc_core mon_app; do clang $CF -c $f.c -o $f.o; done
lld -flavor darwin -arch x86_64 -execute -platform_version macos 10.13.0 10.13.0 -e _main -o XPSSMCMonitor \
  mon_model.o mon_io.o mon_draw.o mon_audio.o mon_stats.o mon_disp.o ddc_core.o mon_app.o \
  tbd/libSystem.tbd tbd/libobjc.tbd tbd/CoreFoundation.tbd tbd/IOKit.tbd tbd/AppKit.tbd tbd/HIToolbox.tbd tbd/CoreServices.tbd tbd/CoreAudio.tbd tbd/CoreGraphics.tbd
A="XPSSMC.app/Contents"
mkdir -p "$A/MacOS" "$A/Resources"
cp XPSSMCMonitor "$A/MacOS/"; cp Info.plist "$A/"; printf 'APPL????' > "$A/PkgInfo"
cp AppIcon.icns "$A/Resources/XPSSMC.icns"
chmod 755 "$A/MacOS/XPSSMCMonitor"
echo "built $A"
