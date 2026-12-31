/* mon_awake.inc - "Keep Awake" (Caffeine-style), included by mon_app.c just before tick().
 *
 * Owner, 10 Dec 2026: keep the laptop awake on request, on every OS X / macOS from 10.4, with timings and an option to
 * stay awake with the lid closed. Off at every start; nothing of it survives a quit or a crash (the lid setting is put
 * back at start and at quit), so the standing rule holds: nothing we ship keeps a laptop awake unless the user asks.
 *
 * How, per OS:
 *   10.6+  IOPMAssertionCreateWithName: NoIdleSleepAssertion, plus NoDisplaySleepAssertion with "Keep the Display On".
 *   10.5   IOPMAssertionCreate (same types; NoDisplaySleep may be missing there: then the tick below keeps it on).
 *   10.4   no assertions: UpdateSystemActivity (OverallAct, or UsrActivity for the display) every 20 s from tick().
 *   Lid    IOPMrootDomain's user client, selector kPMSetClamshellSleepState (12): 1 = a closed lid does not sleep.
 *          Kernels without it answer an error at start (probe with 0, which is also the reset); the item is then
 *          disabled. No root needed (RootDomainUserClient does no privilege check for it).
 * Guards (on by default): stop at AwakeBatteryStop % on battery (20; 0 = never), and with the lid closed stop when the
 * hottest core reaches 95 C (a laptop in a bag). The low-battery sleep (batteryGuard) is not affected.
 * Preferences (org.xpssmc.monitor): see build/menu-readings/CONTRACT.md, Keep Awake (settings, AwakeCommand from the
 * pane, AwakeActive / AwakeUntil written here). */

#define AW_LOG 5
#ifdef __i386__
#define AW_CLASSIC gClassic                        /* integrate: 10.4 menu items (no setHidden: / isHidden / indentation) */
#else
#define AW_CLASSIC 0
#endif
static int gAwOn, gAwMin;                          /* on; the chosen length in minutes (0 = until turned off) */
static CFAbsoluteTime gAwUntil;                    /* 0 = no end */
static unsigned int gAwIdle, gAwDisp;              /* assertion ids (0 = none) */
static int gAwTickle, gAwLidOn, gAwLidOk = -1;     /* UpdateSystemActivity fallback: 1 system, 2 display; lid state;
                                                      lid support -1 unknown, 0 no, 1 yes */
static id gAwItem, gAwState, gAwOff, gAwFor[6], gAwDispItem, gAwLidItem, gAwBatItem;
static CFRunLoopTimerRef gAwTimer;
static const int gAwMins[6] = {0, 15, 30, 60, 120, 300};

static int awPref(const char *k, int lo, int hi, int def) { return mon_pref_get_int(k, lo, hi, def); }

