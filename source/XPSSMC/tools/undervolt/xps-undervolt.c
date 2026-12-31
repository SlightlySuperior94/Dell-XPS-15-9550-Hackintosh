/*
 * xps-undervolt - processor voltage and power limits for the Dell XPS 15 9550, set by itself for macOS's normal and
 * Low Power modes
 *
 * uv1 (30 Dec 2026, owner
 *).
 *
 * XPSSMC 1.4.22 or later does the work in the kernel (kext/XPSSMC_uv.h: fixed, clamped commands, root only). This helper
 * decides what and when:
 *  - normal mode: the voltage offset, Dell's own power limits. The same speed takes less power, so the processor holds its
 *    turbo longer and runs cooler
 *  - Low Power Mode: the same offset, and lower power limits. Set as soon as macOS switches (notification
 *    com.apple.system.lowpowermode, its state is 0 or 1). macOS older than 12 has no such mode: always normal
 *  - with the BIOS setting "Overclocking lock" on, only the power limits can change; the voltage stays as it is
 *
 * A voltage that is too low can freeze the laptop. So:
 *  - a note (undervolt.run) is on the disk before the voltage goes down, and cleared before sleep, restart and shut down. A
 *    start-up that still finds it means the last run ended without that: 20 mV less from then on, and off below 30 mV
 *  - the same when the processor reports corrected cache errors (XPSSMC's message; the voltage is back to stock by then)
 *  - after a start-up the voltage stays at stock for the first minute
 *  - changing the setting starts afresh
 *
 * Power: no timer runs while nothing changes, no power assertion; it never keeps the laptop awake.
 *
 * Files:  /Library/Application Support/XPSSMC/undervolt.conf    settings (root:admin 0664): on, mv, lowmv, pl1, pl2, lowpl1,
 *                                                               lowpl2 (mV below stock; watts, 0 = Dell's own)
 *         /Library/Application Support/XPSSMC/undervolt.state   what is set now (0644)
 *         /Library/Application Support/XPSSMC/undervolt.run     the note (0644, root only writes)
 *         /Library/Logs/XPSSMC/undervolt.log                    log, only with the boot-arg -liludbgall
 * Notify: org.xpssmc.undervolt.conf (settings changed), org.xpssmc.undervolt.state (from here)
 *
 * No Apple headers (the XPSSMC sources declare what they use), so it also compiles in the cloud for checking.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifndef UV_TEST
#include <sys/sysctl.h>
#endif

#define UV_VERSION "1.0"

/* ---------- CoreFoundation ---------- */
typedef const void *CFTypeRef;
typedef const struct __CFString *CFStringRef;
typedef const struct __CFAllocator *CFAllocatorRef;
typedef struct __CFDictionary *CFMutableDictionaryRef;
typedef const struct __CFDictionary *CFDictionaryRef;
typedef const struct __CFNumber *CFNumberRef;
typedef struct __CFRunLoop *CFRunLoopRef;
typedef struct __CFRunLoopSource *CFRunLoopSourceRef;
typedef struct __CFRunLoopTimer *CFRunLoopTimerRef;
typedef struct __CFMachPort *CFMachPortRef;
typedef double CFAbsoluteTime;
typedef double CFTimeInterval;
typedef long CFIndex;
typedef unsigned long CFOptionFlags;
typedef unsigned char Boolean;
typedef uint32_t mach_port_t;
typedef struct { CFIndex version; void *info; const void *(*retain)(const void *); void (*release)(const void *);
	CFStringRef (*copyDescription)(const void *); } CFMachPortContext;
typedef void (*CFMachPortCallBack)(CFMachPortRef port, void *msg, CFIndex size, void *info);
typedef void (*CFRunLoopTimerCallBack)(CFRunLoopTimerRef timer, void *info);
extern const CFStringRef kCFRunLoopDefaultMode;
extern CFRunLoopRef CFRunLoopGetCurrent(void);
extern void CFRunLoopRun(void);
extern void CFRunLoopAddSource(CFRunLoopRef rl, CFRunLoopSourceRef source, CFStringRef mode);
extern CFRunLoopTimerRef CFRunLoopTimerCreate(CFAllocatorRef a, CFAbsoluteTime fire, CFTimeInterval interval,
	CFOptionFlags flags, CFIndex order, CFRunLoopTimerCallBack cb, void *ctx);
