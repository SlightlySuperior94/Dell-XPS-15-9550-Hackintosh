/* ---- readings7f (owner, 10 Dec
   , and improve the designs): the "Menu Bar & Keys…" sheet. Three pages: Readings (what shows, how,
   in which order), Look (how every reading is drawn, the menu bar icon, the on-screen display) and Keep Awake. The keys
   are AspireSMC's (build/menu-readings/CONTRACT.md) in org.xpssmc.monitor; the menu bar app reads them on its next
   refresh (5 s at most) and Keep Awake's command within a second. No key is ever removed; nothing here keeps the
   laptop awake by itself. Opened from Keyboard & BIOS, and from the menu bar app (PaneOpen = "menubar"). ---- */
#define MB_W 620
#define MB_WIDE (MB_W - 2 * COL_L)                 /* a card across the sheet */
#define MB_PAGES 3
/* istat9: + weather (text only, off until ticked); no clock (owner, 24 Dec). menus1 (owner, 31 Dec
   ): one row each; the old ids go to the row that has them now */
enum { RD_CPU, RD_CLOCK, RD_GPU, RD_FAN, RD_BAT, RD_MEM, RD_NET, RD_DISK, RD_WX, RD_N };
static const char *const kRdId[RD_N] = {"cpu_temp", "cpu_clock", "gpu_temp", "fan", "battery", "memory", "network", "disk",
	"weather"};
static const char *const kRdName[RD_N] = {"Processor", "Processor speed", "Graphics", "Fan speed", "Battery", "Memory used",
	"Network", "Disk activity", "Weather"};
static const char *const kRdTip[RD_N] = {"Processor temperature and load.", 0, "Graphics temperature and load.", 0,
	"Battery charge and power.", 0, 0, 0,
	"The weather outside. It asks Open-Meteo.com every half hour, by your time zone\xE2\x80\x99s city."};
static const struct { const char *was; int now; } kRdOld[2] = {{"cpu_load", RD_CPU}, {"power", RD_BAT}};
static const char *const kRdStyle[7] = {"Number", "Number and Bar", "Graph", "Graph and Number", "Bar Only",
	"Battery Icon", "Ring and Number"};
static const char *const kRdLabel[4] = {"No Name", "Name Above", "Name Before", "Icon"};
#define RD_LOOK 8
static const struct { const char *key; int def, n; const char *name, *item[3], *tip; } kRdLook[RD_LOOK] = {
	{"MenuColor", 0, 2, "Colour", {"Like the Menu Bar", "By Level"}, "By Level: green, then amber from 70 % of the range "
		"and red from 90 %."},
	{"MenuTempUnit", 0, 2, "Temperature", {"Celsius", "Fahrenheit"}, "The unit for the temperatures."},
	{"MenuGraphWidth", 0, 3, "Graph width", {"Narrow", "Normal", "Wide"}, "How wide each graph and bar is."},
	{"MenuGraphStyle", 0, 3, "Graphs", {"Filled", "Line", "Columns"}, "How a graph draws the last few minutes."},
	{"MenuBarStyle", 0, 3, "Bars", {"Rounded", "Pill", "Segments"}, "Rounded: a small upright bar. Pill: across. "
		"Segments: in steps."},
	{"MenuRingStyle", 0, 3, "Rings", {"Thick", "Pie", "Thin"}, "How a ring shows a percentage."},
	{"MenuIconStyle", 0, 2, "Icons", {"Outline", "Filled"}, "The readings\xE2\x80\x99 icons, used when a reading\xE2\x80\x99" "s Name is set to Icon."},
	{"MenuPercentStyle", 0, 3, "Percent sign", {"61%", "61 with a small %", "61"}, "How a percentage is written."},
};
static const char *const kAwLen[6] = {"Until Turned Off", "15 Minutes", "30 Minutes", "1 Hour", "2 Hours", "5 Hours"};
static const int kAwMin[6] = {0, 15, 30, 60, 120, 300};
static const char *const kAwBat[5] = {"Never", "At 10 %", "At 20 %", "At 30 %", "At 50 %"};
static const int kAwPct[5] = {0, 10, 20, 30, 50};
static const char *const kAwCup[3] = {"Teacup", "Teacup From Above", "Mug"};
static int gRdOrd[RD_N], gRdOn[RD_N], gRdRow[RD_N], gRdRows, gMbPage;
static char gRdExtra[256];                         /* ids in MenuItems this pane does not know: kept as they were */
static id gMbSheet, gMbSeg, gMbPg[MB_PAGES], gMbDone, gMbNote, gRdBox[RD_N], gRdSty[RD_N], gRdLbl[RD_N], gRdNm[RD_N], gRdIc[RD_N],
	gRdShow, gRdSep, gRdCompact, gRdLook[RD_LOOK], gMbIcon, gMbOsd, gAwSt, gAwLen, gAwGo, gAwStop, gAwDisp, gAwLid, gAwBat,
	gAwCupSw, gAwCupSt;
static CGFloat gMbH[MB_PAGES], gMbVis;              /* istat9: the page's height, and how much of it shows */
static unsigned gAwSeq;
#define RDD_ADD(c, s, i, t) class_addMethod(c, s, i, t)
#define RDD_DONE(c) objc_registerClassPair(c)
#include "rddrag.h"                              /* read30 (owner, 30 Dec): the rows are dragged into order */
#define RD_ROW 33                                  /* tchsw1: was 25, too tight to drag */
#define RD_IN ((RD_ROW - 25) / 2)                  /* keeps a row's controls in its middle */

