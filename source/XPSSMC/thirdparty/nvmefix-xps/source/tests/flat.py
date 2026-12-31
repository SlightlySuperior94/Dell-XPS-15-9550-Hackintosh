#!/usr/bin/env python3
"""flat.py <IONVMeFamily binary> <out prefix> <load address>: the driver as it lies in memory, for apple.cpp.
Writes <prefix>.img, <prefix>.sym (address name) and <prefix>.imp (kernel function: the places that call it)."""
import struct, sys
src, out, base = sys.argv[1], sys.argv[2], int(sys.argv[3], 16)
d = open(src, "rb").read()
if struct.unpack(">I", d[:4])[0] == 0xcafebabe:
    for i in range(struct.unpack(">I", d[4:8])[0]):
        c, _, o, s, _ = struct.unpack(">5I", d[8 + 20 * i:28 + 20 * i])
        if c == 0x1000007: d = d[o:o + s]; break
ncmds = struct.unpack("<I", d[16:20])[0]; p = 32; segs = []
for _ in range(ncmds):
    c, s = struct.unpack("<II", d[p:p + 8])
    if c == 0x19:
        name = d[p + 8:p + 24].rstrip(b"\0").decode(); segs.append((name,) + struct.unpack("<QQQQii", d[p + 24:p + 64]))
    elif c == 2: symoff, nsyms, stroff, strsize = struct.unpack("<4I", d[p + 8:p + 24])
    elif c == 0xb: dy = struct.unpack("<18I", d[p + 8:p + 80])
    p += s
size = max(v + z for _, v, z, *_ in segs if _ != "__LINKEDIT")
img = bytearray((size + 0xfff) & ~0xfff)
for n, v, z, o, fz, *_ in segs:
    if n != "__LINKEDIT": img[v:v + fz] = d[o:o + fz]
def string(x): return d[stroff + x:d.index(b"\0", stroff + x)].decode()
syms = []
for i in range(nsyms):
    st, ty, se, de, va = struct.unpack("<IBBHQ", d[symoff + 16 * i:symoff + 16 * i + 16]); syms.append((string(st), ty, va))
extoff, next_, locoff, nloc = dy[14:18]
rbase = next((v for n, v, z, o, fz, mx, ip in segs if ip & 2), 0) if False else 0
imports = {}
stub0 = (len(img) + 0xffff) & ~0xffff       # the harness puts its own functions right behind the image, 16 bytes each
def place(sym):
    return base + stub0 + 16 * imports.setdefault(sym, len(imports))
import collections; kinds = collections.Counter()
for off, n, ext in ((extoff, next_, True), (locoff, nloc, False)):
    for i in range(n):
        a, w = struct.unpack("<iI", d[off + 8 * i:off + 8 * i + 8]); a += rbase
        num, pc, ln, ex, ty = w & 0xffffff, w >> 24 & 1, w >> 25 & 3, w >> 27 & 1, w >> 28
        kinds[(ext, pc, ln, ty)] += 1
        if ext:
            target = place(syms[num][0]) if not syms[num][1] & 0x0e else base + syms[num][2]
            if ln == 3 and not pc: struct.pack_into("<Q", img, a, struct.unpack_from("<Q", img, a)[0] + target & (1 << 64) - 1)
            elif ln == 2 and pc: struct.pack_into("<i", img, a, struct.unpack_from("<i", img, a)[0] + target - (base + a + 4))
            else: raise SystemExit(f"unknown relocation {ty} {pc} {ln}")
        else:
            assert ln == 3 and not pc; struct.pack_into("<Q", img, a, struct.unpack_from("<Q", img, a)[0] + base)
open(out + ".img", "wb").write(img)
with open(out + ".sym", "w") as f:
    for n, ty, va in syms:
        if ty & 0x0e and not ty & 0xe0 and n: f.write(f"{base + va:x} {n}\n")
    for n, i in imports.items(): f.write(f"{base + stub0 + 16 * i:x} {n}\n")
with open(out + ".imp", "w") as f:
    for n, i in imports.items(): f.write(f"{base + stub0 + 16 * i:x} {n}\n")
print(src.split("/")[-1], "size", hex(len(img)), "kernel functions", len(imports), dict(kinds), [(s[0], hex(s[1])) for s in segs])
