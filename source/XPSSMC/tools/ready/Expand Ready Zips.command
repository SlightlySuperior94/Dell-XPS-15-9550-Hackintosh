#!/bin/sh
# Expand Ready Zips: unpacks the main READY zip in this folder and merges the
# companion zips beside it (NVIDIA, LegacyPatch, Extra Apps ...) into one
# ready-to-use folder. Works on Mac OS X 10.4 through current macOS.
# The zips are never changed or deleted.
cd "`dirname \"$0\"`" || exit 1
HERE=`pwd`
OUT="$HERE/Expanded"
echo "Expand Ready Zips"
echo "Folder: $HERE"

# main zip = *-READY.zip (not a companion); companions = *-READY-*.zip
MAIN=""
for z in *-READY.zip; do [ -f "$z" ] && MAIN="$z"; done
if [ -z "$MAIN" ]; then
  echo "No *-READY.zip found here. Put this file next to the Ready zips."
  exit 1
fi

# md5 check against MD5.txt (lines: <md5>  <file>) when present
md5of() { /sbin/md5 -q "$1" 2>/dev/null || md5 -q "$1" 2>/dev/null; }
check() {
  [ -f MD5.txt ] || return 0
  want=`grep " $1\$" MD5.txt | awk '{print $1}' | head -1`
  [ -n "$want" ] || { echo "  (no md5 listed for $1)"; return 0; }
  got=`md5of "$1"`
  if [ "$got" = "$want" ]; then echo "  md5 OK: $1"; return 0; fi
  echo "  md5 MISMATCH: $1 (copy it again; it is incomplete or damaged)"
  return 1
}

# free space: need about 2.5x the zips' size
need=0
for z in *-READY.zip *-READY-*.zip; do
  [ -f "$z" ] || continue
  case "$z" in *-READY-macOS15+.zip) continue;; esac
  s=`ls -lL "$z" | awk '{print $5}'`
  need=`expr $need + $s / 1024`
done
need=`expr $need \* 5 / 2`
free=`df -k "$HERE" | tail -1 | awk '{print $4}'`
if [ "$free" -lt "$need" ]; then
  echo "Not enough free space: need about `expr $need / 1024` MB, have `expr $free / 1024` MB."
  exit 1
fi

bad=0
mkdir -p "$OUT" || exit 1
unz() {
  if ditto -x -k "$1" "$OUT" 2>/dev/null; then return 0; fi
  unzip -o -q "$1" -d "$OUT"
}
echo "Expanding $MAIN ..."
check "$MAIN" || bad=1
if [ $bad -eq 0 ]; then
  unz "$MAIN" || { echo "  could not expand $MAIN"; bad=1; }
fi
n=0
for z in *-READY-*.zip; do
  [ -f "$z" ] || continue
  [ $bad -eq 0 ] || break
  case "$z" in *-READY-macOS15+.zip) continue;; esac   # separate variant, not a companion
  echo "Merging $z ..."
  if check "$z"; then
    if unz "$z"; then n=`expr $n + 1`; else echo "  could not expand $z"; bad=1; fi
  else
    bad=1
  fi
done
echo ""
if [ $bad -eq 0 ]; then
  echo "Done. $MAIN plus $n companion zip(s) are in:"
  echo "  $OUT"
  echo "The zips were left as they are."
else
  echo "Stopped with a problem (see above). The zips were left as they are."
  exit 1
fi
exit 0
