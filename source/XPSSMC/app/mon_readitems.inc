/* mon_readitems.inc - one menu bar item per reading, each with its own menu (owner, 10 Dec 2026
 *
 *). Included after mon_readings.inc. MenuSeparateItems (default 1).
 * Each menu: the metric's name, a graph of the samples refresh() took (drawn when the menu opens, 10.5+), now /
 * highest / lowest / average, the details rows the main menu has for it, actions for it, "Hide This Reading" and
 * "Readings Options...". No timers of its own. */

static void aPrefs(id self, SEL _c, id sender);
static id riItem[RD_N], riMenu[RD_N];
static int riOrder[RD_MAXITEMS], riCount, riColour = -1;
static const char *const riName[RD_N] = {"Processor", "Processor Load", "Processor Speed", "Graphics",
	"Fan", "Battery", "Battery Power", "Memory", "Network", "Disk Activity", "Weather", "Graphics Load"};

static int riB(id o, const char *sel) { return ((BOOL (*)(id, SEL))objc_msgSend)(o, S(sel)) ? 1 : 0; }
static void riFmt(int mid, int raw, char *o, size_t n) {
	int f = mon_pref_get_int("MenuTempUnit", 0, 1, 0);
	if (raw == MON_NA) { snprintf(o, n, "\xE2\x80\x94"); return; }
	switch (mid) {
	case RD_CPU_TEMP: case RD_GPU_TEMP:
		snprintf(o, n, "%d \xC2\xB0%s", f ? raw * 9 / 5 + 32 : raw, f ? "F" : "C"); break;
	case RD_CPU_CLOCK: snprintf(o, n, "%d MHz", raw); break;
	case RD_FAN: snprintf(o, n, "%d rpm", raw); break;
	case RD_POWER: snprintf(o, n, "%d.%d W", raw / 10, raw % 10); break;
	case RD_NETWORK: case RD_DISK: mon_rate(raw, o, n); break;
	default: snprintf(o, n, "%d %%", raw);
	}
}

/* the graph, drawn for the menu: 232 x 58, the metric's samples, in the menu's text colour */
static id riGraph(int mid) {
	NSSize sz = {232.0, 58.0};
	id img = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
	m0(img, "lockFocus");
	rdInk = rdDark() ? grey(1.0) : grey(0.0);
	id frame = rdRound(0.5, 0.5, 231, 57, 4.0);
	((void (*)(id, SEL, CGFloat))objc_msgSend)(frame, S("setLineWidth:"), 1.0);
	m0(rdAlpha(rdInk, 0.25), "set");
	m0(frame, "stroke");
	for (int g = 1; g < 4; g++) {                  /* quarter lines */
		id p = m0(C("NSBezierPath"), "bezierPath");
		rdMove(p, 4, 0.5 + g * 14.25, 0);
		rdMove(p, 228, 0.5 + g * 14.25, 1);
		((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), 0.5);
		m0(rdAlpha(rdInk, 0.12), "set");
		m0(p, "stroke");
	}
	int n = rdHn[mid];
	if (n >= 2) {
		CGFloat step = 226.0 / (RD_HIST - 1);
		id area = m0(C("NSBezierPath"), "bezierPath"), line = m0(C("NSBezierPath"), "bezierPath");
		CGFloat x0 = 3 + (RD_HIST - n) * step, x = x0;
		for (int i = 0; i < n; i++) {
			int k = (rdHp[mid] - n + i + RD_HIST) % RD_HIST;
			CGFloat y = 3 + 51.0 * rdHist[mid][k] / 100.0;
			x = x0 + i * step;
			if (!i) {
				rdMove(area, x, 3, 0);
				rdMove(line, x, y, 0);
			} else
				rdMove(line, x, y, 1);
			rdMove(area, x, y, 1);
		}
		rdMove(area, x, 3, 1);
		m0(area, "closePath");
		rdFill(area, rdAlpha(rdInk, 0.22));
		rdStroke(line, 1.4);
	}
	m0(img, "unlockFocus");
	return img;                                    /* +1 */
}

