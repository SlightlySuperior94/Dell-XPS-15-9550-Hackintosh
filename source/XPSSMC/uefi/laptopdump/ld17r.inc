/* ---- 1.7 (owner, 23 Dec 2026: a new dump replaces the older ones) ----
   Only folders of this tool in \LAPTOP-DUMP go: named YYYYMMDD-HHMMSS, with a summary.txt that names this laptop's own host
   bridge, subsystem and laptop id. Another laptop's dumps on the same stick, and folders that can't be told, stay.
   1.7.1: a dump from before 1.7 names no laptop id. It is worked out from the SMBIOS table in it (oldid).
   Nothing is removed before the new dump is complete. An older dump stays when it has a step the new one skipped or the better copy
   of the BIOS chip. Only when room is short, unfinished leftovers (and dumps a better one covers) go before the dump.
   The record with the most special keys is carried over if the new one has fewer: nobody has to press them all again.
   When there is no room for a second copy of the BIOS chip, the new dump uses the older folder's copy (sameold). It is then moved
   into the new folder at the end, and checked, before the older folder goes.
   full-dump.txt goes first and summary.txt last: a power cut in between leaves a folder that is not taken for a complete dump
   and that the next complete dump still knows as this laptop's.
   A power cut in the middle of one removal: FAT drivers give a file's clusters back before its name is gone (EDK2 flushes the FAT
   first and leaves no dirty flag). The name then points at clusters that newer files get, and removing it later would break those.
   So every name goes into 00-removing.txt before its file goes, and the next start finishes that one before it writes anything.
   If something else (OpenCore's log, another system) got those clusters in between, the name goes on the list at the end of
   00-removing.txt and is never read, written or removed again: as long as it stays, nothing that uses the clusters now is harmed. */
/* full: ran to its end, skip = the steps it left out or its version did not have. bios: its largest whole copy of the BIOS chip.
   chip: only a chip copy is left in it. snap: only input snapshots. self: made by the driver. size: its files at the top.
   noid: from before 1.7, its summary.txt has no laptop id */
typedef struct { u16 n[16]; u64 skip, size; u32 bios; u8 full, chip, snap, self, noid; } OLD;
static OLD gOld[48]; static u32 gNOld, gUnk;        /* this laptop's older dumps, and how many of this model can't be told */
static struct { char name[40], md[33]; u16 dir[16]; u32 total, nd, da[14]; } gSm[4]; static u32 gNSm;    /* chip copies used from an older folder */

