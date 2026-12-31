#!/bin/bash
# xps-wifi6 install-time picker (16 Dec 2026). Same tag rule as the Acer devopts: a Kernel > Add entry whose Comment
# ends in " [opt wlmode=<a>,<b>]" is Enabled exactly when the picked wlmode is a or b. Works on any plist layout
# (PlistBuddy), so it can run on the ESP copy that install-xps-efi edits.
#   xps-devopt.sh list   <config.plist>                 O lines: O<TAB>slot<TAB>title<TAB>option<TAB>label<TAB>default<TAB>note
#   xps-devopt.sh detect                                X lines for the card in THIS machine (ioreg)
#   xps-devopt.sh apply  <config.plist> "wifi=ax210 wlmode=airdrop wx=he,cc:AU"   (wifi=auto: detect; a slot left
#                       out: unchanged; wx = extra options from EXTRAS.tsv, "default" or "none"; unavailable ones are
#                       kept in the record but not applied, so they come back when the card or driver allows them)
#   list also prints E lines: E<TAB>card<TAB>wlmode<TAB>id<TAB>label<TAB>available 1|0<TAB>default<TAB>kind<TAB>note
#   (the installer shows the available rows for the picked card+driver, and the rest dimmed with the note as the
#   reason under "Show unavailable options").
# Env for install-xps-efi: XPSSMC_PRESET_DEVICES="wifi=... wlmode=..." | standard | unset (= unchanged).
# Exit: 0 ok, 2 usage, 3 not an XPS config of this form, 4 option not in this EFI, 5 check failed (config untouched).
PB=${XPS_PB:-/usr/libexec/PlistBuddy}   # XPS_* overrides are for the cloud test only
G=7C436110-AB2A-4BBB-A880-FE41995C9F82
RP01=':DeviceProperties:Add:PciRoot(0x0)/Pci(0x1C,0x0)/Pci(0x0,0x0)'
RP01P='DeviceProperties.Add.PciRoot(0x0)/Pci(0x1C,0x0)/Pci(0x0,0x0)'   # plutil keypath (no dots in it)
RP02=':DeviceProperties:Add:PciRoot(0x0)/Pci(0x1C,0x1)/Pci(0x0,0x0)'   # pwl1: the SD card reader
RP02P='DeviceProperties.Add.PciRoot(0x0)/Pci(0x1C,0x1)/Pci(0x0,0x0)'
PL=${XPS_PLUTIL:-/usr/bin/plutil}   # all writes go through plutil -replace (values with spaces stay whole)
CT=$(cd "$(dirname "$0")" && pwd)/CARDS.tsv
XT=${XPS_EXTRAS:-$(cd "$(dirname "$0")" && pwd)/EXTRAS.tsv}
XARGS='-ibtfresh|-itlwmaspm|-rtsxl1|-itlawdlunassoc|-itlxllw7|-itlxrtch6|-itlawdlfakeranging|-itlxroamlock|-itlxmesh|-btleadvnowake|-btleadvnodupfilter|itlwm_he=*|itlwm_cc=*|-noht40|-novht|-itlwmlidwake|-itlwmwpa3|-itlwmrfkillpower|-itlawdloff|-itllog|itlwm_log=*|brcmfx-country=*|-sbcmdma|-sbcmawdlcc|sbcmdelay=*|-wtbawdloff'
WQUIRKS='DisableIoMapper'   # brcm-1: Kernel > Quirks the extras may own (kind quirk)
CARDS=$(grep -v '^#' "$CT" | cut -f1)
cf() { grep -v '^#' "$CT" | awk -F'\t' -v o="$1" -v n="$2" '$1 == o { print $n; f = 1 } END { exit !f }'; }   # card field
label() { cf "$1" 2; }
family() { cf "$1" 5; }
mlabel() { case $1 in
	standard) echo "Standard (no AirDrop)" ;; airdrop) echo "AirDrop, Handoff and Instant Hotspot (AX cards)" ;;
	eric) echo "Experimental (Eric driver, WPA3)" ;; brcm) echo "Broadcom (SimpleBCM, AirDrop)" ;;
	brcmtb) echo "Broadcom alternative (WiFiTahoeBridge, macOS 26)" ;; *) return 1 ;; esac; }
