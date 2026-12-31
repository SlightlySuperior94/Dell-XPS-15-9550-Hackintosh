/* ==== 1.7 (24 Dec 2026; owner
   ): the readers for 2015 and later laptops, made with the Dell XPS 15
   9550 in mind. This part: helpers that the ld17*.inc files share. Everything here only reads. ==== */
static u32 v16(const u8 *p) { return p[0] | (u32)p[1] << 8; }
static u32 v32(const u8 *p) { return v16(p) | v16(p + 2) << 16; }
static u64 v64(const u8 *p) { return v32(p) | (u64)v32(p + 4) << 32; }
static u32 div16(u64 *v, u32 d) {                   /* u64 / d for d <= FFFFh, no compiler helper on IA32; gives the rest */
    u32 r = 0; u64 q = 0;
    for (int i = 48; i >= 0; i -= 16) { u32 x = r << 16 | (u32)(*v >> i & 0xFFFF); q |= (u64)(x / d) << i; r = x % d; }
    *v = q; return r;
}
static void dec64(u64 v) { char t[21]; int i = 0; do t[i++] = (char)('0' + div16(&v, 10)); while (v); while (i) pc(t[--i]); }
static void pd(const char *k, u32 v, const char *u) { ps(k); dec(v); ps(u); }
/* names of the set bits: "0 SCI_EN,4 BM" */
static void bn(u32 v, const char *t) {
    while (*t) {
        u32 b = 0; while (*t >= '0' && *t <= '9') b = b * 10 + (u32)(*t++ - '0');
        int on = v >> (b & 31) & 1; if (on) pc(' '); if (*t == ' ') t++;
        while (*t && *t != ',') { if (on) pc(*t); t++; }
        if (*t) t++;
    }
}
static void rg(const char *k, u32 v, const char *t) { ps("  "); ps(k); pc(' '); hx(v, 8); if (t) bn(v, t); nl(); }
static int intel_fn(u32 d, u32 f) { return (cfg(0, d, f, 0) & 0xFFFF) == 0x8086; }
/* the 100 series chipset (Skylake: HM170 is A14E), found by its LPC bridge */
static int pch100(void) { u32 id = cfg(0, 31, 0, 0); return (id & 0xFFFF) == 0x8086 && (id >> 16) >= 0xA140 && (id >> 16) <= 0xA15F; }

/* the 4 KB configuration page of one function, 0 when MCFG has no window for it or the window shows something else */
static u64 ecam(u32 x) {
    for (int i = 0; i < gNTab; i++) {
        const u8 *m = gTab[i]; u32 id = cfg(DB(x), 0);
        if (!eq(m, "MCFG", 4) || tlen(m) < 60 || x >> 8 < m[54] || x >> 8 > m[55]) continue;
        u64 a = v64(m + 44) + ((u64)x << 12);
        return id != 0xFFFFFFFFu && mmok(a, 4096) && rr(a) == id ? a : 0;
    }
    return 0;
}
static u32 extcap(u64 p, u32 id) {                  /* offset of an extended capability, 0 = none */
    for (u32 o = 0x100, k = 0; p && o >= 0x100 && k < 64; k++) {
        u32 v = rr(p + o);
        if (!v || v == 0xFFFFFFFFu) return 0;
        if ((v & 0xFFFF) == id) return o;
        o = v >> 20 & 0xFFC;
    }
    return 0;
}
static u32 above(u32 x) {                           /* the bridge in front of a function's bus, ~0 on bus 0 */
    for (u32 i = 0; i < gNDev; i++) { u32 y = gDev[i];
        if (x >> 8 && (cfg8(DB(y), 0x0E) & 0x7F) == 1 && cfg8(DB(y), 0x19) == x >> 8) return y; }
    return ~0u;
}
static int linkup(u32 x) {                          /* 0 only when the port above says that the link is down */
    u32 u = above(x), c = u == ~0u ? 0 : pcicap(DB(u), 0x10);
    return !c || !(cfg(DB(u), c + 0x0C) >> 20 & 1) || (cfg(DB(u), c + 0x10) >> 29 & 1);
}
static void ltrus(u32 v) {                          /* a latency tolerance value: 10 bits times 32 ^ scale, in ns */
    static const u32 m[8] = {1, 32, 1024, 32768, 1048576, 33554432, 0, 0}; u64 n = (u64)(v & 0x3FF) * m[v >> 10 & 7];
    (void)div16(&n, 1000); dec64(n); ps(" us");
}
static void pcielink(u32 x) {                       /* link, power saving, latency limits and power state of one function */
    static const char *const as[4] = {"none", "L0s", "L1", "L0s+L1"};
    u32 p = pcicap(DB(x), 0x10), m = pcicap(DB(x), 1);
    if (!p) return;
    u32 cap = cfg(DB(x), p + 0x0C), st = cfg(DB(x), p + 0x10), c2 = cfg(DB(x), p + 0x28), pm = m ? cfg(DB(x), m + 4) : 0;
    ps("  PCIe link of "); bdf(x); pd(": Gen", st >> 16 & 15, " x"); dec(st >> 20 & 63); pd(" (can do Gen", cap & 15, " x"); dec(cap >> 4 & 63);
    ps("), ASPM on: "); ps(as[st & 3]); ps(" (can: "); ps(as[cap >> 10 & 3]); ps("), LTR "); ps(c2 & 0x400 ? "on" : "off");
    if (cap & 0x40000) { ps(", clock request "); ps(st & 0x100 ? "on" : "off"); }
    if (st & 0x10) ps(", LINK DISABLED");
    if (m) { ps(", power state D"); dec(pm & 3); if (pm & 0x100) ps(", may wake"); if (pm & 0x8000) ps(", WAKE EVENT PENDING"); }
    nl();
    u64 a = ecam(x); u32 o = extcap(a, 0x1E);
    if (!a) { ps("    extended space not reachable\r\n"); return; }
    if (o) {
        u32 c = rr(a + o + 4), t = rr(a + o + 8);
        ps("    L1 substates: "); if (!(t & 15)) ps("all off"); else { if (t & 4) ps("L1.2 "); if (t & 8) ps("L1.1 "); if (t & 1) ps("L1.2 (PCI-PM) "); if (t & 2) ps("L1.1 (PCI-PM) "); ps("on"); }
        ps(", cap "); hx(c, 8); ps(" ctl1 "); hx(t, 8); ps(" ctl2 "); hx(rr(a + o + 12), 8); nl();
    } else ps("    no L1 substates\r\n");
    if ((o = extcap(a, 0x18)) != 0) { u32 v = rr(a + o + 4); ps("    LTR limits: snoop "); ltrus(v); ps(", no-snoop "); ltrus(v >> 16); nl(); }
}
