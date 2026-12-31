#define main hmain
#include "hist.c"
#undef main
static const char *text(NODE *d, const char *nm) { NODE *f = kid(d, nm); if (!f || !f->d) return "(none)"; f->d[f->l] = 0; return (char *)f->d; }
/* 1.7 */
static void save17(u64 m, u64 was) {
    char t[4 * NSTEP + 3]; UN n = 0; int add = !(was & ~m);
    if (add) { m &= ~was; t[n++] = '\r'; t[n++] = '\n'; }
    for (u32 i = 1; i < NSTEP; i++) if (m >> i & 1) { if (i > 9) t[n++] = (char)('0' + i / 10); t[n++] = (char)('0' + i % 10); t[n++] = '\r'; t[n++] = '\n'; }
    t[n] = 0;
    if (n) topput(L"00-skip.txt", t, add); else topput(L"00-skip.txt", "No step is skipped.\r\n", 0);
}
static void load17(void) {
    static char b[512];
    u64 hung = topget(L"00-running.txt", b, sizeof(b)) ? numbits(b) : 0;
    u64 was = topget(L"00-skip.txt", b, sizeof(b)) ? numbits(b) : 0;
    gSkip = was | hung;
    int clean = !topget(L"00-cleaned2.txt", b, sizeof(b));
    if (clean) {
        if ((gSkip >> 21 & 63) == 63) for (u32 i = 20; i && (gSkip >> i & 1); i--) gSkip &= ~BIT(i);
        gSkip &= ~(127ULL << 21);
    }
    if (gSkip != was) save17(gSkip, was);
    if (hung) norun();
    if (clean) topput(L"00-cleaned2.txt", "Wrong entries of LaptopDump 1.5.2 and older were taken out of 00-skip.txt once.\r\n", 0);
}
/* 1.6.2: files are removed first, steps to 31 */
static void del_(const u16 *n) { FILEP *f = 0; if (!gTop->Open(gTop, &f, n, MODE_RW, 0)) f->Delete(f); }
static void put16(const u16 *name, const char *s, int append) {
    FILEP *f = 0; UN n = 0; while (s[n]) n++;
    if (gTop->Open(gTop, &f, name, MODE_CREATE, 0)) return;
    if (!append) { f->Delete(f); f = 0; if (gTop->Open(gTop, &f, name, MODE_CREATE, 0)) return; } else f->SetPosition(f, ~0ULL);
    if (n) f->Write(f, &n, s); f->Close(f);
}
#define M31 0xFFFFFFFEull
static void save16(u64 m, u64 was) {
    char t[4 * 31 + 3]; UN n = 0; int add = !(was & ~m);
    if (add) { m &= ~was; t[n++] = '\r'; t[n++] = '\n'; }
    for (u32 i = 1; i < 32; i++) if (m >> i & 1) { if (i > 9) t[n++] = (char)('0' + i / 10); t[n++] = (char)('0' + i % 10); t[n++] = '\r'; t[n++] = '\n'; }
    t[n] = 0; if (n) put16(L"00-skip.txt", t, add); else del_(L"00-skip.txt");
}
static void load16(void) {
    static char b[512];
    u64 hung = topget(L"00-running.txt", b, sizeof(b)) ? numbits(b) & M31 : 0, was = topget(L"00-skip.txt", b, sizeof(b)) ? numbits(b) & M31 : 0;
    gSkip = was | hung; int clean = !topget(L"00-cleaned2.txt", b, sizeof(b));
    if (clean) { if ((gSkip >> 21 & 63) == 63) for (u32 i = 20; i && (gSkip >> i & 1); i--) gSkip &= ~BIT(i); gSkip &= ~(127ULL << 21); }
    if (gSkip != was) save16(gSkip, was);
    if (hung) del_(L"00-running.txt");
    if (clean) put16(L"00-cleaned2.txt", "x\r\n", 0);
}
static void run16(u32 no) { char t[5] = {(char)('0' + no / 10), (char)('0' + no % 10), '\r', '\n', 0}; put16(L"00-running.txt", no < 10 ? t + 1 : t, 0); }
#define NL 4
static u32 ids[NL] = {0x11234, 0x1FA05, 0, 0};
static u64 H_[NL], know[NL], un, unr; static int othR[NL]; static u64 othRb[NL];
static int cnt[10], nshow = 3; static char hl[20000]; static int hn;
static void lg(const char *f, ...) { va_list a; va_start(a, f); if (hn < 19000) hn += vsnprintf(hl + hn, 900, f, a); va_end(a); }
static void v(int k, const char *w, u64 sd) { if (cnt[k]++ < nshow) printf("--- V%d %s seed %llu\n%s", k, w, sd, hl); }
static int curstep; static int rfl, rn, ri; static u64 mayp[NL];
int main(int ac, char **av) {
    u64 s0 = strtoull(av[1], 0, 0), c = strtoull(av[2], 0, 0); int cuts = atoi(av[3]), old = atoi(av[4]), rr = atoi(av[5]), noid = atoi(av[6]), pre = ac > 7 ? atoi(av[7]) : 0; if (ac > 8) nshow = atoi(av[8]);
    static const u32 st[] = {1, 2, 5, 12, 20, 21, 25, 26, 36, 43};
    for (u64 sd = s0; sd < s0 + c; sd++) {
        seed = sd * 0x9E3779B97F4A7C15ull | 1; for (int i = 0; i < 8; i++) rnd(); fresh(300u << 20, 1u << 20); NODE *l = mk_(root_, "LAPTOP-DUMP", 1); hn = 0; hl[0] = 0;
        static H t; mkh(&t, l); gTop = &t.p; un = 0; rn = ri = 0; for (int i = 0; i < NL; i++) { know[i] = 0; mayp[i] = 0; H_[i] = 0; othRb[i] = 0; for (int q = rnd() % 4; q > 0; q--) H_[i] |= BIT(st[rnd() % 10]); }
        if (!pre) addf(l, "00-cleaned2.txt", "x");
        int nr = 4 + rnd() % 14;
        for (int r = 0; r < nr; r++) {
            int L = rnd() % (noid ? NL : 2), ver = (int)(rnd() % 100) < old ? (getenv("O17") ? 1 : 1 + rnd() % 2) : 0, R = (int)(rnd() % 100) < rr, res = 0; static volatile u32 cs; static u64 kn; cs = 0; gMe = ids[L]; rfl = 0;
            if (R && rnd() % 2) H_[L] &= ~BIT(st[rnd() % 10]);
            cutat = -1; ops = 0; if ((int)(rnd() % 100) < cuts) cutat = 1 + rnd() % (rnd() % 2 ? 12 : 60);
            lg(" run %d laptop %d (id %05x) version %s R %d hangs at", r, L, ids[L], ver == 0 ? "1.7.1" : ver == 1 ? "1.7" : "1.6.2", R); for (int i = 1; i < 64; i++) if (H_[L] >> i & 1) lg(" %d", i); lg(" cut %ld\n", cutat);
            gSkip = 0; static u64 did, tr; did = tr = 0;
            if (ver == 2) { NODE *y = kid(l, "00-running.txt"); if (y && y->d) { y->d[y->l] = 0; u64 q = numbits((char *)y->d) & ~M31; for (int i = 0; i < NL; i++) othRb[i] |= know[i] & q; } }
 if (ver) { NODE *y = kid(l, "00-running.txt"), *z = kid(l, "00-skip.txt"); if (y && y->d) { y->d[y->l] = 0; u64 q = numbits((char *)y->d), li = 0; if (z && z->d) { z->d[z->l] = 0; li = numbits((char *)z->d); } un |= q; for (int i = 0; i < NL; i++) othRb[i] |= know[i] & q & li; } }
            if (!setjmp(jb)) {
                ver == 0 ? skipload() : ver == 1 ? load17() : load16();
                lg("   skips"); for (int i = 1; i < 64; i++) if (gSkip >> i & 1) lg(" %d", i); lg("\n");
                { u64 bad = know[L] & ~mayp[L] & ~gSkip & (ver == 2 ? M31 : ~0ull); 
                  if (bad && !ver && (bad & othRb[L])) { cnt[5 + (rn && !ri ? 0 : ri && !rn ? 1 : 2)]++;  if (ids[L]) { if (!cnt[8]++ && getenv("ID2")) printf("--- ID2 seed %llu\n%s", sd, hl); } }
 if (bad && !ver) v(bad & ~othRb[L] ? 1 : 2, bad & ~othRb[L] ? "a step that hung runs again, nobody pressed R" : "runs again after R on another laptop", sd);
                  u64 ex = gSkip & ~know[L] & ~un & ~mayp[L]; if (ex && !ver && ids[L]) v(3, "skipped without reason", sd); 
                  if (ex && !ver && !ids[L]) { u64 all = 0; for (int i = 0; i < NL; i++) all |= know[i]; if (ex & ~all) v(4, "no-id laptop skips what nobody hung in", sd); } }
                int retry = 0; if (R && (gSkip & PICKSTEPS)) { gSkip &= BIT(27); retry = 1; rfl = 1; }
                for (int q = 0; q < 10; q++) { u32 s = st[q]; if (gSkip >> s & 1 || (ver == 2 && s > 30)) continue; tr |= BIT(s); ver == 2 ? run16(s) : ver == 1 ? ({ char z[5]; int k = 0; if (s > 9) z[k++] = '0' + s / 10; z[k++] = '0' + s % 10; z[k++] = '\r'; z[k++] = '\n'; z[k] = 0; topput(L"00-running.txt", z, 0); }) : running(s);
                    if (H_[L] >> s & 1) { cs = s; break; } did |= BIT(s); }
                if (!cs) { ver == 2 ? del_(L"00-running.txt") : norun(); if (retry) { ver == 0 ? skipsave(gSkip) : ver == 1 ? save17(gSkip, ~0ULL) : save16(gSkip, ~0ULL); } }
            } else { res = 1; crash(root_); lg("   POWER CUT after op %ld\n", ops); NODE *y = kid(l, "00-running.txt"); if (y && y->d) { y->d[y->l] = 0; u64 q = numbits((char *)y->d); int nm = strstr((char *)y->d, "laptop ") != 0, w = whose((char *)y->d); q &= tr; if (nm && ids[L] && w == 1) know[L] |= q; if (!nm || !ids[L] && 0) { un |= q; know[L] |= q; } } }
            cutat = -1;
            if (cs) { know[L] |= BIT(cs); othRb[L] &= ~BIT(cs); if (ver || !ids[L]) un |= BIT(cs); lg("   HANGS in %d\n", cs); }
             if (rfl && !cs) { if (res) mayp[L] |= did; else know[L] &= ~did; { if (!ids[L]) rn = 1; else ri = 1;  for (int i = 0; i < NL; i++) if (i != L) othRb[i] |= know[i]; } }      /* what R tried and passed */
            if (ver == 1 || ver == 2) { for (int i = 0; i < NL; i++) if (rfl && !cs && i != L) othRb[i] |= know[i]; for (int i = 0; i < NL; i++) un |= know[i] & BIT(0); }
            NODE *z = kid(l, "00-skip.txt"); lg("   list <"); for (u32 i = 0; z && i < z->l; i++) lg(z->d[i] == '\r' ? "" : z->d[i] == '\n' ? "|" : "%c", z->d[i]); z = kid(l, "00-running.txt"); lg("> running <"); for (u32 i = 0; z && i < z->l; i++) lg(z->d[i] == '\r' ? "" : z->d[i] == '\n' ? "|" : "%c", z->d[i]); lg(">\n");
            if (res) { /* a cut while an entry with a reason was in flight is judged later */ }
        }
    }
    printf("V1 runs again, no R anywhere: %d; V2 after R elsewhere or lost by 1.7: %d; V3 skipped without reason: %d; V4 %d; V2 with R only on a no-id laptop %d, only on laptops with an id %d, both %d, on a laptop with an id %d\n", cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], cnt[6], cnt[7], cnt[8]); return 0;
}
