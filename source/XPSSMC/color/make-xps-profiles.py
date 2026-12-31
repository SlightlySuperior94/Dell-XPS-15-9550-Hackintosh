#!/usr/bin/env python3
"""make-xps-profiles.py - colour profiles for the Dell XPS 15 9550 4K panel (Sharp SHP143E, 3840x2160, wide gamut).

Owner, 17 Dec 2026: "build nicely named fully calibrated and setup colour profiles just for this xps ... alongside the
native colour lcd calibrated replacement", like the Acer's (tools/color/make-profiles.py: 4 variations).
Source: "Dell 4K 2.2 F-S XYZLUT+MTX.icc" from wmchris/DellXPS15-9550-OSX Additional/Profiles, a real
measurement of a 9550 4K panel (Spyder4Pro + DisplayCAL 3.1.7 / Argyll 1.9.2, 13 Nov 2016; credit: Dagor): native white
x 0.293 y 0.317 (~7900 K), 2.2 tone curve, LUT + matrix, calibration curves (vcgt). Panels differ a little, but the
SHP143E batch is close: far better than the EDID-generated profile.
Output (beside this script, md5s printed):
  XPS9550-4K-Colour-LCD.icc      "Colour LCD": the panel's own white and measured 2.2 curve, so the built-in display
                                 shows it like Apple's own (the EDID override already calls the panel "Colour LCD")
  XPS9550-4K-MacBook-6500K.icc   "XPS 9550 4K - MacBook-like (6500K)"   D65, the white of a Mac
  XPS9550-4K-Warm-5800K.icc      "XPS 9550 4K - Warm (5800K)"
  XPS9550-4K-D50-5000K.icc       "XPS 9550 4K - D50 Print (5000K)"
  XPS9550-4K-Night-4500K.icc     "XPS 9550 4K - Night (4500K)"
All are matrix/curve profiles built from the measurement: the panel's own measured primaries (so sRGB
content is mapped onto the wide-gamut panel instead of shown oversaturated) and its measured tone curves; their vcgt is
the measured calibration remapped per channel so the full-white light hits the target: new(x) = cal(TRC^-1(g * TRC(x))).
color4 (owner 22 Dec 2026: "some are fairly pink on the XPS"): the variations no longer trust that one unit's white.
x 0.293 y 0.317 lies on the green side of the daylight line (Duv +0.0044), so the old variations cut green to "correct"
it; on a panel whose white is on the line, that same cut lands at Duv -0.0044 = pink, in every variation. Notebookcheck
measured the same Sharp panel at 7395 K. The gains are now worked out from daylight 7395 K, so they move the white only
along the blue-yellow line, and the panel's own green balance stays what it is. The calibration and tone curves used for
the variations are the mean of the three channels, so one unit's channel differences cannot tint the greys either.
Not measured on the owner's own panel: only a colorimeter can do that.
color6 (owner 22 Dec 2026: "it did look pink as well" of Colour LCD; "display the dock and several other ui elements in a very
dark/warped way"): Colour LCD was the measured file itself, with lookup tables (A2B/B2A) that turn black into 0,9,10 and
three different tone curves. macOS draws its interface wrongly through such profiles; what works there is one matrix and one
curve for all three channels, black at zero (DisplayCAL's author and its forum). Colour LCD is now built like the others: the
measured primaries, the mean measured curve and calibration, the panel's own white left alone.
color7 (owner 23 Dec 2026: "make sure the XPS colour profiles show up in macos's actual options for this display and are clearly
named ... as system as possible"): with "Show profiles for this display only" macOS lists a profile only when its make and model
tag (mmod) matches the display (colorsync-users, June 2005, msg00078), so every profile carries the panel's vendor 0x4D10 and
model 0x143E. The names are now also in Apple's per-language name tag (dscm), like in Apple's own Color LCD profile, and read
like Apple's reference modes. "(Calibrated)" tells ours from the profile macOS makes itself, which has the display's name.
Colours, curves and calibration are byte for byte color6's.
python3 make-xps-profiles.py [source.icc]"""
import struct, sys, os, hashlib, datetime

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'source-Dell 4K 2.2 F-S XYZLUT+MTX.icc')
SRC_MD5 = '7ac409f3561dec89ffcc70b467d04272'
D50 = (0.9642, 1.0, 0.8249)
BRAD = [[0.8951, 0.2664, -0.1614], [-0.7502, 1.7135, 0.0367], [0.0389, -0.0685, 1.0296]]


