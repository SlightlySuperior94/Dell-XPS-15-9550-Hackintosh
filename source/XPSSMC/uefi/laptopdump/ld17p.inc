/* ---- power management controller 00:1f.2: how the machine last slept, woke, reset (pmc.txt) ---- */
static void pchtemp(void);
static void pmc(void) {
    u32 a0, a4, ac, act, io, pw, v;
    ps("Power management controller\r\n\r\n");
    if (!pch100() || !intel_fn(31, 2)) { ps("Not a 100 series PCH, or 00:1f.2 is hidden: not read\r\n"); flush("pmc.txt"); return; }
    act = cfg(0, 31, 2, 0x44); a0 = cfg(0, 31, 2, 0xA0); a4 = cfg(0, 31, 2, 0xA4); ac = cfg(0, 31, 2, 0xAC);
    rg("ACTL       ", act, "7 ABASE_on,8 PWRM_on");
    rg("GEN_PMCON_A", a0, "30 DC_PP_DIS,29 DSX_PP_DIS,28 AG3_PP_EN,27 SX_PP_EN,23 DISB,21 MEM_SR,18 MS4V,16 GBL_RST_STS,9 PWRBTN_LVL,7 ALLOW_L1LOW_C0,4 SMI_LOCK");
    rg("GEN_PMCON_B", a4, "18 SLPSX_STR_POL_LOCK,17 ACPI_BASE_LOCK,16 PM_DATA_BAR_DIS,15 PME_B0_S5_DIS,14 SUS_PWR_FLR,13 WOL_EN_OVRD,12 DIS_SLP_X_STRCH,9 HOST_RST_STS,3 S4ASE,2 RTC_PWR_STS,1 PWR_FLR,0 AG3E_stay_off_after_G3");
    rg("BM_CX_CNF  ", cfg(0, 31, 2, 0xA8), 0); rg("ETR3       ", ac, "31 CF9LOCK,20 CF9GR");
    { static const char *s3[4] = {"60 us", "1 ms", "50 ms", "2 s"}; ps("  SLP_S3# at least "); ps(s3[a4 >> 10 & 3]); ps(", SLP_S4# at least "); dec(4 - (a4 >> 4 & 3)); ps(a4 & 8 ? " s\r\n" : " s (bit 3 off: NOT enforced, only the built-in minimum applies)\r\n"); }
    if (a4 & 0x4000) ps("  = suspend power was lost since the bit was last cleared\r\n");
    if (a4 & 4) ps("  = RTC power was lost: CMOS battery empty or removed\r\n");
    io = cfg(0, 31, 2, 0x40) & 0xFF00;
    if ((act & 0x80) && io) {
        static const u8 o[] = {0x00, 0x04, 0x08, 0x30, 0x34, 0x40, 0x44, 0x50, 0x54, 0x80, 0x84, 0x88, 0x8C, 0x90, 0x94, 0x98, 0x9C};   /* the defined ones only: 14h-19h are never touched */
        u32 r[17]; for (int i = 0; i < 17; i++) r[i] = inl((u16)(io + o[i]));
        ps("\r\nACPI I/O block at "); hx(io, 4); nl();
        rg("PM1_STS_EN", r[0], "15 WAK,14 PCIEXPWAK,11 PRBTNOR,10 RTC,8 PWRBTN,5 GBL,4 BM,0 TMROF,30 en:PCIEXPWAK_DIS,26 en:RTC,24 en:PWRBTN,21 en:GBL,16 en:TMROF");
        rg("PM1_CNT   ", r[1], "0 SCI_EN"); ps("  SLP_TYP field "); dec(r[1] >> 10 & 7); ps(" (0 S0, 5 S3, 6 S4, 7 S5)"); nl();
        rg("SMI_EN    ", r[3], "0 GBL_SMI,2 BIOS,3 LEGACY_USB,4 SLP_SMI,5 APMC,6 SWSMI_TMR,11 MCSMI,13 TCO,14 PERIODIC,17 LEGACY_USB2,18 INTEL_USB2,27 GPIO_UNLOCK,28 ESPI,30 ME,31 XHCI");
        rg("SMI_STS   ", r[4], "2 BIOS,3 LEGACY_USB,4 SLP,5 APM,6 SWSMI_TMR,8 PM1,9 GPE0,10 GPIO,11 MCSMI,12 DEVMON,13 TCO,14 PERIODIC,15 SERIRQ,16 SMBUS,20 PCI_EXP,21 MONITOR,25 SCC,26 SPI,27 GPIO_UNLOCK,28 ESPI,29 SERIAL_IO,30 ME,31 XHCI"); rg("GPE_CTRL  ", r[5], 0); rg("DEVACT    ", r[6], 0); rg("PM2_CNT   ", r[7], 0); rg("OC_WDT    ", r[8], 0);
        for (int i = 0; i < 4; i++) {
            const char *n = i == 3 ? "18 WADT,16 LAN_WAK,15 GPIO_T2,14 ESPI,13 PME_B0(6D),12 ME_SCI,11 PME,10 BATLOW,9 PCI_EXP(69),7 SMB_WAK,6 TCOSCI,2 SWGPE,1 HOT_PLUG" : 0;
            ps("  GPE0 "); dec(32 * i); pc('-'); dec(32 * i + 31); ps(" status "); hx(r[9 + i], 8); if (n) bn(r[9 + i], n); ps(" / enable "); hx(r[13 + i], 8); if (n) bn(r[13 + i], n); nl();
        }
    }
    pw = cfg(0, 31, 2, 0x48) & 0xFFFFF000u;
    if ((act & 0x100) && pw && pw != 0xFFFFF000u && mmok(pw, 0x1000) && rr((u64)pw + 0x18) != 0xFFFFFFFFu) {
        static const struct { u16 o; const char *n, *b; } t[] = {
            {0x10, "PRSTS", "5 WOL_OVR_WK,4 bit4,0 ME_HOST_WAKE"}, {0x18, "PM_CFG", "29 ALLOW_24_OSC_SD,25 USB2_CORE_PG,21 RTC_DS_WAKE_DIS"}, {0x1C, "PM_STS", 0},
            {0x24, "PM_STS2", "14 CPU_RESET_DONE,13 ME_HBPD,12 PINSTOP,10 SMT,8 SPI,7 XCK,6 CPU_S345,4 DMI_L23,3 SMBUS,2 SP_L23,1 XHCI"},
            {0x28, "S3_PWRGATE_POL", "1 DC,0 AC"}, {0x2C, "S4_PWRGATE_POL", "1 DC,0 AC"}, {0x30, "S5_PWRGATE_POL", "15 DC,14 AC"},
            {0x34, "DSX_CFG", "2 WAKE_PIN,1 ACPRES_PD_DIS,0 LAN_WAKE_PIN"}, {0x3C, "PM_CFG2", 0}, {0xC4, "PMSYNC_TPR_CFG", "31 lock"}, {0xC8, "PMSYNC_MISC", 0},
            {0xE0, "PWRM_E0", 0}, {0xE8, "PWRM_E8", 0}, {0xFC, "ACPI_TMR_CTL", "1 ACPI_TIM_DIS"}, {0x120, "GPIO_CFG", 0},
            {0x124, "GBLRST_CAUSE0", "20 OC_WDT_ICC,19 OC_WDT,17 ME_UNCOR_ERR,16 PROC_THRM_WDT,12 SYSPWR_FLR,11 PCHPWR_FLR,10 PMC_GRST,9 ME_WDT,8 PMC_WDT,6 ME_GBL,5 PROC_TRIP,4 ME_PBO,3 PCH_CAT_TMP,2 PMC_UNC_ERR,1 PWRBTN_OVERRIDE"},
            {0x128, "GBLRST_CAUSE1", "5 ME_SET_PBO,3 HSMB_INIT_RST,2 HOST_RST_PROM,1 SX_ENTRY_TIMEOUT,0 HOST_RESET_TIMEOUT"}, {0x13C, "SLP_S0_RES", 0}, {0x200, "MODPHY_PM_CFG1", 0},
            {0x204, "MODPHY_PM_CFG2", 0}, {0x208, "MODPHY_PM_CFG3", 0}, {0x20C, "MODPHY_PM_CFG4", 0}, {0x31C, "CPPMVRIC", "22 XTALSDQDIS"},
            {0x590, "PPFEAR0", 0}, {0x594, "PPFEAR1", 0}, {0x620, "ST_PG_FDIS1", 0}, {0x624, "ST_PG_FDIS2", 0}};
        ps("\r\nPWRM block at "); hx(pw, 8); nl();
        for (u32 i = 0; i < sizeof(t) / sizeof(t[0]); i++) { v = rr((u64)pw + t[i].o); ps("  "); hx(t[i].o, 3); pc(' '); ps(t[i].n); ps(" = "); hx(v, 8); if (t[i].b) bn(v, t[i].b); nl(); }
        v = rr((u64)pw + 0x120); ps("  wake pins: GPE 0-31 = group "); hx(v & 15, 1); ps(", 32-63 = group "); hx(v >> 4 & 15, 1); ps(", 64-95 = group "); hx(v >> 8 & 15, 1); ps(" (0-8 = GPP_A-I, 9 = GPD)\r\n");
        if (rr((u64)pw + 0x24) & 0x7FFF) ps("  = PM_STS2 names what did not finish its handshake at the last sleep or reset\r\n");
    } else ps("\r\nPWRM block: switched off or silent, not read\r\n");
    if (intel_fn(31, 4)) {                                             /* TCO timer: base behind the SMBus function on this generation */
        u32 tb = cfg(0, 31, 4, 0x50) & 0xFFE0, tc = cfg(0, 31, 4, 0x54);
        if (tb && (tc & 0x100)) {
            u32 a = inw16((u16)(tb + 4)) | (u32)inw16((u16)(tb + 6)) << 16, b = inw16((u16)(tb + 8));      /* +0: reading is the count, a write would reload the timer */
            ps("\r\nTCO at "); hx(tb, 4); kv("control", tc, 8); kv("count", inw16((u16)tb) & 0x3FFu, 3); kv("initial", inw16((u16)(tb + 0x12)) & 0x3FFu, 3); nl();
            rg("TCO_STS", a, "12 DMISERR,10 DMISMI,9 DMISCI,8 BIOSWR,7 NEWCENTURY,3 TIMEOUT,2 TCO_INT,1 SW_TCO_SMI,0 NMI2SMI,20 SMLINK,17 SECOND_TIMEOUT,16 INTRUDER");
            rg("TCO_CNT", b, "12 LOCK,11 TIMER_HALTED,9 NMI2SMI_EN,8 NMI_NOW");
        }
    }
    pchtemp();
    flush("pmc.txt"); sum("Power management controller: pmc.txt\r\n");
}

