#!/bin/bash
# install-efi.command (USB Installer Maker for the Dell XPS 15 9550, 22 Dec 2026)
# make-installer-usb.command calls this for the OpenCore step. It copies the ready EFI of this package onto the stick's
# EFI partition (checked file by file), and the whole package onto the stick's "Extra Data" partition when there is one,
# so the new macOS has Install XPS EFI, the settings pane and the logs tools at hand.
# It never writes to a disk this macOS runs from. To put the EFI on the laptop itself, use Install XPS EFI.
#
# From make-installer-usb.command: EFI5920G_PRESET_PART=diskNs1, EFI5920G_PRESET_YES=diskN (the erase confirmation),
# EFI5920G_PRESET_BUILD=release|debug. EFI5920G_LIST=laptops|info|... prints lists for the app.
cd "$(dirname "$0")" || exit 1
HERE=$PWD
ID=dell-xps-15-9550
OCV=1.0.9-81e1206
PB=/usr/libexec/PlistBuddy
G=7C436110-AB2A-4BBB-A880-FE41995C9F82
DBGARGS="-v debug=0x100 msgbuf=2097152 -dbgenhiolog -dbgenhdbg -liludbgall"      # as install-xps-efi.command
die() { echo "$*"; exit 1; }
case "$EFI5920G_LIST" in
laptops)
	printf 'M\t%s\tDell\tSkylake\tXPS 15 9550\tMacBookPro13,3\t\n' "$ID"
	printf 'P\tDell\tSkylake\t%s\tXPS 15 9550\tM\tSequoia and Tahoe\t2015\n' "$ID"
	ioreg -rc XPSSMC 2>/dev/null | grep -q XPSSMC && printf 'D\t%s\n' "$ID"
	exit 0 ;;
info) printf 'B\trelease\n'; exit 0 ;;
?*) exit 0 ;;
esac

PKG=
for p in "$HERE/READY" "$HERE/.."; do
	[ -f "$p/EFI/OC/config.plist" ] && [ -f "$p/EFI/OC/OpenCore.efi" ] && [ -f "$p/EFI/BOOT/BOOTx64.efi" ] && [ -d "$p/Extras/opencore/$OCV/DEBUG" ] \
		&& PKG=$(cd "$p" && pwd -P) && break
done
[ -n "$PKG" ] || die "The EFI and Extras folders were not found. Open USB Installer Maker from the EFI-XPS9550-READY folder or disk image."
S=; [ "$(id -u)" = 0 ] || S=sudo
info() { diskutil info "$1" 2>/dev/null | sed -n "s/^ *$2: *//p" | head -n 1; }

PART=$EFI5920G_PRESET_PART
D=${PART%s1}
case "$D" in disk[0-9]|disk[0-9][0-9]) ;; *) die "Use make-installer-usb.command or USB Installer Maker to make a stick (no partition was given)." ;; esac
[ "$PART" = "${D}s1" ] || die "$PART is not a stick's first partition. Nothing was written."
[ -z "$EFI5920G_PRESET_YES" ] || [ "$EFI5920G_PRESET_YES" = "$D" ] || die "$PART is not on the confirmed disk ($EFI5920G_PRESET_YES). Nothing was written."
ps=$(info / "APFS Physical Store"); root=$(info "${ps:-/}" "Part of Whole")
[ -n "$root" ] && [ "$root" != "$D" ] || die "$D is the disk macOS runs from, or that could not be told. Nothing was written."
case "$(info "$PART" "Partition Type")" in EFI|*[Cc]12[Aa]7328*) ;; *) die "$PART is not an EFI partition. Nothing was written." ;; esac

BUILD=$EFI5920G_PRESET_BUILD
if [ -z "$BUILD" ] && [ -z "$EFI5920G_GUI" ] && [ -t 0 ]; then
	echo "How should the stick start?"
	echo "  1  Everyday: quiet start, no logs"
	echo "  2  Troubleshooting: startup text and a log file on the stick"
	printf "Type 1 or 2, or press Return for 1: "; read -r a
	[ "$a" = 2 ] && BUILD=debug