static int awLid(int on) {                         /* 0 ok */
	typedef int (*SvcOpen)(io_object_t, unsigned int, unsigned int, unsigned int *);
	typedef int (*CallScalar)(unsigned int, unsigned int, const uint64_t *, unsigned int, uint64_t *, unsigned int *);
	typedef int (*SvcClose)(unsigned int);
	typedef unsigned int (*TaskSelf)(void);
	extern void *dlsym(void *, const char *);
	SvcOpen o = (SvcOpen)dlsym((void *)-2, "IOServiceOpen");
	CallScalar c = (CallScalar)dlsym((void *)-2, "IOConnectCallScalarMethod");   /* 10.5+ */
	SvcClose cl = (SvcClose)dlsym((void *)-2, "IOServiceClose");
	TaskSelf ts = (TaskSelf)dlsym((void *)-2, "mach_task_self");
	if (!o || !c || !cl || !ts)
		return -1;
	io_object_t s = IOServiceGetMatchingService(0, IOServiceMatching("IOPMrootDomain"));
	if (!s)
		return -1;
	unsigned int conn = 0;
	int r = o(s, ts(), 0, &conn);
	IOObjectRelease(s);
	if (r || !conn)
		return -1;
	uint64_t in = on ? 1 : 0;
	unsigned int nout = 0;
	r = c(conn, 12 /* kPMSetClamshellSleepState */, &in, 1, 0, &nout);
	cl(conn);
	return r;
}
static void awSetLid(int on) {
	if (gAwLidOk == 0 || on == gAwLidOn)
		return;
	int r = awLid(on);
	if (r == 0)
		gAwLidOn = on;
	syslog(AW_LOG, "XPSSMC: keep awake: a closed lid %s (%s)", on ? "keeps it awake" : "sleeps it again",
		r == 0 ? "ok" : "the system refused");
}
static unsigned int awAssert(const char *type) {
	extern void *dlsym(void *, const char *);
	typedef int (*WithName)(CFStringRef, unsigned int, CFStringRef, unsigned int *);
	typedef int (*Plain)(CFStringRef, unsigned int, unsigned int *);
	WithName wn = (WithName)dlsym((void *)-2, "IOPMAssertionCreateWithName");      /* 10.6+ */
	Plain pl = (Plain)dlsym((void *)-2, "IOPMAssertionCreate");                    /* 10.5 */
	CFStringRef t = CFStringCreateWithCString(0, type, kCFStringEncodingUTF8);
	CFStringRef n = CFStringCreateWithCString(0, "XPSSMC Keep Awake (chosen in the menu bar)", kCFStringEncodingUTF8);
	unsigned int id_ = 0;
	int r = -1;
	if (t && wn)
		r = wn(t, 255 /* kIOPMAssertionLevelOn */, n, &id_);
	else if (t && pl)
		r = pl(t, 255, &id_);
	if (t) CFRelease(t);
	if (n) CFRelease(n);
	return r == 0 ? id_ : 0;
}
static void awRelease(unsigned int *id_) {
	extern void *dlsym(void *, const char *);
	int (*rel)(unsigned int) = (int (*)(unsigned int))dlsym((void *)-2, "IOPMAssertionRelease");
	if (*id_ && rel)
		rel(*id_);
	*id_ = 0;
}
static void awTickle(void) {                       /* 10.4, and wherever an assertion was refused */
	extern void *dlsym(void *, const char *);
	static CFAbsoluteTime last;
	CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
	if (!gAwOn || !gAwTickle || (now - last < 20.0 && now >= last))
		return;
	last = now;
	short (*usa)(unsigned char) = (short (*)(unsigned char))dlsym((void *)-2, "UpdateSystemActivity");
	if (usa)
		usa(gAwTickle == 2 ? 1 /* UsrActivity: the display too */ : 0 /* OverallAct */);
}

static void awMenu(void);
static void awStop(const char *why);
static void awEnd(CFRunLoopTimerRef t, void *info) { awStop("the time is up"); }
static void awStart(int minutes) {
	if (gFusBg) {                                  /* fus1: never from a background session; taken when the user returns */
		gFusAwUntil = minutes ? CFAbsoluteTimeGetCurrent() + minutes * 60.0 : 0;
		return;
	}
	int disp = awPref("AwakeDisplay", 0, 1, 1);
	awRelease(&gAwIdle);
	awRelease(&gAwDisp);
	gAwTickle = 0;
	gAwIdle = awAssert("NoIdleSleepAssertion");
	if (disp)
		gAwDisp = awAssert("NoDisplaySleepAssertion");
	if (!gAwIdle || (disp && !gAwDisp))
		gAwTickle = disp ? 2 : 1;
	gAwOn = 1;
	gAwMin = minutes;
	if (gAwTimer) {
		CFRunLoopTimerInvalidate(gAwTimer);
		CFRelease(gAwTimer);
		gAwTimer = 0;
	}
	gAwUntil = minutes ? CFAbsoluteTimeGetCurrent() + minutes * 60.0 : 0;
	if (minutes) {                                 /* one timer, only while a timed keep-awake runs */
		gAwTimer = CFRunLoopTimerCreate(0, gAwUntil, 0, 0, 0, awEnd, 0);
		if (gAwTimer)
			CFRunLoopAddTimer(CFRunLoopGetMain(), gAwTimer, kCFRunLoopCommonModes);
	}
	awSetLid(awPref("AwakeLid", 0, 1, 0));
	awTickle();
	syslog(AW_LOG, "XPSSMC: keep awake: on %s%d min (display %s, closed lid %s, battery stop %d %%; %s)",
		minutes ? "for " : "until turned off, ", minutes, disp ? "on" : "may sleep", gAwLidOn ? "stays awake" : "sleeps",
		awPref("AwakeBatteryStop", 0, 50, 20), gAwTickle ? "activity ticks" : "power assertions");
	mon_pref_set_int("AwakeActive", 1);
	mon_pref_set_int("AwakeUntil", gAwUntil > 0 ? (int)gAwUntil : 0);
	awMenu();
	refresh();                                     /* the cup at once */
}
static void awStop(const char *why) {
	gFusAwUntil = -1;                              /* fus1c: turned off (also from the background): not taken back */
	if (!gAwOn)
		return;
	gAwOn = 0;
	awRelease(&gAwIdle);
	awRelease(&gAwDisp);
	gAwTickle = 0;
	if (gAwTimer) {
		CFRunLoopTimerInvalidate(gAwTimer);
		CFRelease(gAwTimer);
		gAwTimer = 0;
	}
	awSetLid(0);
	syslog(AW_LOG, "XPSSMC: keep awake: off (%s)", why);
	mon_pref_set_int("AwakeActive", 0);
	mon_pref_set_int("AwakeUntil", 0);
	awMenu();
	refresh();
}

