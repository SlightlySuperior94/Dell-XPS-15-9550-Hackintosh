#!/usr/bin/env python3
"""The XPS copy of the Acer make-installer-usb.command. Usage: derive_script.py <Acer script> <out>
Every edit must match exactly once, so a newer Acer script either works or stops here."""
import re, sys
t = open(sys.argv[1], encoding='utf-8').read()
def r(a, b, n=1):
    global t
    if t.count(a) != n: sys.exit('derive: %d matches (want %d) for %r' % (t.count(a), n, a[:90]))
    t = t.replace(a, b)
r('#!/bin/bash\n', '#!/bin/bash\n# Dell XPS 15 9550 copy (derive_script.py from the Acer script): macOS 15 and 26, install-efi.command beside it.\n')
a = t.index('\nREL=(\n') + 6; b = t.index('\n)\n', a)
rows = [l for l in t[a:b].split('\n') if l.startswith(('"15|', '"26|'))]
if len(rows) != 2: sys.exit('derive: releases')
t = t[:a] + '\n' + '\n'.join(rows) + t[b:]
r('echo "Sierra - Tahoe, rootless (SIERRA-TAHOE, OCLP kexts)"', 'echo "Dell XPS 15 9550"')
# 24 Dec: the Acer's carry_dmg makes an image of its own folder when it was not opened from one. Here that folder is only this tool,
# and install-efi.command copies the whole package to Extra Data, so only an image that is open is copied (usbmaker-3: then
# install-efi.command is told, and leaves its own copy out: one copy of the package, not two).
r("could not copy $src, making one instead", "could not copy $src")
r('    say "The stick itself is finished. This', '    [ -z "$src" ] || say "The stick itself is finished. This')
r('    if [ $rc != 0 ] && [ $rc != 124 ]; then\n        out="$(basename "$HERE").dmg"\n', '    if [ $rc != 0 ]; then\n        out="$(basename "$HERE").dmg"\n')
a = t.index('        out="$(basename "$HERE").dmg"\n'); e = '        rm -rf "$TMPD/dmg"\n'; b = t.index(e, a) + len(e)
t = t[:a] + '        rm -f "$part"; rmdir "$dir"; ADDING=""\n        [ -z "$src" ] || warn "Disk image not added: it could not be copied to Extra Data."\n        return 0\n' + t[b:]
r('prog 90 "Putting OpenCore on the stick"\n', 'prog 90 "Putting OpenCore on the stick"\nsrc=$(dmg_src)\n'
  '[ -n "$src" ] && [ "$EFI5920G_CARRY_DMG" != 0 ] && [ $((EXTRA_MB * 1000)) -gt $(( $(size_of "$src") / 1000 + 100000 )) ] && export EFI5920G_DMG_NEXT=1\n')
r('(the unzipped EFI-5920G-READY.zip)', '(the EFI-XPS9550-READY folder or disk image)')
r('LAP=${EFI5920G_LAPTOP:-a5920g}', 'LAP=dell-xps-15-9550')
r('installer config) + OpenDuet boot code"', 'installer config)"')
r('(EFI) as FAT32 for the OpenDuet boot sector…', '(EFI) as FAT32…')
r('EFI, its installer config, and the OpenDuet boot code (', 'EFI (')
r('  4. install-efi.command puts the matching OpenCore EFI and the OpenDuet boot code on the stick (its summary\n     is shown for you to confirm). Start the laptop from the stick (F12 boot menu).',
  '  4. install-efi.command puts the XPS 15 9550 EFI on the stick, and this whole package on its Extra Data\n     partition when there is room. Start the laptop from the stick (F12 at the Dell logo).')
a = t.index('Releases that share a stick (they must use the same EFI)\n'); b = t.index('Where installers come from\n', a)
t = t[:a] + 'macOS 15 Sequoia and macOS 26 Tahoe can share one stick.\n' + t[b:]
r('"Journaled HFS+: this package\'s disk image if it fits, and room for your own files"', '"Journaled HFS+: this package if it fits, and room for your own files"')
r('Library/Logs/5920G-make-installer-usb.log', 'Library/Logs/XPSSMC-make-installer-usb.log', 3)
r('        "Make a stick from a Hackintosh distro|Kalyway, iATKOS, iDeneb, iPC, Niresh and the like: the distro\'s own boot loader, no OpenCore; checked against the laptop" \\\n', '')
a = t.index('        3) type distro_main'); b = t.index('        4) show_help ;;', a)
t = t[:a] + '        3) show_help ;;' + t[b + len('        4) show_help ;;'):]
a = t.index('  10.4 - 10.6   your install DVD image only'); b = t.index('  11 - 26       InstallAssistant.pkg', a)
t = t[:a] + t[b:]
r('  11 - 26       InstallAssistant.pkg', '  15, 26        InstallAssistant.pkg')
r('making the stick needs 10.9+ (11, 12), 10.12+ (13), 10.13+ (14, 15), 10.15+ (26) for createinstallmedia;', 'making the stick needs 10.13+ (15) or 10.15+ (26) for createinstallmedia;')
a = t.index('Hackintosh distros (Kalyway,'); b = t.index('Downloads stay in the cache folder (EFI5920G_CACHE', a)
t = t[:a] + t[b:]
open(sys.argv[2], 'w', encoding='utf-8').write(t)
