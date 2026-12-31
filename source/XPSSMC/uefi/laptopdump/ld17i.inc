/* ==== 1.7 Intel HD graphics Gen9 (Skylake 8086:19xx): igpu.txt, dpcd.txt, edid-aux.bin. Reads only what the
   firmware left powered; no power well, forcewake, panel power or clock is ever switched. ==== */
static u64 gG;                                                /* GTTMMADR, BAR 0 of 00:02.0 */
static u32 G(u32 o) { return rr(gG + o); }
static u32 gwell(void) { return G(0x45400) | G(0x45404); }     /* state bits: 30 well 2, 28 well 1, 0 misc IO */
typedef struct { u32 o; u16 n; u8 w; const char *t; } GREG;   /* w: 0 always on, 1 power well 1, 2 + misc IO, 3 power well 2 */
/* Never in this list: 6402C / 6412C.. (reading takes the AUX mutex), C5108 (reading takes the GMBUS), C510C (FIFO). */
static const GREG gReg[] = {
    {0x45400, 4, 0, "PWR_WELL_CTL BIOS driver KVMR debug"}, {0x42000, 1, 0, "FUSE_STATUS"}, {0x45504, 1, 0, "DC_STATE_EN"}, {0x51000, 1, 0, "DFSM"},
    {0x145948, 1, 0, "GT_PERF_STATUS"}, {0x145994, 2, 0, "RP_STATE_LIMITS CAP"}, {0x138060, 1, 0, "GT_CORE_STATUS"}, {0x138108, 1, 0, "RC6_RESIDENCY"},
    {0x42014, 1, 1, "FUSE_STRAP"}, {0x46000, 1, 1, "CDCLK_CTL"}, {0x46010, 2, 1, "LCPLL1_CTL LCPLL2_CTL"}, {0x46040, 1, 1, "DPLL2 enable (WRPLL_CTL1)"},
    {0x46060, 1, 1, "DPLL3 enable (WRPLL_CTL2)"}, {0x6C040, 6, 1, "DPLL1-3 CFGCR1 CFGCR2"}, {0x6C058, 3, 1, "DPLL_CTRL1 CTRL2 STATUS"},
    {0x45008, 1, 1, "DBUF_CTL"}, {0x45270, 1, 1, "WM_LINETIME_A"}, {0x4F060, 1, 1, "SWF18"}, {0x43208, 1, 1, "FBC_CONTROL"},
    {0x44200, 1, 1, "MASTER_IRQ"}, {0x44440, 4, 1, "DE_PORT ISR IMR IIR IER"}, {0x44460, 4, 1, "DE_MISC ISR IMR IIR IER"}, {0x44030, 1, 1, "DDI A HOTPLUG"},
    {0x64000, 1, 1, "DDI_BUF_CTL_A"}, {0x64040, 2, 1, "DP_TP_CTL_A STATUS"}, {0x64E00, 20, 1, "DDI_BUF_TRANS_A"}, {0x6C00C, 1, 1, "DISPIO_CR_TX_BMU_CR0"},
    {0x6F400, 1, 1, "TRANS_DDI_FUNC_CTL_EDP"}, {0x6F410, 1, 1, "TRANS_MSA_MISC_EDP"}, {0x6F000, 6, 1, "EDP HTOTAL HBLANK HSYNC VTOTAL VBLANK VSYNC"},
    {0x6F030, 8, 1, "EDP DATA_M1 N1 M2 N2 LINK_M1 N1 M2 N2"}, {0x7F008, 1, 1, "TRANSCONF_EDP"},
    {0x6F800, 1, 1, "PSR_CTL"}, {0x6F840, 2, 1, "PSR_STATUS PERF_CNT"}, {0x6F860, 1, 1, "PSR_DEBUG"}, {0x6F900, 1, 1, "PSR2_CTL"},
    {0xC2000, 2, 1, "SOUTH_CHICKEN1 2"}, {0xC2014, 1, 1, "SFUSE_STRAP"}, {0xC4000, 4, 1, "SDE ISR IMR IIR IER"}, {0xC4030, 1, 1, "SHOTPLUG_CTL"},
    {0xC403C, 1, 1, "SHOTPLUG_CTL2"}, {0xC6204, 1, 1, "PCH_RAWCLK_FREQ"}, {0xC7200, 5, 1, "PP STATUS CONTROL ON OFF DIVISOR"}, {0xC8250, 2, 1, "BLC_PWM_PCH_CTL1 2"},
    {0xC5100, 2, 1, "GMBUS0 1"}, {0xC5110, 1, 1, "GMBUS4"}, {0xC5120, 1, 1, "GMBUS5"},
    {0x48250, 2, 2, "BLC_PWM_CPU_CTL2 CTL"}, {0x48400, 1, 2, "UTIL_PIN_CTL"}, {0x64010, 6, 2, "DP_AUX_CTL_A DATA1-5"},
    {0x64100, 1, 3, "DDI_BUF_CTL_B"}, {0x64200, 1, 3, "DDI_BUF_CTL_C"}, {0x64300, 1, 3, "DDI_BUF_CTL_D"}, {0x64400, 1, 3, "DDI_BUF_CTL_E"},
    {0x64E60, 20, 3, "DDI_BUF_TRANS_B"}, {0x64EC0, 20, 3, "DDI_BUF_TRANS_C"}, {0x64F20, 20, 3, "DDI_BUF_TRANS_D"}, {0x64F80, 20, 3, "DDI_BUF_TRANS_E"},
    {0x60400, 1, 3, "TRANS_DDI_FUNC_CTL_A"}, {0x61400, 1, 3, "TRANS_DDI_FUNC_CTL_B"}, {0x62400, 1, 3, "TRANS_DDI_FUNC_CTL_C"}};