extern void CFRunLoopAddTimer(CFRunLoopRef rl, CFRunLoopTimerRef timer, CFStringRef mode);
extern void CFRunLoopTimerSetNextFireDate(CFRunLoopTimerRef timer, CFAbsoluteTime fireDate);
extern CFAbsoluteTime CFAbsoluteTimeGetCurrent(void);
extern void CFRelease(CFTypeRef cf);
extern unsigned long CFGetTypeID(CFTypeRef cf);
extern unsigned long CFNumberGetTypeID(void);
extern unsigned long CFStringGetTypeID(void);
extern Boolean CFNumberGetValue(CFNumberRef number, CFIndex theType, void *valuePtr);
extern CFStringRef CFStringCreateWithCString(CFAllocatorRef alloc, const char *cStr, uint32_t encoding);
extern Boolean CFStringGetCString(CFStringRef s, char *buf, CFIndex size, uint32_t encoding);
extern CFMachPortRef CFMachPortCreateWithPort(CFAllocatorRef a, mach_port_t port, CFMachPortCallBack cb,
	CFMachPortContext *ctx, Boolean *shouldFree);
extern CFRunLoopSourceRef CFMachPortCreateRunLoopSource(CFAllocatorRef a, CFMachPortRef port, CFIndex order);
#define kCFStringEncodingUTF8 0x08000100
#define kCFNumberSInt32Type 3
#define CF_YEAR 3.0e7

/* ---------- IOKit, notify ---------- */
typedef mach_port_t io_object_t, io_service_t, io_iterator_t, io_connect_t;
typedef int kern_return_t;
typedef int IOReturn;
typedef struct IONotificationPort *IONotificationPortRef;
typedef void (*IOServiceMatchingCallback)(void *refcon, io_iterator_t iterator);
typedef void (*IOServiceInterestCallback)(void *refcon, io_service_t service, uint32_t messageType, void *messageArgument);
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern io_service_t IOServiceGetMatchingService(mach_port_t master, CFDictionaryRef matching);
extern io_object_t IOIteratorNext(io_iterator_t it);
extern kern_return_t IOObjectRelease(io_object_t o);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_object_t e, CFStringRef key, CFAllocatorRef a, uint32_t options);
extern kern_return_t IORegistryEntrySetCFProperty(io_object_t e, CFStringRef name, CFTypeRef property);
extern IONotificationPortRef IONotificationPortCreate(mach_port_t master);
extern CFRunLoopSourceRef IONotificationPortGetRunLoopSource(IONotificationPortRef notify);
extern kern_return_t IOServiceAddMatchingNotification(IONotificationPortRef port, const char *type, CFDictionaryRef matching,
	IOServiceMatchingCallback cb, void *refCon, io_iterator_t *it);
extern kern_return_t IOServiceAddInterestNotification(IONotificationPortRef port, io_service_t service, const char *type,
	IOServiceInterestCallback cb, void *refCon, io_object_t *notification);
extern io_connect_t IORegisterForSystemPower(void *refcon, IONotificationPortRef *thePortRef, IOServiceInterestCallback cb,
	io_object_t *notifier);
extern IOReturn IOAllowPowerChange(io_connect_t kernelPort, intptr_t notificationID);
extern uint32_t notify_register_mach_port(const char *name, mach_port_t *port, int flags, int *token);
extern uint32_t notify_get_state(int token, uint64_t *state);
extern uint32_t notify_post(const char *name);
#define kIOMessageCanSystemSleep     0xe0000270u
#define kIOMessageSystemWillSleep    0xe0000280u
#define kIOMessageSystemWillNotSleep 0xe0000290u
#define kIOMessageSystemHasPoweredOn 0xe0000300u
#define UV_KEXT_ERRORS               0xe3ff85a4u   /* XPSSMC: the processor counted cache errors, voltage back to stock */
#define kIOReturnNotReady            ((IOReturn)0xe00002d8)

