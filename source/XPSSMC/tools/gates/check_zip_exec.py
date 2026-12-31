#!/usr/bin/env python3
"""check_zip_exec.py <zip>...: blocking gate. Every *.command / *.sh entry and every Mach-O file must carry an execute
bit in its stored Unix mode (external_attr >> 16), or the Finder refuses it ("you do not have appropriate access
privileges"). Prints each bad entry; exit 1 if any."""
import sys, zipfile
MACHO = {b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe', b'\xca\xfe\xba\xbe', b'\xfe\xed\xfa\xcf', b'\xfe\xed\xfa\xce'}
bad = 0
for zp in sys.argv[1:]:
    z = zipfile.ZipFile(zp); n = 0
    for i in z.infolist():
        if i.filename.endswith('/'): continue
        mode = i.external_attr >> 16
        if (mode & 0o170000) == 0o120000: continue          # symlink
        want = i.filename.endswith(('.command', '.sh'))
        # kext binaries and the MORE-LAPTOPS pool (content-addressed copies that land on a FAT ESP) never run as
        # programs, so only scripts and Mach-O outside those are checked
        if not want and i.file_size >= 4 and '.kext/' not in i.filename and '/pool/' not in i.filename:
            with z.open(i) as f: want = f.read(4) in MACHO
        if want:
            n += 1
            if not mode & 0o111:
                print('not executable: %s: %s (mode %o)' % (zp, i.filename, mode)); bad += 1
    print('check_zip_exec: %s: %d scripts / Mach-O checked' % (zp, n))
print('check_zip_exec: %d failure(s)' % bad)
sys.exit(1 if bad else 0)
