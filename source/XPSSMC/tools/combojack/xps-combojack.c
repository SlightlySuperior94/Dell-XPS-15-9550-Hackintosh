/*
 * xps-combojack - the Dell XPS 15 9550 headphone / headset jack (Realtek ALC298, sold by Dell as ALC3266)
 *
 * xps-cj1 (10 Dec 2026, owner
 *).
 *
 * What the hardware does and why a helper is needed:
 *  - The jack is one 4-contact combo jack. Node 0x21 is the headphone output (its own plug detect). The headset
 *    microphone ring arrives on node 0x18, which has no plug detect of its own (Linux: ALC298_FIXUP_DELL1_MIC_NO_PRESENCE
 *    sets 0x18 = 0x01a1913c "headset mic without its own jack detect").
 *  - Which ring carries the microphone (CTIA: Apple, Samsung, Google, most headsets since ~2012; OMTP: older Nokia,
 *    Sony Ericsson, some Chinese sets) is switched INSIDE the codec by Realtek's vendor registers (COEF on node 0x20).
 *    AppleHDA knows nothing about them; Linux runs Realtek's own sequence (sound/hda/codecs/realtek/realtek.c:
 *    alc_headset_mode_unplugged / _default / _ctia / _omtp and alc_determine_headset_type, case 0x10ec0298,
 *    Kailang Yang, Realtek). This helper runs the same sequence, word for word, through AppleALC's verb user client
 *    (alc-verbs = 1 in the config; ALCUserClientProvider, IOConnectCallScalarMethod selector 0).
 *  - XPS 9560 owners found that node 0x18 left floating distorts the headphones; 0x18 = IN + VREF 80 % removes it
 *    (tonymacx86, XPS 9560 ALC3266 thread). It is also the bias a headset microphone needs. Set on every plug.
 *  - Codec dumps of the 9550 (kernel bug 109841) show 0x21 losing its pin control and plug events after a D3 cycle,
 *    so everything is applied again after every wake.
 *  - AppleALC layout 16 (Dell Precision 5520, same ALC3266 board family) is layout 28 plus a second input engine for
 *    node 0x18 (ADC 0x08 via mux 0x23): the jack microphone. macOS lists it as a built-in input next to the internal
 *    microphone; this helper makes it the default input while a headset is in and gives the internal one back after.
 *  - Inline buttons: the ALC298 has no button decoder (Linux enables one only on ALC215/225/230/236/256/257/285/287/
 *    289/295/299 via COEF 0x48/0x49). A headset button shorts the microphone ring through 0 / ~240 / ~470 ohm; the
 *    codec's headset comparators (COEF 0x50) and node 0x18's sense see that. While a headset with buttons is in (and
 *    only then), the helper reads those two registers 25 times a second and turns a press into an event: one click =
 *    play / pause, two = next, three = previous (Apple's EarPods convention); the volume buttons are recognised once
 *    they have been learned (pane > Sound > Headphone Jack > Learn Buttons...). The XPSSMC menu bar app performs them.
 *
 * Power: no power assertions, no timers while nothing is plugged in (CoreAudio and the system power notifications
 * wake it), the button reader stops before every sleep. It never keeps the laptop awake.
 *
 * Files:  /Library/Application Support/XPSSMC/combojack.conf   settings (root:admin 0664; the pane writes it)
 *         /Library/Application Support/XPSSMC/combojack.state  what is plugged in now (0644; the pane shows it)
 *         /Library/Logs/XPSSMC/combojack.log                    log (Collect Logs takes it)
 * Notify: org.xpssmc.combojack.conf (pane -> here), org.xpssmc.combojack.state (here -> pane, menu app),
 *         org.xpssmc.combojack.button (here -> menu app; state = sequence << 8 | event)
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
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/sysctl.h>                           /* quiet1 */

#define CJ_VERSION "1.9"

/* ---------- CoreFoundation ---------- */
typedef const void *CFTypeRef;
typedef const struct __CFString *CFStringRef;
typedef const struct __CFAllocator *CFAllocatorRef;
typedef struct __CFDictionary *CFMutableDictionaryRef;
typedef const struct __CFDictionary *CFDictionaryRef;
typedef const struct __CFNumber *CFNumberRef;
typedef const struct __CFData *CFDataRef;
typedef struct __CFRunLoop *CFRunLoopRef;
typedef struct __CFRunLoopSource *CFRunLoopSourceRef;
typedef struct __CFRunLoopTimer *CFRunLoopTimerRef;
typedef double CFAbsoluteTime;
typedef double CFTimeInterval;
typedef long CFIndex;
typedef unsigned long CFOptionFlags;
typedef unsigned char Boolean;
typedef uint32_t CFStringEncoding;
typedef void (*CFRunLoopTimerCallBack)(CFRunLoopTimerRef timer, void *info);
extern const CFStringRef kCFRunLoopDefaultMode;
extern CFRunLoopRef CFRunLoopGetCurrent(void);
extern void CFRunLoopRun(void);
extern void CFRunLoopAddSource(CFRunLoopRef rl, CFRunLoopSourceRef source, CFStringRef mode);
extern CFRunLoopTimerRef CFRunLoopTimerCreate(CFAllocatorRef a, CFAbsoluteTime fire, CFTimeInterval interval,
	CFOptionFlags flags, CFIndex order, CFRunLoopTimerCallBack cb, void *ctx);
extern void CFRunLoopAddTimer(CFRunLoopRef rl, CFRunLoopTimerRef timer, CFStringRef mode);
extern void CFRunLoopTimerSetNextFireDate(CFRunLoopTimerRef timer, CFAbsoluteTime fireDate);
extern void CFRunLoopTimerInvalidate(CFRunLoopTimerRef timer);
extern CFAbsoluteTime CFAbsoluteTimeGetCurrent(void);
extern void CFRelease(CFTypeRef cf);
extern CFTypeRef CFRetain(CFTypeRef cf);
extern unsigned long CFGetTypeID(CFTypeRef cf);
extern unsigned long CFNumberGetTypeID(void);
extern unsigned long CFDataGetTypeID(void);
extern Boolean CFNumberGetValue(CFNumberRef number, CFIndex theType, void *valuePtr);
extern CFIndex CFDataGetLength(CFDataRef d);
extern const uint8_t *CFDataGetBytePtr(CFDataRef d);
extern CFStringRef CFStringCreateWithCString(CFAllocatorRef alloc, const char *cStr, CFStringEncoding encoding);
extern Boolean CFStringGetCString(CFStringRef s, char *buf, CFIndex size, CFStringEncoding encoding);
#define kCFStringEncodingUTF8 0x08000100
#define kCFNumberSInt32Type 3
#define CF_FOREVER 1.0e10

/* ---------- IOKit ---------- */
typedef uint32_t mach_port_t;
typedef mach_port_t io_object_t, io_service_t, io_iterator_t, io_connect_t, io_registry_entry_t;
typedef int kern_return_t;
typedef int IOReturn;
typedef struct IONotificationPort *IONotificationPortRef;
typedef void (*IOServiceMatchingCallback)(void *refcon, io_iterator_t iterator);
typedef void (*IOServiceInterestCallback)(void *refcon, io_service_t service, uint32_t messageType, void *messageArgument);
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern kern_return_t IOServiceGetMatchingServices(mach_port_t master, CFDictionaryRef matching, io_iterator_t *existing);
extern io_object_t IOIteratorNext(io_iterator_t it);
extern kern_return_t IOObjectRelease(io_object_t o);
extern kern_return_t IORegistryEntryGetParentEntry(io_registry_entry_t e, const char *plane, io_registry_entry_t *parent);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_registry_entry_t e, CFStringRef key, CFAllocatorRef a, uint32_t options);
extern CFTypeRef IORegistryEntrySearchCFProperty(io_registry_entry_t e, const char *plane, CFStringRef key,
	CFAllocatorRef a, uint32_t options);
extern kern_return_t IOServiceOpen(io_service_t service, mach_port_t owningTask, uint32_t type, io_connect_t *connect);
extern kern_return_t IOServiceClose(io_connect_t connect);
extern kern_return_t IOConnectCallScalarMethod(io_connect_t connection, uint32_t selector, const uint64_t *input,
	uint32_t inputCnt, uint64_t *output, uint32_t *outputCnt);
extern IONotificationPortRef IONotificationPortCreate(mach_port_t master);
extern CFRunLoopSourceRef IONotificationPortGetRunLoopSource(IONotificationPortRef notify);
extern kern_return_t IOServiceAddMatchingNotification(IONotificationPortRef notifyPort, const char *notificationType,
	CFDictionaryRef matching, IOServiceMatchingCallback callback, void *refCon, io_iterator_t *notification);
extern io_connect_t IORegisterForSystemPower(void *refcon, IONotificationPortRef *thePortRef,
	IOServiceInterestCallback callback, io_object_t *notifier);
