#!/usr/bin/env python3
"""check_sheet_fit (owner 17 Dec: Install XPS EFI's Extra Options sheet could not scroll and its switches were huge).
Source gate for C/ObjC-runtime UI code (.c .m .h .inc), blocks the build on:
 S1 switch size: a function that makes an NSSwitch sets the control size on the CELL (m0(x, "cell"), "setControlSize:")
    without also setting it on the control (mLong(x, "setControlSize:")). NSSwitch has no cell, so the cell call is a
    no-op and the switch draws at regular size (52x24 pt on macOS 26) over whatever frame it was given.
 S2 sheet scroll: a file that shows a sheet (beginSheet) and builds controls in a loop (rows from a table) must put
    them in an NSScrollView (NSScrollView + setDocumentView:), so a long list scrolls instead of running off the window.
Usage: check_sheet_fit.py <dir|file>...   exit 1 on any finding."""
import os, re, sys
def files(a):
    if os.path.isfile(a): yield a; return
    for d, _, fs in os.walk(a):
        for f in fs:
            if f.endswith(('.c', '.m', '.h', '.inc')): yield os.path.join(d, f)
def funcs(src):                       # top-level brace blocks
    i = 0
    while True:
        j = src.find('{', i)
        if j < 0: return
        k, n = j, 0
        while k < len(src):
            n += src[k] == '{'; n -= src[k] == '}'
            if n == 0: break
            k += 1
        yield src[max(0, src.rfind('\n', 0, j - 200)):j], src[j:k + 1]
        i = k + 1
def loops(body):
    for m in re.finditer(r'\bfor\s*\(', body):
        j = body.find('{', m.end())
        if j < 0: continue
        k, n = j, 0
        while k < len(body):
            n += body[k] == '{'; n -= body[k] == '}'
            if n == 0: break
            k += 1
        yield body[j:k + 1]
bad = 0
CTL = re.compile(r'Switch\(|C\("NSSwitch"\)|C\("NSButton"\)\s*,\s*"alloc"|C\("NSTextField"\)\s*,\s*"alloc"|wxText\(|Text\(\w+,')
for a in sys.argv[1:]:
    for p in files(a):
        src = open(p, errors='replace').read()
        for head, body in funcs(src):
            if 'NSSwitch' not in body: continue
            for m in re.finditer(r'm0\((\w+),\s*"cell"\),\s*"setControlSize:"', body):
                v = m.group(1)
                if not re.search(r'mLong\(%s,\s*"setControlSize:"' % re.escape(v), body):
                    ln = src[:src.find(body)].count('\n') + body[:m.start()].count('\n') + 1
                    print('%s:%d: S1 NSSwitch %s: control size set on its cell only (no-op, huge switch)' % (p, ln, v)); bad += 1
        if 'beginSheet' in src:
            rowloop = any(CTL.search(lb) for _, b in funcs(src) for lb in loops(b))
            if rowloop and not ('NSScrollView' in src and 'setDocumentView:' in src):
                print('%s: S2 sheet builds rows in a loop but has no NSScrollView document view' % p); bad += 1
print('check_sheet_fit: %d finding(s)' % bad)
sys.exit(1 if bad else 0)
