#!/bin/bash
# UI round 2: plain steps and results (SCRIPTS-STYLE.md); behaviour unchanged
# install-xps-extras.command - XPSSMC menu bar app (/Applications), its login item, the preference pane
# (~/Library/PreferencePanes) and Install XPS EFI (/Applications).
#   ./install-xps-extras.command          everything, as you (Terminal)
#   ./install-xps-extras.command remove   takes them away again
# Install XPS EFI.app runs it as root (one password for the EFI and this) with
#   XPSSMC_EXTRAS="app login pane installer parallels" (any of them; parallels: setup-parallels.command, 2.8.3), XPSSMC_USER / XPSSMC_HOME (whose apps and pane),
#   addons1: the words cstate / cstate-off (test add-on: C-State Analyzer; below),
#   uv1b: the words uv-1 to uv-125 (undervolt in millivolts) / uv-off,
#   XPSSMC_INSTALLER_APP (its own bundle), XPSSMC_PROGRESS (progress file, "P <percent> <step>").
# Every copy is checked afterwards against the source, file by file (diff -r), and the line says so; a copy that does
# not match is an error (exit 1). The menu bar app is started again through its login item (launchctl) or open, and
# the script checks that the new one is the one running. System Settings is quit first so it cannot keep the old pane.
cd "$(dirname "$0")" || exit 1
SRC="$PWD"
U="${XPSSMC_USER:-$(id -un)}"
H="${XPSSMC_HOME:-$HOME}"
UID_="$(id -u "$U" 2>/dev/null || id -u)"
ROOT=0; [ "$(id -u)" = 0 ] && ROOT=1
# log2 (30 Dec 2026): run by Install XPS EFI, this step's lines were only in the app's window; the install log that Collect Logs
# takes (install-log.txt) ended with the EFI step, so nothing said what the extras did (bundle 131906: no Spotlight line).
# The step runs once more under itself with its output also added to that log, then the copy that outlives a restart is made again.
# Install XPS EFI shows this step's lines from its result file and leaves out what follows an "==== ... extras:" line in the log.
# Only root's own plain file is written to, as install-xps-efi.command made it (last1).
XL=/tmp/xpssmc-install.log
# after a restart /tmp is empty: a run of the extras alone starts the log itself (only a new file: never over one that is there)
[ $ROOT = 1 ] && [ -n "$XPSSMC_PROGRESS" ] && [ -z "$XPSSMC_XLOGGED" ] && [ ! -e "$XL" ] && [ ! -L "$XL" ] && (set -C; umask 022; : > "$XL") 2>/dev/null
if [ $ROOT = 1 ] && [ -n "$XPSSMC_PROGRESS" ] && [ -z "$XPSSMC_XLOGGED" ] && [ ! -L "$XL" ] && [ -f "$XL" ] && [ -O "$XL" ] \
	&& [ "$(stat -f %l "$XL" 2>/dev/null)" = 1 ]; then
	echo "==== $(date) extras: ${XPSSMC_EXTRAS:-app login pane installer}" >> "$XL"
	XPSSMC_XLOGGED=1 /bin/bash "$0" "$@" 2>&1 | tee -a "$XL"; xrc=${PIPESTATUS[0]}
	[ -L /Library/Logs/XPSSMC ] || { mkdir -p /Library/Logs/XPSSMC 2>/dev/null && tail -n 6000 "$XL" > /Library/Logs/XPSSMC/xpssmc-install.log 2>/dev/null; }
	exit "$xrc"
fi
prog() { [ -n "$XPSSMC_PROGRESS" ] && echo "P $1 $2" >> "$XPSSMC_PROGRESS"; return 0; }
asuser() { if [ $ROOT = 1 ] && [ "$U" != root ]; then launchctl asuser "$UID_" sudo -u "$U" "$@"; else "$@"; fi; }
own() { [ $ROOT = 1 ] && [ "$U" != root ] && chown -R "$U" "$1" 2>/dev/null; return 0; }
sha() { [ -f "$1" ] && shasum -a 256 "$1" | cut -c1-16 || echo "none"; }
ver() { /usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$1/Contents/Info.plist" 2>/dev/null || echo "none"; }
exe() { local e; e=$(/usr/libexec/PlistBuddy -c "Print :CFBundleExecutable" "$1/Contents/Info.plist" 2>/dev/null); echo "$1/Contents/MacOS/$e"; }
copyb() { if command -v ditto >/dev/null; then ditto "$1" "$2"; else cp -R "$1" "$2"; fi; }
LA="$H/Library/LaunchAgents/org.xpssmc.monitor.plist"

if [ "$1" = remove ]; then
	killall XPSSMCMonitor 2>/dev/null
	asuser launchctl bootout "gui/$UID_/org.xpssmc.monitor" 2>/dev/null
	rm -f "$LA"
	rm -rf "/Applications/XPSSMC.app" "/Applications/Install XPS EFI.app" "$H/Library/PreferencePanes/XPSSMC.prefPane"
	S=; [ "$(id -u)" = 0 ] || S=sudo   # extras7f: the pane's tool apps
	$S rm -rf "/Library/Application Support/XPSSMC/Collect Logs.app" "/Library/Application Support/XPSSMC/collect-xps-logs.command"
	$S rm -rf "/Library/Application Support/XPSSMC/EFI-Installer"   # usb1
	$S rm -f "/Library/Application Support/XPSSMC/xps-set.sh"   # set1
	$S launchctl bootout system/org.xpssmc.combojack 2>/dev/null   # xps-cj1: the headphone jack helper
	$S rm -f /Library/LaunchDaemons/org.xpssmc.combojack.plist "/Library/Application Support/XPSSMC/xps-combojack"
	$S launchctl bootout system/org.xpssmc.undervolt 2>/dev/null   # uv1: puts the processor's own voltage and power limits back as it ends
	$S rm -f /Library/LaunchDaemons/org.xpssmc.undervolt.plist "/Library/Application Support/XPSSMC/xps-undervolt" "/Library/Application Support/XPSSMC/undervolt."{conf,state,run}
	for n in $(who 2>/dev/null | awk '$2 == "console" { print $1 }' | sort -u); do n=$(id -u "$n" 2>/dev/null) && $S launchctl bootout "gui/$n/org.xpssmc.monitor.usersetup" 2>/dev/null; done
	$S rm -rf /Library/PreferencePanes/XPSSMC.prefPane /Library/LaunchAgents/org.xpssmc.monitor.usersetup.plist \
		"/Library/Application Support/XPSSMC/user-setup.sh" "/Library/Application Support/XPSSMC/user-setup.conf" "/Library/Application Support/XPSSMC/xps-userfix.sh"   # mu1: all-users pane and helper; tp1
	[ -d /Library/ColorSync/Profiles ] && [ ! -L /Library/ColorSync ] && [ ! -L /Library/ColorSync/Profiles ] && (cd -P /Library/ColorSync/Profiles && [ "$(pwd -P)" = /Library/ColorSync/Profiles ] && $S rm -f ./XPS9550-4K-Colour-LCD.icc ./XPS9550-4K-MacBook-6500K.icc ./XPS9550-4K-Warm-5800K.icc ./XPS9550-4K-D50-5000K.icc ./XPS9550-4K-Night-4500K.icc ./XPS9550-4K-Photo-D65-Lstar.icc ./XPS9550-4K-Web-D65-sRGB.icc ./XPS9550-4K-PrintProof-D50-Lstar.icc ./XPS9550-4K-Studio-D55.icc ./XPS9550-4K-Prepress-D50-1.8.icc ./XPS9550-4K-Film-Rec709-BT1886.icc)   # color1b: only ours, never through a link; color2: + six
	echo "XPSSMC app, login item and pane removed."; exit 0
fi
[ -d XPSSMC.app ] && [ -d XPSSMC.prefPane ] || { echo "Couldn't find the menu bar app and settings pane next to this script. Open it from the Extras folder of the EFI-XPS9550-READY disk image or unzipped folder."; exit 1; }
WANT="${XPSSMC_EXTRAS:-app login pane installer}"
has() { case " $WANT " in *" $1 "*) return 0 ;; esac; return 1; }
RC=0

