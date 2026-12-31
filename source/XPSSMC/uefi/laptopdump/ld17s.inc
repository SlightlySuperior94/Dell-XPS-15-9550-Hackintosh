/* ==== 1.7: NVMe, Intel Wi-Fi registers. Everything here only reads: no register is written, and the NVMe commands are
   Identify, Get Log Page and Get Features (present values only). ==== */
/* ---- NVMe: nvme.txt, nvme-N-*.bin. EFI_NVM_EXPRESS_PASS_THRU_PROTOCOL of the driver that owns the drive ---- */
static const EFI_GUID gNvPt = {0x52c78312, 0x8edc, 0x4233, {0x98, 0xf2, 0x1a, 0x1a, 0xa5, 0xe3, 0x88, 0xa5}};
typedef struct { u32 c0; u8 fl, r[3]; u32 nsid, c2, c3, c10, c11, c12, c13, c14, c15; } NVCMD;
typedef struct { u64 to; void *data; u32 len; void *meta; u32 mlen; u8 q; NVCMD *cmd; u32 *cqe; } NVPKT;
typedef struct NVPT { u32 *mode; EFI_STATUS (EFIAPI *pass)(struct NVPT *, u32, NVPKT *, void *); void *next, *bdp, *gns; } NVPT;
_Static_assert(sizeof(NVCMD) == 44, "NVCMD");
_Static_assert(__builtin_offsetof(NVPKT, len) == 8 + sizeof(UN) && __builtin_offsetof(NVPKT, q) == (sizeof(UN) == 8 ? 36 : 24) &&
               __builtin_offsetof(NVPKT, cqe) == (sizeof(UN) == 8 ? 48 : 32), "NVPKT");
