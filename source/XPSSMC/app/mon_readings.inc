/* mon_readings.inc - the readings in the menu bar, iStat Menus-style (owner, 10 Dec 2026: per-metric styles, graphs,
 * percentages, bars and rings, black and white that follows the menu bar; bars 6 pt wide with rounded corners, a
 * thicker ring with round ends; the tea cup while Keep Awake runs). Included by mon_app.c after mon_awake.inc.
 * Preferences: build/menu-readings/CONTRACT.md (the pane writes them, posts org.xpssmc.monitor.prefs).
 * Plain value text with no stacked label and no colour keeps today's native status item title; anything else is one
 * image (glyph + items) drawn here, a template image when it is monochrome so the system tints it (Dark Mode, the
 * highlighted item), else drawn for the menu bar's own shade with a white alternate image.
 * Nothing new runs on a timer: samples are taken by refresh() (every 5 s with the readings shown). */
#include "mon_stats.h"
static void itemSet(const char *sel, id v) {    /* XPS (10.15+): the status item's button carries title and images */
	id b = m0(gItem, "button");
	m1(b ? b : gItem, sel, v);
}

enum { RD_CPU_TEMP, RD_CPU_LOAD, RD_CPU_CLOCK, RD_GPU_TEMP, RD_FAN, RD_BATTERY, RD_POWER, RD_MEMORY, RD_NETWORK, RD_DISK,
	RD_WEATHER, RD_GPU_LOAD, RD_N, RD_CLOCK };   /* istat9: weather; menumerge1: gpu_load only shows as gpu_temp's mate;
	RD_CLOCK is past the end = never shown (owner, 24 Dec) */
static const char *const rdId[RD_N] = {"cpu_temp", "cpu_load", "cpu_clock", "gpu_temp", "fan", "battery", "power", "memory",
	"network", "disk", "weather", "gpu_load"};
static const char *const rdLbl[RD_N] = {"CPU", "LOAD", "CLK", "GPU", "FAN", "BAT", "PWR", "MEM", "NET", "DISK",
	"OUT", "GPU"};
#define RD_HIST 48
#define RD_MAXITEMS 11
static unsigned char rdHist[RD_N][RD_HIST];
static int rdHn[RD_N], rdHp[RD_N], rdRaw[RD_N][RD_HIST];   /* rdRaw: the values themselves (menus' stats) */
static MonStats rdS;
static int rdHaveS, rdImageOn;
typedef struct { char txt[24]; int pct; int ok; int isp; int raw; } RdVal;   /* isp: txt is a percent number, % added when shown */
typedef struct { int id, style, label; RdVal v, w; } RdItem;   /* w: the mate's value (rdMate) */
/* menumerge1 (owner, 31 Dec 2026):
   cpu_temp shows the temperature and the load, gpu_temp the same for the graphics card, battery the charge and the power,
   each as one item with one menu. A saved cpu_load or power counts as its host. The load and the charge are the filled
   history (rdSolid), the other the line. Without a second value (a graphics driver that tells no load) it is as before. */
static const struct { signed char host, mate, solid; } rdPairs[3] = {{RD_CPU_TEMP, RD_CPU_LOAD, RD_CPU_LOAD},
	{RD_GPU_TEMP, RD_GPU_LOAD, RD_GPU_LOAD}, {RD_BATTERY, RD_POWER, RD_BATTERY}};
static int rdMate(int mid) {
	for (int i = 0; i < 3; i++) if (rdPairs[i].host == mid) return rdPairs[i].mate;
	return -1;
}
static int rdHost(int mid) {
	for (int i = 0; i < 3; i++) if (rdPairs[i].mate == mid) return rdPairs[i].host;
	return mid;
}
static int rdSolid(int mid) {
	for (int i = 0; i < 3; i++) if (rdPairs[i].host == mid) return rdPairs[i].solid;
	return mid;
}
static int rdOver(int mid) { return rdSolid(mid) == mid ? rdMate(mid) : mid; }

static int rdBoolPref(const char *key, int def) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef a = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	if (a)
		mon_pref_sync_once(a);                     /* leoitems7d: the pane's ShowReadings / MenuSeparateItems, fresh */
	CFTypeRef v = (k && a) ? CFPreferencesCopyAppValue(k, a) : 0;
	int x = def;
	if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
		x = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
	else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
		int n = 0;
		if (CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &n))
			x = n != 0;
	}
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (a) CFRelease(a);
	return x;
}

