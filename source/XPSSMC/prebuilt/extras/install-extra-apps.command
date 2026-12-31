#!/bin/bash
# install-extra-apps.command - Extra Apps & Tools (laptop-neutral project extras), 1.2.1, 11 Dec 2026.
#
# Installs extra apps and developer tools, each in the newest build that runs on each installed system, on this system
# and on every other Mac OS X / macOS system on the disks that are mounted (owner, 10-11 Dec
#
#). What is offered for which system is in extra-apps-catalog.txt beside this script:
#   apps        VacuumTube Legacy (built into this package), Mactracker, VLC, IINA
#   browsers    TenFourFox Intel (10.4.9-10.5), Arctic Fox (10.6), Firefox (45 ESR on 10.6 up to the current release),
#               Firefox Dynasty and Chromium Legacy (10.7-10.14)
#   utilities   The Unarchiver, AppCleaner, OnyX (each system's own build), iTerm2, TextWrangler / BBEdit
#   developer   Command Line Tools and SDK (10.9+, from Apple's software update catalog), MacPorts (10.5+), Homebrew
#               (13+), Node.js and npm, Python, Git, TextMate (Wowfunhappy's build), older SDKs (not ticked by default)
# Checks: a file whose SHA-1 / SHA-256 is recorded in the catalog is used only when it matches (old systems fetch these
#   over plain HTTP where the server allows: the hash vouches). Files not known in advance are used only when Apple's
#   codesign shows the developer's own Developer ID team, when they are a GitHub release asset whose SHA-256 matches the
#   digest GitHub publishes for it, or (Command Line Tools) when pkgutil shows Apple's own signature. If a server no
#   longer has an old build, the Internet Archive's copy of the same URL is tried and the same checks apply.
# Installer packages (MacPorts, Node, Python, Git, Command Line Tools) go in with installer -target; on another
#   macOS 10.15+ system they are skipped (its system volume is read-only from here): run this from that system.
# Permissions: each app is owned root:admin, writable by admins only, its quarantine flag removed, and registered with
#   Launch Services on the running system. None of them needs a privacy permission (TCC) to start.
# Nothing keeps the computer awake: no caffeinate / pmset; downloads simply run.
#
# Use:   install-extra-apps.command                      everything ticked by default, on every system found (as root)
#        install-extra-apps.command --list               what would be installed where (no password)
#        install-extra-apps.command --install ID,ID [--targets all|boot|/Volumes/X,...]
#        ... --no-live                                  only the versions in the catalog; Wowfunhappy's pages are not asked for newer ones
#        install-extra-apps.command --live-lines         the catalog lines for those newer ones (I), and what is here (S|id|state|installed|newest)
#        install-extra-apps.command --pin-report         downloads every unpinned build for the record (no install)
# Environment: EFI5920G_GUI=1 (driven by Install Acer EFI's Extra Apps & Tools sheet: no prompts, machine lines).
# GUI lines: @@GROUP id|title  @@ITEM id|name|version-here|source|note|group|default
#   @@TARGET path|osversion|appsfolder|status  @@STEP n/total text  @@PCT id percent  @@INSTALLED id|target|version
#   @@SKIPPED id|target|reason  @@FAILED id|target|reason  @@DONE logpath  @@FAIL reason
# Bash 2.05 (Tiger) to 5.x; no [[ ]], no +=, no $(< ).

VERSION=1.2.33   # logs1222i, 19e, unpack23a, sl24a, xzcheck24c; the E6230's copy, without wfh2, snowlook22a, joblock24b, pins25a, room26a, safari27a, offline28a, engine29a, have29a, oldcopies30b, noscroll30c, momiji31a, wfhlive32a, names36a, vtfull37
PATH=/usr/bin:/bin:/usr/sbin:/sbin:/usr/libexec; export PATH
LC_ALL=C; export LC_ALL
if [ "$(id -u)" = 0 ]; then   # as root nothing from the caller's environment steers curl or netfetch (18c)
	HOME=/var/root; export HOME
	unset NETFETCH_DIR NF_CURL NF_HASH NF_TLS CURL_HOME CURL_CA_BUNDLE CURL_CA_PATH SSL_CERT_FILE SSL_CERT_DIR
fi
MODE=run; ONLY=""; TARGETS=all; NOLIVE=0
# netfetch-block 1 (16 Dec 2026): TLS 1.2/1.3 + current root certificates for every "curl" below, also on 10.4-10.14;
# SHA-256 for "shasum"/"openssl dgst" on 10.4/10.5. Sources net/netfetch.sh (curl 8.24.0 + mbedTLS 3.6.7, Mozilla roots);
# without a net/ folder nothing changes. Never touches system curl, keychains or /etc/ssl.
# As root it is sourced only when the file, its folder and that folder's parent are root-owned real files/folders
# that group and others can't write (18b: ../net and ../../net only as root's own copy, see kin below).
nfok() { [ "$(id -u)" = 0 ] || return 0
	for _p in "$1/netfetch.sh" "$1" "$(dirname "$1")"; do
		[ -L "$_p" ] && return 1
		ls -ldn "$_p" 2>/dev/null | awk '{ if ($3 != "0" || substr($1,6,1) == "w" || substr($1,9,1) == "w" || substr($1,11,1) == "+") exit 1; ok = 1 } END { exit !ok }' || return 1
	done
	[ -z "$(find "$1" \( -type l -o ! -user 0 -o -perm -020 -o -perm -002 \) -print 2>/dev/null | head -1)" ] || return 1
	return 0
}
_nfgot=""
for _nfdir in "$(dirname "$0")/net" \
	"/Library/Application Support/Acer5920G/net" "/Library/Application Support/XPSSMC/net" "/Library/Application Support/LegacySMC/net"; do
	if [ -f "$_nfdir/netfetch.sh" ] && [ -f "$_nfdir/cacert.pem" ] && [ -f "$_nfdir/bin/curl" ] && nfok "$_nfdir"; then . "$_nfdir/netfetch.sh"; nf_init "$_nfdir" || :; _nfgot=1; break; fi
done
# Started from the disk image or an unpacked folder: net is beside Extras. It is as good as this script when all of it is
# the script owner's (or root's) and closed to others; root sources a private copy of it, so nobody can change it meanwhile.
kin() { [ -d "$1" ] && [ ! -L "$1" ] || return 1
	_o=$(ls -lnd "$0" 2>/dev/null | awk '{ print $3 }'); [ -n "$_o" ] || return 1
	[ -z "$(find "$1" \( -type l -o ! -user "$_o" ! -user 0 -o -perm -020 -o -perm -002 \) -print 2>/dev/null | head -1)" ]; }
NFT=""; nftidy() { [ -z "$NFT" ] || rm -rf "${NFT:?}"; }
[ -n "$_nfgot" ] || for _nfdir in "$(dirname "$0")/net" "$(dirname "$0")/../net" "$(dirname "$0")/../../net"; do
	[ -f "$_nfdir/netfetch.sh" ] && [ -f "$_nfdir/cacert.pem" ] && [ -f "$_nfdir/bin/curl" ] && kin "$_nfdir" || continue
	if [ "$(id -u)" = 0 ]; then
		NFT=$(mktemp -d /tmp/extranet.XXXXXX) || { NFT=""; break; }
		trap nftidy EXIT
		cp -R "$_nfdir" "$NFT/net" && chown -R root:wheel "$NFT" && chmod -R go-w "$NFT" && nfok "$NFT/net" || break
		_nfdir="$NFT/net"
	fi
	. "$_nfdir/netfetch.sh"; nf_init "$_nfdir" || :; break
done
unset _nfdir _nfgot _p _o
case "$0" in /*) SELF="$0" ;; *) SELF="$(pwd)/$0" ;; esac
HERE=$(dirname "$SELF")
CACHE="/Library/Application Support/Acer5920G/ExtraApps/cache"   # 18b: root-only (was /Library/Caches, which others can write)
LOGD=/Library/Logs/Acer5920G
LOG="$LOGD/install-extra-apps.log"
GUI="${EFI5920G_GUI:-0}"
AGAIN=""
ARGV=("$@")
while [ $# -gt 0 ]; do
	case "$1" in
		--list) MODE=list ;;
		--install) ONLY=",$2,"; shift ;;
		--pin-report) MODE=pin; NOLIVE=1 ;;
		--live-lines) MODE=live ;;
		--no-live) NOLIVE=1 ;;
		--targets) TARGETS="$2"; shift ;;
		--again) AGAIN=",$2,"; shift ;;   # items to put in again where they are current
		--help|-h) sed -n '2,/^VERSION=/p' "$SELF" | sed '$d'; exit 0 ;;
	esac
	shift
done
if [ "$MODE" = run ] && [ "$(id -u)" != 0 ] && [ "$GUI" != 1 ] && [ -t 0 ]; then   # double-clicked, or run without sudo
	if [ -z "$ONLY" ]; then echo "This installs the usual extra apps on every Mac OS X and macOS system found on the connected disks."
	else echo "This installs the extra apps you asked for."; fi
	echo "Type your administrator password to go on, or press Control-C to stop. Nothing has been changed yet."
	exec sudo -p "Password for %u: " /bin/bash "$SELF" "${ARGV[@]}"
fi

if [ "$GUI" = 1 ] || [ ! -t 1 ]; then B=""; N=""; G=""; R=""
else B=$(printf '\033[1m'); N=$(printf '\033[0m'); G=$(printf '\033[32m'); R=$(printf '\033[31m'); fi
inlog() { # folder file -> cd there; true only for a real folder of root's own holding no such file, or root's own plain one
	# 19d: /Library/Logs may be writable by admins, so the folder could be swapped. From inside it a swap changes nothing.
	umask 022; [ -d "$1" ] || mkdir -m 755 "$1" 2>/dev/null
	cd "$1" 2>/dev/null && [ "$(/bin/pwd -P)" = "$1" ] || return 1
	[ "$(stat -f %d .)" = "$(stat -f %d /private/var)" ] || return 1   # 19e: not on a volume somebody mounted here or on Logs
	ls -lden . 2>/dev/null | awk 'NR > 1 || $3 != "0" || substr($1,6,1) == "w" || substr($1,9,1) == "w" || substr($1,11,1) == "+" { bad = 1 } END { exit (bad || NR < 1) }' || return 1
	if [ -e "./$2" ] || [ -L "./$2" ]; then
		ls -lden "./$2" 2>/dev/null | awk 'NR > 1 || substr($1,1,1) != "-" || $2 != "1" || $3 != "0" || substr($1,6,1) == "w" || substr($1,9,1) == "w" || substr($1,11,1) == "+" { bad = 1 } END { exit (bad || NR < 1) }' || return 1
	fi
	( : >> "./$2" ) 2>/dev/null
}
exec 4> /dev/null   # the log: opened once, then only written through this descriptor
if [ "$(id -u)" = 0 ]; then
	_od=$(pwd); _ou=$(umask); _ok=""
	for _ld in "$LOGD" /private/var/log; do
		if inlog "$_ld" install-extra-apps.log; then exec 4>> ./install-extra-apps.log; LOG="$_ld/install-extra-apps.log"; _ok=1; break; fi
	done
	cd "$_od" 2>/dev/null || cd /
	umask "$_ou"
	[ -n "$_ok" ] || LOG=/dev/null
	case "$LOG" in "$LOGD"/*) ;; *) echo "$(date '+%Y-%m-%d %H:%M:%S') $LOGD or its log is a link or not root's own: this log is $LOG" >&4 ;; esac
fi
logw() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >&4 2>/dev/null; }
exec 3>&1   # what the user or the app sees; stdout itself is also used to hand back paths inside $(...)
say() { echo "$*" >&3; logw "$*"; }
gui() { [ "$GUI" = 1 ] && echo "@@$*" >&3; logw "@@$*"; }
# rootkeep1 (17 Dec 2026): installer packages must not leave / without Apple's root:admin drwxrwxr-t on 10.4-10.10
rk_mode() { /bin/ls -ldn / 2>/dev/null | /usr/bin/awk '{ print $1 " " $3 " " $4 }'; }
installer() {
	rk_t=; rk_b=; rk_p=; for rk_a in "$@"; do [ "$rk_p" = -target ] && rk_t=$rk_a; rk_p=$rk_a; done
	if [ "$rk_t" = / ] && [ ! -L / ]; then case "$(/usr/bin/uname -r 2>/dev/null)" in 8.*|9.*|1[0-4].*) rk_b=$(rk_mode) ;; esac; fi
	/usr/sbin/installer "$@"; rk_r=$?
	case "$rk_b" in "drwxrwxr-t 0 80"|"drwxrwxr-t@ 0 80")
		rk_n=$(rk_mode)
		case "$rk_n" in "drwxrwxr-t 0 80"|"drwxrwxr-t@ 0 80") ;; *)
			if [ ! -L / ] && /usr/sbin/chown 0:80 / && /bin/chmod 1775 /; then
				rk_l="$(date): / set back to root:admin drwxrwxr-t after installer $* (it had become: $rk_n)"
				logw "$rk_l"
				( inlog /Library/Logs/Acer5920G root-folder-repair.log && echo "$rk_l" >> ./root-folder-repair.log ) 2>/dev/null
			fi ;;
		esac ;;
	esac
	return $rk_r
}
die() { gui "FAIL $*"; say "${R}Stopped:${N} $*"; exit 1; }
TMPD=$(mktemp -d /tmp/extraapps.XXXXXX) || die "No temporary folder."
cp=""; MNT=""
cleanup() { [ -n "$cp" ] && kill $cp 2>/dev/null; [ -n "$MNT" ] && hdiutil detach -quiet "$MNT" 2>/dev/null; rm -rf "$TMPD"; nftidy; }
trap cleanup EXIT
trap 'exit 1' INT TERM HUP

# ---------- this system ----------
OSV=$(sw_vers -productVersion 2>/dev/null)
darwin_of() { # ProductVersion -> Darwin major (10.4 -> 8 ... 10.15 -> 19, 11 -> 20, ... 26 -> 25)
	_a=$(echo "$1" | cut -d. -f1); _b=$(echo "$1" | cut -d. -f2)
	if [ "$_a" = 10 ]; then echo $((_b + 4)); elif [ "$_a" -ge 26 ] 2>/dev/null; then echo $((_a - 1)); else echo $((_a + 9)); fi
}
minor3() { _m=$(echo "$1" | cut -d. -f3); echo "${_m:-0}"; }
vnewer() { # vnewer a b -> 0 when version a is newer than b (dotted numbers)
	awk -v a="$1" -v b="$2" 'BEGIN { n = split(a, x, "."); m = split(b, y, "."); k = n > m ? n : m
		for (i = 1; i <= k; i++) { p = x[i] + 0; q = y[i] + 0; if (p > q) exit 0; if (p < q) exit 1 } exit 1 }'
}
ARCH=$(uname -m)

# ---------- hashing (Tiger / Leopard: openssl sha1; 10.6+: shasum) ----------
sha1() { openssl sha1 < "$1" 2>/dev/null | sed 's/.* //'; }
sha256() { if [ -x /usr/bin/shasum ]; then shasum -a 256 "$1" 2>/dev/null | cut -c1-64; else openssl dgst -sha256 < "$1" 2>/dev/null | sed 's/.* //'; fi; }
fsize() { [ -f "$1" ] && wc -c < "$1" | tr -d ' '; }   # wc -c: the same on every system (stat -f differs)
HOWCK=""   # names36a: which recorded sum the last file passed, for the log
hashok() { # file size sha1 sha256 -> 0 when the recorded values match (size may be empty) (SHA-256 where this system can, else SHA-1)
	HOWCK=""; [ -f "$1" ] || return 1
	[ -z "$2" ] || [ "$(fsize "$1")" = "$2" ] || return 1
	HOWCK=" (SHA-256 is right)"
	_s=$(sha256 "$1"); if [ ${#_s} = 64 ] && [ -n "$4" ]; then [ "$_s" = "$4" ]; return; fi
	HOWCK=" (SHA-1 is right; no SHA-256 to compare here)"
	[ -n "$3" ] && [ "$(sha1 "$1")" = "$3" ]
}
teamok() { # app team -> 0 when codesign says it is intact and signed by that Developer ID team (10.5+)
	[ -x /usr/bin/codesign ] || return 1
	codesign --verify "$1" 2>/dev/null || { logw "codesign --verify failed: $1"; return 1; }
	codesign -dv --verbose=2 "$1" 2>&1 | grep -q "Authority=Developer ID Application: .*($2)" && return 0
	codesign -dv --verbose=2 "$1" 2>&1 | grep -q "TeamIdentifier=$2"
}

# ---------- downloads ----------
# Old curl (Tiger, Leopard) has no --proto-redir and would follow file:// redirects: there they are followed by hand.
if { curl --help all 2>/dev/null; curl --help 2>/dev/null; } | grep -q proto-redir; then CURLL="-L --proto-redir =http,https"; else CURLL=""; fi
rurl() {
	_u="$1"; [ -n "$CURLL" ] && { echo "$_u"; return 0; }
	_i=0; while [ $_i -lt 6 ]; do
		_l=$(curl -q -s -I -m 30 "$_u" 2>/dev/null | tr -d '\r' | sed -n 's/^[Ll][Oo][Cc][Aa][Tt][Ii][Oo][Nn]: *//p' | tail -1)
		[ -z "$_l" ] && { echo "$_u"; return 0; }
		case "$_l" in http://*|https://*) _u="$_l" ;; /*) _u="$(echo "$_u" | sed 's#^\([a-z]*://[^/]*\).*#\1#')$_l" ;; *) return 1 ;; esac
		_i=$((_i + 1))
	done; return 1
}
CURID=""
offline() { # offline28a: 0 when this system has no way out to the internet (Lion, 24 Dec: every item said "download or check failed")
	for _f in -inet -inet6; do route -n get $_f default 2>/dev/null | grep -q 'interface:' && return 1; done; return 0
}
getfile() { # url out maxbytes -> 0 when a file came (progress lines while it runs)
	_u=$(rurl "$1") || return 1
	rm -f "$2"
	curl -q -sf $CURLL -m 7200 --max-filesize "$3" -o "$2" "$_u" & cp=$!
	while kill -0 $cp 2>/dev/null; do
		_g=$(fsize "$2" 2>/dev/null); _g=${_g:-0}
		_p=$(awk -v g="$_g" -v m="$3" 'BEGIN { p = g * 100 / m; if (p > 99) p = 99; printf "%d", p }')
		gui "PCT $CURID $_p"
		sleep 1
	done
	wait $cp; _rc=$?; cp=""
	[ $_rc = 0 ] || logw "curl error $_rc: $_u"
	[ $_rc = 23 ] && why "the download could not be saved (is the startup disk full?)"
	[ $_rc = 0 ] && [ -s "$2" ]
}
wayback() { echo "http://web.archive.org/web/2026id_/$1"; }   # the Internet Archive's newest copy of that URL