/* the pipe that feeds the panel; + 0x1000 / 0x2000 for pipe B / C */
static const GREG gPipe[] = {
    {0x6001C, 1, 0, "PIPESRC"}, {0x70030, 1, 0, "PIPE_MISC"}, {0x70180, 1, 0, "PLANE_CTL_1"}, {0x70188, 3, 0, "PLANE STRIDE POS SIZE"}, {0x7019C, 1, 0, "PLANE_SURF"},
    {0x701A4, 1, 0, "PLANE_OFFSET"}, {0x701AC, 1, 0, "PLANE_SURFLIVE"}, {0x70240, 8, 0, "PLANE_WM_1 level 0-7"}, {0x70268, 1, 0, "PLANE_WM_TRANS"},
    {0x70278, 2, 0, "PLANE_BUF_CFG NV12, plane"}, {0x70080, 2, 0, "CURCNTR CURBASE"}, {0x70140, 1, 0, "CUR_WM_0"}, {0x7017C, 1, 0, "CUR_BUF_CFG"}};
static void grow(u32 o, u32 n, const char *t) {
    ps("  "); hx(o, 6); pc(' ');
    for (u32 i = 0; i < n; i++) { pc(' '); hx(G(o + 4 * i), 8); }
    ps("  "); ps(t); nl();
}
static const char *const gRate[8] = {"5.4", "2.7", "1.62", "3.24", "2.16", "4.32", "?", "?"};
static const u32 gSym[8] = {540000, 270000, 162000, 324000, 216000, 432000, 0, 0};        /* link symbol clock, kHz */
static void pwmline(void) {
    u32 c1 = G(0xC8250), c2 = G(0xC8254), inc = G(0xC2000) & 1 ? 128 : 16, per = c2 >> 16, du = c2 & 0xffff;
    ln("backlight PWM (PCH)"); ps(c1 >> 31 ? "on" : "OFF"); ps(c1 >> 29 & 1 ? ", active low" : ", active high");
    ps(", period "); dec(per); ps(" x "); dec(inc); ps(" / 24 MHz = "); dec(per ? 24000000 / (per * inc) : 0); ps(" Hz, duty "); dec(du);
    ps(" = "); dec(per ? du * 100 / per : 0); ps(" %"); nl();
    chip("Backlight as the BIOS left it: PWM "); chipdec(per ? 24000000 / (per * inc) : 0); chip(" Hz, "); chipdec(per ? du * 100 / per : 0); chip(" %\r\n");
}
static void ppsline(void) {
    u32 s = G(0xC7200), c = G(0xC7204), a = G(0xC7208), b = G(0xC720C), d = G(0xC7210);
    ln("panel power"); ps(s >> 31 ? "on" : "OFF"); ps(", state "); dec(s & 15); ps(c & 8 ? ", VDD forced" : ""); ps(c & 4 ? ", backlight enabled" : ", backlight disabled");
    ps(c & 2 ? ", off at reset" : ""); nl();
    ln("panel delays, ms"); ps("power to AUX/HPD (T1+T3) "); dec((a >> 16 & 0x1fff) / 10); ps(", to backlight on (T8) "); dec((a & 0x1fff) / 10);
    ps(", backlight off to video off (T9) "); dec((b & 0x1fff) / 10); ps(", video off to power off (T10) "); dec((b >> 16 & 0x1fff) / 10);
    ps(", power cycle (T11+T12) "); dec((d & 31) ? ((d & 31) - 1) * 100 : 0); nl();
}
static void linkline(void) {
    u32 b = G(0x64000), f = G(0x6F400), t = G(0x64040), pll = G(0x6C05C) >> 1 & 3, c = G(0x6C058) >> (6 * pll), ov = G(0x6C05C) & 1, r = c >> 1 & 7;
    u32 lanes = (b >> 1 & 7) + 1, e = b >> 24 & 15, lm = G(0x6F040), nn = G(0x6F044), px = muldiv(gSym[r], lm & 0xffffff, nn & 0xffffff);
    u32 ht = (G(0x6F000) >> 16 & 0x1fff) + 1, vt = (G(0x6F00C) >> 16 & 0x1fff) + 1;
    static const char *const bpc[8] = {"8", "10", "6", "12", "?", "?", "?", "?"}, *const tp[8] = {"pattern 1", "pattern 2", "idle", "normal", "pattern 3", "?", "?", "?"};
    ln("panel link"); ps(b >> 31 ? "on, " : "OFF, "); dec(lanes); ps(" lanes at "); ps(gRate[r]); ps(" Gbit/s, DPLL"); dec(pll); ps(ov ? "" : " (default)");
    ps(c >> 4 & 1 ? ", spread spectrum ON" : ", no spread spectrum"); ps(", "); ps(bpc[f >> 20 & 7]); ps(" bits per colour, "); ps(tp[t >> 8 & 7]); ps(t >> 18 & 1 ? ", enhanced framing" : ""); nl();
    ln("panel mode"); dec((G(0x6F000) & 0x1fff) + 1); ps(" x "); dec((G(0x6F00C) & 0x1fff) + 1); ps(", total "); dec(ht); ps(" x "); dec(vt);
    ps(", pixel clock "); milli(px); ps(" MHz, refresh "); milli(muldiv(px, 1000000, ht * vt)); ps(" Hz"); nl();
    u32 z = G(0x64E00) & 0x7fffffff;
    ln("drive levels"); ps(z == 0x18 ? "low-voltage eDP table" : z == 0x2016 ? "standard DP table" : "table of another kind"); ps(", entry "); dec(e > 9 ? 9 : e);
    ps(" = "); hx(G(0x64E00 + 8 * (e > 9 ? 9 : e)), 8); pc(' '); hx(G(0x64E04 + 8 * (e > 9 ? 9 : e)), 8); nl();
    chip("Panel as the BIOS left it: "); chipdec(lanes); chip(" lanes at "); chip(gRate[r]); chip(c >> 4 & 1 ? " Gbit/s, spread spectrum on\r\n" : " Gbit/s, no spread spectrum\r\n");
}
static int gstamp(u32 p, u32 *n, u32 *t) { for (int i = 0; i < 5; i++) { *n = G(0x70040 + p); *t = G(0x70048 + p); if (G(0x70040 + p) == *n) return 1; } return 0; }
static void pipeline(u32 p) {
    u32 c = G(0x70180 + p), m = G(0x70030 + p), n0, t0, n1, t1;
    static const char *const til[8] = {"linear", "X", "?", "?", "Y", "Yf", "?", "?"}, *const dm[4] = {"spatial", "ST1", "ST2", "temporal"};
    ln("picture"); ps(c >> 31 ? "plane on, format " : "plane OFF, format "); dec(c >> 24 & 15); ps(", "); ps(til[c >> 10 & 7]); ps(", address "); hx(G(0x701AC + p) & 0xfffff000, 8);
    ps(m >> 4 & 1 ? ", dither " : ", no dither"); if (m >> 4 & 1) ps(dm[m >> 2 & 3]); nl();
    if (!(G(0x7F008) >> 30 & 1) || !gstamp(p, &n0, &t0)) return;
    gStall(500000);
    if (gstamp(p, &n1, &t1) && t1 != t0) { ln("measured refresh"); milli(muldiv(n1 - n0, 1000000000, t1 - t0)); ps(" Hz over "); dec(n1 - n0); ps(" frames"); nl(); }
}