static id riAdd(id m, const char *t, const char *act, long tag) {
	id it = addItem(m, t, act, tag);
	if (!act)
		mBool(it, "setEnabled:", 0);
	return it;
}
static void riRow(id m, int row) {                 /* a row of the main menu: "Label: value" */
	char v[96], t[160];
	mon_row_value(&gR, row, v, sizeof(v));
	snprintf(t, sizeof(t), "%s: %s", mon_row_label(row), v);
	riAdd(m, t, 0, 0);
}
static void aRiApp(id self, SEL _c, id sender) {    /* tag 0 Activity Monitor, 1 Disk Utility, 2 System Information (istat9) */
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	long tg = mGetLong(sender, "tag");
	if (!((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("launchApplication:"),
		ns(tg == 1 ? "Disk Utility" : tg == 2 ? (darwinMajor() >= 11 ? "System Information" : "System Profiler") : "Activity Monitor")))
		NSBeep();
}
static void aRiPane(id self, SEL _c, id sender) {   /* tag 0 battery / energy, 1 network */
	static const char *bat[] = {"/System/Library/PreferencePanes/Battery.prefPane",
		"/System/Library/PreferencePanes/EnergySaver.prefPane", 0};
	static const char *net[] = {"/System/Library/PreferencePanes/Network.prefPane", 0};
	const char *const *p = mGetLong(sender, "tag") == 1 ? net : bat;
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	for (; *p; p++)
		if (access(*p, 0) == 0 && ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("openFile:"), ns(*p)))
			return;
	NSBeep();
}
static void aRiHide(id self, SEL _c, id sender) {   /* take this reading out of MenuItems */
	char s[256], o[256] = "", *p, *q;
	int mid = (int)mGetLong(sender, "tag");
	if (mon_pref_get_str("MenuItems", s, sizeof(s)) != 0 || !s[0])
		snprintf(s, sizeof(s), "cpu_temp,fan");
	for (p = s; p && *p; p = q) {
		q = strchr(p, ',');
		if (q) *q++ = 0;
		if (mid >= 0 && mid < RD_N && (!strcmp(p, rdId[mid]) || (rdMate(mid) >= 0 && !strcmp(p, rdId[rdMate(mid)]))))   /* menumerge1 */
			continue;
		size_t l = strlen(o);
		snprintf(o + l, sizeof(o) - l, "%s%s", l ? "," : "", p);
	}
	mon_pref_set_str("MenuItems", o[0] ? o : "none");
	refresh();
}
static void aRiOptions(id self, SEL _c, id sender) {
	mon_pref_set_str("PaneOpen", "menubar");
	aPrefs(self, _c, sender);
}

#include "mon_istat.inc"                       /* istat8: the iStat Menus-style menus (isFill) */
/* fills a reading's menu, when it opens (before istat8; kept for reference, not called) */
static void __attribute__((unused)) riFill(int mid) {
	id m = riMenu[mid];
	char t[160], a[48], b[48], c[48], d[48];
	if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(m, S("respondsToSelector:"), S("removeAllItems")))
		m0(m, "removeAllItems");                   /* 10.6+ */
	else                                           /* leoitems7d: 10.4 / 10.5 have no removeAllItems */
		for (long i = mGetLong(m, "numberOfItems") - 1; i >= 0; i--)
			mLong(m, "removeItemAtIndex:", i);
	riAdd(m, riName[mid], 0, 0);
#ifdef __i386__
	if (!gClassic)                                 /* the graph (views in menus: 10.5+) */