#ifndef SUPPORT
#define SUPPORT "/Library/Application Support/XPSSMC"
#define LOGDIR "/Library/Logs/XPSSMC"
#endif
#define CONF SUPPORT "/undervolt.conf"
#define STATE SUPPORT "/undervolt.state"
#define RUNF SUPPORT "/undervolt.run"
#define LOGF LOGDIR "/undervolt.log"
#define N_CONF "org.xpssmc.undervolt.conf"
#define N_STATE "org.xpssmc.undervolt.state"
#define N_LOWPOWER "com.apple.system.lowpowermode"

enum { STEP_MV = 20, LEAST_MV = 30, MOST_MV = 125, LEAST_W = 10, MOST_W = 200 };

static struct conf { int on, mv, lowmv, pl1, pl2, lowpl1, lowpl2; } gC;
static struct run { char session[48]; int mv, strikes, forMv, forLow; long when; char why[16]; } gR;
static char gSession[48];
static pthread_mutex_t gLock = PTHREAD_MUTEX_INITIALIZER;   /* the run loop and the SIGTERM thread */
static io_service_t gSvc;
static io_connect_t gPM;
static CFRunLoopTimerRef gTimer;
static double gVoltAt;                                  /* no voltage change before this many seconds after the start-up */
static int gLowTok = -1, gAsleep, gTries;

/* ---------- log ---------- */
static int sysctlText(const char *name, char *b, size_t size) {
	size_t n = size - 1;
	b[0] = 0;
	if (sysctlbyname(name, b, &n, NULL, 0))
		return 0;
	b[n < size ? n : size - 1] = 0;
	return b[0] != 0;
}
static void logf_(const char *fmt, ...) {              /* only on a Troubleshooting install */
	static int on = -1;
	static FILE *f;
	if (on < 0) {
		char ba[2048];
		on = sysctlText("kern.bootargs", ba, sizeof(ba)) && strstr(ba, "-liludbgall") != NULL;
	}
	if (!on)
		return;
	if (!f) {
		struct stat st;
		mkdir(LOGDIR, 0755);
		if (stat(LOGF, &st) == 0 && st.st_size > 256 * 1024)
			rename(LOGF, LOGF ".1");
		if (!(f = fopen(LOGF, "a")))
			return;
		chmod(LOGF, 0644);
	}
	char ts[32];
	time_t t = time(0);
	struct tm tmv;
	va_list ap;
	localtime_r(&t, &tmv);
	strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
	fprintf(f, "%s ", ts);
	va_start(ap, fmt);
	vfprintf(f, fmt, ap);
	va_end(ap);
	fputc('\n', f);
	fflush(f);
}

/* ---------- files ---------- */
static int readText(const char *path, char *b, size_t size) {
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	ssize_t n = fd < 0 ? -1 : read(fd, b, size - 1);
	if (fd >= 0)
		close(fd);
	b[n > 0 ? n : 0] = 0;
	return n >= 0;
}
static const char *find(const char *text, const char *key) {   /* the value after "key=" at the start of a line */
	size_t l = strlen(key);
	for (const char *p = text; p; p = strchr(p, '\n'), p = p ? p + 1 : 0)
		if (!strncmp(p, key, l) && p[l] == '=')
			return p + l + 1;
	return 0;
}
static int number(const char *text, const char *key, int def, int lo, int hi) {
	const char *p = find(text, key);
	char *e;
	long v = p ? strtol(p, &e, 10) : def;
	return (p && e == p) || v < lo || v > hi ? def : (int)v;   /* a typing mistake never means "as low as it goes" */
}
static void word(const char *text, const char *key, char *out, size_t size) {
	const char *p = find(text, key);
	size_t n = p ? strcspn(p, "\r\n") : 0;
	snprintf(out, size, "%.*s", (int)(n < size ? n : size - 1), p ? p : "");
}
static int writeText(const char *path, const char *text, int sure) {   /* new file, then swapped in; sure = really on the disk */
	char tmp[] = SUPPORT "/.undervolt.XXXXXX";
	int fd = mkstemp(tmp);
	size_t n = strlen(text);
	if (fd < 0)
		return 0;
	int ok = write(fd, text, n) == (ssize_t)n && fchmod(fd, 0644) == 0;
#ifdef F_FULLFSYNC
	if (ok && sure && fcntl(fd, F_FULLFSYNC) == -1)
#else
	if (ok && sure)
#endif
		ok = fsync(fd) == 0;
	if (close(fd) || !ok || rename(tmp, path)) {
		unlink(tmp);
		return 0;
	}
	if (sure && (fd = open(SUPPORT, O_RDONLY | O_CLOEXEC)) >= 0) {   /* the new name too */
#ifdef F_FULLFSYNC
		if (fcntl(fd, F_FULLFSYNC) == -1)
#endif
			fsync(fd);
		close(fd);
	}
	return 1;
}