# put bundle $1 at $2 (a full path), replacing what is there, and prove it
place() {
	local src="$1" dst="$2" name; name=$(basename "$dst")
	local ov os; ov=$(ver "$dst"); os=$(sha "$(exe "$dst")")
	local odr; odr=$(codesign -dr - "$dst" 2>/dev/null | grep -o 'designated.*')   # perm1: who signed the old copy
	if [ -d "$dst" ]; then echo "Replacing $dst: $ov ($os) -> $(ver "$src") ($(sha "$(exe "$src")"))"
	else echo "Adding $dst: $(ver "$src") ($(sha "$(exe "$src")"))"; fi
	rm -rf "$dst" || { echo "  FAILED: could not remove the old $name"; RC=1; return 1; }
	[ -e "$dst" ] && { echo "  FAILED: the old $name is still there"; RC=1; return 1; }
	mkdir -p "$(dirname "$dst")"
	copyb "$src" "$dst" || { echo "  FAILED: copy of $name"; RC=1; return 1; }
	xattr -dr com.apple.quarantine "$dst" 2>/dev/null
	chmod -R u+rwX,go+rX,go-w "$dst"   # 1210h: a 0600 file in a bundle stops System Settings' pane loader ("couldn't communicate with a helper application")
	own "$dst"
	if [ -n "$(find "$dst" ! -perm -o+r 2>/dev/null | head -n 1)" ]; then
		echo "  FAILED: $dst has files other users can't read"; RC=1; return 1
	fi
	if ! codesign --verify --deep --strict "$dst" >/dev/null 2>&1; then   # perm1: macOS 15/26 refuse or forget a broken seal
		echo "  FAILED: $dst: its code signature does not verify"; RC=1; return 1
	fi
	local ndr bid; ndr=$(codesign -dr - "$dst" 2>/dev/null | grep -o 'designated.*')
	bid=$(/usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" "$dst/Contents/Info.plist" 2>/dev/null)
	if [ -n "$odr" ] && [ -n "$bid" ] && [ "$odr" != "$ndr" ]; then   # a new signer: old privacy entries no longer match it
		tccutil reset All "$bid" >/dev/null 2>&1; asuser tccutil reset All "$bid" >/dev/null 2>&1
		[ "${dst##*/}" != XPSSMC.prefPane ] || { tccutil reset Camera org.xpssmc.camera; asuser tccutil reset Camera org.xpssmc.camera; } >/dev/null 2>&1    # bs: its own camera app
		echo "  $name is signed differently now: its privacy permissions were reset, and macOS asks again when it needs them"
	fi
	if diff -rq "$src" "$dst" >/dev/null 2>&1; then
		echo "  verified: $dst is this build, every file ($(ver "$dst"), $(sha "$(exe "$dst")"))"
	else
		echo "  FAILED: $dst differs from this build after the copy"; RC=1; return 1
	fi
}

if has app; then
	prog 10 "Quitting the XPSSMC menu bar app…"
	if pgrep -x XPSSMCMonitor >/dev/null; then
		killall XPSSMCMonitor 2>/dev/null; sleep 1
		pgrep -x XPSSMCMonitor >/dev/null && { killall -9 XPSSMCMonitor 2>/dev/null; sleep 1; }
		echo "Quit the running XPSSMC menu bar app"
	fi
	prog 25 "Installing the XPSSMC menu bar app…"
	place "$SRC/XPSSMC.app" "/Applications/XPSSMC.app"
fi
if has pane; then
	prog 45 "Installing the XPSSMC settings pane…"
	for p in "System Settings" "System Preferences" legacyLoader legacyLoader-x86_64; do
		pgrep -x "$p" >/dev/null && { killall "$p" 2>/dev/null; echo "Quit $p (so it loads the new pane)"; }
	done
	if [ $ROOT = 1 ]; then   # mu1: one all-users copy (every account, new ones too); a per-user copy would shadow it
		[ "$U" != root ] && sudo -u "$U" -H /bin/sh -c 'p="$HOME/Library/PreferencePanes/XPSSMC.prefPane"; [ -d "$p" ] && [ ! -L "$p" ] || exit 0; mkdir -p "$HOME/Library/Application Support/org.xpssmc.monitor" && mkdir -p -m 700 "$HOME/Library/Application Support/org.xpssmc.monitor/aside" && mv "$p" "$HOME/Library/Application Support/org.xpssmc.monitor/aside/XPSSMC.prefPane.mu1-$(date +%Y%m%d%H%M%S)" && echo "Moved your own copy of XPSSMC.prefPane aside (the all-users one replaces it)"'
		# (other accounts: their own login helper moves theirs, as them)
		U=root place "$SRC/XPSSMC.prefPane" "/Library/PreferencePanes/XPSSMC.prefPane" && chown -R root:wheel /Library/PreferencePanes/XPSSMC.prefPane
	else
		if [ -d /Library/PreferencePanes/XPSSMC.prefPane ]; then   # an old all-users copy would shadow the new one
			if [ $ROOT = 1 ] || [ -w /Library/PreferencePanes ]; then
				rm -rf /Library/PreferencePanes/XPSSMC.prefPane && echo "Removed an old copy in /Library/PreferencePanes"
			else
				echo "  NOTE: an old copy is in /Library/PreferencePanes - remove it (System Settings may show that one)"
			fi
		fi
		mkdir -p "$H/Library/PreferencePanes"; own "$H/Library/PreferencePanes"
		place "$SRC/XPSSMC.prefPane" "$H/Library/PreferencePanes/XPSSMC.prefPane"
	fi
fi
# extras7f: the pane's tool apps, in root-owned folders (they run the collector / the updater as root, and refuse a
# script anyone else can change): Collect Logs.app + collect-xps-logs.command in /Library/Application Support/XPSSMC;
# Legacy Software Update.app + Extras/update-old-macos.command + machine-kind.sh where the updater looks for itself
# (/Library/Application Support/Acer5920G/EFI-Installer, shared with the Acer package; it treats this laptop as a PC).
if has pane || has tools; then
	prog 55 "Installing Collect Logs and Legacy Software Update…"
	S=; [ $ROOT = 1 ] || { S=sudo; echo "Collect Logs and Legacy Software Update go in /Library: macOS asks for your password."; }
	XS="/Library/Application Support/XPSSMC"; LS="/Library/Application Support/Acer5920G/EFI-Installer"
	tool() {   # tool <bundle or file> <folder> <mode for a file>
		local n; n=$(basename "$1")
		[ -e "$1" ] || { echo "  NOTE: $n is not in this Extras folder"; return 0; }
		$S mkdir -p "$2" && $S chown root:wheel "$2" && $S chmod 755 "$2" && $S rm -rf "$2/$n" && $S ditto "$1" "$2/$n" \
			&& $S chown -R root:wheel "$2/$n" || { echo "  FAILED: $2/$n"; RC=1; return 1; }
		[ -n "$3" ] && $S chmod "$3" "$2/$n"
		[ -d "$2/$n" ] && $S chmod -R u+rwX,go+rX,go-w "$2/$n"   # perm1: root-owned, readable by everyone
		$S xattr -dr com.apple.quarantine "$2/$n" 2>/dev/null
		if [ -d "$2/$n" ] && ! codesign --verify --deep --strict "$2/$n" >/dev/null 2>&1; then
			echo "  FAILED: $2/$n: its code signature does not verify"; RC=1; return 1
		fi
		if diff -rq "$1" "$2/$n" >/dev/null 2>&1; then echo "  verified: $2/$n"
		else echo "  FAILED: $2/$n differs from this build after the copy"; RC=1; fi
	}
	tool "$SRC/Collect Logs.app" "$XS"
	tool "$SRC/collect-xps-logs.command" "$XS" 755
	tool "$SRC/xps-set.sh" "$XS" 755                           # set1: the pane's quick switches
	tool "$SRC/Legacy Software Update.app" "$LS"
	tool "$SRC/update-old-macos.command" "$LS/Extras" 755
	tool "$SRC/machine-kind.sh" "$LS/Extras" 644
	tool "$SRC/install-extra-apps.command" "$LS/Extras" 755    # img1: the extra apps' updates
	tool "$SRC/extra-apps-catalog.txt" "$LS/Extras" 644
	tool "$SRC/xzdec-i386" "$LS/Extras" 755                    # xa25: unpacks .xz where tar cannot
	if [ -f "$SRC/net/netfetch.sh" ]; then          # netx1: curl + mbedTLS for the Extras scripts (TLS 1.3, current roots)
		$S mkdir -p "$XS" && $S rm -rf "$XS/net" && $S ditto "$SRC/net" "$XS/net" && $S chown -R root:wheel "$XS/net" \
			&& $S chmod -R u+rwX,go+rX,go-w "$XS/net" || { echo "  FAILED: $XS/net"; RC=1; }
		$S xattr -d -r com.apple.quarantine "$XS/net" 2>/dev/null || :
		diff -rq "$SRC/net" "$XS/net" >/dev/null 2>&1 && echo "  verified: $XS/net" || { echo "  FAILED: $XS/net differs after the copy"; RC=1; }
	fi
	# usb1: USB Installer Maker for the pane's button, with the package it puts on a stick (EFI and Extras) in READY.
	# Made beside the old copy and moved in when it is complete. On the same APFS volume it is a clone and takes no space.
	UM="$XS/EFI-Installer"; UN="$XS/EFI-Installer.new"; PK=
	for p in "$XPSSMC_PKG" "$SRC/.."; do
		[ -n "$p" ] && [ -r "$p/EFI/OC/config.plist" ] && [ -d "$p/Extras" ] && [ -d "$p/USB Installer Maker/USB Installer Maker.app" ] \
			&& PK=$(cd "$p" && pwd -P) && break
	done
	if [ -z "$PK" ]; then
		[ -d "$UM" ] && echo "  USB Installer Maker: the copy already installed stays (the EFI-XPS9550-READY folder was not found)" \
			|| echo "  NOTE: USB Installer Maker was not installed: open Install XPS EFI from the Extras folder of EFI-XPS9550-READY"
	elif [ "$(df -k "$XS" | awk 'NR == 2 { print $4 }')" -lt 2097152 ]; then
		echo "  NOTE: USB Installer Maker was not installed: less than 2 GB free. Open it from the EFI-XPS9550-READY folder"
	else
		prog 58 "Installing USB Installer Maker…"
		$S rm -rf "$UN"
		if $S mkdir -p "$UN/READY" && $S ditto "$PK/USB Installer Maker" "$UN" \
			&& { $S cp -cR "$PK/EFI" "$PK/Extras" "$UN/READY/" 2>/dev/null \
				|| { $S ditto "$PK/EFI" "$UN/READY/EFI" && $S ditto "$PK/Extras" "$UN/READY/Extras"; }; } \
			&& { [ ! -f "$PK/README-XPSSMC.txt" ] || $S cp "$PK/README-XPSSMC.txt" "$UN/READY/"; } \
			&& $S chown -R root:wheel "$UN" && $S chmod -R u+rwX,go+rX,go-w "$UN" \
			&& diff -rq "$PK/EFI" "$UN/READY/EFI" >/dev/null && diff -rq "$PK/Extras" "$UN/READY/Extras" >/dev/null \
			&& codesign --verify --deep --strict "$UN/USB Installer Maker.app" >/dev/null 2>&1; then
			$S xattr -dr com.apple.quarantine "$UN" 2>/dev/null
			$S rm -rf "$UM" && $S mv "$UN" "$UM" && echo "  verified: $UM" || { echo "  FAILED: $UM"; RC=1; }
		else
			$S rm -rf "$UN"; echo "  FAILED: USB Installer Maker could not be copied to $XS"; RC=1
		fi
	fi
fi
# vt1 (owner, 31 Dec 2026
#): VacuumTube goes into /Applications with the extras, not only through the Extra Apps sheet. Extra Apps does the
# work, from this package's own copy (--no-live: the network is not asked): one that is in and current stays, an open one is
# left alone, a disk without room is a plain line and no fault. Any other answer is a failed step
if { has pane || has tools; } && [ -f "$SRC/install-extra-apps.command" ] && [ -d "$SRC/VacuumTube.app" ]; then
	prog 59 "Installing VacuumTube…"
	if ps -axww -o command= 2>/dev/null | grep '/VacuumTube[.]app/Contents/MacOS/' > /dev/null; then
		echo "  VacuumTube is open, so it was left as it is. Quit it and install again to update it."
	else
		VTO=$($S /usr/bin/env EFI5920G_GUI=0 /bin/bash "$SRC/install-extra-apps.command" --install vacuumtube --targets / --no-live < /dev/null 2>&1)
		echo "$VTO" | grep '^  ' | grep -v '^  installer:'
		case "$VTO" in
		*"not enough free space"*) echo "  VacuumTube was left out: the disk has too little room for it" ;;
		*"  ok VacuumTube"*|*"already installed"*|*"  skipped on"*) : ;;
		*) echo "$VTO" | grep '^  ' > /dev/null || echo "  $(echo "$VTO" | grep . | tail -n 1)"
			echo "  FAILED: VacuumTube could not be installed"; RC=1 ;;
		esac
	fi