/* ---- GPIO pads and other private registers through the sideband window (gpio.txt) ---- */
#define PCR(p, o) (sb | (u64)(p) << 16 | (o))
static const char *const padn[10] = {
    "RCIN#//ESPI_ALERT1#|LAD0//ESPI_IO0|LAD1//ESPI_IO1|LAD2//ESPI_IO2|LAD3//ESPI_IO3|LFRAME#//ESPI_CS#|SERIRQ//ESPI_CS1#|PIRQA#//ESPI_ALERT0#|CLKRUN#|CLKOUT_LPC0//ESPI_CLK|CLKOUT_LPC1|PME#|BM_BUSY#/ISH_GP6/SX_EXIT_HOLDOFF#|SUSWARN#/SUSPWRDNACK|SUS_STAT#//ESPI_RESET#|SUS_ACK#|CLKOUT_48|ISH_GP7|ISH_GP0|ISH_GP1|ISH_GP2|ISH_GP3|ISH_GP4|ISH_GP5",
    "CORE_VID0|CORE_VID1|VRALERT#|CPU_GP2|CPU_GP3|SRCCLKREQ0#|SRCCLKREQ1#|SRCCLKREQ2#|SRCCLKREQ3#|SRCCLKREQ4#|SRCCLKREQ5#|EXT_PWR_GATE#|SLP_S0#|PLTRST#|SPKR|GSPI0_CS#|GSPI0_CLK|GSPI0_MISO|GSPI0_MOSI|GSPI1_CS#|GSPI1_CLK|GSPI1_MISO|GSPI1_MOSI|SML1ALERT#/PCHHOT#",
    "SMBCLK|SMBDATA|SMBALERT#|SML0CLK|SML0DATA|SML0ALERT#|SML1CLK|SML1DATA|UART0_RXD|UART0_TXD|UART0_RTS#|UART0_CTS#|UART1_RXD/ISH_UART1_RXD|UART1_TXD/ISH_UART1_TXD|UART1_RTS#/ISH_UART1_RTS#|UART1_CTS#/ISH_UART1_CTS#|I2C0_SDA|I2C0_SCL|I2C1_SDA|I2C1_SCL|UART2_RXD|UART2_TXD|UART2_RTS#|UART2_CTS#",
    "SPI1_CS#|SPI1_CLK|SPI1_MISO|SPI1_MOSI|ISH_I2C2_SDA/I2C3_SDA|I2S_SFRM|I2S_TXD|I2S_RXD|I2S_SCLK|ISH_SPI_CS#|ISH_SPI_CLK|ISH_SPI_MISO|ISH_SPI_MOSI|ISH_UART0_RXD//I2C2_SDA|ISH_UART0_TXD//I2C2_SCL|ISH_UART0_RTS#|ISH_UART0_CTS#|DMIC_CLK1|DMIC_DATA1|DMIC_CLK0|DMIC_DATA0|SPI1_IO2|SPI1_IO3|ISH_I2C2_SCL/I2C3_SCL",
    "SATAXPCIE0/SATAGP0|SATAXPCIE1/SATAGP1|SATAXPCIE2/SATAGP2|CPU_GP0|SATA_DEVSLP0|SATA_DEVSLP1|SATA_DEVSLP2|CPU_GP1|SATA_LED#|USB_OC0#|USB_OC1#|USB_OC2#|USB_OC3#",
    "SATAXPCIE3/SATAGP3|SATAXPCIE4/SATAGP4|SATAXPCIE5/SATAGP5|SATAXPCIE6/SATAGP6|SATAXPCIE7/SATAGP7|SATA_DEVSLP3|SATA_DEVSLP4|SATA_DEVSLP5|SATA_DEVSLP6|SATA_DEVSLP7|SATA_SCLOCK|SATA_SLOAD|SATA_SDATAOUT1|SATA_SDATAOUT0||USB_OC4#|USB_OC5#|USB_OC6#|USB_OC7#|eDP_VDDEN|eDP_BKLTEN|eDP_BKLTCTL||",
    "FAN_TACH_0|FAN_TACH_1|FAN_TACH_2|FAN_TACH_3|FAN_TACH_4|FAN_TACH_5|FAN_TACH_6|FAN_TACH_7|FAN_PWM_0|FAN_PWM_1|FAN_PWM_2|FAN_PWM_3|GSXDOUT|GSXSLOAD|GSXDIN|GSXRESET#|GSXCLK|ADR_COMPLETE|NMI#|SMI#||||",
    "SRCCLKREQ6#|SRCCLKREQ7#|SRCCLKREQ8#|SRCCLKREQ9#|SRCCLKREQ10#|SRCCLKREQ11#|SRCCLKREQ12#|SRCCLKREQ13#|SRCCLKREQ14#|SRCCLKREQ15#|SML2CLK|SML2DATA|SML2ALERT#|SML3CLK|SML3DATA|SML3ALERT#|SML4CLK|SML4DATA|SML4ALERT#|ISH_I2C0_SDA|ISH_I2C0_SCL|ISH_I2C1_SDA|ISH_I2C1_SCL|",
    "DDPB_HPD0|DDPC_HPD1|DDPD_HPD2|DDPE_HPD3|EDP_HPD|DDPB_CTRLCLK|DDPB_CTRLDATA|DDPC_CTRLCLK|DDPC_CTRLDATA|DDPD_CTRLCLK|DDPD_CTRLDATA",
    "BATLOW#|ACPRESENT|LAN_WAKE#|PWRBTN#|SLP_S3#|SLP_S4#|SLP_A#|RESERVED|SUSCLK|SLP_WLAN#|SLP_S5#|LANPHYPC"};
