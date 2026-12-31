/* addons1 (30 Dec 2026; owner, 27 Dec
   ): "Add-ons…" beside the Processor pop-up (Advanced view) opens a sheet with one
   switch per add-on by another author. Each is off until it is switched on here.
   The three drivers go to install-xps-efi.command as XPSSMC_EPP / XPSSMC_BTU / XPSSMC_IOHDA = on | off, the program to
   install-xps-extras.command as the words cstate / cstate-off. Nothing is passed until the sheet has
   been used, and then only for a switch that differs from what the laptop has, so an install without it leaves all four as
   they are. What a driver add-on pushes aside, and what comes back when it goes off, is in install-xps-efi.command
   (addons1).
   30 Dec, later: two more rows of the same kind. btw = IntelBTWakeFix (XPSSMC_BTW; never together with IntelBTUnified, which
   switches it off here and in the script) and batpct = the real battery percentage (XPSSMC_BATPCT, our own, no driver).
   30 Dec, rc6fix1: rc6 = XPSRC6Fix (XPSSMC_RC6, our own driver; the script switches it on once by itself).
   31 Dec, rc6proven1: the rc6 row says it is proven on the laptop; the sheet's first line no longer says "not tried".
   31 Dec, def31: btw comes on once by itself too (the script, mark "btwdefault 1231"); its note says what the logs showed.
   31 Dec, btuoff1 (owner's card): the btu row and its AirPods row are gone; the script
   switches IntelBTUnified off where it is on.
   31 Dec, eppoff1: epp no longer comes on by itself; the script switches it off once (mark "eppoff 1231"). Its note says why.
   31 Dec, tbwake1: tbw = XPSTBWake (XPSSMC_TBW, our own driver). Ships off; nothing switches it on but this row.
   31 Dec, tbwake2: XPSTBWake 1.0.1 (1.0.0 never hooked Apple's driver on the laptop); title and note say so.
   31 Dec, def31c (owner): the sheet and its button are called Add-ons; the rows that come
   on by themselves are first, the one that went off again is last. Nothing else changes.
   No action of its own: the Wi-Fi sheet's wxOpen:, wxChanged: and wxDone: pass on what comes from these controls (aoMine).
   Needs gPayload, gWin, gView, gCpu, gBt, gTarget, wxText, wxSwitch, wxPicked, wcIntel, instDarwin. */
typedef struct { const char *id, *lab, *note, *file; int kind, on, was, avail; id sw, tx, nt; } AoRow;   /* kind 0: driver, 1: program, 2: the Bluetooth box's own switch */
static AoRow gAo[] = {
	{"rc6", "Graphics deep idle after sleep (XPSRC6Fix 1.0.0)",
	 "Now and then the graphics chip stops idling deeply after a wake and uses about 5 W more until a restart. With this on "
	 "the deep idle returns after the next sleep, and a false alarm no longer ends it. macOS 15 and 26. Ours. Proven on "
	 "this laptop on 31 Dec: it caught a false alarm.", "kexts/addons/XPSRC6Fix.kext", 0},
	{"btw", "Bluetooth back sooner after sleep (IntelBTWakeFix 0.4.0)",
	 "After a wake Bluetooth waits up to 5 seconds for the card instead of giving up for 15 seconds or more. macOS 26 only. "
	 "On this laptop Bluetooth and the AirPods came back after both sleeps logged with it on 31 Dec. With the AirDrop driver "
	 "it comes on once by itself.",
	 "kexts/addons/IntelBTWakeFix.kext", 0},
	{"batpct", "Real battery percentage",
	 "Like a MacBook, macOS shows the battery a little fuller than it is: 100 % at 95 %, 52 % at 50 %. With this on it shows "
	 "the charge as it is, and 100 % only when really full. Ours, with no driver added. If the battery is missing from the "
	 "menu bar after the restart, switch it off again.", "kexts/cpu/performance/Info-real.plist", 0},
	{"tbw", "Screen back sooner after sleep (XPSTBWake 1.0.1)",
	 "At every wake Apple's Thunderbolt driver waits a full second, also with nothing plugged in, and the screen waits "
	 "with it. With this on and nothing plugged in at sleep, the wait ends as soon as the Thunderbolt chip is ready. "
	 "macOS 15 and 26. Ours. 1.0.0 did nothing here, 1.0.1 has not run here yet: restart, then sleep and wake a few times.",
	 "kexts/addons/XPSTBWake.kext", 0},
	{"iohda", "Another sound driver (IOAudioHDA 2.0.1)",
	 "Stands in for AppleALC and SimpleHDA on macOS 10.15 and later; they come back when this is off. The headset "
	 "microphone, its buttons and fuller bass on the built-in speakers work with it. It has run on this laptop since 31 Dec; "
	 "the bass has not yet. If there is no sound, switch it off again.", "kexts/addons/IOAudioHDA.kext", 0},
	{"cstate", "C-State Analyzer (a program, 0.8.1)",
	 "Puts C-State Analyzer Viewer in Applications. It shows how deeply the processor sleeps and what keeps waking it. "
	 "Nothing goes into the EFI. Each capture asks for an administrator password.", "extras/addons/CState_Analyzer_V0_8_1.release.zip", 1},
	{"epp", "Processor power by power source (IntelSpeedShiftEPP 2.0.0)",
	 "Every 15 seconds it sets how eagerly the processor speeds up: your Processor choice on the charger, power saving on "
	 "battery, more under 20 %. On this laptop macOS wrote its own value back within seconds on battery (logs of 31 Dec), so it is off "
	 "again; for battery saving use Low Power Mode in System Settings, Battery. macOS 13 and later. It has no licence, "
	 "so it is in your own builds only.", "kexts/addons/IntelSpeedShiftEPP.kext", 0},
};
#define AO_N ((int)(sizeof(gAo) / sizeof(gAo[0])))
#define AO_W 560
static int gAoUsed;
static id gAoSheet, gAoView, gAoScroll, gAoDoc, gAoDone;