fi
# sdicons1 (16 Dec): a macOS on an SD card gets the SD card icon in the start-up picker (.contentFlavour; SD cards only)
if [ -f "$SRC/sd-flavour.sh" ]; then
	S=; [ $ROOT = 1 ] || S=sudo
	$S /bin/bash "$SRC/sd-flavour.sh" | sed 's/^/  /' || echo "  NOTE: sd-flavour.sh did not finish"
fi
# wake2b (17 Dec): the menu app writes one line per sleep / wake step to /Library/Logs/XPSSMC/wake.log (Collect Logs
# reads it). This runs as root, so it never works through a link: the folder is made only when missing, must be a
# root-owned real folder and loses any ACL / loose mode (chmod -N, 755) before the file is looked at; the file steps
# run inside the folder (cd -P, pwd -P checked); wake.log must be a plain root-owned file with one link, else it is
# moved aside (never deleted) and a new one made; then root:admin 664 so the menu app can write it.
if has app; then
	S=; [ $ROOT = 1 ] || S=sudo; WL=/Library/Logs/XPSSMC; wlok=1
	if [ -L /Library/Logs ] || [ "$(cd -P /Library/Logs 2>/dev/null && pwd -P)" != /Library/Logs ]; then wlok=0
	elif [ ! -e "$WL" ] && [ ! -L "$WL" ]; then $S mkdir -m 755 "$WL" && $S chown -h root:wheel "$WL" || wlok=0; fi
	[ $wlok = 1 ] && { [ -d "$WL" ] && [ ! -L "$WL" ] && [ "$(/usr/bin/stat -f %u "$WL")" = 0 ] || wlok=0; }
	[ $wlok = 1 ] && { $S chmod -h -N "$WL" 2>/dev/null; $S chmod -h 755 "$WL" && $S chown -h root:wheel "$WL" || wlok=0; }
	[ $wlok = 1 ] && (
		cd -P "$WL" && [ "$(pwd -P)" = "$WL" ] && [ "$(/usr/bin/stat -f %u .)" = 0 ] || exit 1
		ok() { [ -f wake.log ] && [ ! -L wake.log ] && [ "$(/usr/bin/stat -f %u wake.log)" = 0 ] && [ "$(/usr/bin/stat -f %l wake.log)" = 1 ]; }
		if { [ -e wake.log ] || [ -L wake.log ]; } && ! ok; then
			$S mv -n wake.log "wake.log.set-aside-$(date +%Y%m%d-%H%M%S)-$$" || exit 1
			{ [ -e wake.log ] || [ -L wake.log ]; } && exit 1
		fi
		[ -e wake.log ] || (umask 022; $S touch wake.log) || exit 1
		ok && $S chmod -h -N wake.log 2>/dev/null; ok && $S chown -h root:admin wake.log && $S chmod -h 664 wake.log
	) || wlok=0
	[ $wlok = 1 ] || echo "  note: $WL/wake.log not set up (the menu app uses ~/Library/Logs/XPSSMC/wake.log instead)"
