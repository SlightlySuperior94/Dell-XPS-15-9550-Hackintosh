/* ==== 1.7: video BIOS in memory, GM107, RTS525A, Alpine Ridge, xHCI. Included in ld16.inc, before gpuchip().
   All MMIO, ECAM and firmware memory goes through rr()/rw(), whole aligned dwords, so tests can mock it. ==== */
static int nvbad(u32 v) { return v == 0xFFFFFFFFu || v >> 16 == 0xBADF || v >> 20 == 0xBAD; }   /* PRI error or no answer */
static void rcopy(u8 *d, u64 a, u32 n) { for (u32 i = 0; i < n; i += 4) *(u32 *)(d + i) = rr(a + i); }
static u64 membar(u32 x, u32 reg, u32 size) {                 /* bar0() for any BAR: memory, D0, decoded */
    u32 v = cfg(DB(x), reg), pm = pcicap(DB(x), 1); u64 a = v & 0xFFFFFFF0u;
    if (v == ~0u || (v & 1) || !(cfg16(DB(x), 4) & 2) || (pm && (cfg16(DB(x), pm + 4) & 3))) return 0;
    if ((v & 6) == 4) a |= (u64)cfg(DB(x), reg + 4) << 32;
    return mmok(a, size) ? a : 0;
}
/* ---- the video BIOS that Dell's firmware keeps in ACPI NVS memory for _ROM: no card access ---- */
typedef struct { u64 a, e; u32 t; } RNG;
static RNG gRng[96]; static int gNRng;
static void nvsmap(void) {                                    /* ACPI NVS; reserved memory only below TSEG (plain DRAM) */
    UN sz = sizeof(big), key = 0, ds = 0; u32 dv = 0, top = cfg(0, 0, 0, 0xB8) & 0xFFF00000u;
    gNRng = 0;
    if (((GETMEMMAP)gST->BS->f[4])(&sz, big, &key, &ds, &dv) || ds < 40) return;
    for (UN o = 0; o + ds <= sz && gNRng < 96; o += ds) {
        const u8 *d = big + o; u32 t = *(const u32 *)d; u64 a = *(const u64 *)(d + 8), e = a + (*(const u64 *)(d + 24) << 12);
        if (!(t == 10 || (t == 0 && a >= 0x100000 && top != 0xFFF00000u && e <= top)) || !mmok(a, e - a)) continue;
        if (gNRng && gRng[gNRng - 1].e == a && gRng[gNRng - 1].t == t) gRng[gNRng - 1].e = e;
        else { gRng[gNRng].a = a; gRng[gNRng].e = e; gRng[gNRng++].t = t; }
    }
}
static int inrng(u64 a, u64 n) { for (int i = 0; i < gNRng; i++) if (a >= gRng[i].a && a + n <= gRng[i].e) return 1; return 0; }
static int vbat(u64 p) {                                      /* does an NVIDIA x86 video BIOS start here? (its later images, type E0, are refused) */
    u32 q;
    if ((rr(p) & 0xFFFF) != 0xAA55) return 0;
    q = rr(p + 0x18) & 0xFFFF;
    return q >= 0x1C && !(q & 3) && q < 0x7F00 && rr(p + q) == 0x52494350 && (rr(p + q + 4) & 0xFFFF) == 0x10DE && !(rr(p + q + 0x14) & 0xFF);
}
static u32 amlreg(const char *nm, u32 *ln) {               /* OperationRegion (nm, SystemMemory, const, const) */
    for (int i = 0; i < gNTab; i++) {
        const u8 *t = gTab[i]; u32 l = tlen(t);
        if (!eq(t, "SSDT", 4) && !eq(t, "DSDT", 4)) continue;
        for (u32 o = 36; o + 17 <= l; o++)
            if (t[o] == 0x5B && t[o + 1] == 0x80 && eq(t + o + 2, nm, 4) && !t[o + 6] && t[o + 7] == 0x0C) {
                *ln = t[o + 12] == 0x0A ? t[o + 13] : t[o + 12] == 0x0B ? t[o + 13] | (u32)t[o + 14] << 8 : 0;
                return t[o + 8] | (u32)t[o + 9] << 8 | (u32)t[o + 10] << 16 | (u32)t[o + 11] << 24;
            }
    }
    return 0;
}
/* The regions the ACPI tables keep in memory (GNVS and the like): touchpad, graphics and Thunderbolt choices the DSDT decides by */
static void nvsdump(void) {
    nvsmap();
    for (int i = 0; i < gNTab; i++) {
        const u8 *t = gTab[i]; u32 l = tlen(t);
        if (!eq(t, "SSDT", 4) && !eq(t, "DSDT", 4)) continue;
        for (u32 o = 36; o + 17 <= l; o++) {
            char nm[16] = "acpi-"; int ok = 1; u32 a, n;
            if (t[o] != 0x5B || t[o + 1] != 0x80 || t[o + 6] || t[o + 7] != 0x0C) continue;
            for (int k = 0; k < 4; k++) { char c = (char)t[o + 2 + k]; if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) ok = 0; nm[5 + k] = c; }
            memcpy(nm + 9, ".bin", 5);
            a = v32(t + o + 8); n = t[o + 12] == 0x0A ? t[o + 13] : t[o + 12] == 0x0B ? v16(t + o + 13) : t[o + 12] == 0x0C ? v32(t + o + 13) : 0;
            u32 s = a & 3;                           /* the Acers' SMI1 is not aligned */
            if (!ok || !n || n > 0x10000 || !inrng(a - s, n + s)) continue;
            rcopy(big, a - s, n + s); privblank(big + s, n); fwrite_all(nm, big + s, n);
        }
    }
}
static void nvinfo(const u8 *r, u32 n) {                      /* image chain (NVIDIA's NPDE overrides PCIR) and version */
    for (u32 o = 0, k = 0; o + 0x40 <= n && k < 8; k++) {
        u32 s = v16(r + o), q = o + v16(r + o + 0x18), e, il, last;
        if ((s != 0xAA55 && s != 0xBB77 && s != 0x4E56) || q + 0x40 > n || (!eq(r + q, "PCIR", 4) && !eq(r + q, "NPDS", 4) && !eq(r + q, "RGIS", 4))) break;
        il = v16(r + q + 0x10) * 512; last = r[q + 0x15] >> 7;
        e = (q + v16(r + q + 0x0A) + 15) & ~15u;
        if (r[q + 0x14] == 0x70) last = 1;
        else if (e + 12 <= n && eq(r + e, "NPDE", 4)) { il = v16(r + e + 8) * 512; last = r[e + 10] >> 7; }
        ps("    image at "); hx(o, 5); kv("type", r[q + 0x14], 2); kv("id", v16(r + q + 4) << 16 | v16(r + q + 6), 8); kv("bytes", il, 5); nl();
        if (last || !il) break;
        o += il;
    }
    for (u32 o = 0; o + 24 < n; o++) if (eq(r + o, "\xff\xb8" "BIT", 5)) {
        for (u32 k = 0, p = o + 12; k < r[o + 10] && p + 6 <= n; k++, p += r[o + 9]) if (r[p] == 'i' && v16(r + p + 2) >= 5 && v16(r + p + 4) + 5 <= n) {
            const u8 *v = r + v16(r + p + 4);
            ps("    video BIOS version "); hx(v[3], 2); pc('.'); hx(v[2], 2); pc('.'); hx(v[1], 2); pc('.'); hx(v[0], 2); pc('.'); hx(v[4], 2); nl();
        }
        break;
    }
}
static void nvram(void) {
    static u8 s[0x400]; u32 sl = 0, sa = amlreg("SANV", &sl); u64 p = 0; int opt = sa != 0;
    for (u32 i = 0; i < gNDev; i++) if ((cfg(DB(gDev[i]), 0) & 0xFFFF) == 0x10DE && cfg(DB(gDev[i]), 8) >> 16 == 0x0302) opt = 1;
    if (!opt) return;                                         /* not an Optimus laptop: nothing changes for the older ones */
    ps("Video BIOS in memory (what the BIOS hands to Windows through ACPI _ROM)\r\n");
    nvsmap();
    if (sl > sizeof(s)) sl = sizeof(s);
    sl &= ~3u;
    if (sa && !(sa & 3) && sl >= 0xC4 && inrng(sa, sl)) {
        rcopy(s, sa, sl);
        kv("SANV", sa, 8); kv("length", sl, 3); kv("SGMD", s[0x88], 2); kv("NVHA", *(u32 *)(s + 0xC0), 8); nl();
        for (u32 k = 0; k + 4 <= sl && !p; k++) {               /* offset C0 first, then every other place */
            u32 o = k ? k - 1 : 0xC0, v = s[o] | (u32)s[o + 1] << 8 | (u32)s[o + 2] << 16 | (u32)s[o + 3] << 24;
            if (v && !(v & 3) && inrng(v, 0x20400) && vbat((u64)v + 0x20)) p = (u64)v + 0x20;
        }
    }
    for (int i = 0; i < gNRng && !p; i++) if (gRng[i].t == 10)
        for (u64 a = (gRng[i].a + 7) & ~7ULL; a + 0x20000 <= gRng[i].e; a += 8) if (vbat(a)) { p = a; break; }
    if (!p) { ps("  none found\r\n\r\n"); sum("NVIDIA video BIOS in memory: not found\r\n"); return; }
    u64 b = p; kv("at", (u32)p, 8); kv("RVBS", rr(p - 4), 8); nl();
    int q = chipsave("gpu-bios-ram.bin", memrd, &b, 0x20000);
    chipres("  NVIDIA video BIOS from memory", "gpu-bios-ram.bin", 0x20000, q);
    rcopy(big, p, 0x20000);
    nvinfo(big, 0x20000);
    if (inrng(p - 0x20, 0x20400)) {                             /* header 20h bytes, then MXML and MXM3 */
        rcopy(big, p - 0x20, 0x20); rcopy(big + 0x20, p + 0x20000, 0x3E0);
        fwrite_all("gpu-nvhm.bin", big, 0x400);
    }
    nl();
}

