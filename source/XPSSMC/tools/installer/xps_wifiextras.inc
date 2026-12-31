/* wx1 (owner 16 Dec
   ): "Extra Options…" beside the Wi-Fi pop-ups opens a sheet with one switch per row of
   EXTRAS.tsv (shipped beside xps-devopt.sh in the Extras folder). Rows the picked card and driver can use are shown;
   the others only under the sheet's "Show unavailable options" switch, dimmed, with the reason. Done hides the sheet.
   The picks go to install-xps-efi.command as XPSSMC_WIFIEXTRAS ("he,cc:AU,..." or "none"); nothing is passed until
   the sheet has been used, so an install without it leaves the extras as they are. The AirPods row is the
   Bluetooth box's own switch (kind "shared"), never part of the string. Needs gPayload, gWcard, gWmode, gBt, gWin. */
extern size_t strcspn(const char *s, const char *reject);
static int aoMine(id s);                           /* addons1 (xps_addons.inc): its controls use this sheet's three actions */
static void aoOpen(void);
static void aoDone(void);
static void aoRead(void);
#define WX_MAX 48                                  /* rows1 (31 Dec): was 32, and EXTRAS.tsv had reached 31 */
typedef struct { char id[16], lab[96], kind[8], val[64], cards[64], modes[48], note[240], dv[8]; int def, on, avail, hasv, fam; id sw, tx, nt, cc; } WxRow;
/* brcm1: hasv = a row with a value ("%s": country code); cards read like xps-devopt.sh's inlist */
static WxRow gWx[WX_MAX];
static int gWxN, gWxLoaded, gWxShowAll;
static char gWxCard[16];
static id gWxSheet, gWxView, gWxShowSw, gWxShowLab, gWxDone, gWxTitle, gWxScroll, gWxDoc;   /* sheet2: rows scroll */

static int wxIn(const char *item, const char *list) {          /* "all" or a comma list */
	if (!strcmp(list, "all")) return 1;
	size_t n = strlen(item);
	for (const char *p = list; *p; ) {
		const char *e = strchr(p, ',');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		if (l == n && !strncmp(p, item, n)) return 1;
		if (!e) break;
		p = e + 1;
	}
	return 0;
}
static void nvText(const char *name, char *out, size_t n) {    /* a text in the running start's NVRAM */
	out[0] = 0;
	io_object_t o = IORegistryEntryFromPath(0, "IODeviceTree:/options");
	CFStringRef k = CFStringCreateWithCString(0, name, kCFStringEncodingUTF8);
	CFTypeRef v = (o && k) ? IORegistryEntryCreateCFProperty(o, k, 0, 0) : 0;
	if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
		CFIndex l = CFDataGetLength((CFDataRef)v);
		if (l > (CFIndex)n - 1) l = (CFIndex)n - 1;
		memcpy(out, CFDataGetBytePtr((CFDataRef)v), (size_t)l);
		out[l] = 0;
	} else if (v && CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, out, (CFIndex)n, kCFStringEncodingUTF8);
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (o) IOObjectRelease(o);
}
/* optrec1: install-xps-efi.command notes what it put on the laptop's own EFI (4 lines: xpssmc-config, boot-args, xps-devices, sound
   layout). After a start from the rescue USB the NVRAM has the stick's options, so the note is used, unless the running EFI is a later install. */
