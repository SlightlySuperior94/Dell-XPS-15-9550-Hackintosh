#!/bin/bash
# Dell XPS 15 9550 copy (derive_script.py from the Acer script): macOS 15 and 26, install-efi.command beside it.
# make-installer-usb.command - Acer Aspire 5920G: a bootable Mac OS X / macOS installer USB stick, then OpenCore on it.
#
# Every release this laptop can start, 10.4 Tiger - 26 Tahoe. Menus like install-efi.command (cursor keys in Terminal;
# EFI5920G_PLAIN=1 for numbered menus). For each release you pick where the installer comes from:
#   - an "Install ... .app" already on this Mac: /Applications, ~/Applications, ~/Downloads, the download cache and
#     the Applications folder of every mounted volume are searched, and the apps found are offered for their release
#     (full installers only; a stub app is shown as such);
#   - Apple:     downloaded from Apple and checked (signature / SHA-1 / chunklist):
#                10.7, 10.8, 10.10, 10.11, 10.12  Apple's own InstallMacOSX.dmg / InstallOS.dmg (support.apple.com/102662)
#                10.9                             InstallESD.dmg via Apple's recovery server (Mavericks Forever, SHA-256)
#                10.13 - 10.15                    the installer's parts from Apple's catalog (any Mac), else softwareupdate
#                11 - 26                          InstallAssistant.pkg from Apple's software update catalog (SHA-1 checked)
#   - Recovery:  Apple's recovery image (osrecovery.apple.com, the protocol of OpenCore's macrecovery), 10.7 - 26: a small
#                stick that installs over the network. OpenCore starts it from com.apple.recovery.boot.
#   - Your file: a .iso / .dmg / .cdr / .toast / .sparseimage of an install DVD or installer, the install DVD itself
#                (in the drive / mounted), InstallESD.dmg, Apple's InstallMacOSX.dmg / InstallOS.dmg, an
#                InstallAssistant.pkg, or an "Install ... .app". 10.4, 10.5 and 10.6 only exist this way (DVD only).
#   - Found here: install DVD / installer images in Downloads, the home folder, /Users/Shared and on mounted volumes
#                (not Desktop / Documents: iCloud), and mounted installer volumes (a DVD in the drive), for their release.
# Each release gets its source right after it is picked (Back = pick another release).
# Several releases can share one stick (one partition each) when they use the same EFI, the groups of Install Acer EFI:
# 10.6 - 10.11 (Releases for Matching SMBIOS, EFI/; 10.8 - 10.11 alone MOUNTAINLION-ELCAPITAN), 10.5 (LEOPARD; TEST:
# EFI5920G_LEO_SHARE=1 lets it share the 10.6 - 10.11 stick),
# 10.12 - 26 (SIERRA-TAHOE, rootless) or 10.4 (TIGER, 32-bit OpenCore + 32-bit OpenDuet: experimental). The release menu only offers what fits on the stick with the ones already picked.
# Then the stick is partitioned (GUID: EFI + one partition per installer), each installer is written
# (asr restore / BaseSystem + Packages / createinstallmedia / recovery folder), and install-efi.command puts the right
# OpenCore EFI and the OpenDuet boot code on the stick's EFI partition (you confirm its summary as usual).
# "Download only" fetches and checks installers into the cache without touching any disk.
#
# Downloads and checks happen first; the stick is only erased after everything is ready and you typed its identifier.
# Only external disks are offered. Downloads are kept in ~/Downloads/5920G-macOS-installers (EFI5920G_CACHE to change).
# HTTPS downloads need OS X 10.9 or later on this Mac; on 10.6 / 10.7 the http sources still work
# (Apple's 10.10 - 10.12 images, recovery images, your own files).
# 15 Nov 04:30: a 10.5 stick gets the Leopard installer's hardware check turned off (fix-leopard-installer.command).
# 19 Nov (2): 10.13 - 10.15 download from Apple's software update catalog on any Mac (was softwareupdate / App Store,
# which only serve Macs that can run them) and are written without createinstallmedia; dropped connections resume;
# a log is kept in ~/Library/Logs/XPSSMC-make-installer-usb.log.
# 19 Nov: 10.9 Mavericks downloads its full installer itself (Apple's recovery server, the Mavericks Forever method);
# macOS 11+ catalog downloads also work from a Mac without HTTPS (10.6 - 10.8) over Apple's http servers.
# 21 Nov (2.8.1, "make support downloading and using .apps perfectly, triple check every macOS version"):
#   - every source checked against Apple's servers (EFI5920G_SELFTEST=1: 106 checks, all OK from this owner's network,
#     21 Nov 03:40): 10.7 - 10.12 images, Mavericks Forever's payload, every 10.13 - 10.15 catalog part, 11 - 26 packages
#     (any build the catalog lists: 11.7.10 - 26.7.3 today), recovery images 10.7 - 26 (chunklists signed by Apple)
#   - 11 - 26: the Install app is unpacked next to InstallAssistant.pkg and the package linked in as its SharedSupport.dmg
#     (what Apple's postinstall does, without a password, a copy, or /Applications; Apple's installer to / is the
#     fallback). Download only keeps the package; the app is made when a stick is
#   - the Mac making the stick: createinstallmedia's own minimum (10.13 / 10.14: 10.8, 10.15 / 11 / 12: 10.9, 13: 10.12,
#     14 / 15: 10.13, 26: 10.15) is checked before anything is downloaded, and the tool is started once (dyld /
#     Bad CPU type caught before the stick is erased); 10.13 - 10.15 apps are written without it on older Macs
#   - finished, checked downloads in any cache folder (also one on another volume) are offered; half ones resume there;
#     builds are listed newest first in their natural order (19H15 before 19H4); renamed Install apps are recognised
#   - batch mode (the window app) stops with an error where it used to go round for ever when a chosen file failed
# Keep it next to install-efi.command (the EFI-XPS9550-READY folder or disk image). Run:  bash make-installer-usb.command
# Test hooks: EFI5920G_DRYRUN=1 prints every command that would write to the stick instead of running it;
# EFI5920G_APPDIRS="dir ..." replaces the folders searched for Install apps.

# netfetch-block 1 (16 Dec 2026): TLS 1.2/1.3 + current root certificates for every "curl" below, also on 10.4-10.14;
# SHA-256 for "shasum"/"openssl dgst" on 10.4/10.5. Sources net/netfetch.sh (curl 8.24.0 + mbedTLS 3.6.7, Mozilla roots);
# without a net/ folder nothing changes. Never touches system curl, keychains or /etc/ssl.
for _nfdir in "$(dirname "$0")/net" "$(dirname "$0")/../net" "$(dirname "$0")/../../net" \
	"/Library/Application Support/Acer5920G/net" "/Library/Application Support/XPSSMC/net" "/Library/Application Support/LegacySMC/net"; do
	if [ -f "$_nfdir/netfetch.sh" ]; then . "$_nfdir/netfetch.sh"; nf_init "$_nfdir" || :; break; fi
done
unset _nfdir
HERE=$(cd "$(dirname "$0")" && pwd)
# sd-icons (1530j): an SD-card stick's installers get the SD picker icon (sd-flavour.sh touches SD-card volumes only,
# never mounts or unmounts); run while the stick's volumes are still mounted, before the final unmount
sd_flavour() {
    local f="$HERE/sd-flavour.sh"
    [ -f "$f" ] || f="$HERE/Extras/sd-flavour.sh"      # where the package keeps it
    [ -f "$f" ] || return 0
    if [ "$(id -u)" = 0 ]; then bash "$f"; else sudo bash "$f"; fi 2>&1 | while IFS= read -r l; do logf "$l"; done
    return 0
}
DEVDIR=${EFI5920G_DEVDIR:-/dev}
DARWIN=${EFI5920G_DARWIN:-$(uname -r | cut -d. -f1)}
CACHE=${EFI5920G_CACHE:-$HOME/Downloads/5920G-macOS-installers}
DRY=${EFI5920G_DRYRUN:-}
UA='InternetRecovery/1.0'
CATALOG='https://swscan.apple.com/content/catalogs/others/index-26-15-14-13-12-10.16-10.15-10.14-10.13-10.12-10.11-10.10-10.9-mountainlion-lion-snowleopard-leopard.merged-1.sucatalog'
export COPYFILE_DISABLE=1
ATTACHED=""          # images this script attached (detached at exit)
TMPD=$(mktemp -d /tmp/5920g-usb.XXXXXX) || exit 1

# 1530 (owner: never for a hackintosh; as menubar/mon_names.h): what this machine is called in user text
osname() {         # s9: Apple's name for a release: Mac OS X to 10.7, OS X 10.8 - 10.11, macOS 10.12 and later
	case "$1" in 10.[0-7]|10.[0-7].*) echo "Mac OS X $1" ;; 10.[89]|10.[89].*|10.1[01]|10.1[01].*) echo "OS X $1" ;;
	''|Darwin*) echo "Mac OS X${1:+ }$1" ;; *) echo "macOS $1" ;; esac; }
this_name() {        # this_name [lower]: This Laptop / This Hackintosh / This PC, "This Mac" on a real Mac; 1 in 40 a nickname
	if [ -z "${THIS_KIND:-}" ]; then
		if ioreg -lp IODeviceTree -d 3 2>/dev/null | grep '"firmware-vendor"' | tr 'A-F' 'a-f' | grep -q '4100700070006c006500' \
		   && ! ioreg -rc VirtualSMC 2>/dev/null | grep -q VirtualSMC && ! ioreg -rc FakeSMC 2>/dev/null | grep -q FakeSMC \
		   && ! ioreg -rc SMC5920G 2>/dev/null | grep -q SMC5920G; then THIS_KIND=mac
		elif ioreg -rc AppleSmartBattery 2>/dev/null | grep -q AppleSmartBattery || ioreg -rc SMC5920G 2>/dev/null | grep -q SMC5920G; then THIS_KIND=laptop
		else THIS_KIND=hack; fi
		THIS_EGG=""
		[ "$THIS_KIND" = laptop ] && [ $((RANDOM % 40)) = 0 ] && case $((RANDOM % 4)) in
			0) THIS_EGG="This HackBook" ;; 1) THIS_EGG="This HackBook Pro" ;; 2) THIS_EGG="This Thick Boi" ;; *) THIS_EGG="Lappy" ;; esac
	fi
	n="This Hackintosh"; [ "$THIS_KIND" = laptop ] && n="This Laptop"; [ "$THIS_KIND" = mac ] && n="This Mac"
	[ -n "$THIS_EGG" ] && n=$THIS_EGG
	[ "${1:-}" = lower ] && case $n in Lappy) ;; *) n="this ${n#This }" ;; esac
	echo "$n"
}
# 19 Nov: everything said, every warning, every failed download and every command run on the stick also goes to
# ~/Library/Logs/XPSSMC-make-installer-usb.log (collect-boot-logs picks it up)
LOGF=${EFI5920G_USBLOG:-$HOME/Library/Logs/XPSSMC-make-installer-usb.log}
mkdir -p "$(dirname "$LOGF")" 2>/dev/null
logf() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOGF" 2>/dev/null; }
say()  { echo "$*"; logf "$*"; }
die()  { echo; echo "ERROR: $*"; echo; logf "ERROR: $*"; exit 1; }
warn() { echo "  ! $*"; logf "! $*"; }
# 17 Dec (deep2 b, macOS 26: "Killed: 9" in 4 of 5 runs): a step that a signal ended is said as "signal N" (exit status
# 128 + N: 9 = SIGKILL, from our own stop_run, a with_timeout, the app's Stop, or macOS itself), with what it was
sig_note() {         # sig_note rc what: logs (and says) the signal that ended a step; rc unchanged
    [ "${1:-0}" -gt 128 ] 2>/dev/null && [ "$1" -lt 160 ] && say "  ! $2 was ended by signal $(($1 - 128))$([ "$1" = 137 ] && echo ' (SIGKILL)') (exit $1)."
    return 0
}
run()  {             # commands that write to the stick: shown instead of run with EFI5920G_DRYRUN=1
    local rc
    if [ -n "$DRY" ]; then echo "  [dry run] $*"; return 0; fi
    logf "run: $*"
    "$@"; rc=$?
    [ $rc = 0 ] || { logf "run: exit $rc: $1 $2"; sig_note $rc "$1 $2"; }
    return $rc
}
# 2.8: for the window app (USB Installer Maker.app): "P <percent> <step>" lines and, while a download runs,
# "D <bytes so far> <total or 0> <file>" every 2 s in EFI5920G_PROGRESS; curl's own bar stays out of the output there
PROGF=${EFI5920G_PROGRESS:-}
prog() { [ -n "$PROGF" ] && echo "P $1 $2" >> "$PROGF"; return 0; }
CURLP=--progress-bar; [ -n "$PROGF" ] && CURLP=-sS
DLTOT=0
dl_watch() { while :; do sleep 2; echo "D $(wc -c < "$1" 2>/dev/null | tr -d ' ') ${2:-0} $3" >> "$PROGF"; done; }
curl_dl() {          # curl_dl url out [curl options]: one resumable download (curl -fL -C -), progress for the app
    local u=$1 o=$2 w="" rc
    shift 2
    if [ -n "$PROGF" ]; then dl_watch "$o" "$DLTOT" "$(basename "$o")" & w=$!; fi
    curl -fL $CURLP "$@" -C - -o "$o" "$u"; rc=$?
    [ -n "$w" ] && { kill "$w" 2>/dev/null; wait "$w" 2>/dev/null; }
    return $rc
}
need_sudo() { [ -n "$DRY" ] && return 0; sudo -n true 2>/dev/null && return 0; echo "Erasing and writing the stick needs your administrator password (asked once):"; sudo -v; }

# ---------------------------------------------------------------- menus (the engine of install-efi.command)
# pick "Title" default "option 1" "option 2" ...   -> PICK = 1..n, or 0 for back
# An option may be "Name|explanation": the list shows the name, the explanation is shown for the highlighted line
# (cursor menus) or under the name (numbered menus).
pick_plain() {
    local title=$1 def=$2 i=1 a n
    shift 2
    n=$#
    echo
    echo "$title"
    for a in "$@"; do
        printf '  %2d) %s\n' "$i" "${a%%|*}"
        case $a in *'|'*) printf '        %s\n' "${a#*|}" ;; esac
        i=$((i + 1))
    done
    printf '   0) %s\n' "${BACKLBL:-Back}"
    while :; do
        if [ -n "$def" ]; then printf 'Choice [Enter = %s]: ' "$def"; else printf 'Choice: '; fi
        read -r a || exit 1
        [ -z "$a" ] && a=$def
        case $a in
            ''|*[!0-9]*) continue ;;
        esac
        if [ "$a" -ge 0 ] && [ "$a" -le "$n" ]; then
            PICK=$a
            return 0
        fi
    done
}

yesno_plain() {      # yesno "Question" -> 0 for yes
    local a
    printf '%s Type y for yes, or press Return for no: ' "$1"
    read -r a || exit 1
    case $a in y|Y|yes|YES|Yes) return 0 ;; esac
    return 1
}

# ---------------------------------------------------------------- menus
# Cursor-key menus when stdin and stdout are a terminal that tput knows; numbered menus otherwise.
# bash 3.2 (Mac OS X 10.5 - macOS 27): read -s -n 1 and integer -t only, no associative arrays.
TUI=""
if [ -t 0 ] && [ -t 1 ] && [ -z "$EFI5920G_PLAIN" ] && [ "${TERM:-dumb}" != dumb ] && tput cols >/dev/null 2>&1; then
    TUI=1
    ESC=$(printf '\033')
    T_REV=$(tput rev 2>/dev/null);  [ -n "$T_REV" ] || T_REV="${ESC}[7m"
    T_BOLD=$(tput bold 2>/dev/null); [ -n "$T_BOLD" ] || T_BOLD="${ESC}[1m"
    T_OFF=$(tput sgr0 2>/dev/null);  [ -n "$T_OFF" ] || T_OFF="${ESC}[0m"
    T_HIDE=$(tput civis 2>/dev/null)
    T_SHOW=$(tput cnorm 2>/dev/null)
fi

trunc() {       # trunc "text" width: one screen line, never wraps (the menus redraw by moving the cursor up)
    local s=$1 m=$2
    [ "$m" -lt 4 ] && m=4
    if [ ${#s} -gt "$m" ]; then printf '%s…' "${s:0:$((m - 1))}"; else printf '%s' "$s"; fi
}

wrap2() {       # wrap2 "text" width -> W1, W2: two screen lines, broken at a space where there is one
    local t=$1 m=$2 c
    if [ ${#t} -le "$m" ]; then W1=$t; W2=""; return 0; fi
    c=$m
    while [ $c -gt $((m / 2)) ] && [ "${t:$c:1}" != " " ]; do c=$((c - 1)); done
    [ "${t:$c:1}" = " " ] || c=$m
    W1=${t:0:$c}
    W2=${t:$c}
    W2=${W2# }
}

readkey() {     # KEY = up down left right pgup pgdn home end enter space esc back digit char other; KEYCH = the character
    local k="" k2="" k3="" k4=""
    KEYCH=""
    IFS= read -rsn1 k || exit 1
    case "$k" in
        "$ESC")
            IFS= read -rsn1 -t 1 k2
            case "$k2" in
                "["|O)
                    IFS= read -rsn1 -t 1 k3
                    case "$k3" in
                        A) KEY=up ;; B) KEY=down ;; C) KEY=right ;; D) KEY=left ;; H) KEY=home ;; F) KEY=end ;;
                        1|4|5|6)
                            IFS= read -rsn1 -t 1 k4
                            case "$k3" in 1) KEY=home ;; 4) KEY=end ;; 5) KEY=pgup ;; 6) KEY=pgdn ;; esac ;;
                        *) KEY=other ;;
                    esac ;;
                *) KEY=esc ;;
            esac ;;
        "") KEY=enter ;;
        " ") KEY=space ;;
        $(printf '\177')|$(printf '\010')) KEY=back ;;
        [0-9]) KEY=digit; KEYCH=$k ;;
        *) KEY=char; KEYCH=$k ;;
    esac
}

# pick_tui "Title" default "option 1" ... -> PICK = 1..n, or 0 for back (same contract as pick_plain)
pick_tui() {
    local title=$1 def=$2 n i sel top h w rows cols drawn=0 lbl num d2 v
    shift 2
    n=$#
    local -a it hn
    for v in "$@"; do
        it[${#it[@]}]=${v%%|*}
        case $v in *'|'*) hn[${#hn[@]}]=${v#*|} ;; *) hn[${#hn[@]}]="" ;; esac
    done
    local N=$((n + 1))                      # line N is "Back"
    sel=1
    case "$def" in ''|*[!0-9]*) ;; *) [ "$def" -ge 1 ] && [ "$def" -le "$n" ] && sel=$def ;; esac
    rows=$(tput lines 2>/dev/null); cols=$(tput cols 2>/dev/null)
    case "$rows" in ''|*[!0-9]*) rows=24 ;; esac
    case "$cols" in ''|*[!0-9]*) cols=80 ;; esac
    h=$((rows - 9)); [ $h -lt 4 ] && h=4; [ $h -gt $N ] && h=$N
    w=$((cols - 9)); [ $w -lt 20 ] && w=20
    top=1
    printf '%s' "$T_HIDE"
    echo
    while :; do
        [ $sel -lt $top ] && top=$sel
        [ $sel -ge $((top + h)) ] && top=$((sel - h + 1))
        [ $drawn -gt 0 ] && printf '\033[%dA' "$drawn"
        drawn=0
        printf '\r\033[K%s%s%s\n' "$T_BOLD" "$(trunc "$title" $((cols - 2)))" "$T_OFF"; drawn=$((drawn + 1))
        if [ $top -gt 1 ]; then printf '\r\033[K      ^ %d more\n' $((top - 1)); else printf '\r\033[K\n'; fi; drawn=$((drawn + 1))
        i=$top
        while [ $i -lt $((top + h)) ]; do
            if [ $i -eq $N ]; then num="  "; lbl="<- ${BACKLBL:-Back}"; else num=$(printf '%2d' $i); lbl=$(trunc "${it[$((i - 1))]}" $w); fi
            if [ $i -eq $sel ]; then
                printf '\r\033[K %s> %s  %s %s\n' "$T_REV" "$num" "$lbl" "$T_OFF"
            else
                printf '\r\033[K   %s  %s\n' "$num" "$lbl"
            fi
            drawn=$((drawn + 1)); i=$((i + 1))
        done
        if [ $((top + h - 1)) -lt $N ]; then printf '\r\033[K      v %d more\n' $((N - top - h + 1)); else printf '\r\033[K\n'; fi; drawn=$((drawn + 1))
        # the explanation of the highlighted line, or its full text if the list had to shorten it (two lines)
        if [ $sel -eq $N ]; then lbl=""; else lbl=${hn[$((sel - 1))]}; [ -n "$lbl" ] || lbl=${it[$((sel - 1))]}; fi
        if [ -n "${hn[$((sel - 1))]}" ] && [ $sel -ne $N ] || [ ${#lbl} -gt $w ]; then
            wrap2 "$lbl" $((cols - 4))
            printf '\r\033[K   %s\n' "$W1"
            printf '\r\033[K   %s\n' "$(trunc "$W2" $((cols - 4)))"
        else
            printf '\r\033[K\n\r\033[K\n'
        fi
        drawn=$((drawn + 2))
        printf '\r\033[K   %s%s%s\n' "$T_BOLD" "$(trunc "Up/Down move   Enter select   Esc/Left back   number = jump" $((cols - 4)))" "$T_OFF"; drawn=$((drawn + 1))
        readkey
        case $KEY in
            up)    if [ $sel -gt 1 ]; then sel=$((sel - 1)); else sel=$N; fi ;;
            down)  if [ $sel -lt $N ]; then sel=$((sel + 1)); else sel=1; fi ;;
            pgup)  sel=$((sel - h)); [ $sel -lt 1 ] && sel=1 ;;
            pgdn)  sel=$((sel + h)); [ $sel -gt $N ] && sel=$N ;;
            home)  sel=1 ;;
            end)   sel=$N ;;
            enter|right|space) break ;;
            left|esc|back) sel=$N; break ;;
            digit)
                v=$KEYCH; d2=""
                if [ $n -ge 10 ]; then IFS= read -rsn1 -t 1 d2; case "$d2" in [0-9]) v=$v$d2 ;; *) d2="" ;; esac; fi
                v=$((10#$v))
                if [ $v -eq 0 ]; then sel=$N; elif [ $v -le $n ]; then sel=$v; fi ;;
            char)
                case "$KEYCH" in
                    k|K) if [ $sel -gt 1 ]; then sel=$((sel - 1)); else sel=$N; fi ;;
                    j|J) if [ $sel -lt $N ]; then sel=$((sel + 1)); else sel=1; fi ;;
                    q|Q) sel=$N; break ;;
                esac ;;
        esac
    done
    printf '%s' "$T_SHOW"
    if [ $sel -eq $N ]; then PICK=0; echo "   Chosen: ${BACKLBL:-Back}"; else PICK=$sel; echo "   Chosen: $(trunc "${it[$((sel - 1))]}" $w)"; fi
    return 0
}

yesno_tui() {   # yesno_tui "Question" -> 0 for yes; default No
    local q=$1 sel=0 cols
    cols=$(tput cols 2>/dev/null); case "$cols" in ''|*[!0-9]*) cols=80 ;; esac
    echo "$q"
    printf '%s' "$T_HIDE"
    while :; do
        if [ $sel -eq 1 ]; then
            printf '\r\033[K   [ No ]   %s[ Yes ]%s     Left/Right or y/n, Enter' "$T_REV" "$T_OFF"
        else
            printf '\r\033[K   %s[ No ]%s   [ Yes ]     Left/Right or y/n, Enter' "$T_REV" "$T_OFF"
        fi
        readkey
        case $KEY in
            left|right|up|down|space) sel=$((1 - sel)) ;;
            enter) break ;;
            esc|back) sel=0; break ;;
            char) case "$KEYCH" in y|Y) sel=1; break ;; n|N|q|Q) sel=0; break ;; esac ;;
        esac
    done
    printf '%s\r\033[K' "$T_SHOW"
    if [ $sel -eq 1 ]; then echo "   Chosen: Yes"; return 0; fi
    echo "   Chosen: No"
    return 1
}

# 19 Nov: batch mode for the window app (USB Installer Maker.app): EFI5920G_BATCH=1 with EFI5920G_BATCH_REL=<release id>,
# EFI5920G_BATCH_SRC=download|recovery|<path>, EFI5920G_BATCH_DISK=diskN, EFI5920G_BATCH_CONFIRM=diskN (the erase
# confirmation). Menus take their default, yes/no questions answer no. EFI5920G_LIST=1 prints what there is to choose
# from (REL| / SRC| / DISK| lines) and exits.
# 2 Dec (owner in the app): EFI5920G_BATCH_REL
# takes a comma list ("10.6,10.7"), EFI5920G_BATCH_SRC a "|" list in the same order (one source each; a single source
# is used for every release). They must share one EFI tree, as in the Terminal menus; one partition each, as there.
# EFI5920G_LAPTOP=<profile id> | auto (the laptop this runs on, by install-efi's own detection; else the 5920G).
# EFI5920G_LIST also prints L|<id>|<name>|<family> per laptop profile (install-efi's list, picker order),
# D|<id detected here or empty> and FIT|<MB>|<installers> (EFI5920G_LIST_MB, else each listed disk's size).
# GRP|<release id>|<class>: releases with the same class may share one stick (grp_class, from group_tree).
# EFI5920G_PROGRESS lines name the installer as "(n of N)".
BATCH=${EFI5920G_BATCH:-}
# 10 Dec 1529v3 (owner): EFI5920G_NO_OPENCORE=1
# writes a plain Apple installer stick that a genuine Intel Mac starts from by holding Option: the same disk checks,
# erase, installer copies and one partition per installer (GUID + Journaled HFS+), but no OpenCore, nothing in the EFI
# partition, no OpenDuet / boot0 boot code and no installer changes (no Leopard check removal, no diag script).
# Refused before anything is erased: recovery images (OpenCore starts those) and installer volumes without an Intel
# boot.efi (PowerPC-only 10.4 / 10.5 discs). Any mix of releases may share the stick (no EFI to agree on).
NOOC=${EFI5920G_NO_OPENCORE:-}; [ "$NOOC" = 1 ] || NOOC=""
EXPANDED=""                          # 32: the kept expansion of an installer package (from_pkg)
LISTONLY=${EFI5920G_LIST:-}
# 1530j: a list query (EFI5920G_LIST) is never an "earlier run": run_pids skips pids with this marker
[ -n "$LISTONLY$EFI5920G_DISTRO_INFO" ] && mkdir "/tmp/5920g-usb-list.$$" 2>/dev/null && trap 'rmdir "/tmp/5920g-usb-list.$$" 2>/dev/null' EXIT   # mkdir: fails on anything already there, never follows a link
pick()  {
    if [ -n "$BATCH$LISTONLY" ]; then PICK=${2:-1}; [ -n "$PICK" ] || PICK=1; echo "  [$1: $PICK]"; return 0; fi
    if [ -n "$TUI" ]; then pick_tui "$@"; else pick_plain "$@"; fi
}
ask_env() {        # ask_env KEY: 0 yes / 1 no from EFI5920G_ANSWER_<KEY>=yes|no, else 2 (EFI5920G_PRESET_ANYWAY=1 = ANSWER_ANYWAY)
	local k=$1 a=; case "$k" in ''|*[!A-Z_]*) return 2 ;; esac
	eval "a=\${EFI5920G_ANSWER_$k}"; [ "$k" = ANYWAY ] && [ -z "$a" ] && [ "$EFI5920G_PRESET_ANYWAY" = 1 ] && a=yes
	case "$a" in yes|YES|Yes|1) return 0 ;; no|NO|No|0) return 1 ;; esac; return 2; }
ask_preset() {     # ask_preset "Question" KEY: answers from the environment when set (said in the output), else 2
	ask_env "$2"; case $? in 0) echo "$1 Yes (EFI5920G_ANSWER_$2)."; return 0 ;; 1) echo "$1 No (EFI5920G_ANSWER_$2)."; return 1 ;; esac; return 2; }
yesno() {             # yesno "Question" KEY
    ask_preset "$@"; case $? in 0) return 0 ;; 1) return 1 ;; esac
    if [ -n "$BATCH$LISTONLY" ]; then echo "@@ASK${2:+ $2} $1"; echo "  [$1: no]"; return 1; fi
    if [ -n "$TUI" ]; then yesno_tui "$@"; else yesno_plain "$@"; fi
}

