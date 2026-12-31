/* LaptopDump.efi 1.7 - Acer Aspire 5920G project (25 Nov 2026; owner
 *).
 *
 * Started from the OpenCore picker (Space shows the tools). It READS the machine and WRITES ONLY FILES, into
 * \LAPTOP-DUMP\<date-time>\ on the volume it was started from (the EFI partition of the stick or disk):
 *   00-log.txt       every step before it starts (a hang or a reset is then known to be in the last step named)
 *   summary.txt      firmware vendor, the DMI strings, chipset bases, what was found, what was skipped and why
 *   acpi\NN-SIG-ID.aml  every ACPI table the system table points at, plus DSDT and FACS. From the picker these are the
 *                    tables AS OPENCORE HANDS THEM ON (its Delete / Patch / Add and quirks applied); OpenCore's own
 *                    SysReport holds the untouched ones. WMI: the _WDG blocks and their MOF buffers are in these files.
 *   wmi.txt          every _WDG entry found in them: GUID, object id / notify value, instances, flags
 *   smbios-*.bin     the SMBIOS entry point and table: -efi = what OpenCore installed (the Mac's), -bios = the
 *                    firmware's own, found by its _SM_ anchor in F0000-FFFFF (BIOS machines)
 *   pci.txt          256 bytes of configuration space of every PCI function (mechanism 1)
 *   io-pm.bin, io-gpio.bin, rcba.bin   Intel ICH only: the ACPI PM block (without 14h-19h, whose read enters a C-state),
 *                    the GPIO block and the 16 KB root complex block
 *   cmos.bin, cmos-ext.bin   RTC CMOS 00-7F (ports 70/71) and the extended bank 00-FF (72/73): Phoenix / Insyde / Dell
 *                    BIOS setup values live here
 *   ec-1.bin, ec-2.bin   embedded controller RAM 00-FF, twice a second apart (ACPI EC protocol, ports 62/66, command 80
 *                    = read). Only when an ACPI table declares a PNP0C09 device on exactly those ports. A slow one is read once,
 *                    and in the self-starting version for 5 s only: ec-1.bin is then shorter than 256 bytes (1.7.2)
 *   mem-c0000.bin    C0000-FFFFF: video BIOS, option ROMs, the shadowed system BIOS
 *   mem-bda.bin      400-4FF, and mem-ebda.bin when the BDA names one
 *   rom-top4m.bin    FFC00000-FFFFFFFF: the flash chip as the chipset maps it (the BIOS image with its setup forms / IFR,
 *                    EC firmware, logo). Parts the chipset does not decode read FF.
 *   1.6: bios-chip.bin/.txt, gpu-bios-chip-*.bin, gpu-bios-vram-*.bin, edid-gpu-*.bin, ethernet-chip-*.bin, wifi-chip-*.bin, md5.txt,
 *                    chips-not-read.txt: whole memory chips, each read twice and compared (ld16a.inc, ld16.inc)
 *   input.txt        which handles carry the keyboard / pointer / Super I/O / USB protocols, with device paths, and the
 *                    8042's status and command byte
 *   uefi-vars.txt    every UEFI variable (name, GUID, attributes, up to 4096 bytes). Under OpenDuet these are OpenCore's
 *                    emulated ones; on a UEFI laptop this includes the Setup variable.
 *   memmap.txt       the UEFI memory map
 *   cpu.txt, msr.txt CPUID leaves, and a few MSRs each gated by its CPUID feature bit
 *   audio.txt        every HD audio controller and codec: vendor, subsystem, GPIO, and each widget's capabilities, pin
 *                    configuration, pin control, EAPD and connection list (get verbs only; see audio() for what it does
 *                    to the controller and puts back)
 * Nothing is written to any port, MSR, CMOS cell or EC register except the index / address selects the reads need
 * (CF8, 70, 72, and EC command 80 with its address byte), and the HD audio controller steps described at audio(). No dependencies; build.sh builds X64 and IA32.
 *
 * 1.5 (26 Nov 2026; owner
 *). Each new reader looks for its hardware first; summary.txt says what it skipped and why:
 *   chips.txt        one plain line per chip or firmware found: the machine, BIOS, board, processor and microcode,
 *                    every PCI function by kind, ECs, codecs, displays, disks, USB devices (fingerprint readers,
 *                    webcams, Bluetooth with its HCI / LMP version), touchpad and keyboard, TPM, memory, flash
 *   chipset.txt, mchbar.bin, dmibar.bin, epbar.bin   host bridge blocks, LPC decode windows, Management Engine status
 *   ec-DDDD-CCCC.bin every other embedded controller the ACPI tables declare (ECDT, PNP0C09 on other ports)
 *   pciext\BB-DD-F.bin   the 4 KB PCIe extended configuration space of each function (Thunderbolt, NVMe, WiFi ...)
 *   roms.txt, rom\   option ROMs (video BIOS, network boot, storage), vpd.txt / vpd-*.bin network card VPD
 *   graphics.txt, igd-opregion.bin, igd-vbt.bin   Intel graphics OpRegion and VBT; edid.txt, edid-*.bin the panels
 *   usb.txt, disks.txt, disk-N-identify.bin   USB descriptors (HID report descriptors too), disk identify data
 *   ps2.txt          keyboard id, touchpad / pointing stick identity (Synaptics, ALPS, Elantech, TrackPoint)
 *   media-keys.txt   (from the picker only) the 8042's PS/2 multiplexer and what is on each of its ports, then an
 *                    11 s listen: 3 s hands off, 8 s touching the media / special keys; keyboard, aux and EC event
 *                    bytes heard, and the EC RAM bytes that changed only while the keys were touched
 *   tpm.txt, smbus.txt, spd-NN.bin, superio.txt   TPM registers, SMBus devices and memory SPD, Super I/O chips
 *   flash.txt, flash-spi.bin   the whole SPI flash chip (descriptor, BIOS, ME, GbE, EC) where the chipset lets it
 *   wmi-mof-N.bmf    the compiled WMI MOF (bmfdec decodes it); vars\   UEFI variables over 4 KB (Setup), whole
 *   smbios3-*.bin    the SMBIOS 3 (64-bit) tables of newer firmware
 *
 * 1.7 (23 Dec 2026; owner, for the XPS 15 9550
 *). Serial numbers, service tag, network addresses and the Windows
 * key are found first and blanked in every text file and most tables; whole chips stay as they are (private files).
 * Steps 31-43 look for 2015 and later hardware and skip what is not there:
 *   flash-spi.bin    now also on the 100 series: the whole chip through the hidden SPI controller, read twice
 *   acpi-GNVS.bin..  memory the ACPI tables point to, as the firmware filled it
 *   spd-NN.bin       DDR4 modules, all 512 bytes; only addresses 50-53, 36 and 37 are used, the bus is never scanned
 *   uefi-tables.txt, uefi-images.txt, uefi-protocols.txt, boot-options.txt, gop.txt   what the firmware has loaded and offers
 *   hostbridge.txt   memory timings, power limits, VT-d units; cpu-all.txt, msr-all.txt   every core, turbo, C-states, limits
 *   xhci.txt         USB 3 controllers: ports, protocols, speeds; thunderbolt.txt, cardreader.txt
 *   nvme.txt, nvme-*.bin   NVMe drives: identity, health, firmware slots, power states, sleep table (read commands only)
 *   hii.bin          the BIOS setup's forms and strings, as the firmware holds them; cmos.txt which banks hold what
 *   acpi-orig\      the ACPI tables as the firmware made them, before OpenCore; acpi-orig.txt lists the differences
 *   pmc.txt, gpio.txt   the 100 series power management controller and every GPIO pad with its name
 *   igpu.txt         Gen9 graphics: ports, PLLs, panel power and backlight; dpcd.txt, edid-aux.bin the panel itself
 *   gpu-nvhm.bin, gpu-bios-ram.bin   NVIDIA Maxwell: video BIOS from the card's memory and its power scripts
 *   dell-smbios.txt  Dell's own SMBIOS tables: the WMI event of each hotkey, the BIOS settings (tokens), nothing called
 * A complete new dump replaces this laptop's older ones (ld17r.inc). With 1.6.3 and 1.6.4 of the 8730G: slow ECs are read once,
 * -DFULL_ONCE makes the driver run every step once and then only take input snapshots, gpu-chip.txt has a G80 - GT21x card's memory.
 * 1.7.1 (24 Dec 2026): what a review of 1.7 found, all about removing older dumps and about sticks that several laptops use: README.md.
 * 1.7.2 (24 Dec 2026): an embedded controller that needs 0.4 s a byte (Aspire 8730G) no longer holds up a start or the special-key test, and
 *   every line of 00-log.txt starts with the time.
 */
typedef unsigned long long u64; typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
typedef __SIZE_TYPE__ UN;                      /* UINTN */
typedef UN EFI_STATUS; typedef void *EFI_HANDLE;
#if defined(__x86_64__)
#define EFIAPI __attribute__((ms_abi))
#else
#define EFIAPI
#endif
typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
typedef struct { u64 Sig; u32 Rev, Size, Crc, Rsv; } HDR;
typedef struct TXT { void *Reset; EFI_STATUS (EFIAPI *OutputString)(struct TXT *, const u16 *); } TXT;
typedef struct { u16 Scan, Uni; } KEY;
typedef struct TIN { void *Reset; EFI_STATUS (EFIAPI *ReadKeyStroke)(struct TIN *, KEY *); } TIN;
typedef struct { u16 Year; u8 Month, Day, Hour, Minute, Second, Pad1; u32 Nano; short Tz; u8 Dl, Pad2; } EFI_TIME;
typedef struct { HDR Hdr; void *f[44]; } BOOT_SERVICES;
typedef struct { HDR Hdr; void *f[14]; } RUNTIME_SERVICES;
typedef struct { EFI_GUID Guid; void *Table; } CFGTAB;
typedef struct { HDR Hdr; u16 *Vendor; u32 FwRev; EFI_HANDLE ConInH; TIN *ConIn; EFI_HANDLE ConOutH; TXT *ConOut;
                 EFI_HANDLE ErrH; TXT *StdErr; RUNTIME_SERVICES *RT; BOOT_SERVICES *BS; UN NTab; CFGTAB *Tab; } SYSTEM_TABLE;
typedef struct { u32 Revision; EFI_HANDLE Parent; SYSTEM_TABLE *ST; EFI_HANDLE DeviceHandle; void *FilePath, *Reserved;
                 u32 LoadOptionsSize; void *LoadOptions, *ImageBase; u64 ImageSize; u32 CodeType, DataType; } LOADED_IMAGE;
typedef struct FILEP {
    u64 Revision;
    EFI_STATUS (EFIAPI *Open)(struct FILEP *, struct FILEP **, const u16 *, u64, u64);
    EFI_STATUS (EFIAPI *Close)(struct FILEP *);
    EFI_STATUS (EFIAPI *Delete)(struct FILEP *);
    EFI_STATUS (EFIAPI *Read)(struct FILEP *, UN *, void *);
    EFI_STATUS (EFIAPI *Write)(struct FILEP *, UN *, const void *);
    EFI_STATUS (EFIAPI *GetPosition)(struct FILEP *, u64 *);
    EFI_STATUS (EFIAPI *SetPosition)(struct FILEP *, u64);
    EFI_STATUS (EFIAPI *GetInfo)(struct FILEP *, const EFI_GUID *, UN *, void *);
    EFI_STATUS (EFIAPI *SetInfo)(struct FILEP *, const EFI_GUID *, UN, void *);
    EFI_STATUS (EFIAPI *Flush)(struct FILEP *);
} FILEP;
typedef struct SFS { u64 Revision; EFI_STATUS (EFIAPI *OpenVolume)(struct SFS *, FILEP **); } SFS;
typedef EFI_STATUS (EFIAPI *HANDLE_PROTOCOL)(EFI_HANDLE, const EFI_GUID *, void **);
typedef EFI_STATUS (EFIAPI *STALL)(UN);
typedef EFI_STATUS (EFIAPI *WATCHDOG)(UN, u64, UN, u16 *);
typedef EFI_STATUS (EFIAPI *GETMEMMAP)(UN *, void *, UN *, UN *, u32 *);
typedef EFI_STATUS (EFIAPI *GETTIME)(EFI_TIME *, void *);
typedef EFI_STATUS (EFIAPI *GETVAR)(u16 *, EFI_GUID *, u32 *, UN *, void *);
typedef EFI_STATUS (EFIAPI *NEXTVAR)(UN *, u16 *, EFI_GUID *);

#define VER "1.7.2"
static const EFI_GUID gLoadedImage = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
static const EFI_GUID gSimpleFs    = {0x964e5b22, 0x6459, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const EFI_GUID gAcpi20      = {0x8868e871, 0xe4f1, 0x11d3, {0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81}};
static const EFI_GUID gAcpi10      = {0xeb9d2d30, 0x2d88, 0x11d3, {0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}};
static const EFI_GUID gSmbios      = {0xeb9d2d31, 0x2d88, 0x11d3, {0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}};

#define MODE_READ 1ULL
#define MODE_RW 3ULL
#define MODE_CREATE 0x8000000000000003ULL
#define ATTR_DIR 0x10ULL

void *memset(void *d, int c, UN n) { volatile u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, UN n) { volatile u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
static int mmok_lo(u64 a, u64 n) { return a && (sizeof(UN) == 8 || a + n <= 0x100000000ULL); }
static int eq(const void *a, const void *b, UN n) { const u8 *p = a, *q = b; while (n--) if (*p++ != *q++) return 0; return 1; }

static inline void outb(u16 port, u8 v) { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port)); }
static inline u8 inb(u16 port) { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline void outl(u16 port, u32 v) { __asm__ volatile("outl %0, %1" : : "a"(v), "Nd"(port)); }
static inline u32 inl(u16 port) { u32 v; __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static u32 cfg(u32 b, u32 d, u32 f, u32 off) { outl(0xCF8, 0x80000000u | (b << 16) | (d << 11) | (f << 8) | (off & 0xFC)); return inl(0xCFC); }
static void cpuid(u32 leaf, u32 sub, u32 *r) { __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(sub)); }
static void rdmsr(u32 msr, u32 *lo, u32 *hi) { __asm__ volatile("rdmsr" : "=a"(*lo), "=d"(*hi) : "c"(msr)); }

/* ---- a text buffer per output file ---- */
#define BUFSZ (768 * 1024)
static char buf[BUFSZ]; static UN len;
static u8 big[1024 * 1024];                         /* 1.5: ROM copies, flash chunks, descriptors, big variables */
static void pc(char c) { if (len < BUFSZ - 1) buf[len++] = c; }
static void ps(const char *s) { while (*s) pc(*s++); }
static void hx(u32 v, int digits) { for (int i = digits - 1; i >= 0; i--) pc("0123456789abcdef"[(v >> (4 * i)) & 15]); }
static void hx64(u64 v) { hx((u32)(v >> 32), 8); hx((u32)v, 8); }
static void dec(u32 v) { char t[12]; int i = 0; do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v); while (i) pc(t[--i]); }
static void nl(void) { ps("\r\n"); }
static void hexrows(const u8 *p, u32 n, u32 base) {
    for (u32 i = 0; i < n; i += 16) {
        hx(base + i, 4); pc(':');
        for (u32 k = 0; k < 16 && i + k < n; k++) { pc(' '); hx(p[i + k], 2); }
        nl();
    }
}

