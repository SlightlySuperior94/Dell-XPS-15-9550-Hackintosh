#!/bin/bash
# bld.sh <NVMeFix source dir> <out dir> [version]: NVMeFix.kext in the cloud (clang 18, MacKernelSDK, Lilu headers, kx-tools)
set -euo pipefail
S=$(realpath "$1"); mkdir -p "$2"; O=$(realpath "$2"); V=${3:-1.1.4}; K=/mnt/project-files/build/kx-tools; M=/tmp/kb/MacKernelSDK/Headers; L=/tmp/kb/LiluSDK2; B=/usr/lib/llvm-18/bin
case "${4:-release}" in release) FD=-DXPS_RELEASE ;; debug) FD=-DDEBUG ;; *) echo "release or debug"; exit 1 ;; esac    # xps-1224t: fourth argument, release (no log line built in) or debug
W=$(mktemp -d); export PYTHONDONTWRITEBYTECODE=1
{ echo "#include \"$S/xps_flavour.h\""; for f in NVMeFix nvme_apst nvme_pm nvme_quirks $([ -f "$S/guard.cpp" ] && echo guard); do echo "#include \"$S/$f.cpp\""; done
cat <<EOC
#include "$L/Library/plugin_start.cpp"
#include <mach/kmod.h>
extern "C" {
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(org.acidanthera.NVMeFix, "$V", NVMeFix_kern_start, NVMeFix_kern_stop)
}
EOC
} > $W/unity.cpp
clang++ -target x86_64-apple-macos10.13 -mkernel -fapple-kext -fno-use-cxa-atexit -fno-register-global-dtors-with-atexit -mllvm -disable-atexit-based-global-dtor-lowering \
  -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -fno-rtti -fno-builtin -fno-common -fno-stack-protector -mno-red-zone -mno-sse -mno-mmx -msoft-float -nostdinc -nostdinc++ \
  -fno-jump-tables -fvisibility=hidden $FD -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT -D__MACH__ -DMACH_ASSERT=1 ${XD:-} -DPRODUCT_NAME=NVMeFix -DMODULE_VERSION=$V -std=gnu++17 -Os \
  -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-unknown-warning-option -Wno-format -I$S -I$L -isystem $M -isystem $($B/clang -print-resource-dir)/include -c $W/unity.cpp -o $W/k.o
X="$O/NVMeFix.kext/Contents"; mkdir -p "$X/MacOS"
python3 $K/mkkext.py $W/k.o "$X/MacOS/NVMeFix"; chmod 755 "$X/MacOS/NVMeFix"
$B/ld64.lld -arch x86_64 -dylib -undefined dynamic_lookup -platform_version macos 10.13 10.13 -o $W/ref.dylib $W/k.o
PYTHONPATH=$K python3 $K/checkkext_str.py $W/k.o "$X/MacOS/NVMeFix" $W/ref.dylib | tail -2
sed "s/\$(EXECUTABLE_NAME)/NVMeFix/; s/\$(PRODUCT_BUNDLE_IDENTIFIER)/org.acidanthera.NVMeFix/; s/\$(PRODUCT_NAME:rfc1034identifier)/NVMeFix/; s/\$(PRODUCT_NAME)/NVMeFix/; s/\$(MODULE_VERSION)/$V/" "$S/Info.plist" > "$X/Info.plist"
$B/llvm-nm -u "$X/MacOS/NVMeFix" | awk '{print $NF}' | sort > "$O/imports.txt"; wc -l < "$O/imports.txt"; md5sum "$X/MacOS/NVMeFix"
