#!/usr/bin/env python3
"""The XPS build of USB Installer Maker. Usage: derive_app.py <Acer tools dir> <build dir>
Copies the Acer sources to <build dir> with the XPS texts; every edit must match exactly, so a newer Acer source either
works or stops here. Then run build-usbmaker.sh in <build dir>."""
import os, shutil, sys
src, out = sys.argv[1:3]
for d in ('menubar', 'common', 'apptbd', 'icons', 'usbmaker'):
    shutil.copytree(os.path.join(src, d), os.path.join(out, d), dirs_exist_ok=True)
def edit(path, reps):
    t = open(path, encoding='utf-8').read()
    for a, b, n in reps:
        if t.count(a) != n: sys.exit('derive_app: %d matches (want %d) for %r in %s' % (t.count(a), n, a[:80], path))
        t = t.replace(a, b)
    open(path, 'w', encoding='utf-8').write(t)
edit(os.path.join(out, 'usbmaker/usb_maker.c'), [
 ('addItem(gLapP, "Acer Aspire 5920G");', 'addItem(gLapP, "XPS 15 9550");', 1),
 ('addItem(gMaker, "Acer");', 'addItem(gMaker, "Dell");', 1),
 ('gLp[lp].name : "Acer Aspire 5920G"', 'gLp[lp].name : "XPS 15 9550"', 1),
 ('lapById("a5920g")', 'lapById("dell-xps-15-9550")', 1),
 ('gLp[lp].id : "a5920g"', 'gLp[lp].id : "dell-xps-15-9550"', 1),
 ('"(on an Acer: F12 at the logo)."', '"(F12 at the Dell logo)."', 1),
 ('then start the laptop from it (on an "\n\t\t\t\t"Acer: F12 at the logo)."', 'then start the laptop from it (F12 "\n\t\t\t\t"at the Dell logo)."', 1),
 ('/Library/Logs/5920G-make-installer-usb.log', '/Library/Logs/XPSSMC-make-installer-usb.log', 4),
 ('/Library/Logs/Acer5920G', '/Library/Logs/XPSSMC', 3),
 ('"org.acer5920g.installer"', '"org.xpssmc.usbmaker"', 1),
 ('"/Library/Application Support/Acer5920G/EFI-Installer"', '"/Library/Application Support/XPSSMC/EFI-Installer"', 1),
 ('"Mac OS X 10.4 to macOS 26 ', '"macOS 15 and macOS 26 ', 1),
 ('EFI-5920G-READY folder', 'EFI-XPS9550-READY folder', 1),
 ('\\xE2\\x80\\x9CShow SD cards in the startup picker\\xE2\\x80\\x9D in Install Acer EFI.', '\\xE2\\x80\\x9CSD cards\\xE2\\x80\\x9D in Install XPS EFI.', 1),
 ('(Install Acer EFI > Extras)', '(Install XPSSMC Extras)', 1),
 # no hardware dump start on the XPS: the XPS EFI has no LaptopDump.efi
 ('uiToggleHide(gDumpT, !gAdv || macPlain() || distro());', 'uiToggleHide(gDumpT, 1);', 1),
 ('int dump = !mac && di < 0 && uiToggleOn(gDumpT);', 'int dump = 0;', 1),
 # rootterm1's Terminal texts; the distro choice needs distro-usb.sh, which this package doesn't have, so it never shows
 ("echo 'The Acer tool was", "echo 'USB Installer Maker was", 1),
 ('so the Acer tool asks', 'so USB Installer Maker asks', 1),
 ('The Acer tool carries', 'USB Installer Maker carries', 1),
])
edit(os.path.join(out, 'usbmaker/Info.plist'), [
 ('org.acer5920g.usbmaker', 'org.xpssmc.usbmaker', 1),
 ('EFI-5920G-READY', 'EFI-XPS9550-READY', 3),
 ('<string>10.4.0</string>\n\t<key>LSMinimumSystemVersionByArchitecture</key>\n\t<dict>\n\t\t<key>i386</key>\n\t\t<string>10.4.0</string>\n'
  '\t\t<key>x86_64</key>\n\t\t<string>10.6.0</string>\n\t</dict>\n', '<string>10.9</string>\n', 1),
])
print('derive_app: ok')