/* every tick: the 10.4 fallback, and the guards */
static double gAwStart;                         /* awake2: when this app started */
static void awCommand(void) {                     /* the pane's AwakeCommand, once per new stamp */
	static char seen[64];
	static int first = 1;
	char c[64];
	int was = first;                               /* the start call clears it even when the key is empty */
	first = 0;
	if (mon_pref_get_str("AwakeCommand", c, sizeof(c)) != 0 || !c[0] || !strcmp(c, seen))
		return;
	snprintf(seen, sizeof(seen), "%s", c);
	if (was)                                       /* left over from before this start: remembered, not acted on */
		return;
	{   /* awake2: the stamp ("<what>/<CFAbsoluteTime>-<seq>") must be after this app started; the first read above can
	       come back empty before cfprefsd is up after a restart, and then the old command looked new */
		static double t0;
		if (!t0) t0 = gAwStart;
		const char *sl = strchr(c, '/');
		double st = sl ? strtod(sl + 1, 0) : 0;
		if (st < t0 - 2.0) {
			syslog(AW_LOG, "XPSSMC: keep awake: ignored a request from before this start (%s)", c);
			return;
		}
	}
	if (!strncmp(c, "off", 3))
		awStop("turned off in the preference pane");
	else {
		int m = 0;
		for (const char *p = c; *p >= '0' && *p <= '9'; p++)
			m = m * 10 + (*p - '0');
		awStart(m == 15 || m == 30 || m == 60 || m == 120 || m == 300 ? m : 0);
	}
}
static void tickSoon(void);                        /* mon_app.c */
static void awNote(CFNotificationCenterRef c, void *obs, CFStringRef name, const void *object, CFDictionaryRef info) {
	CFStringRef a = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	if (a) { CFPreferencesAppSynchronize(a); CFRelease(a); }
	tickSoon();
}
static void awWatch(void) {                       /* br: the pane posts this after AwakeCommand: act now, not at the next tick */
	extern void *dlsym(void *, const char *);
	CFStringRef n = CFStringCreateWithCString(0, "org.xpssmc.monitor.awake", kCFStringEncodingUTF8);
	if (!n) return;
	CFNotificationCenterRef (*dc)(void) =
		(CFNotificationCenterRef (*)(void))dlsym((void *)-2, "CFNotificationCenterGetDarwinNotifyCenter");
	CFNotificationCenterRef c = dc ? dc() : 0;     /* sym-ok: CoreFoundation 10.4+, NULL-checked (as ddcWatch) */
	if (c)
		CFNotificationCenterAddObserver(c, 0, awNote, n, 0, 4 /* CFNotificationSuspensionBehaviorDeliverImmediately */);
	CFRelease(n);
}
static void awakeTick(void) {                   /* XPS: from tick(), every 5 s at most, sooner after awNote */
	awCommand();
	if (!gAwOn)
		return;
	awTickle();
	if (gAwUntil > 0 && CFAbsoluteTimeGetCurrent() >= gAwUntil) {   /* the timer may be late under App Nap */
		awStop("the time is up");
		return;
	}
	int stop = awPref("AwakeBatteryStop", 0, 50, 20);
	if (stop > 0 && gR.bat_present > 0 && !gR.bat_ac && gR.bat_max > 0 && gR.bat_cur >= 0 &&
		gR.bat_cur * 100 / gR.bat_max <= stop) {
		char b[160];
		snprintf(b, sizeof(b), "The battery is at %d %%, so this laptop can sleep again as usual.", stop);
		mon_notice("Keep awake stopped", "Keep Awake Stopped", b);
		awStop("battery low");
		return;
	}
	if (gAwLidOn && gR.lid == 0) {
		int t = gR.cpu_t[0] > gR.cpu_t[1] ? gR.cpu_t[0] : gR.cpu_t[1];
		if (t >= 95 && t < 200) {
			mon_notice("Keep awake stopped", "Keep Awake Stopped",
				"The lid is closed and the processor reached 95 \xC2\xB0" "C, so this laptop can sleep to cool down.");
			awStop("too hot with the lid closed");
		}
	}
}

