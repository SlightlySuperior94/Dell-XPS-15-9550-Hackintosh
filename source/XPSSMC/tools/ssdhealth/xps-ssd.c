/*
 * xps-ssd - reads the health log of the NVMe SSDs. Prints it for Collect Logs; "--short disk0" prints one line on that disk for the pane.
 *
 * ssdhealth1 (owner, 23 Dec 2026). macOS itself only says
 * "Verified". The numbers behind it (wear, spare blocks, media errors, stops without a shut-down) come from the NVMe SMART log.
 *
 * READ ONLY: one "Get Log Page" (log 02h) through Apple's NVMeSMARTLib.plugin, the interface diskutil and smartmontools use
 * (smartmontools os_darwin.h). Apple's driver has no root check on it. It never writes to the drive and never prints the serial number.
 * Leaves by itself after 20 s, or when the driver gives up on a drive that doesn't answer (25 to 35 s). No Apple headers, like the other XPSSMC sources, so it also compiles in the cloud.
 * Build with -DSSD_TEST on any system: reads a saved 512 byte log from a file instead (tests).
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned long size_t_;
extern int printf(const char *, ...);
extern int snprintf(char *, size_t_, const char *, ...);
extern int strcmp(const char *, const char *);

/* ---- the 512 byte log (NVM Express base specification, SMART / Health Information) ---- */
static u64 le(const u8 *p, int n) { u64 v = 0; while (n--) v = v << 8 | p[n]; return v; }
static u64 cnt(const u8 *p) { return le(p + 8, 8) ? ~0ULL : le(p, 8); }        /* 128 bit counters */
static int degC(u64 kelvin) { return (int)kelvin - 273; }

static int empty(const u8 *b) { for (int i = 0; i < 512; i++) if (b[i]) return 0; return 1; }

/* one line, worst first; the pane's column holds about 28 characters (172 pt), so the important word comes first. The drive's own warning bits: 0 spare low, 1 temperature, 2 reliability, 3 read only, 4 backup power, 5 PMR */
static void verdict(const u8 *b, char *o, size_t_ n) {
	int warn = b[0], spare = b[3], limit = b[4], used = b[5];
	u64 bad = cnt(b + 160);
	if (warn & 8) snprintf(o, n, "Back up: drive is read only");
	else if (warn & 4) snprintf(o, n, "Back up: drive reports errors");
	else if ((warn & 1) || (limit && spare < limit)) snprintf(o, n, "Back up: few spare blocks (%d %%)", spare);
	else if (bad) snprintf(o, n, "Back up: %llu data error%s", bad, bad == 1 ? "" : "s");
	else if (warn & 2) snprintf(o, n, "Too hot or too cold now");
	else if (warn) snprintf(o, n, "Back up: drive warning 0x%02x", warn);
	else if (used >= 100) snprintf(o, n, "No errors, but %d %% worn", used);
	else snprintf(o, n, "Good, %d %% worn", used);
}

static void terabytes(const char *what, u64 units) {           /* one unit = 1000 blocks of 512 bytes */
	if (units == ~0ULL) { printf("%s: more than this program can count\n", what); return; }
	u64 gb = units / 1953 + (units % 1953 >= 977);             /* 512000 bytes; 1 GB = 1953.125 units */
	printf("%s: %llu.%02llu TB\n", what, gb / 1000, gb % 1000 / 10);
}

