/* ---- 1.7: 100 series SPI. Its PCI function 00:1f.5 is usually hidden (its id reads FFFF), its registers are not: found through
   the LPC bridge's id. Steps as in Linux spi-intel.c and flashrom ichspi.c ---- */
static u64 spi100(void) {                              /* BAR0, 0 = leave it alone. Reads only */
    u32 b = cfg(0, 31, 5, 0x10), c = cfg(0, 31, 5, 4), l; u64 s = b & 0xFFFFF000u;
    if (!pch100() || b == 0xFFFFFFFFu || (b & 1) || !s) return 0;
    if ((b & 6) == 4) s |= (u64)cfg(0, 31, 5, 0x14) << 32;
    if (c == 0xFFFFFFFFu || !(c & 2) || !mmok(s, 0x100)) return 0;           /* memory decode off: never switched on here */
    l = rr(s + 4);
    return l == 0xFFFFFFFFu || !(l & 0x4000) ? 0 : s;                        /* FDV: descriptor valid */
}
/* One read-only hardware sequencing cycle: 0 read, 5 SFDP, 6 JEDEC id. 1 ok, 0 refused by the chipset (FCERR), -1 no answer.
   The low half of the register holds lock bits (15 FLOCKDN, 12 PRR34, 11 WRSDIS): written back as they are read, as Linux
   does, so nothing gets locked or cleared by this tool. The SMI-on-done bit (31) is off during a cycle and put back after.
   An SMI handler may use the same registers between two of our accesses (it clears FDONE and moves FADDR): seen and repeated. */
#define HSKEEP(s) (rr((s) + 4) & 0xF800u)
static int spi_go(u64 s, u32 cyc, u32 a, u32 n, u8 *out) {
    int refused = 0;
    for (int t = 0; t < 24; t++) {                     /* an SMI handler that runs often must not cost a region */
        u32 st = 0; int i;
        for (i = 0; i < 5000 && (rr(s + 4) & 0x20); i++) gStall(10);         /* SCIP: a cycle is running */
        if (i == 5000) return -1;
        rw(s + 4, HSKEEP(s) | 7);                                            /* clear FDONE FCERR AEL */
        rw(s + 8, (rr(s + 8) & ~0x07FFFFFFu) | (a & 0x07FFFFFF));
        rw(s + 4, (n - 1) << 24 | cyc << 17 | 1 << 16 | HSKEEP(s));          /* FDBC, FCYCLE, FGO */
        for (i = 0; i < 100000; i++) { st = rr(s + 4); if (st & 3) break; if (!(st & 0x20) && i > 50) break; gStall(1); }
        if (st & 2) { rw(s + 4, HSKEEP(s) | 7); if (refused++) return 0; continue; }     /* the same refusal twice is a real one */
        if (!(st & 1)) continue;                                             /* FDONE eaten by an SMI handler, or a timeout */
        for (u32 k = 0; k < n; k += 4) { u32 v = rr(s + 0x10 + k); for (u32 j = 0; j < 4 && k + j < n; j++) out[k + j] = (u8)(v >> 8 * j); }
        st = rr(s + 4);
        if ((rr(s + 8) & 0x07FFFFFF) != (a & 0x07FFFFFF) || (st & 0x23) != 1) continue;     /* somebody else ran a cycle meanwhile */
        rw(s + 4, HSKEEP(s) | 7);
        return 1;
    }
    return refused ? 0 : -1;
}
static int spi_cyc(u64 s, u32 cyc, u32 a, u32 n, u8 *out) {
    if ((cyc != 0 && cyc != 5 && cyc != 6) || !n || n > 64) return 0;        /* never a write, erase, status or RPMC cycle */
    u32 smi = rr(s + 4) >> 31; int r = spi_go(s, cyc, a, n, out);
    if (smi) rw(s + 4, HSKEEP(s) | 0x80000000u);
    return r;
}
static u32 fdo(u64 s, u32 sec, u32 off) { rw(s + 0xB4, sec << 12 | (off & 0xFFC)); return rr(s + 0xB8); }     /* descriptor dword from the controller's copy */
static u32 spisize(u64 s, u32 *map0, u32 *comp) {      /* bytes, from FLMAP0 / FLCOMP; 0 = not believable */
    u32 was = rr(s + 0xB4), sig = fdo(s, 0, 0), n;
    *map0 = fdo(s, 0, 4); *comp = fdo(s, 1, 0); rw(s + 0xB4, was);
    n = *map0 >> 8 & 3;
    if (sig != 0x0FF0A55A || n > 1 || (*comp & 15) > 7 || (*comp >> 4 & 15) > 7) return 0;
    return (0x80000u << (*comp & 15)) + (n ? 0x80000u << (*comp >> 4 & 15) : 0);
}
static void spilocks(u64 s) {                          /* the lines for flash.txt */
    u32 h = rr(s + 4), dl = rr(s + 0xC), fa = rr(s + 0x50), bc = cfg(0, 31, 5, 0xDC), m0, fc, sz; u8 j[4] = {0}, d[16];
    ps("  controller "); hx((u32)s, 8); kv("id", cfg(0, 31, 5, 0), 8); kv("HSFS", h, 8); kv("DLOCK", dl, 8); kv("FRACC", fa, 8); kv("BC", bc, 8); nl();
    ps("  configuration locked (FLOCKDN): "); ps(h & 0x8000 ? "yes" : "NO"); ps("; descriptor override strap: "); ps(h & 0x2000 ? "not set" : "SET");
    ps("; status register writes: "); ps(h & 0x800 ? "blocked" : "open"); nl();
    if (bc != 0xFFFFFFFFu) {
        ps("  BIOS writable only in SMM: "); ps(bc & 0x20 ? "yes" : "no");
        ps("; write protect "); ps(bc & 1 ? "off" : "on"); ps(bc & 2 ? ", locked" : ", not locked"); ps("; top swap "); ps(bc & 0x10 ? "on" : "off");
        ps("; interface lock "); ps(bc & 0x80 ? "set" : "not set"); nl();
    }
    for (int i = 0; i < 5; i++) {
        u32 f = rr(s + 0x84 + 4 * i);
        if (!(f & 0x80008000u)) continue;
        ps("  protected range "); dec((u32)i); ps(" = "); hx((f & 0x7FFF) << 12, 8); pc('-'); hx((f >> 4 & 0x7FFF000) | 0xFFF, 8);
        if (f & 0x8000) ps(", NOT READABLE"); if (f & 0x80000000u) ps(", not writable"); nl();
    }
    sz = spisize(s, &m0, &fc);
    ps("  size by the descriptor: "); dec(sz / 1024); ps(" KB in "); dec((m0 >> 8 & 3) + 1); ps(" chip(s)"); kv("FLMAP0", m0, 8); kv("FLCOMP", fc, 8); nl();
    if (spi_cyc(s, 6, 1, 3, j) == 1) { ps("  JEDEC id "); hx(j[0], 2); hx(j[1], 2); hx(j[2], 2); nl(); chip("SPI flash chip: JEDEC id "); chiphx(j[0], 2); chiphx(j[1], 2); chiphx(j[2], 2); chip("\r\n"); }
    else ps("  JEDEC id: not given\r\n");
    if (spi_cyc(s, 5, 0, 16, d) == 1) { ps("  SFDP header "); for (int i = 0; i < 16; i++) { hx(d[i], 2); pc(' '); } nl(); }
}
/* The BIOS part as the chipset maps it at the top of 4 GB. whole: flash-spi.bin has all of it, so the window is only checked
   against the chip, 64 bytes in every 64 KB. Else the window goes to rom-window.bin: it may show what the chip's own path refused */
