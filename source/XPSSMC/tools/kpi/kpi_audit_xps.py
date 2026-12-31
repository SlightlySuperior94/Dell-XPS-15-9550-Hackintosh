#!/usr/bin/env python3
"""kpi1 (30 Dec 2026): kernel symbol audit of every driver build the XPS package can load.

usage: kpi_audit_xps.py <config.plist> <EFI/OC/Kexts> <installer payload> <install-xps-efi.command>

The judging is tools/kpi/kpi_audit.py, unchanged from the Acer tree: a driver fails when it needs a kernel symbol
that a macOS release in its own MinKernel - MaxKernel range does not export (the driver then does not load, and a
driver OpenCore cannot link stops the start). This file only decides WHAT is judged and on WHICH releases:

  now    every Kernel > Add entry of the ready config with a program, switched on or not (the installer can switch
         the others on), and every driver the installer adds itself (test add-ons, NVMeFixXPS, XPSMusicFix, the
         author's CASyncFix and SharedCacheWire), each on its own range. An entry without a first kernel gets 24.0.0: this EFI starts macOS 15 and 26.
  older  the same entries as the installer leaves them with every older macOS picked (10.13 to 14): an entry
         without a first kernel then loads from 17.0.0, except those the installer itself moves up (its osmin
         lines), plus the drivers it adds for those systems (its osadd lines, airport-older.txz unpacked).

Every copy of a driver is judged: the one in EFI/OC/Kexts and each one in the installer's payload (release, debug,
wifi6, ...), since the installer copies any of them into place. Ranges are read from the install script, so they
cannot drift from it. Fails closed: a driver with a program and no known range, or a listed driver that is nowhere,
is a failure. Prints one line per failure and a count; exit 1 on any failure."""
import contextlib, hashlib, io, os, plistlib, re, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True                    # leave no __pycache__ in the tree
import kpi_audit

FLOOR_NOW, FLOOR_OLDER = '24.0.0', '17.0.0'
# The judge and its lists must be the Acer tree's own files: a changed judge is a changed check.
JUDGE = {'kpi_audit.py': 'd1249ed9', 'sl_audit.py': '11daa81c', 'modern/xnu-kpi-exports.json': '8b375460'}
# kpi_audit knows the kernel by Apple's export lists, OpenCore links against the kernel's own symbol table. A symbol
# that every kernel in the driver's range defines and no list names is a false alarm, and goes here with its proof.
ALLOW = {
    # xnu iokit/Kernel/IOCatalogue.cpp defines IOCatalogue::moduleHasLoaded(const char *) in xnu-10002.1.13 (macOS 14)
    # and xnu-12377.1.9 (macOS 26), read 30 Dec 2026; IOKit.exports dropped the name with macOS 10.15.
    ('SimpleBCM.kext', '__ZN11IOCatalogue15moduleHasLoadedEPKc'),
}


def kext_dirs(root):
    """folders under root that hold *.kext bundles directly (bundles are not entered)"""
    out = {}
    for r, ds, _ in os.walk(root):
        k = sorted(d for d in ds if d.endswith('.kext'))
        ds[:] = [d for d in ds if not d.endswith('.kext')]
        if k:
            out[r] = k
    return out


def exe_of(bundle):
    try:
        return plistlib.load(open(os.path.join(bundle, 'Contents', 'Info.plist'), 'rb')).get('CFBundleExecutable')
    except (OSError, ValueError):
        return None