static int rdHave(int i) {                         /* what this laptop has (the readings the menu bar app can draw) */
	switch (i) {
	case RD_CLOCK: return !na(gR.cpu_mhz[0]);
	case RD_GPU: return !na(gR.gpu_t) || !na(gR.ec_gpu_t);
	case RD_FAN: return !na(gR.fan_rpm);
	case RD_BAT: return gR.bat_present == 1;
	default: return 1;                             /* load, memory, network, disk, weather: no driver needed */
	}
}
static unsigned rdStyles(int i) {                  /* 0-4 every reading, 5 the battery, 6 the percentages */
	unsigned m = 0x1F;
	if (i == RD_WX)                                /* istat9: the weather is text */
		return 1;
	if (i == RD_BAT)
		m |= 1u << 5;
	if (i == RD_CPU || i == RD_GPU || i == RD_FAN || i == RD_BAT || i == RD_MEM)
		m |= 1u << 6;
	return m;
}
static int prefBool(const char *key, int def) {    /* ShowReadings / MenuCompact / MenuSeparateItems: bool or number */
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef app = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	if (app)
		mon_pref_sync_once(app);
	CFTypeRef v = (k && app) ? CFPreferencesCopyAppValue(k, app) : 0;
	int x = def, n = 0;
	if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
		x = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
	else if (v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &n))
		x = n != 0;
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (app) CFRelease(app);
	return x;
}
static void prefSetBool(const char *key, int on) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef app = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	if (k && app) {
		CFPreferencesSetAppValue(k, on ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse, app);
		CFPreferencesAppSynchronize(app);
	}
	if (k) CFRelease(k);
	if (app) CFRelease(app);
}
static void rdKey(char *b, size_t n, const char *what, int i) { snprintf(b, n, "Menu%s_%s", what, kRdId[i]); }
static void rdRowsMap(void) {
	gRdRows = 0;
	for (int k = 0; k < RD_N; k++)
		if (rdHave(gRdOrd[k]))
			gRdRow[gRdRows++] = gRdOrd[k];
}
/* menus1: a list from before: cpu_load and power become cpu_temp and battery at their first place, and the look of the one
   that stood first stays, as the menu app shows such a list (its rdItems; only this page writes the new one) */
