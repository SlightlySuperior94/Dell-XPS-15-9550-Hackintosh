#!/usr/bin/env python3
"""make-xps-efi.py - the XPS 15 9550 EFI maker (run by build-xps.command; Python 3, standard library only).

Source: ../../20nov26opencoreefi/efi (today's booting EFI, Sequoia 15 + Tahoe 26). It is only READ.
Output: ../../EFI-XPS9550-READY.zip   EFI/BOOT, EFI/OC (+ EFI/Dell as it was), Extras/, README-XPSSMC.txt
        ../build/EFI                   the same tree, unzipped

Changes to the source EFI, and nothing else (owner: "don't make any big changes to the efi"):
  1. Kexts/RealtekCardReader.kext <- build/out (0.9.40 = 0.9.8 + DMA through the reader's own IOMMU domain); enabled.
     RealtekCardReaderFriend.kext 1.0.6 (as it was) enabled. Both were off in the 20 Nov EFI.
  2. Kexts/XPSSMC.kext added (after the Friend), enabled.
  3. boot-args += -iosd3v3 rtsxdcib=200 (SD-Card.md: 3.3 V cards on the RTS525A, 200 ms boot-card delay).
  4. NVRAM xpssmc-config / xpssmc-opencore (shown by the pane), with Delete entries so OpenCore rewrites them.
  5. ACPI/SSDT-PS2K.aml <- XPSSMC/ssdt (20 Nov 2026: the XPS 9550 keyboard map instead of the stock Dell-Keys profile);
     SSDT-TFGF.aml (added, enabled: Dell's wake method runs to its end); SSDT-TBDBG / SSDT-TBHP (+ PXSX._DSM rename) /
     SSDT-TBNAT off.
  6. Kexts/VoodooPS2Controller.kext <- XPSSMC/thirdparty/VoodooPS2-2.3.7-RELEASE (the same version, RELEASE build: the
     DEBUG one eats Left Alt + 0-9, i.e. every Cmd + digit shortcut with Alt as Command).
  7. (2.8.8, 26 Nov 2026) iGPU rps-control 0: the owner turned it off and the flicker got rarer and fainter. The other
     graphics tests are the installer's Graphics pop-up (install-xps-efi.command XPSSMC_IGPU), one change each.
  8. (2.8.8) Tools/LaptopDump.efi <- XPSSMC/uefi/laptopdump (LaptopDump 1.7.2 X64) with an Auxiliary, TextMode Misc > Tools
     entry (owner: "include a version of the dumper for this specific XPS on the picker"; "keep the dump tool auxiliary").
  Backups, *.bak*, oldConfig.plist and the debug-log text files are left out of the zip.
"""
import hashlib, os, plistlib, shutil, stat, sys, time, zipfile

TBHP_COMMENT = 'XPSSMC: RP15.PXSX._DSM to XDSM'
XPSBIOS_COMMENT = "XPSBios: BIOS settings checked against the firmware's own setup forms (backup before every write)"
# 2.8.1: one entry shown (XPSBios 1.2's menu has Check, Export and the rest); the older BIOS tools all off
XPSBIOS_ENTRIES = (('XPS BIOS', '', True), ('XPS BIOS Check', 'check', False), ('XPS BIOS Export', 'export', False))
XPSBIOS_OLD = ('BIOS', 'BIOS Read', 'BIOS Apply', 'Full Dump', 'IFR Dump', 'ControlMsrE2', 'modGRUBShell', 'RtcRw', 'Dump Firmware')
# 2.8.8: the same entry install-xps-efi.command writes (and the Acer project's dump_tool)
LAPTOPDUMP_ENTRY = {'Arguments': '', 'Auxiliary': True, 'Comment': 'LaptopDump 1.7.2: reads every chip and firmware it finds, '
                    'writes files to LAPTOP-DUMP on this partition', 'Enabled': True, 'Flavour': 'Auto', 'FullNvramAccess': False,
                    'Name': 'Hardware dump (BIOS, ACPI, EC, PCI, audio)', 'Path': 'LaptopDump.efi', 'RealPath': False, 'TextMode': True}
IGPU = 'PciRoot(0x0)/Pci(0x2,0x0)'
# 1.3.6: no Base (OpenCore could not find base \_SB.PCI0.RP15.PXSX._DSM: it sits in a Scope of its own); these 15 bytes
# ("RP15PXSX" + Method, PkgLength 0x1346 + "_DSM") occur once in this DSDT
TBHP_PATCH = {'Base': '', 'BaseSkip': 0,
              'Comment': TBHP_COMMENT + ' (for SSDT-TBHP, Thunderbolt test stage 2+; DSDT bytes RP15PXSX + Method + _DSM)',
              'Count': 1, 'Enabled': False, 'Find': b'RP15PXSX\x14\x46\x13_DSM', 'Limit': 0, 'Mask': b'', 'OemTableId': b'',
              'Replace': b'RP15PXSX\x14\x46\x13XDSM', 'ReplaceMask': b'', 'Skip': 0, 'TableLength': 0, 'TableSignature': b'DSDT'}
# 2.8.1: Dell's _E42 calls itself after "OS up"; the second run creates its OperationRegion SPRT again and ACPICA stops
# both (AE_ALREADY_EXISTS, 20:15 log). The 10 bytes LEqual DPTF One _E42 occur once; SSDT-TFGF's XE42 takes the call.
E42_COMMENT = 'XPSSMC: _E42 re-run to XE42'
E42_PATCH = {'Base': '', 'BaseSkip': 0,
             'Comment': E42_COMMENT + ' (SSDT-TFGF; DSDT bytes LEqual DPTF One _E42 - the re-run made both runs fail, AE_ALREADY_EXISTS)',
             'Count': 1, 'Enabled': True, 'Find': b'\x93DPTF\x01_E42', 'Limit': 0, 'Mask': b'', 'OemTableId': b'',
             'Replace': b'\x93DPTF\x01XE42', 'ReplaceMask': b'', 'Skip': 0, 'TableLength': 0, 'TableSignature': b'DSDT'}
# 2.8.1: Dell's SSDT IdeTable needs \_SB.PCI0.SAT1 (not in this DSDT) and never loads
IDE_COMMENT = 'XPSSMC: drop Dell IdeTable'
IDE_DELETE = {'All': False, 'Comment': IDE_COMMENT + ' (needs SAT1, which this DSDT does not have - it never loads)',
              'Enabled': True, 'OemTableId': b'IdeTable', 'TableLength': 0, 'TableSignature': b'SSDT'}

HERE = os.path.dirname(os.path.abspath(__file__))
X = os.path.dirname(HERE)                                  # XPSSMC/
ROOT = os.path.dirname(X)                                  # Current efi needing improvement/
SRC = os.path.join(ROOT, 'base-efi')
# bt1 (10 Dec): Dortania builds of 6 Dec over the 20 Nov EFI's copies (BlueToolFixup gains -btlfxa2dpcheck, the
# Fast-Connect A2DP patch; NVMeFix 1.1.4 fixes a memory corruption)
TP_KEXTS = (('BrcmPatchRAM-2.7.3-eea2846', 'BlueToolFixup.kext'), ('NVMeFix-1.1.4', 'NVMeFix.kext'))
OUT = os.path.join(X, 'build', 'out')
DST = os.path.join(X, 'build', 'EFI')
ZIP = os.environ.get('XPSSMC_ZIP') or os.path.join(ROOT, 'EFI-XPS9550-READY.zip')
OUT = os.environ.get('XPSSMC_OUT') or OUT
APPLE = '7C436110-AB2A-4BBB-A880-FE41995C9F82'
OCV, OCV_OLD = '1.0.9-81e1206', '1.0.9-ebea824'   # oc81
KX16 = ('Lilu', 'VirtualSMC', 'SMCBatteryManager', 'SMCProcessor', 'SMCDellSensors', 'SMCLightSensor', 'WhateverGreen', 'AppleALC', 'BrightnessKeys', 'CPUFriend', 'CryptexFixup', 'DebugEnhancer', 'HibernationFixup', 'RTCMemoryFixup', 'RestrictEvents')   # kx16: thirdparty/dortania-1216
ADD_ARGS = ['-iosd3v3', 'rtsxdcib=200']   # quiet1: msgbuf only on Troubleshooting; gfx7c (owner 17 Dec): render standby ON by default
DROP_ARGS = ['-igfxblr', '-igfxblt', 'forceRenderStandby=0']      # gfx7b; bkl1: WhateverGreen's Coffee Lake backlight fixes, never on this PCH
BKL_KEYS = ('enable-backlight-registers-fix', 'enable-backlight-registers-alternative-fix', 'max-backlight-freq')   # bkl1