#endif
	{
		id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, 256, 64));
		id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(12, 3, 232, 58));
		id img = riGraph(mid);
		m1(iv, "setImage:", img);
		m0(img, "release");
		mLong(iv, "setImageScaling:", 2);
		m1(v, "addSubview:", iv);
		m0(iv, "release");
		addViewItem(m, v);
	}
	/* now, highest, lowest, average over the samples kept */
	int n = rdHn[mid], hi = MON_NA, lo = MON_NA, cnt = 0, now = MON_NA;
	long long sum = 0;
	for (int i = 0; i < n; i++) {
		int k = (rdHp[mid] - n + i + RD_HIST) % RD_HIST, x = rdRaw[mid][k];
		if (x == MON_NA) continue;
		if (hi == MON_NA || x > hi) hi = x;
		if (lo == MON_NA || x < lo) lo = x;
		sum += x;
		cnt++;
		now = x;
	}
	riFmt(mid, now, a, sizeof(a));
	snprintf(t, sizeof(t), "Now: %s", a);
	riAdd(m, t, 0, 0);
	if (cnt > 1) {
		riFmt(mid, hi, b, sizeof(b));
		riFmt(mid, lo, c, sizeof(c));
		riFmt(mid, (int)(sum / cnt), d, sizeof(d));
		snprintf(t, sizeof(t), "Highest: %s   Lowest: %s", b, c);
		riAdd(m, t, 0, 0);
		snprintf(t, sizeof(t), "Average: %s (last %d min)", d, (cnt * 5 + 59) / 60);
		riAdd(m, t, 0, 0);
	}
	/* the details the main menu has for it */
	switch (mid) {
	case RD_CPU_TEMP: riRow(m, R_CPU_TURBO); riRow(m, R_CPU_VOLT); break;
	case RD_CPU_LOAD: case RD_CPU_CLOCK: riRow(m, R_CPU_CLOCK); riRow(m, R_CPU_TURBO); break;
	case RD_GPU_TEMP: riRow(m, R_GPU_TEMP); riRow(m, R_GPU_CLOCK); break;
	case RD_FAN: riRow(m, R_FAN); riRow(m, R_FAN_EC); break;
	case RD_BATTERY: case RD_POWER: riRow(m, R_BAT_HEALTH); riRow(m, R_BAT_POWER); break;
	case RD_MEMORY:
		if (rdHaveS && rdS.mem_total > 0) {
			mon_bytes(rdS.mem_used > 0 ? rdS.mem_used : rdS.mem_active + rdS.mem_wired, a, sizeof(a));
			mon_bytes(rdS.mem_total, b, sizeof(b));
			snprintf(t, sizeof(t), "In use: %s of %s", a, b);
			riAdd(m, t, 0, 0);
			if (rdS.mem_comp > 0) {
				mon_bytes(rdS.mem_comp, a, sizeof(a));
				snprintf(t, sizeof(t), "Compressed: %s", a);
				riAdd(m, t, 0, 0);
			}
			if (rdS.swap_used > 0) {
				mon_bytes(rdS.swap_used, a, sizeof(a));
				snprintf(t, sizeof(t), "Swap used: %s", a);
				riAdd(m, t, 0, 0);
			}
		}
		break;
	case RD_NETWORK:
		for (int i = 0; rdHaveS && i < rdS.nnet; i++) {
			if (rdS.net[i].link != 1) continue;
			mon_rate(rdS.net[i].rx_rate, a, sizeof(a));
			mon_rate(rdS.net[i].tx_rate, b, sizeof(b));
			snprintf(t, sizeof(t), "%s%s: in %s, out %s", rdS.net[i].name, rdS.net[i].wifi ? wifiText(" (Wi-Fi)") : "", a, b);
			riAdd(m, t, 0, 0);
			if (rdS.net[i].ip[0]) {
				snprintf(t, sizeof(t), "Address: %s", rdS.net[i].ip);
				{ id ri = riAdd(m, t, 0, 0); if (!AW_CLASSIC) mLong(ri, "setIndentationLevel:", 1); }   /* integrate: 10.5+ */
			}
		}
		break;
	case RD_DISK:
		if (rdHaveS && rdS.disk_total > 0) {
			mon_bytes(rdS.disk_free, a, sizeof(a));
			mon_bytes(rdS.disk_total, b, sizeof(b));
			snprintf(t, sizeof(t), "Startup disk: %s free of %s", a, b);
			riAdd(m, t, 0, 0);
		}
		break;
	}
	addSeparator(m);
	/* actions for it */
	switch (mid) {
	case RD_CPU_TEMP: case RD_CPU_LOAD: case RD_CPU_CLOCK: case RD_GPU_TEMP: case RD_MEMORY:
		addItem(m, "Open Activity Monitor", "riApp:", 0);
		break;
	case RD_DISK:
		addItem(m, "Open Disk Utility", "riApp:", 1);
		break;
	case RD_NETWORK:
		addItem(m, darwinMajor() >= 22 ? "Network Settings\xE2\x80\xA6" : "Open Network Preferences\xE2\x80\xA6", "riPane:", 1);
		break;
	case RD_BATTERY: case RD_POWER:
		addItem(m, darwinMajor() >= 22 ? "Battery Settings\xE2\x80\xA6" : darwinMajor() >= 20 ? "Open Battery Preferences\xE2\x80\xA6" :
			"Open Energy Saver Preferences\xE2\x80\xA6", "riPane:", 0);
		break;
	case RD_FAN:                                   /* the main menu's fan choices, same actions and tags (integrate: no isHidden on 10.4) */
		if (gXFanParent && !riB(gXFanParent, "isHidden")) {   /* 1210k: XPS fan modes (Automatic / Quiet / Cool) */
			riAdd(m, "Fans", 0, 0);
			for (int l = 0; l < 3; l++)
				if (gXFan[l]) {
					id it = addItem(m, "", "xfan:", mGetLong(gXFan[l], "tag"));
					m1(it, "setTitle:", m0(gXFan[l], "title"));
					mLong(it, "setState:", mGetLong(gXFan[l], "state"));
					mBool(it, "setEnabled:", riB(gXFan[l], "isEnabled"));
					mLong(it, "setIndentationLevel:", 1);
				}
		}
		if (gFanParent && (AW_CLASSIC || !riB(gFanParent, "isHidden"))) {
			riAdd(m, "Minimum Fan Speed", 0, 0);
			for (int l = 0; l < 5; l++)
				if (gFan[l] && (AW_CLASSIC || !riB(gFan[l], "isHidden"))) {
					id it = addItem(m, "", "fan:", mGetLong(gFan[l], "tag"));
					m1(it, "setTitle:", m0(gFan[l], "title"));
					mLong(it, "setState:", mGetLong(gFan[l], "state"));
					mBool(it, "setEnabled:", riB(gFan[l], "isEnabled"));
					if (!AW_CLASSIC)
						mLong(it, "setIndentationLevel:", 1);
				}
		}
		break;
	}
	addSeparator(m);
	addItem(m, "Hide This Reading", "riHide:", mid);
	addItem(m, "Readings Options\xE2\x80\xA6", "riOptions:", 0);
}
/* from aMenuWillOpen: 1 when it was one of these menus (istat8: isMenuEvent instead) */
static int __attribute__((unused)) riMenuOpen(id menu) {
	for (int i = 0; i < RD_N; i++)
		if (riMenu[i] && riMenu[i] == menu) {
			riFill(i);
			return 1;
		}
	return 0;
}

