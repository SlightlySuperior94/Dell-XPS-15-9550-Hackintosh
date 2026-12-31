#!/usr/bin/env python3
# reuse.py <image> <first cluster's name, as crash.py lists it> <file to put there> : the file gets the name's freed first cluster, as OpenCore's log could
import sys, struct, os
p, want, src = sys.argv[1:4]
code = open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[0])), 'crash.py')).read()
code = code.split("d = sys.argv[1]\n")[0] + "img = bytearray(open(sys.argv[1],'rb').read())\n" + code[code.index("b = img[:512]"):code.index("def meta(")]
exec(code)
def setfat(c, v):
    for i in range(nf):
        if f32: struct.pack_into('<I', img, fatoff + i * fsz * bps + 4 * c, v)
        else: struct.pack_into('<H', img, fatoff + i * fsz * bps + 2 * c, v & 0xFFFF)
def find(path):
    c = root
    for part in path.split('/'):
        r = [e for e in ents(rd(c)) if e[0].lower() == part.lower()]; c = r[0][2]
    return c
fc = find('LAPTOP-DUMP/' + want); assert fat(fc) == 0, 'not free'
dat = open(src, 'rb').read(); need = -(-len(dat) // csz); cs = [fc] + [c for c in range(2, ncl + 2) if fat(c) == 0 and c != fc][:need - 1]
for i, c in enumerate(cs):
    setfat(c, cs[i + 1] if i + 1 < len(cs) else 0xFFFFFFF); o = (data + (c - 2) * spc) * bps; img[o:o + csz] = dat[i * csz:(i + 1) * csz].ljust(csz, b'\0')
# a short name in the root folder
ent = b'OCLOG   TXT' + bytes([0x20, 0, 0]) + struct.pack('<HHHHHHHI', 0x6000, 0x5B97, 0x5B97, cs[0] >> 16, 0x6000, 0x5B97, cs[0] & 0xFFFF, len(dat))
if root: base = [(data + (c - 2) * spc) * bps + k for c in chain(root)[0] for k in range(0, csz, 32)]
else: base = [rootsec * bps + k for k in range(0, rs * bps, 32)]
o = next(k for k in base if img[k] in (0, 0xE5)); img[o:o + 32] = ent
open(p, 'wb').write(img); print('cluster', fc, 'reused, file of', need, 'clusters')