isintel() { case $(family "$1") in iwm|iwx|be) return 0 ;; esac; return 1; }

detect() {   # prints one card option or nothing
	ids=$(${XPS_IOREG:-/usr/sbin/ioreg} -r -c IOPCIDevice -l -w0 2>/dev/null | /usr/bin/awk '
	function le(x) { return substr(x, 3, 2) substr(x, 1, 2) }
	/^[ |]*\+-o / { flush(); v = d = sv = s = "" }
	/"vendor-id" = </ { v = le(substr($0, index($0, "<") + 1, 4)) }
	/"device-id" = </ { d = le(substr($0, index($0, "<") + 1, 4)) }
	/"subsystem-vendor-id" = </ { sv = le(substr($0, index($0, "<") + 1, 4)) }
	/"subsystem-id" = </ { s = le(substr($0, index($0, "<") + 1, 4)) }
	function flush() { if (v == "8086" || v == "14e4" || v == "168c") print v ":" d "/" sv ":" s }
	END { flush() }')
	[ -n "$ids" ] || return 0
	grep -v '^#' "$CT" | IDS="$ids" awk -F'\t' '   # esp1: not -v (BWK awk: newline in string)
	BEGIN { n = split(ENVIRON["IDS"], I, "\n") }
	{ m = split($3, P, ","); for (k = 1; k <= m; k++) for (j = 1; j <= n; j++) {
		if (index(P[k], "/") && I[j] == P[k]) { print $1; exit }
		if (!index(P[k], "/") && substr(I[j], 1, 9) == P[k]) { if (!fb) fb = $1 } } }
	END { if (fb) print fb }' | head -n 1
}

modes_in() {   # wlmode values present in this config's tags (Kernel > Add and, brcm-1, Kernel > Block)
	local c=$1 i t sec
	for sec in Add Block; do i=0
	while t=$("$PB" -c "Print :Kernel:$sec:$i:Comment" "$c" 2>/dev/null); do
		case "$t" in *" [opt wlmode="*"]") t=${t##* \[opt wlmode=}; echo "${t%]}" | tr , '\n' ;; esac
		i=$((i + 1))
	done; done | sort -u
}

inlist() { local f; f=$(family "$1")
	case ",$2," in *",all,"*) case $f in iwm|iwx|be) return 0 ;; esac ;; esac
	case ",$2," in *",ax,"*) case $f in iwx|be) return 0 ;; esac ;; esac
	case ",$2," in *",brcm,"*) [ "$f" = brcm ] && return 0 ;; esac
	case ",$2," in *",$1,"*) return 0 ;; esac; return 1; }
hasall() { local b; for b in $(echo "$1" | tr , ' '); do hasentry "$b" "$2" >/dev/null || return 1; done; }   # btidle2
modeok() { case ",$2," in *",all,"*|*",$1,"*) return 0 ;; esac; return 1; }
hasentry() { local i=0 b; while b=$("$PB" -c "Print :Kernel:Add:$i:BundlePath" "$2" 2>/dev/null); do
	[ "$b" = "$1" ] && { echo $i; return 0; }; i=$((i + 1)); done; return 1; }
# xrows <config> <card> <mode>: id label avail default kind value note (tab separated)
xrows() {
	[ -f "$XT" ] || return 0
	grep -v '^#' "$XT" | while IFS='	' read -r id lab kind val cards modes def trk note; do
		[ -n "$id" ] || continue
		a=1; r=$note
		if [ "$kind" = none ]; then a=0
		elif ! inlist "$2" "$cards"; then a=0
			case ",$cards," in *",brcm,"*) [ "$(family "$2")" = brcm ] || r="Broadcom cards only. $note" ;;
				*) isintel "$2" || r="Intel cards only." ;; esac
		elif ! modeok "$3" "$modes"; then a=0; r="Needs the $(for m in $(echo "$modes" | tr , ' '); do mlabel $m; done | paste -sd/ -) driver. $note"
		elif [ "$kind" = kext ] && ! hasall "$val" "$1"; then a=0; r="Not in this EFI yet. $note"
		fi
		printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$lab" "$a" "$def" "$kind" "$val" "$r"
	done
}

