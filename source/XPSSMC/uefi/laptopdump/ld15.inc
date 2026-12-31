/* ==== 1.5 (26 Nov 2026; owner
   
   ). Each reader below looks for its
   hardware first and says in summary.txt why it skipped. They READ; the only writes are the index / address / command
   selects each one names, and every setting they touch is put back. ==== */

typedef EFI_STATUS (EFIAPI *FREEPOOL)(void *);
static void freepool(void *p) { if (p) ((FREEPOOL)gST->BS->f[6])(p); }
static UN located(const EFI_GUID *g, EFI_HANDLE **h) {
    UN n = 0; *h = 0;
    if (((LOCATEBUF)gST->BS->f[36])(2, g, 0, &n, h)) { *h = 0; return 0; }
    return n;
}
static void *proto(EFI_HANDLE h, const EFI_GUID *g) { void *p = 0; return ((HANDLE_PROTOCOL)gST->BS->f[16])(h, g, &p) ? 0 : p; }
static UN tplup(void) { return ((RAISETPL)gST->BS->f[0])(31); }
static void tpldown(UN t) { ((RESTORETPL)gST->BS->f[1])(t); }
static void hxto(char *o, u32 v, int d) { for (int i = 0; i < d; i++) o[i] = "0123456789abcdef"[(v >> (4 * (d - 1 - i))) & 15]; }
static void bdfname(char *o, const char *pre, u32 bdf, const char *ext) {      /* pre BB-DD-F ext */
    int k = 0;
    while (*pre) o[k++] = *pre++;
    hxto(o + k, bdf >> 8, 2); k += 2; o[k++] = '-'; hxto(o + k, (bdf >> 3) & 31, 2); k += 2; o[k++] = '-'; hxto(o + k, bdf & 7, 1); k++;
    while (*ext) o[k++] = *ext++;
    o[k] = 0;
}
static void bdf(u32 x) { hx(x >> 8, 2); pc(':'); hx((x >> 3) & 31, 2); pc('.'); hx(x & 7, 1); }
static void chipbdf(u32 x) { chiphx(x >> 8, 2); chip(":"); chiphx((x >> 3) & 31, 2); chip("."); chiphx(x & 7, 1); }
static u8 cfg8(u32 b, u32 d, u32 f, u32 off) { return (u8)(cfg(b, d, f, off) >> (8 * (off & 3))); }
static void cfgw(u32 b, u32 d, u32 f, u32 off, u32 v) { outl(0xCF8, 0x80000000u | (b << 16) | (d << 11) | (f << 8) | (off & 0xFC)); outl(0xCFC, v); }
/* 1.7: nothing past 39 address bits: no laptop maps that, and a read there would be a page fault, a stopped machine */
static int mmok(u64 a, u64 n) { return a && a <= 0x8000000000ULL - n && (sizeof(UN) == 8 || a + n <= 0x100000000ULL); }
static u32 mr32(u64 a) { return *(volatile u32 *)(UN)a; }
static u8 mr8(u64 a) { return *(volatile u8 *)(UN)a; }
static void mcopy32(u8 *d, u64 a, u32 n) { for (u32 i = 0; i + 4 <= n; i += 4) *(u32 *)(d + i) = mr32(a + i); }
static void strz(const u8 *s, u32 n) {              /* printable characters of a fixed field, trailing spaces dropped */
    u32 e = n;
    while (e && (s[e - 1] == ' ' || s[e - 1] == 0)) e--;
    for (u32 i = 0; i < e; i++) pc(s[i] >= 0x20 && s[i] < 0x7F ? (char)s[i] : '.');
}
/* 1.7: how many bytes of a device path node may be shown. Only kinds that can't name this one device or owner: a drive's EUI64, partition
   GUIDs, USB serial numbers, network addresses and names, and kinds not listed here are printed as ".." */
static u32 dpsafe(const u8 *n) {
    switch (n[0] << 8 | n[1]) {
    case 0x0101: case 0x0102: case 0x0103: case 0x0105: case 0x0201: case 0x0203: case 0x0301: case 0x0302: case 0x0305: case 0x030F: case 0x0311:
    case 0x0312: case 0x0402: case 0x0404: case 0x0406: case 0x0407: return 0xFFFF;
    case 0x0104: case 0x030A: case 0x0403: return 20;  /* a maker's node: its GUID only */
    case 0x0202: return 16;                            /* ACPI ids, without the text form of the unit id */
    case 0x0310: return 10;                            /* USB maker and product, without the serial number */
    case 0x0317: case 0x0501: return 8;                /* NVMe namespace number; BIOS boot entry type */
    case 0x0401: return 24;                            /* partition number and place */
    }
    return 4;
}
static void dpath(EFI_HANDLE h) {
    const u8 *dp = proto(h, &gDevPath);
    if (!dp) { ps("(no device path)"); return; }
    for (int node = 0; node < 16; node++) {
        u32 l = dp[2] | (u32)dp[3] << 8;
        if (dp[0] == 0x7F || l < 4) break;
        hx(dp[0], 2); pc('.'); hx(dp[1], 2); pc(':');
        u32 pv = dpsafe(dp); for (u32 b = 4; b < l && b < 28; b++) if (b < pv) hx(dp[b], 2); else ps("..");
        pc(' ');
        dp += l;
    }
}
static u32 pcicap(u32 b, u32 d, u32 f, u8 id) {
    if (!(cfg(b, d, f, 4) & 0x100000)) return 0;
    u32 p = cfg8(b, d, f, 0x34) & 0xFC;
    for (int i = 0; i < 48 && p >= 0x40; i++) {
        u32 v = cfg(b, d, f, p);
        if ((v & 0xff) == id) return p;
        p = (v >> 8) & 0xFC;
    }
    return 0;
}
#define DB(x) ((x) >> 8), (((x) >> 3) & 31), ((x) & 7)
#include "ld17a.inc"                                /* 1.7: helpers for 2015 and later laptops */

/* ---- host bridge blocks, LPC decoding, ME status: chipset.txt, mchbar.bin, dmibar.bin, epbar.bin ---- */
static void hbar(u32 off, int w64, u32 sz, const char *fn, const char *what) {
    u64 v = cfg(0, 0, 0, off);
    if (w64) v |= (u64)cfg(0, 0, 0, off + 4) << 32;
    ps(what); ps(" (host bridge "); hx(off, 2); ps("h) = "); hx64(v);
    if (!(v & 1)) { ps(": not enabled, not read"); nl(); return; }
    u64 a = v & ~((u64)sz - 1);
    if (!mmok(a, sz)) { ps(": above 4 GB, not reachable from this IA32 build"); nl(); return; }
    mcopy32(big, a, sz);
    fwrite_all(fn, big, sz);
    ps(": "); dec(sz / 1024); ps(" KB written to "); ps(fn); nl();
}
static int snb_plus(u32 d) {
    static const u16 r[][2] = {{0x0100, 0x015F}, {0x0A00, 0x0A0F}, {0x0C00, 0x0C0F}, {0x0D00, 0x0D0F}, {0x1600, 0x160F},
        {0x1900, 0x191F}, {0x5900, 0x591F}, {0x3E00, 0x3E3F}, {0x9B00, 0x9B7F}, {0x8A00, 0x8A1F}, {0x9A00, 0x9A1F},
        {0x4C00, 0x4C7F}, {0x4600, 0x467F}, {0xA700, 0xA7FF}, {0x7D00, 0x7D3F}};
    for (u32 i = 0; i < sizeof(r) / sizeof(r[0]); i++) if (d >= r[i][0] && d <= r[i][1]) return 1;
    return 0;
}
static void lpcmore(void); static void mestat(u32 b, u32 d, u32 f);      /* 1.7, ld17p.inc */
static void chipset(void) {
    u32 id = cfg(0, 0, 0, 0), dv = id >> 16;
    ps("Chipset registers outside PCI configuration space (memory blocks of the host bridge), the LPC bridge's decode\r\n"
       "windows and the Management Engine status\r\n\r\n");
    if ((id & 0xffff) == 0x8086) {
        if ((dv & 0xFF00) == 0x2700) {                                     /* 945 */
            hbar(0x44, 0, 0x4000, "mchbar.bin", "MCHBAR"); hbar(0x4C, 0, 0x1000, "dmibar.bin", "DMIBAR"); hbar(0x40, 0, 0x1000, "epbar.bin", "EPBAR");
        } else if ((dv & 0xFF00) == 0x2900 || (dv & 0xFF00) == 0x2A00 || (dv & 0xFF00) == 0x2E00 || (dv >= 0x0040 && dv <= 0x006F)) {
            hbar(0x48, 1, 0x4000, "mchbar.bin", "MCHBAR"); hbar(0x68, 1, 0x1000, "dmibar.bin", "DMIBAR"); hbar(0x40, 1, 0x1000, "epbar.bin", "EPBAR");
        } else if (snb_plus(dv)) {
            hbar(0x48, 1, 0x8000, "mchbar.bin", "MCHBAR"); hbar(0x68, 1, 0x1000, "dmibar.bin", "DMIBAR"); hbar(0x40, 1, 0x1000, "epbar.bin", "EPBAR");
        } else { ps("Intel host bridge "); hx(dv, 4); ps(" is not one whose memory blocks this tool knows: not read"); nl(); }
    } else { ps("Host bridge vendor "); hx(id & 0xffff, 4); ps(": not Intel, no MCHBAR / DMIBAR / EPBAR"); nl(); }
    nl();
    u32 lid = cfg(0, 31, 0, 0);
    if ((lid & 0xffff) == 0x8086 && (cfg(0, 31, 0, 8) >> 16) == 0x0601) {
        u32 io = cfg(0, 31, 0, 0x80), en = io >> 16;
        static const char *bit[16] = {"COM A", "COM B", "LPT", "floppy", "", "", "", "", "game 200", "game 208",
                                      "keyboard 60/64", "EC 62/66", "Super I/O 2E/2F", "Super I/O 4E/4F", "", ""};
        ps("LPC bridge "); hx(lid >> 16, 4); ps(": I/O decode "); hx(io & 0xffff, 4); ps(", enables "); hx(en, 4); ps(":");
        for (int k = 0; k < 16; k++) if ((en >> k & 1) && bit[k][0]) { pc(' '); ps(bit[k]); pc(';'); }
        nl(); lpcmore();
        for (u32 g = 0; g < 4; g++) {
            u32 v = cfg(0, 31, 0, 0x84 + 4 * g);
            ps("  generic range "); dec(g + 1); ps(": "); hx(v, 8);
            if (v & 1) { ps(" = ports "); hx(v & 0xFFFC, 4); pc('-'); hx((v & 0xFFFC) | ((v >> 16) & 0xFC) | 3, 4); }
            else ps(" (off)");
            nl();
        }
    } else { ps("00:1f.0 is not an Intel LPC bridge: no decode windows"); nl(); }
    nl();
    int nme = 0;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = (x >> 3) & 31, f = x & 7;
        if (b || (cfg(b, d, f, 0) & 0xffff) != 0x8086 || (cfg(b, d, f, 8) >> 16) != 0x0780 || f) continue;
        u32 h1 = cfg(b, d, f, 0x40);
        static const char *cws[16] = {"reset", "initialising", "recovery", "3", "4", "normal", "disabled wait", "transition",
                                      "invalid CPU plugged in", "9", "a", "b", "c", "d", "e", "f"};
        static const char *om[16] = {"normal", "1", "debug", "soft temporary disable", "security override (jumper)",
                                     "security override (host message)", "6", "7", "8", "9", "a", "b", "c", "d", "e", "f"};
        ps("Management Engine interface "); bdf(x); ps(": FWSTS1 "); hx(h1, 8); ps(" FWSTS2 "); hx(cfg(b, d, f, 0x48), 8);
        ps(" FWSTS3-6 "); for (u32 o = 0x60; o <= 0x6C; o += 4) { hx(cfg(b, d, f, o), 8); pc(' '); }
        ps("= state "); ps(cws[h1 & 15]); ps(", mode "); ps(om[(h1 >> 16) & 15]); ps(", error code "); hx((h1 >> 12) & 15, 1); nl();
        if (pch100()) mestat(b, d, f);
        chip("Management Engine: "); chip(cws[h1 & 15]); chip(", "); chip(om[(h1 >> 16) & 15]); chip(" (FWSTS1 "); chiphx(h1, 8); chip(")\r\n");
        nme++;
    }
    if (!nme) { ps("No Management Engine interface on the PCI bus (hidden by the firmware, disabled, or none on this chipset)"); nl(); }
    flush("chipset.txt");
    sum("Chipset: host bridge blocks, LPC decode windows and ME status in chipset.txt\r\n");
}

/* ---- every other embedded controller: the ECDT's, and each PNP0C09 device whose _CRS is two I/O ports 4 apart ---- */
static void ecs_more(void) {
    if (gDell) { sum("EC: a Dell's interface hands out key and dock events once; reading it would take them, not touched\r\n"); return; }
    static u8 t[256];
    u16 pr[6][2]; int np = 0;
    static const u8 id[4] = {0x41, 0xD0, 0x0C, 0x09};
    for (int i = 0; i < gNTab; i++) {
        const u8 *tb = gTab[i]; u32 l = tlen(tb);
        if (l < 44 || l > 0x200000 || eq(tb, "FACS", 4)) continue;
        u16 cand[16][2]; int nc = 0;
        if (eq(tb, "ECDT", 4) && l >= 60 && tb[36] == 1 && tb[48] == 1) { cand[nc][0] = *(const u16 *)(tb + 52); cand[nc][1] = *(const u16 *)(tb + 40); nc++; }
        for (u32 p = 36; p + 4 <= l && nc < 16; p++) {
            if (!eq(tb + p, id, 4)) continue;
            for (u32 q = p + 4; q < p + 256 && q + 16 <= l; q++)
                if (tb[q] == 0x47 && tb[q + 1] == 1 && tb[q + 8] == 0x47 && tb[q + 9] == 1) {
                    u16 d = (u16)(tb[q + 2] | tb[q + 3] << 8), c = (u16)(tb[q + 10] | tb[q + 11] << 8);
                    if (d == (u16)(tb[q + 4] | tb[q + 5] << 8) && c == (u16)(tb[q + 12] | tb[q + 13] << 8)) { cand[nc][0] = d; cand[nc][1] = c; nc++; }
                    break;
                }
        }
        for (int k = 0; k < nc; k++) {
            u16 d = cand[k][0], c = cand[k][1]; int dup = 0;
            if ((d == 0x62 && c == 0x66) || c != d + 4 || d <= 0x64 || (d >= 0x70 && d <= 0x9F) || (d >= 0xCF8 && d <= 0xCFF)) continue;
            for (int m = 0; m < np; m++) if (pr[m][0] == d) dup = 1;
            if (!dup && np < 6) { pr[np][0] = d; pr[np][1] = c; np++; }
        }
    }
    for (int k = 0; k < np; k++) {
        char nm[24] = "ec-0000-0000.bin";
        hxto(nm + 3, pr[k][0], 4); hxto(nm + 8, pr[k][1], 4);
        gEcD = pr[k][0]; gEcC = pr[k][1];
        sum("EC on "); sumhx(gEcD, 4); sum("/"); sumhx(gEcC, 4); sum(": ");
        if (inb(gEcC) == 0xFF) { sum("status port reads FF, not touched\r\n"); continue; }
        for (int i = 0; i < 16 && (inb(gEcC) & 1); i++) { (void)inb(gEcD); gStall(50); }
        int bad; u32 n = ec_pass(t, &bad);
        fwrite_all(nm, t, bad >= 3 ? 256 : n);
        if (bad < 3 && n < 256) { sum(nm); sum(": "); ec_cut(n); }
        else { sum(bad >= 3 ? "three reads timed out, stopped; " : "RAM 00-FF read, "); sum(nm); sum("\r\n"); }
        chip("Embedded controller on ports "); chiphx(gEcD, 4); chip("/"); chiphx(gEcC, 4); chip(" (declared in ACPI), "); chip(nm); chip("\r\n");
    }
    gEcD = 0x62; gEcC = 0x66;
    if (!np) sum("EC: no second embedded controller declared\r\n");
}