# ---------- the catalog ----------
CATALOG="$HERE/extra-apps-catalog.txt"
[ -f "$CATALOG" ] || die "extra-apps-catalog.txt is missing beside this script."
grep '^N|' "$CATALOG" | cut -d'|' -f2 > "$TMPD/ids"
nf() { grep "^N|$1|" "$CATALOG" | head -1 | cut -d'|' -f"$2"; }   # id field -> 3 group, 4 name, 5 bundle, 6 default, 7 note
cands() { # id ProductVersion -> the fitting I lines (version|file|url|size|sha1|sha256|kind|team|flags), best first
	grep "^I|$1|" "$CATALOG" | while IFS='|' read _t _id _lo _hi _rest; do
		vnewer "$_lo" "$2" && continue          # needs a newer system
		vnewer "$_hi" "$2" || continue          # made for older systems only
		echo "$_rest"
	done
}
if [ -z "$ONLY" ]; then
	ONLY=","; for id in $(cat "$TMPD/ids"); do [ "$(nf $id 6)" = 1 ] && ONLY="$ONLY$id,"; done
fi
gtitle() { case "$1" in apps) echo "Apps" ;; browsers) echo "Web Browsers" ;; utilities) echo "Utilities" ;; developer) echo "Developer Tools" ;; wowfunhappy) echo "Mavericks Forever (Wowfunhappy)" ;; *) echo "$1" ;; esac; }
# ---------- systems: this one and the others on mounted disks ----------
appsdir_of() { # system volume -> its Applications folder ("" when it can't be written to from here)
	[ "$1" = / ] && { echo /Applications; return; }
	_v=$(sed -n '/ProductVersion/{n;s/.*<string>\(.*\)<\/string>.*/\1/p;}' "$1/System/Library/CoreServices/SystemVersion.plist" 2>/dev/null)
	if [ "$(darwin_of "$_v")" -ge 19 ] 2>/dev/null; then   # 10.15+: Applications lives on the system's Data volume
		[ -d "$1 - Data/Applications" ] && { echo "$1 - Data/Applications"; return; }
		_c=$(diskutil info "$1" 2>/dev/null | sed -n 's/.*APFS Container: *//p' | head -1)
		for _d in /Volumes/*; do
			[ "$_d" = "$1" ] || [ -f "$_d/System/Library/CoreServices/SystemVersion.plist" ] && continue
			[ -d "$_d/Applications" ] && [ -d "$_d/Users" ] || continue
			[ -n "$_c" ] && diskutil info "$_d" 2>/dev/null | grep -q "APFS Container: *$_c" && { echo "$_d/Applications"; return; }
		done
		echo ""; return
	fi
	echo "$1/Applications"
}
: > "$TMPD/targets"
addtarget() { # volume
	_p="$1/System/Library/CoreServices/SystemVersion.plist"; [ "$1" = / ] && _p=/System/Library/CoreServices/SystemVersion.plist
	[ -f "$_p" ] || return
	_v=$(sed -n '/ProductVersion/{n;s/.*<string>\(.*\)<\/string>.*/\1/p;}' "$_p" 2>/dev/null)
	[ -n "$_v" ] || return
	_a=$(appsdir_of "$1")
	_d=$(darwin_of "$_v")
	[ "$_d" -ge 8 ] 2>/dev/null || return                     # 10.3 and older: nothing here runs there
	echo "$1|$_v|$_a" >> "$TMPD/targets"
}
case "$TARGETS" in all|boot) addtarget / ;; *) echo ",$TARGETS," | grep -qF ",/," && addtarget / ;; esac
if [ "$TARGETS" != boot ]; then
	for v in /Volumes/*; do
		[ -d "$v" ] || continue
		[ "$(cd "$v" 2>/dev/null && pwd -P)" = / ] && continue   # the boot disk's own link in /Volumes
		case "$TARGETS" in all) ;; *) echo ",$TARGETS," | grep -qF ",$v," || continue ;; esac
		addtarget "$v"
	done
fi

NOW="$OSV"; ISROOT=0; [ "$(id -u)" = 0 ] && ISROOT=1

# ---------- GitHub release assets: "owner/repo@tag~regex" -> lines name|sha256|url ----------
ghassets() {
	_r=$(echo "$1" | cut -d@ -f1); _rest=$(echo "$1" | cut -d@ -f2-); _tag=$(echo "$_rest" | cut -d'~' -f1); _re=$(echo "$_rest" | cut -d'~' -f2- | tr ';' '|')
	if [ "$_tag" = latest ]; then _a="https://api.github.com/repos/$_r/releases/latest"; else _a="https://api.github.com/repos/$_r/releases/tags/$_tag"; fi
	_j=$(curl -q -sf --connect-timeout 10 -m 60 -H "Accept: application/vnd.github+json" "$_a" 2>/dev/null); _grc=$?
	[ $_grc = 0 ] || return $_grc; [ -n "$_j" ] || return 1
	echo "@@REACHED"
	echo "$_j" | tr ',{}' '\n\n\n' | awk -v re="$_re" '
		/^ *"name": *"/ { n = $0; sub(/^ *"name": *"/, "", n); sub(/".*/, "", n) }
		/^ *"digest": *"sha256:/ { d = $0; sub(/^ *"digest": *"sha256:/, "", d); sub(/".*/, "", d) }
		/^ *"browser_download_url": *"/ { u = $0; sub(/^ *"browser_download_url": *"/, "", u); sub(/".*/, "", u)
			if (n ~ re) print n "|" d "|" u; n = ""; d = "" }'
}

