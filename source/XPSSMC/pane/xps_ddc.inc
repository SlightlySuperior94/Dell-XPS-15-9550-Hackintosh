/* xps_ddc.inc - Devices > Displays: "Monitors & TVs", external screens over DDC/CI (xps-1217-ddc1, 17 Dec 2026).
   Owner 17 Dec: full monitor / TV control on the Acer AND the XPS; external brightness follows the main
   brightness slider; the display tab gets brightness, contrast, volume, mute and input. Ported from the Acer
   prefpane/pane_ddc.inc (ddc1 payload); ddc_core.[ch] is the shared ddc1 layer, unchanged.
   One card across both columns under the Displays cards:
     left:  Screen, Brightness, Contrast, Volume, Mute, "Follow the built-in brightness" (DDCSync), Dim in software (Debug view)
     right: Input (the screen's own list), Picture (colour preset), Sharpness, Red / Green / Blue
     under: one line saying how the screen is reached (or how to plug one in)
   A control the screen does not list is dimmed, never hidden (the rows stay where they are).
   XPS rules kept: framebuffer I2C only (ddc_core never touches HID or USB); the bus work runs on ddc_core's own thread.
   Lifetime (DDC thread, 17 Dec): the worker runs only while this card can be seen. ddcWatch() (from refresh) starts it
   when the Displays page is on screen and stops it when the page is left; the pane's timer stopping and didUnselect
   stop it too. The pane NEVER dims in software (ddc_set_nogamma(1): the core marks soft screens and keeps their level only): it writes DDCSoftPct.<vendor>.<model>.<serial>
   in org.xpssmc.monitor and posts org.xpssmc.monitor.ddc, and the menu app applies it, so the dimming outlives the pane.
   Prefs (org.xpssmc.monitor): DDCOn 1, DDCSync 1, DDCSoftDim 1 (0 never, 1 when the screen can't, 2 always). */
#include "ddc_core.h"

enum { DDC_P_BRIGHT, DDC_P_CONTRAST, DDC_P_VOLUME, DDC_P_SHARP, DDC_P_RED, DDC_P_GREEN, DDC_P_BLUE, DDC_P_N };
static const int kDdcPSlot[DDC_P_N] = {DDC_BRIGHT, DDC_CONTRAST, DDC_VOLUME, DDC_SHARP, DDC_RED, DDC_GREEN, DDC_BLUE};
static id gDdcPick[3], gDdcSl[3][DDC_P_N], gDdcPct[3][DDC_P_N], gDdcMute[3], gDdcIn[3], gDdcPre[3], gDdcSync[3],
	gDdcSoft[3], gDdcInfo[3], gDdcOnSw[3];
static int gDdcSel, gDdcPGen = -1, gDdcStarted, gDdcInCodes[3][16], gDdcInN[3], gDdcPickN[3] = {-1, -1, -1};
static double gDdcPHold;
static uint32_t gDdcSelId;                        /* ddc1h (core v9 R8): the display the controls show, not its place in the list */
static int ddcPSel(void) { return gDdcSelId ? ddc_index_of(gDdcSelId) : -1; }   /* -1: gone, ignored by ddc_get / ddc_set */
static const int kDdcPre[] = {0x01, 0x02, 0x04, 0x05, 0x06, 0x08, 0x0B};
static const char *const kDdcPreName[] = {"sRGB", "Native", "Warm (5000 K)", "Daylight (6500 K)", "Cool (7500 K)",
	"Cold (9300 K)", "Your own (User 1)"};

