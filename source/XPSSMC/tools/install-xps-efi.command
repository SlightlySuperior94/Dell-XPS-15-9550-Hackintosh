#!/bin/bash
# UI round 2: plain steps and results (SCRIPTS-STYLE.md); behaviour unchanged
# UI round 1 (9 Dec 2026): plain words in what Terminal shows (SCRIPTS-STYLE.md); the log lines stay technical.
# install-xps-efi.command - add the XPSSMC changes to the EFI that is ON this XPS's EFI partition, in place, and
# optionally switch it between OpenCore DEBUG and RELEASE.
#
#   install-xps-efi.command                asks: 1 Release, 2 Debug, 3 Keep (default)
#   install-xps-efi.command release|debug|keep
#
#   It never replaces EFI/OC as a whole. Bluetooth, Wi-Fi, USB map, Thunderbolt and every other kext, table and
#   setting stay exactly as they are. What it may change:
#     Kexts         RealtekCardReader.kext (release or debug build of 0.9.40), XPSSMC.kext,
#                   RealtekCardReaderFriend.kext (only if the partition has none)
#     VoodooPS2Controller.kext -> the RELEASE build of the same version (only if the partition has one)
#     ACPI          the tables in Extras/acpi (20 Nov 2026: SSDT-PS2K.aml, the XPS 9550 keyboard map), only when they differ
#     config.plist  those three entries enabled (and the ACPI > Add entries of those tables); boot-args gain
#                   -iosd3v3 rtsxdcib=200; NVRAM xpssmc-config
#   and only for Release / Debug:
#     OpenCore 1.0.9 (81e1206; Keep also moves an ebea824 partition to the same 81e1206 build) DEBUG or RELEASE: OC/OpenCore.efi, BOOT/BOOTx64.efi and
#       the OpenCore drivers / tools the partition already has - a file is swapped ONLY if it is byte-for-byte one of
#       those two builds (anything else, e.g. btrfs_x64.efi, BIOS tools, a different ChipTune.efi, is left alone)
#     Misc > Debug   Debug: Target 67 (log file on the EFI partition), AppleDebug, ApplePanic, DisplayLevel 0x80000042
#                    Release: Target 0, AppleDebug / ApplePanic off, DisplayLevel 0
#     boot-args      Debug adds msgbuf=1048576 debug=0x100 -dbgenhiolog -dbgenhdbg -liludbgall; Release takes them out
#                    text1: -v (the start-up text) only with XPSSMC_BOOTTEXT=1; Debug without it and Release take -v out
#   The whole EFI folder is backed up to ~/XPSSMC-EFI-backups/EFI-<date> first. You see the plan and answer y/N.
#   Needs your password (sudo) to mount and write the partition. Undo: copy the backup back, or restore (below).
#
#   "Install XPS EFI.app" (buttons, no Terminal) runs this script as root with:
#     XPSSMC_GUI=1          no questions; short plan lines; the EFI partition of the startup disk
#     XPSSMC_PLAN_ONLY=1    stop after the plan
#     XPSSMC_YES=1          apply without asking
#     XPSSMC_BACKUP_DIR     where backups go (default ~/XPSSMC-EFI-backups); XPSSMC_OWNER: chown them to this user
#     XPSSMC_TBTEST=1 / 0   add / remove -xpssmc-tbtest (XPSSMC's Thunderbolt test buttons); unset: unchanged
#     XPSSMC_TBSTAGE=0-4    Thunderbolt (overrides XPSSMC_TBTEST): the app passes 4 for On and 0 for Off; 1 to 3 are tests. Unset: unchanged.
#                           0 off: -xpssmc-tbtest out, SSDT-TBDBG / SSDT-TBHP off, AppleThunderboltNHI blocked
#                           1 watch: -xpssmc-tbtest in, SSDT-TBDBG on (records the firmware's Thunderbolt steps).
#                             Nothing at startup changes how Thunderbolt runs.
#                           2 hot-plug: stage 1 + SSDT-TBHP ("PCI-Thunderbolt" on RP15: macOS keeps bus numbers and
#                             memory free under the port, so the Ridge and the Type-C xHCI fit when they appear).
#                             XPSSMC 1.4.2: Dell's hot-plug SMI off (SOHP 0) from this stage up - it renumbered the
#                             Ridge behind macOS; boot-arg -xpssmc-tbsmi keeps it
#                           3 driver: stage 2 + AppleThunderboltNHI allowed. If it does not start up: unplug what is
#                             in the USB-C port and restart (the driver only starts when the controller is there).
#                           4 Apple Thunderbolt (XPSSMC 1.4.0): stage 3 + SSDT-TBNAT (NHI0 node). XPSSMC turns force
#                             power on after start / wake and holds Dell's ICM off before Apple's driver starts, so
#                             macOS runs the controller (Thunderbolt Bus). The default from 23 Dec 2026; a full shutdown undoes it.
#     XPSSMC_CPU            2.8.1: keep (default) | performance | balanced | battery - CPUFriendDataProvider's EPP
#     XPSSMC_HIBER=1 / 0    hib13: hibernation on (the default: boot-args hbfx-ahbm=5 -xpssmc-hib and a start-up job that sets
#                           the schedule) or off (options and job out). Extras/hibernate/xps-hibtest.sh
#     XPSSMC_SPKBASS=1 / 0  spkbass: fuller bass on the built-in speakers (AppleALC layout 99 = layout 16 with a gentler
#                           speaker EQ; IOAudioHDA XPS 2 reads the same number; the headphone jack is the same) / standard
#                           layout 16; unset: kept as it is, on once where it was never offered (bass2)
#     XPSSMC_BTA2DP=1 / 0   bt1: add / remove -btlfxa2dpcheck (BlueToolFixup 2.7.3 eea2846: AirPods connected but
#                           silent, macOS 14+); unset: unchanged
#     XPSSMC_TOUCH          touchopt1: native = macOS's own driver for the USB touchscreen (VoodooI2CHID's touchscreen
#                           personality limited to I2C; fixes the wake panic) | voodoo = VoodooI2C with gestures (the
#                           owner's setup to 16 Dec) | keep / unset = unchanged. XPSSMC_TSGEST=1 = voodoo
#                           tsd1 (17 Dec): XPSSMC 1.4.13 takes VoodooI2C off the USB touchscreen before sleep (the
#                           wake panic fix, gestures kept). tsd2 (22 Dec): that caused panics on the way to sleep, so it is
#                           off in 1.4.14; voodood = voodoo + -xpssmc-tsdetach turns it on (test); native, voodoo
#                           and the old name voodoond drop both flags; keep leaves them
#     XPSSMC_WIFICARD / XPSSMC_WLMODE   wifi6k/cards1: auto|keep|<an option in CARDS.tsv beside xps-devopt.sh> / standard|airdrop|eric
#     XPSSMC_WIFIEXTRAS                 wx1: Wi-Fi extra options, e.g. he,cc:AU,noht40 or none (tools/wifi6/EXTRAS.tsv)
#                           (or XPSSMC_PRESET_DEVICES="wifi=.. wlmode=.."); unset: unchanged. tools/wifi6/README.md
#     XPSSMC_SDBOOT=1 / 0   sdopt1: SD cards in the start-up picker (ScanPolicy bit 23) on / off; keep: unchanged (set1); unset: on
#     XPSSMC_IGPU           graphics set - keep (default) | rec | rpsoff | rc6off | h620 | dp0 (gfx8b; old names mean rec)
#                           (the iGPU's device properties; see "graphics" below. The app passes rec unless a test is picked)
#     XPSSMC_OLDOS          osv1: older macOS next to 15 and 26: none, or a list of highsierra,mojave,catalina,bigsur,monterey,
#                           ventura,sonoma (about 17 MB each on the EFI partition, 34 for sonoma); keep / unset: unchanged
#     XPSSMC_MUSIC          music1: Apple Music in software on macOS 26 (XPSMusicFix.kext): keep (default) | on | off
#     XPSSMC_NVME           ssd2: SSD driver on macOS 13 and later: own (NVMeFixXPS.kext) | standard (NVMeFix 1.1.4) | keep
#                           (default): own the first time, then as it was set
#     XPSSMC_CASYNC         casync3: smoother window animations on macOS 26: keep (default) = unchanged, but def31: the first
#                           install on the XPS adds our driver once where its conditions hold | own (contents
#                           stay live) | author (CASyncFix 0.9.1 + SharedCacheWire 0.1.1 as released) | off
#     XPSSMC_EPP / XPSSMC_BTU / XPSSMC_IOHDA   addons1: test add-ons by other authors, each on | off | keep (default):
#                           IntelSpeedShiftEPP 2.0.0 (macOS 13+), IntelBTUnified 1.3.3 (macOS 12+), IOAudioHDA 2.0.1 XPS 2 (10.15+).
#                           btuoff1: XPSSMC_BTU=on no longer switches IntelBTUnified on, and one that is on goes off.
#                           eppdef1: with nothing given, the first install on this laptop switches IntelSpeedShiftEPP on, once
#                           On = its entry on and the drivers it stands in for out of its way; off = those back as they were
#     XPSSMC_BTW            btw1: IntelBTWakeFix 0.4.0 (macOS 26 only), a test add-on built from its source: on | off | keep.
#                           Bluetooth waits for the card after a wake. Never with IntelBTUnified; always with -ibtnoreenum
#     XPSSMC_RC6            rc6fix1: XPSRC6Fix 1.0.0 (ours; macOS 15 and 26), a test add-on: on | off | keep. The graphics chip's deep
#                           idle comes back after a sleep. With nothing given, the first install on this laptop switches it on, once
#     XPSSMC_TBW            tbwake1, tbwake2: XPSTBWake 1.0.1 (ours; macOS 15 and 26), a test add-on: on | off | keep. With nothing plugged into
#                           Thunderbolt at sleep, Apple's fixed second at a wake ends once the chip's firmware is up. Ships off
#     XPSSMC_BATPCT         batpct1: on = macOS shows the battery's real charge (PublishBatteryFactors off in the
#                           CPUFriendDataProvider profile) | off = as on a MacBook (20-95 % shown as 20-100 %) | keep (default)
#                           batdef1: with nothing given, the first install on this laptop switches it on, once
#     XPSSMC_UV             uv2: on | off: the undervolt's start-up driver XPSUnlock.efi (default: as undervolt.conf says; without one it stays)
#     XPSSMC_AUTODUMP       autodump1: 1 = with Troubleshooting, one full hardware dump by itself at the next start
#     XPSSMC_BOOTTEXT       text1: 1 = with Troubleshooting, the kernel's text on the screen while starting (-v). Left out
#                           or 0: no text. With the text a start took 151 s instead of 15 on the 4K panel (31 Dec 2026);
#                           the logs are the same without it
#     XPSSMC_PROGRESS       file that gets "P <percent> <step>" lines for the app's progress bar
#   install-xps-efi.command restore <backup folder>   puts a backup's EFI/OC and EFI/BOOT back
#   install-xps-efi.command rescue <USB volume>      (20 Nov 2026) copies the EFI that is on the partition now onto a
#     FAT32 USB stick, set to the everyday state (Thunderbolt tests off), so the Mac can always start from it (F12 at the
#     Dell logo, the USB stick's UEFI entry). An EFI folder already on the stick is kept as EFI-old-<date>.
#     rescue1: XPSSMC_RESCUE_FROM=<EFI-...> takes that saved EFI from the backup folder instead of the partition's.
cd "$(dirname "$0")" || exit 1
PB=/usr/libexec/PlistBuddy
# osv1: plutil has "raw" and "-append" only from macOS 12; on older ones the same is done with what they have
if [ "$(uname -r | cut -d. -f1)" -lt 21 ]; then
	plutil() {
		local a k f n
		for a in "$@"; do f="$a"; done
		if [ "$1" = -extract ] && [ "$3" = raw ]; then
			command plutil -extract "$2" xml1 -o - "$f" 2>/dev/null | awk '
				/<plist/ { on = 1; sub(/.*<plist[^>]*>/, "") }
				on { s = s (s == "" ? "" : "\n") $0 }
				END { sub(/<\/plist>.*/, "", s); gsub(/^[ \t\n]+|[ \t\n]+$/, "", s)
					if (s == "") exit 1
					if (s == "<true/>") { print "true"; exit 0 }
					if (s == "<false/>") { print "false"; exit 0 }
					if (s == "<string></string>" || s == "<string/>" || s == "<data></data>" || s == "<data/>") { print ""; exit 0 }
					if (s !~ /^<(string|integer|real|data|date)>/) exit 1
					d = s ~ /^<data>/; sub(/^<[a-z]+>/, "", s); sub(/<\/[a-z]+>$/, "", s)
					if (d) gsub(/[ \t\n]/, "", s)
					gsub(/&lt;/, "<", s); gsub(/&gt;/, ">", s); gsub(/&quot;/, "\"", s); gsub(/&apos;/, "\047", s); gsub(/&amp;/, "\\&", s)
					print s }'
			return "${PIPESTATUS[1]}"
		fi
		if [ "$1" = -insert ] && [ "$5" = -append ]; then
			k="$2"; n=0
			while command plutil -extract "$k.$n" xml1 -o /dev/null "$f" >/dev/null 2>&1; do n=$((n + 1)); done
			command plutil -insert "$k.$n" "$3" "$4" "$f"
			return
		fi
		command plutil "$@"
	}
fi
TBHP_COMMENT='XPSSMC: RP15.PXSX._DSM to XDSM'   # 1.3.5: SSDT-TBHP needs Dell's own RP15.PXSX._DSM renamed to XDSM
E42_COMMENT='XPSSMC: _E42 re-run to XE42'       # 2.8.1: follows SSDT-TFGF (every boot)
IDE_COMMENT='XPSSMC: drop Dell IdeTable'         # 2.8.1: ACPI > Delete
pidx() {   # index of the ACPI:Patch entry whose Comment starts with this, or nothing
	local i=0 v
	while $PB -c "Print :ACPI:Patch:$i" "$C" >/dev/null 2>&1; do
		v=$($PB -c "Print :ACPI:Patch:$i:Comment" "$C" 2>/dev/null)
		case "$v" in "$1"*) echo $i; return ;; esac
		i=$((i + 1))
	done
}
G=7C436110-AB2A-4BBB-A880-FE41995C9F82
# hib12: onxps = this Mac is the XPS itself
onxps() { ioreg -rw0 -d1 -c XPSSMC | grep -q XPSSMC || ioreg -lw0 -p IODeviceTree | grep -q '"subsystem-id" = <e4060000>'; }
# hibclean <config.plist>: takes the old automatic hibernation and the test start-up options out, and lists hbfx-ahbm in
# NVRAM > Delete so a value the laptop still remembers goes too; 0 = options taken out, 1 = none in it, 2 = could not (file as it was)
hibclean() {
	local t ba bn ch=0 dl=0 w i=0 v k=E09B9297-7928-4440-9AAB-D1F8536FBF0A
	t=$(mktemp /tmp/xpshib.XXXXXX) && cp "$1" "$t" || return 2
	$PB -c "Delete :NVRAM:Add:$k:hbfx-ahbm" "$t" >/dev/null 2>&1 && ch=1
	ba=$($PB -c "Print :NVRAM:Add:$G:boot-args" "$t" 2>/dev/null) \
		|| ! plutil -extract "NVRAM.Add.$G.boot-args" xml1 -o /dev/null "$t" >/dev/null 2>&1 || { rm -f "$t"; return 2; }    # rvw2
	bn=""
	for w in $ba; do case "$w" in hbfx-ahbm=*|-xpssmc-hib) ch=1 ;; *) bn="$bn$w " ;; esac; done
	$PB -c "Print :NVRAM:Delete:$k" "$t" >/dev/null 2>&1 || $PB -c "Add :NVRAM:Delete:$k array" "$t" >/dev/null 2>&1
	while v=$($PB -c "Print :NVRAM:Delete:$k:$i" "$t" 2>/dev/null); do [ "$v" = hbfx-ahbm ] && dl=1; i=$((i + 1)); done
	[ $ch$dl != 01 ] || hibhas "$t" || { rm -f "$t"; return 1; }    # what is in the file decides, not what PlistBuddy returned
	if { [ $dl = 1 ] || $PB -c "Add :NVRAM:Delete:$k:$i string hbfx-ahbm" "$t" >/dev/null 2>&1; } \
		&& { [ $ch = 0 ] || plutil -replace "NVRAM.Add.$G.boot-args" -string "${bn% }" "$t"; } && plutil -lint "$t" >/dev/null \
		&& ! hibhas "$t" && $PB -c "Print :NVRAM:Delete:$k" "$t" 2>/dev/null | grep -q hbfx-ahbm \
		&& sudo cp "$t" "$1.hib" && cmp -s "$t" "$1.hib" && sudo mv -f "$1.hib" "$1" && cmp -s "$t" "$1"; then rm -f "$t"; sync; [ $ch = 1 ]; return; fi
	sudo rm -f "$1.hib" "$t"; return 2             # the config itself is never open for writing
}
HJ=/Library/LaunchDaemons/org.xpssmc.hibtest.plist
optvals() {   # set1 <config.plist> <old note>: the options this EFI has, as xps-set.sh hands them to the pane. The third field is what the
	# running system was started with: the old note's value when that is from an earlier start, else what the old note says it was
	local c="$1" b ob k v ch r m w wm="" card=""
	b=$(sysctl -n kern.bootsessionuuid 2>/dev/null); ob=$(sed -n 's/^boot //p' "$2" 2>/dev/null)
	echo "boot $b"; echo "inst $(sha "$X/install-xps-efi.command")"
	[ ! -d "$X/kexts/release" ] || echo "kexts $(cd "$X/kexts" && find release debug -type f -exec stat -f '%z %N' {} + | LC_ALL=C sort | shasum -a 256 | cut -c1-16)"    # EFI-2
	m=$($PB -c "Print :NVRAM:Add:$G:xpssmc-config" "$c" 2>/dev/null)
	{   grep -A2 '<key>layout-id</key>' "$c" | grep -q 'YwAAAA==' && v=on || v=off; echo "bass $v on=On|off=Off"
		v="$MP/EFI/OC/Kexts/VoodooI2CHID.kext/Contents/Info.plist"
		[ ! -f "$v" ] || { [ "$(plutil -extract "IOKitPersonalities.VoodooI2CHIDDevice Touchscreen HID Event Driver.IOPropertyMatch.Transport" raw -o - "$v" 2>/dev/null)" = I2C ] \
			&& v=native || v=voodoo; echo "touch $v voodoo=With Gestures|native=Basic Touch"; }
		case "$m" in *" stage 0 "*) v=off ;; *" stage 4 "*) v=on ;; *) v=test ;; esac; echo "tb $v on=On|off=Off"
		v=; ch=; for w in performance:Maximum_Performance balanced:Balanced battery:Battery_Saver; do
			k="$X/kexts/cpu/${w%%:*}/Info.plist"; [ -f "$k" ] || continue; ch="$ch|${w%%:*}=$(echo "${w#*:}" | tr _ ' ')"
			for k in "$k" "${k%.plist}-real.plist"; do    # batpct1: the same profile with the real battery percentage
				[ -f "$k" ] && [ "$(sha "$k")" = "$(sha "$MP/EFI/OC/Kexts/CPUFriendDataProvider.kext/Contents/Info.plist")" ] && v=${w%%:*}; done; done
		[ -z "$v" ] || echo "cpu $v ${ch#|}"
		echo "gfx ${m##* } rec=Recommended|rpsoff=Render Control Off|rc6off=Render Standby Off"
		[ ! -d "$X/kexts/music" ] || { [ -n "$MUL" ] && v=on || v=off; echo "music $v on=On|off=Off"; }    # music1
		[ ! -d "$X/kexts/nvme" ] || { [ -n "$NVL" ] && v=own || v=standard; echo "ssd $v own=Improved|standard=Standard"; }    # ssd2
		for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$c" 2>/dev/null); do case $w in wifi=*) card=${w#wifi=} ;; wlmode=*) wm=${w#wlmode=} ;; esac; done
		[ "$card" != auto ] || card=$(/bin/bash "$X/xps-devopt.sh" detect 2>/dev/null | cut -f3)
		ch=; for w in $(awk -F'\t' -v c="$card" '$1 == c { print $7 }' "$X/CARDS.tsv" 2>/dev/null | tr , ' '); do case "$w:$card" in
			standard:*) ch="$ch|standard=Standard" ;; airdrop:*) ch="$ch|airdrop=With AirDrop" ;;
			eric:ax*) ;; eric:*) ch="$ch|eric=Experimental" ;;
			brcm:*) ch="$ch|brcm=Broadcom" ;; brcmtb:*) ch="$ch|brcmtb=Broadcom (Test)" ;; esac; done
		[ -z "$ch" ] || [ -z "$wm" ] || echo "wifi $wm ${ch#|}"
	} | while read -r k v ch; do
		r=$(awk -F'\t' -v k="$k" -v f="$([ -n "$b" ] && [ "$b" = "$ob" ] && echo 4 || echo 3)" '$1 == "opt" && $2 == k { print $f }' "$2" 2>/dev/null)
		printf 'opt\t%s\t%s\t%s\t%s\n' "$k" "$v" "${r:-?}" "$ch"
	done
}
optrec() {   # optrec1: what the laptop's own EFI has now, so the app opens on it after a start from the rescue USB too
	local d="/Library/Application Support/XPSSMC" c="$MP/EFI/OC/config.plist" t
	sudo find "$MP/EFI" -type f -name '._*' -delete 2>/dev/null    # defs1: macOS 13 and later put these beside every file on FAT32
	onxps && [ ! -L "$d" ] && sudo mkdir -p "$d" && t=$(mktemp /tmp/xpsopt.XXXXXX) || return 0
	{ $PB -c "Print :NVRAM:Add:$G:xpssmc-config" "$c" 2>/dev/null || echo; $PB -c "Print :NVRAM:Add:$G:boot-args" "$c" 2>/dev/null || echo
	  $PB -c "Print :NVRAM:Add:$G:xps-devices" "$c" 2>/dev/null || echo; grep -A2 '<key>layout-id</key>' "$c" | grep -q 'YwAAAA==' && echo 99 || echo 16
	  [ "${XPSSMC_DEFS:-}" != 1223 ] && ! grep -q '^defaults 1223' "$d/efi-options.txt" 2>/dev/null || echo "defaults 1223"    # defs1: the app picked them once
	  [ -z "$WXDEF" ] && ! grep -q '^wxdefaults 1223' "$d/efi-options.txt" 2>/dev/null || echo "wxdefaults 1223"    # EFI-3: a run without the app did
	  [ -z "${BADEF:-}" ] && ! grep -q '^bassdefault 1231' "$d/efi-options.txt" 2>/dev/null || echo "bassdefault 1231"    # bass2: fuller bass was offered
	  [ -z "$BPDEF" ] && ! grep -q '^bpdefault 1230' "$d/efi-options.txt" 2>/dev/null || echo "bpdefault 1230"    # batdef1: the real battery percentage came on once, or was chosen
	  [ -z "$EPDEF" ] && ! grep -q '^eppdefault 1230' "$d/efi-options.txt" 2>/dev/null || echo "eppdefault 1230"    # eppdef1: the same for IntelSpeedShiftEPP
	  [ -z "$EPOFF" ] && ! grep '^eppoff 1231' "$d/efi-options.txt" >/dev/null 2>&1 || echo "eppoff 1231"    # eppoff1: IntelSpeedShiftEPP went off once, or was chosen
	  [ -z "$RCDEF" ] && ! grep -q '^rc6default 1230' "$d/efi-options.txt" 2>/dev/null || echo "rc6default 1230"    # rc6fix1: the same for XPSRC6Fix
	  [ -z "$BWDEF" ] && ! grep -q '^btwdefault 1231' "$d/efi-options.txt" 2>/dev/null || echo "btwdefault 1231"    # def31: the same for IntelBTWakeFix
	  [ -z "$CADEF" ] && ! grep -q '^casdefault 1231' "$d/efi-options.txt" 2>/dev/null || echo "casdefault 1231"    # def31: the same for CASyncXPS
	  if [ -n "$WXSEEN" ]; then echo "wxseen $WXSEEN"; else grep '^wxseen ' "$d/efi-options.txt" 2>/dev/null | head -n 1; fi    # def31c: the Wi-Fi rows this laptop has been offered
	  { [ "$MODE" = restore ] || [ "${XPSSMC_SDBOOT:-}" = keep ]; } && ! grep -q '^wxtest 1224' "$d/efi-options.txt" 2>/dev/null || echo "wxtest 1224"; } > "$t"    # bu
	# set1: not after Put Back (that EFI may come from another build) and not before the new defaults were picked once
	[ "$MODE" = restore ] || ! grep -q '^defaults 1223' "$t" || optvals "$c" "$d/efi-options.txt" >> "$t"
	aovals "$c" >> "$t"                            # addons1: also after Put Back, it is read from the EFI itself
	sudo cp "$t" "$d/efi-options.new" && sudo chown root:wheel "$d/efi-options.new" && sudo chmod 644 "$d/efi-options.new" \
		&& sudo mv -f "$d/efi-options.new" "$d/efi-options.txt" && echo "  options noted for the next install"
	rm -f "$t"
}
hibput() {   # hibput <script in Extras/hibernate> <target> <mode>: in place in one step and checked
	sudo rm -f "$2.new" && sudo cp -X "$X/hibernate/$1" "$2.new" && sudo chown root:wheel "$2.new" && sudo chmod "$3" "$2.new" \
		&& sudo mv -f "$2.new" "$2" && cmp -s "$X/hibernate/$1" "$2"
}
hibfiles() {   # both scripts, never through a linked folder
	local d="/Library/Application Support/XPSSMC"
	[ ! -L "$d" ] && sudo mkdir -p "$d" && sudo chown root:wheel "$d" && sudo chmod 755 "$d" \
		&& hibput xps-hibtest.sh "$d/xps-hibtest.sh" 755 && hibput hibmode.sh "$d/hibmode.sh" 755
}
hibjob() { hibfiles && hibput org.xpssmc.hibtest.plist "$HJ" 644; }   # plus the start-up job that keeps plain sleep
hibhas() {   # hibhas <config.plist>: hibernation options in it, or it cannot be read
	[ -f "$1" ] || return 1
	! $PB -c "Print :NVRAM:Add" "$1" >/dev/null 2>&1 || $PB -c "Print :NVRAM:Add:E09B9297-7928-4440-9AAB-D1F8536FBF0A:hbfx-ahbm" "$1" >/dev/null 2>&1 \
		|| $PB -c "Print :NVRAM:Add:$G:boot-args" "$1" 2>/dev/null | grep -q -e hbfx-ahbm -e -xpssmc-hib
}
HX=; hibexit() {   # what still has to be tidied up when the script stops, run by its EXIT trap
	trap '' HUP INT TERM PIPE                      # rvw3 (X2-1): a second Ctrl-C or a closed window doesn't stop the tidying up
	local f=$HX n=0; HX=; [ -n "$f" ] || return 0
	while [ $n -lt 60 ] && pgrep -P $$ >/dev/null 2>&1; do sleep 1; n=$((n + 1)); done    # a copy that was running ends first
	$f
}
hibundo() {   # Put Back failed and the earlier EFI is back: the job goes again if it was not there and that EFI does not need it
	[ -n "$HJN" ] && [ -z "$NOEFI" ] && cmp -s "$B/OC/config.plist" "$MP/EFI/OC/config.plist" && ! hibhas "$B/OC/config.plist" && sudo rm -f "$HJ"
}
hibback() {   # Put Back: the saved EFI still has the options and nothing would guard them, or its config is damaged
	trap '' HUP INT TERM PIPE                      # rvw3
	echo "Hibernation could not be switched off in the saved EFI."
	[ -z "$NOEFI" ] || echo "Do not restart from the EFI that is on the partition now."
	if type rbk >/dev/null 2>&1; then rbk "The saved EFI was not kept."; fi
	if putoc "$B"; then echo "The EFI is as it was before (also saved in $B)."
	else echo "It could not be undone either. Before restarting, put back another saved EFI."; fi
	exit 1
}
o=                                                 # the rescue stick's old EFI folder, when there is one
stickend() {   # the rescue stick was not finished: nothing half made stays on it, its old EFI comes back unless that has the options
	diskutil info "$VS" 2>/dev/null | grep -q "File System Personality" || {    # rvw1: pulled out: nothing under /Volumes is touched
		echo "The stick was removed.${o:+ The EFI it had before may now be named $(basename "$o").}"; return 0; }
	rm -rf "$V"
	[ -n "$o" ] && [ -d "$o" ] || return 0
	if ! hibhas "$o/OC/config.plist" && [ ! -e "$VS/EFI" ] && mv "$o" "$VS/EFI"; then echo "The EFI that was on the stick before is back."
	else echo "The stick's old EFI stays in $(basename "$o"), not in use."; fi
}
stickold() { VS=$V; V="$VS/EFI-new"; stickend; }    # stopped while the old EFI was being renamed; $V is still the stick then
tbon() {   # rvw1 <config.plist>: true when a Thunderbolt test is still on in it (only what the config has is looked at)
	local i=0 v
	while v=$($PB -c "Print :ACPI:Add:$i:Path" "$1" 2>/dev/null); do
		case "$v" in SSDT-TBDBG.aml|SSDT-TBHP.aml|SSDT-TBNAT.aml) [ "$($PB -c "Print :ACPI:Add:$i:Enabled" "$1" 2>/dev/null)" = false ] || return 0 ;; esac
		i=$((i + 1))
	done
	i=0
	while $PB -c "Print :ACPI:Patch:$i" "$1" >/dev/null 2>&1; do
		v=$($PB -c "Print :ACPI:Patch:$i:Comment" "$1" 2>/dev/null)
		case "$v" in "$TBHP_COMMENT"*) [ "$($PB -c "Print :ACPI:Patch:$i:Enabled" "$1" 2>/dev/null)" = false ] || return 0 ;; esac
		i=$((i + 1))
	done
	i=0
	while v=$($PB -c "Print :Kernel:Block:$i:Identifier" "$1" 2>/dev/null); do
		[ "$v" != com.apple.driver.AppleThunderboltNHI ] || [ "$($PB -c "Print :Kernel:Block:$i:Enabled" "$1" 2>/dev/null)" = true ] || return 0
		i=$((i + 1))
	done
	$PB -c "Print :NVRAM:Add:$G:boot-args" "$1" 2>/dev/null | grep -q -e -xpssmc-tbtest
}
OCV=1.0.9-81e1206          # oc81: Dortania 14 Dec (OpenCanopy SD card icons, OpenHfsPlus and memory map fixes)
OCV_OLD=1.0.9-ebea824      # the 8 Nov build: recognised and replaced by the same build of $OCV
DBGARGS="debug=0x100 -dbgenhiolog -dbgenhdbg -liludbgall"   # text1: -v is XPSSMC_BOOTTEXT's

# ---- where the new files are (the unzipped EFI-XPS9550-READY: Extras/ next to EFI/)
X=""
for c in "." ".." "../Extras"; do
	[ -d "$c/kexts/release/XPSSMC.kext" ] && X="$(cd "$c" && pwd)" && break
done
[ -n "$X" ] || { echo "Couldn't find the drivers next to this script. Open Install XPS EFI from the Extras folder of the EFI-XPS9550-READY disk image or unzipped folder instead."; exit 1; }
OCD="$X/opencore/$OCV"
OCO="$X/opencore/$OCV_OLD"

MODE="$1"
GUI="${XPSSMC_GUI:-0}"
SUMMARY=""
sum() { SUMMARY="$SUMMARY- $*
"; }
say() { [ "$GUI" = 1 ] || echo "$@"; }
prog() { [ -n "$XPSSMC_PROGRESS" ] && echo "P $1 $2" >> "$XPSSMC_PROGRESS"; return 0; }
if [ "$GUI" = 1 ]; then              # the details go to a log; the app shows the plan / result lines (fd 3)
	ILOG=/tmp/xpssmc-install.log                   # last1: as root, only a plain file of root's own is written to
	if [ "$(id -u)" = 0 ]; then
		{ [ ! -L "$ILOG" ] && [ -f "$ILOG" ] && [ -O "$ILOG" ] && [ "$(stat -f %l "$ILOG" 2>/dev/null)" = 1 ]; } \
			|| { rm -f "$ILOG"; (set -C; umask 022; : > "$ILOG"); } 2>/dev/null || ILOG=$(mktemp /tmp/xpssmc-install.XXXXXX) || exit 1
	fi
	exec 3>&1 >>"$ILOG" 2>&1
	echo "==== $(date) $*"
	echo "  options: Thunderbolt stage ${XPSSMC_TBSTAGE:-?}, CPU ${XPSSMC_CPU:-?}, hibernation ${XPSSMC_HIBER:-not set}, graphics ${XPSSMC_IGPU:-keep}"
	echo "  picks: $(env | grep '^XPSSMC_' | grep -v -E '^XPSSMC_(OWNER|USER|HOME|BACKUP_DIR|RESCUE_FROM|PROGRESS|INSTALLER_APP|PKG|LOG_DEST)=|/' | sort | tr '\n' ' ')"    # log1
	# 2.8.3: /tmp is emptied at restart - a copy for Collect Logs
	WM=                                            # rvw9: set when this run mounted the EFI partition for xps-set.sh
	trap 'hibexit; [ -z "$WM" ] || sudo diskutil unmount "$ESP" >/dev/null 2>&1; mkdir -p /Library/Logs/XPSSMC 2>/dev/null && tail -n 6000 "$ILOG" > /Library/Logs/XPSSMC/xpssmc-install.log 2>/dev/null' EXIT
else
	exec 3>&1
	trap hibexit EXIT                              # hib12
fi
if [ -z "$MODE" ] && [ "$GUI" = 1 ]; then MODE=keep; fi
if [ -z "$MODE" ]; then
	echo "How should the laptop start?"
	echo "  1  Normal: quiet and fast, for everyday use"
	echo "  2  Troubleshooting: detailed logs and the hardware dump in the picker"
	echo "  3  As it starts now"
	printf "Type 1, 2 or 3, or press Return for 3: "; read -r a
	MODE=keep
	[ "$a" = 1 ] && MODE=release
	[ "$a" = 2 ] && MODE=debug
fi
case "$MODE" in release|debug|keep|restore|rescue) ;; *) echo "mode must be release, debug, keep, restore or rescue"; exit 1 ;; esac
# lp2 (legacypatch contract v2 s8.1): a root-patched system keeps its setup; the XPS has no root-patch config
if [ "$MODE" != restore ] && [ "$MODE" != rescue ] && [ -f /System/Library/CoreServices/OpenCore-Legacy-Patcher.plist ]; then
	echo "This system has root patches. Revert them in Settings… › Patches first, or keep the root-patch setup."
	exit 1
fi
KV=release; [ "$MODE" = debug ] && KV=debug
NEWK="$X/kexts/$KV"
# flav2 (25 Dec 2026): every driver of ours comes as a release build (no log line in it) and a debug build. Troubleshooting takes
# the debug ones; the card reader's flood of DInfo lines (tens of thousands a minute) now needs the boot-arg -rtsxdbg as well.
RKV=$KV; [ "${XPSSMC_RTSX_DEBUG:-0}" = 1 ] && RKV=debug
fk() { [ "$KV" = debug ] && [ -d "$1/debug/$2.kext" ] && echo "$1/debug/$2.kext" || echo "$1/$2.kext"; }    # <folder> <kext>: the build for this install
RK="$X/kexts/$RKV"
# addons1 (30 Dec 2026; owner, 27 Dec
#): three drivers by other authors as test add-ons, each off until it is picked (Advanced, Add-ons…):
#   IntelSpeedShiftEPP 2.0.0  XPSSMC_EPP    rewrites the processor's energy preference by power source (MSR 0x774, 0x1B0)
#   IntelBTUnified 1.3.3      XPSSMC_BTU    one Bluetooth driver for IntelBluetoothFirmware + IntelBTPatcher + BlueToolFixup
#   IOAudioHDA 2.0.1 XPS 2    XPSSMC_IOHDA  a sound driver of its own for AppleALC + SimpleHDA; iohda1: our build of 2.0.1
#                                           with this laptop's headset microphone, type and buttons (helper 1.9 uses it)
# An add-on that is on stands in for drivers that are on now. What it pushed aside is noted in that entry's Comment:
# "(add-on <id> off)" = the entry was on; "(add-on <id> max=<MaxKernel>)" = it ran up to there and now ends below the add-on's
# first macOS. The note sits before the picker's " [opt ...]" tag, which has to stay last. Every run first puts all of it back
# (aounpark), works on the EFI as it is without add-ons, and switches over again for the ones that stay on (aopark).
AOK="$X/kexts/addons"
aoidx() { local i=0 b; while b=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$1" 2>/dev/null); do    # <config> <BundlePath>
	[ "$b" = "$2" ] && { echo $i; return 0; }; i=$((i + 1)); done; return 1; }
