# Troubleshooting

## The laptop doesn't start

Start from your stick or rescue stick (F12), then in macOS open **Install XPS EFI** and use **Put Back**. It restores the EFI from before the last install. Backups are in `~/XPSSMC-EFI-backups`.

| What you see | What to do |
|---|---|
| "No bootable devices" | BIOS: SATA on AHCI, Secure Boot off. Add a boot option for `\EFI\OC\OpenCore.efi` |
| OpenCore stops with a line about a missing kext | A driver is switched on in `config.plist` but its file isn't in `EFI/OC/Kexts`. Most likely SimpleHDA: run *Finish My EFI.command* |
| It stops or restarts right after the Apple logo | *XPS BIOS > Check* in the OpenCore menu. If you ran `--cfg-unlocked`, make sure that CFG Lock is really off |
| Prohibited sign | The stick isn't in a USB-A port, or the installer isn't complete. Make the stick again |
| It hangs during a macOS update | Start from the rescue stick, pick the *Standard* Wi-Fi driver, install, start again |
| Something else | Install XPS EFI > *Troubleshooting*: the next start writes what happened to a file on the EFI partition |

Safe Mode doesn't help here: many of the drivers can't load in it.

## It starts, but

| What | Try |
|---|---|
| No sound on macOS 26 | Is `SimpleHDA.kext` in `EFI/OC/Kexts` on the laptop's own EFI partition? *Finish My EFI.command* puts it there: `bash "Finish My EFI.command" /Volumes/EFI/EFI` |
| Headphones aren't noticed | Install the menu bar app and helpers with Install XPS EFI. The headset helper comes with them |
| No Wi-Fi | An Intel card? Otherwise see [Wi-Fi](WIRELESS.md). With an Intel card, try the *Standard* driver |
| Bluetooth or AirPods drop | Shut down fully, charger off, half a minute, start |
| The screen flickers | Install XPS EFI > *Graphics > Recommended* |
| A TV on HDMI stays black | The port does 4K at 30 Hz at most. The menu bar app picks a rate that fits by itself. USB-C does 4K at 60 Hz |
| Apple Music plays without sound | Switch on *Apple Music fix* in Install XPS EFI |
| Netflix or Disney+ don't play in Safari | They can't on a Hackintosh with Intel graphics. Use Chrome or Firefox |
| An app says it is damaged or can't be opened | macOS marks downloads from the internet. *Finish My EFI.command* takes the mark off the folder |
| The settings pane doesn't open | System Settings > Privacy & Security, at the bottom: allow it |
| Trackpad or touchscreen act up | Tell us. This package has another build of those drivers than our laptop, see the main page |

## Reporting

Run **Extras > Collect Logs** right after it happened and open an issue. The zip is made to leave out serial numbers, network names and addresses. In version 1.0 it still has the names of the accounts on your Mac, for example in folder paths such as `/Users/name`. Look through it yourself before you put it online, and take out those names and anything else you don't want to share.
