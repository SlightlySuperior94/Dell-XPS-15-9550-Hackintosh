/* ddc_core.c - see ddc_core.h (ddc1, 17 Dec 2026). Sources this follows, read 17 Dec:
   - MonitorControl (main, @JoniVR/@waydabber and others): IntelDDC.swift (packet layout, reply checksum seeded 0x50,
     the reply transaction type picked from IOFramebufferI2CInterface's IOI2CTransactionTypes, every bus tried),
     Arm64DDC.swift (IOAVService at 7-bit 0x37 / data address 0x51, the packet without the 0x51 byte, checksum seeded
     0x6E ^ 0x51, read back from offset 0, 50 ms before the read, retries), DisplayManager / OtherDisplay (write cycles,
     values remembered when a screen never answers, gamma dimming when there is no DDC);
   - ddcctl (kfix, 2014-2019): one IOI2CRequest with minReplyDelay ~30 ms in absolute time (ns on Intel), the
     framebuffer from CGDisplayIOServicePort on old OS X;
   - m1ddc / Lunar: DCPAVServiceProxy "Location" = External, matched to the framebuffer (AppleCLCD2 /
     IOMobileFramebufferShim) it follows in the registry;
   - IOGraphics (Apple open source) IOI2CInterface.h: struct IOI2CRequest (pack 4, LP64 layout below), transaction types;
   - VESA DDC/CI 1.1 and MCCS 2.2: 0x6E/0x6F addresses, 40 ms reply wait, 50 ms between messages, capabilities (0xF3).
   No headers: freestanding (Linux clang + lld, mlink32 for i386) and Xcode builds both take it as it is. */
#include <stdint.h>
#include <stddef.h>
#include "ddc_core.h"

void *dlsym(void *, const char *);
void *dlopen(const char *, int);
void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
int snprintf(char *, size_t, const char *, ...);
#define RTLD_DEF ((void *)-2)

typedef uint32_t ioobj;                  /* io_object_t / io_service_t */
typedef const void *cft;                 /* CFTypeRef */

/* ---- looked-up calls (all optional: a missing one turns that path off) ---- */
static struct {
	/* libSystem */
	int (*usleep)(uint32_t);
	int (*open)(const char *, int, ...);
	int (*close)(int);
	int (*flock)(int, int);
	uint32_t (*geteuid)(void);
	int (*fstat)(int, void *);
	int (*pthread_create)(void **, const void *, void *(*)(void *), void *);
	int (*pthread_detach)(void *);
	int (*pthread_mutex_init)(void *, const void *), (*pthread_mutex_lock)(void *), (*pthread_mutex_unlock)(void *);
	int (*pthread_cond_init)(void *, const void *), (*pthread_cond_wait)(void *, void *), (*pthread_cond_signal)(void *);
	int (*pthread_cond_timedwait)(void *, void *, const void *);
	int (*gettimeofday)(void *, void *);
	/* CoreFoundation */
	cft (*CFStringCreateWithCString)(cft, const char *, uint32_t);
	cft (*CFDictionaryGetValue)(cft, cft);
	long (*CFDictionaryGetCount)(cft);
	void (*CFDictionaryGetKeysAndValues)(cft, cft *, cft *);
	unsigned long (*CFGetTypeID)(cft);
	unsigned long (*CFNumberGetTypeID)(void), (*CFStringGetTypeID)(void), (*CFDictionaryGetTypeID)(void);
	unsigned char (*CFNumberGetValue)(cft, long, void *);
	unsigned char (*CFStringGetCString)(cft, char *, long, uint32_t);
	void (*CFRelease)(cft);
	/* IOKit */
	int (*IOServiceGetMatchingServices)(uint32_t, cft, ioobj *);
	cft (*IOServiceMatching)(const char *);
	ioobj (*IOIteratorNext)(ioobj);
	int (*IOObjectRelease)(ioobj), (*IOObjectRetain)(ioobj);
	cft (*IORegistryEntryCreateCFProperty)(ioobj, cft, cft, uint32_t);
	int (*IORegistryEntryGetName)(ioobj, char *);
	int (*IORegistryEntryGetPath)(ioobj, const char *, char *);
	ioobj (*IORegistryGetRootEntry)(uint32_t);
	int (*IORegistryEntryCreateIterator)(ioobj, const char *, uint32_t, ioobj *);
	cft (*IODisplayCreateInfoDictionary)(ioobj, uint32_t);
	int (*IOFBGetI2CInterfaceCount)(ioobj, uint32_t *);
	int (*IOFBCopyI2CInterfaceForBus)(ioobj, uint32_t, ioobj *);
	int (*IOI2CInterfaceOpen)(ioobj, uint32_t, void **);
	int (*IOI2CInterfaceClose)(void *, uint32_t);
	int (*IOI2CSendRequest)(void *, uint32_t, void *);
	cft (*IOAVServiceCreateWithService)(cft, ioobj);
	int (*IOAVServiceReadI2C)(cft, uint32_t, uint32_t, void *, uint32_t);
	int (*IOAVServiceWriteI2C)(cft, uint32_t, uint32_t, void *, uint32_t);
	/* CoreGraphics (ApplicationServices before 10.8) */
	int32_t (*CGGetOnlineDisplayList)(uint32_t, uint32_t *, uint32_t *);
	int (*CGDisplayIsBuiltin)(uint32_t);
	uint32_t (*CGDisplayVendorNumber)(uint32_t), (*CGDisplayModelNumber)(uint32_t), (*CGDisplaySerialNumber)(uint32_t);
	uint32_t (*CGDisplayUnitNumber)(uint32_t);
	ioobj (*CGDisplayIOServicePort)(uint32_t);
	int (*CGSServiceForDisplayNumber)(uint32_t, ioobj *);
	int32_t (*CGSetDisplayTransferByFormula)(uint32_t, float, float, float, float, float, float, float, float, float);
	void (*CGDisplayRestoreColorSyncSettings)(void);
	cft (*CoreDisplay_DisplayCreateInfoDictionary)(uint32_t);
} F;
static int gDarwin;
static int pre(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }
static int same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }                      /* kernel major: 8 = 10.4 ... 25 = 26 */
static void (*gLog)(const char *);

static void say(const char *fmt, long a, long b, const char *s) {
	char line[200];
	if (!gLog) return;
	snprintf(line, sizeof line, fmt, a, b, s ? s : "");
	gLog(line);
}
static void zz(int ms) { if (F.usleep && ms > 0) F.usleep((uint32_t)ms * 1000u); }

static int darwinMajor(void) {           /* kern.osrelease via sysctlbyname, looked up too */
	int (*sb)(const char *, void *, size_t *, void *, size_t) =
		(int (*)(const char *, void *, size_t *, void *, size_t))dlsym(RTLD_DEF, "sysctlbyname");
	char rel[32];
	size_t n = sizeof rel - 1;
	int maj = 0;
	if (!sb || sb("kern.osrelease", rel, &n, 0, 0) != 0) return 0;
	rel[n < sizeof rel ? n : sizeof rel - 1] = 0;
	for (const char *q = rel; *q >= '0' && *q <= '9'; q++) maj = maj * 10 + (*q - '0');
	return maj;
}