/* ---- DP AUX channel A: DPCD reads and EDID, as Linux intel_dp_aux.c / drm_dp_helper.c do them ---- */
static int gAuxBad;
static int auxx(const u8 *t, u32 n, u8 *r) {                  /* one request, up to 5 tries; bytes of the reply, 0 = none */
    for (int k = 0; k < 5; k++) {
        u32 c = 0; int i;
        for (i = 0; ((c = G(0x64010)) >> 31) && i < 30; i++) gStall(100);
        if (c >> 31) { gAuxBad = 1; return 0; }
        for (u32 a = 0; a < n; a += 4) {
            u32 v = 0;
            for (u32 b = 0; b < 4; b++) v = v << 8 | (a + b < n ? t[a + b] : 0);
            rw(gG + 0x64014 + a, v);
        }
        rw(gG + 0x64010, 0xDE00023Fu | n << 20);              /* go, clear old status, 1600 us, 32 + 18 sync pulses */
        for (i = 0; ((c = G(0x64010)) >> 31) && i < 200; i++) gStall(50);
        if (c >> 31) { gAuxBad = 1; return 0; }
        rw(gG + 0x64010, c | 0x52000000u);                    /* done, time-out, receive error: write 1 to clear */
        u32 l = c >> 20 & 31;
        if (c & 0x10000000) continue;
        if ((c & 0x02000000) || !(c & 0x40000000) || !l || l > 20) { gStall(500); continue; }
        for (u32 a = 0; a < l; a++) r[a] = (u8)(G(0x64014 + (a & ~3u)) >> (24 - 8 * (a & 3)));
        return (int)l;
    }
    gAuxBad = 1;
    return 0;
}
/* q: 9 native read, 4 / 5 I2C write / read that stays open, 1 I2C read that ends. n = 0: address only. -1 = refused */
static int auxm(u32 q, u32 a, u32 n, const u8 *w, u8 *o) {
    u8 t[20] = {(u8)(q << 4 | (a >> 16 & 15)), (u8)(a >> 8), (u8)a, (u8)(n - 1)}, r[20]; u32 tn = n ? 4 : 3;
    for (u32 i = 0; w && i < n; i++) t[tn++] = w[i];
    for (int k = 0; k < 32 && !gAuxBad; k++) {
        UN tp = tplup(); int l = auxx(t, tn, r); tpldown(tp);
        if (!l) return -1;
        u32 s = r[0] >> 4;
        if ((s & 3) == 1 || (!(q & 8) && (s >> 2 & 3) == 1)) return -1;
        if ((s & 3) || (s >> 2 & 3) || (u32)--l > n || ((q & 8) && (u32)l != n)) { gStall(500); continue; }
        for (int i = 0; o && i < l; i++) o[i] = r[1 + i];
        return l;
    }
    return -1;
}
static const char *aux_no(void) {                             /* why the panel can't be asked now; 0 = it can */
    u32 w = gwell(), c;
    if (!(w >> 28 & 1) || !(w & 1) || (G(0x45504) & 0xB)) return "the display's power is off or saving";
    if ((G(0x64000) & 0x80000001u) != 0x80000001u) return "the panel's port is off";
    if ((G(0xC7200) & 0xB800000Fu) != 0x80000008u) return "the panel is not fully powered on";
    if ((G(0x6F800) | G(0x6F900)) >> 31) return "panel self refresh is on (the hardware uses the channel itself)";
    c = G(0x64010);
    if (c >> 31) return "the channel is busy";
    return 0;
}
static const struct { u16 a; u8 n; const char *t; } gDp[] = {
    {0x000, 16, "receiver capabilities"}, {0x010, 16, "eDP link rates, x 200 kHz"}, {0x020, 16, "MST, audio, ALPM caps"}, {0x060, 16, "DSC caps"}, {0x070, 8, "PSR caps"}, {0x090, 1, "FEC caps"},
    {0x100, 16, "link configuration"}, {0x110, 16, "link configuration 2"}, {0x170, 1, "PSR enable"}, {0x200, 16, "sink and lane status"}, {0x300, 12, "source OUI"}, {0x400, 12, "sink OUI, device, revisions"},
    {0x500, 12, "branch OUI"}, {0x600, 1, "power state"}, {0x700, 16, "eDP display control caps"}, {0x720, 16, "backlight and display control"}, {0x730, 16, "backlight control 2"}, {0x740, 16, "regional backlight"},
    {0x2200, 16, "extended capabilities"}};
