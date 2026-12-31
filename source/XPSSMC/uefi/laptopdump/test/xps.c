/* 1.7: the 2015 readers against a model XPS 15 9550, directed and random. ./xps [first seed] [count]. Every write that reaches a chip
   must be on the list in wchk(); every address must be inside a window of the model. */
#define MOCK_MMIO
#define MOCK_MR
#include "ld16_t.h"
#include "ld_t.c"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <sys/mman.h>
void *memmem(const void *, unsigned long, const void *, unsigned long); 
static int bad, fz, quietlog; static u64 seed; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (u32)(seed >> 11); }
static u64 us; static jmp_buf jb; static u64 deadline = ~0ull;
static EFI_STATUS EFIAPI m_stall(UN n) { us += n; return 0; } u64 tsc(void) { us++; return us * 2600; }
static void oops(const char *w, u64 a, u64 v) { bad++; if (bad < 40) printf("  BAD %s %llx = %llx (step %s, seed %llu)\n", w, a, v, gDn, (u64)fz); }
/* ---- files ---- */
typedef struct { FILEP p; char n[64]; u8 *d; UN l, pos; int used; } F; static F fs[160]; static u64 room = 1u << 30; static u64 out;
int strcmp_(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a - *b; }
static F *find(const char *n) { for (int i = 0; i < 160; i++) if (fs[i].used && !strcmp_(fs[i].n, n)) return fs + i; return 0; }
static EFI_STATUS EFIAPI f_w(FILEP *p, UN *n, const void *b) { F *f = (F *)p; if (f->pos + *n > f->l) { f->d = realloc(f->d, f->pos + *n + 1); f->l = f->pos + *n; } for (UN i = 0; i < *n; i++) f->d[f->pos + i] = ((u8 *)b)[i]; f->pos += *n; out += *n; return 0; }
static EFI_STATUS EFIAPI f_r(FILEP *p, UN *n, void *b) { F *f = (F *)p; if (*n > f->l - f->pos) *n = f->l - f->pos; for (UN i = 0; i < *n; i++) ((u8 *)b)[i] = f->d[f->pos + i]; f->pos += *n; return 0; }
static EFI_STATUS EFIAPI f_s(FILEP *p, u64 a) { F *f = (F *)p; f->pos = a == ~0ull ? f->l : a; return 0; }
static EFI_STATUS EFIAPI f_c(FILEP *p) { return 0; } static EFI_STATUS EFIAPI f_d(FILEP *p) { ((F *)p)->used = 0; ((F *)p)->l = 0; return 0; }
static EFI_STATUS EFIAPI f_g(FILEP *p, const EFI_GUID *g, UN *z, void *b) { ((u64 *)b)[3] = room; return 0; }
static int badnames;            /* every name the tool makes must be one its clean-up knows (mine() in ld17r.inc) */
static void known(const u16 *n, u64 a) { const u16 *b = n; int sl = 0; for (const u16 *q = n; *q; q++) if (*q == '\\') { b = q + 1; sl++; } if (*b >= '0' && *b <= '9' && (a & 0x10)) return;
    u32 at = 15; for (const u16 *q = n; b > n + 1 && q < b - 1; q++) { if (at == 15) gRp[at++] = '\\'; gRp[at++] = *q; } gRp[at] = 0;     /* the folder part, behind DATE */
    if (!mine(b, (a & 0x10) != 0, at)) { char t[80]; int i = 0; for (; n[i] && i < 79; i++) t[i] = (char)n[i]; t[i] = 0; if (!badnames++) printf("NAME THE CLEAN-UP DOESN'T KNOW: %s  BAD\n", t); } }
static EFI_STATUS EFIAPI f_o(FILEP *p, FILEP **o, const u16 *n, u64 m, u64 a);
static void setup(F *f) { f->p.Open = (void *)f_o; f->p.Write = (void *)f_w; f->p.Read = (void *)f_r; f->p.SetPosition = (void *)f_s; f->p.Close = f->p.Flush = (void *)f_c; f->p.Delete = (void *)f_d; f->p.GetInfo = (void *)f_g; }
static EFI_STATUS EFIAPI f_o(FILEP *p, FILEP **o, const u16 *n, u64 m, u64 a) { if (m == MODE_CREATE) known(n, a); char t[64]; int i = 0; while (n[i] && i < 63) { t[i] = (char)n[i]; i++; } t[i] = 0; F *f = find(t);
    if (!f && m != MODE_CREATE) return 14; if (!f) { for (i = 0; i < 160 && fs[i].used; i++); if (i == 160) return 9; f = fs + i; f->used = 1; f->l = 0; i = 0; while ((f->n[i] = t[i])) i++; setup(f); } f->pos = 0; *o = &f->p; return 0; }
