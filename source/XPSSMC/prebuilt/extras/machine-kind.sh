# machine-kind.sh - which kind of machine the extras go on. Sourced (". machine-kind.sh") by install-acer-extras.command
# and install-all-extras.command (2.9.7, 26 Nov 2026; owner
#). One zip now starts 156 laptops and also runs on real Macs, so each extra goes only where it is for:
#
#   MACHINE      acer  the Aspire 5920G family: the 5920G and the LAPTOPS models (Acer and Dell, Core 2 Duo), started by
#                      this folder's own EFI (SMC5920G, OpenDuet - its NVRAM lives in memory): every extra is for it
#                pc    any other laptop started by OpenCore: a MORE-LAPTOPS model (HP, Lenovo, Dell, ASUS ...) or an EFI
#                      from elsewhere. AspireSMC, the pane, the EFI installer, the sleep settings and the generic fixes;
#                      nothing made for the 5920G's own keys, webcam, panel or WiFi button
#                xps9550  the Dell XPS 15 9550 (10 Dec 2026): its own ready EFI from MORE-LAPTOPS (XPSSMC) or another EFI on
#                      it. As pc, but no sleep settings (its own hibernate policy instead) and no AspireSMC menu item where
#                      XPSSMC's menu app is there
#                mac   a real Mac (Apple's firmware and SMC; also one started by OpenCore Legacy Patcher): AspireSMC, the
#                      pane and the EFI installer. Its power and system settings stay as Apple made them
#   MODEL        the laptop id the EFI wrote to NVRAM (7C436110-...:acer5920g-model), "" when there is none
#   MODEL_NAME   its name in LAPTOPS/ or MORE-LAPTOPS/models.txt ("" when this zip does not know it)
#   MODEL_DIR    a MORE-LAPTOPS model's maker folder (MORE-LAPTOPS/<dir>/<id>), "" otherwise
#   EMUNVRAM     1 when the firmware keeps no NVRAM of its own (OpenDuet; a MORE-LAPTOPS EFI with OpenVariableRuntimeDxe):
#                OpenCore's Launchd.command hook then saves it at shutdown, so Startup Disk's choice survives a restart
#   MACHINE_DESC what it is, for the log ("the Aspire 5920G family (Acer Aspire 5920G)", "Lenovo ThinkPad T480", ...)
#   MACHINE_WHY  how that was decided, one line for the log
#
# EFI5920G_MACHINE=acer|pc|xps9550|mac, EFI5920G_MODEL=<id> and EFI5920G_EMUNVRAM=0|1 answer it instead (the run staged for
# another system's next start gets them from the run that staged it). Reads $TOP/LAPTOPS/models.txt and $TOP/MORE-LAPTOPS/models.txt when they are
# there. Mac OS X 10.4 - macOS 26, plain sh (no arrays, no local, no PlistBuddy).
#
# The order of the checks: SMC5920G loaded (only this folder's EFI has it) > the NVRAM model id (every EFI of this zip
# writes it) > Apple silicon > an SMC emulator (VirtualSMC / FakeSMC: a PC; a Core 2 Duo one is an older EFI of the
# 5920G family) > Apple's EFI firmware > Apple's SMC without an emulator > a Core 2 Duo (5920G family) > a PC.
mk_class() { ioreg -rc "$1" 2>/dev/null | grep -q "<class $1,"; }
mk_core2() { sysctl -n machdep.cpu.brand_string 2>/dev/null | grep -q 'Core(TM)2'; }
mk_xps9550() {       # 10 Dec: the host bridge (pci0,0) of a Dell XPS 15 9550: subsystem 1028:06e4
	ioreg -rd1 -c IOPCIDevice 2>/dev/null | awk '/^\+-o/ { if (p && v && s) f = 1; p = v = s = 0 }
		/"pcidebug" = "0:0:0"/ { p = 1 } /"subsystem-vendor-id" = <28100000>/ { v = 1 } /"subsystem-id" = <e4060000>/ { s = 1 }
		END { if (p && v && s) f = 1; exit !f }'
}
mk_hpx360() {        # hpx1 (10 Dec): the host bridge (pci0,0) of an HP EliteBook x360 1030 G4: subsystem 103c:8637
	ioreg -rd1 -c IOPCIDevice 2>/dev/null | awk '/^\+-o/ { if (p && v && s) f = 1; p = v = s = 0 }
		/"pcidebug" = "0:0:0"/ { p = 1 } /"subsystem-vendor-id" = <3c100000>/ { v = 1 } /"subsystem-id" = <37860000>/ { s = 1 }
		END { if (p && v && s) f = 1; exit !f }'
}
mk_fw_apple() {      # the EFI firmware's vendor (gST->FirmwareVendor, UTF-16): "Apple" on a Mac, the BIOS maker otherwise
	ioreg -lp IODeviceTree -d 3 2>/dev/null | grep '"firmware-vendor"' | tr 'A-F' 'a-f' | grep -q '4100700070006c006500'
}
MODEL="${EFI5920G_MODEL:-}"
# (Apple's own firmware: a real Mac, which keeps the id of a laptop's stick that it once started from)
[ -n "$MODEL" ] || mk_fw_apple || MODEL=$(nvram 7C436110-AB2A-4BBB-A880-FE41995C9F82:acer5920g-model 2>/dev/null | cut -f2 | tr -d '\r\n')
MODEL=${MODEL%%%00*}       # tvt5 (24 Dec): OpenCore stores the id with a closing zero byte, which nvram prints as %00
case "$MODEL" in *[!A-Za-z0-9._-]*) MODEL="" ;; esac
MODEL_NAME=""; MODEL_DIR=""; MK_LIST=""; EMUNVRAM=0
if [ "$MODEL" = a5920g ]; then
	MK_LIST=L; MODEL_NAME="Acer Aspire 5920G"