fi
case "${BUILD:=release}" in release|debug) ;; *) die "EFI5920G_PRESET_BUILD must be release or debug." ;; esac

MP=$(info "$PART" "Mount Point")
case "$MP" in /*) ;; *) $S diskutil mount "$PART" >/dev/null; MP=$(info "$PART" "Mount Point") ;; esac
case "$MP" in /*) ;; *) die "The stick's EFI partition ($PART) did not open." ;; esac
if [ -e "$MP/EFI" ]; then
	o="$MP/EFI-old-$(date +%Y%m%d-%H%M%S)"
	$S mv "$MP/EFI" "$o" || die "Couldn't rename the EFI folder already on the stick. Nothing was written."
	echo "  Kept the stick's old EFI folder as $(basename "$o")"
fi
echo "Copying the XPS 15 9550 EFI to $PART ($BUILD)…"
$S cp -RX "$PKG/EFI" "$MP/EFI" || die "The EFI could not be copied to the stick."
diff -rq "$PKG/EFI" "$MP/EFI" >/dev/null || die "The EFI on the stick differs from the one in this package. Try another stick."
T=$(mktemp /tmp/xpsusb.XXXXXX) || die "No room in /tmp."
trap 'rm -f "$T"' EXIT
cp "$MP/EFI/OC/config.plist" "$T"
i=0; de=false; [ "$BUILD" = debug ] && de=true          # DebugEnhancer only with the logs, as install-xps-efi.command
while p=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$T" 2>/dev/null); do
	[ "$p" != DebugEnhancer.kext ] || plutil -replace "Kernel.Add.$i.Enabled" -bool $de "$T" || die "The stick's settings could not be changed."
	i=$((i + 1))
done
if [ "$BUILD" = debug ]; then
	OD="$PKG/Extras/opencore/$OCV"; n=0
	while IFS= read -r f; do          # only files that are this OpenCore's release build
		if [ -f "$MP/EFI/$f" ] && cmp -s "$OD/RELEASE/$f" "$MP/EFI/$f"; then
			$S cp -X "$OD/DEBUG/$f" "$MP/EFI/$f" && cmp -s "$OD/DEBUG/$f" "$MP/EFI/$f" || die "$f could not be copied to the stick."
			n=$((n + 1))
		fi
	done < <(cd "$OD/DEBUG" && find . -type f -name '*.efi' | sed 's|^\./||')
	cmp -s "$OD/DEBUG/OC/OpenCore.efi" "$MP/EFI/OC/OpenCore.efi" || die "The stick's OpenCore is not the build this package has logs for."
	for k in "$PKG"/Extras/kexts/debug/*.kext; do
		b=$(basename "$k")            # the card reader's debug build floods the log: its release build stays
		[ "$b" != RealtekCardReader.kext ] && [ -d "$MP/EFI/OC/Kexts/$b" ] || continue
		$S rm -rf "$MP/EFI/OC/Kexts/$b" && $S cp -RX "$k" "$MP/EFI/OC/Kexts/$b" && diff -rq "$k" "$MP/EFI/OC/Kexts/$b" >/dev/null \
			|| die "$b could not be copied to the stick."
	done
	ba=$($PB -c "Print :NVRAM:Add:$G:boot-args" "$T")
	plutil -replace "NVRAM.Add.$G.boot-args" -string "$ba $DBGARGS" "$T" && plutil -replace Misc.Debug.Target -integer 67 "$T" \
		&& plutil -replace Misc.Debug.AppleDebug -bool true "$T" && plutil -replace Misc.Debug.ApplePanic -bool true "$T" \
		&& plutil -replace Misc.Debug.DisplayLevel -integer 2147483650 "$T" || die "The stick's settings could not be changed."
	echo "  Troubleshooting: $n OpenCore files with logs; the log (opencore-*.txt) goes on the stick's EFI partition."
fi
plutil -replace "NVRAM.Add.$G.xpssmc-config" -string "USB installer $BUILD $(date '+%Y-%m-%d %H:%M')" "$T"
plutil -lint "$T" >/dev/null || die "The stick's config.plist is damaged. Make the stick again."
$S cp "$T" "$MP/EFI/OC/config.plist" && cmp -s "$T" "$MP/EFI/OC/config.plist" || die "The stick's config.plist could not be written."
sync
echo "  Checked: the stick's EFI is this package's, file by file."

# ---- the whole package on "Extra Data" (a missing or full partition never fails the stick)
XD=
for i in 2 3 4 5 6 7 8; do
	[ "$(info "${D}s$i" "Volume Name")" = "Extra Data" ] && XD="${D}s$i" && break
done
[ -n "$XD" ] || { echo "  No Extra Data partition on this stick, so the drivers and apps are not on it. Keep the EFI-XPS9550-READY download for after the install."; exit 0; }
XM=$(info "$XD" "Mount Point")
case "$XM" in /*) ;; *) $S diskutil mount "$XD" >/dev/null; XM=$(info "$XD" "Mount Point") ;; esac
case "$XM" in /*) ;; *) echo "  Extra Data did not open, so the drivers and apps are not on the stick."; exit 0 ;; esac
# usbmaker-1: opened from the disk image, make-installer-usb copies that image there next: one copy, not two
[ -z "$EFI5920G_DMG_NEXT" ] || { echo "  The disk image of this package goes on Extra Data next."; exit 0; }
need=$(du -skc "$PKG/EFI" "$PKG/Extras" "$HERE" | awk 'END { print $1 }')
free=$(df -k "$XM" | awk 'NR == 2 { print $4 }')
[ "${free:-0}" -gt $((need + 20480)) ] || { echo "  Extra Data is too small for the drivers and apps ($((need / 1024)) MB). Keep the EFI-XPS9550-READY download for after the install."; exit 0; }
echo "Copying the drivers and apps ($((need / 1024)) MB) to Extra Data…"
R="$XM/EFI-XPS9550-READY"; U="$R/USB Installer Maker"; ok=1
put_all() {         # copies the package and compares it
	local f
	$S mkdir -p "$U" || return 1
	for f in "$PKG/EFI" "$PKG/Extras" "$PKG/README-XPSSMC.txt"; do
		[ -e "$f" ] || continue
		$S cp -RX "$f" "$R/" && diff -rq "$f" "$R/$(basename "$f")" >/dev/null || return 1
	done
	for f in "$HERE"/*; do                 # the installed copy keeps the package in READY, beside this script
		[ "$(basename "$f")" != READY ] || continue
		$S cp -RX "$f" "$U/" && diff -rq "$f" "$U/$(basename "$f")" >/dev/null || return 1
	done
}
# usbmaker-1: said once a minute, and left out (never failing the stick) when it is not done after 30 minutes
put_all & w=$!; t=0
trap 'rm -f "$T"; $S pkill -P $w 2>/dev/null; kill $w 2>/dev/null' EXIT
trap 'exit 1' INT TERM
while kill -0 $w 2>/dev/null; do
	sleep 2; t=$((t + 2))
	[ $((t % 60)) != 0 ] || echo "  Copied $(( $(du -sk "$R" 2>/dev/null | awk '{ print $1 }') / 1024 )) of $((need / 1024)) MB, $((t / 60)) min"
	if [ $t -ge 1800 ]; then echo "  Stopped after 30 minutes: this stick is too slow for it."; $S pkill -P $w 2>/dev/null; kill $w 2>/dev/null; break; fi
done
wait $w 2>/dev/null || ok=
trap 'rm -f "$T"' EXIT
$S xattr -dr com.apple.quarantine "$R" 2>/dev/null
$S chmod -R u+rwX,go+rX "$R" 2>/dev/null
if [ -n "$ok" ]; then echo "  Checked: EFI-XPS9550-READY is on Extra Data. After the install, open Extras > Install XPS EFI there."
else echo "  The drivers and apps could not all be copied to Extra Data. Keep the EFI-XPS9550-READY download for after the install."; fi
sync
exit 0
