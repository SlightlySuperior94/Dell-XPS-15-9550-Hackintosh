#!/bin/bash
# UI round 2: plain steps and results (SCRIPTS-STYLE.md); behaviour unchanged
# setup-parallels.command - Parallels Desktop on the XPS 15 9550 (2.8.3, owner
#).
#   ./setup-parallels.command        as you (Terminal), or from Install XPS EFI (root, XPSSMC_USER / XPSSMC_HOME)
# What it does, each step checked and logged:
#  1. New external USB devices: Parallels asks what to do (prlsrvctl set --external-dev-auto-connect ask;
#     XPSSMC_PRL_AUTOCONNECT=guest connects them to the running VM without asking, =host keeps them on the Mac).
#  2. The laptop's own USB devices (on ports the USB map marks internal, UsbConnector 255: Bluetooth, webcam,
#     touchscreen) stay with macOS: no VM assignment, autoconnect "host". The 17:40 log had Parallels trying to pass the
#     Bluetooth controller (14300000) and the webcam (14600000) through over and over ("Failed to initialize the USB
#     passthrough instance ... VZErrorDomain -6"); the camera goes to Windows through camera sharing instead.
#  3. Every VM that is shut down: camera sharing, Bluetooth sharing and USB 3.0 on (prlctl set). A running VM is left
#     alone and named. 2.8.6: and SmartMount (--smart-mount on): USB drives, SD cards and network volumes show in
#     Windows while macOS keeps them. Parallels' own advice for storage; the 23:52 log had every pass-through of a USB
#     drive (SanDisk, dynabook, Verbatim, since 11 Nov, on the A ports and USB-C alike) end in "User have not
#     autorized access to USB Device" - macOS's device-capture authorization (IOServiceAuthorize) said no without a
#     dialog, so Windows never got it. Mice, serial adapters and the like still pass through.
#  4. macOS privacy: Camera, Microphone and Bluetooth for Parallels Desktop (Parallels KB 122203), Full Disk Access
#     (removable and network volumes, no repeated "would like to access data from other apps"). macOS does not let an
#     installer grant these - only you can, in System Settings - so each one is read back where macOS lets it be read,
#     and System Settings opens at the first one missing. Quit and reopen Parallels Desktop after changing them.
# Parallels' command line (prlsrvctl / prlctl) comes with Parallels Desktop Pro, Business and Enterprise; with the
# standard edition steps 1 - 3 say so and the same settings are named for Parallels Desktop > Settings > Devices.
cd "$(dirname "$0")" || exit 1
U="${XPSSMC_USER:-$(id -un)}"
H="${XPSSMC_HOME:-$HOME}"
UID_="$(id -u "$U" 2>/dev/null || id -u)"
ROOT=0; [ "$(id -u)" = 0 ] && ROOT=1
prog() { [ -n "$XPSSMC_PROGRESS" ] && echo "P $1 $2" >> "$XPSSMC_PROGRESS"; return 0; }
asuser() { if [ $ROOT = 1 ] && [ "$U" != root ]; then launchctl asuser "$UID_" sudo -u "$U" "$@"; else "$@"; fi; }
PB=/usr/libexec/PlistBuddy
RC=0

PD="/Applications/Parallels Desktop.app"
if [ ! -d "$PD" ]; then
	echo "Parallels: Parallels Desktop is not installed, so there is nothing to set up."
	exit 0
fi
PV=$($PB -c "Print :CFBundleShortVersionString" "$PD/Contents/Info.plist" 2>/dev/null)
PID_=$($PB -c "Print :CFBundleIdentifier" "$PD/Contents/Info.plist" 2>/dev/null)
echo "Parallels: Parallels Desktop $PV ($PID_), for $U"
SRV=""; CTL=""
for d in "$PD/Contents/MacOS" /usr/local/bin; do
	[ -z "$SRV" ] && [ -x "$d/prlsrvctl" ] && SRV="$d/prlsrvctl"
	[ -z "$CTL" ] && [ -x "$d/prlctl" ] && CTL="$d/prlctl"
done

# ---- 1 - 3: Parallels' own settings (its command line)
CLI=0
if [ -n "$SRV" ] && [ -n "$CTL" ]; then
	# prl1: never let prlsrvctl start the dispatcher outside the login session (its VMs then lose camera / mic)
	if ! pgrep -x prl_disp_service >/dev/null 2>&1; then
		echo "  starting Parallels Desktop in $U's session (hidden) so its service runs there"
		asuser open -gj "$PD" 2>/dev/null
		n=0; while ! pgrep -x prl_disp_service >/dev/null 2>&1 && [ $n -lt 30 ]; do sleep 1; n=$((n + 1)); done
	fi
	if pgrep -x prl_disp_service >/dev/null 2>&1; then out=$(asuser "$SRV" info 2>&1); rc=$?
	else out="Parallels Service did not start"; rc=1; fi
	if [ $rc = 0 ]; then
		CLI=1
	else
		case "$out" in
		*"Unable to connect"*|*"did not start"*) echo "  Parallels' service is not answering ($(echo "$out" | head -n 1)) - open Parallels Desktop once, then run this again" ;;
		*) echo "  Parallels' command line does not run here ($(echo "$out" | head -n 1)) - the standard edition has none" ;;
		esac
	fi
else
	echo "  Parallels' command line (prlsrvctl / prlctl) is not installed"
