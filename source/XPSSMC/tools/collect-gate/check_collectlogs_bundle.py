#!/usr/bin/env python3
"""check_collectlogs_bundle.py <zip or folder> [...]   (cp8 gate, BLOCKING: exit 1 on any FAIL)

For every "Collect Logs.app" in a ready zip (or an unpacked tree): each kind in Info.plist CLKinds (else the six Acer
kinds) must have Contents/Resources/<script>.command, a plain file, executable (zip mode 755), bash -n clean, plus the
files it runs from its own folder (fill_collectlogs.py DEPS). Every pinned file the Resources carry must have its md5
among the md5s built into the app binary (a different copy is refused on 10.5). A zip with no Collect Logs.app passes
with a note. Owner, 16 Dec: "the gui app keeps saying it doesn't have files to run" in all 3 zips."""
import hashlib, os, re, stat, subprocess, sys, tempfile, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fill_collectlogs import needed

PINNED = ('collect-all-logs.command', 'collect-boot-logs.command', 'collect-perf.command', 'collect-radio-diag.command',
          'Extras/machine-kind.sh')


def check_app(app, mode_of, fails):
    res = os.path.join(app, 'Contents', 'Resources')
    exe = os.path.join(app, 'Contents', 'MacOS')
    blob = b''
    for b in (os.listdir(exe) if os.path.isdir(exe) else []):
        blob += open(os.path.join(exe, b), 'rb').read()
    pins = set(re.findall(rb'[0-9a-f]{32}', blob))
    for f in needed(app):
        p = os.path.join(res, f)
        if not os.path.isfile(p):
            fails.append('%s: Resources/%s is missing' % (app, f))
            continue
        m = mode_of(p)
        if m is not None and not m & 0o111:
            fails.append('%s: Resources/%s is not executable' % (app, f))
        if f.endswith('.command') or f.endswith('.sh'):
            r = subprocess.run(['bash', '-n', p], capture_output=True, text=True)
            if r.returncode:
                fails.append('%s: Resources/%s: bash -n: %s' % (app, f, r.stderr.strip()[:120]))
        if f in PINNED and pins:
            h = hashlib.md5(open(p, 'rb').read()).hexdigest().encode()
            if h not in pins:
                fails.append('%s: Resources/%s md5 %s is not one the app was built with' % (app, f, h[:8].decode()))


def main():
    fails, seen = [], 0
    for arg in sys.argv[1:]:
        tmp = None
        if zipfile.is_zipfile(arg):
            tmp = tempfile.mkdtemp(prefix='clgate.')
            z = zipfile.ZipFile(arg)
            modes = {}
            for i in z.infolist():
                if '/Collect Logs.app/' in '/' + i.filename:
                    z.extract(i, tmp)
                    modes[os.path.join(tmp, i.filename)] = (i.external_attr >> 16) & 0o777 or None
            root, mode_of = tmp, lambda p: modes.get(p)
        else:
            root, mode_of = arg, lambda p: stat.S_IMODE(os.stat(p).st_mode)
        for r, ds, _ in os.walk(root):
            for d in ds:
                if d == 'Collect Logs.app':
                    seen += 1
                    check_app(os.path.join(r, d), mode_of, fails)
        print('%s: %d Collect Logs app(s)' % (arg, seen))
    for f in fails:
        print('FAIL', f)
    print('collect logs bundle: %d problem(s)' % len(fails))
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