# ---------- fetch one build, checked ----------
# fetchbuild "candidate line" -> prints "app|path", "pkg|path", "clt|dist path" or "sdks|folder"; fails with WHY set
WHY=""; VLCSHA=""
why() { WHY="$*"; echo "$*" > "$TMPD/why"; }   # fetchbuild runs in $(...): the reason goes through a file
findin() { # folder -> its first .app, else its first installer package; one folder level down when needed (no links)
	for _k in app pkg mpkg; do
		for _x in "$1"/*.$_k; do [ -e "$_x" ] && { echo "$_x"; return 0; }; done
	done
	for _s in "$1"/*; do
		[ -d "$_s" ] && [ ! -L "$_s" ] || continue
		case "$_s" in *.app|*.pkg|*.mpkg) continue ;; esac
		for _k in app pkg mpkg; do
			for _x in "$_s"/*.$_k; do [ -e "$_x" ] && { echo "$_x"; return 0; }; done
		done
	done
	return 1
}
undmg() { # logs1222: detaches $MNT, by force when it is still busy, so the next image can be opened
	for _i in 1 2 3; do hdiutil detach -quiet "$MNT" 2>/dev/null && { MNT=""; return 0; }; sleep 2; done
	hdiutil detach -force -quiet "$MNT" 2>/dev/null; MNT=""; return 0
}
samefiles() { # source app, its copy -> 0 when every file and link is there and equal; a file ditto missed is copied again
	(cd "$1" && find . \( -type f -o -type l \) -print) | { while IFS= read -r _f; do
		if [ -L "$1/$_f" ]; then [ -L "$2/$_f" ] && continue; logw "missing link: $_f"; exit 1; fi
		cmp -s "$1/$_f" "$2/$_f" && continue
		mkdir -p "$(dirname "$2/$_f")" && cat "$1/$_f" > "$2/$_f" 2>&4 && cmp -s "$1/$_f" "$2/$_f" || { logw "could not copy: $_f"; exit 1; }
		[ -x "$1/$_f" ] && chmod 755 "$2/$_f"
		logw "copied again: $_f"
	done; exit 0; }
}
copyx() { # logs1222i: ditto; 10.4 - 10.6 cannot write the long signature attributes of newer apps (18 Dec: 406 files of
	# VLC 3.0.24 on 10.5, 394 of 2.2.8 on 10.6), so there, and only for that error, once more without them; the copy is then compared
	ditto "$1" "$2" 2> "$TMPD/ditto.err" && return 0
	logw "ditto $(basename "$1"): $(grep -c . "$TMPD/ditto.err") error lines, the first ones and any other kind:"
	{ head -3 "$TMPD/ditto.err"; grep -v "Argument list too long" "$TMPD/ditto.err" | head -20; } >&4 2>/dev/null
	rm -rf "$2"
	case "$(uname -r)" in 8.*|9.*|10.*) ;; *) return 1 ;; esac
	grep -q "Argument list too long" "$TMPD/ditto.err" || return 1
	ditto --norsrc --noextattr "$1" "$2" 2>&4 || ditto --norsrc "$1" "$2" 2>&4
	[ -d "$2" ] && samefiles "$1" "$2" || { rm -rf "$2"; return 1; }
	: > "$(dirname "$2")/.stripped"; logw "$(basename "$1"): copied without extended attributes, every file compared"
}
unquar() { # logs1222i: 10.5's xattr has no -r and prints its help instead: there the app's own folder is enough
	xattr -dr com.apple.quarantine "$1" > /dev/null 2>&1 || xattr -d com.apple.quarantine "$1" > /dev/null 2>&1
	return 0
}
untar() { # archive -> unpacked into the current folder; tar has no xz on 10.6 (24 Dec), there xzdec-i386 beside this script reads it
	tar -xf "$1" 2> "$TMPD/tar.err" && return 0
	case "$1" in *.xz) ;; *) cat "$TMPD/tar.err" >&4; return 1 ;; esac
	[ -f "$HERE/xzdec-i386" ] || { cat "$TMPD/tar.err" >&4; return 1; }
	cp "$HERE/xzdec-i386" "$TMPD/xzdec" || return 1
	# it runs as root: only the recorded one, checked in our own folder, where nobody else can change it any more
	[ "$(sha1 "$TMPD/xzdec")" = 048347e093570ceac3079bf7c01dd4ac64cb2aa8 ] || { rm -f "$TMPD/xzdec"; say "  xzdec-i386 beside this script is not the recorded file: not used"; return 1; }
	chmod 755 "$TMPD/xzdec" || return 1
	rm -f "$TMPD/xz.bad"
	{ "$TMPD/xzdec" < "$1" 2>&4 || : > "$TMPD/xz.bad"; } | tar -xf - 2>&4 && [ ! -e "$TMPD/xz.bad" ]
}
unpack() { # kind file dir -> unpacks an .app or an installer package into dir
	case "$1" in
	zip) ditto -x -k "$2" "$3" ;;
	tar) (cd "$3" && untar "$2") ;;
	dmg|dmgpkg) MNT="$TMPD/mnt"; mkdir -p "$MNT"
		yes | hdiutil attach -nobrowse -readonly -noautoopen -mountpoint "$MNT" "$2" > /dev/null 2>&1 || { MNT=""; return 1; }
		_a=$(findin "$MNT")
		[ -n "$_a" ] || { undmg; return 1; }
		copyx "$_a" "$3/$(basename "$_a")"; _r=$?
		undmg; return $_r ;;
	pkg) ln -s "$2" "$3/$(basename "$2")" ;;
	dmgall) MNT="$TMPD/mnt"; mkdir -p "$MNT" "$3/content"   # the whole disk image (plug-ins, uninstallers, read-mes)
		yes | hdiutil attach -nobrowse -readonly -noautoopen -mountpoint "$MNT" "$2" > /dev/null 2>&1 || { MNT=""; return 1; }
		ditto "$MNT" "$3/content"; _r=$?
		undmg
		rm -rf "$3/content/__MACOSX" "$3/content/.Trashes" "$3/content/.fseventsd"; return $_r ;;
	esac
}
room() { # folder kilobytes disk's-name -> 0 when that disk has the room (or df can't say); else the reason is in WHY
	_a=$(df -k "$1" 2>/dev/null | awk 'NR > 1 { for (i = 2; i <= NF; i++) if ($i ~ /^[0-9]+%$/) { v = $(i - 1); print (v < 0 ? 0 : v); exit } }')
	case "$_a" in ""|*[!0-9]*) return 0 ;; esac
	[ "$_a" -ge "$2" ] && return 0
	why "not enough free space on $3: this needs about $(($2 / 1024 + 1)) MB, and $((_a / 1024)) MB are free"; logw "$WHY"; return 1
}
ksize() { _z=$(du -sk "$1" 2>/dev/null | awk '{ print $1 }'); case "$_z" in ""|*[!0-9]*) echo 0 ;; *) echo "$_z" ;; esac; }   # file or folder -> kilobytes, 0 when unknown
dname() { [ "$1" = / ] && echo "the startup disk" || basename "$1"; }   # volume -> its name in a message
download() { # url out size sha1 sha256 maxbytes -> fetched and checked (pinned ones only when they match), Wayback second
	# room26a: what it unpacks to is about three times its size (a package stays packed), and the download comes on top
	_k=$((${3:-$LIVE} / 1024)); case "$2" in *pkg) _x=0 ;; *) _x=3 ;; esac
	if { [ -n "$4" ] || [ -n "$5" ]; } && hashok "$2" "$3" "$4" "$5"; then logw "$(basename "$2") was downloaded before$HOWCK"; room "$CACHE" $((_k * _x)) "the startup disk"; return; fi
	room "$CACHE" $((_k * (_x + 1))) "the startup disk" || return 1
	for u in "$1" "$(wayback "$1")"; do
		HOWCK=" (no recorded sum to compare)"
		[ "$LIVE" = 0 ] || [ "$u" = "$1" ] || break   # wfhlive32a: nothing is recorded for it, so no other source
		getfile "$u" "$2.part" "${6:-1500000000}" || continue
		if [ -n "$4" ] || [ -n "$5" ]; then hashok "$2.part" "$3" "$4" "$5" || { logw "$(basename "$2") from $u: not the recorded file"; continue; }; fi
		mv -f "$2.part" "$2"; logw "$(basename "$2") from $u$HOWCK"; return 0
	done
	rm -f "$2.part"; return 1
}
oursrc() { # vtfull37: app -> its copy in this package: the full one, unless the small one is a newer build
	if [ ! -d "$HERE/$1" ]; then echo "$HERE/${1%.*}-Full/$1"
	elif [ ! -d "$HERE/${1%.*}-Full/$1" ] || vnewer "$(pver "$HERE/$1/Contents/Info.plist" CFBundleVersion)" "$(pver "$HERE/${1%.*}-Full/$1/Contents/Info.plist" CFBundleVersion)"; then echo "$HERE/$1"
	else echo "$HERE/${1%.*}-Full/$1"; fi
}
fwpack() { # vtfull37: app -> its packed Aqua WebKit in this package (10.9 needs it), or nothing
	for _x in "$HERE/${1%.*}-Full/$1" "$HERE/$1"; do [ -f "$_x/Contents/Resources/Frameworks.tgz" ] && { echo "$_x/Contents/Resources/Frameworks.tgz"; return; }; done
}
fwroom() { # vtfull37: app, applications folder: on 10.9 the packed web engine is unpacked there too (142 MB become 530)
	case "$ver" in 10.9|10.9.*) [ ! -f "$1/Contents/Resources/Frameworks.tgz" ] || room "$2" $(($(ksize "$1") * 4)) "$(dname "$vol")" ;; esac
}
LIVE=0   # wfhlive32a: the size of the recorded build while a newer one is fetched (inside fetchbuild)
fetchbuild() {
	IFS='|' read ver file url size s1 s256 kind team flags <<EOF
$1
EOF
	case ",$flags" in *,live=*) LIVE=${flags##*live=}; LIVE=${LIVE:-1}; CURLL=$HTTPSL ;; esac
	_dir="$TMPD/x.$(echo "$file$ver" | tr -c 'A-Za-z0-9.\n' '_')"; mkdir -p "$_dir"
	pinned=0; [ -n "$s1$s256$size" ] && pinned=1
	why "download or check failed"
	case "$url" in
	bundled) # the full build from the Extra Apps companion zip (<Name>-Full/ beside this script) wins over the copy in READY
		_src=$(oursrc "$file"); _fw=""
		[ -d "$_src" ] || { why "not in this package"; return 1; }
		case "$TVER" in 10.9|10.9.*) [ -f "$_src/Contents/Resources/Frameworks.tgz" ] || _fw=$(fwpack "$file") ;; esac
		[ -z "$_fw" ] || _dir="$_dir.fw"; mkdir -p "$_dir"
		room "$TMPD" $(($(ksize "$_src") + $([ -z "$_fw" ] && echo 0 || ksize "$_fw"))) "the startup disk" || return 1
		ditto "$_src" "$_dir/$file" && { [ -z "$_fw" ] || cp "$_fw" "$_dir/$file/Contents/Resources/Frameworks.tgz"; } || { why "could not copy $file"; return 1; }
		echo "app|$_dir/$file"; return ;;
	engine:*) # engine29a: the same app with its own web engine inside, for systems whose WebKit can't run YouTube (10.5 - 10.8)
		_src=$(oursrc "$file"); _en="$HERE/VacuumTube-Engine/${url#engine:}"
		[ -d "$_src" ] || { why "not in this package"; return 1; }
		hashok "$_en" "$size" "$s1" "$s256" || { why "its web engine is missing or damaged in this package"; logw "$WHY: ${url#engine:}"; return 1; }
		_dir="$_dir.${url#engine:}"; mkdir -p "$_dir"
		_fw="$_src/Contents/Resources/Frameworks.tgz"   # Aqua WebKit: 10.9 only, so it is not copied at all
		room "$TMPD" $(($(ksize "$_src") - $(ksize "$_fw") + $(ksize "$_en") * 5)) "the startup disk" || return 1
		mkdir "$_dir/$file" && (cd "$_src" && tar -cf - --exclude Frameworks.tgz .) 2>&4 | (cd "$_dir/$file" && tar -xpf -) 2>&4 && [ -f "$_dir/$file/Contents/Info.plist" ] || { why "could not copy $file"; return 1; }
		(cd "$_dir/$file" && untar "$_en") >&4 2>&1 && [ -x "$_dir/$file/Contents/MacOS/VacuumTubeEngine" ] && [ -f "$_dir/$file/Contents/Resources/Engine/systems" ] ||
			{ why "its web engine could not be unpacked"; return 1; }
		echo "app|$_dir/$file"; return ;;
	clt:*) fetchclt "$TVER" "$_dir"; return ;;
	sdks:*)   # every SDK archive of that release: the H lines hold their recorded checksums
		[ -f "$CACHE/MacOSX11.3.sdk.tar.xz" ] || room "$CACHE" 600000 "the startup disk" || return 1
		for _u in $(grep "^H|${url#sdks:}" "$CATALOG" | cut -d'|' -f2); do
			_n=$(basename "$_u")
			download "$_u" "$CACHE/$_n" "" "" "$(grep -F "H|$_u|" "$CATALOG" | head -1 | cut -d'|' -f3)" 200000000 ||
				{ why "$_n could not be downloaded. Run this again: the ones that came in are kept"; return 1; }
			ln -s "$CACHE/$_n" "$_dir/$_n"
		done
		ls "$_dir"/*.tar.* > /dev/null 2>&1 || return 1
		echo "sdks|$_dir"; return ;;
	gh:*)
		case "$url" in *@latest~*)   # 18b: a "latest" release is only measured (--pin-report), never installed unpinned
			if [ -z "$s1$s256" ] && [ "$MODE" != pin ]; then why "the latest release is not pinned yet"; return 1; fi ;;
		esac
		_as=$(ghassets "${url#gh:}")
		[ -n "$_as" ] || { why "could not reach GitHub (check the connection and the date and time)"; return 1; }
		_as=$(echo "$_as" | grep -v '^@@REACHED$')
		[ -n "$_as" ] || { why "no matching file in that GitHub release (${url#gh:})"; return 1; }
		IFS='|' read _n _d _u <<EOF
$( { echo "$_as" | grep -v '^[^|]*||'; echo "$_as"; } | head -1)
EOF
		echo "$_u" > "$TMPD/ghurl"
		if [ -n "$s1$s256" ]; then   # pinned GitHub build: the file name in the regex is exact; our recorded hashes decide
			download "$_u" "$CACHE/$_n" "$size" "$s1" "$s256" || return 1
		elif [ -n "$_d" ]; then
			download "$_u" "$CACHE/$_n" "" "" "$_d" || return 1
		elif [ "$MODE" = pin ]; then  # --pin-report only records what it got; nothing is installed from it
			download "$_u" "$CACHE/$_n" "" "" "" || return 1
		else
			why "GitHub publishes no checksum for $_n"; return 1
		fi
		case "$_n" in *.dmg) kind=dmg ;; *.zip) kind=zip ;; *.tar.*|*.tgz|*.tbz) kind=tar ;; *.pkg) kind=pkg ;; *) why "unknown file type: $_n"; return 1 ;; esac
		_out="$CACHE/$_n"; ver=$(echo "$_n" | sed -n 's/^[^0-9]*\([0-9][0-9.]*[0-9]\).*/\1/p') ;;
	*)
		_out="$CACHE/$file"
		if [ $pinned = 0 ]; then   # a current release: find its file name first
			case "$file" in
			"Mactracker (current)")
				file=$(curl -q -sf -m 60 https://mactracker.ca/ | grep -o 'downloads/Mactracker_[0-9.]*\.zip' | head -1 | sed 's,downloads/,,')
				[ -n "$file" ] || return 1
				url="https://mactracker.ca/downloads/$file"; _out="$CACHE/$file" ;;
			"VLC (current)")
				_f=intel64; [ "$ARCH" = arm64 ] && _f=universal
				file=$(curl -q -sf -m 60 "$url" | grep -o "vlc-[0-9.]*-$_f\.dmg\"" | head -1 | tr -d '"')
				[ -n "$file" ] || return 1
				VLCSHA=$(curl -q -sf -m 60 "$url$file.sha256" | cut -c1-64)
				[ ${#VLCSHA} = 64 ] || { why "VideoLAN's checksum could not be read"; return 1; }
				s256=$VLCSHA; url="$url$file"; _out="$CACHE/$file" ;;
			esac
		fi
		download "$url" "$_out" "$size" "$s1" "$s256" "${size:-1500000000}" || return 1 ;;
	esac
	case "$kind" in component|prefpane|workflow|action|mailbundle|mip)   # plug-ins: the whole image, placed by putkind
		unpack dmgall "$_out" "$_dir" || { why "could not open $(basename "$_out")"; return 1; }
		echo "$kind|$_dir/content"; return ;;
	esac
	case "$kind,$flags," in dmgpkg,*sys,*)   # system changes: keep the image's uninstaller beside the package
		unpack dmgall "$_out" "$_dir" || { why "could not open $(basename "$_out")"; return 1; }
		_app=$(findin "$_dir/content")
		case "$_app" in *.pkg|*.mpkg) echo "pkg|$_app"; return ;; esac
		why "nothing to install in $(basename "$_out")"; return 1 ;;
	esac
	unpack "$kind" "$_out" "$_dir" || { why "could not open $(basename "$_out")"; return 1; }
	_app=$(findin "$_dir")
	case "$_app" in *.app)
		if [ -n "$team" ] && [ $pinned = 0 ]; then   # not pinned: the developer's signature must vouch
			teamok "$_app" "$team" || { why "not signed by its developer ($team)"; logw "$file: not signed by $team"; return 1; }
		fi
		echo "app|$_app"; return ;;
	*.pkg|*.mpkg) echo "pkg|$_app"; return ;;
	esac
	why "nothing to install in $(basename "$_out")"; return 1
}
applesigned() { # pkg -> 0 when pkgutil shows Apple's own installer signature (10.7+; 10.5 and 10.6 can't check one)
	pkgutil --check-signature "$1" 2>/dev/null | grep -q -e "Software Update" -e "Apple Software" -e "Apple Inc."
}
fetchclt() { # ProductVersion dir -> "clt|dist" for the newest Command Line Tools Apple's catalog has for that system
	_l=$(grep '^C|' "$CATALOG" | while IFS='|' read _t _pid _lo _hi _ti _du _pk; do
		vnewer "$_lo" "$1" && continue; vnewer "$_hi" "$1" || continue; echo "$_pid|$_du|$_pk"; break; done)
	[ -n "$_l" ] || { why "Apple has no Command Line Tools for $1 in its catalog: use xcode-select --install there"; return 1; }
	IFS='|' read _pid _du _pk <<EOF
$_l
EOF
	mkdir -p "$CACHE/clt-$_pid"
	download "$_du" "$CACHE/clt-$_pid/$_pid.dist" "" "" "" 5000000 || return 1
	for _u in $(echo "$_pk" | tr ',' ' '); do
		_n=$(basename "$_u")
		_h=$(grep -F "H|$_u|" "$CATALOG" | head -1 | cut -d'|' -f3)   # sl24a: recorded for every system a package can reach from 10.6
		if [ -n "$_h" ]; then download "$_u" "$CACHE/clt-$_pid/$_n" "" "" "$_h" 3000000000 || return 1; continue; fi
		[ -s "$CACHE/clt-$_pid/$_n" ] && applesigned "$CACHE/clt-$_pid/$_n" && continue
		download "$_u" "$CACHE/clt-$_pid/$_n" "" "" "" 3000000000 || return 1
		applesigned "$CACHE/clt-$_pid/$_n" || { why "Apple's signature on $_n could not be confirmed here"; rm -f "$CACHE/clt-$_pid/$_n"; return 1; }
	done
	echo "clt|$CACHE/clt-$_pid/$_pid.dist"
}

