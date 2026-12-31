#!/bin/bash
# Finish My EFI.command - makes the EFI folder beside it ready for one laptop. Run it once on any Mac: in Terminal type bash and a space, drag this file in, press Return.
#
#   1. Your own serial numbers: a serial, a board serial, a system ID and a ROM value, made on this Mac with macserial
#      from OpenCore's own release. The EFI folder in this download has empty stand-ins. Never use anybody else's.
#   2. SimpleHDA: the sound driver for macOS 26. It has no licence that lets us pass it on, so it comes from its maker.
#   3. OpenCore's picker pictures and its start-up sound, from the OpenCore team.
#
# Every download is checked against a checksum before it is used. Nothing is sent anywhere, and nothing outside this
# folder is changed. Run it again any time: what is already there is kept.
#
#   "Finish My EFI.command" [EFI folder]     another EFI folder, for example /Volumes/EFI/EFI
#   --new-serials                            make new serial numbers even when there are some already
#   --no-sound  --no-pictures                leave one part out
#   --cfg-unlocked                           only after CFG Lock is off in the BIOS (XPS BIOS > Apply): switches OpenCore's
#                                            workaround for it off, so that macOS manages the processor's power by itself
HERE=$(cd "$(dirname "$0")" && pwd) || exit 1
EFI="$HERE/EFI"; NEWSN=0; SOUND=1; PICS=1; CFGU=0
for a in "$@"; do case "$a" in
	--new-serials) NEWSN=1 ;; --no-sound) SOUND=0 ;; --no-pictures) PICS=0 ;; --cfg-unlocked) CFGU=1 ;;
	-*) echo "unknown option: $a"; exit 2 ;; *) EFI="${a%/}" ;; esac; done