static int rdOldIds(char *s, size_t n) {
	char out[256] = "", now[64], k[64];
	size_t o = 0;
	int moved = 0;
	for (int q = 0; q < 2; q++) {
		snprintf(now, sizeof(now), ",%s,", kRdOld[q].was);
		snprintf(out, sizeof(out), ",%s,", s);
		if (!strstr(out, now))
			continue;
		moved = 1;
		snprintf(now, sizeof(now), ",%s,", kRdId[kRdOld[q].now]);
		const char *kept = strstr(out, now);
		snprintf(now, sizeof(now), ",%s,", kRdOld[q].was);
		if (!kept || strstr(out, now) < kept)
			for (int t = 0; t < 2; t++) {
				snprintf(k, sizeof(k), "Menu%s_%s", t ? "Label" : "Style", kRdOld[q].was);
				int x = mon_pref_get_int(k, 0, t ? 3 : 6, t ? 3 : 2);
				rdKey(k, sizeof(k), t ? "Label" : "Style", kRdOld[q].now);
				mon_pref_set_int(k, x);
			}
	}
	if (!moved)
		return 0;
	out[0] = 0;
	for (const char *p = s; *p; ) {
		size_t l = 0;
		while (p[l] && p[l] != ',')
			l++;
		snprintf(now, sizeof(now), "%.*s", (int)(l < 60 ? l : 60), p);
		for (int q = 0; q < 2; q++)
			if (!strcmp(now, kRdOld[q].was))
				snprintf(now, sizeof(now), "%s", kRdId[kRdOld[q].now]);
		char all[260], one[70];
		snprintf(all, sizeof(all), ",%s,", out);
		snprintf(one, sizeof(one), ",%s,", now);
		if (now[0] && !strstr(all, one) && o + strlen(now) + 2 < sizeof(out))
			o += (size_t)snprintf(out + o, sizeof(out) - o, "%s%s", o ? "," : "", now);
		p += l + (p[l] == ',');
	}
	snprintf(s, n, "%s", out);
	return 1;
}
static void rdLoad(void) {                         /* MenuItems: the shown readings in order, then the rest */
	char s[256], *p = s;
	int used[RD_N] = {0}, n = 0;
	size_t xo = 0;
	gRdExtra[0] = 0;
	if (mon_pref_get_str("MenuItems", s, sizeof(s)) != 0 || !s[0])
		snprintf(s, sizeof(s), "cpu_temp,fan");
	else if (rdOldIds(s, sizeof(s)))
		mon_pref_set_str("MenuItems", s);
	while (*p) {
		while (*p == ',' || *p == ' ')
			p++;
		char *e = p;
		while (*e && *e != ',')
			e++;
		size_t l = (size_t)(e - p);
		int hit = 0;
		for (int i = 0; i < RD_N && l; i++)
			if (strlen(kRdId[i]) == l && !strncmp(kRdId[i], p, l)) {
				if (!used[i])
					gRdOrd[n++] = i;
				used[i] = hit = 1;
				break;
			}
		if (!hit && l && !(l == 4 && !strncmp(p, "none", 4)) && xo + l + 2 < sizeof(gRdExtra))
			xo += (size_t)snprintf(gRdExtra + xo, sizeof(gRdExtra) - xo, ",%.*s", (int)l, p);
		p = e;
	}
	for (int i = 0; i < RD_N; i++) {
		gRdOn[i] = used[i];
		if (!used[i])
			gRdOrd[n++] = i;
	}
	rdRowsMap();
}
static void rdSaveItems(void) {
	char s[256];
	size_t o = 0;
	s[0] = 0;
	for (int k = 0; k < RD_N; k++)
		if (gRdOn[gRdOrd[k]] && o + 16 < sizeof(s))
			o += (size_t)snprintf(s + o, sizeof(s) - o, "%s%s", o ? "," : "", kRdId[gRdOrd[k]]);
	if (gRdExtra[0] && o + strlen(gRdExtra) < sizeof(s))
		snprintf(s + o, sizeof(s) - o, "%s", o ? gRdExtra : gRdExtra + 1);
	mon_pref_set_str("MenuItems", s[0] ? s : "none");   /* never "" (that would remove the key) */
}
static void mbNote(const char *t) { setStr(gMbNote, "setStringValue:", t); }
static int rdShown(void) {                         /* the first rows: those in the menu bar */
	int on = 0;
	for (int r = 0; r < gRdRows; r++)
		on += gRdOn[gRdRow[r]];
	return on;
}
static id rdIcon(int i) {                          /* read30: kept for good, small pictures; the drawn one where the release has no symbol */
	static id img[RD_N];
	static const struct { const char *a, *b; int k; } ic[RD_N] = {{"cpu", 0, MON_ICON_CPU},
		{"speedometer", 0, MON_ICON_CPU}, {"cube", 0, MON_ICON_GPU}, {"fan", "wind", MON_ICON_FAN}, {"battery.100", 0, MON_ICON_BATTERY},
		{"memorychip", 0, MON_ICON_MEMORY}, {"arrow.up.arrow.down", 0, MON_ICON_NET},
		{"internaldrive", 0, MON_ICON_SDCARD}, {"cloud.sun", 0, MON_ICON_SUN}};
	if (!img[i] && uiDarwin() >= 20 && liveDarwinX() >= 20 && !(img[i] = xsymNamed(ic[i].a, 12.0)))
		img[i] = xsymNamed(ic[i].b, 12.0);
	if (!img[i])
		img[i] = (id)mon_icon_image(ic[i].k, 14.0, 0.34);
	if (img[i])
		mBool(img[i], "setTemplate:", 1);
	return img[i];
}
static void rdFill(void) {                         /* the rows show the readings in their order */
	int show = prefBool("ShowReadings", 0);
	for (int r = 0; r < gRdRows; r++) {
		int i = gRdRow[r], on = gRdOn[i];
		char k[64];
		setStr(gRdNm[r], "setStringValue:", kRdName[i]);
		if (responds(gRdd.row[r], "setAccessibilityLabel:")) {
			snprintf(k, sizeof(k), "Reorder %s", kRdName[i]);
			setStr(gRdd.row[r], "setAccessibilityLabel:", k);
		}
		m1(gRdNm[r], "setTextColor:", !show ? m0(C("NSColor"), "disabledControlTextColor") : on ? uiTextColor() : uiSecondaryColor());
		m1(gRdIc[r], "setImage:", rdIcon(i));      /* sel-ok: an NSImageView (10.0) */
		setStr(gRdBox[r], "setToolTip:", kRdTip[i] ? kRdTip[i] : "Shows this reading in the menu bar.");
		mLong(gRdBox[r], "setState:", on);
		mBool(gRdBox[r], "setEnabled:", show);
		rdKey(k, sizeof(k), "Style", i);
		int st = mon_pref_get_int(k, 0, 6, 2), sel = 0;   /* gdef1: Graph, as in the menu app */
		m0(gRdSty[r], "removeAllItems");
		for (int s = 0, j = 0; s < 7; s++)
			if (rdStyles(i) & (1u << s)) {
				setStr(gRdSty[r], "addItemWithTitle:", kRdStyle[s]);
				mLong(m1(gRdSty[r], "itemAtIndex:", (id)(long)j), "setTag:", s);
				if (s == st)
					sel = j;
				j++;
			}
		mLong(gRdSty[r], "selectItemAtIndex:", sel);
		mBool(gRdSty[r], "setHidden:", !on || i == RD_WX);   /* istat9: nothing to choose; read30: nor for one that is off */
		rdKey(k, sizeof(k), "Label", i);
		mLong(gRdLbl[r], "selectItemAtIndex:", mon_pref_get_int(k, 0, 3, 3));   /* gdef1: Icon */
		mBool(gRdLbl[r], "setHidden:", !on);
		mBool(gRdSty[r], "setEnabled:", show);
		mBool(gRdLbl[r], "setEnabled:", show);
	}
	rddState(rdShown(), show);
	uiToggleSet(gRdShow, show);
	uiToggleSet(gRdSep, prefBool("MenuSeparateItems", 1));
	uiToggleSet(gRdCompact, prefBool("MenuCompact", 0));
	mBool(gRdSep, "setEnabled:", show);
	mBool(gRdCompact, "setEnabled:", show);
}
/* read30, as the Acer pane's rdPut / rdDrop: reading i in the menu bar (on) or not, in front of the reading `before` (-1: after
   the others). The shown ones come first, in the menu bar's order; the rest follow in the standard order, as rdLoad() reads them. */
