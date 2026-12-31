#!/bin/bash
# build-xps.command - builds everything XPSSMC adds to the Dell XPS 15 9550 EFI, with Xcode, then makes the EFI zip.
#
#   Double-click it (any Mac with Xcode; the XPS itself works too). Nothing outside this XPSSMC folder is written,
#   except EFI-XPS9550-READY.zip next to it, one folder up.
#
#   kext/XPSSMC.kext            companion kext (sleep / wake count, SD reader check) - MacKernelSDK, clang -fapple-kext
#   rtsx -> RealtekCardReader   FireWolf RTS525A driver 0.9.8 + the IOMMU mapping fix, as 0.9.40, release and debug (clang)
#   app/XPSSMC.app              menu bar monitor (plain C on the Objective-C runtime)
#   pane/XPSSMC.prefPane        preference pane
#   then tools/make-xps-efi.py  -> ../EFI-XPS9550-READY.zip
#
# Needs only the Command Line Tools (xcode-select --install); no Xcode project is used.
# Log: build/build.log (the lines that matter are printed too).
set -o pipefail
cd "$(dirname "$0")" || exit 1
# build/ may be a link to another disk; never make an empty build/ in its place
if [ -h build ] && [ ! -d build/ ]; then
	echo "build/ points to $(readlink build), which is not mounted."
	exit 1
fi
HERE="$(pwd)"
OUT="$HERE/build/out"
LOG="$HERE/build/build.log"
mkdir -p "$OUT"
: > "$LOG"
say() { echo "$@"; echo "$@" >> "$LOG"; }
die() { say "FAILED: $*"; say "(full log: $LOG)"; exit 1; }
python3 -I tools/check_sheet_fit.py tools/installer app pane >> "$LOG" 2>&1 || die "check_sheet_fit: a sheet or panel does not fit (see the log)"   # 1530k (blocking)
python3 -I tools/check_open_main2.py pane --allow tools/allow-xps-pane.json >> "$LOG" 2>&1 || die "check_open_main2: the pane runs a command on the main thread at open (see the log)"   # 1530l open-gate v2 (blocking)
python3 -I tools/check_open_main2.py app --allow tools/allow-xps-app.json >> "$LOG" 2>&1 || die "check_open_main2: the menu app runs a command on the main thread at open (see the log)"   # 1530l open-gate v2 (blocking)
run() { echo "+ $*" >> "$LOG"; "$@" >> "$LOG" 2>&1; }

# 20 Nov 2026:
# macOS ties Accessibility / Input Monitoring to the app's signature. An ad-hoc signature changes with every
# build, so each build lost them (still "on" in Settings, but for the old copy). A local self-signed code-signing
# certificate in the login keychain keeps the signature's identity the same from build to build. Made once; nothing
# leaves this Mac. If it cannot be made or used, the build falls back to ad-hoc signing as before.
SIGN_ID="XPSSMC Local Code Signing"
SIGN_WITH=-
sign_setup() {
	[ -z "$XPS_ADHOC_SIGN" ] || return 0   # ad-hoc: the public download is built this way
	if security find-certificate -c "$SIGN_ID" >/dev/null 2>&1; then SIGN_WITH="$SIGN_ID"; return 0; fi
	say "== local code-signing certificate ($SIGN_ID, made once, keeps permissions across builds)"
	local T; T=$(mktemp -d /tmp/xpssmc-sign.XXXXXX) || return 1
	cat > "$T/c.cnf" <<CNF
[req]
distinguished_name = dn
x509_extensions = ext
prompt = no
[dn]
CN = $SIGN_ID
[ext]
basicConstraints = critical,CA:false
keyUsage = critical,digitalSignature
extendedKeyUsage = critical,codeSigning
CNF
	if /usr/bin/openssl req -x509 -newkey rsa:2048 -nodes -keyout "$T/k.pem" -out "$T/c.pem" -days 7300 -config "$T/c.cnf" >> "$LOG" 2>&1 \
		&& /usr/bin/openssl pkcs12 -export -inkey "$T/k.pem" -in "$T/c.pem" -out "$T/c.p12" -passout pass:xpssmc >> "$LOG" 2>&1 \
		&& security import "$T/c.p12" -k "$HOME/Library/Keychains/login.keychain-db" -P xpssmc -T /usr/bin/codesign >> "$LOG" 2>&1; then
		SIGN_WITH="$SIGN_ID"
		say "   made and added to the login keychain"
	else
		say "   could not be made - ad-hoc signing (permissions have to be allowed again after each build)"
	fi
	rm -rf "$T"
}
xsign() {   # xsign <bundle> [--deep]: the local identity, else ad-hoc
	if [ "$SIGN_WITH" != - ] && codesign --force $2 --timestamp=none --sign "$SIGN_WITH" "$1" >> "$LOG" 2>&1; then
		say "   signed: $SIGN_WITH ($(codesign -dr - "$1" 2>&1 | grep -o 'designated.*' | cut -c1-60)...)"
		return 0
	fi
	[ "$SIGN_WITH" != - ] && say "   ($SIGN_WITH did not sign - ad-hoc instead)"
	codesign --force $2 --sign - "$1" >> "$LOG" 2>&1
}

say "== XPSSMC build $(date '+%Y-%m-%d %H:%M')"
# 1210q (owner 10 Dec
#): "Ready to use/" holds the last zip that passed a whole build; it is swapped only at the end of a good one
RTU="$(cd .. && pwd)/Ready to use"
keepReady() {   # keepReady <zip>: copy it into Ready to use/ if it reads cleanly (temp file, then mv: never a half zip)
	[ -n "$XPS_HOLD_READY" ] && { say "   held (XPS_HOLD_READY): $(basename "$1") not copied into Ready to use"; return 0; }   # 1530l-e: build now, swap on go
	[ -f "$1" ] || return 0
	unzip -tq "$1" >/dev/null 2>&1 || { say "   NOT kept in Ready to use: $(basename "$1") does not read cleanly"; return 0; }
	mkdir -p "$RTU" && { cp -c "$1" "$RTU/.EFI-XPS9550-READY.zip.part" 2>/dev/null || cp "$1" "$RTU/.EFI-XPS9550-READY.zip.part"; } && mv -f "$RTU/.EFI-XPS9550-READY.zip.part" "$RTU/EFI-XPS9550-READY.zip" \
		&& say "   Ready to use/EFI-XPS9550-READY.zip = $(md5 -q "$RTU/EFI-XPS9550-READY.zip" 2>/dev/null | cut -c1-8)"
	cp "${RTU%/*}/XPSSMC/tools/ready/Expand Ready Zips.command" "$RTU/" 2>/dev/null && chmod 755 "$RTU/Expand Ready Zips.command"   # 1530l
	(cd "$RTU" && echo "$(md5 -q EFI-XPS9550-READY.zip)  EFI-XPS9550-READY.zip" > MD5.txt)
}
xcrun --find clang >/dev/null 2>&1 || die "Xcode (or its command line tools) is not installed: xcode-select --install"
SDK="$(xcrun --sdk macosx --show-sdk-path)"
say "SDK $SDK, $(xcrun clang --version | head -n 1)"

# ---- MacKernelSDK (acidanthera, 3f75008): shipped as build/MacKernelSDK-3f75008.tgz, no network needed
if [ ! -d MacKernelSDK/Headers ]; then
	run tar -xzf build/MacKernelSDK-3f75008.tgz || die "MacKernelSDK archive missing"
fi
KSDK=MacKernelSDK                 # relative: the folder path has spaces and KF is word-split

# ---- RealtekCardReader 0.9.40: clang directly (only the Command Line Tools are needed; xcodebuild needs full Xcode)
say "== RealtekCardReader"
RV=0.9.46
CLRES="$(xcrun clang -print-resource-dir)/include"
KF="-arch x86_64 -mmacosx-version-min=10.15 -std=gnu++17 -fapple-kext -mkernel -nostdinc -nostdlib -fno-rtti
	-fno-exceptions -fno-builtin -fno-common -fno-stack-protector -mno-red-zone -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE
	-DAPPLE -DNeXT -I$KSDK/Headers -O2 -w"
