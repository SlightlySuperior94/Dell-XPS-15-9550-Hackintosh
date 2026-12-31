/* ---- 1.6 (23 Dec 2026, owner): whole memory chips, each read twice.
   The first read goes to the file, the second is compared with the file as read back from the disk. Nothing is ever
   written, erased or unlocked in a chip; only the controllers in front of them get the address and read commands that a
   read needs, and every setting changed for that is put back.
     bios-chip.bin / .txt       the BIOS chip in its real size (or flash-spi.bin where the chipset can read all of it)
     gpu-bios-chip-*.bin        the NVIDIA card's own BIOS chip (G80 - GT21x), gpu-bios-vram-*.bin its copy in video memory
     edid-gpu-*-N.bin           EDID read straight from the display lines of that card
     ethernet-chip-*.bin        the memory of a Broadcom BCM5754 / 5755 / 5764 / 5784 / 5787 network chip
     wifi-chip-*.bin            the memory of an Intel 4965 / 5000 or Broadcom 43xx Wi-Fi card
     chips-not-read.txt         what can't be read by software, and why
     md5.txt                    MD5 of every binary file of the dump ---- */
#ifndef MOCK_MMIO
static u32 rr(u64 a) { return *(volatile u32 *)(UN)a; }
static void rw(u64 a, u32 v) { *(volatile u32 *)(UN)a = v; }
static u16 rr16(u64 a) { return *(volatile u16 *)(UN)a; }
#endif
typedef struct { u32 h[4]; u64 n; u8 b[64]; } MD5;
static void md5_blk(u32 *h, const u8 *p) {
    static const u8 r[16] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};
    static const u32 K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    u32 a = h[0], b = h[1], c = h[2], d = h[3];
    for (u32 i = 0; i < 64; i++) {
        u32 f, g, q = i >> 4;
        if (q == 0) { f = (b & c) | (~b & d); g = i; } else if (q == 1) { f = (d & b) | (~d & c); g = 5 * i + 1; }
        else if (q == 2) { f = b ^ c ^ d; g = 3 * i + 5; } else { f = c ^ (b | ~d); g = 7 * i; }
        const u8 *w = p + 4 * (g & 15); u32 n = r[q * 4 + (i & 3)];
        f += a + K[i] + ((u32)w[0] | (u32)w[1] << 8 | (u32)w[2] << 16 | (u32)w[3] << 24);
        a = d; d = c; c = b; b += f << n | f >> (32 - n);
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}
static void md5_start(MD5 *m) { m->h[0] = 0x67452301; m->h[1] = 0xEFCDAB89; m->h[2] = 0x98BADCFE; m->h[3] = 0x10325476; m->n = 0; }
static void md5_add(MD5 *m, const u8 *p, u32 n) { while (n--) { m->b[m->n++ & 63] = *p++; if (!(m->n & 63)) md5_blk(m->h, m->b); } }
static void md5_end(MD5 *m, char *o) {
    u64 bits = m->n << 3; u8 x = 0x80, l[8];
    md5_add(m, &x, 1); x = 0;
    while ((m->n & 63) != 56) md5_add(m, &x, 1);
    for (int i = 0; i < 8; i++) l[i] = (u8)(bits >> (8 * i));
    md5_add(m, l, 8);
    for (int i = 0; i < 32; i++) o[i] = "0123456789abcdef"[m->h[i >> 3] >> (8 * (i >> 1 & 3) + (i & 1 ? 0 : 4)) & 15];
    o[32] = 0;
}
static char gMdTxt[8192]; static UN gMdLen;                  /* md5.txt, as macOS's md5 prints it */
static void md5s(const char *s) { while (*s && gMdLen < sizeof(gMdTxt)) gMdTxt[gMdLen++] = *s++; }
static void md5_note(const char *name, const char *v) { md5s("MD5 ("); md5s(name); md5s(") = "); md5s(v); md5s("\n"); fwrite_all("md5.txt", gMdTxt, gMdLen); }
typedef int (*CHIPRD)(void *cx, u32 a, u32 n, u8 *out);      /* n is 64 KB at most; 0 = this block could not be read */
static char gMd[33]; static u32 gDiff;
static u32 gBios;                                   /* the largest chip copy this run has, read twice (+ 2 for each readable region) */
static char gSame[64]; static u32 gSameN;           /* 1.7: "" = written; else where the copy is, and how many 64 KB blocks differ from it */
static int sameold(const char *name, CHIPRD rd, void *cx, u32 total); static int chiproom(u32 total);      /* ld17r.inc */
/* 0 no file, 1 both reads agree, 2 they differ (first place in gDiff), 3 written, but a read failed: not (fully) compared */
static int chipsave(const char *name, CHIPRD rd, void *cx, u32 total) {
    gSame[0] = 0; gSameN = 0; if (sameold(name, rd, cx, total)) { if (total > gBios) gBios = total; return 1; }
    static MD5 m; u8 *b2 = big + 0x80000; int bad = 0;
    if (!chiproom(total)) { gLost = 1; sum(name); sum(": left out, not enough free space\r\n"); return 0; }
    FILEP *f = fopenw(name);
    if (!f) { gLost = 1; sum(name); sum(": cannot be created\r\n"); return 0; }
    md5_start(&m);
    for (u32 a = 0; a < total; a += 0x10000) {
        u32 n = total - a < 0x10000 ? total - a : 0x10000; UN w = n;
        if (!rd(cx, a, n, big)) bad = 1;
        md5_add(&m, big, n);
        if (f->Write(f, &w, big) || w != n) { gLost = 1; f->Close(f); newdrop(name); sum(name); sum(": NOT written, the write failed (volume full?)\r\n"); return 0; }
        if (!(a & 0xFFFFF)) say(L".");
    }
    f->Close(f);
    md5_end(&m, gMd); md5_note(name, gMd);
    if (bad) { gLost = 1; sum(name); sum(": a part could not be read, not checked by a second read\r\n"); return 3; }
    f = fopenw(name);
    if (!f) { gLost = 1; sum(name); sum(": not checked, it could not be opened again\r\n"); return 3; }
    for (u32 a = 0; a < total; a += 0x10000) {
        u32 n = total - a < 0x10000 ? total - a : 0x10000; UN w = n;
        if (f->SetPosition(f, a) || f->Read(f, &w, b2) || w != n || !rd(cx, a, n, big)) {
            gLost = 1; f->Close(f); sum(name); sum(": not checked, the file or the chip could not be read again\r\n"); return 3;
        }
        for (u32 i = 0; i < n; i++) if (big[i] != b2[i]) {
            gDiff = a + i; gLost = 1; f->Close(f);
            sum(name); sum(": THE SECOND READ DIFFERS at "); sumhx(gDiff, 6); sum(", don't rely on this file\r\n");
            return 2;
        }
        if (!(a & 0xFFFFF)) say(L".");
    }
    f->Close(f); if (total > gBios) gBios = total;
    return 1;
}
static void chipres(const char *what, const char *name, u32 total, int r) {   /* one line in the open text and in chips.txt */
    ps(what); ps(": "); 
    if (!r) { ps("not written, see summary.txt\r\n"); return; }
    ps(name); if (gSame[0]) { ps(" (no room for a second copy: the same as LAPTOP-DUMP\\"); ps(gSame); if (gSameN) ps(" with the -at- files put in"); ps("; summary.txt says if it could be moved here at the end)"); } ps(", "); dec(total); ps(" bytes, MD5 in md5.txt");
    ps(r == 1 ? ", second read identical\r\n" : r == 2 ? ", THE SECOND READ DIFFERS\r\n" : ", NOT CHECKED by a second read, see summary.txt\r\n");
    chip(what); chip(": "); chipdec(total); chip(" bytes, "); chip(name); chip(r == 1 ? ", read twice, identical\r\n" : ", NOT reliable, see summary.txt\r\n");
    if (r == 1) { sum(name); sum(": read twice, identical\r\n"); }
}
static int memrd(void *cx, u32 a, u32 n, u8 *out) { u64 b = *(u64 *)cx + a; for (u32 i = 0; i < n; i += 4) *(u32 *)(out + i) = rr(b + i); return 1; }
static int same(u64 a, u64 b, u32 n) { for (u32 i = 0; i < n; i += 4) if (rr(a + i) != rr(b + i)) return 0; return 1; }