aoon() { local i; i=$(aoidx "$1" "$2") && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$1" 2>/dev/null)" = true ]; }
aonote() {   # <config> <index> <note, or nothing to take it off>
	local c t=""; c=$($PB -c "Print :Kernel:Add:$2:Comment" "$1" 2>/dev/null)
	case "$c" in *" [opt "*"]") t=" [opt ${c##* \[opt }"; c=${c% \[opt *} ;; "[opt "*"]") t=" $c"; c="" ;; esac
	case "$c" in *" (add-on "*")") c=${c% (add-on *} ;; "(add-on "*")") c="" ;; esac
	c="$c${3:+ (add-on $3)}$t"; plutil -replace "Kernel.Add.$2.Comment" -string "${c# }" "$1"; }
aopark() {   # <config> <id> <the add-on's first Darwin> <BundlePath pattern>...: the enabled entries it stands in for
	local c="$1" t="$2" n="$3" i=0 b p lo hi hm; shift 3
	while b=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$c" 2>/dev/null); do
		for p in "$@"; do
			case "$b" in $p) ;; *) continue ;; esac
			[ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$c" 2>/dev/null)" = true ] || break
			lo=$($PB -c "Print :Kernel:Add:$i:MinKernel" "$c" 2>/dev/null); hi=$($PB -c "Print :Kernel:Add:$i:MaxKernel" "$c" 2>/dev/null)
			lo=${lo%%.*}; case "$lo" in ""|*[!0-9]*) lo=0 ;; esac
			hm=${hi%%.*}; case "$hm" in ""|*[!0-9]*) hm=99 ;; esac
			if [ "$lo" -ge "$n" ]; then
				plutil -replace "Kernel.Add.$i.Enabled" -bool false "$c" && aonote "$c" $i "$t off" || return 1
			elif [ "$hm" -ge "$n" ]; then
				plutil -replace "Kernel.Add.$i.MaxKernel" -string "$((n - 1)).99.99" "$c" && aonote "$c" $i "$t max=${hi:--}" || return 1
			fi
			break
		done
		i=$((i + 1))
	done; return 0; }
aounpark() {   # <config> <id>: everything aopark changed for it, back as it was
	local i=0 m
	while m=$($PB -c "Print :Kernel:Add:$i:Comment" "$1" 2>/dev/null) || $PB -c "Print :Kernel:Add:$i" "$1" >/dev/null 2>&1; do
		case "$m" in
			*"(add-on $2 off)"*) plutil -replace "Kernel.Add.$i.Enabled" -bool true "$1" && aonote "$1" $i "" || return 1 ;;
			*"(add-on $2 max="*")"*) m=${m##*"(add-on $2 max="}; m=${m%%")"*}; [ "$m" != - ] || m=""
				plutil -replace "Kernel.Add.$i.MaxKernel" -string "$m" "$1" && aonote "$1" $i "" || return 1 ;;
		esac
		i=$((i + 1))
	done; return 0; }
aooffall() {   # <config>: all three off and nothing pushed aside (the rescue USB starts without add-ons)
	local k i a o=""
	aounpark "$1" btu && aounpark "$1" iohda || return 1
	for k in IntelSpeedShiftEPP IntelBTUnified IOAudioHDA IntelBTWakeFix XPSRC6Fix XPSTBWake; do
		aoon "$1" "$k.kext" || continue
		i=$(aoidx "$1" "$k.kext") && plutil -replace "Kernel.Add.$i.Enabled" -bool false "$1" && ! aoon "$1" "$k.kext" || return 1
		echo "  rescue: $k.kext off"
	done
	k="${1%/*}/Kexts/CPUFriendDataProvider.kext/Contents/Info.plist"    # batpct1: the battery percentage as on a MacBook
	for a in "$X"/kexts/cpu/*/Info-real.plist; do
		[ -f "$a" ] && [ -f "$k" ] && [ "$(sha "$a")" = "$(sha "$k")" ] || continue
		cp -X "${a%-real.plist}.plist" "$k" && [ "$(sha "${a%-real.plist}.plist")" = "$(sha "$k")" ] || return 1
		echo "  rescue: battery percentage as on a MacBook"; break
	done
	a=$($PB -c "Print :NVRAM:Add:$G:boot-args" "$1" 2>/dev/null) || return 0
	for k in $a; do case "$k" in -ibtupatchoff|-ibtnoreenum|issepp_ac_p=*|issepp_bat_p=*) ;; *) o="$o $k" ;; esac; done
	[ "${o# }" = "$a" ] || plutil -replace "NVRAM.Add.$G.boot-args" -string "${o# }" "$1"; }
aovals() {   # <config>: what the EFI has, for the app's Add-ons sheet
	local k c r=off
	for k in epp:IntelSpeedShiftEPP btu:IntelBTUnified iohda:IOAudioHDA btw:IntelBTWakeFix rc6:XPSRC6Fix tbw:XPSTBWake; do
		aoon "$1" "${k#*:}.kext" && printf 'addon\t%s\ton\n' "${k%%:*}" || printf 'addon\t%s\toff\n' "${k%%:*}"; done
	k="${1%/*}/Kexts/CPUFriendDataProvider.kext/Contents/Info.plist"    # batpct1
	for c in "$X"/kexts/cpu/*/Info-real.plist; do [ -f "$c" ] && [ -f "$k" ] && [ "$(sha "$c")" = "$(sha "$k")" ] && r=on; done
	printf 'addon\tbatpct\t%s\n' "$r"
	r=off; grep -q '<string>XPSUnlock.efi</string>' "$1" 2>/dev/null && r=on    # uv2: Install XPS EFI's Restart window asks this
	printf 'driver\tunlock\t%s\n' "$r"; }

# set1: one program at a time changes the EFI (this script from the app, from the pane's xps-set.sh or in Terminal). The file holds the
# process id, so a lock left by a stopped run doesn't count. xps-hibtest.sh looks at it before a test.
ELOCK=/var/run/org.xpssmc.efi
efibusy() { local p; p=$(cat "$ELOCK" 2>/dev/null); case "$p" in ""|*[!0-9]*|$$) return 1 ;; esac; ps -p "$p" -o command= 2>/dev/null | grep -q install-xps-efi; }
if [ "${XPSSMC_PLAN_ONLY:-0}" != 1 ]; then
	if ! efibusy && [ "$(id -u)" = 0 ]; then rm -f "$ELOCK"; (set -C; echo $$ > "$ELOCK") 2>/dev/null; sleep 1; fi
	efibusy && { echo "Another program is changing the EFI. Nothing was changed. Try again when it has finished." >&3; exit 7; }
fi
# rvw8: the test looks at ELOCK before and after it leaves this file, so one of the two always sees the other. From an earlier start it doesn't count
hibtesting() { local s; s=$(sysctl -n kern.bootsessionuuid 2>/dev/null); [ -n "$s" ] && [ "$(awk '{ print $1; exit }' /var/db/org.xpssmc.hibtest 2>/dev/null)" = "$s" ]; }
if [ "${XPSSMC_PLAN_ONLY:-0}" != 1 ] && [ "$MODE" != rescue ] && hibtesting; then
	echo "A hibernation test is running. Nothing was changed. Try again when it has finished." >&3; exit 7
fi

# ---- the EFI partition
prog 5 "Finding this laptop's EFI partition…"
ESPS=""
PS=$(diskutil info / 2>/dev/null | awk -F': *' '/APFS Physical Store/ {print $2; exit}')
[ -n "$PS" ] && WD=$(diskutil info "$PS" 2>/dev/null | awk -F': *' '/Part of Whole/ {print $2; exit}') && \
	ESPS=$(diskutil list "$WD" 2>/dev/null | awk '/EFI EFI/ {print $NF; exit}')
[ -n "$ESPS" ] || ESPS=$(diskutil list internal physical 2>/dev/null | awk '/EFI EFI/ {print $NF}')
RF=; [ "$MODE" = rescue ] && [ -n "$XPSSMC_RESCUE_FROM" ] && RF=1    # rvw1: a rescue USB from a saved EFI needs no EFI partition
if [ "$(echo "$ESPS" | grep -c .)" -ne 1 ] && [ -n "$RF" ]; then ESP=
elif [ "$(echo "$ESPS" | grep -c .)" -ne 1 ]; then
	[ "$GUI" = 1 ] && { echo "Couldn't tell which EFI partition to use (found: ${ESPS:-none}). Nothing was changed. Send the logs (Collect Logs) so the right one can be picked."; exit 2; }
	echo "EFI partitions on internal disks: ${ESPS:-none}"
	printf "Type the EFI partition to use (for example disk0s1), or press Return to stop: "; read -r ESP
	[ -n "$ESP" ] || { echo "Stopped. Nothing was changed."; exit 0; }
else
	ESP="$ESPS"
fi
[ -n "$ESP" ] || [ -n "$RF" ] || exit 1
prog 12 "Opening the EFI partition…"
MP=; [ -z "$ESP" ] || MP=$(diskutil info "$ESP" 2>/dev/null | awk -F': *' '/Mount Point/ {print $2}')
[ "$MP" != "Not applicable (no file system)" ] || MP=
if [ -z "$MP" ] && [ -z "$RF" ]; then
	sudo diskutil mount "$ESP" >/dev/null || { echo "Couldn't open the EFI partition $ESP. Nothing was changed."; exit 1; }
	WM=$XPSSMC_UNMOUNT
	MP=$(diskutil info "$ESP" | awk -F': *' '/Mount Point/ {print $2}')
fi
CFG="$MP/EFI/OC/config.plist"; [ -n "$MP" ] || CFG=
whole() {   # rescue2: a saved EFI with everything it needs to start, and no links in it
	[ -d "$1" ] && [ ! -L "$1" ] && [ -z "$(find "$1" -type l | head -n 1)" ] && [ -s "$1/OC/config.plist" ] \
		&& [ -s "$1/OC/OpenCore.efi" ] && [ -s "$1/BOOT/BOOTx64.efi" ] && ls "$1/OC/Kexts" 2>/dev/null | grep -q kext
}
NOEFI=; [ -f "$CFG" ] || NOEFI=1                   # rescue1: Put Back and a rescue USB from a saved EFI are for just this case
[ -z "$NOEFI" ] || [ "$MODE" = restore ] || { [ "$MODE" = rescue ] && [ -n "$XPSSMC_RESCUE_FROM" ]; } \
	|| { echo "There is no OpenCore EFI on $ESP (no EFI/OC/config.plist). Nothing was changed."; exit 1; }
say "EFI partition ${ESP:-not found}${MP:+ at $MP}, mode: $MODE"
BK="${XPSSMC_BACKUP_DIR:-$HOME/XPSSMC-EFI-backups}"
bkok() {   # aside1 v3 (review): the backup folder must be a real folder (not a link) owned by this user or root
	local par own; par=$(dirname "$BK"); own="${XPSSMC_OWNER:-$(id -un)}"
	if [ ! -e "$BK" ]; then
		if [ -L "$par" ] || [ ! -d "$par" ]; then echo "The folder $par is missing or a link, so no backup is written there."; return 1; fi
		case "$(stat -f %Su "$par" 2>/dev/null)" in root|"$own") ;; *) echo "The folder $par belongs to someone else, so no backup is written there."; return 1 ;; esac
		if [ "$(id -u)" = 0 ] && [ -n "$XPSSMC_OWNER" ]; then sudo -u "$XPSSMC_OWNER" mkdir "$BK"; else mkdir "$BK"; fi || return 1
	fi
	[ -L "$BK" ] && { echo "The backup folder $BK is a link, so nothing is written there."; return 1; }
	[ -d "$BK" ] || return 1
	case "$(stat -f %Su "$BK" 2>/dev/null)" in root|"$own") return 0 ;; esac
	echo "The backup folder $BK belongs to someone else, so nothing is written there."; return 1
}

# ---- rescue USB: the EFI on the partition now (or a saved one, rescue1), everyday state, onto a FAT32 USB stick
if [ "$MODE" = rescue ]; then
	SRC="$MP/EFI"; SRCN="the EFI on this laptop now"
	if [ -n "$XPSSMC_RESCUE_FROM" ]; then
		SRC="$BK/$XPSSMC_RESCUE_FROM"; SRCN="the EFI saved as $XPSSMC_RESCUE_FROM"
		case "$XPSSMC_RESCUE_FROM" in */*) SRC= ;; EFI-*) ;; *) SRC= ;; esac
		[ -n "$SRC" ] && [ -d "$BK" ] && bkok && whole "$SRC" && plutil -lint "$SRC/OC/config.plist" >/dev/null \
			|| { echo "The saved EFI $XPSSMC_RESCUE_FROM is not complete, so nothing was written. Pick another one."; exit 1; }
	else whole "$SRC" || { echo "The EFI on this laptop is not complete, so nothing was written. Make the rescue USB from a saved EFI instead."; exit 1; }
	fi
	V="${2:-$XPSSMC_RESCUE}"
	fs=$(diskutil info "$V" 2>/dev/null | awk -F': *' '/File System Personality/ {print $2; exit}')
	loc=$(diskutil info "$V" 2>/dev/null | awk -F': *' '/Device Location|Removable Media/ {print $2}' | tr '\n' ' ')
	case "$loc" in *External*|*Removable*) ;; *) echo "$V is not an external / removable disk - nothing written."; exit 1 ;; esac
	vd=$(diskutil info "$V" 2>/dev/null | awk -F': *' '/Device Identifier/ {print $2; exit}'); vn=$(basename "$V"); RE=
	case "$fs" in *FAT*|*MS-DOS*) ;; *)            # rescue3: a macOS installer stick ("Install macOS Tahoe", 26 Dec): the EFI goes on its EFI partition
		w=$(diskutil info "$V" 2>/dev/null | awk -F': *' '/Part of Whole/ {print $2; exit}')
		[ -z "$w" ] || RE=$(diskutil list "$w" 2>/dev/null | awk '$2 == "EFI" {print $NF; exit}')
		case "$RE" in "${w}s"[0-9]*) ;; *) echo "$vn has no place for an EFI, so nothing was written. Pick a stick formatted MS-DOS (FAT32), or an installer stick made with USB Installer Maker."; exit 1 ;; esac
		vd=$RE; vn="$vn (its EFI partition; the rest of the stick stays as it is)" ;;
	esac
	if { [ -n "$MP" ] && [ "$V" -ef "$MP" ]; } || { [ -n "$vd" ] && echo $ESP $ESPS | tr ' ' '\n' | grep -qx "$vd"; }; then
		echo "That is this Mac's own EFI partition, not a USB stick. Nothing was written."; exit 1; fi
	sum "Rescue USB: $SRCN, Thunderbolt, hibernation and the window animation fix off, onto $vn"
	if [ "${XPSSMC_PLAN_ONLY:-0}" = 1 ]; then printf "%s" "$SUMMARY" >&3; exit 0; fi
	if [ -n "$RE" ]; then                          # rescue3
		sudo diskutil mount "$RE" >/dev/null 2>&1; V=$(diskutil info "$RE" 2>/dev/null | awk -F': *' '/Mount Point/ {print $2; exit}')
		case "$V:$(diskutil info "$RE" 2>/dev/null | awk -F': *' '/File System Personality/ {print $2; exit}')" in /*FAT*|/*MS-DOS*) ;; *)
			echo "The stick's EFI partition ($RE) did not open. Nothing was written."; exit 1 ;; esac
		w=$(du -sk "$SRC" | awk '{print $1}'); fs=$(df -k "$V" | awk 'NR == 2 {print $4}')
		[ "${fs:-0}" -gt $((w + 4096)) ] || { diskutil unmount "$RE" >/dev/null 2>&1
			echo "The stick's EFI partition has $((${fs:-0} / 1024)) MB free and $((w / 1024 + 4)) MB is needed. Nothing was written. Use another stick."; exit 1; }
	fi
	prog 30 "Copying the EFI onto the USB stick…"
	if [ -d "$V/EFI" ]; then
		HX=stickold                                # hib12
		o="$V/EFI-old-$(date +%Y%m%d-%H%M%S)"; mv "$V/EFI" "$o" || { echo "Couldn't rename the EFI folder already on the stick, so nothing was written."; exit 1; }
		echo "Kept the stick's old EFI folder as $(basename "$o")"
	fi
	VS=$V; V="$VS/EFI-new"; HX=stickend            # hib12: made in EFI-new, which starts nothing; it becomes EFI at the end
	rm -rf "$V"; mkdir "$V" || { echo "Couldn't write to the stick."; exit 1; }
	echo "Copying $SRCN"
	cp -RX "$SRC" "$V/EFI" && sync && diff -rq -x '._*' -x .DS_Store "$SRC" "$V/EFI" >/dev/null \
		|| { echo "RESCUE COPY FAILED: the EFI could not be copied onto the stick in full. Make it again, or use another stick."; exit 1; }    # -X: no ._ files on the FAT32 stick
	rm -f "$V/EFI/.xpssmc-disk"                  # rvw2: only for a backup
	RC="$V/EFI/OC/config.plist"
	prog 70 "Setting the stick to everyday startup…"
	i=0
	while v=$($PB -c "Print :ACPI:Add:$i:Path" "$RC" 2>/dev/null); do
		case "$v" in SSDT-TBDBG.aml|SSDT-TBHP.aml|SSDT-TBNAT.aml) plutil -replace "ACPI.Add.$i.Enabled" -bool false "$RC" && echo "  rescue: $v off" ;; esac
		i=$((i + 1))
	done
	i=0
	while $PB -c "Print :ACPI:Patch:$i" "$RC" >/dev/null 2>&1; do
		case "$($PB -c "Print :ACPI:Patch:$i:Comment" "$RC" 2>/dev/null)" in "$TBHP_COMMENT"*)
			plutil -replace "ACPI.Patch.$i.Enabled" -bool false "$RC" && echo "  rescue: RP15.PXSX._DSM rename $i off" ;; esac
		i=$((i + 1))
	done
	i=0
	while v=$($PB -c "Print :Kernel:Block:$i:Identifier" "$RC" 2>/dev/null); do
		[ "$v" = com.apple.driver.AppleThunderboltNHI ] && plutil -replace "Kernel.Block.$i.Enabled" -bool true "$RC" && echo "  rescue: AppleThunderboltNHI blocked"
		i=$((i + 1))
	done
	aooffall "$RC" || { echo "The add-ons could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }    # addons1
	i=0                                            # casync3, music1: nothing on the stick changes how macOS draws or plays
	while v=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$RC" 2>/dev/null); do
		case "$v" in CASyncXPS.kext|CASyncFix.kext|SharedCacheWire.kext|XPSMusicFix.kext|NVMeFixXPS.kext)
			plutil -replace "Kernel.Add.$i.Enabled" -bool false "$RC" && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$RC" 2>/dev/null)" = false ] \
				|| { echo "${v%.kext} could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }
			echo "  rescue: $v off" ;;
		NVMeFix.kext)                              # ssd2: the stick uses NVMeFix 1.1.4 on every macOS
			[ "$($PB -c "Print :Kernel:Add:$i:MaxKernel" "$RC" 2>/dev/null)" != 21.99.99 ] || { plutil -replace "Kernel.Add.$i.MaxKernel" -string "" "$RC" \
				&& [ -z "$($PB -c "Print :Kernel:Add:$i:MaxKernel" "$RC" 2>/dev/null)" ] && echo "  rescue: standard SSD driver"; } \
				|| { echo "The standard SSD driver could not be set on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; } ;; esac
		i=$((i + 1))
	done
	# airdrop3: the stick starts with the Standard Wi-Fi driver, no extras: the AirDrop drivers load in Safe Mode too
	aon() { local j=0 b; while b=$($PB -c "Print :Kernel:Add:$j:BundlePath" "$RC" 2>/dev/null); do
			case "$b" in BTLEAdvFixup*|ForbiddenItlwm*) [ "$($PB -c "Print :Kernel:Add:$j:Enabled" "$RC" 2>/dev/null)" = true ] && return 0 ;; esac
			j=$((j + 1)); done
		case " $($PB -c "Print :NVRAM:Add:$G:boot-args" "$RC" 2>/dev/null) " in *" -btleadv "*|*" -btleadvlocalkeys "*|*" -btleadvirklist "*) return 0 ;; esac; return 1; }    # rvw2: not -btleadvoff
	eon() { $PB -c "Print :NVRAM:Add:$G:xps-devices" "$RC" 2>/dev/null | grep -q 'wlmode=eric'; }    # rvw2: nor the Experimental driver
	if aon || eon; then
		/bin/bash "$X/xps-devopt.sh" apply "$RC" "wlmode=standard wx=none"; [ $? = 0 ] && ! aon && ! eon \
			|| { echo "The AirDrop or Experimental driver could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }
		i=0                                        # a driver that is on needs its kext on the stick; without one it stays off
		while v=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$RC" 2>/dev/null); do
			case "$v" in */*) ;; *) if [ ! -d "$V/EFI/OC/Kexts/$v" ] && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$RC" 2>/dev/null)" = true ]; then
				if [ -d "$X/kexts/wifi6/$v" ]; then cp -RX "$X/kexts/wifi6/$v" "$V/EFI/OC/Kexts/" && diff -rq -x '._*' "$X/kexts/wifi6/$v" "$V/EFI/OC/Kexts/$v" >/dev/null \
					|| { echo "RESCUE COPY FAILED: $v could not be copied onto the stick. Make it again, or use another stick."; exit 1; }
				else plutil -replace "Kernel.Add.$i.Enabled" -bool false "$RC" || { echo "$v could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }
					echo "  rescue: $v is not there, so it is off"; fi; fi ;; esac
			i=$((i + 1))
		done
		echo "  rescue: AirDrop and Experimental drivers off, Standard Wi-Fi driver on"
	fi
	if RBA=$($PB -c "Print :NVRAM:Add:$G:boot-args" "$RC" 2>/dev/null); then case "$RBA" in *-xpssmc-tbtest*)    # rvw2: only when it was read
		plutil -replace "NVRAM.Add.$G.boot-args" -string "$(echo "$RBA" | sed 's/ *-xpssmc-tbtest//g')" "$RC" ;; esac; fi
	i=0; tro=1                                  # trim1, ssd1: the clean-up entry off on the stick
	while v=$($PB -c "Print :Kernel:Patch:$i:Comment" "$RC" 2>/dev/null) || $PB -c "Print :Kernel:Patch:$i" "$RC" >/dev/null 2>&1; do
		[ "$v" = 'XPSSMC: no SSD clean-up at start (rescue USB does it)' ] && { plutil -replace "Kernel.Patch.$i.Enabled" -bool false "$RC" 2>/dev/null || tro=0; }
		i=$((i + 1))
	done
	plutil -replace Kernel.Quirks.SetApfsTrimTimeout -integer -1 "$RC" 2>/dev/null || tro=0
	[ $tro = 1 ] && echo "  rescue: SSD clean-up at the start on" 		|| { echo "The SSD clean-up could not be switched on on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }
	i=0                                            # autodump1: a rescue USB starts at once, without a dump
	while v=$($PB -c "Print :UEFI:Drivers:$i:Path" "$RC" 2>/dev/null); do
		[ "$v" != LaptopDumpXPS.efi ] || plutil -replace "UEFI.Drivers.$i.Enabled" -bool false "$RC" || { echo "The hardware dump could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }
		[ "$v" != XPSUnlock.efi ] || plutil -replace "UEFI.Drivers.$i.Enabled" -bool false "$RC" || { echo "The undervolt's start-up driver could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }    # uv2
		i=$((i + 1))
	done
	hibclean "$RC"; [ $? != 2 ] || { echo "Hibernation could not be switched off on the stick, so it is not a rescue USB. Make it again, or use another stick."; exit 1; }    # hib12
	plutil -replace "NVRAM.Add.$G.xpssmc-config" -string "rescue USB $(date '+%Y-%m-%d %H:%M')" "$RC" 2>/dev/null
	find "$V/EFI" -type f -name '._*' -delete 2>/dev/null    # defs1
	sync
	plutil -lint "$RC" >/dev/null && ! tbon "$RC" && ! hibhas "$RC" && whole "$V/EFI" && echo "  verified: the stick has the same files and a valid config.plist" \
		|| { echo "VERIFY FAILED: the settings on the stick could not be changed. Make it again, or use another stick."; exit 1; }
	[ ! -e "$VS/EFI" ] && mv "$V/EFI" "$VS/EFI" || { echo "The new EFI could not be put in its place on the stick. Make it again, or use another stick."; exit 1; }
	HX=; rm -rf "$V"; sync
	diskutil info "$VS" >/dev/null 2>&1 && whole "$VS/EFI" || { echo "The stick was removed too early, so it is not a rescue USB. Make it again."; exit 1; }    # rvw2
	[ -z "$RE" ] || diskutil unmount "$RE" >/dev/null 2>&1    # rescue3: hidden again, as it was
	prog 100 "Rescue USB ready."
	echo "Rescue USB ready: at the Dell logo press F12 and pick the USB stick's UEFI entry. It holds this laptop's serial numbers, so don't share it." >&3
	exit 0
fi

# rvw2 (bk4): each backup has the partition's UUID in .xpssmc-disk. Those without one are from before this and count as the internal
# disk's, so an install to a stick never pushes out the laptop's own.
ESPID=$([ -z "$ESP" ] || diskutil info "$ESP" 2>/dev/null | awk -F': *' '/Partition UUID/ {print $2; exit}' | tr -cd '0-9A-Fa-f-')
ESPIN=$([ -z "$ESP" ] || diskutil info "$ESP" 2>/dev/null | grep -cE '^ *(Device Location: *Internal|Internal: *Yes)')
bklab() { rm -f "$B/.xpssmc-disk"; [ -z "$ESPID" ] || echo "$ESPID" > "$B/.xpssmc-disk"; return 0; }
bkl() {   # this partition's backups, newest first; dated before 2025 or later than now = the clock was wrong
	local o d y now; now=$(date +%Y%m%d%H%M%S)
	for o in "$BK"/EFI-2[0-9]*; do
		y=${o##*/EFI-}; [ -d "$o" ] && [ "${y:0:4}" -ge 2025 ] 2>/dev/null || continue
		[ "${y:0:8}${y:9:6}" -le "$now" ] 2>/dev/null || continue    # rvw3 (X2-2)
		d=$(cat "$o/.xpssmc-disk" 2>/dev/null)
		if [ -n "$d" ]; then [ "$d" = "$ESPID" ]; else [ "${ESPIN:-0}" != 0 ]; fi && echo "$o"
	done | sort -r
}
# rvw3 (KA-1): put a saved EFI back file by file, so a power cut at any moment leaves an EFI that starts: first everything new or
# changed, then OpenCore.efi, then config.plist, and what the saved EFI doesn't have goes last. The order is the E6230 installer's (put1).
putf() {   # putf <saved EFI> <file in it> [over]: the new file is complete before the old one goes; "over" writes over it when there is no room for both
	[ ! -f "$MP/EFI/$2.part" ] || sudo rm -f "$MP/EFI/$2.part"    # from a power cut
	cmp -s "$1/$2" "$MP/EFI/$2" && { [ -z "$3" ] || putname "$2"; } && return 0    # rvw5: spelled otherwise = written again, so it is never away
	if sudo cp -X "$1/$2" "$MP/EFI/$2.part" && cmp -s "$1/$2" "$MP/EFI/$2.part" && sudo mv -f "$MP/EFI/$2.part" "$MP/EFI/$2"; then return 0; fi
	sudo rm -f "$MP/EFI/$2.part"; [ -n "$3" ] && sudo cp -X "$1/$2" "$MP/EFI/$2"
}
putname() { ls -a "$MP/EFI/${1%/*}" | grep -qxF -- "${1##*/}"; }    # is it there with exactly this spelling
putcase() {   # rvw4 (R3-1): FAT finds foo.kext as Foo.kext too, diff does not: the name on the partition gets the saved EFI's spelling
	[ ! -e "$MP/EFI/$1" ] || putname "$1" \
		|| { sudo rm -rf "$MP/EFI/$1.part" && sudo mv -f "$MP/EFI/$1" "$MP/EFI/$1.part" && sudo mv -f "$MP/EFI/$1.part" "$MP/EFI/$1"; } </dev/null
}
putnames() {   # rvw5: all of OC, before anything is copied or cleared. Not BOOT: nothing there needs it, and BOOTx64.efi is never away
	local p f
	find "$1/OC" -mindepth 1 | while IFS= read -r p; do
		f=${p#"$1/"}
		case "$f" in OC/OpenCore.efi|OC/config.plist|*/._*|*.part) continue ;; esac
		putcase "$f" || exit 1
	done
}
putnew() {   # putnew <saved EFI> [over]: all its files but the two that go last
	local p f
	find "$1/OC" "$1/BOOT" -mindepth 1 2>/dev/null | while IFS= read -r p; do
		f=${p#"$1/"}
		case "$f" in OC/OpenCore.efi|OC/config.plist|*/._*|*.part) continue ;; esac    # no ._ files on the partition
		if [ -d "$p" ]; then [ -d "$MP/EFI/$f" ] || { sudo rm -f "$MP/EFI/$f" && sudo mkdir -p "$MP/EFI/$f"; } || exit 1
		else { [ ! -d "$MP/EFI/$f" ] || sudo rm -rf "$MP/EFI/$f"; } && putf "$1" "$f" "$2" || exit 1; fi </dev/null
	done
}
putdrop() {   # putdrop <saved EFI>: what is in EFI/OC now and not in it
	local p f
	find "$MP/EFI/OC" -mindepth 1 | while IFS= read -r p; do
		f=${p#"$MP/EFI/"}
		if [ -d "$p" ]; then [ -d "$1/$f" ] || sudo rm -rf "$p" || exit 1
		elif [ -e "$p" ]; then [ -f "$1/$f" ] && [ "${f%.part}" = "$f" ] || sudo rm -f "$p" || exit 1; fi </dev/null
	done
}
putoc() {   # putoc <saved EFI>
	local s="$1" d="$MP/EFI"
	sudo mkdir -p "$d/OC" "$d/BOOT" || return 1
	putnames "$s" || return 1
	putnew "$s" || { putdrop "$s" && putnew "$s" over; } || return 1    # no room for both: what isn't in the saved EFI goes first
	putf "$s" OC/OpenCore.efi over && putcase OC/OpenCore.efi && putf "$s" OC/config.plist over && putcase OC/config.plist \
		&& putdrop "$s" || return 1
	sync
	diff -rq -x '._*' -x .DS_Store -x '*.part' "$s/OC" "$d/OC" >/dev/null || return 1
	[ ! -f "$s/BOOT/BOOTx64.efi" ] || cmp -s "$s/BOOT/BOOTx64.efi" "$d/BOOT/BOOTx64.efi"
}
bkdrop() { rm -rf "$B"; }                          # rvw3 (X2-3): this run's own copy was not finished
prune3() {   # esp2 (owner 17 Dec): only 3 EFI backups stay
	local n=4 ks all    # airdrop3: and the newest one without the AirDrop driver, as a way back
	all=$(bkl | while IFS= read -r o; do whole "$o" && plutil -lint "$o/OC/config.plist" >/dev/null 2>&1 && echo "1$o" || echo "2$o"; done)
	all=$(echo "$all" | sed -n 's/^1//p'; echo "$all" | sed -n 's/^2//p')    # rvw3 (X2-3): the complete ones first, then the others
	ks=$(echo "$all" | while IFS= read -r o; do
		whole "$o" && plutil -lint "$o/OC/config.plist" >/dev/null 2>&1 && $PB -c "Print :Kernel:Add:0:BundlePath" "$o/OC/config.plist" >/dev/null 2>&1 \
			&& ! $PB -c "Print :NVRAM:Add:$G:xps-devices" "$o/OC/config.plist" 2>/dev/null | grep -q 'wlmode=airdrop' && { echo "$o"; break; }; done)    # rvw2: the record; a Standard config names AirDrop in its comments
	[ -z "$ks" ] || echo "$all" | head -n 3 | grep -qxF -- "$ks" || n=3   # last1: it is one of the 3
	echo "$all" | tail -n +$n | while IFS= read -r o; do
		[ -n "$o" ] || continue
		[ "$o" -ef "${RB:-/}" ] && continue        # rescue2: never the one just put back
		[ "$o" -ef "${B:-/}" ] && continue         # rvw3 (X2-2): nor the one just made
		[ "$o" = "$ks" ] && continue
		echo "Removing the old EFI backup $(basename "$o") (3 are kept)"; rm -rf "$o"; done; return 0; }
casold() {   # rvw8 (OR-1): casold <EFI folder> [off]: a CASyncXPS before 1.0.4 that is on (1.0.2 is the likely cause of the 23 Dec hang).
	local c="$1/OC/config.plist" i=0 p v t    # prints its version; with off it is switched off too. 1 = none, 2 = could not be
	while p=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$c" 2>/dev/null); do
		if [ "$p" = CASyncXPS.kext ] && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$c" 2>/dev/null)" = true ]; then
			v=$($PB -c "Print :CFBundleShortVersionString" "$1/OC/Kexts/$p/Contents/Info.plist" 2>/dev/null)
			awk -v v="$v" 'BEGIN { split(v, a, "."); exit !(a[1] * 10000 + a[2] * 100 + a[3] < 10004) }' && break
		fi
		i=$((i + 1)); done
	[ "$p" = CASyncXPS.kext ] || return 1
	echo "${v:-without a version}"; [ "$2" = off ] || return 0
	t=$(mktemp /tmp/xpscas.XXXXXX) && cp "$c" "$t" && plutil -replace "Kernel.Add.$i.Enabled" -bool false "$t" && plutil -lint "$t" >/dev/null \
		&& [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$t" 2>/dev/null)" = false ] && sudo cp "$t" "$c.cas" && cmp -s "$t" "$c.cas" \
		&& sudo mv -f "$c.cas" "$c" && cmp -s "$t" "$c" && { rm -f "$t"; sync; return 0; }
	sudo rm -f "$c.cas" "$t"; return 2
}
# ---- restore a backup (EFI/OC and EFI/BOOT only)
if [ "$MODE" = restore ]; then
	RB="${2:-$XPSSMC_RESTORE}"
	whole "$RB" && plutil -lint "$RB/OC/config.plist" >/dev/null || { echo "The saved EFI $(basename "$RB") is not complete, so nothing was changed. Pick another one."; exit 1; }
	need=$(du -sk "$RB/OC" | cut -f1); have=$(df -k "$MP" | awk 'NR == 2 {print $4}'); old=$(du -sk "$MP/EFI/OC" 2>/dev/null | cut -f1)
	[ $((${have:-0} + ${old:-0})) -gt $((${need:-0} + 4096)) ] \
		|| { echo "The EFI partition is too full for this saved EFI (it needs $((${need:-0} / 1024 + 4)) MB), so nothing was changed."; exit 1; }
	sum "Put back the EFI saved on $(basename "$RB" | sed 's/^EFI-//')"
	sum "The EFI on the partition now is saved first, too"
	CASV=$(casold "$RB") && sum "Its window animation driver (CASyncXPS $CASV) is switched off: that version can stop the laptop while it starts"
	if [ "${XPSSMC_PLAN_ONLY:-0}" = 1 ]; then printf "%s" "$SUMMARY" >&3; exit 0; fi
	if [ "${XPSSMC_YES:-0}" != 1 ]; then printf "Put the saved EFI %s back on %s? The EFI there now is saved first. Type y to go ahead, or press Return to stop: " "$(basename "$RB")" "$ESP"; read -r a; [ "$a" = y ] || [ "$a" = Y ] || { echo "Stopped. Nothing was changed."; exit 0; }; fi
	B="$BK/EFI-$(date +%Y%m%d-%H%M%S)-before-restore"
	if ! whole "$MP/EFI"; then                     # not named EFI-..., so it can't push a good backup out of the newest 3
		NOEFI=1; B="$BK/damaged-EFI-$(date +%Y%m%d-%H%M%S)"
		sudo mkdir -p "$MP/EFI/BOOT" || { echo "Couldn't write to the EFI partition. Nothing was changed."; exit 1; }
	fi
	prog 30 "Saving the EFI that is there now…"
	bkok && mkdir -m 700 "$B" && HX=bkdrop || { echo "Couldn't make a folder for a copy of the EFI in $BK, so nothing was changed."; exit 1; }
	if cp -R "$MP/EFI/." "$B/"; then bklab; echo "Saved the current EFI to $B"
	elif [ -n "$NOEFI" ]; then echo "The damaged EFI could not be fully saved. What could be read is in $B."
	else echo "Couldn't save a copy of the EFI first, so nothing was changed: it couldn't be read, or there is no space in your home folder."; exit 1; fi
	HX=                                            # rvw3
	prog 65 "Putting the saved EFI back…"
	echo "Replacing EFI/OC (and EFI/BOOT) with $RB"
	HJN=; [ -e "$HJ" ] || HJN=1                    # hib12: the start-up job is in place before the saved EFI's options are
	if onxps && hibhas "$RB/OC/config.plist"; then HX=hibundo; hibjob || echo "  hibernation test job: COPY FAILED"; fi
	[ -n "$XPSSMC_OWNER" ] && { chown -h "$XPSSMC_OWNER" "$BK"; chown -R "$XPSSMC_OWNER" "$B"; } 2>/dev/null   # aside1 v3: only the new backup
	rbk() {   # rescue2: a failed Put Back leaves the EFI that was there, not half of one
		trap '' HUP INT TERM PIPE                  # rvw3 (X2-1)
		HX=hibundo
		echo "$1"
		[ -z "$NOEFI" ] || { echo "The EFI on the partition was already damaged. Before restarting, put back another saved EFI or make a rescue USB."; exit 1; }
		if putoc "$B"; then                        # rvw3
			echo "The EFI is as it was before (also saved in $B)."
		else echo "It could not be undone either. Before restarting, make a rescue USB from a saved EFI."; fi
		exit 1
	}
	rbstop() { ( rbk "Stopped before the saved EFI was in place." ); hibundo; }    # rvw2: closed, Ctrl-C or shut down half way
	HX=rbstop
	putoc "$RB" || rbk "RESTORE FAILED"            # rvw3
	sync
	diff -rq -x '._*' -x .DS_Store -x '*.part' "$RB/OC" "$MP/EFI/OC" >/dev/null && cmp -s "$RB/BOOT/BOOTx64.efi" "$MP/EFI/BOOT/BOOTx64.efi" \
		&& echo "  verified: OpenCore, config.plist and kexts are the saved ones ($(ls "$MP/EFI/OC/Kexts" | grep -c kext) kexts)" \
		|| rbk "VERIFY FAILED"
	HIBP=
	hibclean "$MP/EFI/OC/config.plist"           # hib12
	case $? in
	0) echo "  hibernation taken out of the saved config"; echo "Hibernation is off with the saved EFI. Install the current EFI to switch it on again." >&3 ;;
	2) cmp -s "$RB/OC/config.plist" "$MP/EFI/OC/config.plist" && onxps && hibjob || hibback
		HJ=""; HIBP=0; echo "Note: hibernation could not be switched off in this EFI. Install the current EFI with Hibernation off." >&3 ;;
	esac                                         # 2: the start-up job is in place and keeps plain sleep
	CASV=$(casold "$MP/EFI" off)                 # rvw8 (OR-1)
	case $? in
	0) echo "The window animation driver in that EFI (CASyncXPS $CASV) is switched off: that version can stop the laptop while it starts." >&3 ;;
	2) rbk "The old window animation driver in the saved EFI could not be switched off." ;;
	esac
	HX=hibundo                                   # rvw9: only now, a stop before this puts the earlier EFI back
	[ ! -f "$HJ" ] || { sudo launchctl bootout system/org.xpssmc.hibtest 2>/dev/null; sudo rm -f "$HJ"; }; HX=
	onxps && sudo /bin/bash "$X/hibernate/xps-hibtest.sh" installed $HIBP 2>&1 | sed 's/^/  /'    # hib13: another EFI, so plain sleep until the restart
	prog 100 "Saved EFI put back."
	prune3
	optrec
	echo "Restored. The EFI from before the restore is in $B." >&3
	exit 0