/* ---- PCIe extended configuration space (4 KB per function, through the MCFG window) ---- */
static void pciext(void) {
    const u8 *m = 0; u32 nf = 0;
    for (int i = 0; i < gNTab; i++) if (eq(gTab[i], "MCFG", 4) && tlen(gTab[i]) >= 60) m = gTab[i];
    if (!m) { sum("PCIe extended configuration: no MCFG table, skipped\r\n"); return; }
    u64 base = *(const u64 *)(m + 44); u32 sb = m[54], eb = m[55];
    if (!mmok(base, (u64)(eb + 1) << 20)) { sum("PCIe extended configuration: MCFG window above 4 GB, not reachable from IA32\r\n"); return; }
    mkdir(L"pciext");
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = (x >> 3) & 31, f = x & 7;
        if (b < sb || b > eb) continue;
        u64 a = base + ((u64)b << 20) + ((u64)d << 15) + ((u64)f << 12);
        if (mr32(a) != cfg(b, d, f, 0)) { sum("PCIe extended configuration: the MCFG window does not match the PCI ids, stopped\r\n"); return; }
        u32 v = mr32(a + 0x100);
        if (!v || v == 0xFFFFFFFFu) continue;
        mcopy32(big, a, 4096);
        for (u32 o = 0x100, k = 0; o >= 0x100 && k < 64; k++) { u32 c = v32(big + o); if (!c || c == 0xFFFFFFFFu) break;      /* 1.7: the device serial number (on network cards the address) */
            if ((c & 0xFFFF) == 3 && o <= 0xFF4) memset(big + o + 4, 0, 8);
            o = c >> 20 & 0xFFC; }
        char nm[32]; bdfname(nm, "pciext\\", x, ".bin");
        fwrite_all(nm, big, 4096); nf++;
    }
    sum("PCIe extended configuration: MCFG base "); sumhx((u32)(base >> 32), 8); sumhx((u32)base, 8); sum(", ");
    sumhx(nf, 3); sum(" function(s) with extended capabilities written to pciext\\\r\n");
}

/* ---- option ROMs (video BIOS, network boot, storage) and the network cards' VPD: roms.txt, rom\, vpd.txt ---- */
static const EFI_GUID gPciIo = {0x4CF5B200, 0x68B8, 0x4CA5, {0x9E, 0xEC, 0xB2, 0x3E, 0x3F, 0x50, 0x02, 0x9A}};
typedef struct { void *f[18]; u64 RomSize; void *RomImage; } PCIIO;
typedef EFI_STATUS (EFIAPI *PCILOC)(PCIIO *, UN *, UN *, UN *, UN *);
static void romimgs(const u8 *r, u32 n) {           /* the image chain: code type, vendor:device, size */
    static const char *ty[4] = {"x86 BIOS", "Open Firmware", "PA-RISC", "EFI"};
    for (u32 off = 0, k = 0; off + 0x1A <= n && k < 8; k++) {
        if (r[off] != 0x55 || r[off + 1] != 0xAA) break;
        u32 pp = off + (r[off + 0x18] | (u32)r[off + 0x19] << 8), il;
        ps("    image "); dec(k + 1); ps(" at "); hx(off, 6);
        if (pp + 0x18 > n || !eq(r + pp, "PCIR", 4)) { il = r[off + 2] * 512u; ps(": legacy, "); dec(il / 1024); ps(" KB"); nl(); break; }
        il = (r[pp + 0x10] | (u32)r[pp + 0x11] << 8) * 512u;
        ps(": "); ps(r[pp + 0x14] < 4 ? ty[r[pp + 0x14]] : "other"); ps(", "); hx(r[pp + 4] | (u32)r[pp + 5] << 8, 4); pc(':');
        hx(r[pp + 6] | (u32)r[pp + 7] << 8, 4); ps(", class "); hx(r[pp + 0x0D] | (u32)r[pp + 0x0E] << 8 | (u32)r[pp + 0x0F] << 16, 6);
        ps(", "); dec(il / 1024); ps(" KB"); nl();
        if (!il || (r[pp + 0x15] & 0x80)) break;
        off += il;
    }
}
static void roms(void) {
    u32 got[64], ng = 0, nbar = 0;
    EFI_HANDLE *h = 0; UN n = located(&gPciIo, &h);
    mkdir(L"rom");
    ps("Option ROMs. From the PCI bus driver's copy when it made one, else read through the card's ROM BAR (display\r\n"
       "and network cards only: the BAR is switched on for the copy and put back as it was).\r\n\r\n");
    for (UN k = 0; k < n && ng < 64; k++) {
        PCIIO *p = proto(h[k], &gPciIo); UN sg, b, d, f;
        if (!p || !p->RomSize || !p->RomImage || p->RomSize > 0x1000000 || ((PCILOC)p->f[14])(p, &sg, &b, &d, &f)) continue;
        u32 x = (u32)(b << 8 | d << 3 | f); char nm[32];
        bdfname(nm, "rom\\", x, ".rom");
        fwrite_all(nm, p->RomImage, (UN)p->RomSize);
        got[ng++] = x;
        bdf(x); ps(": "); dec((u32)p->RomSize); ps(" bytes from the PCI bus driver, "); ps(nm); nl();
        romimgs(p->RomImage, (u32)p->RomSize);
        chip("Option ROM "); chipbdf(x); chip(": "); chipdec((u32)p->RomSize / 1024); chip(" KB, "); chip(nm); chip("\r\n");
    }
    freepool(h);
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = (x >> 3) & 31, f = x & 7, cl = cfg(b, d, f, 8) >> 24, dup = 0;
        if ((cl != 2 && cl != 3) || ((cfg(b, d, f, 0x0C) >> 16) & 0x7F) != 0) continue;
        for (u32 k = 0; k < ng; k++) if (got[k] == x) dup = 1;
        if (dup) continue;
        if ((cfg(b, d, f, 0) & 0xffff) == 0x10DE && cfg(b, d, f, 8) >> 16 == 0x0302) continue;     /* 1.7: a second graphics chip without outputs has no ROM; see gpu-chip.txt */
        u32 orig = cfg(b, d, f, 0x30), size = 0, tot = 0; u16 cmd = cfg16(b, d, f, 4);
        bdf(x); ps(cl == 3 ? " (display)" : " (network)"); ps(": ROM BAR "); hx(orig, 8);
        if (!(orig & 0xFFFFF800u)) { ps(": no address assigned, not read"); nl(); continue; }
        if (!(cmd & 2)) { ps(": the card's memory decoding is off, not read"); nl(); continue; }
        UN tpl = tplup();
        cfgw(b, d, f, 0x30, 0xFFFFF800u);                 /* size it with the ROM switched off */
        u32 mask = cfg(b, d, f, 0x30) & 0xFFFFF800u;
        cfgw(b, d, f, 0x30, orig & ~1u);
        if (mask) size = ~mask + 1;
        if (size >= 2048 && size <= 0x1000000) {
            u64 a = orig & 0xFFFFF800u; u32 off = 0;
            cfgw(b, d, f, 0x30, (orig & 0xFFFFF800u) | 1);
            for (int k = 0; k < 8 && off + 0x1A <= size && off < sizeof(big); k++) {   /* stay inside the images */
                if (mr8(a + off) != 0x55 || mr8(a + off + 1) != 0xAA) break;
                u32 pp = off + (mr8(a + off + 0x18) | (u32)mr8(a + off + 0x19) << 8), il;
                if (pp + 0x18 > size || mr8(a + pp) != 'P' || mr8(a + pp + 1) != 'C' || mr8(a + pp + 2) != 'I' || mr8(a + pp + 3) != 'R') {
                    off += mr8(a + off + 2) * 512u; break;
                }
                il = (mr8(a + pp + 0x10) | (u32)mr8(a + pp + 0x11) << 8) * 512u;
                if (!il) break;
                off += il;
                if (mr8(a + pp + 0x15) & 0x80) break;
            }
            tot = off > size ? size : off;
            if (tot > sizeof(big)) tot = sizeof(big);
            for (u32 o = 0; o < tot; o++) big[o] = mr8(a + o);
        }
        cfgw(b, d, f, 0x30, orig);
        tpldown(tpl);
        ps(", decodes "); dec(size / 1024); ps(" KB");
        if (!tot) { ps(": no 55AA image in it"); nl(); continue; }
        char nm[32]; bdfname(nm, "rom\\", x, ".rom");
        fwrite_all(nm, big, tot); nbar++;
        ps(", "); dec(tot); ps(" bytes of images written to "); ps(nm); nl();
        romimgs(big, tot);
        chip(cl == 3 ? "Video BIOS " : "Network boot ROM "); chipbdf(x); chip(": "); chipdec(tot / 1024); chip(" KB from the ROM BAR, "); chip(nm); chip("\r\n");
    }
    if (!ng && !nbar) ps("No option ROM found (on a BIOS laptop the video BIOS is in mem-c0000.bin; on MXM machines it can live in the system flash).\r\n");
    flush("roms.txt");
    sum("Option ROMs: "); sumhx(ng, 2); sum(" from the bus driver, "); sumhx(nbar, 2); sum(" through ROM BARs (roms.txt, rom\\)\r\n");
    /* VPD (part number, serial, MAC on some cards) of every network card, read through its VPD capability (03h):
       write the address, wait for the flag, read the data; stops at the end tag, 1 KB at most. Atheros (1969) is
       left alone: some of its parts hang on VPD reads. */
    u32 nv = 0;
    ps("Vital product data of the network cards (VPD capability)\r\n\r\n");
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = (x >> 3) & 31, f = x & 7, id = cfg(b, d, f, 0);
        if ((cfg(b, d, f, 8) >> 24) != 2 || (id & 0xffff) == 0x1969) continue;
        u32 cp = pcicap(b, d, f, 0x03), got4 = 0, p = 0;
        bdf(x); ps(" "); hx(id & 0xffff, 4); pc(':'); hx(id >> 16, 4);
        if (!cp) { ps(": no VPD capability"); nl(); nl(); continue; }
        static u8 v[1024];
        while (got4 < 1024) {                       /* read on demand, 4 bytes per access */
            u32 need = p + 3;
            while (got4 < need && got4 < 1024) {
                cfgw16(b, d, f, cp + 2, (u16)got4);
                int ok = 0;
                for (int t = 0; t < 1000; t++) { if (cfg16(b, d, f, cp + 2) & 0x8000) { ok = 1; break; } gStall(10); }
                if (!ok) break;
                *(u32 *)(v + got4) = cfg(b, d, f, cp + 4); got4 += 4;
            }
            if (got4 < need) break;
            u8 tag = v[p]; u32 l, hdr;
            if (tag & 0x80) { l = v[p + 1] | (u32)v[p + 2] << 8; hdr = 3; } else { l = tag & 7; hdr = 1; }
            if (!(tag & 0x80) && ((tag >> 3) & 15) == 15) break;               /* end tag */
            if (p + hdr + l > 1024) break;
            need = p + hdr + l;
            while (got4 < need) {
                cfgw16(b, d, f, cp + 2, (u16)got4);
                int ok = 0;
                for (int t = 0; t < 1000; t++) { if (cfg16(b, d, f, cp + 2) & 0x8000) { ok = 1; break; } gStall(10); }
                if (!ok) break;
                *(u32 *)(v + got4) = cfg(b, d, f, cp + 4); got4 += 4;
            }
            if (got4 < need) break;
            const u8 *q = v + p + hdr;
            if (tag == 0x82) { nl(); ps("  name: "); strz(q, l); chip("Network card "); chipbdf(x); chip(": "); chipstr(q, l); chip(" (VPD)\r\n"); }
            else if (tag == 0x90 || tag == 0x91) {
                for (u32 k = 0; k + 3 <= l; ) {
                    u32 kl = q[k + 2];
                    if (k + 3 + kl > l) break;
                    nl(); ps(tag == 0x90 ? "  " : "  (writable) "); pc((char)q[k]); pc((char)q[k + 1]); ps(": ");
                    if (q[k] == 'R' && q[k + 1] == 'V') ps("(checksum)"); else strz(q + k + 3, kl);
                    k += 3 + kl;
                }
            }
            p += hdr + l;
        }
        if (got4) { char nm[32]; bdfname(nm, "vpd-", x, ".bin"); fwrite_all(nm, v, got4); nv++; nl(); ps("  "); dec(got4); ps(" bytes in "); ps(nm); }
        else ps(": the VPD capability did not answer");
        nl(); nl();
    }
    flush("vpd.txt");
    sum("VPD: "); sumhx(nv, 2); sum(" network card(s) read (vpd.txt)\r\n");
}

