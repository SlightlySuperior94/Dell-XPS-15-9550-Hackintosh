/* xapps1 (31 Dec 2026; owner 30 Dec: the pane's Extra Apps & Tools button
   ): Install XPS EFI's own Extra Apps & Tools sheet, from Install Acer EFI's (xapps7h2, state14).
   payload/extras/install-extra-apps.command (else the installed copy) says what there is: --list, as the user, by a
   background shell into a private folder; tick: picks the answer up, no timer of its own. One switch per item in two
   columns under each group's title, one per macOS found when there is more than one. Install runs --install IDS
   --targets PATHS as root through runRoot (one password); tick: reads the run's @@ lines through resLine (gState 9).
   The pane asks for the sheet with OpenExtraApps = now in org.xpssmc.installer: read when the app becomes active,
   cleared at once, good for 2 minutes. Nothing keeps the laptop awake; the bar moves only while the list or a run goes. */
#define XA_LIB "/Library/Application Support/Acer5920G/EFI-Installer/Extras"
#define XA_W 720
#define XA_COL 324                                 /* one column of rows */
#define XA_RH 40                                   /* a row: the switch and the name, the grey line under them */
#define MAXXI 64
#define MAXXG 8
#define MAXXT 8
static struct { char id[24], name[80], ver[40], note[200], res[300]; int g, def, hand, n[4]; } gXi[MAXXI];   /* n: installed, skipped, failed, ready */
static struct { char id[16], title[48]; } gXg[MAXXG];
static struct { char path[300], ver[24], st[80]; struct { char st, have[44], our[44]; } in[MAXXI]; } gXt[MAXXT];
static int gNXi, gNXg, gNXt, gXaState, gXaStep, gXaSteps, gXaN[4], gXaHad, gXaRan, gXaWas, gXaLoading, gXaWant;
static double gXaWantAt;
static char gXaDir[64], gXaScr[1100], gXaWhy[300];
static id gXaSheet, gXaView, gXaScroll, gXaDoc, gXaHead[MAXXG], gXaSw[MAXXI], gXaTx[MAXXI], gXaNt[MAXXI], gXaTHead, gXaTSw[MAXXT],
	gXaTTx[MAXXT], gXaStat, gXaBar, gXaB[3];   /* gXaB: Show Log, Close, Install */

static int xaOn(id sw) { return sw && mGetLong(sw, "state") != 0; }
static int xaScript(void) {                        /* gXaScr: the folder that holds the script */
	char p[1200];
	snprintf(gXaScr, sizeof(gXaScr), "%s/extras", gPayload);
	snprintf(p, sizeof(p), "%s/install-extra-apps.command", gXaScr);
	if (access(p, 0) == 0) return 1;
	snprintf(gXaScr, sizeof(gXaScr), "%s", XA_LIB);
	return access(XA_LIB "/install-extra-apps.command", 0) == 0;
}
static int xaSplit(char *s, char **f, int max) {   /* '|'-separated fields, in place */
	int n = 0;
	s[strcspn(s, "\r\n")] = 0;
	f[n++] = s;
	for (char *p = s; *p && n < max; p++)
		if (*p == '|') { *p = 0; f[n++] = p + 1; }
	return n;
}
static int xaIdOk(const char *s) {                 /* the ids go on the root command line: letters, digits, - and _ */
	if (!*s || strlen(s) >= sizeof(gXi[0].id)) return 0;
	for (; *s; s++)
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '-' || *s == '_')) return 0;
	return 1;
}
static void xaCurly(char *s, size_t n) {           /* the catalog's straight apostrophes */
	char t[400];
	size_t k = 0;
	for (const char *p = s; *p && k + 4 < sizeof(t); p++)
		if (*p == '\'') { memcpy(t + k, "\xE2\x80\x99", 3); k += 3; } else t[k++] = *p;
	t[k] = 0;
	snprintf(s, n, "%s", t);
}
static void xaSys(int t, char *o, size_t n) {      /* "macOS 15.6 on Sequoia", "macOS 26.1 (this system)" */
	const char *v = gXt[t].ver, *b = gXt[t].path;
	int a = atoi(v), m = strchr(v, '.') ? atoi(strchr(v, '.') + 1) : 0;
	for (const char *p = b; *p; p++) if (*p == '/' && p[1]) b = p + 1;
	snprintf(o, n, strcmp(gXt[t].path, "/") ? "%s %s on %s" : "%s %s (this system)", a == 10 && m <= 7 ? "Mac OS X" : a == 10 && m <= 11 ? "OS X" : "macOS", v, b);
}
static int xaItem(const char *id) {
	for (int i = 0; i < gNXi; i++) if (!strcmp(gXi[i].id, id)) return i;
	return -1;
}
static const char *xaName(const char *id) { int i = xaItem(id); return i >= 0 ? gXi[i].name : id; }
static void xaWhere(const char *path, char *o, size_t n) {
	for (int t = 0; t < gNXt; t++) if (!strcmp(gXt[t].path, path)) { xaSys(t, o, n); return; }
	snprintf(o, n, "%s", path);
}
static int xaGroup(const char *id, const char *title) {   /* the group of that id, made when it is new */
	int g = 0;
	while (g < gNXg && strcmp(gXg[g].id, id)) g++;
	if (g >= MAXXG) return MAXXG - 1;
	if (g == gNXg) {
		gNXg++;
		snprintf(gXg[g].id, sizeof(gXg[0].id), "%s", id);
		snprintf(gXg[g].title, sizeof(gXg[0].title), "%s", id);
	}
	if (title && title[0]) snprintf(gXg[g].title, sizeof(gXg[0].title), "%s", title);
	return g;
}
static int xaUsable(int t) { return !strcmp(gXt[t].st, "ok") && !strchr(gXt[t].path, ','); }   /* --targets is a comma list */
static int xaPicked1(int t) { return xaUsable(t) && (gNXt == 1 || xaOn(gXaTSw[t])); }
static void xaBar(double v, int busy) {
	mBool(gXaBar, "setHidden:", !busy && v <= 0);
	mBool(gXaBar, "setIndeterminate:", busy);
	if (busy) m1(gXaBar, "startAnimation:", (id)0);
	else { m1(gXaBar, "stopAnimation:", (id)0); mDouble(gXaBar, "setDoubleValue:", v); }
}
/* how an item stands on the ticked systems (none ticked: on all): how many have a build of it, miss it, have it, have an
   older one; h: that in words, for the grey line */
