/* 1.7.2: an embedded controller as slow as the Aspire 8730G's (0.4 s a byte, while a wait of 50 us lasts 1 ms there): how long the step takes,
   what the files hold, and whether the special keys are still heard. Build it three times: as it is, -DDUMP_DRIVER, -DDUMP_DRIVER -DFULL_ONCE */
#define main bench_main
#include "bench.c"
#undef main
typedef struct { FILEP p; char n[32]; u8 d[70000]; UN l, pos; int used; } F; static F fs[8]; static F top;
static F *find(const char *n) { for (int i = 0; i < 8; i++) if (fs[i].used && !strcmp(fs[i].n, n)) return fs + i; return 0; }
static EFI_STATUS EFIAPI f_w(FILEP *p, UN *n, const void *b) { F *f = (F *)p; if (f->pos + *n > sizeof f->d) return 9; memcpy(f->d + f->pos, b, *n); f->pos += *n; if (f->pos > f->l) f->l = f->pos; return 0; }
static EFI_STATUS EFIAPI f_r(FILEP *p, UN *n, void *b) { F *f = (F *)p; if (*n > f->l - f->pos) *n = f->l - f->pos; memcpy(b, f->d + f->pos, *n); f->pos += *n; return 0; }
static EFI_STATUS EFIAPI f_s(FILEP *p, u64 a) { F *f = (F *)p; f->pos = a == ~0ull ? f->l : a; return 0; }
static EFI_STATUS EFIAPI f_c(FILEP *p) { (void)p; return 0; } static EFI_STATUS EFIAPI f_d(FILEP *p) { ((F *)p)->used = 0; ((F *)p)->l = 0; return 0; }
static EFI_STATUS EFIAPI f_g(FILEP *p, const EFI_GUID *g, UN *z, void *b) { (void)p; (void)g; (void)z; ((u64 *)b)[3] = 1u << 30; return 0; }
static EFI_STATUS EFIAPI f_o(FILEP *p, FILEP **o, const u16 *n, u64 m, u64 a);
static void setup(F *f) { f->p.Open = (void *)f_o; f->p.Write = (void *)f_w; f->p.Read = (void *)f_r; f->p.SetPosition = (void *)f_s; f->p.Close = f->p.Flush = (void *)f_c; f->p.Delete = (void *)f_d; f->p.GetInfo = (void *)f_g; }
static EFI_STATUS EFIAPI f_o(FILEP *p, FILEP **o, const u16 *n, u64 m, u64 a) { (void)p; (void)a; char t[32]; int i = 0; for (; n[i] && i < 31; i++) t[i] = (char)n[i]; t[i] = 0; F *f = find(t);
    if (!f) { if (!(m >> 63)) return 14; for (int k = 0; k < 8 && !f; k++) if (!fs[k].used) f = fs + k; if (!f) return 9; memset(f, 0, sizeof *f); f->used = 1; strcpy(f->n, t); setup(f); } f->pos = 0; *o = &f->p; return 0; }