#include "ld17v.inc"                                /* 1.7: the VBT in words, the firmware's video modes */
/* ---- Intel graphics OpRegion and VBT; EDID of every display the firmware discovered: graphics.txt, edid.txt ---- */
static void opregion(void) {
    u32 id = cfg(0, 2, 0, 0);
    ps("Intel graphics OpRegion (the table the video driver reads: panel type, backlight, the VBT)\r\n\r\n");
    if ((id & 0xffff) != 0x8086 || (cfg(0, 2, 0, 8) >> 24) != 3) { ps("00:02.0 is not an Intel display device (none, or switched off in setup).\r\n"); flush("graphics.txt"); sum("Intel graphics: none at 00:02.0\r\n"); return; }
    u32 asls = cfg(0, 2, 0, 0xFC);
    const u8 *o = (const u8 *)(UN)asls;
    if (!asls || asls == 0xFFFFFFFFu || !eq(o, "IntelGraphicsMem", 16)) { ps("ASLS "); hx(asls, 8); ps(": no OpRegion there.\r\n"); flush("graphics.txt"); sum("Intel graphics: no OpRegion\r\n"); return; }
    memcpy(big, o, 8192); if (*(const u32 *)(o + 0x58) & 16) memset(big + 0x1C00, 0, 0x104);      /* 1.7: mailbox 5 is the panel's EDID with its serial number */
    fwrite_all("igd-opregion.bin", big, 8192);
    ps("OpRegion at "); hx(asls, 8); ps(", version "); dec(o[0x17]); pc('.'); dec(o[0x16]); ps(", BIOS "); strz(o + 0x18, 32); ps(", VBIOS "); strz(o + 0x38, 16);
    ps(", mailboxes "); hx(*(const u32 *)(o + 0x58), 8); nl();
    const u8 *vb = 0; u32 vmax = 0;
    u64 rvda = *(const u64 *)(o + 0x3BA); u32 rvds = *(const u32 *)(o + 0x3C2);
    u32 mb = *(const u32 *)(o + 0x58);              /* 1.7: the order Linux uses: RVDA first, mailbox 4 may hold a cut or old copy */
    if (o[0x17] >= 2 && (mb & 4) && rvda && rvds && rvds <= 0x10000) {
        u64 a = (o[0x17] > 2 || o[0x16] >= 1) ? asls + rvda : rvda;
        if (mmok(a, rvds) && vbt_bdb((const u8 *)(UN)a, rvds)) { vb = (const u8 *)(UN)a; vmax = rvds; }
    }
    if (!vb && eq(o + 0x400, "$VBT", 4)) { vb = o + 0x400; vmax = mb & 0x10 ? 6144 : 7168; }
    if (vb) {
        u32 vs = *(const u16 *)(vb + 24);
        if (!vs || vs > vmax) vs = vmax;
        fwrite_all("igd-vbt.bin", vb, vs);
        ps("VBT: "); strz(vb, 20); ps(", "); dec(vs); ps(" bytes in igd-vbt.bin"); nl();
        chip("Intel graphics: OpRegion "); chipdec(o[0x17]); chip("."); chipdec(o[0x16]); chip(", VBT \""); chipstr(vb, 20); chip("\" (igd-vbt.bin)\r\n");
        vbt_text(vb, vs);
    } else ps("No VBT found in mailbox 4 or through RVDA.\r\n");
    flush("graphics.txt");
    sum("Intel graphics: OpRegion"); sum(vb ? " and VBT" : ""); sum(" written (graphics.txt)\r\n");
}
static const EFI_GUID gEdidDisc = {0x1C0C34F6, 0xD380, 0x41FA, {0xA0, 0x49, 0x8A, 0xD0, 0x6C, 0x1A, 0x66, 0xAA}};
static const EFI_GUID gEdidAct = {0xBD8C1056, 0x9F36, 0x44EC, {0x92, 0xA8, 0xA6, 0x33, 0x7F, 0x81, 0x79, 0x86}};
typedef struct { u32 n; u8 *p; } EDIDP;
static void edid_to(const char *fname, const char *pre) {
    int tot = 0;
    ps("EDID of each display the firmware's video driver discovered / uses (panel maker, model, size, native mode)\r\n\r\n");
    for (int w = 0; w < 2; w++) {
        EFI_HANDLE *h = 0; UN n = located(w ? &gEdidAct : &gEdidDisc, &h);
        for (UN k = 0; k < n && k < 8; k++) {
            EDIDP *e = proto(h[k], w ? &gEdidAct : &gEdidDisc);
            if (!e || e->n < 128 || e->n > 4096 || !e->p) continue;
            const u8 *p = e->p; char nm[40]; int o = 0;
            for (const char *s = pre; *s; s++) nm[o++] = *s;
            for (const char *s = w ? "edid-active-" : "edid-discovered-"; *s; s++) nm[o++] = *s;
            nm[o++] = (char)('1' + k); nm[o++] = '.'; nm[o++] = 'b'; nm[o++] = 'i'; nm[o++] = 'n'; nm[o] = 0;
            fwrite_all(nm, p, e->n); tot++;
            u32 mf = (u32)p[8] << 8 | p[9];
            ps(w ? "active " : "discovered "); dec((u32)k + 1); ps(": "); dpath(h[k]); nl();
            ps("  maker "); pc((char)('@' + ((mf >> 10) & 31))); pc((char)('@' + ((mf >> 5) & 31))); pc((char)('@' + (mf & 31)));
            ps(", product "); hx(p[10] | (u32)p[11] << 8, 4); ps(", EDID "); dec(p[18]); pc('.'); dec(p[19]);
            ps(", "); dec(p[21]); ps(" x "); dec(p[22]); ps(" cm, native "); dec(p[56] | (u32)(p[58] >> 4) << 8); ps(" x "); dec(p[59] | (u32)(p[61] >> 4) << 8);
            for (u32 dsc = 54; dsc <= 108; dsc += 18)
                if (!p[dsc] && !p[dsc + 1] && (p[dsc + 3] == 0xFC || p[dsc + 3] == 0xFE)) { ps(p[dsc + 3] == 0xFC ? ", name " : ", text "); strz(p + dsc + 5, 13); }
            ps(", "); ps(nm); nl();
            if (w && !*pre) {
                chip("Display: "); chip((char[]){(char)('@' + ((mf >> 10) & 31)), (char)('@' + ((mf >> 5) & 31)), (char)('@' + (mf & 31)), 0});
                chip(" "); chiphx(p[10] | (u32)p[11] << 8, 4);
                for (u32 dsc = 54; dsc <= 108; dsc += 18) if (!p[dsc] && !p[dsc + 1] && (p[dsc + 3] == 0xFC || p[dsc + 3] == 0xFE)) { chip(" "); chipstr(p + dsc + 5, 13); }
                chip(" ("); chip(nm); chip(")\r\n");
            }
        }
        freepool(h);
    }
    if (!tot) ps("None (no EDID protocol: the video driver did not read one, or this runs before it started).\r\n");
    flush(fname);
    if (!*pre) { sum("EDID: "); sumhx((u32)tot, 2); sum(" block(s) (edid.txt)\r\n"); }
}

/* ---- USB: every device the firmware enumerated, with its strings, full configuration descriptor and HID report
   descriptors (keyboards, touchpads, fingerprint readers, webcams, Bluetooth show up here); a Bluetooth controller is
   asked its HCI / LMP version and maker (HCI command Read Local Version, read-only) ---- */
static const EFI_GUID gUsbIo = {0x2B2F68D6, 0x0CD2, 0x44CF, {0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75}};
typedef struct { void *f[13]; } USBIO;
typedef EFI_STATUS (EFIAPI *USBCTL)(USBIO *, void *, u32, u32, void *, UN, u32 *);
typedef EFI_STATUS (EFIAPI *USBINT)(USBIO *, u8, void *, UN *, UN, u32 *);
typedef EFI_STATUS (EFIAPI *USBDESC)(USBIO *, void *);
typedef EFI_STATUS (EFIAPI *USBEP)(USBIO *, u8, void *);
typedef EFI_STATUS (EFIAPI *USBSTR)(USBIO *, u16, u8, u16 **);
typedef EFI_STATUS (EFIAPI *USBLANG)(USBIO *, u16 **, u16 *);
static void usbstr(USBIO *u, u16 lang, u8 idx, int tochip) {
    u16 *s = 0;
    if (!idx || ((USBSTR)u->f[10])(u, lang, idx, &s) || !s) return;
    for (u32 a = 0, r = 0, g = 0; a < 127; a++) {     /* 1.7: 12 and more capitals and digits in a row are a part's serial number (Dell webcams) */
        u16 c = s[a]; int d = c >= '0' && c <= '9';
        if (d || (c >= 'A' && c <= 'Z')) { r++; g |= (u32)d; continue; }
        if (r >= 12 && g) for (u32 k = a - r; k < a; k++) s[k] = 'X';
        r = g = 0; if (!c) { privblank((u8 *)s, 2 * a); break; }      /* and the private strings already known */
    }
    pc(' '); pc('"');
    for (int i = 0; s[i] && i < 126; i++) { char c = s[i] >= 0x20 && s[i] < 0x7F ? (char)s[i] : '.'; pc(c); if (tochip) { char t[2] = {c, 0}; chip(t); } }
    pc('"');
    if (tochip) chip(" ");
    freepool(s);
}
static int usb_get(USBIO *u, u8 rt, u16 val, u16 idx, void *data, u16 ln) {
    u16 req[4]; u32 st = 0;
    req[0] = (u16)(rt | 6 << 8); req[1] = val; req[2] = idx; req[3] = ln;
    return !((USBCTL)u->f[0])(u, req, 0, 1000, data, ln, &st);
}
/* Intel Bluetooth (Linux btintel_read_version): what the chip is and if its firmware is loaded. FC05 only reads */
#ifndef DUMP_DRIVER                                 /* not in the automatic driver: a maker's command, only when someone is there */
static int bt_intel(USBIO *u, u8 ep) {
    u16 req[4] = {0x0020, 0, 0, 3}; u8 cmd[3] = {0x05, 0xFC, 0x00}, ev[64]; u32 st = 0;
    if (((USBCTL)u->f[0])(u, req, 1, 1000, cmd, 3, &st)) return -1;
    for (int t = 0; t < 4; t++) {
        UN n = sizeof(ev);
        memset(ev, 0, sizeof(ev));
        if (((USBINT)u->f[3])(u, ep, ev, &n, 1000, &st)) break;
        if (n < 15 || ev[0] != 0x0E || ev[3] != 0x05 || ev[4] != 0xFC) continue;
        if (ev[5]) return -1;
        ps("    Intel Bluetooth: "); ps(ev[7] == 0x14 ? "AX200" : ev[7] == 0x12 ? "9260" : ev[7] == 0x11 ? "9560" : "another chip"); ps(" (variant "); hx(ev[7], 2); ps(" revision "); hx(ev[8], 2);
        ps("), "); ps(ev[9] == 0x06 ? "no firmware loaded (waits for the OS)" : ev[9] == 0x23 ? "firmware running" : "firmware state ?"); ps(", firmware revision "); hx(ev[10], 2);
        ps(" build "); dec(ev[11]); pc('-'); dec(ev[12]); pc('.'); dec(2000u + ev[13]); ps(" patch "); hx(ev[14], 2); nl();
        return ev[9];
    }
    return -1;
}
#else
static int bt_intel(USBIO *u, u8 ep) { (void)u; (void)ep; return -1; }
#endif
static void bt_version(USBIO *u, u8 nep, u32 vid) {
    u8 ep = 0, e[8], ev[64]; u32 st = 0;
    for (u8 i = 0; i < nep && i < 16; i++) if (!((USBEP)u->f[9])(u, i, e) && (e[3] & 3) == 3 && (e[2] & 0x80)) { ep = e[2]; break; }
    if (!ep || (vid == 0x8087 && bt_intel(u, ep) == 0x06)) return;       /* 1.7: the start-up loader is asked nothing else */
    u16 req[4] = {0x0020, 0, 0, 3}; u8 cmd[3] = {0x01, 0x10, 0x00};
    if (((USBCTL)u->f[0])(u, req, 1, 1000, cmd, 3, &st)) { ps("    Bluetooth: the controller did not take an HCI command"); nl(); return; }
    for (int t = 0; t < 4; t++) {
        UN n = sizeof(ev);
        memset(ev, 0, sizeof(ev));
        if (((USBINT)u->f[3])(u, ep, ev, &n, 1000, &st)) break;
        if (n >= 14 && ev[0] == 0x0E && ev[3] == 0x01 && ev[4] == 0x10 && !ev[5]) {
            u32 mf = ev[10] | (u32)ev[11] << 8;
            static const struct { u16 id; const char *n; } mk[] = {{2, "Intel"}, {10, "CSR"}, {13, "Texas Instruments"}, {15, "Broadcom"},
                {29, "Qualcomm"}, {48, "ST"}, {69, "Atheros"}, {70, "MediaTek"}, {76, "Apple"}, {93, "Realtek"}, {305, "Cypress"}, {0, 0}};
            const char *nm = "maker";
            for (int k = 0; mk[k].n; k++) if (mk[k].id == mf) nm = mk[k].n;
            ps("    Bluetooth: HCI version "); dec(ev[6]); ps(" revision "); hx(ev[7] | (u32)ev[8] << 8, 4); ps(", LMP version "); dec(ev[9]);
            ps(" subversion "); hx(ev[12] | (u32)ev[13] << 8, 4); ps(", "); ps(nm); ps(" ("); dec(mf); pc(')'); nl();
            chip("Bluetooth controller: "); chip(nm); chip(", HCI version "); chipdec(ev[6]); chip(" revision "); chiphx(ev[7] | (u32)ev[8] << 8, 4);
            chip(", LMP subversion "); chiphx(ev[12] | (u32)ev[13] << 8, 4); chip("\r\n");
            return;
        }
    }
    ps("    Bluetooth: no answer to Read Local Version"); nl();
}
static void usb_to(const char *fname) {
    EFI_HANDLE *h = 0; UN n = located(&gUsbIo, &h);
    int late = fname[3] == '-';
    ps("USB devices the firmware enumerated (one handle per interface; the configuration descriptor is listed once per\r\n"
       "device, at its interface 0)\r\n\r\n");
    for (UN k = 0; k < n && k < 64; k++) {
        USBIO *u = proto(h[k], &gUsbIo);
        u8 dd[20], cd[12], id[12];
        if (!u || ((USBDESC)u->f[6])(u, dd)) continue;
        memset(cd, 0, sizeof(cd)); memset(id, 0, sizeof(id));
        ((USBDESC)u->f[7])(u, cd); ((USBDESC)u->f[8])(u, id);
        u32 vid = dd[8] | (u32)dd[9] << 8, pid = dd[10] | (u32)dd[11] << 8; int quiet = vid == 0x04F3;      /* 1.7: ELAN touchscreen, nothing is sent to it */
        u16 *lt = 0, ln = 0, lang = 0x0409;
        if (!quiet && !((USBLANG)u->f[11])(u, &lt, &ln) && lt && ln >= 2) lang = lt[0];
        dpath(h[k]); nl();
        ps("  device "); hx(vid, 4); pc(':'); hx(pid, 4); ps(" class "); hx(dd[4], 2); pc('/'); hx(dd[5], 2); pc('/'); hx(dd[6], 2);
        ps(" usb "); hx(dd[3], 2); pc('.'); hx(dd[2], 2); ps(" release "); hx(dd[12] | (u32)dd[13] << 8, 4);
        ps(" | interface "); dec(id[2]); ps(" class "); hx(id[5], 2); pc('/'); hx(id[6], 2); pc('/'); hx(id[7], 2); ps(" endpoints "); dec(id[4]);
        int c = !late && id[2] == 0;
        if (c) { chip("USB "); chiphx(vid, 4); chip(":"); chiphx(pid, 4); chip(" "); }
        if (quiet) ps(" (touchscreen: not asked anything)");
        else { usbstr(u, lang, dd[14], c); usbstr(u, lang, dd[15], c); usbstr(u, lang, id[8], 0); }
        if (c) { chip("(class "); chiphx(id[5], 2); chip(", release "); chiphx(dd[12] | (u32)dd[13] << 8, 4); chip(")\r\n"); }
        nl();
        u32 tl = cd[2] | (u32)cd[3] << 8;
        if (!quiet && tl >= 9 && tl <= 4096 && usb_get(u, 0x80, 0x0200, 0, big, (u16)tl)) {
            if (id[2] == 0) { ps("  configuration descriptor ("); dec(tl); ps(" bytes):"); nl(); hexrows(big, tl, 0); }
            if (id[5] == 3) {                              /* HID: the report descriptor's length is in the HID descriptor */
                for (u32 p = 0, cur = 0xFF; p + 2 <= tl && big[p] >= 2; p += big[p]) {
                    if (big[p + 1] == 4 && p + 4 <= tl) cur = big[p + 2] == id[2] && big[p + 3] == id[3];
                    if (big[p + 1] == 0x21 && cur == 1 && p + 9 <= tl) {
                        u32 rl = big[p + 7] | (u32)big[p + 8] << 8;
                        static u8 rd[4096];
                        if (rl && rl <= sizeof(rd) && usb_get(u, 0x81, 0x2200, id[2], rd, (u16)rl)) { ps("  HID report descriptor ("); dec(rl); ps(" bytes):"); nl(); hexrows(rd, rl, 0); }
                        break;
                    }
                }
            }
        }
        if (id[5] == 0xE0 && id[6] == 1 && id[7] == 1 && !late) bt_version(u, id[4], vid);
        nl();
    }
    if (!n) ps("None (no USB stack yet, or no USB device).\r\n");
    freepool(h);
    flush(fname);
    if (!late) { sum("USB: "); sumhx((u32)n, 2); sum(" interface(s) (usb.txt)\r\n"); }
}