static char gOr[4][900];
static int gStick;                                             /* rvw8: this start is from a USB stick */
static const char *orDate(const char *s) {                     /* "... 2026-12-23 15:54 ..." */
	for (; *s; s++)
		if (s[0] == '2' && s[1] == '0' && strlen(s) >= 16 && s[4] == '-' && s[7] == '-' && s[10] == ' ' && s[13] == ':')
			return s;
	return "";
}
static int optRec(void) {                                      /* 1 = use the note */
	static int st = -1;
	if (st >= 0) return st;
	st = 0;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f) return 0;
	int i = 0;
	while (i < 4 && fgets(gOr[i], sizeof(gOr[i]), f)) {
		gOr[i][strcspn(gOr[i], "\r\n")] = 0;
		i++;
	}
	fclose(f);
	char now[200];
	nvText("7C436110-AB2A-4BBB-A880-FE41995C9F82:xpssmc-config", now, sizeof(now));
	/* rvw8: every other label, "main" too, is the laptop's own EFI. The one the note names is running: what it has now counts */
	gStick = !strncmp(now, "rescue USB", 10) || !strncmp(now, "USB installer", 13);
	st = i == 4 && *orDate(gOr[0]) && (gStick || (strcmp(now, gOr[0]) && strncmp(orDate(now), orDate(gOr[0]), 16) <= 0));
	return st;
}
/* defs1: 1 = this version's defaults (owner, 23 Dec 2026) have not been put on this laptop yet */
static int newDef(void) {
	char l[900];                                   /* INST-2: read each time, an install in this window writes the mark */
	int st = 1;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f) return st;
	while (fgets(l, sizeof(l), f))
		if (!strncmp(l, "defaults 1223", 13)) st = 0;
	fclose(f);
	return st;
}
/* bass2: 1 = fuller bass, a default since 31 Dec 2026, was never offered on this laptop */
static int bassNew(void) {
	char l[900];
	int st = 1;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f) return st;
	while (fgets(l, sizeof(l), f))
		if (!strncmp(l, "bassdefault 1231", 16)) st = 0;
	fclose(f);
	return st;
}
/* bu: 1 = the Wi-Fi test options have not been put back to off once on this laptop yet */
static int wxTestOff(void) {
	char l[900];
	int st = 1;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f) return st;
	while (fgets(l, sizeof(l), f))
		if (!strncmp(l, "wxtest 1224", 11)) st = 0;
	fclose(f);
	return st;
}
static void orEnv(char *out, size_t n) {                       /* rvw8: for the plan, "stick:2026-12-23_15:54" */
	char d[17];
	size_t l = strlen(out);
	if (!optRec()) return;
	snprintf(d, sizeof(d), "%.16s", orDate(gOr[0]));
	d[10] = '_';
	for (int i = 0; i < 16; i++)
		if (!((d[i] >= '0' && d[i] <= ':') || d[i] == '-' || d[i] == '_')) return;
	if (l + 48 > n) return;
	snprintf(out + l, n - l, " XPSSMC_OPTNOTE=%s%s", gStick ? "stick:" : "", d);
}
static void wxNvram(char *out, size_t n) {                     /* xps-devices, as the fold / devopt keep it */
	if (optRec()) snprintf(out, n, "%s", gOr[2]);
	else nvText("7C436110-AB2A-4BBB-A880-FE41995C9F82:xps-devices", out, n);
}
static void wxWord(const char *rec, const char *key, char *out, size_t n) {   /* "wifi=ax200 wlmode=standard wx=he" */
	out[0] = 0;
	size_t kl = strlen(key);
	for (const char *p = rec; (p = strstr(p, key)); p += kl)
		if ((p == rec || p[-1] == ' ') && p[kl] == '=') {
			p += kl + 1;
			size_t l = strcspn(p, " ");
			if (l > n - 1) l = n - 1;
			memcpy(out, p, l);
			out[l] = 0;
			return;
		}
}
static void wxLoad(void) {
	char path[1200], line[700], rec[640], wx[640];   /* rows1: was 300 */
	gWxLoaded = 1;
	snprintf(path, sizeof(path), "%s/EXTRAS.tsv", gPayload);
	FILE *f = fopen(path, "r");
	if (!f) return;
	while (gWxN < WX_MAX && fgets(line, sizeof(line), f)) {
		if (line[0] == '#' || line[0] == '\n') continue;
		line[strcspn(line, "\r\n")] = 0;
		char *fld[9] = {0};
		int nf = 0;
		for (char *p = line; nf < 9; ) {
			fld[nf++] = p;
			char *t = strchr(p, '\t');
			if (!t) break;
			*t = 0;
			p = t + 1;
		}
		if (nf < 9) continue;
		WxRow *r = &gWx[gWxN++];
		memset(r, 0, sizeof(*r));
		snprintf(r->id, sizeof(r->id), "%s", fld[0]);
		snprintf(r->lab, sizeof(r->lab), "%s", fld[1]);
		snprintf(r->kind, sizeof(r->kind), "%s", fld[2]);
		snprintf(r->val, sizeof(r->val), "%s", fld[3]);
		snprintf(r->cards, sizeof(r->cards), "%s", fld[4]);
		snprintf(r->modes, sizeof(r->modes), "%s", fld[5]);
		r->def = strcmp(fld[6], "0") != 0;             /* defs1: 0, 1 or the value it is on with (AU) */
		if (strcmp(fld[6], "1")) snprintf(r->dv, sizeof(r->dv), "%s", fld[6]);
		r->hasv = strstr(fld[3], "%s") != 0;          /* brcm1 */
		snprintf(r->note, sizeof(r->note), "%s", fld[8]);
	}
	fclose(f);
	wxNvram(rec, sizeof(rec));                         /* start on what this laptop has; a new install on the defaults */
	wxWord(rec, "wx", wx, sizeof(wx));
	for (int i = 0; i < gWxN; i++) {
		WxRow *r = &gWx[i];
		if (!wx[0] || !strcmp(wx, "default")) {
			r->on = r->def;
			if (r->hasv) snprintf(r->val, sizeof(r->val), "%s", r->dv);
		} else if (r->hasv) {                            /* brcm1: "<id>:XX" for any row with a value */
			char k[20];
			const char *c = wx;
			snprintf(k, sizeof(k), "%s:", r->id);
			while ((c = strstr(c, k)) && c != wx && c[-1] != ',') c++;
			r->on = c != 0;
			if (r->on) snprintf(r->val, sizeof(r->val), "%.2s", c + strlen(k));
			else r->val[0] = 0;
		} else r->on = wxIn(r->id, wx);
		if (newDef() && r->def && !r->on) {            /* defs1: added to what the laptop has */
			r->on = 1;
			if (r->hasv) snprintf(r->val, sizeof(r->val), "%s", r->dv);
		}
		if (!strcmp(r->id, "awdlfree") && wxTestOff()) r->on = 0;   /* bu; def31: newdrv is proven on the laptop and stays as picked */
		if (r->hasv && !r->val[0]) r->on = 0;
		if (r->hasv && !r->on) r->val[0] = 0;
	}
	/* the card in this laptop, for "Card in This Laptop" (xps-devopt.sh detect reads ioreg) */
	char q[1300];
	snprintf(q, sizeof(q), "/bin/bash '%s/xps-devopt.sh' detect 2>/dev/null", gPayload);
	if (!strchr(gPayload, '\'') && (f = popen(q, "r"))) {
		while (fgets(line, sizeof(line), f))
			if (!strncmp(line, "X\twifi\t", 7)) {
				line[strcspn(line, "\r\n")] = 0;
				snprintf(gWxCard, sizeof(gWxCard), "%s", line + 7);
			}
		pclose(f);
	}
}
static const char *wxModeLabel(const char *m) {
	return !strcmp(m, "airdrop") ? "AirDrop and Hotspot" : !strcmp(m, "eric") ? "Experimental" :
	       !strcmp(m, "brcm") ? "Broadcom (SimpleBCM, AirDrop)" : !strcmp(m, "brcmtb") ? "Broadcom Alternative" : "Standard";
}
static int wxCardIn(const char *card, const char *list) {   /* brcm1: as xps-devopt.sh inlist */
	const char *f = wcFam(card);
	if (wxIn("all", list) && wcIntel(card)) return 1;   /* wxIn: "all" alone matches anything; a list holding all: */
	char l2[80];
	snprintf(l2, sizeof(l2), ",%s,", list);
	if (strstr(l2, ",all,") && wcIntel(card)) return 1;
	if (strstr(l2, ",ax,") && (!strcmp(f, "iwx") || !strcmp(f, "be"))) return 1;
	if (strstr(l2, ",brcm,") && !strcmp(f, "brcm")) return 1;
	return strcmp(list, "all") && wxIn(card, list);
}
static void wxPicked(char *card, size_t cn, char *mode, size_t mn) {
	static const char *ms[] = {"keep", "standard", "airdrop", "eric", "brcm", "brcmtb"};   /* cards1: cards from kWcard; brcm1 */
	long c = gWcard ? mGetLong(gWcard, "indexOfSelectedItem") : 0, m = gWmode ? mGetLong(gWmode, "indexOfSelectedItem") : 0;
	snprintf(card, cn, "%s", kWcard[c >= 0 && c < NWCARD ? c : 0]);
	if (!strcmp(card, "auto")) snprintf(card, cn, "%s", gWxCard);   /* empty if not found */
	snprintf(mode, mn, "%s", ms[m >= 0 && m < 6 ? m : 0]);
	if (!strcmp(mode, "keep")) {                       /* Keep: the driver this laptop has now */
		char rec[300];
		wxNvram(rec, sizeof(rec));
		wxWord(rec, "wlmode", mode, mn);
		if (!mode[0]) snprintf(mode, mn, "standard");
	}
}
static void wxAvail(void) {
	char card[16], mode[16];
	wxPicked(card, sizeof(card), mode, sizeof(mode));
	int ax = card[0] && (!strcmp(wcFam(card), "iwx") || !strcmp(wcFam(card), "be"));   /* cards1: as devopt's "ax" */
	for (int i = 0; i < gWxN; i++) {
		WxRow *r = &gWx[i];
		char why[400];
		snprintf(why, sizeof(why), "%s", r->note);
		r->avail = 1;
		r->fam = 0;                                    /* sheet3: 1 = a row for another card: never listed */
		if (!strcmp(r->kind, "none")) r->avail = 0;
		else if (card[0] && !wcIntel(card) && strcmp(wcFam(card), "brcm")) {   /* brcm1: no macOS driver (Killer, CNVi) */
			r->avail = 0;
			snprintf(why, sizeof(why), "Intel or Broadcom cards only. %s", r->note);
		} else if (card[0] && !wxCardIn(card, r->cards)) {   /* brcm1: Intel rows, Broadcom rows */
			r->avail = 0;
			r->fam = 1;
			snprintf(why, sizeof(why), "%s %s", !strcmp(wcFam(card), "brcm") ? "Intel cards only." :
			         strstr(r->cards, "brcm") && !strstr(r->cards, "all") && !strstr(r->cards, "ax") ? "Broadcom cards only." : "Not for this card.", r->note);
			(void)ax;
		} else if (!card[0] && strcmp(r->cards, "all")) {
			r->avail = 0;
			snprintf(why, sizeof(why), "Pick the Wi-Fi card first: this laptop's card was not found. %s", r->note);
		} else if (!wxIn(mode, r->modes)) {
			char need[120] = "";
			for (const char *p = r->modes; *p; ) {
				const char *e = strchr(p, ',');
				char m[16];
				snprintf(m, sizeof(m), "%.*s", (int)(e ? (size_t)(e - p) : strlen(p)), p);
				snprintf(need + strlen(need), sizeof(need) - strlen(need), "%s%s", need[0] ? " or " : "", wxModeLabel(m));
				if (!e) break;
				p = e + 1;
			}
			r->avail = 0;
			if (!strcmp(r->kind, "kext")) r->fam = 1;   /* sheet3 (owner): a driver-bound kext swap (btidle) only with its driver */
			snprintf(why, sizeof(why), "Needs the %s driver. %s", need, r->note);
		} else if (!strcmp(r->kind, "kext")) {
			for (const char *p = r->val; ; ) {          /* ax3: one kext or several with commas, all must be there */
				size_t n = strcspn(p, ",");
				char k[1200];
				snprintf(k, sizeof(k), "%s/kexts/wifi6/%.*s", gPayload, (int)n, p);
				if (!n || access(k, 0) != 0) {
					r->avail = 0;
					snprintf(why, sizeof(why), "Not in this EFI yet. %s", r->note);
					break;
				}
				if (!p[n]) break;
				p += n + 1;
			}
		}
		if (r->nt) m1(r->nt, "setStringValue:", ns(why));
	}
}
static id wxText(id parent, NSRect r, const char *t, int small, int secondary) {
	id f = mRect(m0(C("NSTextField"), "alloc"), "initWithFrame:", r);
	m1(f, "setStringValue:", ns(t));
	mBool(f, "setBezeled:", 0);
	mBool(f, "setDrawsBackground:", 0);
	mBool(f, "setEditable:", 0);
	mBool(f, "setSelectable:", 0);
	m1(f, "setFont:", font(small ? 11.0 : 13.0, 0));
	m1(f, "setTextColor:", secondary ? grey(0.5) : grey(0.1));
	mBool(m0(f, "cell"), "setWraps:", 1);
	m1(parent, "addSubview:", f);
	m0(f, "release");
	return f;
}
static id wxSwitch(id parent, NSRect r) {                     /* NSSwitch (10.15+, this app's minimum), else a check box */
	id k = C("NSSwitch"), s;
	if (k) s = mRect(m0(k, "alloc"), "initWithFrame:", r);
	else {
		s = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", r);
		mLong(s, "setButtonType:", 3);
		m1(s, "setTitle:", ns(""));
	}
	mLong(s, "setControlSize:", 1);              /* sheet2: on the control (NSSwitch has no cell): small, not huge */
	m0(s, "sizeToFit");
	m1(s, "setTarget:", gTarget);
	mSel(s, "setAction:", S("wxChanged:"));
	m1(parent, "addSubview:", s);
	m0(s, "release");
	return s;
}
#define WX_W 560
static void wxLayout(void) {                       /* sheet2: header, scrolling rows, footer; never taller than the window */
	wxAvail();
	CGFloat cap = ui_rect(m0(gWin, "contentView"), "frame").size.height - 24, dw = WX_W - 16, y = 4;
	for (int i = 0; i < gWxN; i++) {
		WxRow *r = &gWx[i];
		int show = (r->avail && strcmp(r->kind, "shared") && (r->on || !strstr(r->lab, "(test)"))) || (gWxShowAll && !r->fam);   /* apdbg1 */   /* sheet3: another card's rows stay out; bu */
		mBool(r->sw, "setHidden:", !show);
		mBool(r->tx, "setHidden:", !show);
		mBool(r->nt, "setHidden:", !show);
		if (r->cc) mBool(r->cc, "setHidden:", !show);
		if (!show) continue;
		mBool(r->sw, "setEnabled:", r->avail);
		mBool(r->tx, "setEnabled:", r->avail);
		m1(r->tx, "setTextColor:", r->avail ? grey(0.1) : grey(0.7));
		if (r->cc) mBool(r->cc, "setEnabled:", r->avail);
		NSRect sf = ui_rect(r->sw, "frame");         /* the switch's own fitted size */
		ui_setFrame(r->sw, R(20, y + (20 - sf.size.height) / 2, sf.size.width, sf.size.height));
		ui_setFrame(r->tx, R(70, y + 1, r->cc ? 260 : dw - 90, 17));
		if (r->cc) ui_setFrame(r->cc, R(336, y - 1, 44, 21));
		mBool(m0(r->nt, "cell"), "setWraps:", 1);
		mLong(m0(r->nt, "cell"), "setLineBreakMode:", 0);
		m1(r->nt, "setToolTip:", 0);
		ui_setFrame(r->nt, R(70, y + 19, dw - 90, 30));
		m0(r->nt, "sizeToFit");
		NSRect nr = ui_rect(r->nt, "frame");
		if (nr.size.width > dw - 90) { nr.size.width = dw - 90; ui_setFrame(r->nt, nr); }
		y += 22 + (nr.size.height > 14 ? nr.size.height : 14) + 10;
	}
	CGFloat rows = y, head = 60, foot = 6 + 20 + 14 + 28 + 16, sh = rows;
	if (head + sh + foot > cap && cap > 200) sh = cap - head - foot;
	if (sh < 80) sh = 80;
	ui_setFrame(gWxDoc, R(0, 0, dw, rows));
	ui_setFrame(gWxScroll, R(0, head, WX_W, sh));
	y = head + sh + 6;
	NSRect ss = ui_rect(gWxShowSw, "frame");
	ui_setFrame(gWxShowSw, R(20, y + (20 - ss.size.height) / 2, ss.size.width, ss.size.height));
	ui_setFrame(gWxShowLab, R(70, y + 1, 300, 17));
	y += 34;
	ui_setFrame(gWxDone, R(WX_W - 20 - 90, y, 90, 28));
	y += 28 + 16;
	((void (*)(id, SEL, NSPoint))objc_msgSend)(gWxDoc, S("scrollPoint:"), (NSPoint){0, 0});   /* back to the top row */
	NSRect fr = ui_rect(gWxSheet, "frame");
	CGFloat dh = y - ui_rect(gWxView, "frame").size.height;
	fr.size.height += dh;
	fr.origin.y -= dh;
	((void (*)(id, SEL, NSRect, BOOL, BOOL))objc_msgSend)(gWxSheet, S("setFrame:display:animate:"), fr, 1,
		((signed char (*)(id, SEL))objc_msgSend)(m0(C("NSWorkspace"), "sharedWorkspace"),
		S("accessibilityDisplayShouldReduceMotion")) ? 0 : 1);   /* 10.12+; no animation under Reduce Motion */
}
static void wxReadUI(void) {                       /* switches -> rows; the country code field -> cc's value */
	for (int i = 0; i < gWxN; i++) {
		WxRow *r = &gWx[i];
		if (!r->sw) continue;
		r->on = mGetLong(r->sw, "state") != 0;
		if (r->cc) {
			const char *v = utf8(m0(r->cc, "stringValue"));
			char u[3] = "";
			if (strlen(v) == 2 && ((v[0] | 32) >= 'a' && (v[0] | 32) <= 'z') && ((v[1] | 32) >= 'a' && (v[1] | 32) <= 'z')) {
				u[0] = (char)(v[0] & ~32); u[1] = (char)(v[1] & ~32); u[2] = 0;
			}
			snprintf(r->val, sizeof(r->val), "%s", u);
			if (!u[0] && r->dv[0] >= 'A') snprintf(r->val, sizeof(r->val), "%s", r->dv);   /* defs2: empty = AU */
			else if (!u[0]) r->on = 0;              /* no valid code: off (install-xps-efi would refuse it) */
		}
		if (!strcmp(r->kind, "shared") && gBt && r->avail)   /* the AirPods row is the Bluetooth box */
			mLong(gBt, "setState:", r->on);
	}
}
static void wxChanged(id self, SEL _c, id sender) {
	if (aoMine(sender)) { aoRead(); return; }      /* addons1 */
	if (sender == gWxShowSw) {
		wxReadUI();                                    /* bu: a test row just switched on stays listed */
		gWxShowAll = mGetLong(gWxShowSw, "state") != 0;
		wxLayout();
		return;
	}
	wxReadUI();
}
static void wxBuild(void) {                        /* the rows -> gWxOut */
	gWxOut[0] = 0;
	for (int i = 0; i < gWxN; i++) {               /* every switched-on row, usable now or not: devopt keeps the rest */
		WxRow *r = &gWx[i];
		if (!r->on || !strcmp(r->kind, "shared") || !strcmp(r->kind, "none")) continue;
		size_t l = strlen(gWxOut);
		if (r->hasv)                                    /* brcm1: cc:XX, bcc:XX */
			snprintf(gWxOut + l, sizeof(gWxOut) - l, "%s%s:%s", l ? "," : "", r->id, r->val);
		else
			snprintf(gWxOut + l, sizeof(gWxOut) - l, "%s%s", l ? "," : "", r->id);
	}
	if (!gWxOut[0]) snprintf(gWxOut, sizeof(gWxOut), "none");
	gWxUsed = 1;
}
/* defs1: picked once on every laptop (newDef), in Simple and in Advanced; what is picked after that stays */
static void newDefs(void) {
	if (!newDef()) return;
	if (!gWxLoaded) wxLoad();
	if (gWxN) wxBuild();
	if (gBt) mLong(gBt, "setState:", 1);
	if (gTb) mLong(gTb, "selectItemAtIndex:", 0);
	if (gBass) mLong(gBass, "setState:", 1);       /* the owner's own pick; the 23 Dec install from the rescue USB lost it */
	if (gHib) mLong(gHib, "setState:", 1);         /* "same with hibernation test"; the box is round xps-hib13's */
	char rec[300], m[16];
	wxNvram(rec, sizeof(rec));
	wxWord(rec, "wlmode", m, sizeof(m));
	if (gWmode && gWcDet[0] && !strcmp(wcFam(gWcDet), "iwx") && strcmp(m, "airdrop"))    /* rvw9: not the BE200, it needs Experimental */
		mLong(gWmode, "selectItemAtIndex:", 2);
}
static void wxDone(id self, SEL _c, id sender) {
	if (aoMine(sender)) { aoDone(); return; }      /* addons1 */
	wxReadUI();
	wxBuild();
	m1(gWin, "endSheet:", gWxSheet);
	m1(gWxSheet, "orderOut:", 0);
}
static void wxOpen(id self, SEL _c, id sender) {
	if (aoMine(sender)) { aoOpen(); return; }      /* addons1 */
	if (!gWxLoaded) wxLoad();
	if (!gWxN) {
		gWxMissing = 1;
		m1(gWxBtn, "setToolTip:", ns("This installer has no Wi-Fi extra options (EXTRAS.tsv is missing)."));
		mBool(gWxBtn, "setEnabled:", 0);
		return;
	}
	if (!gWxSheet) {
		gWxSheet = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSPanel"), "alloc"),
			S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, WX_W, 400), 1, 2, 0);   /* titled */
		gWxView = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, WX_W, 400));
		mLong(gWxView, "setAutoresizingMask:", 2 | 16);          /* width + height sizable */
		m1(gWxSheet, "setContentView:", gWxView);
		m0(gWxView, "release");
		gWxTitle = wxText(gWxView, R(20, 18, WX_W - 40, 17), "", 0, 0);
		m1(gWxTitle, "setFont:", font(13.0, 1));
		wxText(gWxView, R(20, 38, WX_W - 40, 17), "The recommended ones are already on. Changes take effect after installing and restarting.", 1, 1);
		gWxScroll = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", R(0, 60, WX_W, 300));   /* sheet2 */
		mBool(gWxScroll, "setHasVerticalScroller:", 1);
		mBool(gWxScroll, "setAutohidesScrollers:", 1);
		mBool(gWxScroll, "setDrawsBackground:", 0);
		mLong(gWxScroll, "setBorderType:", 0);
		gWxDoc = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, WX_W - 16, 300));
		m1(gWxScroll, "setDocumentView:", gWxDoc);
		m0(gWxDoc, "release");
		m1(gWxView, "addSubview:", gWxScroll);
		m0(gWxScroll, "release");
		for (int i = 0; i < gWxN; i++) {
			WxRow *r = &gWx[i];
			r->sw = wxSwitch(gWxDoc, R(20, 0, 40, 20));
			mLong(r->sw, "setState:", !strcmp(r->kind, "shared") ? (gBt ? mGetLong(gBt, "state") : 0) : r->on);
			r->tx = wxText(gWxDoc, R(70, 0, 300, 17), r->lab, 0, 0);
			r->nt = wxText(gWxDoc, R(70, 0, 300, 30), r->note, 1, 1);
			if (r->hasv) {                              /* brcm1 */
				r->cc = mRect(m0(C("NSTextField"), "alloc"), "initWithFrame:", R(336, 0, 44, 21));
				m1(r->cc, "setStringValue:", ns(r->val));
				m1(r->cc, "setPlaceholderString:", ns("US"));
				m1(r->cc, "setFont:", font(13.0, 0));
				m1(r->cc, "setTarget:", gTarget);
				mSel(r->cc, "setAction:", S("wxChanged:"));
				m1(gWxDoc, "addSubview:", r->cc);
				m0(r->cc, "release");
			}
		}
		gWxShowSw = wxSwitch(gWxView, R(20, 0, 40, 20));
		gWxShowLab = wxText(gWxView, R(70, 0, 300, 17), "Show test and unavailable options", 0, 0);
		gWxDone = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(0, 0, 90, 28));
		m1(gWxDone, "setTitle:", ns("Done"));
		mLong(gWxDone, "setBezelStyle:", 1);
		m1(gWxDone, "setKeyEquivalent:", ns("\r"));
		m1(gWxDone, "setTarget:", gTarget);
		mSel(gWxDone, "setAction:", S("wxDone:"));
		m1(gWxView, "addSubview:", gWxDone);
		m0(gWxDone, "release");
	}
	for (int i = 0; i < gWxN; i++)                 /* the AirPods row follows the Bluetooth box */
		if (!strcmp(gWx[i].kind, "shared") && gBt) mLong(gWx[i].sw, "setState:", mGetLong(gBt, "state"));
	char t[200], card[16], mode[16];
	wxPicked(card, sizeof(card), mode, sizeof(mode));
	snprintf(t, sizeof(t), "Extra options for %s, %s driver", gWcard ? utf8(m0(gWcard, "titleOfSelectedItem")) : "the Wi-Fi card",
		wxModeLabel(mode));
	m1(gWxTitle, "setStringValue:", ns(t));
	wxLayout();
	((void (*)(id, SEL, id, id))objc_msgSend)(gWin, S("beginSheet:completionHandler:"), gWxSheet, (id)0);   /* sheet1: nil handler, passed (m1 left it as register junk: crash) */
}
/* sheet3: the driver pop-up lists only the drivers of the card's family (kWmode: keep, standard, airdrop, eric, brcm,
   brcmtb); a pick that gets hidden goes back to Keep As It Is (devopt keeps the family's driver either way) */