def script_ranges(text):
    """(added, osmin, osadd): ranges of the entries the install script makes or moves itself"""
    added, osmin, osadd = {}, {}, {}
    lines = text.replace('\\"', '"').split('\n')
    for n, l in enumerate(lines):
        m = re.search(r'\baoput ([A-Za-z0-9_]+) ([0-9.]+) ', l)
        if m:
            mx = re.search(r'MaxKernel" -string ([0-9.]+)', l + (lines[n + 1] if n + 1 < len(lines) else ''))
            added[m.group(1) + '.kext'] = (m.group(2), mx.group(1) if mx else '')
        for m in re.finditer(r'"BundlePath":"([A-Za-z0-9_.-]+\.kext)"', l):
            lo, hi = re.search(r'"MinKernel":"([0-9.]*)"', l), re.search(r'"MaxKernel":"([0-9.]*)"', l)
            if lo and hi:
                added[m.group(1)] = (lo.group(1), hi.group(1))
        # an entry made in a loop (xps-1230g): "BundlePath":"$k.kext" under "for k in NAMES; do", at most three lines
        # above. NAMES are driver names, or a $LIST: then every name the script ever puts into LIST gets the range.
        m = re.search(r'"BundlePath":"\$([A-Za-z_][A-Za-z0-9_]*)\.kext"', l)
        lo, hi = re.search(r'"MinKernel":"([0-9.]*)"', l), re.search(r'"MaxKernel":"([0-9.]*)"', l)
        if m and lo and hi:
            for b in range(n, max(n - 4, -1), -1):
                f = re.search(r'\bfor %s in ([^;]+);' % re.escape(m.group(1)), lines[b])
                if not f:
                    continue
                for w in f.group(1).split():
                    names = [w]
                    if w.startswith('$'):
                        names = ' '.join(re.findall(r'\b%s="([A-Za-z0-9_ ]+)"' % re.escape(w.strip('${}')), text)).split()
                    for k in names:
                        if re.match(r'[A-Za-z0-9_]+$', k):
                            added.setdefault(k + '.kext', (lo.group(1), hi.group(1)))
                break
        for m in re.finditer(r'\bosmin ([A-Za-z0-9_.-]+\.kext) ([0-9.]+)', l):
            osmin[m.group(1)] = m.group(2)     # the last one stands, as in the script with every older macOS picked
        for m in re.finditer(r'\bosadd ([A-Za-z0-9_.-]+\.kext) (\S+) ([0-9.]+) ([0-9.]+) ', l):
            if m.group(2) != '-':
                osadd[m.group(1)] = (m.group(3), m.group(4))
    return added, osmin, osadd


BRCM = ('AirportBrcmFixup.kext', 'BrcmFirmwareData.kext', 'BrcmPatchRAM3.kext', 'BrcmBluetoothInjector.kext')