static int gWinSame;                               /* 1.7: the mapped BIOS is the chip's own, which flash-spi.bin holds */
static void bioswin(u64 s, int whole) {
    u32 f = rr(s + 0x58), l = ((f >> 4 & 0x7FFF000) | 0xFFF) + 1, b = (f & 0x7FFF) << 12, d8 = cfg(0, 31, 5, 0xD8), n; u64 a;
    if (b >= l || f == 0xFFFFFFFFu) return;
    if (d8 == 0xFFFFFFFFu) d8 = cfg(0, 31, 0, 0xD8);
    n = l - b > 0x1000000 ? 0x1000000 : l - b;
    if (n > 0x400000 && (d8 & 0xFF0F) != 0xFF0F) n = 0x400000;               /* a decode bit is off: only the 4 MB tried since 1.0 */
    a = 0x100000000ULL - n;
    ps("BIOS window "); hx((u32)a, 8); ps("-ffffffff = flash "); hx(l - n, 8); pc('-'); hx(l - 1, 8); kv("decode", d8 & 0xFFFF, 4); nl();
    if (whole) {
        u32 bad = 0, cnt = 0; u8 w[64], c[64];
        for (u32 o = 0; o < n; o += 0x10000) {
            for (u32 i = 0; i < 64; i += 4) *(u32 *)(void *)(w + i) = rr(a + o + i);
            if (spi_cyc(s, 0, l - n + o, 64, c) != 1) continue;
            cnt++; if (!eq(w, c, 64)) bad++;
        }
        ps("  compared with the chip at "); dec(cnt); ps(" places: ");
        if (bad) { dec(bad); ps(" DIFFER (another copy of the BIOS is mapped there, or a part is not decoded)\r\n"); } else { ps("the same\r\n"); gWinSame = cnt == n >> 16 && n >= 0x400000; }
        return;
    }
    chipres("BIOS part, memory mapped", "rom-window.bin", n, chipsave("rom-window.bin", memrd, &a, n));
}
