#!/bin/sh
# Install XPS EFI.app - CLOUD CHECK BUILD (clang 18 + ld64.lld, the app's .tbd stubs). The product is built on the Mac by
# ../../build-xps.command with xcrun clang against the real frameworks.
set -e
cd "$(dirname "$0")"
M=../../app
clang -target x86_64-apple-macosx10.13 -O2 -fno-stack-protector -fno-common -ffreestanding -Wall -Wno-unused-parameter \
  -Wno-unused-function -c xps_installer.c -o xps_installer.o
lld -flavor darwin -arch x86_64 -execute -platform_version macos 10.13.0 10.13.0 -e _main -o InstallXPSEFI xps_installer.o \
  $M/tbd/libSystem.tbd $M/tbd/libobjc.tbd $M/tbd/CoreFoundation.tbd $M/tbd/IOKit.tbd $M/tbd/AppKit.tbd
echo "linked InstallXPSEFI"
