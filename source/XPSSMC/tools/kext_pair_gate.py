#!/usr/bin/env python3
"""kext_pair_gate.py - owner rule 16 Dec: every custom change to a RELEASE kext must be in its DEBUG twin.

  kext_pair_gate.py pair <release-dir> <debug-dir>      every X.kext in both: Info.plists (main + PlugIns) must be equal
                                                        after dropping version / build / flavour fields; exit 1 on a diff
  kext_pair_gate.py diff <old.plist|kext> <new.plist|kext>   same comparison, printed (for checking an upgrade kept our edits)

Ignored keys: CFBundleVersion, CFBundleShortVersionString, CFBundleGetInfoString, BuildMachineOSBuild, DT*, LSMinimumSystemVersion
(build host), AcerBuildFlavour, OSBundleCompatibleVersion (moves with the version). Everything else (IOKitPersonalities, Transport,
OSBundleRequired, OSBundleLibraries, kernel ranges, added / removed personalities) must match."""
import os, plistlib, sys

IGN = {'CFBundleVersion', 'CFBundleShortVersionString', 'CFBundleGetInfoString', 'BuildMachineOSBuild', 'AcerBuildFlavour',
       'OSBundleCompatibleVersion', 'LSMinimumSystemVersion'}

def norm(x):
    if isinstance(x, dict):
        return {k: norm(v) for k, v in x.items() if k not in IGN and not k.startswith('DT')}
    if isinstance(x, list):
        return [norm(v) for v in x]
    return x

def load(p):
    if os.path.isdir(p):
        p = os.path.join(p, 'Contents', 'Info.plist')
    with open(p, 'rb') as f:
        return norm(plistlib.load(f))

def walk(a, b, path, out):
    if isinstance(a, dict) and isinstance(b, dict):
        for k in sorted(set(a) | set(b)):
            if k not in a: out.append('%s/%s: only in second' % (path, k))
            elif k not in b: out.append('%s/%s: only in first' % (path, k))
            else: walk(a[k], b[k], path + '/' + k, out)
    elif isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
        for i, (x, y) in enumerate(zip(a, b)):
            walk(x, y, '%s[%d]' % (path, i), out)
    elif a != b:
        out.append('%s: %r != %r' % (path, a if not isinstance(a, (bytes,)) else a.hex(), b if not isinstance(b, bytes) else b.hex()))

def plists(kext):
    yield '', os.path.join(kext, 'Contents', 'Info.plist')
    pd = os.path.join(kext, 'Contents', 'PlugIns')
    if os.path.isdir(pd):
        for p in sorted(os.listdir(pd)):
            if p.endswith('.kext'):
                for sub, f in plists(os.path.join(pd, p)):
                    yield '/' + p + sub, f

def main():
    if len(sys.argv) == 4 and sys.argv[1] == 'diff':
        out = []; walk(load(sys.argv[2]), load(sys.argv[3]), '', out)
        print('\n'.join(out) or 'same'); return 1 if out else 0
    if len(sys.argv) != 4 or sys.argv[1] != 'pair':
        print(__doc__); return 2
    r, d = sys.argv[2], sys.argv[3]
    bad = 0
    names = sorted(set(x for x in os.listdir(r) if x.endswith('.kext')) | set(x for x in os.listdir(d) if x.endswith('.kext')))
    for n in names:
        a, b = os.path.join(r, n), os.path.join(d, n)
        if not (os.path.isdir(a) and os.path.isdir(b)):
            print('NOTE %s: only in %s' % (n, 'release' if os.path.isdir(a) else 'debug')); continue
        pa, pb = dict(plists(a)), dict(plists(b))
        for sub in sorted(set(pa) | set(pb)):
            if sub not in pa or sub not in pb:
                print('FAIL %s%s: plug-in only in one flavour' % (n, sub)); bad += 1; continue
            out = []; walk(load(pa[sub]), load(pb[sub]), '', out)
            for o in out:
                print('FAIL %s%s %s' % (n, sub, o)); bad += 1
            if not out:
                print('ok   %s%s' % (n, sub))
    print('kext_pair_gate: %d mismatches' % bad)
    return 1 if bad else 0

sys.exit(main())
