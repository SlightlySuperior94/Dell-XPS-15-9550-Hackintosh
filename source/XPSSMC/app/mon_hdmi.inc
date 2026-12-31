/* hdmi30 (owner 23 Dec 2026).
   The laptop's own HDMI port is HDMI 1.4: 300 MHz at most, so 4K stops at 30 Hz. WhateverGreen's pixel clock override, which
   the built-in 4K panel needs, raises the limit on every port, so macOS picks 4K at 60 Hz there. When a screen
   comes up on that port with more than 300 MHz, this takes the same size at the highest rate that fits and has macOS remember
   it for that screen. hdmi30c: after a change of resolution too, since a new size comes back at 60 Hz (logs of 23 Dec 18:41).
   USB-C is never touched. One-shot timer, nothing runs while no screen is plugged in. Pref HdmiLimit = 0 turns it off. */
#include "mon_hdmi_pick.h"
extern CFDictionaryRef CFDictionaryCreate(CFAllocatorRef a, const void **k, const void **v, CFIndex n, const void *kcb, const void *vcb);
extern const CFBooleanRef kCFBooleanTrue;
static CFRunLoopTimerRef gHdmiTimer;
static int gHdmiStep;                              /* looks done since the screen came up */
static int gHdmiTries;                             /* changes since the port last had a mode that fits */
static int gHdmiNum;                               /* changes in the minute that began at gHdmiAt */
static double gHdmiAt, gHdmiLast;                  /* that minute, the last change */
static void hdmiArm(double s) {
	if (gHdmiTimer) CFRunLoopTimerSetNextFireDate(gHdmiTimer, CFAbsoluteTimeGetCurrent() + s);
}
static void hdmiFix(uint32_t ven, uint32_t mod, double clock) {
	void *me = (void *)-2;                         /* RTLD_DEFAULT */
	int (*list)(uint32_t, uint32_t *, uint32_t *) = (int (*)(uint32_t, uint32_t *, uint32_t *))dlsym(me, "CGGetOnlineDisplayList");
	uint32_t (*cven)(uint32_t) = (uint32_t (*)(uint32_t))dlsym(me, "CGDisplayVendorNumber");
	uint32_t (*cmod)(uint32_t) = (uint32_t (*)(uint32_t))dlsym(me, "CGDisplayModelNumber");
	CFArrayRef (*all)(uint32_t, CFTypeRef) = (CFArrayRef (*)(uint32_t, CFTypeRef))dlsym(me, "CGDisplayCopyAllDisplayModes");
	CFTypeRef (*cur)(uint32_t) = (CFTypeRef (*)(uint32_t))dlsym(me, "CGDisplayCopyDisplayMode");
	size_t (*w)(CFTypeRef) = (size_t (*)(CFTypeRef))dlsym(me, "CGDisplayModeGetWidth");
	size_t (*h)(CFTypeRef) = (size_t (*)(CFTypeRef))dlsym(me, "CGDisplayModeGetHeight");
	size_t (*pw)(CFTypeRef) = (size_t (*)(CFTypeRef))dlsym(me, "CGDisplayModeGetPixelWidth");
	size_t (*ph)(CFTypeRef) = (size_t (*)(CFTypeRef))dlsym(me, "CGDisplayModeGetPixelHeight");
	double (*hz)(CFTypeRef) = (double (*)(CFTypeRef))dlsym(me, "CGDisplayModeGetRefreshRate");
	uint32_t (*fl)(CFTypeRef) = (uint32_t (*)(CFTypeRef))dlsym(me, "CGDisplayModeGetIOFlags");
	unsigned char (*gui)(CFTypeRef) = (unsigned char (*)(CFTypeRef))dlsym(me, "CGDisplayModeIsUsableForDesktopGUI");
	int (*beg)(void **) = (int (*)(void **))dlsym(me, "CGBeginDisplayConfiguration");
	int (*cfg)(void *, uint32_t, CFTypeRef, CFTypeRef) = (int (*)(void *, uint32_t, CFTypeRef, CFTypeRef))dlsym(me, "CGConfigureDisplayWithDisplayMode");
	int (*fin)(void *, uint32_t) = (int (*)(void *, uint32_t))dlsym(me, "CGCompleteDisplayConfiguration");
	int (*can)(void *) = (int (*)(void *))dlsym(me, "CGCancelDisplayConfiguration");
	if (!list || !cven || !cmod || !all || !cur || !w || !h || !pw || !ph || !hz || !fl || !gui || !beg || !cfg || !fin || !can)
		return;                                    /* sym-ok: all tested here */
	uint32_t ids[16], n = 0, d = 0, hits = 0;
	if (list(16, ids, &n)) return;
	for (uint32_t i = 0; i < n; i++)
		if (cven(ids[i]) == ven && cmod(ids[i]) == mod) { d = ids[i]; hits++; }
	if (hits != 1) {                               /* two of the same model: which one is on HDMI is not known */
		syslog(LOGN, "XPSSMC: displays (HDMI): %u screens of this model, mode left alone", (unsigned)hits);
		return;
	}
	const CFStringRef *kp = (const CFStringRef *)dlsym(me, "kCGDisplayShowDuplicateLowResolutionModes");   /* sym-ok: tested. hdmi30b: the
	   constant itself, the lookup is by address; without it the Retina modes are not in the list */
	CFStringRef k = kp ? *kp : 0;
	const void *ks[1] = {k}, *vs[1] = {kCFBooleanTrue};
	CFDictionaryRef o = k ? CFDictionaryCreate(0, ks, vs, 1, 0, 0) : 0;
	CFArrayRef a = all(d, o);
	CFTypeRef c = cur(d);
	static HdmiMode m[512];
	int cnt = a ? (int)CFArrayGetCount(a) : 0, pick = -1;
	if (cnt > 512) cnt = 512;
	for (int i = 0; i < cnt; i++) {
		CFTypeRef x = CFArrayGetValueAtIndex(a, i);
		m[i] = (HdmiMode){(long)w(x), (long)h(x), (long)pw(x), (long)ph(x), hz(x), gui(x) && !(fl(x) & 0x40)};   /* 0x40: interlaced */
	}
	if (c) {
		HdmiMode now = {(long)w(c), (long)h(c), (long)pw(c), (long)ph(c), hz(c), 1};
		void *tx = 0;
		int e = -1;
		pick = hdmiPick(m, cnt, &now, clock);
		if (pick >= 0 && !beg(&tx)) {
			e = cfg(tx, d, CFArrayGetValueAtIndex(a, pick), 0);
			if (e) can(tx);
			else e = fin(tx, 2);                   /* 2 = permanently: macOS starts this screen so next time */
		}
		syslog(LOGN, "XPSSMC: displays (HDMI): %ld x %ld (%ld pixels) at %d Hz needs %d MHz, the port does 300; %s %ld x %ld at %d Hz (%d modes, result %d)",
			now.w, now.h, now.pw, (int)(now.hz + 0.5), (int)(clock / 1e6), pick >= 0 ? "set to" : "nothing that fits, stays",
			pick >= 0 ? m[pick].w : now.w, pick >= 0 ? m[pick].h : now.h, (int)((pick >= 0 ? m[pick].hz : now.hz) + 0.5), cnt, e);
		CFRelease(c);
	}
	if (a) CFRelease(a);
	if (o) CFRelease(o);
}
static void hdmiTimer(CFRunLoopTimerRef t, void *info) {
	uint32_t ven = 0, mod = 0;
	double clock = 0, woke = wokeAgo();            /* mon_ddc.inc */
	if (woke < 6.5) {                              /* hdmi30b: nothing goes to an outside screen in the first 6 s after a wake */
		hdmiArm(6.5 - woke);
		return;
	}
	if (gFusBg || !mon_pref_get_int("HdmiLimit", 0, 1, 1) || !disp_hdmi(&ven, &mod, &clock))
		return;
	if (clock <= HDMI_MAX_CLOCK) {
		if (gHdmiTries) syslog(LOGN, "XPSSMC: displays (HDMI): now %d MHz", (int)(clock / 1e6));
		gHdmiTries = 0;
	} else if (gHdmiTries < 3) {                   /* never a loop: 3 in a row that don't help, 6 a minute at most */
		double now = CFAbsoluteTimeGetCurrent();
		if (now - gHdmiAt > 60.0) {
			gHdmiAt = now;
			gHdmiNum = 0;
		}
		if (gHdmiNum >= 6) {
			hdmiArm(61.0 - (now - gHdmiAt));
			return;
		}
		gHdmiLast = now;
		gHdmiNum++;
		gHdmiTries++;
		hdmiFix(ven, mod, clock);
		hdmiArm(2.5);
		return;
	}
	if (++gHdmiStep < 2) hdmiArm(4.0);             /* the driver may set the mode a little later: one more look */
}
static void hdmiKick(void) {
	gHdmiStep = 0;
	hdmiArm(1.5);
}
static void hdmiBack(void) { hdmiKick(); }          /* a user switch */
static void hdmiReconf(uint32_t display, uint32_t flags, void *info) {
	if (flags & 1) return;                         /* before the change */
	if ((flags & 0x10) || CFAbsoluteTimeGetCurrent() - gHdmiLast > 10.0)   /* kCGDisplayAddFlag, or a change of the user's */
		gHdmiTries = 0;
	if (flags & 0x18) hdmiKick();                  /* or kCGDisplaySetModeFlag, our own change included */
}
static void hdmiWatch(void) {
	int (*reg)(void (*)(uint32_t, uint32_t, void *), void *) =
		(int (*)(void (*)(uint32_t, uint32_t, void *), void *))dlsym((void *)-2, "CGDisplayRegisterReconfigurationCallback");
	gHdmiTimer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 1.0e9, 1.0e9, 0, 0, hdmiTimer, 0);
	if (!gHdmiTimer) return;
	CFRunLoopAddTimer(CFRunLoopGetMain(), gHdmiTimer, kCFRunLoopCommonModes);
	if (reg) reg(hdmiReconf, 0);                   /* sym-ok: 10.3+, NULL-checked */
	hdmiKick();
}
