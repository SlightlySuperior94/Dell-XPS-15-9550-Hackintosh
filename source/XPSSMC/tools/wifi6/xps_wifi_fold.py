#!/usr/bin/env python3
"""xps-wifi6 build-time fold (16 Dec 2026). Puts every XPS Wi-Fi driver choice into ONE config, Acer devopts style:
each choice's Kernel > Add entries carry " [opt wlmode=<modes>]" at the end of Comment; the installer turns on the
ones for the picked mode (xps-devopt.sh). Default stays "standard" = the config exactly as shipped today.
usage: python3 -I xps_wifi_fold.py <EFI/OC/config.plist> <EFI/OC/Kexts>
A choice whose kexts are not in <Kexts> is left out (printed); the installer then does not offer it.
Idempotent: a second run changes nothing."""
import os, plistlib, sys

cfg, kdir = sys.argv[1], sys.argv[2].rstrip('/')
G = '7C436110-AB2A-4BBB-A880-FE41995C9F82'
with open(cfg, 'rb') as f:
    d = plistlib.load(f)
add = d['Kernel']['Add']

def tag(e, modes):
    c = e.get('Comment', '')
    if ' [opt wlmode=' in c:                       # brcm-1: an older tag gets the new mode list
        c = c[:c.index(' [opt wlmode=')]
    e['Comment'] = (c + ' [opt wlmode=%s]' % modes).strip()

RETAG = {'AirportItlwm.kext': 'standard', 'AirportItlwm_Tahoe.kext': 'standard',
         'IntelBTPatcher.kext': 'standard', 'BlueToolFixup.kext': 'standard,airdrop,brcm,brcmtb',
         'IntelBluetoothFirmware.kext': 'standard,airdrop,eric'}   # brcm-1: off with a Broadcom card
for e in add:
    if e['BundlePath'] in RETAG:
        tag(e, RETAG[e['BundlePath']])

