/* xps_combojack.inc - xps-cj1 (10 Dec 2026): Sound > Headphone Jack and Headset Buttons.
 * Shows what the jack helper (xps-combojack, root LaunchDaemon) sees and keeps its settings in
 * /Library/Application Support/XPSSMC/combojack.conf (root:admin 0664: an administrator's pane can write it; the
 * helper is told through notify(3) "org.xpssmc.combojack.conf"). The cards take the place of the VoodooHDA note, so
 * they show only with AppleHDA and with the helper installed (its state file is there). */
extern uint32_t notify_post(const char *name);
extern int atoi(const char *);
#define CJ_CONF "/Library/Application Support/XPSSMC/combojack.conf"
#define CJ_STATE "/Library/Application Support/XPSSMC/combojack.state"
enum { CJ_BOX, CJ_NOW, CJ_MODE, CJ_MIC, CJ_NOTICE, CJ_BTN, CJ_LEARN, CJ_LEARNTXT, CJ_CLICKS, CJ_REST, CJ_N };
static id gCj[3][CJ_N];
static struct { char mode[16]; int mic, buttons, notice, learn; char sig[3][24]; } gCjC;
static double gCjHold;                             /* a switch the user just moved is theirs until then */

static int cjKv(const char *path, const char *key, char *out, size_t sz) {
	char line[200];
	size_t kl = strlen(key);
	FILE *f = fopen(path, "r");
	int found = 0;
	out[0] = 0;
	if (!f)
		return 0;
	while (!found && fgets(line, sizeof(line), f))
		if (!strncmp(line, key, kl) && line[kl] == '=') {
			char *nl = strchr(line, '\n');
			if (nl)
				*nl = 0;
			snprintf(out, sz, "%s", line + kl + 1);
			found = 1;
		}
	fclose(f);
	return found;
}
static void cjConfRead(void) {
	char v[32];
	snprintf(gCjC.mode, sizeof(gCjC.mode), "%s", cjKv(CJ_CONF, "mode", v, sizeof(v)) ? v : "auto");
	gCjC.mic = cjKv(CJ_CONF, "mic", v, sizeof(v)) ? atoi(v) != 0 : 1;
	gCjC.buttons = cjKv(CJ_CONF, "buttons", v, sizeof(v)) ? atoi(v) != 0 : 1;
	gCjC.notice = cjKv(CJ_CONF, "notice", v, sizeof(v)) ? atoi(v) != 0 : 1;
	gCjC.learn = cjKv(CJ_CONF, "learn", v, sizeof(v)) ? atoi(v) != 0 : 0;
	static const char *sk[3] = {"sig.play", "sig.volup", "sig.voldown"};
	for (int i = 0; i < 3; i++)
		cjKv(CJ_CONF, sk[i], gCjC.sig[i], sizeof(gCjC.sig[i]));
}
static int cjConfWrite(void) {
	FILE *f = fopen(CJ_CONF, "w");
	if (!f) {
		note("The headphone jack settings could not be saved (it needs an administrator account).");
		return -1;
	}
	char b[400];
	snprintf(b, sizeof(b), "mode=%s\nmic=%d\nbuttons=%d\nnotice=%d\nlearn=%d\nsig.play=%s\nsig.volup=%s\nsig.voldown=%s\n",
		gCjC.mode, gCjC.mic, gCjC.buttons, gCjC.notice, gCjC.learn, gCjC.sig[0], gCjC.sig[1], gCjC.sig[2]);
	fputs(b, f);
	fclose(f);
	notify_post("org.xpssmc.combojack.conf");
	gCjHold = CFAbsoluteTimeGetCurrent() + 2.0;
	return 0;
}
static int cjInstalled(void) {
	char v[8];
	return cjKv(CJ_STATE, "version", v, sizeof(v));
}

/* jackrest1: the test add-on IOAudioHDA takes AppleALC's place, and these settings go through AppleALC. Installed as on
   (install-xps-efi's note) and AppleALC not running. Read once: both change only with a restart. */
