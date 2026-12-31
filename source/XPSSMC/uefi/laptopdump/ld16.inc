/* 1.6: the chips themselves, see ld16a.inc */
/* the BIOS chip in the window below 4 GB: a chip smaller than the window appears in it again and again */
static u32 romsize(u64 top, u32 win, int *sure) {
    *sure = 1;
    for (u32 s = 0x40000; s < win; s <<= 1) if (same(top - win, top - win + s, win - s)) return s;
    *sure = 0;                                     /* no repeat: the part below may be erased or not decoded (FF) */
    u32 s = win;
    while (s > 0x40000) {
        u32 h = s / 2, i = 0;
        while (i < h && rr(top - s + i) == 0xFFFFFFFFu) i += 4;
        if (i < h) break;
        s = h;
    }
    return s;
}
static void bioschip(void) {
    static const char priv[] = "It holds this laptop's own data (serial numbers, a Windows key): keep a copy away from this laptop, and give it\r\n"
                               "to nobody. Check the copy with its MD5 (md5.txt) before using it.\r\n";
    u64 top = 0x100000000ULL, b = top - 0x400000; int sure, r;
    r = gWinSame ? 0 : chipsave("rom-top4m.bin", memrd, &b, 0x400000);
    if (gWinSame) sum("Flash: the mapped BIOS is the same as in flash-spi.bin, not written a second time\r\n");
    if (r) sum(gSame[0] ? "Flash: FFC00000-FFFFFFFF read, the same as an older dump's rom-top4m.bin\r\n" : "Flash: FFC00000-FFFFFFFF written (rom-top4m.bin)\r\n");
    ps("BIOS chip\r\n\r\n");
    u32 lpc = cfg(0, 31, 0, 0);
    if ((lpc & 0xffff) == 0x8086 && (cfg(0, 31, 0, 8) >> 16) == 0x0601) {
        ps("LPC bridge "); hx(lpc >> 16, 4); ps(": BIOS_CNTL "); hx(cfg8(0, 31, 0, 0xDC), 2); ps(", decode enable (D8) "); hx(cfg16(0, 31, 0, 0xD8), 4); nl();
        u32 rc = cfg(0, 31, 0, 0xF0), dv = lpc >> 16;
        if ((rc & 1) && dv >= 0x2810 && dv <= 0x3A1F) {
            u32 g = rr((rc & 0xFFFFC000u) + 0x3410), t = rr((rc & 0xFFFFC000u) + 0x3414);
            static const char *const bs[4] = {"SPI", "SPI", "PCI", "LPC (firmware hub, or through the keyboard controller)"};
            ps("The chipset starts from: "); ps(bs[g >> 10 & 3]); ps("; top block swap "); ps(t & 1 ? "ON (the two topmost 64 KB blocks are exchanged in this copy)" : "off"); nl();
        }
    }
    if (gSpiWhole) { ps("The whole chip is in flash-spi.bin (see flash.txt)"); ps(gWinSame ? ".\r\n" : "; the BIOS's own part as mapped is in rom-top4m.bin.\r\n"); ps(priv); flush("bios-chip.txt"); return; }
    if (gSpiBios) {                                 /* 1.7: no second copy of the same bytes */
        ps("The chip's whole BIOS part is in flash-spi.bin, read twice. The chipset keeps these parts closed, they are FF there: "); ps(gSpiHole);
        ps(gWinSame ? ".\r\nHow it is divided: flash.txt.\r\n" : ".\r\nHow it is divided: flash.txt. The top 4 MB as the processor sees them are in rom-top4m.bin.\r\n"); ps(priv); flush("bios-chip.txt"); return;
    }
    if (gSpiHole[0]) { ps("flash-spi.bin is NOT the whole chip. Closed by the chipset and missing there: "); ps(gSpiHole); ps(".\r\nThe copy below comes from the memory window. Those parts are missing in it too, or not to be trusted.\r\n"); }
    u32 s = romsize(top, 0x400000, &sure);
    ps("Size: "); dec(s / 1024); ps(" KB ");
    ps(sure ? "(the window repeats after that many bytes)\r\n" : s == 0x400000 ? "(nothing repeats in the 4 MB window: the chip may be larger than this copy)\r\n"
                                                              : "(everything below reads FF: the chip may be larger, with the rest erased or not decoded)\r\n");
    if (!sure) sum("BIOS chip: its size is not certain, see bios-chip.txt\r\n");
    b = top - s; r = chipsave("bios-chip.bin", memrd, &b, s);
    chipres("BIOS chip", "bios-chip.bin", s, r);
    ps(gSpiHole[0] ? "\r\nNOT a complete image, see above. " : "\r\nA raw image from the first to the last byte of the chip. ");
    ps(priv);
    flush("bios-chip.txt");
}