RS=rtsx/RealtekCardReader
printf '#ifndef ProjectVersion_h\n#define ProjectVersion_h\n#define VERSION "%s"\n#define HASH "xpssmc"\n#define TIME "%s"\n#endif\n' \
	"$RV" "$RV" > "$RS/ProjectVersion.hpp"   # xps-bar1: no build time in the driver, so an unchanged one keeps its sum
rtsx_build() {   # $1 release|debug, $2 extra flags, $3 output folder
	local V="$1" EXTRA="$2" DEST="$3" o f
	mkdir -p "build/rtsx-$V"; ROBJ=""
	for f in "$RS"/*.cpp; do
		o="build/rtsx-$V/$(basename "$f" .cpp).o"
		run xcrun clang++ $KF $EXTRA -I"$RS" -isystem "$CLRES" -c "$f" -o "$o" || die "compile $(basename "$f") ($V)"
		ROBJ="$ROBJ $o"
	done
	sed -e 's/XPSSMC_KMOD_NAME/science.firewolf.rtsx/' -e "s/XPSSMC_KMOD_VERSION/$RV/" kext/kmod_info.c.in > "build/rtsx-$V/kmod_info.c"
	run xcrun clang -arch x86_64 -mmacosx-version-min=10.15 -mkernel -nostdinc -DKERNEL -DKERNEL_PRIVATE -I"$KSDK/Headers" \
		-isystem "$CLRES" -c "build/rtsx-$V/kmod_info.c" -o "build/rtsx-$V/kmod_info.o" || die "compile rtsx kmod_info"
	RK="$DEST/RealtekCardReader.kext/Contents"
	rm -rf "$DEST/RealtekCardReader.kext"; mkdir -p "$RK/MacOS"
	run xcrun clang++ -arch x86_64 -mmacosx-version-min=10.15 -fapple-kext -nostdlib -Xlinker -kext $ROBJ "build/rtsx-$V/kmod_info.o" \
		-L"$KSDK/Library/x86_64" -lkmod -o "$RK/MacOS/RealtekCardReader" || die "link RealtekCardReader ($V)"
	sed -e "s/\$(CURRENT_PROJECT_VERSION)/$RV/g; s/\$(MARKETING_VERSION)/$RV/g; s/\$(EXECUTABLE_NAME)/RealtekCardReader/g" \
		-e 's/\$(PRODUCT_BUNDLE_IDENTIFIER)/science.firewolf.rtsx/g; s/\$(PRODUCT_NAME)/RealtekCardReader/g' \
		-e 's/\$(DEVELOPMENT_LANGUAGE)/en/g; s/\$(PRODUCT_BUNDLE_PACKAGE_TYPE)/KEXT/g' "$RS/Info.plist" > "$RK/Info.plist"
	grep -q '\$(' "$RK/Info.plist" && die "Info.plist still has build variables"
	plutil -lint "$RK/Info.plist" >> "$LOG" 2>&1 || die "RealtekCardReader Info.plist"
	say "   $RV $V, $(shasum -a 256 "$RK/MacOS/RealtekCardReader" | cut -c1-16)"
}
# flav2 (25 Dec 2026): release has no log line built in. Debug logs with -liludbgall, FireWolf's DInfo lines (every step of card
# detection, power and init) with -rtsxdbg too
rtsx_build release "-DXPS_RELEASE" "$OUT"
rtsx_build debug "-DDEBUG" "$OUT/debug"

# ---- XPSSMC.kext
say "== XPSSMC.kext"
# flav2 (25 Dec 2026, owner): two builds of the same source. Release has no log line
# built in (-DXPS_RELEASE); debug has all of them, behind the boot-arg -liludbgall. The build for older macOS below keeps the flag.
run xcrun clang -arch x86_64 -mmacosx-version-min=10.15 -mkernel -nostdinc -DKERNEL -DKERNEL_PRIVATE -I"$KSDK/Headers" \
	-isystem "$CLRES" -c kext/XPSSMC_info.c -o build/XPSSMC_info.o || die "compile XPSSMC_info.c"
for v in "release:-DXPS_RELEASE:$OUT" "debug:-DDEBUG:$OUT/debug"; do
	d="${v#*:}"; D="${d%%:*}"; d="${d#*:}"; v="${v%%:*}"
	run xcrun clang++ ${KF% -w} $D -Wall -Wno-inconsistent-missing-override -isystem "$CLRES" -c kext/XPSSMC.cpp -o "build/XPSSMC-$v.o" || die "compile XPSSMC.cpp ($v)"
	K="$d/XPSSMC.kext/Contents"
	rm -rf "$d/XPSSMC.kext"; mkdir -p "$K/MacOS"
	run xcrun clang++ -arch x86_64 -mmacosx-version-min=10.15 -fapple-kext -nostdlib -Xlinker -kext -Xlinker -no_data_const \
		"build/XPSSMC-$v.o" build/XPSSMC_info.o -L"$KSDK/Library/x86_64" -lkmod -o "$K/MacOS/XPSSMC" \
		|| run xcrun clang++ -arch x86_64 -mmacosx-version-min=10.15 -fapple-kext -nostdlib -Xlinker -kext \
		"build/XPSSMC-$v.o" build/XPSSMC_info.o -L"$KSDK/Library/x86_64" -lkmod -o "$K/MacOS/XPSSMC" || die "link XPSSMC ($v)"
	cp kext/Info.plist "$K/"
	say "   $v $(shasum -a 256 "$K/MacOS/XPSSMC" | cut -c1-16)"
done
for k in XPSSMC RealtekCardReader; do      # the release builds must not be able to log, the debug ones must
	nm -u "$OUT/$k.kext/Contents/MacOS/$k" | grep '_IOLog$' >/dev/null && die "flav2: the release build of $k still has log lines"
	nm -u "$OUT/debug/$k.kext/Contents/MacOS/$k" | grep '_IOLog$' >/dev/null || die "flav2: the debug build of $k has no log lines"
done
# flavour2 (16 Dec): AcerBuildFlavour marks our own kexts for the flavour gate.
for k in XPSSMC RealtekCardReader; do
	for f in "$OUT/$k.kext:RELEASE" "$OUT/debug/$k.kext:DEBUG"; do
		/usr/libexec/PlistBuddy -c "Delete :AcerBuildFlavour" "${f%:*}/Contents/Info.plist" >/dev/null 2>&1
		/usr/libexec/PlistBuddy -c "Add :AcerBuildFlavour string ${f##*:}" "${f%:*}/Contents/Info.plist" || die "AcerBuildFlavour $f"
		plutil -lint "${f%:*}/Contents/Info.plist" >> "$LOG" 2>&1 || die "Info.plist after AcerBuildFlavour: $f"
	done
done
# osv1 (22 Dec): XPSSMC and the card reader once more for macOS 10.13 and 10.14 (the 10.15 builds use DriverKit's Dispatch
# slots, which those kernels don't have). Only Install XPS EFI's older macOS choice puts them on an EFI.
say "== XPSSMC and RealtekCardReader for macOS 10.13-10.14"
KO="$OUT/older"; rm -rf "$KO" build/older; mkdir -p "$KO" build/older
KF13="${KF/-mmacosx-version-min=10.15/-mmacosx-version-min=10.13}"; [ "$KF13" != "$KF" ] || die "osv1: KF has no 10.15 minimum"
kx13() {   # <kext> <objects>: link and copy the Info.plist
	local K13="$KO/$1_1013.kext/Contents" n="$1"; shift
	mkdir -p "$K13/MacOS"
	run xcrun clang++ -arch x86_64 -mmacosx-version-min=10.13 -fapple-kext -nostdlib -Xlinker -kext "$@" -L"$KSDK/Library/x86_64" -lkmod \
		-o "$K13/MacOS/$n" || die "osv1: link $n (10.13)"
	cp "$OUT/$n.kext/Contents/Info.plist" "$K13/Info.plist" || die "osv1: $n Info.plist"
	nm -u "$K13/MacOS/$n" | grep Dispatch >/dev/null && die "osv1: $n (10.13) still needs a 10.15 kernel"
	say "   $n $(shasum -a 256 "$K13/MacOS/$n" | cut -c1-16)"
}
run xcrun clang++ ${KF13% -w} -Wall -Wno-inconsistent-missing-override -isystem "$CLRES" -c kext/XPSSMC.cpp -o build/older/XPSSMC.o || die "osv1: compile XPSSMC.cpp (10.13)"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -mkernel -nostdinc -DKERNEL -DKERNEL_PRIVATE -I"$KSDK/Headers" \
	-isystem "$CLRES" -c kext/XPSSMC_info.c -o build/older/XPSSMC_info.o || die "osv1: compile XPSSMC_info.c (10.13)"
kx13 XPSSMC build/older/XPSSMC.o build/older/XPSSMC_info.o
for l in iokit libkern mach unsupported; do
	/usr/libexec/PlistBuddy -c "Set :OSBundleLibraries:com.apple.kpi.$l 17.0" "$KO/XPSSMC_1013.kext/Contents/Info.plist" || die "osv1: XPSSMC kpi $l"
done
mkdir -p build/older/rtsx; ROBJ13=""
for f in "$RS"/*.cpp; do
	o="build/older/rtsx/$(basename "$f" .cpp).o"
	run xcrun clang++ $KF13 -I"$RS" -isystem "$CLRES" -c "$f" -o "$o" || die "osv1: compile $(basename "$f") (10.13)"
	ROBJ13="$ROBJ13 $o"
done
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -mkernel -nostdinc -DKERNEL -DKERNEL_PRIVATE -I"$KSDK/Headers" \
	-isystem "$CLRES" -c build/rtsx-release/kmod_info.c -o build/older/rtsx/kmod_info.o || die "osv1: compile rtsx kmod_info (10.13)"
kx13 RealtekCardReader $ROBJ13 build/older/rtsx/kmod_info.o


# ---- XPSSMC.app and XPSSMC.prefPane (the sources declare their own prototypes: no Apple headers)
CF="-arch x86_64 -mmacosx-version-min=10.13 -isysroot $SDK -O2 -fno-stack-protector -fno-common -ffreestanding -Wall
	-Wno-unused-parameter -Wno-unused-function -Wno-unused-but-set-variable -Wno-incompatible-library-redeclaration"
say "== XPSSMC.app"
OBJ=""
for f in mon_model mon_io mon_draw mon_audio mon_stats mon_disp ddc_core mon_app; do   # ddc1x: ddc_core
	run xcrun clang $CF -c app/$f.c -o build/app_$f.o || die "compile app/$f.c"
	OBJ="$OBJ build/app_$f.o"
done
A="$OUT/XPSSMC.app/Contents"
rm -rf "$OUT/XPSSMC.app"; mkdir -p "$A/MacOS" "$A/Resources"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" $OBJ -o "$A/MacOS/XPSSMCMonitor" -lobjc \
	-framework CoreFoundation -framework IOKit -framework AppKit -framework Carbon -framework CoreServices \
	-framework CoreAudio -framework ApplicationServices || die "link XPSSMC.app"
cp app/Info.plist "$A/"; printf 'APPL????' > "$A/PkgInfo"; cp app/AppIcon.icns "$A/Resources/XPSSMC.icns"
sign_setup
xsign "$OUT/XPSSMC.app" || say "   (signing failed; the app still runs on Intel)"
say "   $(shasum -a 256 "$A/MacOS/XPSSMCMonitor" | cut -c1-16)"

# xps-cj1: the headphone jack helper (root LaunchDaemon; headset type, jack microphone, headset buttons)
say "== xps-combojack"
rm -rf "$OUT/combojack"; mkdir -p "$OUT/combojack"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" -O2 -Wall -Wno-unused-parameter \
	tools/combojack/xps-combojack.c -o "$OUT/combojack/xps-combojack" \
	-framework CoreFoundation -framework IOKit -framework CoreAudio || die "build tools/combojack/xps-combojack.c"
cp tools/combojack/org.xpssmc.combojack.plist "$OUT/combojack/" || die "tools/combojack/org.xpssmc.combojack.plist"
plutil -lint "$OUT/combojack/org.xpssmc.combojack.plist" >/dev/null || die "org.xpssmc.combojack.plist: plutil"
chmod 755 "$OUT/combojack/xps-combojack"; chmod 644 "$OUT/combojack/org.xpssmc.combojack.plist"
"$OUT/combojack/xps-combojack" --version >/dev/null || die "xps-combojack does not run"
sign_setup
xsign "$OUT/combojack/xps-combojack" || say "   (signing failed; the helper still runs on Intel)"
say "   $(shasum -a 256 "$OUT/combojack/xps-combojack" | cut -c1-16)"
say "== xps-undervolt"   # uv1
rm -rf "$OUT/undervolt"; mkdir -p "$OUT/undervolt"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" -O2 -Wall -Wno-unused-parameter \
	tools/undervolt/xps-undervolt.c -o "$OUT/undervolt/xps-undervolt" -framework CoreFoundation -framework IOKit \
	|| die "build tools/undervolt/xps-undervolt.c"
cp tools/undervolt/org.xpssmc.undervolt.plist "$OUT/undervolt/" || die "tools/undervolt/org.xpssmc.undervolt.plist"
plutil -lint "$OUT/undervolt/org.xpssmc.undervolt.plist" >/dev/null || die "org.xpssmc.undervolt.plist: plutil"
chmod 755 "$OUT/undervolt/xps-undervolt"; chmod 644 "$OUT/undervolt/org.xpssmc.undervolt.plist"
[ "$("$OUT/undervolt/xps-undervolt" --version 2>&1)" = "xps-undervolt 1.0" ] || die "xps-undervolt --version is not 1.0"
xsign "$OUT/undervolt/xps-undervolt" || say "   (signing failed; the helper still runs on Intel)"
say "   $(shasum -a 256 "$OUT/undervolt/xps-undervolt" | cut -c1-16)"

say "== XPSSMC.prefPane"
OBJ=""
run xcrun clang $CF -Iapp -c pane/XPSSMCPane.c -o build/pane.o || die "compile pane"
for f in mon_model mon_io mon_draw mon_stats mon_audio mon_disp ddc_core; do
	run xcrun clang $CF -Iapp -c app/$f.c -o build/pane_$f.o || die "compile app/$f.c (pane)"
	OBJ="$OBJ build/pane_$f.o"
done
P="$OUT/XPSSMC.prefPane/Contents"
rm -rf "$OUT/XPSSMC.prefPane"; mkdir -p "$P/MacOS" "$P/Resources"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" -bundle build/pane.o $OBJ -o "$P/MacOS/XPSSMC" -lobjc \
	-framework CoreFoundation -framework IOKit -framework CoreAudio -framework AppKit -framework ApplicationServices \
	|| die "link XPSSMC.prefPane"
cp pane/Info.plist "$P/"; cp pane/XPSSMC.icns pane/Laptop.icns "$P/Resources/"
# cam1 (owner 17 Dec: camera preview must get camera permission on Tahoe and below): Camera Preview.app asks macOS for
# the camera itself (the pane's host has no NSCameraUsageDescription); signed here, before the pane is signed
H="$P/Helpers/Camera Preview.app/Contents"; mkdir -p "$H/MacOS" "$H/Resources"
run xcrun clang $CF -c pane/camhelper/camhelper.c -o build/camhelper.o || die "compile pane/camhelper/camhelper.c"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" build/camhelper.o -o "$H/MacOS/CameraPreview" -lobjc \
	-framework CoreFoundation -framework AppKit || die "link Camera Preview.app"
cp pane/camhelper/Info.plist "$H/"; printf 'APPL????' > "$H/PkgInfo"; cp pane/XPSSMC.icns "$H/Resources/"
plutil -lint "$H/Info.plist" >/dev/null || die "Camera Preview Info.plist: plutil"
chmod -R u+rwX,go+rX,go-w "$P/Helpers"; chmod 755 "$H/MacOS/CameraPreview"
# ssd1: reads the SSD's health log (read only), for Collect Logs and the pane's Storage page
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" -O2 -Wall -Wno-incompatible-library-redeclaration tools/ssdhealth/xps-ssd.c \
	-o "$P/Helpers/xps-ssd" -framework CoreFoundation -framework IOKit || die "build tools/ssdhealth/xps-ssd.c"
"$P/Helpers/xps-ssd" --version >/dev/null || die "xps-ssd does not run"
sign_setup
xsign "$P/Helpers/xps-ssd" || die "sign xps-ssd (the pane cannot be signed over unsigned nested code)"
# cam2: hardened runtime + camera entitlement; the helper's own signature must stay, so the pane is never signed with --deep
xsign "$P/Helpers/Camera Preview.app" "-o runtime --entitlements pane/camhelper/cam.entitlements" \
	|| die "sign Camera Preview.app (the pane cannot be signed over unsigned nested code)"
codesign -d --entitlements - "$P/Helpers/Camera Preview.app" 2>/dev/null | grep -a com.apple.security.device.camera > /dev/null \
	|| die "Camera Preview.app: the camera entitlement is missing"
codesign -dv "$P/Helpers/Camera Preview.app" 2>&1 | grep "flags=.*runtime" > /dev/null || die "Camera Preview.app: no hardened runtime"
cp pane/Model-*.png "$P/Resources/" 2>/dev/null   # 2.8.3: per-model header pictures (Model-<host bridge subsystem>.png)
cp tools/collect-xps-logs.command tools/install-xps-efi.command "$P/Resources/"
chmod 755 "$P/Resources/"*.command
chmod 644 "$P/Info.plist" "$P/Resources/"*.icns "$P/Resources/"*.png 2>/dev/null   # 1210j: a 0600 Info.plist kept the pane from loading
say "   $(shasum -a 256 "$P/MacOS/XPSSMC" | cut -c1-16)"

# extras7f: Collect Logs.app (the Acer app 1.0.6 with an XPS Info.plist: CLKinds = collect-xps-logs, its own prefs and
# support folder) and Legacy Software Update.app ship prebuilt in prebuilt/ (cloud-built, like the .efi tools)
say "== Collect Logs.app, Legacy Software Update.app (prebuilt)"
for b in "Collect Logs.app" "Legacy Software Update.app"; do
	rm -rf "$OUT/$b"; ditto "prebuilt/$b" "$OUT/$b" || die "prebuilt/$b"
done
cp tools/collect-xps-logs.command "$OUT/Collect Logs.app/Contents/Resources/" || die "collect-xps-logs.command into Collect Logs.app"
chmod 755 "$OUT/Collect Logs.app/Contents/MacOS/CollectLogs" "$OUT/Legacy Software Update.app/Contents/MacOS/LegacySoftwareUpdate" \
	"$OUT/Collect Logs.app/Contents/Resources/collect-xps-logs.command"
# apppins1 (xps-1230d, blocking): each of these two apps refuses a script whose checksum it does not hold, so an app and a script
# that do not belong together must stop the build here, not in front of the owner
m=$(md5 -q tools/collect-xps-logs.command) && LC_ALL=C grep -a -F -q "$m" "$OUT/Collect Logs.app/Contents/MacOS/CollectLogs" \
	|| die "apppins1: Collect Logs.app does not hold the checksum of tools/collect-xps-logs.command"
for f in install-extra-apps.command extra-apps-catalog.txt update-old-macos.command; do
	m=$(md5 -q "prebuilt/extras/$f") && LC_ALL=C grep -a -F -q "$m" "$OUT/Legacy Software Update.app/Contents/MacOS/LegacySoftwareUpdate" \
		|| die "apppins1: Legacy Software Update.app does not hold the checksum of prebuilt/extras/$f"
done
/usr/libexec/PlistBuddy -c "Print :CLKinds:0:Script" "$OUT/Collect Logs.app/Contents/Info.plist" | grep -x collect-xps-logs >/dev/null \
	|| die "Collect Logs.app is not the XPS copy (CLKinds)"
# perm3: Collect Logs writes PermState_desktop to the domain the Permissions window reads (CLPermDomain, Acer 7g)
/usr/libexec/PlistBuddy -c "Delete :CLPermDomain" "$OUT/Collect Logs.app/Contents/Info.plist" >/dev/null 2>&1
/usr/libexec/PlistBuddy -c "Add :CLPermDomain string org.xpssmc.monitor" "$OUT/Collect Logs.app/Contents/Info.plist" \
	|| die "CLPermDomain"
# perm1 (macOS 15/26): Collect Logs saves its bundle on the Desktop (Files and Folders asks with this text); both
# prebuilt apps are signed after their last change, with the local identity so privacy grants survive rebuilds
CLP="$OUT/Collect Logs.app/Contents/Info.plist"
/usr/libexec/PlistBuddy -c "Delete :NSDesktopFolderUsageDescription" "$CLP" 2>/dev/null
/usr/libexec/PlistBuddy -c "Add :NSDesktopFolderUsageDescription string Collect Logs saves the logs it gathers in a folder on your Desktop." "$CLP" \
	|| die "Collect Logs.app Info.plist (Desktop usage text)"
# bq: the logs go to Downloads unless another place is picked
/usr/libexec/PlistBuddy -c "Delete :NSDownloadsFolderUsageDescription" "$CLP" 2>/dev/null
/usr/libexec/PlistBuddy -c "Add :NSDownloadsFolderUsageDescription string Collect Logs saves the logs it gathers in your Downloads folder." "$CLP" \
	|| die "Collect Logs.app Info.plist (Downloads usage text)"
for b in "Collect Logs.app" "Legacy Software Update.app"; do
	chmod -R u+rwX,go+rX,go-w "$OUT/$b"
	xsign "$OUT/$b" --deep || die "signing $b"
done
# usb1: USB Installer Maker (prebuilt/usbmaker: the Acer app and maker script with the XPS texts, tools/usbmaker/README.md)
UMO="$OUT/USB Installer Maker"
rm -rf "$UMO"; ditto prebuilt/usbmaker "$UMO" && cp tools/sd-icons/sd-flavour.sh "$UMO/" || die "usb1: prebuilt/usbmaker"
[ "$(sed -n 's/^OCV=\([^ ]*\).*/\1/p' "$UMO/install-efi.command")" = "$(sed -n 's/^OCV=\([^ ]*\).*/\1/p' tools/install-xps-efi.command)" ] \
	|| die "usb1: USB Installer Maker and install-xps-efi.command name different OpenCore builds"
for b in "$UMO/USB Installer Maker.app" "$UMO/Debug/USB Installer Maker.app"; do
	chmod -R u+rwX,go+rX,go-w "$b"; chmod 755 "$b/Contents/MacOS/USBInstallerMaker"
	xsign "$b" --deep && codesign --verify --deep --strict "$b" >> "$LOG" 2>&1 || die "usb1: signing $b"
done
chmod -R u+rwX,go+rX,go-w "$UMO"; chmod 755 "$UMO"/*.command "$UMO/sd-flavour.sh"
# 1210j: the pane carries its own Collect Logs.app (its Collect Logs button falls back to it when the installed copy is
# missing or is the Acer package's), then the pane is signed once its Resources are final
ditto "$OUT/Collect Logs.app" "$P/Resources/Collect Logs.app" || die "Collect Logs.app into the pane"
python3 -I tools/collect-gate/check_collectlogs_bundle.py "$P/Resources" > build/clgate.txt 2>&1 \
	|| { cat build/clgate.txt; die "cl16: Collect Logs.app has no collector of its own (check_collectlogs_bundle)"; }   # cl16
chmod -R u+rwX,go+rX,go-w "$OUT/XPSSMC.prefPane" "$OUT/XPSSMC.app" "$OUT/Collect Logs.app" "$OUT/Legacy Software Update.app"
xsign "$OUT/XPSSMC.prefPane" || say "   (signing failed)"
P_BAD=$(find "$OUT/XPSSMC.prefPane" "$OUT/XPSSMC.app" "$OUT/Collect Logs.app" ! -perm -o+r | head -n 1)
[ -z "$P_BAD" ] || die "not readable by everyone: $P_BAD"
for b in "$OUT/XPSSMC.app" "$OUT/XPSSMC.prefPane" "$OUT/Collect Logs.app" "$OUT/Legacy Software Update.app" "$OUT/combojack/xps-combojack" "$OUT/undervolt/xps-undervolt"; do
	[ -e "$b" ] || continue
	codesign --verify --deep --strict "$b" >> "$LOG" 2>&1 || die "signature does not verify (perm1): $b"
done
say "   signatures verify: app, pane, Collect Logs, Legacy Software Update, headphone jack and undervolt helpers"

# ---- Install XPS EFI.app: one window (progress bar, extras) in front of tools/install-xps-efi.command, with
#      everything it installs inside (2.7: a Cocoa app in C, tools/installer/xps_installer.c; the AppleScript applet
#      tools/install-xps-efi.applescript is no longer built)
say "== Install XPS EFI.app"
IA="$OUT/Install XPS EFI.app"
rm -rf "$IA"; mkdir -p "$IA/Contents/MacOS" "$IA/Contents/Resources"
run xcrun clang $CF -c tools/installer/xps_installer.c -o build/xps_installer.o || die "compile xps_installer.c"
run xcrun clang -arch x86_64 -mmacosx-version-min=10.13 -isysroot "$SDK" build/xps_installer.o \
	-o "$IA/Contents/MacOS/InstallXPSEFI" -lobjc -framework CoreFoundation -framework Foundation -framework AppKit -framework IOKit \
	|| die "link Install XPS EFI.app"
cp tools/installer/Info.plist "$IA/Contents/"; printf 'APPL????' > "$IA/Contents/PkgInfo"
cp tools/installer/AppIcon.icns "$IA/Contents/Resources/AppIcon.icns"
P2="$IA/Contents/Resources/payload"
mkdir -p "$P2/kexts/release" "$P2/kexts/debug" "$P2/opencore" "$P2/extras"
cp tools/install-xps-efi.command "$P2/" && chmod 755 "$P2/install-xps-efi.command"
# cards1 (16 Dec): the app runs install-xps-efi from this payload, so the Wi-Fi picker and its driver kexts go here too
cp tools/wifi6/xps-devopt.sh tools/wifi6/CARDS.tsv tools/wifi6/EXTRAS.tsv "$P2/" && chmod 755 "$P2/xps-devopt.sh" \
	&& chmod 644 "$P2/CARDS.tsv" "$P2/EXTRAS.tsv" || die "cards1: Wi-Fi picker into Install XPS EFI"
bash -n "$P2/xps-devopt.sh" || die "cards1: xps-devopt.sh: bash -n"
if [ -d thirdparty/wifi6 ]; then mkdir -p "$P2/kexts/wifi6"
	for k in thirdparty/wifi6/*.kext; do cp -R "$k" "$P2/kexts/wifi6/" || die "cards1: $k"; done
	for k in AirportItlwm_Tahoe:AirportItlwm IntelBluetoothFirmware:IntelBluetoothFirmware; do    # lean2: kext:its program. Off by default, so make-xps-efi keeps them out of EFI/OC/Kexts
		cp -R "../base-efi/OC/Kexts/${k%:*}.kext" "$P2/kexts/wifi6/" && [ -f "$P2/kexts/wifi6/${k%:*}.kext/Contents/MacOS/${k#*:}" ] || die "lean2: ${k%:*}.kext into Install XPS EFI"
	done; fi
mkdir -p "$P2/kexts/older" && cp thirdparty/older/airport-older.txz thirdparty/older/SHA256.txt \
	thirdparty/older/SOURCES.txt thirdparty/older/LICENSE-*.txt "$P2/kexts/older/" \
	&& cp -R thirdparty/older/IntelBluetoothInjector.kext "$OUT"/older/*.kext "$P2/kexts/older/" || die "osv1: older macOS drivers into Install XPS EFI"
[ "$(shasum -a 256 "$P2/kexts/older/airport-older.txz" | cut -d' ' -f1)" = 150b3d7ba0ebef2d79c57193ad1d58ad648f8dc5264446ff1bb1f27eab14c95f ] || die "osv1: airport-older.txz is not the pinned one"
(cd thirdparty/music && shasum -a 256 -c PINS.sha256 >/dev/null) || die "music1: thirdparty/music does not match PINS.sha256"
mkdir -p "$P2/kexts/music" && cp -R thirdparty/music/XPSMusicFix.kext thirdparty/music/debug thirdparty/music/source thirdparty/music/LICENSE-XPSMusicFix.txt "$P2/kexts/music/" || die "music1: into Install XPS EFI"
(cd thirdparty/nvmefix-xps && shasum -a 256 -c PINS.sha256 >/dev/null) || die "ssd2: thirdparty/nvmefix-xps does not match PINS.sha256"
mkdir -p "$P2/kexts/nvme" && cp -R thirdparty/nvmefix-xps/. "$P2/kexts/nvme/" || die "ssd2: SSD driver into Install XPS EFI"
if [ -d thirdparty/casync ]; then                 # casync3: private, left out when the folder is not there
	(cd thirdparty/casync && shasum -a 256 -c PINS.sha256 >/dev/null) || die "casync3: thirdparty/casync does not match PINS.sha256"
	mkdir -p "$P2/kexts/casync" && cp -R thirdparty/casync/CASyncXPS.kext thirdparty/casync/CASyncFix.kext thirdparty/casync/SharedCacheWire.kext \
		thirdparty/casync/debug \
		thirdparty/casync/PRIVATE-DO-NOT-PUBLISH.txt \
		"$P2/kexts/casync/" || die "casync3: into Install XPS EFI"
fi
# addons1 (30 Dec 2026): test add-ons by other authors, off until picked in Install XPS EFI (thirdparty/addons/SOURCES.txt). The
# private half (no licence) is left out when its folder is not there; the app then says so beside the box
for d in thirdparty/addons thirdparty/addons-private; do
	[ -d "$d" ] || { [ "$d" != thirdparty/addons ] || die "addons1: thirdparty/addons is missing"; continue; }
	(cd "$d" && shasum -a 256 -c PINS.sha256 >/dev/null) || die "addons1: $d does not match PINS.sha256"
	[ "$(cd "$d" && find . -type f ! -name PINS.sha256 ! -name '._*' ! -name .DS_Store | wc -l | tr -d ' ')" = "$(grep -c . "$d/PINS.sha256")" ] || die "addons1: $d has a file that is not pinned"
	mkdir -p "$P2/kexts/addons" "$P2/extras/addons"
	for f in "$d"/*; do case "$f" in
		*.kext) cp -R "$f" "$P2/kexts/addons/" || die "addons1: $f" ;;
		*.zip) cp "$f" "$P2/extras/addons/" || die "addons1: $f" ;;
		*/PINS.sha256) ;;
		*) cp "$f" "$P2/kexts/addons/" || die "addons1: $f" ;; esac; done