fi

sha() { [ -f "$1" ] && shasum -a 256 "$1" | cut -c1-16 || echo "none"; }
build_of() {   # DEBUG / RELEASE / other, for one OpenCore file (path relative to EFI/)
	local f="$1" s
	s=$(sha "$MP/EFI/$f")
	[ "$s" = none ] && { echo none; return; }
	[ "$s" = "$(sha "$OCD/DEBUG/$f")" ] && { echo DEBUG; return; }
	[ "$s" = "$(sha "$OCD/RELEASE/$f")" ] && { echo RELEASE; return; }
	[ "$s" = "$(sha "$OCO/DEBUG/$f")" ] && { echo OLD-DEBUG; return; }      # oc81
	[ "$s" = "$(sha "$OCO/RELEASE/$f")" ] && { echo OLD-RELEASE; return; }
	echo other
}
prog 22 "Reading the EFI that is there now…"
NOWB=$(build_of OC/OpenCore.efi)
say "OpenCore on the partition now: $NOWB ($OCV build if DEBUG / RELEASE)"

T=$(mktemp -d /tmp/xpssmc.XXXXXX)
cp "$CFG" "$T/config.plist"
C="$T/config.plist"
idx() {   # index of the Kernel:Add entry with this BundlePath, or nothing
	local i=0 b
	while b=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$C" 2>/dev/null); do
		[ "$b" = "$1" ] && { echo $i; return; }
		i=$((i + 1))
	done
}
count() { local i=0; while $PB -c "Print :Kernel:Add:$i" "$C" >/dev/null 2>&1; do i=$((i + 1)); done; echo $i; }
aidx() {   # index of the ACPI:Add entry with this Path, or nothing
	local i=0 b
	while b=$($PB -c "Print :ACPI:Add:$i:Path" "$C" 2>/dev/null); do
		[ "$b" = "$1" ] && { echo $i; return; }
		i=$((i + 1))
	done
}
acount() { local i=0; while $PB -c "Print :ACPI:Add:$i" "$C" >/dev/null 2>&1; do i=$((i + 1)); done; echo $i; }
pcount() { local i=0; while $PB -c "Print :ACPI:Patch:$i" "$C" >/dev/null 2>&1; do i=$((i + 1)); done; echo $i; }
TBHP_XML() {   # $1 true|false. 1.3.6: no Base (OpenCore: "failed to find base \_SB.PCI0.RP15.PXSX._DSM" - that _DSM sits in
	# a Scope of its own); the 15 bytes "RP15PXSX" + Method (PkgLength 0x1346) + "_DSM" occur once in this DSDT
	echo '<dict><key>Base</key><string></string><key>BaseSkip</key><integer>0</integer><key>Comment</key><string>XPSSMC: RP15.PXSX._DSM to XDSM (for SSDT-TBHP, Thunderbolt test stage 2+; DSDT bytes RP15PXSX + Method + _DSM)</string><key>Count</key><integer>1</integer><key>Enabled</key><'"$1"'/><key>Find</key><data>UlAxNVBYU1gURhNfRFNN</data><key>Limit</key><integer>0</integer><key>Mask</key><data></data><key>OemTableId</key><data></data><key>Replace</key><data>UlAxNVBYU1gURhNYRFNN</data><key>ReplaceMask</key><data></data><key>Skip</key><integer>0</integer><key>TableLength</key><integer>0</integer><key>TableSignature</key><data>RFNEVA==</data></dict>'
}
# 2.8.1 (20:15 log): after "OS up" Dell's _E42 calls itself; that second run creates _E42's OperationRegion SPRT again,
# so ACPICA stops both runs (AE_ALREADY_EXISTS) and the plug event is lost. The 10 bytes LEqual DPTF One _E42 occur
# once in this DSDT; the call goes to SSDT-TFGF's \_GPE.XE42 (the same second pass, its own region).
E42_XML() {
	echo '<dict><key>Base</key><string></string><key>BaseSkip</key><integer>0</integer><key>Comment</key><string>XPSSMC: _E42 re-run to XE42 (SSDT-TFGF; DSDT bytes LEqual DPTF One _E42 - the re-run made both runs fail, AE_ALREADY_EXISTS)</string><key>Count</key><integer>1</integer><key>Enabled</key><'"$1"'/><key>Find</key><data>k0RQVEYBX0U0Mg==</data><key>Limit</key><integer>0</integer><key>Mask</key><data></data><key>OemTableId</key><data></data><key>Replace</key><data>k0RQVEYBWEU0Mg==</data><key>ReplaceMask</key><data></data><key>Skip</key><integer>0</integer><key>TableLength</key><integer>0</integer><key>TableSignature</key><data>RFNEVA==</data></dict>'
}
# 2.8.1: Dell's SSDT "IdeTable" needs \_SB.PCI0.SAT1, which this DSDT does not have: it never loads (an ACPI error
# every boot). Dropped before macOS sees it.
IDE_XML='<dict><key>All</key><false/><key>Comment</key><string>XPSSMC: drop Dell IdeTable (needs SAT1, which this DSDT does not have - it never loads)</string><key>Enabled</key><true/><key>OemTableId</key><data>SWRlVGFibGU=</data><key>TableLength</key><integer>0</integer><key>TableSignature</key><data>U1NEVA==</data></dict>'
didx() {   # index of the ACPI:Delete entry whose Comment starts with this, or nothing
	local i=0 v
	while $PB -c "Print :ACPI:Delete:$i" "$C" >/dev/null 2>&1; do
		v=$($PB -c "Print :ACPI:Delete:$i:Comment" "$C" 2>/dev/null)
		case "$v" in "$1"*) echo $i; return ;; esac
		i=$((i + 1))
	done
}
dcount() { local i=0; while $PB -c "Print :ACPI:Delete:$i" "$C" >/dev/null 2>&1; do i=$((i + 1)); done; echo $i; }
fail() { echo "$* - nothing written"; exit 1; }
# addons1: first everything the test add-ons pushed aside goes back, so all that follows sees the EFI as it is without them
AOE=off; AOB=off; AOH=off; AOW=off
aoon "$C" IntelSpeedShiftEPP.kext && AOE=on; aoon "$C" IntelBTUnified.kext && AOB=on; aoon "$C" IOAudioHDA.kext && AOH=on
aoon "$C" IntelBTWakeFix.kext && AOW=on        # btw1
AOR=off; aoon "$C" XPSRC6Fix.kext && AOR=on; AORW=$AOR    # rc6fix1
AOT=off; aoon "$C" XPSTBWake.kext && AOT=on; AOTW=$AOT    # tbwake1
AOEW=$AOE; AOBW=$AOB; AOHW=$AOH; AOWW=$AOW; AOWB=$AOW    # as the EFI had them
aounpark "$C" btu && aounpark "$C" iohda || fail "could not put back what a test add-on had switched over"
for a in "EPP:${XPSSMC_EPP:-keep}" "BTU:${XPSSMC_BTU:-keep}" "IOHDA:${XPSSMC_IOHDA:-keep}" "BTW:${XPSSMC_BTW:-keep}" "RC6:${XPSSMC_RC6:-keep}" "TBW:${XPSSMC_TBW:-keep}"; do case "${a#*:}" in on|off|keep) ;;
	*) fail "XPSSMC_${a%%:*}: ${a#*:} is not one of on, off, keep" ;; esac; done
[ "${XPSSMC_EPP:-keep}" = keep ] || AOE=$XPSSMC_EPP
[ "${XPSSMC_BTU:-keep}" = keep ] || AOB=$XPSSMC_BTU
# btuoff1 (owner, 31 Dec 2026, card): IntelBTUnified is no longer offered. In all four log
# bundles with it on bluetoothd kept restarting (11 processes in 9 minutes after the install of 31 Dec 15:03) on the add-on's
# firmware of 2019. One that is on goes off at this install, and XPSSMC_BTU=on switches nothing on any more. Its code below
# stays for a later release of the add-on with newer firmware.
BTUGONE=""; [ "$AOB" != on ] || { BTUGONE=1; AOB=off; }
[ "${XPSSMC_IOHDA:-keep}" = keep ] || AOH=$XPSSMC_IOHDA
[ "${XPSSMC_BTW:-keep}" = keep ] || AOW=$XPSSMC_BTW
[ "${XPSSMC_RC6:-keep}" = keep ] || AOR=$XPSSMC_RC6
[ "${XPSSMC_TBW:-keep}" = keep ] || AOT=$XPSSMC_TBW

# ---- plan: kexts
if [ "$MODE" = keep ] && [ "$($PB -c 'Print :Misc:Debug:Target' "$C" 2>/dev/null || echo 0)" != 0 ]; then    # flav2: Keep keeps the debug builds too
	KV=debug; RKV=debug; NEWK="$X/kexts/$KV"; RK="$X/kexts/$RKV"
fi
echo
echo "== kexts (XPSSMC $KV, card reader driver $RKV)"
COPY=""
for k in RealtekCardReader RealtekCardReaderFriend XPSSMC; do
	src="$NEWK/$k.kext"
	[ "$k" = RealtekCardReaderFriend ] && src="$X/kexts/release/$k.kext"
	[ "$k" = RealtekCardReader ] && src="$RK/$k.kext"
	o=$(sha "$MP/EFI/OC/Kexts/$k.kext/Contents/MacOS/$k"); n=$(sha "$src/Contents/MacOS/$k")
	op=$(sha "$MP/EFI/OC/Kexts/$k.kext/Contents/Info.plist"); np=$(sha "$src/Contents/Info.plist")
	[ -n "$XPSSMC_FORCE" ] && [ "$k" != RealtekCardReaderFriend ] && o="$o-forced"
	if [ "$k" = RealtekCardReaderFriend ] && [ "$o" != none ]; then
		echo "  $k: keep the one on the partition"
	elif [ "$o" = "$n" ] && [ "$op" = "$np" ]; then
		echo "  $k: already this build ($n), nothing to copy"
		sum "$k: already this build"
	else
		echo "  $k: $o -> $n"; COPY="$COPY $k"
		[ "$o" = none ] && sum "$k: added" || sum "$k: updated$( [ "$k" = RealtekCardReader ] && echo " ($RKV build)")"
	fi
done

# ---- plan: VoodooPS2 (20 Nov 2026: the RELEASE build. The DEBUG build eats Left Alt + 0-9 - its "type an ADB code"
#      test feature - so with Alt as Command every Cmd + digit shortcut (Cmd + Shift + 3 / 4 / 5 screenshots) died)
PS2=""
PK=Contents/PlugIns/VoodooPS2Keyboard.kext/Contents/MacOS/VoodooPS2Keyboard
PSRC="$X/kexts/release/VoodooPS2Controller.kext"
PDST="$MP/EFI/OC/Kexts/VoodooPS2Controller.kext"
if [ -d "$PSRC" ] && [ -d "$PDST" ]; then
	o="$(sha "$PDST/Contents/MacOS/VoodooPS2Controller")/$(sha "$PDST/$PK")"
	n="$(sha "$PSRC/Contents/MacOS/VoodooPS2Controller")/$(sha "$PSRC/$PK")"
	dbg=""; grep -q genADB "$PDST/$PK" 2>/dev/null && dbg=" (DEBUG build now)"
	if [ "$o" = "$n" ]; then
		echo "  VoodooPS2Controller: already the RELEASE build ($n), nothing to copy"
		sum "VoodooPS2Controller: already the RELEASE build"
	else
		echo "  VoodooPS2Controller: $o$dbg -> $n (RELEASE)"; PS2=1
		sum "VoodooPS2Controller: RELEASE build$dbg - Cmd + digit shortcuts (screenshots) work again"
	fi
elif [ -d "$PSRC" ]; then
	echo "  VoodooPS2Controller: not on the partition - not added"
fi
# bt1: newer builds of kexts the EFI already has (BlueToolFixup 2.7.3 eea2846, NVMeFix 1.1.4); never added
TPU=""
TPV=release; [ "$KV" = debug ] && [ -d "$X/kexts/debug/BlueToolFixup.kext" ] && [ -d "$X/kexts/debug/NVMeFix.kext" ] && TPV=debug    # flav2
for k in BlueToolFixup NVMeFix; do   # inp1: the owner's VoodooInput/VoodooI2C/VoodooI2CHID builds are never replaced
	s="$X/kexts/$TPV/$k.kext"; d="$MP/EFI/OC/Kexts/$k.kext"
	[ -d "$s" ] && [ -d "$d" ] || continue
	o=$(sha "$d/Contents/MacOS/$k"); n=$(sha "$s/Contents/MacOS/$k")
	if [ "$o" = "$n" ]; then echo "  $k: already this build ($n)"
	else echo "  $k: $o -> $n"; TPU="$TPU $k"; sum "$k: updated"; fi
done

# vifix2 (owner's cards, 22 Dec): a VoodooInput build with one symbol entry added (IOHIDDevice::didTerminate panic on
#      macOS 26). Only that exact build, only the binary; the original stays beside it
VIF=""; VIS="$X/kexts/release/VoodooInput.kext/Contents/MacOS/VoodooInput"; VID="$MP/EFI/OC/Kexts/VoodooInput.kext/Contents/MacOS/VoodooInput"
if [ "$(sha "$VID")" = aa2a1c2978d77d5d ] && [ "$(sha "$VIS")" = 6725df2f82b44c7a ]; then
	VIF=1; echo "  VoodooInput: aa2a1c2978d77d5d -> 6725df2f82b44c7a"; sum "VoodooInput: fix for the crash when the touchscreen driver stops"
fi

# kx16: current acidanthera kexts the partition already has, in the flavour of this install (Debug = DEBUG; Release =
#      RELEASE; Keep = what the config's Misc > Debug > Target asks for); never added
KXV=$KV                                            # flav2: Keep is worked out above
KXU=""
for k in Lilu VirtualSMC SMCBatteryManager SMCProcessor SMCDellSensors SMCLightSensor WhateverGreen AppleALC BrightnessKeys \
	CPUFriend CryptexFixup DebugEnhancer HibernationFixup RTCMemoryFixup RestrictEvents; do
	s="$X/kexts/$KXV/$k.kext"; d="$MP/EFI/OC/Kexts/$k.kext"
	[ -d "$s" ] && [ -d "$d" ] || continue
	o=$(sha "$d/Contents/MacOS/$k"); n=$(sha "$s/Contents/MacOS/$k")
	if [ "$o" = "$n" ]; then echo "  $k: already this build ($n)"
	else echo "  $k: $o -> $n ($KXV)"; KXU="$KXU $k"; fi
done
[ -n "$KXU" ] && sum "Kexts updated to the current acidanthera releases ($KXV builds):$KXU"
# ---- plan: 2.8.1 CPU energy preference (XPSSMC_CPU=keep|performance|balanced|battery; default keep). The build made the
#      EFI's own CPUFriendDataProvider Info.plist with only its "epp" value changed (tools/cpu-epp.py); only copied
#      over a CPUFriendDataProvider that is one of those (the source or a profile), never over another one
CPUP=""
CSEL="${XPSSMC_CPU:-keep}"
CDST="$MP/EFI/OC/Kexts/CPUFriendDataProvider.kext/Contents/Info.plist"
CSRC="$X/kexts/cpu/$CSEL/Info.plist"
# batpct1 (30 Dec 2026): XPSSMC_BATPCT=on|off|keep. On = the same profile with PublishBatteryFactors off (Info-real.plist beside
# it, tools/cpu-epp.py), so macOS shows the battery's real charge instead of 20-95 % stretched to 20-100 %. known = the profile
# the partition has, BPN = whether that is the real-percentage one; CPT / BPT = what it will have after this run
BPW="${XPSSMC_BATPCT:-keep}"; case "$BPW" in on|off|keep) ;; *) fail "XPSSMC_BATPCT: $BPW is not one of on, off, keep" ;; esac
known=""; BPN=off; CPR=""
for c in "$X"/kexts/cpu/*/Info.plist "$X"/kexts/cpu/*/Info-real.plist; do
	[ -f "$c" ] && [ -f "$CDST" ] && [ "$(sha "$c")" = "$(sha "$CDST")" ] || continue
	known="$(basename "$(dirname "$c")")"; case "$c" in *-real.plist) BPN=on ;; *) BPN=off ;; esac
done
CPT=$known; BPT=$BPN
# batdef1 (30 Dec 2026, owner): on this
# laptop the real percentage comes on once by itself, in the first install that can do it. The mark "bpdefault 1230" in
# efi-options.txt (optrec) ends that, so Off under Add-ons stays off afterwards; an on or off given to this run sets the
# mark too. Never for a rescue USB or Put Back. Silent when this EFI or this copy can't have it: a later install tries again.
BPDEF=""
if [ "$MODE" != rescue ] && [ "$MODE" != restore ] && onxps \
	&& ! grep -q '^bpdefault 1230' "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null; then
	bpp=$known; [ "$CSEL" = keep ] || bpp=$CSEL
	if [ "$BPW" != keep ]; then BPDEF=1
	elif [ -n "$known" ] && [ -f "$CDST" ] && [ -f "$X/kexts/cpu/$bpp/Info-real.plist" ]; then
		BPDEF=auto; [ "$BPN" = on ] || BPW=on
	fi
fi
if [ "$CSEL" != keep ] || [ "$BPW" != keep ]; then
	cwhat="$(cat "$X/kexts/cpu/$CSEL/what.txt" 2>/dev/null)"
	if [ "$CSEL" != keep ] && [ ! -f "$CSRC" ]; then
		echo "  CPU energy preference: this build has no '$CSEL' profile - unchanged"
		[ "$BPW" = keep ] || sum "Battery percentage: not changed"
	elif [ ! -f "$CDST" ]; then
		echo "  CPU energy preference: no CPUFriendDataProvider.kext on the partition - unchanged"
		[ "$BPW" = keep ] || sum "Battery percentage: not changed (the EFI has no CPUFriendDataProvider)"
	elif [ -z "$known" ]; then
		echo "  CPU energy preference: the partition's CPUFriendDataProvider is not the one this build knows - unchanged"
		[ "$CSEL" = keep ] || sum "CPU energy preference: not changed (the EFI's CPUFriendDataProvider is another one)"
		[ "$BPW" = keep ] || sum "Battery percentage: not changed (the EFI's CPUFriendDataProvider is another one)"
	else
		[ "$CSEL" = keep ] || CPT=$CSEL
		[ "$BPW" = keep ] || BPT=$BPW
		if [ "$BPT" = on ] && [ ! -f "$X/kexts/cpu/$CPT/Info-real.plist" ]; then BPT=off
			sum "Real battery percentage: not switched on, it is not in this copy of the installer"; fi
		CSRC="$X/kexts/cpu/$CPT/Info.plist"; [ "$BPT" != on ] || { CSRC="$X/kexts/cpu/$CPT/Info-real.plist"; CPR=", real battery percentage"; }
		if [ "$CSEL" = keep ]; then :
		elif [ "$CPT" = "$known" ]; then
			echo "  CPU energy preference: already $CSEL ($cwhat)"
			sum "CPU energy preference: already $CSEL"
		else
			echo "  CPU energy preference: $known -> $CSEL ($cwhat)"
			sum "CPU energy preference: $CSEL - $cwhat"
		fi
		if [ "$BPT" = "$BPN" ]; then [ "$BPW" = keep ] || echo "  battery percentage: already $BPT (on = the real charge)"
		elif [ "$BPT" = on ] && [ "$BPDEF" = auto ]; then sum "Battery percentage: the real charge from the restart (100 % only when really full; until now it showed up to 5 points more). New default, switched on once. Not tried on this laptop yet: if the battery is missing from the menu bar afterwards, switch it off under Advanced, Add-ons. Off then stays off"
		elif [ "$BPT" = on ]; then sum "Battery percentage: the real charge from the restart (100 % only when really full; until now it showed up to 5 points more). Not tried on this laptop yet: if the battery is missing from the menu bar afterwards, switch this off again under Add-ons"
		else sum "Battery percentage: as on a MacBook again (20 to 95 % shown as 20 to 100 %)"; fi
		[ "$(sha "$CDST")" = "$(sha "$CSRC")" ] || CPUP=1
	fi
fi

# ---- plan: hib13 (owner, 23 Dec 2026: the test came back from the image): hibernation on by default, no daemon.
[ -f "$X/hibernate/hibmode.sh" ] && [ -f "$X/hibernate/xps-hibtest.sh" ] && [ -f "$X/hibernate/org.xpssmc.hibtest.plist" ] || fail "Extras/hibernate is missing from this package"
HIBT=0; HIBS=    # the switch to save: 1, 0, or empty = as it is
HIBW=${XPSSMC_HIBER:-1}; [ -n "$XPSSMC_HIBER" ] || [ ! -e /Library/Preferences/org.xpssmc.hibernate-off ] || HIBW=0    # not asked for: the switch stays
if [ "$HIBW" = 1 ] && ! onxps; then
	sum "Hibernation: off. It can only be switched on from the XPS itself, so it is left out"
elif [ "$HIBW" = 1 ]; then
	HIBT=1; HIBS=$XPSSMC_HIBER
	sum "Hibernation: on from the restart. On battery after 3 hours asleep, 1 hour under 50 %, 2 minutes under 20 %. Never on the adapter"
	# xps-hib15b: on without a test; only a failed one on this macOS release holds it
	h=$(grep "^build=$(sw_vers -buildVersion | sed 's/[A-Z].*//')[A-Z]" /Library/Preferences/org.hackintosh.hibernate-proof 2>/dev/null)
	case "$h" in *' delayed no'*) sum "  Hibernation failed last time, so the laptop only sleeps. Run Collect Logs so we can see why" ;; esac
else
	HIBS=$XPSSMC_HIBER; sum "Hibernation: off (sleep only)"
fi