static const struct { u8 port, n, own, i; u16 cfg; } padg[10] = {      /* i = dword index in HOSTSW_OWN, GPI_IS ... */
    {0xAF, 24, 0x20, 0, 0x400}, {0xAF, 24, 0x2C, 1, 0x4C0}, {0xAE, 24, 0x20, 0, 0x400}, {0xAE, 24, 0x2C, 1, 0x4C0}, {0xAE, 13, 0x38, 2, 0x580},
    {0xAE, 24, 0x40, 3, 0x5E8}, {0xAE, 24, 0x4C, 4, 0x6A8}, {0xAE, 24, 0x58, 5, 0x768}, {0xAC, 11, 0x20, 0, 0x400}, {0xAD, 12, 0x20, 0, 0x400}};
static const struct { u8 g, p; const char *w; } padw[] = {             /* what the 9550's own ACPI tables do with a pad */
    {1, 3, "touchpad interrupt"}, {1, 20, "EC event"}, {2, 8, "ACPI: 0 = GTX 960M HDMI audio off"}, {2, 15, "touchpad strap (1 = DLL06E5)"},
    {4, 7, "lid state, copied by ACPI from the EC"}, {5, 19, "panel power"}, {5, 20, "backlight on"}, {5, 21, "backlight PWM"}, {6, 16, "Thunderbolt force power"}, {8, 4, "panel hot plug"}};