/* Not asked: 201-class writes of any kind, 210-217 and 281-282 (error counters, may clear when read), 218-27F (test), 310-3FF and
   40C-4FF (vendor), 1000-17FF (MST messages), 68000-695FF (HDCP), F0000+ (repeaters). */
static void edpaux(void) {
    static u8 d[0x800], e[256]; u32 sv[6], z = 0; u8 x; int n = 0, tot = 128;
    ps("The panel's own registers (DPCD) and EDID, asked over DisplayPort AUX channel A. Only read commands are sent, and one address byte that says where the EDID is read from.\r\n\r\n");
    const char *no = aux_no();
    if (no) { ps("Not read: "); ps(no); ps(".\r\n"); flush("dpcd.txt"); sum("Panel DPCD: not read, "); sum(no); sum("\r\n"); return; }
    for (u32 i = 0; i < 6; i++) sv[i] = G(0x64010 + 4 * i);
    gAuxBad = 0;
    (void)auxm(9, 0, 1, 0, &x);                               /* Linux: the first read after a pause may be junk */
    for (u32 i = 0; i < sizeof(gDp) / sizeof(*gDp) && !gAuxBad; i++) {
        u8 t[16]; u32 a = gDp[i].a;
        if (a == 0x2200 && !(d[0x0E] & 0x80)) continue;
        ps(gDp[i].t); nl();
        if (auxm(9, a, gDp[i].n, 0, t) != gDp[i].n) { ps("  not answered\r\n"); continue; }
        hexrows(t, gDp[i].n, a); z++;
        for (u32 k = 0; k < gDp[i].n && a + k < sizeof(d); k++) d[a + k] = t[k];
    }
    if (d[0]) {
        nl(); ln("panel"); ps("DPCD "); dec(d[0] >> 4); pc('.'); dec(d[0] & 15); ps(", up to "); dec(d[2] & 31); ps(" lanes at "); milli(d[1] * 270); ps(" Gbit/s; set to "); dec(d[0x101] & 31); ps(" lanes at "); milli(d[0x100] ? d[0x100] * 270u : v16(d + 0x10 + 2 * (d[0x115] & 7)) / 5); nl();       /* 0: eDP 1.4 rate table, in 200 kHz */
        ln("spread spectrum"); ps(d[3] & 1 ? "the panel accepts it" : "the panel does NOT say it accepts it"); ps(d[0x107] & 0x10 ? ", told ON" : ", told off"); ps((G(0x6C058) >> (6 * (G(0x6C05C) >> 1 & 3) + 4) & 1) ? ", PLL ON" : ", PLL off"); nl();
        ln("lanes 0-3"); hx(d[0x202], 2); hx(d[0x203], 2); ps(", aligned "); dec(d[0x204] & 1); { u32 c = d[0x101] & 31, m = c == 4 ? 0x7777 : c == 2 ? 0x77 : 7; ps(c && (v16(d + 0x202) & m) == m && (d[0x204] & 1) ? " (all used lanes locked)" : " (NOT all locked)"); } nl();
        ln("self refresh"); ps(d[0x70] ? "panel supports PSR version " : "not supported "); dec(d[0x70]); nl();
        ln("panel backlight"); ps("caps "); hx(d[0x701], 2); hx(d[0x702], 2); ps(d[0x702] & 2 ? ", can be set over AUX" : ", PWM pin only"); ps(", mode "); hx(d[0x721] & 3, 1); ps(d[0x721] & 0x10 ? ", dynamic ON" : ""); ps(", brightness "); hx(d[0x722], 2); hx(d[0x723], 2); ps(!(d[0x701] & 4) ? ", switched by its enable pin" : d[0x720] & 1 ? ", on" : ", off"); nl();
    }
    x = 0;
    int ad = gAuxBad ? -1 : auxm(4, 0x50, 0, 0, 0);
    if (!ad) {
        if (!auxm(4, 0x50, 1, &x, 0) && !auxm(5, 0x50, 0, 0, 0))
            while (n < tot) {
                int l = auxm(5, 0x50, tot - n > 16 ? 16 : (u32)(tot - n), 0, e + n);
                if (l <= 0) break;
                n += l;
                if (n == 128 && tot == 128 && e[126] && e[126] != 0xFF) tot = 256;
            }
    }
    if (!gAuxBad) (void)auxm(1, 0x50, 0, 0, 0);               /* end of the I2C transfer, also after a refused address */
    if (n >= 128) {
        x = 0; for (int i = 0; i < 128; i++) x += e[i];
        fwrite_all("edid-aux.bin", e, (UN)n);
        nl(); ps("EDID straight from the panel: "); dec((u32)n); ps(" bytes in edid-aux.bin, checksum "); ps(x ? "WRONG" : "right"); ps(" (serial number left out below)"); nl();
        memset(e + 12, 0, 4); for (int i = 54; i < 126; i += 18) if (!e[i] && !e[i + 1] && e[i + 3] == 0xFF) memset(e + i + 5, 0x2E, 13);
        hexrows(e, (u32)n, 0);
    } else ps("\r\nEDID over AUX: not answered.\r\n");
    if (!(G(0x64010) >> 31)) { for (u32 i = 1; i < 6; i++) rw(gG + 0x64010 + 4 * i, sv[i]); rw(gG + 0x64010, sv[0] & 0x2DFFFFFFu); }
    if (gAuxBad) ps("The channel stopped answering; the rest was not asked.\r\n");
    flush("dpcd.txt");
    sum(z ? "Panel DPCD: read" : "Panel DPCD: no answer"); sum(n >= 128 ? ", EDID read (dpcd.txt, edid-aux.bin)\r\n" : ", no EDID (dpcd.txt)\r\n");
    if (d[0]) { chip("Panel controller: DPCD "); chipdec(d[0] >> 4); chip("."); chipdec(d[0] & 15); chip(", OUI "); chiphx((u32)d[0x400] << 16 | (u32)d[0x401] << 8 | d[0x402], 6); chip(", \""); chipstr(d + 0x403, 6); chip("\"\r\n"); }
}
static int gen9(void) { u32 id = cfg(0, 2, 0, 0); return (id & 0xffff) == 0x8086 && (id >> 24) == 0x19 && (cfg(0, 2, 0, 8) >> 24) == 3; }
static void igpu(void) {
    u32 gg = cfg(0, 2, 0, 0x50), g = gg >> 8 & 0xff, p;
    if (!gen9()) { sum("Graphics registers: no Skylake graphics, skipped\r\n"); return; }
    ps("Skylake graphics as the BIOS left it. Registers that could sit in a switched-off part of the chip are left out.\r\n\r\n");
    ln("memory taken from RAM"); dec(g < 0xF0 ? g * 32 : (g - 0xF0) * 4 + 4); ps(" MB at "); hx(cfg(0, 2, 0, 0x5C) & 0xFFF00000, 8); ps(", GTT "); dec((gg >> 6 & 3) ? 1u << (gg >> 6 & 3) : 0); ps(" MB\r\n");
    gG = bar0(0x10, 0x1000000);
    if (!gG || G(0x42300) == 0xFFFFFFFFu) { ps("  registers: not reachable (memory decoding off, asleep, or above 4 GB for the 32-bit build)\r\n"); flush("igpu.txt"); sum("Graphics registers: not reachable\r\n"); return; }
    u32 w = gwell(), fu = G(0x42000), dbg = G(0x42300);
    int w1 = (w >> 28 & 1) && (fu >> 26 & 1), io = w1 && (w & 1), w2 = w1 && (w >> 30 & 1) && (fu >> 25 & 1);
    ln("power wells"); ps(w1 ? "1 on" : "1 OFF"); ps(io ? ", IO on" : ", IO OFF"); ps(w2 ? ", 2 on" : ", 2 off"); nl();
    p = w1 ? G(0x6F400) >> 12 & 7 : 0; p = p == 5 ? 0x1000 : p == 6 ? 0x2000 : 0;
    if (w1) { linkline(); if (!p || w2) pipeline(p); ppsline(); pwmline(); }
    u32 rp = G(0x145998);
    ln("GPU clock, MHz"); ps("max "); dec((rp & 255) * 50); ps(", base "); dec((rp >> 8 & 255) * 50); ps(", min "); dec((rp >> 16 & 255) * 50); nl();
    nl(); ps("Registers\r\n");
    for (u32 i = 0; i < sizeof(gReg) / sizeof(*gReg); i++) if (gReg[i].w == 0 || (gReg[i].w == 1 && w1) || (gReg[i].w == 2 && io) || (gReg[i].w == 3 && w2)) grow(gReg[i].o, gReg[i].n, gReg[i].t);
    if (w1 && (!p || w2)) { for (u32 i = 0; i < sizeof(gPipe) / sizeof(*gPipe); i++) grow(gPipe[i].o + p, gPipe[i].n, gPipe[i].t); grow(0x68180 + p / 2, 1, "PS_CTRL_1"); if (p < 0x2000) grow(0x68280 + p / 2, 1, "PS_CTRL_2"); }
    if ((G(0x42300) & ~dbg) >> 31) ps("  a read above hit an address nothing answers (42300 bit 31)\r\n");
    flush("igpu.txt"); sum("Graphics registers: igpu.txt\r\n");
}
static void panelaux(void) {                                  /* a step of its own: the panel answers, or it does not */
    if (!gen9()) { sum("Panel DPCD: no Skylake graphics, skipped\r\n"); return; }
    gG = bar0(0x10, 0x1000000);
    if (!gG || G(0x42300) == 0xFFFFFFFFu) { sum("Panel DPCD: graphics registers not reachable\r\n"); return; }
    edpaux();
}
