# XPSBios.efi - BIOS settings for the Dell XPS 15 9550, checked against the firmware's own setup forms

Version 1.2 (20 Nov 2026, XPSSMC project; 1.0 and 1.1 the same day). One OpenCore tool in place of the older ones:

| old | what was wrong | now |
|---|---|---|
| BIOS.efi, FirmwareDump.efi (Rust, source lost) | a fixed offset list, 9 of 29 offsets with no name ("Sleep option 0x532"), written blind | every offset shown with the firmware's own name, help and allowed values |
| BIOSRead.efi / BIOSApply.efi | two identical copies of datasone's setup_var.efi; no backup | one write per run, whole variable saved first, read back |
| bios-read.nsh / bios-apply.nsh | call `setup_var.efi`, which is not on the partition | (not needed) |
| FullDump (OpenShell copy) | `dmpstore Setup -s` made 0-byte files (no `-guid`: Setup is under AMI's EC87D643-…) | Export saves every variable the forms use |
| IfrDump (modGRUBShell copy) | `setup_var -d` is not an IFR dump; nothing was ever written | Export writes `ifr.txt` (every setting) and `hii.bin` (the raw forms) |

## Menu (OpenCore picker: press Space, then "XPS BIOS")

1. **Check**: shows the project's list (the offsets the old tools wrote) next to what the firmware calls each one, the current value, the recommended value and a status. Saves `EFI\OC\dumps\bios-check.txt`. It also shows MSR 0xE2 (CFG lock), 0x1A0 and 0x3A.
   - `ok`: the value is already the recommended one.
   - `WILL CHANGE`: Apply would write it.
   - `unverified`: the old tools wrote it without a name. The firmware's name is shown, so you can decide; Apply never writes it. (1.1: none are left; every offset now has the firmware's name from the 20 Nov export.)
   - `NAME DIFFERS` or `value not allowed`: the list does not match the firmware, so it is not written.
   - `no form at this offset`.
