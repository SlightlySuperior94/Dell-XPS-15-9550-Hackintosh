# LaptopDump 1.7.2 on the XPS 15 9550 (24 Dec 2026)

The hardware dump from the Acer project, X64 build, in this XPS's OpenCore picker. 1.7 reads everything 1.5 did, and now the
whole BIOS chip, the DDR4 modules, the NVMe drive's health, every GPIO pad, the power management controller, the processor's
limits, the Intel and NVIDIA graphics, the panel, USB 3, Thunderbolt, the card reader and what the firmware itself has loaded.
1.7.2 is for laptops with a slow embedded controller. The Aspire 8730G's needs 0.4 s a byte, 102 s for all 256. Up to 1.7.1 the self-starting
version read it twice, 204 s at every start with nothing on the screen (the rule "a slow one is read once" of 1.6.3 counted waits, and a wait
lasts longer there than it should). Now the clock decides: the self-starting version stops after about 5 s and keeps what it has (`ec-1.bin` is
then shorter than 256 bytes, `summary.txt` says so), the picker's dump reads all of it once. The special-key test samples that memory only on a
quick controller; on the 8730G it took minutes and could miss keys. Each line of `00-log.txt` starts with the time.

1.7.1 reads the same as 1.7. It is more careful about what it removes, and with a stick that several laptops use.

## Using it
- In the picker choose "Hardware dump (BIOS, ACPI, EC, PCI, audio)"; press Space first if it isn't shown (the installer's
  Troubleshooting option shows it straight away). Esc in the first 3 seconds cancels.
- To have Thunderbolt and the USB-C port read too, plug a USB-C device in before you switch the laptop on.
- 42 steps, numbered 1 to 43 (27 belongs to the self-starting version) and named on the screen as they start. Leave it alone except
  at step 20, which asks for the special keys (Esc skips it).
- It takes a few minutes. If the screen does not change for 5 minutes, hold the power button until the laptop is off and start the
  dump again: it leaves that step out and finishes the rest.
- A new dump replaces this laptop's older ones, see below.
- It checks the free space first and never fills the partition. Whole-chip copies are written when 24 MB stay free afterwards
  (counting the older dumps it is about to remove, and never with less than 14 MB left, or 8 MB for a moment while an older copy
  is moved over at the end), other files over 64 KB while 8 MB stay free, small ones while 2 MB do. A full XPS dump takes about
  25 MB. With less than 8 MB free it stops and says so.
