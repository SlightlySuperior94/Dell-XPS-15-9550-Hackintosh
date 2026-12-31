#!/bin/bash
# hibmode.sh (acer-hib3, 22 Dec 2026): one-shot hibernation setting for every laptop in the Acer/XPS/E6230 packages.
# Replaces BOTH policy daemons (org.aspiresmc.hibernate-policy, org.xpssmc.hibernate-policy): no loop, no timed wakes,
# no NVRAM writes. pmset already keeps adapter and battery values apart, so nothing has to run after this.
# Run as root. bash 2.05 - 3.2 (10.4 - 26).
#   hibmode.sh off         default everywhere: plain sleep (hibernatemode 0, standby 0, autopoweroff 0), image removed
#   hibmode.sh safe        battery only: hibernatemode 3 (image written at sleep, RAM kept); adapter stays 0; no standby
#   hibmode.sh mac         MacBook style: hibernatemode 3 + standby after 3 h (24 h above 50 %); real UEFI NVRAM only
#   hibmode.sh status      prints the class, the settings and the last proof
# safe and mac refuse unless the hibernation test recorded a working resume on this machine AND this macOS build
# (/Library/Preferences/org.hackintosh.hibernate-proof), because an image that cannot be resumed only costs time and
# disk and, on a power loss, a cold start.
PATH=/usr/bin:/bin:/usr/sbin:/sbin
PROOF=/Library/Preferences/org.hackintosh.hibernate-proof
LOGD=/Library/Logs/Hibernate; LOG=$LOGD/hibmode.log
HOOK=/Library/PrivilegedHelperTools/org.acidanthera.nvramhook.helper
DARWIN=$(uname -r | cut -d. -f1)
BUILD=$(sw_vers -buildVersion 2>/dev/null)
secure() {   # root's own log folder, no planted links in it
	if [ -L "$1" ] || { [ -e "$1" ] && [ "$(ls -ldn "$1" | awk '{print $3}')" != 0 ]; }; then mv -f "$1" "$1.old-$(date +%s)"; fi
	mkdir -p "$1" && chown 0:0 "$1" && chmod 755 "$1" || return 1
	for f in "$1"/*; do [ ! -L "$f" ] || rm -f "$f"; done
}
[ "$(id -u)" != 0 ] || secure "$LOGD" || exit 1
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" | tee -a "$LOG"; }
has() { pmset -g 2>/dev/null | awk '{print $1}' | grep -qx "$1"; }   # does this pmset know the key?
set_all() { # set_all <scope> key value ... (only keys this pmset knows)
	sc=$1; shift
	while [ $# -ge 2 ]; do
		if has "$1"; then pmset "$sc" "$1" "$2" || log "pmset $sc $1 $2 FAILED"; fi
		shift 2
	done
}
klass() {   # duet = legacy BIOS through OpenDuet (emulated NVRAM); uefi = real firmware NVRAM
	if [ -e "$HOOK" ] || ioreg -rw0 -d1 -c SMC5920G 2>/dev/null | grep -q SMC5920G; then echo duet          # the packages install the OC NVRAM hook only where NVRAM is emulated
	else echo uefi; fi
}
proven() { [ -f "$PROOF" ] && grep -qx "build=$BUILD ok" "$PROOF"; }
remove_daemons() {
	for id in org.aspiresmc.hibernate-policy org.xpssmc.hibernate-policy; do
		pl=/Library/LaunchDaemons/$id.plist
		[ -e "$pl" ] || continue
		launchctl unload "$pl" >/dev/null 2>&1
		aside="/Library/Application Support/Hibernate/removed-$id-$(date +%Y%m%d-%H%M%S)"
		mkdir -p "$aside" && mv -f "$pl" "$aside/" && log "removed $id (moved to $aside)"
	done
	st=/Library/Preferences/org.aspiresmc.hibernate-state   # only the wake the Acer daemon armed, never the owner's
	if [ -s "$st" ]; then pmset schedule cancel wake "$(cat "$st")" >/dev/null 2>&1; rm -f "$st"; log "cancelled the daemon's timed wake"; fi
}
[ "$(id -u)" = 0 ] || [ "$1" = status ] || { echo "run as root (sudo)"; exit 1; }
K=$(klass)
case "$1" in
off)
	remove_daemons
	set_all -a hibernatemode 0 standby 0 autopoweroff 0
	set_all -b standbydelaylow 10800 standbydelayhigh 86400 highstandbythreshold 50 standbydelay 10800   # an earlier build set 0
	rm -f /var/vm/sleepimage
	c=$(pmset -g custom 2>/dev/null); [ -n "$c" ] || c=$(pmset -g 2>/dev/null)    # an old pmset may not have the key: that is fine
	if [ -z "$c" ] || [ -n "$(echo "$c" | awk '$1 == "hibernatemode" && $2 != 0')" ]; then
		log "off: plain sleep did NOT take: $(echo "$c" | tr -s ' \n' ' ')"; exit 1
	fi
	log "off: plain sleep everywhere (class $K, Darwin $DARWIN)" ;;
safe)
	[ ! -e /Library/LaunchDaemons/org.xpssmc.hibtest.plist ] || { log "safe refused: Hibernation test is still on in Install XPS EFI"; exit 2; }
	proven || { log "safe refused: no proven resume for build $BUILD (XPS: Test Hibernation in the XPSSMC pane; others: hibtest.sh)"; exit 2; }
	[ "$K" = duet ] && { log "safe refused: OpenDuet has no CMOS-free resume route yet (acer-hib3b)"; exit 2; }
	remove_daemons
	set_all -c hibernatemode 0 standby 0 autopoweroff 0
	set_all -b hibernatemode 3 standby 0 autopoweroff 0
	log "safe: battery hibernatemode 3, adapter 0, no standby (class $K, Darwin $DARWIN)" ;;
mac)
	[ ! -e /Library/LaunchDaemons/org.xpssmc.hibtest.plist ] || { log "mac refused: Hibernation test is still on in Install XPS EFI"; exit 2; }
	proven || { log "mac refused: no proven resume for build $BUILD (XPS: Test Hibernation in the XPSSMC pane; others: hibtest.sh)"; exit 2; }
	[ "$K" = uefi ] || { log "mac refused: needs real UEFI NVRAM (this is OpenDuet)"; exit 2; }
	remove_daemons
	has highstandbythreshold || { log "mac refused: this macOS has no battery threshold for standby"; exit 2; }
	# owner rule (XPS): hibernate only on battery under 20 %. pmset does it without a daemon: under
	# highstandbythreshold the low delay applies (5 min), above it the high one (24 h); the adapter never hibernates.
	set_all -c hibernatemode 3 standby 0 autopoweroff 0
	set_all -b hibernatemode 3 standby 1 highstandbythreshold 20 standbydelaylow 300 standbydelayhigh 86400 autopoweroff 0
	log "mac: battery standby (hibernate) after 5 min under 20 %, 24 h above; adapter never (Darwin $DARWIN)" ;;
status)
	echo "class $K, Darwin $DARWIN, build $BUILD, proof: $( [ -f "$PROOF" ] && cat "$PROOF" | tr '\n' ' ' || echo none)"
	pmset -g custom 2>/dev/null | grep -E "Power:|hibernatemode|standby|autopoweroff"
	launchctl list 2>/dev/null | grep -i hibernate-policy
	ls -l /var/vm/sleepimage 2>/dev/null ;;
*) echo "usage: hibmode.sh off|safe|mac|status"; exit 1 ;;
esac