case "$1" in
detect) o=$(detect); [ -n "$o" ] && printf 'X\twifi\t%s\n' "$o"; exit 0 ;;
list)
	[ -f "$2" ] || exit 2
	grep -v '^#' "$CT" | while IFS='	' read -r o lab pci bt fam def works sup; do
		printf 'O\twifi\tWi-Fi card\t%s\t%s\t%s\t%s\n' "$o" "$lab" "$def" "$sup"; done
	for m in $(modes_in "$2"); do
		n=; [ $m = airdrop ] && n="on the AC 9260 this is plain Wi-Fi"
		[ $m = brcm ] && n="Broadcom cards; macOS 12-26"; [ $m = brcmtb ] && n="Broadcom cards; Wi-Fi on macOS 26 only"
		printf 'O\twlmode\tWi-Fi driver\t%s\t%s\t%s\t%s\n' "$m" "$(mlabel $m)" "$([ $m = standard ] && echo 1 || echo 0)" "$n"
	done
	for o in $CARDS; do for m in $(modes_in "$2"); do
		xrows "$2" $o $m | while IFS='	' read -r id lab a def kind val r; do
			printf 'E\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' $o $m "$id" "$lab" $a $def $kind "$r"; done
	done; done; exit 0 ;;
apply) ;;
*) echo "usage: $0 list|detect|apply ..." >&2; exit 2 ;;
esac

C=$2; PICKS=$3
[ -f "$C" ] || exit 2
"$PB" -c "Print $RP01" "$C" >/dev/null 2>&1 || { echo "xps-devopt: no Wi-Fi slot properties (RP01) in $C" >&2; exit 3; }
[ "$PICKS" = standard ] && PICKS="wlmode=standard"
card=; mode=; wx=
for p in $PICKS; do case $p in wifi=*) card=${p#wifi=} ;; wlmode=*) mode=${p#wlmode=} ;; wx=*) wx=${p#wx=}; [ -n "$wx" ] || wx=none ;; *) echo "xps-devopt: unknown pick $p" >&2; exit 4 ;; esac; done
[ "$card" = auto ] && card=$(detect)
[ -z "$card" ] || label "$card" >/dev/null || { echo "xps-devopt: this EFI has no device option wifi=$card" >&2; exit 4; }
for x in $(echo "$wx" | tr , ' '); do case $x in default|none) ;;
	*:[A-Z][A-Z]) ;; cc|bcc|*:*) echo "xps-devopt: country code must be two capital letters (cc:AU, bcc:AU)" >&2; exit 4 ;; esac
	case $x in default|none) ;; *) grep -v '^#' "$XT" 2>/dev/null | cut -f1 | grep -qx "${x%%:*}" || { echo "xps-devopt: this EFI has no device option wx=$x" >&2; exit 4; } ;; esac; done
if [ -n "$mode" ]; then modes_in "$C" | grep -qx "$mode" || { echo "xps-devopt: this EFI has no device option wlmode=$mode" >&2; exit 4; }; fi
# brcm-1 (owner 17 Dec: the Broadcom options must really do something): the driver follows the card's maker. A Broadcom
# card gets the Broadcom driver unless a Broadcom driver is already picked; an Intel card never keeps a Broadcom driver.
orec=$("$PB" -c "Print :NVRAM:Add:$G:xps-devices" "$C" 2>/dev/null)
pk=$card; pm=$mode
for w in $orec; do case $w in wifi=*) [ -n "$pk" ] || pk=${w#wifi=} ;; wlmode=*) [ -n "$pm" ] || pm=${w#wlmode=} ;; esac; done
[ "$pk" = auto ] && pk=$(detect)
if [ -n "$pk" ] && label "$pk" >/dev/null 2>&1; then
	case $(family "$pk") in
	brcm) case ${pm:-standard} in brcm|brcmtb) ;; *) if modes_in "$C" | grep -qx brcm; then mode=brcm
		echo "  Wi-Fi: $(label "$pk") is a Broadcom card, so the Broadcom driver (SimpleBCM) is used"
		else echo "  Wi-Fi: this EFI has no Broadcom driver yet; $(label "$pk") gets no Wi-Fi on macOS 14 and later" >&2; fi ;; esac ;;
	iwm|iwx|be) case $pm in brcm|brcmtb) mode=standard; echo "  Wi-Fi: $(label "$pk") is an Intel card, so the Standard Intel driver is used" ;; esac ;;
	esac
