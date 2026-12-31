/*
 * SSDT-PS2K - XPS 15 9550 keyboard for VoodooPS2 2.3.7 (XPSSMC, 20 Nov 2026). Replaces the stock "Dell-Keys" profile.
 *
 * Dell-Keys was made for another Dell: it swapped media keys and F-keys (F1-F3 icon keys gave F1-F3, Play gave F4,
 * Fn+F1 gave Mute, the brightness codes became F11 / F12). Here every key does what is printed on it, and the
 * keyboard's own Fn lock (Fn + Esc, or Fn lock mode in the pane's BIOS settings) picks icon or F-key, like Windows:
 *
 *   F1 Mute  F2 / F3 Volume  F4 Previous  F5 Play / Pause  F6 Next     VoodooPS2 defaults (e020 e02e e030 e010 e022 e019)
 *   F8 Project (the keyboard sends Win+P)  -> F18 -> XPSSMC Monitor opens Displays     (macro below; was Cmd+P = Print)
 *   F9 Search  (the keyboard sends Win+S or Win+Q) -> F19 -> XPSSMC Monitor: Spotlight (macro below; was Cmd+S / Cmd+Q)
 *   F10 keyboard light: the EC itself; XPSSMC shows the level.  F11 / F12 brightness: ACPI BRT6 -> BrightnessKeys
 *     (the e005 / e006 brightness scan codes, if the keyboard sends them, are dropped so a step is never doubled)
 *   PrtScr -> F13 (VoodooPS2 default) -> XPSSMC Monitor opens the pane.  Fn + PrtScr: Wi-Fi, through HIDD / XPSSMC.
 *   Modifiers, Application key (right Windows), Caps Lock: VoodooPS2 defaults, unchanged.
 *
 * The macros only match when the keyboard sends both keys within 25 ms of each other - a person pressing Cmd+P,
 * Cmd+S or Cmd+Q is far slower than that and still gets Print / Save / Quit.
 * No stock profile is used ("RM,oem-id" XPSSMC matches none): VoodooPS2 "Default" + RMCF below.
 */
DefinitionBlock ("", "SSDT", 2, "XPSSMC", "PS2K", 0x00001330)
{
    External (_SB_.PCI0.LPCB.PS2K, DeviceObj)

    Scope (_SB.PCI0.LPCB.PS2K)
    {
        Method (_DSM, 4, NotSerialized)
        {
            If (!Arg2)
            {
                Return (Buffer (One) { 0x03 })
            }

            Return (Package (0x04)
            {
                "RM,oem-id", "XPSSMC",
                "RM,oem-table-id", "XPS-9550"
            })
        }

        Name (RMCF, Package (0x02)
        {
            "Keyboard", Package (0x08)
            {
                "Custom PS2 Map", Package (0x05)
                {
                    Package (0x00) {},
                    "e027=0",
                    "e028=0",
                    "e005=0",
                    "e006=0"
                },

                "Custom ADB Map", Package (0x03)
                {
                    Package (0x00) {},
                    "e06e=4f",
                    "e065=50"
                },

                "Macro Inversion", Package (0x0A)
                {
                    Package (0x00) {},
                    // Win+P (project) -> e06e
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0x6E, 0x00, 0x00, 0x00, 0x00, 0x02, 0x5B, 0x01, 0x19 },
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0xEE, 0x00, 0x00, 0x00, 0x00, 0x01, 0x99, 0x02, 0xDB },
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0xEE, 0x00, 0x00, 0x00, 0x00, 0x02, 0xDB, 0x01, 0x99 },
                    // Win+S (search) -> e065
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0x65, 0x00, 0x00, 0x00, 0x00, 0x02, 0x5B, 0x01, 0x1F },
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0xE5, 0x00, 0x00, 0x00, 0x00, 0x01, 0x9F, 0x02, 0xDB },
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0xE5, 0x00, 0x00, 0x00, 0x00, 0x02, 0xDB, 0x01, 0x9F },
                    // Win+Q (search on some Dell keyboards) -> e065
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0x65, 0x00, 0x00, 0x00, 0x00, 0x02, 0x5B, 0x01, 0x10 },
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0xE5, 0x00, 0x00, 0x00, 0x00, 0x01, 0x90, 0x02, 0xDB },
                    Buffer (0x0C) { 0xFF, 0xFF, 0x02, 0xE5, 0x00, 0x00, 0x00, 0x00, 0x02, 0xDB, 0x01, 0x90 }
                },

                "MaximumMacroTime", 25000000
            }
        })
    }
}
