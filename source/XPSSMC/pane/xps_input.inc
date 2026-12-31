/* xps_input.inc (pv4, 16 Dec 2026; owner
   
   
   ).
   Tabs: Overview, Power & Cooling, Sound, Input (Keyboard / Trackpad), Ports (Thunderbolt / SD Card), System
   (This Laptop / BIOS). The page switch sits 10 pt under the tab bar with 14 pt of air below it (it touched the tab
   bar), each page remembers itself (PaneInputPage, PanePortsPage, PaneSystemPage), and a page taller than its room
   scrolls (only then: the scroller hides itself). Included by XPSSMCPane.c just before buildMode(). */
#define SUB_N 4                                    /* 0 Input, 1 Ports, 2 System, 3 Input > Trackpad's own pages (pv9) */
#define SUB_Y 10                                   /* the page switch's top */
#define SUB_TOP 42                                 /* the pages' top */
#define SUB_MAX 5                                  /* pv8: up to four pages; pv10: five (Devices + Camera) */
static struct { id seg, page[SUB_MAX]; int n; void (*bld[SUB_MAX])(id); int scr[SUB_MAX], built[SUB_MAX]; } gSub[3][SUB_N];
static void subPage(id pg, void (*b)(id), int scroll);
/* pv26 (17 Dec log: two pane-open crashes on 26, SIGSEGV in SwiftUICore under NSSlider initWithFrame: /
   setNumberOfTickMarks: from tpPageBuild while loadMainView ran with no window): a sub-page is built only when it is
   first shown, and the saved page only once the pane is in a window (subPending, from refresh). */
static void subBuild(int m, int g, int i) {
	if (i < 0 || i >= gSub[m][g].n || gSub[m][g].built[i] || !gSub[m][g].page[i] || !gSub[m][g].bld[i])
		return;
	gSub[m][g].built[i] = 1;
	PaneUI *k = gU;
	int live = gLiveBuild;
	gLiveBuild = !((g == 0 && i == 1) || (g == 1 && i == 3) || g == 3);   /* Trackpad and Displays follow a preview */
	gU = &gUIs[m];
	subPage(gSub[m][g].page[i], gSub[m][g].bld[i], gSub[m][g].scr[i]);
	gU = k;
	gLiveBuild = live;
	toolTitles();                                  /* ddc1h (review F4): Mount / Unmount EFI on a page made just now */
}
static void subPending(void) {                     /* the selected pages of a pane that is now on screen */
	for (int m = 0; m < 3; m++)
		for (int g = 0; g < SUB_N; g++) {
			if (!gSub[m][g].seg || !m0(gSub[m][g].seg, "window"))
				continue;
			subBuild(m, g, (int)mGetLong(gSub[m][g].seg, "selectedSegment"));
		}
}
static const char *const kSubPref[SUB_N] = {"PaneInputPage", "PanePortsPage", "PaneSystemPage", "PaneTrackpadPage"};

static void subShow(int g, int p) {
	for (int m = 0; m < 3; m++) {
		if (!gSub[m][g].seg || p >= gSub[m][g].n)
			continue;                              /* pv19: Graphics is a Debug-only page */
		mLong(gSub[m][g].seg, "setSelectedSegment:", p);
		subBuild(m, g, p);
		for (int i = 0; i < gSub[m][g].n; i++)
			mBool(gSub[m][g].page[i], "setHidden:", p != i);
	}
}
static void subSeg(id self, SEL _cmd, id sender) {
	int p = (int)mGetLong(sender, "selectedSegment");
	p = p < 0 || p >= SUB_MAX ? 0 : p;
	for (int m = 0; m < 3; m++)
		for (int g = 0; g < SUB_N; g++)
			if (gSub[m][g].seg == sender) {
				mon_pref_set_int(kSubPref[g], p);
				subShow(g, p);
				camPrevWatch();                    /* ddc1z: the camera goes off with its page */
				noteIdle();                        /* pv4: a status line belongs to the page it came from */
				return;
			}
}
/* builds b into a page; scroll: into a document view that scrolls only when it is taller than the page */
static void subPage(id pg, void (*b)(id), int scroll) {
	if (!scroll) {
		b(pg);
		return;
	}
	NSRect vb = ((NSRect (*)(id, SEL))objc_msgSend_stret)(pg, S("bounds"));
	id sv = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", vb);
	mBool(sv, "setHasVerticalScroller:", 1);
	mBool(sv, "setHasHorizontalScroller:", 0);
	mBool(sv, "setAutohidesScrollers:", 1);
	mBool(sv, "setDrawsBackground:", 0);
	mLong(sv, "setBorderType:", 0);
	mLong(sv, "setAutoresizingMask:", 2 | 16);
	if (responds(sv, "setAutomaticallyAdjustsContentInsets:"))   /* as pv2: no title-bar inset on 11+ */
		mBool(sv, "setAutomaticallyAdjustsContentInsets:", 0);
	id doc = flipView(R(0, 0, vb.size.width, 3000));
	mLong(doc, "setAutoresizingMask:", 2);
	m1(sv, "setDocumentView:", doc);
	m0(doc, "release");
	b(doc);
	CGFloat bottom = 0;
	id subs = m0(doc, "subviews");
	long ns = mGetLong(subs, "count");
	for (long i = 0; i < ns; i++) {
		NSRect f = ui_rect(mIdx(subs, "objectAtIndex:", i), "frame");
		if (f.origin.y + f.size.height > bottom)
			bottom = f.origin.y + f.size.height;
	}
	NSSize ds = {vb.size.width, bottom + 8 > vb.size.height ? bottom + 8 : vb.size.height};
	((void (*)(id, SEL, NSSize))objc_msgSend)(doc, S("setFrameSize:"), ds);
	m1(pg, "addSubview:", sv);
	m0(sv, "release");
	NSPoint top = {0, 0};
	((void (*)(id, SEL, NSPoint))objc_msgSend)(m0(sv, "contentView"), S("scrollToPoint:"), top);
	m1(sv, "reflectScrolledClipView:", m0(sv, "contentView"));
}
static void subTabsN(id v, int g, int n, const char *const *lab, void (*const *bld)(id), const int *scr, const char *tipText) {
	id seg = mRect(m0(C("NSSegmentedControl"), "alloc"), "initWithFrame:", R(0, SUB_Y, 300, 24));
	mLong(seg, "setSegmentCount:", n);
	for (long i = 0; i < n; i++) {
		CFStringRef t = CFStringCreateWithCString(0, lab[i], kCFStringEncodingUTF8);
		((void (*)(id, SEL, id, long))objc_msgSend)(seg, S("setLabel:forSegment:"), (id)t, i);
		((void (*)(id, SEL, CGFloat, long))objc_msgSend)(seg, S("setWidth:forSegment:"), n > 2 ? 100.0 : 110.0, i);   /* even, roomy segments */
		if (t) CFRelease(t);
	}
	m1(seg, "setFont:", uiFont(UI_SMALL));
	m1(seg, "setTarget:", gSelf);
	mSel(seg, "setAction:", S("subSeg:"));
	m0(seg, "sizeToFit");
	NSRect r = ui_rect(seg, "frame");
	r.origin.x = (CGFloat)(int)((CONT_W - r.size.width) / 2);
	r.origin.y = SUB_Y;
	ui_setFrame(seg, r);
	setStr(seg, "setToolTip:", tipText);
	m1(v, "addSubview:", seg);
	int m = (int)(gU - gUIs);
	gSub[m][g].seg = keep(seg);
	gSub[m][g].n = n;
	m0(seg, "release");
	NSRect vb0 = ((NSRect (*)(id, SEL))objc_msgSend_stret)(v, S("bounds"));
	CGFloat ph = vb0.size.height > SUB_TOP + 60 && vb0.size.height < CONT_H ? vb0.size.height : CONT_H;   /* pv9: a page inside a page */
	for (int i = 0; i < n; i++) {
		id pg = flipView(R(0, SUB_TOP, CONT_W, ph - SUB_TOP));
		mLong(pg, "setAutoresizingMask:", 2 | 16);
		m1(v, "addSubview:", pg);
		gSub[m][g].page[i] = keep(pg);
		gSub[m][g].bld[i] = bld[i];
		gSub[m][g].scr[i] = scr[i];
		gSub[m][g].built[i] = 0;
		m0(pg, "release");
	}
	int p = mon_pref_get_int(kSubPref[g], 0, n - 1, 0);
	mLong(seg, "setSelectedSegment:", p);
	if (m0(v, "window"))                           /* pv26: built now only on screen; else subPending */
		subBuild(m, g, p);
	for (int i = 0; i < n; i++)
		mBool(gSub[m][g].page[i], "setHidden:", p != i);
}
static void subTabs(id v, int g, const char *la, const char *lb, void (*ba)(id), int sa, void (*bb)(id), int sb,
	const char *tipText) {
	const char *lab[2] = {la, lb};
	void (*bld[2])(id) = {ba, bb};
	int scr[2] = {sa, sb};
	subTabsN(v, g, 2, lab, bld, scr, tipText);
}