# ---- plan: ACPI tables (Extras/acpi)
ACOPY=""
ATAB=""
for p in "$X"/acpi/*.aml; do
	[ -f "$p" ] || continue
	f=$(basename "$p"); ATAB="$ATAB $f"
	[ -z "$ACOPY$AHEAD" ] && echo "== ACPI" && AHEAD=1
	o=$(sha "$MP/EFI/OC/ACPI/$f"); n=$(sha "$p")
	if [ "$o" = "$n" ]; then
		echo "  $f: already this build ($n), nothing to copy"
		sum "$f: already this build"
	else
		echo "  $f: $o -> $n"; ACOPY="$ACOPY $f"
		[ "$f" = SSDT-PS2K.aml ] && sum "$f: the XPS 9550 keyboard map (keys do what is printed on them)" || sum "$f: updated"
	fi
done

# ---- plan: OpenCore tools (Extras/tools): XPSBios.efi (2.8.0)
TCOPY=""
for p in "$X"/tools/*.efi; do
	[ -f "$p" ] || continue
	f=$(basename "$p")
	[ -z "$TCOPY$THEAD" ] && echo "== OpenCore tools" && THEAD=1
	o=$(sha "$MP/EFI/OC/Tools/$f"); n=$(sha "$p")
	if [ "$o" = "$n" ]; then
		echo "  $f: already this build ($n), nothing to copy"
		sum "$f: already this build"
	else
		echo "  $f: $o -> $n"; TCOPY="$TCOPY $f"
		case "$f" in
			LaptopDump.efi) sum "$f: hardware dump for the start-up picker - reads every chip and firmware, writes files only" ;;
			*) sum "$f: BIOS settings tool - checks every offset against the firmware's own setup forms, backup before writes" ;;
		esac
	fi
done

# ---- plan: OpenCore files
OCCOPY=""; TB=""
if [ "$MODE" != keep ]; then TB=DEBUG; [ "$MODE" = release ] && TB=RELEASE
else case "$NOWB" in DEBUG|RELEASE|OLD-DEBUG|OLD-RELEASE)   # flav1: Keep = the flavour the config asks for, newest OpenCore
	TB=RELEASE; [ "$($PB -c "Print :Misc:Debug:Target" "$C" 2>/dev/null || echo 0)" != 0 ] && TB=DEBUG ;; esac
fi
if [ -n "$TB" ]; then
	echo "== OpenCore $OCV files -> $TB"
	for f in $(cd "$OCD/$TB" && find . -type f -name '*.efi' | sed 's|^\./||' | sort); do
		b=$(build_of "$f")
		if [ "$b" = "$TB" ]; then
			:
		elif [ "$b" = DEBUG ] || [ "$b" = RELEASE ] || [ "$b" = OLD-DEBUG ] || [ "$b" = OLD-RELEASE ]; then
			echo "  $f: $b -> $TB"; OCCOPY="$OCCOPY $f"
		elif [ "$b" = none ]; then
			:   # not used on this EFI: not added
		else
			echo "  $f: not an $OCV build - left alone"
		fi
	done
	[ -n "$OCCOPY" ] || echo "  already $TB"
	[ "$MODE" = keep ] && [ -n "$OCCOPY" ] && sum "OpenCore: $OCV $TB build (matches this config; SD card icons in the start-up picker)"
	if [ -n "$OCCOPY" ] && [ "$MODE" != keep ]; then
		[ "$TB" = DEBUG ] && sum "OpenCore: troubleshooting (DEBUG) build" || sum "OpenCore: normal (RELEASE) build"
	fi
fi

# ---- plan: config.plist
echo "== config.plist"
# oc81: OpenCore 81e1206 wants these two keys; "Disabled" and empty data are what it does without them
case "$($PB -c "Print :UEFI:AppleInput:SimpleTextInputEx" "$C" 2>/dev/null)" in
	Disabled|Enabled|Auto) ;;
	*) $PB -c "Delete :UEFI:AppleInput:SimpleTextInputEx" "$C" 2>/dev/null
	   $PB -c "Add :UEFI:AppleInput:SimpleTextInputEx string Disabled" "$C" && echo "  UEFI:AppleInput:SimpleTextInputEx -> Disabled" ;;
esac
$PB -c "Print :PlatformInfo:Generic:DeviceColors" "$C" >/dev/null 2>&1 \
	|| { $PB -c "Add :PlatformInfo:Generic:DeviceColors data" "$C" && echo "  PlatformInfo:Generic:DeviceColors added (empty = automatic)"; }
# pinfo1 (xps-1224z): with one of these two off or missing no macOS starts (Acer 5920G, 29 Dec). Only where OpenCore fills PlatformInfo itself.
if [ "$($PB -c "Print :PlatformInfo:Automatic" "$C" 2>/dev/null)" = true ]; then
	for k in UpdateDataHub UpdateSMBIOS; do
		[ "$($PB -c "Print :PlatformInfo:$k" "$C" 2>/dev/null)" = true ] && continue
		$PB -c "Delete :PlatformInfo:$k" "$C" 2>/dev/null
		$PB -c "Add :PlatformInfo:$k bool true" "$C" && { echo "  PlatformInfo:$k switched on"; sum "PlatformInfo: $k was off or missing and is on again (macOS does not start without it)"; }
	done
fi
for k in RealtekCardReader RealtekCardReaderFriend XPSSMC; do
	i=$(idx "$k.kext")
	if [ -n "$i" ]; then
		e=$($PB -c "Print :Kernel:Add:$i:Enabled" "$C")
		[ "$e" = true ] || echo "  Kernel:Add:$i $k.kext Enabled $e -> true"
		plutil -replace "Kernel.Add.$i.Enabled" -bool true "$C" || fail "could not enable $k.kext"
	else
		n=$(count)
		echo "  Kernel:Add:$n $k.kext added (enabled)"
		plutil -insert "Kernel.Add.$n" -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"$k.kext\",\"Comment\":\"XPSSMC\",\"Enabled\":true,\"ExecutablePath\":\"Contents/MacOS/$k\",\"MaxKernel\":\"\",\"MinKernel\":\"\",\"PlistPath\":\"Contents/Info.plist\"}" "$C" \
			|| fail "could not add $k.kext"
	fi
done
# 1.4.8: the SD reader's PCIe Max Payload Size. IOPCIFamily raises the RTS525A to 256 bytes (both ends can) but never
# writes RP02's own DevCtl (128 from the firmware), so every card read over 128 bytes is a Malformed TLP for RP02.
# pci-max-payload-size 0 (= 128 bytes) on RP02 and the reader: IOPCIFamily itself keeps 128, at boot and every rescan.
for dp in "PciRoot(0x0)/Pci(0x1C,0x1)" "PciRoot(0x0)/Pci(0x1C,0x1)/Pci(0x0,0x0)"; do
	k="DeviceProperties.Add.$dp"
	if ! plutil -extract "$k" xml1 -o /dev/null "$C" 2>/dev/null; then
		plutil -insert "$k" -json '{}' "$C" || fail "could not add DeviceProperties $dp"
	fi
	old=$(plutil -extract "$k.pci-max-payload-size" raw -o - "$C" 2>/dev/null)
	if [ "$old" != "AAAAAA==" ]; then
		echo "  DeviceProperties $dp pci-max-payload-size ${old:-not set} -> <00000000> (128 bytes)"
		sum "SD reader: PCIe Max Payload Size 128 bytes on $dp (DeviceProperties)"
	fi
	plutil -replace "$k.pci-max-payload-size" -data AAAAAA== "$C" || fail "could not set pci-max-payload-size on $dp"
	[ "$(plutil -extract "$k.pci-max-payload-size" raw -o - "$C" 2>/dev/null)" = "AAAAAA==" ] \
		|| fail "pci-max-payload-size on $dp did not read back"
done
# xps-cj1 (owner, 10 Dec 2026: perfect combo jack): AppleALC layout 16 = layout 28 plus the headset microphone (node
# 0x18 -> ADC 0x08); alc-verbs 1 lets the jack helper (Extras/combojack) switch the headset type through AppleALC.
HD=""
for k in "PciRoot(0x0)/Pci(0x1f,0x3)" "PciRoot(0x0)/Pci(0x1F,0x3)"; do
	plutil -extract "DeviceProperties.Add.$k" xml1 -o /dev/null "$C" 2>/dev/null && { HD="DeviceProperties.Add.$k"; break; }
done
if [ -z "$HD" ]; then
	HD="DeviceProperties.Add.PciRoot(0x0)/Pci(0x1F,0x3)"
	plutil -insert "$HD" -json '{}' "$C" || fail "could not add the sound device to DeviceProperties"
fi
# bass2 (owner, 31 Dec 2026): on by
# default. A laptop that is set up already gets it once; the mark "bassdefault 1231" in efi-options.txt (optrec) ends that, so
# Off stays off. Not in a quick change for another option, for a rescue USB or after Put Back.
BADEF=
LAY=EAAAAA==                                   # spkbass: 16, or 99 (YwAAAA==) for the speaker bass layout
case "${XPSSMC_SPKBASS:-}" in
	1) LAY=YwAAAA==; BADEF=1 ;;
	0) BADEF=1 ;;
	*) if [ "$(plutil -extract "$HD.layout-id" raw -o - "$C" 2>/dev/null)" = "YwAAAA==" ]; then LAY=YwAAAA==; BADEF=1
	   elif [ "$MODE" != rescue ] && [ "$MODE" != restore ] && [ "${XPSSMC_SDBOOT:-}" != keep ] && onxps \
			&& ! grep -q '^bassdefault 1231' "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null; then LAY=YwAAAA==; BADEF=auto; fi ;;
esac
for kv in "layout-id $LAY" "alc-verbs AQAAAA=="; do
	set -- $kv
	old=$(plutil -extract "$HD.$1" raw -o - "$C" 2>/dev/null)
	plutil -replace "$HD.$1" -data "$2" "$C" || fail "could not set $1 on the sound device"
	[ "$(plutil -extract "$HD.$1" raw -o - "$C" 2>/dev/null)" = "$2" ] || fail "$1 on the sound device did not read back"
	[ "$old" != "$2" ] && echo "  sound device $1 ${old:-not set} -> $2"
done
if [ "$LAY" = YwAAAA== ]; then
	sum "Sound: fuller bass on the built-in speakers (layout 99), headphone jack microphone and headset type switching (verbs on)"
	[ "$BADEF" != auto ] || sum "Fuller bass is now a default, switched on once. Off under Sound stays off"
else
	sum "Sound: fuller bass off, headphone jack microphone and headset type switching (layout 16, verbs on)"
fi
# xps-chime1 (owner, 16 Dec 2026: the boot chime is quiet and cuts out / in half way): HDA traffic class TC0 (as Linux
# sets it on every Intel HDA: snooped DMA, no dropouts) and the chime's own level, -8 dB, kept by NVRAM > Delete
plutil -replace UEFI.Audio.ResetTrafficClass -bool true "$C" || fail "could not set ResetTrafficClass"
plutil -replace UEFI.Audio.MaximumGain -integer -15 "$C" || fail "could not set the chime's MaximumGain"
plutil -replace "NVRAM.Add.$G.SystemAudioVolume" -data Lw== "$C" || fail "could not set SystemAudioVolume"
plutil -replace "NVRAM.Add.$G.SystemAudioVolumeDB" -data 8Q== "$C" || fail "could not set SystemAudioVolumeDB"
$PB -c "Print :NVRAM:Delete:$G" "$C" >/dev/null 2>&1 || $PB -c "Add :NVRAM:Delete:$G array" "$C"
plutil -replace "NVRAM.Add.$G.acer5920g-model" -string dell-xps-15-9550 "$C" || fail "could not set the model tag"   # 1216c
for key in SystemAudioVolume SystemAudioVolumeDB acer5920g-model; do
	i=0; have=0
	while v=$($PB -c "Print :NVRAM:Delete:$G:$i" "$C" 2>/dev/null); do [ "$v" = "$key" ] && have=1; i=$((i + 1)); done
	[ $have = 1 ] || $PB -c "Add :NVRAM:Delete:$G:$i string $key" "$C" || fail "could not add $key to NVRAM > Delete"
done
[ "$(plutil -extract UEFI.Audio.ResetTrafficClass raw -o - "$C" 2>/dev/null)" = true ] \
	&& [ "$(plutil -extract "NVRAM.Add.$G.SystemAudioVolumeDB" raw -o - "$C" 2>/dev/null)" = "8Q==" ] \
	|| fail "the boot chime settings did not read back"
sum "Boot chime: -15 dB (quieter, owner 17 Dec) and no drop-outs (HDA traffic class TC0)"
# 2.8.8 (owner, 26 Nov 2026: "include iGPU fix config options for tests right up the top of the options"; "turning off
# the rps control device property ... did seem to help ... but it does seem to kind of still be there"): graphics.
# XPSSMC_IGPU picks one set of the iGPU's device properties. "rec" is the owner-tested baseline (gfx8: rps-control on); every
# test is that baseline plus one change (two for "all" / "allrps"), so one restart answers one question, and picking
# rec again takes the test back out. Only the keys below are ever touched; the rest of the iGPU entry stays as it is.
# xpsgfx3 (10 Dec 2026): four runs (all, dpcd, ytile, allrps) showed no flicker; dpcd and ytile, the two without the
# backlight registers fix, lost brightness control. rec is now the full set the ready zip ships, and each test takes one
# fix out (or adds no-AGDC). The backlight registers fix is in every set. Old names (all, allrps, typec, ytile, blr,
# dpcd) now mean rec.
#   rec      rps-control 1, enable-backlight-smoother 1, AAPL,GfxYTile 1, enable-dpcd-max-link-rate-fix 1 with (gfx8b;
#            no backlight registers fix since bkl1)
#            dpcd-max-link-rate 0x14 (the panel's own: DPCD rev 1.2, HBR2, 4 lanes), force-online-framebuffers 0
#            (only the built-in screen forced online; USB-C / HDMI follow the cable)
#   rpsoff   rec with rps-control 0              (gfx8, owner 17 Dec: rec is render control ON; the old
#            name rpson means rec)
#   rc6off   rec with forceRenderStandby=0       (gfx7c, owner 17 Dec, gfx8 11:55: rec is render control on + render
#            standby ON; standby off is the test. The old name rc6on means rec)
#   gfx5 (17 Dec): rec has NO framebuffer-con0-type (the built-in screen as Apple types it; 17 Dec 09:47 run: 0 flicker
#            marks, HDMI fine). allon, noytile, nodpcd, noagdc and lvds are settled and now mean rec.
#   dp0      rec with framebuffer-con0-type 00040000 (built-in screen typed DisplayPort, the default before 17 Dec)
#   blt      rec with the backlight registers fix swapped for the 13.4+ alternative (enable-backlight-registers-
#            alternative-fix 1 + enable-backlight-smoother 1; WEG FAQ.IntelHD for Kaby Lake drivers on 13.4+)
#   h620     rec with the HD 530 shown as the HD 620 ULT (0x5916 / 0x59160000), the identity before 16 Dec.
#            h630def (16 Dec): every set shows it as the HD 630 (device-id 0x591B, ig-platform-id 0x591B0000, the
#            WEG FAQ.IntelHD mapping for Skylake GT2 on macOS 13+); the old name h630 means rec
#   keep     nothing changes (default when the variable is not set: the Terminal / Extras route)
GSEL="${XPSSMC_IGPU:-keep}"
IG="DeviceProperties.Add.PciRoot(0x0)/Pci(0x2,0x0)"
gget() { plutil -extract "$IG.$1" raw -o - "$C" 2>/dev/null; }
gset() {   # gset key base64 | gset key -   (- takes it out)
	local cur; cur=$(gget "$1")
	if [ "$2" = - ]; then
		[ -n "$cur" ] || return 0
		plutil -remove "$IG.$1" "$C" || fail "could not take $1 out of the graphics properties"
		echo "  graphics: $1 taken out (was $cur)"
	else
		[ "$cur" = "$2" ] && return 0
		plutil -replace "$IG.$1" -data "$2" "$C" || fail "could not set $1 on the graphics device"
		[ "$(gget "$1")" = "$2" ] || fail "$1 did not read back on the graphics device"
		echo "  graphics: $1 ${cur:-not set} -> $2"
	fi
	GCH=1
}
gnow() {   # which of the sets above the config has now (for xpssmc-config and the installer's pop-up)
	local r y d a f
	r=$(gget rps-control); y=$(gget AAPL,GfxYTile)   # bkl1: the backlight fix no longer tells the sets apart (every mode takes it out)
	[ "$(gget device-id)" = FlkAAA== ] && { echo h620; return 0; }   # h630def
	[ "$(gget framebuffer-con0-type)" = AAQAAA== ] && { echo dp0; return 0; }   # gfx5: absent = rec
	d=$(gget enable-dpcd-max-link-rate-fix); a=$(gget disable-agdc); f=$(gget force-online-framebuffers)
	case "$r|$y|$d|$a|$f" in
		"AAAAAA==|AQAAAA==|AQAAAA==||AAAAAAAAAAA=") echo rpsoff ;;   # gfx8
		"AQAAAA==|AQAAAA==|AQAAAA==||AAAAAAAAAAA=")   # gfx8 rec; gfx7: standby off in boot-args = the rc6off test
			case " $($PB -c "Print :NVRAM:Add:$G:boot-args" "$C" 2>/dev/null) " in *" forceRenderStandby=0 "*) echo rc6off ;; *) echo rec ;; esac ;;   # gfx7c
		"AQAAAA==|AQAAAA==|AQAAAA==||") echo allon ;;
		"AQAAAA==||AQAAAA==||AAAAAAAAAAA=") echo noytile ;;
		"AQAAAA==|AQAAAA==|||AAAAAAAAAAA=") echo nodpcd ;;
		"AQAAAA==|AQAAAA==|AQAAAA==|AQAAAA==|AAAAAAAAAAA=") echo noagdc ;;
		"AAAAAA==||||") echo "2.8.8" ;;           # xpsgfx3: the sets before 10 Dec
		"AQAAAA==||||") echo original ;;
		*) echo custom ;;
	esac
}
if [ "$GSEL" != keep ] && ! plutil -extract "$IG" xml1 -o /dev/null "$C" 2>/dev/null; then
	echo "  graphics: the config has no entry for the graphics device - unchanged"
	GSEL=keep
fi
# gfx6 (17 Dec): the old brightness fix test (alternative fix + smoother) held the backlight near its start-up level on
# this laptop's chipset, so macOS never reached full brightness: a config that still has it goes back to Recommended
# bkl1 (17 Dec): brightness on the 9550 is macOS's own backlight path, on every macOS (Sonoma 14 and Tahoe 26 alike).
# WhateverGreen's backlight registers fix (BLR) and its 13.4+ alternative (BLT) are for Coffee Lake and newer PCHs,
# whose PWM has separate frequency (0xC8254) and duty (0xC8258) registers. This laptop's Sunrise Point has one,
# 0xC8254 = period << 16 | duty, which Apple's Kaby Lake driver writes itself. On it both fixes write the firmware's
# start-up value back on every change and send the level to a register that does not exist: the backlight stays
# where the BIOS left it (16:16 log, 26.7.4). Every mode, Keep included, takes them out; the smoother stays as set.
BKL=""
if plutil -extract "$IG" xml1 -o /dev/null "$C" 2>/dev/null; then
	for k in enable-backlight-registers-fix enable-backlight-registers-alternative-fix max-backlight-freq; do
		[ -n "$(gget "$k")" ] && { gset "$k" -; BKL=1; }
	done
fi
[ -n "$BKL" ] && sum "Brightness: WhateverGreen's Coffee Lake backlight fixes taken out (on this laptop they held the brightness at its start-up level)"
GCH=""
if [ "$GSEL" != keep ]; then
	# xpsgfx3: every set starts from the full one; the backlight registers fix is never taken out (brightness keys)
	rps=AQAAAA==; yt=AQAAAA==; bl=-; dpf=AQAAAA==; ag=-; fo=AAAAAAAAAAA=; gw=""; blt=-; bls=AQAAAA==; RC6OFF=0; c0=-   # gfx8: rec = render control on + smoother   # flk1, gfx5: no con0-type; gfx7c: render standby on
	gid=G1kAAA==; gpl=AAAbWQ==   # h630def: the HD 630 identity (0x591B / 0x591B0000) unless the set says otherwise
	case "$GSEL" in
		rec|rpson|rc6on|blt|all|allrps|typec|ytile|blr|dpcd|h630|norps|lvds|allon|noytile|nodpcd|noagdc) GSEL=rec; gw="recommended: all the graphics fixes (render control on, smoother, render standby on)" ;;   # gfx8   # gfx7c: rc6on = rec
		rpsoff) rps=AAAAAA==; gw="test: render control off (the default 17 Dec 06:57-11:55 UTC)" ;;   # gfx8
		rc6off) RC6OFF=1; gw="test: graphics render standby (RC6) off" ;;   # gfx7c
		dp0) c0=AAQAAA==; gw="test: built-in screen typed as DisplayPort (before 17 Dec)" ;;   # gfx5
		h620) gid=FlkAAA==; gpl=AAAWWQ==; gw="test: the graphics shown as the HD 620 (the identity before 16 Dec)" ;;
		*) echo "  graphics: unknown choice '$GSEL' - unchanged"; GSEL=keep ;;
	esac
fi
if [ "$GSEL" != keep ]; then
	gold=$(gnow)
	gset rps-control "$rps"; gset AAPL,GfxYTile "$yt"; gset enable-backlight-registers-fix "$bl"
	gset enable-dpcd-max-link-rate-fix "$dpf"; gset disable-agdc "$ag"; gset force-online-framebuffers "$fo"
	gset enable-backlight-registers-alternative-fix "$blt"; gset enable-backlight-smoother "$bls"   # blt1
	gset framebuffer-con0-type "$c0"   # hdmi3
	gset force-online AQAAAA==; gset enable-hdmi-dividers-fix AQAAAA==; gset complete-modeset AQAAAA==; gset disable-hdmi-patches -   # gfxp1b: the shipped values of the pane's own switches
	[ "$dpf" = - ] || gset dpcd-max-link-rate FAAAAA==   # xpsgfx3: the panel's own 0x14 (HBR2)
	[ -n "$(gget device-id)" ] && gset device-id "$gid"                # h630: only where the config spoofs at all
	[ -n "$(gget AAPL,ig-platform-id)" ] && gset AAPL,ig-platform-id "$gpl"
	if [ -n "$GCH" ]; then
		echo "  graphics: $gold -> $GSEL"
		sum "Graphics: $gw (was: $gold)"
	else
		echo "  graphics: already $GSEL"
		sum "Graphics: already $gw"
	fi
fi
# sdscan1 (16 Dec): SD cards in the picker (ScanPolicy BIT23), for a card Dell's setup lets the firmware read
SP=$(plutil -extract Misc.Security.ScanPolicy raw -o - "$C" 2>/dev/null)
if [ "${XPSSMC_SDBOOT:-}" = 0 ] && [ -n "$SP" ] && [ $((SP & 0x800000)) != 0 ]; then   # sdopt1
	plutil -replace Misc.Security.ScanPolicy -integer $((SP & ~0x800000)) "$C" || fail "could not set ScanPolicy"
	sum "Start-up picker: SD cards hidden"
elif [ "${XPSSMC_SDBOOT:-}" != 0 ] && [ "${XPSSMC_SDBOOT:-}" != keep ] && [ -n "$SP" ] && [ "$SP" != 0 ] && [ $((SP & 0x800000)) = 0 ]; then
	plutil -replace Misc.Security.ScanPolicy -integer $((SP | 0x800000)) "$C" || fail "could not set ScanPolicy"
	sum "Start-up picker: SD cards shown (needs \"Enable Secure Digital (SD) Card Boot\" on in Dell setup)"
fi
# wifi6k (16 Dec): Wi-Fi card and driver choice (tools/wifi6/README.md). Unset: unchanged.
WPICK="${XPSSMC_PRESET_DEVICES:-}"
[ -z "$WPICK" ] && [ -n "${XPSSMC_WIFICARD:-}${XPSSMC_WLMODE:-}" ] && {
	[ -n "${XPSSMC_WIFICARD:-}" ] && [ "$XPSSMC_WIFICARD" != keep ] && WPICK="wifi=$XPSSMC_WIFICARD"
	[ -n "${XPSSMC_WLMODE:-}" ] && [ "$XPSSMC_WLMODE" != keep ] && WPICK="$WPICK wlmode=$XPSSMC_WLMODE"; WPICK="${WPICK# }"; }
# wx1 (owner 16 Dec): the Wi-Fi Extra Options (EXTRAS.tsv ids / none); unset = unchanged
case " $WPICK" in *" wx="*) ;; *) [ -n "${XPSSMC_WIFIEXTRAS:-}" ] && WPICK="${WPICK:+$WPICK }wx=$XPSSMC_WIFIEXTRAS" ;; esac
if [ -n "${XPSSMC_OPTNOTE:-}" ]; then          # rvw8 (OR-2, OR-3)
	sum "Your options start from the install of $(echo "${XPSSMC_OPTNOTE#stick:}" | tr _ ' ')"
	case "$XPSSMC_OPTNOTE/${XPSSMC_TBSTAGE:-}" in stick:*/0)
		sum "Thunderbolt is off because the laptop was started from a USB stick. To switch it on: Advanced, Thunderbolt, or later in the XPSSMC settings" ;; esac
fi
# defs2: the default-on extras (EXTRAS.tsv) go on once on every laptop. The app picks them itself (XPSSMC_DEFS) and marks that in
# efi-options.txt. A run without the app, with no extras picked and no mark yet, adds them to what the config has.
if ! grep -qE '^defaults 1223|^wxdefaults 1223' "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null; then
	if [ "${XPSSMC_DEFS:-}" = 1223 ]; then
		sum "New defaults, picked once: Wi-Fi, Bluetooth, AirDrop, AirPods sound, speaker bass and Thunderbolt. What you switch off stays off"
	elif [ -z "${XPSSMC_DEFS:-}" ] && [ -f "$X/EXTRAS.tsv" ]; then case " $WPICK " in *" wx="*|*" standard "*) ;; *)
		WOX=; for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null); do case $w in wx=*) WOX=${w#wx=} ;; esac; done
		case $WOX in default|none) WOX= ;; esac
		for w in $(awk -F'\t' '!/^#/ && NF > 8 && $7 != "0" && $3 != "shared" && $3 != "none" { print $1 ($4 ~ /%s/ ? ":" $7 : "") }' "$X/EXTRAS.tsv"); do
			case ",$WOX," in *",${w%%:*},"*|*",${w%%:*}:"*) ;; *) WOX="${WOX:+$WOX,}$w" ;; esac; done
		WPICK="${WPICK:+$WPICK }wx=$WOX"; WXDEF=1; sum "New defaults for Wi-Fi and Bluetooth: $WOX" ;; esac    # EFI-3
	fi
fi
# bu: the Wi-Fi test options (newdrv, awdlfree) go off once on every laptop. Picked in this run, or later, they stay. Not in a
# quick change (it sends keep).
# def31 (31 Dec 2026): newdrv is proven on the laptop (Universal Control, bundle 151030) and no longer goes off here, so it can
# be a default row of EXTRAS.tsv (xps-cont2). awdlfree, which the logs do not prove, still does.
# def31c: once EXTRAS.tsv has awdlfree as a default row (xps-eco-on1), nothing goes off here any more.
if [ "${XPSSMC_SDBOOT:-}" != keep ] && ! grep -q '^wxtest 1224' "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null \
		&& ! awk -F'\t' '$1 == "awdlfree" && $7 == "1" { f = 1 } END { exit !f }' "$X/EXTRAS.tsv" 2>/dev/null; then
	WTP=1; case " $WPICK " in *" standard "*) WTP=0 ;; *" wx="*) [ "${WXDEF:-}" = 1 ] || WTP=0 ;; esac
	if [ $WTP = 1 ]; then
		WOX=; for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null) $WPICK; do case $w in wx=*) WOX=${w#wx=} ;; esac; done
		case ",$WOX," in *,awdlfree,*)
			WON=; for w in $(echo "$WOX" | tr , ' '); do case $w in awdlfree) ;; *) WON="${WON:+$WON,}$w" ;; esac; done
			WOP=; for w in $WPICK; do case $w in wx=*) ;; *) WOP="${WOP:+$WOP }$w" ;; esac; done
			WPICK="${WOP:+$WOP }wx=${WON:-none}"
			sum "The Wi-Fi test option AirDrop without a Wi-Fi network is off again. Advanced, Extra Options has it" ;; esac
	fi
fi
# ax200def (owner 22 Dec): no card picked by hand and another Intel card fitted than the config was set up for: follow the
# card (name, its extra options). The driver, Wi-Fi join and country code stay. Only on the XPS itself (1028:06e4).
WDET=; WREC=; WP0=" $WPICK "
case " $WPICK " in *" wifi="*|" standard ") ;; *)
	if [ -f "$X/xps-devopt.sh" ] && ioreg -r -c IOPCIDevice -l -w0 2>/dev/null | grep -q '"subsystem-id" = <e4060000>'; then
		WDET=$(/bin/bash "$X/xps-devopt.sh" detect 2>/dev/null | cut -f3); WREC=$($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null)
		case "$WDET" in ac*|ax*) case " $WREC " in *" wifi=$WDET "*) ;; *)
			WOX=; for w in $WREC; do case $w in wx=*) WOX=${w#wx=} ;; esac; done
			case "$WDET $WREC" in ac*|*" wifi=ax"*) WOX= ;; esac; case " $WPICK " in *" wx="*) WOX= ;; esac   # only from a non-AX card
			case ",$WOX," in ,,|*,default,*|*,he,*) ;; *,none,*) WPICK="${WPICK:+$WPICK }wx=he" ;; *) WPICK="${WPICK:+$WPICK }wx=$WOX,he" ;; esac
			WPICK="wifi=$WDET${WPICK:+ $WPICK}" ;; esac ;; esac
	fi ;; esac
# airdrop1 (owner 22 Dec): a config that moves to a newly fitted AX card also moves
# from Standard to the AirDrop driver, with WPA3. Not when a driver was picked by hand, not from Experimental, not when the
# config is already set up for this card (Standard is then a choice). A shipped AirDrop config on another card: Standard.
# airdrop3: the card is the one picked by hand, else the one found; from AirDrop to another kind of card: Standard.
WCD=$WDET; for w in $WP0; do case $w in wifi=keep) ;; wifi=*) WCD=${w#wifi=}
	[ "$WCD" != auto ] || WCD=$(/bin/bash "$X/xps-devopt.sh" detect 2>/dev/null | cut -f3)    # rvw2: picked as auto = the card found
	WREC=$($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null) ;; esac; done
case "$WP0" in *" wlmode="*|*" standard "*) ;; *) case "$WCD" in
	"") ;;
	ax*) case " $WREC " in *" wifi=$WCD "*|*" wlmode=eric "*) ;; *)
		if [ -d "$X/kexts/wifi6/ForbiddenItlwm_Tahoe.kext" ] && [ -d "$X/kexts/wifi6/ForbiddenItlwm_Sequoia.kext" ] \
				&& [ -d "$X/kexts/wifi6/BTLEAdvFixup_Tahoe.kext" ] && [ -d "$X/kexts/wifi6/BTLEAdvFixup_Sequoia.kext" ]; then
			WOX=; for w in $WREC $WPICK; do case $w in wx=*) WOX=${w#wx=} ;; esac; done
			case "$WP0" in *" wx="*) WOX= ;; esac
			case ",$WOX," in ,,|*,default,*|*,none,*|*,wpa3,*) ;; *)
				WOP=; for w in $WPICK; do case $w in wx=*) ;; *) WOP="${WOP:+$WOP }$w" ;; esac; done; WPICK="$WOP wx=$WOX,wpa3" ;; esac
			WPICK="$WPICK wlmode=airdrop"
		fi ;; esac ;;
	*) case " $WREC " in *" wifi=$WCD "*) ;; *" wlmode=airdrop "*)
		case " $WPICK $WREC " in *" wifi=auto "*) ;; *) case " $WPICK " in *" wifi="*) ;; *) WPICK="wifi=$WCD${WPICK:+ $WPICK}" ;; esac ;; esac
		WPICK="${WPICK:+$WPICK }wlmode=standard" ;; esac ;;
esac ;; esac
# def31c (owner, 31 Dec 2026; a laptop that is
# set up already gets them too): a row of EXTRAS.tsv that became a default after this laptop took its defaults goes on
# here as well, once. efi-options.txt keeps the rows the laptop has been offered ("wxseen he,cc,...", written by optrec):
# a row in that list is never added again, so what was switched off stays off. A laptop that has its defaults but not
# the line yet has been offered WXS0, the default rows up to image 71649284. A new laptop gets every default from the
# app or from defs2 above, so there the line only starts. Only rows for the card and driver in use; a row that needs
# the newer AirDrop driver only while that row is on. Nothing is added to "none" (everything was switched off on
# purpose), in a quick change, after Put Back or with the standard-only pick.
WXSEEN=; WXS0=he,cc,noht40,lidwake,wpa3,logf,btidle,btsave,memfix,newdrv,rtch6,linkpwr,btfast,sbdma
if [ -f "$X/EXTRAS.tsv" ] && [ -f "$X/CARDS.tsv" ] && [ "$MODE" != restore ] && [ "${XPSSMC_SDBOOT:-}" != keep ]; then
	WSC=; WSM=; WSX=
	for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null) $WPICK; do case $w in
		wifi=keep|wlmode=keep) ;; wifi=*) WSC=${w#wifi=} ;; wlmode=*) WSM=${w#wlmode=} ;; wx=*) WSX=${w#wx=} ;; standard) WSC= ;; esac; done
	[ "$WSC" != auto ] || WSC=$(/bin/bash "$X/xps-devopt.sh" detect 2>/dev/null | cut -f3)
	WSFAM=; [ -z "$WSC" ] || WSFAM=$(awk -F'\t' -v c="$WSC" '!/^#/ && $1 == c { print $5; exit }' "$X/CARDS.tsv")
	WSO="/Library/Application Support/XPSSMC/efi-options.txt"
	WSN=$(sed -n 's/^wxseen //p' "$WSO" 2>/dev/null | head -n 1)
	if [ -z "$WSN" ] && ! grep -E '^defaults 1223|^wxdefaults 1223' "$WSO" > /dev/null 2>&1; then
		# a new laptop: every default row was offered in this run
		WXSEEN=$(awk -F'\t' '!/^#/ && NF > 8 && $7 != "" && $7 != "0" && $3 != "shared" && $3 != "none" { printf "%s%s", (n++ ? "," : ""), $1 }' "$X/EXTRAS.tsv")
	elif [ -n "$WSFAM" ]; then
		[ -n "$WSN" ] || WSN=$WXS0
		WSG=; WSNEW=$WSX
		while IFS='	' read -r id word dep lab; do
			[ -n "$id" ] || continue
			case ",$WSN," in *",$id,"*) continue ;; esac
			case ",$WSX," in ,,|*,default,*|*,none,*|*",$id,"*|*",$id:"*) WSN="$WSN,$id"; continue ;; esac
			[ "$dep" = 0 ] || case ",$WSNEW," in *,newdrv,*) ;; *) continue ;; esac     # comes on when the newer driver does
			WSN="$WSN,$id"; WSNEW="$WSNEW,$word"; WSG="${WSG:+$WSG, }$lab"
		done <<WSEOF
$(awk -F'\t' -v c="$WSC" -v f="$WSFAM" -v m="${WSM:-standard}" '
	function inl(l,   n, a, i) { n = split(l, a, ","); for (i = 1; i <= n; i++) {
		if (a[i] == "all" && (f == "iwm" || f == "iwx" || f == "be")) return 1
		if (a[i] == "ax" && (f == "iwx" || f == "be")) return 1
		if (a[i] == "brcm" && f == "brcm") return 1
		if (a[i] == c) return 1 }
		return 0 }
	function mok(l,   n, a, i) { n = split(l, a, ","); for (i = 1; i <= n; i++) if (a[i] == "all" || a[i] == m) return 1; return 0 }
	!/^#/ && NF > 8 && $7 != "" && $7 != "0" && $3 != "shared" && $3 != "none" && inl($5) && mok($6) {
		printf "%s\t%s\t%d\t%s\n", $1, $1 ($4 ~ /%s/ ? ":" $7 : ""), ($9 ~ /^Only with the newer AirDrop driver/), $2 }' "$X/EXTRAS.tsv")
WSEOF
		if [ -n "$WSG" ]; then
			WOP=; for w in $WPICK; do case $w in wx=*) ;; *) WOP="${WOP:+$WOP }$w" ;; esac; done
			WPICK="${WOP:+$WOP }wx=$WSNEW"
			sum "Now a default, switched on once: $WSG. Advanced, Extra Options switches it off again, and it then stays off"
		fi
		WXSEEN=$WSN
	fi
fi
WK="$X/kexts/wifi6"; WTAB="BTLEAdvFixup_Sequoia.kext 24.2.0 24.99.99 airdrop BTLEAdvFixup_Sequoia
BTLEAdvFixup_Tahoe.kext 25.0.0 25.99.99 airdrop BTLEAdvFixup_Tahoe
BlueToolFixup_Eric.kext 21.0.0 - eric Eric-BlueToolFixup_2.8.1
ForbiddenItlwm_Sequoia.kext 24.2.0 24.99.99 airdrop ForbiddenItlwm_0.7.0-beta.4_Sequoia
ForbiddenItlwm_Tahoe.kext 25.0.0 25.99.99 airdrop ForbiddenItlwm_0.7.0-beta.4_Tahoe
EricItlwm_Sequoia.kext 24.2.0 24.99.99 eric Eric-AirportItlwm_FIX31-20261109_Sequoia
EricItlwm_Tahoe.kext 25.0.0 25.99.99 eric Eric-AirportItlwm_FIX31-20261109_Tahoe
AirportBrcmFixup.kext - - brcm,brcmtb AirportBrcmFixup_2.2.2_(Lilu):_Broadcom_country,_ASPM_and_ids
AirportBrcmFixup.kext/Contents/PlugIns/AirPortBrcm4360_Injector.kext - 19.99.99 brcm,brcmtb AirportBrcmFixup_injector,_up_to_10.15
AirportBrcmFixup.kext/Contents/PlugIns/AirPortBrcmNIC_Injector.kext 20.0.0 25.99.99 brcm,brcmtb AirportBrcmFixup_injector:_BCM4352_43b1_and_friends_on_AirPortBrcmNIC
SimpleBCM.kext 23.0.0 25.99.99 brcm SimpleBCM_1.2.1_(laobamac):_Broadcom_Wi-Fi_and_AirDrop_on_14-26,_rootless;_native_IOSkywalkFamily_stays
IOSkywalkFamily.kext 25.0.0 25.99.99 brcmtb IOSkywalkFamily_(OCLP_3.0_payload)_for_WiFiTahoeBridge;_the_native_one_is_blocked_on_26
IO80211FamilyLegacy.kext 25.0.0 25.99.99 brcmtb IO80211FamilyLegacy_(OCLP_3.0_payload)_for_WiFiTahoeBridge
AirPortBrcmNIC-Tahoe.kext 25.0.0 25.99.99 brcmtb AirPortBrcmNIC-Tahoe_(OCLP_3.0_payload)_for_WiFiTahoeBridge
WiFiTahoeBridge.kext 25.0.0 25.99.99 brcmtb WiFiTahoeBridge_0.3.0_(Lilu):_Broadcom_Wi-Fi_and_AirDrop_on_26_without_root_patches
BrcmFirmwareData.kext - - brcm,brcmtb BrcmPatchRAM_2.7.3_firmware_store_for_Broadcom_Bluetooth
BrcmPatchRAM3.kext 19.0.0 - brcm,brcmtb BrcmPatchRAM3_2.7.3:_Broadcom_Bluetooth_firmware_upload
BrcmBluetoothInjector.kext 19.0.0 20.99.99 brcm,brcmtb BrcmBluetoothInjector_2.7.3_(10.15-11;_BlueToolFixup_from_12)"   # brcm1
cfgk() { local i=0 p; while p=$(plutil -extract "Kernel.Add.$i.BundlePath" raw -o - "$C" 2>/dev/null); do
	[ "$p" = "$1" ] && { echo $i; return 0; }; i=$((i + 1)); done; return 1; }
# def31c: a row that has left EXTRAS.tsv (xps-eco-on1: btfresh, btwakeoff, awdl9260) may still stand in a list saved by an
# older installer. xps-devopt.sh refuses an id it does not know, which stopped the whole install: such an id is left out here
# and named in the summary. Its boot word is one the picker owns, so it goes with it.
if [ -n "$WPICK" ] && [ -f "$X/EXTRAS.tsv" ]; then
	WOP=; WGO=
	for w in $WPICK; do
		case $w in wx=*)
			WKP=
			for i in $(printf '%s' "${w#wx=}" | tr ',' ' '); do
				if [ "$i" = default ] || [ "$i" = none ] || awk -F'\t' -v k="${i%%:*}" '!/^#/ && $1 == k { f = 1 } END { exit !f }' "$X/EXTRAS.tsv"; then
					WKP="${WKP:+$WKP,}$i"
				else
					WGO="${WGO:+$WGO, }${i%%:*}"
				fi
			done
			w="wx=${WKP:-none}" ;;
		esac
		WOP="${WOP:+$WOP }$w"
	done
	if [ -n "$WGO" ]; then WPICK=$WOP; sum "No longer an option, left out: $WGO"; fi
fi
if [ -n "$WPICK" ]; then
	[ -f "$X/xps-devopt.sh" ] || fail "this installer has no Wi-Fi picker (xps-devopt.sh)"
	WOK=                                           # brcm1: a driver choice is offered only when all of its kexts are here
	for m in airdrop eric brcm brcmtb; do
		echo "$WTAB" | while read -r b lo hi mm cm; do case ",$mm," in *",$m,"*) [ -d "$WK/$b" ] || echo x ;; esac; done | grep -q x || WOK="$WOK $m"
	done
	bm=standard,airdrop; case " $WOK " in *" brcm "*) bm=$bm,brcm ;; esac; case " $WOK " in *" brcmtb "*) bm=$bm,brcmtb ;; esac
	for p in AirportItlwm.kext:standard AirportItlwm_Tahoe.kext:standard IntelBTPatcher.kext:standard BlueToolFixup.kext:$bm IntelBluetoothFirmware.kext:standard,airdrop,eric; do
		i=$(cfgk "${p%%:*}") || continue
		cm=$(plutil -extract "Kernel.Add.$i.Comment" raw -o - "$C" 2>/dev/null)
		case "$cm" in *" [opt wlmode=standard,airdrop]") [ "${p%%:*}" = BlueToolFixup.kext ] && [ "$bm" != standard,airdrop ] \
				&& { plutil -replace "Kernel.Add.$i.Comment" -string "${cm% \[opt wlmode=*} [opt wlmode=$bm]" "$C" || fail "could not tag ${p%%:*}"; } ;;
			*" [opt wlmode="*) ;;
			*) plutil -replace "Kernel.Add.$i.Comment" -string "${cm:+$cm }[opt wlmode=${p#*:}]" "$C" || fail "could not tag ${p%%:*}" ;; esac
	done
	echo "$WTAB" | while read -r b lo hi mm cm; do
		t=; for m in $(echo "$mm" | tr , ' '); do case " $WOK " in *" $m "*) t="$t,$m" ;; esac; done; t=${t#,}
		[ -n "$t" ] || continue; cfgk "$b" >/dev/null && continue
		exe=$($PB -c "Print :CFBundleExecutable" "$WK/$b/Contents/Info.plist" 2>/dev/null)
		[ "$hi" = - ] && hi=""; [ "$lo" = - ] && lo=""
		ep=""; [ -n "$exe" ] && ep="Contents/MacOS/$exe"      # codeless injectors: no executable
		plutil -insert Kernel.Add -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"$b\",\"Comment\":\"$(echo "$cm" | tr _ ' ') [opt wlmode=$t]\",\"Enabled\":false,\"ExecutablePath\":\"$ep\",\"MaxKernel\":\"$hi\",\"MinKernel\":\"$lo\",\"PlistPath\":\"Contents/Info.plist\"}" -append "$C" \
			|| { echo "could not add $b to the config"; exit 9; }
		echo "  Wi-Fi: $b added to the config (off until picked)"
	done || fail "could not add the Wi-Fi driver choices"
	case " $WOK " in *" brcmtb "*)                 # brcm1: WiFiTahoeBridge needs the native IOSkywalkFamily out on 26
		plutil -extract Kernel.Block xml1 -o - "$C" 2>/dev/null | grep -q '<string>com.apple.iokit.IOSkywalkFamily</string>' || {
			plutil -extract Kernel.Block xml1 -o /dev/null "$C" 2>/dev/null || plutil -insert Kernel.Block -json '[]' "$C"
			plutil -insert Kernel.Block -json '{"Arch":"x86_64","Comment":"Native IOSkywalkFamily out for WiFiTahoeBridge (OCLP payload one injected) [opt wlmode=brcmtb]","Enabled":false,"Identifier":"com.apple.iokit.IOSkywalkFamily","MaxKernel":"25.99.99","MinKernel":"25.0.0","Strategy":"Exclude"}' -append "$C" \
				|| fail "could not add the IOSkywalkFamily block"; } ;; esac
	# ax3: the extras' bundles join an older config too (off until picked), with the range of the original they stand in for
	for b in IntelBluetoothFirmware_254 IntelBTPatcher_254 BTLEAdvFixup_Tahoe_xps1 ForbiddenItlwm_Tahoe_xps1 ForbiddenItlwm_Tahoe_xps2; do
		[ -d "$WK/$b.kext" ] && ! cfgk "$b.kext" >/dev/null && i=$(cfgk "${b%_*}.kext") || continue
		exe=$($PB -c "Print :CFBundleExecutable" "$WK/$b.kext/Contents/Info.plist" 2>/dev/null); [ -n "$exe" ] || continue
		lo=$(plutil -extract "Kernel.Add.$i.MinKernel" raw -o - "$C" 2>/dev/null); hi=$(plutil -extract "Kernel.Add.$i.MaxKernel" raw -o - "$C" 2>/dev/null)
		[ "$hi" = 24.1.99 ] && hi=99.99.99              # airdrop1 cuts only the original IntelBTPatcher off there
		case $b in *_254) wx=btidle ;; BTLE*) wx=btsave ;; *_xps2) wx=newdrv ;; *) wx=memfix ;; esac
		plutil -insert Kernel.Add -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"$b.kext\",\"Comment\":\"$b [opt wx=$wx]\",\"Enabled\":false,\"ExecutablePath\":\"Contents/MacOS/$exe\",\"MaxKernel\":\"$hi\",\"MinKernel\":\"$lo\",\"PlistPath\":\"Contents/Info.plist\"}" -append "$C" \
			|| fail "could not add $b to the config"
		echo "  Wi-Fi: $b.kext added to the config (off until picked)"
	done
	WOUT=$(/bin/bash "$X/xps-devopt.sh" apply "$C" "$WPICK" 2>&1); WRC=$?
	echo "$WOUT"
	[ $WRC = 0 ] || fail "Wi-Fi choice ($WPICK) refused: $WOUT"
	for b in AirportItlwm_Tahoe IntelBluetoothFirmware; do    # airdrop3, lean2: picked, but no copy to install
		i=$(cfgk $b.kext) && [ "$(plutil -extract "Kernel.Add.$i.Enabled" raw -o - "$C" 2>/dev/null)" = true ] \
			&& [ ! -d "$WK/$b.kext" ] && [ ! -d "$MP/EFI/OC/Kexts/$b.kext" ] \
			&& fail "a driver this choice needs ($b.kext) is missing. Open Install XPS EFI from the disk image and try again"
	done
	sum "$(echo "$WOUT" | sed -n 's/^ *Devices (picked): //p')"
