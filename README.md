<p align="center"><img src="images/hero.png" width="560" alt="Drawing of a Dell XPS 15 9550"></p>

<h1 align="center">Dell XPS 15 9550 Hackintosh</h1>

<p align="center">
macOS 26 Tahoe on the Dell XPS 15 9550, with OpenCore, and with the apps that make it feel like a finished laptop.
</p>

<p align="center">
<a href="../../releases/latest"><b>Download</b></a> ·
<a href="docs/INSTALL.md">Install guide</a> ·
<a href="docs/BIOS.md">BIOS settings</a> ·
<a href="docs/BIOS-TOOLS.md">BIOS tools</a> ·
<a href="docs/WIRELESS.md">Wi-Fi and AirDrop</a> ·
<a href="docs/POWER.md">Sleep and power</a> ·
<a href="docs/TROUBLESHOOTING.md">Troubleshooting</a> ·
<a href="CREDITS.md">Credits</a>
</p>

<p align="center">
<img alt="OpenCore 1.0.9" src="https://img.shields.io/badge/OpenCore-1.0.9-1f6feb">
<img alt="Runs macOS 26 Tahoe" src="https://img.shields.io/badge/macOS-26%20Tahoe-1b7f79">
<img alt="No root patches" src="https://img.shields.io/badge/root%20patches-none-2ea043">
<img alt="Build" src="../../actions/workflows/build.yml/badge.svg">
</p>

---

This is more than an EFI folder. It has the complete OpenCore EFI, an installer app with switches for every option, a menu bar app, a settings pane for System Settings, a USB stick maker, a log collector, and the sources of everything we wrote ourselves. Nothing here changes the macOS system files: there are no root patches.