fi
# Rule: a native-stack Wi-Fi kext never runs beside OCLP's Modern Wireless root patch (it brings its own
# IO80211FamilyLegacy / AirPortBrcmNIC). Checked on the running system; XPS_ROOT is for tests.
case $mode in brcm|brcmtb)
	R0=${XPS_ROOT:-}; mw=
	[ -f "$R0/System/Library/CoreServices/OpenCore-Legacy-Patcher.plist" ] && grep -q 'Modern Wireless' "$R0/System/Library/CoreServices/OpenCore-Legacy-Patcher.plist" 2>/dev/null && mw=1
	v=$(${XPS_SWVERS:-/usr/bin/sw_vers} -productVersion 2>/dev/null); v=${v%%.*}
	[ -n "$v" ] && [ "$v" -ge 14 ] 2>/dev/null && [ -d "$R0/System/Library/Extensions/IO80211FamilyLegacy.kext" ] && mw=1
	if [ -n "$mw" ] && [ "${XPS_ALLOW_OCLP_MW:-0}" != 1 ]; then
		echo "xps-devopt: OCLP's Modern Wireless root patch is installed on this macOS; the Broadcom driver can't run beside it. Revert the root patches first (or set XPS_ALLOW_OCLP_MW=1 for another volume)." >&2; exit 5; fi ;;
esac

T=$(mktemp /tmp/xps-devopt.XXXXXX) || exit 5
cp "$C" "$T" || exit 5
if [ -n "$mode" ]; then
	for sec in Add Block; do                    # brcm-1: Block entries (IOSkywalkFamily for brcmtb) follow the same tags
	i=0
	while t=$("$PB" -c "Print :Kernel:$sec:$i:Comment" "$T" 2>/dev/null); do
		case "$t" in *" [opt wlmode="*"]")
			l=${t##* \[opt wlmode=}; l=,${l%]},
			case "$l" in *",$mode,"*) v=true ;; *) v=false ;; esac
			$PL -replace "Kernel.$sec.$i.Enabled" -bool $v "$T" || { rm -f "$T"; exit 5; } ;;
		esac
		i=$((i + 1))
	done; done
fi
[ -n "$card" ] && { $PL -replace "$RP01P.model" -string "$(label $card)" "$T" || { rm -f "$T"; exit 5; }; }

# boot-args: only the words this picker owns are touched
old=$("$PB" -c "Print :NVRAM:Add:$G:xps-devices" "$T" 2>/dev/null)
oc=; om=; ox=
for w in $old; do case $w in wifi=*) oc=${w#wifi=} ;; wlmode=*) om=${w#wlmode=} ;; wx=*) ox=${w#wx=} ;; esac; done
ec=${card:-$oc}; [ "$ec" = auto ] && ec=$(detect)
em=${mode:-${om:-standard}}
fx=${wx:-${ox:-default}}
BA=$("$PB" -c "Print :NVRAM:Add:$G:boot-args" "$T" 2>/dev/null)
nb=; sk=
for w in $BA; do case $w in -btleadv|-btleadvlocalkeys|-btleadvirklist|-itlawdl) ;; *)
	if [ -n "$ec" ] || [ "$em" != airdrop ]; then eval "case \$w in $XARGS) continue ;; esac"; fi; nb="$nb $w" ;; esac; done
