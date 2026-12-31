#!/bin/bash
# Mac only (the cloud cannot download GitHub release assets). Downloads the release zips for the xps-wifi6 driver
# choices into "$1" (default ~/Downloads/xps-wifi6-kexts) and prints what is inside, so the builder can copy each
# kext under the bundle name in README.md. Downloads only; changes nothing else.
D=${1:-$HOME/Downloads/xps-wifi6-kexts}; mkdir -p "$D" && cd "$D" || exit 1
for r in "retropineaple/ForbiddenItlwm v0.7.0-beta.4" "Ersiter/Eric-AirportItlwm FIX31-20261109" "Ersiter/Eric-BlueToolFixup 2.8.1"; do
	set -- $r
	echo "== $1 $2"
	curl -fsSL "https://api.github.com/repos/$1/releases/tags/$2" -o rel.json || { echo "   no release $2 (check the Releases page)"; continue; }
	/usr/bin/grep -o '"browser_download_url": *"[^"]*"' rel.json | sed 's/.*"\(http[^"]*\)"/\1/' | while read -r u; do
		f=${u##*/}; [ -f "$f" ] || curl -fsSL -o "$f" "$u" && echo "   $f"
	done
done
rm -f rel.json
for z in *.zip; do [ -f "$z" ] && { echo "-- $z"; unzip -l "$z" | awk '/\.kext\/Contents\/Info.plist$/ {print "   " $4}'; }; done