fi
# color1 (owner 17 Dec 2026): the 9550 4K panel's colour profiles for every user: "Colour LCD" (a DisplayCAL measurement
# of this panel, named like Apple's own) and MacBook-like 6500K, Warm 5800K, D50 Print 5000K, Night 4500K made from it.
# The menu app picks "Colour LCD" once on the 4K panel; Displays > Colour Profile has all five. Only our files are touched.
if has app && [ -d "$SRC/color" ]; then   # color1b: never through a link
	S=; [ $ROOT = 1 ] || S=sudo; CSP=/Library/ColorSync/Profiles; cok=1; SRCA=$(cd "$SRC/color" && pwd -P) || cok=0
	[ -L /Library ] || [ "$(cd -P /Library 2>/dev/null && pwd -P)" != /Library ] && cok=0
	for p in /Library/ColorSync "$CSP"; do
		[ $cok = 1 ] || break
		if [ ! -e "$p" ] && [ ! -L "$p" ]; then $S mkdir -m 755 "$p" && $S chown -h root:wheel "$p" || cok=0; fi
		[ $cok = 1 ] && [ -d "$p" ] && [ ! -L "$p" ] && [ "$(/usr/bin/stat -f %u "$p")" = 0 ] && $S chmod -h go-w "$p" || cok=0
	done
	[ $cok = 1 ] && (
		cd -P "$CSP" && [ "$(pwd -P)" = "$CSP" ] && [ "$(/usr/bin/stat -f %u .)" = 0 ] || exit 1
		cn=0; bad=0
		if [ -e "./XPS9550-4K-Web-D65-sRGB.icc" ] || [ -L "./XPS9550-4K-Web-D65-sRGB.icc" ]; then   # color6: it was the MacBook & Web one twice
			$S rm -f "./XPS9550-4K-Web-D65-sRGB.icc" && echo "  removed the old Web & sRGB profile. If you were using it, pick \"MacBook & Web\" in Displays > Colour Profile"
		fi
		for f in "$H"/Library/ColorSync/Profiles/XPS9550-4K-*.icc; do   # color6: only named, never touched
			[ -e "$f" ] && echo "  note: an older copy is in your own profiles folder: $f. Delete it, log out and back in, then pick the profile again"
		done
		for f in "$SRCA"/XPS9550-4K-*.icc; do
			[ -f "$f" ] || continue
			b=$(basename "$f")
			$S rm -f "./$b" && $S cp "$f" "./$b" && $S chown -h root:wheel "./$b" && $S chmod -h 644 "./$b" \
				&& [ -f "./$b" ] && [ ! -L "./$b" ] && { $S /usr/bin/xattr -d com.apple.quarantine "./$b" 2>/dev/null; :; } && cmp -s "$f" "./$b" && cn=$((cn + 1)) || { echo "  FAILED: colour profile $b"; bad=1; }   # color3: no quarantine
		done
		[ $cn -gt 0 ] && echo "  verified: $cn colour profiles in $CSP (Displays > Colour Profile; \"Colour LCD (Calibrated)\" is the default)"
		exit $bad
	) || cok=0
	[ $cok = 1 ] || { echo "  FAILED: colour profiles not installed ($CSP must be a root-owned folder, not a link)"; RC=1; }
fi
# xps-cj1 (owner, 10 Dec 2026: perfect combo jack): the headphone jack helper - headset type (Apple / Android or older
# Nokia / Sony wiring), the headset microphone as the input while it is plugged in, headset buttons. A root LaunchDaemon
# (it talks to the sound chip through AppleALC); its settings file is writable by administrators (the pane's Sound tab).
if has app || has jack; then
	prog 60 "Installing the headphone jack helper…"
	S=; [ $ROOT = 1 ] || { S=sudo; echo "The headphone jack helper goes in /Library: macOS asks for your password."; }
	XS="/Library/Application Support/XPSSMC"; CJD=/Library/LaunchDaemons/org.xpssmc.combojack.plist
	if [ -f "$SRC/combojack/xps-combojack" ] && [ -f "$SRC/combojack/org.xpssmc.combojack.plist" ]; then
		$S launchctl bootout system/org.xpssmc.combojack 2>/dev/null || $S launchctl unload "$CJD" 2>/dev/null
		$S mkdir -p "$XS" /Library/Logs/XPSSMC && $S chown root:wheel "$XS" && $S chmod 755 "$XS" /Library/Logs/XPSSMC \
			&& $S cp -X "$SRC/combojack/xps-combojack" "$XS/xps-combojack" && $S chown root:wheel "$XS/xps-combojack" \
			&& $S chmod 755 "$XS/xps-combojack" && $S cp -X "$SRC/combojack/org.xpssmc.combojack.plist" "$CJD" \
			&& $S chown root:wheel "$CJD" && $S chmod 644 "$CJD" || { echo "  FAILED: copying the headphone jack helper"; RC=1; }
		$S xattr -d com.apple.quarantine "$XS/xps-combojack" 2>/dev/null
		if [ ! -f "$XS/combojack.conf" ]; then        # first install: defaults (detect, microphone, buttons, notice on)
			printf 'mode=auto\nmic=1\nbuttons=1\nnotice=1\nlearn=0\n' | $S tee "$XS/combojack.conf" >/dev/null
		fi
		$S chown root:admin "$XS/combojack.conf" && $S chmod 664 "$XS/combojack.conf"
		if cmp -s "$SRC/combojack/xps-combojack" "$XS/xps-combojack"; then
			$S launchctl bootstrap system "$CJD" 2>/dev/null || $S launchctl load -w "$CJD" 2>/dev/null
			sleep 2
			if $S launchctl print system/org.xpssmc.combojack 2>/dev/null | grep -q 'state = running'; then
				echo "  verified: headphone jack helper running ($("$XS/xps-combojack" --version 2>/dev/null))"
			else
				echo "  FAILED: the headphone jack helper did not start (see /Library/Logs/XPSSMC/combojack.err)"; RC=1
			fi
		else
			echo "  FAILED: $XS/xps-combojack differs from this build after the copy"; RC=1
		fi
	else
		echo "  NOTE: the headphone jack helper is not in this Extras folder"
	fi