def mul(m, v): return tuple(sum(m[i][k] * v[k] for k in range(3)) for i in range(3))
def mm(a, b): return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
def inv(m):
    (a, b, c), (d, e, f), (g, h, i) = m
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    return [[(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det],
            [(f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det],
            [(d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det]]
def adapt(sw, dw):
    s, d = mul(BRAD, sw), mul(BRAD, dw)
    return mm(inv(BRAD), mm([[d[0] / s[0], 0, 0], [0, d[1] / s[1], 0], [0, 0, d[2] / s[2]]], BRAD))
def xyz(xy): return (xy[0] / xy[1], 1.0, (1 - xy[0] - xy[1]) / xy[1])
def daylight_xy(T):
    x = (-4.6070e9 / T**3 + 2.9678e6 / T**2 + 0.09911e3 / T + 0.244063) if T <= 7000 else \
        (-2.0064e9 / T**3 + 1.9018e6 / T**2 + 0.24748e3 / T + 0.237040)
    return x, -3.0 * x * x + 2.87 * x - 0.275
def s15(v): return struct.pack('>i', int(round(v * 65536)))


def read(path):
    d = open(path, 'rb').read()
    tags = []
    for i in range(struct.unpack('>I', d[128:132])[0]):
        sig, off, size = struct.unpack('>4sII', d[132 + 12 * i:144 + 12 * i])
        tags.append((sig, off, size))
    return d, tags


def tagdata(d, tags, sig):
    for s, o, n in tags:
        if s == sig:
            return d[o:o + n]
    raise KeyError(sig)


def xyzt(b): return tuple(struct.unpack('>i', b[8 + 4 * k:12 + 4 * k])[0] / 65536.0 for k in range(3))
def curv(b):
    n = struct.unpack('>I', b[8:12])[0]
    return [struct.unpack('>H', b[12 + 2 * i:14 + 2 * i])[0] / 65535.0 for i in range(n)]
def vcgt(b):
    typ, ch, n, w = struct.unpack('>IHHH', b[8:18])
    assert typ == 0 and ch == 3 and w == 2, (typ, ch, w)
    return [[struct.unpack('>H', b[18 + 2 * (c * n + i):20 + 2 * (c * n + i)])[0] / 65535.0 for i in range(n)] for c in range(3)]


def interp(t, x):
    p = x * (len(t) - 1); i = min(int(p), len(t) - 2); f = p - i
    return t[i] + (t[i + 1] - t[i]) * f
def invert(t, y):   # monotonic table -> x with t(x) = y
    lo, hi = 0.0, 1.0
    for _ in range(40):
        mid = (lo + hi) / 2
        if interp(t, mid) < y: lo = mid
        else: hi = mid
    return (lo + hi) / 2


def tag_desc(t):
    a = t.encode('ascii') + b'\0'
    return b'desc\0\0\0\0' + struct.pack('>I', len(a)) + a + b'\0' * 8 + b'\0' * 3 + b'\0' * 67
def tag_dscm(names):     # color7: Apple's name per language (type mluc); the first one is the fallback
    recs, text, off = b'', b'', 16 + 12 * len(names)
    for loc, t in names:
        u = t.encode('utf-16-be')
        recs += loc.encode('ascii') + struct.pack('>II', len(u), off + len(text)); text += u
    return b'mluc\0\0\0\0' + struct.pack('>II', len(names), 12) + recs + text
def tag_mmod(vendor, model):     # color7: CMMakeAndModelType: vendor, model, serial 0 (as the panel reports), date unknown, reserved
    return b'mmod\0\0\0\0' + struct.pack('>8I', vendor, model, 0, 0, 0, 0, 0, 0)
def tag_text(t): return b'text\0\0\0\0' + t.encode('ascii') + b'\0'
def tag_xyz(v): return b'XYZ \0\0\0\0' + b''.join(s15(c) for c in v)
def tag_curv(t):     # color6: every step above the one before, so macOS can always run the curve backwards (2.2 and 2.4 began flat)
    out = []
    for v in t:
        out.append(min(65535, max(int(round(min(max(v, 0), 1) * 65535)), out[-1] + 1 if out else 0)))
    return b'curv\0\0\0\0' + struct.pack('>I', len(out)) + b''.join(struct.pack('>H', v) for v in out)
def tag_vcgt(ch):
    n = len(ch[0])
    return b'vcgt\0\0\0\0' + struct.pack('>IHHH', 0, 3, n, 2) + b''.join(
        struct.pack('>H', int(round(min(max(v, 0), 1) * 65535))) for c in ch for v in c)


def build(head, tags):
    """tags: [(sig, data)]; equal data objects share one copy (A2B0/A2B1 in the measured profile)"""
    body, table, seen = b'', b'', {}
    off0 = 128 + 4 + 12 * len(tags)
    for sig, data in tags:
        key = id(data)
        if key not in seen:
            seen[key] = off0 + len(body)
            body += data + b'\0' * (-len(data) % 4)
        table += sig + struct.pack('>II', seen[key], len(data))
    total = off0 + len(body)
    return struct.pack('>I', total) + head[4:84] + b'\0' * 16 + head[100:128] + struct.pack('>I', len(tags)) + table + body


NATIVE = daylight_xy(7395.0)     # color4: the assumed panel white (on the daylight line, never the green of one unit)


def variant(d, tags, name, kelvin_xy, curve=None):
    wt = xyzt(tagdata(d, tags, b'wtpt'))
    md50 = [xyzt(tagdata(d, tags, s)) for s in (b'rXYZ', b'gXYZ', b'bXYZ')]
    M = mm(adapt(D50, wt), [[md50[j][i] for j in range(3)] for i in range(3)])     # absolute, columns = R, G, B
    k = mul(inv(M), xyz(NATIVE)); M = [[M[i][j] * k[j] for j in range(3)] for i in range(3)]     # color4: measured primaries, NATIVE white
    trc = [curv(tagdata(d, tags, s)) for s in (b'rTRC', b'gTRC', b'bTRC')]
    cal = vcgt(tagdata(d, tags, b'vcgt'))
    trc = [[sum(v) / 3 for v in zip(*trc)]] * 3; cal = [[sum(v) / 3 for v in zip(*cal)]] * 3     # color4: neutral greys
    lin = mul(inv(M), xyz(kelvin_xy))
    g = [c / max(lin) for c in lin]                         # light of each channel at full, as a share of its maximum
    n = len(cal[0])
    # color2: with a target curve the light follows it exactly (response g * curve(x)); without, the measured curve stays
    eo = (lambda c, x: curve(x)) if curve else (lambda c, x: interp(trc[c], x))
    newcal = [[interp(cal[c], invert(trc[c], g[c] * eo(c, i / (n - 1.0)))) for i in range(n)] for c in range(3)]
    if curve:
        trc = [[curve(i / 1023.0) for i in range(1024)] for _ in range(3)]
    Mn = [[M[i][j] * g[j] for j in range(3)] for i in range(3)]
    white = mul(Mn, (1, 1, 1)); white = tuple(w / white[1] for w in white)
    Mn = [[v / sum(Mn[1]) for v in row] for row in Mn]
    Md = mm(adapt(white, D50), Mn)
    head = bytearray(d[:128])
    head[4:8] = b'appl'; head[48:52] = b'DELL'; head[52:56] = b'9550'; head[80:84] = b'9550'
    tg = [(b'desc', tag_desc(name)),
          (b'cprt', tag_text('Made by make-xps-profiles.py from a DisplayCAL measurement of a 9550 4K panel (credit: Dagor)')),
          (b'wtpt', tag_xyz(white)),
          (b'rXYZ', tag_xyz([Md[i][0] for i in range(3)])), (b'gXYZ', tag_xyz([Md[i][1] for i in range(3)])),
          (b'bXYZ', tag_xyz([Md[i][2] for i in range(3)])),
          (b'rTRC', tag_curv(trc[0])), (b'gTRC', tag_curv(trc[1])), (b'bTRC', tag_curv(trc[2])),
          (b'vcgt', tag_vcgt(newcal)),
          (b'dscm', tag_dscm([('enUS', name.replace('Colour', 'Color')), ('enGB', name), ('enAU', name)])),
          (b'mmod', tag_mmod(0x4D10, 0x143E))]
    return build(bytes(head), tg), g, white


def lstar(v):         # CIE L* as a tone curve (ECI / eciRGB v2): even steps in lightness
    return (v * 100 / 903.3) if v <= 0.08 else ((v + 0.16) / 1.16) ** 3
def srgb(v): return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
def gamma(gm): return lambda v: v ** gm


OUT = (('XPS 9550 4K - MacBook-like (6500K)', 'XPS9550-4K-MacBook-6500K.icc', (0.3127, 0.3290)),   # color3: see MACBOOK
       ('Warm White (5800 K)', 'XPS9550-4K-Warm-5800K.icc', daylight_xy(5800.0)),
       ('Design & Print (D50)', 'XPS9550-4K-D50-5000K.icc', (0.3457, 0.3585)),
       ('Night (4500 K)', 'XPS9550-4K-Night-4500K.icc', daylight_xy(4500.0)))
# color2 (owner 17 Dec):
# white point AND tone curve set, so each is a full calibration target, not just a tint.
PHOTO = (('Photography (D65, L*)', 'XPS9550-4K-Photo-D65-Lstar.icc', (0.3127, 0.3290), lstar),
         ('Print Proofing (D50, L*)', 'XPS9550-4K-PrintProof-D50-Lstar.icc', (0.3457, 0.3585), lstar),
         ('Studio Daylight (D55, Gamma 2.2)', 'XPS9550-4K-Studio-D55.icc', (0.3324, 0.3474), gamma(2.2)),
         ('Classic Prepress (D50, Gamma 1.8)', 'XPS9550-4K-Prepress-D50-1.8.icc', (0.3457, 0.3585), gamma(1.8)),
         ('Film & HDTV (Rec. 709, BT.1886)', 'XPS9550-4K-Film-Rec709-BT1886.icc', (0.3127, 0.3290), gamma(2.4)))
# color3 (owner 17 Dec: the MacBook one should match a real MacBook's screen, e.g. 2016): the 15" MacBook Pro
# 2016 (MacBookPro13,3, the SMBIOS this XPS runs as) has a Display P3 panel calibrated at the factory to D65 with the
# sRGB / Display P3 tone curve (Apple's "Color LCD" profiles of that generation), so content looks the same as on it.
# color4: "Web & sRGB" was the same target, so the two are one profile now.
# The iMac Retina 5K (2015-2020) uses the same target (P3, D65, sRGB curve): an iMac profile would be identical.
MACBOOK = {'XPS9550-4K-MacBook-6500K.icc': ('MacBook & Web (D65, sRGB)', (0.3127, 0.3290), srgb)}

if __name__ == '__main__':
    d, tags = read(SRC)
    if hashlib.md5(d).hexdigest() != SRC_MD5:
        sys.exit('%s is not the measured 9550 4K profile (md5 %s)' % (SRC, SRC_MD5))
    data, g, w = variant(d, tags, 'Colour LCD (Calibrated)', NATIVE)     # color6: the panel's own white, no correction at white
    files = [('XPS9550-4K-Colour-LCD.icc', data, (g, w))]
    for name, fn, xy in OUT:
        if fn in MACBOOK:   # color3: the MacBook one follows a real MacBook Pro's screen (white AND curve)
            name, xy, cv = MACBOOK[fn]
            data, g, w = variant(d, tags, name, xy, cv)
            files.append((fn, data, (g, w)))
            continue
        data, g, w = variant(d, tags, name, xy)
        files.append((fn, data, (g, w)))
    for name, fn, xy, cv in PHOTO:
        data, g, w = variant(d, tags, name, xy, cv)
        files.append((fn, data, (g, w)))
    for fn, data, info in files:
        open(os.path.join(HERE, fn), 'wb').write(data)
        extra = '' if info is None else '  light R %.3f G %.3f B %.3f  white x %.4f y %.4f' % (
            *info[0], info[1][0] / sum(info[1]), info[1][1] / sum(info[1]))
        print('%-32s %7d bytes  %s%s' % (fn, len(data), hashlib.md5(data).hexdigest()[:8], extra))
