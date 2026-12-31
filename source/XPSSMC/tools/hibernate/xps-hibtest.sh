#!/bin/bash
# xps-hibtest.sh (xps-hib23, 31 Dec 2026): hibernation of the XPS 15 9550, and the pane's "Test Hibernation..." button.
# bash 3.2, macOS 10.12 - 26.
#   mode     (anyone)  on|off|held<TAB>sentence. held = switched on, but the laptop only sleeps for now
#   on, off  (root)    the switch: at once, and it lasts; prints one sentence
#   check    (anyone)  can the test run now? prints one plain sentence; exit 0 = yes, 11-20 = why not (20: "run" only)
#   run      (root)    check, then start the test and return at once: once "simple" (sleep = power off at once) has passed
#                      on this macOS release it is "delayed" (sleep, wake by itself after 2 minutes, power off). "run simple"
#                      and "run delayed" pick one
#   status   (anyone)  the last result: code<TAB>unix time<TAB>macOS build<TAB>sentence; exit 1 = no test yet
#   abort    (root)    stop a test and put the normal sleep settings back
#   installed [1|0] (root)  Install XPS EFI: another EFI is on the disk, so plain sleep until the restart. 1 / 0 also sets
#                      the switch, as picked there
#   job      (launchd) org.xpssmc.hibtest, there while "Hibernation" is on in Install XPS EFI. It runs at every start,
#                      because macOS returns to its own standby values at a start: it judges a hibernation that never came
#                      back, then sets the schedule, or plain sleep. "run" starts it for the test itself. Every 15
#                      minutes it looks once whether the settings still fit (FileVault, disk space). It never sleeps
#                      the laptop unless "run" left a request in this same session.
# The schedule (owner, 17 Dec): on battery after 3 h asleep, 1 h under 50 %, 2 minutes under 20 % (not at once: macOS's own
# alarm would stay set and could switch the laptop on again); never on the adapter.
# pmset holds two of the three steps; XPSSMC (from hib13) puts the exact delay on the root domain (it knows the schedule by 3600).
# It is used without a test first (owner, 23 Dec). A failed test, "delayed no", takes it back on this macOS
# release until the delayed test passes. A hibernation that ends in a new start (NVRAM xpssmc-hibtry,
# written by XPSSMC with the image key and taken out at wake) puts plain sleep back until a test passes.
# On this laptop hibernatemode 25 only sleeps (X86PlatformPlugin answers Deep Idle). HibernationFixup turns a sleep
# into a hibernation only with hbfx-ahbm=5 (battery only), hibernatemode 3 and standby 1, after the standby delay.
PATH=/usr/bin:/bin:/usr/sbin:/sbin
umask 022
D=/Library/Logs/Hibernate
RESULT=$D/xps-last-test.txt
REQ=/var/db/org.xpssmc.hibtest            # session id of the running test; /var/db is root's
JOB=org.xpssmc.hibtest
PLIST=/Library/LaunchDaemons/$JOB.plist
BUILD=$(sw_vers -buildVersion)
BUSY="Another program is changing the EFI. Try again when it has finished."
STUCK="The sleep settings could not be put back yet; restart the laptop to try again."
PROOF=/Library/Preferences/org.hackintosh.hibernate-proof
OFF=/Library/Preferences/org.xpssmc.hibernate-off      # the owner's switch
FAILED=/var/db/org.xpssmc.hibernate-failed             # a hibernation never came back; only a passed test clears it
FRESH=/var/db/org.xpssmc.hibernate-restart             # session id in which an EFI was installed
LOCK=/var/run/org.xpssmc.efi                           # process id of an install-xps-efi.command that is changing the EFI (xps-1222ba)
ALIVE=/var/db/org.xpssmc.hibernate-alive               # "<session> <date of the image> <1 = this session came back from one>"
SEEN=/var/db/org.xpssmc.hibernate-start                # session id whose start has been judged
REL="^build=${BUILD%%[A-Z]*}[A-Z].*"                   # proof lines of this macOS release
SCHED="standbydelay 3600 standbydelaylow 3600 standbydelayhigh 10800 highstandbythreshold 50 autopoweroff 0 hibernatemode 3 standby 1"
PLAIN="hibernatemode 0 standby 0 autopoweroff 0 standbydelay 10800 standbydelaylow 10800 standbydelayhigh 86400"
session() { sysctl -n kern.bootsessionuuid; }
waketime() { sysctl -n kern.waketime | sed 's/.*sec = \([0-9]*\),.*/\1/'; }
log() {   # quiet1: a Release install (no -liludbgall) keeps only the lines falsecold reads back
	arg -liludbgall || case "$*" in ("result: "*|*" test asked for "*|"held: "*|"hibernation schedule set"|"plain sleep set") ;; (*) return 0 ;; esac
	echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$D/hibtest.log"
}
no() { echo "$2"; exit "$1"; }
efibusy() {
	p=$(cat "$LOCK" 2>/dev/null)
	case "$p" in ''|*[!0-9]*) return 1 ;; esac
	ps -p "$p" -o command= 2>/dev/null | grep -q install-xps-efi
}
needroot() { [ "$(id -u)" = 0 ] || no 2 "The test needs an administrator."; }
logdir() {   # root's own folder, and no planted links in it
	if [ -L "$D" ] || { [ -e "$D" ] && [ "$(ls -ldn "$D" | awk '{print $3}')" != 0 ]; }; then mv -f "$D" "$D.old-$(date +%s)"; fi
	mkdir -p "$D" && chown root:wheel "$D" && chmod 755 "$D" || return 1
	for f in "$D"/*; do [ ! -L "$f" ] || rm -f "$f"; done
}
batt() {   # pmset -g custom, battery part, one key
	pmset -g custom | awk -v k="$1" '/Power:$/ {b = ($1 == "Battery"); next} b && $1 == k {print $2}'
}
setb() {   # setb key value ...: battery values this macOS knows, each read back; 1 = one did not take
	r=0
	while [ $# -ge 2 ]; do
		if [ -n "$(batt "$1")" ]; then
			pmset -b "$1" "$2" >/dev/null 2>&1
			[ "$(batt "$1")" = "$2" ] || r=1
		fi
		shift 2
	done
	return $r
}
arg() { case " $(sysctl -n kern.bootargs) " in *" $1 "*) return 0 ;; esac; return 1; }
fixup() { kextstat 2>/dev/null | grep -q HibernationFixup; }
vault() { fdesetup status 2>/dev/null | grep -q -e 'FileVault is On' -e 'in progress'; }
simple() { grep -q "$REL ok\$" "$PROOF" 2>/dev/null; }   # the image has come back on this macOS release
room() {   # GB: half the memory is more than an image needs; the image that is there already counts as room
	need=$(( $(sysctl -n hw.memsize) / 2147483648 + 1 )); free=$(df -m / | awk 'NR == 2 {print $4}')
	i=$(du -m /var/vm/sleepimage 2>/dev/null | awk '{print $1}'); free=$(( (${free:-0} + ${i:-0}) / 1024 ))
	[ "$free" -ge "$need" ]
}
state() {   # ST = on, off or held; SY = the sentence
	ST=held
	if [ "$(cat "$FRESH" 2>/dev/null)" = "$(session)" ] && [ -f "$PLIST" ] && [ ! -e "$OFF" ]; then
		SY="Restart the laptop first: another EFI was installed. Until then it only sleeps."; return
	fi
	[ -f "$PLIST" ] && [ ! -e "$OFF" ] || {
		ST=off; SY="Hibernation is off. The laptop only sleeps."
		[ -f "$PLIST" ] || SY="Hibernation is off. To use it, turn on Hibernation in Install XPS EFI, install and restart."; return; }
	arg hbfx-ahbm=5 && arg -xpssmc-hib || { SY="This EFI has hibernation off. Start from the internal disk, or install again with Hibernation on."; return; }
	fixup || { SY="The hibernation driver (HibernationFixup) is not loaded, so the laptop only sleeps."; return; }
	[ ! -e "$FAILED" ] || { SY="The laptop did not come back from hibernation last time, so it only sleeps. Run Collect Logs so we can see why."; return; }
	! vault || { SY="FileVault is on, so the laptop only sleeps. Hibernation does not cover an encrypted disk yet."; return; }
	room || { SY="Not enough free disk space for hibernation ($free GB free, $need GB needed), so the laptop only sleeps."; return; }
	if grep -q "$REL delayed no\$" "$PROOF" 2>/dev/null; then
		SY="Hibernation failed last time, so the laptop only sleeps. Run Collect Logs so we can see why."; return
	fi
	ST=on; SY="On battery it hibernates after 3 hours asleep, 1 hour under 50 %, 2 minutes under 20 %. On the adapter it only sleeps."
}
lidopen() {   # the built-in keyboard and trackpad can't end sleep on this Dell, so it waits 15 minutes on battery, not 5 (owner,
	# 24 Dec). Only the old 5 is changed; any other value stays, and 5 stays with /Library/Preferences/org.xpssmc.sleep5
	[ "$(batt sleep)" = 5 ] && [ ! -e /Library/Preferences/org.xpssmc.sleep5 ] || return 0
	if setb sleep 15; then log "sleep on battery after 15 minutes, not 5"; else log "sleep after 15 minutes did NOT take"; fi
}
took() {   # does this macOS hold the schedule now?
	l=$(batt standbydelaylow)
	[ "$(batt standby)" = 1 ] && [ "$(batt hibernatemode)" = 3 ] && [ "${l:-3600}" = 3600 ]
}
hold() {   # hold <what> key value ...: tried for a minute (powerd may still be starting); the adapter always sleeps plainly
	what=$1; shift; n=0
	until [ -n "$(batt hibernatemode)" ] && setb "$@"; do
		n=$((n + 1)); [ $n -lt 12 ] || { log "$what did NOT take: $(pmset -g custom | tr -s ' \n' ' ')"; return 1; }
		sleep 5
	done
	pmset -c hibernatemode 0 standby 0 autopoweroff 0 >/dev/null 2>&1 || log "adapter values did NOT take"
	log "$what set"
	if grep -qF "$STUCK" "$RESULT" 2>/dev/null; then l=$(cat "$RESULT"); put "${l%%" $STUCK"*}"; fi
	return 0
}
plain() { hold "plain sleep" $PLAIN || return 1; rm -f /var/vm/sleepimage 2>/dev/null; return 0; }   # a file macOS keeps is no failure
rest() {   # the settings that belong here now: the schedule, or plain sleep
	state
	if [ $ST = on ]; then hold "hibernation schedule" $SCHED && return; plain; return 1; fi
	log "$ST: $SY"; plain
}
put() { rm -f "$RESULT.new"; printf '%s\n' "$1" > "$RESULT.new" && mv -f "$RESULT.new" "$RESULT"; }   # the result file, never through a link
pid() { launchctl print "system/$JOB" 2>/dev/null | awk '$1 == "pid" {print $3}'; }
check() {
	[ -f "$PLIST" ] || no 11 "Hibernation is switched off in Install XPS EFI. Turn on Hibernation there, install, restart, then try again."
	[ "$(cat "$FRESH" 2>/dev/null)" != "$(session)" ] || no 19 "Restart the laptop first: a new EFI was installed."
	arg hbfx-ahbm=5 && arg -xpssmc-hib || no 11 "This EFI has hibernation off. Start from the internal disk, or install again with Hibernation on."
	fixup || no 12 "The hibernation driver (HibernationFixup) is not loaded."
	[ ! -e "$REQ" ] || no 13 "A hibernation test is already running."
	[ ! -e /Library/LaunchDaemons/org.xpssmc.hibernate-policy.plist ] || \
		no 14 "An older hibernation helper is still installed. Run Install XPS EFI once more; it removes it."
	b=$(pmset -g batt)
	case "$b" in *"'Battery Power'"*) ;; *) no 15 "Unplug the adapter first. The test runs on battery." ;; esac
	p=$(echo "$b" | grep -o '[0-9]\{1,3\}%' | head -n 1 | tr -d '%')
	[ "${p:-0}" -ge 30 ] || no 16 "The battery is at ${p:-0} %. Charge it to 30 % or more first."
	! vault || no 17 "FileVault is on. This test does not cover an encrypted disk."
	room || no 18 "Not enough free disk space: $free GB free, $need GB needed."
}
verdict() {   # code sentence; after passed and cold also what the laptop does from now on
	case "$1" in passed) state; v="$2 $SY" ;; cold) state; v="$2 ${SY% Run Collect Logs*}" ;; *) v=$2 ;; esac
	put "$(printf '%s\t%s\t%s\t%s' "$1" "$(date +%s)" "$BUILD" "$v")"
	log "result: $1 - $v"
}
evidence() {
	E=$D/xps-hibtest-$(date +%Y%m%d-%H%M%S); mkdir "$E" || return
	ioreg -rw0 -d1 -c IOPMrootDomain | grep -E 'Hibernat|Wake|Sleep' | grep -v -E 'Variables|Key' > "$E/rootdomain.txt"   # never the image key
	ioreg -rw0 -d1 -c XPSSMC | grep -E 'wake|hibernat|version' > "$E/xpssmc.txt"
	nvram -p | grep -E '^(boot-image|IOHibernate)' | awk -F'\t' '{print $1 " (" length($2) " characters)"}' > "$E/nvram.txt"
	pmset -g custom > "$E/pmset.txt"
	ls -l /var/vm > "$E/vm.txt" 2>&1
	sysctl kern.bootsessionuuid kern.boottime kern.sleeptime kern.waketime > "$E/times.txt"
}
panics() { find /Library/Logs/DiagnosticReports -maxdepth 1 -newer "$REF" \( -name 'Kernel*' -o -name '*.panic' \) 2>/dev/null; }
judge_new_start() {   # judge_new_start <"during the test" or "after hibernating">
	evidence
	i=0; while [ -z "$(panics)" ] && [ $i -lt 9 ]; do sleep 10; i=$((i + 1)); done   # macOS writes the report after the start
	panics > "$E/panics.txt"
	if [ -s "$E/panics.txt" ]; then w="The laptop crashed $1 and started again."
	else w="The laptop started from scratch $1 instead of coming back."; fi
	verdict cold "$w Anything not saved was lost. Run Collect Logs now, before the next restart."
}
lastwake() { ioreg -rw0 -d1 -c XPSSMC | sed -n 's/.*"last-wake-type" = "\(.*\)"/\1/p'; }   # has the wake's number in it
came() {   # back from the image? An answer from an earlier wake does not count
	l=$(lastwake)
	if [ -n "$l" ]; then case "$l" in "$L0") return 1 ;; *"from HIBERNATION"*) return 0 ;; esac; return 1; fi
	ioreg -rw0 -d1 -c IOPMrootDomain | grep -q '"IOHibernateState" = <02000000>'
}
proof() {   # proof <line>, never through a link
	t=$(mktemp /var/db/org.xpssmc.proof.XXXXXX) || return 1
	{ [ -L "$PROOF" ] || cat "$PROOF" 2>/dev/null; echo "$1"; } | awk '!s[$0]++' > "$t"; chmod 644 "$t"; mv -f "$t" "$PROOF"
}
unprove() {   # the delayed test, or a real hibernation, failed: this release has to pass again
	forget ok && proof "build=$BUILD delayed no" || : > "$FAILED"    # not saved: the flag holds it
}
forget() {   # forget ok|no: take this release's delayed result out
	[ -f "$PROOF" ] && [ ! -L "$PROOF" ] || return 0
	t=$(mktemp /var/db/org.xpssmc.proof.XXXXXX) || return 1
	grep -v "$REL delayed $1\$" "$PROOF" > "$t"; chmod 644 "$t"; mv -f "$t" "$PROOF"
}
image() { stat -f %m /var/vm/sleepimage 2>/dev/null || echo 0; }
real() {   # real <wake time>: this session came back from an image without a test: that is a pass as well, saved once for each macOS
	# build. Not over the result of a test that ended after that wake, and only while the schedule is on (no failure is noted)
	local r= t=
	[ ! -e "$REQ" ] || return 0
	IFS=$'\t' read -r r t b v 2>/dev/null < "$RESULT"
	[ "$r $b" != "passed $BUILD" ] && [ "${1:-0}" -gt "${t:-0}" ] || return 0
	state; [ $ST != on ] || verdict passed "Hibernation worked: the laptop powered off and came back with everything open."
}
alive() {   # alive [now]: note that this session runs, and whether it came back from an image. An image younger than a minute may
	# belong to a sleep that is just beginning, so it waits for the next look ("now": not asleep for sure)
	local s= o=0 h=0 w=0 m c p L0=
	m=$(image); c=$(session); read -r s o h w 2>/dev/null < "$ALIVE"; p=$o
	[ "$s" = "$c" ] || { o=$m; h=0; w=0; }
	if came; then h=1; w=$(waketime); real "$w"; fi
	if [ "$1" = now ] || [ $(( $(date +%s) - m )) -ge 60 ]; then o=$m; fi
	[ "$c $o $h ${w:-0}" != "$(cat "$ALIVE" 2>/dev/null)" ] || return 0
	[ "$o" = "$p" ] || log "image dated $o, before $p; last wake $(waketime)"    # seconds since 1970
	rm -f "$ALIVE.new"; echo "$c $o $h ${w:-0}" > "$ALIVE.new" && mv -f "$ALIVE.new" "$ALIVE"; sync
}
wasback() {   # a new start with XPSSMC's mark: did the session before it come back? (24 Dec: a forced restart an hour after a good
	# wake lost the NVRAM change that takes the mark out; macOS on Intel has no way to force it out.) Yes, unless an image was
	# written after that. macOS re-dates the image within a minute of the wake; the next one is 2 minutes of sleep away at least
	local s= o=0 h=0 w=0 m b
	read -r s o h w 2>/dev/null < "$ALIVE"; [ "$h" = 1 ] || return 1
	[ $(( ${w:-0} + 90 )) -le "${o:-0}" ] || o=$(( ${w:-0} + 90 ))
	m=$(image); b=$(sysctl -n kern.boottime | sed 's/.*[^u]sec = \([0-9]*\),.*/\1/')
	! { [ "$m" -gt "${o:-0}" ] && [ "$m" -lt "${b:-0}" ]; }
}
logsaw() {   # the job may not have run yet when a restart is forced soon after a wake (up to 15 minutes): then macOS's own sleep log on
	# the disk tells. Yes = the last entry before this start is a full wake, and that session went on for 2 minutes or more (a shorter
	# one may have been a black screen). An unfinished log is no answer. Slow, so it is asked last
	local l=$ALIVE.log p n=0 r=1 b
	b=$(sysctl -n kern.boottime | sed 's/.*[^u]sec = \([0-9]*\),.*/\1/')
	rm -f "$l"; pmset -g log > "$l" 2>/dev/null & p=$!
	while kill -0 $p 2>/dev/null && [ $n -lt 600 ]; do sleep 1; n=$((n + 1)); done
	kill $p 2>/dev/null
	wait $p 2>/dev/null && awk -v b="${b:-0}" '
		$1 ~ /^20[0-9][0-9]-[0-9][0-9]-[0-9][0-9]$/ && $3 ~ /^[+-][0-9][0-9][0-9][0-9]$/ {
			split($1, d, "-"); split($2, h, ":"); y = d[1] - (d[2] <= 2); m = (d[2] + 9) % 12
			e = (365 * y + int(y / 4) - int(y / 100) + int(y / 400) + int((153 * m + 2) / 5) + d[3] - 719469) * 86400
			e += h[1] * 3600 + h[2] * 60 + h[3] - (substr($3, 1, 1) "1") * (substr($3, 2, 2) * 3600 + substr($3, 4, 2) * 60)
			if (e >= b) next
			if ($4 == "Sleep" || $4 == "DarkWake") w = 0
			if ($4 == "Wake" && $5 != "Requests") w = e
			if (e > z) z = e
		}
		END { exit !(w && z - w >= 120) }' "$l" && r=0
	rm -f "$l"; return $r
}
falsecold() {   # up to xps-hib15b: "cold" although plain sleep was already set when that session ended, so there was no image to come back from
	[ -e "$FAILED" ] && grep -q "^cold.*from scratch after hibernating" "$RESULT" 2>/dev/null || return 1
	awk '/ result: passed/ {f = 0} / test asked for/ || / hibernation schedule set$/ {p = 0}
		/ held: The laptop did not come back last time/ && !f {f = 1; v = p} / plain sleep set$/ {p = 1} END {exit !(f && v)}' "$D/hibtest.log" 2>/dev/null
}
# the request: "<session> <kind>", then "slept" while the test runs (a new start with it means the laptop hung, crashed or was
# switched off) and "done" once there is a result
mark() { rm -f "$REQ.new"; echo "$(session) $1 $2" > "$REQ.new" && mv -f "$REQ.new" "$REQ" || return 1; sync; }
onbatt() { case "$(pmset -g batt)" in *"'Battery Power'"*) return 0 ;; esac; return 1; }
sleeptime() { sysctl -n kern.sleeptime | sed -n 's/.*sec = \([0-9][0-9]*\),.*/\1/p'; }
recheck() {   # settings that no longer fit are put right; nothing is written when they do, or while a test is asked for
	lidopen                                       # macOS puts its 5 back a little after a start, like the rest
	[ ! -e "$REQ" ] || return 0
	state
	if [ $ST = on ]; then took || hold "hibernation schedule" $SCHED
	else case "$(batt hibernatemode) $(batt standby)" in "0 0"|"0 ") return 0 ;; esac    # an older macOS may have no standby
		log "$ST: $SY"; plain; fi
}
ended() { trap '' TERM; verdict "$@"; mark "$TEST" done; }     # the result stands; a restart from here on changes nothing
stopped() {   # TERM: a normal restart, or the test was ended. 30 s after a full nap without powering off it had failed already
	if [ "$TEST" = delayed ] && [ $long -ge 90 ] && [ $i -ge 30 ] && onbatt && ! came; then
		unprove; ended slept "$ONLYSLEPT"
	else ended awake "The test was stopped before it finished, so nothing was tested."; fi
	rm -f "$REQ"; exit 0
}
ONLYSLEPT="The laptop slept but did not power off by itself, so from now on it only sleeps. Run Collect Logs so we can see why."
hibernate_now() {   # hibernate_now simple|delayed
	TEST=$1; w0=$(waketime); L0=$(lastwake)
	if [ "$1" = delayed ]; then d=120; pre=20; lim=100; else d=0; pre=12; lim=20; fi    # lim: seconds awake after a wake
	if ! setb hibernatemode 3 autopoweroff 0 standbydelay $d standbydelaylow $d standbydelayhigh $d standby 1 || [ "$(batt standby)" != 1 ]; then
		evidence; verdict awake "macOS did not accept the sleep settings for the test, so nothing was tested."; return
	fi
	# written before the countdown: the lid may be closed first, and a laptop that hangs then writes nothing more. A normal
	# restart or an ended test sends TERM, which takes the request away, so only a hang or a hard power-off leaves it
	w=$w0; i=0; ok=0; wakes=0; asked=0; nap=0; long=0; clock=0     # nap: seconds asleep before the last wake, 0 = not known
	trap stopped TERM
	mark "$1" slept || { ended awake "The test could not be prepared, so nothing was tested."; return; }
	while :; do                                    # the wakes are counted from the start: closing the lid may be quicker than this
		a=$(date +%s); sleep 1; i=$((i + 1)); n=$(waketime)
		if [ "$n" != "$w" ]; then
			[ $nap -lt 90 ] || clock=1             # the wake before this one was not from the image and came after the full 2 minutes
			w=$n; i=0; wakes=$((wakes + 1)); s=$(sleeptime); nap=0
			[ "${s:-0}" = 0 ] || [ "$s" -gt "$w" ] || nap=$((w - s))
			[ $nap -le $long ] || long=$nap
			log "wake $wakes after $nap s"
			# macOS may run no programs in the short wake by the clock (24 Dec: 6 s awake, not seen here). This sleep then began
			# long after this loop last ran, so there was a full nap before it
			g=$((${s:-0} - a))
			if [ $g -ge 90 ]; then clock=1; [ $g -le $long ] || long=$g; log "an earlier wake was not seen: this sleep began $g s after the last look"; fi
		fi
		if [ "$w" != "$w0" ]; then
			if came; then ok=1; break; fi
			[ $i -lt $lim ] || break
		elif [ $asked = 1 ]; then [ $i -lt 180 ] || break
		elif [ $i -ge $pre ]; then
			onbatt || { evidence; ended awake "The adapter was plugged in, so nothing was tested."; return; }
			log "hibernating ($1) at $(pmset -g batt | grep -o '[0-9]*%' | head -n 1)"
			asked=1; i=0; sync; pmset sleepnow
		fi
	done
	if [ "$w" = "$w0" ]; then
		evidence; ended awake "The laptop did not go to sleep, so nothing was tested. Quit other apps and try again."; return
	fi
	sleep 10; evidence
	if [ $ok = 1 ]; then
		alive now; rm -f "$FAILED"; proof "build=$BUILD ok"
		if [ "$1" = simple ]; then ended passed "Hibernation worked: the laptop powered off and came back with everything open."
		elif [ $clock = 1 ]; then
			forget no; proof "build=$BUILD delayed ok"
			ended passed "Hibernation worked: the laptop woke by itself, powered off and came back with everything open."
		else ended passed "The laptop came back with everything open, but it did not wake by itself after 2 minutes first."; fi
	elif [ "$1" = delayed ] && ! onbatt; then
		ended awake "The adapter was plugged in, so nothing was tested."
	elif [ "$1" = delayed ] && [ $long -lt 90 ]; then
		ended awake "The laptop was woken before it could power off, so nothing was tested. Try again and leave it closed for 5 minutes."
	elif [ "$1" = delayed ]; then
		unprove
		ended slept "$ONLYSLEPT"
	else
		unprove
		ended slept "The laptop only slept; it did not power off. Run Collect Logs so we can see why."
	fi
}
back() {   # after every path: the normal settings, and say so if it did not take (the next start tries again)
	rest && return
	[ ! -f "$RESULT" ] || grep -qF "$STUCK" "$RESULT" || put "$(cat "$RESULT") $STUCK"
}
job() {
	logdir || exit 1
	lidopen
	r=; kind=; word=; read -r r kind word 2>/dev/null < "$REQ"
	if [ -n "$r" ] && [ "$r" = "$(session)" ]; then
		case "$word" in
		done) ;;
		slept) verdict awake "The test was stopped before it finished, so nothing was tested." ;;    # the job was killed; never sleep the laptop again unasked
		*) hibernate_now "${kind:-simple}" ;;
		esac
		back; alive now; rm -f "$REQ"; exit 0
	fi
	if [ ! -e "$REQ" ] && [ "$(cat "$SEEN" 2>/dev/null)" = "$(session)" ]; then    # every 15 minutes, and right after a wake
		recheck; alive
		for n in 1 2 3; do    # macOS gives the image a new date in the first minute after a wake: look again, not only in 15 minutes
			[ $(( $(date +%s) - $(image) )) -lt 60 ] || break
			sleep 60; alive
		done
		exit 0
	fi
	rm -f "$SEEN"; session > "$SEEN"
	[ "$(cat "$FRESH" 2>/dev/null)" = "$(session)" ] || rm -f "$FRESH"
	why=; REF=$REQ                                # a new start: the settings first, then the verdict
	if nvram xpssmc-hibtry >/dev/null 2>&1 && { wasback || falsecold || logsaw; }; then
		log "the mark of a hibernation that had come back was still there; taken out"; nvram -d xpssmc-hibtry
	elif nvram xpssmc-hibtry >/dev/null 2>&1; then   # hibernated, and this is not that session coming back
		why="after hibernating"; [ ! -e "$REQ" ] || [ "$word" = done ] || word=slept
		: > "$FAILED"; REF=$FAILED; nvram -d xpssmc-hibtry
	fi
	if [ -e "$REQ" ] && [ "$word" = slept ]; then why="during the test"; : > "$FAILED"; REF=$REQ; fi
	if [ -z "$why" ] && falsecold && forget no; then
		rm -f "$FAILED"; log "the last result was wrong: the laptop had come back before that restart"
		IFS=$'\t' read -r c t b v < "$RESULT"; state
		if simple; then put "$(printf 'passed\t%s\t%s\tThe laptop came back with everything open. %s' "$t" "$b" "$SY")"; else rm -f "$RESULT"; fi
	fi
	if [ -z "$why" ] && ! grep -q "$REL delayed no\$" "$PROOF" 2>/dev/null; then    # a failure from before xps-hib14b left only its result
		IFS=$'\t' read -r c t b v 2>/dev/null < "$RESULT"
		case "$c ${b%%[A-Z]*}" in "slept ${BUILD%%[A-Z]*}"|"cold ${BUILD%%[A-Z]*}") unprove ;; esac
	fi
	[ -z "$why" ] || unprove
	rest; ok=$?; alive now
	if [ $ok$ST = 0on ]; then                     # an older version's result still says that the laptop only sleeps
		l=$(cat "$RESULT" 2>/dev/null)
		case "$l" in passed*" Run Test Hibernation once"*) l=${l%% Run Test Hibernation once*}; l=${l%%, but it did not wake by itself*}; put "${l%.}. $SY" ;; esac
	fi
	if [ -n "$why" ]; then log "new start $why"; judge_new_start "$why"
	elif [ -e "$REQ" ] && [ "$word" != done ]; then verdict awake "The test was stopped before the laptop slept, so nothing was tested."; fi
	rm -f "$REQ"
	[ $ok = 0 ] || back
	for n in 1 2 3 4 5; do sleep 60; recheck; alive; done   # macOS may set its own values a little later ("run" ends this)
}
stop() {
	launchctl bootout "system/$JOB" 2>/dev/null
	n=0; while launchctl print "system/$JOB" >/dev/null 2>&1 && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
	rm -f "$REQ"
}
case "$1" in
mode)
	state
	[ $ST != on ] || [ -e "$REQ" ] || took || \
		{ ST=held; SY="macOS has not taken the hibernation settings yet, so the laptop only sleeps. If this stays, restart it."; }
	[ $ST = on ] || [ -e "$REQ" ] || ! took || SY="Hibernation is being switched off. If this stays for more than 15 minutes, restart the laptop."
	printf '%s\t%s\n' "$ST" "$SY" ;;