#define L(name, str) *(void **)&F.name = dlsym(RTLD_DEF, str)   /* str = the name: the symbol gate reads the literal */
static int bind(void) {
	L(usleep, "usleep"); L(open, "open"); L(close, "close"); L(flock, "flock"); L(geteuid, "geteuid"); L(fstat, "fstat"); L(pthread_create, "pthread_create"); L(pthread_detach, "pthread_detach");
	L(pthread_mutex_init, "pthread_mutex_init"); L(pthread_mutex_lock, "pthread_mutex_lock"); L(pthread_mutex_unlock, "pthread_mutex_unlock");
	L(pthread_cond_init, "pthread_cond_init"); L(pthread_cond_wait, "pthread_cond_wait"); L(pthread_cond_signal, "pthread_cond_signal");
	L(pthread_cond_timedwait, "pthread_cond_timedwait"); L(gettimeofday, "gettimeofday");
	L(CFStringCreateWithCString, "CFStringCreateWithCString"); L(CFDictionaryGetValue, "CFDictionaryGetValue"); L(CFDictionaryGetCount, "CFDictionaryGetCount"); L(CFDictionaryGetKeysAndValues, "CFDictionaryGetKeysAndValues");
	L(CFGetTypeID, "CFGetTypeID"); L(CFNumberGetTypeID, "CFNumberGetTypeID"); L(CFStringGetTypeID, "CFStringGetTypeID"); L(CFDictionaryGetTypeID, "CFDictionaryGetTypeID"); L(CFNumberGetValue, "CFNumberGetValue");
	L(CFStringGetCString, "CFStringGetCString"); L(CFRelease, "CFRelease");
	L(IOServiceGetMatchingServices, "IOServiceGetMatchingServices"); L(IOServiceMatching, "IOServiceMatching"); L(IOIteratorNext, "IOIteratorNext"); L(IOObjectRelease, "IOObjectRelease"); L(IOObjectRetain, "IOObjectRetain");
	L(IORegistryEntryCreateCFProperty, "IORegistryEntryCreateCFProperty"); L(IORegistryEntryGetName, "IORegistryEntryGetName"); L(IORegistryEntryGetPath, "IORegistryEntryGetPath"); L(IORegistryGetRootEntry, "IORegistryGetRootEntry");
	L(IORegistryEntryCreateIterator, "IORegistryEntryCreateIterator"); L(IODisplayCreateInfoDictionary, "IODisplayCreateInfoDictionary");
	L(IOFBGetI2CInterfaceCount, "IOFBGetI2CInterfaceCount"); L(IOFBCopyI2CInterfaceForBus, "IOFBCopyI2CInterfaceForBus"); L(IOI2CInterfaceOpen, "IOI2CInterfaceOpen"); L(IOI2CInterfaceClose, "IOI2CInterfaceClose");
	L(IOI2CSendRequest, "IOI2CSendRequest");
	L(CGGetOnlineDisplayList, "CGGetOnlineDisplayList"); L(CGDisplayIsBuiltin, "CGDisplayIsBuiltin"); L(CGDisplayVendorNumber, "CGDisplayVendorNumber"); L(CGDisplayModelNumber, "CGDisplayModelNumber");
	L(CGDisplaySerialNumber, "CGDisplaySerialNumber"); L(CGDisplayUnitNumber, "CGDisplayUnitNumber"); L(CGSetDisplayTransferByFormula, "CGSetDisplayTransferByFormula");
	L(CGDisplayRestoreColorSyncSettings, "CGDisplayRestoreColorSyncSettings");
	gDarwin = darwinMajor();
	if (gDarwin >= 20) {                 /* 11+: IOAVService (Apple silicon), CoreDisplay's screen info */
		L(IOAVServiceCreateWithService, "IOAVServiceCreateWithService"); L(IOAVServiceReadI2C, "IOAVServiceReadI2C"); L(IOAVServiceWriteI2C, "IOAVServiceWriteI2C");
		void *cd = dlopen("/System/Library/Frameworks/CoreDisplay.framework/CoreDisplay", 1);   /* sym-ok: 10.12+, NULL-checked */
		if (cd) *(void **)&F.CoreDisplay_DisplayCreateInfoDictionary = dlsym(cd, "CoreDisplay_DisplayCreateInfoDictionary");
	}
	/* CGDisplayIOServicePort: deprecated in 10.9 and gone on Apple silicon; CGSServiceForDisplayNumber is the private
	   call that replaced it (MonitorControl). Either, else the EDID ids (svcByIds). */
	L(CGDisplayIOServicePort, "CGDisplayIOServicePort"); L(CGSServiceForDisplayNumber, "CGSServiceForDisplayNumber");   /* sym-ok: private, fbFor() tests both for NULL before a call */
	return F.usleep && F.pthread_create && F.CGGetOnlineDisplayList && F.CGDisplayIsBuiltin && F.CFRelease &&
		F.IORegistryEntryCreateCFProperty && F.CFStringCreateWithCString && F.CFGetTypeID && F.CFNumberGetValue &&
		F.IOObjectRelease ? 0 : -1;
}
#undef L

/* ---- CF helpers ---- */
static cft cfs(const char *s) { return F.CFStringCreateWithCString(0, s, 0x08000100 /* UTF8 */); }
static int cfInt(cft v, long *out) {
	if (!v || F.CFGetTypeID(v) != F.CFNumberGetTypeID()) return 0;
	return F.CFNumberGetValue(v, 4 /* kCFNumberSInt64Type */, out) ? 1 : 0;
}
static int cfStr(cft v, char *out, int n) {
	out[0] = 0;
	if (!v || !F.CFStringGetCString || F.CFGetTypeID(v) != F.CFStringGetTypeID()) return 0;
	return F.CFStringGetCString(v, out, n, 0x08000100) && out[0];
}
static cft dget(cft d, const char *k) {
	if (!d || !F.CFDictionaryGetValue || F.CFGetTypeID(d) != F.CFDictionaryGetTypeID()) return 0;
	cft ks = cfs(k), v = ks ? F.CFDictionaryGetValue(d, ks) : 0;
	if (ks) F.CFRelease(ks);
	return v;
}
static long prop(ioobj o, const char *k, long def) {
	cft ks = cfs(k), v = ks ? F.IORegistryEntryCreateCFProperty(o, ks, 0, 0) : 0;
	long n = def;
	if (ks) F.CFRelease(ks);
	if (v) { if (!cfInt(v, &n)) n = def; F.CFRelease(v); }
	return n;
}
static void dictName(cft names, char *out, int n) {   /* DisplayProductName: {"en_US" = ...}, any language */
	cft keys[16], vals[16];
	if (!names) return;
	if (cfStr(names, out, n)) return;
	if (!F.CFDictionaryGetCount || !F.CFDictionaryGetKeysAndValues || F.CFGetTypeID(names) != F.CFDictionaryGetTypeID()) return;
	long c = F.CFDictionaryGetCount(names);
	if (c < 1 || c > 16) return;
	F.CFDictionaryGetKeysAndValues(names, keys, vals);
	cft en = dget(names, "en_US");
	if (en && cfStr(en, out, n)) return;
	for (long i = 0; i < c; i++)
		if (cfStr(vals[i], out, n)) return;
}