done
# rc6fix1 (30 Dec 2026): XPSRC6Fix 1.0.0, ours (build/xps-rc6fix1), a test add-on that comes on once by itself. Built in the cloud
# like XPSMusicFix, so nothing is compiled here; every file of thirdparty/rc6fix is pinned
(cd thirdparty/rc6fix && shasum -a 256 -c PINS.sha256 >/dev/null) || die "rc6fix1: thirdparty/rc6fix does not match PINS.sha256"
[ "$(cd thirdparty/rc6fix && find . -type f ! -name PINS.sha256 ! -name '._*' ! -name .DS_Store | wc -l | tr -d ' ')" = "$(grep -c . thirdparty/rc6fix/PINS.sha256)" ] || die "rc6fix1: thirdparty/rc6fix has a file that is not pinned"
mkdir -p "$P2/kexts/addons" && cp -R thirdparty/rc6fix/XPSRC6Fix.kext "$P2/kexts/addons/" \
	&& cp thirdparty/rc6fix/LICENSE-XPSRC6Fix.txt "$P2/kexts/addons/" || die "rc6fix1: into Install XPS EFI"
# tbwake1 (31 Dec 2026): XPSTBWake 1.0.0, ours (the hibernate thread's build/xps-tbwake1), a test add-on that ships switched off. Built
# in the cloud like XPSRC6Fix, so nothing is compiled here; every file of thirdparty/tbwake is pinned
(cd thirdparty/tbwake && shasum -a 256 -c PINS.sha256 >/dev/null) || die "tbwake1: thirdparty/tbwake does not match PINS.sha256"
[ "$(cd thirdparty/tbwake && find . -type f ! -name PINS.sha256 ! -name '._*' ! -name .DS_Store | wc -l | tr -d ' ')" = "$(grep -c . thirdparty/tbwake/PINS.sha256)" ] || die "tbwake1: thirdparty/tbwake has a file that is not pinned"
cp -R thirdparty/tbwake/XPSTBWake.kext "$P2/kexts/addons/" \
	&& cp thirdparty/tbwake/LICENSE-XPSTBWake.txt "$P2/kexts/addons/" || die "tbwake1: into Install XPS EFI"