[ -z "$mode" ] && for w in $BA; do case $w in -btleadv|-btleadvlocalkeys|-btleadvirklist|-itlawdl) nb="$nb $w" ;; esac; done
[ "$mode" = airdrop ] && nb="$nb -btleadv -btleadvlocalkeys -btleadvirklist"
if [ -n "$ec" ] || [ "$em" != airdrop ]; then
	R=$(xrows "$T" "$ec" "$em")
	want() { case ",$fx," in *",none,"*) return 1 ;; esac
		case ",$fx," in *",$1,"*|*",$1:"*) return 0 ;; esac
		case ",$fx," in *",default,"*) echo "$R" | awk -F'\t' -v i="$1" '$1 == i && $4 != "" && $4 != "0" { f = 1 } END { exit !f }' ;; *) return 1 ;; esac; }
	while IFS='	' read -r id lab a def kind val r; do
		[ -n "$id" ] && want "$id" || continue
		[ "$a" = 1 ] || { case ",$fx," in *",$id,"*|*",$id:"*) sk="$sk; $lab ($r)" ;; esac; continue; }   # brcm-1: only extras asked for by name
		# cont2, mesh1: awdlfree, llw7, rtch6, watch and mesh are read by the newer AirDrop driver only (row newdrv). While that row is
		# off or not in this EFI their words stay out of boot-args, and a row asked for by name is listed in the summary.
		case $id in awdlfree|llw7|rtch6|watch|mesh)
			if ! { want newdrv && [ "$(echo "$R" | awk -F'\t' '$1 == "newdrv" { print $3 }')" = 1 ]; }; then
				case ",$fx," in *",$id,"*) sk="$sk; $lab (needs the newer AirDrop driver)" ;; esac; continue; fi ;; esac
		case $kind in arg)
			v=$val; case $val in *%s*) c=",$fx,"; c=${c#*,$id:}; c=${c%%,*}; [ -n "$c" ] || c=$def; v=$(printf "$val" "$c") ;; esac
			nb="$nb $v" ;; esac
	done <<XEOF
$R
XEOF
	# kext extras: each listed bundle (btidle2: comma list) replaces the stock one of the same name before the underscore
	# ax3: rows that are off first, then the picked ones, because btidle and btsave share IntelBluetoothFirmware_254
	for ps in 0 1; do echo "$R" | while IFS='	' read -r id lab a def kind vals r; do
		[ "$kind" = kext ] || continue
		if [ "$a" = 1 ] && want "$id"; then [ $ps = 1 ] || continue; else [ $ps = 0 ] || continue; fi
		for val in $(echo "$vals" | tr , ' '); do
		xi=$(hasentry "$val" "$T") || continue; si=$(hasentry "${val%_*}.kext" "$T") || continue   # ax3: before the last underscore
		if [ "$a" = 1 ] && want "$id"; then on=true; off=false; else on=false; off=true
			# brcm-1: the stock bundle comes back only where the driver choice keeps it (IntelBluetoothFirmware is off with a Broadcom card)
			sc=$("$PB" -c "Print :Kernel:Add:$si:Comment" "$T" 2>/dev/null)
			case "$sc" in *" [opt wlmode="*) sm=${sc##* \[opt wlmode=}; sm=${sm%%\]*}; case ",$sm," in *",$em,"*) ;; *) off=false ;; esac ;; esac; fi
		$PL -replace "Kernel.Add.$xi.Enabled" -bool $on "$T" && $PL -replace "Kernel.Add.$si.Enabled" -bool $off "$T" || exit 1
		done
	done || { rm -f "$T"; exit 5; }; done
	# ax6: newdrv and memfix stand in for the same driver; with both picked the newer one runs alone
	if i=$(hasentry ForbiddenItlwm_Tahoe_xps2.kext "$T") && [ "$("$PB" -c "Print :Kernel:Add:$i:Enabled" "$T")" = true ] \
		&& i=$(hasentry ForbiddenItlwm_Tahoe_xps1.kext "$T"); then $PL -replace "Kernel.Add.$i.Enabled" -bool false "$T" || { rm -f "$T"; exit 5; }; fi
	# pwl1: linkpwr needs both halves: the drivers' flags, and macOS switching L1 on for each device and its port (0x102: L1, and
	# the clock may stop, as Dell's firmware has it). Without a Wi-Fi driver that knows the flag nothing is set. Off = 0 again, only where we set it.
	lk=0; case " $nb " in *" -itlwmaspm "*) for b in 1 2; do i=$(hasentry ForbiddenItlwm_Tahoe_xps$b.kext "$T") \
		&& [ "$("$PB" -c "Print :Kernel:Add:$i:Enabled" "$T")" = true ] && lk=1; done
		if [ $lk = 1 ]; then nb="$nb -rtsxl1"; else nb=${nb/ -itlwmaspm/}; sk="$sk; Link power saving (needs the Wi-Fi memory fix or the newer AirDrop driver)"; fi ;; esac
	lv=; if [ $lk = 1 ]; then lv=AgEAAA==; else case " $BA " in *" -itlwmaspm "*) lv=AAAAAA== ;; esac; fi
	[ -z "$lv" ] || for b in "$RP01P" "$RP02P"; do
		[ "$b" = "$RP01P" ] || "$PB" -c "Print $RP02" "$T" >/dev/null 2>&1 || continue
		$PL -replace "$b.pci-aspm-default" -data $lv "$T" || { rm -f "$T"; exit 5; }; done
	# brcm-1: quirk extras (iomapoff = DisableIoMapper): true exactly when picked and available, else false
	qon=
	while IFS='	' read -r id lab a def kind val r; do
		[ "$kind" = quirk ] && [ "$a" = 1 ] && want "$id" && qon="$qon $val"
	done <<XEOF