elif [ -n "$MODEL" ] && [ -f "$TOP/LAPTOPS/models.txt" ] && grep -q "^$MODEL|" "$TOP/LAPTOPS/models.txt"; then
	MK_LIST=L; MODEL_NAME=$(grep "^$MODEL|" "$TOP/LAPTOPS/models.txt" | head -1 | cut -d'|' -f2)
elif [ -n "$MODEL" ] && [ -f "$TOP/MORE-LAPTOPS/models.txt" ]; then
	MK_REC=$(awk -F '\t' -v id="$MODEL" '$1 == id { print; exit }' "$TOP/MORE-LAPTOPS/models.txt")
	if [ -n "$MK_REC" ]; then
		MK_LIST=M
		MODEL_NAME=$(echo "$MK_REC" | cut -f5)
		MODEL_DIR=$(echo "$MK_REC" | cut -f3)
	fi
fi
MACHINE=""; MACHINE_WHY=""
case "${EFI5920G_MACHINE:-}" in
	acer|pc|xps9550|mac) MACHINE=$EFI5920G_MACHINE; MACHINE_WHY="EFI5920G_MACHINE=$MACHINE" ;;
esac
if [ -n "$MACHINE" ]; then :
elif mk_class SMC5920G; then
	MACHINE=acer; MACHINE_WHY="SMC5920G is loaded (this folder's EFI)"
elif mk_class XPSSMC; then
	MACHINE=xps9550; MACHINE_WHY="XPSSMC is loaded (the Dell XPS 15 9550's EFI)"
elif mk_xps9550; then
	MACHINE=xps9550; MACHINE_WHY="the host bridge's subsystem is 1028:06e4 (Dell XPS 15 9550)"
elif [ "$MK_LIST" = L ]; then
	MACHINE=acer; MACHINE_WHY="NVRAM acer5920g-model $MODEL (LAPTOPS)"
elif [ "$MK_LIST" = M ]; then
	MACHINE=pc; MACHINE_WHY="NVRAM acer5920g-model $MODEL (MORE-LAPTOPS/$MODEL_DIR)"
elif [ -n "$MODEL" ] && [ -f "$TOP/LAPTOPS/models.txt" ]; then      # (a copy of this file without the lists: the checks below decide)
	MACHINE=pc; MACHINE_WHY="NVRAM acer5920g-model $MODEL (not a model of this zip)"
elif [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ]; then
	MACHINE=mac; MACHINE_WHY="Apple silicon"