# ---------- install ----------
securepath() { # folder... (each inside the one before) -> each a real folder owned by root:wheel, 755; anything else there is moved aside first
	for _x in "$@"; do
		if [ -L "$_x" ] || { [ -e "$_x" ] && [ ! -d "$_x" ]; }; then
			mv "$_x" "$_x.moved-aside.$(date +%Y%m%d-%H%M%S).$$" || return 1; logw "moved aside (not a real folder): $_x"
		fi
		[ -d "$_x" ] || mkdir -m 755 "$_x" || return 1
		chown root:wheel "$_x" && chmod 755 "$_x" || return 1
		[ ! -L "$_x" ] && [ -d "$_x" ] || return 1
	done
}
volof() { case "$1" in /Volumes/*) echo "$1" | cut -d/ -f1-3 ;; esac; }   # path -> its volume's mount point ("" = the start-up disk)
aside() { # existing item -> moved to <its volume>/Library/Application Support/Acer5920G/ExtraApps/replaced/<name>.<date> (dropold may remove it)
	ASIDE=""   # where it went, so a failed replace can put it back
	[ -e "$1" ] || [ -L "$1" ] || return 0
	_v=$(volof "$1"); _r="$_v/Library/Application Support/Acer5920G/ExtraApps/replaced"
	[ -d "$_v/Library/Application Support" ] && [ ! -L "$_v/Library/Application Support" ] || return 1
	securepath "$_v/Library/Application Support/Acer5920G" "$_v/Library/Application Support/Acer5920G/ExtraApps" "$_r" || return 1
	_t="$_r/$(basename "$1").$(date +%Y%m%d-%H%M%S)"; [ -e "$_t" ] && _t="$_t.$$"
	mv "$1" "$_t" || return 1
	ASIDE=$_t; logw "kept the replaced copy: $_t"
}
unpackfw() { # app-bundle: Contents/Resources/Frameworks.tgz -> Contents/Frameworks (checked, then moved in whole)
	_c="$1/Contents"; _t="$_c/Resources/Frameworks.tgz"
	[ -f "$_t" ] && [ ! -L "$_t" ] && [ ! -e "$_c/Frameworks" ] || return 0
	# files, folders and relative links that stay inside (no "/", no ".."): nothing may land outside Contents/Frameworks
	_bad=$(tar -tvzf "$_t" 2>/dev/null | awk '{c=substr($1,1,1); if (c=="-" || c=="d") next
		if (c=="l") { i=index($0," -> "); t=substr($0,i+4); if (i && t !~ /^\// && t !~ /(^|\/)\.\.(\/|$)/) next }
		print; exit}')
	[ -z "$_bad" ] || { say "  Frameworks.tgz holds an entry that points outside the app, left packed"; return 1; }
	_bad=$(tar -tzf "$_t" 2>/dev/null | grep -E -e '^/|(^|/)\.\.(/|$)' -e ' -> ' | head -1)
	[ -z "$_bad" ] && tar -tzf "$_t" > /dev/null 2>&1 || { say "  Frameworks.tgz is damaged or unsafe, left packed"; return 1; }
	_n=$(mktemp -d "$_c/.fw.XXXXXX") || return 1
	# what was unpacked is checked again entry by entry: every link relative, no "..", nothing but files, folders, links
	if tar -xzf "$_t" -C "$_n" 2>&4 && [ -z "$(find "$_n" ! -type f ! -type d ! -type l | head -1)" ] \
		&& [ -z "$(find "$_n" -type l | while IFS= read -r _l; do case "$(readlink "$_l")" in (""|/*|..|../*|*/..|*/../*) echo "$_l" ;; esac; done)" ]; then
		[ "$(id -u)" = 0 ] && chown -R "$(stat -f %u:%g "$1")" "$_n" 2>/dev/null
		if chmod 755 "$_n" && mv "$_n" "$_c/Frameworks"; then
			# the tgz stays (the signature seals it); the bundle is signed again ad hoc so its seal covers Frameworks
			if [ ! -x /usr/bin/codesign ]; then logw "$(basename "$1"): no codesign here, not signed again after unpacking Aqua WebKit"
			elif codesign --force --deep --sign - "$1" >&4 2>&1; then :
			elif codesign --force --sign - "$1" >&4 2>&1; then logw "$(basename "$1"): signed again without --deep (Frameworks not sealed)"
			else logw "$(basename "$1"): could not sign again after unpacking Aqua WebKit"; fi
			return 0
		fi
	fi
	rm -rf "$_n"; say "  could not unpack Frameworks.tgz, left packed"; return 1
}
fullkind() { if [ -f "$1/Contents/Resources/Engine/systems" ]; then echo "engine $(cat "$1/Contents/Resources/Engine/systems")"; elif [ -e "$1/Contents/Resources/Frameworks.tgz" ] || [ -d "$1/Contents/Frameworks" ]; then echo full; else echo slim; fi; }
momigfx() { # applications-folder: momiji31a: on processors from before 2010 (no SSE4.2) Momiji starts with graphics acceleration off:
	# its makers report crashes in the drawing part there. Only the default: its own Settings (Performance) switch it on again. The app carries no signature
	[ -n "$1" ] && [ "$(sysctl -n hw.optional.sse4_2 2>/dev/null)" = 0 ] || return 0
	for _a in "$1/Momiji-Stable.app" "$1/Momiji.app"; do
		_r="$_a/Contents/Resources"; _f="$_r/defaults/pref/acer-graphics.js"
		[ -f "$_r/omni.ja" ] && [ ! -L "$_a" ] && [ ! -e "$_f" ] && [ ! -e "$_a/Contents/_CodeSignature" ] || continue
		mkdir -p "$_r/defaults/pref" && echo 'pref("layers.acceleration.disabled", true);' > "$_f" || { logw "$_a: graphics setting could not be written"; continue; }
		chown -R root:admin "$_r/defaults"; chmod -R u+rwX,g+rwX,o+rX,o-w "$_r/defaults"; logw "$_a: starts with graphics acceleration off on this processor"
	done; return 0
}
place() { # app-bundle applications-folder [name] -> copies it in with the right owner and permissions
	_n=${3:-$(basename "$1")}; _dst="$2/$_n"
	PLACED=""   # logs1222i: 1 only when this call copied the app
	[ -d "$2" ] || mkdir -p "$2" || return 1
	_v1=$(defaults read "$1/Contents/Info" CFBundleVersion 2>/dev/null)   # F4b: the same build again is left as it is
	if [ -n "$_v1" ] && [ -d "$_dst" ] && [ ! -L "$_dst" ] && [ "$(defaults read "$_dst/Contents/Info" CFBundleVersion 2>/dev/null)" = "$_v1" ] \
		&& [ "$(defaults read "$1/Contents/Info" CFBundleShortVersionString 2>/dev/null)" = "$(defaults read "$_dst/Contents/Info" CFBundleShortVersionString 2>/dev/null)" ] \
		&& [ "$(fullkind "$1")" = "$(fullkind "$_dst")" ] && _x1=$(defaults read "$1/Contents/Info" CFBundleExecutable 2>/dev/null) \
		&& [ -n "$_x1" ] && cmp -s "$1/Contents/MacOS/$_x1" "$_dst/Contents/MacOS/$_x1"; then
		logw "$_n $_v1 is already in $2"; return 0
	fi
	# engine29a: a package without the web engine never takes it out of the same version
	case "$(fullkind "$_dst")|$(fullkind "$1")" in "engine "*"|engine "*) ;; "engine "*)
		[ -n "$_v1" ] && [ "$(defaults read "$_dst/Contents/Info" CFBundleVersion 2>/dev/null)" = "$_v1" ] && { logw "$_n $_v1 in $2 has its own web engine: kept"; return 0; } ;; esac
	room "$2" "$(ksize "$1")" "$(dname "$vol")" || return 1
	aside "$_dst.extraapps-new" || return 1
	ditto "$1" "$_dst.extraapps-new" || return 1
	aside "$_dst" || return 1
	mv "$_dst.extraapps-new" "$_dst" || { [ -n "$ASIDE" ] && mv "$ASIDE" "$_dst"; return 1; }
	chown -R root:admin "$_dst" 2>/dev/null
	chmod -R u+rwX,g+rwX,o+rX,o-w "$_dst"
	unquar "$_dst"
	PLACED=1; return 0
}
oursbefore() { # app version yyyymmddHHMMSS volume -> 0 when a log says we copied that version into this system's Applications before then
	if [ "$4" = / ]; then _on=""; for _x in /Volumes/*; do [ -L "$_x" ] && [ "$_x" -ef / ] && _on="$_on/${_x##*/}"; done; _ov=""
	else _on="/${4##*/}"; _ov=$4; fi
	_ol="Library/Logs/Acer5920G/install-extra-apps.log"
	{	[ -f "$_ov/$_ol" ] && sed 's/^/=/' "$_ov/$_ol"      # the system's own log: "/Applications"
		[ -n "$_ov" ] && [ -f "/$_ol" ] && sed 's/^/+/' "/$_ol"      # the others: "/Volumes/<name>/Applications"
		for _x in /Volumes/*; do
			[ -L "$_x" ] || [ "$_x" = "$4" ] && continue
			[ -f "$_x/$_ol" ] && sed 's/^/+/' "$_x/$_ol"
		done
	} 2>/dev/null | awk -v n="$1" -v ver="$2" -v s="$3" -v names="$_on" '
		{ gsub(/\033\[[0-9;]*m/, "") }
		index($0, " " n " ") && (/ is already in / || / has its own web engine: kept/) { same = 1; next }      # that copy was there before us: its "ok" line proves nothing
		{ i = index($0, "  ok " n " "); if (!i) next
		  if (same) { same = 0; next }
		  a = "  ok " n " " ver " -> "; if (index($0, a) != i) next
		  d = substr($0, 2, 19); gsub(/[^0-9]/, "", d); if (length(d) != 14 || (d "") >= (s "")) next
		  p = substr($0, i + length(a))
		  if (substr($0, 1, 1) == "=") { if (p == "/Applications" || index(p, "/Applications ") == 1) f = 1; next }
		  c = split(names, x, "/")
		  for (j = 1; j <= c; j++) if (x[j] != "") { q = "/Volumes/" x[j] "/Applications"; if (p == q || index(p, q " ") == 1) f = 1 } }
		END { exit !f }'
}
dropold() { # app, its folder, volume: the copy place() just set aside goes, when it was ours and the new one is whole and not older
	[ -n "$PLACED" ] && [ -n "$ASIDE" ] && [ -d "$ASIDE" ] && [ ! -L "$ASIDE" ] || return 0
	case "$ASIDE" in */Acer5920G/ExtraApps/replaced/"$1".20[0-9]*) ;; *) return 0 ;; esac
	_o1=$(defaults read "$ASIDE/Contents/Info" CFBundleShortVersionString 2>/dev/null)
	_o2=$(defaults read "$2/$1/Contents/Info" CFBundleShortVersionString 2>/dev/null)
	_x1=$(defaults read "$2/$1/Contents/Info" CFBundleExecutable 2>/dev/null)
	[ -n "$_o1" ] && [ -n "$_o2" ] && [ -n "$_x1" ] && [ -s "$2/$1/Contents/MacOS/$_x1" ] || return 0
	vnewer "$_o1" "$_o2" && return 0
	_s=${ASIDE##*/"$1".}
	oursbefore "$1" "$_o1" "$(echo "$_s" | cut -c1-15 | tr -d -)" "$3" || return 0
	# renamed first: when the removal is cut short, Install Extras knows the rest as half a copy of ours and clears it
	_g="${ASIDE%/*}/$1.extraapps-new.$_s"
	[ ! -e "$_g" ] && mv "$ASIDE" "$_g" || return 0
	chflags -R nouchg "$_g" 2>/dev/null
	if rm -rf "$_g" 2>&4; then logw "removed the replaced copy, one of ours ($1 $_o1)"; else logw "could not remove all of $_g"; fi
	return 0
}
dropqueued() { # the package folder queuepkg() just replaced: always ours, and the new one is complete
	[ -n "$ASIDE" ] && [ ! -L "$ASIDE" ] && [ -f "$ASIDE/item" ] && [ -f "$ASIDE/SUMS" ] || return 0
	case "$ASIDE" in */Acer5920G/ExtraApps/replaced/"$id".20[0-9]*) rm -rf "$ASIDE" 2>&4 && logw "removed the replaced package folder: $id" ;; esac
	return 0
}
pkgtarget() { # volume version -> installer's -target, or "" when packages can't go there from here (10.15+ volumes)
	[ "$1" = / ] && { echo /; return; }
	[ "$(darwin_of "$2")" -ge 19 ] 2>/dev/null && return
	echo "$1"
}
safpages() { # volume prefix, its OS X version
	# safari27a: Safari 9.1.3 crashed in Aqua WebKit each time it closed the hidden page that makes a Top Sites preview (8730G,
	# 24 Dec). the owner keeps Safari 9, so Safari's own setting stops those hidden pages (1: no fetching). Safari 7.0 is left alone
	case "$2" in 10.9|10.9.*) ;; *) return 0 ;; esac
	[ -d "$1/System/Library/Frameworks/WebKit.framework/Versions/A/Frameworks/WebKitLegacy.framework" ] || return 0
	_sv=$(defaults read "$1/Applications/Safari.app/Contents/Info" CFBundleShortVersionString 2>/dev/null)
	case "$_sv" in ""|7.0|7.0.*) return 0 ;; esac
	_sp="$1/Library/Preferences/com.apple.Safari"
	defaults read "$_sp" DebugSnapshotsUpdatePolicy > /dev/null 2>&1 && return 0
	defaults write "$_sp" DebugSnapshotsUpdatePolicy -int 1 2>/dev/null && chmod 644 "$_sp.plist" 2>/dev/null \
		&& logw "Safari $_sv with Aqua WebKit: Top Sites previews off (they crashed Safari)" || logw "could not write $_sp"
	return 0
}
putone() { # bundle folder -> copied in as root:wheel, replacing an older copy
	_n=$(basename "$1")
	mkdir -p "$2" || return 1
	aside "$2/$_n.extraapps-new" || return 1
	ditto "$1" "$2/$_n.extraapps-new" || return 1
	aside "$2/$_n" || return 1
	mv "$2/$_n.extraapps-new" "$2/$_n" || { [ -n "$ASIDE" ] && mv "$ASIDE" "$2/$_n"; return 1; }
	chown -R root:wheel "$2/$_n" 2>/dev/null; chmod -R u+rwX,go+rX,go-w "$2/$_n"
	unquar "$2/$_n"; return 0
}
items() { # folder pattern -> the outermost matches, one per line (no __MACOSX, no dot names, no links followed)
	find "$1" -name __MACOSX -prune -o -name '.*' -prune -o -name "$2" -print -prune 2>/dev/null
}
WFHDOCK256=f9d924191c99848bcfdcb1b42edad1f3fee437e0538b1478908a875ca8d1d71d   # Acer WFHDock (Launchpad kept working)
acerdock() { # volume prefix -> 0 when the Acer Dock plug-in is in; else none is (one that switches Launchpad off never stays) and DNOTE says why
	_ad="$HERE/WFH/WFHDock.bundle"; _db="$1/usr/share/mip/bundles/WFHDock.bundle"; DNOTE=""
	[ "$(sha256 "$_db/Contents/MacOS/WFHDock" 2>/dev/null)" = "$WFHDOCK256" ] && return 0
	if [ ! -d "$_ad" ]; then DNOTE=" (Dock plug-in left out: the Acer build is not in Extras/WFH)"
	elif [ "$(sha256 "$_ad/Contents/MacOS/WFHDock" 2>/dev/null)" != "$WFHDOCK256" ]; then DNOTE=" (Dock plug-in left out: not the checked Acer build)"
	elif putone "$_ad" "$1/usr/share/mip/bundles" && [ "$(sha256 "$_db/Contents/MacOS/WFHDock")" = "$WFHDOCK256" ]; then return 0
	else DNOTE=" (Dock plug-in left out: could not copy it)"; fi
	aside "$_db"; return 1
}
mipclean() { # volume prefix, volume: noscroll30c (owner, 30 Dec): the scroll bars plug-in and a Dock plug-in that switches Launchpad off go,
	# also when they were put in by hand. They are moved to replaced/, where MIP doesn't load them. MCNOTE says what was done
	MCNOTE=""; _mb="$1/usr/share/mip/bundles"
	if [ -e "$_mb/SnowLeopardScrollBars.bundle" ]; then
		if aside "$_mb/SnowLeopardScrollBars.bundle"; then MCNOTE="; Snow Leopard scroll bars taken out"
			# "Always" goes too when an earlier Extra Apps set it for that plug-in
			_cu=$(stat -f %Su /dev/console 2>/dev/null)
			case "$2|$_cu" in "/|"|"/|root"|"/|loginwindow"|"/|_"*) ;; "/|"*)
				if grep -q 'scroll bars set to Always in System Preferences' "$LOGD/install-extra-apps.log" 2>/dev/null &&
					[ "$(sudo -H -u "$_cu" defaults read -g AppleShowScrollBars 2>/dev/null < /dev/null)" = Always ]; then
					sudo -H -u "$_cu" defaults delete -g AppleShowScrollBars < /dev/null 2>/dev/null; fi ;; esac
		else MCNOTE="; the Snow Leopard scroll bars could not be taken out"; fi
	fi
	if [ -e "$_mb/WFHDock.bundle" ] && [ "$(sha256 "$_mb/WFHDock.bundle/Contents/MacOS/WFHDock" 2>/dev/null)" != "$WFHDOCK256" ]; then
		if acerdock "$1"; then MCNOTE="$MCNOTE; Dock plug-in changed for the one that keeps Launchpad"
		elif [ -e "$_mb/WFHDock.bundle" ]; then MCNOTE="$MCNOTE; the Dock plug-in that switches Launchpad off could not be taken out"
		else MCNOTE="$MCNOTE; Dock plug-in that switched Launchpad off taken out"; fi
	fi
	return 0
}
putkind() { # kind content-folder volume-prefix volume -> 0 when it went in; PUTNOTE is added to the GUI line
	PUTNOTE=""; _k=0; : > "$TMPD/it"
	case "$1" in
	component) items "$2" '*.component' > "$TMPD/it"
		while read -r _c; do   # Core Audio codecs and QuickTime components go to different folders (WFH Readme)
			case "$(basename "$_c")" in *FLAC*|*EAC3*|*E-AC3*|*Opus*|*A52*) _to="$3/Library/Audio/Plug-Ins/Components" ;; *) _to="$3/Library/QuickTime" ;; esac
			putone "$_c" "$_to" || { why "could not copy $(basename "$_c")"; return 1; }; _k=$((_k + 1))
		done < "$TMPD/it" ;;
	prefpane|workflow|action|mailbundle)
		case "$1" in prefpane) _pt='*.prefPane'; _to="$3/Library/PreferencePanes" ;; workflow) _pt='*.workflow'; _to="$3/Library/Services" ;;
		action) _pt='*.action'; _to="$3/Library/Automator" ;;
		mailbundle) _pt='*.mailbundle'; _to="$3/Library/Mail/Bundles" ;; esac
		items "$2" "$_pt" > "$TMPD/it"
		while read -r _c; do putone "$_c" "$_to" || { why "could not copy $(basename "$_c")"; return 1; }; _k=$((_k + 1)); done < "$TMPD/it"
		[ "$1" = workflow ] && [ "$4" = / ] && /System/Library/CoreServices/pbs -flush 2>/dev/null
		if [ "$1" = mailbundle ] && [ $_k -gt 0 ]; then   # what its Enable Mail Plugins.command does, without osascript
			defaults write "$3/Library/Preferences/com.apple.mail" EnableBundles -bool true 2>/dev/null
			chmod 644 "$3/Library/Preferences/com.apple.mail.plist" 2>/dev/null; PUTNOTE=" (quit and reopen Mail)"
		fi ;;
	mip) [ -d "$3/usr/share/mip" ] || { why "install MIP first: tick MIP too"; return 1; }
		items "$2" '*.bundle' > "$TMPD/it"; _dock=0
		mipclean "$3" "$4"
		while read -r _c; do
			case "$(basename "$_c")" in WFHDock.bundle) _dock=1; continue ;;   # owner rule: never the pack's own Dock plug-in
			*[Ss]croll[Bb]ar*.bundle) continue ;; esac   # noscroll30c
			putone "$_c" "$3/usr/share/mip/bundles" || { why "could not copy $(basename "$_c")"; return 1; }; _k=$((_k + 1))
		done < "$TMPD/it"
		if [ $_dock = 1 ]; then
			if acerdock "$3"; then _k=$((_k + 1)); else PUTNOTE="$DNOTE"; fi
		fi
		PUTNOTE="$PUTNOTE$MCNOTE; log out and back in to load them" ;;
	esac
	[ $_k -gt 0 ] || { why "nothing of that kind in the download"; return 1; }
	return 0
}
keepuninst() { # package id volume-prefix -> copies the disk image's uninstaller beside the system's other Extra Apps uninstallers
	case "$1" in */content/*) _cr="${1%%/content/*}/content" ;; *) return 0 ;; esac
	items "$_cr" '*ninstall*' > "$TMPD/un"
	[ -s "$TMPD/un" ] || return 0
	_ud="$3/Library/Application Support/Extra Apps/Uninstallers/$2"
	while read -r _c; do putone "$_c" "$_ud"; done < "$TMPD/un"
	UNNOTE=" (its uninstaller is in /Library/Application Support/Extra Apps/Uninstallers/$2)"
}
queuepkg() { # kind package-path volume -> copies it to the volume and installs it there at its next start-up
	# (installer(8) refuses many packages for a system that is not running: their checks read the running OS).
	# Everything is root:wheel and not group/world-writable; the start-up job lives inline in its root-owned plist,
	# refuses anything a non-admin could have replaced (symlinks, other owners, writable folders) and re-checks every
	# file against the hashes taken here, right after the download passed its catalog pins.
	[ $ISROOT = 1 ] || return 1
	_b="$3/Library/Application Support/Acer5920G"
	_q="$_b/ExtraApps/pending"; _d="$_q/$id"
	mkdir -p "$_q" || return 1
	for _x in "$3/Library/Application Support" "$_b" "$_b/ExtraApps" "$_q"; do
		[ -L "$_x" ] && return 1
		chown root:wheel "$_x" 2> /dev/null; chmod go-w "$_x"
	done
	chmod 755 "$_b/ExtraApps" "$_q"
	aside "$_d" || return 1; mkdir -m 755 "$_d" || return 1
	if [ "$1" = clt ]; then ditto "$(dirname "$2")" "$_d/pkg" || return 1; _it="pkg/$(basename "$2")"
	else ditto "$2" "$_d/$(basename "$2")" || return 1; _it=$(basename "$2"); fi
	echo "$_it" > "$_d/item"; echo "$NAME" > "$_d/name"
	( cd "$_d" && find . -type f ! -name item ! -name name ! -name SUMS | sort | while read -r _f; do
		echo "$(openssl sha1 < "$_f" | sed 's/.* //')  $_f"; done > SUMS ) || return 1
	chown -R root:wheel "$_d"; chmod -R go-w "$_d"
	_p="$3/Library/LaunchDaemons/org.acer5920g.extraapps-pending.plist"; mkdir -p "$3/Library/LaunchDaemons"
	cat > "$_p.new" << 'EOP'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key><string>org.acer5920g.extraapps-pending</string>
	<key>ProgramArguments</key><array><string>/bin/sh</string><string>-c</string><string>
# Extra Apps &amp; Tools: installs, once, the packages another system queued for this one
Q="/Library/Application Support/Acer5920G/ExtraApps/pending"
P=/Library/LaunchDaemons/org.acer5920g.extraapps-pending.plist
inlog() { # folder file -&gt; cd there; true only for a real folder of root's own holding no such file, or root's own plain one
	# 19d: /Library/Logs may be writable by admins, so the folder could be swapped. From inside it a swap changes nothing.
	umask 022; [ -d "$1" ] || mkdir -m 755 "$1" 2&gt;/dev/null
	cd "$1" 2&gt;/dev/null &amp;&amp; [ "$(/bin/pwd -P)" = "$1" ] || return 1
	[ "$(stat -f %d .)" = "$(stat -f %d /private/var)" ] || return 1   # 19e: not on a volume somebody mounted here or on Logs
	ls -lden . 2&gt;/dev/null | awk 'NR &gt; 1 || $3 != "0" || substr($1,6,1) == "w" || substr($1,9,1) == "w" || substr($1,11,1) == "+" { bad = 1 } END { exit (bad || NR &lt; 1) }' || return 1
	if [ -e "./$2" ] || [ -L "./$2" ]; then
		ls -lden "./$2" 2&gt;/dev/null | awk 'NR &gt; 1 || substr($1,1,1) != "-" || $2 != "1" || $3 != "0" || substr($1,6,1) == "w" || substr($1,9,1) == "w" || substr($1,11,1) == "+" { bad = 1 } END { exit (bad || NR &lt; 1) }' || return 1
	fi
	( : &gt;&gt; "./$2" ) 2&gt;/dev/null
}
exec 4&gt; /dev/null
for a in /Library/Logs/Acer5920G /private/var/log; do
	if inlog "$a" install-extra-apps.log; then exec 4&gt;&gt; ./install-extra-apps.log; break; fi
done
cd /; sleep 30
bad() { [ -n "$(find "$@" \( -type l -o ! -user 0 -o -perm -020 -o -perm -002 \) -print 2&gt; /dev/null | head -1)" ]; }
log() { echo "$(date): $*" &gt;&amp;4; }
# rootkeep1 (17 Dec 2026): installer packages must not leave / without Apple's root:admin drwxrwxr-t on 10.4-10.10
rk_mode() { /bin/ls -ldn / 2&gt;/dev/null | /usr/bin/awk '{ print $1 " " $3 " " $4 }'; }
installer() {
	rk_t=; rk_b=; rk_p=; for rk_a in "$@"; do [ "$rk_p" = -target ] &amp;&amp; rk_t=$rk_a; rk_p=$rk_a; done
	if [ "$rk_t" = / ] &amp;&amp; [ ! -L / ]; then case "$(/usr/bin/uname -r 2&gt;/dev/null)" in 8.*|9.*|1[0-4].*) rk_b=$(rk_mode) ;; esac; fi
	/usr/sbin/installer "$@"; rk_r=$?
	case "$rk_b" in "drwxrwxr-t 0 80"|"drwxrwxr-t@ 0 80")
		rk_n=$(rk_mode)
		case "$rk_n" in "drwxrwxr-t 0 80"|"drwxrwxr-t@ 0 80") ;; *)
			if [ ! -L / ] &amp;&amp; /usr/sbin/chown 0:80 / &amp;&amp; /bin/chmod 1775 /; then
				rk_l="/ set back to root:admin drwxrwxr-t after installer $* (it had become: $rk_n)"
				log "$rk_l"
				( inlog /Library/Logs/Acer5920G root-folder-repair.log &amp;&amp; echo "$rk_l" &gt;&gt; ./root-folder-repair.log ) 2&gt;/dev/null
			fi ;;
		esac ;;
	esac
	return $rk_r
}
for a in "/Library/Application Support" "/Library/Application Support/Acer5920G" "/Library/Application Support/Acer5920G/ExtraApps" "$Q"; do
	[ -d "$a" ] &amp;&amp; [ ! -L "$a" ] &amp;&amp; [ -z "$(find "$a" -prune \( ! -user 0 -o -perm -002 \) -print)" ] || { log "start-up installs refused: $a is not root-owned"; rm -f "$P"; exit 0; }
done
for d in "$Q"/*; do
	[ -f "$d/item" ] || continue
	n=$(cat "$d/tries" 2&gt;/dev/null); n=$(( ${n:-0} + 1 )); echo $n &gt; "$d/tries"
	i=$(cat "$d/item"); case "$i" in /*|*..*) log "refused $d: bad item"; rm -rf "$d"; continue ;; esac
	if bad "$d"; then log "refused $(cat "$d/name"): its files are not root-owned or are writable by others"; rm -rf "$d"; continue; fi
	ok=1; while read -r h f; do
		[ "$(openssl sha1 &lt; "$d/$f" | sed 's/.* //')" = "$h" ] || { ok=0; log "refused $(cat "$d/name"): $f changed since it was queued"; break; }
	done &lt; "$d/SUMS"
	[ -s "$d/SUMS" ] || ok=0
	if [ $ok = 0 ]; then rm -rf "$d"; continue; fi
	log "start-up install of $(cat "$d/name") (try $n)"
	if installer -pkg "$d/$i" -target / &lt; /dev/null &gt;&amp;4 2&gt;&amp;1 || [ $n -ge 3 ]; then rm -rf "$d"; fi
done
ls "$Q"/*/item &gt; /dev/null 2&gt;&amp;1 || rm -f "$P"
exit 0
</string></array>
	<key>RunAtLoad</key><true/>
	<key>LowPriorityIO</key><true/>
	<key>Nice</key><integer>10</integer>
</dict>
</plist>
EOP
	chown root:wheel "$_p.new"; chmod 644 "$_p.new"; mv -f "$_p.new" "$_p"
	rm -f "$_b/ExtraApps/run-pending.sh"; return 0
}
ROSYS="install it from that system: its system volume is read-only from here"
LSREG=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister

WFHC=""
# ---------- have29a: what is on a system already (owner, 24 Dec: installed apps start unticked, on every system found, and
# nothing goes in again on eight systems). Reads files only: no network, no root ----------
pver() { # Info.plist key -> its value (sed first: defaults takes too long for a whole list)
	_y=$(sed -n "/<key>$2<\/key>/{n;s/.*<string>\(.*\)<\/string>.*/\1/p;}" "$1" 2>/dev/null | head -1)
	[ -n "$_y" ] || _y=$(defaults read "${1%.plist}" "$2" 2>/dev/null); echo "$_y"
}
offers() { # ProductVersion [id] -> id|bundle|group|our version|the first plain version number|url of the first build, for each item with a build for it
	awk -F'|' -v v="$1" -v only="$2" '
		function cmp(a, b,   x, y, n, m, i, p, q) { n = split(a, x, "."); m = split(b, y, "."); if (m > n) n = m
			for (i = 1; i <= n; i++) { p = x[i] + 0; q = y[i] + 0; if (p != q) return p > q ? 1 : -1 } return 0 }
		only != "" && $2 != only { next }
		$1 == "N" { k[++c] = $2; b[$2] = $5; g[$2] = $3 }
		$1 == "I" && cmp($3, v) <= 0 && cmp($4, v) > 0 {
			if (!($2 in o)) { o[$2] = $5; u[$2] = $7 }
			if (!($2 in d) && $5 ~ /^[0-9]+\.[0-9]/) { d[$2] = $5; sub(/[^0-9.].*/, "", d[$2]) } }
		END { for (i = 1; i <= c; i++) if (k[i] in o) print k[i] "|" b[k[i]] "|" g[k[i]] "|" o[k[i]] "|" d[k[i]] "|" u[k[i]] }' "$CATALOG"
}
RECN="Library/Application Support/Acer5920G/ExtraApps/installed.txt"   # item|our version then|the version the system showed after it
newest() { # folder -> the date of its newest file (UTC)
	_t=$(find "$1" -type f ! -name .DS_Store -print0 2>/dev/null | xargs -0 stat -f %m 2>/dev/null | sort -n | tail -1)
	[ -n "$_t" ] && date -u -r "$_t" +%Y.%m.%d
}
have() { # id bundle volume-prefix applications-folder our-number -> the installed version, "installed" when it can't be read, "" when it isn't there
	_h=""
	case "$1" in
	dynasty) set -- "$1" "$2" "$3" "$4" "$5" "Momiji-Stable.app" "Momiji.app" "Firefox Dynasty.app" ;;   # momiji31a: the name it really has, or an installed one is offered again
	bbedit) set -- "$1" "$2" "$3" "$4" "$5" BBEdit.app TextWrangler.app ;;
	clt) [ -e "$3/Library/Developer/CommandLineTools/usr/bin/clang" ] || return 0
		_h=$(pver "$3/private/var/db/receipts/com.apple.pkg.CLTools_Executables.plist" PackageVersion | cut -d. -f1-2); echo "${_h:-installed}"; return ;;
	macports) [ -e "$3/opt/local/bin/port" ] || return 0
		_h=$(pver "$3/private/var/db/receipts/org.macports.MacPorts.plist" PackageVersion); echo "${_h:-installed}"; return ;;
	homebrew) [ -e "$3/opt/homebrew/bin/brew" ] || [ -e "$3/usr/local/bin/brew" ] && echo installed; return ;;
	node) [ -e "$3/usr/local/bin/node" ] || return 0
		_h=$(awk '$2 ~ /^NODE_(MAJOR|MINOR|PATCH)_VERSION$/ { s = s (s == "" ? "" : ".") $3 } END { print s }' "$3/usr/local/include/node/node_version.h" 2>/dev/null)
		echo "${_h:-installed}"; return ;;
	python) for _x in "$3"/Library/Frameworks/Python.framework/Versions/[23].*; do
			[ -e "$_x/bin" ] && _z=$(pver "$_x/Resources/Info.plist" CFBundleVersion) || continue
			[ -n "$_z" ] || _z=${_x##*/}
			{ [ -z "$_h" ] || vnewer "$_z" "$_h"; } && _h=$_z
		done; echo "$_h"; return ;;
	git) [ -e "$3/usr/local/git/bin/git" ] && echo installed; return ;;
	claude|googlemaps|slack|wolframalpha|openemu|citra) [ -n "$_aps" ] && [ -d "$_aps/$2" ] || return 0   # no version inside: the date of its newest file
		case "$(pver "$_aps/$2/Contents/Info.plist" CFBundleIdentifier)" in website.*|org.openemu.*|com.citra-emu.*) _h=$(newest "$_aps/$2") ;; esac
		echo "${_h:-installed}"; return ;;
	mousebuttons|chromiumdl) _x="$3/Library/PreferencePanes/MouseButtons.prefPane"; [ "$1" = mousebuttons ] || _x="$3/Library/PreferencePanes/Chromium Legacy Downloader.prefPane"
		[ -d "$_x" ] || return 0; _h=$(pver "$_x/Contents/Info.plist" CFBundleShortVersionString); echo "${_h:-installed}"; return ;;
	sdks) _k=0; for _x in "$3"/Library/Developer/SDKs/*.sdk; do [ -d "$_x" ] && _k=$((_k + 1)); done; [ $_k = 0 ] || echo "$_k SDKs"; return ;;
	*) case "$2" in *.app) set -- "$1" "$2" "$3" "$4" "$5" "$2" ;; *)
			[ ! -f "$3/$RECN" ] || [ -L "$3/$RECN" ] || grep "^$1|" "$3/$RECN" | tail -1 | cut -d'|' -f2; return ;; esac ;;
	esac
	shift 5   # an app: the first of its names that is there
	for _x in "$@"; do
		[ -n "$_aps" ] && [ -d "$_aps/$_x" ] || continue
		_h=$(pver "$_aps/$_x/Contents/Info.plist" CFBundleShortVersionString); [ -n "$_h" ] || _h=$(pver "$_aps/$_x/Contents/Info.plist" CFBundleVersion)
		echo "${_h:-installed}"; return
	done
}
state() { # one line of offers, volume, applications folder, the volume's WFH lines -> "state|installed|ours"; state = missing current older queued
	IFS='|' read -r _i _b _g _o _d _u <<EOF
$1
EOF
	_vp=$2; [ "$_vp" = / ] && _vp=""; _aps=$3
	_q=$_o; case "$_o" in [0-9]*) ;; *) _o=${_d:-$_o} ;; esac   # "current" or "latest": show the newest version we know
	[ -f "$_vp/Library/Application Support/Acer5920G/ExtraApps/pending/$_i/item" ] && { echo "queued||$_o"; return; }
	_w=$(echo "$4" | grep "^WFH:item=$_i|" | head -1)
	if [ -n "$_w" ]; then
		_h=$(echo "$_w" | cut -d'|' -f4); [ "$_h" = "?" ] && _h=""
		case "$(echo "$_w" | cut -d'|' -f3)" in missing|hold) echo "missing||$_o" ;; update|broken) echo "older|${_h:-installed}|$_o" ;; *) echo "current|${_h:-installed}|$_o" ;; esac; return
	fi
	_h=$(have "$_i" "$_b" "$_vp" "$_aps" "$_d"); [ -n "$_h" ] || { echo "missing||$_o"; return; }
	case "$_u" in bundled|engine:*) # ours: the build number tells more than the version, and the engine must be the right one for that system
		_s=$(oursrc "$_b"); _a="$_aps/$_b"
		if [ -d "$_s" ]; then
			_h=$(pver "$_a/Contents/Info.plist" CFBundleVersion); _o=$(pver "$_s/Contents/Info.plist" CFBundleVersion); _st=current
			vnewer "$_o" "$_h" && _st=older
			case "$_i|$_h|$_o|$_vv" in *"|10."[4-8]|*"|10."[4-8].*|"vacuumtube|2.1.3.14|"*"|10.9"|"vacuumtube|2.1.3.14|"*"|10.9."*|"vacuumtube|2.1.3.14|"*"|10.11"|"vacuumtube|2.1.3.14|"*"|10.11."*) ;; "vacuumtube|2.1.3.14|2.1.3.17|"*|"vacuumtube|2.1.3.16|2.1.3.17|"*) _st=current ;; esac   # .16 changes 10.9 and 10.11 only, .17 (its curl) 10.4 - 10.8 only
			case "$_u" in engine:*) [ -f "$HERE/VacuumTube-Engine/${_u#engine:}" ] && case "$_vv|$(cat "$_a/Contents/Resources/Engine/systems" 2>/dev/null)" in 10.5*"|9 9 "*|10.[678]*"|10 12 "*) ;; *) _st=older ;; esac ;;
			*) [ ! -d "$_a/Contents/Frameworks" ] && { [ -f "$_a/Contents/Resources/Frameworks.tgz" ] || [ -n "$(fwpack "$_b")" ]; } && case "$_vv" in 10.9|10.9.*) _st=older ;; esac ;; esac
			echo "$_st|${_h:-installed}|$_o"; return
		fi ;;
	esac
	case "$_i" in sdks) _d=$(grep -c '^H|.*\.sdk\.tar' "$CATALOG"); [ "${_h% SDKs}" -ge "$_d" ] && echo "current|$_h|$_o" || echo "older|$_h|$_d SDKs"; return ;; esac
	# put in by this script, and unchanged since: current until the catalog has another version
	[ -f "$_vp/$RECN" ] && [ ! -L "$_vp/$RECN" ] && grep -qxF "$_i|$_q|$_h" "$_vp/$RECN" && { echo "current|$_h|$_o"; return; }
	_rv=""; [ -f "$_vp/$RECN" ] && [ ! -L "$_vp/$RECN" ] && _rv=$(awk -F'|' -v i="$_i" -v h="$_h" '$1 == i && $3 == h { print $2 }' "$_vp/$RECN" | tail -1)
	case "$_rv" in [0-9]*) if [ -n "$(liveof "$_i")" ]; then   # wfhlive32a: we put it in and it is unchanged: that version counts, whatever the app itself says
		if older "$_rv" "$_q"; then echo "older|$_h|$_o"; else echo "current|$_h|$_o"; fi; return; fi ;; esac
	_n=$(echo "$_h" | sed 's/[^0-9.].*//')
	if [ -n "$_n" ] && [ -n "$_d" ] && vnewer "$_d" "$_n"; then echo "older|$_h|$_o"; else echo "current|$_h|$_o"; fi
}
recd() { # after an install: remember it on that system (id, vol, ver and apps are the loop's)
	_c=$CATPIN; case ",$okflags" in *,live=*) _c=$CATALOG ;; esac
	_o1=$(CATALOG=$_c; offers "$ver" "$id"); [ -n "$_o1" ] || return 0
	_vp=$vol; [ "$_vp" = / ] && _vp=""; _aps=$apps; _r="$_vp/Library/Application Support"
	[ -d "$_r" ] && [ ! -L "$_r" ] && securepath "$_r/Acer5920G" "$_r/Acer5920G/ExtraApps" || return 0
	_o=$(echo "$_o1" | cut -d'|' -f4)
	_h=$(have "$id" "$(echo "$_o1" | cut -d'|' -f2)" "$_vp" "$apps" "")
	{ [ -f "$_vp/$RECN" ] && [ ! -L "$_vp/$RECN" ] && grep -v "^$id|" "$_vp/$RECN"; echo "$id|$_o|${_h:-$_o}"; } > "$_r/Acer5920G/ExtraApps/.installed.$$" &&
		chmod 644 "$_r/Acer5920G/ExtraApps/.installed.$$" && mv -f "$_r/Acer5920G/ExtraApps/.installed.$$" "$_vp/$RECN"
	return 0
}
wfhall() { # volume, version -> the check's lines for the whole system (10.6 - 10.9), "" where it isn't here
	[ -n "$WFHC" ] || return 0; case "$2" in 10.[6789]|10.[6789].*) ;; *) return 0 ;; esac
	/bin/bash "$WFHC/wfh-check.sh" --root "$1" --no-hold 2>/dev/null < /dev/null | grep '^WFH:item='
}