static id gTnPop[3];                               /* tn1: "TV on Wi-Fi" */
static int gTnRead;                                /* read the TV once when the card comes up */
static void ddcPaneRefresh(void);
static unsigned gDdcOnl;
static unsigned ddcOnline(void) {                  /* a sum of the online screens' ids: changes when one comes or goes */
	CGListFn list = (CGListFn)cgSym("CGGetOnlineDisplayList");
	unsigned ids[8], n = 0, h = 0;
	if (!list || list(8, ids, &n))                 /* sym-ok: tested here */
		return 0;
	for (unsigned i = 0; i < n && i < 8; i++)
		h = h * 31 + ids[i];
	return h * 31 + n;
}
/* ddc1n (P1): the ms left of the 6 s after a wake, also a wake this pane did not see (another pane was open) */
static int ddcLeft(void) {
	double now = CFAbsoluteTimeGetCurrent(), up = now - gWokeAt, left = up >= 0 && up < 6 ? 6 - up : 0;
	struct { long s; int us, pad; } wt = {0, 0, 0};
	size_t n = sizeof wt;
	if (sysctlbyname("kern.waketime", &wt, &n, 0, 0) == 0 && wt.s > 0) {
		up = now - ((double)wt.s + wt.us / 1e6 - 978307200.0);
		if (up >= 0 && 6 - up > left) left = 6 - up;
	}
	return (int)(left * 1000);
}
static void ddcPaneStart(void) {
	if (gDdcStarted || gPreview || !mon_pref_get_int("DDCOn", 0, 1, 1))
		return;
	ddc_set_nogamma(1);                            /* ddc1 v4: soft levels kept, gamma left to the menu app */
	ddc_set_softdim(mon_pref_get_int("DDCSoftDim", 0, 2, 1));
	ddc_pause(ddcLeft());                          /* ddc1h (F1): no bus traffic for 6 s after a wake; 0 also lifts wsNote's hold (ddc1j, V9-2) */
	if (ddc_start(0) == 0) {
		gDdcOnl = ddcOnline();
		gDdcStarted = gTnRead = 1;
		gDdcPGen = -1;
	}
}
static void ddcPaneClose(void) {
	if (gDdcStarted) {
		ddc_stop();
		gDdcStarted = 0;
		gDdcPGen = -1;
	}
}
static int ddcSeen(void) {                         /* a Monitors & TVs card is on screen now */
	for (int m = 0; m < 3; m++) {
		id b = gDdcInfo[m];
		if (b && m0(b, "window") && !((signed char (*)(id, SEL))objc_msgSend)(b, S("isHiddenOrHasHiddenAncestor")))
			return 1;
	}
	return 0;
}
static void ddcWatch(void) {                       /* refresh: start on the Displays page, stop once it is left */
	if (ddcSeen()) {
		ddcPaneStart();
		unsigned o = gDdcStarted ? ddcOnline() : gDdcOnl;
		if (o != gDdcOnl) {                        /* ddc1h (F1): a monitor plugged in or back after sleep */
			gDdcOnl = o;
			ddc_rescan(2000);
		}
		ddcPaneRefresh();
	} else
		ddcPaneClose();
}