/* ---- menu ---- */
static void awMenu(void) {
	if (!gAwItem)
		return;
	char b[96];
	if (!gAwOn)
		snprintf(b, sizeof(b), "Off");
	else if (gAwUntil > 0) {
		long left = (long)((gAwUntil - CFAbsoluteTimeGetCurrent() + 59.0) / 60.0);
		if (left < 1) left = 1;
		if (left >= 60)
			snprintf(b, sizeof(b), "On: %ld h %ld min left", left / 60, left % 60);
		else
			snprintf(b, sizeof(b), "On: %ld min left", left);
	} else
		snprintf(b, sizeof(b), "On until turned off");
	m1(gAwState, "setTitle:", ns(b));
	m1(gAwItem, "setTitle:", ns(gAwOn ? "Keeping Awake" : "Keep Awake"));
	if (AW_CLASSIC)                                /* integrate: 10.4 menu items have no setHidden: */
		mBool(gAwOff, "setEnabled:", gAwOn);
	else
		mBool(gAwOff, "setHidden:", !gAwOn);
	for (int i = 0; i < 6; i++)
		mLong(gAwFor[i], "setState:", gAwOn && gAwMin == gAwMins[i]);
	mLong(gAwDispItem, "setState:", awPref("AwakeDisplay", 0, 1, 1));
	mLong(gAwLidItem, "setState:", gAwLidOk != 0 && awPref("AwakeLid", 0, 1, 0));
	mBool(gAwLidItem, "setEnabled:", gAwLidOk != 0);
	mLong(gAwBatItem, "setState:", awPref("AwakeBatteryStop", 0, 50, 20) > 0);
}
static void aAwake(id self, SEL _c, id sender) {
	long tag = mGetLong(sender, "tag");
	if (tag < 0)
		awStop("turned off in the menu");
	else
		awStart((int)tag);
}
static void aAwakeOpt(id self, SEL _c, id sender) {
	long tag = mGetLong(sender, "tag");
	if (tag == 1)
		mon_pref_set_int("AwakeDisplay", !awPref("AwakeDisplay", 0, 1, 1));
	else if (tag == 2) {
		int on = !awPref("AwakeLid", 0, 1, 0);
		mon_pref_set_int("AwakeLid", on);
		if (gAwOn)
			awSetLid(on);
	} else if (tag == 3)
		mon_pref_set_int("AwakeBatteryStop", awPref("AwakeBatteryStop", 0, 50, 20) > 0 ? 0 : 20);
	if (gAwOn && tag == 1)
		awStart(gAwUntil > 0 ? (int)((gAwUntil - CFAbsoluteTimeGetCurrent() + 59.0) / 60.0) : 0);   /* same end time */
	awMenu();
}
static void awBuildMenu(id menu) {
	static const char *t[6] = {"Until Turned Off", "For 15 Minutes", "For 30 Minutes", "For 1 Hour", "For 2 Hours",
		"For 5 Hours"};
	gAwItem = addItem(menu, "Keep Awake", 0, 0);
	id sm = m0(m0(C("NSMenu"), "alloc"), "init");
	m1(sm, "setAutoenablesItems:", 0);
	gAwState = addItem(sm, "Off", 0, 0);
	mBool(gAwState, "setEnabled:", 0);
	gAwOff = addItem(sm, "Turn Off", "awake:", -1);
	addSeparator(sm);
	for (int i = 0; i < 6; i++)
		gAwFor[i] = addItem(sm, t[i], "awake:", gAwMins[i]);
	addSeparator(sm);
	gAwDispItem = addItem(sm, "Keep the Display On", "awakeOpt:", 1);
	gAwLidItem = addItem(sm, "Stay Awake With the Lid Closed", "awakeOpt:", 2);
	m1(gAwLidItem, "setToolTip:", ns(gAwLidOk == 0 ? "macOS on this laptop can\xE2\x80\x99" "t stay awake with the lid closed." :
		"Keeps this laptop running with the lid shut. It still sleeps on low battery or when it gets too "
		"hot."));   /* lay1a: shorter */
	gAwBatItem = addItem(sm, "Stop at 20 % Battery", "awakeOpt:", 3);
	m1(gAwItem, "setSubmenu:", sm);
	m0(sm, "release");
	awMenu();
}
/* start: the lid setting back to normal (a crash may have left it on), which also tells whether the kernel has it */
static void awakeInit(void) {
	gAwStart = CFAbsoluteTimeGetCurrent();      /* awake2 */
	gAwLidOk = awLid(0) == 0 ? 1 : 0;
	gAwLidOn = 0;
	mon_pref_set_int("AwakeActive", 0);
	mon_pref_set_int("AwakeUntil", 0);
	awCommand();                                   /* remember the stamp that is there now */
	awWatch();
	syslog(AW_LOG, "XPSSMC: keep awake: off at start; closed-lid option %s", gAwLidOk ? "available" : "not on this system");
}