$R
XEOF
	for q in $WQUIRKS; do case " $qon " in *" $q "*) qv=true ;; *) qv=false ;; esac
		$PL -replace "Kernel.Quirks.$q" -bool $qv "$T" || { rm -f "$T"; exit 5; }; done
fi
# airdrop1: ForbiddenItlwm and BTLEAdvFixup start at macOS 15.2 (24.2); before that the AirDrop choice runs AirportItlwm +
# IntelBTPatcher, cut off at 24.1.99. Any other driver choice gives both their full range back.
rng() { local i; i=$(hasentry "$1" "$T") || return 0
	if [ "$em" = airdrop ]; then $PL -replace "Kernel.Add.$i.MaxKernel" -string 24.1.99 "$T" && $PL -replace "Kernel.Add.$i.Enabled" -bool true "$T"
	elif [ "$("$PB" -c "Print :Kernel:Add:$i:MaxKernel" "$T" 2>/dev/null)" = 24.1.99 ]; then $PL -replace "Kernel.Add.$i.MaxKernel" -string "$2" "$T"; fi; }
rng AirportItlwm.kext 24.99.99 && rng IntelBTPatcher.kext 99.99.99 || { rm -f "$T"; exit 5; }
$PL -replace "NVRAM.Add.$G.boot-args" -string "${nb# }" "$T" || { rm -f "$T"; exit 5; }
nd="wifi=${card:-${oc:-auto}} wlmode=$em wx=$fx"
$PL -replace "NVRAM.Add.$G.xps-devices" -string "$nd" "$T" || { rm -f "$T"; exit 5; }
# nvdel1: without a Delete entry OpenCore keeps the old NVRAM record (17 Dec: NVRAM wlmode=eric, config standard)
if ! "$PB" -c "Print :NVRAM:Delete:$G" "$T" 2>/dev/null | grep -q '^ *xps-devices$'; then
	"$PB" -c "Print :NVRAM:Delete:$G" "$T" >/dev/null 2>&1 || "$PB" -c "Add :NVRAM:Delete:$G array" "$T" || { rm -f "$T"; exit 5; }
	"$PB" -c "Add :NVRAM:Delete:$G: string xps-devices" "$T" || { rm -f "$T"; exit 5; }
fi