static void rdPut(int i, int on, int before) {
	int was[RD_N], old[RD_N], ord[RD_N], n = 0;
	for (int k = 0; k < RD_N; k++)
		was[k] = old[k] = -1;
	for (int r = 0; r < gRdRows; r++)
		was[gRdRow[r]] = r;
	gRdOn[i] = on;
	for (int k = 0; k < RD_N; k++) {
		int o = gRdOrd[k];
		if (on && o == before)
			ord[n++] = i;
		if (o != i && gRdOn[o])
			ord[n++] = o;
	}
	if (on && before < 0)
		ord[n++] = i;
	for (int k = 0; k < RD_N; k++)
		if (!gRdOn[k])
			ord[n++] = k;
	if (n != RD_N)                                 /* can't be: `before` is one of the shown */
		return;
	for (int k = 0; k < RD_N; k++)
		gRdOrd[k] = ord[k];
	rdRowsMap();
	rdFill();
	rdSaveItems();
	for (int r = 0; r < gRdRows; r++)
		old[r] = was[gRdRow[r]];
	rddSlide(old);
}
#define RD_LAST "At least one reading stays chosen. To show none, turn off Show readings in the menu bar."
/* a row let go at another place: among the shown ones it takes that place (one that was off is turned on), below them it
   is turned off; the last one shown stays */
static void rdDrop(int from, int to) {
	int s = rdShown(), i, on, was;
	if (from < 0 || from >= gRdRows || to < 0 || to >= gRdRows)
		return;
	i = gRdRow[from];
	was = gRdOn[i];
	if (was)
		on = to < s || s == 1, s--;
	else
		on = to < s;
	int at = to < s ? to : s, next = at + (from <= at);   /* its place among the other shown ones; the row there now, the held one left out */
	rdPut(i, on, on && at < s ? gRdRow[next] : -1);
	mbNote(was && !s && to > 0 ? RD_LAST : on != was ? on ? "Added. The menu bar shows it within 5 seconds." : "Removed from the menu bar." :
		on && from != to ? "New order saved. The menu bar follows within 5 seconds." : "");
}
static void rdUpT(id self, SEL _cmd, id sender) {  /* the row's right-click menu */
	int r = (int)mGetLong(sender, "tag");
	if (r > 0 && r < rdShown()) rdDrop(r, r - 1);
}
static void rdDownT(id self, SEL _cmd, id sender) {
	int r = (int)mGetLong(sender, "tag");
	if (r >= 0 && r < rdShown() - 1) rdDrop(r, r + 1);
}
static void rdBoxT(id self, SEL _cmd, id sender) {
	long r = mGetLong(sender, "tag");
	if (r < 0 || r >= gRdRows)
		return;
	int i = gRdRow[r], on = mGetLong(sender, "state") != 0;
	if (!on && gRdOn[i] && rdShown() <= 1) {       /* the last one stays: "Show readings" hides them all */
		mLong(sender, "setState:", 1);
		mbNote(RD_LAST);
		return;
	}
	rdPut(i, on, -1);
	mbNote(on ? "Added. The menu bar shows it within 5 seconds." : "Removed from the menu bar.");
}
static void rdStyT(id self, SEL _cmd, id sender) {
	long r = mGetLong(sender, "tag");
	if (r < 0 || r >= gRdRows)
		return;
	char k[64];
	rdKey(k, sizeof(k), "Style", gRdRow[r]);
	mon_pref_set_int(k, (int)mGetLong(m0(sender, "selectedItem"), "tag"));
	mbNote("The menu bar shows the new look within 5 seconds.");
}
static void rdLblT(id self, SEL _cmd, id sender) {
	long r = mGetLong(sender, "tag");
	if (r < 0 || r >= gRdRows)
		return;
	char k[64];
	rdKey(k, sizeof(k), "Label", gRdRow[r]);
	mon_pref_set_int(k, (int)mGetLong(sender, "indexOfSelectedItem"));
	mbNote("The menu bar shows the new look within 5 seconds.");
}
static void rdSwT(id self, SEL _cmd, id sender) {   /* tag 0 ShowReadings, 1 MenuSeparateItems, 2 MenuCompact */
	static const char *const key[3] = {"ShowReadings", "MenuSeparateItems", "MenuCompact"};
	long t = mGetLong(sender, "tag");
	if (t < 0 || t > 2)
		return;
	prefSetBool(key[t], uiToggleOn(sender));
	rdFill();
	mbNote(t == 0 ? (uiToggleOn(sender) ? "Readings shown in the menu bar within 5 seconds." : "Readings hidden: the menu bar "
		"shows only the icon.") : "The menu bar changes within 5 seconds.");
}
static void rdLookT(id self, SEL _cmd, id sender) {
	long t = mGetLong(sender, "tag");
	if (t < 0 || t >= RD_LOOK)
		return;
	mon_pref_set_int(kRdLook[t].key, (int)mGetLong(sender, "indexOfSelectedItem"));
	mbNote("The menu bar shows the new look within 5 seconds.");
}
/* Keep Awake: the pane writes AwakeCommand ("<minutes>/<stamp>", "off/<stamp>"); the menu bar app does the keeping
   awake and writes AwakeActive / AwakeUntil */
