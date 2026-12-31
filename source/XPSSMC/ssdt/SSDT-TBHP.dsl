/*
 * SSDT-TBHP - Thunderbolt test stage 2: marks the Thunderbolt port as Thunderbolt for macOS (XPSSMC, 20 Nov 2026; 1.3.5)
 *
 * "PCI-Thunderbolt" on the device below the Thunderbolt root port (RP15.PXSX = the Alpine Ridge upstream port) makes
 * IOPCIFamily treat RP15 as a tunnel root parent: it keeps the widest bus / memory window for it, the Ridge as the
 * tunnel root, and the Ridge's downstream ports (all but the first) as hot-plug ports - so the Type-C xHCI and
 * anything tunnelled are removed by macOS when the Ridge drops them, instead of failing in place.
 *
 * 1.3.5: Dell's DSDT already has a PXSX._DSM in RP15 (Intel's generic Wi-Fi / WWAN one), so the 1.3.4 table did not
 * load (16:50 log: AE_ALREADY_EXISTS). The config now renames that one to XDSM (ACPI patch "RP15.PXSX._DSM to XDSM",
 * enabled with this table; 1.3.6: by its bytes "RP15PXSX" + Method + "_DSM", found once in this DSDT - OpenCore could
 * not find it by Base \_SB.PCI0.RP15.PXSX._DSM) and this _DSM answers Apple's UUID and passes every other
 * call on to Dell's XDSM. XTHP tells XPSSMC this table is loaded. If the rename is missing this table does not load
 * at all (same as stage 1).
 */
DefinitionBlock ("", "SSDT", 2, "XPSSMC", "TBHP", 0x00001350)
{
    External (_SB_.PCI0.RP15.PXSX, DeviceObj)
    External (_SB_.PCI0.RP15.PXSX.XDSM, MethodObj)    // 4 Arguments

    Scope (\_SB.PCI0.RP15.PXSX)
    {
        Method (_DSM, 4, Serialized)  // _DSM: Device-Specific Method
        {
            If ((Arg0 == ToUUID ("a0b5b7c6-1318-441c-b0c9-fe695eaf949b")))
            {
                If ((Arg2 == Zero))
                {
                    Return (Buffer (One) { 0x03 })
                }

                Return (Package (0x02) { "PCI-Thunderbolt", One })
            }

            If (CondRefOf (\_SB.PCI0.RP15.PXSX.XDSM))
            {
                Return (\_SB.PCI0.RP15.PXSX.XDSM (Arg0, Arg1, Arg2, Arg3))
            }

            Return (Buffer (One) { Zero })
        }

        Name (XTHP, One)
    }
}