/* ---- GM107 / GM108: called from gpuchip() with BAR0 mapped, instead of "Not a G80" ---- */
static void gm107(u32 x, u64 r, u32 g) {
    static const struct { u32 o; const char *k; } T[] = {
        {0x000000, "BOOT_0"}, {0x000A00, "NEW_ID"}, {0x000200, "PMC_ENABLE"}, {0x02240C, "devinit"}, {0x022430, "GPCs"},
        {0x022434, "TPCs/GPC"}, {0x022438, "FBPs"}, {0x02243C, "FBPAs"}, {0x022448, "heads"}, {0x021C00, "fuse-CE-off"},
        {0x021C04, "fuse-display-off"}, {0x021C14, "fuse-FBPA-off"}, {0x101000, "straps"}, {0x10100C, "straps2"},
        {0x020008, "tsensor0"}, {0x02000C, "tsensor1"}, {0x0212A8, "fuse-tcal"}};
    u32 v[17], n = 0, w, sh, sz, tot = 0; int up, dis; char nm[40]; u64 a;
    (void)g; if (above(x) != ~0u) pcielink(above(x));
    pcielink(x);
    for (; n < 17; n++) { v[n] = rr(r + T[n].o); if (v[n] == ~0u) break; if (!nvbad(v[n])) kv(T[n].k, v[n], 8); if (n % 5 == 4) nl(); }
    nl();
    if (n < 17) { ps("  The card stopped answering, nothing more read.\r\n"); sum("NVIDIA card: stopped answering\r\n"); return; }
    up = !nvbad(v[3]) && (v[3] & 2); dis = !nvbad(v[10]) && !(v[10] & 1);
    ps(up ? "  started by the firmware (devinit done)\r\n" : "  NOT started by the firmware (devinit not done): its memory is not touched\r\n");
    if (up && v[7] <= 8) {
        for (u32 i = 0; i < v[7]; i++) if (nvbad(v[11]) || !(v[11] >> i & 1)) { w = rr(r + 0x11020C + i * 0x1000); if (!nvbad(w)) tot += w & 0xFFFF; }
        ps("  memory "); dec(tot); ps(" MB\r\n");
    }
    if (!nvbad(v[14]) && !nvbad(v[15])) {                      /* the sensor's result is only good when it is on, set up and calibrated */
        w = (v[14] & 0x80008000u) == 0x80000000u && !(v[15] & 0x80000003u) ? rr(r + 0x20400) : ~0u;
        if (!nvbad(w) && w < 0x100) { ps("  temperature "); dec(w); ps(" C\r\n"); } else ps("  temperature sensor off\r\n");
    }
    /* its own ROM chip through PROM: on Optimus laptops there is none and the window reads 0 */
    sh = rr(r + 0x88050);
    if (!nvbad(sh)) {
        rw(r + 0x88050, sh & ~1u); w = rr(r + 0x300000);
        for (int i = 0; i < 300 && (w & 0xFFFF) != 0xAA55 && w != 0x4947564E; i++) { gStall(10); w = rr(r + 0x300000); }
        if ((w & 0xFFFF) == 0xAA55 || w == 0x4947564E) {
            for (sz = 0x20000; sz < 0x100000 && !same(r + 0x300000, r + 0x300000 + sz, 0x400); sz <<= 1) ;
            bdfname(nm, "gpu-bios-chip-", x, ".bin"); a = r + 0x300000;
            chipres("  Video BIOS chip", nm, sz, chipsave(nm, memrd, &a, sz));
            rcopy(big, a, 0x40000 < sz ? 0x40000 : sz); nvinfo(big, 0x40000 < sz ? 0x40000 : sz);
        } else { ps("  no video BIOS chip on the card (PROM reads "); hx(w, 8); ps("), normal for Optimus\r\n"); }
        rw(r + 0x88050, sh);
    }
    /* the copy in video memory: only on a card that has been started and has a display engine */
    w = up && dis ? rr(r + 0x619F04) : 0;
    if (!nvbad(w) && (w & 8) && (w & 3) == 1) {
        u32 win = rr(r + 0x1700); u64 at = (u64)(w & 0xFFFFFF00) << 8;
        if (!at) at = ((u64)win << 16) + 0xF0000;
        rw(r + 0x1700, (u32)(at >> 16));
        if ((rr(r + 0x700000) & 0xFFFF) == 0xAA55) { bdfname(nm, "gpu-bios-vram-", x, ".bin"); a = r + 0x700000; chipres("  Video BIOS in video memory", nm, 0x10000, chipsave(nm, memrd, &a, 0x10000)); }
        rw(r + 0x1700, win);
    }
}