# ---------- wfhlive32a: what Wowfunhappy published after this catalog was made (owner, 30 Dec
#). The L lines say where it shows. A newer build becomes an I line before the recorded one, in a
# private copy of the catalog, so everything below treats it like any other. What vouches for it: HTTPS with checked certificates to
# mavericksforever.com or GitHub, and on GitHub the SHA-256 it publishes. No answer: the recorded builds, as before ----------
CATPIN=$CATALOG; HTTPSL="-L --proto =https --proto-redir =https"
older() { # a b -> 0 when a is older than b; every run of digits counts (as in wfh-check.sh)
	awk -v a="$1" -v b="$2" 'BEGIN { gsub(/[^0-9]+/, " ", a); gsub(/[^0-9]+/, " ", b); n = split(a, x, " "); m = split(b, y, " ")
		k = n > m ? n : m; for (i = 1; i <= k; i++) { p = x[i] + 0; q = y[i] + 0; if (p < q) exit 0; if (p > q) exit 1 } exit 1 }'
}
liveof() { [ -s "$TMPD/live" ] && grep "^I|$1|" "$TMPD/live" | head -1; }   # id -> its newer line
links() { # page -> each link on it and the "Last Updated" date that follows it: link|2026.12.20
	tr '\n\t\r' '   ' < "$1" | awk 'BEGIN { RS = "<"; m = "JanFebMarAprMayJunJulAugSepOctNovDec" }
		function out() { if (u != "") print u "|" d; u = d = "" }
		/^a / { i = index($0, "href=\""); if (i) { out(); u = substr($0, i + 6); sub(/".*/, "", u) } }
		u != "" && d == "" && /[Ll]ast [Uu]pdated/ { t = $0; sub(/.*[Ll]ast [Uu]pdated */, "", t); split(t, a, /[ ,.]+/); k = index(m, substr(a[1], 1, 3))
			if (k % 3 == 1 && a[2] ~ /^[0-9]+$/ && a[3] ~ /^20[0-9][0-9]/) d = sprintf("%s.%02d.%02d", substr(a[3], 1, 4), (k + 2) / 3, a[2]) }
		END { out() }'
}
livelines() { # -> the newer builds, as I lines
	_b=https://mavericksforever.com
	while IFS='|' read -r _lv _lo _la; do offers "$_lo"; done < "$TMPD/targets" | cut -d'|' -f1 | sort -u > "$TMPD/lfit"
	awk -F'|' -v o="$ONLY" -v m="$MODE" 'NR == FNR { f[$1] = 1; next } $1 == "L" && ($2 in f) && (m != "run" || index(o, "," $2 ","))' "$TMPD/lfit" "$CATPIN" > "$TMPD/lwant"
	[ -s "$TMPD/lwant" ] || return 0
	_md=0; _gd=0   # a site that doesn't answer isn't asked again: the list must not wait for it
	for _pg in home library; do
		: > "$TMPD/l.$_pg"; grep -q "^L|[^|]*|$_pg|" "$TMPD/lwant" && [ $_md = 0 ] || continue
		_u="$_b/"; [ $_pg = home ] || _u="$_b/app-library"
		curl -q -sf $HTTPSL --connect-timeout 10 -m 25 --max-filesize 5000000 -o "$TMPD/page" "$_u" 2>/dev/null; _rc=$?
		if [ $_rc = 0 ]; then links "$TMPD/page" > "$TMPD/l.$_pg"; continue; fi
		logw "no answer from $_u (curl $_rc): newer versions there are not known"; [ $_rc = 22 ] || _md=1   # 22: the site is there, the page isn't
	done
	while IFS='|' read -r _t _i _pg _re _tag; do   # -> id|address|date|sha256|recorded tag
		case "$_pg" in
		gh) [ $_gd = 0 ] || continue
			_ga=$(ghassets "$_re" < /dev/null); _rc=$?   # 22: GitHub is there, that project's page isn't
			[ $_rc = 0 ] || { logw "$_i: no answer from GitHub (curl $_rc)"; [ $_rc = 22 ] || _gd=1; continue; }
			IFS='|' read -r _n _d _u <<EOF
$(echo "$_ga" | grep -v '^@@REACHED$' | head -1)
EOF
			[ -z "$_u" ] || echo "$_i|$_u||$_d|" ;;
		-) echo "$_i|$_re|||$_tag" ;;
		*) _l=$(grep -E "^($_re)[|]" "$TMPD/l.$_pg" | head -1)
			[ -n "$_l" ] || { [ ! -s "$TMPD/l.$_pg" ] || logw "$_i: its link is not on mavericksforever.com any more"; continue; }
			_u=${_l%%|*}; case "$_u" in https://*) ;; *) _u="$_b/$_u" ;; esac
			echo "$_i|$_u|${_l#*|}||$_tag" ;;
		esac
	done < "$TMPD/lwant" | grep -E '^[a-z0-9]+[|]https://(mavericksforever\.com|github\.com/Wowfunhappy)/[A-Za-z0-9._%/~+-]+[|]' | grep -v '[.][.]' > "$TMPD/lup"
	_u=$(grep -F "|$_b/" "$TMPD/lup" | cut -d'|' -f2 | sort -u)   # one connection for all of them
	: > "$TMPD/letag"; [ -z "$_u" ] || [ $_md = 1 ] || curl -q -sI --proto =https --connect-timeout 10 -m 40 -w '=>%{url_effective}\n' $_u 2>/dev/null | tr -d '\r"' | awk '
		/^HTTP/ { ok = ($2 == 200); t = "" } tolower($1) == "etag:" { t = $2; sub(/^W\//, "", t) }
		/^=>/ { if (ok && t != "") print substr($0, 3) "|" t; ok = 0; t = "" }' > "$TMPD/letag"
	while IFS='|' read -r _i _u _d _s _tag; do
		_p=$(grep "^I|$_i|" "$CATPIN" | grep -e mavericksforever.com/ -e Wowfunhappy/ | head -1); [ -n "$_p" ] || continue
		IFS='|' read -r _t _t _lo _hi _pv _pf _pu _pz _t _t _pk _pt _pfl <<EOF
$_p
EOF
		_n=$(echo "${_u##*/}" | sed 's/%20/ /g'); case "$_n" in *%*) continue ;; esac
		case "$_u" in
		"$_b"/*)
			_et=$(grep -F "$_u|" "$TMPD/letag" | head -1 | cut -d'|' -f2); [ -n "$_et" ] || continue
			[ "$_et" != "$_tag" ] || continue
			_fv=$(echo "$_n" | sed -n 's/.* \([0-9][0-9.p]*\)[.][a-z]*$/\1/p')
			if [ -n "$_fv" ] && older "$_pv" "$_fv"; then _nv=$_fv
			elif case "$_pv" in 20[0-9][0-9].*) true ;; *) false ;; esac && [ -n "$_d" ] && older "$_pv" "$_d"; then _nv=$_d
			else _nv="$(echo "$_pv" | sed 's/^\([0-9][0-9.p]*\).*/\1/').$(echo "${_d:-1}" | tr -d .)"; fi ;;   # the same number: the date it came out makes it newer
		*) _nv=$(echo "$_u" | cut -d/ -f8); older "$_pv" "$_nv" || continue
			_r="$(echo "$_u" | cut -d/ -f4-5)@$_nv"
			[ -n "$_s" ] || _s=$(ghassets "$_r~^$(echo "$_n" | sed 's/[.]/\\./g')\$" < /dev/null | grep -v '^@@REACHED$' | head -1 | cut -d'|' -f2)
			[ ${#_s} = 64 ] || { logw "$_i $_nv is out, but GitHub gave no checksum for it: left alone"; continue; } ;;
		esac
		[ "${_n##*.}" = "${_pf##*.}" ] || { logw "$_i $_nv is out in another format (${_n##*.}): that needs a new list"; continue; }
		case "$_pk" in gh) case "$_n" in *.pkg) _pk=pkg ;; *.dmg) _pk=dmg ;; *.zip) _pk=zip ;; *) continue ;; esac ;; esac
		echo "I|$_i|$_lo|$_hi|$_nv|$_n|$_u|||$_s|$_pk|$_pt|${_pfl:+$_pfl,}live=$_pz"
	done < "$TMPD/lup"
}
if [ $NOLIVE = 0 ] && [ -n "$CURLL" ] && grep -q '^L|' "$CATPIN" && ! offline; then
	livelines > "$TMPD/live"
	if [ -s "$TMPD/live" ]; then
		awk -F'|' 'NR == FNR { l[$2] = $0; next } $1 == "I" && ($2 in l) { print l[$2]; delete l[$2] } { print }' "$TMPD/live" "$CATPIN" > "$TMPD/catalog.live" && CATALOG="$TMPD/catalog.live"
		while IFS='|' read -r _t _i _lo _hi _nv _n _u _rest; do logw "newer than this list: $_i $_nv ($_u)"; done < "$TMPD/live"
	fi