static int nopci(const char *what, const char *file) {        /* step 4 skipped: that says nothing about the cards */
    if (gNDev) return 0;
    ps("PCI list not read (step 4 was skipped), so the cards are not known. Not read.\r\n"); sum(what); sum(": PCI list not read, skipped\r\n");
    gLost = 1; flush(file);
    return 1;
}

/* a card's register window: memory BAR 0, awake (D0) and decoded */
static u64 bar0(u32 x, u32 size) {
    u32 b = x >> 8, d = x >> 3 & 31, f = x & 7, v = cfg(b, d, f, 0x10), pm = pcicap(b, d, f, 1);
    u64 a = v & 0xFFFFFFF0u;
    if ((v & 1) || !(cfg16(b, d, f, 4) & 2) || (pm && (cfg16(b, d, f, pm + 4) & 3))) return 0;
    if ((v & 6) == 4) a |= (u64)cfg(b, d, f, 0x14) << 32;
    return mmok(a, size) ? a : 0;
}

/* NVIDIA G80 - GT21x: register steps as in Linux nouveau (shadowrom.c, shadowramin.c, busnv50.c) */
static void nvl(u64 a, int scl, int sda) { rw(a, 4u | (u32)sda << 1 | (u32)scl); gStall(5); }
static int nvhi(u64 a, int sda) { nvl(a, 1, sda); for (int i = 0; i < 400; i++) { if (rr(a) & 1) return 1; gStall(5); } return 0; }   /* clock stretching: 2 ms */
static int nvput(u64 a, u8 v) {
    for (int i = 7; i >= 0; i--) { int s = v >> i & 1; nvl(a, 0, s); if (!nvhi(a, s)) return 0; nvl(a, 0, s); }
    nvl(a, 0, 1); if (!nvhi(a, 1)) return 0;
    int ack = !(rr(a) & 2); nvl(a, 0, 1);
    return ack;
}
static int nvget(u64 a, u8 *v, int last) {
    *v = 0; nvl(a, 0, 1);
    for (int i = 0; i < 8; i++) { if (!nvhi(a, 1)) return 0; *v = (u8)(*v << 1 | (rr(a) >> 1 & 1)); nvl(a, 0, 1); }
    nvl(a, 0, last); if (!nvhi(a, last)) return 0;
    nvl(a, 0, last); nvl(a, 0, 1);
    return 1;
}
static int nvstart(u64 a) { nvl(a, 0, 1); if (!nvhi(a, 1)) return 0; nvl(a, 1, 0); nvl(a, 0, 0); return 1; }
static void nvstop(u64 a) { nvl(a, 0, 0); (void)nvhi(a, 0); nvl(a, 1, 1); }
static int nvedid(void *cx, u32 off, u32 n, u8 *o) {
    u64 a = *(u64 *)cx; int ok = nvstart(a) && nvput(a, 0xA0) && nvput(a, (u8)off) && nvstart(a) && nvput(a, 0xA1);
    for (u32 i = 0; ok && i < n; i++) ok = nvget(a, o + i, i + 1 == n);
    nvstop(a);
    return ok;
}
#include "ld17g.inc"                                /* 1.7: 2014 and later graphics cards, card reader, Thunderbolt, USB 3 */
static void gpuchip(void) {
    int nf = 0;
    ps("Graphics card memory chips\r\n\r\n");
    if (nopci("Graphics card chip", "gpu-chip.txt")) return;
    nvram();
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = x >> 3 & 31, f = x & 7, id = cfg(b, d, f, 0);
        if ((cfg(b, d, f, 8) >> 24) != 3 || (id & 0xffff) != 0x10DE) continue;
        nf++; bdf(x); ps(" 10de:"); hx(id >> 16, 4);
        u64 r = linkup(x) ? bar0(x, 0x1000000) : 0;
        if (!r) { ps(": switched off or not mapped, not read\r\n"); sum("Graphics card: switched off or not mapped, its chip was not read\r\n"); continue; }
        u32 g = rr(r) >> 20 & 0x1FF;
        if (g != 0x117 && g != 0x118 && (id >> 16) >= 0x1140) g = 0x1FF;       /* 1.7: G80 - GT21x end at id 10D8: a noisy answer must not send a newer card down their path */
        ps(", chip "); hx(g, 3); nl();
        if (g == 0x117 || g == 0x118) { gm107(x, r, g); nl(); continue; }
        if (g != 0x50 && (g < 0x84 || g > 0xAF)) { ps("  Not a G80 - GT21x: its BIOS chip is not read here (see roms.txt).\r\n"); sum("Graphics card: unknown NVIDIA generation, its chip was not read\r\n"); continue; }
        /* the card's BIOS chip: the shadow switch off, read, back as it was */
        u32 sh = rr(r + 0x88050); u64 p = r + 0x300000;
        rw(r + 0x88050, sh & ~1u); gStall(100);
        for (int k = 0; k < 3 && (rr(p) & 0xFFFF) != 0xAA55; k++) gStall(1000);
        if ((rr(p) & 0xFFFF) == 0xAA55) {
            u32 s = 0x8000;
            while (s < 0x100000 && !(2 * s <= 0x100000 && same(p, p + s, s))) s <<= 1;
            char nm[40]; bdfname(nm, "gpu-bios-chip-", x, ".bin");
            int q = chipsave(nm, memrd, &p, s);
            chipres("  Graphics card's BIOS chip", nm, s, q);
        } else { ps("  No BIOS chip of its own answered (first word "); hx(rr(p), 8); ps("): its BIOS is then part of the laptop's BIOS chip.\r\n"); sum("Graphics card: no BIOS chip of its own answered\r\n"); }
        rw(r + 0x88050, sh);
        /* the copy the card works from */
        u32 v = rr(r + 0x619F04), win = rr(r + 0x1700);
        if ((v & 8) && (v & 3) == 1) {
            u32 a = (v & 0xFFFFFF00u) ? v >> 8 : win + 0xF;            /* in 64 KB units */
            u64 m = r + 0x700000;
            rw(r + 0x1700, a); (void)rr(r + 0x1700);
            if ((rr(m) & 0xFFFF) == 0xAA55) { char nm[40]; bdfname(nm, "gpu-bios-vram-", x, ".bin"); int q = chipsave(nm, memrd, &m, 0x10000); chipres("  Its BIOS as copied to video memory", nm, 0x10000, q); }
            else ps("  No BIOS copy in video memory.\r\n");
            rw(r + 0x1700, win); (void)rr(r + 0x1700);
        } else ps("  No BIOS copy in video memory.\r\n");
        /* EDID from each pair of display lines that is idle (both high) */
        static const u16 port[] = {0xE138, 0xE150, 0xE168, 0xE180, 0xE254, 0xE274};
        int ne = 0;
        for (u32 k = 0; k < (g < 0x90 ? 4u : 6u); k++) {
            u64 a = r + port[k]; char nm[40], ext[] = "-0.bin"; static u8 e[256]; u8 c = 0;
            u32 old = rr(a) | 3;                            /* bits 0 and 1 read back as the line levels: both high = released */
            nvl(a, 1, 1); gStall(50);
            if ((rr(a) & 3) != 3) { rw(a, old); continue; }
            if (!nvedid(&a, 0, 128, e) || e[0] || e[1] != 0xFF || e[7]) { rw(a, old); continue; }
            for (int j = 0; j < 128; j++) c = (u8)(c + e[j]);
            ext[1] = (char)('0' + k); bdfname(nm, "edid-gpu-", x, ext); ne++;
            u32 n = e[126] ? 256 : 128;
            int q = chipsave(nm, nvedid, &a, n);
            rw(a, old);
            ps("  Display lines "); dec(k); ps(", checksum "); ps(c ? "WRONG" : "right"); nl();
            chipres("  Display's EDID chip", nm, n, q);
        }
        if (!ne) ps("  No display answered on the card's display lines.\r\n");
        nl();
    }
    if (!nf) { ps("No NVIDIA card. Other cards' BIOS: roms.txt.\r\n"); sum("Graphics card chip: no NVIDIA card, skipped\r\n"); }
    for (u32 i = 0; i < gNDev; i++) {                /* 1.6.4: memory fitted on a G80 - GT21x card, the register nouveau reads (nv50: 10020C, bits 39-32 in the low byte) */
        u32 x = gDev[i], b = x >> 8, d = x >> 3 & 31, f = x & 7;
        if ((cfg(b, d, f, 8) >> 24) != 3 || (cfg(b, d, f, 0) & 0xffff) != 0x10DE) continue;
        u64 r = bar0(x, 0x1000000); u32 g = r ? rr(r) >> 20 & 0x1FF : 0, v;
        if (g != 0x50 && (g < 0x84 || g > 0xAF)) continue;
        if (g == 0xAA || g == 0xAC || g == 0xAF) {     /* in the chipset: nouveau rammcp77.c */
            v = rr(r + 0x100E14); ps("\r\nGraphics memory taken from the RAM: register 100E14 = "); hx(v, 8); ps(" = "); dec(v >> 8); ps(" MB"); nl(); continue;
        }
        v = rr(r + 0x10020C);
        ps("\r\nGraphics card memory: register 10020C = "); hx(v, 8); ps(" = "); dec((v >> 20) + ((v & 0xFF) << 12)); ps(" MB; 100200 = "); hx(rr(r + 0x100200), 8);
        ps(", 100204 = "); hx(rr(r + 0x100204), 8); ps(", 100714 = "); hx(rr(r + 0x100714), 8); nl();
    }
    flush("gpu-chip.txt");
}