/* ---- disks: the identify data the firmware's disk drivers keep (model, serial, firmware, capacity) ---- */
static const EFI_GUID gDiskInfo = {0xD432A67F, 0x14DC, 0x484B, {0xB3, 0xBB, 0x3F, 0x02, 0x91, 0x84, 0x93, 0x27}};
static const EFI_GUID gDiIde = {0x5E948FE3, 0x26D3, 0x42B5, {0xAF, 0x17, 0x61, 0x02, 0x87, 0x18, 0x8D, 0xEC}};
static const EFI_GUID gDiAhci = {0x9e498932, 0x4abc, 0x45af, {0xa3, 0x4d, 0x02, 0x47, 0x78, 0x7b, 0xe7, 0xc6}};
static const EFI_GUID gDiNvme = {0x3ab14680, 0x5d3f, 0x4a4d, {0xbc, 0xdc, 0xcc, 0x38, 0x00, 0x18, 0xc7, 0xf7}};
static const EFI_GUID gDiUsb = {0xCB871572, 0xC11A, 0x47B5, {0xB4, 0x92, 0x67, 0x5E, 0xAF, 0xA7, 0x77, 0x27}};
typedef struct { EFI_GUID If; void *Inquiry, *Identify, *Sense, *Which; } DISKINFO;
typedef EFI_STATUS (EFIAPI *DIFN)(DISKINFO *, void *, u32 *);
static void atastr(const u8 *id, u32 w0, u32 nw, int tochip) {
    u8 t[64]; u32 k = 0;
    for (u32 i = w0 * 2; i < (w0 + nw) * 2 && k + 1 < sizeof(t); i += 2) { t[k++] = id[i + 1]; t[k++] = id[i]; }
    u32 s = 0; while (s < k && t[s] == ' ') s++;
    strz(t + s, k - s);
    if (tochip) chipstr(t + s, k - s);
}
static int nvisctrl(const u8 *p); static void nvpriv(u8 *p, int ns); static void nvns(const u8 *p);      /* 1.7, ld17s.inc */
static void disks_to(const char *fname, const char *pre) {
    EFI_HANDLE *h = 0; UN n = located(&gDiskInfo, &h);
    int nd = 0;
    ps("Disks (DiskInfo protocol: the identify data the firmware's ATA / AHCI / NVMe drivers read)\r\n\r\n");
    for (UN k = 0; k < n && k < 16; k++) {
        DISKINFO *di = proto(h[k], &gDiskInfo);
        if (!di) continue;
        int ata = eq(&di->If, &gDiIde, 16) || eq(&di->If, &gDiAhci, 16), nvme = eq(&di->If, &gDiNvme, 16);
        dpath(h[k]); nl();
        ps(ata ? (eq(&di->If, &gDiIde, 16) ? "  IDE" : "  AHCI") : nvme ? "  NVMe" : eq(&di->If, &gDiUsb, 16) ? "  USB" : "  other");
        u32 sz = 4096;
        memset(big, 0, 4096);
        if (!((DIFN)di->Identify)(di, big, &sz) && sz >= 512) {
            char nm[40]; int o = 0;
            for (const char *s = pre; *s; s++) nm[o++] = *s;
            for (const char *s = "disk-"; *s; s++) nm[o++] = *s;
            nm[o++] = (char)('1' + nd); for (const char *s = "-identify.bin"; *s; s++) nm[o++] = *s; nm[o] = 0;
            int nc = nvme && sz >= 4096 && nvisctrl(big);
            if (nc) privadd((const char *)big + 4, 20);                        /* 1.7: the serial number, to blank it elsewhere too */
            if (ata && sz >= 40) { char t[20]; for (int i = 0; i < 20; i++) t[i] = (char)big[20 + (i ^ 1)]; privadd(t, 20); }
            if (nvme) { if (sz >= 4096) nvpriv(big, !nc); else memset(big, 0, sz); }
            if (ata) { memset(big + 20, 0, 20); memset(big + 216, 0, 8); }      /* 1.7: no serial number, no world wide name (the checksum in word 255 no longer fits) */
            fwrite_all(nm, big, sz); nd++;
            int c = !*pre;
            if (c) chip(nvme ? "Disk (NVMe): " : "Disk: ");
            if (ata) {
                const u16 *w = (const u16 *)big;
                u64 lba = w[83] & 0x400 ? (u64)w[100] | (u64)w[101] << 16 | (u64)w[102] << 32 | (u64)w[103] << 48 : (u64)w[60] | (u64)w[61] << 16;
                ps(" model "); atastr(big, 27, 20, c); if (c) chip(", firmware "); ps(", firmware "); atastr(big, 23, 4, c);
                ps(", "); dec((u32)(lba / 2048 / 1024)); ps(" GB");
                if (w[217] == 1) ps(", solid state"); else if (w[217] > 0x400 && w[217] < 0xFFFF) { ps(", "); dec(w[217]); ps(" rpm"); }
                if (w[76] && w[76] != 0xFFFF) { ps(", SATA"); if (w[76] & 8) ps(" 6"); else if (w[76] & 4) ps(" 3"); else if (w[76] & 2) ps(" 1.5"); ps(" Gb/s capable"); }
            } else if (nvme && sz >= 4096 && !nc) {
                ps(" (namespace data; model and firmware: nvme.txt)\r\n"); nvns(big); if (c) chip("see nvme.txt");
            } else if (nc) {
                ps(" model "); strz(big + 24, 40); if (c) { chipstr(big + 24, 40); chip(", firmware "); chipstr(big + 64, 8); }
                ps(", firmware "); strz(big + 64, 8);
            }
            if (c) chip("\r\n");
            ps(", "); ps(nm);
        }
        u32 isz = 96;
        memset(big, 0, 96);
        if (!((DIFN)di->Inquiry)(di, big, &isz) && isz >= 36 && !ata) { ps(" | inquiry: "); strz(big + 8, 8); pc(' '); strz(big + 16, 16); pc(' '); strz(big + 32, 4); }
        nl(); nl();
    }
    if (!n) ps("None (no DiskInfo protocol: under OpenDuet the BIOS's own disk access is used, or the drivers are not connected yet).\r\n");
    freepool(h);
    flush(fname);
    if (!*pre) { sum("Disks: "); sumhx((u32)n, 2); sum(" DiskInfo handle(s) (disks.txt)\r\n"); }
}

/* ---- TPM: the TIS / CRB registers at FED40000, locality 0, byte reads. Never the data FIFO (24h) or the CRB data
   buffer (80h): reading those takes data out. ---- */
typedef struct { u8 Size, Sv[2], Pv[2]; u32 Hash, Logs; u8 Present; u16 MaxC, MaxR; u32 Man, Banks, Active; } T2CAP;
typedef struct TCG2 { EFI_STATUS (EFIAPI *cap)(struct TCG2 *, T2CAP *); void *log, *hash, *submit; EFI_STATUS (EFIAPI *banks)(struct TCG2 *, u32 *); } TCG2;
typedef struct { u8 Size, Sv[4], Pv[4], Hash, Present, Off; } T1CAP;
typedef struct TCG1 { EFI_STATUS (EFIAPI *status)(struct TCG1 *, T1CAP *, u32 *, u64 *, u64 *); } TCG1;
_Static_assert(sizeof(T2CAP) == 36 && __builtin_offsetof(T2CAP, Man) == 24 && sizeof(T1CAP) == 12, "TCG");
static const EFI_GUID gTcg2 = {0x607f766c, 0x7455, 0x42be, {0x93, 0x0b, 0xe4, 0xd7, 0x6d, 0xb2, 0x72, 0x0f}};
static const EFI_GUID gTcg1 = {0xf541796d, 0xa62e, 0x4954, {0xa7, 0x75, 0x95, 0x84, 0xf6, 0x1b, 0x9c, 0xdd}};
static int tcg(void) {                              /* 1.7: what the firmware's own TPM drivers say; the event log is not asked for */
    EFI_HANDLE *h = 0; int any = 0;
    if (located(&gTcg2, &h)) {
        TCG2 *t = proto(h[0], &gTcg2); T2CAP c; u32 bk = 0; memset(&c, 0, sizeof(c)); c.Size = sizeof(c);
        if (t && !t->cap(t, &c)) {
            any = 1; ps("Firmware's TPM 2.0 protocol "); dec(c.Pv[0]); pc('.'); dec(c.Pv[1]); ps(c.Present ? ": TPM present, maker " : ": NO TPM present");
            if (c.Present) { for (int i = 3; i >= 0; i--) { u8 m = (u8)(c.Man >> (8 * i)); if (m >= 0x20 && m < 0x7F) pc((char)m); } ps(", hash kinds "); hx(c.Hash, 2); if ((c.Sv[0] > 1 || (c.Sv[0] == 1 && c.Sv[1])) && !t->banks(t, &bk)) {      /* 1.7: this call came with version 1.1 */
                ps(", PCR banks in use "); hx(bk, 2); } ps(" (1 SHA1, 2 SHA256, 4 SHA384, 8 SHA512)"); }
            nl();
        }
    }
    freepool(h); h = 0;
    if (located(&gTcg1, &h)) {
        TCG1 *t = proto(h[0], &gTcg1); T1CAP c; u32 fl = 0; u64 a = 0, b = 0; memset(&c, 0, sizeof(c)); c.Size = sizeof(c);
        if (t && !t->status(t, &c, &fl, &a, &b)) { any = 1; ps("Firmware's TPM 1.2 protocol: "); ps(!c.Present ? "NO TPM present" : c.Off ? "TPM present but deactivated" : "TPM present and active"); nl(); }
    }
    freepool(h);
    return any;
}
#ifndef MOCK_MMIO
static u8 rr8(u64 a) { return mr8(a); }
#else
u8 rr8(u64 a);
#endif
/* a FIFO TPM's registers are read byte by byte and never past their own size (TCG PTP: no access larger than the register) */
static u32 tpr(u32 o, u32 n) { u32 v = 0; for (u32 i = 0; i < n; i++) v |= (u32)rr8(0xFED40000ULL + o + i) << (8 * i); return v; }
static void tpm(void) {
    const u8 *tb = 0; int p;
    for (int i = 0; i < gNTab; i++) if (eq(gTab[i], "TPM2", 4) || eq(gTab[i], "TCPA", 4)) tb = gTab[i];
    u8 acc = rr8(0xFED40000ULL);
    p = tcg();
    if (acc == 0xFF && !tb) { ps("No TPM2 / TCPA table, FED40000 reads FF.\r\n"); if (p) flush("tpm.txt"); len = 0; sum(p ? "TPM: off (tpm.txt)\r\n" : "TPM: none (no TPM2 / TCPA table, FED40000 reads FF)\r\n"); return; }
    if (tb && eq(tb, "TPM2", 4) && tlen(tb) >= 52) { u32 sm = *(const u32 *)(tb + 48); ps("TPM2 table: start method "); dec(sm); ps(sm == 6 ? " (FIFO)" : sm == 7 ? " (CRB)" : sm == 2 || sm == 8 ? " (CRB, started through ACPI)" : ""); ps(", control area "); hx64(*(const u64 *)(tb + 40)); nl(); }
    /* INTF_ID says which map is there: 0 FIFO (TPM 2.0), 1 CRB, F the older TIS map. CRB has no F00h / F04h: its ids are in INTF_ID */
    static const u16 of[] = {0x00, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x30, 0xF00, 0xF04}, sz[] = {1, 4, 1, 4, 4, 4, 4, 4, 1}, oc[] = {0x00, 0x0C, 0x30, 0x34, 0x40, 0x44};
    static const char *const nf[] = {"access", "interrupt enable", "interrupt vector", "interrupt status", "interface capability", "status", "interface id", "vendor and device id", "revision"};
    static const char *const nc[] = {"locality state", "locality status", "interface id", "vendor and device id", "control request", "control status"};
    u32 iid = tpr(0x30, 4), it = iid == 0xFFFFFFFFu ? 15 : iid & 15, id, rev, v = 0; int crb = it == 1;
    ps("TPM registers at FED40000 (locality 0)\r\n\r\n");
    for (u32 i = 0; i < (crb ? 6u : 9u); i++) { u32 o = crb ? oc[i] : of[i]; v = crb ? rr(0xFED40000ULL + o) : tpr(o, sz[i]); hx(o, 3); ps(": "); hx(v, crb ? 8 : 2 * sz[i]); pc(' '); ps(crb ? nc[i] : nf[i]); nl(); }
    if (crb) { id = rr(0xFED40034ULL); rev = iid >> 24; ps(v & 1 ? "The TPM reports a FATAL ERROR.\r\n" : v & 2 ? "Idle.\r\n" : "Awake.\r\n"); }      /* v = 44h */
    else { id = tpr(0xF00, 4); rev = v; }
    static const struct { u16 id; const char *n; } vn[] = {{0x15D1, "Infineon"}, {0x1050, "Nuvoton / Winbond"}, {0x104A, "STMicro"},
        {0x1114, "Atmel"}, {0x14E4, "Broadcom"}, {0x8086, "Intel PTT (firmware TPM)"}, {0x1022, "AMD fTPM"}, {0x1AE0, "Google"}, {0x19FA, "Nationz"}, {0, 0}};
    const char *vname = "unknown maker";
    for (int k = 0; vn[k].n; k++) if (vn[k].id == (id & 0xffff)) vname = vn[k].n;
    flush("tpm.txt");
    if (id == 0xFFFFFFFFu || !id) { sum(tb ? "TPM: table present but no TPM answers at" : "TPM: no TPM answers at"); sum(" FED40000 (disabled, or another interface)\r\n"); return; }
    sum("TPM: "); sum(vname); sum(" (tpm.txt)\r\n");
    chip("TPM: "); chip(vname); chip(", device "); chiphx(id >> 16, 4); chip(" revision "); chiphx(rev, 2);
    chip(it == 15 ? ", TIS 1.2 interface" : crb ? ", CRB interface (TPM 2.0)" : it == 0 ? ", FIFO interface (TPM 2.0)" : ", interface ?");
    chip("\r\n");
}

/* ---- PS/2: the keyboard's id and scan code set, and what the touchpad / pointing stick is (Synaptics, ALPS,
   Elantech, TrackPoint) with the queries every OS driver uses. At TPL 31 so the firmware's PS/2 drivers do not take
   the answers as input. The pointer's resolution, rate, scaling and on / off state are read first and put back; the
   aux port is switched on only if it was off, and off again after. No multiplexer (MUX) command is sent here: ps2mux()
   does that, from the picker only. ---- */
