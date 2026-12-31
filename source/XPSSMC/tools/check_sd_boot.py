#!/usr/bin/env python3
"""sd-boot-2 gate. usage:
  python3 -I check_sd_boot.py acer <5920G-ONE-EFI> <sd-md5.txt>    (sweep1/sd/MD5.txt, paths X64/... IA32/...)
  python3 -I check_sd_boot.py xps  <EFI/OC/config.plist> [...]
Acer: every <tree>/alt-configs/config-sd-boot.plist loads SdMmcPciHcDxe then SdDxe right after OpenRuntime, both files are
in the tree's OC/Drivers with the pinned md5 (IA32 for TIGER), ScanPolicy is 0 or has BIT23, and the tree's SD kext is
enabled in it. No default config names the drivers (alt only until the picker test passes).
XPS: ScanPolicy 0 or BIT23; RealtekCardReader enabled, after Lilu."""
import os, sys, plistlib, hashlib
SD = 0x00800000
bad = []
def md5(p): return hashlib.md5(open(p, 'rb').read()).hexdigest()
mode = sys.argv[1]
if mode == 'acer':
    one, pins = sys.argv[2], {}
    for l in open(sys.argv[3]):
        if l.strip(): h, f = l.split(); pins[f] = h
    kext = {'': 'VoodooSDHC-5920G.kext', 'LEOPARD': 'IOSDHCIBlockDevice.kext', 'MOUNTAINLION-ELCAPITAN': 'VoodooSDHC-5920G.kext',
            'SIERRA-TAHOE': 'VoodooSDHC-Ricoh.kext', 'TIGER': 'IOSDHCIBlockDevice-Tiger.kext'}
    n = 0
    for t, kx in kext.items():
        cfg = os.path.join(one, t, 'alt-configs', 'config-sd-boot.plist')
        if not os.path.isfile(os.path.join(one, t, 'EFI', 'OC', 'config.plist')): continue
        if not os.path.isfile(cfg): bad.append('%s: no config-sd-boot.plist' % (t or 'main')); continue
        P = plistlib.load(open(cfg, 'rb')); n += 1
        d = [x['Path'] for x in P['UEFI']['Drivers'] if x.get('Enabled')]
        i = d.index('OpenRuntime.efi') if 'OpenRuntime.efi' in d else -9
        if d[i + 1:i + 3] != ['SdMmcPciHcDxe.efi', 'SdDxe.efi']: bad.append('%s: SD drivers not right after OpenRuntime: %s' % (t or 'main', d))
        arch = 'IA32' if t == 'TIGER' else 'X64'
        for f in ('SdMmcPciHcDxe.efi', 'SdDxe.efi'):
            p = os.path.join(one, t, 'EFI', 'OC', 'Drivers', f)
            if not os.path.isfile(p): bad.append('%s: %s missing' % (t or 'main', f))
            elif md5(p) != pins.get('%s/%s' % (arch, f)): bad.append('%s: %s md5 %s not the pinned %s build' % (t or 'main', f, md5(p), arch))
        sp = P['Misc']['Security']['ScanPolicy']
        if sp and not sp & SD: bad.append('%s: ScanPolicy 0x%X hides SD cards' % (t or 'main', sp))
        if not any(k['BundlePath'] == kx and k.get('Enabled') for k in P['Kernel']['Add']): bad.append('%s: %s not enabled' % (t or 'main', kx))
        dc = plistlib.load(open(os.path.join(one, t, 'EFI', 'OC', 'config.plist'), 'rb'))
        if any(x['Path'].startswith('Sd') and x.get('Enabled') for x in dc['UEFI']['Drivers']): bad.append('%s: default config loads SD drivers before the test' % (t or 'main'))
    print('check_sd_boot acer: %d config-sd-boot.plist checked' % n)
elif mode == 'xps':
    for p in sys.argv[2:]:
        P = plistlib.load(open(p, 'rb'))
        sp = P['Misc']['Security']['ScanPolicy']
        if sp and not sp & SD: bad.append('%s: ScanPolicy 0x%X hides SD cards (patch_xps_sd.py)' % (p, sp))
        a = [k['BundlePath'] for k in P['Kernel']['Add'] if k.get('Enabled')]
        if 'RealtekCardReader.kext' not in a: bad.append('%s: RealtekCardReader off' % p)
        elif 'Lilu.kext' not in a or a.index('Lilu.kext') > a.index('RealtekCardReader.kext'): bad.append('%s: RealtekCardReader before Lilu' % p)
    print('check_sd_boot xps: %d config(s) checked' % (len(sys.argv) - 2))
for b in bad: print('FAIL', b)
sys.exit(1 if bad else 0)