extern IOReturn IOAllowPowerChange(io_connect_t kernelPort, intptr_t notificationID);
extern mach_port_t mach_task_self_;
#define mach_task_self() mach_task_self_
#define kIORegistryIterateRecursively 1
#define kIORegistryIterateParents 2
#define kIOMessageCanSystemSleep 0xe0000270
#define kIOMessageSystemWillSleep 0xe0000280
#define kIOMessageSystemWillPowerOn 0xe0000320
#define kIOMessageSystemHasPoweredOn 0xe0000300

/* ---------- CoreAudio (AudioHardware.h) ---------- */
typedef uint32_t AudioObjectID;
typedef int32_t OSStatus;
typedef struct { uint32_t mSelector, mScope, mElement; } AudioObjectPropertyAddress;
typedef OSStatus (*AudioObjectPropertyListenerProc)(AudioObjectID inObjectID, uint32_t inNumberAddresses,
	const AudioObjectPropertyAddress *inAddresses, void *inClientData);
extern OSStatus AudioObjectGetPropertyDataSize(AudioObjectID o, const AudioObjectPropertyAddress *a, uint32_t qsz,
	const void *q, uint32_t *size);
extern OSStatus AudioObjectGetPropertyData(AudioObjectID o, const AudioObjectPropertyAddress *a, uint32_t qsz,
	const void *q, uint32_t *size, void *data);
extern OSStatus AudioObjectSetPropertyData(AudioObjectID o, const AudioObjectPropertyAddress *a, uint32_t qsz,
	const void *q, uint32_t size, const void *data);
extern OSStatus AudioObjectAddPropertyListener(AudioObjectID o, const AudioObjectPropertyAddress *a,
	AudioObjectPropertyListenerProc l, void *client);
extern OSStatus AudioObjectRemovePropertyListener(AudioObjectID o, const AudioObjectPropertyAddress *a,
	AudioObjectPropertyListenerProc l, void *client);
extern Boolean AudioObjectHasProperty(AudioObjectID o, const AudioObjectPropertyAddress *a);
#define FCC(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define kAudioObjectSystemObject 1
#define kAudioObjectPropertyScopeGlobal FCC('g','l','o','b')
#define kAudioObjectPropertyScopeInput FCC('i','n','p','t')
#define kAudioObjectPropertyScopeOutput FCC('o','u','t','p')
#define kAudioObjectPropertyElementMain 0
#define kAudioHardwarePropertyDevices FCC('d','e','v','#')
#define kAudioHardwarePropertyDefaultInputDevice FCC('d','I','n',' ')
#define kAudioDevicePropertyTransportType FCC('t','r','a','n')
#define kAudioDeviceTransportTypeBuiltIn FCC('b','l','t','n')
#define kAudioDevicePropertyStreams FCC('s','t','m','#')
#define kAudioDevicePropertyJackIsConnected FCC('j','a','c','k')
#define kAudioDevicePropertyDataSource FCC('s','s','r','c')
#define kAudioDevicePropertyDataSources FCC('s','s','c','#')
#define kAudioDevicePropertyDeviceIsRunningSomewhere FCC('g','o','n','e')
#define kAudioObjectPropertyName FCC('l','n','a','m')
#define kAudioHardwarePropertyRunLoop FCC('r','n','l','p')

/* ---------- notify(3) ---------- */
extern uint32_t notify_post(const char *name);
extern uint32_t notify_register_check(const char *name, int *out_token);
extern uint32_t notify_set_state(int token, uint64_t state64);
typedef void (*notify_cb)(void);
/* notify_register_dispatch needs blocks; the run loop way: a mach port per name */
extern uint32_t notify_register_mach_port(const char *name, mach_port_t *notify_port, int flags, int *out_token);
typedef struct __CFMachPort *CFMachPortRef;
typedef struct { CFIndex version; void *info; const void *(*retain)(const void *); void (*release)(const void *);
	CFStringRef (*copyDescription)(const void *); } CFMachPortContext;
typedef void (*CFMachPortCallBack)(CFMachPortRef port, void *msg, CFIndex size, void *info);
extern CFMachPortRef CFMachPortCreateWithPort(CFAllocatorRef a, mach_port_t port, CFMachPortCallBack cb,
	CFMachPortContext *ctx, Boolean *shouldFree);
extern CFRunLoopSourceRef CFMachPortCreateRunLoopSource(CFAllocatorRef a, CFMachPortRef port, CFIndex order);

#define SUPPORT "/Library/Application Support/XPSSMC"
#define CONF SUPPORT "/combojack.conf"
#define STATE SUPPORT "/combojack.state"
#define LOGDIR "/Library/Logs/XPSSMC"
#define LOGF LOGDIR "/combojack.log"
#define N_CONF "org.xpssmc.combojack.conf"
#define N_STATE "org.xpssmc.combojack.state"
#define N_BTN "org.xpssmc.combojack.button"

/* button events for the menu app */
enum { EV_PLAY = 1, EV_NEXT = 2, EV_PREV = 3, EV_VOLUP = 4, EV_VOLDOWN = 5, EV_PLUGGED = 6, EV_UNPLUGGED = 7 };

/* ---------- log ---------- */
static FILE *gLog;
static int logOn(void) {                         /* quiet1: only on a Troubleshooting install (boot-arg -liludbgall) */
	static int on = -1;
	if (on < 0) {
		char ba[2048];
		size_t n = sizeof(ba) - 1;
		ba[0] = 0;
		if (sysctlbyname("kern.bootargs", ba, &n, NULL, 0))
			n = 0;
		ba[n < sizeof(ba) ? n : sizeof(ba) - 1] = 0;
		on = strstr(ba, "-liludbgall") != NULL;
	}
	return on;
}
static void logf_(const char *fmt, ...) {
	if (!logOn())
		return;
	char ts[32];
	time_t t = time(0);
	struct tm tmv;
	va_list ap;
	if (!gLog) {
		mkdir(LOGDIR, 0755);
		chmod(LOGDIR, 0755);                       /* cj4: an installer had made it 0700, so Collect Logs could not read it */
		struct stat st;
		if (stat(LOGF, &st) == 0 && st.st_size > 512 * 1024)
			rename(LOGF, LOGDIR "/combojack.log.1");      /* keep two small files */
		gLog = fopen(LOGF, "a");
		if (!gLog)
			return;
		chmod(LOGF, 0644);
	}
	localtime_r(&t, &tmv);
	strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
	fprintf(gLog, "%s ", ts);
	va_start(ap, fmt);
	vfprintf(gLog, fmt, ap);
	va_end(ap);
	fputc('\n', gLog);
	fflush(gLog);
}

static void msleep(int ms) { usleep((useconds_t)ms * 1000); }

/* ---------- settings ---------- */
typedef struct {
	char mode[16];         /* auto | headphones | ctia | omtp */
	int mic;               /* 1: the headset microphone becomes the input while plugged in */
	int buttons;           /* 1: read the inline buttons */
	int notice;            /* 1: the menu app shows what was plugged in */
	int learn;             /* 1: learn the buttons now (the pane sets it; cleared here) */
	char sig[3][24];       /* learned "src:value" for play, volume up, volume down */
} Conf;
static Conf gC;

static void confDefaults(Conf *c) {
	memset(c, 0, sizeof(*c));
	snprintf(c->mode, sizeof(c->mode), "auto");
	c->mic = 1;
	c->buttons = 1;
	c->notice = 1;
}
static int okBool(const char *e) { return (e[0] == '0' || e[0] == '1') && !e[1]; }
static int okSig(const char *e) {                  /* "c:" + 4 hex digits or "s:" + 8 hex digits, nothing else */
	size_t n = e[0] == 'c' ? 4 : e[0] == 's' ? 8 : 0;
	if (!n || e[1] != ':' || strlen(e + 2) != n)
		return 0;
	for (size_t i = 2; i < n + 2; i++)
		if (!strchr("0123456789abcdef", e[i]))
			return 0;
	return 1;
}
/* combojack.conf is written by administrators (root:admin 0664) and read here as root: plain data only - nothing in
   it is ever run, sourced or handed to a shell; each value is checked against the few it may have, the rest ignored */
