# netfetch.sh - modern HTTPS (TLS 1.2 / 1.3) with current root certificates for every script, Mac OS X 10.4 to macOS 26.
# Sourced, never run:   . "/path/to/net/netfetch.sh" && nf_init "/path/to/net"
#
# Why: 10.4-10.8 curl/OpenSSL cannot speak TLS 1.2 (most servers refuse them now); 10.9-10.14 can, but their keychains
# and /etc/ssl stores miss newer roots (Let's Encrypt ISRG, Sectigo R46, ...); 10.4/10.5 OpenSSL 0.9.7 has no SHA-256
# and no shasum. This folder brings curl 8.24.0 + mbedTLS 3.6.7 and a digest tool built for i386 (10.4-10.14) and
# x86_64 (10.15+), the Mozilla root store (+ Apple's public roots) as cacert.pem, and bin/curl, bin/shasum,
# bin/openssl wrappers. nf_init puts bin/ first on PATH, so every existing "curl ...", "shasum -a 256 ..." and
# "openssl dgst -sha256 ..." in the script (and in what it starts) gets the modern tools with no other change.
# Nothing is written outside this folder; system curl, keychains and /etc/ssl are never touched. Where the bundled
# binaries cannot run (Apple silicon without Rosetta), the wrappers fall back to the system tools.
#
# After nf_init: NETFETCH_DIR (this folder), NF_CURL (the curl that wrappers run), NF_HASH (nfhash binary or empty),
# NF_TLS=1 when HTTPS with TLS 1.2+ and current roots is available, else 0. nf_init returns 1 when no usable folder.
# Works in Tiger's bash 2.05b and every later /bin/sh.

nf_init() {
	_nfd=
	for _nfc in "$NETFETCH_DIR" "$@" "/Library/Application Support/Acer5920G/net"; do
		[ -n "$_nfc" ] && [ -f "$_nfc/cacert.pem" ] && [ -f "$_nfc/bin/curl" ] && { _nfd=$_nfc; break; }
	done
	[ -n "$_nfd" ] || { NF_TLS=0; export NF_TLS; return 1; }
	_nfd=$(cd "$_nfd" 2>/dev/null && pwd) || return 1
	NETFETCH_DIR=$_nfd; export NETFETCH_DIR
	# a copy from a downloaded zip: quarantine off and modes back (10.15+ Gatekeeper; zips copied by some tools lose +x)
	if [ -w "$_nfd" ]; then
		command -v xattr >/dev/null 2>&1 && xattr -d -r com.apple.quarantine "$_nfd" >/dev/null 2>&1
		chmod 755 "$_nfd"/bin/* "$_nfd"/curl-* "$_nfd"/nfhash-* 2>/dev/null || :
	else
		# read-only (the mounted disk image): quarantine cannot be taken off, and 10.15+ blocks the bundled programs with an
		# alert each. The system curl and shasum are modern there, so nothing of this folder is started or put on PATH.
		case $(uname -r 2>/dev/null) in
			[89].*|1[0-8].*) ;;
			*) NF_CURL=/usr/bin/curl; NF_HASH=; NF_TLS=1; export NF_CURL NF_HASH NF_TLS; nf_clock || :; return 0 ;;
		esac
	fi
	case $(uname -r 2>/dev/null) in
		[89].*|1[0-8].*) _nfa=i386 ;;      # 10.4 - 10.14: the classic 32-bit build runs everywhere there
		*) _nfa=x86_64 ;;                  # 10.15 - 26 (and Rosetta on Apple silicon)
	esac
	NF_CURL=/usr/bin/curl; NF_HASH=; NF_TLS=0
	if "$_nfd/curl-$_nfa" -V >/dev/null 2>&1; then NF_CURL="$_nfd/curl-$_nfa"; NF_TLS=1; fi
	"$_nfd/nfhash-$_nfa" sha256 </dev/null >/dev/null 2>&1 && NF_HASH="$_nfd/nfhash-$_nfa"
	# system curl only: modern TLS from 10.9 (Darwin 13) on, with its own (possibly old) root store
	if [ "$NF_TLS" = 0 ]; then case $(uname -r 2>/dev/null) in [89].*|1[0-2].*) ;; *) NF_TLS=1 ;; esac; fi
	export NF_CURL NF_HASH NF_TLS
	case ":$PATH:" in *":$_nfd/bin:"*) ;; *) PATH="$_nfd/bin:$PATH"; export PATH ;; esac
	nf_clock || :
	return 0
}

# nf_clock: certificates are only valid between dates, so a laptop whose clock says 2007 (flat CMOS battery) fails every
# HTTPS download. Returns 0 when the year looks right. When it does not: as root it sets the clock from Apple's time
# server (sntp 10.13+, ntpdate before), otherwise it prints one line to stderr saying how to fix it.
nf_clock() {
	_nfy=$(date +%Y 2>/dev/null)
	[ "${_nfy:-0}" -ge 2026 ] 2>/dev/null && return 0
	if [ "$(id -u 2>/dev/null)" = 0 ]; then
		if command -v sntp >/dev/null 2>&1 && sntp -sS time.apple.com >/dev/null 2>&1; then :
		elif command -v ntpdate >/dev/null 2>&1; then ntpdate -u time.apple.com >/dev/null 2>&1; fi
		_nfy=$(date +%Y 2>/dev/null); [ "${_nfy:-0}" -ge 2026 ] 2>/dev/null && return 0
	fi
	echo "netfetch: this Mac's clock says $(date 2>/dev/null); secure downloads need the right date (Date & Time settings)." >&2
	return 1
}

# nf_describe: one line for logs ("netfetch: curl 8.24.0 mbedTLS/3.6.7 (bundled i386), roots 2026-...")
nf_describe() {
	_nfv=$("$NF_CURL" -V 2>/dev/null | head -1 | awk '{print $1, $2, $5}')
	_nfr=$(sed -n 's/^## Certificate data from Mozilla as of: //p' "$NETFETCH_DIR/cacert.pem" 2>/dev/null | head -1)
	echo "netfetch: ${_nfv:-no curl} via $NF_CURL, TLS ${NF_TLS}, roots ${_nfr:-?}, hash ${NF_HASH:-system}"
}
