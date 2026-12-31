# BIOS tools: how to use them and how they work

The short list of settings is in [BIOS settings](BIOS.md). This page is about the tools: which one does what, how to use it, what happens inside, and how to get back when something goes wrong.

> [!WARNING]
> A wrong value in a hidden setting can keep the laptop from starting. Read [When it goes wrong](#when-it-goes-wrong) **before** you change anything, and make the recovery stick first.

Nothing here changes the BIOS itself. The tools change its **settings**. There is no modified BIOS file in this project, and you don't need one.

## Which tool for what

| You want to | Tool | Where | Changes something? |
|---|---|---|---|
| Set what macOS needs, in one go | **XPS BIOS > Apply** | OpenCore menu, press Space | Yes, asks first, saves a copy |
| See or change any hidden setting | **XPS BIOS > Topics** or **Browse** | OpenCore menu, press Space | Only what you pick |
| See if CFG Lock and the voltage lock are open | **XPS BIOS > CPU** | OpenCore menu, press Space | No |
| Change Dell's normal settings without F2 | **XPSSMC settings pane > System > BIOS** | In macOS | Yes, one setting at a time |
| Keep the voltage lock open | **XPSUnlock** | Works by itself at every start | One byte |
| Save the BIOS chip, ACPI tables and more | **Hardware dump** | OpenCore menu, press Space | No, only writes files |
| Look into the BIOS of another version | UEFITool, IFRExtractor | [Not in the download, with links](#tools-from-other-makers) | No |

All the tools in the upper part are in the [download](../../../releases/latest) and in the `EFI` folder of this repository. Their source is in [`source/XPSSMC/uefi`](../source/XPSSMC/uefi).

## XPS BIOS

At the OpenCore menu press **Space**, then pick **XPS BIOS**. Keys: a number picks, Esc goes back.

| | Menu | What it does |
|---|---|---|
| 1 | **Check** | Our list beside the firmware's own name for each setting, its value now and the value we recommend. Changes nothing |
| 2 | **Apply** | Writes the recommended values, all in one go |
| 3 | **Topics** | The same settings in groups: processor and power, graphics, sleep and wake, Thunderbolt, PCIe and virtualization. A number opens one, `R` sets the group to the recommended values |
| 4 | **Browse** | Every setting the firmware has, hidden ones too. Search by name or by offset (`0x109`) |
| 5 | **CPU** | Reads the processor's registers: CFG Lock, C-state limit, SpeedStep, turbo, power limits, Speed Shift, voltage lock |
| 6 | **Export** | Saves the setup forms as text (`ifr.txt`), all variables and the CMOS memory |
| 7 | **Restore** | Puts a saved copy back, after showing what is different |

### The first time

1. Pick **Export**. Later you can copy `EFI/OC/dumps` from the EFI partition to another disk.
2. Pick **Check** and read the list. In the *status* column, `ok` needs nothing and `WILL CHANGE` is what Apply would write. `NAME DIFFERS` or `value not allowed` means that your BIOS is a different one, and Apply leaves that setting alone.
3. Pick **Apply** and press **Y**.
4. Shut the laptop down completely, wait a few seconds, then start it. A restart isn't enough for every setting.
5. Open **XPS BIOS > CPU** and look for CFG Lock *off*. Then you can [turn off OpenCore's workaround](BIOS.md#after-cfg-lock-is-off).

Every write first saves the whole block of settings as `EFI/OC/dumps/Setup-backup-001.bin`, then `-002` and so on. **001 is how it was before the tool first wrote anything**, so keep that one. `xpsbios-log.txt` lists every write.

### What Apply sets

The offset is the place of the setting inside the variable `Setup`, for BIOS **1.14.0** only. Other versions can have other settings at the same places.

| Offset | The firmware's name | Value | Why |
|---|---|---|---|
| 0x109 | CFG lock | 0 Disabled | macOS can manage the processor's power itself |
| 0x183 | Overclocking lock | 0 Disabled | Lets macOS lower the voltage. Dell's BIOS sets it back at every start, see [XPSUnlock](#xpsunlock-and-the-voltage) |
| 0x0D8 | Intel Speed Shift Technology | 1 Enabled | The processor picks its own speed |
| 0x0D7 | Intel SpeedStep | 1 Enabled | |
| 0x0DA | CPU C states | 1 Enabled | The processor can rest |
| 0x0DC | Turbo Mode | 1 Enabled | |
| 0x111 | Package C State limit | 8 C10 | The deepest rest allowed |
| 0x230 | Native ASPM | 1 Enabled | macOS manages the power of the PCIe links |
| 0x392 | RC6 (Render Standby) | 1 Enabled | The graphics can rest |
| 0x432 | DVMT Pre-Allocated | 4 128M | Memory for the 4K screen |
| 0x433 | DVMT Total Gfx Mem | 3 MAX | |
| 0x437 | Above 4GB MMIO BIOS assignment | 1 Enabled | Room for Thunderbolt devices |
| 0x170 | Intel Virtualization Technology | 1 Enabled | Virtual machines |
| 0x531 | DeepSx Power Policies | 0 Disabled | A sleep state that macOS can't leave |
| 0x532, 0x539 | LAN Wake From DeepSx, Wake on LAN | 0 Disabled | The network doesn't wake the laptop |
| 0x53C, 0x53D, 0xEC3 | Wake on WLAN (three settings) | 0 Disabled | |
| 0x53A | SLP_LAN# Low on DC Power | 1 Enabled | Network chip off during sleep on battery |
| 0x53E | CLKRUN# Logic | 1 Enabled | |
| 0xEC2 | Enable USB Wake Support | 0 | A mouse doesn't wake the laptop |
| 0xEBA, 0x11DA | Wake on AC, Wake system from S5 | 0 | |
| 0xED3 | Block Sleep (S3 State) | 0 | 1 would forbid sleep |
| 0xFE2 | Enable Thunderbolt Technology Support | 1 | |
| 0xFF0, 0x1203 | Wake From Thunderbolt Devices, Wake on Dell USB-C Docks | 0 | |
| 0xFF5 | Thunderbolt Security level | 1 No Security | Devices connect without being approved in Windows first |
| 0x436 | VT-d | only shown | Leave it on |

We read these names out of Dell's own BIOS file for 1.14.0 as well, and every offset matches.

### How it works

A BIOS of this kind keeps its settings in a small block of memory on the BIOS chip, an **NVRAM variable** called `Setup` (GUID `EC87D643-EBA4-4BB5-A1E5-3F3E36B20DA9`). With 1.14.0 it is 4,718 bytes (0x126E) long, and most settings are one byte at a fixed place in it.

The pages you see with F2 come from **forms** (called IFR) that the firmware keeps in memory. For each setting they say its name, its place in the variable, the values it may have, and when to hide it. Dell hides most of them: hidden is only a mark in the form, the setting still works.

XPS BIOS uses exactly that:

1. It asks the running firmware for its forms and reads them. So the names on the screen come from your BIOS, not from our list.
2. It compares our list with the forms. A setting is written only when the name at that place is the expected one and the forms allow the value.
3. **Apply** also needs an XPS 15 9550, BIOS 1.14.0 and a `Setup` of exactly 0x126E bytes.
4. It saves the whole variable to a file. If that fails, it stops.
5. It writes the variable once, with only those bytes changed, reads it back and compares.

At the next start the BIOS reads the bytes early on, sets up the processor with them and then locks some of the registers until the power goes off. That is why a full shutdown is needed, and why no program in macOS can do the same: with CFG Lock on, bit 15 of register 0xE2 is set and the processor refuses any change to that register.

The older way is to write a byte to a place from a list on the internet (`setup_var 0x109 0x00`). It works too, but it doesn't know what is at that place in *your* BIOS. That is how laptops get broken.

## XPSUnlock and the voltage

A lower processor voltage needs the *Overclocking lock* open. BIOS 1.14.0 switches that lock back on at every start, most likely because of an attack called Plundervolt ([Dell's advisory DSA-2019-184](https://www.dell.com/support/kbdoc/en-us/000123093)). So Apply in XPS BIOS opens it for one start only.

`XPSUnlock.efi` is a tiny driver that OpenCore starts. By then the BIOS has already written its 1, and XPSUnlock writes 0 again. The *next* start reads that 0 and leaves the lock open, and so on.

- **Use it:** Install XPS EFI > *Advanced > Power > Undervolt*. The app adds the driver together with the undervolt and removes both together. The lower voltage works from the second restart on.
- **Check it:** XPS BIOS > CPU shows register 0x194 with *overclocking lock off*. The setting itself always looks locked in **Check**, because the BIOS has just rewritten it. The register is what counts.
- **What it touches:** one byte, only on an XPS 15 9550 with BIOS 1.14.0. It saves the settings once as `EFI/OC/dumps/Setup-prelock-orig.bin` and writes its last result to `xpsunlock.txt` in the same folder.
- **Switch it off:** boot argument `-xpssmc-nouv`, or turn the undervolt off in the app.

**Is that safe?** Plundervolt attacks SGX, a protected area of the processor that macOS doesn't use. Keep SGX off in the BIOS (F2 > Intel Software Guard Extensions) if you leave the lock open, above all when you also run Windows. The rest of the undervolt, with its protection against freezes, is in [Power](POWER.md#lower-processor-voltage).

## Dell's settings from macOS

*System Settings > XPSSMC > System > BIOS* has the normal settings from Dell's F2 menu: function keys, USB PowerShare, lid switch, battery charging, SpeedStep, Turbo, Bluetooth, camera, Thunderbolt and others. Most take effect at the next start.

Dell's BIOS has a list of numbered switches (*tokens*) and a call to read or set them. Dell's own Windows tools use the same call. XPSSMC reads the list from your BIOS, shows only what is on it, and accepts only the settings in [`xps_bios.h`](../source/XPSSMC/kext/xps_bios.h). Secure Boot, SATA mode, boot mode and TPM are left out on purpose, because a wrong choice there stops the laptop from starting. If a BIOS admin password is set, the BIOS refuses changes.

The hidden settings (CFG Lock, DVMT and so on) have no token. They need XPS BIOS.

## Hardware dump

At the OpenCore menu press **Space** and pick **Hardware dump (BIOS, ACPI, EC, PCI, audio)**. It takes a few minutes and saves about 25 MB in `LAPTOP-DUMP` on the EFI partition: a copy of the BIOS chip, the ACPI tables, the setup forms, and what every chip in the laptop reports. It only reads. Keep the power on until it says it is done.

Use it to compare before and after a BIOS update, or when you make ACPI tables of your own. [Its README](../source/XPSSMC/uefi/laptopdump/README.md) lists every file.

> [!CAUTION]
> - **Never share a dump or an Export as it is.** The chip copy and the variables hold your service tag, serial numbers and Windows key. The dump's text files have those blanked, an Export has nothing blanked.
> - **Don't write the chip copy back with a programmer.** The laptop doesn't let the Management Engine part be read, so that part is empty in the copy.

## Also in the download, switched off

These are small tools for people who know what they need. They are off in `config.plist` (*Misc > Tools*); set `Enabled` to true to get one into the menu.

| Tool | What it does | Maker |
|---|---|---|
| ControlMsrE2 | Shows if CFG Lock is on, and can open it on boards that allow it. XPS BIOS > CPU shows the same | OpenCore |
| OpenShell | The UEFI command line. First copy it from `Extras/efi-tools-off` to `EFI/OC/Tools` | OpenCore |
| CleanNvram | Erases NVRAM variables. There is no undo. *Reset NVRAM* in the OpenCore menu is the gentler way | OpenCore |
| RtcRw | Here it shows the CMOS memory (argument `dump`). It can write to it too | OpenCore |

## Tools from other makers

You don't need these for a 9550 with BIOS 1.14.0. They help with another BIOS version or another laptop. We link to them instead of packing them in, so you always get the maker's own file.

| Tool | What for | Licence |
|---|---|---|
| [BIOSUtilities](https://github.com/platomav/BIOSUtilities) | Takes the BIOS out of Dell's `.exe` | BSD-2-Clause Plus Patent |
| [UEFITool and UEFIExtract](https://github.com/LongSoft/UEFITool/releases) | Opens a BIOS file and saves the parts in it | BSD-2-Clause |
| [IFRExtractor-RS](https://github.com/LongSoft/IFRExtractor-RS/releases) | Turns the setup forms into readable text | BSD-2-Clause |
| [setup_var.efi](https://github.com/datasone/setup_var.efi/releases) | Reads and writes one setting from the UEFI command line | Apache-2.0 or MIT |
| [modGRUBShell](https://github.com/datasone/grub-mod-setup_var) | The older version of setup_var. Its maker recommends setup_var.efi now | GPL-3.0 |
| [RU.EFI](https://github.com/JamesAmiTw/ru-uefi) | Shows and edits variables, PCI and memory by hand. The password for the zip is on [the maker's page](https://ruexe.blogspot.com) | None given, so we may not pass it on |
| Dell's BIOS 1.14.0 | [From Dell](https://downloads.dell.com/FOLDER06130362M/1/XPS_9550_1.14.0.exe), md5 `0b68d868b6661d6b42553f11d255c006` | Dell's, so we may not pass it on |

### Read the hidden settings out of a BIOS file

For another BIOS version you need its own offsets. You need Python 3.10 or newer, UEFIExtract and ifrextractor. macOS may stop the two downloaded programs the first time: allow them in *System Settings > Privacy & Security*.

1. Download the BIOS for your model from Dell and put it into a new folder. Open Terminal in that folder and take the BIOS out of the `.exe` (use your file's name):

   ```bash
   python3 -m venv v
   v/bin/pip install 'biosutilities[pefile,lznt1]'
   v/bin/python -c "from biosutilities.dell_pfs_extract import DellPfsExtract as D; D(input_object='XPS_9550_1.14.0.exe', extract_path='dell').parse_format()"
   cp dell/Firmware/*"System BIOS"*.bin bios.bin
   ```

2. Unpack it. This makes a folder `bios.bin.dump`:

   ```bash
   ./UEFIExtract bios.bin all
   ```

3. Turn the forms into text. The part you want is called `Setup`, *PE32 image section*:

   ```bash
   find bios.bin.dump -path '*Setup/*PE32*/body.bin' -size +500k -exec cp {} Setup.bin \;
   ./ifrextractor Setup.bin verbose
   ```

4. Search the text for a setting, for example `CFG lock`. *VarOffset* is the place in the variable, and the lines below it are the values it may have.

We ran this on Linux with Dell's 1.14.0, up to the file `Setup.bin`, and found all the settings above in it. We read that file with our own reader ([`host_ifr.c`](../source/XPSSMC/uefi/xpsbios/host_ifr.c)); the ifrextractor line is its maker's.

### Change one setting with setup_var.efi

Only when XPS BIOS can't be used, and only with an offset you have read out of your exact BIOS version. This project used setup_var.efi from the OpenCore menu before XPS BIOS existed. The way with a stick below is the usual one, but we haven't tried it on the laptop.

1. Format a USB stick as FAT32. Copy `OpenShell.efi` to it as `EFI/BOOT/BOOTX64.EFI`, and `setup_var.efi` to its top level.
2. Start from the stick with **F12**. Type `fs0:` and Return. If `ls` doesn't show setup_var.efi, try `fs1:` and so on.
3. Read first, then write:

   ```
   setup_var.efi Setup:0x109
   setup_var.efi Setup:0x109=0x00
   ```

4. Shut down completely and start again. It makes no copy of the old value, so write down what step 3 showed.

## When it goes wrong

**It starts, but something is off.** XPS BIOS > **Restore** > `001` puts back what was there before the first change. Shut down completely afterwards.

**It doesn't start, or the screen stays black.** Reset the settings to Dell's own:

1. Turn the laptop off and plug the charger in.
2. Hold the power button for 30 to 35 seconds, then let go. The laptop can restart by itself a few times. This is [Dell's own way](https://www.dell.com/support/kbdoc/en-us/000125880), but the 9550 isn't on Dell's list for it, so it may do nothing.
3. If it didn't help, unplug the charger and take the bottom cover off. Unplug the battery and the small coin battery for a few minutes, as shown in [Dell's service manual](https://dl.dell.com/topicspdf/xps-15-9550-laptop_service-manual_en-us.pdf).
4. Afterwards SATA is on RAID and CFG Lock is on again. Press F2, set **SATA Operation** to **AHCI**, then use XPS BIOS > **Apply** or **Restore**.

**The BIOS itself is broken** (the light blinks three times, then six or seven times, again and again). Dell has a [BIOS recovery](https://www.dell.com/support/kbdoc/en-us/000132453):

1. *Before you need it:* format an empty USB stick as FAT32, download the BIOS for your model from Dell, rename the file to `BIOS_IMG.rcv` and copy it to the top level of the stick.
2. Plug the stick in, charge the battery to at least 25 %, and unplug the charger.
3. Hold **Ctrl + Esc** on the laptop's own keyboard and plug the charger in while you hold them.
4. Let go when the recovery screen shows, pick **Recover BIOS**, and don't switch the laptop off.

Dell says this works on laptops made from December 2015 on. The first 9550s are older than that, and an owner of one reported that it did nothing. We never needed it. The last way out is a repair shop that can write the BIOS chip with a programmer.

**Before a BIOS update:** run Export, then set everything again afterwards. Our list is for 1.14.0, the version this project was made with, and Apply refuses any other.

## What was tested

The laptop this project was made on runs with every value in [the table](#what-apply-sets). Most of them were written by an older tool, before XPS BIOS existed. **Check**, **Export**, XPSUnlock and Hardware dump (version 1.6.2, the download has 1.7.2) ran on it. All of XPS BIOS, with **Apply** and **Restore**, was tested in a virtual machine with this laptop's own forms and settings. The recovery steps come from Dell's pages and weren't needed here.