/* ---- Input > Keyboard: the keyboard light, its BIOS keys and the on-screen keys; the rest under Advanced… ---- */
static id gKbAdv, gTpAdv, gTpV[4];
static void advClose(id self, SEL _cmd, id sender) {
	id w = gMain ? m0(gMain, "window") : 0;
	id s = mGetLong(sender, "tag") ? gTpAdv : gKbAdv;
	if (w && s) {
		m1(w, "endSheet:", s);
		m1(s, "orderOut:", (id)0);
	}
}
static id advSheet(id v, CGFloat W, CGFloat H, const char *title) {
	label(v, R(20, 16, W - 40, 18), title, 13.0, 1, grey(0.0), 0);
	id s = keep(((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSPanel"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, W, H), 1UL, 2UL, 1));
	m0(s, "release");                              /* keep() holds it */
	mBool(s, "setReleasedWhenClosed:", 0);
	setStr(s, "setTitle:", title);
	m1(s, "setContentView:", v);
	m0(v, "release");
	return s;
}
static void advShow(id s) {
	id w = gMain ? m0(gMain, "window") : 0;
	if (w && s)
		((void (*)(id, SEL, id, id))objc_msgSend)(w, S("beginSheet:completionHandler:"), s, (id)0);   /* 10.9+, the pane is 10.15+ */
}
static void kbAdv(id self, SEL _cmd, id sender) {
	if (!gKbAdv) {
		const CGFloat W = 460, H = 270;
		id v = flipView(R(0, 0, W, H));
		id t = keep(wrapped(v, R(20, 44, W - 40, 110), DASH));
		tip(t, "The Fn key never reaches macOS. For Emoji & Symbols press Control-Command-Space.");
		for (int m = 0; m < 3; m++)
			gUIs[m].keyTxt = t;                    /* refresh() fills it for whichever view is shown */
		setStr(button(v, R(20, 166, 140, 26), "Read Again", "biosReread:", 0), "setToolTip:",
			"Reads the keyboard settings from the BIOS again. Changes nothing.");
		setStr(button(v, R(170, 166, 140, 26), "Log Keys 30 s", "keyLogPick:", 0), "setToolTip:",
			"Logs every key press for 30 seconds, to find faults. Don\xE2\x80\x99t type a password meanwhile.");
		id d = button(v, R(W - 116, H - 44, 96, 28), "Done", "advClose:", 0);
		setStr(d, "setKeyEquivalent:", "\r");
		setStr(d, "setToolTip:", "Closes this sheet. Return or Esc does the same.");
		escTwin(v, d);                             /* ddc1c: Escape = Done */
		gKbAdv = advSheet(v, W, H, "Keyboard: Advanced");
	}
	refresh(gSelf, 0, 0);
	advShow(gKbAdv);
}
/* ---- ddc1h: Test Hibernation… (Power & Cooling and the Simple view). Job 7 asks the script "check" while the sheet is
   open; "Hibernate Now" runs it as root (job 8). The script's own sentences are shown as they are. ---- */
static id gHt, gHtMsg, gHtRes, gHtGo, gHtNo;
static char gHtSay[600], gHtOut[600], gHtRunOut[600];   /* jobs 7 and 8 can overlap: a buffer each */
static int gHtRc = -1, gHtChk, gHtRoot;
static double gHtAt;
static CGFloat htButton(id v, CGFloat x, CGFloat y) {
	setStr(button(v, R(x - 4, y, 170, 24), "Test Hibernation\xE2\x80\xA6", "hibSheet:", 0), "setToolTip:",
		"Runs one hibernation on battery. Save your work first.");
	return y + 28;
}
static void htCheck(void) {                        /* bgWork job 7 */
	char l[400];
	int rc = -1;
	gHtOut[0] = 0;
	FILE *f = popen("[ -f " HT_SH " ] || { echo 'Run Install XPS EFI first.'; echo 'rc 1'; exit; }; /bin/bash " HT_SH
		" check 2>/dev/null; echo \"rc $?\"", "r");
	while (f && fgets(l, sizeof(l), f)) {
		if (sscanf(l, "rc %d", &rc) == 1)
			break;
		snprintf(gHtOut, sizeof(gHtOut), "%s", l);
	}
	if (f) pclose(f);
	gHtChk = rc;
}
static char gXsCmd[900];                           /* ddc1u: built on the main thread before job 8 starts */
static void htRun(void) {                          /* bgWork job 8: the password, then the script's answer */
	if (gHtVerb == 3) {
		gHtRoot = efiRoot(gXsCmd, gHtRunOut, sizeof(gHtRunOut));
		return;
	}
	gHtRoot = efiRoot(gHtVerb == 1 ? ROOT_ONLY(HT_SH) "/bin/bash " HT_SH " on 2>/dev/null; echo \"rc $?\"" :
		gHtVerb == 2 ? ROOT_ONLY(HT_SH) "/bin/bash " HT_SH " off 2>/dev/null; echo \"rc $?\"" :
		ROOT_ONLY(HT_SH) "/bin/bash " HT_SH " run 2>/dev/null; echo \"rc $?\"", gHtRunOut, sizeof(gHtRunOut));
}
static void htFill(void) {
	if (!gHt)
		return;
	char t[460];
	setStr(gHtMsg, "setStringValue:", gHtSay[0] ? gHtSay : "Checking\xE2\x80\xA6");
	if (gHtLast[0]) snprintf(t, sizeof(t), "Last test, %s", gHtLast);
	else t[0] = 0;
	setStr(gHtRes, "setStringValue:", t);
	mBool(gHtGo, "setEnabled:", gHtRc == 0 && gHtSeen && !gHtRan && !gBgBusy[8]);
	setStr(gHtNo, "setTitle:", gBgBusy[8] || gHtRan ? "Close" : "Cancel");   /* ddc1i (H2): it stops nothing by then */
}
static void htCut(char *q) {                         /* the first line only (AppleScript ends lines with \\r) */
	for (; *q; q++)
		if (*q == '\n' || *q == '\r') { *q = 0; break; }
}
static void htDone(int job) {                      /* bgDone, main thread */
	if (job == 7) {
		if (gHtRan || gBgBusy[8])                  /* started meanwhile: that answer stays */
			return;
		gHtRc = gHtChk;
		htCut(gHtOut);
		if (gHtRc == 0)                            /* the sheet's first line has the script's warning about open work */
			snprintf(gHtSay, sizeof(gHtSay), "Ready to test.");
		else if (gHtRc == 13)                      /* after a cold start the script looks for a crash report first */
			snprintf(gHtSay, sizeof(gHtSay), "A hibernation test is running or being checked\xE2\x80\xA6");
		else
			snprintf(gHtSay, sizeof(gHtSay), "%s", gHtOut[0] ? gHtOut : "The laptop could not be checked. Run Install XPS EFI first.");
	} else {
		appFront();                                /* after the password dialog */
		int ok = gHtRoot == 0 && strstr(gHtRunOut, "rc 0") != 0;
		htCut(gHtRunOut);
		if (gHtVerb) {                             /* ddc1s: the switch, not a test */
			int xs = gHtVerb == 3;
			if (gHtRoot == -128) note(xs ? "Nothing was changed: no password was given." : "Hibernation was not changed: no password was given.");
			else note(gHtRoot == 0 && gHtRunOut[0] && strncmp(gHtRunOut, "rc ", 3) ? gHtRunOut :
				xs ? (ok ? "The setting was changed. Restart to use it." : "The setting could not be changed.") :
				ok ? "Hibernation was changed." : "Hibernation could not be changed.");
			if (xs && gHtRoot != -128) gXsRead = 1;
			if (xs && ok && strstr(gXsCmd, " set gfx ")) {   /* the other options leave the graphics switches alone */
				gfxForget();
				gfxFill();
			}
			if (xs) {
				gXsGen++;                          /* cancelled: the menu goes back */
				bgKick(5);                         /* the installer unmounts the EFI again (xps-1222bi): Mount EFI's title follows */
			}
			gHtVerb = 0;
			gBgBusy[job] = 0;
			if (gHtRoot != -128) {                 /* ddc1t (P1): it stays as clicked until hiberApply has the new state */
				gHibWait = gBgBusy[4] ? 2 : 1;     /* a reading under way may still have the old one */
				gHibAt = 0;
				hiberRead();
			}
			hibSwSync();
			xsetSync();
			return;
		}
		if (gHtRoot == -128) snprintf(gHtSay, sizeof(gHtSay), "Nothing was started: no password was given.");
		else snprintf(gHtSay, sizeof(gHtSay), "%s", gHtRoot == 0 && gHtRunOut[0] && strncmp(gHtRunOut, "rc ", 3) ? gHtRunOut :
			"The test could not be started. Nothing was changed.");
		if (!ok && !((signed char (*)(id, SEL))objc_msgSend)(gHt, S("isVisible")))
			note(gHtSay);                          /* ddc1k (N4): the sheet was closed behind the password dialog */
		gHtRan = ok;
		gHtMet = 0;
		gHtRc = ok ? -1 : gHtRc;
		snprintf(gHtWas, sizeof(gHtWas), "%s", gHtLast);   /* the result before this test */
		gHtT0 = CFAbsoluteTimeGetCurrent();
		gHtAt = gHtT0 + 6;    /* the answer stays readable before the next check */
	}
	gBgBusy[job] = 0;
	htFill();
}
static void htWatch(void) {                        /* refresh: while the sheet is open or a test runs */
	static int ran;
	double now = CFAbsoluteTimeGetCurrent();
	if (ran && !gHtRan) {                          /* htLastApply: the result is in */
		gHtSay[0] = 0;
		gHtAt = 0;
	}
	ran = gHtRan;
	if (gHtRan && now >= gHtAt && !gBgBusy[8]) {   /* also with the sheet closed: Mount EFI waits for it */
		gHtAt = now + 4;
		gHibAt = 0;
		hiberRead();
	}
	if (!gHt || !((signed char (*)(id, SEL))objc_msgSend)(gHt, S("isVisible")))
		return;
	hiberRead();                                   /* ddc1i (R2): the Simple view has no row that asks for it */
	if (!gHtRan && now >= gHtAt && !gBgBusy[8]) {
		gHtAt = now + 10;                          /* ddc1i (H7) */
		bgKick(7);
	}
	htFill();
}
static void htClose(id self, SEL _cmd, id sender) {
	id w = gMain ? m0(gMain, "window") : 0;
	if (w && gHt) {
		m1(w, "endSheet:", gHt);
		m1(gHt, "orderOut:", (id)0);
	}
}
static void htGo(id self, SEL _cmd, id sender) {
	if (gHtRc != 0 || gHtRan || gBgBusy[8] || !gHtSeen || gPreview)
		return;
	if (gBgBusy[6]) {                              /* ddc1i (H3): never power off during an EFI edit */
		snprintf(gHtSay, sizeof(gHtSay), "Still saving a start-up setting. Try again in a moment.");
		htFill();
		return;
	}
	gHtVerb = 0;
	bgKick(8);
	htFill();
}
static void hibT(id self, SEL _cmd, id sender) {   /* ddc1s: "Hibernate on battery" (xps-hib13) */
	int on = uiToggleOn(sender) != 0;
	if (gPreview || !gHibMode[0] || gHibWait || htBusy() || gBgBusy[6]) {
		if (gBgBusy[6]) note("Still saving a start-up setting. Try again in a moment.");
		else if (htBusy()) note(htBusyWhy());
		hibSwSync();
		return;
	}
	gHtVerb = on ? 1 : 2;
	bgKick(8);
	hibSwSync();
}
/* ---- ddc1u: one installer option each, as a pop-up where it belongs ---- */
typedef struct { char key[12], val[32]; int pend, n; char cv[12][32], cl[12][48]; } XSet;
static XSet gXs[12];
static int gXsN, gXsSeen[3][7];
static id gXsPop[3][7], gXsLab[3][7];             /* tip1: gXsLab = the row's name label */
static const struct { const char *key, *name, *tip; } kXs[7] = {
	{"bass", "", ""},                              /* the Fuller bass switch (Sound) */
	{"touch", "At start-up", "How touch works: with gestures (usual) or as plain clicks. Asks for your password; restart to use it."},
	{"tb", "Thunderbolt", "Thunderbolt on or off; USB-C works either way. Asks for your password; restart to use it."},
	{"cpu", "Power use", "What the processor prefers: speed or battery life. Asks for your password; restart to use it."},
	{"gfx", "Graphics set", "The graphics options as one tested set. Asks for your password; restart to use it."},
	{"wifi", "Wi-Fi driver", "The software that runs the Wi-Fi card. Asks for your password; restart to use it."},
	{"ssd", "SSD driver", "Improved is made for this SSD. Pick Standard if a start ever failed. Asks for your password; restart to use it."}};
static int xsWord(const char *t) {                 /* goes into a root command: plain characters only */
	if (!*t)
		return 0;
	for (; *t; t++)
		if (!((*t >= 'a' && *t <= 'z') || (*t >= 'A' && *t <= 'Z') || (*t >= '0' && *t <= '9') || *t == '.' || *t == '_' || (*t == '-')))
			return 0;
	return 1;
}
static XSet *xsFind(const char *key) {
	for (int i = 0; i < gXsN; i++)
		if (!strcmp(gXs[i].key, key))
			return &gXs[i];
	return 0;
}
static int xsetIs(const char *key, char *val, size_t n) {
	XSet *x = xsFind(key);
	if (x) snprintf(val, n, "%s", x->val);
	return x != 0;
}
static int xsetPend(const char *key) {
	XSet *x = xsFind(key);
	return x && x->pend;
}
static int xsLabel(const XSet *x, const char *t) { /* ddc1w (F2): whole, readable and not there yet */
	CFStringRef s = strlen(t) < sizeof(x->cl[0]) ? CFStringCreateWithCString(0, t, kCFStringEncodingUTF8) : 0;
	if (!s)
		return 0;
	CFRelease(s);
	for (int i = 0; i < x->n; i++)
		if (!strcmp(x->cl[i], t))
			return 0;
	return 1;
}
static void xsetApply(void) {                      /* main thread, after hiberFetch */
	if (gXsRead != 2)
		return;
	gXsRead = 0;
	gXsAt = CFAbsoluteTimeGetCurrent();
	snprintf(gXsNew, sizeof(gXsNew), "%s", gXsOut);
	gXsN = 0;
	for (char *l = gXsNew, *nl; l && *l && gXsN < 12; l = nl) {
		char *f[4] = {l, 0, 0, 0};
		nl = strchr(l, '\n');
		if (nl) *nl++ = 0;
		for (int i = 1; i < 4 && f[i - 1]; i++)
			if ((f[i] = strchr(f[i - 1], '\t')))
				*f[i]++ = 0;
		if (!f[3] || !xsWord(f[0]) || strlen(f[0]) > 11 || strlen(f[1]) > 31)
			continue;
		XSet *x = &gXs[gXsN];
		snprintf(x->key, sizeof(x->key), "%s", f[0]);
		snprintf(x->val, sizeof(x->val), "%s", f[1]);
		x->pend = f[2][0] == '1';
		x->n = 0;
		for (char *c = f[3], *e; c && *c && x->n < 12; c = e) {
			e = strchr(c, '|');
			if (e) *e++ = 0;
			char *q = strchr(c, '=');
			if (!q)
				continue;
			*q++ = 0;
			if (!xsWord(c) || strlen(c) > 31 || !xsLabel(x, q))
				continue;
			snprintf(x->cv[x->n], sizeof(x->cv[0]), "%s", c);
			snprintf(x->cl[x->n++], sizeof(x->cl[0]), "%s", q);
		}
		if (x->n)
			gXsN++;
	}
	gXsGen++;
	gfxFill();                                     /* its "Changed" line follows the graphics set */
}
static void xsTip(int m, int k, const char *t) {   /* tip1: the pop-up and its label, at every change (tip() reaches the label once) */
	setStr(gXsPop[m][k], "setToolTip:", t);
	setStr(gXsLab[m][k], "setToolTip:", t);
}
static CGFloat xsetRow(id v, CGFloat x, CGFloat y, int k) {
	int m = (int)(gU - gUIs);
	gXsPop[m][k] = popRow(v, x, y, 100, kXs[k].name, 0, 0, "xsetPick:", k);
	gXsLab[m][k] = gRowLabel ? keep(gRowLabel) : 0;
	gRowLabel = 0;
	gXsSeen[m][k] = -1;
	xsetSync();
	return y + 28;
}
static void xsetSync(void) {                       /* refresh, all views */
	int any = 0, free = !gPreview && !htBusy() && !gHibWait && !gBgBusy[6];
	char b[32];
	char mu[32];
	int bass = xsetIs("bass", b, sizeof(b)), music = xsetIs("music", mu, sizeof(mu)) && !gPreview;
	for (int m = 0; m < 3; m++) {
		if (gSpkBass[m]) {
			any = 1;
			if (bass && !gBgBusy[8] && !gHibWait)
				mLong(gSpkBass[m], "setState:", !strcmp(b, "on"));   /* sel-ok: toggle(): NSSwitch (10.15) or NSButton (10.0) */
			mBool(gSpkBass[m], "setEnabled:", free && !cjBassRest());   /* jackrest1 */
			setStr(gSpkNote[m], "setStringValue:", cjBassRest() ? "Rests while the test sound driver is on." : "Takes effect after a restart.");
			if (gXsSeen[m][0] != gXsGen + 1)       /* ddc1w (F5); + 1: 0 = never */
				uiToggleTip(gSpkBass[m], cjBassRest() ? "Does nothing while the test sound driver (IOAudioHDA) is on." : bass ? "Gives the built-in speakers a fuller sound. Asks for your password; restart to hear it." :
					"Opens Install XPS EFI, where the fuller speaker sound is turned on or off.");
			gXsSeen[m][0] = gXsGen + 1;
		}
		if (gMusic[m]) {
			any = 1;
			mBool(gMusic[m], "setHidden:", !music);
			if (uiToggleLabel(gMusic[m]) && uiToggleLabel(gMusic[m]) != gMusic[m])
				mBool(uiToggleLabel(gMusic[m]), "setHidden:", !music);
			if (music && !gBgBusy[8] && !gHibWait)
				uiToggleSet(gMusic[m], !strcmp(mu, "on"));
			uiToggleEnable(gMusic[m], music && free);
		}
		for (int k = 1; k < 7; k++) {
			id p = gXsPop[m][k];
			if (!p)
				continue;
			any = 1;
			mBool(p, "setEnabled:", free && (k != 6 || xsFind(kXs[6].key)));   /* ssd2: the installer app has no choice for it */
			if (gXsSeen[m][k] == gXsGen)
				continue;
			gXsSeen[m][k] = gXsGen;
			m0(p, "removeAllItems");
			XSet *x = xsFind(kXs[k].key);
			if (!x && k == 6) {
				xsTip(m, k, "Needs the newest Install XPS EFI: open it and install once.");
				setStr(p, "addItemWithTitle:", "Not available yet");
				continue;
			}
			if (!x) {                              /* no xps-set.sh yet, or not for this laptop: the installer, as before */
				xsTip(m, k, "Opens Install XPS EFI, where this is changed.");
				setStr(p, "addItemWithTitle:", "In Install XPS EFI");
				setStr(p, "addItemWithTitle:", "Open Install XPS EFI\xE2\x80\xA6");
				continue;
			}
			int sel = -1;
			char t[300];
			xsTip(m, k, kXs[k].tip);
			for (int i = 0; i <= x->n; i++) {      /* ddc1w (F2): the tag, not the place in the menu, says which choice it is */
				int in = i < x->n && !strcmp(x->cv[i], x->val);
				if (i == x->n && sel >= 0)
					break;
				if (i == x->n && m == 2)           /* a value the menu doesn't offer: last, tag 0; lay3: its raw word in Debug only */
					snprintf(t, sizeof(t), "Other (%s)", x->val[0] ? x->val : "not set");
				else if (i == x->n)
					snprintf(t, sizeof(t), "Other");
				else
					snprintf(t, sizeof(t), "%s%s", in && x->pend ? "Restart: " : "", x->cl[i]);
				setStr(p, "addItemWithTitle:", t);
				mLong(m0(p, "lastItem"), "setTag:", i < x->n ? i + 1 : 0);
				if (in || i == x->n)
					sel = (int)mGetLong(p, "numberOfItems") - 1;
				if (in && x->pend) {
					snprintf(t, sizeof(t), "%s is used after a restart.", x->cl[i]);
					setStr(p, "setToolTip:", t);       /* tip1: the label keeps the row's own tooltip */
				}
			}
			if (sel >= 0)
				mLong(p, "selectItemAtIndex:", sel);
		}
	}
	if (any && gXsRead == 1 && !gPreview)
		hiberRead();                               /* job 4 asks the script too */
}
static void xsetGo(const char *key, const char *val) {
	if (gPreview || htBusy() || gHibWait || gBgBusy[6] || !xsWord(key) || !xsWord(val)) {
		if (gBgBusy[6]) note("Still saving a start-up setting. Try again in a moment.");
		else if (htBusy()) note(htBusyWhy());
		gXsGen++;                                  /* the menu goes back */
	} else {
		snprintf(gXsCmd, sizeof(gXsCmd), ROOT_ONLY(XS_SH) "/bin/bash " XS_SH " set %s %s 2>/dev/null; echo \"rc $?\"", key, val);
		gHtVerb = 3;
		note("Changing the setting. This can take a minute.");
		bgKick(8);
	}
	xsetSync();
}
static void xsetPick(id self, SEL _cmd, id sender) {
	long k = mGetLong(sender, "tag"), i = mGetLong(sender, "indexOfSelectedItem");
	if (k < 1 || k > 6)
		return;
	XSet *x = xsFind(kXs[k].key);
	if (!x) {
		if (i == 1 && !gPreview) installEfi(self, _cmd, sender);
		gXsGen++;
		xsetSync();
		return;
	}
	i = mGetLong(m0(sender, "selectedItem"), "tag") - 1;
	if (i < 0 || i >= x->n)
		return;
	if (!strcmp(x->cv[i], x->val))
		return;
	xsetGo(kXs[k].key, x->cv[i]);
}
static void htSheet(id self, SEL _cmd, id sender) {
	if (gPreview)
		return;
	if (!gHt) {
		const CGFloat W = 460, H = 340;
		id v = flipView(R(0, 0, W, H));
		id s = wrapped(v, R(20, 44, W - 40, 34), "Save and close everything first: a failed test loses open work.");
		m1(s, "setFont:", mFloat(C("NSFont"), "systemFontOfSize:", 12.0));   /* ddc1i (H1): not small grey */
		m1(s, "setTextColor:", uiTextColor());
		/* ddc1s: the script picks the test (at once, or asleep first) and says what to do, so only what fits both is fixed */
		wrapped(v, R(20, 84, W - 40, 76), "Unplug the adapter, then click Hibernate Now.\n\nScreen still black 3 minutes after you "
			"press the power button? Hold the button for 10 seconds and start again.");
		gHtMsg = keep(wrapped(v, R(20, 164, W - 40, 76), ""));
		m1(gHtMsg, "setFont:", uiFont(UI_SMALL_BOLD));
		gHtRes = keep(wrapped(v, R(20, 244, W - 40, 46), ""));
		id c = gHtNo = keep(button(v, R(W - 236, H - 44, 96, 28), "Cancel", "hibClose:", 0));
		setStr(c, "setToolTip:", "Closes this sheet. A test that has already started keeps running.");
		setStr(c, "setKeyEquivalent:", "\r");
		escTwin(v, c);
		gHtGo = keep(button(v, R(W - 136, H - 44, 120, 28), "Hibernate Now", "hibGo:", 0));
		setStr(gHtGo, "setToolTip:", "Asks for your password, then hibernates the laptop. Press the power button to wake it.");
		gHt = advSheet(v, W, H, "Test Hibernation");
	}
	if (!gHtRan)
		gHtSay[0] = 0;
	gHtRc = -1;
	gHtAt = 0;
	gHtSeen = 0;
	gHibAt = 0;
	hiberRead();
	advShow(gHt);
	htWatch();
	htFill();
}
static void tabBiosPage(id v) { gBiosPart = 2; tabBios(v); gBiosPart = 0; }

/* ---- Input > Trackpad: what drives it, and where its settings are; Advanced… for the Accessibility options ---- */
static void tpRead(void) {
	static const char *const cls[][2] = {{"ApplePS2SynapticsTouchPad", "VoodooPS2, Synaptics (PS/2)"},
		{"ApplePS2Elan", "VoodooPS2, ELAN (PS/2)"}, {"ApplePS2ALPSGlidePoint", "VoodooPS2, ALPS (PS/2)"},
		{"VoodooI2CHIDDevice", "VoodooI2C (I2C HID)"}, {"VoodooI2CSynapticsDevice", "VoodooI2C, Synaptics (I2C)"},
		{"VoodooI2CELANTouchpadDriver", "VoodooI2C, ELAN (I2C)"},
		{"VoodooI2CPrecisionTouchpadHIDEventDriver", "VoodooI2C, Precision (I2C HID)"},
		{"VoodooI2CMultitouchHIDEventDriver", "VoodooI2C (I2C HID)"}, {0, 0}};
	const char *drv = 0;
	for (int i = 0; cls[i][0] && !drv; i++) {
		io_object_t s = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(cls[i][0]));
		if (s) {
			drv = cls[i][1];
			IOObjectRelease(s);
		}
	}
	/* pv8 (owner 17 Dec): the old check
	   matched "VoodooInputMultitouchInterface", which is not a class, so it always said Basic. VoodooInput's own service
	   (VoodooInput, or its simulated Magic Trackpad) is there whenever any driver (VoodooPS2 or VoodooI2C) feeds it. */
	static const char *const mtc[] = {"VoodooInput", "VoodooInputSimulatorDevice", "AppleMultitouchDevice", 0};
	io_object_t mt = 0;
	for (int i = 0; mtc[i] && !mt; i++) {
		io_object_t o = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(mtc[i]));
		if (o) {
			mt = 1;
			IOObjectRelease(o);
		}
	}
	if (gPreview) {
		drv = "VoodooPS2, Synaptics (PS/2)";
		mt = 1;
	}
	for (int m = 0; m < 3; m++) {
		if (gUIs[m].tpV[0]) {
			setStr(gUIs[m].tpV[0], "setStringValue:", drv ? "Working" : "Not found");
			setStr(gUIs[m].tpV[1], "setStringValue:", mt ? "Full multi-touch, as on a Mac" : drv ? "Basic" : DASH);
		}
	}
	if (gTpV[0]) {                                 /* lay3fix: the driver names are Debug's; the sheet is re-read at each open */
		setStr(gTpV[0], "setStringValue:", DBG ? (drv ? drv : "None found") : drv ? "Working" : "Not found");
		setStr(gTpV[1], "setStringValue:", DBG ? (mt ? "VoodooInput" : "None") : mt ? "Full multi-touch, as on a Mac" :
			drv ? "Basic" : DASH);
	}
}
static void tpSettings(id self, SEL _cmd, id sender) {
	if (liveDarwinX() >= 22)                       /* Ventura and later: System Settings */
		openUrlStr("x-apple.systempreferences:com.apple.Trackpad-Settings.extension");
	else
		openUrlStr("x-apple.systempreferences:com.apple.preference.trackpad");
}
static void tpPointer(id self, SEL _cmd, id sender) {
	if (liveDarwinX() >= 22)
		openUrlStr("x-apple.systempreferences:com.apple.Accessibility-Settings.extension?PointerControl");
	else
		openUrlStr("x-apple.systempreferences:com.apple.preference.universalaccess?Mouse");
}
static void tpAdv(id self, SEL _cmd, id sender) {
	if (!gTpAdv) {
		const CGFloat W = 460, H = 250;
		id v = flipView(R(0, 0, W, H));
		static const char *nm[2] = {"Driver", "Gestures from"};
		static const char *const nt[2] = {"The software that runs the trackpad.", "The software that turns finger movements into gestures."};
		for (int i = 0; i < 2; i++) {
			setStr(label(v, R(20, 46 + i * 24, 120, 17), nm[i], 12.0, 0, grey(0.42), 0), "setToolTip:", nt[i]);
			gTpV[i] = keep(label(v, R(140, 46 + i * 24, W - 160, 17), DASH, 12.0, 0, grey(0.0), 0));
			setStr(gTpV[i], "setToolTip:", nt[i]);
		}
		wrapped(v, R(20, 100, W - 40, 56), "Three-finger drag and scrolling speed are in Accessibility > Pointer Control.");
		setStr(button(v, R(20, 162, 170, 26), "Pointer Control\xE2\x80\xA6", "tpPointer:", 0), "setToolTip:",
			"Opens Accessibility at Pointer Control, where the trackpad\xE2\x80\x99s extra options are.");
		id d = button(v, R(W - 116, H - 44, 96, 28), "Done", "advClose:", 1);
		setStr(d, "setToolTip:", "Closes this sheet. Return or Esc does the same.");
		setStr(d, "setKeyEquivalent:", "\r");
		escTwin(v, d);                             /* ddc1c: Escape = Done */
		gTpAdv = advSheet(v, W, H, "Trackpad: Advanced");
	}
	tpRead();
	advShow(gTpAdv);
}
/* ---- pv8 (owner 17 Dec
   
   ).
   Driver settings: what VoodooPS2 takes while running (set live with IORegistryEntrySetCFProperty, as AspireSMC's Input
   tab). Each change is remembered in the shared prefs as "Drv:<class>" (AspireSMC's format) and the first value the
   driver had as "DrvDef:<class>", so the menu bar app can set them again at login and Reset can undo them. A row shows
   only when the driver publishes that setting. macOS settings: the user's own preferences, read by macOS at login. ---- */
#define IN_MAXC 40
#include "inp_live.inc"                            /* inplive1: a changed setting works at once */
static int gInpAll = 1;                            /* inplive1: 0 = a value of the last change waits for the next login */
static void tpPrefSet(const char *dom, const char *key, char kind, double v);
static void inpSaid(void) {
	note(gInpAll ? "Changed." : "Saved. It takes effect the next time you log in.");
	gInpAll = 1;
}
typedef struct { id ctl; const char *cls, *key; char ui, kind; int set; } XIn;
static XIn gXIn[3][IN_MAXC];
static int gXInN[3];
static const char *gTpCls, *gKbCls, *gTsCls;
static void xinFind(void) {
	static const char *const tp[] = {"ApplePS2SynapticsTouchPad", "ApplePS2Elan", "ApplePS2ALPSGlidePoint", 0};
	gTpCls = gKbCls = 0;
	for (int i = 0; tp[i] && !gTpCls; i++) {
		io_object_t e = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(tp[i]));
		if (e) { gTpCls = tp[i]; IOObjectRelease(e); }
	}
	io_object_t k = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("ApplePS2Keyboard"));
	if (k) { gKbCls = "ApplePS2Keyboard"; IOObjectRelease(k); }
	gTsCls = 0;                                    /* pv8: VoodooI2CHID's touchscreen driver (the gestures setup) */
	io_object_t t = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("VoodooI2CTouchscreenHIDEventDriver"));
	if (t) { gTsCls = "VoodooI2CTouchscreenHIDEventDriver"; IOObjectRelease(t); }
}
static int xdrvGet(const char *cls, const char *key, long long *v) {   /* 0 = the driver publishes it */
	if (!cls)
		return -1;
	io_object_t e = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(cls));
	if (!e)
		return -1;
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef p = k ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
	if (k) CFRelease(k);
	IOObjectRelease(e);
	int r = -1;
	long long x = 0;
	if (p && CFGetTypeID(p) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)p, kCFNumberSInt64Type, &x))
		r = 0;
	else if (p && CFGetTypeID(p) == CFBooleanGetTypeID()) {
		x = CFBooleanGetValue((CFBooleanRef)p) ? 1 : 0;
		r = 0;
	}
	if (p) CFRelease(p);
	if (!r && v) *v = x;
	return r;
}
/* "key\t<kind><value>" lines in one string preference (AspireSMC's mon_kv format) */
static void xkvPut(const char *pref, const char *key, const char *val) {
	char buf[2048] = "", nb[2048];
	size_t o = 0, kl = strlen(key);
	if (mon_pref_get_str(pref, buf, sizeof(buf)))
		buf[0] = 0;
	for (char *p = buf; *p;) {
		char *e = strchr(p, '\n');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		if (!(l > kl && !strncmp(p, key, kl) && p[kl] == '\t') && l && o + l + 2 < sizeof(nb)) {
			memcpy(nb + o, p, l);
			o += l;
			nb[o++] = '\n';
		}
		p += l + (e ? 1 : 0);
	}
	if (val) {
		int w = snprintf(nb + o, sizeof(nb) - o, "%s\t%s\n", key, val);
		if (w < 0 || o + (size_t)w >= sizeof(nb))
			return;
		o += (size_t)w;
	}
	nb[o] = 0;
	mon_pref_set_str(pref, nb);
}
static int xkvGet(const char *pref, const char *key, long long *v) {
	char buf[2048];
	size_t kl = strlen(key);
	if (mon_pref_get_str(pref, buf, sizeof(buf)))
		return -1;
	for (char *p = buf; *p;) {
		char *e = strchr(p, '\n');
		if (!strncmp(p, key, kl) && p[kl] == '\t' && p[kl + 1] && p[kl + 1] != 's') {
			*v = atoll(p + kl + 2);
			return 0;
		}
		if (!e) break;
		p = e + 1;
	}
	return -1;
}
static int xdrvSet(const char *cls, const char *key, int kind, long long v) {
	char pk[96], dk[96], enc[64], list[512];
	long long old;
	snprintf(pk, sizeof(pk), "Drv:%s", cls);
	snprintf(dk, sizeof(dk), "DrvDef:%s", cls);
	if (xkvGet(dk, key, &old) && !xdrvGet(cls, key, &old)) {   /* the first change keeps what the driver had */
		snprintf(enc, sizeof(enc), "%c%lld", kind, old);
		xkvPut(dk, key, enc);
	}
	io_iterator_t it = 0;                          /* pv14 (owner input rules): every instance; after a wake VoodooI2CHID
	                                                  can leave a parked one beside the live one */
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching(cls), &it) || !it)
		return -1;
	CFTypeRef val = 0;
	if (kind == 'b')
		val = CFRetain(v ? kCFBooleanTrue : kCFBooleanFalse);
	else if (kind == 'l')
		val = CFNumberCreate(0, kCFNumberSInt64Type, &v);
	else {
		int x = (int)v;
		val = CFNumberCreate(0, kCFNumberSInt32Type, &x);
	}
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	int kr = -1;
	io_object_t e;
	while ((e = IOIteratorNext(it))) {
		if (k && val && !IORegistryEntrySetCFProperty(e, k, val)) {
			kr = 0;
			if (!strcmp(key, "Resolution")) {      /* the pointer's speed is read when the pointer is reset */
				CFStringRef r = CFStringCreateWithCString(0, "HIDResetPointer", kCFStringEncodingUTF8);
				if (r) { IORegistryEntrySetCFProperty(e, r, kCFBooleanTrue); CFRelease(r); }
			}
		}
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
	if (k) CFRelease(k);
	if (val) CFRelease(val);
	if (!strcmp(key, "HIDFKeyMode"))               /* inplive1: macOS's own copy, or it sets the old one again at the next login */
		tpPrefSet(".GlobalDomain", "com.apple.keyboard.fnState", 'b', v != 0);
	if (!kr) {
		snprintf(enc, sizeof(enc), "%c%lld", kind, kind == 'b' ? (long long)(v != 0) : v);
		xkvPut(pk, key, enc);
		if (mon_pref_get_str("DrvList", list, sizeof(list)))
			list[0] = 0;
		char one[80];
		snprintf(one, sizeof(one), ",%s,", cls);
		char wrap[520];
		snprintf(wrap, sizeof(wrap), ",%s,", list);
		if (!strstr(wrap, one) && strlen(list) + strlen(cls) + 2 < sizeof(list)) {
			size_t l = strlen(list);
			snprintf(list + l, sizeof(list) - l, "%s%s", l && list[l - 1] != ',' ? "," : "", cls);
			mon_pref_set_str("DrvList", list);
		}
	}
	return kr;
}
static int xdrvDef(const char *cls, const char *key, long long *v) {
	char dk[96];
	snprintf(dk, sizeof(dk), "DrvDef:%s", cls);
	return xkvGet(dk, key, v) ? xdrvGet(cls, key, v) : 0;
}
/* steps relative to the driver's own value (each laptop profile has its own) */
static const char *const kXRel[3][5] = {{"Much Slower", "Slower", "Normal", "Faster", "Much Faster"},
	{"Much Lighter", "Lighter", "Normal", "Firmer", "Much Firmer"}, {"Much Shorter", "Shorter", "Normal", "Longer", "Much Longer"}};