static u16 *pth(const u16 *dir, const char *file) {  /* DIR\file for gTop */
    static u16 p[2][96]; static int t; u16 *o = p[t ^= 1]; int n = 0;
    while (dir[n] && n < 15) { o[n] = dir[n]; n++; }
    o[n++] = '\\'; while (*file && n < 95) o[n++] = (u8)*file++;
    o[n] = 0; return o;
}
static int weq(const u16 *w, const char *s) { while (*s && *w == (u8)*s) { w++; s++; } return !*s && !*w; }
static int wsame(const u16 *a, const u16 *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int wlater(const u16 *a, const u16 *b) { while (*a && *a == *b) { a++; b++; } return *a > *b; }     /* the names are dates */
static int isleft(const u16 *path);
static u32 slurp(const u16 *path, u8 *b, u32 cap) {
    FILEP *f = 0; UN n = cap - 1;
    if (isleft(path) || gTop->Open(gTop, &f, path, MODE_READ, 0)) return 0;
    if (f->Read(f, &n, b)) n = 0;
    f->Close(f); b[n] = 0; return (u32)n;
}
static int holds(const u8 *b, u32 n, const char *q) {
    u32 l = 0; while (q[l]) l++;
    for (u32 i = 0; i + l <= n; i++) if (b[i] == (u8)q[0] && eq(b + i, q, l)) return 1;
    return 0;
}
/* == removing one name, see the top == */
static FILEP *gRm;
static char gJ[2048]; static u8 gJok;               /* 00-removing.txt: 320 bytes for the name being removed, from 512 on the names to leave alone */
static void jload(void) {
    FILEP *f = 0; UN n = sizeof(gJ); gJok = 1; memset(gJ, ' ', sizeof(gJ));      /* a shorter file keeps its list */
    if (!gTop->Open(gTop, &f, L"00-removing.txt", MODE_READ, 0)) { if (f->Read(f, &n, gJ)) n = 0; f->Close(f); } else n = 0;
    if (n < sizeof(gJ)) { gJ[510] = gJ[2046] = '\r'; gJ[511] = gJ[2047] = '\n'; }
}
static int jput(void) {                             /* always over what was there: the file is never emptied or removed */
    UN z = sizeof(gJ); int ok = 0;
    if (!gRm && gTop->Open(gTop, &gRm, L"00-removing.txt", MODE_CREATE, 0)) { gRm = 0; return 0; }
    if (!gRm->SetPosition(gRm, 0)) ok = !gRm->Write(gRm, &z, gJ) && z == sizeof(gJ);
    return !gRm->Flush(gRm) && ok;                  /* a new file's name gets its cluster only now, and a drive may not put it off */
}
static int rmsay(const char *s, u32 n) {
    if (!gJok) jload();
    memset(gJ, ' ', 320); memcpy(gJ, s, n); gJ[318] = '\r'; gJ[319] = '\n'; return jput();
}
static void rmdone(void) { if (gRm) { rmsay("Nothing is being removed.\r\n", 27); gRm->Close(gRm); gRm = 0; } }
static const char gLv[] = "Leave alone: ";
static u32 low(u32 c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int isleft(const u16 *path) {                /* on the list, or inside a folder that is */
    if (!gJok) jload();
    for (u32 i = 512; i + 14 < sizeof(gJ); i++) {
        if (!eq(gJ + i, gLv, 13)) continue;
        u32 j = i + 13, k = 0; while (j < sizeof(gJ) && gJ[j] != '\r' && low(path[k]) == low((u8)gJ[j])) { j++; k++; }
        if (k && j < sizeof(gJ) && gJ[j] == '\r' && (!path[k] || path[k] == '\\')) return 1;
    }
    return 0;
}
static int leave(const u16 *path) {                 /* 1 = on the list, and that is on the disk */
    u32 i = 512, l = 0; while (path[l]) l++;
    if (isleft(path)) return 1;
    while (i + 13 < sizeof(gJ) && eq(gJ + i, gLv, 13)) { while (i < sizeof(gJ) && gJ[i] != '\n') i++; i++; }
    if (i + 13 + l + 4 > sizeof(gJ)) return 0;
    memcpy(gJ + i, gLv, 13); i += 13;
    for (u32 k = 0; k < l; k++) gJ[i++] = (char)path[k];
    gJ[i++] = '\r'; gJ[i] = '\n'; return jput();
}
static void leftsum(void) {                         /* for summary.txt */
    char t[200]; int some = 0;
    for (u32 i = 512; gJok && i + 14 < sizeof(gJ) && eq(gJ + i, gLv, 13); i++) {
        u32 n = 0; for (i += 13; i < sizeof(gJ) && gJ[i] != '\r' && n < 199; i++) t[n++] = gJ[i];
        if (!some++) sum("Copy this dump to another disk before you repair this partition: a repair can cut the newer one of two files that share space\r\n");
        t[n] = 0; i++; sum("Left alone: \\LAPTOP-DUMP\\"); sum(t); sum(" (the power went off while it was removed, and its space can belong to something newer now)\r\n");
    }
}
static int rmhead(const u16 *path, char *o) {       /* how the file starts, 32 digits. 0 = empty, a folder, or not readable */
    FILEP *f = 0; u8 h[16] = {0}; UN n = 16;
    if (gTop->Open(gTop, &f, path, MODE_READ, 0)) return 0;
    if (f->Read(f, &n, h)) n = 0;
    f->Close(f);
    for (int i = 0; i < 16; i++) { o[2 * i] = "0123456789abcdef"[h[i] >> 4]; o[2 * i + 1] = "0123456789abcdef"[h[i] & 15]; }
    return (int)n;
}
static int there(const u16 *path) { FILEP *f = 0; if (gTop->Open(gTop, &f, path, MODE_READ, 0)) return 0; f->Close(f); return 1; }
/* 1 = the name is gone. A folder must be empty. 1.7.1: nothing is removed when 00-removing.txt can't be written (read-only, no room), but newdrop's.
   noted: the note on the disk names it already */
static int zapn(const u16 *path, int noted) {
    char t[240]; u32 n = 15; FILEP *f = 0;
    if (isleft(path)) return 0;
    memcpy(t, "Being removed: ", 15);
    for (u32 i = 0; path[i]; i++) { if (path[i] < 0x20 || path[i] > 0x7E || n > 180) return 0; t[n++] = (char)path[i]; }     /* no name of this tool */
    memcpy(t + n, "\r\nStarts with: ", 15); n += 15;
    if (rmhead(path, t + n)) n += 32; else t[n++] = '-';
    t[n++] = '\r'; t[n++] = '\n';
    if (gTop->Open(gTop, &f, path, MODE_RW, 0)) return !there(path);
    if (!rmsay(t, n) && !noted) { f->Close(f); return 0; }
    fdrop(f); return !there(path);
}
static int zap(const u16 *path) { return zapn(path, 0); }
static void newdrop(const char *name) {             /* a file of the new dump. It goes without a note too: cut off, it would pass for a whole one */
    u16 dn[16]; for (int k = 0; k < 16; k++) dn[k] = (u8)gDn[k];
    if (gTop) { (void)zapn(pth(dn, name), 1); rmdone(); }
}
static int cantrm(void) {                           /* 1.7.1: 1 = 00-removing.txt can't be written, so the older dumps stay */
    int can = rmsay("Nothing is being removed.\r\n", 27); rmdone(); if (can) return 0;
    say(L"\r\nThe older dumps stay: \\LAPTOP-DUMP\\00-removing.txt can't be written (locked, or no room).\r\n");
    sum("The older dumps stay: \\LAPTOP-DUMP\\00-removing.txt can't be written (locked, or no room)\r\n"); return 1;
}
/* is it still what the note says? Then its clusters are still free, or it was not touched yet */
static int intact(const u16 *p, const u8 *note) {
    static u64 e[128]; FILEP *f = 0; UN z = sizeof(e); char h[32]; int ok = 0;
    if (note[0] != '-' && rmhead(p, h)) return eq(note, h, 32);       /* emptied already: it owns no clusters, its size is looked at below */
    if (gTop->Open(gTop, &f, p, MODE_READ, 0)) return 0;
    if (!f->GetInfo(f, &gFileInfo, &z, e)) {
        if (!(e[9] & ATTR_DIR)) ok = !e[1];         /* an empty file */
        else for (int i = 0; i < 3; i++) {          /* an empty folder: . and .. */
            const u16 *w = (const u16 *)e + 40; z = sizeof(e);
            if (f->Read(f, &z, e)) break;
            if (!z) { ok = i == 2; break; }
            if (!(e[9] & ATTR_DIR) || !weq(w, i ? ".." : ".")) break;
        }
    }
    f->Close(f); return ok;
}
/* At the start, before anything is written: a removal that the power cut short is finished, its clusters are still free then.
   0 = that name can neither be removed nor put on the list */
static int rmresume(void) {
    u32 k = 15, i = 0; u16 p[200];
    jload();
    if (!eq(gJ, "Being removed: ", 15)) return 1;
    while (k < 320 && gJ[k] != '\r' && i < 199) p[i++] = (u8)gJ[k++];
    p[i] = 0; k += 15;                              /* CR, LF, "Starts with: " */
    if (!i || k + 32 > 320) return 1;
    if (there(p) && !(intact(p, (const u8 *)gJ + k) && zapn(p, 1)) && !leave(p)) { if (gRm) gRm->Close(gRm); gRm = 0; return 0; }
    if (i > 12 && weq(p + i - 12, "\\summary.txt") && !isleft(p)) { p[i - 12] = 0; (void)zap(p); }     /* the last file of a folder: the empty folder too */
    rmsay("Nothing is being removed.\r\n", 27); rmdone();
    return 1;
}
/* the record with the most special keys in a folder, more than *best: how many lines with keys, and its name */
static int keybest(const u16 *dir, u64 *best, char *name) {
    static u64 b[128]; FILEP *d = 0; int hit = 0;
    if (gTop->Open(gTop, &d, dir, MODE_READ, 0)) return 0;
    for (int i = 0; i < 1000; i++) {
        UN z = sizeof(b); const u16 *w = (const u16 *)b + 40; char a[40]; int k = 0;
        if (d->Read(d, &z, b) || !z) break;
        while (w[k] && k < 39) { a[k] = (char)w[k]; k++; }
        a[k] = 0;
        if (w[k] || b[9] & ATTR_DIR || k < 14 || !eq(a, "media-keys", 10) || b[1] > 0x80000) continue;
        u32 n = slurp(pth(dir, a), big, 0x80001), c = 0;
        for (u32 j = 0; j + 13 <= n; j++) if (eq(big + j, "keyboard     ", 13) || eq(big + j, "EC event   Q", 12)) c++;     /* not touchpad bytes, EC RAM or GPIO */
        if (c <= *best) continue;
        *best = c; memcpy(name, a, (UN)k + 1); hit = 1;
    }
    d->Close(d); return hit;
}
static void samename(char *o, const char *name) { u32 k = 0; for (; name[k] && k < 40; k++) o[k] = name[k]; memcpy(o + k, ".same.txt", 10); }
static u64 fsz(const u16 *dir, const char *name) {
    static u64 e[128]; FILEP *f = 0; UN z = sizeof(e);
    const u16 *p = pth(dir, name); if (isleft(p) || gTop->Open(gTop, &f, p, MODE_READ, 0)) return 0;
    int bad = f->GetInfo(f, &gFileInfo, &z, e) != 0; f->Close(f); return bad ? 0 : e[1];
}
/* the largest whole copy of the BIOS chip in a folder. Beside a .same.txt it was cut off, and one with a refused region has a hole.
   1.7.1: the size, plus 2 for each region the chipset let us read (as gBios), less 1 when it was not confirmed by a second read */
static int count(const u8 *b, u32 n, const char *s) { u32 l = 0; int c = 0; while (s[l]) l++; for (u32 i = 0; i + l <= n; i++) c += eq(b + i, s, l); return c; }
static u32 chipsize(const u16 *dir) {
    static const char *const c[] = {"flash-spi.bin", "bios-chip.bin", "rom-top4m.bin"}; static const char q[] = "refused by the chipset in region(s)";
    static const char *const un[] = {": THE SECOND READ DIFFERS", ": a part could not be read", ": not checked"};
    char sn[64], t[40]; u64 best = 0;
    for (int i = 0; i < 3; i++) {
        u64 z = fsz(dir, c[i]); samename(sn, c[i]);
        if (!z || z > 0x4000000 || fsz(dir, sn)) continue;
        if (!i) {
            u32 n = slurp(pth(dir, "flash.txt"), big, 0x20000), j = 0, k = 0;
            while (j + sizeof(q) <= n && !eq(big + j, q, sizeof(q) - 1)) j++;
            if (j + sizeof(q) <= n) for (j += sizeof(q) - 1; k < 39 && (big[j] == ' ' || (big[j] >= '0' && big[j] <= '9')); j++) t[k++] = (char)big[j];
            t[k] = 0; if (numbits(t) & 0xFF || eq(t, " 0", 2)) continue;      /* numbits leaves out 0 */
            z += 2 * (u32)count(big, n, ", readable");
        }
        u32 n = slurp(pth(dir, "summary.txt"), big, 0x20000), l = 0; while (c[i][l]) l++;
        for (int j = 0; j < 3; j++) { memcpy(sn, c[i], l); u32 k = 0; do sn[l + k] = un[j][k]; while (un[j][k++]); if (holds(big, n, sn)) { z--; break; } }
        if (z > best) best = z;
    }
    return (u32)best;
}
static void idline(char *o) { char t[9]; hxto8(t, gMe); memcpy(o, "\r\nLaptop id 0000\r\n", 19); memcpy(o + 12, t + 4, 4); }     /* o: 19 bytes */
static u32 oldid(const u16 *dir);                   /* ld17u.inc */
static int named(const u16 *dir) {                  /* this laptop's id into the summary.txt of its dump from before 1.7; 1 = it is there */
    char me[19]; idline(me);
    for (int i = 0; !holds(big, slurp(pth(dir, "summary.txt"), big, 0x20000), me); i++) { if (i) return 0; topput(pth(dir, "summary.txt"), me, 1); }
    return 1;
}
/* 1.7 left only the chip copy of an older dump behind when the new one uses it, without an id and without the SMBIOS file:
   it is this laptop's when a dump of this laptop names it, and no other laptop's does. all: the n folders */
/* 1.7.1: does a say that its chip copy is in the folder of o? */
static int names(const OLD *a, const OLD *o) {
    static const char *const c[] = {"flash-spi.bin", "bios-chip.bin", "rom-top4m.bin"}; char sn[64], q[] = "LAPTOP-DUMP\\YYYYMMDD-HHMMSS";
    for (int k = 0; k < 15; k++) q[12 + k] = (char)o->n[k];
    for (int i = 0; i < 3; i++) { samename(sn, c[i]); if (fsz(a->n, sn) && holds(big, slurp(pth(a->n, sn), big, 0x1000), q)) return 1; }
    return 0;
}
static int usedhere(const u16 *dir, u16 (*all)[16], u32 n) {
    char me[19], q[] = "the same as LAPTOP-DUMP\\YYYYMMDD-HHMMSS\\"; idline(me);
    for (int k = 0; k < 15; k++) q[24 + k] = (char)dir[k];
    int r = 0; for (u32 j = 0; j < n; j++) {
        u32 l = slurp(pth(all[j], "summary.txt"), big, 0x20000); if (!holds(big, l, q)) continue;
        if (!holds(big, l, me)) return 0;
        r = 1;
    }
    return r;
}
static void oldlist(void) {
    static u64 b[128]; static u16 all[48][16]; char id[] = "host bridge 0000:0000 subsystem 0000:0000"; u32 h = cfg(0, 0, 0, 0), s = cfg(0, 0, 0, 0x2C), n = 0; char t[9];
    gNOld = gUnk = 0;
    if (!gTop || h == 0xFFFFFFFFu || !h) return;
    hxto8(t, h); memcpy(id + 12, t + 4, 4); memcpy(id + 17, t, 4); hxto8(t, s); memcpy(id + 32, t + 4, 4); memcpy(id + 37, t, 4);     /* as step 4 writes it */
    if (gTop->SetPosition(gTop, 0)) return;
    for (int i = 0; i < 1000 && n < 48; i++) {
        UN z = sizeof(b); const u16 *w = (const u16 *)b + 40; int k = 0, me = 1;
        if (gTop->Read(gTop, &z, b) || !z) break;
        if (!(b[9] & ATTR_DIR)) continue;
        for (; k < 15 && (k == 8 ? w[k] == '-' : w[k] >= '0' && w[k] <= '9'); k++) if (w[k] != (u8)gDn[k]) me = 0;
        if (k != 15 || w[15] || me || isleft(w)) continue;
        for (k = 0; k < 16; k++) all[n][k] = w[k];
        n++;
    }
    gTop->SetPosition(gTop, 0);
    for (u32 i = 0; i < n; i++) {
        OLD o; FILEP *d = 0; memcpy(o.n, all[i], 32); u32 l = slurp(pth(o.n, "summary.txt"), big, 0x20000);
        char me[19]; idline(me);
        int has = l && holds(big, l, "\r\nLaptop id ");
        if (!l || !holds(big, l, id) || (has && !(gMe && holds(big, l, me)))) continue;      /* another laptop, or another one of this model */
        o.self = (u8)holds(big, l, ", started by itself as a driver"); o.skip = 0; o.size = 0; o.noid = !has;
        if (!has) { u32 x = oldid(o.n); 
            if (!x && gMe && fsz(o.n, "chip-kept.txt") && usedhere(o.n, all, n)) { x = gMe; o.noid = !named(o.n); }     /* now: the dump that names it can go first */
            if (!gMe || !x) gUnk++; if (!gMe || x != gMe) continue; }
        l = slurp(pth(o.n, "full-dump.txt"), big, 0x1000); o.full = l != 0;
        for (u32 j = 0; j + 14 < l; j++) if (eq(big + j, "LaptopDump 1.", 13)) {
            if (big[j + 14] == '.' && big[j + 13] < '7') o.skip |= ~0ULL << 31;      /* before 1.7 there were 30 steps, before 1.6 27 */
            if (big[j + 14] == '.' && big[j + 13] < '6') o.skip |= ~0ULL << 28;
            break;
        }
        for (u32 j = 0; j + 8 < l; j++) if (eq(big + j, "before:", 7)) { o.skip |= numbits((const char *)big + j); break; }
        o.chip = fsz(o.n, "chip-kept.txt") != 0; o.snap = fsz(o.n, "snapshots-only.txt") != 0; o.bios = chipsize(o.n);
        if (gTop->Open(gTop, &d, o.n, MODE_READ, 0)) continue;
        for (int k = 0; k < 1000; k++) { UN z = sizeof(b); if (d->Read(d, &z, b) || !z) break; if (!(b[9] & ATTR_DIR)) o.size += b[1]; }
        d->Close(d); gOld[gNOld++] = o;
    }
}
static int covers(u64 skip, const OLD *o) { return !o->full || !(skip & PICKSTEPS & ~o->skip); }     /* every step o has is in a dump that left out skip */
/* Only names this tool writes are removed (and what a Mac's Finder adds to them): the owner's own files stay. It matters after a power
   cut too: a folder that was just growing then shows whatever its new cluster held before as names, and those can point anywhere.
   1.7.1: the names themselves, from 1.0 on; up to 1.7 any .txt, .bin, .aml, .rom and .bmf file went.
   # = one digit 0-9 a-f, @ = one letter, digit or _ (a "?" would make trigraphs), * = up to 8 letters or digits (a table's id),
   % = up to 35 letters, digits, - or _ (a variable's name).
   A new file name of this tool goes in here too: test/names.sh looks for it */
static u16 gRp[200];
static const char kDirs[] = "acpi acpi-orig pciext rom vars ", kNames[] =
    "00-log.txt acpi-orig.txt audio.txt bios-chip.txt boot-options.txt cardreader.txt chip-kept.txt chips.txt chips-not-read.txt "
    "chipset.txt cmos.txt cpu.txt cpu-all.txt dell-smbios.txt disks.txt disks-late.txt dpcd.txt edid.txt edid-late.txt "
    "ethernet-chip.txt flash.txt full-dump.txt gop.txt gpio.txt gpu-chip.txt gpu-memory.txt graphics.txt hostbridge.txt igpu.txt "
    "input.txt input-late-#.txt md5.txt media-keys.txt media-keys-########-######.txt memmap.txt msr.txt msr-all.txt nvme.txt "
    "partial-dump.txt pci.txt pmc.txt ps2.txt roms.txt smbus.txt snapshots-only.txt summary.txt superio.txt thunderbolt.txt tpm.txt "
    "uefi-images.txt uefi-protocols.txt uefi-tables.txt uefi-vars.txt usb.txt usb-late.txt vpd.txt wifi-chip.txt wmi.txt xhci.txt "
    "acpi-@@@@.bin bios-chip.bin cmos.bin cmos-ext.bin disk-#-identify.bin late-disk-#-identify.bin dmibar.bin ec-1.bin ec-2.bin "
    "ec-####-####.bin edid-active-#.bin edid-aux.bin edid-discovered-#.bin edid-gpu-##-##-#-#.bin late-edid-active-#.bin "
    "late-edid-discovered-#.bin epbar.bin ethernet-chip-##-##-#.bin flash-spi.bin gpu-bios-chip-##-##-#.bin gpu-bios-ram.bin "
    "gpu-bios-vram-##-##-#.bin gpu-nvhm.bin hii.bin igd-opregion.bin igd-vbt.bin io-gpio.bin io-pm.bin mchbar.bin mem-bda.bin "
    "mem-c0000.bin mem-ebda.bin nvme-#-apst.bin nvme-#-controller.bin nvme-#-errors.bin nvme-#-firmware.bin nvme-#-namespace1.bin nvme-#-smart.bin rcba.bin rom-top4m.bin rom-window.bin spd-##.bin smbios-bios.bin smbios-efi.bin "
    "smbios-mac.bin smbios-bios-entry.bin smbios-efi-entry.bin smbios-mac-entry.bin smbios3-bios.bin smbios3-efi.bin smbios3-mac.bin "
    "smbios3-bios-entry.bin smbios3-efi-entry.bin smbios3-mac-entry.bin vpd-##-##-#.bin wifi-chip-##-##-#.bin wmi-mof-#.bmf bios-chip.bin.same.txt flash-spi.bin.same.txt rom-top4m.bin.same.txt "
    "bios-chip-at-########.bin flash-spi-at-########.bin rom-top4m-at-########.bin "
    "acpi\\00-rsdp.bin acpi\\##-@@@@.aml acpi\\##-@@@@-*.aml acpi-orig\\##-@@@@.aml pciext\\##-##-#.bin rom\\##-##-#.rom vars\\%-########.bin ";
static int namech(u32 c, int k) {                    /* k: 0 = letters and digits, 1 = and _, 2 = and - */
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (k && c == '_') || (k == 2 && c == '-');
}
static int fitsname(const char *p, const char *s) {  /* p ends with a space */
    for (; *p != ' '; p++, s++) {
        if (*p == '*' || *p == '%') for (int k = *p == '%' ? 35 : 8; ; s++) { if (fitsname(p + 1, s)) return 1; if (!k-- || !namech((u8)*s, *p == '%' ? 2 : 0)) return 0; }
        if (*p == '#' ? hexval((u8)*s) < 0 : *p == '@' ? !namech((u8)*s, 1) : *p != *s) return 0;
    }
    return !*s;
}
static int mine(const u16 *w, int dir, u32 at) {     /* w: a name in the folder gRp[0..at) */
    char a[96]; u32 n = 0, b; int beside = !dir && w[0] == '.' && w[1] == '_';
    if (beside) w += 2;                              /* what the Finder keeps beside a file or a folder goes with it */
    for (u32 i = 16; i < at; i++) { if (n > 20) return 0; a[n++] = (char)low(gRp[i]); }     /* behind DATE\ */
    if (n) a[n++] = '\\';
    for (b = n; *w; w++) { u32 c = low(*w); if (n - b > 59 || (!namech(c, 2) && c != '.')) return 0; a[n++] = (char)c; }     /* 60: rmtree keeps 64 */
    a[n] = 0; if (!dir && eq(a + b, ".ds_store", 10)) return 1;
    for (int d = beside; d >= 0; d--) for (const char *p = dir || d ? kDirs : kNames; *p; p++) { if (fitsname(p, a)) return 1; while (*p != ' ') p++; }
    return 0;
}
/* 1 = the folder is gone. gRp up to at names it. keep: the chip copies the new dump uses stay, with summary.txt */
static int rmtree(u32 at, int depth, int keep) {
    static u16 nm[3][32][64]; static u8 isd[3][32]; static u64 b[128]; FILEP *d = 0; int left = 0, bad = 0;
    if (depth > 2 || isleft(gRp) || gTop->Open(gTop, &d, gRp, MODE_READ, 0)) return 0;
    for (int pass = 0; pass < 200; pass++) {
        int c = 0, skip = bad; left = bad;
        d->SetPosition(d, 0);
        while (c < 32) {
            UN z = sizeof(b); const u16 *w = (const u16 *)b + 40; int k = 0;
            if (d->Read(d, &z, b) || !z) break;
            if (weq(w, ".") || weq(w, "..") || (!depth && weq(w, "summary.txt"))) continue;
            if (!mine(w, (b[9] & ATTR_DIR) != 0, at)) { left = 1; continue; }
            int stay = keep && (weq(w, "chip-kept.txt") || weq(w, "flash.txt"));     /* 1.7.1: flash.txt says which regions the copy has */
            for (u32 j = 0; keep && j < gNSm; j++) if (weq(w, gSm[j].name)) { gRp[at] = 0; if (wsame(gSm[j].dir, gRp)) stay = 1; }
            if (stay) { left = 1; continue; }
            if (skip) { skip--; continue; }          /* could not be removed (write-protected) */
            for (k = 0; k < 64; k++) { nm[depth][c][k] = w[k]; if (!w[k]) break; }
            isd[depth][c++] = b[9] & ATTR_DIR ? 1 : 0;
        }
        for (int i = 0; i < c; i++) {
            u32 k = at; gRp[k++] = '\\';
            for (int j = 0; nm[depth][i][j]; j++) gRp[k++] = nm[depth][i][j];
            gRp[k] = 0;
            if (!(isd[depth][i] ? rmtree(k, depth + 1, 0) : zap(gRp))) bad++;
            gRp[at] = 0;
        }
        if (c) left = 1;
        if (!c) break;
    }
    d->Close(d); gRp[at] = 0;
    if (left) return 0;
    if (!depth) { u32 k = at; for (const char *q = "\\summary.txt"; *q; q++) gRp[k++] = (u8)*q; gRp[k] = 0; (void)zap(gRp); gRp[at] = 0; }
    return zap(gRp);
}
static int rmdump(const OLD *o, int keep) {
    if (o->noid && !named(o->n)) return 0;           /* its SMBIOS file goes: the id is written down first, or a leftover could not be told */
    if (keep && !isleft(pth(o->n, "chip-kept.txt"))) topput(pth(o->n, "chip-kept.txt"), "Only the copy of the BIOS chip is left here: the newer dump uses it, see its .same.txt file.\r\n", 0);
    (void)zap(pth(o->n, "full-dump.txt"));
    u32 k = 0; while (o->n[k] && k < 15) { gRp[k] = o->n[k]; k++; }
    gRp[k] = 0; int r = rmtree(k, 0, keep); rmdone(); return r;
}
/* the best key record of the older dumps goes into the folder dst, if it has more keys than have. The folder it could not be copied from, or -1 */
static int carry(const u16 *dst, u64 have) {
    char nm[40], to[40] = "media-keys-00000000-000000.txt"; int from = -1;
    for (u32 i = 0; i < gNOld; i++) if (!wsame(gOld[i].n, dst) && keybest(gOld[i].n, &have, nm)) from = (int)i;
    if (from < 0) return -1;
    if (fitsname("media-keys-########-######.txt ", nm)) memcpy(to, nm, 40); else for (int k = 0; k < 15; k++) to[11 + k] = (char)gOld[from].n[k];
    FILEP *f = 0; u32 n = slurp(pth(gOld[from].n, nm), big, 0x80001); UN w = n;
    if (!n || isleft(pth(dst, to)) || !fitsk(gTop, n, 2u << 20, 1) || gTop->Open(gTop, &f, pth(dst, to), MODE_CREATE, 0)) return from;
    int bad = f->Write(f, &w, big) || w != n; f->Close(f);
    if (bad || fsz(dst, to) != n) { (void)zap(pth(dst, to)); rmdone(); return from; }
    sum("Special keys: the longer record of an older dump is kept as "); sum(to); sum("\r\n"); return -1;
}
/* before the dump, when less than 64 MB are free: what the best older dump covers */
static int nbits(u64 m) { int n = 0; for (; m; m &= m - 1) n++; return n; }
static void oldspace(void) {
    u32 k = 0; char nm[40]; u64 have = 0;
    if (!REPLACES || fitsk(gTop, 0, 64u << 20, 1)) return;
    oldlist();
    if (gNOld < 2) return;
    for (u32 i = 1; i < gNOld; i++) {
        const OLD *a = &gOld[i], *o = &gOld[k]; int x = nbits(o->skip) - nbits(a->skip);
        if (a->full != o->full ? a->full : a->bios != o->bios ? a->bios > o->bios : x ? x > 0 : wlater(a->n, o->n)) k = i;
    }
    u32 c = k; for (u32 i = 0; i < gNOld; i++) if (gOld[i].bios > gOld[c].bios || (c != k && gOld[i].bios == gOld[c].bios && wlater(gOld[i].n, gOld[c].n))) c = i;     /* the best copy of the BIOS chip stays too */
    (void)keybest(gOld[k].n, &have, nm); int bad = carry(gOld[k].n, have);
    for (u32 i = 0; i < gNOld; i++) if (i != k && i != c && (int)i != bad && !gOld[i].chip && !names(&gOld[k], &gOld[i]) && !names(&gOld[c], &gOld[i]) && (!gOld[i].full || (gOld[k].full && covers(gOld[k].skip, &gOld[i])))) (void)rmdump(&gOld[i], 0);
}
/* Folders the driver makes by itself: the plain driver's dumps, and the FULL_ONCE build's snapshots. The newest with a late snapshot
   stays until this start has written one too: a system started quickly leaves none.
   The FULL_ONCE build's own dump has more steps than the plain driver's, also when a file is missing (partial-dump.txt) */
static int autoown(const OLD *o) { return (gWatch ? o->snap : o->self) && !o->full && !o->chip && !o->bios && !fsz(o->n, "partial-dump.txt"); }
/* how many of the folders this run can replace itself: they don't count against the driver's limit of 8 */
static int ownold(FILEP *t) {
    int n = 0; FILEP *was = gTop; gTop = t; oldlist(); for (u32 i = 0; i < gNOld; i++) if (REPLACES || autoown(&gOld[i])) n++;
    gTop = was; return n;
}
__attribute__((unused)) static void oldself(int late) {
    int k = -1; if (gLost) return;
    for (u32 i = 0; !late && i < gNOld; i++) if ((gWatch ? gOld[i].snap : gOld[i].self) && fsz(gOld[i].n, "input-late-1.txt") && (k < 0 || wlater(gOld[i].n, gOld[k].n))) k = (int)i;
    for (u32 i = 0; i < gNOld; i++) if ((int)i != k && autoown(&gOld[i])) (void)rmdump(&gOld[i], 0);
}
/* room for a chip copy: 24 MB stay free, at once or as soon as the older dumps are gone (until then 14 MB, for the later steps) */
static int chiproom(u32 total) {
    u64 old = 0; if (fits(gTop, total)) return 1;
    for (u32 i = 0; REPLACES && i < gNOld; i++) if (covers(gSkip & ~NOTAUTO, &gOld[i])) old += gOld[i].size;     /* those that will go */
    return old && fitsk(gTop, total, 14u << 20, 0) && gFree + old >= (u64)total + KEEPFREE;
}
static void atname(char *o, const char *name, u32 a) {     /* flash-spi.bin -> flash-spi-at-00610000.bin */
    u32 q = 0; for (; name[q] && name[q] != '.' && q < 40; q++) o[q] = name[q];
    memcpy(o + q, "-at-", 4); hxto8(o + q + 4, a); memcpy(o + q + 12, ".bin", 5);
}
/* No room for another whole copy: the chip is compared with the newest older copy, byte by byte. The variable store in the chip
   changes at every start, so up to 14 blocks of 64 KB may differ: only those are written, as NAME-at-ADDRESS.bin, and
   NAME.same.txt says where the rest is. Anything else: written as always, or left out. */
static int sameold(const char *name, CHIPRD rd, void *cx, u32 total) {
    static u64 e[128]; FILEP *f = 0; char c[640], sn[64]; u32 n = 0, nd = 0, da[14]; u8 *b2 = big + 0x80000; int best = -1; MD5 m;
#define DBLK(i) (big + ((i) < 7 ? (i) + 1 : (i) + 2) * 0x10000)      /* room for 14 changed blocks, beside the two buffers */
    if (!gTop || total < 0x400000 || chiproom(total) || gNSm == 4) return 0;
    samename(sn, name);
    for (u32 i = 0; i < gNOld; i++) {
        UN z = sizeof(e); f = 0;
        if ((best >= 0 && !wlater(gOld[i].n, gOld[best].n)) || !fsz(gOld[i].n, name) || gTop->Open(gTop, &f, pth(gOld[i].n, name), MODE_READ, 0)) continue;
        int ok = !f->GetInfo(f, &gFileInfo, &z, e) && e[1] == total; f->Close(f); f = 0;
        if (ok && gTop->Open(gTop, &f, pth(gOld[i].n, sn), MODE_READ, 0)) best = (int)i; else if (f) f->Close(f);     /* with a .same.txt: a copy that was cut off */
    }
    f = 0;
    if (best < 0 || gTop->Open(gTop, &f, pth(gOld[best].n, name), MODE_READ, 0)) return 0;
    int ok = 1; md5_start(&m);
    for (u32 a = 0; ok && a < total; a += 0x10000) {
        u32 k = total - a < 0x10000 ? total - a : 0x10000; UN w = k;
        if (f->Read(f, &w, b2) || w != k || !rd(cx, a, k, big)) ok = 0;
        else if (!eq(big, b2, k)) {
            if (nd == 14 || !rd(cx, a, k, b2) || !eq(big, b2, k)) ok = 0;
            else { memcpy(DBLK(nd), big, k); da[nd++] = a; }
        }
        if (ok) md5_add(&m, big, k);
        if (!(a & 0xFFFFF)) say(L".");
    }
    f->Close(f);
    for (u32 i = 0; ok && i < nd; i++) { char bn[64]; atname(bn, name, da[i]); ok = fwrite_all(bn, DBLK(i), total - da[i] < 0x10000 ? total - da[i] : 0x10000); }
    if (!ok) return 0;
    gSameN = nd; md5_end(&m, gMd); md5_note(name, gMd);
    for (n = 0; n < 15; n++) gSame[n] = (char)gOld[best].n[n];
    gSame[n++] = '\\'; for (u32 k = 0; name[k] && n < sizeof(gSame) - 1; k++) gSame[n++] = name[k];
    gSame[n] = 0;
    for (n = 0; name[n] && n < 39; n++) gSm[gNSm].name[n] = name[n];
    gSm[gNSm].name[n] = 0; memcpy(gSm[gNSm].md, gMd, 33); memcpy(gSm[gNSm].dir, gOld[best].n, 32); memcpy(gSm[gNSm].da, da, sizeof(da));
    gSm[gNSm].total = total; gSm[gNSm++].nd = nd;
    n = 0;
#define ADD(x) for (const char *q = (x); *q && n < sizeof(c) - 1; q++) c[n++] = *q
    ADD(name); ADD(" was read again and is identical, byte by byte, to\r\n\\LAPTOP-DUMP\\"); ADD(gSame);
    if (nd) ADD("\r\napart from the 64 KB blocks here named -at-ADDRESS.bin (each goes into a copy of that file at its address)");
    ADD("\r\nThere was no room for a second copy on this partition: keep that folder. MD5 of the whole in md5.txt\r\n");
#undef ADD
    fwrite_all(sn, c, n);
    sum(name); sum(": the same as LAPTOP-DUMP\\"); sum(gSame); sum(nd ? " apart from the blocks in the -at- files\r\n" : "\r\n");
    return 1;
}
/* the older folder's chip copy, with this run's blocks put in, as one whole file in the new folder; 1 = there and checked */
static int takeover(u32 j) {
    FILEP *f = 0, *o = 0, *x = 0; MD5 m; char md[33], bn[64]; int ok = 1; u32 total = gSm[j].total;
    if (!fitsk(gTop, total, 8u << 20, 0) || gTop->Open(gTop, &f, pth(gSm[j].dir, gSm[j].name), MODE_READ, 0)) return 0;
    if (!(o = fopenw(gSm[j].name))) { f->Close(f); return 0; }
    say(L"\r\nMoving the BIOS chip's copy into the new folder");
    for (u32 a = 0; ok && a < total; a += 0x10000) {
        UN k = total - a < 0x10000 ? total - a : 0x10000, w = k; u16 *p; u16 dn[16];
        if (f->Read(f, &w, big) || w != k) ok = 0;
        for (u32 i = 0; ok && i < gSm[j].nd; i++) if (gSm[j].da[i] == a) {
            for (int q = 0; q < 16; q++) dn[q] = (u8)gDn[q];
            atname(bn, gSm[j].name, a); p = pth(dn, bn); w = k; x = 0;
            if (gTop->Open(gTop, &x, p, MODE_READ, 0)) ok = 0; else { if (x->Read(x, &w, big) || w != k) ok = 0; x->Close(x); }
        }
        w = k; if (ok && (o->Write(o, &w, big) || w != k)) ok = 0;
        if (!(a & 0xFFFFF)) say(L".");
    }
    f->Close(f); o->Close(o); o = 0;
    if (ok && (o = fopenw(gSm[j].name))) {           /* read back: it must be what the chip gave in this run */
        md5_start(&m);
        for (u32 a = 0; ok && a < total; a += 0x10000) { UN k = total - a < 0x10000 ? total - a : 0x10000, w = k; if (o->Read(o, &w, big) || w != k) ok = 0; else md5_add(&m, big, (u32)k); }
        md5_end(&m, md); o->Close(o); if (!eq(md, gSm[j].md, 32)) ok = 0;
    } else ok = 0;
    if (!ok) { newdrop(gSm[j].name); return 0; }
    for (u32 i = 0; i < gSm[j].nd; i++) { atname(bn, gSm[j].name, gSm[j].da[i]); newdrop(bn); }
    samename(bn, gSm[j].name); newdrop(bn);
    (void)zap(pth(gSm[j].dir, gSm[j].name)); rmdone();              /* room for the next one */
    sum(gSm[j].name); sum(": now whole in this folder, checked against its MD5\r\n");
    return 1;
}
/* after full-dump.txt is written */
__attribute__((unused)) static void replaceold(int heard) {
    u16 dn[16]; char nm[40], t[17]; u64 have = 0;
    if (!REPLACES) return;
    oldlist();
    if (gUnk) { sum("Older dumps of this model that stay, it can't be told which laptop they are from: "); sumdec(gUnk); sum("\r\n"); }
    if (!gNOld || cantrm()) return;
    say(L"\r\nThe dump is complete. Keep the power on: this laptop's older ones are removed now");
    for (int k = 0; k < 16; k++) dn[k] = (u8)gDn[k];
    if (heard) (void)keybest(dn, &have, nm);
    int bad = carry(dn, have); u64 st = 0, was;      /* st: these stay. 1.7.1: and the folders their .same.txt files name */
    for (u32 i = 0; i < gNOld; i++) if (gOld[i].bios > gBios || (int)i == bad || !covers(gSkip & ~NOTAUTO, &gOld[i])) st |= 1ULL << i;
    do { was = st; for (u32 i = 0; i < gNOld; i++) for (u32 j = 0; j < gNOld && !(st >> i & 1); j++) if (st >> j & 1 && names(&gOld[j], &gOld[i])) st |= 1ULL << i; } while (st != was);
    for (u32 q = 0; q < 2 * gNOld; q++) {            /* first the folders no chip copy is used from: that makes room */
        u32 i = q % gNOld; int uses = 0, gone = 0, all = 1;
        for (u32 j = 0; j < gNSm; j++) if (wsame(gSm[j].dir, gOld[i].n)) uses = 1;
        if (uses != (q >= gNOld)) continue;
        for (int k = 0; k < 15; k++) t[k] = (char)gOld[i].n[k];
        t[15] = 0; sum("Older dump "); sum(t);
        if (gOld[i].bios > gBios) { sum(": kept, its copy of the BIOS chip is the better one\r\n"); continue; }
        if ((int)i == bad) { sum(": kept, its record of the special keys could not be copied\r\n"); continue; }
        if (!covers(gSkip & ~NOTAUTO, &gOld[i])) { sum(": kept, it has steps that were skipped now\r\n"); continue; }
        if (st >> i & 1) { sum(": kept, another older dump that stays has its BIOS chip copy here\r\n"); continue; }
        sum(uses ? ": replaced by this one\r\n" : ""); gone = rmdump(&gOld[i], uses);
        for (u32 j = 0; j < gNSm; j++) if (wsame(gSm[j].dir, gOld[i].n) && !takeover(j)) all = 0;
        if (uses && all) gone = rmdump(&gOld[i], 0);
        if (uses) { sum("Older dump "); sum(t); }
        sum(gone ? ": removed\r\n" : uses && !all ? ": only its copy of the BIOS chip is left, there is no room for a second one\r\n" : ": removed, apart from what this tool didn't write or could not remove\r\n");
        say(L".");
    }
}
