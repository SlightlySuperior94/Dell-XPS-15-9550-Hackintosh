/* 1.6: the whole-chip readers against model chips. Args: none. gcc -fshort-wchar -w -g -fno-builtin -fsanitize=address,undefined */
#define MOCK_MMIO
#include "ld16_t.h"
#include "ld_t.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
/* file system in memory */
typedef struct { FILEP p; char n[64]; u8 *d; UN l, pos; int used; } F; static F fs[64]; static u64 room = 1u << 30;
static EFI_STATUS EFIAPI f_w(FILEP *p, UN *n, const void *b) { F *f = (F *)p; if (f->pos + *n > f->l) { if (f->pos + *n > room) { *n = 0; return 1; } f->d = realloc(f->d, f->pos + *n); f->l = f->pos + *n; } for (UN i = 0; i < *n; i++) f->d[f->pos + i] = ((const u8 *)b)[i]; f->pos += *n; return 0; }
static EFI_STATUS EFIAPI f_r(FILEP *p, UN *n, void *b) { F *f = (F *)p; if (*n > f->l - f->pos) *n = f->l - f->pos; for (UN i = 0; i < *n; i++) ((u8 *)b)[i] = f->d[f->pos + i]; f->pos += *n; return 0; }
static EFI_STATUS EFIAPI f_s(FILEP *p, u64 a) { ((F *)p)->pos = a; return 0; }
static EFI_STATUS EFIAPI f_c(FILEP *p) { return 0; }
static EFI_STATUS EFIAPI f_d(FILEP *p) { ((F *)p)->used = 0; return 0; }
static EFI_STATUS EFIAPI f_g(FILEP *p, void *g, UN *z, void *b) { ((u64 *)b)[3] = room; return 0; }
static F *find(const char *n) { for (int i = 0; i < 64; i++) if (fs[i].used && !strcmp_(fs[i].n, n)) return fs + i; return 0; }
int strcmp_(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a - *b; }
static void setup(F *f) { *(void **)&f->p.Write = f_w; *(void **)&f->p.Read = f_r; *(void **)&f->p.SetPosition = f_s; *(void **)&f->p.Close = f_c; *(void **)&f->p.Flush = f_c; *(void **)&f->p.Delete = f_d; *(void **)&f->p.GetInfo = f_g; }
static int badnames;            /* every name the tool makes must be one its clean-up knows (mine() in ld17r.inc) */
static void known(const u16 *n, u64 a) { const u16 *b = n; int sl = 0; for (const u16 *q = n; *q; q++) if (*q == '\\') { b = q + 1; sl++; } if (*b >= '0' && *b <= '9' && (a & 0x10)) return;
    u32 at = 15; for (const u16 *q = n; b > n + 1 && q < b - 1; q++) { if (at == 15) gRp[at++] = '\\'; gRp[at++] = *q; } gRp[at] = 0;     /* the folder part, behind DATE */
    if (!mine(b, (a & 0x10) != 0, at)) { char t[80]; int i = 0; for (; n[i] && i < 79; i++) t[i] = (char)n[i]; t[i] = 0; if (!badnames++) printf("NAME THE CLEAN-UP DOESN'T KNOW: %s  BAD\n", t); } }
static EFI_STATUS EFIAPI f_o(FILEP *p, FILEP **o, const u16 *n, u64 m, u64 a) { if (m == MODE_CREATE) known(n, a); char t[64]; int i = 0; while (n[i]) { t[i] = (char)n[i]; i++; } t[i] = 0; F *f = find(t);
    if (!f) { for (f = fs; f->used; f++); f->used = 1; f->l = 0; i = 0; while ((f->n[i] = t[i])) i++; setup(f); } f->pos = 0; *o = &f->p; return 0; }
