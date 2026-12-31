#!/usr/bin/env python3
# cpu-epp.py <CPUFriendDataProvider Info.plist> <out dir>  (XPSSMC 2.8.1, build time)
#
# The EFI's CPUFriendDataProvider carries MacBookPro13,3's frequency vectors. In every vector the record "epp" (a 20-byte
# name, then a 4-byte value) is the Energy Performance Preference macOS's X86PlatformPlugin gives the CPU's hardware
# P-states (IA32_HWP_REQUEST bits 31:24). The owner's EFI has 0x00 = maximum performance in all five vectors
# (20 Nov 2026 ioreg). This writes the same Info.plist with only that value changed, one folder per profile, for the
# installer's "CPU" choice; every other byte stays the same (checked).
#   original/      the source, unchanged
#   performance/   0x00 (as the source)
#   balanced/      0x80 (Linux intel_pstate's default, "balance_performance")
#   battery/       0xC0 (Linux "balance_power")
# batpct1 (30 Dec 2026): beside each profile's Info.plist, Info-real.plist = the same with PublishBatteryFactors false in
# IOPlatformPowerProfile. With true, X86PlatformPlugin publishes IOPMBatteryPercentageFactors = 0x5F14 (20, 95) and powerd
# shows 20-95 % as 20-100 %; with false the menu bar shows the charge as it is. Nothing else may differ (checked). Only
# written when the source has the key set to true. Install XPS EFI: Add-ons, "Real battery percentage" (XPSSMC_BATPCT).
import os, plistlib, sys

PROFILES = (('performance', 0x00, 'EPP 0x00: maximum performance (as now)'),
            ('balanced', 0x80, 'EPP 0x80: balanced - faster to idle, cooler, longer on battery'),
            ('battery', 0xC0, 'EPP 0xC0: battery saver - slower to clock up'))
NAME = b'epp' + b'\0' * 17


def records(v):
    i, out = 0, []
    while True:
        j = v.find(NAME, i)
        if j < 0:
            return out
        if j == 0 or not (97 <= v[j - 1] <= 122 or v[j - 1] == 0x5F):   # not the tail of "io_epp..." etc.
            out.append(j + 20)
        i = j + 1


def main():
    src, out = sys.argv[1], sys.argv[2]
    raw = open(src, 'rb').read()
    pl = plistlib.loads(raw)
    pers = pl['IOKitPersonalities']['CPUFriendDataProvider']
    data = pers['cf-frequency-data']
    fd = plistlib.loads(data)
    vecs = fd['IOPlatformPowerProfile']['FrequencyVectors']
    offs = [records(v) for v in vecs]
    if not vecs or any(len(o) != 1 for o in offs):
        sys.exit('cpu-epp.py: expected one "epp" record per vector, found %s' % [len(o) for o in offs])
    now = sorted({int.from_bytes(v[o[0]:o[0] + 4], 'little') for v, o in zip(vecs, offs)})
    print('cpu-epp.py: %d vectors, EPP now %s' % (len(vecs), ', '.join('0x%02x' % x for x in now)))
    os.makedirs(os.path.join(out, 'original'), exist_ok=True)
    open(os.path.join(out, 'original', 'Info.plist'), 'wb').write(raw)
    for name, epp, what in PROFILES:
        nv = []
        for v, o in zip(vecs, offs):
            b = bytearray(v)
            b[o[0]:o[0] + 4] = epp.to_bytes(4, 'little')
            diff = [i for i in range(len(v)) if v[i] != b[i]]
            if any(not (o[0] <= i < o[0] + 4) for i in diff):
                sys.exit('cpu-epp.py: a change outside the epp value')
            nv.append(bytes(b))
        fd2 = dict(fd)
        fd2['IOPlatformPowerProfile'] = dict(fd['IOPlatformPowerProfile'])
        fd2['IOPlatformPowerProfile']['FrequencyVectors'] = nv
        pl2 = plistlib.loads(raw)
        pl2['IOKitPersonalities']['CPUFriendDataProvider']['cf-frequency-data'] = plistlib.dumps(fd2, fmt=plistlib.FMT_XML)
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        # the source's own value: its own bytes, so the installer sees "already this profile"
        open(os.path.join(d, 'Info.plist'), 'wb').write(raw if now == [epp] else plistlib.dumps(pl2, fmt=plistlib.FMT_XML))
        open(os.path.join(d, 'what.txt'), 'w').write(what + '\n')
        chk = plistlib.loads(plistlib.loads(open(os.path.join(d, 'Info.plist'), 'rb').read())['IOKitPersonalities']
                             ['CPUFriendDataProvider']['cf-frequency-data'])['IOPlatformPowerProfile']['FrequencyVectors']
        got = sorted({int.from_bytes(x[o[0]:o[0] + 4], 'little') for x, o in zip(chk, offs)})
        if got != [epp]:
            sys.exit('cpu-epp.py: %s read back %s' % (name, got))
        print('cpu-epp.py: %-11s %s' % (name, what))
        made = plistlib.loads(open(os.path.join(d, 'Info.plist'), 'rb').read())   # batpct1
        inner = plistlib.loads(made['IOKitPersonalities']['CPUFriendDataProvider']['cf-frequency-data'])
        if inner['IOPlatformPowerProfile'].get('PublishBatteryFactors') is not True:
            print('cpu-epp.py: %-11s no PublishBatteryFactors = true in the source, so no Info-real.plist' % name)
            continue
        inner['IOPlatformPowerProfile'] = dict(inner['IOPlatformPowerProfile'], PublishBatteryFactors=False)
        made['IOKitPersonalities']['CPUFriendDataProvider']['cf-frequency-data'] = plistlib.dumps(inner, fmt=plistlib.FMT_XML)
        open(os.path.join(d, 'Info-real.plist'), 'wb').write(plistlib.dumps(made, fmt=plistlib.FMT_XML))
        a = plistlib.loads(open(os.path.join(d, 'Info.plist'), 'rb').read())
        b = plistlib.loads(open(os.path.join(d, 'Info-real.plist'), 'rb').read())
        ia = plistlib.loads(a['IOKitPersonalities']['CPUFriendDataProvider'].pop('cf-frequency-data'))
        ib = plistlib.loads(b['IOKitPersonalities']['CPUFriendDataProvider'].pop('cf-frequency-data'))
        if ia['IOPlatformPowerProfile'].pop('PublishBatteryFactors') is not True or ib['IOPlatformPowerProfile'].pop('PublishBatteryFactors') is not False \
                or a != b or ia != ib:
            sys.exit('cpu-epp.py: %s/Info-real.plist differs in more than PublishBatteryFactors' % name)
        print('cpu-epp.py: %-11s + Info-real.plist (the real battery percentage)' % name)


main()