static const double kXRelF[3][5] = {{2.0, 1.4, 1.0, 0.7, 0.5}, {0.6, 0.8, 1.0, 1.25, 1.5}, {0.5, 0.7, 1.0, 1.4, 2.0}};
static const char *const kXMs[7] = {"Never", "0.1 s", "0.25 s", "0.5 s", "0.75 s", "1 s", "1.5 s"};
static const int kXMsV[7] = {0, 100, 250, 500, 750, 1000, 1500};
typedef struct { char dev, ui, kind; int set; const char *key, *name, *tip; } XRow;   /* dev t trackpad k keyboard */
static const XRow kXRows[] = {
	{'t', 'r', 'n', 0, "Resolution", "Pointer speed", "How far the pointer moves when your finger moves. macOS\xE2\x80\x99s Tracking speed adds to it."},
	{'t', 'r', 'n', 1, "FingerZ", "Touch needed", "How firmly a finger must press before the trackpad counts it as a touch."},
	{'t', 'r', 'l', 2, "MaxTapTime", "Tap length", "The longest touch that still counts as a tap."},
	{'t', 'm', 'l', 0, "QuietTimeAfterTyping", "Ignore after typing", "How long the trackpad ignores touches after a key press, so a palm does not move the pointer."},
	{'t', 'c', 'b', 0, "SmoothInput", "Smooth out the pointer\xE2\x80\x99s movement", "Averages the last few positions: steadier, a little slower to follow."},
	{'t', 'c', 'b', 0, "StabilizeTapping", "Steadier taps", "A tap that moves a little is still a tap, not a small movement."},
	{'t', 'c', 'b', 0, "ImmediateClick", "Click as soon as the tap ends", "The click is sent at once instead of after the double-tap wait."},
	{'t', 'c', 'b', 0, "FakeMiddleButton", "Both buttons together are a middle click", "Gives you a middle mouse button, which browsers use to open a link in a new tab."},
	{'t', 'c', 'b', 0, "SwapDoubleTriple", "Swap two- and three-finger taps", "For people used to the two taps the other way round: each then does the other\xE2\x80\x99s job."},
	{'t', 'c', 'b', 0, "ProcessUSBMouseStopsTrackpad", "A USB mouse turns the trackpad off", "Lets Accessibility\xE2\x80\x99s \xE2\x80\x9CIgnore built-in trackpad when mouse is present\xE2\x80\x9D work for a USB mouse."},
	{'t', 'c', 'b', 0, "ProcessBluetoothMouseStopsTrackpad", "A Bluetooth mouse turns the trackpad off", "Lets Accessibility\xE2\x80\x99s \xE2\x80\x9CIgnore built-in trackpad when mouse is present\xE2\x80\x9D work for a Bluetooth mouse."},
	{'K', 'c', 'b', 0, "Swap command and option", "Swap the Windows and Alt keys", "The Windows key becomes Option and Alt becomes Command, so they sit where a Mac keyboard has them. Off: Windows is Command, Alt is Option."},
	{'K', 'c', 'b', 0, "Make Application key into right windows", "Menu key acts as right Command", "The menu (Application) key beside right Ctrl works as a second Command key."},
	{'K', 'c', 'b', 0, "Make Application key into Apple Fn key", "Menu key acts as the Mac Fn key", "The menu (Application) key works as a Mac\xE2\x80\x99s fn key: fn + Backspace deletes forward, fn + arrows page and scroll, and a press shows Emoji & Symbols."},
	{'K', 'c', 'b', 0, "Swap capslock and left control", "Swap Caps Lock and left Ctrl", "Caps Lock becomes Control and left Ctrl becomes Caps Lock."},
	{'k', 'c', 'i', 0, "HIDFKeyMode", "Use F1, F2, etc. keys as standard function keys", "On: the top row is F1\xE2\x80\x93" "F12 and Fn gives the media keys. Off: the other way round."},
	{'k', 'c', 'b', 0, "Use ISO layout keyboard", "ISO keyboard (UK and European)", "Swaps the \xC2\xA7 and ` keys for keyboards with the tall Enter key."},
	/* pv8 touchscreen ('s'): shown only when VoodooI2CHID's touchscreen driver publishes them */
	{'s', 'm', 'l', 0, "QuietTimeAfterTyping", "Ignore after typing", "How long touches are ignored after a key press."},
	{'s', 'c', 'b', 0, "RightClick", "Touch and hold is a right click", "For right-click menus on the touchscreen: hold a finger still until the menu opens."},
	{0, 0, 0, 0, 0, 0, 0}};