static int kbd_cmd(u8 c, u8 *r, int nr) {
    u8 a;
    if (!kbc_free()) return -1;
    outb(0x60, c);
    if (!kbc_get(50, &a, 0) || a != 0xFA) return -1;
    int k = 0;
    while (k < nr && kbc_get(50, &r[k], 0)) k++;
    return k;
}
/* 1.7: the touchpad of a 2015 and later Dell is an I2C device that macOS / Windows switched over; nothing is sent to its PS/2 side */
static int padquiet(void) { return gDell && pch100(); }
static int aux_byte(u8 c) {
    for (int t = 0; t < 2; t++) {
        u8 a;
        if (!kbc_free()) return 0;
        outb(0x64, 0xD4);
        if (!kbc_free()) return 0;
        outb(0x60, c);
        if (!kbc_get(50, &a, 1)) return 0;
        if (a == 0xFA) return 1;
        if (a != 0xFE) return 0;
    }
    return 0;
}
static int aux_cmd(u8 c, u8 *r, int nr) {
    if (!aux_byte(c)) return -1;
    int k = 0;
    while (k < nr && kbc_get(50, &r[k], 1)) k++;
    return k;
}
static int aux_status(u8 *r) {                      /* E9; a moving pad can put its own bytes in front of the first answer */
    for (int t = 0; t < 4; t++) { kbc_drain(); if (aux_cmd(0xE9, r, 3) == 3) return 1; gStall(5000); }
    return 0;
}
static int syn_query(u8 q, u8 *r) {
    if (!aux_byte(0xE6)) return 0;
    for (int s = 6; s >= 0; s -= 2) if (!aux_byte(0xE8) || !aux_byte((u8)((q >> s) & 3))) return 0;
    return aux_cmd(0xE9, r, 3) == 3;
}
static int rep3(u8 c, u8 *r) { for (int i = 0; i < 3; i++) if (!aux_byte(c)) return 0; return aux_cmd(0xE9, r, 3) == 3; }
static void three(const u8 *r) { hx(r[0], 2); pc(' '); hx(r[1], 2); pc(' '); hx(r[2], 2); }
static void ps2(void) {
    u8 st = inb(0x64), cb = 0, r[8], s[3];
    int n, auxon = 0;
    ps("PS/2 devices on the 8042 (identify commands only; the pointer's settings are put back afterwards)\r\n\r\n");
    if (st == 0xFF) { ps("No 8042: status port 64 reads FF.\r\n"); flush("ps2.txt"); sum("PS/2: no 8042\r\n"); return; }
    UN tpl = tplup();
    kbc_drain();
    if (!kbc_free()) { tpldown(tpl); ps("The 8042 never became ready for a command.\r\n"); flush("ps2.txt"); sum("PS/2: 8042 busy, skipped\r\n"); return; }
    if (!kbc_cmdbyte(&cb)) { tpldown(tpl); ps("No steady answer to command 20h.\r\n"); flush("ps2.txt"); sum("PS/2: 8042 did not answer\r\n"); return; }
    ps("command byte "); hx(cb, 2); ps(cb & 0x40 ? " (translation on: keyboard answers below are translated)" : ""); nl();
    n = kbd_cmd(0xF2, r, 2);
    ps("keyboard: identify (F2) -> ");
    if (n < 0) ps("no acknowledge"); else { for (int i = 0; i < n; i++) { hx(r[i], 2); pc(' '); } if (!n) ps("(no id bytes: an old AT keyboard)"); }
    nl();
    if (kbd_cmd(0xF0, r, 0) == 0 && (n = kbd_cmd(0x00, r, 1)) == 1) { ps("keyboard: scan code set (F0 00) -> "); hx(r[0], 2); nl(); }
    if (padquiet()) {
        ps("aux port: the touchpad of this laptop is an I2C device (see input.txt); nothing was sent to its PS/2 side"); nl();
        chip("Touchpad: I2C, nothing was sent to its PS/2 side\r\n"); goto out;
    }
    if (cb & 0x20) { if (kbc_free()) { outb(0x64, 0xA8); auxon = 1; gStall(2000); } }
    n = aux_status(s) ? 3 : 0;
    if (n != 3) {
        ps("aux port: no pointing device answered the status request (E9)"); nl();
        chip("PS/2: keyboard on the 8042, no PS/2 pointing device\r\n");
    } else {
        ps("pointer status (E9): "); three(s); ps(" (mode "); hx(s[0], 2); ps(", resolution "); dec(s[1]); ps(", rate "); dec(s[2]); pc(')'); nl();
        aux_cmd(0xF5, r, 0);
        if (aux_cmd(0xF2, r, 1) == 1) { ps("pointer id (F2): "); hx(r[0], 2); nl(); }
        u8 q0[3] = {0, 0, 0}, e6[3] = {0, 0, 0}, e7[3] = {0, 0, 0};
        int syn = syn_query(0x00, q0) && q0[1] == 0x47;
        ps("Synaptics identify (query 00): "); three(q0); nl();
        if (syn) {
            static const u8 qs[] = {0x01, 0x02, 0x03, 0x08,          /* 1.7: 06 and 07 are its serial number */
                0x09, 0x0C, 0x0D, 0x0F};
            u8 cap[3] = {0, 0, 0}, mid[3] = {0, 0, 0};
            for (u32 i = 0; i < sizeof(qs); i++) {
                if (!syn_query(qs[i], r)) continue;
                ps("  query "); hx(qs[i], 2); ps(": "); three(r); nl();
                if (qs[i] == 0x02) memcpy(cap, r, 3);
                if (qs[i] == 0x03) memcpy(mid, r, 3);
            }
            ps("  = Synaptics TouchPad firmware "); dec(q0[2] & 15); pc('.'); dec(q0[0]); ps(", model id "); three(mid);
            if (cap[0] & 0x80) { ps(", capabilities "); three(cap); if (cap[2] & 0x80) ps(" (pass-through port for a guest device)"); }
            nl();
            chip("Touchpad: Synaptics, firmware "); chipdec(q0[2] & 15); chip("."); chipdec(q0[0]); chip(", model id "); chiphx(mid[0], 2); chiphx(mid[1], 2); chiphx(mid[2], 2);
            chip((cap[0] & 0x80) && (cap[2] & 0x80) ? ", has a pass-through (guest) port\r\n" : "\r\n");
        }
        if (rep3(0xE6, e6)) { ps("E6 report (three E6 then E9): "); three(e6); nl(); }
        if (rep3(0xE7, e7)) { ps("E7 report (three E7 then E9): "); three(e7); nl(); }
        if (!syn && e6[0] == 0x3C && e6[1] == 0x03) {
            u8 fw[3] = {0, 0, 0};
            syn_query(0x01, fw);
            ps("  = Elantech touchpad, firmware "); three(fw); nl();
            chip("Touchpad: Elantech, firmware "); chiphx(fw[0], 2); chiphx(fw[1], 2); chiphx(fw[2], 2); chip("\r\n");
        } else if (!syn && e7[0] == 0x73 && (e7[1] == 0x02 || e7[1] == 0x03)) {
            ps("  = ALPS touchpad (E7 signature "); three(e7); ps(", E6 "); three(e6); pc(')'); nl();
            chip("Touchpad: ALPS, E7 report "); chiphx(e7[0], 2); chiphx(e7[1], 2); chiphx(e7[2], 2); chip("\r\n");
        } else if (!syn) {
            chip("PS/2 pointer: id "); chiphx(r[0], 2); chip(", not Synaptics / ALPS / Elantech (E6 "); chiphx(e6[0], 2); chiphx(e6[1], 2); chiphx(e6[2], 2);
            chip(", E7 "); chiphx(e7[0], 2); chiphx(e7[1], 2); chiphx(e7[2], 2); chip(")\r\n");
        }
        if (aux_cmd(0xE1, r, 2) == 2 && r[0] == 0x01) {
            ps("TrackPoint (E1): "); hx(r[0], 2); pc(' '); hx(r[1], 2); ps(" = IBM / Lenovo TrackPoint, version "); hx(r[1], 2); nl();
            chip("Pointing stick: TrackPoint, version "); chiphx(r[1], 2); chip("\r\n");
        }
        /* put the pointer back: resolution, rate, scaling, remote / stream, on if it was on */
        aux_byte(0xE8); aux_byte((u8)(s[1] & 3));
        aux_byte(0xF3); aux_byte(s[2] ? s[2] : 100);
        aux_byte(s[0] & 0x10 ? 0xE7 : 0xE6);
        aux_byte(s[0] & 0x40 ? 0xF0 : 0xEA);
        if (s[0] & 0x20) aux_byte(0xF4);
        ps("pointer settings put back"); nl();
    }
out:
    if (auxon && kbc_free()) outb(0x64, 0xA7);
    kbc_drain();
    tpldown(tpl);
    flush("ps2.txt");
    sum("PS/2: keyboard and pointer identified (ps2.txt)\r\n");
}

/* ---- 1.5: the 8042's active PS/2 multiplexer (MUX) and a short listen for special keys (on the 5920G: the touch
   media pad under the arcade key). Only when started from the picker, because someone has to touch the keys. At
   TPL 16, so the firmware's PS/2 pollers (TPL 16 timer events) are held off while the screen can still be written.
   MUX: the loopback sequence F0 56 A4 (controller command D3) switches a MUX-capable controller to multiplexed mode and
   answers its version (Linux i8042_set_mux_mode); a plain 8042 just echoes the three bytes and nothing changes. Each
   of the four aux ports is then asked who is there (E9, F2, Synaptics queries 00 / 02 / 03), the same commands ps2()
   uses. Listen: 3 s hands off, then 8 s touching the keys. Bytes from the keyboard port, from each aux port (streaming
   is switched on only on the MUX ports that answered, and put back after) and the EC's event queries (84h), and EC
   RAM sampled 4 times a second, so the bytes that change only while the keys are touched stand out. Afterwards the
   legacy sequence F0 F6 A5, each pointer's settings and the command byte are put back, and the keyboard and pointer
   are asked once more that they still answer. media-keys.txt. ---- */
static u64 tsc(void) { u32 lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return (u64)hi << 32 | lo; }
static UN tplto(UN t) { return ((RAISETPL)gST->BS->f[0])(t); }
static int kbc_loop(u8 v, u8 *r) {                 /* D3: the byte comes back as if from the aux device */
    if (!kbc_free()) return 0;
    outb(0x64, 0xD3);
    if (!kbc_free()) return 0;
    outb(0x60, v);
    return kbc_get(50, r, 1);
}
static int mux_get(int p, int ms, u8 *v) {           /* 1 byte, 0 nothing, -1 MUX error (no device / timeout) */
    for (int i = 0; i < ms * 20; i++) {
        u8 s = inb(0x64);
        if (s & 1) {
            u8 x = inb(0x60);
            if (!(s & 0x20) || ((s >> 6) & 3) != p) continue;
            if (s & 4) return -1;
            *v = x; return 1;
        }
        gStall(50);
    }
    return 0;
}
static int mux_byte(int p, u8 c) {
    for (int t = 0; t < 2; t++) {
        u8 a;
        if (!kbc_free()) return 0;
        outb(0x64, (u8)(0x90 + p));
        if (!kbc_free()) return 0;
        outb(0x60, c);
        if (mux_get(p, 50, &a) != 1) return 0;
        if (a == 0xFA) return 1;
        if (a != 0xFE) return 0;
    }
    return 0;
}
static int mux_cmd(int p, u8 c, u8 *r, int nr) {
    if (!mux_byte(p, c)) return -1;
    int k = 0;
    while (k < nr && mux_get(p, 50, &r[k]) == 1) k++;
    return k;
}
static int mux_syn(int p, u8 q, u8 *r) {
    if (!mux_byte(p, 0xE6)) return 0;
    for (int s = 6; s >= 0; s -= 2) if (!mux_byte(p, 0xE8) || !mux_byte(p, (u8)((q >> s) & 3))) return 0;
    return mux_cmd(p, 0xE9, r, 3) == 3;
}
static void mux_restore(int p, const u8 *s) {       /* resolution, rate, scaling, remote / stream, on if it was on */
    mux_byte(p, 0xE8); mux_byte(p, (u8)(s[1] & 3));
    mux_byte(p, 0xF3); mux_byte(p, s[2] ? s[2] : 100);
    mux_byte(p, s[0] & 0x10 ? 0xE7 : 0xE6);
    mux_byte(p, s[0] & 0x40 ? 0xF0 : 0xEA);
    if (s[0] & 0x20) mux_byte(p, 0xF4);
}
static int ec_query(u8 *q) {                        /* 84h: the number of the pending EC event (_Qxx) */
    if (!ec_wait(2, 0)) return 0;
    outb(gEcC, 0x84);
    if (!ec_wait(1, 1)) return 0;
    *q = inb(gEcD);
    return 1;
}
#define NEV 6000
static struct { u32 ms; u8 src, v, x; } gEv[NEV];   /* src 0 keyboard, 1-4 MUX aux port 0-3, 5 aux (no MUX), 8 EC event,
                                                       9 control v asked for, 10 EC RAM byte v now x, 11 GPIO v now x */
/* 1.5.2: on an Acer the listen asks for one control at a time, so each code gets its name. Hold comes last: it locks
   the touch keys. Nothing is recorded outside this step. */
static const char gKeys[][64] = {
    "e key (Empowering Technology)", "Arcade key (below the e key)", "Play / Pause", "Stop", "Previous track", "Next track",
    "Record, or any other playback key", "Volume bar: slide a finger UP it", "Volume bar: slide a finger DOWN it",
    "Volume bar: tap the top, the middle, then the bottom", "Mute, or the symbol below the volume bar", "Wi-Fi button (press it twice, slowly)",
    "Bluetooth button (press it twice, slowly)", "Internet button (left side)", "E-mail button (left side)", "Backup or any other special button",
    "Fn + brightness up, then Fn + brightness down", "Fn + F7 (touchpad off and on: twice)",
    "Hold key, then one playback key", "Hold key again (unlocks)"};
#define NKEYS (sizeof(gKeys) / sizeof(gKeys[0]))
/* 1.7: Dell XPS 15 9550 / Precision 5510. Left out because they change a setting that stays: Fn + Esc (Fn lock), Fn + PrtScr (wireless) */
static const char gKeysX[][64] = {
#define FN " picture (with Fn if needed)"
    "F1, the mute" FN, "F2, the volume down" FN, "F3, the volume up" FN, "F4, the previous track" FN, "F5, the play / pause" FN, "F6, the next track" FN,
    "F8, the external screen" FN, "F9, the search" FN, "F10, the keyboard light" FN, "F11, the brightness down" FN, "F12, the brightness up" FN, "PrtScr, without Fn"};
static const char (*gK)[64] = gKeys; static u32 gNK = NKEYS;
static int xps9550(void) { u32 s = cfg(0, 0, 0, 0x2C); return s == 0x06E41028u || s == 0x06E51028u; }
static u32 gNEv, gEvLost, gThin, gPad, gOdd, gAuxMs; static int gEsc, gAbs; static u8 gPrev;
#define NLOW (NEV - 1000)                           /* pad, EC RAM and GPIO events stop here: keys always have room */
static int isacer(void) {                           /* the firmware's own SMBIOS maker, else the ACPI tables' OEM id */
    if (gMaker) return gMaker == 2;
    for (int i = 0; i < gNTab; i++) if (!eq(gTab[i], "FACS", 4) && (eq(gTab[i] + 10, "ACRSYS", 6) || eq(gTab[i] + 10, "ACER", 4))) return 1;
    return 0;
}
static void ev(u32 ms, u8 src, u8 v, u8 x) {
    if (gNEv >= (src >= 10 ? NLOW : NEV)) { gEvLost++; return; }
    gEv[gNEv].ms = ms; gEv[gNEv].src = src; gEv[gNEv].v = v; gEv[gNEv].x = x; gNEv++;
}
static int syn_mode(u8 m) {                         /* Synaptics mode byte: C1 = absolute, high rate, W (extra buttons) */
    if (!aux_byte(0xE6)) return 0;
    for (int s = 6; s >= 0; s -= 2) if (!aux_byte(0xE8) || !aux_byte((u8)((m >> s) & 3))) return 0;
    return aux_byte(0xF3) && aux_byte(0x14);
}
static int gHeard;                                  /* 1.7: how many of the keys asked for were heard */
static u64 gT0; static u32 gTpms8;                  /* TSC at the start, TSC ticks per ms / 256 */
static u32 now_ms(void) { return gTpms8 ? (u32)((tsc() - gT0) >> 8) / gTpms8 : 0; }
/* 1.5.4: pad bytes are collected into whole packets, port by port, and a packet is kept only when it says something new:
   a button changed, a finger came or went, or it moved about 1/25 of the pad. A slide or three taps then fit, and a
   resting palm takes nothing. 6 bytes in Synaptics absolute mode (plain 8042), 3 in relative mode (MUX, other pads). */