static void limitPair(int *a, int *b) {                /* 0 0 = Dell's own; the short limit is never below the long one */
	if (*a <= 0 || *b <= 0) {
		*a = *b = 0;
		return;
	}
	*a = *a < LEAST_W ? LEAST_W : *a;
	*b = *b < *a ? *a : *b;
}
static void confRead(void) {
	char t[1024];
	readText(CONF, t, sizeof(t));                      /* missing or empty: the defaults */
	gC.on = number(t, "on", 1, 0, 1);
	gC.mv = number(t, "mv", 80, 0, MOST_MV);
	gC.lowmv = number(t, "lowmv", gC.mv, 0, MOST_MV);
	gC.pl1 = number(t, "pl1", 0, 0, MOST_W);
	gC.pl2 = number(t, "pl2", 0, 0, MOST_W);
	gC.lowpl1 = number(t, "lowpl1", 15, 0, MOST_W);
	gC.lowpl2 = number(t, "lowpl2", 25, 0, MOST_W);
	limitPair(&gC.pl1, &gC.pl2);
	limitPair(&gC.lowpl1, &gC.lowpl2);
}

static int runSave(void) {
	char t[256];
	snprintf(t, sizeof(t), "session=%s\nmv=%d\nstrikes=%d\nfor=%d\nforlow=%d\nwhen=%ld\nwhy=%s\n", gR.session, gR.mv, gR.strikes,
		gR.forMv, gR.forLow, gR.when, gR.why);
	int ok = writeText(RUNF, t, 1);
	if (!ok)
		logf_("cannot write %s: %s", RUNF, strerror(errno));
	return ok;
}
static void runRead(void) {
	char t[512], w[24];
	readText(RUNF, t, sizeof(t));
	memset(&gR, 0, sizeof(gR));
	word(t, "session", gR.session, sizeof(gR.session));
	word(t, "why", gR.why, sizeof(gR.why));
	word(t, "when", w, sizeof(w));
	gR.when = atol(w);
	gR.mv = number(t, "mv", 0, 0, MOST_MV);
	gR.strikes = number(t, "strikes", 0, 0, 9);
	gR.forMv = number(t, "for", 0, 0, MOST_MV);
	gR.forLow = number(t, "forlow", 0, 0, MOST_MV);
}
static void strike(const char *why) {                  /* the voltage was too low, as far as anyone can tell */
	if (gR.strikes < 9)
		gR.strikes++;
	gR.forMv = gC.mv;
	gR.forLow = gC.lowmv;
	gR.when = (long)time(0);
	snprintf(gR.why, sizeof(gR.why), "%s", why);
	logf_("strike %d (%s) at %d mV below stock", gR.strikes, why, gR.mv);
	gR.mv = 0;
	runSave();
}
static void strikesForget(void) {                      /* another setting, or switched off: starts afresh */
	if (!gR.strikes || (gC.on && gR.forMv == gC.mv && gR.forLow == gC.lowmv))
		return;
	gR.strikes = 0;
	gR.why[0] = 0;
	runSave();
}
static int noteSet(int mv) {                           /* before the voltage goes down */
	if (gR.mv >= mv && !strcmp(gR.session, gSession))
		return 1;
	snprintf(gR.session, sizeof(gR.session), "%s", gSession);
	gR.mv = mv;
	if (runSave())
		return 1;
	gR.mv = 0;
	return 0;
}
static void noteClear(void) {                          /* after it is back at stock */
	if (!gR.mv)
		return;
	gR.mv = 0;
	runSave();
}
static int lowered(int mv) {                           /* what is left of the setting after the strikes */
	int v = mv - STEP_MV * gR.strikes;
	return !gR.strikes ? mv : v < LEAST_MV ? 0 : v;
}

