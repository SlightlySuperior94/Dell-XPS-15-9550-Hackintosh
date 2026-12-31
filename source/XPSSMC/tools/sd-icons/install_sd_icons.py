#!/usr/bin/env python3
"""sd-icons-1: copy the Tahoe-style SD icons into every chris1111/Flavours-TahoeDisk* picker theme under a tree.

Usage: python3 -I install_sd_icons.py <root> [<root> ...]
<root> = 5920G-ONE-EFI (Acer, every tree and LAPTOPS copy), an XPS EFI folder, etc. The icons come from icons/
next to this script and are checked against icons/MD5SUMS. Replaces the theme's SdCard.icns; adds SdApple*.icns
and ExtSdApple*.icns (only used through a .contentFlavour, see sd-flavour.sh). Idempotent; files are made 0644."""
import hashlib, os, shutil, sys

here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'icons')
sums = dict(l.split()[::-1] for l in open(os.path.join(here, 'MD5SUMS')) if l.strip())
for n, m in sums.items():
    if hashlib.md5(open(os.path.join(here, n), 'rb').read()).hexdigest() != m:
        sys.exit('icon md5 mismatch: ' + n)
themes = 0; copied = 0
for root in sys.argv[1:]:
    for dp, dn, fn in os.walk(root):
        if os.path.basename(dp).startswith('Flavours-TahoeDisk') and os.path.basename(os.path.dirname(dp)) == 'chris1111':
            themes += 1
            for n in sums:
                dst = os.path.join(dp, n)
                if os.path.exists(dst) and hashlib.md5(open(dst, 'rb').read()).hexdigest() == sums[n]:
                    continue
                shutil.copyfile(os.path.join(here, n), dst); os.chmod(dst, 0o644); copied += 1
if not themes:
    print('sd-icons: no chris1111/Flavours-TahoeDisk* theme here, nothing to do'); sys.exit(0)
print('sd-icons: %d themes, %d files copied' % (themes, copied))