static struct { u8 b[6], n; u32 t, seen; int x, y, w, btn, fin, any; } gPk[5];
#define PADMAX 900                                  /* bytes per control, so one control cannot fill the list */
static int padput(u8 src, const u8 *b, u32 n, u32 ms) {
    if (gPad + n > PADMAX || gNEv + n > NLOW) { gThin += n; return 0; }
    for (u32 i = 0; i < n; i++) ev(ms, src, b[i], 0);
    gPad += n;
    return 1;
}
static void padodd(u8 src, const u8 *b, u32 n, u32 ms) {    /* out of step, or a packet of another kind: as it is, 240 bytes at most */
    if (gOdd + n > 240) { gThin += n; return; }
    if (padput(src, b, n, ms)) gOdd += n;
}
static int iabs(int v) { return v < 0 ? -v : v; }
static void padbyte(u8 src, u8 x, u32 ms) {
    int p = (src & 0x7F) - 1, abs6 = gAbs && src == 5; u8 *b = gPk[p].b, full = abs6 ? 6 : 3;
    gAuxMs = ms ? ms : 1;
    if (src & 0x80) { padodd((u8)(src & 0x7F), b, gPk[p].n, ms); gPk[p].n = 0; padodd(src, &x, 1, ms); return; }
    if (gPk[p].n && ms - gPk[p].t > 100) { padodd(src, b, gPk[p].n, ms); gPk[p].n = 0; }
    gPk[p].t = ms;
    b[gPk[p].n++] = x;
    while (gPk[p].n && (abs6 ? (b[0] & 0xC8) != 0x80 || (gPk[p].n > 3 && (b[3] & 0xC8) != 0xC0) : !(b[0] & 8))) {
        padodd(src, b, 1, ms);                       /* not the start of a packet: move on by one byte */
        gPk[p].n--;
        for (int i = 0; i < gPk[p].n; i++) b[i] = b[i + 1];
    }
    if (gPk[p].n < full) return;
    gPk[p].n = 0;
    int nx, ny, btn, fin = 1, w = 4, far;
    if (abs6) {
        w = (b[0] & 0x30) >> 2 | (b[0] & 4) >> 1 | (b[3] & 4) >> 2;
        if (w == 2 || w == 3) { padodd(src, b, 6, ms); return; }     /* second finger, or a stick / strip behind the pad */
        nx = (b[3] & 0x10) << 8 | (b[1] & 0x0F) << 8 | b[4];
        ny = (b[3] & 0x20) << 7 | (b[1] & 0xF0) << 4 | b[5];
        btn = (b[0] & 3) | (b[3] & 3) << 2;
        if ((b[0] ^ b[3]) & 2) btn |= (b[4] & 3) << 4 | (b[5] & 3) << 6;       /* extra buttons */
        fin = gPk[p].fin ? b[2] >= 15 : b[2] >= 30;
        if (w > 4) w = 4;                            /* finger width does not matter, two or three fingers do */
        if (!fin) w = 4;
        far = fin && (iabs(nx - gPk[p].x) >= 160 || iabs(ny - gPk[p].y) >= 160);
    } else {                                         /* relative: the way since the last packet kept */
        btn = b[0] & 7;
        nx = b[1] - (b[0] & 0x10 ? 256 : 0); ny = b[2] - (b[0] & 0x20 ? 256 : 0);
        gPk[p].x += nx; gPk[p].y += ny;
        far = iabs(gPk[p].x) + iabs(gPk[p].y) >= 24 || ms - gPk[p].seen > 300;
        nx = ny = 0;
    }
    gPk[p].seen = ms;
    if (gPk[p].any && !far && btn == gPk[p].btn && fin == gPk[p].fin && w == gPk[p].w) { gThin += full; return; }
    if (!padput(src, b, full, ms)) return;
    gPk[p].any = 1; gPk[p].btn = btn; gPk[p].fin = fin; gPk[p].w = w; gPk[p].x = nx; gPk[p].y = ny;
}
static void kpoll(int mux) {                        /* take every byte the 8042 holds */
    for (int i = 0; i < 16; i++) {
        u8 s = inb(0x64);
        if (!(s & 1)) return;
        u8 x = inb(0x60);
        if (s & 0x20) { padbyte((u8)((mux ? 1 + ((s >> 6) & 3) : 5) | (mux && (s & 4) ? 0x80 : 0)), x, now_ms()); continue; }   /* bit 2: MUX error */
        if (x == 0x01 && gPrev != 0xE0) gEsc = 1;
        gPrev = x;
        ev(now_ms(), 0, x, 0);
    }
}
static int ec_snap(u8 *t, int mux) {                /* 0: it stopped answering, 2: too slow to sample while keys are listened for (1.7.2, Aspire 8730G) */
    u32 a = now_ms();
    for (u32 i = 0; i < 256; i++) { if (!ec_read((u8)i, &t[i])) return 0; if (!(i & 15)) kpoll(mux); if (now_ms() - a > 2000) return 2; }
    return 1;
}
static void ps2mux(int picker) {
    static u8 e0[256], e1[256], seen[256][6], nseen[256], noise[256];
    u8 st = inb(0x64), cb = 0, ver = 0, lb[3] = {0, 0, 0}, r[8], ps3[4][3], id[4][3], cap[4][3], mid[4][3];
    int mux = 0, dev = 0, syn = 0, ecok = 0, ecram = 0, kb = 0, pt = 0, noaux = padquiet();
    u16 oD = gEcD, oC = gEcC;
    ps("PS/2 multiplexer (MUX) and special-key listen\r\n\r\n");
    if (!picker) { ps("Skipped: started as a driver, so no one is at the keys. Start LaptopDump from the picker for this.\r\n"); flush("media-keys.txt"); sum("Special keys: skipped (driver start)\r\n"); return; }
    if (st == 0xFF) { ps("No 8042: status port 64 reads FF.\r\n"); flush("media-keys.txt"); sum("Special keys: no 8042\r\n"); return; }
    gEcD = 0x62; gEcC = 0x66;
    ecok = !gDell && ec_declared() && inb(0x66) != 0xFF;       /* 1.7: a Dell's hands out key and dock events once */
    int guided = isacer();
    gK = gKeys; gNK = NKEYS;
    if (!guided && xps9550()) { gK = gKeysX; gNK = sizeof(gKeysX) / sizeof(gKeysX[0]); guided = 1; }
    if (guided) say(L"\r\n    Special keys: hands off the keyboard for 3 seconds. Then it names one control at a time: use each when\r\n"
                    L"    it is named. One that is not there is passed over after 9 seconds. Esc ends it.\r\n"
                    L"    Keep off the touchpad.\r\n    ");
    else say(L"\r\n    Special keys (Esc skips): hands off the keyboard and touchpad until it says \"now touch\", then touch each\r\n"
        L"    media key and special button a few times, one after another, until it says done (about 8 seconds).\r\n"
        L"    Not the touchpad itself.\r\n    ");
    for (int i = 0; i < 15; i++) {
        KEY k;
        if (gST->ConIn && !gST->ConIn->ReadKeyStroke(gST->ConIn, &k) && k.Scan == 0x17) {
            say(L"skipped.\r\n"); ps("Skipped with Esc.\r\n"); flush("media-keys.txt"); sum("Special keys: skipped with Esc\r\n"); gEcD = oD; gEcC = oC; return;
        }
        gStall(100000);
    }
    UN tpl = tplto(16);
    kbc_drain();
    if (!kbc_free()) { tpldown(tpl); ps("The 8042 never became ready for a command.\r\n"); flush("media-keys.txt"); sum("Special keys: 8042 busy, skipped\r\n"); gEcD = oD; gEcC = oC; return; }
    if (!kbc_cmdbyte(&cb)) { tpldown(tpl); ps("No steady answer to command 20h.\r\n"); flush("media-keys.txt"); sum("Special keys: 8042 did not answer\r\n"); gEcD = oD; gEcC = oC; return; }
    ps("command byte "); hx(cb, 2); nl();
    int l1 = !noaux && kbc_loop(0xF0, &lb[0]) && lb[0] == 0xF0;
    int l2 = l1 && kbc_loop(0x56, &lb[1]) && lb[1] == 0x56;
    int l3 = l2 && kbc_loop(0xA4, &lb[2]);
    ps("MUX check (loopback D3: F0 56 A4) -> "); three(lb);
    if (noaux) ps(": not asked, the touchpad is an I2C device");
    else if (!l1) ps(": the controller does not loop bytes back (command D3), so it has no MUX");
    else if (!l3) ps(": no answer to the third byte, taken as no MUX");
    else if (lb[2] == 0xA4) ps(": A4 came back unchanged, so this is a plain 8042 (no MUX)");
    else if (lb[2] == 0xAC) ps(": AC is what the BIOS's USB legacy emulation answers, taken as no MUX (Linux does the same)");
    else { mux = 1; ver = lb[2]; ps(": active multiplexer, version "); dec(ver >> 4); pc('.'); dec(ver & 15); }
    nl();
    if (mux) {
        for (int p = 0; p < 4; p++) { if (kbc_free()) outb(0x64, (u8)(0x90 + p)); if (kbc_free()) outb(0x64, 0xA8); }
        gStall(2000); kbc_drain();
        for (int p = 0; p < 4; p++) {
            ps("aux port "); dec((u32)p); ps(": ");
            if (mux_cmd(p, 0xE9, ps3[p], 3) != 3) { ps("nothing there"); nl(); continue; }
            dev |= 1 << p;
            mux_cmd(p, 0xF5, r, 0);
            u8 pid = 0xFF; if (mux_cmd(p, 0xF2, r, 1) == 1) pid = r[0];
            memset(id[p], 0, 3); memset(cap[p], 0, 3); memset(mid[p], 0, 3);
            int sy = mux_syn(p, 0x00, id[p]) && id[p][1] == 0x47;
            if (sy) { syn |= 1 << p; mux_syn(p, 0x02, cap[p]); mux_syn(p, 0x03, mid[p]); }
            ps("status (E9) "); three(ps3[p]); ps(", id (F2) "); hx(pid, 2);
            if (sy) { ps(", Synaptics firmware "); dec(id[p][2] & 15); pc('.'); dec(id[p][0]); ps(", capabilities "); three(cap[p]); ps(", model id "); three(mid[p]); }
            else { ps(", query 00 "); three(id[p]); ps(" (not Synaptics)"); }
            nl();
            chip("PS/2 MUX aux port "); chipdec((u32)p); chip(sy ? ": Synaptics, firmware " : ": PS/2 device, id ");
            if (sy) { chipdec(id[p][2] & 15); chip("."); chipdec(id[p][0]); chip(", model id "); chiphx(mid[p][0], 2); chiphx(mid[p][1], 2); chiphx(mid[p][2], 2); }
            else chiphx(pid, 2);
            chip("\r\n");
        }
        if (!dev) { ps("No aux port answered in multiplexed mode."); nl(); }
        if (syn & (syn - 1)) { ps("More than one Synaptics device: one is the touchpad, the other most likely a touch strip or media pad."); nl(); }
    }
    /* the listen */
    u64 a = tsc(); gStall(100000); gTpms8 = (u32)((tsc() - a) >> 8) / 100; if (!gTpms8) gTpms8 = 1;
    gT0 = tsc(); gNEv = 0; gEvLost = 0; gThin = 0; gPad = 0; gOdd = 0; gAuxMs = 0; gAbs = 0; gEsc = 0; gPrev = 0;
    memset(gPk, 0, sizeof(gPk));
    if (ecok) { ecram = ec_snap(e0, mux); if (!ecram) ecok = 0; }
    if (ecram == 1) { memcpy(e1, e0, 256); memset(noise, 0, 256); memset(nseen, 0, 256); }
    u32 touchat = 3000, endat = 11000, nexts = 250, eq = 0, ws = 0, wev = 0, w = 0;
    int touching = 0, done = 0;
    u16 gp = (cfg(0, 31, 0, 0) & 0xffff) == 0x8086 && cfg(0, 31, 0, 8) >> 16 == 0x0601 && !pch100() ? (u16)(cfg(0, 31, 0, 0x48) & 0xFFC0) : 0;
    u32 g0[2] = {0, 0}, gn[2] = {0, 0};
    if (gp) { g0[0] = inl((u16)(gp + 0x0C)); g0[1] = inl((u16)(gp + 0x38)); }
    u8 as[3] = {0, 0, 0}, aq[3] = {0, 0, 0}, m0[3] = {0, 0, 0}, m1[3];
    int asok = 0, asyn = 0, padend = 0;            /* settings read; may be in absolute mode; 1 mode confirmed, 2 reset, 3 neither */
    while (!done) {
        u32 t = now_ms(), last = 0;                /* EC RAM alone does not move on: it may be a live reading */
        for (u32 i = gNEv; i > wev && !last; i--) { u8 s = gEv[i - 1].src & 0x7F; if (s != 10 && (s < 1 || s > 5)) last = gEv[i - 1].ms; }
        /* 1.5.4: nor does the pad (a palm can rest on it); but while its bytes still come, the finger is not done yet */
        u32 quiet = last > gAuxMs ? last : gAuxMs;
        int next = 0;
        if (!touching && t >= touchat) { touching = next = 1; }
        else if (touching && !guided) done = t >= endat;
        else if (touching && ((last && t - ws >= 2500 && t - quiet >= 1200) || t - ws >= 9000)) {
            next = 1; w++;
            if (w >= gNK) done = 1;
        }
        if (next) {                                  /* the prompt first, while no device streams: at TPL 4 the
                                                        firmware's keyboard poller would take bytes as key presses */
            kpoll(mux); tpldown(tpl);
            if (!guided) say(L"now touch the keys ... ");
            else {
                if (w && last) gHeard++;
                if (w) saya(last ? "heard" : gNEv > wev ? "noted" : "nothing");
                if (!done) { char n[8] = "\r\n    "; saya(n); saya(gK[w]); saya(" ... "); }
                else saya("\r\n    ");
            }
            tpl = tplto(16);
            if (touching == 1) {
                touching = 2;
                if (mux) { for (int p = 0; p < 4; p++) if (dev >> p & 1) mux_byte(p, 0xF4); }
                else if (!noaux && (cb & 0x20) == 0 && (asok = aux_status(as))) {      /* a plain 8042: the pad's extra buttons need absolute mode */
                    aux_byte(0xF5);
                    if (syn_query(0x00, aq) && aq[1] == 0x47 && syn_query(0x01, m0)) { asyn = 1; gAbs = syn_mode(0xC1); }
                    aux_byte(0xF4);
                }
            }
            t = now_ms();
            if (!done) ev(t, 9, (u8)w, 0);
            ws = t; wev = gNEv; gPad = gOdd = 0;
            continue;
        }
        kpoll(mux);
        if (guided && touching && gEsc) done = 1;
        if (ecok && (inb(gEcC) & 0x20)) {            /* SCI_EVT: an event is waiting */
            u8 q = 0;
            if (ec_query(&q) && q) { ev(now_ms(), 8, q, 0); eq++; }
        }
        if (ecok && ecram == 1 && t >= nexts) {
            nexts = t + 250;
            static u8 cur[256];
            ecram = ec_snap(cur, mux);
            if (!ecram) ecok = 0;
            else if (ecram == 1) for (u32 i = 0; i < 256; i++) {
                if (cur[i] == e1[i]) continue;
                if (!touching) noise[i] = 1;
                else if (nseen[i] < 6) { int dup = 0; for (int k = 0; k < nseen[i]; k++) dup |= seen[i][k] == cur[i]; if (!dup) { seen[i][nseen[i]++] = cur[i]; if (!noise[i]) ev(now_ms(), 10, (u8)i, cur[i]); } }
                e1[i] = cur[i];
            }
        }
        if (gp) for (int b = 0; b < 2; b++) {        /* a radio button often sits on a chipset GPIO */
            u32 l = inl((u16)(gp + (b ? 0x38 : 0x0C))), d = (l ^ g0[b]) & ~gn[b];
            g0[b] = l;
            if (!touching) gn[b] |= d;
            else for (u32 i = 0; d && i < 32; i++) if (d >> i & 1) ev(now_ms(), 11, (u8)(b * 32 + i), l >> i & 1);
        }
        gStall(500);
    }
    if (mux) for (int p = 0; p < 4; p++) if (dev >> p & 1) mux_byte(p, 0xF5);
    kpoll(mux);
    if (!mux && asok) {      /* the pad back as it was: relative mode, resolution, rate, scaling, on / off */
        aux_byte(0xF5); kbc_drain();
        if (asyn) {                                  /* mode 00, checked against query 01 from before; else a pad reset */
            padend = 3;
            for (int i = 0; i < 3 && padend == 3; i++) { kbc_drain(); if (syn_mode(0x00) && syn_query(0x01, m1) && m0[0] == m1[0] && m0[1] == m1[1] && m0[2] == m1[2]) padend = 1; }
            for (int i = 0; i < 2 && padend == 3; i++) {
                u8 ra = 0, rb = 0xFF;
                kbc_drain();
                if (aux_byte(0xFF) && kbc_get(2000, &ra, 1) && ra == 0xAA && kbc_get(100, &rb, 1) && rb == 0) padend = 2;
            }
        }
        aux_byte(0xE8); aux_byte((u8)(as[1] & 3)); aux_byte(0xF3); aux_byte(as[2] ? as[2] : 100);
        aux_byte(as[0] & 0x10 ? 0xE7 : 0xE6); aux_byte(as[0] & 0x40 ? 0xF0 : 0xEA);
        if (as[0] & 0x20) aux_byte(0xF4);
    }
    /* put everything back */
    if (mux) for (int p = 0; p < 4; p++) if (dev >> p & 1) mux_restore(p, ps3[p]);
    u8 lg[3] = {0, 0, 0};
    if (l1) { kbc_loop(0xF0, &lg[0]); kbc_loop(0xF6, &lg[1]); kbc_loop(0xA5, &lg[2]); }
    if (kbc_free()) { outb(0x64, 0x60); if (kbc_free()) outb(0x60, cb); }
    gStall(2000); kbc_drain();
    u8 kid[2] = {0, 0}, pst[3] = {0, 0, 0};
    kb = kbd_cmd(0xF2, kid, 2) >= 0;
    pt = !noaux && aux_status(pst);
    kbc_drain();
    tpldown(tpl);
    { KEY k; for (int i = 0; i < 64 && gST->ConIn && !gST->ConIn->ReadKeyStroke(gST->ConIn, &k); i++) { } }   /* no key left over for the picker */
    say(L"done.\r\n");
    if (!kb) say(L"    The keyboard did not answer afterwards. If it stays dead, turn the laptop off and on again.\r\n");
    gEcD = oD; gEcC = oC;
    /* the report */
    ps("\r\nListen: hands off for the first 3 s, then "); ps(guided ? "one control at a time" : "8 s of keys"); ps(". Times in seconds from the start.\r\n");
    ps("EC event queries (84h) "); ps(ecram == 2 ? "on, EC RAM samples off: this EC is too slow for them" : ecok ? "and EC RAM samples on" : "off (no ACPI EC on 62/66, or it stopped answering)"); nl(); nl();
    u32 nk = 0, na = 0;
    for (u32 i = 0; i < gNEv; i++) {
        u32 ms = gEv[i].ms; u8 s = gEv[i].src & 0x7F;
        if (s == 9) { ps("---- "); dec(ms / 1000); pc('.'); dec(ms / 100 % 10); ps(" s: "); ps(guided ? gK[gEv[i].v] : "keys touched from here"); ps(" ----"); nl(); continue; }
        dec(ms / 1000); pc('.'); dec(ms / 100 % 10); dec(ms / 10 % 10); ps("  ");
        if (s == 0) { ps("keyboard     "); nk++; }
        else if (s == 8) ps("EC event   Q ");
        else if (s == 10) ps("EC RAM       ");
        else if (s == 11) { ps("GPIO "); dec(gEv[i].v); ps(" -> "); dec(gEv[i].x); nl(); continue; }
        else if (s == 5) { ps("aux          "); na++; }
        else { ps("MUX aux "); dec((u32)(s - 1)); ps("    "); na++; }
        hx(gEv[i].v, 2); if (gEv[i].src & 0x80) ps(" (MUX error)");
        if (s == 10) { ps(" -> "); hx(gEv[i].x, 2); }
        nl();
    }
    if (!gNEv) { ps("(nothing heard from any port)"); nl(); }
    if (gEvLost) { ps("("); dec(gEvLost); ps(" more events not kept: the list is full)"); nl(); }
    if (gThin) { ps("("); dec(gThin); ps(" pad bytes thinned out: only packets that say something new are kept)"); nl(); }
    if (ecok && ecram == 1) {
        nl(); ps("EC RAM bytes that changed only while the keys were touched (offset: value before, values seen):"); nl();
        u32 nb = 0;
        for (u32 i = 0; i < 256; i++) {
            if (noise[i] || !nseen[i]) continue;
            ps("  "); hx(i, 2); ps(": "); hx(e0[i], 2); for (int k = 0; k < nseen[i]; k++) { ps(" -> "); hx(seen[i][k], 2); } nl(); nb++;
        }
        if (!nb) { ps("  none"); nl(); }
        ps("EC RAM bytes that also change hands-off (live readings, not keys):"); for (u32 i = 0; i < 256; i++) if (noise[i]) { pc(' '); hx(i, 2); } nl();
    }
    nl(); ps("Afterwards: legacy sequence (F0 F6 A5) -> "); three(lg); ps(", command byte "); hx(cb, 2); ps(" written back; keyboard ");
    ps(kb ? "answers" : "DID NOT ANSWER"); ps(" (F2 "); hx(kid[0], 2); pc(' '); hx(kid[1], 2); ps("), pointer ");
    ps(pt ? "answers" : "no answer"); ps(" (E9 "); three(pst); pc(')'); nl();
    if (padend) { ps(padend == 1 ? "Touchpad: back in the mode it was in" : padend == 2 ? "Touchpad: reset to its normal mode" : "Touchpad: DID NOT CONFIRM its normal mode; turn the laptop off and on if the pointer jumps"); nl(); }
    if (!guided && nk > 2) gHeard = (int)nk;         /* more than the Enter that started this tool */
    flush("media-keys.txt");
    sum("Special keys: "); sum(mux ? "MUX " : "no MUX"); if (mux) { sumhx(ver, 2); }
    sum(", heard "); sumhx(nk, 4); sum(" keyboard / "); sumhx(na, 4); sum(" aux bytes, "); sumhx(eq, 2); sum(" EC events (media-keys.txt)\r\n");
    if (!mux) chip("PS/2 controller: no active multiplexer (MUX)\r\n");
    else { chip("PS/2 controller: active multiplexer (MUX) version "); chipdec(ver >> 4); chip("."); chipdec(ver & 15); chip("\r\n"); }
}