/* ---- the shared state ---- */
typedef struct {
	DdcScreen s;
	ioobj fb;                            /* IOFramebuffer (I2C path), retained */
	cft av;                              /* IOAVService (AV path), retained */
	int bus;                             /* the I2C bus that worked, -1 not known */
	int xtype;                           /* reply transaction type: 2 DDC/ci, 1 simple, 0 not known */
	int want[DDC_NV];                    /* pending write, -1 none */
	int fails;                           /* reads in a row without an answer */
	int capsTried;
} Scr;
static Scr gS[DDC_MAXS];
static int gN;
static volatile int gLockv, gGen, gRun, gRescanPend, gRefresh, gSoftMode = 1;
static volatile unsigned gRescanAt, gPauseUntil;   /* nowMs() times; compared wrap-safe (DUE); gPauseUntil 0 = none (v8 N3) */
static volatile int gNoGamma, gHeld;     /* the pane: never the gamma (the menu app owns it); sleep: gamma put back */
/* ddc1-cond (redesign rule: no polling while there is nothing to do): the worker sleeps on a condition variable with
   no timeout while it has no request; a timed wait only to the end of a pause (sleep, wake) or a delayed rescan with
   work waiting. Woken by ddc_set (slider, key, sync), ddc_rescan (plug / display change / wake), ddc_refresh (a menu or
   the pane opened), ddc_pause (wake, return of the user) and ddc_stop. */
static uint64_t gMx[16], gCv[16];         /* pthread_mutex_t / pthread_cond_t (64 / 48 bytes on LP64, less on i386) */
static int gMxOk;
static unsigned nowMs(void) {              /* wall-clock ms, truncated: wraps after 49 days, so only DUE() compares it */
	struct { long s; int us; } tv = {0, 0};
	if (!F.gettimeofday) *(void **)&F.gettimeofday = dlsym(RTLD_DEF, "gettimeofday");   /* v9: ddc_pause(ms) before the first ddc_start */
	if (F.gettimeofday) F.gettimeofday(&tv, 0);
	return (unsigned)((unsigned long long)tv.s * 1000ull + (unsigned long long)(tv.us / 1000));
}
#define DUE(t) ((int)(nowMs() - (t)) >= 0)
static void kick(void) {
	if (!gMxOk) return;
	F.pthread_mutex_lock(gMx);
	F.pthread_cond_signal(gCv);
	F.pthread_mutex_unlock(gMx);
}
static int gAlive;                         /* v5 (review F3): a worker thread exists; changed only under gMx */
static volatile int gBusHeld;              /* v5 (review F4): ddc_pause(-1), sleep / switched out: held until ddc_pause(>= 0) */
static void lk(void) { while (__sync_lock_test_and_set(&gLockv, 1)) zz(1); }
static void ulk(void) { __sync_lock_release(&gLockv); }
static const uint8_t kVcp[DDC_NV] = {0x10, 0x12, 0x62, 0x8D, 0x60, 0x87, 0x14, 0x16, 0x18, 0x1A};
int ddc_vcp(int slot) { return slot >= 0 && slot < DDC_NV ? kVcp[slot] : 0; }

/* ---- one bus message at a time, in every process (pane + menu app + XPS helper) ---- */
/* v8 (N2), v9 (L1, L7): /tmp is shared by every user, so each user has their own lock file (0600; only the user at the
   screen uses the bus). It is never followed through a link and used only if it is a plain file of ours with one link.
   Darwin open flags: O_RDWR 0x2, O_NONBLOCK 0x4, O_NOFOLLOW 0x100 (10.4+), O_CREAT 0x200, O_EXCL 0x800. The plain
   "fstat" symbol: 32-bit-inode struct stat on i386 / x86_64 (st_mode at 8, st_nlink 10, st_uid 12), 64-bit-inode layout
   on arm64 (4, 6, 16). */
static int lockFileOk(int fd) {
	union { unsigned char b[256]; long long a; } st;
	memset(&st, 0, sizeof st);
	if (!F.fstat || F.fstat(fd, st.b) != 0) return 0;
#if defined(__arm64__) || defined(__aarch64__)
	const int mo = 4, lo = 6, uo = 16;
#else
	const int mo = 8, lo = 10, uo = 12;
#endif
	uint16_t mode, nl;
	uint32_t uid;
	memcpy(&mode, st.b + mo, 2);
	memcpy(&nl, st.b + lo, 2);
	memcpy(&uid, st.b + uo, 4);
	return (mode & 0170000) == 0100000 /* S_IFREG */ && nl == 1 && uid == F.geteuid();
}
static int gLockWarned, gLockSlow;         /* the worker's only */
/* v9 (R6): bus messages stop: held, or a pause asked for since the worker last waited (it clears an ended one) */
static int wstop(void) { return gBusHeld || gPauseUntil; }
static int rstop(void) { return wstop() || gRescanPend || !gRun; }   /* reads also give way to a rescan and to the end */
static int busLock(void) {
	char path[48];
	if (!F.open || !F.flock || !F.geteuid) return -1;
	snprintf(path, sizeof path, "/tmp/.smc-ddc.%u.lock", (unsigned)F.geteuid());
	int fd = F.open(path, 0x0002 | 0x0004 | 0x0100 | 0x0200 | 0x0800, 0600);
	if (fd < 0) fd = F.open(path, 0x0002 | 0x0004 | 0x0100, 0);   /* there already: never a link */
	if (fd < 0 || !lockFileOk(fd)) {
		if (fd >= 0) F.close(fd);
		if (!gLockWarned) { gLockWarned = 1; say("DDC: the lock file in /tmp is not a plain file of ours%.0ld%.0ld: not used%s", 0, 0, ""); }
		return -1;                          /* no cross-process lock: this process still sends one message at a time */
	}
	/* v9 (L1): never an endless wait: 2 s, then on without the lock (0.25 s a message while it stays taken). v10 (V9-1):
	   looked at every 5 ms, and busUnlock leaves it free for 10 ms, so a process that reads never starves the other */
	for (int ms = gLockSlow ? 250 : 2000; ms >= 0; ms -= 5) {
		if (F.flock(fd, 2 | 4 /* LOCK_EX | LOCK_NB */) == 0) { gLockSlow = 0; return fd; }
		if (wstop() || (!gRun && ms < 1800)) { F.close(fd); return -1; }   /* at the end: 0.2 s for the last values */
		zz(5);
	}
	F.close(fd);
	if (!gLockSlow) { gLockSlow = 1; say("DDC: another program keeps the lock%.0ld%.0ld: going on without it%s", 0, 0, ""); }
	return -1;
}
static void busUnlock(int fd) { if (fd >= 0) { F.flock(fd, 8 /* LOCK_UN */); F.close(fd); zz(10); } }

/* ---- IOFramebuffer I2C (struct IOI2CRequest, IOGraphics IOI2CInterface.h, #pragma pack 4) ---- */
#pragma pack(push, 4)
typedef struct {
	uint32_t sendTransactionType, replyTransactionType, sendAddress, replyAddress;
	uint8_t sendSubAddress, replySubAddress, reservedA[2];
	uint64_t minReplyDelay;
	int32_t result;
	uint32_t commFlags;
#if defined(__LP64__)
	uint32_t padA;
#else
	uint32_t sendBuffer;
#endif
	uint32_t sendBytes;
	uint32_t reservedB[2];
#if defined(__LP64__)
	uint32_t padB;
#else
	uint32_t replyBuffer;
#endif
	uint32_t replyBytes;
	void *completion;
#if !defined(__LP64__)
	uint32_t padC[5];
#else
	uint64_t sendBuffer, replyBuffer;
#endif
	uint32_t reservedC[10];
} I2CReq;
#pragma pack(pop)
typedef char I2CReqSize[sizeof(I2CReq) == 124 ? 1 : -1];   /* 124 bytes on both ABIs, as IOI2CInterface.h */