fi
# uv1 (owner, 30 Dec 2026: a voltage shift):
# the helper that lowers the processor's voltage and, in Low Power Mode, its power limits, through XPSSMC 1.4.22.
# uv1b (owner, 30 Dec): uv-1 to uv-125 (millivolts) sets it up, uv-off takes
# it out and is remembered. Without a pick, one that is set up gets this build's helper and keeps its settings.
# uv1c (owner, 30 Dec) and uv100 (owner, 31 Dec): 100 mV where nothing was
# chosen yet; the installer sends uv-100 then, Terminal's plain run does the same here. An undervolt.conf that is there stays as it is.
UVM=; UVS="/Library/Application Support/XPSSMC"; UVD=/Library/LaunchDaemons/org.xpssmc.undervolt.plist
for w in $WANT; do case "$w" in uv-off) UVM=off ;; uv-[1-9]|uv-[1-9][0-9]|uv-1[01][0-9]|uv-12[0-5]) UVM=${w#uv-} ;; esac; done
uvgone() { local i; for i in 1 2 3 4 5 6; do $S launchctl print system/org.xpssmc.undervolt >/dev/null 2>&1 || return 0; sleep 1; done; return 1; }   # bootout may return before the helper has ended
[ -n "$XPSSMC_EXTRAS" ] || [ -f "$UVS/undervolt.conf" ] || UVM=100
uvset() {   # uvset on=1 mv=80 lowmv=80: these lines into undervolt.conf, the other settings there stay
	local k c
	k=$(echo "$*" | sed 's/=[0-9]*//g; s/ /|/g')
	if [ -f "$UVS/undervolt.conf" ]; then c=$(cat "$UVS/undervolt.conf"); else
		c=$(printf '%s\n' '# on 1 or 0; mv, lowmv: millivolts below stock, normally and in Low Power Mode (0 to 125)' \
			'# pl1 pl2, lowpl1 lowpl2: long and short power limit in watts, normally and in Low Power Mode (0 0 = the BIOS values)' \
			'# uv1d: 20 and 25 W are the defaults in Low Power Mode' mv=100 lowmv=100 pl1=0 pl2=0 lowpl1=20 lowpl2=25)
	fi
	$S mkdir -p "$UVS"
	{ printf '%s\n' "$c" | grep -vE "^[[:space:]]*($k)[[:space:]]*="; printf '%s\n' "$@"; } | $S tee "$UVS/undervolt.conf" >/dev/null
	$S chown root:admin "$UVS/undervolt.conf" && $S chmod 664 "$UVS/undervolt.conf" || { echo "  FAILED: writing the undervolt settings"; RC=1; }
}
# uv1d (first run on the laptop, 31 Dec 2026): at 15 W the processor fell to 800 MHz while the graphics worked, so 20 W for long loads.
uvlow() {   # once: the old default pair 15/25 in a file that is there becomes 20/25; any other value is somebody's own and stays
	[ -f "$UVS/undervolt.conf" ] && ! grep -q '^# uv1d' "$UVS/undervolt.conf" || return 0
	if grep -qx 'lowpl1=15' "$UVS/undervolt.conf" && grep -qx 'lowpl2=25' "$UVS/undervolt.conf"; then
		uvset lowpl1=20 lowpl2=25
		echo "Undervolt: 20 W in Low Power Mode for long loads (was 15 W)"
	fi
	echo '# uv1d: 20 and 25 W are the defaults in Low Power Mode' | $S tee -a "$UVS/undervolt.conf" >/dev/null
}
if [ "$UVM" = off ]; then
	S=; [ $ROOT = 1 ] || S=sudo
	uvset on=0                                     # uv1c: remembered, so that the default doesn't bring it back
	if [ -f "$UVD" ] || [ -f "$UVS/xps-undervolt" ]; then
		prog 62 "Switching the undervolt off…"
		$S launchctl bootout system/org.xpssmc.undervolt 2>/dev/null || $S launchctl unload "$UVD" 2>/dev/null   # it puts Dell's values back as it ends
		uvgone; UVG=$?
		$S rm -f "$UVD" "$UVS/xps-undervolt" "$UVS/undervolt.state" "$UVS/undervolt.run"
		if [ $UVG = 0 ] && [ ! -f "$UVD" ]; then
			echo "Undervolt: off, Dell's own voltage and power limits"
		else
			echo "  FAILED: the undervolt helper is still there"; RC=1
		fi
	else
		echo "Undervolt: off already"
	fi
elif [ -n "$UVM" ] || { has app && [ -f "$UVD" ]; }; then
	prog 62 "Setting up the undervolt…"
	S=; [ $ROOT = 1 ] || { S=sudo; echo "The undervolt helper goes in /Library: macOS asks for your password."; }
	XS="$UVS"
	if [ -f "$SRC/undervolt/xps-undervolt" ] && [ -f "$SRC/undervolt/org.xpssmc.undervolt.plist" ]; then
		$S launchctl bootout system/org.xpssmc.undervolt 2>/dev/null || $S launchctl unload "$UVD" 2>/dev/null
		uvgone
		$S mkdir -p "$XS" /Library/Logs/XPSSMC && $S chown root:wheel "$XS" && $S chmod 755 "$XS" /Library/Logs/XPSSMC \
			&& $S cp -X "$SRC/undervolt/xps-undervolt" "$XS/xps-undervolt" && $S chown root:wheel "$XS/xps-undervolt" \
			&& $S chmod 755 "$XS/xps-undervolt" && $S cp -X "$SRC/undervolt/org.xpssmc.undervolt.plist" "$UVD" \
			&& $S chown root:wheel "$UVD" && $S chmod 644 "$UVD" || { echo "  FAILED: copying the undervolt helper"; RC=1; }
		$S xattr -d com.apple.quarantine "$XS/xps-undervolt" 2>/dev/null
		uvlow
		if [ -n "$UVM" ]; then                     # uv1b: the pick, for both modes; the power limits in the file stay
			uvset on=1 "mv=$UVM" "lowmv=$UVM"
			echo "Undervolt: $UVM mV, and 20 W in Low Power Mode (25 W in short bursts) unless undervolt.conf says otherwise"
		fi
		if cmp -s "$SRC/undervolt/xps-undervolt" "$XS/xps-undervolt"; then
			$S launchctl bootstrap system "$UVD" 2>/dev/null || $S launchctl load -w "$UVD" 2>/dev/null
			sleep 2
			if $S launchctl print system/org.xpssmc.undervolt 2>/dev/null | grep -q 'state = running'; then
				echo "  verified: undervolt helper running ($("$XS/xps-undervolt" --version 2>/dev/null)); $("$XS/xps-undervolt" --status 2>/dev/null | head -n 1)"
			else
				echo "  FAILED: the undervolt helper did not start (see /Library/Logs/XPSSMC/undervolt.err)"; RC=1
			fi
		else
			echo "  FAILED: $XS/xps-undervolt differs from this build after the copy"; RC=1
		fi
	else
		echo "  NOTE: the undervolt helper is not in this Extras folder"
	fi
fi
if has installer; then
	prog 65 "Copying Install XPS EFI to Applications…"
	IA="${XPSSMC_INSTALLER_APP:-$SRC/../../../../Install XPS EFI.app}"
	if [ -d "$IA" ] && [ "$IA" != "/Applications/Install XPS EFI.app" ]; then
		place "$IA" "/Applications/Install XPS EFI.app"
	elif [ "$IA" = "/Applications/Install XPS EFI.app" ]; then
		echo "Install XPS EFI: running from /Applications already - left as it is"
	fi
fi
if has login; then                  # the menu bar app at every login (the same agent as its Start at Login item)
	prog 80 "Setting the menu bar app to open at login…"
	mkdir -p "$H/Library/LaunchAgents"; own "$H/Library/LaunchAgents"
	cat > "$LA" <<'PL'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.xpssmc.monitor</string>
	<key>ProgramArguments</key>
	<array>
		<string>/Applications/XPSSMC.app/Contents/MacOS/XPSSMCMonitor</string>
	</array>
	<key>RunAtLoad</key>
	<true/>
	<key>LimitLoadToSessionType</key>
	<string>Aqua</string>
</dict>
</plist>
PL
	own "$LA"; chmod 644 "$LA"
	plutil -lint "$LA" >/dev/null 2>&1 && echo "  verified: login item $LA" || { echo "  FAILED: login item does not parse"; RC=1; }
fi
# mu1c (17 Dec, owner: several user accounts on one install): every account, and every account made later, gets the
# menu bar app at login, its per-user fixes and no shadowing per-user pane. An all-users LaunchAgent runs user-setup.sh
# as each user at their login, once per install (RunAtLoad only, no KeepAlive: it exits in seconds and never keeps the
# laptop awake). Mac OS X 10.5+, root only. Root writes only under /Library (temp file + rename, links replaced, never
# followed); nothing in a user's home is touched as root: user-setup.sh does that as the user.
# Set MU_R (volume prefix, "" = this system) MU_LABEL MU_APP MU_EXE MU_PANES MU_OLDPANES MU_OLDLABELS MU_SUP (path inside
# that system) MU_FIX MU_FIXENV MU_UID (the installing user's uid, skipped in the logged-in loop), then call mu_helper.
# tp1 (owner 17 Dec): per-user trackpad defaults, run as each user by user-setup.sh at login and once for the
# installing user below. Once per account: a later change in System Settings or the pane stays.
xps_userfix() {
	cat <<'TPEOF'
#!/bin/bash
# XPSSMC per-user trackpad defaults (tp1). Force Click off (it made a normal click hard to do), and
# "Look up & data detectors" on Tap with Three Fingers. Runs as the user, once per account.
[ "$(id -u)" -ge 500 ] || exit 0
[ "$(defaults read org.xpssmc.monitor TrackpadDefaults 2>/dev/null)" = tp1 ] && exit 0
bad=0
defaults write NSGlobalDomain com.apple.trackpad.forceClick -bool false || bad=1
for d in com.apple.AppleMultitouchTrackpad com.apple.driver.AppleBluetoothMultitouch.trackpad; do
	defaults write $d ForceSuppressed -bool true || bad=1
	defaults write $d TrackpadThreeFingerTapGesture -int 2 || bad=1
done
defaults -currentHost write NSGlobalDomain com.apple.trackpad.threeFingerTapGesture -int 2 || bad=1
[ $bad = 0 ] || { echo "Trackpad: could not write every setting; tried again next time."; exit 1; }
defaults write org.xpssmc.monitor TrackpadDefaults tp1
A=/System/Library/PrivateFrameworks/SystemAdministration.framework/Resources/activateSettings
[ -x "$A" ] && "$A" -u >/dev/null 2>&1
echo "Trackpad: Force Click off, three-finger tap looks up words and data."
exit 0
TPEOF
}
mu_put() {      # mu_put <dest> <mode>: stdin -> dest, as root:wheel, through a temp file in the same folder
	local t
	if [ -L "$1" ] || { [ -e "$1" ] && [ ! -f "$1" ]; }; then echo "  FAILED: $1 is a link or not a plain file."; return 1; fi
	t=$(mktemp "$(dirname "$1")/.mu1.XXXXXX") || return 1
	cat > "$t" && chown root:wheel "$t" && chmod "$2" "$t" && mv -f "$t" "$1" || { rm -f "$t"; return 1; }
}
mu_helper() {
	local sd="$MU_R$MU_SUP" la="$MU_R/Library/LaunchAgents/$MU_LABEL.usersetup.plist" gen n u h
	[ "$(id -u)" = 0 ] || { echo "  Other user accounts: skipped (needs the installer's administrator run)."; return 0; }
	if [ -z "$MU_R" ] && [ "$(uname -r | cut -d. -f1)" -lt 9 ]; then
		echo "  Other user accounts: Mac OS X 10.4 has no all-users login agents; each account gets it from its own install."; return 0
	fi
	if [ -n "$MU_R" ] && diskutil info "$MU_R" 2>/dev/null | grep -i -q 'Owners: *Disabled'; then
		echo "  FAILED: $MU_R ignores file owners; the all-users login helper was not put there."; return 1
	fi
	gen=$(date +%Y%m%d%H%M%S)
	for d in "$MU_R/Library" "$MU_R/Library/Application Support" "$MU_R/Library/LaunchAgents" "$sd"; do   # every part, no links
		[ -L "$d" ] && { echo "  FAILED: $d is a link; not writing through it."; return 1; }
	done
	for d in "$MU_R/Library/LaunchAgents" "$sd"; do
		mkdir -p "$d" && chown root:wheel "$d" && chmod 755 "$d" || return 1
	done
	mu_put "$sd/user-setup.sh" 755 <<'MUEOF' || return 1
#!/bin/sh
# mu1c (17 Dec): per-user setup at login, for every account on this Mac (new ones too). Run as the logged-in user by
# /Library/LaunchAgents/<label>.usersetup.plist (RunAtLoad only, no KeepAlive: it runs for a few seconds and exits).
# Reads user-setup.conf beside it (root-owned, written by the extras installer): LABEL APP EXE PANES OLDPANES OLDLABELS GEN FIX FIXENV.
# Once per installed generation per user: removes shadowing per-user pane copies, writes (first time) or refreshes the
# menu bar app's per-user login agent, runs the project's per-user fixes (Acer: login + userfix) and starts the app if
# this user's session has none. A user who later switches Start at Login off keeps it off (only the first run adds it).
# Mac OS X 10.5 - macOS 26; no pgrep / PlistBuddy needed.
D=$(cd "$(dirname "$0")" && pwd)
. "$D/user-setup.conf" 2>/dev/null || exit 0
U=$(id -u); [ "$U" -ge 500 ] 2>/dev/null || exit 0      # login users only (not root, not _daemons)
[ -n "$HOME" ] && [ -d "$HOME" ] && [ -w "$HOME" ] || exit 0
M="$HOME/Library/Preferences/$LABEL.usersetup"          # the generation this user last got
seen=$(cat "$M" 2>/dev/null)
[ -n "$GEN" ] && [ "$GEN" = "$seen" ] && exit 0
[ -x "$APP/Contents/MacOS/$EXE" ] || exit 0
L="$HOME/Library/Logs"; mkdir -p "$L" "$HOME/Library/LaunchAgents" "$HOME/Library/Preferences" 2>/dev/null
O="$L/$LABEL.usersetup.log"
exec >>"$O" 2>&1
echo "== $(date) user $(id -un) ($U), generation $GEN (last: ${seen:-none})"
# move, never delete: into a folder of our own (no privacy permission needed, unlike the Trash on 10.15+)
T="$HOME/Library/Application Support/$LABEL/aside"; TS=$(date +%Y%m%d%H%M%S); bad=0
aside() {
	mkdir -p "$HOME/Library/Application Support/$LABEL" && mkdir -p -m 700 "$T" &&
		mv "$1" "$T/$(basename "$1").mu1-$TS" && { echo "moved $1 to $T"; return 0; }
	echo "could not move $1 aside (tried again at the next login)"; bad=1; return 1
}
for p in $PANES; do                                      # an all-users pane is there: a per-user copy would shadow it
	[ -d "/Library/PreferencePanes/$p" ] || continue
	for q in $PANES $OLDPANES; do [ -d "$HOME/Library/PreferencePanes/$q" ] && aside "$HOME/Library/PreferencePanes/$q"; done
	for q in com.apple.preferencepanes.cache com.apple.preferencepanes.searchindexcache; do
		[ -f "$HOME/Library/Caches/$q" ] && aside "$HOME/Library/Caches/$q"
	done
	break
done
for l in $OLDLABELS; do                                 # another menu app's agent this machine no longer uses
	[ -f "$HOME/Library/LaunchAgents/$l.plist" ] && aside "$HOME/Library/LaunchAgents/$l.plist"
done
LA="$HOME/Library/LaunchAgents/$LABEL.plist"
had=0; [ -f "$LA" ] && had=1
off=0; [ $had = 1 ] && grep -q '<key>Disabled</key>' "$LA" && off=1     # 10.5: launchctl unload -w keeps it in the file
agent() {
	t=$(mktemp "$HOME/Library/LaunchAgents/.$LABEL.XXXXXX") || return 1
	cat > "$t" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>$LABEL</string>
	<key>ProgramArguments</key>
	<array>
		<string>$APP/Contents/MacOS/$EXE</string>
	</array>
	<key>RunAtLoad</key>
	<true/>
	<key>LimitLoadToSessionType</key>
	<string>Aqua</string>
</dict>
</plist>
PL
	chmod 644 "$t" && mv -f "$t" "$LA"
}
if [ -z "$seen" ] && [ $had = 0 ]; then agent && echo "login agent added: $LA"
elif [ $off = 1 ]; then echo "login agent left as it is (switched off in it)"
elif [ $had = 1 ]; then agent && echo "login agent refreshed: $LA"
else echo "login agent left off (this user switched Start at Login off)"; fi
# the project's own per-user fixes (Acer: Tap to click / AirDrop seeds only where never set, launch keys, webcam
# agent, colour profiles), from the installed copy of its extras script
safe() {        # root-owned and not writable by group or others (file and its folder), not a link
	[ -e "$1" ] && [ ! -L "$1" ] || return 1
	set -- $(ls -ldn "$1"); case "$1" in ?????w*|????????w*) return 1 ;; esac; [ "$3" = 0 ]
}
if [ -n "$FIX" ] && [ -f "$FIX" ] && ! { safe "$FIX" && safe "$(dirname "$FIX")"; }; then
	echo "per-user fixes skipped: $FIX is not root-owned and protected"
elif [ -n "$FIX" ] && [ -f "$FIX" ]; then
	w="userfix"; [ -z "$seen" ] && w="login userfix"
	( cd "$(dirname "$FIX")" && /usr/bin/env $FIXENV EFI5920G_EXTRAS="$w" EFI5920G_USER="$(id -un)" EFI5920G_HOME="$HOME" /bin/bash "$FIX" )
	r=$?; echo "per-user fixes ($w): exit $r"
	[ $r = 0 ] || case "$FIX" in */xps-userfix.sh) bad=1 ;; esac   # tp1b: trackpad defaults, tried again