/* ---- SMBus (Intel ICH / PCH host controller): which addresses answer, and each memory module's SPD EEPROM. Only
   when the firmware left the host interface on and nobody holds its in-use semaphore; reads only (receive byte, and
   read byte data for the SPD), never quick write. Skipped: 08-0C (host / alert), 30-37 (SPD write protect / page
   select), 61 (default address), 69 (clock chips); 54-57 on IBM / Lenovo (their EEPROMs there). ---- */
static int smb_x(u16 base, u8 addr, u8 cmd, u8 prot, u8 *v) {
    for (int i = 0; i < 100 && (inb(base) & 1); i++) gStall(100);
    if (inb(base) & 1) return -1;
    outb(base, 0x9E);
    outb((u16)(base + 4), (u8)(addr << 1 | 1));
    outb((u16)(base + 3), cmd);
    outb((u16)(base + 2), (u8)(0x40 | prot));
    u8 s = 0;
    for (int i = 0; i < 500; i++) { s = inb(base); if (s & 0x1E) break; gStall(50); }
    if (!(s & 0x1E)) { outb((u16)(base + 2), 0x02); gStall(1000); outb((u16)(base + 2), 0); outb(base, 0x9E); return -1; }
    outb(base, (u8)(s & 0x9E));
    if (s & 0x1C) return 0;
    *v = inb((u16)(base + 5));
    return 1;
}
static int lenovo(void) {
    if (!gNTab) return 1;                           /* no ACPI tables seen (step 1 skipped): be careful */
    for (int i = 0; i < gNTab; i++) { const u8 *t = gTab[i]; if (!eq(t, "FACS", 4) && (eq(t + 10, "LENOVO", 6) || eq(t + 10, "IBM", 3))) return 1; }
    return 0;
}
static void smbus(void) {
    u32 x = 0xFFFFFFFFu;
    for (u32 i = 0; i < gNDev; i++) { u32 y = gDev[i]; if ((cfg(DB(y), 0) & 0xffff) == 0x8086 && (cfg(DB(y), 8) >> 8) == 0x0C0500) { x = y; break; } }
    ps("SMBus devices and memory SPD\r\n\r\n");
    if (x == 0xFFFFFFFFu) { ps("No Intel SMBus controller (class 0C05).\r\n"); flush("smbus.txt"); sum("SMBus: no Intel controller, skipped\r\n"); return; }
    u16 base = (u16)(cfg(DB(x), 0x20) & 0xFFE0); u8 hc = cfg8(DB(x), 0x40); u16 cmd = cfg16(DB(x), 4);
    bdf(x); ps(" I/O "); hx(base, 4); ps(" host config "); hx(hc, 2); nl();
    if (!base || !(cmd & 1) || !(hc & 1) || (hc & 4)) { ps("Host interface off (or in I2C mode): not touched.\r\n"); flush("smbus.txt"); sum("SMBus: host interface off, skipped\r\n"); return; }
    if (inb(base) & 0x40) { ps("In use by the firmware (INUSE semaphore set): not touched.\r\n"); flush("smbus.txt"); sum("SMBus: in use, skipped\r\n"); return; }
    int len6 = lenovo(), to = 0; u8 v, found[120]; int nf = 0;
    for (u32 a = 0x08; a <= 0x77 && to < 3; a++) {
        if (a <= 0x0C || (a >= 0x30 && a <= 0x37) || a == 0x61 || a == 0x69 || (len6 && a >= 0x54 && a <= 0x57)) continue;
        int r = a >= 0x50 && a <= 0x57 ? smb_x(base, (u8)a, 2, 0x08, &v) : smb_x(base, (u8)a, 0, 0x04, &v);
        if (r < 0) { to++; continue; }
        if (r) found[nf++] = (u8)a;
    }
    ps("answering:"); for (int i = 0; i < nf; i++) { pc(' '); hx(found[i], 2); } nl();
    if (to >= 3) { ps("(stopped after three timeouts)"); nl(); }
    nl();
    for (int i = 0; i < nf; i++) {
        u32 a = found[i];
        if (a >= 0x48 && a <= 0x4F) { hx(a, 2); ps(": temperature sensor range (LM75 family)"); nl(); }
        if (a >= 0x2C && a <= 0x2F) { hx(a, 2); ps(": fan / temperature controller range"); nl(); }
        if (a < 0x50 || a > 0x57) continue;
        static u8 spd[256]; int bad = 0;
        for (u32 o = 0; o < 256; o++) if (smb_x(base, (u8)a, (u8)o, 0x08, &spd[o]) != 1) { spd[o] = 0xFF; if (++bad > 8) break; }
        char nm[16] = "spd-00.bin"; hxto(nm + 4, a, 2);
        fwrite_all(nm, spd, 256);
        static const char *ty[] = {"?", "FPM", "EDO", "pipelined nibble", "SDRAM", "ROM", "DDR SGRAM", "DDR", "DDR2", "DDR2 FB", "DDR2 FB probe", "DDR3", "DDR4", "?", "DDR4E", "LPDDR3", "LPDDR4", "LPDDR4X", "DDR5"};
        const char *t = spd[2] < sizeof(ty) / sizeof(ty[0]) ? ty[spd[2]] : "?";
        hx(a, 2); ps(": memory SPD, "); ps(t); ps(", "); ps(nm);
        chip("Memory module at SMBus "); chiphx(a, 2); chip(": "); chip(t);
        if (spd[2] == 8) { ps(", part "); strz(spd + 73, 18); ps(", maker code "); hx(spd[64], 2); chip(", part "); chipstr(spd + 73, 18); }
        if (spd[2] == 11) { ps(", part "); strz(spd + 128, 18); ps(", maker "); hx(spd[117], 2); hx(spd[118], 2); chip(", part "); chipstr(spd + 128, 18); }
        if (spd[2] == 12) ps(" (the part number is on SPD page 1, not read)");
        chip("\r\n");
        nl();
    }
    outb(base, 0x40);                                      /* release the semaphore */
    flush("smbus.txt");
    sum("SMBus: "); sumhx((u32)nf, 2); sum(" address(es) answered (smbus.txt, spd-*.bin)\r\n");
}

/* ---- Super I/O / EC configuration chips on 2E/2F and 4E/4F: chip id and global registers 20-2F, only where the
   LPC bridge decodes the port. Enter-config sequences of ITE (87 01 55 55/AA), Winbond / Nuvoton / Fintek (87 87)
   and SMSC / Microchip (55); each followed by its exit. ---- */
static u8 sio(u16 p, u8 r) { outb(p, r); return inb((u16)(p + 1)); }
static int sio_ok(u16 p) {
    u8 a = sio(p, 0x20), b = sio(p, 0x21);
    return !(a == 0xFF && b == 0xFF) && !(a == 0 && b == 0) && !(a == 0x20 && b == 0x21);
}
static void sio_regs(u16 p) { ps("  registers 20-2F:"); for (u8 r = 0x20; r < 0x30; r++) { pc(' '); hx(sio(p, r), 2); } nl(); }
static void superio(void) {
    u32 lid = cfg(0, 31, 0, 0);
    ps("Super I/O and EC configuration ports\r\n\r\n");
    if ((lid & 0xffff) != 0x8086 || (cfg(0, 31, 0, 8) >> 16) != 0x0601) { ps("00:1f.0 is not an Intel LPC bridge: not probed.\r\n"); flush("superio.txt"); sum("Super I/O: not an Intel LPC bridge, skipped\r\n"); return; }
    u16 en = (u16)(cfg(0, 31, 0, 0x80) >> 16);
    int nf = 0;
    for (int pi = 0; pi < 2; pi++) {
        u16 p = pi ? 0x4E : 0x2E;
        hx(p, 2); pc('/'); hx(p + 1, 2); ps(": ");
        if (!(en & (pi ? 0x2000 : 0x1000))) { ps("not decoded by the LPC bridge, not touched"); nl(); continue; }
        if (inb(p) == 0xFF && inb((u16)(p + 1)) == 0xFF) { ps("reads FF, nothing there"); nl(); continue; }
        UN tpl = tplup();
        const char *kind = 0; u32 id = 0;
        /* 1.7: SMSC first, its key 55 is part of ITE's sequence. A controller that answers without any key (Nuvoton FC, ITE 85 in
           laptops) is named by its id, no key is sent and nothing is written to it */
        outb(p, 0xAA);
        int open = sio_ok(p);
        if (!open) outb(p, 0x55);
        if (sio_ok(p)) { u8 i = sio(p, 0x20); kind = !open ? "SMSC / Microchip" : i >= 0x85 && i <= 0x89 ? "ITE" : "Winbond / Nuvoton / Fintek"; id = (u32)i << 8 | sio(p, 0x21); ps(kind); ps(" chip "); hx(id, 4); nl(); sio_regs(p); }
        outb(p, 0xAA);
        if (!kind) {
            outb(p, 0x87); outb(p, 0x01); outb(p, 0x55); outb(p, p == 0x2E ? 0x55 : 0xAA);
            if (sio_ok(p) && sio(p, 0x20) >= 0x85 && sio(p, 0x20) <= 0x89) {
                kind = "ITE"; id = (u32)sio(p, 0x20) << 8 | sio(p, 0x21); ps("ITE chip "); hx(id, 4); nl(); sio_regs(p);
                outb(p, 0x02); outb((u16)(p + 1), 0x02);
            }
        }
        if (!kind) {
            outb(p, 0x87); outb(p, 0x87);
            if (sio_ok(p)) { kind = "Winbond / Nuvoton / Fintek"; id = (u32)sio(p, 0x20) << 8 | sio(p, 0x21); ps(kind); ps(" chip "); hx(id, 4); nl(); sio_regs(p); }
            outb(p, 0xAA);
        }
        tpldown(tpl);
        if (!kind) { ps("no chip answered the enter-config sequences"); nl(); }
        else { nf++; chip("Super I/O / EC config on "); chiphx(p, 2); chip(": "); chip(kind); chip(", id "); chiphx(id, 4); chip("\r\n"); }
    }
    flush("superio.txt");
    sum("Super I/O: "); sumhx((u32)nf, 2); sum(" chip(s) (superio.txt)\r\n");
}