static int cjRest(void) {                          /* what helper 1.8 and older leave to us */
	static int rest = -1;
	char l[300];
	if (rest >= 0)
		return rest;
	rest = 0;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f)
		return 0;
	while (!rest && fgets(l, sizeof(l), f))
		rest = !strncmp(l, "addon\tiohda\ton", 14);
	fclose(f);
	if (rest) {
		io_object_t s = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("ALCUserClientProvider"));
		if (s) {
			IOObjectRelease(s);
			rest = 0;
		}
	}
	return rest;
}
/* jackrest2: helper 1.9 names the driver it works through (alc, iohda or none); with iohda only Fuller bass rests */
static int gCjRest = -1, gCjBass;
/* bass2: IOAudioHDA "2.0.1 XPS 2" and later shapes the built-in speakers itself and says so */
static int cjIoHdaBass(void) {
	int has = 0;
	io_object_t o = IOServiceGetMatchingService(0, IOServiceMatching("IOAudioHDAController"));
	CFStringRef k = CFStringCreateWithCString(0, "IOAudioHDASpeakerSound", kCFStringEncodingUTF8);
	if (o && k) {
		CFTypeRef v = IORegistryEntryCreateCFProperty(o, k, 0, 0);
		if (v) {
			has = 1;
			CFRelease(v);
		}
	}
	if (k) CFRelease(k);
	if (o) IOObjectRelease(o);
	return has;
}
static void cjDriver(void) {
	char d[12];
	if (!cjKv(CJ_STATE, "driver", d, sizeof(d)))
		gCjRest = gCjBass = cjRest();
	else {
		gCjRest = !strcmp(d, "none");
		gCjBass = (!strcmp(d, "iohda") && !cjIoHdaBass()) || (gCjRest && cjRest());
	}
}
static int cjBassRest(void) {                      /* the jack cards' refresh keeps it up to date */
	if (gCjRest < 0)
		cjDriver();
	return gCjBass;
}
static int cjRefresh(int voodoo) {          /* 1 when the jack cards are showing */
	id *c = gCj[gU - gUIs];
	char kind[16], type[8], mic[12], learn[120], learned[8], t[160];
	int show = c[CJ_BOX] && !voodoo && cjInstalled();
	hide(c[CJ_BOX], !show);
	if (!show)
		return 0;
	cjDriver();
	int rest = gCjRest;
	if (rest && !cjRest())                         /* no driver, and not because of the add-on */
		setStr(c[CJ_REST], "setStringValue:", "The headphone jack settings rest: the sound driver they work with is not running.");
	hide(c[CJ_REST], !rest);
	hide(c[CJ_CLICKS], rest);
	hide(c[CJ_LEARN], rest);
	hide(c[CJ_LEARNTXT], rest);
	mBool(c[CJ_MODE], "setEnabled:", !rest);
	uiToggleEnable(c[CJ_MIC], !rest);
	uiToggleEnable(c[CJ_NOTICE], !rest);
	uiToggleEnable(c[CJ_BTN], !rest);
	cjKv(CJ_STATE, "kind", kind, sizeof(kind));
	cjKv(CJ_STATE, "type", type, sizeof(type));
	cjKv(CJ_STATE, "mic", mic, sizeof(mic));
	cjKv(CJ_STATE, "learn", learn, sizeof(learn));
	cjKv(CJ_STATE, "learned", learned, sizeof(learned));
	if (!strcmp(kind, "headset"))
		snprintf(t, sizeof(t), "Headset (%s)", !strcmp(type, "omtp") ? "older Nokia, Sony" : "Apple, Android");   /* jackrest1: fits */
	else if (!strcmp(kind, "headphones"))
		snprintf(t, sizeof(t), "Headphones");
	else
		snprintf(t, sizeof(t), "Nothing");
	setStr(c[CJ_NOW], "setStringValue:", rest ? DASH : t);
	setStr(c[CJ_NOW], "setToolTip:", !rest && !strcmp(kind, "headset") && !strcmp(mic, "jack") ? "In the headphone socket right now. Its microphone is in use." :
		"What is in the headphone socket right now.");
	if (CFAbsoluteTimeGetCurrent() >= gCjHold) {
		cjConfRead();
		static const char *modes[4] = {"auto", "headphones", "ctia", "omtp"};
		for (int i = 0; i < 4; i++)
			if (!strcmp(gCjC.mode, modes[i]))
				mLong(c[CJ_MODE], "selectItemAtIndex:", i);
		mLong(c[CJ_MIC], "setState:", gCjC.mic);
		mLong(c[CJ_NOTICE], "setState:", gCjC.notice);
		mLong(c[CJ_BTN], "setState:", gCjC.buttons);
	}
	int canLearn = !strcmp(kind, "headset") && gCjC.buttons;
	mBool(c[CJ_LEARN], "setEnabled:", canLearn || gCjC.learn);
	setStr(c[CJ_LEARN], "setTitle:", gCjC.learn ? "Stop" : "Learn Buttons\xE2\x80\xA6");
	if (gCjC.learn && learn[0] && strcmp(learn, "done"))
		snprintf(t, sizeof(t), "%s.", learn);
	else if (learned[0] == '1' || learned[1] == '1' || learned[2] == '1')
		snprintf(t, sizeof(t), "Learned: play %s" MID "volume up %s" MID "volume down %s",
			learned[0] == '1' ? "\xE2\x9C\x93" : DASH, learned[1] == '1' ? "\xE2\x9C\x93" : DASH, learned[2] == '1' ? "\xE2\x9C\x93" : DASH);
	else if (!canLearn)
		snprintf(t, sizeof(t), "Plug in a headset with buttons to teach them.");
	else
		snprintf(t, sizeof(t), "Volume buttons work once learned.");
	setStr(c[CJ_LEARNTXT], "setStringValue:", t);
	return 1;
}