fi
if [ $bad = 0 ]; then echo "$GEN" > "$M"; else echo "not marked done: tried again at the next login"; fi
# start the app in this session when the login agent did not (it was only just written); one per user
running() { ps -axo uid=,comm= 2>/dev/null | awk -v u="$U" -v e="/$EXE" '$1 == u && index($0, e) { f = 1 } END { exit !f }'; }
if [ -f "$LA" ] && [ $had = 0 ]; then
	sleep 4
	running || { open "$APP" && echo "started $APP"; }
fi
exit 0
MUEOF
	{ echo "LABEL='$MU_LABEL'"; echo "APP='$MU_APP'"; echo "EXE='$MU_EXE'"; echo "PANES='$MU_PANES'"
	  echo "OLDPANES='$MU_OLDPANES'"; echo "OLDLABELS='$MU_OLDLABELS'"; echo "GEN='$gen'"; echo "FIX='$MU_FIX'"
	  echo "FIXENV='$MU_FIXENV'"; } | mu_put "$sd/user-setup.conf" 644 || return 1
	mu_put "$la" 644 <<MUPL || return 1
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>$MU_LABEL.usersetup</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>$MU_SUP/user-setup.sh</string>
	</array>
	<key>RunAtLoad</key>
	<true/>
	<key>LimitLoadToSessionType</key>
	<string>Aqua</string>