/* ---------- XPSSMC ---------- */
static int prop(const char *key, int def) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k && gSvc ? IORegistryEntryCreateCFProperty(gSvc, k, 0, 0) : 0;
	int32_t n = def;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &n);
	if (v)
		CFRelease(v);
	if (k)
		CFRelease(k);
	return n;
}
static void propText(const char *key, char *out, size_t size) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k && gSvc ? IORegistryEntryCreateCFProperty(gSvc, k, 0, 0) : 0;
	out[0] = 0;
	if (v && CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, out, (CFIndex)size, kCFStringEncodingUTF8);
	if (v)
		CFRelease(v);
	if (k)
		CFRelease(k);
}
static IOReturn cmd(const char *fmt, ...) {
	char c[60];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(c, sizeof(c), fmt, ap);
	va_end(ap);
	CFStringRef k = CFStringCreateWithCString(0, "xpssmc-command", kCFStringEncodingUTF8);
	CFStringRef v = CFStringCreateWithCString(0, c, kCFStringEncodingUTF8);
	IOReturn r = k && v && gSvc ? IORegistryEntrySetCFProperty(gSvc, k, v) : -1;
	if (k)
		CFRelease(k);
	if (v)
		CFRelease(v);
	logf_("%s: 0x%x", c, r);
	return r;
}

static int lowPower(void) {
	uint64_t s = 0;
	return gLowTok >= 0 && notify_get_state(gLowTok, &s) == 0 && s != 0;
}

static void stateWrite(const char *text) {
	char t[640];
	snprintf(t, sizeof(t), "version=%s\non=%d\nmode=%s\nlock=%d\nmv=%d\nasked=%d\nstrikes=%d\nwhy=%s\nwhen=%ld\npl1=%d\npl2=%d\n"
		"text=%s\n", UV_VERSION, gC.on, lowPower() ? "low" : "normal", prop("uv-lock", -1), prop("uv-mv", 0),
		lowPower() ? gC.lowmv : gC.mv, gR.strikes, gR.why[0] ? gR.why : "-", gR.when, prop("uv-pl1", 0), prop("uv-pl2", 0), text);
	static char last[640];
	if (!strcmp(t, last))
		return;
	snprintf(last, sizeof(last), "%s", t);
	writeText(STATE, t, 0);
	notify_post(N_STATE);
	logf_("%s", text);
}

/* ---------- what to set now ---------- */
#ifdef UV_TEST
extern double upSeconds(void);
#else
static double upSeconds(void) {                        /* since the start-up; the clock itself can jump by hours then (Windows) */
	struct timespec t = {0, 0};
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec;
}
#endif
static void later(double secs) {
	if (gTimer)                                        /* repeats once a year, so it is never used up (combojack cj5) */
		CFRunLoopTimerSetNextFireDate(gTimer, CFAbsoluteTimeGetCurrent() + secs);
}