fi
# osv1 (22 Dec, plan of 10 Dec): older macOS versions on this EFI, next to Sequoia and Tahoe. Every entry has a kernel range, so
# 15 and 26 never load any of it. Unset or keep: unchanged. Sierra is not offered: its NVMe driver can't use a normal SSD.
OSV="${XPSSMC_OLDOS:-keep}"; OSKBL=0; OSNEW=""
OSK="AirportItlwm_HighSierra.kext AirportItlwm_Mojave.kext AirportItlwm_Catalina.kext AirportItlwm_BigSur.kext AirportItlwm_Monterey.kext
AirportItlwm_Ventura.kext AirportItlwm_Sonoma140.kext AirportItlwm_Sonoma144.kext IntelBluetoothInjector.kext XPSSMC_1013.kext RealtekCardReader_1013.kext"
OSD="$X/kexts/older"; [ -d "$OSD" ] || OSD="$X/Install XPS EFI.app/Contents/Resources/payload/kexts/older"
osmin() {   # the first kernel an entry is for: osmin <BundlePath> <version or nothing>; an entry that already has another one stays
	local i m; i=$(cfgk "$1") || return 0
	m=$($PB -c "Print :Kernel:Add:$i:MinKernel" "$C" 2>/dev/null)
	case "$m" in ""|19.0.0|24.0.0) [ "$m" = "$2" ] || plutil -replace "Kernel.Add.$i.MinKernel" -string "$2" "$C" || fail "could not set the kernel range of $1" ;; esac
}
osadd() {   # osadd <BundlePath> <executable or -> <first kernel> <last kernel> <enabled> <comment>
	local e=""; [ "$2" = - ] || e="Contents/MacOS/$2"
	plutil -insert Kernel.Add -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"$1\",\"Comment\":\"$6\",\"Enabled\":$5,\"ExecutablePath\":\"$e\",\"MaxKernel\":\"$4\",\"MinKernel\":\"$3\",\"PlistPath\":\"Contents/Info.plist\"}" -append "$C" \
		|| fail "could not add $1 to the config"
	[ "$5" = true ] && OSNEW="$OSNEW $1"; return 0
}
osforce() {   # Catalina and older: the Wi-Fi family is not in the boot cache; OpenCore skips it when it is
	plutil -insert Kernel.Force -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"System/Library/Extensions/$1.kext\",\"Comment\":\"$1 for Intel Wi-Fi on 10.13-10.15 (older macOS choice)\",\"Enabled\":true,\"ExecutablePath\":\"Contents/MacOS/$1\",\"Identifier\":\"$2\",\"MaxKernel\":\"19.99.99\",\"MinKernel\":\"17.0.0\",\"PlistPath\":\"Contents/Info.plist\"}" -append "$C" \
		|| fail "could not add $1 to the config"
}
if [ "$OSV" != keep ]; then
	OSV=$(echo "$OSV" | tr ',' ' ')
	for o in $OSV; do case "$o" in none|highsierra|mojave|catalina|bigsur|monterey|ventura|sonoma) ;; *) fail "older macOS: $o is not one of none, highsierra, mojave, catalina, bigsur, monterey, ventura, sonoma" ;; esac; done
	case " $OSV " in *" none "*) OSV=none ;; esac
	oswas=$(for k in $OSK; do cfgk "$k" >/dev/null && echo "$k"; done)
	# rvw2: OpenCore only starts disks with the APFS driver of macOS 11 or later (MinDate and MinVersion 0). 10.13 to 10.15 need the
	# minimum of their last version. What was there before is kept in IntelBluetoothInjector's comment (these three always add it).
	apget() { local v; v=$($PB -c "Print :UEFI:APFS:$1" "$C" 2>/dev/null); echo "${v:-0}"; }
	apset() { [ "$(apget "$1")" = "$2" ] || { plutil -replace "UEFI.APFS.$1" -integer "$2" "$C" && [ "$(apget "$1")" = "$2" ]; } || fail "could not set UEFI > APFS > $1"; }
	aplow() { case "$1" in 0) return 0 ;; -*) return 1 ;; esac; [ "$1" -gt "$2" ]; }    # aplow <now> <needed>: has to come down
	APC=""; APB=""; i=$(cfgk IntelBluetoothInjector.kext) \
		&& APB=$($PB -c "Print :Kernel:Add:$i:Comment" "$C" 2>/dev/null | sed -n 's/.*, APFS before: \([-0-9]*\) \([-0-9]*\)).*/\1 \2/p')
	[ -z "$APB" ] || { apset MinDate "${APB% *}"; apset MinVersion "${APB#* }"; }
	for k in $OSK; do while i=$(cfgk "$k"); do plutil -remove "Kernel.Add.$i" "$C" || fail "could not take $k out of the config"; done; done
	plutil -extract Kernel.Force xml1 -o /dev/null "$C" >/dev/null 2>&1 || plutil -insert Kernel.Force -json '[]' "$C" || fail "the config has no Kernel > Force list"
	i=0; while cm=$($PB -c "Print :Kernel:Force:$i:Comment" "$C" 2>/dev/null); do
		case "$cm" in *"(older macOS choice)") plutil -remove "Kernel.Force.$i" "$C" || fail "could not clean Kernel > Force" ;; *) i=$((i + 1)) ;; esac
	done
	if [ "$OSV" = none ]; then
		osmin AirportItlwm.kext ""; osmin XPSSMC.kext ""; osmin RealtekCardReader.kext ""
		[ -n "$oswas" ] || sum "Older macOS: none"
	else
		[ -f "$OSD/airport-older.txz" ] || fail "this copy of Install XPS EFI has no drivers for older macOS"
		OIN=false                                   # the Intel Wi-Fi driver only when the card is an Intel one
		for k in AirportItlwm.kext ForbiddenItlwm_Sequoia.kext EricItlwm_Sequoia.kext; do
			i=$(cfgk "$k") && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$C")" = true ] && OIN=true; done
		OT="[opt wlmode=standard,airdrop,eric]"; OBT=0; O13=0; OFO=0; ON=""
		osmin AirportItlwm.kext 24.0.0; osmin XPSSMC.kext ""; osmin RealtekCardReader.kext ""
		for o in highsierra mojave catalina bigsur monterey ventura sonoma; do case " $OSV " in *" $o "*) ;; *) continue ;; esac
			case $o in
			highsierra) osadd AirportItlwm_HighSierra.kext AirportItlwm 17.0.0 17.99.99 $OIN "AirportItlwm 2.3.0 High Sierra $OT"; OBT=1; O13=1; OFO=1; OSKBL=1; ON="$ON, High Sierra" ;;
			mojave) osadd AirportItlwm_Mojave.kext AirportItlwm 18.0.0 18.99.99 $OIN "AirportItlwm 2.3.0 Mojave $OT"; OBT=1; O13=1; OFO=1; OSKBL=1; ON="$ON, Mojave" ;;
			catalina) osadd AirportItlwm_Catalina.kext AirportItlwm 19.0.0 19.99.99 $OIN "AirportItlwm 2.3.0 Catalina $OT"; OBT=1; OFO=1; OSKBL=1; ON="$ON, Catalina" ;;
			bigsur) osadd AirportItlwm_BigSur.kext AirportItlwm 20.0.0 20.99.99 $OIN "AirportItlwm 2.3.0 Big Sur $OT"; OBT=1; OSKBL=1; ON="$ON, Big Sur" ;;
			monterey) osadd AirportItlwm_Monterey.kext AirportItlwm 21.0.0 21.99.99 $OIN "AirportItlwm 2.3.0 Monterey $OT"; OSKBL=1; ON="$ON, Monterey" ;;
			ventura) osadd AirportItlwm_Ventura.kext AirportItlwm 22.0.0 22.99.99 $OIN "AirportItlwm 2.3.0 Ventura $OT"; ON="$ON, Ventura" ;;
			sonoma) osadd AirportItlwm_Sonoma140.kext AirportItlwm 23.0.0 23.3.99 $OIN "AirportItlwm 2.3.0 Sonoma 14.0-14.3 $OT"
				osadd AirportItlwm_Sonoma144.kext AirportItlwm 23.4.0 23.99.99 $OIN "AirportItlwm 2.3.0 Sonoma 14.4 and later $OT"; ON="$ON, Sonoma" ;;
			esac
		done
		AD=0; case " $OSV " in *" highsierra "*) AD=20180621; AV=748077008000000 ;; *" mojave "*) AD=20190820; AV=945275007000000 ;;
			*" catalina "*) AD=20200306; AV=1412101001000000 ;; esac
		if [ $AD != 0 ]; then
			d=$(apget MinDate); v=$(apget MinVersion)
			if aplow "$d" $AD; then apset MinDate $AD; APC=", APFS before: $d $v"; fi
			if aplow "$v" $AV; then apset MinVersion $AV; APC=", APFS before: $d $v"; fi
			[ -z "$APC" ] || sum "OpenCore also starts disks with the older APFS drivers of macOS 10.15 and earlier (10.13 to 10.15 need it)"
		fi
		[ $OBT = 1 ] && osadd IntelBluetoothInjector.kext - 17.0.0 20.99.99 $OIN "IntelBluetoothInjector 2.5.3 (up to macOS 11$APC) $OT"
		if [ $O13 = 1 ]; then                       # built for 10.15 and later; 10.13 and 10.14 get their own build
			osmin XPSSMC.kext 19.0.0; osmin RealtekCardReader.kext 19.0.0
			osadd XPSSMC_1013.kext XPSSMC 17.0.0 18.99.99 true "XPSSMC for macOS 10.13 and 10.14"
			osadd RealtekCardReader_1013.kext RealtekCardReader 17.0.0 18.99.99 true "RealtekCardReader for macOS 10.13 and 10.14"
		fi
		[ $OFO = 1 ] && { osforce corecapture com.apple.driver.corecapture; osforce IO80211Family com.apple.iokit.IO80211Family; }
		sum "Older macOS: ${ON#, } (next to Sequoia and Tahoe)"
	fi
	n=""; for k in HighSierra Mojave Catalina BigSur Monterey Ventura Sonoma144; do case "$oswas" in *"AirportItlwm_$k.kext"*)
		cfgk "AirportItlwm_$k.kext" >/dev/null || n="$n, $(echo "$k" | sed 's/144//; s/\([a-z]\)\([A-Z]\)/\1 \2/')" ;; esac; done
	[ -z "$n" ] || sum "Older macOS taken off: ${n#, }"
	[ -z "$APB" ] || [ -n "$APC" ] || sum "OpenCore only starts disks with the APFS drivers it did before the older macOS was added"
else                                               # rvw2: Keep: an entry that is on has its kext, and the 10.13 builds are the ones of this installer
	for k in $OSK; do
		i=$(cfgk "$k") && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$C" 2>/dev/null)" = true ] || continue
		if [ ! -d "$MP/EFI/OC/Kexts/$k" ]; then OSNEW="$OSNEW $k"
		else case "$k" in *_1013.kext) [ ! -d "$OSD/$k" ] || diff -rq -x '._*' -x .DS_Store "$OSD/$k" "$MP/EFI/OC/Kexts/$k" >/dev/null || OSNEW="$OSNEW $k" ;; esac; fi
	done
	[ -z "$OSNEW" ] || sum "Older macOS: driver files brought up to date"
fi
# ssd2 (24 Dec): NVMeFixXPS.kext is our build of NVMeFix for the Samsung 970 EVO Plus, macOS 13 and later. It takes the place of
# NVMeFix 1.1.4 there, right after it in the list; both have the same bundle id, so their kernel ranges must never overlap. On the first
# install it is switched on (owner, 24 Dec); an entry that is there but off was picked. The driver keeps a note in the NVRAM (xpssmc-nvme)
# and leaves the SSD to macOS after a start that failed; after two of them, or one and Put Back, an install uses 1.1.4.
NVK="$X/kexts/nvme"; NVS="${XPSSMC_NVME:-keep}"; NVL=""; NVN=""      # NVL: on. NVN: picked or new, so an automatic off ends
case "$NVS" in own|standard|keep) ;; *) fail "XPSSMC_NVME: $NVS is not one of own, standard, keep" ;; esac
nvget() { plutil -extract "Kernel.Add.$1.$2" raw -o - "$C" 2>/dev/null; }
if [ -d "$NVK/NVMeFixXPS.kext" ] && nvi=$(cfgk NVMeFix.kext); then
	if [ "$NVS" = keep ]; then
		if nvj=$(cfgk NVMeFixXPS.kext); then [ "$(nvget $nvj Enabled)" = true ] && NVS=own || NVS=standard
		elif [ "$(nvget $nvi Enabled)" = true ]; then NVS=own; NVN=1
		else NVS=none; fi                          # NVMeFix was switched off on purpose
		# 3 and 4: two starts with it failed. 1 and 2 count when its entry is gone: one failed, then came Put Back
		if [ "$NVS" = own ] && onxps; then case "${NVN:-0}$(nvram xpssmc-nvme 2>/dev/null | cut -f2)" in ?[34]:*|1[12]:*)
			NVS=standard; NVN=""; sum "SSD driver: standard, because a start with the improved one did not finish" ;; esac; fi
	elif [ "$NVS" = own ]; then NVN=1; fi
	if [ "$NVS" != none ]; then
		nvj=$(cfgk NVMeFixXPS.kext) || { nvj=$((nvi + 1)); plutil -insert "Kernel.Add.$nvj" -json '{"Arch":"x86_64","BundlePath":"NVMeFixXPS.kext","Comment":"SSD driver for the Samsung 970 EVO Plus, macOS 13 and later","Enabled":false,"ExecutablePath":"Contents/MacOS/NVMeFix","MaxKernel":"","MinKernel":"22.0.0","PlistPath":"Contents/Info.plist"}' "$C" \
			&& [ "$(cfgk NVMeFixXPS.kext)" = $nvj ] || fail "could not add the SSD driver to the config"; }
		nvw=$(nvget $nvj Enabled); nvm=$(nvget $nvi MaxKernel)
		if [ "$NVS" = own ]; then
			# 1.1.4 gives way first: never both on for the same macOS, not even in a half-written copy
			plutil -replace "Kernel.Add.$nvi.MaxKernel" -string 21.99.99 "$C" \
				&& plutil -replace "Kernel.Add.$nvj.Enabled" -bool true "$C" || fail "could not switch the SSD driver on"
			NVL=NVMeFixXPS
			[ "$nvw" = true ] || sum "SSD driver: improved for the Samsung SSD, not tested on this laptop yet. If a start fails, the next one runs without it: choose Standard then, in the XPSSMC settings under Storage"
		else
			plutil -replace "Kernel.Add.$nvj.Enabled" -bool false "$C" || fail "could not switch the SSD driver off"
			[ "$nvm" != 21.99.99 ] || plutil -replace "Kernel.Add.$nvi.MaxKernel" -string "" "$C" || fail "could not put the standard SSD driver back"
			[ "$nvw" != true ] || sum "SSD driver: standard (NVMeFix 1.1.4)"
		fi
		case "$NVL:$(nvget $nvj Enabled):$(nvget $nvi MaxKernel)" in NVMeFixXPS:true:21.99.99) ;; :false:21.99.99) false ;; :false:*) ;; *) false ;; esac \
			|| fail "the SSD driver settings did not come out right"
	fi
elif [ "$NVS" = own ]; then sum "SSD driver: unchanged, the improved one is not in this copy of the installer or the EFI has no NVMeFix"; fi
# addons1: the three test add-ons (functions and notes: beside fk above). Unset or keep: as the EFI has them.
AOL=""; AOD=""; AOBP=0; AOCPU=""
aohave() { [ -f "$AOK/$1.kext/Contents/MacOS/$1" ] || [ -f "$MP/EFI/OC/Kexts/$1.kext/Contents/MacOS/$1" ]; }    # here, or already on the partition
aoafter() { local k i; for k in "$@"; do i=$(aoidx "$C" "$k") && { echo $((i + 1)); return; }; done; echo 1; }
aoput() {   # <kext> <MinKernel> <comment> <index>: its entry on; added at that place when the config has none (the animation fix stays last)
	local i
	i=$(aoidx "$C" "$1.kext") || { plutil -insert "Kernel.Add.$4" -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"$1.kext\",\"Comment\":\"$3\",\"Enabled\":false,\"ExecutablePath\":\"Contents/MacOS/$1\",\"MaxKernel\":\"\",\"MinKernel\":\"$2\",\"PlistPath\":\"Contents/Info.plist\"}" "$C" \
		&& i=$(aoidx "$C" "$1.kext"); } || return 1
	plutil -replace "Kernel.Add.$i.Enabled" -bool true "$C" || return 1
	[ ! -d "$AOK/$1.kext" ] || { [ "$(sha "$AOK/$1.kext/Contents/MacOS/$1")" = "$(sha "$MP/EFI/OC/Kexts/$1.kext/Contents/MacOS/$1")" ] \
		&& [ "$(sha "$AOK/$1.kext/Contents/Info.plist")" = "$(sha "$MP/EFI/OC/Kexts/$1.kext/Contents/Info.plist")" ]; } || AOL="$AOL $1"
	return 0; }
aodrop() {   # <kext> <name for the summary> <was on>: its entry off (it stays in the config), its files off the partition
	local i
	if i=$(aoidx "$C" "$1.kext"); then plutil -replace "Kernel.Add.$i.Enabled" -bool false "$C" || fail "could not switch $1 off"; fi
	[ ! -d "$MP/EFI/OC/Kexts/$1.kext" ] || AOD="$AOD $1"
	[ "$3" != on ] || sum "Add-on $1: off. $2"; }
aoanyon() { local i=0 b p; while b=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$C" 2>/dev/null); do    # <BundlePath pattern>...: one of them is on
	for p in "$@"; do case "$b" in $p) [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$C" 2>/dev/null)" = true ] && { echo "${b%.kext}"; return 0; } ;; esac; done
	i=$((i + 1)); done; return 1; }
# eppdef1 (30 Dec 2026, owner): as
# batdef1. On this laptop IntelSpeedShiftEPP comes on once by itself, in the first install that has its file and no CPUTune or
# HWPEnable switched on. The mark "eppdefault 1230" in efi-options.txt (optrec) ends that, so Off under Add-ons stays
# off; an on or off given to this run, or the add-on being on already, sets the mark too. Never for a rescue USB or Put Back.
# Silent when it can't be had (a package built without thirdparty/addons-private): a later install tries again.
# eppoff1 (31 Dec 2026, xps-1231b): that test is over. In the logs of 31 Dec macOS writes its own value back within seconds on
# battery (the add-on read 128 where it asks for 176 in 4 of 5 bundles, 719 corrections in 42 minutes), so it no longer comes
# on by itself, and where it is on it goes off once, unless this run was told on or off. The mark "eppoff 1231" (optrec) ends
# that: On under Add-ons afterwards stays on. Never for a rescue USB or Put Back. EPDEF stays empty, so optrec only
# keeps an "eppdefault 1230" that is there.
EPDEF=""; EPOFF=""
if [ "$MODE" != rescue ] && [ "$MODE" != restore ] && onxps \
	&& ! grep '^eppoff 1231' "/Library/Application Support/XPSSMC/efi-options.txt" >/dev/null 2>&1; then
	EPOFF=1
	if [ "${XPSSMC_EPP:-keep}" = keep ] && [ "$AOEW" = on ]; then EPOFF=auto; AOE=off; fi
fi
if [ "$AOE" = on ]; then                       # IntelSpeedShiftEPP: gated on anything else that sets the same two registers
	why=""; aohave IntelSpeedShiftEPP || why="it is not in this copy of the installer"
	[ -n "$why" ] || ! w=$(aoanyon 'CPUTune*.kext' 'HWPEnable*.kext') || why="$w in this EFI sets the processor's energy preference too"
	if [ -n "$why" ]; then AOE=off; [ "$EPDEF" = auto ] && EPDEF="" || sum "Add-on IntelSpeedShiftEPP: not switched on, $why"
	else
		aoput IntelSpeedShiftEPP 22.0.0 "IntelSpeedShiftEPP 2.0.0 (test add-on, Install XPS EFI)" "$(aoafter CPUFriendDataProvider.kext CPUFriend.kext Lilu.kext)" \
			|| fail "could not switch IntelSpeedShiftEPP on"
		# our own Processor choice is one fixed value (CPUFriendDataProvider: 0x00, 0x80 or 0xC0) on the charger and on battery. The
		# add-on writes its own every 15 s: 0 on the charger, 176 on battery, 200 under 20 %. So that the two agree, its charger
		# value follows the Processor choice (boot-args below), and Battery Saver also holds on battery
		AOCPU=$CPT                                 # batpct1: the profile the partition has after this run (set with the Processor plan)
		case "$AOCPU" in balanced) w="Balanced (128) on the charger, power saving (176) on battery" ;; battery) w="Battery Saver (192) on the charger and on battery" ;; *) w="full speed (0) on the charger, power saving (176) on battery" ;; esac
		[ "$EPDEF" = auto ] || { [ "$AOEW" = on ] && [ -z "$CPUP" ]; } || sum "Add-on IntelSpeedShiftEPP: on (macOS 13 and later). Processor energy preference: $w, more (200) under 20 %. On battery macOS writes its own value back within seconds on this laptop (logs of 31 Dec), so expect little there"
	fi
fi
if [ "$EPOFF" = auto ]; then aodrop IntelSpeedShiftEPP "" off    # eppoff1
	sum "IntelSpeedShiftEPP: off again from the restart, switched off once. On battery macOS wrote its own energy preference back within seconds (128 where the add-on asked for 176, in 4 of 5 logs of 31 Dec), so it only woke the processor. The Processor choice alone sets the energy preference again. To save power on battery use macOS's own Low Power Mode (System Settings, Battery). The add-on stays under Advanced, Add-ons, and On there stays on"
elif [ "$AOE" != on ]; then aodrop IntelSpeedShiftEPP "The Processor choice alone sets the energy preference again" "$AOEW"; fi
if [ "$AOB" = on ]; then                       # IntelBTUnified: the Intel card with the Standard or AirDrop driver only
	why=""; wm=standard; for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null); do case $w in wlmode=*) wm=${w#wlmode=} ;; esac; done
	aohave IntelBTUnified || why="it is not in this copy of the installer"
	case "$wm" in standard|airdrop) ;; *) [ -n "$why" ] || why="it is for the Intel card with the Standard or AirDrop driver, and this EFI uses another" ;; esac
	if [ -n "$why" ]; then AOB=off; sum "Add-on IntelBTUnified: not switched on, $why"
	else
		p=""; i=0; while b=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$C" 2>/dev/null); do    # its author: before BTLEAdvFixup, after Lilu
			case "$b" in BTLEAdvFixup*.kext) p=$i; break ;; esac; i=$((i + 1)); done
		[ -n "$p" ] || p=$(aoafter BlueToolFixup.kext IntelBluetoothFirmware.kext Lilu.kext)
		aoput IntelBTUnified 21.0.0 "IntelBTUnified 1.3.3 (test add-on, Install XPS EFI; before BTLEAdvFixup)" "$p" || fail "could not switch IntelBTUnified on"
		aopark "$C" btu 21 'BlueToolFixup*.kext' 'IntelBluetoothFirmware*.kext' || fail "could not switch the Bluetooth drivers over to IntelBTUnified"
		# beside BTLEAdvFixup its IntelBTPatcher part stays off (-ibtupatchoff, boot-args below): both hook
		# IOUSBHostDevice::deviceRequest and Lilu can panic. Without BTLEAdvFixup that part replaces IntelBTPatcher
		if aoanyon 'BTLEAdvFixup*.kext' >/dev/null; then AOBP=1
		else aopark "$C" btu 21 'IntelBTPatcher*.kext' || fail "could not switch IntelBTPatcher over to IntelBTUnified"; fi
		$PB -c "Print :NVRAM:Delete:$G" "$C" >/dev/null 2>&1 || $PB -c "Add :NVRAM:Delete:$G array" "$C"
		for k in bluetoothExternalDongleFailed:AA== bluetoothInternalControllerInfo:AAAAAAAAAAAAAAAAAAA=; do    # its two values, as it asks for them
			$PB -c "Print :NVRAM:Add:$G:${k%%:*}" "$C" >/dev/null 2>&1 || plutil -insert "NVRAM.Add.$G.${k%%:*}" -data "${k#*:}" "$C" \
				|| fail "could not add ${k%%:*} to the config"
			have=0; i=0; while v=$($PB -c "Print :NVRAM:Delete:$G:$i" "$C" 2>/dev/null); do [ "$v" = "${k%%:*}" ] && have=1; i=$((i + 1)); done
			[ $have = 1 ] || $PB -c "Add :NVRAM:Delete:$G:$i string ${k%%:*}" "$C" || fail "could not add ${k%%:*} to NVRAM > Delete"
		done
		[ "$AOBW" = on ] || { [ $AOBP = 1 ] && w="beside BTLEAdvFixup, so its own IntelBTPatcher part is off" || w="with its own IntelBTPatcher part"
			sum "Add-on IntelBTUnified: on (macOS 12 and later) in place of IntelBluetoothFirmware and BlueToolFixup, $w. Shut the laptop down fully once, a restart keeps the old Bluetooth firmware. Bluetooth power saving does not apply while it is on"; }
		# btuwarn1 (logs of 31 Dec 2026, Bluetooth and logs threads): with it on, bluetoothd restarted every 11 to 25 s once headphones
		# played (IOAudioHDA was on too, so not proven).
		# btuwarn2 (Bluetooth thread, 31 Dec): its 1.3.3 release carries AX200 firmware of December 2019 (build 111), the usual drivers
		# load August 2024 (build 193). The three broken bundles ran with it (chip version v256); the working one, after a power-off
		# without it, shows v8641. The old firmware staying in the chip is the likely cause, not proven
		sum "Add-on IntelBTUnified is on. It loads older Bluetooth firmware (2019) than the usual drivers (2024); in the logs of 31 Dec Bluetooth restarted every few seconds and AirPods failed with it. If AirPods or a speaker drop out, switch it off under Advanced, Add-ons, then shut the laptop down fully with the charger out (a restart keeps the old firmware in the chip)"
	fi
fi
[ "$AOB" = on ] || aodrop IntelBTUnified "The Bluetooth drivers from before are back. Now shut the laptop down fully once with the charger out: a restart keeps the add-on's older Bluetooth firmware in the chip" "$AOBW"   # btuwarn2
if [ -n "$BTUGONE" ]; then    # btuoff1
	if [ "$AOBW" = on ]; then sum "IntelBTUnified is switched off for good and its box is gone from Add-ons: in every log with it on, Bluetooth kept restarting on its older firmware"
	else sum "Add-on IntelBTUnified: not switched on. It is no longer offered: in every log with it on, Bluetooth kept restarting on its older firmware"; fi
fi
# btw1 (30 Dec 2026): IntelBTWakeFix 0.4.0 (brkbrlz16, MIT; built from its source by build-xps.command). After a wake it holds
# bluetoothd back until the Intel card is there again (5 s at most) and ends a bluetoothd that got stuck. It stands in for
# nothing, so nothing is pushed aside. macOS 26 only (all its author ran). Never beside IntelBTUnified, which loads the firmware
# itself. Always with -ibtnoreenum (boot-args below): its reset of the card after a start stays off on this laptop
# def31 (31 Dec 2026, owner; logs and Bluetooth threads, bundle 143155:
# two sleeps, one of 5 h 36 min, both "controller back", one bluetoothd since): like rc6fix1 the first install switches it on,
# once; the mark "btwdefault 1231" (optrec) ends that, so Off under Add-ons stays off. Only where it ran: macOS 26, the
# AirDrop driver, not beside IntelBTUnified. Where that does not hold no mark is written and a later install can still do it
BWDEF=""
if [ "$MODE" != rescue ] && [ "$MODE" != restore ] && onxps \
	&& ! grep '^btwdefault 1231' "/Library/Application Support/XPSSMC/efi-options.txt" >/dev/null 2>&1; then
	if [ "${XPSSMC_BTW:-keep}" != keep ] || [ "$AOWW" = on ]; then BWDEF=1
	elif aohave IntelBTWakeFix && [ "$AOB" != on ] && [ "$(uname -r | cut -d. -f1)" = 25 ]; then
		wm=standard; for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null); do case $w in wlmode=*) wm=${w#wlmode=} ;; esac; done
		[ "$wm" != airdrop ] || { BWDEF=auto; AOW=on; }
	fi
fi
if [ "$AOW" = on ]; then
	why=""; wm=standard; for w in $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null); do case $w in wlmode=*) wm=${w#wlmode=} ;; esac; done
	aohave IntelBTWakeFix || why="it is not in this copy of the installer"
	[ -n "$why" ] || [ "$AOB" != on ] || why="it does not go together with IntelBTUnified"
	case "$wm" in standard|airdrop) ;; *) [ -n "$why" ] || why="it is for the Intel card with the Standard or AirDrop driver, and this EFI uses another" ;; esac
	if [ -n "$why" ]; then AOW=off
		if [ "$AOWW" = on ]; then AOWW=off; sum "Add-on IntelBTWakeFix: switched off, $why"; else sum "Add-on IntelBTWakeFix: not switched on, $why"; fi
	else
		aoput IntelBTWakeFix 25.0.0 "IntelBTWakeFix 0.4.0 (test add-on, Install XPS EFI; macOS 26 only)" "$(aoafter IntelBluetoothFirmware.kext BlueToolFixup.kext Lilu.kext)" \
			&& i=$(aoidx "$C" IntelBTWakeFix.kext) && plutil -replace "Kernel.Add.$i.MaxKernel" -string 25.99.99 "$C" || fail "could not switch IntelBTWakeFix on"
		if [ "$BWDEF" = auto ]; then sum "IntelBTWakeFix: on from the restart (macOS 26). New default, switched on once: in the logs of 31 Dec Bluetooth and the AirPods came back after both sleeps with it, one of them over 5 hours. After a wake Bluetooth waits for the card instead of giving up. It does not reset the card. Off under Advanced, Add-ons stays off"   # def31
		elif [ "$AOWW" != on ]; then sum "Add-on IntelBTWakeFix: on (macOS 26 only). After a wake Bluetooth waits up to 5 seconds for the card instead of giving up for 15 or more. It does not reset the card. On this laptop Bluetooth came back after both sleeps logged with it on 31 Dec"; fi
	fi
fi
[ "$AOW" = on ] || aodrop IntelBTWakeFix "Bluetooth starts after a wake as before" "$AOWW"
# rc6fix1 (30 Dec 2026): XPSRC6Fix 1.0.0, ours (the battery thread's build/xps-rc6fix1). Apple's graphics driver switches the chip's
# deep idle (RC6) off until a restart when one register reads 0 at an idle moment, and it also reads 0 while the chip sleeps. The
# driver asks again with the chip held awake, and after a real fault lets RC6 come back at the next wake. It stands in for nothing,
# so nothing is pushed aside. macOS 15 and 26. Like eppdef1: with nothing given, the first install on the laptop that has the file
# switches it on, once; the mark "rc6default 1230" in efi-options.txt (optrec) ends that, so Off under Add-ons stays off.
# Never for the rescue USB (aooffall) or Put Back. Its off switch for one start is the boot-arg -xrc6off
# rc6proven1 (31 Dec 2026, battery thread, bundle 074450): Apple's alarm fired 1576 s after a start, the driver found the chip
# asleep (GT, render, media 0000), woke it in 120 us, read context 0fc004c3 and switched nothing off; RC6 74.9 % afterwards.
# The texts say so; the switch, the mark and the place under Add-ons stay as they are
RCDEF=""
if [ "$MODE" != rescue ] && [ "$MODE" != restore ] && onxps \
	&& ! grep -q '^rc6default 1230' "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null; then
	if [ "${XPSSMC_RC6:-keep}" != keep ] || [ "$AORW" = on ]; then RCDEF=1
	elif aohave XPSRC6Fix; then RCDEF=auto; AOR=on; fi
fi
if [ "$AOR" = on ]; then
	if ! aohave XPSRC6Fix; then AOR=off; sum "Add-on XPSRC6Fix: not switched on, it is not in this copy of the installer"
	else
		aoput XPSRC6Fix 24.0.0 "XPSRC6Fix 1.0.0 (test add-on, Install XPS EFI; graphics deep idle comes back after sleep)" "$(aoafter WhateverGreen.kext Lilu.kext)" \
			&& i=$(aoidx "$C" XPSRC6Fix.kext) && plutil -replace "Kernel.Add.$i.MaxKernel" -string 25.99.99 "$C" || fail "could not switch XPSRC6Fix on"
		if [ "$RCDEF" = auto ]; then sum "XPSRC6Fix: on from the restart (macOS 15 and 26). New default, switched on once. If the graphics chip loses its deep idle after a wake (about 5 W more until a restart), it comes back after the next sleep. Proven on the laptop on 31 Dec 2026: it caught a false alarm and the deep idle stayed. If the laptop ever does not start with it, start it from the rescue USB, which never has it, and switch it off under Advanced, Add-ons. Off then stays off"   # rc6proven1
		elif [ "$AORW" != on ]; then sum "Add-on XPSRC6Fix: on (macOS 15 and 26). If the graphics chip loses its deep idle after a wake (about 5 W more until a restart), it comes back after the next sleep. Proven on the laptop on 31 Dec 2026"; fi   # rc6proven1
	fi
fi
[ "$AOR" = on ] || aodrop XPSRC6Fix "The graphics driver is Apple's alone again" "$AORW"
# tbwake1 (31 Dec 2026): XPSTBWake 1.0.0, ours (the hibernate thread's build/xps-tbwake1). At every wake Apple's Thunderbolt driver
# waits a fixed second, also with nothing plugged in, and the screen waits for it. With nothing connected when the laptop went to
# sleep the driver ends that wait once the Thunderbolt chip's firmware is up. It stands in for nothing. It has never run on the
# laptop, so it ships off and comes on only under Add-ons (coordinator, 31 Dec 07:17 UTC). Never for the rescue USB
# (aooffall). Its off switch for one start is the boot-arg -xtbwoff
# tbwake2 (31 Dec 2026, bundle 212321): 1.0.0 ran on the laptop with the box on and did nothing, two wakes still waited the
# full second and it left no property. Lilu tells a plugin about a driver that is loaded before Lilu listens only when the
# plugin asks for that, and 1.0.0 did not (IOThunderboltFamily is in the boot collection). 1.0.1 asks, and it always says
# what it did: "xps-tbwake-hook" on its own node. An install over 1.0.0 with the box on replaces the files (aoput) and
# the entry's comment
if [ "$AOT" = on ]; then
	if ! aohave XPSTBWake; then AOT=off; sum "Add-on XPSTBWake: not switched on, it is not in this copy of the installer"
	else
		aoput XPSTBWake 24.0.0 "XPSTBWake 1.0.1 (test add-on, Install XPS EFI; the screen is back sooner after sleep)" "$(aoafter XPSRC6Fix.kext WhateverGreen.kext Lilu.kext)" \
			&& i=$(aoidx "$C" XPSTBWake.kext) && plutil -replace "Kernel.Add.$i.MaxKernel" -string 25.99.99 "$C" \
			&& plutil -replace "Kernel.Add.$i.Comment" -string "XPSTBWake 1.0.1 (test add-on, Install XPS EFI; the screen is back sooner after sleep)" "$C" || fail "could not switch XPSTBWake on"
		[ "$AOTW" = on ] || sum "Add-on XPSTBWake: on (macOS 15 and 26). With nothing plugged into Thunderbolt at sleep, the screen can be back up to a second sooner after a wake. Version 1.0.0 did nothing on this laptop and 1.0.1 has not run on it yet: sleep and wake it a few times, then collect logs. If a wake goes wrong, switch it off under Advanced, Add-ons; the rescue USB never has it"
	fi