static int xaStand(int i, int *miss, int *cur, int *old, char *h, size_t hn) {
	int any = 0, n = 0, q = 0, last = 0, c[3] = {0, 0, 0};
	for (int t = 0; t < gNXt; t++) any |= xaPicked1(t);
	h[0] = 0;
	for (int t = 0; t < gNXt; t++) {
		char s = gXt[t].in[i].st;
		if (!s || !xaUsable(t) || (any && !xaPicked1(t))) continue;
		n++;
		c[s == 'm' ? 2 : s == 'o' ? 1 : 0]++;
		q += s == 'q';
		last = t;
	}
	*cur = c[0], *old = c[1], *miss = c[2];
	if (!n || c[2] == n) return n;
	if (n == 1 && q) snprintf(h, hn, "Installs itself when that macOS next starts");
	else if (n == 1 && c[0]) snprintf(h, hn, "Installed%s%s", gXt[last].in[i].have[0] ? " " : "", gXt[last].in[i].have);
	else if (n == 1) snprintf(h, hn, gXt[last].in[i].have[0] ? "Update: %s to %s" : "Update%s to %s", gXt[last].in[i].have, gXt[last].in[i].our);
	else if (c[0] == n) snprintf(h, hn, n == 2 ? "Installed on both systems" : "Installed on all %d systems", n);
	else {
		snprintf(h, hn, "Installed on %d of %d systems", c[0] + c[1], n);
		if (c[1]) snprintf(h + strlen(h), hn - strlen(h), ", %d older", c[1]);
	}
	return n;
}
static int xaFits(int i) {                         /* listed: it has a build for a ticked system (an older script: for this one) */
	char h[200];
	int m, c, o;
	return gXaState ? xaStand(i, &m, &c, &o, h, sizeof(h)) > 0 : gXi[i].ver[0] && strcmp(gXi[i].ver, "none");
}
static void xaNote(int i) {                        /* the grey line: how it stands, the version, what it is; after a run what happened */
	char t[700], h[200], v[60] = "";
	int m, c, o;
	if (gXaRan && gXi[i].res[0]) {
		setText(gXaNt[i], gXi[i].res);
		m1(gXaNt[i], "setTextColor:", gXi[i].n[2] ? m0(C("NSColor"), "systemRedColor") : grey(gXi[i].n[0] + gXi[i].n[3] ? 0.1 : 0.5));
		m1(gXaNt[i], "setToolTip:", ns(gXi[i].res));
		return;
	}
	xaStand(i, &m, &c, &o, h, sizeof(h));
	if (!h[0] && gXi[i].ver[0] && strcmp(gXi[i].ver, "none"))
		snprintf(v, sizeof(v), "%s", !strcmp(gXi[i].ver, "current") || !strcmp(gXi[i].ver, "latest") ? "Newest version" : gXi[i].ver);
	snprintf(t, sizeof(t), "%s%s%s%s", h, v, (h[0] || v[0]) && gXi[i].note[0] ? " \xC2\xB7 " : "", gXi[i].note);
	setText(gXaNt[i], t);
	m1(gXaNt[i], "setTextColor:", grey(0.5));
	m1(gXaNt[i], "setToolTip:", ns(t));
}
static void xaAuto(void) {                         /* the ticks nobody set by hand: the usual set, less what is already there */
	char h[200];
	int m, c, o;
	for (int i = 0; i < gNXi; i++) {
		if (!gXi[i].hand)
			mLong(gXaSw[i], "setState:", gXi[i].def && (!xaStand(i, &m, &c, &o, h, sizeof(h)) || m > 0));
		xaNote(i);
	}
}
static void xaEnable(void) {
	int run = gState == 9, ni = 0, nt = 0;
	for (int i = 0; i < gNXi; i++) {
		mBool(gXaSw[i], "setEnabled:", !run);
		ni += xaOn(gXaSw[i]) && xaFits(i);
	}
	for (int t = 0; t < gNXt; t++) {
		mBool(gXaTSw[t], "setEnabled:", !run && xaUsable(t));
		nt += xaPicked1(t);
	}
	if (!run && !gXaLoading && gNXi && !gXaRan)
		setText(gXaStat, ni ? "Install asks for your password once. The apps are downloaded and checked first."
			: "Nothing is switched on. What is already installed starts switched off.");
	mBool(gXaB[1], "setEnabled:", !run);
	mBool(gXaB[2], "setEnabled:", !run && !gXaLoading && ni && nt);
}
static void xaRow(id sw, id tx, CGFloat x, CGFloat y, CGFloat w) {
	NSRect s = ui_rect(sw, "frame");
	ui_setFrame(sw, R(x, y + (18 - s.size.height) / 2, s.size.width, s.size.height));
	ui_setFrame(tx, R(x + 50, y, w - 50, 17));
}
static void xaFlow(void) {                         /* every row where it goes; the sheet never taller than the screen */
	int shown = !gXaLoading && gNXi > 0, many = shown && gNXt > 1;
	CGFloat dy = 0, y = 66, dw = XA_W - 40, sh, foot, cap = 620;
	id scr = m0(C("NSScreen"), "mainScreen");      /* taller than the small Basic window, but always on the screen */
	if (scr && ui_rect(scr, "visibleFrame").size.height - 60 < cap) cap = ui_rect(scr, "visibleFrame").size.height - 60;
	if (cap < 360) cap = 360;
	for (int i = 0; i < MAXXI; i++) {
		int on = shown && i < gNXi && xaFits(i);
		mBool(gXaSw[i], "setHidden:", !on);
		mBool(gXaTx[i], "setHidden:", !on);
		mBool(gXaNt[i], "setHidden:", !on);
	}
	for (int g = 0; g < MAXXG; g++) {
		int k = 0;
		for (int i = 0; shown && i < gNXi; i++) {
			if (gXi[i].g != g || !xaFits(i)) continue;
			CGFloat x = k % 2 ? XA_COL + 16 : 0, ry = dy + 24 + XA_RH * (k / 2);
			xaRow(gXaSw[i], gXaTx[i], x, ry, XA_COL);
			ui_setFrame(gXaNt[i], R(x + 50, ry + 18, XA_COL - 50, 15));
			k++;
		}
		mBool(gXaHead[g], "setHidden:", !k);
		if (!k) continue;
		setText(gXaHead[g], gXg[g].title);
		ui_setFrame(gXaHead[g], R(0, dy, XA_COL, 17));
		dy += 24 + XA_RH * ((k + 1) / 2) + 6;
	}
	foot = 8 + (many ? 24 + 24 * ((gNXt + 1) / 2) + 6 : 0) + 34 + 24 + 48;
	sh = shown ? cap - y - foot : 0;
	if (shown && sh < 80) sh = 80;
	if (sh > dy) sh = dy;
	ui_setFrame(gXaDoc, R(0, 0, dw, dy > 1 ? dy : 1));
	ui_setFrame(gXaScroll, R(20, y, dw, sh > 1 ? sh : 1));
	mBool(gXaScroll, "setHidden:", !shown);
	y += sh + 8;
	mBool(gXaTHead, "setHidden:", !many);
	if (many) { ui_setFrame(gXaTHead, R(20, y, XA_COL, 17)); y += 24; }
	for (int t = 0; t < MAXXT; t++) {
		int on = many && t < gNXt;
		mBool(gXaTSw[t], "setHidden:", !on);
		mBool(gXaTTx[t], "setHidden:", !on);
		if (on) xaRow(gXaTSw[t], gXaTTx[t], t % 2 ? 20 + XA_COL + 16 : 20, y + 24 * (t / 2), XA_COL);
	}
	if (many) y += 24 * ((gNXt + 1) / 2) + 6;
	ui_setFrame(gXaStat, R(20, y, dw, 32));
	y += 34;
	ui_setFrame(gXaBar, R(20, y, dw, 16));
	y += 24;
	for (int i = 0; i < 3; i++) {
		CGFloat bw = 100;
		ui_setFrame(gXaB[i], R(i == 0 ? 14 : i == 1 ? XA_W - 14 - 2 * bw - 4 : XA_W - 14 - bw, y, bw, 32));
	}
	y += 48;
	NSRect fr = ui_rect(gXaSheet, "frame");
	CGFloat d = y - ui_rect(gXaView, "frame").size.height;
	fr.size.height += d;
	fr.origin.y -= d;
	((void (*)(id, SEL, NSRect, BOOL, BOOL))objc_msgSend)(gXaSheet, S("setFrame:display:animate:"), fr, 1, 0);
}
static void xaList(void) {                         /* --list in the background; xaDone reads it (tick:) */
	char q[2400], cmd[2800];
	gNXi = gNXg = gNXt = gXaRan = gXaHad = gXaState = 0;
	gXaWhy[0] = 0;
	snprintf(gXaDir, sizeof(gXaDir), "/tmp/xpssmc-xa-%u-XXXXXX", getuid());
	if (!mkdtemp(gXaDir)) { gXaDir[0] = 0; return; }
	shq(gXaScr, q, sizeof(q));
	snprintf(cmd, sizeof(cmd), "( cd %s && /usr/bin/env EFI5920G_GUI=1 /bin/bash ./install-extra-apps.command --list > %s/part 2>/dev/null; "
		"/bin/mv %s/part %s/list ) > /dev/null 2>&1 < /dev/null &", q, gXaDir, gXaDir, gXaDir);
	gXaLoading = system(cmd) == 0;                 /* sh only starts the background job: this returns at once */
}
static void xaTitle(id tx, const char *s) { setText(tx, s); m1(tx, "setToolTip:", ns(s)); }
static void xaDone(void) {
	static char line[4000];
	char p[96], *fl[8], t[400];
	snprintf(p, sizeof(p), "%s/list", gXaDir);
	FILE *f = fopen(p, "r");
	gXaLoading = 0;
	while (f && fgets(line, sizeof(line), f)) {
		if (!strncmp(line, "@@GROUP ", 8)) {
			int n = xaSplit(line + 8, fl, 2);
			if (xaIdOk(fl[0])) xaGroup(fl[0], n > 1 ? fl[1] : 0);
		} else if (!strncmp(line, "@@ITEM ", 7)) {     /* id|name|version|source|note|group|default */
			int n = xaSplit(line + 7, fl, 7);
			if (n < 6 || gNXi >= MAXXI || !xaIdOk(fl[0]) || !xaIdOk(fl[5]) || xaItem(fl[0]) >= 0) continue;
			memset(&gXi[gNXi], 0, sizeof(gXi[0]));
			snprintf(gXi[gNXi].id, sizeof(gXi[0].id), "%s", fl[0]);
			snprintf(gXi[gNXi].name, sizeof(gXi[0].name), "%s", fl[1][0] ? fl[1] : fl[0]);
			snprintf(gXi[gNXi].ver, sizeof(gXi[0].ver), "%s", fl[2]);
			snprintf(gXi[gNXi].note, sizeof(gXi[0].note), "%s", fl[4]);
			xaCurly(gXi[gNXi].name, sizeof(gXi[0].name));
			xaCurly(gXi[gNXi].note, sizeof(gXi[0].note));
			gXi[gNXi].g = xaGroup(fl[5], 0);
			gXi[gNXi].def = !(n > 6 && fl[6][0] == '0');
			gNXi++;
		} else if (!strncmp(line, "@@TARGET ", 9)) {   /* path|osversion|appsfolder|status */
			int n = xaSplit(line + 9, fl, 5), k = gNXt;
			if (n < 4 || fl[0][0] != '/' || strlen(fl[0]) >= sizeof(gXt[0].path) || gNXt >= MAXXT) continue;
			if (!strcmp(fl[0], "/"))                   /* this system first */
				for (; k > 0; k--) gXt[k] = gXt[k - 1];
			memset(&gXt[k], 0, sizeof(gXt[0]));
			snprintf(gXt[k].path, sizeof(gXt[0].path), "%s", fl[0]);
			snprintf(gXt[k].ver, sizeof(gXt[0].ver), "%s", fl[1]);
			snprintf(gXt[k].st, sizeof(gXt[0].st), "%s", fl[3]);
			gNXt++;
		} else if (!strncmp(line, "@@STATE ", 8)) {    /* id|volume|missing, current, older or queued|installed|ours */
			int n = xaSplit(line + 8, fl, 5), i = n > 2 ? xaItem(fl[0]) : -1;
			for (int k = 0; i >= 0 && k < gNXt; k++)
				if (!strcmp(gXt[k].path, fl[1])) {
					gXt[k].in[i].st = strchr("mcoq", fl[2][0]) ? fl[2][0] : 0;
					snprintf(gXt[k].in[i].have, sizeof(gXt[0].in[0].have), "%s", n > 3 ? fl[3] : "");
					snprintf(gXt[k].in[i].our, sizeof(gXt[0].in[0].our), "%s", n > 4 ? fl[4] : "");
					gXaState = 1;
				}
		} else if (!strncmp(line, "@@FAIL ", 7)) {
			xaSplit(line + 7, fl, 1);
			snprintf(gXaWhy, sizeof(gXaWhy), "%s", fl[0]);
		}
	}
	if (f) fclose(f);
	unlink(p);
	rmdir(gXaDir);
	gXaDir[0] = 0;
	for (int i = 0; i < gNXi; i++) xaTitle(gXaTx[i], gXi[i].name);
	for (int k = 0; k < gNXt; k++) {
		int ok = xaUsable(k);
		xaSys(k, t, sizeof(t));
		if (!ok) snprintf(t + strlen(t), sizeof(t) - strlen(t), ": %s", strcmp(gXt[k].st, "ok") ? gXt[k].st : "its name has a comma");
		xaTitle(gXaTTx[k], t);
		mLong(gXaTSw[k], "setState:", ok);
	}
	xaAuto();
	xaBar(0, 0);
	if (!gNXi) {
		snprintf(t, sizeof(t), gXaWhy[0] ? "The list could not be made: %s" : "The list could not be made. Copy a fresh Install XPS EFI from the disk image and try again.", gXaWhy);
		setText(gXaStat, t);
	}
	xaFlow();
	xaEnable();
}
static void xaTick(void) {                         /* from tick: */
	char p[96];
	if (gXaLoading) {
		snprintf(p, sizeof(p), "%s/list", gXaDir);
		if (access(p, 0) == 0) xaDone();
	}
	if (gXaWant && CFAbsoluteTimeGetCurrent() - gXaWantAt > 120.0) gXaWant = 0;
	if (gXaWant && !gRootBusy && (gState == 0 || gState == 5 || gState == 6) && !m0(gWin, "attachedSheet") &&
	    !m0(m0(C("NSApplication"), "sharedApplication"), "modalWindow")) {
		gXaWant = 0;
		xappsPressed(0, 0, 0);
	}
}
static void xaActive(id self, SEL _c, id note) {   /* the pane's button */
	CFStringRef d = CFStringCreateWithCString(0, "org.xpssmc.installer", kCFStringEncodingUTF8),
		k = CFStringCreateWithCString(0, "OpenExtraApps", kCFStringEncodingUTF8);
	if (d && k) {
		CFPreferencesAppSynchronize(d);            /* written by System Settings a moment ago */
		CFTypeRef v = CFPreferencesCopyAppValue(k, d);
		double at = 0, ago;
		if (v) {
			if (CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, 13 /* kCFNumberDoubleType */, &at);
			CFRelease(v);
			CFPreferencesSetAppValue(k, 0, d);
			CFPreferencesAppSynchronize(d);
			ago = CFAbsoluteTimeGetCurrent() - at;
			if (ago > -10.0 && ago < 120.0) { gXaWant = 1; gXaWantAt = at; }
		}
	}
	if (d) CFRelease(d);
	if (k) CFRelease(k);
}
static id xaSwitch(id parent) {
	id s = wxSwitch(parent, R(0, 0, 40, 20));
	mSel(s, "setAction:", S("xaPicked:"));
	return s;
}
static id xaLabel(id parent, int small) {          /* one line, an ellipsis at its end; the whole text in its tooltip */
	id t = wxText(parent, R(0, 0, XA_COL - 50, small ? 15 : 17), "", small, small);
	mBool(m0(t, "cell"), "setWraps:", 0);
	mLong(m0(t, "cell"), "setLineBreakMode:", 4);
	return t;
}
static void xaBuild(void) {
	static const char *const bt[3] = {"Show Log", "Close", "Install"};
	gXaSheet = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSPanel"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, XA_W, 300), 1, 2, 0);
	gXaView = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, XA_W, 300));
	mLong(gXaView, "setAutoresizingMask:", 2 | 16);
	m1(gXaSheet, "setContentView:", gXaView);
	m0(gXaView, "release");
	m1(wxText(gXaView, R(20, 18, XA_W - 40, 17), "Extra Apps & Tools", 0, 0), "setFont:", font(13.0, 1));
	wxText(gXaView, R(20, 38, XA_W - 40, 15), "Apps, browsers and tools, each in the newest version your macOS can run.", 1, 1);
	gXaScroll = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", R(20, 66, XA_W - 40, 100));
	mBool(gXaScroll, "setHasVerticalScroller:", 1);
	mBool(gXaScroll, "setAutohidesScrollers:", 1);
	mBool(gXaScroll, "setDrawsBackground:", 0);
	mLong(gXaScroll, "setBorderType:", 0);
	gXaDoc = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, XA_W - 40, 100));
	m1(gXaScroll, "setDocumentView:", gXaDoc);
	m0(gXaDoc, "release");
	m1(gXaView, "addSubview:", gXaScroll);
	m0(gXaScroll, "release");
	for (int g = 0; g < MAXXG; g++) {
		gXaHead[g] = wxText(gXaDoc, R(0, 0, XA_COL, 17), "", 0, 0);
		m1(gXaHead[g], "setFont:", font(13.0, 1));
	}
	for (int i = 0; i < MAXXI; i++) {
		gXaSw[i] = xaSwitch(gXaDoc);
		gXaTx[i] = xaLabel(gXaDoc, 0);
		gXaNt[i] = xaLabel(gXaDoc, 1);
	}
	gXaTHead = wxText(gXaView, R(20, 0, XA_COL, 17), "Install on", 0, 0);
	m1(gXaTHead, "setFont:", font(13.0, 1));
	for (int t = 0; t < MAXXT; t++) {
		gXaTSw[t] = xaSwitch(gXaView);
		gXaTTx[t] = xaLabel(gXaView, 0);
	}
	gXaStat = wxText(gXaView, R(20, 0, XA_W - 40, 32), "", 1, 0);
	gXaBar = mRect(m0(C("NSProgressIndicator"), "alloc"), "initWithFrame:", R(20, 0, XA_W - 40, 16));
	mLong(gXaBar, "setStyle:", 0);
	mBool(gXaBar, "setIndeterminate:", 0);
	mDouble(gXaBar, "setMinValue:", 0.0);
	mDouble(gXaBar, "setMaxValue:", 100.0);
	m1(gXaView, "addSubview:", gXaBar);
	m0(gXaBar, "release");
	id was = gView;
	gView = gXaView;                               /* button() adds to it */
	for (int i = 0; i < 3; i++) {
		gXaB[i] = button(R(0, 0, 100, 32), bt[i], "xaButton:", -1);
		mLong(gXaB[i], "setTag:", i);
	}
	gView = was;
	m1(gXaB[1], "setKeyEquivalent:", ns("\x1b"));
	m1(gXaB[2], "setKeyEquivalent:", ns("\r"));
	m1(gXaB[0], "setToolTip:", ns("Opens the window with every line of the run."));
}
static void xappsPressed(id self, SEL _c, id sender) {
	if (gRootBusy || !(gState == 0 || gState == 5 || gState == 6) || m0(gWin, "attachedSheet")) return;
	if (!xaScript()) {
		say("Extra Apps & Tools is not in this copy. Open Install XPS EFI from the disk image.");
		return;
	}
	if (!gXaSheet) xaBuild();
	if (!gXaLoading) xaList();                     /* still being made since the last time: that one */
	setText(gXaStat, gXaLoading ? "Looking for the apps, and for the macOS systems on your disks\xE2\x80\xA6" : "The list could not be made. Try again.");
	xaBar(0, gXaLoading);
	xaFlow();
	xaEnable();
	((void (*)(id, SEL, id, id))objc_msgSend)(gWin, S("beginSheet:completionHandler:"), gXaSheet, (id)0);
}
static void xaPicked(id self, SEL _c, id sender) {
	int hand = 0;
	for (int i = 0; i < gNXi; i++)
		if (sender == gXaSw[i]) hand = gXi[i].hand = 1;
	if (gXaLoading) return;
	gXaRan = 0;
	if (hand) for (int i = 0; i < gNXi; i++) xaNote(i);
	else { xaAuto(); xaFlow(); }                   /* a system switched on or off: the items that fit it */
	xaEnable();
}
static void xaFinished(int rc, const char *why) {  /* the run ended, or never started (why) */
	char m[700];
	int n = gXaN[0] + gXaN[1] + gXaN[2] + gXaN[3] + gXaHad;
	gState = gXaWas;
	if (why) snprintf(m, sizeof(m), "%s", why);
	else if (gXaWhy[0]) snprintf(m, sizeof(m), "Stopped: %s", gXaWhy);
	else if (rc != 0 && !n) snprintf(m, sizeof(m), "The apps did not install. Show Log says why.");
	else {
		static const char *const w[4] = {" installed", " skipped", " failed", " ready for when that macOS starts"};
		snprintf(m, sizeof(m), "%s", gXaN[2] ? "Finished, with problems: " : "Done: ");
		for (int k = 0, d = 0; k < 4; k++)
			if (gXaN[k] || !k) snprintf(m + strlen(m), sizeof(m) - strlen(m), "%s%d%s", d++ ? ", " : "", gXaN[k], w[k]);
		if (gXaHad) snprintf(m + strlen(m), sizeof(m) - strlen(m), ", %d already there", gXaHad);
		snprintf(m + strlen(m), sizeof(m) - strlen(m), ". Each line above says what happened.");
	}
	setText(gXaStat, m);
	for (int i = 0; i < gNXi; i++)                 /* what went in loses its tick */
		if (gXi[i].n[0] + gXi[i].n[3] && !gXi[i].n[2]) gXi[i].hand = 0;
	xaAuto();
	xaBar(0, 0);
	xaEnable();
}
static void xaInstall(void) {
	char ids[MAXXI * 25] = "", ag[MAXXI * 25] = "", h[200], q1[300], q2[300], qd[2400], qi[MAXXI * 25 + 8], qa[MAXXI * 25 + 8];
	static char tg[MAXXT * 301], qt[MAXXT * 700], cmd[14000];
	int m, c, o;
	tg[0] = 0;
	for (int i = 0; i < gNXi; i++) {
		if (!xaOn(gXaSw[i]) || !xaFits(i)) continue;
		snprintf(ids + strlen(ids), sizeof(ids) - strlen(ids), "%s%s", ids[0] ? "," : "", gXi[i].id);
		int n = xaStand(i, &m, &c, &o, h, sizeof(h));
		if (n && c == n)                           /* already there, switched on by hand: again */
			snprintf(ag + strlen(ag), sizeof(ag) - strlen(ag), "%s%s", ag[0] ? "," : "", gXi[i].id);
	}
	for (int t = 0; t < gNXt; t++)
		if (xaPicked1(t)) snprintf(tg + strlen(tg), sizeof(tg) - strlen(tg), "%s%s", tg[0] ? "," : "", gXt[t].path);
	if (!ids[0] || !tg[0]) return;
	memset(gXaN, 0, sizeof(gXaN));
	gXaHad = gXaStep = 0;
	gXaSteps = gXaRan = 1;
	gXaWhy[0] = gPlan[0] = 0;
	gExit = -999;
	textSet("");
	for (int i = 0; i < gNXi; i++) {
		gXi[i].res[0] = 0;
		memset(gXi[i].n, 0, sizeof(gXi[0].n));
		xaNote(i);
	}
	gXaWas = gState;
	if (newFiles(q1, sizeof(q1), q2, sizeof(q2)) != 0) {
		xaFinished(-1, "Could not make a folder for the run in /tmp.");
		return;
	}
	gState = 9;
	setText(gXaStat, "Enter your password when asked\xE2\x80\xA6");
	xaBar(0, 1);
	xaEnable();
	shq(gXaScr, qd, sizeof(qd));
	shq(ids, qi, sizeof(qi));
	shq(ag, qa, sizeof(qa));
	shq(tg, qt, sizeof(qt));
	snprintf(cmd, sizeof(cmd), "rm -f %s %s; ( cd %s && /usr/bin/env EFI5920G_GUI=1 /bin/bash ./install-extra-apps.command --install %s "
		"--targets %s%s%s; echo \"EXIT $?\" >> %s ) > %s 2>&1 < /dev/null &", q1, q2, qd, qi, qt, ag[0] ? " --again " : "", ag[0] ? qa : "", q1, q2);
	int r = runRoot(cmd);                          /* refuses a command too long for it */
	if (r != 0) xaFinished(-1, r == -128 ? "Not installed: no password was given." : "Could not start the installer as administrator.");
	else if (!gXaStep) setText(gXaStat, "Getting ready\xE2\x80\xA6");
}
static void xaButton(id self, SEL _c, id sender) {
	long t = mGetLong(sender, "tag");
	if (t == 0) logShow(1);
	else if (gRootBusy || gState == 9) return;     /* the sheet is the run's window until it ends */
	else if (t == 2) xaInstall();
	else {
		xaBar(0, 0);
		m1(gWin, "endSheet:", gXaSheet);
		m1(gXaSheet, "orderOut:", (id)0);
	}
}
/* the run's @@ lines (resLine, while gState is 9): 1 = taken, not shown as they are */
static int xaLine(const char *c) {
	char l[800], *f[4], m[700], v[400];
	if (strncmp(c, "@@", 2)) return 0;
	snprintf(l, sizeof(l), "%s", c + 2);
	l[strcspn(l, "\r\n")] = 0;
	if (!strncmp(l, "STEP ", 5)) {                 /* n/total text */
		const char *sl = strchr(l + 5, '/'), *nm = strchr(l + 5, ' ');
		int a = atoi(l + 5), b = sl ? atoi(sl + 1) : 0;
		gXaStep = a > 0 ? a : 1;
		gXaSteps = b >= gXaStep ? b : gXaStep;
		snprintf(m, sizeof(m), "Installing %s (%d of %d)\xE2\x80\xA6", nm ? nm + 1 : "", gXaStep, gXaSteps);
		setText(gXaStat, m);
		xaBar(100.0 * (gXaStep - 0.95) / gXaSteps, 0);
	} else if (!strncmp(l, "PCT ", 4)) {           /* id percent */
		char *sp = strchr(l + 4, ' ');
		int p = sp ? atoi(sp + 1) : 0;
		if (sp) *sp = 0;
		if (p < 0) p = 0;
		if (p > 100) p = 100;
		snprintf(m, sizeof(m), "Downloading %s (%d%%)\xE2\x80\xA6", xaName(l + 4), p);
		setText(gXaStat, m);
		xaBar(100.0 * ((gXaStep > 0 ? gXaStep - 1 : 0) + (p > 5 ? p : 5) / 100.0) / gXaSteps, 0);
	} else if (!strncmp(l, "INSTALLED ", 10) || !strncmp(l, "SKIPPED ", 8) || !strncmp(l, "FAILED ", 7)) {
		static const char *const w[4] = {"Installed", "Skipped", "Failed", ""};
		int k = l[0] == 'I' ? 0 : l[0] == 'S' ? 1 : 2, n = xaSplit(l + (k == 0 ? 10 : k == 1 ? 8 : 7), f, 3), i = xaItem(f[0]);
		const char *x = n > 2 ? f[2] : "";
		int had = k == 1 && !strncmp(x, "already installed", 17);
		xaWhere(n > 1 ? f[1] : "?", v, sizeof(v));
		if (k == 1 && !strncmp(x, "installs itself the next time", 29)) k = 3;
		if (i >= 0 && (k == 0 || k == 3))          /* what that system has now */
			for (int t = 0; n > 1 && t < gNXt; t++)
				if (!strcmp(gXt[t].path, f[1]) && gXt[t].in[i].st) {
					gXt[t].in[i].st = k ? 'q' : 'c';
					snprintf(gXt[t].in[i].have, sizeof(gXt[0].in[0].have), "%s", k ? "" : x);
				}
		if (had) snprintf(m, sizeof(m), "Already installed");
		else if (k == 0) snprintf(m, sizeof(m), "Installed%s%s", x[0] ? " " : "", x);
		else if (k == 3) snprintf(m, sizeof(m), "Installs itself when that macOS next starts");
		else snprintf(m, sizeof(m), "%s%s%s", w[k], x[0] ? ": " : "", x);
		if (gNXt > 1) snprintf(m + strlen(m), sizeof(m) - strlen(m), k == 3 ? " (%s)" : " on %s", v);
		if (had) gXaHad++; else gXaN[k]++;
		if (i >= 0) {
			char was[sizeof(gXi[0].res)];
			snprintf(was, sizeof(was), "%s", gXi[i].res);   /* one line, cut at its end: a failure goes first */
			snprintf(gXi[i].res, sizeof(gXi[0].res), "%s%s%s", k == 2 ? m : was, was[0] ? "; " : "", k == 2 ? was : m);
			if (!had) gXi[i].n[k]++;
			xaNote(i);
		}
		textAdd(xaName(f[0])), textAdd(": "), textAdd(m), textAdd("\n");
	} else if (!strncmp(l, "DONE ", 5)) {
		snprintf(m, sizeof(m), "The apps\xE2\x80\x99 own log: %s\n", l + 5);
		textAdd(m);
	} else if (!strncmp(l, "FAIL ", 5)) {
		snprintf(gXaWhy, sizeof(gXaWhy), "%s", l + 5);
		textAdd("Stopped: "), textAdd(gXaWhy), textAdd("\n");
	} else return 0;
	return 1;
}
