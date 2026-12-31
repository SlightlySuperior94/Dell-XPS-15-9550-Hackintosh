#!/usr/bin/env python3
# state.py <rundir> <n writes> <out.img>
import sys, struct
d, k, o = sys.argv[1], int(sys.argv[2]), sys.argv[3]
img = bytearray(open(d + '/base.img', 'rb').read()); log = open(d + '/log.img', 'rb').read()
_, _, nr, ss = struct.unpack_from('<QQQI', log, 0); off = ss
for i in range(min(nr, k)):
    sec, n, fl, dl = struct.unpack_from('<QQQQ', log, off); off += ss
    if fl & 4 or n == 0: continue
    img[sec * ss:(sec + n) * ss] = log[off:off + n * ss]; off += n * ss
open(o, 'wb').write(img)