fi
if [ "$MODE" = live ]; then   # for Legacy Software Update
	[ ! -s "$TMPD/live" ] || cat "$TMPD/live"
	while IFS='|' read -r vol ver apps; do
		_vv=$ver; _all=""
		for id in $(grep '^L|' "$CATPIN" | cut -d'|' -f2); do
			_o1=$(offers "$ver" "$id"); [ -z "$_o1" ] || echo "S|$id|$(state "$_o1" "$vol" "$apps" "$_all" < /dev/null)"
		done
	done < "$TMPD/targets"
	exit 0
fi

# ---------- list ----------
if [ "$MODE" = list ]; then
	_g=""
	for id in $(cat "$TMPD/ids"); do
		g=$(nf $id 3); [ "$g" != "$_g" ] && { gui "GROUP $g|$(gtitle $g)"; _g=$g; }
		p=$(cands $id "$NOW" | head -1); ver=$(echo "$p" | cut -d'|' -f1); u=$(echo "$p" | cut -d'|' -f3)
		src=download; case "$u" in bundled|engine:*) src=bundled ;; esac
		gui "ITEM $id|$(nf $id 4)|${ver:-none}|$src|$(nf $id 7)|$g|$(nf $id 6)"
		[ "$GUI" = 1 ] || say "$(nf $id 4): ${ver:-not available for this system} ($src)"
	done
	while IFS='|' read vol ver apps; do
		st=ok; [ -z "$apps" ] && st="Applications folder not found"
		[ -n "$apps" ] && [ ! -w "$apps" ] && [ $ISROOT = 0 ] && st="needs an administrator"
		gui "TARGET $vol|$ver|$apps|$st"
		[ "$GUI" = 1 ] || say "  system $ver on $vol -> ${apps:-?} ($st)"
	done < "$TMPD/targets"
	while IFS='|' read vol ver apps; do   # have29a: STATE id|volume|missing, current, older or queued|installed version|our version
		_vv=$ver; _all=$(wfhall "$vol" "$ver"); offers "$ver" > "$TMPD/offers"
		while read -r line; do
			x=$(state "$line" "$vol" "$apps" "$_all" < /dev/null); gui "STATE ${line%%|*}|$vol|$(echo "$x" | awk -F'|' '{ print $1 "|" ($2 == "installed" ? "" : substr($2, 1, 40)) "|" substr($3, 1, 40) }')"   # no number to be read: empty
			[ "$GUI" = 1 ] || case "$x" in missing*) ;; *) say "  $vol: $(nf "${line%%|*}" 4) $(echo "$x" | awk -F'|' '{ print ($1 == "older") ? $2 " installed, " $3 " is newer" : ($1 == "queued") ? "installs itself the next time that system starts up" : $2 " installed" }')" ;; esac
		done < "$TMPD/offers"
	done < "$TMPD/targets"
	gui "DONE -"; exit 0
fi

