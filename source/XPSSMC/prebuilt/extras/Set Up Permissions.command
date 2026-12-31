#!/bin/bash
# Set Up Permissions.command - walks through every macOS permission our tools need on this Mac, one switch at a time.
# It writes no permission database, uses no sudo and changes no SIP setting: it only opens each tool once (so macOS
# lists it) and then opens the right Privacy & Security page with a plain line saying which switch to turn on.
# Optional first argument "reset": clears our own tools' old permission entries first (tccutil, our bundle IDs only).
# Works for all three laptop packages, from the disk image, a copied folder or Applications: it uses the tools it finds.
# Bash 2.05b (10.4) and later: no +=.

HERE=$(cd "$(dirname "$0")" && pwd); UP=$(dirname "$HERE")
DARWIN=$(uname -r | cut -d. -f1)
if [ "$DARWIN" -lt 13 ]; then
	echo "Nothing to set up here: Mac OS X $(sw_vers -productVersion) has no permission switches for apps (they start with OS X 10.9)."
	exit 0
fi
if [ "$DARWIN" -ge 22 ]; then
	P='x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension?'; WHERE="System Settings > Privacy & Security"
else
	P='x-apple.systempreferences:com.apple.preference.security?'; WHERE="System Preferences > Security & Privacy > Privacy"
fi
ARM=""; [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] && ARM=1
INST="/Library/Application Support/Acer5920G/EFI-Installer"   # the installed copies of the installer and its tools
XINST="/Library/Application Support/XPSSMC"                   # the XPS package's (USB Installer Maker is in its EFI-Installer; on the image in a folder of its own name)

pause() { read -r -p "   Press Return when it's done, or to skip ... " _; }
name() { /usr/bin/defaults read "$1/Contents/Info" CFBundleName 2>/dev/null || basename "$1" .app; }
bid() { /usr/bin/defaults read "$1/Contents/Info" CFBundleIdentifier 2>/dev/null; }
find_in() {   # find_in <app> <folders...>: the first copy, the Apple Silicon one on an Apple silicon Mac
	local n=$1 d; shift
	for d in "$@"; do
		[ -n "$ARM" ] && [ -d "$d/Apple Silicon/$n.app" ] && { echo "$d/Apple Silicon/$n.app"; return 0; }
		[ -d "$d/$n.app" ] && { echo "$d/$n.app"; return 0; }
	done
	return 1
}
FOUND=(); BARS=""; FILES=""
add() { FOUND[${#FOUND[@]}]=$1; }

# The menu bar apps: installed ones only when there are any, so another laptop's app from the image is never started
for d in /Applications "$HERE" "$HERE/Extras" "$UP"; do
	for n in AspireSMC XPSSMC LegacySMC; do
		a=$(find_in "$n" "$d") && { add "$a"; BARS="${BARS:+$BARS, }$n"; }
	done
	[ -z "$BARS" ] || break
done
if [ "$DARWIN" -ge 18 ]; then
	for n in "Install Acer EFI" "Install XPS EFI" "Install E6230 EFI" "USB Installer Maker" "Collect Logs"; do
		case "$n" in Install*) far=$UP ;; *) far=$(dirname "$UP") ;; esac   # two folders up may be another laptop's package
		a=$(find_in "$n" /Applications "$INST" "$INST/Extras" "$XINST" "$XINST/EFI-Installer" "$HERE" "$HERE/Extras" "$UP" "$UP/$n" "$far") && { add "$a"; FILES="${FILES:+$FILES, }$n"; }
	done
	a=$(find_in "Legacy Software Update" /Applications "$INST" "$INST/Extras" "$HERE" "$HERE/Extras" "$UP") && add "$a"
fi
[ ${#FOUND[@]} -gt 0 ] || { echo "None of our tools that need a permission were found. Install them first, or open this from the Extras folder of the package."; exit 1; }

if [ "$1" = reset ]; then
	echo "== Clearing old permission entries for our tools only"
	for a in "${FOUND[@]}"; do i=$(bid "$a"); case "$i" in org.acer5920g.*|as.acer5920g.*|org.xpssmc.*|org.legacysmc.*) tccutil reset All "$i" >/dev/null 2>&1 && echo "   reset $i";; esac; done
fi

echo "== Opening each tool once, so macOS lists it"
echo "   Prompts may appear now. Press Allow on each one that names our tools."
for a in "${FOUND[@]}"; do
	/usr/bin/xattr -dr com.apple.quarantine "$a" 2>/dev/null
	if open -g "$a"; then echo "   opened $(name "$a")"; else echo "   $(name "$a") did not open here, skipped"; fi
	sleep 2
done
pause

step() {   # step <pane> <title> <tools>
	[ -n "$3" ] || return 0
	echo; echo "== $2"
	echo "   Turn ON the switch for: $3"
	echo "   (If a tool is missing, press + under the list and choose it. If another page opens, go to $WHERE > $2.)"
	open "$P$1"; pause
}
step Privacy_Accessibility "Accessibility" "$BARS"
[ "$DARWIN" -ge 19 ] && step Privacy_ListenEvent "Input Monitoring" "$BARS"
if [ "$DARWIN" -ge 18 ]; then
	step Privacy_AllFiles "Full Disk Access" "$FILES"
	[ "$DARWIN" -ge 19 ] && step Privacy_FilesAndFolders "Files and Folders" "$FILES"
	echo; echo "== Automation"
	echo "   Automation can't be switched on ahead of time: macOS asks the first time a tool talks to another app."
	echo "   Allow it when one of our tools asks to control System Events. Already-answered ones are here:"
	open "${P}Privacy_Automation"; pause
fi

if [ -n "$BARS" ]; then
	echo; echo "== Restarting the menu bar app so the switches take effect (no Quit & Reopen needed)"
	for a in "${FOUND[@]}"; do case "$(bid "$a")" in org.acer5920g.monitor|org.xpssmc.monitor|org.legacysmc.monitor)
		e=$(/usr/bin/defaults read "$a/Contents/Info" CFBundleExecutable); pkill -x "$e"; sleep 1; open -g "$a"; echo "   restarted $(name "$a")";; esac; done
fi
echo; echo "Done. Every permission our tools use on macOS $(sw_vers -productVersion) has been offered."