def skip(name):
    n = name.lower()
    return ('.bak' in n or n.startswith('oldconfig') or n == '.ds_store' or n.startswith('opencore-20') or n.startswith('._')
            or n.endswith('.dsl') or 'bak-' in n
            or n == 'dumps' or n.endswith('.json') or n.startswith('nvram'))   # priv1: dumps and chat exports hold serials


def copytree(src, dst):
    for root, dirs, files in os.walk(src):
        dirs[:] = [d for d in dirs if not skip(d)]
        rel = os.path.relpath(root, src)
        # the ESP layout is EFI/OC; the working copy spells it efi/oc
        parts = [] if rel == '.' else rel.split(os.sep)
        if parts and parts[0].lower() == 'oc':
            parts[0] = 'OC'
        if parts and parts[0].lower() == 'boot':
            parts[0] = 'BOOT'
        d = os.path.join(dst, *parts)
        os.makedirs(d, exist_ok=True)
        for f in files:
            if not skip(f):
                shutil.copy2(os.path.join(root, f), os.path.join(d, f))


def sha(p):
    return hashlib.sha256(open(p, 'rb').read()).hexdigest()[:16]


HBFX_GUID = 'E09B9297-7928-4440-9AAB-D1F8536FBF0A'   # xps-hib1: HibernationFixup's NVRAM options