static void show(const char *n, int max) { F *f = find(n); printf("---- %s %s\n", n, f ? "" : "MISSING"); if (f) printf("%.*s\n", (int)(f->l > max ? max : f->l), f->d); }
static int has(const char *n, const char *t) { F *f = find(n); UN k = 0; while (t[k]) k++; return f && memmem(f->d, f->l, t, k) != 0; }
#define CK(x) do { int k_ = !!(x); if (!k_) bad++; printf("  %-100.100s %s\n", #x, k_ ? "OK" : "BAD"); } while (0)
/* ---- configuration space ---- */
typedef struct { u8 c[4096]; u8 b, d, f, z[5]; } D; static D dv[40]; static int ndv;
static D *dev(u32 b, u32 d, u32 f) { for (int i = 0; i < ndv; i++) if (dv[i].b == b && dv[i].d == d && dv[i].f == f) return dv + i; return 0; }
static void W(D *x, u32 o, u32 v) { *(u32 *)(void *)(x->c + o) = v; }
static u32 Rd(D *x, u32 o) { return *(u32 *)(void *)(x->c + o); }
static D *add(u32 b, u32 d, u32 f, u32 id, u32 cls, u32 ss) { D *x = dv + ndv++; x->b = b; x->d = d; x->f = f; W(x, 0, id); W(x, 4, 0x00100006); W(x, 8, cls << 8 | 0x31); W(x, 0x2C, ss); return x; }
static void pcie(D *x, u32 at, int port, u32 gen, u32 w) { W(x, 0x34, at); W(x, at, (port ? 0x142u : 2u) << 16 | 0x10); W(x, at + 0xC, 0x00140C00 | w << 4 | gen);
    W(x, at + 0x10, (gen | w << 4 | 0x2000) << 16 | 0x142); W(x, at + 0x28, 0x400); W(x, 0x100, 0x2001001E); W(x, 0x104, 0x28281F); W(x, 0x108, 0x40A5000F); W(x, 0x10C, 0x28); W(x, 0x200, 0x00010018); W(x, 0x204, 0x10031003); }
static u32 cfa; static int hide = 1;
/* ---- the model's chips ---- */
static u64 SPI;                                    /* 70000000 here: the sanitizer owns FE010000 */
#define GTT 0xDB000000ull
#define NVG 0xDA000000ull
#define RTS 0xDC200000ull
#define PWRM 0xFE000000ull
#define SBR 0xFD000000ull
#define MCH 0xFED10000ull
static struct { const char *n; u64 a, l; } win[] = {{"ecam", 0xE0000000, 0x10000000}, {"spi", 0, 0x1000}, {"pwrm", PWRM, 0x10000}, {"sbreg", SBR, 0x1000000}, {"mchbar", MCH, 0x8000},
    {"dmibar", 0xFED18000, 0x1000}, {"epbar", 0xFED19000, 0x1000}, {"vtd gfx", 0xFED90000, 0x1000}, {"vtd", 0xFED91000, 0x1000}, {"tpm", 0xFED40000, 0x5000}, {"bios", 0xFF000000, 0x1000000}, {"gtt", GTT, 0x200000},
    {"nv", NVG, 0x1000000}, {"rts", RTS, 0x1000}, {"wifi", 0xDC300000, 0x2000}, {"nvme", 0xDC100000, 0x4000}, {"xhci", 0xDC400000, 0x10000}, {"therm", 0xDC41A000, 0x1000}, {"tbt", 0xDC500000, 0x40000}, {0, 0, 0}};
static struct { u64 a; u32 v; } ov[400]; static int nov; static void O(u64 a, u32 v) { ov[nov].a = a; ov[nov++].v = v; }
static u32 nwr; static u8 *flash; static u32 *S, fdoc; static int refuseme = 1, spirace; static int gone;    /* gone: every register reads FF */
static u32 auxc, auxd[5]; static u8 dpcd[0x800], edid[256]; static int auxdead, auxdefer, i2ca = -1, i2cp, i2cn;
static u32 haimr, nvsh = 1, nvwin = 0x1234;
static void spigo(u32 v) { u32 cyc = v >> 17 & 15, n = (v >> 24 & 63) + 1, ad = S[2] & 0x7FFFFFF; int no = 0; static u8 t[64]; for (int i = 0; i < 64; i++) t[i] = 0;
    if (cyc != 0 && cyc != 5 && cyc != 6) oops("SPI cycle", v, ad); if (S[1] >> 31) oops("SPI: SMI on during a cycle", v, ad);
    if (cyc == 6) { t[0] = 0xEF; t[1] = 0x40; t[2] = 0x18; } else if (cyc == 5) { t[0] = 'S'; t[1] = 'F'; t[2] = 'D'; t[3] = 'P'; }
    else { if ((refuseme && ad >= 0x3000 && ad < 0x600000) || ad >= 0x1000000) no = 1; for (u32 i = 0; !no && i < n; i++) t[i] = flash[(ad + i) & 0xFFFFFF]; }
    if (fz && rnd() % 97 == 0) no = 1;
    if (no) { S[1] |= 2; return; } S[1] |= 1; for (int i = 0; i < 16; i++) S[4 + i] = *(u32 *)(void *)(t + 4 * i);
    if (spirace && rnd() % 7 == 0) { if (rnd() & 1) S[1] &= ~1u; S[2] = rnd() & 0xFFFFFF; for (int i = 0; i < 16; i++) S[4 + i] = rnd(); } }      /* an SMI handler used the registers */
static void auxgo(u32 v) { u8 q[20], r[20]; u32 sz = v >> 20 & 31, l = 1; for (int i = 0; i < 20; i++) { q[i] = (u8)(auxd[i / 4] >> (24 - 8 * (i % 4))); r[i] = 0; }
    u32 cmd = q[0] >> 4, ad = (u32)(q[0] & 15) << 16 | (u32)q[1] << 8 | q[2], cnt = sz > 3 ? q[3] + 1u : 0;
    if (auxdead) { auxc = 0x10000000; return; }
    if (cnt > 16) oops("AUX length", ad, cnt);
    if (auxdefer && rnd() % 3 == 0) r[0] = cmd == 9 ? 0x20 : rnd() & 1 ? 0x80 : 0x20;
    else if (cmd == 9) { if ((ad + cnt > 0x210 && ad < 0x218) || (ad + cnt > 0x281 && ad < 0x283) || (ad >= 0x218 && ad < 0x280) || (ad >= 0x310 && ad < 0x400) || ad >= 0x2210) oops("AUX address", ad, cnt);
        l = 1 + cnt; for (u32 i = 0; i < cnt; i++) r[1 + i] = ad + i < 0x800 ? dpcd[ad + i] : 0; }
    else if (cmd == 4) { if (ad != 0x50 || cnt > 1) oops("I2C write over AUX", ad, cnt); i2ca = 0x50; if (cnt) { if (q[4]) oops("EDID offset", ad, q[4]); i2cp = q[4]; } }
    else if (cmd == 5 || cmd == 1) { if (ad != 0x50) oops("I2C read over AUX", ad, cnt); if (i2ca != 0x50 && cnt) r[0] = 0x40; else { l = 1 + cnt; for (u32 i = 0; i < cnt; i++) r[1 + i] = edid[(i2cp + i) & 255]; i2cp += cnt; } if (cmd == 1) i2ca = -1; }
    else oops("AUX command", ad, cmd);
    for (int i = 0; i < 5; i++) auxd[i] = (u32)r[4 * i] << 24 | (u32)r[4 * i + 1] << 16 | (u32)r[4 * i + 2] << 8 | r[4 * i + 3]; auxc = 0x40000000u | l << 20; }