static void confRead(void) {
	char line[160];
	int skip = 0;
	Conf c;
	confDefaults(&c);
	FILE *f = fopen(CONF, "r");
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			char *e = strchr(line, '='), *nl = strpbrk(line, "\r\n");
			int cut = skip;
			skip = !nl && !feof(f);                /* longer than the buffer: drop it and its rest */
			if (cut || skip)
				continue;
			if (nl)
				*nl = 0;
			if (!e)
				continue;
			*e++ = 0;
			if (!strcmp(line, "mode") && (!strcmp(e, "auto") || !strcmp(e, "headphones") || !strcmp(e, "ctia") || !strcmp(e, "omtp")))
				snprintf(c.mode, sizeof(c.mode), "%s", e);
			else if (!strcmp(line, "mic") && okBool(e)) c.mic = e[0] == '1';
			else if (!strcmp(line, "buttons") && okBool(e)) c.buttons = e[0] == '1';
			else if (!strcmp(line, "notice") && okBool(e)) c.notice = e[0] == '1';
			else if (!strcmp(line, "learn") && okBool(e)) c.learn = e[0] == '1';
			else if (!strcmp(line, "sig.play") && okSig(e)) snprintf(c.sig[0], sizeof(c.sig[0]), "%s", e);
			else if (!strcmp(line, "sig.volup") && okSig(e)) snprintf(c.sig[1], sizeof(c.sig[1]), "%s", e);
			else if (!strcmp(line, "sig.voldown") && okSig(e)) snprintf(c.sig[2], sizeof(c.sig[2]), "%s", e);
		}
		fclose(f);
	}
	gC = c;
}
/* written in place (the folder is root's; the file is root:admin 0664 so the pane can write it too) */
static void confWrite(void) {
	FILE *f = fopen(CONF, "w");
	if (!f) {
		logf_("cannot write %s: %s", CONF, strerror(errno));
		return;
	}
	fprintf(f, "mode=%s\nmic=%d\nbuttons=%d\nnotice=%d\nlearn=%d\nsig.play=%s\nsig.volup=%s\nsig.voldown=%s\n",
		gC.mode, gC.mic, gC.buttons, gC.notice, gC.learn, gC.sig[0], gC.sig[1], gC.sig[2]);
	fclose(f);
	chown(CONF, 0, 80);                               /* group admin */
	chmod(CONF, 0664);
}

/* ---------- the codec, through AppleALC ---------- */
static io_connect_t gCodec;
static uint32_t gVendor, gSubsys;
static int gLayout = -1;
static int gIoHda;                                 /* cj11: 1 = the codec is reached through IOAudioHDA, not AppleALC */

static int numProp(io_registry_entry_t e, const char *key, int search, uint32_t *out) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = 0;
	int ok = 0;
	if (!k)
		return 0;
	v = search ? IORegistryEntrySearchCFProperty(e, "IOService", k, 0, kIORegistryIterateRecursively | kIORegistryIterateParents)
	           : IORegistryEntryCreateCFProperty(e, k, 0, 0);
	CFRelease(k);
	if (!v)
		return 0;
	if (CFGetTypeID(v) == CFNumberGetTypeID()) {
		int32_t n = 0;
		ok = CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &n);
		*out = (uint32_t)n;
	} else if (CFGetTypeID(v) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)v) >= 4) {
		const uint8_t *b = CFDataGetBytePtr((CFDataRef)v);
		*out = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
		ok = 1;
	}
	CFRelease(v);
	return ok;
}

/* nid, verb, param -> response (0xFFFFFFFF when the codec is not reachable). 12-bit verbs (0x7xx / 0xFxx) take an
   8-bit param; 4-bit verbs (0x3 amp, 0x4 coef, 0x5 coef index, 0xB amp get, 0xC coef get) a 16-bit one. */
static uint32_t verb(int nid, int v, int param) {
	uint64_t in[3] = {(uint64_t)nid, (uint64_t)v, (uint64_t)param}, out = 0xFFFFFFFFu;
	uint32_t n = 1;
	if (!gCodec)
		return 0xFFFFFFFFu;
	if (IOConnectCallScalarMethod(gCodec, 0, in, 3, &out, &n) != 0)
		return 0xFFFFFFFFu;
	return (uint32_t)out;
}
#define V_SET_AMP 0x3
#define V_SET_COEF 0x4
#define V_SET_COEF_INDEX 0x5
#define V_GET_AMP 0xB
#define V_GET_COEF 0xC
#define V_SET_POWER 0x705
#define V_SET_PINCTL 0x707
#define V_GET_POWER 0xF05
#define V_GET_PINCTL 0xF07
#define V_GET_SENSE 0xF09
#define V_GET_UNSOL 0xF08
#define V_GET_CONN 0xF02
#define V_GET_PARAM 0xF00
#define NID_HPMIX 0x0c
#define NID_AAMIX 0x0b
#define NID_SPK 0x17
#define V_SET_PIN_SENSE 0x709                     /* "execute pin sense" (needed where the pin wants a trigger) */
#define NID_COEF 0x20
#define NID_HP 0x21
#define NID_HSMIC 0x18
#define NID_AFG 0x01

static uint32_t coefGet(int idx) {
	verb(NID_COEF, V_SET_COEF_INDEX, idx);
	return verb(NID_COEF, V_GET_COEF, 0) & 0xFFFF;
}
static void coefSet(int idx, int val) {
	verb(NID_COEF, V_SET_COEF_INDEX, idx);
	verb(NID_COEF, V_SET_COEF, val & 0xFFFF);
}
static void coefUpd(int idx, int mask, int bits) {
	uint32_t v = coefGet(idx);
	coefSet(idx, (int)((v & ~(uint32_t)mask) | (uint32_t)bits));
}


/* Linux alc_headset_mode_* / alc_determine_headset_type, case 0x10ec0298 (coef0298 + coef0288 tables) */
static void hsUnplugged(void) {
	coefUpd(0x19, 0x1300, 0x0300);
	coefUpd(0x4f, 0xfcc0, 0xc400);
	coefUpd(0x50, 0x2000, 0x2000);
	coefUpd(0x56, 0x0006, 0x0006);
	coefUpd(0x66, 0x0008, 0);
	coefUpd(0x67, 0x2000, 0);
}
static void hsHeadphones(void) {                    /* alc_headset_mode_default */
	coefUpd(0x4f, 0xfcc0, 0xc400);
	coefUpd(0x50, 0x2000, 0x2000);
	coefUpd(0x56, 0x0006, 0x0006);
	coefUpd(0x66, 0x0008, 0);
	coefUpd(0x67, 0x2000, 0);
}
static void hsCtia(void) {
	uint32_t v = coefGet(0x50);
	coefUpd(0x8e, 0x0070, (v & (1u << 12)) ? 0x0020 : 0x0010);
	coefUpd(0x4f, 0xfcc0, 0xd400);
	msleep(300);
}
static void hsOmtp(void) {
	coefUpd(0x8e, 0x0070, 0x0010);                 /* headset output enable */
	coefUpd(0x4f, 0xfcc0, 0xe400);
	msleep(300);
}
static AudioObjectID gOut;
static int outPlaying(void);                       /* cj10 */
/* returns 1 CTIA, 0 OMTP; raw readings for the log. The headphone pin is muted and switched off for the ~0.7 s it
   takes (as Linux does), and its own amp and pin settings are put back after, so AppleHDA's state is kept. */
static int hsDetect(uint32_t *r1, uint32_t *r2) {
	uint32_t ampL = verb(NID_HP, V_GET_AMP, 0xA000), ampR = verb(NID_HP, V_GET_AMP, 0x8000);
	uint32_t pin = verb(NID_HP, V_GET_PINCTL, 0);
	verb(NID_HP, V_SET_AMP, 0xB080);               /* AMP_OUT_MUTE */
	msleep(100);
	verb(NID_HP, V_SET_PINCTL, 0);
	msleep(200);
	uint32_t v = coefGet(0x50);
	*r1 = v;
	coefUpd(0x8e, 0x0070, (v & (1u << 12)) ? 0x0020 : 0x0010);
	coefUpd(0x4f, 0xfcc0, 0xd400);                 /* check type */
	msleep(350);
	v = coefGet(0x50);
	*r2 = v;
	int ctia = (v & 0x0070) == 0x0070;
	coefUpd(0x50, 0x2000, 0x2000);
	coefUpd(0x56, 0x0006, 0x0006);
	coefUpd(0x66, 0x0008, 0);
	coefUpd(0x67, 0x2000, 0);
	coefUpd(0x19, 0x1300, 0x1300);
	verb(NID_HP, V_SET_PINCTL, (pin != 0xFFFFFFFFu && (pin & 0xC0)) ? (int)(pin & 0xFF) : 0xC0);
	msleep(75);
	if (ampL != 0xFFFFFFFFu && ampR != 0xFFFFFFFFu) {
		int clr = outPlaying() ? 0x7F : 0xFF;      /* cj10: sound started meanwhile: never restore an idle mute */
		verb(NID_HP, V_SET_AMP, 0xA000 | (int)(ampL & clr));
		verb(NID_HP, V_SET_AMP, 0x9000 | (int)(ampR & clr));
	} else
		verb(NID_HP, V_SET_AMP, 0xB000);           /* AMP_OUT_UNMUTE */
	return ctia;
}

