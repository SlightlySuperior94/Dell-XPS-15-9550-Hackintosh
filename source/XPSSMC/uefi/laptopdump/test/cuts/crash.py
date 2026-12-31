#!/usr/bin/env python3
# crash.py <rundir> [mark] : replay the logged writes one by one; after each write look for names under \LAPTOP-DUMP whose
# first cluster (or chain) is free in FAT 1. Prints the windows and whether the mark file is on the disk then.
import sys, struct
d = sys.argv[1]
img = bytearray(open(d + '/base.img', 'rb').read()); log = open(d + '/log.img', 'rb').read()
magic, ver, nr, ss = struct.unpack_from('<QQQI', log, 0); assert magic == 0x6a736677736872
b = img[:512]
bps, spc, rsv, nf, re, ts, md, fs = struct.unpack_from('<HBHBHHBH', b, 11)
fs32, = struct.unpack_from('<I', b, 36); tot = ts or struct.unpack_from('<I', b, 32)[0]
f32 = fs == 0; fsz = fs or fs32; rootsec = rsv + nf * fsz; rs = (re * 32 + bps - 1) // bps; data = rootsec + rs
ncl = (tot - data) // spc; assert f32 or ncl >= 4085
root = struct.unpack_from('<I', b, 44)[0] if f32 else 0
fatoff = rsv * bps; csz = spc * bps
def fat(c):
    if c < 2 or c >= ncl + 2: return 0
    return struct.unpack_from('<I', img, fatoff + 4 * c)[0] & 0xFFFFFFF if f32 else struct.unpack_from('<H', img, fatoff + 2 * c)[0]
EOC = 0xFFFFFF8 if f32 else 0xFFF8
def cl(c): o = (data + (c - 2) * spc) * bps; return img[o:o + csz]
def chain(c):
    r = []; bad = 0
    while 1:
        if c < 2 or c >= ncl + 2: bad = 1; break
        r.append(c); n = fat(c)
        if n == 0: bad = 1; break
        if n >= EOC: break
        c = n
        if len(r) > ncl: bad = 1; break
    return r, bad
def rd(c):
    if c == 0: return bytes(img[rootsec * bps:(rootsec + rs) * bps])
    return b''.join(bytes(cl(x)) for x in chain(c)[0])
def ents(buf):
    ln = ''
    for i in range(0, len(buf), 32):
        e = buf[i:i + 32]
        if e[0] == 0: break
        if e[0] == 0xE5: ln = ''; continue
        if e[11] == 15:
            s = (e[1:11] + e[14:26] + e[28:32]).decode('utf-16le', 'replace').split('\0')[0].replace('\uffff', ''); ln = s + ln; continue
        n = ln or (e[:8].decode('latin1').strip() + ('.' + e[8:11].decode('latin1').strip() if e[8:11].strip() else '')); ln = ''
        if n in ('.', '..') or e[11] & 8: continue
        yield n, e[11], struct.unpack_from('<H', e, 26)[0] | (struct.unpack_from('<H', e, 20)[0] << 16 if f32 else 0), struct.unpack_from('<I', e, 28)[0]
empty = []      # files without clusters
def scan():
    bad = []; mark = 0; seen = {}; empty.clear()
    top = [x for x in ents(rd(root)) if x[0].upper() == 'LAPTOP-DUMP']
    if not top: return bad, 0
    def walk(p, c, depth):
        nonlocal mark
        for n, a, fc, sz in ents(rd(c)):
            if n.lower() == '00-removing.txt':
                t = bytes(cl(fc))[:320] if fc else b''
                if t.startswith(b'Being removed: '): mark = t[15:].split(b'\r')[0].decode('latin1').replace('\\', '/').lower()
            if fc == 0:
                if not a & 16: empty.append((p + n).lower())
                continue
            ch, b_ = chain(fc)
            if b_: bad.append(p + n)
            for x in ch:
                if x in seen: bad.append('CROSS ' + p + n + ' + ' + seen[x]); break
                seen[x] = p + n
            if a & 16 and depth < 4: walk(p + n + '/', fc, depth + 1)
    walk('', top[0][2], 0); return bad, mark
def meta(sec, cnt, dat):   # does this write touch a FAT or something that looks like a folder
    return 1
off = ss; i = 0; last = None; wins = []; out = open(d + '/windows.txt', 'w'); eo = open(d + '/empties.txt', 'w'); state = (tuple(), 0)
for i in range(nr):
    sec, n, fl, dl = struct.unpack_from('<QQQQ', log, off); off += ss
    if fl & 4 or n == 0:  continue        # discard / flush only
    img[sec * ss:(sec + n) * ss] = log[off:off + n * ss]; off += n * ss
    bad, mark = scan()
    if mark in empty: print(i + 1, mark, file=eo)      # emptied, its name still there: a start must finish it
    nomark = [x for x in bad if x.lower() != mark]
    if bad: wins.append((i + 1, mark if not nomark else 0, nomark or bad)); print(i + 1, 'mark' if mark else 'NOMARK', len(bad), bad[:3], file=out)
print('writes', nr, 'states with a name on free clusters:', len(wins), 'without the mark:', sum(1 for w in wins if not w[1]))
import collections
c = collections.Counter((('mark ' if w[1] else 'NOMARK ') + w[2][0].split('/')[0]) for w in wins)
for k, v in c.most_common(12): print('  ', v, k)