# btw1 (30 Dec 2026): IntelBTWakeFix 0.4.0 (brkbrlz16, MIT) as a test add-on. Its author publishes no built file, so it is built
# here from thirdparty/addons-src/IntelBTWakeFix with its own Makefile's switches. The source is pinned, and a difference stops
# the build. A compile or link that fails does not: the add-on is then left out and Install XPS EFI says "Not in this copy".
BWS=thirdparty/addons-src; BWO=build/btw/IntelBTWakeFix.kext
rm -rf build/btw
if [ -d "$BWS" ]; then
	say "== IntelBTWakeFix (test add-on, from source)"
	(cd "$BWS" && shasum -a 256 -c PINS.sha256 >/dev/null) || die "btw1: $BWS does not match PINS.sha256"
	[ "$(cd "$BWS" && find . -type f ! -name PINS.sha256 ! -name '._*' ! -name .DS_Store | wc -l | tr -d ' ')" = "$(grep -c . "$BWS/PINS.sha256")" ] || die "btw1: $BWS has a file that is not pinned"
	BWF="-target x86_64-apple-macos10.15 -mkernel -nostdinc -fno-builtin -fno-common -fno-stack-protector -O2 -w -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT -I$KSDK/Headers"
	mkdir -p "$BWO/Contents/MacOS"
	if xcrun clang++ $BWF -std=c++17 -fapple-kext -fno-rtti -fno-exceptions -fno-use-cxa-atexit -mllvm -disable-atexit-based-global-dtor-lowering \
			-c "$BWS/IntelBTWakeFix/IntelBTWakeFix.cpp" -o build/btw/IntelBTWakeFix.o >> "$LOG" 2>&1 \
		&& xcrun clang $BWF -std=c11 -c "$BWS/IntelBTWakeFix/kmod_info.c" -o build/btw/kmod_info.o >> "$LOG" 2>&1 \
		&& xcrun clang++ -target x86_64-apple-macos10.15 -nostdlib -Xlinker -kext build/btw/IntelBTWakeFix.o "$KSDK/Library/universal/libkmodc++.a" \
			build/btw/kmod_info.o "$KSDK/Library/x86_64/libkmod.a" -o "$BWO/Contents/MacOS/IntelBTWakeFix" >> "$LOG" 2>&1 \
		&& cp "$BWS/IntelBTWakeFix/Info.plist" "$BWO/Contents/Info.plist" && plutil -lint "$BWO/Contents/Info.plist" >> "$LOG" 2>&1 \
		&& ! nm -u "$BWO/Contents/MacOS/IntelBTWakeFix" 2>> "$LOG" | grep -E '___cxa_atexit|___dso_handle' >> "$LOG"; then
		mkdir -p "$P2/kexts/addons" && cp -R "$BWO" "$P2/kexts/addons/" \
			&& cp "$BWS/LICENSE-IntelBTWakeFix.txt" "$BWS/SOURCE-IntelBTWakeFix.txt" "$P2/kexts/addons/" || die "btw1: into Install XPS EFI"
		say "   0.4.0, $(shasum -a 256 "$BWO/Contents/MacOS/IntelBTWakeFix" | cut -c1-16)"
	else
		rm -rf build/btw
		say "   NOT BUILT (the reason is in $LOG). This add-on is left out; everything else is as usual"
	fi
