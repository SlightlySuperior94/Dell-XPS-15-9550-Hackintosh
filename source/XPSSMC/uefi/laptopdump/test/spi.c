/* 1.6.1: the whole flash step on a mapped register model. gcc -fshort-wchar -w -g -fno-builtin -fsanitize=undefined (no address check: it owns this range) */
#include "chips.c"
#include <sys/mman.h>
static u8 *chip_; static u32 refuse;
int tspi(u32 ad, u8 *o) { if (ad == refuse) return 0; for (int i = 0; i < 64; i++) o[i] = chip_[ad + i]; return 1; }
static int run(const char *t, u32 frap, u32 rf, int whole, const char *want) {
    volatile u32 *s = (void *)(UN)0xFED1F800u; printf("== %s\n", t);
    for (int i = 0; i < 64; i++) fs[i].used = 0; gLost = 0; gSumLen = 0; gSpiHole[0] = 0; gSpiWhole = 0; refuse = rf;
    *(volatile u16 *)((UN)s + 4) = 0xC000; s[0x50 / 4] = frap; s[0x54 / 4] = 0; s[0x58 / 4] = 0x03FF0200; s[0x5C / 4] = 0x01FF0001; s[0x60 / 4] = 0x00001FFF; s[0x64 / 4] = 0x00001FFF;
    spiflash(); bioschip(); F *f = find("flash-spi.bin"), *b = find("bios-chip.txt");
    int ok = f && f->l == 0x400000 && gSpiWhole == whole && (whole ? !gSpiHole[0] && !find("bios-chip.bin") : find("bios-chip.bin") != 0)
        && (!want || memmem_(b->d, b->l, want) && memmem_(find("flash.txt")->d, find("flash.txt")->l, want)) && memmem_(b->d, b->l, "Windows") && !memmem_((u8 *)gSum, gSumLen, "DIFFERS");
    printf("  whole %d lost %d hole \"%s\" %s\n", gSpiWhole, gLost, gSpiHole, ok ? "OK" : "BAD"); if (!ok) { printf("%.*s", (int)gSumLen, gSum); show("flash.txt"); show("bios-chip.txt"); }
    return !ok; }
int spimain(void) {
    static F top, dir; setup(&top); setup(&dir); *(void **)&dir.p.Open = f_o; *(void **)&top.p.Open = f_o; gDir = &dir.p; gTop = &top.p; gStall = (STALL)m_stall;
    bios = malloc(0x400000); fill(bios, 0x400000); chip_ = bios; biosz = 0x400000; gDev[0] = 0; gNDev = 1;
    if (mmap((void *)0xFED1F000, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 2;
    int bad = run("all regions open", 0xFFFF, ~0u, 1, 0);
    bad |= run("ME closed", 0x0B, ~0u, 0, "ME");
    bad |= run("a block in the middle of BIOS refused", 0xFFFF, 0x300000, 0, "BIOS");
    { F *f = find("flash-spi.bin"); int ok = eq(f->d, bios, 0x300000) && f->d[0x300000] == 0xFF && f->d[0x3FFFFF] == 0xFF; printf("  data kept up to the refusal %s\n", ok ? "OK" : "BAD"); bad |= !ok; }
    puts(bad ? "BAD" : "ALL OK"); return bad; }