static int awIdx(const int *v, int n, int x) {
	for (int i = 0; i < n; i++)
		if (v[i] == x)
			return i;
	return 0;
}
static void awCmd(const char *what) {
	char s[64];
	snprintf(s, sizeof(s), "%s/%ld-%u", what, (long)CFAbsoluteTimeGetCurrent(), ++gAwSeq);
	mon_pref_set_str("AwakeCommand", s);
	notify_post("org.xpssmc.monitor.awake");       /* the menu app looks only every 5 s by itself (xps-1222br) */
}
static void awSync(void) {                         /* the state line and buttons, from what the app wrote */
	if (!gAwSt)
		return;
	int on = mon_pref_get_int("AwakeActive", 0, 1, 0), until = mon_pref_get_int("AwakeUntil", 0, 0x7fffffff, 0);
	char t[160];
	if (!on)
		snprintf(t, sizeof(t), "Off: the laptop sleeps as set in %s settings.", liveDarwinX() >= 22 ? "Battery" : "Energy Saver");
	else if (until <= 0)
		snprintf(t, sizeof(t), "On until you turn it off.");
	else {
		long left = (long)((double)until - CFAbsoluteTimeGetCurrent()) / 60 + 1;   /* pv4 (X5): "On: 1 h 58 min left." */
		left = left > 0 ? left : 1;
		if (left >= 60)
			snprintf(t, sizeof(t), "On: %ld h %ld min left.", left / 60, left % 60);
		else
			snprintf(t, sizeof(t), "On: %ld min left.", left);
	}
	setStr(gAwSt, "setStringValue:", t);
	mBool(gAwStop, "setEnabled:", on);
	setStr(gAwGo, "setTitle:", on ? "Start Again" : "Start");
}
static void awGoT(id self, SEL _cmd, id sender) {
	long i = mGetLong(gAwLen, "indexOfSelectedItem");
	char m[16];
	i = i < 0 || i > 5 ? 0 : i;
	mon_pref_set_int("AwakeDefaultMin", kAwMin[i]);
	snprintf(m, sizeof(m), "%d", kAwMin[i]);
	awCmd(m);
	mbNote("Keep Awake starts within a second. The cup in the menu bar shows it is on.");
}
static void awStopT(id self, SEL _cmd, id sender) {
	awCmd("off");
	mbNote("Keep Awake stops within a second.");
}
static void awOptT(id self, SEL _cmd, id sender) {   /* tag 0 display, 1 lid, 2 cup (switches); 3 battery, 4 cup look */
	long t = mGetLong(sender, "tag"), i = t >= 3 ? mGetLong(sender, "indexOfSelectedItem") : -1;   /* click gate: tags 0-2 are NSSwitches on 10.15+ (no indexOfSelectedItem: it threw) */
	if (t == 0) mon_pref_set_int("AwakeDisplay", uiToggleOn(sender));
	else if (t == 1) mon_pref_set_int("AwakeLid", uiToggleOn(sender));
	else if (t == 2) mon_pref_set_int("AwakeCup", uiToggleOn(sender));
	else if (t == 3 && i >= 0 && i < 5) mon_pref_set_int("AwakeBatteryStop", kAwPct[i]);
	else if (t == 4 && i >= 0 && i < 3) mon_pref_set_int("AwakeCupStyle", (int)i);
	mbNote("Saved. Keep Awake uses it from now on.");
}
static void mbSync(void) {                         /* every control from the keys (open, and the pane's refresh) */
	if (!gMbSheet)
		return;
	for (int t = 0; t < RD_LOOK; t++)
		mLong(gRdLook[t], "selectItemAtIndex:", mon_pref_get_int(kRdLook[t].key, 0, kRdLook[t].n - 1, kRdLook[t].def));
	mLong(gMbIcon, "selectItemAtIndex:", mon_pref_get_int("MenuIcon", 0, 5, 0));
	uiToggleSet(gMbOsd, mon_pref_get_int("ShowOSD", 0, 1, 1));
	mLong(gAwLen, "selectItemAtIndex:", awIdx(kAwMin, 6, mon_pref_get_int("AwakeDefaultMin", 0, 300, 0)));
	uiToggleSet(gAwDisp, mon_pref_get_int("AwakeDisplay", 0, 1, 1));
	uiToggleSet(gAwLid, mon_pref_get_int("AwakeLid", 0, 1, 0));
	uiToggleSet(gAwCupSw, mon_pref_get_int("AwakeCup", 0, 1, 1));
	mLong(gAwBat, "selectItemAtIndex:", awIdx(kAwPct, 5, mon_pref_get_int("AwakeBatteryStop", 0, 50, 20)));
	mLong(gAwCupSt, "selectItemAtIndex:", mon_pref_get_int("AwakeCupStyle", 0, 2, 0));
	rdFill();
	awSync();
}
static void mbShow(int k) {                        /* xsym1: the sheet takes each page's own height */
	k = k < 0 || k >= MB_PAGES ? 0 : k;
	gMbPage = k;
	for (int i = 0; i < MB_PAGES; i++)
		mBool(gMbPg[i], "setHidden:", i != k);
	CGFloat h = 52 + gMbH[k] + 56;                 /* xsym1 (Tahoe shots): each page its own height, no empty half */
	id pw = gMain ? m0(gMain, "window") : 0;          /* pv16 (7m-b fit rule): never taller than the window it hangs from */
	if (pw) {
		NSRect pc = ((NSRect (*)(id, SEL))objc_msgSend_stret)(m0(pw, "contentView"), S("frame"));
		if (pc.size.height > 200 && h > pc.size.height)
			h = pc.size.height;
	}
	gMbVis = h - 52 - 56;                          /* istat9: a page taller than that scrolls; Done used to fall off the sheet */
	((void (*)(id, SEL, NSRect))objc_msgSend)(gMbPg[k], S("setFrame:"), R(0, 52, MB_W, gMbVis));
	NSRect f = ((NSRect (*)(id, SEL))objc_msgSend_stret)(gMbSheet, S("frame"));
	NSRect c = ((NSRect (*)(id, SEL, NSRect))objc_msgSend_stret)(gMbSheet, S("contentRectForFrameRect:"), f);
	CGFloat dh = h - c.size.height;
	f.size.height += dh;
	f.origin.y -= dh;
	((void (*)(id, SEL, NSRect, BOOL, BOOL))objc_msgSend)(gMbSheet, S("setFrame:display:animate:"), f, 1, 0);   /* pv4: no animation (footer out of step) */
	mon_pref_set_int("PaneMenuBarPage", k);
}
static void mbLayoutBottom(void);
static void mbNoteStart(void) {                    /* grip1: the rows' help tag covered the pop-ups beside it */
	mbNote(gMbPage ? "Changes apply right away." : "Drag a reading to change the order. The ones below the line aren\xE2\x80\x99t shown. Changes apply right away.");
}
static void mbSegT(id self, SEL _cmd, id sender) {    /* 1216c: Done and the note follow the page's height */
	mbShow((int)mGetLong(sender, "selectedSegment"));
	mbLayoutBottom();
	mbNoteStart();
}
static id mbPop(id v, CGFloat x, CGFloat y, CGFloat lw, CGFloat pw, const char *name, const char *const *items, int n,
	const char *action, long tag, const char *tipText) {
	id l = name ? label(v, R(x - 2, y + 4, lw, 17), name, 12.0, 0, grey(0.42), 0) : 0;
	id p = popup(v, R(x + lw, y, pw, 24), (const char **)items, n, action, tag);
	if (tipText) {
		setStr(p, "setToolTip:", tipText);
		if (l) setStr(l, "setToolTip:", tipText);
	}
	return keep(p);
}
static CGFloat mbPageReadings(id v) {
	CGFloat y = 6, x = COL_L;
	gCardWide = MB_WIDE;
	y = section(v, x, y, "In the menu bar", MON_ICON_DISPLAY);
	gRdShow = toggle(v, R(x - 2, y - 2, MB_WIDE + 1, 22), "Show readings in the menu bar", "rdSw:", 0);
	uiToggleTip(gRdShow, "Off: the menu bar shows only the XPSSMC icon (and the cup while Keep Awake is on).");
	gRdSep = toggle(v, R(x - 2, y + 22, MB_WIDE + 1, 22), "Each reading as its own menu bar item", "rdSw:", 1);
	uiToggleTip(gRdSep, "Each gets its own menu with a graph, highs and lows. Off: all sit beside the icon.");
	gRdCompact = toggle(v, R(x - 2, y + 46, MB_WIDE + 1, 22), "Tighter spacing", "rdSw:", 2);
	uiToggleTip(gRdCompact, "Less space between the readings, for a full menu bar.");
	y += 74;
	y = section(v, x, y + 10, "Readings", MON_ICON_CPU);
	CGFloat rx = x - 6, rw = MB_WIDE + 12, lx = rw - RDD_GRIP - 4 - 124, sx = lx - 6 - 160;   /* read30: a row runs from edge to edge of the card */
	label(v, R(rx + sx + 4, y - 24, 150, 14), "Shown as", 10.0, 0, grey(0.45), 0);   /* on the title line */
	label(v, R(rx + lx + 4, y - 24, 110, 14), "Name", 10.0, 0, grey(0.45), 0);
	rddBegin(gRdRows, rdShown(), 1, rdDrop, gSelf, S("rdUp:"), S("rdDown:"));
	for (int r = 0; r < gRdRows; r++, y += RD_ROW) {
		id w = rddRow(v, r, R(rx, y, rw, RD_ROW));
		if (w && responds(w, "setAccessibilityElement:") && responds(w, "setAccessibilityRole:")) {   /* grip1: Touch Assist and VoiceOver know it by this */
			mBool(w, "setAccessibilityElement:", 1);
			setStr(w, "setAccessibilityRole:", "AXHandle");   /* NSAccessibilityHandleRole */
		}
		id b = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(6, 3 + RD_IN, 18, 18));   /* a list's cell: a check box, as in macOS's own lists */
		mLong(b, "setButtonType:", 3);             /* NSSwitchButton */
		setStr(b, "setTitle:", "");
		mLong(b, "setTag:", r);
		m1(b, "setTarget:", gSelf);
		mSel(b, "setAction:", S("rdBox:"));
		m1(w, "addSubview:", b);
		gRdBox[r] = keep(b);
		m0(b, "release");
		pictureTint(w, R(30, 4 + RD_IN, 17, 17), 0);
		gRdIc[r] = keep(gSecPic);
		gRdNm[r] = keep(label(w, R(53, 4 + RD_IN, sx - 8 - 53, 17), kRdName[gRdRow[r]], 12.0, 0, uiTextColor(), 0));
		gRdSty[r] = mbPop(w, sx, 1 + RD_IN, 0, 160, 0, kRdStyle, 1, "rdSty:", r, "How this reading looks in the menu bar.");
		gRdLbl[r] = mbPop(w, lx, 1 + RD_IN, 0, 124, 0, kRdLabel, 4, "rdLbl:", r, "Its name above the number, before "
			"it, as a small icon, or none.");
		rddCtl(r, gRdBox[r]);
		rddCtl(r, gRdSty[r]);
		rddCtl(r, gRdLbl[r]);
	}
	endCard(v, y);
	gCardWide = 0;
	return y + 8;
}
static CGFloat mbPageLook(id v) {
	CGFloat y = 6, yl, yr;
	y = section(v, COL_L, y, "How readings are drawn", MON_ICON_DISPLAY);
	yl = y;
	for (int t = 0; t < 4; t++, yl += 27)
		gRdLook[t] = mbPop(v, COL_L, yl, 104, COL_W - 102, kRdLook[t].name, kRdLook[t].item, kRdLook[t].n, "rdLook:", t,
			kRdLook[t].tip);
	endCard(v, yl);
	yr = section(v, COL_R, 6, "Shapes", MON_ICON_DISPLAY);
	for (int t = 4; t < RD_LOOK; t++, yr += 27)
		gRdLook[t] = mbPop(v, COL_R, yr, 104, COL_W - 102, kRdLook[t].name, kRdLook[t].item, kRdLook[t].n, "rdLook:", t,
			kRdLook[t].tip);
	endCard(v, yr);
	y = (yl > yr ? yl : yr) + 14;
	static const char *const ic[6] = {"D in a ring", "Cog", "Spanner", "Three dots", "Chevron", "x86 chip (OSx86)"};
	CGFloat y2 = section(v, COL_L, y, "Menu bar icon", MON_ICON_DISPLAY);
	gMbIcon = mbPop(v, COL_L, y2, 104, COL_W - 102, "Icon", ic, 6, "iconPick:", 0, "The XPSSMC menu bar app\xE2\x80\x99" "s icon. All of "
		"them follow the menu bar\xE2\x80\x99" "s colour and Dark Mode.");
	endCard(v, y2 + 27);
	CGFloat y3 = section(v, COL_R, y, "On-screen display", MON_ICON_DISPLAY);
	gMbOsd = toggle(v, R(COL_R - 2, y3 - 2, COL_W + 1, 22), "Show keys and events on screen", "osdToggle:", 0);
	uiToggleTip(gMbOsd, "A small picture on screen for the Wi-Fi key, keyboard light, volume and brightness.");
	endCard(v, y3 + 24);
	return y2 + 27 + 8;
}
static CGFloat mbPageAwake(id v) {
	CGFloat y = 6, x = COL_L;
	gCardWide = MB_WIDE;
	y = section(v, x, y, "Keep Awake", MON_ICON_POWER);
	gAwLen = mbPop(v, x, y, 104, 190, "For", kAwLen, 6, 0, 0, "How long the laptop stays awake. The menu bar app\xE2\x80\x99" "s "
		"Keep Awake menu has the same choices.");
	gAwGo = keep(button(v, R(x + 304, y - 2, 110, 28), "Start", "awGo:", 0));
	setStr(gAwGo, "setToolTip:", "Stops the laptop going to sleep by itself for the time chosen.");
	gAwStop = keep(button(v, R(x + 418, y - 2, 110, 28), "Turn Off", "awStop:", 0));
	setStr(gAwStop, "setToolTip:", "Ends Keep Awake now, so the laptop sleeps as usual again.");
	y += 30;
	endCard(v, y);
	/* xsym1 (Tahoe shots): the state is a caption under the card, not a card row; For, Start and Turn Off share a line */
	gAwSt = keep(label(v, R(x - 2, y + 9, MB_WIDE, 15), "", 11.0, 0, uiSecondaryColor(), 0));
	y += 26;
	y = section(v, x, y + 8, "While it is on", MON_ICON_POWER);
	gAwDisp = toggle(v, R(x - 2, y - 2, MB_WIDE + 1, 22), "Keep the display on", "awOpt:", 0);
	uiToggleTip(gAwDisp, "Off: the screen may still turn off, but the laptop keeps running.");
	gAwLid = toggle(v, R(x - 2, y + 26, MB_WIDE + 1, 22), "Stay awake with the lid closed", "awOpt:", 1);
	uiToggleTip(gAwLid, "Keeps running with the lid shut, but still sleeps at low battery or if it gets too hot.");
	gAwCupSw = toggle(v, R(x - 2, y + 54, MB_WIDE + 1, 22), "Show a cup in the menu bar", "awOpt:", 2);
	uiToggleTip(gAwCupSw, "A small cup next to the XPSSMC icon while Keep Awake is on, also with the readings hidden.");
	y += 84;                                       /* pv4 (X4): each pop-up on its own row */
	gAwCupSt = mbPop(v, x, y, 190, 190, "Cup", kAwCup, 3, "awOpt:", 4, "The cup\xE2\x80\x99" "s look in the menu bar.");
	y += 30;
	gAwBat = mbPop(v, x, y, 190, 190, "Stop on battery", kAwBat, 5, "awOpt:", 3, "On battery, Keep Awake turns itself "
		"off at this charge so the laptop can sleep again.");
	y += 30;
	endCard(v, y);
	gCardWide = 0;
	return y + 8;
}
static void mbDoneT(id self, SEL _cmd, id sender) {
	id w = m0(gMain, "window");
	if (gMbSheet) {
		m1(w, "endSheet:", gMbSheet);
		m1(gMbSheet, "orderOut:", (id)0);
	}
}
static void mbBuild(void) {
	NSRect cr = R(0, 0, MB_W, 400);
	gMbSheet = keep(((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSWindow"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), cr, 1, 2, 1));
	id cv = flipView(cr);
	m1(gMbSheet, "setContentView:", cv);
	m0(cv, "release");
	mLong(cv, "setAutoresizesSubviews:", 0);
	mon_pref_get_int("MenuIcon", 0, 5, 0);        /* ddc1q: a full sync: mon_pref_sync_once skips a second one in the same second */
	rdLoad();
	id seg = mRect(m0(C("NSSegmentedControl"), "alloc"), "initWithFrame:", R((MB_W - 360) / 2, 14, 360, 24));
	mLong(seg, "setSegmentCount:", MB_PAGES);
	static const char *const pn[MB_PAGES] = {"Readings", "Look", "Keep Awake"};
	for (int i = 0; i < MB_PAGES; i++) {
		((void (*)(id, SEL, id, long))objc_msgSend)(seg, S("setLabel:forSegment:"), ns(pn[i]), i);
		((void (*)(id, SEL, CGFloat, long))objc_msgSend)(seg, S("setWidth:forSegment:"), 118.0, i);
	}
	m1(seg, "setTarget:", gSelf);
	((void (*)(id, SEL, SEL))objc_msgSend)(seg, S("setAction:"), S("mbSeg:"));
	setStr(seg, "setToolTip:", "What the menu bar shows, how it looks, and keeping the laptop awake.");
	m1(cv, "addSubview:", seg);
	gMbSeg = keep(seg);
	m0(seg, "release");
	static CGFloat (*const page[MB_PAGES])(id) = {mbPageReadings, mbPageLook, mbPageAwake};
	for (int i = 0; i < MB_PAGES; i++) {
		id pg = flipView(R(0, 0, MB_W, 600));
		gMbH[i] = page[i](pg);
		((void (*)(id, SEL, NSRect))objc_msgSend)(pg, S("setFrame:"), R(0, 0, MB_W, gMbH[i]));
		id sv = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", R(0, 52, MB_W, gMbH[i]));
		mBool(sv, "setHasVerticalScroller:", 1);
		mBool(sv, "setHasHorizontalScroller:", 0);
		mBool(sv, "setAutohidesScrollers:", 1);
		mBool(sv, "setDrawsBackground:", 0);
		mLong(sv, "setBorderType:", 0);
		if (responds(sv, "setAutomaticallyAdjustsContentInsets:"))
			mBool(sv, "setAutomaticallyAdjustsContentInsets:", 0);
		m1(sv, "setDocumentView:", pg);
		m0(pg, "release");
		m1(cv, "addSubview:", sv);
		gMbPg[i] = keep(sv);
		m0(sv, "release");
	}
	uiFitTree(cv);
}
static void mbLayoutBottom(void) {                 /* Done and the note under the page (flipped: from the top) */
	CGFloat yb = 52 + gMbVis + 12;                 /* xsym1: below this page */
	if (!gMbDone) {
		id cv = m0(gMbSheet, "contentView");
		gMbNote = keep(wrapped(cv, R(COL_L - 2, yb, MB_W - 2 * COL_L - 110, 32), ""));
		gMbDone = keep(button(cv, R(MB_W - COL_L - 96, yb, 96, 28), "Done", "mbDone:", 0));
		setStr(gMbDone, "setKeyEquivalent:", "\r");
		setStr(gMbDone, "setToolTip:", "Closes this sheet. There is no separate save step.");
		escTwin(cv, gMbDone);                      /* ddc1c: Escape = Done */
	}
	NSRect a = R(COL_L - 2, yb, MB_W - 2 * COL_L - 110, 32), b = R(MB_W - COL_L - 96, yb, 96, 28);
	((void (*)(id, SEL, NSRect))objc_msgSend)(gMbNote, S("setFrame:"), a);
	((void (*)(id, SEL, NSRect))objc_msgSend)(gMbDone, S("setFrame:"), b);
}
static void menuBarSheet(id self, SEL _cmd, id sender) {
	id w = m0(gMain, "window");
	if (!w)
		return;
	if (!gMbSheet)
		mbBuild();
	int pg = mon_pref_get_int("PaneMenuBarPage", 0, MB_PAGES - 1, 0);
	if (sender && mGetLong(sender, "tag") == 2)
		pg = 2;                                     /* the menu app's Keep Awake… */
	mLong(gMbSeg, "setSelectedSegment:", pg);
	mbShow(pg);
	mbLayoutBottom();
	mbSync();
	mbNoteStart();                                 /* pv4 (X9) */
	((void (*)(id, SEL, id, id))objc_msgSend)(w, S("beginSheet:completionHandler:"), gMbSheet, (id)0);
}
static int paneOpenTab(const char *k);             /* pv10: xps_more.inc */
static void mbPaneOpen(id self) {                  /* the menu bar app's "Menu Bar Readings…": PaneOpen = menubar */
	char s[32];
	if (mon_pref_get_str("PaneOpen", s, sizeof(s)) != 0)
		return;
	if (strcmp(s, "menubar")) {                    /* pv10: PaneOpen = a tab or page (xps_more.inc kPaneOpen) */
		if (gCont[0] || gCont[2]) {
			paneOpenTab(s);
			mon_pref_set_str("PaneOpen", 0);
		}
		return;
	}
	mon_pref_set_str("PaneOpen", 0);
	menuBarSheet(self, 0, 0);
}
