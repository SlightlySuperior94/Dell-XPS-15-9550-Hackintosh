/*
 * SSDT-TFGF - lets Dell's wake method finish (XPSSMC, 20 Nov 2026; 1.3.5). For every boot, not a Thunderbolt test.
 *
 * Every wake from sleep, Dell's RWAK (called from _WAK -> ZWAK) stops at its first store, \_SB.PCI0.SAT0.TFGF = One:
 * TFGF lives in a firmware table macOS never has, so AppleACPIPlatform logs "[\_SB_.PCI0.SAT0.TFGF] Namespace lookup
 * failure, AE_NOT_FOUND" ... "Method parse/execution failed [\RWAK] [\ZWAK] [\_WAK]" (17:05 log) and everything after
 * it is skipped, on every wake:
 *   RWAK  native hot-plug / PME clean-up, the root ports' bus checks, Thunderbolt TINI (the "OS up" message the
 *         Alpine Ridge needs after sleep) and Signal (WFEV). Without that signal the first Thunderbolt hot-plug event
 *         after a sleep (_E42 -> WWAK: Wait (WFEV, forever)) never returns, so nothing on the USB-C port works again
 *         until a restart - and the Type-C xHCI that was in use comes back as "controller not ready".
 *   _WAK  NWAK, LPCB.SWAK, WAK (and SSDT-SLEEP's POFF after ZWAK).
 * This table only gives TFGF a home (an integer nobody else reads), so RWAK runs to its end as Dell wrote it.
 *
 * 1.3.6: \_SB.AMW0.XTIN - Dell's Thunderbolt "OS up" message (\_GPE.TINI under OSUM, exactly as RWAK sends it) for
 * XPSSMC's port reset (a USB-C device left in over a sleep: XPSSMC resets the port link 7 s after wake if the Type-C
 * xHCI does not answer, then sends this). 1 sent, 2 OSUM busy (skipped), 0 no TINI. Nothing calls it otherwise.
 *
 * 1.4.2: \_GPE.XE42 - the second pass of Dell's hot-plug handler. When the Ridge was off, _E42 sends "OS up" and, with
 * DPTF set, calls _E42 again from inside itself. That inner call creates _E42's OperationRegion SPRT a second time,
 * so ACPICA stops BOTH runs with AE_ALREADY_EXISTS (20:15 log: "[SPRT] Namespace lookup failure, AE_ALREADY_EXISTS",
 * "Method parse/execution failed [\_GPE._E42]" twice) and the plug event is lost until the next one. The config's
 * patch "_E42 re-run to XE42" (DSDT bytes LEqual DPTF One _E42, once) points that call here: the same steps as the
 * second pass (WWAK, WSUB, GNIS, PGWA, TBFF under OSUM, then SMI if SOHP, Notify), with its own region, and no further
 * re-run (an "OS up" again just ends it). Same debug strings, so XPSSMC's trace and bus tables see it.
 *
 * 1.4.17: \_SB.AMW0.XDGP - reads the lines Dell's PGOF sets when it switches the NVIDIA chip off (called at start and
 * in _WAK). Bit 0 power on, bit 1 held in reset, bit 2 the third line (0x01010004, PGOF sets 0), bit 8 valid. Reads only.
 */
DefinitionBlock ("", "SSDT", 2, "XPSSMC", "TFGF", 0x00001421)
{
    External (_SB_.PCI0.SAT0, DeviceObj)
    External (_SB_.AMW0, DeviceObj)
    External (_GPE.TINI, MethodObj)    // 0 Arguments
    External (OSUM, MutexObj)
    External (SOHP, FieldUnitObj)
    External (TBSW, IntObj)
    External (ADBG, MethodObj)    // 1 Arguments
    External (_GPE.WWAK, MethodObj)    // 0 Arguments
    External (_GPE.WSUB, MethodObj)    // 0 Arguments
    External (_GPE.GNIS, MethodObj)    // 0 Arguments
    External (_GPE.PGWA, MethodObj)    // 0 Arguments
    External (_GPE.TBFF, MethodObj)    // 0 Arguments
    External (_GPE.NTFY, MethodObj)    // 0 Arguments
    External (_SB_.PCI0.SGPI, MethodObj)    // 4 Arguments
    External (_SB_.GGOV, MethodObj)    // 1 Arguments
    External (SGGP, FieldUnitObj)
    External (PWE0, FieldUnitObj)
    External (PWG0, FieldUnitObj)
    External (PWA0, FieldUnitObj)
    External (HRE0, FieldUnitObj)
    External (HRG0, FieldUnitObj)
    External (HRA0, FieldUnitObj)

    Scope (\_SB.PCI0.SAT0)
    {
        Name (TFGF, Zero)
    }

    Scope (\_SB.AMW0)
    {
        Method (XDGP, 0, Serialized)
        {
            If (!CondRefOf (\_SB.PCI0.SGPI) || !CondRefOf (\_SB.GGOV) || !CondRefOf (\SGGP))
            {
                Return (Zero)
            }

            If ((\SGGP != One))    // 1 = the lines are GPIO pins, the only kind SGPI reads
            {
                Return (Zero)
            }

            Local0 = \_SB.PCI0.SGPI (\SGGP, \PWE0, \PWG0, \PWA0)
            Local1 = \_SB.PCI0.SGPI (\SGGP, \HRE0, \HRG0, \HRA0)
            Local2 = \_SB.GGOV (0x01010004)
            Return (((Local0 & One) | ((Local1 & One) << One) | ((Local2 & One) << 0x02) | 0x0100))
        }

        Method (XTIN, 0, Serialized)
        {
            If (CondRefOf (\_GPE.TINI))
            {
                If (!Acquire (\OSUM, 0x03E8))
                {
                    \_GPE.TINI ()
                    Release (\OSUM)
                    Return (One)
                }

                Return (0x02)
            }

            Return (Zero)
        }
    }

    Scope (\_GPE)
    {
        OperationRegion (XSPR, SystemIO, 0xB2, 0x02)    // the APM / SW SMI port, as _E42's SPRT
        Field (XSPR, ByteAcc, Lock, Preserve)
        {
            XSMP,   8
        }

        Method (XE42, 0, Serialized)
        {
            \ADBG ("XE42")
            \_GPE.WWAK ()
            \_GPE.WSUB ()
            If (\_GPE.GNIS ())
            {
                Return (Zero)
            }

            \_GPE.PGWA ()
            Acquire (\OSUM, 0xFFFF)
            Local1 = \_GPE.TBFF ()
            If ((Local1 == One))
            {
                Sleep (0x10)
                Release (\OSUM)
                \ADBG ("XE42 OS up again")
                Return (Zero)
            }

            If ((Local1 == 0x02))
            {
                \_GPE.NTFY ()
                Sleep (0x10)
                Release (\OSUM)
                \ADBG ("Disconnect")
                Return (Zero)
            }

            If ((\SOHP == One))
            {
                \ADBG ("TBT SW SMI")
                XSMP = \TBSW
            }

            Sleep (0x20)
            \_GPE.NTFY ()
            Sleep (0x10)
            Release (\OSUM)
            \ADBG ("End-of-XE42")
            Return (Zero)
        }
    }
}