static const EFI_GUID gFileInfo = {0x09576e92, 0x6d3f, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static char gDn[20] = "00000000-000000";            /* this dump's folder */
static SYSTEM_TABLE *gST; static EFI_HANDLE gImage; static TXT *con; static FILEP *gDir; static STALL gStall;
static void say(const u16 *s) { if (con) con->OutputString(con, s); }
static void saya(const char *s) { u16 t[2] = {0, 0}; while (*s) { t[0] = (u8)*s++; say(t); } }

/* 1.7: the file system itself, not OpenCore's wrapper around it, whose Delete only closes the file: OpenCore hooks HandleProtocol
   and LocateProtocol, but not OpenProtocol (OcVirtualFsLib, VirtualFs.c) */
static EFI_STATUS getfs(EFI_HANDLE h, SFS **o) {
    typedef EFI_STATUS (EFIAPI *OPENPROTO)(EFI_HANDLE, const EFI_GUID *, void **, EFI_HANDLE, EFI_HANDLE, u32);
    *o = 0;
    if (!((OPENPROTO)gST->BS->f[32])(h, &gSimpleFs, (void **)o, gImage, 0, 2) && *o) return 0;      /* EFI_OPEN_PROTOCOL_GET_PROTOCOL */
    return ((HANDLE_PROTOCOL)gST->BS->f[16])(h, &gSimpleFs, (void **)o);
}
/* Delete, but emptied first: for a tool started from the picker OpenCore wraps the volume, and its Delete only closes
   (OcVirtualFsLib, VirtualFileDelete). Up to 1.5.2 that left 00-running.txt behind, so the next run skipped step 26. */
static void fdrop(FILEP *f) {
    static u64 b[128]; UN n = sizeof(b);
    if (!f->GetInfo(f, &gFileInfo, &n, b)) { b[1] = 0; f->SetInfo(f, &gFileInfo, n, b); }     /* EFI_FILE_INFO: FileSize at 8 */
    f->Delete(f);
}
/* a file in the dump folder: name is ASCII, '\\' allowed for the acpi folder */
static int fitsk(FILEP *d, u64 n, u32 keep, int dflt); static void sumdec(u32 v); static int hexval(u8 c);
static FILEP *fopenw(const char *name) {
    u16 w[80]; int i = 0; FILEP *f = 0;
    while (name[i] && i < 79) { w[i] = (u8)name[i]; i++; }
    w[i] = 0;
    if (!gDir || gDir->Open(gDir, &f, w, MODE_CREATE, 0)) return 0;
    return f;
}
static void sum(const char *s); static void newdrop(const char *name);     /* ld17r.inc */
static int gLost;                                /* 1.5.5: a file of this dump is missing or cut short */
static int fwrite_all(const char *name, const void *p, UN n) {
    u32 keep = n > 65536 ? 8 : 2;                    /* 1.7: the EFI partition is never filled: MB that stay free */
    if (!fitsk(gDir, n, keep << 20, 1)) { gLost = 1; sum(name); sum(": left out, "); sumdec(keep); sum(" MB of this partition stay free\r\n"); return 0; }
    FILEP *f = fopenw(name); const u8 *q = p; int ok = 1;
    if (!f) { gLost = 1; return 0; }
    while (n) {                                 /* 64 KB at a time: a dot each on the screen for the big ones */
        UN k = n > 65536 ? 65536 : n, w = k;
        if (f->Write(f, &w, q) || w != k) { ok = 0; break; }
        q += k; n -= k;
        if (n) say(L".");
    }
    if (!ok) gLost = 1;
    UN e = 0; while (name[e]) e++;
    if (!ok && !(e > 4 && eq(name + e - 4, ".txt", 4))) {     /* 1.5.4: a cut binary looks complete; a cut text does not */
        f->Close(f); newdrop(name); sum(name); sum(": not written, the volume is full\r\n");
        return 0;
    }
    f->Close(f);
    return ok;
}
/* 3 Dec (5750G, HM65: rcba.bin stayed 0 bytes and the machine stopped in step 6): device memory goes to a file only
   through RAM, read one aligned dword at a time. Handed straight to the file system, a big write can be sent to the
   disk controller as DMA from the device's own address (a peer-to-peer read the PCH never completes), or copied with
   the 8 / 16-byte reads that chipset registers do not take. Used for RCBA and the flash window below 4 GB. */
/* The first chunk (all of RCBA) is copied before the file is made: no file = the reads stopped, 0 bytes = the write did. */
static int fwrite_mmio(const char *name, u64 a, UN n) {
    FILEP *f = 0; int ok = 1;
    while (n) {
        UN k = n > sizeof(big) ? sizeof(big) : n, w = k;
        for (UN i = 0; i + 4 <= k; i += 4) *(u32 *)(big + i) = *(volatile const u32 *)(UN)(a + i);
        if (!f && !(f = fopenw(name))) { gLost = 1; return 0; }
        if (f->Write(f, &w, big) || w != k) { ok = 0; break; }
        a += k; n -= k;
        if (n) say(L".");
    }
    if (!ok) gLost = 1;
    if (f) f->Close(f);
    if (f && !ok) newdrop(name);                   /* no partial file left on a full volume */
    return ok;
}
static void mkdir(const u16 *n) { FILEP *a = 0; if (gDir && !gDir->Open(gDir, &a, n, MODE_CREATE, ATTR_DIR)) a->Close(a); }
static void hxto8(char *o, u32 v) { for (int i = 0; i < 8; i++) o[i] = "0123456789abcdef"[(v >> (4 * (7 - i))) & 15]; }
static int flush(const char *name) { int ok = fwrite_all(name, buf, len); len = 0; return ok; }

/* 00-log.txt: appended and closed at every step */
static char gSum[40960]; static UN gSumLen;
static void sum(const char *s) { while (*s && gSumLen < sizeof(gSum) - 1) gSum[gSumLen++] = *s++; }
static void sumhx(u32 v, int d) { char t[9]; for (int i = 0; i < d; i++) t[i] = "0123456789abcdef"[(v >> (4 * (d - 1 - i))) & 15]; t[d] = 0; sum(t); }
static void sumdec(u32 v) { char t[11]; int i = 10; t[10] = 0; do { t[--i] = (char)('0' + v % 10); v /= 10; } while (v); sum(t + i); }
/* 1.5: chips.txt, one plain line per chip or firmware identified */
static char gChip[32768]; static UN gChipLen;
static void chip(const char *s) { while (*s && gChipLen < sizeof(gChip) - 1) gChip[gChipLen++] = *s++; }
static void chiphx(u32 v, int d) { char t[9]; for (int i = 0; i < d; i++) t[i] = "0123456789abcdef"[(v >> (4 * (d - 1 - i))) & 15]; t[d] = 0; chip(t); }
static void chipdec(u32 v) { char t[12]; int i = 0, k = 0; char o[12]; do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v); while (i) o[k++] = t[--i]; o[k] = 0; chip(o); }
static void chipstr(const u8 *s, u32 n) {          /* printable, trailing spaces dropped */
    u32 e = n;
    while (e && (s[e - 1] == ' ' || s[e - 1] == 0)) e--;
    for (u32 i = 0; i < e && gChipLen < sizeof(gChip) - 1; i++) gChip[gChipLen++] = s[i] >= 0x20 && s[i] < 0x7F ? (char)s[i] : '.';
}
/* 1.7.2: the clock, in seconds of the day (0 = there is none) */
static u32 secs(void) {
    EFI_TIME t; memset(&t, 0, sizeof(t));
    return gST && gST->RT && gST->RT->f[0] && !((GETTIME)gST->RT->f[0])(&t, 0) && t.Hour < 24 ? t.Hour * 3600u + t.Minute * 60u + t.Second : 0;
}
static u32 since(u32 a) { return (secs() + 86400 - a) % 86400; }
static void logline(const char *what) {              /* 1.7.2: each line starts with the time, so the log shows which step takes long */
    FILEP *f = 0; UN n = 0, two = 2, nt = 9; char tm[10] = "00:00:00 "; u32 now = secs();
    while (what[n]) n++;
    for (int i = 7; i >= 0; i--) { u32 v = i > 5 ? now % 60 : i > 2 ? now / 60 % 60 : now / 3600; if (tm[i] != ':') tm[i] = (char)('0' + (i % 3 ? v % 10 : v / 10)); }
    if (gDir && !gDir->Open(gDir, &f, L"00-log.txt", MODE_CREATE, 0)) {
        f->SetPosition(f, 0xFFFFFFFFFFFFFFFFULL);
        if (now) f->Write(f, &nt, tm);
        f->Write(f, &n, what);
        f->Write(f, &two, "\r\n");
        f->Close(f);
    }
}
/* 3 Dec: a step that stops the machine is skipped from then on, so the dump always gets to the end. Before each step
   its number goes to \LAPTOP-DUMP\00-running.txt (closed, so it is on the disk); after the last step that is taken
   out again. A run that finds a number there adds it to \LAPTOP-DUMP\00-skip.txt, and every number in
   00-skip.txt is skipped (shown on the screen, in 00-log.txt and in summary.txt). Deleting 00-skip.txt tries them
   all again. The firmware watchdog (10 minutes per step) turns a step that never returns into a restart, which the
   next run then skips as well. */
static FILEP *gTop; static u64 gSkip; static int gStepNo, gRetry;
static void topput(const u16 *name, const char *s, int append) {
    static u64 b[128]; FILEP *f = 0; UN n = 0, z = sizeof(b); u64 old = 0;
    while (s[n]) n++;
    if (!gTop || gTop->Open(gTop, &f, name, MODE_CREATE, 0)) return;
    if (append) f->SetPosition(f, 0xFFFFFFFFFFFFFFFFULL);
    else if (!f->GetInfo(f, &gFileInfo, &z, b)) old = b[1];
    z = n; if (n) f->Write(f, &z, s);
    /* 1.7: written over in place, the rest blank. Never emptied or removed first: see 00-removing.txt in ld17r.inc */
    for (; n < old; n += z) { z = old - n < 64 ? (UN)(old - n) : 64; if (f->Write(f, &z, "                                                                ") || !z) break; }
    f->Close(f);
}
static UN topget(const u16 *name, char *b, UN cap) {
    FILEP *f = 0; UN n = cap - 1;
    if (!gTop || gTop->Open(gTop, &f, name, MODE_READ, 0)) return 0;
    if (f->Read(f, &n, b)) n = 0;
    f->Close(f);
    b[n] = 0; for (UN i = 0; i < n; i++) if (!b[i]) b[i] = ' ';      /* 1.7.1: a power cut can leave zeros, and what is added goes behind them */
    return n;
}
/* 1.5.2: the driver runs at every start and a dump is about 5 to 15 MB, so by itself it stops at 8 dump folders or when
   less than 24 MB is free: OpenCore still needs room on this volume. A run from the picker always dumps. */
