/* ---- the VBT in words (graphics.txt) and the firmware's video modes (gop.txt) ---- */
static u32 muldiv(u32 a, u32 b, u32 c) {                      /* a * b / c without a 64-bit division (IA32 has no helper) */
    u64 p = (u64)a * b, r = 0; u32 q = 0;
    for (int i = 63; c && i >= 0; i--) { r = r << 1 | (p >> i & 1); q <<= 1; if (r >= c) { r -= c; q |= 1; } }
    return q;
}
static void milli(u32 v) { dec(v / 1000); pc('.'); hx(v / 100 % 10, 1); hx(v / 10 % 10, 1); hx(v % 10, 1); }
static void ln(const char *k) { ps("  "); ps(k); ps(": "); }
/* VBT in v[0..n): the BDB's offset, 0 = damaged */
static u32 vbt_bdb(const u8 *v, u32 n) {
    u32 b = n >= 48 ? v32(v + 28) : 0;
    return n >= 48 && eq(v, "$VBT", 4) && b >= 48 && b <= n - 22 && v16(v + 24) <= n && v16(v + b + 20) <= n - b && v16(v + b + 18) >= 22 ? b : 0;
}
static const u8 *vblk(const u8 *v, u32 n, u32 id, u32 *sz) {
    u32 b = vbt_bdb(v, n), e = b ? b + v16(v + b + 20) : 0, p = b ? b + v16(v + b + 18) : 0;
    while (p + 3 <= e) {
        u32 l = v[p] == 53 && p + 8 <= e && v[p + 3] >= 3 ? v32(v + p + 4) : v16(v + p + 1);
        if (l > e - p - 3) break;
        if (v[p] == id) { *sz = l; return v + p + 3; }
        p += 3 + l;
    }
    *sz = 0;
    return 0;
}
static void vms(const char *k, u32 v) { ps(k); dec(v / 10); pc('.'); dec(v % 10); }
static void vbt_text(const u8 *v, u32 n) {
    u32 b = vbt_bdb(v, n), l, pt = 0, bv; const u8 *k; u8 c = 0;
    if (!b) { ps("The VBT is damaged or cut short, not decoded.\r\n"); return; }
    for (u32 i = 0; i < v16(v + 24); i++) c += v[i];
    bv = v16(v + b + 16);
    ps("\r\nWhat the BIOS tells video drivers (VBT version "); dec(bv); ps(c ? ", checksum WRONG)\r\n" : ", checksum right)\r\n");
    if ((k = vblk(v, n, 40, &l)) && l >= 16) {
        ln("panel number"); dec(k[0]); if (k[0] > 15) ps(" = chosen by the panel's EDID; number 0 shown below"); else pt = k[0];
        ps(", colour depth bit "); dec(v16(k + 14) >> pt & 1); ps(", spread spectrum bit "); dec(v16(k + 8) >> pt & 1);
        if (l >= 20) { ps(", refresh switching (DRRS) type "); dec(v32(k + 16) >> 2 * pt & 3); }
        nl();
    }
    if ((k = vblk(v, n, 1, &l)) && l >= 5) { ln("spread spectrum"); ps(k[1] & 2 ? "enabled" : "disabled"); ps(", for eDP on the PCH "); ps(k[4] & 8 ? "enabled" : "disabled"); nl(); }
    if ((k = vblk(v, n, 43, &l)) && l >= 97 && k[0] == 6) {
        const u8 *e = k + 1 + 6 * pt;
        ln("backlight"); ps((e[0] & 3) == 2 ? "PWM " : "none / other type "); dec(v16(e + 1)); ps(e[0] & 4 ? " Hz, active low" : " Hz, active high");
        ps(", minimum "); dec(bv >= 234 && l >= 257 ? v16(k + 193 + 4 * pt) : e[3]); ps(", start level "); dec(bv >= 234 && l >= 257 ? v16(k + 129 + 4 * pt) : l >= 113 ? k[97 + pt] : 0);
        if (bv >= 191 && l >= 129) { ps(", control type "); dec(k[113 + pt] & 15); ps(" controller "); dec(k[113 + pt] >> 4); }
        nl();
    }
    if ((k = vblk(v, n, 27, &l)) && l >= 196) {
        const u8 *e = k + 10 * pt; u32 f = v16(k + 164 + 2 * pt), bp = v32(k + 160) >> 2 * pt & 3;
        ln("panel power, ms"); vms("T1+T3 ", v16(e)); vms(", T8 ", v16(e + 2)); vms(", T9 ", v16(e + 4)); vms(", T10 ", v16(e + 6)); vms(", T11+T12 ", v16(e + 8));
        if (bv >= 186 && l >= 280) { vms(", PWM on to backlight on ", v16(k + 216 + 4 * pt)); vms(", backlight off to PWM off ", v16(k + 218 + 4 * pt)); }
        nl();
        ln("eDP link"); ps(bp == 0 ? "18" : bp == 1 ? "24" : bp == 2 ? "30" : "?"); ps(" bit colour, fast link "); ps((f & 15) == 0 ? "1.62" : (f & 15) == 1 ? "2.7" : (f & 15) == 2 ? "5.4" : "?");
        ps(" Gbit/s x "); dec((f >> 4 & 15) + 1); ps(", pre-emphasis "); dec(f >> 8 & 15); ps(", swing "); dec(f >> 12);
        if (bv >= 173 && l >= 212) { u32 s = k[204 + pt / 2] >> (pt & 1 ? 4 : 0) & 15; ps(s ? ", standard drive table (" : ", low-voltage drive table ("); dec(s); pc(')'); }
        nl();
    }
    if ((k = vblk(v, n, 9, &l)) && l >= 6 * pt + 6) {
        const u8 *e = k + 6 * pt;
        ln("self refresh (PSR)"); ps(e[0] & 1 ? "full link" : "link off"); ps(e[0] & 2 ? ", AUX wake needed" : ""); ps(", idle frames "); dec(e[1] & 15); ps(", lines "); dec(e[1] >> 4 & 7); ps(", TP1 "); dec(v16(e + 2)); ps(", TP2/3 "); dec(v16(e + 4)); nl();
    }
    if ((k = vblk(v, n, 12, &l)) && l >= 19 && bv < 228) { u32 f = v16(k + 17); ln("driver features"); hx(f, 4); ps(f & 4 ? " DPST(backlight saving)" : ""); ps(f & 0x20 ? " DRRS" : ""); ps(f & 0x200 ? " PSR" : ""); ps(f & 0x100 ? " TBT" : ""); nl(); }
    if ((k = vblk(v, n, 44, &l)) && l) { ln("power saving block 44"); for (u32 i = 0; i < l && i < 48; i++) hx(k[i], 2); nl(); }
    if ((k = vblk(v, n, 41, &l)) && l >= 1 + 9 * pt + 9) {                       /* pointers count from the start of the BDB */
        const u8 *q = k + 1 + 9 * pt; u32 o = v16(q + 3);
        if (q[5] >= 18 && o + 18 <= n - b) {
            const u8 *d = v + b + o; u32 hac = d[2] | (u32)(d[4] >> 4) << 8, hbl = d[3] | (u32)(d[4] & 15) << 8, vac = d[5] | (u32)(d[7] >> 4) << 8, vbl = d[6] | (u32)(d[7] & 15) << 8, px = v16(d) * 10;
            ln("panel timing"); dec(hac); ps(" x "); dec(vac); ps(", total "); dec(hac + hbl); ps(" x "); dec(vac + vbl); ps(", "); milli(px); ps(" MHz, "); milli((hac + hbl) && (vac + vbl) ? muldiv(px, 1000000, (hac + hbl) * (vac + vbl)) : 0); ps(" Hz"); nl();
        }
    }
    if ((k = vblk(v, n, 2, &l)) && l >= 5 + 33 && k[4] >= 33) {
        static const char *const dv[13] = {"HDMI A", "HDMI B", "HDMI C", "HDMI D", "LVDS", "TV", "CRT", "DP B", "DP C", "DP D", "DP A", "DP E", "HDMI E"};
        for (u32 o = 5; o + k[4] <= l; o += k[4]) {
            const u8 *e = k + o;
            if (!v16(e + 2)) continue;
            ln("output"); hx(v16(e), 4); ps(" type "); hx(v16(e + 2), 4); ps(", port "); ps(e[16] < 13 ? dv[e[16]] : "?"); ps(", DDC pin "); hx(e[19], 2); ps(", AUX "); hx(e[25], 2);
            ps(e[24] & 1 ? ", HDMI" : ""); ps(e[24] & 2 ? ", DP" : ""); ps(e[23] & 2 ? ", lanes reversed" : ""); ps(e[23] & 4 ? ", LSPCON" : ""); ps(e[23] & 8 ? ", boost" : ""); ps(e[23] & 16 ? ", hot-plug inverted" : "");
            if (k[4] >= 34 && bv >= 195) { ps(e[33] & 1 ? ", USB-C" : ""); ps(e[33] & 2 ? ", Thunderbolt" : ""); }
            if (k[4] >= 38 && bv >= 196) { ps(", boost levels "); hx(e[37], 2); }
            nl();
        }
    }
}

