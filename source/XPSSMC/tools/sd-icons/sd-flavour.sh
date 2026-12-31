#!/bin/bash
# sd-flavour.sh - sd-icons-1 (16 Dec 2026). Gives every macOS (or macOS installer) on an SD card the SD card picker
# icon whose Apple logo cutout shows that macOS's wallpaper (theme icons SdApple<ver>.icns / ExtSdApple<ver>.icns).
#
# OpenCore reads a .contentFlavour file from an entry's boot folder when PickerAttributes has USE_FLAVOUR_ICON (0x80,
# set in every shipped config: 145). The file names icons to try in order, so "SdApple15:Apple15:Apple" shows the SD
# card first and the theme's normal disk icon when a theme has no SD icons. OpenCore does not tell SD cards apart by
# itself for macOS entries (its SdCard.icns is only the last fallback), hence this file.
#
# Usage (root): sd-flavour.sh [--check]     --check lists what it would write and changes nothing.
# Run by: the EFI installer and USB maker after writing to an SD card, and at start-up by the project's boot-time
# helper, so a macOS update on the card (new version, new wallpaper) gets the right icon on the next start.
# Works on 10.4-26 (bash 2.05+, diskutil, PlistBuddy or defaults). Never touches a disk that is not an SD card.

CHECK=0; [ "$1" = "--check" ] && CHECK=1
PB=/usr/libexec/PlistBuddy

say() { echo "sd-flavour: $*"; }

is_sd() {   # $1 = diskN or diskNsM
    diskutil info "$1" 2>/dev/null | grep -Eiq '^[[:space:]]*Protocol:[[:space:]]*(Secure Digital|SD|SDXC|SDHC)[[:space:]]*$'
}

ver_of() {  # $1 = SystemVersion.plist -> Apple10_6 / Apple15 / ""
    local v=""
    if [ -x "$PB" ]; then v=$("$PB" -c 'Print :ProductVersion' "$1" 2>/dev/null)
    else v=$(defaults read "${1%.plist}" ProductVersion 2>/dev/null); fi
    case "$v" in
        10.*) v=${v#10.}; echo "Apple10_${v%%.*}" ;;
        [0-9]*) echo "Apple${v%%.*}" ;;
    esac
}

put() {     # $1 = boot folder, $2 = AppleXX
    local f="$1/.contentFlavour" want="Sd$2:$2:Apple"
    [ -d "$1" ] || return 0
    if [ "$(cat "$f" 2>/dev/null)" = "$want" ]; then say "ok      $f"; return 0; fi
    if [ $CHECK = 1 ]; then say "would write $want -> $f"; return 0; fi
    printf '%s' "$want" > "$f" && say "wrote   $want -> $f" || say "FAILED  $f"
}

# 1. every mounted volume on an SD card: plain HFS+ installs and installer media boot from their own CoreServices
mount | while read -r line; do
    dev=${line%% on *}
    case "$dev" in /dev/disk*) ;; *) continue ;; esac
    mp=${line#* on }; mp=${mp% (*}
    case "$line" in *read-only*) continue ;; esac   # 1530g: read-only volumes are left alone
    d=${dev#/dev/}
    is_sd "$d" || { phys=$(diskutil info "$d" 2>/dev/null | awk -F': *' '/APFS Physical Store|Physical Store/{print $2; exit}'); [ -n "$phys" ] && is_sd "$phys"; } || continue
    sv="$mp/System/Library/CoreServices/SystemVersion.plist"
    [ -f "$sv" ] || continue
    v=$(ver_of "$sv"); [ -n "$v" ] || continue
    put "$mp/System/Library/CoreServices" "$v"
    # APFS (10.13+): OpenCore boots from Preboot/<volume UUID>/System/Library/CoreServices
    # the Preboot folder is the volume UUID (10.13/10.14) or the volume group UUID (10.15+): try both
    uuid=$(diskutil info "$d" 2>/dev/null | awk -F': *' '/Volume UUID/{print $2; exit}')
    grp=$(diskutil info "$d" 2>/dev/null | awk -F': *' '/APFS Volume Group/{print $2; exit}')
    cont=$(diskutil info "$d" 2>/dev/null | awk -F': *' '/APFS Container:/{print $2; exit}')
    [ -n "$uuid" ] && [ -n "$cont" ] || continue
    pre=$(diskutil list "$cont" 2>/dev/null | awk '/Preboot/{print $NF; exit}')
    [ -n "$pre" ] || continue
    pmp=$(diskutil info "$pre" 2>/dev/null | awk -F': *' '/Mount Point/{print $2; exit}')
    [ -n "$pmp" ] || continue   # 1530g: never mounts or unmounts anything (Other Systems rule); an unmounted Preboot is skipped
    case "$(mount | grep " on $pmp (")" in *read-only*) continue ;; esac
    if [ -n "$pmp" ]; then
        put "$pmp/$uuid/System/Library/CoreServices" "$v"
        [ -n "$grp" ] && [ "$grp" != "$uuid" ] && put "$pmp/$grp/System/Library/CoreServices" "$v"
    fi
done
exit 0