menu() { pick "$@"; }    # menu "Title" default "Name|hint" ... -> PICK (0 = back)
askpath() {          # askpath "prompt" -> APATH (drag and drop from Finder works: quotes and \ escapes removed)
    local a
    printf '%s\n> ' "$1"
    read -r a || exit 1
    a=$(printf '%s' "$a" | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' -e "s/^'\(.*\)'\$/\1/" -e 's/^"\(.*\)"$/\1/' -e 's/\\\(.\)/\1/g')
    case $a in "~/"*) a="$HOME/${a#\~/}" ;; esac
    APATH=$a
}

# ---------------------------------------------------------------- releases
# id | name | group | darwin | full installer method | Apple source | recovery board | recovery MLB | recovery os
# group: tig (TIGER tree, 32-bit), leo (LEOPARD tree), uni (EFI/ only: 10.6, 10.7), ml (10.8 - 10.11: EFI/ or MOUNTAINLION-ELCAPITAN), st (SIERRA-TAHOE)
# method: volume (the image is itself a bootable installer volume: asr restore), esd (BaseSystem.dmg + Packages from
#         InstallESD.dmg, the pre-createinstallmedia way, any host), app (createinstallmedia; a 10.13 - 10.15
#         catalog download is written as "ss": BaseSystem + SharedSupport, any host)
# Recovery boards / MLBs: OpenCorePkg Utilities/macrecovery/recovery_urls.txt.
REL=(
"15|macOS 15 Sequoia|st|24|app|catalog|Mac-7BA5B2D9E42DDD94|00000000000000000|default"
"26|macOS 26 Tahoe|st|25|app|catalog|Mac-CFF7D910A743CAAF|00000000000000000|latest"
)
field() { echo "$1" | cut -d'|' -f"$2"; }     # field "record" n
rel_of() { local r; for r in "${REL[@]}"; do [ "$(field "$r" 1)" = "$1" ] && { echo "$r"; return 0; }; done; return 1; }

# ---------------------------------------------------------------- host abilities
HTTPS=""
https_ok() {         # curl can reach Apple over HTTPS (TLS 1.2: OS X 10.9+); tested once
    local c
    if [ -z "$HTTPS" ]; then     # any HTTP status (swscan's root answers 404) means the TLS handshake worked
        c=$(curl -sS --max-time 20 -o /dev/null -w '%{http_code}' https://swscan.apple.com/ 2>/dev/null)
        case $c in ''|000) HTTPS=no ;; *) HTTPS=yes ;; esac
    fi
    [ "$HTTPS" = yes ]
}
free_mb() { df -k "$1" 2>/dev/null | awk 'NR==2{print int($4 / 1024)}'; }
kb() { du -sk "$1" 2>/dev/null | awk '{ n = $1 } END { print n + 0 }'; }      # 0 for a missing file
dinfo() { diskutil info "$1" 2>/dev/null | sed -n "s|^ *$2: *||p" | head -1 |
    awk '{ o = ""; p = ""; for (i = 1; i <= NF; i++) { if ($i != p) o = o (o == "" ? "" : " ") $i; p = $i } print o }'; }   # 26 Nov: "SanDisk SanDisk 3.2 Gen1" -> one SanDisk
mnt_of() { dinfo "$1" 'Mount Point'; }
dbytes() {           # dbytes diskN[sM]: its size in bytes. diskutil says "(N Bytes)" on 10.6+, "(N B)" on 10.5 and only
    local b          # "74.5 GB" on 10.4: there it is the "Size" of that IOMedia node in ioreg
    b=$(diskutil info "$1" 2>/dev/null | sed -n 's/.*Size:.*(\([0-9][0-9]*\) B.*/\1/p' | head -1)
    [ -n "$b" ] || b=$(ioreg -lw0 -c IOMedia 2>/dev/null | awk -v b="$1" '
        /\+-o /{ if (n == b && x != "") { print x; d = 1; exit } n = ""; x = ""; next }
        /"BSD Name" = "/{ s = $0; sub(/.*"BSD Name" = "/, "", s); sub(/".*/, "", s); n = s }
        /"Size" = [0-9]/{ s = $0; sub(/.*"Size" = /, "", s); sub(/[^0-9].*/, "", s); x = s }
        END { if (!d && n == b && x != "") print x }')
    echo "$b"
}
# sd1 (10 Dec, SD-CARD-SPEC 2): a card in a built-in SDHCI / PCIe reader or an Apple SDXC slot. Those say Internal and
# Removable, so they count as external targets here. diskutil's protocol first, then the driver above the media in ioreg.
sd_disk() {
    case "$(dinfo "$1" 'Protocol')" in SD*|Secure\ Digital*) return 0 ;; esac
    ioreg -w0 -t -l -c IOMedia 2>/dev/null | awk -v b="\"BSD Name\" = \"$1\"" '/[+]-o /{o=$0} index($0, b){print o; exit}' \
    | grep -q -E 'IOSDHCIBlockDevice|VoodooSDHC|AppleSDXC|RealtekSDXC|RealtekCardReader|Sinetek_rtsx|SDDisk'
}
# usbmaker-1, usbmaker-3 (26 Dec logs, 10.9.5): good images were called damaged. Cause: the extras' Spotlight job wrote
# "UUID=... hfs rw,nobrowse" in /etc/fstab for the volume in the image (spotlight.log 14:08:17), a read-only image cannot be
# mounted "rw", and every later opening failed ("diskarbitrationd: unable to mount /dev/disk3s3", 14:08:59). The job is
# fixed too, but the rules are still there on systems with the older extras. So: an image that is open already is used as it is
# (and never closed here), a refused volume is mounted read-only straight from its device, and all of it is tried three times.
open_image() {       # open_image file -> "device<tab>first mount point (or empty)" for each open copy of that image
    local d p m
    hdiutil info 2>/dev/null | awk '
        function out() { if (p != "" && d != "") print d "\t" p "\t" m }
        /^image-path/ { out(); p = $0; sub(/^image-path *: */, "", p); d = ""; m = ""; next }
        /^\/dev\/disk/ { if (d == "") d = $1
                         if (m == "" && match($0, /\t\/.*$/)) { m = substr($0, RSTART + 1); sub(/^.*\t/, "", m); sub(/[ \t]+$/, "", m) } }
        END { out() }' | while IFS= read -r p; do
        d=${p%%	*}; p=${p#*	}; m=${p#*	}; p=${p%%	*}
        [ "$p" -ef "$1" ] && printf '%s\t%s\n' "${d#/dev/}" "$m"
    done
}
attach_raw() {       # attach_raw image: the image without its volumes, then its HFS volume mounted here, past /etc/fstab
    local out v m
    out=$(hdiutil attach -nomount -noverify -noautoopen -readonly "$1" 2>/dev/null) || return 1
    ATT_DEV=$(echo "$out" | awk 'NR==1{print $1}' | sed 's|/dev/||')
    [ -n "$ATT_DEV" ] || return 1
    case " $ATTACHED " in *" $ATT_DEV "*) ;; *) ATTACHED="$ATT_DEV $ATTACHED" ;; esac
    for v in $(echo "$out" | awk '/^\/dev\/disk/ && (/Apple_HFS/ || NF == 1) { sub(/^\/dev\//, "", $1); print $1 }'); do
        m="$TMPD/open-$v/$(basename "$1")"; mkdir -p "$m"
        if $SUDOK mount -t hfs -o ro "/dev/$v" "$m" 2>>"$TMPD/attach.err"; then
            ATT_MP=$m; printf '%s\t%s\t%s\n' "$ATT_DEV" "$m" "$1" >> "$TMPD/raws"
            logf "$(basename "$1"): mounted /dev/$v directly"; return 0
        fi
        rmdir "$m" "$TMPD/open-$v" 2>/dev/null
    done
    return 1
}
attach() {           # attach image -> ATT_MP (first mounted volume), ATT_DEV; read-only, not in Finder
    local out n=1 d m
    if [ -f "$TMPD/raws" ]; then                       # opened that way earlier in this run: still there?
        while IFS='	' read -r d m out; do
            [ "$out" -ef "$1" ] || continue
            case "$(df "$m" 2>/dev/null | awk 'NR == 2 { print $1 }')" in "/dev/$d"|"/dev/${d}s"*) ATT_DEV=$d; ATT_MP=$m; return 0 ;; esac
        done < "$TMPD/raws"
    fi
    while :; do
        ATT_DEV=""; ATT_MP=""
        # s9: hdiutil's own error goes to the log and the screen (it decides the verdict)
        if out=$(hdiutil attach -nobrowse -noverify -noautoopen -readonly "$1" 2>"$TMPD/attach.err"); then
            ATT_DEV=$(echo "$out" | awk 'NR==1{print $1}' | sed 's|/dev/||')
            ATT_MP=$(echo "$out" | awk -F'\t' '$NF ~ /^\// {print $NF}' | sed 's/[[:space:]]*$//' | head -1)
            [ -n "$ATT_DEV" ] && ATTACHED="$ATT_DEV $ATTACHED"
            [ -n "$ATT_MP" ] && return 0
            echo "attached, but no volume mounted" > "$TMPD/attach.err"
        fi
        logf "opening $(basename "$1"), try $n: $(tr '\n' ' ' < "$TMPD/attach.err" 2>/dev/null)"
        open_image "$1" > "$TMPD/open"
        while IFS='	' read -r d m; do
            if [ -n "$m" ] && [ -d "$m" ]; then
                ATT_DEV=$d; ATT_MP=$m
                say "  $(basename "$1") is open already: using $m."
                return 0
            fi
        done < "$TMPD/open"
        while IFS='	' read -r d m; do         # open without a volume: that copy is closed (not by force), then opened again
            [ -z "$m" ] && hdiutil detach "/dev/$d" >/dev/null 2>&1 && ATTACHED=$(printf '%s\n' $ATTACHED | grep -vx "$d" | tr '\n' ' ')
        done < "$TMPD/open"
        attach_raw "$1" && return 0
        [ $n -ge 3 ] && break
        n=$((n + 1)); sleep 3
    done
    ATT_DEV=""; ATT_MP=""
    warn "Could not open $(basename "$1"): $(tr '\n' ' ' < "$TMPD/attach.err" 2>/dev/null)"
    return 1
}
cleanup() {
    local d rc=$?
    rmdir "/tmp/5920g-usb-list.$$" 2>/dev/null   # 1530j list-run marker
    [ $rc != 0 ] && logf "exit $rc$([ $rc -gt 128 ] && echo " (signal $((rc - 128)))")"   # deep2 b: how this run ended
    # 2 Dec (FIX-LIST A15, owner's pmset log: an asr held NoIdleSleep for 2 h 08 m): a run that stops (an error, the
    # app's Stop, Ctrl-C) while asr writes no longer leaves asr behind, still holding the Mac awake (sudo passes the
    # TERM on to asr)
    if [ -n "$ASRPID" ] && kill -0 "$ASRPID" 2>/dev/null; then
        sudo -n pkill -TERM -P "$ASRPID" 2>/dev/null          # asr itself (sudo's child), then sudo
        sudo -n kill -TERM "$ASRPID" 2>/dev/null || kill -TERM "$ASRPID" 2>/dev/null
    fi
    for d in $ATTACHED; do hdiutil detach "/dev/$d" -force >/dev/null 2>&1; done
    [ -n "$CARRYPID" ] && { kill "$CARRYPID" 2>/dev/null; wait "$CARRYPID" 2>/dev/null; }
    [ -n "$ADDING" ] && { let_go "$TMPD/dmg"; let_go "$ADDING"; rm -rf "$ADDING"; }
    rm -rf "$TMPD"
    if [ "$(id -u)" = 0 ] && [ -n "$SUDO_UID" ] && [ "$SUDO_UID" != 0 ]; then     # run with sudo (which keeps HOME):
        [ -d "$CACHE" ] && chown -R "$SUDO_UID:${SUDO_GID:-20}" "$CACHE" 2>/dev/null   # the downloads stay the user's
    fi
}
ASRPID=""
trap cleanup EXIT
STICK_OK=""; ADDING=""; CARRYPID=""     # usbmaker-1: set once the stick itself is finished / the unfinished copy on Extra Data
stopped() {
    echo
    if [ -n "$STICK_OK" ]; then echo "Stopped. The stick itself is finished: only the extra copy on Extra Data was left out. Eject it before you pull it out."
    else echo "Stopped. The downloads are kept; a stick that was being written has to be made again."; fi
    logf "stopped: INT or TERM received${STICK_OK:+ (the stick was finished)}"
    exit 1
}
trap stopped INT TERM

# 21 Nov 04:24 (owner, screenshots): USB Installer Maker.app runs this script as root in the
# background, so closing the window left the 03:56 run going while the next one partitioned the same stick ("OS X
# Install ESD 1" / "OS X Base System 1": the first run's images were still attached). Each run now writes
# $TMPD/run ("pid start disk"); before anything is touched an earlier run still going is found by its process
# (earlier versions too), and stopped (the window app: after its erase confirmation; Terminal: asked) when it writes
# the same stick or nobody can tell which; one writing another stick is left alone and this run stops instead.
# EFI5920G_STOP=1 stops every run (the app's Stop button) and detaches the images they left attached.
run_pids() {         # run_pids -> the top process of every OTHER run of this script (own ancestors and subshells left out)
    ps -axww -o pid=,ppid=,uid=,command= 2>/dev/null | awk -v me=$$ '
        { p = $1; pp[p] = $2; uid[p] = $3; c = $0; sub(/^ *[0-9]+ +[0-9]+ +[0-9]+ +/, "", c)
          if (c ~ /^(\/bin\/)?bash .*make-installer-usb\.command/) isr[p] = 1 }
        END {
            a = me; n = 0
            while (a != "" && a + 0 > 1 && n++ < 64) { anc[a] = 1; a = pp[a] }
            for (p in isr) {
                if (p in anc) continue
                q = pp[p]; mine = 0; top = 1; n = 0
                while (q != "" && q + 0 > 1 && n++ < 64) { if (q == me) { mine = 1; break }; if (q in isr) top = 0; q = pp[q] }
                if (!mine && top && system("m=/tmp/5920g-usb-list." p "; [ -d $m ] && [ ! -L $m ] && [ \"$(stat -f %u $m)\" = " uid[p] " ]") != 0) print p
            }
        }'
}
run_disk() {         # run_disk pid -> the stick that run writes ("" = not known: an older version, or still at its menus)
    local f
    for f in /tmp/5920g-usb.*/run /private/tmp/5920g-usb.*/run; do
        [ -f "$f" ] && [ "$(awk '{ print $1 }' "$f" 2>/dev/null)" = "$1" ] && { awk '{ print $3 }' "$f"; return 0; }
    done
}
run_desc() { ps -axo pid=,ppid= 2>/dev/null | awk -v r="$1" '{ pp[$1] = $2 } END { for (p in pp) { q = pp[p]; n = 0
                while (q != "" && q + 0 > 1 && n++ < 64) { if (q == r) { print p; break }; q = pp[q] } } }'; }
SUDOK=sudo; [ "$(id -u)" = 0 ] && SUDOK=""
stop_run() {         # stop_run pid: its commands (cp, asr, hdiutil ...) first, then the script, whose exit detaches its images
    local p=$1 k d n=0
    d=$(run_desc "$p")
    say "  Stopping the earlier stick run (process $p, started $(ps -o lstart= -p "$p" 2>/dev/null | sed 's/^ *//'))…"
    $SUDOK kill -TERM $d "$p" 2>/dev/null
    # 17 Dec (deep2 b; 3 Dec log: "Stopped." then "line 397: ... Killed: 9  exit 1"): 15 s was shorter than the stopped
    # run's own clean-up (its EXIT trap: hdiutil detach -force of every image it attached, chown -R of the download
    # cache), so it was SIGKILLed half-way, left images attached and reported "Killed: 9". Now it gets 120 s; SIGKILL
    # only for what is still there then, and that is said.
    while ps -p "$p" >/dev/null 2>&1 && [ $n -lt 120 ]; do sleep 1; n=$((n + 1)); done
    for k in $(run_desc "$p") "$p"; do
        ps -p "$k" >/dev/null 2>&1 || continue
        logf "stop_run: process $k ($(ps -o command= -p "$k" 2>/dev/null | cut -c1-80)) still there $n s after TERM: SIGKILL"
        $SUDOK kill -KILL "$k" 2>/dev/null
    done
    sleep 1
    ps -p "$p" >/dev/null 2>&1 && warn "Process $p does not stop: probably a copy waiting on a stick that was pulled out. Plug the stick back in, or restart, then try again."
    return 0
}
stale_images() {     # images earlier runs attached and left (their expanded-* / temp files, and the BaseSystem inside)
    hdiutil info 2>/dev/null | awk '
        /^image-path/ { b++; sub(/^image-path *: */, ""); img[b] = $0; next }
        /^\/dev\/disk/ { if (b && !(b in dev)) { d = $1; sub(/^\/dev\//, "", d); dev[b] = d }
                         if (b) { m = $0; if (sub(/^.*\t\/Volumes\//, "/Volumes/", m)) { sub(/[ \t]+$/, "", m); mps[b] = mps[b] "\n" m } } }
        END {
            for (i = 1; i <= b; i++) if (img[i] ~ /\/5920G-macOS-installers\/expanded-[^\/]+\// || img[i] ~ /^(\/private)?\/tmp\/5920g-usb\./) ours[i] = 1
            do { more = 0
                 for (i = 1; i <= b; i++) if (!(i in ours)) for (j in ours) { n = split(mps[j], a, "\n")
                     for (k = 2; k <= n; k++) if (index(img[i], a[k] "/") == 1) { ours[i] = 1; nest[i] = 1; more = 1 } }
            } while (more)
            for (i = 1; i <= b; i++) if ((i in ours) && (i in nest) && dev[i] != "") print dev[i]
            for (i = 1; i <= b; i++) if ((i in ours) && !(i in nest) && dev[i] != "") print dev[i]
        }'
}
detach_stale() {
    local d
    for d in $(stale_images); do
        case " $ATTACHED " in *" $d "*) continue ;; esac
        logf "detaching $d (left attached by an earlier run)"
        hdiutil detach "/dev/$d" -force >/dev/null 2>&1 || $SUDOK hdiutil detach "/dev/$d" -force >/dev/null 2>&1
    done
}
earlier_runs() {     # earlier_runs disk-or-"": an earlier run still going is stopped (same / unknown stick) or this one stops
    local p od others="" a
    for p in $(run_pids); do others="$others $p"; done
    if [ -z "$others" ]; then detach_stale; return 0; fi
    for p in $others; do
        od=$(run_disk "$p")
        if [ -n "$od" ] && [ -n "$1" ] && [ "$od" != "$1" ]; then
            die "an earlier run (process $p) is still writing $od, and only one stick can be made at a time. Wait until it is done, or click Stop in USB Installer Maker."
        fi
        say "An earlier stick run is still going (process $p${od:+, writing $od}), and it would write over this stick."
        if [ -z "$BATCH" ]; then
            printf 'Type STOP to stop it, or press Return to leave it running and quit: '; read -r a || exit 1
            case $a in STOP|stop|Stop) ;; *) die "the earlier run was left running, so this one stops here. Nothing was changed. Wait until it is done, or start again and type STOP" ;; esac
        fi
        stop_run "$p"
    done
    detach_stale
}
# 21 Nov deep pass: what else can make a stick come out wrong on some Mac / stick / release
keep_awake() {       # an hour of writing: the Mac must not idle-sleep (that drops the USB bus mid-copy)
    [ -n "$DRY" ] && return 0
    if command -v caffeinate >/dev/null 2>&1; then caffeinate -i -w $$ >/dev/null 2>&1 &     # 10.8+
    else ( pmset noidle >/dev/null 2>&1 & n=$!; while kill -0 $$ 2>/dev/null; do sleep 10; done; kill $n 2>/dev/null ) & fi
    return 0
}
free_stick() {       # everything of the stick unmounted: its volumes, and APFS containers built on it (10.13+ hosts)
    local c
    [ -n "$DRY" ] && { run diskutil unmountDisk force "$DISK"; return 0; }
    for c in $(diskutil list 2>/dev/null | sed -n 's|^/dev/\(disk[0-9]*\) (synthesized).*|\1|p'); do
        case "$(dinfo "$c" 'APFS Physical Store')" in "${DISK}s"*) logf "unmounting $c (APFS container on $DISK)"; diskutil unmountDisk force "$c" >/dev/null 2>&1 ;; esac
    done
    run diskutil unmountDisk force "$DISK" >/dev/null 2>&1
    return 0
}
HFSU=/System/Library/Filesystems/hfs.fs/Contents/Resources/hfs.util
mount_restored() {   # mount_restored dev asr-source: mounted, even though the copy has the source's volume UUID (which
                     # DiskArbitration refuses while the source is still mounted)
    local dev=$1 sd
    [ -n "$DRY" ] && return 0
    [ -n "$(mnt_of "$dev")" ] && return 0
    with_timeout 60 diskutil mount "$dev" >/dev/null 2>&1
    [ -n "$(mnt_of "$dev")" ] && return 0
    sd=""; [ -n "$2" ] && sd=$(img_of_mount "$2")
    if [ -n "$sd" ]; then
        logf "$dev does not mount while $sd (its source, same volume UUID) is attached: detaching $sd"
        hdiutil detach "/dev/$sd" -force >/dev/null 2>&1
        with_timeout 60 diskutil mount "$dev" >/dev/null 2>&1
        [ -n "$(mnt_of "$dev")" ] && return 0
    fi
    if [ -x "$HFSU" ]; then
        logf "$dev does not mount: giving it a volume UUID of its own"
        sudo "$HFSU" -s "$dev" >/dev/null 2>&1
        with_timeout 60 diskutil mount "$dev" >/dev/null 2>&1
    fi
    [ -n "$(mnt_of "$dev")" ]
}
no_index() {         # no Spotlight on the stick's installer volumes: it holds them open (unmount refused, slow writes)
    [ -n "$DRY" ] || [ -z "$1" ] && return 0
    sudo touch "$1/.metadata_never_index" 2>/dev/null
    sudo mdutil -i off "$1" >/dev/null 2>&1
    return 0
}
same_kb() { [ "$(kb "$2")" -ge $(( $(kb "$1") * 99 / 100 )) ]; }     # same_kb source copy: the copy is complete
verify_written() {   # verify_written index: the written partition has what the laptop needs to start and install from it
    local i=$1 dev mp k=${KIND[$1]} src=${PATHS[$1]} miss="" a f
    [ -n "$DRY" ] && return 0
    dev="${DISK}s$((i + 2))"
    mount_restored "$dev" "" || { warn "${NAMES[$i]}: $dev does not mount, so it cannot be checked"; return 1; }
    mp=$(mnt_of "$dev")
    case $k in
        recovery)
            for f in "$src"/*.dmg "$src"/*.chunklist; do
                [ -f "$f" ] && ! same_kb "$f" "$mp/com.apple.recovery.boot/$(basename "$f")" && miss="$miss com.apple.recovery.boot/$(basename "$f")"
            done
            ls "$mp"/com.apple.recovery.boot/*.dmg >/dev/null 2>&1 || miss="$miss com.apple.recovery.boot/*.dmg" ;;
        volume)
            [ -f "$mp/System/Library/CoreServices/boot.efi" ] || miss="$miss System/Library/CoreServices/boot.efi"
            [ -d "$mp/System/Installation/Packages" ] || [ -d "$mp/Packages" ] || ls -d "$mp"/Install*.app >/dev/null 2>&1 || miss="$miss System/Installation/Packages" ;;
        esd)
            [ -f "$mp/System/Library/CoreServices/boot.efi" ] || miss="$miss System/Library/CoreServices/boot.efi"
            [ -e "$mp/System/Installation/Packages/OSInstall.mpkg" ] || miss="$miss System/Installation/Packages/OSInstall.mpkg"
            same_kb "$src/Packages" "$mp/System/Installation/Packages" || miss="$miss Packages (only $(( $(kb "$mp/System/Installation/Packages") / 1024 )) of $(( $(kb "$src/Packages") / 1024 )) MB)"
            same_kb "$src/BaseSystem.dmg" "$mp/BaseSystem.dmg" || miss="$miss BaseSystem.dmg" ;;
        app|ss)
            a=$(ls -d "$mp"/Install*.app 2>/dev/null | head -1)
            [ -n "$a" ] || miss="$miss Install*.app"
            [ -f "$mp/System/Library/CoreServices/boot.efi" ] || [ -f "$mp/.IABootFiles/boot.efi" ] || miss="$miss boot.efi"
            [ -n "$a" ] && [ -z "$(ls "$a/Contents/SharedSupport" 2>/dev/null)" ] && miss="$miss $(basename "$a")/Contents/SharedSupport"
            if [ "$k" = ss ] && [ -n "$a" ]; then
                for f in InstallESD.dmg InstallESDDmg.pkg BaseSystem.dmg; do
                    [ -f "$src/$f" ] && ! same_kb "$src/$f" "$a/Contents/SharedSupport/$f" && miss="$miss SharedSupport/$f"
                done
            fi ;;
    esac
    if [ -n "$miss" ]; then
        warn "${NAMES[$i]} on $dev is missing:$miss"
        return 1
    fi
    say "  Checked: ${NAMES[$i]} on $dev has its boot files and installer."
    # 32 (21 Nov 06:07, owner): the installer's own logs are in a RAM disk
    # and gone after the restart, so every installer volume gets 5920G-installer-diag.sh at its root - run in the
    # installer's Terminal it writes its report onto the stick's EFI partition, where collect-boot-logs finds it
    if [ "$k" != recovery ] && [ -z "$NOOC" ] && [ -f "$HERE/5920G-installer-diag.sh" ]; then
        cp "$HERE/5920G-installer-diag.sh" "$mp/5920G-installer-diag.sh" 2>/dev/null && chmod 755 "$mp/5920G-installer-diag.sh" && \
            say "  Added 5920G-installer-diag.sh (installer > Utilities > Terminal: sh /5920G-installer-diag.sh, or sh /Volumes/Install*/5920G-installer-diag.sh)"
    fi
    return 0
}
# firstboot2 (16 Dec): FAT32 "EFI" on a partition whose boot sector records where the partition starts (hidden sectors,
# from IOMedia "Base") and the fixed-disk media byte 0xF8. 10.6's newfs_msdos writes hidden 0 and media 0xF0 itself.
fat32_new() {        # fat32_new diskNsM
    local p=$1 base
    base=$(ioreg -lw0 -c IOMedia 2>/dev/null | awk -v b="$1" '
        /\+-o /{ if (n == b && x != "") { print x; d = 1; exit } n = ""; x = ""; next }
        /"BSD Name" = "/{ s = $0; sub(/.*"BSD Name" = "/, "", s); sub(/".*/, "", s); n = s }
        /"Base" = [0-9]/{ s = $0; sub(/.*"Base" = /, "", s); x = s + 0 }
        END { if (!d && n == b && x != "") print x }')
    case $base in ''|*[!0-9]*) base=0 ;; esac
    local fbs
    fbs=$(diskutil info "$p" 2>"$TMPD/dinfo.err" | sed -n 's/^ *Device Block Size: *\([0-9][0-9]*\) B.*/\1/p' | head -1)
    case $fbs in 512|1024|2048|4096) ;; *) logf "block size of $p unknown (${fbs:-none}), using 512: $(tr '\n' ' ' < "$TMPD/dinfo.err" 2>/dev/null)"; fbs=512 ;; esac   # s9
    if [ "$base" -gt 0 ] && sudo newfs_msdos -F 32 -o $((base / fbs)) -m 248 -v EFI "$DEVDIR/r$p"; then
        return 0
    fi
    sudo newfs_msdos -F 32 -v EFI "$DEVDIR/r$p"
}