def main(argv):
    if len(argv) != 5:
        sys.exit(__doc__.split('\n')[2])
    tmp = tempfile.mkdtemp(prefix='kpi1.')
    try:
        return audit(argv[1], argv[2], argv[3], argv[4], tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def audit(cfgp, efik, pay, script, tmp):
    for f, m in sorted(JUDGE.items()):
        if hashlib.md5(open(os.path.join(HERE, f), 'rb').read()).hexdigest()[:8] != m:
            print('kpi1 FAIL: tools/kpi/%s is not the file this check was written for (%s)' % (f, m))
            return 1
    add = plistlib.load(open(cfgp, 'rb'))['Kernel']['Add']
    added, osmin, osadd = script_ranges(open(script, encoding='utf-8', errors='replace').read())
    where = {efik: sorted(d for d in os.listdir(efik) if d.endswith('.kext'))}
    where.update(kext_dirs(os.path.join(pay, 'kexts')))
    txz = os.path.join(pay, 'kexts', 'older', 'airport-older.txz')
    if os.path.isfile(txz):
        old = os.path.join(tmp, 'airport-older')
        os.mkdir(old)
        if subprocess.call(['tar', '-xJf', txz, '-C', old]) != 0:
            print('kpi1 FAIL: could not unpack kexts/older/airport-older.txz')
            return 1
        where.update(kext_dirs(old))
    copies = {}                                    # top bundle name -> folders that hold a copy
    for d, ks in where.items():
        for k in ks:
            copies.setdefault(k, []).append(d)
    fails, sets = [], {}                           # sets: (scenario, folder) -> entries for kpi_audit

    def want(scen, e, lo, hi):
        top = e['BundlePath'].split('/')[0]
        if top not in copies:
            fails.append('%s: %s is listed and in no folder of the package' % (scen, top))
            return
        for d in copies[top]:
            if not os.path.isfile(os.path.join(d, e['BundlePath'], e['ExecutablePath'])):
                fails.append('%s: %s has no program %s in %s' % (scen, e['BundlePath'], e['ExecutablePath'], d))
                continue
            sets.setdefault((scen, d), []).append({
                'Arch': 'x86_64', 'BundlePath': e['BundlePath'], 'Enabled': True, 'ExecutablePath': e['ExecutablePath'],
                'PlistPath': e.get('PlistPath') or 'Contents/Info.plist', 'MinKernel': lo, 'MaxKernel': hi})

    named = set()
    for e in add:
        named.add(e['BundlePath'].split('/')[0])
        if e['BundlePath'] == 'SimpleHDA.kext' and not e['Enabled'] and 'SimpleHDA.kext' not in copies:
            print('kpi1 note: SimpleHDA.kext is not in this package (Finish My EFI.command gets it)')
            continue
        if not e.get('ExecutablePath'):
            continue
        lo, hi = e.get('MinKernel') or '', e.get('MaxKernel') or ''
        want('now', e, lo or FLOOR_NOW, hi)
        if not lo:                                 # only these change when older macOS versions are picked
            top = e['BundlePath'].split('/')[0]
            want('older', e, osmin.get(top) or FLOOR_OLDER, hi)
    for top in sorted(copies):                     # drivers the installer adds itself
        if top in named:
            continue
        x = exe_of(os.path.join(copies[top][0], top))
        if not x:
            continue                               # no program: nothing to link
        e = {'BundlePath': top, 'ExecutablePath': 'Contents/MacOS/' + x}
        if top in osadd:
            want('older', e, *osadd[top])
        elif top in added:
            want('now', e, added[top][0] or FLOOR_NOW, added[top][1])
        elif top in BRCM and 'SimpleBCM.kext' not in copies:
            print('kpi1 note: %s is not used: the Broadcom choice needs SimpleBCM.kext, which is not in this package' % top)
        else:
            fails.append('%s (in %s) has a program, is not in the config, and the install script names no kernel '
                         'range for it' % (top, ', '.join('EFI/OC/Kexts' if d == efik else os.path.relpath(d, pay)
                                                          for d in copies[top])))
    for top in sorted(osadd):
        if top not in copies:
            fails.append('older: %s is added by the install script and is in no folder of the package' % top)
    judged = 0
    allowed = []
    for n, ((scen, d), ents) in enumerate(sorted(sets.items())):
        c = os.path.join(tmp, 'set%d.plist' % n)
        plistlib.dump({'Kernel': {'Add': ents}}, open(c, 'wb'))
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            kpi_audit.main(['kpi_audit.py', c, d])
        lab = '%s, %s' % (scen, 'EFI/OC/Kexts' if d == efik else os.path.relpath(d, tmp if d.startswith(tmp) else pay))
        for l in buf.getvalue().split('\n'):
            if l.startswith('ok '):
                judged += 1
            elif l.startswith('KPI FAIL '):
                k = l[9:].split(' (set%d.plist): ' % n)
                syms = [x.split(' missing in ')[0] for x in k[1].split('; ')] if len(k) == 2 else []
                if syms and len(syms) < 8 and all((k[0].split('/')[-1], x) in ALLOW for x in syms):   # 8 = the line was cut
                    judged += 1
                    allowed.append('%s: %s %s' % (lab, k[0], ', '.join(syms)))
                else:
                    fails.append('%s: %s' % (lab, l.replace('(set%d.plist)' % n, '').strip()))
            elif l.startswith('NO x86_64'):
                fails.append('%s: %s' % (lab, l.strip()))
    for a in allowed:
        print('kpi1 note: in the kernel, in no export list (see ALLOW): ' + a)
    for f in fails:
        print('kpi1 FAIL: ' + f)
    print('kpi1: %d driver builds pass on every macOS release they are for, %d failures' % (judged, len(fails)))
    if judged < 40 and not fails:
        print('kpi1 FAIL: fewer than 40 driver builds were judged; the folders or the config are not the expected ones')
        return 1
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
