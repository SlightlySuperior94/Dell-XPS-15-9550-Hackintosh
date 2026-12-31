/* 1.7: the parsers against damaged tables, each in a buffer of its exact size (address sanitizer). ./pars [count] */
#define main xps_main
#include "xps.c"
#undef main
void *memcpy(void *, const void *, unsigned long);
static u8 *X(u32 n) { return malloc(n ? n : 1); }
static u32 smb(u8 *t, u32 cap) {                       /* a table with planted serials; then a few bytes damaged */
    static const char *w[] = {"Dell Inc.", "XPS 15 9550", "ABCD123", "/ABCD123/CN1296345678/", "CHASS99", "27[12345678901]", "1[0123]", "8C04BA9F", "x"}; u32 o = 0;
    static const u8 ty[] = {0, 1, 2, 3, 4, 17, 11, 22, 39, 0xDA, 0xDE, 0xB1, 7};
    for (int k = 0; k < 13 && o + 300 < cap; k++) { u32 l = 8 + rnd() % 40, ns = rnd() % 8; t[o] = ty[rnd() % 13]; t[o + 1] = l; t[o + 2] = k; t[o + 3] = 0; for (u32 i = 4; i < l; i++) t[o + i] = rnd() % 10; o += l; for (u32 i = 0; i < ns; i++) { const char *q = w[rnd() % 9]; while (*q) t[o++] = *q++; t[o++] = 0; } if (!ns) t[o++] = 0; t[o++] = 0; }
    t[o] = 127; t[o + 1] = 4; t[o + 2] = t[o + 3] = t[o + 4] = t[o + 5] = 0; return o + 6; }
static u32 vbt(u8 *v, u32 cap) { u32 n = 0x1800; for (u32 i = 0; i < n; i++) v[i] = rnd() % 3 ? 0 : rnd(); const char *q = "$VBT SKYLAKE        "; for (int i = 0; i < 20; i++) v[i] = q[i]; *(u16 *)(v + 20) = 100; *(u16 *)(v + 22) = 48; *(u16 *)(v + 24) = n; *(u32 *)(v + 28) = 48;
    q = "BIOS_DATA_BLOCK "; for (int i = 0; i < 16; i++) v[48 + i] = q[i]; *(u16 *)(v + 64) = 200 + rnd() % 30; *(u16 *)(v + 66) = 22; *(u16 *)(v + 68) = n - 48; u32 o = 70; static const u8 id[] = {1, 2, 12, 9, 27, 40, 41, 42, 43, 44, 52, 253, 254, 57, 58}; for (int k = 0; k < 15 && o + 700 < n; k++) { u32 l = rnd() % 600; v[o] = id[k]; *(u16 *)(v + o + 1) = l; if (id[k] == 2 && l > 60) { v[o + 3 + 4] = 33 + rnd() % 8; } o += 3 + l; } return n; }