> [!IMPORTANT]
> - **This is for the XPS 15 9550 only.** Other models, the 9560 included, have other hardware. Don't start them with it.
> - **The EFI has no serial numbers in it.** Run `Finish My EFI.command` once before you use it ([how](docs/INSTALL.md#2-finish-the-efi)). It makes your own numbers and downloads the few parts we may not pass on.
> - **Back up first.** A Hackintosh is a hobby project, and you do this at your own risk.

## What you get

| | |
|---|---|
| **EFI** | OpenCore 1.0.9 with ACPI tables, drivers and settings for this laptop |
| **Install XPS EFI** | An app that puts the EFI's changes on the laptop, with switches for Wi-Fi, graphics, sound, Thunderbolt, sleep and more. It backs up the old EFI first, checks the result, and can put the backup back |
| **XPSSMC menu bar app** | Processor, graphics, battery, fan, temperature, network and memory in the menu bar, Keep Awake, touchscreen gestures, on-screen displays |
| **XPSSMC settings pane** | Battery, fan, keyboard, touch, sound, displays and power settings inside System Settings |
| **USB Installer Maker** | Downloads macOS from Apple and makes a stick with this EFI on it, or a rescue stick |
| **Collect Logs** | One zip with everything needed to find a fault. Look through it before you share it |
| **Legacy Software Update** | Apple's update catalogue as a simple list |
| **XPS BIOS** | A tool in the OpenCore menu that shows and changes the hidden BIOS settings, with a backup first. [How to use it and how it works](docs/BIOS-TOOLS.md) |
| **Drivers** | The ones we wrote or changed for this laptop, with their sources or patches. See [Credits](CREDITS.md) |

<p align="center"><img src="images/menus.png" width="760" alt="The Processor, Graphics and Battery menus of the menu bar app"><br><sub>The menu bar app's own drawing code with made-up readings</sub></p>

<p align="center"><img src="images/installer.png" width="620" alt="The Install XPS EFI window"><br><sub>Install XPS EFI, opened from this download on a Mac at GitHub. Advanced has all the switches</sub></p>

## The laptop

| Part | What is in it | Notes |
|---|---|---|
| Processor | Intel Core i7-6700HQ | Speed Shift, lower voltage by default |
| Graphics | Intel HD 530, shown to macOS as HD 630 | Skylake graphics have no driver in current macOS |
| Second graphics | NVIDIA GeForce GTX 960M | Switched off. macOS has no driver for it |
| Screen | 15.6" 3840 × 2160 touch (Sharp) | Colour profiles included. The Full HD model was not tried |
| Wi-Fi and Bluetooth | **Intel AX200, swapped in** | The original Dell card needs parts we can't include, see below |
| SSD | Samsung 970 EVO Plus | Any NVMe SSD should do |
| Sound | Realtek ALC298 (ALC3266) | |
| SD card reader | Realtek RTS525A | |
| Thunderbolt and USB-C | Intel Alpine Ridge | |
| BIOS | 1.14.0 | |

It starts as a `MacBookPro13,3`.

## What works

**Run on the real laptop:** macOS 26.7.3, 26.7.4 and 26.7.5, in daily use, with logs from 10 December 2026 to 1 January 2027. "Works" means that we saw it there, in use or in those logs. What has not run on the laptop is listed under *In progress*.

| Works | |
|---|---|
| ✅ Graphics | Full acceleration, brightness keys and slider |
| ✅ External screens | HDMI up to 4K at 30 Hz (the port is HDMI 1.4), USB-C up to 4K at 60 Hz |
| ✅ Sound | Speakers, headphones, microphone, headset with its buttons. Both drivers for macOS 26 ran on the laptop: SimpleHDA, which `Finish My EFI.command` downloads, and since 31 December IOAudioHDA, an open source add-on in the installer |
| ✅ Wi-Fi 6 and Bluetooth | On the AX200. The AirDrop driver and the Standard driver both ran |
| ✅ AirDrop | In use. Sending and receiving are both in the logs, last on macOS 26.7.5 |
| ✅ Universal Control, AirPods | On the AX200 with the AirDrop driver, which is the default |
| ✅ Sidecar, wireless | To an iPad on macOS 26.7.5 with the AirDrop driver: connected in about 2 seconds, 1920 x 1408 at 60 Hz, still running after 9 minutes. With a cable isn't in a log yet |
| ✅ Apple Watch unlock | Paired and in use on the laptop. Off until you switch it on in Install XPS EFI, see [Wi-Fi, Bluetooth, AirDrop](docs/WIRELESS.md). Not in a log yet |
| ✅ Trackpad and keyboard | macOS gestures, function keys, keyboard light |
| ✅ Touchscreen | Tap, scroll, pinch, Mission Control and more, with the menu bar app |
| ✅ Sleep and wake | With the lid and by itself |
| ✅ Hibernation | On by default on battery: after 3 hours of sleep, after 1 hour under 50 %. It came back on 26.7.4 and 26.7.5 |
| ✅ Lower processor voltage | 80 mV ran through sleep and hibernation. 100 mV, the default, ran for over 12 hours with several sleeps and no errors, but not through a hibernation yet |
| ✅ SD card reader, webcam, USB, NVMe | |
| ✅ Apple Music | With the switch "Apple Music fix" in Install XPS EFI |

| In progress | |
|---|---|
| 🟡 Thunderbolt devices | The controller starts and macOS loads its drivers. We have no Thunderbolt device to try with |
| 🟡 AirPlay to this laptop | Other devices find it and it answers them. No picture or sound sent to it is in a log yet |
| 🟡 Moving between mesh routers | On by default and in use at home. The logs don't show a move itself yet |
| 🟡 Battery life | About 19 to 27 W in normal use. The processor never rests as deeply as it could |
| 🟡 Headset microphone and buttons with IOAudioHDA | New in our build of it, not confirmed on the laptop yet. With SimpleHDA they work |
| 🟡 System Integrity Protection fully on | This package leaves it partly off. A newer version started on the laptop with it fully on and every driver loaded, but Bluetooth stopped after a wake there, and we don't know why yet |
| 🟡 macOS 15 Sequoia | Its drivers are in the EFI. All logs from the laptop are macOS 26, so count it as not run |
| 🟡 macOS 10.13 to 14 | The installer has drivers for them. Not run on the laptop |
| 🟡 A new macOS from our USB stick | The laptop already had macOS when this package was made, and a new install from the stick isn't in a log yet |

| Not possible | |
|---|---|
| ❌ NVIDIA GTX 960M | No driver since macOS 10.13 |
| ❌ Protected video in Safari and the TV app | Netflix, Disney+ and Apple TV+ need a real Mac's hardware. Chrome and Firefox play them |
| ❌ iPhone Mirroring, Touch ID, Apple Pay | They need a T2 chip or Apple silicon |

**One thing to know about this copy.** The laptop runs our own package, and this public one is made from it. The downloads here were built and checked on GitHub's Mac. They have not been started on the laptop themselves. The biggest difference is the trackpad: the laptop has our own build of the drivers. We can't publish that one, because its exact source isn't at hand, so this copy has the makers' official release (VoodooI2C 2.9.1) with a setting that keeps it away from the touchscreen. The [changelog](CHANGELOG.md) lists the other differences.

## Quick start

1. [Download](../../releases/latest) `EFI-XPS9550-READY.zip` and unpack it on any Mac.
2. Open Terminal, type `bash` and a space, drag **Finish My EFI.command** into the window and press Return.
3. Change the [BIOS settings](docs/BIOS.md).
4. Make a stick with **USB Installer Maker** (pick the XPS 15 9550 beside Laptop), start from it (F12 at the Dell logo) and install macOS.
5. Copy the `EFI` folder to the laptop's own drive, then open **Install XPS EFI** to pick your options.

Every step in detail, also for people without a Mac: **[Install guide](docs/INSTALL.md)**.

> [!WARNING]
> **Before every macOS update**, pick the *Standard* Wi-Fi driver in Install XPS EFI and restart. The AirDrop driver knows only the macOS versions it was made for, and an update can fail with it. Switch automatic macOS updates off.

## Not included, and where to get it

Some parts have no licence that lets us pass them on, or belong to Apple. The package builds, installs and starts without them.

| Part | What is missing without it | Where to get it |
|---|---|---|
| Serial numbers | iMessage, FaceTime and iCloud | `Finish My EFI.command` makes them for you |
| [SimpleHDA](https://github.com/laobamac/SimpleHDA) | Sound on macOS 26. Older systems use AppleALC, which is included | `Finish My EFI.command` downloads it |
| [OcBinaryData](https://github.com/acidanthera/OcBinaryData) | The pictures of the OpenCore menu and its start-up sound. Without them you get a plain text menu | `Finish My EFI.command` downloads them |
| IOSkywalkFamily, IO80211FamilyLegacy, AirPortBrcmNIC, [SimpleBCM](https://github.com/laobamac/SimpleBCM) | Wi-Fi on **Broadcom** cards (Dell's own DW1830) on macOS 14 and later | Apple's own files; [OpenCore Legacy Patcher](https://github.com/dortania/OpenCore-Legacy-Patcher) carries them. An Intel AX200 is the easier way |
| [CASyncFix](https://github.com/trungkiengrxer/CASyncFix) | Smoother window animations on macOS 26 | From its maker. Our own additions are offered to them there |
| [IntelSpeedShiftEPP](https://github.com/xnpty/IntelSpeedShiftEPP) | Nothing: XPSSMC has its own part for this, which is still being tested | |
| Our trackpad driver build | See above | The official release is included |

## In this repository

| Folder | |
|---|---|
| [`EFI`](EFI) | The finished OpenCore folder, the same as in the download |
| [`source/XPSSMC`](source/XPSSMC) | Sources of the driver, the apps, the pane, the installer, the BIOS tools and the ACPI tables, and the build script |
| [`source/base-efi`](source/base-efi) | The EFI that the build starts from |
| [`docs`](docs) | The guides |

Want to build it yourself? [Building](docs/BUILDING.md) takes one command on a Mac. Every download on the Releases page was built from this repository by GitHub's own Macs.

## Help and contributions

Open an [issue](../../issues) and say which macOS version, BIOS version and Wi-Fi card you have, and what you changed. A zip from **Collect Logs** helps most. It is made to leave out serial numbers, network names and (since 1.0.1) account names, but look through it yourself before it goes on the internet.

Reports from other 9550 models are very welcome: the Full HD screen, the i5 and the original Wi-Fi card.

## Credits and licence

This project stands on the work of many others: [acidanthera](https://github.com/acidanthera), [OpenIntelWireless](https://github.com/OpenIntelWireless), [retropineaple](https://github.com/retropineaple/ForbiddenItlwm), [lshbluesky](https://github.com/lshbluesky/IntelBluetoothFirmware), [VoodooI2C](https://github.com/VoodooI2C), [0xFireWolf](https://github.com/0xFireWolf), [Dortania](https://dortania.github.io) and the people who had macOS running on this laptop long before us. The full list with every licence is in **[CREDITS.md](CREDITS.md)**.

What we wrote ourselves is under the [BSD 3-Clause licence](LICENSE). Every other part keeps its own.

This project has nothing to do with Apple, Dell or Intel. macOS, AirDrop and the other names belong to their owners.
