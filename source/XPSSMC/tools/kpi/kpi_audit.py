#!/usr/bin/env python3
"""Kernel KPI audit for injected kexts, per xnu release (14 Nov 2026, for the 10.12 - 26 tree).

usage: kpi_audit.py <config.plist> <EFI/OC/Kexts> [more config.plist ...]

For every enabled Kernel > Add entry with an executable, and every xnu release in tools/modern/xnu-kpi-exports.json that
falls in the entry's MinKernel - MaxKernel range: each undefined x86_64 symbol that is a kernel symbol in any release
must be exported in that release: FAIL when no KPI exports it (the link fails, OpenCore and kxld alike); a note when
only a KPI the kext does not declare exports it (OpenCore links injected kexts against the whole kernel).
The export lists are xnu's own config/*.exports (+ .x86_64 / .x86_64.MacOSX) at the release tags, from
github.com/apple-oss-distributions/xnu (10.6.8 xnu-1504.15.3 ... 26 xnu-12377.121.6). Vtable pad symbols
(*_RESERVED<Class><n>) are left to the linker (kxld / OpenCore patch vtables by slot), as on every release.
Symbols that are never kernel exports come from the kext's other libraries (families, Lilu, VirtualSMC): counted,
not judged here (their binaries are not in this project for 10.12+)."""
import json, os, plistlib, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sl_audit import macho_x64

DARWIN = {'1504': 10, '3248': 15, '3789': 16, '4570': 17, '4903': 18, '6153': 19, '7195': 20, '8019': 21, '8020': 21,
          '8792': 22, '8796': 22, '10002': 23, '10063': 23, '11215': 24, '11417': 24, '12377': 25}


def undefined(slice_):
    """External undefined symbols of a 64-bit Mach-O (MH_KEXT_BUNDLE / MH_OBJECT), from LC_SYMTAB."""
    ncmds = struct.unpack_from('<I', slice_, 16)[0]
    off, out = 32, set()
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', slice_, off)
        if cmd == 2:                                         # LC_SYMTAB
            symoff, nsyms, stroff, strsize = struct.unpack_from('<IIII', slice_, off + 8)
            for i in range(nsyms):
                strx, ntype, nsect, ndesc, value = struct.unpack_from('<IBBHQ', slice_, symoff + 16 * i)
                if ntype & 0xe0:                             # stab
                    continue
                if (ntype & 0x0e) == 0 and (ntype & 0x01):   # N_UNDF | N_EXT
                    end = slice_.index(b'\0', stroff + strx)
                    out.add(slice_[stroff + strx:end].decode('ascii', 'replace'))
        off += size
    return out


def kv(s, d):
    return tuple(int(x) for x in s.split('.')) if s else d


def main(argv):
    db = json.load(open(os.path.join(HERE, 'modern', 'xnu-kpi-exports.json')))
    union = {k: set(v) for k, v in db['union'].items()}
    anyk = set().union(*union.values())
    tags = sorted(db['missing'], key=lambda t: [int(x) for x in re.findall(r'\d+', t)])
    pad = re.compile(r'_RESERVED')
    pairs = []
    i = 1
    while i < len(argv):
        pairs.append((argv[i], argv[i + 1]))
        i += 2
    issues = checked = 0
    for cfgp, kroot in pairs:
        cfg = plistlib.load(open(cfgp, 'rb'))
        for e in cfg['Kernel']['Add']:
            if not e.get('Enabled') or not e.get('ExecutablePath'):
                continue
            if e.get('Arch') == 'i386' and kv(e.get('MaxKernel'), (99, 99, 99)) < (10, 0, 0):
                continue      # 2 Dec: 10.5-only i386 entries (EFI/ carries 10.5 now); this audit is x86_64 / Darwin 10+
            b = os.path.join(kroot, e['BundlePath'])
            p = plistlib.load(open(os.path.join(b, e['PlistPath']), 'rb'))
            s, _ = macho_x64(os.path.join(b, e['ExecutablePath']))
            if s is None:
                print('NO x86_64 SLICE', e['BundlePath']); issues += 1
                continue
            libs = p.get('OSBundleLibraries_x86_64') or p.get('OSBundleLibraries') or {}
            kpis = [l for l in libs if l.startswith('com.apple.kpi.')]
            u = undefined(s)
            lo, hi = kv(e.get('MinKernel'), (0, 0, 0)), kv(e.get('MaxKernel'), (99, 99, 99))
            rel = [t for t in tags if lo[0] <= DARWIN[t.split('-')[1].split('.')[0]] <= hi[0]]
            bad, undecl = {}, {}
            for t in rel:
                miss = db['missing'][t]
                have, every = set(), set()
                for l in union:
                    x = union[l] - set(miss.get(l, []))
                    every |= x
                    if l in kpis:
                        have |= x
                for sym in u:
                    if sym in anyk and sym not in have and not pad.search(sym):
                        # not exported at all in this release: the link fails (OpenCore and kxld alike);
                        # exported by a KPI the kext does not declare: OpenCore links against the whole kernel, so it loads
                        (bad if sym not in every else undecl).setdefault(sym, []).append(t)
            checked += 1
            fam = len([x for x in u if x not in anyk])
            if bad:
                issues += 1
                print('KPI FAIL %s (%s): %s' % (e['BundlePath'], os.path.basename(cfgp),
                                               '; '.join('%s missing in %s' % (k, ','.join(v)) for k, v in sorted(bad.items())[:8])))
            else:
                if undecl:
                    print('note %s: %s exported only by a KPI it does not declare (OpenCore links it; kxld would not)' % (
                        e['BundlePath'], ', '.join(sorted(undecl))))
                print('ok  %-62s %3d undefined, %3d from non-kernel libraries, %d releases (%s)' % (
                    e['BundlePath'], len(u), fam, len(rel), ' '.join(sorted({str(DARWIN[t.split('-')[1].split('.')[0]]) for t in rel},
                                                                             key=int))))
    print('%d kext entries checked, %d with KPI problems' % (checked, issues))
    return 1 if issues else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
