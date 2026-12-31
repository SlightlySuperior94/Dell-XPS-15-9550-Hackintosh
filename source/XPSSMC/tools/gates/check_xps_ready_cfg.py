#!/usr/bin/env python3
"""check_xps_ready_cfg.py <config.plist>: the XPS READY config must keep render standby OFF (boot-args has
forceRenderStandby=0, gfx7b 17 Dec: wake hangs with it on), rps-control AQAAAA== (on, 18 Dec) on the iGPU and the chime at
MaximumGain -15 (chime4). Prints one line per problem; exit 1 if any."""
import plistlib, sys
c = plistlib.load(open(sys.argv[1], 'rb'))
bad = []
if 'forceRenderStandby=0' in c['NVRAM']['Add']['7C436110-AB2A-4BBB-A880-FE41995C9F82'].get('boot-args', '').split():   # 1530l-b: owner 17 Dec chose render standby ON
    bad.append('boot-args has forceRenderStandby=0 (render standby must stay on)')
if c['DeviceProperties']['Add'].get('PciRoot(0x0)/Pci(0x2,0x0)', {}).get('rps-control') != b'\1\0\0\0':
    bad.append('iGPU rps-control is not AQAAAA==')
if c['UEFI']['Audio'].get('MaximumGain') != -15:
    bad.append('UEFI Audio MaximumGain is not -15')
print('\n'.join(bad) or 'xps ready config: ok')
sys.exit(1 if bad else 0)