# (bundle, min, max, mode, insert after, comment)
NEW = [
    ('BTLEAdvFixup_Sequoia.kext', '24.2.0', '24.99.99', 'airdrop', 'BlueToolFixup.kext', 'ForbiddenItlwm BLE fixup, Sequoia build'),
    ('BTLEAdvFixup_Tahoe.kext', '25.0.0', '25.99.99', 'airdrop', 'BlueToolFixup.kext', 'ForbiddenItlwm BLE fixup, Tahoe build'),
    ('BlueToolFixup_Eric.kext', '21.0.0', '', 'eric', 'BlueToolFixup.kext', 'Eric-BlueToolFixup 2.8.1'),
    ('ForbiddenItlwm_Sequoia.kext', '24.2.0', '24.99.99', 'airdrop', 'AirportItlwm_Tahoe.kext', 'ForbiddenItlwm 0.7.0-beta.4 Sequoia'),
    ('ForbiddenItlwm_Tahoe.kext', '25.0.0', '25.99.99', 'airdrop', 'AirportItlwm_Tahoe.kext', 'ForbiddenItlwm 0.7.0-beta.4 Tahoe'),
    ('EricItlwm_Sequoia.kext', '24.2.0', '24.99.99', 'eric', 'AirportItlwm_Tahoe.kext', 'Eric-AirportItlwm FIX31-20261109 Sequoia'),
    ('EricItlwm_Tahoe.kext', '25.0.0', '25.99.99', 'eric', 'AirportItlwm_Tahoe.kext', 'Eric-AirportItlwm FIX31-20261109 Tahoe'),
    # brcm-1 (17 Dec): Broadcom cards, rootless. Order matters: Lilu (first in the config) > AirportBrcmFixup >
    # its injectors > SimpleBCM; for brcmtb IOSkywalkFamily > IO80211FamilyLegacy > AirPortBrcmNIC > WiFiTahoeBridge;
    # Bluetooth BrcmFirmwareData > BrcmPatchRAM3 (the injector only up to 11, BlueToolFixup from 12).
    ('AirportBrcmFixup.kext', '', '', 'brcm,brcmtb', 'EricItlwm_Tahoe.kext', 'AirportBrcmFixup 2.2.2 (Lilu): Broadcom country, ASPM and ids'),
    ('AirportBrcmFixup.kext/Contents/PlugIns/AirPortBrcm4360_Injector.kext', '', '19.99.99', 'brcm,brcmtb', 'EricItlwm_Tahoe.kext', 'AirportBrcmFixup injector, up to 10.15'),
    ('AirportBrcmFixup.kext/Contents/PlugIns/AirPortBrcmNIC_Injector.kext', '20.0.0', '25.99.99', 'brcm,brcmtb', 'EricItlwm_Tahoe.kext', 'AirportBrcmFixup injector: BCM4352 43b1 and friends on AirPortBrcmNIC'),
    ('SimpleBCM.kext', '23.0.0', '25.99.99', 'brcm', 'EricItlwm_Tahoe.kext', 'SimpleBCM 1.2.1 (laobamac): Broadcom Wi-Fi and AirDrop on 14-26, rootless; native IOSkywalkFamily stays'),
    ('IOSkywalkFamily.kext', '25.0.0', '25.99.99', 'brcmtb', 'EricItlwm_Tahoe.kext', 'IOSkywalkFamily (OCLP 3.0 payload) for WiFiTahoeBridge; the native one is blocked on 26'),
    ('IO80211FamilyLegacy.kext', '25.0.0', '25.99.99', 'brcmtb', 'EricItlwm_Tahoe.kext', 'IO80211FamilyLegacy (OCLP 3.0 payload) for WiFiTahoeBridge'),
    ('AirPortBrcmNIC-Tahoe.kext', '25.0.0', '25.99.99', 'brcmtb', 'EricItlwm_Tahoe.kext', 'AirPortBrcmNIC-Tahoe (OCLP 3.0 payload) for WiFiTahoeBridge'),
    ('WiFiTahoeBridge.kext', '25.0.0', '25.99.99', 'brcmtb', 'EricItlwm_Tahoe.kext', 'WiFiTahoeBridge 0.3.0 (Lilu): Broadcom Wi-Fi and AirDrop on 26 without root patches'),
    ('BrcmFirmwareData.kext', '', '', 'brcm,brcmtb', 'EricItlwm_Tahoe.kext', 'BrcmPatchRAM 2.7.3 firmware store for Broadcom Bluetooth'),
    ('BrcmPatchRAM3.kext', '19.0.0', '', 'brcm,brcmtb', 'EricItlwm_Tahoe.kext', 'BrcmPatchRAM3 2.7.3: Broadcom Bluetooth firmware upload'),
    ('BrcmBluetoothInjector.kext', '19.0.0', '20.99.99', 'brcm,brcmtb', 'EricItlwm_Tahoe.kext', 'BrcmBluetoothInjector 2.7.3 (10.15-11; BlueToolFixup from 12)'),
]
# brcm-1: Kernel > Block entries per mode (Identifier, min, max, mode, comment)
NEWBLOCK = [('com.apple.iokit.IOSkywalkFamily', '25.0.0', '25.99.99', 'brcmtb',
             'Native IOSkywalkFamily out for WiFiTahoeBridge (OCLP payload one injected)')]
have = {e['BundlePath'] for e in add}
missing = {}
for b, lo, hi, mode, after, com in NEW:
    if b in have:
        continue
    ip = os.path.join(kdir, b, 'Contents', 'Info.plist')
    if not os.path.isfile(ip):
        for m in mode.split(','):
            missing.setdefault(m, []).append(b)
        continue
    with open(ip, 'rb') as f:
        exe = plistlib.load(f).get('CFBundleExecutable', '')
    if exe and not os.path.isfile(os.path.join(kdir, b, 'Contents', 'MacOS', exe)):
        sys.exit('fold: %s names executable %s, which is missing' % (b, exe))
    e = {'Arch': 'x86_64', 'BundlePath': b, 'Comment': com + ' [opt wlmode=%s]' % mode, 'Enabled': False,
         'ExecutablePath': 'Contents/MacOS/' + exe if exe else '', 'MaxKernel': hi, 'MinKernel': lo,
         'PlistPath': 'Contents/Info.plist'}
    group = {after} | {n[0] for n in NEW if n[4] == after}
    pos = [i for i, x in enumerate(add) if x['BundlePath'] in group]
    idx = pos[-1] if pos else len(add) - 1
    add.insert(idx + 1, e)
    have.add(b)

blk = d['Kernel'].setdefault('Block', [])
bhave = {(x.get('Identifier'), x.get('MinKernel')) for x in blk}
for ident, lo, hi, mode, com in NEWBLOCK:
    if (ident, lo) in bhave:
        continue
    blk.append({'Arch': 'x86_64', 'Comment': com + ' [opt wlmode=%s]' % mode, 'Enabled': False, 'Identifier': ident,
                'MaxKernel': hi, 'MinKernel': lo, 'Strategy': 'Exclude'})