elif mk_class VirtualSMC || mk_class FakeSMC; then
	if mk_core2; then MACHINE=acer; MACHINE_WHY="an SMC emulator on a Core 2 Duo (an older EFI of the 5920G family)"
	else MACHINE=pc; MACHINE_WHY="an SMC emulator (VirtualSMC / FakeSMC) and no model id"; fi
elif mk_fw_apple; then
	MACHINE=mac; MACHINE_WHY="Apple's EFI firmware"
elif mk_class AppleSMC; then
	MACHINE=mac; MACHINE_WHY="Apple's SMC and no SMC emulator"
elif mk_core2; then
	MACHINE=acer; MACHINE_WHY="a Core 2 Duo without SMC5920G, a model id or an SMC emulator (treated as the 5920G family)"
else
	MACHINE=pc; MACHINE_WHY="no SMC5920G, model id, emulator or Apple firmware found"
fi
case "$MACHINE" in
	acer)
		EMUNVRAM=1
		MACHINE_DESC="the Aspire 5920G family${MODEL_NAME:+ ($MODEL_NAME)}" ;;
	pc)
		[ -n "$MODEL_DIR" ] && grep -q 'OpenVariableRuntimeDxe' "$TOP/MORE-LAPTOPS/$MODEL_DIR/$MODEL/manifest.txt" 2>/dev/null && EMUNVRAM=1
		MACHINE_DESC="${MODEL_NAME:-a PC laptop} (not the 5920G family)" ;;
	xps9550)
		MODEL=dell-xps-15-9550; MODEL_DIR=Dell; MODEL_NAME="Dell XPS 15 9550"; EMUNVRAM=0
		MACHINE_DESC="the Dell XPS 15 9550 (not the 5920G family)" ;;
	mac)
		MACHINE_DESC="a real Mac" ;;
esac
# hpx1 (10 Dec): HPX360=1 on the HP EliteBook x360 1030 G4 (its model id, or subsystem 103c:8637 on a pc): a pc, but
# LaptopSMC 1.2.0 runs its fans, power and tablet mode, so no sleep (pmset) settings and no Acer helpers go on it
HPX360=""
[ "$MACHINE" = pc ] && { [ "$MODEL" = hp-elitebook-x360-1030-g4 ] || mk_hpx360; } && {
	HPX360=1; MODEL=hp-elitebook-x360-1030-g4; MODEL_DIR=HP; MODEL_NAME="HP EliteBook x360 1030 G4"
	MACHINE_DESC="the HP EliteBook x360 1030 G4 (LaptopSMC; not the 5920G family)"; }
case "${EFI5920G_EMUNVRAM:-}" in 0|1) EMUNVRAM=$EFI5920G_EMUNVRAM ;; esac     # (the staged run: from the run that staged it)

