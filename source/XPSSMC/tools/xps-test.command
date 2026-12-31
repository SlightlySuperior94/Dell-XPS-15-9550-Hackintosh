#!/bin/sh
# xps-test.command - one-variable-per-restart tests for the XPS 15 9550 (25 Nov 2026): flicker under heavy Metal load
# (HD 530 run on the Kaby Lake framebuffer, 4K Sharp eDP) and the ALC298 combo jack / speakers under AppleALC.
#
#   sh xps-test.command                    lists the tests and what is in the installed config now
#   sh xps-test.command <test> [config]    baseline config + exactly ONE change; restart, try, note the result
#   sh xps-test.command undo [config]      puts the baseline back
#
# It edits the INSTALLED config.plist on the mounted EFI partition (serials stay where they are, nothing is copied
# off the machine). The first run saves it as config.plist.xps-test-baseline next to it; every test starts again from
# that baseline, so two tests never add up. Mount the EFI partition first (Install XPS EFI > Mount, or
# sudo diskutil mount disk0s1). Only plutil is used.
#
# Why these: the config sets dpcd-max-link-rate (HBR2) but not enable-dpcd-max-link-rate-fix, so WhateverGreen never
# applies it; rps-control changes the render frequency steps exactly when load arrives; AGDC is the usual suspect for
# 4K internal panels. igfxfw=2 is deliberately NOT offered: Apple's Kaby Lake GuC firmware on Skylake hardware.
# 26 Nov 2026 (2.8.8): + Y-tiling, the backlight register fix and built-in-only force-online. Install XPS EFI.app has the
# same tests in its Graphics pop-up (install-xps-efi.command XPSSMC_IGPU), on top of rps-control off.
PATH=/bin:/sbin:/usr/bin:/usr/sbin
IGPU='DeviceProperties.Add.PciRoot(0x0)/Pci(0x2,0x0)'
HDEF='DeviceProperties.Add.PciRoot(0x0)/Pci(0x1f,0x3)'
TESTS="flicker-1-rps-off|$IGPU.rps-control|AAAAAA==|rps-control off (WhateverGreen leaves the render P-state control alone)
flicker-2-dpcd-fix|$IGPU.enable-dpcd-max-link-rate-fix|AQAAAA==|enable-dpcd-max-link-rate-fix on (the HBR2 value already in the config starts to apply)
flicker-3-no-agdc|$IGPU.disable-agdc|AQAAAA==|disable-agdc on
flicker-4-ytile|$IGPU.AAPL,GfxYTile|AQAAAA==|AAPL,GfxYTile on (Skylake on the Kaby Lake driver: Y-tiling, the known glitch fix)
typec-1-builtin-online|$IGPU.force-online-framebuffers|AAAAAAAAAAA=|only the built-in screen forced online (USB-C / HDMI screens follow the cable)
audio-1-layout-30|$HDEF.layout-id|HgAAAA==|AppleALC layout-id 30 (macOS 15: AppleALC + AppleHDA)
audio-2-layout-72|$HDEF.layout-id|SAAAAA==|AppleALC layout-id 72 (the XPS 9560 ALC298 layout with combo-jack handling)
audio-3-layout-99|$HDEF.layout-id|YwAAAA==|AppleALC layout-id 99"

find_cfg() {
	if [ -n "$1" ]; then echo "$1"; return; fi
	for c in /Volumes/EFI/EFI/OC/config.plist /Volumes/ESP/EFI/OC/config.plist /Volumes/*/EFI/OC/config.plist; do
		[ -f "$c" ] && grep -q 'MacBookPro13,3' "$c" 2>/dev/null && { echo "$c"; return; }
	done
}
val() { r=$(plutil -extract "$1" raw -o - "$2" 2>/dev/null) && { echo "$r"; return; }    # img1: no "raw" before macOS 12
	plutil -extract "$1" xml1 -o - "$2" 2>/dev/null | tr -d '\n\t' | sed -n -e 's/.*<data>\(.*\)<\/data>.*/\1/p' -e 's/.*<string>\(.*\)<\/string>.*/\1/p' | grep .; }
show() {      # show config
	for kp in "$IGPU.rps-control" "$IGPU.enable-dpcd-max-link-rate-fix" "$IGPU.disable-agdc" "$IGPU.dpcd-max-link-rate" \
	          "$IGPU.AAPL,GfxYTile" "$IGPU.enable-backlight-registers-fix" "$IGPU.force-online-framebuffers" \
	          "$IGPU.AAPL,ig-platform-id" "$HDEF.layout-id"; do
		v=$(val "$kp" "$1") || v="(not set)"
		printf '  %-34s %s\n' "${kp##*.}" "$v"
	done
	echo "  boot-args                          $(val 'NVRAM.Add.7C436110-AB2A-4BBB-A880-FE41995C9F82.boot-args' "$1")"
}

CFG=$(find_cfg "$2")
if [ -z "$1" ] || [ "$1" = list ]; then
	echo "Tests (one per restart):"
	echo "$TESTS" | while IFS='|' read n kp b64 what; do printf '  %-22s %s\n' "$n" "$what"; done
	echo "  undo                   back to the baseline"
	if [ -n "$CFG" ] && [ -f "$CFG" ]; then
		echo; echo "Installed config: $CFG (values are base64: AQAAAA== = 01000000, AAAAAA== = 00000000, HAAAAA== = layout 28)"
		show "$CFG"
		[ -f "$CFG.xps-test-baseline" ] && echo "  a test is applied (baseline saved next to it)"
	else
		echo; echo "No mounted EFI partition with this laptop's config found. Mount it, or give the path as the second argument."
	fi
	exit 0
fi
[ -n "$CFG" ] && [ -f "$CFG" ] || { echo "config.plist not found: mount the EFI partition or give its path as the second argument."; exit 1; }
BASE="$CFG.xps-test-baseline"
if [ "$1" = undo ]; then
	[ -f "$BASE" ] || { echo "No baseline next to $CFG: nothing to undo."; exit 1; }
	cp "$BASE" "$CFG" && rm -f "$BASE" && echo "Baseline restored: $CFG" && show "$CFG"
	exit $?
fi
line=$(echo "$TESTS" | grep "^$1|") || { echo "Unknown test \"$1\". sh $0   lists them."; exit 2; }
kp=$(echo "$line" | cut -d'|' -f2); b64=$(echo "$line" | cut -d'|' -f3); what=$(echo "$line" | cut -d'|' -f4)
plutil -lint "$CFG" >/dev/null || { echo "$CFG is not a valid plist: nothing changed."; exit 1; }
[ -f "$BASE" ] || cp "$CFG" "$BASE" || { echo "Cannot write the baseline next to $CFG."; exit 1; }
TMP="$CFG.xps-test-new"
cp "$BASE" "$TMP" || exit 1
if plutil -extract "$kp" xml1 -o - "$TMP" >/dev/null 2>&1; then
	plutil -replace "$kp" -data "$b64" "$TMP"
else
	plutil -insert "$kp" -data "$b64" "$TMP"
fi
if [ $? != 0 ] || ! plutil -lint "$TMP" >/dev/null; then
	rm -f "$TMP"; echo "The change could not be written: the installed config is untouched."; exit 1
fi
mv "$TMP" "$CFG" || exit 1
echo "Applied $1: $what"
show "$CFG"
echo "Restart, do the thing that flickers (or plug the headset in), then:  sh $0 undo   before the next test."
