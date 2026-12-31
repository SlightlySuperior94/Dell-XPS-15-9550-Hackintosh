# Building

On any Mac with Xcode or its command line tools:

```bash
cd source/XPSSMC
XPS_ADHOC_SIGN=1 XPS_HOLD_READY=1 ./build-xps.command
```

This builds the driver, the menu bar app, the settings pane and the installer, puts them together with the EFI in `source/base-efi`, checks the result (OpenCore's `ocvalidate`, the driver symbols of each macOS version, checksums of every file by others), and writes `source/EFI-XPS9550-READY.zip`.

- `XPS_ADHOC_SIGN=1` signs without a certificate. Without it, the script looks for a certificate of your own.
- `XPS_HOLD_READY=1` leaves the zip where it is, and doesn't make a disk image.

The same script runs on GitHub's Macs for every change: [`.github/workflows/build.yml`](../.github/workflows/build.yml). The downloads on the Releases page come from there. A new version is a release with a new tag such as `v1.1`: the Mac builds it and puts the zip on that release a few minutes later.

## Where things are

| Folder in `source/XPSSMC` | |
|---|---|
| `kext` | XPSSMC, the driver behind the readings, power, sleep and Thunderbolt |
| `app`, `pane` | The menu bar app and the settings pane, in C, without Xcode projects |
| `tools/installer`, `tools/*.command` | Install XPS EFI: the window and the scripts that do the work |
| `tools/make-xps-efi.py` | Makes the finished EFI and the zip |
| `tools/release-extras` | What lies at the top of the zip |
| `ssdt` | The ACPI tables, with sources |
| `uefi` | XPS BIOS, the hardware dumper and XPSUnlock, which run before macOS |
| `thirdparty`, `prebuilt`, `opencore` | Parts by others and finished helpers, each with its source and checksums |

Collect Logs, Legacy Software Update and USB Installer Maker lie in `prebuilt` ready-made. They come from the sister project for the [Acer Aspire 5920G](https://github.com/SlightlySuperior94/Acer-Aspire-5920G-Legacy-Hackintosh); the scripts that do their work are readable here.

`README-XPSSMC.txt` has the full technical history: what was tried, what failed, and why things are as they are.

## Changing a file by somebody else

The build stops when a file in `thirdparty` differs from its line in `PINS.sha256`. If you change one on purpose, change that line too. If it is under the GPL, put your source or patch beside it.