static int isOpen, isSlotN, isSlotMade;            /* mon_istat.inc */
static void riDrop(int mid) {
	if (!riItem[mid]) return;
	isSlotN = isSlotMade = 0;                      /* istat9f: its rows go with the menu */
	if (isOpen == mid) isOpen = -1;                /* its close is not told any more, and the 2 s updates would go on */
	m1(m0(C("NSStatusBar"), "systemStatusBar"), "removeStatusItem:", riItem[mid]);
	m0(riItem[mid], "release");
	m0(riMenu[mid], "release");
	riItem[mid] = riMenu[mid] = 0;
}
/* from rdApply: it = the readings to show as their own items (0 = none) */
static void riApply(RdItem *it, int n, int colour) {
	int same = n == riCount && colour == riColour;
	for (int i = 0; same && i < n; i++)
		same = riOrder[i] == it[i].id;
	if (!same) {                                   /* the set or order changed: new items, made right to left */
		for (int i = 0; i < RD_N; i++)
			riDrop(i);
		for (int i = n - 1; i >= 0; i--) {
			int mid = it[i].id;
			id si = mFloat(m0(C("NSStatusBar"), "systemStatusBar"), "statusItemWithLength:", -1.0);
			m0(si, "retain");
			if (!((BOOL (*)(id, SEL, SEL))objc_msgSend)(si, S("respondsToSelector:"), S("button")))
				mBool(si, "setHighlightMode:", 1); /* 1210k: before the button (10.10); deprecated since */
			mBool(si, "setEnabled:", 1);           /* rdhighlight7d: never drawn dimmed */
			if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(si, S("respondsToSelector:"), S("button"))) {   /* 10.10+ */
				id b = m0(si, "button");
				if (b && ((BOOL (*)(id, SEL, SEL))objc_msgSend)(b, S("respondsToSelector:"), S("setAppearsDisabled:")))
					mBool(b, "setAppearsDisabled:", 0);
				if (b) {                               /* lay1a */
					char tp[96];
					snprintf(tp, sizeof(tp), "%s. Click for details.", riName[mid]);
					m1(b, "setToolTip:", ns(tp));
				}
			}
			if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(si, S("respondsToSelector:"), S("setAutosaveName:"))) {
				char an[48];                       /* 10.12+: the user may Command-drag it anywhere */
				snprintf(an, sizeof(an), "XPSSMC.%s", rdId[mid]);
				m1(si, "setAutosaveName:", ns(an));
			}
			id m = newMenu(riName[mid]);
			riAdd(m, riName[mid], 0, 0);           /* leoitems7d: never empty before riFill */
			m1(m, "setDelegate:", gTarget);
			m1(si, "setMenu:", m);
			riItem[mid] = si;
			riMenu[mid] = m;
		}
		riCount = n;
		riColour = colour;
		for (int i = 0; i < n; i++)
			riOrder[i] = it[i].id;
	}
	int tmpl = !colour && flat();   /* leoitems7d: as the icon item (10.10+); older: ink + white alternate */
	int pill = darwinMajor() >= 20;                /* rdhighlight7d: 11+ selects with a pill that keeps the content */
	for (int i = 0; i < n; i++) {
		int mid = it[i].id, dark = tmpl ? 0 : rdBarDark(riItem[mid]);
		id img, alt = 0;
		if (tmpl)
			img = rdImage(0, &it[i], 1, 0, 0, grey(0.0));
		else {
			img = rdImage(0, &it[i], 1, 0, colour, dark ? grey(1.0) : grey(flat() ? 0.0 : 0.13));
			if (!pill)                             /* rdhighlight7d: blue selection (10.4 - 10.15): all white, colours too */
				alt = rdImage(0, &it[i], 1, 0, 0, grey(1.0));
		}
		if (tmpl)                                  /* integrate: setTemplate: is 10.5+; a new image is not a template */
			mBool(img, "setTemplate:", 1);
		id rb = m0(riItem[mid], "button");      /* 1210k: 10.15+ the button carries the images (Tahoe's own tint and pill) */
		m1(rb ? rb : riItem[mid], "setImage:", img);
		m1(rb ? rb : riItem[mid], "setAlternateImage:", alt);
		m0(img, "release");
		if (alt) m0(alt, "release");
	}
}