CFG="$EFI/OC/config.plist"; PB=/usr/libexec/PlistBuddy
OCP_URL=https://github.com/acidanthera/OpenCorePkg/releases/download/1.0.8/OpenCore-1.0.8-RELEASE.zip
OCP_SHA=2011e8b7216ecb2645d97ea710df965947edd406846e92050b9bc4190be6d27b
SHD_URL=https://github.com/laobamac/SimpleHDA/releases/download/v1.0.1/SimpleHDA-Tahoe-v1.0.1-RELEASE.zip
SHD_SHA=f2fc55da290b2f42cfc2b6fc6415d28fdce5d95c9249d0b689470fe8f75f5982
OCB_REV=0da9bd63a631908d7986b184f442bc44802a3169
OCB_SUM=4ecf1caf0851bd34317102c665199cc91b6db8404b6aaeab56aa954181a4ccc2
[ -x $PB ] || { echo "This needs a Mac. On Windows or Linux, see \"Without a Mac\" in the install guide on GitHub."; exit 1; }
[ -f "$CFG" ] || { echo "No EFI folder found here ($EFI). Keep this file beside the EFI folder of the download."; exit 1; }
T=$(mktemp -d "${TMPDIR:-/tmp}/finish-efi.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
BAD=0
get() {   # get <url> <file> [sha256]
	curl -fsSL --retry 3 --connect-timeout 20 -o "$2" "$1" || { echo "   could not download $1"; return 1; }
	[ -z "$3" ] || [ "$(shasum -a 256 "$2" | cut -d' ' -f1)" = "$3" ] || { echo "   $1 is not the file we checked, so it was not used"; return 1; }
}
gen() { $PB -c "Print :PlatformInfo:Generic:$1" "$CFG" 2>/dev/null; }
cp "$CFG" "$T/config.before"

echo "== 1. Serial numbers"
if [ $NEWSN = 0 ] && [ "$(gen SystemSerialNumber)" != W00000000001 ]; then
	echo "   this EFI has its own already; kept"
elif get $OCP_URL "$T/oc.zip" $OCP_SHA && unzip -qo "$T/oc.zip" 'Utilities/macserial/macserial' -d "$T" && chmod 755 "$T/Utilities/macserial/macserial"; then
	L=$("$T/Utilities/macserial/macserial" -m MacBookPro13,3 -n 1 2>/dev/null | grep '|' | head -n 1)
	SN=$(echo "$L" | cut -d'|' -f1 | tr -d ' '); ML=$(echo "$L" | cut -d'|' -f2 | tr -d ' ')
	ID=$(uuidgen); R=$(od -An -N6 -tx1 /dev/urandom | tr -d ' \n'); R=$(printf '%02x' $((0x${R:0:2} & 0xfc)))${R:2}
	if [ ${#SN} = 12 ] && [ ${#ML} = 17 ] && [ ${#ID} = 36 ] && [ ${#R} = 12 ]; then
		plutil -replace PlatformInfo.Generic.SystemSerialNumber -string "$SN" "$CFG" \
			&& plutil -replace PlatformInfo.Generic.MLB -string "$ML" "$CFG" \
			&& plutil -replace PlatformInfo.Generic.SystemUUID -string "$ID" "$CFG" \
			&& plutil -replace PlatformInfo.Generic.ROM -data "$(printf "$(echo "$R" | sed 's/../\\x&/g')" | base64)" "$CFG" \
			&& echo "   made for you: $SN (MacBookPro13,3)" || BAD=1
		echo "   Type it in at https://checkcoverage.apple.com. \"Not valid\" is what you want. If it finds a Mac, that Mac is"
		echo "   somebody's: run this again with --new-serials."
	else echo "   macserial gave no usable numbers"; BAD=1; fi
else BAD=1; fi

echo "== 2. Sound on macOS 26 (SimpleHDA)"
if [ $SOUND = 0 ]; then echo "   left out"
elif [ -f "$EFI/OC/Kexts/SimpleHDA.kext/Contents/MacOS/SimpleHDA" ] || { get $SHD_URL "$T/s.zip" $SHD_SHA && unzip -qo "$T/s.zip" -d "$T/s" \
	&& ditto "$T"/s/*/SimpleHDA.kext "$EFI/OC/Kexts/SimpleHDA.kext"; }; then
	i=0; hit=0
	while p=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$CFG" 2>/dev/null); do
		[ "$p" = SimpleHDA.kext ] && $PB -c "Set :Kernel:Add:$i:Enabled true" "$CFG" && hit=1
		i=$((i + 1))
	done
	[ $hit = 1 ] && echo "   in place and switched on (macOS 26 only; older systems use AppleALC)" || { echo "   config.plist has no SimpleHDA entry"; BAD=1; }
else BAD=1; fi

echo "== 3. Picker pictures and start-up sound"
RS="$EFI/OC/Resources"; GG="Image/Acidanthera/GoldenGate"; CH=Audio/OCEFIAudio_VoiceOver_Boot.mp3
if [ $PICS = 0 ]; then echo "   left out: OpenCore shows its plain text picker"
elif [ -d "$RS/$GG" ] && [ -d "$RS/Font" ] && [ -d "$RS/Label" ] && [ -f "$RS/$CH" ]; then echo "   there already"
elif get https://codeload.github.com/acidanthera/OcBinaryData/tar.gz/$OCB_REV "$T/r.tgz" && mkdir "$T/r" && tar -xzf "$T/r.tgz" -C "$T/r" --strip-components 1; then
	S=$(cd "$T/r/Resources" && find Font Label "$GG" "$CH" -type f | LC_ALL=C sort | while read -r f; do shasum -a 256 "$f"; done | shasum -a 256 | cut -d' ' -f1)
	if [ "$S" = "$OCB_SUM" ]; then
		mkdir -p "$RS/Image/Acidanthera" "$RS/Audio" && cp -R "$T/r/Resources/Font" "$T/r/Resources/Label" "$RS/" \
			&& cp -R "$T/r/Resources/$GG" "$RS/Image/Acidanthera/" && cp "$T/r/Resources/$CH" "$RS/Audio/" && echo "   in place" || BAD=1
	else echo "   the pictures are not the files we checked, so they were not used"; BAD=1; fi
else BAD=1; fi

if [ $CFGU = 1 ]; then
	echo "== CFG Lock"
	$PB -c "Set :Kernel:Quirks:AppleXcpmCfgLock false" "$CFG" && echo "   the workaround is off. If macOS stops at the start now, CFG Lock is still on in the BIOS" || BAD=1
fi

echo "== Check"
OV="$HERE/Extras/ocvalidate/1.0.9/ocvalidate"
if ! plutil -lint -s "$CFG"; then cp "$T/config.before" "$CFG"; echo "   config.plist did not read any more; the old one is back"; BAD=1
elif [ -x "$OV" ] && ! "$OV" "$CFG" > "$T/ov.txt" 2>&1; then tail -n 5 "$T/ov.txt"; BAD=1
else echo "   config.plist is fine"; fi
xattr -dr com.apple.quarantine "$HERE" 2>/dev/null   # so that the apps of this download open with a double-click
if [ $BAD = 0 ]; then echo; echo "Ready. Next: step 3 of the install guide (READ ME FIRST.txt)."; else
	echo; echo "Something above did not work. Check the internet connection and run this again; what worked is kept."; exit 1; fi
