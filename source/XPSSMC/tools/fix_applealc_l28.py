#!/usr/bin/env python3
# fix_applealc_l28.py <old Info.plist> <AppleALC.kext> [...]: carries the XPS's own ALC298 layout 28 entry (vusun123,
# CodecID 283902616) from the 20 Nov AppleALC into fresh AppleALC builds (release AND debug): the pin config with the
# 0x18 / 0x1a microphone pins, WakeConfigData and WakeVerbReinit (the jack after wake). Idempotent.
import plistlib, sys
old = plistlib.load(open(sys.argv[1], 'rb'))
key = lambda e: (e.get('CodecID'), e.get('LayoutID'))
want = [e for e in old['IOKitPersonalities']['as.vit9696.AppleALC']['HDAConfigDefault'] if key(e) == (283902616, 28)]
assert len(want) == 1, 'old plist: no single ALC298 layout 28 entry'
for k in sys.argv[2:]:
    p = k + '/Contents/Info.plist'
    d = plistlib.load(open(p, 'rb'))
    lst = d['IOKitPersonalities']['as.vit9696.AppleALC']['HDAConfigDefault']
    idx = [i for i, e in enumerate(lst) if key(e) == (283902616, 28)]
    assert len(idx) == 1, k
    lst[idx[0]] = want[0]
    plistlib.dump(d, open(p, 'wb'))
    print('%s: ALC298 layout 28 = the 20 Nov entry' % k)