2. **Apply**: writes only the values that are verified (the firmware's name matches and the value is allowed). It needs all of these:
   - SMBIOS shows Dell XPS 15 9550 with BIOS 1.14.0 (when Dell's tables are visible).
   - The Setup variable is 0x126E bytes, the same size the forms declare.
   - It asks for a Y first, then saves `Setup-backup-NNN.bin`, writes once and reads the value back.
3. **Topics** (1.2): the same settings grouped as CPU and power, graphics, sleep and wake, Thunderbolt and USB-C, PCIe and virtualization; open one to change it, or `R` for the topic's recommended values.
4. **Browse**: every setting the forms describe, including hidden (H) and greyed-out (G) ones. You can search by name or `0x` offset, open a setting and change it. Options come from the firmware, numeric values are range-checked, and the same backup and read-back apply.
5. **CPU** (1.2): the processor's registers, read only (CFG lock, C-state limit, SpeedStep, turbo, VT-x, power limits, HWP / EPP); `cpu.txt`.
6. **Export**: writes these files to `EFI\OC\dumps`:
   - `ifr.txt`: every setting, with its variable, offset, size, current value, options, default, help and hidden flags.
   - `hii.bin`: the firmware's raw HII export.
   - `setup.bin` and `var-<name>.bin`: the variables the forms use.
   - `bios-check.txt`.
   - 1.2: `nvram-all.txt` (every NVRAM variable), `rtc-cmos.bin`, `cpu.txt`.
7. **Restore**: puts `Setup-backup-NNN.bin` back after showing what differs. 001 is the state before XPSBios first wrote anything.

Every write is logged in `xpsbios-log.txt`. After a write, shut the machine down fully, then start it again.

OpenCore entries (the installer adds them): `XPS BIOS` (the menu, shown), `XPS BIOS Check` (Arguments `check`) and `XPS BIOS Export` (Arguments `export`), both off since 1.2. Each has Auxiliary, RealPath, TextMode and FullNvramAccess set. The installer switches the older entries off (BIOS, BIOS Read, BIOS Apply, Full Dump, IFR Dump) and leaves their files in place.

## 1.3 (30 Dec 2026, uv1: lower processor voltage from macOS)
- **Overclocking lock** (Setup 0x183, want 0) is on the project's list and in the topic CPU and power. Dell's own value is Enabled: the processor then refuses every change of its voltage until the next start. XPSSMC 1.4.22 needs it off for that part only. BIOS 1.14.0 switches it on again at every start, after it has used it: Apply here holds for one start, uefi/xpsunlock keeps it off (uv2, 31 Dec 2026).
- **CPU** also shows MSR 0x194 and whether that lock is on.
- **Tested in QEMU with the owner's forms and Setup bytes:** Check finds this one change, Apply writes it and reads it back (backup 001), a second Check has 0 to change.

## 1.2 (20 Nov 2026, owner)
- **The menu:**
  1. Check
  2. Apply
  3. Topics (new)
  4. Browse
  5. CPU (new)
  6. Export
  7. Restore
- **Topics** groups the project's settings: CPU and power, graphics, sleep and wake, Thunderbolt and USB-C, PCIe and virtualization.
  - Each line shows the firmware's own name, the value now and whether it is the recommended one.
  - A number opens the setting: its help, every value the firmware allows, and a change (backup first).
  - `R` sets the topic's marked settings to the recommended values.
- **CPU** (in place of ControlMsrE2, read only) shows:
  - MSR 0xE2 (CFG lock, package C-state limit), 0x1A0 (SpeedStep, turbo), 0x3A (VMX), 0x1A2 (TjMax), 0xCE (ratios)
  - 0x606 / 0x610 (power limits 1 and 2, locked or not)
  - HWP 0x770 / 0x771 / 0x774 (capabilities and the request with its EPP), when CPUID offers HWP
  - It is saved as `cpu.txt`; the argument `cpu` opens it directly.
- **Export** now also writes (in place of Full Dump, RtcRw and Dump Firmware):
  - `nvram-all.txt`: every NVRAM variable the firmware lists, with GUID, attributes, size and first bytes
  - `rtc-cmos.bin`: both 128-byte CMOS banks
  - `cpu.txt`
- **OpenCore:** the installer leaves one picker entry, `XPS BIOS`; Check and Export are in its menu.
  - The XPS BIOS Check / Export entries stay in the config, switched off.
  - So are BIOS, BIOS Read, BIOS Apply, Full Dump, IFR Dump, ControlMsrE2, modGRUBShell, RtcRw and Dump Firmware, whose files stay.
  - OpenShell and CleanNvram are left as they are.
- **Tested in QEMU with the owner's forms and Setup bytes:** Export (3824 settings, 54 NVRAM variables, both CMOS banks), Topics, and Check (28 of 28 ok). The CPU screen reads only on Skylake / Kaby Lake, so QEMU only shows that it skips.

## 1.1 (20 Nov 2026, from the first run on the 9550: `New logs/dumps`)
- **Several settings on one offset.** BIOS 1.14.0 has four "Package C State limit" questions on 0x111, one per CPU family, and all but one are suppressed. 1.0 took the first one, whose options stop at C7s, so it reported `value not allowed`. 1.1 takes the question whose name matches and that allows the wanted value (C10 = 8).
- **The 11 offsets that had no name are now named** from the firmware's own prompts and checked like the rest:
  - 0xD7 SpeedStep
  - 0x170 VT-x (the old tools called it a sleep option)
  - 0x532 / 0x53D LAN / WLAN wake from DeepSx
  - 0x539 Wake on LAN
  - 0x53C Wake on WLAN
  - 0x53A SLP_LAN# low on battery
  - 0xEBA Wake on AC
  - 0xFF0 Wake from Thunderbolt
  - 0x11DA Wake from S5
  - 0x1203 Wake on USB-C docks
- **Tested in QEMU with the owner's own forms and Setup bytes** (`test/mkreal.py`, test build only): all 28 writable offsets `ok`, 0 to change.

## Build

`build.sh`: builds with clang plus lld-link, with no EDK2 and no gnu-efi; the hand-written `efi.h` holds the UEFI types. The build is reproducible (`-Brepro`). It makes:
- `XPSBios.efi`, the shipped tool.
- `XPSBios-test.efi`, which adds `test/test_pkg.h`: an AMI-shaped Setup form set and variable, injected only when the firmware is not Dell's. It exists for QEMU tests.
- `host_ifr`, which runs the same IFR reader on a desktop: `host_ifr hii.bin [setup.bin]`.

On a Mac this needs Homebrew LLVM (clang + lld-link). The installer carries the prebuilt `XPSBios.efi`.

Tested in QEMU 8.2 / OVMF 2024.02: it read OVMF's 237 settings in 8 form sets. With the test forms it ran every path: check, apply (6 written, 2 refused for name / value, read back), browse edit, restore of backup 001 (byte-identical to the original), export, and the `check` argument from the shell.