fi
chmod -R u+rwX,go+rX,go-w "$P2/kexts/addons" "$P2/extras/addons"
cp -R "$OUT/RealtekCardReader.kext" "$OUT/XPSSMC.kext" "$P2/kexts/release/"
cp -R "../base-efi/OC/Kexts/RealtekCardReaderFriend.kext" "$P2/kexts/release/" || die "RealtekCardReaderFriend.kext"
cp -R "$OUT/debug/RealtekCardReader.kext" "$OUT/debug/XPSSMC.kext" "$P2/kexts/debug/"
cp -R opencore/1.0.9-ebea824 opencore/1.0.9-81e1206 "$P2/opencore/" && rm -f "$P2"/opencore/*/ocvalidate   # oc81
mkdir -p "$P2/ocvalidate/1.0.9" && lipo -thin x86_64 opencore/1.0.9-81e1206/ocvalidate -output "$P2/ocvalidate/1.0.9/ocvalidate" && chmod 755 "$P2/ocvalidate/1.0.9/ocvalidate" || die "aq: ocvalidate 1.0.9 x86_64 into the app"   # xps-1216aq
[ ! -d chime ] || cp -R chime "$P2/chime" || die "av: chime into the app payload"   # xps-1216av
[ -z "$(find "$OUT/XPSSMC.prefPane" ! -perm -o+r -print -quit)" ] || die "prefpane: a file in XPSSMC.prefPane is not world-readable ($(find "$OUT/XPSSMC.prefPane" ! -perm -o+r | head -1))"   # 1530k: 0600 = helper error on 26
cp -R "$OUT/XPSSMC.app" "$OUT/XPSSMC.prefPane" "$P2/extras/"
cp tools/install-xps-extras.command "$P2/extras/" && chmod 755 "$P2/extras/install-xps-extras.command"
cp tools/setup-parallels.command "$P2/extras/" && chmod 755 "$P2/extras/setup-parallels.command"   # 2.8.3
cp -R "$OUT/Collect Logs.app" "$OUT/Legacy Software Update.app" "$P2/extras/" || die "extras7f apps"
cp tools/xps-set.sh "$P2/extras/" && chmod 755 "$P2/extras/xps-set.sh" && bash -n "$P2/extras/xps-set.sh" || die "set1: xps-set.sh"
cp prebuilt/extras/update-old-macos.command prebuilt/extras/machine-kind.sh tools/collect-xps-logs.command "$P2/extras/" \
	&& chmod 755 "$P2/extras/update-old-macos.command" "$P2/extras/collect-xps-logs.command" || die "extras7f scripts"
bash -n "$P2/extras/update-old-macos.command" || die "update-old-macos.command: bash -n"
# xapps1: Extra Apps & Tools (build/extras-apps-2: script 1.1.1 f48f163b (extras-apps-3), catalog c1aafac5 beside it, VacuumTube Legacy)
for f in install-extra-apps.command:e19215d0 extra-apps-catalog.txt:f9c37aaa xzdec-i386:e418a3b2; do   # netx1: netfetch block
	n=${f%%:*}; m=${f##*:}
	[ "$(md5 -q "prebuilt/extras/$n" 2>/dev/null | cut -c1-8)" = "$m" ] || die "xapps1: prebuilt/extras/$n is not $m"
	cp "prebuilt/extras/$n" "$P2/extras/" && chmod 755 "$P2/extras/$n" || die "xapps1: $n"
done
bash -n "$P2/extras/install-extra-apps.command" || die "install-extra-apps.command: bash -n"
rm -rf "$P2/net"; cp -R net "$P2/net" && chmod -R u+rwX,go+rX,go-w "$P2/net" || die "netx1: net/"   # payload/extras/../net
python3 -I tools/net-gate/check_netfetch.py "$P2/net" --scripts "$P2" --exempt tools/net-gate/net-exempt.txt | tail -2 || die "1216v: check_netfetch"   # blocking
# extras-apps-9a (1530k): the slim combined VacuumTube.app 2.1.3 (extras-apps-10b; full app in 1530l) replaces VacuumTube Legacy.app; symlinks kept
rm -rf "$P2/extras/VacuumTube Legacy.app" "$P2/extras/VacuumTube.app"
tar -xzf "prebuilt/extras/VacuumTube.app.tgz" -C "$P2/extras" || die "xapps9: VacuumTube.app"
[ "$(cat "$P2/extras/VacuumTube.app/Contents/Resources/version.txt")" = 2.1.3.17 ] || die "xa25: VacuumTube.app is not 2.1.3.17"
chmod -R u+rwX,go+rX,go-w "$P2/extras/VacuumTube.app"
xsign "$P2/extras/VacuumTube.app" --deep && codesign --verify --deep --strict "$P2/extras/VacuumTube.app" \
	|| die "xapps9: VacuumTube.app signature"
# hib12: hibernation scripts (off by default, the test the pane starts); the hibernate-policy daemon no longer ships
rm -rf "$P2/power" "$P2/hibernate"; cp -R tools/hibernate "$P2/hibernate" && chmod 755 "$P2/hibernate" "$P2/hibernate"/*.sh || die "tools/hibernate"
for n in hibmode.sh xps-hibtest.sh; do bash -n "$P2/hibernate/$n" || die "tools/hibernate/$n: bash -n"; done
plutil -lint "$P2/hibernate/org.xpssmc.hibtest.plist" >/dev/null || die "tools/hibernate/org.xpssmc.hibtest.plist: plutil"
grep -q "Test Hibernation" pane/XPSSMCPane.c && grep -q "xps-hibtest.sh" pane/XPSSMCPane.c || die "hib12: this pane has no Test Hibernation button (needs ddc1h or newer)"
! grep -q "like a Mac" pane/XPSSMCPane.c || die "hib12: the pane still describes the old hibernation box"
cp -R "$OUT/combojack" "$P2/extras/" || die "xps-cj1: combojack into the installer"   # install-xps-extras.command installs it
cp -R "$OUT/undervolt" "$P2/extras/" || die "uv1: undervolt into the installer"         # the same
mkdir -p "$P2/acpi" && cp ssdt/*.aml "$P2/acpi/" || die "ssdt/*.aml (the keyboard map)"
# XPSBios.efi (uefi/xpsbios, built with clang + lld-link by its build.sh; the .efi ships prebuilt): EFI/OC/Tools
mkdir -p "$P2/tools" && cp uefi/xpsbios/XPSBios.efi "$P2/tools/" || die "uefi/xpsbios/XPSBios.efi"
# 2.8.8: LaptopDump 1.7.2 (uefi/laptopdump, the Acer project's hardware dump, X64; ships prebuilt): EFI/OC/Tools
cp uefi/laptopdump/LaptopDump.efi "$P2/tools/" || die "uefi/laptopdump/LaptopDump.efi"
# autodump1 (25 Dec): the same dump as a driver that runs once by itself; Install XPS EFI adds it only when its switch is on
mkdir -p "$P2/drivers" && cp uefi/laptopdump/LaptopDumpXPS.efi "$P2/drivers/" || die "uefi/laptopdump/LaptopDumpXPS.efi"
cp uefi/xpsunlock/XPSUnlock.efi "$P2/drivers/" || die "uefi/xpsunlock/XPSUnlock.efi"   # uv2: ships prebuilt, like XPSBios.efi
# VoodooPS2 2.3.7 RELEASE (acidanthera release zip): the EFI had the DEBUG build, which eats Left Alt + 0-9
cp -R thirdparty/VoodooPS2-2.3.8-RELEASE/VoodooPS2Controller.kext "$P2/kexts/release/" || die "thirdparty VoodooPS2Controller.kext"   # kxpay1: 2.3.8 (kx16)
# kxpay1 (17 Dec): install-xps-efi updates these from $X/kexts/<flavour> (kx16, bt1); without them here it never did
for v in release debug; do for k in thirdparty/dortania-1216/$v/*.kext; do cp -R "$k" "$P2/kexts/$v/" || die "kxpay1: $k"; done; done
cp -R thirdparty/BrcmPatchRAM-2.7.3-eea2846/BlueToolFixup.kext thirdparty/NVMeFix-1.1.4/NVMeFix.kext "$P2/kexts/release/" || die "kxpay1: BlueToolFixup/NVMeFix"
# flav2 (25 Dec): the debug builds of the same two versions, from the same release pages (Dortania); Troubleshooting installs them
(cd thirdparty/flav2-debug && shasum -a 256 -c PINS.sha256 >/dev/null) || die "flav2: thirdparty/flav2-debug does not match PINS.sha256"
cp -R thirdparty/flav2-debug/BlueToolFixup.kext thirdparty/flav2-debug/NVMeFix.kext "$P2/kexts/debug/" || die "flav2: debug BlueToolFixup/NVMeFix"
for k in Lilu VirtualSMC SMCBatteryManager SMCProcessor SMCDellSensors SMCLightSensor WhateverGreen AppleALC BrightnessKeys CPUFriend \
	CryptexFixup DebugEnhancer HibernationFixup RTCMemoryFixup RestrictEvents; do
	[ -f "$P2/kexts/release/$k.kext/Contents/MacOS/$k" ] && [ -f "$P2/kexts/debug/$k.kext/Contents/MacOS/$k" ] || die "kxpay1: $k missing from the installer payload"
done
# 2.8.1: the installer's CPU choice - the EFI's own CPUFriendDataProvider with only its "epp" value changed
/usr/bin/python3 -I tools/cpu-epp.py "../base-efi/OC/Kexts/CPUFriendDataProvider.kext/Contents/Info.plist" \
	"$P2/kexts/cpu" 2>&1 | tee -a "$LOG" || die "tools/cpu-epp.py"
[ -f "$P2/kexts/cpu/balanced/Info.plist" ] || die "tools/cpu-epp.py made no CPU profiles"
{   # what this installer carries (shown in its window)
	echo "built $(date '+%Y-%m-%d %H:%M')"
	for k in "$P2"/kexts/release/*.kext "$P2"/kexts/debug/*.kext "$P2"/extras/*.app "$P2"/extras/*.prefPane; do
		e=$(/usr/libexec/PlistBuddy -c "Print :CFBundleExecutable" "$k/Contents/Info.plist" 2>/dev/null)
		v=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$k/Contents/Info.plist" 2>/dev/null)
		echo "${k#$P2/} $v $(shasum -a 256 "$k/Contents/MacOS/$e" | cut -c1-16)"
	done
	for a in "$P2"/acpi/*.aml; do echo "${a#$P2/} $(shasum -a 256 "$a" | cut -c1-16)"; done
	echo "tools/XPSBios.efi $(shasum -a 256 "$P2/tools/XPSBios.efi" | cut -c1-16)"
	echo "tools/LaptopDump.efi $(shasum -a 256 "$P2/tools/LaptopDump.efi" | cut -c1-16)"
	echo "drivers/XPSUnlock.efi $(shasum -a 256 "$P2/drivers/XPSUnlock.efi" | cut -c1-16)"
	for c in "$P2"/kexts/cpu/*/Info.plist; do echo "${c#$P2/} $(shasum -a 256 "$c" | cut -c1-16)"; done
	echo "kexts/release/VoodooPS2Controller.kext keyboard $(shasum -a 256 "$P2/kexts/release/VoodooPS2Controller.kext/Contents/PlugIns/VoodooPS2Keyboard.kext/Contents/MacOS/VoodooPS2Keyboard" | cut -c1-16)"
} > "$P2/BUILD.txt"
xsign "$IA" --deep || say "   (signing failed; the app still opens)"
codesign -d --entitlements - "$P2/extras/XPSSMC.prefPane/Contents/Helpers/Camera Preview.app" 2>/dev/null | grep -a com.apple.security.device.camera > /dev/null \
	|| die "cam2: signing the installer took the camera entitlement off Camera Preview.app"