static int xinIdx(id sender) {
	long t = mGetLong(sender, "tag");
	int m = (int)(gU - gUIs);
	return t >= 0 && t < gXInN[m] && gXIn[m][t].ctl == sender ? (int)t : -1;
}
static void xinSync(void) {                        /* every row from the driver now */
	for (int m = 0; m < 3; m++)
		for (int i = 0; i < gXInN[m]; i++) {
			XIn *c = &gXIn[m][i];
			long long cur, def;
			if (xdrvGet(c->cls, c->key, &cur))
				continue;
			if (c->ui == 'c')
				uiToggleSet(c->ctl, cur != 0);
			else if (c->ui == 'm') {
				int best = 0;
				for (int k = 0; k < 7; k++)
					if (xllabs(cur - (long long)kXMsV[k] * 1000000) < xllabs(cur - (long long)kXMsV[best] * 1000000)) best = k;
				mLong(c->ctl, "selectItemAtIndex:", best);   /* sel-ok: a pop-up (ui 'm') */
			} else if (c->ui == 'r' && !xdrvDef(c->cls, c->key, &def) && def > 0) {
				int best = 2;
				for (int k = 0; k < 5; k++)
					if (xfabs((double)cur / def - kXRelF[c->set][k]) < xfabs((double)cur / def - kXRelF[c->set][best])) best = k;
				mLong(c->ctl, "selectItemAtIndex:", best);   /* sel-ok: a pop-up (ui 'r') */
			}
		}
}
static void xinT(id self, SEL _cmd, id sender) {   /* a driver row changed */
	int i = xinIdx(sender);
	if (i < 0)
		return;
	XIn *c = &gXIn[gU - gUIs][i];
	long long v = 0, def;
	if (c->ui == 'c')
		v = uiToggleOn(sender);
	else {
		long k = mGetLong(sender, "indexOfSelectedItem");   /* sel-ok: ui 'm' / 'r' rows are pop-ups */
		if (c->ui == 'm')
			v = (long long)kXMsV[k < 0 || k > 6 ? 0 : k] * 1000000;
		else if (!xdrvDef(c->cls, c->key, &def))
			v = (long long)(def * kXRelF[c->set][k < 0 || k > 4 ? 2 : k] + 0.5);
		else
			return;
	}
	note(xdrvSet(c->cls, c->key, c->kind, v) ? "That could not be changed." : "Changed.");
	xinSync();
}
static void modSync(void);
static void xinReset(id self, SEL _cmd, id sender) {   /* tag 't' trackpad, 'k' keyboard: back to the driver's own values */
	long tg = mGetLong(sender, "tag");
	const char *cls = tg == 'k' ? gKbCls : tg == 's' ? gTsCls : gTpCls;
	char dk[96], pk[96], buf[2048];
	if (!cls)
		return;
	snprintf(dk, sizeof(dk), "DrvDef:%s", cls);
	snprintf(pk, sizeof(pk), "Drv:%s", cls);
	if (!mon_pref_get_str(dk, buf, sizeof(buf)))
		for (char *p = buf; *p;) {
			char *e = strchr(p, '\n'), *t;
			if (e) *e = 0;
			if ((t = strchr(p, '\t')) && t[1] && t[1] != 's') {
				*t = 0;
				xdrvSet(cls, p, t[1], atoll(t + 2));
			}
			if (!e) break;
			p = e + 1;
		}
	mon_pref_set_str(pk, 0);
	mon_pref_set_str(dk, 0);
	note("Back to the standard settings.");
	xinSync();
	if (tg == 'k')
		modSync();                                 /* lay3: the Modifier keys pop-ups showed the old choice until the page was rebuilt */
}
static CGFloat xinRows(id v, CGFloat x, CGFloat y, char dev) {   /* the rows this driver publishes */
	const char *cls = dev == 'k' ? gKbCls : dev == 's' ? gTsCls : gTpCls;
	int m = (int)(gU - gUIs);
	for (int i = 0; kXRows[i].key; i++) {
		const XRow *r = &kXRows[i];
		long long cur;
		if (r->dev != dev || xdrvGet(cls, r->key, &cur) || gXInN[m] >= IN_MAXC)
			continue;
		XIn *c = &gXIn[m][gXInN[m]];
		c->cls = cls, c->key = r->key, c->ui = r->ui, c->kind = r->kind, c->set = r->set;
		if (r->ui == 'c') {
			c->ctl = toggle(v, R(x - 2, y, COL_W + 1, 22), r->name, "xinT:", gXInN[m]);
			uiToggleTip(c->ctl, r->tip);
			y += TG_STEP;
		} else {
			c->ctl = popRow(v, x, y, 150, r->name, r->ui == 'm' ? (const char **)kXMs : (const char **)kXRel[r->set],
				r->ui == 'm' ? 7 : 5, "xinT:", gXInN[m]);
			tip(c->ctl, r->tip);
			y += 28;
		}
		gXInN[m]++;
	}
	return y;
}
/* macOS's own settings (the user's preferences; macOS reads them at login) */
typedef struct { const char *dom, *key, *name, *tip; char kind; } XMac;
static const XMac kXMac[] = {
	{"com.apple.AppleMultitouchTrackpad", "Clicking", "Tap to click", "A light tap is a click, as Trackpad settings > Tap to click.", 'b'},
	{".GlobalDomain", "com.apple.swipescrolldirection", "Natural scrolling", "Content follows the fingers, as on a Mac trackpad.", 'b'},
	{".GlobalDomain", "com.apple.trackpad.scaling", "Tracking speed", "macOS\xE2\x80\x99s pointer speed for the trackpad.", 'f'},
	{".GlobalDomain", "KeyRepeat", "Key repeat rate", "How fast a held key repeats.", 'r'},
	{".GlobalDomain", "InitialKeyRepeat", "Delay until repeat", "How long a key must be held before it repeats.", 'd'},
	{0, 0, 0, 0, 0}};
