#!/bin/sh
# XPSSMC.prefPane - CLOUD CHECK BUILD (see ../app/build.sh). The product comes from ../build-xps.command (Xcode).
set -e
cd "$(dirname "$0")"
M=../app
CF="-target x86_64-apple-macosx10.15 -O2 -fno-stack-protector -fno-common -ffreestanding -Wall -Wno-unused-parameter
    -Wno-unused-function -Wno-unused-but-set-variable -I$M"
clang $CF -c XPSSMCPane.c -o pane.o
for f in mon_model mon_io mon_draw mon_stats mon_audio mon_disp; do clang $CF -c $M/$f.c -o pane_$f.o; done
lld -flavor darwin -arch x86_64 -bundle -platform_version macos 10.15.0 10.15.0 -o XPSSMC \
  pane.o pane_mon_model.o pane_mon_io.o pane_mon_draw.o pane_mon_stats.o pane_mon_audio.o pane_mon_disp.o \
  $M/tbd/libSystem.tbd $M/tbd/libobjc.tbd $M/tbd/CoreFoundation.tbd $M/tbd/IOKit.tbd $M/tbd/CoreAudio.tbd
P=XPSSMC.prefPane/Contents
mkdir -p $P/MacOS $P/Resources
cp XPSSMC $P/MacOS/; cp XPSSMC.icns Laptop.icns $P/Resources/; cp Model-*.png $P/Resources/ 2>/dev/null; cp Info.plist $P/
cp ../tools/collect-xps-logs.command ../tools/install-xps-efi.command $P/Resources/ 2>/dev/null || true
chmod 755 $P/MacOS/XPSSMC $P/Resources/*.command 2>/dev/null || true
echo "built XPSSMC.prefPane"
