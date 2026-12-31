/* 1.7: the sound chip's registers above 4 GB, where the XPS 9550's firmware puts them (2F_FF028000). No sanitizer: it owns that address.
   gcc -fshort-wchar -w -O1 -U_FORTIFY_SOURCE -fno-builtin hda.c -o hda; ./hda */
#define main xmain
#include "xps.c"
#undef main
static volatile u8 *H; static volatile int stop; static u32 ncmd, bad2;
static u32 answer(u32 v) { u32 c = v >> 28, n = v >> 20 & 0x7F, vb = v >> 8 & 0xFFF, p = v & 0xFF; ncmd++;
    if ((vb & 0x800) == 0 && (vb & 0xF00) != 0x500) { bad2++; }                 /* set verbs: only the coefficient index (5xx) may be sent */
    if (vb == 0xF00) { if (n == 0) return p == 0 ? (c ? 0x80862809 : 0x10EC0298) : p == 2 ? 0x100103 : p == 4 ? 0x00010001 : 0;
        if (n == 1) return p == 4 ? 0x00020020 : p == 5 ? 1 : 0; return p == 9 ? (n == 0x20 ? 0x00F00000 : 0x00400501) : p == 0xE ? 1 : p == 0xC ? 0x10 : 0; }
    if (vb == 0xF02) return 0x02; if (vb == 0xF1C) return 0x90170110; if (vb == 0xF20) return 0x102806E4; if (vb == 0xC00) return 0x1234; return 0; }
static void chipt(void) { { if (*(volatile u16 *)(H + 0x68) & 1) { __sync_synchronize(); u32 v = *(volatile u32 *)(H + 0x60), c = v >> 28;
        if (c == 0 || c == 2) { *(volatile u32 *)(H + 0x64) = answer(v); __sync_synchronize(); *(volatile u16 *)(H + 0x68) = 2; } else *(volatile u16 *)(H + 0x68) = 0; } } }
static EFI_STATUS EFIAPI rstall(UN n) { us += n; if (!stop && H) chipt(); return 0; }     /* the chip answers while the tool waits */
int main(void) { static F top, dir; static u8 bs[4096]; static SYSTEM_TABLE st; static struct { void *a, *b; } co; setup(&top); setup(&dir); gDir = &dir.p; gTop = &top.p; gStall = (STALL)rstall; gST = &st; st.BS = (void *)bs; co.b = (void *)cprint; st.ConOut = con = (void *)&co;
    for (int i = 24; i < 4096; i += 8) *(void **)(bs + i) = (void *)none; seed = 88172645463325252ull;
    H = mmap((void *)0x2FFF028000ull, 0x4000, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); if (H != (void *)0x2FFF028000ull) { puts("no mapping"); return 2; }
    for (int run = 0; run < 2; run++) { machine(); clean(); D *x = dev(0, 31, 3); W(x, 8, 0x04038031); W(x, 4, 0x00100006); W(x, 0x10, 0xFF028004); W(x, 0x14, 0x2F);
        *(volatile u32 *)(H + 8) = run ? 1 : 0; *(volatile u16 *)(H + 0xE) = run ? 5 : 5; H[0x4C] = run ? 2 : 0; H[0x5C] = run ? 2 : 0; stop = 0; ncmd = 0; audio(); stop = 1;
        printf("run %d: %u commands\n", run, ncmd); CK(has("audio.txt", "10ec0298")); CK(has("audio.txt", "80862809")); CK(has("audio.txt", "high=0000002f")); CK(!has("audio.txt", "skipped")); CK(!bad2);
        CK((*(volatile u32 *)(H + 8) & 1) == (u32)run); CK(H[0x4C] == (run ? 2 : 0) && H[0x5C] == (run ? 2 : 0)); if (!run) show("audio.txt", 900); }
    printf("%s (%d)\n", bad ? "BAD" : "ALL OK", bad); return bad != 0; }