fi
[ "$AOT" = on ] || aodrop XPSTBWake "Thunderbolt waits its full second at a wake again" "$AOTW"
if [ "$AOH" = on ]; then                       # IOAudioHDA: never beside AppleALC, SimpleHDA, VoodooHDA or HDAUniversal
	if ! aohave IOAudioHDA; then AOH=off; sum "Add-on IOAudioHDA: not switched on, it is not in this copy of the installer"
	else
		AOHN=""                                # iohda1: on already, and this copy of the installer has another build of it
		[ "$AOHW" != on ] || [ ! -f "$AOK/IOAudioHDA.kext/Contents/MacOS/IOAudioHDA" ] || [ ! -f "$MP/EFI/OC/Kexts/IOAudioHDA.kext/Contents/MacOS/IOAudioHDA" ] \
			|| [ "$(sha "$AOK/IOAudioHDA.kext/Contents/MacOS/IOAudioHDA")" = "$(sha "$MP/EFI/OC/Kexts/IOAudioHDA.kext/Contents/MacOS/IOAudioHDA")" ] || AOHN=1
		aoput IOAudioHDA 19.0.0 "IOAudioHDA 2.0.1 XPS 2 (test add-on, Install XPS EFI; never beside AppleALC or SimpleHDA)" "$(aoafter SimpleHDA.kext AppleALC.kext Lilu.kext)" \
			|| fail "could not switch IOAudioHDA on"
		aopark "$C" iohda 19 'AppleALC*.kext' 'SimpleHDA*.kext' 'VoodooHDA*.kext' 'HDAUniversal*.kext' || fail "could not switch the sound drivers over to IOAudioHDA"
		[ "$AOHW" = on ] || sum "Add-on IOAudioHDA: on (macOS 10.15 and later) in place of AppleALC and SimpleHDA. This build has not run on this laptop yet. The headset microphone, its buttons and fuller bass work with it"
		[ -z "$AOHN" ] || sum "Add-on IOAudioHDA: this install brings another build of it, with fuller bass on the built-in speakers. It has not run on this laptop yet. If there is no sound after the restart, switch it off under Advanced, Add-ons"
	fi
fi
[ "$AOH" = on ] || aodrop IOAudioHDA "AppleALC and SimpleHDA are back" "$AOHW"
# casync3 (22 Dec): smoother window animations, macOS 26 only. After every other kext that is added: SharedCacheWire and
# CASyncXPS only see what the kexts before them change.
# music1 (23 Dec): Apple Music plays in software on macOS 26 (XPSMusicFix.kext, tools of the sound thread). Off until it is picked.
MUK="$X/kexts/music"; MUS="${XPSSMC_MUSIC:-keep}"; MUL=""
case "$MUS" in on|off|keep) ;; *) fail "XPSSMC_MUSIC: $MUS is not one of on, off, keep" ;; esac
if [ -d "$MUK/XPSMusicFix.kext" ]; then
	i=$(cfgk XPSMusicFix.kext) || {
		plutil -insert Kernel.Add -json '{"Arch":"x86_64","BundlePath":"XPSMusicFix.kext","Comment":"Apple Music plays in software (off until picked in Install XPS EFI)","Enabled":false,"ExecutablePath":"Contents/MacOS/XPSMusicFix","MaxKernel":"25.99.99","MinKernel":"25.0.0","PlistPath":"Contents/Info.plist"}' -append "$C" \
			&& i=$(cfgk XPSMusicFix.kext) || fail "could not add XPSMusicFix to the config"; }
	muw=$(plutil -extract "Kernel.Add.$i.Enabled" raw -o - "$C" 2>/dev/null)
	case "$MUS:$muw" in
		on:false) plutil -replace "Kernel.Add.$i.Enabled" -bool true "$C" || fail "could not switch XPSMusicFix on"
			muw=true; sum "Apple Music fix: on (macOS 26)" ;;
		off:true) plutil -replace "Kernel.Add.$i.Enabled" -bool false "$C" || fail "could not switch XPSMusicFix off"
			muw=false; sum "Apple Music fix: off" ;;
	esac
	[ "$muw" != true ] || MUL=XPSMusicFix
elif [ "$MUS" = on ]; then sum "Apple Music fix: unchanged, it is not in this copy of the installer"; fi
CAK="$X/kexts/casync"; CAS="${XPSSMC_CASYNC:-keep}"; CASL=""; CASD=""; CASR=""    # CASR: kept, only its files are brought up to date
case "$CAS" in own|author|off|keep) ;; *) fail "XPSSMC_CASYNC: $CAS is not one of own, author, off, keep" ;; esac
if [ "$CAS" = own ] || [ "$CAS" = author ]; then
	[ -d "$CAK/CASyncXPS.kext" ] || { sum "Window animations: unchanged, the fix is not in this copy of the installer"; CAS=keep; }
fi
# def31 (31 Dec 2026, owner; CASyncXPS 1.0.4 to 1.0.7 ran on the laptop
# from 24 Dec on, the logs thread: "on and judged good"): with nothing picked, the first install on the XPS adds our driver,
# once. Display thread's conditions: only on a macOS build whose SkyLight profile is in the driver (its build name stands in
# the program; the QuartzCore half alone never ran here), no CASync entry in the config, and the driver has not switched
# itself off (xpssmc-casync empty or 0). The mark "casdefault 1231" (optrec) ends it; any pick, Off too, and an entry that is
# there already write it, so Off stays off. Where a condition fails no mark is written and a later install can still do it.
CADEF=""
if [ "$MODE" != rescue ] && [ "$MODE" != restore ] && onxps \
	&& ! grep '^casdefault 1231' "/Library/Application Support/XPSSMC/efi-options.txt" >/dev/null 2>&1; then
	if [ "$CAS" != keep ] || cfgk CASyncXPS.kext >/dev/null || cfgk CASyncFix.kext >/dev/null || cfgk SharedCacheWire.kext >/dev/null; then CADEF=1
	elif [ -f "$CAK/CASyncXPS.kext/Contents/MacOS/CASyncXPS" ] && cab=$(sw_vers -buildVersion 2>/dev/null) && [ -n "$cab" ] \
		&& LC_ALL=C tr '\0' '\n' < "$CAK/CASyncXPS.kext/Contents/MacOS/CASyncXPS" | LC_ALL=C grep -a -x -F "$cab" >/dev/null; then
		case "$(nvram xpssmc-casync 2>/dev/null | cut -f2)" in ""|0:*) CADEF=auto; CAS=own ;; esac
	fi
fi
if [ "$CAS" = keep ]; then
	casv() { $PB -c "Print :CFBundleShortVersionString" "$1/Contents/Info.plist" 2>/dev/null; }
	casnewer() { awk -v a="$1" -v b="$2" 'BEGIN { n = split(a, x, "."); m = split(b, y, "."); for (i = 1; i <= n || i <= m; i++) {
		if (x[i] + 0 > y[i] + 0) exit 0; if (x[i] + 0 < y[i] + 0) exit 1 }; exit 1 }'; }
	caskeep() {                                    # a function for its own names
	local k i d v w f j n p casn="" casu="" casx="" caso=-1
	for k in CASyncXPS CASyncFix SharedCacheWire; do
		i=$(cfgk "$k.kext") || continue
		[ "$(plutil -extract "Kernel.Add.$i.Enabled" raw -o - "$C" 2>/dev/null)" = true ] && casn="$casn $k"
		[ -d "$CAK/$k.kext" ] || continue
		d="$MP/EFI/OC/Kexts/$k.kext"; cas1=$(fk "$CAK" "$k"); v=$(casv "$d"); w=$(casv "$cas1")
		if [ -n "$v" ] && casnewer "$v" "$w"; then
			sum "Window animations: $k $v on this laptop is newer than this installer's $w, so it stays"; continue; fi
		for f in "Contents/MacOS/$k" Contents/Info.plist; do
			[ "$(sha "$d/$f" 2>/dev/null)" = "$(sha "$cas1/$f")" ] || { CASR="$CASR $k"; casu="$casu${casu:+, }$k $w"; break; }
		done
	done
	[ -n "$casu" ] && sum "Window animations: driver files brought up to date ($casu)"
	[ -n "$casn" ] && sum "Window animations: setting unchanged, enabled in the EFI ($(echo $casn)). To take it out: Advanced, Animations: Off"
	n=0                                            # another kext was added after them: put them last again, as they are
	while p=$(plutil -extract "Kernel.Add.$n.BundlePath" raw -o - "$C" 2>/dev/null); do
		case "$p" in CASyncXPS.kext|CASyncFix.kext|SharedCacheWire.kext) casx="$casx $n" ;; *) caso=$n ;; esac; n=$((n + 1)); done
	casx="${casx# }"
	if [ -n "$casx" ] && [ "${casx%% *}" -lt "$caso" ]; then
		n=0                                        # each one taken out moves the later ones up by one
		for i in $casx; do
			i=$((i - n)); n=$((n + 1))
			j=$(plutil -extract "Kernel.Add.$i" json -o - "$C") && [ -n "$j" ] && plutil -remove "Kernel.Add.$i" "$C" \
				&& plutil -insert Kernel.Add -json "$j" -append "$C" || fail "could not put the window animation fix last in the config"
		done
	fi
	return 0; }
	caskeep
else
	caswas=""
	for k in CASyncXPS CASyncFix SharedCacheWire; do while i=$(cfgk "$k.kext"); do
		caswas=1; plutil -remove "Kernel.Add.$i" "$C" || fail "could not take $k out of the config"; done; done
	case "$CAS" in
		own) CASL="CASyncXPS"    # def31: it has run on the laptop since 24 Dec; what its guard cannot see is named
			if [ "$CADEF" = auto ]; then sum "Window animations: smoother, with live window contents (CASyncXPS), from the restart. New default, switched on once: it has run well on this laptop since 24 Dec. It turns itself off after a start that crashes or hangs. It cannot notice a black screen while macOS keeps running: then start from the rescue USB, which never has it, or add -casyncxoff to the boot arguments. To take it out: Advanced, Animations: Off. Off then stays off"
			else sum "Window animations: live contents (CASyncXPS). It turns itself off after a start that crashes or hangs. If the screen ever stays black while macOS runs, start from the rescue USB, which never has it, or add -casyncxoff to the boot arguments"; fi ;;
		author) CASL="CASyncFix SharedCacheWire"; sum "Window animations: original CASyncFix, contents pause while a window moves. It has no automatic off" ;;
		off) [ -n "$caswas" ] && sum "Window animations: fix taken off" ;;
	esac
	for k in $CASL; do
		plutil -insert Kernel.Add -json "{\"Arch\":\"x86_64\",\"BundlePath\":\"$k.kext\",\"Comment\":\"Smoother window animations (keep last)\",\"Enabled\":true,\"ExecutablePath\":\"Contents/MacOS/$k\",\"MaxKernel\":\"25.99.99\",\"MinKernel\":\"25.0.0\",\"PlistPath\":\"Contents/Info.plist\"}" -append "$C" \
			|| fail "could not add $k to the config"
	done
	for k in CASyncXPS CASyncFix SharedCacheWire; do case " $CASL " in *" $k "*) ;; *) [ -d "$MP/EFI/OC/Kexts/$k.kext" ] && CASD="$CASD $k" ;; esac; done
fi
# vram2 (16 Dec): 2048 MB of graphics memory (owner, 10 Dec) on configs that were installed before it came in
if plutil -extract "$IG" xml1 -o /dev/null "$C" 2>/dev/null && [ "$(gget framebuffer-unifiedmem)" != AAAAgA== ]; then
	gset framebuffer-unifiedmem AAAAgA==
	sum "Graphics memory: 2048 MB"
fi
# hdmi1 (17 Dec, owner: HDMI out never worked): the HDMI socket is framebuffer port 5 (con1, DDI B); it was typed
# DisplayPort. USB-C display out is port 6 (con2) and stays as it is. XPSSMC_HDMI=0 puts the DisplayPort type back.
if plutil -extract "$IG" xml1 -o /dev/null "$C" 2>/dev/null; then
	HT=AAgAAA==; [ "${XPSSMC_HDMI:-1}" = 0 ] && HT=AAQAAA==
	if [ "$(gget framebuffer-con1-type)" != "$HT" ]; then
		gset framebuffer-con1-type "$HT"
		[ "$HT" = AAgAAA== ] && sum "HDMI port: set up as HDMI" || sum "HDMI port: back to DisplayPort (XPSSMC_HDMI=0)"
	fi
	# hdmi2 (17 Dec): the 0x591B0000 framebuffer (HD 630 identity) has no port 5 connector, so hdmi1 typed the USB-C
	# port. con1-591b0000-alldata = con1 port 5 (DDI B, the HDMI socket) + con2 port 6 (USB-C, as it worked on 15 Dec).
	# hdmi5 (17 Dec): layout final, the port 7 test is gone. XPSSMC_HDMI=0 (Terminal only, no UI) takes the alldata out.
	case "${XPSSMC_HDMI:-1}" in
		0) HA=- ;;
		*) HA=AQUJAAAIAACHAQAAAgQKAAAEAACHAQAA ;;
	esac
	if [ "$(gget framebuffer-con1-591b0000-alldata)" != "${HA#-}" ] || { [ "$HA" = - ] && [ -n "$(gget framebuffer-con1-591b0000-alldata)" ]; }; then
		gset framebuffer-con1-591b0000-alldata "$HA"
		case "$HA" in -) ;; *) sum "HDMI port: connected to the HDMI socket (port 5)" ;; esac
	fi
	# hdmi4 (16 Dec): USB-C display out (port 6, con2) is DisplayPort; it was typed HDMI and went spotty.
	if [ "$(gget framebuffer-con2-type)" != AAQAAA== ]; then
		gset framebuffer-con2-type AAQAAA==
		sum "USB-C display port: set up as DisplayPort"
	fi
fi
for f in $ATAB; do
	want=true
	minst=""                                   # Thunderbolt tables: on from this test stage up
	[ "$f" = SSDT-TBDBG.aml ] && minst=1
	[ "$f" = SSDT-TBHP.aml ] && minst=2
	[ "$f" = SSDT-TBNAT.aml ] && minst=4
	if [ -n "$minst" ]; then
		i=$(aidx "$f")
		if [ -n "${XPSSMC_TBSTAGE:-}" ]; then
			[ "$XPSSMC_TBSTAGE" -ge "$minst" ] && want=true || want=false
		else
			want=$([ -n "$i" ] && $PB -c "Print :ACPI:Add:$i:Enabled" "$C" || echo false)
		fi
	fi
	i=$(aidx "$f")
	if [ -n "$i" ]; then
		e=$($PB -c "Print :ACPI:Add:$i:Enabled" "$C")
		[ "$e" = "$want" ] || echo "  ACPI:Add:$i $f Enabled $e -> $want"
		plutil -replace "ACPI.Add.$i.Enabled" -bool $want "$C" || fail "could not set $f"
	else
		n=$(acount)
		echo "  ACPI:Add:$n $f added (Enabled $want)"
		plutil -insert "ACPI.Add.$n" -json "{\"Comment\":\"XPSSMC\",\"Enabled\":$want,\"Path\":\"$f\"}" "$C" || fail "could not add $f"
	fi
done
# 1.3.5: the rename of Dell's RP15.PXSX._DSM follows SSDT-TBHP (without it the table does not load)
hi=$(aidx SSDT-TBHP.aml)
if [ -n "$hi" ]; then
	hw=$($PB -c "Print :ACPI:Add:$hi:Enabled" "$C")
	pi=$(pidx "$TBHP_COMMENT")
	# 1.3.6: every entry of ours goes (plutil -replace on an array item inserted a copy: 18:22 log had three), then
	# exactly one, at the end, in the current form
	if [ -n "$pi" ]; then
		pe=$($PB -c "Print :ACPI:Patch:$pi:Enabled" "$C")
		[ "$pe" = "$hw" ] || echo "  ACPI:Patch RP15.PXSX._DSM to XDSM Enabled $pe -> $hw"
	fi
	nrm=0
	while pi=$(pidx "$TBHP_COMMENT") && [ -n "$pi" ]; do
		plutil -remove "ACPI.Patch.$pi" "$C" || fail "could not remove an old RP15.PXSX._DSM rename"
		nrm=$((nrm + 1)); [ $nrm -gt 20 ] && fail "RP15.PXSX._DSM rename: too many entries"
	done
	[ $nrm -gt 1 ] && echo "  ACPI:Patch: $nrm copies of the RP15.PXSX._DSM rename -> 1"
	$PB -c "Print :ACPI:Patch" "$C" >/dev/null 2>&1 || plutil -insert ACPI.Patch -array "$C" || fail "no ACPI > Patch list"
	n=$(pcount)
	[ $nrm = 0 ] && echo "  ACPI:Patch:$n RP15.PXSX._DSM to XDSM added (Enabled $hw)"
	plutil -insert "ACPI.Patch.$n" -xml "$(TBHP_XML "$hw")" "$C" || fail "could not add the RP15.PXSX._DSM rename"
fi
# 2.8.1: _E42's re-run to SSDT-TFGF's XE42, on with that table; one entry of ours, at the end
ti=$(aidx SSDT-TFGF.aml)
if [ -n "$ti" ]; then
	tw=$($PB -c "Print :ACPI:Add:$ti:Enabled" "$C")
	nrm=0
	while pi=$(pidx "$E42_COMMENT") && [ -n "$pi" ]; do
		plutil -remove "ACPI.Patch.$pi" "$C" || fail "could not remove an old _E42 re-run patch"
		nrm=$((nrm + 1)); [ $nrm -gt 20 ] && fail "_E42 re-run patch: too many entries"
	done
	$PB -c "Print :ACPI:Patch" "$C" >/dev/null 2>&1 || plutil -insert ACPI.Patch -array "$C" || fail "no ACPI > Patch list"
	n=$(pcount)
	[ $nrm = 0 ] && echo "  ACPI:Patch:$n _E42 re-run to XE42 added (Enabled $tw)" && \
		sum "Dell ACPI fix: the USB-C hot-plug handler's second pass no longer fails (XE42)"
	plutil -insert "ACPI.Patch.$n" -xml "$(E42_XML "$tw")" "$C" || fail "could not add the _E42 re-run patch"
fi
# trim1, ssd1 (owner, 23 Dec): no SSD clean-up at every start (46 s here); the rescue USB still does it. A one byte change in APFS's
# start thread (see make-xps-efi.py, ssd1) in place of SetApfsTrimTimeout 0, which also stops APFS's scans for big free areas on macOS 13+.
TRC='XPSSMC: no SSD clean-up at start (rescue USB does it)'
$PB -c "Print :Kernel:Patch" "$C" >/dev/null 2>&1 || plutil -insert Kernel.Patch -array "$C" || fail "no Kernel > Patch list"
n=0; tri=""
while $PB -c "Print :Kernel:Patch:$n" "$C" >/dev/null 2>&1; do
	[ "$($PB -c "Print :Kernel:Patch:$n:Comment" "$C" 2>/dev/null)" = "$TRC" ] && tri=$n
	n=$((n + 1))
done
if [ -z "$tri" ]; then
	plutil -insert "Kernel.Patch.$n" -xml "<dict><key>Arch</key><string>x86_64</string><key>Base</key><string>_nx_mount_trim_thread</string><key>Comment</key><string>$TRC</string><key>Count</key><integer>1</integer><key>Enabled</key><true/><key>Find</key><data>Mfa6AQAAAOgAAAAAhcB0Kw==</data><key>Identifier</key><string>com.apple.filesystems.apfs</string><key>Limit</key><integer>4096</integer><key>Mask</key><data>//////////8AAAAA/////w==</data><key>MaxKernel</key><string>25.99.99</string><key>MinKernel</key><string>22.0.0</string><key>Replace</key><data>AAAAAAAAAAAAAAAAAAAAAA==</data><key>ReplaceMask</key><data>AAAA/wAAAAAAAAAAAAAAAA==</data><key>Skip</key><integer>0</integer></dict>" "$C" \
		|| fail "could not add the SSD clean-up entry"
	echo "  Kernel:Patch:$n $TRC added"; tri=new
elif [ "$($PB -c "Print :Kernel:Patch:$tri:Enabled" "$C" 2>/dev/null)" != true ]; then
	plutil -replace "Kernel.Patch.$tri.Enabled" -bool true "$C" || fail "could not switch on the SSD clean-up entry"
	echo "  Kernel:Patch:$tri $TRC on"; tri=new
fi
case "$($PB -c 'Print :Kernel:Quirks:SetApfsTrimTimeout' "$C" 2>/dev/null)" in
	0) sum "The fast start stays, now without stopping macOS's own search for free space on the SSD" ;;
	*) [ "$tri" != new ] || sum "Faster start: macOS no longer cleans the whole SSD at every start. Most deleted files are still cleaned up as you go; start from the rescue USB every month or so for the full clean-up" ;;
esac
if [ "$($PB -c 'Print :Kernel:Quirks:SetApfsTrimTimeout' "$C" 2>/dev/null)" != -1 ]; then
	plutil -replace Kernel.Quirks.SetApfsTrimTimeout -integer -1 "$C" || fail "could not set SetApfsTrimTimeout"
	echo "  Kernel:Quirks:SetApfsTrimTimeout -1"
fi
# safemode2: Safe Mode needs a kernel slide on this BIOS, and OpenCore's EnableSafeModeSlide misses the real test in boot.efi of
# macOS 11 to 26 (see make-xps-efi.py, safemode1). An entry that is there already stays as it is, also when switched off.
SMC='XPSSMC: keep the kernel slide in Safe Mode'
$PB -c "Print :Booter:Patch" "$C" >/dev/null 2>&1 || plutil -insert Booter.Patch -array "$C" || fail "no Booter > Patch list"
n=0; smi=""
while $PB -c "Print :Booter:Patch:$n" "$C" >/dev/null 2>&1; do
	[ "$($PB -c "Print :Booter:Patch:$n:Comment" "$C" 2>/dev/null)" = "$SMC" ] && smi=$n
	n=$((n + 1))
done
if [ -z "$smi" ]; then
	plutil -insert "Booter.Patch.$n" -xml "<dict><key>Arch</key><string>x86_64</string><key>Comment</key><string>$SMC</string><key>Count</key><integer>1</integer><key>Enabled</key><true/><key>Find</key><data>9sEBdQCDPQAAAAAAdA==</data><key>Identifier</key><string>Apple</string><key>Limit</key><integer>0</integer><key>Mask</key><data>/////wD//wAAAAD//w==</data><key>Replace</key><data>AAAAkJAAAAAAAAAAAA==</data><key>ReplaceMask</key><data>AAAA//8AAAAAAAAAAA==</data><key>Skip</key><integer>0</integer></dict>" "$C" \
		|| fail "could not add the Safe Mode entry"
	echo "  Booter:Patch:$n $SMC added"
	sum "Safe Mode (Shift held): a new fix for the prohibited sign, not tried on this laptop yet. If the sign still shows, start from the rescue USB (F12)"
fi
# xps-hib1: hibernation resume - DiscardHibernateMap off (Ivy Bridge Insyde only, OpenCore docs), hbfx-ahbm out of
# NVRAM > Add (it made every sleep a hibernation and its hooks fail on 26.x; NVRAM > Delete clears the stored one)
HBG=E09B9297-7928-4440-9AAB-D1F8536FBF0A
if [ "$($PB -c 'Print :Booter:Quirks:DiscardHibernateMap' "$C" 2>/dev/null)" = true ]; then
	plutil -replace Booter.Quirks.DiscardHibernateMap -bool false "$C" || fail "could not set DiscardHibernateMap"
	echo "  Booter:Quirks:DiscardHibernateMap true -> false"
	sum "Hibernation: OpenCore no longer swaps in the old memory map at wake (DiscardHibernateMap off)"
fi
# hib12: no hbfx-ahbm in NVRAM > Add; the test sets it as a boot-arg. It stays in NVRAM > Delete so an old one goes too.
if $PB -c "Print :NVRAM:Add:$HBG:hbfx-ahbm" "$C" >/dev/null 2>&1; then
	$PB -c "Delete :NVRAM:Add:$HBG:hbfx-ahbm" "$C" || fail "could not take out hbfx-ahbm"
	echo "  NVRAM:Add:$HBG:hbfx-ahbm removed"
fi
$PB -c "Print :NVRAM:Delete:$HBG" "$C" >/dev/null 2>&1 || $PB -c "Add :NVRAM:Delete:$HBG array" "$C"
hd=0; i=0
while v=$($PB -c "Print :NVRAM:Delete:$HBG:$i" "$C" 2>/dev/null); do [ "$v" = hbfx-ahbm ] && hd=1; i=$((i + 1)); done
[ $hd = 1 ] || $PB -c "Add :NVRAM:Delete:$HBG:$i string hbfx-ahbm" "$C" || fail "could not add hbfx-ahbm to NVRAM > Delete"
# 2.8.1: Dell's IdeTable dropped (ACPI > Delete), one entry of ours
nrm=0
while di=$(didx "$IDE_COMMENT") && [ -n "$di" ]; do
	plutil -remove "ACPI.Delete.$di" "$C" || fail "could not remove an old IdeTable entry"
	nrm=$((nrm + 1)); [ $nrm -gt 20 ] && fail "IdeTable delete: too many entries"
done
$PB -c "Print :ACPI:Delete" "$C" >/dev/null 2>&1 || plutil -insert ACPI.Delete -array "$C" || fail "no ACPI > Delete list"
n=$(dcount)
[ $nrm = 0 ] && echo "  ACPI:Delete:$n Dell IdeTable dropped (it never loads: needs SAT1)" && \
	sum "Dell ACPI fix: the IdeTable table that never loads is dropped (one ACPI error less at every start)"
plutil -insert "ACPI.Delete.$n" -xml "$IDE_XML" "$C" || fail "could not add the IdeTable delete"
# Thunderbolt stage 2: AppleThunderboltNHI allowed; stages 0 / 1: blocked (the Kernel > Block entry is kept either way)
if [ -n "${XPSSMC_TBSTAGE:-}" ]; then
	i=0; bi=""
	while v=$($PB -c "Print :Kernel:Block:$i:Identifier" "$C" 2>/dev/null); do
		[ "$v" = com.apple.driver.AppleThunderboltNHI ] && bi=$i
		i=$((i + 1))
	done
	bw=true; [ "$XPSSMC_TBSTAGE" -ge 3 ] && bw=false
	if [ -n "$bi" ]; then
		be=$($PB -c "Print :Kernel:Block:$bi:Enabled" "$C")
		if [ "$be" != "$bw" ]; then
			echo "  Kernel:Block:$bi AppleThunderboltNHI block Enabled $be -> $bw"
			plutil -replace "Kernel.Block.$bi.Enabled" -bool $bw "$C" || fail "could not set the AppleThunderboltNHI block"
		fi
	elif [ "$bw" = true ]; then
		echo "  Kernel:Block:$i AppleThunderboltNHI block added"
		plutil -insert "Kernel.Block.$i" -json '{"Arch":"Any","Comment":"Blocked. Thunderbolt driver stays out.","Enabled":true,"Identifier":"com.apple.driver.AppleThunderboltNHI","MaxKernel":"","MinKernel":"","Strategy":"Disable"}' "$C" \
			|| fail "could not add the AppleThunderboltNHI block"
	fi
	case "$XPSSMC_TBSTAGE" in
		0) sum "Thunderbolt: off (USB-C still works)" ;;
		1) sum "Thunderbolt test stage 1: watch (trace + test buttons, the Apple Thunderbolt driver still off)" ;;
		2) sum "Thunderbolt test stage 2: the USB-C port marked Thunderbolt for macOS (SSDT-TBHP + Dell _DSM rename, Dell's hot-plug SMI off), driver still off" ;;
		3) sum "Thunderbolt test stage 3: the Apple Thunderbolt driver on (if it does not start: unplug USB-C, restart)" ;;
		4) sum "Thunderbolt: on (macOS's own Thunderbolt driver)" ;;
	esac
fi
# 2.8.0: XPSBios.efi in Misc > Tools (XPS BIOS menu, Check, Export); the older BIOS tools' entries switched off (files kept)
tcnt() { local i=0; while $PB -c "Print :Misc:Tools:$i" "$C" >/dev/null 2>&1; do i=$((i + 1)); done; echo $i; }
if [ -f "$X/tools/XPSBios.efi" ]; then
	$PB -c "Print :Misc:Tools" "$C" >/dev/null 2>&1 || plutil -insert Misc.Tools -array "$C" || fail "no Misc > Tools list"
	n=$(tcnt); i=0; nrm=0
	while [ $i -lt $n ]; do
		nm=$($PB -c "Print :Misc:Tools:$i:Name" "$C" 2>/dev/null); cm=$($PB -c "Print :Misc:Tools:$i:Comment" "$C" 2>/dev/null)
		case "$cm" in XPSBios*)
			plutil -remove "Misc.Tools.$i" "$C" || fail "could not remove an old XPSBios entry"
			n=$((n - 1)); nrm=$((nrm + 1)); continue ;;
		esac
		# 2.8.1 (owner): XPSBios 1.2 also does what ControlMsrE2 (CPU screen),
		# modGRUBShell (Browse / Topics, checked), RtcRw and Dump Firmware (Export) did - one picker entry is left
		case "$nm" in "BIOS"|"BIOS Read"|"BIOS Apply"|"Full Dump"|"IFR Dump"|"ControlMsrE2"|"modGRUBShell"|"RtcRw"|"Dump Firmware")
			if [ "$($PB -c "Print :Misc:Tools:$i:Enabled" "$C")" = true ]; then
				plutil -replace "Misc.Tools.$i.Enabled" -bool false "$C" || fail "could not switch off the $nm tool"
				echo "  Misc:Tools:$i \"$nm\" Enabled true -> false (XPS BIOS does it, checked against the firmware's forms)"
			fi ;;
		esac
		i=$((i + 1))
	done
	for e in "XPS BIOS||true" "XPS BIOS Check|check|false" "XPS BIOS Export|export|false"; do
		nm=${e%%|*}; ar=${e#*|}; en=${ar#*|}; ar=${ar%%|*}; n=$(tcnt)   # 2.8.1: one entry shown (Check / Export are in its menu)
		plutil -insert "Misc.Tools.$n" -json "{\"Arguments\":\"$ar\",\"Auxiliary\":true,\"Comment\":\"XPSBios: BIOS settings checked against the firmware's own setup forms (backup before every write)\",\"Enabled\":$en,\"Flavour\":\"Auto\",\"FullNvramAccess\":true,\"Name\":\"$nm\",\"Path\":\"XPSBios.efi\",\"RealPath\":true,\"TextMode\":true}" "$C" \
			|| fail "could not add the $nm tool entry"
	done
	[ $nrm = 0 ] && echo "  Misc:Tools: XPS BIOS, XPS BIOS Check, XPS BIOS Export added" || echo "  Misc:Tools: XPS BIOS entries refreshed"
	sum "OpenCore tools: one XPS BIOS entry (press Space in the picker): check, apply, topics, browse, CPU, export, restore; the older BIOS tools are switched off"
fi
# 2.8.8 (owner, 26 Nov 2026): LaptopDump 1.5 X64
# in Misc > Tools - Auxiliary (owner, 26 Nov; Space in the picker shows it), TextMode
# so its text shows over OpenCanopy. An entry from before is taken out and added again at the end (plutil -replace on
# an array item inserts a copy, 1.3.6).
if [ -f "$X/tools/LaptopDump.efi" ]; then
	$PB -c "Print :Misc:Tools" "$C" >/dev/null 2>&1 || plutil -insert Misc.Tools -array "$C" || fail "no Misc > Tools list"
	n=$(tcnt); i=0; had=0; da=true; db=
	while [ $i -lt $n ]; do
		if [ "$($PB -c "Print :Misc:Tools:$i:Path" "$C" 2>/dev/null)" = LaptopDump.efi ]; then
			[ "$($PB -c "Print :Misc:Tools:$i:Auxiliary" "$C" 2>/dev/null)" = false ] && da=false; db=$da
			plutil -remove "Misc.Tools.$i" "$C" || fail "could not take out the old hardware dump entry"
			n=$((n - 1)); had=1; continue
		fi
		i=$((i + 1))
	done
	# dump1 (owner, 23 Dec 2026): Troubleshooting lists it without Space
	[ "$MODE" = debug ] && da=false; [ "$MODE" = release ] && da=true
	plutil -insert "Misc.Tools.$n" -json '{"Arguments":"","Auxiliary":'$da',"Comment":"LaptopDump 1.7.2: reads every chip and firmware it finds, writes files to LAPTOP-DUMP on this partition","Enabled":true,"Flavour":"Auto","FullNvramAccess":false,"Name":"Hardware dump (BIOS, ACPI, EC, PCI, audio)","Path":"LaptopDump.efi","RealPath":false,"TextMode":true}' "$C" \
		|| fail "could not add the hardware dump entry"
	if [ $had = 1 ]; then
		echo "  Misc:Tools:$n hardware dump (LaptopDump.efi) entry refreshed"
	else
		echo "  Misc:Tools:$n hardware dump (LaptopDump.efi) added, Auxiliary $da"
	fi
	if [ "$da" = "$db" ]; then :
	elif [ $da = false ]; then sum "Hardware dump: listed in the start-up picker; it writes LAPTOP-DUMP on the partition it starts from"
	else sum "Hardware dump: in the start-up picker after pressing Space; it writes LAPTOP-DUMP on the partition it starts from"; fi
fi
# autodump1 (owner, 25 Dec 2026): LaptopDumpXPS.efi
# in UEFI > Drivers makes one full dump by itself at the next start and does nothing after that (LAPTOP-DUMP/00-full-done.txt).
# Only with Troubleshooting and XPSSMC_AUTODUMP=1. Normal, or Troubleshooting without it, takes it out again; Keep leaves it.
DUD="$X/drivers/LaptopDumpXPS.efi"; DADD=""; DDROP=""
if [ "$MODE" != keep ] || [ -n "$XPSSMC_AUTODUMP" ]; then
	i=0
	while v=$($PB -c "Print :UEFI:Drivers:$i:Path" "$C" 2>/dev/null); do
		if [ "$v" = LaptopDumpXPS.efi ]; then plutil -remove "UEFI.Drivers.$i" "$C" || fail "could not take out the hardware dump driver"; DDROP=1; continue; fi
		i=$((i + 1))
	done
	[ ! -f "$MP/EFI/OC/Drivers/LaptopDumpXPS.efi" ] || DDROP=1
	if [ "$MODE" = debug ] && [ "$XPSSMC_AUTODUMP" = 1 ]; then
		if [ -f "$DUD" ] && [ $i -gt 0 ]; then
			plutil -insert "UEFI.Drivers.$i" -json '{"Arguments":"","Comment":"One hardware dump by itself, then nothing","Enabled":true,"HideVerbose":false,"LoadEarly":false,"Path":"LaptopDumpXPS.efi"}' "$C" \
				&& [ "$($PB -c "Print :UEFI:Drivers:$i:Path" "$C" 2>/dev/null)" = LaptopDumpXPS.efi ] || fail "could not add the hardware dump driver"
			DADD=1; DDROP=""
			sum "Hardware dump: runs by itself once, at the next start. That start takes several minutes longer and the screen can stay dark; if nothing happens for 10 minutes, hold the power button and start again"
		else sum "Hardware dump at the next start: not set up, it is not in this copy of the installer. Hardware Dump in the start-up picker still works"; fi
	elif [ -n "$DDROP" ]; then sum "Hardware dump at start: switched off"; fi
fi
# uv2 (owner, 31 Dec 2026, about the BIOS setting the undervolt needs): Dell's BIOS switches
# "Overclocking lock" on again at every start. XPSUnlock.efi in UEFI > Drivers switches it off after that, so the next start is open, every
# time. It is there while the undervolt is on and goes with it. Without XPSSMC_UV: what undervolt.conf says; without one it stays as it is.
UKD="$X/drivers/XPSUnlock.efi"; UADD=""; UDROP=""; UKH=""; UKW=${XPSSMC_UV:-}
UVC="/Library/Application Support/XPSSMC/undervolt.conf"
if [ -z "$UKW" ] && [ -f "$UVC" ]; then UKW=on; ! grep -q '^[[:space:]]*on[[:space:]]*=[[:space:]]*0' "$UVC" || UKW=off; fi
if [ "$UKW" = off ] || [ -f "$UKD" ]; then
	i=0
	while v=$($PB -c "Print :UEFI:Drivers:$i:Path" "$C" 2>/dev/null); do
		if [ "$v" = XPSUnlock.efi ]; then plutil -remove "UEFI.Drivers.$i" "$C" || fail "could not take out the undervolt's start-up driver"; UKH=1; continue; fi
		i=$((i + 1))
	done
	if [ "$UKW" != off ] && [ -n "$UKW$UKH" ] && [ $i -gt 0 ]; then
		plutil -insert "UEFI.Drivers.$i" -json '{"Arguments":"","Comment":"Undervolt: Overclocking lock off again at every start","Enabled":true,"HideVerbose":false,"LoadEarly":false,"Path":"XPSUnlock.efi"}' "$C" \
			&& [ "$($PB -c "Print :UEFI:Drivers:$i:Path" "$C" 2>/dev/null)" = XPSUnlock.efi ] || fail "could not add the undervolt's start-up driver"
		UADD=1
		[ -n "$UKH" ] || sum "Undervolt: the BIOS setting it needs now opens by itself at every start, so it works from the second restart on"
	else
		[ -z "$UKH" ] && [ ! -f "$MP/EFI/OC/Drivers/XPSUnlock.efi" ] || UDROP=1
		[ -z "$UKH" ] || sum "Undervolt: off, so Dell's BIOS setting stays as Dell has it again"
	fi
fi
BA=$($PB -c "Print :NVRAM:Add:$G:boot-args" "$C" 2>/dev/null)
NBA=" $BA "
addarg() { case "$NBA" in *" $1 "*) ;; *) NBA="$NBA$1 " ;; esac; }
droparg() {   # drops a word, or every word starting with "$1" when it ends with =
	local out=" " w
	for w in $NBA; do
		case "$1" in
			*=) case "$w" in "$1"*) continue ;; esac ;;
			*) [ "$w" = "$1" ] && continue ;;
		esac
		out="$out$w "
	done
	NBA="$out"
}
case "${XPSSMC_TBSTAGE:-}" in
	0) XPSSMC_TBTEST=0 ;;
	1|2|3|4) XPSSMC_TBTEST=1 ;;