def main():
    for k in ('RealtekCardReader.kext', 'XPSSMC.kext'):
        if not os.path.isdir(os.path.join(OUT, k)):
            sys.exit('missing build/out/%s - run build-xps.command' % k)
    if os.path.exists(DST):
        shutil.rmtree(DST)
    copytree(SRC, DST)
    oc = os.path.join(DST, 'OC')
    # oc81: the source EFI's ebea824 OpenCore files -> the same build (DEBUG / RELEASE) of 81e1206; anything else stays
    ocn, oco = os.path.join(X, 'opencore', OCV), os.path.join(X, 'opencore', OCV_OLD)
    # flav1: the flavour follows the config (owner rule 16 Dec: Target 0 = normal install = RELEASE, else DEBUG)
    tbw = 'DEBUG' if plistlib.load(open(os.path.join(oc, 'config.plist'), 'rb'))['Misc']['Debug'].get('Target', 0) else 'RELEASE'
    nup = 0
    for r, ds, fs in os.walk(os.path.join(ocn, tbw)):
        for f in fs:
            rel = os.path.relpath(os.path.join(r, f), os.path.join(ocn, tbw))
            dp = os.path.join(DST, rel)
            if os.path.isfile(dp) and any(os.path.isfile(o) and sha(dp) == sha(o) for o in
                                          [os.path.join(d, t, rel) for d in (oco, ocn) for t in ('DEBUG', 'RELEASE')]):
                shutil.copy2(os.path.join(r, f), dp); nup += 1
    if sha(os.path.join(oc, 'OpenCore.efi')) != sha(os.path.join(ocn, tbw, 'OC', 'OpenCore.efi')):
        sys.exit('oc81: OpenCore.efi is not the %s %s build after the update (%d files swapped)' % (OCV, tbw, nup))
    print('OpenCore %s %s (config Target): %d files' % (OCV, tbw, nup))
    kx = os.path.join(oc, 'Kexts')
    for k in ('RealtekCardReader.kext', 'XPSSMC.kext'):
        if os.path.exists(os.path.join(kx, k)):
            shutil.rmtree(os.path.join(kx, k))
        shutil.copytree(os.path.join(OUT, k), os.path.join(kx, k))
    # tsusb1: VoodooI2CHID's touchscreen driver only on I2C (on the USB touchscreen it panicked at wake)
    vp = os.path.join(kx, 'VoodooI2CHID.kext', 'Contents', 'Info.plist')
    term1 = os.path.isdir(os.path.join(X, 'thirdparty', 'VoodooInput-1.1.7-term1', 'VoodooInput.kext'))
    if term1:
        print('term1: fixed VoodooInput - the touchscreen keeps VoodooI2C (gestures)')
    # inp1 (17 Dec): the owner's setup (VoodooI2C with gestures on the USB touchscreen) is the default; the I2C limit
    # is an installer choice (XPSSMC_TOUCH=native). XPSSMC_ZIP_TOUCH=native builds a zip with the limit already set.
    if os.environ.get('XPSSMC_ZIP_TOUCH', 'keep') != 'native':
        print('inp1: touchscreen as the owner set it up (VoodooI2C with gestures); Install XPS EFI offers the fix')
    elif os.path.exists(vp) and not term1:
        with open(vp, 'rb') as f:
            v = plistlib.load(f)
        ts = v['IOKitPersonalities'].get('VoodooI2CHIDDevice Touchscreen HID Event Driver')
        if ts is None:
            sys.exit('tsusb1: VoodooI2CHID has no Touchscreen personality')
        ts['IOPropertyMatch'] = {'Transport': 'I2C'}
        with open(vp, 'wb') as f:
            plistlib.dump(v, f)
    ps2 = os.path.join(X, 'thirdparty', 'VoodooPS2-2.3.8-RELEASE', 'VoodooPS2Controller.kext')   # kx16: was 2.3.7
    if not os.path.isdir(ps2):
        ps2 = os.path.join(X, 'thirdparty', 'VoodooPS2-2.3.7-RELEASE', 'VoodooPS2Controller.kext')
    # kx16: current acidanthera builds over the 20 Nov EFI's copies, in the config's flavour (Target 0 = RELEASE)
    for k in KX16:
        d, s = os.path.join(kx, k + '.kext'), os.path.join(X, 'thirdparty', 'dortania-1216', tbw.lower(), k + '.kext')
        if not os.path.isdir(s):
            sys.exit('kx16: missing %s' % s)
        if os.path.isdir(d):
            o = sha(os.path.join(d, 'Contents', 'MacOS', k))
            shutil.rmtree(d)
            shutil.copytree(s, d, symlinks=True)
            print('kx16: %s %s -> %s %s' % (k, o, tbw, sha(os.path.join(d, 'Contents', 'MacOS', k))))
    if os.path.isdir(ps2) and os.path.isdir(os.path.join(kx, 'VoodooPS2Controller.kext')):
        shutil.rmtree(os.path.join(kx, 'VoodooPS2Controller.kext'))
        shutil.copytree(ps2, os.path.join(kx, 'VoodooPS2Controller.kext'), symlinks=True)
    for tp, k in TP_KEXTS:                         # bt1: BlueToolFixup 2.7.3 eea2846, NVMeFix 1.1.4
        src = os.path.join(X, 'thirdparty', tp, k)
        if os.path.isdir(src) and os.path.isdir(os.path.join(kx, k)):
            shutil.rmtree(os.path.join(kx, k))
            shutil.copytree(src, os.path.join(kx, k), symlinks=True)
    # wifi6k: the Wi-Fi 6 driver choices (pinned); the fold below adds their entries, disabled
    w6 = os.path.join(X, 'thirdparty', 'wifi6')
    w6k = []
    if os.path.isdir(w6):
        pins = os.path.join(w6, 'PINS.sha256')
        if not os.path.isfile(pins):
            sys.exit('wifi6k: thirdparty/wifi6 has no PINS.sha256')
        for ln in open(pins):
            if not ln.strip() or ln.startswith('#'):
                continue
            h, rel = ln.split(None, 1)
            rel = rel.strip().lstrip('*')
            fp = os.path.join(w6, rel)
            if not os.path.isfile(fp) or hashlib.sha256(open(fp, 'rb').read()).hexdigest() != h.lower():
                sys.exit('wifi6k: %s does not match PINS.sha256' % rel)
        w6k = sorted(k for k in os.listdir(w6) if k.endswith('.kext'))
        for k in w6k:
            if os.path.exists(os.path.join(kx, k)):
                shutil.rmtree(os.path.join(kx, k))
            shutil.copytree(os.path.join(w6, k), os.path.join(kx, k), symlinks=True)
    ssdt = os.path.join(X, 'ssdt')
    acpi_new = sorted(f for f in os.listdir(ssdt) if f.endswith('.aml')) if os.path.isdir(ssdt) else []
    for f in acpi_new:
        shutil.copy2(os.path.join(ssdt, f), os.path.join(oc, 'ACPI', f))
    cp = os.path.join(oc, 'config.plist')
    d = plistlib.load(open(cp, 'rb'))
    sec = d['Misc']['Security']                    # sdscan1: SD cards in the picker (BIT23), unless there is no filter
    if sec.get('ScanPolicy', 0):
        sec['ScanPolicy'] |= 0x00800000
    ai = d['UEFI'].setdefault('AppleInput', {})   # oc81: OpenCore 81e1206 wants both keys (these values = its default behaviour)
    if not isinstance(ai.get('SimpleTextInputEx'), str):
        ai['SimpleTextInputEx'] = 'Disabled'
    d['PlatformInfo'].setdefault('Generic', {}).setdefault('DeviceColors', b'')   # empty = automatic (Silver)
    for r, ds, fs in os.walk(DST):                 # priv1: nothing personal in the zip
        for x in ds + fs:
            if x.lower() == 'dumps' or x.lower().endswith('.json') or x.lower().startswith('nvram'):
                sys.exit('priv1: %s in the ready EFI (serials / chat export)' % os.path.join(r, x))
    for f in acpi_new:
        e = [a for a in d['ACPI']['Add'] if a.get('Path') == f]
        if f in ('SSDT-TBDBG.aml', 'SSDT-TBHP.aml', 'SSDT-TBNAT.aml'):  # Thunderbolt tests: off in the zip EFI (installer stages turn them on)
            if not e:
                d['ACPI']['Add'].append({'Comment': {'SSDT-TBDBG.aml': 'XPSSMC Thunderbolt trace (installer test stages 1+)',
                                                     'SSDT-TBHP.aml': 'XPSSMC Thunderbolt hot-plug room on RP15 (stages 2+)',
                                                     'SSDT-TBNAT.aml': 'XPSSMC Apple Thunderbolt: NHI0 node (stage 4)'}[f],
                                         'Enabled': False, 'Path': f})
            else:
                e[0]['Enabled'] = False
            continue
        if not e and f == 'SSDT-CHGE.aml':        # chge1: Darwin-only CHGE = 0 (no Notify to the missing H_EC.CHRG)
            d['ACPI']['Add'].append({'Comment': 'XPSSMC: CHGE = 0 on macOS (charger plug/unplug ACPI error in PNOT / _SB.AC._PSR)',
                                     'Enabled': True, 'Path': f})
            continue
        if not e and f == 'SSDT-TFGF.aml':        # 1.3.5: new table, every boot (Dell's _WAK runs to its end)
            d['ACPI']['Add'].append({'Comment': 'XPSSMC wake fix: \\_SB.PCI0.SAT0.TFGF for Dell RWAK (Thunderbolt TINI, WFEV, NWAK / SWAK / WAK)',
                                     'Enabled': True, 'Path': f})
            continue
        if not e:
            sys.exit('config.plist has no ACPI > Add entry for %s' % f)
        e[0]['Enabled'] = True
        if f == 'SSDT-PS2K.aml':
            e[0]['Comment'] = 'XPSSMC XPS 9550 keyboard map (keys do what is printed on them; project / search keys to the menu bar app)'

    # 1.3.5: SSDT-TBHP needs Dell's own RP15.PXSX._DSM renamed to XDSM (its _DSM forwards to it); off like the table
    pl = d['ACPI'].setdefault('Patch', [])
    pat = [i for i, x in enumerate(pl) if str(x.get('Comment', '')).startswith(TBHP_COMMENT)]
    if not pat:
        pl.append(dict(TBHP_PATCH))
    else:
        pl[pat[0]] = dict(TBHP_PATCH)
    pl[:] = [x for x in pl if not str(x.get('Comment', '')).startswith(E42_COMMENT)] + [dict(E42_PATCH)]
    dl = d['ACPI'].setdefault('Delete', [])
    dl[:] = [x for x in dl if not str(x.get('Comment', '')).startswith(IDE_COMMENT)] + [dict(IDE_DELETE)]

    add = d['Kernel']['Add']
    # pub7f: BuiltinPCI never ships (its _start panic-looped boot; Thunderbolt-and-Type-C.md: "Do not load BuiltinPCI")
    add[:] = [e for e in add if e.get('BundlePath') != 'BuiltinPCI.kext']
    if os.path.isdir(os.path.join(kx, 'BuiltinPCI.kext')):
        shutil.rmtree(os.path.join(kx, 'BuiltinPCI.kext'))
    rver = plistlib.load(open(os.path.join(kx, 'RealtekCardReader.kext', 'Contents', 'Info.plist'), 'rb'))['CFBundleShortVersionString']
    fr = None
    for i, e in enumerate(add):
        if e['BundlePath'] == 'RealtekCardReader.kext':
            e['Enabled'] = True
            e['Comment'] = 'V%s XPSSMC: 0.9.8 + DMA through the reader\'s IOMMU domain (AppleVTD)' % rver
        elif e['BundlePath'] == 'RealtekCardReaderFriend.kext':
            e['Enabled'] = True
            fr = i
        elif e['BundlePath'] == 'XPSSMC.kext':
            add.remove(e)
    if fr is None:
        sys.exit('RealtekCardReaderFriend.kext entry not found in config.plist')
    add.insert(fr + 1, {'Arch': 'x86_64', 'BundlePath': 'XPSSMC.kext', 'Comment': 'V1.0.0 XPSSMC companion (wake count, SD check)',
                        'Enabled': True, 'ExecutablePath': 'Contents/MacOS/XPSSMC', 'MaxKernel': '', 'MinKernel': '',
                        'PlistPath': 'Contents/Info.plist'})
    nv = d['NVRAM']['Add'][APPLE]
    args = [a for a in nv.get('boot-args', '').split() if not a.startswith('msgbuf=') or a in ADD_ARGS]   # msg1
    for a in ADD_ARGS:
        if a not in args:
            args.append(a)
    args = [a for a in args if a not in DROP_ARGS]   # gfx7
    nv['boot-args'] = ' '.join(args)
    stamp = time.strftime('%Y-%m-%d %H:%M')
    nv['xpssmc-config'] = 'main ' + stamp
    nv['xpssmc-opencore'] = 'OpenCore (20 Nov 2026 EFI)'
    dl = d['NVRAM'].setdefault('Delete', {}).setdefault(APPLE, [])
    nv['acer5920g-model'] = 'dell-xps-15-9550'   # 1216c: Install Acer EFI's model detection
    for k in ('boot-args', 'xpssmc-config', 'xpssmc-opencore', 'acer5920g-model'):
        if k not in dl:
            dl.append(k)
    # 2.8.0: XPSBios.efi - one BIOS settings tool that checks every offset against the firmware's own setup forms;
    # the older BIOS tools' entries are switched off (their files stay)
    xb = os.path.join(X, 'uefi', 'xpsbios', 'XPSBios.efi')
    if os.path.isfile(xb):
        os.makedirs(os.path.join(oc, 'Tools'), exist_ok=True)
        shutil.copy2(xb, os.path.join(oc, 'Tools', 'XPSBios.efi'))
        tl = d['Misc'].setdefault('Tools', [])
        tl[:] = [t for t in tl if not str(t.get('Comment', '')).startswith('XPSBios')]
        for t in tl:
            if t.get('Name') in XPSBIOS_OLD:
                t['Enabled'] = False
        for nm, ar, en in XPSBIOS_ENTRIES:
            tl.append({'Arguments': ar, 'Auxiliary': True, 'Comment': XPSBIOS_COMMENT, 'Enabled': en, 'Flavour': 'Auto',
                       'FullNvramAccess': True, 'Name': nm, 'Path': 'XPSBios.efi', 'RealPath': True, 'TextMode': True})
    # 2.8.8: LaptopDump (1.7.2 since dump172) in the picker (Space shows it)
    ld = os.path.join(X, 'uefi', 'laptopdump', 'LaptopDump.efi')
    if not os.path.isfile(ld):
        sys.exit('missing uefi/laptopdump/LaptopDump.efi')
    os.makedirs(os.path.join(oc, 'Tools'), exist_ok=True)
    shutil.copy2(ld, os.path.join(oc, 'Tools', 'LaptopDump.efi'))
    tl = d['Misc'].setdefault('Tools', [])
    tl[:] = [t for t in tl if t.get('Path') != 'LaptopDump.efi'] + [dict(LAPTOPDUMP_ENTRY)]
    # xpsgfx3 (10 Dec 2026, owner): the
    # allrps set, which ran without flicker and kept brightness. The backlight registers fix is what keeps the brightness
    # keys working on the Kaby Lake driver (lost in both runs without it). The panel's DPCD says rev 1.2, 0x14, 4 lanes.
    ig = d['DeviceProperties']['Add'].get(IGPU)
    if ig is None:
        sys.exit('config.plist has no DeviceProperties entry for the iGPU (%s)' % IGPU)
    ig['rps-control'] = b'\x01\x00\x00\x00'   # gfx8 (owner 17 Dec): on again with the HD 630 identity + render
    ig['enable-backlight-smoother'] = b'\x01\x00\x00\x00'   # gfx8: standby on, 0 flicker marks; smoother alone is fine here
    ig['AAPL,GfxYTile'] = b'\x01\x00\x00\x00'
    # bkl1 (17 Dec): no backlight registers fix. It is for Coffee Lake+ PCHs (separate PWM frequency 0xC8254 and duty
    # 0xC8258); on this Sunrise Point 0xC8254 is period << 16 | duty, which Apple's Kaby Lake driver writes itself.
    # With it on, every change wrote the firmware's start-up value back and the level went nowhere (16:16 log).
    for k in BKL_KEYS:
        ig.pop(k, None)
    ig['enable-dpcd-max-link-rate-fix'] = b'\x01\x00\x00\x00'
    ig['dpcd-max-link-rate'] = b'\x14\x00\x00\x00'
    ig['force-online-framebuffers'] = bytes(8)
    ig.pop('disable-agdc', None)
    # xps-vram1 (10 Dec 2026, owner: iGPU memory to 2048 MB): WhateverGreen's framebuffer-unifiedmem (needs
    # framebuffer-patch-enable, already set) raises the HD 530's shared video memory from the Kaby Lake framebuffer's
    # 1536 MB to 2048 MB (0x80000000); it is a framebuffer table value only (no DVMT/stolen change), so sleep, wake and
    # the link-rate/rps fixes are untouched. System Information shows it as VRAM (Dynamic, Max) 2 GB.
    ig['framebuffer-unifiedmem'] = b'\x00\x00\x00\x80'
    # hdmi1 (17 Dec): the HDMI socket is framebuffer port 5 (con1, DDI B); typed HDMI, not DisplayPort. USB-C is con2.
    ig['framebuffer-con1-type'] = b'\x00\x08\x00\x00'
    # hdmi2 (17 Dec): 0x591B0000 has no port 5 connector; con1 = port 5 (DDI B, HDMI socket), con2 = port 6 (USB-C)
    ig['framebuffer-con1-591b0000-alldata'] = bytes.fromhex('010509000008000087010000' '02040a000004000087010000')
    ig['framebuffer-con2-type'] = b'\x00\x04\x00\x00'   # hdmi4: USB-C (port 6) is DisplayPort, not HDMI
    ig.pop('framebuffer-con0-type', None)   # gfx5: built-in screen as Apple types it (17 Dec run: 0 flicker marks)
    # h630def (16 Dec): HD 530 shown as the HD 630 (WEG FAQ.IntelHD, Skylake on macOS 13+), not the HD 620 ULT
    ig['device-id'] = b'\x1b\x59\x00\x00'
    ig['AAPL,ig-platform-id'] = b'\x00\x00\x1b\x59'
    # xps-hib1 (10 Dec 2026, hibernation that resumes): DiscardHibernateMap is for Ivy Bridge Insyde laptops only
    # (OpenCore Configuration.tex) - on this Skylake it makes XNU take the old memory map at S4 wake. hbfx-ahbm 1 made
    # HibernationFixup hibernate at EVERY sleep (EnableAutoHibernation) and its hooks fail on 26.x; the owner's policy
    # (hibernate only on battery) waits for a proven resume; until then hibernation is off. NVRAM > Delete keeps
    # hbfx-ahbm so the old value leaves the machine's NVRAM too.
    d['Booter']['Quirks']['DiscardHibernateMap'] = False
    # safemode1 (23 Dec 2026, owner: Safe Mode ended at the prohibited sign): boot.efi drops the kernel slide in Safe Mode, and
    # slides 0 to 3 aren't free on this BIOS. OpenCore's EnableSafeModeSlide hits an earlier look-alike in macOS 11 to 26's
    # boot.efi, so its own test (test cl,1 / jne / cmp dword [slide mode],0 / je) is patched here: the jne goes.
    sm = 'XPSSMC: keep the kernel slide in Safe Mode'
    d['Booter']['Patch'] = [x for x in d['Booter']['Patch'] if x.get('Comment') != sm] + [{
        'Arch': 'x86_64', 'Comment': sm, 'Count': 1, 'Enabled': True, 'Identifier': 'Apple', 'Limit': 0, 'Skip': 0,
        'Find': bytes.fromhex('F6C1017500833D000000000074'), 'Mask': bytes.fromhex('FFFFFFFF00FFFF00000000FFFF'),
        'Replace': bytes.fromhex('00000090900000000000000000'), 'ReplaceMask': bytes.fromhex('000000FFFF0000000000000000')}]
    # ssd1 (23 Dec 2026, owner: better Samsung SSD support; skip the SSD clean-up at start): in APFS's start thread the second call,
    # spaceman_scan_free_blocks(container, 0, 1), trims all free space (46 to 49 s here). With 0, 0 it returns at once, which is what
    # APFS itself does on a drive without TRIM. The first call (the quick scan that finds the big free areas) and the allocator's refill scan
    # stay; SetApfsTrimTimeout 0 stops those too. Off here: install-xps-efi.command switches it on for the laptop, so sticks still do the clean-up.
    tr = 'XPSSMC: no SSD clean-up at start (rescue USB does it)'
    d['Kernel']['Patch'] = [x for x in d['Kernel'].get('Patch', []) if x.get('Comment') != tr] + [{
        'Arch': 'x86_64', 'Base': '_nx_mount_trim_thread', 'Comment': tr, 'Count': 1, 'Enabled': False, 'Identifier': 'com.apple.filesystems.apfs',
        'Limit': 4096, 'MinKernel': '22.0.0', 'MaxKernel': '25.99.99', 'Skip': 0,
        'Find': bytes.fromhex('31F6BA01000000E80000000085C0742B'), 'Mask': bytes.fromhex('FFFFFFFFFFFFFFFF00000000FFFFFFFF'),
        'Replace': bytes(16), 'ReplaceMask': bytes.fromhex('000000FF000000000000000000000000')}]
    d['Kernel']['Quirks']['SetApfsTrimTimeout'] = -1
    # xps-cj1 (10 Dec 2026, owner: perfect combo jack): AppleALC layout 16 (Dell Precision 5520, the same ALC3266 board
    # family) is layout 28 (vusun123's XPS 9x50) plus the headset microphone (node 0x18 -> mux 0x23 -> ADC 0x08) - output
    # paths, internal microphone and DSP are the same in both (AppleALC Resources/ALC298 layout16/28 XMLs compared).
    # alc-verbs 1 lets Extras/combojack's helper switch the headset type (Realtek COEF) through AppleALC.
    hk = [k for k in d['DeviceProperties']['Add'] if k.lower() == 'pciroot(0x0)/pci(0x1f,0x3)']
    hda = d['DeviceProperties']['Add'].setdefault(hk[0] if hk else 'PciRoot(0x0)/Pci(0x1F,0x3)', {})
    hda['layout-id'] = b'\x10\x00\x00\x00'
    hda['alc-verbs'] = b'\x01\x00\x00\x00'
    # xps-chime1 (16 Dec 2026, owner: the boot chime is quiet and cuts out / in half way): TCSEL to TC0 (Linux
    # azx_init_pci does it on every Intel HDA: snooped DMA, no dropouts) and its own level, -8 dB, kept by NVRAM > Delete
    au = d['UEFI'].setdefault('Audio', {})
    au['ResetTrafficClass'] = True
    au['MaximumGain'] = -15                       # chime4 (owner 17 Dec: another 3-4 dB quieter)
    nva = d['NVRAM']['Add'].setdefault(APPLE, {})
    nva['SystemAudioVolume'] = b'\x2f'
    nva['SystemAudioVolumeDB'] = b'\xf1'
    cw = os.path.join(X, 'chime', 'OCEFIAudio_VoiceOver_Boot.wav')   # chime3: bass for small speakers
    if os.path.isfile(cw):                        # not in the public tree: Finish My EFI.command gets OpenCore's own sounds
        os.makedirs(os.path.join(oc, 'Resources', 'Audio'), exist_ok=True)
        shutil.copy2(cw, os.path.join(oc, 'Resources', 'Audio', 'OCEFIAudio_VoiceOver_Boot.wav'))
    nvd = d['NVRAM'].setdefault('Delete', {}).setdefault(APPLE, [])
    for k in ('SystemAudioVolume', 'SystemAudioVolumeDB'):
        if k not in nvd:
            nvd.append(k)
    # hib12 (22 Dec 2026): hibernation ships off. No hbfx-ahbm in Add; Install XPS EFI's test box sets it as a boot-arg.
    d['NVRAM'].setdefault('Add', {}).get(HBFX_GUID, {}).pop('hbfx-ahbm', None)
    hd = d['NVRAM'].setdefault('Delete', {}).setdefault(HBFX_GUID, [])
    if 'hbfx-ahbm' not in hd:
        hd.append('hbfx-ahbm')
    # bkl1 gate: the READY EFI never carries a Coffee Lake backlight fix, and SSDT-PNLF touches no memory
    bad = [k for k in BKL_KEYS if k in ig] + [a for a in nv['boot-args'].split() if a in ('-igfxblr', '-igfxblt')]
    if bad:
        sys.exit('bkl1: %s in the READY EFI (holds the 9550 backlight at its start-up level)' % ', '.join(bad))
    pn = os.path.join(X, 'ssdt', 'SSDT-PNLF.aml')
    if not os.path.isfile(pn) or b'\x5b\x80' in open(pn, 'rb').read():
        sys.exit('bkl1: ssdt/SSDT-PNLF.aml missing or has an OperationRegion (the 64-bit BAR bug)')
    plistlib.dump(d, open(cp, 'wb'), sort_keys=True)
    import subprocess                              # wifi6k: one config, every Wi-Fi driver choice (default unchanged)
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'wifi6', 'xps_wifi_fold.py'), cp, kx])
    if r.returncode:
        sys.exit('wifi6k: the Wi-Fi fold failed')
    cfgd = plistlib.load(open(cp, 'rb'))           # esp3: choices not enabled live only in Extras/kexts/wifi6
    on = {e.get('BundlePath', '').split('/')[0] for e in cfgd['Kernel']['Add'] if e.get('Enabled')}
    for k in w6k:
        if k not in on and os.path.isdir(os.path.join(kx, k)):
            shutil.rmtree(os.path.join(kx, k))
            print('esp3: %s only in Extras/kexts/wifi6 (not enabled in this config)' % k)
    mus = os.path.join(X, 'thirdparty', 'music')   # music1: XPSMusicFix, off until picked, before the CASync entries
    for ln in open(os.path.join(mus, 'PINS.sha256')):
        if hashlib.sha256(open(os.path.join(mus, ln.split(None, 1)[1].strip()), 'rb').read()).hexdigest() != ln.split()[0]:
            sys.exit('music1: %s does not match PINS.sha256' % ln.split(None, 1)[1].strip())
    cfgd['Kernel']['Add'] = [e for e in cfgd['Kernel']['Add'] if e.get('BundlePath') != 'XPSMusicFix.kext']
    shutil.rmtree(os.path.join(kx, 'XPSMusicFix.kext'), ignore_errors=True)
    shutil.copytree(os.path.join(mus, 'XPSMusicFix.kext'), os.path.join(kx, 'XPSMusicFix.kext'))
    cfgd['Kernel']['Add'].append({'Arch': 'x86_64', 'BundlePath': 'XPSMusicFix.kext', 'Comment': 'Apple Music plays in software (off until picked in Install XPS EFI)',
                                  'Enabled': False, 'ExecutablePath': 'Contents/MacOS/XPSMusicFix', 'MaxKernel': '25.99.99',
                                  'MinKernel': '25.0.0', 'PlistPath': 'Contents/Info.plist'})
    plistlib.dump(cfgd, open(cp, 'wb'), sort_keys=True)
    cas = os.path.join(X, 'thirdparty', 'casync')  # casync3: smoother window animations, macOS 26; must stay last in Kernel > Add
    if os.path.isdir(cas):
        pins = {ln.split(None, 1)[1].strip(): ln.split()[0] for ln in open(os.path.join(cas, 'PINS.sha256')) if ln.strip()}
        for rel in pins:
            if hashlib.sha256(open(os.path.join(cas, rel), 'rb').read()).hexdigest() != pins[rel]:
                sys.exit('casync3: %s does not match PINS.sha256' % rel)
        for k in ('CASyncXPS', 'CASyncFix', 'SharedCacheWire'):
            if 'Contents/MacOS/%s' % k not in ' '.join(pins):
                sys.exit('casync3: %s.kext is not pinned' % k)
            cfgd['Kernel']['Add'] = [e for e in cfgd['Kernel']['Add'] if e.get('BundlePath') != k + '.kext']
            if os.path.isdir(os.path.join(kx, k + '.kext')):
                shutil.rmtree(os.path.join(kx, k + '.kext'))
        shutil.copytree(os.path.join(cas, 'CASyncXPS.kext'), os.path.join(kx, 'CASyncXPS.kext'), symlinks=True)
        cfgd['Kernel']['Add'].append({'Arch': 'x86_64', 'BundlePath': 'CASyncXPS.kext', 'Comment': 'Smoother window animations, live contents (keep last; off until picked in Install XPS EFI)',
                                      'Enabled': False, 'ExecutablePath': 'Contents/MacOS/CASyncXPS', 'MaxKernel': '25.99.99',
                                      'MinKernel': '25.0.0', 'PlistPath': 'Contents/Info.plist'})
        plistlib.dump(cfgd, open(cp, 'wb'), sort_keys=True)
        print('casync3: CASyncXPS.kext last in Kernel > Add, off')
    si = os.path.join(HERE, 'sd-icons')            # sdicons1 (owner 16 Dec): Tahoe-style SD card picker icons
    r = subprocess.run([sys.executable, '-I', os.path.join(si, 'install_sd_icons.py'), os.path.dirname(cp)])
    if r.returncode:
        sys.exit('sdicons1: could not add the SD card picker icons')
    # Extras
    ex = os.path.join(X, 'build', 'Extras')
    if os.path.exists(ex):
        shutil.rmtree(ex)
    os.makedirs(ex)
    for k in ('XPSSMC.app', 'XPSSMC.prefPane', 'Install XPS EFI.app', 'Collect Logs.app', 'Legacy Software Update.app'):   # extras7f
        if os.path.isdir(os.path.join(OUT, k)):
            shutil.copytree(os.path.join(OUT, k), os.path.join(ex, k), symlinks=True)
    for f in ('install-xps-extras.command', 'install-xps-efi.command', 'collect-xps-logs.command',
              'xps-test.command', 'xps-fbdump.command', 'xps-set.sh'):     # 25 Nov 2026: one-variable-per-restart flicker / ALC298 tests
        shutil.copy2(os.path.join(HERE, f), ex)
    for f in ('update-old-macos.command', 'machine-kind.sh', 'install-extra-apps.command', 'extra-apps-catalog.txt', 'Set Up Permissions.command'):      # extras7f: Legacy Software Update's script
        shutil.copy2(os.path.join(X, 'prebuilt', 'extras', f), ex)
    # what install-xps-efi.command installs: kexts (release / debug) and OpenCore 1.0.9 ebea824 DEBUG / RELEASE files
    for v, src in (('release', OUT), ('debug', os.path.join(OUT, 'debug'))):
        for k in ('RealtekCardReader.kext', 'XPSSMC.kext'):
            if not os.path.isdir(os.path.join(src, k)):
                sys.exit('missing %s/%s - run build-xps.command' % (src, k))
            shutil.copytree(os.path.join(src, k), os.path.join(ex, 'kexts', v, k))
    shutil.copytree(os.path.join(kx, 'RealtekCardReaderFriend.kext'), os.path.join(ex, 'kexts', 'release', 'RealtekCardReaderFriend.kext'))
    if os.path.isdir(ps2):
        shutil.copytree(ps2, os.path.join(ex, 'kexts', 'release', 'VoodooPS2Controller.kext'), symlinks=True)
    for v in ('release', 'debug'):                # kx16: both flavours; Install XPS EFI picks by install type
        for k in KX16:
            shutil.copytree(os.path.join(X, 'thirdparty', 'dortania-1216', v, k + '.kext'),
                            os.path.join(ex, 'kexts', v, k + '.kext'), symlinks=True)
    for k in ('BlueToolFixup.kext', 'NVMeFix.kext'):   # flav2: their debug builds, for Troubleshooting
        shutil.copytree(os.path.join(X, 'thirdparty', 'flav2-debug', k), os.path.join(ex, 'kexts', 'debug', k), symlinks=True)
    for tp, k in TP_KEXTS:                         # bt1
        if os.path.isdir(os.path.join(X, 'thirdparty', tp, k)):
            shutil.copytree(os.path.join(X, 'thirdparty', tp, k), os.path.join(ex, 'kexts', 'release', k), symlinks=True)
            print('%s: %s (%s)' % (k, sha(os.path.join(kx, k, 'Contents', 'MacOS', k[:-5])), tp))
    for k in w6k:                                  # wifi6k: install-xps-efi copies these for a picked driver
        shutil.copytree(os.path.join(w6, k), os.path.join(ex, 'kexts', 'wifi6', k), symlinks=True)
    # airdrop3, lean1: off with the defaults (AirDrop, Bluetooth power saving), so they wait in Extras for the other choices
    for k in ('AirportItlwm_Tahoe.kext', 'IntelBluetoothFirmware.kext'):
        if k in w6k:
            sys.exit('airdrop3: thirdparty/wifi6 has an %s too' % k)
        if k not in on and os.path.isdir(os.path.join(kx, k)):
            os.makedirs(os.path.join(ex, 'kexts', 'wifi6'), exist_ok=True)
            shutil.move(os.path.join(kx, k), os.path.join(ex, 'kexts', 'wifi6', k))
            print('airdrop3: %s only in Extras/kexts/wifi6 (not enabled in this config)' % k)
    shutil.copytree(os.path.join(mus, 'XPSMusicFix.kext'), os.path.join(ex, 'kexts', 'music', 'XPSMusicFix.kext'))   # music1
    shutil.copytree(os.path.join(mus, 'debug'), os.path.join(ex, 'kexts', 'music', 'debug'))   # flav2
    shutil.copytree(os.path.join(mus, 'source'), os.path.join(ex, 'kexts', 'music', 'source'))
    shutil.copy(os.path.join(mus, 'LICENSE-XPSMusicFix.txt'), os.path.join(ex, 'kexts', 'music'))
    nvk = os.path.join(X, 'thirdparty', 'nvmefix-xps')   # ssd2: only Install XPS EFI switches it on; this EFI keeps NVMeFix 1.1.4
    shutil.copytree(nvk, os.path.join(ex, 'kexts', 'nvme'), symlinks=True)
    if os.path.isdir(cas):                         # casync3: install-xps-efi copies the picked ones
        for k in ('CASyncXPS.kext', 'CASyncFix.kext', 'SharedCacheWire.kext'):
            shutil.copytree(os.path.join(cas, k), os.path.join(ex, 'kexts', 'casync', k), symlinks=True)
        shutil.copytree(os.path.join(cas, 'debug'), os.path.join(ex, 'kexts', 'casync', 'debug'), symlinks=True)   # flav2
        shutil.copy2(os.path.join(cas, 'PRIVATE-DO-NOT-PUBLISH.txt'), os.path.join(ex, 'kexts', 'casync'))
    for sub in ('addons', 'addons-private'):       # addons1: test add-ons, off until picked in Install XPS EFI; the private half only where its folder is
        ad = os.path.join(X, 'thirdparty', sub)
        if not os.path.isdir(ad):
            if sub == 'addons':
                sys.exit('addons1: thirdparty/addons is missing')
            continue
        pins = {ln.split(None, 1)[1].strip(): ln.split()[0] for ln in open(os.path.join(ad, 'PINS.sha256')) if ln.strip()}
        for rel in pins:
            if hashlib.sha256(open(os.path.join(ad, rel), 'rb').read()).hexdigest() != pins[rel]:
                sys.exit('addons1: %s/%s does not match PINS.sha256' % (sub, rel))
        have = {os.path.relpath(os.path.join(d, f), ad) for d, _, fs in os.walk(ad) for f in fs if f not in ('PINS.sha256', '.DS_Store') and not f.startswith('._')}
        if have != set(pins):
            sys.exit('addons1: %s has files that are not pinned: %s' % (sub, ', '.join(sorted(have ^ set(pins)))))
        os.makedirs(os.path.join(ex, 'kexts', 'addons'), exist_ok=True)
        os.makedirs(os.path.join(ex, 'addons'), exist_ok=True)
        for k in sorted(os.listdir(ad)):
            if k.endswith('.kext'):
                shutil.copytree(os.path.join(ad, k), os.path.join(ex, 'kexts', 'addons', k), symlinks=True)
            elif k.endswith('.zip'):
                shutil.copy2(os.path.join(ad, k), os.path.join(ex, 'addons'))
            elif k not in ('PINS.sha256', '.DS_Store') and not k.startswith('._'):
                shutil.copy2(os.path.join(ad, k), os.path.join(ex, 'kexts', 'addons'))
    bw = os.path.join(X, 'build', 'btw', 'IntelBTWakeFix.kext')   # btw1: built by build-xps.command from thirdparty/addons-src; not there when that failed
    if os.path.isfile(os.path.join(bw, 'Contents', 'MacOS', 'IntelBTWakeFix')):
        os.makedirs(os.path.join(ex, 'kexts', 'addons'), exist_ok=True)
        shutil.copytree(bw, os.path.join(ex, 'kexts', 'addons', 'IntelBTWakeFix.kext'), symlinks=True)
        for k in ('LICENSE-IntelBTWakeFix.txt', 'SOURCE-IntelBTWakeFix.txt'):
            shutil.copy2(os.path.join(X, 'thirdparty', 'addons-src', k), os.path.join(ex, 'kexts', 'addons'))
    rf = os.path.join(X, 'thirdparty', 'rc6fix')   # rc6fix1: XPSRC6Fix, ours, prebuilt and pinned; a test add-on (install-xps-efi.command adds its entry)
    if not os.path.isfile(os.path.join(rf, 'PINS.sha256')):
        sys.exit('rc6fix1: thirdparty/rc6fix is missing')
    for ln in open(os.path.join(rf, 'PINS.sha256')):
        if ln.strip() and hashlib.sha256(open(os.path.join(rf, ln.split(None, 1)[1].strip()), 'rb').read()).hexdigest() != ln.split()[0]:
            sys.exit('rc6fix1: %s does not match PINS.sha256' % ln.split(None, 1)[1].strip())
    os.makedirs(os.path.join(ex, 'kexts', 'addons'), exist_ok=True)
    shutil.copytree(os.path.join(rf, 'XPSRC6Fix.kext'), os.path.join(ex, 'kexts', 'addons', 'XPSRC6Fix.kext'), symlinks=True)
    shutil.copy2(os.path.join(rf, 'LICENSE-XPSRC6Fix.txt'), os.path.join(ex, 'kexts', 'addons'))
    tf = os.path.join(X, 'thirdparty', 'tbwake')   # tbwake1: XPSTBWake, ours, prebuilt and pinned; a test add-on that ships off (install-xps-efi.command adds its entry)
    if not os.path.isfile(os.path.join(tf, 'PINS.sha256')):
        sys.exit('tbwake1: thirdparty/tbwake is missing')
    for ln in open(os.path.join(tf, 'PINS.sha256')):
        if ln.strip() and hashlib.sha256(open(os.path.join(tf, ln.split(None, 1)[1].strip()), 'rb').read()).hexdigest() != ln.split()[0]:
            sys.exit('tbwake1: %s does not match PINS.sha256' % ln.split(None, 1)[1].strip())
    shutil.copytree(os.path.join(tf, 'XPSTBWake.kext'), os.path.join(ex, 'kexts', 'addons', 'XPSTBWake.kext'), symlinks=True)
    shutil.copy2(os.path.join(tf, 'LICENSE-XPSTBWake.txt'), os.path.join(ex, 'kexts', 'addons'))
    shutil.copy2(os.path.join(HERE, 'wifi6', 'xps-devopt.sh'), ex)
    shutil.copy2(os.path.join(HERE, 'wifi6', 'EXTRAS.tsv'), ex)   # wx1: xps-devopt.sh and the installer read it from here
    os.chmod(os.path.join(ex, 'EXTRAS.tsv'), 0o644)
    shutil.copy2(os.path.join(HERE, 'wifi6', 'CARDS.tsv'), ex)    # cards1: xps-devopt.sh reads the card list beside itself
    os.chmod(os.path.join(ex, 'CARDS.tsv'), 0o644)
    for k in sorted(os.listdir(w6)) if os.path.isdir(w6) else []:   # ax3: licence texts and our source changes go with the kexts
        if k.startswith('LICENSE-') or k.endswith('.patch'):
            shutil.copy2(os.path.join(w6, k), os.path.join(ex, 'kexts', 'wifi6', k))
    os.chmod(os.path.join(ex, 'xps-devopt.sh'), 0o755)
    shutil.copytree(si, os.path.join(ex, 'sd-icons'),    # sdicons1: install-xps-efi copies icons/ to the partition
                    ignore=shutil.ignore_patterns('__pycache__', '*.png', 'make_sd_icons.py', 'sd-flavour.sh'))
    shutil.copy2(os.path.join(si, 'sd-flavour.sh'), ex)
    os.chmod(os.path.join(ex, 'sd-flavour.sh'), 0o755)
    shutil.copytree(os.path.join(X, 'opencore'), os.path.join(ex, 'opencore'), ignore=shutil.ignore_patterns('ocvalidate*'))
    cfgd = plistlib.load(open(os.path.join(oc, 'config.plist'), 'rb'))   # esp4: big Tools with no enabled entry -> Extras
    ton = {e.get('Path') for e in cfgd.get('Misc', {}).get('Tools', []) if e.get('Enabled')}
    td = os.path.join(oc, 'Tools')
    for f in sorted(os.listdir(td)) if os.path.isdir(td) else []:
        fp = os.path.join(td, f)
        if os.path.isfile(fp) and f not in ton and os.path.getsize(fp) >= 524288:
            os.makedirs(os.path.join(ex, 'efi-tools-off'), exist_ok=True)
            shutil.move(fp, os.path.join(ex, 'efi-tools-off', f))
            print('esp4: Tools/%s -> Extras/efi-tools-off (its Misc > Tools entry is off)' % f)
    lean = os.path.join(HERE, 'check_efi_lean.py')   # esp3: nothing big on the EFI that the config doesn't enable
    if subprocess.call([sys.executable, '-I', lean, os.path.dirname(os.path.dirname(oc))]) != 0:
        sys.exit('esp3: check_efi_lean.py failed (see above)')
    ovs = os.path.join(X, 'opencore', '1.0.9-81e1206', 'ocvalidate')   # ocv1 (1530l): Extras/ocvalidate/<OCver>/ocvalidate
    if not os.path.isfile(ovs):
        sys.exit('ocv1: missing XPSSMC/opencore/1.0.9-81e1206/ocvalidate')
    import subprocess
    ovd = os.path.join(ex, 'ocvalidate', '1.0.9')
    os.makedirs(ovd, exist_ok=True)
    if subprocess.call(['lipo', ovs, '-thin', 'x86_64', '-output', os.path.join(ovd, 'ocvalidate')],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        shutil.copy2(ovs, os.path.join(ovd, 'ocvalidate'))   # not universal / no lipo: as shipped
    os.chmod(os.path.join(ovd, 'ocvalidate'), 0o755)
    print('ocv1: Extras/ocvalidate/1.0.9/ocvalidate %s' % sha(os.path.join(ovd, 'ocvalidate')))
    if not os.path.isfile(os.path.join(X, 'net', 'netfetch.sh')):   # netx1: modern HTTPS for the Extras scripts
        sys.exit('netx1: missing XPSSMC/net/netfetch.sh')
    shutil.copytree(os.path.join(X, 'net'), os.path.join(ex, 'net'), symlinks=True)
    if os.path.isdir(os.path.join(X, 'chime')):
        shutil.copytree(os.path.join(X, 'chime'), os.path.join(ex, 'chime'))   # chime3: install-xps-efi copies it
    if acpi_new:                                   # install-xps-efi.command puts these into EFI/OC/ACPI
        os.makedirs(os.path.join(ex, 'acpi'))
        for f in acpi_new:
            shutil.copy2(os.path.join(ssdt, f), os.path.join(ex, 'acpi', f))
    if os.path.isfile(xb):                           # install-xps-efi.command puts it into EFI/OC/Tools
        os.makedirs(os.path.join(ex, 'tools'))
        shutil.copy2(xb, os.path.join(ex, 'tools', 'XPSBios.efi'))
    os.makedirs(os.path.join(ex, 'tools'), exist_ok=True)
    shutil.copy2(ld, os.path.join(ex, 'tools', 'LaptopDump.efi'))
    os.makedirs(os.path.join(ex, 'drivers'), exist_ok=True)   # autodump1: only Install XPS EFI's switch puts it on an EFI
    shutil.copy2(os.path.join(X, 'uefi', 'laptopdump', 'LaptopDumpXPS.efi'), os.path.join(ex, 'drivers', 'LaptopDumpXPS.efi'))
    shutil.copy2(os.path.join(X, 'uefi', 'xpsunlock', 'XPSUnlock.efi'), os.path.join(ex, 'drivers', 'XPSUnlock.efi'))   # uv2: Install XPS EFI puts it on with the undervolt
    # hib12: the hibernation scripts (install-xps-efi.command installs them); no hibernate-policy daemon any more
    pw = os.path.join(HERE, 'hibernate')
    for f in ('hibmode.sh', 'xps-hibtest.sh', 'org.xpssmc.hibtest.plist'):
        if not os.path.isfile(os.path.join(pw, f)):
            sys.exit('missing tools/hibernate/' + f)
    shutil.copytree(pw, os.path.join(ex, 'hibernate'))
    for root, dirs, files in os.walk(ex):
        for f in files + dirs:
            if 'hibernate-policy' in f:
                sys.exit('hib12: %s must not ship' % os.path.join(root, f))
    # xps-cj1: the headphone jack helper (build-xps.command builds it; install-xps-extras.command installs it)
    cj = os.path.join(OUT, 'combojack')
    for f in ('xps-combojack', 'org.xpssmc.combojack.plist'):
        if not os.path.isfile(os.path.join(cj, f)):
            sys.exit('missing build/out/combojack/' + f + ' - run build-xps.command')
    shutil.copytree(cj, os.path.join(ex, 'combojack'))
    # uv1: the voltage and power limit helper, the same way
    uv = os.path.join(OUT, 'undervolt')
    for f in ('xps-undervolt', 'org.xpssmc.undervolt.plist'):
        if not os.path.isfile(os.path.join(uv, f)):
            sys.exit('missing build/out/undervolt/' + f + ' - run build-xps.command')
    shutil.copytree(uv, os.path.join(ex, 'undervolt'))
    # color1 (owner 17 Dec): the 9550 4K panel's colour profiles (install-xps-extras puts them in /Library/ColorSync)
    col = os.path.join(X, 'color')
    os.makedirs(os.path.join(ex, 'color'))
    for f in ('XPS9550-4K-Colour-LCD.icc', 'XPS9550-4K-MacBook-6500K.icc', 'XPS9550-4K-Warm-5800K.icc',
              'XPS9550-4K-D50-5000K.icc', 'XPS9550-4K-Night-4500K.icc',
              # color2 (owner 17 Dec): photography and film targets
              'XPS9550-4K-Photo-D65-Lstar.icc', 'XPS9550-4K-PrintProof-D50-Lstar.icc',
              'XPS9550-4K-Studio-D55.icc', 'XPS9550-4K-Prepress-D50-1.8.icc', 'XPS9550-4K-Film-Rec709-BT1886.icc'):
        if not os.path.isfile(os.path.join(col, f)):
            sys.exit('missing color/' + f + ' (run color/make-xps-profiles.py)')
        shutil.copy2(os.path.join(col, f), os.path.join(ex, 'color', f))
    readme = os.path.join(X, 'README-XPSSMC.txt')
    # zip
    if os.path.lexists(ZIP):   # noqzip1 (23 Dec): a new file, so no xattr of the old zip (a download mark) survives
        os.remove(ZIP)
    z = zipfile.ZipFile(ZIP, 'w', zipfile.ZIP_DEFLATED)

    # 2.8.8 (owner, 26 Nov 2026: the ready zips must open in old OS X's Archive Utility): every folder gets its own
    # entry before anything inside it, no Zip64 (tools/zipcompat.py in the Acer project checks it), links as files
    seen = set()

    def adddir(a):
        parts = a.split('/')
        for i in range(1, len(parts) + 1):
            dn = '/'.join(parts[:i]) + '/'
            if dn not in seen:
                seen.add(dn)
                zi = zipfile.ZipInfo(dn, time.localtime()[:6])
                zi.external_attr = (stat.S_IFDIR | 0o755) << 16 | 0x10
                zi.compress_type = zipfile.ZIP_STORED
                z.writestr(zi, b'')

    def addtree(base, arc):
        for root, dirs, files in os.walk(base):
            dirs.sort()
            rel = os.path.relpath(root, base)
            adddir(arc if rel == '.' else arc + '/' + rel.replace(os.sep, '/'))
            for f in sorted(files):
                p = os.path.join(root, f)
                a = os.path.join(arc, os.path.relpath(p, base))
                zi = zipfile.ZipInfo(a, time.localtime(os.path.getmtime(p))[:6])
                mode = os.stat(p).st_mode
                if f.endswith('.command') or '/MacOS/' in p.replace(os.sep, '/'):
                    mode |= 0o755
                mode = (mode | 0o644) & ~0o022           # 1210h: everyone can read (a 0600 Info.plist kept the pane from loading)
                zi.external_attr = (stat.S_IFREG | (mode & 0o777)) << 16
                zi.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(zi, open(p, 'rb').read())
    addtree(DST, 'EFI')
    addtree(ex, 'Extras')
    um = os.path.join(OUT, 'USB Installer Maker')  # usb1: beside EFI and Extras, which it puts on the stick
    for f in ('install-efi.command', 'make-installer-usb.command', 'USB Installer Maker.app/Contents/MacOS/USBInstallerMaker'):
        if not os.path.isfile(os.path.join(um, f)):
            sys.exit('usb1: missing build/out/USB Installer Maker/' + f + ' - run build-xps.command')
    addtree(um, 'USB Installer Maker')
    if os.path.exists(readme):
        zi = zipfile.ZipInfo('README-XPSSMC.txt', time.localtime(os.path.getmtime(readme))[:6])
        zi.external_attr = (stat.S_IFREG | 0o644) << 16
        zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, open(readme, 'rb').read())
    rel = os.path.join(HERE, 'release-extras')    # first-steps text, the helper, credits and licences: top of the download
    for f in sorted(os.listdir(rel)) if os.path.isdir(rel) else []:
        p = os.path.join(rel, f)
        if os.path.isdir(p):
            addtree(p, f)
        elif not f.startswith('.'):
            zi = zipfile.ZipInfo(f, time.localtime(os.path.getmtime(p))[:6])
            zi.external_attr = (stat.S_IFREG | (0o755 if f.endswith('.command') else 0o644)) << 16
            zi.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(zi, open(p, 'rb').read())
    z.close()
    print('EFI: RealtekCardReader %s (%s), XPSSMC (%s), boot-args "%s"' % (
        rver, sha(os.path.join(kx, 'RealtekCardReader.kext', 'Contents', 'MacOS', 'RealtekCardReader')),
        sha(os.path.join(kx, 'XPSSMC.kext', 'Contents', 'MacOS', 'XPSSMC')), nv['boot-args']))
    for f in acpi_new:
        print('ACPI: %s (%s)' % (f, sha(os.path.join(oc, 'ACPI', f))))
    pk = os.path.join(kx, 'VoodooPS2Controller.kext', 'Contents', 'PlugIns', 'VoodooPS2Keyboard.kext', 'Contents', 'MacOS', 'VoodooPS2Keyboard')
    if os.path.exists(pk):
        print('VoodooPS2Keyboard: %s (%s)' % (sha(pk), 'DEBUG' if b'genADB' in open(pk, 'rb').read() else 'RELEASE'))
    print('Tools: LaptopDump.efi (%s), entry "%s" Auxiliary; iGPU rps-control %s' % (
        sha(os.path.join(oc, 'Tools', 'LaptopDump.efi')), LAPTOPDUMP_ENTRY['Name'], ig['rps-control'].hex()))
    print('zip: %s  sha256 %s' % (ZIP, sha(ZIP)))


if __name__ == '__main__':
    main()