</dict>
</plist>
MUPL
	plutil -lint "$la" >/dev/null 2>&1 && sh -n "$sd/user-setup.sh" || { echo "  FAILED: the all-users login helper does not check out ($la)."; return 1; }
	n=""; for h in "$MU_R"/Users/*; do
		u=${h##*/}; case "$u" in Shared|Guest|.*|*[!A-Za-z0-9._-]*) continue ;; esac
		[ -d "$h/Library" ] && n="$n $u"
	done
	echo "  Every user account gets it at its next login${n:+ (here:$n)}, and new accounts too: $la"
	# accounts logged in right now (fast user switching), on this system, 10.11+: run it in their session now
	if [ -z "$MU_R" ] && [ "$(uname -r | cut -d. -f1)" -ge 15 ]; then
		for u in $(who 2>/dev/null | awk '$2 == "console" { print $1 }' | sort -u); do
			case "$u" in ''|root|*[!A-Za-z0-9._-]*) continue ;; esac
			n=$(id -u "$u" 2>/dev/null) || continue
			case "$n" in ''|*[!0-9]*) continue ;; esac
			[ "$n" = "$MU_UID" ] && continue
			launchctl bootout "gui/$n/$MU_LABEL.usersetup" 2>/dev/null
			launchctl bootstrap "gui/$n" "$la" 2>/dev/null && echo "  Set up now for $u (logged in)."
		done
	fi
	return 0
}
if has app; then
	prog 90 "Starting the menu bar app…"
	started=0
	if has login && [ -f "$LA" ]; then
		launchctl bootout "gui/$UID_/org.xpssmc.monitor" 2>/dev/null || asuser launchctl bootout "gui/$UID_/org.xpssmc.monitor" 2>/dev/null
		sleep 1
		if launchctl bootstrap "gui/$UID_" "$LA" 2>/dev/null || asuser launchctl bootstrap "gui/$UID_" "$LA" 2>/dev/null; then
			started=1
			echo "Loaded the login item (launchctl gui/$UID_ org.xpssmc.monitor)"
		fi
	fi
	[ $started = 1 ] || asuser open /Applications/XPSSMC.app
	P=""
	for i in 1 2 3 4 5 6; do sleep 1; P=$(pgrep -x XPSSMCMonitor | head -1); [ -n "$P" ] && break; done
	if [ -z "$P" ] && [ $started = 1 ]; then asuser open /Applications/XPSSMC.app; sleep 2; P=$(pgrep -x XPSSMCMonitor | head -1); fi
	if [ -n "$P" ] && ps -o comm= -p "$P" 2>/dev/null | grep -q "^/Applications/XPSSMC.app/"; then
		echo "  verified: XPSSMC is running (pid $P) from /Applications/XPSSMC.app $(ver /Applications/XPSSMC.app)$( [ $started = 1 ] && echo ", started by its login item")"
	elif [ -n "$P" ]; then
		echo "  verified: XPSSMC is running (pid $P)"
	else
		echo "  FAILED: XPSSMC did not start - open it from Applications"; RC=1
	fi
fi
if has login; then
	prog 85 "Setting up XPSSMC for every user account…"
	echo "Every user account (and new ones):"
	MU_R=""; MU_LABEL=org.xpssmc.monitor; MU_APP=/Applications/XPSSMC.app; MU_EXE=XPSSMCMonitor; MU_PANES=XPSSMC.prefPane
	MU_OLDPANES=""; MU_OLDLABELS=""; MU_SUP="/Library/Application Support/XPSSMC"; MU_FIX=""; MU_FIXENV=""; MU_UID="$UID_"
	if [ $ROOT = 1 ] && [ ! -L "/Library/Application Support" ] && [ ! -L "$MU_SUP" ]; then   # tp1: before mu_helper, which starts it for users logged in now
		mkdir -p "$MU_SUP" && xps_userfix | mu_put "$MU_SUP/xps-userfix.sh" 755 && MU_FIX="$MU_SUP/xps-userfix.sh" || RC=1
	fi
	mu_helper || RC=1
	if [ "$U" != root ]; then xps_userfix | asuser /usr/bin/env HOME="$H" /bin/bash -s || RC=1; fi   # tp1: this user, now