static u8 gNvRaw[8192], *gNv; static int gNvDead, gNvNo; static u32 gNvRes, gNvBad;      /* gNv: 4 KB, on a 4 KB border. Dead: the driver gave up; No: this drive refused one */
static int nvcmd(NVPT *p, u8 op, u32 nsid, u32 c10, u32 n) {
    static NVCMD c; static NVPKT k; static u32 q[4];
    if (gNvDead || gNvNo) return 0;
    gNv = (u8 *)(((UN)gNvRaw + 4095) & ~(UN)4095);
    memset(gNv, 0, 4096); memset(&c, 0, sizeof(c)); memset(&k, 0, sizeof(k)); memset(q, 0, sizeof(q));
    c.c0 = op; c.fl = 4; c.nsid = nsid; c.c10 = c10;
    k.to = 50000000; k.data = gNv; k.len = n; k.cmd = &c; k.cqe = q;               /* 5 s, in 100 ns; q 0 = admin */
    EFI_STATUS s = p->pass(p, nsid, &k, 0); u32 e = q[3] >> 17 & 0x7FF;
    gNvRes = q[0];
    if (!s && !e) return 1;
    ps("  command "); hx(op, 2); pc('/'); hx(c10, 8);
    if (e) { ps(" refused by the drive: status type "); dec(e >> 8 & 7); ps(" code "); hx(e & 0xFF, 2); ps(". Nothing more is asked of it.\r\n"); gNvBad++; gNvNo = 1; return 0; }
    ps(": the driver answered "); hx((u32)s, 8); ps(". No more commands sent.\r\n"); gNvDead = 1;      /* a time-out: it has just reset the drive */
    return 0;
}
static int nvlog(NVPT *p, u32 lid, u32 n, u32 rae) { return nvcmd(p, 2, 0xFFFFFFFFu, lid | rae | (n / 4 - 1) << 16, n); }
static void nvsave(u32 k, const char *what, const u8 *p, u32 n) {
    char nm[40]; int o = 0;
    for (const char *s = "nvme-"; *s; s++) nm[o++] = *s;
    nm[o++] = (char)('1' + k); nm[o++] = '-'; while (*what) nm[o++] = *what++;
    for (const char *s = ".bin"; *s; s++) nm[o++] = *s;
    nm[o] = 0; fwrite_all(nm, p, n);
}
/* identify data without what names this one drive: serial, FRU GUID, NQN (holds the serial), vendor area; NGUID, EUI64 */
static void nvpriv(u8 *p, int ns) {
    if (ns) { memset(p + 104, 0, 24); memset(p + 384, 0, 3712); }
    else { memset(p + 4, 0, 20); memset(p + 112, 0, 16); memset(p + 768, 0, 256); memset(p + 3072, 0, 1024); }
}
static int nvisctrl(const u8 *p) {                  /* SQES / CQES are 6 and 4 in every controller, 0 in a namespace page */
    if ((p[512] & 15) != 6 || (p[513] & 15) != 4 || !v16(p) || v16(p) == 0xFFFF) return 0;
    for (int i = 24; i < 72; i++) if (p[i] < 0x20 || p[i] > 0x7E) return 0;
    return 1;
}
static void mw(u32 v, int fine) { dec(fine ? v / 10 : v * 10); if (fine) { pc('.'); dec(v % 10); } ps(" mW"); }
static void degc(u32 k) { if (k < 273) { ps("not given"); return; } dec(k - 273); ps(" C"); }
static void nvns(const u8 *p) {
    u32 fb = p[26] & 15, f = v32(p + 128 + 4 * fb); u64 n = v64(p); u32 ds = f >> 16 & 0xFF;
    ps("  namespace: "); dec64(n); ps(" blocks of "); dec(ds < 32 ? 1u << ds : 0); ps(" bytes, in use "); dec64(v64(p + 16)); ps("; formats:");
    for (u32 i = 0; i <= p[25] && i < 16; i++) { u32 v = v32(p + 128 + 4 * i), s = v >> 16 & 0xFF; pc(' '); dec(s < 32 ? 1u << s : 0); if (v & 0xFFFF) pd("+", v & 0xFFFF, ""); pd(" (speed class ", v >> 24 & 3, ")"); if (i == fb) pc('*'); }
    nl(); ps("  features "); hx(p[24], 2); ps(", thin provisioning "); ps(p[24] & 1 ? "yes" : "no"); ps(", after TRIM a block reads ");
    ps((p[33] & 7) == 1 ? "00" : (p[33] & 7) == 2 ? "FF" : "not stated"); pd(", best I/O size ", v16(p + 46), " blocks\r\n");
}
static void nvctrl(const u8 *p) {
    u32 on = v16(p + 520); u64 t = v64(p + 280);
    ps("  "); strz(p + 24, 40); ps(", firmware "); strz(p + 64, 8); ps(", NVMe "); dec(v16(p + 82)); pc('.'); dec(p[81]); ps(", serial number left out\r\n");
    for (int i = 0; i < 3; i++) (void)div16(&t, 1000);
    ps("  capacity "); if (t) { dec64(t); ps(" GB"); } else ps("not stated (see the namespace line)"); ps(", TRIM "); ps(on & 4 ? "yes" : "NO"); ps(", write zeroes "); ps(on & 8 ? "yes" : "no");
    ps(", volatile write cache "); ps(p[525] & 1 ? "yes" : "no"); ps(", SGL "); hx(v32(p + 536), 8); ps(", largest transfer "); if (p[77]) { pd("2^", p[77], " pages"); } else ps("no limit"); nl();
    ps("  host memory buffer: "); if (v32(p + 272)) { dec(v32(p + 272) * 4); ps(" KB wanted, "); dec(v32(p + 276) * 4); ps(" KB least"); } else ps("not used by this drive"); nl();
    ps("  temperature: warning at "); degc(v16(p + 266)); ps(", critical at "); degc(v16(p + 268)); ps(", host-managed throttling "); ps(p[322] & 1 ? "yes, " : "no");
    if (p[322] & 1) { degc(v16(p + 324)); ps(" to "); degc(v16(p + 326)); }
    nl(); ps("  RTD3 resume "); dec(v32(p + 84)); ps(" us, entry "); dec(v32(p + 88)); ps(" us (0 = not stated); autonomous power states "); ps(p[265] & 1 ? "yes" : "no");
    ps("; OACS "); hx(v16(p + 256), 4); ps(" ONCS "); hx(on, 4); ps(" LPA "); hx(p[261], 2); nl();
    for (u32 i = 0; i <= p[263] && i < 32; i++) {
        const u8 *s = p + 2048 + 32 * i;
        pd("  PS", i, ": max "); mw(v16(s), s[3] & 1); ps(s[3] & 2 ? ", asleep" : ", working"); pd(", entry ", v32(s + 4), " us"); pd(", exit ", v32(s + 8), " us");
        if (s[18] >> 6) { ps(", idle "); mw(v16(s + 16), s[18] >> 6 == 1); }
        nl();
    }
}
static u64 nvsmart(const u8 *p) {
    static const char *const w[5] = {"spare low", "temperature", "reliability degraded", "READ ONLY", "backup power failed"};
    u64 rd = v64(p + 32), wr = v64(p + 48);
    ps("  SMART: warnings "); if (!(p[0] & 31)) ps("none"); for (int i = 0; i < 5; i++) if (p[0] >> i & 1) { ps(w[i]); pc(' '); }
    ps(", temperature "); degc(v16(p + 1)); pd(", spare ", p[3], " % (limit "); dec(p[4]); pd(" %), used ", p[5], " %\r\n");
    rd <<= 3; (void)div16(&rd, 15625); wr <<= 3; (void)div16(&wr, 15625);              /* units of 512000 bytes -> GB */
    ps("  read "); dec64(rd); ps(" GB, written "); dec64(wr); ps(" GB, power cycles "); dec64(v64(p + 112)); ps(", power on "); dec64(v64(p + 128));
    ps(" h, unsafe shutdowns "); dec64(v64(p + 144)); ps(", media errors "); dec64(v64(p + 160)); ps(", error log entries "); dec64(v64(p + 176)); nl();
    ps("  minutes above the warning temperature "); dec(v32(p + 192)); ps(", above critical "); dec(v32(p + 196)); ps("; throttled "); dec(v32(p + 216)); ps(" + "); dec(v32(p + 220));
    ps(" times, "); dec(v32(p + 224)); ps(" + "); dec(v32(p + 228)); ps(" s; sensors"); for (int i = 0; i < 8; i++) if (v16(p + 200 + 2 * i)) { pc(' '); degc(v16(p + 200 + 2 * i)); } nl();
    return v64(p + 176);
}
static u32 apsttab(const u8 *p, u32 np) {           /* gives the deepest state it goes to */
    u32 deep = 0;
    for (u32 i = 0; i <= np && i < 32; i++) {
        u32 v = v32(p + 8 * i), to = v >> 3 & 31;
        if (!(v >> 8)) continue;
        pd("    in PS", i, ": after "); dec(v >> 8); pd(" ms idle to PS", to, "\r\n"); if (to > deep) deep = to;
    }
    if (!deep) ps("    table empty\r\n");
    return deep;
}
static void nvfeats(NVPT *p, u32 k, const u8 *id) { /* the values in use now, of what the drive says it has */
    static u8 cur[256]; u32 now;
    ps("  Settings now (hex)\r\n");
    if (nvcmd(p, 0x0A, 0, 0x02, 4096)) { ps("  02 power state: PS"); dec(gNvRes & 31); nl(); }
    if ((id[322] & 1) && nvcmd(p, 0x0A, 0, 0x10, 4096)) { ps("  10 throttling limits (K, light 31:16, heavy 15:0): "); hx(gNvRes, 8); nl(); }
    if ((id[265] & 1) && nvcmd(p, 0x0A, 0, 0x0C, 4096)) {
        now = gNvRes; memcpy(cur, gNv, 256);
        ps("  0C autonomous power states: "); ps(now & 1 ? "on" : "off"); nl();
        u32 dp = apsttab(cur, id[263]); nvsave(k, "apst", cur, 256);
        if (v16(id) == 0x144d && dp && dp == id[263] && (now & 1)) ps("    It uses the deepest state. Linux forbids that on this laptop for the older Samsung a802 (SM951 / 950 PRO) only.\r\n");
    }
}
static void nvdrive(NVPT *p, u32 k) {
    static u8 id[4096]; u64 e0, e1; u32 rae, n;
    if (!nvcmd(p, 6, 0, 1, 4096)) return;                            /* Identify, CNS 1: the controller */
    memcpy(id, gNv, 4096); privadd((const char *)id + 4, 20); nvpriv(id, 0);
    if (!nvisctrl(id)) { ps("  The answer is no controller data, nothing more asked.\r\n"); return; }
    nvsave(k, "controller", id, 4096); nvctrl(id);
    chip("NVMe drive: "); chipstr(id + 24, 40); chip(", firmware "); chipstr(id + 64, 8);
    if (v16(id) == 0x144d && eq(id + 64, "1B2QEXM7", 8)) ps("  Users report macOS kernel panics with this first firmware (1B2QEXM7).\r\n");
    if (v32(id + 516) && nvcmd(p, 6, 1, 0, 4096)) { nvpriv(gNv, 1); nvsave(k, "namespace1", gNv, 4096); nvns(gNv); }
    rae = v32(id + 80) >= 0x10300 ? 1u << 15 : 0;                    /* leaves a pending event as it is (NVMe 1.3) */
    if (!nvlog(p, 2, 512, rae)) { chip("\r\n"); return; }
    nvsave(k, "smart", gNv, 512); chip(", used "); chipdec(gNv[5]); chip(" %, power on "); chipdec(v32(gNv + 128)); chip(" h\r\n"); e0 = nvsmart(gNv);
    if (nvlog(p, 3, 512, rae)) {
        nvsave(k, "firmware", gNv, 512); pd("  firmware slot in use ", gNv[0] & 7, ""); if (gNv[0] >> 4 & 7) pd(", next start ", gNv[0] >> 4 & 7, ""); ps(":");
        for (int i = 1; i < 8; i++) if (gNv[8 * i]) { pd(" ", (u32)i, "="); strz(gNv + 8 * i, 8); }
        nl();
    }
    n = id[262] + 1u; if (n > 64) n = 64;
    if (nvlog(p, 1, n * 64, rae)) {
        nvsave(k, "errors", gNv, n * 64);
        for (u32 i = 0, c = 0; i < n && c < 8; i++) { const u8 *q = gNv + 64 * i; if (!v64(q)) continue; c++; ps("  error "); dec64(v64(q)); pd(": queue ", v16(q + 8), ", status type "); dec(v16(q + 12) >> 9 & 7); ps(" code "); hx(v16(q + 12) >> 1 & 0xFF, 2); nl(); }
    }
    nvfeats(p, k, id);
    if (nvlog(p, 2, 512, rae)) { e1 = v64(gNv + 176); ps("  error log entries before and after this tool: "); dec64(e0); pc(' '); dec64(e1); nl(); }
}
static void nvregs(u32 x) {                          /* below 1000h only: the doorbells above must not be read */
    u64 r = bar0(x, 0x1000);
    if (!r) { ps("  registers not mapped or the drive is switched off, not read\r\n"); return; }
    u32 lo = rr(r), hi = rr(r + 4), cc = rr(r + 0x14), st = rr(r + 0x1C);
    if (lo == 0xFFFFFFFFu && hi == 0xFFFFFFFFu) { ps("  registers read FFFFFFFF: the drive is not answering\r\n"); return; }
    ps("  CAP "); hx(hi, 8); hx(lo, 8); ps(" VS "); hx(rr(r + 8), 8); ps(" CC "); hx(cc, 8); ps(" CSTS "); hx(st, 8); ps(" AQA "); hx(rr(r + 0x24), 8); ps(" CMBLOC "); hx(rr(r + 0x38), 8); ps(" CMBSZ "); hx(rr(r + 0x3C), 8); nl();
    pd("  queue depth ", (lo & 0xFFFF) + 1, ""); pd(", ready within ", (lo >> 24) * 500, " ms, "); ps(st & 1 ? "ready" : "NOT ready"); if (st & 2) ps(", FATAL STATUS"); if (st >> 2 & 3) ps(", shut down"); ps(cc & 1 ? ", enabled\r\n" : ", not enabled\r\n");
}
static void nvme(void) {
    EFI_HANDLE *h = 0; UN n; u32 nf = 0, k = 0;
    ps("NVMe drives\r\n\r\n");
    if (nopci("NVMe", "nvme.txt")) return;
    for (u32 i = 0; i < gNDev; i++) {
        u32 x = gDev[i], b = x >> 8, d = x >> 3 & 31, f = x & 7, id = cfg(b, d, f, 0), ss = cfg(b, d, f, 0x2C), up;
        if (cfg(b, d, f, 8) >> 8 != 0x010802) continue;
        nf++; bdf(x); pc(' '); hx(id & 0xFFFF, 4); pc(':'); hx(id >> 16, 4); ps(" subsystem "); hx(ss & 0xFFFF, 4); pc(':'); hx(ss >> 16, 4); nl();
        pcielink(x); if ((up = above(x)) != ~0u) pcielink(up);
        nvregs(x); nl();
    }
    if (!nf) {
        int raid = (cfg(0, 0x17, 0, 0) & 0xFFFF) == 0x8086 && cfg(0, 0x17, 0, 8) >> 16 == 0x0104;
        ps(raid ? "None visible, but the SATA controller is in RAID mode (BIOS: SATA Operation = RAID On), which can hide an NVMe drive. AHCI shows it.\r\n" : "None.\r\n");
        sum(raid ? "NVMe: none visible, SATA is in RAID mode, which can hide one\r\n" : "NVMe: no drive, skipped\r\n"); flush("nvme.txt"); return;
    }
    gNvDead = 0; gNvBad = 0; n = located(&gNvPt, &h);
    for (UN i = 0; i < n && k < 4; i++) {
        NVPT *p = proto(h[i], &gNvPt);
        if (!p || !p->mode || !(p->mode[0] & 1)) continue;           /* the physical one: a logical twin is the same drive */
        if (gNvDead) { ps("Another drive: not asked, the driver gave up on the one before.\r\n"); break; }
        gNvNo = 0; pd("Drive ", k + 1, "\r\n"); nvdrive(p, k); nl(); k++;
    }
    if (!k) { ps("The firmware's NVMe driver does not offer its command protocol: no SMART, no power state data. See disks.txt.\r\n"); sum("NVMe: the firmware offers no commands, registers only (nvme.txt)\r\n"); }
    else { sum("NVMe: "); sumhx(k, 1); sum(" drive(s) read (nvme.txt)"); if (gNvBad) sum(", some commands refused"); if (gNvDead) sum(", STOPPED at a driver error"); sum("\r\n"); }
    freepool(h); flush("nvme.txt");
}

