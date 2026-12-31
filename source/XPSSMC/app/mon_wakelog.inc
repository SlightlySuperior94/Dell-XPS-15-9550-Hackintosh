/* wake2 (17 Dec 2026; owner: on the render standby test the display sometimes does not wake and he has to
   force restart): one line per sleep / wake step in /Library/Logs/XPSSMC/wake.log, each written straight to disk
   (fsync), with the graphics set and the render standby state, so the last line before a forced restart shows how far
   the wake got. The extras make the file root:admin 664, so admin users write it; anyone else (or when it can't be
   written) uses ~/Library/Logs/XPSSMC/wake.log, and Collect Logs reads both. The kext
   keeps its own record of the same wakes (NVRAM xpssmc-wake, ioreg wake-stages: wake1), copied in at +10 s.
   Written only on sleep / wake notices: no timer, no polling; nothing touches a device. wake2b (builder review): the
   notice handlers only take the time and queue the step; the file, fsync, display state and kext read run on a serial
   background queue, so a sleep or wake is never held up by the disk. Each step is written and flushed (F_FULLFSYNC) by
   itself; the display state is asked on another queue and logged as its own line, so a hung WindowServer can't hold
   up the steps. */
extern mon_dq dispatch_queue_create(const char *label, void *attr);
extern long time(long *t);                       /* 1530l-e review: not declared elsewhere in the app */
extern int open(const char *path, int flags, ...);
extern long write(int fd, const void *buf, size_t n);
extern int fsync(int fd);
extern int close(int fd);
extern long lseek(int fd, long off, int whence);
extern int fcntl(int fd, int cmd, ...);
extern int ftruncate(int fd, long len);
extern int mkdir(const char *path, unsigned short mode);
struct wl_tm { int sec, min, hour, mday, mon, year, wday, yday, isdst; long gmtoff; char *zone; };
extern struct wl_tm *localtime_r(const long *t, struct wl_tm *r);
#define WL_WRONLY 0x0001                         /* Darwin <fcntl.h> */
#define WL_APPEND 0x0008
#define WL_CREAT  0x0200
#define WL_MAX    (512 * 1024)                   /* then the file starts again (wake2b: no rename in a root folder) */
#define WL_FULLFSYNC 51                          /* Darwin F_FULLFSYNC: through the disk's own cache */
static char gWlSet[24];                          /* the graphics set this boot runs (NVRAM xpssmc-config "... graphics X") */
static const char *gWlRc6 = "?";
static const char *gWlLink = "?";                /* batline1: link power saving of the Wi-Fi card and card reader (boot-arg -itlwmaspm) */
static int wlOpen(char *path, size_t n) {
	snprintf(path, n, "/Library/Logs/XPSSMC/wake.log");
	int fd = open(path, WL_WRONLY | WL_APPEND | WL_CREAT, 0644);
	if (fd >= 0)
		return fd;
	const char *h = getenv("HOME");
	if (!h)
		return -1;
	char d[512];
	snprintf(d, sizeof d, "%s/Library/Logs/XPSSMC", h);
	mkdir(d, 0755);
	snprintf(path, n, "%s/wake.log", d);
	return open(path, WL_WRONLY | WL_APPEND | WL_CREAT, 0644);
}
static void wlBoot(void) {                       /* once at launch: neither changes without a restart */
	char ba[1024] = "";
	size_t bl = sizeof ba - 1;
	if (sysctlbyname("kern.bootargs", ba, &bl, 0, 0) == 0)
		gWlRc6 = strstr(ba, "forceRenderStandby=0") ? "off" : "on";
	if (bl)
		gWlLink = strstr(ba, "-itlwmaspm") ? "on" : "off";
	io_object_t o = IORegistryEntryFromPath(0, "IODeviceTree:/options");
	CFStringRef k = CFStringCreateWithCString(0, "xpssmc-config", kCFStringEncodingUTF8);
	CFTypeRef v = (o && k) ? IORegistryEntryCreateCFProperty(o, k, 0, 0) : 0;
	char c[160] = "";
	if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
		CFIndex l = CFDataGetLength((CFDataRef)v);
		if (l > (CFIndex)sizeof c - 1) l = sizeof c - 1;
		memcpy(c, CFDataGetBytePtr((CFDataRef)v), (size_t)l);
		c[l] = 0;
	} else if (v && CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, c, sizeof c, kCFStringEncodingUTF8);
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (o) IOObjectRelease(o);
	const char *g = strstr(c, "graphics ");
	snprintf(gWlSet, sizeof gWlSet, "%s", g ? g + 9 : "?");
	for (char *p = gWlSet; *p; p++)
		if (*p == ' ') { *p = 0; break; }
}
typedef struct { long t; int kext; char step[64], more[224]; } WlJob;
static void wlWrite(const WlJob *j) {            /* on the wake log queue only */
	if (!gWlSet[0])
		wlBoot();
	char path[600], line[720], ts[24] = "?";
	int fd = wlOpen(path, sizeof path);
	if (fd < 0)
		return;
	if (lseek(fd, 0, 2) > WL_MAX)                 /* SEEK_END */
		ftruncate(fd, 0);
	struct wl_tm tm;
	if (localtime_r(&j->t, &tm))
		snprintf(ts, sizeof ts, "%04d-%02d-%02d %02d:%02d:%02d", tm.year + 1900, tm.mon + 1, tm.mday, tm.hour, tm.min, tm.sec);
	int n = snprintf(line, sizeof line, "%s %s | graphics %s, render standby %s%s%s\n", ts, j->step, gWlSet, gWlRc6,
		j->more[0] ? " | " : "", j->more);
	if (n > 0)
		write(fd, line, (size_t)(n < (int)sizeof line ? n : (int)sizeof line - 1));
	if (fcntl(fd, WL_FULLFSYNC) != 0)
		fsync(fd);
	close(fd);
}
static void wlKextRead(char *m, size_t mn) {      /* on the wake log queue: the kext's own stages for the newest wake */
	io_object_t s = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
	CFStringRef k = CFStringCreateWithCString(0, "wake-stages", kCFStringEncodingUTF8);
	CFTypeRef v = (s && k) ? IORegistryEntryCreateCFProperty(s, k, 0, 0) : 0;
	char b[1024] = "";                       /* log1: the kext's record is up to 767 bytes */
	if (v && CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8);
	else if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
		CFIndex l = CFDataGetLength((CFDataRef)v);
		if (l > (CFIndex)sizeof b - 1) l = sizeof b - 1;
		memcpy(b, CFDataGetBytePtr((CFDataRef)v), (size_t)l);
		b[l] = 0;
	}
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (s) IOObjectRelease(s);
	const char *w = 0;                         /* the newest wake's entry: from its last "W#" on */
	for (const char *p = strstr(b, "W#"); p; p = strstr(p + 2, "W#"))
		w = p;
	snprintf(m, mn, "kext: %.200s", w ? w : b[0] ? b : "(no wake-stages: XPSSMC older than 1.4.11?)");
}
/* batline1 (asked by the logs thread, 25 Dec: about 20 W lie outside the processor, which part follows what?): the 10 minute
   battery line also carries the backlight, whether the Thunderbolt chip is powered and whether link power saving is on.
   Read here, when the line is written and on this queue; no timer of its own. kext 2 = this job. */