fi
# 2.8.3: Parallels Desktop - devices and privacy (its own log lines; a Parallels step that fails does not fail the extras)
if has parallels; then
	prog 92 "Setting up Parallels Desktop…"
	if [ -f "$SRC/setup-parallels.command" ]; then
		# 2.8.7: its lines also kept for Collect Logs (the installer's own result file goes with the next restart)
		PLOG=$(mktemp /tmp/xpssmc-parallels.XXXXXX) || PLOG=/dev/null   # last1: not a fixed name
		XPSSMC_USER="$U" XPSSMC_HOME="$H" /bin/bash "$SRC/setup-parallels.command" 2>&1 | tee "$PLOG"
		if [ $ROOT = 1 ]; then
			mkdir -p /Library/Logs/XPSSMC 2>/dev/null && cat "$PLOG" > /Library/Logs/XPSSMC/setup-parallels.log 2>/dev/null
		fi
	else
		echo "Parallels: setup-parallels.command is not in this payload"
	fi
fi
# addons1 (30 Dec 2026; owner, 27 Dec): the test add-on that is a program, not a driver. Off until picked in Install XPS EFI
# (Advanced, Add-ons…). A step here that fails does not fail the extras; its line says what happened.
#   cstate / cstate-off   C-State Analyzer Viewer 0.8.1 build 94 (MIT, github.com/maddog860/C-State-Analyzer) into Applications,
#                         from its release zip as it is / our copy out again (a copy we didn't put there is left alone)
AOS="$SRC/addons"; AOM="/Library/Application Support/XPSSMC"; CA="/Applications/C-State Analyzer Viewer.app"
aomark() { [ -d "$AOM" ] && [ ! -L "$AOM" ] && printf '%s\n' "$2" > "$AOM/addon-$1.txt" && chmod 644 "$AOM/addon-$1.txt"; }
if has cstate; then
	CZ="$AOS/CState_Analyzer_V0_8_1.release.zip"
	if [ $ROOT != 1 ]; then echo "C-State Analyzer: not installed, this needs Install XPS EFI (an administrator)"
	elif [ ! -f "$CZ" ]; then echo "C-State Analyzer: not installed, it is not in this copy of the installer"
	elif [ "$(shasum -a 256 "$CZ" | cut -d' ' -f1)" != 4390d6164d8b6d1ac8f937cde5f04c136844387afd84cefe206a6617da82c3a9 ]; then
		echo "C-State Analyzer: not installed, its file in this copy of the installer is damaged"
	elif [ "$(sw_vers -productVersion 2>/dev/null | cut -d. -f1)" -lt 13 ] 2>/dev/null; then echo "C-State Analyzer: not installed, it needs macOS 13 or later"
	elif [ -L "$CA" ] || { [ -e "$CA" ] && [ ! -f "$AOM/addon-cstate.txt" ]; }; then
		echo "C-State Analyzer: there is a copy in Applications that this installer didn't put there, so it stays as it is"
	else
		CT=$(mktemp -d /tmp/xpssmc-cstate.XXXXXX) && ditto -x -k "$CZ" "$CT" 2>/dev/null; CN="$CT/C-State-Analyzer-v0.8.1-build94/C-State Analyzer Viewer.app"
		if [ -n "$CT" ] && [ -d "$CN" ] && [ "$(ver "$CN")" = 0.8.1 ]; then
			rm -rf "$CA"; ditto "$CN" "$CA" && diff -rq "$CN" "$CA" >/dev/null && chown -R root:admin "$CA" && chmod -R u+rwX,go+rX,go-w "$CA" && {
				xattr -dr com.apple.quarantine "$CA" 2>/dev/null
				# its author signs it ad hoc; a seal that doesn't verify on this macOS is made anew, ad hoc as well
				if codesign --verify --deep --strict "$CA" >/dev/null 2>&1; then cs="its author's signature verifies"
				elif { xattr -cr "$CA" 2>/dev/null; codesign --force --deep -s - "$CA" >/dev/null 2>&1; } && codesign --verify --deep --strict "$CA" >/dev/null 2>&1; then cs="signed anew for this laptop"
				else cs="its signature doesn't verify, so the first time open it with a right-click, Open"; fi
				aomark cstate "0.8.1 build 94"
				echo "C-State Analyzer: C-State Analyzer Viewer 0.8.1 is in Applications ($cs). A capture asks for an administrator password"
				xcode-select -p >/dev/null 2>&1 || echo "  It runs on Apple's python3 from the Command Line Tools; macOS offers to install them the first time it needs them"
			} || { rm -rf "$CA"; echo "C-State Analyzer: FAILED, the copy into Applications didn't work"; }    # no half copy stays behind
		else echo "C-State Analyzer: FAILED, its release zip could not be unpacked"; fi
		case "$CT" in /tmp/xpssmc-cstate.*) rm -rf "$CT" ;; esac
	fi
elif has cstate-off; then
	if [ $ROOT = 1 ] && [ -f "$AOM/addon-cstate.txt" ] && [ ! -L "$AOM" ] && [ ! -L "$CA" ]; then
		rm -rf "$CA"; rm -f "$AOM/addon-cstate.txt"; echo "C-State Analyzer: taken out of Applications"
	else echo "C-State Analyzer: nothing of ours to take out"; fi
fi
# spot1 (owner, 24 Dec): corespotlightd used 8 to 13 min of processor time after every start; its index is built anew once, the old one is kept
if [ "$U" != root ] && [ "${XPSSMC_SPOT:-}" != no ]; then
	SPV=rebuild; [ "${XPSSMC_SPOT:-}" = back ] && SPV=back
	printf '%s' "Spotlight app index: "
	asuser /usr/bin/env HOME="$H" /bin/sh -s "$SPV" <<'SPOTEOF' || true
#!/bin/sh
# spotlight-app-index.sh rebuild|back : run as the user, never as root. Moves ~/Library/Metadata/CoreSpotlight (search inside Mail, Notes and
# other apps) aside, so macOS builds a new one; "back" puts the old one in place again. Nothing is deleted, no Spotlight setting is changed.
[ "$(id -u)" != 0 ] || { echo "not as root"; exit 2; }
M="$HOME/Library/Metadata"; N="$M/CoreSpotlight"; O="$M/CoreSpotlight.before-rebuild"; W="$M/CoreSpotlight.rebuilt"
D="$HOME/Library/Application Support/org.xpssmc.monitor"; K="$D/spotlight-app-index-1"   # done once, also when the old index is gone later
again() { killall corespotlightd 2>/dev/null; return 0; }   # macOS starts it again by itself
for f in "$HOME/Library" "$M" "$N" "$O" "$W" "$HOME/Library/Application Support" "$D" "$K"; do [ ! -L "$f" ] || { echo "a link, nothing changed: $f"; exit 2; }; done
case "$1" in
(rebuild)
	[ ! -e "$O" ] && [ ! -e "$K" ] || { echo "already done once"; exit 0; }
	[ -d "$N" ] || { echo "no index here"; exit 0; }
	mkdir -p "$D" && : > "$K" || { echo "no place for the note, nothing changed"; exit 1; }
	mv "$N" "$O" 2>/dev/null || { rm -f "$K"; echo "macOS didn't allow it (Full Disk Access), nothing changed"; exit 1; }
	again; echo "a new index is being built; the old one is $O" ;;
(back)
	[ -d "$O" ] || { echo "no old index to put back"; exit 1; }
	[ ! -e "$W" ] || { echo "already put back once: $W"; exit 1; }
	if [ -e "$N" ]; then mv "$N" "$W" || exit 1; fi
	mv "$O" "$N" || { [ ! -e "$W" ] || mv "$W" "$N"; exit 1; }
	again; echo "the old index is back" ;;
(*) echo "usage: spotlight-app-index.sh rebuild|back"; exit 2 ;;
esac
SPOTEOF
fi
prog 100 "Extras installed."
[ $RC = 0 ] && echo "Extras: all verified." || echo "Extras: something above FAILED."
exit $RC