static void report(const u8 *b) {
	char v[128];
	verdict(b, v, sizeof(v));
	printf("result: %s\n", v);
	printf("warning bits: 0x%02x (0 = none)\n", b[0]);
	printf("life used: %d %% (can pass 100)\n", b[5]);
	printf("spare blocks: %d %% left, warning below %d %%\n", b[3], b[4]);
	if (le(b + 1, 2)) printf("temperature now: %d C", degC(le(b + 1, 2))); else printf("temperature now: not reported");
	for (int i = 0; i < 8; i++) if (le(b + 200 + 2 * i, 2)) printf(", sensor %d: %d C", i + 1, degC(le(b + 200 + 2 * i, 2)));
	printf("\n");
	terabytes("written", cnt(b + 48));
	terabytes("read", cnt(b + 32));
	printf("starts: %llu, hours on: %llu\n", cnt(b + 112), cnt(b + 128));
	printf("power lost without a shut-down: %llu times\n", cnt(b + 144));
	printf("data errors the drive could not correct: %llu\n", cnt(b + 160));
	printf("entries in the drive's error list: %llu (a command it doesn't know also counts)\n", cnt(b + 176));
	printf("minutes above the warm limit: %llu, above the critical limit: %llu\n", le(b + 192, 4), le(b + 196, 4));
	printf("slowed down for heat: %llu times lightly (%llu s), %llu times heavily (%llu s)\n",
		le(b + 216, 4), le(b + 224, 4), le(b + 220, 4), le(b + 228, 4));
}

#ifdef SSD_TEST
extern int open(const char *, int, ...);
extern long read(int, void *, size_t_);
int main(int argc, char **argv) {
	u8 b[512]; char v[128];
	if (argc < 2 || read(open(argv[1], 0), b, 512) != 512) return 2;
	if (empty(b)) { printf("The drive gave an empty log\n"); return 1; }
	if (argc > 2) { verdict(b, v, sizeof(v)); printf("%s\n", v); } else report(b);
	return 0;
}
#else
typedef const void *CFTypeRef;
typedef const struct __CFString *CFStringRef;
typedef const struct __CFDictionary *CFDictionaryRef;
typedef const struct __CFUUID *CFUUIDRef;
typedef const struct __CFAllocator *CFAllocatorRef;
typedef struct { u8 b[16]; } CFUUIDBytes;
typedef u32 io_object_t;
typedef int IOReturn;
extern CFUUIDRef CFUUIDGetConstantUUIDWithBytes(CFAllocatorRef, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8);
extern CFUUIDBytes CFUUIDGetUUIDBytes(CFUUIDRef);
extern CFStringRef CFStringCreateWithCString(CFAllocatorRef, const char *, u32);
extern unsigned char CFStringGetCString(CFStringRef, char *, long, u32);
extern const void *CFDictionaryGetValue(CFDictionaryRef, const void *);
extern unsigned long CFGetTypeID(CFTypeRef);
extern unsigned long CFDictionaryGetTypeID(void);
extern unsigned long CFStringGetTypeID(void);
extern void CFRelease(CFTypeRef);
extern CFDictionaryRef IOServiceMatching(const char *);
extern IOReturn IOServiceGetMatchingServices(u32, CFDictionaryRef, u32 *);
extern io_object_t IOIteratorNext(u32);
extern int IOObjectRelease(io_object_t);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_object_t, CFStringRef, CFAllocatorRef, u32);
extern u32 alarm(u32);
extern int fflush(void *);
extern CFTypeRef IORegistryEntrySearchCFProperty(io_object_t, const char *, CFStringRef, CFAllocatorRef, u32);

typedef struct { void *isa; int (*QueryInterface)(void *, CFUUIDBytes, void **); u32 (*AddRef)(void *); u32 (*Release)(void *); } Unknown;
typedef struct { Unknown u; unsigned short version, revision; IOReturn (*SMARTReadData)(void *, void *); } NVMeSMART;
extern IOReturn IOCreatePlugInInterfaceForService(io_object_t, CFUUIDRef, CFUUIDRef, Unknown ***, int *);
extern IOReturn IODestroyPlugInInterface(Unknown **);

#define UTF8 0x08000100u
static void str(CFDictionaryRef d, const char *key, char *o, long n) {
	CFStringRef k = CFStringCreateWithCString(0, key, UTF8);
	CFTypeRef v = d && k ? CFDictionaryGetValue(d, k) : 0;
	if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString((CFStringRef)v, o, n, UTF8)) snprintf(o, (size_t_)n, "?");
	if (k) CFRelease(k);
}