/* cj11: IOAudioHDA 2.0.1 "XPS 1" (test add-on). Its controller shows IOAudioHDAJackClient = the codec's id once the codec
   is set up, and opens a root-only client for the few commands this helper sends (same selector and arguments). */
static int openIoHda(void) {
	io_iterator_t it = 0;
	io_service_t s;
	if (IOServiceGetMatchingServices(0, IOServiceMatching("IOAudioHDAController"), &it) != 0)
		return 0;
	while (!gCodec && (s = IOIteratorNext(it))) {
		uint32_t vid = 0;
		if (numProp(s, "IOAudioHDAJackClient", 0, &vid) && vid == 0x10EC0298) {
			int r = IOServiceOpen(s, mach_task_self(), 0x4A41434B, &gCodec);
			if (r != 0) {
				gCodec = 0;
				logf_("IOAudioHDA is there, but its headset client did not open (%#x)", (unsigned)r);
			}
		}
		IOObjectRelease(s);
	}
	IOObjectRelease(it);
	if (gCodec) {
		gIoHda = 1;
		gVendor = 0x10EC0298;
		logf_("codec: Realtek ALC298 (%#x) through IOAudioHDA", gVendor);
	}
	return gCodec != 0;
}
static int openCodec(void) {
	io_iterator_t it = 0;
	io_service_t s;
	if (gCodec)
		return 1;
	if (IOServiceGetMatchingServices(0, IOServiceMatching("ALCUserClientProvider"), &it) != 0)
		return 0;
	while (!gCodec && (s = IOIteratorNext(it))) {
		io_registry_entry_t codec = 0;
		uint32_t vid = 0, sub = 0, lay = 0;
		if (IORegistryEntryGetParentEntry(s, "IOService", &codec) == 0) {
			numProp(codec, "IOHDACodecVendorID", 0, &vid);
			numProp(codec, "IOHDACodecFunctionSubsystemID", 1, &sub);   /* its function group, below it */
			IOObjectRelease(codec);
		}
		if (numProp(s, "alc-layout-id", 1, &lay))
			gLayout = (int)lay;
		if (vid == 0x10EC0298 && IOServiceOpen(s, mach_task_self(), 0, &gCodec) == 0) {
			gVendor = vid;
			gSubsys = sub;
		} else
			gCodec = 0;
		IOObjectRelease(s);
	}
	IOObjectRelease(it);
	if (!gCodec)                                   /* cj11: the other sound driver, our build of it */
		return openIoHda();
	if (gCodec)
		logf_("codec: Realtek ALC298 (%#x), subsystem %#x, AppleALC layout %d%s", gVendor, gSubsys, gLayout,
			gLayout == 16 ? "" : gLayout == 99 ? " (speaker bass)" : " - the jack microphone needs layout 16 or 99 (Install XPS EFI sets it)");
	return gCodec != 0;
}