static void wmodeSync(void) {
	if (!gWcard || !gWmode) return;
	long c = mGetLong(gWcard, "indexOfSelectedItem");
	const char *card = c > 0 && c < NWCARD ? kWcard[c] : gWcDet;
	int intel = card[0] && wcIntel(card), brcm = card[0] && !strcmp(wcFam(card), "brcm");
	long sel = mGetLong(gWmode, "indexOfSelectedItem");
	for (long i = 1; i < NWMODE; i++) {
		id it = ((id (*)(id, SEL, long))objc_msgSend)(gWmode, S("itemAtIndex:"), i);
		int ax = intel && !strcmp(wcFam(card), "iwx");   /* defs1: AirDrop has WPA3; rvw9: the BE200 needs Experimental */
		int hide = i <= 3 ? brcm || (i == 3 && ax) : intel;            /* 1-3 Intel drivers, 4-5 Broadcom */
		if (it) mBool(it, "setHidden:", hide);
		if (hide && i == sel) mLong(gWmode, "selectItemAtIndex:", 0);
	}
}
static void wcChanged(id self, SEL _c, id sender) { wmodeSync(); }
/* the button beside the Wi-Fi pop-ups (on the same row: the window is already as tall as 1280 x 800 allows) */
static void wxAddButton(void) {
	NSRect b = ui_rect(gWmode, "frame");
	gWxBtn = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(b.origin.x + b.size.width + 8, b.origin.y, 120, 22));
	m1(gWxBtn, "setTitle:", ns("Extra Options\xE2\x80\xA6"));
	mLong(gWxBtn, "setBezelStyle:", 1);
	mLong(m0(gWxBtn, "cell"), "setControlSize:", 1);
	m1(gWxBtn, "setFont:", font(11.0, 0));
	m0(gWxBtn, "sizeToFit");
	m1(gWxBtn, "setTarget:", gTarget);
	mSel(gWxBtn, "setAction:", S("wxOpen:"));
	m1(gWxBtn, "setToolTip:", ns("Show the extra Wi-Fi and Bluetooth settings this card and driver can use."));
	m1(gView, "addSubview:", gWxBtn);
	m0(gWxBtn, "release");
	NSRect r = ui_rect(gWxBtn, "frame");
	if (r.origin.x + r.size.width > W - 20) {       /* no room: shrink the driver pop-up */
		b.size.width -= r.origin.x + r.size.width - (W - 20);
		ui_setFrame(gWmode, b);
		r.origin.x = b.origin.x + b.size.width + 8;
		ui_setFrame(gWxBtn, r);
	}
	char probe[1200];
	snprintf(probe, sizeof(probe), "%s/EXTRAS.tsv", gPayload);
	if (access(probe, 4) != 0) {
		gWxMissing = 1;
		mBool(gWxBtn, "setEnabled:", 0);
		m1(gWxBtn, "setToolTip:", ns("This installer has no Wi-Fi extra options (EXTRAS.tsv is missing)."));
	}
}
