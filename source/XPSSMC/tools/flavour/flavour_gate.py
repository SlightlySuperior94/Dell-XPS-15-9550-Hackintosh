#!/usr/bin/env python3
"""flavour_gate.py --zips <dir> [--zips <dir> ...] <tree> [<tree> ...]

Owner rule (16 Dec): troubleshoot/debug installs use DEBUG builds of OpenCore, its drivers and the kexts
(dev/debug track); every normal install uses RELEASE builds. Blocking gate: exit 1 on any mismatch.

- Flavour table: every .efi and kext executable inside the given vendor zips (Dortania / acidanthera
  *-RELEASE.zip / *-DEBUG.zip); identical bytes in both flavours count as ANY.
- Config type: DEBUG when the file name says debug/troubleshoot/dbg, or Misc/Debug/Target is non-zero;
  otherwise RELEASE.
- Per config: OpenCore.efi of its OC folder, every enabled UEFI/Drivers entry and every enabled Kernel/Add
  executable whose md5 is in the table must have the config's flavour (or ANY).
- Our own kexts carry Info.plist key AcerBuildFlavour = DEBUG / RELEASE; that marker classifies them.
- Unknown md5 with no marker (Apple binaries, older vendor builds not in the zips) are listed, not failed.
- Parity (owner 16 Dec): a kext shipped as DEBUG in one config and RELEASE in another must have the same
  CFBundleShortVersionString/CFBundleVersion in both; a mismatch blocks the build.
"""
import hashlib, os, plistlib, re, sys, zipfile

def table(zdirs):
    seen = {}
    for zd in zdirs:
        for zf in sorted(os.listdir(zd)):
            u = zf.upper()
            # 1530h: the flavour is the name's last -DEBUG / -RELEASE ("DebugEnhancer-1.1.2-RELEASE.zip" is RELEASE)
            m = re.search(r'-(DEBUG|RELEASE)\.ZIP$', u)
            fl = m.group(1) if m else None
            if not fl or not zf.endswith('.zip'):
                continue
            with zipfile.ZipFile(os.path.join(zd, zf)) as z:
                for n in z.namelist():
                    if n.endswith('.efi') or re.search(r'\.kext/Contents/MacOS/[^/]+$', n):
                        h = hashlib.md5(z.read(n)).hexdigest()
                        name = n.rsplit('/', 1)[-1] if n.endswith('.efi') else n.split('.kext/')[0].rsplit('/', 1)[-1] + '.kext'
                        prev = seen.get(h)
                        seen[h] = (name, fl if not prev or prev[1] == fl else 'ANY', zf)
    return seen

def md5(p):
    try:
        with open(p, 'rb') as f:
            return hashlib.md5(f.read()).hexdigest()
    except OSError:
        return None

def kinfo(oc, k):
    try:
        with open(os.path.join(oc, 'Kexts', k['BundlePath'], k.get('PlistPath') or 'Contents/Info.plist'), 'rb') as fh:
            i = plistlib.load(fh)
        return (i.get('CFBundleIdentifier', k['BundlePath']),
                '%s/%s' % (i.get('CFBundleShortVersionString', '?'), i.get('CFBundleVersion', '?')),
                (i.get('AcerBuildFlavour') or '').upper() or None)
    except Exception:
        return (k['BundlePath'], '?', None)

# 1530h: shipped RELEASE in every flavour, each for a logged reason:
#  OpenLegacyBoot.efi - the DEBUG one ASSERTs before the picker on the 5920G (OpenLegacyBoot.c(471), 13 Nov hardware)
#  BlueToolFixup.kext - Lilu plugin; DEBUG Lilu / VirtualSMC / plugins kernel-panic on most 5920G boots (13 Nov 21:25)
#  VoodooPS2Controller.kext (+ Keyboard / Trackpad / Mouse plug-ins) - the DEBUG build eats Alt+digits (XPS, 16 Dec)
ALWAYS_RELEASE = ('OpenLegacyBoot.efi', 'BlueToolFixup.kext', 'VoodooPS2Controller.kext',
                  'VoodooPS2Controller.kext/Contents/PlugIns/VoodooPS2Keyboard.kext',
                  'VoodooPS2Controller.kext/Contents/PlugIns/VoodooPS2Trackpad.kext',
                  'VoodooPS2Controller.kext/Contents/PlugIns/VoodooPS2Mouse.kext')

