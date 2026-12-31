#!/bin/bash
# xps-set.sh (23 Dec 2026): one start-up option of the XPS 15 9550 at a time, for the XPSSMC pane.
#   xps-set.sh get               no password, writes nothing: one line per option, "key TAB value TAB pending TAB value=Label|value=Label"
#   xps-set.sh set <key> <value> as root: runs the installer that made this EFI for that one option (backup, checks, undo) and says one sentence
# Exit: 0 done, 3 already so, 4 busy, 5 not possible from here (open Install XPS EFI), 1 failed and the old EFI is back.
# The options are the "opt" lines install-xps-efi.command leaves in efi-options.txt. Without them, or when the installer kept on the laptop is
# not the one that made the EFI, get prints nothing and the pane opens Install XPS EFI instead.
PATH=/usr/bin:/bin:/usr/sbin:/sbin; export PATH; unset BASH_ENV ENV; umask 022
D="/Library/Application Support/XPSSMC"; N="$D/efi-options.txt"
P="$D/EFI-Installer/READY/Extras/Install XPS EFI.app/Contents/Resources/payload"
same() {   # the kept installer is the one that made the EFI on the laptop
	local i; i=$(sed -n 's/^inst //p' "$N" 2>/dev/null)
	[ -n "$i" ] && [ -f "$P/install-xps-efi.command" ] && [ "$(shasum -a 256 "$P/install-xps-efi.command" | cut -c1-16)" = "$i" ] || return 1
	i=$(sed -n 's/^kexts //p' "$N")    # EFI-2: and it holds the same drivers (names and sizes)
	[ -z "$i" ] || [ "$(cd "$P/kexts" 2>/dev/null && find release debug -type f -exec stat -f '%z %N' {} + | LC_ALL=C sort | shasum -a 256 | cut -c1-16)" = "$i" ]
}
if [ "$1" = get ]; then
	same || exit 0
	awk -F'\t' -v b="$(sysctl -n kern.bootsessionuuid 2>/dev/null)" '/^boot / { s = substr($0, 6) }
		$1 == "opt" { print $2 "\t" $3 "\t" (b != "" && s == b && $3 != $4 ? 1 : 0) "\t" $5 }' "$N"
	exit 0
fi
[ "$1" = set ] && [ $# = 3 ] || { echo "Use: xps-set.sh get, or xps-set.sh set <option> <value>."; exit 5; }
[ "$(id -u)" = 0 ] || { echo "This needs an administrator's password."; exit 5; }
same || { echo "Open Install XPS EFI to change this: the copy on this laptop is not the one that made its EFI."; exit 5; }
L=$(awk -F'\t' -v k="$2" '$1 == "opt" && $2 == k' "$N"); now=$(printf '%s' "$L" | cut -f3)
lab=$(printf '%s' "$L" | cut -f5 | tr '|' '\n' | awk -v v="$3" 'index($0, v "=") == 1 { print substr($0, length(v) + 2); exit }')
[ -n "$lab" ] || { echo "That choice isn't available on this laptop. Nothing was changed."; exit 5; }
case "$2" in
	bass)  name="Fuller speaker bass"; e="XPSSMC_SPKBASS=$([ "$3" = on ] && echo 1 || echo 0)" ;;
	touch) name="Touchscreen"; e="XPSSMC_TOUCH=$3" ;;
	tb)    name="Thunderbolt"; e="XPSSMC_TBSTAGE=$([ "$3" = on ] && echo 4 || echo 0)" ;;
	cpu)   name="Processor"; e="XPSSMC_CPU=$3" ;;
	gfx)   name="Graphics"; e="XPSSMC_IGPU=$3" ;;
	wifi)  name="Wi-Fi driver"; e="XPSSMC_WLMODE=$3" ;;
	music) name="Apple Music fix"; e="XPSSMC_MUSIC=$3" ;;
	ssd)   name="SSD driver"; e="XPSSMC_NVME=$3" ;;
	*) echo "That option isn't known here. Nothing was changed."; exit 5 ;;
esac
# gfx always runs: the pane's own graphics switches may have changed parts of the set since
[ "$2" = gfx ] || [ "$now" != "$3" ] || { echo "$name is already set to $lab."; exit 3; }
[ "$(awk '{ print $1; exit }' /var/db/org.xpssmc.hibtest 2>/dev/null)" != "$(sysctl -n kern.bootsessionuuid 2>/dev/null)" ] || { echo "A hibernation test is running. Nothing was changed. Try again when it has finished."; exit 4; }
trap '' HUP INT TERM PIPE    # the installer keeps out a second one by itself (/var/run/org.xpssmc.efi) and then ends with 7
# all of it runs as root, so all of it has to be root's and writable by nobody else
[ -z "$(find "$D" "$D/EFI-Installer" -maxdepth 0 \( -type l -o ! -user root -o -perm -020 -o -perm -002 \) 2>&1; find "$D/EFI-Installer" ! -type l \( ! -user root -o -perm -020 -o -perm -002 \) 2>&1 | head -n 1)" ] \
	|| { echo "The installer on this laptop could have been changed by others, so it isn't used. Run Install XPS EFI again."; exit 5; }
cd "$P" && /usr/bin/env XPSSMC_GUI=1 XPSSMC_YES=1 XPSSMC_SDBOOT=keep XPSSMC_UNMOUNT=1 XPSSMC_BACKUP_DIR="$D/EFI-backups" "$e" \
	/bin/bash ./install-xps-efi.command keep >/dev/null 2>&1 </dev/null
rc=$?
[ $rc != 7 ] || { echo "Another program is changing the EFI. Nothing was changed. Try again when it has finished."; exit 4; }
got=$(awk -F'\t' -v k="$2" '$1 == "opt" && $2 == k { print $3 }' "$N")
[ $rc = 0 ] && [ "$got" = "$3" ] && { echo "$name is set to $lab. Restart to use it."; exit 0; }
[ $rc = 0 ] && { echo "$name could not be set to $lab. The laptop's EFI is complete, and nothing else was changed."; exit 1; }
# SET-3: only this run's part of the log; a run that was killed says nothing there
if [ $rc -gt 128 ] || awk '/^==== / { f = 0 } /^PUT BACK FAILED/ { f = 1 } END { exit !f }' /Library/Logs/XPSSMC/xpssmc-install.log 2>/dev/null; then
	echo "That failed and the EFI may not be complete. Before restarting, open Install XPS EFI and use Put Back: the newest entry with \"settings change\" is the EFI from just before."; exit 1
fi
echo "$name wasn't changed, the laptop keeps the EFI it had. Collect Logs has the details."; exit 1
