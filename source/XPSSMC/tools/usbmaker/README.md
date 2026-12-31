# USB Installer Maker for the XPS (sources)
prebuilt/usbmaker is made from the Acer project's own files; only install-efi.command is written for the XPS.
- `python3 derive_script.py <Acer make-installer-usb.command> <prebuilt/usbmaker/make-installer-usb.command>`
- `python3 derive_app.py <Acer tools dir with usbmaker, menubar, common, apptbd, icons> <build dir>`, then
  `sh build-usbmaker.sh <build dir>` and again with `debug` (Linux: clang-18, lld-18).
Both stop when the Acer source changed at a place they edit. This build: Acer make-installer-usb.command c9a10564 (round bootproof-3), usb_maker.c cf507b8a, common/ask7j.h b961bfee and common/run_dir.h 7d7c2ba8 (3.0.24, ui-7m-c18).
icons/usb.icns in the build dir is the XPS icon (c7/icons1/icns/usb-xps9550.icns, 580b4726), copied there before the build.