on|off)
	needroot; [ ! -e "$REQ" ] || no 13 "A hibernation test is running. Try again when it has finished."
	logdir || no 19 "The log folder could not be prepared. Nothing was changed."
	if [ "$1" = off ]; then rm -f "$OFF.new"; : > "$OFF.new" && mv -f "$OFF.new" "$OFF"; else rm -f "$OFF"; fi || no 19 "The switch could not be saved. Nothing was changed."
	rest || no 19 "macOS did not accept the sleep settings. Restart the laptop and try again."
	echo "$SY"; [ "$1$ST" != onoff ] || exit 11 ;;
check) check; echo "Ready to test. Save and close everything first: if the laptop cannot come back, open work is lost." ;;
run)
	needroot; kind=$2
	if [ -z "$kind" ]; then kind=simple; ! simple && ! grep -q "$REL delayed no\$" "$PROOF" 2>/dev/null || kind=delayed; fi    # after a failure only a delayed pass counts
	case "$kind" in simple|delayed) ;; *) no 1 "usage: xps-hibtest.sh run [simple|delayed]" ;; esac
	! efibusy || no 20 "$BUSY"
	check
	logdir || no 19 "The log folder could not be prepared. Nothing was changed."
	log "$kind test asked for (build $BUILD)"
	launchctl print "system/$JOB" >/dev/null 2>&1 || launchctl bootstrap system "$PLIST" 2>/dev/null
	launchctl kill 9 "system/$JOB" 2>/dev/null            # the start-up part may still be waiting
	n=0; while [ -n "$(pid)" ] && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
	[ -z "$(pid)" ] || no 19 "macOS is still setting up sleep. Try again in 5 minutes."
	rm -f "$REQ"; echo "$(session) $kind" > "$REQ" || no 19 "The test could not be started. Nothing was changed."
	! efibusy || { rm -f "$REQ"; no 20 "$BUSY"; }    # one that began meanwhile; the next one sees the request
	launchctl kickstart "system/$JOB" >/dev/null 2>&1 || [ -n "$(pid)" ] || { rm -f "$REQ"; no 19 "macOS did not start the test. Nothing was changed."; }
	if [ $kind = delayed ]; then echo "Close the lid now and leave it closed for 5 minutes. The laptop sleeps, wakes by itself after 2 minutes, then powers off. After that open the lid and press the power button once."
	else echo "The laptop powers off in about 10 seconds. When the power light is out, wait 30 seconds, then press the power button once."; fi ;;
installed)
	needroot; logdir; stop; alive now; rm -f "$FRESH"; session > "$FRESH"
	case "$2" in 1) rm -f "$OFF" ;; 0) rm -f "$OFF.new"; : > "$OFF.new" && mv -f "$OFF.new" "$OFF" ;; esac
	plain || { echo "Plain sleep did NOT take."; exit 1; }
	echo "Plain sleep until the restart." ;;
job) needroot; job ;;
status) [ -f "$RESULT" ] || exit 1; cat "$RESULT" ;;
abort)
	needroot; logdir; stop
	if rest; then w="The test is off. $SY"; c=0; else w="The sleep settings could not be put back. Restart the laptop and try again."; c=1; fi
	[ ! -f "$PLIST" ] || launchctl bootstrap system "$PLIST" 2>/dev/null
	echo "$w"; exit $c ;;
*) echo "usage: xps-hibtest.sh mode|on|off|check|run|status|abort"; exit 1 ;;
esac