static CGFloat ddcSlRow(id v, CGFloat x, CGFloat y, const char *name, int p, int m) {
	label(v, R(x - 2, y + 4, 90, 17), name, 12.0, 0, uiSecondaryColor(), 0);
	gDdcSl[m][p] = slider(v, R(x + 90, y + 1, COL_W - 90 - 42, 21), 0, 100, "ddcSlide:", p, 0);
	gDdcPct[m][p] = keep(label(v, R(x + COL_W - 40, y + 4, 40, 17), DASH, 11.0, 0, uiSecondaryColor(), 2));
	return y + 28;
}
/* y: the top of the card's title line; returns the card's bottom */
static CGFloat ddcCard(id v, CGFloat y) {
	int m = (int)(gU - gUIs);
	CGFloat w = COL_R + COL_W - COL_L, xl = COL_L, xr = COL_R;
	CGFloat yl = section(v, COL_L, y, "Monitors & TVs", MON_ICON_DISPLAY), yr = yl;
	static const char *const one[1] = {DASH};
	gDdcPick[m] = popupRow(v, xl, yl, "Screen", (const char **)one, 1, "ddcPick:", m);
	setStr(gDdcPick[m], "setToolTip:", "The monitor or TV these controls change.");
	yl += 30;
	yl = ddcSlRow(v, xl, yl, "Brightness", DDC_P_BRIGHT, m);
	setStr(gDdcSl[m][DDC_P_BRIGHT], "setToolTip:", "The screen\xE2\x80\x99s own brightness. If it can\xE2\x80\x99t be set from "
		"here, the picture is dimmed instead.");
	yl = ddcSlRow(v, xl, yl, "Contrast", DDC_P_CONTRAST, m);
	setStr(gDdcSl[m][DDC_P_CONTRAST], "setToolTip:", "The screen\xE2\x80\x99s own contrast. Greyed out when the screen "
		"doesn\xE2\x80\x99t offer it.");
	yl = ddcSlRow(v, xl, yl, "Volume", DDC_P_VOLUME, m);
	setStr(gDdcSl[m][DDC_P_VOLUME], "setToolTip:", "The screen\xE2\x80\x99s own speakers or headphone socket (HDMI and "
		"DisplayPort sound).");
	gDdcMute[m] = toggle(v, R(xl - 2, yl, COL_W + 1, 22), "Mute the screen\xE2\x80\x99s sound", "ddcMuteP:", m);
	uiToggleTip(gDdcMute[m], "Turns the screen\xE2\x80\x99s volume to zero; switching it off brings back the earlier volume.");
	yl += TG_STEP;
	gDdcSync[m] = toggle(v, R(xl - 2, yl, COL_W + 1, 22), "Follow the built-in brightness", "ddcSync:", m);
	uiToggleTip(gDdcSync[m], "The brightness keys and sliders change the monitors and TVs too.");
	yl += TG_STEP;
	gTnPop[m] = popupRow(v, xl, yl, "TV on Wi-Fi", (const char **)one, 1, "tnPick:", m);
	setStr(gTnPop[m], "setToolTip:", "For an LG or Google TV that ignores volume changes over the cable. Pick the TV this screen is.");
	yl += 30;
	if (DBG || mon_pref_get_int("DDCSoftDim", 0, 2, 1) != 1) {   /* tip1: a forced mode, Debug view; rev1: also where one was saved earlier */
		static const char *const soft[3] = {"Never", "When the screen can\xE2\x80\x99t", "Always"};
		gDdcSoft[m] = popupRow(v, xl, yl, "Dim in software", (const char **)soft, 3, "ddcSoftPick:", m);
		setStr(gDdcSoft[m], "setToolTip:", "For screens that can\xE2\x80\x99t be told their brightness: darkens the picture "
			"instead.");
		yl += 30;
	}
	gDdcOnSw[m] = toggle(v, R(xr - 2, yr, COL_W + 1, 22), "Control external screens", "ddcOnT:", m);
	uiToggleTip(gDdcOnSw[m], "Off: the laptop never talks to or dims a monitor or TV.");
	yr += TG_STEP;
	static const char *const none[1] = {DASH};
	gDdcIn[m] = popupRow(v, xr, yr, "Input", (const char **)none, 1, "ddcInPick:", m);
	setStr(gDdcIn[m], "setToolTip:", "The socket the screen shows. Pick another and you must switch back on the screen "
		"itself.");
	yr += 30;
	gDdcPre[m] = popupRow(v, xr, yr, "Picture", (const char **)kDdcPreName, 7, "ddcPrePick:", m);
	setStr(gDdcPre[m], "setToolTip:", "The screen\xE2\x80\x99s colour preset.");
	yr += 30;
	yr = ddcSlRow(v, xr, yr, "Sharpness", DDC_P_SHARP, m);
	setStr(gDdcSl[m][DDC_P_SHARP], "setToolTip:", "How crisp the screen draws edges. Greyed out when the screen "
		"doesn\xE2\x80\x99t offer it.");
	yr = ddcSlRow(v, xr, yr, "Red", DDC_P_RED, m);
	setStr(gDdcSl[m][DDC_P_RED], "setToolTip:", "Fine-tunes how much red the screen shows. Greyed out when the screen "
		"doesn\xE2\x80\x99t offer it.");
	yr = ddcSlRow(v, xr, yr, "Green", DDC_P_GREEN, m);
	setStr(gDdcSl[m][DDC_P_GREEN], "setToolTip:", "Fine-tunes how much green the screen shows. Greyed out when the screen "
		"doesn\xE2\x80\x99t offer it.");
	yr = ddcSlRow(v, xr, yr, "Blue", DDC_P_BLUE, m);
	setStr(gDdcSl[m][DDC_P_BLUE], "setToolTip:", "Fine-tunes how much blue the screen shows. Greyed out when the screen "
		"doesn\xE2\x80\x99t offer it.");
	CGFloat yb = (yl > yr ? yl : yr) + 2;
	gDdcInfo[m] = keep(wrapL(label(v, R(xl - 2, yb, w, 30), "", 11.0, 0, uiSecondaryColor(), 0)));
	gCardWide = w;
	endCard(v, yb + 32);
	gCardWide = 0;
	gDdcPickN[m] = -1;
	gDdcPGen = -1;
	ddcPaneRefresh();
	return yb + 32;
}
static void ddcEnable(id o, int on) { if (o) mBool(o, "setEnabled:", on && !gPreview); }   /* sel-ok: NSSlider / NSPopUpButton / toggle(): NSControl setEnabled: 10.0 */
static int ddcSoftKey(const DdcScreen *s, char *k, size_t n) {
	return snprintf(k, n, "DDCSoftPct.%u.%u.%u", (unsigned)s->vendor, (unsigned)s->model, (unsigned)s->serial);
}
/* ddc1e (review D1, core v6): the worker's own soft rule (s.soft || useSoft, under its lock), true before the first
   gamma write too */