static void padname(int g, int p, int fn) {            /* fn 0: the first name; else the name of native function fn */
    const char *t = padn[g]; while (p && *t) if (*t++ == '|') p--;
    for (int k = 1; k < fn; k++) { while (*t && *t != '/' && *t != '|') t++; if (*t == '/') t++; else break; }
    if (!*t || *t == '|' || *t == '/') { if (fn) { ps("native "); dec((u32)fn); } return; }
    while (*t && *t != '/' && *t != '|') pc(*t++);
}
static u64 sbreg(void) {                               /* P2SB stays hidden: its BAR if readable, else the fixed FD000000; proved by four communities */
    static const u8 port[4] = {0xAF, 0xAE, 0xAD, 0xAC};
    u32 b = cfg(0, 31, 1, 0x10); u64 sb = 0xFD000000u;
    if (!pch100()) return 0;
    if (b != 0xFFFFFFFFu && (b & 0xFF000000u)) { sb = b & 0xFF000000u; if ((b & 6) == 4 && cfg(0, 31, 1, 0x14)) return 0; }
    for (int i = 0; i < 4; i++) if (rr(PCR(port[i], 8)) != 0x300 || rr(PCR(port[i], 0xC)) != 0x400) return 0;
    return sb;
}
static void gpio(void) {
    static const char *rst[4] = {"RSMRST", "DEEP", "PLTRST", "3"}, *ev[4] = {"level", "edge", "off", "both"};
    u64 sb = sbreg();
    ps("GPIO pads of the PCH (sideband window)\r\n\r\n");
    if (!sb) { ps("The sideband window does not answer as a 100 series PCH-H: not read\r\n"); flush("gpio.txt"); sum("GPIO: sideband window not found, not read\r\n"); return; }
    ps("window "); hx((u32)sb, 8); nl();
    for (int g = 0; g < 10; g++) {
        u32 port = padg[g].port, i4 = 4u * padg[g].i, own[3];
        u32 ho = rr(PCR(port, 0xD0 + i4)), is = rr(PCR(port, 0x100 + i4)), ie = rr(PCR(port, 0x120 + i4)), gs = rr(PCR(port, 0x140 + i4)), ge = rr(PCR(port, 0x160 + i4));
        for (u32 k = 0; k < 3; k++) own[k] = k * 8 < padg[g].n ? rr(PCR(port, padg[g].own + 4 * k)) : 0;
        nl(); ps(g < 9 ? "GPP_" : "GPD"); if (g < 9) pc((char)('A' + g)); kv("driver-owned", ho, 6); kv("irq-status", is, 6); kv("irq-enable", ie, 6); kv("gpe-status", gs, 6); kv("gpe-enable", ge, 6);
        kv("miscfg", rr(PCR(port, 0x10)), 8); kv("lock", rr(PCR(port, 0x90 + 2 * i4)), 6); kv("locktx", rr(PCR(port, 0x94 + 2 * i4)), 6); nl();
        for (int p = 0; p < padg[g].n; p++) {
            u32 o = own[p >> 3] >> (4 * (p & 7)) & 15, a = padg[g].cfg + 8u * (u32)p, d0, d1, m, t;
            ps(g < 9 ? "GPP_" : "GPD"); if (g < 9) pc((char)('A' + g)); dec((u32)p); pc(' ');
            if (o) { padname(g, p, 0); ps(": owned by "); ps(o == 1 ? "the ME" : o == 2 ? "the sensor hub" : "other firmware"); ps(", not read\r\n"); continue; }
            d0 = rr(PCR(port, a)); d1 = rr(PCR(port, a + 4)); m = d0 >> 10 & 7; t = d1 >> 10 & 15;
            hx(d0, 8); pc(' '); hx(d1, 8); pc(' ');
            if (m) padname(g, p, (int)m);
            else {
                ps("GPIO["); padname(g, p, 0); ps("]"); if (!(d0 & 0x100)) { ps(" out="); dec(d0 & 1); } if (!(d0 & 0x200)) { ps(" in="); dec(d0 >> 1 & 1); }
                bn(d0, "20 IOAPIC,19 SCI,18 SMI,17 NMI,23 inverted"); if (d0 & 0x1E0000) { pc(' '); ps(ev[d0 >> 25 & 3]); }
            }
            ps(" rst="); ps(g == 9 && !(d0 >> 30) ? "DSW_PWROK" : g == 9 && d0 >> 30 == 3 ? "RSMRST" : rst[d0 >> 30]); if (t) { ps(t == 2 ? " pd5k" : t == 4 ? " pd20k" : t == 10 ? " pu5k" : t == 12 ? " pu20k" : t == 15 ? " pull=native" : " pull="); if (t != 2 && t != 4 && t != 10 && t != 12 && t != 15) hx(t, 1); }
            if (!m && (d0 & 0x100000)) { ps(" irq"); dec(d1 & 0xFF); }
            for (u32 k = 0; k < sizeof(padw) / sizeof(padw[0]); k++) if (padw[k].g == g && padw[k].p == p) { ps("   <- "); ps(padw[k].w); }
            nl();
        }
    }
    nl(); ps("Other private registers\r\n");
    { u32 r = rr(PCR(0xC3, 0x3400)), q; rg("RTC configuration", r, "31 BILD,4 upper_CMOS_38-3F_locked,3 lower_CMOS_38-3F_locked,2 upper_CMOS_on"); rg("RTC backed up control", rr(PCR(0xC3, 0x3414)) & 0xFF, "0 TOP_SWAP");
      for (u32 k = 0; k < 8; k++) { q = rr(PCR(0xC4, 0x3100 + (k & 4))) >> 8 * (k & 3) & 0xFF; ps("  PIRQ"); pc((char)('A' + k)); if (q & 0x80) ps(" off"); else { ps(" irq "); dec(q & 15); } }
      nl();
      if (intel_fn(31, 4)) rg("SMBus general control", rr(PCR(0xC6, 0xC)), "1 NO_REBOOT,0 function_off");
      rg("LPC general control", rr(PCR(0xC7, 0x3418)), 0); rg("TCO base copy in DMI", rr(PCR(0xEF, 0x2778)), "1 enabled"); }
    flush("gpio.txt"); sum("GPIO: every pad of the PCH in gpio.txt\r\n");
}

