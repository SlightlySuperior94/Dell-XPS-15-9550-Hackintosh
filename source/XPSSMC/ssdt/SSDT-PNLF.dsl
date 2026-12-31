/*
 * SSDT-PNLF for the Dell XPS 15 9550 (bkl1, 17 Dec 2026) - macOS only (_OSI "Darwin"); Windows and Linux never see it.
 *
 * What it is: the ACPI backlight device macOS's AppleBacklight attaches to (APP0002 "backlight") under the iGPU,
 * \_SB.PCI0.GFX0 in Dell's DSDT (the LCD device with _BCL/_BCM/_BQC/BRT6 is there too). _UID 16 picks
 * WhateverGreen's Skylake/Kaby Lake panel table (F16T, PWM max 0x56C = 1388), the same maximum Apple's Kaby Lake
 * framebuffer (0x591B0000, fBacklightMax 1388) writes, so macOS's slider spans the panel's whole range.
 *
 * What it does NOT do (on purpose): no _INI and no MMIO. The acidanthera sample's _INI (pnlf2) read the iGPU's
 * BAR from config offset 0x10 as 32 bits; the 9550's firmware puts the 64-bit GTTMMADR above 4 GB
 * (0x2F_FE00_0000), so the low dword pointed it at 0xFE000000 and it wrote 0xC0000000 and a rescaled level into
 * the PCH's reserved range (0xFE0C8250 / 0xFE0C8254) instead of the backlight registers. Nothing needs rescaling
 * anyway: on Sunrise Point the backlight is one register (BLC_PWM_PCH_CTL2 0xC8254 = period << 16 | duty) and
 * Apple's Kaby Lake driver writes period 0x56C with every level it sets, as on real Kaby Lake Macs.
 */
DefinitionBlock ("", "SSDT", 2, "ACDT", "PNLF", 0x00000000)
{
    External (_SB_.PCI0.GFX0, DeviceObj)

    If (_OSI ("Darwin"))
    {
        Scope (\_SB.PCI0.GFX0)
        {
            Device (PNLF)
            {
                Name (_HID, EisaId ("APP0002"))  // macOS backlight
                Name (_CID, "backlight")
                Name (_UID, 0x10)                // 16: Skylake / Kaby Lake, PWM max 0x56C (WhateverGreen F16T)
                Name (_STA, 0x0B)                // present, enabled, not shown in the UI
            }
        }
    }
}
