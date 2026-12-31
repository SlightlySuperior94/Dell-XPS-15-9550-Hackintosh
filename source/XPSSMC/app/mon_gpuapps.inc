/* mon_gpuapps.inc - which apps use the graphics chip, for the Graphics menu (owner, 31 Dec 2026
 *). Shared by all menu apps: plain C, IOKit and
 * CoreFoundation only, no AppKit, no timer, no program started, nothing needs root.
 *
 * Every program that uses the graphics chip has clients below the accelerator in the registry. What they say:
 *   accumulatedGPUTime    nanoseconds of work done for that client. Seen on macOS 26 (Intel HD 530). -> percent
 *   AppUsage              the same per program on Apple silicon (from public sources, not seen here)  -> percent
 *   IOUserClientCreator   only "pid 230, WindowServer". Seen on 10.9.5 (GeForce 9600M GT)             -> names, no amount
 *   nothing               seen on 10.4                                                                -> no list
 * The kind is found while running, never from the version.
 *
 * gpuaTake() does the reading (a few ms: call it on a worker, one at a time, and only while the menu is open);
 * gpuaNow() is the last finished answer, for the main thread. */
#ifndef MON_GPUAPPS_INC
#define MON_GPUAPPS_INC
extern int IORegistryEntryGetChildIterator(io_object_t entry, const char *plane, io_object_t *iterator);
extern void *dlsym(void *handle, const char *symbol);

#define GPUA_MAX 128
#define GPUA_TOP 5
enum { GPUA_NONE, GPUA_NAMES, GPUA_TIMES };
typedef struct { int pid, clients; long long ns; char who[24]; } GpuaPid;
typedef struct { int kind, n; double at; GpuaPid p[GPUA_MAX]; } GpuaSet;
typedef struct { char name[40]; int v10; } GpuaTop;       /* v10: percent of the time x 10, -1 not known */
typedef struct { int kind, ready, n; GpuaTop top[GPUA_TOP]; } GpuaAns;

static CFTypeRef gpuaProp(io_object_t e, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
	if (k) CFRelease(k);
	return v;
}
static long long gpuaNum(CFTypeRef v) {
	long long x = -1;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &x)) return -1;
	return x;
}
/* Apple silicon: AppUsage = ({"API"="Metal","accumulatedGPUTime"=...}) */
static long long gpuaUsage(io_object_t c) {
	CFTypeRef a = gpuaProp(c, "AppUsage");
	long long sum = -1;
	if (a && CFGetTypeID(a) == CFArrayGetTypeID())
		for (CFIndex i = 0, n = CFArrayGetCount((CFArrayRef)a); i < n; i++) {
			CFTypeRef d = CFArrayGetValueAtIndex((CFArrayRef)a, i);
			CFStringRef k = CFStringCreateWithCString(0, "accumulatedGPUTime", kCFStringEncodingUTF8);
			long long x = d && k && CFGetTypeID(d) == CFDictionaryGetTypeID() ? gpuaNum(CFDictionaryGetValue((CFDictionaryRef)d, k)) : -1;
			if (k) CFRelease(k);
			if (x >= 0) sum = (sum < 0 ? 0 : sum) + x;
		}
	if (a) CFRelease(a);
	return sum;
}
/* "pid 218, WindowServer" */
static int gpuaWho(const char *s, char *who, size_t n) {
	int pid = 0;
	if (strncmp(s, "pid ", 4)) return 0;
	for (s += 4; *s >= '0' && *s <= '9' && pid < 100000000; s++) pid = pid * 10 + (*s - '0');
	if (*s++ != ',') return 0;
	while (*s == ' ') s++;
	snprintf(who, n, "%s", s);
	return pid;
}
static void gpuaClient(GpuaSet *s, io_object_t c, int agx) {
	char t[96] = "", who[24];
	CFTypeRef v = gpuaProp(c, "IOUserClientCreator");
	int ok = v && CFGetTypeID(v) == CFStringGetTypeID() &&
		CFStringGetCString((CFStringRef)v, t, sizeof(t), kCFStringEncodingUTF8), pid, i;
	if (v) CFRelease(v);
	if (!ok || (pid = gpuaWho(t, who, sizeof(who))) <= 0) return;
	long long ns;
	if (agx) ns = gpuaUsage(c);
	else {
		v = gpuaProp(c, "accumulatedGPUTime");
		ns = gpuaNum(v);
		if (v) CFRelease(v);
	}
	if (ns >= 0) s->kind = GPUA_TIMES;
	else if (s->kind == GPUA_NONE) s->kind = GPUA_NAMES;
	for (i = 0; i < s->n && s->p[i].pid != pid; i++) ;
	if (i == s->n) {
		if (i >= GPUA_MAX) return;
		s->n++;
		s->p[i].pid = pid;
		s->p[i].clients = 0;
		s->p[i].ns = 0;
		snprintf(s->p[i].who, sizeof(s->p[i].who), "%s", who);
	}
	s->p[i].clients++;
	if (ns > 0) s->p[i].ns += ns;
}
static void gpuaRead(GpuaSet *s) {
	io_object_t it = 0, e, kids, c;
	s->kind = GPUA_NONE;
	s->n = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOAccelerator"), &it) == 0 && it) {
		while ((e = IOIteratorNext(it)) != 0) {
			kids = 0;
			if (IORegistryEntryGetChildIterator(e, "IOService", &kids) == 0 && kids) {
				int agx = IOObjectConformsTo(e, "AGXAccelerator");
				while ((c = IOIteratorNext(kids)) != 0) {
					gpuaClient(s, c, agx);
					IOObjectRelease(c);
				}
				IOObjectRelease(kids);
			}
			IOObjectRelease(e);
		}
		IOObjectRelease(it);
	}
	s->at = CFAbsoluteTimeGetCurrent();
}