typedef struct { u32 ver, w, h, fmt, mask[4], ppl; } GOPI;
typedef struct { u32 max, cur; GOPI *info; UN isz; u64 fb; UN fbsz; } GOPM;
typedef struct GOP_ { EFI_STATUS (EFIAPI *Query)(struct GOP_ *, u32, UN *, GOPI **); void *Set, *Blt; GOPM *m; } GOPP;
static const EFI_GUID gGopG = {0x9042A9DE, 0x23DC, 0x4A38, {0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A}};
static void gopmode(const GOPI *i) {
    static const char *const f[4] = {"RGBx", "BGRx", "masks", "no frame buffer"};
    dec(i->w); ps(" x "); dec(i->h); ps(", "); ps(i->fmt < 4 ? f[i->fmt] : "?"); ps(", line "); dec(i->ppl); nl();
}
static void gop(void) {
    EFI_HANDLE *h = 0; UN n = located(&gGopG, &h);
    ps("Video modes the firmware offers (Graphics Output Protocol). Nothing is switched.\r\n");
    for (UN k = 0; k < n && k < 8; k++) {
        GOPP *g = proto(h[k], &gGopG);
        if (!g || !g->m || !g->m->info) continue;
        GOPM *m = g->m;
        nl(); ps("output "); dec((u32)k + 1); ps(h[k] == gST->ConOutH ? " (console, OpenCore's own copy if it replaced it): " : ": "); dpath(h[k]); nl();
        ps("  frame buffer "); hx64(m->fb); ps(", "); dec((u32)(m->fbsz >> 10)); ps(" KB; now mode "); dec(m->cur); ps(" of "); dec(m->max); ps(": "); gopmode(m->info);
        for (u32 i = 0; i < m->max && i < 64; i++) {
            GOPI *q = 0; UN sz = 0;
            if (g->Query(g, i, &sz, &q) || !q) continue;
            if (sz >= sizeof(GOPI)) { ps("  "); dec(i); ps(": "); gopmode(q); }
            freepool(q);
        }
    }
    if (!n) ps("none\r\n");
    freepool(h);
    flush("gop.txt"); sum("Video modes: gop.txt\r\n");
}