static int i2cTypes(ioobj fb) {          /* IOI2CTransactionTypes of the first interface: 2 DDC/ci if listed, else 1 */
	uint32_t n = 0;
	ioobj itf = 0;
	if (!F.IOFBGetI2CInterfaceCount || F.IOFBGetI2CInterfaceCount(fb, &n) != 0 || !n) return 0;
	if (F.IOFBCopyI2CInterfaceForBus(fb, 0, &itf) != 0 || !itf) return 0;
	long t = prop(itf, "IOI2CTransactionTypes", 0);
	F.IOObjectRelease(itf);
	return (t & (1 << 2)) ? 2 : (t & (1 << 1)) ? 1 : 0;
}
static int i2cSend(Scr *c, I2CReq *rq) { /* on the bus that worked, else each bus in turn */
	uint32_t n = 0;
	if (!F.IOFBGetI2CInterfaceCount || !F.IOFBCopyI2CInterfaceForBus || !F.IOI2CInterfaceOpen || !F.IOI2CSendRequest ||
	    !F.IOI2CInterfaceClose || F.IOFBGetI2CInterfaceCount(c->fb, &n) != 0)
		return -1;
	for (uint32_t k = 0; k < n && k < 8; k++) {
		if (wstop()) return -1;             /* v9 (R5): nothing more on the wire once held */
		uint32_t bus = c->bus >= 0 ? (uint32_t)c->bus : k;
		ioobj itf = 0;
		void *cn = 0;
		if (F.IOFBCopyI2CInterfaceForBus(c->fb, bus, &itf) != 0 || !itf) { if (c->bus >= 0) break; continue; }
		int ok = F.IOI2CInterfaceOpen(itf, 0, &cn) == 0 && cn;
		if (ok) {
			ok = F.IOI2CSendRequest(cn, 0, rq) == 0 && rq->result == 0;
			F.IOI2CInterfaceClose(cn, 0);
		}
		F.IOObjectRelease(itf);
		if (ok) { c->bus = (int)bus; return 0; }
		if (c->bus >= 0) break;              /* the known bus failed: the caller retries */
	}
	return -1;
}
static void setBufs(I2CReq *rq, uint8_t *snd, uint8_t *rep) {
#if defined(__LP64__)
	rq->sendBuffer = (uint64_t)(uintptr_t)snd; rq->replyBuffer = (uint64_t)(uintptr_t)rep;
#else
	rq->sendBuffer = (uint32_t)(uintptr_t)snd; rq->replyBuffer = (uint32_t)(uintptr_t)rep;
#endif
}
/* data: 0x51 first (the host's source address), then length|0x80, op, args, checksum */
static int i2cWrite(Scr *c, uint8_t *data, int len) {
	I2CReq rq;
	memset(&rq, 0, sizeof rq);
	rq.sendTransactionType = 1;          /* simple */
	rq.sendAddress = 0x6E;
	rq.sendBytes = (uint32_t)len;
	setBufs(&rq, data, 0);
	return i2cSend(c, &rq);
}
static int i2cAsk(Scr *c, uint8_t *data, int len, uint8_t *reply, int rlen) {
	for (int pass = 0; pass < 2; pass++) {
		int t = c->xtype ? c->xtype : 2;
		if (pass) t = t == 2 ? 1 : 2;        /* the other type once: Intel framebuffers often want simple */
		I2CReq rq;
		memset(&rq, 0, sizeof rq);
		memset(reply, 0, (size_t)rlen);
		rq.sendTransactionType = 1;
		rq.sendAddress = 0x6E;
		rq.sendBytes = (uint32_t)len;
		rq.replyTransactionType = (uint32_t)t;
		rq.replyAddress = 0x6F;
		rq.replySubAddress = 0x51;
		rq.replyBytes = (uint32_t)rlen;
		rq.minReplyDelay = 40000000ull;      /* 40 ms as absolute time (ns on Intel) */
		setBufs(&rq, data, reply);
		if (i2cSend(c, &rq) == 0 && reply[0]) { c->xtype = t; return 0; }
		/* combined request refused or empty: write, wait, read on its own (drivers that ignore minReplyDelay) */
		if (i2cWrite(c, data, len) == 0) {
			zz(40);
			memset(&rq, 0, sizeof rq);
			rq.replyTransactionType = (uint32_t)t;
			rq.replyAddress = 0x6F;
			rq.replySubAddress = 0x51;
			rq.replyBytes = (uint32_t)rlen;
			setBufs(&rq, 0, reply);
			if (i2cSend(c, &rq) == 0 && reply[0]) { c->xtype = t; return 0; }
		}
	}
	return -1;
}

/* ---- IOAVService (Apple silicon): the 0x51 byte is the sub-address, not in the buffer ---- */
static int avWrite(Scr *c, uint8_t *data, int len) {
	if (!F.IOAVServiceWriteI2C || !c->av || wstop()) return -1;
	return F.IOAVServiceWriteI2C(c->av, 0x37, 0x51, data + 1, (uint32_t)(len - 1)) == 0 ? 0 : -1;
}
static int avAsk(Scr *c, uint8_t *data, int len, uint8_t *reply, int rlen) {
	if (avWrite(c, data, len) != 0) return -1;
	zz(50);
	if (wstop()) return -1;              /* v10 (V9-4) */
	memset(reply, 0, (size_t)rlen);
	return F.IOAVServiceReadI2C && F.IOAVServiceReadI2C(c->av, 0x37, 0, reply, (uint32_t)rlen) == 0 ? 0 : -1;
}

