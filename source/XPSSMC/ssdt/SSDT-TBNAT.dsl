/*
 * SSDT-TBNAT - Thunderbolt test stage 4: Apple's Thunderbolt driver as the connection manager (XPSSMC 1.4.0, 20 Nov 2026)
 *
 * ACPI nodes for the Alpine Ridge NHI (8086:1575): RP15.PXSX (the Ridge's upstream bridge) > DSB0 (its first
 * downstream bridge, 00.0) > NHI0 (00.0 behind it). Dell's own nodes for these (TB00 / TBTM in the "xh_rvp10" SSDT)
 * are not in this EFI: config.plist drops that table (it fails to load).
 *
 * NHI0 carries the methods Apple's NHI driver calls on its ACPI node (from Apple's MacBookPro ACPI, as osy86's
 * SSDT-TbtOnPCH has them) as stubs, nothing more:
 *   RTPC (run-time power check: the driver says the NHI may be powered down) - nothing is powered down
 *   MUST (cable plug state from the driver)                                     - nothing to pass on
 *   SXFP (late sleep force power)                                               - force power is left as it is
 * No "power-save" property: the driver keeps the NHI powered. XTNA tells XPSSMC this table is loaded: XPSSMC then
 * turns force power on after start / wake and holds Dell's ICM off before Apple's driver starts (see XPSSMC.cpp
 * 1.4.0). Only macOS sees these nodes (_STA 0 for every other OS).
 *
 * Installer: Thunderbolt test stage 4 only. Everyday (off) and stages 1 - 3 do not load it.
 */
DefinitionBlock ("", "SSDT", 2, "XPSSMC", "TBNAT", 0x00001370)
{
    External (_SB_.PCI0.RP15.PXSX, DeviceObj)

    Scope (\_SB.PCI0.RP15.PXSX)
    {
        Device (DSB0)
        {
            Name (_ADR, Zero)  // _ADR: Address
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                If (_OSI ("Darwin"))
                {
                    Return (0x0F)
                }

                Return (Zero)
            }

            Method (_RMV, 0, NotSerialized)  // _RMV: Removal Status
            {
                Return (Zero)
            }

            Device (NHI0)
            {
                Name (_ADR, Zero)  // _ADR: Address
                Name (_STR, Unicode ("Thunderbolt"))  // _STR: Description String
                Name (XTNA, One)
                Method (_STA, 0, NotSerialized)  // _STA: Status
                {
                    If (_OSI ("Darwin"))
                    {
                        Return (0x0F)
                    }

                    Return (Zero)
                }

                Method (_RMV, 0, NotSerialized)  // _RMV: Removal Status
                {
                    Return (Zero)
                }

                Method (RTPC, 1, Serialized)
                {
                    Return (Zero)
                }

                Method (MUST, 1, Serialized)
                {
                    Return (Zero)
                }

                Method (SXFP, 1, Serialized)
                {
                }
            }
        }
    }
}