# 2 Dec 2026 (owner):
# hda_used <minor> -> 0 when the OpenCore config this package last installed loads VoodooHDA on Mac OS X 10.<minor>
# (macOS 11+ counted as 10.16+: Darwin = minor + 4). The config is EFI5920G_CONFIG, else the copy install-efi.command
# keeps in /Library/Application Support/Acer5920G/installed-config.plist (or on the target volume, EFI5920G_TARGET).
# Counted: an enabled Kernel > Add entry VoodooHDA-*.kext (not VoodooHDA-CategoryHolder, which has no code) whose
# MinKernel / MaxKernel majors cover that Darwin. HDA_WHY says why. 2 = no config to decide from.
hda_used() {
	local d=$(( $1 + 4 )) c="" i bp en mn mx pb=/usr/libexec/PlistBuddy
	for c in "${EFI5920G_CONFIG:-}" "${EFI5920G_TARGET:+$EFI5920G_TARGET/Library/Application Support/Acer5920G/installed-config.plist}" \
	         "/Library/Application Support/Acer5920G/installed-config.plist"; do [ -n "$c" ] && [ -f "$c" ] && break; c=""; done
	[ -n "$c" ] && [ -x $pb ] || { HDA_WHY="no installed OpenCore config to read"; return 2; }
	i=0
	while bp=$($pb -c "Print :Kernel:Add:$i:BundlePath" "$c" 2>/dev/null); do
		case $bp in VoodooHDA-CategoryHolder.kext|*/*) ;; VoodooHDA*.kext)
			en=$($pb -c "Print :Kernel:Add:$i:Enabled" "$c" 2>/dev/null)
			mn=$($pb -c "Print :Kernel:Add:$i:MinKernel" "$c" 2>/dev/null); mn=${mn%%.*}
			mx=$($pb -c "Print :Kernel:Add:$i:MaxKernel" "$c" 2>/dev/null); mx=${mx%%.*}
			if [ "$en" = true ] && [ "${mn:-0}" -le $d ] && { [ -z "$mx" ] || [ "$mx" -ge $d ]; }; then
				HDA_WHY="$bp is on for Darwin $d in $c"; return 0
			fi ;;
		esac
		i=$((i + 1))
	done
	HDA_WHY="no VoodooHDA kext is on for Darwin $d in $c"
	return 1
}

_bkey() { [ -f "$1/Contents/Info.plist" ] && /usr/libexec/PlistBuddy -c "Print :$2" "$1/Contents/Info.plist" 2>/dev/null; }
# 3 Dec 1529w (patterns 16): kextd still asked for kexts that were gone from disk ("Can't open CFBundle for
# /Library/Extensions/BCM5722D-5920G.kext", "Kext id com.aspire5920g.AirPortBrcm4311 not found"): its caches list
# removed kexts. Touching the folders makes kextd write them again (this system only; others: kc_invalidate).
# 1529ab (audit): the families are loaded first, or this system's kextd writes a cache without IOAudio / IONetworking /
# IOGraphics and OpenCore cannot link sound, Ethernet and brightness at the next start (Lion, 4 Dec)
kext_folders_fresh() {
	local d
	[ -f "/Library/Application Support/Acer5920G/familyload/familyload.sh" ] && \
		/bin/sh "/Library/Application Support/Acer5920G/familyload/familyload.sh" > /dev/null 2>&1
	for d in /System/Library/Extensions /Library/Extensions; do [ -d "$d" ] && touch "$d" 2>/dev/null; done
	return 0
}

# 1529u (owner): kc_invalidate <system volume> [<data volume>] [<version>] makes ANOTHER installed
# system rebuild its own kernel cache at its next start, the way its release does it; this system's kextcache / kextd is
# never pointed at it (a newer kextcache can write a cache the older kernel cannot use).
#   10.4 / 10.5   Extensions.mkext / Extensions.kextcache / Caches/com.apple.kernelcaches removed
#   10.6+         (1529v) nothing removed: the cache is stamped valid under the pid guard (a missing or stale cache
#                 makes this system's kextd rebuild it with this system's kextcache); the staged kcheal job rebuilds
#                 it with that system's own kextcache at its first start
# 1529v (kext_tools research, kextd-foreign.md): this system's kextd watches every mounted volume that has
# usr/standalone/bootcaches.plist (10.6+), checks it about 300 s after it starts and again at shutdown, and rebuilds a
# MISSING or older-than-its-extensions cache with THIS system's kextcache (Lion's 10.9-built cache, 4 Dec). It leaves a
# volume alone while <vol>/private/var/run/installd.commit.pid names a live process.
foreign_guard_on() {      # $1 = volume root: our pid file put in place by an atomic rename, then 6 s for kextd to see it
	local d="$1/private/var/run" t
	mkdir -p "$d" || return 1
	t="$d/.installd.commit.pid.$$"
	echo $$ > "$t" && mv -f "$t" "$d/installd.commit.pid" || { rm -f "$t"; return 1; }
	sleep 6
}
foreign_guard_off() {     # only our own file goes
	local p="$1/private/var/run/installd.commit.pid"
	[ -f "$p" ] && [ "$(cat "$p" 2>/dev/null)" = "$$" ] && rm -f "$p"
	return 0
}
# kc_stamp <volume root>: every kernel cache there gets mtime max(S/L/E + 1, L/E + 1, kernel + 1), so no kextd counts it
# stale (perl utime, checked with stat; touch -r / -t are not used). Kernel: mach_kernel to 10.9, Kernels/kernel 10.10+.
kc_stamp() {
	local v="$1" sle="$1/System/Library/Extensions" le="$1/Library/Extensions" k a l b t c n=0
	k="$v/System/Library/Kernels/kernel"; [ -f "$k" ] || k="$v/mach_kernel"
	a=$(stat -f %m "$sle") || return 1
	b=$(stat -f %m "$k" 2>/dev/null || echo 0)
	if [ "$b" = $((a + 1)) ]; then touch "$sle" || return 1; a=$(stat -f %m "$sle") || return 1; fi
	t=$((a + 1)); [ $((b + 1)) -gt $t ] && t=$((b + 1))
	if [ -d "$le" ]; then l=$(stat -f %m "$le") && [ $((l + 1)) -gt $t ] && t=$((l + 1)); fi
	for c in "$v/System/Library/Caches/com.apple.kext.caches/Startup/kernelcache" "$v/System/Library/PrelinkedKernels/prelinkedkernel" \
	         "$v/System/Library/Extensions.mkext"; do
		[ -f "$c" ] || continue
		/usr/bin/perl -e 'utime($ARGV[0], $ARGV[0], $ARGV[1]) or exit 1' "$t" "$c" || return 1
		[ "$(stat -f %m "$c")" = "$t" ] || { echo "  $c: mtime not set"; return 1; }
		n=$((n + 1))
	done
	echo "  $v: $n kernel cache file(s) stamped $t (extensions $a, kernel $b): no other system's kextd rebuilds them"
}
kc_invalidate() {
	local v="${1%/}" d="${2:-}" pv="${3:-}" mj mn rc=0
	[ -n "$v" ] && [ "$v" != / ] || return 0
	d="${d%/}"; [ -n "$d" ] || d="$v"
	[ -n "$pv" ] || pv=$(defaults read "$v/System/Library/CoreServices/SystemVersion" ProductVersion 2>/dev/null)
	mj=$(echo "$pv" | cut -d. -f1); mn=$(echo "$pv" | cut -d. -f2)
	case "$mj$mn" in ''|*[!0-9]*) echo "  $v: no readable Mac OS X version, kernel cache left alone"; return 0 ;; esac
	[ "$mj" -ge 11 ] && mn=$((mj + 5))
	# 1529aa: touching another system's S/L/E made THIS system's kextd rebuild that cache with this system's kextcache.
	# 1529v: deleting it does the same (a missing cache counts as stale). 10.4 / 10.5 (no bootcaches.plist: never
	# watched by another kextd): the caches are removed and rebuilt at that system's start. 10.6+: the cache is kept and
	# stamped valid under the pid guard; that system's staged kcheal job (touch S/L/E; kextcache -u / or -i /) does the
	# real rebuild with its own kextcache at its first start.
	if [ ! -f "$v/usr/standalone/bootcaches.plist" ]; then
		rm -f "$v/System/Library/Extensions.mkext" "$v/System/Library/Extensions.kextcache"
		rm -rf "$v/System/Library/Caches/com.apple.kernelcaches"
		echo "  $v ($pv): kext caches removed, rebuilt at its next start (no other system watches this volume)"
		return 0
	fi
	foreign_guard_on "$v" || { echo "  $v: could not hold off this system's kextd"; return 1; }
	kc_stamp "$v" || rc=1
	foreign_guard_off "$v"
	[ $rc = 0 ] && echo "  $v ($pv): cache kept; that system rebuilds it with its own kextcache at its next start"
	return $rc
}

# 1529n (owner,): where the installed config does not use VoodooHDA on this release (hda_used returned 1),
# a VoodooHDA.prefPane left by an older run is removed from <root>/Library/PreferencePanes and <home>/Library/
# PreferencePanes, each one named first. hda_pane_remove <root> <home>
hda_pane_remove() {
	local p
	for p in "${1%/}/Library/PreferencePanes/VoodooHDA.prefPane" "${2%/}/Library/PreferencePanes/VoodooHDA.prefPane"; do
		[ -d "$p" ] || continue
		echo "  removing $p (version $(_bkey "$p" CFBundleShortVersionString || echo '?'))"
		rm -rf "$p" || return 1
	done
	return 0
}
