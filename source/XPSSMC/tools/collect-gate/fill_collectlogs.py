#!/usr/bin/env python3
"""fill_collectlogs.py <tree> <collectors folder> [<collectors folder> ...]   (cp8, 16 Dec 2026)

Puts the collectors into every "Collect Logs.app" under <tree> (Intel, "Apple Silicon/", copies inside panes):
Contents/Resources/<script>.command for each kind in its Info.plist CLKinds (else the six Acer kinds), plus the files
those run from their own folder (collect-all-logs: collect-perf, collect-boot-logs, collect-radio-diag; boot logs and
performance: Extras/machine-kind.sh). Without them the app says "The log collectors are not on This Laptop yet" until
the Extras are installed (owner, 16 Dec: in all 3 zips). Run it in the build BEFORE signing; the gate
check_collectlogs_bundle.py checks the result. Exit 1 when a needed file is in none of the collectors folders."""
import os, plistlib, shutil, sys

ACER = ['collect-all-logs', 'collect-boot-logs', 'collect-perf', 'collect-radio-diag', 'collect-mediakeys-test',
        'collect-trackpad-test']
DEPS = {'collect-all-logs.command': ['collect-perf.command', 'collect-boot-logs.command', 'collect-radio-diag.command'],
        'collect-boot-logs.command': ['Extras/machine-kind.sh'], 'collect-perf.command': ['Extras/machine-kind.sh'],
        'collect-mediakeys-test.command': ['collect-boot-logs.command']}


def kinds(app):
    try:
        d = plistlib.load(open(os.path.join(app, 'Contents', 'Info.plist'), 'rb'))
    except Exception:
        d = {}
    k = [x.get('Script') for x in d.get('CLKinds', []) if isinstance(x, dict) and x.get('Script')]
    return k or ACER


def needed(app):
    want, todo = [], [s + '.command' for s in kinds(app)]
    while todo:
        f = todo.pop(0)
        if f not in want:
            want.append(f)
            todo += DEPS.get(f, [])
    return want


def apps(tree):
    for r, ds, fs in os.walk(tree):
        for d in ds:
            if d == 'Collect Logs.app':
                yield os.path.join(r, d)


def main():
    tree, srcs = sys.argv[1], sys.argv[2:]
    bad = 0
    for app in apps(tree):
        res = os.path.join(app, 'Contents', 'Resources')
        for f in needed(app):
            src = next((os.path.join(s, f) for s in srcs if os.path.isfile(os.path.join(s, f))), None)
            if not src:
                print('MISSING %s (for %s)' % (f, os.path.relpath(app, tree)))
                bad = 1
                continue
            dst = os.path.join(res, f)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(src, dst)
            os.chmod(dst, 0o755)
        print('filled', os.path.relpath(app, tree))
    sys.exit(bad)


if __name__ == '__main__':
    main()