static u32 rom(u8 *r, u32 cap) { u32 n = 0x1000; for (u32 i = 0; i < n; i++) r[i] = rnd(); r[0] = 0x55; r[1] = 0xAA; *(u16 *)(r + 0x18) = 0x40; r[0x40] = 'P'; r[0x41] = 'C'; r[0x42] = 'I'; r[0x43] = 'R'; *(u16 *)(r + 0x4A) = 24; *(u16 *)(r + 0x50) = rnd() % 5; r[0x55] = rnd(); r[0x60] = 'N'; r[0x61] = 'P'; r[0x62] = 'D'; r[0x63] = 'E'; u32 o = 0x100 + rnd() % 0xEC0; r[o] = 0xFF; r[o + 1] = 0xB8; r[o + 2] = 'B'; r[o + 3] = 'I'; r[o + 4] = 'T'; r[o + 9] = 6; r[o + 10] = rnd() % 20; r[o + 12] = 'i'; *(u16 *)(r + o + 14) = 10; *(u16 *)(r + o + 16) = rnd() % 0x1000; return n; }
static u32 dp(u8 *d, u32 cap) { static const u16 t[] = {0x0101, 0x0201, 0x0317, 0x0401, 0x0305, 0x0406, 0x0407, 0x0404, 0x030B, 0x0312}; u32 o = 0; for (int k = rnd() % 9; k--;) { u16 y = t[rnd() % 10]; u32 l = 4 + rnd() % 44; d[o] = y >> 8; d[o + 1] = (u8)y; *(u16 *)(d + o + 2) = l; for (u32 i = 4; i < l; i++) d[o + i] = rnd(); o += l; } d[o] = 0x7F; d[o + 1] = 0xFF; d[o + 2] = 4; d[o + 3] = 0; return o + 4; }
static u8 *gH; static u32 gHn; static EFI_STATUS EFIAPI hx_(void *t, void *h, UN *n, void *b) { if (*n < gHn) { *n = gHn; return 0x8000000000000005ull; } *n = gHn; memcpy(b, gH, gHn); return 0; }
static HIIDB hdb = {0, 0, 0, 0, hx_}; static EFI_STATUS EFIAPI lp(const EFI_GUID *g, void *r, void **o) { *o = &hdb; return 0; } static EFI_STATUS EFIAPI ap(u32 t, UN n, void **o) { *o = malloc(n); return 0; } static EFI_STATUS EFIAPI fp(void *p) { free(p); return 0; }
static u32 hii(u8 *b, u32 cap) { u32 o = 0; for (int k = 1 + rnd() % 4; k--;) { u32 s = o; for (int i = 0; i < 16; i++) b[o++] = rnd(); o += 4; for (int j = rnd() % 6; j--;) { u32 l = 4 + rnd() % 200; static const u8 y[] = {2, 4, 1, 0x0A}; *(u32 *)(b + o) = l | (u32)y[rnd() % 4] << 24; for (u32 i = 4; i < l; i++) b[o + i] = rnd() % 60; if (l > 100) { const char *q = "ABCD123"; for (int i = 0; i < 7; i++) { b[o + 20 + i] = q[i]; b[o + 40 + 2 * i] = q[i]; b[o + 41 + 2 * i] = 0; } } o += l; } *(u32 *)(b + o) = 0xDF000004; o += 4; *(u32 *)(b + s + 16) = o - s; } return o; }
static int leak(const u8 *p, u32 n, const char *q) { u32 l = 0; while (q[l]) l++; for (u32 i = 0; i + l <= n; i++) { u32 k = 0; while (k < l && p[i + k] == (u8)q[k]) k++; if (k == l) return 1; } for (u32 i = 0; i + 2 * l <= n; i++) { u32 k = 0; while (k < l && p[i + 2 * k] == (u8)q[k] && !p[i + 2 * k + 1]) k++; if (k == l) return 1; } return 0; }
int main(int argc, char **argv) { char *a0[] = {"x", 0}; (void)a0; static F top, dir; static u8 bs[4096]; static SYSTEM_TABLE st; static struct { void *a, *b; } co; setup(&top); setup(&dir); gDir = &dir.p; gTop = &top.p; gStall = (STALL)m_stall; gST = &st; st.BS = (void *)bs; for (int i = 0; i < 60; i++) st.BS->f[i] = (void *)none;
    st.BS->f[0] = (void *)m_rtpl; st.BS->f[1] = (void *)m_dtpl; st.BS->f[5] = (void *)ap; st.BS->f[6] = (void *)fp; st.BS->f[37] = (void *)lp; co.b = (void *)cprint; st.ConOut = con = (void *)&co; setvbuf(stdout, 0, 2, 0);
    int n = argc > 1 ? atoi(argv[1]) : 2000, lk = 0, blanked = 0; static u8 t[0x10000];
    for (int s = 1; s <= n; s++) { fz = s; seed = 0x9E3779B97F4A7C15ull * (u64)s | 1; for (int i = 0; i < 9; i++) rnd(); int hurt = s % 4;     /* every fourth one is whole */
        for (int k = 0; k < 5; k++) { u32 l = k == 0 ? smb(t, 0x4000) : k == 1 ? vbt(t, 0) : k == 2 ? rom(t, 0) : k == 3 ? dp(t, 0) : hii(t, 0);
            if (hurt) { for (int i = 1 + rnd() % 6; i--;) t[rnd() % l] = rnd() & 1 ? 0xFF : rnd(); if (hurt == 3) l = rnd() % l; }
            clean(); gDell = 1; gNPriv = 0; gPrivOk = 1; u8 *p = X(l); memcpy(p, t, l); const u8 *e = p + l;
            if (k == 0) { smpriv(p, l, 0); (void)smmaker(p, l); smbios_raw(p, l, "smbios.bin", 1); F *f = find("smbios.bin"); if (!hurt && f) { for (u32 q = 0; q < gNPriv; q++) if (leak(f->d, f->l, gPriv[q])) { lk++; printf("  LEAK %s seed %d\n", gPriv[q], s); } blanked += gNPriv; } (void)e; }
            if (k == 1) { if (l >= 48) vbt_text(p, l); } if (k == 2) nvinfo(p, l); if (k == 3) dpt(p, l);
            if (k == 4) { gH = p; gHn = l; gNPriv = 0; privadd("ABCD123", 7); hiiforms(); F *f = find("hii.bin"); if (f && leak(f->d, f->l, "ABCD123")) { lk++; printf("  LEAK hii seed %d\n", s); } }
            free(p); } }
    bad += lk; printf("%d damaged sets of 5 tables, %d private strings blanked, %d leaks, %s\n", n, blanked, lk, bad ? "BAD" : "ALL OK"); return bad != 0; }