# a mode with any kext missing is not offered: drop its half-added entries (an entry shared by several modes loses
# only that mode; with no mode left it goes)
def drop_mode(lst, mode):
    keep = []
    for e in lst:
        c = e.get('Comment', '')
        if ' [opt wlmode=' in c:
            ms = [m for m in c[c.index(' [opt wlmode=') + 13:-1].split(',') if m != mode]
            if not ms and not e.get('Enabled'):
                continue                                  # only this mode's entry: out
            if not ms:                                    # an entry the shipped config uses: keep it as it is
                ms = ['standard']
            e['Comment'] = c[:c.index(' [opt wlmode=')] + ' [opt wlmode=%s]' % ','.join(ms)
        keep.append(e)
    return keep
for mode, bs in missing.items():
    d['Kernel']['Add'] = add = drop_mode(add, mode)
    d['Kernel']['Block'] = blk = drop_mode(blk, mode)
    print('fold: wlmode=%s left out, missing %s' % (mode, ', '.join(bs)))

# extra option btidle (EXTRAS.tsv; btidle2): IntelBluetoothFirmware + IntelBTPatcher 2.5.4 beside the stock ones, off;
# the installer swaps them. Both bundles or neither. Same ranges as the stock entries, no wlmode tag (the installer
# turns them on only with the Standard driver).
BT = [('IntelBluetoothFirmware_254.kext', 'IntelBluetoothFirmware.kext'), ('IntelBTPatcher_254.kext', 'IntelBTPatcher.kext')]
miss = [x for x, _ in BT if not os.path.isfile(os.path.join(kdir, x, 'Contents', 'Info.plist'))]
if miss:
    print('fold: extra btidle left out, missing ' + ', '.join(miss))
else:
    for X, S in BT:
        st = [e for e in add if e['BundlePath'] == S]
        if not st or X in have:
            continue
        with open(os.path.join(kdir, X, 'Contents', 'Info.plist'), 'rb') as f:
            exe = plistlib.load(f).get('CFBundleExecutable', '')
        if exe and not os.path.isfile(os.path.join(kdir, X, 'Contents', 'MacOS', exe)):
            sys.exit('fold: %s names executable %s, which is missing' % (X, exe))
        e = dict(st[0], BundlePath=X, Enabled=False, ExecutablePath='Contents/MacOS/' + exe if exe else '',
                 Comment='lshbluesky %s 2.5.4, Bluetooth idle power saving [opt wx=btidle]' % S[:-5])
        add.insert(add.index(st[0]) + 1, e)
        have.add(X)
    print('fold: extra btidle added')
# ax3: extras btsave and memfix, same way: beside the original, off, same kernel range
for X, S, wx, com in [('BTLEAdvFixup_Tahoe_xps1.kext', 'BTLEAdvFixup_Tahoe.kext', 'btsave', 'BTLEAdvFixup Tahoe + Bluetooth idle power saving'),
                      ('ForbiddenItlwm_Tahoe_xps1.kext', 'ForbiddenItlwm_Tahoe.kext', 'memfix', 'ForbiddenItlwm 0.7.0-beta.4 Tahoe + DMA pool fix'),
                      ('ForbiddenItlwm_Tahoe_xps2.kext', 'ForbiddenItlwm_Tahoe.kext', 'newdrv', 'ForbiddenItlwm 0.8.0-alpha.2 Tahoe')]:
    st = [e for e in add if e['BundlePath'] == S]
    if not st or X in have or not os.path.isfile(os.path.join(kdir, X, 'Contents', 'Info.plist')):
        continue
    with open(os.path.join(kdir, X, 'Contents', 'Info.plist'), 'rb') as f:
        exe = plistlib.load(f).get('CFBundleExecutable', '')
    if not exe or not os.path.isfile(os.path.join(kdir, X, 'Contents', 'MacOS', exe)):
        sys.exit('fold: %s has no executable' % X)
    add.insert(add.index(st[0]) + 1, dict(st[0], BundlePath=X, Enabled=False, ExecutablePath='Contents/MacOS/' + exe,
                                          Comment=com + ' [opt wx=%s]' % wx))
    have.add(X)
    print('fold: extra %s added' % wx)

nv = d['NVRAM']['Add'].setdefault(G, {})
# ax200def (22 Dec): the shipped config is set up for the CARDS.tsv default card; xps-devopt.sh changes it per laptop
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'CARDS.tsv')) as f:
    dc = [r for r in (l.rstrip('\n').split('\t') for l in f if l[0] != '#') if len(r) > 7 and r[5] == '1']