/* ---- Intel 9260 / AX200: some of the registers Linux dumps from a failed card (trans.c, 0 - 24Ch). Plain reads ---- */
static void iwcsr(u64 r) {
    static const struct { u16 o; const char *n; } t[] = {{0x00, "hardware interface configuration"}, {0x18, "GPIO inputs"}, {0x20, "reset"}, {0x24, "general control"}, {0x3C, "PCIe control"},
        {0x54, "driver flags"}, {0x9C, "radio chip id"}, {0x100, "PCIe settings"}, {0x22C, "hardware revision workaround"}};
    static const char *const st[4] = {"A", "B", "C", "D"};
    u32 v = rr(r + 0x28), g;
    if (v == 0xFFFFFFFFu) { ps("  The card does not answer (FFFFFFFF).\r\n"); sum("Wi-Fi card: does not answer\r\n"); return; }
    if ((v & 0xFFFFFFF0u) == 0xA5A5A5A0u || (v & 0xFFFFFFF0u) == 0x5A5A5A50u) { ps("  The card is asleep ("); hx(v, 8); ps("), not read further.\r\n"); sum("Wi-Fi card: asleep, not read\r\n"); return; }
    ps("  028 hardware revision: "); hx(v, 8); ps(" = "); ps((v >> 4 & 0xFFF) == 0x32 ? "9260" : (v >> 4 & 0xFFF) == 0x34 ? "AX200" : "another type"); ps(", step "); ps((v & 15) < 4 ? st[v & 15] : "?"); nl();
    for (u32 i = 0; i < sizeof(t) / sizeof(t[0]); i++) { ps("  "); hx(t[i].o, 3); pc(' '); ps(t[i].n); ps(": "); hx(rr(r + t[i].o), 8); nl(); }
    g = rr(r + 0x24); ps("  Radio switch: "); ps(g & 1u << 27 ? "radio allowed" : "BLOCKED by the hardware line"); ps("; card clock "); ps(g & 1 ? "running" : "stopped (normal before a driver starts)"); nl();
    v = rr(r + 0x9C); ps("  Radio chip: "); if (v) { ps("type "); hx(v >> 12 & 0xFFF, 3); ps(" step "); hx(v >> 8 & 15, 1); } else ps("0, not shown while the card is idle"); nl();
    ps("  Its calibration memory needs its loaded firmware, its network address is private: neither is read.\r\n");       /* never add 380-38F: that is the address */
    sum("Wi-Fi card: registers read (wifi-chip.txt); its memory needs its firmware, not read\r\n");
}