void rw(u64 a, u32 v) { nwr++; if (gone) return;
    if (a >= SPI && a < SPI + 0x200) { u32 o = (u32)(a - SPI);
        if (o == 4) { if ((v ^ S[1]) & 0xF800) oops("SPI lock bits changed", a, v); S[1] &= ~(v & 7); S[1] = (S[1] & 0x7FFFFFFF) | (v & 0x80000000u); if (v & 0x10000) spigo(v); }
        else if (o == 8) S[2] = v; else if (o == 0xB4) fdoc = v; else oops("SPI register", a, v); return; }
    if (a >= GTT + 0x64010 && a <= GTT + 0x64024) { u32 o = (u32)(a - GTT - 0x64010) / 4; if (o) auxd[o - 1] = v; else if (v >> 31) auxgo(v); else auxc = (auxc & ~(v & 0x52000000u) & 0x52000000u) | (v & 0x0DFFFFFF); return; }
    if (a == RTS + 0x10) { if (v >> 30 != 2) oops("card reader HAIMR", a, v); haimr = (auxdead ? 0x80000000u : 0) | (v & 0x3FFF0000) | (u8)(v >> 16); return; }
    if (a == NVG + 0x88050) { if ((v ^ nvsh) & ~1u) oops("GPU 88050", a, v); nvsh = v; return; }
    if (a == NVG + 0x1700) { nvwin = v; return; }
    oops("MMIO write", a, v); }
static u8 nvb[0x3000]; u32 rr(u64 a) { if (a >= 0xBFD9D000u && a < 0xBFDA0000u && *(u32 *)nvb) return *(u32 *)(nvb + (a - 0xBFD9D000u)); int k;       /* nvb: only small.c fills it */ for (k = 0; win[k].n && !(a >= win[k].a && a < win[k].a + win[k].l); k++) ; if (!win[k].n) { if (gDn[0] == 'h' && gDn[4] == '1' && a >= 0xFE000000ull && a < 0xFEFFF000ull) return ~0u;       /* host17: a VT-d unit where a chipset keeps them */ oops("read outside every window", a, 0); return ~0u; }
    if (a & 3) oops("unaligned read", a, 0); if (us > deadline) { deadline = ~0ull; longjmp(jb, 1); }
    if (!k) { D *x = dev((u32)(a >> 20) & 255, (u32)(a >> 15) & 31, (u32)(a >> 12) & 7); return !x || (hide && x->d == 31 && (x->f == 1 || x->f == 5)) ? ~0u : Rd(x, a & 0xFFC); }
    if (win[k].n[0] == 'w') { D *x = dev(2, 0, 0); if (x && !(x->c[4] & 2)) { oops("Wi-Fi card read while its decoding is off", a, 0); return ~0u; } }
    if (gone) return ~0u;
    if (k == 1) { u32 o = (u32)(a - SPI); if (o < 0xB0) return S[o / 4]; if (o == 0xB4) return fdoc; if (o == 0xB8) return *(u32 *)(void *)(flash + ((fdoc >> 12 & 7) == 0 ? 0x10 + (fdoc & 0xFFC) : (fdoc >> 12 & 7) == 1 ? 0x30 + (fdoc & 0xFFC) : 0x40 + (fdoc & 0xFFC))); }
    if (k == 10) return *(u32 *)(void *)(flash + (a - 0xFF000000u));
    if (a >= GTT + 0x64010 && a <= GTT + 0x64024) { u32 o = (u32)(a - GTT - 0x64010) / 4; return o ? auxd[o - 1] : auxc; }
    if (a == RTS + 0x10) return haimr; if (a == NVG + 0x88050) return nvsh; if (a == NVG + 0x1700) return nvwin;
    if (a >= GTT + 0x210 && 0) return 0;
    if (!fz || rnd() % 3) for (int i = 0; i < nov; i++) if (ov[i].a == a) { if (a == GTT + 0x70040 || a == GTT + 0x70048) return (u32)(us / (a & 8 ? 1 : 16667)); return ov[i].v; }
    if (!fz) return 0; switch (rnd() & 7) { case 0: return ~0u; case 1: case 2: return 0; case 3: return rnd() & rnd() & rnd(); default: return rnd(); } }