static u64 us; static EFI_STATUS EFIAPI m_stall(UN n) { us += n; return 0; }
/* chips */
static u8 *bios; static u32 biosz = 0x200000, bioslow; static u8 prom[0x10000], vram[0x10000], tgn[0x20000], iwl[2048], sprom[440], edid[256]; static int flip, at45, tgsilent, hung;
static u32 rng = 1; static void fill(u8 *p, u32 n) { while (n--) { rng = rng * 1103515245 + 12345; *p++ = (u8)(rng >> 16); } }
static u32 line[2][6] = {{7, 4, 5, 6, 3, 0}, {7, 7, 7, 7, 7, 7}}; static int semlate, semreq, nosem, c1bad; static u8 prom2[0x10000]; static u32 csh2 = 0x10101;
static const u32 lp[6] = {0xE138, 0xE150, 0xE168, 0xE180, 0xE254, 0xE274}; static int li(u32 o) { for (int i = 0; i < 6; i++) if (lp[i] == o) return i; return -1; }
static u32 csh = 0x10101, win = 0x1234, v619 = 0x9 | 0x1ff00, gp24 = 0x10, hw0 = 0x40, ee, writes;
/* PCI configuration: 1f.0 LPC, 01:00.0 GPU, 02:00.0 BCM5764M, 03:00.0 Wi-Fi */
static u32 cfa; static u32 wifiid = 0x42328086, tghc = 0x3, tgb = 0x11, tg7020, tg7024 = 0x10, tg700c, tg7000, tg7010, tg7014 = 0; static u32 tgidx = 0;
static u32 rd32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
void outb(u16 p, u8 v) {} u8 inb(u16 p) { return 0xff; } u16 inw16(u16 p) { return p >= 0xCFC && p < 0xD00 ? (u16)(inl(0xCFC) >> (8 * (p & 2))) : 0xffff; } void outw16(u16 p, u16 v) {} u64 tsc(void) { return us * 2000; } void rdmsr(u32 a, u32 *l, u32 *h) { *l = *h = 0; } void cpuid(u32 a, u32 b, u32 *r) { r[0] = r[1] = r[2] = r[3] = 0; }
static u32 tgreg(u32 r) { return r == 0x7020 ? tg7020 : r == 0x7024 ? tg7024 : r == 0x7000 ? tg7000 : r == 0x7010 ? tg7010 : r == 0x7014 ? tg7014 : 0; }
static void tgwr(u32 r, u32 v) { if (r == 0x7020) { if ((v & 2) && !tgsilent) tg7020 |= 0x200; if (v & 0x20) tg7020 &= ~0x200u; }
    else if (r == 0x7024) { assert(!(v & 2)); tg7024 = v; } else if (r == 0x700C) tg700c = v; else if (r == 0x7014) { if (!(tg7020 & 0x200)) c1bad = 1; tg7014 = v; }
    else if (r == 0x7000) { assert(v == 0x198 && (tg7020 & 0x200) && (tg7024 & 1)); u32 a = tg700c; if (at45) a = (a >> 9) * 264 + (a & 511); a &= 0x1ffff; tg7010 = (u32)tgn[a] << 24 | tgn[a + 1] << 16 | tgn[a + 2] << 8 | tgn[a + 3]; tg7000 = hung ? 0 : 0x198; } else assert(!"write to an unexpected register"); }
void outl(u16 p, u32 v) { if (p == 0xCF8) { cfa = v; return; } u32 b = cfa >> 8 & 0xFFFF, o = cfa & 0xFC; assert(p == 0xCFC && b == 0x200);
    if (o == 0x68) tghc = v; else if (o == 0x78) tgidx = v; else if (o == 0x80) { assert(tghc & 0x80); tgwr(tgidx, v); } else assert(0); }
u32 inl(u16 p) { u32 b = cfa >> 8 & 0xFFFF, o = cfa & 0xFC;
    if (b == 0x1F << 3) return o == 0 ? 0x29198086 : o == 8 ? 0x06010003 : o == 0xF0 ? 0xFED1C001 : o == 0xDC ? 0x08 : 0;
    if (b == 0x100) return o == 0 ? 0x064910DE : o == 4 ? 0x100007 : o == 8 ? 0x030000A1 : o == 0x10 ? 0xD0000000 : o == 0x34 ? 0x60 : o == 0x60 ? 1 : 0;
    if (b == 0x400) return o == 0 ? 0x086C10DE : o == 4 ? 0x100007 : o == 8 ? 0x030000A1 : o == 0x10 ? 0xD4000000 : 0;
    if (b == 0x200) return o == 0 ? 0x168414E4 : o == 4 ? 0x100006 : o == 8 ? 0x02000010 : o == 0x34 ? 0x48 : o == 0x48 ? 1 : o == 0x68 ? tghc : o == 0x78 ? tgidx : o == 0x80 ? tgreg(tgidx) : 0;
    if (b == 0x300) return o == 0 ? wifiid : o == 4 ? 0x100006 : o == 8 ? 0x02800000 : o == 0x10 ? 0xD2000004 : 0;
    return ~0u; }