codesign --verify --deep --strict "$IA" >> "$LOG" 2>&1 || die "signature does not verify (perm1): $IA"
say "   $(shasum -a 256 "$IA/Contents/MacOS/InstallXPSEFI" | cut -c1-16)"
sed 's/^/   /' "$P2/BUILD.txt" | tee -a "$LOG"
# the pane's Install EFI button opens /Applications/Install XPS EFI.app: keep that one this build too
if [ -d "/Applications/Install XPS EFI.app" ]; then
	if rm -rf "/Applications/Install XPS EFI.app" && ditto "$IA" "/Applications/Install XPS EFI.app"; then
		say "   updated /Applications/Install XPS EFI.app to this build"
	else
		say "   COULD NOT update /Applications/Install XPS EFI.app - drag build/out/Install XPS EFI.app there"
	fi
fi

# ---- the EFI
say "== EFI"
/usr/bin/python3 -I tools/make-xps-efi.py 2>&1 | tee -a "$LOG" || die "make-xps-efi.py"
# paychk1 (23 Dec, blocking): every kext the ready config lists is in its EFI folder or in the installer app's own payload
/usr/bin/python3 -I - ../EFI-XPS9550-READY.zip <<'PAYCHK' 2>&1 | tee -a "$LOG" || die "paychk1: a kext the installer can switch on is missing"
import plistlib, sys, zipfile
z = zipfile.ZipFile(sys.argv[1]); n = z.namelist()
kx = 'EFI/OC/Kexts/'; pay = 'Extras/Install XPS EFI.app/Contents/Resources/payload/kexts/'
have = {x[len(kx):].split('/')[0] for x in n if x.startswith(kx)} | {(x[len(pay):].split('/') + [''])[1] for x in n if x.startswith(pay)}
want = [k['BundlePath'].split('/')[0] for k in plistlib.loads(z.read('EFI/OC/config.plist'))['Kernel']['Add']]
gone = sorted({k for k in want if k not in have})
off = {k['BundlePath'].split('/')[0] for k in plistlib.loads(z.read('EFI/OC/config.plist'))['Kernel']['Add'] if not k['Enabled']}
gone = [k for k in gone if not (k == 'SimpleHDA.kext' and k in off)]   # not ours to pass on: Finish My EFI.command gets it
print('   paychk1: %d kext entries, missing: %s' % (len(want), ', '.join(gone) or 'none'))
sys.exit(1 if gone or not want else 0)
PAYCHK
# copies1 (xps-1230f, blocking): every copy in the package of a script that Legacy Software Update or Collect Logs checks before
# it runs it is this tree's file, whatever folder it lies in; a copy left behind would be refused in front of the owner
/usr/bin/python3 -I - ../EFI-XPS9550-READY.zip prebuilt/extras/update-old-macos.command prebuilt/extras/install-extra-apps.command \
	prebuilt/extras/extra-apps-catalog.txt tools/collect-xps-logs.command <<'COPIES' 2>&1 | tee -a "$LOG" || die "copies1: a copy of a checked script in the package is not this tree's file"