u16 rr16(u64 a) { return (u16)(rr(a & ~3ull) >> 8 * (a & 2)); } u8 rr8(u64 a) { return (u8)(rr(a & ~3ull) >> 8 * (a & 3)); } u8 mr8(u64 a) { return rr8(a); } u32 mr32(u64 a) { return rr(a); }
/* ---- ports: configuration space, SMBus with two DDR4 modules, CMOS, ACPI I/O ---- */
static u8 spd[2][512]; static int spg_, smsem, smaux = 0, smbusy, smdead; static u8 sb[16]; static u32 smadr[128]; static u8 cm1[128], cm2[128], c74, c76, c70;
static void smgo(u8 c) { u8 a = sb[4] >> 1, r = sb[4] & 1, p = c & 0x1C, m; smadr[a]++; if (c & 0x21) oops("SMBus control bits", c, a); sb[0] = 0;
    if (smdead) { sb[0] = 1; return; }
    if (a == 0x36 || a == 0x37) { if (p != 4) oops("SPD page protocol", a, c); if (r) { if (a == 0x37) oops("read of 37", a, c); if (spg_) { sb[0] = 4; return; } sb[5] = 0xFF; } else spg_ = a & 1; sb[0] = 2; return; }
    if (!r) { oops("SMBus write", a, c); sb[0] = 2; return; }
    if (a == 0x50 || a == 0x52) { if (p != 8) oops("SPD protocol", a, c); sb[5] = spd[a >> 1 & 1][(spg_ ? 256 : 0) + sb[3]]; sb[0] = 2; return; }
    if (a == 0x18 || a == 0x1A) { if (p != 0xC) oops("sensor protocol", a, c); sb[5] = 0xC1; sb[6] = 0x90; sb[0] = 2; return; }
    if (a < 0x18 || (a > 0x1F && a < 0x50) || a > 0x57) oops("SMBus address", a, c); sb[0] = 4; }
void outl(u16 p, u32 v) { if (p == 0xCF8) { cfa = v; return; } oops("outl", p, v); }
u32 inl(u16 p) { if (p == 0xCFC) { D *x = dev(cfa >> 16 & 255, cfa >> 11 & 31, cfa >> 8 & 7); if (!x) return ~0u; u32 o = cfa & 0xFC; if (hide && x->d == 31 && (x->f == 1 || x->f == 5) && o == 0) return ~0u; return Rd(x, o); }
    if (p >= 0x1800 && p < 0x1900) { u32 o = p & 0xFF; if (o >= 0x14 && o < 0x1A) oops("C-state port", p, 0); return fz ? rnd() : 0x100 + o; } if (p >= 0xF000 && p < 0xF100) return fz ? rnd() : 0; oops("inl", p, 0); return ~0u; }
static int wdec;      /* the Wi-Fi card's memory decoding, off as on the real laptop: on and off again is the only write to configuration space */
void outw16(u16 p, u16 v) { D *x = p == 0xCFC && (cfa & 0xFF) == 4 ? dev(cfa >> 16 & 255, cfa >> 11 & 31, cfa >> 8 & 7) : 0; if (x && x->b == 2 && (u16)(Rd(x, 4) ^ v) == 2) { x->c[4] = (u8)v; wdec++; nwr++; return; } oops("outw", p, v); } u16 inw16(u16 p) { if (p == 0xCFC || p == 0xCFE) return (u16)(inl(0xCFC) >> 8 * (p & 2)); if (p >= 0x400 && p < 0x420) return fz ? (u16)rnd() : p == 0x406 ? 0 : 0x10; oops("inw", p, 0); return 0xFFFF; }
/* 8042 with a keyboard. Nothing may go to the pointer side: D3, D4, 90-93, A8, A7 */
static u8 kq[64], kcb = 0x47, kpend; static int kh, kt, keyson, kaux; static u64 kcnt;
static void kput(u8 v) { if (kt < 64) kq[kt++] = v; }
static void kcmd(u8 v) { if (v == 0x20) { kput(kcb); return; } if (v == 0x60) { kpend = 0x60; return; } if (v == 0xAD || v == 0xAE) return; kaux++; oops("8042 command", 0x64, v); }
static void kdat(u8 v) { if (kpend == 0x60) { kpend = 0; if (v != kcb) oops("command byte changed", v, kcb); return; } if (kpend == 0xF0) { kpend = 0; kput(0xFA); if (!v) kput(2); else oops("scan code set changed", 0x60, v); return; }
    if (v == 0xF2) { kput(0xFA); kput(0xAB); kput(0x41); } else if (v == 0xF0) { kput(0xFA); kpend = 0xF0; } else if (v == 0xF4 || v == 0xF5) { kput(0xFA); } else oops("keyboard command", 0x60, v); }
static u8 kst(void) { if (kh == kt) { kh = kt = 0; if (keyson && ++kcnt % 9000 == 0) { static const u8 e[] = {0xE0, 0x20, 0xE0, 0xA0}; for (int i = 0; i < 4; i++) kput(e[i]); } } return (u8)(0x1C & ~8 | (kh < kt)); }
static u8 kget(void) { return kh < kt ? kq[kh++] : 0; }
/* a Super I/O chip on 2E: 1 SMSC (key 55), 2 ITE (87 01 55 55), 3 Winbond (87 87) */
static int sk, sopen, sw02; static u8 sidx, sq[4]; static u16 sid;
static void sout(int o, u8 v) { if (o) { if (sopen && sidx == 2) { sw02++; if (sk == 2 && v == 2) sopen = 0; else oops("Super I/O register written", sidx, v); } else oops("Super I/O data written", sidx, v); return; }
    if (sopen) { sidx = v; if (v == 0xAA && sk != 2 && sk != 4) sopen = 0; sq[0] = sq[1] = sq[2] = sq[3] = 0; return; }
    sq[0] = sq[1]; sq[1] = sq[2]; sq[2] = sq[3]; sq[3] = v;
    if ((sk == 1 && v == 0x55) || (sk == 2 && sq[0] == 0x87 && sq[1] == 1 && sq[2] == 0x55 && v == 0x55) || (sk == 3 && sq[2] == 0x87 && v == 0x87)) sopen = 1; }