- Results: `\LAPTOP-DUMP\<date-time>\` on the EFI partition it was started from (internal disk or USB stick). Collect Logs
  fetches them. `full-dump.txt` means every file is whole and names the steps left out, if any; `partial-dump.txt` means a
  file is missing or cut short, and `summary.txt` says which. The last screen says so too.

## A new dump replaces the older ones
- The older dumps go at the very end, and only when the new one is complete. A run that hangs, is cut short or misses a file removes
  nothing. Keep the power on until the last screen says the dump is done.
- Only this laptop's own dumps go (it looks at the first 48 dump folders): folders named `YYYYMMDD-HHMMSS` whose `summary.txt`
  names the same host bridge and subsystem, and the same laptop id (four digits worked out from the BIOS's own number for this laptop, too short to tell which one it is).
  So two laptops of the same model can share a stick. A dump from before 1.7 has no id: it is worked out from the SMBIOS table in that
  dump (since 1.7.1; 1.7 went by the first two alone). Without such a table it stays, and `summary.txt` counts it, unless a newer
  dump of this laptop, and of no other one, names it as the place of its BIOS chip copy (1.7 left such folders). Another laptop's
  dumps, other folders and other files stay. A laptop whose BIOS has neither a number nor a serial number gets the id "none": its
  dumps can't be told from another one's, so they all stay. Fillers that many laptops share (`0123456789`) count as no number.
- An older complete dump (from 1.5.4 on, before that they don't say that they are complete) stays when it holds a step that the new
  one left out. Any older dump, also an unfinished one, stays when it holds a better copy of the BIOS chip: a larger one, or one with
  more regions in it (the ME region can only be read in Dell's service mode, otherwise it is left empty). It also stays when its
  record of the special keys could not be copied, or when an older dump that stays has its chip copy in that folder.
- If fewer keys were recorded than in an older dump, the record with the most keys moves along as `media-keys-<date-time>.txt`.
- Only when less than 64 MB are free, unfinished dumps and complete ones that a better dump covers go before the new one starts.
  The best older dump and the best BIOS chip copy stay until the end: the largest, then the one with more regions, then one that was
  confirmed by a second read.
- When there is no room for two copies of the BIOS chip, the new dump compares the chip with the older copy, saves only the blocks
  that changed, and at the end puts them together into one whole file, checked against its MD5, before the older copy goes. If there
  is no room even for that, the older folder keeps the chip copy and `chip-kept.txt`, and `<name>.same.txt` in the new one says so.
- Only the file names the tool itself writes are removed (since 1.7.1 from a list, up to 1.7 any `.txt`, `.bin`, `.aml`, `.rom` and
  `.bmf` file), with what the Finder adds to them. Anything else you put into a dump folder stays there, and the folder with it: an
  edited ACPI table too, when you add to its whole old name (`01-DSDT-CBX3-patched.aml`). `01-DSDT-patched.aml` looks like one of the
  tool's own names, so it goes.
- No older dump is removed when `00-removing.txt` can't be written (locked in the Finder, or no room for it). `summary.txt` and the
  screen say so. Only a file of the new dump that was cut off by a full disk still goes.
- The power may go at any moment. A FAT disk frees a file's space before its name is gone, so a removal that is cut short could make
  two files share the same space later. Each single removal is therefore noted in `\LAPTOP-DUMP\00-removing.txt` first, and the next
  start finishes it before it writes anything. If something else (OpenCore's log, another system) took that space in between, or a
  folder was cut off halfway, the name goes on the list at the end of `00-removing.txt` and is never touched again, so nothing newer
  is harmed; `summary.txt` then says "Left alone". Leave `00-removing.txt` where it is. A disk repair (macOS First Aid) removes such
  a leftover, but it can cut the newer file that shares its space: copy the new dump to another disk first.
- `LaptopDumpDrv` keeps only the newest of its own automatic dumps, also when a step was skipped in it (the newest one with a
  snapshot of the input devices from after the start stays until the new one has one too). It never removes a dump made from the
  picker, a complete one or one with a copy of the BIOS chip.
  `LaptopDumpOnce` (one full dump by itself, for a picker that takes no keys) replaces this laptop's older ones like the picker
  version, and keeps only the newest of its later snapshots. Both stop at 8 dumps that they can't replace, so a laptop with the id
  "none" gets no more than 8.

## A stick that several laptops use
Each number in `00-skip.txt` (steps that stopped a laptop) and `00-running.txt` names its laptop since 1.7.1, as `25 laptop bdca`: the
laptop id in letters. Another laptop's lines stay in the file and are not skipped here. Lines without a laptop come from an older
version, or from a laptop with the id "none", and count for all; a laptop with the id "none" skips every step on the list. Press R at
the start to try the skipped steps again: when that run gets to its end, this laptop's lines and those without a laptop are taken out.
`00-full-done.txt` (LaptopDumpOnce) names its laptops the same way.

## What it does to the laptop
It only reads. No chip, setting, BIOS variable, MSR or drive register is written, apart from the address and bank selects any
read needs, which are put back. Dell's BIOS leaves the Wi-Fi card's memory (and on some laptops the sound chip's) switched off at
the picker, so that is switched on for the read and off again. It never sends anything to the touchpad or the touchscreen, never
scans the SMBus (the free-fall sensor lives there), never calls Dell's SMI interface, and sends the SSD Identify, Get Log Page and
Get Features only.

## Private and shareable files
Service tag, serial numbers, network addresses and the Windows key are looked up first and blanked (XXXX) in the text files.
Whole-chip images are exact copies and so do hold them. The log collectors must not put these into anything that is shared or
packaged: `bios-chip*.bin`, `flash-spi.bin`, `rom-top4m.bin`, `rom-window.bin`, `*-chip-*.bin`, `gpu-bios-*.bin`,
`gpu-nvhm.bin`, `edid*`, `late-*.bin`, `*-at-*.bin`, `dpcd.txt`, `spd-*.bin`, `mem-*.bin`, `smbios*.bin`, `hii.bin`, `acpi-orig\`, `pciext\`, `vars\`,
`acpi-????.bin` (the ACPI tables' memory regions), `cmos*.bin`, `igd-opregion.bin`, `ec-*.bin`,
`disk-*-identify.bin`, `nvme-*-controller.bin`, `nvme-*-namespace1.bin`, `boot-options.txt`, `uefi-vars.txt`, `vpd*`, `md5.txt`.
If summary.txt says that this laptop's own SMBIOS was not found, `acpi\` is private as well.

## Files new in 1.7
| File | What |
|---|---|
| `flash-spi.bin`, `flash.txt`, `bios-chip.txt` | the 16 MB BIOS chip, read twice and compared; parts the chipset keeps closed are FF and named in flash.txt (`bios-chip.bin` only where the chip's controller can't be used) |
| `spd-50.bin`, `spd-52.bin` ... | DDR4 modules, 512 bytes each (`smbus.txt` has them decoded) |
| `nvme.txt`, `nvme-N-*.bin` | the SSD: health, firmware slots, errors, power states |
| `pmc.txt`, `gpio.txt` | sleep and wake registers, every pad with its name and setting |
| `hostbridge.txt`, `cpu-all.txt`, `msr-all.txt` | memory timings, power limits, VT-d; every core |
| `audio.txt` | now with every volume, mute and power state of the sound chip |
| `igpu.txt`, `gop.txt`, `dpcd.txt`, `edid-aux.bin` | Intel graphics, screen modes, the panel's own registers |
| `gpu-bios-ram.bin`, `gpu-nvhm.bin`, `gpu-chip.txt` | GeForce GTX 960M |
| `xhci.txt`, `thunderbolt.txt`, `cardreader.txt` | ports and their controllers |
| `dell-smbios.txt` | which event each hotkey sends, which BIOS settings exist, the battery's design data |
| `uefi-*.txt`, `boot-options.txt`, `hii.bin`, `cmos.txt` | what the firmware has loaded, its setup forms |
| `acpi-GNVS.bin` ... | the memory the ACPI tables decide by (touchpad, graphics, Thunderbolt choices) |
| `acpi-orig\`, `acpi-orig.txt` | ACPI tables before OpenCore changed them, and the differences; not the DSDT, which OpenCore patches in place (Dell's own needs a start without OpenCore) |

`make-xps-efi.py` puts LaptopDump.efi into EFI/OC/Tools with its Misc > Tools entry; `install-xps-efi.command` (and so
Install XPS EFI.app) copies it onto the EFI partition and adds the same entry. `build.sh` rebuilds it from the source beside it
(clang + lld-link); `test/` holds the model machines it is tested on, `test/hist.c` and `rules.c` for the replacing of older dumps
and `test/cuts/` to play every disk write back as a power cut.
