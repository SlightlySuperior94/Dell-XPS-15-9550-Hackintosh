/* hist.c: random histories against the real replacing code (ld16a.inc, ld17r.inc, LaptopDump.c): dumps, power cuts at any write,
   a removal cut half way (the name is left, its clusters are free and the next file gets them), OpenCore's log written in between,
   full disks, write errors. python3 mk.py .. . ; gcc -fshort-wchar -w -O1 -U_FORTIFY_SOURCE -fno-builtin hist.c -o hist
   ./hist <first seed> <how many> <% of runs cut> <% that hang> [write errors in 1000]. The last two lines must be all 0 after "ruined" and
   "violations". -DNOJ=1 leaves the journal out: then newer files must get ruined, which shows that the model sees the fault. (host model: a FAT-like tree, power cut at any changing operation, write failures, full disk; the real code of ld16a / ld17r / LaptopDump.c */
#ifndef NOJ
#define NOJ 0
#endif
#define MOCK_MMIO
#define MOCK_MR
#include "ld16_t.h"
#include "ld_t.c"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>
#include <stdarg.h>
static u64 seed = 1; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (u32)(seed >> 11); }
static int verbose; static int nviol;
typedef struct N { char nm[256]; int dir, ro; u8 *d; u32 l, dl; struct N *k[256]; struct N *up; int foreign; int stale; struct N *al; } NODE;
/* a removal that was cut: the name is still there, its clusters are free (stale); the next file that grows gets them (al) */
static int rlog = 1, phase; static NODE *st_n[64]; static int nst, ruined, nstale, nalias, ndone; static NODE *cutn;
static void stadd(NODE *n) { n->stale = 1; n->al = 0; nstale++; if (nst < 64) st_n[nst++] = n; }
static void stgone(NODE *n) { for (int i = 0; i < nst; i++) { if (st_n[i] == n) { st_n[i] = st_n[--nst]; i--; } else if (st_n[i]->al == n) st_n[i]->al = 0; } }