import hashlib, os, sys, zipfile
z = zipfile.ZipFile(sys.argv[1]); bad = []
for src in sys.argv[2:]:
    b = os.path.basename(src)
    with open(src, 'rb') as f: want = hashlib.md5(f.read()).hexdigest()
    got = [(i.filename, hashlib.md5(z.read(i)).hexdigest()) for i in z.infolist()
           if i.filename.rsplit('/', 1)[-1] == b and (i.external_attr >> 16) & 0o170000 != 0o120000]
    if not got: bad.append('no copy of %s in the package' % b)
    bad += ['%s is %s, not %s' % (n, m[:8], want[:8]) for n, m in got if m != want]
    print('   copies1: %s %s, %d copies' % (b, want[:8], len(got)))
for x in bad: print('   copies1: ' + x)
sys.exit(1 if bad else 0)
COPIES
/usr/bin/python3 -I tools/kext_pair_gate.py pair "$P2/kexts/release" "$P2/kexts/debug" 2>&1 | tee -a "$LOG"; [ "${PIPESTATUS[0]}" = 0 ] || die "kext_pair_gate (release / debug Info.plists differ)"   # xps-1216u
# kpi1 (30 Dec 2026, blocking): no driver build the package can load needs a kernel symbol that a macOS it is for lacks
/usr/bin/python3 -I tools/kpi/kpi_audit_xps.py build/EFI/OC/config.plist build/EFI/OC/Kexts "$P2" tools/install-xps-efi.command 2>&1 | tee -a "$LOG"; [ "${PIPESTATUS[0]}" = 0 ] || die "kpi1: a driver needs a kernel symbol that a macOS it is for does not have (lines above)"
OCVAL=opencore/1.0.9-81e1206/ocvalidate   # oc81: 81e1206 ocvalidate
if [ -x "$OCVAL" ] || chmod 755 "$OCVAL" 2>/dev/null; then
	"$OCVAL" build/EFI/OC/config.plist 2>&1 | tail -n 2 | tee -a "$LOG"