/* ---- Realtek RTS525A: one 8-bit chip register through HAIMR (BAR1 + 10h); bit 30 (write) is never set ---- */
static int rtsrd(u64 r, u32 reg, u8 *o) {
    UN t = tplup(); u32 v = rr(r + 0x10); int ok = 0;
    if (v != ~0u && !(v >> 31)) {
        rw(r + 0x10, 0x80000000u | (reg & 0x3FFF) << 16);
        for (int i = 0; i < 1024 && !ok; i++) { v = rr(r + 0x10); if (v == ~0u) break; ok = !(v >> 31); }
    }
    tpldown(t); *o = (u8)v;
    return ok;
}
static void cardreader(void) {
    static const struct { u16 a; const char *k; } T[] = {      /* the ones Linux reads on this chip */
        {0xFE90, "IC-version"}, {0xFE5E, "RESET_LOAD"}, {0xFF2D, "BIOS_CFG"}, {0xFF78, "PME_FORCE"}, {0xFE57, "ASPM_FORCE"},
    };
    int nf = 0; u32 v; u8 c;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i]; if (cfg(DB(x), 0) != 0x525A10EC) continue;
        nf++; ps("Realtek RTS525A card reader\r\n"); if (above(x) != ~0u) pcielink(above(x)); pcielink(x);
        u64 e = ecam(x), r = membar(x, 0x14, 0x1000);
        if (e && (v = rr(e + 0x724)) != ~0u) { kv("setting1", v, 8); if (!(v & 0x1000000)) { kv("aspm", v >> 28 & 3, 1); } else ps(" (not set by the BIOS)"); }
        if (e && (v = rr(e + 0x814)) != ~0u) { kv("setting2", v, 8); ps(v & 4 ? " RTD3" : " no-RTD3"); }
        nl();
        if (!r || !linkup(x)) { ps("  Asleep or not mapped: its registers were not read.\r\n"); sum("Card reader: asleep or not mapped\r\n"); continue; }
        v = rr(r + 0x14); if (v == ~0u) { ps("  No answer.\r\n"); continue; }
        kv("BIPR", v, 8); ps(v & 0x10000 ? " card in" : " no card"); if (v & 0x80000) ps(" write-protected"); kv("BIER", rr(r + 0x18), 8); nl();
        for (u32 k = 0; k < sizeof(T) / sizeof(T[0]); k++) {
            if (!rtsrd(r, T[k].a, &c)) { ps("  HAIMR did not finish, stopped\r\n"); break; }
            kv(T[k].k, c, 2); if (k % 6 == 5) nl();
        }
        nl(); sum("Card reader: RTS525A registers in cardreader.txt\r\n");
    }
    if (!nf) { ps("No Realtek RTS525A card reader.\r\n"); sum("Card reader: no RTS525A\r\n"); }
    flush("cardreader.txt");
}

