# BIOS settings

Made and tried with BIOS **1.14.0**. Press **F2** at the Dell logo.

## In Dell's own menu

| Setting | Value |
|---|---|
| System Configuration > SATA Operation | **AHCI** (not RAID) |
| Secure Boot > Secure Boot Enable | **Disabled** |
| General > Advanced Boot Options | Legacy option ROMs off |
| System Configuration > USB Configuration | USB boot support on, Thunderbolt on |
| System Configuration > Thunderbolt security | **No Security** |
| Virtualization Support | Both on. VT-d may stay on |
| POST Behavior > Fastboot | **Thorough** |
| Power Management > Wake on LAN/WLAN, Block Sleep | Off |

Changing SATA from RAID to AHCI keeps an existing Windows from starting until you prepare it. Search for "Windows switch RAID to AHCI safe mode" before you change it.

## The hidden settings: XPS BIOS

Dell hides some settings that macOS cares about. This package has its own tool for them.

1. At the OpenCore menu press **Space**, then pick **XPS BIOS**.
2. **Check** shows each setting, its value now and the value we recommend. It changes nothing.
3. **Apply** writes the recommended values. It works only on an XPS 15 9550 with BIOS 1.14.0, asks first, saves a copy of the old settings, and reads everything back. **Check** ran on the real laptop, **Apply** only in a virtual machine so far ([what was tested](BIOS-TOOLS.md#what-was-tested)).
4. Shut the laptop down completely, then start it again.

[BIOS tools](BIOS-TOOLS.md) explains every menu item, how it works, the other tools, and what to do when something goes wrong.

**Restore** in the same menu puts the saved copy back. **Browse** shows every setting the firmware has. Change nothing there that you don't understand: a wrong value can keep the laptop from starting.

The ones that matter most:

| Setting | Wanted | Why |
|---|---|---|
| CFG Lock | Off | macOS can manage the processor's power itself |
| DVMT pre-allocated | 128 MB | Memory for the 4K screen |
| Package C-state limit | C10 | Lets the processor rest |
| Speed Shift, SpeedStep, Turbo | On | |
| Overclocking lock | Off | Needed for the lower voltage. Dell's BIOS switches it on again at every start, so the EFI has a small driver (XPSUnlock) for it |

### After CFG Lock is off

The EFI in the download works with CFG Lock on or off, because it has OpenCore's workaround switched on (`AppleXcpmCfgLock`). Once CFG Lock is off, macOS manages power better without the workaround. In Terminal:

```bash
bash "Finish My EFI.command" --cfg-unlocked /Volumes/EFI/EFI
```

Don't do this while CFG Lock is still on: macOS would stop with a panic at start. **XPS BIOS > CPU** shows which it is.

## If a BIOS reset happens

Taking the battery off, or holding the power button for 25 seconds or more, can put the BIOS back to Dell's own values. SATA is then on RAID and CFG Lock is on again. Set AHCI with F2, then use XPS BIOS > Apply or Restore. If the laptop doesn't start at all, see [When it goes wrong](BIOS-TOOLS.md#when-it-goes-wrong).