static IOReturn readLog(io_object_t dev, u8 *b) {
	CFUUIDRef client = CFUUIDGetConstantUUIDWithBytes(0, 0xAA, 0x0F, 0xA6, 0xF9, 0xC2, 0xD6, 0x45, 0x7F, 0xB1, 0x0B, 0x59, 0xA1, 0x32, 0x53, 0x29, 0x2F);
	CFUUIDRef plug = CFUUIDGetConstantUUIDWithBytes(0, 0xC2, 0x44, 0xE8, 0x58, 0x10, 0x9C, 0x11, 0xD4, 0x91, 0xD4, 0x00, 0x50, 0xE4, 0xC6, 0x42, 0x6F);
	CFUUIDRef smart = CFUUIDGetConstantUUIDWithBytes(0, 0xCC, 0xD1, 0xDB, 0x19, 0xFD, 0x9A, 0x4D, 0xAF, 0xBF, 0x95, 0x12, 0x45, 0x4B, 0x23, 0x0A, 0xB6);
	Unknown **p = 0;
	NVMeSMART **s = 0;
	int score = 0;
	IOReturn r = IOCreatePlugInInterfaceForService(dev, client, plug, &p, &score);
	if (r || !p) return r ? r : -1;
	if (!(*p)->QueryInterface(p, CFUUIDGetUUIDBytes(smart), (void **)&s) && s) {
		r = (*s)->SMARTReadData(s, b);
		(*s)->u.Release(s);
	} else r = -2;
	IODestroyPlugInInterface(p);
	return r;
}

int main(int argc, char **argv) {
	static u8 page[4096];                          /* the log is 512 bytes, but the driver maps 4096: never smaller */
	int brief = argc > 1 && !strcmp(argv[1], "--short"), found = 0, ok = 0;
	u32 it = 0;
	io_object_t dev;
	if (argc > 1 && !strcmp(argv[1], "--version")) { printf("xps-ssd 1.0\n"); return 0; }
	alarm(20);
	if (IOServiceGetMatchingServices(0, IOServiceMatching("IONVMeBlockStorageDevice"), &it)) it = 0;
	while (it && (dev = IOIteratorNext(it))) {
		char name[96], fw[32], v[128];
		if (brief && argc > 2) {                   /* only the asked disk */
			CFStringRef bk = CFStringCreateWithCString(0, "BSD Name", UTF8);
			CFTypeRef bn = bk ? IORegistryEntrySearchCFProperty(dev, "IOService", bk, 0, 1) : 0;   /* 1: look below it */
			int same = bn && CFGetTypeID(bn) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)bn, v, sizeof(v), UTF8) && !strcmp(v, argv[2]);
			if (bn) CFRelease(bn);
			if (bk) CFRelease(bk);
			if (!same) { IOObjectRelease(dev); continue; }
		}
		CFStringRef k = CFStringCreateWithCString(0, "Device Characteristics", UTF8);
		CFTypeRef d = k ? IORegistryEntryCreateCFProperty(dev, k, 0, 0) : 0;
		CFDictionaryRef dc = d && CFGetTypeID(d) == CFDictionaryGetTypeID() ? (CFDictionaryRef)d : 0;
		str(dc, "Product Name", name, sizeof(name));
		str(dc, "Product Revision Level", fw, sizeof(fw));
		for (int i = 0; i < 512; i++) page[i] = 0;
		found++;
		if (!brief) printf("%sdrive: %s, firmware %s\n", found > 1 ? "\n" : "", name, fw);
		fflush(0);                                 /* what is known stays, also when this drive never answers */
		IOReturn r = readLog(dev, page);
		if (!r && empty(page)) r = -3;
		if (brief) {
			if (!r) { verdict(page, v, sizeof(v)); printf("%s\n", v); }
		} else {
			if (r) printf("the health log could not be read (0x%08x)\n", (u32)r); else report(page);
		}
		if (!r) ok++;
		if (d) CFRelease(d);
		if (k) CFRelease(k);
		IOObjectRelease(dev);
		if (brief && ok) break;
	}
	if (it) IOObjectRelease(it);
	if (!found && !brief) printf("no NVMe drive found\n");
	return ok ? 0 : 1;
}
#endif