static void apply(void) {
	if (!gSvc || gAsleep)
		return;
	int lock = prop("uv-lock", -1);
	if (lock != 0 && lock != 1) {
		stateWrite(lock < 0 ? "Needs XPSSMC 1.4.22 or later" : "Not for this processor");
		return;
	}
	strikesForget();
	if (!gC.on) {
		cmd("uv-off");
		if (!prop("uv-mv", 0))
			noteClear();
		stateWrite("Off");
		return;
	}
	int low = lowPower(), want = lowered(low ? gC.lowmv : gC.mv), a = low ? gC.lowpl1 : gC.pl1, b = low ? gC.lowpl2 : gC.pl2;
	IOReturn r = cmd("uv-watts %d %d", a, b);
	if (r == kIOReturnNotReady)
		goto again;                                    /* a dark wake: look again, a few times */
	int limits = r == 0;
	const char *volts;
	if (lock) {
		noteClear();                                   /* nothing can be set, so nothing needs a note */
		volts = "voltage locked by the BIOS setting Overclocking lock";
	} else if (!want) {
		if (cmd("uv-mv 0") == 0)
			noteClear();
		volts = gR.strikes ? "voltage left alone after unclean ends" : "voltage left alone";
	} else if (upSeconds() < gVoltAt) {
		later(gVoltAt - upSeconds() + 1);
		volts = "voltage follows in a minute";
	} else if (!noteSet(want)) {
		cmd("uv-mv 0");
		volts = "voltage left alone: its note could not be written to the disk";
	} else {
		r = cmd("uv-mv %d", want);
		if (r) {
			if (!prop("uv-mv", 0))
				noteClear();
			if (r == kIOReturnNotReady)
				goto again;
		}
		volts = r ? "the processor did not take the voltage" : gR.strikes ? "voltage lowered less, after an unclean end" : "voltage lowered";
	}
	gTries = 0;
	char t[200];
	snprintf(t, sizeof(t), "%s: %s, %s", low ? "Low Power Mode" : "Normal", volts,
		!limits ? "power limits not taken" : a ? "power limits lowered" : "Dell's power limits");
	stateWrite(t);
	return;
again:
	if (gTries++ < 10)
		later(30);
}

/* ---------- what happens ---------- */
static void timerFired(CFRunLoopTimerRef timer, void *info) {
	pthread_mutex_lock(&gLock);
	apply();
	pthread_mutex_unlock(&gLock);
}
static void lowChanged(CFMachPortRef port, void *msg, CFIndex size, void *info) {
	later(1);
}
static void confChanged(CFMachPortRef port, void *msg, CFIndex size, void *info) {
	pthread_mutex_lock(&gLock);
	confRead();
	pthread_mutex_unlock(&gLock);
	later(0.2);
}
static void power(void *ref, io_service_t s, uint32_t msg, void *arg) {
	pthread_mutex_lock(&gLock);
	switch (msg) {
	case kIOMessageCanSystemSleep:
		IOAllowPowerChange(gPM, (intptr_t)arg);
		break;
	case kIOMessageSystemWillSleep:                    /* XPSSMC does this by itself too; here so that the note is right */
		gAsleep = 1;
		later(CF_YEAR);
		cmd("uv-off");
		if (!prop("uv-mv", 0))
			noteClear();
		IOAllowPowerChange(gPM, (intptr_t)arg);
		break;
	case kIOMessageSystemWillNotSleep:
	case kIOMessageSystemHasPoweredOn:
		gAsleep = 0;
		gTries = 0;
		later(8);
		break;
	}
	pthread_mutex_unlock(&gLock);
}
static void kextSays(void *ref, io_service_t s, uint32_t msg, void *arg) {
	if (msg != UV_KEXT_ERRORS)
		return;
	pthread_mutex_lock(&gLock);
	strike("cache errors");
	pthread_mutex_unlock(&gLock);
	later(2);
}
static void kextHere(void *ref, io_iterator_t it) {
	io_object_t o, n;
	while ((o = IOIteratorNext(it))) {
		if (gSvc) {
			IOObjectRelease(o);
			continue;
		}
		gSvc = o;
		IOServiceAddInterestNotification((IONotificationPortRef)ref, gSvc, "IOGeneralInterest", kextSays, 0, &n);
		later(1);
	}
}
static void *waitForEnd(void *set) {                   /* SIGTERM: restart, shut down, or a newer version comes in */
	int sig;
	while (sigwait((sigset_t *)set, &sig))
		;
	pthread_mutex_lock(&gLock);
	cmd("uv-off");
	if (!prop("uv-mv", 0))
		noteClear();
	_exit(0);
}