/* ---- Alpine Ridge: configuration space, and four NHI registers only when the BIOS left memory decoding on ---- */
static void tbridge(void) {
    static const char *md[4] = {"safe mode", "authentication", "endpoint", "connection manager"};
    int nf = 0; u32 v, o;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], id = cfg(DB(x), 0), dv = id >> 16; u64 e, r;
        if ((id & 0xFFFF) != 0x8086 || (dv != 0x1575 && dv != 0x1576 && dv != 0x15B5 && dv != 0x15B6)) continue;
        if (!nf++) ps("Thunderbolt 3 (Alpine Ridge)\r\n");
        pcielink(x); e = ecam(x);
        if (dv == 0x1576) {
            v = cfg(DB(x), 0x18); ps("   "); kv("buses", v, 8); kv("rev", cfg8(DB(x), 8), 2); kv("mem", cfg(DB(x), 0x20), 8); kv("pref", cfg(DB(x), 0x24), 8);
            if ((o = extcap(e, 0x0B))) { kv("VSEC@", o, 3); kv("hdr", rr(e + o + 4), 8); }
            if (o == 0x500) { kv("TBT2PCIE", rr(e + 0x548), 8); kv("PCIE2TBT", rr(e + 0x54C), 8); }     /* mailbox, idle state only */
            nl();
        }
        if (dv == 0x1575) {
            r = linkup(x) ? membar(x, 0x10, 0x40000) : 0;
            if (!r) { ps("    controller registers: not decoded by the BIOS, not read\r\n"); continue; }
            v = rr(r + 0x39944); if (v == ~0u) { ps("    controller does not answer\r\n"); continue; }
            ps("   "); kv("FW_STS", v, 8); ps(v >> 31 ? " firmware ready" : " firmware NOT ready"); ps(v & 1 ? ", ICM on" : ", ICM off");
            kv("CAPS", rr(r + 0x39640), 8); kv("INMAIL", rr(r + 0x39904), 8); v = rr(r + 0x3990C); kv("OUTMAIL", v, 8);
            if ((v >> 8 & 15) < 4) { ps(" mode: "); ps(md[v >> 8 & 3]); } nl();
        }
    }
    if (!nf) ps(xps9550() ? "Thunderbolt: the controller is not on the PCI bus (normal on this laptop with nothing plugged in)\r\n" : "No Alpine Ridge Thunderbolt controller on the PCI bus.\r\n");
    sum(nf ? "Thunderbolt: see thunderbolt.txt\r\n" : "Thunderbolt: no Alpine Ridge controller on the PCI bus\r\n");
    flush("thunderbolt.txt");
}