/* ---- the SPI flash chip, every region the chipset lets the host read (descriptor, BIOS, ME, GbE, platform data, EC
   on newer PCHs), through hardware sequencing 64 bytes at a time, as flashrom does: flash-spi.bin + flash.txt.
   Only with a valid flash descriptor (without one the BIOS part is all there is, and it is in rom-top4m.bin).
   Regions the access permissions close read FF here. ICH7 and older: no hardware sequencing, skipped. ---- */
static int spi_rd(volatile u8 *s, u32 a, u32 mask, u8 *out) {
    for (int i = 0; i < 2000 && (*(volatile u16 *)(s + 4) & 0x20); i++) gStall(10);
    *(volatile u32 *)(s + 8) = (*(volatile u32 *)(s + 8) & ~mask) | (a & mask);
    *(volatile u16 *)(s + 4) = 0x0007;
    *(volatile u16 *)(s + 6) = (u16)(63 << 8 | 1);
    u16 st = 0;
    for (int i = 0; i < 30000; i++) { st = *(volatile u16 *)(s + 4); if (st & 3) break; gStall(1); }
    *(volatile u16 *)(s + 4) = (u16)(st & 7);
    if (!(st & 1) || (st & 2)) return 0;
    for (u32 k = 0; k < 16; k++) *(u32 *)(out + 4 * k) = *(volatile u32 *)(s + 0x10 + 4 * k);
    return 1;
}
#include "ld17b.inc"                                /* 1.7: the 100 series SPI controller */
static int gSpiBios;                               /* 1.7: flash-spi.bin holds every byte of the BIOS part */
static int gSpiWhole;                              /* 1.6: flash-spi.bin holds the whole chip, no part closed */
static char gSpiHole[256];                         /* 1.6.1: the parts that are only FF in it, by name; "" = none */
typedef struct { volatile u8 *s; u32 mask, frap, bad; int nr; u32 *base, *lim; int hole, gap; u32 ref[12]; } SPIC;   /* ref: first refused address of a region */
static int spiblk(void *cx, u32 a, u32 n, u8 *out) {        /* closed and refused regions are FF */
    SPIC *x = cx;
    for (u32 o = 0; o < n; o += 64) {
        u32 ad = a + o; int r = -1;
        for (int k = 0; k < x->nr; k++) if (x->base[k] <= x->lim[k] && ad >= x->base[k] && ad <= x->lim[k]) r = k;
        int open = r >= 0 && (r >= 8 || (x->frap >> r & 1));
        if (open && ad <= x->ref[r]) {                      /* both reads stop at the same address. 1.7: asked four times, and once more by the second read */
            int ok = 0;
            for (int t = 0; t < 4 && !ok; t++) { if (t) gStall(20000); ok = x->nr == 10 ? spi_cyc((u64)(UN)x->s, 0, ad, 64, out + o) == 1 : spi_rd(x->s, ad, x->mask, out + o); }
            if (ok) { if (ad == x->ref[r]) x->ref[r] = 0xFFFFFFFFu; continue; }     /* answers now: the reads will differ, so the dump is not taken for complete */
            x->ref[r] = ad; x->bad |= 1u << r;
        }
        x->hole = 1; if (r < 0) x->gap = 1;
        memset(out + o, 0xFF, 64);
    }
    return 1;
}
static void spiflash(void) {
    u32 lid = cfg(0, 31, 0, 0), dv = lid >> 16; u64 sb = 0; int p100 = 0;
    ps("SPI flash (hardware sequencing)\r\n\r\n");
    if (pch100()) { sb = spi100(); p100 = sb != 0; }                /* 1.7: 00:1f.5 is hidden there, its registers are not */
    else if ((lid & 0xffff) == 0x8086) {
        u32 s5 = cfg(0, 31, 5, 0);
        if ((s5 & 0xffff) == 0x8086 && (cfg(0, 31, 5, 8) >> 16) == 0x0C80) {
            u32 b0 = cfg(0, 31, 5, 0x10);
            if (!(b0 & 1)) { p100 = 1; sb = b0 & 0xFFFFF000u; if (b0 & 4) sb |= (u64)cfg(0, 31, 5, 0x14) << 32; }
        } else if ((cfg(0, 31, 0, 8) >> 16) == 0x0601 && (cfg(0, 31, 0, 0xF0) & 1)) {
            u32 rc = cfg(0, 31, 0, 0xF0) & 0xFFFFC000u;
            static const u16 r9[][2] = {{0x2910, 0x291F}, {0x3A10, 0x3A1F}, {0x3B00, 0x3B1F}, {0x1C40, 0x1C5F}, {0x1D40, 0x1D5F},
                                        {0x1E40, 0x1E5F}, {0x2310, 0x231F}, {0x8C40, 0x8C5F}, {0x8CC0, 0x8CCF}, {0x8D40, 0x8D5F},
                                        {0x9C40, 0x9C4F}, {0x9CC0, 0x9CCF}};
            if (dv >= 0x2810 && dv <= 0x2815) sb = rc + 0x3020;
            for (u32 i = 0; i < sizeof(r9) / sizeof(r9[0]); i++) if (dv >= r9[i][0] && dv <= r9[i][1]) sb = rc + 0x3800;
        }
    }
    if (!sb || !mmok(sb, 0x100)) { ps("Not an ICH8 - ICH10 / PCH chipset with SPI hardware sequencing (or its SPI controller is hidden).\r\n"); flush("flash.txt"); sum("SPI flash: no hardware sequencing here, skipped\r\n"); return; }
    volatile u8 *s = (volatile u8 *)(UN)sb;
    u16 hsfs = *(volatile u16 *)(s + 4); u32 frap = *(volatile u32 *)(s + 0x50), fr[12], base[12], lim[12], end = 0;
    int nr = p100 ? (pch100() ? 10 : 12) : 5;
    ps("SPI registers at "); hx((u32)sb, 8); ps(": HSFS "); hx(hsfs, 4); ps(hsfs & 0x4000 ? " (descriptor valid" : " (no descriptor");
    ps(hsfs & 0x8000 ? ", configuration locked)" : ")"); ps(", FRAP "); hx(frap, 8); nl();
    if (hsfs == 0xFFFF) { ps("The SPI registers read FFFF: not read.\r\n"); flush("flash.txt"); sum("SPI flash: registers read FFFF, skipped\r\n"); return; }
    static const char *rn[12] = {"descriptor", "BIOS", "ME", "GbE (Intel network)", "platform data", "device expansion", "BIOS 2",
                                 "7", "EC / BMC", "device expansion 2", "IE", "10 GbE"};
    u32 op = 0; for (int r = 0; r < nr; r++) {
        fr[r] = *(volatile u32 *)(s + 0x54 + 4 * r);
        base[r] = (fr[r] & 0x7FFF) << 12; lim[r] = ((fr[r] >> 16) & 0x7FFF) << 12 | 0xFFF;
        if (nr == 10 && r && !fr[r]) { base[r] = 1; lim[r] = 0; }         /* 1.7: 0 = no such region */
        ps("  region "); dec((u32)r); ps(" "); ps(rn[r]); ps(": FREG "); hx(fr[r], 8);
        if (base[r] > lim[r]) { ps(" (not used)"); nl(); continue; }
        ps(" = "); hx(base[r], 8); pc('-'); hx(lim[r], 8);
        ps(r < 8 ? (frap >> r & 1 ? ", readable" : ", read closed") : ", read tried"); if (r < 8 && frap >> r & 1) op++;
        if (nr == 10 && r < 8) ps(frap >> (8 + r) & 1 ? ", writable by software" : ", write closed");
        nl();
        if (lim[r] > end) end = lim[r];
    }
    for (int i = 0; i < 5; i++) { ps("  protected range "); dec((u32)i); ps(": "); hx(*(volatile u32 *)(s + (p100 ? 0x84 : 0x74) + 4 * i), 8); nl(); }
    if (nr == 10) spilocks(sb);
    if (!(hsfs & 0x4000)) {
        ps("No flash descriptor: the chip is not split into regions; its BIOS is in rom-top4m.bin.\r\n");
        flush("flash.txt"); sum("SPI flash: no descriptor (BIOS part is in rom-top4m.bin)\r\n"); return;
    }
    if (fr[0] != 0) { ps("Region 0 is not the descriptor at 0: not read.\r\n"); flush("flash.txt"); sum("SPI flash: unexpected regions, not read\r\n"); return; }
    u32 total = end + 1, mask = p100 ? 0x07FFFFFF : 0x01FFFFFF, errs = 0, bad = 0;
    if (total > 0x4000000) total = 0x4000000;
    SPIC x = {s, mask, frap, 0, nr, base, lim, 0, 0, {0}}; for (int r = 0; r < 12; r++) x.ref[r] = 0xFFFFFFFFu;
    u32 had = gBios; int res = chipsave("flash-spi.bin", spiblk, &x, total);         /* 1.6: read twice */
    if (!res && !chiproom(total)) { gLost = 1; ps("flash-spi.bin left out: "); dec(total / 1048576); ps(" MB plus 24 MB must be free here.\r\n"); flush("flash.txt"); sum("SPI flash: left out, not enough free space\r\n"); return; }
    bad = x.bad; if (bad & 0xFF) gBios = had;       /* a readable region was refused: an older dump's copy is not replaced by this one */
    else if (res == 1 && gBios == total) gBios += 2 * op;      /* 1.7.1: nor one with more regions (the ME, read in service mode). See chipsize */
    gSpiWhole = res == 1 && !x.hole;
    gSpiBios = nr == 10 && res == 1 && base[1] <= lim[1] && (frap >> 1 & 1) && !(bad >> 1 & 1);
    if (res && x.hole) {
        UN l = 0;
        for (int r = 0; r <= nr; r++) {
            const char *p = r == nr ? (x.gap ? "areas in no region" : 0) : base[r] > lim[r] ? 0 : r < 8 && !(frap >> r & 1) ? rn[r] : (bad >> r & 1) ? rn[r] : 0;
            if (!p) continue;
            for (const char *q = l ? ", " : ""; *q && l < sizeof(gSpiHole) - 1; q++) gSpiHole[l++] = *q;
            for (; *p && l < sizeof(gSpiHole) - 1; p++) gSpiHole[l++] = *p;
        }
        gSpiHole[l] = 0;
        ps("flash-spi.bin is NOT the whole chip. Closed by the chipset and missing, only FF in the file: "); ps(gSpiHole); nl();
        sum("SPI flash: NOT the whole chip, closed by the chipset and missing: "); sum(gSpiHole); sum("\r\n");
    }
    if (!res) errs = 0x80000000u;
    if (res) { ps("MD5 in md5.txt"); ps(res == 1 ? ", second read identical\r\n" : res == 2 ? ", THE SECOND READ DIFFERS\r\n" : ", NOT CHECKED by a second read\r\n"); }
    ps("flash-spi.bin: "); dec(total / 1024); ps(" KB (regions read closed are FF)");
    if (bad) { ps("; refused by the chipset in region(s)"); for (int r = 0; r < 12; r++) if (bad >> r & 1) { pc(' '); dec((u32)r); } ps(" (FF there)"); }
    if (errs & 0x80000000u) ps("; writing flash-spi.bin stopped partway (volume full?), file removed or left empty");
    nl();
    if (nr == 10 && res) bioswin(sb, gSpiBios);
    flush("flash.txt");
    if (errs & 0x80000000u) sum("SPI flash: NOT written, the write failed (volume full?), see flash.txt\r\n");
    else { sum("SPI flash: "); sumhx(total / 1024, 6); sum(gSame[0] ? " KB chip image read (flash.txt), the same as an older dump's\r\n" : " KB chip image written (flash-spi.bin, flash.txt)\r\n"); }
    chip("SPI flash: "); chipdec(total / 1024); chip(" KB, regions:");
    for (int r = 0; r < nr; r++) if (base[r] <= lim[r]) { chip(" "); chip(rn[r]); chip(r < 8 && !(frap >> r & 1) ? " (closed)" : (bad >> r & 1) ? " (refused)" : ""); chip(";"); }
    chip(errs & 0x80000000u ? " not written\r\n" : " flash-spi.bin\r\n");
}


/* ---- chips.txt: every PCI function by kind (network, WiFi, graphics, audio / DSP, Thunderbolt, card reader, USB,
   storage ...), with its subsystem (the laptop maker's id for the part) ---- */
static int tbolt(u32 id) {
    u32 v = id & 0xffff, d = id >> 16;
    return v == 0x8086 && (d == 0x1513 || (d >= 0x1547 && d <= 0x157E) || (d >= 0x15B5 && d <= 0x15C1) ||
                           (d >= 0x15D2 && d <= 0x15DC) || (d >= 0x15E7 && d <= 0x15F0) || (d >= 0x9A1B && d <= 0x9A25) ||
                           (d >= 0x463E && d <= 0x466E) || (d >= 0x1133 && d <= 0x1137));
}
static void pci_chips(void) {
    static const struct { u32 cls; const char *n; } kn[] = {
        {0x0100, "SCSI storage"}, {0x0101, "IDE storage"}, {0x0104, "RAID storage"}, {0x0106, "SATA storage"}, {0x0107, "SAS storage"},
        {0x0108, "NVMe storage"}, {0x0180, "storage"}, {0x0200, "Ethernet"}, {0x0280, "network (WiFi)"}, {0x0300, "graphics (VGA)"},
        {0x0302, "graphics (3D)"}, {0x0380, "graphics"}, {0x0400, "video"}, {0x0401, "audio / DSP"}, {0x0403, "HD audio"},
        {0x0480, "multimedia / DSP"}, {0x0600, "host bridge"}, {0x0601, "LPC / eSPI bridge"}, {0x0604, "PCI / PCIe bridge"},
        {0x0607, "CardBus bridge"}, {0x0700, "serial port"}, {0x0780, "communication (Management Engine)"}, {0x0805, "SD card reader"},
        {0x0880, "system peripheral"}, {0x0C00, "FireWire"}, {0x0C03, "USB"}, {0x0C05, "SMBus"}, {0x0C80, "serial bus (SPI)"},
        {0x0C0A, "USB4"}, {0x0D80, "wireless"}, {0x0D11, "Bluetooth"}, {0x1180, "signal processing (thermal / sensors)"}, {0xFF00, "unclassified"}, {0, 0}};
    static const char *usb[] = {"UHCI", "OHCI", "EHCI", "xHCI"};
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], id = cfg(DB(x), 0), cr = cfg(DB(x), 8), cl = cr >> 16, pi = (cr >> 8) & 0xff, ss = 0;
        const char *n = "device";
        for (int k = 0; kn[k].n; k++) if (kn[k].cls == cl) n = kn[k].n;
        if (cl >> 8 == 1 || cl >> 8 == 2 || cl >> 8 == 3 || cl >> 8 == 4 || cl >> 8 == 0x0C || cl == 0x0805 || cl == 0x0880 || cl == 0x0780)
            if (((cfg(DB(x), 0x0C) >> 16) & 0x7F) == 0) ss = cfg(DB(x), 0x2C);
        chip("PCI "); chipbdf(x); chip(" "); chiphx(id & 0xffff, 4); chip(":"); chiphx(id >> 16, 4); chip(" "); chip(tbolt(id) ? "Thunderbolt" : n);
        if (cl == 0x0C03 && pi >= 0x00 && pi <= 0x30 && !(pi & 15)) { chip(" "); chip(usb[pi >> 4]); }
        chip(", revision "); chiphx(cr & 0xff, 2);
        if (ss && ss != 0xFFFFFFFFu) { chip(", subsystem "); chiphx(ss & 0xffff, 4); chip(":"); chiphx(ss >> 16, 4); }
        chip("\r\n");
    }
}