static const char *const kXSpd[5] = {"Slow", "Slower", "Normal", "Faster", "Fast"};
static const double kXSpdV[5] = {0.25, 0.6875, 1.0, 1.5, 2.5};
static const char *const kXRep[5] = {"Off", "Slow", "Normal", "Fast", "Fastest"};
static const int kXRepV[5] = {300000, 30, 6, 2, 1};
static const char *const kXDel[4] = {"Long", "Normal", "Short", "Shortest"};
static const int kXDelV[4] = {120, 68, 25, 15};
static id gXMac[3][8];
static double xmacGet(int i, double def) {
	CFStringRef d = CFStringCreateWithCString(0, kXMac[i].dom, kCFStringEncodingUTF8), k = CFStringCreateWithCString(0, kXMac[i].key, kCFStringEncodingUTF8);
	CFPropertyListRef p = d && k ? CFPreferencesCopyAppValue(k, d) : 0;
	double v = def;
	if (p && CFGetTypeID(p) == CFBooleanGetTypeID())
		v = CFBooleanGetValue((CFBooleanRef)p) ? 1 : 0;
	else if (p && CFGetTypeID(p) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)p, kXCFNumberDoubleType, &v);
	if (p) CFRelease(p);
	if (d) CFRelease(d);
	if (k) CFRelease(k);
	return v;
}
static void xmacSet(int i, double v) {            /* inplive1: the same way as the Trackpad pages */
	const char k = kXMac[i].kind;
	tpPrefSet(kXMac[i].dom, kXMac[i].key, k == 'b' || k == 'f' ? k : 'i', v);
}
static int nearestD(const double *a, int n, double v) {
	int b = 0;
	for (int i = 1; i < n; i++)
		if (xfabs(a[i] - v) < xfabs(a[b] - v)) b = i;
	return b;
}
static int nearestI(const int *a, int n, double v) {
	int b = 0;
	for (int i = 1; i < n; i++)
		if (xfabs(a[i] - v) < xfabs(a[b] - v)) b = i;
	return b;
}
static void xmacSync(void) {
	for (int m = 0; m < 3; m++)
		for (int i = 0; kXMac[i].key; i++) {
			id c = gXMac[m][i];
			if (!c)
				continue;
			if (kXMac[i].kind == 'b')
				uiToggleSet(c, xmacGet(i, i == 1 ? 1 : 0) != 0);
			else if (kXMac[i].kind == 'f')
				mLong(c, "selectItemAtIndex:", nearestD(kXSpdV, 5, xmacGet(i, 1.0)));   /* sel-ok: pop-up */
			else if (kXMac[i].kind == 'r')
				mLong(c, "selectItemAtIndex:", nearestI(kXRepV, 5, xmacGet(i, 6)));   /* sel-ok: pop-up */
			else
				mLong(c, "selectItemAtIndex:", nearestI(kXDelV, 4, xmacGet(i, 68)));   /* sel-ok: pop-up */
		}
}
static void xmacT(id self, SEL _cmd, id sender) {
	long i = mGetLong(sender, "tag");
	if (i < 0 || i > 4)
		return;
	if (kXMac[i].kind == 'b')
		xmacSet((int)i, uiToggleOn(sender));
	else {
		long k = mGetLong(sender, "indexOfSelectedItem");   /* sel-ok: kinds f r d are pop-ups */
		if (k < 0) k = 0;
		xmacSet((int)i, kXMac[i].kind == 'f' ? kXSpdV[k > 4 ? 2 : k] : kXMac[i].kind == 'r' ? kXRepV[k > 4 ? 2 : k] : kXDelV[k > 3 ? 1 : k]);
	}
	inpSaid();
}
static CGFloat xmacRows(id v, CGFloat x, CGFloat y, int from, int to) {
	int m = (int)(gU - gUIs);
	for (int i = from; i <= to; i++) {
		if (kXMac[i].kind == 'b') {
			gXMac[m][i] = toggle(v, R(x - 2, y, COL_W + 1, 22), kXMac[i].name, "xmacT:", i);
			uiToggleTip(gXMac[m][i], kXMac[i].tip);
			y += TG_STEP;
		} else {
			const char **it = kXMac[i].kind == 'f' ? (const char **)kXSpd : kXMac[i].kind == 'r' ? (const char **)kXRep : (const char **)kXDel;
			gXMac[m][i] = popRow(v, x, y, 150, (kXMac[i].kind == 'r' ? eraName(kXMac[i].name, "Key Repeat") : kXMac[i].kind == 'd' ? eraName(kXMac[i].name, "Delay Until Repeat") : kXMac[i].name), it, kXMac[i].kind == 'd' ? 4 : 5, "xmacT:", i);
			tip(gXMac[m][i], kXMac[i].tip);
			y += 28;
		}
	}
	xmacSync();
	return y;
}
/* pv13 (owner-approved mockup, 17 Dec): the Acer-style modifier swaps as three pop-ups, as on the Acer pane. They set
   VoodooPS2Keyboard's own properties (rows 'K' above, kept out of the plain list), saved and set again at every login. */
static id gMod[3][3];
static const char *const kModCmd[2] = {"Mac Layout", "Windows Layout"};
static const char *const kModApp[3] = {"Menu Key", "Right Command", "Mac Fn Key"};
static const char *const kModCaps[2] = {"Caps Lock", "Control"};
static void modSync(void) {
	for (int m = 0; m < 3; m++) {
		if (!gMod[m][0])
			continue;
		long long a = 0, b = 0, c = 0, d = 0;
		int ok = gKbCls && !xdrvGet(gKbCls, "Swap command and option", &a);
		for (int i = 0; i < 3; i++)
			mBool(gMod[m][i], "setEnabled:", ok);
		if (!ok)
			continue;
		if (xdrvGet(gKbCls, "Make Application key into right windows", &b)) b = 0;
		if (xdrvGet(gKbCls, "Make Application key into Apple Fn key", &c)) c = 0;
		if (xdrvGet(gKbCls, "Swap capslock and left control", &d)) d = 0;
		mLong(gMod[m][0], "selectItemAtIndex:", a ? 0 : 1);          /* sel-ok: pop-ups */
		mLong(gMod[m][1], "selectItemAtIndex:", c ? 2 : b ? 1 : 0);  /* sel-ok */
		mLong(gMod[m][2], "selectItemAtIndex:", d ? 1 : 0);          /* sel-ok */
	}
}
static void modT(id self, SEL _cmd, id sender) {
	if (!responds(sender, "indexOfSelectedItem"))
		return;
	long t = mGetLong(sender, "tag"), k = mGetLong(sender, "indexOfSelectedItem");   /* sel-ok: pop-ups */
	int bad = !gKbCls;
	if (!bad && t == 0)
		bad = xdrvSet(gKbCls, "Swap command and option", 'b', k == 0);
	else if (!bad && t == 1) {
		bad = xdrvSet(gKbCls, "Make Application key into right windows", 'b', k == 1);
		bad |= xdrvSet(gKbCls, "Make Application key into Apple Fn key", 'b', k == 2);
	} else if (!bad)
		bad = xdrvSet(gKbCls, "Swap capslock and left control", 'b', k == 1);
	note(bad ? "That could not be changed." : "Changed.");
	modSync();
}
static CGFloat modRows(id doc, CGFloat x, CGFloat y) {
	int m = (int)(gU - gUIs);
	y = section(doc, x, y, "Modifier keys", MON_ICON_KEY);
	gMod[m][0] = keep(popRow(doc, x, y, 150, "Windows and Alt", (const char **)kModCmd, 2, "modT:", 0));
	tip(gMod[m][0], "Mac layout: Alt is Command, the Windows key is Option. Windows layout: the reverse.");
	y += 28;
	gMod[m][1] = keep(popRow(doc, x, y, 150, "Menu key", (const char **)kModApp, 3, "modT:", 1));
	tip(gMod[m][1], "The menu key beside right Ctrl: its own job, a second Command key, or a Mac\xE2\x80\x99s fn key.");
	y += 28;
	gMod[m][2] = keep(popRow(doc, x, y, 150, "Caps Lock", (const char **)kModCaps, 2, "modT:", 2));
	tip(gMod[m][2], "Control swaps Caps Lock and left Ctrl.");
	y += 28;
	if (!gKbCls) {
		label(doc, R(x - 2, y + 2, COL_W, 17), DBG ? "Needs the keyboard driver (VoodooPS2)." : "Not available: the keyboard driver is not running.", 11.0, 0, uiSecondaryColor(), 0);
		y += 20;
	}
	endCard(doc, y);
	modSync();
	return y + 10;
}
/* pv8: gBiosDoc (Input > Keyboard's document) is declared before tabBios in XPSSMCPane.c */
static void tabKeyboard(id v) {
	gBiosPart = 1;
	tabBios(v);
	gBiosPart = 0;
	id doc = gBiosDoc ? gBiosDoc : v;
	xinFind();
	CGFloat y = modRows(doc, COL_R, 6);
	y = section(doc, COL_R, y, DBG ? "Keyboard driver" : "Keyboard options", MON_ICON_KEY);   /* lay2 */
	CGFloat y0 = y;
	y = xinRows(doc, COL_R, y, 'k');
	if (y == y0) {
		label(doc, R(COL_R - 2, y + 2, COL_W, 17), DBG ? "VoodooPS2 is not loaded." : "No extra keyboard options on this laptop.", 11.0, 0, uiSecondaryColor(), 0);
		y += 22;
	} else {
		setStr(button(doc, R(COL_R - 4, y + 2, 150, 26), "Reset Keys", "xinReset:", 'k'), "setToolTip:",
			"Undoes every change made in this card and under Modifier keys.");
		y += 32;
	}
	endCard(doc, y);
	y = section(doc, COL_R, y + 10, "macOS", MON_ICON_KEY);
	y = xmacRows(doc, COL_R, y, 3, 4);
	setStr(button(doc, R(COL_R - 4, y + 2, COL_W + 8, 26), eraName("Keyboard Settings\xE2\x80\xA6", "Keyboard Preferences\xE2\x80\xA6"), "kbSettings:", 0), "setToolTip:",
		"Opens macOS\xE2\x80\x99s Keyboard settings: shortcuts, input sources, modifier keys and dictation.");
	y += 32;
	endCard(doc, y);
	xinSync();
}
static void kbSettings(id self, SEL _cmd, id sender) {
	openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.Keyboard-Settings.extension" :
		"x-apple.systempreferences:com.apple.preference.keyboard");
}
/* pv9 (owner 17 Dec
   ): Point & Click, Scroll & Zoom and More Gestures as in System Settings > Trackpad (one full-width list per page,
   name on the left with a line under it, the control on the right), then Driver for VoodooPS2 / VoodooI2C. The same
   preference keys System Settings writes; most take effect at the next login, the Dock ones when the Dock restarts. */
static double tpPrefGet(const char *dom, const char *key, double def) {
	CFStringRef d = CFStringCreateWithCString(0, dom, kCFStringEncodingUTF8), k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFPropertyListRef p = d && k ? CFPreferencesCopyAppValue(k, d) : 0;
	double v = def;
	if (p && CFGetTypeID(p) == CFBooleanGetTypeID())
		v = CFBooleanGetValue((CFBooleanRef)p) ? 1 : 0;
	else if (p && CFGetTypeID(p) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)p, kXCFNumberDoubleType, &v);
	if (p) CFRelease(p);
	if (d) CFRelease(d);
	if (k) CFRelease(k);
	return v;
}
static void tpPrefSet(const char *dom, const char *key, char kind, double v) {   /* kind b bool, i int, f double */
	const char *doms[2] = {dom, !strcmp(dom, "com.apple.AppleMultitouchTrackpad") ? "com.apple.driver.AppleBluetoothMultitouch.trackpad" : 0};
	if (strcmp(dom, "com.apple.dock"))
		inpBackEnd(key, v);
	for (int j = 0; j < 2 && doms[j]; j++) {
		CFStringRef d = CFStringCreateWithCString(0, doms[j], kCFStringEncodingUTF8), k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
		int x = (int)v;
		CFTypeRef val = kind == 'b' ? CFRetain(v != 0 ? kCFBooleanTrue : kCFBooleanFalse)
			: kind == 'f' ? (CFTypeRef)CFNumberCreate(0, kXCFNumberDoubleType, &v) : (CFTypeRef)CFNumberCreate(0, kCFNumberSInt32Type, &x);
		if (d && k && val) {
			CFPreferencesSetAppValue(k, val, d);
			CFPreferencesAppSynchronize(d);
		}
		if (val) CFRelease(val);
		if (d) CFRelease(d);
		if (k) CFRelease(k);
	}
	if (strcmp(dom, "com.apple.dock") && !inpLive(key, kind, v))
		gInpAll = 0;
}
#define TPD "com.apple.AppleMultitouchTrackpad"
#define TPG ".GlobalDomain"
#define TPK "com.apple.dock"
enum { TP_SPEED, TP_CLICK, TP_FORCE, TP_LOOKUP, TP_SECOND, TP_TAP, TP_NATURAL, TP_PINCH, TP_SMART, TP_ROTATE, TP_PAGES, TP_APPS,
	TP_NC, TP_MC, TP_EXPOSE, TP_LAUNCH, TP_DESKTOP, TP_DRAG, TP_DRAGLOCK, TP_SCROLL2, TP_HSCROLL, TP_N };   /* pv13: page 9 = only the 10.4-10.6 looks */