/* ---- additions to chipset(): LPC extras, ME status words, PCH thermal sensor ---- */
static void lpcmore(void) {
    if (!pch100()) return;
    u32 bc = cfg(0, 31, 0, 0xDC), m = cfg(0, 31, 0, 0x98);
    kv("  SERIRQ", cfg(0, 31, 0, 0x64) & 0xFF, 2); kv("ULKMC", cfg(0, 31, 0, 0x94), 8); kv("LGMR", m, 8); kv("FWHSEL", cfg(0, 31, 0, 0xD0), 8); kv("BDE", cfg(0, 31, 0, 0xD8) & 0xFFFF, 4); kv("BC", bc, 8); nl();
    if (m & 1) { ps("  memory range to LPC / eSPI: "); hx(m & 0xFFFF0000u, 8); ps(" 64 KB\r\n"); }
}
static void mestat(u32 b, u32 d, u32 f) {              /* 100 series meaning; call only when pch100() */
    u32 h1 = cfg(b, d, f, 0x40), h2 = cfg(b, d, f, 0x48), h3 = cfg(b, d, f, 0x60), h6 = cfg(b, d, f, 0x6C);
    static const char *op[8] = {"preboot", "M0 with UMA", "2", "3", "M3 without UMA", "M0 without UMA", "bring-up", "M0 without UMA, error"};
    if (h1 == 0xFFFFFFFFu) return;
    ps("  operation state "); ps(op[h1 >> 6 & 7]); bn(h1, "4 MANUFACTURING_MODE,5 FLASH_PARTITION_TABLE_BAD,9 firmware_ready,10 BRINGUP_LOADER_FAILED,11 update_running,24 boot_options,30 D3,31 D0i3");
    ps("; phase "); hx(h2 >> 28, 1); ps(", status "); hx(h2 >> 16 & 0xFF, 2); ps(", power event "); hx(h2 >> 24 & 15, 1); bn(h2, "4 cpu_replaced,9 low_power");
    ps("; firmware SKU "); dec(h3 >> 4 & 7); ps("; fuses (FPF) "); dec(h6 >> 30); nl();
}
static void pchtemp(void) {
    u32 id = cfg(0, 20, 2, 0), b = cfg(0, 20, 2, 0x10), c = cfg(0, 20, 2, 4); u64 s = b & 0xFFFFF000u; u32 v, t;
    if (!pch100() || id != 0xA1318086u) return;
    if ((b & 6) == 4) s |= (u64)cfg(0, 20, 2, 0x14) << 32;
    if (!(c & 2) || c == 0xFFFFFFFFu || !s || !mmok(s, 0x100)) { ps("PCH temperature sensor: memory decode off, not read\r\n"); return; }
    v = rr16(s) & 0x1FF; ps("PCH temperature ");
    if (!(mr8(s + 8) & 1) || !v) ps("sensor off"); else { dec(v / 2 > 50 ? v / 2 - 50 : 0); ps(v & 1 ? ".5 C" : " C"); }
    t = rr16(s + 0x10) & 0x1FF; ps(", shutdown at "); if (t) { dec(t / 2 > 50 ? t / 2 - 50 : 0); ps(" C"); } else ps("0 (off)");
    kv("TSEL", mr8(s + 8), 2); kv("TSC", mr8(s + 4), 2); kv("TL", rr(s + 0x40), 8); kv("TSPM", rr16(s + 0x1C), 4); kv("PHL", rr16(s + 0x60), 4); nl();
}
