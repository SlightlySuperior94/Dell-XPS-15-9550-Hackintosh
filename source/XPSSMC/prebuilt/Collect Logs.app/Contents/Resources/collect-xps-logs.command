#!/bin/bash
# collect-xps-logs.command - Dell XPS 15 9550 (macOS 15 / 26): boot, sleep / wake, SD card reader and kernel logs.
#   Result: ~/Desktop/XPS-logs-<date>/ and the same as a .zip. Asks for your password once (OpenCore logs on the
#   EFI partition and the full kernel log); press Return without one to skip those parts.
#   Best moment: right after the problem (a card that does not mount, a bad wake), before restarting.
# UI round 1 (9 Dec 2026): plain words in what Terminal shows (SCRIPTS-STYLE.md): what is being collected, with a
# count; the password line says why; the last line says where the zip is. The files themselves stay technical.
# 10 Dec 2026 (parity with the Acer collector, for the Collect Logs app): XPSSMC_GUI=1 (or EFI5920G_GUI=1) = run by the
# app as root: "@@STEP n/total words" before each step, one "@@DONE <zip>" or "@@FAIL <reason>" at the end, no prompt, no
# Finder window. *_LOG_QUICK=1 skips the slow parts (GPU sampling). *_LOG_DEST: where the bundle goes (default Desktop).
GUI=""; [ "${XPSSMC_GUI:-${EFI5920G_GUI:-}}" = 1 ] && GUI=1
QUICK=""; [ "${XPSSMC_LOG_QUICK:-${EFI5920G_LOG_QUICK:-}}" = 1 ] && QUICK=1
{ DL="$HOME/Downloads"; mkdir -p "$DL" 2>/dev/null && [ -w "$DL" ] || DL="$HOME/Desktop"; }   # owner 17 Dec: logs to Downloads (Desktop can be iCloud)
BASE="${XPSSMC_LOG_DEST:-${EFI5920G_LOG_DEST:-$DL}}"
fail() { [ -n "$GUI" ] && echo "@@FAIL $1"; echo "$1"; exit 1; }
# cp10b (parity with the Acer collector, 17 Dec: Terminal runs as a user hit "permission denied" on root-owned files):
# opened in Terminal, it asks for the password once and starts again as root (the result is handed back to the user at
# the end, or when stopped); Return at the prompt without a password still collects what a user can read.
if [ -z "$GUI" ] && [ "$(id -u)" != 0 ] && [ -z "${EFI5920G_AS_USER:-}" ]; then
	echo "Your administrator password is needed once: the logs are then read as the administrator and the result is yours."
	echo "Press Return at the prompt without typing it to collect only what your account can read."
	if sudo -v; then
		exec sudo /usr/bin/env EFI5920G_LOG_ONLY="${XPSSMC_LOG_ONLY:-${EFI5920G_LOG_ONLY:-}}" EFI5920G_LOG_DEST="$BASE" EFI5920G_LOG_QUICK="$QUICK" EFI5920G_LOG_PERF="${XPSSMC_LOG_PERF:-${EFI5920G_LOG_PERF:-}}" EFI5920G_AS_USER=0 /bin/bash "$0" "$@"
	fi
	EFI5920G_AS_USER=1
fi
# the result folder must be writable before anything is collected (a root-owned leftover, a locked Downloads)
mkdir -p "$BASE" 2>/dev/null
if [ ! -d "$BASE" ] || [ ! -w "$BASE" ]; then
	echo "Nothing was collected. Run it again with your administrator password, or set XPSSMC_LOG_DEST to a folder you can write to."
	fail "Collect Logs cannot write to $BASE (it belongs to $(stat -f %Su "$BASE" 2>/dev/null || echo another account))."
fi
# cp1: the shared collector block (collect-common), the same in every collector of the project
# >>> collect-common 1.53 (shared by every collector; edit only build/collect-parity/collect-common.sh, then run sync_common.py)
# One block, byte-identical in the Acer, XPS, E6230, HP and real-Mac collectors (gate: check_collect_parity.py). Plain
# /bin/sh with the BSD tools of Mac OS X 10.4 up to macOS 26: no GNU flags (sed -r, grep -P, stat -c, date -d,
# readlink -f, timeout), no {n} in awk regexes (10.4's awk), nothing that keeps the computer awake, no python3 (on
# 10.15+ without the Command Line Tools /usr/bin/python3 only asks to install them). Every function name starts with
# cc_ and every variable with CC_, so nothing here can clash with the collector's own (1530d lesson: the privacy step's
# Wi-Fi counter SN reset the progress counter of the same name).

CC_VERSION=1.53
CC_DARWIN=$(uname -r 2>/dev/null | cut -d. -f1); case "$CC_DARWIN" in ''|*[!0-9]*) CC_DARWIN=0 ;; esac
CC_OSV=$(sw_vers -productVersion 2>/dev/null)
CC_ARCH=$(uname -m 2>/dev/null)
CC_BOOT=$(sysctl -n kern.boottime 2>/dev/null | sed -n 's/^{ *sec = \([0-9][0-9]*\).*/\1/p')
case "$CC_BOOT" in ''|*[!0-9]*) CC_BOOT=0 ;; esac
CC_TMPS=""

# cc_tmp: a private temporary file, removed at exit (cc_cleanup); the name goes to CC_T
cc_tmp() {
	if CC_T=$(mktemp "/tmp/collect-cc.$$.XXXXXX" 2>/dev/null); then chmod 600 "$CC_T" 2>/dev/null
	else   # cp10t fallback: a new private folder (mkdir -m 700 never follows a planted link, refuses any existing name)
		CC_T=/tmp/collect-cc.$$.${RANDOM:-0}$(date +%s 2>/dev/null)
		mkdir -m 700 "$CC_T" 2>/dev/null || { CC_T=""; return 1; }
		CC_TMPS="$CC_TMPS $CC_T"; CC_T=$CC_T/t; : > "$CC_T"
	fi
	CC_TMPS="$CC_TMPS $CC_T"
}
# cc_kgrep <grep args>: grep the loaded-kext list. cp10u: kextstat runs ONCE per run (cc_kload, under a 60 s limit) and every
# later call greps that copy. A timeout prints "(kextstat timed out)" and returns 2 (never read as "not loaded"; callers
# branch on 2). Collectors call cc_kload at top level right after the block, so $(...) and pipe calls reuse the copy.
cc_kload() {
	[ -n "${CC_KSF:-}" ] && return 0
	cc_tmp || return 1
	CC_KSF=$CC_T; cc_limit "${CC_KLIM:-60}" kextstat > "$CC_KSF" 2>/dev/null; [ $? = 124 ] && CC_KTO=1
	return 0
}
cc_kgrep() {
	[ -n "${CC_KSF:-}" ] || cc_kload
	[ "${CC_KTO:-0}" = 1 ] && { echo "(kextstat timed out)"; return 2; }
	if [ -n "${CC_KSF:-}" ]; then LC_ALL=C grep "$@" "$CC_KSF"; return $?; fi
	CC_KS=$(cc_limit 60 kextstat 2>/dev/null); [ $? = 124 ] && { echo "(kextstat timed out)"; return 2; }
	printf '%s\n' "$CC_KS" | LC_ALL=C grep "$@"
}
# cc_pdir: the privacy pass's private folder (700) -> CC_PDP; mktemp -d, else mkdir -m 700 of a new name; fails closed
cc_pdir() {
	CC_PDP=$(mktemp -d "${CC_PDB:-/tmp}/collect-priv.XXXXXX" 2>/dev/null) || { CC_PDP=/tmp/collect-priv.$$.${RANDOM:-0}$(date +%s 2>/dev/null)
		mkdir -m 700 "$CC_PDP" 2>/dev/null || { CC_PDP=""; return 1; }; }
}
cc_pdrm() {
	case "${CC_PDP:-}" in /tmp/collect-priv.?*|/tmp/collect-ccf.?*/collect-priv.?*) [ -d "$CC_PDP" ] && [ ! -L "$CC_PDP" ] && rm -rf "$CC_PDP" 2>/dev/null ;; esac
	CC_PDP=""
}
# cc_cleanup [bundle folder]: removes the temporary files and, in the bundle, every half-made file of the privacy step
# (the <file>.t / .a / .px it lists, *.kx, its list files), so a stopped or failed run never leaves a copy behind.
# A bundle the privacy step did not pass gets NOT-CHECKED-FOR-PRIVATE-DETAILS.txt. Collectors call it from their EXIT
# trap, with TERM / INT / HUP turned into an exit so the trap runs when Collect Logs presses Stop.
# cc_killtree <pid>: that process and everything it started (ps -ax -o pid= -o ppid=, 10.4 up)
cc_killtree() {
	kill -STOP "$1" 2>/dev/null      # cp10u: stopped first, so it can't start a new child while its children go
	for CC_K in $(ps -ax -o pid= -o ppid= 2>/dev/null | awk -v p="$1" '$2 == p { print $1 }'); do cc_killtree "$CC_K"; done
	kill -9 "$1" 2>/dev/null
	return 0
}
# cc_pstage <name>: privacy.txt and the progress text say which part of the privacy pass is running, and since when
cc_pstage() {
	echo "privacy step: $1 at $(( $(date +%s) - ${CC_PS0:-0} )) s" >> privacy.txt
	echo "Checking for private details: $1…"
}
# cc_onefile <file>: starts the report of a one-file tool as NOT-CHECKED-<name> beside it (cp13: after a kill -9 or a power
# loss nothing raw has the normal name). The tool appends (>>) to $CC_ONE; cc_onedone checks it and only then gives it its
# name ($CC_ONEF). Until then cc_cleanup removes it; Stop, Control-C and a closed window become an exit, so the EXIT trap runs.
cc_onefile() {
	CC_ONEF=$1; CC_ONE="${1%/*}/NOT-CHECKED-${1##*/}"
	trap 'exit 143' TERM HUP; trap 'exit 130' INT
	echo "NOT CHECKED for private details: do not send this file; run Collect Logs again." 2>/dev/null > "$CC_ONE" || { CC_ONE=""; return 1; }
}
# cc_onedone: 0 = the report passed the privacy step and now has its own name; 1 = it did not (cc_cleanup removes it)
cc_onedone() {      # cp14b: line 1 is always cc_onefile's own; by number, as a network called "private" rewords it
	cc_privacy_file "$CC_ONE" || return 1
	LC_ALL=C sed '1d' "$CC_ONE" 2>/dev/null > "$CC_ONE.m" || return 1
	CC_X=$(cc_nr "$CC_ONE"); [ $((${CC_X:-0} - 1)) = "$(cc_nr "$CC_ONE.m")" ] || return 1
	mv -f "$CC_ONE.m" "$CC_ONEF" 2>/dev/null || return 1
	rm -f "$CC_ONE"; CC_ONE=""
}
# cc_nr <file>: how many lines awk sees in it (a last line without a newline counts)
cc_nr() { LC_ALL=C awk 'END { print NR }' "$1" 2>/dev/null; }
# cc_pbad <what> [file]: a step of the privacy pass did not do its work (disk full, a tool that died): the pass must fail
cc_pbad() { [ -n "${CC_BAD:-}" ] || { CC_BAD="$1${2:+ (${2#./})}"; CC_PF=${2:-./privacy.txt}; }; }
cc_cleanup() {
	trap '' TERM INT HUP      # cp13 (C1): a second Stop or Control-C can't cut the clean-up short
	[ -n "${CC_ONE:-}" ] && rm -f "$CC_ONE" "$CC_ONE".* 2>/dev/null
	# cp12 (B1): everything this shell started and still runs (cc_limit, tmo, searches in the background, also inside ( ) and
	# pipes) ends with it: the children are listed first, each with its whole tree
	for CC_X in $(ps -ax -o pid= -o ppid= 2>/dev/null | awk -v p="$$" '$2 == p { print $1 }'); do cc_killtree "$CC_X"; done; CC_JOBS=""
	# cp12 (B2): a one-file report the privacy step has not passed never stays (again: a child may have written it anew)
	[ -n "${CC_ONE:-}" ] && { rm -f "$CC_ONE" "$CC_ONE".* 2>/dev/null; CC_ONE=""; }
	case "${CC_PFD:-}" in /tmp/collect-ccf.?*) [ -d "$CC_PFD" ] && [ ! -L "$CC_PFD" ] && rm -rf "$CC_PFD" ;; esac; CC_PFD=""
	[ -n "${CC_PP:-}" ] && { cc_killtree "$CC_PP"; CC_PP=""; }
	cc_pdrm
	for CC_X in $CC_TMPS; do case "$CC_X" in /tmp/collect-cc.?*) ;; *) continue ;; esac
		if [ -d "$CC_X" ] && [ ! -L "$CC_X" ]; then rm -rf "$CC_X" 2>/dev/null; else rm -f "$CC_X" "$CC_X".* 2>/dev/null; fi; done
	CC_TMPS=""
	# cp14c: also those of its subshells, whose lists are lost ($$ is this script's pid there too); rm never follows a planted link
	rm -rf /tmp/collect-cc.$$.* 2>/dev/null
	# cp10o: temp files of a step stopped from outside (its subshell's list was lost), ours and over 10 minutes old
	find /tmp/ -maxdepth 1 -type f -name 'collect-cc.*' -user "$(id -u)" -mmin +10 -exec rm -f {} \; 2>/dev/null
	find /tmp/ -maxdepth 1 -type d \( -name 'collect-cc.*' -o -name 'collect-ccf.*' -o -name 'collect-priv.*' -o -name '5920g-perf.*' \) -user "$(id -u)" -mmin +60 -exec rm -rf {} \; 2>/dev/null
	# cp14b (B6): 12 hours, as a collector run by Collect All sweeps too and must not take that run's own folder (also the names before cp14b)
	find /tmp/ -maxdepth 1 \( -type d -o -type f \) \( -name 'acer-all.*' -o -name 'acer-all-logs.*' -o -name 'acer-all-start.*' -o -name 'acer-helpers.*' -o -name 'acer-limited.*' \) -user "$(id -u)" -mmin +720 -exec rm -rf {} \; 2>/dev/null
	[ -n "${1:-}" ] && [ -d "$1" ] || return 0
	if [ -n "${CC_PLIT:-}" ] && [ -f "$CC_PLIT.f" ]; then
		while IFS= read -r CC_X; do
			case "$CC_X" in ./*) CC_X="$1/${CC_X#./}" ;; esac
			rm -f "$CC_X.t" "$CC_X.a" "$CC_X.px" "$CC_X.ln" 2>/dev/null
		done < "$CC_PLIT.f"
	fi
	[ -n "${CC_PLIT:-}" ] && rm -f "$CC_PLIT" "$CC_PLIT".* "${CC_PSED:-/nonexistent}" "${CC_PSED:-/nonexistent}".* 2>/dev/null
	find "$1" -type f \( -name '*.kx' -o -name '.kf.txt' -o -name '.pz.txt' -o -name '.ql.txt' \) -exec rm -f {} \; 2>/dev/null
	( cd "$1" 2>/dev/null && cc_phalf )      # cp10b: the pass runs in a subshell, so CC_PLIT is not set here
	[ "${CC_CHECKED:-}" = 1 ] || echo "This folder did not pass the privacy step (the run stopped or failed first): it can hold serial numbers, MAC addresses and names. Do not send it; run Collect Logs again." > "$1/NOT-CHECKED-FOR-PRIVATE-DETAILS.txt" 2>/dev/null
	return 0
}
# cc_phalf: the half-made files of a privacy pass that was stopped (run in the bundle folder): <file>.t / .a / .ln / .px
# next to their file, the typed-key copies and the pass's own lists
cc_phalf() {
	find . -type f \( -name '*.kx' -o -name '.kf.txt' -o -name '.pz.txt' -o -name '.ql.txt' -o -name '.privacy.rc' \) -exec rm -f {} \; 2>/dev/null
	find . -type f \( -name '*.t' -o -name '*.a' -o -name '*.ln' -o -name '*.px' \) -print 2>/dev/null |
	while IFS= read -r CC_X; do
		CC_B=$CC_X; while :; do case "$CC_B" in *.t|*.a|*.ln|*.px) CC_B=${CC_B%.*} ;; *) break ;; esac; done
		case "${CC_B##*/}" in .ql.txt|.kf.txt|.pz.txt) rm -f "$CC_X"; continue ;; esac
		[ "$CC_B" != "$CC_X" ] && [ -f "$CC_B" ] && rm -f "$CC_X"
	done
	return 0
}
# cc_fgrep n|q|l <literals file> <file | list file>: many fixed strings at once. n: the numbers of the lines of the file
# that hold one; q: exit 0 when the file holds one (any bytes); l: the first file named in the list file that holds one,
# or "ok" when none does (cp13: no answer at all = the search died). s (cp26a, perl only): for every file of the list file its
# copy without NULs (<file>.t) and the numbers of the lines that hold one (<file>.ln), then "ok <files>"; else use n per file.
# cp10b (5920G, 10.9.5, 17 Dec: "Removing typed keys and private details" for an eternity): BSD grep -F -f (10.8 - 26)
# tries every literal on every line, so a few hundred values (each Wi-Fi network in 5 forms) over several systems' logs
# took hours. perl (every release 10.4 - 26) makes one alternation of them, a trie from perl 5.10: one pass whatever the
# count. grep only where perl does not start. stdin is never read (callers sit inside while-read loops).
# cp10f (XPS 17 Dec bundle: a 4-letter Wi-Fi name replaced inside VTDecoderXPCService): a literal starting with \002 is a
# name and matches only as a whole word (no letter or digit either side; grep -w where perl does not start).
CC_FGPL='my ($m, $pf, $x) = @ARGV; my @p; my $ml = 0;
my (@w, @wl, @wr); open(P, "<", $pf) or exit 2; while (<P>) { chomp; my $iw = s/^\x02//; next unless length($_); if ($iw) { my $l = /^[A-Za-z0-9]/; my $r = /[A-Za-z0-9]$/; push @{$l && $r ? \@w : $l ? \@wl : $r ? \@wr : \@p}, quotemeta($_) } else { push @p, quotemeta($_) } $ml = length($_) + 2 if length($_) + 2 > $ml } close(P);
unless (@p || @w || @wl || @wr) { print "ok\n" if $m eq "l"; exit 1 } my @a; push @a, join("|", sort { length($b) <=> length($a) } @p) if @p;
push @a, "(?<![A-Za-z0-9])(?:" . join("|", sort { length($b) <=> length($a) } @w) . ")(?![A-Za-z0-9])" if @w;
push @a, "(?<![A-Za-z0-9])(?:" . join("|", sort { length($b) <=> length($a) } @wl) . ")" if @wl; push @a, "(?:" . join("|", sort { length($b) <=> length($a) } @wr) . ")(?![A-Za-z0-9])" if @wr; my $re = join("|", @a); $re = qr/$re/;
sub has { my $f = shift; local *F; open(F, "<", $f) or exit 3; binmode(F); my ($b, $k) = ("", "");
	while (read(F, $b, 1048576)) { my $s = $k . $b; if ($s =~ $re) { close(F); return 1 } $k = ($ml > 1 && length($s) >= $ml) ? substr($s, 1 - $ml) : ($ml > 1 ? $s : "") }
	close(F); return 0 }
if ($m eq "n") { open(F, "<", $x) or exit 2; binmode(F); while (<F>) { print "$.\n" if $_ =~ $re } close(F); close(STDOUT) or exit 3; exit 0 }
if ($m eq "s") { my $c = 0; open(L, "<", $x) or exit 2; while (my $f = <L>) { chomp($f); my ($n, $k) = (0, 0);
	open(F, "<", $f) or exit 3; binmode(F); open(T, ">", "$f.t") or exit 3; binmode(T); open(N, ">", "$f.ln") or exit 3;
	while (my $l = <F>) { $n += length($l); $k++; $l =~ tr/\0//d; print T $l or exit 3; if ($l =~ $re) { print N "$k\n" or exit 3 } }
	exit 3 if $n != -s F; close(F); close(T) or exit 3; close(N) or exit 3; $c++ } print "ok $c\n"; exit 0 }
if ($m eq "q") { exit(has($x) ? 0 : 1) }
if ($m eq "l") { open(L, "<", $x) or exit 2; while (my $f = <L>) { chomp($f); if (-f $f && has($f)) { print "$f\n"; exit 0 } } print "ok\n"; exit 1 }
exit 2;'
cc_fgrep() {
	if [ -z "${CC_FGP:-}" ]; then
		CC_FGP=grep; [ -x /usr/bin/perl ] && /usr/bin/perl -e 'exit 0' < /dev/null > /dev/null 2>&1 && CC_FGP=/usr/bin/perl
	fi
	if [ "$CC_FGP" != grep ]; then LC_ALL=C "$CC_FGP" -e "$CC_FGPL" "$@" < /dev/null; return $?; fi
	CC_W=$(printf '\002'); LC_ALL=C grep -v "^$CC_W" "$2" > "$2.fp" 2>/dev/null; LC_ALL=C sed -n "s/^$CC_W//p" "$2" > "$2.fw" 2>/dev/null
	[ "$(cat "$2.fp" "$2.fw" | wc -l | tr -d ' ')" = "$(wc -l < "$2" | tr -d ' ')" ] || return 3      # cp13 (F1): the lists were cut short
	case "$1" in
		n) { LC_ALL=C grep -n -a -F -f "$2.fp" "$3" < /dev/null 2>/dev/null; LC_ALL=C grep -n -a -w -F -f "$2.fw" "$3" < /dev/null 2>/dev/null; } | LC_ALL=C cut -d: -f1 | sort -n -u ;;
		q) LC_ALL=C grep -q -a -F -f "$2.fp" "$3" < /dev/null 2>/dev/null || LC_ALL=C grep -q -a -w -F -f "$2.fw" "$3" < /dev/null 2>/dev/null ;;
		l) while IFS= read -r CC_X; do
			[ -f "$CC_X" ] || continue
			LC_ALL=C grep -q -a -F -f "$2.fp" "$CC_X" < /dev/null 2>/dev/null; CC_FGR=$?
			[ "$CC_FGR" = 1 ] && { LC_ALL=C grep -q -a -w -F -f "$2.fw" "$CC_X" < /dev/null 2>/dev/null; CC_FGR=$?; }
			[ "$CC_FGR" = 1 ] || { echo "$CC_X"; return 0; }      # held one, or could not be searched
		done < "$3"; echo ok; return 1 ;;
	esac
}
# cc_traps <bundle folder> [extra command]: the EXIT trap every collector sets right after it makes its folder
cc_traps() {
	CC_TDIR=$1; CC_TX=${2:-:}
	# cp10d (17 Dec 10.9.5 bundle -120405: stopped while a command hung, so the EXIT trap never ran and the unchecked
	# folder had no marker): the marker is there from the start and only a passed privacy check removes it
	echo "This folder did not pass the privacy step (the run stopped or failed first): it can hold serial numbers, MAC addresses and names. Do not send it; run Collect Logs again. (If no "How the run ended" line follows, the run was killed outright: force quit, kill -9 or power loss.)" > "$1/NOT-CHECKED-FOR-PRIVATE-DETAILS.txt" 2>/dev/null
	# cp10t (XPS Terminal run 21:55 stopped after "the list of drivers" with no hint why): the marker and collector.txt
	# say how the run ended (signal or exit status) and its last step
	CC_WHY=""
	trap 'CC_RC=$?; cc_cleanup "$CC_TDIR"; cc_whynote "$CC_RC"; eval "$CC_TX"' EXIT
	trap 'CC_WHY="stopped from outside (TERM: the Stop button, the app quitting, or the system)"; exit 143' TERM
	trap 'CC_WHY="stopped: the Terminal window or its session closed (HUP)"; exit 143' HUP
	trap 'CC_WHY="stopped with Control-C (INT)"; exit 130' INT
}
cc_whynote() {
	[ -f "$CC_TDIR/NOT-CHECKED-FOR-PRIVATE-DETAILS.txt" ] || return 0
	CC_X=$(grep '^step:' "$CC_TDIR/collector.txt" 2>/dev/null | tail -n 1)
	CC_X="How the run ended: ${CC_WHY:-exit status $1}${CC_X:+; last step: ${CC_X#step: }} ($(date '+%H:%M:%S'))"
	echo "$CC_X" >> "$CC_TDIR/NOT-CHECKED-FOR-PRIVATE-DETAILS.txt" 2>/dev/null; echo "$CC_X" >> "$CC_TDIR/collector.txt" 2>/dev/null
	return 0
}

# cc_lsu [to]: Legacy Software Update's own records (installed, skipped, hidden, caches, passes, settings). Never its
# Downloads or any .LegacySoftwareUpdate.* folder.
cc_lsu() {
	CC_LD="${1:-legacy-software-update}"; CC_LS="/Library/Application Support/Acer5920G/UpdateOldMacOS"
	mkdir -p "$CC_LD"
	if [ -d "$CC_LS" ]; then
		for CC_X in "$CC_LS"/*.txt; do   # installed, skipped, hidden, caches, passes, settings, inventory (summary), any later ones
			[ -f "$CC_X" ] && cp "$CC_X" "$CC_LD/" 2>/dev/null
		done
		{ echo "$CC_LS:"; ls -l "$CC_LS" 2>/dev/null | grep -v -E 'Downloads|\.LegacySoftwareUpdate'; } > "$CC_LD/folder.txt"
	else
		echo "Legacy Software Update has not run on this system ($CC_LS is not there)." > "$CC_LD/folder.txt"
	fi
	CC_LS="${CC_LS%/*}/EFI-Installer"      # cp15: where the extras step puts the app and its script
	{ echo; if [ -d "$CC_LS" ]; then echo "$CC_LS:"; ls -l "$CC_LS" 2>/dev/null | head -n 60; else echo "$CC_LS: not there"; fi; } >> "$CC_LD/folder.txt"
	return 0
}

# cc_limit <seconds> <command...>: runs it, stops it (and says so) when it takes longer. Spotlight, log show and
# system_profiler can hang for minutes just after start-up.
cc_limit() {
	CC_LT=$1; shift
	if cc_tmp; then CC_LF=$CC_T; "$@" > "$CC_LF" 2>&1 &
	else CC_LF=""; "$@" 2>&1 & fi      # cp10t: no safe temp file: output goes straight through (never rm /dev/null)
	CC_LP=$!; CC_LN=0; CC_LR=0
	# cp13 (C2): in a pipe, ( ) or $( ) Control-C ends this subshell but not the job (it ignores INT) and nobody would stop it;
	# after TERM / HUP its output file would stay
	[ "$(exec sh -c 'echo $PPID')" = "$$" ] || trap '[ -n "$CC_LF" ] && rm -f "$CC_LF"; [ -n "$CC_LP" ] && cc_killtree "$CC_LP"; exit 130' INT TERM HUP
	while kill -0 "$CC_LP" 2>/dev/null; do
		if [ "$CC_LN" -ge "$CC_LT" ]; then
			cc_killtree "$CC_LP"      # cp10d: and everything it started (a hung grandchild kept the step stuck)
			CC_LR=124; break
		fi
		sleep 1; CC_LN=$((CC_LN + 1))
	done
	wait "$CC_LP" 2>/dev/null; CC_LW=$?; [ "$CC_LR" = 0 ] && CC_LR=$CC_LW; CC_LP=""      # cp10o: the command's own status (was always 0)
	[ -n "$CC_LF" ] && { cat "$CC_LF"; rm -f "$CC_LF"; case "$CC_LF" in /tmp/collect-cc.*/t) rmdir "${CC_LF%/t}" 2>/dev/null ;; esac; }   # cp10u: and the fallback folder
	[ "$CC_LR" = 124 ] && echo "(stopped: $1 did not finish in $CC_LT seconds)"
	return $CC_LR
}

# cc_python: prints the Python that has PyObjC (Quartz) on this system, or nothing: /usr/bin/python on 10.5 - 12.2
# (10.4's Python 2.3 has no Quartz module; 12.3+ has no /usr/bin/python)
cc_python() {
	[ "$CC_DARWIN" -ge 9 ] && [ -x /usr/bin/python ] && /usr/bin/python -c 'import Quartz' >/dev/null 2>&1 && echo /usr/bin/python
	return 0
}

# cc_display_modes: the main display (size, pixels, ids) and its mode list, on every release. 10.5 / 10.6 PyObjC has no
# CGDisplayCopyAllDisplayModes (deep pass 16 Dec: Traceback in display.txt): CGDisplayAvailableModes there. No Python
# (10.4, 12.3+): JavaScript for Automation (10.10+) reads the same through its ObjC bridge, else system_profiler.
cc_display_modes() {
	CC_PY=$(cc_python)
	if [ -n "$CC_PY" ]; then
		"$CC_PY" -c 'import Quartz
d = Quartz.CGMainDisplayID(); s = Quartz.CGDisplayScreenSize(d)
print("main display 0x%x: %.1f x %.1f mm, %d x %d px, built-in %d, vendor 0x%x model 0x%x" % (d, s.width, s.height, Quartz.CGDisplayPixelsWide(d), Quartz.CGDisplayPixelsHigh(d), Quartz.CGDisplayIsBuiltin(d), Quartz.CGDisplayVendorNumber(d), Quartz.CGDisplayModelNumber(d)))
f = getattr(Quartz, "CGDisplayCopyAllDisplayModes", None)
if f is not None:
    ms = [(Quartz.CGDisplayModeGetWidth(m), Quartz.CGDisplayModeGetHeight(m), Quartz.CGDisplayModeGetRefreshRate(m)) for m in (f(d, None) or [])]
else:
    ms = [(int(m.get("Width", 0)), int(m.get("Height", 0)), int(m.get("RefreshRate", 0) or 0)) for m in (Quartz.CGDisplayAvailableModes(d) or [])]
print("modes (%d): " % len(ms) + ", ".join(sorted(set(["%dx%d@%d" % (w, h, r) for (w, h, r) in ms]))))' 2>&1 | sed 's/^Traceback.*/(Python could not read the display: see the next lines)/'
	elif [ "$CC_DARWIN" -ge 14 ] && [ -x /usr/bin/osascript ]; then
		cc_limit 15 /usr/bin/osascript -l JavaScript -e 'ObjC.import("CoreGraphics"); ObjC.import("Foundation");
var d = $.CGMainDisplayID(), s = $.CGDisplayScreenSize(d), o = [];
o.push("main display 0x" + d.toString(16) + ": " + s.width.toFixed(1) + " x " + s.height.toFixed(1) + " mm, " + $.CGDisplayPixelsWide(d) + " x " + $.CGDisplayPixelsHigh(d) + " px, built-in " + $.CGDisplayIsBuiltin(d) + ", vendor 0x" + $.CGDisplayVendorNumber(d).toString(16) + " model 0x" + $.CGDisplayModelNumber(d).toString(16));
var a = null, n = 0, m = {}, how = "";   // 17 Dec XPS 26: CFArrayGetValueAtIndex gives a void Ref ("Ref has incompatible type")
try { a = $.CGDisplayCopyAllDisplayModes(d, $()); n = $.CFArrayGetCount(a); } catch (e) { how = "list: " + e; }
var tries = [function (i) { return $.CFArrayGetValueAtIndex(a, i); },
  function (i) { return ObjC.castObjectToRef(ObjC.castRefToObject(a).objectAtIndex(i)); },
  function (i) { return ObjC.castRefToObject(a).objectAtIndex(i); }];
for (var t = 0; a && t < tries.length && !Object.keys(m).length; t++) {
  try { for (var i = 0; i < n; i++) { var x = tries[t](i); m[$.CGDisplayModeGetWidth(x) + "x" + $.CGDisplayModeGetHeight(x) + "@" + Math.round($.CGDisplayModeGetRefreshRate(x))] = 1; } how = "";
  } catch (e) { m = {}; how = "way " + (t + 1) + ": " + e; } }
o.push(Object.keys(m).length ? "modes (" + n + "): " + Object.keys(m).sort().join(", ") : "modes: the list of modes cannot be read on this macOS without Python (" + how + "); system_profiler below has the current mode");
o.join("\n")' 2>&1
	else
		echo "main display: no Python with Quartz on this release; system_profiler (graphics) has the current mode"
	fi
	return 0
}

# cc_ddc [earlier lines]: displays/ddc.txt (monitor control thread): the menu app's DDC settings of the logged-in user, from every
# <x>.<y>.monitor preference file (each laptop family has its own), and the app's own "DDC:" lines. Call it late in the run. Key names
# end in vendor.model.serial of a screen: the serial is left out, and only numbers are copied as values. With a file of earlier lines
# only the last 30 minutes are searched.
cc_ddc() {
	mkdir -p displays; CC_CU=$(stat -f %Su /dev/console 2>/dev/null); CC_RU=""
	[ "$(id -u)" = 0 ] && [ -n "$CC_CU" ] && [ "$CC_CU" != root ] && CC_RU="sudo -H -u $CC_CU"
	{ echo "== monitor control settings (the last number of a screen, its serial, is left out)"
	  for CC_X in $(cc_limit 20 $CC_RU defaults domains 2>/dev/null | tr ',' '\n' | LC_ALL=C sed -n 's/^ *\([a-z]*\.[a-z0-9]*\.monitor\)$/\1/p'); do
		echo "-- $CC_X"; cc_limit 20 $CC_RU defaults read "$CC_X" 2>/dev/null | LC_ALL=C sed -n -E \
			-e 's/^    "?(DDC[A-Za-z]+)"? = "?(-?[0-9]+(\.[0-9]+)?)"?;$/\1 = \2/p' \
			-e 's/^    "?(DDC[A-Za-z]+\.[0-9]+\.[0-9]+)\.[0-9]+"? = "?(-?[0-9]+(\.[0-9]+)?)"?;$/\1.(serial) = \2/p'
	  done
	  echo "== the app's DDC lines since the start"
	  if [ "$CC_DARWIN" -ge 16 ]; then
		if [ -s "${1:-}" ]; then CC_X=30m; else CC_X=boot; fi
		{ [ ! -s "${1:-}" ] || LC_ALL=C grep 'DDC: ' "$1"
		  cc_limit 60 log show --last $CC_X --style compact --predicate 'eventMessage BEGINSWITH "DDC: "' 2>/dev/null | LC_ALL=C grep -E 'DDC: |^\(stopped'; } | LC_ALL=C sort -u | tail -n 2000
	  else LC_ALL=C grep -a ' DDC: ' /var/log/system.log 2>/dev/null | tail -n 2000; fi
	} > displays/ddc.txt 2>&1
	return 0
}

# cc_hibtest (cp10y, asked by the XPS hibernate thread): /Library/Logs/Hibernate (hibmode.log, hibtest.log, the last result and
# the newest 5 test folders) to hibernate-test/. The test saves nvram -p output, and boot-image-key / IOHibernateRTCVariables
# hold the key of the memory image: of every nvram.txt only names and value lengths are kept (boot-args in full), elsewhere
# long hex is hidden. Plain files of the folder's owner only, no links, last 512 KB of each.
# cc_hibjob: the Acers' daily hibernation job (cp27a, names agreed with its thread): log.txt, network.txt and state of every
# /Library/Application Support/<name>-hibernate into hibernate-job/, of its other files (learned.txt and nvram-now.txt hold a
# device path) only name, size and date. Long hex values and nvram-style values are blanked in all three.
cc_hibjob() {
	for CC_JD in "/Library/Application Support"/*-hibernate; do
		[ -d "$CC_JD" ] && [ ! -L "$CC_JD" ] || continue
		CC_JN=${CC_JD##*/}; case "$CC_JN" in *[!A-Za-z0-9-]*) continue ;; esac
		mkdir -p "hibernate-job/$CC_JN"
		{ echo "== jobs"; launchctl list 2>/dev/null | LC_ALL=C grep -i 'hibernat' || echo "(none running, or not visible without the administrator password)"
		  echo "== files (only log.txt, network.txt and state are copied)"; ls -ln "$CC_JD" /Library/LaunchDaemons/org.acer*hibernat* 2>&1
		  # cp27b: which version is installed, and whether the learned device path is still the one in NVRAM (same md5)
		  echo "== md5"; for CC_JF in "$CC_JD"/*.sh "$CC_JD"/*.py "$CC_JD/learned.txt" "$CC_JD/nvram-now.txt" /Library/LaunchDaemons/org.acer*hibernat*.plist; do
			[ -f "$CC_JF" ] && [ ! -L "$CC_JF" ] && echo "$(md5 -q "$CC_JF" 2>/dev/null | cut -c1-8)  ${CC_JF##*/}"; done; } > "hibernate-job/$CC_JN/files.txt"
		for CC_JF in log.txt network.txt state; do
			cc_vsafe "$CC_JD" "$CC_JD/$CC_JF" || continue
			tail -n 4000 "$CC_JD/$CC_JF" 2>/dev/null | LC_ALL=C tr -d '\000\r' | LC_ALL=C sed -E \
				-e 's/^(lhex=).*/\1[hidden]/' -e 's/[0-9A-Fa-f]{8}-([0-9A-Fa-f]{4}-){3}[0-9A-Fa-f]{12}/(uuid)/g' \
				-e 's/([Kk]ey|Variables)("?[ ]*[:=][ ]*)<[^>]*>/\1\2<hidden>/g' -e 's/(%[0-9A-Fa-f]{2}[^ %]*){3,}/[hidden]/g' \
				-e 's/[0-9A-Fa-f]{16,}/[hidden]/g' -e 's/(SSID|network)([ =:]*)"[^"]*"/\1\2(hidden)/g' | cc_vtscrub > "hibernate-job/$CC_JN/$CC_JF"
		done
	done
	return 0
}
cc_hibtest() {
	CC_TD=/Library/Logs/Hibernate; { [ -d "$CC_TD" ] && [ ! -L "$CC_TD" ]; } || return 0
	{ ls "$CC_TD" 2>/dev/null | LC_ALL=C grep -E '^[A-Za-z0-9._-]+\.(log|txt)$'
	  ls -t "$CC_TD" 2>/dev/null | LC_ALL=C grep -E '^(xps-)?hibtest-[0-9]+-[0-9]+$' | while read -r CC_TF; do
		[ -L "$CC_TD/$CC_TF" ] || echo "$CC_TF"; done | head -n 5 | while read -r CC_TF; do
		ls "$CC_TD/$CC_TF" 2>/dev/null | LC_ALL=C grep -E '^[A-Za-z0-9._-]+\.(log|txt)$' | sed "s,^,$CC_TF/,"; done
	} | while read -r CC_TF; do
		cc_vsafe "$CC_TD" "$CC_TD/$CC_TF" || continue
		case "$CC_TF" in */*) mkdir -p "hibernate-test/${CC_TF%/*}" ;; *) mkdir -p hibernate-test ;; esac
		tail -c 524288 "$CC_TD/$CC_TF" 2>/dev/null | LC_ALL=C tr -d '\000\r' | case "$CC_TF" in
			*nvram*) LC_ALL=C awk -F'\t' '$1 == "boot-args" { print; next } NF > 1 { print $1 "\t(" length($0) - length($1) - 1 " characters, value not copied)"; next } /^[A-Za-z0-9:_-]+ \([0-9]+ characters\)$/ { print; next } { print "(a line without a name, not copied)" }' ;;
			*) LC_ALL=C sed -E -e 's/[0-9A-Fa-f]{8}-([0-9A-Fa-f]{4}-){3}[0-9A-Fa-f]{12}/(uuid)/g' -e 's/([Kk]ey|Variables)("?[ ]*[:=][ ]*)<[^>]*>/\1\2<hidden>/g' -e 's/[0-9A-Fa-f]{32,}/[hidden]/g' | cc_vtscrub ;;
		esac > "hibernate-test/$CC_TF"
	done
	if [ -f hibernate-test/xps-last-test.txt ]; then echo "== last hibernation test (all of it is in hibernate-test/)"; head -n 2 hibernate-test/xps-last-test.txt; fi >> hibernate.txt
	return 0
}
# cc_hibernate: hibernate.txt for every machine. Settings, the image file and its size against the memory, the NVRAM
# variables hibernation uses (NAMES only: IOHibernateRTCVariables holds the image key), the last sleeps and wakes.
cc_hibernate() {
	{
		echo "== hibernate settings (pmset)"
		pmset -g 2>/dev/null | grep -i -E 'hibernate|standby|autopoweroff|powernap|sleep'
		echo "== both power profiles (pmset -g custom)"
		pmset -g custom 2>/dev/null | grep -i -E 'Power:|hibernatemode|standby|autopoweroff|^ *sleep' || echo "(not offered by this system)"
		echo "== image file"
		CC_HF=$(pmset -g 2>/dev/null | awk '$1 == "hibernatefile" { print $2 }'); CC_HF=${CC_HF:-/var/vm/sleepimage}
		if [ -f "$CC_HF" ]; then ls -l "$CC_HF" 2>&1; else echo "$CC_HF: none (hibernatemode 0 never writes one)"; fi
		echo "memory: $(( $(sysctl -n hw.memsize 2>/dev/null || echo 0) / 1048576 )) MB; free on the start-up disk: $(df -k / 2>/dev/null | awk 'NR == 2 { print int($4 / 1024) " MB" }')"
		echo "== kernel"
		sysctl kern.hibernatemode kern.hibernatefile 2>/dev/null
		echo "== NVRAM variables hibernation uses (names only; their values hold the image key)"
		nvram -p 2>/dev/null | awk '{ print $1 }' | grep -i -E 'hibernat|boot-image|boot-signature|boot-switch|IOHibernate|wake-failure|SleepWakeFailure' || echo "none"
		# cp27a: one status phrase the start-up driver HibernateGuard leaves ("resume", "ordinary: no image"...)
		nvram hibernate-guard 2>/dev/null | LC_ALL=C tr -cd ' -~\t' | cut -c1-120
		ioreg -w 0 -r -c IOPMrootDomain -d 1 2>/dev/null | grep '"IOHibernateState"'      # cp27b: 2 = this start came back from hibernation
		echo "== last sleeps and wakes"
		if [ "$CC_DARWIN" -ge 10 ]; then
			cc_limit 30 pmset -g log 2>/dev/null | grep -E '(Sleep|Wake|DarkWake|Hibernate|Failure)[ 	]' | tail -n 40
		fi
		if [ "$CC_DARWIN" -ge 16 ]; then
			cc_limit 45 log show --last boot --style syslog --predicate 'eventMessage CONTAINS[c] "hibernat" OR eventMessage CONTAINS[c] "IOHibernate"' 2>/dev/null | tail -n 60
		else
			for CC_X in /var/log/kernel.log /var/log/system.log; do
				[ -f "$CC_X" ] && grep -a -i -E 'hibernat|IOHibernate' "$CC_X" | tail -n 40
			done
		fi
	} > hibernate.txt 2>&1
	cc_hibjob
	cc_hibtest
	return 0
}

# cc_lapdump <mounted partition> <to> [command prefix to read as root, or ""]: cp12c (LD153-2). LaptopDump's folders
# LAPTOP-DUMP/<date-time>/ on an EFI partition: the newest complete one (its full-dump.txt is there and not empty, LaptopDump 1.5.5) and the newest
# of all; no complete one marked = the newest two. Left on the partition, and said so: BIOS images, the SMBIOS and memory
# areas, disk identify data, network card VPD, memory SPD and MSDM (serial numbers, the Windows key, typed keys); in the lists
# the USB and disk serials and the contents of every firmware variable but the BIOS setup ones (Wi-Fi keys, the hibernation key).
cc_lapdump() {
	CC_DD="$1/LAPTOP-DUMP"; CC_DO=$2; CC_DS=${3:-}
	CC_DL=$($CC_DS ls "$CC_DD" 2>/dev/null | LC_ALL=C grep -E '^[0-9]{8}-[0-9]{6}$' | LC_ALL=C sort)
	[ -n "$CC_DL" ] || return 0
	CC_DF=""; for CC_DN in $CC_DL; do $CC_DS test -s "$CC_DD/$CC_DN/full-dump.txt" && CC_DF=$CC_DN; done
	if [ -n "$CC_DF" ]; then CC_DP=$({ echo "$CC_DF"; echo "$CC_DL" | tail -n 1; } | sort -u); else CC_DP=$(echo "$CC_DL" | tail -n 2); fi
	mkdir -p "$CC_DO"; CC_DU=""
	for CC_DN in $CC_DP; do
		[ -L "$CC_DD/$CC_DN" ] && continue
		# cp17d: 1.7 blanks private values in its texts itself; its new files are taken only from a dump that says it is by 1.7 or later
		CC_DV=$($CC_DS head -n 1 "$CC_DD/$CC_DN/summary.txt" 2>/dev/null | LC_ALL=C tr -d '\000' | LC_ALL=C sed -n 's/^LaptopDump \([0-9][0-9]*\)\.\([0-9][0-9]*\)[^0-9].*/\1 \2/p' | awk '{ print ($1 > 1 || $2 >= 7) ? "new" : "old" }')
		CC_DB=""; $CC_DS cat "$CC_DD/$CC_DN/summary.txt" 2>/dev/null | LC_ALL=C tr -d '\000' | LC_ALL=C grep -q 'NOT blanked' && { CC_DB=1; CC_DU="$CC_DU $CC_DN"; }   # cp18a
		$CC_DS find "$CC_DD/$CC_DN" -type f -size -8192 -print 2>/dev/null | while IFS= read -r CC_DX; do
			CC_DR=${CC_DX#"$CC_DD/$CC_DN/"}
			case "$CC_DR" in *[!A-Za-z0-9._/-]*|*..*|/*) continue ;; esac
			case "$(echo "$CC_DR" | tr 'A-Z' 'a-z')" in
				# cp14b: only what is named here (LaptopDump 1.6 adds whole chips); a new kind of file stays out until it is added
				acpi/*msdm*) continue ;;
				acpi/*.aml|vars/*) [ -z "$CC_DB" ] || continue ;;
			esac
			case "$(echo "$CC_DR" | tr 'A-Z' 'a-z')" in
				acpi/*.aml|acpi/*-rsdp.bin|vars/setup-*.bin|vars/sasetup-*.bin|vars/pchsetup-*.bin|vars/cpusetup-*.bin) ;;
				*/*) continue ;;
				00-*.txt|audio.txt|chips.txt|chips-not-read.txt|chipset.txt|cpu.txt|disks.txt|disks-late.txt|edid.txt|edid-late.txt) ;;
				ethernet-chip.txt|flash.txt|full-dump.txt|gpu-chip.txt|graphics.txt|input.txt|input-late-[0-9].txt|media-keys.txt|memmap.txt) ;;
				msr.txt|partial-dump.txt|pci.txt|ps2.txt|roms.txt|smbus.txt|summary.txt|superio.txt|tpm.txt|uefi-vars.txt|usb.txt|wifi-chip.txt|wmi.txt) ;;
				pmc.txt|gpio.txt|nvme.txt|hostbridge.txt|cpu-all.txt|msr-all.txt|igpu.txt|gop.txt|xhci.txt|thunderbolt.txt|cardreader.txt|dell-smbios.txt|cmos.txt|uefi-images.txt|uefi-protocols.txt|uefi-tables.txt|acpi-orig.txt|media-keys-[0-9]*.txt|*.same.txt|chip-kept.txt|snapshots-only.txt) [ "$CC_DV" = new ] || continue ;;
				io-gpio.bin|io-pm.bin|rcba.bin|mchbar.bin|dmibar.bin|epbar.bin|igd-vbt.bin|wmi-mof-*.bmf) ;;
				*) continue ;;
			esac
			case "$CC_DR" in */*) mkdir -p "$CC_DO/$CC_DN/${CC_DR%/*}" ;; *) mkdir -p "$CC_DO/$CC_DN" ;; esac
			case "$CC_DR" in
				*.txt) CC_DZ='s/^//'; [ "$CC_DR" != uefi-vars.txt ] || CC_DZ='s/^([0-9A-Fa-f]+:)( 00)?(( [3-7][0-9A-Fa-f] 00)+|( (3[0-9]|4[1-9A-Fa-f]|5[0-9Aa])){2,})/\1 (hidden)/;/^[0-9A-Fa-f]+: /s/(( [3-7][0-9A-Fa-f] 00)+( [3-7][0-9A-Fa-f])?|( (3[0-9]|4[1-9A-Fa-f]|5[0-9Aa])){2,}) *$/ (hidden)/;/^[0-9A-Fa-f]+: /s/( [3-7][0-9A-Fa-f] 00){2,}|( (3[0-9]|4[1-9A-Fa-f]|5[0-9Aa])){5,}/ (hidden)/g'      # cp24a: the same in the hex rows; cp24b: a value can go on in the next row, so shorter runs at a row's ends too
					$CC_DS cat "$CC_DX" 2>/dev/null | LC_ALL=C tr -d '\000\r' | LC_ALL=C awk -v u="$CC_DR" '
					u == "uefi-vars.txt" { if ($0 ~ /  attributes [0-9A-Fa-f]+  size [0-9]+/) { k = ($0 ~ /^(Setup|SaSetup|PchSetup|CpuSetup)  [{]/); print; if (!k) print "(contents not copied)"; next }
						if (k || $0 ~ /^(UEFI variables|are OpenDuet|[(]|$)/) print; next }
					/^ *device / { o = ""; n = 0; s = $0
						while (match(s, /"[^"]*"/)) { q = substr(s, RSTART, RLENGTH); n++
							if (n > 2 || q ~ /[0-9]/) q = "\"(hidden)\""
							o = o substr(s, 1, RSTART - 1) q; s = substr(s, RSTART + RLENGTH) }
						$0 = o s }
					u == "chips.txt" && /^USB [0-9A-Fa-f]+:[0-9A-Fa-f]+ .*[(]class / { m = split($0, w, " "); o = w[1] " " w[2]; k = 0
						for (n = 3; n <= m; n++) { if (w[n] == "(class") k = 1; o = o " " ((!k && w[n] ~ /[0-9]/) ? "(hidden)" : w[n]) }; $0 = o }
					{ print }' | LC_ALL=C sed -E -e 's/(, serial ).*(, firmware )/\1(hidden)\2/' -e 's/([Ss]erial( [Nn]umber)?[ :=]+)[^ (,][^,]*/\1(hidden)/' -e 's/(MAC\()[0-9A-Fa-f]+/\1hidden/g' -e 's/(03\.(17:[0-9A-Fa-f]{8}|0[Bb]:))[0-9A-Fa-f]+/\1(hidden)/g' -e "$CC_DZ" > "$CC_DO/$CC_DN/$CC_DR" ;;
				# cp24a (XPS bundle 25 Dec): the Setup variable holds the laptop's own service tag, and macOS only knows the made-up serial
				# number (LaptopDump blanks it itself from 1.7 on): 5 or more letters and digits in two-byte text, or 7 or more capitals and digits, become X
				vars/*|VARS/*) [ -x /usr/bin/perl ] && $CC_DS cat "$CC_DX" 2>/dev/null | /usr/bin/perl -0777 -e 'binmode STDIN; binmode STDOUT; $_ = <STDIN>; exit 1 unless defined $_;
						s/((?:[A-Za-z0-9-]\0){5,})/"X\0" x (length($1) \/ 2)/ge; s/([A-Z0-9]{7,})/my $x = $1; $x =~ m{[0-9]} ? "X" x length($x) : $x/ge; print or exit 1;' > "$CC_DO/$CC_DN/$CC_DR" 2>/dev/null || rm -f "$CC_DO/$CC_DN/$CC_DR" ;;
				*) $CC_DS cat "$CC_DX" > "$CC_DO/$CC_DN/$CC_DR" 2>/dev/null ;;
			esac
		done
	done
	{ echo "$(echo "$CC_DL" | wc -l | tr -d ' ') hardware dump(s) on the EFI partition; copied here: $(echo $CC_DP)"
	  if [ -n "$CC_DF" ]; then echo "complete dump: $CC_DF"; else echo "none is marked complete (full-dump.txt): the newest two are copied"; fi
	  [ -z "$CC_DU" ] || echo "left out of$CC_DU: the ACPI tables (acpi) and BIOS setup variables (vars), because the dump says that serial numbers in them are NOT blanked"
	  echo "not copied, still on the partition: BIOS and chip images (flash-spi.bin, rom-top4m.bin, bios-chip.*, *-chip-*.bin, gpu-bios-*.bin, rom/*.rom), md5.txt, any file this step does not know, PCI Express configuration space (pciext, it can hold the network card's MAC address), the screen's EDID (edid*.bin, igd-opregion.bin), CMOS contents (cmos.bin, cmos-ext.bin: they can hold a BIOS password), the embedded controller's memory (ec-*.bin), SMBIOS and memory areas, disk identify data, VPD, SPD, MSDM and the contents of firmware variables that are not BIOS setup (they hold serial numbers and keys)"
	} > "$CC_DO/README.txt"
	return 0
}
# cc_oc_hib <folder with opencore-*.txt> <to, or ""> <config.plist>: cp10w (XPS hibernate thread). The start right after a
# hibernation that did not resume is the evidence, and one more restart hid it: up to 3 older logs that show a waiting
# image go to <to>/hibernation/ ("" = only named, they are in the bundle already). hibernate.txt lists them and says when
# the installed config writes no log file. OpenCore's lines (AppleHibernate.c, OpenCoreMisc.c): "OCB: boot-image is N
# bytes - %r", "OC: Hibernation activation - %r, hibernation wake - yes|no", "OCB: Found legacy boot-switch-vars". They
# hold sizes only; long hex on any line that names a key variable is hidden all the same.
cc_oc_hib() {
	{
		echo; echo "== OpenCore logs that show a hibernation (newest 12 on the EFI partition checked)"
		CC_HV=$(/usr/libexec/PlistBuddy -c "Print :Misc:Debug:Target" "$3" 2>/dev/null)
		case "$CC_HV" in
			''|*[!0-9]*) echo "Misc > Debug > Target: not read" ;;
			0) echo "Misc > Debug > Target is 0: OpenCore writes no logs here now (Release install). Install the Debug setup before a hibernation test; logs below are from an earlier Debug install." ;;
			*) if [ $((CC_HV & 65)) = 65 ]; then echo "Misc > Debug > Target $CC_HV: log files are on (the Debug build writes the most)"
			   else echo "Misc > Debug > Target $CC_HV: logging to a file is off (it needs 1 and 64), so no new logs are written"; fi ;;
		esac
		CC_HN=0; CC_HC=0
		for CC_HF in $(ls "$1" 2>/dev/null | grep '^opencore-[0-9-]*\.txt$' | sort -r | head -n 12); do
			[ -f "$1/$CC_HF" ] || continue; CC_HN=$((CC_HN + 1))
			CC_HL=$(LC_ALL=C tr -d '\000\r' < "$1/$CC_HF" 2>/dev/null | LC_ALL=C grep -E 'boot-image is [1-9][0-9]* bytes|hibernation wake - yes|Found legacy boot-switch-vars' | head -n 4)
			[ -n "$CC_HL" ] || continue
			CC_HC=$((CC_HC + 1)); [ "$CC_HC" -le 3 ] || break
			echo "$CC_HF:"; printf '%s\n' "$CC_HL" | LC_ALL=C cut -c1-200 | sed 's/^/   /'
			if [ -n "$2" ] && [ ! -f "$2/$CC_HF" ]; then mkdir -p "$2/hibernation"
				LC_ALL=C tr -d '\000\r' < "$1/$CC_HF" 2>/dev/null | LC_ALL=C sed -E '/[Kk][Ee][Yy]|RTCVar|boot-switch|boot-signature/s/[0-9A-Fa-f]{16,}|([0-9A-Fa-f]{2}[ :,]){7,}[0-9A-Fa-f]{2}/[hidden]/g' > "$2/hibernation/$CC_HF"
			fi
		done
		echo "checked: $CC_HN log(s); $([ "$CC_HC" = 0 ] && echo "none shows a hibernation" || echo "newest $([ "$CC_HC" -gt 3 ] && echo 3 || echo "$CC_HC") listed above")"
	} >> hibernate.txt 2>&1
	return 0
}
# cc_oc_this_boot <folder with opencore-*.txt> <to>: only the OpenCore log of THIS start-up (deep pass 16 Dec: XPS
# bundles carried 5-day-old Debug logs and no log of the boot being diagnosed). The name is the firmware clock (UTC on
# a Mac or most PCs, local time on some), so both readings count: the newest log from 30 minutes before the kernel
# started up to 2 minutes after it. None: <to>/NO-LOG-THIS-BOOT.txt says why (Release build writes none).
cc_oc_this_boot() {
	CC_OF=$1; CC_OD=$2; mkdir -p "$CC_OD"
	CC_TZ=$(date +%z | awk '{ s = (substr($0, 1, 1) == "-") ? -1 : 1; print s * (substr($0, 2, 2) * 3600 + substr($0, 4, 2) * 60) }')
	CC_BEST=""; CC_BT=0; CC_RN=$(cc_root_name); CC_SKIP=""; CC_OTH=""; CC_OT=0; CC_ONM=""
	for CC_X in "$CC_OF"/opencore-*.txt; do
		[ -f "$CC_X" ] || continue
		# deep pass 2 (bundle 1215-211440): a stick's start 3 min earlier ("Install OS X Mavericks", same 13.4.0 kernel)
		# was taken for this one ("Mavericks"). A log whose picker choice names another volume is never this start.
		CC_LNM=$(LC_ALL=C tr -d '\000' < "$CC_X" | sed -n 's/.*OCB: Should boot from [0-9]*\. \(.*\) (T:.*/\1/p' | tail -n 1)
		CC_N=${CC_X##*/}; CC_N=${CC_N#opencore-}; CC_N=${CC_N%.txt}
		CC_U=$(date -j -u -f '%Y-%m-%d-%H%M%S' "$CC_N" +%s 2>/dev/null) || continue
		if [ -n "$CC_RN" ] && [ -n "$CC_LNM" ] && [ "$CC_LNM" != "$CC_RN" ]; then
			# cp10h (E6230 17 Dec: entry "mac", volume "Archive SSD", the log of this very start skipped): a picker name
			# can be a custom label, so another name is only remembered; it is taken below when it is the newest log
			# of all, from 10 minutes before the kernel started (either clock reading) and nothing with this name is
			CC_SKIP="$CC_SKIP ${CC_X##*/} (started \"$CC_LNM\")"
			for CC_W in "$CC_U" $((CC_U - CC_TZ)); do
				[ "$CC_BOOT" -gt 0 ] && [ "$CC_W" -ge $((CC_BOOT - 600)) ] && [ "$CC_W" -le $((CC_BOOT + 120)) ] && [ "$CC_W" -gt "${CC_OT:-0}" ] && { CC_OTH=$CC_X; CC_OT=$CC_W; CC_ONM=$CC_LNM; }
			done
			continue
		fi
		for CC_W in "$CC_U" $((CC_U - CC_TZ)); do
			if [ "$CC_BOOT" -gt 0 ] && [ "$CC_W" -ge $((CC_BOOT - 1800)) ] && [ "$CC_W" -le $((CC_BOOT + 120)) ] && [ "$CC_W" -gt "$CC_BT" ]; then
				CC_BEST=$CC_X; CC_BT=$CC_W
			fi
		done
	done
	if [ -z "$CC_BEST" ] && [ -n "$CC_OTH" ] && [ "$(ls -t "$CC_OF"/opencore-*.txt 2>/dev/null | head -n 1)" = "$CC_OTH" ]; then
		cp "$CC_OTH" "$CC_OD/" 2>/dev/null
		echo "${CC_OTH##*/}: taken by its time (the newest log, written as this system started); its picker entry is \"$CC_ONM\", this volume is \"$CC_RN\" (a custom picker name)." > "$CC_OD/PICKED-BY-TIME.txt"
	elif [ -n "$CC_BEST" ]; then
		cp "$CC_BEST" "$CC_OD/" 2>/dev/null
	else
		CC_OV=$(nvram 4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102:opencore-version 2>/dev/null | awk '{ print $2 }')
		{ echo "No OpenCore log from this start-up (it began $(date -r "$CC_BOOT" 2>/dev/null))."
		  case "$CC_OV" in
			DBG-*) echo "OpenCore $CC_OV is the troubleshooting build, so a log should be there: Misc > Debug > Target may not include the file (bit 0x40; 0x10 is the UEFI variable), or the EFI partition was full." ;;
			REL-*) echo "OpenCore $CC_OV is the Release build, which writes no log file. Choose the troubleshooting (Debug) setup in the installer for one." ;;
			'') echo "OpenCore did not start this system (no opencore-version in NVRAM)." ;;
			*) echo "OpenCore $CC_OV." ;;
		  esac
		  [ -n "$CC_SKIP" ] && echo "Logs from about this time that started another volume, not \"$CC_RN\" (not copied):$CC_SKIP"
		  echo "Older logs on the partition (not copied):"; ls -l "$CC_OF"/opencore-*.txt 2>/dev/null | tail -n 5
		} > "$CC_OD/NO-LOG-THIS-BOOT.txt"
	fi
	return 0
}

# CC_HAWK (cp12): awk functions that hide the values of the NVRAM variables holding the hibernation image key and place, always
# as REDACTED (never the last characters): "name<TAB>value" (nvram -p), "name" = <..> or ".." (ioreg), <key>name</key> with
# its value on the same line, the next or over many (nvram.plist, ioreg -a). hs is the state between lines (0 at a file start).
CC_HAWK='function hx(l,   o, m) {
		o = ""
		while (1) {
			if (hs == 2) {
				m = index(l, "</"); if (!m) { if (l ~ /[^ \t\r]/) sub(/[^ \t].*/, "REDACTED", l); return o l }
				if (substr(l, 1, m - 1) ~ /[^ \t\r]/) o = o "REDACTED" substr(l, m, 2); else o = o substr(l, 1, m + 1)
				l = substr(l, m + 2); hs = 0
			} else if (hs == 1) {
				if (l !~ /[^ \t\r]/) return o l
				if (match(l, /^[ \t\r]*<[a-z]+[^>]*>/)) { m = substr(l, RSTART, RLENGTH); o = o m; l = substr(l, RLENGTH + 1); hs = (m ~ /\/>$/) ? 0 : 2 }
				else hs = 0
			} else {
				if (!match(l, "<key>[^<]*" HN "</key>")) return o l
				o = o substr(l, 1, RSTART + RLENGTH - 1); l = substr(l, RSTART + RLENGTH); hs = 1
			}
		}
	}
	function hid(l,   o, g, i, c) {
		if (hs || index(l, "<key>")) return hx(l)
		if (match(l, HN "\t")) { i = RSTART + RLENGTH; g = substr(l, i); if (g !~ /^\([0-9]+ characters/) l = substr(l, 1, i - 1) "REDACTED" }
		o = ""
		while (match(l, "\"([^\"]*:)?" HN "\"[ \t]*[=:][ \t]*(<[^>]*>?|\"[^\"]*\"?)")) {
			g = substr(l, RSTART, RLENGTH); o = o substr(l, 1, RSTART - 1); l = substr(l, RSTART + RLENGTH)
			i = index(substr(g, 2), "\"") + 1; c = substr(g, i + 1); match(c, /[<"]/)
			o = o substr(g, 1, i) substr(c, 1, RSTART) "REDACTED" (substr(c, RSTART, 1) == "<" ? ">" : "\"")
		}
		return o l
	}
	function sv(v) {      # cp15: a serial number as it may stay: its last 4 characters, or nothing of a short one
		if (v !~ /[0-9A-Za-z]/ || index(v, "\342\200\246") == 1 || v == "REDACTED") return v
		sub(/[ \t]+$/, "", v)
		return length(v) < 8 ? "REDACTED" : "\342\200\246" substr(v, length(v) - 3)
	}
	function sq(s,   n, i) {      # the quote that ends a value: not after a backslash, and before , } ) ] ; a blank or the end
		n = 0
		while (i = index(s, "\"")) {
			n += i; if ((i == 1 || substr(s, i - 1, 1) != "\\") && (i == length(s) || substr(s, i + 1, 1) ~ /[],}); \t\r]/)) return n
			s = substr(s, i + 1)
		}
		return 0
	}
	function edid(h,   i, z) {      # cp15c: a screen data block in hex: its serial number (bytes 12-15) and serial text (ff descriptors) as zeros
		z = "00000000000000000000000000"
		if (length(h) >= 32) h = substr(h, 1, 24) "00000000" substr(h, 33)
		for (i = 109; i < 218; i += 36) if (tolower(substr(h, i, 8)) == "000000ff") h = substr(h, 1, i + 9) substr(z, 1, length(substr(h, i + 10, 26))) substr(h, i + 36)
		return h
	}
	function geo(l) {      # cp38a: where the laptop is: SkyLight logs "time zone based location -12.345678,123.456789" for the light and dark switch
		if (l ~ /[Ll]oc(ation|_|:| )|[Cc]oord/) gsub(/-?[0-9][0-9]*\.[0-9][0-9][0-9][0-9]*, ?-?[0-9][0-9]*\.[0-9][0-9][0-9][0-9]*/, "(place removed)", l)
		if (l ~ /[Ll](at|ong)itude[^0-9]*[:=][^0-9]*[0-9]/) gsub(/-?[0-9][0-9]*\.[0-9][0-9][0-9][0-9]*/, "(place removed)", l)
		return l
	}
	function ser(l,   o, c, i, v) {      # cp15: "Serial Number"="x", = <x>, = x and = (x), also inside the registry one-line dictionaries
		# cp15c: the USB signature is vendor, product and revision (12 digits), then the serial number as hex
		o = ""
		while (match(l, /UsbDeviceSignature"?[ \t]*[=:][ \t]*<[0-9A-Fa-f]*/)) {
			v = substr(l, RSTART, RLENGTH); i = index(v, "<"); o = o substr(l, 1, RSTART - 1) substr(v, 1, i + 12); l = substr(l, RSTART + RLENGTH)
			if (length(v) > i + 12) { o = o "REDACTED"; sub(/^REDACTED/, "", l) }
		}
		l = o l; o = ""
		while (match(l, /00[Ff][Ff][Ff][Ff][Ff][Ff][Ff][Ff][Ff][Ff][Ff][Ff]00[0-9A-Fa-f]*/)) {
			o = o substr(l, 1, RSTART - 1) edid(substr(l, RSTART, RLENGTH)); l = substr(l, RSTART + RLENGTH) }
		l = o l
		if (match(l, /USBMSC Identifier[^:]*:[ \t]*/)) {      # the kernel: <serial> 0x<vendor> 0x<product> 0x<revision>
			o = substr(l, 1, RSTART + RLENGTH - 1); l = substr(l, RSTART + RLENGTH)
			i = match(l, /(^|[ \t]+)0x[0-9A-Fa-f]+[ \t]+0x/) ? RSTART : length(l) + 1
			return o sv(substr(l, 1, i - 1)) substr(l, i)
		}
		if (match(l, /^[ \t|]*Serial Number[^:"=]*:[ \t]+/)) {      # system_profiler: also a value with blanks in it
			o = substr(l, 1, RLENGTH); v = substr(l, RLENGTH + 1); if (v ~ /[^ \t\r][ \t]+[^ \t\r]/ && v ~ /[0-9]/) { sub(/[ \t\r]+$/, "", v); return o sv(v) }
		}
		o = ""
		while (match(l, SK)) {
			o = o substr(l, 1, RSTART + RLENGTH - 1); l = substr(l, RSTART + RLENGTH); c = substr(l, 1, 1)
			if (c == "\"" || c == "<" || c == "(") {
				if (c == "\"") i = sq(substr(l, 2)); else i = index(substr(l, 2), c == "<" ? ">" : ")")
				if (!i) i = length(l)
				v = substr(l, 2, i - 1); l = substr(l, i + 1)
				if (c == "\"") v = sv(v); else if (v ~ /[1-9A-Za-z]/) v = "REDACTED"
				o = o c v
			} else if (match(l, /^[0-9A-Za-z._-]+/)) {
				v = substr(l, 1, RLENGTH); l = substr(l, RLENGTH + 1)
				if (length(v) > 3 && v !~ /^(0+|0x0+|true|false|None|none|null|IO[A-Z].*)$/) v = "REDACTED"
				o = o v
			}
		}
		return o l
	}
	BEGIN { SP = "[Ss][Ee][Rr][Ii][Aa][Ll]"
		SK = "\"[^\"=]*" SP "([ _-]?([Nn][Uu][Mm][Bb][Ee][Rr]|[Nn][Uu][Mm]|[Nn][Oo]|[Ss][Tt][Rr][Ii][Nn][Gg]))*\"[ \t]*[=:][ \t]*"
		SL = SP "|UsbDeviceSignature|00[Ff][Ff][Ff][Ff][Ff][Ff]|USBMSC"
		HP = "boot-(image|signature|switch)|ibernat"; hs = 0
		HN = "(boot-image[A-Za-z0-9_-]*|boot-signature|boot-switch-vars|[A-Za-z0-9_-]*[Hh]ibernat[A-Za-z0-9_-]*([Kk][Ee][Yy]|[Vv]ariables)[A-Za-z0-9_-]*)" }
	'
# cc_privacy_file <file>: the same privacy pass for a one-file result (Wi-Fi & Bluetooth, performance, trackpad test):
# the file goes through cc_privacy in a private folder of its own and comes back only when the check passed. 1 = it
# still held a private detail (the caller then reports @@FAIL and removes it).
cc_privacy_file() {
	CC_PFD=$(mktemp -d /tmp/collect-ccf.XXXXXX 2>/dev/null) || return 1
	chmod 700 "$CC_PFD"; { mkdir "$CC_PFD/w" && cp "$1" "$CC_PFD/w/"; } 2>/dev/null || { rm -rf "$CC_PFD"; CC_PFD=""; return 1; }
	if ( CC_PDB=$CC_PFD; trap '[ -n "${CC_PP:-}" ] && cc_killtree "$CC_PP"; exit 130' INT TERM HUP; cd "$CC_PFD/w" && cc_privacy >/dev/null 2>&1 ) && cat "$CC_PFD/w/${1##*/}" > "$1"; then
		rm -rf "$CC_PFD"; CC_PFD=""; return 0
	fi
	rm -rf "$CC_PFD"; CC_PFD=""; return 1
}

# cc_bootsec [sudo or ""]: cp18a, start-sectors.txt (8730G, 23 Dec: only a blinking cursor, its SSD had no start-up code and no bundle showed
# it). Internal disks only, read-only, nothing is mounted: the first 440 bytes and the partition table of the disk, the first sector of the
# EFI / FAT and Mac OS X partitions, fdisk, gpt, the file list of an EFI partition that is mounted already. Disk signature, volume serials
# and labels are left out; of an APFS partition only what it is (its first block holds an id).
CC_BSA='function nz(a, e,   i, c) { c = 0; for (i = a; i <= e; i++) if (b[i]) c++; return c }
function txt(a, l,   i, s) { s = ""; for (i = a; i < a + l; i++) s = s (b[i] >= 32 && b[i] < 127 ? sprintf("%c", b[i]) : "."); return s }
function hex(a, e,   i, s) { s = ""; for (i = a; i <= e; i++) { if (i == a || i % 16 == 0) { if (s != "") print s; s = sprintf("    %03x ", i) } s = s " " ((i >= h1 && i <= h2) ? ".." : sprintf("%02x", b[i])) } print s }
function le(a) { return b[a] + 256 * b[a + 1] + 65536 * b[a + 2] + 16777216 * b[a + 3] }
{ for (i = 1; i <= NF; i++) b[n++] = $i + 0 }
END {
	if (n < 512) { print "  could not be read (administrator rights are needed)"; exit }
	h1 = -1; h2 = -1; sig = (b[510] == 85 && b[511] == 170) ? "55 aa (right)" : sprintf("%02x %02x (WRONG: 55 aa expected)", b[510], b[511])
	if (m == "disk") {
		c = nz(0, 439)
		if (c) print "  start-up code: there, " c " of 440 bytes are not zero"; else print "  start-up code: NONE, all 440 bytes are zero (a PC BIOS cannot start from this disk: blinking cursor)"
		print "  end mark: " sig; if (c) hex(0, 439); print "    (1b8 to 1bd, the disk signature, are left out)"
		act = 0
		for (p = 0; p < 4; p++) { o = 446 + 16 * p; f = "not active"; if (b[o] == 128) { act++; f = "ACTIVE" } else if (b[o]) f = sprintf("flag %02x (wrong)", b[o])
			printf "  partition %d: %s, type %02x, first sector %.0f, sectors %.0f\n", p + 1, f, b[o + 4], le(o + 8), le(o + 12) }
		print "  active partitions: " act; exit }
	if (txt(32, 4) == "NXSB") { print "  APFS (contents not copied: an id is in this block)"; exit }
	k = "no known format"
	if (txt(82, 5) == "FAT32") { k = "FAT32"; h1 = 67; h2 = 81 } else if (txt(54, 4) == "FAT1") { k = txt(54, 5); h1 = 39; h2 = 53 }
	else if (txt(3, 4) == "NTFS") { k = "NTFS"; h1 = 72; h2 = 79 } else if (txt(3, 5) == "EXFAT") { k = "exFAT"; h1 = 100; h2 = 103 }
	if (!nz(0, 511)) { print "  first sector: all zero (no start-up code; right for a Mac OS X partition that OpenCore starts)"; exit }
	print "  first sector: " k ", end mark: " sig; if (h1 > 0) print "    (the volume serial and label are shown as ..)"
	if (k == "no known format" && b[510] != 85) { print "  (contents not copied)"; exit }
	hex(0, 511) }'
cc_bs1() {
	# cc_bs1 <disk or partition> <disk|part>
	$CC_BSU dd if="/dev/r$1" bs=4096 count=1 2>/dev/null | dd bs=512 count=1 2>/dev/null | od -A n -v -t u1 | LC_ALL=C awk -v m="$2" "$CC_BSA"
}
cc_bsdisk() {
	CC_BI=$(diskutil info "$1" 2>/dev/null)
	echo "$CC_BI" | grep -q -E '^ *(Virtual: *Yes|Protocol: *Disk Image|Optical )' && return 0
	if echo "$CC_BI" | grep -q -E '^ *(Internal|Device Location): '; then echo "$CC_BI" | grep -q -E '^ *(Internal: *Yes|Device Location: *Internal)' || return 0
	else echo "$CC_BI" | grep -q -E '^ *Protocol: *(ATA|SATA|PCI|NVMe)' || return 0; fi
	echo; echo "==== $1 (internal)"; cc_bs1 "$1" disk
	[ -x /usr/sbin/fdisk ] && { echo "-- fdisk"; $CC_BSU /usr/sbin/fdisk "/dev/$1" 2>&1 < /dev/null | head -n 30; }
	[ -x /usr/sbin/gpt ] && { echo "-- gpt -r show"; $CC_BSU /usr/sbin/gpt -r show "$1" 2>&1 < /dev/null | head -n 60 | sed -e 's/C12A7328-F81F-11D2-BA4B-00A0C93EC93B/EFI system/' -e 's/48465300-0000-11AA-AA11-00306543ECAC/Mac OS X (HFS)/' -e 's/7C3457EF-0000-11AA-AA11-00306543ECAC/APFS/' -e 's/426F6F74-0000-11AA-AA11-00306543ECAC/Apple boot/' -e 's/EBD0A0A2-B9E5-4433-87C0-68B6B72699C7/Windows data/'; }
	diskutil list "$1" 2>/dev/null | awk '$2 ~ /^(EFI|DOS_FAT_(12|16|32)|Windows_FAT_(16|32)|MS-DOS|Apple_(HFS|HFSX|APFS|CoreStorage|Boot))$/ && $NF ~ /^disk[0-9]+s[0-9]+$/ { print $NF, $2 }' | head -n 12 | while read -r CC_BP CC_BT; do
		echo "-- $CC_BP ($CC_BT)"; cc_bs1 "$CC_BP" part
		case "$CC_BT" in Apple_*) continue ;; esac
		CC_BM=$(mount | sed -n "s,^/dev/$CC_BP on \(.*\) ([^(]*)\$,\1,p" | head -n 1)
		if [ -z "$CC_BM" ]; then echo "  not mounted: no file list"
		elif [ "$CC_BT" = EFI ] || $CC_BSU test -d "$CC_BM/EFI"; then echo "  file list of its top folder:"; $CC_BSU ls -la "$CC_BM" 2>&1 | head -n 100 | cut -c1-200 | sed 's/^/    /'; fi
	done
}
cc_bsnone() {
	echo; echo "== no disk was recognised as internal; what diskutil says of each:"
	for CC_BD in $(diskutil list 2>/dev/null | sed -n 's,^/dev/\(disk[0-9][0-9]*\).*,\1,p' | head -n 12); do
		echo "-- $CC_BD"; diskutil info "$CC_BD" 2>&1 | LC_ALL=C grep -E '^ *([A-Za-z]+ )*(Internal|Location|Protocol|Virtual|Whole|Ejectable|Removable|Type|Size)( [A-Za-z]+)*:' | cut -c1-120
	done
}
cc_bootsec() {
	CC_BSU=${1:-}
	{ echo "Start-up sectors of the internal disks (read only; disk signature, volume serials and labels left out)"
	  for CC_BD in $(diskutil list 2>/dev/null | sed -n 's,^/dev/\(disk[0-9][0-9]*\).*,\1,p' | head -n 12); do cc_limit 20 cc_bsdisk "$CC_BD"; done
	  echo; echo "== restart needed after an Apple update (/var/run/acer-restart-needed)"
	  if [ -f /var/run/acer-restart-needed ]; then ls -l /var/run/acer-restart-needed; head -n 20 /var/run/acer-restart-needed | cut -c1-300; else echo "(no)"; fi
	} > start-sectors.txt 2>&1
	# cp23a: 10.4 - 10.6 may word it otherwise; no disk name or volume name, they can be personal
	LC_ALL=C grep -q '^==== ' start-sectors.txt || cc_limit 60 cc_bsnone >> start-sectors.txt 2>&1
	return 0
}

# cc_vtd: vtd-vtx.txt, what the VT-d / VT-x choice did (moved here from Collect Logs 1.0.14's own step, redesign round
# ui-7j3, so Terminal runs get it too and it goes through the privacy pass): the vtd= device choice from NVRAM, AppleVTD,
# the firmware's DMAR table (and OpenCore SysReport DMAR dumps in the bundle), hv_support / VMX, and on 10.12+ (not
# quick) IOPCIFamily's VT-d / DMAR / mapper lines of this boot. Runs as the user; names and hex only.
cc_vtd() {
	{
		echo "== device choice (NVRAM acer5920g-devices): vtd=$(nvram acer5920g-devices 2>/dev/null | sed -n 's/.*vtd=\([^ %]*\).*/\1/p')"
		echo; echo "== AppleVTD"
		ioreg -r -c AppleVTD -l 2>/dev/null || true
		echo; echo "== DMAR (ACPI Tables)"
		ioreg -l -w0 -p IOService -r -c AppleACPIPlatformExpert -d 1 2>/dev/null | tr ',' '\n' | grep '"DMAR"' | head -n 4
		find . -path '*SysReport*' -iname '*DMAR*' 2>/dev/null | while read -r CC_X; do echo "SysReport dump: $CC_X ($(wc -c < "$CC_X" | tr -d ' ') bytes)"; done
		echo; echo "== VT-x"
		sysctl kern.hv_support 2>/dev/null || echo "kern.hv_support: (not on this system)"
		CC_CF=$(sysctl -n machdep.cpu.features 2>/dev/null); echo "machdep.cpu.features: $CC_CF"
		case " $CC_CF " in *" VMX "*) echo "VMX: yes (VT-x on in the firmware)" ;; *) echo "VMX: not listed" ;; esac
		CC_VL=""
		if [ "$CC_DARWIN" -ge 16 ] && [ -z "${EFI5920G_LOG_QUICK:-}" ]; then
			echo; echo "== IOPCIFamily VT-d / DMAR / mapper lines, this boot"
			CC_VL=$(cc_limit 90 log show --last boot --style compact --predicate 'sender == "IOPCIFamily" OR (process == "kernel" AND (eventMessage CONTAINS[c] "vtd" OR eventMessage CONTAINS[c] "dmar" OR eventMessage CONTAINS[c] "mapper"))' | grep -i -E 'vtd|dmar|mapper|stopped:' | tail -n 400); [ -z "$CC_VL" ] || printf '%s\n' "$CC_VL"
		fi
		# cp10h (E6230 17 Dec: the sections above empty, DMAR only in dmesg): the message buffer (root; 10.4 - 26)
		echo; echo "== VT-d / DMAR lines in the message buffer (dmesg)"
		if [ "$(id -u)" = 0 ]; then CC_X=$(cc_limit 30 dmesg 2>/dev/null | LC_ALL=C grep -i -E 'vtd|dmar|DMA remap|mapper' | tail -n 200); [ -z "$CC_X" ] || printf '%s\n' "$CC_X"; else CC_X=""; echo "(needs the administrator run)"; fi
		ioreg -l -w0 -p IOService -r -c AppleACPIPlatformExpert -d 1 2>/dev/null | grep -q '"DMAR"' || {      # cp16: judged on both logs; "No DMAR ACPI table" is no proof of one
			if printf '%s\n%s\n' "$CC_VL" "$CC_X" | LC_ALL=C grep -i dmar | LC_ALL=C grep -q -i -v -E 'no dmar|not found'; then echo "(the registry lists no DMAR table, the lines above name one: VT-d is on in the firmware)"
			elif [ "$(id -u)" != 0 ]; then echo "(no DMAR table seen; whether VT-d is on is not known without the administrator run)"
			else echo "(no DMAR table found in ACPI: VT-d is off in the firmware, or OpenCore drops the table)"; fi; }
	} > vtd-vtx.txt 2>&1
	return 0
}

# cc_patchstate [dir]: root-patch state, read-only (OCLP thread: legacypatch INTEGRATION-CONTRACT 51d7ce7c s8.3, UI-CONTRACT
# s6). Only the read-only verbs: status --json, validate, detect, kdk-local find. Whatever isn't on this system is skipped
# with a plain line; 11+ only commands are skipped before Darwin 20.
cc_patchstate() {
	CC_PD="${1:-root-patches}"; mkdir -p "$CC_PD"; CC_LPD="/Library/Application Support/LegacyPatch"
	{
		CC_LPE=""; CC_PB="Library/PreferencePanes/AspireSMC.prefPane/Contents/Resources/LegacyPatch.bundle/Contents/MacOS/legacypatch"
		for CC_X in "$CC_LPD/legacypatch" "$CC_LPD/bin/legacypatch" "/$CC_PB" \
			"$(eval echo "~$(stat -f %Su /dev/console 2>/dev/null)" 2>/dev/null)/$CC_PB"; do [ -x "$CC_X" ] && { CC_LPE=$CC_X; break; }; done
		if [ -n "$CC_LPE" ]; then
			CC_LDA=""; CC_X=${CC_LPE%/*}; [ -f "$CC_X/lpdata.txt" ] || CC_X="${CC_X%/*}/Resources"   # as Collect Logs 1.0.16
			[ -f "$CC_X/lpdata.txt" ] && CC_LDA="--data $CC_X/lpdata.txt"
			echo "engine: $CC_LPE ${CC_LDA:+($CC_LDA)}"
			for CC_X in "status --json" validate detect; do
				echo "== legacypatch $CC_X"; cc_limit 120 "$CC_LPE" $CC_X ${CC_LDA:+--data} ${CC_LDA:+"${CC_LDA#--data }"}; echo
			done
		else echo "== legacypatch: not installed here ($CC_LPD)"; echo; fi
		if [ -x "$CC_LPD/kdk-local.command" ]; then echo "== kdk-local.command find"; cc_limit 120 "$CC_LPD/kdk-local.command" find; echo; fi
		echo "== csrutil status"; if command -v csrutil >/dev/null 2>&1; then csrutil status 2>&1; else echo "(no csrutil before 10.11)"; fi
		if [ "$CC_DARWIN" -ge 20 ]; then
			echo; echo "== csrutil authenticated-root status"; csrutil authenticated-root status 2>&1
			echo; echo "== diskutil apfs listSnapshots /"; cc_limit 60 diskutil apfs listSnapshots /
		fi
		echo; echo "== bless --info /"; bless --info / 2>&1
		echo; echo "== /Library/Developer/KDKs"; ls -l /Library/Developer/KDKs 2>/dev/null || echo "(none)"
		echo; echo "== AMFIPass"; cc_kgrep -i amfipass; case $? in 0|2) ;; *) echo "(not loaded)" ;; esac
		if [ "$CC_DARWIN" -ge 20 ]; then echo; echo "== kmutil showloaded --list-only"; cc_limit 90 kmutil showloaded --list-only; fi
		CC_CU=$(stat -f %Su /dev/console 2>/dev/null)
		echo; echo "== Moraea / Amy keys in the user's global defaults"
		if [ -n "$CC_CU" ] && [ "$CC_CU" != root ] && [ "$(id -u)" = 0 ]; then
			sudo -u "$CC_CU" defaults read -g 2>/dev/null | grep -i -E 'moraea|amy' || echo "(none)"
		else defaults read -g 2>/dev/null | grep -i -E 'moraea|amy' || echo "(none)"; fi
	} > "$CC_PD/patch-state.txt" 2>&1
	for CC_X in "/Library/Logs/LegacyPatch.log" "$CC_LPD/wanted.txt" "$CC_LPD/last-auto.txt" \
		"/Library/Preferences/org.aspire5920g.legacypatch.plist" "/System/Library/CoreServices/OpenCore-Legacy-Patcher.plist"; do
		[ -f "$CC_X" ] || continue
		case "$CC_X" in *.log) tail -n 4000 "$CC_X" > "$CC_PD/${CC_X##*/}" 2>/dev/null ;;
			*.plist) plutil -convert xml1 -o "$CC_PD/${CC_X##*/}" "$CC_X" 2>/dev/null || cp "$CC_X" "$CC_PD/" 2>/dev/null ;;
			*) cp "$CC_X" "$CC_PD/" 2>/dev/null ;; esac
	done
	return 0
}

# cc_nvweb [file]: NVIDIA Web Driver switch state (nvweb-1 UI-CONTRACT): the script's read-only `status` (as root it adds
# config_on / config, the real switch state; on_this_boot is the nvram view), plus nvram nvda_drv and loaded drivers.
cc_nvweb() {
	{
		CC_NV=""; for CC_X in "/Library/Application Support/Acer5920G/nvidia-webdriver/nvidia-webdriver.command" \
			"${CC_EXTRAS:-/nonexistent}/nvidia-webdriver/nvidia-webdriver.command"; do [ -f "$CC_X" ] && { CC_NV=$CC_X; break; }; done
		if [ -n "$CC_NV" ]; then echo "== $CC_NV status"; cc_limit 60 /bin/bash "$CC_NV" status
		else echo "== nvidia-webdriver.command: not installed here"; fi
		echo; echo "== nvram nvda_drv"; nvram nvda_drv 2>&1
		echo; echo "== loaded NVIDIA drivers"; cc_kgrep -i -E 'nvda|geforce|nvidia'; case $? in 0|2) ;; *) echo "(none)" ;; esac
	} > "${1:-nvidia-webdriver.txt}" 2>&1
	return 0
}

# cc_pods <file> (cp45a, cp45b): the AirPods as our menu app logged them (AspireSMC: AirPods: ...), one line per drop with its length and what the app
# knew, then their volume, sound quality and connection lines. Only the app's own fixed sentences: nothing that can name a device or a network
CC_PODSP='
my %mon; @mon{qw(Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec)} = (0 .. 11); my @cum = (0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334); my (@d, @k, $o, %n, @len, %why);
sub sec { my $t = shift; $t =~ /^(?:([A-Z][a-z][a-z]) +(\d+)|\d+-(\d+)-(\d+)) (\d+):(\d+):(\d+)/ or return 0; my ($m, $d) = defined $1 ? ($mon{$1}, $2) : ($3 - 1, $4); (($cum[$m || 0] + $d) * 24 + $5) * 3600 + $6 * 60 + $7 }
while (<STDIN>) { next unless /^([A-Z][a-z][a-z] [ \d]\d \d\d:\d\d:\d\d|\d{4}-\d\d-\d\d \d\d:\d\d:\d\d).*?(?:AspireSMC|LegacySMC): AirPods: (.*)/; my ($t, $m) = ($1, $2); $m =~ s/\s+$//;
	if ($m =~ /^the link went after (\d+) s, (.*?) \((.*)\); connecting by itself waits (\d+) min/) { my ($s, $c, $w, $h) = ($1, $2, $3, $4); $w =~ s/^reason not reported by OS X; //;
		$n{all}++; $n{$s < 60 ? "a" : $s < 300 ? "b" : "c"}++; $n{early}++ if $c =~ /^(\d+) s after/ && $1 <= 45; $n{play}++ if $w =~ /playing for|while playing/; $n{other}++ if $w =~ /[1-9]\d* other device/; $n{weak}++ if $w =~ /signal weak/; push @len, $s; $why{$_}++ for map { my $x = $_; $x =~ s/^last heard \d+ s ago$//; $x =~ s/^playing for \d+ s$/playing/; $x =~ s/^([1-9]\d*) other device.*had the sound.*/another device on them had the sound/; $x =~ s/^[1-9]\d* other device.*/another device on them, without the sound/; $x =~ s/^0 other device.*/no other device on them/; $x eq "" ? () : $x } split /, /, $w; push @d, $o = [$t, "connected for $s s ($c); $w", ""]; next }
	if ($o && $o->[2] eq "" && $m =~ /^(control channel open to|connected again|back \d+ s after)/) { my $x = sec($t) - sec($o->[0]); $o->[2] = $x >= 0 && $x < 86400 ? "; back after $x s" : "" }
	$m =~ s/^(control channel open to) .*/$1 the AirPods/;
	$n{here}++ if $m =~ /^connecting to the AirPods because sound started here/; $n{took}++ if $m =~ / took them/;
	$m =~ s/(sound output moved (?:from|to)|to) (?!the AirPods|the built-in output|another output|their |go back)(.{1,60}?) (to the AirPods|first|\()/$1 another output $3/ if $m =~ /sound output moved/;
	push @k, "$t $m" if $m =~ /^(their own volume |their volume channel |they do not let this laptop set|no answer about their own volume|OS X.s own remote control program has|volume (?:\d+ %|put back)|settings here: |SBC bit pool |busy 2\.4 GHz|the last \d+ connections ended|sound output |back, (?:and they were the sound output|but )|put in, |asked for here, |set up as headphones|no stereo sound device for them|no sound device for them|registering their |the stereo sound driver was refused|sound only for |(?:the )?(?:another device|iPhone|iPad|Mac|Apple Watch|Apple TV|Apple Vision Pro)(?: for a call)? took them|disconnected \(|disconnecting|control channel |signal (?:good|fair|weak) |sound source is now |playback to them |hand-off this session|connecting to the AirPods |connected again |back \d+ s |15 s of sound|Apple.s stereo driver|their stereo sound device|stereo sound |3 tries in a row|the AirPods .{3,40} after \d+ min|Bluetooth (?:is back|went off|not ready)|they went while|a write to the control|the system |macOS |OS X )/ }
print "drops: ", $n{all} || 0, "\n"; printf("  under a minute %d, 1 to 5 minutes %d, longer %d; within 45 s of the control channel opening %d; while playing %d; with another device connected to them %d; weak signal %d\n", map { $_ || 0 } @n{qw(a b c early play other weak)}) if $n{all};
if (@len) { my @s = sort { $a <=> $b } @len; print "  middle length: $s[int(@s / 2)] s\n  what the app saw, how often: ", join("; ", map { "$_: $why{$_}" } sort { $why{$b} <=> $why{$a} || $a cmp $b } keys %why), "\n" }
print "asked back because sound started here: ", $n{here} || 0, "; taken by another device: ", $n{took} || 0, "\n";
@d = @d[-40 .. -1] if @d > 40; print "  $_->[0] $_->[1]$_->[2]\n" for @d; my $x = @k; @k = @k[-120 .. -1] if @k > 120; print "volume, sound quality and connection lines: $x", $x > 120 ? ", the newest 120" : "", "\n"; print "  $_\n" for @k;'
cc_pods() { if [ -x /usr/bin/perl ]; then LC_ALL=C /usr/bin/perl -e "$CC_PODSP" < "$1"; else echo "(no /usr/bin/perl here)"; fi; }

# cc_eco [file] (cp45a; on request): one row per Apple
# feature: does this system have it, is it on, what the log shows of it, then its lines. Log lines go through a closed list of words, so no
# device, person, account, number or file can be in them; kept besides words: error codes. No keys or account names are read, only yes / no
CC_ECOF='AirDrop|11|sharingd
AirPlay and Screen Mirroring|12|AirPlayXPCHelper AirPlayUIAgent
AirPods and Bluetooth sound|9|bluetoothd blued bluetoothaudiod audioaccessoryd
Messages|12|imagent
FaceTime and phone calls|10|callservicesd avconferenced IMAVAgent
Handoff|14|useractivityd
Universal Clipboard|16|useractivityd
Instant Hotspot|14|sharingd
Auto Unlock with Apple Watch|16|sharingd
iCloud Drive|14|bird cloudd
Find My|15|searchpartyd findmydeviced
Home|18|homed
Continuity Camera|18|ContinuityCaptureAgent
Sidecar|19|SidecarRelay
Universal Control|21|UniversalControl
AirPlay to this computer|21|AirPlayXPCHelper
iPhone Mirroring|24|
Apple account and push|11|apsd identityservicesd akd'
CC_ECOP='
my %w = map { $_ => 1 } qw(airdrop airplay airpods sidecar handoff continuity universal control clipboard pasteboard hotspot tethering camera unlock auto watch mirroring mirror
 message messages delivered delivery facetime call calls incoming outgoing ring ringing answer answered hangup ended relay registration register registered unregistered activation activate
 activated deactivate deactivated active inactive account signed push token courier keepalive home accessory accessories findmy beacon drive upload download uploading downloading sync synced syncing
 failed failure fail error errors not timed out timeout send sending sent receive receiving received connect connecting connected connection connections disconnect disconnected disconnecting
 invalidate invalidated interrupted cancel cancelled canceled start started starting stop stopped ready waiting finished completed complete discover discovered discovery browse resolve resolved
 advertise advertising scan scanning peer bonjour quic tls handshake pair pairing paired unpaired verify verified auth authenticated authentication denied allowed refused rejected accept accepted
 declined trusted untrusted encrypted ble bluetooth wifi usb on off no yes found lost unavailable available supported unsupported enabled disabled enable disable missing added removed interface
 service session sessions listener server client request requested response reply link route routing unreachable reset network rssi low high quality latency encoder decoder video audio stream
 display virtual keyboard mouse pointer reconnect reconnecting retry attempt nearby proximity range strength locked unlocked sleep wake channel transport wired wireless companion rapport sender
 receiver sink source capture payload hevc h264 h265 codec fps drop dropped stall stalled lag jitter loss packet packets rate state changed transition heartbeat alive teardown terminated closed
 open opened abort aborted busy pending suspended resumed idle invalid expired unknown unable identity awdl awdl0 llw0 p2p setup select selected endpoint password ntp timing microphone speaker
 volume absolute mute muted a2dp hfp hsp sco avrcp avdtp aacp aac sbc l2cap rfcomm headset headphones bitpool underrun overflow glitch dropout buffer retransmit supervision role switch master
 slave encryption key ear case bud left right automatic switching owner ownership profile playback play playing paused pause resume default output input reason status everyone contacts only
 ask is with by from to for after before because);
my @f = split(/\n/, shift); my (%i, %min, @n); for (@f) { my ($a, $b) = split /\|/; $i{$a} = @n; push @n, $a; $min{$a} = $b }
my (%c, %e, %a, %z, %l, $k); $k = 0;
sub feat { my ($p, $g, $m) = @_;
	return "AirPods and Bluetooth sound" if $p =~ /^(bluetoothd|blued|bluetoothaudiod|audioaccessoryd|coreaudiod|BluetoothAudioAgent|kernel|AspireSMC|LegacySMC|XPSSMC.*)$/;
	return "iPhone Mirroring" if "$p $g" =~ /iPhone Mirroring|ScreenContinuity/;
	return "AirPlay to this computer" if "$p $g $m" =~ /airplay ?receiver|receiver ?server/i && $p =~ /AirPlay|ControlCenter/;
	return "AirPlay and Screen Mirroring" if "$p $g" =~ /AirPlay|coremedia/i;
	return "Universal Control" if "$p $g" =~ /universal ?control/i;
	return "Sidecar" if "$p $g $m" =~ /sidecar/i;
	return "Continuity Camera" if "$p $g $m" =~ /continuity ?(capture|camera)/i;
	return "Auto Unlock with Apple Watch" if "$g $m" =~ /auto ?unlock/i;
	return "Instant Hotspot" if "$g $m" =~ /hotspot|tethering/i;
	return "AirDrop" if "$p $g $m" =~ /airdrop|wifip2pd/i;
	return "Universal Clipboard" if "$g $m" =~ /pasteboard|clipboard/i;
	return "Handoff" if "$p $g $m" =~ /useractivity|handoff/i;
	return "FaceTime and phone calls" if $p =~ /^(callservicesd|avconferenced|IMAVAgent|FaceTime|Phone)$/;
	return "Messages" if $p =~ /^(imagent|Messages|iChat|iChatAgent)$/;
	return "iCloud Drive" if $p =~ /^(bird|cloudd|ubd)$/; return "Home" if $p eq "homed"; return "Find My" if $p =~ /^(searchpartyd|findmydeviced)$/;
	return "Apple account and push" if $p =~ /^(apsd|identityservicesd|akd|accountsd)$/;
	return "" }
while (<STDIN>) { my ($t, $p, $m, $g) = ("", "", "", "");
	if (/^\d{4}-(\d\d-\d\d \d\d:\d\d:\d\d)\S*\s+\S+\s+([^\[\]]{1,60})\[\d+\]: ?(.*)/) { ($t, $p, $m) = ($1, $2, $3); $m =~ s/^\([^()]*\) *//; $g = $1 if $m =~ s/^\[([\w.]+:[\w. -]*)\] *// }
	elsif (/^([A-Z][a-z][a-z] [ \d]\d \d\d:\d\d:\d\d) \S+ ([^\[\]]{1,60})\[\d+\]: ?(.*)/) { ($t, $p, $m) = ($1, $2, $3); $p =~ s/^.*\.(?=\w+$)//; next if $p =~ /^(kernel|coreaudiod)$/ && $m !~ /bluetooth|a2dp|sco\b/i }
	else { next }
	$p =~ s/ +$//; my $q = feat($p, $g, $m); next if $q eq "" || !exists $i{$q};
	$c{$q}++; $a{$q} = $t unless $a{$q}; $z{$q} = $t; my $bad = $m =~ /error|fail|timed? ?out|denied|refused|reject|invalidat|lost|drop|disconnect|unreachable|underrun|(?<![\w-])-\d{4,5}\b/i ? 1 : 0; $e{$q} += $bad;
	$p = "another program" unless $p =~ /^(?:(?:AirPlay|Sidecar|ContinuityCapture|ScreenContinuity)\w*|UniversalControl|useractivityd|callservicesd|avconferenced|FaceTime|Phone|IMAVAgent|iPhone Mirroring|audioaccessoryd|blued|bluetoothd|bluetoothaudiod|BluetoothAudioAgent|coreaudiod|AirDropUIAgent|sharingd|imagent|Messages|iChat|iChatAgent|airportd|WiFiAgent|rapportd|loginwindow|apsd|identityservicesd|akd|accountsd|bird|cloudd|ubd|homed|searchpartyd|findmydeviced|kernel|Finder|AspireSMC|LegacySMC|XPSSMC)$/;
	my @o; while ($m =~ /((?<![A-Za-z])(?-i:Code=)(?:-\d{1,6}|\d{1,5})\b(?![ ,._-]\d)|(?<![A-Za-z])(?:error|state|status|reason)[ :=]+(?:-\d{1,6}|\d{1,5}|0x[0-9a-f]{1,8})\b(?![ ,._-]\d)|(?<![\w-])-\d{3,5}\b(?!-)|[A-Za-z0-9]+)/gi) { my $x = $1; push @o, $x if $x =~ /[ :=-]/ || $w{lc $x} }
	next unless @o > 1; my $l = "$p: " . join(" ", @o[0 .. ($#o > 23 ? 23 : $#o)]); 
	my $r = $l{$q}{$l}; $r = $l{$q}{$l} = [$t, $t, 0, $k++, $bad] unless $r; $r->[1] = $t; $r->[2]++ }
my $d = shift; print "== what the log shows\n"; for my $q (@n) { next if $min{$q} > $d; print "  $q: ", $c{$q} ? "$c{$q} lines, $a{$q} to $z{$q}, " . ($e{$q} || 0) . " about an error or a lost connection" : "nothing", "\n" }
for my $q (@n) { next unless $l{$q}; my @s = sort { $l{$q}{$a}[3] <=> $l{$q}{$b}[3] } keys %{$l{$q}}; print "\n== $q\n";
	for my $b (1, 0) { my @g = grep { $l{$q}{$_}[4] == $b } @s; my $x = @g; next unless $x; my $m = $b ? 60 : 30; @g = @g[map { int($_ * $x / $m) } 0 .. $m - 1] if $x > $m;
		print "  ", $b ? "errors and lost connections" : "the rest", $x > $m ? ", $m of $x, spread over the time" : "", ":\n"; for (@g) { my @r = @{$l{$q}{$_}}; print "  $r[0]", $r[2] > 1 ? " to $r[1], $r[2] times" : "", ": $_\n" } } }'
cc_eco() {
	CC_EU=$(stat -f %Su /dev/console 2>/dev/null); CC_ED=$(uname -r | LC_ALL=C cut -d. -f1); case "$CC_ED" in ''|*[!0-9]*) CC_ED=0 ;; esac
	ccu() { if [ "$(id -u)" = 0 ]; then case "$CC_EU" in ''|root) return 1 ;; esac; sudo -H -u "$CC_EU" "$@" 2>/dev/null < /dev/null; else "$@" 2>/dev/null < /dev/null; fi; }
	cch() { case "$1" in '') echo "on (not set)" ;; *) ccy "$1" ;; esac; }
	ccy() { case "$1" in 1|true|YES) echo on ;; 0|false|NO) echo off ;; '') echo "not set" ;; Everyone|"Contacts Only"|Off) echo "$1" ;; *) echo other ;; esac; }
	{
		echo "== Apple's features on this laptop: which ones this system has, and whether their part of the system runs now"
		CC_EP=$(ps -axc -o command 2>/dev/null)
		printf '%s\n' "$CC_ECOF" | while IFS='|' read -r CC_EN CC_EM CC_EX; do
			if [ "$CC_ED" -lt "$CC_EM" ]; then echo "  $CC_EN: this system is too old for it"; continue; fi
			CC_ER=""; for CC_X in $CC_EX; do printf '%s\n' "$CC_EP" | LC_ALL=C grep -q "^$CC_X *\$" && CC_ER="$CC_ER $CC_X"; done
			echo "  $CC_EN: has it$([ -z "$CC_EX" ] || { [ -n "$CC_ER" ] && echo ", running:$CC_ER" || echo ", not running now"; })"; done
		echo; echo "== switches"
		echo "  an Apple account is signed in: $(ccu defaults read MobileMeAccounts Accounts | LC_ALL=C grep -q AccountID && echo yes || echo no)"
		echo "  AirDrop, who can send here: $(ccy "$(ccu defaults read com.apple.sharingd DiscoverableMode)")"
		CC_X=com.apple.coreservices.useractivityd
		echo "  Handoff, sending: $(cch "$(ccu defaults -currentHost read $CC_X ActivityAdvertisingAllowed)"), receiving: $(cch "$(ccu defaults -currentHost read $CC_X ActivityReceivingAllowed)"), clipboard: $(cch "$(ccu defaults -currentHost read $CC_X ClipboardSharingEnabled)")"
		echo "  AirPlay to this computer: $(ccy "$(ccu defaults -currentHost read com.apple.controlcenter AirplayRecieverEnabled)")"      # Apple's own spelling
		echo "  Universal Control switched off by hand: $(ccy "$(ccu defaults -currentHost read com.apple.universalcontrol Disable)")"
		echo; echo "== what the radios can do, as macOS sees them"
		cc_limit 60 system_profiler SPBluetoothDataType 2>/dev/null | LC_ALL=C sed -n -E 's/^ *((Bluetooth Low Energy|Handoff|Instant Hot ?Spot|Hotspot|AirDrop|Auto Unlock) ?(Supported)?: (Yes|No|Supported|Not Supported)|LMP Version: [0-9.]+ ?\(?0x[0-9A-Fa-f]+\)?|Transport: [A-Za-z]+) *$/  Bluetooth: \1/p' | sort -u
		cc_limit 60 system_profiler SPAirPortDataType 2>/dev/null | LC_ALL=C sed -n -E '/Other Local|Current Network/q; s/^ *((AirDrop|Auto Unlock|AirPlay|Wake On Wireless|Supported PHY Modes): [A-Za-z0-9.\/ ]{1,40}) *$/  Wi-Fi: \1/p' | sort -u
		for CC_X in awdl0 llw0 p2p0; do echo "  $CC_X: $(ifconfig $CC_X 2>/dev/null | LC_ALL=C sed -n -E 's/^.*(flags=[^ ]*).*/\1/p; s/^[[:space:]]*(status: [a-z]+).*/\1/p' | tr '\n' ' ' | LC_ALL=C grep . || echo "not there")"; done
		for CC_X in ROM MLB; do echo "  $CC_X for Messages and FaceTime in NVRAM: $(nvram 4D1EDE05-38C7-4A6A-9CC6-4BCCA8B38C14:$CC_X > /dev/null 2>&1 && echo there || echo missing)"; done
		echo "  the first network port counts as built in (Messages needs it): $(cc_limit 60 ioreg -l -w0 2>/dev/null | LC_ALL=C awk '/<class /{b = n = 0} /"IOBuiltin" = Yes/{b = 1} /"BSD Name" = "en0"/{n = s = 1} b && n {y = 1} END {print s ? (y ? "yes" : "no") : "no en0"}')"
		echo
		if [ ! -x /usr/bin/perl ]; then echo "(no /usr/bin/perl here: the log lines can hold names, so none are copied)"
		elif [ -x /usr/bin/log ]; then
			echo "(the last 3 hours of the log)"
			CC_X='(process MATCHES "AirPlay.*|UniversalControl|Sidecar.*|useractivityd|ContinuityCapture.*|callservicesd|avconferenced|FaceTime|Phone|IMAVAgent|iPhone Mirroring|ScreenContinuity.*|audioaccessoryd|bluetoothaudiod|AirDropUIAgent|sharingd|imagent|Messages") OR (process == "bluetoothd" AND (eventMessage CONTAINS[c] "a2dp" OR eventMessage CONTAINS[c] "airpods" OR eventMessage CONTAINS[c] "aacp" OR eventMessage CONTAINS[c] "hfp" OR eventMessage CONTAINS[c] "avrcp" OR eventMessage CONTAINS[c] "disconnect")) OR (process == "coreaudiod" AND eventMessage CONTAINS[c] "bluetooth") OR ((process == "airportd" OR process == "WiFiAgent" OR process == "rapportd") AND eventMessage CONTAINS[c] "hotspot") OR (process == "loginwindow" AND eventMessage CONTAINS[c] "auto unlock") OR (process MATCHES "apsd|identityservicesd|akd|bird|cloudd|homed|searchpartyd|findmydeviced" AND (messageType == error OR messageType == fault))'
			cc_limit 240 /usr/bin/log show --last 3h --style syslog --predicate "$CC_X" 2>/dev/null | LC_ALL=C /usr/bin/perl -e "$CC_ECOP" "$CC_ECOF" "$CC_ED"
		else
			echo "(system.log, today's part)"
			tail -n 60000 /var/log/system.log 2>/dev/null | LC_ALL=C /usr/bin/perl -e "$CC_ECOP" "$CC_ECOF" "$CC_ED"
		fi
	} > "${1:-ecosystem.txt}" 2>&1
	return 0
}

# cc_devpicks [file] (devopts-5, device options thread): the card picks (NVRAM 7C436110:acer5920g-devices, "slot=opt ...")
# and the cards install-efi.command finds in this machine (its Y lines: "Y <slot> <option>", incl. "Y gpu <slug>"), so
# a bundle shows a picked-vs-fitted mismatch. E6230: install-e6230-efi.command `list devices` (same O/X lines). Read-only list call. As root, a copy not owned by root runs as the
# console user (never root-runs a user-writable script).
cc_devpicks() {
	{
		echo "== card picks (NVRAM acer5920g-devices)"
		nvram 7C436110-AB2A-4BBB-A880-FE41995C9F82:acer5920g-devices 2>/dev/null || nvram acer5920g-devices 2>/dev/null || echo "(none set)"
		CC_IE=""; CC_SD=$(cd "$(dirname "$0")" 2>/dev/null && pwd)
		for CC_X in "/Library/Application Support/Acer5920G/EFI-Installer/install-efi.command" "$CC_SD/install-efi.command" \
			"$CC_SD/../install-efi.command" "$CC_SD/../../install-efi.command" \
			"/Applications/Install E6230 EFI.app/Contents/Resources/payload/install-e6230-efi.command" \
			"$(eval echo "~$(stat -f %Su /dev/console 2>/dev/null)" 2>/dev/null)/Library/PreferencePanes/LegacySMC.prefPane/Contents/Resources/install-e6230-efi.command" \
			"/Library/PreferencePanes/LegacySMC.prefPane/Contents/Resources/install-e6230-efi.command" \
			"$CC_SD/install-e6230-efi.command" "$CC_SD/../install-e6230-efi.command" "$CC_SD/../../install-e6230-efi.command"; do
			[ -f "$CC_X" ] && { CC_IE=$CC_X; break; }; done   # E6230 places: e6230 thread 16 Dec (a copy older than 16 Dec has no list devices)
		echo; echo "== cards found in this machine (the EFI installer's device list: install-efi Y lines, E6230 X lines)"
		if [ -z "$CC_IE" ]; then echo "(no install-efi.command here: the package copy is not installed)"
		else
			echo "from: $CC_IE"; CC_CU=$(stat -f %Su /dev/console 2>/dev/null); CC_RU=""
			if [ "$(id -u)" = 0 ] && [ "$(stat -f %Su "$CC_IE" 2>/dev/null)" != root ]; then
				[ -n "$CC_CU" ] && [ "$CC_CU" != root ] && CC_RU=$CC_CU || { echo "(skipped: not owned by root and no console user)"; CC_IE=""; }
			fi
			if [ -n "$CC_IE" ]; then
				CC_IN=${CC_IE##*/}; CC_IA=""; CC_FL=Y; [ "$CC_IN" = install-e6230-efi.command ] && { CC_IA="list devices"; CC_FL=X; }   # found-card lines: install-efi Y, E6230 X
				# cp10e: the cd in a subshell. cp9 - cp10c ran it in the collector's own shell, so every later step wrote
				# into the EFI installer's folder (17 Dec 10.9.5: radio/ missing, "permission denied" as a user, and as
				# root the privacy pass over the whole installer folder that never ended)
				( cd "$(dirname "$CC_IE")" 2>/dev/null || exit 0
					if [ -n "$CC_RU" ]; then cc_limit 90 sudo -u "$CC_RU" /usr/bin/env EFI5920G_LIST=laptops /bin/bash "./$CC_IN" $CC_IA
					else cc_limit 90 /usr/bin/env EFI5920G_LIST=laptops /bin/bash "./$CC_IN" $CC_IA; fi
				) | grep -E "^$CC_FL	|^\(stopped" || echo "(no $CC_FL lines: nothing on this machine's card lists was found)"
			fi
		fi
	} > "${1:-devices.txt}" 2>&1
	return 0
}

# cc_crashlist: crashes/all-reports.txt (cp10v, asked by the XPS log thread): one summary per crash report of EVERY
# process in the last 7 days, newest first, so a fault of ours can be told from one of the whole machine. System, own and
# console user's DiagnosticReports (+ Retired) and, on 10.4 / 10.5, CrashReporter. cp10x (review cp10v): no folder from the
# home down may be a link or on another volume; as root a home is read with that user's rights; files are opened without
# following links or waiting on a FIFO and checked again once open (plain, one name, same file). Only the named fields are
# written: no paths outside /System, /usr, /Library, no UUIDs; the folders are "system" / "home of userN". .ips bodies are JSON (12+): JSON::PP, part of the system Perl there; .crash is plain text.
CC_CRPL='
use strict; $| = 1; my $t0 = time; my $js = eval { require JSON::PP; 1 };
sub cl { my ($s, $n) = @_; $s = "" unless defined $s; $s = "" if ref $s; utf8::encode($s) if utf8::is_utf8($s);
	$s =~ s/[\x00-\x1f\x7f]+/ /g; $s =~ s/^ +| +$//g; $s =~ s#/Users/[^/ ]+#/Users/(user)#g; return length($s) > $n ? substr($s, 0, $n) . "..." : $s; }
# fr: free text (termination, subtype): cut before the dyld path lists, no UUIDs, a path outside /System /usr /Library ends it
sub fr { my ($s, $n) = @_; $s = cl($s, 4000); $s =~ s/\s*\b(?:Referenced from|Reason)\s*:.*$//s; $s =~ s/[0-9A-Fa-f]{8}-(?:[0-9A-Fa-f]{4}-){3}[0-9A-Fa-f]{12}/(uuid)/g;
	$s =~ s{(^|[^\w@.\-/])(~?/+(?:(?!(?:System|usr|Library)/)|\S*\.\.).*)$}{$1(path)}s; $s =~ s{/(?:Users|Volumes|home)/.*$}{/(path)}s; return cl($s, $n); }
sub sy { my $s = cl($_[0], 200); $s =~ tr/:=/\001\002/; return $s; }      # symbols: Query::run is no search (cc_crashlist turns them back)
my $nf = eval { require Fcntl; Fcntl::O_NOFOLLOW() } || 0x100; my $nb = eval { Fcntl::O_NONBLOCK() } || 4;
sub rd { my ($p, $dev, $ino) = @_; my $fh; sysopen($fh, $p, $nf | $nb) or return; my @s = stat($fh);
	return unless @s && -f _ && $s[3] == 1 && $s[0] == $dev && $s[1] == $ino && $s[7] <= 16777216; binmode $fh;
	my ($t, $n) = ("", 0); while (length $t <= 16777216 && ($n = sysread($fh, $t, 1048576, length $t))) { } close $fh; return $t; }
my ($u0, $g0) = ($>, $));
sub as { my $u = shift; if ($u0 != 0) { return 1; } $> = 0; $) = $g0; return 1 if $u == 0; my $g = (getpwuid($u))[3]; return 0 unless defined $g;
	$) = "$g $g"; $> = $u; return $> == $u; }
my %h; my $chome = eval { (getpwuid((stat("/dev/console"))[4]))[7] }; my $shome = $ENV{SUDO_USER} ? eval { (getpwnam($ENV{SUDO_USER}))[7] } : "";
my (@f, %n, $hn, $c300); my %un = map { my @x = split /\t/, $_, 2; $x[1] => $x[0] } grep { /\t/ } split /\n/, ($ENV{CC_UT} || ""); my $now = time;
print "# crash reports of every process, last 7 days, newest first (summaries only). A corpse in the kernel log without a line\n# here left no report, or one skipped below: a wrong clock (flat battery) dates reports wrong. Folders:\n";
for my $r ("", grep { defined && length && $_ ne "/" && !$h{$_}++ } ($ENV{HOME}, $shome, $chome)) {
	my ($ho) = $r =~ m{([^/]+)/*$}; my $lb = !length $r ? "system" : $un{$ho} ? "home of user$un{$ho}" : "home " . ++$hn; my $b = length $r ? $r : "/Library"; my @hs = lstat($b); next unless @hs; if (!-d _) { print "#   $lb: not read (its folder is a link)\n"; next; }
	my $uid = length $r ? $hs[4] : 0; unless (as($uid)) { print "#   $lb: not read (no rights of its user)\n"; next; }
	for my $q (["DiagnosticReports"], ["DiagnosticReports", "Retired"], ["CrashReporter"]) { my ($d, $ok) = ($b, 1);
		for my $x ((length $r ? "Library" : ()), "Logs", @$q) { $d .= "/$x"; my @s = lstat($d); if (!@s) { $ok = 0; last; }
			if (!-d _ || $s[0] != $hs[0]) { $ok = -1; last; } }
		my $l = "$lb " . join("/", @$q); if ($ok < 0) { print "#   $l: not read (a link or another volume)\n"; next; } next unless $ok;
		my $dh; unless (opendir($dh, $d)) { print "#   $l: not readable by this user\n"; next; }
		my ($c, $old, $fut, $odd) = (0, 0, 0, 0);
		for my $e (readdir $dh) { next unless $e =~ /\.(ips|crash|crash\.log)$/; my $p = "$d/$e"; my @s = lstat($p); next unless @s;
			if (!-f _ || $s[3] != 1 || $s[0] != $hs[0]) { $odd++; next; } if ($now - $s[9] >= 7 * 86400) { $old++; next; }
			my $fd = $s[9] - $now > 86400; $fut++ if $fd; push @f, [$s[9], $p, $e, $s[7], $uid, $s[0], $s[1], $fd]; $c++; }
		closedir $dh; print "#   $l: $c listed", ($fut ? " ($fut dated in the future)" : ""), ($old ? ", $old older skipped" : ""), ($odd ? ", $odd links or odd files skipped" : ""), "\n"; } }
@f = sort { $b->[0] <=> $a->[0] } @f; print "# ", scalar(@f), " reports", (@f > 300 ? ", the newest 300 below" : ""), "\n\n";
$#f = 299 if @f > 300;
for my $r (@f) { my ($mt, $p, $e, $sz, $uid, $dev, $ino, $fd) = @$r; my ($proc, $when, $type, $sub, $term, $th, $kind, @fr, @ex) = ("", "", "", "", "", "", "");
	my @l = localtime($mt); my $mw = sprintf("%04d-%02d-%02d %02d:%02d:%02d", $l[5] + 1900, $l[4] + 1, @l[3, 2, 1, 0]);
	my $t = as($uid) ? rd($p, $dev, $ino) : undef; $kind = "not read" . ($sz > 16777216 ? ": over 16 MB" : "") unless defined $t; $t = "" unless defined $t;
	if ($e =~ /\.ips$/ && $t =~ /^\s*\{/) { my ($a, $b) = split(/\n/, $t, 2); my $bt = $a =~ /"bug_type"\s*:\s*"?(\d+)/ ? $1 : "?";
		$proc = $1 if $a =~ /"app_name"\s*:\s*"([^"]*)"/ || $a =~ /"name"\s*:\s*"([^"]*)"/; $when = $1 if $a =~ /"timestamp"\s*:\s*"([^"]*)"/;
		$kind = "bug_type $bt" . ($bt eq "309" ? "" : $bt eq "298" ? " (memory pressure, not a crash)" : " (not a plain crash)");
		my $j; if ($b && $b =~ /^\s*\{/ && ($bt eq "309" || $bt eq "109")) {
			if (!$js) { $kind .= ", no JSON::PP: first line only"; } elsif (time - $t0 > 100) { $kind .= ", out of time: first line only"; }
			else { $j = eval { JSON::PP->new->utf8->decode($b) }; $kind .= ", body not readable" unless ref $j eq "HASH"; } }
		else { $t = $b || ""; }
		if (ref $j eq "HASH") { $t = ""; $proc = $j->{procName} || $proc; $when = $j->{captureTime} || $when;
			my $x = ref $j->{exception} eq "HASH" ? $j->{exception} : {}; my $m = ref $j->{termination} eq "HASH" ? $j->{termination} : {};
			$type = join(" ", grep { length } cl($x->{type}, 60), $x->{signal} ? "(" . cl($x->{signal}, 40) . ")" : ""); $sub = $x->{subtype} || $x->{codes} || "";
			$term = join(" ", grep { length } cl($m->{namespace}, 40), cl($m->{code}, 40), fr($m->{indicator}, 100), $m->{byProc} ? "by " . cl($m->{byProc}, 60) : "",
				ref $m->{reasons} eq "ARRAY" ? map { fr($_, 200) } grep { defined && !ref } @{$m->{reasons}} : ());
			my $im = ref $j->{usedImages} eq "ARRAY" ? $j->{usedImages} : [];
			my $fl = sub { my ($q, $c) = @_; my @o; for my $y (ref $q eq "ARRAY" ? @$q : ()) { last if @o >= $c; next unless ref $y eq "HASH";
				my $i = $y->{imageIndex}; my $g = defined $i && $i =~ /^\d+$/ && ref $im->[$i] eq "HASH" ? $im->[$i]{name} : ""; 
				push @o, (cl($g, 80) || "???") . "  " . (defined $y->{symbol} ? sy($y->{symbol}) . " + " . ($y->{symbolLocation} || 0) : "+ " . ($y->{imageOffset} || 0)); } return @o; };
			$th = $j->{faultingThread}; my $ts = $j->{threads}; my $q = defined $th && $th =~ /^\d+$/ && ref $ts eq "ARRAY" && ref $ts->[$th] eq "HASH" ? $ts->[$th]{frames} : undef;
			@fr = $fl->($q, 3); @fr = $fl->($q, 7) if grep { /abort|pthread_kill/ } @fr; @ex = $fl->($j->{lastExceptionBacktrace}, 15); } }
	if (length $t && !($kind =~ /bug_type/ && $t =~ /^\s*\{/)) {
		$t =~ s/\r\n?/\n/g; $t = (grep { /Thread \d+ Crashed/ } split(/^\*{8,}$/m, $t))[-1] || $t;      # 10.4 / 10.5: one file per program, last report
		my $g = sub { my $k = shift; return $t =~ /^$k:[ \t]*(.+)$/m ? $1 : ""; };
		($proc = $g->("Process") || $g->("Command") || $proc) =~ s/\s*\[\d+\]\s*$//; $when = $g->("Date/Time") || $when;
		$type = $g->("Exception Type") || $g->("Exception"); $sub = $g->("Exception Subtype") || $g->("Exception Codes") || $g->("Codes");
		$term = join("; ", grep { length } fr($g->("Termination Reason"), 200), fr($g->("Termination Signal"), 100));
		my $fl = sub { my ($s, $c) = @_; my @o; for (split(/\n/, $s)) { last if @o >= $c; next unless /^\d+\s+(.+?)\s+(0x[0-9a-fA-F]+)\s*(.*)$/; push @o, cl($1, 80) . "  " . sy($3); } return @o; };
		if ($t =~ /^Thread (\d+) Crashed:.*\n((?:\d+\s.*\n?)+)/m) { $th = $1; my $s = $2; @fr = $fl->($s, 3); @fr = $fl->($s, 7) if grep { /abort|pthread_kill/ } @fr; }
		@ex = $fl->($1, 15) if $t =~ /^(?:Application Specific Backtrace \d+|Last Exception Backtrace):.*\n((?:\d+\s.*\n?)+)/m; }
	unless (length $proc) { ($proc = $e) =~ s/[-_]\d{4}-\d\d-\d\d-\d{6}.*$//; $proc =~ s/\.(ips|crash|crash\.log)$//; }
	$proc = cl($proc, 80); $n{$proc}++; $e =~ s/(_\d{4}-\d\d-\d\d-\d{6})(-\d+)?_.*(\.crash\.log|\.crash|\.ips)$/$1 . ($2 || "") . $3/e;      # the text names end in the host name
	print "== ", cl($e, 160), "\n   process:     $proc", ($kind ? "  [$kind]" : ""), "\n   time:        ", cl($when, 60) || $mw, ($fd ? "  (file dated in the future: $mw)" : ""), "\n";
	print "   exception:   ", fr($type, 120), "\n" if $type; print "   subtype:     ", fr($sub, 200), "\n" if $sub; print "   termination: ", cl($term, 500), "\n" if $term;
	print "   thread ", cl($th, 8), " crashed:\n", map { "      $_\n" } @fr if @fr; print "   exception thrown at:\n", map { "      $_\n" } @ex if @ex; print "\n"; }
print "# reports per process\n", map { sprintf("%5d  %s\n", $n{$_}, $_) } sort { $n{$b} <=> $n{$a} || $a cmp $b } keys %n;
'
cc_crashlist() {
	mkdir -p crashes
	cc_users; if [ -x /usr/bin/perl ]; then /usr/bin/perl -e "$CC_CRPL" 2>/dev/null | cc_vtscrub | LC_ALL=C tr '\001\002' ':=' > crashes/all-reports.txt
	else   # no Perl (a later macOS may drop it): the names at least
		{ echo "# no /usr/bin/perl here: names of the crash reports of the last 7 days only"
		  for CC_CD in /Library "$HOME/Library"; do
			[ -L "$CC_CD" ] || [ -L "$CC_CD/Logs" ] || [ -L "$CC_CD/Logs/DiagnosticReports" ] || [ ! -d "$CC_CD/Logs/DiagnosticReports" ] && continue
			find "$CC_CD/Logs/DiagnosticReports" -xdev -type f \( -name "*.ips" -o -name "*.crash" \) -mtime -7 2>/dev/null
		  done | LC_ALL=C sed -E 's#.*/##; s#(_[0-9]{4}-[0-9]{2}-[0-9]{2}-[0-9]{6}(-[0-9]+)?)_.*(\.crash\.log|\.crash|\.ips)$#\1\3#'
		} | cc_vtscrub > crashes/all-reports.txt
	fi
	return 0
}

# cc_extra_apps_log [dir]: the Extra Apps & Tools log (install-extra-apps.command writes /Library/Logs/Acer5920G/
# install-extra-apps.log on every machine it runs on, XPS and E6230 too). Acer collect-boot-logs already copies that
# whole folder into installers/; this is for the collectors that don't. Skipped when the copy is already there.
cc_extra_apps_log() {
	CC_XD="${1:-installers}"; CC_XL=/Library/Logs/Acer5920G/install-extra-apps.log
	if [ -f "$CC_XL" ] && [ ! -f "$CC_XD/install-extra-apps.log" ]; then
		mkdir -p "$CC_XD"; cat "$CC_XL" > "$CC_XD/install-extra-apps.log" 2>/dev/null || sudo -n cat "$CC_XL" > "$CC_XD/install-extra-apps.log" 2>/dev/null
	fi
	# cp14 (extras-apps-19d): root writes here instead when that folder or file is a link or is not root's; both can exist
	CC_XL=/private/var/log/install-extra-apps.log
	[ -f "$CC_XL" ] && [ ! -L "$CC_XL" ] && { mkdir -p "$CC_XD"; cat "$CC_XL" > "$CC_XD/install-extra-apps-varlog.log" 2>/dev/null || echo "$CC_XL is there but could not be read" > "$CC_XD/install-extra-apps-varlog.log"; }
	cc_rootmode "$CC_XD"; cc_vacuumtube "$CC_XD"      # cp10m: root mode first (quick), then the slower VacuumTube data
	return 0
}
# cc_rootmode <dir>: the mode of / (rootfix1 thread, 17 Dec: Collect Logs on 10.9.5 refused to run after / lost its
# sticky bit, and no bundle showed it). <dir>/root-folder.txt holds ls -ldn / (plus ls -lde / when it shows + or @),
# and Collect Logs' /Library/Logs/Acer5920G/root-folder-repair.log is copied when present and not there yet.
cc_rootmode() {
	mkdir -p "$1"; CC_RM=$(/bin/ls -ldn / 2>&1)
	{ echo "$CC_RM"; case "$CC_RM" in ??????????[+@]*) /bin/ls -lde / 2>&1 ;; esac
	  echo "(expected on 10.4-10.14: drwxrwxr-t 0 80 = root:admin 1775; 10.15+ system volumes differ)"
	} > "$1/root-folder.txt" 2>&1
	CC_RL=/Library/Logs/Acer5920G/root-folder-repair.log
	[ -f "$CC_RL" ] && [ ! -f "$1/root-folder-repair.log" ] && cat "$CC_RL" > "$1/root-folder-repair.log" 2>/dev/null
	return 0
}
# cc_vsafe <home> <file>: 0 only for a plain file (no link) under <home>/ owned by the home's owner with one hard link,
# and no link in any folder from the home down (cp10m review F1/VT2). Only a filter: the read itself goes through cc_vread.
cc_vsafe() {
	case "$2" in "$1"/*) ;; *) return 1 ;; esac
	[ -f "$2" ] && [ ! -L "$2" ] && [ ! -L "$1" ] || return 1
	CC_VS=${2%/*}
	while [ "$CC_VS" != "$1" ]; do [ -L "$CC_VS" ] && return 1; case "$CC_VS" in "$1"/*) CC_VS=${CC_VS%/*} ;; *) return 1 ;; esac; done
	[ "$(stat -f %u "$2" 2>/dev/null)" = "$(stat -f %u "$1" 2>/dev/null)" ] && [ "$(stat -f %l "$2" 2>/dev/null)" = 1 ]
}
# cc_vread <home> <command...>: runs the read as the home's owner when the collector is root (cp10n review S1: a file
# swapped after cc_vsafe is then opened with that user's own rights, never root's), under a 10 s limit (a FIFO swapped in
# can only stall it that long). sudo -u "#uid" works from 10.4's sudo 1.6 on; no -n (1.7+ only: root is never asked for a
# password anyway); the command's own error text is dropped so it never becomes file content (cp10o review S1).
cc_vread() {
	CC_VR=$(stat -f %u "$1" 2>/dev/null); shift
	if [ "$(id -u)" = 0 ]; then case "$CC_VR" in ''|0|*[!0-9]*) return 1 ;; esac
		cc_limit 10 /bin/sh -c 'sudo -u "$0" /bin/sh -c "\"\$@\" 2>/dev/null" cc_vread "$@" 2>/dev/null' "#$CC_VR" "$@" </dev/null      # sudo's own errors dropped too
	else cc_limit 10 /bin/sh -c '"$@" 2>/dev/null' cc_vread "$@" </dev/null; fi
}
# cc_vtscrub: stdin to stdout, for everything VacuumTube-related that is copied (log, crash reports, system log lines,
# config): web addresses cut to the host (googlevideo edge hidden), query strings and scheme-relative paths cut, title /
# author / channel / query / search / ids / text values (escapes included) and e-mail addresses [hidden], crash-report
# ids hidden, the sound output name hidden (except Built-in), home folder and volume names out of paths
cc_vtscrub() {
	LC_ALL=C sed -E \
		-e 's/(VacuumTube( Legacy)?[ \/](v|version )?)([0-9][.][0-9]{1,2}[.][0-9]{1,3})[.]([0-9]{1,3})([^0-9.]|$)/\1\4 (\5)\6/g' \
		-e 's#[a-z0-9]+---sn-[a-z0-9-]+\.googlevideo\.com#edge.googlevideo.com#g' \
		-e 's,([A-Za-z][A-Za-z0-9+.-]*://[^/?# "<>]+)[^ "<>]*,\1/...,g' \
		-e 's#([ "=(])(//[^/ "<>]+)/[^ "<>]*#\1\2/...#g' \
		-e 's#(/[A-Za-z0-9_./-]*)\?[^ "<>]*#\1?...#g' \
		-e 's#(^|[^A-Za-z0-9._/-])(([a-z0-9-]+\.)*(youtube|googlevideo|ytimg|google|ggpht|googleapis)\.com)/[^ "<>]*#\1\2/...#g' \
		-e 's#([Tt]itle|[Aa]uthor|[Cc]hannel|[Qq]uery|[Ss]earch|[Vv]ideo_?[Ii]d|[Cc]hannel_?[Ii]d|[Pp]laylist_?[Ii]d|[Ee]mail|docid|cpn|simpleText|[Tt]ext|label)(\\?"?[ ]*[:=][ ]*)\\?"([^"\\]|\\.)*\\?"#\1\2"[hidden]"#g' \
		-e 's#(^|[^A-Za-z])([Ss]ponsor[Bb]lock_?[Uu][Uu][Ii][Dd]|[Uu]ser_?[Ii][Dd]|[Aa]ccess_?[Tt]oken|[Rr]efresh_?[Tt]oken|[Tt]oken)(\\?"?[ ]*[:=][ ]*)(\\?")([^"\\]|\\.)*\\?"#\1\2\3\4[hidden]\4#g' \
		-e 's#(^|[^A-Za-z])([Ss]ponsor[Bb]lock_?[Uu][Uu][Ii][Dd]|[Uu]ser_?[Ii][Dd]|[Aa]ccess_?[Tt]oken|[Rr]efresh_?[Tt]oken|[Tt]oken)(\\?")([ ]*:[ ]*)[A-Za-z0-9._~+/=-]+#\1\2\3\4\3[hidden]\3#g' \
		-e 's#(^|[^A-Za-z])([Ss]ponsor[Bb]lock_?[Uu][Uu][Ii][Dd]|[Uu]ser_?[Ii][Dd]|[Aa]ccess_?[Tt]oken|[Rr]efresh_?[Tt]oken|[Tt]oken)(\\?"?[ ]*[:=][ ]*)[A-Za-z0-9._~+/=-]+#\1\2\3[hidden]#g' \
		-e 's#(^|[[:blank:]"])([Tt]itle|[Aa]uthor|[Cc]hannel|[Qq]uery|[Ss]earch)([ ]*[:=][ ]*)[^]"}].*$#\1\2\3[hidden]#' \
		-e 's#((Anonymous|Sleep/Wake) UUID|Incident Identifier|CrashReporter Key|crashReporterKey|sleepWakeUUID|bootSessionUUID|incident(_id)?|deviceIdentifierForVendor)("?[ ]*[:=][ ]*"?)[0-9A-Fa-f-]+#\1\4[hidden]#g' \
		-e 's#[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z][A-Za-z]+#[email hidden]#g' \
		-e '/sound output( is now| changed)?:? (Built-in( Output| Speakers| Line Output| Digital Output)?|Internal Speakers|Headphones|External Headphones|Line Out|Digital Out|MacBook( Pro| Air)? Speakers)0?( at [0-9]+ Hz)?$|sound output changed0?$/!s#(sound output( is now| changed)?:? ).* (at [0-9]+ Hz)$#\1[hidden] \3#' \
		-e '/sound output( is now| changed)?:? (Built-in( Output| Speakers| Line Output| Digital Output)?|Internal Speakers|Headphones|External Headphones|Line Out|Digital Out|MacBook( Pro| Air)? Speakers)0?( at [0-9]+ Hz)?$|sound output changed0?$|sound output( is now| changed)?:? \[hidden\] at [0-9]+ Hz$/!s#(sound output( is now| changed)?:? ).*#\1[hidden]#' \
		-e 's#(audio output is now ).*: (no player|nothing playing|no video id|reloaded [^ ]* at [0-9]+s|reload failed: .*)$#\1[hidden]: \2#' \
		-e 's#(audio output is now \[hidden\]: reloaded )[^ ]*#\1[hidden]#' \
		-e '/audio output is now \[hidden\]: /!s#(audio output is now ).*#\1[hidden]#' \
		-e 's#(nothing is playing to ).* (while)#\1[hidden] \2#' \
		-e 's#(video ID|dislikes of|segments for) [A-Za-z0-9_-]+#\1 [hidden]#g' \
		-e 's#(\[Userstyles\] (Injected|Removed|Skipping disabled):).*#\1 [hidden]#' \
		-e 's#(\[Userstyles\] Toggle) .*(: (enabled|disabled))$#\1 [hidden]\2#' \
		-e 's#(\[Userstyles\] Failed to load) .*\.css#\1 [hidden]#' \
		-e 's#(a style sheet for ).*#\1[hidden]#' \
		-e 's#(youtu\.be|youtube\.com/(shorts|live|embed))/[A-Za-z0-9_-]+#\1/...#g' \
		-e 's#USER=[^ ;]+#USER=<user>#g' \
		-e 's#/Users/[^/ "]+/#~/#g' \
		-e 's#\\/Users\\/[^\\/ "]+\\/#~\\/#g' \
		-e 's#/Volumes/[^/]+/#/Volumes/(disk)/#g' \
		-e 's#/Volumes/[^/"]+$#/Volumes/(disk)#' \
		-e 's#\\/Volumes\\/([^"\\]|\\[^/])+\\/#\\/Volumes\\/(disk)\\/#g' \
		-e 's#\\/Volumes\\/([^"\\]|\\[^/])+"#\\/Volumes\\/(disk)"#g' \
		-e 's#/Volumes/[^/"()]+(["()])#/Volumes/(disk)\1#g' \
		-e 's#(\\?/Users\\?/)[A-Za-z0-9._-]+#\1(user)#g'
}
# cc_vtlines: system log lines about VacuumTube, stdin to stdout: dated first lines only, no sudo, no Now Playing, newest 400
cc_vtlines() {
	LC_ALL=C grep -a -E '^(20[0-9][0-9]-|[A-Z][a-z][a-z] +[0-9]+ |[(]stopped)' | LC_ALL=C grep -a -v -i -E 'COMMAND=|sudo\[|mediaremote|mediaplayer|now ?playing' | tail -n 400 | cc_vtscrub
}
# cp47a (on request): every account is user1, user2 ... in the whole zip, by its number (the first one made is
# user1), in every place that names one. $CC_UT = "number<TAB>short name" lines. The names themselves go in the privacy pass (cc_unames)
cc_users() { [ -z "${CC_UT:-}" ] || return 0
	CC_UT=$({ dscl . -list /Users UniqueID 2>/dev/null | LC_ALL=C awk '$2 >= 501 && $2 < 4000000000 && $1 !~ /^_/ { print $2 "\t" $1 }'
	  for CC_X in /Users/*; do case "${CC_X##*/}" in (Shared|Guest|'*') continue ;; esac
		[ -d "$CC_X/Library" ] && [ ! -L "$CC_X" ] && printf '4000000001\t%s\n' "${CC_X##*/}"; done
	  CC_X=$(stat -f %Su /dev/console 2>/dev/null); case "$CC_X" in (""|root|_*|loginwindow) ;; (*) printf '4000000002\t%s\n' "$CC_X" ;; esac
	} | LC_ALL=C sort -n | LC_ALL=C awk -F '\t' '!s[$2]++ { print ++n "\t" $2 }'); export CC_UT
}
cc_unum() {
	cc_users; printf '%s\n' "$CC_UT" | LC_ALL=C awk -F '\t' '$2 == ENVIRON["CC_UX"] { print $1; exit }'      # the number of account $CC_UX
}
# words the logs use themselves: as a name such a word only goes where a name stands
CC_UW=" jan feb mar apr jun jul aug sep oct nov dec mon tue wed thu fri ivy sandy ram rom lan pam usb nic bin sierra pascal maxwell kepler iris amber jasper boot power sound driver sleep radio monitor grace grant young king bell stone serial device files file check final share network step names lines removed typed privacy other macintosh imac ace admin administrator acer air amy angel apple archive art aspire bash black blue book bridges bug build builder bus case chip core cpu daemon dad data dell demo desktop dev developer disk don dot ed eve family field fields fox game gateway gray green guest hackintosh hidd home host hp inspiron intel ion jack jenkins jo key kit kernel lab lane laptop latitude library link little local lock log login logs long mac macbook macports main major mark max may me media mini mobile mom music my name net new nobody none office old owner page park pat pc peg phone photo photos pip port precision private pro public ray red root ruby runner sat server service shared short sky small snow start steps student studio sun support sys system tab temp test tester the thinkpad tmp trace travis trip ty unknown update use user users video wall web white wifi will win work xcode xps "
cc_ucommon() { case "$CC_UW" in *" $(printf '%s' "$1" | LC_ALL=C tr 'A-Z' 'a-z') "*) return 0 ;; esac; case "$1" in *[!0-9]*) return 1 ;; esac; return 0; }
cc_uword() {      # <word> <label>: as a whole word, also with a capital, in capitals and as "Annas-MacBook"
	[ ${#1} -ge 3 ] && ! cc_ucommon "$1" || return 0
	CC_UK=w; [ ${#1} -ge 4 ] || CC_UK=wn      # 3 letters: no search in binary files, chance would hit there
	CC_UC=$(printf '%s' "$1" | LC_ALL=C cut -c1 | LC_ALL=C tr 'a-z' 'A-Z')$(printf '%s' "$1" | LC_ALL=C cut -c2-)
	CC_UU=$(printf '%s' "$1" | LC_ALL=C tr 'a-z' 'A-Z')      # file sharing writes names of computers in capitals
	for CC_X in %2F %20 %3A %3D; do cc_plit "$CC_X$1" "$CC_X$2" w 3; done
	for CC_X in "$1" "$CC_UC" "$CC_UU"; do case " $CC_UV " in *" $CC_X "*) continue ;; esac; CC_UV="$CC_UV $CC_X"
		case ${#CC_X} in 4|5|6|7|8|9|10) CC_Y=$(echo PQRSTUVWXYZ | cut -c$((${#CC_X} + 1))); cc_plit "$CC_Y$CC_X" "$CC_Y$2" "" 3 ;; esac      # in a binary plist its length stands before it
		cc_plit "$CC_X" "$2" $CC_UK 3; CC_Y=s; [ "$CC_X" != "$CC_UU" ] || CC_Y=S; cc_plit "$CC_X$CC_Y" "${2}s" $CC_UK 3; printf '%s\t%s\n%s\t%ss\n' "$CC_X" "$2" "$CC_X$CC_Y" "$2" >> "$CC_PLIT.u"; done; }
cc_uname() {      # <short name> <label> [path]: path = only as a home folder
	for e in / " " '"' "'" ":" ")" "," ";"; do cc_plit "/Users/$1$e" "/Users/$2$e" "" 3; done
	cc_plit "/Users/$1" "/Users/$2" w 3; cc_plit "\\/Users\\/$1" "\\/Users\\/$2" w 3
	[ -z "${3:-}" ] || return 0
	cc_uword "$1" "$2"; ! cc_ucommon "$1" && [ ${#1} -ge 3 ] && return 0
	cc_pcw "$1" "$2"; cc_plit "$1-5920G" "$2-5920G" w 3; printf '%s-5920G\t%s-5920G\n' "$1" "$2" >> "$CC_PLIT.u"; }      # (copies of the installers' logs)
cc_pcw() { CC_PWN=$((CC_PWN + 1)); printf '%s\t%s\n' "$1" "$2" >> "$CC_PCW"; }      # an everyday word: only where a name stands (wctx, below)
cc_unames() {      # called by the privacy pass, in the folder of the logs
	cc_users; : > "$CC_PLIT.u"; CC_UN=0; CC_UV=""; CC_X=$(stat -f %Su /dev/console 2>/dev/null); CC_UF=$(CC_UX=$CC_X; export CC_UX; cc_unum)
	printf '%s\n' "$CC_UT" > "$CC_PLIT.t"
	while IFS="$(printf '\t')" read -r n u; do [ -n "$u" ] || continue; CC_UN=$n
		case "$u" in user[0-9]|user[0-9][0-9]) continue ;; esac
		cc_uname "$u" "user$n"
		r=$(dscl . -read "/Users/$u" RealName 2>/dev/null | sed -n 's/^RealName: *\(..*\)$/\1/p; /^RealName: *$/{n;s/^ *//p;}' | head -n 1); [ -n "$r" ] || continue
		[ ${#r} -ge 3 ] || { cc_pcw "$r" "user$n"; continue; }
		CC_UK=""; set -f; for e in $r; do cc_ucommon "$e" || CC_UK=1; done; set +f      # "Acer Laptop" as a full name is no name
		cc_plit "$r ($u)" "user$n (user$n)" w 3; case "$r" in *" "*) CC_UK=1 ;; esac
		[ -n "$CC_UK" ] || { cc_pcw "$r" "user$n"; continue; }
		case " $r " in *" "[Aa]cer" "*|*" "[Ll]aptop" "*|*" "[Mm]ac" "*|*" "[Pp]ro" "*|*" "[Uu]ser" "*|*" "[Tt]est" "*|*" "[Hh]ome" "*|*" "[Ss]erver" "*|*" "[Aa]dmin*) continue ;; esac
		cc_plit "$r" "user$n" w 3; set -f; for e in $(printf '%s' "$r" | LC_ALL=C tr '-' ' '); do case "$e" in *.|"("*) ;; *) cc_uword "$e" "user$n" ;; esac; done; set +f
		CC_X=$(printf '%s' "${r%% *}" | LC_ALL=C tr 'A-Z' 'a-z'); CC_Y=$(printf '%s' "${r##* }" | LC_ALL=C tr 'A-Z' 'a-z'); [ "$CC_X" = "$CC_Y" ] || for e in "$CC_X.$CC_Y" "${CC_X}_$CC_Y" "$CC_X-$CC_Y" "$CC_X$CC_Y" "$CC_Y.$CC_X" "${r%% *}${r##* }"; do cc_plit "$e" "user$n" w 5; done
	done < "$CC_PLIT.t"
	# accounts of the other systems on this laptop go on counting; other people's folders (a driver maker's build folder in a crash report) are otherN
	CC_UA='{ gsub(/\\\//, "/"); l = $0; while (match(l, /\/Users\/[A-Za-z0-9._-]+/)) { v = substr(l, RSTART + 7, RLENGTH - 7); l = substr(l, RSTART + RLENGTH); sub(/[.]+$/, "", v)
		if (v != "" && v !~ /^(Shared|Guest|Deleted|user[0-9]+|[.].*)$/) c[v]++ }
		if (match($0, /[A-Za-z0-9._-]+ : TTY=/)) { v = substr($0, RSTART, RLENGTH - 7); if (v !~ /^(root|_.*|user[0-9]+)$/) { c[v] += 1000000; a[v] = 1 } } }
		END { for (v in c) print c[v] "\t" (v in a) "\t" v }'
	CC_UO=0; CC_UP=0
	for CC_UD in ./other-systems .; do [ -d "$CC_UD" ] || continue
		LC_ALL=C grep -r -h -a -F -e /Users -e " : TTY=" "$CC_UD" 2>/dev/null | LC_ALL=C awk "$CC_UA" | LC_ALL=C sort -rn | head -n 60 | LC_ALL=C cut -f2- | LC_ALL=C sort -k 2 > "$CC_PLIT.x"
		while IFS="$(printf '\t')" read -r e u; do LC_ALL=C cut -f2 "$CC_PLIT.t" | LC_ALL=C grep -q -x -F -e "$u" && continue
			if [ "$CC_UD" = . ] && [ "$e" != 1 ]; then CC_UP=$((CC_UP + 1)); cc_uname "$u" "other$CC_UP" path; else CC_UO=$((CC_UO + 1)); cc_uname "$u" "user$((CC_UN + CC_UO))"; fi
			printf '0\t%s\n' "$u" >> "$CC_PLIT.t"; done < "$CC_PLIT.x"; done
	echo "accounts: $CC_UN on this system (user1 was made first$([ -z "$CC_UF" ] || echo "; user$CC_UF is the one at the screen"))$([ $CC_UO = 0 ] || echo ", $CC_UO more on its other systems or in older logs"); their names are replaced everywhere" >> privacy.txt
	rm -f "$CC_PLIT.t" "$CC_PLIT.x"; }
cc_ufiles() {      # names in names of files and folders
	find . -depth -print 2>/dev/null | CC_UL="$CC_PLIT.u" LC_ALL=C awk 'BEGIN { while ((getline x < ENVIRON["CC_UL"]) > 0) { split(x, q, "\t"); if (length(q[1]) > 2) { V[++n] = q[1]; R[n] = q[2] } } }
	{ k = match($0, /[^\/]*$/); d = substr($0, 1, k - 1); b = c = substr($0, k)
		for (i = 1; i <= n; i++) { v = V[i]; if (!index(b, v)) continue; o = ""; while ((j = index(b, v)) > 0) {
			if ((j > 1 ? substr(b, j - 1, 1) : substr(o, length(o), 1)) ~ /[A-Za-z0-9]/ || substr(b, j + length(v), 1) ~ /[A-Za-z0-9]/) { o = o substr(b, 1, j); b = substr(b, j + 1) }
			else { o = o substr(b, 1, j - 1) R[i]; b = substr(b, j + length(v)) } } b = o b }
		while (match(b, /[A-Za-z]+_s_/) && substr(b, RSTART, 7) != "someone") b = substr(b, 1, RSTART - 1) "someone" substr(b, RSTART + RLENGTH - 3)      # Marks_HD, the folder of a disk
		if (b != c) { print $0; print d b } }' > "$CC_PLIT.x"
	while IFS= read -r f && IFS= read -r n; do [ ! -e "$n" ] || n="$n-2"; [ -e "$n" ] || mv "$f" "$n" 2>/dev/null; done < "$CC_PLIT.x"; rm -f "$CC_PLIT.x"; }

# cc_vacuumtube <dir>: VacuumTube data (VacuumTube thread 17 Dec; the owner
#), this system only, into <dir>/vacuumtube/: app.txt (every VacuumTube*.app in /Applications and the
# homes: versions, upstream version, file(1) architectures, packed or unpacked Frameworks, codesign -dv), per home
# (userN, no names, homes that are links skipped): VacuumTube.log and the 10.9+ engines' app.log (last 3000 lines), settings.txt (Engine / Transport
# values, names of the other keys), config.json (every string value hidden, lists shortened: only the switches and
# numbers stay), the newest 3 crash reports; system-log.txt (lines naming VacuumTube) and extra-apps.txt (ExtraApps cache
# / replaced names). cp20a (the owner 24 Dec): usage.txt (processor use now, three looks),
# userN/use.txt (starts, page crashes, failures, frame rates and dropped frames added up from app.log). User files: cc_vsafe filter, read as their owner (cc_vread), then cc_vtscrub.
# NEVER the WebKit data folders (Cookies, LocalStorage, WebsiteData, Caches).
cc_vacuumtube() {
	CC_VD="$1/vacuumtube"; CC_VN=0
	for CC_VA in /Applications/VacuumTube*.app /Users/*/Applications/VacuumTube*.app; do
		[ -d "$CC_VA/Contents" ] && [ ! -L "$CC_VA" ] || continue
		CC_VS=""
		case "$CC_VA" in /Users/*) CC_VS=${CC_VA%/Applications/*}
			[ -L "$CC_VS" ] || [ -L "$CC_VS/Applications" ] || [ -L "$CC_VA/Contents" ] || [ -L "$CC_VA/Contents/Resources" ] || [ -L "$CC_VA/Contents/MacOS" ] && continue ;; esac
		mkdir -p "$CC_VD"
		{ echo "== $(echo "$CC_VA" | sed 's|^/Users/[^/]*/|~/|')"
		  for CC_VK in CFBundleIdentifier CFBundleShortVersionString CFBundleVersion LSMinimumSystemVersion; do
			if [ -n "$CC_VS" ]; then CC_VX=$(cc_vsafe "$CC_VS" "$CC_VA/Contents/Info.plist" && cc_vread "$CC_VS" defaults read "$CC_VA/Contents/Info" "$CC_VK" 2>/dev/null)
			else CC_VX=$(defaults read "$CC_VA/Contents/Info" "$CC_VK" 2>/dev/null); fi
			echo "$CC_VK: $CC_VX"; done | LC_ALL=C sed -E "s/^([^:]*: [0-9][.][0-9]{1,2}[.][0-9]{1,3})[.]([0-9]{1,3})$/\1 (\2)/"      # cp27a: 2.1.3.11 as 2.1.3 (11): the privacy pass takes four numbers for an address
		  for CC_VF in version.txt upstream-version.txt; do
			CC_VF="$CC_VA/Contents/Resources/$CC_VF"
			if [ -n "$CC_VS" ]; then cc_vsafe "$CC_VS" "$CC_VF" && echo "${CC_VF##*/}: $(cc_vread "$CC_VS" head -n 1 "$CC_VF" 2>/dev/null)"
			else [ -f "$CC_VF" ] && [ ! -L "$CC_VF" ] && echo "${CC_VF##*/}: $(head -n 1 "$CC_VF")"; fi
		  done | LC_ALL=C sed -E "s/^([^:]*: [0-9][.][0-9]{1,2}[.][0-9]{1,3})[.]([0-9]{1,3})$/\1 (\2)/"
		  for CC_VF in "$CC_VA"/Contents/MacOS/*; do [ -f "$CC_VF" ] && [ ! -L "$CC_VF" ] && echo "arch ${CC_VF##*/}: $(cc_limit 10 /usr/bin/file -b "$CC_VF" 2>&1 | tr '\n' ' ')"; done
		  if [ -d "$CC_VA/Contents/Frameworks" ]; then echo "Frameworks: unpacked (Contents/Frameworks)"; elif [ -f "$CC_VA/Contents/Resources/Frameworks.tgz" ]; then echo "Frameworks: packed (Resources/Frameworks.tgz only)"; fi
		  echo "owner: $(/bin/ls -ldn "$CC_VA" 2>/dev/null | awk '{ print $3 ":" $4 }')"
		  # VacuumTube --check (engine checks, 10.9+): only for a root-owned copy in /Applications, run as the console user
		  CC_VX=$(stat -f %Su /dev/console 2>/dev/null)
		  CC_VE="$CC_VA/Contents/MacOS/VacuumTube"; [ "$CC_DARWIN" -ge 14 ] && CC_VE="$CC_VA/Contents/MacOS/VacuumTube-Safari"      # the engine in use
		  if [ -z "$CC_VS" ] && [ "$CC_DARWIN" -ge 13 ] && [ -x "$CC_VE" ] && [ ! -L "$CC_VE" ] && [ "$(stat -f %u "$CC_VE" 2>/dev/null)" = 0 ] && [ -n "$CC_VX" ] && [ "$CC_VX" != root ]; then
			echo "-- ${CC_VE##*/} --check (as the console user)"
			if [ "$(id -u)" = 0 ]; then cc_limit 20 sudo -H -u "$CC_VX" "$CC_VE" --check 2>&1 </dev/null | tail -n 60 | cc_vtscrub
			else cc_limit 20 "$CC_VE" --check 2>&1 </dev/null | tail -n 60 | cc_vtscrub; fi
		  fi
		  echo "-- codesign -dv --verbose=2"
		  if [ -x /usr/bin/codesign ]; then cc_limit 10 codesign -dv --verbose=2 "$CC_VA" 2>&1 | sed 's|/Users/[^/]*/|~/|g'; else echo "(no codesign before 10.5)"; fi; echo
		} >> "$CC_VD/app.txt" 2>&1
	done
	for CC_VH in /Users/*; do
		[ -L "$CC_VH" ] && continue
		[ -d "$CC_VH/Library" ] && [ ! -L "$CC_VH/Library" ] || continue; case "$CC_VH" in /Users/Shared|/Users/Guest) continue ;; esac
		CC_UX=${CC_VH##*/}; export CC_UX; CC_VN=$(cc_unum); CC_VN=${CC_VN:-0}; CC_VO="$CC_VD/user$CC_VN"; CC_VL="$CC_VH/Library/Logs/VacuumTube.log"
		if cc_vsafe "$CC_VH" "$CC_VL"; then mkdir -p "$CC_VO"
			{ echo "# ~/Library/Logs/VacuumTube.log (last 3000 lines; addresses cut to host, titles and ids hidden)"
			  cc_vread "$CC_VH" tail -n 3000 "$CC_VL" 2>/dev/null | cc_vtscrub
			} > "$CC_VO/VacuumTube.log" 2>/dev/null
		fi
		# the 10.9+ engines (0.6.5 code) log to ~/Library/Application Support/VacuumTube Legacy/app.log (VacuumTube thread)
		CC_VL="$CC_VH/Library/Application Support/VacuumTube Legacy/app.log"
		if cc_vsafe "$CC_VH" "$CC_VL"; then mkdir -p "$CC_VO"
			{ echo "# ~/Library/Application Support/VacuumTube Legacy/app.log (last 3000 lines; addresses cut to host, titles and ids hidden)"
			  cc_vread "$CC_VH" tail -n 3000 "$CC_VL" 2>/dev/null | cc_vtscrub
			} > "$CC_VO/app.log" 2>/dev/null
			# cp20a: VTLog's own lines and the "page playback:" line of pages065 main.js, added up
			LC_ALL=C awk '
			function after(t,  i) { i = index($0, t); return i ? substr($0, i + length(t)) + 0 : -1 }
			$1 !~ /^20[0-9][0-9]-[0-9][0-9]-[0-9][0-9]$/ { next }
			{ if (first == "") first = $1 " " $2; last = $1 " " $2 }
			/ starting on OS X / { st++; ls = $1 " " $2 }
			/ the web content process quit unexpectedly/ { cr++; print "page crashed: " $1 " " $2 }
			/ failed to load: / { fl++ }
			/ the tv interface didn.t start with identity / { id++ }
			/ nothing is playing to .* restarting the audio/ { au++ }
			/ page (uncaught|unhandled rejection): / { un++ }
			/ graphics: .*hardware H.264 decoding: / { hw = substr($0, 21) }
			/ page playback: [0-9]+x[0-9]+, / { z = $5; sub(/,$/, "", z); if (z == "0x0") next; if (!(z in n)) { k++; nm[k] = z }
				n[z]++; f = -1; if (match($0, /, last [0-9]+s: /)) f = substr($0, RSTART + RLENGTH) + 0
				if (f >= 0) { fn[z]++; fs[z] += f; if (!(z in lo) || f < lo[z]) lo[z] = f
					if (match($0, / fps, -?[0-9]+ dropped/)) dr[z] += substr($0, RSTART + 6) + 0 }
				c = after("web content cpu "); if (c >= 0) { cn[z]++; cs[z] += c; if (c > hi[z]) hi[z] = c } }
			END {
				print "app.log from " (first == "" ? "(no dated line)" : first " to " last)
				print "starts: " st + 0 (ls == "" ? "" : ", last " ls)
				print "page crashes: " cr + 0 ", failed loads: " fl + 0 ", interface did not start: " id + 0 ", sound restarted: " au + 0 ", page errors: " un + 0
				if (hw != "") print hw
				for (i = 1; i <= k; i++) { z = nm[i]; line = "video " z ": " n[z] " looks"
					if (fn[z]) line = line sprintf(", %.1f fps on average, lowest %.1f, %d frames dropped", fs[z] / fn[z], lo[z], dr[z])
					if (cn[z]) line = line sprintf(", page processor use %.0f%% on average, highest %.0f%% (100%% = one core)", cs[z] / cn[z], hi[z])
					print line }
				if (!k) print "no video was played in this part of the log" }' "$CC_VO/app.log" > "$CC_VO/use.txt" 2>&1
		fi
		for CC_VP in "$CC_VH"/Library/Preferences/rocks.shy.VacuumTube*.plist; do
			cc_vsafe "$CC_VH" "$CC_VP" || continue; mkdir -p "$CC_VO"; CC_VP=${CC_VP%.plist}
			{ echo "== ${CC_VP##*/}"
			  for CC_VK in Engine Transport; do CC_VX=$(cc_vread "$CC_VH" defaults read "$CC_VP" "$CC_VK" 2>/dev/null | cc_vtscrub); echo "$CC_VK: ${CC_VX:-(not set)}"; done
			  echo "other keys (names only): $(cc_vread "$CC_VH" defaults read "$CC_VP" 2>/dev/null | LC_ALL=C sed -n 's/^    \([A-Za-z0-9_."-]*\) = .*/\1/p' | tr -d '"' | grep -v -x -E 'Engine|Transport' | tr '\n' ' ')"; echo
			} >> "$CC_VO/settings.txt" 2>&1
		done
		for CC_VF in "VacuumTube/config.json" "VacuumTube Legacy/config.json"; do
			cc_vsafe "$CC_VH" "$CC_VH/Library/Application Support/$CC_VF" || continue; mkdir -p "$CC_VO"
			cc_vread "$CC_VH" head -c 262144 "$CC_VH/Library/Application Support/$CC_VF" 2>/dev/null | LC_ALL=C tr '\r\t' '  ' | LC_ALL=C sed -E \
				-e 's#("([^"\\]|\\.)*"[ ]*:[ ]*)"([^"\\]|\\.)*"#\1"[hidden]"#g' \
				-e 's#^([ ]*)"([^"\\]|\\.)*"([ ]*,?)[ ]*$#\1"[hidden]"\3#' \
				-e 's#"([^"\\]|\\.)*"([ ]*([],}]|$))#"[hidden]"\2#g' \
				-e 's#(^|[[,:{])([ ]*)"([^"\\]|\\.)*\\?$#\1\2"[hidden]"#' \
				-e ':a' -e 's#([[,:][ ]*)\[([^]["]|"([^"\\]|\\.)*")*\]#\1"[hidden]"#' -e 'ta' | cc_vtscrub > "$CC_VO/$(echo "${CC_VF%%/*}" | tr ' ' '-')-config.json"
		done
		# cp20a: the newer VacuumTube (Electron) keeps its own dumps; they hold memory, so only their dates and sizes are noted
		CC_VX="$CC_VH/Library/Application Support/VacuumTube"
		if [ -d "$CC_VX/Crashpad" ] && [ ! -L "$CC_VX" ] && [ ! -L "$CC_VX/Crashpad" ] && [ ! -L "${CC_VX%/*}" ]; then mkdir -p "$CC_VO"
			{ echo "crash dumps VacuumTube itself kept (size, date; not copied):"
			  for CC_VF in completed pending new; do [ -L "$CC_VX/Crashpad/$CC_VF" ] || cc_vread "$CC_VH" ls -lt "$CC_VX/Crashpad/$CC_VF" 2>/dev/null; done | awk '/[.]dmp$/ { print "  " $5 " bytes, " $6 " " $7 " " $8; n++ } END { print n + 0 " in all" }'
			} > "$CC_VO/crash-dumps.txt" 2>&1
		fi
		# cp24a: VacuumTube Legacy's own engine (10.5 - 10.8) leaves Engine/starting when it died during its start. Only that file's size and
		# date: the Engine folder holds the YouTube sign-in and nothing else in it is ever read or listed
		CC_VX="$CC_VH/Library/Application Support/VacuumTube Legacy/Engine/starting"
		if cc_vsafe "$CC_VH" "$CC_VX"; then mkdir -p "$CC_VO"
			cc_vread "$CC_VH" ls -ln "$CC_VX" 2>/dev/null | awk 'NR == 1 && /^-/ { print "the engine died during a start: Engine/starting, " $5 " bytes, " $6 " " $7 " " $8 }' > "$CC_VO/engine-start.txt"; fi
		{ ls -t "$CC_VH"/Library/Logs/DiagnosticReports/VacuumTube* "$CC_VH"/Library/Logs/DiagnosticReports/Retired/VacuumTube* "$CC_VH"/Library/Logs/CrashReporter/VacuumTube* 2>/dev/null | head -n 5
		  ls -t "$CC_VH"/Library/Logs/DiagnosticReports/com.apple.WebKit* 2>/dev/null | head -n 10; } | while IFS= read -r CC_VC; do
			cc_vsafe "$CC_VH" "$CC_VC" || continue
			case "${CC_VC##*/}" in com.apple.WebKit*) [ "$(cc_vread "$CC_VH" grep -l VacuumTube "$CC_VC" 2>/dev/null)" = "$CC_VC" ] || continue ;; esac
			[ "$(ls "$CC_VO/crashes" 2>/dev/null | wc -l)" -ge 5 ] && break
			mkdir -p "$CC_VO/crashes"; cc_vread "$CC_VH" cat "$CC_VC" 2>/dev/null | cc_vtscrub > "$CC_VO/crashes/${CC_VC##*/}"
		done
	done
	ls -t /Library/Logs/DiagnosticReports/VacuumTube* 2>/dev/null | head -n 3 | while IFS= read -r CC_VC; do
		[ -f "$CC_VC" ] && [ ! -L "$CC_VC" ] && [ "$(stat -f %l "$CC_VC" 2>/dev/null)" = 1 ] || continue
		mkdir -p "$CC_VD/crashes"; cc_limit 10 cat "$CC_VC" 2>/dev/null </dev/null | cc_vtscrub > "$CC_VD/crashes/${CC_VC##*/}"
	done
	[ -d "$CC_VD" ] || return 0
	# cp20a: processor use of VacuumTube and the web engine's own processes (the engine's are shared with Safari and others)
	{ if ps -axo comm= 2>/dev/null | grep -q '/VacuumTube[^/]*$'; then
		for CC_VF in 1 2 3; do [ "$CC_VF" = 1 ] || sleep 3
			echo "== look $CC_VF: pid, running for, processor time so far, %cpu, %mem, memory (KB), program"
			ps -axo pid=,etime=,time=,%cpu=,%mem=,rss=,comm= 2>/dev/null | LC_ALL=C grep -E '/VacuumTube[^/]*$|com[.]apple[.]WebKit[^/]*$|/WebKitPluginHost$|/WebProcess$|/coreaudiod$|/WindowServer$' | awk '{ p = $0; sub(/.*\//, "", p); print $1, $2, $3, $4, $5, $6, p }'
		done
	  else echo "VacuumTube was not open while the logs were collected."; fi
	} > "$CC_VD/usage.txt" 2>&1
	# cp20a: only starts, ends, faults and the "playing" notes of powerd. Two searches, newest first, so a slow disk still gives
	# the last half hour. Only first lines of entries, and nothing from the Now Playing parts (they can carry titles).
	{ if [ "$CC_DARWIN" -ge 16 ]; then
		CC_VP='process != "sudo" AND ((process BEGINSWITH "VacuumTube" AND (messageType == error OR messageType == fault)) OR (process == "powerd" AND eventMessage CONTAINS "VacuumTube") OR (process == "ReportCrash" AND eventMessage CONTAINS "VacuumTube") OR ((process == "launchd" OR process == "runningboardd" OR process == "kernel") AND eventMessage CONTAINS "VacuumTube" AND (eventMessage CONTAINS "termination reported" OR eventMessage CONTAINS "exited" OR eventMessage CONTAINS "Now tracking process" OR eventMessage CONTAINS "memorystatus" OR eventMessage CONTAINS "cpu usage")))'
		CC_VX=$(date -v -30M '+%Y-%m-%d %H:%M:%S' 2>/dev/null); CC_VF=$(date -v -3H '+%Y-%m-%d %H:%M:%S' 2>/dev/null)
		echo "== the last 30 minutes: starts, ends, faults, playing (newest 400)"; cc_limit 30 log show --start "$CC_VX" --style syslog --predicate "$CC_VP" 2>/dev/null | cc_vtlines
		echo "== before that, back to 3 hours ago (newest 400)"; cc_limit 40 log show --start "$CC_VF" --end "$CC_VX" --style syslog --predicate "$CC_VP" 2>/dev/null | cc_vtlines
	  else echo "== system.log lines naming VacuumTube (newest 400)"; LC_ALL=C grep -h VacuumTube /var/log/system.log 2>/dev/null | cc_vtlines; fi
	} > "$CC_VD/system-log.txt" 2>&1
	{ for CC_VF in cache replaced; do echo "== /Library/Application Support/Acer5920G/ExtraApps/$CC_VF (names)"
		CC_VX=$(ls -1 "/Library/Application Support/Acer5920G/ExtraApps/$CC_VF" 2>/dev/null); if [ -n "$CC_VX" ]; then echo "$CC_VX" | sed 's|/Users/[^/]*/|~/|g'; else echo "(none)"; fi; done
	  echo "== installed.txt (item, our version then, the version the system showed after it)"
	  CC_VX="/Library/Application Support/Acer5920G/ExtraApps/installed.txt"
	  if [ -f "$CC_VX" ] && [ ! -L "$CC_VX" ]; then LC_ALL=C grep -E '^[A-Za-z0-9._+-]+[|][A-Za-z0-9 ._+()-]*[|][A-Za-z0-9 ._+()-]*$' "$CC_VX" 2>/dev/null | head -n 200 | cut -c1-160; else echo "(none)"; fi
	} > "$CC_VD/extra-apps.txt" 2>&1
	return 0
}

# Clean-up (on request, zip the results, delete
# the rest, remove old logs from the EFI and keep no more than 3 copies on any OS X volume). Block 1.8.
CC_KEEP=3
CC_OURS='5920G-logs-*.zip 5920G-perf-*.txt radio-diag-*.txt 5920G-trackpad-*.txt XPS-logs-*.zip E6230-logs-*.zip VacuumTube-logs-*.zip Touchscreen-logs-*.zip'
# cc_keep3 <dir>: in <dir>, the newest CC_KEEP of each of our result kinds stay; older ones go. Work folders of earlier
# runs (over 1 hour old) go only when their own zip holds them; one left by a run that stopped (never zipped, marked
# NOT-CHECKED) moves into "Unchecked (do not send)" in that folder, never deleted (17 Dec).
cc_keep3() {
	[ -d "$1" ] && [ -w "$1" ] || return 0
	for CC_X in $CC_OURS; do
		ls -t "$1"/$CC_X 2>/dev/null | sed "1,${CC_KEEP}d" | while IFS= read -r CC_Y; do rm -f "$CC_Y"; done
		case $CC_X in *.zip)   # earlier runs' work folders (over 1 hour old): gone only when their zip holds them, else kept aside
			find "$1" -maxdepth 1 -type d -name "${CC_X%.zip}" -mmin +60 2>/dev/null | while IFS= read -r CC_Y; do
				if [ -f "$CC_Y.zip" ] && unzip -tq "$CC_Y.zip" >/dev/null 2>&1; then rm -rf "$CC_Y"
				else mkdir -p "$1/Unchecked (do not send)" && mv "$CC_Y" "$1/Unchecked (do not send)/" 2>/dev/null; fi
			done ;;
		esac
	done
	return 0
}
# cc_desk2dl <home>: our result files on <home>/Desktop MOVE to <home>/Downloads (17 Dec: logs live in Downloads; never
# delete anything that might be needed), keeping their names (" 2", " 3"... before the extension when taken).
cc_desk2dl() {
	[ "$CC_DARWIN" != 8 ] && [ -d "$1/Desktop" ] && [ -d "$1/Downloads" ] && [ -w "$1/Downloads" ] || return 0
	for CC_X in $CC_OURS; do
		for CC_Y in "$1"/Desktop/$CC_X; do
			[ -f "$CC_Y" ] || continue
			CC_B=${CC_Y##*/}; CC_T="$1/Downloads/$CC_B"; CC_I=2
			while [ -e "$CC_T" ]; do CC_T="$1/Downloads/${CC_B%.*} $CC_I.${CC_B##*.}"; CC_I=$((CC_I + 1)); done
			mv "$CC_Y" "$CC_T" 2>/dev/null && echo "moved ${CC_B} from Desktop to Downloads"
		done
	done
	return 0
}
# cc_finish <zip> <work folder> <base>: once the zip tests good (unzip -tq), the work folder goes; then cc_keep3 on <base>
# and Downloads; our old results on a Desktop move to that user's Downloads first. Root: every user of this system (never other systems' volumes). A zip that does not test good
# keeps the folder (it is then the result). Prints what it removed.
cc_finish() {
	if [ -f "$1" ] && unzip -tq "$1" >/dev/null 2>&1; then
		[ -n "$2" ] && [ -d "$2" ] && rm -rf "$2" && echo "cleaned up: the working folder (everything is in ${1##*/})"
	fi
	cc_desk2dl "$HOME"; cc_keep3 "$3"; [ "$3" = "$HOME/Downloads" ] || cc_keep3 "$HOME/Downloads"
	if [ "$(id -u)" = 0 ]; then
		for CC_U in /Users/*; do   # cp10g: this system's users only, never another system's volume (builder other_systems gate)
			[ -d "$CC_U/Downloads" ] || continue; cc_desk2dl "$CC_U"; [ "$CC_U/Downloads" = "$3" ] || cc_keep3 "$CC_U/Downloads"
		done
	fi
	return 0
}
# cc_esp_prune: on every EFI partition (mounted for this and unmounted again when it was not mounted before), the
# newest CC_KEEP opencore-*.txt logs stay and older ones go (OpenCore writes one per start with Target logging to file).
# Root only; run after the collector has copied the logs it wants.
cc_esp_prune() {
	[ "$(id -u)" = 0 ] || return 0
	for CC_D in $(diskutil list 2>/dev/null | awk '$2 == "EFI" { print $NF }'); do
		CC_M=$(diskutil info "$CC_D" 2>/dev/null | sed -n 's/^ *Mount Point: *//p'); CC_MM=""
		if [ -z "$CC_M" ]; then diskutil mount "$CC_D" >/dev/null 2>&1 && CC_MM=1
			CC_M=$(diskutil info "$CC_D" 2>/dev/null | sed -n 's/^ *Mount Point: *//p'); fi
		if [ -n "$CC_M" ] && [ -d "$CC_M" ]; then
			CC_N=$(ls "$CC_M"/opencore-*.txt 2>/dev/null | sort -r | sed "1,${CC_KEEP}d" | wc -l | tr -d ' ')
			ls "$CC_M"/opencore-*.txt 2>/dev/null | sort -r | sed "1,${CC_KEEP}d" | while IFS= read -r CC_Y; do rm -f "$CC_Y"; done
			[ "$CC_N" -gt 0 ] 2>/dev/null && echo "cleaned up: $CC_N old OpenCore log(s) on $CC_D (the newest $CC_KEEP stay)"
		fi
		[ -n "$CC_MM" ] && diskutil unmount "$CC_D" >/dev/null 2>&1
	done
	return 0
}

# cc_newer_kexts <volume root>: bundle ID, version and place of every kext in that system's /System/Library/Extensions
# (with PlugIns) and /Library/Extensions whose Info.plist is newer than the system's own SystemVersion.plist, i.e. not
# from that build (a 10.6.8 disk holding a newer IOGraphicsFamily or IOPCIFamily shows up). Names and versions only.
cc_newer_kexts() {
	CC_SV="$1/System/Library/CoreServices/SystemVersion.plist"
	[ -f "$CC_SV" ] || { echo "no SystemVersion.plist under $1"; return 0; }
	echo "== kexts newer than $(defaults read "${CC_SV%.plist}" ProductVersion 2>/dev/null) ($(defaults read "${CC_SV%.plist}" ProductBuildVersion 2>/dev/null)) on ${1:-/}"
	CC_NK=0
	for CC_K in "$1"/System/Library/Extensions/*.kext "$1"/System/Library/Extensions/*.kext/Contents/PlugIns/*.kext "$1"/Library/Extensions/*.kext; do
		CC_I="$CC_K/Contents/Info.plist"; [ -f "$CC_I" ] || CC_I="$CC_K/Info.plist"; [ -f "$CC_I" ] || continue
		[ "$CC_I" -nt "$CC_SV" ] || continue
		echo "$(defaults read "${CC_I%.plist}" CFBundleIdentifier 2>/dev/null) $(defaults read "${CC_I%.plist}" CFBundleVersion 2>/dev/null)  ${CC_K#$1}"
		CC_NK=$((CC_NK + 1))
	done
	echo "($CC_NK newer than the system)"
	return 0
}

# cc_vtonly (cp27a, on request): what a VacuumTube-only bundle needs beside vacuumtube/: which computer, graphics,
# sound, drivers and power it runs on. Run inside the bundle folder
cc_vtonly() {
	{
		echo "== computer"; sysctl -n hw.model machdep.cpu.brand_string hw.ncpu hw.memsize 2>/dev/null; uptime 2>/dev/null; pmset -g batt 2>/dev/null | head -n 3
		echo "== graphics, sound and screen drivers"; cc_kgrep -i -E 'GeForce|NVDA|AppleIntel.*(Graphics|Framebuffer|GMA|HD)|AMDRadeon|ATIRadeon|WhateverGreen|VoodooHDA|AppleHDA|AppleALC|SimpleHDA' || echo "(none listed)"
		echo "== graphics and sound (System Information)"; cc_limit 60 system_profiler SPDisplaysDataType SPAudioDataType 2>/dev/null </dev/null
	} > this-computer.txt 2>&1
	cc_limit 180 cc_vacuumtube .
	[ -d vacuumtube ] || { mkdir -p vacuumtube; echo "VacuumTube is not installed on this system and left no logs here." > vacuumtube/none.txt; }
	return 0
}
# cc_onlyend <folder> (cp27a): the end of a small bundle (VacuumTube or touchscreen only): privacy pass, zip, last line, exit.
# Run inside that folder, after cc_traps
cc_onlyend() {
	CC_OD=${1%/*}; CC_ON=${1##*/}; CC_OM=""; CC_OG=""; [ "${XPSSMC_GUI:-${EFI5920G_GUI:-}}" = 1 ] && CC_OG=1
	if ! cc_privacy; then CC_OM="A private detail was still in ${CC_PF#./}, so no zip was made. The folder is $CC_ON."
	elif rm -f .ql.txt; for CC_X in ./*/; do rmdir "$CC_X" 2>/dev/null; done; cd "$CC_OD" && zip -qr "$CC_ON.zip" "$CC_ON" 2>/dev/null && unzip -tq "$CC_ON.zip" >/dev/null 2>&1; then :
	else CC_OM="The zip could not be made. The folder is $CC_ON."; fi
	if [ "$(id -u)" = 0 ]; then
		CC_OU="${SUDO_UID:-$(stat -f %u /dev/console 2>/dev/null)}"
		case "$CC_OU" in [1-9]*) chown -R "$CC_OU" "$1" 2>/dev/null; [ -f "$1.zip" ] && chown "$CC_OU" "$1.zip" 2>/dev/null ;; esac
	fi
	if [ -n "$CC_OM" ]; then echo "$CC_OM"; [ -n "$CC_OG" ] && echo "@@FAIL $CC_OM"; exit 1; fi
	cc_finish "$1.zip" "$1" "$CC_OD"
	echo "Saved the logs to $CC_ON.zip in ${CC_OD##*/}."
	if [ -n "$CC_OG" ]; then echo "@@DONE $1.zip"; else open -R "$1.zip" 2>/dev/null; fi
	exit 0
}
# cc_header <collector name> <its version>: collector.txt, the same first lines in every bundle
# cc_safe_boot: 0 when this start is Safe Mode (-x in the kernel's boot arguments, which is what Shift at the OpenCore
# picker adds with PollAppleHotKeys on, or kern.safeboot). Deep pass 2 (16 Dec, 10.9.5 bundle 1211-200107): the hints then
# blamed sound, DSMOS and kext failures that Safe Mode causes on purpose. CC_SAFE_TEXT is the line to put first.
CC_SAFE_TEXT="This start was in Safe Mode: sound, graphics acceleration and most drivers are off on purpose, so missing drivers, a long wait for DSMOS and kext load failures in this bundle are expected and not faults. Safe Mode comes from holding Shift at the OpenCore picker (or -x in boot-args); restart without Shift for a normal start, then collect again."
cc_safe_boot() {
	case " $(sysctl -n kern.bootargs 2>/dev/null) " in *" -x "*) return 0 ;; esac
	[ "$(sysctl -n kern.safeboot 2>/dev/null)" = 1 ] && return 0
	return 1
}
# cc_root_name: the running system's volume name (what the OpenCore picker shows for it)
cc_root_name() {
	diskutil info / 2>/dev/null | sed -n 's/^ *Volume Name: *//p' | head -n 1
}
# cc_netcounters: network-counters.txt, what the network has counted since this start (cp23a, 8730G Ethernet stalls): read at the
# start of the run, before our own steps add to it. netstat has had -I, -b, -d, -n, -s, -p and -m since 10.4 (network_cmds-245).
# Every enN port, those in use first; only the port's own line: the others show this computer's addresses.
cc_netcounters() {
	CC_X=$(date +%s 2>/dev/null); CC_B=0; [ "$CC_BOOT" -gt 0 ] && CC_B=$(((${CC_X:-0} - CC_BOOT) / 60))
	echo "Network counters since the last start ($([ "$CC_B" -gt 0 ] && echo "$CC_B minutes ago" || echo "time not known"))"
	[ "$CC_BOOT" -gt 0 ] && [ "$CC_B" -ge 0 ] && [ "$CC_B" -lt 60 ] && echo "NOTE: This computer was started only $CC_B minutes ago, and a restart sets the network counters to zero. If the network trouble was before that, network-counters.txt can't show it: collect again after it happens, before a restart."
	for CC_W in active other; do for CC_I in $(ifconfig -l 2>/dev/null); do
		case "$CC_I" in en[0-9]|en[0-9][0-9]) ;; *) continue ;; esac
		CC_X=$(ifconfig "$CC_I" 2>/dev/null | LC_ALL=C sed -n -E 's/^[[:space:]]*((media|status): .*)$/\1/p')
		case "$CC_X" in *"status: active"*) CC_L=active ;; *) CC_L=other ;; esac
		[ "$CC_L" = "$CC_W" ] || continue
		echo; echo "== $CC_I"; [ -n "$CC_X" ] && echo "$CC_X"
		for CC_X in -b -d; do netstat -n -I "$CC_I" $CC_X 2>&1 | LC_ALL=C awk 'NR == 1 || /<Link/'; done
	done; done
	for CC_X in tcp ip; do echo; echo "== netstat -s -p $CC_X"; netstat -s -p $CC_X 2>&1 | head -n 300; done
	echo; echo "== netstat -m"; netstat -m 2>&1 | head -n 80
}
# cc_kind: was THIS start Troubleshoot or Release (Install ... EFI)? cp40a, the owner 31 Dec 2026. OpenCore writes its version (DBG- or REL-) anew at
# every start, and the boot-args are the running kernel's, so an EFI changed since then does not count. One line; only fixed words of the boot-args
cc_kind() {
	local v a k=""
	v=$(nvram 4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102:opencore-version 2>/dev/null | awk '{ print $2 }' | LC_ALL=C tr -cd 'A-Za-z0-9.-' | cut -c1-30)
	a=" $(sysctl -n kern.bootargs 2>/dev/null) "; [ "$a" != "  " ] || a=" $(nvram boot-args 2>/dev/null | LC_ALL=C sed 's/^boot-args[[:space:]]*//') "
	case "$a" in *" -v "*) k=" -v" ;; esac; case "$a" in *" debug=0x"*) k="$k debug" ;; esac; case "$a" in *" -liludbgall "*) k="$k -liludbgall" ;; esac
	case "$v" in
		DBG-*) case "$k" in *-v*|*-liludbgall*) echo "Troubleshoot (OpenCore $v; boot-args:$k)" ;; *) echo "MIXED: OpenCore $v is Troubleshoot's, the boot-args are Release's (no -v)" ;; esac ;;
		REL-*) case "$k" in " -v") echo "Release, with start-up text (OpenCore $v; only -v, as Command-V in the picker gives)" ;; *-v*|*-liludbgall*) echo "MIXED: OpenCore $v is Release's, the boot-args are Troubleshoot's:$k" ;; *) echo "Release (OpenCore $v)" ;; esac ;;
		"") echo "neither (OpenCore did not start this system)" ;;
		*) echo "not known (OpenCore $v; boot-args:${k:- quiet})" ;;
	esac
}
# cc_kindfile: this-start.txt, late in the run and before the privacy check: what Troubleshoot adds, and what this zip holds of it. Counts and file names only
cc_kindfile() {
	local k f n v m=none
	k=$(cc_kind)
	{ echo "THIS START: $k"; echo "MACHINE: ${CC_MD:-not known}"
	  echo "It began $(date -r "$CC_BOOT" 2>/dev/null)."
	  case "$k" in Release*) echo "Release keeps no start-up log and no debug lines, so none is right for those." ;; Troubleshoot*|MIXED*) m=MISSING ;; esac
	  # the pane's More Logging switch (Acer pane 3.5.45) leaves "on <seconds> ..." or "off <seconds>"; it counts from the start after it
	  f="/Library/Application Support/Acer5920G/logging-switch"; v=""; n=""; [ -f "$f" ] && read -r v n f < "$f"
	  case "$v:$n" in *[!0-9]|*:) ;; on:*|off:*) echo "More Logging in the AspireSMC pane: $v since $(date -r "$n" 2>/dev/null)$([ "$n" -gt "${CC_BOOT:-0}" ] && echo ", so not in this start yet")" ;; esac
	  echo; echo "WHAT TROUBLESHOOT ADDS, AND WHAT THIS ZIP HOLDS OF IT"
	  n=""; for f in opencore/opencore-20*.txt esp/*/this-boot/opencore-20*.txt; do [ -s "$f" ] && n="$n $f ($(cc_nr "$f") lines)"; done
	  echo "OpenCore's log of this start:${n:- $m}"
	  [ -n "$n" ] || for f in opencore/NO-LOG-THIS-BOOT.txt esp/*/this-boot/NO-LOG-THIS-BOOT.txt; do [ -s "$f" ] && { sed -n 2p "$f" | sed 's/^/  /'; break; }; done
	  n=""; for f in opencore/earlier-starts/opencore-20*.txt esp/*/opencore-20*.txt; do [ -s "$f" ] && n="$n ${f##*/}"; done
	  echo "OpenCore's logs on the disk, earlier starts too:${n:- none}"
	  if [ -s dmesg.txt ]; then
		if LC_ALL=C grep -a -q 'Darwin Kernel Version' dmesg.txt; then v="from the start on"; else v="the first part of the start is no longer in it"; fi
		echo "Kernel messages: dmesg.txt ($(cc_nr dmesg.txt) lines, $v)"
	  else echo "Kernel messages: MISSING (dmesg.txt needs the password)"; fi
	  n=$(cat dmesg.txt kernel-boot.txt boots/boot-1.txt 2>/dev/null | LC_ALL=C awk '{ for (i = split(L, a, " "); i > 0; i--) if (index($0, a[i] ":") || index($0, a[i] " ")) { c[a[i]]++; break } } BEGIN { L = "SMC5920G SMC8730G LaptopSMC ThinkSMC EnvySMC UVC5920G ACPIBacklight VoodooHDA VoodooPS2 LegacySMC XPSSMC XPSSD NVMeFixXPS CASyncXPS XPSRC6Fix IntelBTWakeFix itlwm VirtualSMC AppleALC WhateverGreen RestrictEvents HBFX Lilu" } END { for (x in c) printf " %s %d,", x, c[x] }')
	  n=${n%,}; echo "Lines of our drivers in them:${n:- none}"
	  if [ -s ioreg.txt ]; then set -- $(LC_ALL=C sed -n 's/^.*"VersionInfo" = "\([DR][BE][GL]\)-.*/\1/p' ioreg.txt | awk '{ c[$1]++ } END { print c["DBG"] + 0, c["REL"] + 0 }'); echo "Lilu drivers running: $1 Debug builds, $2 Release builds"; fi
	  n=$(LC_ALL=C grep -h -o '<string>[A-Za-z0-9_-]*-dbg[.]kext</string>' esp/*/config.plist opencore/config-on-esp.plist 2>/dev/null | sed 's/<[^>]*>//g' | sort -u | tr '\n' ' '); [ -z "$n" ] || echo "Test builds of our drivers in a setup on the disk: $n"
	  n=$(LC_ALL=C grep -c ': debug' opencore/kexts-on-esp.txt 2>/dev/null); case "$n" in ''|0) ;; *) echo "Debug builds of our drivers on the EFI partition: $n" ;; esac
	} > this-start.txt 2>&1
	[ ! -f quick-look.txt ] || { echo "THIS START: $k"; echo "MACHINE: ${CC_MD:-not known}"; cat quick-look.txt; } > .ql.txt 2>/dev/null && [ -s .ql.txt ] && mv -f .ql.txt quick-look.txt
	return 0
}
# cc_oc_before <folder with opencore-*.txt> <to>: the logs of up to 3 earlier starts of the last 3 days (a start that hung is one of them), in <to>/earlier-starts
cc_oc_before() {
	local f n=0 u
	for f in $(ls -r "$1" 2>/dev/null | LC_ALL=C grep '^opencore-20[0-9-]*[.]txt$'); do
		[ ! -f "$2/$f" ] && [ $n -lt 3 ] || continue
		u=${f#opencore-}; u=$(date -j -u -f '%Y-%m-%d-%H%M%S' "${u%.txt}" +%s 2>/dev/null) || continue
		[ "$u" -ge $(($(date +%s) - 259200)) ] || break
		mkdir -p "$2/earlier-starts" && cp "$1/$f" "$2/earlier-starts/" 2>/dev/null && n=$((n + 1))
	done
	return 0
}
# cc_machine (cp42a; on request; the 8730G's were
# called 5920G): CC_MD is what this machine really is, "Aspire 8730G", CC_MN the same for file names, CC_MW how it was found.
# The maker's number on most of its PCI devices decides (a swapped card changes one of them, a Mac's model name in the EFI
# none), then the id our EFI left in NVRAM, then a real Mac's model; anything else gets its maker and that number.
cc_machine() {
	CC_MI=$(cc_limit 30 ioreg -lw0 2>/dev/null | LC_ALL=C awk '
		function id(x) { sub(/^.*= </, "", x); x = substr(x, 3, 2) substr(x, 1, 2); return (length(x) == 4 && x !~ /[^0-9a-f]/) ? x : "" }
		function add() { if (v != "" && s != "") n[v "-" s]++; v = ""; s = "" }
		/^[ |]*\+-o / { add(); next }
		/"subsystem-vendor-id" = </ { v = id($0); next }
		/"subsystem-id" = </ { s = id($0); next }
		m == "" && /^[ |]*"manufacturer" = <"/ { m = $0; sub(/^.*= <"/, "", m); sub(/[" ,].*$/, "", m) }
		END { add(); b = "-"; for (i in n) if (n[i] > c || (n[i] == c && i < b)) { b = i; c = n[i] }; print b, m }')
	CC_MB=${CC_MI#* }; CC_MI=${CC_MI%% *}; CC_MD=""; CC_MW="its PCI devices say $CC_MI"
	case "$CC_MI" in
		1025-0121) CC_MD="Aspire 5920G" ;;
		1025-017e) CC_MD="Aspire 8730G" ;;
		1028-06e4) CC_MD="XPS 15 9550" ;;
		1028-0532) CC_MD="Latitude E6230" ;;
		103c-8637) CC_MD="HP EliteBook x360 1030 G4" ;;
	esac
	if [ -z "$CC_MD" ]; then case "$CC_MB,$CC_MI" in Apple*|*,106b-*) CC_MD=$(sysctl -n hw.model 2>/dev/null); CC_MW="a real Mac" ;; esac; fi
	if [ -z "$CC_MD" ]; then
		CC_MD=$(nvram 7C436110-AB2A-4BBB-A880-FE41995C9F82:acer5920g-model 2>/dev/null | LC_ALL=C cut -f2 | LC_ALL=C sed 's/%00.*//' | LC_ALL=C tr -cd 'A-Za-z0-9._-')
		# a disk from one of the laptops above, in another one: its id would be a wrong name
		case "$CC_MI,$CC_MD" in -,*) ;; *,a5920*|*,a8730*|*,dell-xps-15-9550|*,hp-elitebook-x360-1030-g4) CC_MD="" ;; esac
		if [ -n "$CC_MD" ]; then
			CC_MW="our EFI was installed for $CC_MD; its PCI devices say $CC_MI"; CC_MX="/Library/Application Support/Acer5920G/EFI-Installer"
			CC_MX=$({ LC_ALL=C awk -F'|' -v i="$CC_MD" '$1 == i { print $2; exit }' "$CC_MX/LAPTOPS/models.txt"; LC_ALL=C awk -F'\t' -v i="$CC_MD" '$1 == i { print $5; exit }' "$CC_MX/MORE-LAPTOPS/models.txt"; } 2>/dev/null | LC_ALL=C sed -e 's/ *[(/].*//' -e 's/^Acer \(Aspire \)/\1/' | head -n 1)
			[ -z "$CC_MX" ] || CC_MD=$CC_MX
		fi
	fi
	if [ -z "$CC_MD" ]; then case "$CC_MI" in ????-????) CC_MD="${CC_MB:-Laptop} $CC_MI" ;; *) CC_MD="Laptop"; CC_MW="nothing on it says which one" ;; esac; fi
	CC_MN=$(printf '%s' "$CC_MD" | LC_ALL=C tr -c 'A-Za-z0-9.,_-' '-' | LC_ALL=C sed -e 's/--*/-/g' -e 's/^[-.]*//' -e 's/-$//' | LC_ALL=C cut -c1-48); CC_MN=${CC_MN:-Laptop}
	CC_OURS="$CC_OURS $CC_MN-logs-*.zip $CC_MN-perf-*.txt $CC_MN-radio-diag-*.txt $CC_MN-trackpad-*.txt $CC_MN-VacuumTube-logs-*.zip $CC_MN-Touchscreen-logs-*.zip"
	return 0
}
cc_header() {
	{
		echo "collector: $1 $2 (collect-common $CC_VERSION)"
		echo "md5: $(md5 -q "$0" 2>/dev/null || md5sum < "$0" 2>/dev/null | cut -c1-32)"
		echo "system: $(sw_vers -productName 2>/dev/null) $CC_OSV ($(sw_vers -buildVersion 2>/dev/null)), Darwin $(uname -r), $CC_ARCH"
		echo "model: $(sysctl -n hw.model 2>/dev/null)   OpenCore: $(nvram 4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102:opencore-version 2>/dev/null | awk '{ print $2 }')"
		echo "machine: ${CC_MD:-not known} (${CC_MW:-})"
		echo "this start: $(cc_kind)"
		echo "started up: $(date -r "$CC_BOOT" 2>/dev/null)   collected: $(date)"
		echo "options: quick=${EFI5920G_LOG_QUICK:-0} other-systems=${EFI5920G_LOG_INCLUDE_OTHER:-1} gui=${EFI5920G_GUI:-0} only=${EFI5920G_LOG_ONLY:-all} user=$(id -u)"
		cc_safe_boot && echo "SAFE MODE: yes (kern.bootargs: $(sysctl -n kern.bootargs 2>/dev/null))"
	} > collector.txt 2>&1
	cc_safe_boot && echo "$CC_SAFE_TEXT" > SAFE-MODE-START.txt
	cc_limit 30 cc_netcounters > network-counters.txt 2>&1
	return 0
}

# cc_privacy: run inside the bundle folder, after everything is copied. Removes typed-key lines, then this machine's
# serials, UUIDs, MLB, ROM, MAC addresses, Wi-Fi network names, paired device names, computer / host / full names,
# network shares and IP addresses from every text file (other-systems/ too). Returns 1 with CC_PF = the first file
# that still holds one: the collector must then make NO zip. A binary file (not a kernel or cache) that holds one is
# removed first and named in privacy.txt.
cc_privacy_run() {
	find . -type d ! -perm -500 -exec chmod u+rwx {} \; 2>/dev/null
	find . -type f ! -perm -400 -exec chmod u+rw {} \; 2>/dev/null
	CC_BTF=$(find . -type f -name '*luetooth*.txt' ! -path './other-systems/*' -print 2>/dev/null | sort)
	CC_SPF=$(find . -type f -name '*system-profiler*.txt' ! -path './other-systems/*' -print 2>/dev/null | sort)
	VOLUMES=${VOLUMES:-/Volumes}; CU=${CU:-$(stat -f%Su /dev/console 2>/dev/null)}
	: >> privacy.txt
	cc_pstage "typed keys and this machine's values"
	find . \( -type p -o -type s -o -type c -o -type b \) -print 2>/dev/null | while IFS= read -r f; do rm -f "$f"; echo "removed (not a plain file): ${f#./}" >> privacy.txt; done
	find . -type f -name 'secure.log*' -print 2>/dev/null | while IFS= read -r f; do rm -f "$f"; echo "removed (sign-in and sudo records): ${f#./}" >> privacy.txt; done
CC_KEYRX='sending key [0-9a-fA-F]+='
CC_KEYN=0
CC_BAD=""
CC_X=$(find . -type f \( -name '*.txt' -o -name '*.log' -o -name '*.log.*' -o -name '*.bz2' -o -name '*.gz' -o -name '*.crash' -o -name '*.panic' -o -name '*.diag' \) -print 2>/dev/null | tee .kf.txt | LC_ALL=C awk 'END { print NR }')
[ -n "$CC_X" ] && [ "$CC_X" = "$(cc_nr .kf.txt)" ] || cc_pbad "listing the logs"
while IFS= read -r f; do
    case "$f" in   # a damaged archive (it fails without writing too) is searched as far as it unpacks
        *.bz2) t="${f%.bz2}"; bzcat "$f" > "$t.kx" 2>/dev/null || { bzcat "$f" > /dev/null 2>&1 && cc_pbad "unpacking" "$f"; } ;;
        *.gz)  t="${f%.gz}";  gzcat "$f" > "$t.kx" 2>/dev/null || { gzcat "$f" > /dev/null 2>&1 && cc_pbad "unpacking" "$f"; } ;;
        *)     t="$f"; LC_ALL=C grep -a -q -E "$CC_KEYRX" "$f" 2>/dev/null || continue; cp "$f" "$t.kx" && cmp -s "$f" "$t.kx" || cc_pbad "removing typed keys" "$f" ;;
    esac
    n=$(LC_ALL=C grep -a -c -E "$CC_KEYRX" "$t.kx" 2>/dev/null); n=${n:-0}
    if [ "$n" -gt 0 ] && [ -z "$CC_BAD" ]; then
        CC_X=$(cc_nr "$t.kx")
        LC_ALL=C grep -a -v -E "$CC_KEYRX" "$t.kx" > "$t" 2>/dev/null
        [ $((${CC_X:-0} - n)) = "$(cc_nr "$t")" ] || cc_pbad "removing typed keys" "$f"
        [ "$t" != "$f" ] && rm -f "$f"
        CC_KEYN=$((CC_KEYN + n))
    fi
    rm -f "$t.kx"
done < .kf.txt
rm -f .kf.txt
echo "typed-key lines removed from the copied logs: $CC_KEYN" | tee -a privacy.txt >> system.txt
printf 'typed-key lines removed from the copied logs: %s\n' "$CC_KEYN" | cat - quick-look.txt > .ql.txt 2>/dev/null && mv .ql.txt quick-look.txt

# ---------------------------------------------------------------- private details out (1530)
# Log pass 10 Dec: the bundle held the SMBIOS serial, the board serial (MLB), the platform UUID, every MAC address and the
# AirPods' name (installer logs, ioreg, system_profiler, nvram, config.plist, OpenCore logs, AspireSMC lines). One pass
# over every copied text file (other-systems/ too), BSD sed / awk / grep only: this machine's own values (ioreg, nvram,
# ifconfig) and the paired Bluetooth devices' names (bluetooth.txt) by value, then every MAC address and every serial /
# UUID / MLB / ROM by its key. Serials and UUIDs keep their last 4 characters ("…1234", to match bundles); MAC
# addresses and device names do not. The rules and values stay in /tmp, never in the bundle.
{ [ -n "${CC_PDP:-}" ] && [ -d "$CC_PDP" ] && [ ! -L "$CC_PDP" ]; } || cc_pdir || return 1
CC_PSED=$CC_PDP/s; CC_PLIT=$CC_PDP/l
# Literal values (this machine's, the networks', the names) are replaced by awk (index(), longest first); only the lines
# awk then marks with a leading \001 (a MAC-like string or a key word) go through the sed rules: BSD sed's regexes on
# every line took 11 s for a 30 MB system.log, awk's one test 1 s.
printf '/^\001/!b\ns/^\001//\n' > "$CC_PSED"; : > "$CC_PLIT"; : > "$CC_PSED.r"; CC_PLN=0; CC_PLM=0
CC_PCW=$CC_PLIT.cw; CC_PWN=0; export CC_PCW; : > "$CC_PCW"
CC_H='[0-9A-Fa-f]'; CC_HH="$CC_H$CC_H?"
cc_plit() {      # cc_plit <value> <replacement> [n] [min length]: replace this literal value everywhere; n = no final check for it
	[ ${#1} -ge "${4:-4}" ] || return 0
	CC_PW=""; case "${3:-}" in *w*) CC_PW=w ;; esac
	CC_PLN=$((CC_PLN + 1))
	printf '%s\t%s\t%s\t%s\n' "${#1}" "$1" "$2" "$CC_PW" >> "$CC_PSED.r"      # longest first, below
	case "${3:-}" in *n*) ;; *) CC_PLM=$((CC_PLM + 1)); if [ -n "$CC_PW" ]; then printf '\002%s\n' "$1"; else printf '%s\n' "$1"; fi >> "$CC_PLIT" ;; esac
}
cc_last4() { echo "$1" | sed 's/.*\(....\)$/\1/'; }
CC_PSER=$(ioreg -rd1 -c IOPlatformExpertDevice 2>/dev/null | sed -n 's/.*"IOPlatformSerialNumber" = "\([^"]*\)".*/\1/p' | head -n 1)
CC_PUID=$(ioreg -rd1 -c IOPlatformExpertDevice 2>/dev/null | sed -n 's/.*"IOPlatformUUID" = "\([^"]*\)".*/\1/p' | head -n 1)
CC_PMLB=$(nvram 4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102:MLB 2>/dev/null | LC_ALL=C cut -f2- | sed 's/%00//g')
echo "$CC_PMLB" | grep -q -E '^[A-Za-z0-9]{8,}$' || CC_PMLB=""
for v in "$CC_PSER" "$CC_PMLB" "$CC_PUID" "$(echo "$CC_PUID" | tr A-F a-f)" "$(echo "$CC_PUID" | tr -d -)"; do
	[ -n "$v" ] && cc_plit "$v" "…$(cc_last4 "$v")"
done
for m in $(ifconfig -a 2>/dev/null | awk '$1 == "ether" || $1 == "lladdr" { print $2 }' | sort -u); do
	h=$(echo "$m" | awk -F: 'NF == 6 { for (i = 1; i <= 6; i++) printf "%s", (length($i) < 2 ? "0" $i : $i); print "" }')
	[ ${#h} = 12 ] || continue
	cc_plit "$h" REDACTED; cc_plit "$(echo "$h" | tr a-f A-F)" REDACTED
	b=$(echo "$h" | xxd -r -p 2>/dev/null | openssl base64 2>/dev/null)      # as config.plist's ROM <data>
	[ ${#b} = 8 ] && cc_plit "$b" REDACTED
done
# collect-common: serials / UUIDs / UDIDs named in the copied reports, and the local users' home folders
LC_ALL=C grep -r -h -a -E '^ *(Serial Number[^:]*|[A-Za-z ]*UUID|[A-Za-z ]*UDID): ' . 2>/dev/null |
	sed 's/^[^:]*: *//; s/[[:space:]]*$//' | grep -E '^[A-Za-z0-9._-]{8,}$' | sort -u > "$CC_PLIT.v"
LC_ALL=C grep -r -h -a -i 'serial[^"=]*"[ ]*=[ ]*"[^"]' . 2>/dev/null | LC_ALL=C awk "$CC_HAWK"'{ l = $0
	while (match(l, SK)) { l = substr(l, RSTART + RLENGTH); if (substr(l, 1, 1) != "\"") continue
		v = substr(l, 2); i = sq(v); if (!i) break; v = substr(v, 1, i - 1); gsub(/^[ \t]+|[ \t]+$/, "", v)
		if (v !~ /^[A-Za-z0-9._-]+$/ || length(v) < 8 || !(v ~ /[0-9]/ && (v ~ /[A-Za-z]/ || length(v) > 9))) continue
		n = 0; s = ""; for (i = 1; i <= length(v); i++) if (!index(s, substr(v, i, 1))) { s = s substr(v, i, 1); n++ }
		if (n > 3 && !D[v]++) print v } }' >> "$CC_PLIT.v" 2>/dev/null
{ LC_ALL=C grep -r -h -a -E '"(USB Vendor Name|kUSBVendorString)"[ ]*=[ ]*"[A-Za-z0-9]' . 2>/dev/null | LC_ALL=C awk '{ l = $0
	while (match(l, /"(USB Vendor Name|kUSBVendorString)"[ ]*=[ ]*"[^"]*"/)) { v = substr(l, RSTART, RLENGTH - 1); l = substr(l, RSTART + RLENGTH); sub(/.*"/, "", v); print v } }'
  LC_ALL=C grep -r -h -a -E '^ *Manufacturer: *[A-Za-z0-9]+ *$' . 2>/dev/null | LC_ALL=C sed 's/^ *Manufacturer: *//; s/ *$//'
} | LC_ALL=C awk 'length($0) >= 12 && $0 ~ /^[A-Za-z0-9]+$/ && $0 ~ /[0-9].*[0-9].*[0-9]/ && !D[$0]++' >> "$CC_PLIT.v" 2>/dev/null
# cp15c: a maker's placeholder (0123456789ABCDEF, 1234567890) is no value to search for: binary files that hold a table of hex digits would go
LC_ALL=C awk '{ v = toupper($0); if (!index("0123456789ABCDEF0123456789ABCDEF", v) && !index("12345678901234567890", v)) print }' "$CC_PLIT.v" > "$CC_PLIT.w" && mv -f "$CC_PLIT.w" "$CC_PLIT.v" || cc_pbad "listing the serial numbers"
while IFS= read -r v; do cc_plit "$v" "…$(cc_last4 "$v")"; done < "$CC_PLIT.v"
rm -f "$CC_PLIT.v"
cc_unames
cc_pstage "device and network names"
# names of paired devices: a system_profiler heading right above an "Address:" line, DeviceCache "Name = ", PodsState name
CC_APO=$(printf '\342\200\231')
{
	awk 'p != "" && /^ *Address: / { print p } { p = "" } /^  +[^ ].*:$/ { p = $0; sub(/^ +/, "", p); sub(/:$/, "", p) }' $CC_BTF $CC_SPF /dev/null 2>/dev/null
	sed -n 's/^ *Name = "\{0,1\}\([^"]*\)"\{0,1\};$/\1/p' $CC_BTF /dev/null 2>/dev/null
	sed -n 's/^name: \(.*\)  model: .*/\1/p' $CC_BTF /dev/null 2>/dev/null
	# 1530b: the other systems' own paired devices (their Bluetooth preferences, and any Bluetooth output copied from them)
	for bp in "$VOLUMES"/*/Library/Preferences/com.apple.Bluetooth.plist; do
		[ -f "$bp" ] && defaults read "${bp%.plist}" DeviceCache 2>/dev/null | sed -n 's/^ *Name = "\{0,1\}\([^"]*\)"\{0,1\};$/\1/p'
	done
	for bf in other-systems/*/*luetooth*.txt; do
		[ -f "$bf" ] || continue
		awk 'p != "" && /^ *Address: / { print p } { p = "" } /^  +[^ ].*:$/ { p = $0; sub(/^ +/, "", p); sub(/:$/, "", p) }' "$bf"
		sed -n 's/^ *Name = "\{0,1\}\([^"]*\)"\{0,1\};$/\1/p' "$bf"
	done
} | sort -u > "$CC_PLIT.n"
while IFS= read -r n; do
	case "$n" in ''|'Hardware Settings'|AirPods|'AirPods Pro'|'AirPods Max'|*'(name removed)'*) continue ;; esac
	echo "$n" | grep -q -E '^[A-Za-z]+$' && continue      # MacBook, iPhone: a model, not a name (and in every log)
	case "$n" in *'AirPods Pro'*) r="AirPods Pro (name removed)" ;; *'AirPods Max'*) r="AirPods Max (name removed)" ;;
		*AirPods*) r="AirPods (name removed)" ;; *) r="(device name removed)" ;; esac
	cc_plit "$n" "$r" nw
	d=$(printf '%s\n' "$n" | sed 's/\\\\U2019/@CC_APO@/g; s/\\U2019/@CC_APO@/g' | sed "s/@CC_APO@/$CC_APO/g")
	[ "$d" != "$n" ] && cc_plit "$d" "$r" nw
done < "$CC_PLIT.n"
rm -f "$CC_PLIT.n"
# 1530b: Wi-Fi network names, numbered "Wi-Fi network 1, 2..." in this bundle: the known-network lists (this system's and
# the other systems' airport preferences: KnownNetworks / RememberedNetworks / 10.4-10.5 layout, SSIDString, SSID_STR,
# SSID <data>), networksetup's preferred list, airport -I, and every network named in the copied text (SSID: x,
# SSID 'x', ssid=x, "IO80211SSID" = "x", a system_profiler network heading). Also as hex and base64 (<data>).
cc_ssid_of() {      # stdin: text -> one SSID per line (BSD sed BRE: no \|)
	LC_ALL=C sed -n -e "s/.* SSID '\([^']*\)'.*/\1/p" -e 's/.*[^Bb]ssid=\([^,]*\),.*/\1/p' -e 's/^ *SSID: \(.*\)$/\1/p' \
		-e 's/.*[^B]SSID: \(.*\)$/\1/p' -e 's/.*"IO80211SSID" = "\([^"]*\)".*/\1/p' \
		-e 's/^ *"\{0,1\}SSIDString"\{0,1\} = "\{0,1\}\([^"]*[^";]\)"\{0,1\};$/\1/p' \
		-e 's/^ *"\{0,1\}SSID_STR"\{0,1\} = "\{0,1\}\([^"]*[^";]\)"\{0,1\};$/\1/p' \
		-e 's/^ *\(Current \)\{0,1\}Network Name: *\(..*\)$/\2/p'
}
cc_unhex() { tr -d ' ' | while IFS= read -r x; do [ -n "$x" ] && echo "$x" | xxd -r -p 2>/dev/null && echo; done; }
{
	for ap in "$VOLUMES"/*/Library/Preferences/SystemConfiguration/com.apple.airport.preferences.plist; do
		[ -f "$ap" ] || continue
		defaults read "${ap%.plist}" 2>/dev/null > "$CC_PLIT.a"
		cc_ssid_of < "$CC_PLIT.a"
		LC_ALL=C sed -n 's/^ *"\{0,1\}SSID"\{0,1\} = <\([0-9a-fA-F ]*\)>;$/\1/p' "$CC_PLIT.a" | cc_unhex
		LC_ALL=C sed -n 's/^ *"\{0,1\}wifi\.ssid\.<\{0,1\}\([0-9a-fA-F ]*\)>\{0,1\}"\{0,1\} = .*/\1/p' "$CC_PLIT.a" | cc_unhex
	done
	for e in $(networksetup -listallhardwareports 2>/dev/null | awk '/^Hardware Port: (Wi-Fi|AirPort)/ { w = 1; next } w && /^Device:/ { print $2; w = 0 }'); do
		networksetup -listpreferredwirelessnetworks "$e" 2>/dev/null | sed -n 's/^	\{1,\}//p'
	done
	/System/Library/PrivateFrameworks/Apple80211.framework/Versions/Current/Resources/airport -I 2>/dev/null | cc_ssid_of
	awk 'w && /^ +PHY Mode:/ { print w } { w = "" } /^  +[^ ].*:$/ { w = $0; sub(/^ +/, "", w); sub(/:$/, "", w) }' $CC_SPF /dev/null 2>/dev/null
	LC_ALL=C grep -r -h -a -E "SSID|ssid=|Network Name" . 2>/dev/null | cc_ssid_of
} | LC_ALL=C sed 's/^ *//; s/ *$//' | sort -u > "$CC_PLIT.s"
rm -f "$CC_PLIT.a"
CC_SN=0
while IFS= read -r w; do
	case "$w" in ''|unavailable|REDACTED|'(null)'|*'Wi-Fi network '*) continue ;; esac
	[ ${#w} -ge 3 ] || continue
	CC_SN=$((CC_SN + 1)); r="Wi-Fi network $CC_SN"
	cc_plit "$w" "$r" w 3
	x=$(printf '%s' "$w" | xxd -p 2>/dev/null | tr -d '\n')
	cc_plit "$x" "$r" n; cc_plit "$(echo "$x" | tr a-f A-F)" "$r" n
	cc_plit "$(echo "$x" | sed 's/\(........\)/\1 /g; s/ $//')" "$r" n      # defaults' <4d795769 6669> form
	cc_plit "$(printf '%s' "$w" | openssl base64 2>/dev/null | tr -d '\n')" "$r" n 8
done < "$CC_PLIT.s"
rm -f "$CC_PLIT.s"
# 1530b: the computer name, the local host name (X.local and X, the host field of every syslog line) and the console
# user's full name become "This Laptop" (3 characters or more)
CC_PCN=$(scutil --get ComputerName 2>/dev/null); CC_PLH=$(scutil --get LocalHostName 2>/dev/null)
# (the host name as one word, This-Laptop, so a syslog line keeps its fields)
case "$CC_PCN" in Mac|iMac|MacBook|"MacBook Pro"|"MacBook Air"|"Mac mini"|"Mac Pro"|Macintosh|Hackintosh|Laptop) ;; *) cc_plit "$CC_PCN" "This Laptop" w 3 ;; esac
case "$CC_PLH" in Mac|iMac|MacBook|MacBook-Pro|MacBook-Air|Mac-mini|Mac-Pro|Macintosh|Hackintosh|Laptop) CC_PLH="" ;; esac
[ ${#CC_PLH} -ge 3 ] && { cc_plit "$CC_PLH.local" "This-Laptop.local" w 3; cc_plit "$CC_PLH" "This-Laptop" w 3; }
# 1530 (log pass C): a mounted network volume is named after the share (here the user's name): its mount point goes
mount 2>/dev/null | sed -n -E 's#^.* on /Volumes/(.*) \((smbfs|afpfs|nfs|webdav|cifs)[,)].*#\1#p' > "$CC_PLIT.m"
while IFS= read -r v; do [ -n "$v" ] && cc_plit "/Volumes/$v" "/Volumes/(network share)" "" 3; done < "$CC_PLIT.m"     # no pipe: cc_plit counts
rm -f "$CC_PLIT.m"
for h in "$(hostname 2>/dev/null)" "$(hostname -s 2>/dev/null)" "$(echo "$CC_PLH" | tr 'A-Z' 'a-z')"; do
	case "$h" in ""|localhost|localhost.*|[Mm]ac|[Mm]ac.*|i[Mm]ac|i[Mm]ac.*|[Mm]acintosh|[Mm]acintosh.*|[Hh]ackintosh|[Hh]ackintosh.*|[Ll]aptop|[Ll]aptop.*|[Mm]ac[Bb]ook-[Pp]ro*) continue ;; esac
	cc_plit "$h" "This-Laptop" w
done
sort -rn "$CC_PSED.r" 2>/dev/null | LC_ALL=C cut -f2- > "$CC_PLIT.l"; rm -f "$CC_PSED.r"
CC_PLITS="$CC_PLIT.l"; export CC_PLITS
cat >> "$CC_PSED" <<'PRIV'
s/([0-9A-Fa-f]{1,2}:){5,7}[0-9A-Fa-f]{1,2}/REDACTED/g
s/([0-9A-Fa-f]{2}-){5,7}[0-9A-Fa-f]{2}/REDACTED/g
s/("(IOMACAddress|local-mac-address|mac-address|BluetoothDeviceAddressData|BluetoothDeviceAddress|serial-number|SystemSerialNumber|system-id|platform-uuid|SystemUUID|MLB|ROM|board-serial|BoardSerialNumber)" = <)[^>]*>/\1REDACTED>/g
s/("(IOPlatformSerialNumber|IOPlatformUUID|SystemSerialNumber|SystemUUID|MLB|BoardSerialNumber|board-serial|platform-uuid)" = ")[^"]*([^"]{4})"/\1…\3"/g
s/((Serial Number[^:]*|Hardware UUID|Platform UUID|MLB|SystemUUID): +)[^ ]*([^ ]{4})[[:space:]]*$/\1…\3/
s/(Setting (HW_)?(SSN|MLB|system-id|SystemSerialNumber|SystemUUID) )[^ ]*([^ ]{4})/\1…\4/g
s/((^|[ ,(])(serial|board|UUID) )(…)?[0-9A-Z-]{4,}([0-9A-Z]{4})/\1…\5/g
s/(:(ROM|MLB|SSN|SystemSerialNumber|system-id|SystemUUID|HW_ROM|HW_MLB|HW_SSN)[[:cntrl:]]).*/\1REDACTED/
s/((^|;)name=)[^;]*/\1(name removed)/g
s/^(name: ).*(  model: )/\1(name removed)\2/
s#(smb|afp|nfs|cifs|webdav)://[^[:space:]"'<>]*#//(network share)#g
s#//[^/[:space:]"'<>@]+@[^/[:space:]"'<>]+(/[^[:space:]"'<>]*)?#//(network share)#g
s#[^[:space:]/"'<>@;]+\._[A-Za-z0-9-]+\._(tcp|udp)\.local\.?#(network device)#g
\#rejecting invalid page .* in file "/(Applications|Developer|Library|Network|System|Users|Volumes|bin|cores|opt|private|sbin|usr)/[ -~]*" \(cs_mtime#!s#(rejecting invalid page .* in file ").*/([ -.0-~]*" \(cs_mtime)#\1(damaged path)/\2#
\#rejecting invalid page .* in file "(/(Applications|Developer|Library|Network|System|Users|Volumes|bin|cores|opt|private|sbin|usr)|\(damaged path\))/[ -~]*" \(cs_mtime#!s#(rejecting invalid page .* in file ").*(" \(cs_mtime)#\1(damaged path)\2#
\#rejecting invalid page .* in file .*" \(cs_mtime#!s#(rejecting invalid page .* in file ).*#\1(cut short)#
s#^//.* on (.*) \((smbfs|afpfs|nfs|webdav|cifs)([,)])#//(network share) on \1 (\2\3#
PRIV
# cp13 (F1): the values and rules must all be there, and /tmp must have room for more
dd if=/dev/zero of="$CC_PDP/z" bs=1024 count=64 2>/dev/null; [ "$(wc -c < "$CC_PDP/z" 2>/dev/null | tr -d ' ')" = 65536 ] || cc_pbad "writing to /tmp"; rm -f "$CC_PDP/z"
CC_X=$(cc_nr "$CC_PLITS"); CC_B=$(cc_nr "$CC_PLIT"); [ "${CC_X:-0}" -ge "$CC_PLN" ] && [ "${CC_B:-0}" -ge "$CC_PLM" ] && [ "$(cc_nr "$CC_PCW")" = "$CC_PWN" ] || cc_pbad "listing this machine's values"
case "$(LC_ALL=C sed -n '1p' "$CC_PSED" 2>/dev/null)$(LC_ALL=C sed -n '$p' "$CC_PSED" 2>/dev/null)" in '/^'?'/!b'*'on \1 (\2\3#') ;; *) cc_pbad "writing the rules" ;; esac
# config.plist / nvram.plist: the value on the line after <key>MLB</key>, <key>SystemSerialNumber</key>, <key>ROM</key>...
# (awk); then the mark for sed
# (a <data> block over several lines: each line inside it). 1530b: IP addresses -> first part + .x.x.x / :x:x:x; kept:
# 127.0.0.1, 0.0.0.0, ::1, fe80 link-local, versions (after "version" or a bundle id), longer dotted strings, parts over 255
# One awk for every file (ENVIRON["CC_PFILES"] = the list; each <file>.t in, <file>.a out), one sed for every marked line of
# every file (they go to ENVIRON["CC_PCOMB"], a line \001\002\001 holds their place in <file>.a), one awk to put them back
# (<file>.px): awk compiles its patterns and BSD sed its rules in about 0.1 s each, so not once per file (343 files).
CC_PMACF='function mac(l) {
		if (index(l, ":") && l ~ /[0-9A-Fa-f][0-9A-Fa-f]?:[0-9A-Fa-f][0-9A-Fa-f]?:[0-9A-Fa-f][0-9A-Fa-f]?:[0-9A-Fa-f][0-9A-Fa-f]?:[0-9A-Fa-f][0-9A-Fa-f]?:[0-9A-Fa-f]/) return 1
		return index(l, "-") && l ~ /[0-9A-Fa-f][0-9A-Fa-f]-[0-9A-Fa-f][0-9A-Fa-f]-[0-9A-Fa-f][0-9A-Fa-f]-[0-9A-Fa-f][0-9A-Fa-f]-[0-9A-Fa-f][0-9A-Fa-f]-[0-9A-Fa-f][0-9A-Fa-f]/
	}'
CC_PAWK="$CC_HAWK$CC_PMACF
"'function trg(l) {      # 1 = a line for the sed rules. Short patterns, each behind a plain search: see cp26a
		if (index(l, "erial") || index(l, "UUID") || index(l, "uuid") || index(l, "MLB") || index(l, "ROM") || index(l, "SSN") || index(l, "system-id")) return 1
		if (index(l, "name=") || index(l, "name: ") == 1 || index(l, "board ") || index(l, "rejecting invalid page") || index(l, "_tcp.local") || index(l, "_udp.local")) return 1
		if (index(l, "ddress") && l ~ /ddress[A-Za-z]*" = </) return 1
		if (index(l, "//") && (l ~ /(smb|afp|nfs|cifs|webdav):\/\// || l ~ /\/\/[^\/ @]+@/)) return 1
		if (index(l, " (") && l ~ / \((smbfs|afpfs|nfs|webdav|cifs)[,)]/) return 1
		return mac(l)
	}
	function cn(s,   o, k) {      # another computer, phone, mouse or disk that has a name of a person: "Annas-MacBook-Pro", "Anna\342\200\231s iPhone"
		o = ""
		while (match(s, /[A-Za-z]+((s-|S-|\047s |\342\200\231s |\\+[Uu]2019s |\\M-b\\M\^@\\M\^Ys |\\342\\200\\231s )(MacBook|macbook|MACBOOK|iMac|imac|IMAC|Mac[ -]|iPhone|iPad|iPod|iBook|PowerBook|powerbook|Apple Watch|AirPods|Laptop|laptop|PC|Aspire|ASPIRE|Acer|ACER|Dell|DELL|XPS|Latitude|LATITUDE|Computer|computer)|(\047s |\342\200\231s |\\+[Uu]2019s |\\M-b\\M\^@\\M\^Ys |\\342\\200\\231s )(Mouse|mouse|Keyboard|keyboard|Trackpad|trackpad|Magic|Power Mac|Time Capsule|AirPort|HD|Disk|disk|Drive|drive|Backup|USB|Public Folder))/)) {
			k = substr(s, RSTART, RLENGTH); o = o substr(s, 1, RSTART - 1); s = substr(s, RSTART + RLENGTH)
			if (k !~ /^(user[0-9]|other[0-9]|someone|Apple|This|That|Its|It.s|it.s|the.s|this|macOS|[Mm]ac.s|Acer.s|Dell.s|[Ll]aptop|[Cc]omputer|[Ss]ystem|[Uu]ser.s|driver|SMBIOS|SSDT|DSDT|kext|patche)/ && (k ~ /^[A-Z]/ || k !~ /(mouse|keyboard|trackpad|computer|disk|drive|\047s laptop)$/)) { match(k, /(s-|S-|\047s |\342\200\231s |\\+[Uu]2019s |\\M-b\\M\^@\\M\^Ys |\\342\\200\\231s )/); k = "someone" substr(k, RSTART) }
			o = o k }
		return o s
	}
	function v4(s,   o, pre, k, a, i, ok) {
		o = ""
		while (match(s, /[0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*/)) {
			pre = substr(s, 1, RSTART - 1); k = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
			split(k, a, "."); ok = 1
			for (i = 1; i <= 4; i++) if (length(a[i]) > 3 || a[i] + 0 > 255) ok = 0
			if (pre ~ /[0-9A-Za-z_.]$/ || s ~ /^[0-9A-Za-z_]/ || s ~ /^\.[0-9]/) ok = 0
			if (pre ~ /(kernel\[0\]: |[Cc]ontroller |[Dd]river |[Ff]irmware |[Ff][Ww] |[Ff][Ww]=)$/) ok = 0      # Broadcom wl: 5.10.131.36
			if (pre ~ /[Vv]ersion[ :=]*[(]?$/ || pre ~ /[A-Za-z][A-Za-z0-9_-]*\.[A-Za-z][A-Za-z0-9_.-]*[ \t]*[(]?$/) ok = 0
			# 1530 pass E (E10): our apps print 4-part versions ("Install Acer EFI 2.9.9.17 - Install" became "2.x.x.x")
			if (pre ~ /(Install Acer EFI|USB Installer Maker|Collect Logs|AspireSMC|Acer5920GMonitor|SMC5920G|UVC5920G|VoodooPS2[A-Za-z]*|VoodooHDA[A-Za-z-]*|OpenCore|Lilu|VirtualSMC|AppleALC|WhateverGreen) v?$/) ok = 0
			if (k == "127.0.0.1" || k == "0.0.0.0") ok = 0
			o = o pre (ok ? a[1] ".x.x.x" : k)
		}
		return o s
	}
	function v6(s,   o, pre, k, g, n, i, ok, c) {
		o = ""
		while (match(s, /[0-9A-Fa-f:]*::[0-9A-Fa-f:]*|[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+/)) {
			pre = substr(s, 1, RSTART - 1); k = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
			n = split(k, g, ":"); ok = 1; c = 0
			for (i = 1; i <= n; i++) { if (length(g[i]) > 4) ok = 0; if (g[i] != "") c++ }
			if (c < 2 || k !~ /[0-9]/ || tolower(k) ~ /^fe80:/ || pre ~ /[0-9A-Za-z_.:]$/ || s ~ /^[0-9A-Za-z_.:]/) ok = 0
			o = o pre (ok ? g[1] ":x:x:x" : k)
		}
		return o s
	}
	function lit(l,   i, j, o, v) {
		for (i = 1; i <= nl; i++) {
			v = LV[i]; if (!index(l, v)) continue
			o = ""; while ((j = index(l, v)) > 0) {
				if ((LA[i] && (j > 1 ? substr(l, j - 1, 1) : substr(o, length(o), 1)) ~ /[A-Za-z0-9]/) || (LZ[i] && substr(l, j + length(v), 1) ~ /[A-Za-z0-9]/)) { o = o substr(l, 1, j); l = substr(l, j + 1); continue }
				o = o substr(l, 1, j - 1) LR[i]; l = substr(l, j + length(v)) }
			l = o l
		}
		return l
	}
	# cp49a: a name that is also an everyday word (mark, max, admin) goes only where a name stands: L = the text before it, R = the text after it
	function wctx(L, R) {
		if (L ~ /((context values set|principal name|[Pp]assword|publickey|\/pam|hostbased|gssapi-with-mic|authentication error|home directory|autologin|[Ss]ession [0-9]+) for|login by|(User not found|[Ii]nvalid username|failures for username:|user record for|(Created|Got) principal:)) ["\047]?$/) return 1
		if (L ~ /(reboot|rebooted|shutdown|halt|halted|sleep|powered off) by ["\047]?$/ && R !~ /^ [a-z]/) return 1
		if (R ~ /^["\047]? ?\((\/Users\/|(uid|UID)[ =]?[0-9])/ || (L ~ /( for|[Uu]ser|[Cc]redential) $/ && R ~ /^ \([0-9][0-9][0-9]+\)/)) return 1
		if (L ~ /([Gg]ot|[Uu]nknown|[Ii]nvalid|[Ii]llegal|[Aa]utologin|authenticated|authenticated as|authenticate|authenticating|authentication for|[Ll]ogin for|for|from|as|[Cc]onsole|[Cc]reating|[Ss]witch to) r?user:? ["\047\[<]?$/) return 1
		if (L ~ /(^|[^A-Za-z])([Uu]ser|USER|[Uu]ser ?[Nn]ame|[A-Za-z]+User(Name)?|USERNAME|SUDO_USER|LOGNAME|[Ll]ogin|UserName|shortUsername|[a-zA-Z]*UserNameKey)\\?["\047]? *(:|=|=>) *[(]?\\?["\047\[<]?$/) return 1
		if (L ~ /[Uu]ser ["\047\[]$/ && R ~ /^["\047\]]/) return 1
		if (L ~ /(^|[^A-Za-z])[Uu]ser $/ && R ~ /^( \((uid )?[0-9]|, uid| from [0-9a-f]+[.:]| by \(uid| logged | is not | not )/) return 1
		if (L ~ /(^|[^A-Za-z])[Uu]ser $/ && L !~ /[Pp]er [Uu]ser $/ && R ~ /^[.,;]?[ \r]*$/) return 1
		if (L ~ /(create|add|delete|remove|make)_user $/ || (L ~ /(create|add|delete|remove|make)_user ([^ ]+ )+$/ && R ~ /^[ \r]*$/)) return 1      # create_user NAME HOST NAME
		if (R ~ /^ : (TTY=|PWD=|HOST=|no tty|command not allowed|user NOT|[0-9]+ incorrect|a password is|sorry|problem|unable|\(command)/) return 1
		if (R ~ /^ to [A-Za-z0-9._-]+ on \/dev\/tty/ || (L ~ / to $/ && R ~ /^ on \/dev\/tty/) || (L ~ /started by $/ && R ~ /^, uid/) || (L ~ /mounted by $/ && R ~ /^\)/) || (L ~ /completed: record "$/ && R ~ /^"/)) return 1
		if (L ~ /^ *Name : $/ && R ~ /^ *$/) return 1
		if (L ~ /^ *$/ && (R ~ /^ +(console|tty[a-z]*[0-9]*|s[0-9][0-9][0-9]) +([A-Z0-9]|-)/ || R ~ /^ +[0-9]+ +[0-9]+[.,][0-9]+ +[0-9]+[.,][0-9]+ /)) return 1
		if (L ~ /^ *[-dlbcpsw][-rwxsStTl]+[@+.]? *[0-9]+ +$/ && R ~ /^ +[A-Za-z_0-9.\\-]+ +(-|[a-z,]+)? *[0-9]/) return 1
		if (R ~ /^  +(staff|admin|wheel|everyone)( |$)/ || R ~ /^:(staff|admin|wheel)([^A-Za-z]|$)/ || (L ~ / user:$/ && R ~ /^ (allow|deny|inherited) /)) return 1
		if (L ~ /[^ ] +[0-9]+ +$/ && R ~ /^ +(cwd|txt|twd|rtd|mem|[0-9]+[a-zA-Z]*) +(DIR|REG|CHR|BLK|FIFO|LINK|unix|IPv[46]|PIPE|KQUEUE|PSXSHM|PSXSEM|systm|[0-9a-fx]+) /) return 1
		if (R ~ /^\)/ && L ~ /((^|[^0-9])50[0-9] ?|uid[ =][0-9]+ ?|user[0-9]+ )\($/) return 1
		if (L ~ /(^|[^A-Za-z])([Uu]sers|tabs)(\/|\\+\/?|%2[Ff])$/ || L ~ /(^|[-_:])Users[-_:]$/ || (L ~ /(^|[^A-Za-z0-9])~$/ && R ~ /^\//)) return 1
		if (L ~ /[A-Za-z0-9_-]:[^ ]* $/ && R ~ /^[$] ?/) return 1
		if (L !~ /[A-Za-z0-9][._-]$/ && R ~ /^@[A-Za-z]/) return 1
		if ((L ~ /\($/ && R ~ /^\) (CMD|MAIL|ORPHAN|RELOAD|LIST|BEGIN|END|REPLACE|DELETE|login)/) || L ~ /\) (LIST|BEGIN EDIT|END EDIT|REPLACE|DELETE) \($/) return 1
		if ((L ~ /(from|to|uid)=<$/ && R ~ /^>/) || (L ~ /"Login $/ && R ~ /^"/) || (L ~ /> \[$/ && R ~ /^\] /) || (L ~ /sshd: $/ && R ~ /^(@| \[|$)/)) return 1
		if (R ~ /^\047s password/ || R ~ /^(\047|\342\200\231)s Public Folder/ || R ~ /^,[0-9A-F]+-[0-9A-F]+-[0-9A-F]+-[0-9A-F]+-/) return 1
		if (L ~ /^[ \t]*(<key>[A-Za-z]*([Uu]ser|[Uu]ser[Nn]ame|[Oo]wner)<\/key>[ \t]*)?<string>$/ && R ~ /^<\/string>/ && (L ~ /<key>/ || p ~ /<key>[A-Za-z]*([Uu]ser|[Uu]ser[Nn]ame|[Oo]wner)<\/key>[ \t\r]*$/)) return 1
		return 0
	}
	function wn(s, v, r,   o, j, L, R) {
		o = ""
		while ((j = index(s, v)) > 0) {
			L = o substr(s, 1, j - 1); R = substr(s, j + length(v))
			if ((L !~ /[A-Za-z0-9]$/ || L ~ /%2[Ff]$/) && R !~ /^[A-Za-z0-9]/ && wctx(L, R)) { o = L r; s = R; continue }
			o = L substr(v, 1, 1); s = substr(s, j + 1)
		}
		return o s
	}
	function hom(l,   o, k) {      # a home folder of someone who is not in the list
		o = ""
		while (match(l, /\/Users\/[A-Za-z0-9._-]+/)) { k = substr(l, RSTART + 7, RLENGTH - 7); o = o substr(l, 1, RSTART + 6)
			o = o ((k ~ /^(Shared|Guest|Deleted|other|(user|other)[0-9]+)([^A-Za-z0-9].*)?$/ || k ~ /^[.]/) ? k : "other")
			l = substr(l, RSTART + RLENGTH) }
		return o l
	}
	function hst(l,   h, z) {      # the computer in a system.log line, and where a line says it: an older name of this laptop, or another one
		if (index(l, "etting hostname to \"") && l !~ /ostname to "(localhost|This-Laptop)/) sub(/ostname to "[^"]*"/, "ostname to \"Other-Laptop\"", l)
		if (l ~ /^Host Name: +[^ ]/ && l !~ /^Host Name: +(localhost|This-Laptop)/) return "Host Name:      Other-Laptop"
		if (!match(l, /^[A-Z][a-z][a-z] [ 0-9][0-9] [0-9][0-9]:[0-9][0-9]:[0-9][0-9] [^ ]+ /)) return l
		h = substr(l, 17, RLENGTH - 17); z = substr(l, RLENGTH + 1)
		if (h ~ /^(localhost|This-Laptop|[Mm]ac|i[Mm]ac|[Mm]ac[Bb]ook.*|[Mm]ac-.*|[Mm]acintosh.*|[Ll]aptop|[0-9]+|[^A-Za-z0-9]*)$/ || h ~ /[]:[]/ || z !~ /^([^ ]+\[[0-9]+\]|kernel:)/) return l
		return substr(l, 1, 16) "Other-Laptop " z
	}
	function eml(s,   o, k) {      # mail addresses (Apple IDs)
		o = ""
		while (match(s, /[A-Za-z0-9._%+-]+@[A-Za-z][A-Za-z0-9-]*(\.[A-Za-z0-9-]+)*\.[A-Za-z][A-Za-z]+/)) { k = substr(s, RSTART, RLENGTH); o = o substr(s, 1, RSTART - 1)
			s = substr(s, RSTART + RLENGTH); o = o ((k ~ /\.(png|jpg|gif|icns|tiff|pdf|plist|kext|dylib|local)$/) ? k : "(mail address)") }
		return o s
	}
	function one(l,   v, r, k, o, s, g, i, j) {
		if (nl && (ln in H)) l = lit(l)
		for (i = 1; i <= nw; i++) if (index(l, WN[i])) l = wn(l, WN[i], WR[i])
		l = hst(l); if (index(l, "/Users/")) l = hom(l)
		if (index(l, "@")) l = eml(l)
		if (index(l, "ff:fe")) gsub(/[0-9A-Fa-f]+:[0-9A-Fa-f]*ff:fe[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f]+/, "REDACTED", l)      # an address made from the hardware address
		if (index(l, "AirPort: Link ")) sub(/".*" - [0-9A-Fa-f]+ - /, "\"(network)\" - REDACTED - ", l)
		if (index(l, "s-") || index(l, "S-") || index(l, "\047s ") || index(l, "\342\200\231s ") || index(l, "2019s ") || index(l, "\\M^Ys ") || index(l, "\\231s ")) l = cn(l)
		if (hs || l ~ HP) l = hid(l)
		if (l ~ SL) l = ser(l)
		if (index(l, "oc") || index(l, "oord") || index(l, "itude")) l = geo(l)
		if (l ~ /[0-9]\.[0-9][0-9]*\.[0-9][0-9]*\.[0-9]/) l = v4(l)
		if (index(l, "::") || l ~ /[0-9A-Fa-f]:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]+:[0-9A-Fa-f]/) l = v6(l)
		if (d && l ~ /<\/data>/) d = 0
		if (d) { sub(/[^ \t].*/, "REDACTED", l); return l }
		k = index(p, "<key>") && (p ~ /<key>[^<]*(MLB|[Ss]erial([ _-]?[Nn]um(ber)?)?([Ss]tring)?|SystemSerialNumber|SystemUUID|SmUUID|ROM|BoardSerialNumber|ChassisSerialNumber|system-id|SSN)<\/key>[ \t\r]*$/)
		if (k && l ~ /^[ \t]*<data>[ \t]*$/) d = 1
		if (k && l ~ /^[ \t]*<(string|data|integer)>/ && match(l, />[^<]*</)) {
			v = substr(l, RSTART + 1, RLENGTH - 2); r = (p ~ /ROM|system-id/ || length(v) < 8) ? "REDACTED" : "…" substr(v, length(v) - 3)
			l = substr(l, 1, RSTART) r substr(l, RSTART + RLENGTH - 1) }
		if (index(l, "<key>") && l ~ /<key>[^<]*(MLB|[Ss]erial([ _-]?[Nn]um(ber)?)?([Ss]tring)?|SystemSerialNumber|SystemUUID|SmUUID|ROM|BoardSerialNumber|ChassisSerialNumber|system-id|SSN)<\/key>[ \t]*<(string|data)>[^<]/) {
			o = ""; s = l
			while (match(s, /<key>[^<]*(MLB|[Ss]erial([ _-]?[Nn]um(ber)?)?([Ss]tring)?|SystemSerialNumber|SystemUUID|SmUUID|ROM|BoardSerialNumber|ChassisSerialNumber|system-id|SSN)<\/key>[ \t]*<(string|data)>[^<]*</)) {
				g = substr(s, RSTART, RLENGTH); i = index(g, "</key>"); j = i + 5 + index(substr(g, i + 6), ">")
				v = substr(g, j + 1, length(g) - j - 1)
				r = (g ~ /ROM|system-id/ || length(v) < 8) ? "REDACTED" : "\342\200\246" substr(v, length(v) - 3)
				o = o substr(s, 1, RSTART - 1) substr(g, 1, j) r "<"; s = substr(s, RSTART + RLENGTH)
			}
			l = o s
		}
		p = l
		return trg(l) ? "\001" l : l
	}
	BEGIN { while ((getline x < ENVIRON["CC_PCW"]) > 0) { split(x, q, "\t"); WN[++nw] = q[1]; WR[nw] = q[2] }
		while ((getline x < ENVIRON["CC_PLITS"]) > 0) { nl++; split(x, q, "\t"); LV[nl] = q[1]; LR[nl] = q[2]; LW[nl] = (q[3] == "w"); LA[nl] = (LW[nl] && q[1] ~ /^[A-Za-z0-9]/); LZ[nl] = (LW[nl] && q[1] ~ /[A-Za-z0-9]$/) }
		while ((getline f < ENVIRON["CC_PFILES"]) > 0) {
			p = ""; d = 0; hs = 0; ln = 0; split("", H)
			while ((getline x < (f ".ln")) > 0) H[x + 0] = 1
			close(f ".ln")
			while ((getline l < (f ".t")) > 0) {
				ln++; l = one(l)
				if (substr(l, 1, 1) == "\001") { print l > ENVIRON["CC_PCOMB"]; print "\001\002\001" > (f ".a") } else print l > (f ".a")
			}
			close(f ".t"); close(f ".a")
		}
		close(ENVIRON["CC_PCOMB"]); print "ok " (nl + nw)
	}'
CC_X=$(find . -type f \( -name '*.bz2' -o -name '*.gz' \) -print 2>/dev/null | tee .pz.txt | LC_ALL=C awk 'END { print NR }')      # unpacked, so they are checked too
[ -n "$CC_X" ] && [ "$CC_X" = "$(cc_nr .pz.txt)" ] || cc_pbad "listing the archives"
while IFS= read -r f; do
	case "$f" in *.bz2) CC_X=bzcat ;; *) CC_X=gzcat ;; esac
	if ! $CC_X "$f" > "${f%.*}" 2>/dev/null; then
		if $CC_X "$f" > /dev/null 2>&1; then cc_pbad "unpacking" "$f"; continue; fi
		echo "a damaged archive, kept as far as it unpacks: ${f#./}" >> privacy.txt
	fi
	rm -f "$f"
done < .pz.txt
rm -f .pz.txt
CC_PRIVN=0
find . -type f \( -name '*_*.crash' -o -name '*_*.ips' -o -name '*_*.panic' -o -name '*_*.spin' -o -name '*_*.hang' -o -name '*_*.diag' \) -print 2>/dev/null | while IFS= read -r f; do
	n=$(echo "${f##*/}" | LC_ALL=C sed -E 's/(_[0-9]{4}-[0-9]{2}-[0-9]{2}-[0-9]{6}(-[0-9]+)?)_[^.]+(\.[A-Za-z_.]+)$/\1\3/')
	[ "$n" = "${f##*/}" ] || [ -e "${f%/*}/$n" ] || mv "$f" "${f%/*}/$n" 2>/dev/null
done
cc_ufiles
# 1530b: file names with the local host name in them (powerstats_<date>_<host>.diag)
if [ ${#CC_PLH} -ge 3 ]; then
	find . -type f -name "*$CC_PLH*" -print 2>/dev/null | while IFS= read -r f; do
		mv "$f" "${f%/*}/$(echo "${f##*/}" | sed "s/$CC_PLH/This-Laptop/g")" 2>/dev/null
	done
fi
# cp10k: another system's file over 8 MB keeps its last 8 MB (one NUL-padded 34 MB syslog sank a whole bundle)
find ./other-systems -type f -size +16384 -print 2>/dev/null | while IFS= read -r f; do
	tail -c 8388608 "$f" > "$f.cut" 2>/dev/null && mv "$f.cut" "$f" && echo "cut to its last 8 MB: ${f#./}" >> privacy.txt
done
# text = what grep calls text, and every log / report / plist by its name (a log with a few NUL bytes counts as binary
# for grep; its NULs go); kernels and caches stay as they are
CC_X=$({ LC_ALL=C grep -r -I -l '' . 2>/dev/null
  find . -type f \( -name '*.txt' -o -name '*.log' -o -name '*.log.*' -o -name '*.crash' -o -name '*.panic' -o -name '*.ips' -o -name '*.spin' -o -name '*.hang' -o -name '*.diag' \) -print && echo '~cc-end'; } | LC_ALL=C sed 's|^\./||; s|^|./|' | LC_ALL=C sort -u | {
	n=0; e=""
	while IFS= read -r f; do
		[ "$f" = './~cc-end' ] && { e=ok; continue; }
		[ -f "$f" ] || continue
		[ -r "$f" ] || { rm -f "$f"; echo "left out (it cannot be read): ${f#./}" >> privacy.txt; continue; }
		printf '%s\n' "$f" >&3; n=$((n + 1))
	done; echo "$n$e"; } 3> "$CC_PLIT.f")
[ "$CC_X" = "$(cc_nr "$CC_PLIT.f")ok" ] || cc_pbad "listing the files"
cc_pstage "replacing them in $(wc -l < "$CC_PLIT.f" | tr -d ' ') files ($(wc -l < "$CC_PLITS" | tr -d ' ') values)"
LC_ALL=C awk -F '\t' '{ print ($3 == "w" ? "\002" : "") $1 }' "$CC_PLITS" > "$CC_PLIT.all" 2>/dev/null
[ "$(cc_nr "$CC_PLIT.all")" = "$(cc_nr "$CC_PLITS")" ] || cc_pbad "listing this machine's values"
CC_X=""; [ -n "$CC_BAD" ] || [ ! -s "$CC_PLIT.all" ] || { cc_fgrep q /dev/null /dev/null; [ "$CC_FGP" = grep ] || CC_X=$(cc_fgrep s "$CC_PLIT.all" "$CC_PLIT.f" 2>/dev/null); }
[ -n "$CC_BAD" ] || [ "$CC_X" = "ok $(cc_nr "$CC_PLIT.f")" ] || while IFS= read -r f; do      # no perl, or it stopped: file by file
	LC_ALL=C tr -d '\000' < "$f" > "$f.t" 2>/dev/null
	# the copy is the file less its NULs; else (a tr that cannot do this, or no room) perl, which says when a write fails
	CC_X=$(wc -c < "$f" 2>/dev/null); CC_B=$(wc -c < "$f.t" 2>/dev/null); CC_X=$((${CC_X:-0})); CC_B=$((${CC_B:-0}))
	if [ $CC_X != $CC_B ] && [ $CC_X != $((CC_B + $(LC_ALL=C tr -cd '\000' < "$f" 2>/dev/null | wc -c))) ]; then
		LC_ALL=C perl -e 'while (<STDIN>) { s/\0//g; print or exit 3 } close(STDOUT) or exit 3' < "$f" > "$f.t" 2>/dev/null || { cc_pbad "copying" "$f"; break; }
	fi
	if [ -s "$CC_PLIT.all" ]; then cc_fgrep n "$CC_PLIT.all" "$f.t" > "$f.ln" 2>/dev/null; [ $? -le 1 ] || { cc_pbad "searching" "$f"; break; }; else : > "$f.ln"; fi
done < "$CC_PLIT.f"
CC_PFILES="$CC_PLIT.f"; CC_PCOMB="$CC_PLIT.c"; export CC_PFILES CC_PCOMB
if [ -z "$CC_BAD" ]; then
	: > "$CC_PCOMB"
	[ "$(LC_ALL=C awk "$CC_PAWK" < /dev/null 2>/dev/null)" = "ok $(($(cc_nr "$CC_PLITS") + CC_PWN))" ] || cc_pbad "replacing the values"
	LC_ALL=C sed -E -f "$CC_PSED" "$CC_PCOMB" > "$CC_PCOMB.s" 2>/dev/null || cc_pbad "applying the rules"
	[ "$(cc_nr "$CC_PCOMB")" = "$(cc_nr "$CC_PCOMB.s")" ] || cc_pbad "applying the rules"
fi
if [ -z "$CC_BAD" ]; then   # put back, then every file's new copy must have as many lines as it had
	CC_X=$(LC_ALL=C awk 'BEGIN { c = ENVIRON["CC_PCOMB"] ".s"; L = ENVIRON["CC_PFILES"]
	while ((getline f < L) > 0) {
		n = 0
		while ((getline l < (f ".a")) > 0) { if (l == "\001\002\001") if ((getline l < c) != 1) { print f; exit }; print l > (f ".px"); n++ }
		close(f ".a"); if (n) close(f ".px")
	}
	if ((getline l < c) > 0) { print "./privacy.txt"; exit }
	close(L)
	while ((getline f < L) > 0) {
		n = 0; while ((getline l < (f ".t")) > 0) n++
		close(f ".t"); if (!n) continue
		while ((getline l < (f ".px")) > 0) n--
		close(f ".px"); if (n) { print f; exit }
	}
	print "ok" }' < /dev/null 2>/dev/null)
	[ "$CC_X" = ok ] || cc_pbad "putting the lines back" "$CC_X"
fi
rm -f "$CC_PCOMB" "$CC_PCOMB.s"
while IFS= read -r f; do
	if [ -z "$CC_BAD" ] && [ -s "$f.px" ] && ! cmp -s "$f" "$f.px"; then
		if mv -f "$f.px" "$f"; then CC_PRIVN=$((CC_PRIVN + 1)); else cc_pbad "replacing" "$f"; fi
	fi
	rm -f "$f.t" "$f.a" "$f.ln" "$f.px"
done < "$CC_PLIT.f"
if [ -n "$CC_BAD" ]; then
	cc_phalf; rm -f "$CC_PSED" "$CC_PLIT" "$CC_PLIT".*
	echo "privacy pass stopped: $CC_BAD did not work (the disk is full, or a system tool failed)" >> privacy.txt
	echo "privacy check FAILED: ${CC_PF#./}" >> privacy.txt; return 1
fi
rm -f "$CC_PSED"
echo "files with serial numbers, UUIDs, MAC addresses or device names removed: $CC_PRIVN" | tee -a privacy.txt >> system.txt
printf 'files with serial numbers, UUIDs, MAC addresses or device names removed: %s\n' "$CC_PRIVN" | cat - quick-look.txt > .ql.txt 2>/dev/null && mv .ql.txt quick-look.txt
cc_pstage "final check"
# the check: no MAC address in any text file and none of this machine's values in any file, else no zip
CC_OSN=0
while :; do      # cp17a: again after each file of another system that is left out (8 at most, then the whole folder goes)
CC_PF=""; CC_PWHY="a hardware address"
CC_H='[0-9A-Fa-f]'; CC_HH="$CC_H$CC_H?"      # awk (fast); its regex has no {n}: 10.4's awk lacks it
[ "$(LC_ALL=C awk "$CC_PMACF"'BEGIN { while ((getline f < ENVIRON["CC_PFILES"]) > 0) { while ((r = (getline l < f)) > 0) if (mac(l)) { print f; exit }
	if (r < 0) { print f; exit }; close(f) }; print "ok" }' < /dev/null 2>/dev/null)" = ok ] || while IFS= read -r f; do      # which file, one by one
	[ -f "$f" ] && [ "$(LC_ALL=C awk -v re="$CC_HH:$CC_HH:$CC_HH:$CC_HH:$CC_HH:$CC_HH|$CC_H$CC_H-$CC_H$CC_H-$CC_H$CC_H-$CC_H$CC_H-$CC_H$CC_H-$CC_H$CC_H" '$0 ~ re { f = 1; exit } END { print f ? "hit" : "ok" }' "$f" 2>/dev/null)" != ok ] && { CC_PF=$f; break; }
done < "$CC_PLIT.f"
# cp12 (P1): no value of a hibernation key variable is left
[ -n "$CC_PF" ] || { CC_PWHY="a serial number or a hibernation key"; false; } || CC_PF=$(LC_ALL=C awk "$CC_HAWK"'BEGIN { while ((getline f < ENVIRON["CC_PFILES"]) > 0) { hs = 0
	while ((getline l < f) > 0) { if (hs || l ~ HP) if (hid(l) != l) { print f; exit }
		if (l ~ SL) if (ser(l) != l) { print f; exit }
		if (index(l, "oc") || index(l, "oord") || index(l, "itude")) if (geo(l) != l) { print f; exit } }
	close(f) }; print "ok" }' < /dev/null 2>/dev/null)
case "$CC_PF" in ok) CC_PF="" ;; '') CC_PF=./privacy.txt; echo "privacy pass stopped: the final check gave no result" >> privacy.txt ;; esac
# collect-common: a binary file (not a kernel or cache) with one of the literals is removed and named in privacy.txt
if [ -z "$CC_PF" ] && [ -s "$CC_PLIT" ]; then
	find . -type f ! -name mach_kernel ! -name kernel ! -name 'kernelcache*' ! -name 'prelinkedkernel*' ! -name '*.mkext' -print 2>/dev/null |
	while IFS= read -r f; do
		LC_ALL=C grep -q -x -F -e "$f" "$CC_PLIT.f" 2>/dev/null && continue      # cp10b: checked as text above
		LC_ALL=C grep -q -I '' "$f" 2>/dev/null && continue
		cc_fgrep q "$CC_PLIT" "$f" 2>/dev/null && { rm -f "$f"; echo "removed (a binary file holding a private detail): ${f#./}" >> privacy.txt; }
	done
fi
# (every file but Apple's own kernels and kext caches: they cannot hold these, and a short network name could be in them)
if [ -z "$CC_PF" ] && [ -s "$CC_PLIT" ]; then
	CC_X=$(find . -type f ! -name mach_kernel ! -name kernel ! -name 'kernelcache*' ! -name 'prelinkedkernel*' ! -name '*.mkext' -print 2>/dev/null | tee "$CC_PLIT.k" | LC_ALL=C awk 'END { print NR }')
	CC_PWHY="one of this machine's own values or names"
	if [ -n "$CC_X" ] && [ "$CC_X" = "$(cc_nr "$CC_PLIT.k")" ]; then CC_PF=$(cc_fgrep l "$CC_PLIT" "$CC_PLIT.k" 2>/dev/null); else CC_PF=""; fi
	case "$CC_PF" in ok) CC_PF="" ;; '') CC_PF=./privacy.txt; echo "privacy pass stopped: the final search gave no result" >> privacy.txt ;; esac; rm -f "$CC_PLIT.k"
fi
case "$CC_PF" in ./other-systems/*) ;; *) break ;; esac
[ "$CC_OSN" -lt 8 ] && [ -f "$CC_PF" ] && rm -f "$CC_PF" && [ ! -e "$CC_PF" ] || break
CC_OSN=$((CC_OSN + 1)); echo "left out ($CC_PWHY was still in it after the privacy pass): ${CC_PF#./}" >> privacy.txt
done
rm -f "$CC_PLIT" "$CC_PLIT.f" "$CC_PLIT.l" "$CC_PLIT.all"
[ -z "$CC_PF" ] || { echo "privacy check FAILED: ${CC_PF#./} ($CC_PWHY)" >> privacy.txt; return 1; }
	CC_CHECKED=1
	return 0
}

# cc_privacy_try <seconds>: cc_privacy_run in the background (stdin /dev/null) with that time limit and a line every 60 s.
# 0 = passed, 1 = a private detail is left (CC_PF), 2 = not finished in time or no result.
cc_privacy_try() {
	rm -f .privacy.rc
	cc_pdir || { echo "privacy pass stopped: no private temporary folder in /tmp" >> privacy.txt; CC_PF=./privacy.txt; return 2; }   # cp10s
	( cc_privacy_run; echo "$? ${CC_PF:-}" > .privacy.rc ) < /dev/null &
	CC_PP=$!; CC_PW=0
	while kill -0 "$CC_PP" 2>/dev/null; do
		if [ "$CC_PW" -ge "$1" ]; then
			cc_killtree "$CC_PP"; CC_PP=""; cc_pdrm; rm -f .privacy.rc 2>/dev/null
			echo "privacy pass stopped: not finished after $CC_PW s ($(grep '^privacy step:' privacy.txt 2>/dev/null | tail -n 1))" >> privacy.txt
			cc_phalf; CC_PF=./privacy.txt; return 2
		fi
		sleep 2; CC_PW=$((CC_PW + 2))
		[ $((CC_PW % 60)) -eq 0 ] && echo "Still checking for private details ($CC_PW s)…"
	done
	wait "$CC_PP" 2>/dev/null; CC_PP=""; cc_pdrm
	if [ ! -s .privacy.rc ]; then
		echo "privacy pass stopped without a result ($(grep '^privacy step:' privacy.txt 2>/dev/null | tail -n 1))" >> privacy.txt
		cc_phalf; CC_PF=./privacy.txt; return 2
	fi
	read CC_PRC CC_PF < .privacy.rc; rm -f .privacy.rc
	[ "$CC_PRC" = 0 ] && { CC_PF=""; return 0; }
	CC_PF=${CC_PF:-./privacy.txt}; return 1
}
# cc_privacy: the privacy pass with a time limit (CC_PRIV_LIMIT, default 900 s). cp10b: when it does not finish with the
# other systems' copied logs, other-systems/ is left out (said in privacy.txt, system.txt, quick-look.txt) and the pass
# runs again on this system's files (CC_PRIV_LIMIT2, default 600 s), so a slow pass still gives a usable bundle. Only a
# second time-out, or a value left behind, ends with "privacy check FAILED" (no zip, NOT-CHECKED marker).
cc_privacy() {
	CC_PS0=$(date +%s)
	cc_privacy_try "${CC_PRIV_LIMIT:-900}"; CC_PRC=$?
	CC_X=""
	if [ "$CC_PRC" = 2 ] && [ -d other-systems ]; then
		CC_X="the privacy pass did not finish in ${CC_PRIV_LIMIT:-900} s with the other systems' logs ($(du -sk other-systems 2>/dev/null | cut -f1) KB): other-systems/ was left out and the pass ran again on this system's files"
	elif [ "$CC_PRC" = 1 ] && [ -d other-systems ]; then
		# cp10k (1530l Lion bundle): a private detail left in another system's log no longer sinks the whole bundle
		case "$CC_PF" in ./other-systems/*|other-systems/*) CC_X="a private detail was left in ${CC_PF#./} after the privacy pass: other-systems/ was left out and the pass ran again on this system's files" ;; esac
	fi
	if [ -n "$CC_X" ]; then
		rm -rf other-systems
		echo "$CC_X" >> privacy.txt
		[ -f system.txt ] && echo "notes: $CC_X" >> system.txt
		[ -f quick-look.txt ] && printf '%s\n' "$CC_X" | cat - quick-look.txt > .ql.txt 2>/dev/null && mv .ql.txt quick-look.txt
		echo "Checking for private details again, without the other systems' logs…"
		cc_privacy_try "${CC_PRIV_LIMIT2:-600}"; CC_PRC=$?
	fi
	echo "privacy step: done at $(( $(date +%s) - CC_PS0 )) s (result $CC_PRC)" >> privacy.txt
	[ "$CC_PRC" = 0 ] && { CC_PF=""; CC_CHECKED=1; rm -f NOT-CHECKED-FOR-PRIVATE-DETAILS.txt; return 0; }
	[ "$CC_PRC" = 2 ] && echo "privacy check FAILED: not finished in time ($(grep '^privacy step:' privacy.txt 2>/dev/null | grep -v ': done at' | tail -n 1))" >> privacy.txt
	CC_PF=${CC_PF:-./privacy.txt}; return 1
}

# <<< collect-common 1.53
trap cc_cleanup EXIT   # cp10z (F1/N2): the kext list copy never stays in /tmp
cc_kload   # cp10u: kextstat once per run (a 60 s limit); every cc_kgrep after this greps that copy
# cp27a (the owner 27 Dec): EFI5920G_LOG_ONLY=vacuumtube or touchscreen (XPSSMC_LOG_ONLY too) collects only that, into a small zip of its own
ONLY=${XPSSMC_LOG_ONLY:-${EFI5920G_LOG_ONLY:-}}; case "$ONLY" in vacuumtube) OK=VacuumTube ;; touchscreen) OK=Touchscreen ;; performance) OK=Performance ;; wireless) OK=Wireless ;; input) OK=Input ;; *) ONLY=""; OK=XPS ;; esac
cc_machine; case "$OK" in XPS) OK=$CC_MN ;; *) OK="$CC_MN-$OK" ;; esac      # cp42a: the machine this really is
O="$BASE/$OK-logs-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$O" && cd "$O" || fail "Couldn't create the folder $(basename "$O") in $BASE: the disk is full or read-only."
cc_traps "$O" 'if [ "$(id -u)" = 0 ] && [ -d "$O" ]; then CBO="${SUDO_UID:-$(stat -f %u /dev/console 2>/dev/null)}"; case "$CBO" in [1-9]*) chown -R "$CBO" "$O" 2>/dev/null ;; esac; fi; rm -rf "$O/.lg"'; cc_header collect-xps-logs "cp49a (31 Dec 2026, block 1.53, one search per window)"   # cp1
echo "Collecting logs from this laptop into $(basename "$O")…"
RUN0=$(date +%s); S=0; STOT=19   # priv2: + privacy; cp28a: + hardware, Wi-Fi and Bluetooth, what works
# cp28a: the performance test is asked for, as on the Acer side. EFI5920G_LOG_PERF=1 / 0 = the app's pop-up was answered; an app that does not ask = left out
PERF=""; PERFW="LEFT OUT: this version of the Collect Logs app does not ask for it"
case "$ONLY,${XPSSMC_LOG_PERF:-${EFI5920G_LOG_PERF:-}}" in ,1) PERF=1 ;; ,0) PERFW="LEFT OUT: you chose to" ;;
,*) if [ -z "$GUI" ] && [ -t 0 ]; then
	echo "Include the performance test? It is mildly annoying and takes a bit (5 to 10 minutes): the fans get loud, and the laptop should be left alone."
	printf 'Return includes it, N and Return leaves it out: '; read -r a; case "$a" in [nN]*) PERFW="LEFT OUT: you chose to" ;; *) PERF=1 ;; esac
elif [ -z "$GUI" ]; then PERFW="LEFT OUT: nobody was there to ask"; fi ;; esac
step() { S=$((S + 1)); [ -n "$GUI" ] && echo "@@STEP $S/$STOT $*"; [ -d "${O:-/nonexistent}" ] && echo "step: $* ($(date +%H:%M:%S))" >> "$O/collector.txt" 2>/dev/null; echo "Collecting $* ($S of $STOT)…"; }
# tmo <seconds> <command...>: runs it, stops it when it takes longer (macOS has no timeout); non-zero when it was stopped
tmo() { local s=$1 p w r; shift; "$@" & p=$!; ( sleep "$s"; kill -TERM $p 2>/dev/null && { sleep 2; kill -KILL $p 2>/dev/null; } ) >/dev/null 2>&1 & w=$!
	[ "$(exec sh -c 'echo $PPID')" = "$$" ] || trap "cc_killtree $p; cc_killtree $w; exit 130" INT   # cp13 (C2): as cc_limit
	wait $p 2>/dev/null; r=$?; [ "$(exec sh -c 'echo $PPID')" = "$$" ] || trap 'exit 130' INT; if kill -0 $w 2>/dev/null; then cc_killtree $w; wait $w 2>/dev/null; else r=124; fi; return $r; }
# cp10f (XPS 17 Dec bundle -115559: 13 sections ended 240 s apart, each its own whole-boot log show running out of
# time, and their files were left empty with no word of it): the big log queries start once, side by side, at
# "power and sleep settings" (lgo, 420 s each); each section reads its copy (lgcat) and lgnote says in the file when
# the query was stopped (cut short, so empty is not "nothing happened") or found nothing.
LG="$O/.lg"; mkdir -p "$LG"
echo "The hidden .lg folder in here holds raw log text (it can name songs, accounts and devices). It is removed when the run ends; after a force quit it can still be there." >> "$O/NOT-CHECKED-FOR-PRIVATE-DETAILS.txt" 2>/dev/null   # cp12
lgo() { local n=$1 i=0 b r; shift; ( if [ -n "${LGAFTER:-}" ]; then while [ ! -f "$LG/$LGAFTER.end" ] && [ $i -lt 1000 ]; do sleep 1; i=$((i + 1)); done; fi; b=$(date +%s); tmo $([ -n "${LGB:-}" ] && echo 240 || echo 300) log show "$@" < /dev/null > "$LG/$n" 2>/dev/null; r=$?; case $r in 124|137|143) LC_ALL=C grep '^20' "$LG/$n" | tail -n 1 | LC_ALL=C sed -n -E 's/^(20[0-9-]+ [0-9:]{8}).*/this file ends at \1/p' > "$LG/$n.cov" ;; esac; echo "log search $n: $(($(date +%s) - b)) s, result $r" >> "$O/collector.txt"; echo $r > "$LG/$n.rc" ) & CC_JOBS="${CC_JOBS:-} $!"; }   # cp10z (N3): a Stop ends it too (cc_cleanup)
cmask() { LC_ALL=C sed -E -e 's/([0-9A-Fa-f]{2}:){3,}[0-9A-Fa-f]{2}/(address)/g' -e 's/[.][.]:[0-9A-Fa-f]{2}:[0-9A-Fa-f]{2}/(address)/g' -e 's/peer [0-9A-Fa-f]*:[0-9A-Fa-f:]*/peer (address)/g' -e 's/ [0-9a-f]{2}:[0-9a-f]{2};/ (address);/g'; }      # cp33a: also the last two bytes the Wi-Fi driver shows of another device's address
lgcat() { local i=0; while [ ! -f "$LG/$1.rc" ] && [ $i -lt 1500 ]; do sleep 1; i=$((i + 1)); done; cat "$LG/$1" 2>/dev/null; }
lgkey() { LC_ALL=C grep -v -i -E "sending key|key[ _-]?(codes?|down|up|press|stroke|equiv|event|char)|keyboard ?event|flags ?changed|characters?[ =:]|typed|unicode|usage ?page ?[:=]? ?(0x0*)?7([^0-9a-f]|$)" | LC_ALL=C cut -c1-1000; }   # cp17f: no line with key data
lgnote() { local r; r=$(cat "$LG/$1.rc" 2>/dev/null)
	[ -z "${LGB:-}" ] || [ ! -s "$2" ] || echo "(collected on battery: searches of 3 hours covered 1, those of 12 hours covered 6)" >> "$2"
	if [ "$r" = 125 ]; then echo "(the log search for this could not be split into its parts, so this file is incomplete; an empty or short file here does NOT mean nothing happened)" >> "$2"   # cp10z (N4)
	elif case "$r" in ""|124|137|143) true ;; *) false ;; esac; then echo "(stopped: the log search for this ran out of time, $(cat "$LG/$1.cov" 2>/dev/null | grep . || echo "so this file is cut short"); an empty or short file here does NOT mean nothing happened)" >> "$2"
	elif [ ! -s "$2" ]; then echo "(nothing of this kind in this boot's log${LGB:+; collected on battery, with shorter searches})" >> "$2"; fi; }
# cp25a (xps-1224s, the owner 25 Dec): from XPSSMC 1.4.20 on, a start without -liludbgall (the Release install) keeps no logs of ours. Say so
# first, with the dates of the old files. An unknown version or boot-arg list says nothing. @@NOTE: for the app
REL=""; RTXT="This laptop runs the Release install, which keeps no XPSSMC logs. To record a problem, install again with Troubleshooting, restart, let it happen, then run Collect Logs."
relver() { cc_kgrep 'org[.]xpssmc[.]kext ' 2>/dev/null | LC_ALL=C sed -n 's/.*org[.]xpssmc[.]kext (\([0-9][0-9.]*\)).*/\1/p' | head -n 1 | awk -F. '{ v = $1 * 10000 + $2 * 100 + $3; if (v >= 10420) print "quiet" }'; }
relold() { [ -n "$REL" ] && [ -f "$1" ] && echo "(Release install: nothing new is written here; this file is from $(stat -f '%Sm' -t '%Y-%m-%d %H:%M' "$1" 2>/dev/null))"; return 0; }
if RB=$(sysctl -n kern.bootargs 2>/dev/null) && [ -n "$RB" ]; then case " $RB " in *" -liludbgall "*) ;; *) [ "$(relver)" = quiet ] && REL=1 ;; esac; fi
if [ -n "$REL" ]; then
	{ echo "$RTXT"; echo; echo "Old files from before, when they were last written:"
	  wh=$(dscl . -read "/Users/$(stat -f %Su /dev/console 2>/dev/null)" NFSHomeDirectory 2>/dev/null | awk '{ print $2 }')
	  for w in wake.log combojack.log touch.log; do for f in "/Library/Logs/XPSSMC/$w" ${wh:+"$wh/Library/Logs/XPSSMC/$w"}; do
		[ -f "$f" ] && echo "  $w: $(stat -f '%Sm' -t '%Y-%m-%d %H:%M' "$f" 2>/dev/null)"; done; done
	  echo; echo "Still current: crash reports, power logs, device readings, the installer's log, and the state lines of Hibernate/hibtest.log."
	} > RELEASE-INSTALL.txt
	echo "NOTE: $RTXT" >> collector.txt; [ -n "$GUI" ] && echo "@@NOTE $RTXT"; echo "$RTXT"
fi
# cp27a: the touchscreen's two parts as functions (moved, not changed), so that they can be collected alone
touch_wake() {
# cp10h (XPSSMC 1.4.13 tsd1, touchscreen wake panic fix): its touch-detach / touch-back properties and this boot's lines
{ echo "== XPSSMC touch-detach / touch-back"; ioreg -r -c XPSSMC -l -w0 2>/dev/null | grep -E '"touch-(detach|back)"' || echo "(not published: XPSSMC older than 1.4.13)"
  echo; echo "== this boot (log, then dmesg)"; grep -h -E 'XPSSMC: (VoodooI2C taken off|touchscreen after wake)' kernel-boot.txt dmesg.txt 2>/dev/null | head -n 400 || echo "(none)"
} > touchscreen-wake.txt 2>&1
}
touch_use() {
# cp15: the touchscreen log of the menu app (tlg1, touchscreen thread, build/xps-touch/tlg1): how touches went, never text, names,
# apps or positions. Allow-list: a line that is not exactly in this form is left out. The report is touch-report.sh 042a3d71, one bracket added (macOS awk stopped there).
TLR='AXButton|AXCheckBox|AXRadioButton|AXSegment|AXPopUpButton|AXMenuButton|AXMenuItem|AXMenuBarItem|AXMenuBar|AXMenu|AXLink|AXSlider|AXIncrementor|AXStepper|AXComboBox|AXDisclosureTriangle|AXTextField|AXSecureTextField|AXTextArea|AXSearchField|AXStaticText|AXImage|AXGroup|AXRadioGroup|AXTabGroup|AXRow|AXColumn|AXCell|AXTable|AXOutline|AXList|AXBrowser|AXGrid|AXScrollArea|AXScrollBar|AXSplitter|AXSplitGroup|AXToolbar|AXWindow|AXSheet|AXDrawer|AXPopover|AXColorWell|AXDateField|AXTimeField|AXHandle|AXValueIndicator|AXLevelIndicator|AXProgressIndicator|AXBusyIndicator|AXHeading|AXWebArea|AXDockItem|AXApplication|AXLayoutArea|AXLayoutItem|AXRuler|AXUnknown'
TLRE='^20[0-9]{2}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2} v1 type=(tap|drag|hold|multi|lost)( (ms|fingers|move|wait|dx|dy|lag|answer|ox|oy|off|snap|mx|my|moff)=-?[0-9]{1,9}| contact=[0-9]{1,5}x[0-9]{1,5}| size=[0-9]{1,5}x[0-9]{1,5}| area=[TMB][LCR]| edge=(no|top|bottom|left|right)| act=(click|drag|right|none|cut|scroll|stop|tile|button|lookup|keyboard|\?)| dim=[0-7]| pick=(red|yellow|green|left|right|fill|none)| got=(no|done|late|covered|soon)| far3=[0-9]{1,3}| why=(-|moved|long|notext|behind|off)| on=(control|content|gap|unknown|late)| role=(-|AXButton|AXCheckBox|AXRadioButton|AXSegment|AXPopUpButton|AXMenuButton|AXMenuItem|AXMenuBarItem|AXMenuBar|AXMenu|AXLink|AXSlider|AXIncrementor|AXStepper|AXComboBox|AXDisclosureTriangle|AXTextField|AXSecureTextField|AXTextArea|AXSearchField|AXStaticText|AXImage|AXGroup|AXRadioGroup|AXTabGroup|AXRow|AXColumn|AXCell|AXTable|AXOutline|AXList|AXBrowser|AXGrid|AXScrollArea|AXScrollBar|AXSplitter|AXSplitGroup|AXToolbar|AXWindow|AXSheet|AXDrawer|AXPopover|AXColorWell|AXDateField|AXTimeField|AXHandle|AXValueIndicator|AXLevelIndicator|AXProgressIndicator|AXBusyIndicator|AXHeading|AXWebArea|AXDockItem|AXApplication|AXLayoutArea|AXLayoutItem|AXRuler|AXUnknown)| go=(dock|menubar|notifications|controls|spotlight|close|photos|divider) went=(asked|done|other)| style=(ipad|named|window|mac|unread)| again=(miss|same|double|other|nothing)| gap=[0-9]\.[0-9])+$'
TLNC='^20[0-9]{2}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2} v1 noclick moves=[0-9]{1,9} presses=[0-9]{1,9} far=[0-9]{1,9} slow=[0-9]{1,9} sec=[0-9]{1,2} row=[0-9]{1,2}( guard=out)?$'   # cp17f
wh=$(dscl . -read "/Users/$(stat -f %Su /dev/console 2>/dev/null)" NFSHomeDirectory 2>/dev/null | awk '{ print $2 }')
[ -n "$wh" ] && for f in "$wh/Library/Logs/XPSSMC/touch-2.log" "$wh/Library/Logs/XPSSMC/touch.log"; do
	[ -f "$f" ] && [ ! -L "$f" ] && LC_ALL=C sed -E -e "s/ role=($TLR)( |\$)/ rolE=\1\2/" -e 's/ role=[^ ]*/ role=-/' -e 's/ rolE=/ role=/' "$f" | LC_ALL=C grep -a -E -e "$TLRE" -e "$TLNC"      # cp16: a role outside the list is app-chosen text: "-"
done > touchscreen-use.txt 2>/dev/null
if [ -s touchscreen-use.txt ]; then LC_ALL=C awk '
function pct(a, b) { return b ? int(100 * a / b + .5) "%" : "-" }
function bucket(s) { return s < 16 ? 1 : s < 24 ? 2 : s < 36 ? 3 : s < 48 ? 4 : 5 }
$3 != "v1" { next }
$4 == "noclick" { ncl++; if ($NF == "guard=out") nog++; next }
{
	split("", k)
	for (i = 4; i <= NF; i++) { p = index($i, "="); if (p) k[substr($i, 1, p - 1)] = substr($i, p + 1) }
	n++; t[k["type"]]++; if (first == "") first = $1; last = $1
	if (k["on"] == "late" || k["on"] == "unknown") noans++
	if (("answer" in k) && k["on"] != "unknown") { ans += k["answer"]; nans++; if (k["answer"] + 0 > 80) slow++ }
	split(k["contact"], c, "x"); if (c[1] + 0 > 0) { cw += c[1]; ch += c[2]; cn++ }
	if (k["type"] == "drag") {
		if (k["on"] == "content" || k["on"] == "gap") {
			dn++; if (k["wait"] + 0 < 150) dq++
			dx = k["dx"] + 0; dy = k["dy"] + 0; if (dx < 0) dx = -dx; if (dy < 0) dy = -dy
			if (k["wait"] + 0 < 150 && dy > 2 * dx) dv++
		}
		if (k["act"] == "none") flick++
		next
	}
	if (k["type"] != "tap") next
	taps++
	if (k["act"] == "click") { lag += k["lag"]; nl++ }
	if (k["act"] == "none") dead++
	if (k["snap"] == "1") snap++
	if (k["on"] == "gap" && !("size" in k)) nothing++
	if ("size" in k) {
		split(k["size"], s, "x"); small = s[1] + 0 < s[2] + 0 ? s[1] + 0 : s[2] + 0      # cp16: inside, or awk makes the element
		b = bucket(small); hit[b]++
		if (k["again"] == "miss") { miss[b]++; misses++; mr[k["role"]]++
			mx += k["mx"]; my += k["my"]; mo[int(k["moff"] / 6)]++ }
		if (k["again"] == "same") { same[b]++; sames++ }
		if (k["on"] == "control" && ("area" in k) && s[1] + 0 <= 60 && s[2] + 0 <= 60) {
			a = k["area"]; an[a]++; ax[a] += k["ox"]; ay[a] += k["oy"]; tn++; tx += k["ox"]; ty += k["oy"]
			txx += k["ox"] * k["ox"]; tyy += k["oy"] * k["oy"]
		}
	}
	if (k["again"] == "nothing") nones++
	if (k["again"] == "other") others++
}
END {
	if (ncl) printf "Taps that brought no click: %d; click tap taken out after %d of them\n", ncl, nog
	if (!n) { print "The touch log is empty."; exit }
	printf "Touches: %d (%s to %s): %d taps, %d drags, %d holds, %d with more fingers, %d lost\n", n, first, last, t["tap"], t["drag"], t["hold"], t["multi"], t["lost"]
	printf "Likely misses (nothing hit, then a control close by within 2.5 s): %d, %s of taps\n", misses, pct(misses, taps)
	printf "Same control tapped again after 0.45 to 2.5 s: %d; another control close by: %d; same empty spot again: %d\n", sames, others, nones
	printf "Taps moved onto a control: %d; taps on nothing: %d; taps that never became a click: %d\n", snap, nothing, dead
	if (nl) printf "Lift to click: %d ms on average\n", lag / nl
	if (nans) printf "Hit test answer: %d ms on average, over 80 ms for %s; no answer for %d touches\n", ans / nans, pct(slow, nans), noans
	if (cn) printf "Finger contact: %.0f x %.0f on average (the panel own units)\n", cw / cn, ch / cn
	split("under 16,16 to 23,24 to 35,36 to 47,48 and up", nm, ",")
	print "\nBy the shorter side of the control (pt):      taps  misses  tapped again"
	for (b = 1; b <= 5; b++) printf "  %-42s %5d  %6d  %12d\n", nm[b], hit[b], miss[b], same[b]
	if (misses) {
		printf "\nMissed by (pt from the edge):"; for (i = 0; i < 9; i++) if (mo[i]) printf "  %d-%d: %d", i * 6, i * 6 + 5, mo[i]
		printf "\nMissed kinds:"; for (r in mr) printf "  %s %d", substr(r, 3), mr[r]; print ""
	}
	print "\nWhere taps land on small controls (pt from the middle, right and down are +; 30 or more taps count):"
	split("TL TC TR ML MC MR BL BC BR", ar, " ")
	for (i = 1; i <= 9; i++) { a = ar[i]; if (an[a]) printf "  %s: %4d taps, %+.1f %+.1f%s\n", a, an[a], ax[a] / an[a], ay[a] / an[a], (an[a] < 30 ? "  (too few)" : "") }
	if (tn) { x = tx / tn; y = ty / tn; sx = txx / tn - x * x; sy = tyy / tn - y * y
		printf "  all: %3d taps, %+.1f %+.1f, spread %.1f %.1f\n", tn, x, y, sqrt(sx > 0 ? sx : 0), sqrt(sy > 0 ? sy : 0) }
	if (dn) printf "\nDrags that began on content or background: %d; %s moved within 150 ms (a scroll on a touch MacBook Pro), %s straight up or down\n", dn, pct(dq, dn), pct(dv, dn)
	if (flick) printf "Quick flicks with no press at all: %d\n", flick
	print "\nEnough to tune from: " (taps >= 300 && tn >= 100 ? "yes" : "not yet") " (300 taps and 100 on small controls)"
}' touchscreen-use.txt > touchscreen-report.txt 2>&1
LC_ALL=C awk '{ g = w = ""; for (i = 1; i <= NF; i++) { if ($i ~ /^go=/) g = substr($i, 4); if ($i ~ /^went=/) w = substr($i, 6) } if (g != "") { n[g]++; c[g " " w]++; if ($2 != "") l[g] = $1 " " $2 } }
	END { for (g in n) { if (!h++) print "\nEdge swipes, notifications, Photos and the divider (done = macOS accepted it, other = by the second way, asked = sent, macOS gives no answer):"; printf "  %-14s %4d: %d done, %d other, %d asked; last %s\n", g, n[g], c[g " done"], c[g " other"], c[g " asked"], l[g] }
		if (!h) print "\nEdge swipes, notifications, Photos and the divider: none in this log (they are written from menu app 2.9.18 on)" }' touchscreen-use.txt >> touchscreen-report.txt 2>&1      # cp43a
else rm -f touchscreen-use.txt; echo "(no touch log yet, or it is switched off)" > touchscreen-report.txt; fi
[ -z "$wh" ] || relold "$wh/Library/Logs/XPSSMC/touch.log" >> touchscreen-report.txt
# cp20a: the touch switches (numbers only; a switch not listed is at its default) and what the menu app said about touch since the start
{ echo "== touch settings (org.xpssmc.monitor)"; tu=$(stat -f %Su /dev/console 2>/dev/null)
  if [ "$(id -u)" = 0 ] && [ -n "$tu" ] && [ "$tu" != root ]; then sudo -H -u "$tu" defaults read org.xpssmc.monitor 2>/dev/null; else defaults read org.xpssmc.monitor 2>/dev/null; fi |
	LC_ALL=C sed -n -E 's/^ *"?(Touch[A-Za-z]{1,30})"? = "?(-?[0-9]{1,6})"?;$/\1 = \2/p' > .tset; if [ -s .tset ]; then cat .tset; else echo "(none changed: all at their defaults)"; fi; rm -f .tset
  echo; echo "== menu app, this start (newest 200)"; LC_ALL=C grep -a -h -E 'XPSSMC: touch (assist|log): ' rtsx.txt 2>/dev/null | tail -n 200 | grep . || echo "(no line)"
  echo; echo "== touchscreen and its driver"; ioreg -r -c VoodooI2CTouchscreenHIDEventDriver -d 1 -w0 2>/dev/null | LC_ALL=C grep -a -E '\+-o|"(Product|Transport|VendorID|ProductID|IOClass)"' | grep . || echo "(VoodooI2C is not driving a touchscreen)"
} > touchscreen-settings.txt 2>&1
}
# ---- cp28a (on request): what the Acer side's collectors had and this
# one lacked: the performance test, hints.txt, quick-look.txt, what-works.txt, what-was-collected.txt, the Wi-Fi and Bluetooth report, the test of
# trackpad and keys, every device with its driver, the hardware report. ck <what> <works|FAILS|not supported|not tested> <detail>: one check
CU=$(stat -f %Su /dev/console 2>/dev/null); TAB=$(printf '\t')
asuser() { if [ "$(id -u)" = 0 ]; then [ -n "$CU" ] && [ "$CU" != root ] || return 1; sudo -H -u "$CU" "$@"; else "$@"; fi; }
asroot() { if [ "$(id -u)" = 0 ]; then "$@"; else sudo -n "$@"; fi; }
ck() { printf 'CHECK\t%s\t%s\t%s\n' "$1" "$2" "$3" >> "${CKF:-$LG/works}"; }
ckshow() {      # ckshow <file with CHECK lines>: grouped, what fails first
	local k; for k in "FAILS:FAILS" "not supported:NOT SUPPORTED by this chip, its driver or this macOS" "not tested:NOT TESTED" "works:WORKS"; do
		LC_ALL=C awk -F'\t' -v k="${k%%:*}" -v t="${k#*:}" '$1 == "CHECK" && $3 == k { if (!n++) print t; printf "  %s: %s\n", $2, $4 } END { if (n) print "  (" n ")" }' "$1"; done
	LC_ALL=C awk -F'\t' '$1 == "CHECK" { n[$3]++ } END { printf "Checks: %d work, %d fail, %d not supported, %d not tested.\n", n["works"], n["FAILS"], n["not supported"], n["not tested"] }' "$1"
}
# the graphics tests (Metal, off screen, in JavaScript for Automation: no Python and no helper program needed). Tried on a real Mac, macOS 27.4
read -r -d '' GXJS <<'XEOF' || :
function run(argv) {
	ObjC.import("Foundation"); ObjC.import("Metal");
	var out = $.NSFileHandle.fileHandleWithStandardOutput, mode = argv[0] || "checks", T = 1024, err;
	function say() { out.writeData($(Array.prototype.slice.call(arguments).join("\t") + "\n").dataUsingEncoding(4)); }
	function now() { return Date.now() / 1000; }
	function nil(x) { return x === undefined || x === null || (typeof x.isNil === "function" && x.isNil()); }
	function why(e) { return ("" + (e && e.message || e)).replace(/\s+/g, " ").slice(0, 160); }
	function errtext() { try { return nil(err[0]) ? "no reason given" : err[0].localizedDescription.js.replace(/\s+/g, " ").slice(0, 200); } catch (e) { return "no reason given"; } }
	function Wrong(m) { this.wrong = m; }
	function check(name, f) {
		try { say("CHECK", "Graphics: " + name, "works", f()); }
		catch (e) { if (e instanceof Wrong) say("CHECK", "Graphics: " + name, "FAILS", e.wrong); else say("CHECK", "Graphics: " + name, "not tested", why(e)); }
	}
	if (mode === "video") {
		ObjC.import("VideoToolbox"); ObjC.bindFunction("VTIsHardwareDecodeSupported", ["bool", ["unsigned int"]]);
		[["H.264", 0x61766331], ["HEVC (H.265)", 0x68766331], ["VP9", 0x76703039], ["AV1", 0x61763031]].forEach(function (c) {
			var y; try { y = $.VTIsHardwareDecodeSupported(c[1]); } catch (e) { say("CHECK", "Video in hardware: " + c[0], "not tested", why(e)); return; }
			say("CHECK", "Video in hardware: " + c[0], y ? "works" : "not supported", y ? "macOS offers the hardware decoder" : "macOS decodes it with the processor");
		});
		return "";
	}
	ObjC.bindFunction("MTLCreateSystemDefaultDevice", ["id", []]);
	var dev = $.MTLCreateSystemDefaultDevice();
	if (nil(dev)) { say("CHECK", "Graphics: Metal", "FAILS", "macOS gives no Metal device: no graphics acceleration"); return ""; }
	var src = "#include <metal_stdlib>\nusing namespace metal;\n" +
		"struct V { float4 p [[position]]; float2 u; };\n" +
		"vertex V vs(uint i [[vertex_id]]) { float2 a = float2((i << 1) & 2, i & 2); V o; o.p = float4(a * 2 - 1, 0, 1); o.u = a; return o; }\n" +
		"vertex V vt(uint i [[vertex_id]]) { uint n = i / 3, k = i % 3; float2 c = float2(n % 512, (n / 512) % 512) / 256 - 1; V o; o.p = float4(c + float2(k == 1, k == 2) / 256, 0, 1); o.u = c; return o; }\n" +
		"fragment float4 fill(V v [[stage_in]]) { return float4(.25, .5, .75, 1); }\n" +
		"fragment float4 grad(V v [[stage_in]]) { return float4(v.u, 1 - v.u.x, 1); }\n" +
		"fragment float4 work(V v [[stage_in]]) { float2 a = v.u; for (int i = 0; i < 256; i++) a = fract(sin(a.yx * 12.9898 + float(i)) * 43.5453 + a); return float4(a, 0, 1); }\n" +
		"fragment float4 tex(V v [[stage_in]], texture2d<float> t [[texture(0)]]) { constexpr sampler s(filter::linear, address::repeat); return (t.sample(s, v.u) + t.sample(s, v.u * 3) + t.sample(s, v.u * 5) + t.sample(s, v.u * 7)) / 4; }\n" +
		"static float4 cnt(bool ok) { if (!ok) discard_fragment(); return float4(1); }\n" +
		"fragment float4 cfill(V v [[stage_in]], texture2d<float> t [[texture(0)]]) { return cnt(all(abs(t.read(uint2(v.p.xy)).rgb - float3(.25, .5, .75)) < .012)); }\n" +
		"fragment float4 cgrad(V v [[stage_in]], texture2d<float> t [[texture(0)]]) { constexpr sampler s(filter::linear); return cnt(all(abs(t.sample(s, float2(v.u.x, 1 - v.u.y)).rgb - float3(v.u, 1 - v.u.x)) < .012)); }\n";
	var t0 = now(), lib, queue = dev.newCommandQueue, pipes = {};
	err = Ref(); lib = dev.newLibraryWithSourceOptionsError($(src), $(), err);
	if (nil(lib)) { say("CHECK", "Graphics: shader compiler", "FAILS", errtext()); return ""; }
	function pipe(vs, fs) {
		var k = vs + "+" + fs, d;
		if (pipes[k]) return pipes[k];
		d = $.MTLRenderPipelineDescriptor.alloc.init; d.vertexFunction = lib.newFunctionWithName($(vs)); d.fragmentFunction = lib.newFunctionWithName($(fs));
		d.colorAttachments.objectAtIndexedSubscript(0).pixelFormat = 70;
		err = Ref(); pipes[k] = dev.newRenderPipelineStateWithDescriptorError(d, err);
		if (nil(pipes[k])) { pipes[k] = null; throw new Wrong("the driver did not build the shader " + fs + ": " + errtext()); }
		return pipes[k];
	}
	function texture(n) {
		var d = $.MTLTextureDescriptor.texture2DDescriptorWithPixelFormatWidthHeightMipmapped(70, n, n, false), t;
		d.usage = 7; d.storageMode = 2; t = dev.newTextureWithDescriptor(d);
		if (nil(t)) throw new Wrong("no texture of " + n + " x " + n);
		return t;
	}
	function pass(cb, target, p, count, from, buf) {
		var d = $.MTLRenderPassDescriptor.renderPassDescriptor, a = d.colorAttachments.objectAtIndexedSubscript(0), e;
		a.texture = target; a.loadAction = 2; a.storeAction = 1;
		if (buf) d.visibilityResultBuffer = buf;      // the chip counts the points it kept (setFragmentBuffer:offset:atIndex: cannot be called from here)
		e = cb.renderCommandEncoderWithDescriptor(d);
		try {      // an encoder that is not ended stops the whole program
			e.setRenderPipelineState(p);
			if (from) e.setFragmentTextureAtIndex(from, 0);
			if (buf) e.setVisibilityResultModeOffset(2, 0);
			e.drawPrimitivesVertexStartVertexCount(3, 0, count);
		} finally { e.endEncoding; }
	}
	function finish(cb) {      // seconds the graphics chip worked
		var w = now(), s; cb.commit; cb.waitUntilCompleted; w = now() - w;
		if (Number(cb.status) !== 4) throw new Wrong("the graphics chip did not finish: " + (nil(cb.error) ? "status " + cb.status : cb.error.localizedDescription.js));
		s = Number(cb.GPUEndTime) - Number(cb.GPUStartTime);
		return s > 0 ? s : w;
	}
	function count(tex, fs) {
		var b = dev.newBufferWithLengthOptions(16, 0), cb = queue.commandBuffer, s, i, v = 0, A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		pass(cb, texture(T), pipe("vs", fs), 3, tex, b); finish(cb);
		s = $.NSData.dataWithBytesLength(b.contents, 3).base64EncodedStringWithOptions(0).js;      // the low 3 bytes: up to 16 million
		s = s.split("").map(function (c) { return A.indexOf(c); }); i = s[0] << 18 | s[1] << 12 | s[2] << 6 | s[3];
		return (i >> 16 & 255) | (i & 65280) | (i & 255) << 16;
	}
	function all(tex, fs, what) { var n = count(tex, fs); if (n !== T * T) throw new Wrong(n + " of " + T * T + " points of the " + what + " are right"); return "all " + n + " points of the " + what + " are right"; }
	function draw(fs) { var t = texture(T), cb = queue.commandBuffer; pass(cb, t, pipe("vs", fs), 3); finish(cb); return t; }
	function best(f) { var b = 1e9, i, s; for (i = 0; i < 4; i++) { s = f(); if (s < b) b = s; } return b; }
	if (mode === "load") {      // load <seconds>: works the graphics chip, 1024 x 1024 pictures of a heavy shader
		var end = now() + Number(argv[1] || 20), start = now(), last = start, tgt = texture(T), n = 0, k = 0, rates = [], c;
		while (now() < end) {
			c = queue.commandBuffer; pass(c, tgt, pipe("vs", "work"), 3); pass(c, tgt, pipe("vs", "work"), 3); finish(c); n += 2; k += 2;
			if (now() - last >= 2) { rates.push(k / (now() - last)); last = now(); k = 0; }
		}
		say("BENCH", "Heavy drawing, " + Math.round(now() - start) + " s", (n / (now() - start)).toFixed(1), "pictures a second" + (rates.length > 2 ? " (first 2 s " + rates[0].toFixed(1) + ", last " + rates[rates.length - 1].toFixed(1) + ")" : ""));
		return "";
	}
	say("CHECK", "Graphics: Metal", "works", dev.name.js + ", shaders built in " + (now() - t0).toFixed(1) + " s");
	try { say("INFO", "device", dev.name.js); say("INFO", "families", [[2001, "Mac 1"], [2002, "Mac 2"], [3001, "Common 1"], [3002, "Common 2"], [3003, "Common 3"], [5001, "Metal 3"], [5002, "Metal 4"]].filter(function (f) { return dev.supportsFamily(f[0]); }).map(function (f) { return f[1]; }).join(", "));
		say("INFO", "graphics memory macOS allows", Math.round(Number(dev.recommendedMaxWorkingSetSize) / 1048576) + " MB"); say("INFO", "low power", "" + dev.isLowPower); say("INFO", "without a screen", "" + dev.isHeadless); } catch (e) { say("INFO", "not all readable", why(e)); }
	check("filling", function () { return all(draw("fill"), "cfill", "picture"); });
	check("colour ramps and texture reading", function () { return all(draw("grad"), "cgrad", "ramp"); });
	check("blur (computing, as windows use it)", function () {
		ObjC.import("MetalPerformanceShaders");
		var b = $.MPSImageGaussianBlur.alloc.initWithDeviceSigma(dev, 6), a = draw("fill"), t = texture(T), cb = queue.commandBuffer;
		if (nil(b)) throw new Wrong("macOS has no blur for this chip");
		b.edgeMode = 1; b.encodeToCommandBufferSourceTextureDestinationTexture(cb, a, t); finish(cb); return all(t, "cfill", "blurred picture"); });
	check("a large picture (8192 x 8192)", function () { var cb = queue.commandBuffer; pass(cb, texture(8192), pipe("vs", "fill"), 3); return "drawn in " + (finish(cb) * 1000).toFixed(1) + " ms"; });
	function bench(name, unit, f) { try { say("BENCH", name, f(), unit); } catch (e) { say("CHECK", "Graphics speed: " + name, e instanceof Wrong ? "FAILS" : "not tested", e.wrong || why(e)); } }
	bench("Filling", "million points a second", function () { var t = texture(2048); return Math.round(32 * 4.194304 / best(function () { var cb = queue.commandBuffer, i; for (i = 0; i < 32; i++) pass(cb, t, pipe("vs", "fill"), 3); return finish(cb); })); });
	bench("Textures", "million points a second, 4 readings each", function () { var a = draw("grad"), t = texture(2048); return Math.round(16 * 4.194304 / best(function () { var cb = queue.commandBuffer, i; for (i = 0; i < 16; i++) pass(cb, t, pipe("vs", "tex"), 3, a); return finish(cb); })); });
	bench("Heavy shader", "pictures of 1024 x 1024 a second", function () { var t = texture(T); return (4 / best(function () { var cb = queue.commandBuffer, i; for (i = 0; i < 4; i++) pass(cb, t, pipe("vs", "work"), 3); return finish(cb); })).toFixed(1); });
	bench("Triangles", "million a second", function () { var t = texture(T); return Math.round(8 * .262144 / best(function () { var cb = queue.commandBuffer, i; for (i = 0; i < 8; i++) pass(cb, t, pipe("vt", "fill"), 786432); return finish(cb); })); });
	bench("Graphics memory copy", "GB a second", function () { var n = 67108864, a = dev.newBufferWithLengthOptions(n, 32), b = dev.newBufferWithLengthOptions(n, 32);
		return (8 * n / 1e9 / best(function () { var cb = queue.commandBuffer, e = cb.blitCommandEncoder, i; try { for (i = 0; i < 8; i++) e.copyFromBufferSourceOffsetToBufferDestinationOffsetSize(a, 0, b, 0, n); } finally { e.endEncoding; } return finish(cb); })).toFixed(1); });
	return "";
}
XEOF
# how many clicks, scrolls, gestures and key presses macOS counted so far (kinds and numbers only: never which key, where or when)
read -r -d '' CNTJS <<'XEOF' || :
ObjC.import("CoreGraphics"); ObjC.bindFunction("CGEventSourceCounterForEventType", ["unsigned int", ["int", "unsigned int"]]);
[["click", 1], ["right", 3], ["move", 5], ["drag", 6], ["key", 10], ["modifier", 12], ["special", 14], ["scroll", 22], ["gesture", 29], ["swipe", 30]].map(function (t) { return t[0] + " " + $.CGEventSourceCounterForEventType(1, t[1]); }).join("\n")
XEOF
gxlook() { cc_limit 10 ioreg -r -c XPSSMC -d 1 -w0 2>/dev/null | LC_ALL=C sed -n 's/^[ |]*"xpssmc-gfxidle" = "\(.*\)"$/\1/p' | head -n 1 | sed 's/ | .*//'; }      # XPSSMC's newest look at the graphics chip
gxask() {      # cp31a: asks our own XPSSMC for a look at the chip's speed now, as the menu app does (1.4.25; an older one refuses). 0 = it started
	cc_limit 10 asuser /usr/bin/osascript -l JavaScript -e 'ObjC.import("Foundation"); ObjC.import("IOKit");
		ObjC.bindFunction("IOServiceMatching", ["void *", ["char *"]]); ObjC.bindFunction("IOServiceGetMatchingService", ["unsigned int", ["unsigned int", "void *"]]);
		ObjC.bindFunction("IORegistryEntrySetCFProperty", ["int", ["unsigned int", "id", "id"]]);
		var s = $.IOServiceGetMatchingService(0, $.IOServiceMatching("XPSSMC")); s ? $.IORegistryEntrySetCFProperty(s, $("xpssmc-command"), $("gfx-load")) : "no XPSSMC"' 2>&1 < /dev/null; }
gx() { cc_limit "$1" asuser /usr/bin/osascript -l JavaScript -e "$GXJS" "$2" "${3:-}" 2>&1 < /dev/null; }

# cp46a (Live Text thread, 31 Dec): live-text.txt, how the two Live Text fixes do: LiveTextFix's own counters, the program that reads the pictures, its
# processor time and the Metal compiler's failures by program. Only counts and names of programs; what a failure says only from Apple's three programs.
# mlps: name, how many run, their processor seconds, the longest running time in seconds
mlps() { ps -axo pid=,etime=,time=,comm= 2>/dev/null | LC_ALL=C awk '
	function sec(x,  a, b, n, i, s, d) { d = 0; if (split(x, b, "-") == 2) { d = b[1] * 86400; x = b[2] } n = split(x, a, ":"); s = 0; for (i = 1; i <= n; i++) s = s * 60 + a[i]; return d + s }
	{ c = $0; sub(/^ *[0-9]+ +[^ ]+ +[^ ]+ +/, "", c); sub(/^.*\//, "", c); if (c == "mediaanalysisd" || c == "photoanalysisd" || c == "MTLCompilerService") { n[c]++; t[c] += sec($3); e = sec($2); if (e > r[c]) r[c] = e } }
	END { for (c in n) printf "%s %d %.1f %d\n", c, n[c], t[c], r[c] }'; }
# The compiler's own lines (read in 25G450, Live Text thread): "Compilation BEGIN|SUCCESS|FAILED (ParentProcessName=TextEdit_8814)", so the program that asked is in the line; the
# program may log the same failure too, so the larger of the two counts is used. min = in how many different minutes. Names stay only if they are of Apple's shaders
LTSUM='my ($p, $via, %n, %fs, %fo, %ok, %a, %z, %m, %s, $bad, $t, $sh, %w, %ms, %v); my %own = map { $_ => 1 } qw(mediaanalysisd photoanalysisd MTLCompilerService); my $ok = qr/^(?:air\.|__asm|program_source|MPS)|mbr|media_block_read|\.(?:metal|h)$/i;
sub fin { if (defined $p && $bad) { $via ? $fs{$p}++ : $fo{$p}++; $m{$p}{substr($t, 0, 16)} = 1; if ($own{$p}) { my @w = sort keys %w; splice(@w, 6) if @w > 6; $s{"$p: $sh" . (@w ? "  [in it: @w]" : "")}++ } } $bad = 0; %w = () }
while (my $l = <STDIN>) { chomp $l; my $m = $l; my $new = 0;
	if ($l =~ /^(20[0-9-]{8} [0-9:]{8})[^ ]* +[^ ]+ +([^\[]{1,80})\[([0-9]+):[0-9a-f]+\] ?(.*)$/) { fin(); my $i = $3; ($t, $p, $m, $new, $via) = ($1, $2, $4, 1, 0);
		if ($p eq "MTLCompilerService" && $m =~ /^\[com\.apple\.xpc/) { $p = undef; next }
		if ($m =~ /ParentProcessName=([^)]{1,120})\)/) { $p = $1; $p =~ s{.*/}{}; $p =~ s/_[0-9]+$//; $via = 1; $v{$i}{$p}++ } $n{$p}++; $z{$p} = $t; if ($m =~ /Compilation SUCCESS/) { $ok{$p}++; $ms{$p} += $1 if $m =~ /Time ([0-9.]+) ms/; $new = 2 } $new = 2 if $m =~ /Compilation BEGIN/ }
	next unless defined $p; $a{$p}++ if $m =~ /illegal string literal in .asm/; $w{$1}++ while $m =~ /\b(air\.[a-z0-9_.]{2,60}|\w{0,40}(?:mbr|media_block_read)\w{0,40})/gi;
	next if $new == 2; next unless $m =~ /\b(fail\w*|error|unable|interrupted|illegal|invalid)\b/i; next if $bad; $bad = 1;
	$m =~ s{[~\w.-]*/[^\s,;:)]*?([^\s,;:)/]*)(?=[\s,;:)]|$)}{ my $b = $1; $b =~ $ok ? $b : "(path)" }ge; $m =~ s{"([^"]*)"}{ my $q = $1; $q =~ /^\S+$/ && $q =~ $ok ? "\"$q\"" : "\"...\"" }ge;
	$m =~ s/[0-9A-Fa-f]{8}-[0-9A-Fa-f-]{27}/N/g; $m =~ s/\S*\@\S*/(...)/g; $m =~ s/0x[0-9a-fA-F]+|\b[0-9]+\b/N/g; $m =~ tr/\x20-\x7e//cd; $sh = substr($m, 0, 240) }
fin(); my (%f, $nf, $na); for (keys %n) { $f{$_} = ($fs{$_} || 0) > ($fo{$_} || 0) ? $fs{$_} : ($fo{$_} || 0); $nf += $f{$_} } $na += $_ for values %a;
printf "total: %d failures, %d refused lines (illegal string literal in asm)\n", $nf || 0, $na || 0;
for (sort { $f{$b} <=> $f{$a} || $a cmp $b } keys %n) { printf "  %s: %d failures in %d different minutes, %d refused lines, %d compiled well in %.1f s, %d lines in all, the newest %s\n", $_, $f{$_}, scalar(keys %{ $m{$_} || {} }), $a{$_} || 0, $ok{$_} || 0, ($ms{$_} || 0) / 1000, $n{$_}, $z{$_} }
my @k = sort { $s{$b} <=> $s{$a} || $a cmp $b } keys %s; if (@k) { print "the failures (up to 5 kinds; numbers, paths and other names left out):\n"; splice(@k, 5) if @k > 5; print "  $s{$_} x $_\n" for @k }
if (open(my $q, "<", $ARGV[0] || "")) { my $h = 0; while (<$q>) { my ($i, $e, $c) = split; $h++ or print "the MTLCompilerService programs running now, by processor time, and who asked them:\n"; print "  $i: $c of processor time, running for $e, for " . join(", ", map { "$_ ($v{$i}{$_} lines)" } sort { $v{$i}{$b} <=> $v{$i}{$a} || $a cmp $b } keys %{ $v{$i} || {} }) . ($v{$i} ? "" : "(not in this log search)") . "\n" } }'
livetext() { local x f n b r c v w a s
	x=$(cc_limit 10 ioreg -l -w0 -d 1 2>/dev/null); f=$(printf '%s\n' "$x" | LC_ALL=C sed -n -E 's/^[ |]*"LiveTextFix" = "([a-z ]*)".*/\1/p' | head -n 1); n=$(printf '%s\n' "$x" | LC_ALL=C sed -n -E 's/^[ |]*"LiveTextFixLines" = ([0-9]+).*/\1/p' | head -n 1)
	b=$(nvram 4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102:revblock 2>/dev/null | cut -f 2 | LC_ALL=C tr -cd 'a-z,' | cut -c1-60)
	echo "LIVE TEXT (reading the text in pictures)"
	echo "LiveTextFix: ${f:-not there (not installed, switched off, or not loaded in this start)}"
	echo "lines of Apple's graphics programs corrected in memory since the start-up: ${n:-no count}"
	case " $(sysctl -n kern.bootargs 2>/dev/null) " in *" -ltfoff "*) echo "switched off for this start by the boot-arg -ltfoff" ;; esac
	case ",$b," in *,media,*) echo "revblock: $b, so the EFI stops macOS's picture analysis and Live Text can't work" ;; ,,) echo "revblock: not set (right: nothing is stopped)" ;; *) echo "revblock: $b" ;; esac
	c=$(lgcat kboot | LC_ALL=C grep -a -c 'restricting process.*mediaanalysisd'); echo "times the EFI stopped mediaanalysisd in this start: ${c:-0} (only a Troubleshooting install notes it)"
	v=$(cc_limit 10 asuser /usr/bin/defaults read -g AppleLiveTextEnabled 2>/dev/null < /dev/null); case "$v" in 0) echo "Live Text in System Settings: off" ;; 1) echo "Live Text in System Settings: on" ;; *) echo "Live Text in System Settings: never changed (on)" ;; esac
	echo; echo "== the programs behind it, processor time (MTLCompilerService ends by itself, so only the ones still running count)"; mlps > "$LG/ml1"
	for w in mediaanalysisd photoanalysisd MTLCompilerService; do
		LC_ALL=C awk -v w="$w" -v s="$(($(date +%s) - RUN0))" 'FNR == NR { if ($1 == w) { a = $3; k = 1 } next } $1 == w { h = 1; printf "%s: running (%d), %.0f s of processor time in up to %.0f min", w, $2, $3, $4 / 60; if ($3 >= a) printf ", %.0f s of it in the %.0f min of this run", $3 - a, s / 60; print "" } END { if (!h) print w ": not running" (k ? " any more, it was at the start of this run (" a " s of processor time)" : "") }' "$LG/ml0" "$LG/ml1"; done
	echo; echo "== the Metal compiler's failures by program, from $(date -r "$LTF" '+%Y-%m-%d %H:%M:%S') on"; lgcat ltx > /dev/null
	if [ -x /usr/bin/perl ]; then ps -axo pid=,etime=,time=,comm= 2>/dev/null | LC_ALL=C grep '/MTLCompilerService$' | LC_ALL=C awk '{ n = split($3, a, /[-:]/); s = 0; for (i = 1; i <= n; i++) s = s * 60 + a[i]; print s, $1, $2, $3 }' | sort -rn | head -n 12 | cut -d " " -f 2- > "$LG/mlp"; /usr/bin/perl -e "$LTSUM" "$LG/mlp" < "$LG/ltx" > "$LG/lts"; cat "$LG/lts"; else echo "(no /usr/bin/perl here)"; fi
	set -- $(LC_ALL=C awk '/^  (media|photo)analysisd: [0-9]+ failures/ { s += $2; if ($5 > m) m = $5 } END { print s + 0, m + 0 }' "$LG/lts" 2>/dev/null); s=${1:-0}; a=${2:-0}
	r=$(cat "$LG/ltx.rc" 2>/dev/null)
	[ "$CC_DARWIN" = 25 ] || return 0
	case ",$b," in *,media,*) ck "Live Text" FAILS "the EFI still stops macOS's picture analysis"; return 0 ;; esac
	if [ -z "$f" ]; then ck "Live Text" "not tested" "LiveTextFix is not in this start"
	elif [ "$f" != active ]; then ck "Live Text" FAILS "LiveTextFix is loaded but could not start"
	# four of Apple's sources keep lines the fix leaves alone (mbr, media_block_read), so a few failures are expected; without the fix they never end (40,516 in 31 minutes)
	elif [ $s -ge 100 ] || { [ $s -ge 20 ] && [ $a -ge 10 ]; }; then ck "Live Text" FAILS "$s failed compiles by the picture analysis, they keep coming; see live-text.txt"
	elif [ $s -gt 0 ] && [ "${n:-0}" = 0 ]; then ck "Live Text" FAILS "$s failed compiles by the picture analysis and no line corrected; see live-text.txt"
	elif [ "${n:-0}" = 0 ]; then ck "Live Text" "not tested" "the fix is ready, no picture has been read yet"
	elif [ "$r" != 0 ]; then ck "Live Text" "not tested" "$n lines corrected, but the log search did not finish"
	else ck "Live Text" works "$n lines corrected, $([ $s = 0 ] && echo "no failed compile by the picture analysis" || echo "$s failed compile(s) that did not go on; see live-text.txt")"; fi; }

# fr_sum <stalls|all> : log show --signpost --style compact lines -> a summary, one block per start-up
fr_sum() { LC_ALL=C awk -v mode="$1" '
	function num(k,   i) { i = index($0, k); return i ? substr($0, i + length(k), 24) + 0 : -1 }
	function word(k,   i, s, j) { i = index($0, k); if (!i) return ""; s = substr($0, i + length(k), 64); j = index(s, " "); return j ? substr(s, 1, j - 1) : s }
	function secs(   y, m, d) { y = substr($0, 1, 4) + 0; m = substr($0, 6, 2) + 0; d = substr($0, 9, 2) + 0; if (m < 3) { y--; m += 12 }
		return (365 * y + int(y / 4) - int(y / 100) + int(y / 400) + int((153 * (m - 3) + 2) / 5) + d) * 86400 + substr($0, 12, 2) * 3600 + substr($0, 15, 2) * 60 + substr($0, 18, 6) }
	function start(t,   i) { for (i = 1; i <= ns; i++) if (t - key[i] < 45 && key[i] - t < 45) { if (i == ns) key[i] = t; return i } key[++ns] = t; from[ns] = substr($0, 1, 19); return ns }
	function hms(t) { t = int(t) % 86400; return sprintf("%02d:%02d:%02d", t / 3600, (t % 3600) / 60, t % 60) }
	function pct(a, b) { return b ? 100 * a / b : 0 }
	function show(s,   i, j, q, d, p) {
		printf "start-up at %s: %s to %s, %d frames %s\n", hms(key[s]), from[s], to[s], n[s], (mode == "all" ? "in all" : "took too long")
		if (mode == "all") printf "  within the limit %d (%.1f %%), too long but shown in time %d (%.1f %%)", h[s,0] - slow[s], pct(h[s,0] - slow[s], n[s]), slow[s], pct(slow[s], n[s])
		else printf "  shown in time all the same %d", h[s,0]
		printf ", 1 refresh late %d, 2 late %d, 3 to 9 late %d, 10 or more %d\n", h[s,1], h[s,2], h[s,3], h[s,4]
		printf "  time lost %.1f s in %d minutes (%.2f s a minute; pauses of 10 refreshes or more not counted), longest %d ms at %s", lost[s] / 1e9, mins[s], (mins[s] ? lost[s] / 1e9 / mins[s] : 0), worst[s] / 1e6, (wat[s] == "" ? "-" : wat[s])
		if (mode == "all") printf "; %.1f ms lost per second of movement (Apple: under 5 good, over 10 bad)", (mov[s] ? 1000 * lost[s] / mov[s] : 0)
		print ""
		printf "  the update itself (work or waiting) took longer than a refresh: %d times", ri[s]
		if (ri[s]) { p = 0; d = ""; for (i = 0; i <= 125; i++) { p += rl[s,i]; if (d == "" && p >= ri[s] / 2) d = ", half under " (i + 1) * 2 " ms"; if (p >= ri[s] * 0.95) { d = d ", 95 % under " (i < 125 ? (i + 1) * 2 " ms" : "more than 250 ms"); break } } printf "%s", d }
		print ""
		d = ""; for (j = 0; j < 6; j++) { p = 0; for (i = 1; i <= np; i++) if (!((s, i) in used) && pf[s,i] > p) { p = pf[s,i]; q = i } if (!p) break; used[s,q] = 1; d = d (j ? ", " : "") pl[q] " " p " (" pt[s,q] + 0 " late)" } if (d != "") print "  frames with something new from: " d
		d = ""; for (i = 1; i <= nd; i++) if (dn[s,dl[i]]) d = d (d == "" ? "" : ", ") dl[i] " " dn[s,dl[i]] " (" sprintf("%.0f", dr[dl[i]]) " Hz)"; if (d != "") print "  by screen: " d
		d = ""; for (i = 1; i <= 4; i++) if (bc[s,i]) d = d (d == "" ? "" : ", ") i ": " bc[s,i]; if (d != "") print "  picture buffers in use: " d
		if (n[s]) { p = 0; d = ""; for (i = 0; i <= 125; i++) { p += lat[s,i]; if (d == "" && p >= n[s] / 2) d = "half under " (i + 1) * 2 " ms"; if (p >= n[s] * 0.95) { d = d ", 95 % under " (i < 125 ? (i + 1) * 2 " ms" : "more than 250 ms"); break } } print "  from start of a frame to the screen: " d }
	}
	BEGIN { ns = 0 }
	/^[0-9][0-9][0-9][0-9]-/ {
		all++
		if (index($0, "prev_frame=")) {
			b = num("#begin_time#_##_#"); e = num("#end_time#_##_#"); p = num("prev_frame="); r = num("refresh_interval="); f = num("buffer_count=")
			if (raw++ < 2) sample[++nsm] = $0
			if (b <= 0 || e <= b || p < 0 || r <= 0 || f < 1) { odd++; next }
			s = start(secs() - e / 1e9); last = s; to[s] = substr($0, 1, 19); n[s]++
			due = b + f * r; if (p && p + r > due) due = p + r
			x = int((e - due) / r + 0.5); if (x < 0) x = 0
			if (!x && e - b > (f + 0.5) * r) slow[s]++
			h[s,(x > 9 ? 4 : x > 2 ? 3 : x)]++
			if (p && e - p < 10 * r) mov[s] += e - p
			if (x && x < 10) { lost[s] += e - due; if (e - due > worst[s]) { worst[s] = e - due; wat[s] = substr($0, 1, 19) } m = substr($0, 1, 16); if (m != lm) { mins[s]++; lm = m } }
			k = word("display_id="); if (k != "") { if (!(k in dr)) dl[++nd] = k; dr[k] = 1e9 / r; dn[s,k]++ }
			if (cs != "" && word("frame_seed=") == cs) for (i = 1; i <= nc; i++) { pf[s,cp[i]]++; if (x) pt[s,cp[i]]++ }
			nc = 0; cs = ""
			bc[s,f > 4 ? 4 : f]++; i = int((e - b) / 2e6); lat[s,i > 125 ? 125 : i]++
			next
		}
		if (i = index($0, "process_name=")) {      # one line per window on the screen; earliest_mct is 0 where it had nothing new
			if (rawc++ < 1) { x = $0; sub(/client_annotation=.*/, "client_annotation=(left out)", x); sample[++nsm] = x }
			if (num("earliest_mct=") <= 0) next
			k = substr($0, i + 13); if (j = index(k, " client_annotation=")) k = substr(k, 1, j - 1); if (j = index(k, " transaction_seed=")) k = substr(k, 1, j - 1)
			while (j = index(k, "/")) k = substr(k, j + 1)
			if (k == "") next
			if (!(k in pr)) { pl[++np] = k; pr[k] = np }
			q = word("frame_seed="); if (q != cs) { cs = q; nc = 0 }      # a program has a line per window: count it once a frame
			for (j = 1; j <= nc; j++) if (cp[j] == pr[k]) next
			cp[++nc] = pr[k]; next }
		if (index($0, "refresh_interval=") && index($0, "#begin_time#") && index($0, "ID is update seed")) { if (index($0, "tracing.stalls")) { s = last ? last : 1; ri[s]++; if (last) { i = int((secs() - key[s]) * 500 - num("#begin_time#_##_#") / 2e6); rl[s,i < 0 ? 0 : i > 125 ? 125 : i]++ } } next }
		if (index($0, "flattening change")) { k = word("state = "); sub(/,$/, "", k); q = word("reason = "); if (!((k " " q) in fl)) fk[++nf] = k " " q; fl[k " " q]++; next }
		if (index($0, "rescheduled for")) { bo++; next }
		k = match($0, /\[com[.]apple[.]SkyLight:[A-Za-z0-9._-]+\]/) ? substr($0, RSTART + 19, RLENGTH - 20) : "?"; if (!(k in ot)) ol[++no] = k; ot[k]++      # kind only: the text could hold a window title
	}
	/^\(stopped/ { stopped = $0 }
	END {
		if (!all) { print "(no such records" (stopped != "" ? ", " substr(stopped, 2) : ")"); exit }
		for (s = 1; s <= ns; s++) show(s)
		if (!ns) print "(" all " records, none of them a finished frame)"
		if (nf) { print "how windows are drawn, changes (state, reason, count):"; for (i = 1; i <= nf && i <= 40; i++) print "  " fk[i] " " fl[fk[i]] }
		if (mode == "all") print "updates put off because the one before took too long: " bo + 0
		if (no) { d2 = ""; for (i = 1; i <= no && i <= 12; i++) d2 = d2 (i > 1 ? ", " : "") ol[i] " " ot[ol[i]]; print "other records, by kind: " d2 }
		if (odd) print "(" odd " frame records in a form this summary does not know)"
		if (stopped != "") print stopped " (so the newest part is missing)"
		print "first records as they are:"; for (i = 1; i <= nsm; i++) print "  " substr(sample[i], 1, 600)
	}'; }
# fr_to <"YYYY-MM-DD HH:MM:SS">: drop later lines, because log show did not apply its --end (bundle 164518: 11 minutes too many)
fr_to() { LC_ALL=C awk -v e="$1" 'substr($0, 1, 19) <= e'; }
# fr_agg <program names with | between them> <file>: spindump text or one of macOS's resource reports -> per program its functions with sample counts,
# complete. (The raw tree of WindowServer alone is several thousand lines; frames3 kept 700 and lost half of the samples, 31 Dec 233434.)
#   "alone"  = the function itself was running or waiting; "kernel" and other frames without a name get their nearest named caller
#   "with everything it calls" = once per sample, however often it calls itself
#   "where the time splits up" = the tree, only branches with 3 % or more and only where the count changes
# Threads that others waited for come last, with what they were doing, whatever program they belong to. Function names only.
fr_agg() { LC_ALL=C awk -v want="$1" '
	BEGIN { nw = split(want, a, "|"); for (i = 1; i <= nw; i++) W[a[i]] = 1; sp = "          "; for (i = 1; i <= 5; i++) sp = sp sp; low = "^(kernel|mach_msg|IOConnectCall|io_connect|[A-Za-z0-9._]+:[0-9]+$)" }
	function fn(s) { sub(/ *\[0x[0-9a-f]*\].*$/, "", s)
		if (s ~ /^\?\?\?/) { sub(/^\?\?\? *\(?/, "", s); sub(/\)$/, "", s); if (s ~ /^kernel [+] /) return "kernel"; sub(/ [+] /, ":", s); return s }          # file:place
		sub(/ \([^()]* \+ [0-9]+\)$/, "", s); gsub(/std::__1::/, "", s); return substr(s, 1, 170) }
	function bare(s) { sub(/ \+ [0-9]+$/, "", s); return s }
	function emit(i,  own, who, k) { if (i > 1) kid[i - 1] += cnt[i]; own = cnt[i] - kid[i]; if (own <= 0) return
		who = bn[i]; if (who ~ low) { for (k = i - 1; k >= 1; k--) if (bn[k] !~ low) break; if (k >= 1) who = who "  <  " bn[k] }
		if (st[i] != "") who = who "  " st[i]
		if (inw) S[P SUBSEP who] += own
		T[tid SUBSEP who] += own; if (st[i] ~ /^\(running/) R[tid] += own; else if (st[i] ~ /^\(waits/) B[tid] += own }
	function upto(c) { while (top >= 1 && col[top] >= c) { emit(top); top-- } }
	FNR == 1 { upto(0); pass++; P = ""; inw = 0; use = 0 }      # pass 1: the programs asked for; pass 2: only the threads they waited for, in the others
	/^(Process|Powerstats for): / { upto(0); use = 0; P = $0; sub(/^[A-Za-z ]*: */, "", P); PN = P; sub(/ *\[[0-9]+\].*$/, "", PN); inw = (PN in W); tid = "-"; if (pass == 2 && inw) P = ""; use = (pass == 1 && inw)
		if (use && !(P in seen)) { seen[P] = 1; order[++np] = P }; next }
	use && /^(Num samples|CPU Time|Footprint|Num threads|On Behalf Of|Time Since Fork): / { H[P] = H[P] "  " $0 "\n"; next }
	/^ *Binary Images:/ { upto(0); P = ""; use = 0; next }
	P != "" && /^ *Thread 0x/ { upto(0); tid = $2; use = (pass == 1 ? inw : (tid in HT)); if (!use) next; TP[tid] = P; if (match($0, /Thread name "[^"]*"/)) TN[tid] = substr($0, RSTART + 12, RLENGTH - 12); if (inw) thr[P] = thr[P] " " tid; next }
	use && /^ *\*?[0-9]+ +[^ ]/ {
		match($0, /^ *\*?/); c = RLENGTH; y = substr($0, c + 1); match(y, /^[0-9]+/); v = substr(y, 1, RLENGTH) + 0; y = substr(y, RLENGTH + 1); sub(/^ +/, "", y)
		upto(c); if (y ~ /^<User/) next; if (y ~ /^<Kernel/) y = "??? (kernel + 0)"
		top++; col[top] = c; cnt[top] = v; kid[top] = 0; nm[top] = fn(y); bn[top] = bare(nm[top]); st[top] = ""
		if (match(y, /\((running|runnable|blocked|uninterruptible|suspended).*$/)) { z = substr(y, RSTART); if (match(z, /thread 0x[0-9a-f]+/)) { h = substr(z, RSTART + 7, RLENGTH - 7); if (inw) HT[h] += v }
			if (z ~ /waiting for/) { sub(/^.*waiting for /, "", z); sub(/ *thread 0x.*$/, "", z); sub(/\)$/, "", z); z = "(waits for " z ")" } else sub(/\).*$/, ")", z); st[top] = z }
		if (top == 1) TT[tid] += v
		if (inw) { if (top == 1) { tot[P] += v; full = v; shown = 0; last[0] = 0 } 
			for (k = top - 1; k >= 1; k--) if (bn[k] == bn[top]) break; if (k < 1) I[P SUBSEP bn[top]] += v
			dep[top] = top > 1 ? dep[top - 1] : 0; if (top > 1 && par[top - 1] != v && par[top - 1] > 0) dep[top]++ ; par[top] = v
			if (v * 33 >= full && v >= 2 && (top == 1 || v != cnt[top - 1])) { line[++nl] = sprintf("%s%d  %s", substr(sp, 1, 2 * dep[top]), v, nm[top] (st[top] == "" ? "" : "  " st[top])); lp[nl] = P; lt[nl] = tid } } }
	END { upto(0)
		for (i = 1; i <= np; i++) { P = order[i]; N[P] = i; printf "0 %d 0 0\t%s, %d samples\n", i, P, tot[P]; m = split(H[P], a, "\n"); for (k = 1; k < m; k++) printf "0 %d 1 %d\t%s\n", i, -k, a[k]
			m = split(thr[P], a, " "); for (k = 1; k <= m; k++) printf "0 %d 2 %d\t  thread %s %s: %d samples, caught running %d, waiting for another thread %d\n", i, TT[a[k]], a[k], TN[a[k]], TT[a[k]], R[a[k]], B[a[k]] }
		for (q in S) { split(q, a, SUBSEP); printf "0 %d 3 %d\t%6d  %s\n", N[a[1]], S[q], S[q], a[2] }
		for (q in I) { split(q, a, SUBSEP); printf "0 %d 4 %d\t%6d  %s\n", N[a[1]], I[q], I[q], a[2] }
		for (i = 1; i <= nl; i++) printf "0 %d 5 %d\t   %s\n", N[lp[i]], -i, line[i]
		for (h in HT) { printf "1 %s 0 0\tthread %s %s of %s, waited for in %d samples, was in:\n", h, h, TN[h], (h in TP ? TP[h] : "a program this recording does not hold"), HT[h]
			for (q in T) { split(q, a, SUBSEP); if (a[1] == h) printf "1 %s 1 %d\t%6d  %s\n", h, T[q], T[q], a[2] } } }
	' "$2" "$2" | LC_ALL=C sort -k1,1n -k2,2 -k3,3n -k4,4nr | LC_ALL=C awk -F '\t' '
	{ split($1, k, " "); s = k[1] " " k[2] " " k[3]; if (s != ls) { n = 0; ls = s
			if (k[1] == 0 && (k[3] == 0 || k[3] > 2)) print (k[3] == 0 ? "-- " $2 : (k[3] == 3 ? "  alone:" : (k[3] == 4 ? "  with everything it calls:" : "  where the time splits up (3 % and more):")))
			if (k[1] == 1 && !w) { w = 1; print "-- threads that others waited for" } }
		if (k[1] == 0 && k[3] == 0) next
		lim = (k[1] == 1 ? 12 : (k[3] == 2 ? 30 : (k[3] == 3 ? 70 : (k[3] == 4 ? 150 : 200))))
		if (++n <= lim) print substr($2, 1, 280) }'; }
# fr_win: the windows on screen from front to back: program, level, size and place in points. No titles, no contents.
fr_win() { cc_limit 10 asuser /usr/bin/osascript -l JavaScript -e 'ObjC.import("CoreGraphics"); ObjC.import("Foundation");
var l = ObjC.deepUnwrap(ObjC.castRefToObject($.CGWindowListCopyWindowInfo(1, 0))) || [], o = [];
for (var i = 0; i < l.length && i < 80; i++) { var w = l[i], b = w.kCGWindowBounds || {};
  o.push("  " + w.kCGWindowOwnerName + ", level " + w.kCGWindowLayer + ", " + b.Width + " x " + b.Height + " at " + b.X + "," + b.Y + (w.kCGWindowAlpha == 1 ? "" : ", alpha " + w.kCGWindowAlpha)); }
o.join("\n")' 2>&1 < /dev/null | cut -c1-160; }
# fr_stack: record 5 seconds of what every program's threads do, root. All programs, because the threads WindowServer waits for can be in any
# of them (31 Dec: a lock in the graphics driver). Only records: reading it takes seconds of processor time and would spoil the speed test.
fr_stack() { if pgrep -x "Screen Sharing" >/dev/null 2>&1; then echo "Screen Sharing was open"; else echo "Screen Sharing was not open"; fi
	echo "windows on screen, front to back:"; fr_win
	tmo 90 spindump WindowServer 5 10 -noBinary -timelimit 60 -o "$LG/ws.stack" >/dev/null 2>&1; }
# fr_show: what fr_stack noted, then the recording read: WindowServer, Screen Sharing and the threads they waited for, function names only
fr_show() { cat "$LG/frstack"; [ -s "$LG/ws.stack" ] || { echo "(no recording)"; return 0; }; fr_agg "WindowServer|Screen Sharing" "$LG/ws.stack"; rm -f "$LG/ws.stack"; }
# fr_res [folder]: macOS's own reports on programs that used too much processor time or woke it too often. They hold function names with counts,
# also from days before the run. WindowServer and Screen Sharing only, the last 4 days, newest first, 5 of each at most. Needs fr_agg (stack.sh).
fr_res() { local d="${1:-/Library/Logs/DiagnosticReports}" p f f2 n
	for p in WindowServer "Screen Sharing"; do n=0
		while IFS= read -r f; do [ -n "$f" ] || continue; n=$((n + 1)); [ $n -le 5 ] || break
			f2=${f##*/}; echo "== $p, $(printf '%s' "$f2" | LC_ALL=C sed -E 's/^.*_(20[0-9-]{15}).*[.]([a-z_]+)[.]diag$/\1, \2/')"      # without the name: it ends in the computer's name
			LC_ALL=C awk '/^(Heaviest stack|Powerstats for|Process):?/{ exit } /^(Date|End time|OS Version|On Behalf|Event|Action|CPU|Wakeups|Limit|Duration|Steps|Active cpus|Fan speed)/{ print substr($0, 1, 160) }' "$f" | head -n 30
			fr_agg "$p" "$f"
		done <<L
$(find "$d" -maxdepth 2 -type f -name "${p}_*resource.diag" -mtime -4 2>/dev/null | while IFS= read -r f; do printf '%s\t%s\n' "$(printf '%s' "${f##*/}" | LC_ALL=C sed -E 's/^.*_(20[0-9-]{15}).*$/\1/')" "$f"; done | sort -r | cut -f 2-)
L
		[ $n -gt 0 ] || echo "== $p: no such report in the last 4 days"
	done; }
PSTEPS=9      # the steps of perf_test
perf_test() {      # performance.txt; <1> = quick
	local PQ=$1 PMS BT WT SW UPS UW=0 WAITED=0 GO="" ASKED="" ASKD="" left s w ok idl HOT="" NQ="" GL="" LOW="" W="" GW="" NW NOM P0 P1 v2 CAF GMAX DRAWS what a v s2 PF=performance.txt CKF="$LG/pchecks" SD="$LG/speeds"
	: > "$CKF"; : > "$SD"; : > "$LG/samples"; : > "$LG/ptop"
	psay() { echo "$*" >> "$PF"; [ -n "$GUI" ] && echo "   $*" || echo "$*"; }
	pline() { echo "------------------------------------------------------------------------" >> "$PF"; }
	pbusy() { ps -Arco pcpu,comm 2>/dev/null | awk 'NR == 2 { c = $1; $1 = ""; sub(/^ /, ""); printf " (busiest: %s, %s %%)", $0, c }'; }
	ptop() { { echo "== top: $1"; top -l 2 -s "$2" -o cpu -n 14 -stats pid,command,cpu,time,threads 2>/dev/null | awk 'f >= 2; /^Processes:/ { f++ }'; } >> "$LG/ptop" 2>&1; }
	pload() { for v in $W; do kill "$v" 2>/dev/null; done; [ -n "$GW" ] && cc_killtree "$GW"; return 0; }
	worker() {      # worker <seconds> <file>: fixed chunks of whole-number work; prints how many
		/usr/bin/perl -MTime::HiRes=time -e 'my $t = time; my $e = $t + $ARGV[0]; my ($n, $x) = (0, 0);
			$SIG{TERM} = sub { printf "%d\n", $n * $ARGV[0] / (time - $t + .001); exit };
			while (time < $e) { for my $i (1 .. 200000) { $x = ($x + $i * 7) % 1000003 } $n++ } print "$n\n"' "$1" > "$2" & W="$W $!"; CC_JOBS="${CC_JOBS:-} $!"; }
	gworker() { gx $(($1 + 20)) load "$1" > "$2" & GW=$!; CC_JOBS="${CC_JOBS:-} $!"; }
	go_on() {      # go_on <seconds it waits at most from now>: 0 = the person wants to go on (same questions as the Acer test, cp27a)
		[ -n "$GO" ] && return 0; [ "$WAITED" -ge 90 ] || return 1
		if [ -n "$GUI" ]; then
			[ -n "$ASKD" ] || return 1
			[ -n "$ASKED" ] || { ASKED=1; echo "@@ASK settle $1 This Laptop is still busy after $WAITED seconds$(pbusy). Continue now, or wait until it is quiet? The readings at rest are only exact when it is quiet."; }
			[ -f "$ASKD/settle.go" ] || return 1
		elif [ -t 0 ]; then
			[ -n "$ASKED" ] || { ASKED=1; echo "Still busy after $WAITED seconds$(pbusy). Press Return to go on now, or just wait ($1 seconds at most)."; }
			read -t 1 -r x || return 1
		else return 1; fi
		GO=1; psay "wait: not quiet, went on after $WAITED s because you chose to$(pbusy)"; }
	lpm() { pmset -g 2>/dev/null | awk '($1 == "lowpowermode" || $1 == "powermode") && $2 == 1 { print "on"; exit }'; }      # the setting of the power source in use now
	# cp44a (bundle 212321: asleep in the wait, then on the charger under a header that said battery): the power source and Low Power Mode, read again
	pwr() { echo "$(pmset -g batt 2>/dev/null | sed -n -E 's/^.*(AC Power|Battery Power).*/\1/p' | head -n 1), Low Power Mode $(lpm | grep . || echo off)"; }
	phase() {      # phase <name> <seconds>: clocks, watts, temperature and fan once a second while it lasts. A load ends early after 5 s at 100 C
		local n=$1 s=$2 i=0 h=0 t p l; l=$(lpm)
		( tmo $((s + 15)) asroot powermetrics --samplers "$PMS" -b 1 -i 1000 -n "$s" < /dev/null > "$LG/pm-$n" 2>/dev/null ) & p=$!; CC_JOBS="${CC_JOBS:-} $p"
		while kill -0 "$p" 2>/dev/null && [ $i -lt $((s + 15)) ]; do
			sleep 1; i=$((i + 1)); [ -n "$W$GW" ] || continue
			t=$(LC_ALL=C awk '/^CPU die temperature:/ { v = int($4) } END { print v + 0 }' "$LG/pm-$n" 2>/dev/null)
			if [ "${t:-0}" -ge 100 ]; then h=$((h + 1)); else h=0; fi
			[ $h -ge 5 ] && { pload; W=""; GW=""; HOT="$HOT $n "; psay "phase $n stopped after $i s: processor $t C"; break; }
		done
		wait "$p" 2>/dev/null; while [ $i -lt "$s" ] && [ -z "$HOT" ]; do sleep 1; i=$((i + 1)); done
		LC_ALL=C awk -v ph="$n" 'function mhz(  s) { s = $0; sub(/ *[Mm]hz.*/, "", s); sub(/.*[(]/, "", s); return s + 0 }
			function put() { if (n) printf "%s %d %.2f %d %d %d %.0f %.0f %.0f %d %.2f %d %.0f %.0f\n", ph, n, w, avg, mx, gm, gb, gx, t, f, pl, pr, ac, hf }
			/^[*][*][*] Sampled system activity/ { put(); n++; w = avg = mx = gm = gb = t = f = pl = pr = ac = hf = 0 }
			/derived package power/ { w = $NF; sub(/W$/, "", w) }
			/^System Average frequency/ { avg = mhz() }
			/^ *CPU Average frequency/ { x = mhz(); if (x > mx) mx = x }
			/^GPU [0-9]+ average active frequency/ { s = $0; sub(/.*[(]/, "", s); gm = s + 0 }
			/^GPU [0-9]+ HW average active frequency/ { hf = $NF + 0; if (hf < 100 || hf > 2000) hf = 0 }      # it prints MHz with a % sign (inferred: 953 to 1042 in every bundle, or 0)
			/^GPU [0-9]+ P-state residency: [0-9]+MHz/ { x = $5 + 0; if (x > gx) gx = x }
			/^GPU [0-9]+ GPU Busy/ { gb = $NF + 0 }
			/^Cores Active:/ { ac = $3 + 0 }
			/^CPU die temperature:/ { t = $4 } /^Fan: / { f = $2 } /^CPU Plimit:/ { pl = $3 } /^Number of prochots:/ { pr = $4 }
			END { put() }' "$LG/pm-$n" >> "$LG/samples" 2>/dev/null
		printf '  %-5s %s\n' "$n" "$(pmset -g batt 2>/dev/null | sed -n -E 's/^.*(AC Power|Battery Power).*/\1/p' | head -n 1), $(ioreg -rc AppleSmartBattery -d 1 -w0 2>/dev/null | awk '/"Voltage" = / { v = $NF } /"Amperage" = / { a = $NF } END { if (length(a) > 10) a = -(709551616 - substr(a, length(a) - 8)); if (a < -1000000) a += 1000000000; if (v) printf "%d mA, %.1f W from or to the battery", a, a * v / 1000000 }')" >> "$LG/pbatt"
		t=$(cc_limit 10 ioreg -r -c XPSSMC -d 1 -w0 2>/dev/null | LC_ALL=C sed -n -E 's/^[ |]*"cpu-limits" = "([^"]*)".*/\1/p' | head -n 1 | cut -c1-900); [ -z "$t" ] || printf '  %-5s %s\n' "$n" "$t" >> "$LG/plim"
		t=$(cc_limit 10 ioreg -r -c XPSSMC -d 1 -w0 2>/dev/null | LC_ALL=C sed -n -E 's/^[ |]*"cpu-speedshift" = "([^"]*)".*/\1/p' | head -n 1 | cut -c1-400); [ -z "$t" ] || printf '  %-5s %s\n' "$n" "$t" >> "$LG/pss"      # cp34b: XPSSMC 1.4.26 names what holds the processor back
		[ -z "$l$(lpm)" ] || LOW="$LOW $n "      # the charger can go in or out while it runs
		rm -f "$LG/pm-$n"; }
	PMS=$(cc_limit 10 powermetrics -h 2>&1 < /dev/null | LC_ALL=C awk '/^ +(cpu_power|gpu_power|smc|thermal) / { s = s (s == "" ? "" : ",") $1 } END { print s }'); PMS=${PMS:-cpu_power,gpu_power}
	NW=$(sysctl -n hw.logicalcpu 2>/dev/null); case "$NW" in ''|*[!0-9]*) NW=8 ;; esac
	NOM=$(sysctl -n hw.cpufrequency 2>/dev/null); case "$NOM" in ''|*[!0-9]*) NOM=2600000000 ;; esac; NOM=$((NOM / 1000000))
	case "${EFI5920G_LOG_ASK:-}" in /*) [ -d "$EFI5920G_LOG_ASK" ] && ASKD=$EFI5920G_LOG_ASK ;; esac
	psay "Performance test - $(date)"; P0=$(pwr)
	# on request (keep the laptop awake while a performance test you started is running). Idle sleep only, the lid still
	# sleeps it; it ends with the test, with this script, or after 30 minutes
	caffeinate -i -t 1800 -w $$ > /dev/null 2>&1 & CAF=$!; CC_JOBS="${CC_JOBS:-} $CAF"; disown $CAF 2>/dev/null
	psay "$(sw_vers -productName 2>/dev/null) $(sw_vers -productVersion 2>/dev/null) ($(sw_vers -buildVersion 2>/dev/null)), $(sysctl -n hw.model machdep.cpu.brand_string 2>/dev/null | paste -sd, -), $NW threads, $(($(sysctl -n hw.memsize 2>/dev/null) / 1048576)) MB"
	psay "charger: $(pmset -g adapter 2>/dev/null | sed -n -E 's/^ *(Wattage|Watts) = ([0-9]+W?).*/\2/p' | head -n 1 | grep . || pmset -g batt 2>/dev/null | sed -n -E 's/^.*(AC Power|Battery Power).*/\1/p' | head -n 1); limits before: $(pmset -g therm 2>/dev/null | grep -E 'CPU_|GPU_' | sed 's/^[ 	]*//' | paste -sd, - | grep . || echo none); Low Power Mode: $(lpm | grep . || echo off)"
	psay "power tool parts: $PMS"
	# nothing is measured in the first 5 minutes after a start or a wake, then not before the processor is 85 % idle twice in a row (3 minutes at most)
	step "the performance test: waiting until this laptop is quiet"
	BT=$(sysctl -n kern.boottime 2>/dev/null | sed -E 's/^[^0-9]*sec = ([0-9]+).*/\1/'); WT=$(sysctl -n kern.waketime 2>/dev/null | sed -E 's/^[^0-9]*sec = ([0-9]+).*/\1/'); SW="start-up"
	case "$WT" in ''|*[!0-9]*) ;; *) case "$BT" in ''|*[!0-9]*) ;; *) [ "$WT" -gt "$BT" ] && { BT=$WT; SW="wake"; } ;; esac ;; esac
	case "$BT" in ''|*[!0-9]*) UPS=300 ;; *) UPS=$(($(date +%s) - BT)) ;; esac
	[ -n "$PQ" ] && GO=1
	left=$((300 - UPS))
	while [ $left -gt 0 ] && [ -z "$GO" ]; do
		echo "Waiting for start-up to settle: $left s left…"
		s=5; [ $left -lt 5 ] && s=$left; sleep $s; left=$((left - s)); UW=$((UW + s)); WAITED=$UW; go_on $((left + 180)) && break
	done
	psay "start-up wait: $UW s ($UPS s since $SW at launch); load $(sysctl -n vm.loadavg 2>/dev/null)"
	psay "busiest now: $(ps -Arco pcpu,comm 2>/dev/null | sed -n '2,5p' | awk '{ c = $1; $1 = ""; sub(/^ /, ""); printf "%s %s%%; ", $0, c }')"
	DRAWS=$(ps -axo comm= 2>/dev/null | LC_ALL=C sed -n -E 's#^.*/(VacuumTube[A-Za-z -]*|Safari|Google Chrome|Chromium|firefox|Firefox|Opera|VLC|QuickTime Player|Music|TV|Plex|Photo Booth|FaceTime|ScreensharingAgent|prl_vm_app)$#\1#p' | sort -u | awk '{ s = s (s == "" ? "" : ", ") $0 } END { print s }')
	psay "open now: ${DRAWS:-no browser or player}${DRAWS:+ (a playing video, a virtual machine or screen sharing makes the figures too low)}"
	w=0; ok=0; idl=-1; [ -n "$GO" ] && w=36
	while [ $w -lt 36 ]; do
		idl=$(top -l 2 -s 5 -n 0 2>/dev/null | awk '/^CPU usage/ { for (i = 2; i <= NF; i++) if ($i ~ /^idle/) { v = $(i - 1); sub(/%/, "", v); x = v } } END { print (x == "" ? -1 : int(x)) }')
		[ "${idl:--1}" -lt 0 ] && { sleep 5; idl=-1; }
		if [ "$idl" -ge 85 ]; then ok=$((ok + 1)); else ok=0; fi
		w=$((w + 1)); [ $ok -ge 2 ] && break
		WAITED=$((UW + w * 5)); go_on $((180 - w * 5)) && break
		[ $((w % 3)) = 0 ] && echo "Still settling: processor ${idl} % idle (85 % twice in a row needed), $((180 - w * 5)) seconds at most to go…"
	done
	[ -n "$ASKED" ] && [ -n "$GUI" ] && echo "@@ASKEND settle"
	if [ -n "$PQ" ]; then psay "quick: no wait"; NQ="not checked for other work first"; elif [ $ok -ge 2 ]; then psay "quiet after $((w * 5)) s"
	else psay "not quiet at the start (processor ${idl} % idle): the readings at rest are not exact"; NQ="other programs were busy (processor ${idl} % idle before the test)"; [ "$idl" -ge 0 ] || NQ="other programs may have been busy"; fi
	P1=$(pwr); [ "$P1" = "$P0" ] && psay "power when the measuring began: $P1, as at the start" || psay "POWER CHANGED DURING THE WAIT: it was $P0; the measuring began on $P1"
	step "the performance test: 20 seconds at rest, please leave this laptop alone"; ptop "at rest" 5 & phase idle 20; wait $! 2>/dev/null
	step "the performance test: the processor, all cores, 30 seconds"; a=0; while [ $a -lt "$NW" ]; do worker 30 "$LG/wa$a"; a=$((a + 1)); done; phase cpus 30; [ -n "$W" ] && wait $W 2>/dev/null; W=""
	step "the performance test: the processor, one core, 20 seconds"; worker 20 "$LG/wone"; phase one 20; [ -n "$W" ] && wait $W 2>/dev/null; W=""
	step "the performance test: the graphics chip, 20 seconds (nothing shows on the screen)"; gworker 20 "$LG/gload"; v=$(gxlook); ( sleep 3; gxask ) > "$LG/gask" 2>&1 & CC_JOBS="${CC_JOBS:-} $!"; phase gpu 20; [ -n "$GW" ] && wait $GW 2>/dev/null; GW=""
	a=$(gxlook); case "$HOT $(head -n 1 "$LG/gask" 2>/dev/null)" in *" gpu "*) ;; *" 0") [ "$a" = "$v" ] || GL=$(printf '%s\n' "$a" | LC_ALL=C sed -n 's/^under load: .*; speed \([0-9]*\) to \([0-9]*\) MHz, average \([0-9]*\), in .*/\1 \2 \3/p') ;; esac
	psay "exact graphics speed from XPSSMC (1.4.25 or later): ${GL:-none}${GL:+ MHz, lowest, highest, average}, answer: $(head -n 1 "$LG/gask" 2>/dev/null | cut -c1-80)"; rm -f "$LG/gask"
	step "the performance test: processor and graphics together, then cooling down. The fans get loud"
	a=0; while [ $a -lt "$NW" ]; do worker 30 "$LG/wb$a"; a=$((a + 1)); done; gworker 30 "$LG/gall"; phase all 30; [ -n "$W$GW" ] && wait $W $GW 2>/dev/null; W=""; GW=""; phase cool 30
	step "the performance test: what the graphics can do, and the speed of graphics, memory and disk"
	if [ -z "$PQ" ]; then
		gx 120 checks > "$LG/gchk"; v=$?
		grep -E "^(CHECK|INFO)$TAB" "$LG/gchk" | grep "^CHECK" >> "$CKF"; grep "^BENCH" "$LG/gchk" >> "$SD"
		if [ $v = 124 ]; then ck "Graphics" FAILS "the test hung and was stopped after 120 s, after: $(tail -n 1 "$LG/gchk" | cut -f2 | cut -c1-80)"
		elif [ $v != 0 ]; then ck "Graphics" "not tested" "the test ended early (code $v): $(grep -v "$TAB" "$LG/gchk" | tail -n 1 | cut -c1-200)"; fi
		gx 30 video | grep "^CHECK" >> "$CKF"
		if [ "$(df -k "$LG" 2>/dev/null | awk 'NR == 2 { print int($4 / 1024) }')" -ge 3000 ] 2>/dev/null; then v=512; else v=0; ck "Disk speed" "not tested" "less than 3 GB free"; fi
		cc_limit 90 /usr/bin/perl -MTime::HiRes=time -MFcntl -MIO::Handle -e 'my ($f, $mb) = @ARGV; my $n = 256 << 20; my ($a, $b) = ("x" x $n, "y" x $n); my $t;
			sub say_ { printf "BENCH\t%s\t%s\t%s\n", @_ }
			$t = time; substr($b, 0, $n, $a) for 1 .. 6; say_("Memory copy, one core", sprintf("%.1f", 6 * $n / 1e9 / (time - $t)), "GB a second"); undef $a; undef $b;
			exit unless $mb; open(my $r, "<", "/dev/urandom") or exit; my ($c, $p) = ("", ""); for (1 .. 64) { last if length $c >= 4 << 20; $c .= $p if sysread($r, $p, 1 << 20) } $c .= $c while length $c && length $c < 4 << 20; $c = substr($c, 0, 4 << 20); length $c or exit; my $k = $mb / 4;
			sysopen(my $h, $f, O_RDWR | O_CREAT | O_TRUNC, 0600) or exit; fcntl($h, 48, 1);
			$t = time; for (1 .. $k) { syswrite($h, $c) == length $c or exit } $h->sync; say_("Disk, writing $mb MB", sprintf("%d", $mb / (time - $t)), "MB a second");
			sysseek($h, 0, 0); $t = time; for (1 .. $k) { sysread($h, my $d, 4 << 20) or exit } say_("Disk, reading $mb MB", sprintf("%d", $mb / (time - $t)), "MB a second");
			$t = time; my $q = 0; while (time - $t < 3) { sysseek($h, 4096 * int(rand($mb * 256)), 0); sysread($h, my $d, 4096) or exit; $q++ } say_("Disk, small random reads", sprintf("%d", $q / (time - $t)), "a second, one at a time")' "$LG/dtest" "$v" >> "$SD" 2>/dev/null < /dev/null
		rm -f "$LG/dtest"
	else psay "quick: graphics checks, speeds and your own workload left out"; fi
	what=""; a=""
	step "the performance test: play a video or game, copy files, or move windows in Mission Control. Starts in 20 s"
	if [ -n "$PQ" ]; then a=s
	elif [ -t 0 ] && [ -z "$GUI" ]; then
		printf 'Press Return when it is running (or type s and Return to skip; it goes on by itself after 2 minutes): '; read -r -t 120 a || echo
		[ "$a" = s ] || [ "$a" = S ] || { printf 'What is running? (one line, for the report): '; read -r -t 60 what || echo; }
	else for s in 20 15 10 5; do echo "Measuring starts in $s seconds…"; sleep 5; done; fi
	if [ "$a" = s ] || [ "$a" = S ]; then psay "workload: left out"; else psay "workload: ${what:-not given}"; { ptop "your workload" 10; ptop "your workload, later" 10; } & s=$(date +%s); phase work 60; v=$(date +%s); wait $! 2>/dev/null; fi
	step "the performance test: writing the report$([ -n "$PQ" ] || echo ", and testing the processor power setting for 40 seconds")"
	if [ "$a" != s ] && [ "$a" != S ] && [ "$CC_DARWIN" -ge 19 ]; then      # at once: frames that were on time are only in memory
		s2=$v; tmo 45 log show --start "$(date -r $s '+%Y-%m-%d %H:%M:%S')" --end "$(date -r $v '+%Y-%m-%d %H:%M:%S')" --signpost --style compact --predicate 'subsystem == "com.apple.SkyLight"' < /dev/null > "$LG/frwork" 2>/dev/null; v=$?
		{ echo "== every frame while you used the laptop in the speed test"; fr_to "$(date -r $s2 '+%Y-%m-%d %H:%M:%S')" < "$LG/frwork" | fr_sum all; case $v in 124|137|143) echo "(the search took too long and was stopped, so the newest part is missing)" ;; esac; } > "$LG/frwork.txt"; rm -f "$LG/frwork"
	fi
	v=$(cat "$LG"/wa* 2>/dev/null | awk '{ n += $1 } END { print n + 0 }'); [ "$v" -gt 0 ] && printf 'BENCH\tProcessor, all cores\t%d\tmillion steps a second\n' $((v / 150)) >> "$SD"
	v=$(cat "$LG/wone" 2>/dev/null | awk '{ n += $1 } END { print n + 0 }'); [ "$v" -gt 0 ] && printf 'BENCH\tProcessor, one core\t%d\tmillion steps a second\n' $((v / 100)) >> "$SD"
	# cp36a: XPSSMC counts the brake once a second, powermetrics never shows it on this laptop: "<looks with it> <looks>" since the end of the first phase
	v=$(LC_ALL=C awk '{ p = 0; k = 0; n = split($0, a, "; "); for (i = 1; i <= n; i++) if (a[i] ~ /^on (battery|the charger), [0-9]+ looks/) { x = a[i]; sub(/^on [a-z ]*, /, "", x); k += x + 0; if (sub(/^.*PROCHOT /, "", x)) p += x + 0 } if (NR == 1) { p0 = p; k0 = k } } END { if (NR > 1 && k > k0 && p >= p0) print p - p0, k - k0 }' "$LG/plim" 2>/dev/null)
	v2=$(pwr); [ "$v2" = "$P1" ] || psay "POWER CHANGED DURING THE TEST: $P1 when it began, $v2 at its end; see BATTERY AND CHARGER for each phase"
	if [ -s "$LG/samples" ]; then LC_ALL=C awk -v ph="$v" -v nom="$NOM" -v hot="$HOT" -v draws="$DRAWS" -v nq="$NQ" -v gl="$GL" -v low="$LOW" -v bat="$(pmset -g batt 2>/dev/null | grep -c "'Battery Power'")" '
		{ p = $1; if (!(p in n)) o[++np] = p; n[p]++; w[p] += $3; if ($3 > wx[p]) wx[p] = $3; m[p] += $4; if ($5 > mx[p]) mx[p] = $5; g[p] += $6; b[p] += $7; if ($8 > gx) gx = $8; if ($6 > gs) gs = $6
		  if ($6 > gm) gm = $6; if ($14 > hm[p]) hm[p] = $14; if ($9 > tx[p]) tx[p] = $9; tl[p] = $9; if ($10 > fx[p]) fx[p] = $10; if ($10 > fa) fa = $10; if ($11 > pl[p]) pl[p] = $11; if (!(p in p0)) p0[p] = $12; p1[p] = $12; ac[p] += $13; if ($9 > ta) ta = $9 }
		function ck(a, s, d) { printf "CHECK\t%s\t%s\t%s\n", a, s, d }
		function wf(x) { return x ? "works" : "FAILS" }
		function lw(p) { return index(low, " " p " ") }
		function wl(x, p) { return x ? "works" : lw(p) ? "not tested" : "FAILS" }
		function ll(x, p) { return x ? "" : (lw(p) ? "; limited by Low Power Mode" : (bat + 0 > 0 ? "; measured on battery" : "")) }
		function deg(p) { return tx[p] ? sprintf(", up to %d C", tx[p]) : "" }
		END { if (!gx) gx = gs
			if ("cpus" in n) { x = m["cpus"] / n["cpus"]; ck("Processor speed, all cores", index(hot, " cpus ") ? "FAILS" : wl(x >= nom * .97, "cpus"), sprintf("%d MHz with every core busy, normal speed %d%s, %.0f W%s", x, nom, deg("cpus"), w["cpus"] / n["cpus"], index(hot, " cpus ") ? "; stopped by heat: check the fans" : ll(x >= nom * .97, "cpus"))) }
			if ("one" in n) ck("Processor speed-up on one core (Turbo Boost)", (mx["one"] < nom * 1.15 && nq != "") ? "not tested" : wl(mx["one"] >= nom * 1.15, "one"), sprintf("up to %d MHz, normal speed %d%s%s%s", mx["one"], nom, deg("one"), ll(mx["one"] >= nom * 1.15, "one"), (mx["one"] < nom * 1.15 && nq != "") ? "; " nq : ""))
			if ("idle" in n) { x = w["idle"] / n["idle"]; y = ac["idle"] / n["idle"]; s = sprintf("%.1f W at rest, cores busy %d %% of the time", x, y)
				ck("Processor rests", x < 8 ? "works" : (y > 40 || draws != "" || nq != "") ? "not tested" : "FAILS", s (x >= 8 && draws != "" ? "; open: " draws : "") (x >= 8 && nq != "" ? "; " nq : "")) }
			if ("all" in n) { x = m["all"] / n["all"]; ck("Speed under full load (heat)", index(hot, " all ") ? "FAILS" : wl(x >= nom * .9, "all"), sprintf("%d MHz with the graphics busy too, normal speed %d%s, %.0f W%s%s", x, nom, deg("all"), w["all"] / n["all"], fx["all"] ? sprintf(", fan up to %d RPM", fx["all"]) : "", index(hot, " all ") ? "; stopped by heat: check the fans" : ll(x >= nom * .9, "all"))) }
			if (("all" in n) && ("cool" in n) && tx["all"]) { x = tl["cool"] <= tx["all"] - 10; ck("Cooling", (!x && tx["all"] < 80) ? "not tested" : wf(x), sprintf("%d C under load, %d C after %d s%s", tx["all"], tl["cool"], n["cool"], (!x && tx["all"] < 80) ? "; it never got hot" : "")) }
			for (i = 1; i <= np; i++) { x = p1[o[i]] - p0[o[i]]; if (x > 0) { h += x; q = q (q == "" ? "" : ", ") o[i] } }
			if (split(ph, q4, " ") == 2) { h += q4[1]; ck("No emergency brake (PROCHOT)", wf(!h), !h ? "never pulled in " q4[2] " looks (XPSSMC)" : sprintf("pulled in %d of %d looks (XPSSMC, once a second), up to %d C%s", q4[1], q4[2], ta, ta >= 95 ? ": heat" : ta ? (bat + 0 > 0 ? ", so not heat: on battery the laptop itself brakes when the load is too much for the battery" : ", so not heat: a charger that is too weak, or one the laptop does not trust") : "")) }
			else if (ta) ck("No emergency brake (PROCHOT)", wf(!h), h ? h " times, during: " q ". Heat, or a charger the laptop does not trust" : "never pulled")
			if ("gpu" in n && gx) { x = g["gpu"] / n["gpu"]; y = sprintf("fastest step %d, busy %d %%", gx, b["gpu"] / n["gpu"]); s = "Graphics chip speeds up under load"
				if (split(gl, q3, " ") == 3) ck(s, wl(q3[2] >= gx * .8, "gpu"), sprintf("%d to %d MHz under load, average %d (XPSSMC reads the chip), %s%s", q3[1], q3[2], q3[3], y, ll(q3[2] >= gx * .8, "gpu")))
				else if (gm >= gx / 2) ck(s, wf(x >= gx * .8), sprintf("average %d MHz under load, %s", x, y))
				else if (hm["gpu"] >= gx * .8) ck(s, "works", sprintf("about %d MHz under load (powermetrics, unit inferred), %s", hm["gpu"], y))
				else ck(s, "not tested", "not measured: " (hm["gpu"] ? sprintf("about %d MHz (powermetrics, unit inferred)", hm["gpu"]) : "powermetrics gives no speed that can be trusted") ", " y) }
			if ("idle" in n && gx) { x = b["idle"] / n["idle"]; ck("Graphics chip rests", x < 15 ? "works" : (draws != "" || nq != "") ? "not tested" : "FAILS", sprintf("busy %d %% at rest%s", x, draws != "" ? "; open: " draws : "")) }
			if (fa) ck("Fan reading", "works", sprintf("up to %d RPM", fa)); else ck("Fan reading", "not tested", "the power tool gave no fan speed here")
			if (!ta) ck("Temperature reading", "not tested", "the power tool gave no temperature here")
		}' "$LG/samples" >> "$CKF"
	else ck "Processor and graphics clocks" "not tested" "the power tool gave no values: it needs the administrator password"; fi
	{	echo; echo "WHAT WORKS (each check measured or read back; nothing here is a guess from a name)"; ckshow "$CKF"
		pline; echo; echo "SPEEDS"; cat "$LG/gload" "$LG/gall" "$SD" 2>/dev/null | LC_ALL=C awk -F'\t' '$1 == "BENCH" { printf "  %-28s %8s %s\n", $2, $3, $4 }' | grep . || echo "  (none measured)"
		echo "  (Heavy drawing is there twice: the graphics chip alone, then with every core busy.)"
		echo; echo "PHASES      s  W avg / max   MHz avg (highest)  graphics MHz, busy   C max  fan max  held back  brake"
		LC_ALL=C awk '{ p = $1; if (!(p in n)) o[++np] = p; n[p]++; w[p] += $3; if ($3 > wx[p]) wx[p] = $3; m[p] += $4; if ($5 > mx[p]) mx[p] = $5; g[p] += $6; if ($6 > G) G = $6; if ($8 > X) X = $8; if ($14 > h[p]) h[p] = $14; b[p] += $7; if ($9 > t[p]) t[p] = $9; if ($10 > f[p]) f[p] = $10; if ($11 > l[p]) l[p] = $11; if (!(p in a)) a[p] = $12; z[p] = $12 }
			END { for (i = 1; i <= np; i++) { p = o[i]; printf "  %-6s %4d  %5.1f / %5.1f  %6d (%d)  %9s, %3d %%  %8s  %7s  %9.2f  %5d\n", p, n[p], w[p] / n[p], wx[p], m[p] / n[p], mx[p], (G >= X / 2) ? int(g[p] / n[p]) : h[p] ? h[p] : "-", b[p] / n[p], t[p] ? t[p] : "-", f[p] ? f[p] : "-", l[p], z[p] - a[p] } }' "$LG/samples"
		echo "  held back = CPU Plimit (0 = not held back); brake = PROCHOT events powermetrics counted in that phase (it can miss them: see WHAT HELD THE PROCESSOR BACK); graphics MHz: - = not measured, else the highest reading (powermetrics, unit inferred)"
		echo; echo "BATTERY AND CHARGER after each phase"; cat "$LG/pbatt" 2>/dev/null
		[ ! -s "$LG/plim" ] || { echo; echo "WHAT HELD THE PROCESSOR BACK, read at the end of each phase (XPSSMC; \"last 30 s\" can reach into the phase before)"; cat "$LG/plim"; }
		[ ! -s "$LG/pss" ] || { echo; echo "SPEED SHIFT, read at the end of each phase (XPSSMC cpu-speedshift; in the first 5 minutes after a start \"not on\" can pass by itself)"; cat "$LG/pss"; }
		[ -s "$LG/gchk" ] && { echo; echo "GRAPHICS CHIP"; grep "^INFO" "$LG/gchk" | awk -F'\t' '{ printf "  %s: %s\n", $2, $3 }'; }
		echo; echo "limits after: $(pmset -g therm 2>/dev/null | grep -v '^Note' | sed 's/^[ 	]*//' | paste -sd, - | cut -c1-300)"
		echo; echo "TOP PROCESSES"; cat "$LG/ptop"
		echo; echo "RAW: phase second watts MHz highest-MHz graphics-MHz graphics-busy fastest-graphics-step C fan plimit prochots cores-active graphics-HW"; cat "$LG/samples"; } >> "$PF" 2>/dev/null
	kill $CAF 2>/dev/null
	cat "$CKF" >> "$LG/works"; rm -f "$LG"/wa* "$LG"/wb* "$LG/wone"
	return 0
}

dev_list() {      # hardware-devices.txt: every PCI and USB device and the driver on it, from ioreg.txt (numbers and driver names, no serials)
	LC_ALL=C /usr/bin/perl -e 'my (@st, @dev); while (<STDIN>) {
			if (/^([ |]*)\+-o (.*?)  <class ([A-Za-z0-9_]+)/) { my ($d, $n, $c) = (length $1, $2, $3); pop @st while @st && $st[-1][0] >= $d; my $x;
				if ($c =~ /^IO(PCIDevice|USBHostDevice|USBDevice)$/) { $x = { n => $n, k => $c =~ /PCI/ ? "PCI" : "USB", drv => {} }; push @dev, $x }
				elsif ($c !~ /^(IO(PCI2PCIBridge|USBHostInterface|USBInterface)|AppleUSBHost(Composite|Legacy)?(Device|Client)?|AppleUSBHostCompositeDevice)$|UserClient|DiagnosticReporter|IOReport/) {
					for my $u (reverse @st) { next unless $u->[1]; $u->[1]{drv}{$c} = 1 if keys %{ $u->[1]{drv} } < 4; last } }
				push @st, [$d, $x]; next }
			next unless @st && $st[-1][1]; my $x = $st[-1][1];
			if (/"(vendor-id|device-id|subsystem-vendor-id|subsystem-id)" = <([0-9a-f]{4})/) { $x->{$1} = substr($2, 2, 2) . substr($2, 0, 2) }
			elsif (/"class-code" = <([0-9a-f]{6})/) { $x->{cl} = substr($1, 4, 2) . substr($1, 2, 2) }
			elsif (/"(idVendor|idProduct|USBSpeed|Device Speed)" = ([0-9]+)/) { $x->{$1} = $2 } }
		my ($o, $z) = (0, 0); for my $x (@dev) { my $i = $x->{k} eq "PCI" ? ($x->{"vendor-id"} || "?") . ":" . ($x->{"device-id"} || "?") . " class " . ($x->{cl} || "?") : sprintf("%04x:%04x", $x->{idVendor} || 0, $x->{idProduct} || 0);
			my @d = sort keys %{ $x->{drv} }; my $b = ($x->{cl} || "") =~ /^(0604|0601|0600)$/; $o++; my $s = @d ? join(", ", @d) : $b ? "(a bridge: needs no driver of its own)" : "NO DRIVER"; $z++ if $s eq "NO DRIVER";
			printf "%s  %-28s %-24s %s\n", $x->{k}, $x->{n}, $i, $s }
		print "($o devices, $z without a driver)\n"' < ioreg.txt > hardware-devices.txt 2>&1
}
# cp28c: an app may name what keeps the laptop awake after a song, a video or somebody's device
nonames() { if [ -f "$1" ]; then LC_ALL=C sed -E -e 's/named: ".*/named: (left out)/' -e 's/^([-0-9: +]+ Assertions [^"]*)".*/\1(name left out)/' -e '/^[[:space:]]+(Details|Localized)/d' "$1" > "$1.t" && mv -f "$1.t" "$1" || { echo "(left out: it could not be cleaned)" > "$1"; rm -f "$1.t"; }; fi; }
hw_report() {      # the hardware report, disks, settings of the kernel, NVRAM names, start-up items, the last starts, the camera
	cc_limit 240 system_profiler SPHardwareDataType SPSoftwareDataType SPMemoryDataType SPPowerDataType SPNVMeDataType SPAudioDataType SPCameraDataType SPUSBDataType SPPCIDataType > hardware-report.txt 2>&1 < /dev/null
	[ -s hardware-report.txt ] || echo "(System Information gave nothing in 240 s)" > hardware-report.txt
	{ echo "== disks"; cc_limit 60 diskutil list; echo; echo "== APFS"; cc_limit 60 diskutil apfs list; echo; echo "== free space"; df -h; echo; echo "== activity"; iostat -d -c 2 -w 2 2>/dev/null; echo; echo "== swap"; sysctl vm.swapusage; ls -l /private/var/vm 2>/dev/null; } 2>&1 < /dev/null | LC_ALL=C sed -E 's/[0-9A-Fa-f]{8}-([0-9A-Fa-f]{4}-){3}[0-9A-Fa-f]{12}/(uuid)/g' > disks.txt
	{ sysctl hw machdep.cpu machdep.xcpm; sysctl kern.version kern.boottime kern.sleeptime kern.waketime kern.hibernatemode kern.bootargs kern.maxproc kern.maxfiles vm.loadavg; } > sysctl.txt 2>&1
	{ echo "== every NVRAM variable: its name and the length of its value. The values we need are in system.txt; a hibernation key or a token can be among the others"
	  nvram -p 2>/dev/null | LC_ALL=C awk -F'\t' '{ printf "%s  %d\n", $1, length($0) - length($1) - 1 }' | sort; } > nvram-names.txt
	{ echo "== the power manager, everything"; cc_limit 60 pmset -g everything 2>&1 < /dev/null | LC_ALL=C cut -c1-400 | head -n 1500; } > power-manager.txt
	{ echo "== agents and daemons that are not Apple's: files"; for d in /Library/LaunchAgents /Library/LaunchDaemons "$(eval echo "~$CU" 2>/dev/null)/Library/LaunchAgents"; do echo "-- ${d#/Users/*/}"; ls -l "$d" 2>/dev/null | awk 'NR > 1 { print "  " $6, $7, $8, $9 }'; done
	  echo; echo "== running now (process, last exit code, name)"; { launchctl list; asuser launchctl list; } 2>/dev/null | LC_ALL=C grep -v -E 'com[.]apple[.]|application[.]' | sort -u
	  echo; echo "== system extensions"; cc_limit 30 systemextensionsctl list 2>&1 < /dev/null
	  echo; echo "== start-up items switched on or off by hand"; cc_limit 20 asuser launchctl print-disabled "gui/$(stat -f %u /dev/console 2>/dev/null)" 2>/dev/null < /dev/null | LC_ALL=C grep -v 'com[.]apple[.]'
	  echo; echo "== security"; csrutil status 2>&1; spctl --status 2>&1; fdesetup status 2>&1
	  echo; echo "== backups (Time Machine)"; cc_limit 20 tmutil status 2>/dev/null < /dev/null | grep -E 'Running|Percent|BackupPhase'; } > extras.txt 2>&1
	{ echo "== the last starts and shut-downs"; last reboot shutdown 2>/dev/null | head -n 60; echo; echo "== up since"; uptime; sysctl -n kern.boottime
	  echo; echo "== kernel panics on this disk"; ls -lt /Library/Logs/DiagnosticReports/*.panic 2>/dev/null | awk '{ print "  " $6, $7, $8, $5 " bytes" }' | head -n 40; } > starts.txt 2>&1
	{ echo "== the camera on USB"; cc_limit 30 ioreg -r -c IOUSBHostDevice -l -w0 2>/dev/null | LC_ALL=C awk '/[+]-o / { on = ($0 ~ /[Ww]ebcam|[Cc]amera/) } on' | LC_ALL=C grep -v -i serial | cut -c1-300 | head -n 200 | grep . || echo "(no camera on USB)"
	  echo; echo "== System Information"; cc_limit 30 system_profiler SPCameraDataType 2>/dev/null < /dev/null; echo "== who may use it is up to System Settings, Privacy; camera programs that are running"
	  ps -axo etime,comm 2>/dev/null | grep -E 'VDCAssistant|AppleCameraAssistant|cameracaptured|UVCAssistant|appleh16camerad' || echo "(none: it is not in use)"
	  echo; echo "== crashes of camera apps"; ls -t /Library/Logs/DiagnosticReports "$(eval echo "~$CU" 2>/dev/null)/Library/Logs/DiagnosticReports" 2>/dev/null | grep -E '^(Photo Booth|FaceTime|UVCAssistant|VDCAssistant|cameracaptured)' | head -n 20 | grep . || echo "(none)"; } > webcam.txt 2>&1
	cc_limit 60 ioreg -p IOACPIPlane -w0 -l 2>/dev/null | cut -c1-300 > ioreg-acpi.txt; cc_limit 60 ioreg -p IOUSB -w0 -l 2>/dev/null | cut -c1-400 > ioreg-usb.txt
}
# the Wi-Fi and Bluetooth report. The log can name networks and devices, so only the time and the kind of an event are kept, never its text
RADQ='(process == "airportd" OR process == "wifid" OR process == "bluetoothd" OR process == "kernel" OR process == "configd") AND (eventMessage CONTAINS[c] "link down" OR eventMessage CONTAINS[c] "link up" OR eventMessage CONTAINS[c] "linkdown" OR eventMessage CONTAINS[c] "linkup" OR eventMessage CONTAINS[c] "disassoc" OR eventMessage CONTAINS[c] "deauth" OR eventMessage CONTAINS[c] "roamed" OR eventMessage CONTAINS[c] "auto-join" OR eventMessage CONTAINS[c] "itlwm" OR eventMessage CONTAINS[c] "hardware error" OR eventMessage CONTAINS[c] "HCI reset" OR eventMessage CONTAINS[c] "connection timeout" OR eventMessage CONTAINS[c] "disconnection complete" OR eventMessage CONTAINS[c] "connection complete" OR eventMessage CONTAINS[c] "power off" OR eventMessage CONTAINS[c] "powered on" OR eventMessage CONTAINS[c] "powered off")'
RADP='my (%n, $l, $c); while (<STDIN>) { next unless /^(20\d\d-\d\d-\d\d \d\d:\d\d:\d\d)\S* +\S+ +([A-Za-z]+)/; my ($t, $p, $k) = ($1, $2); my $r = "";
	if ($p =~ /^bluetoothd/i) { $k = /hardware error/i ? "Bluetooth: hardware error" : /HCI reset|controller reset/i ? "Bluetooth: chip reset" : /connection timeout/i ? "Bluetooth: a device stopped answering" : /disconnection complete/i ? "Bluetooth: a device left" : /(?<!dis)connection complete/i ? "Bluetooth: a device joined" : /powered off|power off/i ? "Bluetooth: switched off" : /powered on/i ? "Bluetooth: switched on" : ""; $r = $1 if $k && /(?:reason|status|error)\D{0,4}(0x[0-9a-f]{1,8}|\d{1,5})\b/i }
	elsif (/bluetooth/i && !/wi-?fi|wlan|en\d|itlwm/i) { next }
	else { $k = /deauth/i ? "Wi-Fi: the router ended it (deauth)" : /disassoc/i ? "Wi-Fi: left the network" : /link ?down/i ? "Wi-Fi: link down" : /link ?up/i ? "Wi-Fi: link up" : /roamed/i ? "Wi-Fi: moved to another access point" : /itlwm/i && /assert|fatal|firmware (?:error|hang|crash)|reset|timeout/i ? "Wi-Fi: driver fault or reset" : /auto-?join/i && /fail/i ? "Wi-Fi: joining failed" : ""; $r = $1 if $k && /reason\D{0,6}(\d{1,5})\b/i }
	$k = "" if $k =~ /link (?:up|down)$/ && /\b(?:awdl|llw|ap|anpi|utun|bridge|lo)\d/i && !/\ben\d/;      # cp38a: not the Wi-Fi link itself
	next unless $k; my $x = "$t  $k" . ($r ne "" ? " ($r)" : ""); $n{$k}++; next if defined $l && $x eq $l; $l = $x; $c .= "$x\n" }
	print "== how often\n"; print "  $n{$_}  $_\n" for sort keys %n; print "  (no event of this kind)\n" unless %n; my @c = split /\n/, $c // ""; my $m = @c; @c = @c[-1500 .. -1] if $m > 1500; print "\n== when (newest ", scalar(@c), " of $m)\n", map { "$_\n" } @c'
radio_report() {      # radio.txt; the log search "radio" was started before
	local e; e=$(networksetup -listallhardwareports 2>/dev/null | awk '/^Hardware Port: (Wi-Fi|AirPort)/ { getline; print $2; exit }')
	{ echo "== Wi-Fi and Bluetooth report, $(date '+%Y-%m-%d %H:%M:%S'), up $(uptime | sed 's/^.*up *//; s/,  *[0-9]* user.*//')"
	  echo; echo "== network ports and their order"; networksetup -listallhardwareports 2>&1 | grep -v 'Ethernet Address'; networksetup -listnetworkserviceorder 2>/dev/null | grep -E '^\([0-9*]' | awk '{ print $1 }' | wc -l | awk '{ print $1 " services" }'
	  if [ -n "$e" ]; then echo; echo "== Wi-Fi port $e"; networksetup -getairportpower "$e" 2>&1; ifconfig "$e" 2>&1 | grep -E 'flags|media|status|options'
		echo; echo "== routes (numbers of addresses are removed later)"; netstat -rn -f inet 2>/dev/null | awk 'NR < 5 || $1 == "default" { print } END { print NR " lines" }'
		echo; echo "== traffic and errors"; netstat -I "$e" -b 2>/dev/null | awk '{ $4 = "-"; print }' | head -n 3; else echo; echo "NO WI-FI PORT: macOS sees no Wi-Fi card"; fi
	  echo; echo "== Wi-Fi settings (System Information)"; cc_limit 60 system_profiler SPAirPortDataType 2>/dev/null < /dev/null | LC_ALL=C sed '/Other Local Wi-Fi/,$d' | LC_ALL=C grep -E '^ *(Card Type|Firmware Version|Locale|Country Code|Supported PHY Modes|Supported Channels|Wake On Wireless|AirDrop|AirDrop Channel|Auto Unlock|Status|PHY Mode|Channel|Security|Signal / Noise|Transmit Rate|MCS Index):'
	  echo; echo "== Bluetooth: chip, then each connected device (no names)"; cc_limit 60 system_profiler SPBluetoothDataType 2>/dev/null < /dev/null | LC_ALL=C awk '/^ *Not Connected:/ { exit } /^ *Connected:/ { print "-- connected"; next } /^ *(State|Chipset|Discoverable|Firmware Version|Product ID|Transport|Vendor ID|Supported services|Minor Type|RSSI|Services|Battery Level|Left Battery Level|Right Battery Level|Case Battery Level):/ { print }'
	  echo; echo "== radio drivers"; ioreg -l -w0 2>/dev/null | LC_ALL=C grep -E '[+]-o (AirportItlwm|itlwm|IntelBluetoothFirmware|IntelBTPatcher|BlueToolFixup|IOBluetoothHCIController)[^ ]* ' | sed 's/^[ |]*//' | cut -c1-160 | sort -u
	  echo; echo "== what keeps this laptop awake now"; pmset -g assertions 2>/dev/null | LC_ALL=C sed -E -e 's/named: ".*/named: (left out)/' -e '/^[[:space:]]+(Details|Localized)/d' | head -n 80
	  echo; echo "== sleeps and wakes of the last day"; cc_limit 40 pmset -g log 2>/dev/null < /dev/null | LC_ALL=C grep -E ' (Sleep|Wake|DarkWake|Failure|WakeTime)[ 	]' | cut -c1-220 | tail -n 120 | grep . || echo "(none)"
	  echo; echo "== events in the log"; lgcat radio | LC_ALL=C /usr/bin/perl -e "$RADP"
	} > radio.txt 2>&1
	lgnote radio radio.txt
}
input_vals() {      # one line: volume muted brightness keyboard-light click right move drag key modifier special scroll gesture swipe
	local v b k c
	v=$(cc_limit 8 asuser /usr/bin/osascript -e 'set v to (get volume settings)' -e '((output volume of v) as text) & " " & ((output muted of v) as text)' 2>/dev/null < /dev/null | awk '$1 ~ /^[0-9]+$/ { print $1, ($2 == "true") }')
	b=$(ioreg -r -c AppleBacklightDisplay -l -w0 2>/dev/null | sed -n 's/.*"brightness"={[^}]*"value"=\([0-9]*\).*/\1/p' | head -n 1); k=$(ioreg -r -c XPSSMC -d 1 -w0 2>/dev/null | sed -n 's/.*"kbd" = {.*"level"=\([0-9]*\).*/\1/p' | head -n 1)
	c=$(cc_limit 10 asuser /usr/bin/osascript -l JavaScript -e "$CNTJS" 2>/dev/null < /dev/null | awk '$2 ~ /^[0-9]+$/ { s = s " " $2; n++ } END { if (n == 10) print s }')
	echo "${v:-- -} ${b:--} ${k:--}${c:- - - - - - - - - - -}"
}
input_test() {      # input-test.txt: seven small tasks of 12 seconds; only numbers are read, never which key or where
	local n i; : > "$LG/in"; CKF="$LG/ichecks"; : > "$CKF"
	task() { step "$2"; [ -n "$GUI" ] || echo "   $2"; i=0; while [ $i -lt 6 ]; do echo "$1 $(input_vals)" >> "$LG/in"; i=$((i + 1)); sleep 2; done; echo "$1 $(input_vals)" >> "$LG/in"; }
	task pointer "trackpad: move the pointer with one finger, in circles (12 seconds)"
	task click "trackpad: press a few times with one finger, then a few times with two fingers"
	task scroll "trackpad: scroll up and down with two fingers"
	task gesture "trackpad: pinch with two fingers, then swipe left and right with three or four fingers"
	task touch "touchscreen: tap an empty part of the desktop a few times"
	task bright "keys: screen brightness down three times, then up three times"
	task volume "keys: volume down three times, up three times, then mute twice"
	task light "keys: the keyboard light key, twice"
	{ echo "Trackpad and keys test, $(date '+%Y-%m-%d %H:%M:%S'). Only numbers were read: no key, no text, no place on the screen."
	  LC_ALL=C awk '{ p = $1; for (i = 2; i <= NF; i++) { if (!((p, i) in a)) a[p, i] = $i; d[p, i] = $i - a[p, i]; if (!((p, i) in lo) || $i < lo[p, i]) lo[p, i] = $i; if ($i > hi[p, i] || !((p, i) in hi)) hi[p, i] = $i } if (!(p in s)) { s[p] = 1; o[++n] = p } }
		{ for (i = 2; i <= NF; i++) if ($i == "-") no[i] = 1 }
		function ck(w, i, ok, t) { printf "CHECK\t%s\t%s\t%s\n", w, (ok && !(i in no)) ? "works" : "not tested", (i in no) ? "macOS did not let this be read here" : ok ? t : "nothing arrived. If you did it, this does not work" }
		function r(p, i) { return hi[p, i] - lo[p, i] }
		END { ck("Trackpad: pointer", 8, d["pointer", 8] + 0, sprintf("%d movements", d["pointer", 8])); ck("Trackpad: press", 6, d["click", 6] + 0, sprintf("%d presses", d["click", 6])); ck("Trackpad: two-finger press", 7, d["click", 7] + 0, sprintf("%d", d["click", 7]))
			ck("Trackpad: two-finger scrolling", 13, d["scroll", 13] + 0, sprintf("%d scroll steps", d["scroll", 13])); ck("Trackpad: gestures", 14, d["gesture", 14] + d["gesture", 15] + 0, sprintf("%d gesture steps, %d swipe steps", d["gesture", 14], d["gesture", 15]))
			ck("Touchscreen: tap", 6, d["touch", 6] + 0, sprintf("%d taps", d["touch", 6])); ck("Brightness keys", 4, r("bright", 4) > 0, sprintf("the screen went from %d to %d of 1024", lo["bright", 4], hi["bright", 4]))
			ck("Volume keys", 2, r("volume", 2) > 0, sprintf("the volume went from %d to %d", lo["volume", 2], hi["volume", 2])); ck("Mute key", 3, r("volume", 3) > 0, "the sound went off and on"); ck("Keyboard light key", 5, r("light", 5) > 0, sprintf("the light went from level %d to %d", lo["light", 5], hi["light", 5])) }' "$LG/in" >> "$CKF"
	  echo; ckshow "$CKF"; echo; echo "RAW: task volume muted brightness keyboard-light click right move drag key modifier special scroll gesture swipe"; cat "$LG/in"
	  echo; echo "== drivers"; cc_kgrep -E 'VoodooI2C|VoodooInput|VoodooPS2|VoodooRMI|org[.]xpssmc'
	  echo; echo "== trackpad settings"; asuser defaults read com.apple.AppleMultitouchTrackpad 2>/dev/null | LC_ALL=C grep -E '= [0-9]+;'
	} > input-test.txt 2>&1
	cat "$CKF" >> "$LG/works"; CKF=""
}
# cp31a: wrong lines in the first bundle with these pages (31 Dec 05:44): efi-options.txt has tabs, both battery readings at one moment
# cp30a (on request; what the logs thread had to dig for or could not find in the bundles of 26 and
# 27 Dec): xps-tracking.txt, undervolt.txt, power-after.txt
# gfxsum <file with pwpkg's lines>: deep idle, light idle, busy, package idle (percent), package watts, highest deep idle, lowest busy, samples.
# The second figure of "GPU 0 C-state residency" is the deepest idle state (RC6)
# wifidrops: how often the Wi-Fi link dropped by itself: lines less than a minute apart are one drop, none within a minute of a start, sleep or wake
wifidrops() { { LC_ALL=C sed -n -E 's/^(20[0-9-]{8} [0-9:]{8}) [+-][0-9]+ (Start|Sleep|Wake|DarkWake)[ 	].*/P \1/p' "$LG/pmset" 2>/dev/null; echo "P $(date -r "${CC_BOOT:-0}" '+%Y-%m-%d %H:%M:%S' 2>/dev/null)"
	LC_ALL=C sed -n -E 's/^(20[0-9-]{8} [0-9:]{8})  Wi-Fi: link down.*/D \1/p' radio.txt 2>/dev/null; } | /usr/bin/perl -e 'use Time::Local; my (@p, @d); while (<STDIN>) { next unless /^([PD]) (\d{4})-(\d\d)-(\d\d) (\d\d):(\d\d):(\d\d)/; my $t = timegm($7, $6, $5, $4, $3 - 1, $2); if ($1 eq "P") { push @p, $t } else { push @d, $t } }
	my ($n, $l) = (0, 0); for my $t (sort { $a <=> $b } @d) { my $near = grep { abs($_ - $t) <= 60 } @p; $n++ if !$near && $t - $l >= 60; $l = $t } print $n'; }
gfxsum() {
	LC_ALL=C awk '/^GPU 0 C-state residency:/ { gsub(/[%(),]/, " "); if (NF >= 7) { n++; l += $6; d += $7; if ($7 + 0 > x) x = $7 + 0 } }
		/^GPU 0 GPU Busy/ { v = $0; sub(/^[^:]*:/, "", v); b += v; if (!m++ || v + 0 < y) y = v + 0 }
		/^Package 0 C-state residency:/ { k++; p += $5 }
		/package power/ { v = $0; sub(/^.*: */, "", v); w++; q += v }
		END { if (n) printf "%.1f %.1f %.1f %.1f %.2f %.1f %.1f %d\n", d / n, l / n, m ? b / m : 0, k ? p / k : 0, w ? q / w : 0, x, m ? y : 0, n }' "$1" 2>/dev/null
}
# sleeps <pmset log> <start of this run, seconds>: one line per sleep, from falling asleep to the full wake; "Wake from Standby" is a hibernation on this
# laptop (the clock wakes it, it writes the image and powers off). The last line, "SUM", is for the caller
sleeps() {
	LC_ALL=C awk -v r0="$2" '
	function ep(   y, m, d, z) { y = substr($1, 1, 4) + 0; m = substr($1, 6, 2) + 0; d = substr($1, 9, 2) + 0; if (m < 3) { y--; m += 12 }
		z = (substr($3, 2, 2) * 60 + substr($3, 4, 2)) * 60; if (substr($3, 1, 1) == "-") z = -z
		return (365 * y + int(y / 4) - int(y / 100) + int(y / 400) + int((153 * (m - 3) + 2) / 5) + d - 719469) * 86400 + substr($2, 1, 2) * 3600 + substr($2, 4, 2) * 60 + substr($2, 7, 2) - z }
	function len(s) { return s >= 3600 ? int(s / 3600) " h " int(s % 3600 / 60) " min" : s >= 60 ? int(s / 60) " min" : s " s" }
	function chg(   v) { if (!match($0, /Charge: *[0-9]+/)) return -1; v = substr($0, RSTART, RLENGTH); sub(/[^0-9]+/, "", v); return v + 0 }
	function flush() { if (row != "") { print row; row = "" } }
	function add(kind, t, c, why,   s, x) { flush(); s = t - t0; x = ""
		if (kind == "hibernation") { hn++; if (t > toff) x = "; off for " len(t - toff) }
		else if (kind == "plain sleep") pn++
		if (src == "battery" && c >= 0 && c0 >= c && s >= 1800) x = x sprintf("; %.1f %% an hour", (c0 - c) * 3600 / s)
		if (nd > 0 && kind == "plain sleep") x = x "; " nd " short wake(s) between"
		if (t0 >= r0) { x = x "; DURING THIS RUN"; dr++ }
		row = sprintf("%s  %-12s  %-13s  %3s -> %3s %%  %-7s  %s%s%s", when, len(s), kind, c0 < 0 ? "?" : c0, c < 0 ? "?" : c, src, why0, why == "" ? "" : ", woken by " why, x); open = 0 }
	function lost(why) { if (open) { flush(); print sprintf("%s  %-12s  %-13s  %3s ->   ? %%  %-7s  %s, %s", when, "?", "no wake seen", c0 < 0 ? "?" : c0, src, why0, why); ln++; open = 0 } }
	!/^20[0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:[0-9][0-9]:[0-9][0-9] [+-][0-9][0-9][0-9][0-9] / { next }
	$4 == "Start" { lost("then the laptop was started anew at " substr($2, 1, 5)); flush(); print "---- start, " $1 " " substr($2, 1, 5); next }
	$4 == "Sleep" && /Entering Sleep/ { t = ep(); if (open && dark) { toff = t; dark = 0; next } lost("then the next sleep began")
		t0 = t; toff = t; when = $1 " " substr($2, 1, 5); c0 = chg(); src = ($0 ~ /Using AC/) ? "charger" : "battery"; nd = dark = 0
		why0 = "sleep"; if (match($0, /\047[A-Za-z ]+/)) why0 = substr($0, RSTART + 1, RLENGTH - 1); sub(/ pid$/, "", why0); open = 1; next }
	$4 == "DarkWake" && open { nd++; dark = 1; toff = ep(); next }
	$4 == "Wake" && $5 != "Requests" && open { w = ""; if (match($0, /due to .* Using/)) { w = substr($0, RSTART + 7, RLENGTH - 13); gsub(/[^A-Za-z .\/_-]/, "", w); sub(/^\//, "", w) }
		add($0 ~ /from (Standby|Hibernat|Safe ?Sleep)/ ? "hibernation" : "plain sleep", ep(), chg(), w); next }
	$4 == "WakeTime" && row != "" && !open && row !~ /back in/ { if (match($0, /[0-9.]+ sec/)) row = row "; back in " substr($0, RSTART, RLENGTH); next }
	END { lost("not in the log, which ends here"); flush(); printf "SUM %d %d %d %d\n", pn, hn, ln, dr }' "$1"
}
# starts: the last starts, each with the seconds from the kernel to a ready WindowServer (its first keyboard-and-mouse connection: 12 s on 26 Dec,
# 175 s on 25 Dec) and the kind: this start from its boot-args, those since the last install from its record, older ones only when the log shows it (macOS cuts
# its boot-args line at 256 characters). Only fixed words of the boot-args are written
starts() {
	local n=0 max=6 b0 y mo d hm t a k b i; b0=$(date +%s); [ -z "${LGB:-}" ] || max=3
	last reboot 2>/dev/null | LC_ALL=C awk '/^reboot/ { print $(NF - 2), $(NF - 1), $NF }' | head -n $max > "$LG/last"
	i=$(LC_ALL=C sed -n -E '1s/^(release|debug) (20[0-9-]* [0-9][0-9]:[0-9][0-9]).*/\1 \2/p' "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null)
	while read -r mo d hm; do
		[ $(($(date +%s) - b0)) -lt 120 ] || { echo "(older starts were not looked up: it took too long)"; break; }
		y=$(date +%Y); t=$(LC_ALL=C date -j -f '%Y %b %d %H:%M:%S' "$y $mo $d $hm:00" +%s 2>/dev/null) || continue
		if [ "$t" -gt "$(date +%s)" ]; then t=$(LC_ALL=C date -j -f '%Y %b %d %H:%M:%S' "$((y - 1)) $mo $d $hm:00" +%s 2>/dev/null) || continue; fi
		n=$((n + 1)); [ $n = 1 ] && [ "${CC_BOOT:-0}" -gt 0 ] && t=$((CC_BOOT / 60 * 60))
		a=$(tmo 40 log show --start "$(date -r $((t - 5)) '+%Y-%m-%d %H:%M:%S')" --end "$(date -r $((t + 420)) '+%Y-%m-%d %H:%M:%S')" --style compact --predicate '(process == "kernel" AND (eventMessage BEGINSWITH "mem_actual" OR eventMessage BEGINSWITH "Darwin Kernel Version" OR eventMessage BEGINSWITH "Boot args:")) OR (process == "WindowServer" AND (eventMessage BEGINSWITH "Retrieve User" OR eventMessage BEGINSWITH "Connection added"))' < /dev/null 2>/dev/null | LC_ALL=C awk '
			function sec() { return substr($2, 1, 2) * 3600 + substr($2, 4, 2) * 60 + substr($2, 7) }
			function since(   s) { s = sec() - k; return s < 0 ? s + 86400 : s }
			!/^20[0-9][0-9]-/ { next }
			/mem_actual|Darwin Kernel Version/ && k == "" { k = sec(); at = $1 " " substr($2, 1, 8); next }
			k == "" { next }
			/ WindowServer\[/ && p == "" { p = since() }
			/ WindowServer\[.*Connection added/ && w == "" { w = since() }
			/Boot args:/ { b = (/ -liludbgall/) ? "T" : "-" }
			w != "" && b != "" { exit }
			END { if (at != "") printf("%s%s  %-8s  %-8s", (b == "T") ? "T" : "-", at, (w == "") ? "?" : sprintf("%.0f s", w), (p == "") ? "?" : sprintf("%.0f s", p)) }')
		[ -n "$a" ] || { echo "$(date -r "$t" '+%Y-%m-%d %H:%M')     ?         ?         (the log no longer has it, or the search ran out of time)"; continue; }
		b=$(LC_ALL=C awk -v d="$(date -r "$t" '+%Y-%m-%d')" -v h="$(date -r "$t" '+%H:%M')" -v e="$(date -r $((t + 1800)) '+%Y-%m-%d %H:%M')" 'substr($0, 1, 16) >= d " " h && substr($0, 1, 16) <= e && /Using (AC|Batt|BATT)/ { print (/Using AC/ ? "charger" : "battery") " at " substr($2, 1, 5); exit }' "$LG/pmset" 2>/dev/null)
		k="kind not known (before the last install)"; [ -n "$i" ] && [[ "$(date -r "$t" '+%Y-%m-%d %H:%M')" > "${i#* }" ]] && k=${i%% *}
		if [ $n = 1 ] && [ "${CC_BOOT:-0}" -gt 0 ]; then case " $(sysctl -n kern.bootargs 2>/dev/null) " in "  ") ;; *" -liludbgall "*) k=debug ;; *) k=release ;; esac; fi
		case "$a" in T*) k=debug ;; esac; case "$k" in debug) k=Troubleshoot ;; release) k=Release ;; esac
		echo "${a#?}  $k; ${b:-power source not in the log}"
	done < "$LG/last"
	[ $n -gt 0 ] || echo "(macOS lists no starts)"
}
# cp43a (on request; bundle 204257, first start with Troubleshoot: 151 s until the screen was ready, 15 with Release):
# start-timeline.txt, when each step of this start came, beside the same laptop's Release start of 31 Dec 17:06. Times, counts and driver names only
tline() {
	local a f v w=""; v=" $(sysctl -n kern.bootargs 2>/dev/null) "
	echo "THIS START, STEP BY STEP"; echo; sed -n 1p "$LG/st" 2>/dev/null | LC_ALL=C sed -E 's/^([0-9-]+ [0-9:]+) +([0-9]+ s|[?]) +([0-9]+ s|[?]) +/start: \1, screen ready after \2, WindowServer began after \3, /' 
	for a in -v debug= msgbuf= -liludbgall -dbgenhiolog -dbgenhdbg serial=; do case "$v" in *" $a "*) w="$w $a" ;; *" $a"[0-9a-fx]*) case $a in *=) w="$w $a$(echo "${v#* $a}" | cut -d' ' -f1)" ;; esac ;; esac; done
	echo "boot arguments that write more text: ${w:-none}"
	f=$(ls opencore/opencore-20*.txt 2>/dev/null | tail -n 1); a=""; [ -z "$f" ] || a=$(LC_ALL=C sed -n -E 's/^([0-9]+):([0-9]{3}) .*EXITBS:START\] ([0-9T:-]{19}).*/\1.\2 \3/p' "$f" | tail -n 1)
	if [ -n "$a" ]; then echo "OpenCore: left after ${a% *} s (the time in the picker is in it)"
		a=$(LC_ALL=C date -j -u -f '%Y-%m-%dT%H:%M:%S' "${a#* }" +%s 2>/dev/null); [ -n "$a" ] && a=$((${CC_BOOT:-0} - a)) && [ $a -ge 0 ] && [ $a -le 600 ] && echo "from there to the kernel's clock: $a s"
	else echo "OpenCore: no log of this start (Release writes none)"; fi
	LC_ALL=C awk -v V="$w " '
		BEGIN { n = split("Sandbox|1.0|first security rules;IONVMeController|1.3|SSD driver;Got boot device|2.3|start-up disk found;launchd|2.4|macOS itself begins (launchd);AppleIntel[A-Z]*Graphics[)]|12.5|graphics driver;itlwm|12.6|Wi-Fi driver;IOAcceleratorFamily2|15.1|3D graphics", S, ";") }
		!/^20[0-9][0-9]-/ { next }
		{ t = substr($2, 1, 2) * 3600 + substr($2, 4, 2) * 60 + substr($2, 7) }
		k == "" { if (!/mem_actual|Darwin Kernel Version/) next; k = t }
		{ d = t - k; if (d < 0) d += 86400; if (d > 300) exit
		  c[int(d / 10)]++; m = int(d / 10); for (i = 1; i <= n; i++) { split(S[i], q, "|"); if (!(i in at) && match($0, q[1])) at[i] = d }
		  s = "kernel"; if (match($0, /\] \([A-Za-z0-9_.+-]+\)/)) s = substr($0, RSTART + 3, RLENGTH - 4); e[s]++
		  if (g != "" && d - p > 1.5) { G[++gn] = d - p; H[gn] = sprintf("  %5.1f s, until %.1f (before: %s, after: %s)", d - p, d, g, s) } p = d; g = s }
		END { if (k == "") { print "(the kernel messages of this start are not in the log any more)"; exit }
		  print ""; print "seconds after the kernel began: this start, and a Release start of this laptop (31 Dec 17:06)"
		  for (i = 1; i <= n; i++) { split(S[i], q, "|"); printf("  %7s  %6s  %s\n", (i in at) ? sprintf("%.1f", at[i]) : "?", q[2], q[3]) }
		  print ""; printf "kernel lines in each 10 s:"; for (i = 0; i <= m; i++) printf(" %d", c[i]); print ""
		  print ""; print "longest silences of the kernel:"; for (j = 1; j <= 10; j++) { b = 0; for (i = 1; i <= gn; i++) if (G[i] > (b ? G[b] : 0)) b = i; if (!b) break; print H[b]; G[b] = 0 }
		  print ""; print "who wrote most in these 5 minutes:"; for (j = 1; j <= 10; j++) { b = ""; for (i in e) if (b == "" || e[i] > e[b]) b = i; if (b == "" || e[b] < 1) break; printf("  %6d  %s\n", e[b], b); e[b] = 0 }
		  print ""; if ((3 in at) && at[3] > 8 && index(V, " -v ")) print "LIKELY CAUSE: slow from the first seconds on, long before any program runs, and the start text is on (-v): every line is drawn on the 4K screen before the kernel goes on. One start without -v would prove it."
		  else if ((3 in at) && at[3] > 8) print "slow before macOS itself began, and not because of the start text (no -v)"
		  else if (3 in at) print "the part before macOS itself began was normal" }' kernel-boot.txt 2>/dev/null
	[ ! -f "$LG/kboot.cov" ] || { echo; echo "(a log search ran out of time: lines may be missing, see kernel-boot.txt)"; }
}
xprop() { LC_ALL=C sed -n "s/^[ |]*\"$1\" = \"\{0,1\}\([^\"]*\)\"\{0,1\}\$/\1/p" "$LG/xp" 2>/dev/null | head -n 1; }      # one property of XPSSMC
opton() { LC_ALL=C grep -q "^addon[[:space:]]$1[[:space:]]on" "/Library/Application Support/XPSSMC/efi-options.txt" 2>/dev/null; }      # was this add-on picked in Install XPS EFI?
track() {
	local a b c d v w x f sd="" u="/Library/Application Support/XPSSMC"
	[ "$(id -u)" = 0 ] || sd="sudo -n"
	cc_limit 20 ioreg -lw0 -r -c XPSSMC -d 1 > "$LG/xp" 2>/dev/null
	pwread 7 3 "at the end of the run, to compare with power-before.txt" > power-after.txt 2>&1
	# a sleep during the run is not in the list read at its start
	v=$(sysctl -n kern.waketime 2>/dev/null | sed -n 's/^{ *sec = \([0-9]*\).*/\1/p')
	if [ "${v:-0}" -gt "$RUN0" ]; then tmo 150 pmset -g log > "$LG/pmset2" 2>/dev/null && mv -f "$LG/pmset2" "$LG/pmset"; fi
	{ echo "WHAT WE ARE WATCHING ON THIS LAPTOP, $(date '+%Y-%m-%d %H:%M')"
	  echo; echo "== 1. the graphics chip's deepest idle state (RC6), before this run's own work and after it"
	  a=$(gfxsum power-before.txt); b=$(gfxsum power-after.txt)
	  for c in "at the start|$a" "at the end|$b"; do set -- ${c#*|}
		[ $# = 8 ] && printf '%-13s deep idle %5s %%  light idle %5s %%  busy %5s %%  processor package idle %5s %%, %s W\n' "${c%%|*}" "$1" "$2" "$3" "$4" "$5" || echo "${c%%|*}: not measured (powermetrics gave no graphics values: it needs the password)"; done
	  w=""; for c in "start|$a" "end|$b"; do set -- ${c#*|}; [ $# = 8 ] || continue
		x=$(echo "$6 $7 $2" | awk '{ print ($1 < 2 && $2 < 25 && $3 > 40) ? "LOST" : ($1 >= 40) ? "fine" : "unclear" }'); w="$w ${c%%|*}=$x"; done
	  case "$w" in *start=LOST*) ck "Graphics deep idle" FAILS "0 % although the chip has nothing to do; it stays so until a restart and costs about 5 W" ;; *end=LOST*) ck "Graphics deep idle" FAILS "it was there when this run began and is lost now" ;;
		*fine*) ck "Graphics deep idle" works "$(set -- $a; [ $# = 8 ] && echo "$1 % at the start")$(set -- $b; [ $# = 8 ] && echo ", $1 % at the end")" ;; "") ck "Graphics deep idle" "not tested" "it needs the password" ;; *) ck "Graphics deep idle" "not tested" "the chip was busy" ;; esac
	  echo "result:${w:- not measured}"
	  echo "-- XPSSMC's own looks (35 s and 5 min after a start, 20 s and 5 min after each wake), newest first"; v=$(xprop xpssmc-gfxidle); [ -n "$v" ] && printf '%s\n' "$v" | LC_ALL=C awk '{ n = split($0, a, / [|] /); for (i = 1; i <= n; i++) print "  " a[i] }' || echo "  (none: they come with XPSSMC 1.4.23)"
	  echo "-- the driver that brings it back (XPSRC6Fix)"; v=$(LC_ALL=C sed -n 's/^[ |]*"xps-rc6fix" = "\([^"]*\)".*/\1/p' ioreg.txt 2>/dev/null | head -n 1); echo "  ${v:-(not running)}"
	  if [ -n "$v" ]; then case "$v" in off:*) ck "Driver for the graphics deep idle" FAILS "$v" ;; *) ck "Driver for the graphics deep idle" works "$(echo "$v" | cut -c1-80)" ;; esac; elif opton rc6; then ck "Driver for the graphics deep idle" FAILS "it is switched on in Install XPS EFI and does not run"; fi
	  echo "-- the wake without Apple's fixed second for Thunderbolt (XPSTBWake; its value comes with the first wake)"; v=$(LC_ALL=C sed -n 's/^[ |]*"xps-tbwake" = "\([^"]*\)".*/\1/p' ioreg.txt 2>/dev/null | head -n 1)
	  if [ -n "$v" ]; then echo "  $v"; elif opton tbw; then echo "  (switched on in Install XPS EFI; no value yet)"; else echo "  (not switched on)"; fi
	  case "$v" in *"shortened "[1-9]*) ck "Faster wake with Thunderbolt" works "$(echo "$v" | cut -c1-80)" ;; ?*) ck "Faster wake with Thunderbolt" "not tested" "no wake got shorter yet: $(echo "$v" | cut -c1-80)" ;; *) opton tbw && ck "Faster wake with Thunderbolt" "not tested" "no sleep since this start" ;; esac
	  LC_ALL=C sed -n -E 's/^(20[0-9-]* [0-9:]*).*earlyWake - complete - took ([0-9]*) milliseconds.*/  \1  Thunderbolt took \2 ms/p' kernel-sleep.txt 2>/dev/null | sort -u | tail -n 8
	  echo; echo "== 2. every sleep and hibernation macOS still lists (newest 80): start, length, kind, battery, reason"
	  sleeps "$LG/pmset" "$RUN0" > "$LG/sl" 2>/dev/null; set -- $(sed -n 's/^SUM //p' "$LG/sl")
	  grep -v '^SUM ' "$LG/sl" | tail -n 80 | grep . || echo "(none)"
	  echo "plain sleeps: ${1:-0}, hibernations: ${2:-0}, without a wake in the log: ${3:-0}"; [ "$(cat "$LG/pmset.rc" 2>/dev/null)" = 0 ] || echo "(reading macOS's list was stopped: the newest sleeps may be missing)"
	  [ "${2:-0}" -gt 0 ] && ck "Hibernation" works "came back $2 time(s) in macOS's list"
	  if [ "${4:-0}" -gt 0 ]; then echo "THIS LAPTOP SLEPT WHILE THE LOGS WERE COLLECTED ($4 time(s)): figures from before and after it are not the same session of use"; echo "$4" > "$LG/slept"; else echo "no sleep while the logs were collected"; fi
	  echo; echo "== 3. the last starts: when, seconds until the screen was ready, seconds until WindowServer began, kind, power"
	  starts > "$LG/st"; cat "$LG/st"
	  echo; echo "== 4. undervolt (details: undervolt.txt)"
	  v=$(xprop uv-lock); w=$(xprop uv-mv); c=$(LC_ALL=C sed -n 's/^on=//p' "$u/undervolt.conf" 2>/dev/null | head -n 1); d=$(LC_ALL=C sed -n 's/^mv=//p' "$u/undervolt.conf" 2>/dev/null | head -n 1)
	  if [ "$c" = 0 ]; then echo "switched off in Install XPS EFI"
	  elif [ ! -x "$u/xps-undervolt" ]; then echo "not installed"
	  elif [ -z "$v" ]; then ck "Undervolt" FAILS "installed, but XPSSMC knows nothing of it"; echo "installed, but this XPSSMC (it needs 1.4.22) says nothing about it"
	  elif [ "$v" = 1 ] && LC_ALL=C grep -q '^driver[[:space:]]unlock[[:space:]]on' "$u/efi-options.txt" 2>/dev/null; then      # cp34a: xps-uv2's driver opens the lock for the NEXT start
		c=$(LC_ALL=C sed -n -E '1s/^(release|debug) (20[0-9-]* [0-9][0-9]:[0-9][0-9]).*/\2/p' "$u/efi-options.txt" 2>/dev/null); x=$(LC_ALL=C awk -v c="${c:-9}" '/^20/ && substr($0, 1, 16) > c { n++ } END { print n + 0 }' "$LG/st")
		if [ "$x" -gt 1 ]; then ck "Undervolt" FAILS "the BIOS lock is still on, $x starts after the install that should open it"; echo "installed for ${d:-?} mV, NOT working: the BIOS lock is still on, $x starts after the last install; what the start-up driver said is in opencore/xpsunlock.txt"
		else ck "Undervolt" "not tested" "the BIOS lock was still on at this start, as expected right after the install: restart once more"; echo "installed for ${d:-?} mV, not working yet: the start-up driver opens the BIOS lock for the next start, so restart once more (its own result: opencore/xpsunlock.txt)"; fi
	  elif [ "$v" = 1 ]; then ck "Undervolt" FAILS "the BIOS setting Overclocking lock is still on, so the voltage can not change"; echo "installed for ${d:-?} mV, NOT working: the BIOS setting Overclocking lock is on (at the picker: Space, XPS BIOS, 2, Y, then shut down fully)"
	  elif [ "$v" = 0 ] && [ "${w:-0}" -gt 0 ]; then ck "Undervolt" works "$w mV below stock"; echo "working: $w mV below stock (${d:-?} picked), corrected processor errors: $(xprop uv-errors)"
	  elif [ "$v" = 0 ]; then ck "Undervolt" "not tested" "the voltage is stock at the moment"; echo "installed for ${d:-?} mV, but the voltage is stock now (normal in the first minute; otherwise see why= in undervolt.txt)"
	  else echo "not for this processor"; fi
	  for a in cpu-uv cpu-watts; do v=$(xprop $a); [ -z "$v" ] || echo "$a: $v"; done
	  echo; echo "== 5. battery percentage"
	  x=$(cc_limit 10 ioreg -r -c AppleSmartBattery -d 1 -w0 2>/dev/null); a=$(printf '%s\n' "$x" | LC_ALL=C sed -n 's/^[ |]*"AppleRawCurrentCapacity" = \([0-9]*\)$/\1/p' | head -n 1); b=$(printf '%s\n' "$x" | LC_ALL=C sed -n 's/^[ |]*"AppleRawMaxCapacity" = \([0-9]*\)$/\1/p' | head -n 1); c=$(pmset -g batt 2>/dev/null | sed -n 's/^.*[^0-9]\([0-9][0-9]*\)%.*/\1/p' | head -n 1)
	  d=$(LC_ALL=C sed -n 's/^addon[[:space:]]batpct[[:space:]]\([a-z]*\).*/\1/p' "$u/efi-options.txt" 2>/dev/null | tail -n 1); echo "Real battery percentage in Install XPS EFI: ${d:-not picked}"
	  if [ "${b:-0}" -gt 0 ] && [ -n "$a" ] && [ -n "$c" ]; then v=$((a * 100 / b)); w=$((v > c ? v - c : c - v)); echo "raw: $a of $b mAh = $v %; macOS shows $c %"
		if [ "$d" = on ]; then if [ $w -le 3 ]; then ck "Real battery percentage" works "macOS shows $c %, the battery says $v %"; else ck "Real battery percentage" FAILS "macOS shows $c %, the battery says $v %"; fi; fi
	  else echo "raw: could not be read"; [ "$d" = on ] && [ -z "$c" ] && ck "Real battery percentage" FAILS "macOS shows no percentage"; fi
	  echo; echo "== 6. SpeedShift (IntelSpeedShiftEPP) and what the processor was last asked for"
	  x=$(cc_limit 20 ioreg -r -c IntelSpeedShiftEPP -d 1 -w0 2>/dev/null | LC_ALL=C grep -E '^[ |]*"[A-Za-z]+" = ("[A-Za-z0-9 ._-]*"|[0-9]+)$' | LC_ALL=C grep -v -E '"(IO|CFBundle)' | sed 's/^[ |]*/  /'); v=$(xprop cpu-hwp)
	  if [ -n "$x" ] || cc_kgrep -q 'IntelSpeedShiftEPP'; then echo "running"; printf '%s\n' "$x"
		a=$(printf '%s\n' "$x" | sed -n 's/^ *"TargetPEPP" = //p' | head -n 1); b=$(printf '%s\n' "$v" | sed -n 's/^.*EPP 0x\([0-9a-fA-F]*\).*/\1/p')
		if [ -n "$a" ] && [ -n "$b" ]; then [ "$a" = $((0x$b)) ] && ck "SpeedShift" works "the processor has the value it set ($a)" || { pmset -g batt 2>/dev/null | grep -q "Battery Power" && ck "SpeedShift" FAILS "it does not hold on battery: it asked for $a, the processor works with $((0x$b))" || ck "SpeedShift" "not tested" "it asked for $a, the processor's last reading was $((0x$b))"; }; else ck "SpeedShift" works "its driver is running"; fi
	  elif opton epp; then echo "NOT running, although it is switched on in Install XPS EFI"; ck "SpeedShift" FAILS "it is switched on in Install XPS EFI and does not run"; else echo "not installed"; fi
	  echo "processor: ${v:-(XPSSMC did not say)}"
	  echo; echo "== 7. smoother window animations (CASync)"
	  v=$(nvram xpssmc-casync 2>/dev/null | cut -f2- | LC_ALL=C tr -cd '0-9.:' | cut -c1-40); x=$(cc_limit 20 ioreg -r -c CASyncXPS -d 1 -w0 2>/dev/null | sed -n 's/^[ |]*"Status" = "\([^"]*\)".*/\1/p' | head -n 1); d=""
	  if [ -z "$v$x" ]; then cc_kgrep -q CASync && echo "the author's version runs; it keeps no state" || echo "not installed"
	  else echo "the driver: ${x:-(not running)}"
		case "$v" in 0*) a="the last start was good" ;; 1*) a="this start is not judged yet, or it never got to a steady desktop" ;; 2*) a="OFF for this one start, because the start before never got to a steady desktop" ;; 3*) a="second try after a bad start" ;; 4*) a="OFF until it is picked again in Install XPS EFI, because two starts never got to a steady desktop" ;; *) a="nothing stored" ;; esac
		echo "stored: ${v:-nothing} = $a"
		b=${v##*:}; case "$b" in ''|*[!0-9]*|????????) b="" ;; esac; [ ${#b} = 10 ] && echo "last good start judged: $(date -r "$b" '+%Y-%m-%d %H:%M:%S')" || b=""
		case "$v,$x" in 2*|4*|*,off:*) d=1; ck "Smoother window animations" FAILS "switched off: $(echo "${x:-$a}" | cut -c1-110)" ;; 0*,on*|0*,no\ page*) ck "Smoother window animations" works "on, and the last start was good" ;; esac
		if [ -n "$d" ]; then echo "-- what happened after the last good start (a start with an early end, a panic or a crash of WindowServer is the likely reason)"
			c=""; [ -z "$b" ] || c=$(date -r "$b" '+%Y-%m-%d %H:%M'); echo "starts:"; LC_ALL=C awk -v c="$c" 'substr($0, 1, 16) >= c' "$LG/st" | sed 's/^/  /'
			echo "shut-downs and starts macOS lists:"; last reboot shutdown 2>/dev/null | head -n 12 | sed 's/^/  /'
			echo "causes:"; lgcat shut 2>/dev/null | LC_ALL=C sed -n -E 's/^(20[0-9-]+ [0-9:]{8}).*(Previous shutdown cause: -?[0-9]+).*/  \1 \2/p' | sort -u | tail -n 12
			echo "reports:"; ls -t /Library/Logs/DiagnosticReports 2>/dev/null | LC_ALL=C grep -E '^(WindowServer|Dock|Kernel|panic-full|SleepWakeFailure|ShutdownStall)[A-Za-z0-9._-]*$' | head -n 12 | sed 's/^/  /'; fi
	  fi
	  echo; echo "== 8. apps that macOS lists more than once (first Launch Services, then Spotlight; details: dock-apps.txt)"; grep -E '^[0-9]+ (of these|other) apps' dock-apps.txt 2>/dev/null || echo "(not read)"
	} > xps-tracking.txt 2>&1
	{ echo "== the job"; launchctl print system/org.xpssmc.undervolt 2>/dev/null | grep -E '^[[:space:]]*(state|pid|last exit code|runs) = ' || echo "(not loaded)"
	  [ -x "$u/xps-undervolt" ] && { echo "== xps-undervolt"; cc_limit 10 asuser "$u/xps-undervolt" --version < /dev/null 2>&1; cc_limit 10 asuser "$u/xps-undervolt" --status < /dev/null 2>&1; }
	  for f in conf state run; do echo "== undervolt.$f"; [ -f "$u/undervolt.$f" ] && [ ! -L "$u/undervolt.$f" ] && head -n 40 "$u/undervolt.$f" 2>/dev/null | LC_ALL=C grep -E '^[a-z0-9]+=' | grep -v '^session=' || echo "(none)"; done
	  for f in undervolt.log.1 undervolt.log; do [ -f "/Library/Logs/XPSSMC/$f" ] && [ ! -L "/Library/Logs/XPSSMC/$f" ] && { echo "== $f (last 300 lines)"; tail -n 300 "/Library/Logs/XPSSMC/$f"; }; done
	  echo "== the last starts and shut-downs (a restart takes about a minute; a longer gap was a full shut-down)"; last reboot shutdown 2>/dev/null | head -n 8; } > undervolt.txt 2>&1
	{ echo "== every property of XPSSMC (the whole list of devices is in ioreg.txt)"; LC_ALL=C grep -E '^[ |]*"[^"]+" = ' "$LG/xp" | LC_ALL=C grep -v -E '"(hibernate-key|IO[A-Za-z]*|CFBundle[A-Za-z]*)" = ' | sed 's/^[ |]*//' | cut -c1-3000 | grep . || echo "(XPSSMC does not run)"; } > xpssmc.txt
}
dgt() { LC_ALL=C tr -cd '0-9'; }
works() {      # what-works.txt: each part of this laptop, from what the run read
	local io=ioreg.txt e v a b
	has() { LC_ALL=C grep -q "class $1[,>]" "$io" 2>/dev/null; }
	drv() { if has "$2"; then ck "$1" works "${3:-its driver $2 is running}"; else ck "$1" FAILS "no driver on it ($2 is not in the device list)"; fi; }
	[ -s "$io" ] || { echo "The device list could not be read, so nothing could be checked." > what-works.txt; return 0; }
	if ! grep -q '^CHECK.Graphics: Metal' "$LG/works" 2>/dev/null; then v=$(sed -n 's/^ *Metal[A-Za-z ]*: *//p' displays/graphics.txt 2>/dev/null | head -n 1)
		case "$v" in *Metal*|Supported*) ck "Graphics: Metal" works "macOS reports $v" ;; *) if has IGAccelDevice; then ck "Graphics: Metal" "not tested" "the driver runs; macOS did not say"; else ck "Graphics: Metal" FAILS "no graphics acceleration"; fi ;; esac; fi
	drv "Screen brightness" AppleBacklightDisplay "$(sed -n 's/.*"brightness"={\([^}]*\)}.*/now \1/p' "$io" | head -n 1 | tr -d '"')"
	e=$(sed -n 's/^== Wi-Fi port \(en[0-9]*\)$/\1/p' radio.txt 2>/dev/null)
	if [ -z "$e" ]; then ck "Wi-Fi" FAILS "macOS sees no Wi-Fi card"; elif grep -q 'status: active' radio.txt; then ck "Wi-Fi" works "joined$(sed -n -E 's/^ *(PHY Mode|Transmit Rate): *(.*)$/, \1 \2/p' radio.txt | head -n 2 | tr -d '\n')"
	elif grep -q ': Off' radio.txt; then ck "Wi-Fi" "not tested" "it is switched off"; else ck "Wi-Fi" "not tested" "it is on, and not joined to a network"; fi
	if grep -q '^ *State: On' radio.txt 2>/dev/null; then ck "Bluetooth" works "on$(grep -c '^ *Minor Type:' radio.txt | awk '$1 { print ", " $1 " device(s) connected" }')"; elif grep -q '^ *State: Off' radio.txt 2>/dev/null; then ck "Bluetooth" "not tested" "it is switched off"; else drv "Bluetooth" IOBluetoothHCIController; fi
	drv "Trackpad driver" VoodooI2CPrecisionTouchpadHIDEventDriver; drv "Touchscreen driver" VoodooI2CTouchscreenHIDEventDriver; drv "Keyboard driver" ApplePS2Keyboard
	v=$(sed -n 's/.*"kbd" = {.*"ok"=\([0-9]*\).*/\1/p' "$io" | head -n 1); case "$v" in 1) ck "Keyboard light" works "the laptop answers to it" ;; "") ck "Keyboard light" "not tested" "XPSSMC did not say" ;; *) ck "Keyboard light" FAILS "the laptop did not answer" ;; esac
	if has IOAudioHDAEngine; then v=$(LC_ALL=C sed -n 's/^[ |]*"IOAudioEngineDescription" = "\(.*\)"$/\1/p' "$io")
		case "$v" in *Speaker*|*Headphone*) ck "Speakers and headphones" works "macOS has a sound output (IOAudioHDA)" ;; *) ck "Speakers and headphones" FAILS "IOAudioHDA runs and gives no output" ;; esac
		case "$v" in *Mic*) ck "Microphone" works "macOS has a sound input (IOAudioHDA)" ;; *) ck "Microphone" FAILS "IOAudioHDA runs and gives no input" ;; esac
	else drv "Speakers and headphones" AppleHDAEngineOutput "macOS has a sound output"; drv "Microphone" AppleHDAEngineInput "macOS has a sound input"; fi
	if LC_ALL=C grep -q -i 'webcam[^<]*<class IOUSBHostDevice' "$io"; then ck "Camera" works "it is on USB; macOS drives it by itself"; else ck "Camera" FAILS "it is not on USB"; fi
	drv "SD card reader" RealtekRTS525AController; drv "Thunderbolt" AppleThunderboltHAL; drv "SSD" IONVMeController "$(sed -n 's/^result: //p' ssd.txt 2>/dev/null | head -n 1 | grep . || echo "its driver is running")"
	a=$(LC_ALL=C grep -oE '"(AppleRawMaxCapacity|NominalChargeCapacity)" ?= ?[0-9]+' "$io" | head -n 1 | sed 's/.*=//' | dgt); b=$(LC_ALL=C grep -oE '"DesignCapacity" ?= ?[0-9]+' "$io" | head -n 1 | sed 's/.*=//' | dgt)
	if ! has AppleSmartBattery; then ck "Battery" FAILS "macOS sees no battery"; elif [ "${b:-0}" -gt 0 ] && [ -n "$a" ]; then ck "Battery" works "$((a * 100 / b)) % of its first capacity, $(LC_ALL=C sed -n 's/.*"CycleCount" *= *\([0-9]*\).*/\1/p' "$io" | head -n 1) charge cycles"; else ck "Battery" works "macOS sees it"; fi
	v=$(grep -c -E '^20.* Wake[ 	]' displays/prev-boot.txt 2>/dev/null); if [ "${v:-0}" -gt 0 ]; then ck "Sleep and wake" works "$v wakes in the last day"; else ck "Sleep and wake" "not tested" "it did not sleep in the last day"; fi
	v=$(sed -n 's/^(\([0-9]*\) devices, \([0-9]*\) without a driver)$/\2 of \1/p' hardware-devices.txt 2>/dev/null); case "$v" in "") ;; "0 of "*) ck "Every device has a driver" works "${v#0 of } devices" ;; *) ck "Every device has a driver" "not tested" "$v have none, see hardware-devices.txt (some never need one)" ;; esac
	{ echo "What works on this laptop, from what this run read or measured. Quick checks: a driver that runs is not proof that everything about it is fine."; echo; ckshow "$LG/works"; } > what-works.txt
}
hint() { echo "- $1" >> hints.txt; }
heavy() {      # cp32a: programs that used half a processor core or more on average since they started (20 minutes ago or longer)
	ps -axo pid=,etime=,time=,comm= 2>/dev/null | LC_ALL=C awk 'function sec(t,  a, n, i, d, r) { d = 0; if (t ~ /-/) { d = t + 0; sub(/^[0-9]+-/, "", t) } n = split(t, a, ":"); r = 0; for (i = 1; i <= n; i++) r = r * 60 + a[i]; return r + d * 86400 }
		{ e = sec($2); c = sec($3); if (e < 1200 || c < e / 2) next; n = $0; sub(/^ *[0-9]+ +[^ ]+ +[^ ]+ +/, "", n); sub(/^.*\//, "", n)
			w = (n ~ /^(cloudd|bird|fileproviderd)$/) ? " (iCloud)" : (n ~ /^(photolibraryd|photoanalysisd|cloudphotod)$/) ? " (Photos)" : (n ~ /^(mds|mds_stores|mdworker.*|corespotlightd)$/) ? " (Spotlight)" : ""
			printf("%d %d %d %s%s\n", c * 100 / e, c / 60, e / 60, n, w) }' | sort -rn | head -n 8; }
hints() {      # hints.txt: things worth a look; damaged-files.txt; quick-look.txt: the first page
	local v n f a
	: > hints.txt; [ -n "$REL" ] && hint "$RTXT"
	grep -q "^LIKELY CAUSE" start-timeline.txt 2>/dev/null && hint "this start was slow from its first seconds on, see start-timeline.txt"
	[ -s "$LG/slept" ] && hint "the laptop slept while these logs were collected, see xps-tracking.txt"
	v=$(sed -n 's/^[0-9]* of these apps, \([0-9]*\) with more than one entry$/\1/p' dock-apps.txt 2>/dev/null | head -n 1); [ "${v:-0}" -ge 10 ] && hint "macOS lists $v of Apple's apps more than once, see dock-apps.txt"
	n=$(find /Library/Logs/DiagnosticReports -maxdepth 1 -name '*.panic' -mtime -7 2>/dev/null | grep -c .); [ "$n" -gt 0 ] && { f=$(ls -t /Library/Logs/DiagnosticReports/*.panic 2>/dev/null | head -n 1); hint "$n kernel panic(s) in the last 7 days, the newest $(stat -f '%Sm' -t '%Y-%m-%d %H:%M' "$f" 2>/dev/null): $(LC_ALL=C grep -a -m 1 -o 'panic(cpu.*' "$f" 2>/dev/null | sed 's/\\n.*//' | cut -c1-200)"; }
	lgcat shut 2>/dev/null | LC_ALL=C sed -n -E 's/^(20[0-9-]+ [0-9:]{5}).*Previous shutdown cause: (-?[0-9]+).*/\1 \2/p' | sort -u | while read -r a f v; do case "$v" in 5|0) ;; 3) hint "$a $f: the start after a forced power-off (the power button held, cause 3)" ;; *) hint "$a $f: the start after an unusual power-off (cause $v)" ;; esac; done
	v=$(df -k / 2>/dev/null | awk 'NR == 2 { print int($4 / 1048576) }'); [ -n "$v" ] && [ "$v" -lt 15 ] && hint "only $v GB free on the start-up disk (hibernation and updates need more)"
	v=$(sysctl -n vm.swapusage 2>/dev/null | sed -n 's/.*used = \([0-9]*\).*/\1/p'); [ "${v:-0}" -ge 2048 ] && hint "$v MB of swap in use: memory is short"
	LC_ALL=C grep -q -E '^"ItlwmDMAFailures" = "?[1-9]' continuity.txt 2>/dev/null && hint "the Wi-Fi driver could not map memory (ItlwmDMAFailures), see continuity.txt"
	heavy | head -n 3 | while read -r v n a f; do hint "$f has kept a processor core $v % busy since it started ($n of $a minutes): it slows this laptop, uses its battery, and makes the log searches slow, see cpu-load.txt"; done
	v=$(sysctl -n vm.loadavg 2>/dev/null | awk '{ print int($2) }'); [ "${v:-0}" -ge 12 ] && hint "the processor queue was $v long at the end of this run (the log searches add to it), see cpu-load.txt"
	pmset -g assertions 2>/dev/null | LC_ALL=C sed -n -E 's/^ *pid [0-9]+\(([^)]*)\): \[[^]]*\] [0-9:]+ (PreventUserIdleSystemSleep|PreventSystemSleep|NoIdleSleepAssertion) .*/\1/p' | sort | uniq -c | while read -r n a; do case "$a" in powerd|collect*) ;; *) hint "$a keeps this laptop from sleeping by itself ($n hold(s))" ;; esac; done
	v=$(pmset -g therm 2>/dev/null | sed -n -E 's/.*CPU_Speed_Limit *= *([0-9]+).*/\1/p'); [ -n "$v" ] && [ "$v" -lt 100 ] && hint "macOS holds the processor at $v % because of heat or the charger"
	grep '^CHECK' "$LG/works" 2>/dev/null | awk -F'\t' '$3 == "FAILS" { print $2 ": " $4 }' | while IFS= read -r a; do hint "does not work: $a"; done
	grep 'NO DRIVER' hardware-devices.txt 2>/dev/null | awk '{ print $1, $2, $3 }' | while IFS= read -r a; do hint "no driver on $a"; done
	n=$(find "$(eval echo "~$CU" 2>/dev/null)/Library/Logs/DiagnosticReports" /Library/Logs/DiagnosticReports -maxdepth 1 \( -name 'XPSSMC*' -o -name 'CollectLogs*' -o -name 'Install*EFI*' -o -name 'legacyLoader*' \) -mtime -3 2>/dev/null | grep -c .); [ "$n" -gt 0 ] && hint "$n crash report(s) of our apps or the settings window in the last 3 days, see crashes/"
	LC_ALL=C grep -a -h -i -E "failed to load|can.t load|kxld.*(error|fail)|link error" dmesg.txt kernel-boot.txt 2>/dev/null | LC_ALL=C sed -E 's/^.*((com|org|as|science|ru)[.][A-Za-z0-9._-]+).*$/\1/' | cut -c1-120 | sort | uniq -c | sort -rn | head -n 5 | while read -r n a; do case "$a" in com.apple.*) hint "one of Apple's own drivers did not load ($n line(s)): $a. Only worth a look when something does not work" ;; *) hint "a driver did not load ($n line(s)): $a" ;; esac; done
	# cp36a (thread "Go over the new XPS logs"): the chip keeps an old firmware over a restart, and bluetoothd then ends again and again
	n=$(LC_ALL=C grep -a -o 'bluetoothd([0-9]*)' kernel-boot.txt 2>/dev/null | sort -u | grep -c .); if [ "${n:-0}" -ge 6 ]; then
		if grep -q '^ *Firmware Version: v256 ' radio.txt 2>/dev/null; then hint "Bluetooth keeps restarting ($((n - 1)) times in the hours this log covers) and its chip still runs an old firmware (v256), which it keeps over a restart: shut down, unplug the charger, wait a minute, then start"
		else hint "Bluetooth keeps restarting ($((n - 1)) times in the hours this log covers), see radio.txt and bluetooth-services.txt"; fi; fi
	# one message that fills the kernel log pushes the start-up lines out of it
	n=$(cc_nr dmesg.txt); [ "${n:-0}" -ge 2000 ] && LC_ALL=C sed -E -e 's/^\[[ 0-9.]*\]: *//' -e 's/0x[0-9a-fA-F]+/N/g; s/[0-9]+/N/g' dmesg.txt | cut -c1-60 | sort | uniq -c | sort -rn | head -n 1 | while read -r v a; do [ $((v * 100 / n)) -ge 30 ] && hint "$((v * 100 / n)) % of the kernel messages are one line ($v of $n): $a"; done
	v=$(wifidrops); [ "${v:-0}" -ge 3 ] && hint "the Wi-Fi link went down $v times by itself in the hours the log search covered (drops around a start, a sleep or a wake left out), see radio.txt"
	v=$(sed -n 's/^result: //p' ssd.txt 2>/dev/null | head -n 1); case "$v" in ''|Good*) ;; *) hint "the SSD says: $v" ;; esac
	a=$(grep -l -e 'stopped: the log search' -e '^(lines are missing between' *.txt */*.txt 2>/dev/null | paste -sd, - | sed 's/,/, /g'); [ -z "$a" ] || hint "a log search ran out of time, so these files do not have everything (each says at its end from when or until when it has): $a. $([ -s "$LG/kboot.cov" ] || [ -z "${LGW:-}" ] || echo "The kernel messages since this start are all there. ")For the rest, run Collect Logs again when the laptop is quiet${LGB:+, with the charger in}"
	v=$(LC_ALL=C sed -n -E 's/.*fileproviderd: unsetting SF_DATALESS bsd_flag on ino ([0-9]+) .*/\1/p' kernel-boot.txt 2>/dev/null | sort | uniq -c | awk '{ n++; t += $1 } END { print n + 0, t + 0 }'); n=${v#* }; v=${v% *}
	if [ "$n" -ge 300 ] && [ "$n" -ge $((v * 3)) ]; then hint "iCloud loads the same folders again and again ($v folders, $n times in the hours this log covers), see kernel-boot.txt"
	elif [ "$v" -ge 100 ]; then hint "iCloud is still loading folders for the first time ($v in the hours this log covers): it is busy until it has them all"; fi
	v=$(sed -n 's/^power lost without a shut-down: \([0-9]*\) times.*/\1/p' ssd.txt 2>/dev/null | head -n 1)
	[ -z "$v" ] || ls -t "${O%/*}"/XPS-logs-20*.zip "${O%/*}/$CC_MN"-logs-20*.zip 2>/dev/null | head -n 5 | while IFS= read -r f; do      # the newest earlier bundle that says it
		a=$(cc_limit 20 unzip -p "$f" '*/ssd.txt' 2>/dev/null < /dev/null | sed -n 's/^power lost without a shut-down: \([0-9]*\) times.*/\1/p' | head -n 1); [ -n "$a" ] || continue
		[ "$v" -le "$a" ] || hint "the SSD lost power without a shut-down $((v - a)) more time(s) since the logs in ${f##*/} ($v in all), see ssd.txt"; break; done
	{ echo "== lines in the kernel messages about unreadable or damaged files"; v=$(LC_ALL=C grep -a -c 'decmpfs_read_compressed.* err 45$' "$LG/kboot" 2>/dev/null); [ "${v:-0}" = 0 ] || echo "(left out: $v lines \"decmpfs_read_compressed ... err 45\", most likely files that are only in iCloud, so no damage)"
	  LC_ALL=C grep -a -h -v -E 'decmpfs_read_compressed.* err 45|nx_get_volume_group.* failed with error 2$' dmesg.txt kernel-boot.txt 2>/dev/null | LC_ALL=C grep -a -h -i -E 'failed to inflate|decmpfs|I/O error|media is not present|apfs.*(corrupt|checksum|error)|code signature.*invalid|disk[0-9s]+: .*error' | lgkey | cut -c1-300 | sort | uniq -c | sort -rn | head -n 40 | grep . || echo "(none)"
	  echo; echo "== our own programs, read again in full"; for f in /Library/PreferencePanes/XPSSMC.prefPane "$(eval echo "~$CU" 2>/dev/null)/Library/PreferencePanes/XPSSMC.prefPane" $(ps -axo comm= 2>/dev/null | sed -n 's#\(.*/[A-Za-z]*\.app\)/Contents/MacOS/XPSSMC[A-Za-z]*$#\1#p' | tr ' ' '?' | sort -u); do
		[ -e "$f" ] || continue; if v=$(cc_limit 60 codesign -v "$f" 2>&1 < /dev/null); then echo "good     ${f##*/}"; else echo "DAMAGED  ${f##*/}: $(echo "$v" | tail -n 1 | sed 's/^.*: //' | cut -c1-160)"; fi; done; } > damaged-files.txt 2>&1
	grep '^DAMAGED' damaged-files.txt | while IFS= read -r a; do hint "$a"; done; sed -n '/^== our own/q;p' damaged-files.txt | grep -q '^ *[0-9]' && hint "the kernel could not read some files, see damaged-files.txt"
	[ -s hints.txt ] || echo "- nothing stood out" > hints.txt
	{ echo "QUICK LOOK, $(date '+%Y-%m-%d %H:%M')"; echo "$(sysctl -n hw.model 2>/dev/null), macOS $(sw_vers -productVersion 2>/dev/null) ($(sw_vers -buildVersion 2>/dev/null)), up $(uptime | sed 's/^.*up *//; s/,  *[0-9]* user.*//')"
	  echo "installed EFI: $(nvram 7C436110-AB2A-4BBB-A880-FE41995C9F82:xpssmc-opencore 2>/dev/null | cut -f2- | sed 's/%00$//'); XPSSMC driver $(cc_kgrep 'org[.]xpssmc[.]kext ' 2>/dev/null | sed -n 's/.*org[.]xpssmc[.]kext (\([0-9.]*\)).*/\1/p' | head -n 1)"
	  sed -n '/^== versions/,$p' system.txt 2>/dev/null | sed 1d | grep -E '^(pane|running)'
	  echo; echo "WORTH A LOOK"; cat hints.txt; echo; echo "WHAT WORKS"; tail -n 1 what-works.txt 2>/dev/null; grep -A40 '^FAILS' what-works.txt 2>/dev/null | sed '/^  (/q'
	  [ -f performance.txt ] && { echo; echo "SPEEDS"; sed -n '/^SPEEDS/,/^ *(Heavy/p' performance.txt | grep '^  [^(]'; }; } > quick-look.txt 2>&1
}
wcol() {      # what-was-collected.txt: what is in the zip, what was left out, what failed and why
	{	echo "WHAT WAS COLLECTED ($(date '+%Y-%m-%d %H:%M'))"; echo "This start: $(cc_kind)"
		while IFS='|' read -r a f; do
			[ -n "$a" ] || continue
			set -- $f; n=0; v=""; for f in "$@"; do [ -s "$f" ] || { [ -d "$f" ] && [ -n "$(ls "$f" 2>/dev/null)" ]; } && n=$((n + 1)); [ -f "$f" ] && grep -q -e 'stopped: the log search' -e '^(lines are missing between' "$f" 2>/dev/null && v=1; done
			if [ $n = 0 ]; then printf '%-34s %s\n' "$a" "FAILED: nothing could be read"; elif [ -n "$v" ]; then printf '%-34s %s\n' "$a" "collected, but a log search ran out of time"; else printf '%-34s %s\n' "$a" collected; fi
		done <<'XEOF'
System and versions|system.txt kexts-third-party.txt
Hardware report and disks|hardware-report.txt disks.txt
Devices and their drivers|hardware-devices.txt ioreg.txt
Kernel messages|dmesg.txt kernel-boot.txt
The start before this one|displays/prev-boot.txt
Crash reports and panics|crashes panics starts.txt
Power, sleep and hibernation|power.txt hibernate.txt power-before.txt power-after.txt
Deep idle, sleeps, starts, power|xps-tracking.txt start-timeline.txt undervolt.txt xpssmc.txt
Wi-Fi and Bluetooth report|radio.txt wifi-link.txt
Apple features|ecosystem.txt airdrop.txt continuity.txt
Live Text|live-text.txt
Sound|audio-jack.txt music-audio.txt
Camera|webcam.txt
Graphics and screens|displays
Touchscreen|touchscreen-report.txt
SD card reader and SSD|sd-reader.txt ssd.txt
Thunderbolt and USB-C|thunderbolt
Start-up items and security|extras.txt
OpenCore and its settings|opencore
Installer logs|install-log.txt installers
What works, things worth a look|what-works.txt hints.txt
XEOF
		printf '%-34s %s\n' "Performance test" "$PERFW" "Trackpad and keys test" "LEFT OUT: it needs you to touch things, so it has its own button (Trackpad and Keys Test)" "Other macOS systems on this laptop" "LEFT OUT: this collector never opens other volumes; run it in that system"
	} > what-was-collected.txt 2>/dev/null
}
if [ "$ONLY" = vacuumtube ]; then
	STOT=2; step 'what VacuumTube did: its log, crashes, settings and playback'
	cc_vtonly
	rm -rf "$LG"; step 'privacy (video names, links and addresses removed)'; cc_onlyend "$O"
elif [ "$ONLY" = touchscreen ]; then
	STOT=2; step 'how the touchscreen worked: its log, its driver, the last wakes'
	{ sw_vers; sysctl -n hw.model kern.boottime 2>/dev/null; uptime; echo; echo "== drivers"; cc_kgrep -E 'VoodooI2C|VoodooInput|VoodooPS2|VoodooRMI|XPSSMC|xpssmc' || echo "(none listed)"; } > this-computer.txt 2>&1
	{ if [ "$(id -u)" = 0 ]; then dmesg; else sudo dmesg; fi; } 2>/dev/null < /dev/null | LC_ALL=C grep -a -E 'VoodooI2C|VoodooInput|XPSSMC: (touch|wake|sleep)|didTerminate|AppleIntelLpssI2C' | lgkey | tail -n 3000 > dmesg.txt
	[ -s dmesg.txt ] || echo "(no line about the touchscreen in the kernel messages, which only go back a minute or so, or they need the password)" > dmesg.txt
	tmo 90 log show --last 12h --style compact --predicate 'eventMessage CONTAINS "XPSSMC: touch"' < /dev/null 2>/dev/null | grep -a 'XPSSMC: touch' | lgkey | tail -n 400 > rtsx.txt
	: > kernel-boot.txt; touch_wake; touch_use; rm -f kernel-boot.txt rtsx.txt
	for c in VoodooI2CPCIController VoodooI2CControllerDriver VoodooI2CHIDDevice VoodooI2CTouchscreenHIDEventDriver VoodooI2CMultitouchInterface; do
		echo "== $c"; ioreg -r -c "$c" -d 3 -w0 2>/dev/null | LC_ALL=C cut -c1-400 | head -n 400; echo; done > touchscreen-registry.txt
	{ echo "== kernel panics of the last weeks, and how many of their lines name the input driver that ended (didTerminate)"
	  ls -t /Library/Logs/DiagnosticReports/*.panic 2>/dev/null | head -n 12 | while IFS= read -r f; do echo "$(stat -f '%Sm' -t '%Y-%m-%d %H:%M' "$f" 2>/dev/null)  $(LC_ALL=C grep -a -c 'didTerminate' "$f" 2>/dev/null)"; done
	  echo; echo "== the last wakes (our wake.log, last 400 lines)"; relold /Library/Logs/XPSSMC/wake.log; tail -n 400 /Library/Logs/XPSSMC/wake.log 2>/dev/null || echo "(none)"
	  echo; echo "== pmset -g log, last 60 sleeps and wakes"; tmo 40 pmset -g log 2>/dev/null < /dev/null | grep -E ' (Sleep|Wake|DarkWake)[ 	]' | tail -n 60; } > wakes.txt 2>&1
	rm -rf "$LG"; step 'privacy (serial numbers and IDs shortened)'; cc_onlyend "$O"
elif [ -n "$ONLY" ]; then      # cp28a: performance, wireless, input
	{ sw_vers; sysctl -n hw.model machdep.cpu.brand_string hw.memsize kern.boottime 2>/dev/null; uptime; echo; echo "== drivers"; cc_kgrep -v 'com[.]apple[.]' || echo "(none listed)"; } > this-computer.txt 2>&1
	case "$ONLY" in performance) STOT=$((PSTEPS + 1)); perf_test "$QUICK"; [ ! -s "$LG/frwork.txt" ] || { echo; cat "$LG/frwork.txt"; } >> performance.txt ;;
	wireless) STOT=3; step "the Wi-Fi and Bluetooth part of the log (a few minutes)"; lgo radio --last 6h --style compact --predicate "$RADQ"; lgcat radio > /dev/null
		step "the state of Wi-Fi and Bluetooth"; radio_report; cc_limit 60 cc_netcounters > network-counters.txt 2>&1 ;;
	input) STOT=9; input_test ;; esac
	rm -rf "$LG"; step 'privacy (serial numbers and IDs shortened)'; cc_onlyend "$O"
fi
step "system details"
# cp45a (Continuity thread, 31 Dec: which address is which): the same address, or connection id, gets the same number in one file; "own" is this laptop's,
# "none" an empty one; no address itself is written. For the Wi-Fi driver's values, and for the kernel's lines around each AirDrop
ADSTAND='
my (%st, %sn); { my $o = lc(shift(@ARGV) || ""); for my $x (split " ", $o) { $x =~ s/%.*//; $st{norm($x)} = "own" } }
sub norm { my $x = lc shift; $x = join(":", map { sprintf("%02s", $_) } split /:/, $x) if $x =~ /^(?:[0-9a-f]{1,2}:){5}[0-9a-f]{1,2}$/; $x }
sub st { my ($k, $x) = @_; $x = norm($x); return "none" if $x !~ /[1-9a-f]/; $st{$x} = $k . ++$sn{$k} unless $st{$x}; $st{$x} }
sub stand { my $l = shift;
	$l =~ s/\b[0-9A-Fa-f]{8}-(?:[0-9A-Fa-f]{4}-){3}[0-9A-Fa-f]{12}\b/st("id", $&)/ge;
	$l =~ s/(?<![0-9A-Za-z:])(?:[0-9A-Fa-f]{1,2}:){5}[0-9A-Fa-f]{1,2}(?![0-9A-Za-z:])/st("mac", $&)/ge;
	$l =~ s/(?<![0-9A-Za-z:])((?:[0-9A-Fa-f]{0,4}:){2,7}[0-9A-Fa-f]{0,4})(?:%\w+)?(?![0-9A-Za-z:])/my ($x, $w) = ($1, $&); $x =~ m{::} || $x =~ tr{:}{} == 7 ? st("ip6-", $x) : $w/ge;
	$l =~ s/(?<![0-9.])\d{1,3}(?:\.\d{1,3}){3}(?![0-9])/st("ip4-", $&)/ge; $l =~ s/<IPv([46])-redacted>/(ip$1, hidden by macOS)/g;
	$l =~ s/\b(?=[0-9A-Fa-f]*[A-Fa-f])(?=[0-9A-Fa-f]*[0-9])[0-9A-Fa-f]{12}\b/st("mac", $&)/ge; $l }'
adown() { ifconfig -a 2>/dev/null | LC_ALL=C awk '$1 == "ether" || $1 == "inet" || $1 == "inet6" { printf "%s ", $2 }'; }
wdvals() { tmo 30 ioreg -l -w0 2>/dev/null | LC_ALL=C grep -oE '"(ITLAWDL|ItlwmX|ItlwmWCL|ItlwmAWDL)[A-Za-z0-9]*" = .*' | LC_ALL=C cut -c1-6000 | LC_ALL=C sort -u; }
if [ "$CC_DARWIN" -ge 20 ] && [ -z "$ONLY" ]; then wdvals > "$LG/wdv0"; WDT0=$(date +%H:%M:%S); fi      # first of all: the driver only keeps its last 64 seconds and 3 stalls
mlps > "$LG/ml0"
# cp34b: first of all, because frames that were on time are only kept in memory for some minutes
[ "$CC_DARWIN" -lt 19 ] || lgo frnow --start "$(date -r $((RUN0 - 180)) '+%Y-%m-%d %H:%M:%S')" --end "$(date -r $RUN0 '+%Y-%m-%d %H:%M:%S')" --signpost --style compact --predicate 'subsystem == "com.apple.SkyLight"'
{ sw_vers; uname -a; sysctl -n machdep.cpu.brand_string hw.model hw.memsize kern.boottime; uptime
  echo "boot-args: $(nvram boot-args 2>/dev/null | cut -f2-)"
  nvram -p 2>/dev/null | grep -i -E 'xpssmc|opencore|csr-active|boot-args|bluetooth'
  # cp18b: our own versions (names and numbers only): the installed pane, then the menu app and Collect Logs as they run now
  echo "== versions"; bv() { [ -f "$1/Contents/Info.plist" ] && echo "$2: $(defaults read "$1/Contents/Info" CFBundleShortVersionString 2>/dev/null) ($(defaults read "$1/Contents/Info" CFBundleVersion 2>/dev/null))"; }
  bv /Library/PreferencePanes/XPSSMC.prefPane "pane (/Library)"; bv "$(eval echo "~$(stat -f %Su /dev/console 2>/dev/null)" 2>/dev/null)/Library/PreferencePanes/XPSSMC.prefPane" "pane (user's Library)"
  ps -axo comm= 2>/dev/null | grep -E '/Contents/MacOS/(XPSSMC[^/]*|CollectLogs)$' | sort -u | while IFS= read -r c; do bv "${c%/Contents/MacOS/*}" "running: ${c##*/}"; done; } > system.txt 2>&1
# cp17c: the drain BEFORE the collector works (every figure so far was taken during its own log searches): battery every 5 s for a minute, with
# package watts from powermetrics where it may run
pwpkg() {      # package watts, and how much of the time the package, the cores and the graphics spent in which sleep state
	echo "== processor package (powermetrics, $1)"
	grep -i -E 'sampled system activity|package power|C-state residency|(Cores|GPUs?) (Active|Busy)|average frequency|^(read|write): .*ops/s' "$LG/pm" | head -n 200 | grep . || echo "(powermetrics gave no values here: it needs administrator rights)"
	rm -f "$LG/pm"
}
pwread() {      # pwread [battery readings, 5 s apart] [powermetrics samples of 10 s] [first line]
	local i v a b c m="" sd="" N=${1:-13} M=${2:-6}
	[ "$(id -u)" = 0 ] || sd="sudo -n"
	echo "# ${3:-before any log search}, $(date '+%Y-%m-%d %H:%M:%S'); mA below 0 = drain. The gauge may refresh only every few readings"
	pmset -g batt 2>&1; uptime
	if ! pmset -g batt 2>/dev/null | grep -q "Battery Power"; then
		echo "(on the charger: no drain to read)"; tmo 20 $sd powermetrics --samplers cpu_power,gpu_power,disk -i 5000 -n 2 < /dev/null > "$LG/pm" 2>&1; pwpkg "2 samples of 5 s"; return 0; fi
	( tmo 75 $sd powermetrics --samplers cpu_power,gpu_power,disk -i 10000 -n "$M" < /dev/null > "$LG/pm" 2>&1; echo $? > "$LG/pm.rc" ) & CC_JOBS="${CC_JOBS:-} $!"; m=$!
	echo "time      mA now  mA average     mV  watts"
	i=0; while [ $i -lt "$N" ]; do [ $i = 0 ] || sleep 5; i=$((i + 1))
		v=$(ioreg -r -c AppleSmartBattery -d 1 -w0 2>/dev/null | sed -n -E 's/^[ |]*"(InstantAmperage|Amperage|Voltage)" = ([0-9-]+).*$/\1 \2/p')
		printf '%s\n' "$v" | /usr/bin/perl -e 'my %v; while (<STDIN>) { my ($k, $n) = split; next unless defined $n; $v{$k} = $n =~ /^-/ ? $n : unpack("q", pack("Q", $n)) }
			my $a = defined $v{InstantAmperage} ? $v{InstantAmperage} : $v{Amperage};
			if (!defined $a || !$v{Voltage}) { print "$ARGV[0]  no reading\n"; exit }
			printf "%s  %6d  %10s  %5d  %5.2f\n", $ARGV[0], $a, defined $v{Amperage} ? $v{Amperage} : "-", $v{Voltage}, $a * $v{Voltage} / 1000000' "$(date +%H:%M:%S)"
	done | tee "$LG/pwr0"
	awk '$5 ~ /^-?[0-9.]+$/ { n++; s += $5; if ($2 " " $4 != o) { u++; o = $2 " " $4 } if (n == 1 || $5 > x) x = $5; if (n == 1 || $5 < y) y = $5 } END { if (n) printf "average of %d readings: %.2f W (%.2f to %.2f); the gauge itself measured %d time(s) in them\n", n, s / n, y, x, u; else print "the battery gave no readings" }' "$LG/pwr0"
	wait "$m" 2>/dev/null
	# cp38a: where the battery's power goes, both read in the same seconds
	v=$(ioreg -r -c AppleBacklightDisplay -d 1 -l -w0 2>/dev/null | sed -n 's/.*"brightness"={\([^}]*\)}.*/\1/p' | head -n 1 | tr -d '"')
	awk -v br="$v" 'FNR == NR { if ($3 ~ /^-?[0-9]+$/ && $4 > 0) { n++; s -= $3 * $4 / 1000000 } next } /package power/ { v = $0; sub(/^.*: */, "", v); k++; q += v }
		END { if (n && k && s > 0) { b = s / n; p = q / k; printf "WHERE IT GOES: the battery gives %.1f W (average of the gauge), the processor package (with its graphics) takes %.1f W, so %.1f W (%.0f %%) go to the rest: screen, memory, SSD, Wi-Fi, fans, conversion%s\n", b, p, b - p, 100 * (b - p) / b, (br != "" ? "; brightness " br : "") }
			else print "WHERE IT GOES: not known, one of the two readings is missing" }' "$LG/pwr0" "$LG/pm"
	pwpkg "$M samples of 10 s"; rm -f "$LG/pwr0"
}
[ -n "$GUI" ] && echo "@@STEP $S/$STOT a power reading (1 minute on battery)" || echo "Reading the power use (1 minute on battery)…"
pwread > power-before.txt 2>&1
[ "$CC_DARWIN" -lt 19 ] || { fr_stack > "$LG/frstack" 2>/dev/null & FRST=$!; CC_JOBS="${CC_JOBS:-} $!"; }
# 2.8.3 (22:25 log: load average 183 seven minutes after boot): what is using the processors
{ echo "== top (CPU)"; top -l 2 -s 2 -o cpu -n 20 -stats pid,command,cpu,time,threads,state 2>/dev/null | awk '/^PID/{n++} n==2'
  echo "== kernel_task threads, wired memory"; vm_stat 2>/dev/null | head -n 12 ; } > cpu-load.txt 2>&1
pmset -g batt > "$LG/batt0" 2>&1   # cp10f: compared with the end of the run in cpu-load.txt
ps -axo pid,etime,time,%cpu,command 2>/dev/null | grep -E '[c]orespotlightd|[m]ds_stores|/[m]ds( |$)' > "$LG/sp0"   # cp10h: spotlight/corespotlight.txt
if [ -n "$PERF" ]; then STOT=$((STOT + PSTEPS)); [ -z "${FRST:-}" ] || wait $FRST 2>/dev/null; perf_test "$QUICK"; if [ -s performance.txt ]; then PERFW="collected"; else PERFW="FAILED: it ended without a report"; fi; fi   # cp28a: before the log searches start
step "the list of drivers"
if [ "$CC_DARWIN" -ge 20 ]; then cc_limit 120 kmutil showloaded --list-only > kexts-all.txt; else cc_kgrep "" > kexts-all.txt; fi   # 17 Dec: an XPS Terminal run stopped here (load 36-48 after boot); cp10p: kextstat only before Big Sur (a kmutil timeout no longer also runs kextstat)
{ echo "# BlueToolFixup patterns in bluetoothd (legacy > 0 on 15.4+ = code changed that should not be; xps-wl1)"
  /usr/bin/perl -e 'local $/; open(F,"<",$ARGV[0]) or exit 0; binmode F; $d=<F>;
    %p=(legacy=>"\x81\xF9\xCF\x07\x00\x00\x72", v13_3=>"\x81\xF9\x9E\x0F\x00\x00\x77\x1A", v15_4=>"\x81\xF9\x6F\x17\x00\x00\x77\x30");
    for $k (sort keys %p){ $n=()=$d=~/\Q$p{$k}\E/g; print "bluetoothd pattern $k: $n\n" }' /usr/sbin/bluetoothd 2>&1
  echo "# Wi-Fi / Bluetooth drivers loaded"
  grep -i -E 'itlwm|Forbidden|Bluetooth|BTLEAdv|BlueTool' kexts-all.txt
  echo "# driver state"
  tmo 30 ioreg -l -w0 2>/dev/null | grep -E '"(ItlwmAWDL[A-Za-z]*|ITLAWDLCoex[A-Za-z]*|BTLEAdv[A-Za-z]*|BlueTool[A-Za-z]*)" =' | cmask | sort -u | head -n 60
  nvram 7C436110-AB2A-4BBB-A880-FE41995C9F82:xps-devices 2>/dev/null
} > bluetooth-patterns.txt 2>&1
# wifilink1 (Wi-Fi thread, 22 Dec): link facts, only the fields named here, so no network, device or MAC names
{ echo "== Wi-Fi link"
  tmo 60 system_profiler SPAirPortDataType 2>/dev/null | /usr/bin/perl -ne 'last if /Other Local Wi-Fi/; next if /:\s*$/ && !/^\s*Current Network Information:\s*$/; print if /^\s*(Card Type|Firmware Version|Locale|Country Code|Supported PHY Modes|Supported Channels|Wake On Wireless|AirDrop|Auto Unlock|Status|PHY Mode|Channel|Network Type|Security|Signal \/ Noise|Transmit Rate|MCS Index|Current Network Information):/'
  echo "== Bluetooth controller"
  tmo 60 system_profiler SPBluetoothDataType 2>/dev/null | /usr/bin/perl -ne 'last if /^\s*(Not )?Connected:/; print if /^\s*(State|Chipset|Discoverable|Firmware Version|Product ID|Supported services|Transport|Vendor ID):/'
  echo "== driver lines, first 3 minutes after start-up"
  [ -n "${CC_BOOT:-}" ] && tmo 120 log show --style compact --start "$(date -r "$CC_BOOT" '+%Y-%m-%d %H:%M:%S')" --end "$(date -r "$((CC_BOOT + 180))" '+%Y-%m-%d %H:%M:%S')" \
    --predicate 'process == "kernel" AND (sender CONTAINS[c] "itlwm" OR eventMessage CONTAINS[c] "itlwm" OR eventMessage CONTAINS "Experimental HE")' 2>/dev/null \
    | grep -iE 'HE enabled|firmware|ucode|hw rev|assert|error|fail|timeout|build ?check' | grep -viE 'ssid|\] mode=|([0-9a-f]{1,2}:){5}[0-9a-f]{1,2}|([0-9a-f]{2}-){5}[0-9a-f]{2}|(^|[^0-9a-f])[0-9a-f]{12}([^0-9a-f]|$)' | head -n 80
} > wifi-link.txt 2>&1
{ echo "== Bluetooth fix (BTLEAdvFixup, numbers only)"
  ioreg -l -w0 -d 1 2>/dev/null | grep -E '"BTLEAdv(KernelListed|OsVersionFound|PagePatching|PatchedPages|IdleMs)" = ([0-9]+|Yes|No)$' || echo "(it left no values)"
} >> wifi-link.txt 2>&1
grep -v -E 'com\.apple\.' kexts-all.txt > kexts-third-party.txt
step "SD card reader details"
{ echo "== reader nub and everything under it"
  ioreg -lw0 -r -c IOPCIDevice 2>/dev/null | perl -0777 -ne 'for (split /(?=\+-o )/) { print if /"vendor-id" = <ec100000>/ && /"device-id" = <5a520000>/ }'
  echo "== driver subtree"; ioreg -lw0 -r -c RealtekPCICardReaderController 2>/dev/null | head -n 400
  echo "== XPSSMC"; ioreg -lw0 -r -c XPSSMC 2>/dev/null
  echo "== System Information"; tmo 240 system_profiler SPCardReaderDataType 2>&1
  echo "== disks"; diskutil list 2>&1 ; } > sd-reader.txt
step "Thunderbolt and USB-C details"
mkdir -p thunderbolt
{ echo "== XPSSMC Thunderbolt state"; ioreg -lw0 -r -c XPSSMC 2>/dev/null | grep -E '"tb-|command-result|xpssmc-version'
  echo "== RP15, Alpine Ridge (8086:1576), NHI (1575), Type-C xHCI (15b5)"
  ioreg -lw0 -r -c IOPCIDevice 2>/dev/null | perl -0777 -ne 'for (split /(?=\+-o )/) { print if /"vendor-id" = <86800000>/ && /"device-id" = <(1ea10000|76150000|75150000|b5150000)>/ }'
  echo "== Thunderbolt services"; ioreg -lw0 -r -c IOThunderboltController 2>/dev/null | head -n 300
  # 2.8.0 (stage 4): Apple's NHI driver stack and what it matches
  echo "== Apple Thunderbolt driver classes"
  for c in AppleThunderboltHAL AppleThunderboltNHI IOThunderboltSwitch IOThunderboltPort; do
	echo "-- $c"; ioreg -lw0 -r -c "$c" 2>/dev/null | head -n 120; done
  echo "== AppleThunderboltNHI personalities"
  for k in AppleThunderboltNHI IOThunderboltFamily; do f=/System/Library/Extensions/$k.kext/Contents/Info.plist
	[ -f "$f" ] && { echo "-- $k $(defaults read "${f%.plist}" CFBundleVersion 2>/dev/null)"; plutil -p "$f" 2>/dev/null | grep -E '"(IOClass|IOPCIMatch|IOPCIPrimaryMatch|IOPCIClassMatch|IOProbeScore|IOMatchCategory|IOProviderClass|IONameMatch)"' | head -n 60; }; done
  echo "== Type-C USB controller"; ioreg -lw0 -r -c AppleUSBXHCIPCI 2>/dev/null | head -n 200 ; } > thunderbolt/ioreg-tb.txt 2>&1
tmo 240 system_profiler SPThunderboltDataType SPUSBDataType > thunderbolt/system-profiler.txt 2>&1
step "power and sleep settings"
( tmo 150 pmset -g log > "$LG/pmset" 2>/dev/null; echo $? > "$LG/pmset.rc" ) & CC_JOBS="${CC_JOBS:-} $!"   # cp10t: side by side with the helpers below (was 150 s on its own)
# cp15 (bundle -160242): the searches start here too, before the helpers (they waited 2 min for them, then ran 7 min)
# cp10t (XPS logs thread, bundle -221754: the run still took 32 min and the sections ended ~240 s apart: each
# side-by-side search read the whole boot's log, so they queued on logd): on 10.15+ ONE search per time window (this
# boot, 3 h, 2 days) in ndjson, split by lgsplit into the same per-section files (same filters, compact-style lines,
# same .rc for lgnote). Older systems keep the separate searches.
LGSPLIT='
my ($dir, $in, @n) = @ARGV; my %fh;
for my $k (@n) { open($fh{$k}, ">", "$dir/$k") or die; }      # cp10z (N1): bytes in, bytes out; only \u escapes become UTF-8
my %esc = (n => "\n", t => "\t", r => "", b => "", f => "");
sub u8 { my $c = shift; $c = 0xFFFD if $c >= 0xD800 && $c < 0xE000; my $s = chr($c); utf8::encode($s); return $s; }
sub fld { my ($l, $k) = @_; return "" unless $l =~ /"\Q$k\E":"((?:[^"\\]|\\.)*)"/; my $v = $1;
	$v =~ s/\\u([dD][89abAB][0-9a-fA-F]{2})\\u([dD][c-fC-F][0-9a-fA-F]{2})|\\u([0-9a-fA-F]{4})|\\(.)/defined $1 ? u8(0x10000 + ((hex($1) - 0xD800) << 10) + hex($2) - 0xDC00) : defined $3 ? u8(hex($3)) : (exists $esc{$4} ? $esc{$4} : $4)/ge; $v =~ tr/\0//d; return $v; }
sub num { my ($l, $k) = @_; return $l =~ /"\Q$k\E":([0-9]+)/ ? $1 : 0; }
my %ty = (Default => "Df", Info => "I ", Debug => "Db", Error => "E ", Fault => "F ");
open(my $f, "<", $in) or exit 1;
while (my $l = <$f>) {
	next unless $l =~ /"eventType":"logEvent"/;
	next if index($l, "set Datapath Open") >= 0;      # cp18d: one kernel line for each AirDrop window, a third of all kernel lines
	my $m = fld($l, "eventMessage"); my $p = fld($l, "processImagePath"); $p =~ s{.*/}{};
	my $sp = fld($l, "senderImagePath"); my $sn = $sp; $sn =~ s{.*/}{}; my $ss = fld($l, "subsystem");
	my $ts = substr(fld($l, "timestamp"), 0, 23); next if $ENV{LGU} && ($ts lt $ENV{LGF} || $ts ge $ENV{LGU}); my $t = $ty{fld($l, "messageType")} || "Df";
	my $o = sprintf("%s %s %s[%d:%x] (%s) %s\n", $ts, $t, $p, num($l, "processID"), num($l, "threadID"), $sn, $m);
	my %w = (
		kboot => !!($p eq "kernel"),
		rtsx => !!(($sp =~ /RealtekCardReader|XPSSMC/i || $m =~ /RTSX|XPSSMC/)),
		tb => !!(($sp =~ /Thunderbolt/i || $ss =~ /thunderbolt/i)),
		wsd => !!(($ss eq "com.apple.CoreDisplay" || $ss eq "com.apple.SkyLight" || ($p eq "WindowServer" && $m =~ /display|reconfig|mode/i))),
		wg => !!($sn eq "WhateverGreen"),
		pwr => !!(($p eq "powerd" && ($m =~ /Wake|Sleep|Standby/ || $m =~ /hibernat/i))),
		flk => !!($m =~ /flicker mark/),
		csp => !!(($p eq "corespotlightd" || $ss eq "com.apple.corespotlight")),
		pane => !!(($p =~ /legacyLoader/ || $p eq "System Settings" || $m =~ /XPSSMC\.prefPane/)),
		prl => !!(($p =~ /^prl/ || $p =~ /parallels/i || ($sn eq "IOUSBHostFamily" && $m =~ /captur|exclusive|userclient|user client/i))),
		usbc => !!(($ss eq "com.apple.usb" || $sn eq "IOUSBHostFamily")),
		tcc => !!(($ss eq "com.apple.TCC" && $m =~ /parallels|prl_/i)),
		auth => !!((($p eq "ioserviceauthorized" || $p eq "IOServiceAuthorizeAgent" || $ss =~ /ioserviceauthoriz/i || ($p =~ /^prl/ && $m =~ /authoriz/i)) && $p ne "launchd")),
		mus => !!($p =~ /^(Music|AirPlayXPCHelper|coreaudiod|audiomxd|fairplayd|fairplaydeviceidentityd|itunescloudd|AMPLibraryAgent|mediaplaybackd)$/ && ($t =~ /^[EF]/ || $ss =~ /coreaudio|coremedia|music|com\.apple\.amp/i || "$sn $m" =~ /AppleGVA|AppleIntel[A-Za-z0-9]*(VADriver|VAME)/)),
		pwr2 => !!(($p eq "powerd" && ($m =~ /Wake|Sleep|Standby/ || $m =~ /hibernat/i))),
		shut => !!($m =~ /Previous shutdown cause/),
		hibk => !!(($p eq "kernel" && ($m =~ /hibernat|safe sleep/i || $m =~ /IOHibernate|HBFX|sleep params|sleep factors|sleep policy/))));
	for my $k (@n) { if ($w{$k}) { my $x = $o; $x =~ s/^([^(]*\([^)]*\)) /$1 [$ss] / if $k eq "mus"; print { $fh{$k} } $x or die; } }
}
for my $k (@n) { close($fh{$k}) or die; }      # cp10z (N4): a full disk is a failure'
# cp16: on battery the searches are shorter (a run took the laptop from 26 % to 11 %); each search notes its time in collector.txt
LGT=300; LGH=3h; LGD=12h; LGB=""      # cp24a: a day never finished in 5 minutes (25 Dec, charger)
if pmset -g batt 2>/dev/null | grep -q "Battery Power"; then LGT=120; LGH=1h; LGD=6h; LGB=1
	echo "on battery: shorter log searches (1 h instead of 3, 6 h instead of 12, 4 min each)" >> collector.txt; [ -n "$GUI" ] || echo "On battery: the log searches are shorter. Connect the charger for the full ones."; fi
# cp32a (bundle 065552: with cloudd on a full core the three searches read the same hours three times, each ran out of time and 21 files were cut
# short; the run took 32 min). Measured on macOS 27.4: every clause of a filter costs time on every line, so a list of names in one MATCHES takes half
# as long as the same names with OR. So now ONE pass in slices, the newest first, then the 10 minutes after the start-up, then back to the oldest line any section wants;
# the short filters below let too much through and LGSPLIT picks by the exact rules. Slices grow and shrink with the speed measured. One budget for
# all; when it is gone the files say from when on they are complete, and nothing newer is ever missing.
LGU1='process MATCHES "kernel|WindowServer|powerd|corespotlightd|XPSSMC.*|[Tt]hunderbolt.*" OR subsystem IN {"com.apple.CoreDisplay", "com.apple.SkyLight", "com.apple.corespotlight"} OR (process == "launchd" AND subsystem CONTAINS[c] "thunderbolt") OR (process MATCHES "tccd|amfid|launchd|loginwindow|backgroundtaskmanagementd|runningboardd|kernelmanagerd|ControlCenter|diagnostics_agent" AND (eventMessage CONTAINS "XPSSMC" OR eventMessage CONTAINS "RTSX"))'
LGU3="$LGU1"' OR process MATCHES "System Settings|legacyLoader.*|prl.*|[Pp]arallels.*|com[.]parallels.*|ioserviceauthorized|IOServiceAuthorizeAgent|Music|AirPlayXPCHelper|coreaudiod|audiomxd|fairplayd|fairplaydeviceidentityd|itunescloudd|AMPLibraryAgent|mediaplaybackd" OR subsystem == "com.apple.usb" OR (process == "tccd" AND (eventMessage CONTAINS[c] "parallels" OR eventMessage CONTAINS[c] "prl_"))'
LGU12='process == "powerd" OR (process == "kernel" AND eventMessage MATCHES[c] "(?s).*(hibernat|HBFX|safe sleep|sleep params|sleep factors|sleep policy|Previous shutdown cause).*")'
lgd() { date -r "$1" '+%Y-%m-%d %H:%M:%S'; }
# lgsl <from> <to>: one slice into $LG/s/<from>/; 0 = whole, 124 = out of time (then only with LGPART=1 kept), 1 = no time left
lgsl() { local p=$LGU1 t b r d="$LG/s/$1"; if [ "$2" -gt $T3 ]; then p=$LGU3; elif [ "$2" -le $TB ]; then p=$LGU12; fi
	b=$(date +%s); t=$((LGEND - b)); [ $t -ge 10 ] || return 1; [ $t -le 100 ] || t=100
	tmo $t log show --style ndjson --start "$(lgd "$1")" --end "$(lgd "$2")" --predicate "$p" < /dev/null > "$LG/s.nd" 2>/dev/null; r=$?; LGC=$(($(date +%s) - b))
	echo "log search $(date -r "$1" '+%d %b %H:%M:%S') to $(date -r "$2" '+%H:%M:%S'): $LGC s, result $r" >> "$O/collector.txt"
	case $r in 0) ;; 124|137|143) r=124; [ -n "$LGPART" ] || return 124 ;; esac
	mkdir -p "$d"; LGF=$(lgd "$1") LGU=$(lgd "$2") /usr/bin/perl -e "$LGSPLIT" "$d" "$LG/s.nd" $LGN 2>/dev/null || { r=125; : > "$LG/s.bad"; }; rm -f "$LG/s.nd"; LGC=$(($(date +%s) - b))
	[ $r = 0 ] || echo "(lines are missing between $(lgd "$1") and $(lgd "$2"): the log search ran out of time there or failed, result $r)" > "$d/gap"; return $r; }
# cp43a (bundle 204257): with Troubleshoot the search of the first 10 minutes ran out of time after 3, and a sleep in the other 7 would have been lost.
# So the rest, from the last line on, gets a search of its own
lgrest() { local d="$LG/s/$1" l a f; l=$(LC_ALL=C sed -n 's/^\(20[0-9][0-9]-[0-9-]* [0-9:]\{8\}\).*/\1/p' "$d/kboot" 2>/dev/null | tail -n 1); [ -n "$l" ] || return 0
	a=$(date -j -f '%Y-%m-%d %H:%M:%S' "$l" +%s 2>/dev/null) || return 0; [ $a -gt $(($1 + 30)) ] && [ $a -lt $(($2 - 10)) ] || return 0
	for f in "$d"/*; do [ "$f" != "$d/gap" ] || continue; LC_ALL=C awk -v l="$l" '/^20[0-9][0-9]-/ { x = (substr($0, 1, 19) >= l) } !x' "$f" > "$LG/s.r" && mv -f "$LG/s.r" "$f"; done
	echo "(lines are missing between $l and $(lgd "$2"): the log search ran out of time there or failed, result 124)" > "$d/gap"
	lgsl $a "$2"; case $? in 0|124|125) rm -f "$d/gap" ;; esac; }
lgall() { local now to fr lo st=300 r k w d T3 TB LGC=0 LGPART="" LGN="kboot rtsx tb wsd wg pwr flk csp pane prl usbc tcc auth mus pwr2 shut hibk" up="" miss=""
	now=$(($(date +%s) + 1)); T3=$((now - 3600 * ${LGH%h})); TB=$((CC_BOOT - 10)); [ "$CC_BOOT" -gt 0 ] || TB=$((now - 86400)); lo=$((now - 3600 * ${LGD%h})); [ $TB -ge $lo ] || lo=$TB
	LGEND=$((now + (LGT * 2))); mkdir -p "$LG/s"; to=$now
	while [ $to -gt $lo ]; do
		if [ -z "$up" ] && [ $to -lt $now ]; then up=$((TB + 600)); if [ $up -ge $to ]; then up=0; else LGPART=1; lgsl $TB $up; r=$?; case $r in 1) break ;; 124) lgrest $TB $up ;; esac; fi; fi
		[ "${up:-0}" = 0 ] || [ $to != "$up" ] || { to=$TB; [ $to -gt $lo ] || break; }
		fr=$((to - st)); for k in $lo $TB $T3 ${up:-0}; do [ $fr -ge $k ] || [ $to -le $k ] || fr=$k; done; [ $fr -lt $to ] || break
		for k in $lo $TB; do [ $fr -le $k ] || [ $((fr - k)) -gt 120 ] || fr=$k; done      # cp34b (bundle 151030): the first 32 s of the start were left over, and the time was gone
		LGPART=""; [ $((to - fr)) -gt 420 ] || LGPART=1; lgsl $fr $to; r=$?
		case $r in 1) break ;; 124) if [ -z "$LGPART" ]; then st=$(((to - fr) / 3)); [ $st -ge 300 ] || st=300; continue; fi ;; esac
		if [ $LGC -lt 15 ]; then st=$((st * 3)); elif [ $LGC -gt 45 ]; then st=$((st / 2)); fi; [ $st -ge 300 ] || st=300; [ $st -le 14400 ] || st=14400; to=$fr
		[ $to -gt $T3 ] || : > "$LG/boot.end"; done
	[ "${up:-0}" = 0 ] || [ $to != "$up" ] || to=$TB
	for k in $LGN; do case $k in pane|prl|usbc|tcc|auth|mus) w=$T3 ;; pwr2|shut|hibk) w=$((now - 3600 * ${LGD%h})) ;; *) w=$TB ;; esac; : > "$LG/$k"
		if [ $to -gt $w ]; then miss="this file goes back to $(date -r "$to" '+%d %b %H:%M:%S')"; [ "${up:-0}" = 0 ] || [ ! -d "$LG/s/$TB" ] || [ $w != $TB ] || miss="$miss, and has the 10 minutes after the start"; echo "$miss" > "$LG/$k.cov"; fi
		for d in $(ls "$LG/s" | sort -n); do r=$d; d="$LG/s/$d"; [ ! -f "$d/gap" ] || [ $r -lt $w ] || cat "$d/gap"
			LC_ALL=C awk -v f="$(lgd $w)" '/^20[0-9][0-9]-/ { k = (substr($0, 1, 19) >= f) } k' "$d/$k" 2>/dev/null; rm -f "$d/$k"; done >> "$LG/$k"
		r=0; [ ! -f "$LG/$k.cov" ] || r=124; [ ! -f "$LG/s.bad" ] || r=125; echo $r > "$LG/$k.rc"; done
	: > "$LG/boot.end"; }
if [ "$CC_DARWIN" -ge 19 ] && [ -x /usr/bin/perl ]; then LGW=1
	lgall & CC_JOBS="${CC_JOBS:-} $!"
	LGAFTER=boot
else
	lgo kboot --last boot --style compact --predicate 'process == "kernel"'
	lgo rtsx --last boot --style compact --predicate 'senderImagePath CONTAINS[c] "RealtekCardReader" OR senderImagePath CONTAINS[c] "XPSSMC" OR eventMessage CONTAINS "RTSX" OR eventMessage CONTAINS "XPSSMC"'
	lgo tb --last boot --style compact --predicate 'senderImagePath CONTAINS[c] "Thunderbolt" OR subsystem CONTAINS[c] "thunderbolt"'
	lgo wsd --last boot --style compact --predicate 'subsystem == "com.apple.CoreDisplay" OR subsystem == "com.apple.SkyLight" OR (process == "WindowServer" AND (eventMessage CONTAINS[c] "display" OR eventMessage CONTAINS[c] "reconfig" OR eventMessage CONTAINS[c] "mode"))'
	lgo wg --last boot --style compact --predicate 'sender == "WhateverGreen"'
	lgo pane --last 3h --style compact --predicate 'process CONTAINS "legacyLoader" OR process == "System Settings" OR eventMessage CONTAINS "XPSSMC.prefPane"'
	lgo prl --last 3h --style compact --predicate 'process BEGINSWITH "prl" OR process CONTAINS[c] "parallels" OR (sender == "IOUSBHostFamily" AND (eventMessage CONTAINS[c] "captur" OR eventMessage CONTAINS[c] "exclusive" OR eventMessage CONTAINS[c] "userclient" OR eventMessage CONTAINS[c] "user client"))'
	lgo usbc --last 3h --style compact --predicate 'subsystem == "com.apple.usb" OR sender == "IOUSBHostFamily"'
	lgo tcc --last 3h --style compact --predicate 'subsystem == "com.apple.TCC" AND (eventMessage CONTAINS[c] "parallels" OR eventMessage CONTAINS[c] "prl_")'
	lgo auth --last 3h --style compact --predicate '(process == "ioserviceauthorized" OR process == "IOServiceAuthorizeAgent" OR subsystem CONTAINS[c] "ioserviceauthoriz" OR (process BEGINSWITH "prl" AND eventMessage CONTAINS[c] "authoriz")) AND process != "launchd"'
	lgo mus --last 3h --style compact --predicate '(process == "Music" OR process == "AirPlayXPCHelper" OR process == "coreaudiod" OR process == "audiomxd" OR process == "fairplayd" OR process == "fairplaydeviceidentityd" OR process == "itunescloudd" OR process == "AMPLibraryAgent" OR process == "mediaplaybackd") AND (messageType == error OR messageType == fault OR subsystem CONTAINS[c] "coreaudio" OR subsystem CONTAINS[c] "coremedia" OR subsystem CONTAINS[c] "music" OR subsystem BEGINSWITH "com.apple.amp" OR sender CONTAINS "AppleGVA" OR (sender BEGINSWITH "AppleIntel" AND (sender ENDSWITH "VADriver" OR sender ENDSWITH "VAME")) OR eventMessage CONTAINS "AppleGVA" OR (eventMessage CONTAINS "AppleIntel" AND (eventMessage CONTAINS "VADriver" OR eventMessage CONTAINS "VAME")))'
	lgo pwr --last boot --style compact --predicate 'process == "powerd" AND (eventMessage CONTAINS "Wake" OR eventMessage CONTAINS "Sleep" OR eventMessage CONTAINS[c] "hibernat" OR eventMessage CONTAINS "Standby")'
	lgo flk --last boot --style compact --predicate 'eventMessage CONTAINS "flicker mark"'
	lgo pwr2 --last 1d --style compact --predicate 'process == "powerd" AND (eventMessage CONTAINS[c] "hibernat" OR eventMessage CONTAINS "Standby" OR eventMessage CONTAINS "Sleep" OR eventMessage CONTAINS "Wake")'
	lgo csp --last boot --style compact --predicate 'process == "corespotlightd" OR subsystem == "com.apple.corespotlight"'
	lgo shut --last 1d --style compact --predicate 'eventMessage CONTAINS "Previous shutdown cause"'
fi
# fr2 (31 Dec, display thread): how smooth the screen was, from WindowServer's own frame records (read from SkyLight 25G429, seen on the XPS 31 Dec).
# Apple keeps a record (tracing.stalls) of every frame that took longer than (buffer_count + 1/2) refreshes from its start to the screen, for days;
# all other frames are only in memory. A frame is due at the later of "one refresh after the frame before" and "buffer_count refreshes after its own
# start"; only what comes after that is lost time, so a quiet screen or a 30 fps video never counts. Times are ns since the start-up, sleep included.

if [ -n "${LGW:-}" ]; then      # cp34b: this start by itself, up to the run, so its own tests don't count and a search that runs out of time only misses older starts
	FRQ='subsystem == "com.apple.SkyLight" AND category == "tracing.stalls" AND NOT eventMessage CONTAINS "earliest_mct=0 "'; a=$((RUN0 - 43200)); b=$CC_BOOT; [ "$b" -gt 0 ] || b=$a; [ "$a" -ge "$b" ] || a=$b
	lgo frstall --start "$(lgd $a)" --end "$(lgd $RUN0)" --signpost --style compact --predicate "$FRQ"
	lgo frold --start "$(lgd $((b - 43200)))" --end "$(lgd $b)" --signpost --style compact --predicate "$FRQ"
	[ -n "$LGB" ] || lgo frolder --start "$(lgd $((b - 172800)))" --end "$(lgd $((b - 43200)))" --signpost --style compact --predicate "$FRQ"
	LGA=$LGAFTER; LGAFTER=""
	lgo cont --info --start "$(date -r $((RUN0 - 900)) '+%Y-%m-%d %H:%M:%S')" --style compact --predicate 'process MATCHES "UniversalControl|rapportd|sharingd|wifip2pd|useractivityd|SidecarRelay|SidecarDisplayAgent|avconferenced|AirPlayXPCHelper|ControlCenter" OR subsystem IN {"com.apple.universalcontrol", "com.apple.rapport", "com.apple.sidecar", "com.apple.useractivity"}'      # cp33a: continuity.txt
	LGAFTER=$LGA
fi
pbt=$(sysctl -n kern.boottime 2>/dev/null | sed -n 's/^{ sec = \([0-9][0-9]*\),.*/\1/p')
# cp18b: pend = when the session before this start last wrote its log (newest log file older than this start); the search goes back from there
pend=""; if [ -n "$pbt" ]; then pend=$pbt; for f in $(ls -t /var/db/diagnostics/Persist/*.tracev3 2>/dev/null | head -n 60); do
	m=$(stat -f %m "$f" 2>/dev/null); case "$m" in ''|*[!0-9]*) continue ;; esac; [ "$m" -lt $((pbt - 5)) ] && { pend=$m; break; }; done
	pst=$((pbt - 3600)); [ $((pend - 2400)) -ge "$pst" ] || pst=$((pend - 2400)); fi
[ -n "$pbt" ] && lgo prev --style compact --start "$(date -r $pst '+%Y-%m-%d %H:%M:%S')" --end "$(date -r "$pbt" '+%Y-%m-%d %H:%M:%S')" --predicate 'process == "kernel" OR process == "WindowServer" OR process == "powerd" OR process == "loginwindow" OR process == "hidd" OR process BEGINSWITH "XPSSMC"'
LTF=$((RUN0 - 3600 * ${LGH%h})); [ "$CC_BOOT" -le "$LTF" ] || LTF=$CC_BOOT      # this start only: older ones ran without the fix
lgo ltx --start "$(lgd "$LTF")" --style compact --predicate 'process == "MTLCompilerService" OR eventMessage CONTAINS "MTLCompiler" OR eventMessage CONTAINS "illegal string literal" OR ((subsystem == "com.apple.Metal" OR subsystem == "com.apple.MPS" OR sender BEGINSWITH "Metal") AND eventMessage CONTAINS[c] "compil")'      # cp46a: live-text.txt
lgo radio --last $LGH --style compact --predicate "$RADQ"   # cp28a: radio.txt
lgo airdrop --info --last $([ -n "$LGB" ] && echo 1h || echo 2h) --style compact --predicate '(process == "sharingd" AND (category CONTAINS[c] "AirDrop" OR eventMessage CONTAINS[c] "AirDrop")) OR process == "wifip2pd" OR (process == "kernel" AND eventMessage CONTAINS "awdl0" AND (eventMessage CONTAINS "ENABLE" OR eventMessage CONTAINS "Services" OR eventMessage CONTAINS "uncached" OR eventMessage CONTAINS "AirDrop"))'   # cp16: airdrop.txt
cc_limit 120 cc_hibernate; cc_limit 180 cc_newer_kexts "" > kexts-newer-than-system.txt 2>&1; cc_limit 150 cc_vtd; cc_bootsec ""   # cp10d: each under a time limit (17 Dec 10.9.5 runs stopped in this step); cp1/cp3/cp7: hibernate.txt, non-stock kexts, vtd-vtx.txt
cc_limit 300 cc_patchstate; cc_limit 120 cc_nvweb; cc_limit 150 cc_devpicks; cc_limit 180 cc_extra_apps_log; cc_eco & ECO=$!; CC_JOBS="${CC_JOBS:-} $ECO"; cd "$O" || fail "cannot open $O"   # cp10e: back in the bundle whatever a helper did; cp10: + installers/install-extra-apps.log; cp9: root-patches/ (legacypatch read-only verbs, SIP, snapshots, KDKs), nvidia-webdriver.txt, devices.txt (card picks vs cards found)
# cp10f: pmset -g log reads oldest first, so a stop at 40 s lost the newest days (17 Dec run ended at 16 Dec 21:15): 150 s,
# and this boot's sleeps / wakes from powerd's own log lines and the kernel's last sleep / wake times as well
[ -n "$GUI" ] && echo "@@STEP $S/$STOT the system log (can take some minutes)" || echo "Reading the system log (can take some minutes)..."; echo "waiting for the log searches ($(date +%H:%M:%S))" >> collector.txt
lgcat pmset | LC_ALL=C grep -v -E '^[-0-9: +]+ Assertions ' > .pmsetlog; [ "$(cat "$LG/pmset.rc" 2>/dev/null)" = 0 ] || echo "(pmset -g log stopped after 150 s: the newest entries are missing here; this boot's are under powerd below)" >> .pmsetlog
# xps-hib1: hibernation evidence - XPSSMC's hand-off, NVRAM hibernate keys (names and sizes only, never the key),
# the policy daemon's log, FileVault (it needs the SMC key too), the image file and every hibernate line of 2 days
{ echo "== XPSSMC"; ioreg -r -c XPSSMC -l -w0 2>/dev/null | grep -E '"(hibernate-key|last-sleep-policy|last-wake-type|wake-count|xpssmc-version)"' \
	| sed -E 's/("hibernate-key" = )<[^>]*>/\1<data, not copied>/'   # cp10h: 1.4.12 publishes a status string; never key bytes
  echo "== NVRAM xpssmc sleep / wake / hibernate (names and values, key bytes never)"; nvram -p 2>/dev/null | grep -i -E 'xpssmc.*(sleep|wake|hib)' | grep -v -i -E 'key' | LC_ALL=C cut -c1-300
  echo "== NVRAM hibernate variables (name: bytes)"
  for v in boot-image boot-image-key boot-signature IOHibernateRTCVariables boot-switch-vars E09B9297-7928-4440-9AAB-D1F8536FBF0A:hbfx-ahbm; do
	r=$(nvram "$v" 2>/dev/null | wc -c | tr -d ' ')
	[ "${r:-0}" -gt 0 ] && echo "  $v: present ($r characters as nvram prints it)" || echo "  $v: none"
  done
  echo "== FileVault"; fdesetup status 2>&1
  echo "== image"; ls -l /var/vm/sleepimage 2>&1
  echo "== daemon"; launchctl print system/org.xpssmc.hibernate-policy 2>/dev/null | grep -E 'state|pid|last exit' || echo "  not loaded"
  tail -n 80 /Library/Logs/XPSSMC/hibernate-policy.log 2>/dev/null || sudo -n tail -n 80 /Library/Logs/XPSSMC/hibernate-policy.log 2>&1   # cj4
  echo "== pmset log (newest 200 of what pmset printed; it prints oldest first, so a stopped read misses the newest: powerd's own lines of the last day are at the end of this file)"
  grep -i -E 'hibernat|standby|Sleep Service|Wake from|Entering Sleep|Failure|stopped after' .pmsetlog | tail -n 200
  echo "== kernel (last day)"
  if [ -f "$LG/hibk.rc" ] || [ -n "${LGW:-}" ]; then lgcat hibk > .hiblog; lgnote hibk .hiblog; grep -v -E 'fileproviderd|SF_DATALESS|purgeab' .hiblog | tail -n 300; rm -f .hiblog   # cp10t: from the 2-day search
  else tmo 90 log show --last 2d --style compact --predicate 'process == "kernel" AND (eventMessage CONTAINS[c] "hibernat" OR eventMessage CONTAINS "IOHibernate" OR eventMessage CONTAINS "HBFX" OR eventMessage CONTAINS[c] "safe sleep" OR eventMessage CONTAINS "sleep params" OR eventMessage CONTAINS "sleep factors" OR eventMessage CONTAINS "sleep policy")' > .hiblog 2>/dev/null \
	|| echo "(the 2-day search stopped after 90 s: what it found so far is above)" >> .hiblog; grep -v -E 'fileproviderd|SF_DATALESS|purgeab' .hiblog | tail -n 300; rm -f .hiblog   # cp10h: no fileproviderd noise
  fi
} >> hibernate.txt 2>&1      # cp10w: added to the shared part (it was overwritten here)
# 2.8.1: per power source (the hibernation policy), the hibernation image and every hibernate / standby line
{ pmset -g; echo "== pmset -g custom"; pmset -g custom; ls -l /var/vm/sleepimage 2>&1; pmset -g assertions
  grep -E 'Sleep|Wake|DarkWake|Failure|Hibernat|Standby|Sleep Service|stopped after' .pmsetlog | tail -n 160
  echo "== last sleep / wake (kernel)"; sysctl kern.sleeptime kern.waketime 2>&1; } > power.txt 2>&1
awk -v c="$(date -v-24H '+%Y-%m-%d %H:%M:%S')" 'substr($0, 1, 19) >= c && /Sleep|Wake|DarkWake/ && !/Sleep\/Wakes since/' .pmsetlog > .pmset24 2>/dev/null   # cp10h: prev-boot.txt
# cp10t (bundle -221754: only the "Sleep/Wakes since boot" summary lines: pmset -g log reads oldest first and was cut
# before the last day): when it was cut or has none, powerd's own lines of the last 24 h stand in
if [ ! -s .pmset24 ] || [ "$(cat "$LG/pmset.rc" 2>/dev/null)" != 0 ]; then
	{ echo "(pmset -g log did not reach the last 24 h; powerd's own sleep / wake lines instead)"
	  lgcat pwr2 | awk -v c="$(date -v-24H '+%Y-%m-%d %H:%M:%S')" '/^[0-9][0-9][0-9][0-9]-/ { k = (substr($0, 1, 19) >= c) } k' | grep -v -E 'fileproviderd|SF_DATALESS|purgeab' | tail -n 400; } >> .pmset24
fi
rm -f .pmsetlog
step "startup messages (a minute or two)"
lgcat kboot 2>/dev/null | LC_ALL=C awk '/decmpfs_read_compressed.* err 45$/ { if (++n > 3) next } { print } END { if (n > 3) print "(" n - 3 " more lines \"decmpfs_read_compressed ... err 45\" left out, see damaged-files.txt)" }' > kernel-boot.txt; lgnote kboot kernel-boot.txt
# cp17d (WindowServer waits about 10 s at the start while kernelmanagerd loads drivers): both in the first 60 s after the kernel started
if [ -n "$CC_BOOT" ]; then
	tmo 60 log show --start "$(date -r $((CC_BOOT - 2)) '+%Y-%m-%d %H:%M:%S')" --end "$(date -r $((CC_BOOT + 60)) '+%Y-%m-%d %H:%M:%S')" --info --style compact --predicate 'process == "kernelmanagerd" OR process == "kextd" OR process == "WindowServer"' < /dev/null > .sd 2>/dev/null; r=$?
	{ echo "# kernel started $(date -r "$CC_BOOT" '+%Y-%m-%d %H:%M:%S'); up to 3000 lines of each"
	  for v in 'kernelmanagerd|kextd' WindowServer; do r2="^[^ ]+ [^ ]+ +[A-Za-z]* +($v)\\["; echo "== $v ($(grep -c -E "$r2" .sd) lines)"; grep -E "$r2" .sd | head -n 3000 | cut -c1-600; done
	  [ $r = 0 ] || echo "(the log search stopped or failed, result $r: this file is cut short)"; } > startup-drivers.txt; rm -f .sd
else echo "(the start time could not be read)" > startup-drivers.txt; fi
grep -i -E 'RTSX|Realtek|IOSDHost|IOSDCard|IOSDBlock|SDXC|XPSSMC|AppleVTD|DMA (fault|mapper)|iommu' kernel-boot.txt > kernel-sd.txt; lgnote kboot kernel-sd.txt
grep -i -E 'Wake reason|wake|sleep|hibernat|ACPI Error|ACPI Exception|execution failed' kernel-boot.txt | tail -n 600 > kernel-sleep.txt; lgnote kboot kernel-sleep.txt
# the card reader driver and XPSSMC by their own image (catches IOLog lines a process filter can miss), and the
# reader's root port RP02 (hot-plug / link events: the 20 Nov card insert dropped the reader off the bus)
lgcat rtsx > rtsx.txt 2>/dev/null; lgnote rtsx rtsx.txt
# cp19c (24 Dec: "BUG in libdispatch client ... handler: 0x..." of the menu app in four starts): the system library that holds
# the handler, while that same app still runs. Only the region's kind, its range and a system path are written.
LC_ALL=C sed -n '/BUG in libdispatch client/s/.*XPSSMCMonitor\[\([0-9][0-9]*\)[]:].*handler: 0x\([0-9a-f][0-9a-f]*\).*/\1 \2/p' rtsx.txt | sort -u | tail -n 3 | while read -r p h; do
	if ! ps -p "$p" -o comm= 2>/dev/null | grep -q '/XPSSMCMonitor$'; then echo "menu app, libdispatch handler 0x$h: the app that logged it (process $p) no longer runs"; continue; fi
	cc_limit 60 vmmap -w "$p" > "$LG/vm" 2>/dev/null
	r=$(LC_ALL=C awk -v h="$h" 'match($0, /[0-9a-f]+-[0-9a-f]+/) { x = substr($0, RSTART, RLENGTH); split(x, a, "-")
		if (length(a[1]) == length(h) && (a[1] "") <= (h "") && (h "") < (a[2] "")) { q = "(not in a system library)"; if (match($0, /\/(System|usr\/lib)\/.*/)) q = substr($0, RSTART); print $1, x, q; exit } }' "$LG/vm")
	echo "menu app, libdispatch handler 0x$h: ${r:-not found ($(grep -c '' "$LG/vm") lines from vmmap)}"; rm -f "$LG/vm"
done >> system.txt
grep -E 'RP02|0x10ec:0x525a' kernel-boot.txt | head -n 400 > pci-rp02.txt; lgnote kboot pci-rp02.txt
grep -i -E 'RP15|Thunderbolt|AppleThunderbolt|NHI|0x8086:0x15(76|75|b5)|TBFP|SXFP|XPSSMC: (Thunderbolt|command|ACPI)|IOPCITunnelCompatible|AppleUSBXHCIPCI|tunnel|AppleUSBHostPort::(enumerate|terminate)|hardwareException|setPowerStateGated|_E42|ACPI (Error|Exception)|hotpInt|now present|IOThunderbolt|ThunderboltHAL|XPSTBProbe|REG_FW_STS|setDevicePowerState|kConfigOpPaused|kConfigOpUnpaused' kernel-boot.txt | grep -v -i 'apfs' | head -n 4000 > thunderbolt/kernel-tb.txt; lgnote kboot thunderbolt/kernel-tb.txt   # tbcol1: apfs lines matched on file names
# 2.8.0: Apple's Thunderbolt stack by its own image (its own log lines are not always "kernel" process lines)
lgcat tb 2>/dev/null | head -n 3000 > thunderbolt/apple-thunderbolt.txt; lgnote tb thunderbolt/apple-thunderbolt.txt
echo "$(grep -c 'hotpInt' kernel-boot.txt) RP02 hot-plug interrupts this boot" >> pci-rp02.txt
# cp16g (build/xps-ssd1): ssd.txt: the SSD's health log (read only, the tool prints no serial number), its driver's settings, and whether APFS cleaned
# the whole SSD at this start, from the lines already in kernel-boot.txt. A helper that isn't root's never runs as root, only as the logged-in user
{ CU=$(stat -f %Su /dev/console 2>/dev/null); SSD=""
  for d in /Library "$(eval echo "~$CU" 2>/dev/null)/Library"; do
	[ -x "$d/PreferencePanes/XPSSMC.prefPane/Contents/Helpers/xps-ssd" ] && { SSD="$d/PreferencePanes/XPSSMC.prefPane/Contents/Helpers/xps-ssd"; break; }; done
  echo "== health"
  if [ -z "$SSD" ]; then echo "(no xps-ssd in the pane)"
  elif [ "$(id -u)" != 0 ]; then tmo 30 "$SSD" 2>&1
  elif [ -n "$CU" ] && [ "$CU" != root ]; then tmo 30 sudo -H -u "$CU" "$SSD" 2>&1
  else echo "(nobody is logged in, so xps-ssd was not run)"; fi
  echo "== macOS"; tmo 60 system_profiler SPNVMeDataType 2>/dev/null | grep -E '^ *(Capacity|TRIM Support|Model|Revision|Link Width|Link Speed|Detachable Drive|S\.M\.A\.R\.T\. status|Partition Map Type): '
  echo "== driver"; tmo 30 ioreg -lw0 -r -c IONVMeController -d 1 2>/dev/null | grep -E '"(apst|quirks|ps-max-latency-us|NVMe Revision Supported|IOPowerManagement|Physical Interconnect[A-Za-z ]*)"'
# ssd2 (24 Dec, XPS collector only): goes inside the ssd.txt block, right after the line `echo "== driver"; ...`. Read only, about 7 s, no serial number.
# ioreg.txt (nvmef-..., Statistics) and system.txt (xpssmc-nvme) have the rest already.
  echo "== SSD driver, its own status (start: 0 good, 1 or 3 not judged yet; off: the reason)"
  tmo 30 ioreg -lw0 -r -c NVMeFix -d 1 2>/dev/null | grep '"Status"' || echo "(no status line: the standard driver, or none)"
  echo "== interrupts and disk use, 5 s"; SDP=""; [ "$(id -u)" = 0 ] || SDP="sudo -n"
  tmo 20 $SDP powermetrics --samplers interrupts,disk -i 5000 -n 1 < /dev/null 2>/dev/null | grep -E '^CPU|Total|IRQ|Vector|read:|write:' | head -n 160 | grep . \
	|| echo "(powermetrics gave no values here: it needs administrator rights)"
  echo "== clean-up at start (SetApfsTrimTimeout and the entry: see opencore/config-on-esp.plist)"
  grep spaceman_scan_free_blocks kernel-boot.txt | cut -c1-230 | head -n 40
} > ssd.txt 2>&1
grep -q spaceman_scan_free_blocks ssd.txt || echo "(no such lines)" >> ssd.txt; lgnote kboot ssd.txt
# 2.8.2 (22:02 log: the boot before had panicked and its log was not collected): the kernel's lines from the 40 minutes
# before this boot - a boot that panicked, froze or lost its wake - Thunderbolt, PCI, sleep / wake and XPSSMC only.
step "messages from before this startup"
# 2.8.3: "{ sec = N, usec = M }" - the first number (2.8.2 took usec's: 1970)
bt=$(sysctl -n kern.boottime 2>/dev/null | sed -n 's/^{ sec = \([0-9][0-9]*\),.*/\1/p')
if [ -n "$bt" ]; then
	from=$(date -r $((${pend:-$bt} - 2400)) '+%Y-%m-%d %H:%M:%S'); to=$(date -r "$bt" '+%Y-%m-%d %H:%M:%S')
	{ echo "== kernel, $from to $to (this boot started $to)"
	  if [ -n "${pbt:-}" ]; then lgcat prev | awk -v f="$from" '/^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:/ { k = (substr($0, 1, 19) >= f) } k' | grep -E '^[0-9-]+ [0-9:.]+ +[A-Za-z]+ +kernel\[' ; else   # cp10t: the 40 minutes are inside the prev search (was its own 240 s search)
	  tmo $([ -n "${LGB:-}" ] && echo 60 || echo 240) log show --style compact --start "$from" --end "$to" --predicate 'process == "kernel"' 2>/dev/null; fi | \
		grep -i -E 'XPSSMC|Thunderbolt|NHI|IOPCI|PCIe:0|0x8086:0x15(76|75|b5)|PMRD|Sleep|Wake|hibernat|panic|AppleUSBXHCIPCI|setDevicePowerState|kConfigOp|terminat' | \
		awk -v e="$to" 'substr($0, 1, 19) <= e' | tail -n 6000 ; } > kernel-before.txt   # cp10f: log show's --end was not applied
	echo "$(wc -l < kernel-before.txt | tr -d ' ') lines in kernel-before.txt"
fi
step "crash reports from the last 3 days"
mkdir -p panics
find /Library/Logs/DiagnosticReports "$HOME/Library/Logs/DiagnosticReports" -name '*.panic' -mtime -3 2>/dev/null | \
	while read -r f; do cp "$f" panics/; done
# 1210h: app crash reports for our tools and the settings pane host (macOS 13+ runs third-party panes in legacyLoader;
# "could not communicate with a helper application" there means the pane crashed), from the person at the screen too
CU=$(stat -f %Su /dev/console 2>/dev/null); CH=$(dscl . -read "/Users/$CU" NFSHomeDirectory 2>/dev/null | awk '{print $2}')
mkdir -p crashes
find /Library/Logs/DiagnosticReports "$HOME/Library/Logs/DiagnosticReports" ${CH:+"$CH/Library/Logs/DiagnosticReports"} \
	\( -name '*.ips' -o -name '*.crash' \) -mtime -3 2>/dev/null | \
	grep -i -E 'legacyLoader|XPSSMC|System Settings|System Preferences|Collect ?Logs|Legacy ?Software|Install XPS|AspireSMC' | \
	while read -r f; do cp "$f" crashes/; done
lgcat pane 2>/dev/null | LC_ALL=C grep -v UIIntelligenceSupport \
	| tail -n 4000 > crashes/pane-host-log.txt; lgnote pane crashes/pane-host-log.txt
cc_limit 150 cc_crashlist   # cp10v: crashes/all-reports.txt, every process, 7 days
# cp16 (Wi-Fi thread, build/xps-bthealth dc05b20d): why bluetoothd stops itself, and what BTLEServer is busy with. Allow-list instead of their
# removal list: a word of a reason stays only when bluetoothd's own text holds it (Apple's wording) or it is in the list here, and numbers up
# to 6 digits; every other word becomes "~". Names of paired devices, this Mac and its users go first. The sample holds function names only.
BT_REASON='use JSON::PP; my ($bin, $list) = @ARGV; open(my $lh, "<", $list) or exit 1; my @f = grep { -f $_ } map { chomp; $_ } <$lh>; my @names = sort { length $b <=> length $a } grep { length > 2 } split /\n/, ($ENV{BT_NAMES} || "");
my %w = map { $_ => 1 } qw(abort aborted assertion failed failure bug in client of libdispatch libsystem crash cause signal code reason watchdog timeout timed out exceeded limit memory
 resource cpu wakeups exit exited terminating terminated uncaught exception stack buffer overflow illegal instruction trap trace breakpoint segmentation fault bus error invalid not is was the a an to by for from on after before with and or
 queue thread lock corruption of free object null pointer daemon service checkin endpoint seconds since last successful total induced crashes);
if (open(my $b, "<", $bin)) { binmode $b; local $/; my $d = <$b>; while ($d =~ /([\x20-\x7e]{8,})/g) { my $r = $1; next unless $r =~ / /; $w{lc $1} = 1 while $r =~ /([A-Za-z_]{2,})/g } }
for my $f (@f) {
	my ($day) = $f =~ m{(\d{4}-\d\d-\d\d-\d{4,6})[^/]*$}; print "report ", $day || "(no date)", "\n";
	open(my $h, "<", $f) or do { print "   not readable\n"; next }; <$h>; my $d = do { local $/; eval { JSON::PP->new->relaxed->decode(<$h>) } };
	ref $d eq "HASH" or do { print "   not readable\n"; next };
	my $t = ref $d->{termination} eq "HASH" ? $d->{termination} : {}; my @r = grep { defined && !ref } map { ref $_ eq "ARRAY" ? @$_ : $_ } $t->{details}, $t->{reasons}, values %{ref $d->{asi} eq "HASH" ? $d->{asi} : {}};
	print "   service started: $1\n" if ($d->{procLaunch} || "") =~ /^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)/;
	for (@r) { utf8::encode($_) if utf8::is_utf8($_); for my $n (@names) { s/\Q$n\E/ ~ /gi }
		my $o = ""; while (/([A-Za-z_]+(?![A-Za-z_0-9\x80-\xff]))|(?<![\w.:-])(-?\d{1,6}|0x[0-9a-fA-F]{1,8})(?![\w:-]|\.\d)|([\w\x80-\xff]+)|([^\w\x80-\xff]+)/g) {
			if (defined $1) { $o .= ($w{lc $1} ? $1 : "~") } elsif (defined $2) { $o .= $2 } elsif (defined $3) { $o .= "~" } else { (my $x = $4) =~ s/[^ -~]+/ /g; $o .= $x } }
		$o =~ s/~(?:[^A-Za-z0-9~]{0,3}~)+/~/g; print "   reason: ", substr($o, 0, 300), "\n"; }
	print "   no reason text\n" unless @r;
}'
{ BT_NAMES=$( { tmo 60 system_profiler SPBluetoothDataType 2>/dev/null | sed -nE 's/^ {10}([^ ].*):$/\1/p'; scutil --get ComputerName; scutil --get LocalHostName; dscl . -list /Users RealName | sed -E 's/^[^ ]+ *//'; dscl . -list /Users | grep -v '^_'; } 2>/dev/null ); export BT_NAMES
  echo "== bluetoothd stops, newest first (~ = a word left out)"
  ls -t /Library/Logs/DiagnosticReports/*bluetoothd*.ips /Library/Logs/DiagnosticReports/Retired/*bluetoothd*.ips 2>/dev/null | head -n 12 > .btr
  if [ ! -s .btr ]; then echo "(no reports, or they need the administrator run)"
  else LC_ALL=C tmo 60 /usr/bin/perl -e "$BT_REASON" /usr/sbin/bluetoothd .btr; fi
  rm -f .btr; unset BT_NAMES
  echo "== BTLEServer, 3 seconds"
  p=$(pgrep -x BTLEServer | head -n 1); if [ -n "$p" ]; then ps -o pid=,etime=,time=,%cpu=,rss= -p "$p"
    tmo 30 sample "$p" 3 -mayDie -file /dev/stdout 2>/dev/null | sed -n '/^Call graph:/,/^Binary Images:/p' | sed -E 's/ \[0x[^]]*\]//g; s/  \(in ([^)]*)\)/ (\1)/' | grep -vE '^Binary Images' | head -n 260
  else echo "not running"; fi
} > bluetooth-services.txt 2>&1
# cp17c (a new SIGBUS below _os_log): the newest 3 bluetoothd crashes, whole crashed thread, its images and vmRegionInfo. Named fields only: the
# "application specific" text and the registers can hold device names, so they stay out (and are said to be there)
BT_FULL='use strict; my $js = eval { require JSON::PP; 1 } or do { print "(no JSON::PP here)\n"; exit };
sub cl { my ($s, $n) = @_; $s = "" if !defined $s || ref $s; utf8::encode($s) if utf8::is_utf8($s); $s =~ s/[\x00-\x1f\x7f]+/ /g; return length($s) > $n ? substr($s, 0, $n) . "..." : $s }
sub pa { my $s = cl($_[0], $_[1]); $s =~ s{(^|[\s"(])(~?/(?!(?:System|usr|Library)/)).*$}{$1(path)}; return $s }
my $k = 0; while (my $f = <STDIN>) { chomp $f; last if $k >= 3; next if -l $f || !-f $f || -s _ > 16777216; open(my $h, "<", $f) or next; local $/; my $t = <$h>; close $h; $/ = "\n";
	my $body = (split(/\n/, $t, 2))[1]; my $j = eval { JSON::PP->new->utf8->decode($body) }; next unless ref $j eq "HASH"; $k++;
	my $x = ref $j->{exception} eq "HASH" ? $j->{exception} : {}; my $m = ref $j->{termination} eq "HASH" ? $j->{termination} : {}; my $o = ref $j->{osVersion} eq "HASH" ? $j->{osVersion} : {};
	print "== ", cl($j->{procName}, 60), "  ", cl($j->{captureTime}, 40), "  launched ", cl($j->{procLaunch}, 40), "  ", cl($o->{train}, 40), " ", cl($o->{build}, 20), "\n";
	print "exception: ", join("  ", map { cl($x->{$_}, 200) } qw(type signal subtype codes)), "\ntermination: ", join("  ", map { cl($m->{$_}, 100) } qw(namespace code indicator)), "\n";
	my $r = $j->{vmRegionInfo}; print "vmRegionInfo:\n", map { "  " . pa($_, 300) . "\n" } split(/\n/, defined $r && !ref $r ? $r : "(none)");
	print "(application specific text present, left out)\n" if $j->{asi};
	my $im = ref $j->{usedImages} eq "ARRAY" ? $j->{usedImages} : []; my %u; my $th = $j->{faultingThread}; my $ts = $j->{threads}; my $q = defined $th && $th =~ /^\d+$/ && ref $ts eq "ARRAY" ? $ts->[$th] : undef;
	for my $z (["crashed thread " . (defined $th ? cl($th, 9) : "?") . (ref $q eq "HASH" && $q->{queue} ? "  queue " . cl($q->{queue}, 120) : ""), ref $q eq "HASH" ? $q->{frames} : undef], ["last exception", $j->{lastExceptionBacktrace}]) {
		next unless ref $z->[1] eq "ARRAY"; print "$z->[0]:\n"; my $n = 0;
		for my $y (@{$z->[1]}) { last if $n >= 128; next unless ref $y eq "HASH"; my $i = $y->{imageIndex}; my $g = defined $i && $i =~ /^\d+$/ && ref $im->[$i] eq "HASH" ? $im->[$i] : {}; $u{$i} = 1 if %$g;
			printf "%3d  %-36s %s%s\n", $n++, cl($g->{name}, 60) || "???", defined $y->{symbol} ? cl($y->{symbol}, 200) . " + " . cl($y->{symbolLocation} || 0, 20) . "  " : "", "(image + " . cl($y->{imageOffset} || 0, 20) . ")" } }
	print "images of these frames (base, size, version, name, path, UUID of the file):\n";
	for my $i (sort { $a <=> $b } keys %u) { my $g = $im->[$i]; printf "  0x%x  %d  %s  %s  %s  %s\n", $g->{base} || 0, $g->{size} || 0, cl($g->{CFBundleVersion}, 40) || "-", cl($g->{name}, 60) || "-", pa($g->{path}, 200), cl($g->{uuid}, 36) }
	print "\n"; }
print "(no bluetoothd crash report could be read)\n" unless $k;'
ls -t /Library/Logs/DiagnosticReports/*bluetoothd*.ips /Library/Logs/DiagnosticReports/Retired/*bluetoothd*.ips 2>/dev/null | head -n 12 > "$LG/btr"   # cp17e: tmo's job reads /dev/null, never a pipe: perl opens the list itself
LC_ALL=C tmo 60 /usr/bin/perl -e 'open(STDIN, "<", shift) or exit 1; '"$BT_FULL" "$LG/btr" > crashes/bluetoothd-newest.txt 2>/dev/null
echo "$(ls crashes | wc -l | tr -d ' ') files in crashes/"
step "driver messages"
[ -z "$GUI" ] && echo "Your administrator password is needed once, to read the driver messages and the EFI partition. Press Return without it to skip those parts."
sudo dmesg > dmesg.txt 2>/dev/null || echo "(dmesg needs the password)" > dmesg.txt
DMB=$(wc -c < dmesg.txt | tr -d ' ')      # cp26a (bundle -142156): 101,000 of 116,000 lines were VirtualSMC's own register debug lines
LC_ALL=C awk '/VirtualSMC +(prov|mmio|vsmc): @ [(]DBG[)] (io result|write access|read access|caus)/ { n++; next } { print } END { if (n) print "(" n " VirtualSMC register debug lines left out)" }' dmesg.txt > .dm 2>/dev/null && [ -s .dm ] && mv -f .dm dmesg.txt
# cp24a: 25 Dec: 130 KB with msgbuf=1048576 in the boot-args: what the kernel really set aside
echo "kern.msgbuf: $(sysctl -n kern.msgbuf 2>&1), asked for: $(sysctl -n kern.bootargs 2>/dev/null | LC_ALL=C grep -o 'msgbuf=[0-9a-fx]*' || echo nothing), dmesg gave $DMB bytes" > dmesg-size.txt
# cp24a: a folder of ours in Shared that its user can't open: owner numbers and rights of the top level, other names hidden
ls -lanO /Users/Shared 2>&1 | LC_ALL=C awk '/^[-a-z]/ && NF > 9 { n = $0; for (i = 1; i < 10; i++) sub(/^ *[^ ]+ +/, "", n); if (n !~ /^([.][.]?|EFI-[A-Za-z0-9 ._+-]*)$/) n = "(name hidden)"; print $1, $2, $3, $4, $5, $6, $7, $8, $9, n; next } /^total/ { print; next } { print "(another line)" }' > shared-folder.txt
# 2.8.1: XPSSMC's Thunderbolt lines (helper, bus tables, Dell's SMI, ACPI trace) are in the message buffer with their
# kernel uptime; the unified log above often lacks them
grep -E 'XPSSMC: (Thunderbolt|ACPI)|AppleThunderbolt|IOThunderbolt|0x8086:0x15(76|75|b5)' dmesg.txt | head -n 6000 > thunderbolt/xpssmc-tb.txt
# tbcol1: after hours of uptime dmesg has rolled past XPSSMC's start lines - then take them from this boot's log
if [ ! -s thunderbolt/xpssmc-tb.txt ]; then
	{ echo '(dmesg had none of these lines; from log show --last boot)'
	  grep -E 'XPSSMC: (Thunderbolt|ACPI)|AppleThunderbolt|IOThunderbolt|0x8086:0x15(76|75|b5)' kernel-boot.txt | head -n 6000; } > thunderbolt/xpssmc-tb.txt
fi
# 2.8.5: the card reader from the message buffer too (the 22:48 rtsx.txt above had no RTSX line at all): the driver,
# XPSSMC's SD lines and IOPCIFamily's RP02 / 10ec:525a lines (payload set, hot-plug, dead child), in uptime order
grep -E 'RTSX|XPSSMC: (SD|command sd)|RP02|0x10ec:0x525a|PXSX' dmesg.txt | grep -v 'Assertion triggered' | head -n 4000 > rtsx-dmesg.txt
step "the device list"
ioreg -lw0 > ioreg.txt 2>&1
# xps-cj1: the headphone jack - helper state and settings, its log, the codec's pins and Realtek registers as they are
# now (--dump reads them through AppleALC), the sound device's properties and what CoreAudio lists
{ CJ="/Library/Application Support/XPSSMC"
  echo "== helper"; launchctl print system/org.xpssmc.combojack 2>/dev/null | grep -E 'state|pid|last exit' || echo "  not loaded"
  echo "== state"; cat "$CJ/combojack.state" 2>&1; echo "== settings"; cat "$CJ/combojack.conf" 2>&1
  echo "== codec now"; [ -x "$CJ/xps-combojack" ] && tmo 20 "$CJ/xps-combojack" --dump 2>&1 || echo "  (helper not installed or stopped after 20 s)"
  echo "== HDEF properties"; ioreg -r -n HDEF -l -w0 2>/dev/null | grep -E '"(layout-id|alc-layout-id|alc-verbs|alc-delay|hda-gfx|AAPL,slot-name)"'
  echo "== AppleALC user client"; ioreg -r -c ALCUserClientProvider -l -w0 2>/dev/null | grep -E 'ReadyForALCVerbs|IOUserClientClass' | head
  echo "== audio devices"; tmo 30 system_profiler SPAudioDataType 2>&1
  echo "== helper log ($(ls -ld /Library/Logs/XPSSMC 2>&1 | cut -c1-10))"   # cj4: the folder was 0700 on the owner's XPS
  relold /Library/Logs/XPSSMC/combojack.log
  tail -n 400 /Library/Logs/XPSSMC/combojack.log 2>/dev/null || sudo -n tail -n 400 /Library/Logs/XPSSMC/combojack.log 2>&1
  tail -n 40 /Library/Logs/XPSSMC/combojack.err 2>/dev/null || sudo -n tail -n 40 /Library/Logs/XPSSMC/combojack.err 2>/dev/null
} > audio-jack.txt 2>&1
# cp11 (XPS sound thread: Music can be silent on earphones): what Music and the sound daemons logged in the last 3 hours.
# cp12 (REVIEW-cp11-music): an allow-list. No message text is copied: each line is rebuilt from closed lists (CoreAudio call and
# HAL class names, built-in devices, error domains and codes, rate / volume / mute, a few status words). A sound clue that is
# missing gets added to a list; the rules are never loosened. The table counts all lines and those with a known part.
MUSF='
my (%c, %k, @l);
my %f = map { $_ => 1, unpack("N", $_) => 1 } ("!obj", "!dev", "!str", "!siz", "!dat", "!hog", "!rat", "!fmt", "!pri", "!act", "!int", "!cat", "!rec", "!ini", "!ses", "!stt", "!pla", "who?", "what", "nope", "unop", "stop", "nrdy", "fmt?", "typ?", "pty?", "wht?", "prm?", "dta?", "prop", "insz", "otsz", "op??", "msrv", "hdpn", "ispk", "espk", "imic", "emic", "dOut", "dIn ", "sOut", "goin", "mute", "volm", "jack", "ssrc", "nsrt");
my $api = qr/(?:Audio(?:Queue|OutputUnit|Unit|Object|Device|Hardware|Converter|Component(?:Instance)?|File|Session)|ExtAudioFile|AUGraph|AVAudioEngine)(?:Start|Stop|Pause|Prime|Flush|Reset|Dispose|New|NewOutput|Open|Close|Initialize|Uninitialize|Render|EnqueueBuffer|AllocateBuffer|CreateIOProcID|SetProperty|GetProperty|SetPropertyData|GetPropertyData|SetParameter|FillComplexBuffer|SetActive)|HAL[A-Z]{0,2}_(?:IOContext|ProxyIOContext|IOThread|Device|Stream|Object|ObjectMap|System|Client|PlugIn|HardwarePlugIn)|HALPlugIn|HALSystem|AQMEIO(?:_HAL)?/;
my $dev = qr/BuiltIn(?:Headphone|Speaker|LineOut)OutputDevice|BuiltInSpeakerDevice|BuiltIn(?:Microphone|HeadphoneInput|HeadsetMic)Device|AppleHDAEngine(?:Output|Input)(?::[0-9A-F]{1,2}(?:,[0-9]{1,2}){3}(?::[0-9]{1,2})?(?![\w:,]))?|(?:External|Internal) (?:Headphones|Speakers|Microphone)|Built-in (?:Output|Speakers|Microphone|Headphones)|MacBook Pro (?:Speakers|Microphone)/;
my $dom = qr/NS(?:OSStatus|URL|Cocoa|POSIX|Mach)ErrorDomain|AVFoundationErrorDomain|CoreMediaErrorDomain/;
my $drm = qr/ME not loaded|flow_KE ?\d{1,3}|getParam ?\d{1,3}|GVA error|PAVP|Key request|content key|Failed to generate server playback context data|FairPlay|ICError(?:Domain)?|AVContentKey(?:Session|ErrorDomain)?|AppleGVA|AppleIntel[A-Z]{3}(?:Graphics)?(?:VADriver|VAME)/;      # cp16 (sound thread): streaming silent, FairPlay through the Intel ME
my $lab = qr/OSStatus|error(?: code)?|err|status|result|code|failed|returned|rc/i;
my $say = qr/fail(?:ed|ure)|error|unable to|cannot|could not|timed out|timeout|denied|not (?:permitted|authorized|found|running|supported|ready)|invalid|unsupported|interrupted|overload(?:ed)?|skipping cycle|underrun|glitch|muted|unmuted|started|stopped|route change(?:d)?|default (?:output |input )?device(?: changed)?|unplugged|plugged in/i;
while (<STDIN>) { chomp;
	next unless /^(\d{4}-\d\d-\d\d [\d:.]{8,15} +[A-Z][a-z]? +(Music|AirPlayXPCHelper|coreaudiod|audiomxd|fairplayd|fairplaydeviceidentityd|itunescloudd|AMPLibraryAgent|mediaplaybackd)\[\d+:[0-9a-f]+\]) (?:\([^()]*\) )?(?:\[([^\]:]*)[^\]]*\] )?(.*)$/;
	my ($h, $p, $s, $m, @o) = ($1, $2, defined $3 ? $3 : "", $4);
	$s = $s eq "" ? "(no subsystem)" : $s =~ /^com\.apple\.[A-Za-z][A-Za-z.]{0,40}$/ ? $s : "(other subsystem)"; $c{"$p  $s"}++;
	while ($m =~ /(?<![A-Za-z0-9_])(?:($api|$drm|$dev|$dom)(?![A-Za-z0-9_])|($lab)[\s:=(]{1,3}(-?\d{1,5}|0x0*e000[04][0-9a-f]{3})(?![\w@%]|[-.,:\/]\w|[ ]\d)|(\d{9,10})(?![\w@%]|[-.,:\/]\w)|\x27([ -~]{4})\x27|((?:nominal |sample )?rate|volume|channels|isPlaying|isRunning|running|mute)[\s:=]{1,3}(\d{1,6}(?:\.\d{1,3})?|yes|no|true|false)(?![\w@%]|[-.,:\/]\w)|($say)(?![A-Za-z0-9_]))/gi) {
		if (defined $1) { push @o, $1; } elsif (defined $2) { push @o, lc($2) . " $3"; } elsif (defined $4) { push @o, "$4 (" . pack("N", $4) . ")" if $f{$4}; }
		elsif (defined $5) { push @o, "\x27$5\x27" if $f{$5}; } elsif (defined $6) { push @o, lc($6) . " $7"; } else { push @o, lc($8); } }
	push @o, $1 if /^\S+ \S+ +\S+ +\w+\[[^\]]*\] \((AppleGVA|AppleIntel[A-Z]{3}(?:Graphics)?(?:VADriver|VAME))\)/;
	next unless @o; $k{"$p  $s"}++; push @l, "$h $s: " . join(" .. ", @o) . "\n"; shift @l if @l > 4000; }
print "== sound events of Music and the sound daemons, last 3 hours. No message is copied: each line is rebuilt from a fixed list of sound words, names of built-in devices and error codes, so songs, accounts and other devices are not named\n", @l, "\n== lines per process and subsystem in 3 hours: all, and with a known sound or error part (the newest 4000 of those are above; the rest of each message is left out, it can name songs and devices)\n";
for (sort { $c{$b} <=> $c{$a} || $a cmp $b } keys %c) { printf "%7d %7d  %s\n", $c{$_}, $k{$_} || 0, $_; }'
if [ -x /usr/bin/perl ]; then lgcat mus | LC_ALL=C /usr/bin/perl -e "$MUSF" 2>/dev/null | cc_vtscrub > music-audio.txt; [ -s music-audio.txt ] || echo "(the filter for these lines failed, so none are copied)" > music-audio.txt; lgnote mus music-audio.txt
else echo "(no /usr/bin/perl here: these lines can hold song titles, so none are copied)" > music-audio.txt; fi
{ echo; echo "== open Intel ME clients per process (AppleIntelMEUserClient: FairPlay's key exchange)"      # cp16 (sound thread)
  tmo 30 ioreg -l -w0 -r -c AppleIntelMEUserClient 2>/dev/null | sed -n 's/.*"IOUserClientCreator" = "pid [0-9]*, \([A-Za-z0-9._ -]*\)".*/\1/p' | sort | uniq -c
  echo "== XPSMusicFix (optional kext): loaded or not, and its own lines (tag xmusic)"
  grep XPSMusicFix kexts-all.txt 2>/dev/null || echo "not loaded"
  cat dmesg.txt kernel-boot.txt 2>/dev/null | LC_ALL=C grep -a xmusic | tail -n 100
} >> music-audio.txt
# cp16 (Wi-Fi thread, build/xps-ax4/collect/airdrop-block.sh): what AirDrop did in the last 2 hours. No message text is kept: AD_WORDS leaves
# only the words of its own list and short codes, so no device, person, file or network name and no address can get in.
AD_WORDS='
my %w = map { $_ => 1 } qw(airdrop send sending sent receive receiving received transfer transferring connect connecting connected
 connection disconnect disconnected fail failed failure error timeout timed out invalidated cancel cancelled canceled declined accept accepted
 waiting ready finished completed complete started stopped start stop discover discovered discovery browse browsing resolve resolved
 advertise advertising scan scanning peer awdl awdl0 bonjour quic tls handshake contacts everyone only off on not no found lost
 ble bluetooth wifi powered unavailable available interface service session listener server client request response upload ask
 enable enabled disable disabled remove removed add added tcp en0 via uncached cached rssi network route unreachable refused reset denied state reason configured enabling disabling);
while (<STDIN>) {
	next unless /^\S+ (\d\d:\d\d:\d\d\.\d+)\S*\s+\S+\s+([A-Za-z]+)\[/; my ($t, $p) = ($1, $2);
	next unless $p =~ /^(sharingd|wifip2pd|kernel)$/;
	if ($p eq "kernel" && /interfaceStateChange.*\[reason: ([A-Za-z]{1,24})\] (ENABLE|DISABLE)-AWDL\s+\(state (0x[0-9a-fA-F]{1,4}) ([A-Z]{2,12}(?: [A-Z]{2,12}){0,3})\b/) { $_ = "$2 awdl0, reason $1; state before it: $3 $4"; print "  (same again $n times)\n" if $n; $n = 0; $last = $_; print "$t $p: $_\n"; next }
	s/^\S+ \S+\s+\S+\s+[^\]]*\]\s*//;
	my @o; while (/((?<![A-Za-z])(?-i:Code=)(?:-\d{1,6}|\d{1,5})\b(?![ ,._-]\d)|(?<![A-Za-z])(?:code|AirDrop)[ :=]+(?:-\d{1,6}|\d{1,3})\b(?![ ,._-]\d)|(?<![A-Za-z])(?:error|state|status)[ :=]+(?:-\d{1,6}|\d{1,5})\b(?![ ,._-]\d)|(?<![\w.-])\d{1,12} bytes\b|[A-Za-z0-9]+)/gi) { my $x = $1; push @o, $x if $x =~ /[ :=]/ || $w{lc $x}; }
	next unless @o > 1; my $l = "$p: " . join(" ", @o[0 .. ($#o > 23 ? 23 : $#o)]);
	if ($l eq ($last // "")) { $n++; next } print "  (same again $n times)\n" if $n; $n = 0; $last = $l; print "$t $l\n";
}
print "  (same again $n times)\n" if $n;'
# cp43a: each AirDrop transfer in one line, from the words above (their order: a real receive and real sends in bundles 170827 and 074450)
AD_SUM='
function sec(x,   q) { split(x, q, ":"); return q[1] * 3600 + q[2] * 60 + q[3] }
function dt(x,   d) { d = sec(x) - sec(a); if (d < 0) d += 86400; return sprintf("%.1f s", d) }
function out(   r) { if (k == "") return
	if (k == "r") { r = "received"; r = r (acc == "" ? ", not accepted in the log" : ", accepted after " acc) } else r = "sent" (ask == "" ? "" : ", asked after " ask) (ans == "" ? "" : ", answered after " ans)
	if (k == "r") r = r (disc == "" ? ", no Discover before it" : ", Discover " disc " before it")
	r = r (fin != "" ? ", FINISHED after " fin : err != "" ? ", stopped after " err " (" code ")" : k == "r" && acc != "" && up == "" ? ", STALLED: the other device never began to send" : ", no end in the log"); print "  " substr(a, 1, 8) " " r
	if (inv + tmo + off) r = ""; if (inv) r = r "; connection invalidated " inv " times"; if (tmo) r = r "; timed out " tmo " times"; if (off) r = r "; QUIC disabled " off " times"; if (inv + tmo + off) print "    until the next one:" substr(r, 2)
	inv = tmo = off = 0; n[k]++; if (fin != "") f[k]++; k = "" }
$2 != "sharingd:" { next }
{ t = $1; m = $0; sub(/^[^ ]* sharingd: /, "", m) }
m == "Received request" { ld = t }
k != "" && m ~ /[Cc]onnection.* invalidated/ { inv++ }
k != "" && m ~ /timed out/ { tmo++ }
k != "" && m ~ /QUIC connection disabled/ { off++ }
m == "Received ASK request" && !(k == "r" && fin == "" && sec(t) - sec(a) < 3 && sec(t) >= sec(a)) { out(); k = "r"; a = t; acc = fin = err = code = disc = up = ""; if (ld != "" && sec(t) >= sec(ld) && sec(t) - sec(ld) < 120) disc = sprintf("%.1f s", sec(t) - sec(ld)); next }
m == "AirDrop Send START" { out(); k = "s"; a = t; ask = ans = fin = err = code = ""; next }
k == "r" && m ~ /^Received UPLOAD request/ && up == "" { up = dt(t) }
k == "r" && m ~ /^AirDrop Ask request Accept/ && acc == "" { acc = dt(t) }
k == "r" && m ~ /^finished sending UPLOAD response/ && fin == "" { fin = dt(t) }
k == "s" && m ~ /^Sending ASK request/ && ask == "" { ask = dt(t) }
k == "s" && m ~ /^Received ASK response/ && ans == "" { ans = dt(t) }
k == "s" && m ~ /^Received UPLOAD response/ && fin == "" { fin = dt(t) }
k != "" && fin == "" && err == "" && (m ~ /^ERROR error Error Code=/ || (k == "s" && m ~ /^airdrop send cancelled/)) { err = dt(t); code = (m ~ /Code=/) ? "error " substr(m, index(m, "Code=") + 5) : "cancelled" }
END { out(); printf("SUM %d %d %d %d\n", n["r"], f["r"], n["s"], f["s"]) }'
ADKERN='
my ($from, $adf) = (shift(@ARGV), shift(@ARGV)); my (@k, %san, @on);
sub sec { my @q = split /:/, shift; $q[0] * 3600 + $q[1] * 60 + $q[2] }
while (<STDIN>) { next unless /^(\S+ (\d\d:\d\d:\d\d\.\d+))\S*\s+\S+\s+kernel\[[^\]]*\]\s*(.*)/; my ($d, $t, $m) = ($1, $2, $3); next if $d lt $from;
	if ($m =~ /AWDL SANITY FAILURE:? *([A-Za-z ]{0,40})/) { push @k, [sec($t), $t, "", $1]; next }
	next unless $m =~ /interfaceStateChange.*-AWDL|flow_route_configure.*awdl0|source MAC address updated on awdl0|sharingd\(\d+\)|sharingd\.\d|necp_client_add_flow|Cache REMOVAL|setPeerManagerLogFlags|AWDL ON:|has changed its channel sequence|indatamode|MonitorTimer awdl0|programChipWithNewMaster|topMasterChanged/;
	push @on, sec($t) if $m =~ /ENABLE-AWDL/ && $m !~ /DISABLE-AWDL/; $m =~ s/^\([^()]*\) *//;
	$m =~ s/(?:(\bproc )([^()]{1,40})(?=\(\d+\))|()([A-Za-z][\w.-]{0,30}(?: [\w.-]{1,20}){0,2})(?=\(\d+\) nx_port))/my ($x, $y) = (defined $1 ? $1 : "", defined $2 ? $2 : $4); $x . ($y =~ m{^(sharingd|rapportd|wifip2pd|mDNSResponder)$} ? $y : "(another program)")/ge; push @k, [sec($t), $t, substr(stand($m), 0, 420), ""] }
open(my $f, "<", $adf) or exit; my @a; while (<$f>) { next unless /^  (\d\d:\d\d:\d\d) /; my $h = $1; my $x = /(?:FINISHED|stopped) after ([\d.]+)/ ? $1 : 60; push @a, [$h, $_, $x, /FINISHED/ ? 1 : 0] }
my @no = grep { !$_->[3] } @a; my @ok = grep { $_->[3] } @a; @no = @no[-5 .. -1] if @no > 5; @ok = @ok[-2 .. -1] if @ok > 2;
for my $a (sort { $a->[0] cmp $b->[0] } @no, @ok) { my $s = sec($a->[0]); my $b = $s - 5; for (@on) { $b = $_ if $_ <= $s && $_ >= $s - 120 } my $e = $s + $a->[2] + 30;
	my @w = grep { $_->[0] >= $b && $_->[0] <= $e } @k; my %c; $c{$_->[3]}++ for grep { $_->[2] eq "" } @w; @w = grep { $_->[2] ne "" } @w; my $n = @w;
	print "--$a->[1]"; print "  AWDL SANITY FAILURE, ", join("; ", map { "$_: $c{$_}" } sort keys %c), " (expected in a Troubleshoot start)\n" if %c;
	if ($n > 150) { my @x = grep { $_->[2] !~ /MonitorTimer|indatamode/ } @w; @w = @x if @x; @w = @w[0 .. 149] if @w > 150 } print "  $_->[1] $_->[2]\n" for @w; print "  (", $n - @w, " more left out)\n" if $n > @w; print "  (nothing from the kernel in that time)\n" unless $n }
print "(no transfer to show)\n" unless @no || @ok;'
{ echo "== AirDrop state"
  AD_U=$(stat -f %Su /dev/console 2>/dev/null)
  AD_M=$(if [ "$(id -u)" = 0 ] && [ -n "$AD_U" ]; then sudo -H -u "$AD_U" defaults read com.apple.sharingd DiscoverableMode; else defaults read com.apple.sharingd DiscoverableMode; fi 2>/dev/null)
  case $AD_M in "Contacts Only"|Everyone|Off) echo "receiving: $AD_M" ;; "") echo "receiving: not set" ;; *) echo "receiving: other" ;; esac
  ifconfig awdl0 2>/dev/null | grep -E 'flags=|status:' || echo "no awdl0"
  sysctl net.filter_state net.link.generic.system.enable_netagent 2>/dev/null
  for o in getglobalstate getblockall getstealthmode getallowsigned; do /usr/libexec/ApplicationFirewall/socketfilterfw --$o 2>/dev/null; done
  ls /Library/PrivilegedHelperTools 2>/dev/null | grep -i awdl | sed 's/^/helper that can switch AWDL: /'
  echo "== driver counters"
  tmo 30 ioreg -l -w0 2>/dev/null | grep -oE '"(ItlwmAWDLBuildCheck|ITLAWDLSched(Status|SyncTx|Keepalive)|ITLAWDLCoex(BaTxStateName|PeerPresentEntries|CountryLearned|SameChannelProbe[A-Za-z]*)|BTLEAdvPagePatching)" = .{0,240}' \
	| cmask | grep -viE '([0-9a-f]{1,2}:){5}[0-9a-f]{1,2}|[0-9a-f]{12}' || echo "(no AirDrop driver)"
  if [ -x /usr/bin/perl ]; then lgcat airdrop | LC_ALL=C /usr/bin/perl -e "$AD_WORDS" > "$LG/ad"; LC_ALL=C awk "$AD_SUM" "$LG/ad" > "$LG/ads"
	a=1; [ -n "$LGB" ] || a=2; echo "== transfers in the last $a hour(s)"; grep -v '^SUM ' "$LG/ads" || echo "  (none: AirDrop something each way, then collect again)"
	set -- $(sed -n 's/^SUM //p' "$LG/ads"); for v in "receiving|${1:-0}|${2:-0}" "sending|${3:-0}|${4:-0}"; do b=${v%|*}; b=${b#*|}
		if [ "${v##*|}" -gt 0 ]; then ck "AirDrop, ${v%%|*}" works "${v##*|} of $b finished"; elif [ "$b" -gt 0 ]; then ck "AirDrop, ${v%%|*}" "not tested" "$b started, none finished: see airdrop.txt"; else ck "AirDrop, ${v%%|*}" "not tested" "none in the last $a hour(s)"; fi; done
	set --
	echo "== what the kernel saw around each (from awdl0 coming up to 30 s after the end; the same address has the same number)"; WDO=$(adown)
	lgcat kboot | LC_ALL=C /usr/bin/perl -e "$ADSTAND$ADKERN" "$WDO" "$(date -r $((RUN0 - 7200)) '+%Y-%m-%d %H:%M:%S')" "$LG/ads"; fi
  echo "== the last 2 hours, only known words (sharingd, wifip2pd, AWDL in the kernel)"
  if [ -x /usr/bin/perl ]; then tail -n 1500 "$LG/ad"; else echo "(no /usr/bin/perl here: these lines can hold names, so none are copied)"; fi
} > airdrop.txt 2>&1; lgnote airdrop airdrop.txt
# cp33a (Continuity thread, 30 Dec): how far Universal Control, Sidecar, Handoff and Watch unlock got. Log lines go through a closed list of words
# like airdrop.txt, so no device, account or address can be in them; kept besides words: error numbers, device models (iPad13,4), OS versions
# cp34a: "code" and a bare number of 4 or more digits is dropped, here and in airdrop.txt: it could be a pairing code
CONTW='
my %w = map { $_ => 1 } qw(universal control sidecar handoff continuity camera unlock auto watch airplay airdrop realtime mode updated awdl awdldegraded degraded llw awdl0 llw0
 initial sync synced failed failure fail error errors not sending umi black frame frames timed out timeout send sent receive received connect connecting connected connection
 disconnect disconnected activate activated activation deactivate deactivated active inactive invalidate invalidated interrupted cancel cancelled canceled start started starting stop stopped
 ready waiting finished completed complete discover discovered discovery browse browsing resolve resolved advertise advertising scan scanning peer peers bonjour quic tls handshake
 pairing paired unpaired verify verified auth authenticated authentication denied allowed refused rejected accepted declined trusted untrusted encrypted ble bluetooth wifi usb cable
 on off no yes found lost unavailable available supported unsupported enabled disabled enable disable missing added removed interface service session sessions listener server client
 request requested response reply link route unreachable reset network rssi low high quality latency bitrate resolution encoder decoder video audio stream display displays virtual
 keyboard mouse trackpad pointer edge screen push pushed reconnect reconnecting retry attempt nearby proximity range ranging distance signal strength locked unlocked lid sleep wake
 channel channels slot infra p2p transport wired wireless companion companionlink rapport sender receiver sink source mirror mirroring extend extended capture cursor hid event events
 clipboard pasteboard activity payload hevc h264 codec fps drop dropped drops stall stalled lag jitter loss packet packets throughput rate tid priority traffic register registered
 unregistered registration state changed transition heartbeat keepalive alive teardown terminated closed open opened abort aborted busy pending suspended resumed idle invalid expired
 unknown unable identity irk decrypt decrypted mtu
 setup select selected endpoint pair pin password ntp timing h265 picker);
my (%fam, %fm, %fb); my @fam = qw(iPad Watch iPhone Mac AppleTV HomePod); my %known = map { $_ => 1 } qw(is isn not this device devices self local remote model for the of a to with has and or supports support capability capabilities true false nil null reason because);
my @ph = ("Realtime mode updated", "AWDLDegraded", "Initial Sync Failed", "Not sending UMI", "black", "timed out", "-455", "error"); my (%c, %n, %k); my $k = 0;
while (<STDIN>) {
	next unless /^\S+ (\d\d:\d\d:\d\d)\S*\s+\S+\s+([^\[]+)\[/; my ($t, $p) = ($1, $2);
	my $q = $p =~ /^(Dock|Finder|loginwindow|SystemUIServer|System Settings|Screen Sharing|Safari|Notes|Mail|Messages|Photos|Preview|Freeform|TextEdit|Music|TV|Reminders|Calendar|Spotlight|WindowServer|WindowManager|NotificationCenter|bluetoothd|coreduetd|displaypolicyd|identityservicesd|cloudd|callservicesd|FaceTime|imagent|suggestd|corespeechd|Siri|intelligencecontextd|BiomeAgent|ContinuityCaptureAgent|replayd|screencaptureui|axassetsd|studentd|proactived|nearbyd|homed|audioaccessoryd|coreaudiod|mediaremoted|usernoted|Google Chrome)$/ ? $1 : "a program not in our list";
	$p = "another program" unless $p =~ /^(UniversalControl|rapportd|sharingd|wifip2pd|useractivityd|SidecarRelay|SidecarDisplayAgent|avconferenced|AirPlayXPCHelper|ControlCenter)$/;
	next if $p eq "ControlCenter" && !/sidecar|airplay|mirror|universal ?control/i;
	s/^\S+ \S+\s+\S+\s+[^\]]*\]\s*//; $n{$p}++; for my $x (@ph) { $c{$x}{$p}++ if index(lc $_, lc $x) >= 0 }
	while (/\b(iPad|Watch|iPhone|AppleTV|AudioAccessory|MacBookPro|MacBookAir|iMac|Macmini|Mac)(\d{1,2},\d{1,2})\b/g) { my ($f, $m) = ($1, "$1$2"); $f = "Mac" if $f =~ /mac/i; $f = "HomePod" if $f eq "AudioAccessory"; $fam{$f}++; $fm{$f}{$m} = 1; $fb{$f}++ if /bluetooth|\bble\b/i }
	# cp36a: a line about Sidecar being supported is kept as written, every word outside the closed lists as "?", numbers as "#"
	my $w = ""; if (/sidecar.*support|support.*sidecar/i) { $w = substr($_, 0, 300); chomp $w; $w =~ s/[^ -~]/?/g; $w =~ s/([A-Za-z0-9_]+)/$w{lc $1} || $known{lc $1} ? $1 : $1 =~ m{^[0-9]+$} ? "#" : "?"/ge; $w = "  [" . ($p eq "another program" ? "$q: " : "") . "$w]" }
	my @o; while (/((?<![A-Za-z])(?-i:Code=)(?:-\d{1,6}|\d{1,5})\b(?![ ,._-]\d)|(?<![A-Za-z])code[ :=]+(?:-\d{1,6}|\d{1,3})\b(?![ ,._-]\d)|(?<![A-Za-z])(?:error|state|status)[ :=]+(?:-\d{1,6}|\d{1,5})\b(?![ ,._-]\d)|(?:iPad|iPhone|Watch|AppleTV|MacBookPro|MacBookAir|iMac|Macmini|Mac|AudioAccessory)\d{1,2},\d{1,2}\b|(?:iOS|iPadOS|watchOS|macOS) ?\d{1,2}(?:\.\d{1,2}){0,2}\b|(?<![\w-])-\d{3,5}\b(?!-)|[A-Za-z0-9]+)/gi) { my $x = $1; push @o, $x if $x =~ /[ :=,-]/ || $x =~ /^\w+OS\d/ || $w{lc $x}; }
	next unless @o > 1; my $l = join(" ", @o[0 .. ($#o > 23 ? 23 : $#o)]) . $w;
	$k{$p}{$l} //= [$t, $t, 0, $k++]; $k{$p}{$l}[1] = $t; $k{$p}{$l}[2]++;
}
print "lines in all: ", (join(", ", map { "$_ $n{$_}" } sort keys %n) || "none"), "\n";
for my $x (@ph) { print "\"$x\": ", (join(", ", map { "$_ $c{$x}{$_}" } sort keys %{$c{$x} || {}}) || 0), "\n" }
print "kinds of devices named in these lines (this laptop counts as a Mac): ", join("; ", map { my $f = $_; "$f " . ($fam{$f} ? "$fam{$f} lines, " . ($fb{$f} || 0) . " of them about Bluetooth, models: " . keys(%{$fm{$f}}) : 0) } @fam), "\n";
for my $p (sort keys %k) { my @a = sort { $k{$p}{$a}[3] <=> $k{$p}{$b}[3] } keys %{$k{$p}}; print "-- $p, ", scalar(@a), " different lines\n";
	for my $g (1, 0) { my @g = grep { (/connect|session|found|lost|activat|fail|error|timed|timeout|denied|refused|reject|reset|invalid|degraded|black|pair|verif|identity|select|setup|mirror|endpoint|password|\bpin\b|supported|-\d{3}/i ? 1 : 0) == $g } @a; my $z = @g; my $m = $g ? 100 : 40; next unless $z;
		@g = @g[map { int($_ * $z / $m) } 0 .. $m - 1] if $z > $m; print "  ", ($g ? "connections and errors" : "the rest"), $z > $m ? ", $m of $z, spread over the time" : "", ":\n";
		for (@g) { my @x = @{$k{$p}{$_}}; print "  $x[0]", $x[2] > 1 ? " to $x[1], $x[2] times" : "", ": $_\n" } } }'
CONTT='
my %p = map { $_ => 1 } qw(UniversalControl rapportd sharingd SidecarRelay SidecarDisplayAg ControlCenter AirPlayXPCHelper avconferenced); my ($t, $e, $i) = (""); my (%l, $n);
while (<STDIN>) {
	if (/^\S+ (\d\d:\d\d:\d\d)/) { my $x = $1; $t = ""; ($t, $e, $i) = ($x, $1, $2) if /\(kernel\) tcp[ _](connect outgoing|connect incoming|connected|accept|connection_summary)\b.*\] interface: ([a-z]{1,8}\d{1,2})?/; next }
	if ($t ne "" && /t_state: ([A-Z_0-9]{1,16}) process: ([A-Za-z]+):\d/ && $p{$2} && $1 ne "LISTEN") { my ($s, $q) = ($1, $2);
		if ($e eq "connection_summary") { if (/Duration: ([\d.]+) sec.*bytes in\/out: (\d+)\/(\d+)/) { push @{$l{$q}}, "$t closed" . ($i ? " on $i" : "") . " in state $s after $1 s, $2 bytes in, $3 out" } }
		else { push @{$l{$q}}, "$t $e" . ($i ? " on $i" : "") . (/error: (\d+)/ && $1 ? ", error $1" : "") } }
	$t = "";
}
for my $q (sort keys %l) { my @a = @{$l{$q}}; print "-- $q, ", scalar(@a), @a > 40 ? ", the newest 40" : "", "\n"; @a = @a[-40 .. -1] if @a > 40; print "  $_\n" for @a }
print "(none)\n" unless %l;'
cyn() { case "$1" in 1|true|YES) echo yes ;; 0|false|NO) echo no ;; "") echo "not set" ;; *) echo other ;; esac; }
{ echo "== Universal Control, Sidecar, Handoff, Apple Watch unlock (try one, then collect within 15 minutes)"
  echo "running:$(for p in UniversalControl SidecarRelay rapportd sharingd wifip2pd; do pgrep -x "$p" > /dev/null 2>&1 && a=yes || a=no; printf ' %s %s;' "$p" "$a"; done)"
  echo "(not set = on, as Apple ships it)"
  echo "Handoff, sending: $(cyn "$(asuser defaults -currentHost read com.apple.coreservices.useractivityd ActivityAdvertisingAllowed 2>/dev/null)"), receiving: $(cyn "$(asuser defaults -currentHost read com.apple.coreservices.useractivityd ActivityReceivingAllowed 2>/dev/null)")"
  echo "an Apple account is signed in: $(asuser defaults read MobileMeAccounts Accounts 2>/dev/null | grep -q AccountID && echo yes || echo no)"
  echo "Universal Control's settings (numbers only):"; for o in "" -currentHost; do asuser defaults $o read com.apple.universalcontrol 2>/dev/null | LC_ALL=C sed -n -E 's/^ {4}([A-Za-z]{2,48}) = ([0-9]{1,6});$/  \1 = \2/p; s/^ {4}([A-Za-z]{2,48}) = .*[^0-9;].*;?$/  \1 (not a number)/p'; done | sort -u | grep . || echo "  (none)"
  echo "Wi-Fi and Bluetooth, on or off: radio.txt"
  echo "drivers:"; grep -i -E 'FeatureUnlock|itlwm|BTLEAdv' kexts-all.txt 2>/dev/null | LC_ALL=C grep -oE '[A-Za-z0-9.]+ \([0-9.]+\)' | sed 's/^/  /' | grep . || echo "  (none of them)"
  echo "boot arguments: $(sysctl -n kern.bootargs 2>/dev/null | tr ' ' '\n' | LC_ALL=C grep -E '^(-?itl|-btleadv|-allow_sidecar|-force_uni|-disable_sidecar)' | tr '\n' ' ' | grep . || echo none)"
  for i in awdl0 llw0; do echo "$i: $(ifconfig $i 2>/dev/null | LC_ALL=C sed -n -E 's/^.*(flags=[^ ]*).*/\1/p; s/^[[:space:]]*(status: [a-z]+|options=[^ ]*).*/\1/p' | tr '\n' ' ' | grep . || echo "not there")"; done
  # cp42a (Wi-Fi thread): the option "Move between mesh routers", and macOS leaving a good network because it saw no beacons (no history = never)
  echo; opton mesh && echo "Move between mesh routers: picked in Install XPS EFI" || echo "Move between mesh routers: not picked"
  LC_ALL=C grep -a -q 'FaultReporterHistory.*missed beacons  timeout' ioreg.txt 2>/dev/null && echo "macOS dropped a good Wi-Fi link for missed beacons: YES, see FaultReporterHistory in ioreg.txt" || echo "macOS dropped a good Wi-Fi link for missed beacons: no"
  echo; echo "== the Wi-Fi driver's values (most exist only with the newer AirDrop driver)"
  CONTV=$(date +%H:%M:%S); tmo 30 ioreg -l -w0 2>/dev/null | LC_ALL=C grep -oE '"(ITLAWDL(RealTime|LowLatency|CoexDataTxTids|CoexDataRxTids|CoexBaRxTids|CoexRtgShare|SchedCh6SuppressedRealtime)|Itlwm(AWDLTxRealTime(Frames|Dropped|Peak)?|LLWActive|Ranging(Last|Requests)?|XLlw7(Sent|Errors)?|XRtCh6(Ticks)?|XRoamLock|XMesh|DMAUsedBytes|DMAFailures|LinkPower|BtActivity)|BTLEAdv[A-Za-z0-9]*)" = .*' | cmask | cut -c1-460 | sort -u > "$LG/contv"
  for k in ITLAWDLRealTime ITLAWDLLowLatency ITLAWDLCoexDataTxTids ITLAWDLCoexDataRxTids ITLAWDLCoexBaRxTids ITLAWDLCoexRtgShare ITLAWDLSchedCh6SuppressedRealtime ItlwmAWDLTxRealTime ItlwmAWDLTxRealTimeFrames ItlwmAWDLTxRealTimeDropped ItlwmAWDLTxRealTimePeak ItlwmLLWActive ItlwmRanging ItlwmRangingLast ItlwmRangingRequests ItlwmXLlw7 ItlwmXLlw7Sent ItlwmXLlw7Errors ItlwmXRtCh6 ItlwmXRtCh6Ticks ItlwmXRoamLock ItlwmXMesh ItlwmDMAUsedBytes ItlwmDMAFailures ItlwmLinkPower ItlwmBtActivity; do
	grep "^\"$k\" = " "$LG/contv" || echo "$k: not there"; done; grep '^"BTLEAdv' "$LG/contv" || echo "BTLEAdv...: not there"
  # cp45a (Continuity thread): every value of the Wi-Fi driver, as it was when this run began, and what had changed by now
  if [ -s "$LG/wdv0" ] && [ -x /usr/bin/perl ]; then wdvals > "$LG/wdv1"; { echo "== the Wi-Fi driver's values when this run began ($WDT0; the same address has the same number, own = this laptop)"; sed 's/^/A /' "$LG/wdv0"
	echo "== changed by $(date +%H:%M:%S)"; LC_ALL=C comm -13 "$LG/wdv0" "$LG/wdv1" | sed 's/^/B /'; } | LC_ALL=C /usr/bin/perl -e "$ADSTAND"'while (<STDIN>) { s/^[AB] //; print stand($_) }' "$(adown)" > wifi-driver-values.txt; echo; echo "all of the driver's values, at the start of this run and what changed since: wifi-driver-values.txt"; fi
  echo; echo "== their network connections since the start-up, as the kernel saw them (awdl0 and llw0 = straight to the other device)"
  if [ -x /usr/bin/perl ]; then lgcat kboot | LC_ALL=C /usr/bin/perl -e "$CONTT"; else echo "(no /usr/bin/perl here)"; fi
  echo; echo "== the log from 15 minutes before this run on, only known words"
  lgcat cont > /dev/null; echo "(the newest line of this log search is from $(LC_ALL=C grep -a -E '^20[0-9][0-9]-' "$LG/cont" 2>/dev/null | tail -n 1 | cut -c12-19 | grep . || echo "?"), the search ended at $(stat -f %Sm -t %H:%M:%S "$LG/cont.rc" 2>/dev/null || echo "?"); the driver values above were read at $CONTV)"
  if [ -x /usr/bin/perl ]; then lgcat cont | LC_ALL=C /usr/bin/perl -e "$CONTW"; else echo "(no /usr/bin/perl here: these lines can hold names, so none are copied)"; fi
} > continuity.txt 2>&1; [ -z "${LGW:-}" ] || lgnote cont continuity.txt
wait $ECO 2>/dev/null
# 2.8.8 (owner, 26 Nov 2026: the flicker, and the USB-C screen that only comes on after a replug): what the graphics
# driver sees - the iGPU's properties, each connector, the screens on them, the driver's connector probes and hot-plug
# lines of this boot, and the menu bar app's re-detects (USB-C, wake, Detect Displays)
# cp26a (XPS logs thread, 25 Dec: the Dock's Applications list shows most of Apple's apps three times): Launch Services' entries for Apple's
# own apps, and the Dock's entry for the Applications folder. Closed list: com.apple.* in a System/Applications folder; a disk is a number,
# any other place only "(another place)"; no other app, file or folder is named. The raw dump stays in the private folder
LSR=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister; DU=$(stat -f %u /dev/console 2>/dev/null)
if [ -x $LSR ] && [ "${DU:-0}" -gt 500 ]; then
	cc_limit 40 $([ "$(id -u)" = 0 ] && echo sudo -u "#$DU") $LSR -dump > "$LG/lsr" 2>/dev/null
	{ echo "== Launch Services: Apple's apps with their entries (times, app, places)"
	  LC_ALL=C awk 'function put(   d, a) {
			if (id ~ /^com[.]apple[.][A-Za-z0-9.-]+$/ && p ~ /[.]app$/) {
				a = p; d = ""
				if (a ~ /^\/Volumes\//) { d = substr(a, 10); sub(/\/.*/, "", d); a = substr(a, 10 + length(d)); if (!(d in V)) V[d] = ++nv; d = "(disk " V[d] ")" }
				else if (match(a, /^\/System\/Volumes\/[A-Za-z0-9\/-]*\/System\/Applications\//)) { d = substr(a, 1, RLENGTH - 21); a = substr(a, RLENGTH - 20); if (d !~ /^\/System\/Volumes\/(Data|Preboot\/Cryptexes\/(App|OS)|Update\/mnt1)$/) d = "(another system volume)" }
				if (a ~ /^\/System\/Applications\/(Utilities\/)?[A-Za-z0-9 .&-]+[.]app$/) { S[id] = 1; a = d a } else a = "(another place)"
				n[id]++; L[id] = L[id] "\n    " a (st == "" ? "" : ", " st)
			} else if (id != "" && p ~ /[.]app$/) O[id]++
			id = p = st = "" }
		/^-----/ { put(); next }
		/^[ \t]*path:/ && p == "" { p = $0; sub(/^[ \t]*path:[ \t]*/, "", p); sub(/ [(]0x[0-9a-fA-F]+[)][ \t]*$/, "", p) }
		/^[ \t]*identifier:/ && id == "" { id = $2 }
		/^[ \t]*mount state:/ && st == "" { st = ($0 ~ /not mounted|unmounted/) ? "not mounted" : "mounted" }
		END { put(); for (i in S) { k++; if (n[i] > 1) m++; print n[i] "  " i L[i] } print k + 0 " of these apps, " m + 0 " with more than one entry"
			for (i in O) { ok++; if (O[i] > 1) om++ } print ok + 0 " other apps, " om + 0 " with more than one entry" }' "$LG/lsr"
	  echo "== Spotlight: Apple's apps it lists more than once (times, app, places)"
	  cc_limit 40 $([ "$(id -u)" = 0 ] && echo sudo -u "#$DU") mdfind "kMDItemContentType == 'com.apple.application-bundle'" < /dev/null 2>/dev/null > "$LG/mdf"
	  LC_ALL=C awk '!/[.]app$/ || /[.]app\/./ { next }
		{ a = $0; d = "this system"
			if (a ~ /^\/Volumes\//) { d = substr(a, 10); sub(/\/.*/, "", d); a = substr(a, 10 + length(d)); if (!(d in V)) V[d] = ++nv; d = "disk " V[d] }
			else if (match(a, /^\/System\/Volumes\/[A-Za-z0-9\/-]*\/System\/Applications\//)) { a = substr(a, RLENGTH - 20); d = "another system volume" }
			if (a ~ /^\/System\/Applications\/(Utilities\/)?[A-Za-z0-9 .&-]+[.]app$/) { n[a]++; L[a] = L[a] (n[a] > 1 ? "; " : "") d } else { sub(/^.*\//, "", a); O[a]++ } }
		END { for (a in n) { k++; if (n[a] > 1) { m++; print n[a] "  " a "  (" L[a] ")" } } print k + 0 " of these apps, " m + 0 " listed more than once"
			for (a in O) { ok++; if (O[a] > 1) om++ } print ok + 0 " other apps, " om + 0 " listed more than once" }' "$LG/mdf"
	  echo "== the Dock's entry for an Applications folder"
	  DP="$(dscl . -read "/Users/$(stat -f %Su /dev/console 2>/dev/null)" NFSHomeDirectory 2>/dev/null | sed 's/^NFSHomeDirectory: *//')/Library/Preferences/com.apple.dock.plist"; i=0
	  while k=$(/usr/libexec/PlistBuddy -c "Print :persistent-others:$i:tile-type" "$DP" 2>/dev/null); do
		u=$(/usr/libexec/PlistBuddy -c "Print :persistent-others:$i:tile-data:file-data:_CFURLString" "$DP" 2>/dev/null)
		case "$u" in file:///Applications/|file:///System/Applications/|/Applications|/Applications/|/System/Applications|/System/Applications/)
			echo "entry $((i + 1)): $(echo "$k" | LC_ALL=C tr -cd 'a-z-') $u"
			for k in arrangement displayas showas preferreditemsize file-type; do echo "  $k: $(/usr/libexec/PlistBuddy -c "Print :persistent-others:$i:tile-data:$k" "$DP" 2>/dev/null | LC_ALL=C tr -cd '0-9')"; done ;;
		esac; i=$((i + 1)); done
	  echo "$i entries on that side of the Dock"
	} > dock-apps.txt 2>/dev/null
fi
step "graphics and screen details"
mkdir -p displays
cc_display_modes > displays/display-modes.txt 2>&1   # cp1
# cp16f (pane thread): every screen's modes with exact rates; display-modes.txt has the main screen only. Mirrored screens are not in the list
{ echo; echo "== modes per screen (points, pixels, rate)"
  cc_limit 30 /usr/bin/osascript -l JavaScript -e 'ObjC.import("AppKit"); ObjC.import("CoreGraphics"); ObjC.import("Foundation");
var o = [], ss = $.NSScreen.screens, n = ss.count;
function md(x) { return $.CGDisplayModeGetWidth(x) + "x" + $.CGDisplayModeGetHeight(x) + " (" + $.CGDisplayModeGetPixelWidth(x) + "x" + $.CGDisplayModeGetPixelHeight(x) + ") @" + $.CGDisplayModeGetRefreshRate(x).toFixed(2); }
for (var k = 0; k < n; k++) { try {
  var d = ObjC.unwrap(ss.objectAtIndex(k).deviceDescription.objectForKey("NSScreenNumber")), a = $.CGDisplayCopyAllDisplayModes(d, $()), c = $.CFArrayGetCount(a), m = {}, how = "";
  o.push("screen " + (k + 1) + ": built-in " + $.CGDisplayIsBuiltin(d) + ", vendor 0x" + $.CGDisplayVendorNumber(d).toString(16) + " model 0x" + $.CGDisplayModelNumber(d).toString(16));
  try { o.push("  now: " + md($.CGDisplayCopyDisplayMode(d))); } catch (e) { o.push("  now: not readable"); }
  var tries = [function (i) { return $.CFArrayGetValueAtIndex(a, i); },
    function (i) { return ObjC.castObjectToRef(ObjC.castRefToObject(a).objectAtIndex(i)); },
    function (i) { return ObjC.castRefToObject(a).objectAtIndex(i); }];
  for (var t = 0; t < tries.length && !Object.keys(m).length; t++) { try { for (var i = 0; i < c; i++) m[md(tries[t](i))] = 1; } catch (e) { m = {}; how = "" + e; } }
  o.push(Object.keys(m).length ? "  " + Object.keys(m).sort().join("\n  ") : "  modes not readable " + how);
} catch (e) { o.push("screen " + (k + 1) + ": not readable: " + e); } }
o.join("\n")'; } >> displays/display-modes.txt 2>&1
{ echo "== iGPU properties (the graphics set: rps-control, AAPL,GfxYTile, ...)"
  ioreg -w0 -l -r -n IGPU -d 1 2>/dev/null | grep -E '"(AAPL|device-id|framebuffer-|enable-|disable-|dpcd|rps|force-online|complete-modeset|agdpmod)' | sed 's/^[ |]*//'
  echo "== xpssmc-config: $(nvram 7C436110-AB2A-4BBB-A880-FE41995C9F82:xpssmc-config 2>/dev/null | cut -f2-)"
  echo "== framebuffers (one per connector)"
  ioreg -w0 -l -r -c AppleIntelFramebuffer 2>/dev/null | grep -E '\+-o |"(connector-type|port-number|IOFBCurrentPixelClock|IOFBCurrentPixelCount|IOFBProbeOptions|AAPL,DisplayPipe)" ' | sed 's/^[ |]*//' | cut -c1-300
  echo "== screens attached"
  ioreg -w0 -l -r -c IODisplayConnect 2>/dev/null | grep -E '\+-o |"(DisplayProductID|DisplayVendorID|IODisplayConnectFlags)" ' | sed 's/^[ |]*//'
  echo "== System Information"; tmo 240 system_profiler SPDisplaysDataType 2>&1
} > displays/graphics.txt 2>&1
grep -E 'Connection_probe|Getonline_info|HPD is|Display status is|Disable display|\[AGDC\]|Port status|[Ll]ink ?[Tt]raining|DPCD|hot ?plug|Hot ?[Pp]lug|igfx' kernel-boot.txt | head -n 6000 > displays/kernel-connectors.txt
grep -h -a -E 'XPSSMC: displays' dmesg.txt rtsx.txt > displays/xpssmc-redetect.txt; lgnote rtsx displays/xpssmc-redetect.txt
# 10 Dec 2026 (on request): everything needed to settle the
# flicker (which Kaby Lake framebuffer / platform-id, rps-control, GPU frequency and RC6 behaviour) and the USB-C / HDMI
# screen that only comes on after a replug (hot-plug, link training, WindowServer's reconfigures), without a second run.
step "display fix details"
{ echo "== iGPU: every property"; ioreg -w0 -l -r -n IGPU -d 1 2>/dev/null | cut -c1-600
  echo "== framebuffers: every property (FB0 eDP, FB1 USB-C DP, FB2 HDMI)"
  ioreg -w0 -l -r -c AppleIntelFramebuffer -d 1 2>/dev/null | cut -c1-600
  echo "== built-in panel and backlight"; ioreg -w0 -l -r -c AppleBacklightDisplay 2>/dev/null | cut -c1-600
  echo "== other screens"; ioreg -w0 -l -r -c AppleDisplay 2>/dev/null | cut -c1-1200
  echo "== graphics drivers loaded"; grep -i -E 'Lilu|WhateverGreen|AppleIntel(KBL|SKL)|IntelAccel|AGDP|AppleGraphics' kexts-all.txt
  echo "== RP15 (USB-C / Thunderbolt) bridge and below"
  ioreg -w0 -l -r -n RP15 -d 4 2>/dev/null | grep -E '\+-o |"(vendor-id|device-id|IOPCIExpressLinkStatus|IOPCIHPType|PCIHotplugCapable|PCI-Thunderbolt|built-in)"' | sed 's/^[ |]*//' ; } > displays/display-fix.txt 2>&1
tmo 240 system_profiler -xml SPDisplaysDataType > displays/displays.spx 2>/dev/null
for f in /Library/Preferences/com.apple.windowserver.displays.plist /Library/Preferences/com.apple.windowserver.plist; do
	[ -f "$f" ] && { echo "== $f"; plutil -p "$f" 2>/dev/null | head -n 400; }; done > displays/windowserver-prefs.txt
# color7 (owner 23 Dec): the installed display profiles and the make and model tag macOS lists them by (vendor, then model)
{ for d in /Library/ColorSync/Profiles /Library/ColorSync/Profiles/Displays "$HOME/Library/ColorSync/Profiles" "$HOME/Library/ColorSync/Profiles/Displays"; do
	case "$d" in "$HOME"/*) echo "== ~${d#"$HOME"}" ;; *) echo "== $d" ;; esac
	for f in "$d"/*.ic[cm]; do
		[ -f "$f" ] || continue
		t=$(xxd -p "$f" 2>/dev/null | tr -d '\n' | grep -o '6d6d6f6400000000.\{16\}' | head -n 1 | cut -c17-32)
		echo "${f##*/}  mmod ${t:-none}"
	done; done
  echo "== picked profiles"
  for f in /Library/Preferences/com.apple.ColorSync*.plist "$HOME"/Library/Preferences/com.apple.ColorSync*.plist "$HOME"/Library/Preferences/ByHost/com.apple.ColorSync*.plist; do
	[ -f "$f" ] && plutil -p "$f" 2>/dev/null | grep -i '\.ic[cm]' | sed 's#/Users/[^/]*/#~/#g' | head -n 40; done; } > displays/colour-profiles.txt 2>&1
# cp16 (XPS parity thread, optrec1): what the last Install XPS EFI run chose
f="/Library/Application Support/XPSSMC/efi-options.txt"
if [ -f "$f" ] && [ ! -L "$f" ]; then ls -l "$f"; echo "(config, boot-args, devices, sound layout, one a line)"; head -n 200 "$f" | cut -c1-1000; else echo "(none recorded: $f)"; fi > efi-options.txt 2>&1
grep -E 'AppleIntelFramebuffer|AppleIntel(KBL|SKL)Graphics|IntelAccelerator|WhateverGreen|igfx|IGPU|AGDC|AppleGraphicsDevicePolicy|AppleMCCSControl|IOFramebuffer|IOGraphics|AppleBacklight' kernel-boot.txt | head -n 12000 > displays/kernel-graphics-all.txt; lgnote kboot displays/kernel-graphics-all.txt
b=$CC_BOOT; [ "$b" -gt 0 ] || b=$((RUN0 - 43200)); if [ -n "${LGW:-}" ]; then { echo "== frames that took too long, this start-up until the run and the $([ -n "$LGB" ] && echo 12 hours || echo 2 days) before it, one block per start-up (macOS keeps only the late ones that long)"
	{ [ -n "$LGB" ] || lgcat frolder | fr_to "$(lgd $((b - 43200)))"; lgcat frold | fr_to "$(lgd $b)"; lgcat frstall | fr_to "$(lgd $RUN0)"; } | fr_sum stalls
	echo; echo "== every frame of the 3 minutes before this run"; lgcat frnow | fr_to "$(lgd $RUN0)" | fr_sum all
	[ ! -s "$LG/frwork.txt" ] || { echo; cat "$LG/frwork.txt"; }
	[ -z "${FRST:-}" ] || { wait $FRST 2>/dev/null; echo; echo "== what the window system does (5 seconds at the start of this run, names of functions only)"; fr_show; }
	echo; echo "== CASync"; ioreg -rc CASyncXPS 2>/dev/null | grep Status; nvram xpssmc-casync 2>/dev/null | LC_ALL=C tr -cd '\11\12\40-\176' | cut -c1-200; } > displays/frames.txt; [ -n "$LGB" ] || lgnote frolder displays/frames.txt; lgnote frold displays/frames.txt; lgnote frstall displays/frames.txt; fi
fr_res > displays/window-server-reports.txt 2>/dev/null
lgcat wsd 2>/dev/null | tail -n 8000 > displays/windowserver-displays.txt; lgnote wsd displays/windowserver-displays.txt
# the menu bar app's "Mark a Flicker" lines, to line the other files up against what was seen on screen
# flk1 (16 Dec): rtsx.txt already holds them (a second whole-boot log show ran out of time on long boots), and each
# mark gets the minute around it from the graphics side
lgcat flk | grep -E 'XPSSMC: flicker mark [0-9]+' > displays/flicker-marks.txt 2>/dev/null; lgnote flk displays/flicker-marks.txt
# cp17b (XPS bundle 23 Dec 23:05): Wi-Fi debug lines filled the first 3000 lines, so each window ended before its mark
# flwin <mark time>: without those, the last 1500 lines before the mark and the first 1500 from it
flwin() { LC_ALL=C grep -v -E '\((IO80211Family[A-Za-z]*|corecapture)\)' | LC_ALL=C awk -v t="$1" '
	function flush(   i) { if (b > 1500) print "(" b - 1500 " earlier lines left out)"; for (i = (b > 1500 ? b - 1500 : 0); i < b; i++) print r[i % 1500]; print "-- the mark --"; a = 1 }
	!a && /^[0-9][0-9][0-9][0-9]-/ && substr($0, 1, 19) >= t { flush() }
	!a { r[b % 1500] = $0; b++; next }
	k++ < 1500 { print }
	END { if (!a) { flush(); print "(nothing from the mark on: the log search stopped or found no lines)" } else if (k > 1500) print "(" k - 1500 " later lines left out)" }'; }
n=0
while IFS= read -r l; do
	n=$((n + 1)); [ $n -le 12 ] || break
	t=$(printf '%s' "$l" | cut -c1-19)
	s=$(date -j -v-30S -f '%Y-%m-%d %H:%M:%S' "$t" '+%Y-%m-%d %H:%M:%S' 2>/dev/null) || continue
	e=$(date -j -v+30S -f '%Y-%m-%d %H:%M:%S' "$t" '+%Y-%m-%d %H:%M:%S' 2>/dev/null) || continue
	echo "== mark $n at $t ($s to $e)"
	tmo 60 log show --start "$s" --end "$e" --style compact --predicate 'process == "kernel" OR process == "WindowServer" OR process == "corebrightnessd" OR subsystem == "com.apple.CoreDisplay" OR subsystem == "com.apple.SkyLight"' < /dev/null 2>/dev/null | flwin "$t"
done < displays/flicker-marks.txt > displays/flicker-windows.txt
[ -s displays/flicker-windows.txt ] || { grep -q 'stopped after' displays/flicker-marks.txt && echo "(no marks to look at: the search for them stopped, see flicker-marks.txt)" || echo "(no flicker marks this boot)"; } > displays/flicker-windows.txt
{ lgcat pmset | grep -E 'Display is turned|Wake from|DarkWake|Entering Sleep' | tail -n 400; [ "$(cat "$LG/pmset.rc" 2>/dev/null)" = 0 ] || echo "(pmset -g log stopped after 150 s: the newest entries are missing here)"; } > displays/display-power.txt   # cp10z (N5): the copy read at the start
{ echo "== GPU load, 5 samples 1 s apart"
  for i in 1 2 3 4 5; do ioreg -w0 -r -c IOAccelerator -d 1 2>/dev/null | grep -o '"PerformanceStatistics" = {[^}]*}' | tr ',' '\n' | grep -E 'Device Utilization|Renderer Utilization|Tiler Utilization|GPU Activity|In use system memory"' | tr '\n' ' '; echo; sleep 1; done
  if [ -z "$QUICK" ]; then echo "== GPU frequency and idle residency (powermetrics, 10 s)"
	sudo -n powermetrics --samplers gpu_power -i 1000 -n 10 2>&1 | grep -i -E 'GPU|residency|freq' | head -n 200; fi
} > displays/gpu-activity.txt 2>&1
# cp10b (display thread ask): WhateverGreen's backlight lines of this boot (dmesg loses them to Wi-Fi lines; debug
# installs print BLR/BLT/BLS) and the PNLF / AppleBacklightDisplay registry entries
{ echo "== WhateverGreen backlight (log show, this boot, first 400)"
  lgcat wg 2>/dev/null | grep -E 'BLR:|BLT:|BLS:|igfx: .*[Bb]acklight' | head -n 400
  echo "== PNLF (AppleIntelPanelA / ACPI backlight)"
  ioreg -w0 -l -r -n PNLF -d 2 2>/dev/null | head -n 120
  echo "== AppleBacklightDisplay"
  ioreg -w0 -l -r -c AppleBacklightDisplay -d 1 2>/dev/null | grep -E '\+-o |"(IODisplayParameters|brightness|linear-brightness|ApplePanelRawBrightness|DisplayVendorID|DisplayProductID)"' | head -n 120
} > displays/igfx-backlight.txt 2>&1
step "startup logs from the EFI partition"
# the owner, 23 Dec (): the chip dumps of LaptopDump, from this Mac's EFI partition and from the FAT
# partitions of plugged-in USB disks. Only their LAPTOP-DUMP folder is opened. The bundle gets the listed files without serials (cc_lapdump). The
# whole dump, which holds serial numbers and the Windows key, goes to a file of its own beside the zip, for this user only: never into the bundle.
# dumps <mounted partition> <folder in the bundle> <what it is>
dumps() {
	local mp=$1 to=$2 what=$3 sd="" d z t u f n
	[ "$(id -u)" = 0 ] || sd=sudo
	if ! $sd ls "$mp/" >/dev/null 2>&1; then echo "$what: could not be read (macOS may have refused access to removable disks: Privacy & Security, Files and Folders)" >> laptop-dumps.txt; return 0; fi
	if ! $sd test -d "$mp/LAPTOP-DUMP"; then echo "$what: no LAPTOP-DUMP folder" >> laptop-dumps.txt; return 0; fi
	cc_limit 180 cc_lapdump "$mp" "$O/$to" "$sd"
	n=0
	for d in $(sed -n 's/^.*copied here: //p' "$O/$to/README.txt" 2>/dev/null); do
		case "$d" in *[!0-9-]*) continue ;; esac
		n=$((n + 1)); z="XPS-dump-PRIVATE-$d.zip"; t="$BASE/XPS-dump-PRIVATE-$d-incomplete-$$.zip"
		if [ -e "$t" ] || [ -L "$t" ]; then echo "$what: dump $d, the whole dump was not saved: ${t##*/} is in the way" >> laptop-dumps.txt; continue; fi
		if [ -L "$BASE/$z" ]; then echo "$what: dump $d, the whole dump was not saved: $z is a link" >> laptop-dumps.txt; continue; fi
		if [ -e "$BASE/$z" ]; then echo "$what: dump $d, whole dump already saved as $z" >> laptop-dumps.txt; continue; fi
		u=$($sd du -sk "$mp/LAPTOP-DUMP/$d" 2>/dev/null | awk '{ print $1 }')
		if [ "${u:-0}" -gt 512000 ]; then echo "$what: dump $d is $((u / 1024)) MB, so the whole dump was not copied" >> laptop-dumps.txt; continue; fi
		f=$(df -kP "$BASE" 2>/dev/null | awk 'NR == 2 { print $4 }')
		if [ -z "$u" ] || [ "${f:-0}" -lt $((u + 204800)) ]; then echo "$what: dump $d, the whole dump was not saved: it needs ${u:-?} KB and 200 MB to spare, ${f:-?} KB are free" >> laptop-dumps.txt; continue; fi
		( umask 077; set -C; cd "$mp/LAPTOP-DUMP" && tmo 180 $sd zip -qry - "$d" > "$t" 2>/dev/null )
		if unzip -tq "$t" >/dev/null 2>&1 && mv "$t" "$BASE/$z"; then
			[ -n "$sd" ] || case "${SUDO_UID:-$(stat -f %u /dev/console 2>/dev/null)}" in [1-9]*) chown -h "${SUDO_UID:-$(stat -f %u /dev/console 2>/dev/null)}" "$BASE/$z" 2>/dev/null ;; esac
			echo "$what: dump $d, whole dump saved beside this zip as $z (private: serial numbers and the Windows key, do not share)" >> laptop-dumps.txt
			echo "The whole chip dump is in $z. It holds serial numbers and the Windows key: keep it private."
		else echo "$what: dump $d, the whole dump could not be saved (${t##*/} beside this zip may hold a part of it: private); it is still on the partition" >> laptop-dumps.txt; fi
	done
	[ $n -gt 0 ] || echo "$what: the LAPTOP-DUMP folder holds no dump" >> laptop-dumps.txt
	return 0
}
ESP=$(diskutil list internal physical 2>/dev/null | awk '/EFI EFI/ {print $NF; exit}')
if [ -n "$ESP" ]; then
	MP=$(diskutil info "$ESP" | awk -F': *' '/Mount Point/ {print $2}')
	MOUNTED=1
	if [ -z "$MP" ] || [ "$MP" = "Not applicable (no file system)" ]; then
		MOUNTED=0; sudo diskutil mount "$ESP" >/dev/null 2>&1
		MP=$(diskutil info "$ESP" | awk -F': *' '/Mount Point/ {print $2}')
	fi
	if [ -d "$MP" ]; then
		mkdir -p opencore
		# oclog1: only this boot's OpenCore logs (written up to 15 min before the kernel started)
		cc_oc_this_boot "$MP" opencore   # cp1: newest log from this start-up, by its name in either clock
		cc_oc_before "$MP" opencore      # cp40a: a start that hung left only this
		cc_limit 60 cc_oc_hib "$MP" opencore "$MP/EFI/OC/config.plist"   # cp10w: older logs that show a hibernation
		cp "$MP/EFI/OC/config.plist" opencore/config-on-esp.plist 2>/dev/null
		{ echo "== Thunderbolt pieces of the config on the EFI partition"
		  for t in SSDT-NHI SSDT-TB3 SSDT-TBFP SSDT-TBWA SSDT-TBDBG SSDT-TBHP SSDT-TBNAT SSDT-TFGF SSDT-PS2K SSDT-SLEEP SSDT-GPRW; do i=0
			while p=$(/usr/libexec/PlistBuddy -c "Print :ACPI:Add:$i:Path" "$MP/EFI/OC/config.plist" 2>/dev/null); do
				[ "$p" = "$t.aml" ] && echo "$t.aml enabled: $(/usr/libexec/PlistBuddy -c "Print :ACPI:Add:$i:Enabled" "$MP/EFI/OC/config.plist")"
				i=$((i + 1)); done; done
		  i=0; while b=$(/usr/libexec/PlistBuddy -c "Print :Kernel:Block:$i:Identifier" "$MP/EFI/OC/config.plist" 2>/dev/null); do
			echo "Block $b enabled: $(/usr/libexec/PlistBuddy -c "Print :Kernel:Block:$i:Enabled" "$MP/EFI/OC/config.plist")"; i=$((i + 1)); done
		  i=0; while /usr/libexec/PlistBuddy -c "Print :ACPI:Patch:$i" "$MP/EFI/OC/config.plist" >/dev/null 2>&1; do
			b=$(/usr/libexec/PlistBuddy -c "Print :ACPI:Patch:$i:Comment" "$MP/EFI/OC/config.plist" 2>/dev/null)
			case "$b" in "XPSSMC: RP15.PXSX._DSM to XDSM"*) echo "Patch RP15.PXSX._DSM to XDSM enabled: $(/usr/libexec/PlistBuddy -c "Print :ACPI:Patch:$i:Enabled" "$MP/EFI/OC/config.plist"), Base '$(/usr/libexec/PlistBuddy -c "Print :ACPI:Patch:$i:Base" "$MP/EFI/OC/config.plist" 2>/dev/null)'" ;; esac
			i=$((i + 1)); done
		  echo "boot-args: $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$MP/EFI/OC/config.plist")"
		  f=$(ls opencore/opencore-*.txt 2>/dev/null | head -n 1)   # this boot's only (cp10w: OCL was never set)
		  [ -n "$f" ] && { echo "== OpenCore (newest log): the PXSX._DSM rename"; grep -a -i -E 'XDSM|RP15|failed to find base' "$f" | head -n 6; }
		} > thunderbolt/config-tb.txt 2>&1
		{ ls -la "$MP/EFI/OC/Kexts"; echo "== our drivers' build (cp26a: a RELEASE one has no log lines in it, whatever the boot-args say)"
		  for k in "$MP"/EFI/OC/Kexts/*.kext; do i=$(/usr/libexec/PlistBuddy -c 'Print :AcerBuildFlavour' "$k/Contents/Info.plist" 2>/dev/null) && echo "${k##*/}: $i"; done; } > opencore/kexts-on-esp.txt 2>&1
		# cp34a: xps-uv2's start-up driver and its one-line result; never the BIOS settings it saves beside it, only that file's size and date
		{ for f in Drivers/XPSUnlock.efi dumps/xpsunlock.txt dumps/Setup-prelock-orig.bin; do [ -f "$MP/EFI/OC/$f" ] && stat -f "$f: %z bytes, changed %Sm" "$MP/EFI/OC/$f" || echo "$f: not there"; done
		  grep -q '<string>XPSUnlock.efi</string>' "$MP/EFI/OC/config.plist" && echo "in config.plist: yes" || echo "in config.plist: no"
		  echo "== its last result (written only when it changes)"; f="$MP/EFI/OC/dumps/xpsunlock.txt"; if [ -f "$f" ]; then head -c 300 "$f" | LC_ALL=C tr -cd '\11\12\40-\176'; echo; else echo "(none)"; fi; } > opencore/xpsunlock.txt 2>&1
		dumps "$MP" laptop-dump "internal EFI partition"
		[ "$MOUNTED" = 0 ] && sudo diskutil unmount "$ESP" >/dev/null 2>&1
	fi
fi
# USB disks: read-only when this step mounts them, and unmounted again
n=0
for p in $(diskutil list external physical 2>/dev/null | awk '/ (EFI|DOS_FAT_32|DOS_FAT_16|Windows_FAT_32|Windows_FAT_16) / && $NF ~ /^disk[0-9]+s[0-9]+$/ { print $NF }' | head -n 8); do
	n=$((n + 1)); m=""; MP=$(diskutil info "$p" 2>/dev/null | awk -F': *' '/Mount Point/ { print $2 }')
	case "$MP" in /*) ;; *) m=1; if [ "$(id -u)" = 0 ]; then tmo 30 diskutil mount readOnly "$p"; else sudo diskutil mount readOnly "$p"; fi >/dev/null 2>&1
		MP=$(diskutil info "$p" 2>/dev/null | awk -F': *' '/Mount Point/ { print $2 }') ;; esac
	case "$MP" in /*) dumps "$MP" "laptop-dump-usb-$n" "USB partition $n"
		if [ -n "$m" ]; then if [ "$(id -u)" = 0 ]; then tmo 30 diskutil unmount "$p"; else sudo diskutil unmount "$p"; fi >/dev/null 2>&1; fi ;;
	*) echo "USB partition $n: could not be mounted" >> laptop-dumps.txt ;; esac
done
[ $n -gt 0 ] || echo "no USB disk with an EFI or FAT partition was plugged in" >> laptop-dumps.txt
step "Parallels Desktop details"
# 20 Nov 2026: USB devices / sticks do not connect to the Windows VM. Best: try to connect one, then collect.
mkdir -p parallels
{ PD="/Applications/Parallels Desktop.app"
  if [ -d "$PD" ]; then
	echo "Parallels Desktop $(defaults read "$PD/Contents/Info" CFBundleShortVersionString 2>/dev/null) ($(defaults read "$PD/Contents/Info" CFBundleVersion 2>/dev/null))"
  else
	echo "no /Applications/Parallels Desktop.app"
  fi
  echo "== dispatcher USB settings"; grep -i -E 'usb' /Library/Preferences/Parallels/dispatcher.desktop.xml 2>/dev/null | head -n 40
  echo "== system extensions"; systemextensionsctl list 2>/dev/null | grep -i -E 'parallels|extension' | head -n 20
  echo "== Parallels kexts"; grep -i -E 'parallels|prl' kexts-all.txt
  echo "== Parallels processes"; ps -axo pid,user,comm 2>/dev/null | grep -i -E 'prl|parallels' | grep -v grep | head -n 30
  # 2.8.3: Parallels' own view (its command line, Pro / Business editions) - what the installer's Parallels step set
  if [ -x "$PD/Contents/MacOS/prlsrvctl" ]; then
	echo "== prlsrvctl info"; "$PD/Contents/MacOS/prlsrvctl" info 2>&1 | grep -i -E 'version|edition|licen|usb|device|auto' | head -n 30
	echo "== prlsrvctl usb list -a -c"; "$PD/Contents/MacOS/prlsrvctl" usb list -a -c 2>&1 | head -n 60
	echo "== prlctl list -a"; "$PD/Contents/MacOS/prlctl" list -a -o uuid,status,name 2>&1 | head -n 20
  fi
  echo "== privacy (TCC) for Parallels Desktop, where this Terminal may read it"
  for db in "$HOME/Library/Application Support/com.apple.TCC/TCC.db" "/Library/Application Support/com.apple.TCC/TCC.db"; do
	sqlite3 "$db" "SELECT service, auth_value FROM access WHERE client LIKE 'com.parallels.%';" 2>&1 | sed "s|^|  $(basename "$(dirname "$(dirname "$db")")"): |" | head -n 20
  done
} > parallels/parallels-info.txt 2>&1
lgcat prl 2>/dev/null \
	| grep -i -E 'usb|captur|exclusive|device|denied|error|fail|tcc' | tail -n 3000 > parallels/parallels-log.txt; lgnote prl parallels/parallels-log.txt
[ -f "$HOME/Library/Logs/parallels.log" ] && grep -i -E 'usb|captur|disk|mass|exclusive|error|fail' "$HOME/Library/Logs/parallels.log" | tail -n 1500 > parallels/user-parallels.log.txt
[ -f /Library/Logs/parallels.log ] && grep -i -E 'usb|captur|disk|mass|exclusive|error|fail' /Library/Logs/parallels.log | tail -n 1500 > parallels/system-parallels.log.txt
# the VM's own log (what its USB connect did): VMs Parallels knows (dispatcher config) plus ~/Parallels; one known file
# each, never a search - and not under Desktop / Documents (iCloud)
{ grep -a -o -E '/[^<>"]*\.pvm' /Library/Preferences/Parallels/dispatcher.desktop.xml 2>/dev/null; ls -d "$HOME"/Parallels/*.pvm 2>/dev/null; } \
	| sort -u | while read -r v; do
	case "$v" in "$HOME/Desktop/"*|"$HOME/Documents/"*) echo "VM $v: under Desktop / Documents, not read" >> parallels/parallels-info.txt; continue ;; esac
	if [ -f "$v/parallels.log" ]; then
		grep -a -i -E 'usb|captur|mass|storage|xhci|timeout|fail|error|mount|msc|rdisk|smart|share' "$v/parallels.log" | tail -n 3000 > "parallels/vm-$(basename "$v" .pvm | tr ' /' '__').log.txt"
		echo "VM $v: parallels.log read" >> parallels/parallels-info.txt
	fi
done
lgcat usbc 2>/dev/null \
	| grep -i -E 'captur|exclusive|seize|userclient|user client|prl|vm|denied|entitle|authoriz' | tail -n 1500 > parallels/usb-capture-log.txt; lgnote usbc parallels/usb-capture-log.txt
# which privacy (TCC) services Parallels asks for, and the answers (Full Disk Access / Removable Volumes block USB disks)
lgcat tcc 2>/dev/null \
	| grep -i -E 'kTCCService|AUTHREQ|auth_value|denied|allowed|result' | tail -n 400 > parallels/tcc-log.txt; lgnote tcc parallels/tcc-log.txt
ioreg -p IOUSB -l -w0 2>/dev/null | grep -E '\+-o |"USB Product Name"|"UsbExclusiveOwner"|"IOUserClientCreator"|"locationID"|"kUSBCurrentConfiguration"' | head -n 600 > parallels/usb-tree.txt
# 2.8.6: a USB drive's pass-through needs macOS's device-capture authorization (IOServiceAuthorize: the VM app's
# com.apple.vm.device-access entitlement, then IOServiceAuthorizeAgent's "Allow / Always Allow / Deny"); the 23:52 log
# had "User have not autorized access to USB Device" every time, with no dialog. Who said no, and with what.
# 2.8.7 (00:15 log): the first version caught only launchd's own lines; the deciders are the system daemon
# ioserviceauthorized and the user agent IOServiceAuthorizeAgent (com.apple.iokit.*). prl_vm_app had only
# com.apple.security.hypervisor, so capture needs it to run as root - who runs it, and its file mode.
{
  lgcat auth 2>/dev/null | tail -n 400
  echo "== the VM app: entitlements, file mode, who runs it"
  find "/Applications/Parallels Desktop.app/Contents" -maxdepth 6 -name prl_vm_app -type f 2>/dev/null | head -n 2 | while read -r f; do
	echo "$f"; ls -l "$f"; codesign -d --entitlements - "$f" 2>&1 | grep -E '\[Key\]' | head -n 30
  done
  ps -axo user,pid,etime,comm 2>/dev/null | grep -E 'prl_vm_app|prl_disp_service' | grep -v grep
  echo "== IOServiceAuthorize services"
  launchctl print "gui/$(id -u)/com.apple.iokit.IOServiceAuthorizeAgent" 2>&1 | head -n 8
  launchctl print system/com.apple.iokit.ioserviceauthorized 2>&1 | head -n 8
} > parallels/usb-authorize.txt 2>&1
# 2.8.7: what setup-parallels did at the last install, and each VM's sharing / USB settings now
[ -f /Library/Logs/XPSSMC/setup-parallels.log ] && cp /Library/Logs/XPSSMC/setup-parallels.log parallels/setup-parallels.txt
PRLCTL=$(command -v prlctl 2>/dev/null || ls "/Applications/Parallels Desktop.app/Contents/MacOS/prlctl" 2>/dev/null)
[ -n "$PRLCTL" ] && "$PRLCTL" list -a -o uuid 2>/dev/null | sed 1d | while read -r u; do
	"$PRLCTL" list -i "$u" 2>/dev/null | grep -i -E '^Name|smart|shared|usb|camera|bluetooth|External|mount' | head -n 30
done > parallels/vm-settings.txt 2>&1

# 2.8.2: the last Install XPS EFI run (what it copied, verified and set - pmset included)
# 2.8.3: /tmp is emptied at restart - the installer keeps a copy in /Library/Logs/XPSSMC
for f in /tmp/xpssmc-install.log /Library/Logs/XPSSMC/xpssmc-install.log; do
	[ -f "$f" ] && { tail -n 3000 "$f" > install-log.txt 2>/dev/null || sudo tail -n 3000 "$f" > install-log.txt; break; }
done

# cp26a (30 Dec): USB Installer Maker's own runs (the 4 newest) and its script's log, as the Acer collector has them
UL=$(dscl . -read "/Users/$(stat -f %Su /dev/console 2>/dev/null)" NFSHomeDirectory 2>/dev/null | sed 's/^NFSHomeDirectory: *//')
{ ls -t /Library/Logs/XPSSMC/usb-installer-maker-* 2>/dev/null | head -n 4; echo "$UL/Library/Logs/XPSSMC-make-installer-usb.log"; } | while IFS= read -r f; do
	[ -f "$f" ] && [ ! -L "$f" ] || continue
	mkdir -p installers; { ls -l "$f" | awk '{ print "(" $5 " bytes, " $6 " " $7 " " $8 "; the last 4000 lines)" }'; tail -n 4000 "$f" 2>/dev/null || sudo -n tail -n 4000 "$f"; } > "installers/$(basename "$f" .log | LC_ALL=C tr -c 'A-Za-z0-9._\n-' '_').txt" 2>&1
done
# cp10h (XPS hibernate thread, hib3): hibernate.txt ends with powerd's newest 2-day lines and this boot's HBFX /
# "failed to solve _IOHibernateSystemSleep" (DebugEnhancer) lines from the message buffer
{ echo; echo "== powerd, last day (newest 300)"; lgcat pwr2 | grep -v -E 'fileproviderd|SF_DATALESS|purgeab' | tail -n 300
  echo; echo "== this boot: HBFX and \"failed to solve\" (dmesg)"; grep -E 'HBFX|failed to solve' dmesg.txt 2>/dev/null | head -n 200 || echo "(none)"; } >> hibernate.txt 2>&1
# cp10h (XPS parity / log thread: corespotlightd at 472 % CPU, 7 min of an 11-min boot, in the 11:55 and 16:16 bundles):
# spotlight/corespotlight.txt, read-only (no Spotlight setting is changed: the owner's), this system only
mkdir -p spotlight
{ echo "== mdutil -s -a"; cc_limit 60 mdutil -s -a 2>&1
  echo; echo "== index sizes (KB, no content)"
  CU=$(stat -f %Su /dev/console 2>/dev/null); SH=$(dscl . -read "/Users/$CU" NFSHomeDirectory 2>/dev/null | awk '{ print $2 }')
  [ -d "$SH/Library/Metadata/CoreSpotlight" ] && { cc_limit 60 du -sk "$SH/Library/Metadata/CoreSpotlight" 2>/dev/null | sed 's|/Users/[^/]*/|~/|'; cc_limit 60 du -sk "$SH"/Library/Metadata/CoreSpotlight/* 2>/dev/null | sort -rn | head -n 30; }
  for d in /private/var/db/Spotlight-V100 /System/Volumes/Data/.Spotlight-V100 /.Spotlight-V100; do [ -d "$d" ] && cc_limit 60 du -sk "$d" 2>/dev/null; done
  echo; echo "== processes at the start of the run"; cat "$LG/sp0" 2>/dev/null
  echo "== processes at the end of the run"; ps -axo pid,etime,time,%cpu,command 2>/dev/null | grep -E '[c]orespotlightd|[m]ds_stores|/[m]ds( |$)'
  lgcat csp > "$LG/csp.txt"; lgnote csp "$LG/csp.txt"
  echo; echo "== this boot's corespotlightd / com.apple.corespotlight lines: $(wc -l < "$LG/csp.txt" | tr -d ' ')"
  echo "-- lines per client / bundle id (top 40)"
  grep -o -E '\b(com|org|net|io|de|us|co)\.[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+' "$LG/csp.txt" | sort | uniq -c | sort -rn | head -n 40
  echo "-- first 400"; head -n 400 "$LG/csp.txt"; echo "-- last 200"; tail -n 200 "$LG/csp.txt"
  # cp16f (XPS parity thread): which files are there (names, sizes, dates, two levels; no contents) and the whole boot's index rebuild lines
  echo; echo "== files in ~/Library/Metadata/CoreSpotlight (bytes, changed, name)"
  if [ -n "$SH" ] && [ -d "$SH/Library/Metadata/CoreSpotlight" ]; then ( cd "$SH/Library/Metadata/CoreSpotlight" && cc_limit 30 find . -maxdepth 2 -exec stat -f '%z  %Sm  %N' '{}' + 2>&1 | head -n 400 ); else echo "(not there)"; fi
  echo; echo "== me card / fixup / reindexAll / full merge, whole boot: $(grep -c -i -E 'me card|fixup|reindexAll|full merge' "$LG/csp.txt") lines (first 300, last 300)"
  grep -i -E 'me card|fixup|reindexAll|full merge' "$LG/csp.txt" | awk 'NR <= 300 { print; next } { b[NR % 300] = $0 } END { s = NR > 600 ? NR - 299 : 301; for (i = s; i <= NR; i++) print b[i % 300] }'
} > spotlight/corespotlight.txt 2>&1
touch_wake
# cp10h: displays/prev-boot.txt (XPS display thread, build/xps-display/WAKE-HANG-1217.md)
{ echo "== Previous shutdown cause (last day)"; lgcat shut | grep 'Previous shutdown cause' | tail -n 5
  echo; echo "== the previous boot's last 10 minutes (kernel, WindowServer, powerd, loginwindow)"
  if [ -n "$pbt" ]; then lgcat prev | LC_ALL=C grep -a -v "set Datapath Open" | awk -v e="$(date -r $((pbt - 5)) '+%Y-%m-%d %H:%M:%S')" '/^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:/ { k = (substr($0, 1, 19) <= e) } k' > .prevb   # cp18b: 5 s earlier: the new start's own first lines are not the session before it
	# cp10t (bundle -221754 said "no lines" though the last boot ran until 22:03): the last line can be a message's
	# continuation line, so take the last TIMESTAMPED line, and say what the search returned when nothing is left
	lt=$(grep -E '^[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}' .prevb | tail -n 1 | cut -c1-19); lu=$(date -j -f '%Y-%m-%d %H:%M:%S' "$lt" +%s 2>/dev/null)
	if [ -n "$lu" ]; then awk -v c="$(date -r $((lu - 600)) '+%Y-%m-%d %H:%M:%S')" '/^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:/ { k = (substr($0, 1, 19) >= c); h = ($0 ~ /^[^ ]+ [^ ]+ +([A-Za-z]+ +)?(hidd|XPSSMC[^[]*)\[/) } k { print > (h ? ".prevh" : ".prevm") }' .prevb; [ -f .prevm ] && lgkey < .prevm | tail -n 6000
		echo; echo "== the same 10 minutes: hidd (input service) and the menu app, last 3000 lines; lines with key data are left out"; [ -s .prevh ] && { lgkey < .prevh | tail -n 3000; } || echo "(none)"; rm -f .prevh .prevm
	else echo "(no lines before this boot: the search ($(date -r $pst '+%Y-%m-%d %H:%M:%S') to $(date -r "$pbt" '+%H:%M:%S')) gave $(grep -c '' "$LG/prev" 2>/dev/null) lines in all, first: $(grep -E '^[0-9]{4}-' "$LG/prev" 2>/dev/null | head -n 1 | cut -c1-19), last: $(grep -E '^[0-9]{4}-' "$LG/prev" 2>/dev/null | tail -n 1 | cut -c1-19), search result $(cat "$LG/prev.rc" 2>/dev/null))"; fi
	rm -f .prevb; r=$(cat "$LG/prev.rc" 2>/dev/null); case "$r" in ""|124|137|143) echo "(stopped after 420 s: cut short)";; esac
  else echo "(boot time unknown)"; fi
  echo; echo "== pmset -g log, Sleep / Wake / DarkWake, last 24 h"; cat .pmset24 2>/dev/null; rm -f .pmset24
  echo; echo "== NVRAM xpssmc-wake"; [ -z "$REL" ] || echo "(Release install: not written any more, an old one can remain)"; nvram -p 2>/dev/null | grep -i 'xpssmc-wake' || echo "(not set)"
  wh=$(dscl . -read "/Users/$(stat -f %Su /dev/console 2>/dev/null)" NFSHomeDirectory 2>/dev/null | awk '{ print $2 }')
  for w in /Library/Logs/XPSSMC/wake.log.1 /Library/Logs/XPSSMC/wake.log ${wh:+"$wh/Library/Logs/XPSSMC/wake.log.1" "$wh/Library/Logs/XPSSMC/wake.log"}; do
	echo; echo "== $w (last 800 lines)"; relold "$w"; tail -n 800 "$w" 2>/dev/null || echo "(none)"   # xps-1216bt wake2: the user copy when /Library is not writable, .1 = rotated at 512 KB
  done
} > displays/prev-boot.txt 2>&1
touch_use
{ echo "== powerd, this boot (sleep / wake / hibernate lines, last 400)"; lgcat pwr | tail -n 400; } >> power.txt; lgnote pwr power.txt
{ echo; echo "== top (CPU) at the end of the run"; top -l 2 -s 2 -o cpu -n 20 -stats pid,command,cpu,time,threads,state 2>/dev/null | awk '/^PID/{n++} n==2'
  echo "== programs that kept half a core or more busy since they started (percent of a core, minutes used, minutes running, name)"; heavy | grep . || echo "(none)"; echo "== battery at the start of the run"; cat "$LG/batt0" 2>/dev/null; echo "== battery at the end of the run"; pmset -g batt 2>&1; } >> cpu-load.txt 2>&1
# cp21b (bundle 205147: XPSSMC's kernel lines are in no log): its last interrupt, power and SSD port (cp21c, 1.4.18) readings from ioreg, newest first, on
# top of the processor load. 8/8 under "holding the old line" = that device held the shared interrupt line in every look.
ioreg -lw0 -r -c XPSSMC 2>/dev/null | LC_ALL=C awk '/"xpssmc-(irq|power|rp09)" = "/ { l = $0; h = (l ~ /"xpssmc-irq"/) ? "interrupt" : (l ~ /"xpssmc-rp09"/) ? "SSD port" : "power"
	sub(/^[^=]*= "/, "", l); sub(/"[^"]*$/, "", l); n = split(l, a, / [|] /); print "== XPSSMC " h " readings, newest first"
	for (i = 1; i <= n; i++) print a[i]; print "" }' > .xi.txt
[ -s .xi.txt ] && cat cpu-load.txt >> .xi.txt
[ -s .xi.txt ] && mv -f .xi.txt cpu-load.txt; rm -f .xi.txt
# cp28a: the parts the Acer side had and this one lacked
step "the hardware report, disks, start-up items and every device's driver"; dev_list; hw_report
step "the Wi-Fi and Bluetooth report"; radio_report
for f in power.txt power-manager.txt hibernate.txt; do nonames "$f"; done
step "what we are watching: graphics deep idle, sleeps, start times, undervolt"; track; tline > start-timeline.txt 2>&1
touch "$LG/works"; livetext > live-text.txt 2>&1; lgnote ltx live-text.txt
step "what works, and things worth a look"; touch "$LG/works"; works; hints; wcol; cc_kindfile
# cp34c: the kernel names the iCloud folders it loads ("on ino 123 (name) old flags")
LC_ALL=C grep -r -l -a -E ' ino [0-9]+ [(]' . 2>/dev/null | while IFS= read -r f; do case "$f" in ./.lg/*|*.zip) continue ;; esac; LC_ALL=C perl -i -pe 's/( ino \d+ )\(.*(\) old flags \()/$1(name left out$2/; s/( ino \d+ )\((?!name left out|dir-stats key )(?:.*\)|.*)/$1(name left out)/' "$f"; done
wait 2>/dev/null; CC_JOBS=""; rm -rf "$LG"; [ ! -e "$LG" ] || fail "The raw log copies could not be removed, so no zip was made."   # cp12: they can hold song titles
step "privacy (serial numbers and IDs shortened)"
# priv2: serial, MLB, UUIDs and MAC addresses keep only their last 4 characters; no zip if one is left
cc_lsu   # cp1: Legacy Software Update records
# cp1: the shared privacy engine (serials, UUIDs, MLB, ROM, MACs, Wi-Fi and device names, host / full / user names,
# shares, IP addresses); no zip when anything is left
cc_ddc rtsx.txt   # cp16f: displays/ddc.txt, late in the run
cc_privacy || fail "A private detail was still in ${CC_PF#./}, so no zip was made. The folder is $(basename "$O")."
cc_esp_prune   # cp10: old OpenCore logs on the EFI partitions (the newest 3 stay; owner 16 Dec)
cd .. && zip -qr "$(basename "$O").zip" "$(basename "$O")"
if [ "$(id -u)" = 0 ]; then CBO="${SUDO_UID:-$(stat -f %u /dev/console 2>/dev/null)}"; case "$CBO" in [1-9]*) chown -R "$CBO" "$O" "$O.zip" 2>/dev/null ;; esac; fi   # cp10b: the result is the user's
cc_finish "$O.zip" "$O" "$BASE"   # cp10: only the zip stays; 3 of each result kind on every system
if [ -n "$GUI" ]; then
	[ -f "$O.zip" ] && echo "@@DONE $O.zip" || echo "@@FAIL the zip could not be made; the folder is $O"
	exit 0
fi
[ -f "$O.zip" ] || fail "The zip could not be made; the logs are in the folder $(basename "$O")."
echo "Saved $(basename "$O").zip to $(basename "$BASE"). Send it, or put it in the project folder's NEW LOGS."
open -R "$O.zip" 2>/dev/null