esac
addarg -iosd3v3; addarg rtsxdcib=200
[ "${XPSSMC_TBTEST:-}" = 1 ] && addarg -xpssmc-tbtest
[ "${XPSSMC_TBTEST:-}" = 0 ] && droparg -xpssmc-tbtest
[ "${XPSSMC_RC6:-}" = 1 ] && RC6OFF=0; [ "${XPSSMC_RC6:-}" = 0 ] && RC6OFF=1   # flk1
[ "${RC6OFF:-}" = 1 ] && addarg forceRenderStandby=0
[ "${RC6OFF:-}" = 0 ] && droparg forceRenderStandby=
# gfxargs1 (17 Dec): the pane's Debug-view graphics switches put WhateverGreen boot flags in boot-args; they override the
# set's IGPU properties (igfxrpsc=1 undid the flicker fix rps-control 0). A graphics set clears them; Keep still drops the
# backlight flags that never ship on this laptop (-igfxblt pins the backlight on Sunrise Point; -igfxbls goes with it).
GA0="$NBA"
if [ "$GSEL" != keep ]; then
	for a in igfxrpsc= -igfxblr -igfxblt -igfxbls -igfxmlr igfxagdc= -igfxtypec -igfxvesa -igfxhdmidivs -igfxnohdmi; do droparg "$a"; done
else
	droparg -igfxblr; droparg -igfxblt   # bkl1: never on Sunrise Point; the smoother (-igfxbls) is right here and stays
	droparg -igfxtypec                   # usbc1: con2-type makes USB-C DisplayPort; this flag only undoes a WhateverGreen patch
	# gfx8b: one source per setting. The flag goes only where the set already says the same (the pane's igfxrpsc=0
	# "RPS off" beats rps-control 1 and stays)
	case " $NBA " in
		*" igfxrpsc=1 "*) [ "$(gget rps-control)" = AQAAAA== ] && droparg igfxrpsc= ;;
		*" igfxrpsc=0 "*) [ "$(gget rps-control)" = AAAAAA== ] && droparg igfxrpsc= ;;
	esac
	[ "$(gget enable-backlight-smoother)" = AQAAAA== ] && droparg -igfxbls
fi
case " $GA0 " in *" -igfxblr "*|*" -igfxblt "*) sum "Brightness: the pane's Coffee Lake brightness switches taken out of the startup options" ;; esac   # bkl1
[ "$(echo $GA0)" != "$(echo $NBA)" ] && sum "Graphics: the pane's Debug graphics switches taken out of the startup options"
if [ "$GSEL" != keep ]; then   # gfxp1b: the shipped baseline; the pane's Keep Online / Full Mode Set switches can take these out
	GA1="$NBA"; addarg igfxonln=1; addarg igfxfcms=1
	[ "$GA1" != "$NBA" ] && sum "Graphics: keep-online and full mode set start-up options put back"
fi
[ "$OSV" = keep ] || droparg -igfxsklaskbl   # osv1: macOS 12 and older use the Kaby Lake graphics drivers like 13 and later do
[ $OSKBL = 1 ] && addarg -igfxsklaskbl
droparg hbfx-ahbm=; droparg -xpssmc-hib    # hib12
[ $HIBT = 1 ] && { addarg hbfx-ahbm=5; addarg -xpssmc-hib; }
[ "${XPSSMC_BTA2DP:-}" = 1 ] && addarg -btlfxa2dpcheck    # bt1
[ "${XPSSMC_BTA2DP:-}" = 0 ] && droparg -btlfxa2dpcheck
[ "$MUS" = on ] && droparg -xmusicoff              # music1
[ -n "$CASL" ] && { droparg -casyncxoff; droparg -casyncoff; droparg -scwoff; }    # casync3: picked means on
# addons1: only the words the add-ons own. Picked means on, so each one's own off switch goes
if [ "$AOE" = on ]; then droparg -isseppoff; droparg issepp_ac_p=; droparg issepp_bat_p=
	case "$AOCPU" in balanced) addarg issepp_ac_p=128 ;; battery) addarg issepp_ac_p=192; addarg issepp_bat_p=192 ;; esac
elif [ "$AOEW" = on ]; then droparg issepp_ac_p=; droparg issepp_bat_p=; fi
if [ "$AOB" = on ]; then droparg -ibtoff; droparg -ibtupatchoff; [ $AOBP = 0 ] || addarg -ibtupatchoff
elif [ "$AOBW" = on ]; then droparg -ibtupatchoff; fi
[ "$AOH" != on ] || droparg -iahdaoff
if [ "$AOW" = on ]; then droparg -ibtwakeoff; addarg -ibtnoreenum    # btw1
elif [ "$AOWB" = on ]; then droparg -ibtnoreenum; fi
TSB="${XPSSMC_TOUCH:-keep}"; [ "${XPSSMC_TSGEST:-}" = 1 ] && TSB=voodoo   # tsd1 v2: same mapping as the touch section
case "$TSB" in                                # tsd1: XPSSMC takes VoodooI2C off the USB touchscreen before sleep
	voodood) droparg -xpssmc-notsdetach; addarg -xpssmc-tsdetach ;;                    # tsd2
	native|voodoo|voodoond) droparg -xpssmc-notsdetach; droparg -xpssmc-tsdetach ;;
esac
if [ "$MODE" = debug ]; then
	for a in $DBGARGS; do addarg "$a"; done
	# text1 (31 Dec 2026, bundle 204257): with -v every kernel line is drawn on the 4K panel before the kernel goes on
	# (start-up disk found after 27 s instead of 2, screen ready after 151 s instead of 15). The lines reach the log
	# without it, so Troubleshooting no longer shows the text unless it is asked for
	if [ "${XPSSMC_BOOTTEXT:-0}" = 1 ]; then addarg -v; else droparg -v; fi
elif [ "$MODE" = release ]; then
	for a in -v debug= -dbgenhiolog -dbgenhdbg -liludbgall; do droparg "$a"; done
fi
case "$NBA" in   # quiet1: -liludbgall is the one flag; our driver, apps and tools log only with it
	*" -liludbgall "*) droparg msgbuf=; addarg msgbuf=1048576 ;;
	*) droparg msgbuf= ;;
esac   # msg1: our drivers' lines stay in dmesg (1 MB is the kernel's limit)
# dbgenh1 (17 Dec): DebugEnhancer only on Debug installs (Release: off; Keep: unchanged)
case "$MODE" in debug|release)
	DEV=false; [ "$MODE" = debug ] && DEV=true; i=0
	while p=$($PB -c "Print :Kernel:Add:$i:BundlePath" "$C" 2>/dev/null); do
		if [ "$p" = DebugEnhancer.kext ] && [ "$($PB -c "Print :Kernel:Add:$i:Enabled" "$C")" != "$DEV" ]; then
			plutil -replace "Kernel.Add.$i.Enabled" -bool $DEV "$C" || fail "could not set DebugEnhancer"
			[ $DEV = true ] && sum "DebugEnhancer: on (Debug install)" || sum "DebugEnhancer: off (Release install)"
		fi
		i=$((i + 1))
	done ;;
esac
NBA=$(echo $NBA)
if [ "$NBA" != "$BA" ]; then
	sum "Startup options (boot-args) changed"
	case " $NBA " in *" -xpssmc-tbtest "*) case " $BA " in *" -xpssmc-tbtest "*) ;; *) [ "${XPSSMC_TBSTAGE:-}" = 4 ] || sum "Thunderbolt test buttons: on" ;; esac ;; esac
	case " $NBA " in *" -btlfxa2dpcheck "*) case " $BA " in *" -btlfxa2dpcheck "*) ;; *) sum "Bluetooth: AirPods sound fix on" ;; esac ;;
		*) case " $BA " in *" -btlfxa2dpcheck "*) sum "Bluetooth: AirPods sound fix off" ;; esac ;; esac   # bt1
	case " $NBA " in *" -xpssmc-tsdetach "*) case " $BA " in *" -xpssmc-tsdetach "*) ;; *) sum "Touchscreen: VoodooI2C leaves the touchscreen before sleep (test; it caused restarts)" ;; esac ;;
		*) case " $BA " in *" -xpssmc-tsdetach "*) sum "Touchscreen: VoodooI2C stays on the touchscreen during sleep" ;; esac ;; esac   # tsd2
	case " $NBA " in *" forceRenderStandby=0 "*) case " $BA " in *" forceRenderStandby=0 "*) ;; *) sum "Graphics: render standby off (test)" ;; esac ;;
		*) case " $BA " in *" forceRenderStandby=0 "*) sum "Graphics: render standby back on" ;; esac ;; esac   # flk1
	echo "  boot-args: $BA"
	echo "          -> $NBA"
	plutil -replace "NVRAM.Add.$G.boot-args" -string "$NBA" "$C" || fail "could not set boot-args"
else
	echo "  boot-args: unchanged ($BA)"
fi
if [ "$MODE" != keep ]; then
	if [ "$MODE" = debug ]; then tg=67; ad=true; dl=2147483650; else tg=0; ad=false; dl=0; fi
	if [ "$MODE" != debug ]; then sum "Detailed logging: off"
	elif [ "${XPSSMC_BOOTTEXT:-0}" = 1 ]; then sum "Detailed logging: on (log file on the EFI partition, startup text: starts take minutes)"
	else sum "Detailed logging: on (log file on the EFI partition, no startup text)"; fi
	echo "  Misc > Debug: Target $($PB -c 'Print :Misc:Debug:Target' "$C") -> $tg, AppleDebug / ApplePanic -> $ad, DisplayLevel -> $dl"
	plutil -replace Misc.Debug.Target -integer $tg "$C" && plutil -replace Misc.Debug.AppleDebug -bool $ad "$C" && \
		plutil -replace Misc.Debug.ApplePanic -bool $ad "$C" && plutil -replace Misc.Debug.DisplayLevel -integer $dl "$C" \
		|| fail "could not set Misc > Debug"
fi
# 1.3.5: the Thunderbolt test stage this config boots, for the settings pane (read back from the config itself)
TBS=0
case " $NBA " in *" -xpssmc-tbtest "*) TBS=1 ;; esac
if [ $TBS = 1 ]; then
	hi=$(aidx SSDT-TBHP.aml)
	[ -n "$hi" ] && [ "$($PB -c "Print :ACPI:Add:$hi:Enabled" "$C")" = true ] && TBS=2
	i=0
	while v=$($PB -c "Print :Kernel:Block:$i:Identifier" "$C" 2>/dev/null); do
		[ "$v" = com.apple.driver.AppleThunderboltNHI ] && [ "$($PB -c "Print :Kernel:Block:$i:Enabled" "$C")" = false ] && TBS=3
		i=$((i + 1))
	done
	ni=$(aidx SSDT-TBNAT.aml)
	[ $TBS = 3 ] && [ -n "$ni" ] && [ "$($PB -c "Print :ACPI:Add:$ni:Enabled" "$C")" = true ] && TBS=4
fi
plutil -replace "NVRAM.Add.$G.xpssmc-config" -string "$MODE $(date '+%Y-%m-%d %H:%M') Thunderbolt stage $TBS graphics $(gnow)" "$C" \
	|| fail "could not set xpssmc-config"   # 2.8.8: + the graphics set (the installer's pop-up starts on it)
for key in boot-args xpssmc-config; do
	have=0; i=0
	while v=$($PB -c "Print :NVRAM:Delete:$G:$i" "$C" 2>/dev/null); do [ "$v" = "$key" ] && have=1; i=$((i + 1)); done
	[ $have = 1 ] || plutil -insert "NVRAM.Delete.$G.$i" -string "$key" "$C" || fail "could not add $key to NVRAM Delete"
done
plutil -lint "$C" >/dev/null || fail "the edited config.plist does not parse ($C)"
# ocv1 (1530l contract): OpenCore's own ocvalidate on the final config.plist, before anything is written.
# One line: OCV<TAB>rc<TAB>version<TAB>first error or ok. rc 1 stops unless EFI5920G_OCV_FORCE=1; rc 2 = can't run here.
# ocv2 (17 Dec): the config on the partition can be older than OpenCore 1.0.9; fill in the keys 1.0.9 expects at the
# values OpenCore already used for a missing key (false / 0 / empty, a few modes at their default), so nothing changes
ocput() { case "$2" in bool) plutil -insert "$1" -bool false "$C" ;; integer) plutil -insert "$1" -integer 0 "$C" ;;
	string) plutil -insert "$1" -string "$3" "$C" ;; data) plutil -insert "$1" -data "" "$C" ;;
	array) plutil -insert "$1" -json '[]' "$C" ;; dict) plutil -insert "$1" -json '{}' "$C" ;; *) return 1 ;; esac 2>/dev/null; }
ocfill() {
	local p t v pre rest i n=0 TAB
	TAB=$(printf '\t')
	while IFS="$TAB" read -r p t v; do
		case "$p" in
		*'.*.'*) pre=${p%%.\**}; rest=${p#*.\*.}; i=0
			while plutil -extract "$pre.$i" xml1 -o /dev/null "$C" 2>/dev/null; do
				if plutil -extract "$pre.$i" xml1 -o - "$C" 2>/dev/null | sed -n 4p | grep -q '<dict' \
					&& ! plutil -extract "$pre.$i.$rest" xml1 -o /dev/null "$C" 2>/dev/null; then ocput "$pre.$i.$rest" "$t" "$v" && n=$((n + 1)); fi
				i=$((i + 1))
			done ;;
		*) plutil -extract "$p" xml1 -o /dev/null "$C" 2>/dev/null || { ocput "$p" "$t" "$v" && n=$((n + 1)); } ;;
		esac
	done <<'OCKEYS'
ACPI	dict	
ACPI.Add	array	
ACPI.Add.*.Comment	string	
ACPI.Add.*.Enabled	bool	
ACPI.Add.*.Path	string	
ACPI.Delete	array	
ACPI.Delete.*.All	bool	
ACPI.Delete.*.Comment	string	
ACPI.Delete.*.Enabled	bool	
ACPI.Delete.*.OemTableId	data	
ACPI.Delete.*.TableLength	integer	
ACPI.Delete.*.TableSignature	data	
ACPI.Patch	array	
ACPI.Patch.*.Base	string	
ACPI.Patch.*.BaseSkip	integer	
ACPI.Patch.*.Comment	string	
ACPI.Patch.*.Count	integer	
ACPI.Patch.*.Enabled	bool	
ACPI.Patch.*.Find	data	
ACPI.Patch.*.Limit	integer	
ACPI.Patch.*.Mask	data	
ACPI.Patch.*.OemTableId	data	
ACPI.Patch.*.Replace	data	
ACPI.Patch.*.ReplaceMask	data	
ACPI.Patch.*.Skip	integer	
ACPI.Patch.*.TableLength	integer	
ACPI.Patch.*.TableSignature	data	
ACPI.Quirks	dict	
ACPI.Quirks.FadtEnableReset	bool	
ACPI.Quirks.NormalizeHeaders	bool	
ACPI.Quirks.RebaseRegions	bool	
ACPI.Quirks.ResetHwSig	bool	
ACPI.Quirks.ResetLogoStatus	bool	
ACPI.Quirks.SyncTableIds	bool	
Booter	dict	
Booter.MmioWhitelist	array	
Booter.MmioWhitelist.*.Address	integer	
Booter.MmioWhitelist.*.Comment	string	
Booter.MmioWhitelist.*.Enabled	bool	
Booter.Patch	array	
Booter.Patch.*.Arch	string	
Booter.Patch.*.Comment	string	
Booter.Patch.*.Count	integer	
Booter.Patch.*.Enabled	bool	
Booter.Patch.*.Find	data	
Booter.Patch.*.Identifier	string	
Booter.Patch.*.Limit	integer	
Booter.Patch.*.Mask	data	
Booter.Patch.*.Replace	data	
Booter.Patch.*.ReplaceMask	data	
Booter.Patch.*.Skip	integer	
Booter.Quirks	dict	
Booter.Quirks.AllowRelocationBlock	bool	
Booter.Quirks.AvoidRuntimeDefrag	bool	
Booter.Quirks.ClearTaskSwitchBit	bool	
Booter.Quirks.DevirtualiseMmio	bool	
Booter.Quirks.DisableSingleUser	bool	
Booter.Quirks.DisableVariableWrite	bool	
Booter.Quirks.DiscardHibernateMap	bool	
Booter.Quirks.EnableSafeModeSlide	bool	
Booter.Quirks.EnableWriteUnprotector	bool	
Booter.Quirks.FixupAppleEfiImages	bool	
Booter.Quirks.ForceBooterSignature	bool	
Booter.Quirks.ForceExitBootServices	bool	
Booter.Quirks.ProtectMemoryRegions	bool	
Booter.Quirks.ProtectSecureBoot	bool	
Booter.Quirks.ProtectUefiServices	bool	
Booter.Quirks.ProvideCustomSlide	bool	
Booter.Quirks.ProvideMaxSlide	integer	
Booter.Quirks.RebuildAppleMemoryMap	bool	
Booter.Quirks.ResizeAppleGpuBars	integer	
Booter.Quirks.SetupVirtualMap	bool	
Booter.Quirks.SignalAppleOS	bool	
Booter.Quirks.SyncRuntimePermissions	bool	
DeviceProperties	dict	
DeviceProperties.Add	dict	
DeviceProperties.Delete	dict	
Kernel	dict	
Kernel.Add	array	
Kernel.Add.*.Arch	string	
Kernel.Add.*.BundlePath	string	
Kernel.Add.*.Comment	string	
Kernel.Add.*.Enabled	bool	
Kernel.Add.*.ExecutablePath	string	
Kernel.Add.*.MaxKernel	string	
Kernel.Add.*.MinKernel	string	
Kernel.Add.*.PlistPath	string	
Kernel.Block	array	
Kernel.Block.*.Arch	string	
Kernel.Block.*.Comment	string	
Kernel.Block.*.Enabled	bool	
Kernel.Block.*.Identifier	string	
Kernel.Block.*.MaxKernel	string	
Kernel.Block.*.MinKernel	string	
Kernel.Block.*.Strategy	string	
Kernel.Emulate	dict	
Kernel.Emulate.Cpuid1Data	data	
Kernel.Emulate.Cpuid1Mask	data	
Kernel.Emulate.DummyPowerManagement	bool	
Kernel.Emulate.MaxKernel	string	
Kernel.Emulate.MinKernel	string	
Kernel.Force	array	
Kernel.Force.*.Arch	string	
Kernel.Force.*.BundlePath	string	
Kernel.Force.*.Comment	string	
Kernel.Force.*.Enabled	bool	
Kernel.Force.*.ExecutablePath	string	
Kernel.Force.*.Identifier	string	
Kernel.Force.*.MaxKernel	string	
Kernel.Force.*.MinKernel	string	
Kernel.Force.*.PlistPath	string	
Kernel.Patch	array	
Kernel.Patch.*.Arch	string	
Kernel.Patch.*.Base	string	
Kernel.Patch.*.Comment	string	
Kernel.Patch.*.Count	integer	
Kernel.Patch.*.Enabled	bool	
Kernel.Patch.*.Find	data	
Kernel.Patch.*.Identifier	string	
Kernel.Patch.*.Limit	integer	
Kernel.Patch.*.Mask	data	
Kernel.Patch.*.MaxKernel	string	
Kernel.Patch.*.MinKernel	string	
Kernel.Patch.*.Replace	data	
Kernel.Patch.*.ReplaceMask	data	
Kernel.Patch.*.Skip	integer	
Kernel.Quirks	dict	
Kernel.Quirks.AppleCpuPmCfgLock	bool	
Kernel.Quirks.AppleXcpmCfgLock	bool	
Kernel.Quirks.AppleXcpmExtraMsrs	bool	
Kernel.Quirks.AppleXcpmForceBoost	bool	
Kernel.Quirks.CustomPciSerialDevice	bool	
Kernel.Quirks.CustomSMBIOSGuid	bool	
Kernel.Quirks.DisableIoMapper	bool	
Kernel.Quirks.DisableIoMapperMapping	bool	
Kernel.Quirks.DisableLinkeditJettison	bool	
Kernel.Quirks.DisableRtcChecksum	bool	
Kernel.Quirks.ExtendBTFeatureFlags	bool	
Kernel.Quirks.ExternalDiskIcons	bool	
Kernel.Quirks.ForceAquantiaEthernet	bool	
Kernel.Quirks.ForceSecureBootScheme	bool	
Kernel.Quirks.IncreasePciBarSize	bool	
Kernel.Quirks.LapicKernelPanic	bool	
Kernel.Quirks.LegacyCommpage	bool	
Kernel.Quirks.PanicNoKextDump	bool	
Kernel.Quirks.PowerTimeoutKernelPanic	bool	
Kernel.Quirks.ProvideCurrentCpuInfo	bool	
Kernel.Quirks.SetApfsTrimTimeout	integer	
Kernel.Quirks.ThirdPartyDrives	bool	
Kernel.Quirks.XhciPortLimit	bool	
Kernel.Scheme	dict	
Kernel.Scheme.CustomKernel	bool	
Kernel.Scheme.FuzzyMatch	bool	
Kernel.Scheme.KernelArch	string	Auto
Kernel.Scheme.KernelCache	string	Auto
Misc	dict	
Misc.BlessOverride	array	
Misc.Boot	dict	
Misc.Boot.ConsoleAttributes	integer	
Misc.Boot.HibernateMode	string	None
Misc.Boot.HibernateSkipsPicker	bool	
Misc.Boot.HideAuxiliary	bool	
Misc.Boot.InstanceIdentifier	string	
Misc.Boot.LauncherOption	string	Disabled
Misc.Boot.LauncherPath	string	Default
Misc.Boot.PickerAttributes	integer	
Misc.Boot.PickerAudioAssist	bool	
Misc.Boot.PickerMode	string	Builtin
Misc.Boot.PickerVariant	string	Auto
Misc.Boot.PollAppleHotKeys	bool	
Misc.Boot.ShowPicker	bool	
Misc.Boot.TakeoffDelay	integer	
Misc.Boot.Timeout	integer	
Misc.Debug	dict	
Misc.Debug.AppleDebug	bool	
Misc.Debug.ApplePanic	bool	
Misc.Debug.DisableWatchDog	bool	
Misc.Debug.DisplayDelay	integer	
Misc.Debug.DisplayLevel	integer	
Misc.Debug.LogModules	string	*
Misc.Debug.SysReport	bool	
Misc.Debug.Target	integer	
Misc.Entries	array	
Misc.Entries.*.Arguments	string	
Misc.Entries.*.Auxiliary	bool	
Misc.Entries.*.Comment	string	
Misc.Entries.*.Enabled	bool	
Misc.Entries.*.Flavour	string	
Misc.Entries.*.Name	string	
Misc.Entries.*.Path	string	
Misc.Entries.*.TextMode	bool	
Misc.Security	dict	
Misc.Security.AllowSetDefault	bool	
Misc.Security.ApECID	integer	
Misc.Security.AuthRestart	bool	
Misc.Security.BlacklistAppleUpdate	bool	
Misc.Security.DmgLoading	string	Signed
Misc.Security.EnablePassword	bool	
Misc.Security.ExposeSensitiveData	integer	
Misc.Security.HaltLevel	integer	
Misc.Security.PasswordHash	data	
Misc.Security.PasswordSalt	data	
Misc.Security.ScanPolicy	integer	
Misc.Security.SecureBootModel	string	
Misc.Security.Vault	string	Optional
Misc.Serial	dict	
Misc.Serial.Init	bool	
Misc.Serial.Override	bool	
Misc.Tools	array	
Misc.Tools.*.Arguments	string	
Misc.Tools.*.Auxiliary	bool	
Misc.Tools.*.Comment	string	
Misc.Tools.*.Enabled	bool	
Misc.Tools.*.Flavour	string	
Misc.Tools.*.FullNvramAccess	bool	
Misc.Tools.*.Name	string	
Misc.Tools.*.Path	string	
Misc.Tools.*.RealPath	bool	
Misc.Tools.*.TextMode	bool	
NVRAM	dict	
NVRAM.Add	dict	
NVRAM.Delete	dict	
NVRAM.LegacyOverwrite	bool	
NVRAM.LegacySchema	dict	
NVRAM.WriteFlash	bool	
PlatformInfo	dict	
UEFI	dict	
UEFI.APFS	dict	
UEFI.APFS.EnableJumpstart	bool	
UEFI.APFS.GlobalConnect	bool	
UEFI.APFS.HideVerbose	bool	
UEFI.APFS.JumpstartHotPlug	bool	
UEFI.APFS.MinDate	integer	
UEFI.APFS.MinVersion	integer	
UEFI.AppleInput	dict	
UEFI.AppleInput.AppleEvent	string	Builtin
UEFI.AppleInput.CustomDelays	bool	
UEFI.AppleInput.GraphicsInputMirroring	bool	
UEFI.AppleInput.KeyInitialDelay	integer	
UEFI.AppleInput.KeySubsequentDelay	integer	
UEFI.AppleInput.PointerDwellClickTimeout	integer	
UEFI.AppleInput.PointerDwellDoubleClickTimeout	integer	
UEFI.AppleInput.PointerDwellRadius	integer	
UEFI.AppleInput.PointerPollMask	integer	
UEFI.AppleInput.PointerPollMax	integer	
UEFI.AppleInput.PointerPollMin	integer	
UEFI.AppleInput.PointerSpeedDiv	integer	
UEFI.AppleInput.PointerSpeedMul	integer	
UEFI.AppleInput.SimpleTextInputEx	string	Disabled
UEFI.Audio	dict	
UEFI.Audio.AudioCodec	integer	
UEFI.Audio.AudioDevice	string	
UEFI.Audio.AudioOutMask	integer	
UEFI.Audio.AudioSupport	bool	
UEFI.Audio.DisconnectHda	bool	
UEFI.Audio.MaximumGain	integer	
UEFI.Audio.MinimumAssistGain	integer	
UEFI.Audio.MinimumAudibleGain	integer	
UEFI.Audio.PlayChime	string	Auto
UEFI.Audio.ResetTrafficClass	bool	
UEFI.Audio.SetupDelay	integer	
UEFI.ConnectDrivers	bool	
UEFI.Drivers	array	
UEFI.Drivers.*.Arguments	string	
UEFI.Drivers.*.Comment	string	
UEFI.Drivers.*.Enabled	bool	
UEFI.Drivers.*.HideVerbose	bool	
UEFI.Drivers.*.LoadEarly	bool	
UEFI.Drivers.*.Path	string	
UEFI.Input	dict	
UEFI.Input.KeyFiltering	bool	
UEFI.Input.KeyForgetThreshold	integer	
UEFI.Input.KeySupport	bool	
UEFI.Input.KeySupportMode	string	Auto
UEFI.Input.KeySwap	bool	
UEFI.Input.PointerSupport	bool	
UEFI.Input.PointerSupportMode	string	
UEFI.Input.TimerResolution	integer	
UEFI.Output	dict	
UEFI.Output.ClearScreenOnModeSwitch	bool	
UEFI.Output.ConsoleFont	string	
UEFI.Output.ConsoleMode	string	
UEFI.Output.DirectGopRendering	bool	
UEFI.Output.ForceResolution	bool	
UEFI.Output.GopBurstMode	bool	
UEFI.Output.GopPassThrough	string	Disabled
UEFI.Output.IgnoreTextInGraphics	bool	
UEFI.Output.InitialMode	string	Auto
UEFI.Output.ProvideConsoleGop	bool	
UEFI.Output.ReconnectGraphicsOnConnect	bool	
UEFI.Output.ReconnectOnResChange	bool	
UEFI.Output.ReplaceTabWithSpace	bool	
UEFI.Output.Resolution	string	Max
UEFI.Output.SanitiseClearScreen	bool	
UEFI.Output.TextRenderer	string	BuiltinGraphics
UEFI.Output.UIScale	integer	
UEFI.Output.UgaPassThrough	bool	
UEFI.ProtocolOverrides	dict	
UEFI.ProtocolOverrides.AppleAudio	bool	
UEFI.ProtocolOverrides.AppleBootPolicy	bool	
UEFI.ProtocolOverrides.AppleDebugLog	bool	
UEFI.ProtocolOverrides.AppleEg2Info	bool	
UEFI.ProtocolOverrides.AppleFramebufferInfo	bool	
UEFI.ProtocolOverrides.AppleImageConversion	bool	
UEFI.ProtocolOverrides.AppleImg4Verification	bool	
UEFI.ProtocolOverrides.AppleKeyMap	bool	
UEFI.ProtocolOverrides.AppleRtcRam	bool	
UEFI.ProtocolOverrides.AppleSecureBoot	bool	
UEFI.ProtocolOverrides.AppleSmcIo	bool	
UEFI.ProtocolOverrides.AppleUserInterfaceTheme	bool	
UEFI.ProtocolOverrides.DataHub	bool	
UEFI.ProtocolOverrides.DeviceProperties	bool	
UEFI.ProtocolOverrides.FirmwareVolume	bool	
UEFI.ProtocolOverrides.HashServices	bool	
UEFI.ProtocolOverrides.OSInfo	bool	
UEFI.ProtocolOverrides.PciIo	bool	
UEFI.ProtocolOverrides.UnicodeCollation	bool	
UEFI.Quirks	dict	
UEFI.Quirks.ActivateHpetSupport	bool	
UEFI.Quirks.DisableSecurityPolicy	bool	
UEFI.Quirks.EnableVectorAcceleration	bool	
UEFI.Quirks.EnableVmx	bool	
UEFI.Quirks.ExitBootServicesDelay	integer	
UEFI.Quirks.ForceOcWriteFlash	bool	
UEFI.Quirks.ForgeUefiSupport	bool	
UEFI.Quirks.IgnoreInvalidFlexRatio	bool	
UEFI.Quirks.ReleaseUsbOwnership	bool	
UEFI.Quirks.ReloadOptionRoms	bool	
UEFI.Quirks.RequestBootVarRouting	bool	
UEFI.Quirks.ResizeGpuBars	integer	
UEFI.Quirks.ResizeUsePciRbIo	bool	
UEFI.Quirks.ShimRetainProtocol	bool	
UEFI.Quirks.TscSyncTimeout	integer	
UEFI.Quirks.UnblockFsConnect	bool	
UEFI.ReservedMemory	array	
UEFI.ReservedMemory.*.Address	integer	
UEFI.ReservedMemory.*.Comment	string	
UEFI.ReservedMemory.*.Enabled	bool	
UEFI.ReservedMemory.*.Size	integer	
UEFI.ReservedMemory.*.Type	string	
UEFI.Unload	array	
OCKEYS
	[ "$(plutil -extract UEFI.Output.InitialMode raw -o - "$C" 2>/dev/null)" = "" ] && plutil -replace UEFI.Output.InitialMode -string Auto "$C" 2>/dev/null && n=$((n + 1))
	echo "  config.plist: $n settings OpenCore 1.0.9 expects were added, at the values it already used"
	[ $n -gt 0 ] && sum "OpenCore 1.0.9 settings: $n missing ones added (same behaviour as before)"
	return 0
}
ocvp() { printf 'OCV\t%s\t%s\t%s\n' "$1" "$2" "$3"; [ "$GUI" = 1 ] && printf 'OCV\t%s\t%s\t%s\n' "$1" "$2" "$3" >&3; return 0; }
OV=""
[ -f "$MP/EFI/OC/OC-VERSION" ] && OV=$(head -n 1 "$MP/EFI/OC/OC-VERSION" | tr -cd '0-9.')
if [ -n "$OCCOPY" ]; then OV=${OCV%%-*}       # the OpenCore copied with this config
elif [ -z "$OV" ]; then case "$NOWB" in DEBUG|RELEASE|OLD-DEBUG|OLD-RELEASE) OV=${OCV%%-*} ;; esac; fi
OVB=""
[ -n "$OV" ] && for d in "$X/ocvalidate/$OV"; do    # img1: a private copy: macOS may not start it from a downloaded disk image
	[ -f "$d/ocvalidate" ] && cp -X "$d/ocvalidate" "$T/ocvalidate" && chmod 755 "$T/ocvalidate" && { OVB="$T/ocvalidate"; break; }; done
if [ -z "$OV" ]; then
	ocvp 2 "?" "OpenCore version on the partition not known"; sum "Config check (ocvalidate): skipped - the OpenCore version on the partition is not known"
elif [ -z "$OVB" ]; then
	ocvp 2 "$OV" "no ocvalidate for OpenCore $OV here"; sum "Config check (ocvalidate): skipped - no checker for OpenCore $OV in this copy"