typedef struct { FILEP p; NODE *n; u64 pos; int w; } H;
static NODE *root_; static u64 total_ = 200u << 20; static jmp_buf jb; static long ops, cutat = -1; static int failw; static u64 minfree = ~0ull;
int tolow_(int);
static int ci(const char *a, const char *b) { while (*a && tolow_(*a) == tolow_(*b)) a++, b++; return *a == *b; }
int tolow_(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static u64 used(NODE *n) { u64 s = n->dir ? 4096 : (n->l + 4095) & ~4095ull; if (n->dir) for (int i = 0; i < 256; i++) if (n->k[i]) s += used(n->k[i]); return s; }
static u64 freesp(void) { u64 u = used(root_); u64 f = u > total_ ? 0 : total_ - u; if (f < minfree) minfree = f; return f; }
static NODE *kid(NODE *d, const char *nm) { for (int i = 0; i < 256; i++) if (d->k[i] && ci(d->k[i]->nm, nm)) return d->k[i]; return 0; }
static NODE *mk_(NODE *d, const char *nm, int dir) { NODE *n = calloc(1, sizeof(NODE)); strncpy(n->nm, nm, 255); n->dir = dir; n->up = d; for (int i = 0; i < 256; i++) if (!d->k[i]) { d->k[i] = n; return n; } abort(); }
static void rmn(NODE *n) { if (n->stale && nst) { if (n->al) { ruined++; if (rlog) printf("RUINED %s by removing %s in %s, phase %d\n", n->al->nm, n->nm, n->up->nm, phase); n->al->l = 0; } else ndone++; } stgone(n); for (int i = 0; i < 256; i++) { if (n->up && n->up->k[i] == n) n->up->k[i] = 0; } for (int i = 0; i < 256; i++) if (n->dir && n->k[i]) rmn(n->k[i]); free(n->d); free(n); }
static void put(NODE *n, u64 pos, const void *b, u32 l) { if (pos + l > n->l) { if (!n->stale) for (int i = 0; i < nst; i++) if (!st_n[i]->al && st_n[i] != n) { st_n[i]->al = n; nalias++; } n->d = realloc(n->d, pos + l + 1); if (pos > n->l) memset(n->d + n->l, 0, pos - n->l); n->l = pos + l; } memcpy(n->d + pos, b, l); }
static void crash(NODE *n) { if (!n->dir && n->l != n->dl) { if (rnd() & 1) { if (n->dl < n->l) n->l = n->dl; } n->dl = n->l; } if (n->dir) for (int i = 0; i < 256; i++) if (n->k[i]) crash(n->k[i]); }
static void op(void) { if (++ops == cutat) longjmp(jb, 1); }
static void mkh(H *h, NODE *n);
static EFI_STATUS EFIAPI o_(FILEP *s, FILEP **o, const u16 *n, u64 m, u64 a) {
    H *h = (H *)s; NODE *c = h->n; char t[256]; int i = 0, j = 0; if (!c->dir) return 14;
    for (;; i++) { if (n[i] && n[i] != '\\') { t[j++] = (char)n[i]; continue; } t[j] = 0; int last = !n[i]; NODE *k = j ? kid(c, t) : c; j = 0;
        if (!k) { if (!last || m != MODE_CREATE) return 14; if (freesp() < 4096 && (a & ATTR_DIR)) return 11; op(); k = mk_(c, t, (a & ATTR_DIR) != 0); }
        else if (last && k->ro && (m & 2)) return 15;
        c = k; if (last) break; }
    H *x = calloc(1, sizeof(H)); mkh(x, c); *o = &x->p; return 0; }
static EFI_STATUS EFIAPI cl_(FILEP *s) { H *h = (H *)s; if (h->w) { op(); h->n->dl = h->n->l; } free(h); return 0; }
static EFI_STATUS EFIAPI de_(FILEP *s) { H *h = (H *)s; NODE *n = h->n; free(h); if (n->dir) for (int i = 0; i < 256; i++) if (n->k[i]) return 2; if (n->ro) return 2; if (n->stale && n->al && n->dir) return 2; cutn = n; op(); cutn = 0; rmn(n); return 0; }
static EFI_STATUS EFIAPI rd_(FILEP *s, UN *z, void *b) { H *h = (H *)s; NODE *n = h->n; if (n->stale && n->al) { if (n->dir) { if (*z < 100) return 0x8000000000000005ull; memset(b, 0, 80); ((u16 *)b)[40] = 'Q'; ((u16 *)b)[41] = 0; *z = 84; return h->pos++ > 40 ? (*z = 0, 0) : 0; } n = n->al; }
    if (n->dir) { if (*z < 1000) return 0x8000000000000005ull; while (h->pos < 258) { int i = (int)h->pos++; const char *nm = i == 0 ? "." : i == 1 ? ".." : n->k[i - 2] ? n->k[i - 2]->nm : 0; if (!nm || (i < 2 && n == root_)) continue; NODE *k = i < 2 ? n : n->k[i - 2];
            u64 *q = b; memset(b, 0, 80); q[1] = k->dir ? 0 : k->l; q[9] = k->dir ? 0x10 : k->ro ? 1 : 0x20; u16 *w = (u16 *)b + 40; int j = 0; for (; nm[j]; j++) w[j] = (u8)nm[j]; w[j] = 0; *z = 82 + 2 * j; return 0; } *z = 0; return 0; }
    u64 k = h->pos >= n->l ? 0 : n->l - h->pos; if (k > *z) k = *z; memcpy(b, n->d + h->pos, k); h->pos += k; *z = k; return 0; }
static EFI_STATUS EFIAPI wr_(FILEP *s, UN *z, const void *b) { H *h = (H *)s; NODE *n = h->n; op(); if (failw && (int)(rnd() % 1000) < failw) { *z = 0; return 7; }
    u64 e = h->pos + *z, add = e > n->l ? ((e + 4095) & ~4095ull) - ((n->l + 4095) & ~4095ull) : 0; if (add > freesp()) { *z = 0; return 11; } put(n, h->pos, b, (u32)*z); h->pos += *z; h->w = 1; freesp(); return 0; }
static EFI_STATUS EFIAPI sp_(FILEP *s, u64 p) { H *h = (H *)s; h->pos = p == ~0ull ? h->n->l : p; return 0; }
static EFI_STATUS EFIAPI gi_(FILEP *s, const EFI_GUID *g, UN *z, void *b) { H *h = (H *)s; u64 *q = b; if (g->a == fsinfo.a) { memset(b, 0, 64); q[2] = total_; q[3] = freesp(); return 0; } memset(b, 0, 100); q[1] = h->n->l; q[9] = h->n->dir ? 0x10 : 0x20; *z = 100; return 0; }
static EFI_STATUS EFIAPI si_(FILEP *s, const EFI_GUID *g, UN z, void *b) { H *h = (H *)s; if (((u64 *)b)[1] < h->n->l) cutn = h->n; op(); cutn = 0; if (h->n->stale) { if (h->n->al) { ruined++; printf("RUINED %s by emptying %s in %s, phase %d\n", h->n->al->nm, h->n->nm, h->n->up->nm, phase); h->n->al->l = 0; } else ndone++; stgone(h->n); h->n->stale = 0; h->n->al = 0; } h->n->l = (u32)((u64 *)b)[1]; h->n->dl = h->n->l; return 0; }
static EFI_STATUS EFIAPI fl_(FILEP *s) { H *h = (H *)s; op(); h->n->dl = h->n->l; return 0; }
static void mkh(H *h, NODE *n) { h->n = n; h->pos = 0; h->w = 0; FILEP *p = &h->p; *(void **)&p->Open = o_; *(void **)&p->Close = cl_; *(void **)&p->Delete = de_; *(void **)&p->Read = rd_; *(void **)&p->Write = wr_; *(void **)&p->Flush = fl_; *(void **)&p->SetPosition = sp_; *(void **)&p->GetInfo = gi_; *(void **)&p->SetInfo = si_; }
/* hardware */
static u32 cf; static u32 HB = 0x19108086, SS = 0x06E41028;
void outb(u16 p, u8 v) {} u8 inb(u16 p) { return 0xFF; } void outw16(u16 p, u16 v) {} u16 inw16(u16 p) { return 0xFFFF; } u64 tsc(void) { static u64 t; return t += 1000; }
void outl(u16 p, u32 v) { if (p == 0xCF8) cf = v; } u32 inl(u16 p) { return cf == 0x80000000u ? HB : cf == 0x8000002Cu ? SS : 0xFFFFFFFFu; }
int trap_test(void) { return 1; } int msr_try(u32 a, u32 *b, u32 *c) { *b = *c = 0; return 1; }
void rdmsr(u32 a, u32 *b, u32 *c) { *b = *c = 0; } void cpuid(u32 a, u32 b, u32 *r) { r[0] = r[1] = r[2] = r[3] = 0; }
u8 rr8(u64 a) { return 0xFF; } void rw8(u64 a, u8 v) {}
u32 rr(u64 a) { return 0xFFFFFFFFu; } u16 rr16(u64 a) { return 0xFFFF; } void rw(u64 a, u32 v) {} u32 mr32(u64 a) { return ~0u; } u8 mr8(u64 a) { return 0xFF; }
static EFI_STATUS EFIAPI wd(UN a, u64 b, UN c, u16 *d) { return 0; } static EFI_STATUS EFIAPI st_(UN n) { return 0; }
/* the chips: 2, 4 MB each; per run a few 64 KB blocks change */
#define CT 0x400000u
static u8 chipv[2][64]; static struct { u32 h[64]; } hist[2][400]; static int nhist[2];
static u8 cbyte(int c, u32 a) { u32 b = a >> 16; return (u8)(chipv[c][b] * 7 + b * 13 + c * 5 + (a >> 4)); }
static int crd(void *cx, u32 a, u32 n, u8 *out) { int c = *(int *)cx; for (u32 i = 0; i < n; i++) out[i] = cbyte(c, a + i); return 1; }
static u32 bh(const u8 *p) { return p[0] | p[0x100] << 8 | p[0x7777] << 16 | (u32)p[0xFFFF] << 24; }
static u32 fullok(const u8 *p) { u8 v0 = p[0]; for (u32 i = 0; i < 0x10000; i += 97) if (p[i] != (u8)(v0 + (i >> 4))) return 0; return 1; }
static void chiprec(int c) { static u8 t[0x10000]; for (int b = 0; b < 64; b++) { crd(&c, b << 16, 0x10000, t); hist[c][nhist[c]].h[b] = bh(t); } nhist[c]++; }
static const char *cn[2] = {"flash-spi.bin", "rom-top4m.bin"};
/* is there a whole image of chip c in folder d? 1 own, 2 by reference */
static NODE *ld(void) { return kid(root_, "LAPTOP-DUMP"); }
static int img(NODE *d, int c, int own) { NODE *f = kid(d, cn[c]); char sn[64]; sprintf(sn, "%s", cn[c]); strcpy(strchr(sn, '.') ? sn + strlen(sn) : sn, ""); char s2[64]; samename(s2, cn[c]); NODE *s = kid(d, s2); u32 h[64]; int ref = 0;
    if (f && f->l == CT) { int ok = 1; for (int b = 0; b < 64 && ok; b++) { ok = fullok(f->d + (b << 16)); h[b] = bh(f->d + (b << 16)); } if (ok) for (int i = 0; i < nhist[c]; i++) if (!memcmp(h, hist[c][i].h, 256)) return 1; }
    if (own || !s || !s->l) return 0;
    char fold[20]; s->d[s->l] = 0; char *q = strstr((char *)s->d, "LAPTOP-DUMP\\"); if (!q) return 0; memcpy(fold, q + 12, 15); fold[15] = 0; NODE *o = kid(ld(), fold); if (!o) return 0; f = kid(o, cn[c]); if (!f || f->l != CT) return 0;
    for (int b = 0; b < 64; b++) { char bn[64]; atname(bn, cn[c], b << 16); NODE *x = kid(d, bn); const u8 *p = x && x->l == 0x10000 ? x->d : f->d + (b << 16); if (!fullok(p)) return 0; h[b] = bh(p); } (void)ref;
    for (int i = 0; i < nhist[c]; i++) if (!memcmp(h, hist[c][i].h, 256)) return 2; return 0; }
static int isd(const char *n) { return strlen(n) == 15 && n[8] == '-'; }
static u32 keys(NODE *d) { u32 best = 0; for (int i = 0; i < 256; i++) if (d->k[i] && !strncmp(d->k[i]->nm, "media-keys", 10)) { NODE *f = d->k[i]; if (f->l < 13) continue; f->d[f->l] = 0; if (strstr((char *)f->d, "keyboard     ") && strstr((char *)f->d, "END-OF-KEYS") && f->l > best) best = f->l; } return best; }
typedef struct { u32 key; int chip[2]; int rank; int nskip; } ST;
static u32 fnv(const u8 *p, u32 l) { u32 h = 2166136261u; for (u32 i = 0; i < l; i++) h = (h ^ p[i]) * 16777619u; return h; }
static int curkeys; static int pressR; static int twochips = 1; static int extra; static long cut3;
static struct { char n[20]; int cnt; char f[60][48]; u32 h[60]; u64 skip; } man[400]; static int nman;     /* what each complete dump held */
static int whole(NODE *d, u64 *skip) { NODE *f = kid(d, "full-dump.txt"); if (!f || !f->l) return 0; f->d[f->l] = 0; int m = -1; for (int i = 0; i < nman; i++) if (!strcmp(man[i].n, d->nm)) m = i; if (m < 0) return -1; *skip = man[m].skip;
    for (int i = 0; i < man[m].cnt; i++) { NODE *k = kid(d, man[m].f[i]); if (!k || fnv(k->d, k->l) != man[m].h[i]) return -2; }
    for (int c = 0; c < 1 + twochips; c++) if (!(man[m].skip >> (25 + c) & 1) && !img(d, c, 0)) return -3; return 1; }
static void state(ST *s) { memset(s, 0, sizeof *s); s->nskip = 99; NODE *l = ld(); if (!l) return; for (int i = 0; i < 256; i++) { NODE *d = l->k[i]; if (!d || !d->dir || !isd(d->nm) || d->foreign) continue; u32 k = keys(d); if (k > s->key) s->key = k; for (int c = 0; c < 2; c++) if (img(d, c, 0)) s->chip[c] = 1; u64 sk = 0; int w = whole(d, &sk); if (w == 1) { int n = __builtin_popcountll(sk); s->rank = 1; if (n < s->nskip) s->nskip = n; } } }
static void show(void) { NODE *l = ld(); u64 sk; if (l) for (int i = 0; i < 256; i++) if (l->k[i]) { NODE *d = l->k[i]; if (!d->dir) { printf("      %s (%.*s)\n", d->nm, d->l > 30 ? 30 : d->l, d->d); continue; } int n = 0; for (int j = 0; j < 256; j++) n += d->k[j] != 0; printf("      %s files %d full %d whole %d kept %d keys %u chips %d %d same %d\n", d->nm, n, !!kid(d, "full-dump.txt"), whole(d, &sk), !!kid(d, "chip-kept.txt"), keys(d), img(d, 0, 0), img(d, 1, 0), !!kid(d, "flash-spi.same.txt")); } printf("      free %llu KB\n", freesp() >> 10); }
/* one start of the tool */
static BOOT_SERVICES BS_; static RUNTIME_SERVICES RS_; static SYSTEM_TABLE ST_;

static void reset(void) { gLost = 0; gBios = 0; gSumLen = 0; gChipLen = 0; len = 0; gSkip = 0; gRetry = 0; gStepNo = 0; gNOld = 0;  gNSm = 0; gMdLen = 0; gHeard = 0; gRm = 0; gJok = 0; gFree = 0; gDir = gTop = 0; gSame[0] = 0; }
static void blob(const char *n, u32 l, int v) { static u8 t[0x300000]; for (u32 i = 0; i < l; i++) t[i] = (u8)(i * 3 + v); fwrite_all(n, t, l); }
static void fsv(void) { fwrite_all("summary.txt", gSum, gSumLen); fwrite_all("chips.txt", gChip, gChipLen); }
static void manifest(const char *dn) { NODE *d = kid(ld(), dn); if (!d) return; int m = nman; for (int i = 0; i < nman; i++) if (!strcmp(man[i].n, dn)) m = i; if (m == nman) nman++; strcpy(man[m].n, dn); man[m].cnt = 0; man[m].skip = gSkip & PICKSTEPS; for (int i = 0; i < 256; i++) if (d->k[i] && !d->k[i]->dir && strncmp(d->k[i]->nm, "summary", 7) && strncmp(d->k[i]->nm, "chips", 5) && strncmp(d->k[i]->nm, "flash", 5) && strncmp(d->k[i]->nm, "rom-", 4) && strncmp(d->k[i]->nm, "full", 4) && strncmp(d->k[i]->nm, "00-", 3) && strncmp(d->k[i]->nm, "media-keys-", 11)) { strcpy(man[m].f[man[m].cnt], d->k[i]->nm); man[m].h[man[m].cnt++] = fnv(d->k[i]->d, d->k[i]->l); } }
/* an SMBIOS table of laptop number who: its own UUID (uu) and serial number, maker mk */
static u32 smtab_(u8 *t, int who, const char *mk, int uu) { memset(t, 0, 200); t[0] = 1; t[1] = 0x1B; t[4] = 1; t[7] = 2; for (int i = 0; i < 16; i++) t[8 + i] = uu ? (u8)(i * 11 + who * 37) : 0xFF; int n = 0x1B; n += sprintf((char *)t + n, "%s", mk) + 1; n += sprintf((char *)t + n, "SER%04dNR", who * 7) + 2; t[n] = 127; t[n + 1] = 4; return n + 6; }
static u32 idof(int who, int uu) { u8 t[256]; u32 n = smtab_(t, who, "Dell Inc.", uu); gNPriv = gNUu = gMe = 0; smpriv(t, n, 0); smid(t, n); return gMe; }
static int oldst;     /* 1: this start is 1.6.x: no laptop id in summary.txt, the SMBIOS table is written as it is */
static int run(const char *dn) {      /* the lines of efi_main around the steps, unchanged in order */
    static H rh; FILEP *root = &rh.p, *top = 0; u16 wdn[20]; phase = 0; reset(); mkh(&rh, root_);
    ST_.BS = &BS_; ST_.RT = &RS_; BS_.f[29] = (void *)wd; gST = &ST_; gStall = (STALL)st_; con = 0;
    strcpy(gDn, dn); for (int i = 0; i < 16; i++) wdn[i] = (u8)dn[i];
    if (!root->Open(root, &gTop, L"LAPTOP-DUMP", MODE_RW, 0)) { phase = 1; int ok = NOJ ? 1 : rmresume(); if (ok) oldspace(); gTop->Close(gTop); phase = 2; if (!ok) { gTop = 0; return 9; } }
    gTop = 0;
    if (!fitsk(root, 0, 8u << 20, 1)) return 2;
    if (root->Open(root, &top, L"LAPTOP-DUMP", MODE_CREATE, ATTR_DIR) || top->Open(top, &gDir, wdn, MODE_CREATE, ATTR_DIR)) return 3;
    { FILEP *a = 0; if (!gDir->Open(gDir, &a, L"acpi", MODE_CREATE, ATTR_DIR)) a->Close(a); }
    gTop = top; oldlist(); skipload(); if (!there(L"00-removing.txt")) { rmsay("Nothing is being removed.\r\n", 27); rmdone(); } sum("LaptopDump 1.7\r\n"); if (!oldst) { char me[19]; idline(me); sum("This laptop"); char z[20]; memcpy(z, me, 18); z[18] = 0; sum(z); }
    if ((gSkip & PICKSTEPS) && pressR) { gSkip &= BIT(27); gRetry = 1; }
    if (step("1/43 ACPI")) { blob("acpi\\01-XSDT-TEST.aml", 5000, 1); }
    if (step("3/43 SMBIOS")) { static u8 t[256]; u32 n = smtab_(t, 1, "Dell Inc.", 1); if (!oldst) { smpriv(t, n, 1); privblank(t, n); } fwrite_all("smbios-bios.bin", t, n); }
    if (step("4/43 PCI")) { char t[90]; sprintf(t, "PCI: 008 functions; host bridge %04x:%04x subsystem %04x:%04x\r\n", HB & 0xffff, HB >> 16, SS & 0xffff, SS >> 16); sum(t); blob("pci.txt", 9000, 2); }
    fsv();
    if (step("12/43 EC")) blob("ec-1.bin", 256, 3);
    fsv();
    if (step("20/43 keys")) { static char k[20000]; int n = 0; n += sprintf(k, "PS/2\r\n"); for (int i = 0; i < curkeys; i++) n += sprintf(k + n, "0.12  keyboard     3c\r\n"); n += sprintf(k + n, "END-OF-KEYS"); fwrite_all("media-keys.txt", k, n); gHeard = curkeys; }
    fsv();
    if (step("25/43 SPI")) { int c = 0; chipsave(cn[0], crd, &c, CT); fsv(); }
    if (step("26/43 BIOS")) { if (twochips) { int c = 1; chipsave(cn[1], crd, &c, CT); } fsv(); }
    if (step("36/43 forms")) { blob("hii.bin", 0x200000 + extra, 4); fsv(); }
    if (step("43/43 GPIO")) blob("gpio.txt", 30000, 5);
    norun();
    if (gRetry) skipsave(gSkip);
    fsv();
    ps(gLost ? "Run of LaptopDump " VER ", but a file is missing or cut short: see summary.txt. Steps skipped because they stopped the machine before:"
             : "Complete run of LaptopDump " VER ". Steps skipped because they stopped the machine before:");
    for (u32 i = 1; i < NSTEP; i++) if (i != 27 && (gSkip >> i & 1)) { pc(' '); dec(i); }
    if (!(gSkip & PICKSTEPS)) ps(" none");
    nl();
    if (gLost) { flush("partial-dump.txt"); sum("Not every file could be written: this dump is not complete\r\n"); }
    else { manifest(dn); if (!flush("full-dump.txt")) newdrop("full-dump.txt"); else { phase = 3; if (cut3) cutat = ops + cut3; replaceold(gHeard); phase = 4; } }
    fsv(); step("Done");
    return gLost;
}
static char log_[8000]; static int nl_; static void L_(const char *f, ...) { va_list a; va_start(a, f); nl_ += vsnprintf(log_ + nl_, sizeof(log_) - nl_, f, a); va_end(a); }
static int seen_[16]; static int maxshow = 3;
static void viol(int t, const char *w, u64 sd) { nviol++; if (seen_[t]++ < maxshow) { printf("VIOLATION %s, seed %llu, phase %d\n%s", w, sd, phase, log_); show(); } }
static int logbad;
static void fresh(u64 tot, u64 fill) { nst = 0; if (root_) { int q[4] = {ruined, ndone, nstale, nalias}; rlog = 0; for (int i = 0; root_ && i < 256; i++) if (root_->k[i] && root_->k[i]->foreign == 7 && !root_->k[i]->l) logbad++; rmn(root_); rlog = 1; ruined = q[0]; ndone = q[1]; nstale = q[2]; nalias = q[3]; nst = 0; } root_ = calloc(1, sizeof(NODE)); root_->dir = 1; total_ = tot; NODE *f = mk_(root_, "filler.bin", 0); static u8 z[1]; (void)z; f->d = calloc(1, fill + 1); f->l = f->dl = fill; nhist[0] = nhist[1] = 0; nman = 0; memset(chipv, 0, sizeof chipv); minfree = ~0ull; }
static NODE *addf(NODE *d, const char *n, const char *t) { NODE *f = mk_(d, n, 0); put(f, 0, t, strlen(t)); f->dl = f->l; return f; }
static void mutate(int n) { for (int c = 0; c < 2; c++) { for (int i = 0; i < n; i++) chipv[c][rnd() % 64]++; chiprec(c); } }
static int lowstart;
static u32 nlog;
static const char *jnow(void) { NODE *l = kid(root_, "LAPTOP-DUMP"), *j = l ? kid(l, "00-removing.txt") : 0; return j && j->d ? (char *)j->d : "(none)"; } int main(int argc, char **argv) {
    u64 s0 = argc > 1 ? strtoull(argv[1], 0, 0) : 1, cnt = argc > 2 ? strtoull(argv[2], 0, 0) : 100; int cuts = argc > 3 ? atoi(argv[3]) : 40, hang = argc > 4 ? atoi(argv[4]) : 20, wf = argc > 5 ? atoi(argv[5]) : 0; if (argc > 6) maxshow = atoi(argv[6]);
    for (u64 sd = s0; sd < s0 + cnt; sd++) {
        seed = sd * 0x9E3779B97F4A7C15ull | 1; for (int i = 0; i < 8; i++) rnd(); nl_ = 0; log_[0] = 0;
        u64 tot = 209u << 20, fr = (u64)(14 + rnd() % 70) << 20; if (rnd() % 8 == 0 && wf) lowstart = 1; else lowstart = 0; fresh(tot, tot - fr); twochips = rnd() % 3 == 0; L_("  free at first %llu MB, chips %d\n", fr >> 20, 1 + twochips);
        NODE *l = mk_(root_, "LAPTOP-DUMP", 1); NODE *o = mk_(l, "20250101-000000", 1); o->foreign = 1; addf(o, "summary.txt", "PCI: 008 functions; host bridge 8086:2a00 subsystem 1025:0121\r\n"); addf(o, "full-dump.txt", "none"); NODE *n = mk_(l, "my-notes", 1); n->foreign = 1; addf(n, "a.txt", "x");
        (void)idof(1, 1); NODE *o2 = mk_(l, "20250101-000001", 1), *o3 = mk_(l, "20250101-000002", 1); o2->foreign = o3->foreign = 1;      /* 1.6.x dumps of a second laptop of this model: one with its table, one without */
        for (int i = 0; i < 2; i++) { NODE *x = i ? o3 : o2; addf(x, "summary.txt", "LaptopDump 1.6.2\r\nPCI: 008 functions; host bridge 8086:1910 subsystem 1028:06e4\r\n"); addf(x, "full-dump.txt", "LaptopDump 1.6.2, before: none"); if (!i) { NODE *b = mk_(x, "smbios-bios.bin", 0); static u8 t[256]; u32 z = smtab_(t, 2, "Dell Inc.", 1); put(b, 0, t, z); b->dl = b->l; } }
        u64 fo = used(o) + used(n) + used(o2) + used(o3); int notes = 0, olds = rnd() % 5, locked = rnd() % 8 ? 99 : rnd() % 6, guest = 0;
        u32 t = 100000; int runs = 3 + rnd() % 6; chiprec(0); chiprec(1);
        for (int r = 0; r < runs; r++) {
            char dn[20]; t += 100 + rnd() % 900; if (rnd() % 12 == 0) t -= 3000; sprintf(dn, "20261223-%06u", t); if (kid(l, dn)) continue;
            mutate(rnd() % 6 ? rnd() % 4 : 20); curkeys = rnd() % 3 ? rnd() % 60 : 0; pressR = rnd() % 4 == 0; failw = wf && rnd() % 3 == 0 ? wf : 0; oldst = r < olds;
            if (rnd() % 4 == 0) { NODE *z[256]; int q = 0; for (int i = 0; i < 256; i++) if (l->k[i] && l->k[i]->dir && !l->k[i]->foreign && isd(l->k[i]->nm) && !l->k[i]->stale && !kid(l->k[i], "my-notes.txt")) z[q++] = l->k[i]; if (q) { addf(z[rnd() % q], "my-notes.txt", "mine"); notes++; } }      /* the owner's own file in a dump */
            if (r >= locked) { NODE *z = kid(l, "00-removing.txt"); if (z) z->ro = 1; }
            if (rnd() % 6 == 0) { NODE *z = kid(l, "00-running.txt"); if (!z) z = mk_(l, "00-running.txt", 0); if (!z->l || strstr((char *)z->d, "No step")) { z->l = 0; put(z, 0, "36 laptop abca\r\n", 16); z->dl = z->l; guest = 1; } }      /* another laptop stopped in step 36 */
            ST b, a; if (lowstart && r == 2) { u64 q = freesp(); NODE *z = mk_(root_, "more.bin", 0); u32 n = (u32)(q > 4096 ? (q - 4096 * (rnd() % 3)) & ~4095ull : 0); z->d = calloc(1, n + 1); z->l = z->dl = n; minfree = ~0ull; } state(&b); ops = 0; long c = -1; int x = rnd() % 100;
            if (x < cuts) c = rnd() % 5 == 0 ? 1 + rnd() % 60 : rnd() % 3 ? 100 + rnd() % 400 : 1 + rnd() % 900; cut3 = 0; if (c > 0) { int y = rnd() % 10; if (y < 8) { c = -1; cut3 = 1 + rnd() % (rnd() % 2 ? 70 : 400); } else if (y < 9) c = 1 + rnd() % 60; else c = 1 + rnd() % 320; } cutat = c; phase = 0;
            int res = -1; int cut = 0; if (!setjmp(jb)) res = run(dn); else { cut = 1; crash(root_); if (cutn && (cutn->dir || cutn->l) && rnd() % 4) { stadd(cutn); printf("STALE %s in %s seed %llu phase %d; journal %.60s\n", cutn->nm, cutn->up->nm, sd, phase, jnow()); } cutn = 0; if (rnd() % 3 == 0) { char ln[40]; sprintf(ln, "opencore-%u.txt", nlog++); NODE *g = addf(root_, ln, "00:000 00:000 OC: Starting OpenCore"); g->foreign = 7; } }
            cutat = -1; failw = 0; state(&a);
            L_("  run %d %s keys %d R %d: %s phase %d op %ld lost %d | keys %u->%u chip %d%d->%d%d complete %d->%d skipped %d->%d free %llu MB\n", r, dn, curkeys, pressR, cut ? "CUT" : "end", phase, ops, res, b.key, a.key, b.chip[0], b.chip[1], a.chip[0], a.chip[1], b.rank, a.rank, b.nskip, a.nskip, freesp() >> 20);
            if (a.key < b.key) viol(1, "keys lost", sd); if ((b.chip[0] || b.chip[1]) && !(a.chip[0] || a.chip[1]))     /* one BIOS chip, read two ways, same size here */
                viol(phase < 3 ? 2 : 3, phase < 3 ? "chip copy lost before the new dump is complete" : "chip copy lost at the end", sd);
            if (b.rank && !a.rank) viol(phase < 3 ? 4 : 5, "no complete dump left", sd); else if (b.rank && a.nskip > b.nskip) viol(phase < 3 ? 6 : 7, "better dump replaced by one with more steps skipped", sd);
            if (!cut) { NODE *q = kid(l, "00-removing.txt"); for (u32 i = 512; q && i + 14 < q->l; i++) if (!memcmp(q->d + i, "Leave alone: ", 13)) { char w[200]; int k = 0; for (i += 13; q->d[i] != '\r' && k < 199; i++) w[k++] = q->d[i]; w[k] = 0; NODE *f = l; for (char *p = strtok(w, "\\"); f && p; p = strtok(0, "\\")) f = kid(f, p); if (f && !f->dir && !f->stale && !f->l) viol(10, "an empty file is on the list of names to leave alone", sd); } }
            if (used(o) + used(n) + used(o2) + used(o3) != fo) viol(8, "foreign", sd);
            { int c = 0; for (int i = 0; i < 256; i++) if (l->k[i] && l->k[i]->dir && kid(l->k[i], "my-notes.txt")) c++; if (c != notes) { viol(11, "the owner's own file is gone", sd); notes = c; } }
            if (guest) { NODE *z = kid(l, "00-skip.txt"), *y = kid(l, "00-running.txt"); if (z && !z->d) z = 0; if (y && !y->d) y = 0; if (z) z->d[z->l] = 0; if (y) y->d[y->l] = 0; if (!(z && strstr((char *)z->d, "36 laptop abca")) && !(y && strstr((char *)y->d, "36 laptop abca")) && !cut) { viol(12, "another laptop's skipped step is lost", sd); guest = 0; } if (!cut && gMe && gSkip >> 36 & 1 && z) { char own[20]; stepline(own, 36, 1); own[strlen(own) - 2] = 0; if (!strstr((char *)z->d, own)) viol(13, "another laptop's step is skipped here", sd); } }
 if (minfree < (3u << 19) && !(lowstart && r >= 2)) viol(9, "partition filled", sd);
            if (nl_ > 7000) break;
        }
    }
    if (cnt == 1) { printf("%s", log_); show(); }
    for (int i = 0; root_ && i < 256; i++) if (root_->k[i] && root_->k[i]->foreign == 7 && !root_->k[i]->l) logbad++;
    printf("stale names %d, removed safely %d, space taken by something newer %d, newer files ruined %d, logs ruined %d\n", nstale, ndone, nalias, ruined, logbad);
    printf("violations: keys %d, chip early %d, chip at end %d, complete early %d end %d, worse early %d end %d, foreign %d, full %d, empty file listed %d, own file gone %d, other laptop's step lost %d, or taken %d\n", seen_[1], seen_[2], seen_[3], seen_[4], seen_[5], seen_[6], seen_[7], seen_[8], seen_[9], seen_[10], seen_[11], seen_[12], seen_[13]); return 0; }