# ---------- pin report: every unpinned build that fits some system, fetched and measured (for the catalog) ----------
if [ "$MODE" = pin ]; then
	CACHE="$TMPD/pin"; mkdir -p "$CACHE"
	grep '^I|' "$CATALOG" | while IFS='|' read _t id lo hi ver file url size s1 s256 kind team flags; do
		[ -n "$s1$s256" ] && continue
		case "$url" in bundled|engine:*|clt:*) continue ;; esac
		[ "$kind" = sdks ] && continue
		TVER=$lo; : > "$TMPD/why"; : > "$TMPD/ghurl"; r=$(fetchbuild "$ver|$file|$url|$size|$s1|$s256|$kind|$team|$flags" < /dev/null)
		if [ -z "$r" ]; then WHY=$(cat "$TMPD/why"); say "PIN $id|$lo|$hi|FAILED|$WHY"; continue; fi
		p=${r#*|}; f=$(ls -t "$CACHE" | grep -v '\.part$' | head -1)
		mn=$(defaults read "$p/Contents/Info" LSMinimumSystemVersion 2>/dev/null)
		say "PIN $id|$lo|$hi|$f|$(fsize "$CACHE/$f")|$(sha1 "$CACHE/$f")|$(sha256 "$CACHE/$f")|min ${mn:-?}|$(lipo -info "$p/Contents/MacOS/"* 2>/dev/null | sed 's/.*: //' | head -1)|$(cat "$TMPD/ghurl")"
	done
	exit 0
fi

[ $ISROOT = 1 ] || die "Install needs an administrator: run it with sudo, or from the EFI installer app."
[ ! -L "/Library/Application Support" ] && [ -d "/Library/Application Support" ] || die "/Library/Application Support is not a real folder."
securepath "/Library/Application Support/Acer5920G" "/Library/Application Support/Acer5920G/ExtraApps" "$CACHE" || die "Could not make a safe download folder ($CACHE)."
_oc=/Library/Caches/Acer5920G   # the old, unsafe cache: moved to replaced/ (never deleted), only when root owns both levels
if [ -d "$_oc/ExtraApps" ] && [ ! -L "$_oc" ] && [ ! -L "$_oc/ExtraApps" ] && [ -z "$(find "$_oc" "$_oc/ExtraApps" -prune ! -user 0 -print)" ]; then
	aside "$_oc/ExtraApps" || logw "old cache left in place: $_oc/ExtraApps"
elif [ -e "$_oc/ExtraApps" ] || [ -L "$_oc/ExtraApps" ]; then
	logw "old cache left in place (a link, or not owned by root): $_oc/ExtraApps"
fi
logw "---- install-extra-apps $VERSION on $OSV ($ARCH), items $ONLY, targets $TARGETS"

TOTAL=0; for id in $(cat "$TMPD/ids"); do echo "$ONLY" | grep -q ",$id," && TOTAL=$((TOTAL + 1)); done
[ $TOTAL -gt 0 ] || die "No known item was asked for."
n=0; fails=0
while IFS='|' read vol ver apps; do V=$vol; [ "$vol" = / ] && V=""; safpages "$V" "$ver" < /dev/null; momigfx "$apps" < /dev/null; done < "$TMPD/targets"
for id in $(cat "$TMPD/ids"); do
	echo "$ONLY" | grep -q ",$id," || continue
	n=$((n + 1)); CURID=$id; NAME=$(nf $id 4)
	gui "STEP $n/$TOTAL $NAME"; say "${B}$NAME${N}"
	: > "$TMPD/done.$id"
	while IFS='|' read vol ver apps; do
		TVER=$ver; okv=""; why "no build runs on $ver"; got=""
		_vv=$ver; _o1=$(offers "$ver" "$id")   # have29a: already there and not older: nothing is loaded or copied for this system
		case "$AGAIN" in *",$id,"*) ;; *) if [ -n "$_o1" ]; then
			x=$(state "$_o1" "$vol" "$apps" "$(wfhall "$vol" "$ver")" < /dev/null)
			case "$x" in
			current*) x=$(echo "$x" | cut -d'|' -f2); [ "$x" = installed ] && x="" || x=" ($x)"
				gui "SKIPPED $id|$vol|already installed$x"; say "  $vol ($ver): already installed$x"; continue ;;
			queued*) gui "SKIPPED $id|$vol|installs itself the next time $(basename "$vol") starts up"; say "  $vol ($ver): installs itself the next time that system starts up"; continue ;;
			esac
		fi ;; esac
		cands $id "$ver" > "$TMPD/c.$id"
		while read -r line; do
			flags=$(echo "$line" | cut -d'|' -f9)
			case ",$flags," in *,boot,*) [ "$vol" = / ] || { why "only on the system that is running"; continue; } ;; esac
			case "$id" in claude|googlemaps|slack|wolframalpha)
				_wv=$(pver "${vol%/}/System/Library/Frameworks/WebKit.framework/Versions/A/Resources/Info.plist" CFBundleVersion)
				if [ -z "$_wv" ] || vnewer 9625.2.8 "$_wv"; then why "waits for Aqua WebKit: add that first, then add this again"; break; fi ;; esac
			key=$(echo "$line" | cut -d'|' -f1-3)
			case "$line#$ver" in *"|clt:"*) key="$key|$ver" ;; *"|bundled|"*"#10.9"|*"|bundled|"*"#10.9."*) key="$key|10.9" ;; esac   # logs1222: one catalog line, another package for each system
			r=$(grep -F "$key#" "$TMPD/done.$id" | head -1 | cut -d'#' -f2)
			if [ -z "$r" ]; then : > "$TMPD/why"; r=$(fetchbuild "$line" < /dev/null) && [ -n "$r" ] && echo "$key#$r" >> "$TMPD/done.$id"; fi
			if [ -z "$r" ]; then
				_w=$(cat "$TMPD/why" 2>/dev/null)
				case "$line|$_w" in *"|engine:"*"|not enough free space"*) WHY=$_w; break ;; esac   # vtfull37: the small app shows only a white page there
				case ",$flags" in *,live=*)   # the recorded build is next: only when it is missing here, or newer than what is in
					case "$(CATALOG=$CATPIN; _o1=$(offers "$ver" "$id"); [ -z "$_o1" ] || state "$_o1" "$vol" "$apps" "" < /dev/null)" in current*)
						WHY="the newer version could not be loaded, so the one that is in stays (${_w:-download or check failed})"; break ;; esac ;; esac
				case "$_w" in "download or check failed"|*"could not be downloaded"*|"could not reach GitHub"*|*"checksum could not be read")
					offline && _w="no internet connection. Connect, then run this again" ;; esac
				case "$_w" in "the latest release is not pinned"*) case "$WHY" in "no build runs"*) WHY=$_w ;; esac ;; *) WHY=${_w:-download or check failed} ;; esac
				continue
			fi
			t=${r%%|*}; p=${r#*|}
			if [ "$t" = app ]; then
				need=$(defaults read "$p/Contents/Info" LSMinimumSystemVersion 2>/dev/null)
				if [ -n "$need" ] && vnewer "$need" "$ver"; then why "needs $need"; continue; fi
			fi
			if [ "$id" = aquatransport ] && grep -q Tls12Callouts "$vol/System/Library/Frameworks/Security.framework/Versions/A/Security" 2>/dev/null; then
				why "already in: modern secure connections are switched on in the pane"; continue   # systls31a: the two never go together
			fi
			if [ "$id" = aquatransport ] && ls "$vol/Library/LaunchDaemons/"*AquaProxy* > /dev/null 2>&1; then
				why "remove the older Aqua Proxy first (its own uninstaller), then add AquaTransport"; continue
			fi
			got="$t|$p"; okv=$(echo "$line" | cut -d'|' -f1); okflags=$flags; break
		done < "$TMPD/c.$id"
		if [ -z "$got" ]; then
			case "$WHY" in "no build runs"*|"already in: "*|"needs [0-9]"*|"only on the system"*|"install it from"*|"Apple has no"*|"remove the older"*|"the latest release is not pinned"*) gui "SKIPPED $id|$vol|$WHY"; say "  skipped on $vol ($ver): $WHY" ;;
			*) gui "FAILED $id|$vol|$WHY"; say "  ${R}failed${N} on $vol ($ver): $WHY"; fails=$((fails + 1)) ;; esac
			continue
		fi
		t=${got%%|*}; p=${got#*|}
		case "$t" in
		app)
			if [ -z "$apps" ]; then gui "SKIPPED $id|$vol|its Applications folder was not found"; continue; fi
			an=$(nf $id 5); case "$an" in *.app) ;; *) an=$(basename "$p") ;; esac   # the catalog's name (QuickTime mod keeps Apple's player)
			WHY=""
			if fwroom "$p" "$apps" && place "$p" "$apps" "$an"; then
				[ "$id" != dynasty ] || momigfx "$apps"
				# a full build's frameworks travel packed (zips hold no symlinks): unpack them where the app now lives
				# only 10.9 runs them (10.10+ use the system's WebKit), so other systems keep the signed, packed copy
				# an app that is already in but still packed (the unpacking failed earlier) is repaired here too
				case "$ver" in 10.9|10.9.*) unpackfw "$apps/$an" || {
					gui "FAILED $id|$vol|the app is in, but its web engine could not be unpacked. Run this again"
					say "  ${R}failed${N} $an -> $apps: its web engine could not be unpacked"; fails=$((fails + 1)); continue; } ;; esac
				v=$(defaults read "$apps/$an/Contents/Info" CFBundleShortVersionString 2>/dev/null)
				SGNOTE=""   # logs1222i
				[ -n "$PLACED" ] && [ -e "$(dirname "$p")/.stripped" ] && [ "$(darwin_of "$ver")" -ge 13 ] && SGNOTE=" (copied without part of its signature; for the complete copy, delete it and run this again from 10.9 or later)"
				recd; gui "INSTALLED $id|$vol|${v:-$okv}$SGNOTE"; say "  ${G}ok${N} $an ${v:-$okv} -> $apps$SGNOTE"
				dropold "$an" "$apps" "$vol"
				[ "$vol" = / ] && [ -x "$LSREG" ] && "$LSREG" -f "$apps/$an" 2>/dev/null
			else WHY=${WHY:-could not copy into $apps}; gui "FAILED $id|$vol|$WHY"; say "  ${R}failed${N} $NAME on $vol: $WHY"; fails=$((fails + 1)); fi ;;
		pkg|clt)
			tg=$(pkgtarget "$vol" "$ver")
			if [ -z "$tg" ]; then gui "SKIPPED $id|$vol|$ROSYS"; say "  skipped on $vol ($ver): $ROSYS"; continue; fi
			if ! room "$tg" $(($(ksize "$p") * 3)) "$(dname "$vol")"; then
				gui "FAILED $id|$vol|$WHY"; say "  ${R}failed${N} $NAME on $vol: $WHY"; fails=$((fails + 1)); continue; fi
			# sl24a: a package's own scripts work on the running system (24 Dec: pip missing on Leopard, npm deleted here), so
			# another system gets it at its own next start. Mavericks Forever's (sys) keep to the volume they are given
			_now=1; case "$tg,$okflags," in /,*|*,sys,*) ;; *) _now=0 ;; esac
			if [ $_now = 1 ] && installer -pkg "$p" -target "$tg" < /dev/null >&4 2>&1; then
				[ "$id" = aquawebkit ] && safpages "$V" "$ver"
				UNNOTE=""; case ",$okflags," in *,sys,*) V=$tg; [ "$tg" = / ] && V=""; keepuninst "$p" "$id" "$V" ;; esac
				if [ "$id" = mip ]; then V=$tg; [ "$tg" = / ] && V=""; mipclean "$V" "$tg"; [ -z "$MCNOTE" ] || UNNOTE="$UNNOTE$MCNOTE; log out and back in"; fi
				recd; gui "INSTALLED $id|$vol|$okv$UNNOTE"; say "  ${G}ok${N} $NAME $okv -> $vol$UNNOTE"
			elif [ "$tg" != / ] && queuepkg "$t" "$p" "$vol"; then
				dropqueued; [ "$id" != mip ] || mipclean "$vol" "$vol"
				gui "SKIPPED $id|$vol|installs itself the next time $(basename "$vol") starts up"
				say "  $NAME on $vol: installs itself the next time that system starts up (its installer only runs on its own system)"
			else
				WHY="the installer refused it (see the log)"; [ $_now = 1 ] || WHY="could not be prepared there (is that disk full?)"
				gui "FAILED $id|$vol|$WHY"; say "  ${R}failed${N} $NAME on $vol: $WHY"; fails=$((fails + 1))
			fi ;;
		component|prefpane|workflow|action|mailbundle|mip)
			V=$vol; [ "$vol" = / ] && V=""
			if putkind "$t" "$p" "$V" "$vol"; then
				recd; gui "INSTALLED $id|$vol|$okv$PUTNOTE"; say "  ${G}ok${N} $NAME $okv -> $vol$PUTNOTE"
			else
				WHY=$(cat "$TMPD/why" 2>/dev/null)
				case "$WHY" in "install MIP first"*) gui "SKIPPED $id|$vol|$WHY"; say "  skipped on $vol ($ver): $WHY" ;;
				*) gui "FAILED $id|$vol|$WHY"; say "  ${R}failed${N} on $vol ($ver): $WHY"; fails=$((fails + 1)) ;; esac
			fi ;;
		sdks)
			tg=$(pkgtarget "$vol" "$ver"); [ -z "$tg" ] && { gui "SKIPPED $id|$vol|$ROSYS"; continue; }
			sd="$tg/Library/Developer/SDKs"; [ "$tg" = / ] && sd=/Library/Developer/SDKs
			mkdir -p "$sd"; k=0; WHY=""
			for a in "$p"/*.tar.*; do
				s=$(basename "$a" | sed 's/\.tar\..*//'); [ -d "$sd/$s" ] && { k=$((k + 1)); continue; }
				room "$sd" 800000 "$(dname "$vol")" || break   # the largest SDK is smaller than that
				# a half unpacked one is removed, or the next run would take it for a complete one
				if (cd "$sd" && untar "$a") >&4 2>&1; then k=$((k + 1)); else rm -rf "$sd/$s"; WHY="$s could not be unpacked (is that disk full? All of them need about 5 GB)"; break; fi
			done
			chown -R root:admin "$sd" 2>/dev/null; chmod -R go-w "$sd"
			if [ -n "$WHY" ]; then gui "FAILED $id|$vol|$WHY"; say "  ${R}failed${N} $NAME on $vol: $WHY"; fails=$((fails + 1)); continue; fi
			recd; gui "INSTALLED $id|$vol|$k SDKs"; say "  ${G}ok${N} $k SDKs -> $sd" ;;
		esac
	done < "$TMPD/targets"
done
gui "DONE $LOG"
[ $fails = 0 ] || say "$fails install(s) failed: see $LOG"
exit 0