/* ---- DDC/CI messages ---- */
static int pack(uint8_t *p, const uint8_t *body, int n) {   /* 0x51, 0x80|n, body, checksum (seed 0x6E) */
	uint8_t x = 0x6E ^ 0x51 ^ (uint8_t)(0x80 | n);
	p[0] = 0x51; p[1] = (uint8_t)(0x80 | n);
	for (int i = 0; i < n; i++) { p[2 + i] = body[i]; x ^= body[i]; }
	p[2 + n] = x;
	return n + 3;
}
static int replyOk(const uint8_t *r, int n) {               /* checksum seeded 0x50 (the 0x6F read's virtual host) */
	uint8_t x = 0x50;
	int len = r[1] & 0x7F;
	if (len + 3 > n || r[1] < 0x80) return 0;
	for (int i = 0; i < len + 2; i++) x ^= r[i];
	return x == r[len + 2];
}
static int send(Scr *c, uint8_t *pk, int n) { return c->s.via == DDC_VIA_AV ? avWrite(c, pk, n) : i2cWrite(c, pk, n); }
static int ask(Scr *c, uint8_t *pk, int n, uint8_t *r, int rn) {
	return c->s.via == DDC_VIA_AV ? avAsk(c, pk, n, r, rn) : i2cAsk(c, pk, n, r, rn);
}
static int vcpGet(Scr *c, uint8_t code, int *cur, int *max) {
	uint8_t body[2] = {0x01, code}, pk[8], r[12];
	int n = pack(pk, body, 2);
	for (int t = 0; t < 3; t++) {
		if (rstop()) return -2;             /* held, paused, rescan or end: stop, read again later */
		int fd = busLock();
		int ok = !rstop() && ask(c, pk, n, r, 11) == 0;
		if (ok || !rstop()) zz(50);
		busUnlock(fd);
		/* r: 6E 88 02 result code type maxH maxL curH curL chk */
		if (ok && replyOk(r, 11) && r[2] == 0x02 && r[4] == code) {
			if (r[3] != 0) return 1;         /* the screen says: not supported */
			*max = r[6] << 8 | r[7];
			*cur = r[8] << 8 | r[9];
			return 0;
		}
		if (rstop()) return -2;             /* v9 (R5): cut short, not a silent screen */
		zz(20);
	}
	return -1;
}
static int vcpSet(Scr *c, uint8_t code, int v) {
	uint8_t body[4] = {0x03, code, (uint8_t)(v >> 8), (uint8_t)v}, pk[8];
	int n = pack(pk, body, 4), ok = -1;
	int fd = busLock();
	for (int t = 0; t < (c->s.answers ? 1 : 2); t++) {   /* twice to a screen that never answers (MonitorControl) */
		if (wstop()) break;
		if (send(c, pk, n) == 0) ok = 0;
		zz(50);
	}
	busUnlock(fd);
	return ok != 0 && wstop() ? -2 : ok;    /* -2: held before it was sent, the caller keeps the value for later */
}
static void parseCaps(Scr *c) {           /* vcp(10 12 14(05 08 0B) 60(0F 11 12) 62 8D ...) */
	const char *p = c->s.caps, *v = 0;
	for (const char *q = p; *q; q++)
		if ((q == p || q[-1] == ')' || q[-1] == ' ' || q[-1] == '(') && (q[0] | 32) == 'v' && (q[1] | 32) == 'c' &&
		    (q[2] | 32) == 'p' && q[3] == '(') { v = q + 4; break; }
	if (!v) return;
	for (int s = 0; s < DDC_NV; s++) c->s.v[s].listed = 0;
	int depth = 0, last = -1;
	for (const char *q = v; *q && depth >= 0; ) {
		if (*q == '(') { depth++; q++; continue; }
		if (*q == ')') { depth--; q++; continue; }
		int h1 = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1;
		int h2 = h1 < 0 || !q[1] ? -1 : q[1] >= '0' && q[1] <= '9' ? q[1] - '0' :
			(q[1] | 32) >= 'a' && (q[1] | 32) <= 'f' ? (q[1] | 32) - 'a' + 10 : -1;
		if (h1 < 0 || h2 < 0) { q++; continue; }
		int code = h1 * 16 + h2;
		q += 2;
		if (depth == 0) {
			last = code;
			for (int s = 0; s < DDC_NV; s++) if (kVcp[s] == code) c->s.v[s].listed = 1;
		} else if (depth == 1 && last == 0x60 && c->s.ninputs < 16)
			c->s.inputs[c->s.ninputs++] = (unsigned char)code;
	}
}
static void sendWrites(void);
static int readCaps(Scr *c) {            /* 1 = finished (also: none given), 0 = cut short, start again later. 0xF3 at offset; replies 6E 80|n E3 offH offL data... chk */
	char buf[512];
	int at = 0;
	for (int frag = 0; frag < 24 && at < (int)sizeof buf - 1; frag++) {
		uint8_t body[3] = {0xF3, (uint8_t)(at >> 8), (uint8_t)at}, pk[8], r[40];
		sendWrites();
		int n = pack(pk, body, 3), got = -1;
		for (int t = 0; t < 3 && got < 0; t++) {
			if (rstop()) return 0;
			int fd = busLock();
			int ok = !rstop() && ask(c, pk, n, r, 38) == 0;
			if (ok || !rstop()) zz(50);
			busUnlock(fd);
			if (!ok && rstop()) return 0;
			if (ok && replyOk(r, 38) && r[2] == 0xE3 && (r[3] << 8 | r[4]) == at) got = (r[1] & 0x7F) - 3;
		}
		if (got < 0) break;
		if (got == 0) break;
		for (int i = 0; i < got && at < (int)sizeof buf - 1; i++)
			if (r[5 + i]) buf[at++] = (char)r[5 + i]; else { got = 0; break; }
		if (!got) break;
	}
	buf[at] = 0;
	lk();
	memcpy(c->s.caps, buf, (size_t)at + 1);
	parseCaps(c);
	ulk();
	say("DDC: %ld: capabilities %ld bytes %s", (long)(c - gS), (long)at, at ? "" : "(none: every control offered)");
	return 1;
}

/* ---- finding each screen's bus ---- */
static ioobj fbByIds(uint32_t ven, uint32_t mod, uint32_t ser, uint32_t unit) {   /* IOFramebuffer whose screen has those ids */
	ioobj it = 0, o, hit = 0;
	if (!F.IOServiceGetMatchingServices || !F.IOServiceMatching || !F.IOIteratorNext || !F.IODisplayCreateInfoDictionary) return 0;
	if (F.IOServiceGetMatchingServices(0, F.IOServiceMatching("IOFramebuffer"), &it) != 0) return 0;
	while (!hit && (o = F.IOIteratorNext(it))) {
		cft d = F.IODisplayCreateInfoDictionary(o, 0x200 /* kIODisplayOnlyPreferredName */);
		long v = -1, p = -1, s = 0;
		cfInt(dget(d, "DisplayVendorID"), &v);
		cfInt(dget(d, "DisplayProductID"), &p);
		cfInt(dget(d, "DisplaySerialNumber"), &s);
		if (d) F.CFRelease(d);
		uint32_t nb = 0;
		if ((uint32_t)v == ven && (uint32_t)p == mod && (!ser || !s || (uint32_t)s == ser) &&
		    F.IOFBGetI2CInterfaceCount && F.IOFBGetI2CInterfaceCount(o, &nb) == 0 && nb)
			hit = o;
		else
			F.IOObjectRelease(o);
	}
	F.IOObjectRelease(it);
	(void)unit;
	return hit;
}
static ioobj fbFor(uint32_t id, uint32_t ven, uint32_t mod, uint32_t ser) {
	ioobj fb = 0;
	/* v12: both hand out CoreGraphics' own port, so dropAll() needs a reference of ours. Without one the second scan of
	   a screen released a port that was gone, and macOS ended System Settings for it (EXC_GUARD, XPS 23 Dec 18:10). */
	if (F.IOObjectRetain) {
		if (F.CGSServiceForDisplayNumber && F.CGSServiceForDisplayNumber(id, &fb) == 0 && fb &&
		    F.IOObjectRetain(fb) == 0) return fb;
		if (F.CGDisplayIOServicePort && (fb = F.CGDisplayIOServicePort(id)) != 0 && F.IOObjectRetain(fb) == 0)
			return fb;
	}
	return fbByIds(ven, mod, ser, 0);
}
/* Apple silicon: each external framebuffer (AppleCLCD2 / IOMobileFramebufferShim) is followed in the registry by its
   DCPAVServiceProxy; the screen's CoreDisplay info names the framebuffer's path (IODisplayLocation). */
