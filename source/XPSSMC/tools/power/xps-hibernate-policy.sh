#!/bin/bash
# XPSSMC hibernate policy (xps-hib2 16 Dec, hib3/hib3b 17 Dec 2026) - LaunchDaemon org.xpssmc.hibernate-policy, root.
# Default (mac): on battery hibernate after 3 h asleep, 1 h under 50 %, at once under 20 %; never on the adapter.
#
# xps-hib3 (17 Dec): Policy pref (defaults read /Library/Preferences/org.xpssmc.hibernate Policy), default mac:
#   mac    on battery: sleep, then hibernate after 3 h asleep (1 h under 50 %), at once under 20 %
#   low20  on battery: plain sleep at 20 % and over, at once under 20 % (the 16 Dec rule)
#   on the adapter never (standby 0, and hbfx-ahbm 5 = only with the adapter out). HibernationFixup arms the RTC
#   wake for the delayed case itself (hbfx-ahbm 5 has no bit 64). Notes from before hib3 follow.
# Owner's rule for the XPS 15 9550 (16 Dec): hibernate only on battery below 20 %; otherwise plain sleep.
# xps-hib1 set pmset -b hibernatemode 25 below 20 %. The 11-15 Dec logs show that never hibernated: Apple's
# X86PlatformPlugin sleep policy handler answers every sleep on this machine with Deep Idle (sleep type 7, no
# hibernate setup), so the kernel logged "hibernateMode 0x0" and slept normally even with HibernateForced.
# HibernationFixup's auto-hibernate (hbfx-ahbm 69 = enable + only when the adapter is out + never move wake times)
# overrides that handler, but only when hibernatemode is 3 and standby is on, and it hibernates at once only when the
# standby timer is 0. So this daemon now drives HibernationFixup through those three pmset values:
#   battery below 20 %   pmset -b hibernatemode 3 standby 1 standbydelaylow 0 standbydelayhigh 0  -> hibernate
#   battery 20 % or more pmset -b hibernatemode 3 standby 0 (delays back to 10800 / 86400)     -> plain sleep
#   on the adapter       pmset -c hibernatemode 3 standby 0                                     -> plain sleep
#   autopoweroff 0 everywhere. With standby 0 HibernationFixup steps aside and Apple's own choice stands.
# Why a daemon: pmset battery values went back to macOS's defaults at the next start, and the battery-level choice
# has to follow the battery while awake. It changes a value only when it differs, holds no power assertion and starts
# no timer that wakes the Mac (pmset -g pslog only waits for power-source changes).
# Log: /Library/Logs/XPSSMC/hibernate-policy.log. Works with the bash 3.2 and pmset of macOS 10.12 - 26.
LOW=20
LOG=/Library/Logs/XPSSMC/hibernate-policy.log
PATH=/usr/bin:/bin:/usr/sbin:/sbin
mkdir -p /Library/Logs/XPSSMC
if [ -f "$LOG" ] && [ "$(wc -c < "$LOG")" -gt 200000 ]; then
	tail -n 400 "$LOG" > "$LOG.tmp" && mv "$LOG.tmp" "$LOG"
fi
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOG"; }

pmGet() {   # pmGet Battery|AC key
	pmset -g custom 2>/dev/null | awk -v s="$1 Power" -v k="$2" '$0 ~ "^"s {b=1; next} /Power:$/ {b=0} b && $1 == k {print $2}'
}
setv() {    # setv -b|-c Battery|AC key value why
	cur=$(pmGet "$2" "$3")
	[ "$cur" = "$4" ] && return 0
	[ -z "$cur" ] && { [ "$3" = autopoweroff ] || [ "$3" = highstandbythreshold ]; } && return 0   # not offered here (hib3b)
	if out=$(pmset "$1" "$3" "$4" 2>&1); then
		log "$2: $3 ${cur:-unset} -> $4 ($5)"
	else
		log "$2: pmset $1 $3 $4 FAILED: $out"
	fi
}

LAST=""
apply() {   # apply why
	b=$(pmset -g batt 2>/dev/null)
	pct=$(echo "$b" | grep -o '[0-9]\{1,3\}%' | head -n 1 | tr -d '%')
	src=battery; case "$b" in *"'AC Power'"*) src=adapter ;; esac
	pol=$(defaults read /Library/Preferences/org.xpssmc.hibernate Policy 2>/dev/null)
	[ "$pol" = low20 ] || pol=mac
	if [ -n "$pct" ] && [ "$pct" -lt "$LOW" ]; then
		bs=1; dl=0; dh=0; st="battery $pct % (below $LOW %): on battery, sleep = hibernate"
	elif [ "$pol" = mac ]; then
		bs=1; dl=3600; dh=10800; st="battery ${pct:-?} %: on battery, hibernate after 3 h asleep (1 h under 50 %)"
	else
		bs=0; dl=10800; dh=86400; st="battery ${pct:-?} %: sleep (safe-sleep image kept)"
	fi
	setv -c AC hibernatemode 3 "$1"
	setv -c AC standby 0 "$1"
	setv -c AC autopoweroff 0 "$1"
	setv -b Battery hibernatemode 3 "$1"
	setv -b Battery autopoweroff 0 "$1"
	setv -b Battery highstandbythreshold 50 "$1"
	# delays first, so standby never turns on with an old delay (HibernationFixup arms its wake from the delay)
	setv -b Battery standbydelaylow "$dl" "$st"
	setv -b Battery standbydelayhigh "$dh" "$st"
	setv -b Battery standby "$bs" "$st"
	now="$src $bs $pol"
	[ "$now" != "$LAST" ] && log "now on the $src, $st ($1)"
	LAST=$now
}

log "start (pid $$)"
apply "start"
sleep 60
apply "60 s after start"                       # powerd may put its defaults back after this daemon's first run
while :; do
	# one line per power-source change (percent, adapter in / out); ends only if pmset does
	pmset -g pslog 2>/dev/null | while IFS= read -r l; do
		case "$l" in *%*|*"drawing from"*) apply "power source change" ;; esac
	done
	apply "pslog ended"
	sleep 120
done