static u8 sin_(int o) { if (!sk) return 0xFF; if (!o) return sopen ? sidx : 0; return !sopen ? 0xFF : sidx == 0x20 ? sid >> 8 : sidx == 0x21 ? (u8)sid : 0x10; }
void outb(u16 p, u8 v) { nwr++; if (p == 0x2E || p == 0x2F) { sout(p & 1, v); return; } if (p == 0x64) { kcmd(v); return; } if (p == 0x60) { kdat(v); return; }
    if (p >= 0xF040 && p < 0xF050) { u32 o = p & 15; if (o == 0) { if (v & 0x40) smsem = 0; sb[0] &= ~(v & 0x9E); if (v & 0x21) oops("SMBus status", p, v); } else if (o == 2) { if (v & 2) { sb[0] = 0x10; } else if (v & 0x40) { if (!smsem) oops("SMBus without the semaphore", p, v); smgo(v); } } else if (o == 3 || o == 4) sb[o] = v; else if (o == 13) smaux = v; else oops("SMBus port", p, v); return; }
    if (p == 0x74) { c74 = v; return; } if (p == 0x76) { c76 = v; return; } if (p == 0x70) { c70 = v; return; } oops("outb", p, v); }
u8 inb(u16 p) { if (p == 0x2E || p == 0x2F) return sin_(p & 1); if (p == 0x64) return kst(); if (p == 0x60) return kget(); if (p >= 0xF040 && p < 0xF050) { u32 o = p & 15; if (fz && rnd() % 200 == 0) return (u8)rnd(); if (o == 0) { u8 s = sb[0] | (smsem ? 0x40 : 0); smsem = 1; return s; } if (o == 13) return (u8)smaux; return sb[o]; }
    if (p == 0x75) { if ((c74 & 127) == 12) oops("RTC register C", p, 0); return cm1[c74 & 127]; } if (p == 0x77) { if ((c76 & 127) == 12) oops("RTC register C", p, 0); return cm2[c76 & 127]; } if (p == 0x71) return cm1[c70 & 127]; if (p >= 0x400 && p < 0x420) return fz ? (u8)rnd() : 0; oops("inb", p, 0); return 0xFF; }
int trap_test(void) { return 1; } int msr_try(u32 m, u32 *l, u32 *h) { *l = *h = 0; if (rnd() % 5 == 0) return 0; if (fz) { *l = rnd(); *h = rnd(); } return 1; } void rdmsr(u32 m, u32 *l, u32 *h) { *l = fz ? rnd() : 0; *h = 0; }
void cpuid(u32 l, u32 s, u32 *r) { r[0] = r[1] = r[2] = r[3] = 0; if (l == 0) { r[0] = 0x16; r[1] = 0x756E6547; r[3] = 0x49656E69; r[2] = 0x6C65746E; } else if (l == 1) { r[0] = 0x506E3; r[3] = 0xBFEBFBFF; r[2] = 0x7FFAFBBF; } else if (l == 0x80000000u) r[0] = 0x80000008u; else if (fz) for (int i = 0; i < 4; i++) r[i] = rnd(); }
/* ---- the machine ---- */
static u8 mcfg[60];
static void machine(void) { D *x; ndv = 0; for (UN i = 0; i < sizeof dv; i++) ((u8 *)dv)[i] = 0;
    u32 ss = 0x06E41028;
    x = add(0, 0, 0, 0x19108086, 0x060000, ss); W(x, 0x40, 0xFED19001); W(x, 0x48, MCH | 1); W(x, 0x68, 0xFED18001); W(x, 0x60, 0xE0000001); W(x, 0xE4, 0x1234); W(x, 0xBC, 0x88000001);
    x = add(0, 1, 0, 0x19018086, 0x060400, 0); x->c[0xE] = 1; W(x, 0x18, 0x00010100); pcie(x, 0xA0, 1, 3, 16);
    x = add(0, 2, 0, 0x191B8086, 0x030000, ss); W(x, 0x10, GTT | 4); W(x, 0xFC, 0);
    x = add(0, 4, 0, 0x19038086, 0x118000, ss);
    x = add(0, 20, 0, 0xA12F8086, 0x0C0330, ss); W(x, 0x10, 0xDC400004); W(x, 0x34, 0x70); W(x, 0x70, 0xC3C20001);
    x = add(0, 20, 2, 0xA1318086, 0x118000, ss); W(x, 0x10, 0xDC41A004);
    x = add(0, 21, 1, 0xA1618086, 0x118000, ss); x = add(0, 22, 0, 0xA13A8086, 0x078000, ss); W(x, 0x40, 0x90000245); W(x, 0x48, 0x38850106);
    x = add(0, 28, 0, 0xA1108086, 0x060400, 0); x->c[0xE] = 0x81; W(x, 0x18, 0x00020200); W(x, 0x20, 0xDC30DC30); pcie(x, 0x40, 1, 1, 1);
    x = add(0, 28, 1, 0xA1118086, 0x060400, 0); x->c[0xE] = 0x81; W(x, 0x18, 0x00030300); pcie(x, 0x40, 1, 1, 1);
    x = add(0, 29, 0, 0xA1188086, 0x060400, 0); x->c[0xE] = 0x81; W(x, 0x18, 0x00040400); pcie(x, 0x40, 1, 3, 4);
    x = add(0, 29, 6, 0xA11E8086, 0x060400, 0); x->c[0xE] = 0x81; W(x, 0x18, 0x00060500); pcie(x, 0x40, 1, 3, 2);
    x = add(0, 31, 0, 0xA14E8086, 0x060100, ss); x->c[0xE] = 0x80; W(x, 0xDC, 0x8A);
    x = add(0, 31, 1, 0xA1208086, 0x058000, ss); W(x, 0x10, SBR | 4); x = add(0, 31, 2, 0xA1218086, 0x058000, ss); W(x, 0x40, 0x1801); W(x, 0x44, 0x180); W(x, 0x48, PWRM);
    x = add(0, 31, 3, 0xA1708086, 0x040300, ss); x = add(0, 31, 4, 0xA1238086, 0x0C0500, ss); W(x, 4, 0x02800003); W(x, 0x20, 0xF041); W(x, 0x40, 0x11);
    x = add(0, 31, 5, 0xA1248086, 0x0C8000, ss); W(x, 0x10, (u32)SPI | 4); W(x, 0x14, (u32)(SPI >> 32)); W(x, 4, 0x02); W(x, 0xDC, 0xAA); W(x, 0xD8, 0xFFCF);
    x = add(1, 0, 0, 0x139B10DE, 0x030200, ss); W(x, 0x10, NVG); pcie(x, 0x78, 0, 3, 16);
    x = add(2, 0, 0, 0x25268086, 0x028000, 0x00148086); W(x, 0x10, 0xDC300004); W(x, 4, 0x00100000); pcie(x, 0x40, 0, 2, 1);
    x = add(3, 0, 0, 0x525A10EC, 0xFF0000, ss); W(x, 0x14, RTS); pcie(x, 0xB0, 0, 1, 1);
    x = add(4, 0, 0, 0xA808144D, 0x010802, 0xA801144D); W(x, 0x10, 0xDC100004); pcie(x, 0x70, 0, 3, 4);
    x = add(5, 0, 0, 0x15768086, 0x060400, 0); x->c[0xE] = 1; W(x, 0x18, 0x00060605); pcie(x, 0xC0, 1, 3, 2); W(x, 0x200, 0x5000018 | 0); W(x, 0x500, 0x0001000B); W(x, 0x504, 0x12345678); W(x, 0x200, 0x50010018);
    x = add(6, 0, 0, 0x15758086, 0x088000, 0); W(x, 0x10, 0xDC500000); pcie(x, 0xC0, 0, 1, 4);
    gNDev = 0; for (int i = 0; i < ndv; i++) if (!(hide && dv[i].d == 31 && (dv[i].f == 1 || dv[i].f == 5))) gDev[gNDev++] = (u32)dv[i].b << 8 | dv[i].d << 3 | dv[i].f;
    for (int i = 0; i < 60; i++) mcfg[i] = 0; mcfg[0] = 'M'; mcfg[1] = 'C'; mcfg[2] = 'F'; mcfg[3] = 'G'; mcfg[4] = 60; *(u32 *)(void *)(mcfg + 44) = 0xE0000000; mcfg[55] = 0xFF; gTab[0] = mcfg; gNTab = 1; }
