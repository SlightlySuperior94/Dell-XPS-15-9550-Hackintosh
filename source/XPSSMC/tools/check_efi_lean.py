#!/usr/bin/env python3
"""EFI lean gate (owner 17 Dec, Acer + XPS + E6230): every kext, driver, ACPI table and tool under EFI/OC must be
used by an ENABLED entry of that EFI's config.plist; nothing else belongs on the partition. Also prints the EFI size.
Items under 512 KB (test SSDTs, shell tools) are listed as notes; anything bigger fails the gate.
Usage: check_efi_lean.py <ready zip | folder holding EFI/> [--max-mb N]"""
import os, plistlib, sys, zipfile
src = sys.argv[1]; maxmb = float(sys.argv[sys.argv.index('--max-mb') + 1]) if '--max-mb' in sys.argv else 0
files = {}
if zipfile.is_zipfile(src):
    z = zipfile.ZipFile(src)
    for i in z.infolist():
        n = i.filename
        k = n.find('EFI/OC/')
        if k == 0 and not n.endswith('/'): files[n[7:]] = i.file_size
    cfgname = [i.filename for i in z.infolist() if i.filename == 'EFI/OC/config.plist'][0]
    cfg = plistlib.loads(z.read(cfgname))
else:
    base = os.path.join(src, 'EFI', 'OC')
    for d, _, fs in os.walk(base):
        for f in fs: files[os.path.relpath(os.path.join(d, f), base)] = os.path.getsize(os.path.join(d, f))
    cfg = plistlib.load(open(os.path.join(base, 'config.plist'), 'rb'))
en = lambda e: e.get('Enabled', True) is True or e.get('Enabled') is True
kx = {e['BundlePath'].split('/')[0] for e in cfg.get('Kernel', {}).get('Add', []) if e.get('Enabled')}
dr = {(e.get('Path') if isinstance(e, dict) else e) for e in cfg.get('UEFI', {}).get('Drivers', []) if not isinstance(e, dict) or e.get('Enabled')}
ac = {e['Path'] for e in cfg.get('ACPI', {}).get('Add', []) if e.get('Enabled')}
tl = {e['Path'] for e in cfg.get('Misc', {}).get('Tools', []) if e.get('Enabled')}
bad = []; seen = set()
def size(prefix): return sum(v for k, v in files.items() if k == prefix or k.startswith(prefix + '/'))
for f in sorted(files):
    p = f.split('/')
    if p[0] == 'Kexts' and len(p) > 1 and p[1] not in seen:
        seen.add(p[1])
        if p[1] not in kx: bad.append('Kexts/%s: no enabled Kernel > Add entry' % p[1])
    elif p[0] == 'Drivers' and len(p) == 2 and p[1] not in dr: bad.append('Drivers/%s: not an enabled UEFI > Drivers entry' % p[1])
    elif p[0] == 'ACPI' and len(p) == 2 and p[1] not in ac: bad.append('ACPI/%s: no enabled ACPI > Add entry' % p[1])
    elif p[0] == 'Tools' and len(p) == 2 and p[1] not in tl: bad.append('Tools/%s: no enabled Misc > Tools entry' % p[1])
mb = sum(files.values()) / 1048576.0
print('EFI/OC: %d files, %.1f MB' % (len(files), mb))
note = [b for b in bad if size(b.split(':')[0]) < 524288]
bad = [b for b in bad if b not in note]
for b in note: print('note, not used (small): ' + b)
for b in bad: print('NOT USED: %s (%.1f MB)' % (b, size(b.split(':')[0]) / 1048576.0))
if maxmb and mb > maxmb: bad.append('size'); print('TOO BIG: %.1f MB > %.1f MB' % (mb, maxmb))
print('check_efi_lean: %s' % ('FAIL (%d)' % len(bad) if bad else 'ok')); sys.exit(1 if bad else 0)
