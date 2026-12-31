#!/bin/bash
# chk.sh <dir with LAPTOP-DUMP> : per folder: full/partial, MD5s that don't match, names, skip file
for d in $1/LAPTOP-DUMP/2*; do b=$(basename $d); r=""
 [ -s $d/full-dump.txt ] && r="FULL[$(tr -d '\r\n' < $d/full-dump.txt | sed 's/.*before://')]"; [ -s $d/partial-dump.txt ] && r="$r PARTIAL"
 if [ -f $d/md5.txt ]; then while read -r _ n _ m; do n=${n#(}; n=${n%)}; if [ -f "$d/$n" ]; then x=$(md5sum < "$d/$n" | cut -c1-32); [ $x = $m ] || r="$r BADMD5:$n"; else [ -f "$d/$n.same.txt" ] && r="$r same:$n" || r="$r missing:$n"; fi; done < $d/md5.txt; fi
 echo "$b $r files=$(find $d -type f | wc -l) big=$(cd $d; ls -s --block-size=1M *.bin 2>/dev/null | awk '$1>=2{print $2}' | tr '\n' ' ') $(ls $d | grep -E 'chip-kept|media-keys-' | tr '\n' ' ')"; done
echo "skip: $(tr -d '\r' < $1/LAPTOP-DUMP/00-skip.txt 2>/dev/null | tr '\n' ' ' | head -c 80) top: $(ls $1/LAPTOP-DUMP | grep -v '^2' | tr '\n' ' ')"
