# Changelog

## 1.0.1 (1 January 2027)

- Collect Logs writes user1, user2 and so on in place of the names of the accounts on your Mac, in the texts, the folder paths and the file names
- New guide: [BIOS tools](docs/BIOS-TOOLS.md), how to use them and how they work. The tools themselves are already in 1.0

## 1.0 (1 January 2027)

The first public release.

- OpenCore 1.0.9 EFI for macOS 26 Tahoe (run on the laptop: 26.7.3 to 26.7.5), with drivers for macOS 15 Sequoia (not run on it)
- Install XPS EFI, XPSSMC menu bar app and settings pane, USB Installer Maker, Collect Logs, Legacy Software Update, XPS BIOS
- Finish My EFI.command makes your own serial numbers and downloads the parts that can't be included

What is different from the EFI on the laptop it was made on:

- no serial numbers
- the official VoodooI2C 2.9.1 in place of an own build
- OpenCore's CFG Lock workaround is on, so that it starts on a laptop with Dell's own BIOS settings
- no window animation add-on, no SimpleHDA, no menu pictures and start-up sound (see "Not included" on the main page)
- own drawings in place of product pictures