static void watch(const char *name, CFMachPortCallBack cb, int *tok) {
	mach_port_t port = 0;
	int t = -1;
	if (notify_register_mach_port(name, &port, 0, &t) != 0)
		return;
	if (tok)
		*tok = t;
	CFMachPortRef mp = CFMachPortCreateWithPort(0, port, cb, 0, 0);
	if (mp)
		CFRunLoopAddSource(CFRunLoopGetCurrent(), CFMachPortCreateRunLoopSource(0, mp, 0), kCFRunLoopDefaultMode);
}

static void begin(void) {                              /* after confRead: was the last run ended properly? */
	runRead();
	if (!sysctlText("kern.bootsessionuuid", gSession, sizeof(gSession)))
		snprintf(gSession, sizeof(gSession), "unknown-%ld", (long)time(0));
	if (gR.mv && strcmp(gR.session, gSession))
		strike("unclean end");
	gVoltAt = upSeconds() < 180 ? upSeconds() + 60 : 0;
}

int main(int argc, char **argv) {
	if (argc > 1 && !strcmp(argv[1], "--version")) {
		printf("xps-undervolt %s\n", UV_VERSION);
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "--status")) {    /* Collect Logs, install-xps-extras: reads only */
		char t[300];
		gSvc = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
		propText("cpu-uv", t, sizeof(t));
		printf("cpu-uv: %s\n", t[0] ? t : "(needs XPSSMC 1.4.22 or later)");
		propText("cpu-watts", t, sizeof(t));
		printf("cpu-watts: %s\nuv-lock: %d\nuv-mv: %d\nuv-errors: %d\n", t[0] ? t : "-", prop("uv-lock", -1), prop("uv-mv", -1),
			prop("uv-errors", -1));
		return 0;
	}
	if (geteuid() != 0) {
		fprintf(stderr, "xps-undervolt: root only (launchd starts it)\n");
		return 1;
	}
	static sigset_t ends;
	pthread_t th;
	sigemptyset(&ends);
	sigaddset(&ends, SIGTERM);
	sigaddset(&ends, SIGINT);
	pthread_sigmask(SIG_BLOCK, &ends, 0);
	umask(022);
	confRead();
	begin();
	logf_("xps-undervolt %s started: on %d, %d / %d mV, limits %d/%d and %d/%d W, strikes %d", UV_VERSION, gC.on, gC.mv, gC.lowmv,
		gC.pl1, gC.pl2, gC.lowpl1, gC.lowpl2, gR.strikes);
	gTimer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + CF_YEAR, CF_YEAR, 0, 0, timerFired, 0);
	CFRunLoopAddTimer(CFRunLoopGetCurrent(), gTimer, kCFRunLoopDefaultMode);
	watch(N_LOWPOWER, lowChanged, &gLowTok);
	watch(N_CONF, confChanged, 0);
	IONotificationPortRef pp = 0;
	io_object_t pn = 0;
	gPM = IORegisterForSystemPower(0, &pp, power, &pn);
	if (!gPM || !pp) {                                 /* never lower anything without hearing of sleep; launchd tries again */
		fprintf(stderr, "xps-undervolt: no power notifications\n");
		return 1;
	}
	CFRunLoopAddSource(CFRunLoopGetCurrent(), IONotificationPortGetRunLoopSource(pp), kCFRunLoopDefaultMode);
	IONotificationPortRef np = IONotificationPortCreate(0);
	io_iterator_t it = 0;
	if (np) {
		CFRunLoopAddSource(CFRunLoopGetCurrent(), IONotificationPortGetRunLoopSource(np), kCFRunLoopDefaultMode);
		if (IOServiceAddMatchingNotification(np, "IOServiceFirstMatch", IOServiceMatching("XPSSMC"), kextHere, np, &it) == 0)
			kextHere(np, it);                          /* takes the one that is there and arms the notification */
	}
	if (pthread_create(&th, 0, waitForEnd, &ends)) {
		fprintf(stderr, "xps-undervolt: no thread\n");
		return 1;
	}
	CFRunLoopRun();
	return 0;
}
