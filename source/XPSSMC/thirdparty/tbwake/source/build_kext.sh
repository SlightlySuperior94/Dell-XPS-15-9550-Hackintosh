#!/bin/bash
# build_kext.sh <src> <out dir>: XPSTBWake.kext without Xcode (clang 18, MacKernelSDK, Lilu SDK, kx-tools/mkkext.py)
# Headers: tar -xzf /mnt/project-files/build/toolchain-kx/kx-toolchain.tgz -C /tmp/kxroot
set -euo pipefail
S=$(realpath "$1"); mkdir -p "$2"; O=$(realpath "$2"); V=1.0.1; K=/mnt/project-files/build/kx-tools
R=${KXROOT:-/tmp/kxroot}/src
M=${MKSDK:-$R/MacKernelSDK}/Headers; L=${LILU:-$R/Lilu/Lilu}; B=$(ls -d /usr/lib/llvm-*/bin | tail -1)
W=${KEEPW:-$(mktemp -d)}; mkdir -p $W; export PYTHONDONTWRITEBYTECODE=1
cat > $W/unity.cpp <<EOC
#include "$S/kern_start.cpp"
#include "$L/Library/plugin_start.cpp"
#include <mach/kmod.h>
extern "C" {
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(org.xpssmc.XPSTBWake, "$V", XPSTBWake_kern_start, XPSTBWake_kern_stop)
}
EOC
clang++ -target x86_64-apple-macos10.13 -mkernel -fapple-kext -fno-use-cxa-atexit -fno-register-global-dtors-with-atexit -mllvm -disable-atexit-based-global-dtor-lowering \
  -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -fno-rtti -fno-builtin -fno-common -fno-stack-protector -mno-red-zone -mno-sse -mno-mmx -msoft-float -nostdinc -nostdinc++ \
  -fno-jump-tables -fvisibility=hidden -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT -D__MACH__ -DPRODUCT_NAME=XPSTBWake -DMODULE_VERSION=$V -DLILU_KEXTPATCH_SUPPORT -std=gnu++17 -Os \
  -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-unknown-warning-option -Wno-format -I$S -I$L -isystem $M -isystem $($B/clang -print-resource-dir)/include -c $W/unity.cpp -o $W/k.o
X="$O/XPSTBWake.kext/Contents"; mkdir -p "$X/MacOS"
python3 $K/mkkext.py $W/k.o "$X/MacOS/XPSTBWake"; chmod 755 "$X/MacOS/XPSTBWake"
$B/ld64.lld -arch x86_64 -dylib -undefined dynamic_lookup -platform_version macos 10.13 10.13 -o $W/ref.dylib $W/k.o
PYTHONPATH=$K python3 $K/checkkext_str.py $W/k.o "$X/MacOS/XPSTBWake" $W/ref.dylib | tail -2
cp "$S/Info.plist" "$X/Info.plist"
$B/llvm-nm -u "$X/MacOS/XPSTBWake" | awk '{print $NF}' | sort > "$O/imports.txt"; md5sum "$X/MacOS/XPSTBWake" "$X/Info.plist"
# The SDK's class tables are not macOS 26's: only functions up to IOService's own (table ends at 0x850) may be called through a table.
! $B/llvm-objdump -d --no-show-raw-insn "$X/MacOS/XPSTBWake" | grep -oE 'callq?[[:space:]]+\*0x[0-9a-f]+\(%r[^i]' | grep -oE '0x[0-9a-f]+' | while read a; do [ $((a)) -lt $((0x850)) ] || echo "$a"; done | grep . || { echo "a call past IOService's table"; exit 1; }