static AoRow *aoRow(const char *id) {
	for (int i = 0; i < AO_N; i++)
		if (!strcmp(gAo[i].id, id)) return &gAo[i];
	return &gAo[0];
}
static const char *aoVar(const char *id) {         /* the row's XPSSMC_ name for install-xps-efi.command */
	return !strcmp(id, "epp") ? "EPP" : !strcmp(id, "btw") ? "BTW" : !strcmp(id, "rc6") ? "RC6" : !strcmp(id, "tbw") ? "TBW" : !strcmp(id, "iohda") ? "IOHDA" : "BATPCT";
}
static int aoMine(id s) {                          /* 1 = one of this sheet's controls */
	if (s && (s == gAoBtn || s == gAoDone)) return 1;
	for (int i = 0; s && i < AO_N; i++)
		if (s == gAo[i].sw) return 1;
	return 0;
}
static void aoNow(void) {                          /* what the laptop has: install-xps-efi's "addon" lines, the program itself */
	char l[900];
	for (int i = 0; i < AO_N; i++)
		gAo[i].was = 0;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (f) {
		while (fgets(l, sizeof(l), f))
			for (int i = 0; i < AO_N; i++) {
				char k[40];
				snprintf(k, sizeof(k), "addon\t%s\ton", gAo[i].id);
				if (gAo[i].kind == 0 && !strncmp(l, k, strlen(k))) gAo[i].was = 1;
			}
		fclose(f);
	}
	for (int i = 0; i < AO_N; i++) {
		AoRow *r = &gAo[i];
		if (!strcmp(r->id, "cstate"))
			r->was = access("/Applications/C-State Analyzer Viewer.app", 0) == 0 && access("/Library/Application Support/XPSSMC/addon-cstate.txt", 0) == 0;
		if (!gAoUsed) r->on = r->was;
	}
}
static void aoAvail(void) {                        /* each row usable or not, and why not, in front of its note */
	char card[16], mode[16];
	wxPicked(card, sizeof(card), mode, sizeof(mode));
	for (int i = 0; i < AO_N; i++) {
		AoRow *r = &gAo[i];
		char p[1300], why[200] = "", t[700];
		snprintf(p, sizeof(p), "%s/%s", gPayload, r->file);
		if (r->kind != 2 && access(p, 0) != 0)
			snprintf(why, sizeof(why), "Not in this copy of the installer.");
		else if (!strcmp(r->id, "btw") && instDarwin() != 25)
			snprintf(why, sizeof(why), "Needs macOS 26.");
		else if (!strcmp(r->id, "btw") && ((card[0] && !wcIntel(card)) || (strcmp(mode, "standard") && strcmp(mode, "airdrop"))))
			snprintf(why, sizeof(why), "Needs an Intel card with the Standard or AirDrop driver.");
		else if (!strcmp(r->id, "epp") && instDarwin() < 22)
			snprintf(why, sizeof(why), "Needs macOS 13 or later.");
		else if ((!strcmp(r->id, "rc6") || !strcmp(r->id, "tbw")) && instDarwin() < 24)
			snprintf(why, sizeof(why), "Needs macOS 15 or later.");
		else if (!strcmp(r->id, "cstate") && instDarwin() < 22)
			snprintf(why, sizeof(why), "Needs macOS 13 or later.");
		r->avail = !why[0] || r->was;                  /* one that is on can always be switched off */
		if (!r->avail) r->on = 0;
		snprintf(t, sizeof(t), "%s%s%s", why, why[0] ? " " : "", r->note);
		if (r->nt) m1(r->nt, "setStringValue:", ns(t));
	}
}
static void aoLayout(void) {                       /* header, scrolling rows, Done; never taller than the window */
	aoAvail();
	CGFloat cap = ui_rect(m0(gWin, "contentView"), "frame").size.height - 24, dw = AO_W - 16, y = 4;
	for (int i = 0; i < AO_N; i++) {
		AoRow *r = &gAo[i];
		CGFloat x = r->kind == 2 ? 44 : 20;            /* the AirPods row sits under the Bluetooth driver */
		mLong(r->sw, "setState:", r->kind == 2 ? (gBt ? mGetLong(gBt, "state") : 0) : r->on);
		mBool(r->sw, "setEnabled:", r->avail);
		m1(r->tx, "setTextColor:", r->avail ? grey(0.1) : grey(0.7));
		NSRect sf = ui_rect(r->sw, "frame");
		ui_setFrame(r->sw, R(x, y + (20 - sf.size.height) / 2, sf.size.width, sf.size.height));
		ui_setFrame(r->tx, R(x + 50, y + 1, dw - x - 70, 17));
		mBool(m0(r->nt, "cell"), "setWraps:", 1);
		mLong(m0(r->nt, "cell"), "setLineBreakMode:", 0);
		ui_setFrame(r->nt, R(x + 50, y + 19, dw - x - 70, 30));
		m0(r->nt, "sizeToFit");
		NSRect nr = ui_rect(r->nt, "frame");
		if (nr.size.width > dw - x - 70) { nr.size.width = dw - x - 70; ui_setFrame(r->nt, nr); }
		y += 22 + (nr.size.height > 14 ? nr.size.height : 14) + 10;
	}
	CGFloat rows = y, head = 76, foot = 6 + 28 + 16, sh = rows;
	if (head + sh + foot > cap && cap > 200) sh = cap - head - foot;
	if (sh < 80) sh = 80;
	ui_setFrame(gAoDoc, R(0, 0, dw, rows));
	ui_setFrame(gAoScroll, R(0, head, AO_W, sh));
	y = head + sh + 6;
	ui_setFrame(gAoDone, R(AO_W - 20 - 90, y, 90, 28));
	y += 28 + 16;
	((void (*)(id, SEL, NSPoint))objc_msgSend)(gAoDoc, S("scrollPoint:"), (NSPoint){0, 0});
	NSRect fr = ui_rect(gAoSheet, "frame");
	CGFloat dh = y - ui_rect(gAoView, "frame").size.height;
	fr.size.height += dh;
	fr.origin.y -= dh;
	((void (*)(id, SEL, NSRect, BOOL, BOOL))objc_msgSend)(gAoSheet, S("setFrame:display:animate:"), fr, 1,
		((signed char (*)(id, SEL))objc_msgSend)(m0(C("NSWorkspace"), "sharedWorkspace"),
		S("accessibilityDisplayShouldReduceMotion")) ? 0 : 1);
}
static void aoRead(void) {                         /* switches -> rows; the AirPods row is the Bluetooth box */
	for (int i = 0; i < AO_N; i++) {
		AoRow *r = &gAo[i];
		if (!r->sw) continue;
		if (r->kind == 2) { if (gBt) mLong(gBt, "setState:", mGetLong(r->sw, "state") != 0); }
		else r->on = mGetLong(r->sw, "state") != 0;
	}
	gAoUsed = 1;
	int a0 = aoRow("btw")->avail;                  /* one switch can take another with it (IntelBTUnified, IntelBTWakeFix) */
	aoAvail();
	if (gAoSheet && a0 != aoRow("btw")->avail)
		aoLayout();                                /* its note got longer or shorter */
}
static void aoDone(void) {
	aoRead();
	m1(gWin, "endSheet:", gAoSheet);
	m1(gAoSheet, "orderOut:", 0);
}
static void aoOpen(void) {
	if (!gAoSheet) {
		gAoSheet = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSPanel"), "alloc"),
			S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, AO_W, 400), 1, 2, 0);
		gAoView = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, AO_W, 400));
		mLong(gAoView, "setAutoresizingMask:", 2 | 16);
		m1(gAoSheet, "setContentView:", gAoView);
		m0(gAoView, "release");
		m1(wxText(gAoView, R(20, 18, AO_W - 40, 17), "Add-ons", 0, 0), "setFont:", font(13.0, 1));
		wxText(gAoView, R(20, 38, AO_W - 40, 32), "Graphics idle, battery percentage and Bluetooth after sleep come on once, the rest stay off. "
			"Switching one off brings back what it replaced. Restart after installing.", 1, 1);
		gAoScroll = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", R(0, 76, AO_W, 300));
		mBool(gAoScroll, "setHasVerticalScroller:", 1);
		mBool(gAoScroll, "setAutohidesScrollers:", 1);
		mBool(gAoScroll, "setDrawsBackground:", 0);
		mLong(gAoScroll, "setBorderType:", 0);
		gAoDoc = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, AO_W - 16, 300));
		m1(gAoScroll, "setDocumentView:", gAoDoc);
		m0(gAoDoc, "release");
		m1(gAoView, "addSubview:", gAoScroll);
		m0(gAoScroll, "release");
		for (int i = 0; i < AO_N; i++) {
			AoRow *r = &gAo[i];
			r->sw = wxSwitch(gAoDoc, R(20, 0, 40, 20));
			r->tx = wxText(gAoDoc, R(70, 0, 300, 17), r->lab, 0, 0);
			r->nt = wxText(gAoDoc, R(70, 0, 300, 30), r->note, 1, 1);
		}
		gAoDone = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(0, 0, 90, 28));
		m1(gAoDone, "setTitle:", ns("Done"));
		mLong(gAoDone, "setBezelStyle:", 1);
		m1(gAoDone, "setKeyEquivalent:", ns("\r"));
		m1(gAoDone, "setTarget:", gTarget);
		mSel(gAoDone, "setAction:", S("wxDone:"));
		m1(gAoView, "addSubview:", gAoDone);
		m0(gAoDone, "release");
	}
	aoNow();
	aoLayout();
	((void (*)(id, SEL, id, id))objc_msgSend)(gWin, S("beginSheet:completionHandler:"), gAoSheet, (id)0);
}
static void aoEnv(char *out, size_t n) {           /* " XPSSMC_EPP=on ...": only what the sheet changed */
	if (!gAoUsed) return;
	aoNow();                                       /* what the laptop has now: a second install passes nothing twice */
	for (int i = 0; i < AO_N; i++) {
		AoRow *r = &gAo[i];
		if (r->kind != 0) continue;
		if (r->on != r->was && strlen(out) + 22 < n)
			snprintf(out + strlen(out), n - strlen(out), " XPSSMC_%s=%s", aoVar(r->id), r->on ? "on" : "off");
	}
}
static void aoWords(char *out, size_t n) {         /* "cstate " or "cstate-off " for install-xps-extras.command, or nothing */
	out[0] = 0;
	if (!gAoUsed) return;
	aoNow();
	for (int i = 0; i < AO_N; i++) {
		AoRow *r = &gAo[i];
		if (r->kind == 1 && r->on != r->was && strlen(out) + 14 < n)
			snprintf(out + strlen(out), n - strlen(out), "%s%s ", r->id, r->on ? "" : "-off");
	}
}
/* the button beside the Processor pop-up (on the same row: the window is already as tall as 1280 x 800 allows) */
static void aoPlace(void) {                        /* again whenever the Processor pop-up changes its width */
	if (!gAoBtn || !gCpu) return;
	NSRect b = ui_rect(gCpu, "frame"), r = ui_rect(gAoBtn, "frame");
	if (b.origin.x + b.size.width + 8 + r.size.width > W - 20) {   /* no room: the pop-up gives way */
		b.size.width = W - 20 - 8 - r.size.width - b.origin.x;
		ui_setFrame(gCpu, b);
	}
	r.origin.x = b.origin.x + b.size.width + 8;
	r.origin.y = b.origin.y;
	ui_setFrame(gAoBtn, r);
}
static void aoAddButton(void) {
	NSRect b = ui_rect(gCpu, "frame");
	gAoBtn = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(b.origin.x + b.size.width + 8, b.origin.y, 120, 22));
	m1(gAoBtn, "setTitle:", ns("Add-ons\xE2\x80\xA6"));
	mLong(gAoBtn, "setBezelStyle:", 1);
	mLong(m0(gAoBtn, "cell"), "setControlSize:", 1);
	m1(gAoBtn, "setFont:", font(11.0, 0));
	m0(gAoBtn, "sizeToFit");
	m1(gAoBtn, "setTarget:", gTarget);
	mSel(gAoBtn, "setAction:", S("wxOpen:"));
	m1(gAoBtn, "setToolTip:", ns("Extras for testing, most made by other people: processor power saving, the graphics idle fix, "
		"other Bluetooth and sound drivers, C-State Analyzer and the real battery percentage."));
	m1(gView, "addSubview:", gAoBtn);
	m0(gAoBtn, "release");
	aoPlace();
}