# 1530l step 15: EFI5920G_CARRY_LP=1 puts the root-patch set on the stick's "Extra Data" partition (Carry/: the
# LegacyPatch engine, apply-system-patches.command, OCLP's checked installer and LegacyPatch-Payloads.dmg when they are
# beside this folder), so a laptop without internet can patch after the install. EFI5920G_CARRY_KDK=1 adds one Kernel
# Debug Kit per macOS 13+ release on the stick (newest local Kernel_Debug_Kit_<ver>_* / KDK_<ver>_* of that major from
# Extras/LegacyPatch, /Library/Application Support/LegacyPatch/KDK or ~/Downloads, the folders kdk-local.command reads).
# Free space is checked first (the real size of the set, then before each copy; rev1); a failed copy is removed; a
# missing piece is skipped and said; nothing is carried in a dry run or to a volume not named "Extra Data". No KDK is ever
# put in a zip: only copied from this Mac to the stick.
# 23 Dec (owner): the disk image this script was opened from is copied to the top of "Extra Data", so everything is at
# hand after the install. Not opened from one (or it can't be read): an image of this folder is made there. Extra Data is
# Journaled HFS+, so files over 4 GB are fine. A stick with 10.4 on it gets an uncompressed image (10.4 can't read the big
# compressed pieces newer hdiutil writes). Written under a hidden name and renamed when complete; never fails the stick.
dmg_src() {       # the .dmg that holds $HERE, or nothing
    local d
    d=$(df "$HERE" 2>/dev/null | awk 'NR > 1 && $1 ~ /^\/dev\/disk/ { print $1; exit }')
    [ -n "$d" ] || return 0
    hdiutil info 2>/dev/null | awk -v d="$d" '
        /^image-path/ { sub(/^image-path *: */, ""); p = $0; next }
        $1 == d && p ~ /\.[Dd][Mm][Gg]$/ { print p; exit }'
}
size_of() { ls -lnL "$1" 2>/dev/null | awk '{ n = $5 } END { printf "%.0f\n", n }'; }
# usbmaker-1 (26 Dec, 8730G: 32 minutes on "Making EFI-Installer.dmg on Extra Data" with nothing said, then stopped by hand):
# hdiutil read, wrote and compressed on the stick itself. The image is now made on this machine's disk when it has the
# room and copied over once; the step says how far it is, and is left out when nothing moves for 10 minutes or after 30.
let_go() {           # let_go dir: closes disk images that live in dir (hdiutil's own working image, when it was stopped)
    local d
    for d in $(hdiutil info 2>/dev/null | awk -v p="$1/" '/^image-path/ { on = index($0, p) > 0; next } /^\/dev\/disk/ && on { print $1; on = 0 }'); do
        hdiutil detach "$d" -force >/dev/null 2>&1
    done
}
slow_step() {        # slow_step dir label " of N" command...: runs it, saying dir's size as it grows; 124 = stopped here
    local dir=$1 m="" of=$3 lab=$2 t=0 idle=0 k k0=-1
    shift 3
    "$@" &
    CARRYPID=$!
    while kill -0 "$CARRYPID" 2>/dev/null; do
        sleep 3; t=$((t + 3))
        k=$(du -sk "$dir" 2>/dev/null | awk '{ print $1 }'); k=${k:-0}
        if [ "$k" = "$k0" ]; then idle=$((idle + 3)); else idle=0; k0=$k; fi
        m="$lab: $((k / 1000))$of MB"
        prog 98 "$m"
        [ $((t % 60)) = 0 ] && say "  $m, $((t / 60)) min"
        if [ $idle -ge 600 ] || [ $t -ge 1800 ]; then
            say "  $lab: stopped after $((t / 60)) min ($([ $idle -ge 600 ] && echo "nothing moved for 10 min" || echo "too slow"))."
            kill "$CARRYPID" 2>/dev/null; sleep 2; kill -9 "$CARRYPID" 2>/dev/null; wait "$CARRYPID" 2>/dev/null
            CARRYPID=""; let_go "$dir"
            return 124
        fi
    done
    wait "$CARRYPID"; k=$?
    CARRYPID=""
    return $k
}
carry_dmg() {
    local dev mp vn src out dir part need free rc=1 a fmt=UDZO wd lfree
    [ "$EFI5920G_CARRY_DMG" = 0 ] && return 0
    if [ "$EXTRA_MB" = 0 ]; then warn "Disk image not added: the stick has less than 1 GB left after the installers."; return 0; fi
    dev="${DISK}s$((${#KIND[@]} + 2))"
    if [ -n "$DRY" ]; then say "(dry run) would put the disk image on Extra Data ($dev)"; return 0; fi
    mp=$(mnt_of "$dev")
    [ -n "$mp" ] || { diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev"); }
    [ -n "$mp" ] && [ -d "$mp" ] || { warn "Disk image not added: the Extra Data partition ($dev) did not mount."; return 0; }
    vn=$(dinfo "$dev" "Volume Name")
    [ "$vn" = "Extra Data" ] || { warn "Disk image not added: $dev is \"$vn\", not this stick's Extra Data partition."; return 0; }
    dir=$(mktemp -d "$mp/.adding.XXXXXX") || { warn "Disk image not added: $mp cannot be written."; return 0; }
    part="$dir/image.dmg"; ADDING=$dir
    free=$(df -k "$mp" | awk 'NR == 2 { print $4 }'); free=${free:-0}
    src=$(dmg_src)
    [ -z "$src" ] || say "The stick itself is finished. This last step adds a copy of this package to Extra Data. You can stop it."
    if [ -n "$src" ] && [ -f "$src" ]; then
        out=$(basename "$src"); need=$(( $(size_of "$src") / 1024 + 10240 ))
        if [ "$free" -lt "$need" ]; then warn "Disk image not added: $out needs $((need / 1024)) MB, Extra Data has $((free / 1024)) MB free."; rmdir "$dir"; return 0; fi
        prog 98 "Copying the disk image to Extra Data"
        say "Copying $out to Extra Data…"
        slow_step "$dir" "Copying the disk image" " of $(( $(size_of "$src") / 1000000 ))" cp "$src" "$part"; rc=$?
        [ $rc = 0 ] && { [ "$(size_of "$src")" = "$(size_of "$part")" ]; rc=$?; }
        [ $rc = 0 ] || [ $rc = 124 ] || { rm -f "$part"; logf "carry_dmg: could not copy $src"; }
    fi
    if [ $rc != 0 ]; then
        rm -f "$part"; rmdir "$dir"; ADDING=""
        [ -z "$src" ] || warn "Disk image not added: it could not be copied to Extra Data."
        return 0
    fi
    if [ $rc = 0 ] && [ -s "$part" ] && chmod 644 "$part" && mv -f "$part" "$mp/$out"; then
        say "Disk image added: $out ($(( $(size_of "$mp/$out") / 1000000 )) MB) on Extra Data."
    else
        rm -f "$part"; warn "Disk image not added to Extra Data. The stick works without it: copy the package there in the Finder if you want it on the stick."
    fi
    rmdir "$dir" 2>/dev/null; ADDING=""
    return 0
}
carry_cp() {      # carry_cp <file or folder> <dest folder>: free space checked first; a failed copy is removed (rev1)
    local need free
    need=$(( $(kb "$1") + 1024 )); free=$(df -k "$2" | awk 'NR == 2 { print $4 }')
    if [ "${free:-0}" -lt "$need" ]; then warn "Not carried: $(basename "$1") needs $((need / 1024)) MB, Extra Data has $((${free:-0} / 1024)) MB free."; return 1; fi
    if cp -R "$1" "$2/"; then say "  Carried: $(basename "$1") ($(( $(kb "$1") / 1024 )) MB)"; return 0; fi
    rm -rf "$2/$(basename "$1")"
    warn "Not carried: $(basename "$1"): copy failed (disk full?)."
    return 1
}
carry() {
    local dev mp free d f v id n best bv need kdone="" pkg="" vn
    [ "$EFI5920G_CARRY_LP" = 1 ] || [ "$EFI5920G_CARRY_KDK" = 1 ] || return 0
    if [ "$EXTRA_MB" = 0 ]; then warn "Nothing carried: the stick has no Extra Data partition (less than 1 GB left after the installers)."; return 0; fi
    dev="${DISK}s$((${#KIND[@]} + 2))"
    if [ -n "$DRY" ]; then say "(dry run) would carry the root-patch set / Kernel Debug Kits to Extra Data ($dev)/Carry"; return 0; fi
    mp=$(mnt_of "$dev")
    [ -n "$mp" ] || { diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev"); }
    [ -n "$mp" ] && [ -d "$mp" ] || { warn "Nothing carried: the Extra Data partition ($dev) did not mount."; return 0; }
    vn=$(dinfo "$dev" "Volume Name")
    [ "$vn" = "Extra Data" ] || { warn "Nothing carried: $dev is \"$vn\", not this stick's Extra Data partition."; return 0; }
    mkdir -p "$mp/Carry" || { warn "Nothing carried: $mp cannot be written."; return 0; }
    if [ "$EFI5920G_CARRY_LP" = 1 ]; then
        for f in "$HERE"/Extras/OCLP/OpenCore-Patcher-*.pkg "$HERE"/../Extras/OCLP/OpenCore-Patcher-*.pkg; do [ -f "$f" ] && { pkg=$f; break; }; done
        need=1024                                   # what this branch copies (KDKs excluded), before the payload dmg
        if [ -d "$HERE/Extras/LegacyPatch" ]; then
            for f in "$HERE/Extras/LegacyPatch"/*; do
                case $(basename "$f") in Kernel_Debug_Kit_*|KDK_*) continue ;; esac
                [ -e "$f" ] && need=$((need + $(kb "$f")))
            done
        fi
        for f in "$HERE/Extras/apply-system-patches.command" "$HERE/Extras/OCLP/OCLP-SHA256.txt" "$pkg"; do [ -n "$f" ] && [ -e "$f" ] && need=$((need + $(kb "$f"))); done
        free=$(df -k "$mp" | awk 'NR == 2 { print $4 }')
        if [ "${free:-0}" -lt "$need" ]; then warn "LegacyPatch set not carried: Extra Data has $((${free:-0} / 1024)) MB free, it needs $((need / 1024)) MB."
        else
            say "Carrying the root-patch set to $mp/Carry…"
            if [ -d "$HERE/Extras/LegacyPatch" ]; then
                mkdir -p "$mp/Carry/LegacyPatch"
                for f in "$HERE/Extras/LegacyPatch"/* "$HERE/Extras/LegacyPatch"/.[!.]*; do
                    [ -e "$f" ] || continue
                    case $(basename "$f") in Kernel_Debug_Kit_*|KDK_*) continue ;; esac   # KDKs only with EFI5920G_CARRY_KDK
                    carry_cp "$f" "$mp/Carry/LegacyPatch"
                done
            fi
            [ -f "$HERE/Extras/apply-system-patches.command" ] && carry_cp "$HERE/Extras/apply-system-patches.command" "$mp/Carry"
            mkdir -p "$mp/Carry/OCLP"
            [ -f "$HERE/Extras/OCLP/OCLP-SHA256.txt" ] && carry_cp "$HERE/Extras/OCLP/OCLP-SHA256.txt" "$mp/Carry/OCLP"
            if [ -n "$pkg" ]; then carry_cp "$pkg" "$mp/Carry/OCLP"
            else say "  Not carried: OCLP's installer (OpenCore-Patcher-*.pkg is not in Extras/OCLP here)."; fi
            n=0
            for f in "$HERE/Extras/OCLP/LegacyPatch-Payloads.dmg" "$HERE/LegacyPatch-Payloads.dmg" "$HERE/../LegacyPatch-Payloads.dmg"; do
                [ -f "$f" ] && [ $n = 0 ] && { carry_cp "$f" "$mp/Carry/OCLP" && [ -f "${f%.dmg}.SHA256SUMS" ] && carry_cp "${f%.dmg}.SHA256SUMS" "$mp/Carry/OCLP"; n=1; }
            done
            [ $n = 1 ] || say "  Not carried: LegacyPatch-Payloads.dmg (it is not in this copy: start from the disk image, which has it)."
            logf "carry: LegacyPatch set -> $mp/Carry"
        fi
    fi
    if [ "$EFI5920G_CARRY_KDK" = 1 ]; then
        for id in "${IDS[@]}"; do
            v=${id%%.*}; case $v in 1[3-9]|2[0-9]) ;; *) continue ;; esac
            case " $kdone " in *" $v "*) continue ;; esac      # rev1: two installers of one major: one KDK, one message
            kdone="$kdone $v"
            best=""; bv=""
            for d in "$HERE/Extras/LegacyPatch" "/Library/Application Support/LegacyPatch/KDK" "$HOME/Downloads"; do
                [ -d "$d" ] || continue
                for f in "$d"/Kernel_Debug_Kit_"$v".*_*.dmg "$d"/Kernel_Debug_Kit_"$v"_*.dmg "$d"/KDK_"$v".*_*.pkg "$d"/KDK_"$v"_*.pkg; do
                    [ -f "$f" ] || continue
                    n=$(basename "$f" | sed 's/^Kernel_Debug_Kit_//; s/^KDK_//; s/_.*//')
                    if [ -z "$bv" ] || [ "$(printf '%s\n%s\n' "$bv" "$n" | sort -t. -k1,1n -k2,2n -k3,3n | tail -1)" = "$n" ]; then best=$f; bv=$n; fi
                done
            done
            if [ -z "$best" ]; then say "  No Kernel Debug Kit for macOS $v here (Extras/LegacyPatch, /Library/Application Support/LegacyPatch/KDK, ~/Downloads): not carried."; continue; fi
            mkdir -p "$mp/Carry/LegacyPatch" && carry_cp "$best" "$mp/Carry/LegacyPatch" && logf "carry: KDK $(basename "$best") for $v"
        done
    fi
    return 0
}
verify_stick() {     # OpenCore, the OpenDuet 'boot' file and the BIOS boot code (boot0 in the MBR) on the stick
    local mp miss="" mbr
    [ -n "$DRY" ] && return 0
    diskutil mount "${DISK}s1" >/dev/null 2>&1
    mp=$(mnt_of "${DISK}s1")
    # firstboot2: 10.6 mounts an EFI-type partition only as root (as install-efi try_mount does)
    [ -n "$mp" ] || { sudo diskutil mount "${DISK}s1" >/dev/null 2>&1; mp=$(mnt_of "${DISK}s1"); }
    [ -n "$mp" ] || { sudo mkdir -p "/Volumes/EFI-${DISK}s1" && sudo mount -t msdos "$DEVDIR/${DISK}s1" "/Volumes/EFI-${DISK}s1" 2>/dev/null; mp=$(mnt_of "${DISK}s1"); }
    [ -n "$mp" ] || { warn "The stick's EFI partition (${DISK}s1) does not mount, so it cannot be checked."; return 1; }
    [ -f "$mp/EFI/BOOT/BOOTx64.efi" ] || [ -f "$mp/EFI/BOOT/BOOTIA32.efi" ] || miss="$miss EFI/BOOT/BOOTx64.efi"
    [ -f "$mp/EFI/OC/OpenCore.efi" ] || miss="$miss EFI/OC/OpenCore.efi"
    [ -f "$mp/EFI/OC/config.plist" ] || miss="$miss EFI/OC/config.plist"
    # 10 Dec: a MORE-LAPTOPS model (the XPS 15 9550 too) is a UEFI laptop: install-efi puts no OpenDuet / boot0 on it
    if [ -n "${LAP:-}" ] && awk -F '\t' -v id="$LAP" '$1 == id { f = 1 } END { exit !f }' "$HERE/MORE-LAPTOPS/models.txt" 2>/dev/null; then
        diskutil unmount "${DISK}s1" >/dev/null 2>&1
        if [ -n "$miss" ]; then warn "The stick is missing:$miss"; return 1; fi
        say "  Checked: OpenCore is on $DISK (UEFI laptop: no OpenDuet or BIOS boot code needed)."
        return 0
    fi
    [ -f "$mp/boot" ] || miss="$miss boot (OpenDuet)"
    diskutil unmount "${DISK}s1" >/dev/null 2>&1
    mbr=$(sudo dd if="$DEVDIR/r$DISK" bs=512 count=1 2>"$TMPD/mbr.err" | od -An -v -tx1 | tr -d ' \n')
    [ -n "$mbr" ] || miss="$miss boot0 (the MBR could not be read: $(grep -v 'records in\|records out\|bytes transferred\|bytes copied' "$TMPD/mbr.err" 2>/dev/null | tr '\n' ' '))"   # s9
    [ -z "$mbr" ] || [ -n "$(printf '%s' "$mbr" | cut -c1-880 | tr -d 0)" ] || miss="$miss boot0 (the MBR has no boot code)"
    [ "$(printf '%s' "$mbr" | cut -c1021-1024)" = 55aa ] || miss="$miss MBR signature"
    if [ -n "$miss" ]; then warn "The stick is missing:$miss"; return 1; fi
    say "  Checked: OpenCore, the OpenDuet boot file and the BIOS boot code are on $DISK."
    return 0
}
if [ -n "$EFI5920G_STOP" ]; then
    others=$(run_pids)
    [ -z "$others" ] && echo "No installer stick is being made, so there is nothing to stop."
    for p in $others; do stop_run "$p"; done
    detach_stale
    exit 0
fi

# ---------------------------------------------------------------- what a file holds
volver() {           # volver mountpoint -> ProductVersion of the OS on that volume (or of its BaseSystem)
    local p="$1/System/Library/CoreServices/SystemVersion.plist"
    [ -f "$p" ] && { /usr/bin/defaults read "${p%.plist}" ProductVersion 2>/dev/null || sed -n '/ProductVersion/{n;s/.*<string>\(.*\)<\/string>.*/\1/p;}' "$p"; }
}
check_ver() {        # check_ver found wanted: warn when an installer is not the release it was picked for
    local f=$1 w=$2
    [ -n "$f" ] || return 0
    case $f in "$w"|"$w".*) return 0 ;; esac
    warn "This installer is $f, not $w."
    yesno "Use it for the $w partition anyway?" USE_PARTITION
}
pkg_signed() {       # an Apple-signed package?
    local s
    s=$(pkgutil --check-signature "$1" 2>&1)
    # firstboot2: 10.6 has no pkgutil --check-signature: the certificate chain in the package must name Apple.
    # usbmaker-1: pkgutil's own answer decides that; its --help does not list the option on every release that has it
    # (10.9.5 refused Apple's 10.7 and 10.11 downloads on 26 Dec).
    if ! command -v pkgutil >/dev/null 2>&1 || echo "$s" | grep -qiE "(unrecognized|invalid|illegal|unknown) option"; then
        local d c ok="" ok0=0
        d=$(mktemp -d /tmp/5920g-cert.XXXXXX) || return 1
        xar -f "$1" --extract-certs "$d" >/dev/null 2>&1
        if [ -z "$(ls "$d" 2>/dev/null)" ] && xar --dump-toc="$d/toc" -f "$1" >/dev/null 2>&1; then   # an xar without that option
            tr -d ' \t\r\n' < "$d/toc" | sed 's|<X509Certificate>|\
@|g' | sed -n 's|^@\([^<]*\)<.*|\1|p' > "$d/list"
            while IFS= read -r c || [ -n "$c" ]; do
                ok0=$((ok0 + 1))                     # not inside the pipe: that is a subshell
                { echo "-----BEGIN CERTIFICATE-----"; echo "$c" | fold -w 64; echo "-----END CERTIFICATE-----"; } |
                    openssl x509 -outform DER -out "$d/toc-$ok0" 2>/dev/null
            done < "$d/list"
        fi
        for c in "$d"/*; do
            [ -f "$c" ] || continue
            openssl x509 -inform DER -in "$c" -noout -subject 2>/dev/null | grep -q "Apple" && ok=1
        done
        rm -rf "$d"
        [ -n "$ok" ] && return 0
        echo "    no Apple certificate in this package (Mac OS X 10.6 checks the certificate only)"
        return 1
    fi
    echo "$s" | grep -q "Apple" && ! echo "$s" | grep -qi "no signature" && return 0
    echo "$s" | sed 's/^/    /' | head -6
    return 1
}
# from_pkg pkg wanted -> SKIND / SPATH (InstallMacOSX.pkg / InstallOS.pkg: InstallESD.dmg inside; InstallAssistant.pkg: the app)
# 2.8.1 (21 Nov, checked against Apple's packages): InstallAssistant.pkg (11 - 26) is one flat package whose Payload is
# just "Applications/Install macOS ....app" (gzip cpio for 11 / 12, pbzx for 13+) and whose postinstall
# (link_shared_support.bash) hard-links the package itself into the app as Contents/SharedSupport/SharedSupport.dmg
# (the package is a valid disk image). That script writes to "${3}Applications": right only for the target / ($3 is
# "/Volumes/Name", no slash, for any other volume), and it copies all 12 - 17 GB when the package is on another disk.
# So the app is unpacked here, next to the package, and the package linked in the same way (no copy, no password,
# nothing in /Applications); Apple's installer (target / only) is the fallback when this Mac cannot unpack it.
pkg_app() {          # pkg_app pkg wanted -> PKGAPP; 1 = not this way (no xar / tar, a read-only folder, ...)
    local pkg w=$2 d x a dest n
    PKGAPP=""
    command -v xar >/dev/null 2>&1 || return 1
    d=$(cd "$(dirname "$1")" 2>/dev/null && pwd -P) || return 1
    pkg="$d/$(basename "$1")"
    dest="$d/$(basename "$pkg" .pkg)"                # the folder next to the package, named like it
    for a in "$dest"/Install*.app; do                # unpacked before (by this script): reused
        [ -d "$a" ] && [ "$a/Contents/SharedSupport/SharedSupport.dmg" -ef "$pkg" ] && [ "$(app_rel "$a")" = "$w" ] && \
            [ -x "$a/Contents/Resources/createinstallmedia" ] && { PKGAPP=$a; say "  Unpacked before: $a."; return 0; }
    done
    x="$d/.5920g-unpack-$$"
    mkdir -p "$x/root" 2>/dev/null || return 1
    say "  Unpacking its Install app next to it (the package itself becomes the app's SharedSupport.dmg: no copy)…"
    if ! ( cd "$x" && xar -xf "$pkg" Payload ) 2>>"$LOGF" || [ ! -s "$x/Payload" ]; then
        rm -rf "$x"; return 1
    fi
    if [ "$(od -An -tx1 -N4 "$x/Payload" | tr -d ' \n')" = 70627a78 ]; then           # pbzx (13+): tar reads xz (10.9+)
        pbzx_xz "$x/Payload" "$x/payload.xz" && tar -xf "$x/payload.xz" -C "$x/root" 2>>"$LOGF" || { rm -rf "$x"; return 1; }
    else
        tar -xf "$x/Payload" -C "$x/root" 2>>"$LOGF" || { gzip -dc < "$x/Payload" | ( cd "$x/root" && cpio -idm 2>>"$LOGF" ); } || { rm -rf "$x"; return 1; }
    fi
    a=$(ls -d "$x/root/Applications"/Install*.app "$x/root"/Install*.app 2>/dev/null | head -1)   # 10.13 - 10.15: at the payload root
    if [ -z "$a" ] || [ ! -x "$a/Contents/Resources/createinstallmedia" ] || [ "$(app_rel "$a")" != "$w" ]; then
        warn "$(basename "$pkg") holds ${a:+$(basename "$a")}${a:-no Install app}, not macOS $w"; rm -rf "$x"; return 1
    fi
    n=$(basename "$a")
    mkdir -p "$dest" || { rm -rf "$x"; return 1; }
    [ -d "$dest/$n" ] && rm -rf "${dest:?}/${n:?}"   # an older unpack of this same package (it is named after it)
    mv "$a" "$dest/" && rm -rf "$x" || { rm -rf "$x"; return 1; }
    mkdir -p "$dest/$n/Contents/SharedSupport" && chmod 755 "$dest/$n/Contents/SharedSupport" || return 1
    if ! ln -f "$pkg" "$dest/$n/Contents/SharedSupport/SharedSupport.dmg" 2>>"$LOGF"; then
        # a volume without hard links (FAT / exFAT): a copy, when there is room
        [ "$(free_mb "$dest")" -ge $(( $(kb "$pkg") / 1024 + 500 )) ] || { warn "That volume has no hard links and no room for a copy. Move the package to a Mac OS Extended or APFS volume."; rm -rf "${dest:?}/${n:?}"; return 1; }
        say "  This volume has no hard links: copying the package in as SharedSupport.dmg…"
        cp "$pkg" "$dest/$n/Contents/SharedSupport/SharedSupport.dmg" || { rm -rf "${dest:?}/${n:?}"; return 1; }
    fi
    [ -n "$SUDO_UID" ] && chown -R "$SUDO_UID" "$dest" 2>/dev/null
    PKGAPP="$dest/$n"
    say "  Unpacked to $PKGAPP."
    return 0
}
from_pkg() {
    local pkg=$1 w=$2 x esd app need
    say "  Checking the signature of $(basename "$pkg")…"
    pkg_signed "$pkg" || { warn "It is not signed by Apple, so it is not used. Download it again from Apple."; return 1; }
    case $(basename "$pkg") in
        InstallAssistant*.pkg)
            if [ -n "$DLONLY" ]; then                # kept as downloaded; unpacked when a stick is made from it
                SKIND=pkg; SPATH=$pkg; SMB=$(( $(kb "$pkg") / 1024 + 1500 )); return 0
            fi
            # 10 Dec (10.9 log, 10.13.6 product folder): InstallAssistantAuto.pkg (10.13 - 10.15) holds only a stub app
            # with no createinstallmedia, and the package is no disk image to link in; the folder's own parts
            # (InstallESDDmg.pkg, BaseSystem.dmg ...) are written the "ss" way instead: no createinstallmedia, no installer
            case $w in
                10.13|10.14|10.15)
                    from_product "$(dirname "$pkg")" "$w"; x=$?
                    [ $x -ne 2 ] && return $x ;;
            esac
            if pkg_app "$pkg" "$w"; then from_app "$PKGAPP" "$w"; return $?; fi
            # Apple's installer, to / only (see above): a hard link when the package is on the start-up disk, else a copy
            need=1500
            [ "$(df -P "$pkg" 2>/dev/null | awk 'NR==2{print $1}')" = "$(df -P / | awk 'NR==2{print $1}')" ] || need=$(( $(kb "$pkg") / 1024 + 1500 ))
            if [ "$(free_mb /)" -lt "$need" ]; then
                warn "Apple's installer puts the app into /Applications and needs $need MB free on the start-up disk ($(free_mb /) MB):"
                warn "Free some space there, or put the package on the start-up disk first."
                return 1
            fi
            say "  Apple's installer is putting the Install macOS app into /Applications (it asks for your password)…"
            need_sudo || return 1
            sudo installer -pkg "$pkg" -target / || { warn "Apple's installer failed (details in /var/log/install.log)."; return 1; }
            app=""
            while IFS= read -r x; do
                [ "$(app_rel "$x")" = "$w" ] && [ -f "$x/Contents/SharedSupport/SharedSupport.dmg" ] && { app=$x; break; }
            done <<EOF
$(ls -dt /Applications/Install\ macOS*.app 2>/dev/null)
EOF
            [ -n "$app" ] || { warn "No Install app for macOS $w appeared in /Applications (details in /var/log/install.log)."; return 1; }
            from_app "$app" "$w"; return $? ;;
    esac
    # 32 (21 Nov 05:40 log: the 10.10 package was expanded again on every run - 2 min - into ~/Downloads, on a start-up
    # disk then 83 % full): an expansion of this same package (path, size, date) is kept and reused, from the cache or
    # any volume's 5920G-macOS-installers; one of another package (or an older unmarked one) makes way for the new one,
    # which goes where space_for finds the room
    local st oc e
    st="$pkg|$(ls -lnL "$pkg" 2>/dev/null | awk '{ print $5, $6, $7, $8 }')"
    esd=""
    for x in "$CACHE/expanded-$w" /Volumes/*/5920G-macOS-installers/expanded-"$w"; do
        [ -d "$x" ] || continue
        e=$(find "$x" -name InstallESD.dmg 2>/dev/null | head -1)
        if [ -z "$esd" ] && [ -n "$e" ] && [ "$(cat "$x/.5920g-from" 2>/dev/null)" = "$st" ] && \
            [ "$(kb "$e")" = "$(cat "$x/.5920g-kb" 2>/dev/null)" ]; then
            esd=$e; EXPANDED=$x
            say "  Expanded before from this package: reusing $x."
        elif [ -z "$e" ] || [ -f "$x/.5920g-from" ] || [ "$x" = "$CACHE/expanded-$w" ]; then
            hdiutil info 2>/dev/null | grep -q -F "$x/" && continue      # still attached (an earlier run): left alone
            logf "removing the expansion of another package: $x"; rm -rf "$x"
        fi
    done
    if [ -z "$esd" ]; then
        oc=$CACHE
        space_for $(( $(kb "$pkg") / 1024 + 300 )) || return 1
        x="$CACHE/expanded-$w"; CACHE=$oc
        rm -rf "$x"
        say "  Expanding $(basename "$pkg") (kept for the next stick)…"
        pkgutil --expand "$pkg" "$x" || { warn "$pkg could not be expanded (pkgutil failed). Download it again, or use another source."; rm -rf "$x"; return 1; }
        esd=$(find "$x" -name InstallESD.dmg 2>/dev/null | head -1)
        [ -n "$esd" ] || { warn "There is no InstallESD.dmg inside $pkg. Use another source."; rm -rf "$x"; return 1; }
        printf '%s\n' "$st" > "$x/.5920g-from"; kb "$esd" > "$x/.5920g-kb"
        [ -n "$SUDO_UID" ] && chown -R "$SUDO_UID" "$x" 2>/dev/null
        EXPANDED=$x
    fi
    from_image "$esd" "$w"
}
# createinstallmedia starts on this Mac? (a newer installer's tool can stop at "dyld: Library not loaded" / "Symbol not
# found", an Apple-silicon-only one at "Bad CPU type"). Without arguments it only prints its usage.
cim_runs() {
    local c="$1/Contents/Resources/createinstallmedia" rc
    "$c" > "$TMPD/cim.out" 2>&1 < /dev/null; rc=$?
    logf "createinstallmedia $1: exit $rc, $(head -c 300 "$TMPD/cim.out" | tr '\n' ' ')"
    grep -q -i -E 'dyld|Library not loaded|Symbol not found|Bad CPU type|cannot execute|incompatible' "$TMPD/cim.out" && return 1
    case $rc in 126|127|129|13[0-9]|14[0-9]|15[0-9]) return 1 ;; esac
    return 0
}
from_app() {         # from_app app wanted
    local app=$1 w=$2 m ssd
    [ -d "$app/Contents" ] || { warn "$app is not an app"; return 1; }
    case $w in
        10.7|10.8)  from_image "$app/Contents/SharedSupport/InstallESD.dmg" "$w"; return $? ;;
        10.9|10.10|10.11|10.12)
            [ -f "$app/Contents/SharedSupport/InstallESD.dmg" ] || { warn "$app has no SharedSupport/InstallESD.dmg (a stub app?)"; return 1; }
            from_image "$app/Contents/SharedSupport/InstallESD.dmg" "$w"; return $? ;;
    esac
    [ -x "$app/Contents/Resources/createinstallmedia" ] || { warn "$app has no createinstallmedia (a stub app: download the full installer)"; return 1; }
    m=$(cim_min "$w"); ssd="$app/Contents/SharedSupport"
    if [ "$DARWIN" -lt "$m" ] || ! cim_runs "$app"; then
        case $w in
            10.13|10.14|10.15)
                # 21 Nov: the app's SharedSupport holds everything the other way (BaseSystem + the installer files) needs
                if [ -f "$ssd/BaseSystem.dmg" ] && { [ -f "$ssd/InstallESD.dmg" ] || [ -f "$ssd/InstallESDDmg.pkg" ]; }; then
                    say "  Its createinstallmedia does not run on $this, so it is written the other way (BaseSystem + the app's SharedSupport)."
                    from_ss "$ssd" "$w"; return $?
                fi ;;
        esac
        if [ "$DARWIN" -lt "$m" ]; then
            warn "$(basename "$app")'s createinstallmedia needs $(osname "$(darwin_name "$m")") or later on the Mac that makes the stick"
        else
            warn "$(basename "$app")'s createinstallmedia does not start on $this: $(head -1 "$TMPD/cim.out" | sed 's/.*createinstallmedia: //')"
        fi
        warn "($this runs $(sw_vers -productVersion 2>/dev/null)). Make this stick on a newer Mac, or use \"Recovery image from Apple\"."
        return 1
    fi
    SKIND=app; SPATH=$app
    SMB=$(( $(kb "$app") / 1024 + 1500 ))
    return 0
}
from_image() {       # from_image file wanted: what the image holds decides the method (a mounted volume / folder too)
    local img=${1%/} w=$2 mp f bs
    [ -f "$img" ] || [ -d "$img" ] || { warn "$img not found"; return 1; }
    if [ -d "$img" ] && [ -f "$img/InstallESD.dmg" ] && [ -f "$img/BaseSystem.dmg" ] && [ -f "$img/InstallInfo.plist" ]; then
        from_ss "$img" "$w"; return $?              # a SharedSupport folder (10.13 - 10.15)
    fi
    if [ -d "$img" ]; then           # a mounted install DVD / installer volume, or a folder with an installer in it
        mp=$img
        say "  Looking at ${mp}…"
    else
        say "  Opening $(basename "$img")…"
        attach "$img" || { warn "$img did not open after three tries. Double-click it in the Finder: if it opens there, leave it open and click Make Stick again. If it does not, download it again."; return 1; }
        mp=$ATT_MP
    fi
    if [ -f "$mp/System/Library/CoreServices/boot.efi" ]; then          # a bootable installer volume: DVD, Lion/ML ESD, a made stick
        check_ver "$(volver "$mp")" "$w" || return 1
        SKIND=volume; SPATH=$mp
        SMB=$(( $(df -k "$mp" | awk 'NR==2{print int($3 / 1024)}') + 700 ))
        return 0
    fi
    if [ -f "$mp/BaseSystem.dmg" ] && [ -d "$mp/Packages" ]; then        # 10.9 - 10.12 InstallESD
        bs=$mp
        attach "$mp/BaseSystem.dmg" || { warn "BaseSystem.dmg does not open: the installer may be damaged. Use another source."; return 1; }
        check_ver "$(volver "$ATT_MP")" "$w" || return 1
        SKIND=esd; SPATH=$bs; SBASE=$ATT_MP
        SMB=$(( $(df -k "$ATT_MP" | awk 'NR==2{print int($3 / 1024)}') + $(kb "$bs/Packages") / 1024 + $(kb "$bs/BaseSystem.dmg") / 1024 + 700 ))
        return 0
    fi
    for f in "$mp"/*.pkg; do [ -f "$f" ] && { from_pkg "$f" "$w"; return $?; }; done
    for f in "$mp"/Install*.app; do [ -d "$f" ] && { from_app "$f" "$w"; return $?; }; done
    for f in "$mp"/*.dmg "$mp"/*.iso "$mp"/*.cdr; do            # a folder or volume that holds the image itself
        [ -f "$f" ] && [ "$(kb "$f")" -gt 300000 ] && { say "  Using $(basename "$f") inside $(basename "$mp")."; from_image "$f" "$w"; return $?; }
    done
    warn "$(basename "$img") is not an installer this script knows (no boot.efi, no BaseSystem.dmg + Packages, no installer pkg, app or image)."
    return 1
}
from_file() {        # from_file path wanted
    case $1 in
        *.app|*.app/) from_app "${1%/}" "$2" ;;
        *.pkg)        from_pkg "$1" "$2" ;;
        *)            from_image "$1" "$2" ;;
    esac
}

# ---------------------------------------------------------------- install DVD images / installer images already here
# 10.4 - 10.6 never had a download: the install DVD (or an image of it) is the source. Images (.dmg .iso .cdr .toast
# .sparseimage .img over 300 MB) in Downloads, the home folder itself (not its subfolders), /Users/Shared, the cache and
# the top of every mounted volume are listed for the release their name suggests (Desktop and Documents are left alone:
# with iCloud Drive they would download; nothing under iCloud Drive is looked at); mounted installer volumes (a DVD in the
# drive, an attached image) for the release their SystemVersion says. Chosen ones are opened and checked like a
# pasted file. EFI5920G_IMGDIRS="dir:dir" replaces the folders (tests).
img_guess() {        # img_guess path -> release id from the name, "dvd" (10.4 - 10.6 install DVD), "esd" (10.7 - 10.12), ""
    local n v
    n=$(basename "$1" | tr 'A-Z' 'a-z' | tr '_-' '  ')
    case $n in
        *tahoe*) echo 26; return ;;            *sequoia*) echo 15; return ;;      *sonoma*) echo 14; return ;;
        *ventura*) echo 13; return ;;          *monterey*) echo 12; return ;;     *big?sur*|*bigsur*) echo 11; return ;;
        *catalina*) echo 10.15; return ;;      *mojave*) echo 10.14; return ;;    *high?sierra*|*highsierra*) echo 10.13; return ;;
        *sierra*) echo 10.12; return ;;        *el?capitan*|*elcapitan*) echo 10.11; return ;;
        *yosemite*) echo 10.10; return ;;      *mavericks*) echo 10.9; return ;;  *mountain?lion*|*mountainlion*) echo 10.8; return ;;
        *snow?leopard*|*snowleopard*) echo 10.6; return ;;  *leopard*) echo 10.5; return ;;  *tiger*) echo 10.4; return ;;
        *lion*) echo 10.7; return ;;
    esac
    v=$(echo "$n" | sed -n 's/.*\(10\.1[0-5]\).*/\1/p' | head -1)
    [ -n "$v" ] || v=$(echo "$n" | sed -n 's/.*\(10\.[4-9]\).*/\1/p' | head -1)
    [ -n "$v" ] && { echo "$v"; return; }
    case $n in
        *installesd*|*installmacosx*|*installos*) echo esd ;;        # 21 Nov: first (*macosx* took InstallMacOSX.dmg)
        *install?dvd*|*installdvd*|*install?disc*|*mac?os?x?install*|*macosx*) echo dvd ;;
    esac
}
IMGS=()              # "release-or-guess|path|what"
find_images() {
    local d f g v real seen="" boot
    IMGS=()
    boot=$(cd / && pwd -P)
    {
        if [ -n "$EFI5920G_IMGDIRS" ]; then echo "$EFI5920G_IMGDIRS" | tr ':' '\n'
        else
            printf '%s\n' "$HOME/Downloads" "$HOME" /Users/Shared "$CACHE"      # not Desktop / Documents (iCloud)
            for d in /Volumes/* /Volumes/*/Users/*/Downloads; do [ -d "$d" ] && echo "$d"; done
        fi
    } > "$TMPD/imgdirs"
    while IFS= read -r d; do
        [ -d "$d" ] || continue
        real=$(cd "$d" 2>/dev/null && pwd -P) || continue
        case "|$seen|" in *"|$real|"*) continue ;; esac
        seen="$seen|$real"
        # a mounted installer volume (DVD, attached image, an old installer stick): its own version decides
        if [ -f "$d/System/Library/CoreServices/boot.efi" ] && [ "$real" != "$boot" ]; then
            v=$(volver "$d")
            if [ -n "$v" ] && { [ -d "$d/System/Installation" ] || [ -d "$d/Install Mac OS X.app" ] || [ -d "$d/Packages" ]; }; then
                IMGS[${#IMGS[@]}]="$(ver_rel "$v")|$d|mounted installer volume, $(osname "$v")"
                continue
            fi
        fi
        [ "$real" = "$boot" ] && continue                       # /Volumes/<this Mac's disk>: its home folders are listed above
        find "$d" -maxdepth "$([ "$d" = "$HOME" ] && echo 1 || echo 2)" -type f \( -iname '*.dmg' -o -iname '*.iso' -o -iname '*.cdr' \
            -o -iname '*.toast' -o -iname '*.sparseimage' -o -iname '*.img' \) -size +614400 2>/dev/null > "$TMPD/imgs"
        while IFS= read -r f; do
            case $f in */Mobile\ Documents/*|*com~apple~CloudDocs*|"$HOME/Desktop/"*|"$HOME/Documents/"*) continue ;; esac
            # flavourdoc s3: our pkgutil work folders (expanded-*, here or on any volume) are never a source of their own
            case $f in "$CACHE"/expanded-*|*/5920G-macOS-installers/expanded-*|*/BaseSystem.dmg|*/InstallESD.dmg) [ "$(basename "$f")" = InstallESD.dmg ] || continue ;; esac
            g=$(img_guess "$f")
            [ -n "$g" ] || continue
            IMGS[${#IMGS[@]}]="$g|$f|$(dirname "$f"), $(( $(kb "$f") / 1024 )) MB"
        done < "$TMPD/imgs"
    done < "$TMPD/imgdirs"
}
img_fits() {         # img_fits guess release -> the image may hold that release
    case $1 in
        "$2") return 0 ;;
        dvd) case $2 in 10.4|10.5|10.6) return 0 ;; esac ;;
        esd) case $2 in 10.7|10.8|10.9|10.10|10.11|10.12) return 0 ;; esac ;;
    esac
    return 1
}

