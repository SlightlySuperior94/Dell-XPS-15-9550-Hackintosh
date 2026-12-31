/* rules.c: which older dumps the replacing rules take, on hist.c's model disk. Built three times: nothing (picker), -DDUMP_DRIVER,
   -DDUMP_DRIVER -DFULL_ONCE. python3 mk.py .. . ; gcc -fshort-wchar -w -O1 -U_FORTIFY_SOURCE -fno-builtin [-D...] rules.c -o rules && ./rules */
#define main hmain
#include "hist.c"
#undef main
static void chip4(NODE *d) { NODE *f = mk_(d, "flash-spi.bin", 0); f->d = calloc(1, 0x400001); f->l = f->dl = 0x400000; }
static int nbad; static void ck(int ok, const char *s) { printf("%s %s\n", ok ? "ok " : "BAD", s); nbad += !ok; }
static NODE *dump(const char *nm, const char *id, int self, const char *mark) {
    NODE *d = mk_(ld(), nm, 1); char t[400]; sprintf(t, "LaptopDump 1.x, X64%s\r\nThis laptop: host bridge 8086:1910 subsystem 1028:06e4\r\n%s", self ? ", started by itself as a driver" : ", started from the picker", id);
    addf(d, "summary.txt", t); addf(d, "usb.txt", "x"); if (mark) addf(d, mark, "LaptopDump 1.7.0, steps left out before: none"); return d;
}
static u32 kMe;
static void start(void) { reset(); fresh(300u << 20, 1u << 20); mk_(root_, "LAPTOP-DUMP", 1); gWatch = 0; gMe = 0x11234; }
/* the dump gets an SMBIOS table of laptop who, as 1.6.x wrote it */
static void table(NODE *d, const char *nm, int who, const char *mk, int uu) { static u8 t[256]; u32 n = smtab_(t, who, mk, uu); NODE *f = mk_(d, nm, 0); put(f, 0, t, n); f->dl = f->l; }
static const char *text(NODE *d, const char *nm) { NODE *f = kid(d, nm); if (!f || !f->d) return ""; f->d[f->l] = 0; return (char *)f->d; }
static int files(NODE *d) { int n = 0; for (int i = 0; i < 256; i++) n += d->k[i] != 0; return n; }
static void open_(void) { static H t; mkh(&t, ld()); gTop = &t.p; }
static int room(void) { static H r; mkh(&r, root_); FILEP *was = gTop; int x = roomfor(&r.p); if (gTop != was) nbad++, puts("BAD gTop"); return x; }
int main(void) {
    char n[20]; ST_.BS = &BS_; ST_.RT = &RS_; gST = &ST_; const char *ID = "Laptop id 1234\r\n", *ID2 = "Laptop id 4321\r\n", *NO = "Laptop id none\r\n";
    /* the driver's limit of 8 */
    start(); for (int i = 0; i < 8; i++) { sprintf(n, "20261201-%06d", i); table(dump(n, "", 1, 0), "smbios-bios.bin", 1, "Dell Inc.", 1); } gTop = 0; (void)idof(1, 1); ck(room() == 1, "8 automatic dumps of this laptop (1.6.2): the driver goes on");
    start(); for (int i = 0; i < 8; i++) { sprintf(n, "20261201-%06d", i); dump(n, ID2, 1, 0); } gTop = 0; ck(room() == 0, "8 dumps of another laptop: it stops");
    start(); for (int i = 0; i < 8; i++) { sprintf(n, "20261201-%06d", i); dump(n, ID, 0, "full-dump.txt"); } gTop = 0; ck(room() == REPLACES, "8 full dumps of this laptop: only a version that replaces them goes on");
    start(); for (int i = 0; i < 8; i++) { sprintf(n, "20261201-%06d", i); dump(n, i < 7 ? ID2 : ID, 1, 0); } gTop = 0; ck(room() == 1, "7 of another laptop and one own: it goes on");
    /* whose dump it is */
    start(); dump("20261201-000001", ID, 0, 0); dump("20261201-000002", ID2, 0, 0); dump("20261201-000003", NO, 0, 0); dump("20261201-000004", "", 0, 0); open_(); gJok = 0; oldlist();
    ck(gNOld == 1 && gOld[0].n[14] == '1' && gUnk == 1, "own id: ours; another id, \"none\", or none and no SMBIOS table: not");
    gMe = 0; oldlist(); ck(gNOld == 0 && gUnk == 1, "a laptop without an id takes none");
    for (int uu = 0; uu < 2; uu++) { static const char *const f[] = {"smbios-bios.bin", "smbios3-bios.bin", "smbios-efi.bin", "smbios3-efi.bin"};
      start(); for (int q = 0; q < 4; q++) { sprintf(n, "20261201-00000%d", q); NODE *d = dump(n, "", 0, 0); if (q > 1) table(d, "smbios-bios.bin", 1, "Apple Inc.", 1); table(d, f[q], 1, "Dell Inc.", uu); }
      table(dump("20261201-000005", "", 0, 0), "smbios-bios.bin", 2, "Dell Inc.", uu); table(dump("20261201-000006", "", 0, 0), "smbios-efi.bin", 1, "Apple Inc.", uu); table(dump("20261201-000007", "", 0, 0), "smbios-mac.bin", 1, "Dell Inc.", uu);
      open_(); gJok = 0; u32 me = idof(1, uu); privadd("KEEP1234", 8); privadd("MORE-5678", 9); u32 np = gNPriv, nu = gNUu; oldlist();
      ck(gNOld == 4 && gOld[3].n[14] == '3' && gOld[0].noid && gUnk == 2, uu ? "before 1.7: ours by the UUID in any of its own tables; not a second laptop's, nor one with the Mac's table alone" : "the same by the serial number, where the UUID is empty");
      ck(gMe == me && gNPriv == np && gNUu == nu && eq(gPriv[np - 1], "MORE-5678", 10) && gPl[np - 1] == 9 && eq(gPriv[0], "SER0007NR", 10), "this laptop's own private strings are unchanged by that"); }
    /* a dump from before 1.7 gets the id before its table goes, so a leftover is still known */
    { start(); NODE *d = dump("20261201-000001", "", 0, "full-dump.txt"); table(d, "smbios-bios.bin", 1, "Dell Inc.", 1); table(d, "flash-spi.bin", 1, "x", 1); open_(); gJok = 0; (void)idof(1, 1); oldlist();
      strcpy(gSm[0].name, "flash-spi.bin"); for (int i = 0; i < 16; i++) gSm[0].dir[i] = (u8)"20261201-000001"[i]; gNSm = 1; int r = rmdump(&gOld[0], 1); ck(!r && !kid(d, "smbios-bios.bin") && !kid(d, "full-dump.txt") && kid(d, "flash-spi.bin") && kid(d, "summary.txt") && files(d) == 3, "only the chip copy the new dump uses is left");
      oldlist(); ck(gNOld == 1 && !gOld[0].noid && gOld[0].chip, "it is still known as this laptop's"); gNSm = 0; ck(rmdump(&gOld[0], 0) && !kid(ld(), "20261201-000001"), "and it goes later");
      start(); d = dump("20261201-000001", "", 0, 0); table(d, "smbios-bios.bin", 1, "Dell Inc.", 1); kid(d, "summary.txt")->ro = 1; open_(); gJok = 0; (void)idof(1, 1); oldlist(); int k = files(d); ck(gNOld == 1 && !rmdump(&gOld[0], 0) && files(d) == k, "if the id can't be written there, nothing of it goes"); }
    /* the owner's files */
    { static const char *const own[] = {"my-notes.txt", "BIOS-1.13.0.bin", "photo.jpg", "bios-chip-old.bin", "flash-spi (1).bin", "DSDT.aml", "backup.rom", "smbios.bin", "._my-notes.txt", "nvme-1-my-notes.bin", "acpi.txt"};
      static const char *const mac[] = {".DS_Store", "._summary.txt", "._.DS_Store", "._flash-spi.bin", "._acpi", "._acpi-orig", "._vars"};
      start(); NODE *d = dump("20261201-000001", ID, 0, 0), *a = mk_(d, "acpi", 1), *v = mk_(d, "vars", 1), *x = mk_(d, "my-folder", 1); addf(x, "cmos.bin", "x"); addf(a, "01-DSDT-CBX3.aml", "x"); addf(a, "DSDT.dsl", "x"); addf(a, "44-FACS.aml", "x"); addf(a, "00-RSDP.bin", "x"); addf(a, ".DS_Store", "x"); addf(a, "09-DBG2-.aml", "x"); addf(v, "Setup-ec87d643.bin", "x"); addf(v, "SD_Card-Boot_x-0a1b2c3d.bin", "x"); addf(v, "my-20261223.txt", "x"); { char z[100]; for (int q = 50; q < 90; q++) { memset(z, 'a', 90); memcpy(z, "01-dsdt-", 8); strcpy(z + q, ".aml"); addf(a, z, "mine"); } addf(a, "01-DSDT-CBX3-patched.aml", "mine"); addf(a, "05-SSDT-CpuPm_fixed.aml", "mine"); addf(a, "05-SSDT-CpuPmTables.aml", "mine"); addf(a, "05-SSDT-CpuPmTab.aml", "x"); }     /* names too long for rmtree */
      for (int i = 0; i < 11; i++) addf(d, own[i], "mine"); for (int i = 0; i < 7; i++) addf(d, mac[i], "x"); addf(d, "flash-spi.bin", "x"); addf(d, "flash-spi-at-00610000.bin", "x"); addf(d, "rom-top4m.bin.same.txt", "x"); addf(d, "media-keys-20261223-101500.txt", "x"); addf(d, "late-disk-2-identify.bin", "x");
      open_(); gJok = 0; oldlist(); int r = rmdump(&gOld[0], 0), all = 1; for (int i = 0; i < 11; i++) if (!kid(d, own[i])) all = 0;
      ck(!r && all && files(d) == 11 + 4 && kid(d, "summary.txt") && files(a) == 1 + 40 + 3 && kid(a, "DSDT.dsl") && kid(a, "01-DSDT-CBX3-patched.aml") && !kid(a, "05-SSDT-CpuPmTab.aml") && files(v) == 1 && files(x) == 1, "the owner's own files and folders stay, the tool's and the Finder's go"); if (!all || files(d) != 15) for (int i = 0; i < 256; i++) if (d->k[i]) printf("   %s\n", d->k[i]->nm); }
    /* what 1.7 left of a dump from 1.6.x when there was no room for a second chip copy: no id and no SMBIOS file, the newer dump names it */
    for (int w = 0; w < 6; w++) { start(); NODE *d = dump("20261201-000001", "", 0, w == 3 ? 0 : "chip-kept.txt"); mk_(d, "flash-spi.bin", 0)->l = 0x400000; rmn(kid(d, "usb.txt")); char t[200];
      sprintf(t, "%sflash-spi.bin: the same as LAPTOP-DUMP\\2026120%d-000001\\flash-spi.bin\r\n", w == 1 ? ID2 : ID, w == 2 ? 2 : 1); dump(w == 4 ? "20261130-000001" : "20261203-000001", t, 0, "full-dump.txt"); if (w == 5) { memcpy(t, ID2, strlen(ID2)); dump("20261204-000001", t, 0, "full-dump.txt"); } strcpy(gDn, "20261205-000001"); open_(); oldlist();
      int in = 0; for (u32 i = 0; i < gNOld; i++) if (gOld[i].n[7] == '1' && gOld[i].n[5] == '2') in = gOld[i].bios == 0x400000;
      ck(in == !!strstr(text(d, "summary.txt"), ID), "the id is written down at once, or not at all"); ck(in == (w == 0 || w == 4) && gUnk == !in, w == 0 ? "a chip copy left by 1.7 is this laptop's when its newer dump names it" : w == 1 ? "not when another laptop's dump does" : w == 2 ? "nor when the dump names another folder" : w == 3 ? "nor any other folder" : w == 4 ? "and in any order on the disk" : "nor when a dump of another laptop names it too"); }
    /* a key record with a name of the owner's own */
    if (REPLACES) { start(); NODE *d = dump("20261201-000001", ID, 0, "full-dump.txt"), *nw = dump("20261202-000001", ID, 0, "full-dump.txt"); addf(d, "media-keys-all.txt", "keyboard     1\r\nkeyboard     2\r\n"); strcpy(gDn, "20261202-000001"); open_(); gDir = 0; replaceold(1);
      ck(kid(nw, "media-keys-20261201-000001.txt") && !kid(nw, "media-keys-all.txt") && kid(d, "media-keys-all.txt"), "a key record under the owner's own name is copied under the tool's"); }

    /* 00-removing.txt can't be written */
    for (int w = 0; w < 2; w++) { start(); NODE *d = dump("20261201-000001", ID, 0, "full-dump.txt"); if (w) { NODE *j = mk_(ld(), "00-removing.txt", 0); j->d = calloc(1, 2049); memset(j->d, ' ', 2048); j->l = j->dl = 2048; j->ro = 1; } else kid(root_, "filler.bin")->l = 0, total_ = used(root_) + 100;
      strcpy(gDn, "20261202-000001"); open_(); gJok = 0; int k = files(d); if (w && REPLACES) { replaceold(0); gSum[gSumLen] = 0; ck(strstr(gSum, "can't be written") != 0, "summary.txt says why"); } oldlist(); (void)rmdump(&gOld[0], 0); NODE *nw = mk_(ld(), "20261202-000001", 1); addf(nw, "hii.bin", "cut"); newdrop("hii.bin"); ck(!kid(nw, "hii.bin"), "a cut file of this run goes all the same"); ck(files(d) == k, w ? "00-removing.txt is locked: nothing is removed" : "no room for 00-removing.txt: nothing is removed"); }
    /* the list of skipped steps, one stick and two laptops */
    { start(); NODE *l = ld(); addf(l, "00-cleaned2.txt", "x"); addf(l, "00-skip.txt", "7\r\n25\r\n"); open_(); gSkip = 0; skipload(); ck(gSkip == (BIT(7) | BIT(25)), "a list from an older version counts for every laptop");
      running(26); ck(!strcmp(text(l, "00-running.txt"), "26 laptop bcde\r\n"), "the running step is written with the laptop"); gMe = 0x1FA05; gSkip = 0; skipload(); ck(gSkip == (BIT(7) | BIT(25)) && strstr(text(l, "00-skip.txt"), "26 laptop bcde") && strstr(text(l, "00-running.txt"), "No step"), "another laptop's step is kept on the list and not skipped here");
      running(5); gSkip = 0; skipload(); ck(gSkip == (BIT(5) | BIT(7) | BIT(25)) && strstr(text(l, "00-skip.txt"), "\r\n5 laptop pkaf\r\n"), "this one's own is");
      gSkip = BIT(9); skipsave(gSkip); ck(strstr(text(l, "00-skip.txt"), "26 laptop bcde") && strstr(text(l, "00-skip.txt"), "9 laptop pkaf") && !strstr(text(l, "00-skip.txt"), "25"), "after R only this laptop's lines are new");
      gMe = 0x11234; gSkip = 0; skipload(); ck(gSkip == BIT(26), "the first laptop still skips its own"); gSkip = 0; skipsave(0); skipload(); ck(gSkip == 0 && strstr(text(l, "00-skip.txt"), "9 laptop pkaf"), "none left for the first, the other's stays");
      gMe = 0; running(33); ck(!strncmp(text(l, "00-running.txt"), "33\r\n", 4) && !strstr(text(l, "00-running.txt"), "laptop"), "a laptop without an id names none"); gSkip = 0; skipload(); ck(gSkip == (BIT(9) | BIT(33)), "and heeds every number"); gMe = 0x11234; gSkip = 0; skipload(); ck(gSkip == BIT(33), "its step counts for all");
      running(12); gMe = 0; gSkip = 0; skipload(); ck(gSkip == (BIT(9) | BIT(12) | BIT(33)) && strstr(text(l, "00-skip.txt"), "12 laptop bcde"), "the id is gone at the picker: the driver's step is still skipped, and keeps its laptop"); gMe = 0x11234; gSkip = 0; skipload(); ck(gSkip == (BIT(12) | BIT(33)), "and at the next driver start"); running(8); running(27); ck(numbits(text(l, "00-running.txt")) == BIT(27), "older versions read the step as before"); }
    /* a step that hung in 1.7 or older, and another laptop starts next */
    { start(); NODE *l = ld(); addf(l, "00-cleaned2.txt", "x"); addf(l, "00-skip.txt", "25 laptop pkaf\r\n"); addf(l, "00-running.txt", "25\r\n        "); open_(); gMe = 0x11234; gSkip = 0; skipload(); ck(gSkip == BIT(25) && strstr(text(l, "00-skip.txt"), "\n25\r\n") && !strstr(text(l, "00-skip.txt"), "bcde") && strstr(text(l, "00-running.txt"), "No step"), "a step without a laptop goes on the list without one");
      int n = kid(l, "00-skip.txt")->l; topput(L"00-running.txt", "25\r\n", 0); gSkip = 0; skipload(); ck(gSkip == BIT(25) && kid(l, "00-skip.txt")->l == n, "once"); gMe = 0x15678; gSkip = 0; skipload(); ck(gSkip == BIT(25), "so the laptop that hung skips it too"); }
    /* R */
    { start(); NODE *l = ld(); addf(l, "00-cleaned2.txt", "x"); addf(l, "00-skip.txt", "25 laptop bcde\r\n27 laptop bcde\r\n7\r\n"); open_(); gMe = 0; gSkip = 0; skipload(); ck(gSkip == (BIT(7) | BIT(25) | BIT(27)), "a laptop without an id skips all of them"); gSkip &= BIT(27); skipsave(gSkip);
      ck(!strcmp(text(l, "00-skip.txt"), "25 laptop bcde\r\n27 laptop bcde\r\n   ") || (strstr(text(l, "00-skip.txt"), "25 laptop bcde\r\n27 laptop bcde\r\n") && !strstr(text(l, "00-skip.txt"), "\n7") && !strstr(text(l, "00-skip.txt"), "\n27\r")), "its R leaves the lines of the others alone, and adds no number twice"); }
    { start(); NODE *l = ld(); addf(l, "00-cleaned2.txt", "x"); addf(l, "00-skip.txt", "25\r\n"); addf(l, "00-running.txt", "25 laptop bcde\r\n"); open_(); gMe = 0x11234; gSkip = 0; skipload(); ck(gSkip == BIT(25) && strstr(text(l, "00-skip.txt"), "25 laptop bcde"), "an own hang is written down beside a number without a laptop"); gMe = 0x15678; skipsave(0); gMe = 0x11234; gSkip = 0; skipload(); ck(gSkip == BIT(25), "and survives another laptop's R"); }
    { start(); NODE *l = ld(); addf(l, "00-cleaned2.txt", "x"); NODE *z = mk_(l, "00-skip.txt", 0); z->d = calloc(1, 19); z->l = z->dl = 18; addf(l, "00-running.txt", "25 laptop bcde\r\n"); open_(); gMe = 0x11234; int ok = 1; for (int i = 0; i < 3; i++) { gSkip = 0; skipload(); ok &= gSkip == BIT(25); } ck(ok, "zeros that a power cut left in the list hide nothing"); }
    /* the one-time clean-up of an old list */
    { start(); NODE *l = ld(); addf(l, "00-skip.txt", "7\r\n25\r\n9 laptop pkaf\r\n11 laptop bcde\r\n"); addf(l, "00-running.txt", "26\r\n"); open_(); gMe = 0x11234; gSkip = 0; skipload(); const char *t = text(l, "00-skip.txt"); ck(gSkip == (BIT(7) | BIT(11)) && strstr(t, "\n7\r\n") && strstr(t, "9 laptop pkaf") && strstr(t, "11 laptop bcde") && !strstr(t, "25") && !strstr(t, "26") && kid(l, "00-cleaned2.txt"), "the clean-up keeps numbers without a laptop as they are"); }
#ifdef FULL_ONCE
    { start(); NODE *l = ld(); open_(); ck(!fulldone(), "no 00-full-done.txt"); addf(l, "00-full-done.txt", "A complete automatic dump is on this volume. Delete this file to make another one at the next start.\r\n"); ck(fulldone(), "00-full-done.txt from an older version counts for all");
      rmn(kid(l, "00-full-done.txt")); addf(l, "00-full-done.txt", ""); ck(fulldone(), "an empty one too"); topput(L"00-full-done.txt", "laptop pkaf: a complete automatic dump\r\n", 1); ck(!fulldone(), "another laptop's does not"); topput(L"00-full-done.txt", "laptop bcde: a complete automatic dump\r\n", 1); ck(fulldone(), "this one's does"); }
#endif
    /* the driver's own */
    start(); dump("20261201-000001", ID, 1, "partial-dump.txt"); dump("20261201-000002", ID, 1, 0); dump("20261201-000003", ID, 1, "full-dump.txt"); dump("20261201-000004", ID, 0, 0); open_(); gJok = 0; oldlist();
    oldself(1); ck(kid(ld(), "20261201-000001") && !kid(ld(), "20261201-000002") && kid(ld(), "20261201-000003") && kid(ld(), "20261201-000004"), "the driver removes its own automatic dump, not a partial or full one, nor the picker's");
    /* the note of a removal that was cut short */
    { const char *w[] = {"digits, file emptied already", "digits, same file", "digits, another file", "folder, empty", "folder, not empty"};
      for (int i = 0; i < 5; i++) { start(); NODE *d = dump("20261201-000001", ID, 0, 0), *f = addf(d, "cmos.bin", i == 0 ? "" : i == 2 ? "ZZZZZZZZZZZZZZZZZZ" : "0123456789abcdefgh"); NODE *r = mk_(d, "rom", 1); if (i == 4) addf(r, "a.rom", "x");
        static char j[2048]; memset(j, ' ', 2048); int k = sprintf(j, i < 3 ? "Being removed: 20261201-000001\\cmos.bin\r\nStarts with: 30313233343536373839616263646566\r\n" : "Being removed: 20261201-000001\\rom\r\nStarts with: -\r\n"); j[k] = ' '; j[510] = j[2046] = '\r'; j[511] = j[2047] = '\n';
        NODE *q = mk_(ld(), "00-removing.txt", 0); q->d = malloc(2049); memcpy(q->d, j, 2048); q->l = q->dl = 2048; open_(); int res = rmresume(); u16 p[64]; const char *s = i < 3 ? "20261201-000001\\cmos.bin" : "20261201-000001\\rom"; int z = 0; for (; s[z]; z++) p[z] = s[z]; p[z] = 0;
        int gone = !kid(d, i < 3 ? "cmos.bin" : "rom"), left = isleft(p); (void)f; ck(res == 1 && gone == (i != 2 && i != 4) && left == !gone, w[i]); } }
    { start(); NODE *q = mk_(ld(), "00-removing.txt", 0); q->d = malloc(2049); memset(q->d, ' ', 2048); memcpy(q->d + 512, "Leave alone: 20261201-000001\\cmos.bin\r\n", 39); q->l = q->dl = 2000; open_(); gJok = 0; ck(isleft(L"20261201-000001\\CMOS.BIN"), "a note cut to 2000 bytes keeps its list"); }
    /* the laptop's id */
    { static u8 t[2][128]; for (int x = 0; x < 2; x++) { u8 *s = t[x]; s[0] = 1; s[1] = 0x1B; s[4] = 1; s[7] = 2; memset(s + 8, 0xFF, 16); memcpy(s + 0x1B, x ? "Acme\0SN98765\0" : "Acme\0SN10345\0", 14); s[0x1B + 14] = 127; s[0x1B + 15] = 4; }
      static const u8 ami[16] = {0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 0, 8, 0, 9}; u32 id[2][3];
      for (int m = 0; m < 3; m++) for (int x = 0; x < 2; x++) { if (m == 1) memcpy(t[x] + 8, ami, 16); if (m == 2) for (int i = 0; i < 16; i++) t[x][8 + i] = i * 3 + x; gNPriv = 0; gMe = 0; gNUu = 0; smpriv(t[x], 64, 0); smid(t[x], 64); id[x][m] = gMe; }
      ck(id[0][0] && id[0][0] != id[1][0], "no UUID: the serial number tells two laptops apart"); ck(id[0][1] == id[0][0] && id[1][1] == id[1][0], "the UUID of AMI's samples counts as none"); ck(id[0][2] && id[0][2] != id[0][0] && id[0][2] != id[1][2], "a real UUID is used");
      t[0][7] = 0; memset(t[0] + 8, 0, 16); gNPriv = 0; gMe = 0; gNUu = 0; smpriv(t[0], 64, 0); smid(t[0], 64); ck(gMe == 0, "neither: no id");
      for (int x = 0; x < 2; x++) { u8 *q = t[x]; memset(q, 0, 128); q[0] = 1; q[1] = 0x1B; q[4] = 1; q[7] = 2; memcpy(q + 8, ami, 16); memcpy(q + 0x1B, "Acme\0Default string\0", 21); u8 *r = q + 0x1B + 21; r[0] = 2; r[1] = 9; r[7] = 1; memcpy(r + 9, x ? "BRD222222\0" : "BRD111111\0", 11); r[20] = 127; r[21] = 4;
        gNPriv = 0; gMe = 0; gNUu = 0; smpriv(q, 128, 0); smid(q, 128); id[x][0] = gMe; }
      ck(id[0][0] && id[1][0] && id[0][0] != id[1][0], "AMI's UUID and no system serial: the board's serial number tells them apart"); }
    { static const char *const ser[] = {"0123456789", "123456789", "0123456789ABCDEF", "BSN12345678901234567", "MB-1234567890", "To be filled by O.E.M.", "PF0ABC12", "LXAKV0X0123456"}; static const u8 uf[3][16] = {{0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 0, 8, 0, 9}, {0x78, 0x56, 0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x90, 0xAB, 0xCD, 0xDE, 0xEF, 0xAA, 0xBB, 0xCC}, {0}};
      for (int i = 0; i < 8; i++) for (int m = 0; m < 3; m++) { u8 t[256]; memset(t, 0, 256); t[0] = 1; t[1] = 0x1B; t[4] = 1; t[7] = 2; memcpy(t + 8, uf[m], 16); int n = 0x1B; n += sprintf((char *)t + n, "Acme") + 1; n += sprintf((char *)t + n, "%s", ser[i]) + 2;
        t[n] = 17; t[n + 1] = 0x1B; t[n + 0x18] = 1; n += 0x1B; n += sprintf((char *)t + n, "A1B2C3D4") + 2; t[n] = 127; t[n + 1] = 4; n += 6; gNPriv = gMe = gNUu = 0; smpriv(t, n, 0); smid(t, n); if (!m || !!gMe != (i > 5)) ck(!!gMe == (i > 5) && gNPriv >= 1, i > 5 ? "a real serial number gives an id" : "a filler does not, nor does the memory module's number"); } }
    /* which chip copy is the better one */
    { static const char *const fl[] = {"  region 1 BIOS: x, readable\r\n  region 2 ME: x, read closed\r\n", "  region 1 BIOS: x, readable\r\n  region 2 ME: x, readable\r\n", "  region 1 BIOS: x, readable\r\nflash-spi.bin: 1 KB; refused by the chipset in region(s) 0 (FF there)", "refused by the chipset in region(s) 10 (FF there)"};
      static const char *const su[] = {"flash-spi.bin: THE SECOND READ DIFFERS at 1\r\n", "flash-spi.bin: not checked, x", "rom-top4m.bin: THE SECOND READ DIFFERS at 1\r\n"}; static const u32 want[] = {0x400002, 0x400004, 0, 0x400000, 0x400001, 0x400001, 0x400002};
      for (int i = 0; i < 7; i++) { start(); NODE *d = dump("20261201-000001", ID, 0, 0); chip4(d); addf(d, "flash.txt", fl[i < 4 ? i : 0]); if (i > 3) { char t[300]; sprintf(t, "%s%s", ID, su[i - 4]); NODE *f = kid(d, "summary.txt"); rmn(f); addf(d, "summary.txt", t); } open_(); u32 z = chipsize(L"20261201-000001"); if (z != want[i]) printf("%d: %x\n", i, z); ck(z == want[i], "the rank of a chip copy: size, regions, second read"); } }
    if (REPLACES) for (int w = 0; w < 4; w++) { char sm[100]; start(); if (w == 3) dump("20261202-000001", ID, 0, "full-dump.txt"); NODE *a = dump("20261201-000001", ID, 0, w ? "chip-kept.txt" : "full-dump.txt"); chip4(a); addf(a, "flash.txt", w ? "x, readable" : "x, readable y, readable");
      if (w) { NODE *b = w == 3 ? kid(ld(), "20261202-000001") : dump("20261202-000001", ID, 0, "full-dump.txt"); addf(b, "flash-spi.bin.same.txt", "\r\n\\LAPTOP-DUMP\\20261201-000001\\flash-spi.bin\r\n"); } NODE *nw = dump("20261203-000001", ID, 0, "full-dump.txt"); chip4(nw); strcpy(gDn, "20261203-000001"); open_(); gDir = 0; gBios = 0x400002; if (w & 1) gSkip = BIT(12); gSumLen = 0; replaceold(0); gSum[gSumLen] = 0; gBios = 0; gSkip = 0; (void)sm;
      ck(!!kid(ld(), "20261201-000001") == (w != 2) && !!kid(ld(), "20261202-000001") == (w & 1), !w ? "a chip copy with one region more stays" : w & 1 ? "a folder that a kept dump has its chip copy in stays" : "both go once the new dump covers them"); }
    { start(); NODE *a = dump("20261201-000001", ID, 0, "full-dump.txt"); chip4(a); addf(a, "flash.txt", "x, readable"); open_(); gJok = 0; oldlist(); gNSm = 1; memcpy(gSm[0].name, "flash-spi.bin", 14); memcpy(gSm[0].dir, gOld[0].n, 32); (void)rmdump(&gOld[0], 1); gNSm = 0; ck(kid(a, "flash.txt") && kid(a, "flash-spi.bin") && kid(a, "chip-kept.txt") && files(a) == 4, "a folder left for its chip copy keeps flash.txt too"); }
#ifdef DUMP_DRIVER
    /* folders that can't go: the versions that start by themselves stop, also when every start leaves one more (REPLACES: its snapshots) */
    for (int w = 0; w < 2; w++) { int k = 0; start(); gWatch = REPLACES; for (; k < 60 && (gTop = 0, room()); k++) { sprintf(n, "20261201-%06d", k); dump(n, w ? ID : NO, 1, gWatch ? "snapshots-only.txt" : 0); }
      ck(k == (w ? 16 : 8), w ? "a file fails at every start: it stops at 16" : "no laptop id: it stops at 8"); }
    gWatch = 0;
#endif
    puts(nbad ? "BAD" : "ALL OK"); return nbad != 0; }