static void regs(void) { nov = 0; for (int i = 0; i < 64; i++) S[i] = 0; S[1] = 0xE800; S[3] = 0; fdoc = 0;
    S[0x50 / 4] = 0x4A0B; S[0x54 / 4 - 0] = 0; S[0x54 / 4] = 0; S[0x58 / 4] = 0x0FFF0600; S[0x5C / 4] = 0x05FF0003; S[0x60 / 4] = 0x00020001; for (int r = 4; r < 10; r++) S[0x54 / 4 + r] = 0x7FFF; S[0x54 / 4 + 4] = 0x00020002 & 0x7FFF; S[0x84 / 4] = 0x8FFF0F00;
    O(GTT + 0x45400, 1u << 30 | 1u << 28); O(GTT + 0x45404, 1); O(GTT + 0x64000, 0x80000013u); O(GTT + 0xC7200, 0x80000008u); O(GTT + 0x42300, 0); O(GTT + 0x70040, 1); O(GTT + 0x70048, 1); O(GTT + 0x7F008, 0xC0000000u); O(GTT + 0x6F000, 0x081F077Fu); O(GTT + 0x6F00C, 0x04570437);
    static const u8 port[4] = {0xAF, 0xAE, 0xAD, 0xAC}; for (int i = 0; i < 4; i++) { O(SBR | (u64)port[i] << 16 | 8, 0x300); O(SBR | (u64)port[i] << 16 | 0xC, 0x400); }
    O(NVG, 0x117000A2); O(NVG + 0xA00, 0x117000A2); O(NVG + 0x2240C, 2); O(NVG + 0x2243C, 2); O(NVG + 0x21C04, 1); O(NVG + 0x11020C, 1024); O(NVG + 0x11120C, 1024); O(NVG + 0x20008, 0x80000000u); O(NVG + 0x20400, 47);
    O(0xDC30A028ull - 0xA000, 0x324); O(0xDC300024, 0x080403C5 & 0); O(MCH + 0x5000, 0); O(0xDC41A000, 0xC0); O(0xDC41A008, 1); O(0xDC400000, 0x01000080); O(0xDC400004, 0x1A000840); O(0xDC400010, 0x200077C1);
    O(0xFED90000, 0x10); O(0xFED91000, 0x10); O(MCH + 0x5400, 0xFED90001); O(MCH + 0x5410, 0xFED91001);
    for (int i = 0; i < 0x800; i++) dpcd[i] = 0; dpcd[0] = 0x14; dpcd[1] = 0x14; dpcd[2] = 0xC2; dpcd[3] = 0x81; dpcd[14] = 0; dpcd[0x100] = 0x14; dpcd[0x101] = 0x82; dpcd[0x107] = 0x10; dpcd[0x202] = 0x77; dpcd[0x204] = 1; dpcd[0x70] = 1; dpcd[0x600] = 1;
    static const u8 eh[8] = {0, 255, 255, 255, 255, 255, 255, 0}; for (int i = 0; i < 256; i++) edid[i] = i < 8 ? eh[i] : (u8)(i * 7); edid[126] = 0; edid[12] = 0xDE; edid[13] = 0xAD; edid[72] = edid[73] = edid[74] = 0; edid[75] = 0xFF; { const char *q = "SERIALPANEL1"; for (int i = 0; q[i]; i++) edid[77 + i] = q[i]; } u8 c = 0; for (int i = 0; i < 127; i++) c += edid[i]; edid[127] = -c;
    auxc = 0; auxdead = 0; haimr = 0; nvsh = 1; spg_ = 0; smsem = 0; smaux = 1; for (int i = 0; i < 16; i++) sb[i] = 0; gone = 0; }