/* EDID chip on the display lines at E150 */
static struct { int scl, sda, st, bit, addr, ack, out; u8 sh, ptr; } ic = {1, 1, .out = 1};
static void i2c(int scl, int sda) { int os = ic.scl, od = ic.sda; ic.scl = scl; ic.sda = sda;
    if (os && scl && od && !sda) { ic.st = 1; ic.bit = 0; ic.out = 1; return; } if (os && scl && !od && sda) { ic.st = 0; ic.out = 1; return; } if (!ic.st) return;
    if (!os && scl) { if (ic.st < 4 && ic.bit < 8) ic.sh = (u8)(ic.sh << 1 | sda); if (ic.st == 4 && ic.bit == 8) ic.ack = !sda; ic.bit++; }
    if (os && !scl) { if (ic.bit == 8) { if (ic.st < 4) { int ok = ic.st == 1 ? (ic.sh & 0xFE) == 0xA0 : 1; ic.out = !ok; if (ic.st == 2) { ic.ptr = ic.sh; } if (!ok) ic.st = 0; } else ic.out = 1; }
        else if (ic.bit == 9) { ic.bit = 0; if (ic.st == 1) ic.st = ic.sh & 1 ? 4 : 2; else if (ic.st == 4 && !ic.ack) ic.st = 0; else if (ic.st == 4) ic.ptr++; ic.out = 1; if (ic.st == 4) ic.out = edid[ic.ptr] >> 7; }
        else if (ic.st == 4 && ic.bit > 0) ic.out = edid[ic.ptr] >> (7 - ic.bit) & 1; } }
u32 rr(u64 a) { if (a >= 0xFFC00000u) { u32 o = (u32)(a - 0xFFC00000u); if (bioslow && o < 0x400000 - biosz) return ~0u; u32 v = rd32(bios + (o & (biosz - 1))); static int k; if (flip && (o & (biosz - 1)) == 0x12344 && ++k > flip) v ^= 1; return v; }
    if (a == 0xFED1F410) return 1 << 10; if (a == 0xFED1F414) return 0;
    u32 o = (u32)(a - 0xD0000000u); if (a >= 0xD0000000u && o < 0x1000000) { if (!o) return 0x096000A1; if (o == 0x88050) return csh; if (o >= 0x300000 && o < 0x400000) return csh & 1 ? 0 : rd32(prom + (o & 0xffff)); if (o == 0x619F04) return v619; if (o == 0x1700) return win; if (o >= 0x700000 && o < 0x710000) return win == v619 >> 8 ? rd32(vram + (o & 0xffff)) : 0; if (o == 0xE150) return (line[0][1] & 4) | (ic.sda & ic.out) << 1 | ic.scl; if (li(o) >= 0) return line[0][li(o)] & ~(o == 0xE168 ? 1u : 0u); return 0; }
    o = (u32)(a - 0xD4000000u); if (a >= 0xD4000000u && o < 0x1000000) { if (!o) return 0x0AC000A1; if (o == 0x88050) return csh2; if (o >= 0x300000 && o < 0x400000) return csh2 & 1 ? 0 : rd32(prom2 + (o & 0x3fff)); if (li(o) >= 0) return line[1][li(o)] & ~3u; return 0; }
    o = (u32)(a - 0xD2000000u); if (o == 0) return nosem ? hw0 & ~0x200000u : hw0; if (o == 0x24) return gp24 | (gp24 & 4 ? 1 : 0); if (o == 0x2C) return ee; if (o == 0x30) return 2; return 0; }