/* Broadcom NetXtreme, through the register window in its configuration space; steps from Linux tg3 (tg3_nvram_read) */
typedef struct { u32 b, d, f; int at45, ee; } TG;
static u32 tgr(TG *t, u32 r) { cfgw(t->b, t->d, t->f, 0x78, r); return cfg(t->b, t->d, t->f, 0x80); }
static void tgw(TG *t, u32 r, u32 v) { cfgw(t->b, t->d, t->f, 0x78, r); cfgw(t->b, t->d, t->f, 0x80, v); }
static int tgrd(void *cx, u32 a, u32 n, u8 *o) {
    TG *t = cx; int ok = 0;
    tgw(t, 0x7020, 2);                                      /* ask for the chip's memory, as its own firmware uses it too */
    for (int i = 0; i < 8000 && !ok; i++) { if (tgr(t, 0x7020) & 0x200) ok = 1; else gStall(20); }
    if (ok) {
        u32 acc = tgr(t, 0x7024), c1 = tgr(t, 0x7014); int by = t->ee && c1 >> 31;
        if (by) tgw(t, 0x7014, c1 & 0x7FFFFFFF);            /* serial EEPROM: compatibility bypass off, only while the memory is ours */
        tgw(t, 0x7024, (acc | 1) & ~2u);                    /* access on, writes stay off */
        for (u32 i = 0; i < n && ok; i += 4) {
            u32 p = a + i, v; int done = 0;
            if (t->at45) p = (p / 264) << 9 | p % 264;
            tgw(t, 0x700C, p); tgw(t, 0x7000, 0x198);       /* read, go, first, last, done */
            for (int k = 0; k < 5000 && !done; k++) { if (tgr(t, 0x7000) & 8) done = 1; else gStall(10); }
            if (!done) { ok = 0; break; }
            v = tgr(t, 0x7010);
            o[i] = (u8)(v >> 24); o[i + 1] = (u8)(v >> 16); o[i + 2] = (u8)(v >> 8); o[i + 3] = (u8)v;
        }
        tgw(t, 0x7024, acc);
        if (by) tgw(t, 0x7014, c1);
    }
    tgw(t, 0x7020, 0x20);
    if (!ok) memset(o, 0xFF, n);
    return ok;
}
static void ethchip(void) {
    static const u16 ids[] = {0x1684, 0x1698, 0x1693, 0x169B, 0x167A, 0x1672, 0x167B, 0x1673};
    int nf = 0;
    ps("Ethernet chip memory\r\n\r\n");
    if (nopci("Ethernet chip", "ethernet-chip.txt")) return;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i]; TG t = {x >> 8, x >> 3 & 31, x & 7, 0, 0}; u32 id = cfg(t.b, t.d, t.f, 0); int known = 0;
        if ((id & 0xffff) != 0x14E4 || (cfg(t.b, t.d, t.f, 8) >> 24) != 2) continue;
        for (u32 k = 0; k < sizeof(ids) / 2; k++) if (ids[k] == id >> 16) known = 1;
        if (!known) continue;
        nf++; bdf(x); ps(" 14e4:"); hx(id >> 16, 4); nl();
        u32 pm = pcicap(t.b, t.d, t.f, 1);
        if (pm && (cfg16(t.b, t.d, t.f, pm + 4) & 3)) { ps("  The chip sleeps, not read.\r\n"); sum("Ethernet chip: asleep, not read\r\n"); continue; }
        u32 hc = cfg(t.b, t.d, t.f, 0x68), base = cfg(t.b, t.d, t.f, 0x78);
        cfgw(t.b, t.d, t.f, 0x68, (hc & ~1u) | 0x80);       /* indirect access on; bit 0 would clear an interrupt */
        u32 c1 = tgr(&t, 0x7014), vn = c1 & 0x03C00003, cap = 0x80000; static u8 h[256];
        int ee = vn == 0x03000003 || vn == 0x03000002 || vn == 0x03000000 || vn == 0x02000000;
        t.at45 = vn == 0x02000003 || vn == 0x03400001 || vn == 0x03400002 || vn == 0x03400000;
        ps("  Memory type register "); hx(c1, 8); ps(ee ? " (serial EEPROM)" : t.at45 ? " (AT45 flash, 264-byte pages)" : " (flash)"); nl();
        if (ee) cap = 0x10000;
        t.ee = ee;
        if (!tgrd(&t, 0, 256, h)) { ps("  It did not answer, not read.\r\n"); sum("Ethernet chip: its memory did not answer\r\n"); }
        else {
            u32 mg = (u32)h[0] << 24 | (u32)h[1] << 16 | (u32)h[2] << 8 | h[3], s = 0;
            ps("  First word "); hx(mg, 8); ps(mg == 0x669955AA ? " (Broadcom image)" : h[0] == 0xA5 ? " (self-boot image)" : " (unknown)"); nl();
            if (mg == 0x669955AA) s = ((u32)h[0xF3] << 8 | h[0xF2]) * 1024;     /* the size the image names */
            if (s < 0x1000 || s > cap || (s & (s - 1))) {
                static u8 w[16]; s = 256;                   /* else where the first bytes come again */
                while (s < cap && tgrd(&t, s, 16, w) && !eq(w, h, 16)) s <<= 1;
                if (s > cap) s = cap;
            }
            char nm[40]; bdfname(nm, "ethernet-chip-", x, ".bin");
            int q = chipsave(nm, tgrd, &t, s);
            chipres("  Ethernet chip's memory", nm, s, q);
        }
        cfgw(t.b, t.d, t.f, 0x78, base); cfgw(t.b, t.d, t.f, 0x68, hc & ~1u);
    }
    if (!nf) { ps("No Broadcom network chip this tool knows.\r\n"); sum("Ethernet chip: none this tool can read, skipped\r\n"); }
    ps("\r\nIt holds the network address of this laptop.\r\n");
    flush("ethernet-chip.txt");
}