static u64 day0; static int noclock; static EFI_STATUS EFIAPI gt(EFI_TIME *t, void *c) { (void)c; if (noclock) return 3; adv(200); u64 s = (day0 + us / 1000000) % 86400; memset(t, 0, sizeof *t); t->Year = 2026; t->Month = 12; t->Day = 24; t->Hour = (u8)(s / 3600); t->Minute = (u8)(s / 60 % 60); t->Second = (u8)(s % 60); return 0; }
static int fail; static void ck(const char *n, int x) { printf("  %-76s %s\n", n, x ? "OK" : "FAIL"); if (!x) fail = 1; }
static int has(const char *q) { return strstr(gSum, q) != 0; }
static double run(u64 e, unsigned st, int dead) { memset(fs, 0, sizeof fs); memset(gSum, 0, sizeof gSum); gSumLen = 0; ecus = e; stretch = st; ecdead = dead; ecph = 0; ecat = 0; gEcSpin = 0; u64 a = us; ec(); return (us - a) / 1e6; }
static int good(const char *n, UN l) { F *f = find(n); if (!f || f->l != l) return 0; for (UN i = 0; i < l; i++) if (f->d[i] != (u8)(i * 7 + 3)) return 0; return 1; }
int main(void) { static struct { TXT t; } T; static SYSTEM_TABLE S; static u8 bm[4096], rm[4096]; S.BS = (void *)bm; S.RT = (void *)rm; S.RT->f[0] = (void *)gt; S.BS->f[0] = (void *)m_rtpl; S.BS->f[1] = (void *)m_dtpl; T.t.OutputString = (void *)m_out; con = &T.t; gST = &S; gStall = (STALL)m_stall; setup(&top); gDir = gTop = &top.p;
    static u8 dsdt[80] = "DSDT"; *(u32 *)(dsdt + 4) = 80; memcpy(dsdt + 40, "\x41\xD0\x0C\x09\x47\x01\x62\x00\x62\x00\x01\x01\x47\x01\x66\x00\x66\x00\x01\x01", 20); gTab[0] = dsdt; gNTab = 1;
#if defined(DUMP_DRIVER) && !defined(FULL_ONCE)
    int self = 1;
#else
    int self = 0;
#endif
    printf("%s\n", self ? "self-starting version" : "full version"); double t;
    t = run(200, 1, 0); printf(" quick EC: %.1f s\n", t); ck("read twice, both complete", good("ec-1.bin", 256) && good("ec-2.bin", 256) && has("read twice") && t < 3);
    for (int c = 0; c < 2; c++) { day0 = c ? 86397 : 40000; day0 = (day0 + 86400 - us / 1000000 % 86400) % 86400; t = run(400000, 20, 0); F *f = find("ec-1.bin"); printf(" the 8730G's EC%s: %.1f s, %u bytes\n", c ? ", over midnight" : "", t, f ? (u32)f->l : 0);
        if (self) ck("over in 8 s, the bytes read are kept, the summary says so", t < 8 && f && f->l > 8 && good("ec-1.bin", f->l) && !find("ec-2.bin") && has("slow") && !has("read twice"));
        else ck("read once and completely", t < 115 && good("ec-1.bin", 256) && !find("ec-2.bin") && has("read once")); }
    t = run(400000, 20, 1); printf(" an EC that never answers: %.1f s\n", t); ck("given up in 10 s", t < 10 && has("timed out"));
    noclock = 1; t = run(400000, 20, 0); printf(" slow, and no clock: %.1f s\n", t); ck("still comes to an end, complete or marked", t < 230 && find("ec-1.bin")); noclock = 0;
    memset(fs, 0, sizeof fs); logline("11/43 Embedded controller"); { F *f = find("00-log.txt"); ck("log lines start with the time", f && f->l == 9 + 25 + 2 && f->d[2] == ':' && f->d[5] == ':' && f->d[8] == ' ' && f->d[9] == '1'); }
    if (!self) for (int c = 0; c < 4; c++) { static const char *const n[] = {"no EC", "a quick EC", "no EC, but the 8730G's long waits", "the 8730G's EC"}; ecdead = 0; ecph = 0; ecat = 0; ecus = c == 1 ? 200 : c == 3 ? 400000 : 0; stretch = c > 1 ? 20 : 1; gMaker = 2; scen = 3; prompt = -1; scrn = 0; scenAt = 0; qh = qt = 0; D[0].en = 1; D[0].rate = 100; memset(fs, 0, sizeof fs); u64 a = us; ps2mux(1);
        int h = 0, o = 0; for (char *p = scr; (p = strstr(p, "... ")); p += 4) { if (!strncmp(p + 4, "heard", 5)) h++; else if (!strncmp(p + 4, "nothing", 7)) o++; } F *f = find("media-keys.txt"); printf(" special keys with %s: %.0f s, heard %d, nothing %d\n", n[c], (us - a) / 1e6, h, o); static int h0; if (!(c & 1)) h0 = h; else ck("as many keys heard as without the EC", h0 > 8 && h >= h0 && (us - a) / 1e6 < 90);
        if (c & 1) ck(c == 1 ? "EC memory samples on" : "EC memory samples off, and why", f && strstr((char *)f->d, c == 1 ? "and EC RAM samples on" : "EC RAM samples off: this EC is too slow")); }
    printf(fail ? "BAD\n" : "ALL OK\n"); return fail; }