typedef struct { int page; char ui; const char *name, *sub; const char *items[4]; int n; const char *tip; } TpRow;   /* ui s switch, p pop-up, l slider */
static const TpRow kTp[TP_N] = {
	{0, 'l', "Tracking speed", 0, {0}, 0, "How fast the pointer moves when you move your finger."},
	{0, 'p', "Click", 0, {"Light", "Medium", "Firm"}, 3, "How firmly you must press the trackpad for a click."},
	{0, 's', "Force Click and haptic feedback", "Click, then press firmly for Quick Look", {0}, 0, "On trackpads that sense pressure: press harder after a click to preview or look up."},
	{0, 'p', "Look up & data detectors", 0, {"Off", "Tap with Three Fingers"}, 2, "Tap a word with three fingers to look it up, or a date or address to use it."},
	{0, 'p', "Secondary click", 0, {"Off", "Click or Tap with Two Fingers", "Click in Bottom Right Corner", "Click in Bottom Left Corner"}, 4, "How to right-click: with two fingers, or by clicking a bottom corner."},
	{0, 's', "Tap to click", "Tap with one finger", {0}, 0, "A light tap counts as a click, so you need not press the trackpad down."},
	{1, 's', "Natural scrolling", "Content tracks finger movement", {0}, 0, "Content follows your fingers, as on a phone. Off: it scrolls the other way."},
	{1, 's', "Zoom in or out", "Pinch with two fingers", {0}, 0, "Pinch two fingers apart or together to make a page or photo larger or smaller."},
	{1, 's', "Smart zoom", "Double-tap with two fingers", {0}, 0, "Double-tap with two fingers to zoom in on part of a page; again to zoom back out."},
	{1, 's', "Rotate", "Rotate with two fingers", {0}, 0, "Turn two fingers on the trackpad to turn a photo or page."},
	{2, 'p', "Swipe between pages", 0, {"Off", "Scroll Left or Right with Two Fingers", "Swipe with Three Fingers"}, 3, "Swipe sideways to go back or forward a page, in a web browser for example."},
	{2, 'p', "Swipe between full-screen applications", 0, {"Off", "Swipe Left or Right with Three Fingers", "Swipe Left or Right with Four Fingers"}, 3, "Swipe sideways to move from one full-screen app or desktop to the next."},
	{2, 's', "Notification Centre", "Swipe left from the right edge with two fingers", {0}, 0, "Shows your notifications when you swipe in from the trackpad\xE2\x80\x99s right edge."},
	{2, 'p', "Mission Control", 0, {"Off", "Swipe Up with Three Fingers", "Swipe Up with Four Fingers"}, 3, "Swipe up to see every open window and desktop at once."},
	{2, 's', "App Expos\xC3\xA9", "Swipe down with the Mission Control fingers", {0}, 0, "Swipe down to see every window of the app you are using."},
	{2, 's', "Launchpad", "Pinch with thumb and three fingers", {0}, 0, "Pinch with thumb and three fingers to show all your apps."},
	{2, 's', "Show Desktop", "Spread with thumb and three fingers", {0}, 0, "Spread thumb and three fingers to push windows aside and show the desktop."},
	{9, 's', "Dragging", 0, {0}, 0},
	{9, 's', "Drag Lock", 0, {0}, 0},
	{9, 's', "Scroll", 0, {0}, 0},
	{9, 's', "Allow horizontal scrolling", 0, {0}, 0},
};
/* pv13 (NATIVE-PANES.md E0 10.4-10.5, E1 10.6): the old one-page Trackpad panes. Each check box is one value of a row. */
typedef struct { int era; const char *group, *title; int row, val; const char *tip; } TpOld;   /* era: 0 Tiger/Leopard, 1 Snow Leopard */
static const TpOld kTpOld[] = {
	{0, "Trackpad Gestures", "Use two fingers to scroll", TP_SCROLL2, 1, "Slide two fingers on the trackpad to scroll a page."},
	{0, 0, "Allow horizontal scrolling", TP_HSCROLL, 1, "Two fingers also scroll sideways, not only up and down."},
	{0, "Trackpad Options", "Clicking", TP_TAP, 1, "A light tap counts as a click, so you need not press the button."},
	{0, 0, "Dragging", TP_DRAG, 1, "Double-tap and keep the finger down to drag something."},
	{0, 0, "Drag Lock", TP_DRAGLOCK, 1, "A drag goes on after you lift the finger, until you tap again."},
	{0, 0, "Tap trackpad using two fingers for secondary click", TP_SECOND, 1, "A two-finger tap opens the right-click menu."},
	{1, "One Finger", "Tap to Click", TP_TAP, 1, "A light tap counts as a click, so you need not press the button."},
	{1, 0, "Dragging", TP_DRAG, 1, "Double-tap and keep the finger down to drag something."},
	{1, 0, "Drag Lock", TP_DRAGLOCK, 1, "A drag goes on after you lift the finger, until you tap again."},
	{1, 0, "Secondary Click: bottom right corner", TP_SECOND, 2, "A click in the trackpad\xE2\x80\x99s bottom right corner opens the right-click menu."},
	{1, "Two Fingers", "Scroll", TP_SCROLL2, 1, "Slide two fingers on the trackpad to scroll a page."},
	{1, 0, "Rotate", TP_ROTATE, 1, "Turn two fingers on the trackpad to turn a photo or page."},
	{1, 0, "Pinch Open & Close", TP_PINCH, 1, "Pinch two fingers apart or together to make a page or photo larger or smaller."},
	{1, 0, "Secondary Tap", TP_SECOND, 1, "A two-finger tap opens the right-click menu."},
	{1, "Three Fingers", "Swipe to Navigate", TP_PAGES, 2, "Swipe sideways with three fingers to go back or forward a page."},
	{1, "Four Fingers", "Swipe up/down for Expos\xC3\xA9", TP_MC, 2, "Swipe up with four fingers to see every open window."},
	{1, 0, "Swipe left/right to switch applications", TP_APPS, 2, "Swipe sideways with four fingers to move between full-screen apps."},
	{-1, 0, 0, 0, 0}};
static id gTpO[3][20];
static id gTp[3][TP_N], gTp2[3][TP_N];             /* pv11: gTp2 = the pop-up beside a check box (10.15-12 look) */
static int tpHasOff(int i) { return kTp[i].ui == 'p' && !strcmp(kTp[i].items[0], "Off"); }
static void tpTip(id c, int i) {                   /* tip1: a row's tooltip, on each control every look builds for it */
	if (c && kTp[i].tip)
		setStr(c, "setToolTip:", kTp[i].tip);
}
static int tpGet(int i) {                          /* the row's value as System Settings shows it */
	switch (i) {
	case TP_SPEED: return (int)(tpPrefGet(TPG, "com.apple.trackpad.scaling", 1.0) * 100 + 0.5);
	case TP_CLICK: return (int)tpPrefGet(TPD, "FirstClickThreshold", 1);
	case TP_FORCE: return tpPrefGet(TPG, "com.apple.trackpad.forceClick", 1) != 0 && tpPrefGet(TPD, "ForceSuppressed", 0) == 0;
	case TP_LOOKUP: return tpPrefGet(TPD, "TrackpadThreeFingerTapGesture", 0) == 2;
	case TP_SECOND:
		if (tpPrefGet(TPD, "TrackpadRightClick", 1)) return 1;
		return (int)tpPrefGet(TPD, "TrackpadCornerSecondaryClick", 0) == 2 ? 2 : (int)tpPrefGet(TPD, "TrackpadCornerSecondaryClick", 0) == 1 ? 3 : 0;
	case TP_TAP: return tpPrefGet(TPD, "Clicking", 0) != 0;
	case TP_NATURAL: return tpPrefGet(TPG, "com.apple.swipescrolldirection", 1) != 0;
	case TP_PINCH: return tpPrefGet(TPD, "TrackpadPinch", 1) != 0;
	case TP_SMART: return tpPrefGet(TPD, "TrackpadTwoFingerDoubleTapGesture", 1) != 0;
	case TP_ROTATE: return tpPrefGet(TPD, "TrackpadRotate", 1) != 0;
	case TP_PAGES: return tpPrefGet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 2) == 1 ? 2 : tpPrefGet(TPG, "AppleEnableSwipeNavigateWithScrolls", 1) ? 1 : 0;
	case TP_APPS: return tpPrefGet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 2) == 2 ? 1 : tpPrefGet(TPD, "TrackpadFourFingerHorizSwipeGesture", 2) == 2 ? 2 : 0;
	case TP_NC: return tpPrefGet(TPD, "TrackpadTwoFingerFromRightEdgeSwipeGesture", 3) != 0;
	case TP_MC: return !tpPrefGet(TPK, "showMissionControlGestureEnabled", 1) ? 0 : tpPrefGet(TPD, "TrackpadThreeFingerVertSwipeGesture", 2) == 2 ? 1 : 2;
	case TP_EXPOSE: return tpPrefGet(TPK, "showAppExposeGestureEnabled", 0) != 0;
	case TP_LAUNCH: return tpPrefGet(TPK, "showLaunchpadGestureEnabled", 1) != 0;
	case TP_DESKTOP: return tpPrefGet(TPK, "showDesktopGestureEnabled", 1) != 0;
	case TP_DRAG: return tpPrefGet(TPD, "Dragging", 0) != 0;
	case TP_DRAGLOCK: return tpPrefGet(TPD, "DragLock", 0) != 0;
	case TP_SCROLL2: return tpPrefGet(TPD, "TrackpadScroll", 1) != 0;
	case TP_HSCROLL: return tpPrefGet(TPD, "TrackpadHorizScroll", 1) != 0;
	}
	return 0;
}
static int tpGet(int i);
static void tpVert(int mc, int ex) {               /* inplive1: App Exposé swipes down with Mission Control's fingers: either one needs the gesture */
	int three = mc == 1 || (!mc && ex);
	tpPrefSet(TPD, "TrackpadThreeFingerVertSwipeGesture", 'i', three ? 2 : 0);
	tpPrefSet(TPD, "TrackpadFourFingerVertSwipeGesture", 'i', mc == 2 ? 2 : 0);
}
static void tpPinch(int on) {                      /* Launchpad and Show Desktop are one pinch, in and out */
	tpPrefSet(TPD, "TrackpadFourFingerPinchGesture", 'i', on ? 2 : 0);
	tpPrefSet(TPD, "TrackpadFiveFingerPinchGesture", 'i', on ? 2 : 0);
}
static int tpInDock(int i) { return i == TP_MC || i == TP_EXPOSE || i == TP_LAUNCH || i == TP_DESKTOP; }   /* the Dock reads these when it
	                                                  starts: tpRowT restarts it, only after a real change; it comes back by itself */