/* ---------- CoreAudio: built-in inputs ---------- */
static uint32_t prop32(AudioObjectID o, uint32_t sel, uint32_t scope, uint32_t dflt) {
	AudioObjectPropertyAddress a = {sel, scope, kAudioObjectPropertyElementMain};
	uint32_t v = dflt, n = sizeof(v);
	if (!AudioObjectHasProperty(o, &a) || AudioObjectGetPropertyData(o, &a, 0, 0, &n, &v) != 0)
		return dflt;
	return v;
}
static int streams(AudioObjectID d, uint32_t scope) {
	AudioObjectPropertyAddress a = {kAudioDevicePropertyStreams, scope, kAudioObjectPropertyElementMain};
	uint32_t n = 0;
	if (AudioObjectGetPropertyDataSize(d, &a, 0, 0, &n) != 0)
		return 0;
	return (int)(n / sizeof(AudioObjectID));
}
static int devices(AudioObjectID *out, int max) {
	AudioObjectPropertyAddress a = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
	uint32_t n = (uint32_t)(max * sizeof(AudioObjectID));
	if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, 0, &n, out) != 0)
		return 0;
	return (int)(n / sizeof(AudioObjectID));
}
static void devName(AudioObjectID d, char *b, size_t sz) {
	AudioObjectPropertyAddress a = {kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
	CFStringRef s = 0;
	uint32_t n = sizeof(s);
	b[0] = 0;
	if (AudioObjectGetPropertyData(d, &a, 0, 0, &n, &s) == 0 && s) {
		CFStringGetCString(s, b, (CFIndex)sz, kCFStringEncodingUTF8);
		CFRelease(s);
	}
}
/* the built-in output (the one with the headphone jack) and the two built-in inputs: the internal microphone (data
   source 'imic') and the jack one (any other built-in input: layout 16's second engine) */
static AudioObjectID gOut, gInInt, gInJack;
static AudioObjectID gOut2;                        /* cj11: IOAudioHDA has one device per output; this is the other one */
static void findDevices(void) {
	AudioObjectID d[64];
	int n = devices(d, 64);
	gOut = gInInt = gInJack = gOut2 = 0;
	for (int i = 0; i < n; i++) {
		if (prop32(d[i], kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, 0) != kAudioDeviceTransportTypeBuiltIn)
			continue;
		if (streams(d[i], kAudioObjectPropertyScopeOutput) > 0) {
			if (!gOut)
				gOut = d[i];
			else if (gIoHda && !gOut2)
				gOut2 = d[i];
		}
		if (gIoHda) {                              /* cj11: one input with two sources (internal, jack) */
			if (!gInInt && streams(d[i], kAudioObjectPropertyScopeInput) > 0)
				gInInt = gInJack = d[i];
			continue;
		}
		if (streams(d[i], kAudioObjectPropertyScopeInput) > 0) {
			uint32_t src = prop32(d[i], kAudioDevicePropertyDataSource, kAudioObjectPropertyScopeInput, 0);
			char nm[96];
			devName(d[i], nm, sizeof(nm));
			if (src == FCC('i','m','i','c') || (!gInInt && strstr(nm, "Internal")))
				gInInt = gInInt ? gInInt : d[i];
			else if (!gInJack)
				gInJack = d[i];
		}
	}
}
/* cj4: when the codec sees the plug but AppleHDA kept the speakers, pick its Headphones source ourselves */
static int gSetHdpn;
static int outSource(uint32_t want) {
	AudioObjectPropertyAddress a = {kAudioDevicePropertyDataSources, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
	uint32_t l[16], n = sizeof(l), ok = 0;
	if (!gOut || AudioObjectGetPropertyData(gOut, &a, 0, 0, &n, l) != 0)
		return -1;
	for (uint32_t i = 0; i < n / sizeof(uint32_t); i++)
		ok |= l[i] == want;
	if (!ok)
		return -2;
	a.mSelector = kAudioDevicePropertyDataSource;
	return (int)AudioObjectSetPropertyData(gOut, &a, 0, 0, sizeof(want), &want);
}
/* cj11: IOAudioHDA: the built-in input's source, 'emic' = the headset's microphone, 'imic' = the internal one */
static int inputSource(uint32_t want) {
	AudioObjectPropertyAddress a = {kAudioDevicePropertyDataSource, kAudioObjectPropertyScopeInput, kAudioObjectPropertyElementMain};
	if (!gInInt)
		return -1;
	if (prop32(gInInt, kAudioDevicePropertyDataSource, kAudioObjectPropertyScopeInput, 0) == want)
		return 0;
	return (int)AudioObjectSetPropertyData(gInInt, &a, 0, 0, sizeof(want), &want);
}
static AudioObjectID defaultInput(void) {
	return prop32(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal, 0);
}
static int setDefaultInput(AudioObjectID d) {
	AudioObjectPropertyAddress a = {kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
	return d ? (int)AudioObjectSetPropertyData(kAudioObjectSystemObject, &a, 0, 0, sizeof(d), &d) : -1;
}

#define kAudioDevicePropertyJackIsConnectedX FCC('j','a','c','k')
static int gCaLast = -2;
static uint32_t gSenseLast = 1;
/* cj4: presence read with the codec awake. In D3 the 0x21 sense read 0 in every log so far, plug or not, so the AFG
   goes to D0 for the reading (speaker pin off meanwhile: no click) and back to what AppleHDA had set. *d3 gets the
   reading as the codec was. */
static uint32_t gAfgLast;
static void later(double secs, int force);
/* cj8: sound running on any built-in device, or started / stopped in the last 3 s: hands off the codec's power */
static double gRunAt;
static int outPlaying(void) {                     /* cj10 */
	return (gOut && prop32(gOut, kAudioDevicePropertyDeviceIsRunningSomewhere, kAudioObjectPropertyScopeGlobal, 0) != 0) ||
		(gOut2 && prop32(gOut2, kAudioDevicePropertyDeviceIsRunningSomewhere, kAudioObjectPropertyScopeGlobal, 0) != 0);
}
static int codecBusy(void) {
	AudioObjectID d[4] = {gOut, gInInt, gInJack, gOut2};
	if (CFAbsoluteTimeGetCurrent() - gRunAt < 3.0)
		return 1;
	for (int i = 0; i < 4; i++)
		if (d[i] && prop32(d[i], kAudioDevicePropertyDeviceIsRunningSomewhere, kAudioObjectPropertyScopeGlobal, 0))
			return 1;
	return 0;
}
/* cj8: the reading as the codec is, never with a power change (CoreAudio is the plug source since cj5) */
static uint32_t hpSenseAwake(uint32_t *d3) {
	uint32_t afg = verb(NID_AFG, V_GET_POWER, 0);
	gAfgLast = afg;
	uint32_t s = (afg != 0xFFFFFFFFu && ((afg >> 4) & 0xF) == 0) ? verb(NID_HP, V_GET_SENSE, 0) : 0;
	if (d3)
		*d3 = s;
	return s;
}
static int senseIn(uint32_t s) {
	return s != 0xFFFFFFFFu && (s & 0x80000000u) != 0;
}
/* cj6: analog loopback (0x0b) off in the headphone mixer 0x0c and at 0x0b's own inputs. Returns how many were
   unmuted (0 = already quiet). Input amp get: 0xB, payload 0x2000 | index (left); set: 0x3, 0x7080 | index << 8. */
static int connList(int nid, int *out, int max) {
	uint32_t len = verb(nid, V_GET_PARAM, 0x0E);
	if (len == 0xFFFFFFFFu || (len & 0x80))      /* long form not used on this codec */
		return 0;
	int n = (int)(len & 0x7F);
	if (n > max)
		n = max;
	for (int i = 0; i < n; i += 4) {
		uint32_t r = verb(nid, V_GET_CONN, i);
		for (int j = 0; j < 4 && i + j < n; j++)
			out[i + j] = (int)((r >> (8 * j)) & 0xFF);
	}
	return n;
}
static int muteIn(int nid, int idx) {
	uint32_t l = verb(nid, 0xB, 0x2000 | idx), r = verb(nid, 0xB, idx);
	if (l == 0xFFFFFFFFu || ((l & 0x80) && (r & 0x80)))
		return 0;
	verb(nid, 0x3, 0x7080 | (idx << 8));
	return 1;
}
static int aamixOff(int log) {
	int c[16], n = connList(NID_HPMIX, c, 16), k = 0;
	for (int i = 0; i < n; i++)
		if (c[i] == NID_AAMIX)
			k += muteIn(NID_HPMIX, i);
	n = connList(NID_AAMIX, c, 16);
	for (int i = 0; i < n; i++)
		k += muteIn(NID_AAMIX, i);
	if (k && log)
		logf_("headphones: analog loopback muted at %d input%s (mic hiss off)", k, k > 1 ? "s" : "");
	return k;
}
/* -1 when CoreAudio has no jack state for the built-in output, else 0 / 1 */
static int caJack(uint32_t *srcOut) {
	uint32_t src = 0;
	int ca = -1;
	if (gOut && !gIoHda) {                         /* cj11: IOAudioHDA keeps the codec awake, its 0x21 sense is the plug */
		AudioObjectPropertyAddress a = {kAudioDevicePropertyJackIsConnectedX, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
		if (AudioObjectHasProperty(gOut, &a))
			ca = prop32(gOut, kAudioDevicePropertyJackIsConnectedX, kAudioObjectPropertyScopeOutput, 0) != 0;
		src = prop32(gOut, kAudioDevicePropertyDataSource, kAudioObjectPropertyScopeOutput, 0);
		if (src == FCC('h','d','p','n'))
			ca = 1;
		else if (ca < 0 && src == FCC('i','s','p','k'))
			ca = 0;
	}
	if (srcOut)
		*srcOut = src;
	return ca;
}
static void fcc(uint32_t v, char b[8]) {
	for (int i = 0; i < 4; i++) {
		char c = (char)(v >> (24 - 8 * i));
		b[i] = c >= 32 && c < 127 ? c : '?';
	}
	b[4] = 0;
}
static int gPlugged;                               /* -1 until the first look */
static int plugNow(int force) {
	uint32_t src = 0, s3 = 0, s = hpSenseAwake(&s3);
	if (gIoHda && gAfgLast == 0xFFFFFFFFu)         /* cj11: the codec does not answer (going to or from sleep) */
		return gPlugged;
	int ca = caJack(&src);
	int hw = senseIn(s);
	int p = ca > 0 || hw;                          /* cj4: either one seeing the plug is enough */
	if (force || ca != gCaLast || (s & 0x80000000u) != (gSenseLast & 0x80000000u)) {
		char f[8];
		fcc(src, f);
		logf_("plug check: CoreAudio %s (source %s), codec 0x21 sense %08x (as it was %08x, AFG %08x, unsol %02x) -> %s",
			ca < 0 ? "has no jack state" : ca ? "headphones" : "speakers", src ? f : "-", s, s3, gAfgLast,
			verb(NID_HP, V_GET_UNSOL, 0) & 0xFF, p ? "plugged" : "nothing");
	}
	gCaLast = ca;
	gSenseLast = s;
	return p;
}

/* ---------- state ---------- */
static int gPlugged = -1, gHeadset, gCtia, gSwitchedInput, gSeq;
static AudioObjectID gPrevInput;
static char gLearnMsg[120];
static int gNotifyBtn = -1;

static void stateWrite(void) {
	char tmp[] = SUPPORT "/.combojack.state.XXXXXX";
	int fd = mkstemp(tmp);
	if (fd < 0)
		return;
	FILE *f = fdopen(fd, "w");
	if (!f) {
		close(fd);
		return;
	}
	fprintf(f, "version=%s\nplugged=%d\nkind=%s\ntype=%s\nmic=%s\nbuttons=%s\nlayout=%d\nlearn=%s\nlearned=%d%d%d\ndriver=%s\n",
		CJ_VERSION, gPlugged > 0,
		gPlugged <= 0 ? "none" : gHeadset ? "headset" : "headphones",
		gPlugged <= 0 || !gHeadset ? "-" : gCtia ? "ctia" : "omtp",
		gSwitchedInput ? "jack" : gInJack ? "internal" : "nojack",
		gPlugged > 0 && gHeadset && gC.buttons ? "on" : "off", gLayout, gLearnMsg,
		gC.sig[0][0] != 0, gC.sig[1][0] != 0, gC.sig[2][0] != 0, !gCodec ? "none" : gIoHda ? "iohda" : "alc");
	fclose(f);
	chmod(tmp, 0644);
	rename(tmp, STATE);
	notify_post(N_STATE);
}
static void sendEvent(int ev) {
	if (gNotifyBtn < 0 && notify_register_check(N_BTN, &gNotifyBtn) != 0)
		gNotifyBtn = -1;
	gSeq = (gSeq + 1) & 0xFFFFFF;
	if (gNotifyBtn >= 0)
		notify_set_state(gNotifyBtn, (uint64_t)gSeq << 8 | (uint64_t)ev);
	notify_post(N_BTN);
}

/* ---------- inline buttons ---------- */
#define TICK 0.04                                  /* 25 reads a second around a press */
#define IDLE_TICK 0.1                              /* 10 a second after 5 s of quiet: a quick tap (~100 ms) still */
#define QUIET 5.0                                  /* lands on at least one reading, which brings back TICK */
static double gActiveAt;
static CFRunLoopTimerRef gBtnTimer;
static double gSettleUntil, gAfgCheck;
static uint32_t gBase[2];                          /* idle readings: COEF 0x50, 0x18 sense */
static int gBaseN, gDiffN, gSameN, gDown, gClicks, gHeldFired;
static uint32_t gPressVal[2];
static double gDownAt, gUpAt, gRepeatAt;
static int gLearnStep;                             /* 1 play, 2 volume up, 3 volume down; 0 not learning */
static double gLearnUntil;

static void sample(uint32_t v[2]) {
	v[0] = coefGet(0x50);
	v[1] = verb(NID_HSMIC, V_GET_SENSE, 0);
}
static void sigOf(const uint32_t v[2], char *b, size_t sz) {
	if (v[0] != gBase[0])
		snprintf(b, sz, "c:%04x", v[0] & 0xFFFF);
	else
		snprintf(b, sz, "s:%08x", v[1]);
}
static int sigMatch(const uint32_t v[2]) {
	char s[24];
	sigOf(v, s, sizeof(s));
	for (int i = 0; i < 3; i++)
		if (gC.sig[i][0] && !strcmp(gC.sig[i], s))
			return i;
	return -1;
}
static void learnNext(void) {
	static const char *what[3] = {"Press the middle (play) button once", "Press the volume up (+) button once",
		"Press the volume down (\xE2\x88\x92) button once"};
	if (gLearnStep >= 3) {
		gLearnStep = 0;
		snprintf(gLearnMsg, sizeof(gLearnMsg), "done");
		gC.learn = 0;
		confWrite();
	} else {
		gLearnStep++;
		gLearnUntil = CFAbsoluteTimeGetCurrent() + 10.0;
		snprintf(gLearnMsg, sizeof(gLearnMsg), "%s", what[gLearnStep - 1]);
	}
	stateWrite();
}
static void pressEnded(double now) {
	double len = now - gDownAt;
	int m = sigMatch(gPressVal);
	char s[24];
	sigOf(gPressVal, s, sizeof(s));
	if (gLearnStep) {
		snprintf(gC.sig[gLearnStep - 1], sizeof(gC.sig[0]), "%s", s);
		logf_("learn: button %d = %s (%.2f s)", gLearnStep, s, len);
		learnNext();
		return;
	}
	if (gHeldFired)
		return;
	if (m == 1 || m == 2) {                        /* a learned volume button: one step */
		sendEvent(m == 1 ? EV_VOLUP : EV_VOLDOWN);
		logf_("button: volume %s (%s)", m == 1 ? "up" : "down", s);
		return;
	}
	if (len > 1.2) {                               /* a long hold of the middle button (Siri on a Mac): nothing here */
		logf_("button: middle held %.1f s (%s), ignored", len, s);
		return;
	}
	gClicks++;
	gUpAt = now;
}
static void btnTick1(double now);
extern void CFRunLoopTimerSetTolerance(CFRunLoopTimerRef timer, CFTimeInterval tolerance) __attribute__((weak_import));
static void btnTick(CFRunLoopTimerRef t, void *info) {
	double now = CFAbsoluteTimeGetCurrent();
	btnTick1(now);
	if (gDown || gClicks || gLearnStep || gBaseN < 6 || now < gSettleUntil)
		gActiveAt = now;
	double next = now - gActiveAt < QUIET ? TICK : IDLE_TICK;
	if (CFRunLoopTimerSetTolerance)                /* 10.9+: lets macOS line the idle wakes up with others */
		CFRunLoopTimerSetTolerance(t, next < IDLE_TICK ? 0.0 : 0.02);
	CFRunLoopTimerSetNextFireDate(t, now + next);
}
static void btnTick1(double now) {
	uint32_t v[2];
	if (now < gSettleUntil)
		return;
	if (now >= gAfgCheck) {                        /* AppleHDA puts the codec to sleep when nothing plays: the */
		gAfgCheck = now + 2.0;                     /* microphone bias (and with it the buttons) needs it awake */
		uint32_t ps = verb(NID_AFG, V_GET_POWER, 0);
		if (ps != 0xFFFFFFFFu && ((ps >> 4) & 0xF) != 0 && !codecBusy()) {   /* cj8 */
			verb(NID_AFG, V_SET_POWER, 0);
			msleep(20);
			verb(NID_HSMIC, V_SET_PINCTL, 0x24);
			gSettleUntil = now + 0.3;
			gBaseN = 0;
			return;
		}
	}
	sample(v);
	if (v[0] == 0xFFFF && v[1] == 0xFFFFFFFFu)
		return;
	if (gBaseN < 6) {                              /* idle readings first */
		if (gBaseN && (v[0] != gBase[0] || v[1] != gBase[1]))
			gBaseN = 0;
		gBase[0] = v[0];
		gBase[1] = v[1];
		gBaseN++;
		if (gBaseN == 6)
			logf_("buttons: idle reading c:%04x s:%08x", gBase[0], gBase[1]);
		return;
	}
	int diff = v[0] != gBase[0] || (v[1] & 0x80000000u) != (gBase[1] & 0x80000000u);
	if (diff)
		gActiveAt = now;
	if (!gDown) {
		gDiffN = diff ? gDiffN + 1 : 0;
		if (gDiffN >= 2) {                         /* 80 ms: a press */
			gDown = 1;
			gHeldFired = 0;
			gDownAt = now - TICK;
			gRepeatAt = now + 0.6;
			gPressVal[0] = v[0];
			gPressVal[1] = v[1];
			gSameN = 0;
		} else if (gClicks && now - gUpAt > 0.45) { /* the click series ended */
			int ev = gClicks == 1 ? EV_PLAY : gClicks == 2 ? EV_NEXT : EV_PREV;
			logf_("button: %d click%s -> %s", gClicks, gClicks > 1 ? "s" : "", ev == EV_PLAY ? "play/pause" : ev == EV_NEXT ? "next" : "previous");
			sendEvent(ev);
			gClicks = 0;
		}
		if (gLearnStep && now > gLearnUntil) {
			logf_("learn: no press seen for button %d", gLearnStep);
			gC.sig[gLearnStep - 1][0] = 0;
			learnNext();
		}
		return;
	}
	gSameN = diff ? 0 : gSameN + 1;
	if (gSameN >= 2) {                             /* released */
		gDown = 0;
		gDiffN = 0;
		pressEnded(now);
		return;
	}
	if (now - gDownAt > 8.0) {                     /* not a button: the plug or the codec changed. New idle reading. */
		logf_("buttons: reading stayed at c:%04x s:%08x for 8 s, taken as the new idle reading", v[0], v[1]);
		gDown = 0;
		gDiffN = 0;
		gClicks = 0;
		gBaseN = 0;
		return;
	}
	int m = gLearnStep ? -1 : sigMatch(gPressVal);
	if ((m == 1 || m == 2) && now >= gRepeatAt) {  /* a volume button held: repeat */
		sendEvent(m == 1 ? EV_VOLUP : EV_VOLDOWN);
		gHeldFired = 1;
		gRepeatAt = now + 0.25;
	}
}
static void buttonsStop(void) {
	if (gBtnTimer) {
		CFRunLoopTimerSetNextFireDate(gBtnTimer, CF_FOREVER + CFAbsoluteTimeGetCurrent());
	}
	gDown = gClicks = 0;
	gBaseN = 0;
}
static void buttonsStart(void) {
	double now = CFAbsoluteTimeGetCurrent();
	if (!gBtnTimer) {
		gBtnTimer = CFRunLoopTimerCreate(0, now + 1.5, TICK, 0, 0, btnTick, 0);
		CFRunLoopAddTimer(CFRunLoopGetCurrent(), gBtnTimer, kCFRunLoopDefaultMode);
	} else
		CFRunLoopTimerSetNextFireDate(gBtnTimer, now + 1.5);
	gSettleUntil = now + 1.5;
	gAfgCheck = now + 2.0;
	gActiveAt = now;
	gBaseN = 0;
	gDown = gClicks = 0;
}

/* ---------- the plug ---------- */
static void watchRunning(void);
static void apply(int force) {
	if (!openCodec())
		return;
	findDevices();
	if (gIoHda)
		watchRunning();                            /* cj11: the Headphones device comes and goes with the plug */
	int p = plugNow(force);
	if (p < 0)                                     /* cj11: no answer yet; the 3 s watch looks again */
		return;
	if (p == gPlugged && !force)
		return;
	if (gIoHda && p > 0 && gPlugged > 0 && !(gHeadset && gC.mic))
		inputSource(FCC('i','m','i','c'));         /* cj11: the driver took the jack at a wake; the settings say internal */
	if (p > 0 && gPlugged > 0 && codecBusy()) {    /* cj10: never re-detect (0x21 muted ~0.7 s) under running sound */
		static double lastWait;
		double now = CFAbsoluteTimeGetCurrent();
		if (now - lastWait > 60.0) {
			logf_("headset setup again: waits until the sound stops");
			lastWait = now;
		}
		later(2.0, 1);
		return;
	}
	if (!p) {
		buttonsStop();
		hsUnplugged();
		verb(NID_HSMIC, V_SET_PINCTL, 0x20);       /* no bias with nothing in the jack */
		if (gSwitchedInput) {
			AudioObjectID back = gPrevInput && gPrevInput != gInJack ? gPrevInput : gInInt;
			int r = setDefaultInput(back);
			logf_("input back to %u (%d)", back, r);
		}
		gSwitchedInput = 0;
		if (gSetHdpn) {
			uint32_t src = 0;
			caJack(&src);
			if (src == FCC('h','d','p','n'))
				logf_("output back to the speakers (%d)", outSource(FCC('i','s','p','k')));
			gSetHdpn = 0;
		}
		int was = gPlugged > 0;
		if (was)
			sendEvent(EV_UNPLUGGED);
		gPlugged = 0;
		gHeadset = 0;
		if (was)
			logf_("unplugged");                    /* cj9: only on a real change, not on every re-check */
		stateWrite();
		return;
	}
	uint32_t afg = verb(NID_AFG, V_GET_POWER, 0);
	int wasD3 = afg != 0xFFFFFFFFu && ((afg >> 4) & 0xF) != 0;
	if (wasD3 && codecBusy()) {                    /* cj8: never change its power under a starting stream */
		logf_("plugged in: sound is starting or stopping, the headset setup waits");
		later(1.0, 1);
		return;
	}
	if (wasD3) {
		verb(NID_AFG, V_SET_POWER, 0);
		msleep(20);
	}
	uint32_t r1 = 0, r2 = 0;
	int ctia = 1, headset = 1;
	if (!strcmp(gC.mode, "headphones"))
		headset = 0;
	else if (!strcmp(gC.mode, "ctia"))
		ctia = 1;
	else if (!strcmp(gC.mode, "omtp"))
		ctia = 0;
	else
		ctia = hsDetect(&r1, &r2);
	if (!headset)
		hsHeadphones();
	else if (ctia)
		hsCtia();
	else
		hsOmtp();
	verb(NID_HSMIC, V_SET_PINCTL, 0x24);           /* IN + VREF 80 %: headset bias, and the 9560/9550 hiss fix */
	aamixOff(1);                                   /* cj6 */
	gHeadset = headset;
	gCtia = ctia;
	int wasPlugged = gPlugged > 0;
	gPlugged = 1;
	logf_("plugged in%s: %s%s (mode %s, COEF 0x50 %04x -> %04x, 0x18 sense %08x, pin 0x18 %02x)", force ? " (again)" : "",
		headset ? "headset " : "headphones", headset ? (ctia ? "CTIA" : "OMTP") : "", gC.mode, r1, r2,
		verb(NID_HSMIC, V_GET_SENSE, 0), verb(NID_HSMIC, V_GET_PINCTL, 0) & 0xFF);
	if (gIoHda) {                                  /* cj11: the driver follows the plug by itself; the settings decide */
		int want = headset && gC.mic, r = inputSource(want ? FCC('e','m','i','c') : FCC('i','m','i','c'));
		logf_("input source -> %s (%d)", want ? "headset microphone" : "internal microphone", r);
		if (!wasPlugged)
			gPrevInput = 0;
	}
	if (headset && gC.mic && gInJack) {
		AudioObjectID cur = defaultInput();
		if (cur != gInJack) {
			gPrevInput = cur;
			int r = setDefaultInput(gInJack);
			gSwitchedInput = r == 0;
			logf_("input -> jack microphone %u (%d), was %u", gInJack, r, cur);
		} else
			gSwitchedInput = gSwitchedInput || !wasPlugged;
	} else if (gSwitchedInput && (!headset || !gC.mic)) {
		setDefaultInput(gPrevInput && gPrevInput != gInJack ? gPrevInput : gInInt);
		gSwitchedInput = 0;
	}
	if (!gInJack && headset)
		logf_("no jack microphone input in CoreAudio (layout %d)", gLayout);
	if (headset && (gC.buttons || gC.learn))
		buttonsStart();
	else {
		buttonsStop();
		if (wasD3 && !codecBusy())
			verb(NID_AFG, V_SET_POWER, (afg & 0xF));   /* back to what AppleHDA had set (cj8: only if idle) */
	}
	if (!wasPlugged && gC.notice)
		sendEvent(EV_PLUGGED);
	stateWrite();
}

static CFRunLoopTimerRef gApplyTimer;
static int gForce;
static void applyTimer(CFRunLoopTimerRef t, void *info) {
	int f = gForce;
	gForce = 0;
	CFRunLoopTimerSetNextFireDate(t, CFAbsoluteTimeGetCurrent() + 3.0e7);
	apply(f);
}
static void later(double secs, int force) {
	gForce |= force;
	if (!gApplyTimer) {
		/* cj5: repeating (with a year-long interval) so it is never invalidated: a one-shot timer died after its first
		   fire and every later re-arm did nothing */
		gApplyTimer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + secs, 3.0e7, 0, 0, applyTimer, 0);
		CFRunLoopAddTimer(CFRunLoopGetCurrent(), gApplyTimer, kCFRunLoopDefaultMode);
	} else
		CFRunLoopTimerSetNextFireDate(gApplyTimer, CFAbsoluteTimeGetCurrent() + secs);
}

/* ---------- listeners ---------- */
static OSStatus audioChanged(AudioObjectID o, uint32_t n, const AudioObjectPropertyAddress *a, void *info) {
	int devs = 0;
	for (uint32_t i = 0; i < n; i++) {
		devs |= a[i].mSelector == kAudioHardwarePropertyDevices;
		if (a[i].mSelector != kAudioHardwarePropertyDevices) {
			char f[8];
			fcc(a[i].mSelector, f);
			logf_("CoreAudio: %s changed on device %u", f, o);
		}
	}
	later(devs ? 1.0 : 0.25, 0);                   /* let AppleHDA finish its own switch first; cj10: soft */
	return 0;
}
static OSStatus runChanged(AudioObjectID o, uint32_t n, const AudioObjectPropertyAddress *a, void *info) {
	gRunAt = CFAbsoluteTimeGetCurrent();           /* cj8 */
	return 0;
}
static AudioObjectID gRunWatched[4];
static void watchRunning(void) {
	AudioObjectPropertyAddress a = {kAudioDevicePropertyDeviceIsRunningSomewhere, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
	AudioObjectID d[4] = {gOut, gInInt, gInJack == gInInt ? 0 : gInJack, gOut2};
	for (int i = 0; i < 4; i++) {
		if (d[i] == gRunWatched[i])
			continue;
		if (gRunWatched[i])
			AudioObjectRemovePropertyListener(gRunWatched[i], &a, runChanged, 0);
		if (d[i])
			AudioObjectAddPropertyListener(d[i], &a, runChanged, 0);
		gRunWatched[i] = d[i];
	}
}
static AudioObjectID gWatched;
static void watchOutput(void) {
	static const uint32_t sel[2] = {kAudioDevicePropertyJackIsConnected, kAudioDevicePropertyDataSource};
	findDevices();
	watchRunning();
	if (gOut == gWatched)
		return;
	for (int i = 0; i < 2; i++) {
		AudioObjectPropertyAddress a = {sel[i], kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
		if (gWatched)
			AudioObjectRemovePropertyListener(gWatched, &a, audioChanged, 0);
		if (gOut && AudioObjectHasProperty(gOut, &a))
			AudioObjectAddPropertyListener(gOut, &a, audioChanged, 0);
	}
	gWatched = gOut;
	logf_("watching built-in output %u (inputs: internal %u, jack %u)", gOut, gInInt, gInJack);
}
static OSStatus devicesChanged(AudioObjectID o, uint32_t n, const AudioObjectPropertyAddress *a, void *info) {
	watchOutput();
	later(1.0, 0);                                 /* cj10: soft re-check: Music/AirPlay add devices on play */
	return 0;
}

static CFRunLoopTimerRef gWatch;
extern void CFRunLoopTimerSetTolerance(CFRunLoopTimerRef timer, CFTimeInterval tolerance) __attribute__((weak_import));
static void watchTick(CFRunLoopTimerRef t, void *info) {
	if (!gCodec)
		return;
	uint32_t s = hpSenseAwake(0);
	uint32_t src = 0;
	int ca = caJack(&src);
	if (gIoHda && gAfgLast == 0xFFFFFFFFu)
		return;
	int p = ca > 0 || senseIn(s);
	if (gIoHda && gPlugged < 0) {                  /* cj11: the first look found the codec not answering */
		later(0.1, 1);
		return;
	}
	if (gPlugged >= 0 && p != gPlugged) {
		logf_("watch: the jack changed without a CoreAudio event");
		later(0.1, 0);
		return;
	}
	uint32_t afg = verb(NID_AFG, V_GET_POWER, 0);
	if (CFAbsoluteTimeGetCurrent() - gRunAt < 3.0)
		return;                                    /* cj8: not while a stream is starting or stopping */
	if (gPlugged > 0 && afg != 0xFFFFFFFFu && ((afg >> 4) & 0xF) == 0 && aamixOff(0)) {   /* cj6: AppleHDA reset it */
		static double lastMix;
		double now = CFAbsoluteTimeGetCurrent();
		if (now - lastMix > 60.0) {
			logf_("watch: analog loopback was on again: muted");
			lastMix = now;
		}
	}
	if (gPlugged > 0 && gHeadset && afg != 0xFFFFFFFFu && ((afg >> 4) & 0xF) == 0) {   /* only while the codec is awake */
		uint32_t pc = verb(NID_HSMIC, V_GET_PINCTL, 0) & 0xFF;
		uint32_t c4f = coefGet(0x4f) & 0xfcc0;
		uint32_t want = gCtia ? 0xd400 : 0xe400;
		if (pc != 0x24 || c4f != want) {           /* the known type again: no new detection, no muting */
			static double lastLog;
			double now = CFAbsoluteTimeGetCurrent();
			if (now - lastLog > 60.0) {
				logf_("watch: headset settings were reset (pin 0x18 %02x, COEF 0x4f %04x): set again", pc, c4f);
				lastLog = now;
			}
			if (c4f != want) {
				if (gCtia)
					hsCtia();
				else
					hsOmtp();
			}
			verb(NID_HSMIC, V_SET_PINCTL, 0x24);
		}
	}
}
static void watchStart(void) {
	double now = CFAbsoluteTimeGetCurrent();
	if (!gWatch) {
		gWatch = CFRunLoopTimerCreate(0, now + 3.0, 3.0, 0, 0, watchTick, 0);
		if (CFRunLoopTimerSetTolerance)
			CFRunLoopTimerSetTolerance(gWatch, 1.0);
		CFRunLoopAddTimer(CFRunLoopGetCurrent(), gWatch, kCFRunLoopDefaultMode);
	} else
		CFRunLoopTimerSetNextFireDate(gWatch, now + 3.0);
}
static void watchStop(void) {
	if (gWatch)
		CFRunLoopTimerSetNextFireDate(gWatch, CF_FOREVER + CFAbsoluteTimeGetCurrent());
}

static io_connect_t gPM;
static void power(void *ref, io_service_t s, uint32_t msg, void *arg) {
	switch (msg) {
	case kIOMessageCanSystemSleep:
		IOAllowPowerChange(gPM, (intptr_t)arg);
		break;
	case kIOMessageSystemWillSleep:
		buttonsStop();                             /* nothing runs across the sleep */
		watchStop();
		IOAllowPowerChange(gPM, (intptr_t)arg);
		break;
	case kIOMessageSystemHasPoweredOn:             /* the codec lost its settings in D3: all again */
		later(2.0, 1);
		watchStart();
		break;
	}
}

static void confChanged(CFMachPortRef port, void *msg, CFIndex size, void *info) {
	char old[16];
	int oldLearn = gC.learn, oldButtons = gC.buttons;
	snprintf(old, sizeof(old), "%s", gC.mode);
	confRead();
	logf_("settings: mode %s, mic %d, buttons %d, notice %d, learn %d", gC.mode, gC.mic, gC.buttons, gC.notice, gC.learn);
	if (gC.learn && !oldLearn) {
		gLearnStep = 0;
		if (gPlugged > 0 && gHeadset) {
			buttonsStart();
			learnNext();
		} else {
			snprintf(gLearnMsg, sizeof(gLearnMsg), "Plug in the headset first");
			gC.learn = 0;
			confWrite();
			stateWrite();
		}
		return;
	}
	if (!gC.learn && oldLearn && gLearnStep) {     /* cancelled in the pane */
		gLearnStep = 0;
		gLearnMsg[0] = 0;
	}
	later(0.1, strcmp(old, gC.mode) != 0 || oldButtons != gC.buttons);
	stateWrite();
}
static void watchConf(void) {
	mach_port_t port = 0;
	int tok = 0;
	if (notify_register_mach_port(N_CONF, &port, 0, &tok) != 0)
		return;
	CFMachPortRef mp = CFMachPortCreateWithPort(0, port, confChanged, 0, 0);
	if (mp)
		CFRunLoopAddSource(CFRunLoopGetCurrent(), CFMachPortCreateRunLoopSource(0, mp, 0), kCFRunLoopDefaultMode);
}

static void codecAppeared(void *ref, io_iterator_t it) {
	io_object_t o;
	while ((o = IOIteratorNext(it)))
		IOObjectRelease(o);
	later(1.0, 1);
}

int main(int argc, char **argv) {
	if (argc > 1 && !strcmp(argv[1], "--version")) {
		printf("xps-combojack %s\n", CJ_VERSION);
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "--dump")) {   /* Collect Logs: the jack's registers now (reads only) */
		static const int coefs[] = {0x19, 0x46, 0x4f, 0x50, 0x56, 0x66, 0x67, 0x8e};
		gLog = stdout;
		if (!openCodec()) {
			printf("no way to the ALC298: no AppleALC verb client (alc-verbs missing, or AppleALC not loaded) and no headset "
				"client in IOAudioHDA (needs our build of it, and an administrator)\n");
			return 1;
		}
		printf("AFG power %08x, 0x21 unsolicited %02x\n", verb(NID_AFG, V_GET_POWER, 0), verb(NID_HP, V_GET_UNSOL, 0) & 0xFF);
		for (int n = 0x12; n <= 0x21; n++) {
			uint32_t pc = verb(n, V_GET_PINCTL, 0);
			if (pc == 0xFFFFFFFFu || (n > 0x1b && n < 0x21))
				continue;
			printf("node %#04x pin control %02x sense %08x\n", n, pc & 0xFF, verb(n, V_GET_SENSE, 0));
		}
		printf("node 0x21 amp L %02x R %02x, EAPD %02x\n", verb(NID_HP, V_GET_AMP, 0xA000) & 0xFF, verb(NID_HP, V_GET_AMP, 0x8000) & 0xFF,
			verb(NID_HP, 0xF0C, 0) & 0xFF);
		{   /* cj6: the headphone mixer and the loopback mixer, input by input (left amp; 80 = muted) */
			int c[16], m[2] = {NID_HPMIX, NID_AAMIX};
			for (int k = 0; k < 2; k++) {
				int n = connList(m[k], c, 16);
				printf("mixer %#04x inputs:", m[k]);
				for (int i = 0; i < n; i++)
					printf(" %#04x=%02x", c[i], verb(m[k], 0xB, 0x2000 | i) & 0xFF);
				printf("\n");
			}
		}
		for (unsigned i = 0; i < sizeof(coefs) / sizeof(coefs[0]); i++)
			printf("COEF %#04x = %04x\n", coefs[i], coefGet(coefs[i]));
		findDevices();
		{
			char a[96], b[96], c[96];
			devName(gOut, a, sizeof(a));
			devName(gInInt, b, sizeof(b));
			devName(gInJack, c, sizeof(c));
			printf("CoreAudio: output %u \"%s\", internal mic %u \"%s\", jack mic %u \"%s\", default input %u\n",
				gOut, a, gInInt, b, gInJack, c, defaultInput());
			uint32_t src = 0;
			char f[8];
			int ca = caJack(&src);
			fcc(src, f);
			uint32_t s3 = 0, s0 = hpSenseAwake(&s3);
			printf("CoreAudio jack: %s, output source %s; codec 0x21 sense as it was %08x, awake %08x\n",
				ca < 0 ? "no jack state" : ca ? "headphones in" : "nothing in", src ? f : "-", s3, s0);
		}
		return 0;
	}
	mkdir(SUPPORT, 0755);
	confRead();
	if (access(CONF, F_OK) != 0)
		confWrite();
	else {
		chown(CONF, 0, 80);
		chmod(CONF, 0664);
	}
	gC.learn = 0;                                  /* a learn left over from before a restart */
	logf_("xps-combojack %s started (mode %s, mic %d, buttons %d)", CJ_VERSION, gC.mode, gC.mic, gC.buttons);
	IONotificationPortRef np = IONotificationPortCreate(0);
	io_iterator_t it = 0;
	if (np) {
		CFRunLoopAddSource(CFRunLoopGetCurrent(), IONotificationPortGetRunLoopSource(np), kCFRunLoopDefaultMode);
		if (IOServiceAddMatchingNotification(np, "IOServiceFirstMatch", IOServiceMatching("ALCUserClientProvider"),
		    codecAppeared, 0, &it) == 0)
			codecAppeared(0, it);                  /* arms the notification */
		io_iterator_t ih = 0;                      /* cj11 */
		if (IOServiceAddMatchingNotification(np, "IOServiceFirstMatch", IOServiceMatching("IOAudioHDAController"),
		    codecAppeared, 0, &ih) == 0)
			codecAppeared(0, ih);
	}
	IONotificationPortRef pp = 0;
	io_object_t pn = 0;
	gPM = IORegisterForSystemPower(0, &pp, power, &pn);
	if (gPM && pp)
		CFRunLoopAddSource(CFRunLoopGetCurrent(), IONotificationPortGetRunLoopSource(pp), kCFRunLoopDefaultMode);
	{   /* CoreAudio calls the listeners on this run loop (not on its own threads) */
		AudioObjectPropertyAddress rl = {kAudioHardwarePropertyRunLoop, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
		CFRunLoopRef me = CFRunLoopGetCurrent();
		AudioObjectSetPropertyData(kAudioObjectSystemObject, &rl, 0, 0, sizeof(me), &me);
	}
	{
		AudioObjectPropertyAddress a = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
		AudioObjectAddPropertyListener(kAudioObjectSystemObject, &a, devicesChanged, 0);
	}
	watchOutput();
	watchConf();
	stateWrite();
	later(0.5, 1);
	watchStart();
	CFRunLoopRun();
	return 0;
}