if len(dc) != 1:
    sys.exit('fold: CARDS.tsv needs exactly one default card, has %d' % len(dc))
if nv.get('xps-devices', 'wifi=auto wlmode=standard') in ('wifi=auto wlmode=standard', 'wifi=auto wlmode=airdrop'):   # not a config someone picked for
    d['DeviceProperties']['Add']['PciRoot(0x0)/Pci(0x1C,0x0)/Pci(0x0,0x0)']['model'] = dc[0][1]
    ba = [w for w in nv.get('boot-args', '').split() if not w.startswith('itlwm_he=')]
    if dc[0][4] in ('iwx', 'be'):
        ba.append('itlwm_he=1')
    # airdrop1 (owner 22 Dec): an AX default card ships with the AirDrop driver; same result as xps-devopt.sh wlmode=airdrop
    if dc[0][4] == 'iwx' and 'airdrop' not in missing:
        for e in add + d['Kernel']['Block']:
            c = e.get('Comment', '')
            if ' [opt wlmode=' in c:
                e['Enabled'] = 'airdrop' in c[c.index(' [opt wlmode=') + 13:].rstrip(']').split(',')
            if e.get('BundlePath') in ('AirportItlwm.kext', 'IntelBTPatcher.kext'):   # macOS before 15.2
                e['Enabled'], e['MaxKernel'] = True, '24.1.99'
        own = ['-btleadv', '-btleadvlocalkeys', '-btleadvirklist', '-itlwmwpa3']
        # ax4 (owner 23 Dec): the shipped config has the extras that are on by default, as xps-devopt.sh wx=default would set them
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'EXTRAS.tsv')) as f:
            xr = [r for r in (l.rstrip('\n').split('\t') for l in f if l[0] != '#') if len(r) > 8 and r[6] not in ('', '0')
                  and set(r[4].split(',')) & {'all', 'ax', dc[0][0]} and set(r[5].split(',')) & {'all', 'airdrop'}]
        for r in xr:
            if r[2] == 'arg':
                own.append(r[3].replace('%s', r[6]))
            elif r[0] == 'a2dp':                    # the installer's Bluetooth box
                own.append('-btlfxa2dpcheck')
            bs = r[3].split(',') if r[2] == 'kext' else []
            if not all(b in have for b in bs):
                continue
            for e in add:
                if e['BundlePath'] in bs:
                    e['Enabled'] = True
                elif e['BundlePath'] in [b.rsplit('_', 1)[0] + '.kext' for b in bs]:
                    e['Enabled'] = False
        # cont2: newdrv and memfix stand in for the same driver; with both on by default the newer one runs alone (xps-devopt.sh, ax6)
        if any(e['BundlePath'] == 'ForbiddenItlwm_Tahoe_xps2.kext' and e['Enabled'] for e in add):
            for e in add:
                if e['BundlePath'] == 'ForbiddenItlwm_Tahoe_xps1.kext':
                    e['Enabled'] = False
        # linkpwr on by default: the other half of the row, as xps-devopt.sh sets it (pwl1)
        if '-itlwmaspm' in own:
            own.append('-rtsxl1')
            for n in (0, 1):
                d['DeviceProperties']['Add']['PciRoot(0x0)/Pci(0x1C,0x%d)/Pci(0x0,0x0)' % n]['pci-aspm-default'] = bytes((2, 1, 0, 0))
        own = [w for w in dict.fromkeys(own) if w != 'itlwm_he=1']
        ba = [w for w in ba if w not in own] + own
        nv['xps-devices'] = 'wifi=auto wlmode=airdrop'
    nv['boot-args'] = ' '.join(ba)
    print('fold: default card ' + dc[0][1] + ', driver ' + nv.get('xps-devices', 'wlmode=standard').split('wlmode=')[1])
nv.setdefault('xps-devices', 'wifi=auto wlmode=standard')
dl = d['NVRAM']['Delete'].setdefault(G, [])
if 'xps-devices' not in dl:
    dl.append('xps-devices')

offered = ['standard'] + [m for m in ('airdrop', 'eric', 'brcm', 'brcmtb') if m not in missing]
with open(cfg + '.new', 'wb') as f:
    plistlib.dump(d, f, fmt=plistlib.FMT_XML, sort_keys=True)
os.replace(cfg + '.new', cfg)
print('fold: wlmode offered: ' + ' '.join(offered))