# check: IntelBTPatcher and BTLEAdvFixup together panic Lilu; at most one enabled Wi-Fi driver per kernel range
on=$(i=0; while b=$("$PB" -c "Print :Kernel:Add:$i:BundlePath" "$T" 2>/dev/null); do
	[ "$("$PB" -c "Print :Kernel:Add:$i:Enabled" "$T")" = true ] && case "$b $("$PB" -c "Print :Kernel:Add:$i:MaxKernel" "$T" 2>/dev/null)" in
		("IntelBTPatcher.kext 24.1.99") ;; (*) echo "$b" ;; esac; i=$((i + 1)); done)   # airdrop1: never on the same macOS as BTLEAdvFixup
if echo "$on" | grep -q '^IntelBTPatcher' && echo "$on" | grep -q '^BTLEAdvFixup'; then
	echo "xps-devopt: IntelBTPatcher and BTLEAdvFixup both on; nothing changed" >&2; rm -f "$T"; exit 5; fi
if [ "$(echo "$on" | grep -c -E '^(BlueToolFixup|BlueToolFixup_Eric)\.kext$')" -gt 1 ]; then
	echo "xps-devopt: two BlueToolFixups on; nothing changed" >&2; rm -f "$T"; exit 5; fi
# brcm-1: one Wi-Fi stack per boot: never an Intel native-stack kext beside a Broadcom one, never both Broadcom drivers,
# and the IOSkywalkFamily Block only together with the injected IOSkywalkFamily
ni=$(echo "$on" | grep -c -E '^(AirportItlwm|AirportItlwm_Tahoe|ForbiddenItlwm_[A-Za-z0-9_]+|EricItlwm_[A-Za-z]+)\.kext$')
nb2=$(echo "$on" | grep -c -E '^(SimpleBCM|WiFiTahoeBridge|IO80211FamilyLegacy|AirPortBrcmNIC-Tahoe)\.kext$')
if [ "$ni" -gt 0 ] && [ "$nb2" -gt 0 ]; then echo "xps-devopt: an Intel and a Broadcom Wi-Fi driver both on; nothing changed" >&2; rm -f "$T"; exit 5; fi
if echo "$on" | grep -qx SimpleBCM.kext && echo "$on" | grep -qx WiFiTahoeBridge.kext; then
	echo "xps-devopt: SimpleBCM and WiFiTahoeBridge both on; nothing changed" >&2; rm -f "$T"; exit 5; fi
bon=$(i=0; while t=$("$PB" -c "Print :Kernel:Block:$i:Identifier" "$T" 2>/dev/null); do
	[ "$t" = com.apple.iokit.IOSkywalkFamily ] && [ "$("$PB" -c "Print :Kernel:Block:$i:Enabled" "$T")" = true ] && echo x; i=$((i + 1)); done)
kon=$(echo "$on" | grep -cx IOSkywalkFamily.kext)
if { [ -n "$bon" ] && [ "$kon" = 0 ]; } || { [ -z "$bon" ] && [ "$kon" != 0 ]; }; then
	echo "xps-devopt: IOSkywalkFamily block and injection out of step; nothing changed" >&2; rm -f "$T"; exit 5; fi
$PL -lint "$T" >/dev/null || { rm -f "$T"; exit 5; }
cat "$T" > "$C" && rm -f "$T"
nc=${nd#wifi=}; nc=${nc%% *}
echo "  Devices (picked): Wi-Fi: $(label "$nc" 2>/dev/null || echo "$nc"); Driver: $(mlabel "$em"); Extras: $fx"
wk=$(cf "$nc" 7 2>/dev/null)
case ",$wk," in *",$em,"*) ;; *) ln=$(label "$nc" 2>/dev/null)   # esp1: no empty card name
	if [ -n "$ln" ]; then echo "  Note: $ln has no Wi-Fi with the $(mlabel "$em") driver. $(cf "$nc" 8 2>/dev/null)"
	else echo "  Note: the Wi-Fi card in this laptop was not recognised, so the $(mlabel "$em") driver may not work with it."; fi ;; esac
if [ -n "$sk" ]; then echo "  Wi-Fi extras not used with this card and driver${sk}"; fi
exit 0