fi
if [ $CLI = 1 ]; then
	prog 20 "Parallels: sharing USB devices…"
	AC="${XPSSMC_PRL_AUTOCONNECT:-ask}"
	case "$AC" in ask|guest|host) ;; *) AC=ask ;; esac
	if out=$(asuser "$SRV" set --external-dev-auto-connect "$AC" 2>&1); then
		echo "  new external USB devices: $AC"
	else
		echo "  could not set what happens with new external devices: $out"; RC=1
	fi
	# the laptop's own USB devices: vendor:product of every device on a port the USB map calls internal
	INT=$(ioreg -lw0 -r -c AppleUSBHostPort 2>/dev/null | perl -0777 -ne '
		my $int = 0;
		for (split /(?=\+-o )/) {
			if (/<class AppleUSB\w*Port\b/) { $int = /"UsbConnector" = 255/ ? 1 : 0; next; }
			if ($int && /<class IOUSBHostDevice\b/ && /"idVendor" = (\d+)/) {
				my $v = $1; my ($p) = /"idProduct" = (\d+)/;
				printf "%04x:%04x\n", $v, $p if defined $p;
			}
		}' | sort -u)
	echo "  the laptop's own USB devices: $(echo $INT)"
	# every device Parallels knows (its id has |vendor|product| in it); an internal one goes to the Mac
	asuser "$SRV" usb list -a -c 2>/dev/null | grep -o "'[^']*|[0-9a-fA-F]\{4\}|[0-9a-fA-F]\{4\}|[^']*'" | tr -d "'" | sort -u | \
	while IFS= read -r id; do
		vp=$(echo "$id" | awk -F'|' '{print tolower($2)":"tolower($3)}')
		case " $(echo $INT) " in
		*" $vp "*)
			asuser "$SRV" usb del "$id" >/dev/null 2>&1
			if out=$(asuser "$SRV" usb set "$id" --autoconnect host 2>&1); then
				echo "  $vp ($id): built in - stays with macOS, never offered to a VM"
			else
				echo "  $vp ($id): could not keep it with macOS: $out"
			fi ;;
		esac
	done
	prog 50 "Parallels: setting up the virtual machines…"
	asuser "$CTL" list -a -o uuid,status,name 2>/dev/null | sed 1d | while read -r uuid st name; do
		[ -n "$uuid" ] || continue
		if [ "$st" = stopped ]; then
			if out=$(asuser "$CTL" set "$uuid" --auto-share-camera on --auto-share-bluetooth on --support-usb30 on 2>&1); then
				echo "  VM \"$name\": camera sharing, Bluetooth sharing, USB 3.0 - on"
			else
				echo "  VM \"$name\": could not change it: $(echo "$out" | tail -n 1)"
			fi
			if out=$(asuser "$CTL" set "$uuid" --smart-mount on 2>&1); then       # 2.8.6
				echo "  VM \"$name\": SmartMount - on (USB drives and SD cards show in Windows, macOS keeps them)"
			else
				echo "  VM \"$name\": SmartMount not set: $(echo "$out" | tail -n 1)"
			fi
		else
			echo "  VM \"$name\" is $st - left as it is (shut it down and run this again)"
		fi
	done
else
	echo "  set by hand in Parallels Desktop > Settings > Devices: new external devices - Ask me what to do; Bluetooth,"
	echo "  Integrated webcam and Touchscreen - Mac. Each VM > Configure > Hardware > USB & Bluetooth: Share Bluetooth"
	echo "  devices, USB 3.0; Sound & Camera: Share Mac camera; Options > Sharing > Share Mac: Mount Mac volumes /"
	echo "  external drives in Windows (SmartMount - USB drives and SD cards reach Windows this way)."
fi

# ---- 4: macOS privacy settings for Parallels Desktop (read only - macOS lets only you grant them)
prog 80 "Parallels: checking privacy settings…"
UDB="$H/Library/Application Support/com.apple.TCC/TCC.db"
SDB="/Library/Application Support/com.apple.TCC/TCC.db"
tcc() {   # tcc <db> <service> -> allowed / denied / not asked / ?
	local r
	r=$(sqlite3 "$1" "SELECT auth_value FROM access WHERE service='$2' AND client='$PID_' LIMIT 1;" 2>/dev/null) || { echo "?"; return; }
	case "$r" in 2) echo allowed ;; 0) echo denied ;; "") echo "not asked yet" ;; *) echo "limited ($r)" ;; esac
}
FIRST=""
for spec in "Camera|kTCCServiceCamera|U|Privacy_Camera" "Microphone|kTCCServiceMicrophone|U|Privacy_Microphone" \
            "Bluetooth|kTCCServiceBluetoothAlways|U|Privacy_Bluetooth" "Full Disk Access|kTCCServiceSystemPolicyAllFiles|S|Privacy_AllFiles"; do
	n=${spec%%|*}; r=${spec#*|}; svc=${r%%|*}; r=${r#*|}; db=${r%%|*}; anchor=${r#*|}
	[ "$db" = U ] && f="$UDB" || f="$SDB"
	st=$(tcc "$f" "$svc")
	echo "  privacy - $n: $st"
	[ "$st" != allowed ] && [ -z "$FIRST" ] && FIRST="$anchor"
done
if [ -n "$FIRST" ]; then
	echo "  System Settings > Privacy & Security opens at the first one: turn Parallels Desktop on there (and in the others"
	echo "  not allowed), then quit and reopen Parallels Desktop. \"?\" = macOS did not let this installer read it."
	asuser open "x-apple.systempreferences:com.apple.preference.security?$FIRST" 2>/dev/null
fi
prog 100 "Parallels: done."
[ $RC = 0 ] && echo "Parallels: set up." || echo "Parallels: something above FAILED."
exit $RC