__attribute__((unused)) static cft avFor(uint32_t id, int order) {
	char want[512] = "", path[512] = "", name[128];
	ioobj root, it = 0, o;
	int seen = 0;
	cft hit = 0;
	if (!F.IOAVServiceCreateWithService || !F.IORegistryGetRootEntry || !F.IORegistryEntryCreateIterator ||
	    !F.IORegistryEntryGetName || !F.IORegistryEntryGetPath)
		return 0;
	if (F.CoreDisplay_DisplayCreateInfoDictionary) {
		cft d = F.CoreDisplay_DisplayCreateInfoDictionary(id);
		if (d) { cfStr(dget(d, "IODisplayLocation"), want, sizeof want); F.CFRelease(d); }
	}
	root = F.IORegistryGetRootEntry(0);
	int ir = root ? F.IORegistryEntryCreateIterator(root, "IOService", 1 /* recursive */, &it) : -1;
	if (root) F.IOObjectRelease(root);          /* v5 (review F8): the root reference was leaked per screen, per scan */
	if (ir != 0) return 0;
	while (!hit && (o = F.IOIteratorNext(it))) {
		name[0] = 0;
		F.IORegistryEntryGetName(o, name);
		int fbn = 0;
		for (const char *q = name; *q; q++)
			if (pre(q, "AppleCLCD2") || pre(q, "IOMobileFramebufferShim")) fbn = 1;
		if (fbn) {
			path[0] = 0;
			F.IORegistryEntryGetPath(o, "IOService", path);
		} else if (same(name, "DCPAVServiceProxy")) {
			char loc[32] = "";
			cft ks = cfs("Location"), v = ks ? F.IORegistryEntryCreateCFProperty(o, ks, 0, 0) : 0;
			if (ks) F.CFRelease(ks);
			cfStr(v, loc, sizeof loc);
			if (v) F.CFRelease(v);
			if (same(loc, "External")) {
				int match = want[0] ? same(want, path) : seen == order;
				seen++;
				if (match) hit = F.IOAVServiceCreateWithService(0, o);
			}
		}
		F.IOObjectRelease(o);
	}
	F.IOObjectRelease(it);
	return hit;
}
static void nameFor(Scr *c, int idx) {
	cft d = 0;
	if (c->fb && F.IODisplayCreateInfoDictionary) d = F.IODisplayCreateInfoDictionary(c->fb, 0x200);
	else if (F.CoreDisplay_DisplayCreateInfoDictionary) d = F.CoreDisplay_DisplayCreateInfoDictionary(c->s.id);
	c->s.name[0] = 0;
	if (d) { dictName(dget(d, "DisplayProductName"), c->s.name, DDC_NAME); F.CFRelease(d); }
	if (!c->s.name[0]) snprintf(c->s.name, DDC_NAME, "Screen %d", idx + 1);
}

static void dropAll(void) {
	for (int i = 0; i < gN; i++) {
		if (gS[i].fb) F.IOObjectRelease(gS[i].fb);
		if (gS[i].av) F.CFRelease(gS[i].av);
	}
	gN = 0;
}
static void scan(void) {
	uint32_t ids[16], n = 0;
	Scr old[DDC_MAXS];
	int oldN;
	if (F.CGGetOnlineDisplayList(16, ids, &n) != 0) n = 0;
	lk();
	memcpy(old, gS, sizeof old);
	oldN = gN;
	int dimmed = 0;                      /* screens changed: no gamma left on a screen that went or moved */
	for (int i = 0; i < gN; i++) if (gS[i].s.soft && gS[i].s.softpct < 100) dimmed = 1;
	if (dimmed && !gNoGamma && !gHeld && F.CGDisplayRestoreColorSyncSettings) F.CGDisplayRestoreColorSyncSettings();
	ulk();
	Scr fresh[DDC_MAXS];
	memset(fresh, 0, sizeof fresh);
	int fn = 0, avOrder = 0;
	(void)avOrder;                       /* Apple silicon only */
	for (uint32_t k = 0; k < n && fn < DDC_MAXS; k++) {
		uint32_t id = ids[k];
		if (F.CGDisplayIsBuiltin(id)) continue;
		Scr *c = &fresh[fn];
		memset(c, 0, sizeof *c);
		c->s.id = id;
		c->bus = -1;
		c->s.vendor = F.CGDisplayVendorNumber ? F.CGDisplayVendorNumber(id) : 0;
		c->s.model = F.CGDisplayModelNumber ? F.CGDisplayModelNumber(id) : 0;
		c->s.serial = F.CGDisplaySerialNumber ? F.CGDisplaySerialNumber(id) : 0;
		for (int s = 0; s < DDC_NV; s++) { c->want[s] = -1; c->s.v[s].listed = -1; c->s.v[s].cur = -1; }
		c->s.softpct = 100;
		/* keep what an earlier scan learnt about the same screen (values, bus, reply type, capabilities) */
		for (int j = 0; j < oldN; j++)
			if (old[j].s.id == id && old[j].s.vendor == c->s.vendor && old[j].s.model == c->s.model) {
				c->s = old[j].s;
				c->bus = old[j].bus; c->xtype = old[j].xtype; c->capsTried = old[j].capsTried;
				for (int s = 0; s < DDC_NV; s++) c->want[s] = old[j].want[s];
				break;
			}
#if defined(__arm64__) || defined(__aarch64__)   /* v5 (review F8): DCPAVServiceProxy exists only on Apple silicon */
		if (F.IOAVServiceCreateWithService && (c->av = avFor(id, avOrder++)) != 0)
			c->s.via = DDC_VIA_AV;
		else
#endif
		if ((c->fb = fbFor(id, c->s.vendor, c->s.model, c->s.serial)) != 0)
			c->s.via = DDC_VIA_I2C;
		else
			c->s.via = DDC_VIA_NONE;
		if (c->fb && !c->xtype) c->xtype = i2cTypes(c->fb);
		nameFor(c, fn);
		fn++;
	}
	lk();
	for (int k = 0; k < fn; k++)         /* v9 (R4): what ddc_set / ddc_restore changed while this looked for the buses */
		for (int j = 0; j < gN; j++)
			if (gS[j].s.id == fresh[k].s.id && gS[j].s.vendor == fresh[k].s.vendor && gS[j].s.model == fresh[k].s.model) {
				memcpy(fresh[k].want, gS[j].want, sizeof fresh[k].want);
				memcpy(fresh[k].s.v, gS[j].s.v, sizeof fresh[k].s.v);
				fresh[k].s.soft = gS[j].s.soft;
				fresh[k].s.softpct = gS[j].s.softpct;
				break;
			}
	dropAll();
	memcpy(gS, fresh, sizeof fresh);
	gN = fn;
	gGen++;
	ulk();
	ddc_soft_reapply();                  /* the screens still there that were dimmed */
	say("DDC: %ld external screen(s), Darwin %ld%s", fn, gDarwin, "");
	for (int i = 0; i < fn; i++)
		say("DDC: %ld via %ld: %s", i, gS[i].s.via, gS[i].s.name);
}

/* ---- software dimming (gamma): a screen that does not take DDC ---- */
static void softApply(Scr *c, int pct) {
	if (gNoGamma || gHeld) {                  /* only the level: the menu app applies it (pref), or after wake */
		if (pct >= 100) { c->s.soft = 0; c->s.softpct = 100; } else { c->s.soft = 1; c->s.softpct = pct < 0 ? 0 : pct; }
		return;
	}
	if (!F.CGSetDisplayTransferByFormula) return;
	if (pct >= 100) {
		if (c->s.soft && F.CGDisplayRestoreColorSyncSettings) {
			F.CGDisplayRestoreColorSyncSettings();   /* every screen: put the other dimmed ones back after */
			c->s.soft = 0; c->s.softpct = 100;
			for (int i = 0; i < gN; i++)
				if (gS[i].s.soft && gS[i].s.softpct < 100) {
					float f = 0.15f + 0.85f * (float)gS[i].s.softpct / 100.0f;
					F.CGSetDisplayTransferByFormula(gS[i].s.id, 0, f, 1, 0, f, 1, 0, f, 1);
				}
		}
		return;
	}
	if (pct < 0) pct = 0;
	float f = 0.15f + 0.85f * (float)pct / 100.0f;   /* never black: 15 % at the bottom */
	if (F.CGSetDisplayTransferByFormula(c->s.id, 0, f, 1, 0, f, 1, 0, f, 1) == 0) { c->s.soft = 1; c->s.softpct = pct; }
}
static int useSoft(const Scr *c) { return gSoftMode == 2 || (gSoftMode == 1 && (c->s.via == DDC_VIA_NONE || (c->capsTried && !c->s.answers))); }

