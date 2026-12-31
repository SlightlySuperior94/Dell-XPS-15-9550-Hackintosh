#!/usr/bin/env python3
"""Gate for xps-combojack.c: every AFG power write must sit behind codecBusy() (cj8: never change the codec's power
under a starting or running stream; the 17 Dec iTunes beach ball). Usage: check_power_guard.py <xps-combojack.c>"""
import sys
L = open(sys.argv[1], encoding='utf-8').read().split('\n')
bad = [i + 1 for i, l in enumerate(L) if 'V_SET_POWER,' in l and not any('codecBusy()' in L[j] for j in range(max(0, i - 6), i + 1))]
print('power writes without a codecBusy() guard: %s' % (bad or 'none'))
sys.exit(1 if bad else 0)
