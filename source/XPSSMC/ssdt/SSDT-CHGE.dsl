/*
 * Intel ACPI Component Architecture
 * AML/ASL+ Disassembler version 20260930 (64-bit version)
 * Copyright (c) 2000 - 2026 Intel Corporation
 * 
 * Disassembling to symbolic ASL+ operators
 *
 * Disassembly of SSDT-CHGE.aml
 *
 * Original Table Header:
 *     Signature        "SSDT"
 *     Length           0x0000004B (75)
 *     Revision         0x02
 *     Checksum         0x40
 *     OEM ID           "XPSSMC"
 *     OEM Table ID     "CHGE"
 *     OEM Revision     0x00001000 (4096)
 *     Compiler ID      "INTL"
 *     Compiler Version 0x20260930 (539363632)
 */
DefinitionBlock ("", "SSDT", 2, "XPSSMC", "CHGE", 0x00001000)
{
    External (CHGE, FieldUnitObj)

        If (_OSI ("Darwin"))
    {
        If (CondRefOf (\CHGE))
        {
            \CHGE = Zero
        }
    }
}

