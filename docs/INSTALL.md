# Install guide

You need: the laptop, another computer (a Mac makes it much easier), a USB stick with 32 GB or more, and an internet connection. Read everything once before you start, and back up what is on the laptop.

**Your Wi-Fi card matters.** This was made with an **Intel AX200**. It fits the laptop's M.2 slot and costs little. With Dell's original card (DW1830, Broadcom) macOS 14 and later have no Wi-Fi without parts that we can't include. Use a USB-C or USB network adapter, or an iPhone on USB, until the card is swapped.

## 1. Download

Get `EFI-XPS9550-READY.zip` from the [latest release](https://github.com/SlightlySuperior94/Dell-XPS-15-9550-Hackintosh/releases/latest) and unpack it.

```
EFI/                       the OpenCore folder
Extras/                    Install XPS EFI, Collect Logs, Legacy Software Update, drivers
USB Installer Maker/       makes the macOS stick
Finish My EFI.command      run this first
READ ME FIRST.txt          this guide in short
```

## 2. Finish the EFI

The EFI has no serial numbers, and a few parts are missing that we may not pass on. One command does the rest. On a Mac:

1. Open **Terminal**.
2. Type `bash` and a space. Drag **Finish My EFI.command** from the Finder into the window. Press Return.

It does this, and prints what it did:

- makes a serial number, a board number, a system ID and a ROM value for you, with the tool from OpenCore's own release
- downloads [SimpleHDA](https://github.com/laobamac/SimpleHDA), the sound driver for macOS 26, from its maker
- downloads the pictures of the OpenCore menu and the start-up sound from the OpenCore team
- checks each download against a checksum, and the finished settings with OpenCore's own checker
- takes the "downloaded from the internet" mark off this folder, so that its apps open with a double-click. They are not signed by an Apple developer account, and macOS would refuse them otherwise

Now type the new serial number in at [checkcoverage.apple.com](https://checkcoverage.apple.com). Apple should say that it is **not valid**. If it finds a Mac, that Mac belongs to somebody: run the command again with `--new-serials` at the end.

Keep these numbers and use them on one laptop only. Two computers with the same numbers get you into trouble with iMessage and iCloud.

## 3. BIOS settings

Follow [BIOS settings](BIOS.md). The short version: SATA on **AHCI**, Secure Boot **off**.

## 4. Make the stick

Open **USB Installer Maker** and pick your stick and macOS 26 Tahoe. **Beside Laptop, pick the XPS 15 9550.** On another Mac the app starts with *This Mac (Plain Installer)*, and that makes a stick without this EFI, which the laptop can't start from. Then click Make Stick. It downloads the installer from Apple, erases the stick, and puts this EFI on it. It asks before it erases anything.

<p align="center"><img src="../images/usb-maker.png" width="560" alt="USB Installer Maker, with the Laptop menu"></p>

> **Not run on the real laptop yet:** a new macOS from this stick (steps 4 to 6). The laptop already had macOS when this package was made, and it gets its updates through Install XPS EFI.

> Already have macOS on the laptop with another EFI? Use **Make Rescue USB** in Install XPS EFI first and start from that stick once. When it starts, you have a safe way back.

## 5. Install macOS

1. Plug the stick in, switch on, and press **F12** at the Dell logo. Pick the stick.
2. In the OpenCore menu, pick the macOS installer.
3. In Disk Utility choose *View > Show All Devices*, pick the SSD and erase it as **APFS** with a **GUID Partition Map**. **This deletes everything on it.** To keep Windows, make room for macOS in Windows first and erase only the new partition.
4. Install. The laptop restarts a few times. Pick the entry that OpenCore marks each time, or just wait.

The first start is slow. Ten minutes at the same place are normal.

## 6. OpenCore on the laptop's own drive

Until now OpenCore is only on the stick. In macOS on the laptop, open Terminal:

```bash
diskutil list internal            # find the line "EFI EFI", for example disk0s1
sudo diskutil mount disk0s1       # use your own number
```

Copy the `EFI` folder of the download (the finished one from step 2) onto the volume **EFI** that has appeared. If it already has a folder `EFI` with Windows' `Microsoft` folder in it, copy only `OC` and `BOOT` into that folder and leave `Microsoft` alone.

Take the stick out and restart. If the laptop starts Windows or finds nothing, press F2 and add a boot option for `\EFI\OC\OpenCore.efi`.

## 7. Pick your options

Open **Extras > Install XPS EFI**. It shows your laptop's settings and what it would change, and nothing happens until you press Install. It saves the old EFI to `~/XPSSMC-EFI-backups` first.

- **Wi-Fi: country code.** Open the options beside Wi-Fi and pick your country. It decides which channels you may use.
- **Also Install.** The menu bar app and the settings pane come from here.
- **Everything else** has a sensible default. A help text beside each option says what it does and how sure we are of it.

Restart. Done.

## Updating

**This package:** download the new one, run *Finish My EFI.command* in it, then *Install XPS EFI*. Your serial numbers, options and other settings on the laptop stay.

**macOS:** first pick the **Standard** Wi-Fi driver in Install XPS EFI, install, and restart. Then update. Afterwards pick **AirDrop** again. On a macOS version that the AirDrop driver doesn't know yet, AirDrop stays off and Wi-Fi works. Keep automatic macOS updates off, so that no update comes as a surprise.

## Without a Mac

On Windows or Linux you can prepare everything by hand.

1. **Serial numbers.** Download [OpenCore 1.0.8](https://github.com/acidanthera/OpenCorePkg/releases/tag/1.0.8) and run `Utilities/macserial/macserial.exe -m MacBookPro13,3 -n 1` (on Linux `macserial.linux`). It prints `serial | board number`. Open `EFI/OC/config.plist` with a plist editor such as [ProperTree](https://github.com/corpnewt/ProperTree) and fill in under `PlatformInfo > Generic`: `SystemSerialNumber`, `MLB` (the board number), `SystemUUID` (a new random UUID) and `ROM` (six random bytes, or the address of your network card).
2. **Sound on macOS 26.** Download `SimpleHDA-Tahoe-v1.0.1-RELEASE.zip` from [SimpleHDA's releases](https://github.com/laobamac/SimpleHDA/releases/tag/v1.0.1), put `SimpleHDA.kext` into `EFI/OC/Kexts`, and set `Enabled` to true for the entry `SimpleHDA.kext` under `Kernel > Add`. Don't set it before the file is there: OpenCore stops at a missing driver.
3. **Menu pictures (optional).** From [OcBinaryData](https://github.com/acidanthera/OcBinaryData), copy the folder `Resources` to `EFI/OC/Resources`.
4. **The stick.** Format it as FAT32 and copy the `EFI` folder onto it. For the installer itself, follow Dortania's guide for [Windows](https://dortania.github.io/OpenCore-Install-Guide/installer-guide/windows-install.html) or [Linux](https://dortania.github.io/OpenCore-Install-Guide/installer-guide/linux-install.html): it downloads Apple's recovery, which installs macOS over the internet. That needs a connection macOS knows without drivers, such as a USB network adapter.
