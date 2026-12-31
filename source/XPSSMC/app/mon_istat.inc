/* XPS port (build/xps-parity/istat): greyT, no LaptopSMC/AirPods/speed cap rows, mem_comp */
/* mon_istat.inc - iStat Menus-style dropdowns for the per-reading menu bar items, and the Keep Awake cup as its own
 * menu bar item (owner 16 Dec 2026,
 * "more detailed prettier drop downs with better graphs, go over everything iStat menus does for its drop downs and
 * add ALOT of the same features and layout", "including drop down use in leopard").
 * Included by mon_readitems.inc just before riFill (patch_istat8.py).
 *
 * Layout of each reading's menu (iStat Menus 7 order): section header, the big history graph (two series mirrored for
 * network), the last hour (minute averages), the detail rows (label left, value right, like the main menu), a second
 * section where iStat has one (per core, graphics, memory kinds, volumes, interfaces, sensors, Bluetooth batteries),
 * the top five processes for processor and memory, then the actions.
 *
 * Leopard: the menus were filled twice (menuNeedsUpdate: and then menuWillOpen:, both mapped to aMenuWillOpen), so on
 * 10.5 the menu was rebuilt while it was already being put on screen (wrong size, empty or stale rows). Now it is
 * built only in menuNeedsUpdate: (10.3+); menuWillOpen: (10.5+) just marks it open. While a reading menu is open the
 * values, graphs and process lists are updated in place every 2 s from the app's 0.5 s tick (no timer of its own,
 * nothing at all runs while every menu is closed, so nothing here can keep the laptop awake).
 * 10.4 (no menu item views): the same content as plain rows, no pictures. */

extern FILE *popen(const char *cmd, const char *mode);
extern int pclose(FILE *f);
extern char *fgets(char *s, int n, FILE *f);

#define IS_W   ROW_W
#define IS_GW  264.0                               /* graph width: 12 pt in from both sides of the 288 pt menu */
#define IS_MAXSLOT 96
static int isOpen = -1;                            /* the reading whose menu is open (RD_*), -1 none; RD_N = the cup */
static int isUpd;                                  /* 1: update the views made last time, in the same order */
static id isSlot[IS_MAXSLOT];
static unsigned isSlotKey[IS_MAXSLOT];             /* what each view showed when it was made (label hash) */
static int isSlotN, isSlotOk, isSlotMade, isDbgV;   /* lay1a: rows the last build made; the pane's view at that build */
static id isCupItem, isCupMenu;

/* ---- history: net in / out (raw bytes/s) beside rdHist, and a minute average per reading for the last hour ---- */
#define IS_HOUR 60
static int isNRx[RD_HIST], isNTx[RD_HIST], isNn, isNp;
static unsigned char isHr[RD_N][IS_HOUR];
static int isHrN[RD_N], isHrP[RD_N], isMinSum[RD_N], isMinCnt[RD_N];
static CFAbsoluteTime isMinAt[RD_N];

static void isNetRates(int *rx, int *tx) {
	*rx = *tx = 0;
	for (int i = 0; rdHaveS && i < rdS.nnet; i++)
		if (rdS.net[i].link == 1) {
			if (rdS.net[i].rx_rate != MON_NA && rdS.net[i].rx_rate > 0) *rx += rdS.net[i].rx_rate;
			if (rdS.net[i].tx_rate != MON_NA && rdS.net[i].tx_rate > 0) *tx += rdS.net[i].tx_rate;
		}
}
/* from rdApply, once per sample of a shown reading */
static void isSample(int mid, const RdVal *v) {
	if (mid == RD_NETWORK) {
		isNetRates(&isNRx[isNp], &isNTx[isNp]);
		isNp = (isNp + 1) % RD_HIST;
		if (isNn < RD_HIST) isNn++;
	}
	CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
	if (!isMinAt[mid] || now < isMinAt[mid]) isMinAt[mid] = now;
	if (v->ok) {
		isMinSum[mid] += v->pct < 0 ? 0 : v->pct;
		isMinCnt[mid]++;
	}
	if (now - isMinAt[mid] >= 60.0) {              /* by the clock: a nap or a sleep leaves a gap, not a stretch */
		if (isMinCnt[mid]) {
			isHr[mid][isHrP[mid]] = (unsigned char)(isMinSum[mid] / isMinCnt[mid]);
			isHrP[mid] = (isHrP[mid] + 1) % IS_HOUR;
			if (isHrN[mid] < IS_HOUR) isHrN[mid]++;
		}
		isMinSum[mid] = isMinCnt[mid] = 0;
		isMinAt[mid] = now;
	}
}

/* ---- rows ---- */
static int isClassic(void) {
#ifdef __i386__
	return gClassic;
#else
	return 0;
#endif
}
static unsigned isHash(const char *k) {
	unsigned h = 2166136261u;
	while (k && *k) h = (h ^ (unsigned char)*k++) * 16777619u;
	return h;
}
/* update mode: the next view made last time, 0 once out of step (a row came or went: the rest stays as it was until
   the menu opens again, never a value beside the wrong label) */
static id isNextSlot(const char *key) {
	if (!isSlotOk || isSlotN >= isSlotMade || isSlotKey[isSlotN] != isHash(key)) { isSlotOk = 0; return 0; }   /* lay1a: was IS_MAXSLOT */
	return isSlot[isSlotN++];
}
static void isKeep(id v, const char *key) {
	if (isSlotN < IS_MAXSLOT) { isSlotKey[isSlotN] = isHash(key); isSlot[isSlotN++] = v; }
}
static void isHeader(id m, const char *t, int icon) {
	if (!isUpd) addHeader(m, t, icon);
}
/* "Label        value": grey label left, value right (the main menu's rows); dot >= 0: a coloured key square first */
static id isDotColour(int dot);
static void isKV(id m, const char *l, const char *val, int dot) {
#ifdef __i386__
	if (gClassic) {
		char t[200];
		snprintf(t, sizeof(t), "%s: %s", l, val);
		id it = addItem(m, t, 0, 0);
		mBool(it, "setEnabled:", 0);
		return;
	}
#endif
	if (isUpd) {
		id f = isNextSlot(l);
		if (f) m1(f, "setStringValue:", ns(val));
		return;
	}
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, IS_W, ROW_H));
	mLong(v, "setAutoresizingMask:", 2);
	CGFloat lx = INSET_L - 2;
	if (dot >= 0) {                                /* a key square for the memory bar */
		NSSize sz = {9.0, 9.0};
		id img = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
		m0(img, "lockFocus");
		rdFill(rdRound(0.5, 0.5, 8, 8, 2.0), isDotColour(dot));
		m0(img, "unlockFocus");
		id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(lx + 1, 4, 9, 9));
		m1(iv, "setImage:", img);
		m0(img, "release");
		m1(v, "addSubview:", iv);
		m0(iv, "release");
		lx += 14;
	}
	id lb = label(v, R(lx, 0, LABEL_W + 30 - (lx - INSET_L + 2), 16), l, mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ),
		greyT(0.42), 0);
	mLong(lb, "setAutoresizingMask:", 4);
	id f = label(v, R(INSET_L + LABEL_W - 12, 0, IS_W - INSET_L - LABEL_W - INSET_R + 12, 16), val,
		mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ), greyT(0.0), 1);
	mLong(f, "setAutoresizingMask:", 1);
	addViewItem(m, v);
	isKeep(f, l);
}
/* a process row: the name gets the room, the value is short */
static void isProcRow(id m, const char *name, const char *val) {
#ifdef __i386__
	if (gClassic) { isKV(m, name, val, -1); return; }
#endif
	if (isUpd) {
		id a = isNextSlot("proc"), b = isNextSlot("proc");
		if (a) m1(a, "setStringValue:", ns(name));
		if (b) m1(b, "setStringValue:", ns(val));
		return;
	}
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, IS_W, ROW_H));
	mLong(v, "setAutoresizingMask:", 2);
	id a = label(v, R(INSET_L - 2, 0, IS_W - INSET_L - INSET_R - 70, 16), name, mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ),
		greyT(0.0), 0);
	id b = label(v, R(IS_W - INSET_R - 70, 0, 70, 16), val, mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ), greyT(0.42), 1);
	mLong(b, "setAutoresizingMask:", 1);
	addViewItem(m, v);
	isKeep(a, "proc");
	isKeep(b, "proc");
}
/* a picture row (graph, bars); img is +1 and released here. 10.4: nothing */
static void isPic(id m, id img, CGFloat h) {
#ifdef __i386__
	if (gClassic) { m0(img, "release"); return; }
#endif
	if (isUpd) {
		id iv = isNextSlot("pic");
		if (iv) m1(iv, "setImage:", img);
		m0(img, "release");
		return;
	}
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, IS_W, h + 6));
	id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(12, 3, IS_GW, h));
	m1(iv, "setImage:", img);
	m0(img, "release");
	mLong(iv, "setImageScaling:", 2);              /* NSImageScaleNone: drawn at its own size */
	m1(v, "addSubview:", iv);
	m0(iv, "release");
	addViewItem(m, v);
	isKeep(iv, "pic");
}