fi
/usr/bin/python3 -I tools/check_sd_boot.py xps build/EFI/OC/config.plist 2>&1 | tee -a "$LOG"; [ "${PIPESTATUS[0]}" = 0 ] || die "check_sd_boot (SD cards hidden by ScanPolicy)"   # sdscan1
[ ! -d tools/flavour/zips ] || /usr/bin/python3 -I tools/flavour/flavour_gate.py --zips tools/flavour/zips build/EFI 2>&1 | tee -a "$LOG"; [ "${PIPESTATUS[0]}" = 0 ] || die "flavour_gate (DEBUG / RELEASE OpenCore, drivers and kexts must match the config)"   # 1530h owner rule 16 Dec
/usr/bin/python3 -I tools/gates/check_zip_exec.py ../EFI-XPS9550-READY.zip 2>&1 | tail -12 | tee -a "$LOG"; [ "${PIPESTATUS[0]}" = 0 ] || die "check_zip_exec (a script or Mach-O in the zip has no execute bit)"   # 1530l, BLOCKING
[ "$(/usr/bin/python3 -I tools/combojack/check_power_guard.py tools/combojack/xps-combojack.c 2>&1 | tail -1)" = "power writes without a codecBusy() guard: none" ] || die "check_power_guard: xps-combojack.c touches codec power while audio runs"   # 1530l cj9, BLOCKING
/usr/bin/python3 -I tools/gates/check_xps_ready_cfg.py build/EFI/OC/config.plist 2>&1 | tee -a "$LOG"; [ "${PIPESTATUS[0]}" = 0 ] || die "check_xps_ready_cfg (render standby must be on, rps-control AAAAAA==, MaximumGain -15)"   # gfx7b
[ "$("$OUT/combojack/xps-combojack" --version 2>&1)" = "xps-combojack 1.9" ] || die "xps-combojack --version is not 1.9"   # gfx7b
keepReady "$(cd .. && pwd)/EFI-XPS9550-READY.zip"   # 1210q: the new zip, now that it passed
say "== done. EFI-XPS9550-READY.zip is next to the XPSSMC folder."