static void tpPut(int i, int v) {
	switch (i) {
	case TP_SPEED: tpPrefSet(TPG, "com.apple.trackpad.scaling", 'f', v / 100.0); break;
	case TP_CLICK: tpPrefSet(TPD, "FirstClickThreshold", 'i', v); tpPrefSet(TPD, "SecondClickThreshold", 'i', v); break;
	case TP_FORCE: tpPrefSet(TPG, "com.apple.trackpad.forceClick", 'b', v); tpPrefSet(TPD, "ForceSuppressed", 'b', !v); break;
	case TP_LOOKUP: tpPrefSet(TPD, "TrackpadThreeFingerTapGesture", 'i', v ? 2 : 0); break;
	case TP_SECOND:
		tpPrefSet(TPD, "TrackpadRightClick", 'b', v == 1);
		tpPrefSet(TPD, "TrackpadCornerSecondaryClick", 'i', v == 2 ? 2 : v == 3 ? 1 : 0);
		break;
	case TP_TAP: tpPrefSet(TPD, "Clicking", 'b', v); break;
	case TP_NATURAL: tpPrefSet(TPG, "com.apple.swipescrolldirection", 'b', v); break;
	case TP_PINCH: tpPrefSet(TPD, "TrackpadPinch", 'b', v); break;
	case TP_SMART: tpPrefSet(TPD, "TrackpadTwoFingerDoubleTapGesture", 'b', v); break;
	case TP_ROTATE: tpPrefSet(TPD, "TrackpadRotate", 'b', v); break;
	case TP_PAGES:
		tpPrefSet(TPG, "AppleEnableSwipeNavigateWithScrolls", 'b', v == 1);
		if (v == 2) {                              /* three fingers for pages: full-screen apps move to four */
			tpPrefSet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 'i', 1);
			tpPrefSet(TPD, "TrackpadFourFingerHorizSwipeGesture", 'i', 2);
		} else if (tpPrefGet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 2) == 1)
			tpPrefSet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 'i', 0);
		break;
	case TP_APPS:
		tpPrefSet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 'i', v == 1 ? 2 : tpPrefGet(TPD, "TrackpadThreeFingerHorizSwipeGesture", 2) == 1 ? 1 : 0);
		tpPrefSet(TPD, "TrackpadFourFingerHorizSwipeGesture", 'i', v == 2 ? 2 : 0);
		break;
	case TP_NC: tpPrefSet(TPD, "TrackpadTwoFingerFromRightEdgeSwipeGesture", 'i', v ? 3 : 0); break;
	case TP_MC:
		tpPrefSet(TPK, "showMissionControlGestureEnabled", 'b', v != 0);
		tpVert(v, tpGet(TP_EXPOSE));
		break;
	case TP_EXPOSE: { int mc = tpGet(TP_MC); tpPrefSet(TPK, "showAppExposeGestureEnabled", 'b', v); tpVert(mc, v); break; }
	case TP_LAUNCH: tpPrefSet(TPK, "showLaunchpadGestureEnabled", 'b', v); tpPinch(v || tpGet(TP_DESKTOP)); break;
	case TP_DESKTOP: tpPrefSet(TPK, "showDesktopGestureEnabled", 'b', v); tpPinch(v || tpGet(TP_LAUNCH)); break;
	case TP_DRAG: tpPrefSet(TPD, "Dragging", 'b', v); break;
	case TP_DRAGLOCK: tpPrefSet(TPD, "DragLock", 'b', v); break;
	case TP_SCROLL2: tpPrefSet(TPD, "TrackpadScroll", 'b', v); break;
	case TP_HSCROLL: tpPrefSet(TPD, "TrackpadHorizScroll", 'b', v); break;
	}
}
static void tpSync(void) {
	for (int m = 0; m < 3; m++)                    /* pv13: the old looks' check boxes */
		for (int k = 0; kTpOld[k].title; k++)
			if (gTpO[m][k])
				uiToggleSet(gTpO[m][k], tpGet(kTpOld[k].row) == kTpOld[k].val);
	for (int m = 0; m < 3; m++)
		for (int i = 0; i < TP_N; i++) {
			id c = gTp[m][i];
			if (!c)
				continue;
			int v = tpGet(i);
			if (kTp[i].ui == 's')
				uiToggleSet(c, v);
			else if (kTp[i].ui == 'l')
				mDouble(c, "setDoubleValue:", (double)v);
			else if (gTp2[m][i]) {                 /* pv11: check box + pop-up of the other choices */
				uiToggleSet(c, v != 0);
				mLong(gTp2[m][i], "selectItemAtIndex:", v > 0 && v < kTp[i].n ? v - 1 : 0);   /* sel-ok: pop-up */
				mBool(gTp2[m][i], "setEnabled:", v != 0);
			} else
				mLong(c, "selectItemAtIndex:", v >= 0 && v < kTp[i].n ? v : 0);   /* sel-ok: pop-up */
		}
}
static void tpRowT(id self, SEL _cmd, id sender) {
	long i = mGetLong(sender, "tag");
	if (i >= 200 && i < 200 + (long)(sizeof(kTpOld) / sizeof(kTpOld[0])) - 1) {   /* pv13: an old-look check box */
		const TpOld *o = &kTpOld[i - 200];
		if (gPreview)
			return;
		int cur = tpGet(o->row);
		tpPut(o->row, uiToggleOn(sender) ? o->val : cur == o->val ? 0 : cur);
		tpSync();
		if (tpInDock(o->row) && tpGet(o->row) != cur)
			runQuiet("/usr/bin/killall Dock 2>/dev/null");
		inpSaid();
		return;
	}
	int pop2 = i >= 100;                           /* pv11: the pop-up beside a check box */
	if (pop2) i -= 100;
	if (i < 0 || i >= TP_N || gPreview)
		return;
	int m = (int)(gU - gUIs);
	int v;
	if (pop2)
		v = (int)mGetLong(sender, "indexOfSelectedItem") + 1;
	else if (kTp[i].ui == 'p' && gTp2[m][i])
		v = uiToggleOn(sender) ? (int)mGetLong(gTp2[m][i], "indexOfSelectedItem") + 1 : 0;
	else
		v = kTp[i].ui == 's' ? uiToggleOn(sender) : kTp[i].ui == 'l' ? (int)(mGetDouble(sender, "doubleValue") + 0.5)
			: (int)mGetLong(sender, "indexOfSelectedItem");
	int was = tpGet((int)i);
	tpPut((int)i, v);
	tpSync();
	if (tpInDock((int)i) && tpGet((int)i) != was)
		runQuiet("/usr/bin/killall Dock 2>/dev/null");
	inpSaid();
}
static id tpCheck(id v, NSRect r, const char *title, long tag) {   /* pv11: a real check box on every OS (10.15-12 look) */
	id b = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", r);
	mLong(b, "setButtonType:", 3);                 /* NSSwitchButton */
	setStr(b, "setTitle:", title);
	m1(b, "setFont:", uiFont(UI_REGULAR));
	m1(b, "setTarget:", gSelf);
	mSel(b, "setAction:", S("tpRowT:"));
	mLong(b, "setTag:", tag);
	m1(v, "addSubview:", b);
	m0(b, "release");
	return keep(b);
}
static void tpPageBuildE2(id v, int page) {        /* pv11 (NATIVE-PANES.md E2): 10.15-12 Trackpad pane: a check box per
	                                                  gesture with its grey line and pop-up under it, Tracking speed slider at the bottom */
	int m = (int)(gU - gUIs);
	CGFloat x = COL_L, y = 10, w = COL_R + COL_W - COL_L;
	for (int i = 0; i < TP_N; i++) {
		if (kTp[i].page != page || kTp[i].ui == 'l')
			continue;
		if (kTp[i].ui == 's' || tpHasOff(i)) {
			gTp[m][i] = tpCheck(v, R(x, y, w / 2, 20), kTp[i].name, i);
			tpTip(gTp[m][i], i);
			y += 22;
			if (kTp[i].ui == 'p') {
				gTp2[m][i] = keep(popup(v, R(x + 18, y, 300, 24), (const char **)kTp[i].items + 1, kTp[i].n - 1, "tpRowT:", 100 + i));
				tpTip(gTp2[m][i], i);
				y += 28;
			} else if (kTp[i].sub) {
				label(v, R(x + 18, y - 2, w / 2, 15), kTp[i].sub, 11.0, 0, uiSecondaryColor(), 0);
				y += 18;
			}
		} else {                                   /* Click: Light / Medium / Firm */
			tpTip(label(v, R(x, y + 4, 120, 17), kTp[i].name, 13.0, 0, uiTextColor(), 0), i);
			gTp[m][i] = keep(popup(v, R(x + 124, y, 160, 24), (const char **)kTp[i].items, kTp[i].n, "tpRowT:", i));
			tpTip(gTp[m][i], i);
			y += 30;
		}
		y += 6;
	}
	if (page == 0) {                               /* Tracking speed, across the bottom as those panes had it */
		y += 8;
		tpTip(label(v, R(x + w / 2 - 100, y, 200, 17), "Tracking speed", 13.0, 0, uiTextColor(), 2), TP_SPEED);
		id sl = keep(mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", R(x + w / 2 - 150, y + 20, 300, 24)));
		mDouble(sl, "setMinValue:", 0.0);
		mDouble(sl, "setMaxValue:", 300.0);
		mLong(sl, "setNumberOfTickMarks:", 10);
		m1(sl, "setTarget:", gSelf);
		mSel(sl, "setAction:", S("tpRowT:"));
		mLong(sl, "setTag:", TP_SPEED);
		m1(v, "addSubview:", sl);
		m0(sl, "release");
		gTp[m][TP_SPEED] = sl;
		tpTip(sl, TP_SPEED);
		label(v, R(x + w / 2 - 150, y + 46, 60, 14), "Slow", 10.0, 0, uiSecondaryColor(), 0);
		label(v, R(x + w / 2 + 90, y + 46, 60, 14), "Fast", 10.0, 0, uiSecondaryColor(), 1);
		y += 66;
	}
	setStr(button(v, R(x + w - 196, y + 6, 200, 26), "Trackpad Preferences\xE2\x80\xA6", "tpSettings:", 0), "setToolTip:",
		"Opens macOS\xE2\x80\x99s own Trackpad preferences.");
	tpSync();
}
static void tpPageBuild(id v, int page) {
	int m = (int)(gU - gUIs);
	if (uiEra() == 2) {                            /* pv11: 10.15-12 look (pv13: 10.7-12, by the previewed macOS too) */
		tpPageBuildE2(v, page);
		return;
	}
	CGFloat wide = COL_R + COL_W - COL_L, x = COL_L, y = 8;
	gCardWide = wide;
	static const char *const title[3] = {"Point & Click", "Scroll & Zoom", "More Gestures"};
	y = section(v, x, y, title[page], MON_ICON_KEY);
	int first = 1;
	for (int i = 0; i < TP_N; i++) {
		if (kTp[i].page != page)
			continue;
		if (!first) {                              /* System Settings' hairline between rows */
			id sep = mRect(m0(C("NSBox"), "alloc"), "initWithFrame:", R(x, y - 3, wide, 1));
			mLong(sep, "setBoxType:", 2);           /* NSBoxSeparator */
			m1(v, "addSubview:", sep);
			m0(sep, "release");
		}
		first = 0;
		CGFloat h = kTp[i].sub ? 40 : 30;
		if (kTp[i].ui == 's') {
			gTp[m][i] = toggle(v, R(x - 2, y + (kTp[i].sub ? 0 : 3), wide + 1, 22), kTp[i].name, "tpRowT:", i);
			if (kTp[i].tip) uiToggleTip(gTp[m][i], kTp[i].tip);
		} else {
			tpTip(label(v, R(x - 2, y + 6, wide - 260, 17), kTp[i].name, 13.0, 0, uiTextColor(), 0), i);
			if (kTp[i].ui == 'l') {
				id sl = keep(mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", R(x + wide - 250, y + 3, 250, 22)));
				mDouble(sl, "setMinValue:", 0.0);
				mDouble(sl, "setMaxValue:", 300.0);
				mLong(sl, "setNumberOfTickMarks:", 10);
				m1(sl, "setTarget:", gSelf);
				mSel(sl, "setAction:", S("tpRowT:"));
				mLong(sl, "setTag:", i);
				m1(v, "addSubview:", sl);
				m0(sl, "release");
				gTp[m][i] = sl;
				tpTip(sl, i);
				label(v, R(x + wide - 250, y + 26, 60, 14), "Slow", 10.0, 0, uiSecondaryColor(), 0);
				label(v, R(x + wide - 60, y + 26, 60, 14), "Fast", 10.0, 0, uiSecondaryColor(), 1);
				h = 44;
			} else {
				gTp[m][i] = keep(popup(v, R(x + wide - 254, y + 3, 256, 24), (const char **)kTp[i].items, kTp[i].n, "tpRowT:", i));
				tpTip(gTp[m][i], i);
			}
		}
		if (kTp[i].sub)
			label(v, R(x - 2, y + 21, wide - 80, 15), kTp[i].sub, 11.0, 0, uiSecondaryColor(), 0);
		y += h;
	}
	y += 2;
	endCard(v, y);
	gCardWide = 0;
	setStr(button(v, R(x + wide - 196, y + 10, 200, 26), "Trackpad Settings\xE2\x80\xA6", "tpSettings:", 0), "setToolTip:",
		"Opens macOS\xE2\x80\x99s own Trackpad settings.");
	tpSync();
}
static void tpPageOld(id v) {                     /* pv13: 10.4-10.6, one page; groups of check boxes left, sliders right */
	int m = (int)(gU - gUIs), era = uiEra() == 0 ? 0 : 1;
	CGFloat x = COL_L, y = 10;
	for (int k = 0; kTpOld[k].title; k++)
		gTpO[m][k] = 0;
	for (int k = 0; kTpOld[k].title; k++) {
		const TpOld *o = &kTpOld[k];
		if (o->era != era || (era == 0 && o->row == TP_SECOND && uiDarwin() < 9))   /* the two-finger tap is 10.5's */
			continue;
		if (o->group) {
			label(v, R(x, y + (y > 10 ? 4 : 0), COL_W, 17), o->group, 13.0, 1, uiTextColor(), 0);
			y += y > 10 ? 22 : 18;
		}
		gTpO[m][k] = tpCheck(v, R(x + 16, y, COL_W + 60, 18), o->title, 200 + k);
		if (o->tip) setStr(gTpO[m][k], "setToolTip:", o->tip);
		y += 20;
	}
	CGFloat xr = COL_R + 84, yr = 10, wr = COL_W - 84;   /* the left column needs its widest check box (10.5's two-finger tap) */
	tpTip(label(v, R(xr, yr, wr, 17), "Tracking Speed", 13.0, 0, uiTextColor(), 0), TP_SPEED);
	id sl = keep(mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", R(xr, yr + 20, wr, 24)));
	mDouble(sl, "setMinValue:", 0.0);
	mDouble(sl, "setMaxValue:", 300.0);
	mLong(sl, "setNumberOfTickMarks:", 10);
	m1(sl, "setTarget:", gSelf);
	mSel(sl, "setAction:", S("tpRowT:"));
	mLong(sl, "setTag:", TP_SPEED);
	m1(v, "addSubview:", sl);
	m0(sl, "release");
	gTp[m][TP_SPEED] = sl;
	tpTip(sl, TP_SPEED);
	label(v, R(xr, yr + 46, 60, 14), "Slow", 10.0, 0, uiSecondaryColor(), 0);
	label(v, R(xr + wr - 60, yr + 46, 60, 14), "Fast", 10.0, 0, uiSecondaryColor(), 1);
	yr += 76;
	wrapped(v, R(xr, yr, wr, 46), "Double-click and scrolling speed: in Trackpad Preferences.");
	yr += 52;
	setStr(button(v, R(xr - 4, yr, wr + 8, 26), "Trackpad Preferences\xE2\x80\xA6", "tpSettings:", 0), "setToolTip:",
		"Opens macOS\xE2\x80\x99s own Trackpad preferences.");
	tpSync();
}
static void tpPage0(id v) { tpPageBuild(v, 0); }
static void tpPage1(id v) { tpPageBuild(v, 1); }
static void tpPage2(id v) { tpPageBuild(v, 2); }
static void tpDriverPage(id v);
static void tabTrackpad(id v) {
	/* lay2: "Driver" is Debug's word; subTabsN copies the labels, so the arrays need not be static */
	const char *const lab[4] = {"Point & Click", "Scroll & Zoom", "More Gestures", DBG ? "Driver" : "More Options"};
	static void (*const bld[4])(id) = {tpPage0, tpPage1, tpPage2, tpDriverPage};
	static const int scr[4] = {1, 1, 1, 1};
	if (uiEra() <= 1) {                            /* pv13: Tiger to Snow Leopard had one Trackpad page */
		const char *const lo[2] = {"Trackpad", DBG ? "Driver" : "More Options"};
		static void (*const bo[2])(id) = {tpPageOld, tpDriverPage};
		subTabsN(v, 3, 2, lo, bo, scr, "Trackpad settings as that macOS had them, and the trackpad\xE2\x80\x99s own extra settings.");
		return;
	}
	subTabsN(v, 3, 4, lab, bld, scr, "Pages of trackpad settings. Those that match macOS\xE2\x80\x99s own are used from the next login.");
}
static void tpDriverPage(id v) {                  /* pv9: Trackpad > Driver (the trackpad driver's own settings) */
	xinFind();
	CGFloat y = section(v, COL_L, 6, "Trackpad", MON_ICON_KEY);
	y = rowAt(v, COL_L, y, "Trackpad", &gU->tpV[0], 110);
	setStr(gU->tpV[0], "setToolTip:", "Whether the laptop has found its trackpad.");
	y = rowAt(v, COL_L, y, "Gestures", &gU->tpV[1], 110);
	setStr(gU->tpV[1], "setToolTip:", "Whether multi-finger gestures work, or only pointing and clicking.");
	endCard(v, y + 2);
	y += 2;
	CGFloat yl = y;
	y = section(v, COL_R, 6, DBG ? "Driver" : "More Options", MON_ICON_KEY);   /* lay2 */
	CGFloat y0 = y;
	y = xinRows(v, COL_R, y, 't');
	if (y == y0) {
		wrapL(label(v, R(COL_R - 2, y + 2, COL_W, 34), DBG ? "The trackpad driver (VoodooPS2) shows no settings here." : "No extra trackpad options on this laptop.", 11.0, 0,
			uiSecondaryColor(), 0));
		y += 38;
	} else {
		setStr(button(v, R(COL_R - 4, y + 2, 150, 26), "Reset Trackpad", "xinReset:", 't'), "setToolTip:",
			"Puts these back to the trackpad driver\xE2\x80\x99s own settings.");
		y += 32;
	}
	endCard(v, y);
	if (yl > y) y = yl;
	CGFloat ya = y + 10 > CONT_H - SUB_TOP - 40 ? y + 10 : CONT_H - SUB_TOP - 40;
	setStr(button(v, R(COL_R + COL_W - 118, ya, 120, 26), "Advanced\xE2\x80\xA6", "tpAdv:", 0), "setToolTip:",
		"The trackpad\xE2\x80\x99s driver, and where its extra options are.");
	tpRead();
	xinSync();
}

/* pv8 (owner 17 Dec): which driver runs the touchscreen,
   the settings it publishes, and the way to change it (Install XPS EFI's Touchscreen pop-up, XPSSMC_TOUCH). */
static id gTsV[3][3];
static int tsFind(char *conn, size_t n) {          /* 2 VoodooI2C, 1 macOS's own (HID digitizer), 0 none */
	xinFind();
	gTsHid = 0;
	int kind = gTsCls ? 2 : 0;
	snprintf(conn, n, "%s", DASH);
	io_iterator_t it = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOHIDDevice"), &it) == KERN_SUCCESS) {
		io_object_t e;
		while ((e = IOIteratorNext(it))) {
			long long pg = 0, us = 0;
			pg = regNum(e, "PrimaryUsagePage", 0);
			us = regNum(e, "PrimaryUsage", 0);
			if (pg == 0x0D && us == 0x04) {               /* Digitizer page, Touch Screen usage */
				char tr[32] = "";
				regStr(e, "Transport", tr, sizeof(tr));
				snprintf(conn, n, "%s", tr[0] ? tr : "Built in");
				if (!kind) kind = 1;
				gTsHid = 1;                        /* tch2: Touch Assist listens to this device */
			}
			IOObjectRelease(e);
		}
		IOObjectRelease(it);
	}
	return kind;
}
static void tabTouch(id v) {
	int m = (int)(gU - gUIs);
	char conn[40];
	int k = tsFind(conn, sizeof(conn));
	static const char *const kTsRow[3] = {"Touchscreen", "Driver", "Connection"};
	static const char *const kTsTip[3] = {"Whether the laptop has found its touchscreen.",
		"How the touchscreen is run: with gestures, or with touch as a plain click.",
		"How the touchscreen is connected inside the laptop."};
	CGFloat y = section(v, COL_L, 6, "Touchscreen", MON_ICON_KEY);
	for (int i = 0; i < (DBG ? 3 : 2); i++) {         /* lay2: outside Debug "Gestures" says what the driver gives; no bus row */
		y = rowAt(v, COL_L, y, !DBG && i == 1 ? "Gestures" : kTsRow[i], &gTsV[m][i], 110);
		setStr(gTsV[m][i], "setToolTip:", kTsTip[i]);
	}
	setStr(gTsV[m][0], "setStringValue:", k ? "Working" : "None found");
	if (DBG)
		setStr(gTsV[m][1], "setStringValue:", k == 2 ? "VoodooI2C, with gestures" : k == 1 ? "macOS\xE2\x80\x99s own (touch is a click)" : DASH);
	else
		setStr(gTsV[m][1], "setStringValue:", k == 2 ? "On, as on a trackpad" : k == 1 ? "Off (a touch is a click)" : DASH);
	if (DBG)
		setStr(gTsV[m][2], "setStringValue:", conn);
	if (!DBG) {                                    /* tch5: Debug has the I2C facts in this space */
		wrapL(label(v, R(COL_L - 2, y + 4, COL_W, 48), k == 2
			? "Taps, scrolling and pinches work as on a trackpad."
			: k == 1 ? "A touch works as a click and drag. Turning gestures on (below) can crash the laptop at wake."
			: "No touchscreen was found on this laptop.",
			11.0, 0, uiSecondaryColor(), 0));
		y += 52;
	}
	y = xsetRow(v, COL_L, y + 2, 1);
	endCard(v, y);
	if (DBG) {                                     /* pv15 (voodoo study P1/P8): read-only I2C facts, no writes to the I2C stack */
		static const char *const cls[2] = {"VoodooI2CDeviceNub", "VoodooI2CHIDDevice"};
		static const char *const key[5] = {"Interrupt Mode", "i2cAddress", "sclHz", "Digitizer", "SupportsInk"};
		char val[5][64];
		for (int i = 0; i < 5; i++) snprintf(val[i], sizeof(val[i]), "%s", DASH);
		for (int c = 0; c < 2; c++) {
			io_iterator_t it = 0;
			if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching(cls[c]), &it) || !it)
				continue;
			io_object_t o;
			while ((o = IOIteratorNext(it))) {
				for (int i = 0; i < 5; i++) {
					char t[64];
					long long n;
					if (strcmp(val[i], DASH))
						continue;
					if (regStr(o, key[i], t, sizeof(t)))
						snprintf(val[i], sizeof(val[i]), "%s", t);
					else if ((n = regNum(o, key[i], -1)) >= 0)
						snprintf(val[i], sizeof(val[i]), i == 1 ? "0x%llx" : i == 2 ? "%lld Hz" : i >= 3 ? (n ? "Yes" : "No") : "%lld", n);
				}
				IOObjectRelease(o);
			}
			IOObjectRelease(it);
		}
		y = section(v, COL_L, y + 10, "I2C facts", MON_ICON_KEY);
		for (int i = 0; i < 3; i++) {              /* tch5: five facts in three rows, the driver's settings come below */
			static const char *const nm[3] = {"Interrupt", "Address, speed", "Digitizer, pen"};
			static const char *const nt[3] = {"The touchscreen\xE2\x80\x99s Interrupt Mode, as VoodooI2C reports it.",
				"The touchscreen\xE2\x80\x99s I2C address and bus speed (i2cAddress, sclHz).",
				"Whether it reports as a digitizer and takes a pen (Digitizer, SupportsInk)."};
			char t[140];
			id f = 0;
			if (i) snprintf(t, sizeof(t), "%s, %s", val[i * 2 - 1], val[i * 2]);
			else snprintf(t, sizeof(t), "%s", val[0]);
			y = rowAt(v, COL_L, y, nm[i], &f, 110);
			setStr(f, "setStringValue:", t);
			setStr(f, "setToolTip:", nt[i]);
		}
		endCard(v, y);
	}
	y = section(v, COL_L, y + 10, DBG ? "Driver" : "More Options", MON_ICON_KEY);   /* lay2 */
	CGFloat y0 = y;
	y = xinRows(v, COL_L, y, 's');
	if (y == y0) {
		wrapL(label(v, R(COL_L - 2, y + 1, COL_W, 17), !DBG ? (k == 2 ? "No extra touchscreen options." : "More options show here once gestures are on.") :
			k == 2 ? "VoodooI2C has no touchscreen settings."
			: "Settings show here once VoodooI2C is in use.", 11.0, 0, uiSecondaryColor(), 0));
		y += 20;                                   /* xsym1: one line, the card sized to it */
	} else {
		setStr(button(v, R(COL_L - 4, y + 2, 170, 26), "Reset These Options", "xinReset:", 's'), "setToolTip:",
			"Puts these back to the driver\xE2\x80\x99s own settings.");
		y += 32;
	}
	endCard(v, y);
	touchMore(v, y, touchCard(v, COL_R, 6, 1));   /* tch9; tch2: Touch Assist (the menu app's tch1) */
	xinSync();
}