/* disk read + write, bytes per second, over every IOBlockStorageDriver (MON_NA on the first call) */
static int rdDiskRate(void) {
	static long long last = -1;
	static CFAbsoluteTime at;
	long long tot = 0;
	io_object_t it = 0, e;
	CFStringRef ks = CFStringCreateWithCString(0, "Statistics", kCFStringEncodingUTF8);
	CFStringRef kr = CFStringCreateWithCString(0, "Bytes (Read)", kCFStringEncodingUTF8);
	CFStringRef kw = CFStringCreateWithCString(0, "Bytes (Write)", kCFStringEncodingUTF8);
	if (ks && kr && kw && IOServiceGetMatchingServices(0, IOServiceMatching("IOBlockStorageDriver"), &it) == 0 && it) {
		while ((e = IOIteratorNext(it))) {
			CFTypeRef d = IORegistryEntryCreateCFProperty(e, ks, 0, 0);
			if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) {
				for (int j = 0; j < 2; j++) {
					const void *n = CFDictionaryGetValue((CFDictionaryRef)d, j ? kw : kr);
					long long x = 0;
					if (n && CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)n, kCFNumberSInt64Type, &x))
						tot += x;
				}
			}
			if (d) CFRelease(d);
			IOObjectRelease(e);
		}
		IOObjectRelease(it);
	}
	if (ks) CFRelease(ks);
	if (kr) CFRelease(kr);
	if (kw) CFRelease(kw);
	CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
	int r = MON_NA;
	if (last >= 0 && tot >= last && now - at > 0.5)
		r = (int)((double)(tot - last) / (now - at));
	last = tot;
	at = now;
	return r;
}
static void rdRate(int b, char *o, size_t n) {    /* short: "1.2M", "340K" (iStat's menu bar form) */
	if (b == MON_NA || b < 0) snprintf(o, n, "\xE2\x80\x94");
	else if (b >= 1024 * 1024) { int t = (int)(((long long)b * 10 + (1 << 19)) >> 20); snprintf(o, n, "%d.%dM", t / 10, t % 10); }
	else snprintf(o, n, "%dK", (b + 512) >> 10);
}
static int rdLogPct(int b) {                       /* rates on a log scale: 1 KB/s = 0, 100 MB/s = 100 */
	if (b == MON_NA || b <= 1024) return 0;
	int p = 0;
	double x = (double)b / 1024.0;
	while (x >= 1.0 && p < 100) { x /= 1.1220184543; p += 2; }   /* 10^(1/20): 20 steps a decade, 5 decades */
	return p > 100 ? 100 : p;
}
static void is9BarClock(char *o, size_t n);        /* istat9: mon_istat9.inc */
static int is9WxNow(void), is9F(int tenths), is9WxPic(void);
static int rdClamp(int p) { return p < 0 ? 0 : p > 100 ? 100 : p; }
static void rdValue(int mid, RdVal *v) {
	const MonReadings *r = &gR;
	int f = mon_pref_get_int("MenuTempUnit", 0, 1, 0), t;
	v->ok = 1;
	v->isp = 0;
	v->raw = MON_NA;
	v->pct = -1;
	v->txt[0] = 0;
	switch (mid) {
	case RD_CPU_TEMP:
	case RD_GPU_TEMP:
		t = mid == RD_CPU_TEMP ? (r->cpu_t[0] == MON_NA ? r->cpu_t[1] : r->cpu_t[1] == MON_NA ? r->cpu_t[0] :
			r->cpu_t[0] > r->cpu_t[1] ? r->cpu_t[0] : r->cpu_t[1]) : (r->gpu_t != MON_NA ? r->gpu_t : r->ec_gpu_t);
		if (t == MON_NA || t <= 0 || t > 150) { v->ok = 0; break; }
		v->pct = rdClamp(t * 100 / (mid == RD_CPU_TEMP && r->tjmax > 50 && r->tjmax < 130 ? r->tjmax : 105));
		v->raw = t;
		snprintf(v->txt, sizeof(v->txt), "%d\xC2\xB0", f ? t * 9 / 5 + 32 : t);
		break;
	case RD_CPU_LOAD:
		{ int s = 0, c = 0;                        /* acc1: every CPU, as Activity Monitor counts; the kext's 2 cores last */
		for (int i = 0; rdHaveS && i < rdS.ncpu && i < MON_MAXCPU; i++)
			if (rdS.cpu_pct[i] != MON_NA && rdS.cpu_pct[i] >= 0) { s += rdS.cpu_pct[i]; c++; }
		if (c > 0)
			t = s / c;
		else if (r->cpu_busy_pm[0] != MON_NA && r->cpu_busy_pm[0] >= 0) {
			int n = r->cpu_busy_pm[1] != MON_NA && r->cpu_busy_pm[1] >= 0 ? 2 : 1;
			t = (r->cpu_busy_pm[0] + (n > 1 ? r->cpu_busy_pm[1] : 0)) / n / 10;
		} else { v->ok = 0; break; } }
		v->pct = rdClamp(t);
		v->raw = v->pct;
		v->isp = 1;
		snprintf(v->txt, sizeof(v->txt), "%d", v->pct);
		break;
	case RD_CPU_CLOCK: {
		int m = r->cpu_mhz[0] != MON_NA && r->cpu_mhz[1] != MON_NA ? (r->cpu_mhz[0] > r->cpu_mhz[1] ? r->cpu_mhz[0] : r->cpu_mhz[1])
			: r->cpu_mhz[0];
		int top = r->cpu_mhz_max[0] != MON_NA && r->cpu_mhz_max[0] > 0 ? r->cpu_mhz_max[0] :
			r->cpu_nominal_khz != MON_NA && r->cpu_nominal_khz > 0 ? r->cpu_nominal_khz / 1000 : 3000;
		if (m == MON_NA || m <= 0) { v->ok = 0; break; }
		v->pct = rdClamp(m * 100 / top);
		v->raw = m;
		snprintf(v->txt, sizeof(v->txt), "%d.%d GHz", m / 1000, (m % 1000 + 50) / 100 > 9 ? 9 : (m % 1000 + 50) / 100);
		break;
	}
	case RD_FAN: {
		int top = r->lvl_rpm[3][1] != MON_NA && r->lvl_rpm[3][1] > 1000 ? r->lvl_rpm[3][1] : 5000;
		if (r->fan_rpm == MON_NA || r->fan_rpm < 0) { v->ok = 0; break; }
		v->pct = rdClamp(r->fan_rpm * 100 / top);
		v->raw = r->fan_rpm;
		snprintf(v->txt, sizeof(v->txt), "%d", r->fan_rpm);
		break;
	}
	case RD_BATTERY:
		if (r->bat_present <= 0 || r->bat_max <= 0 || r->bat_cur == MON_NA || r->bat_cur < 0) { v->ok = 0; break; }
		v->pct = rdClamp(r->bat_cur * 100 / r->bat_max);
		v->raw = v->pct;
		v->isp = 1;
		snprintf(v->txt, sizeof(v->txt), "%d", v->pct);
		break;
	case RD_POWER: {
		if (r->bat_present <= 0 || r->bat_mv == MON_NA || r->bat_ma == MON_NA) { v->ok = 0; break; }
		long long p = (long long)r->bat_mv * r->bat_ma, a = p < 0 ? -p : p, d = (a + 50000) / 100000;
		v->pct = rdClamp((int)(d / 9));            /* 90 W = 100 % */
		v->raw = (int)d;                           /* tenths of a watt */
		snprintf(v->txt, sizeof(v->txt), "%s%lld.%lldW", p > 0 && d ? "+" : "", d / 10, d % 10);   /* menumerge1: + while charging */
		break;
	}
	case RD_GPU_LOAD:
		if (!rdHaveS || rdS.gpu_pct == MON_NA) { v->ok = 0; break; }
		v->pct = v->raw = rdClamp(rdS.gpu_pct);
		v->isp = 1;
		snprintf(v->txt, sizeof(v->txt), "%d", v->pct);
		break;
	case RD_MEMORY:
		if (!rdHaveS || rdS.mem_total <= 0) { v->ok = 0; break; }
		v->pct = rdClamp((int)((rdS.mem_used > 0 ? rdS.mem_used : rdS.mem_active + rdS.mem_wired) * 100 / rdS.mem_total));
		v->raw = v->pct;
		v->isp = 1;
		snprintf(v->txt, sizeof(v->txt), "%d", v->pct);
		break;
	case RD_NETWORK: {
		int b = MON_NA;
		for (int i = 0; rdHaveS && i < rdS.nnet; i++)
			if (rdS.net[i].link == 1) {
				int x = rdS.net[i].rx_rate > rdS.net[i].tx_rate ? rdS.net[i].rx_rate : rdS.net[i].tx_rate;
				if (x != MON_NA && (b == MON_NA || x > b)) b = x;
			}
		v->pct = rdLogPct(b);
		v->raw = b;
		rdRate(b, v->txt, sizeof(v->txt));
		break;
	}
	case RD_DISK: {
		int b = rdDiskRate();
		v->pct = rdLogPct(b);
		v->raw = b;
		rdRate(b, v->txt, sizeof(v->txt));
		break;
	}
	case RD_CLOCK:                                 /* istat9 */
		is9BarClock(v->txt, sizeof(v->txt));
		break;
	case RD_WEATHER:
		t = is9WxNow();
		if (t == MON_NA) { v->ok = 0; break; }
		v->raw = is9F(t);
		snprintf(v->txt, sizeof(v->txt), "%d\xC2\xB0", v->raw);
		break;
	default:
		v->ok = 0;
	}
}

/* MenuItems -> items (ids this laptop has); "cpu_temp,fan" when unset */
static int rdItems(RdItem *it) {
	char s[256], *p, *q;
	int n = 0;
	if (mon_pref_get_str("MenuItems", s, sizeof(s)) != 0 || !s[0])
		snprintf(s, sizeof(s), "cpu_temp,fan");
	for (p = s; p && *p && n < RD_MAXITEMS; p = q) {
		q = strchr(p, ',');
		if (q) *q++ = 0;
		while (*p == ' ') p++;
		for (int i = 0; i < RD_N; i++)
			if (!strcmp(p, rdId[i])) {
				char k[40];
				int h = rdHost(i), dup = 0;
				for (int j = 0; j < n; j++) dup |= it[j].id == h;
				if (dup) break;                        /* menumerge1: both old ones were on: the first keeps its place and look */
				it[n].id = h;
				snprintf(k, sizeof(k), "MenuStyle_%s", rdId[i]);
				it[n].style = mon_pref_get_int(k, 0, 6, 2);   /* gdef1: Graph */
				if (it[n].style == 5 && h != RD_BATTERY) it[n].style = 0;
				if (i == RD_WEATHER) it[n].style = 0;    /* istat9: text only */
				if (it[n].style == 6 && h != RD_CPU_TEMP && h != RD_GPU_TEMP && i != RD_MEMORY && h != RD_BATTERY && i != RD_FAN) it[n].style = 0;
				snprintf(k, sizeof(k), "MenuLabel_%s", rdId[i]);
				it[n].label = mon_pref_get_int(k, 0, 3, 3);   /* gdef1: Icon */
				n++;
				break;
			}
	}
	return n;
}