static void wlBatRead(char *m, size_t mn) {
	size_t u = strlen(m);                        /* "backlight 40 %" from the main thread, or empty */
	io_object_t s = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
	CFStringRef k = CFStringCreateWithCString(0, "tb-state", kCFStringEncodingUTF8);
	CFTypeRef v = (s && k) ? IORegistryEntryCreateCFProperty(s, k, 0, 0) : 0;
	if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
		int n[2] = {-1, -1};
		const char *key[2] = {"nhi", "ridge-bridges"};
		for (int i = 0; i < 2; i++) {
			CFStringRef q = CFStringCreateWithCString(0, key[i], kCFStringEncodingUTF8);
			CFTypeRef x = q ? CFDictionaryGetValue((CFDictionaryRef)v, q) : 0;
			if (x && CFGetTypeID(x) == CFNumberGetTypeID())
				CFNumberGetValue((CFNumberRef)x, kCFNumberSInt32Type, &n[i]);
			if (q) CFRelease(q);
		}
		if (n[0] >= 0 && u < mn)
			u += (size_t)snprintf(m + u, mn - u, "%sThunderbolt chip %s", u ? ", " : "", n[0] > 0 || n[1] > 0 ? "on" : "off");
	}
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (s) IOObjectRelease(s);
	if (!gWlSet[0])
		wlBoot();
	if (u < mn)
		snprintf(m + u, mn - u, "%slink power saving %s", u ? ", " : "", gWlLink);
}
static void wlJob(void *ctx) {
	WlJob *j = ctx;
	if (j->kext == 2)
		wlBatRead(j->more, sizeof j->more);
	else if (j->kext)
		wlKextRead(j->more, sizeof j->more);
	wlWrite(j);
	free(j);
}
static mon_dq gWlQ;
static void wlPushBat(long t, const char *step, int bright) {
	WlJob *j = gWlQ ? calloc(1, sizeof *j) : 0;
	if (!j)
		return;
	j->t = t;
	j->kext = 2;
	snprintf(j->step, sizeof j->step, "%s", step);
	if (bright >= 0 && bright <= 100)
		snprintf(j->more, sizeof j->more, "backlight %d %%", bright);
	dispatch_async_f(gWlQ, j, wlJob);
}
static void wlPush(long t, int kext, const char *step) {
	WlJob *j = gWlQ ? calloc(1, sizeof *j) : 0;
	if (!j)
		return;
	j->t = t;
	j->kext = kext;
	snprintf(j->step, sizeof j->step, "%s", step);
	dispatch_async_f(gWlQ, j, wlJob);
}
static void wlDisp(void *ctx) {                  /* on a global queue: if WindowServer hangs, only this job waits */
	WlJob *j = ctx;
	int da = displayAsleep();
	char st[64];
	snprintf(st, sizeof st, "  display %s (%.30s)", da == 1 ? "asleep" : da == 0 ? "on" : "?", j->step);
	wlPush(time(0), 0, st);
	free(j);
}
static void wlQueue(const char *step, int kext) { /* main thread: the time now, the rest later */
	if (!gWlQ)
		gWlQ = dispatch_queue_create("org.xpssmc.wakelog", 0);   /* serial: lines stay in order */
	long t = time(0);
	wlPush(t, kext, step);
	WlJob *d = gWlQ && !kext ? calloc(1, sizeof *d) : 0;
	if (d) {
		snprintf(d->step, sizeof d->step, "%s", step);
		dispatch_async_f(dispatch_get_global_queue(0, 0), d, wlDisp);
	}
}
static void wlog(const char *step, const char *more) { (void)more; if (xpsLogOn()) wlQueue(step, 0); }   /* quiet1 */
static void wlKext(void) { if (xpsLogOn()) wlQueue("wake +10 s", 1); }