def oc_dir(cfg_path):
    d = os.path.dirname(cfg_path)
    while d and d != '/':
        if os.path.isfile(os.path.join(d, 'OpenCore.efi')):
            return d
        if os.path.isfile(os.path.join(d, 'EFI', 'OC', 'OpenCore.efi')):   # 1530h: <tree>/alt-configs installs into <tree>/EFI/OC
            return os.path.join(d, 'EFI', 'OC')
        d = os.path.dirname(d)
    return None

def main(a):
    zdirs, trees = [], []
    i = 0
    while i < len(a):
        if a[i] == '--zips':
            zdirs.append(a[i + 1]); i += 2
        else:
            trees.append(a[i]); i += 1
    tab = table(zdirs)
    bad, unknown, checked = [], set(), 0
    vers = {}  # bundle id -> {flavour: {version: first config}}
    for t in trees:
        for d, ds, fs in os.walk(t):
            for f in fs:
                if not f.endswith('.plist'):   # 1530h: by-os configs are <os>-<kind>.plist; non-configs drop out at the Kernel check
                    continue
                cp = os.path.join(d, f)
                try:
                    with open(cp, 'rb') as fh:
                        c = plistlib.load(fh)
                except Exception:
                    continue
                if not isinstance(c, dict) or 'Kernel' not in c:
                    continue
                oc = oc_dir(cp)
                if not oc:
                    continue
                tgt = c.get('Misc', {}).get('Debug', {}).get('Target', 0)
                want = 'DEBUG' if re.search(r'debug|troubleshoot|dbg', f, re.I) or tgt else 'RELEASE'
                items = [('OpenCore.efi', os.path.join(oc, 'OpenCore.efi'))]
                for dr in c.get('UEFI', {}).get('Drivers', []):
                    if isinstance(dr, dict) and dr.get('Enabled', True) and dr.get('Path'):
                        items.append((dr['Path'], os.path.join(oc, 'Drivers', dr['Path'])))
                marks = {}
                for k in c['Kernel'].get('Add', []):
                    if k.get('Enabled') and k.get('ExecutablePath') and k.get('BundlePath'):
                        p = os.path.join(oc, 'Kexts', k['BundlePath'], k['ExecutablePath'])
                        items.append((k['BundlePath'], p))
                        marks[p] = kinfo(oc, k)
                checked += 1
                for name, p in items:
                    h = md5(p)
                    if h is None:
                        continue
                    hit = tab.get(h)
                    bid, ver, mark = marks.get(p, (None, None, None))
                    fl = hit[1] if hit else mark
                    if not fl:
                        unknown.add(name)
                        continue
                    if fl not in (want, 'ANY') and name not in ALWAYS_RELEASE:
                        bad.append('%s: %s is %s (%s), config is %s' % (cp, name, fl, hit[2] if hit else 'AcerBuildFlavour', want))
                    if bid and fl in ('DEBUG', 'RELEASE'):
                        vers.setdefault(bid, {}).setdefault(fl, {}).setdefault(ver, cp)
    for bid, fv in sorted(vers.items()):
        if 'DEBUG' in fv and 'RELEASE' in fv and set(fv['DEBUG']) != set(fv['RELEASE']):
            bad.append('parity %s: DEBUG %s vs RELEASE %s (e.g. %s / %s)' % (bid, sorted(fv['DEBUG']), sorted(fv['RELEASE']),
                       next(iter(fv['DEBUG'].values())), next(iter(fv['RELEASE'].values()))))
    print('flavour_gate: %d configs, %d known binaries' % (checked, len(tab)))
    if unknown:
        print('not in the vendor zips (not judged): ' + ', '.join(sorted(unknown)))
    for b in bad:
        print('FAIL ' + b)
    print('FAIL: %d mismatches' % len(bad) if bad else 'OK: every known binary matches its config flavour')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