/* ---- the worker ---- */
/* the newest value of each slot. v10: also between two reads, so a slider moves the screen at once while the pane or the
   menu is still reading it (a first read takes seconds) */
static void sendWrites(void) {
	for (int i = 0; i < gN && !gRescanPend && !wstop(); i++) {   /* writes first: the newest value of each slot */
		Scr *c = &gS[i];
		for (int s = 0; s < DDC_NV && !wstop(); s++) {   /* v8 (N1): a hold keeps the rest wanted */
			lk();
			int v = c->want[s];
			c->want[s] = -1;
			int bright = s == DDC_BRIGHT && v >= 0, soft = bright && useSoft(c);
			if (soft) { softApply(c, v * 100 / (c->s.v[s].max > 0 ? c->s.v[s].max : 100)); gGen++; }
			else if (bright && c->s.soft) { softApply(c, 100); gGen++; }   /* v9 (R1): by DDC from now on */
			ulk();
			if (v < 0 || soft) continue;
			int w = c->s.via != DDC_VIA_NONE ? vcpSet(c, kVcp[s], v) : 0;
			if (w == -2) { lk(); if (c->want[s] < 0) c->want[s] = v; ulk(); break; }   /* held: send it after */
			if (w != 0) say("DDC: %ld: VCP %02lx not sent%s", i, kVcp[s], "");
		}
	}
}
static int readAll(Scr *c) {              /* v9 (R2): 1 = finished, 0 = cut short (hold, pause, rescan, end) */
	int got = 0;
	for (int s = 0; s < DDC_NV; s++) {
		sendWrites();
		if (rstop()) return 0;
		if (c->s.v[s].listed == 0) continue;
		if (s >= DDC_SHARP && c->s.v[s].listed != 1) continue;   /* the colour and picture codes: only when listed */
		int cur = 0, max = 0, r = vcpGet(c, kVcp[s], &cur, &max);
		if (r == -2) return 0;               /* no failure counted */
		lk();
		if (r == 0) {
			if (c->want[s] < 0) c->s.v[s].cur = cur;
			c->s.v[s].max = max ? max : (s == DDC_MUTE ? 2 : 100);
			c->s.v[s].known = 1;
			if (!c->s.answers) {             /* v9 (R1): it was silent (standby) and answers now: no gamma left on it, */
				if (c->s.soft && gSoftMode != 2) softApply(c, 100);
				if (!c->s.caps[0]) c->capsTried = 0;   /* and its capabilities are asked for */
			}
			c->s.answers = 1;
			got = 1;
		} else if (r == 1)
			c->s.v[s].listed = 0;
		gGen++;
		ulk();
		if (r < 0 && s == DDC_BRIGHT && !c->s.answers) {   /* silent screen: don't spend 3 s on each code */
			lk();                          /* v11 (V10-1): a level set during this first read went out by DDC, unheard: */
			if (!c->capsTried && c->want[s] < 0 && c->s.v[s].cur >= 0) c->want[s] = c->s.v[s].cur;   /* again, by gamma */
			ulk();
			break;
		}
	}
	c->fails = got ? 0 : c->fails + 1;
	return 1;
}
static int pendingWrites(void) {
	for (int i = 0; i < gN; i++)
		for (int k = 0; k < DDC_NV; k++) if (gS[i].want[k] >= 0) return 1;
	return 0;
}
static void *worker(void *arg) {
	for (;;) {
		F.pthread_mutex_lock(gMx);                 /* wait for work: no timeout unless a pause or rescan is ahead */
		for (;;) {
			if (gPauseUntil && DUE(gPauseUntil)) gPauseUntil = 0;   /* v8 (N3): 0 = no pause (DUE(0) is half the clock) */
			if (!gRun && !wstop() && pendingWrites()) {   /* v9 (L6): the last values go out first; v10 (V9-3): to the */
				gRescanAt = nowMs();           /* screens there are now, so a rescan still waiting runs at once */
				break;
			}
			if (!gRun) {                           /* v5 (F3): the exit is decided under gMx, so ddc_start either */
				lk();                              /* v9 (L6): nothing old is sent at the next start */
				for (int i = 0; i < gN; i++) for (int k = 0; k < DDC_NV; k++) gS[i].want[k] = -1;
				ulk();
				gAlive = 0;                        /* revives this worker or, once it is gone, makes the only new one */
				F.pthread_mutex_unlock(gMx);
				return arg;
			}
			if (gBusHeld || (!gRefresh && !gRescanPend && !pendingWrites())) { F.pthread_cond_wait(gCv, gMx); continue; }
			unsigned until = gPauseUntil ? gPauseUntil : gRescanPend && !DUE(gRescanAt) ? gRescanAt : 0;
			if (!until) break;
			int left = (int)(until - nowMs());
			if (left > 30000) {                    /* v9 (R3): nobody asks for more than 6 s: the clock was set, go on */
				gPauseUntil = 0;
				gRescanAt = nowMs();
				continue;
			}
			if (left < 1) left = 1;
			struct { long s; int us; } tv = {0, 0};
			F.gettimeofday(&tv, 0);
			long long ns = (long long)tv.us * 1000ll + (long long)(left % 1000) * 1000000ll;
			struct { long s; long ns; } ts = {tv.s + left / 1000 + (long)(ns / 1000000000ll), (long)(ns % 1000000000ll)};
			F.pthread_cond_timedwait(gCv, gMx, &ts);
		}
		F.pthread_mutex_unlock(gMx);
		if (wstop()) continue;                    /* held while unlocked: back to the wait */
		if (gRescanPend && DUE(gRescanAt)) { gRescanPend = 0; scan(); gRefresh = 1; }
		sendWrites();
		if (gRun && gRefresh && !gRescanPend) {   /* reads: after a scan, and when a menu or the pane opens */
			gRefresh = 0;
			for (int i = 0; i < gN; i++) {
				Scr *c = &gS[i];
				if (c->s.via == DDC_VIA_NONE) continue;
				c->s.busy = 1;
				int done = readAll(c);
				if (done && !c->capsTried && c->s.answers) done = readCaps(c);
				if (done && !c->capsTried) {       /* v13: once a screen, for the log bundle */
					if (!c->s.answers) say("DDC: %ld: no answer%.0ld: dimmed in software%s", i, 0, "");
					for (int s = 0; s < DDC_NV; s++)
						if (c->s.v[s].known) say("DDC: %ld: VCP %02lx answers%s", i, kVcp[s], "");
				}
				if (done) c->capsTried = 1;       /* v9 (R2): only a screen that was really asked */
				c->s.busy = 0;
				lk(); gGen++; ulk();
				if (!done) { gRefresh = 1; break; }   /* all of them again, after the hold, pause or rescan */
			}
		}
	}
	return arg;
}