# ---------------------------------------------------------------- downloads
tail_koly() { [ -f "$1" ] && [ "$(tail -c 512 "$1" 2>/dev/null | head -c 4)" = koly ]; }   # a whole disk image (UDIF trailer)
dl_done() {          # dl_done path: a download that finished and was checked (not one that is still resuming)
    case $1 in
        */SharedSupport) [ -f "$(dirname "$1")/basesystem.verified" ] && [ -f "$1/InstallInfo.plist" ] ;;
        *.pkg)           [ -f "$1.sha1ok" ] || tail_koly "$1" ;;
        *.dmg)           tail_koly "$1" ;;
        *)               return 1 ;;
    esac
}
fetch() {            # fetch url file: resumable download into the cache (https -> http fallback for Apple's CDN)
    local url=$1 out=$2 alt
    mkdir -p "$(dirname "$out")" || return 1
    case $url in https://*) https_ok || url="http://${url#https://}" ;; esac
    case $url in http://updates.cdn-apple.com/*) url="http://updates-http.cdn-apple.com/${url#http://updates.cdn-apple.com/}" ;; esac
    if [ -f "$out" ]; then       # complete already? (a resumed request for a finished file fails with 416)
        alt=$(curl -sSIL --max-time 30 "$url" 2>/dev/null | tr -d '\r' | awk 'tolower($1) == "content-length:" { n = $2 } END { print n }')
        [ -n "$alt" ] && [ "$(wc -c < "$out" | tr -d ' ')" = "$alt" ] && { say "  Already downloaded: $(basename "$out")."; return 0; }
    fi
    local rc try
    DLTOT=0
    [ -n "$PROGF" ] && DLTOT=$(curl -sSIL --max-time 30 "$url" 2>/dev/null | tr -d '\r' | awk 'tolower($1) == "content-length:" { n = $2 } END { print n + 0 }')
    for try in 1 2 3 4; do       # a dropped connection resumes where it stopped (curl 18 / 56 / 28 on long downloads)
        curl_dl "$url" "$out" --retry 3 --retry-delay 5 && return 0
        rc=$?
        logf "fetch: curl exit $rc (try $try) for $url, $(wc -c < "$out" 2>/dev/null | tr -d ' ') bytes so far"
        case $rc in
            18|28|52|55|56) say "  The connection dropped (curl $rc): resuming…"; sleep 5 ;;
            33) rm -f "$out" ;;                          # the server does not resume: start again
            *)  break ;;
        esac
    done
    case $url in https://updates.cdn-apple.com/*) alt="http://updates-http.cdn-apple.com/${url#https://updates.cdn-apple.com/}"
        say "  Trying again over http: ${alt}…"; curl_dl "$alt" "$out" --retry 3 && return 0
        logf "fetch: curl exit $? for $alt" ;; esac
    case $url in https://swcdn.apple.com/*) alt="http://${url#https://}"
        say "  Trying again over http: ${alt}…"; curl_dl "$alt" "$out" --retry 3 && return 0
        logf "fetch: curl exit $? for $alt" ;; esac
    warn "$(basename "$out") could not be downloaded (curl exit $rc). Check the network and try again: it resumes. Details: $LOGF"
    return 1
}
space_for() {        # space_for MB: the cache has room
    local f v dv af alt
    mkdir -p "$CACHE" || return 1
    f=$(free_mb "$CACHE")
    [ "${f:-0}" -ge "$1" ] && return 0
    # 2.8.1 (21 Nov logs: ~/Downloads had 1840 MB on a 26 GB Mavericks volume, "Macintosh HD" 18 GB): a folder on
    # another internal volume that has the room (never the stick being made)
    for v in /Volumes/*; do
        [ -d "$v" ] || continue
        [ "$v" -ef / ] && continue
        dv=$(diskutil info "$v" 2>/dev/null | awk -F: '/Device Identifier/ { gsub(/ /, "", $2); print $2; exit }')
        [ -n "$dv" ] || continue
        [ -n "$DISK" ] && [ "${dv%s*}" = "$DISK" ] && continue
        diskutil info "$v" 2>/dev/null | grep -q -E 'Internal: *Yes|Device Location: *Internal' || continue
        [ -d "$v/System/Installation" ] && continue
        af=$(free_mb "$v")
        [ "${af:-0}" -ge "$1" ] || continue
        alt="$v/5920G-macOS-installers"
        mkdir -p "$alt" 2>/dev/null || continue
        [ -n "$SUDO_UID" ] && chown "$SUDO_UID" "$alt" 2>/dev/null
        say "  $CACHE has $f MB free and $1 MB is needed, so $alt ($af MB free) is used instead."
        CACHE=$alt
        return 0
    done
    warn "$CACHE has $f MB free, $1 MB needed, and no other internal volume has that much. Free some space or set EFI5920G_CACHE."
    return 1
}
# ---- 2.8.1 (21 Nov 03:13, owner
#): the catalog parts as functions, shared by the downloads and the self-test
# (EFI5920G_SELFTEST=1). Checked against Apple's catalog of 21 Nov 2026: 11.7.10 - 26.7.3 InstallAssistant.pkg (and
# 27, Apple silicon only: never offered), 10.13.5 - 10.15.7 InstallAssistantAuto products with every part.
CATF=""
cat_fetch() {        # Apple's software update catalog, once per run -> CATF
    local u=$CATALOG
    [ -n "$CATF" ] && [ -s "$CATF" ] && return 0
    https_ok || { u="http://${CATALOG#https://}"; say "  No HTTPS on $this: using Apple's http servers (every download is still checked)."; }
    mkdir -p "$CACHE" 2>/dev/null
    CATF="$CACHE/catalog.sucatalog"
    [ -w "$CACHE" ] || CATF="$TMPD/catalog.sucatalog"
    say "  Reading Apple's software update catalog…"
    curl -fsSL --max-time 180 -o "$CATF" "$u" || { warn "Apple's catalog could not be downloaded (curl $?). Check the network and try again."; CATF=""; return 1; }
}
dist_vb() {          # dist_vb url -> "version build" from a product's .dist
    local u=$1
    https_ok || u="http://${u#https://}"
    curl -fsSL --max-time 30 "$u" 2>/dev/null | awk '
        /<key>VERSION<\/key>/ { getline; gsub(/.*<string>|<\/string>.*/, ""); v = $0 }
        /<key>BUILD<\/key>/   { getline; gsub(/.*<string>|<\/string>.*/, ""); b = $0 }
        END { print v " " b }'
}
# newest first: version, then build in its natural order (19H15 after 19H4; 10.6's sort has no -V)
vb_sort() { awk -F'|' '{ split($1, a, "."); b = $2; p = ""; if (match(b, /^[0-9]+[A-Za-z]/)) { p = substr(b, 1, RLENGTH); b = substr(b, RLENGTH + 1) }
    n = b + 0; s = b; sub(/^[0-9]+/, "", s); printf "%05d%05d%05d%08s%06d%s|%s\n", a[1], a[2], a[3], p, n, s, $0 }' | sort -r | cut -d'|' -f2-; }