static const EFI_GUID fsinfo = {0x09576e93, 0x6d3f, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
#define KEEPFREE (24u * 1024 * 1024)
#if !defined(DUMP_DRIVER) || defined(FULL_ONCE)
#define REPLACES 1                                  /* 1.7: a complete dump replaces this laptop's older ones: ld17r.inc */
#else
#define REPLACES 0
#endif
static u32 gMe; static void oldself(int late); static int ownold(FILEP *t);     /* ld17u.inc, ld17r.inc */
static int gWatch;                                  /* 1.6.4 (FULL_ONCE): the full dump exists already, only the snapshots */
static u64 gFree;                                  /* 1.7: what the volume last said is free */
static int fitsk(FILEP *d, u64 n, u32 keep, int dflt) {      /* n more bytes and keep still free? dflt = the volume gives no answer */
    static u64 b[128]; UN z = sizeof(b);             /* EFI_FILE_SYSTEM_INFO: FreeSpace at 24 */
    if (!d || d->GetInfo(d, &fsinfo, &z, b)) return dflt;
    gFree = b[3]; return b[3] >= n + keep;
}
static int fits(FILEP *d, u64 n) { return fitsk(d, n, KEEPFREE, 0); }         /* 1.5.3: 24 MB stay free. No answer counts as no */
static int roomfor(FILEP *root) {
    static u64 b[128];                               /* EFI_FILE_INFO: Attribute at 72, name at 80 */
    FILEP *t = 0; UN n; int dumps = 0;
    if (!gWatch && !fits(root, 0)) return 0;
    if (root->Open(root, &t, L"LAPTOP-DUMP", MODE_READ, 0)) return 1;
    for (int i = 0; i < 1000; i++) {
        n = sizeof(b);
        if (t->Read(t, &n, b) || !n) break;
        u16 c = ((u16 *)b)[40];
        if ((b[9] & ATTR_DIR) && c >= '0' && c <= '9') dumps++;
    }
    int all = dumps; dumps -= ownold(t);             /* 1.7: up to 1.6.6 the driver stopped here for good */
    t->Close(t);
    return dumps < 8 && (all < 16 || (REPLACES && !gWatch));     /* 16: small dumps of its own that can't go, a file fails at every start */
}
/* 1.7.1: every number is written with the laptop it belongs to ("25 laptop bdca", the id in letters a - p: older versions take digits for steps),
   for a stick or a copied folder that another laptop used. A number without a laptop counts for all: an older version wrote it, or a
   laptop whose id can't be told. That one heeds every number: the driver can see an id that is gone once OpenCore put its own table in */
static void idtag(char *t) {
    memcpy(t, "unknown", 8); if (gMe) { for (int i = 0; i < 4; i++) t[i] = (char)('a' + (gMe >> (12 - 4 * i) & 15)); t[4] = 0; }
}
static int whose(const char *b) {                   /* one line: 0 = it names no laptop, 1 = this one, 2 = another */
    char t[8]; idtag(t);
    for (; *b && *b != '\n'; b++) if (eq(b, "laptop ", 7)) {
        u32 k = 0; b += 7; while (t[k] && b[k] == t[k]) k++;
        return !t[k] && !(b[k] >= 'a' && b[k] <= 'z') ? 1 : 2;
    }
    return 0;
}
static int whosestep(const char *b) { return gMe ? whose(b) : 0; }
static u32 stepline(char *t, u32 no, int named) {
    u32 n = 0; if (no > 9) t[n++] = (char)('0' + no / 10);
    t[n++] = (char)('0' + no % 10); if (named && gMe) { memcpy(t + n, " laptop ", 8); n += 8; idtag(t + n); while (t[n]) n++; }
    t[n++] = '\r'; t[n++] = '\n'; t[n] = 0; return n;
}
static void running(u32 no) { char t[24]; (void)stepline(t, no, 1); topput(L"00-running.txt", t, 0); }
static void norun(void) { topput(L"00-running.txt", "No step is running.\r\n", 0); }     /* 1.7: stays, see ld17r.inc */
#define BIT(n) (1ULL << (n))
#define NSTEP 64                                    /* 1.7: up to 63 steps, one bit each */
#define PICKSTEPS (~1ULL & ~BIT(27))                /* 27, the late snapshots, only runs in the driver */
static u64 numbits(const char *b) {                 /* "6\r\n11\r\n" -> bits 6 and 11 */
    u64 m = 0; u32 v = 0; int d = 0;
    for (;; b++) {
        if (*b >= '0' && *b <= '9') { v = v * 10 + (u32)(*b - '0'); d = 1; continue; }
        if (d && v >= 1 && v < NSTEP) m |= BIT(v);
        v = 0; d = 0;
        if (!*b) return m;
    }
}
static char gSk[8192];                              /* 00-skip.txt */
#define SKMAX (sizeof(gSk) - NSTEP * 20)            /* room for this laptop's lines behind it */
static u64 linebits(const char *b) {                /* one line */
    char t[64]; int n = 0; while (*b && *b != '\n' && n < 63) t[n++] = *b++;
    t[n] = 0; return numbits(t);
}
static u64 skipbits(const char *b) {                /* the numbers that count for this laptop */
    u64 m = 0; while (*b) { if (whosestep(b) < 2) m |= linebits(b); while (*b && *b != '\n') b++; if (*b) b++; }
    return m;
}
/* 00-skip.txt is written anew only when a number is taken out, new ones are added at the end (skipload): a power cut in between can't lose
   the others. 1.7.1: a line that names another laptop always stays, and a number without a laptop stays one while it is in m */
static void skipsave(u64 m) {
    u32 n = 0; u64 all = 0, kept = 0; const char *b = gSk; UN old = topget(L"00-skip.txt", gSk, SKMAX); if (!old) gSk[0] = 0;
    while (*b) {
        int w = whose(b); if (!w) all |= linebits(b); if (w == 2 && !gMe) kept |= linebits(b);
        for (; *b && *b != '\n'; b++) if (w == 2) gSk[n++] = *b;
        if (*b) { b++; if (w == 2) gSk[n++] = '\n'; }
    }
    if (n && gSk[n - 1] != '\n') gSk[n++] = '\n';
    m &= ~kept; for (u32 i = 1; i < NSTEP; i++) if (m >> i & 1) n += stepline(gSk + n, i, !(all >> i & 1));
    if (!n) { memcpy(gSk, "No step is skipped.\r\n", 21); n = 21; }
    while (n < old) gSk[n++] = ' ';                  /* in one write: half a line of the old text could pass for a number */
    gSk[n] = 0; topput(L"00-skip.txt", gSk, 0);
}
/* 1.5.4: up to 1.5.2 every picker run left its last step behind in 00-running.txt (see fdrop), so 26 was skipped next time,
   then 25 was the last step, and so on. Once per volume 21 - 27 are taken out, and the unbroken row below them if 21 - 26 were
   all there; a step that really hangs is recorded again by the next run. The file 00-cleaned2.txt says it was done
   (1.5.4 wrote 00-cleaned.txt and left a lone 24 or 25 in). It is written last: a power cut only repeats the clean-up. */
#ifdef FULL_ONCE
static int fulldone(void) {                         /* 00-full-done.txt: from an older version it counts for every laptop */
    FILEP *f = 0; int named = 0, me = 0;
    if (gTop->Open(gTop, &f, L"00-full-done.txt", MODE_READ, 0)) return 0;
    f->Close(f); if (!topget(L"00-full-done.txt", gSk, sizeof(gSk))) return 1;
    for (const char *b = gSk; *b; ) { int w = whose(b); if (w) named = 1; if (w == 1) me = 1; while (*b && *b != '\n') b++; if (*b) b++; }
    return me || !named;
}
#endif
static void skipload(void) {
    char b[64]; u64 hung = 0, was; if (!topget(L"00-skip.txt", gSk, SKMAX)) gSk[0] = 0;
    was = skipbits(gSk);
    if (topget(L"00-running.txt", b, sizeof(b))) {
        int w = whosestep(b); if (w < 2) hung = numbits(b);
        if (numbits(b)) {                            /* onto the list as it is, whose ever it is: this run writes its own here */
            char t[68] = "\r\n"; u32 n = 2; for (u32 i = 0; b[i] && b[i] != '\r' && b[i] != '\n' && n < 65; i++) t[n++] = b[i];
            t[n] = 0; int in = 0; for (const char *q = gSk; *q && !in; q++) in = *q == t[2] && (q == gSk || q[-1] == '\n') && eq(q, t + 2, n - 2) && (u8)q[n - 2] < ' ';
            t[n++] = '\r'; t[n++] = '\n'; t[n] = 0; if (!in) topput(L"00-skip.txt", t, 1);
            was |= hung; if (!hung) norun();
        }
    }
    gSkip = was | hung;
    int clean = !topget(L"00-cleaned2.txt", b, sizeof(b));
    if (clean) {
        if ((gSkip >> 21 & 63) == 63) for (u32 i = 20; i && (gSkip >> i & 1); i--) gSkip &= ~BIT(i);
        gSkip &= ~(127ULL << 21);
    }
    if (gSkip != was) skipsave(gSkip);
    if (hung) norun();
    if (clean) topput(L"00-cleaned2.txt", "Wrong entries of LaptopDump 1.5.2 and older were taken out of 00-skip.txt once.\r\n", 0);
}
/* 1.5.3: the automatic run leaves out what could freeze a laptop before its picker (device memory, SPI, SMBus, Super I/O,
   codecs, TPM). A stalled bus read also stops the firmware's watchdog timer, so nothing would restart it. */
#ifdef FULL_ONCE                                    /* 1.6.3: for a laptop whose picker takes no keys: every step by itself, once per volume */
#define NOTAUTO 0ULL
#elif defined(DUMP_DRIVER)
#define NOTAUTO (7ULL << 5 | BIT(14) | 63ULL << 21 | ~0ULL << 28)  /* steps 5 - 7, 14, 21 - 26, 28 and up */
#else
#define NOTAUTO 0ULL
#endif
static int step(const char *what) {
    u32 no = 0;
    for (const char *p = what; *p >= '0' && *p <= '9'; p++) no = no * 10 + (u32)(*p - '0');
    if (no && no < NSTEP && (NOTAUTO >> no & 1)) {
        logline(what); logline("   left to LaptopDump in the picker");
        sum("Step "); sum(what); sum(": left to LaptopDump in the picker\r\n");
        return 0;
    }
    if (gWatch && no && no < NSTEP && (gSkip >> no & 1)) return 0;     /* not hung: the full dump has it */
    gStepNo = (int)no;
    saya("\r\n"); saya(what); saya(" ");
    if (no && no < NSTEP && (gSkip >> no & 1)) {
        static char t[160]; UN n = 0;
        for (const char *p = what; *p && n < 100; p++) t[n++] = *p;
        for (const char *p = ": SKIPPED (it stopped the machine on an earlier run)"; *p; p++) t[n++] = *p;
        t[n] = 0;
        logline(t); sum("Step "); sum(t); sum("\r\n");
        saya("- skipped: it stopped the machine on an earlier run (delete \\LAPTOP-DUMP\\00-skip.txt to try it again)");
        return 0;
    }
    if (!no) { logline(what); return 1; }             /* "Done" stays the last line of a finished run */
    running(no);
    ((WATCHDOG)gST->BS->f[29])(600, 0x10001, 0, 0);
    logline(what);
    return 1;
}

/* ---- ACPI ---- */
static u8 *gTab[96]; static int gNTab;
static void addtab(u64 a) {
    u8 *t = (u8 *)(UN)a;
    if (!a || (a >> 32) > (sizeof(UN) > 4 ? 0xFFFFFFFFu : 0) || gNTab >= 96) return;
    for (int i = 0; i < gNTab; i++) if (gTab[i] == t) return;
    gTab[gNTab++] = t;
}
/* 1.7, in ld17u.inc and ld15.inc: private strings are blanked in what is written */
static const u8 *aclean(const u8 *t, u32 l); static u32 privblank(u8 *p, UN n); static void privacpi(void); static u32 dpsafe(const u8 *n);
static void privadd(const char *s, u32 max); static int gPrivOk;
static u32 tlen(const u8 *t) { u32 l = *(const u32 *)(t + 4); return eq(t, "FACS", 4) ? (l ? l : 64) : l; }
static void acpi(void) {
    const u8 *rsdp = 0;
    for (UN i = 0; i < gST->NTab; i++) if (eq(&gST->Tab[i].Guid, &gAcpi20, 16)) rsdp = gST->Tab[i].Table;
    for (UN i = 0; !rsdp && i < gST->NTab; i++) if (eq(&gST->Tab[i].Guid, &gAcpi10, 16)) rsdp = gST->Tab[i].Table;
    if (!rsdp || !eq(rsdp, "RSD PTR ", 8)) { sum("ACPI: no RSDP in the system table\r\n"); return; }
    u64 xs = rsdp[15] >= 2 ? *(const u64 *)(rsdp + 24) : 0; u32 rs = *(const u32 *)(rsdp + 16);
    fwrite_all("acpi\\00-RSDP.bin", rsdp, rsdp[15] >= 2 ? 36 : 20);
    if (xs && !(xs >> 32 && sizeof(UN) == 4)) {
        const u8 *x = (const u8 *)(UN)xs; u32 n = (*(const u32 *)(x + 4) - 36) / 8;
        addtab(xs);
        for (u32 i = 0; i < n && i < 90; i++) addtab(*(const u64 *)(x + 36 + 8 * i));
    } else if (rs) {
        const u8 *r = (const u8 *)(UN)rs; u32 n = (*(const u32 *)(r + 4) - 36) / 4;
        addtab(rs);
        for (u32 i = 0; i < n && i < 90; i++) addtab(*(const u32 *)(r + 36 + 4 * i));
    }
    int base = gNTab;
    for (int i = 0; i < base; i++) if (eq(gTab[i], "FACP", 4)) {
        const u8 *f = gTab[i]; u32 l = tlen(f);
        u64 xd = l >= 148 ? *(const u64 *)(f + 140) : 0, xf = l >= 140 ? *(const u64 *)(f + 132) : 0;
        addtab(xd ? xd : *(const u32 *)(f + 40));
        addtab(xf ? xf : *(const u32 *)(f + 36));
        sum("ACPI FADT: flags "); sumhx(*(const u32 *)(f + 112), 8);
        if (l >= 129) { sum(", reset register space "); sumhx(f[116], 2); sum(" address "); sumhx(*(const u32 *)(f + 120), 8);
                        sum(" value "); sumhx(f[128], 2); }
        sum("\r\n");
    }
    privacpi();
    if (!gPrivOk) sum("ACPI tables: this laptop's own SMBIOS was not found, so serial numbers in acpi\\ are NOT blanked. Keep that folder private.\r\n");
    sum("ACPI tables (as OpenCore hands them on when started from its picker): ");
    for (int i = 0; i < gNTab; i++) {
        const u8 *t = gTab[i]; u32 l = tlen(t);
        char nm[40] = "acpi\\"; int o = 5;
        if (l < 36 && !eq(t, "FACS", 4)) continue;
        if (l > 0x200000) continue;
        nm[o++] = (char)('0' + (i + 1) / 10); nm[o++] = (char)('0' + (i + 1) % 10); nm[o++] = '-';
        for (int k = 0; k < 4; k++) { char c = (char)t[k]; nm[o++] = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_'; }
        if (!eq(t, "FACS", 4)) {
            nm[o++] = '-';
            for (int k = 16; k < 24; k++) { char c = (char)t[k]; if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) nm[o++] = c; }
        }
        nm[o++] = '.'; nm[o++] = 'a'; nm[o++] = 'm'; nm[o++] = 'l'; nm[o] = 0;
        fwrite_all(nm, aclean(t, l), l);              /* the Windows product key, a passed-on network address and serial numbers are blanked */
        sum(nm + 5); sum(" ");
    }
    sum("\r\n");
}
/* _WDG: Name (_WDG, Buffer (n) { 20-byte entries }) = 08 '_WDG' 11 PkgLength size-opcode size, then the bytes */
static void wmi(void) {
    int found = 0;
    ps("WMI data blocks (_WDG) in the ACPI tables. GUID as written in Windows; id = the two characters of the WQxx / WSxx /\r\n"
       "WMxx / WExx method, or the Notify value when flag 08 (event) is set; flags: 01 expensive, 02 method, 04 string, 08 event.\r\n\r\n");
    for (int i = 0; i < gNTab; i++) {
        const u8 *t = gTab[i]; u32 l = tlen(t);
        if (l < 44 || l > 0x200000 || eq(t, "FACS", 4)) continue;
        for (u32 p = 36; p + 12 < l; p++) {
            if (t[p] != 0x08 || !eq(t + p + 1, "_WDG", 4) || t[p + 5] != 0x11) continue;
            u32 q = p + 6, pl = (u32)(t[q] >> 6) + 1, n = 0;
            q += pl;
            if (t[q] == 0x0A) { n = t[q + 1]; q += 2; }
            else if (t[q] == 0x0B) { n = t[q + 1] | (u32)t[q + 2] << 8; q += 3; }
            else if (t[q] == 0x0C) { n = *(const u32 *)(t + q + 1); q += 5; }
            else continue;
            if (q + n > l) continue;
            ps("table "); for (int k = 0; k < 4; k++) pc((char)t[k]); ps(" offset "); hx(p, 6); ps(": "); dec(n / 20); ps(" entries"); nl();
            for (u32 e = 0; e + 20 <= n; e += 20) {
                const u8 *g = t + q + e;
                ps("  {"); hx(*(const u32 *)g, 8); pc('-'); hx(*(const u16 *)(g + 4), 4); pc('-'); hx(*(const u16 *)(g + 6), 4); pc('-');
                hx(g[8], 2); hx(g[9], 2); pc('-'); for (int k = 10; k < 16; k++) hx(g[k], 2);
                ps("}  id ");
                if (g[19] & 8) { ps("notify "); hx(g[16], 2); } else { pc((char)g[16]); pc((char)g[17]); }
                ps("  instances "); dec(g[18]); ps("  flags "); hx(g[19], 2); nl();
            }
            nl(); found++;
        }
    }
    if (!found) ps("None found.\r\n");
    /* 1.5: the compiled MOF (what each WMI method and event is called and takes) is a "FOMB" buffer in the tables:
       written as wmi-mof-N.bmf (bmfdec decodes it) */
    int nmof = 0;
    for (int i = 0; i < gNTab && nmof < 9; i++) {
        const u8 *t = gTab[i]; u32 l = tlen(t);
        if (l < 52 || l > 0x200000 || eq(t, "FACS", 4)) continue;
        for (u32 p = 36; p + 16 <= l && nmof < 9; p++) {
            if (!eq(t + p, "FOMB", 4) || *(const u32 *)(t + p + 4) != 1) continue;
            u32 cs = *(const u32 *)(t + p + 8);
            if (!cs || cs > l - p - 16) continue;
            char nm[16] = "wmi-mof-0.bmf"; nm[8] = (char)('1' + nmof);
            fwrite_all(nm, t + p, cs + 16); nmof++;
            ps("Compiled MOF in "); for (int k = 0; k < 4; k++) pc((char)t[k]); ps(" at "); hx(p, 6); ps(": "); dec(cs + 16); ps(" bytes, "); ps(nm); nl();
            p += cs + 15;
        }
    }
    flush("wmi.txt");
    sum("WMI: "); sumhx((u32)found, 2); sum(" _WDG block(s), "); sumhx((u32)nmof, 2); sum(" compiled MOF buffer(s), see wmi.txt\r\n");
}
/* an ACPI EC on ports 62 / 66: a PNP0C09 device and IO (Decode16, 0x62 ...) + IO (Decode16, 0x66 ...) in the same table */
static int ec_declared(void) {
    static const u8 id[4] = {0x41, 0xD0, 0x0C, 0x09}, p62[6] = {0x47, 0x01, 0x62, 0x00, 0x62, 0x00}, p66[6] = {0x47, 0x01, 0x66, 0x00, 0x66, 0x00};
    for (int i = 0; i < gNTab; i++) {
        const u8 *t = gTab[i]; u32 l = tlen(t); int a = 0, b = 0, c = 0;
        if (l < 44 || l > 0x200000 || eq(t, "FACS", 4)) continue;
        for (u32 p = 36; p + 6 <= l; p++) {
            if (eq(t + p, id, 4)) a = 1;
            if (eq(t + p, p62, 6)) b = 1;
            if (eq(t + p, p66, 6)) c = 1;
        }
        if (a && b && c) return 1;
    }
    return 0;
}

/* ---- SMBIOS ---- */
static const char *smstr(const u8 *s, const u8 *end, u8 idx) {      /* string idx of the structure at s */
    const u8 *p = s + s[1];
    if (!idx) return "";
    while (--idx && p < end) { while (p < end && *p) p++; p++; }
    return p < end ? (const char *)p : "";
}
/* 1.5: the structures at t (tl bytes); tochip: the identity lines of chips.txt come from this copy */
static int gMaker;                                  /* the firmware's own SMBIOS: 0 not seen, 1 another maker, 2 Acer */
static void smbios_walk(const u8 *t, u32 tl, const char *tag, int tochip) {
    const u8 *end = t + tl, *s = t;
    sum("SMBIOS ("); sum(tag); sum("): ");
    while (s + 4 <= end && s[1] >= 4) {
        if (s[0] == 0 && s[1] >= 9) {
            sum("BIOS "); sum(smstr(s, end, s[4])); sum(" / "); sum(smstr(s, end, s[5])); sum(" / "); sum(smstr(s, end, s[8])); sum("; ");
            if (tochip) { chip("BIOS: "); chip(smstr(s, end, s[4])); chip(", version "); chip(smstr(s, end, s[5])); chip(", "); chip(smstr(s, end, s[8]));
                          if (s[1] >= 0x18 && s[0x16] != 0xFF) { chip(", EC firmware "); chipdec(s[0x16]); chip("."); chipdec(s[0x17]); } chip("\r\n"); }
        }
        if (s[0] == 1 && s[1] >= 8) {
            sum("system "); sum(smstr(s, end, s[4])); sum(" / "); sum(smstr(s, end, s[5])); sum(" / "); sum(smstr(s, end, s[6])); sum("; ");
            if (tochip) { const char *m = smstr(s, end, s[4]); gMaker = (m[0] | 32) == 'a' && (m[1] | 32) == 'c' && (m[2] | 32) == 'e' && (m[3] | 32) == 'r' ? 2 : 1; }
            if (tochip) { chip("Laptop: "); chip(smstr(s, end, s[4])); chip(" "); chip(smstr(s, end, s[5])); chip(" ("); chip(smstr(s, end, s[6]));
                          if (s[1] >= 0x1B) { chip(", SKU "); chip(smstr(s, end, s[0x19])); chip(", family "); chip(smstr(s, end, s[0x1A])); } chip(")\r\n"); }
        }
        if (s[0] == 2 && s[1] >= 6) {
            sum("board "); sum(smstr(s, end, s[4])); sum(" / "); sum(smstr(s, end, s[5])); sum("; ");
            if (tochip) { chip("Board: "); chip(smstr(s, end, s[4])); chip(" "); chip(smstr(s, end, s[5])); chip(", version "); chip(smstr(s, end, s[6])); chip("\r\n"); }
        }
        if (s[0] == 17 && s[1] >= 0x1B && tochip) {                    /* a memory slot: size, type, speed, maker, part */
            u32 mb = *(const u16 *)(s + 0x0C);
            if (mb == 0x7FFF && s[1] >= 0x20) mb = *(const u32 *)(s + 0x1C);
            else if (mb & 0x8000) mb = (mb & 0x7FFF) / 1024;
            if (mb && mb != 0xFFFF) {
                static const char *mt[] = {"DDR", "DDR2", "DDR2 FB", "?", "?", "?", "DDR3", "FBD2", "DDR4", "LPDDR", "LPDDR2", "LPDDR3", "LPDDR4", "?", "HBM", "HBM2", "DDR5", "LPDDR5", "HBM3"};
                chip("Memory (SMBIOS): "); chip(smstr(s, end, s[0x10])); chip(", "); chipdec(mb); chip(" MB ");
                chip(s[0x12] >= 0x12 && s[0x12] <= 0x24 ? mt[s[0x12] - 0x12] : "?"); chip(", "); chipdec(*(const u16 *)(s + 0x15)); chip(" MT/s, ");
                chip(smstr(s, end, s[0x17])); chip(" "); chip(smstr(s, end, s[0x1A])); chip("\r\n");
            }
        }
        if (s[0] == 127) break;
        const u8 *p = s + s[1];
        while (p + 1 < end && (p[0] || p[1])) p++;
        s = p + 2;
    }
    sum("\r\n");
}
static u32 smtab(const u8 *ep, u64 *ta) {           /* where the table is and how long; 0 = nothing to read */
    u32 tl;
    if (eq(ep, "_SM3_", 5)) { tl = *(const u32 *)(ep + 0x0C); *ta = *(const u64 *)(ep + 0x10); }
    else { tl = *(const u16 *)(ep + 0x16); *ta = *(const u32 *)(ep + 0x18); }
    return !*ta || tl < 4 || tl > 0x40000 || !mmok_lo(*ta, tl) ? 0 : tl;
}
static void smbios_raw(const u8 *ta, u32 tl, const char *f2, int own); static const char *smmaker(const u8 *t, u32 tl);
static int smbios_one(const u8 *ep, const char *tag, const char *f1, const char *f2, int tochip) {
    u32 el = eq(ep, "_SM3_", 5) ? (ep[6] < 0x18 ? 0x18 : ep[6]) : (ep[5] < 0x1F ? 0x1F : ep[5]), tl; u64 ta;
    if (!(tl = smtab(ep, &ta))) return 0;
    if (tochip == 2) tochip = !eq(smmaker((const u8 *)(UN)ta, tl), "Apple", 5);   /* 1.7: the system table's copy counts as the laptop's own unless OpenCore put the Mac's there */
    fwrite_all(f1, ep, el);
    smbios_walk((const u8 *)(UN)ta, tl, tag, tochip);
    smbios_raw((const u8 *)(UN)ta, tl, f2, tochip);         /* 1.7: serial numbers blanked */
    return 1 + tochip;
}
/* 1.7: where OpenCore puts the Mac's tables with CustomSMBIOSGuid (UpdateSMBIOSMode Custom) */
static const EFI_GUID gSmbiosA  = {0xeb9d2d35, 0x2d88, 0x11d3, {0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}};
static const EFI_GUID gSmbios3A = {0xf2fd1545, 0x9794, 0x4a2c, {0x99, 0x2e, 0xe5, 0xbb, 0xcf, 0x20, 0xe3, 0x94}};
static const EFI_GUID gSmbios3 = {0xf2fd1544, 0x9794, 0x4a2c, {0x99, 0x2e, 0xe5, 0xbb, 0xcf, 0x20, 0xe3, 0x94}};
static void smbios(void) {
    int own = 0;                                   /* 1.5: the firmware's own copy first: chips.txt names the real machine */
    for (u32 a = 0xF0000; a < 0x100000; a += 16) {
        const u8 *p = (const u8 *)(UN)a; u8 c = 0;
        if (eq(p, "_SM3_", 5) && p[6] >= 0x18 && p[6] <= 0x20) {
            for (u32 k = 0; k < p[6]; k++) c = (u8)(c + p[k]);
            if (!c && smbios_one(p, "SMBIOS 3, the firmware's own, F0000-FFFFF", "smbios3-bios-entry.bin", "smbios3-bios.bin", !own)) own = 1;
            continue;
        }
        if (!eq(p, "_SM_", 4) || p[5] < 0x1E || p[5] > 0x20) continue;
        for (u32 k = 0; k < p[5]; k++) c = (u8)(c + p[k]);
        if (c) continue;
        if (smbios_one(p, "the firmware's own, F0000-FFFFF", "smbios-bios-entry.bin", "smbios-bios.bin", !own)) own = 1;
    }
    for (UN i = 0; i < gST->NTab; i++) { const EFI_GUID *g = &gST->Tab[i].Guid; const u8 *p = gST->Tab[i].Table;
        if (eq(g, &gSmbios3, 16) && eq(p, "_SM3_", 5) && smbios_one(p, "SMBIOS 3 from the system table", "smbios3-efi-entry.bin", "smbios3-efi.bin", own ? 0 : 2) == 2) own = 1; }
    for (UN i = 0; i < gST->NTab; i++) { const EFI_GUID *g = &gST->Tab[i].Guid; const u8 *p = gST->Tab[i].Table;
        if (eq(g, &gSmbios, 16) && eq(p, "_SM_", 4) && smbios_one(p, "from the system table: the firmware's, unless OpenCore replaced it",
                "smbios-efi-entry.bin", "smbios-efi.bin", own ? 0 : 2) == 2) own = 1;
        if (eq(g, &gSmbiosA, 16) && eq(p, "_SM_", 4)) smbios_one(p, "the Mac's, from OpenCore", "smbios-mac-entry.bin", "smbios-mac.bin", 0);
        if (eq(g, &gSmbios3A, 16) && eq(p, "_SM3_", 5)) smbios_one(p, "the Mac's, from OpenCore, SMBIOS 3", "smbios3-mac-entry.bin", "smbios3-mac.bin", 0); }
    if (!own) chip("(no SMBIOS of the laptop's own found: the identity lines in summary.txt are the Mac's from OpenCore)\r\n");
}

/* ---- PCI ---- */
static u32 gDev[256]; static u32 gNDev;            /* 1.5: every function found, as bus << 8 | dev << 3 | fn */
static u32 pci_fn(u32 b, u32 d, u32 f) {
    u32 r[64];
    if (gNDev < 256) gDev[gNDev++] = b << 8 | d << 3 | f;
    for (u32 i = 0; i < 64; i++) r[i] = cfg(b, d, f, i * 4);
    u32 ht = (r[3] >> 16) & 0x7f;
    hx(b, 2); pc(':'); hx(d, 2); pc('.'); hx(f, 1); ps(" id "); hx(r[0] & 0xffff, 4); pc(':'); hx(r[0] >> 16, 4);
    ps(" class "); hx(r[2] >> 8, 6); ps(" rev "); hx(r[2] & 0xff, 2); ps(" hdr "); hx(ht, 2);
    if (ht == 0) { ps(" subsystem "); hx(r[11] & 0xffff, 4); pc(':'); hx(r[11] >> 16, 4); }
    if (ht == 1) { ps(" bus "); hx((r[6] >> 8) & 0xff, 2); pc('-'); hx((r[6] >> 16) & 0xff, 2); }
    nl();
    hexrows((const u8 *)r, 256, 0);
    nl();
    return (r[3] >> 16) & 0x80;
}
static void pci(void) {
    u32 n = 0;
    ps("PCI configuration space as the firmware and OpenCore left it (mechanism 1, 256 bytes per function)\r\n\r\n");
    for (u32 b = 0; b < 256; b++)
        for (u32 d = 0; d < 32; d++) {
            if ((cfg(b, d, 0, 0) & 0xffff) == 0xffff) continue;
            u32 multi = pci_fn(b, d, 0); n++;
            for (u32 f = 1; multi && f < 8; f++)
                if ((cfg(b, d, f, 0) & 0xffff) != 0xffff) { pci_fn(b, d, f); n++; }
        }
    flush("pci.txt");
    sum("PCI: "); sumhx(n, 3); sum(" functions; host bridge "); sumhx(cfg(0, 0, 0, 0) & 0xffff, 4); sum(":"); sumhx(cfg(0, 0, 0, 0) >> 16, 4);
    sum(" subsystem "); sumhx(cfg(0, 0, 0, 0x2C) & 0xffff, 4); sum(":"); sumhx(cfg(0, 0, 0, 0x2C) >> 16, 4); sum("\r\n");
}
static void ich(void) {
    u32 id = cfg(0, 31, 0, 0), cls = cfg(0, 31, 0, 8) >> 16;
    if ((id & 0xffff) != 0x8086 || cls != 0x0601) { sum("Chipset blocks: 00:1f.0 is not an Intel LPC bridge, skipped\r\n"); return; }
    u32 pm = cfg(0, 31, 0, 0x40) & 0xFF80, gp = cfg(0, 31, 0, 0x48) & 0xFFC0, rc = cfg(0, 31, 0, 0xF0);
    u32 dv = id >> 16, ng = (dv >= 0x2640 && dv <= 0x2642) || (dv >= 0x27B8 && dv <= 0x27BD) ? 64 : 128;   /* ICH6 / ICH7: 64 bytes of GPIO */
    static u8 t[128];
    sum("Intel LPC "); sumhx(id >> 16, 4); sum(": PMBASE "); sumhx(pm, 4); sum(", GPIOBASE "); sumhx(gp, 4); sum(", RCBA "); sumhx(rc, 8); sum("\r\n");
    /* PMBASE + 14h - 19h are the LV2 - LV6 registers: READING one puts the processor into that C-state. Left out (00). */
    logline("   6: PM I/O block");
    if (pm) { for (u32 i = 0; i < 128; i++) t[i] = i >= 0x14 && i <= 0x19 ? 0 : inb((u16)(pm + i)); fwrite_all("io-pm.bin", t, 128); }
    logline("   6: GPIO I/O block");
    if (gp) { for (u32 i = 0; i < ng; i++) t[i] = inb((u16)(gp + i)); fwrite_all("io-gpio.bin", t, ng); }
    /* 2 Dec (Acer 5750G HM65: rcba.bin 0 bytes, the dump stopped here): through RAM, see fwrite_mmio() */
    if ((rc & 1) && (rc & 0xFFFFC000u)) {
        logline("   6: RCBA, 16 KB");
        if (!fwrite_mmio("rcba.bin", rc & 0xFFFFC000u, 0x4000)) sum("RCBA: rcba.bin could not be written\r\n");
    } else sum("RCBA: not enabled (bit 0 of LPC F0 clear), not read\r\n");
}

/* ---- HD audio: every codec's widgets, read with the controller's immediate command interface ----
   Only "get" verbs go to the codecs (parameters F00, connection list F02, selected input F01, power state F05, pin
   control F07, EAPD F0C, pin configuration F1C, subsystem F20, GPIO F15-F17). Processing coefficients are not read:
   that needs a "set index" verb. The controller is changed only as far as the commands need and put back afterwards:
   memory decoding when it is off, CRST when the controller is in reset, CORB / RIRB DMA paused while a driver
   (OpenCore's AudioDxe) has them running. A controller without the immediate interface is left alone after one try. */
static void outw16(u16 port, u16 v) { __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(port)); }
static u16 inw16(u16 port) { u16 v; __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static u16 cfg16(u32 b, u32 d, u32 f, u32 off) { outl(0xCF8, 0x80000000u | (b << 16) | (d << 11) | (f << 8) | (off & 0xFC)); return inw16((u16)(0xCFC + (off & 2))); }
static void cfgw16(u32 b, u32 d, u32 f, u32 off, u16 v) { outl(0xCF8, 0x80000000u | (b << 16) | (d << 11) | (f << 8) | (off & 0xFC)); outw16((u16)(0xCFC + (off & 2)), v); }
#define R8(o) (*(volatile u8 *)(hb + (o)))
#define R16(o) (*(volatile u16 *)(hb + (o)))
#define R32(o) (*(volatile u32 *)(hb + (o)))
static volatile u8 *hb; static int hda_dead;
static int mmok(u64 a, u64 n);
static int hda_cmd(u32 cad, u32 nid, u32 verb, u32 pay, u32 *resp) {
    *resp = 0;
    if (hda_dead) return 0;
    for (int i = 0; i < 1000 && (R16(0x68) & 1); i++) gStall(100);
    if (R16(0x68) & 1) { hda_dead = 1; return 0; }
    R16(0x68) = 2;                                 /* clear a stale result-valid */
    R32(0x60) = (cad << 28) | (nid << 20) | (verb << 8) | pay;
    R16(0x68) = 1;                                 /* send */
    for (int i = 0; i < 1000; i++) {
        if ((R16(0x68) & 3) == 2) { *resp = R32(0x64); return 1; }
        gStall(100);
    }
    hda_dead = 1;
    return 0;
}
static u32 hp(u32 c, u32 n, u32 par) { u32 r; hda_cmd(c, n, 0xF00, par, &r); return r; }
static u32 hv(u32 c, u32 n, u32 verb) { u32 r; hda_cmd(c, n, verb, 0, &r); return r; }
static void kv(const char *k, u32 v, int d) { pc(' '); ps(k); pc('='); hx(v, d); }
static void hda_codec(u32 c) {
    u32 vid = hp(c, 0, 0), sub = hp(c, 0, 4), fg0 = (sub >> 16) & 0xff, nfg = sub & 0xff;
    if (hda_dead || vid == 0 || vid == 0xffffffffu) return;
    ps("codec "); dec(c); kv("vendor", vid, 8); kv("revision", hp(c, 0, 2), 8); nl();
    {                                                  /* 1.5 */
        static const struct { u16 v; const char *n; } mk[] = {{0x10EC, "Realtek"}, {0x11D4, "Analog Devices"}, {0x14F1, "Conexant"},
            {0x111D, "IDT"}, {0x8384, "SigmaTel"}, {0x8086, "Intel (HDMI / DisplayPort)"}, {0x1002, "AMD (HDMI)"}, {0x10DE, "NVIDIA (HDMI)"},
            {0x1106, "VIA"}, {0x1013, "Cirrus Logic"}, {0x434D, "C-Media"}, {0x1AEC, "Wolfson"}, {0, 0}};
        const char *mn = "codec";
        for (int i = 0; mk[i].n; i++) if (mk[i].v == vid >> 16) mn = mk[i].n;
        chip("Audio codec at address "); chipdec(c); chip(": "); chip(mn); chip(" "); chiphx(vid >> 16, 4); chip(":"); chiphx(vid & 0xFFFF, 4);
        chip(", revision "); chiphx(hp(c, 0, 2), 8); chip(", subsystem "); chiphx(fg0 ? hv(c, fg0, 0xF20) : 0, 8); chip("\r\n");
    }
    for (u32 g = fg0; g < fg0 + nfg && g < 256 && !hda_dead; g++) {
        u32 w = hp(c, g, 4), w0 = (w >> 16) & 0xff, nw = w & 0xff;
        ps(" group nid="); hx(g, 2); kv("type", hp(c, g, 5), 4); kv("subsystem", hv(c, g, 0xF20), 8); kv("pcm", hp(c, g, 0x0A), 8);
        kv("formats", hp(c, g, 0x0B), 8); kv("inamp", hp(c, g, 0x0D), 8); kv("outamp", hp(c, g, 0x12), 8); kv("power", hp(c, g, 0x0F), 8);
        kv("gpiocount", hp(c, g, 0x11), 8); kv("gpiodata", hv(c, g, 0xF15), 2); kv("gpioenable", hv(c, g, 0xF16), 2);
        kv("gpiodir", hv(c, g, 0xF17), 2); kv("powerstate", hv(c, g, 0xF05), 3); nl();
        for (u32 n = w0; n < w0 + nw && n < 256 && !hda_dead; n++) {
            u32 caps = hp(c, n, 9), type = (caps >> 20) & 15, cl = hp(c, n, 0x0E);
            static const char *tn[16] = {"out", "in", "mixer", "selector", "pin", "power", "knob", "beep", "8", "9", "a", "b", "c", "d", "e", "vendor"};
            ps("  nid="); hx(n, 2); pc(' '); ps(tn[type]); kv("caps", caps, 8);
            if (caps & 2) kv("inamp", hp(c, n, 0x0D), 8);
            if (caps & 4) kv("outamp", hp(c, n, 0x12), 8);
            if (type < 2) { kv("pcm", hp(c, n, 0x0A), 8); kv("formats", hp(c, n, 0x0B), 8); }
            if (type == 4) { kv("pincap", hp(c, n, 0x0C), 8); kv("config", hv(c, n, 0xF1C), 8); kv("pinctl", hv(c, n, 0xF07), 2);
                             if (hp(c, n, 0x0C) & 0x10000) kv("eapd", hv(c, n, 0xF0C), 2); }
            if (caps & 0x400) kv("powerstate", hv(c, n, 0xF05), 3);
            if (caps & 4) { u32 l, r; hda_cmd(c, n, 0xBA0, 0, &l); hda_cmd(c, n, 0xB80, 0, &r); kv("outgain", (l & 0xFF) << 8 | (r & 0xFF), 4); }      /* 1.7: left, right; bit 7 = mute */
            if (caps & 2) for (u32 i = 0, m = type == 4 || !(cl & 0x7F) ? 1 : cl & 0x7F; i < m && i < 16 && !hda_dead; i++) { u32 l, r; hda_cmd(c, n, 0xB20, i, &l); hda_cmd(c, n, 0xB00, i, &r); kv("ingain", (l & 0xFF) << 8 | (r & 0xFF), 4); }
            if (type == 4 && (hp(c, n, 0x0C) & 6) == 4) kv("sense", hv(c, n, 0xF09), 8);        /* pins that need no trigger */
            if ((caps & 0x100) && (cl & 0x7f)) {
                u32 nc = cl & 0x7f, lng = cl & 0x80;
                if (nc > 1) kv("selected", hv(c, n, 0xF01), 2);
                ps(" conn=");
                for (u32 i = 0; i < nc && !hda_dead; i += lng ? 2 : 4) {
                    u32 r; hda_cmd(c, n, 0xF02, i, &r);
                    for (u32 k = 0; k < (lng ? 2u : 4u) && i + k < nc; k++) {
                        if (i + k) pc(',');
                        if (lng) hx((r >> (16 * k)) & 0xffff, 4); else hx((r >> (8 * k)) & 0xff, 2);
                    }
                }
            }
            nl();
        }
    }
    /* 1.5: Realtek codecs keep their tuning (EAPD, amplifiers, jack detect, headphone mode) in coefficients behind the
       vendor widget 20h: index 00-7F read with "set coefficient index" + "get coefficient", the index put back after */
    if ((vid >> 16) == 0x10EC && !hda_dead && ((hp(c, 0x20, 9) >> 20) & 15) == 15) {
        u32 r, save = hv(c, 0x20, 0xD00) & 0xFFFF;
        ps(" Realtek coefficients (vendor widget 20h, index: values)");
        for (u32 i = 0; i < 0x80 && !hda_dead; i++) {
            hda_cmd(c, 0x20, 0x500, i, &r);
            hda_cmd(c, 0x20, 0xC00, 0, &r);
            if (!(i & 7)) { nl(); ps("  "); hx(i, 2); pc(':'); }
            pc(' '); hx(r & 0xFFFF, 4);
        }
        hda_cmd(c, 0x20, 0x500 | (save >> 8), save & 0xFF, &r);
        nl();
    }
    nl();
}
static void audio(void) {
    int nctl = 0, ncodec = 0;
    ps("HD audio controllers and codecs (hexadecimal; conn = connection list, bit 7 of an entry = a range from the entry before)\r\n\r\n");
    for (u32 b = 0; b < 256; b++) for (u32 d = 0; d < 32; d++) for (u32 f = 0; f < 8; f++) {
        u32 id = cfg(b, d, f, 0);
        if ((id & 0xffff) == 0xffff) { if (!f) break; continue; }
        if ((cfg(b, d, f, 8) >> 16) == 0x0403) {
            u32 bar = cfg(b, d, f, 0x10), barh = (bar & 6) == 4 ? cfg(b, d, f, 0x14) : 0; u16 cmd = cfg16(b, d, f, 4);
            u64 hba = (u64)barh << 32 | (bar & ~0xFu);           /* 1.7: Dell's UEFI puts it above 4 GB (2F_FF028000 on the XPS 9550) */
            nctl++;
            ps("controller "); hx(b, 2); pc(':'); hx(d, 2); pc('.'); hx(f, 1); kv("id", id, 8); kv("subsystem", cfg(b, d, f, 0x2C), 8); kv("bar", bar, 8); if (barh) kv("high", barh, 8); nl();
            if ((bar & 1) || !mmok(hba, 0x4000)) { ps(" no memory address this build can reach: skipped\r\n\r\n"); }
            else {
                hb = (volatile u8 *)(UN)hba; hda_dead = 0;
                if (!(cmd & 2)) cfgw16(b, d, f, 4, (u16)(cmd | 2));
                u32 gctl = R32(0x08); u8 corb = R8(0x4C), rirb = R8(0x5C);
                if (!(gctl & 1)) {
                    R32(0x08) = gctl | 1;
                    for (int i = 0; i < 1000 && !(R32(0x08) & 1); i++) gStall(100);
                    gStall(2000);                              /* codecs announce themselves within 521 us */
                } else {
                    if (corb & 2) R8(0x4C) = (u8)(corb & ~2);
                    if (rirb & 2) R8(0x5C) = (u8)(rirb & ~2);
                    gStall(1000);
                }
                u16 st = R16(0x0E);
                kv("gcap", R16(0x00), 4); kv("version", (u32)R8(0x03) << 8 | R8(0x02), 4); kv("gctl", gctl, 8); kv("statests", st, 4);
                ps(gctl & 1 ? (corb & 2 ? " (a driver had it running: its command ring was paused)" : " (was out of reset)") : " (was in reset)"); nl(); nl();
                int answered = 0;
                for (u32 c = 0; c < 15; c++) {
                    if (st && !(st & (1u << c))) continue;     /* STATESTS names the codecs; a driver may have cleared it: 0 = try all */
                    UN before = len;
                    hda_dead = 0;                              /* an address without a codec just times out (100 ms) */
                    hda_codec(c);
                    if (len != before) { ncodec++; answered++; }
                }
                if (!answered) ps(" No codec answered on the immediate command interface (not every controller has one).\r\n\r\n");
                if (!(gctl & 1)) R32(0x08) = gctl;             /* back into reset, as found */
                else { if (corb & 2) R8(0x4C) = corb; if (rirb & 2) R8(0x5C) = rirb; }
                if (!(cmd & 2)) cfgw16(b, d, f, 4, cmd);
            }
        }
        if (!f && !(cfg(b, d, 0, 0x0C) & 0x800000)) break;
    }
    if (!nctl) ps("No HD audio controller (PCI class 0403) found.\r\n");
    flush("audio.txt");
    sum("Audio: "); sumhx((u32)nctl, 2); sum(" HD audio controller(s), "); sumhx((u32)ncodec, 2); sum(" codec(s) read (audio.txt)\r\n");
}

/* ---- 1.2: the input stack as the firmware has it (owner, Dell Inspiron 1520 / 1525: keyboard and trackpad dead in
   the picker). Which handles carry the text-input, pointer, Super I/O and USB protocols, with their device paths, and
   the 8042's status and command byte (controller command 20h, read with timer callbacks held off). ---- */
typedef EFI_STATUS (EFIAPI *LOCATEBUF)(UN, const EFI_GUID *, void *, UN *, EFI_HANDLE **);
typedef UN (EFIAPI *RAISETPL)(UN);
typedef void (EFIAPI *RESTORETPL)(UN);
static const EFI_GUID gDevPath = {0x09576e91, 0x6d3f, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static int kbc_free(void) { for (int i = 0; i < 1000; i++) { if (!(inb(0x64) & 2)) return 1; gStall(50); } return 0; }
static int kbc_get(int ms, u8 *v, int aux) {
    for (int i = 0; i < ms * 20; i++) {
        u8 s = inb(0x64);
        if (s & 1) { u8 x = inb(0x60); if (((s >> 5) & 1) == aux) { *v = x; return 1; } continue; }
        gStall(50);
    }
    return 0;
}
static void kbc_drain(void) { for (int i = 0; i < 64 && (inb(0x64) & 1); i++) { (void)inb(0x60); gStall(200); } }
/* 1.5.3: the 8042 command byte. A key byte can arrive between command 20h and its answer, so only two equal answers in a
   row count; without them nothing may be written back. */
static int kbc_cmdbyte(u8 *cb) {
    u8 v, last = 0; int have = 0;
    for (int i = 0; i < 10; i++) {
        kbc_drain();
        if (!kbc_free()) return 0;
        outb(0x64, 0x20);
        if (!kbc_get(50, &v, 0)) { have = 0; continue; }
        if (have && v == last) { *cb = v; return 1; }
        last = v; have = 1;
    }
    return 0;
}
static void input_to(const char *fname) {
    static const struct { EFI_GUID g; const char *n; } pr[] = {
        {{0x387477c1, 0x69c7, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}}, "SimpleTextInput"},
        {{0xdd9e7534, 0x7762, 0x4698, {0x8c, 0x14, 0xf5, 0x85, 0x17, 0xa6, 0x25, 0xaa}}, "SimpleTextInputEx"},
        {{0x31878c87, 0x0b75, 0x11d5, {0x9a, 0x4f, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}}, "SimplePointer"},
        {{0x8d59d32b, 0xc655, 0x4ae9, {0x9b, 0x15, 0xf2, 0x59, 0x04, 0x99, 0x2a, 0x43}}, "AbsolutePointer"},
        {{0x215fdd18, 0xbd50, 0x4feb, {0x89, 0x0b, 0x58, 0xca, 0x0b, 0x47, 0x39, 0xe9}}, "SuperIo (PS/2 and serial devices of the ISA bus driver)"},
        {{0x2b2f68d6, 0x0cd2, 0x44cf, {0x8e, 0x8b, 0xbb, 0xa2, 0x0b, 0x1b, 0x5b, 0x75}}, "UsbIo"},
    };
    HANDLE_PROTOCOL hproto = (HANDLE_PROTOCOL)gST->BS->f[16];
    ps("Input protocols and the device path of each handle (type.subtype:bytes per node; 02.01 = ACPI node, its first four\r\n"
       "bytes are the EISA id: d0410303 = PNP0303 keyboard, d0410f03 / d0410f13 = PS/2 mouse)\r\n\r\n");
    for (u32 i = 0; i < sizeof(pr) / sizeof(pr[0]); i++) {
        UN n = 0; EFI_HANDLE *h = 0;
        if (((LOCATEBUF)gST->BS->f[36])(2, &pr[i].g, 0, &n, &h)) n = 0;
        ps(pr[i].n); ps(": "); dec((u32)n); ps(" handle(s)"); nl();
        sum("Input: "); sum(pr[i].n); sum(" "); sumhx((u32)n, 2); sum("\r\n");
        for (UN k = 0; k < n && k < 40; k++) {
            const u8 *dp = 0;
            ps("  ");
            if (hproto(h[k], &gDevPath, (void **)&dp) || !dp) { ps("(no device path: a virtual or console-splitter device)"); nl(); continue; }
            for (int node = 0; node < 16; node++) {
                u32 l = dp[2] | (u32)dp[3] << 8;
                if (dp[0] == 0x7F || l < 4) break;
                hx(dp[0], 2); pc('.'); hx(dp[1], 2); pc(':');
                { u32 pv = dpsafe(dp); for (u32 b = 4; b < l && b < 28; b++) if (b < pv) hx(dp[b], 2); else ps(".."); }
                pc(' ');
                dp += l;
            }
            nl();
        }
        if (h) ((EFI_STATUS (EFIAPI *)(void *))gST->BS->f[6])(h);
        nl();
    }
    u8 st = inb(0x64);
    ps("8042 keyboard controller: status port 64 = "); hx(st, 2);
    if (st == 0xFF) ps(" (nothing decodes it)");
    else if (st & 1) ps(" (a byte is waiting in the output buffer: left there, command byte not read)");
    else {
        UN tpl = ((RAISETPL)gST->BS->f[0])(31);     /* no timer callback takes the answer as a key */
        u8 cb = 0; int ok = kbc_cmdbyte(&cb);        /* 1.5.4: two equal answers; a key or pad byte is not taken for one */
        if (!ok) kbc_drain();
        ((RESTORETPL)gST->BS->f[1])(tpl);
        if (ok) { ps(", command byte = "); hx(cb, 2); ps(" (bit 0 keyboard interrupt, 1 mouse interrupt, 4 keyboard disabled, 5 mouse disabled, 6 translation)"); }
        else ps(", no steady answer to command 20h");
    }
    {   /* 1.3: who has the console input (OpenCore's key support reads gST->ConIn) */
        const u8 *dp = 0;
        ps("gST->ConIn handle: ");
        if (!gST->ConInH || hproto(gST->ConInH, &gDevPath, (void **)&dp) || !dp) ps("no device path (console splitter)");
        else for (int node = 0; node < 16; node++) {
            u32 l = dp[2] | (u32)dp[3] << 8;
            if (dp[0] == 0x7F || l < 4) break;
            hx(dp[0], 2); pc('.'); hx(dp[1], 2); pc(':');
            for (u32 b = 4; b < l && b < 28; b++) hx(dp[b], 2);
            pc(' ');
            dp += l;
        }
        nl();
    }
    nl();
    flush(fname);
}
static void input(void) { input_to("input.txt"); }

/* 1.3 (26 Nov, the 1525's first dump): started by itself the tool runs while OpenCore is still loading its drivers -
   before Ps2KeyboardDxe / Ps2MouseDxe are connected - so input.txt cannot say whether they bound. Three more input
   snapshots, 25, 50 and 75 s later (OpenCore has connected its drivers and shows the picker by then): input-late-1..3.txt
   with which PS/2 handle got SimpleTextInput / SimplePointer, the 8042 state and the ConIn handle. A timer callback at
   TPL_CALLBACK; the image stays loaded (boot-service driver), the dump folder stays open for it. */
typedef EFI_STATUS (EFIAPI *CREATEEVENT)(u32, UN, void (EFIAPI *)(void *, void *), void *, void **);
typedef EFI_STATUS (EFIAPI *SETTIMER)(void *, u32, u64);
static void *gLateEv; static int gLateN, gLateMax = 3; static u32 gApps;
#define LATESTEP 27
static u32 apps(void) {                             /* EFI applications loaded now: one more than before = a system is starting */
    EFI_HANDLE *h = 0; UN n = 0; u32 c = 0;
    if (((LOCATEBUF)gST->BS->f[36])(2, &gLoadedImage, 0, &n, &h)) return 0;
    for (UN i = 0; i < n; i++) {
        LOADED_IMAGE *l = 0;
        if (!((HANDLE_PROTOCOL)gST->BS->f[16])(h[i], &gLoadedImage, (void **)&l) && l && l->CodeType == 1) c++;
    }
    if (h) ((EFI_STATUS (EFIAPI *)(void *))gST->BS->f[6])(h);
    return c;
}
static void disks_to(const char *fname, const char *pre); static void edid_to(const char *fname, const char *pre);
__attribute__((unused)) static void padlog(void) {      /* 1.6.3: what the picker's own trackpad driver (Ps2MouseDxe-8730G) left behind */
    EFI_GUID k = {0x08464531, 0x4C99, 0x4C4C, {0xA8, 0x87, 0x8D, 0x8B, 0xA4, 0xBB, 0xB0, 0x63}};
    u8 d[128]; UN n = sizeof(d); u32 at;
    if (((GETVAR)gST->RT->f[6])(L"Ps2MouseLog", &k, &at, &n, d) || n < 5) return;
    ps("Trackpad driver: "); ps(d[1] ? "gave up" : "pad started"); ps("; 8042 command byte "); hx(d[2], 2); ps(" after "); dec(d[3]);
    ps(" tries to switch the keyboard on. Commands to the pad (command > answer, status):"); nl();
    for (u32 i = 0; i < d[4] && 5 + 3 * i + 2 < n; i++) { ps(" "); hx(d[5 + 3 * i], 2); ps(" > "); hx(d[6 + 3 * i], 2); ps(", "); hx(d[7 + 3 * i], 2); ps(";"); }
    nl(); nl();
}
__attribute__((unused)) static void EFIAPI late(void *ev, void *ctx) {
    (void)ev; (void)ctx;
    char n[20] = "input-late-0.txt";
    if (gLateN >= gLateMax) return;
    if (apps() > gApps) { ((SETTIMER)gST->BS->f[8])(gLateEv, 0, 0); gLateN = gLateMax; return; }    /* boot.efi or a tool is running: stay out of its way */
    running(27);
    n[11] = (char)('1' + gLateN);
    gLateN++;
    len = 0;
    ps("LaptopDump " VER ": input snapshot "); dec((u32)gLateN); ps(" of "); dec((u32)gLateMax); ps(", "); dec((u32)((gWatch ? 15 : 25) * gLateN)); ps(gWatch ? " s after this driver" : " s after the dump"); nl(); nl();
    padlog(); input_to(n);
    if (gLateN >= gLateMax) {
        ((SETTIMER)gST->BS->f[8])(gLateEv, 0, 0);     /* TimerCancel */
        /* 1.5: started as a driver the tool ran before OpenCore connected disks and video; by now it has. No USB
           transfers from a timer callback (1.5.3): the picker run reads USB */
        disks_to("disks-late.txt", "late-"); edid_to("edid-late.txt", "late-");
    }
    norun();                                        /* before the removal: a power cut in that is no hang of step 27 */
    { FILEP *f = 0; if (gLateN == 1 && (gWatch || !REPLACES) && !gDir->Open(gDir, &f, L"input-late-1.txt", MODE_READ, 0)) { f->Close(f); oldself(1); } }   /* the older ones go once this one exists */
}

/* ---- CMOS, EC ---- */
static void cmos(void) {
    static u8 t[256];
    for (u32 i = 0; i < 128; i++) { t[i] = 0; if (i == 0x0C) continue; outb(0x70, (u8)i); t[i] = inb(0x71); }     /* 1.7: 0C is cleared by reading, left alone */
    fwrite_all("cmos.bin", t, 128);
    for (u32 i = 0; i < 256; i++) { outb(0x72, (u8)i); t[i] = inb(0x73); }
    for (int i = 0; i < 256; i += 128) if (eq(t + i, "AAPL", 4)) memset(t + i + 8, 0, 36);      /* 1.7: macOS boot signature and hibernation key, as in cmos_pch() */
    fwrite_all("cmos-ext.bin", t, 256);
    sum("CMOS: 00-7F (70/71) and extended 00-FF (72/73) read\r\n");
}
static u16 gEcD = 0x62, gEcC = 0x66;              /* 1.5: data / command port of the EC being read */
static u32 gEcSpin;                                 /* 1.6.3: 50 us waits spent on the EC */
#if defined(DUMP_DRIVER) && !defined(FULL_ONCE)
#define ECMAX 5                                     /* 1.7.2: seconds an EC may hold up a start; the picker's dump reads all of it */
#else
#define ECMAX 0
#endif
static int ec_wait(u8 mask, u8 want) {              /* status port 66: bit 0 OBF, bit 1 IBF; up to 100 ms */
    for (int i = 0; i < 2000; i++) { if ((inb(gEcC) & mask) == want) return 1; gStall(50); gEcSpin++; }
    return 0;
}
static int ec_read(u8 a, u8 *v) {
    if (!ec_wait(2, 0)) return 0;
    outb(gEcC, 0x80);
    if (!ec_wait(2, 0)) return 0;
    outb(gEcD, a);
    if (!ec_wait(1, 1)) return 0;
    *v = inb(gEcD);
    return 1;
}
/* 1.7.2: one pass over the 256 bytes. The Aspire 8730G's EC needs 0.4 s a byte, 102 s a pass. 1.6.3 counted the waits to find that out, but
   a wait of 50 us lasts much longer there, so both passes ran (204 s at every start): the clock decides now, the count only without one.
   Returns the bytes read, fewer than 256 if ECMAX ended it; *bad = 3: it stopped answering. */
static u32 gEcSecs;
static u32 ec_pass(u8 *t, int *bad) {
    u32 a = secs(), i; gEcSpin = 0; *bad = 0;
    for (i = 0; i < 256; i++) {
        gEcSecs = since(a); if (gEcSecs < gEcSpin / 20000) gEcSecs = gEcSpin / 20000;
        if (ECMAX && gEcSecs > ECMAX) break;
        if (!(i & 15)) saya(".");
        if (!ec_read((u8)i, &t[i])) { t[i] = 0xEE; if (++*bad >= 3) break; }
    }
    return i;
}
static void ec_cut(u32 n) { sum("stopped after "); sumdec(gEcSecs); sum(" s, this EC is slow and must not hold up the start: only its first "); sumdec(n); sum(" bytes are in the file. The dump from the picker reads all 256\r\n"); }
static int gDell;                                   /* 1.7: the firmware's SMBIOS maker is Dell (ld17u.inc) */
static void ec(void) {
    static u8 t[256];
    if (gDell) { sum("EC: a Dell: see the next step, not touched\r\n"); return; }       /* registers 2B / 2C are an event queue */
    if (!ec_declared()) { sum("EC: no PNP0C09 device on ports 62/66 in the ACPI tables, not touched\r\n"); return; }
    if (inb(0x66) == 0xFF) { sum("EC: status port 66 reads FF, not touched\r\n"); return; }
    for (int i = 0; i < 16 && (inb(0x66) & 1); i++) { (void)inb(0x62); gStall(50); }   /* bytes left in the output buffer */
    for (int pass = 0; pass < 2; pass++) {
        int bad; u32 n = ec_pass(t, &bad);
        if (bad < 3 && n < 256) {
            fwrite_all(pass ? "ec-2.bin" : "ec-1.bin", t, n); sum("EC: "); ec_cut(n);
            chip("Embedded controller on ports 0062/0066 (ACPI EC), start of its RAM in ec-1.bin\r\n");
            return;
        }
        if (bad >= 3) { sum("EC: three reads timed out, stopped (the file holds what was read; EE = no answer)\r\n"); }
        fwrite_all(pass ? "ec-2.bin" : "ec-1.bin", t, 256);
        if (bad >= 3) return;
        if (!pass && gEcSecs >= (ECMAX ? 2 : 10)) {
            sum("EC: RAM 00-FF read once (ec-1.bin): this EC is slow, the second read was left out\r\n");
            chip("Embedded controller on ports 0062/0066 (ACPI EC), RAM in ec-1.bin\r\n");
            return;
        }
        if (!pass) gStall(1000000);
    }
    sum("EC: RAM 00-FF read twice, one second apart (ec-1.bin, ec-2.bin)\r\n");
    chip("Embedded controller on ports 0062/0066 (ACPI EC), RAM in ec-1.bin / ec-2.bin\r\n");
}

/* ---- memory, variables, CPU ---- */
static void memmap(void) {
    static u8 m[48 * 1024];
    UN sz = sizeof(m), key = 0, ds = 0; u32 dv = 0;
    if (((GETMEMMAP)gST->BS->f[4])(&sz, m, &key, &ds, &dv) || ds < 40) { sum("Memory map: not available\r\n"); return; }
    ps("type start            pages            attributes\r\n");
    for (UN o = 0; o + ds <= sz; o += ds) {
        const u8 *d = m + o;
        hx(*(const u32 *)d, 2); ps("   "); hx64(*(const u64 *)(d + 8)); pc(' '); hx64(*(const u64 *)(d + 24)); pc(' '); hx64(*(const u64 *)(d + 32)); nl();
    }
    flush("memmap.txt");
}
/* 1.5.3: contents only of the BIOS setup storage and of the start-up settings; everything else (Wi-Fi, Find My Mac,
   hibernate and secure-boot keys, serials, passwords) is listed by name and size. */
static int varkeep(const u16 *n) {
    static const char *const k[] = {"BootOrder", "BootCurrent", "BootNext", "Timeout", "SecureBoot", "SetupMode", "ConIn", "ConOut",
                                    "boot-args", "csr-active-config", "opencore-version", "prev-lang:kbd", "SystemAudioVolume", 0};
    char a[64]; UN l = 0;
    while (n[l] && l < 63) { a[l] = n[l] < 0x7F ? (char)n[l] : '?'; l++; }
    a[l] = 0;
    if (n[l]) return 0;
    for (int i = 0; k[i]; i++) { UN m = 0; while (k[i][m]) m++; if (m == l && eq(a, k[i], l)) return 1; }
    static const char *const no[] = {"passw", "pwd", "secur", 0};            /* AMITSESetup, TSESetup, SecuritySetup: BIOS passwords */
    int setup = 0;
    for (UN i = 0; i < l; i++) {
        for (int j = 0; no[j]; j++) { UN m = 0; while (no[j][m] && i + m < l && (a[i + m] | 32) == no[j][m]) m++; if (!no[j][m]) return 0; }
        if (i + 3 <= l && (eq(a + i, "TSE", 3) || eq(a + i, "Tse", 3))) return 0;     /* not the tSe of DefaultSetup */
        if (i + 5 <= l && eq(a + i, "Setup", 5)) setup = 1;
    }
    return setup;
}
static void vars(void) {
    static u16 name[512]; static u8 data[4096];
    EFI_GUID g; UN n = 0; u32 count = 0, nbig = 0, nleft = 0;
    NEXTVAR next = (NEXTVAR)gST->RT->f[7]; GETVAR get = (GETVAR)gST->RT->f[6];
    memset(&g, 0, sizeof(g)); name[0] = 0;
    ps("UEFI variables (name, GUID, attributes, size; the contents only of BIOS setup and start-up settings). Started from OpenCore on a BIOS laptop these\r\n"
       "are OpenDuet's emulated store; on a UEFI laptop they are the firmware's (Setup is the BIOS setup storage).\r\n\r\n");
    for (;;) {
        n = sizeof(name);
        if (next(&n, name, &g)) break;
        if (++count > 2000 || len > BUFSZ - 16384) { ps("(stopped: too many)\r\n"); break; }
        UN n0 = len;
        for (int i = 0; name[i] && i < 200; i++) pc(name[i] >= 0x20 && name[i] < 0x7F ? (char)name[i] : '?');
        for (UN a = n0, r = 0; a <= len; a++) if (a < len && hexval((u8)buf[a]) >= 0) r++; else { if (r >= 12) memset(buf + a - r, 'X', r); r = 0; }      /* 1.7: UEFI network drivers name variables by the network address */
        ps("  {"); hx(g.a, 8); pc('-'); hx(g.b, 4); pc('-'); hx(g.c, 4); pc('-'); hx(g.d[0], 2); hx(g.d[1], 2); pc('-');
        for (int k = 2; k < 8; k++) hx(g.d[k], 2);
        pc('}');
        u32 at = 0; UN ds = sizeof(data);
        EFI_STATUS s = get(name, &g, &at, &ds, data);
        ps("  attributes "); hx(at, 8); ps("  size "); dec((u32)ds); nl();
        if (!varkeep(name)) { nleft++; ps("(contents left out)\r\n"); }
        else if (!s) { privblank(data, ds); hexrows(data, (u32)ds, 0); }
        else if (ds > sizeof(data) && ds <= sizeof(big) && !get(name, &g, &at, &ds, big)) {   /* 1.5: Setup and other big ones, whole */
            char fn[64] = "vars\\"; int o = 5;
            for (int i = 0; name[i] && o < 40; i++) { u16 c = name[i]; fn[o++] = (char)((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' ? c : '_'); }
            fn[o++] = '-'; hxto8(fn + o, g.a); o += 8; fn[o++] = '.'; fn[o++] = 'b'; fn[o++] = 'i'; fn[o++] = 'n'; fn[o] = 0;
            if (!nbig++) mkdir(L"vars");
            privblank(big, ds); fwrite_all(fn, big, ds);
            ps("(larger than 4096 bytes: whole in "); ps(fn); ps(")"); nl();
        } else ps("(larger than 1 MB or not readable)\r\n");
        nl();
    }
    memset(data, 0, sizeof(data));
    flush("uefi-vars.txt");
    sum("UEFI variables: "); sumhx(count, 4); sum(", "); sumhx(nbig, 3); sum(" over 4 KB written whole to vars\\, "); sumhx(nleft, 4); sum(" listed without their contents\r\n");
}
static void cpu(void) {
    u32 r[4], max, emax, f1[4], lo, hi;
    char v[13];
    cpuid(0, 0, r); max = r[0];
    *(u32 *)v = r[1]; *(u32 *)(v + 4) = r[3]; *(u32 *)(v + 8) = r[2]; v[12] = 0;
    cpuid(1, 0, f1);
    ps("CPUID (leaf subleaf: eax ebx ecx edx)\r\n");
    for (u32 l = 0; l <= max && l < 0x20; l++)
        for (u32 s = 0; s < (l == 4 || l == 0xB || l == 0xD ? 4u : 1u); s++) {
            cpuid(l, s, r); hx(l, 8); pc(' '); hx(s, 2); ps(": "); for (int k = 0; k < 4; k++) { hx(r[k], 8); pc(' '); } nl();
        }
    cpuid(0x80000000u, 0, r); emax = r[0];
    for (u32 l = 0x80000000u; l <= emax && l < 0x80000020u; l++) {
        cpuid(l, 0, r); hx(l, 8); ps(" 00: "); for (int k = 0; k < 4; k++) { hx(r[k], 8); pc(' '); } nl();
    }
    sum("CPU: "); sum(v); sum(" signature "); sumhx(f1[0], 8); sum("\r\n");
    flush("cpu.txt");
#if defined(DUMP_DRIVER) && !defined(FULL_ONCE)
    chip("Processor: "); chip(v); chip(", signature "); chiphx(f1[0], 8); chip("\r\n");
    sum("MSRs: left to LaptopDump in the picker\r\n");
    return;
#endif
    /* MSRs: Intel family 6 only, each behind the CPUID bit that says it exists (a missing MSR faults) */
    u32 fam = (f1[0] >> 8) & 15, model = ((f1[0] >> 4) & 15) | ((f1[0] >> 12) & 0xF0);
    if (!eq(v, "GenuineIntel", 12) || fam != 6 || model < 0x0E || !(f1[3] & (1u << 5))) { sum("MSRs: not an Intel family 6 processor (model 0E or later), skipped\r\n"); return; }
    static const struct { u32 msr; int reg; u32 bit; const char *name; } m[] = {
        {0x17, 3, 5, "IA32_PLATFORM_ID"}, {0x1B, 3, 9, "IA32_APIC_BASE"}, {0x8B, 3, 5, "IA32_BIOS_SIGN_ID"},
        {0x3A, 2, 5, "IA32_FEATURE_CONTROL"}, {0x198, 2, 7, "IA32_PERF_STATUS"}, {0x199, 2, 7, "IA32_PERF_CTL"},
        {0x19A, 3, 22, "IA32_CLOCK_MODULATION"}, {0x19C, 3, 22, "IA32_THERM_STATUS"}, {0x1A0, 2, 7, "IA32_MISC_ENABLE"},
    };
    ps("MSRs (msr: high low name)\r\n");
    for (u32 i = 0; i < sizeof(m) / sizeof(m[0]); i++) {
        if (!(f1[m[i].reg] & (1u << m[i].bit))) continue;
        rdmsr(m[i].msr, &lo, &hi);
        hx(m[i].msr, 4); ps(": "); hx(hi, 8); pc(' '); hx(lo, 8); pc(' '); ps(m[i].name); nl();
    }
    /* 1.5: the microcode revision (CPUID 1 puts it into 8Bh; 1.7: without the SDM's write of 0 before it), and the model-specific
       MSRs of the generations that have them (an MSR a processor lacks faults, so each list is per model) */
    cpuid(1, 0, r); rdmsr(0x8B, &lo, &hi);
    ps("008b: "); hx(hi, 8); pc(' '); hx(lo, 8); ps(" IA32_BIOS_SIGN_ID after CPUID 1: microcode revision "); hx(hi, 8); nl();
    sum("CPU: microcode revision "); sumhx(hi, 8); sum("\r\n");
    chip("Processor: "); chip(v); chip(", signature "); chiphx(f1[0], 8); chip(", microcode "); chiphx(hi, 8); chip("\r\n");
    static const u8 core2[] = {0x0F, 0x16, 0x17, 0x1D, 0};
    static const u8 big6[] = {0x1A, 0x1E, 0x1F, 0x2E, 0x25, 0x2C, 0x2F, 0x2A, 0x2D, 0x3A, 0x3E, 0x3C, 0x3F, 0x45, 0x46, 0x47,
                              0x3D, 0x4F, 0x56, 0x4E, 0x5E, 0x55, 0x8E, 0x9E, 0xA5, 0xA6, 0x66, 0x6A, 0x6C, 0x7D, 0x7E, 0x8C,
                              0x8D, 0x8F, 0x97, 0x9A, 0xA7, 0xAA, 0xAC, 0xB7, 0xBA, 0xBF, 0};
    static const struct { u32 msr; const char *name; } mc2[] = {
        {0x2A, "MSR_EBL_CR_POWERON"}, {0xCD, "MSR_FSB_FREQ"}, {0xE2, "MSR_PMG_CST_CONFIG_CONTROL"}, {0xE4, "MSR_PMG_IO_CAPTURE_BASE"}, {0, 0}},
      mnh[] = {{0xCE, "MSR_PLATFORM_INFO"}, {0xE2, "MSR_PKG_CST_CONFIG_CONTROL"}, {0xE4, "MSR_PMG_IO_CAPTURE_BASE"},
               {0x1A2, "MSR_TEMPERATURE_TARGET"}, {0x1AD, "MSR_TURBO_RATIO_LIMIT"}, {0x1FC, "MSR_POWER_CTL"}, {0, 0}},
      msb[] = {{0x601, "MSR_VR_CURRENT_CONFIG"}, {0x606, "MSR_RAPL_POWER_UNIT"}, {0x610, "MSR_PKG_POWER_LIMIT"},
               {0x614, "MSR_PKG_POWER_INFO"}, {0x638, "MSR_PP0_POWER_LIMIT"}, {0, 0}};
    int isc2 = 0, isbig = 0, issnb = 0;
    for (int i = 0; core2[i]; i++) if (model == core2[i]) isc2 = 1;
    for (int i = 0; big6[i]; i++) if (model == big6[i]) { isbig = 1; issnb = i >= 7; }
    for (int pass = 0; pass < 3; pass++) {
        const struct { u32 msr; const char *name; } *t = 0;
        if (pass == 0 && isc2) t = (const void *)mc2;
        if (pass == 1 && isbig) t = (const void *)mnh;
        if (pass == 2 && issnb) t = (const void *)msb;
        for (int i = 0; t && t[i].msr; i++) { rdmsr(t[i].msr, &lo, &hi); hx(t[i].msr, 4); ps(": "); hx(hi, 8); pc(' '); hx(lo, 8); pc(' '); ps(t[i].name); nl(); }
    }
    flush("msr.txt");
    sum("MSRs: see msr.txt\r\n");
}

#include "ld16a.inc"
#include "ld17r.inc"                                /* 1.7: a new dump replaces the older ones */
#include "ld15.inc"                                 /* 1.5: the new readers */
#include "ld16.inc"                                 /* 1.6: whole memory chips */
#include "ld17u.inc"                                /* 1.7: private strings, UEFI tables, setup forms, CMOS of the 100 series */
#include "ld17p.inc"                                /* 1.7: the 100 series chipset: power management, GPIO, sideband */
#include "ld17c.inc"                                /* 1.7: Skylake processor, host bridge and memory timings, SMBus */
#include "ld17s.inc"                                /* 1.7: NVMe, Intel Wi-Fi registers */
#include "ld17i.inc"                                /* 1.7: Gen9 graphics and the panel */

static void two(char *o, u32 v) { o[0] = (char)('0' + v / 10 % 10); o[1] = (char)('0' + v % 10); }

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, SYSTEM_TABLE *st)
{
    LOADED_IMAGE *li = 0; SFS *fs = 0; FILEP *root = 0, *top = 0;
    HANDLE_PROTOCOL hproto = (HANDLE_PROTOCOL)st->BS->f[16];
    KEY k; EFI_TIME tm;
    char *dn = gDn;
    u16 wdn[20];
    int autorun;
    gST = st; gImage = image; con = st->ConOut; gStall = (STALL)st->BS->f[28];
    /* 1.2: also runs as an entry of UEFI > Drivers (OpenCore then starts it by itself at every start: no keyboard
       needed). Loaded that way the image has no device of its own: the volume is OpenCore's (the parent image's). */
    /* 1.4 (owner): from the picker OpenCore may load the tool from a
       buffer, so the image has no device handle either; that made 1.2 / 1.3 take the picker start for the driver start,
       skip every message and key wait and (with no TextMode) show nothing. The build says which it is now:
       LaptopDump.efi (application: picker, BOOTX64) never autoruns, LaptopDumpDrv.efi (driver: UEFI > Drivers) always. */
    if (hproto(image, &gLoadedImage, (void **)&li)) li = 0;
#ifdef DUMP_DRIVER
    autorun = 1;
#else
    autorun = 0;
#endif
    ((WATCHDOG)st->BS->f[29])(0, 0, 0, 0);
    say(L"\r\nLaptopDump " VER " - reads every chip and firmware of this laptop it can find (BIOS, ACPI, SMBIOS, PCI, ECs, flash, video BIOS,\r\n"
        L"codecs, USB, disks, touchpad, keyboard, TPM, memory) and writes them as files"
        L" to \\LAPTOP-DUMP on this EFI partition. Nothing else is changed.\r\n"
        L"A dump is private: it holds serial numbers and can hold keys and BIOS passwords. Give it only to people you trust.\r\n");
#ifdef DUMP_DRIVER
    say(L"If this stops for more than a few minutes, hold the power button: that step is skipped next time.\r\n");
#else
    say(L"At step 20 it asks you to touch the media and special keys (an Acer or an XPS 15 9550: one by one, by name). Esc within 3 seconds cancels.\r\n"
        L"It takes a few minutes. If the screen does not change for 5 minutes, hold the power button until the laptop is off and start the\r\n"
        L"dump again: it leaves that step out.\r\n");
    if (xps9550()) say(L"To have Thunderbolt and the USB-C port read too, plug a USB-C device in before you switch the laptop on.\r\n");
#endif
    for (int i = 0; i < 30 && !autorun; i++) {
        if (st->ConIn && !st->ConIn->ReadKeyStroke(st->ConIn, &k) && k.Scan == 0x17) { say(L"Cancelled.\r\n"); return 0; }
        gStall(100000);
    }
    /* the volume: this image's, else its parent's (OpenCore's), else the first file system that holds OpenCore */
    if (!li || !li->DeviceHandle || getfs(li->DeviceHandle, &fs) || !fs) {
        LOADED_IMAGE *pl = 0;
        fs = 0;
        if (li && li->Parent && !hproto(li->Parent, &gLoadedImage, (void **)&pl) && pl && pl->DeviceHandle &&
            !getfs(pl->DeviceHandle, &fs) && fs) { }
        else {
            UN n = 0; EFI_HANDLE *h = 0; fs = 0;
            if (!((LOCATEBUF)st->BS->f[36])(2, &gSimpleFs, 0, &n, &h))
                for (UN i = 0; i < n && !fs; i++) {
                    SFS *c = 0; FILEP *r = 0, *t = 0;
                    if (getfs(h[i], &c) || !c || c->OpenVolume(c, &r)) continue;
                    if (!r->Open(r, &t, L"\\EFI\\OC\\OpenCore.efi", 1, 0)) { t->Close(t); fs = c; }
                    r->Close(r);
                }
            if (h) ((EFI_STATUS (EFIAPI *)(void *))st->BS->f[6])(h);
        }
    }
    if (!fs || fs->OpenVolume(fs, &root)) {
        say(L"The volume this tool was started from cannot be opened: nothing was read or written.\r\n");
        gStall(5000000);
        return 1;
    }
    memset(&tm, 0, sizeof(tm));
    if (!((GETTIME)st->RT->f[0])(&tm, 0) && tm.Year >= 2000 && tm.Year < 2100) {
        two(dn, tm.Year / 100); two(dn + 2, tm.Year % 100); two(dn + 4, tm.Month); two(dn + 6, tm.Day);
        two(dn + 9, tm.Hour); two(dn + 11, tm.Minute); two(dn + 13, tm.Second);
    }
    if (dn[0] == '0') {                              /* no clock: the first free number, so the 8-dump limit counts it */
        for (u32 i = 1; i < 1000; i++) {
            FILEP *d = 0, *x = 0; two(dn + 11, i / 100); two(dn + 13, i);
            for (int j = 0; j < 16; j++) wdn[j] = (u8)dn[j];
            if (root->Open(root, &d, L"LAPTOP-DUMP", MODE_READ, 0)) break;
            int used = !d->Open(d, &x, wdn, MODE_READ, 0);
            if (used) x->Close(x);
            d->Close(d);
            if (!used) break;
        }
    }
    for (int i = 0; i < 16; i++) wdn[i] = (u8)dn[i];
    for (int i = 0; dn[0] != '0' && i < 10000; i++) {    /* 1.7: a clock that starts again at every start gives a name twice: the next free one */
        u16 w[32] = L"LAPTOP-DUMP\\"; FILEP *x = 0;
        for (int j = 0; j < 16; j++) w[12 + j] = wdn[j];
        if (root->Open(root, &x, w, MODE_READ, 0)) break;
        x->Close(x);
        for (int j = 14; j > 8 && ++dn[j] > '9'; j--) dn[j] = '0';
        for (int j = 0; j < 16; j++) wdn[j] = (u8)dn[j];
    }
    privcollect();                                  /* 1.7: before the first file: the serial numbers and addresses to blank */
    if (!root->Open(root, &gTop, L"LAPTOP-DUMP", MODE_RW, 0)) {
#ifdef FULL_ONCE    /* a step that stops the machine is skipped at the next start; once a run has finished, later starts only take the input snapshots */
#ifdef XPS_ONCE     /* xps-1224t: the switch in Install XPS EFI: one whole dump, then nothing at all, not even snapshots */
        if (fulldone()) { gTop->Close(gTop); gTop = 0; root->Close(root); return 0; }
#endif
        if (fulldone()) { gWatch = 1; gLateMax = 6; }
#endif
        int ok = rmresume(); if (ok && !gWatch) oldspace();
        gTop->Close(gTop); gTop = 0;
        if (!ok) {
            say(L"\r\nThe power went off while an older dump was being removed, and its last file can't be removed or written down as one\r\n"
                L"to leave alone. No dump was made. Let macOS First Aid (Disk Utility) repair this partition first.\r\n");
            gStall(autorun ? 2000000 : 8000000); root->Close(root); return 1;
        }
    }
    gTop = 0;
    if (autorun && !roomfor(root)) {
        say(L"LaptopDump: 8 dumps are kept in \\LAPTOP-DUMP already, or less than 24 MB is free. No new dump was made.\r\n"
            L"Move the old ones off this volume to start again.\r\n");
        gStall(2000000);
        return 1;
    }
    if (!fitsk(root, 0, 8u << 20, 1)) {              /* 1.7 */
        say(L"\r\nThis EFI partition has less than 8 MB free, so nothing was read or written.\r\n"
            L"Delete old folders in \\LAPTOP-DUMP, or start the dump from a USB stick.\r\n"
            L"If there is room, its stored free-space count is wrong: check the partition for errors.\r\n");
        gStall(8000000); return 1;
    }
    if (root->Open(root, &top, L"LAPTOP-DUMP", MODE_CREATE, ATTR_DIR) || top->Open(top, &gDir, wdn, MODE_CREATE, ATTR_DIR)) {
        say(L"\\LAPTOP-DUMP cannot be created on this volume (write-protected or full?): nothing was read.\r\n");
        gStall(5000000);
        return 1;
    }
    { FILEP *a = 0; if (!gDir->Open(gDir, &a, L"acpi", MODE_CREATE, ATTR_DIR)) a->Close(a); }
    gTop = top; oldlist(); skipload();
    if (!there(L"00-removing.txt")) { rmsay("Nothing is being removed.\r\n", 27); rmdone(); }     /* 1.7.1: while there is room: nothing is removed without it, not even a file cut off on a full volume */
    if (gWatch) {                                    /* 1.6.4: only step 4 (PCI list) and the late snapshots (27); this build's earlier snapshot folders go */
        ps("Only the input snapshots: the full dump is in the older folder.\r\n"); flush("snapshots-only.txt");
        oldself(0);
        gSkip |= ~(1ULL | BIT(4) | BIT(LATESTEP));
    }
    sum("LaptopDump " VER ", "); sum(sizeof(UN) == 8 ? "X64" : "IA32"); sum(autorun ? ", started by itself as a driver" : ", started from the picker"); sum(", folder LAPTOP-DUMP\\"); sum(dn); sum("\r\nPrivate: a dump holds serial numbers and can hold keys and BIOS passwords (CMOS, flash). Give it only to people you trust.\r\nFirmware vendor: ");
    for (int i = 0; st->Vendor && st->Vendor[i] && i < 60; i++) { char c[2] = {(char)st->Vendor[i], 0}; sum(c); }
    sum(", revision "); sumhx(st->FwRev, 8); sum("\r\n");
    leftsum(); if (gNOld && (gWatch || !REPLACES)) (void)cantrm();      /* the picker's version looks when it is done */
    if (gFree) {                                     /* 1.7 */
        u32 mb = (u32)(gFree >> 20); sum("Free on this partition before the dump: "); sumdec(mb); sum(" MB\r\n");
        if (mb < 48 && !autorun) say(L"\r\nThis EFI partition is nearly full. The whole-chip copies are left out if they don't fit; everything else is written.\r\n"
                                     L"For a complete dump delete old folders in \\LAPTOP-DUMP first, or start it from a USB stick.\r\n");
    }
    if (gNOld && !gWatch && REPLACES) say(L"\r\nThis laptop's older dumps here are removed once this one is complete.\r\n");
    if ((gSkip & PICKSTEPS) && !autorun) {
        say(L"\r\nSome steps stopped this machine on an earlier run and are skipped. Press R within 3 seconds to try them again.\r\n");
        for (int i = 0; i < 30; i++) {
            if (st->ConIn && !st->ConIn->ReadKeyStroke(st->ConIn, &k) && (k.Uni | 32) == 'r') {
                gSkip &= BIT(27); gRetry = 1;       /* 1.5.5: the file is changed after the last step, so a new hang keeps the old records */
                sum("The skipped steps are tried again (R pressed)\r\n"); say(L"Trying them again.\r\n");
                break;
            }
            gStall(100000);
        }
    }
    if (gSkip && !gWatch) {
        sum("Skipped steps (each stopped the machine on an earlier run; delete \\LAPTOP-DUMP\\00-skip.txt to try them again):");
        say(L"\r\nSteps that stopped the machine before are skipped:");
        for (u32 i = 1; i < NSTEP; i++) if (gSkip >> i & 1) { char t[4] = {' ', (char)('0' + i / 10), (char)('0' + i % 10), 0}; if (i < 10) { t[1] = t[2]; t[2] = 0; } sum(t); saya(t); }
        sum("\r\n");
    }

    chip("LaptopDump " VER " chip list: one line per chip or piece of firmware found (details in the other files)\r\n\r\n");
    /* 1.5: chips.txt and summary.txt go out after every step that could stop the machine on unusual hardware */
#define SAVE() do { fwrite_all("summary.txt", gSum, gSumLen); fwrite_all("chips.txt", gChip, gChipLen); } while (0)
    /* a run that stops early is known as this laptop's too, also one that skips step 4 */
    { u32 h = cfg(0, 0, 0, 0), v = cfg(0, 0, 0, 0x2C); sum("This laptop: host bridge "); sumhx(h & 0xFFFF, 4); sum(":"); sumhx(h >> 16, 4); sum(" subsystem "); sumhx(v & 0xFFFF, 4); sum(":"); sumhx(v >> 16, 4); sum("\r\n"); }
    sum("Laptop id "); if (gMe) sumhx(gMe, 4); else sum("none"); sum("\r\n");     /* "none" can't be told from another one of the same model: it stays */
    SAVE();
    if (step("1/43 ACPI tables"))                 { acpi(); nvsdump(); }
    if (step("2/43 WMI blocks and MOF"))          { wmi(); }
    if (step("3/43 SMBIOS"))                      { smbios(); }
    if (step("4/43 PCI configuration"))           { pci(); pci_chips(); }
    if (step("5/43 PCIe extended configuration")) { pciext(); }
    if (step("6/43 Intel chipset blocks"))        { if (pch100()) sum("Chipset blocks: a 100 series, its registers are in pmc.txt and gpio.txt\r\n"); else ich(); }
    if (step("7/43 Host bridge, LPC, ME"))        { chipset(); }
    if (step("8/43 CMOS"))                        { if (pch100()) cmos_pch(); else cmos(); }
    if (step("9/43 Memory map"))                  { memmap(); }
    if (step("10/43 UEFI variables"))             { vars(); }
    SAVE();
    if (step("11/43 Embedded controller"))        { ec(); }
    if (step("12/43 Other embedded controllers")) { ecs_more(); }
    SAVE();
    if (step("13/43 BIOS memory below 1 MB")) {
        /* 1.5.3: never the BIOS's keyboard buffer (419 - 43D): typed passwords can still be in it */
        for (u32 i = 0; i < 0x100; i++) big[i] = i >= 0x19 && i <= 0x3D ? 0 : *(volatile const u8 *)(UN)(0x400 + i);
        u32 eb = (u32)(*(const u16 *)(UN)0x40E) << 4; int m = fwrite_all("mem-bda.bin", big, 0x100);
        if (eb >= 0x80000 && eb < 0xA0000 && fwrite_all("mem-ebda.bin", (const void *)(UN)eb, 0xA0000 - eb)) m |= 2;
        memcpy(big, (const void *)(UN)0xC0000, 0x40000); privblank(big, 0x40000); if (fwrite_all("mem-c0000.bin", big, 0x40000)) m |= 4;      /* 1.7: serial numbers blanked */
        sum("Memory written:"); if (m & 1) sum(" 400-4FF (keyboard buffer blanked)"); if (m & 2) sum(" EBDA"); if (m & 4) sum(" C0000-FFFFF");
        sum(m ? "\r\n" : " nothing\r\n");
    }
    if (step("14/43 Option ROMs and network VPD")) { roms(); }
    if (step("15/43 Graphics OpRegion, VBT, EDID")) { opregion(); edid_to("edid.txt", ""); }
    if (step("16/43 USB devices"))                { usb_to("usb.txt"); }
    if (step("17/43 Disks"))                      { disks_to("disks.txt", ""); }
    SAVE();
    if (step("18/43 CPUID and MSRs"))             { cpu(); }
    SAVE();
    if (step("19/43 Input devices"))              { input(); }
    if (step("20/43 Keyboard, touchpad, special keys")) { ps2(); ps2mux(!autorun); }
    SAVE();
    if (step("21/43 HD audio codecs"))            { audio(); }
    SAVE();
    if (step("22/43 TPM"))                        { tpm(); }
    if (step("23/43 SMBus and memory SPD"))       { if (skl_host()) smbus17(); else smbus(); }
    SAVE();
    if (step("24/43 Super I/O chips"))            { superio(); }
    SAVE();
    if (step("25/43 SPI flash chip (takes a while)")) { spiflash(); }
    SAVE();
    if (step("26/43 BIOS chip, read twice (takes a while)")) { bioschip(); }
    SAVE();
    if (step("28/43 Graphics card's memory chips"))  { gpuchip(); }           /* 27 = the late snapshots of the driver */
    SAVE();
    if (step("29/43 Ethernet chip's memory"))        { ethchip(); }
    SAVE();
    if (step("30/43 Wi-Fi card's memory"))           { wifichip(); }
    SAVE();
    /* 1.7: 2015 and later laptops; each looks for its hardware first. The ones that ask a chip something come last */
    if (step("31/43 UEFI tables, images, protocols, video modes")) { cfgtabs(); images(); census(); bootopts(); gop(); }
    SAVE();
    if (step("32/43 Memory timings, power limits, VT-d")) { host17(); }
    SAVE();
    if (step("33/43 Processor registers"))           { cpu17(); }
    SAVE();
    if (step("34/43 USB 3 controllers and ports"))   { xhci(); }
    SAVE();
    if (step("35/43 NVMe drives"))                   { nvme(); }
    SAVE();
    if (step("36/43 BIOS setup forms"))              { hiiforms(); }
    SAVE();
    if (step("37/43 ACPI tables before OpenCore"))   { acpi_orig(); }
    SAVE();
    if (step("38/43 Power management controller"))   { pmc(); }
    SAVE();
    if (step("39/43 Graphics registers"))            { igpu(); }
    SAVE();
    if (step("40/43 Panel's own registers"))         { panelaux(); }
    SAVE();
    if (step("41/43 PCIe card reader"))              { cardreader(); }
    SAVE();
    if (step("42/43 Thunderbolt"))                   { tbridge(); }
    SAVE();
    if (step("43/43 GPIO pads"))                     { gpio(); }
    if (!NOTAUTO) notread();
    norun();
    if (gRetry) skipsave(gSkip);
    ((WATCHDOG)st->BS->f[29])(0, 0, 0, 0);
#if REPLACES
    SAVE();
    if (!gWatch) {   /* 1.5.4: marks the dump that holds every step, for the log collectors: automatic dumps leave steps out.
           1.5.5: a dump with a missing or cut file gets partial-dump.txt; an empty full-dump.txt does not count */
        ps(gLost ? "Run of LaptopDump " VER ", but a file is missing or cut short: see summary.txt. Steps skipped because they stopped the machine before:"
                 : "Complete run of LaptopDump " VER ". Steps skipped because they stopped the machine before:");
        for (u32 i = 1; i < NSTEP; i++) if (i != 27 && (gSkip >> i & 1)) { pc(' '); dec(i); }
        if (!(gSkip & PICKSTEPS)) ps(" none");
        nl();
        if (gLost) { flush("partial-dump.txt"); sum("Not every file could be written: this dump is not complete\r\n"); if (gNOld) (void)cantrm(); }
        else if (!flush("full-dump.txt")) newdrop("full-dump.txt");
        else {
            replaceold(gHeard);
        }
#ifdef FULL_ONCE
        char t[200] = "laptop "; u32 n = 7; idtag(t + n); while (t[n]) n++;     /* 1.7.1: one line for each laptop */
        for (const char *q = gLost ? ": the automatic dump has run, but a file is missing or cut short (partial-dump.txt). Delete this file to make another one at the next start.\r\n"
                                   : ": a complete automatic dump is on this volume. Delete this file to make another one at the next start.\r\n"; *q; q++) t[n++] = *q;
        t[n] = 0; topput(L"00-full-done.txt", t, 1);
#endif
    }
#else
    oldself(0);                                     /* the plain driver: its own older dumps, so they don't pile up at every start */
#endif
    SAVE();
    step("Done");
#if defined(DUMP_DRIVER) && !defined(XPS_ONCE)
    gApps = apps();
    if (autorun && !(gSkip >> LATESTEP & 1) && !((CREATEEVENT)st->BS->f[7])(0x80000200u, 8, late, 0, &gLateEv)     /* EVT_TIMER | EVT_NOTIFY_SIGNAL */
        && !((SETTIMER)st->BS->f[8])(gLateEv, 1, gWatch ? 150000000ULL : 250000000ULL)) {                      /* TimerPeriodic, 25 s; 1.6.4: 15 s */
        step(gWatch ? "Input snapshots armed: input-late-1..6.txt, 15 s apart, disks-late.txt and edid-late.txt with the last" :
             "Input snapshots armed: input-late-1..3.txt at +25 / +50 / +75 s, disks-late.txt and edid-late.txt with the third; "
             "they stop without a file as soon as a system or a tool is started");
        root->Close(root);                                     /* gDir and gTop stay open for the snapshots */
        return 0;
    }
#endif
    gDir->Close(gDir); top->Close(top); root->Close(root);
    say(L"\r\n\r\nDone: the files are in \\LAPTOP-DUMP\\");
    saya(dn);
    say(L" on this EFI partition.\r\n");
    if (gLost) say(L"NOT COMPLETE: a file is missing or cut short, summary.txt says which. Most often this partition is too full.\r\n");
    if (gSkip & PICKSTEPS & ~NOTAUTO) say(L"NOT COMPLETE: steps were left out, see above. To try them again start the dump again and press R when it asks.\r\n");
    say(L"Press a key to go back to the picker (or wait 20 seconds).\r\n");
    for (int i = 0; i < 64 && !autorun && st->ConIn && !st->ConIn->ReadKeyStroke(st->ConIn, &k); i++) { }      /* keys pressed during the steps */
    for (int i = 0; i < 200 && !autorun; i++) {
        if (st->ConIn && !st->ConIn->ReadKeyStroke(st->ConIn, &k)) break;
        gStall(100000);
    }
    return 0;
}