/* ---- the API ---- */
int ddc_start(void (*log)(const char *)) {
	if (gRun) return 0;                      /* running (a stopped one still alive is revived below) */
	gLog = log;
	if (bind() != 0) return -1;
	if (!F.pthread_mutex_init || !F.pthread_mutex_lock || !F.pthread_mutex_unlock || !F.pthread_cond_init ||
		!F.pthread_cond_wait || !F.pthread_cond_signal || !F.pthread_cond_timedwait || !F.gettimeofday) return -1;
	if (!gMxOk) {
		if (F.pthread_mutex_init(gMx, 0) != 0 || F.pthread_cond_init(gCv, 0) != 0) return -1;
		gMxOk = 1;
	}
	void *th = 0;
	F.pthread_mutex_lock(gMx);
	gRun = 1;
	gRescanAt = nowMs(); gRescanPend = 1;
	if (gAlive) {                             /* v5 (F3): stopped but not gone yet (mid-read): keep that one, no second */
		F.pthread_cond_signal(gCv);
		F.pthread_mutex_unlock(gMx);
		return 0;
	}
	if (F.pthread_create(&th, 0, worker, 0) != 0) { gRun = 0; F.pthread_mutex_unlock(gMx); return -1; }
	gAlive = 1;
	F.pthread_mutex_unlock(gMx);
	if (F.pthread_detach) F.pthread_detach(th);
	return 0;
}
void ddc_stop(void) { gRun = 0; kick(); }       /* the worker ends at its next turn; the screens keep their settings */
void ddc_restore(void) {                  /* software dimming off on every screen (the app quits; macOS would too) */
	lk();                                 /* v8 (N4): every soft screen reset, then one ColorSync restore (none re-dimmed) */
	int dimmed = 0;
	for (int i = 0; i < gN; i++) if (useSoft(&gS[i])) gS[i].want[DDC_BRIGHT] = -1;   /* v9: no queued level dims it again */
	for (int i = 0; i < gN; i++) if (gS[i].s.soft) { if (gS[i].s.softpct < 100) dimmed = 1; gS[i].s.soft = 0; gS[i].s.softpct = 100; }
	if (dimmed && !gNoGamma && F.CGDisplayRestoreColorSyncSettings) F.CGDisplayRestoreColorSyncSettings();
	gGen++;
	ulk();
}
void ddc_soft_reapply(void) {             /* a screen's gamma reset by someone else (System Preferences quit, ColorSync) */
	if (gNoGamma || gHeld) return;
	lk();
	for (int i = 0; i < gN; i++)
		if (gS[i].s.soft && gS[i].s.softpct < 100 && F.CGSetDisplayTransferByFormula) {
			float f = 0.15f + 0.85f * (float)gS[i].s.softpct / 100.0f;
			F.CGSetDisplayTransferByFormula(gS[i].s.id, 0, f, 1, 0, f, 1, 0, f, 1);
		}
	ulk();
}
int ddc_count(void) { return gN; }
int ddc_get(int i, DdcScreen *out) {
	lk();                                 /* v9 (R7): the test under the lock too */
	int ok = i >= 0 && i < gN;
	if (ok) *out = gS[i].s;
	ulk();
	return ok ? 0 : -1;
}
int ddc_index_of(uint32_t id) {
	int r = -1;
	lk();
	for (int i = 0; i < gN && r < 0; i++) if (gS[i].s.id == id) r = i;
	ulk();
	return r;
}
void ddc_set(int i, int slot, int value) {
	if (slot < 0 || slot >= DDC_NV) return;
	lk();
	if (!gRun || i < 0 || i >= gN) { ulk(); return; }
	DdcVal *v = &gS[i].s.v[slot];
	int max = v->max > 0 ? v->max : slot == DDC_MUTE ? 2 : 100;
	if (slot != DDC_INPUT && value > max) value = max;
	if (value < 0) value = 0;
	v->cur = value;
	if (v->max <= 0) v->max = max;
	gS[i].want[slot] = value;
	gGen++;
	ulk();
	kick();
}
void ddc_set_bright_all(int percent) {
	if (percent < 0) percent = 0;
	if (percent > 100) percent = 100;
	for (int i = 0; i < gN; i++) {
		int max = gS[i].s.v[DDC_BRIGHT].max > 0 ? gS[i].s.v[DDC_BRIGHT].max : 100;
		ddc_set(i, DDC_BRIGHT, (percent * max + 50) / 100);
	}
}
void ddc_rescan(int delay_ms) { gRescanAt = nowMs() + (unsigned)(delay_ms > 0 ? delay_ms : 0); gRescanPend = 1; kick(); }
void ddc_refresh(void) { gRefresh = 1; kick(); }
void ddc_pause(int ms) {                  /* ms < 0: held (sleep, switched out) until the next ddc_pause(>= 0) */
	if (ms < 0) { gBusHeld = 1; return; }
	unsigned t = nowMs() + (unsigned)ms;
	if (gMxOk) F.pthread_mutex_lock(gMx);     /* the worker clears an ended pause under gMx: never this new one */
	gPauseUntil = ms > 0 ? (t ? t : 1) : 0;   /* v8 (N3): 0 = no pause */
	gBusHeld = 0;
	if (gMxOk) F.pthread_mutex_unlock(gMx);
	kick();
}
void ddc_set_nogamma(int on) { gNoGamma = on != 0; }
void ddc_soft_hold(int on) {               /* 1: sleep / user switched out: the saved gamma back; 0: dim again */
	if (gNoGamma) return;
	if (on && !gHeld) {
		gHeld = 1;
		lk();
		int dimmed = 0;
		for (int i = 0; i < gN; i++) if (gS[i].s.soft && gS[i].s.softpct < 100) dimmed = 1;
		if (dimmed && F.CGDisplayRestoreColorSyncSettings) F.CGDisplayRestoreColorSyncSettings();
		ulk();
	} else if (!on && gHeld) {
		gHeld = 0;
		ddc_soft_reapply();
	}
}
void ddc_set_softdim(int mode) {
	lk();
	gSoftMode = mode < 0 || mode > 2 ? 1 : mode;
	for (int i = 0; i < gN; i++)          /* v9 (R1): "Never" picked while a screen is dimmed */
		if (gS[i].s.soft && !useSoft(&gS[i])) { softApply(&gS[i], 100); gGen++; }
	ulk();
}
int ddc_generation(void) { return gGen; }
int ddc_is_soft(int i) {                  /* v6: brightness goes by gamma on this screen (the worker's own rule) */
	lk();
	int r = i >= 0 && i < gN && (gS[i].s.soft || useSoft(&gS[i]));
	ulk();
	return r;
}
const char *ddc_via_name(int via) {
	return via == DDC_VIA_I2C ? "DDC/CI (graphics card I2C)" : via == DDC_VIA_AV ? "DDC/CI (Apple silicon)" : "Software dimming only";
}
const char *ddc_input_name(int code, char *buf, int n) {   /* MCCS 2.2 table 8-4 */
	static const char *const nm[] = {0, "VGA 1", "VGA 2", "DVI 1", "DVI 2", "Composite 1", "Composite 2", "S-Video 1",
		"S-Video 2", "Tuner 1", "Tuner 2", "Tuner 3", "Component 1", "Component 2", "Component 3", "DisplayPort 1",
		"DisplayPort 2", "HDMI 1", "HDMI 2", "HDMI 3", "HDMI 4"};
	int c = code & 0xFF;
	if (c > 0 && c < (int)(sizeof nm / sizeof nm[0])) snprintf(buf, (size_t)n, "%s", nm[c]);
	else if (c == 0x1B) snprintf(buf, (size_t)n, "USB-C");
	else snprintf(buf, (size_t)n, "Input %02X", c);
	return buf;
}