cat_full_cands() {   # cat_full_cands major -> $TMPD/c3: "version|build|url|sha1|size" of InstallAssistant.pkg, newest first
    local w=$1 pid url dig sz dist v b
    cat_fetch || return 1
    awk '
        function flush() { if (pid != "" && pkg != "") print pid "|" pkg "|" dig "|" sz "|" dist; pkg = ""; dig = ""; sz = ""; dist = "" }
        /^[ \t]*<key>[0-9][0-9][0-9]-[0-9][0-9][0-9][0-9][0-9]<\/key>[ \t]*$/ { flush(); v = $0; gsub(/^[ \t]*<key>|<\/key>[ \t]*$/, "", v); pid = v; next }
        /<key>Digest<\/key>/ { want = "dig"; next }
        /<key>Size<\/key>/ { want = "sz"; next }
        /<key>English<\/key>/ { want = "dist"; next }
        /<key>URL<\/key>/ { want = "url"; next }
        { v = $0; gsub(/^[ \t]*<(string|integer)>|<\/(string|integer)>[ \t]*$/, "", v)
          if (want == "dig") cd = v
          else if (want == "sz") cs = v
          else if (want == "url" && v ~ /\/InstallAssistant\.pkg$/) { pkg = v; dig = cd; sz = cs }
          else if (want == "dist" && v ~ /\.dist$/) dist = v
          want = "" }
        END { flush() }' "$CATF" > "$TMPD/full"
    : > "$TMPD/cands"
    while IFS='|' read -r pid url dig sz dist; do
        [ -n "$dist" ] || continue
        set -- $(dist_vb "$dist")
        v=$1; b=$2
        [ "${v%%.*}" = "$w" ] || continue
        echo "$v|$b|$url|$dig|$sz" >> "$TMPD/cands"
    done < "$TMPD/full"
    vb_sort < "$TMPD/cands" > "$TMPD/c3"
    [ -s "$TMPD/c3" ]
}
cat_legacy_cands() { # cat_legacy_cands 10.13|10.14|10.15 -> $TMPD/pk (every package) and $TMPD/c3: "version|build|product"
    local w=$1 pid dist v b
    cat_fetch || return 1
    awk '
        /^[ \t]*<key>[0-9][0-9][0-9]-[0-9][0-9][0-9][0-9][0-9]<\/key>[ \t]*$/ { v = $0; gsub(/^[ \t]*<key>|<\/key>[ \t]*$/, "", v); pid = v; next }
        /<dict>/ { url = ""; sz = ""; dig = "" }
        /<key>Digest<\/key>/ { want = "dig"; next }
        /<key>Size<\/key>/ { want = "sz"; next }
        /<key>URL<\/key>/ { want = "url"; next }
        /<key>English<\/key>/ { want = "dist"; next }
        /<\/dict>/ { if (pid != "" && url != "") { n = url; sub(/.*\//, "", n); print pid "|" n "|" url "|" sz "|" dig } url = ""; want = ""; next }
        { v = $0; gsub(/^[ \t]*<(string|integer)>|<\/(string|integer)>[ \t]*$/, "", v)
          if (want == "dig") dig = v
          else if (want == "sz") sz = v
          else if (want == "url") url = v
          else if (want == "dist" && v ~ /\.dist$/ && pid != "") print pid "|DIST|" v
          want = "" }' "$CATF" > "$TMPD/pk"
    : > "$TMPD/cands"
    for pid in $(awk -F'|' '$2 == "InstallAssistantAuto.pkg" { print $1 }' "$TMPD/pk"); do
        dist=$(awk -F'|' -v p="$pid" '$1 == p && $2 == "DIST" { print $3; exit }' "$TMPD/pk")
        [ -n "$dist" ] || continue
        set -- $(dist_vb "$dist")
        v=$1; b=$2
        case $v in "$w"|"$w".*) echo "$v|$b|$pid" >> "$TMPD/cands" ;; esac
    done
    vb_sort < "$TMPD/cands" > "$TMPD/c3"
    [ -s "$TMPD/c3" ]
}
# The Mac making the stick must be able to run the installer's createinstallmedia: the oldest Mac OS X its x86_64 slice
# is built for (LC_VERSION_MIN_MACOSX / LC_BUILD_VERSION, read from Apple's packages on 21 Nov 2026): 10.13 / 10.14
# 10.8, 10.15 / 11 / 12 10.9, 13 10.12, 14 / 15 10.13, 26 10.15. Darwin numbers here.
cim_min() { case $1 in 10.13|10.14) echo 12 ;; 10.15|11|12) echo 13 ;; 13) echo 16 ;; 14|15) echo 17 ;; 26) echo 19 ;; *) echo 0 ;; esac; }
darwin_name() { case $1 in 12) echo 10.8 ;; 13) echo 10.9 ;; 16) echo 10.12 ;; 17) echo 10.13 ;; 19) echo 10.15 ;; *) echo "Darwin $1" ;; esac; }
# use_cache MB name: the cache folder that already holds name (a download to resume or reuse: the default one, or an
# "5920G-macOS-installers" folder another run put on another volume), else one with MB free (space_for)
use_cache() {
    local need=$1 name=$2 c have
    { echo "$CACHE"; for c in /Volumes/*/5920G-macOS-installers; do [ -d "$c" ] && echo "$c"; done; } > "$TMPD/caches"
    while IFS= read -r c; do
        if [ -e "$c/$name" ] || [ -e "$c/$name.part" ]; then
            [ "$c" = "$CACHE" ] || say "  The earlier download is in $c: continuing there."
            CACHE=$c
            have=$(( $(kb "$c/$name") / 1024 + $(kb "$c/$name.part") / 1024 ))
            need=$(( need - have ))
            [ "$need" -lt 500 ] && need=500
            break
        fi
    done < "$TMPD/caches"
    space_for "$need"
}
hex2bin() { local h=$1 o=""; while [ -n "$h" ]; do o="$o\\x${h:0:2}"; h=${h:2}; done; printf "$o"; }   # no xxd needed
pbzx_xz() {          # pbzx_xz Payload out: a pbzx payload's chunks (xz streams) back to back -> one .xz file tar reads
    local in=$1 out=$2 sz off len m
    [ "$(od -An -tx1 -N4 "$in" | tr -d ' \n')" = 70627a78 ] || return 1
    sz=$(wc -c < "$in" | tr -d ' ')
    off=12
    : > "$out" || return 1
    while [ "$off" -lt "$sz" ]; do
        len=$(od -An -tu1 -j $((off + 8)) -N8 "$in" | awk '{ for (i = 1; i <= NF; i++) n = n * 256 + $i } END { printf "%.0f\n", n }')
        m=$(od -An -tx1 -j $((off + 16)) -N6 "$in" | tr -d ' \n')
        [ "$m" = fd377a585a00 ] || return 1      # a stored chunk (none in Apple's app payloads): not this way
        tail -c +$((off + 17)) "$in" | head -c "$len" >> "$out" || return 1
        off=$((off + 16 + len))
    done
    [ "$off" = "$sz" ]
}
dl_apple_dmg() {     # 10.7, 10.8, 10.10, 10.11, 10.12: Apple's InstallMacOSX.dmg / InstallOS.dmg
    local w=$1 url=$2 f
    use_cache 12000 "$w-$(basename "$url")" || return 1
    f="$CACHE/$w-$(basename "$url")"
    say "  Downloading $(basename "$url") for $w from Apple (it resumes if interrupted)…"
    fetch "$url" "$f" || { warn "The download failed. Check the network and try again: it resumes."; return 1; }
    from_image "$f" "$w"
}
# 10.9: Apple has no public download. Mavericks Forever (mavericksforever.com/get.sh, Wowfunhappy with Krackers, Jazzzny,
# dosdude1's donated board identifiers) asks Apple's recovery server for the OSInstaller payload of a Mavericks-era Mac
# and gets InstallESD.dmg from oscdn.apple.com. Same requests here, built in (19 Nov); the file is checked against the
# SHA-256 that script pins (plain http download), kept in the cache and used like any InstallESD (BaseSystem + Packages).
MF_URL='http://oscdn.apple.com/content/downloads/33/62/031-10295/gho4r94w66f5v4ujm0sz7k1m0hua68i6oo/OSInstaller/InstallESD.dmg'
MF_SHA='c861fd59e82bf777496809a0d2a9b58f66691ee56738031f55874a3fe1d7c3ff'
sha256_of() { openssl dgst -sha256 < "$1" 2>/dev/null | awk '{print $NF}'; }
mf_info() {          # Apple's recovery server: the Mavericks OSInstaller payload -> MF_AU (its URL), MF_AT (its token)
    local cid sid key info
    MF_AU=""; MF_AT=""
    cid=$(hexid 16)
    sid=$(curl -fs --max-time 30 -c - http://osrecovery.apple.com/ | tail -n 1 | awk '{print $NF}')
    [ -n "$sid" ] || { warn "Apple's recovery server (osrecovery.apple.com) did not answer. Check the network and try again."; return 1; }
    {   hex2bin "$cid"
        hex2bin "$(echo "$sid" | awk -F'~' '{print $2}')"
        hex2bin 003EE1E6AC14
        printf '%s' 'C0243070168G3M91FMac-3CBD00234E554E41' | openssl dgst -sha256 -binary
        printf '\314\314\314\314\314\314\314\314\314\314'
    } > "$TMPD/mfkey"
    key=$(openssl dgst -sha256 -binary < "$TMPD/mfkey" | od -An -tx1 | tr -d ' \n' | tr 'a-f' 'A-F')
    printf 'cid=%s\nsn=%s\nbid=%s\nk=%s' "$cid" C0243070168G3M91F Mac-3CBD00234E554E41 "$key" > "$TMPD/mfpost"
    info=$(curl -fs --max-time 60 -X POST -H 'Content-Type: text/plain' --cookie "session=$sid" --data-binary @"$TMPD/mfpost" \
           http://osrecovery.apple.com/InstallationPayload/OSInstaller | tr -d '\r')
    MF_AU=$(echo "$info" | sed -n 's/^AU: //p'); MF_AT=$(echo "$info" | sed -n 's/^AT: //p')
    [ "$MF_AU" = "$MF_URL" ] && [ -n "$MF_AT" ] || { warn "Apple's server did not offer the Mavericks InstallESD (answer: ${MF_AU:-none})"; return 1; }
}
# url_len url [header]: "HTTP-code bytes" of a download, from a one-byte range request (it also shows the server resumes)
url_len() {
    local u=$1
    shift
    curl -sS -L --max-time 30 -A "$UA" ${1:+-H "$1"} -r 0-0 -D - -o /dev/null "$u" 2>/dev/null | tr -d '\r' | awk '
        /^HTTP\// { c = $2 } tolower($1) == "content-range:" { n = $NF; sub(/.*\//, "", n) } tolower($1) == "content-length:" { l = $2 }
        END { if (n == "") n = l; print (c == "" ? "000" : c) " " (n == "" ? 0 : n) }'
}
url_tail() { curl -sS -L --max-time 60 -A "$UA" ${2:+-H "$2"} -r -512 -o "$TMPD/tail" "$1" 2>/dev/null && [ "$(head -c 4 "$TMPD/tail")" = koly ]; }
url_head4() { curl -sS -L --max-time 30 -A "$UA" -r 0-3 "$1" 2>/dev/null; }
dl_mavericks() {
    local w=$1 f x
    use_cache 6000 10.9-InstallESD.dmg || return 1
    f="$CACHE/10.9-InstallESD.dmg"
    if [ -f "$f" ]; then
        say "  Checking the earlier download $(basename "$f")…"
        if [ "$(sha256_of "$f")" = "$MF_SHA" ]; then from_image "$f" "$w"; return $?; fi
        warn "It does not match Apple's file: downloading it again."
        rm -f "$f"
    fi
    for x in curl openssl; do command -v $x >/dev/null 2>&1 || { warn "$x is not on $this, so this download cannot be made here. Use another source."; return 1; }; done
    echo test | openssl dgst -sha256 >/dev/null 2>&1 || { warn "The openssl on $this has no SHA-256, so the download cannot be checked. Use another source."; return 1; }
    say "  Asking Apple's recovery server for the Mavericks installer…"
    mf_info || return 1
    set -- $(url_len "$MF_AU" "Cookie: AssetToken=$MF_AT")
    DLTOT=${2:-0}; [ "$DLTOT" -gt 1000000000 ] 2>/dev/null || DLTOT=5300000000
    say "  Downloading InstallESD.dmg for OS X 10.9.5, $((DLTOT / 1000000)) MB (it resumes if interrupted)…"
    curl_dl "$MF_AU" "$f.part" --retry 3 -H "Cookie: AssetToken=$MF_AT" || { warn "The download failed. Check the network and try again: it resumes."; return 1; }
    say "  Checking its SHA-256…"
    if [ "$(sha256_of "$f.part")" != "$MF_SHA" ]; then warn "SHA-256 mismatch: download deleted"; rm -f "$f.part"; return 1; fi
    mv "$f.part" "$f" || return 1
    from_image "$f" "$w"
}
dl_catalog() {       # 11 - 26: InstallAssistant.pkg from Apple's software update catalog, any build it lists (newest first)
    local w=$1 m v b url dig sz f got
    m=$(cim_min "$w")
    if [ -z "$DLONLY" ] && [ "$DARWIN" -lt "$m" ]; then
        # 21 Nov: the stick is written by the installer's own createinstallmedia (built for that Mac OS X and later)
        warn "macOS $w's installer is written to the stick by its createinstallmedia, which needs $(osname "$(darwin_name "$m")")"
        warn "or later on the Mac that makes the stick ($this runs $(sw_vers -productVersion 2>/dev/null))."
        warn "\"Recovery image from Apple\" works from $this (700 MB, installs over the network); \"Download only\""
        warn "keeps the full installer in the cache for a newer Mac."
        return 1
    fi
    cat_full_cands "$w" || { warn "Apple's catalog lists no full installer for macOS $w right now."; return 1; }
    set --
    while IFS='|' read -r v b url dig sz; do set -- "$@" "macOS $v ($b)|$(( ${sz:-0} / 1000000 )) MB"; done < "$TMPD/c3"
    menu "Which macOS $w build?" 1 "$@"
    [ "$PICK" = 0 ] && return 1
    IFS='|' read -r v b url dig sz <<EOF
$(sed -n "${PICK}p" "$TMPD/c3")
EOF
    use_cache $(( ${sz:-16000000000} / 1000000 + 2000 )) "InstallAssistant-$v-$b.pkg" || return 1
    f="$CACHE/InstallAssistant-$v-$b.pkg"
    say "  Downloading InstallAssistant.pkg for macOS $v ($b), $(( ${sz:-0} / 1000000 )) MB (it resumes if interrupted)…"
    fetch "$url" "$f" || { warn "The download failed. Check the network and try again: it resumes."; return 1; }
    got=$(wc -c < "$f" | tr -d ' ')
    if [ -n "$sz" ] && [ "$got" != "$sz" ]; then
        [ "$got" -gt "$sz" ] && rm -f "$f"
        warn "$(basename "$f") is $got bytes, the catalog says $sz: choose Download again (it resumes)"; return 1
    fi
    if [ -n "$dig" ] && [ ! -f "$f.sha1ok" ]; then
        say "  Checking its SHA-1 against the catalog…"
        got=$(shasum -a 1 "$f" | cut -d' ' -f1)
        [ "$got" = "$dig" ] || { warn "SHA-1 mismatch (catalog $dig, file $got): download deleted"; rm -f "$f"; return 1; }
        : > "$f.sha1ok"
    fi
    from_pkg "$f" "$w"
}
# 10.13 - 10.15 (19 Nov): Apple's App Store pages and softwareupdate only serve these to Macs that can run them, so
# "Download" could not get them from this laptop or from a newer Mac. The software update catalog still lists the
# installer's parts (BaseSystem.dmg, InstallESDDmg.pkg, AppleDiagnostics.dmg, InstallInfo.plist: what the Install app
# keeps in Contents/SharedSupport). They are fetched from swcdn.apple.com on any host, checked (size of every part,
# SHA-1 where the catalog has one, BaseSystem.dmg against its chunklist) and kept in the cache as a SharedSupport
# folder. InstallESDDmg.pkg is a disk image as well (it ends with the UDIF trailer): stored as InstallESD.dmg with
# InstallInfo.plist pointing at it, the way the Install app itself does after its download.
# The stick: BaseSystem restored, then the SharedSupport folder copied into the Install app that BaseSystem carries
# (no createinstallmedia: works from 10.6 up).  Returns 2 when the catalog has nothing for that release.
dl_legacy() {
    local w=$1 pid name url sz dig v b d f got
    cat_legacy_cands "$w" || { warn "Apple's catalog lists no installer for $w right now."; return 2; }
    set --
    while IFS='|' read -r v b pid; do
        sz=$(awk -F'|' -v p="$pid" '$1 == p && $2 == "InstallESDDmg.pkg" { print $4; exit }' "$TMPD/pk")
        set -- "$@" "$v ($b)|$(( ${sz:-0} / 1000000 + 500 )) MB, product $pid"
    done < "$TMPD/c3"
    menu "Which $w build?" 1 "$@"
    [ "$PICK" = 0 ] && return 1
    IFS='|' read -r v b pid <<EOF
$(sed -n "${PICK}p" "$TMPD/c3")
EOF
    sz=$(awk -F'|' -v p="$pid" '$1 == p && $2 == "InstallESDDmg.pkg" { print $4; exit }' "$TMPD/pk")
    use_cache $(( ${sz:-8000000000} / 1000000 + 1500 )) "$w-SharedSupport-$v-$b" || return 1
    d="$CACHE/$w-SharedSupport-$v-$b"
    mkdir -p "$d/SharedSupport" || return 1
    for name in InstallInfo.plist BaseSystem.chunklist BaseSystem.dmg AppleDiagnostics.chunklist AppleDiagnostics.dmg InstallESDDmg.pkg; do
        IFS='|' read -r url sz dig <<EOF
$(awk -F'|' -v p="$pid" -v n="$name" '$1 == p && $2 == n { print $3 "|" $4 "|" $5; exit }' "$TMPD/pk")
EOF
        [ -n "$url" ] || { warn "Apple's product $pid has no $name. Pick another build."; return 1; }
        f="$d/SharedSupport/$name"
        [ "$name" = InstallESDDmg.pkg ] && f="$d/SharedSupport/InstallESD.dmg"
        [ "$name" = InstallInfo.plist ] && f="$d/InstallInfo.catalog.plist"
        if [ -f "$f" ] && [ -n "$sz" ] && [ "$(wc -c < "$f" | tr -d ' ')" = "$sz" ]; then
            say "  Already downloaded: $name."
        else
            say "  Downloading $name ($(( ${sz:-0} / 1000000 )) MB, it resumes if interrupted)…"
            fetch "$url" "$f" || { warn "The download of $name failed. Check the network and try again: it resumes."; return 1; }
        fi
        got=$(wc -c < "$f" | tr -d ' ')
        [ -z "$sz" ] || [ "$got" = "$sz" ] || { [ "$got" -gt "$sz" ] && rm -f "$f"
            warn "$name is $got bytes, the catalog says $sz: choose Download again (it resumes)"; return 1; }
        if [ -n "$dig" ] && [ ! -f "$d/$name.sha1ok" ]; then
            say "  Checking the SHA-1 of $name against the catalog…"
            got=$(openssl dgst -sha1 < "$f" 2>/dev/null | awk '{print $NF}')
            [ "$got" = "$dig" ] || { warn "SHA-1 mismatch for $name (catalog $dig, file $got): deleted"; rm -f "$f"; return 1; }
            : > "$d/$name.sha1ok"
        fi
    done
    if [ ! -f "$d/basesystem.verified" ]; then
        verify_chunklist "$d/SharedSupport/BaseSystem.dmg" "$d/SharedSupport/BaseSystem.chunklist" || {
            warn "BaseSystem.dmg does not match its chunklist: deleted"; rm -f "$d/SharedSupport/BaseSystem.dmg"; return 1; }
        : > "$d/basesystem.verified"
    fi
    # the Install app's own change after its download: the payload is InstallESD.dmg, no chunklist
    fix_installinfo "$d/InstallInfo.catalog.plist" "$d/SharedSupport/InstallInfo.plist" || return 1
    from_ss "$d/SharedSupport" "$w"
}
fix_installinfo() {  # fix_installinfo catalog-plist out: the Install app's own change after its download: the payload is
                     # InstallESD.dmg (com.apple.dmg.InstallESD), its chunklist keys gone
    awk '
        /<key>Payload Image Info<\/key>/ { p = 1 }
        p && /<\/dict>/ { p = 0 }
        p && /<key>chunklist(URL|id)<\/key>/ { getline; next }
        p { sub(/InstallESDDmg\.pkg/, "InstallESD.dmg"); sub(/com\.apple\.pkg\.InstallESDDmg/, "com.apple.dmg.InstallESD") }
        { print }' "$1" > "$2" || return 1
    grep -q 'InstallESD.dmg' "$2" || { warn "InstallInfo.plist has an unexpected layout"; return 1; }
}
# from_product folder wanted: Apple's 10.13 - 10.15 catalog download (InstallAssistantAuto.pkg, InstallESDDmg.pkg,
# BaseSystem.dmg/.chunklist, AppleDiagnostics.dmg/.chunklist, InstallInfo.plist) -> its SharedSupport folder, made next
# to the parts (hard links: no copy; a copy on a volume without them) -> from_ss. 2 = not such a folder
from_product() {
    local p=${1%/} w=$2 d f s esd
    esd=$p/InstallESD.dmg; [ -f "$esd" ] || esd=$p/InstallESDDmg.pkg
    for f in "$esd" "$p/BaseSystem.dmg" "$p/BaseSystem.chunklist" "$p/InstallInfo.plist"; do [ -f "$f" ] || return 2; done
    say "  Using the product folder's own parts ($(basename "$esd"), BaseSystem.dmg ...): no createinstallmedia needed."
    # InstallESDDmg.pkg is a disk image (it ends with the UDIF trailer), used as InstallESD.dmg as it is
    [ "$(tail -c 512 "$esd" 2>/dev/null | head -c 4)" = koly ] || { warn "$(basename "$esd") is not a disk image: download it again."; return 1; }
    d="$p/SharedSupport"
    mkdir -p "$d" || { warn "cannot write to $p"; return 1; }
    for f in BaseSystem.dmg BaseSystem.chunklist AppleDiagnostics.dmg AppleDiagnostics.chunklist InstallESD.dmg; do
        s=$p/$f; [ "$f" = InstallESD.dmg ] && s=$esd
        [ -f "$s" ] || continue
        [ -f "$d/$f" ] && [ "$(kb "$d/$f")" = "$(kb "$s")" ] && continue       # linked / copied before
        rm -f "$d/$f"
        if ! ln -f "$s" "$d/$f" 2>>"$LOGF"; then
            [ "$(free_mb "$p")" -ge $(( $(kb "$s") / 1024 + 300 )) ] || { warn "That volume has no hard links and no room for a copy of $f. Move the folder to a Mac OS Extended or APFS volume."; return 1; }
            say "  This volume has no hard links: copying ${f}…"
            cp "$s" "$d/$f" || { rm -f "$d/$f"; return 1; }
        fi
    done
    fix_installinfo "$p/InstallInfo.plist" "$d/InstallInfo.plist" || return 1
    [ -n "$SUDO_UID" ] && chown -R "$SUDO_UID" "$d" 2>/dev/null
    from_ss "$d" "$w"
}
# from_ss folder wanted: a SharedSupport folder (this script's download, or Contents/SharedSupport of a 10.13 - 10.15
# Install app) -> SKIND=ss
from_ss() {
    local d=${1%/} w=$2 f app
    for f in BaseSystem.dmg BaseSystem.chunklist InstallInfo.plist; do
        [ -f "$d/$f" ] || { warn "$d has no $f"; return 1; }
    done
    [ -f "$d/InstallESD.dmg" ] || [ -f "$d/InstallESDDmg.pkg" ] || { warn "$d has no InstallESD.dmg / InstallESDDmg.pkg"; return 1; }
    say "  Opening BaseSystem.dmg…"
    attach "$d/BaseSystem.dmg" || { warn "BaseSystem.dmg does not open (hdiutil failed). Download it again, or use another source."; return 1; }
    check_ver "$(volver "$ATT_MP")" "$w" || return 1
    app=$(ls -d "$ATT_MP"/Install*.app 2>/dev/null | head -1)
    [ -n "$app" ] || { warn "This BaseSystem has no Install app to put the installer files into, so it cannot be used this way. Use another source."; return 1; }
    SKIND=ss; SPATH=$d; SBASE=$ATT_MP
    SMB=$(( $(df -k "$ATT_MP" | awk 'NR==2{print int($3 / 1024)}') + $(kb "$d") / 1024 + 700 ))
    return 0
}
dl_su() {            # 10.13 - 10.15, only when the catalog has nothing: softwareupdate (this Mac 10.15+), else the App Store page
    local w=$1 store=$2 vers v app x
    if [ "$DARWIN" -ge 19 ]; then
        say "  Asking Software Update which full installers it offers…"
        vers=$(softwareupdate --list-full-installers 2>/dev/null | sed -n 's/.*Version: \([0-9.]*\),.*/\1/p' |
               awk -v w="$w" 'index($0, w) == 1 && (length($0) == length(w) || substr($0, length(w) + 1, 1) == ".")')
        if [ -n "$vers" ]; then
            set --; for v in $vers; do set -- "$@" "$v"; done
            menu "Which $w version?" 1 "$@"
            [ "$PICK" = 0 ] && return 1
            v=$(echo "$vers" | sed -n "${PICK}p")
            [ "$(free_mb /)" -ge 16000 ] || { warn "Software Update puts the app into /Applications and needs 16000 MB free on the start-up disk ($(free_mb /) MB free). Free some space and try again."; return 1; }
            say "  Downloading the full macOS $v installer with Software Update (the app goes to /Applications)…"
            softwareupdate --fetch-full-installer --full-installer-version "$v" || { warn "Software Update could not download it (details above). Try again, or use another source."; return 1; }
            app=""
            while IFS= read -r x; do [ "$(app_rel "$x")" = "$w" ] && app_full "$x" && { app=$x; break; }; done <<EOF
$(ls -dt /Applications/Install\ macOS*.app 2>/dev/null)
EOF
            [ -n "$app" ] && { from_app "$app" "$w"; return $?; }
        fi
        warn "Software Update on $this does not offer $w."
    fi
    if [ -n "$BATCH" ]; then
        say "  Apple's App Store page for $w: macappstores://apps.apple.com/app/id$store?mt=12 (the app then shows up as an Install app)"
        return 1
    fi
    say "  Opening the App Store page for $w (Apple's link). When the Install macOS app is in /Applications,"
    say "  come back here and choose \"Use a file\" with that app."
    open "macappstores://apps.apple.com/app/id$store?mt=12" 2>/dev/null
    return 1
}
hexid() { od -An -tx1 -N$(( $1 / 2 )) /dev/urandom | tr -d ' \n' | tr 'a-f' 'A-F'; }
rec_info() {         # rec_info board MLB os: Apple's recovery server -> REC_AU REC_AT (image), REC_CU REC_CT (chunklist), REC_AP
    local bid=$1 mlb=$2 os=$3 sess info
    REC_AU=""; REC_AT=""; REC_CU=""; REC_CT=""; REC_AP=""
    sess=$(curl -fsS -D - -o /dev/null --max-time 30 -A "$UA" -H 'Host: osrecovery.apple.com' -H 'Connection: close' \
           http://osrecovery.apple.com/ 2>/dev/null | tr -d '\r' | sed -n 's/^[Ss]et-[Cc]ookie: *\(session=[^;]*\).*/\1/p' | head -1)
    [ -n "$sess" ] || { warn "Apple's recovery server (osrecovery.apple.com) did not answer. Check the network and try again."; return 1; }
    printf 'cid=%s\nsn=%s\nbid=%s\nk=%s\nfg=%s\nos=%s' "$(hexid 16)" "$mlb" "$bid" "$(hexid 64)" "$(hexid 64)" "$os" > "$TMPD/post"
    info=$(curl -fsS --max-time 60 -A "$UA" -H 'Host: osrecovery.apple.com' -H 'Connection: close' -H "Cookie: $sess" \
           -H 'Content-Type: text/plain' --data-binary @"$TMPD/post" http://osrecovery.apple.com/InstallationPayload/RecoveryImage 2>/dev/null | tr -d '\r')
    REC_AU=$(echo "$info" | sed -n 's/^AU: //p'); REC_AT=$(echo "$info" | sed -n 's/^AT: //p')
    REC_CU=$(echo "$info" | sed -n 's/^CU: //p'); REC_CT=$(echo "$info" | sed -n 's/^CT: //p')
    REC_AP=$(echo "$info" | sed -n 's/^AP: //p')
    [ -n "$REC_AU" ] && [ -n "$REC_CU" ] || { warn "Apple's recovery server sent no image for board $bid. Try again later, or use another source."; return 1; }
}
cnk_total() { od -An -v -tu4 -j36 -N$((36 * $(od -An -tu4 -j12 -N4 "$1" | tr -d ' '))) "$1" | tr -s ' \n' '\n\n' | grep -v '^$' | awk 'NR % 9 == 1 { t += $1 } END { printf "%.0f\n", t }'; }
dl_recovery() {      # recovery image via osrecovery.apple.com (macrecovery protocol), verified against its chunklist
    local w=$1 bid=$2 mlb=$3 os=$4 d dmg cnk
    use_cache 3000 "recovery-$1" || return 1
    d="$CACHE/recovery-$1"
    mkdir -p "$d" || return 1
    say "  Asking Apple's recovery server for $w (board $bid)…"
    rec_info "$bid" "$mlb" "$os" || return 1
    say "  Product $REC_AP."
    dmg="$d/$(basename "${REC_AU%%\?*}")"; cnk="$d/$(basename "${REC_CU%%\?*}")"
    # 2.8.1: a finished, verified image is used whichever product it was; an unfinished one only resumes when it is
    # the same product (Apple moves on: another product's half image cannot be resumed)
    if [ -f "$dmg" ] && [ -f "$cnk" ]; then
        if [ -f "$d/verified" ] || { [ ! -f "$d/product" ] && verify_chunklist "$dmg" "$cnk" >/dev/null 2>&1 && : > "$d/verified"; }; then
            say "  Already downloaded and checked: $(basename "$dmg")."
            SKIND=recovery; SPATH=$d; SMB=$(( $(kb "$d") / 1024 + 300 ))
            return 0
        fi
    fi
    [ "$(cat "$d/product" 2>/dev/null)" = "$REC_AP" ] || rm -f "$d"/*.dmg "$d"/*.chunklist "$d/verified"
    echo "$REC_AP" > "$d/product"
    curl -fsSL --retry 3 -A "$UA" -H "Cookie: AssetToken=$REC_CT" -o "$cnk" "$REC_CU" || { warn "The chunklist download failed. Check the network and try again."; return 1; }
    DLTOT=$(cnk_total "$cnk")
    say "  Downloading $(basename "$dmg"), $(( ${DLTOT:-0} / 1000000 )) MB (it resumes if interrupted)…"
    curl_dl "$REC_AU" "$dmg" --retry 3 -A "$UA" -H "Cookie: AssetToken=$REC_AT" || { warn "The image download failed. Check the network and try again: it resumes."; return 1; }
    verify_chunklist "$dmg" "$cnk" || { warn "The image does not match its chunklist, so it was deleted. Download it again."; rm -f "$dmg"; return 1; }
    : > "$d/verified"
    SKIND=recovery; SPATH=$d
    SMB=$(( $(kb "$d") / 1024 + 300 ))
    return 0
}
cnk_sig() {          # cnk_sig chunklist: 0 = signed by Apple, 1 = not, 3 = no Python on this Mac to check it
    local cnk=$1 py
    case $cnk in /*) ;; *) cnk="$PWD/$cnk" ;; esac
    for py in /usr/bin/python /Library/Developer/CommandLineTools/usr/bin/python3 /usr/local/bin/python3 /opt/homebrew/bin/python3 $(command -v python3 2>/dev/null); do
        [ -x "$py" ] || continue
        ( cd "$TMPD" && "$py" - "$cnk" ) <<'EOF' && return 0
import sys, hashlib, struct
# Apple EFI ROM public key 1 (as in OpenCorePkg macrecovery.py); chunklist signature method 1 = RSA-2048 PKCS#1 v1.5 SHA-256
K = int('C3E748CAD9CD384329E10E25A91E43E1A762FF529ADE578C935BDDF9B13F2179D4855E6FC89E9E29CA12517D17DFA1EDCE0BEBF0EA7B461FFE61D94E2BDF72C196F89ACD3536B644064014DAE25A15DB6BB0852ECBD120916318D1CCDEA3C84C92ED743FC176D0BACA920D3FCF3158AFF731F88CE0623182A8ED67E650515F75745909F07D415F55FC15A35654D118C55A462D37A3ACDA08612F3F3F6571761EFCCBCC299AEE99B3A4FD6212CCFFF5EF37A2C334E871191F7E1C31960E010A54E86FA3F62E6D6905E1CD57732410A3EB0C6B4DEFDABE9F59BF1618758C751CD56CEF851D1C0EAA1C558E37AC108DA9089863D20E2E7E4BF475EC66FE6B3EFDCF', 16)
d = open(sys.argv[1], 'rb').read()
n = struct.unpack('<Q', d[12:20])[0]; so = struct.unpack('<Q', d[28:36])[0]
if ord(d[10:11]) != 1: sys.exit(2)
sig = d[so:so + 256]
s = 0
for c in reversed(bytearray(sig)): s = s * 256 + c
dig = hashlib.sha256(d[:so]).hexdigest()
want = int('1' + 'f' * 404 + '003031300d060960864801650304020105000420' + dig, 16)
sys.exit(0 if pow(s, 0x10001, K) == want else 1)
EOF
        return 1
    done
    return 3
}
verify_chunklist() { # every chunk's SHA-256 (chunklist v1, method 1); the RSA signature too when a Python is around
    local dmg=$1 cnk=$2 n off size hash i=0 got py
    case $cnk in /*) ;; *) cnk="$PWD/$cnk" ;; esac
    [ "$(head -c 4 "$cnk")" = CNKL ] || { warn "The chunklist Apple sent is not valid. Try again."; return 1; }
    n=$(od -An -tu4 -j12 -N4 "$cnk" | tr -d ' ')
    [ "${n:-0}" -gt 0 ] || return 1
    say "  Checking $n chunks…"
    off=0
    # each entry: 4-byte little-endian size + 32-byte SHA-256 (od prints the size as an unsigned int, the hash as hex bytes)
    od -An -v -tu4 -j36 -N$((36 * n)) "$cnk" | tr -s ' \n' '\n\n' | grep -v '^$' | awk 'NR % 9 == 1' > "$TMPD/sizes"
    od -An -v -tx1 -j36 -N$((36 * n)) "$cnk" | tr -s ' \n' '\n\n' | grep -v '^$' | \
        awk '{ i = (NR - 1) % 36; if (i >= 4) h = h $1; if (i == 35) { print h; h = "" } }' > "$TMPD/hashes"
    [ "$(wc -l < "$TMPD/sizes" | tr -d ' ')" = "$n" ] && [ "$(wc -l < "$TMPD/hashes" | tr -d ' ')" = "$n" ] || { warn "The chunklist is incomplete. Try again."; return 1; }
    paste -d' ' "$TMPD/sizes" "$TMPD/hashes" > "$TMPD/chunks2"
    while read -r size hash; do
        i=$((i + 1))
        if [ $((off % 1048576)) -eq 0 ]; then
            got=$(dd if="$dmg" bs=1048576 skip=$((off / 1048576)) count=$(((size + 1048575) / 1048576)) 2>/dev/null | head -c "$size" | shasum -a 256 | cut -d' ' -f1)
        else
            got=$(dd if="$dmg" bs=1 skip="$off" count="$size" 2>/dev/null | shasum -a 256 | cut -d' ' -f1)
        fi
        [ "$got" = "$hash" ] || { warn "Chunk $i does not match its hash."; return 1; }
        off=$((off + size))
    done < "$TMPD/chunks2"
    [ "$(wc -c < "$dmg" | tr -d ' ')" = "$off" ] || { warn "The image is $(wc -c < "$dmg") bytes, but its chunklist says $off."; return 1; }
    cnk_sig "$cnk"
    case $? in
        0) say "  The chunklist is signed by Apple (checked)." ;;
        3) say "  The chunk hashes match (no Python here, so Apple's signature on the chunklist was not checked)." ;;
        *) warn "The chunklist is not signed by Apple, so the image is not used. Download it again."; return 1 ;;
    esac
    return 0
}

# ---------------------------------------------------------------- self-test (EFI5920G_SELFTEST=1)
# 2.8.1 (21 Nov, "triple check the downloading of every macOS version"): every release's Apple sources, checked the way
# the downloads check them but without the big downloads - the server answers, the size Apple states, the file's own
# magic at both ends (UDIF "koly" trailer, xar header), every catalog part, chunklists with Apple's signature and their
# total = the image's size, Mavericks Forever's payload URL = the pinned one. Ranges (as resuming needs) are used for
# sizes. Also runs on Linux (curl, od, awk, openssl; python3 for signatures). Output: one ST| line per check.
ST_OK=0; ST_BAD=0
st() { if [ "$1" = OK ]; then ST_OK=$((ST_OK + 1)); else ST_BAD=$((ST_BAD + 1)); fi; echo "ST|$1|$2|$3|$4"; logf "ST $1 $2 $3 $4"; }
st_url() {           # st_url release what url [header]: size + range support + trailer of one download
    local id=$1 what=$2 u=$3 h=$4 c n
    https_ok || u="http://${u#https://}"
    set -- $(url_len "$u" "$h"); c=$1; n=$2
    case $c in 200|206) ;; *) st BAD "$id" "$what" "HTTP $c for $u"; return 1 ;; esac
    [ "$c" = 206 ] || { st BAD "$id" "$what" "no range support (resume would fail): $u"; return 1; }
    if url_tail "$u" "$h"; then st OK "$id" "$what" "$((n / 1000000)) MB, resumable, disk image trailer"; ST_N=$n; return 0; fi
    st BAD "$id" "$what" "$((n / 1000000)) MB but no UDIF trailer at its end: $u"; return 1
}
selftest() {
    local r id name apple bid mlb os v b pid url dig sz n t cnk name2 tot
    echo "Self-test of every release's Apple sources (no big downloads) - $(date '+%Y-%m-%d %H:%M'), $(uname -s) $(uname -r)"
    CACHE=$TMPD/st-cache; mkdir -p "$CACHE"
    for r in "${REL[@]}"; do
        id=$(field "$r" 1); name=$(field "$r" 2); apple=$(field "$r" 6); bid=$(field "$r" 7); mlb=$(field "$r" 8); os=$(field "$r" 9)
        [ -n "$EFI5920G_SELFTEST_REL" ] && case " $EFI5920G_SELFTEST_REL " in *" $id "*) ;; *) continue ;; esac
        echo "== $name"
        case $apple in
            '') st OK "$id" download "none: the install DVD (or an image of it) is the source" ;;
            mf)
                if mf_info >/dev/null 2>&1; then
                    st OK "$id" "Mavericks Forever" "Apple's server offers the pinned InstallESD.dmg URL"
                    st_url "$id" InstallESD.dmg "$MF_AU" "Cookie: AssetToken=$MF_AT"
                else st BAD "$id" "Mavericks Forever" "no OSInstaller payload (${MF_AU:-no answer})"; fi ;;
            catalog)
                if cat_full_cands "$id" >/dev/null 2>&1; then
                    n=$(wc -l < "$TMPD/c3" | tr -d ' ')
                    IFS='|' read -r v b url dig sz < "$TMPD/c3"
                    st OK "$id" catalog "$n build(s), newest $v ($b); $(awk -F'|' '{ printf "%s%s (%s)", (NR > 1 ? ", " : ""), $1, $2 }' "$TMPD/c3")"
                    if st_url "$id" "InstallAssistant.pkg $v" "$url"; then
                        [ "$ST_N" = "$sz" ] && st OK "$id" "size $v" "$sz bytes = the catalog's" || st BAD "$id" "size $v" "server $ST_N, catalog $sz"
                        [ "$(url_head4 "$url")" = 'xar!' ] && st OK "$id" "package $v" "xar package that is also a disk image (SharedSupport.dmg)" \
                            || st BAD "$id" "package $v" "no xar header"
                    fi
                    t=$(cim_min "$id"); st OK "$id" "host" "createinstallmedia runs on $(osname "$(darwin_name "$t")")+ (Darwin $t)"
                else st BAD "$id" catalog "no InstallAssistant.pkg for macOS $id in Apple's catalog"; fi ;;
            su:*)
                if cat_legacy_cands "$id" >/dev/null 2>&1; then
                    n=$(wc -l < "$TMPD/c3" | tr -d ' ')
                    IFS='|' read -r v b pid < "$TMPD/c3"
                    st OK "$id" catalog "$n build(s), newest $v ($b), product $pid"
                    for name2 in InstallInfo.plist BaseSystem.chunklist BaseSystem.dmg AppleDiagnostics.chunklist AppleDiagnostics.dmg InstallESDDmg.pkg; do
                        IFS='|' read -r url sz dig <<EOF
$(awk -F'|' -v p="$pid" -v n="$name2" '$1 == p && $2 == n { print $3 "|" $4 "|" $5; exit }' "$TMPD/pk")
EOF
                        [ -n "$url" ] || { st BAD "$id" "$name2" "missing in product $pid"; continue; }
                        case $name2 in
                            BaseSystem.dmg|AppleDiagnostics.dmg|InstallESDDmg.pkg)
                                st_url "$id" "$name2" "$url" && { [ "$ST_N" = "$sz" ] && st OK "$id" "size $name2" "$sz bytes = the catalog's" \
                                    || st BAD "$id" "size $name2" "server $ST_N, catalog $sz"; } ;;
                            *.chunklist|*.plist)
                                https_ok || url="http://${url#https://}"
                                t="$TMPD/st-$name2"
                                if curl -fsSL --max-time 60 -o "$t" "$url" 2>/dev/null && [ -z "$sz" -o "$(wc -c < "$t" | tr -d ' ')" = "$sz" ]; then
                                    case $name2 in
                                        BaseSystem.chunklist)
                                            cnk_sig "$t"; case $? in 0) st OK "$id" "$name2" "signed by Apple" ;; 3) st OK "$id" "$name2" "downloaded (no Python: signature not checked)" ;; *) st BAD "$id" "$name2" "signature does not check out" ;; esac
                                            tot=$(cnk_total "$t"); sz=$(awk -F'|' -v p="$pid" '$1 == p && $2 == "BaseSystem.dmg" { print $4; exit }' "$TMPD/pk")
                                            [ "$tot" = "$sz" ] && st OK "$id" "BaseSystem chunks" "chunklist total $tot = BaseSystem.dmg" || st BAD "$id" "BaseSystem chunks" "chunklist total $tot, BaseSystem.dmg $sz" ;;
                                        InstallInfo.plist)
                                            grep -q 'InstallESDDmg.pkg' "$t" && st OK "$id" "$name2" "lists InstallESDDmg.pkg (rewritten to InstallESD.dmg as the app does)" \
                                                || st BAD "$id" "$name2" "unexpected layout" ;;
                                        *) st OK "$id" "$name2" "$(wc -c < "$t" | tr -d ' ') bytes" ;;
                                    esac
                                else st BAD "$id" "$name2" "download failed or wrong size"; fi ;;
                        esac
                    done
                else st BAD "$id" catalog "no InstallAssistantAuto product for $id in Apple's catalog"; fi
                t=$(cim_min "$id"); st OK "$id" "host" "createinstallmedia $(osname "$(darwin_name "$t")")+; older Macs: BaseSystem + SharedSupport (no createinstallmedia)" ;;
            *)
                st_url "$id" "$(basename "$apple")" "$apple" ;;
        esac
        if [ -n "$bid" ]; then
            if rec_info "$bid" "$mlb" "$os" >/dev/null 2>&1; then
                t="$TMPD/st-rec.chunklist"
                if curl -fsSL --max-time 60 -A "$UA" -H "Cookie: AssetToken=$REC_CT" -o "$t" "$REC_CU" 2>/dev/null && [ "$(head -c 4 "$t")" = CNKL ]; then
                    cnk_sig "$t"; case $? in 0) st OK "$id" "recovery chunklist" "$REC_AP, signed by Apple" ;; 3) st OK "$id" "recovery chunklist" "$REC_AP (no Python: signature not checked)" ;; *) st BAD "$id" "recovery chunklist" "$REC_AP: signature does not check out" ;; esac
                    tot=$(cnk_total "$t")
                    set -- $(url_len "$REC_AU" "Cookie: AssetToken=$REC_AT")
                    [ "$2" = "$tot" ] && st OK "$id" "recovery image" "$(basename "${REC_AU%%\?*}"), $((tot / 1000000)) MB = its chunklist, HTTP $1" \
                        || st BAD "$id" "recovery image" "server says $2 bytes (HTTP $1), chunklist $tot"
                else st BAD "$id" "recovery chunklist" "$REC_AP: chunklist download failed"; fi
            else st BAD "$id" recovery "the recovery server sent nothing for board $bid ($os)"; fi
        fi
    done
    echo "== $ST_OK OK, $ST_BAD BAD"
    [ "$ST_BAD" = 0 ]
}

# ---------------------------------------------------------------- the stick
not_ours() {      # the disk that will be erased must not hold this package or the disk image it is open from
    local p d c hit
    for p in "$HERE" "$(dmg_src)"; do
        [ -n "$p" ] && [ -e "$p" ] || continue
        d=$(df "$p" 2>/dev/null | awk 'NR == 2 { print $1 }'); hit=""
        # an APFS volume (disk5s1) or a Core Storage one (disk3) belongs to a disk of its own: the physical disk under it counts
        c=$(echo "$d" | sed -n 's|^.*/\(disk[0-9]*\).*|\1|p')
        [ -n "$c" ] && [ "$c" != "$DISK" ] && case " $(dinfo "$c" 'APFS Physical Store') $(echo $(diskutil list "$c" 2>/dev/null |
            sed -n 's|.*Logical Volume on||p')) " in *" $DISK"[s,' ']*) hit=1 ;; esac
        case "$hit$d" in
        "$DEVDIR/$DISK"|"$DEVDIR/${DISK}s"*|"/dev/$DISK"|"/dev/${DISK}s"*|1/*)
            die "this package is open from $DISK itself, which this would erase. Copy its disk image to $(this_name lower) first, or pick another stick" ;;
        esac
    done
}
choose_disk() {      # DISK = an external whole disk, DISKBYTES
    local d sz sysd p ro ds sd
    local -a ids descs
    ids=(); descs=()       # not on the local line: bash 2.05b (10.4) makes that the text "()"
    # 1529g: the whole disk under / as install-efi.command finds it (disk3s1s1 -> disk3, and on APFS the physical disk
    # under the container), so a system that runs from an external disk never lists its own disk as a stick
    sysd=$(df / 2>/dev/null | awk 'NR==2{print $1}' | sed -n 's|^/dev/\(disk[0-9]*\).*|\1|p')
    p=$(diskutil info "$sysd" 2>/dev/null | sed -n 's|^ *APFS Physical Store: *\(disk[0-9]*\).*|\1|p' | head -1)
    [ -n "$p" ] && sysd=$p
    # 1529z: 10.7 - 10.11 on Core Storage (FileVault / Fusion): / is a logical volume; its physical disk is the boot disk
    p=$(diskutil list 2>/dev/null | sed -n "s|.*Logical Volume on \(disk[0-9]*\).*|\1|p" | head -1)
    [ -n "$p" ] && [ "$(diskutil info "$sysd" 2>/dev/null | sed -n 's/^ *LV UUID: *//p')" != "" ] && sysd="$sysd ${p}"
    # the whole disks as diskutil lists them; with no answer from diskutil, the device nodes themselves
    ds=$(diskutil list 2>/dev/null | sed -n 's|^/dev/\(disk[0-9]*\).*|\1|p')
    [ -n "$ds" ] || ds=$(ls /dev 2>/dev/null | grep -E '^disk[0-9]+$')
    for d in $ds; do
        case " $sysd " in *" $d "*) continue ;; esac
        # 1529g (27 Nov, 10.11.6 on the 5920G: "can't find partitions or disks"): 10.11 calls a USB disk "Device Location:
        # Internal" on a PC whose USB ports have no port map, and the stick was dropped here. A disk on USB, FireWire,
        # Thunderbolt or a card reader is external whatever the location says.
        sd=""; sd_disk "$d" && sd=1
        case "$(dinfo "$d" 'Protocol')" in
            USB*|FireWire*|Thunderbolt*|SD*|Secure\ Digital*) ;;
            *) [ -n "$sd" ] || case "$(dinfo "$d" 'Internal')$(dinfo "$d" 'Device Location')" in Yes*|*Internal*) [ -z "$EFI5920G_ALLOW_INTERNAL" ] && continue ;; esac ;;
        esac
        case "$(dinfo "$d" 'Protocol')" in Disk\ Image*) continue ;; esac
        [ "$(dinfo "$d" 'Virtual')" = Yes ] && continue
        sz=$(dinfo "$d" 'Disk Size'); [ -n "$sz" ] || sz=$(dinfo "$d" 'Total Size')
        p=$(dinfo "$d" 'Protocol')
        case "$p" in USB*|FireWire*|Thunderbolt*|SD*|Secure\ Digital*) ;; *) [ -z "$sd" ] && [ -z "$EFI5920G_ALLOW_INTERNAL" ] && [ "$(dinfo "$d" 'Removable Media')" != Removable ] && [ "$(dinfo "$d" 'Ejectable')" != Yes ] && continue ;; esac
        ids[${#ids[@]}]=$d
        ro=""; [ "$(dinfo "$d" 'Read-Only Media')" = Yes ] && ro="  (write-protected)"
        case "$(dinfo "$d" 'Device Block Size')" in 512*|'') ;; *) ro="$ro  (4K sectors: the laptop's BIOS cannot start from it)" ;; esac
        [ -n "$sd" ] && p="SD Card"
        descs[${#descs[@]}]="$d  ${sz%% (*}  ${sd:+SD Card, }$(dinfo "$d" 'Device / Media Name')$ro|$p; volumes now: $(diskutil list "$d" | awk '$1 ~ /^[0-9]+:$/ && NR > 3 {n=""; for (i = 3; i <= NF - 3; i++) n = n (n == "" ? "" : " ") $i; if (n != "") printf "%s\"%s\"", (c++ ? ", " : ""), n}')"
    done
    if [ -n "$LISTONLY" ]; then
        p=0
        while [ $p -lt ${#ids[@]} ]; do echo "DISK|${ids[$p]}|${descs[$p]%%|*}"; p=$((p + 1)); done
        return 1
    fi
    [ ${#ids[@]} -gt 0 ] || { say "No USB or external disk was found. Plug the stick in and start again."; return 1; }
    if [ -n "$BATCH" ]; then
        DISK=""
        for d in "${ids[@]}"; do [ "$d" = "$EFI5920G_BATCH_DISK" ] && DISK=$d; done
        [ -n "$DISK" ] || die "batch: $EFI5920G_BATCH_DISK is not an external disk that can be used"
        case "$(dinfo "$DISK" 'Device Block Size')" in 512*|'') ;; *) die "$DISK has $(dinfo "$DISK" 'Device Block Size') sectors: the BIOS boot code (boot0 / boot1f32) cannot start the laptop from it. Use another stick (most have 512)." ;; esac
        case " $(dinfo "$DISK" 'Read-Only Media') " in *" Yes "*) die "$DISK is write-protected (an SD card's lock switch?): unlock it, Rescan and start again" ;; esac
        # 21 Nov: the app listed the disks a while ago; a stick pulled and another plugged in can take the same diskN
        if [ -n "$EFI5920G_BATCH_DISKDESC" ]; then
            p=0; while [ $p -lt ${#ids[@]} ]; do [ "${ids[$p]}" = "$DISK" ] && d=${descs[$p]%%|*}; p=$((p + 1)); done
            [ "$d" = "$EFI5920G_BATCH_DISKDESC" ] || die "$DISK is now \"$d\", not the \"$EFI5920G_BATCH_DISKDESC\" picked in the window (a stick was pulled or plugged in): click Rescan and pick it again"
        fi
        not_ours; DISKBYTES=$(dbytes "$DISK")
        [ -n "$DISKBYTES" ] || die "cannot read the size of $DISK"
        return 0
    fi
    menu "Which disk becomes the installer stick? Everything on it is erased later, after you confirm." "" "${descs[@]}"
    [ "$PICK" = 0 ] && return 1
    DISK=${ids[$((PICK - 1))]}
    case ${descs[$((PICK - 1))]} in *"(write-protected)"*) die "$DISK is write-protected (an SD card's lock switch?): unlock it and start again" ;; esac
    case ${descs[$((PICK - 1))]} in *"(4K sectors"*) die "$DISK has 4096-byte sectors: the BIOS boot code (boot0 / boot1f32) cannot start the laptop from it. Use another stick (most USB 2 / USB 3 sticks have 512)." ;; esac
    not_ours; DISKBYTES=$(dbytes "$DISK")
    [ -n "$DISKBYTES" ] || die "cannot read the size of $DISK"
    return 0
}

group_tree() {       # the EFI tree for a set of groups (args), or "" when they need different EFIs
    local g has_tig="" has_leo="" has_uni="" has_ml="" has_st=""
    [ -n "$NOOC" ] && { echo none; return 0; }        # 1529v3: no OpenCore, so no EFI the releases must share
    for g in "$@"; do case $g in tig) has_tig=1 ;; leo) has_leo=1 ;; uni) has_uni=1 ;; ml) has_ml=1 ;; st) has_st=1 ;; esac; done
    if [ -n "$has_tig" ]; then [ -z "$has_leo$has_uni$has_ml$has_st" ] && echo 10.4; return 0; fi
    if [ -n "$has_st" ]; then [ -z "$has_leo$has_uni$has_ml" ] && echo 10.12-26; return 0; fi
    # 17 Dec (owner: the stick follows install-efi's release groups): Leopard keeps its own LEOPARD stick by default.
    # TEST pick EFI5920G_LEO_SHARE=1 (off until a real stick boots: no Darwin 9 boot change without a boot test): Leopard
    # with 10.6 - 10.11 shares the "Releases for Matching SMBIOS" EFI (any: its installer config carries the 10.5 kexts)
    if [ -n "$has_leo" ]; then
        if [ -z "$has_uni$has_ml" ]; then echo 10.5; elif [ "$EFI5920G_LEO_SHARE" = 1 ]; then echo any; fi
        return 0
    fi
    if [ -n "$has_uni" ]; then echo any; return 0; fi
    [ -n "$has_ml" ] && echo 10.8-10.11
    return 0
}
grp_class() {        # 2 Dec: the stick-sharing class of a group, from group_tree itself: two releases may share one stick
                     # exactly when their classes are equal (uni and ml mix: 10.6-10.11; with EFI5920G_LEO_SHARE=1 leo too)
    if [ -n "$NOOC" ]; then echo any                  # 1529v3: no OpenCore, every release shares the stick
    elif [ -n "$(group_tree "$1" uni)" ]; then echo 10.6-10.11; else group_tree "$1"; fi
}
tree_label() {       # what a TREE value means
    case $1 in
        10.4)       echo "TIGER (32-bit OpenCore, experimental)" ;;
        10.5)       echo "LEOPARD" ;;
        10.8-10.11) echo "MOUNTAINLION-ELCAPITAN" ;;
        10.12-26)   echo "Dell XPS 15 9550" ;;
        none)       echo "none (no OpenCore: a real Mac starts the installers itself)" ;;
        *)          echo "Releases for Matching SMBIOS (10.5 - 10.11)" ;;
    esac
}

