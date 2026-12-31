/* mon_istat9x.inc - what the shared mon_istat9.inc needs from the menu app, for the XPS (24 Dec 2026). The Acer's menus
 * run ps and df through one worker (isBgWork); here those go through bgOut, so the worker below only has istat9's own
 * jobs (3 to 7), one at a time on a background queue. It runs only when a menu asks, or for the weather in the bar. */
#define IS_JOBS 8
static char isOut[IS_JOBS][2][32768];              /* the worker writes one while the menu reads the other */
static volatile int isCur[IS_JOBS] = {-1, -1, -1, -1, -1, -1, -1, -1}, isBusy, isMask, isEmpty, isPend, isKickMid = -1;
extern char *strrchr(const char *s, int c);
extern long long atoll(const char *s);
#define MON_ICON_DISK MON_ICON_SYSTEM              /* the XPS set has no drive of its own */
#define gScreensAsleep (gScreensOff || gSysOff)
typedef const void *CFUUIDRef;
typedef struct { unsigned char b[16]; } CamdIID;
typedef int (*CamdQIFn)(void *, CamdIID, void **);
typedef unsigned int (*CamdRelFn)(void *);
#ifndef CAM7_GLUE_H
typedef int SInt32;
static void *cam7Sym(const char *n) { return dlsym((void *)-2, n); }   /* every caller tests the result */
typedef CFUUIDRef (*Cam7UuidFn)(const void *, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char,
	unsigned char, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char, unsigned char);
#define cam7Uuid(...) ((Cam7UuidFn)cam7Sym("CFUUIDGetConstantUUIDWithBytes") ? ((Cam7UuidFn)cam7Sym("CFUUIDGetConstantUUIDWithBytes"))(__VA_ARGS__) : (CFUUIDRef)0)
static int cam7Plug(io_object_t s, CFUUIDRef t, CFUUIDRef i, void ***out, SInt32 *score) {
	int (*fn)(io_object_t, CFUUIDRef, CFUUIDRef, void ***, SInt32 *) =
		(int (*)(io_object_t, CFUUIDRef, CFUUIDRef, void ***, SInt32 *))cam7Sym("IOCreatePlugInInterfaceForService");
	return fn && t && i ? fn(s, t, i, out, score) : -1;
}
#endif
static void isFill(int mid, int upd);
static char *isGets(char *line, int n, const char **pos) {   /* fgets over a result */
	const char *p = *pos;
	int k = 0;
	if (!p || !*p) return 0;
	while (*p && k < n - 1) {
		char c = *p++;
		line[k++] = c;
		if (c == '\n') break;
	}
	line[k] = 0;
	*pos = p;
	return line;
}
static const char *isResult(int k) {
	int s = isCur[k];
	if (s < 0) {
		isEmpty = 1;                               /* the whole menu is filled again when the first answer is there */
		return 0;
	}
	return isOut[k][s];
}
/* localtime_r: mon_wakelog.inc declares it with its own struct */
struct app_tm;
extern struct app_tm *is9_localtime_r(const long *t, struct app_tm *out) __asm__("_localtime_r");
#define localtime_r is9_localtime_r
#include "mon_istat9.inc"
#undef localtime_r
static void isBgDone(void *p);
#if IS9_ASK
static char isPs[sizeof(is9Raw)];                /* set in isPsTake, read by the worker */
#endif
static void isBgWork(void *p) {                    /* background queue */
	static char cmd[2048];
	for (int k = J9_NET; k < IS_JOBS; k++) {
		if (!(isMask & (1 << k))) continue;
		int s = isCur[k] == 0 ? 1 : 0, got = 1;
		const char *c;
		for (int step = 0; (c = is9Step(k, step, cmd, sizeof(cmd), isOut[k][s], sizeof(isOut[k][s]))); step++) {
			char l[512];
			size_t o = 0;
			if (k == J9_PROC && step == 0) { memcpy(is9Raw, isPs, sizeof(is9Raw)); continue; }   /* ps: isPsTake */
			FILE *f = popen(c, "r");
			if (!f) { got = 0; break; }
			while (fgets(l, sizeof(l), f)) {
				size_t n = strlen(l);
				if (o + n + 1 < sizeof(is9Raw)) { memcpy(is9Raw + o, l, n); o += n; }
			}
			pclose(f);
			is9Raw[o] = 0;
		}
		if (!got) continue;
		is9Done[k] = CFAbsoluteTimeGetCurrent();
		isCur[k] = s;
		is9Seq[k]++;
	}
	dispatch_async_f(&_dispatch_main_q, 0, isBgDone);
}
#if IS9_ASK
static int isPsTake(void) {                        /* main thread, worker idle: ps through the app's own bgOut, so isBgWork starts none */
	FILE *f = bgOut(3, "LC_ALL=C /bin/ps -xco pid,comm 2>/dev/null");
	size_t o = 0;
	char l[256];
	if (!f) return 0;                              /* the first list comes with the menu's next look */
	while (fgets(l, sizeof(l), f)) {
		size_t n = strlen(l);
		if (o + n + 1 < sizeof(isPs)) { memcpy(isPs + o, l, n); o += n; }
	}
	fclose(f);
	isPs[o] = 0;
	return CFAbsoluteTimeGetCurrent() - gBgOut[3].t < 15.0;   /* older: left from the last time the menu was open */
}
#endif
static void isStart(int m) {
	if (isBusy) { isPend |= m; return; }
#if IS9_ASK
	if ((m & (1 << J9_PROC)) && !isPsTake()) m &= ~(1 << J9_PROC);
#endif
	isBusy = 1;
	isMask = m;
	dispatch_async_f(dispatch_get_global_queue(0, 0), 0, isBgWork);
}
static void isBgDone(void *p) {                    /* main queue: the open menu shows the new numbers */
	int m = isOpen >= 0 ? isOpen : isKickMid, next = isPend, full = is9More(m) || isEmpty;
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	isBusy = isEmpty = isPend = 0;
	if (!next) isKickMid = -1;
	if (m >= 0 && m < RD_N && riMenu[m] && (isOpen >= 0 || full)) isFill(m, !full);   /* istat9f: a closed menu is filled when it opens */
	if (next) isStart(next);
	m0(pool, "drain");
}
static void isKick(int mid) {
	int m = is9Mask(mid);
	if (!m) return;
	isKickMid = mid;
	isStart(m);
}