/* ---- colours (owner 10 Dec: big graphs blue, second series orange, warnings orange / red, bars green) ---- */
static id isBlue(void)   { return rgba(0.04, 0.48, 1.00, 1.0); }
static id isOrange(void) { return rgba(1.00, 0.58, 0.00, 1.0); }
static id isRed(void)    { return rgba(0.92, 0.24, 0.22, 1.0); }
static id isGreen(void)  { return rgba(0.25, 0.72, 0.29, 1.0); }   /* the pane's green family (Aqua #54B33D, system green) */
static id isDotColour(int dot) {
	switch (dot) {
	case 0: return rgba(0.95, 0.42, 0.18, 1.0);   /* wired */
	case 1: return isBlue();                      /* apps */
	case 2: return rgba(0.62, 0.38, 0.92, 1.0);   /* compressed */
	case 3: return rgba(0.45, 0.70, 0.95, 1.0);   /* cached */
	case 5: return isGreen();                     /* menumerge1: the charge, and the line over it */
	case 6: return isOrange();
	default: return rdAlpha(rdInk ? rdInk : grey(0.5), 0.25);   /* free */
	}
}
static id isInk(void) { return isClassic() || !rdDark() ? grey(0.0) : grey(1.0); }

/* ---- drawing ---- */
static id isImgNew(CGFloat w, CGFloat h) {
	NSSize sz = {w, h};
	id img = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
	m0(img, "lockFocus");
	rdInk = isInk();
	return img;
}
static void isSmallText(CGFloat x, CGFloat y, const char *s, id colour, int right) {
	id f = mFloat(C("NSFont"), "systemFontOfSize:", 10.0);   /* istat9: 10 pt on a pill, the line passes behind it */
	id keep = rdInk;
	int d = rdDraw;
	rdInk = colour;
	rdDraw = 0;
	CGFloat w = rdText(0, 0, s, f, 0);
	rdDraw = 1;
	rdFill(rdRound((right ? x - w : x) - 3, y - 1, w + 6, 14, 4.0),
		rdAlpha(isClassic() || !rdDark() ? grey(1.0) : grey(0.11), 0.82));
	rdText(right ? x - w : x, y, s, f, 0);
	rdDraw = d;
	rdInk = keep;
}
/* graph frame: a faint fill, a subtle border and quarter lines */
static void isFrame(CGFloat w, CGFloat h) {
	rdFill(rdRound(0.5, 0.5, w - 1, h - 1, 4.0), rdAlpha(rdInk, 0.035));
	id fr = rdRound(0.5, 0.5, w - 1, h - 1, 4.0);
	((void (*)(id, SEL, CGFloat))objc_msgSend)(fr, S("setLineWidth:"), 1.0);
	m0(rdAlpha(rdInk, 0.20), "set");
	m0(fr, "stroke");
	for (int g = 1; g < 4; g++) {
		id p = m0(C("NSBezierPath"), "bezierPath");
		CGFloat y = 0.5 + (int)(g * h / 4.0);
		rdMove(p, 4, y, 0);
		rdMove(p, w - 4, y, 1);
		((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), 0.5);
		m0(rdAlpha(rdInk, 0.10), "set");
		m0(p, "stroke");
	}
}
static int isLineOnly;                             /* menumerge1: the second series over the first */
static int isTwo(int mid) {                        /* the menu shows two values: the graphics card only where its load is known */
	return rdMate(mid) >= 0 && (mid != RD_GPU_TEMP || (rdHaveS && rdS.gpu_pct != MON_NA));
}
/* one series: v[0..n-1] oldest first (n <= slots), scaled to top; dir 1 up from base, -1 down from base */
static void isSeries(const int *v, int n, int slots, double top, id col, CGFloat x0, CGFloat w, CGFloat base, CGFloat span,
	int dir) {
	if (n < 2 || top <= 0) return;
	CGFloat step = (w - 6) / (slots - 1), xs = x0 + 3 + (slots - n) * step, x = xs;
	id area = m0(C("NSBezierPath"), "bezierPath"), line = m0(C("NSBezierPath"), "bezierPath");
	for (int i = 0; i < n; i++) {
		double f = v[i] < 0 ? 0 : v[i] / top;
		if (f > 1) f = 1;
		CGFloat y = base + dir * span * f;
		x = xs + i * step;
		if (!i) { rdMove(area, x, base, 0); rdMove(line, x, y, 0); }
		else rdMove(line, x, y, 1);
		rdMove(area, x, y, 1);
	}
	rdMove(area, x, base, 1);
	m0(area, "closePath");
	id G = C("NSGradient");                        /* 10.5+: the area fades out toward the base line */
	if (isLineOnly)
		;
	else if (G) {
		id g = ((id (*)(id, SEL, id, id))objc_msgSend)(m0(G, "alloc"), S("initWithStartingColor:endingColor:"),
			rdAlpha(col, 0.05), rdAlpha(col, 0.38));
		((void (*)(id, SEL, id, CGFloat))objc_msgSend)(g, S("drawInBezierPath:angle:"), area, dir > 0 ? 90.0 : 270.0);   /* sel-ok: NSGradient 10.5+, G is nil on 10.4 */
		m0(g, "release");
	} else
		rdFill(area, rdAlpha(col, 0.25));
	((void (*)(id, SEL, CGFloat))objc_msgSend)(line, S("setLineWidth:"), 1.5);
	mLong(line, "setLineJoinStyle:", 1);
	m0(col, "set");
	m0(line, "stroke");
}
/* nice top for a rate scale: 1, 2, 5 x 10^n bytes/s, at least 10 KB/s */
static double isNiceTop(int mx) {
	double t = 10240;
	while (t < mx) {
		double a = t * 2, b = t * 5;
		if (a >= mx) return a;
		if (b >= mx) return b;
		t *= 10;
	}
	return t;
}
/* the main graph for a reading: 264 x h; returns +1 */
static id isGraph(int mid, CGFloat h) {
	id img = isImgNew(IS_GW, h);
	isFrame(IS_GW, h);
	char a[48], b[48];
	if (mid == RD_NETWORK) {                       /* in up from the middle (blue), out down (orange), iStat style */
		int rx[RD_HIST], tx[RD_HIST], n = isNn, mx = 0;
		for (int i = 0; i < n; i++) {
			int k = (isNp - n + i + RD_HIST) % RD_HIST;
			rx[i] = isNRx[k];
			tx[i] = isNTx[k];
			if (rx[i] > mx) mx = rx[i];
			if (tx[i] > mx) mx = tx[i];
		}
		double top = isNiceTop(mx);
		CGFloat mid0 = (int)(h / 2) + 0.5;
		isSeries(rx, n, RD_HIST, top, isBlue(), 0, IS_GW, mid0, h / 2 - 3, 1);
		isSeries(tx, n, RD_HIST, top, isOrange(), 0, IS_GW, mid0, h / 2 - 3, -1);
		mon_rate((int)top, a, sizeof(a));
		isSmallText(5, h - 14, a, rdAlpha(rdInk, 0.85), 0);
		snprintf(b, sizeof(b), "In");
		isSmallText(IS_GW - 5, h - 14, b, isBlue(), 1);
		isSmallText(IS_GW - 5, 2, "Out", isOrange(), 1);
	} else {
		int v[RD_HIST], n = rdHn[mid];
		for (int i = 0; i < n; i++)
			v[i] = rdHist[mid][(rdHp[mid] - n + i + RD_HIST) % RD_HIST];
		id col = isBlue();
		if (isTwo(mid)) {                         /* menumerge1: the load or the charge filled, the other over it */
			int s = rdSolid(mid), l = rdOver(mid);
			n = rdHn[s];
			for (int i = 0; i < n; i++)
				v[i] = rdHist[s][(rdHp[s] - n + i + RD_HIST) % RD_HIST];
			isSeries(v, n, RD_HIST, 100.0, mid == RD_BATTERY ? isGreen() : isBlue(), 0, IS_GW, 3, h - 6, 1);
			n = rdHn[l];
			for (int i = 0; i < n; i++)
				v[i] = rdHist[l][(rdHp[l] - n + i + RD_HIST) % RD_HIST];
			col = mid != RD_BATTERY && n && v[n - 1] >= 95 ? isRed() : isOrange();
			isLineOnly = 1;                        /* isSeries below draws it */
		} else if (mid == RD_GPU_TEMP) {          /* the hot band: an orange line at 85 % of Tj max */
			id p = m0(C("NSBezierPath"), "bezierPath");
			CGFloat y = 3 + (h - 6) * 0.85;
			rdMove(p, 4, y, 0);
			rdMove(p, IS_GW - 4, y, 1);
			CGFloat dash[2] = {3, 3};
			((void (*)(id, SEL, CGFloat *, long, CGFloat))objc_msgSend)(p, S("setLineDash:count:phase:"), dash, 2, 0);
			((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), 1.0);
			m0(rdAlpha(isOrange(), 0.7), "set");
			m0(p, "stroke");
			if (n && v[n - 1] >= 85) col = v[n - 1] >= 95 ? isRed() : isOrange();
		}
		isSeries(v, n, RD_HIST, 100.0, col, 0, IS_GW, 3, h - 6, 1);
		isLineOnly = 0;
		const char *top = isTwo(mid) || mid == RD_MEMORY ? "100 %" : 0;
		if (top) isSmallText(5, h - 14, top, rdAlpha(rdInk, 0.85), 0);
	}
	isSmallText(IS_GW - 5, mid == RD_NETWORK ? h / 2 - 5 : 2, "4 min", rdAlpha(rdInk, 0.75), 1);
	m0(img, "unlockFocus");
	return img;
}
static id isHourGraph(int mid, CGFloat h) {
	id img = isImgNew(IS_GW, h);
	isFrame(IS_GW, h);
	int v[IS_HOUR], n = isHrN[mid];
	for (int i = 0; i < n; i++)
		v[i] = isHr[mid][(isHrP[mid] - n + i + IS_HOUR) % IS_HOUR];
	int two = isTwo(mid);                          /* menumerge1 */
	if (two) {
		int s = rdSolid(mid), l = rdOver(mid), m = isHrN[s], u[IS_HOUR];
		for (int i = 0; i < m; i++)
			u[i] = isHr[s][(isHrP[s] - m + i + IS_HOUR) % IS_HOUR];
		isSeries(u, m, IS_HOUR, 100.0, mid == RD_BATTERY ? isGreen() : isBlue(), 0, IS_GW, 3, h - 6, 1);
		n = isHrN[l];
		for (int i = 0; i < n; i++)
			v[i] = isHr[l][(isHrP[l] - n + i + IS_HOUR) % IS_HOUR];
		isLineOnly = 1;
	}
	isSeries(v, n, IS_HOUR, 100.0, two ? isOrange() : isBlue(), 0, IS_GW, 3, h - 6, 1);
	isLineOnly = 0;
	isSmallText(IS_GW - 5, 2, "1 hour", rdAlpha(rdInk, 0.75), 1);
	m0(img, "unlockFocus");
	return img;
}
/* level bars, one per line ("Core 1 ▬▬▬▬▬  34 %"): green, orange past 70, red past 90 */
#define IS_BAR_ROW 17.0                            /* istat9: 11 pt names, 17 pt rows */
static id isBars(const char *const *names, const int *pct, int n) {
	CGFloat h = n * IS_BAR_ROW + 2;
	id img = isImgNew(IS_GW, h);
	id f = mFloat(C("NSFont"), "systemFontOfSize:", 11.0);
	for (int i = 0; i < n; i++) {
		CGFloat y = h - IS_BAR_ROW * (i + 1);
		id keep = rdInk;
		rdInk = rdAlpha(keep, 0.88);
		rdText(2, y + 1, names[i], f, 0);
		rdInk = keep;
		int p = pct[i] < 0 ? 0 : pct[i] > 100 ? 100 : pct[i];
		rdFill(rdRound(80, y + 5, 136, 6, 3.0), rdAlpha(rdInk, 0.14));
		if (p > 0)
			rdFill(rdRound(80, y + 5, p * 1.36 < 6 ? 6 : p * 1.36, 6, 3.0), p >= 90 ? isRed() : p >= 70 ? isOrange() : isGreen());
		char t[16];
		if (pct[i] < 0) snprintf(t, sizeof(t), "\xE2\x80\x94");
		else snprintf(t, sizeof(t), "%d %%", p);
		id k2 = rdInk;
		int d = rdDraw;
		rdDraw = 0;
		CGFloat tw = rdText(0, 0, t, f, 0);
		rdDraw = 1;
		rdText(IS_GW - 4 - tw, y + 1, t, f, 0);
		rdDraw = d;
		rdInk = k2;
	}
	m0(img, "unlockFocus");
	return img;
}
/* memory: one stacked bar, wired / apps / compressed / cached, free as the track */
static id isMemBar(const long long *part, long long total) {
	id img = isImgNew(IS_GW, 16);
	rdFill(rdRound(0.5, 3, IS_GW - 1, 10, 5.0), rdAlpha(rdInk, 0.14));
	CGFloat x = 0.5;
	for (int i = 0; i < 4 && total > 0; i++) {
		CGFloat w = (IS_GW - 1) * (double)part[i] / (double)total;
		if (w < 0.5) continue;
		if (x + w > IS_GW - 0.5) w = IS_GW - 0.5 - x;
		NSRect r = {{x, 3}, {w, 10}};
		m0(isDotColour(i), "set");
		((void (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("fillRect:"), r);
		x += w;
	}
	id fr = rdRound(0.5, 3, IS_GW - 1, 10, 5.0);   /* round the ends: stroke the outline in the menu's own fill */
	((void (*)(id, SEL, CGFloat))objc_msgSend)(fr, S("setLineWidth:"), 1.0);
	m0(rdAlpha(rdInk, 0.18), "set");
	m0(fr, "stroke");
	m0(img, "unlockFocus");
	return img;
}
/* the battery, big: outline, level fill, the percent beside it */
static id isBigBattery(int pct, int charging) {
	id img = isImgNew(IS_GW, 30);
	id o = rdRound(2.5, 4.5, 52, 22, 5.0);
	((void (*)(id, SEL, CGFloat))objc_msgSend)(o, S("setLineWidth:"), 1.5);
	m0(rdAlpha(rdInk, 0.55), "set");
	m0(o, "stroke");
	rdFill(rdRound(56, 11, 3, 8, 1.5), rdAlpha(rdInk, 0.55));
	int p = pct < 0 ? 0 : pct > 100 ? 100 : pct;
	if (p > 0)
		rdFill(rdRound(5.5, 7.5, 46.0 * p / 100.0 < 4 ? 4 : 46.0 * p / 100.0, 16, 3.0),
			p <= 10 ? isRed() : p <= 20 ? isOrange() : isGreen());
	if (charging) {                                /* a bolt */
		id b = m0(C("NSBezierPath"), "bezierPath");
		rdMove(b, 31, 24, 0); rdMove(b, 24, 14.5, 1); rdMove(b, 29.5, 14.5, 1);
		rdMove(b, 27, 6, 1); rdMove(b, 34, 16, 1); rdMove(b, 28.5, 16, 1);
		m0(b, "closePath");
		rdFill(b, grey(1.0));
	}
	char t[16];
	snprintf(t, sizeof(t), pct < 0 ? "\xE2\x80\x94" : "%d %%", p);
	rdText(70, 6, t, mFloat(C("NSFont"), "systemFontOfSize:", 17.0), 0);
	m0(img, "unlockFocus");
	return img;
}

/* ---- top processes: ps, only while a menu is open (Tiger's ps has -c, -r, -m and -o too) ---- */
typedef struct { char name[40]; int v10; } IsProc;   /* v10: percent x10, or KB */
static int isTop(int mem, IsProc *o, int want) {
	FILE *f = mem ? bgOut(0, "LC_ALL=C /bin/ps -axcmo rss,comm 2>/dev/null") : bgOut(1, "LC_ALL=C /bin/ps -axcro pcpu,comm 2>/dev/null");   /* open1 */
	if (!f) return 0;
	char line[256];
	int n = 0, first = 1;
	while (n < want && fgets(line, sizeof(line), f)) {
		if (first) { first = 0; continue; }          /* the heading */
		int a = 0, b = 0;
		char nm[64] = "";
		size_t l = strlen(line);
		if (l && line[l - 1] == '\n') line[l - 1] = 0;
		if (mem) { if (sscanf(line, " %d %63[^\n]", &a, nm) != 2) continue; }
		else if (sscanf(line, " %d.%d %63[^\n]", &a, &b, nm) != 3) continue;
		if (!strcmp(nm, "ps") || !strcmp(nm, "sh")) continue;
		snprintf(o[n].name, sizeof(o[n].name), "%s", !strcmp(nm, "kernel_task") ? "System (kernel)" :
			!strcmp(nm, "Acer5920GMonitor") ? "AspireSMC" : !strcmp(nm, "XPSSMCMonitor") ? "XPSSMC" : nm);   /* lay1a */
		o[n].v10 = mem ? a : a * 10 + b % 10;
		n++;
	}
	fclose(f);
	return n;
}
static void isProcs(id m, int mem) {
	IsProc p[5];
	int n = isTop(mem, p, 5);
	isHeader(m, mem ? "Most Memory" : "Most Processor Use", mem ? MON_ICON_MEMORY : MON_ICON_CPU);
	for (int i = 0; i < 5; i++) {
		char v[32];
		if (i >= n) { isProcRow(m, "", ""); continue; }   /* five rows always: the menu keeps its size */
		if (mem) mon_bytes((long long)p[i].v10 * 1024, v, sizeof(v));
		else snprintf(v, sizeof(v), "%d.%d %%", p[i].v10 / 10, p[i].v10 % 10);
		isProcRow(m, p[i].name, v);
	}
}

/* ---- now / high / low / average over the short history ---- */
static void isStats(id m, int mid) {
	char a[48], b[48], t[96];
	int n = rdHn[mid], hi = MON_NA, lo = MON_NA, cnt = 0;
	long long sum = 0;
	for (int i = 0; i < n; i++) {
		int x = rdRaw[mid][(rdHp[mid] - n + i + RD_HIST) % RD_HIST];
		if (x == MON_NA) continue;
		if (hi == MON_NA || x > hi) hi = x;
		if (lo == MON_NA || x < lo) lo = x;
		sum += x;
		cnt++;
	}
	int now = n > 0 ? rdRaw[mid][(rdHp[mid] - 1 + RD_HIST) % RD_HIST] : MON_NA;   /* istat8b: the bar's own sample, */
	if (now == MON_NA) {                          /* so Now and Highest never disagree with the bar */
		RdVal lv;
		rdValue(mid, &lv);
		now = lv.ok ? lv.raw : MON_NA;
	}
	riFmt(mid, now, a, sizeof(a));
	isKV(m, "Now", a, -1);
	riFmt(mid, cnt > 1 ? hi : MON_NA, a, sizeof(a));
	riFmt(mid, cnt > 1 ? lo : MON_NA, b, sizeof(b));
	snprintf(t, sizeof(t), "%s / %s", a, b);
	isKV(m, "Highest / lowest", t, -1);
	riFmt(mid, cnt > 1 ? (int)(sum / cnt) : MON_NA, a, sizeof(a));
	isKV(m, "Average", a, -1);
}
/* menumerge1: both values of a merged item, each with its colour in the graph, then highest, lowest and average of both.
   Always the same rows (a dash where a value isn't known): the open menu updates them in place */
static void isStats2(id m, int mid) {
	int id2[2] = {mid, rdMate(mid)}, lo[2], hi[2], av[2];
	int bat = mid == RD_BATTERY, gpu = mid == RD_GPU_TEMP;
	char a[48], b[48], t[112];
	for (int k = 0; k < 2; k++) {
		int r = id2[k], n = rdHn[r], cnt = 0, now;
		long long sum = 0;
		lo[k] = hi[k] = av[k] = MON_NA;
		for (int i = 0; i < n; i++) {
			int x = rdRaw[r][(rdHp[r] - n + i + RD_HIST) % RD_HIST];
			if (x == MON_NA) continue;
			if (hi[k] == MON_NA || x > hi[k]) hi[k] = x;
			if (lo[k] == MON_NA || x < lo[k]) lo[k] = x;
			sum += x;
			cnt++;
		}
		if (cnt > 1) av[k] = (int)(sum / cnt);
		else hi[k] = lo[k] = MON_NA;
		now = n > 0 ? rdRaw[r][(rdHp[r] - 1 + RD_HIST) % RD_HIST] : MON_NA;   /* the bar's own sample, as in isStats */
		if (now == MON_NA) {
			RdVal v;
			rdValue(r, &v);
			now = v.ok ? v.raw : MON_NA;
		}
		riFmt(r, now, a, sizeof(a));
		if (r == RD_POWER && now != MON_NA && now > 0)
			snprintf(t, sizeof(t), "%s %s", a, gR.bat_ma < 0 ? "out" : "in");   /* XPS: Amperage is negative on battery */
		else
			snprintf(t, sizeof(t), "%s", a);
		isKV(m, bat ? k ? "Power" : "Charge" : k ? gpu ? "Busy" : "Load" : "Temperature", t, bat && !k ? 5 : !bat && k ? 1 : 6);
	}
	if (bat) {                                     /* the charge hardly moves in 4 minutes: the power only */
		riFmt(RD_POWER, hi[1], a, sizeof(a));
		riFmt(RD_POWER, av[1], b, sizeof(b));
		snprintf(t, sizeof(t), "%s / %s", a, b);
		isKV(m, "Highest / average", t, -1);
		return;
	}
	static const char *const nm[3] = {"Highest", "Lowest", "Average"};
	for (int i = 0; i < 3; i++) {
		int *p = i == 0 ? hi : i == 1 ? lo : av;
		riFmt(mid, p[0], a, sizeof(a));
		riFmt(id2[1], p[1], b, sizeof(b));
		snprintf(t, sizeof(t), "%s \xC2\xB7 %s", a, b);
		isKV(m, nm[i], t, -1);
	}
}
static void isRowOf(id m, int row) {               /* one of the main menu's rows, by its own label */
	char v[96];
	mon_row_value(&gR, row, v, sizeof(v));
	isKV(m, mon_row_label(row), v, -1);
}
static void isTemp(id m, const char *name, int c) {
	char t[24];
	if (c == MON_NA || c <= 0 || c > 150) return;
	int f = mon_pref_get_int("MenuTempUnit", 0, 1, 0);
	snprintf(t, sizeof(t), "%d\xC2\xB0%s", f ? c * 9 / 5 + 32 : c, f ? "F" : "C");
	isKV(m, name, t, -1);
}
static void isMHz(id m, const char *name, int mhz) {
	char t[24];
	if (mhz == MON_NA || mhz <= 0) return;
	snprintf(t, sizeof(t), "%d MHz", mhz);
	isKV(m, name, t, -1);
}

/* ---- the sections ---- */
/* istat8b (deep pass 16 Dec): plain rows in place of "Turbo · slowed: 19 s · 0 s" and "Fan level · sensor: 4 · 88°" */
static void isDur(int s, char *o, size_t n) {
	if (s < 120) snprintf(o, n, "%d s", s);
	else if (s < 7200) snprintf(o, n, "%d min", (s + 30) / 60);
	else snprintf(o, n, "%d h %d min", s / 3600, s % 3600 / 60);
}
static void isTurbo(id m) {
	char t[48];
	int ida = gR.ida_s[0] == MON_NA && gR.ida_s[1] == MON_NA ? MON_NA :
		(gR.ida_s[0] == MON_NA ? 0 : gR.ida_s[0]) + (gR.ida_s[1] == MON_NA ? 0 : gR.ida_s[1]);
	int thr = gR.tcc_s == MON_NA && gR.prochot_s == MON_NA ? MON_NA :
		(gR.tcc_s == MON_NA ? 0 : gR.tcc_s) + (gR.prochot_s == MON_NA ? 0 : gR.prochot_s);
	int cap = MON_NA;                              /* XPS port: no Acer speed cap / EC throttle count */
	if (ida != MON_NA && isDbgV) { isDur(ida, t, sizeof(t)); isKV(m, "Turbo", t, -1); }   /* lay1a: Debug view */
	if (cap != MON_NA && cap > 0) {
		int h = (cap + 50) / 100;
		snprintf(t, sizeof(t), "now up to %d.%d GHz", h / 10, h % 10);
		isKV(m, "Slowed to cool down", t, -1);
	} else if (thr != MON_NA) {
		isDur(thr, t, sizeof(t));
		isKV(m, "Slowed to cool down", t, -1);
	}
}
static void isFanLevel(id m) {
	char t[48];
	if (gR.fan_held == MON_NA) return;
	if (gR.fan_menu != MON_NA && gR.fan_menu > 0) snprintf(t, sizeof(t), "%d (at least %d)", gR.fan_held, gR.fan_menu);
	else snprintf(t, sizeof(t), "%d of 4", gR.fan_held);
	isKV(m, "Fan level", t, -1);
}
static const MonSysInfo *isSys(void) {             /* istat9: CPU and GPU names, read once */
	static MonSysInfo si;
	static int ok;
	if (!ok) { memset(&si, 0, sizeof(si)); mon_sysinfo(&si); ok = 1; }
	return &si;
}
static void isCpu(id m, int mid) {
	char a[48], b[48], t[96];
	/* istat9: the average (own bar), then the physical cores, then their hyper-threads */
	int n = 0, nr = 0, pc[MON_MAXCPU + 1], raw[MON_MAXCPU];
	const char *nm[MON_MAXCPU + 1];
	static char cnb[MON_MAXCPU][12], hnb[MON_MAXCPU][16];   /* acc1: names for every CPU (was 8) */
	static const char *cn[MON_MAXCPU], *hn[MON_MAXCPU];
	if (!cn[0])
		for (int k = 0; k < MON_MAXCPU; k++) {
			snprintf(cnb[k], sizeof(cnb[k]), "Core %d", k + 1);
			snprintf(hnb[k], sizeof(hnb[k]), "Core %d HT", k + 1);
			cn[k] = cnb[k]; hn[k] = hnb[k];
		}
	if (rdHaveS && rdS.ncpu > 0 && rdS.cpu_pct[0] != MON_NA)
		for (; nr < rdS.ncpu && nr < MON_MAXCPU; nr++) raw[nr] = rdS.cpu_pct[nr];
	else
		for (; nr < 2 && gR.cpu_busy_pm[nr] != MON_NA && gR.cpu_busy_pm[nr] >= 0; nr++) raw[nr] = gR.cpu_busy_pm[nr] / 10;
	int cores = 0, threads = 0;
	size_t sl = sizeof(int);
	if (sysctlbyname("machdep.cpu.core_count", &cores, &sl, 0, 0) != 0) cores = 0;
	sl = sizeof(int);
	if (sysctlbyname("machdep.cpu.thread_count", &threads, &sl, 0, 0) != 0) threads = 0;
	if (isSys()->cpu[0]) {
		if (cores > 0 && threads > cores) snprintf(t, sizeof(t), "%s \xC2\xB7 %d cores, %d threads", isSys()->cpu, cores, threads);
		else if (cores > 1) snprintf(t, sizeof(t), "%s \xC2\xB7 %d cores", isSys()->cpu, cores);
		else snprintf(t, sizeof(t), "%s", isSys()->cpu);
		isHeader(m, t, MON_ICON_CPU);
	}
	if (nr > 1) {
		int s = 0;
		for (int i = 0; i < nr; i++) s += raw[i] < 0 ? 0 : raw[i];
		nm[n] = "Average";
		pc[n++] = (s + nr / 2) / nr;
	}
	int ht = cores > 0 && threads == 2 * cores && nr == threads;   /* XNU: logical CPUs in APIC-id order, pairs adjacent */
	int brief = mid == RD_CPU_TEMP;                /* menumerge1: the merged menu has to fit 800 points: a bar per core, */
	for (int pass = 0; pass < (ht && !brief ? 2 : 1); pass++)   /* the threads are in Processor Speed's menu */
		for (int i = pass; i < nr; i += ht ? 2 : 1) {
			if (ht && brief) {
				nm[n] = cn[i / 2];
				pc[n++] = ((raw[i] < 0 ? 0 : raw[i]) + (raw[i + 1] < 0 ? 0 : raw[i + 1]) + 1) / 2;
				continue;
			}
			nm[n] = ht ? (pass ? hn[i / 2] : cn[i / 2]) : cn[i];
			pc[n++] = raw[i];
		}
	if (n > 0 && !isClassic())
		isPic(m, isBars(nm, pc, n), n * IS_BAR_ROW + 2);
	else
		for (int i = 0; i < n; i++) { snprintf(t, sizeof(t), "%d %%", pc[i]); isKV(m, nm[i], t, -1); }
	if (rdHaveS && rdS.load100[0] >= 0 && isDbgV) {   /* lay1a: Debug view */
		snprintf(t, sizeof(t), "%d.%02d  %d.%02d  %d.%02d", rdS.load100[0] / 100, rdS.load100[0] % 100, rdS.load100[1] / 100,
			rdS.load100[1] % 100, rdS.load100[2] / 100, rdS.load100[2] % 100);
		isKV(m, "Load average", t, -1);
	}
	if (!brief && rdHaveS && rdS.uptime_s > 0) {
		mon_duration(rdS.uptime_s, a, sizeof(a));
		isKV(m, "Up for", a, -1);
	}
	if (brief) {                                   /* menumerge1: the load is above; that row is "Load: 2.60 GHz, 34 %" */
		int mhz = gR.cpu_mhz[0] > gR.cpu_mhz[1] ? gR.cpu_mhz[0] : gR.cpu_mhz[1];
		isMHz(m, "Speed", mhz);
	} else if (mid != RD_CPU_CLOCK) isRowOf(m, R_CPU_CLOCK);
	isTurbo(m);
	if (mid == RD_CPU_CLOCK) {
		isMHz(m, "Core 1 clock", gR.cpu_mhz[0]);
		isMHz(m, "Core 2 clock", gR.cpu_mhz[1]);
		isMHz(m, "Fastest seen", gR.cpu_mhz_max[0] > gR.cpu_mhz_max[1] ? gR.cpu_mhz_max[0] : gR.cpu_mhz_max[1]);
		if (gR.cpu_nominal_khz != MON_NA && gR.cpu_nominal_khz > 0) isMHz(m, "Rated speed", gR.cpu_nominal_khz / 1000);
	}
	/* graphics (iStat shows it in the CPU menu); menumerge1: not in the merged menu, the Graphics item has it */
	if (mid == RD_CPU_CLOCK && rdHaveS && (rdS.gpu_pct != MON_NA || rdS.vram_used >= 0)) {
		isHeader(m, isSys()->gpu[0] ? isSys()->gpu : "Graphics", MON_ICON_GPU);   /* istat9 */
		if (rdS.gpu_pct != MON_NA) { snprintf(t, sizeof(t), "%d %%", rdS.gpu_pct); isKV(m, "Busy", t, -1); }
		if (rdS.vram_used >= 0) {
			mon_bytes(rdS.vram_used, a, sizeof(a));
			if (rdS.vram_free >= 0) {
				mon_bytes(rdS.vram_used + rdS.vram_free, b, sizeof(b));
				snprintf(t, sizeof(t), "%s of %s", a, b);
			} else
				snprintf(t, sizeof(t), "%s", a);
			isKV(m, "Video memory", t, -1);
		}
		isTemp(m, "Temperature", gR.gpu_t != MON_NA ? gR.gpu_t : gR.ec_gpu_t);
	}
	if (mid != RD_CPU_TEMP) isProcs(m, 0);
}
static void isSensors(id m, int mid) {
	isHeader(m, "Temperatures", MON_ICON_TEMP);
	isTemp(m, "Processor core 1", gR.cpu_t[0]);
	isTemp(m, "Processor core 2", gR.cpu_t[1]);
	isTemp(m, "Near the processor", gR.ec_t);
	isTemp(m, "Graphics", gR.gpu_t != MON_NA ? gR.gpu_t : gR.ec_gpu_t);
	isTemp(m, "Chipset", gR.mch_t);
	if (gR.bat_present > 0 && gR.bat_temp_c100 != MON_NA && gR.bat_temp_c100 > 0) isTemp(m, "Battery", gR.bat_temp_c100 / 100);
	if (gR.fan_rpm != MON_NA && gR.fan_rpm >= 0) {
		if (mid == RD_CPU_TEMP) {                  /* menumerge1: one row in the long menu */
			char t[32];
			snprintf(t, sizeof(t), "%d rpm", gR.fan_rpm);
			isKV(m, "Fan", t, -1);
		} else if (mid != RD_FAN) {              /* istat8b: the Fan menu's own header and Now say it */
			isHeader(m, "Fan", MON_ICON_FAN);
			char t[32];
			snprintf(t, sizeof(t), "%d rpm", gR.fan_rpm);
			isKV(m, "Speed", t, -1);
		}
		if (mid != RD_CPU_TEMP) isFanLevel(m);                         /* the EC sensor is "Near the processor" above */
	}
	if (mid == RD_CPU_TEMP) {                      /* menumerge1: isCpu has the clock */
		if (isDbgV) isRowOf(m, R_CPU_VOLT);
		return;
	}
	if (isDbgV) {                                  /* lay1a: voltage and graphics clocks are Debug view rows */
		isHeader(m, "Clocks & Power", MON_ICON_POWER);
		isRowOf(m, R_CPU_CLOCK);
		isRowOf(m, R_CPU_VOLT);
		isRowOf(m, R_GPU_CLOCK);
	} else {
		isHeader(m, "Processor", MON_ICON_CPU);
		isRowOf(m, R_CPU_CLOCK);
	}
}
static void isBattery(id m, int mid) {
	char b[48], t[96];
	RdVal bv;
	rdValue(RD_BATTERY, &bv);
	if (mid == RD_BATTERY && !isClassic())
		isPic(m, isBigBattery(bv.ok ? bv.pct : -1, gR.bat_charging > 0), 30);
	if (gR.bat_present > 0) {
		const char *st = gR.bat_full > 0 ? "Fully charged" : gR.bat_charging > 0 ? "Charging" : gR.bat_ac > 0 ? "Not charging" :
			"On battery";
		if (gR.bat_time != MON_NA && gR.bat_time > 0 && gR.bat_time < 6000 && gR.bat_full <= 0) {
			snprintf(t, sizeof(t), "%s, %d:%02d %s", st, gR.bat_time / 60, gR.bat_time % 60,
				gR.bat_charging > 0 ? "to full" : "left");
			isKV(m, "State", t, -1);
		} else
			isKV(m, "State", st, -1);
		if (gR.bat_max > 0 && gR.bat_design > 0) {
			snprintf(t, sizeof(t), "%d %%", gR.bat_max * 100 / gR.bat_design);
			isKV(m, "Health", t, -1);
			snprintf(t, sizeof(t), "%d of %d mAh", gR.bat_cur > 0 ? gR.bat_cur : 0, gR.bat_max);
			isKV(m, "Capacity", t, -1);                /* menumerge1: Charge is the row above */
		}
		if (gR.bat_cycles != MON_NA && gR.bat_cycles >= 0) { snprintf(t, sizeof(t), "%d", gR.bat_cycles); isKV(m, "Cycles", t, -1); }
		RdVal pw;
		rdValue(RD_POWER, &pw);
		if (pw.ok && mid != RD_BATTERY) {          /* menumerge1: isStats2 has it */
			snprintf(t, sizeof(t), "%d.%d W %s", pw.raw / 10, pw.raw % 10, gR.bat_ma < 0 ? "out" : "in");
			isKV(m, "Power", t, -1);
		}
		if (gR.bat_mv != MON_NA && gR.bat_mv > 0 && isDbgV) {   /* lay1a: Debug view */ snprintf(t, sizeof(t), "%d.%02d V", gR.bat_mv / 1000, gR.bat_mv % 1000 / 10); isKV(m, "Voltage", t, -1); }
		isTemp(m, "Temperature", gR.bat_temp_c100 != MON_NA && gR.bat_temp_c100 > 0 ? gR.bat_temp_c100 / 100 : MON_NA);
		if (gR.bat_maker[0] || gR.bat_name[0]) {
			snprintf(t, sizeof(t), "%s%s%s", gR.bat_maker, gR.bat_maker[0] && gR.bat_name[0] ? " " : "", gR.bat_name);
			isKV(m, "Made by", t, -1);
		}
	} else
		isKV(m, "State", "No battery", -1);
	/* XPS: no AirPods rows (owner 10 Dec: AirPods only as fix-ups on the XPS) */
	(void)b;
}
static void isMemory(id m) {
	char a[48], b[48], t[96];
	if (!rdHaveS || rdS.mem_total <= 0) return;
	long long part[4] = {rdS.mem_wired, rdS.mem_active, rdS.mem_comp > 0 ? rdS.mem_comp : 0, rdS.mem_inactive};
	if (!isClassic()) isPic(m, isMemBar(part, rdS.mem_total), 16);
	mon_bytes(rdS.mem_used, a, sizeof(a));
	mon_bytes(rdS.mem_total, b, sizeof(b));
	snprintf(t, sizeof(t), "%s of %s", a, b);
	isKV(m, "In use", t, -1);
	static const char *const pn[4] = {"System", "Apps", "Compressed", "Cached"};   /* lay1a: was "Wired (system)" */
	for (int i = 0; i < 4; i++) {
		if (i == 2 && part[2] <= 0) continue;
		mon_bytes(part[i], a, sizeof(a));
		isKV(m, pn[i], a, i);
	}
	mon_bytes(rdS.mem_free, a, sizeof(a));
	isKV(m, "Free", a, 4);
	int lvl = 0;
	size_t l = sizeof(lvl);
	if (darwinMajor() >= 13 && sysctlbyname("kern.memorystatus_vm_pressure_level", &lvl, &l, 0, 0) == 0 && lvl > 0)
		isKV(m, "Pressure", lvl >= 4 ? "High" : lvl >= 2 ? "Rising" : "Normal", -1);
	if (rdS.swap_total > 0 || rdS.swap_used > 0) {
		mon_bytes(rdS.swap_used, a, sizeof(a));
		mon_bytes(rdS.swap_total, b, sizeof(b));
		snprintf(t, sizeof(t), "%s of %s", a, b);
		isKV(m, "Swap used", t, -1);
	}
	isProcs(m, 1);
}
extern void *dlopen(const char *path, int mode);
static double isWifiRate(const char *bsd) {           /* acc1: CoreWLAN's transmit rate, Mbit/s; 0 = no answer */
	static int tried;
	if (!tried) {
		tried = 1;
		dlopen("/System/Library/Frameworks/CoreWLAN.framework/CoreWLAN", 1);
	}
	id cl = C("CWWiFiClient"), c = cl ? m0(cl, "sharedWiFiClient") : 0;   /* cls-ok: 10.10+, nil-tested on this line */
	id ifc = c ? m1(c, "interfaceWithName:", ns(bsd)) : 0;
	if (!ifc || !((BOOL (*)(id, SEL, SEL))objc_msgSend)(ifc, S("respondsToSelector:"), S("transmitRate")))
		return 0;
	return ((double (*)(id, SEL))objc_msgSend)(ifc, S("transmitRate"));   /* x86_64 / arm64: double in xmm0 / d0 */
}
static void isSpeed(int mbit, char *t, size_t n) {    /* acc1: 2500 -> 2.5 Gbit/s, not 2 */
	int dec = (mbit % 1000 + 50) / 100;
	if (mbit >= 1000 && dec > 0 && dec < 10)
		snprintf(t, n, "%d.%d Gbit/s", mbit / 1000, dec);
	else if (mbit >= 1000)
		snprintf(t, n, "%d Gbit/s", (mbit + 500) / 1000);
	else
		snprintf(t, n, "%d Mbit/s", mbit);
}
#include "mon_istat9x.inc"                     /* istat9: weather, per-program use, disk health */
static void isNetwork(id m) {
	char a[48], b[48], t[96];
	int rx, tx;
	isNetRates(&rx, &tx);
	mon_rate(rx, a, sizeof(a));
	isKV(m, "Download", a, 1);
	mon_rate(tx, a, sizeof(a));
	isKV(m, "Upload", a, 0);
	int prx = 0, ptx = 0;
	for (int i = 0; i < isNn; i++) {
		int k = (isNp - isNn + i + RD_HIST) % RD_HIST;
		if (isNRx[k] > prx) prx = isNRx[k];
		if (isNTx[k] > ptx) ptx = isNTx[k];
	}
	mon_rate(prx, a, sizeof(a));
	mon_rate(ptx, b, sizeof(b));
	snprintf(t, sizeof(t), "%s / %s", a, b);
	isKV(m, "Peak down / up", t, -1);
	for (int i = 0; rdHaveS && i < rdS.nnet; i++) {
		MonNet *n = &rdS.net[i];
		if (n->link != 1) continue;
		int dbg = isDbgV;                          /* lay1a: the interface name, MAC and link rates are Debug view text */
		if (dbg) snprintf(t, sizeof(t), "%s (%s)", n->wifi ? wifiText("Wi-Fi") : "Ethernet", n->name);
		else snprintf(t, sizeof(t), "%s", n->wifi ? wifiText("Wi-Fi") : "Ethernet");
		isHeader(m, t, n->wifi ? MON_ICON_WIFI : MON_ICON_NET);
		if (n->ip[0]) isKV(m, "Address", n->ip, -1);
		if (n->mac[0] && dbg) isKV(m, "Hardware address", n->mac, -1);
		if (!dbg) {
		} else if (n->wifi) {                                 /* acc1: the driver's IOLinkSpeed is not the Wi-Fi rate */
			double r = isWifiRate(n->name);
			if (r > 0.5) {
				isSpeed((int)(r + 0.5), t, sizeof(t));
				isKV(m, "Transmit rate", t, -1);
			}
		} else if (n->mbit > 0) {
			isSpeed(n->mbit, t, sizeof(t));
			isKV(m, "Link speed", t, -1);
		}
		mon_bytes((long long)n->rx, a, sizeof(a));
		mon_bytes((long long)n->tx, b, sizeof(b));
		snprintf(t, sizeof(t), "%s / %s", a, b);
		isKV(m, "Since start-up", t, -1);
	}
	is9Uses(m, 1);                                 /* istat9 */
}
/* local volumes (df -kl, as Disk Utility counts them) with a used bar each */
static void isVolumes(id m) {
	FILE *f = bgOut(2, "LC_ALL=C /bin/df -kl 2>/dev/null");   /* open1 */
	if (!f) return;
	char line[512], t[96], a[48], b[48];
	int first = 1, n = 0;
	const char *nm[6];
	int pc[6];
	static char names[6][40];
	char val[6][64];
	while (n < 6 && fgets(line, sizeof(line), f)) {
		if (first) { first = 0; continue; }
		long long tot = 0, used = 0, avail = 0;
		int pct = 0, off = 0;
		char dev[128];
		size_t l = strlen(line);
		if (l && line[l - 1] == '\n') line[l - 1] = 0;
		if (sscanf(line, "%127s %lld %lld %lld %d%%%n", dev, &tot, &used, &avail, &pct, &off) < 5 || strncmp(dev, "/dev/", 5))
			continue;
		char *p = line + off;
		long long x1, x2;
		int p2, o2 = 0;
		while (*p == ' ') p++;
		if (sscanf(p, "%lld %lld %d%%%n", &x1, &x2, &p2, &o2) == 3 && o2) p += o2;   /* 10.6+: inode columns */
		while (*p == ' ') p++;
		if (strcmp(p, "/") && strncmp(p, "/Volumes/", 9)) continue;   /* not /System/Volumes/..., /private/var/vm */
		const char *base = strcmp(p, "/") ? p + 9 : 0;
		if (!base) {                               /* the startup disk's own name */
			id dn = ((id (*)(id, SEL, id))objc_msgSend)(m0(C("NSFileManager"), "defaultManager"), S("displayNameAtPath:"), ns("/"));
			const char *s = dn ? ((const char *(*)(id, SEL))objc_msgSend)(dn, S("UTF8String")) : 0;
			base = s && *s ? s : "Startup disk";
		}
		snprintf(names[n], sizeof(names[n]), "%s", base);
		nm[n] = names[n];
		pc[n] = pct;
		mon_bytes(avail * 1024, a, sizeof(a));
		mon_bytes(tot * 1024, b, sizeof(b));
		snprintf(val[n], sizeof(val[n]), "%s free of %s", a, b);
		n++;
	}
	fclose(f);
	if (!n) return;
	isHeader(m, "Disks", MON_ICON_SYSTEM);          /* lay1a: the Finder's word */
	for (int i = 0; i < n; i++) {
		isKV(m, nm[i], val[i], -1);
		if (!isClassic()) {
			const char *one[1] = {"Used"};
			isPic(m, isBars(one, &pc[i], 1), IS_BAR_ROW + 2);
		}
	}
	(void)t;
}

/* ---- the graphics chip: busy, memory, clock and the apps using it (gpumenu1, owner 31 Dec 2026) ---- */
#include "mon_gpuapps.inc"
static volatile int isGpuBusy;
static int isGpuKind = -1;                         /* the kind of app list the menu was built for; -1: no answer yet */
static void isGraphics(id m) {
	char a[48], b[48], t[96];
	const char *nm[2];
	int pc[2], n = 0;
	long long total = rdHaveS && rdS.vram_used >= 0 && rdS.vram_free >= 0 ? rdS.vram_used + rdS.vram_free : 0;
	isHeader(m, isSys()->gpu[0] ? isSys()->gpu : "Graphics Chip", MON_ICON_GPU);
	if (!isTwo(RD_GPU_TEMP) && rdHaveS && rdS.gpu_pct != MON_NA) { nm[n] = "Busy"; pc[n++] = rdS.gpu_pct; }   /* else isStats2 has it */
	if (total > 0) { nm[n] = "Memory"; pc[n++] = (int)(rdS.vram_used * 100 / total); }
	if (n && !isClassic()) isPic(m, isBars(nm, pc, n), n * IS_BAR_ROW + 2);
	if (rdHaveS && rdS.vram_used >= 0) {
		mon_bytes(rdS.vram_used, a, sizeof(a));
		if (total > 0) { mon_bytes(total, b, sizeof(b)); snprintf(t, sizeof(t), "%s of %s", a, b); }
		else snprintf(t, sizeof(t), "%s", a);
		isKV(m, "Memory in use", t, -1);
	}
	if (gR.gpu_core != MON_NA || gR.gpu_shader != MON_NA || gR.gpu_mem != MON_NA) isRowOf(m, R_GPU_CLOCK);
	const GpuaAns *g = gpuaNow();
	if (!isUpd) isGpuKind = g ? g->kind : -1;
	if (g && g->kind == GPUA_NONE) { isKV(m, "Apps using it", "Not known", -1); return; }
	isHeader(m, g && g->kind == GPUA_NAMES ? "Apps Using Graphics" : "Most Graphics Use", MON_ICON_GPU);
	for (int i = 0; i < GPUA_TOP; i++) {           /* five rows always: the menu keeps its size */
		if (!g || !g->ready || i >= g->n) {
			isProcRow(m, i ? "" : !g || !g->ready ? "Measuring\xE2\x80\xA6" : "Nothing right now", "");
			continue;
		}
		if (g->top[i].v10 < 0) t[0] = 0;
		else snprintf(t, sizeof(t), "%d.%d %%", g->top[i].v10 / 10, g->top[i].v10 % 10);
		isProcRow(m, g->top[i].name, t);
	}
	if (g && g->kind == GPUA_NAMES) isKV(m, "Use per app", "Not known", -1);   /* 10.9's drivers name the apps but don't measure them */
}
static void isGpuDone(void *p) {                   /* main queue */
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	const GpuaAns *g = gpuaNow();
	isGpuBusy = 0;
	if (g && riMenu[RD_GPU_TEMP] && (isOpen == RD_GPU_TEMP || g->kind != isGpuKind))
		isFill(RD_GPU_TEMP, g->kind == isGpuKind);
	m0(pool, "drain");
}
static void isGpuWork(void *p) {                   /* background queue */
	gpuaTake();
	dispatch_async_f(&_dispatch_main_q, 0, isGpuDone);
}
static void isGpuKick(void) {
	if (isGpuBusy) return;
	isGpuBusy = 1;
	dispatch_async_f(dispatch_get_global_queue(0, 0), 0, isGpuWork);
}

/* ---- one reading's menu ---- */
static void isFill(int mid, int upd) {
	id m = riMenu[mid];
	isUpd = upd && !isClassic();
	isSlotN = 0;
	isSlotOk = 1;
	if (!isUpd) isDbgV = layDbg();                 /* lay1a: one answer per build */
	if (!isUpd) {
		if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(m, S("respondsToSelector:"), S("removeAllItems")))
			m0(m, "removeAllItems");               /* 10.6+ */
		else
			for (long i = mGetLong(m, "numberOfItems") - 1; i >= 0; i--)
				mLong(m, "removeItemAtIndex:", i);
	}
	static const int icon[RD_N] = {MON_ICON_CPU, MON_ICON_CPU, MON_ICON_CPU, MON_ICON_GPU, MON_ICON_FAN, MON_ICON_BATTERY,
		MON_ICON_POWER, MON_ICON_MEMORY, MON_ICON_NET, MON_ICON_SYSTEM, MON_ICON_SUN, MON_ICON_GPU};
	isHeader(m, riName[mid], icon[mid]);
	if (mid == RD_WEATHER || mid == RD_CLOCK) {                         /* istat9: no history to draw */
		if (mid == RD_CLOCK) is9Clock(m);
		else is9WeatherRows(m);
		if (isUpd) return;
		isSlotMade = isSlotN;                      /* istat9f */
		addSeparator(m);
		is9Actions(m, mid);
		addSeparator(m);
		addItem(m, "Hide This Reading", "riHide:", mid);
		addItem(m, "Readings Options\xE2\x80\xA6", "riOptions:", 0);
		return;
	}
	if (rdHn[mid] >= 3 || (mid == RD_NETWORK && isNn >= 3))
		isPic(m, isGraph(mid, mid == RD_NETWORK ? 76 : 64), mid == RD_NETWORK ? 76 : 64);
	if (isHrN[mid] >= 2)
		isPic(m, isHourGraph(mid, 30), 30);
	if (isTwo(mid))                                /* menumerge1 */
		isStats2(m, mid);
	else if (mid != RD_NETWORK && mid != RD_MEMORY)
		isStats(m, mid);
	switch (mid) {
	case RD_CPU_LOAD: case RD_CPU_CLOCK: isCpu(m, mid); break;
	case RD_GPU_TEMP: isGraphics(m); break;          /* gpumenu1 */
	case RD_CPU_TEMP:                              /* menumerge1: cores, then the temperatures, then the busiest programs */
		isCpu(m, mid);
		isSensors(m, mid);
		isProcs(m, 0);
		break;
	case RD_FAN: isSensors(m, mid); break;
	case RD_BATTERY: case RD_POWER: isBattery(m, mid); break;
	case RD_MEMORY: isMemory(m); break;
	case RD_NETWORK: isNetwork(m); break;
	case RD_DISK: isVolumes(m); is9Uses(m, 0); is9HealthRows(m); break;   /* istat9 */
	}
	if (isUpd) return;                             /* the actions stay as they are */
	isSlotMade = isSlotN;                          /* lay1a */
	addSeparator(m);
	switch (mid) {
	case RD_CPU_TEMP: case RD_CPU_LOAD: case RD_CPU_CLOCK: case RD_GPU_TEMP: case RD_MEMORY:
		addItem(m, "Open Activity Monitor", "riApp:", 0);
		if (mid != RD_MEMORY) {                    /* istat9 */
			addItem(m, "Open System Information", "riApp:", 2);
			addItem(m, "XPSSMC Settings\xE2\x80\xA6", "openPrefs:", 1);   /* paneopen1 */
		}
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
		addItem(m, "XPSSMC Settings\xE2\x80\xA6", "openPrefs:", 2);   /* istat9, paneopen1 */
		break;
	case RD_FAN:                                   /* the main menu's fan choices (as before) */
		if (gXFanParent) {                         /* istat9: XPS fan modes, as the main menu's Fans */
			id h = addItem(m, "Fan Mode", 0, 0);
			mBool(h, "setEnabled:", 0);
			for (int l = 0; l < 3; l++)
				if (gXFan[l]) {
					id it = addItem(m, "", "xfan:", mGetLong(gXFan[l], "tag"));
					m1(it, "setTitle:", m0(gXFan[l], "title"));
					m1(it, "setToolTip:", m0(gXFan[l], "toolTip"));   /* lay1a: the main menu item's words */
					mLong(it, "setState:", mGetLong(gXFan[l], "state"));
					mBool(it, "setEnabled:", riB(gXFan[l], "isEnabled"));
					if (!AW_CLASSIC)
						mLong(it, "setIndentationLevel:", 1);
				}
		}
		addItem(m, "Cooling Settings\xE2\x80\xA6", "openPrefs:", 1);   /* paneopen1, coolset (Acer 7m parity) */
		if (gFanParent && (AW_CLASSIC || !riB(gFanParent, "isHidden"))) {
			id h = addItem(m, "Minimum Fan Speed", 0, 0);
			mBool(h, "setEnabled:", 0);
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

/* ---- the Keep Awake cup as its own menu bar item (MenuSeparateItems): the system spaces it from the e like any
   other item, and clicking it opens the Keep Awake choices (copies of the main menu's, same actions and tags) ---- */
static void isCupFill(void) {
	id m = isCupMenu;
	if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(m, S("respondsToSelector:"), S("removeAllItems")))
		m0(m, "removeAllItems");
	else
		for (long i = mGetLong(m, "numberOfItems") - 1; i >= 0; i--)
			mLong(m, "removeItemAtIndex:", i);
	id src = gAwItem ? m0(gAwItem, "submenu") : 0;
	long n = src ? mGetLong(src, "numberOfItems") : 0;
	isHeader(m, "Keep Awake", MON_ICON_SUN);
	for (long i = 0; i < n; i++) {
		id s = ((id (*)(id, SEL, long))objc_msgSend)(src, S("itemAtIndex:"), i);
		if (riB(s, "isSeparatorItem")) { addSeparator(m); continue; }   /* sel-ok: NSMenuItem isSeparatorItem 10.0 */
		if (!AW_CLASSIC && riB(s, "isHidden")) continue;
		SEL act = ((SEL (*)(id, SEL))objc_msgSend)(s, S("action"));   /* sel-ok: NSMenuItem action 10.0 */
		id it = addItem(m, "", 0, mGetLong(s, "tag"));
		m1(it, "setTitle:", m0(s, "title"));
		if (act) {
			((void (*)(id, SEL, SEL))objc_msgSend)(it, S("setAction:"), act);
			m1(it, "setTarget:", gTarget);
		}
		mLong(it, "setState:", mGetLong(s, "state"));
		mBool(it, "setEnabled:", riB(s, "isEnabled"));
		id tip = m0(s, "toolTip");                 /* sel-ok: NSMenuItem toolTip 10.0 (setToolTip: is used on 10.4 already) */
		if (tip) m1(it, "setToolTip:", tip);
	}
}
static void isCupDrop(void) {
	if (!isCupItem) return;
	m1(m0(C("NSStatusBar"), "systemStatusBar"), "removeStatusItem:", isCupItem);
	m0(isCupItem, "release");
	m0(isCupMenu, "release");
	isCupItem = isCupMenu = 0;
}
/* from rdApply: show = the cup should be its own item now; returns 1 when it is (the icon image then leaves it out) */
static int isCupApply(int show, int colour) {
	if (!show) { isCupDrop(); return 0; }
	if (!isCupItem) {
		id si = mFloat(m0(C("NSStatusBar"), "systemStatusBar"), "statusItemWithLength:", -1.0);
		m0(si, "retain");
		if (!((BOOL (*)(id, SEL, SEL))objc_msgSend)(si, S("respondsToSelector:"), S("button")))
			mBool(si, "setHighlightMode:", 1);
		mBool(si, "setEnabled:", 1);
		if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(si, S("respondsToSelector:"), S("setAutosaveName:")))
			m1(si, "setAutosaveName:", ns("AspireSMC.awake"));
		id m = newMenu("Keep Awake");
		addItem(m, "Keep Awake", 0, 0);            /* never empty before isCupFill */
		m1(m, "setDelegate:", gTarget);
		m1(si, "setMenu:", m);
		isCupItem = si;
		isCupMenu = m;
		if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(si, S("respondsToSelector:"), S("setToolTip:")))
			m1(si, "setToolTip:", ns("Keep Awake is on: this laptop won\xE2\x80\x99t sleep by itself"));
	}
	int dark = rdBarDark(isCupItem), tmpl = !colour && flat(), pill = darwinMajor() >= 20;
	id img, alt = 0;
	RdItem none[1];
	if (tmpl)
		img = rdImage(0, none, 0, 1, 0, grey(0.0));
	else {
		img = rdImage(0, none, 0, 1, 0, dark ? grey(1.0) : grey(flat() ? 0.0 : 0.13));
		if (!pill) alt = rdImage(0, none, 0, 1, 0, grey(1.0));
	}
	if (tmpl) mBool(img, "setTemplate:", 1);
	m1(isCupItem, "setImage:", img);
	m1(isCupItem, "setAlternateImage:", alt);
	m0(img, "release");
	if (alt) m0(alt, "release");
	return 1;
}

/* ---- open / live / close ---- */
static int isMenuMid(id menu) {
	if (menu && menu == isCupMenu) return RD_N;
	for (int i = 0; i < RD_N; i++)
		if (riMenu[i] && riMenu[i] == menu) return i;
	return -1;
}
/* from aMenuWillOpen (menuNeedsUpdate: and menuWillOpen:): 1 when it was one of these menus */
static void tickSoon(void);                        /* mon_app.c */
static int isMenuEvent(id menu, SEL sel) {
	int mid = isMenuMid(menu);
	if (mid < 0) return 0;
	if (sel == S("menuWillOpen:")) {               /* 10.5+: already filled by menuNeedsUpdate:; now live */
		isOpen = mid;
		gNextLive = CFAbsoluteTimeGetCurrent() + 2.0;   /* br: live from 2 s on; the timer may be set for 5 s */
		tickSoon();
		return 1;
	}
	if (mid == RD_N) isCupFill();
	else {
		if (rdHaveS && mid == RD_CPU_CLOCK)
			mon_stats_part(&rdS, MON_STATS_GPU);   /* menumerge1: the closed bar doesn't read it for this one */
		isKick(mid);                               /* istat9 */
		if (mid == RD_GPU_TEMP) isGpuKick();       /* gpumenu1 */
		isFill(mid, 0);
	}
	return 1;
}
static void isMenuClosed(id menu) {
	if (isMenuMid(menu) >= 0) isOpen = -1;
}
/* from tick(), every 2 s while a reading's menu is open (the app's refresh() samples every 5 s meanwhile) */
static void isLive(void) {
	if (isOpen < 0 || isOpen >= RD_N || !riMenu[isOpen]) return;
	if (rdHaveS) mon_stats(&rdS);                  /* fresh per-core, memory and network numbers for the open menu */
	isKick(isOpen);                                /* istat9 */
	if (isOpen == RD_GPU_TEMP) isGpuKick();        /* gpumenu1 */
	isFill(isOpen, 1);
}