/* Wi-Fi cards: Intel 4965 / 5000 (Linux iwl-eeprom-read.c), Broadcom 43xx (the SPROM window of Linux ssb) */
static int poll32(u64 a, u32 m, int n) { for (int i = 0; i < n; i++) { if ((rr(a) & m) == m) return 1; gStall(10); } return 0; }
static int iwlrd(void *cx, u32 a, u32 n, u8 *o) {
    u64 r = *(u64 *)cx;
    for (u32 i = 0; i < n; i += 2) {
        rw(r + 0x2C, ((a + i) << 1) & 0xFFFC);
        if (!poll32(r + 0x2C, 1, 500)) { memset(o + i, 0xFF, n - i); return 0; }
        u32 v = rr(r + 0x2C) >> 16; o[i] = (u8)v; o[i + 1] = (u8)(v >> 8);
    }
    return 1;
}
static int spromrd(void *cx, u32 a, u32 n, u8 *o) { u64 r = *(u64 *)cx + 0x1000 + a; for (u32 i = 0; i < n; i += 2) { u16 v = rr16(r + i); o[i] = (u8)v; o[i + 1] = (u8)(v >> 8); } return 1; }
/* the checksum Linux ssb asks for (ssb_sprom_crc): CRC-8, reflected 0xAB, over everything but the last byte */
static int spromok(const u8 *p, u32 n) {
    u8 c = 0xFF;
    for (u32 i = 0; i + 1 < n; i++) { c ^= p[i]; for (int k = 0; k < 8; k++) c = (u8)(c & 1 ? c >> 1 ^ 0xAB : c >> 1); }
    return (u8)(c ^ 0xFF) == p[n - 1];
}
static void iwcsr(u64 r);       /* 1.7, ld17s.inc */
/* a card without a driver can have its memory decoding off although it has an address (AX200 in the XPS 9550): on for the reads when
   the bridge above passes that address, put back afterwards */