/* pv13: when Debug's preview changes the macOS era, the era-shaped pages are built again (Input > Trackpad,
   Devices > Displays); everything else follows the previewed values as before */
static void pageRebuild(int m, int g, int p, void (*b)(id), int scr) {
	id pg = p < SUB_MAX ? gSub[m][g].page[p] : 0;
	if (!pg || !gSub[m][g].built[p])               /* pv26: not built yet: it is built fresh when shown */
		return;
	id subs = m0(m0(pg, "subviews"), "copy");
	long n = mGetLong(subs, "count");
	for (long i = 0; i < n; i++)
		m0(mIdx(subs, "objectAtIndex:", i), "removeFromSuperview");
	m0(subs, "release");
	subPage(pg, b, scr);
}
static void tabDisplays(id v);
static void eraRefresh(void) {
	int e = uiDarwin();                            /* ddc1i (R3): the icons follow the macOS, not only the era */
	if (e == gEraBuilt)
		return;
	PaneUI *keepU = gU;
	for (int m = 0; m < 3; m++) {
		gU = &gUIs[m];                             /* pageRebuild skips pages not made yet */
		pageRebuild(m, 0, 1, tabTrackpad, 0);
		pageRebuild(m, 1, 3, tabDisplays, 1);
	}
	gU = keepU;
	gEraBuilt = e;
}
static void tabInput(id v) {                      /* pv8: + Touchscreen */
	static const char *const lab[3] = {"Keyboard", "Trackpad", "Touchscreen"};
	static void (*const bld[3])(id) = {tabKeyboard, tabTrackpad, tabTouch};
	static const int scr[3] = {0, 0, 1};               /* pv9: Trackpad's own pages scroll; tch2: Touchscreen scrolls if it must */
	subTabsN(v, 0, 3, lab, bld, scr, "Choose which part of the laptop to set up here.");
}
static void tabCamera(id v);                     /* pv10: xps_more.inc */
static void tabStorage(id v);
static void tabPortsN(id v) {                    /* pv8: Devices = Thunderbolt, SD Card, USB, Displays; pv10: + Camera */
	static const char *const lab[5] = {"Thunderbolt", "SD Card", "USB", "Displays", "Camera"};
	static void (*const bld[5])(id) = {tabTB, tabSD, tabUSB, tabDisplays, tabCamera};
	static const int scr[5] = {1, 1, 1, 1, 1};
	subTabsN(v, 1, 5, lab, bld, scr, "The USB-C (Thunderbolt) port, the SD card reader, the USB ports, the screens or the camera.");
}
static void tabGfx(id v);
static void tabSystemN(id v) {
	static const char *const lab[4] = {"This Laptop", "Storage", "BIOS", "Graphics"};   /* pv10: + Storage; pv19: + Graphics (Debug) */
	static void (*const bld[4])(id) = {tabSystem, tabStorage, tabBiosPage, tabGfx};
	static const int scr[4] = {1, 1, 0, 1};
	/* the BIOS page stays in every view: owner 16 Dec */
	subTabsN(v, 2, DBG ? 4 : 3, lab, bld, scr, DBG ? "This laptop\xE2\x80\x99s hardware and tools, its disks, its BIOS settings or its graphics." :
		"This laptop\xE2\x80\x99s hardware and tools, its disks or its BIOS settings.");
}