else
	OVO=$("$OVB" "$C" 2>&1); r=$?
	if [ $r != 0 ] && [ "$OV" = 1.0.9 ] && printf '%s\n' "$OVO" | grep -q -E '^OCS: Missing key|InitialMode is illegal'; then
		ocfill; plutil -lint "$C" >/dev/null || fail "the config.plist does not parse after adding the OpenCore 1.0.9 settings"
		OVO=$("$OVB" "$C" 2>&1); r=$?
	fi
	if [ $r = 0 ]; then ocvp 0 "$OV" ok; sum "Config check (ocvalidate $OV): no problems"
	# ocv3 (17 Dec): ocvalidate exits 255 on an unreadable config ("Failed to read" / "Invalid config"): that is rc 1
	elif [ $r -ge 126 ] && ! printf '%s\n' "$OVO" | grep -q -E 'Failed to read|Invalid config'; then ocvp 2 "$OV" "ocvalidate can't run on this Mac (code $r)"; sum "Config check (ocvalidate): skipped - it can't run on this Mac"
	else
		e=$(printf '%s\n' "$OVO" | grep -v -E '^(NOTE|Serialisation returns|Check[A-Za-z]* returns|Completed|Done)|^[[:space:]]*$' | head -n 1 | tr '\t' ' ' | cut -c1-200)
		[ -n "$e" ] || e="ocvalidate returned $r"
		ocvp 1 "$OV" "$e"
		echo "$OVO" | head -n 40
		if [ "${XPSSMC_PLAN_ONLY:-0}" = 1 ]; then sum "Config check (ocvalidate $OV): PROBLEM - $e (installing will stop unless you choose Deploy Anyway)"
		elif [ "${EFI5920G_OCV_FORCE:-0}" = 1 ] || [ "${XPSSMC_OCV_FORCE:-0}" = 1 ]; then sum "Config check (ocvalidate $OV): problem, installing anyway as asked - $e"
		else fail "OpenCore's check (ocvalidate) found a problem in the new config.plist: $e"; fi
	fi
fi
echo "  everything else in config.plist: unchanged"
[ -n "$SUMMARY" ] || sum "Nothing needs changing: this EFI already has everything"
# ax3: the way round a failed macOS update, shown with every plan while the AirDrop driver is the choice
case " $($PB -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null) " in *" wlmode=airdrop "*)
	WUPD="Before you update macOS: pick the Standard Wi-Fi driver here, install and restart. With the AirDrop driver on, the update can fail"    # airdrop3: said again at the end
	sum "$WUPD" ;; esac
# aside1 v3: private leftovers (chat exports, dumps with serials) that this install moves off the partition
ASP="/Library/Application Support/XPSSMC/Set aside"; ASL=""
for f in "$MP"/EFI/OC/*.json "$MP"/EFI/OC/Kexts/*.json "$MP"/EFI/OC/dumps "$MP"/EFI/OC/nvram*.bin; do
	[ -e "$f" ] && [ ! -L "$f" ] || continue
	ASL="$ASL${f#"$MP"/EFI/}
"
done
[ -n "$ASL" ] && sum "Private leftovers move off the EFI partition into $ASP (kept, admins only): $(printf '%s' "$ASL" | tr '\n' ' ')"
sum "Everything else stays as it is; the current EFI is backed up first"
if [ "${XPSSMC_PLAN_ONLY:-0}" = 1 ]; then prog 100 "Plan ready."; printf "%s" "$SUMMARY" >&3; exit 0; fi
[ "$GUI" = 1 ] && printf "What changes:\n%s\n" "$SUMMARY" >&3   # the one-button app shows it in Details
echo
if [ "${XPSSMC_YES:-0}" != 1 ]; then
	printf "Save a copy of the EFI, then make these changes on %s? Type y to go ahead, or press Return to stop: " "$ESP"; read -r a
	[ "$a" = "y" ] || [ "$a" = "Y" ] || { echo "Stopped. Nothing was changed."; exit 0; }
fi
# esp1 (17 Dec; owner's install stopped): Wi-Fi driver kexts only when picked, free space
# checked before anything is written, and (rb below) the saved EFI put back by itself when a copy fails
kb() { [ -e "$1" ] && du -sk "$1" 2>/dev/null | cut -f1 || echo 0; }
wpicked() { local i; i=$(cfgk "$1") || return 1; [ "$(plutil -extract "Kernel.Add.$i.Enabled" raw -o - "$C" 2>/dev/null)" = true ] && return 0
	case "$(plutil -extract "Kernel.Add.$i.Comment" raw -o - "$C" 2>/dev/null)" in *"(add-on "*" off)"*) return 0 ;; esac; return 1; }    # addons1: pushed aside by a test add-on, so it stays
WADD=""; WDROP=""
if [ -d "$X/kexts/wifi6" ]; then for s in "$X"/kexts/wifi6/*.kext; do b=${s##*/}
	if wpicked "$b"; then WADD="$WADD $b"; elif [ -d "$MP/EFI/OC/Kexts/$b" ]; then WDROP="$WDROP $b"; fi; done; fi
NEED=0; FREED=0
addkb() { NEED=$((NEED + $(kb "$1"))); [ -e "$2" ] && FREED=$((FREED + $(kb "$2"))); return 0; }
for k in $COPY; do s="$NEWK/$k.kext"; [ "$k" = RealtekCardReaderFriend ] && s="$X/kexts/release/$k.kext"
	[ "$k" = RealtekCardReader ] && s="$RK/$k.kext"; addkb "$s" "$MP/EFI/OC/Kexts/$k.kext"; done
for k in $KXU; do addkb "$X/kexts/$KXV/$k.kext" "$MP/EFI/OC/Kexts/$k.kext"; done
for k in $TPU; do addkb "$X/kexts/$TPV/$k.kext" "$MP/EFI/OC/Kexts/$k.kext"; done
addkb "$PSRC" "$MP/EFI/OC/Kexts/VoodooPS2Controller.kext"
[ -n "$VIF" ] && [ ! -f "$VID.original" ] && addkb "$VIS" ""
for b in $WADD; do addkb "$X/kexts/wifi6/$b" "$MP/EFI/OC/Kexts/$b"; done
for k in $CASL $CASR; do addkb "$(fk "$CAK" "$k")" "$MP/EFI/OC/Kexts/$k.kext"; done    # casync3
for k in $MUL; do addkb "$(fk "$MUK" "$k")" "$MP/EFI/OC/Kexts/$k.kext"; done    # music1
for k in $AOL; do addkb "$AOK/$k.kext" "$MP/EFI/OC/Kexts/$k.kext"; done    # addons1
for k in $AOD; do FREED=$((FREED + $(kb "$MP/EFI/OC/Kexts/$k.kext"))); done
for k in $NVL; do addkb "$(fk "$NVK" "$k")" "$MP/EFI/OC/Kexts/$k.kext"; done    # ssd2
[ -z "$DADD" ] || addkb "$DUD" "$MP/EFI/OC/Drivers/LaptopDumpXPS.efi"    # autodump1
[ -z "$UADD" ] || addkb "$UKD" "$MP/EFI/OC/Drivers/XPSUnlock.efi"    # uv2
for b in $WDROP; do FREED=$((FREED + $(kb "$MP/EFI/OC/Kexts/$b"))); done
for f in $ACOPY; do addkb "$X/acpi/$f" "$MP/EFI/OC/ACPI/$f"; done
for f in $TCOPY; do addkb "$X/tools/$f" "$MP/EFI/OC/Tools/$f"; done
for f in $OCCOPY; do addkb "$OCD/$TB/$f" "$MP/EFI/$f"; done
# osv1: the older macOS kexts this pick needs, unpacked and checked before anything on the partition changes
OSW=""; OSDROP=""
if [ "$OSV" != keep ] || [ -n "$OSNEW" ]; then
	if [ -n "$OSNEW" ]; then
		mkdir -p "$T/older" && cp -RX "$OSD"/*.kext "$T/older/" || fail "could not unpack the older macOS drivers"
		case "$OSNEW" in *AirportItlwm_*)
			n=""; for b in $OSNEW; do case $b in AirportItlwm_*) n="$n $b" ;; esac; done
			tar -xJf "$OSD/airport-older.txz" -C "$T/older" $n || fail "could not unpack the older macOS Wi-Fi drivers"
			for b in $n; do for f in Contents/Info.plist Contents/MacOS/AirportItlwm; do
				h=$(awk -v p="./$b/$f" '$2 == p { print $1 }' "$OSD/SHA256.txt")
				[ -n "$h" ] && [ "$(shasum -a 256 "$T/older/$b/$f" | cut -d' ' -f1)" = "$h" ] || fail "$b is damaged in this copy of Install XPS EFI"
			done; done ;;
		esac
	fi
	case "$OSNEW" in *IntelBluetoothInjector*)        # rvw2: pinned like the Wi-Fi drivers
		h=$(awk '$2 == "./IntelBluetoothInjector.kext/Contents/Info.plist" { print $1 }' "$OSD/SHA256.txt")
		[ -n "$h" ] && [ "$(shasum -a 256 "$T/older/IntelBluetoothInjector.kext/Contents/Info.plist" | cut -d' ' -f1)" = "$h" ] \
			|| fail "IntelBluetoothInjector.kext is damaged in this copy of Install XPS EFI" ;; esac
	for b in $OSNEW; do [ -f "$T/older/$b/Contents/Info.plist" ] || fail "$b is missing from this copy of Install XPS EFI"; OSW="$OSW $b"; done
	[ "$OSV" = keep ] || for b in $OSK; do case " $OSW " in *" $b "*) ;; *) [ -d "$MP/EFI/OC/Kexts/$b" ] && OSDROP="$OSDROP $b" ;; esac; done
	for b in $OSW; do addkb "$T/older/$b" "$MP/EFI/OC/Kexts/$b"; done
	for b in $OSDROP; do FREED=$((FREED + $(kb "$MP/EFI/OC/Kexts/$b"))); done
fi
addkb "$C" "$CFG"
FREE=$(df -k "$MP" 2>/dev/null | awk 'NR == 2 { print $4 }'); FREE=${FREE:-0}
WANT=$((NEED + NEED / 10 + 2048))
echo "  EFI partition: $((FREE / 1024)) MB free; about $((NEED / 1024)) MB to write, $((FREED / 1024)) MB freed by what it replaces"
[ -n "$WDROP" ] && echo "  Wi-Fi driver choices not picked, taken off the partition (the saved EFI keeps them):$WDROP"
[ $((FREE + FREED)) -ge $WANT ] || fail "the EFI partition ($ESP) is too full: it needs about $(( (WANT - FREE - FREED) / 1024 + 1 )) MB more. Remove files you don't use from EFI/OC (old kexts or tools) and try again"
B="$BK/EFI-$(date +%Y%m%d-%H%M%S)"
prog 40 "Saving a copy of the EFI to XPSSMC-EFI-backups in your home folder…"
bkok && mkdir -m 700 "$B" && HX=bkdrop && cp -R "$MP/EFI/." "$B/" || { echo "Couldn't save a copy of the EFI first, so nothing was changed. Free some space in your home folder and try again."; exit 1; }
bklab; HX=                                         # rvw3
prog 60 "Copying the drivers…"
[ -n "$XPSSMC_OWNER" ] && { chown -h "$XPSSMC_OWNER" "$BK"; chown -R "$XPSSMC_OWNER" "$B"; } 2>/dev/null   # aside1 v3: only the new backup
echo "Saved the current EFI to $B"
if [ -n "$ASL" ]; then   # aside1 v3: copy, compare, then remove; anything that fails stays on the partition
	ASD="$ASP/$(date +%Y%m%d-%H%M%S)"; asn=0
	if sudo mkdir -p -m 755 "/Library/Application Support/XPSSMC" && sudo mkdir -p -m 700 "$ASP" \
		&& [ ! -L "/Library/Application Support/XPSSMC" ] && [ ! -L "$ASP" ] && [ "$(stat -f %u "$ASP")" = 0 ] \
		&& sudo mkdir -m 700 "$ASD"; then
		while IFS= read -r r; do
			[ -n "$r" ] || continue
			f="$MP/EFI/$r"
			if sudo mkdir -p "$ASD/$(dirname "$r")" && sudo cp -Rp "$f" "$ASD/$r" \
				&& sudo diff -rq "$f" "$ASD/$r" >/dev/null && sudo rm -rf "$f"; then
				echo "  set aside: EFI/$r -> $ASD/$r"; asn=$((asn + 1))
			else echo "  could not set aside EFI/$r (left where it is)"; fi
		done <<ASLEOF
$ASL
ASLEOF
		[ $asn -gt 0 ] && echo "Private leftovers moved off the EFI partition ($asn), kept in $ASD"
	else echo "  could not make a safe folder in $ASP, so the private leftovers stay on the partition"; fi
fi
ver() { $PB -c "Print :CFBundleShortVersionString" "$1/Contents/Info.plist" 2>/dev/null || echo "?"; }
rb() {   # esp1: a copy or check failed: put the saved EFI back, then stop
	trap '' HUP INT TERM PIPE; HX=                 # rvw3 (X2-1)
	echo "$*"
	prog 95 "Something failed - putting the saved EFI back…"
	if putoc "$B"; then                            # rvw3
		echo "PUT BACK: the EFI is as it was before this install (also saved in $B)"
	else echo "PUT BACK FAILED - before restarting, put $B back with Put Back in Install XPS EFI"; fi
	exit 1
}
rbinst() { ( rb "Stopped before the install was finished." ); }; HX=rbinst    # rvw2: the same for an install, until config.plist is in place
for b in $WDROP; do echo "Removing EFI/OC/Kexts/$b (a Wi-Fi driver choice that is not picked)"; sudo rm -rf "$MP/EFI/OC/Kexts/$b" || rb "COPY FAILED (removing $b)"; done
for b in $OSDROP; do echo "Removing EFI/OC/Kexts/$b (for an older macOS that is not picked)"; sudo rm -rf "$MP/EFI/OC/Kexts/$b" || rb "COPY FAILED (removing $b)"; done
for b in $OSW; do                                  # osv1
	echo "Adding EFI/OC/Kexts/$b $(ver "$T/older/$b")"
	sudo rm -rf "$MP/EFI/OC/Kexts/$b" && sudo cp -RX "$T/older/$b" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($b)"
	diff -r -x '._*' "$T/older/$b" "$MP/EFI/OC/Kexts/$b" >/dev/null || rb "VERIFY FAILED ($b differs after the copy)"
done
for k in $COPY; do
	src="$NEWK/$k.kext"; [ "$k" = RealtekCardReaderFriend ] && src="$X/kexts/release/$k.kext"
	[ "$k" = RealtekCardReader ] && src="$RK/$k.kext"
	dst="$MP/EFI/OC/Kexts/$k.kext"
	if [ -d "$dst" ]; then echo "Replacing EFI/OC/Kexts/$k.kext: $(ver "$dst") ($(sha "$dst/Contents/MacOS/$k")) -> $(ver "$src") ($(sha "$src/Contents/MacOS/$k"))"
	else echo "Adding EFI/OC/Kexts/$k.kext $(ver "$src") ($(sha "$src/Contents/MacOS/$k"))"; fi
	sudo rm -rf "$dst" && sudo cp -RX "$src" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($k)"
	[ "$(sha "$dst/Contents/MacOS/$k")" = "$(sha "$src/Contents/MacOS/$k")" ] && [ "$(sha "$dst/Contents/Info.plist")" = "$(sha "$src/Contents/Info.plist")" ] \
		&& echo "  verified on the partition: $k.kext $(ver "$dst")" || rb "VERIFY FAILED ($k.kext differs after the copy)"
done
if [ -n "$PS2" ]; then
	echo "Replacing EFI/OC/Kexts/VoodooPS2Controller.kext: $(ver "$PDST") ($(sha "$PDST/$PK")) -> $(ver "$PSRC") RELEASE ($(sha "$PSRC/$PK"))"
	sudo rm -rf "$PDST" && sudo cp -RX "$PSRC" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED (VoodooPS2Controller)"
	[ "$(sha "$PDST/$PK")" = "$(sha "$PSRC/$PK")" ] && [ "$(sha "$PDST/Contents/MacOS/VoodooPS2Controller")" = "$(sha "$PSRC/Contents/MacOS/VoodooPS2Controller")" ] \
		&& echo "  verified on the partition: VoodooPS2Controller.kext $(ver "$PDST") RELEASE" \
		|| rb "VERIFY FAILED (VoodooPS2Controller.kext differs after the copy)"
fi
for k in $KXU; do                                  # kx16
	s="$X/kexts/$KXV/$k.kext"; d="$MP/EFI/OC/Kexts/$k.kext"
	echo "Replacing EFI/OC/Kexts/$k.kext: $(ver "$d") -> $(ver "$s") $KXV ($(sha "$s/Contents/MacOS/$k"))"
	sudo rm -rf "$d" && sudo cp -RX "$s" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($k)"
	[ "$(sha "$d/Contents/MacOS/$k")" = "$(sha "$s/Contents/MacOS/$k")" ] \
		&& echo "  verified on the partition: $k.kext $(ver "$d")" || rb "VERIFY FAILED ($k.kext differs after the copy)"
done
for k in $TPU; do                                  # bt1
	s="$X/kexts/$TPV/$k.kext"; d="$MP/EFI/OC/Kexts/$k.kext"
	echo "Replacing EFI/OC/Kexts/$k.kext: $(ver "$d") -> $(ver "$s") ($(sha "$s/Contents/MacOS/$k"))"
	sudo rm -rf "$d" && sudo cp -RX "$s" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($k)"
	[ "$(sha "$d/Contents/MacOS/$k")" = "$(sha "$s/Contents/MacOS/$k")" ] && [ "$(sha "$d/Contents/Info.plist")" = "$(sha "$s/Contents/Info.plist")" ] \
		&& echo "  verified on the partition: $k.kext $(ver "$d")" || rb "VERIFY FAILED ($k.kext differs after the copy)"
done
if [ -n "$VIF" ]; then                             # vifix2
	echo "Fixing EFI/OC/Kexts/VoodooInput.kext (your original stays beside it as VoodooInput.original)"
	{ [ -f "$VID.original" ] || sudo cp "$VID" "$VID.original"; } && [ "$(sha "$VID.original")" = aa2a1c2978d77d5d ] \
		&& sudo cp -X "$VIS" "$VID" || rb "COPY FAILED (VoodooInput)"
	[ "$(sha "$VID")" = 6725df2f82b44c7a ] && echo "  verified on the partition: VoodooInput" || rb "VERIFY FAILED (VoodooInput differs after the copy)"
fi
for k in $MUL $CASL $CASR; do                      # casync3, music1
	s=$(fk "$CAK" "$k"); [ "$k" != XPSMusicFix ] || s=$(fk "$MUK" "$k"); d="$MP/EFI/OC/Kexts/$k.kext"
	echo "Adding EFI/OC/Kexts/$k.kext $(ver "$s") ($(sha "$s/Contents/MacOS/$k"))"
	sudo rm -rf "$d" && sudo cp -RX "$s" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($k)"
	[ "$(sha "$d/Contents/MacOS/$k")" = "$(sha "$s/Contents/MacOS/$k")" ] && [ "$(sha "$d/Contents/Info.plist")" = "$(sha "$s/Contents/Info.plist")" ] \
		&& echo "  verified on the partition: $k.kext $(ver "$d")" || rb "VERIFY FAILED ($k.kext differs after the copy)"
done
for k in $AOL; do                                  # addons1
	s="$AOK/$k.kext"; d="$MP/EFI/OC/Kexts/$k.kext"
	echo "Adding EFI/OC/Kexts/$k.kext $(ver "$s") ($(sha "$s/Contents/MacOS/$k"))"
	sudo rm -rf "$d" && sudo cp -RX "$s" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($k)"
	[ "$(sha "$d/Contents/MacOS/$k")" = "$(sha "$s/Contents/MacOS/$k")" ] && [ "$(sha "$d/Contents/Info.plist")" = "$(sha "$s/Contents/Info.plist")" ] \
		&& echo "  verified on the partition: $k.kext $(ver "$d")" || rb "VERIFY FAILED ($k.kext differs after the copy)"
done
for k in $NVL; do                                  # ssd2
	s=$(fk "$NVK" "$k"); d="$MP/EFI/OC/Kexts/$k.kext"
	echo "Adding EFI/OC/Kexts/$k.kext $(ver "$s") ($(sha "$s/Contents/MacOS/NVMeFix"))"
	sudo rm -rf "$d" && sudo cp -RX "$s" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($k)"
	[ "$(sha "$d/Contents/MacOS/NVMeFix")" = "$(sha "$s/Contents/MacOS/NVMeFix")" ] && [ "$(sha "$d/Contents/Info.plist")" = "$(sha "$s/Contents/Info.plist")" ] \
		&& echo "  verified on the partition: $k.kext $(ver "$d")" || rb "VERIFY FAILED ($k.kext differs after the copy)"
done
# wifi6k: the kexts of every Wi-Fi driver choice the config names, when the partition lacks them
if [ -d "$X/kexts/wifi6" ]; then
	for s in "$X"/kexts/wifi6/*.kext; do
		b=${s##*/}; d="$MP/EFI/OC/Kexts/$b"
		case " $WADD " in *" $b "*) ;; *) continue ;; esac   # esp1: picked only
		# airdrop2: a same-version kext can hold a changed program (xps-ax2), so compare both
		x=$($PB -c "Print :CFBundleExecutable" "$s/Contents/Info.plist" 2>/dev/null)
		wsame() { [ -d "$d" ] && [ "$(sha "$d/Contents/Info.plist")" = "$(sha "$s/Contents/Info.plist")" ] && [ "$(sha "$d/Contents/MacOS/$x")" = "$(sha "$s/Contents/MacOS/$x")" ]; }
		wsame && continue
		echo "Adding EFI/OC/Kexts/$b $(ver "$s") ($(sha "$s/Contents/MacOS/$x"))"
		sudo rm -rf "$d" && sudo cp -RX "$s" "$MP/EFI/OC/Kexts/" || rb "COPY FAILED ($b)"
		wsame || rb "VERIFY FAILED ($b differs after the copy)"
	done
fi
# sdicons1 (16 Dec): Tahoe-style SD card icons in the partition's picker theme (an older EFI lacks them)
for th in "$MP"/EFI/OC/Resources/Image/chris1111/Flavours-TahoeDisk*; do
	[ -d "$th" ] && [ -d "$X/sd-icons/icons" ] || continue
	for s in "$X"/sd-icons/icons/*.icns; do
		cmp -s "$s" "$th/${s##*/}" || sudo cp -X "$s" "$th/" || rb "COPY FAILED (${s##*/})"
	done
	SDI=1
done
[ -n "${SDI:-}" ] && sum "Start-up picker: Tahoe-style SD card icons"
# tsusb1 (16 Dec): VoodooI2CHID's touchscreen driver only on I2C. On the USB ELAN touchscreen it built VoodooInput,
# whose HID devices were freed when the touchscreen re-enumerated at wake: IOHIDDevice::didTerminate panic.
VI="$MP/EFI/OC/Kexts/VoodooI2CHID.kext/Contents/Info.plist"; VK="IOKitPersonalities.VoodooI2CHIDDevice Touchscreen HID Event Driver"
if [ -f "$VI" ] && plutil -extract "$VK" xml1 -o /dev/null "$VI" 2>/dev/null; then
	VT=$(plutil -extract "$VK.IOPropertyMatch.Transport" raw -o - "$VI" 2>/dev/null)
	TS="${XPSSMC_TOUCH:-keep}"; [ "${XPSSMC_TSGEST:-}" = 1 ] && TS=voodoo   # touchopt1
	case "$TS" in voodood|voodoond) TS=voodoo ;; esac   # tsd1, tsd2: the flag is set with the boot-args
	if [ "$TS" = voodoo ]; then
		[ -n "$VT" ] && { sudo plutil -remove "$VK.IOPropertyMatch" "$VI" || rb "COULD NOT EDIT VoodooI2CHID"
			sum "Touchscreen: VoodooI2C with gestures"; }   # tsd1
	elif [ "$TS" = native ] && [ "$VT" != I2C ]; then
		sudo plutil -remove "$VK.IOPropertyMatch" "$VI" 2>/dev/null
		sudo plutil -insert "$VK.IOPropertyMatch" -json '{"Transport":"I2C"}' "$VI" && plutil -lint "$VI" >/dev/null \
			|| rb "COULD NOT EDIT VoodooI2CHID"
		echo "  VoodooI2CHID: touchscreen driver limited to I2C (wake panic fix)"
		sum "Touchscreen: macOS's own driver (fixes the panic after waking from sleep)"
	fi
fi
if [ -n "$CPUP" ]; then                        # 2.8.1
	echo "Replacing EFI/OC/Kexts/CPUFriendDataProvider.kext/Contents/Info.plist: $(sha "$CDST") -> $CPT$CPR $(sha "$CSRC")"
	sudo cp -X "$CSRC" "$CDST" || rb "COPY FAILED (CPUFriendDataProvider Info.plist)"
	[ "$(sha "$CDST")" = "$(sha "$CSRC")" ] && echo "  verified on the partition: CPUFriendDataProvider $CPT$CPR" \
		|| rb "VERIFY FAILED (CPUFriendDataProvider Info.plist)"
fi
[ -n "$ACOPY" ] && prog 72 "Copying the hardware tables…"
for f in $ACOPY; do
	dst="$MP/EFI/OC/ACPI/$f"
	if [ -f "$dst" ]; then echo "Replacing EFI/OC/ACPI/$f: $(sha "$dst") -> $(sha "$X/acpi/$f")"
	else echo "Adding EFI/OC/ACPI/$f ($(sha "$X/acpi/$f"))"; fi
	sudo mkdir -p "$MP/EFI/OC/ACPI" && sudo cp -X "$X/acpi/$f" "$dst" || rb "COPY FAILED ($f)"
	[ "$(sha "$dst")" = "$(sha "$X/acpi/$f")" ] && echo "  verified on the partition: ACPI/$f" \
		|| rb "VERIFY FAILED (ACPI/$f differs after the copy)"
done
if [ -n "$DADD" ]; then                            # autodump1: LAPTOP-DUMP/00-full-done.txt is only its "done" note, the dumps stay
	dst="$MP/EFI/OC/Drivers/LaptopDumpXPS.efi"
	echo "Adding EFI/OC/Drivers/LaptopDumpXPS.efi ($(sha "$DUD"))"
	sudo cp -X "$DUD" "$dst" && [ "$(sha "$dst")" = "$(sha "$DUD")" ] || rb "COPY FAILED (LaptopDumpXPS.efi)"
	[ ! -f "$MP/LAPTOP-DUMP/00-full-done.txt" ] || sudo rm -f "$MP/LAPTOP-DUMP/00-full-done.txt" || rb "COPY FAILED (LAPTOP-DUMP)"
fi
if [ -n "$UADD" ] && ! cmp -s "$UKD" "$MP/EFI/OC/Drivers/XPSUnlock.efi"; then    # uv2
	echo "Adding EFI/OC/Drivers/XPSUnlock.efi ($(sha "$UKD"))"
	sudo cp -X "$UKD" "$MP/EFI/OC/Drivers/XPSUnlock.efi" && cmp -s "$UKD" "$MP/EFI/OC/Drivers/XPSUnlock.efi" || rb "COPY FAILED (XPSUnlock.efi)"
fi
for f in $TCOPY; do
	dst="$MP/EFI/OC/Tools/$f"
	if [ -f "$dst" ]; then echo "Replacing EFI/OC/Tools/$f: $(sha "$dst") -> $(sha "$X/tools/$f")"
	else echo "Adding EFI/OC/Tools/$f ($(sha "$X/tools/$f"))"; fi
	sudo mkdir -p "$MP/EFI/OC/Tools" && sudo cp -X "$X/tools/$f" "$dst" || rb "COPY FAILED ($f)"
	[ "$(sha "$dst")" = "$(sha "$X/tools/$f")" ] && echo "  verified on the partition: Tools/$f" \
		|| rb "VERIFY FAILED (Tools/$f differs after the copy)"
done
CW="$X/chime/OCEFIAudio_VoiceOver_Boot.wav"; CWD="$MP/EFI/OC/Resources/Audio/OCEFIAudio_VoiceOver_Boot.wav"   # chime3
if [ -f "$CW" ] && [ -d "${CWD%/*}" ] && ! cmp -s "$CW" "$CWD"; then
	echo "Replacing the boot chime: $(sha "$CWD") -> $(sha "$CW") (fuller bass on the laptop speakers)"
	sudo cp -X "$CW" "$CWD" || rb "COPY FAILED (boot chime)"
	cmp -s "$CW" "$CWD" && echo "  verified on the partition: boot chime" || rb "VERIFY FAILED (boot chime)"
fi
prog 78 "Copying the startup files…"
for f in $OCCOPY; do
	echo "Replacing EFI/$f: $(build_of "$f") -> $TB ($(sha "$OCD/$TB/$f"))"
	sudo cp -X "$OCD/$TB/$f" "$MP/EFI/$f" || rb "COPY FAILED ($f)"
	[ "$(sha "$MP/EFI/$f")" = "$(sha "$OCD/$TB/$f")" ] && echo "  verified on the partition: $f is the $TB build" \
		|| rb "VERIFY FAILED ($f)"
done
prog 90 "Saving the startup settings…"
if [ $HIBT = 1 ] && ! hibjob; then    # hib12: the job is in place before the EFI has the test options
	hibclean "$C"; [ $? != 2 ] || rb "Hibernation could not be set up or taken out again"
	HIBT=0; HIBS=; echo "Note: hibernation could not be set up, so it is off." >&3
fi
echo "Writing EFI/OC/config.plist ($(sha "$CFG") -> $(sha "$C"))"
mkdir -p "$T/put/OC" && cp "$C" "$T/put/OC/config.plist" && putf "$T/put" OC/config.plist \
	|| rb "config.plist copy failed: the EFI partition is full or can't be written"    # efiput1: the old one stays whole until the new one is
sync
[ "$(sha "$CFG")" = "$(sha "$C")" ] || rb "VERIFY FAILED (config.plist)"
HX=
[ -z "$DDROP" ] || sudo rm -f "$MP/EFI/OC/Drivers/LaptopDumpXPS.efi" || echo "  EFI/OC/Drivers/LaptopDumpXPS.efi could not be removed; nothing starts it any more"    # autodump1: after the config, which named it
[ -z "$UDROP" ] || sudo rm -f "$MP/EFI/OC/Drivers/XPSUnlock.efi" || echo "  EFI/OC/Drivers/XPSUnlock.efi could not be removed; nothing starts it any more"    # uv2: the same
for k in RealtekCardReader RealtekCardReaderFriend XPSSMC; do
	i=$(idx "$k.kext"); echo "  verified: Kernel > Add $i $k.kext Enabled $($PB -c "Print :Kernel:Add:$i:Enabled" "$CFG")"
done
for f in $ATAB; do
	i=$(C="$CFG" aidx "$f"); echo "  verified: ACPI > Add $i $f Enabled $($PB -c "Print :ACPI:Add:$i:Enabled" "$CFG")"
done
pi=$(C="$CFG" pidx "$TBHP_COMMENT")
[ -n "$pi" ] && echo "  verified: ACPI > Patch $pi RP15.PXSX._DSM to XDSM Enabled $($PB -c "Print :ACPI:Patch:$pi:Enabled" "$CFG")"
pi=$(C="$CFG" pidx "$E42_COMMENT")
[ -n "$pi" ] && echo "  verified: ACPI > Patch $pi _E42 re-run to XE42 Enabled $($PB -c "Print :ACPI:Patch:$pi:Enabled" "$CFG")"
di=$(C="$CFG" didx "$IDE_COMMENT")
[ -n "$di" ] && echo "  verified: ACPI > Delete $di Dell IdeTable Enabled $($PB -c "Print :ACPI:Delete:$di:Enabled" "$CFG")"
i=0
while v=$($PB -c "Print :Kernel:Block:$i:Identifier" "$CFG" 2>/dev/null); do
	[ "$v" = com.apple.driver.AppleThunderboltNHI ] && echo "  verified: AppleThunderboltNHI block Enabled $($PB -c "Print :Kernel:Block:$i:Enabled" "$CFG")"
	i=$((i + 1))
done
i=0
while $PB -c "Print :Misc:Tools:$i" "$CFG" >/dev/null 2>&1; do
	case "$($PB -c "Print :Misc:Tools:$i:Name" "$CFG" 2>/dev/null)" in "XPS BIOS"*|"BIOS"|"BIOS Read"|"BIOS Apply"|"Full Dump"|"IFR Dump"|"ControlMsrE2"|"modGRUBShell"|"RtcRw"|"Dump Firmware")
		echo "  verified: Misc > Tools $i $($PB -c "Print :Misc:Tools:$i:Name" "$CFG") Enabled $($PB -c "Print :Misc:Tools:$i:Enabled" "$CFG")" ;;
	esac
	i=$((i + 1))
done
echo "  verified: boot-args = $($PB -c "Print :NVRAM:Add:$G:boot-args" "$CFG")"
echo "  verified: Misc > Debug Target = $($PB -c 'Print :Misc:Debug:Target' "$CFG")"
echo "  verified: Booter > DiscardHibernateMap = $($PB -c 'Print :Booter:Quirks:DiscardHibernateMap' "$CFG"), Misc > Boot > HibernateMode = $($PB -c 'Print :Misc:Boot:HibernateMode' "$CFG"), hbfx-ahbm $($PB -c "Print :NVRAM:Add:E09B9297-7928-4440-9AAB-D1F8536FBF0A:hbfx-ahbm" "$CFG" 2>/dev/null || echo none)"
for k in $CASD; do sudo rm -rf "$MP/EFI/OC/Kexts/$k.kext" && echo "  not picked, taken off the partition (the saved EFI keeps it): $k.kext"; done    # casync3: the new config no longer names them
for k in $AOD; do sudo rm -rf "$MP/EFI/OC/Kexts/$k.kext" && echo "  test add-on switched off, taken off the partition (the saved EFI keeps it): $k.kext"; done    # addons1
[ -n "$NVN" ] && onxps && sudo nvram -d xpssmc-nvme 2>/dev/null    # ssd2: only a new pick ends an automatic off
if [ "$CASL" = CASyncXPS ] && onxps; then    # casync3: only a new pick ends an automatic off. casync8: "0" (fine) stays, with its time
	case "$(nvram xpssmc-casync 2>/dev/null | cut -f2)" in ""|0:*) ;; *) sudo nvram -d xpssmc-casync 2>/dev/null ;; esac
fi
# hib11: the test script for the pane, then plain sleep; hibmode.sh also removes the old hibernate-policy daemon
if onxps; then    # only on the XPS itself
prog 96 "Setting sleep…"
HD="/Library/Application Support/XPSSMC"
[ -L "$HD" ] || sudo rm -f "$HD/xps-hibernate-policy.sh"
if hibfiles; then echo "  verified: hibernation test script installed"; else echo "  hibernation test script: COPY FAILED"; fi
sudo rm -f /Library/Logs/Hibernate/hibtest-saved.txt    # another laptop test script; its hibernatemode 25 only sleeps here
sudo rm -f /usr/local/sbin/hibmode.sh /usr/local/sbin/hibtest.sh    # copies from earlier rounds
[ $HIBT = 1 ] || sudo rm -f "$HJ"    # the EFI without the options is written and checked by now
sudo /bin/bash "$X/hibernate/xps-hibtest.sh" installed $HIBS 2>&1 | sed 's/^/  /'    # hib13: ends a test, sets the switch, plain sleep until the restart
sudo /bin/bash "$X/hibernate/hibmode.sh" off 2>&1 | sed 's/^/  /'
[ ${PIPESTATUS[0]} = 0 ] || echo "Note: macOS did not accept the sleep settings. Restart, then install once more." >&3
[ $HIBT = 0 ] || echo "  verified: hibernation start-up job installed"
# sleep1: after the lid closes macOS stays awake for 15 more seconds (powerd's dark wake linger). 5 is what Apple uses on its newer Macs
# a quick change (it sends keep) leaves it alone, so another value set by hand stays until the next full install
[ "${XPSSMC_SDBOOT:-}" = keep ] || sudo pmset dwlinterval 5 2>&1 | sed 's/^/  /'
pmset -g custom | sed 's/^/  pmset: /'
else
	echo "  sleep settings: left alone, this is not the XPS"
fi
optrec
prune3
prog 100 "EFI installed."
echo "Installed. Restart the laptop to use it." >&3
[ -z "${WUPD:-}" ] || { echo "$WUPD." >&3    # airdrop3
	echo "If the laptop doesn't start: press F12 at the Dell logo, start from a rescue USB, open Install XPS EFI and use Put Back." >&3; }
[ "$MODE" = debug ] && echo "Debug: OpenCore writes opencore-*.txt to the EFI partition each boot; Collect Logs picks up the newest three."
exit 0