u16 rr16(u64 a) { u32 o = (u32)(a - 0xD2001000u); return o < 440 ? sprom[o] | sprom[o + 1] << 8 : 0; }
void rw(u64 a, u32 v) { writes++; u32 o = (u32)(a - 0xD0000000u); if (o == 0x88050) csh = v; else if (o == 0x1700) win = v; else if (o == 0xE150) { line[0][1] = v; i2c(v & 1, v >> 1 & 1); } else if (a < 0xD1000000u && li(o) >= 0) line[0][li(o)] = v; else if (a >= 0xD4000000u && a < 0xD5000000u) { o = (u32)(a - 0xD4000000u); if (o == 0x88050) csh2 = v; else if (li(o) >= 0) line[1][li(o)] = v; else if (o != 0x1700) assert(!"GPU 2"); } else { o = (u32)(a - 0xD2000000u); if (o == 0) hw0 = v; else if (o == 0x24) gp24 = v & ~1u; else if (o == 0x2C) { assert((gp24 & 4) && (hw0 & 0x200000)); u32 x = (v & 0xFFFC) >> 1; ee = v | 1 | (u32)(iwl[x] | iwl[x + 1] << 8) << 16; } else assert(!"write to an unexpected place"); } }
u8 rr8(u64 a) { return (u8)(rr(a & ~3ull) >> 8 * (a & 3)); } int msr_try(u32 m, u32 *l, u32 *h) { *l = *h = 0; return 0; } int trap_test(void) { return 0; }
static int is(const char *n, const u8 *p, UN l) { F *f = find(n); int ok = f && f->l == l && eq(f->d, p, l); printf("  %-28s %s\n", n, ok ? "OK" : f ? "BAD" : "MISSING"); return ok; }
static void show(const char *n) { F *f = find(n); if (f) printf("%.*s", (int)f->l, f->d); }
static int memmem_(const u8 *h, UN l, const char *t) { UN n = 0; while (t[n]) n++; for (UN i = 0; i + n <= l; i++) { UN k = 0; while (k < n && h[i + k] == (u8)t[k]) k++; if (k == n) return 1; } return 0; }
int main(void) { static F top; static F dir; setup(&top); setup(&dir); *(void **)&dir.p.Open = f_o; *(void **)&top.p.Open = f_o; gDir = &dir.p; gTop = &top.p; gStall = (STALL)m_stall;
    int bad = 0; bios = malloc(0x400000); fill(bios, 0x400000); fill(prom, 0x8000); prom[0] = 0x55; prom[1] = 0xAA; for (int i = 0; i < 0x8000; i++) prom[0x8000 + i] = prom[i]; fill(vram, 65536); vram[0] = 0x55; vram[1] = 0xAA; fill(iwl, 2048); fill(sprom, 440); { u8 c = 0xFF; for (int i = 0; i < 439; i++) { c ^= sprom[i]; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xAB : c >> 1; } sprom[439] = c ^ 0xFF; }
    fill(tgn, 0x20000); tgn[0] = 0x66; tgn[1] = 0x99; tgn[2] = 0x55; tgn[3] = 0xAA; tgn[0xF2] = 128; tgn[0xF3] = 0; fill(edid, 256); { static const u8 h[8] = {0, 255, 255, 255, 255, 255, 255, 0}; for (int i = 0; i < 8; i++) edid[i] = h[i]; edid[126] = 0; }
    gDev[0] = 0x100; gDev[1] = 0x200; gDev[2] = 0x300; gNDev = 3;
    puts("== 2 MB BIOS chip that repeats, 9600M GT, BCM5764M, Intel 5100"); bioschip(); gpuchip(); ethchip(); wifichip(); notread();
    bad |= !is("bios-chip.bin", bios, 0x200000) | !is("gpu-bios-chip-01-00-0.bin", prom, 0x8000) | !is("gpu-bios-vram-01-00-0.bin", vram, 65536) | !is("edid-gpu-01-00-0-1.bin", edid, 128) | !is("ethernet-chip-02-00-0.bin", tgn, 0x20000) | !is("wifi-chip-03-00-0.bin", iwl, 2048);
    printf("put back: %d %d %d %d %d %d\n", csh == 0x10101, win == 0x1234, tghc == 2, tgidx == 0, tg7024 == 0x10, gp24 == 0x10); bad |= !(csh == 0x10101 && win == 0x1234 && tghc == 2 && tg7024 == 0x10 && gp24 == 0x10 && !gLost);
    show("bios-chip.txt"); show("gpu-chip.txt"); show("ethernet-chip.txt"); show("wifi-chip.txt"); show("md5.txt"); { F *f = find("bios-chip.bin"); FILE *o = fopen("bios-chip.bin", "wb"); fwrite(f->d, 1, f->l, o); fclose(o); }
    puts("== chip decoded only at the top, AT45 memory, Broadcom Wi-Fi"); find("wifi-chip-03-00-0.bin")->used = 0; bioslow = 1; at45 = 1; tg7014 = 0x02000003; wifiid = 0x432B14E4; bioschip(); ethchip(); wifichip();
    bad |= !is("bios-chip.bin", bios, 0x200000) | !is("ethernet-chip-02-00-0.bin", tgn, 0x20000) | !is("wifi-chip-03-00-0.bin", sprom, 440) | gLost;
    puts("== one bit changes between the reads"); bioslow = 0; gSumLen = 0; flip = 3; bioschip(); printf("%.*s", (int)gSumLen, gSum); bad |= !gLost; gLost = 0; flip = 0;
    puts("== network chip never grants, then never finishes"); tgsilent = 1; tg7020 = 0; u64 t0 = us; gSumLen = 0; ethchip(); tgsilent = 0; hung = 1; ethchip(); hung = 0; printf("%.*s%llu ms\n", (int)gSumLen, gSum, (unsigned long long)(us - t0) / 1000); bad |= (tg7020 & 0x200) != 0;
    puts("== volume full"); for (int i = 0; i < 64; i++) fs[i].used = 0; room = 0x1800000 + 0x100000; gSumLen = 0; bioschip(); printf("%.*s", (int)gSumLen, gSum); bad |= !gLost || find("bios-chip.bin") != 0;
    room = 1u << 30; for (int i = 0; i < 64; i++) fs[i].used = 0; gLost = 0;
#define CK(x) do { int k_ = !!(x); printf("  %-60.60s %s\n", #x, k_ ? "OK" : "BAD"); bad |= !k_; } while (0)
#define TXT(n, t) (find(n) && memmem_(find(n)->d, find(n)->l, t))
    puts("== display lines put back, 440 and 128 byte SPROM, wrong checksum, 4313");
    line[0][0] = 4; line[0][2] = 5; gpuchip(); for (int i = 0; i < 6; i++) printf(" %u", line[0][i]); puts(""); CK((line[0][0] | 3) == 7 && line[0][1] == 7 && line[0][2] == 7);
    static u8 keep[440]; for (int i = 0; i < 440; i++) keep[i] = sprom[i];
    sprom[5] ^= 1; wifichip(); CK(!find("wifi-chip-03-00-0.bin")); CK(TXT("wifi-chip.txt", "no right checksum"));
    { u8 c = 0xFF; for (int i = 0; i < 127; i++) { c ^= sprom[i]; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xAB : c >> 1; } sprom[127] = c ^ 0xFF; } wifichip(); bad |= !is("wifi-chip-03-00-0.bin", sprom, 128);
    wifiid = 0x431314E4; find("wifi-chip-03-00-0.bin")->used = 0; wifichip(); CK(!find("wifi-chip-03-00-0.bin"));
    puts("== two NVIDIA cards"); fill(prom2, 0x4000); prom2[0] = 0x55; prom2[1] = 0xAA; gDev[3] = 0x400; gNDev = 4; gpuchip(); bad |= !is("gpu-bios-chip-01-00-0.bin", prom, 0x8000); CK(find("gpu-bios-chip-04-00-0.bin") != 0); CK(csh2 == 0x10101);
    puts("== Intel semaphore never granted"); wifiid = 0x42328086; nosem = 1; hw0 = 0x40; gp24 = 0x10; wifichip(); CK(!(hw0 & 0x200000)); CK(gp24 == 0x10); nosem = 0;
    puts("== serial EEPROM: bypass only while the memory is ours"); at45 = 0; tg7020 = 0; tg7014 = 0x83000003; c1bad = 0; ethchip(); CK(tg7014 == 0x83000003); CK(!c1bad); tgsilent = 1; ethchip(); CK(!c1bad); tgsilent = 0;
    puts("== PCI list empty"); { int g = gNDev; gNDev = 0; gSumLen = 0; gpuchip(); ethchip(); wifichip(); gNDev = g; printf("%.*s", (int)gSumLen, gSum); CK(TXT("gpu-chip.txt", "PCI list not read")); }
    puts(bad + badnames ? "BAD" : "ALL OK"); return bad + badnames; }