# ---------------------------------------------------------------- Install apps already on this Mac
app_rel_name() {     # app_rel_name "Install ....app" -> release id (Apple's names; "Install OS X Yosemite 2.app" too)
    case $1 in
        "Install Mac OS X Lion"*.app)       echo 10.7 ;;
        "Install OS X Mountain Lion"*.app)  echo 10.8 ;;
        "Install OS X Mavericks"*.app)      echo 10.9 ;;
        "Install OS X Yosemite"*.app)       echo 10.10 ;;
        "Install OS X El Capitan"*.app)     echo 10.11 ;;
        "Install macOS Sierra"*.app)        echo 10.12 ;;
        "Install macOS High Sierra"*.app)   echo 10.13 ;;
        "Install macOS Mojave"*.app)        echo 10.14 ;;
        "Install macOS Catalina"*.app)      echo 10.15 ;;
        "Install macOS Big Sur"*.app)       echo 11 ;;
        "Install macOS Monterey"*.app)      echo 12 ;;
        "Install macOS Ventura"*.app)       echo 13 ;;
        "Install macOS Sonoma"*.app)        echo 14 ;;
        "Install macOS Sequoia"*.app)       echo 15 ;;
        "Install macOS Tahoe"*.app)         echo 26 ;;
    esac
}
app_rel() {          # app_rel app -> release id from the app's name, else from the name in its Info.plist
    local r n
    r=$(app_rel_name "$(basename "$1")")
    if [ -z "$r" ] && [ -f "$1/Contents/Info.plist" ]; then
        n=$(/usr/bin/defaults read "$1/Contents/Info" CFBundleDisplayName 2>/dev/null)
        [ -n "$n" ] || n=$(/usr/bin/defaults read "$1/Contents/Info" CFBundleName 2>/dev/null)
        [ -n "$n" ] && r=$(app_rel_name "$n.app")
    fi
    echo "$r"
}
app_full() {         # a full installer (not the 20 MB stub the App Store sometimes leaves)?
    [ -f "$1/Contents/SharedSupport/InstallESD.dmg" ] || [ -f "$1/Contents/SharedSupport/SharedSupport.dmg" ] \
        || [ -f "$1/Contents/SharedSupport/BaseSystem.dmg" ]
}
APPS=()              # every Install app found: "release|path"
find_apps() {        # Install apps in the usual places (EFI5920G_APPDIRS="dir:dir" replaces them)
    local d a r real seen=""
    APPS=()
    {
        if [ -n "$EFI5920G_APPDIRS" ]; then echo "$EFI5920G_APPDIRS" | tr ':' '\n'
        else
            printf '%s\n' /Applications "$HOME/Applications" "$HOME/Downloads" "$CACHE"
            for d in /Volumes/*/Applications /Volumes/*/5920G-macOS-installers "$CACHE"/InstallAssistant-* \
                     /Volumes/*/5920G-macOS-installers/InstallAssistant-*; do [ -d "$d" ] && echo "$d"; done
        fi
    } > "$TMPD/appdirs"
    while IFS= read -r d; do
        [ -d "$d" ] || continue
        real=$(cd "$d" 2>/dev/null && pwd -P) || continue
        case "|$seen|" in *"|$real|"*) continue ;; esac          # /Volumes/<this Mac's disk> = /Applications again
        seen="$seen|$real"
        for a in "$d"/Install*.app; do
            [ -d "$a/Contents" ] || continue
            r=$(app_rel "$a"); [ -n "$r" ] || continue
            APPS[${#APPS[@]}]="$r|$a"
        done
    done < "$TMPD/appdirs"
}
app_desc() {         # app_desc path -> "where, version, size, full / stub"
    local v sz
    v=$(/usr/bin/defaults read "$1/Contents/Info" CFBundleShortVersionString 2>/dev/null)
    sz=$(( $(kb "$1") / 1024 ))
    if app_full "$1"; then echo "$(dirname "$1"): installer${v:+ $v}, $sz MB"
    else echo "$(dirname "$1"): stub app only ($sz MB, no installer inside: download the full installer)"; fi
}

# ---------------------------------------------------------------- main
show_help() {
    echo
    cat <<EOF
What it does
  1. You pick the releases for the stick and where each installer comes from: an Install app already on
     $this, a download from Apple (checked), Apple's recovery image (small; installs over the network), or your
     own file (DVD image, InstallESD.dmg, InstallMacOSX.dmg, InstallAssistant.pkg, Install app).
  2. Everything is downloaded and checked first. Nothing is written yet.
  3. The plan is shown; you type the stick's identifier (diskN) to erase it. Then: GUID partition map, a
     FAT32 EFI partition, one partition per installer, each installer written.
  4. install-efi.command puts the XPS 15 9550 EFI on the stick, and this whole package on its Extra Data
     partition when there is room. Start the laptop from the stick (F12 at the Dell logo).
macOS 15 Sequoia and macOS 26 Tahoe can share one stick.
Where installers come from
  15, 26        InstallAssistant.pkg from Apple's catalog; its Install app is unpacked next to it (no copy). The Mac
                making the stick needs 10.13+ (15) or 10.15+ (26) for createinstallmedia;
                older Macs: the recovery image, or "Download only" for a newer Mac. (macOS 27 is Apple silicon only.)
Install apps already on $this are offered (Install*.app in Applications, Downloads, the cache, other volumes).
Downloads stay in the cache folder (EFI5920G_CACHE to change; a full disk moves it to another internal volume) and
resume; "Download only" fills it without a stick. EFI5920G_SELFTEST=1 checks every release's Apple source (no big
downloads).
EOF
}
rel_hint() {         # rel_hint record -> the sources a release has
    local r=$1 id src="" n=0 x
    id=$(field "$r" 1)
    for x in "${APPS[@]}"; do [ "${x%%|*}" = "$id" ] && n=$((n + 1)); done
    [ $n -gt 0 ] && src="Install app on $this"
    n=0
    for x in "${IMGS[@]}"; do img_fits "${x%%|*}" "$id" && n=$((n + 1)); done
    [ $n -gt 0 ] && src="${src:+$src, }$n image$([ $n -gt 1 ] && echo s) / DVD found here"
    [ -n "$(field "$r" 6)" ] && src="${src:+$src, }Apple download"
    [ -n "$(field "$r" 7)" ] && src="${src:+$src, }recovery image"
    if [ -z "$(field "$r" 6)$(field "$r" 7)" ]; then src="${src:+$src, }your install DVD or an image of it (never a download)"
    else src="${src:+$src, }your own installer"; fi
    case $id in 10.4) src="$src; 32-bit OpenCore, experimental" ;; esac
    echo "$src"
}
sel_names() { local r o=""; for r in "${SEL[@]}"; do o="${o:+$o, }$(field "$r" 1)"; done; echo "$o"; }
ver_rel() { case $1 in 10.*) echo "$1" | cut -d. -f1-2 ;; *) echo "${1%%.*}" ;; esac; }   # 10.4.11 -> 10.4, 14.6.1 -> 14
detect_rel() {       # detect_rel path -> the release id an installer file / app is for ("" when it cannot tell)
    local f=${1%/} v="" a
    case $f in
        *.app) app_rel "$f"; return 0 ;;
        *.pkg) return 0 ;;                    # InstallAssistant / InstallMacOSX pkg: asked
    esac
    if [ -d "$f" ]; then ATT_MP=$f; else attach "$f" || return 0; fi
    v=$(volver "$ATT_MP")
    if [ -z "$v" ] && [ -f "$ATT_MP/BaseSystem.dmg" ]; then
        a=$ATT_MP; attach "$a/BaseSystem.dmg" && v=$(volver "$ATT_MP")
    fi
    if [ -z "$v" ]; then
        for a in "$ATT_MP"/Install*.app; do [ -d "$a" ] && v=$(app_rel "$a") && [ -n "$v" ] && { echo "$v"; return 0; }; done
        return 0
    fi
    ver_rel "$v"
}
own_installer() {    # paste / drag an installer: its release is read from it -> OWN_REC (release), OWN_FILE
    local f id r
    askpath "Drag your installer here (install DVD image .iso / .dmg / .cdr / .toast, the mounted DVD itself, InstallESD.dmg, InstallMacOSX.dmg, InstallAssistant.pkg or an Install app), or paste its path, then Return (empty = back):"
    f=${APATH%/}
    [ -n "$f" ] || return 1
    [ -e "$f" ] || { warn "$f does not exist"; return 1; }
    say "  Looking at $(basename "$f")…"
    detect_rel "$f" > "$TMPD/rel"
    grep -vE '^[0-9]+(\.[0-9]+)?$' "$TMPD/rel"
    id=$(grep -E '^[0-9]+(\.[0-9]+)?$' "$TMPD/rel" | tail -1)
    if [ -n "$id" ] && rel_of "$id" >/dev/null; then
        say "  It is $(field "$(rel_of "$id")" 2)."
    else
        id=$(img_guess "$f")
        set --
        for r in "${REL[@]}"; do set -- "$@" "$(field "$r" 2)"; done
        menu "Which release is $(basename "$f")? (its version could not be read)" "" "$@"
        [ "$PICK" = 0 ] && return 1
        id=$(field "${REL[$((PICK - 1))]}" 1)
    fi
    r=$(rel_of "$id")
    case $SELIDS in *" $id "*) warn "$id is already on the list."; return 1 ;; esac
    if [ ${#SEL[@]} -gt 0 ] && [ -z "$DLONLY" ] && [ -z "$(group_tree "${groups[@]}" "$(field "$r" 3)")" ]; then
        warn "$id needs a different EFI than $(sel_names) ($(tree_label "$TREE")): make a separate stick for it."
        return 1
    fi
    OWN_REC=$r
    OWN_FILE=$f
    return 0
}

# choose_source record [file] -> SKIND / SPATH / SBASE / SMB for that release (downloads and checks happen here);
# return 1 = back (the release is not added)
choose_source() {
    local r=$1 own=$2 id name apple bid mlb os opts appp sdef choice capp x c cd0 ondisk
    id=$(field "$r" 1); name=$(field "$r" 2); apple=$(field "$r" 6); bid=$(field "$r" 7); mlb=$(field "$r" 8); os=$(field "$r" 9)
    if [ -n "$BATCH" ] && [ -z "$own" ]; then          # the window app chose the source
        SKIND=""; SPATH=""; SBASE=""; SMB=0
        case $EFI5920G_BATCH_SRC in
            download)
                case $apple in
                    catalog) dl_catalog "$id" ;;
                    mf)      dl_mavericks "$id" ;;
                    su:*)    dl_legacy "$id"; [ $? = 2 ] && dl_su "$id" "${apple#su:}" ;;
                    '')      warn "Apple has no download of $name." ;;
                    *)       dl_apple_dmg "$id" "$apple" ;;
                esac ;;
            recovery) dl_recovery "$id" "$bid" "$mlb" "$os" ;;
            *) warn "batch: unknown source $EFI5920G_BATCH_SRC" ;;
        esac
        [ -n "$SKIND" ] && return 0
        die "no installer for $name (see above)"
    fi
    while :; do
        if [ -n "$own" ]; then              # pasted in the release menu: checked here, the menu only if it does not work
            SKIND=""; SPATH=""; SBASE=""; SMB=0
            say "$name: your installer $(basename "$own")"
            from_file "$own" "$id"
            own=""
            [ -n "$SKIND" ] && return 0
            # 2.8.1 (21 Nov test): in batch mode every menu takes its default, so this went round for ever
            [ -n "$BATCH" ] && die "no installer for $name from $(basename "$EFI5920G_BATCH_SRC") (see above)"
            echo "That does not work for $name: choose another source."
        fi
        opts=(); appp=(); sdef=""
        for x in "${APPS[@]}"; do           # Install apps already on this Mac
            [ "${x%%|*}" = "$id" ] || continue
            opts[${#opts[@]}]="Use $(basename "${x#*|}")|$(app_desc "${x#*|}")"
            appp[${#opts[@]}]=${x#*|}
            [ -z "$sdef" ] && app_full "${x#*|}" && sdef=${#opts[@]}
        done
        for x in "${IMGS[@]}"; do           # install DVD images / installer images / mounted installer volumes found here
            img_fits "${x%%|*}" "$id" || continue
            c=${x#*|}; c=${c%%|*}
            ondisk=""
            [ -n "$DISK" ] && case $(df "$c" 2>/dev/null | awk 'NR==2{print $1}') in "$DEVDIR/${DISK}s"*|"/dev/${DISK}s"*) ondisk=1 ;; esac
            [ -n "$ondisk" ] && continue    # on the stick that will be erased
            opts[${#opts[@]}]="Use $(basename "$c")|${x##*|}$([ "${x%%|*}" = "$id" ] || echo " (name does not say which release: checked when chosen)")"
            appp[${#opts[@]}]=$c
            [ -z "$sdef" ] && [ "${x%%|*}" = "$id" ] && sdef=${#opts[@]}
        done
        # 2.8.1: earlier downloads that finished and were checked, in every cache folder (one on another volume too)
        { echo "$CACHE"; for c in /Volumes/*/5920G-macOS-installers; do [ -d "$c" ] && echo "$c"; done; } > "$TMPD/cdirs"
        while IFS= read -r cd0; do
            for c in "$cd0/$id-"*.dmg "$cd0/InstallAssistant-$id."*.pkg "$cd0/$id-SharedSupport-"*/SharedSupport; do
                dl_done "$c" || continue
                ondisk=""; for x in "${appp[@]}"; do [ "$x" -ef "$c" ] && ondisk=1; done
                [ -n "$ondisk" ] && continue
                x=$(basename "$c"); [ "$x" = SharedSupport ] && x=$(basename "$(dirname "$c")")
                opts[${#opts[@]}]="Use the earlier download $x|$(dirname "$c"), $(( $(kb "$c") / 1024 )) MB, checked"
                appp[${#opts[@]}]=$c
                [ -z "$sdef" ] && sdef=${#opts[@]}
            done
        done < "$TMPD/cdirs"
        [ -n "$apple" ] && opts[${#opts[@]}]="Download the full installer from Apple|$(apple_hint "$apple")"
        [ -n "$bid" ] && opts[${#opts[@]}]="Recovery image from Apple|Small; the stick then installs $name over the network (Ethernet / WiFi needed)"
        opts[${#opts[@]}]="Paste my own installer|Drag or paste: install DVD image (.iso .dmg .cdr .toast), the mounted DVD, InstallESD.dmg, InstallMacOSX.dmg, InstallAssistant.pkg or an Install app"
        [ -z "$apple$bid" ] && opts[${#opts[@]}]="Where do I get $name?|Apple never offered it as a download: your install DVD (in the drive, or an image of it made with Disk Utility)"
        [ -n "$sdef" ] || sdef=1
        menu "$name: where does the installer come from?" "$sdef" "${opts[@]}"
        [ "$PICK" = 0 ] && return 1
        choice=${opts[$((PICK - 1))]%%|*}
        capp=${appp[$PICK]}
        SKIND=""; SPATH=""; SBASE=""; SMB=0
        case $choice in
            Where\ do*)
                echo
                echo "  $name was sold on DVD only (Apple has no download of it, and no recovery image)."
                echo "  - Put the install DVD in the drive: it shows up here as a mounted installer volume, or paste /Volumes/<its name>."
                echo "  - Or make an image of it once: Disk Utility > the DVD > New Image (read-only or DVD/CD master), then paste that file."
                echo "  - Retail and grey \"Mac OS X Install DVD\" discs both work; the version is read from the disc."
                case $id in 10.6) echo "  - 10.6: the retail 10.6.3 DVD is the best start (the stick installs 10.6.3, then Software Update / combo 10.6.8)." ;;
                            10.5) echo "  - 10.5: the retail 10.5.6 DVD is the usual one; 10.5.0 - 10.5.4 discs work but need the combo update to 10.5.8." ;; esac
                continue ;;
            Download*)
                case $apple in
                    catalog) dl_catalog "$id" ;;
                    mf)      dl_mavericks "$id" ;;
                    su:*)    dl_legacy "$id"; [ $? = 2 ] && dl_su "$id" "${apple#su:}" ;;
                    *)       dl_apple_dmg "$id" "$apple" ;;
                esac ;;
            Recovery*)  dl_recovery "$id" "$bid" "$mlb" "$os" ;;
            Use\ *)
                case $capp in
                    *.app) if app_full "$capp"; then from_app "$capp" "$id"
                           else warn "$(basename "$capp") is only the stub (no installer inside): download the full installer."; fi ;;
                    *)     from_file "$capp" "$id" ;;
                esac ;;
            *)  askpath "Drag your installer for $name into this window (or paste / type its path), then Return (empty = back):"
                if [ -z "$APATH" ]; then :
                elif [ -e "$APATH" ]; then from_file "${APATH%/}" "$id"; else warn "$APATH does not exist"; fi ;;
        esac
        [ -n "$SKIND" ] && return 0
        echo "No installer for $name yet: choose again (Back = pick another release)."
    done
}
apple_hint() {       # what "Download the full installer from Apple" uses (no case inside $( ): bash 3.2 cannot parse it)
    case $1 in
        catalog) echo "InstallAssistant.pkg from Apple's software update catalog (every build it lists), size + SHA-1 checked" ;;
        mf)      echo "InstallESD.dmg (10.9.5, 5.3 GB) from Apple's recovery server, the Mavericks Forever method; SHA-256 checked" ;;
        su:*)    echo "the installer's parts from Apple's software update catalog (5 - 8 GB), checked; works on any Mac" ;;
        *)       echo "Apple's $(basename "$1") (support.apple.com)" ;;
    esac
}
fit_n() {            # fit_n MB -> the most installers a stick of MB holds: 210 MB for the GUID map + EFI, then each at
    local n=$(( ($1 - 210) / 1050 ))     # least 1000 MB + 5 % (add_source's floor; the real check uses each one's size)
    [ $n -lt 0 ] && n=0; echo $n
}
add_source() {       # the checked source of release record $1 joins the stick
    SEL[${#SEL[@]}]=$1
    groups[${#groups[@]}]=$(field "$1" 3)
    SELIDS="$SELIDS$(field "$1" 1) "
    TREE=$(group_tree "${groups[@]}")
    KIND[${#KIND[@]}]=$SKIND; PATHS[${#PATHS[@]}]=$SPATH; BASES[${#BASES[@]}]=$SBASE
    [ "$SMB" -lt 1000 ] && [ "$SKIND" != recovery ] && SMB=1000
    MBS[${#MBS[@]}]=$SMB; NAMES[${#NAMES[@]}]=$(field "$1" 2); IDS[${#IDS[@]}]=$(field "$1" 1)
    say "  $(field "$1" 2): $SKIND, about $SMB MB on the stick."
}

THIS=$(this_name); this=$(this_name lower)
if [ -n "$EFI5920G_SELFTEST" ]; then selftest; exit $?; fi
# 10 Dec distro-usb: classic Hackintosh distro images (Kalyway, iATKOS, iDeneb, Niresh, ...) onto a stick that starts
# with the distro's own boot loader, gated to the laptop (distro-usb.sh, next to this script). App modes:
# EFI5920G_LIST=distros, EFI5920G_DISTRO_INFO=<image>, EFI5920G_BATCH=1 + EFI5920G_DISTRO_IMG=<image>.
[ -f "$HERE/distro-usb.sh" ] && . "$HERE/distro-usb.sh"
if [ -n "$EFI5920G_DISTRO_INFO$EFI5920G_DISTRO_IMG" ] || [ "$LISTONLY" = distros ]; then
    type distro_main >/dev/null 2>&1 || die "distro-usb.sh is not next to this script (open the disk image again and start it from there)."
    distro_main; exit $?
fi
if [ -n "$NOOC" ]; then echo "Making a Mac OS X installer USB stick for a real Mac…"
else echo "Making a Mac OS X installer USB stick with OpenCore…"; fi
prog 1 "Looking for installers on $this"
echo "$THIS runs $(sw_vers -productVersion 2>/dev/null) (Darwin $DARWIN). Downloads go to $CACHE."
[ -n "$NOOC" ] || [ -f "$HERE/install-efi.command" ] || die "install-efi.command is not next to this script (open the disk image again and start it from there)."
[ -n "$DRY" ] && echo "Dry run: nothing will be written to the stick."
find_apps
[ ${#APPS[@]} -gt 0 ] && echo "Install apps found on $this: ${#APPS[@]}."
echo "Looking for install DVD and installer images (Downloads, home folder, /Users/Shared, mounted volumes)…"
find_images
[ ${#IMGS[@]} -gt 0 ] && echo "Installer images and DVDs found: ${#IMGS[@]}."
if [ -n "$LISTONLY" ]; then
    for r in "${REL[@]}"; do echo "REL|$(field "$r" 1)|$(field "$r" 2)|$([ -n "$(field "$r" 6)" ] && echo download)|$([ -n "$(field "$r" 7)" ] && echo recovery)"; done
    for r in "${REL[@]}"; do echo "GRP|$(field "$r" 1)|$(grp_class "$(field "$r" 3)")"; done
    for x in "${APPS[@]}"; do echo "SRC|${x%%|*}|${x#*|}|$(basename "${x#*|}")"; done
    for x in "${IMGS[@]}"; do c=${x#*|}; c=${c%%|*}; echo "SRC|${x%%|*}|$c|$(basename "$c")"; done
    # laptop profiles: install-efi.command's own table (LAPTOPS + MORE-LAPTOPS, picker order) and its detection
    EFI5920G_LIST=laptops bash "$HERE/install-efi.command" 2>/dev/null | awk -F '\t' '
        $1 == "P" { printf "L|%s|%s|%s %s\n", $4, $5, $2, $3 } $1 == "D" { printf "D|%s\n", $2 }
        $1 == "Q" { printf "O|%s|%s|%s|%s|%s|%s|%s\n", $2, $3, $4, $5, $6, $7, $8 }    # 1530e devopts: device options (Q / Y in install-efi since 10 Dec)
        $1 == "Y" { printf "X|%s|%s\n", $2, $3 }'
    choose_disk | while IFS='|' read -r t d desc; do
        echo "$t|$d|$desc"
        b=$(dbytes "$d")
        [ -n "$b" ] && [ -z "$EFI5920G_LIST_MB" ] && echo "FIT|$((b / 1048576))|$(fit_n $((b / 1048576)))"
    done
    [ -n "$EFI5920G_LIST_MB" ] && echo "FIT|$EFI5920G_LIST_MB|$(fit_n "$EFI5920G_LIST_MB")"
    exit 0
fi
echo "$$ $(date +%s) ${BATCH:+$EFI5920G_BATCH_DISK}" > "$TMPD/run"
[ -n "$DRY" ] || earlier_runs "${BATCH:+$EFI5920G_BATCH_DISK}"

DLONLY=""
while :; do
    BACKLBL=Quit
    menu "What do you want to do?" 1 \
        "Make an installer stick|$([ -n "$NOOC" ] && echo "Pick the releases and their installers, then the stick; no OpenCore (for a real Mac, Option key)" || echo "Pick the releases and their installers, then the stick; install-efi then puts OpenCore on it")" \
        "Download only|Fetch and check installers into the cache folder; no disk is touched" \
        "Help|What this does and which releases can share one stick"
    BACKLBL=""
    case $PICK in
        0) exit 0 ;;
        1) break ;;
        2) DLONLY=1; break ;;
        3) show_help ;;
    esac
done
[ -n "$DLONLY" ] || choose_disk || exit 1
DISKNAME=""; [ -n "$DISK" ] && DISKNAME=$(dinfo "$DISK" 'Device / Media Name')      # 1529g: checked again before the erase

# releases: each one gets its installer right away (Back in the source menu = not added); then more that use the
# same EFI (any mix when only downloading). Everything is fetched and checked before the stick is touched.
SEL=(); groups=(); SELIDS=" "; TREE=""; BRELS=""; BSRCS=""; BN=0; BSN=0
KIND=(); PATHS=(); BASES=(); MBS=(); NAMES=(); IDS=()
while :; do
    opts=(); recs=()
    for r in "${REL[@]}"; do
        id=$(field "$r" 1)
        case $SELIDS in *" $id "*) continue ;; esac
        if [ ${#SEL[@]} -gt 0 ] && [ -z "$DLONLY" ]; then
            [ -n "$(group_tree "${groups[@]}" "$(field "$r" 3)")" ] || continue
        fi
        if [ -n "$DLONLY" ] && [ -z "$(field "$r" 6)$(field "$r" 7)" ]; then continue; fi     # nothing to download
        opts[${#opts[@]}]="$(field "$r" 2)|$(rel_hint "$r")"
        recs[${#recs[@]}]=$r
    done
    OWNL="Paste my own installer|Drag or paste an install DVD image, the mounted DVD, InstallESD.dmg, InstallMacOSX.dmg, InstallAssistant.pkg or Install app: its release is read from it"
    own=""
    if [ -n "$BATCH" ]; then
        if [ -z "$BRELS" ]; then
            BRELS=$EFI5920G_BATCH_REL; BSRCS=$EFI5920G_BATCH_SRC
            BN=$(echo "$BRELS" | tr ',' '\n' | grep -c .)
            BSN=$(echo "$BSRCS" | tr '|' '\n' | grep -c .)
            [ "$BN" -ge 1 ] || die "batch: no release (EFI5920G_BATCH_REL)"
            [ "$BSN" = 1 ] || [ "$BSN" = "$BN" ] || die "batch: $BN releases but $BSN sources (EFI5920G_BATCH_SRC, \"|\" between them)"
        fi
        bi=${#SEL[@]}
        [ "$bi" -lt "$BN" ] || break
        brel=$(echo "$BRELS" | cut -d, -f$((bi + 1)) | tr -d ' ')
        EFI5920G_BATCH_SRC=$(echo "$BSRCS" | cut -d'|' -f$([ "$BSN" = 1 ] && echo 1 || echo $((bi + 1))))   # choose_source reads it
        r=$(rel_of "$brel") || die "batch: unknown release $brel"
        case $SELIDS in *" $brel "*) die "batch: $brel is in the list twice" ;; esac
        if [ $bi -gt 0 ] && [ -z "$(group_tree "${groups[@]}" "$(field "$r" 3)")" ]; then
            die "batch: $(field "$r" 2) needs another EFI than $(sel_names) ($(tree_label "$TREE")): they cannot share one stick"
        fi
        case $EFI5920G_BATCH_SRC in download|recovery) own="" ;; *) own=$EFI5920G_BATCH_SRC; [ -e "$own" ] || die "batch: $own does not exist" ;; esac
        prog $((4 + bi * 56 / BN)) "Getting the $(field "$r" 2) installer ($((bi + 1)) of $BN)"
        choose_source "$r" "$own" || die "batch: no installer"
        add_source "$r"
        prog $((4 + (bi + 1) * 56 / BN)) "Installer ready: $(field "$r" 2) ($((bi + 1)) of $BN)"
        continue
    fi
    if [ ${#SEL[@]} -eq 0 ]; then
        if [ -n "$DLONLY" ]; then t="Which Mac OS X / macOS to download? (10.4 - 10.6 were DVD only: nothing to download)"
        else t="Which Mac OS X / macOS goes on $DISK first?"; fi
        BACKLBL=Quit
        menu "$t" 2 "$OWNL" "${opts[@]}"
        BACKLBL=""
        [ "$PICK" = 0 ] && exit 0
        if [ "$PICK" = 1 ]; then own_installer || continue; r=$OWN_REC; own=$OWN_FILE
        else r=${recs[$((PICK - 2))]}; fi
    else
        [ ${#opts[@]} -gt 0 ] || break
        if [ -n "$DLONLY" ]; then t="Chosen: $(sel_names). Another one?"
        else t="On the stick: $(sel_names) (EFI: $(tree_label "$TREE")). Another release on it?"; fi
        BACKLBL="Start over"
        menu "$t" 1 "No more: continue|$(sel_names)" "$OWNL" "${opts[@]}"
        BACKLBL=""
        if [ "$PICK" = 0 ]; then
            SEL=(); groups=(); SELIDS=" "; TREE=""; KIND=(); PATHS=(); BASES=(); MBS=(); NAMES=(); IDS=(); continue
        fi
        [ "$PICK" = 1 ] && break
        if [ "$PICK" = 2 ]; then own_installer || continue; r=$OWN_REC; own=$OWN_FILE
        else r=${recs[$((PICK - 3))]}; fi
    fi
    choose_source "$r" "$own" || continue
    add_source "$r"
done
[ ${#SEL[@]} -gt 0 ] || exit 0

if [ -n "$DLONLY" ]; then
    echo
    echo "Downloaded and checked (nothing was written to any disk):"
    i=0
    while [ $i -lt ${#KIND[@]} ]; do
        printf '  %-26s %-9s %s\n' "${NAMES[$i]}" "${KIND[$i]}" "${PATHS[$i]}"
        i=$((i + 1))
    done
    echo "Next time, choose \"Make an installer stick\": these are offered as earlier downloads and Install apps."
    exit 0
fi

# 1529v3: without OpenCore every installer must start on a real Intel Mac by itself; refused here, nothing erased yet
if [ -n "$NOOC" ]; then
    i=0
    while [ $i -lt ${#KIND[@]} ]; do
        case ${KIND[$i]} in
            recovery) die "${NAMES[$i]}: a recovery image (network install) needs OpenCore to start; a real Mac uses its own Internet Recovery (Command-Option-R). Pick a full installer. Nothing was erased." ;;
            volume)
                v=${PATHS[$i]}
                if [ -f "$v" ]; then attach "$v" || die "${NAMES[$i]}: $v does not open. Nothing was erased."; v=$ATT_MP; fi
                [ -f "$v/System/Library/CoreServices/boot.efi" ] ||
                    die "${NAMES[$i]}: this installer has no Intel boot.efi (a PowerPC-only disc), so no Intel Mac can start it. Nothing was erased." ;;
        esac
        i=$((i + 1))
    done
fi
# layout: GUID, EFI (200 MB, made by diskutil), then one partition per installer; the last one takes the rest
total=210
for m in "${MBS[@]}"; do total=$((total + m * 105 / 100)); done
avail=$((DISKBYTES / 1048576))
[ "$total" -le "$avail" ] || die "these installers need about $total MB, $DISK has $avail MB. Pick fewer releases or a bigger stick."
PARTS=()
i=0
while [ $i -lt ${#KIND[@]} ]; do
    fs=JHFS+; nm=$(echo "${IDS[$i]}" | tr -d .)
    [ "${KIND[$i]}" = recovery ] && fs="MS-DOS FAT32"
    case $fs in JHFS+) nm="INST$nm" ;; *) nm="REC$nm" ;; esac
    # 3 Dec 1529u (owner
    #): every installer gets its own size (+5%: diskutil M may be 10^6; the last one +10%), and what is left after
    # them becomes a Journaled HFS+ "Extra Data" partition when that is at least 1 GB; else the last installer takes it.
    if [ $i -eq $((${#KIND[@]} - 1)) ]; then sz="$((MBS[$i] * 110 / 100))M"; else sz="$((MBS[$i] * 105 / 100))M"; fi
    PARTS[${#PARTS[@]}]=$fs; PARTS[${#PARTS[@]}]=$nm; PARTS[${#PARTS[@]}]=$sz
    i=$((i + 1))
done
NPARTS=${#KIND[@]}
EXTRA_MB=$((avail - total - MBS[${#KIND[@]} - 1] * 5 / 100 - 64))
if [ "$EXTRA_MB" -ge 1024 ]; then
    PARTS[${#PARTS[@]}]=JHFS+; PARTS[${#PARTS[@]}]="Extra Data"; PARTS[${#PARTS[@]}]=R
    NPARTS=$((NPARTS + 1))
else
    EXTRA_MB=0
    PARTS[$((${#PARTS[@]} - 1))]=R
fi

echo "$$ $(date +%s) $DISK" > "$TMPD/run"
echo
echo "Plan for $DISK ($(dinfo "$DISK" 'Device / Media Name'), $avail MB). Everything on $DISK is erased:"
if [ -n "$NOOC" ]; then echo "  ${DISK}s1  EFI  200 MB   left as diskutil makes it (no OpenCore: a real Mac starts each installer itself, Option key)"
else echo "  ${DISK}s1  EFI  200 MB   OpenCore (install-efi.command, EFI: $(tree_label "$TREE"), installer config)"; fi
i=0
while [ $i -lt ${#KIND[@]} ]; do
    case ${KIND[$i]} in
        volume)   how="asr restore of the installer volume" ;;
        esd)      how="BaseSystem.dmg restored + Packages + BaseSystem.dmg/chunklist copied" ;;
        app)      how="createinstallmedia from $(basename "${PATHS[$i]}")" ;;
        ss)       how="BaseSystem.dmg restored + the installer files copied into its Install app" ;;
        recovery) how="com.apple.recovery.boot (network install)" ;;
    esac
    printf '  %ss%d  %-24s %6s   %s\n' "$DISK" $((i + 2)) "${NAMES[$i]}" "$([ $i -eq $((${#KIND[@]} - 1)) ] && [ "$EXTRA_MB" = 0 ] && echo rest || echo "${MBS[$i]} MB")" "$how"
    i=$((i + 1))
done
[ "$EXTRA_MB" -gt 0 ] && printf '  %ss%d  %-24s %6s   %s\n' "$DISK" $((i + 2)) "Extra Data" rest "Journaled HFS+: this package if it fits, and room for your own files"
i=0
while [ $i -lt ${#KIND[@]} ]; do         # an installer read from the stick that is about to be erased?
    for p in "${PATHS[$i]}" "${BASES[$i]}"; do
        [ -n "$p" ] && [ -e "$p" ] || continue
        case $(df "$p" 2>/dev/null | awk 'NR==2{print $1}') in "$DEVDIR/${DISK}s"*|"/dev/${DISK}s"*)
            die "${NAMES[$i]}: its installer ($p) is on $DISK itself, which this would erase. Copy it to $this first, or pick another stick." ;; esac
    done
    i=$((i + 1))
done
if [ -n "$BATCH" ]; then a=$EFI5920G_BATCH_CONFIRM; echo "Erase confirmation from the app: $a"
else
printf 'Type %s to erase it and write the installers, or press Return to cancel: ' "$DISK"
read -r a || exit 1
fi
[ "$a" = "$DISK" ] || { echo "Not confirmed. Nothing was written (the downloads stay in $CACHE)."; exit 0; }
need_sudo || exit 1
# 1529g: the disk was picked before the download (it can take an hour) and diskN is only a number: nothing is erased
# unless that number still names a disk of the same size and the same name
if [ -z "$DRY" ]; then
    a=$(dbytes "$DISK")
    [ "$a" = "$DISKBYTES" ] && [ "$(dinfo "$DISK" 'Device / Media Name')" = "$DISKNAME" ] ||
        die "$DISK is not the disk that was picked any more (unplugged or plugged in again?). Nothing was erased: start again."
fi
[ -n "$DRY" ] || earlier_runs "$DISK"      # one started in the meantime (Terminal and the app at once)

keep_awake
prog 62 "Partitioning $DISK"
say "Partitioning ${DISK}…"
free_stick
if [ "$DARWIN" -le 9 ]; then         # 10.4, 10.5: count, GPTFormat, "Journaled HFS+", sizes only (no R)
    set -- ; i=0; left=$((avail - 230))
    while [ $i -lt $NPARTS ]; do
        f=${PARTS[$((i * 3))]}; [ "$f" = JHFS+ ] && f="Journaled HFS+"
        z=${PARTS[$((i * 3 + 2))]}; [ "$z" = R ] && z="${left}M"; left=$((left - ${z%M}))
        set -- "$@" "$f" "${PARTS[$((i * 3 + 1))]}" "$z"; i=$((i + 1))
    done
    pd() { run diskutil partitionDisk "$DISK" $NPARTS GPTFormat "$@"; }
else
    set -- "${PARTS[@]}"
    pd() { run diskutil partitionDisk "$DISK" GPT "$@"; }
fi
if ! pd "$@"; then
    [ -n "$DRY" ] && die "diskutil could not partition $DISK"
    warn "$DISK could not be partitioned: trying once more in 5 seconds."
    sleep 5; free_stick
    pd "$@" || die "diskutil could not partition $DISK (is it in use, or failing? Disk Utility > First Aid shows more)"
fi
[ -n "$DRY" ] || sleep 2
prog 64 "Formatting the stick's EFI partition"
# 1529i: the next command formats partition 1 on the assumption that diskutil put the EFI partition there. When
# diskutil says partition 1 is something else, stop: it would be the first installer partition. (No answer from
# diskutil about the type - old releases - goes on as before.)
if [ -z "$DRY" ]; then
    a=$(dinfo "${DISK}s1" 'Partition Type')
    case "$a" in ''|EFI|*C12A7328*|*c12a7328*) ;;
        *) die "${DISK}s1 is \"$a\", not the EFI partition, after partitioning. Nothing was formatted: start again." ;;
    esac
fi
if [ -z "$NOOC" ]; then
say "Formatting ${DISK}s1 (EFI) as FAT32…"
[ -n "$(mnt_of "${DISK}s1")" ] && run diskutil unmount force "${DISK}s1" >/dev/null 2>&1
run fat32_new "${DISK}s1" || die "newfs_msdos failed on ${DISK}s1"
fi

# 21 Nov 04:02 (owner). The
# 04:05 log: asr finished (its remount of the restored partition, a copy of the still mounted source, took ~30 s) and
# the silent 5 GB Packages copy that followed was what looked stuck: see cp_watch. As a safety net asr_restore shows
# asr's output as it comes, and when asr has been "Remounting target volume" for 2 minutes (restore and verify done by
# then) it lets go of the source image, mounts the partition itself (60 s at most) and stops asr. Every other asr
# failure stays a failure.
with_timeout() {     # with_timeout seconds command...: the command's exit code, 124 when it had to be stopped
    local t=$1 p w=0
    shift
    "$@" &
    p=$!
    while kill -0 "$p" 2>/dev/null; do
        [ "$w" -ge "$t" ] && { kill "$p" 2>/dev/null; sleep 1; kill -9 "$p" 2>/dev/null; wait "$p" 2>/dev/null; return 124; }
        sleep 1; w=$((w + 1))
    done
    wait "$p"
}
img_of_mount() {     # img_of_mount mountpoint -> the whole disk (diskN) of an image this script attached, else ""
    local d
    d=$(df "$1" 2>/dev/null | awk 'NR==2{print $1}' | sed -e 's|^/dev/||' -e 's/s[0-9]*$//')
    case " $ATTACHED " in *" $d "*) echo "$d" ;; esac
}
# 21 Nov 04:24 log: "Could not unmount volume "/Volumes/INST1010" (Resource busy)" 14 s into asr - the partition had
# been mounted 18 s before and something (Spotlight / fseventsd / Time Machine's "use this disk?" look on a fresh
# volume) still had it open. The partition is now unmounted here first (10 tries, who holds it goes to the log, then by
# force: it is empty) and asr gets its device, so asr has nothing to unmount; an unmount refusal from asr is tried once more.
holders() { $SUDOK lsof -n -- "$1" 2>/dev/null | awk 'NR > 1 { print $1 "(" $2 ")" }' | sort -u | tr '\n' ' '; }
tgt_unmount() {      # tgt_unmount dev: the partition not mounted (it is about to be erased)
    local dev=$1 mp n=0
    mp=$(mnt_of "$dev")
    [ -n "$mp" ] || return 0
    while [ $n -lt 10 ]; do
        diskutil unmount "$dev" >/dev/null 2>&1
        [ -z "$(mnt_of "$dev")" ] && return 0
        [ $n = 0 ] && logf "$mp busy, held by: $(holders "$mp")"
        sleep 2; n=$((n + 1))
    done
    warn "$mp is still in use ($(holders "$mp")): unmounting it by force, since it is about to be erased."
    diskutil unmount force "$dev" >/dev/null 2>&1
    [ -z "$(mnt_of "$dev")" ]
}
# 26 Nov (owner screenshot: the bar sat still for the whole write): asr prints "Restoring ....10....20 ..." then
# "Verifying ....10 ..."; that becomes the bar (restore = 80 % of this partition's share, verify the rest) and a status
# line with the percentage. WBASE / WSPAN / NM are set by the write loop below.
# usbmaker-2 (26 Dec, "takes an absolute age ... each 106, 107"): on the 8730G asr wrote about 9 MB/s, then read it all back
# to check it, 3 to 4 more minutes for each installer. The read back is off now; EFI5920G_VERIFY=1 turns it on again.
# The log gets the MB/s of each installer and of 64 MB written straight to the stick, to see if asr or the stick is slow.
NOVER=--noverify; [ "$EFI5920G_VERIFY" = 1 ] && NOVER=""
RAWTRY=""
raw_speed() {        # raw_speed device, once per run: into a partition asr is about to erase, and only when it is unmounted
    local a b at
    [ -z "$RAWTRY" ] || return 0
    RAWTRY=1
    case "$1" in "${DISK}"s[0-9]*) ;; *) return 0 ;; esac
    [ -z "$(mnt_of "$1")" ] || return 0
    at=$(( $(dbytes "$1") / 2097152 )); [ "$at" -ge 512 ] || return 0       # the middle: the empty volume's own records stay
    a=$(date +%s)
    sudo dd if=/dev/zero of="$DEVDIR/r$1" bs=1048576 count=64 seek=$at >/dev/null 2>&1 || { logf "speed: 64 MB straight to $1 failed"; return 0; }
    b=$(( $(date +%s) - a )); [ "$b" -gt 0 ] || b=1
    logf "speed: 64 MB straight to $1 took $b s, $((64 / b)) MB/s"
}
asr_prog() {
    local t ph pc
    t=$(tr '\r' '\n' < "$1" | grep -E '^(Restoring|Verifying)' | tail -1)
    [ -n "$t" ] || return 0
    ph=${t%% *}
    pc=$(echo "$t" | grep -o '[0-9][0-9]*' | tail -1); pc=${pc:-0}
    [ "$pc" -gt 100 ] 2>/dev/null && pc=100
    if [ "$ph" = Verifying ]; then
        prog $((WBASE + WSPAN * (80 + pc / 5) / 100)) "Checking what was written for ${NM:-the installer}: $pc %"
    else
        prog $((WBASE + WSPAN * pc * $([ -n "$NOVER" ] && echo 100 || echo 80) / 10000)) "Writing ${NM:-the installer} to the stick: $pc % (the long part)"
    fi
}
noflag() {           # noflag asr-output: asr refused an option (its usage or an unknown option message) and wrote nothing
    tr '\r' '\n' < "$1" | grep -q Restoring && return 1
    tr '\r' '\n' < "$1" | grep -q -i -E 'usage:|(unrecognized|unknown|illegal|invalid|unsupported) (option|argument|flag)|noverify'
}
asr_restore() {      # asr_restore source target-mountpoint device name
    local src=$1 tgt=$2 dev=$3 nm=$4 out pid shown=0 n rem=0 rc sd try=1 t0 used
    if [ -n "$DRY" ]; then run sudo asr restore --source "$src" --target "$DEVDIR/$dev" --erase --noprompt $NOVER; return $?; fi
    out="$TMPD/asr-$dev.txt"
  while :; do
    tgt_unmount "$dev" || warn "$dev is still mounted: asr tries to unmount it itself."
    tgt=$DEVDIR/$dev
    [ -n "$(mnt_of "$dev")" ] && tgt=$(mnt_of "$dev")
    : > "$out"; shown=0; rem=0
    raw_speed "$dev"
    logf "run: sudo asr restore --source $src --target $tgt --erase --noprompt $NOVER"
    t0=$(date +%s)
    sudo asr restore --source "$src" --target "$tgt" --erase --noprompt $NOVER > "$out" 2>&1 &
    pid=$!
    ASRPID=$pid
    while kill -0 "$pid" 2>/dev/null; do
        sleep 2
        n=$(wc -c < "$out" | tr -d ' ')
        if [ "$n" -gt "$shown" ]; then tail -c +$((shown + 1)) "$out" | head -c $((n - shown)); shown=$n; asr_prog "$out"; fi
        if tr '\r' '\n' < "$out" | grep -q 'Remounting target volume'; then rem=$((rem + 2)); fi
        if [ "$rem" -ge 120 ]; then
            echo
            say "  Apple's restore tool (asr) wrote $nm but has been remounting the partition for 2 minutes: mounting it here…"
            logf "asr output so far: $(tr '\r\n' '  ' < "$out" | tail -c 600)"
            sd=$(img_of_mount "$src")
            if [ -n "$sd" ]; then
                say "  Letting go of the source image ($sd: the same volume as the copy)…"
                hdiutil detach "/dev/$sd" -force >/dev/null 2>&1
            fi
            with_timeout 60 diskutil mount "$dev" >/dev/null 2>&1
            if [ -z "$(mnt_of "$dev")" ] && [ -x /System/Library/Filesystems/hfs.fs/Contents/Resources/hfs.util ]; then
                # still refused (the source was not an image of ours: a DVD): the copy gets a volume UUID of its own
                say "  Giving the copy a volume UUID of its own, then mounting it…"
                sudo /System/Library/Filesystems/hfs.fs/Contents/Resources/hfs.util -s "$dev" >/dev/null 2>&1
                with_timeout 60 diskutil mount "$dev" >/dev/null 2>&1
            fi
            sudo kill -TERM "$pid" 2>/dev/null; sleep 2; sudo kill -KILL "$pid" 2>/dev/null
            wait "$pid" 2>/dev/null
            if [ -n "$(mnt_of "$dev")" ]; then
                say "  $dev is mounted at $(mnt_of "$dev")."
                return 0
            fi
            warn "$dev did not mount after asr's restore (asr output: $(tr '\r\n' '  ' < "$out" | tail -c 300))"
            return 1
        fi
    done
    wait "$pid"; rc=$?; ASRPID=""
    sig_note $rc "asr restore of $nm"
    n=$(wc -c < "$out" | tr -d ' ')
    [ "$n" -gt "$shown" ] && tail -c +$((shown + 1)) "$out"
    echo
    logf "asr: exit $rc, $(tr '\r\n' '  ' < "$out" | tail -c 300)"
    t0=$(( $(date +%s) - t0 )); used=$(df -k "$src" 2>/dev/null | awk 'NR == 2 { print int($3 / 1024) }')
    [ $rc = 0 ] && [ "$t0" -gt 0 ] && logf "speed: $nm, ${used:-0} MB in $t0 s, $(( ${used:-0} / t0 )) MB/s"
    # usbmaker-3b: --noverify is in Apple's manual from 10.4 on, but an asr that refuses it (nothing written) still makes the stick
    if [ $rc != 0 ] && [ -n "$NOVER" ] && noflag "$out"; then
        NOVER=""
        logf "asr refuses --noverify on this system: once more without it, this and every later installer is read back"
        say "  This macOS cannot skip the check after writing: starting again with it (3 to 4 minutes more for each installer)…"
        continue
    fi
    if [ $rc != 0 ] && [ $try = 1 ] && tr '\r' '\n' < "$out" | grep -q -i -E 'could not unmount|resource busy|in use'; then
        try=2
        say "  Apple's restore tool (asr) could not unmount $dev: trying once more in 5 seconds…"
        sleep 5
        [ -n "$(mnt_of "$dev")" ] && { logf "$(mnt_of "$dev") held by: $(holders "$(mnt_of "$dev")")"; diskutil unmount force "$dev" >/dev/null 2>&1; }
        continue
    fi
    return $rc
  done
}
# 21 Nov 04:05 log (owner): asr was done; what followed was the 5 GB copy
# of Packages, which prints nothing - on USB 2 that is minutes of a window that looks stuck. Long copies now show how far
# they are (here every 15 s, and in the window's bar and status line) and say so when nothing moves for 3 minutes.
WBASE=66; WSPAN=22
cp_watch() {         # cp_watch label total-MB path-that-grows command...
    local lbl=$1 tot=$2 meas=$3 p n=0 now=0 last=-1 still=0 warned="" rc
    shift 3
    if [ -n "$DRY" ]; then run "$@"; return $?; fi
    [ "${tot:-0}" -gt 0 ] || tot=1
    logf "run: $*"
    say "  Copying $lbl ($tot MB)…"
    "$@" 2> "$TMPD/cpw.err" &
    p=$!
    while kill -0 "$p" 2>/dev/null; do
        sleep 1; n=$((n + 1))
        [ $((n % 5)) = 0 ] || continue          # small files: done within the second; the rest is looked at every 5 s
        now=$(( $(kb "$meas") / 1024 ))
        [ "$now" -gt "$tot" ] && now=$tot
        if [ "$now" = "$last" ]; then still=$((still + 5)); else still=0; last=$now; fi
        prog $((WBASE + WSPAN * now / tot)) "Writing $NM to the stick: $lbl, $now of $tot MB"
        [ $((n % 15)) = 0 ] && echo "    $lbl: $now of $tot MB"
        if [ "$still" -ge 180 ] && [ -z "$warned" ]; then
            warn "$lbl: no progress for 3 minutes at $now of $tot MB (a slow or failing stick?). Still waiting."
            warned=1
        fi
    done
    wait "$p"; rc=$?
    sig_note $rc "the copy of $lbl"
    # 21 Nov 04:17 log: "run: exit 1: sudo cp" and nothing else (cp's own words went to the window only)
    if [ $rc != 0 ]; then
        sed 's/^/    /' "$TMPD/cpw.err" | tail -n 8
        logf "run: exit $rc: $(tail -n 4 "$TMPD/cpw.err" | tr '\n' ' ')"
        logf "  after $n s, $now of $tot MB; target: $(df -k "$(dirname "$meas")" 2>/dev/null | awk 'NR==2 { print int($4 / 1024) " MB free on " $1 " (" $NF ")" }')"
    elif [ -s "$TMPD/cpw.err" ]; then
        logf "  $lbl: $(tail -n 4 "$TMPD/cpw.err" | tr '\n' ' ')"
    fi
    return $rc
}
CIMRC=0
cim_write() {        # createinstallmedia onto the stick (src = the app); its output also kept to look at when it fails
    if [ -n "$DRY" ]; then run sudo "$src/Contents/Resources/createinstallmedia" "$@"; CIMRC=$?; return $CIMRC; fi
    logf "run: sudo $src/Contents/Resources/createinstallmedia $*"
    sudo "$src/Contents/Resources/createinstallmedia" "$@" 2>&1 | tee "$TMPD/cimw.out"
    CIMRC=${PIPESTATUS[0]}
    sig_note $CIMRC createinstallmedia
    logf "createinstallmedia: exit $CIMRC, $(tail -c 300 "$TMPD/cimw.out" | tr '\r\n' '  ')"
    return $CIMRC
}
write_ss() {         # write_ss dev mountpoint SharedSupport-folder BaseSystem-mountpoint name
    local dev=$1 mp=$2 ssd=$3 base=$4 nm=$5 app f
    asr_restore "$base" "$mp" "$dev" "$nm" || die "asr restore of BaseSystem failed for $nm"
    mount_restored "$dev" "$base"
    [ -n "$DRY" ] || mp=$(mnt_of "$dev")
    [ -n "$mp" ] || die "$dev did not mount after the restore"
    no_index "$mp"
    app=$(ls -d "$mp"/Install*.app 2>/dev/null | head -1)
    [ -n "$DRY" ] && app=${app:-$mp/Install macOS.app}
    [ -n "$app" ] || die "no Install app on the restored BaseSystem of $nm"
    run sudo mkdir -p "$app/Contents/SharedSupport" || die "cannot write to $app"
    for f in InstallInfo.plist BaseSystem.dmg BaseSystem.chunklist AppleDiagnostics.dmg AppleDiagnostics.chunklist InstallESD.dmg \
             InstallESDDmg.pkg InstallESDDmg.chunklist; do
        if [ -f "$ssd/$f" ]; then
            cp_watch "$f" $(( $(kb "$ssd/$f") / 1024 )) "$app/Contents/SharedSupport/$f" \
                sudo cp "$ssd/$f" "$app/Contents/SharedSupport/" || die "copying $f failed (stick full?)"
        fi
    done
    run diskutil rename "$dev" "Install $(echo "$nm" | sed 's/ [0-9][0-9.]* / /')"
}
i=0
while [ $i -lt ${#KIND[@]} ]; do
    dev="${DISK}s$((i + 2))"; nm=${NAMES[$i]}; src=${PATHS[$i]}
    echo; say "Writing ${NAMES[$i]} to ${dev}…"
    WBASE=$((66 + i * 22 / ${#KIND[@]})); WSPAN=$((22 / ${#KIND[@]})); NM=${NAMES[$i]}
    prog $WBASE "Writing ${NAMES[$i]} to the stick ($((i + 1)) of ${#KIND[@]}, the long part)"
    run diskutil mount "$dev" >/dev/null 2>&1
    mp=$(mnt_of "$dev"); [ -n "$DRY" ] && mp=${mp:-/Volumes/$dev}
    [ -n "$mp" ] || die "$dev did not mount"
    case ${KIND[$i]} in
        volume)
            asr_restore "$src" "$mp" "$dev" "$nm" || die "asr restore failed for $nm"
            mount_restored "$dev" "$src" && no_index "$(mnt_of "$dev")" ;;
        esd)
            asr_restore "${BASES[$i]}" "$mp" "$dev" "$nm" || die "asr restore of BaseSystem failed for $nm"
            mount_restored "$dev" "${BASES[$i]}"
            [ -n "$DRY" ] || mp=$(mnt_of "$dev")
            [ -n "$mp" ] || die "$dev did not mount after the restore"
            no_index "$mp"
            run sudo rm -f "$mp/System/Installation/Packages"
            cp_watch Packages $(( $(kb "$src/Packages") / 1024 )) "$mp/System/Installation/Packages" \
                sudo cp -R "$src/Packages" "$mp/System/Installation/" || die "copying Packages failed"
            cp_watch BaseSystem.dmg $(( $(kb "$src/BaseSystem.dmg") / 1024 )) "$mp/BaseSystem.dmg" \
                sudo cp "$src/BaseSystem.dmg" "$src/BaseSystem.chunklist" "$mp/" || die "copying BaseSystem.dmg failed"
            run diskutil rename "$dev" "Install $(echo "$nm" | sed 's/ [0-9][0-9.]* / /')" ;;
        app)
            no_index "$mp"
            set -- --volume "$mp" --nointeraction
            [ "${IDS[$i]}" = 10.13 ] && set -- "$@" --applicationpath "$src"
            if ! cim_write "$@" && grep -q -i -E 'busy|unmount|could not erase' "$TMPD/cimw.out" 2>/dev/null; then
                warn "createinstallmedia could not erase $mp (in use): trying once more in 5 seconds."
                sleep 5; tgt_unmount "$dev"; diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev"); no_index "$mp"
                set -- --volume "$mp" --nointeraction
                [ "${IDS[$i]}" = 10.13 ] && set -- "$@" --applicationpath "$src"
                cim_write "$@"
            fi
            if [ "$CIMRC" != 0 ]; then
                # 19 Nov: old installers' createinstallmedia often refuses on a newer macOS; 10.13 - 10.15 apps carry
                # everything the other way needs
                ssd="$src/Contents/SharedSupport"
                case ${IDS[$i]} in 10.13|10.14|10.15) : ;; *) die "createinstallmedia failed for $nm" ;; esac
                [ -f "$ssd/BaseSystem.dmg" ] && { [ -f "$ssd/InstallESD.dmg" ] || [ -f "$ssd/InstallESDDmg.pkg" ]; } || die "createinstallmedia failed for $nm"
                warn "createinstallmedia failed: writing $nm the other way (BaseSystem + the app's SharedSupport)."
                attach "$ssd/BaseSystem.dmg" || die "cannot open $ssd/BaseSystem.dmg"
                diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev")
                write_ss "$dev" "$mp" "$ssd" "$ATT_MP" "$nm"
            fi ;;
        ss)
            write_ss "$dev" "$mp" "$src" "${BASES[$i]}" "$nm" ;;
        recovery)
            run mkdir -p "$mp/com.apple.recovery.boot" || die "cannot write to $mp"
            printf 'Install %s' "$(echo "$nm" | sed 's/ [0-9][0-9.]* / /')" > "$TMPD/recname"
            for f in "$src"/*.dmg "$src"/*.chunklist; do
                [ -f "$f" ] || continue
                cp_watch "$(basename "$f")" $(( $(kb "$f") / 1024 )) "$mp/com.apple.recovery.boot/$(basename "$f")" \
                    cp "$f" "$mp/com.apple.recovery.boot/" || die "copy failed"
            done
            run dot_clean "$mp" 2>/dev/null
            # the start menu's name for it ("Install macOS Sierra"); without this file it shows the FAT name, REC1012
            run cp "$TMPD/recname" "$mp/com.apple.recovery.boot/.contentDetails" ;;
    esac
    if [ "${IDS[$i]}" = 10.5 ] && [ -z "$DRY" ] && [ -z "$NOOC" ]; then
        # 15 Nov: "Mac OS X cannot be installed on this computer": the installer's own hardware check (OSInstall.mpkg
        # Distribution) is turned off on the stick; fix-leopard-installer.command does it (also usable on its own)
        diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev")
        if [ -n "$mp" ] && [ -f "$HERE/fix-leopard-installer.command" ]; then
            bash "$HERE/fix-leopard-installer.command" "$mp" || warn "The Leopard installer's hardware check could not be turned off (see above), so the installer may refuse this laptop."
        else
            warn "fix-leopard-installer.command or the $nm volume was not found, so the installer may refuse this laptop."
        fi
    fi
    verify_written $i || die "$nm did not come out complete on $dev (see above). Nothing else is wrong with the installer: Make Stick again."
    # 3 Dec 1529u (owner): every installer partition is named after its release (,
    # "Install OS X Mavericks", "Install macOS Ventura"); createinstallmedia / write_ss already do it for theirs
    case ${KIND[$i]} in
        volume|esd|app|ss)
            want="Install $(echo "$nm" | sed 's/ [0-9][0-9.]* / /')"
            [ "$(dinfo "$dev" 'Volume Name')" = "$want" ] || run diskutil rename "$dev" "$want" >/dev/null 2>&1 ||
                warn "$dev could not be renamed to \"$want\" (it works as it is)." ;;
    esac
    say "  Wrote $nm."
    i=$((i + 1))
done
sync

if [ -n "$NOOC" ]; then
    # 1529v3: a real Mac's Option menu lists every blessed installer partition (one entry each). asr and
    # createinstallmedia normally bless what they write; the folder is blessed again here (no --setBoot: this Mac's
    # own start-up disk is never changed) so each volume shows even when the source image was not blessed.
    prog 92 "Checking that every installer can start a Mac"
    i=0
    while [ $i -lt ${#KIND[@]} ]; do
        dev="${DISK}s$((i + 2))"
        if [ -z "$DRY" ]; then diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev"); else mp=/Volumes/$dev; fi
        if [ -n "$mp" ] && { [ -n "$DRY" ] || [ -f "$mp/System/Library/CoreServices/boot.efi" ]; }; then
            # 1529v3c: --file and --label so older Mac firmware lists the stick, by its release name, in the Option menu
            bf=(); [ -f "$mp/System/Library/CoreServices/boot.efi" ] && bf=(--file "$mp/System/Library/CoreServices/boot.efi")
            run sudo bless --folder "$mp/System/Library/CoreServices" ${bf[@]+"${bf[@]}"} --label "${NAMES[$i]}" || warn "${NAMES[$i]}: bless failed on $dev (it may still show in the Option menu)."
            say "  ${NAMES[$i]}: $dev is blessed (System/Library/CoreServices)."
        elif [ -n "$mp" ] && [ -f "$mp/.IABootFiles/boot.efi" ]; then
            say "  ${NAMES[$i]}: $dev was blessed by createinstallmedia (.IABootFiles)."
        else
            die "${NAMES[$i]}: no boot.efi on $dev, so a Mac cannot start it. Make Stick again."
        fi
        i=$((i + 1))
    done
    [ -z "$DRY" ] && sd_flavour
    STICK_OK=1
    carry_dmg
    sync
    [ -n "$DRY" ] && { echo "[dry run] no OpenCore: nothing more to write."; exit 0; }
    if diskutil unmountDisk "$DISK" >/dev/null 2>&1; then
        say "The stick is ready and unmounted ($DISK, no OpenCore). Plug it into the Mac and hold Option at start-up; each installer is its own entry."
    else
        say "The stick is ready on $DISK (no OpenCore). Eject it in the Finder, then start the Mac holding Option and pick the installer."
    fi
    [ -n "$EXPANDED" ] && [ -d "$EXPANDED" ] && say "  Kept for the next stick: $EXPANDED ($(( $(kb "$EXPANDED") / 1024 )) MB; delete it to free the space)."
    prog 100 "Finishing up"
    exit 0
fi
echo
# 10 Dec: a 10.4-only stick takes the main EFI (10.4.10 / 10.4.11 are in it, Darwin 8 only) with the MacBookPro3,1
# installer config, the model the grey 10.4 discs ask for, when every 10.4 partition's boot.efi has an X64 slice
# (fat header b9faf10e; CPU type 07000001 in one of the first two entries). Older discs (IA32 boot.efi only), or
# EFI5920G_TIGER_TREE=1: the TIGER tree (32-bit OpenCore + 32-bit OpenDuet) as before.
tiger_x64_ok() {
    local i=0 n=0 dev mp b h
    while [ $i -lt ${#KIND[@]} ]; do
        if [ "${IDS[$i]}" = 10.4 ]; then
            dev="${DISK}s$((i + 2))"
            diskutil mount "$dev" >/dev/null 2>&1; mp=$(mnt_of "$dev")
            b="$mp/System/Library/CoreServices/boot.efi"
            [ -n "$mp" ] && [ -f "$b" ] || return 1
            h=$(od -An -tx1 -N48 "$b" 2>/dev/null | tr -d ' \n')
            case $h in b9faf10e*) ;; *) return 1 ;; esac
            case "${h:16:8} ${h:56:8}" in *07000001*) ;; *) return 1 ;; esac
            n=$((n + 1))
        fi
        i=$((i + 1))
    done
    [ $n -gt 0 ]
}
EREL=$TREE; EKIND=installer; ELABEL=$(tree_label "$TREE")
if [ "$TREE" = 10.4 ] && [ -z "$EFI5920G_TIGER_TREE" ] && [ -f "$HERE/alt-configs/config-mbp31-installer.plist" ]; then
    if [ -n "$DRY" ] || tiger_x64_ok; then
        EREL=any; EKIND=mbp31-installer; ELABEL="EFI (all releases; MacBookPro3,1 for the 10.4 installer)"
        say "10.4: the disc's boot.efi has a 64-bit part, so the stick gets the all-releases EFI with the MacBookPro3,1 installer config."
    else
        say "10.4: the disc's boot.efi is 32-bit only (older than 10.4.10), so the stick keeps the TIGER EFI (32-bit OpenCore)."
    fi
fi
echo "The installers are on $DISK. Putting OpenCore on the stick's EFI partition: the"
# 32 (21 Nov log): from the app nobody confirms install-efi's summary - the app's erase confirmation stands for it
echo "$ELABEL EFI ($([ -n "$BATCH" ] && echo "confirmed by your erase confirmation" || echo "you confirm its summary"))…"
[ -n "$DRY" ] && { echo "[dry run] EFI5920G_PRESET_PART=${DISK}s1 EFI5920G_PRESET_REL=$EREL EFI5920G_PRESET_KIND=$EKIND EFI5920G_PRESET_BOOT=full bash install-efi.command"; exit 0; }
prog 90 "Putting OpenCore on the stick"
src=$(dmg_src)
[ -n "$src" ] && [ "$EFI5920G_CARRY_DMG" != 0 ] && [ $((EXTRA_MB * 1000)) -gt $(( $(size_of "$src") / 1000 + 100000 )) ] && export EFI5920G_DMG_NEXT=1
# 21 Nov 04:55 screenshot: from the app (no keyboard) install-efi stopped at "Logging: which OpenCore build?" - the
# window installer's presets (build, laptop) and its no-questions mode were never passed from here. Batch: Debug build
# (the log of an install goes onto the stick's EFI partition: collect-boot-logs reads it), the Aspire 5920G unless
# EFI5920G_LAPTOP names another profile, EFI5920G_GUI=1 (a question still asked is answered Back: a clear failure).
# Terminal: install-efi asks these itself.
if [ -n "$BATCH" ]; then
    LAP=dell-xps-15-9550
    if [ "$LAP" = auto ]; then          # install-efi's own detection of the laptop this runs on; else the 5920G
        LAP=$(EFI5920G_LIST=laptops bash "$HERE/install-efi.command" 2>/dev/null | awk -F '\t' '$1 == "D" { print $2 }')
        say "Laptop for the stick's EFI: ${LAP:-a5920g} ($([ -n "$LAP" ] && echo "$this" || echo "not one of the profiles, so the Aspire 5920G"))."
        LAP=${LAP:-a5920g}
    fi
    EFI5920G_GUI=1 EFI5920G_PRESET_BUILD=${EFI5920G_BUILD:-debug} EFI5920G_PRESET_LAPTOP=$LAP \
    EFI5920G_PROGRESS="" EFI5920G_PRESET_PART="${DISK}s1" EFI5920G_PRESET_REL="$EREL" EFI5920G_PRESET_KIND="$EKIND" EFI5920G_PRESET_BOOT=full \
        EFI5920G_PRESET_YES="$DISK" bash "$HERE/install-efi.command"
else
    EFI5920G_PROGRESS="" EFI5920G_PRESET_PART="${DISK}s1" EFI5920G_PRESET_REL="$EREL" EFI5920G_PRESET_KIND="$EKIND" EFI5920G_PRESET_BOOT=full \
        bash "$HERE/install-efi.command"
fi
rc=$?
logf "install-efi: exit $rc"
sig_note $rc install-efi.command
[ $rc = 0 ] || die "OpenCore could not be put on the stick (install-efi, exit $rc: see the lines above). The installers are on it: Make Stick again."
# 21 Nov deep pass: the finished stick is checked as the laptop will see it, then unmounted (flushed) so it can be pulled
prog 97 "Checking the stick"
echo
verify_stick || die "the stick cannot start the laptop yet (see above): Make Stick again"
sd_flavour
STICK_OK=1
carry
carry_dmg
sync
if diskutil unmountDisk "$DISK" >/dev/null 2>&1; then
    say "STICK READY: $DISK is unmounted. Pull it out, plug it into the laptop and start it with F12."
else
    say "The stick is ready on $DISK. Eject it in the Finder before you pull it out, then start the laptop from it with F12."
fi
# s1.4a: the laptop's own OpenCore can start the stick's installers too
say "  Or start the laptop as usual: its own OpenCore lists the stick's installers in its start-up picker."
# 32: where the kept expansion is, and what it takes (the start-up disk was 83 % full in the 21 Nov log)
[ -n "$EXPANDED" ] && [ -d "$EXPANDED" ] && say "  Kept for the next stick: $EXPANDED ($(( $(kb "$EXPANDED") / 1024 )) MB; delete it to free the space)."
prog 100 "Finishing up"
exit 0