static int ddcIsSoft(int i) { return ddc_is_soft(i); }
static int ddcSoftLevel(const DdcScreen *s) {     /* what the menu app dims this screen to */
	char k[64];
	ddcSoftKey(s, k, sizeof k);
	return mon_pref_get_int(k, 0, 100, 100);
}
static int ddcAppAlive(void) {                     /* the menu app's heartbeat, as permRefresh reads it */
	int beat = mon_pref_get_int("PermApp", 0, 0x7FFFFFFF, 0);
	return beat && (int)(CFAbsoluteTimeGetCurrent() / 10) - beat <= 2;
}
/* tv1: the menu app can turn down the sound this laptop sends to that screen (it takes no volume command itself) */
static int ddcTv(const DdcScreen *s) {
	return (uint32_t)mon_pref_get_int("DDCTvNow", -0x7FFFFFFF, 0x7FFFFFFF, 0) == s->id && ddcAppAlive();
}
static int ddcTvLevel(const DdcScreen *s, int set) {   /* set < 0: only read */
	char k[64];
	snprintf(k, sizeof k, "DDCTvVol.%u.%u.%u", (unsigned)s->vendor, (unsigned)s->model, (unsigned)s->serial);
	if (set < 0) return mon_pref_get_int(k, 0, 100, 100);
	mon_pref_set_int(k, set);
	notify_post("org.xpssmc.monitor.ddc");
	return set;
}
/* tn1: a TV paired over Wi-Fi. The menu app does all of it (app/tv_net.inc); the pane writes a wish and shows the state */
#include "tv_pref.h"
static struct { int kind, st, vol, mute, n; char id[2][72], name[64], list[8][2][72]; } gTnP;
static int gTnAsked, gTnCode[3][12], gTnCodeN[3];   /* gTnAsked: a search was started from here */
static unsigned gTnSum;
static void tnAsk(const DdcScreen *s, const char *verb, const char *arg) {
	static int n;
	char k[48], b[200];
	twKey("", s, k, sizeof k);
	snprintf(b, sizeof b, "%.0f\t%d\t%s\t%s\t%s", CFAbsoluteTimeGetCurrent(), ++n, k + 1, verb, arg);
	twSet("Ask", b);
	notify_post("org.xpssmc.monitor.ddc");
}
static int tnNum(char **p) { char *s = twField(p); int v = 0, neg = *s == '-'; for (s += neg; *s >= '0' && *s <= '9' && v < 10000; s++) v = v * 10 + (*s - '0'); return neg ? -v : v; }
static unsigned tnSum(unsigned h, const char *s) { while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h * 31; }
static void tnTake(const DdcScreen *s) {           /* 0: no screen */
	char k[64], b[1500], *p = b;
	unsigned h = s ? s->id : 0;
	memset(&gTnP, 0, sizeof gTnP);
	gTnP.vol = gTnP.mute = -1;
	if (s) {
		twSync();
		twKey("Tv", s, k, sizeof k);
		twGet(k, b, sizeof b);
		h = tnSum(h, b);
		gTnP.kind = tnNum(&p);
		snprintf(gTnP.id[0], sizeof gTnP.id[0], "%s", twField(&p));
		snprintf(gTnP.id[1], sizeof gTnP.id[1], "%s", twField(&p));
		twField(&p);
		snprintf(gTnP.name, sizeof gTnP.name, "%s", twField(&p));
		twKey("Now", s, k, sizeof k);
		if (twGet(k, p = b, sizeof b)) { h = tnSum(h, b); gTnP.st = tnNum(&p); gTnP.vol = tnNum(&p); gTnP.mute = tnNum(&p); }
		if (gTnAsked) {
			twGet("List", p = b, sizeof b);
			h = tnSum(h, b) + 1;
			while (*p && gTnP.n < 8) {             /* kind, id, name */
				char *e = strchr(p, '\n');
				if (e) *e = 0;
				twField(&p);
				snprintf(gTnP.list[gTnP.n][0], 72, "%s", twField(&p));
				snprintf(gTnP.list[gTnP.n++][1], 72, "%s", twField(&p));
				p = e ? e + 1 : p;
			}
		}
	}
	if (h != gTnSum) { gTnSum = h; gDdcPGen = -1; }
}
/* the pop-up's items; addItemWithTitle: drops an earlier item of the same title, so no two may be alike */
static char gTnTitle[12][80];
static void tnItem(int m, const char *t, int code) {
	int n = gTnCodeN[m];
	if (n >= 12) return;
	snprintf(gTnTitle[n], sizeof gTnTitle[n], "%s", t);
	for (int i = 0; i < n; i++) if (!strcmp(gTnTitle[i], t)) snprintf(gTnTitle[n], sizeof gTnTitle[n], "%.70s (%d)", t, n);
	setStr(gTnPop[m], "addItemWithTitle:", gTnTitle[n]);
	gTnCode[m][gTnCodeN[m]++] = code;
}
static void tnFill(int m, int have, int on) {
	m0(gTnPop[m], "removeAllItems");
	gTnCodeN[m] = 0;
	tnItem(m, gTnP.kind ? gTnP.name[0] ? gTnP.name : "TV" : have ? "Not connected" : DASH, -1);
	for (int i = 0; i < gTnP.n; i++) {
		const char *id = gTnP.list[i][0];
		if (gTnP.kind && gTnP.st != TN_REPAIR && gTnP.st != TN_REFUSED && (!strcmp(id, gTnP.id[0]) || !strcmp(id, gTnP.id[1]))) continue;
		tnItem(m, gTnP.list[i][1][0] ? gTnP.list[i][1] : "TV", i);
	}
	tnItem(m, "Find TVs\xE2\x80\xA6", 100);
	if (gTnP.kind || gTnP.st == TN_PROMPT) tnItem(m, gTnP.kind ? "Disconnect" : "Cancel", 101);
	mLong(gTnPop[m], "selectItemAtIndex:", 0);
	ddcEnable(gTnPop[m], have && on);
}
static const char *tnSays(void) {                  /* for the line under the card; 0 nothing to say */
	switch (gTnP.st) {
	case TN_LOOKING: return "Looking for the TV on your network\xE2\x80\xA6";
	case TN_PROMPT: return "Look at the TV: it asks if this laptop may connect. Choose Allow with its remote.";
	case TN_NOANSWER: return "The TV doesn\xE2\x80\x99t answer. Switch it on and check that it\xE2\x80\x99s on the same network as this laptop.";
	case TN_REFUSED: return "The TV didn\xE2\x80\x99t allow this laptop. Pick it again and choose Allow on the TV.";
	case TN_REPAIR: return "The TV no longer allows this laptop. Choose Find TVs\xE2\x80\xA6 and pick it again.";
	case TN_FIXED: return "This TV doesn\xE2\x80\x99t let its volume be changed over Wi-Fi.";
	case TN_BLOCKED: return "macOS may be keeping XPSSMC off your network. Turn it on in System Settings > Privacy & Security > Local Network.";
	case TN_NONE: return "No TV found. Switch the TV on, put it on the same network as this laptop, then look again.";
	}
	if (gTnP.kind) return "Volume and Mute go to the TV over Wi-Fi.";
	return gTnP.n ? "Found. Now pick your TV next to \xE2\x80\x9CTV on Wi-Fi\xE2\x80\x9D." : 0;
}
static void tnPickP(id self, SEL _cmd, id sender) {
	int m = (int)mGetLong(sender, "tag");
	long k = mGetLong(sender, "indexOfSelectedItem");
	DdcScreen s;
	if (m < 0 || m > 2 || k < 0 || k >= gTnCodeN[m] || ddc_get(ddcPSel(), &s) != 0) return;
	int c = gTnCode[m][k];
	if (c == 100) { gTnAsked = 1; tnAsk(&s, "f", ""); }
	else if (c == 101) tnAsk(&s, "x", "");
	else if (c >= 0 && c < gTnP.n) tnAsk(&s, "p", gTnP.list[c][0]);
	mLong(sender, "selectItemAtIndex:", 0);
	gDdcPGen = -1;
}
static void ddcPaneRefresh(void) {
	static int softSeen = -1, aliveSeen = 1, tvSeen = -1;
	int n = gDdcStarted ? ddc_count() : 0, cur = n > 0 ? ddcPSel() : -1, soft = -1;
	DdcScreen c;
	if (cur >= 0 && ddcIsSoft(cur) && ddc_get(cur, &c) == 0) soft = ddcSoftLevel(&c);
	int tvl = cur >= 0 && ddc_get(cur, &c) == 0 && ddcTv(&c) ? ddcTvLevel(&c, -1) : -1;
	int inet = cur >= 0 && ddc_get(cur, &c) == 0 && ddcAppAlive(), net = 0;   /* tn1 */
	tnTake(inet ? &c : 0);
	if (inet && gTnP.kind) {
		net = 1;
		tvl = gTnP.vol >= 0 ? gTnP.vol : 0;
		if (gTnRead) tnAsk(&c, "r", "");
	}
	if (inet) gTnRead = 0;
	if (tvl != tvSeen) { tvSeen = tvl; gDdcPGen = -1; }
	int alive = soft < 0 || ddcAppAlive(), on = mon_pref_get_int("DDCOn", 0, 1, 1);
	if (soft != softSeen || alive != aliveSeen) { softSeen = soft; aliveSeen = alive; gDdcPGen = -1; }   /* ddc1o (V11B-2): the menu app or the keys changed it */
	if (CFAbsoluteTimeGetCurrent() < gDdcPHold || ddc_generation() == gDdcPGen) return;   /* dragging / nothing new */
	gDdcPGen = ddc_generation();
	DdcScreen s;
	int at = ddcPSel(), sig = n;
	gDdcSel = at >= 0 ? at : 0;
	int have = n > 0 && ddc_get(gDdcSel, &s) == 0;
	if (gDdcStarted) gDdcSelId = have ? s.id : 0;   /* ddc1n (P5): stopped, the choice is kept */
	for (int i = 0; i < n; i++) {
		DdcScreen t;
		if (ddc_get(i, &t) == 0)
			sig = (int)((unsigned)sig * 31u + (unsigned)t.id) & 0x7FFFFFFF;   /* another set of screens: the list is made again */
	}
	for (int m = 0; m < 3; m++) {
		if (!gDdcIn[m]) continue;
		if (gDdcPickN[m] != sig) {                   /* the screen list */
			m0(gDdcPick[m], "removeAllItems");
			for (int i = 0; i < n; i++) {
				DdcScreen t;
				if (ddc_get(i, &t) == 0) setStr(gDdcPick[m], "addItemWithTitle:", t.name);
			}
			if (!n) setStr(gDdcPick[m], "addItemWithTitle:", DASH);
			gDdcPickN[m] = sig;
		}
		if (n) mLong(gDdcPick[m], "selectItemAtIndex:", gDdcSel);
		ddcEnable(gDdcPick[m], n > 1);
		for (int p = 0; p < DDC_P_N; p++) {
			id sl = gDdcSl[m][p];
			if (!sl) continue;
			const DdcVal *dv = have ? &s.v[kDdcPSlot[p]] : 0;
			int ok = have && s.via != DDC_VIA_NONE && dv->listed != 0 && (dv->known || !s.answers);
			if (p == DDC_P_BRIGHT) ok = have;      /* software dimming covers it */
			if (p >= DDC_P_SHARP && have && dv->listed != 1) ok = 0;
			int pct = -1;
			if (ok) {
				if (p == DDC_P_BRIGHT && ddcIsSoft(gDdcSel))
					pct = ddcSoftLevel(&s);
				else {
					int max = dv->max > 0 ? dv->max : 100, c = dv->cur < 0 ? max / 2 : dv->cur;
					pct = (c * 100 + max / 2) / max;
				}
				mDouble(sl, "setDoubleValue:", pct);
			}
			if (p == DDC_P_VOLUME) {
				if (tvl >= 0) mDouble(sl, "setDoubleValue:", pct = tvl);
				ok = tvl >= 0 || (ok && dv->known);
				if (!ok || (net && gTnP.vol < 0)) pct = -1;
			} else if (p == DDC_P_CONTRAST && ok && !dv->known) { ok = 0; pct = -1; }
			ddcEnable(sl, ok);
			char b[16];
			snprintf(b, sizeof b, "%d %%", pct);
			setStr(gDdcPct[m][p], "setStringValue:", pct >= 0 ? b : DASH);
		}
		int vol = have && (tvl >= 0 || (s.via != DDC_VIA_NONE && s.v[DDC_VOLUME].listed != 0 && s.v[DDC_VOLUME].known));
		ddcEnable(gDdcMute[m], vol);
		mLong(gDdcMute[m], "setState:", have && (net ? gTnP.mute == 1 : tvl >= 0 ? tvl == 0 : s.v[DDC_VOLUME].cur == 0));   /* sel-ok: toggle(): NSSwitch (10.15) or NSButton, setState: on both */
		tnFill(m, have && inet, on);
		m0(gDdcIn[m], "removeAllItems");
		gDdcInN[m] = 0;
		if (have)
			for (int k = 0; k < s.ninputs && k < 16; k++) {
				char nb[32];
				setStr(gDdcIn[m], "addItemWithTitle:", ddc_input_name(s.inputs[k], nb, sizeof nb));
				gDdcInCodes[m][gDdcInN[m]++] = s.inputs[k];
				if ((s.v[DDC_INPUT].cur & 0xFF) == s.inputs[k]) mLong(gDdcIn[m], "selectItemAtIndex:", k);
			}
		if (!gDdcInN[m]) setStr(gDdcIn[m], "addItemWithTitle:", have && s.via != DDC_VIA_NONE && s.busy ? "Reading\xE2\x80\xA6" : DASH);
		ddcEnable(gDdcIn[m], gDdcInN[m] > 0);
		int pv = have ? s.v[DDC_PRESET].cur : -1, k = -1;
		for (int i = 0; i < 7; i++) if (kDdcPre[i] == pv) k = i;
		if (k >= 0) mLong(gDdcPre[m], "selectItemAtIndex:", k);
		ddcEnable(gDdcPre[m], have && s.via != DDC_VIA_NONE && s.v[DDC_PRESET].listed == 1);
		mLong(gDdcSync[m], "setState:", mon_pref_get_int("DDCSync", 0, 1, 1));   /* sel-ok: toggle() control, setState: 10.0 / NSSwitch 10.15 */
		ddcEnable(gDdcSync[m], on);
		mLong(gDdcOnSw[m], "setState:", on);     /* sel-ok: toggle() control, setState: 10.0 / NSSwitch 10.15 */
		ddcEnable(gDdcOnSw[m], 1);
		mLong(gDdcSoft[m], "selectItemAtIndex:", mon_pref_get_int("DDCSoftDim", 0, 2, 1));
		ddcEnable(gDdcSoft[m], on);
		char info[200];
		if (gPreview)
			snprintf(info, sizeof info, "Preview: a monitor or TV\xE2\x80\x99s controls show here.");
		else if (!on)
			snprintf(info, sizeof info, "Off: use the screen\xE2\x80\x99s own buttons for its brightness, volume and input.");
		else if (have && !alive)                   /* ddc1p (P4): the menu app does the dimming */
			snprintf(info, sizeof info, "This screen\xE2\x80\x99s brightness needs the XPSSMC menu bar app, which isn\xE2\x80\x99t "
				"running. Open XPSSMC to use the slider.");
		else if (!have)
			snprintf(info, sizeof info, "Plug in a monitor or TV (HDMI or USB-C) to set its brightness, contrast, volume and "
				"input here.");
		else if (inet && tnSays())                 /* tn1 */
			snprintf(info, sizeof info, "%s", tnSays());
		else if (m != 2)                           /* lay2: Debug's copy (m == 2) says how the screen is reached */
			snprintf(info, sizeof info, "%s", s.via != DDC_VIA_NONE && !s.answers && !s.busy ?
				"This screen doesn\xE2\x80\x99t report its settings, so the sliders may not match it." : "");
		else
			snprintf(info, sizeof info, "%s%s%s", ddc_via_name(ddcIsSoft(gDdcSel) ? DDC_VIA_NONE : s.via),
				s.via != DDC_VIA_NONE && !s.answers ? (s.busy ? " \xC2\xB7 asking the screen\xE2\x80\xA6" :
					" \xC2\xB7 the screen doesn\xE2\x80\x99t answer: settings are sent, not read back") : "",
				s.caps[0] ? " \xC2\xB7 the screen lists its controls" : "");
		setStr(gDdcInfo[m], "setStringValue:", info);
		/* tip1: by copy (m), not by the view on screen: the raw list is for Debug's line only and never stays on another */
		setStr(gDdcInfo[m], "setToolTip:", m == 2 ? (have && s.caps[0] ? s.caps :
			"Says how this screen is controlled, or what to do when it can\xE2\x80\x99t be.") :
			info[0] ? "Says when this screen can\xE2\x80\x99t be fully controlled from here, and what to do." : "");
	}
}
static void ddcSoftPref(const DdcScreen *s, int pct) {   /* the menu app does the dimming, and keeps it after the pane closes */
	char k[64];
	ddcSoftKey(s, k, sizeof k);
	mon_pref_set_int(k, pct);
	notify_post("org.xpssmc.monitor.ddc");
}
static void ddcSl(id self, SEL _cmd, id sender) {
	int p = (int)mGetLong(sender, "tag"), pct = (int)(mGetDouble(sender, "doubleValue") + 0.5);
	DdcScreen s;
	gDdcPHold = CFAbsoluteTimeGetCurrent() + 1.5;
	if (p < 0 || p >= DDC_P_N || ddc_get(ddcPSel(), &s) != 0) return;
	int slot = kDdcPSlot[p], max = s.v[slot].max > 0 ? s.v[slot].max : 100;
	char a[16];
	snprintf(a, sizeof a, "%d", pct);
	if (slot == DDC_VOLUME && gTnP.kind) tnAsk(&s, "v", a);
	else if (slot == DDC_VOLUME && ddcTv(&s)) ddcTvLevel(&s, pct);
	else ddc_set(ddcPSel(), slot, (pct * max + 50) / 100);
	if (slot == DDC_BRIGHT && ddcIsSoft(ddcPSel()))
		ddcSoftPref(&s, pct);
	char b[16];
	snprintf(b, sizeof b, "%d %%", pct);
	for (int m = 0; m < 3; m++) setStr(gDdcPct[m][p], "setStringValue:", b);
}
static void ddcPick(id self, SEL _cmd, id sender) {
	long k = mGetLong(sender, "indexOfSelectedItem");
	DdcScreen t;
	if (k >= 0 && ddc_get((int)k, &t) == 0) { gDdcSelId = t.id; gDdcPGen = -1; gDdcPHold = 0; ddcPaneRefresh(); }
}
/* mute1: the volume to 0 and back (MonitorControl's way): a TV may take VCP 0x8D and ignore it. The volume to go back to
   is a pref, by screen, so the menu app and the pane can undo each other's mute; 25 when there is none */