/* ---- drawing (unflipped image, y up; 22 pt tall) ---- */
#define RD_H 22.0
typedef struct { CGFloat x, y, w, h; } RdR;
static id rdInk, rdTrack, rdFillC;                 /* current colours */
static int rdDraw;                                 /* 0: measure only */
static id rgba(CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
	return ((id (*)(id, SEL, CGFloat, CGFloat, CGFloat, CGFloat))objc_msgSend)(C("NSColor"),
		S("colorWithCalibratedRed:green:blue:alpha:"), r, g, b, a);
}
static id rdAlpha(id c, CGFloat a) { return ((id (*)(id, SEL, CGFloat))objc_msgSend)(c, S("colorWithAlphaComponent:"), a); }
static id rdRound(CGFloat x, CGFloat y, CGFloat w, CGFloat h, CGFloat rad) {
	NSRect r = {{x, y}, {w, h}};
	if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(C("NSBezierPath"), S("respondsToSelector:"), S("bezierPathWithRoundedRect:xRadius:yRadius:")))
		return ((id (*)(id, SEL, NSRect, CGFloat, CGFloat))objc_msgSend)(C("NSBezierPath"),
			S("bezierPathWithRoundedRect:xRadius:yRadius:"), r, rad, rad);   /* 10.5+ */
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithRect:"), r);   /* Tiger: square */
}
static void rdFill(id path, id c) { m0(c, "set"); m0(path, "fill"); }
static id rdFont(CGFloat size, int bold) {
	id F = C("NSFont");
	if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(F, S("respondsToSelector:"), S("monospacedDigitSystemFontOfSize:weight:")))
		return ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(F, S("monospacedDigitSystemFontOfSize:weight:"), size,
			bold ? 0.3 : 0.0);                     /* 10.11+: digits that do not jiggle */
	return mFloat(F, bold ? "boldSystemFontOfSize:" : "systemFontOfSize:", size);
}
static CGFloat rdText(CGFloat x, CGFloat y, const char *s, id font, int center_y) {
	id keys[2] = {NSFontAttributeName, NSForegroundColorAttributeName};
	id vals[2] = {font, rdInk};
	id attr = ((id (*)(id, SEL, id *, id *, unsigned long))objc_msgSend)(C("NSDictionary"),
		S("dictionaryWithObjects:forKeys:count:"), vals, keys, 2);
	id str = ns(s);
	NSSize ts = ((NSSize (*)(id, SEL, id))objc_msgSend)(str, S("sizeWithAttributes:"), attr);
	if (rdDraw) {
		NSPoint at = {x, center_y ? (RD_H - ts.height) / 2.0 : y};
		((void (*)(id, SEL, NSPoint, id))objc_msgSend)(str, S("drawAtPoint:withAttributes:"), at, attr);
	}
	return ts.width;
}
static CGFloat rdStacked(CGFloat x, const char *lbl, const char *val) {   /* label 7 pt over value 10 pt, right-aligned */
	id lf = rdFont(7.0, 1), vf = rdFont(10.0, 0);
	int d = rdDraw;
	rdDraw = 0;
	CGFloat lw = rdText(0, 0, lbl, lf, 0), vw = rdText(0, 0, val, vf, 0), w = lw > vw ? lw : vw;
	rdDraw = d;
	rdText(x + w - lw, 10.6, lbl, lf, 0);   /* istat8: was 11.5, its top touched the menu bar's edge */
	rdText(x + w - vw, 1.4, val, vf, 0);
	return w;
}
static void rdArc(CGFloat cx, CGFloat cy, CGFloat r, CGFloat a0, CGFloat a1, BOOL cw, CGFloat lw, id c) {
	id p = m0(C("NSBezierPath"), "bezierPath");
	NSPoint ce = {cx, cy};
	((void (*)(id, SEL, NSPoint, CGFloat, CGFloat, CGFloat, BOOL))objc_msgSend)(p,
		S("appendBezierPathWithArcWithCenter:radius:startAngle:endAngle:clockwise:"), ce, r, a0, a1, cw);
	((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), lw);
	mLong(p, "setLineCapStyle:", 1);
	m0(c, "set");
	m0(p, "stroke");
}
static id rdOval(CGFloat x, CGFloat y, CGFloat w, CGFloat h) {
	NSRect r = {{x, y}, {w, h}};
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithOvalInRect:"), r);
}
static void rdCurve(id p, CGFloat x1, CGFloat y1, CGFloat ax, CGFloat ay, CGFloat bx, CGFloat by) {
	NSPoint e = {x1, y1}, c1 = {ax, ay}, c2 = {bx, by};
	((void (*)(id, SEL, NSPoint, NSPoint, NSPoint))objc_msgSend)(p, S("curveToPoint:controlPoint1:controlPoint2:"), e, c1, c2);
}
static void rdMove(id p, CGFloat x, CGFloat y, int line) {
	NSPoint a = {x, y};
	((void (*)(id, SEL, NSPoint))objc_msgSend)(p, S(line ? "lineToPoint:" : "moveToPoint:"), a);
}
static void rdStroke(id p, CGFloat w) {
	((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), w);
	mLong(p, "setLineCapStyle:", 1);
	mLong(p, "setLineJoinStyle:", 1);
	m0(rdInk, "set");
	m0(p, "stroke");
}
static void rdSteam(CGFloat x, CGFloat bot, CGFloat top) {   /* two wisps */
	for (int s = 0; s < 2; s++) {
		id p = m0(C("NSBezierPath"), "bezierPath");
		CGFloat sx = x + 4.4 + s * 4.0;
		rdMove(p, sx, bot, 0);
		rdCurve(p, sx, top, sx + 2.2, bot + 2.4, sx - 2.2, top - 2.4);
		rdStroke(p, 1.25);
	}
}
/* Keep Awake cup, outline (owner 10 Dec, all three OK'd; AwakeCupStyle 0 teacup, 1 teacup from above, 2 mug) */
static CGFloat rdVBar(CGFloat x, int pct) {        /* MenuBarStyle 0 rounded 6 pt (owner), 1 pill, 2 segments */
	int st = mon_pref_get_int("MenuBarStyle", 0, 2, 0);
	CGFloat v = pct < 0 ? 0 : pct > 100 ? 100 : pct;
	if (st == 1) {
		if (rdDraw) {
			rdFill(rdRound(x, 8, 24, 6, 3.0), rdTrack);
			if (v > 0) rdFill(rdRound(x, 8, 6 + 18 * v / 100.0, 6, 3.0), rdFillC);
		}
		return 24;
	}
	if (st == 2) {
		if (rdDraw)
			for (int i = 0; i < 5; i++)
				rdFill(rdRound(x, 3 + i * 3.4, 6, 2.6, 1.0), v >= (i + 0.5) * 20 ? rdFillC : rdTrack);
		return 6;
	}
	if (rdDraw) {
		rdFill(rdRound(x, 3, 6, 16, 2.0), rdTrack);
		CGFloat h = 16.0 * v / 100.0;
		if (h > 0.5)
			rdFill(rdRound(x, 3, 6, h < 4 ? 4 : h, 2.0), rdFillC);
	}
	return 6;
}
static CGFloat rdBattery(CGFloat x, int pct) {
	if (rdDraw) {
		id o = rdRound(x + 0.6, 6.6, 22.8, 8.8, 2.6);
		((void (*)(id, SEL, CGFloat))objc_msgSend)(o, S("setLineWidth:"), 1.2);
		m0(rdInk, "set");
		m0(o, "stroke");
		CGFloat w = 19.0 * (pct < 0 ? 0 : pct) / 100.0;
		if (w > 0.5)
			rdFill(rdRound(x + 2.5, 8.5, w < 3 ? 3 : w, 5, 1.6), rdFillC);
		rdFill(rdRound(x + 24.3, 9.2, 1.8, 3.6, 0.9), rdInk);
	}
	return 27;
}
static CGFloat rdRing(CGFloat x, int pct) {        /* MenuRingStyle 0 thick round ends (owner), 1 pie, 2 thin */
	int st = mon_pref_get_int("MenuRingStyle", 0, 2, 0);
	CGFloat v = pct < 0 ? 0 : pct > 100 ? 100 : pct;
	if (!rdDraw)
		return 17;
	NSPoint c = {x + 8.5, RD_H / 2.0};
	if (st == 1) {
		rdStroke(rdOval(x + 1.5, c.y - 7, 14, 14), 1.2);
		if (v > 0) {
			id p = m0(C("NSBezierPath"), "bezierPath");
			rdMove(p, c.x, c.y, 0);
			((void (*)(id, SEL, NSPoint, CGFloat, CGFloat, CGFloat, BOOL))objc_msgSend)(p,
				S("appendBezierPathWithArcWithCenter:radius:startAngle:endAngle:clockwise:"), c, 5.0, 90.0, 90.0 - 3.6 * v, 1);
			m0(p, "closePath");
			rdFill(p, rdFillC);
		}
		return 17;
	}
	CGFloat lw = st == 2 ? 1.8 : 3.4, r = st == 2 ? 6.8 : 6.0;
	rdArc(c.x, c.y, r, 90, -270, 1, lw, rdTrack);
	if (v > 0)
		rdArc(c.x, c.y, r, 90, 90 - 3.6 * v, 1, lw, rdFillC);
	return 17;
}
static CGFloat rdGraph(CGFloat x, int mid, int w) {
	if (rdDraw) {
		id o = rdRound(x + 0.5, 3.5, w - 1, 15, 2.0);
		((void (*)(id, SEL, CGFloat))objc_msgSend)(o, S("setLineWidth:"), 1.0);
		m0(rdAlpha(rdInk, 0.45), "set");
		m0(o, "stroke");
		int n = rdHn[mid], cap = w - 3;            /* at most one sample a point */
		if (n > cap) n = cap;
		if (n > RD_HIST) n = RD_HIST;
		int gst = mon_pref_get_int("MenuGraphStyle", 0, 2, 0);   /* 0 filled, 1 line, 2 columns */
		if (n >= 1 && gst == 2) {
			CGFloat cw = (CGFloat)(w - 3) / (n < 12 ? 12 : n);
			for (int i = 0; i < n; i++) {
				int k = (rdHp[mid] - n + i + RD_HIST) % RD_HIST;
				CGFloat h = 13.0 * rdHist[mid][k] / 100.0;
				if (h < 0.8) h = 0.8;
				NSRect rr = {{x + w - 1.5 - (n - i) * cw, 4.5}, {cw * 0.7, h}};
				rdFill(((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithRect:"), rr), rdFillC);
			}
		} else if (n >= 2) {
			CGFloat step = (CGFloat)(w - 3) / (CGFloat)(n - 1 < 1 ? 1 : n - 1);
			id area = m0(C("NSBezierPath"), "bezierPath"), line = m0(C("NSBezierPath"), "bezierPath");
			for (int i = 0; i < n; i++) {
				int k = (rdHp[mid] - n + i + RD_HIST) % RD_HIST;
				NSPoint p = {x + 1.5 + i * step, 4.5 + 13.0 * rdHist[mid][k] / 100.0};
				if (!i) {
					NSPoint b = {p.x, 4.5};
					((void (*)(id, SEL, NSPoint))objc_msgSend)(area, S("moveToPoint:"), b);
					((void (*)(id, SEL, NSPoint))objc_msgSend)(line, S("moveToPoint:"), p);
				} else
					((void (*)(id, SEL, NSPoint))objc_msgSend)(line, S("lineToPoint:"), p);
				((void (*)(id, SEL, NSPoint))objc_msgSend)(area, S("lineToPoint:"), p);
				if (i == n - 1) {
					NSPoint b = {p.x, 4.5};
					((void (*)(id, SEL, NSPoint))objc_msgSend)(area, S("lineToPoint:"), b);
				}
			}
			m0(area, "closePath");
			if (gst == 0)
				rdFill(area, rdAlpha(rdFillC, 0.45));
			((void (*)(id, SEL, CGFloat))objc_msgSend)(line, S("setLineWidth:"), gst == 1 ? 1.4 : 1.2);
			mLong(line, "setLineJoinStyle:", 1);
			m0(rdFillC, "set");
			m0(line, "stroke");
		}
	}
	return w;
}
static __attribute__((unused)) CGFloat rdCup(CGFloat x) {   /* istat8b: rdCup1 draws */
	if (!rdDraw)
		return 17;
	int st = mon_pref_get_int("AwakeCupStyle", 0, 2, 0);
	id p = m0(C("NSBezierPath"), "bezierPath");
	if (st == 0) {
		rdMove(p, x + 1, 10.5, 0);                 /* bowl */
		rdCurve(p, x + 6.5, 3.4, x + 1, 5, x + 3.5, 3.4);
		rdCurve(p, x + 12, 10.5, x + 9.5, 3.4, x + 12, 5);
		rdMove(p, x + 0.3, 10.5, 0);               /* rim */
		rdMove(p, x + 12.7, 10.5, 1);
		rdStroke(p, 1.4);
		rdArc(x + 12.4, 7.55, 2.2, 90, -90, 1, 1.4, rdInk);   /* handle */
		rdFill(rdRound(x - 0.5, 0.6, 14, 1.4, 0.7), rdInk);   /* saucer */
		rdSteam(x, 12.4, 19.0);
	} else if (st == 1) {
		rdStroke(rdOval(x - 1, 0.2, 15, 3.6), 1.3);           /* saucer */
		rdMove(p, x + 0.8, 9.4, 0);                /* body */
		rdCurve(p, x + 6.5, 2.6, x + 0.8, 4.8, x + 3.4, 2.6);
		rdCurve(p, x + 12.2, 9.4, x + 9.6, 2.6, x + 12.2, 4.8);
		rdStroke(p, 1.3);
		rdStroke(rdOval(x + 0.8, 7.6, 11.4, 3.6), 1.3);       /* rim, seen from a little above */
		rdArc(x + 12.7, 6.7, 2.2, 90, -90, 1, 1.3, rdInk);
		rdSteam(x, 13.0, 19.6);
	} else {
		rdStroke(rdRound(x + 1, 1.4, 10.5, 9.8, 2.6), 1.4);   /* mug */
		rdMove(p, x + 11.5, 9.0, 0);               /* D handle */
		rdMove(p, x + 12.6, 9.0, 1);
		NSPoint c = {x + 12.6, 6.7};
		((void (*)(id, SEL, NSPoint, CGFloat, CGFloat, CGFloat, BOOL))objc_msgSend)(p,
			S("appendBezierPathWithArcWithCenter:radius:startAngle:endAngle:clockwise:"), c, 2.3, 90.0, -90.0, 1);
		rdMove(p, x + 11.5, 4.4, 1);
		rdStroke(p, 1.4);
		rdSteam(x, 12.8, 19.4);
	}
	return 17;
}

/* istat8b (deep pass 16 Dec: cups thin and jagged at 1x, steam touching the top): the cup is drawn at its real size,
   1 pt lines on half-pixel centres and fills on whole pixels, so it is crisp at 1x and 2x. 13 pt wide, 5 - 17.5 pt high. */
static void rdSteam1(CGFloat x, CGFloat bot, CGFloat top) {
	for (int s = 0; s < 2; s++) {
		id p = m0(C("NSBezierPath"), "bezierPath");
		CGFloat sx = x + 4.5 + s * 3.0;
		rdMove(p, sx, bot, 0);
		rdCurve(p, sx, top, sx + 1.5, bot + 1.2, sx - 1.5, top - 1.2);
		rdStroke(p, 1.0);
	}
}
static CGFloat rdCup1(CGFloat x) {
	if (!rdDraw)
		return 13;
	x = (CGFloat)(long)x;                          /* whole pixels */
	int st = mon_pref_get_int("AwakeCupStyle", 0, 2, 0);
	id p = m0(C("NSBezierPath"), "bezierPath");
	if (st == 0) {
		rdMove(p, x + 1.5, 12.5, 0);               /* bowl */
		rdCurve(p, x + 6, 6.5, x + 1.5, 8.5, x + 3.5, 6.5);
		rdCurve(p, x + 10.5, 12.5, x + 8.5, 6.5, x + 10.5, 8.5);
		rdMove(p, x + 1, 12.5, 0);                 /* rim */
		rdMove(p, x + 11, 12.5, 1);
		rdStroke(p, 1.0);
		rdArc(x + 10.5, 10.5, 1.8, 90, -90, 1, 1.0, rdInk);   /* handle */
		NSRect s = {{x, 5}, {12, 1}};                          /* saucer */
		rdFill(((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithRect:"), s), rdInk);
		rdSteam1(x, 14, 17.5);
	} else if (st == 1) {
		rdStroke(rdOval(x + 0.5, 4.5, 12, 3), 1.0);           /* saucer */
		rdMove(p, x + 1.5, 11.5, 0);               /* body */
		rdCurve(p, x + 6.5, 6.5, x + 1.5, 8.5, x + 4, 6.5);
		rdCurve(p, x + 11.5, 11.5, x + 9, 6.5, x + 11.5, 8.5);
		rdStroke(p, 1.0);
		rdStroke(rdOval(x + 1.5, 10.5, 10, 3), 1.0);          /* rim */
		rdSteam1(x, 14.5, 17.5);
	} else {
		rdStroke(rdRound(x + 1.5, 5.5, 8, 8, 1.5), 1.0);      /* mug */
		rdArc(x + 9.5, 9.5, 2.0, 90, -90, 1, 1.0, rdInk);     /* handle */
		rdSteam1(x, 14.5, 17.5);
	}
	return 13;
}

/* ---- metric icons (owner 10 Dec: style choices like the menu bar icon; MenuIconStyle 0 outline, 1 filled) ---- */
static void rdPoly(const CGFloat *xy, int n, CGFloat x, int fill, CGFloat lw) {
	id p = m0(C("NSBezierPath"), "bezierPath");
	for (int i = 0; i < n; i++)
		rdMove(p, x + xy[2 * i], xy[2 * i + 1], i > 0);
	m0(p, "closePath");
	if (fill)
		rdFill(p, rdInk);
	else
		rdStroke(p, lw);
}
static void rdLine(CGFloat x0, CGFloat y0, CGFloat x1, CGFloat y1, CGFloat w) {
	id p = m0(C("NSBezierPath"), "bezierPath");
	rdMove(p, x0, y0, 0);
	rdMove(p, x1, y1, 1);
	rdStroke(p, w);
}
static CGFloat rdIcon(int mid, CGFloat x) {        /* 16 pt wide, y up, 22 pt tall */
	if (!rdDraw)
		return 16;
	int f = mon_pref_get_int("MenuIconStyle", 0, 1, 0);
	switch (mid) {
	case RD_CPU_TEMP: case RD_CPU_LOAD:            /* chip with pins */
		if (f) rdFill(rdRound(x + 3, 7, 10, 10, 1.6), rdInk);
		else {
			rdStroke(rdRound(x + 3.6, 7.6, 8.8, 8.8, 1.4), 1.2);
			rdStroke(rdRound(x + 6.1, 10.1, 3.8, 3.8, 0.6), 1.0);
		}
		for (int i = 0; i < 3; i++) {
			CGFloat p = 6 + i * 2;
			rdLine(x + p, 17.2, x + p, 19, 1.1);
			rdLine(x + p, 5, x + p, 6.8, 1.1);
			rdLine(x + 1, 22 - p, x + 2.8, 22 - p, 1.1);
			rdLine(x + 13.2, 22 - p, x + 15, 22 - p, 1.1);
		}
		break;
	case RD_CPU_CLOCK:                             /* gauge */
		rdArc(x + 8, 8, 6.2, 180, 0, 1, f ? 2.4 : 1.3, rdInk);
		rdLine(x + 8, 8, x + 11.4, 12.4, 1.4);
		rdFill(rdOval(x + 6.6, 6.6, 2.8, 2.8), rdInk);
		break;
	case RD_GPU_TEMP:                              /* card with a fan */
		if (f) rdFill(rdRound(x + 1, 7, 14, 9, 1.4), rdInk);
		else {
			rdStroke(rdRound(x + 1.6, 7.6, 12.8, 7.8, 1.2), 1.2);
			rdStroke(rdOval(x + 4.5, 9.2, 4.6, 4.6), 1.1);
		}
		rdLine(x + 3, 5.2, x + 3, 7, 1.1);
		rdLine(x + 8, 5.2, x + 13, 5.2, 1.4);
		break;
	case RD_FAN: {                                 /* three blades round a hub */
		static const CGFloat b[3][8] = {{8.0, 13.1, 4.76, 16.79, 4.01, 12.82, 6.75, 12.49},
			{6.61, 10.7, 5.04, 6.05, 8.85, 7.39, 7.77, 9.92}, {9.39, 10.7, 14.2, 11.66, 11.14, 14.29, 9.49, 12.09}};
		if (!f)
			rdStroke(rdOval(x + 1, 4.5, 14, 14), 1.2);
		for (int k = 0; k < 3; k++)
			rdPoly(b[k], 4, x, 1, 0);
		rdFill(rdOval(x + 6.4, 9.9, 3.2, 3.2), rdInk);
		break;
	}
	case RD_BATTERY:
		rdStroke(rdRound(x + 1, 7.5, 12.5, 7, 1.8), 1.2);
		rdFill(rdRound(x + 14.1, 9.6, 1.6, 2.8, 0.8), rdInk);
		if (f) rdFill(rdRound(x + 2.6, 9.1, 9.3, 3.8, 1.0), rdInk);
		break;
	case RD_POWER: {                               /* lightning bolt */
		static const CGFloat p[14] = {9, 19, 4, 10.5, 7.6, 10.5, 6.5, 4, 12, 13, 8.4, 13, 9.5, 19};
		rdPoly(p, 7, x, f, 1.2);
		break;
	}
	case RD_MEMORY:                                /* a memory stick */
		if (f) rdFill(rdRound(x + 1, 8.5, 14, 7.5, 1.2), rdInk);
		else {
			rdStroke(rdRound(x + 1.6, 9.1, 12.8, 6.3, 1.0), 1.2);
			for (int i = 0; i < 3; i++)
				rdFill(rdRound(x + 3.4 + i * 3.8, 11, 2.4, 2.6, 0.4), rdInk);
		}
		for (int i = 0; i < 6; i++)
			rdLine(x + 2.5 + i * 2.2, 6.5, x + 2.5 + i * 2.2, 8.4, 1.0);
		break;
	case RD_NETWORK:                               /* up and down arrows */
		rdLine(x + 5, 6, x + 5, 18, 1.4);
		rdLine(x + 11, 4, x + 11, 16, 1.4);
		if (f) {
			static const CGFloat u[6] = {5, 19.5, 2, 14.5, 8, 14.5}, d[6] = {11, 2.5, 8, 7.5, 14, 7.5};
			rdPoly(u, 3, x, 1, 0);
			rdPoly(d, 3, x, 1, 0);
		} else {
			id p = m0(C("NSBezierPath"), "bezierPath");
			rdMove(p, x + 2.5, 15.5, 0); rdMove(p, x + 5, 18, 1); rdMove(p, x + 7.5, 15.5, 1);
			rdMove(p, x + 8.5, 6.5, 0); rdMove(p, x + 11, 4, 1); rdMove(p, x + 13.5, 6.5, 1);
			rdStroke(p, 1.4);
		}
		break;
	case RD_DISK:                                  /* a drive */
		if (f) rdFill(rdRound(x + 1, 6.5, 14, 9, 1.8), rdInk);
		else {
			rdStroke(rdRound(x + 1.6, 7.1, 12.8, 7.8, 1.6), 1.2);
			rdLine(x + 1.6, 10, x + 14.4, 10, 1.0);
			rdFill(rdOval(x + 11, 7.9, 1.6, 1.6), rdInk);
		}
		break;
	case RD_CLOCK: {                               /* istat9: a clock face */
		if (f) rdFill(rdOval(x + 1, 4, 14, 14), rdAlpha(rdInk, 0.30));
		rdStroke(rdOval(x + 1.6, 4.6, 12.8, 12.8), 1.2);
		rdLine(x + 8, 11, x + 8, 15, 1.2);
		rdLine(x + 8, 11, x + 10.8, 9.4, 1.2);
		break;
	}
	case RD_WEATHER: {                             /* istat9: sun, sun and cloud, cloud, rain */
		int w = is9WxPic();
		if (w == 0) {
			static const CGFloat r[8][2] = {{1, 0}, {0.707, 0.707}, {0, 1}, {-0.707, 0.707}, {-1, 0}, {-0.707, -0.707}, {0, -1}, {0.707, -0.707}};
			if (f) rdFill(rdOval(x + 4.6, 7.6, 6.8, 6.8), rdInk);
			else rdStroke(rdOval(x + 5, 8, 6, 6), 1.2);
			for (int i = 0; i < 8; i++)
				rdLine(x + 8 + 5.0 * r[i][0], 11 + 5.0 * r[i][1], x + 8 + 7.0 * r[i][0], 11 + 7.0 * r[i][1], 1.2);
			break;
		}
		id p = m0(C("NSBezierPath"), "bezierPath");
		CGFloat cy = w == 3 ? 2.0 : 0.0;
		rdMove(p, x + 4, 6 + cy, 0);
		rdCurve(p, x + 4, 11 + cy, x + 0.6, 6 + cy, x + 0.6, 11 + cy);
		rdCurve(p, x + 11, 12 + cy, x + 4.4, 16.2 + cy, x + 10.4, 16.4 + cy);
		rdCurve(p, x + 12, 6 + cy, x + 15.8, 12 + cy, x + 15.8, 6 + cy);
		m0(p, "closePath");
		if (f) rdFill(p, rdInk);
		else rdStroke(p, 1.2);
		if (w == 1) {
			rdLine(x + 12.2, 15.6, x + 13.2, 17.2, 1.1);
			rdLine(x + 14, 13.8, x + 15.6, 14.6, 1.1);
			rdLine(x + 9.6, 16.8, x + 9.6, 18.4, 1.1);
		}
		if (w == 3)
			for (int i = 0; i < 3; i++)
				rdLine(x + 5 + i * 3.2, 5.8, x + 4.2 + i * 3.2, 3.6, 1.1);
		break;
	}
	}
	return 16;
}
/* menumerge1: the two values of a merged item, 9 pt, one over the other, right-aligned */
static CGFloat rdTwo(CGFloat x, const char *a, const char *b) {
	id f = rdFont(9.0, 0);
	int d = rdDraw;
	rdDraw = 0;
	CGFloat aw = rdText(0, 0, a, f, 0), bw = rdText(0, 0, b, f, 0), w = aw > bw ? aw : bw;
	rdDraw = d;
	rdText(x + w - aw, 10.0, a, f, 0);
	rdText(x + w - bw, 0.6, b, f, 0);
	return w;
}
static id rdLevel(int pct, int colour);
static id rdLvl(int mid, int pct, int colour) {    /* the battery's charge: green, orange from 20 %, red from 10 % */
	if (mid != RD_BATTERY || !colour || pct < 0) return rdLevel(pct, colour);
	return pct <= 10 ? rgba(0.90, 0.22, 0.20, 1.0) : pct <= 20 ? rgba(0.96, 0.62, 0.10, 1.0) : rgba(0.20, 0.70, 0.30, 1.0);
}
static CGFloat rdBars2(CGFloat x, int a, id ac, int b, id bc) {
	if (mon_pref_get_int("MenuBarStyle", 0, 2, 0) == 1) {   /* pills: one over the other */
		for (int i = 0; rdDraw && i < 2; i++) {
			int p = rdClamp(i ? b : a);
			CGFloat y = i ? 4.5 : 12.5;
			rdFill(rdRound(x, y, 24, 5, 2.5), rdTrack);
			if (p > 0) rdFill(rdRound(x, y, 5 + 19 * p / 100.0, 5, 2.5), i ? bc : ac);
		}
		return 24;
	}
	rdFillC = ac;
	CGFloat w = rdVBar(x, a) + 2.5;
	rdFillC = bc;
	return w + rdVBar(x + w, b);
}
static CGFloat rdRings2(CGFloat x, int a, id ac, int b, id bc) {   /* outer: load or charge, inner: temperature or power */
	CGFloat lw = mon_pref_get_int("MenuRingStyle", 0, 2, 0) == 2 ? 1.5 : 2.4, cx = x + 8.5, cy = RD_H / 2.0, va = rdClamp(a), vb = rdClamp(b);
	if (!rdDraw) return 17;
	rdArc(cx, cy, 6.8, 90, -270, 1, lw, rdTrack);
	if (va > 0) rdArc(cx, cy, 6.8, 90, 90 - 3.6 * va, 1, lw, ac);
	rdArc(cx, cy, 3.2, 90, -270, 1, lw, rdTrack);
	if (vb > 0) rdArc(cx, cy, 3.2, 90, 90 - 3.6 * vb, 1, lw, bc);
	return 17;
}
/* both histories in one well: a filled (or columns, or a faint line), b a line over it */
static CGFloat rdGraph2(CGFloat x, int a, id ac, int b, id bc, int w) {
	if (!rdDraw) return w;
	id o = rdRound(x + 0.5, 3.5, w - 1, 15, 2.0);
	((void (*)(id, SEL, CGFloat))objc_msgSend)(o, S("setLineWidth:"), 1.0);
	m0(rdAlpha(rdInk, 0.25), "set");
	m0(o, "stroke");
	int gst = mon_pref_get_int("MenuGraphStyle", 0, 2, 0);   /* 0 filled, 1 line, 2 columns */
	for (int s = 0; s < 2; s++) {
		int m = s ? b : a, n = rdHn[m], cap = w - 3;
		if (n > cap) n = cap;
		if (n < 2) continue;
		CGFloat step = (CGFloat)(w - 3) / (n - 1), cw = (CGFloat)(w - 3) / (n < 12 ? 12 : n);
		id p = m0(C("NSBezierPath"), "bezierPath");
		int fill = !s && gst == 0;
		if (fill) rdMove(p, x + 1.5, 4.5, 0);
		for (int i = 0; i < n; i++) {
			CGFloat h = 13.0 * rdHist[m][(rdHp[m] - n + i + RD_HIST) % RD_HIST] / 100.0;
			if (!s && gst == 2)
				rdFill(rdRound(x + w - 1.5 - (n - i) * cw, 4.5, cw * 0.7, h < 0.8 ? 0.8 : h, 0), rdAlpha(ac, 0.45));
			else
				rdMove(p, x + 1.5 + i * step, 4.5 + h, i > 0 || fill);
		}
		if (!s && gst == 2) continue;
		if (fill) {
			rdMove(p, x + w - 1.5, 4.5, 1);
			m0(p, "closePath");
			rdFill(p, rdAlpha(ac, 0.35));
			continue;
		}
		((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), 1.2);
		mLong(p, "setLineJoinStyle:", 1);
		m0(s ? bc : rdAlpha(ac, 0.5), "set");
		m0(p, "stroke");
	}
	return w;
}
static id rdLevel(int pct, int colour) {
	if (!colour || pct < 0) return rdInk;
	if (pct >= 90) return rgba(0.90, 0.22, 0.20, 1.0);
	if (pct >= 70) return rgba(0.96, 0.62, 0.10, 1.0);
	return rgba(0.20, 0.70, 0.30, 1.0);
}
/* istat8 (owner 16 Dec): the shapes (bars, graphs, rings, battery, icons)
   were drawn from y 3 to 19.5 of a 22 pt image; 10.4 - 10.9 put a status item image 1 - 2 pt higher and 11+ trims
   a tall image, so their tops were cut. Each shape is now drawn scaled about the bar's middle (RD_S): 4.3 - 17.7 pt,
   the height of the system's own status icons. Text is not scaled. The Keep Awake cup is drawn at RD_CUP_S. */
#define RD_S 0.84
#define RD_CUP_S 0.68
static void rdPush(CGFloat x, CGFloat s) {
	if (!rdDraw) return;
	m0(C("NSGraphicsContext"), "saveGraphicsState");
	id t = m0(C("NSAffineTransform"), "transform");
	((void (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(t, S("translateXBy:yBy:"), x, RD_H / 2.0);
	((void (*)(id, SEL, CGFloat))objc_msgSend)(t, S("scaleBy:"), s);
	((void (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(t, S("translateXBy:yBy:"), -x, -RD_H / 2.0);
	m0(t, "concat");
}
static void rdPop(void) { if (rdDraw) m0(C("NSGraphicsContext"), "restoreGraphicsState"); }
/* lays out (and with rdDraw draws) glyph, cup and items; returns the width */
static CGFloat rdLayout(id glyph, RdItem *it, int n, int cup, int colour) {
	int gw = mon_pref_get_int("MenuGraphWidth", 0, 2, 0), compact = rdBoolPref("MenuCompact", 0);
	CGFloat gap = compact ? 4.0 : 7.0, x = 0;
	id vf = rdFont(13.0, 0);
	if (glyph) {
		if (rdDraw) {
			NSRect r = {{0, (RD_H - 18.0) / 2.0}, {18.0, 18.0}}, z = {{0, 0}, {0, 0}};
			((void (*)(id, SEL, NSRect, NSRect, unsigned long, CGFloat))objc_msgSend)(glyph,
				S("drawInRect:fromRect:operation:fraction:"), r, z, 2 /* source over */, 1.0);
		}
		x = 18.0 + 4.0;
	}
	if (cup) {                                     /* istat8: smaller, and 4 pt more room after the e */
		if (glyph) x += 4.0;
		x = (CGFloat)(long)(x + 0.5);
		CGFloat cw = rdCup1(x);                    /* istat8b: real size, pixel grid */
		x += cw + gap;
	}
	int pst = mon_pref_get_int("MenuPercentStyle", 0, 2, 0);   /* 0 "61%", 1 small %, 2 no sign */
	for (int i = 0; i < n; i++) {
		RdItem *e = &it[i];
		char val[32], sub[32] = "";
		int mate = rdMate(e->id), two = mate >= 0 && e->v.ok && e->w.ok;   /* menumerge1 */
		RdItem one;
		if (mate >= 0 && !two && e->w.ok) {            /* only the mate reads: it stands alone */
			one = *e;
			one.v = e->w;
			e = &one;
		}
		int smallPct = e->v.ok && e->v.isp && pst == 1;
		snprintf(val, sizeof(val), "%s%s", e->v.ok ? e->v.txt : "\xE2\x80\x94",
			e->v.ok && e->v.isp && (pst == 0 || (pst == 1 && e->label == 1)) ? "%" : "");
		if (two)
			snprintf(sub, sizeof(sub), "%s%s", e->w.txt, e->w.isp && pst != 2 ? "%" : "");
		if (two && e->v.isp && pst == 1)
			snprintf(val, sizeof(val), "%s%%", e->v.txt);   /* at 9 pt the % sign is small already */
		int sa = two && rdSolid(e->id) == e->id ? e->v.pct : e->w.pct, sb = two && rdSolid(e->id) == e->id ? e->w.pct : e->v.pct;
		id ca = two ? rdLvl(rdSolid(e->id), sa, colour) : 0, cb = two ? rdLvl(rdOver(e->id), sb, colour) : 0;
		rdFillC = rdLvl(e->id, e->v.pct, colour);
		if (e->label == 3) {                       /* the metric's icon first (MenuIconStyle) */
			rdPush(x, RD_S);                       /* istat8: every shape scaled into 4.3 - 17.7 pt */
			CGFloat iw = rdIcon(e->id, x) * RD_S;
			rdPop();
			x += iw + 3;
		}
		if (e->style >= 1 && e->style <= 6) {
			CGFloat sw = 0;
			rdPush(x, RD_S);
			switch (e->style) {
			case 1: case 4: sw = two ? rdBars2(x, sa, ca, sb, cb) : rdVBar(x, e->v.pct); break;
			case 2: case 3:
				if (two) {
					if (colour) {                      /* the load blue, the charge by its level; the line orange */
						if (e->id != RD_BATTERY) ca = rgba(0.04, 0.48, 1.00, 1.0);
						cb = sb >= 90 ? cb : rgba(1.00, 0.58, 0.00, 1.0);
					}
					sw = rdGraph2(x, rdSolid(e->id), ca, rdOver(e->id), cb, gw == 0 ? 24 : gw == 2 ? 48 : 36);
					break;
				}
				sw = rdGraph(x, e->id, gw == 0 ? 24 : gw == 2 ? 48 : 36); break;
			case 5: sw = rdBattery(x, e->v.pct); break;
			case 6: sw = two ? rdRings2(x, sa, ca, sb, cb) : rdRing(x, e->v.pct); break;
			}
			rdPop();
			x += sw * RD_S + (e->style == 2 || e->style == 3 || e->style == 5 ? 4 : 3);
		}
		if (two && e->style != 4 && e->style != 2) {   /* menumerge1: two lines; the name, if any, before them */
			if (e->label == 1 || e->label == 2)
				x += rdText(x, 0, rdLbl[e->id], e->label == 1 ? rdFont(9.0, 1) : vf, 1) + 3;
			x += rdTwo(x, val, sub);
		} else if (e->style != 4 && e->style != 2) {
			if (e->label == 1)                     /* small name over the value */
				x += rdStacked(x, rdLbl[e->id], val);
			else {                                 /* 2: big name before the value; 0 and 3: the value alone */
				char b[48];
				snprintf(b, sizeof(b), "%s%s%s", e->label == 2 ? rdLbl[e->id] : "", e->label == 2 ? " " : "", val);
				x += rdText(x, 0, b, vf, 1);
				if (smallPct && e->label != 1)
					x += 0.5 + rdText(x + 0.5, 7.2, "%", rdFont(9.0, 0), 0);
			}
		} else
			x -= e->style == 4 ? 3 : 4;
		x += gap;
	}
	return x > gap ? x - gap + 1 : x;
}
static int rdDark(void) {                          /* the menu bar is dark (10.10 option, 10.14 Dark Mode) */
	extern void *dlsym(void *, const char *);
	CFStringRef *any = (CFStringRef *)dlsym((void *)-2, "kCFPreferencesAnyApplication");
	CFStringRef k = CFStringCreateWithCString(0, "AppleInterfaceStyle", kCFStringEncodingUTF8);
	CFTypeRef v = (any && k && darwinMajor() >= 14) ? CFPreferencesCopyAppValue(k, *any) : 0;
	char b[16] = "";
	int d = v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)v, b, sizeof(b),
		kCFStringEncodingUTF8) && b[0] == 'D';
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	return d;
}
/* xps-bar1: this item's own menu bar is dark. From macOS 11 the bar takes its ink from the wallpaper, not from Dark Mode */
static int rdBarDark(id item) {
	if (darwinMajor() < 20 || !item)
		return rdDark();
	id b = m0(item, "button");
	return b ? uiThDark(b) : rdDark();
}
/* a +1 copy of a template image in one colour (glyphs are black templates) */
static id rdTint(id img, id c) {
	extern void *dlsym(void *, const char *);
	void (*fill)(NSRect, unsigned long) = (void (*)(NSRect, unsigned long))dlsym((void *)-2, "NSRectFillUsingOperation");
	NSSize sz = ((NSSize (*)(id, SEL))objc_msgSend)(img, S("size"));
	id o = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
	NSRect r = {{0, 0}, sz}, z = {{0, 0}, {0, 0}};
	m0(o, "lockFocus");
	((void (*)(id, SEL, NSRect, NSRect, unsigned long, CGFloat))objc_msgSend)(img, S("drawInRect:fromRect:operation:fraction:"),
		r, z, 2, 1.0);
	if (fill) {
		m0(c, "set");
		fill(r, 5 /* NSCompositeSourceAtop */);
	}
	m0(o, "unlockFocus");
	return o;
}
/* +1 image of glyph + cup + items with the given ink */
static id rdImage(id glyph, RdItem *it, int n, int cup, int colour, id ink) {
	rdInk = ink;
	rdTrack = rdAlpha(ink, 0.28);
	rdDraw = 0;
	CGFloat w = rdLayout(glyph, it, n, cup, colour);
	NSSize sz = {w < 1 ? 1 : w, RD_H};
	id img = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
	m0(img, "lockFocus");
	rdDraw = 1;
	rdLayout(glyph, it, n, cup, colour);
	m0(img, "unlockFocus");
	return img;
}

static void riApply(RdItem *it, int n, int colour);
static int isCupApply(int show, int colour);      /* istat8: mon_istat.inc */
static void isSample(int mid, const RdVal *v);
/* from refresh(): t = today's title text; decides between the native title and the drawn image */
static void rdApply(const char *t) {
	RdItem it[RD_MAXITEMS];
	gShowReadings = rdBoolPref("ShowReadings", gShowReadings);   /* the pane may have switched them */
	int n = gShowReadings ? rdItems(it) : 0, needS = 0, what = 0, plain = 1, colour = mon_pref_get_int("MenuColor", 0, 1, 0);
	int cup = gAwOn && mon_pref_get_int("AwakeCup", 0, 1, 1);   /* owner: the cup only while Keep Awake runs */
	for (int i = 0; i < n; i++) {
		if (it[i].id == RD_CPU_TEMP || it[i].id == RD_GPU_TEMP || it[i].id == RD_MEMORY || it[i].id == RD_NETWORK)
			needS = 1;
		if (it[i].id == RD_GPU_TEMP) what |= MON_STATS_GPU;   /* menumerge1: the driver's registry data only where shown */
		if (it[i].id == RD_NETWORK) what |= MON_STATS_NET;
		if (rdMate(it[i].id) >= 0)
			plain = 0;                             /* two lines need the drawn image */
		if (it[i].style || it[i].label == 1 || it[i].label == 3)
			plain = 0;
	}
	if (mon_pref_get_int("MenuPercentStyle", 0, 2, 0) == 1)
		plain = 0;                                 /* the small % sign needs the drawn image */
	if (needS) {
		if (!rdHaveS) { rdS.gpu_pct = rdS.gpu_mem_pct = MON_NA; rdS.vram_used = rdS.vram_free = -1; }
		mon_stats_part(&rdS, MON_STATS_BASE | what);
		rdHaveS = 1;
	}
	int sep = n > 0 && rdBoolPref("MenuSeparateItems", 1);   /* owner 10 Dec: one item and menu per reading */
	for (int i = 0; i < n; i++) {
		rdValue(it[i].id, &it[i].v);
		it[i].w = it[i].v;
		if (rdMate(it[i].id) >= 0)
			rdValue(rdMate(it[i].id), &it[i].w);
		if (sep || it[i].style == 2 || it[i].style == 3)   /* history for graphs that are shown (and the menus) */
			for (int m = it[i].id; m >= 0; m = rdMate(m)) {
				const RdVal *v = m == it[i].id ? &it[i].v : &it[i].w;
				rdRaw[m][rdHp[m]] = v->raw;
				rdHist[m][rdHp[m]] = (unsigned char)(v->pct < 0 ? 0 : v->pct);
				rdHp[m] = (rdHp[m] + 1) % RD_HIST;
				if (rdHn[m] < RD_HIST) rdHn[m]++;
				isSample(m, v);                    /* istat8: network in / out, the last hour */
			}
	}
	riApply(sep ? it : 0, sep ? n : 0, colour);  /* mon_readitems.inc: the per-reading items (or none) */
	if (isCupApply(cup && rdBoolPref("MenuSeparateItems", 1), colour))   /* istat8: the cup is its own item */
		cup = 0;
	if (sep)
		n = 0;                                     /* the icon item keeps only the glyph and the cup */
	if (!cup && (n == 0 || (plain && !colour))) {
		char b[220] = "", one[64];
		if (n > 0 && t) {                          /* value text: the items in order, two spaces apart */
			for (int i = 0; i < n; i++) {
				snprintf(one, sizeof(one), "%s%s%s%s", i ? "  " : " ", it[i].label == 2 ? rdLbl[it[i].id] : "",
					it[i].label == 2 ? " " : "", it[i].v.ok ? it[i].v.txt : "\xE2\x80\x94");
				size_t l = strlen(b);
				snprintf(b + l, sizeof(b) - l, "%s%s%s", one, it[i].v.ok && it[i].v.isp &&
					mon_pref_get_int("MenuPercentStyle", 0, 2, 0) != 2 ? "%" : "",
					it[i].id == RD_FAN && it[i].label != 2 ? " rpm" : "");
			}
		}
		if (rdImageOn) {
			rdImageOn = 0;
			applyIcon(1);                          /* the plain glyph back */
		}
		itemSet("setTitle:", ns(b));
		return;
	}
	/* drawn: glyph + cup + items in one image */
	int fl = flat(), dark = rdBarDark(gItem);
	id galt = 0, g = glyphImage(gIconStyle >= 0 ? gIconStyle : mon_pref_get_int("MenuIcon", 0, 5, 0))   /* +1: released below */, img, alt = 0;   /* XPS: one template glyph */
	int tmpl = !colour && galt == 0 && fl;        /* a template glyph: one template image, the system tints it */
	if (tmpl)
		img = rdImage(g, it, n, cup, 0, grey(0.0));
	else {
		id ink = dark ? grey(1.0) : grey(fl ? 0.0 : 0.13);
		id gi = galt ? g : rdTint(g, ink), ga = galt ? galt : rdTint(g, grey(1.0));
		img = rdImage(gi, it, n, cup, colour, ink);
		alt = rdImage(ga, it, n, cup, colour, grey(1.0));
		if (!galt) { m0(gi, "release"); m0(ga, "release"); }
	}
	if (tmpl)                                      /* integrate: setTemplate: is 10.5+ (tmpl is 0 on 10.4); a new image is not a template */
		mBool(img, "setTemplate:", 1);
	itemSet("setTitle:", ns(""));
	itemSet("setImage:", img);
	itemSet("setAlternateImage:", alt);
	m0(img, "release");
	if (alt) m0(alt, "release");
	m0(g, "release");
	if (galt) m0(galt, "release");
	rdImageOn = 1;
}