static void cjBuild(id v, CGFloat yEnd) {
	static const char *modes[4] = {"Detect automatically", "Headphones, no mic", "Headset: Apple, Android",
		"Headset: Nokia, Sony"};
	id *c = gCj[gU - gUIs];
	id box = keep(flipView(R(0, yEnd + 4, CONT_W, CONT_H - yEnd - 4)));
	m1(v, "addSubview:", box);
	m0(box, "release");
	c[CJ_BOX] = box;
	CGFloat y = section(box, COL_L, 6, "Headphone Jack", MON_ICON_RADIO);
	if (DBG)                                       /* jackrest1: Debug has the sample rates above, so this goes on the title's line */
		c[CJ_NOW] = keep(label(box, R(COL_L + 118, 6, COL_W - 116, 17), DASH, 11.0, 0, grey(0.0), 1));
	else {
		label(box, R(COL_L - 2, y + 2, 84, 17), "Plugged in", 12.0, 0, grey(0.42), 0);
		c[CJ_NOW] = keep(label(box, R(COL_L + 82, y + 2, COL_W - 80, 17), DASH, 12.0, 0, grey(0.0), 1));
		y += 24;
	}
	setStr(c[CJ_NOW], "setToolTip:", "What is in the headphone socket right now.");
	c[CJ_MODE] = popupRow(box, COL_L, y, "Plug type", modes, 4, "cjMode:", 0);
	setStr(c[CJ_MODE], "setToolTip:", "Set a type by hand only if a headset\xE2\x80\x99s microphone or buttons don\xE2\x80\x99t work.");
	y += 28;
	c[CJ_MIC] = toggle(box, R(COL_L - 2, y, COL_W + 1, 22), "Use the headset\xE2\x80\x99s microphone", "cjSet:", 0);
	uiToggleTip(c[CJ_MIC], "Turn off to leave a headset\xE2\x80\x99s microphone unused, for example when it sounds poor.");
	y += 24;
	c[CJ_NOTICE] = toggle(box, R(COL_L - 2, y, COL_W + 1, 22), "Show what is plugged in", "cjSet:", 2);
	uiToggleTip(c[CJ_NOTICE], "A short message on screen when headphones or a headset go in.");
	y += 28;
	endCard(box, y);
	CGFloat yl = y;
	y = section(box, COL_R, 6, "Headset Buttons", MON_ICON_PLAY);
	c[CJ_BTN] = toggle(box, R(COL_R - 2, y, COL_W + 1, 22), "Buttons control music and volume", "cjSet:", 1);
	uiToggleTip(c[CJ_BTN], "Lets a headset\xE2\x80\x99s cable buttons play, pause, skip tracks and turn the volume up or down.");
	y += 26;
	c[CJ_CLICKS] = keep(wrapped(box, R(COL_R - 2, y, COL_W + 2, DBG ? 18 : 28), "Middle button: 1 click play or pause, 2 skip, 3 go back."));
	c[CJ_REST] = keep(wrapped(box, R(COL_R - 2, y, COL_W + 2, 52), "The headphone jack settings rest while the test sound driver "
		"(IOAudioHDA) is on. To switch it off: Install XPS EFI, Advanced, Test Add-ons."));
	mBool(c[CJ_REST], "setHidden:", 1);
	y += DBG ? 20 : 30;
	c[CJ_LEARN] = keep(button(box, R(COL_R - 6, y, 128, 26), "Learn Buttons\xE2\x80\xA6", "cjLearn:", 0));
	setStr(c[CJ_LEARN], "setToolTip:", "Teaches the laptop this headset\xE2\x80\x99s buttons: press each one when the line beside "
		"it asks.");
	c[CJ_LEARNTXT] = keep(wrapped(box, R(COL_R + 124, y + 1, COL_W - 124, 28), ""));
	y += 32;
	endCard(box, y > yl ? y : yl);
	mBool(box, "setHidden:", 1);
}

static void cjMode(id self, SEL _cmd, id sender) {
	static const char *modes[4] = {"auto", "headphones", "ctia", "omtp"};
	long i = mGetLong(sender, "indexOfSelectedItem");
	if (i < 0 || i > 3)
		return;
	cjConfRead();
	snprintf(gCjC.mode, sizeof(gCjC.mode), "%s", modes[i]);
	if (!cjConfWrite())
		note(i ? "Plug type set: the jack switches now." : "Plug type: detected each time something is plugged in.");
}
static void cjSet(id self, SEL _cmd, id sender) {
	long tag = mGetLong(sender, "tag");
	int on = mGetLong(sender, "state") != 0;
	cjConfRead();
	if (tag == 0) gCjC.mic = on;
	else if (tag == 1) gCjC.buttons = on;
	else gCjC.notice = on;
	cjConfWrite();
}
static void cjLearn(id self, SEL _cmd, id sender) {
	cjConfRead();
	gCjC.learn = !gCjC.learn;
	if (!cjConfWrite())
		note(gCjC.learn ? "Press each button when the line next to it asks." : "Stopped learning the buttons.");
	gCjHold = 0;
}