/* ---- names people know: the app a helper belongs to, plain words for macOS's own ---- */
static void gpuaNice(const char *path, const char *who, char *o, size_t n) {
	static const struct { const char *is, *say; } own[] = {
		{"WindowServer", "Windows and desktop"}, {"loginwindow", "Login window"}, {"com.apple.WebKit", "Web pages"},
		{"VTDecoderXPCServ", "Video playback"}, {"VTEncoderXPCServ", "Video recording"},
		{"Acer5920GMonitor", "AspireSMC"}, {"XPSSMCMonitor", "XPSSMC"}, {"LegacySMCMonitor", "LegacySMC"}};
	for (unsigned i = 0; i < sizeof(own) / sizeof(own[0]); i++)
		if (!strncmp(who, own[i].is, strlen(own[i].is))) { snprintf(o, n, "%s", own[i].say); return; }
	const char *a = strstr(path, ".app/"), *b = a;             /* the outermost app */
	if (!a) {                                      /* a plain program or a service: its own file name */
		b = path + strlen(path);
		a = b;
	}
	while (b > path && b[-1] != '/') b--;
	if (a > b) snprintf(o, n, "%.*s", (int)(a - b), b);
	else snprintf(o, n, "%s", who);                 /* no path: the registry's own 16 letters */
}
static void gpuaName(int pid, const char *who, char *o, size_t n) {
	static int (*pathOf)(int, void *, uint32_t), looked;
	static char path[4096];
	if (!looked) {
		pathOf = (int (*)(int, void *, uint32_t))dlsym((void *)-2, "proc_pidpath");   /* sym-ok: 10.5+, NULL-tested below */
		looked = 1;
	}
	path[0] = 0;
	if (!pathOf || pathOf(pid, path, sizeof(path) - 1) <= 0) path[0] = 0;
	path[sizeof(path) - 1] = 0;
	gpuaNice(path, who, o, n);
}

/* ---- two looks -> the top five ---- */
static GpuaSet gpuaSet[2];
static GpuaAns gpuaAns[2];
static int gpuaLast = -1;                          /* the set of the look before; worker only */
static volatile int gpuaCur = -1;                  /* the finished answer */
static const GpuaAns *gpuaNow(void) { return gpuaCur < 0 ? 0 : &gpuaAns[gpuaCur]; }
static void gpuaTake(void) {
	static GpuaTop all[GPUA_MAX];
	int k = gpuaLast == 0 ? 1 : 0, n = 0, o = gpuaCur == 0 ? 1 : 0;
	GpuaSet *s = &gpuaSet[k], *was = gpuaLast < 0 ? 0 : &gpuaSet[gpuaLast];
	GpuaAns *a = &gpuaAns[o];
	gpuaRead(s);
	double dt = was && was->kind == s->kind ? s->at - was->at : 0;
	if (s->kind == GPUA_TIMES && dt > 0 && dt < 0.5 && gpuaCur >= 0) return;   /* too soon after the last look: keep that answer */
	a->kind = s->kind;
	a->n = 0;
	a->ready = s->kind == GPUA_NAMES || (s->kind == GPUA_TIMES && dt > 0 && dt < 10.0);   /* older: from the last time the menu was open */
	for (int i = 0; a->ready && i < s->n; i++) {
		long long v = s->p[i].clients;
		if (s->kind == GPUA_TIMES) {
			v = s->p[i].ns;
			for (int j = 0; j < was->n; j++)
				if (was->p[j].pid == s->p[i].pid) { v -= was->p[j].ns; break; }
			v = v <= 0 ? 0 : (long long)(v / (dt * 1e6) + 0.5);       /* ns of dt s, x 1000 */
			if (!v) continue;                      /* below 0.05 %; or a window went away and took its count along */
			if (v > 9999) v = 9999;
		}
		char nm[40];
		int j;
		gpuaName(s->p[i].pid, s->p[i].who, nm, sizeof(nm));
		for (j = 0; j < n && strcmp(all[j].name, nm); j++) ;        /* an app and its helpers are one row */
		if (j == n) { snprintf(all[n].name, sizeof(all[n].name), "%s", nm); all[n++].v10 = 0; }
		all[j].v10 += (int)v;
	}
	while (a->n < GPUA_TOP && a->n < n) {
		int m = -1;
		for (int i = 0; i < n; i++)
			if (all[i].v10 >= 0 && (m < 0 || all[i].v10 > all[m].v10)) m = i;
		if (m < 0) break;
		a->top[a->n] = all[m];
		if (s->kind != GPUA_TIMES) a->top[a->n].v10 = -1;
		a->n++;
		all[m].v10 = -1;
	}
	gpuaLast = k;
	gpuaCur = o;
}
#endif
