#!/bin/bash
# go.sh <name> <pre> <MB> <fat flag or -> <efi> : one logged start, then every write state checked
f=$4; [ $f = - ] && f=
PREDIR=$2 FATF=$f ./logrun.sh $5 r/$1 $3 110 > r/$1.log 2>&1
{ echo "== $1 $(basename $5)"; python3 -I crash.py r/$1; ./chk.sh r/$1/d 2>/dev/null; tail -2 r/$1/fsck.txt; } > r/$1.res 2>&1