static void ddcMuteSet(int i, const DdcScreen *s, int on) {
	char k[64];
	int vol = s->v[DDC_VOLUME].cur;
	snprintf(k, sizeof k, "DDCMuteVol.%u.%u.%u", (unsigned)s->vendor, (unsigned)s->model, (unsigned)s->serial);
	if (on) {
		if (vol > 0) mon_pref_set_int(k, vol);
		ddc_set(i, DDC_VOLUME, 0);
		return;
	}
	if (s->v[DDC_MUTE].cur == 1) ddc_set(i, DDC_MUTE, 2);   /* muted by its own command */
	if (vol <= 0) ddc_set(i, DDC_VOLUME, mon_pref_get_int(k, 1, 65535, 25));
}
static void ddcMuteP(id self, SEL _cmd, id sender) {
	DdcScreen s;
	int on = mGetLong(sender, "state") != 0;   /* sel-ok: NSSwitch (10.15) or NSButton check box (10.0) */
	if (ddc_get(ddcPSel(), &s) != 0) return;
	if (gTnP.kind) { tnAsk(&s, "m", on ? "1" : "0"); gDdcPHold = CFAbsoluteTimeGetCurrent() + 1.5; }
	else if (ddcTv(&s)) {
		char k[64];
		int p = ddcTvLevel(&s, -1);
		snprintf(k, sizeof k, "DDCMuteVol.%u.%u.%u", (unsigned)s.vendor, (unsigned)s.model, (unsigned)s.serial);
		if (on && p) mon_pref_set_int(k, p);
		if (on || !p) ddcTvLevel(&s, on ? 0 : mon_pref_get_int(k, 1, 100, 100));
	} else
		ddcMuteSet(ddcPSel(), &s, on);
	gDdcPGen = -1;
}
static void ddcInP(id self, SEL _cmd, id sender) {
	int m = (int)mGetLong(sender, "tag");
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (m < 0 || m > 2 || k < 0 || k >= gDdcInN[m]) return;
	ddc_set(ddcPSel(), DDC_INPUT, gDdcInCodes[m][k]);
	note("Input switched. If the picture went, switch back with the screen\xE2\x80\x99s own buttons.");
}
static void ddcPreP(id self, SEL _cmd, id sender) {
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (k >= 0 && k < 7) ddc_set(ddcPSel(), DDC_PRESET, kDdcPre[k]);
}
static void ddcOnT(id self, SEL _cmd, id sender) {  /* ddc1p (P2): the menu app starts or stops its own worker on the note */
	int on = mGetLong(sender, "state") != 0;       /* sel-ok: toggle(): NSSwitch (10.15) or NSButton (10.0) */
	mon_pref_set_int("DDCOn", on);
	if (on)
		ddcPaneStart();
	else {
		ddc_pause(-1);                             /* drop what is queued */
		ddcPaneClose();
	}
	notify_post("org.xpssmc.monitor.ddc");
	gDdcPGen = -1;
	ddcPaneRefresh();
}
static void ddcSync(id self, SEL _cmd, id sender) {
	mon_pref_set_int("DDCSync", mGetLong(sender, "state") != 0);   /* sel-ok: toggle(): NSSwitch (10.15) or NSButton (10.0) */
	notify_post("org.xpssmc.monitor.ddc");
	gDdcPGen = -1;
}
static void ddcSoft(id self, SEL _cmd, id sender) {
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (k < 0 || k > 2) return;
	mon_pref_set_int("DDCSoftDim", (int)k);
	ddc_set_softdim((int)k);
	notify_post("org.xpssmc.monitor.ddc");
	gDdcPGen = -1;
}
/* the pane's Brightness sliders (Power & Cooling and Displays): the monitors and TVs follow at once while the card's
   worker runs; otherwise the menu app's own follow does it */
static void ddcPaneFollow(int pct) {
	if (!gDdcStarted || !mon_pref_get_int("DDCSync", 0, 1, 1))
		return;
	int n = ddc_count();
	for (int i = 0; i < n; i++) {
		DdcScreen s;
		if (ddc_get(i, &s) != 0) continue;
		int max = s.v[DDC_BRIGHT].max > 0 ? s.v[DDC_BRIGHT].max : 100;
		ddc_set(i, DDC_BRIGHT, (pct * max + 50) / 100);
		if (ddcIsSoft(i)) {
			char k[64];
			ddcSoftKey(&s, k, sizeof k);
			mon_pref_set_int(k, pct);
		}
	}
	notify_post("org.xpssmc.monitor.ddc");
}