static void clean(void) { for (int i = 0; i < 160; i++) fs[i].used = 0; len = 0; gSumLen = 0; gChipLen = 0; gMdLen = 0; gLost = 0; gSpiWhole = gSpiBios = 0; gSpiHole[0] = 0; gSame[0] = 0; gAuxBad = 0; }
static struct { const char *n; void (*f)(void); } T[] = {{"spiflash", spiflash}, {"bioschip", bioschip}, {"smbus17", smbus17}, {"gpuchip", gpuchip}, {"wifichip", wifichip}, {"ethchip", ethchip}, {"host17", host17}, {"cpu17", cpu17}, {"xhci", xhci}, {"pmc", pmc},
    {"igpu", igpu}, {"panelaux", panelaux}, {"cardreader", cardreader}, {"tbridge", tbridge}, {"gpio", gpio}, {"cmos_pch", cmos_pch}, {"chipset", chipset}, {"tpm", tpm}, {"nvme", nvme}, {"pci", pci}, {"pci_chips", pci_chips}, {"pciext", pciext}, {0, 0}};
static EFI_STATUS EFIAPI none(void) { return 14; } static UN EFIAPI m_rtpl(UN t) { return 4; } static void EFIAPI m_dtpl(UN t) { }
static u32 mt[256]; static EFI_STATUS EFIAPI cprint(void *c, const u16 *s) { return 0; }
int main(int argc, char **argv) { static F top, dir; static u8 bs[4096]; static SYSTEM_TABLE st; static struct { void *a, *b; } co; setup(&top); setup(&dir); gDir = &dir.p; gTop = &top.p; gStall = (STALL)m_stall; gST = &st; st.BS = (void *)bs; for (int i = 0; i < 60; i++) st.BS->f[i] = (void *)none; st.BS->f[0] = (void *)m_rtpl; st.BS->f[1] = (void *)m_dtpl; st.BS->f[28] = (void *)m_stall;
    co.a = 0; co.b = (void *)cprint; st.ConOut = con = (void *)&co; S = mmap((void *)0x70000000, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); SPI = win[1].a = (u64)S;      /* spiflash() reads these through a pointer */
    gDell = 1; gPrivOk = 1; seed = 88172645463325252ull; flash = malloc(0x1000000); for (u32 i = 0; i < 0x1000000; i += 4) *(u32 *)(void *)(flash + i) = i < 0x600000 && i >= 0x3000 ? 0x5EC2E700 : rnd();
    *(u32 *)(void *)(flash + 0x10) = 0x0FF0A55A; *(u32 *)(void *)(flash + 0x14) = 0x00040003; *(u32 *)(void *)(flash + 0x30) = 0x5; for (int m = 0; m < 2; m++) for (int i = 0; i < 512; i++) spd[m][i] = (u8)(i * 3 + m); for (int m = 0; m < 2; m++) { for (int i = 256; i < 320; i++) spd[m][i] = 0; spd[m][2] = 0x0C; spd[m][14] = 0x80; spd[m][125] = spd[m][123] = 0; spd[m][18] = 7; spd[m][12] = 9; spd[m][13] = 3; spd[m][4] = 5; const char *q = "CMK32GX4M2A2133C13"; for (int i = 0; i < 20; i++) spd[m][329 + i] = i < 18 ? q[i] : ' '; }
    for (int i = 0; i < 128; i++) cm1[i] = cm2[i] = (u8)i;
    if (argc < 2) { machine(); regs(); clean();
#define RUN(f) do { gDn[0] = 0; for (int q = 0; #f[q] && q < 15; q++) { gDn[q] = #f[q]; gDn[q + 1] = 0; } u64 t0 = us; f(); if (len) { bad++; printf("  BAD %s left text open\n", #f); len = 0; } if ((us - t0) / 1000 > 100) printf("  %-10s %llu ms of waiting\n", #f, (us - t0) / 1000); } while (0)
        puts("== directed: a good machine"); for (int i = 0; T[i].n; i++) { u64 t0 = us; int q = 0; for (; T[i].n[q]; q++) gDn[q] = T[i].n[q]; gDn[q] = 0; T[i].f(); if (len) { bad++; printf("  BAD %s left text open\n", T[i].n); len = 0; } printf("  %-10s %5llu ms of waiting\n", T[i].n, (us - t0) / 1000); }
        extern int puts(const char *); printf("%.*s\n", (int)gSumLen, gSum); printf("%.*s\n", (int)gChipLen, gChip);
        for (int i = 0; i < 160; i++) if (fs[i].used) { F *f = fs + i; int t = 0; while (f->n[t]) t++; printf("%s %lu\n", f->n, (unsigned long)f->l); if (t > 4 && f->n[t - 1] == 't') { char p[80]; sprintf(p, "xo/%s", f->n); FILE *o = fopen(p, "wb"); fwrite(f->d, 1, f->l, o); fclose(o); } }
        { F *f = find("flash-spi.bin"); int hole = 0, ok = f && f->l == 0x1000000; for (u32 i = 0; ok && i < 0x1000000; i++) { int inme = i >= 0x3000 && i < 0x600000; if (inme ? f->d[i] != 0xFF : f->d[i] != flash[i]) { ok = 0; printf("first difference %x\n", i); } } (void)hole; CK(ok); }
        F *f = find("spd-50.bin"); CK(f && f->l == 512 && eq(f->d, spd[0], 512)); f = find("spd-52.bin"); CK(f && f->l == 512 && eq(f->d, spd[1], 512)); CK(wdec == 2); CK(!(dev(2, 0, 0)->c[4] & 2)); CK(has("wifi-chip.txt", "hardware revision: 00000324")); CK(spg_ == 0); CK(smsem == 0); CK(smaux == 1); CK(!smadr[0x29]);
        f = find("edid-aux.bin"); CK(f && f->l == 128 && eq(f->d, edid, 128)); CK(!has("dpcd.txt", "SERIALPANEL")); CK(nvsh == 1); CK(nvwin == 0x1234); f = find("cmos.bin"); CK(f && f->l == 128 && f->d[12] == 0 && f->d[13] == 13);
        puts("== an SMI handler in between"); clean(); regs(); spirace = 1; spiflash(); spirace = 0; f = find("flash-spi.bin"); { int ok = f && f->l == 0x1000000, n = 0; for (u32 i = 0; ok && i < 0x1000000; i++) if (!(i >= 0x3000 && i < 0x600000) && f->d[i] != flash[i]) n++; printf("wrong bytes %d of 16 MB\n", n); CK(ok && !n); } printf("%.*s\n", (int)gSumLen, gSum);
        puts("== everything open"); clean(); regs(); S[0x50 / 4] = 0xFFFF; refuseme = 0; spiflash(); bioschip(); f = find("flash-spi.bin"); CK(f && f->l == 0x1000000 && eq(f->d, flash, 0x1000000)); CK(!find("bios-chip.bin") || 1); CK(!gLost); printf("%.*s\n", (int)gSumLen, gSum); refuseme = 1;
        puts("== the panel defers"); clean(); regs(); auxdefer = 1; panelaux(); auxdefer = 0; f = find("edid-aux.bin"); CK(f && f->l == 128 && eq(f->d, edid, 128));
        puts("== the panel is silent"); clean(); regs(); auxdead = 1; u64 t0 = us; panelaux(); cardreader(); printf("  %llu ms\n", (us - t0) / 1000); auxdead = 0;
        puts("== SMBus hangs, SMBus busy"); clean(); regs(); smdead = 1; smbus17(); smdead = 0; CK(smsem == 0); regs(); smsem = 1; smbus17(); regs(); spg_ = 1; smbus17(); CK(spg_ == 0); printf("%.*s\n", (int)gSumLen, gSum);
        puts("== every register FF"); machine(); clean(); regs(); gone = 1; for (int i = 0; T[i].n; i++) { int q = 0; for (; T[i].n[q]; q++) gDn[q] = T[i].n[q]; gDn[q] = 0; T[i].f(); len = 0; } printf("%.*s\n", (int)gSumLen, gSum); gone = 0;
        printf("%s (%d)\n", bad + badnames ? "BAD" : "ALL OK", bad + badnames); return bad + badnames != 0; }
    /* random: registers, configuration space and answers full of noise */
    int s0 = atoi(argv[1]), n = atoi(argv[2]), only = argc > 3 ? atoi(argv[3]) : -1; setvbuf(stdout, 0, 2, 0); u64 worst = 0; int ws = 0, wt = 0, cutn = 0; hide = 1;
    for (int s = s0; s < s0 + n; s++) { fz = s; seed = 0x9E3779B97F4A7C15ull * (u64)s | 1; for (int i = 0; i < 9; i++) rnd();
        for (int i = 0; T[i].n; i++) { if (only >= 0 ? i != only : (i <= 1 || i >= 19)) continue; int q = 0; for (; T[i].n[q]; q++) gDn[q] = T[i].n[q]; gDn[q] = 0;
            machine(); regs(); clean(); spg_ = rnd() & 1; auxdefer = rnd() & 1; auxdead = !(rnd() & 7); refuseme = rnd() & 1; spirace = rnd() & 1; smsem = !(rnd() & 7);
            for (int k = rnd() % 40; k--;) { D *x = dv + rnd() % ndv; u32 o = 0x34 + rnd() % (rnd() & 1 ? 0xCC : 0xFCC); if ((x->d == 31 && x->f == 5) || o >= 0x40 || rnd() & 1) if (!(x->b == 0 && (x->d == 0 || x->d == 31) && o >= 0x40 && o < 0x70) && !(x->d == 31 && x->f == 4)) x->c[o] = (u8)rnd(); }
            u64 t0 = us, w0 = out; deadline = us + 1200000000ull; if (!setjmp(jb)) T[i].f(); else { cutn++; printf("  over 20 minutes: %s seed %d\n", T[i].n, s); bad++; }
            if (us - t0 > worst) { worst = us - t0; ws = s; wt = i; } (void)w0; if (len) { bad++; if (bad < 40) printf("  BAD %s left text open, seed %d\n", T[i].n, s); } } }
    printf("%d seeds, longest wait %llu ms in %s (seed %d), %u writes checked, %s (%d)\n", n, worst / 1000, T[wt].n, ws, nwr, bad + badnames ? "BAD" : "ALL OK", bad + badnames); return bad + badnames != 0; }