/* ---- xHCI: capability registers, extended capabilities, port status (all plain reads) ---- */
static void xhci(void) {
    static const char *sp[6] = {"-", "full", "low", "high", "super", "super+"};
    int nf = 0;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], id = cfg(DB(x), 0), v, cl, np, h1, hc, o; u64 r;
        if (cfg(DB(x), 8) >> 8 != 0x0C0330) continue;
        nf++; ps("USB 3 controller\r\n"); pcielink(x);
        r = linkup(x) ? membar(x, 0x10, 0x10000) : 0;
        if (!r || (v = rr(r)) == ~0u || (cl = v & 0xFF) < 0x20 || (cl & 3)) { ps("  asleep or not mapped, not read\r\n"); continue; }
        h1 = rr(r + 4); hc = rr(r + 0x10); np = h1 >> 24 & 0x7F;
        kv("version", v >> 16, 4); kv("HCSPARAMS1", h1, 8); kv("HCSPARAMS2", rr(r + 8), 8); kv("HCSPARAMS3", rr(r + 12), 8); kv("HCCPARAMS1", hc, 8);
        kv("USBCMD", rr(r + cl), 8); kv("USBSTS", rr(r + cl + 4), 8); nl();
        o = (hc >> 16) * 4;
        for (int k = 0; k < 50 && o && o + 16 <= 0x10000; k++) {
            v = rr(r + o); if (v == ~0u) break;
            ps("  cap "); dec(v & 0xFF); ps(" at "); hx(o, 4);
            if ((v & 0xFF) == 1) { ps(v & 1 << 16 ? " BIOS owns it" : ""); ps(v & 1 << 24 ? " OS owns it" : ""); kv("SMI", rr(r + o + 4), 8); }
            if ((v & 0xFF) == 2) { u32 c = rr(r + o + 8); ps(" USB "); hx(v >> 24, 1); pc('.'); hx(v >> 16 & 0xFF, 2); ps(" ports "); dec(c & 0xFF); pc('-'); dec((c & 0xFF) + (c >> 8 & 0xFF) - 1); }
            nl(); if (!(v >> 8 & 0xFF)) break;
            o += (v >> 8 & 0xFF) * 4;
        }
        for (u32 p = 1; p <= np && p <= 32; p++) {
            v = rr(r + cl + 0x400 + 16 * (p - 1)); if (v == ~0u) break;
            ps("  port "); dec(p); kv("PORTSC", v, 8); kv("PLS", v >> 5 & 15, 1);
            if (v & 1) { ps(" connected "); ps((v >> 10 & 15) < 6 ? sp[v >> 10 & 15] : "?"); }
            if (!(v & 0x200)) ps(" no-power"); if (v & 8) ps(" OVER-CURRENT"); if (v & 7u << 25) kv("wake", v >> 25 & 7, 1); if (v & 1u << 30) ps(" fixed");
            nl();
        }
        if (id == 0xA12F8086) {                                /* 100 series H: USB-R fuse, PME flag, over-current pins */
            v = cfg(DB(x), 0xE0); kv("FUS", v, 8); ps(v & 0x20 ? " (USB-R off, if this is the fuse register)" : " (USB-R on, if this is the fuse register)");
            kv("80A4", rr(r + 0x80A4), 8);
            kv("USB2PDO", rr(r + 0x84F8), 8); kv("USB3PDO", rr(r + 0x84FC), 8); kv("SSPE", rr(r + 0x80B8), 8);
            nl();
            for (u32 k = 0; k < 12; k++) {                     /* B0h: USB 2, pins 0-7; D0h: USB 3, pins 0-3; bit n = port n + 1 */
                v = cfg(DB(x), 0xB0 + 4 * k); if (!v || v == ~0u) continue;
                ps("  over-current pin "); dec(k & 7); ps(k < 8 ? ": USB 2 ports" : ": USB 3 ports");
                for (u32 p = 0; p < 32; p++) if (v >> p & 1) { pc(' '); dec(p + 1); }
                nl();
            }
        }
        nl();
    }
    sum(nf ? "USB 3 controllers: xhci.txt\r\n" : "USB 3 controllers: none\r\n");
    flush("xhci.txt");
}
