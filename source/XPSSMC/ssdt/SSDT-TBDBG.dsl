/*
 * SSDT-TBDBG - records the firmware's own Thunderbolt debug strings (XPSSMC, 20 Nov 2026; 1.3.5). Changes no behaviour.
 *
 * Dell's DSDT is Intel's Thunderbolt reference code: every step (_E42 "TBT-HP-Handler", "OS_Up_Received", TINI / OSUP
 * "Cmd acknowledged", "Dev gone", "Notify RP15", PGWA "Link Enable", WSUB, ...) calls ADBG (x), and ADBG only passes
 * it on when a method \MDBG exists - on this laptop none does. This one keeps the last 64 values in \_SB.AMW0.XDBP and
 * counts them in XDCN; XPSSMC reads them every second and writes them to the kernel log ("ACPI: ...").
 *
 * 1.3.5: everything XPSSMC reads lives in AMW0's scope: AppleACPIPlatform's evaluateObject () only takes names
 * relative to a device (absolute names returned 0xe00002c2), so root names (\MDCN, the GNVS fields) were unreadable.
 *   XDCN / XDBP  the trace ring          XTGN  Thunderbolt GNVS settings (TBTS TBSE NOHP SOHP TNAT CF2T CPGN FPAT
 *   XTFP         \_GPE.TFPS: force-power GPIO state (read only)                 FPEN FPGN FPLV)
 * It is part of the installer's Thunderbolt test stages only (Off: not loaded).
 *
 * 1.4.2: XSOH (x) - the one method here that can change something, and only when XPSSMC calls it (stages 2+):
 *   XSOH (0) / XSOH (1) set Dell's SOHP (GNVS) and XSOH (2) only reads it; all return the old value. With SOHP 1
 *   Dell's _E42 sends SMI 0xBC ("TBT SW SMI"), and the firmware then renumbers the Ridge's bridges behind macOS (19:34
 *   and 18:44 logs: the Type-C xHCI read ffff right after it, every time). With SOHP 0 the same _E42 only notifies
 *   RP15 and macOS numbers the buses. GNVS is set again by the firmware at each boot.
 *   The ring holds 128 (64 lost 26 messages of one force-power-on storm in the 20:15 log); XPSSMC 1.4.2 takes its
 *   size from the package.
 */
DefinitionBlock ("", "SSDT", 2, "XPSSMC", "TBDBG", 0x00001420)
{
    External (_SB_.AMW0, DeviceObj)
    External (_GPE.TFPS, MethodObj)    // 0 Arguments
    External (TBTS, FieldUnitObj)
    External (TBSE, FieldUnitObj)
    External (NOHP, FieldUnitObj)
    External (SOHP, FieldUnitObj)
    External (TNAT, FieldUnitObj)
    External (CF2T, FieldUnitObj)
    External (CPGN, FieldUnitObj)
    External (FPAT, FieldUnitObj)
    External (FPEN, FieldUnitObj)
    External (FPGN, FieldUnitObj)
    External (FPLV, FieldUnitObj)

    Scope (\_SB.AMW0)
    {
        Name (XDCN, Zero)
        Name (XDBP, Package (0x80)    // Zeros, not empty: an uninitialized element may not convert for macOS
        {
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero,
            Zero, Zero, Zero, Zero, Zero, Zero, Zero, Zero
        })
        Mutex (XDMX, 0x00)

        Method (XTGN, 0, Serialized)
        {
            Name (P, Package (0x0B) {})
            P [Zero] = \TBTS
            P [One] = \TBSE
            P [0x02] = \NOHP
            P [0x03] = \SOHP
            P [0x04] = \TNAT
            P [0x05] = \CF2T
            P [0x06] = \CPGN
            P [0x07] = \FPAT
            P [0x08] = \FPEN
            P [0x09] = \FPGN
            P [0x0A] = \FPLV
            Return (P)
        }

        Method (XSOH, 1, Serialized)
        {
            Local0 = \SOHP
            If ((Arg0 <= One))
            {
                \SOHP = Arg0
            }

            Return (Local0)
        }

        Method (XTFP, 0, NotSerialized)
        {
            If (CondRefOf (\_GPE.TFPS))
            {
                Return (\_GPE.TFPS ())
            }

            Return (Ones)
        }
    }

    Method (\MDBG, 1, Serialized)
    {
        /* no _OSI here: the config renames _OSI to XOSI, and XOSI ("Darwin") is not true */
        If (!Acquire (\_SB.AMW0.XDMX, 0x0064))
        {
            \_SB.AMW0.XDBP [(\_SB.AMW0.XDCN & 0x7F)] = Arg0
            \_SB.AMW0.XDCN++
            Release (\_SB.AMW0.XDMX)
        }

        Return (Zero)
    }
}