static int decodes(u32 x) {
    u32 u = above(x), a = cfg(DB(x), 0x10), w;
    if (u == ~0u || (a & 1) || !(a & 0xFFFFFFF0u) || ((a & 6) == 4 && cfg(DB(x), 0x14))) return 0;
    w = cfg(DB(u), 0x20);
    return (cfg16(DB(u), 4) & 2) && a >> 20 >= (w & 0xFFF0) >> 4 && a >> 20 <= w >> 20;
}
static void wifi1(u32 x, u32 dv, int kind) {
    u64 r; char nm[40];
    if (kind == 3) { u32 up = above(x); pcielink(x); if (up != ~0u) pcielink(up); }
    r = kind ? bar0(x, 0x2000) : 0; bdfname(nm, "wifi-chip-", x, ".bin");
    if (!r) { ps(kind ? "  Switched off or not mapped, not read.\r\n" : "  A card this tool doesn't know, not read.\r\n"); sum("Wi-Fi card: its memory was not read (wifi-chip.txt)\r\n"); return; }
    if (kind == 3) { iwcsr(r); return; }              /* before any rw(): the wake-up below is for the 4965 / 5000 only */
    if (kind == 2) {
        u16 w = rr16(r + 0x1000);
        if (w == 0xFFFF && rr16(r + 0x1002) == 0xFFFF) { ps("  No memory answered in its window.\r\n"); sum("Wi-Fi card: no memory answered\r\n"); return; }
        static u8 sp[440]; u32 n = 440; (void)spromrd(&r, 0, 440, sp);
        if (spromok(sp, 128)) n = 128;
        else if (!spromok(sp, 440)) { ps("  What the window shows has no right checksum: not the card's memory, or kept elsewhere on this card. Not saved.\r\n"); sum("Wi-Fi card: its memory was not found where expected (wrong checksum), not saved\r\n"); return; }
        ps("  Checksum right ("); dec(n); ps(" bytes)\r\n");
        int q = chipsave(nm, spromrd, &r, n); chipres("  Wi-Fi card's memory", nm, n, q); return;
    }
    u32 gp = rr(r + 0x24), hw = rr(r); int ok;
    rw(r, hw | 0x00400000); (void)poll32(r, 0x00400000, 20);
    rw(r + 0x24, gp | 4);                               /* clock on */
    ok = poll32(r + 0x24, 1, 2500);
    if (ok) { ok = 0; for (int k = 0; k < 1000 && !ok; k++) { rw(r, rr(r) | 0x00200000); ok = poll32(r, 0x00200000, 2); } if (!ok) rw(r, rr(r) & ~0x00200000u); }
    if (!ok) { ps("  The card did not wake up, not read.\r\n"); sum("Wi-Fi card: did not wake up, not read\r\n"); }
    else {
        u32 sg = rr(r + 0x30) & 7;
        ps("  Signature "); dec(sg); ps(sg == 2 || sg == 4 ? " (right)" : " (not an EEPROM signature)"); nl();
        int q = chipsave(nm, iwlrd, &r, dv <= 0x4230 ? 1024 : 2048); chipres("  Wi-Fi card's memory", nm, dv <= 0x4230 ? 1024 : 2048, q);
        rw(r, rr(r) & ~0x00200000u);
    }
    rw(r + 0x24, gp);
}
static void wifichip(void) {
    static const u16 iw[] = {0x4229, 0x4230, 0x4232, 0x4237, 0x4235, 0x4236, 0x423A, 0x423B, 0x423C, 0x423D};
    int nf = 0;
    ps("Wi-Fi card memory\r\n\r\n");
    if (nopci("Wi-Fi card", "wifi-chip.txt")) return;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = x >> 3 & 31, f = x & 7, id = cfg(b, d, f, 0), dv = id >> 16; int kind = 0;
        if ((cfg(b, d, f, 8) >> 16) != 0x0280) continue;
        if ((id & 0xffff) == 0x8086) for (u32 k = 0; k < sizeof(iw) / 2; k++) if (iw[k] == dv) kind = 1;
        if ((id & 0xffff) == 0x14E4 && dv >= 0x4311 && dv <= 0x432D && dv != 0x4313) kind = 2;      /* 4313 is laid out differently */
        if ((id & 0xffff) == 0x8086 && (dv == 0x2526 || dv == 0x2723)) kind = 3;                    /* 1.7: 9260, AX200 */
        nf++; bdf(x); pc(' '); hx(id & 0xffff, 4); pc(':'); hx(dv, 4); nl();
        u16 cm = cfg16(b, d, f, 4); int on = kind && !(cm & 2) && decodes(x);
        if (on) { ps("  Its memory decoding was off: on for the reads, then off again\r\n"); cfgw16(b, d, f, 4, (u16)(cm | 2)); }
        wifi1(x, dv, kind);
        if (on) cfgw16(b, d, f, 4, cm);
    }
    if (!nf) { ps("No Wi-Fi card found.\r\n"); sum("Wi-Fi card chip: no card, skipped\r\n"); }
    flush("wifi-chip.txt");
}
static void notread(void) {
    int n = pch100();
    ps("Chips that software on this laptop can't copy, or not without a risk\r\n\r\n");
    if (gDell) ps("Keyboard controller (EC): it runs its own program all the time, and Dell gives no command to read that program. Its registers were\r\n"
       "  not read either: two of them hand out key and dock events once, and a read would take them away.");
    else ps("Keyboard controller (EC): it runs its own program all the time, and there is no common command to read that program. Its 256 bytes of\r\n"
       "  RAM are in ec-1.bin (the second read, left out if it is slow, in ec-2.bin).");
    ps(" If it shares the BIOS chip, its program is inside bios-chip.bin; if it has its own chip, only a programmer clip on that\r\n"
       "  chip reads it.\r\n"
       "Battery: its gauge chip answers only through commands sent to the keyboard controller. Not done.\r\n"
       "Touchpad, camera, Bluetooth, TV tuner, fingerprint reader, card reader: their firmware needs maker commands that can also write.\r\n");
    ps(gDell && n ? "  What they say about themselves is in usb.txt and cardreader.txt. The touchpad and the touchscreen were sent nothing.\r\n"
                  : "  What they say about themselves is in ps2.txt and usb.txt.\r\n");
    ps("Sound chip: it has no memory of its own; its registers are in audio.txt.\r\n"
       "Disks: the drive's own firmware is not reachable with standard commands. Identity data is in disks.txt");
    ps(n ? ", wear and error records of an NVMe drive\r\n  in nvme.txt.\r\n" : ".\r\n");
    ps("Processor: the loaded microcode can't be read back, only its version (cpu.txt). The BIOS chip holds the files.\r\n"
       "TPM, if there is one: its contents are secret by design.\r\n");
    if (n) ps("Management Engine: its part of the BIOS chip can be closed to the processor; flash.txt says whether it was. Its memory is never open.\r\n"
       "Thunderbolt controller: its firmware chip answers only to its mailbox, which this tool does not write to. See thunderbolt.txt.\r\n"
       "NVIDIA chip without screen outputs: no chip of its own, its video BIOS comes from the BIOS chip (gpu-bios-ram.bin is the copy in memory).\r\n");
    if (gDell) ps("Dell's own diagnostics (fans, temperatures, battery health, service password): they need an SMI call into the BIOS. Left out on purpose:\r\n"
       "  such a call can also change settings.\r\n");
    flush("chips-not-read.txt");
}
