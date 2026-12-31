/* mon_ddc.inc - external monitors and TVs in the XPSSMC menu (ddc1x r8, 22 Dec 2026; ddc_core.c does the bus, the same
   file as AspireSMC's common/ddc_core.c). Owner 17 Dec: full DDC/CI monitor / TV control on the Acer AND the
   XPS, the external screens' brightness following the main slider and keys. Port of AspireSMC menubar/mon_ddc.inc v11b:
   - Under "Unlock Full Brightness": one row per external screen (its name, then a slider between the two suns), and a
     "<screen> Sound & Input" item (Volume, Mute, Contrast, the screen's inputs). Nothing without an external screen.
   - Sync (pref DDCSync, on by default): the built-in brightness, however it changed (keys, this menu, the pane, Control
     Center), goes to every external screen. No timer of its own (r8, battery): a brightness key (mediaTap) or the first
     change seen starts a short 0.5 s follow, otherwise the level is read on the ticks the app makes anyway, at most
     every 2 s. mon_read_quick never returns the brightness on the XPS, hence mon_read_bright.
   - A screen that does not take DDC: dimmed in software (gamma), pref DDCSoftDim 0 never / 1 automatically / 2 always.
     The menu app owns the gamma; the pane's level reaches it through DDCSoftPct.<vendor>.<model>.<serial>.
   - XPS rule: framebuffer I2C only (USB-C DP and HDMI framebuffers), no HID, no USB. No bus traffic and no gamma from
     "going to sleep" until 12 s after the wake notice: XPSSMC's own re-probes of the USB-C / HDMI framebuffers at
     1.5 / 4 / 9 s are over by then. Then the screens are looked for again.
   - Not in a background login session (fus1c). */
#include "ddc_core.h"

#define DDC_IT_MAX 48
#define DDC_WAKE_MS 12000
static id gDdcIt[DDC_IT_MAX];                      /* the items this file put in the menu (removed at the next open) */
static int gDdcItN, gDdcOn, gDdcLastB = -1, gDdcGen = -1;
static double gDdcHold;                            /* a slider is being dragged here: the tick does not move it */

/* one owner of the bus hold: each reason has its bit, the bus is free when none is left (kept also while DDC is off) */
enum { DDC_OFF_SLEEP = 1, DDC_OFF_USER = 2 };
static int gDdcOff;
static double gDdcQuiet;                           /* no bus traffic before this: a user switch never cuts it short */
static double gDdcBackAt;                          /* the software dimming comes back then */
static double gDdcSlpAt;                           /* the last "going to sleep" */
static double gDdcSyncAt;                          /* the built-in brightness is not read before this */
static double gDdcFast;                            /* the brightness is moving: followed every 0.5 s until then */
static int gDdcSent;                               /* our own level went out: it may read back 1 % off */
static double gDdcSaveAt;                          /* sync moved the screens: their software levels are saved then */
static uint32_t gDdcHad[DDC_MAXS];                 /* rvw1: the software-dimmed screens ddcSoftPrefs has seen */
static int ddcPrefNew(const char *k, int v);
static int ddcFast(double t);
static void ddcSoftPrefs(void);
static void ddcRows(void);
static void tickSoon(void);                        /* mon_app.c */
/* tv1: the screen whose sound the laptop can turn down now: it takes no volume command and is the sound output */
static uint32_t gDdcTvScr = ~0u;                  /* its display id, 0 none; ~0: not looked yet */
static int gDdcTvOk;                               /* as tvOk(): 1 allowed, 2 macOS has not asked yet */
#include "tv_sound.inc"
#include "tv_net.inc"                              /* tn1: a TV paired over Wi-Fi: its own volume and mute */
static void ddcTvKey(const DdcScreen *s, char *k, int n) {
	snprintf(k, (size_t)n, "DDCTvVol.%u.%u.%u", (unsigned)s->vendor, (unsigned)s->model, (unsigned)s->serial);
}
static int ddcTvPct(const DdcScreen *s) {          /* without the permission it plays at full level, whatever was saved */
	char k[64];
	ddcTvKey(s, k, sizeof k);
	return gDdcTvOk == 1 ? mon_pref_get_int(k, 0, 100, 100) : 100;
}
static int ddcMute(const DdcScreen *s) {           /* it never answered (v[] holds only what we sent), or refused */
	return !s->busy && (s->via == DDC_VIA_NONE || !s->answers || !s->v[DDC_VOLUME].known);
}
static void ddcTvMain(void *x) {                   /* screens, sound output or level changed */
	uint32_t was = gDdcTvScr, dev = 0;
	int pct = 100, n = gDdcOn && !gFusBg ? ddc_count() : 0;
	gDdcTvScr = 0;
	gDdcTvOk = n ? tvOk() : 0;
	for (int i = 0; i < n && gDdcTvOk && !dev; i++) {
		DdcScreen s;
		if (ddc_get(i, &s) != 0 || tnHas(&s)) continue;
		if (!ddcMute(&s) && !(s.busy && s.id == was)) continue;   /* being read again: stays as it was, or the TV gets loud */
		if (!(dev = tvFind(s.name, n == 1))) continue;
		gDdcTvScr = s.id;
		pct = ddcTvPct(&s);
	}
	gTnTapPct = pct;                               /* before tvSet: a TV being paired takes this level over */
	gTnTapScr = gDdcTvScr;
	tvSet(dev, pct);
	if (was != gDdcTvScr) {                        /* for the pane: the display it can offer the control for */
		mon_pref_set_int("DDCTvNow", (int)gDdcTvScr);
		gDdcGen = -1;                              /* an open menu shows it at the next tick */
	}
}
static void ddcTvLevel(const DdcScreen *s, int pct) {   /* the user moved it */
	char k[64];
	ddcTvKey(s, k, sizeof k);
	mon_pref_set_int(k, pct);
	ddcPrefNew(k, pct);
	if (gDdcTvOk == 2 && pct < 100) tvAsk();
	ddcTvMain(0);
}
static void ddcTvNote(void) {                      /* the pane's level, taken once */
	DdcScreen s;
	char k[64];
	ddcTvMain(0);
	if (!gDdcTvScr || ddc_get(ddc_index_of(gDdcTvScr), &s) != 0) return;
	ddcTvKey(&s, k, sizeof k);
	if (ddcPrefNew(k, mon_pref_get_int(k, 0, 100, 100)) && gDdcTvOk == 2 && mon_pref_get_int(k, 0, 100, 100) < 100) tvAsk();
}
static void ddcLog(const char *line) { syslog(LOGN, "XPSSMC: %s", line); }
static void ddcKey(const DdcScreen *s, char *k, int n) {
	snprintf(k, (size_t)n, "DDCSoftPct.%u.%u.%u", (unsigned)s->vendor, (unsigned)s->model, (unsigned)s->serial);
}
/* what is left of the quiet time in ms (0 when over, or when the clock was set back) */
static int ddcLeft(double now) {
	double l = (gDdcQuiet - now) * 1000.0;
	return l > 0 && l <= DDC_WAKE_MS + 500 ? (int)l : 0;
}
/* CGDisplayRegisterReconfigurationCallback (10.3+): a screen plugged, unplugged, mirrored, woken, or the lid */
static void ddcReconf(uint32_t display, uint32_t flags, void *info) {
	double now = CFAbsoluteTimeGetCurrent();
	if (gDdcSyncAt < now + 3.0)                    /* a panel going off or lighting up is not a change to follow */
		gDdcSyncAt = now + 3.0;
	if (!(flags & 1) && gDdcOn && !gDdcOff) {      /* after the change; asleep or switched out: ddcOffSet rescans later */
		int l = ddcLeft(now);
		ddc_rescan(l > 2500 ? l : 2500);
	}
}
static void ddcOut(void) {                         /* held: the saved gamma back, never a dimmed screen left behind */
	gDdcBackAt = 0;
	ddc_soft_hold(1);
	ddc_pause(-1);                                 /* held, not a clock (review F4) */
}
static void ddcBack(double now) {                  /* free again, when the quiet time is over */
	int l = ddcLeft(now);
	ddc_pause(l);
	ddc_rescan(l);
	gDdcSyncAt = gDdcBackAt = now + l / 1000.0;    /* the tick brings the dimming back then, not at the wake notice (W3) */
}
static void ddcOffSet(int bit, int on, int waitMs) {
	int was = gDdcOff;
	double now = CFAbsoluteTimeGetCurrent();
	gDdcOff = on ? was | bit : was & ~bit;
	if (!on && (was & bit) && waitMs > ddcLeft(now))
		gDdcQuiet = now + waitMs / 1000.0;
	if (!gDdcOn) return;
	if (gDdcOff && !was) { ddcOut(); tnHush(); }
	if (!gDdcOff && was) ddcBack(now);
}
/* rvw2: seconds since the last wake (kern.waketime); a clock set back up to a minute since then counts as just woken.
   A large number when it has not slept. drvWoke uses it too. */
static double wokeAgo(void) {
	struct { long sec; int usec; } w = {0, 0};     /* timeval */
	size_t n = sizeof w;
	if (sysctlbyname("kern.waketime", &w, &n, 0, 0) || w.sec <= 0)
		return 1e9;
	double ago = CFAbsoluteTimeGetCurrent() + 978307200.0 - (double)w.sec - w.usec / 1e6;   /* 2001 -> 1970 */
	return ago < -60.0 ? 1e9 : ago > 0 ? ago : 0;
}
static void ddcInit(void) {
	static int regd;                               /* ddcInit runs again after the pane turns DDC off and on */
	if (gDdcOn || !mon_pref_get_int("DDCOn", 0, 1, 1))
		return;
	double now = CFAbsoluteTimeGetCurrent(), q = DDC_WAKE_MS - wokeAgo() * 1000.0;
	if (q > ddcLeft(now)) {                        /* rvw2: started just after a wake: the screens get their quiet time too */
		gDdcQuiet = now + q / 1000.0;
		ddc_soft_hold(1);
	}
	if (gFusBg) gDdcOff |= DDC_OFF_USER;
	if (gDdcOff) ddcOut();                         /* held BEFORE the worker starts (ddc_start queues a scan at once) */
	else ddcBack(CFAbsoluteTimeGetCurrent());
	if (ddc_start(ddcLog) != 0) {
		syslog(LOGN, "XPSSMC: DDC: not available on this system");
		return;
	}
	gDdcOn = 1;
	ddc_set_softdim(mon_pref_get_int("DDCSoftDim", 0, 2, 1));
	if (regd) return;
	regd = 1;
	int (*reg)(void (*)(uint32_t, uint32_t, void *), void *) =
		(int (*)(void (*)(uint32_t, uint32_t, void *), void *))dlsym((void *)-2, "CGDisplayRegisterReconfigurationCallback");
	if (reg)                                       /* sym-ok: 10.3+, NULL-checked */
		reg(ddcReconf, 0);
}
static void ddcSoftSave(void) {                    /* v10 (S4): the levels in use, for the next launch or replug */
	gDdcSaveAt = 0;
	for (int i = 0; i < ddc_count(); i++) {
		DdcScreen s;
		char k[64];
		if (!ddc_is_soft(i) || ddc_get(i, &s) != 0) continue;
		ddcKey(&s, k, sizeof k);
		mon_pref_set_int(k, s.softpct);
		ddcPrefNew(k, s.softpct);                  /* our own level: not "new from the pane" */
	}
}
static void ddcQuit(void) {
	if (!gDdcOn) return;
	if (gDdcSaveAt) ddcSoftSave();
	ddc_restore();
	ddc_stop();
	tnHush();
}
/* the pane (Monitors & TVs card) writes DDCOn / DDCSync / DDCSoftDim / DDCSoftPct.* in org.xpssmc.monitor and
   posts the Darwin notification org.xpssmc.monitor.ddc: read them again now (not on the next tick) */
static void ddcNote(CFNotificationCenterRef c, void *obs, CFStringRef name, const void *object, CFDictionaryRef info) {
	CFStringRef a = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	if (a) { CFPreferencesAppSynchronize(a); CFRelease(a); }
	int on = mon_pref_get_int("DDCOn", 0, 1, 1);
	if (on && !gDdcOn)
		ddcInit();
	else if (!on && gDdcOn) {
		ddcQuit();                                 /* gamma back, worker ends */
		gDdcOn = 0;
		gDdcBackAt = 0;
		memset(gDdcHad, 0, sizeof gDdcHad);        /* rvw1: on again: every screen takes its saved level again */
		ddcRows();                                 /* the rows go */
		syslog(LOGN, "XPSSMC: DDC: turned off in the pane");
	}
	ddcTvNote();
	if (gDdcOn) {
		ddc_set_softdim(mon_pref_get_int("DDCSoftDim", 0, 2, 1));
		ddcSoftPrefs();                            /* the pane's soft levels that changed */
		ddc_soft_reapply();                        /* r3: the gamma on the pane's note and menu open, no timer (Acer v7) */
		gDdcLastB = -1;                            /* sync just turned on: no jump until the next change */
		tnNote();
	}
	tickSoon();
}
static void ddcWatch(void) {                       /* from main, also when DDC is off (the pane can turn it on) */
	CFStringRef n = CFStringCreateWithCString(0, "org.xpssmc.monitor.ddc", kCFStringEncodingUTF8);
	if (!n) return;
	CFNotificationCenterRef (*dc)(void) =
		(CFNotificationCenterRef (*)(void))dlsym((void *)-2, "CFNotificationCenterGetDarwinNotifyCenter");
	CFNotificationCenterRef c = dc ? dc() : 0;     /* sym-ok: CoreFoundation 10.4+, NULL-checked (r2 F5) */
	if (c)
		CFNotificationCenterAddObserver(c, 0, ddcNote, n, 0, 4 /* CFNotificationSuspensionBehaviorDeliverImmediately */);
	CFRelease(n);
}
/* from sleepNote, with "neither the screens nor the Mac are asleep": free again only at the last of the two wake notices */
static void ddcPower(int on) {
	double now = CFAbsoluteTimeGetCurrent();
	int was = gDdcOff;
	if (!on) gDdcSlpAt = now;
	ddcOffSet(DDC_OFF_SLEEP, !on, DDC_WAKE_MS);
	if (on && !(was & DDC_OFF_SLEEP)) {            /* rvw1: the tick had let go before a slow sleep: the wake waits all the same */
		gDdcQuiet = now + DDC_WAKE_MS / 1000.0;
		if (gDdcOn && !gDdcOff) { ddc_soft_hold(1); ddcBack(now); }
	}
}
/* fus1c: switched out: no bus traffic, no dimming left behind, the rows go; back at the screen: look again */
static void ddcFus(int bg) { ddcOffSet(DDC_OFF_USER, bg, 1500); ddcTvMain(0); }

/* ---- menu actions ---- */
static double gDdcTouch;                           /* v10 (S3): the last slider action: no new rows for 10 s after it */
static void ddcHeld(void) { gDdcTouch = CFAbsoluteTimeGetCurrent(); gDdcHold = gDdcTouch + 2.0; }
/* v9 (R8): a control's tag stands for its display, not for a place in the list. v11 (P3): one slot per display id, never
   used for another one before the next menu open, so a control kept from older rows still means its own screen */
#define DDC_SLOTS 64
static uint32_t gDdcRowId[DDC_SLOTS];
static int ddcSlotOf(uint32_t id) {                /* 0xFF (no display) when the table is full */
	for (int k = 0; k < DDC_SLOTS; k++) {
		if (!gDdcRowId[k]) gDdcRowId[k] = id;
		if (gDdcRowId[k] == id) return k;
	}
	return 0xFF;
}
static int ddcRowIdx(long tag) {                  /* its place now, -1 (ignored by ddc_get / ddc_set) when it is gone */
	int k = (int)(tag & 0xFF);
	return k < DDC_SLOTS && gDdcRowId[k] ? ddc_index_of(gDdcRowId[k]) : -1;
}
static int ddcIdx(id sender) { return ddcRowIdx(mGetLong(sender, "tag")); }   /* sel-ok: sender is an NSSlider (ddcSlider) or an NSMenuItem (ddcNewItem); -tag is NSControl/NSMenuItem 10.0 */
static void aDdcBright(id self, SEL _c, id sender) {
	int i = ddcIdx(sender), v = (int)(mGetDouble(sender, "doubleValue") + 0.5);   /* sel-ok: sender is the NSSlider made in ddcSlider (NSControl 10.0) */
	DdcScreen s;
	ddcHeld();
	if (ddc_get(i, &s) != 0) return;
	int max = s.v[DDC_BRIGHT].max > 0 ? s.v[DDC_BRIGHT].max : 100;
	ddc_set(i, DDC_BRIGHT, (v * max + 50) / 100);
	if (ddc_is_soft(i)) {                          /* the pane shows the same level (v6: the core's rule) */
		char k[64];
		ddcKey(&s, k, sizeof k);
		ddcPrefNew(k, mon_pref_get_int(k, 0, 100, -1));   /* until then ddcSoftPrefs must not bring the old level back */
		if (i < DDC_MAXS) gDdcHad[i] = s.id;
		double now = CFAbsoluteTimeGetCurrent();   /* rvw5 (M5): saved once, by ddcTick or ddcQuit, not at every step */
		gDdcSaveAt = (now < gDdcSyncAt && gDdcSyncAt < now + 13.0 ? gDdcSyncAt : now) + 2.0;   /* rvw6: as ddcFollow */
	}
}
static void ddcSlot(id sender, int slot) {
	int i = ddcIdx(sender), v = (int)(mGetDouble(sender, "doubleValue") + 0.5);   /* sel-ok: sender is the NSSlider made in ddcSlider (NSControl 10.0) */
	DdcScreen s;
	ddcHeld();
	if (ddc_get(i, &s) != 0) return;
	int max = s.v[slot].max > 0 ? s.v[slot].max : 100;
	ddc_set(i, slot, (v * max + 50) / 100);
}
static void aDdcVol(id self, SEL _c, id sender) {
	DdcScreen s;
	int got = ddc_get(ddcIdx(sender), &s) == 0;
	if (got && tnHas(&s)) {
		ddcHeld();
		tnVolume(&s, (int)(mGetDouble(sender, "doubleValue") + 0.5));   /* sel-ok: sender is the NSSlider made in ddcSlider (NSControl 10.0) */
	} else if (got && s.id == gDdcTvScr) {
		ddcHeld();
		ddcTvLevel(&s, (int)(mGetDouble(sender, "doubleValue") + 0.5));   /* sel-ok: sender is the NSSlider made in ddcSlider (NSControl 10.0) */
	} else
		ddcSlot(sender, DDC_VOLUME);
}
static void aDdcCon(id self, SEL _c, id sender) { ddcSlot(sender, DDC_CONTRAST); }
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
static void aDdcMute(id self, SEL _c, id sender) {
	int i = ddcIdx(sender);
	DdcScreen s;
	if (ddc_get(i, &s) != 0) return;
	if (tnHas(&s)) tnMute(&s, !tnMuted(&s));
	else if (s.id == gDdcTvScr) {
		char k[64];
		int p = ddcTvPct(&s);
		snprintf(k, sizeof k, "DDCMuteVol.%u.%u.%u", (unsigned)s.vendor, (unsigned)s.model, (unsigned)s.serial);
		if (p) mon_pref_set_int(k, p);
		ddcTvLevel(&s, p ? 0 : mon_pref_get_int(k, 1, 100, 100));
	} else
		ddcMuteSet(i, &s, s.v[DDC_VOLUME].cur != 0);
}
static void aDdcInput(id self, SEL _c, id sender) {
	long t = mGetLong(sender, "tag");
	ddc_set(ddcRowIdx(t), DDC_INPUT, (int)(t >> 8) & 0xFF);
}

/* ---- the rows ---- */
static id ddcNewItem(const char *title, const char *action, long tag) {
	id it = m0(C("NSMenuItem"), "alloc");
	it = ((id (*)(id, SEL, id, SEL, id))objc_msgSend)(it, S("initWithTitle:action:keyEquivalent:"), ns(title),
		action ? S(action) : (SEL)0, ns(""));
	if (action)
		m1(it, "setTarget:", gTarget);
	mLong(it, "setTag:", tag);
	return it;                                     /* +1: the caller inserts and releases */
}
static void ddcPut(id menu, id it, long *at) {     /* into the main menu at *at, remembered for removal */
	((void (*)(id, SEL, id, long))objc_msgSend)(menu, S("insertItem:atIndex:"), it, (*at)++);
	if (gDdcItN < DDC_IT_MAX)
		gDdcIt[gDdcItN++] = it;
	m0(it, "release");
}
static id ddcSlider(id v, NSRect r, const char *action, int tag, double val, const char *ax) {
	id sl = mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", r);
	m2(m0(sl, "cell"), "accessibilitySetOverrideValue:forAttribute:", ns(ax), ns("AXDescription"));
	mDouble(sl, "setMinValue:", 0.0);
	mDouble(sl, "setMaxValue:", 100.0);
	mDouble(sl, "setDoubleValue:", val);
	mBool(sl, "setContinuous:", 1);
	m1(sl, "setTarget:", gTarget);
	mSel(sl, "setAction:", S(action));
	mLong(sl, "setTag:", tag);
	mLong(sl, "setAutoresizingMask:", 2);
	m1(v, "addSubview:", sl);
	m0(sl, "release");
	return sl;
}
static int ddcPct(const DdcVal *v) {
	int max = v->max > 0 ? v->max : 100, c = v->cur < 0 ? max / 2 : v->cur;
	return (c * 100 + max / 2) / max;
}
/* a named slider row in a view item: the name over the slider, suns (brightness) or the bare slider */
static id ddcRowView(const char *name, const char *action, int tag, int pct, int suns, const char *ax, id *ctl) {
	CGFloat h = 48;                                /* the name, then the slider row */
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, ROW_W, h));
	mLong(v, "setAutoresizingMask:", 2);
	label(v, R(INSET_L - 2, 30, ROW_W - INSET_L - INSET_R, 16), name, mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ), uiSecondaryColor(), 0);
	if (suns) {
		sun(v, INSET_L - 3, 15.0, 14.0, 4);
		*ctl = ddcSlider(v, R(INSET_L + 17, 4, ROW_W - INSET_L - 17 - INSET_R - 27, 22), action, tag, pct, ax);
		sun(v, ROW_W - INSET_R - 21, 15.0, 21.0, 1);
	} else
		*ctl = ddcSlider(v, R(INSET_L - 2, 4, ROW_W - INSET_L - INSET_R + 2, 22), action, tag, pct, ax);
	return v;                                      /* +1 */
}
/* v10 (S3): the controls of each row. While the menu is open they are updated where they are; the rows are made again
   only when the screens or what they offer changed, 10 s after the last slider action at the earliest. Items taken out of an open menu
   stay alive until the next open, so a slider the user still holds is never freed under the mouse */
static struct { id bright, vol, con, mute, in[16]; int slot; } gDdcCtl[DDC_MAXS];
static unsigned gDdcSig;
static id gDdcOld[DDC_IT_MAX];
static int gDdcOldN;
static int ddcHas(const DdcScreen *s, int slot) {  /* tv1: only what works: a control the screen answered for, or the laptop's sound */
	if (slot == DDC_VOLUME && tnHas(s)) return 1;
	return s->v[slot].known && s->v[slot].listed != 0 && s->via != DDC_VIA_NONE ? 1 : slot == DDC_VOLUME && s->id == gDdcTvScr;
}
static int ddcVolPct(const DdcScreen *s) { return tnHas(s) ? tnPct(s) : s->id == gDdcTvScr ? ddcTvPct(s) : ddcPct(&s->v[DDC_VOLUME]); }
static int ddcMuted(const DdcScreen *s) {
	return tnHas(s) ? tnMuted(s) : s->id == gDdcTvScr ? !ddcTvPct(s) : s->v[DDC_VOLUME].cur == 0;
}
static int ddcLevel(const DdcScreen *s) { return s->soft ? s->softpct : ddcPct(&s->v[DDC_BRIGHT]); }
static unsigned ddcSig(void) {
	int n = ddc_count();
	unsigned h = 2166136261u + (unsigned)n;
	for (int i = 0; i < n && i < DDC_MAXS; i++) {
		DdcScreen s;
		if (ddc_get(i, &s) != 0) continue;
		h = (h ^ s.id) * 16777619u;
		h = (h ^ (unsigned)(ddcHas(&s, DDC_VOLUME) | ddcHas(&s, DDC_CONTRAST) << 1 | (s.via == DDC_VIA_NONE) << 2)) * 16777619u;
		for (const char *c = s.name; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
		for (int k = 0; k < s.ninputs; k++) h = (h ^ (unsigned)(s.inputs[k] + 256)) * 16777619u;
	}
	return h;
}
static void ddcRowsUpdate(void) {
	gDdcGen = ddc_generation();
	for (int i = 0; i < DDC_MAXS; i++) {
		DdcScreen s;
		if (!gDdcCtl[i].bright || ddc_get(ddcRowIdx(gDdcCtl[i].slot), &s) != 0) continue;
		mDouble(gDdcCtl[i].bright, "setDoubleValue:", ddcLevel(&s));
		if (gDdcCtl[i].vol) mDouble(gDdcCtl[i].vol, "setDoubleValue:", ddcVolPct(&s));
		if (gDdcCtl[i].con) mDouble(gDdcCtl[i].con, "setDoubleValue:", ddcPct(&s.v[DDC_CONTRAST]));
		if (gDdcCtl[i].mute) mLong(gDdcCtl[i].mute, "setState:", ddcMuted(&s));   /* sel-ok: NSMenuItem 10.0 */
		for (int k = 0; k < 16 && k < s.ninputs; k++)
			if (gDdcCtl[i].in[k]) mLong(gDdcCtl[i].in[k], "setState:", (s.v[DDC_INPUT].cur & 0xFF) == s.inputs[k]);   /* sel-ok: NSMenuItem 10.0 */
	}
}
static void ddcRows(void) {
	id menu = gMenu;
	for (int k = 0; k < gDdcItN; k++) {
		if (gOpen && gDdcOldN < DDC_IT_MAX) gDdcOld[gDdcOldN++] = m0(gDdcIt[k], "retain");
		m1(menu, "removeItem:", gDdcIt[k]);
	}
	gDdcItN = 0;
	memset(gDdcCtl, 0, sizeof gDdcCtl);
	gDdcGen = ddc_generation();
	gDdcSig = ddcSig();
	if (!gDdcOn || gFusBg || !mon_pref_get_int("DDCMenu", 0, 1, 1))
		return;
	int n = ddc_count();
	if (!n) return;
	id after = gUnlockBright;                      /* XPS: the built-in slider row, then "Unlock Full Brightness" */
	if (!after) return;
	long at = ((long (*)(id, SEL, id))objc_msgSend)(menu, S("indexOfItem:"), after) + 1;
	for (int i = 0; i < n && i < DDC_MAXS; i++) {
		DdcScreen s;
		char t[120];
		if (ddc_get(i, &s) != 0) continue;
		int tag = gDdcCtl[i].slot = ddcSlotOf(s.id);
		int b = ddcLevel(&s);
		id it = ddcNewItem("", 0, 0);
		id itv = ddcRowView(s.name, "ddcBright:", tag, b, 1, "Brightness", &gDdcCtl[i].bright);
		m1(it, "setView:", itv);
		m0(itv, "release");
		ddcPut(menu, it, &at);
		int vol = ddcHas(&s, DDC_VOLUME), con = ddcHas(&s, DDC_CONTRAST);
		if (!vol && !con && s.ninputs == 0)
			continue;                              /* software dimming only: nothing else to offer */
		snprintf(t, sizeof t, "%s Sound & Input", s.name);
		id sub = newMenu(t), si = ddcNewItem(t, 0, 0);
		if (vol) {
			id vi = ddcNewItem("", 0, 0);
			id viv = ddcRowView("Volume", "ddcVol:", tag, ddcVolPct(&s), 0, "Volume", &gDdcCtl[i].vol);
			m1(vi, "setView:", viv);
			m0(viv, "release");
			m1(sub, "addItem:", vi); m0(vi, "release");
			id mu = ddcNewItem("Mute", "ddcMute:", tag);
			mLong(mu, "setState:", ddcMuted(&s));
			gDdcCtl[i].mute = mu;
			m1(sub, "addItem:", mu); m0(mu, "release");
		}
		if (con) {
			id ci = ddcNewItem("", 0, 0);
			id civ = ddcRowView("Contrast", "ddcCon:", tag, ddcPct(&s.v[DDC_CONTRAST]), 0, "Contrast", &gDdcCtl[i].con);
			m1(ci, "setView:", civ);
			m0(civ, "release");
			m1(sub, "addItem:", ci); m0(ci, "release");
		}
		if (s.ninputs) {
			if (vol || con) m1(sub, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
			id hd = ddcNewItem("Input", 0, 0);
			mBool(hd, "setEnabled:", 0);
			m1(sub, "addItem:", hd); m0(hd, "release");
			for (int k = 0; k < s.ninputs; k++) {
				char nb[32];
				id ii = ddcNewItem(ddc_input_name(s.inputs[k], nb, sizeof nb), "ddcInput:", (long)s.inputs[k] << 8 | tag);
				mLong(ii, "setState:", (s.v[DDC_INPUT].cur & 0xFF) == s.inputs[k]);
				if (k < 16) gDdcCtl[i].in[k] = ii;
				m1(sub, "addItem:", ii); m0(ii, "release");
			}
		}
		m1(si, "setSubmenu:", sub);
		m0(sub, "release");
		ddcPut(menu, si, &at);
	}
}
static void ddcMenuRows(void) {                    /* from menuNeedsUpdate:, the place to add and remove items */
	while (gDdcOldN) m0(gDdcOld[--gDdcOldN], "release");
	gDdcTouch = 0;
	tvLook(0);                                     /* tv1: the permission may have changed; the answer comes later */
	ddcTvMain(0);                                  /* before the rows are made */
	memset(gDdcRowId, 0, sizeof gDdcRowId);
	ddcRows();
}
/* the menu opens: read the screens once (their own buttons may have changed them); the tick shows what was read */
static void ddcMenu(void) {
	if (gDdcOff & DDC_OFF_SLEEP) ddcPower(1);      /* a menu was opened: the Mac is awake and someone is looking (W5) */
	if (gDdcOn && !gFusBg && ddc_count()) { ddc_refresh(); ddc_soft_reapply(); tnReadAll(); }
}
/* the last DDCSoftPct level seen per screen: a level is taken once, when it changes (or first seen at launch) */
static int ddcPrefNew(const char *k, int v) {
	static struct { char k[48]; int v; } seen[16];
	static int n;
	int i = 0;
	while (i < n && strcmp(seen[i].k, k)) i++;
	if (i < n) {
		if (seen[i].v == v) return 0;
		seen[i].v = v;
		return 1;
	}
	if (n < 16) { snprintf(seen[n].k, sizeof seen[n].k, "%s", k); seen[n++].v = v; }
	return 1;
}
/* v10 (S4): the saved levels of software-dimmed screens. One that was just plugged in, or just turned out to need
   software dimming, takes its level; the others only a level the pane changed (review F2: sync is not undone) */
static void ddcSoftPrefs(void) {
	uint32_t now[DDC_MAXS] = {0};
	for (int i = 0; i < ddc_count() && i < DDC_MAXS; i++) {
		DdcScreen s;
		char k[64];
		int old = 0;
		if (ddc_get(i, &s) != 0 || !ddc_is_soft(i)) continue;
		now[i] = s.id;
		for (int j = 0; j < DDC_MAXS; j++) if (gDdcHad[j] == s.id) old = 1;
		ddcKey(&s, k, sizeof k);
		int want = mon_pref_get_int(k, 0, 100, -1);
		if (want >= 0 && (ddcPrefNew(k, want) || !old))
			ddc_set(i, DDC_BRIGHT, (want * (s.v[DDC_BRIGHT].max > 0 ? s.v[DDC_BRIGHT].max : 100) + 50) / 100);
	}
	memcpy(gDdcHad, now, sizeof gDdcHad);
}
/* a brightness key went down (mediaTap): follow the level for a moment, no steady timer needed */
static void ddcBrightKey(void) {
	if (!gDdcOn || gDdcOff || ddc_count() == 0) return;
	double t = CFAbsoluteTimeGetCurrent();
	int was = ddcFast(t);
	gDdcFast = t + 3.0;
	if (!was) tickSoon();                          /* rvw1: once: a fast key repeat kept moving the timer ahead */
}
static int ddcFast(double t) { return gOpen || (t < gDdcFast && gDdcFast < t + 11.0); }
/* sync: the built-in brightness to the external screens when it changed */
static void ddcSync(double t) {
	static int ub = -1, zero;
	static double readAt;
	if (t < gBrightHold || !mon_pref_get_int("DDCSync", 0, 1, 1)) return;
	if (t < gDdcSyncAt && gDdcSyncAt < t + 13.0) return;
	if (t < readAt && readAt < t + 3.0 && !ddcFast(t)) return;
	readAt = t + 1.9;
	int u = mon_pref_get_int("UnlockBrightness", 0, 1, 0);
	if (u != ub) { ub = u; gDdcLastB = -1; }       /* another scale for the same light: not a change */
	int b = mon_read_bright();
	if (na(b)) {
		gDdcSyncAt = t + 5.0;                      /* the lid is closed: not asked twice a second */
		gDdcLastB = -1;
		return;
	}
	if (gDdcSent && (b == gDdcLastB - 1 || b == gDdcLastB + 1)) gDdcLastB = b;
	gDdcSent = 0;
	if (b == gDdcLastB) { zero = 0; return; }
	if (b == 0 && gDdcLastB > 0 && !zero) {        /* a panel on its way out can read 0: only when it stays there */
		zero = 1;
		gDdcFast = t + 2.0;
		return;
	}
	zero = 0;
	if (gDdcLastB >= 0) {                          /* not at launch: the screens keep their own level until a change */
		ddc_set_bright_all(b);
		gDdcSaveAt = t + 2.0;
		gDdcFast = t + 5.0;
	}
	gDdcLastB = b;
}
/* from tick, which gets here only with the display and the Mac awake */
static void ddcTick(void) {
	static int softGen = -1;
	static unsigned ids;
	if (!gDdcOn) return;
	double t = CFAbsoluteTimeGetCurrent();
	/* a wake notice that never came. Not right after "going to sleep": the display is still on for a moment then (W2) */
	if ((gDdcOff & DDC_OFF_SLEEP) && (t >= gDdcSlpAt + 35.0 || t < gDdcSlpAt))   /* a sleep can take 30 s to start */
		ddcPower(1);
	if (gDdcOff) return;                           /* going to sleep or switched out: ddcOffSet paused everything */
	if (gDdcBackAt && (t >= gDdcBackAt || gDdcBackAt > t + 13.0)) {
		gDdcBackAt = 0;
		ddc_soft_hold(0);
	}
	if (ddc_generation() != softGen) {             /* screens came, went or were read */
		softGen = ddc_generation();
		ddcSoftPrefs();
		ddcTvMain(0);
	}
	if (gOpen && ddc_generation() != gDdcGen && t >= gDdcHold) {   /* read while the menu is open */
		if (ddcSig() == gDdcSig) ddcRowsUpdate();
		else if (t >= gDdcTouch + 10.0 && gDdcOldN + gDdcItN <= DDC_IT_MAX) ddcRows();
	}
	int n = ddc_count();
	unsigned now = 0;                              /* other screens, or sync off: the next reading is only the base */
	for (int i = 0; i < n; i++) {
		DdcScreen s;
		if (ddc_get(i, &s) == 0) now += (s.id + 1u) * 2654435761u;
	}
	if (now != ids || !mon_pref_get_int("DDCSync", 0, 1, 1)) gDdcLastB = -1;
	ids = now;
	if (!n) return;
	ddcSync(t);
	if (gDdcSaveAt && (t >= gDdcSaveAt || gDdcSaveAt > t + 16.0)) ddcSoftSave();   /* rvw1: or the clock was set back */
}
/* the built-in slider of this menu: the external screens at once */
static void ddcFollow(int percent) {
	if (gDdcOn && !gDdcOff && mon_pref_get_int("DDCSync", 0, 1, 1) && ddc_count()) {
		ddc_set_bright_all(percent);
		double now = CFAbsoluteTimeGetCurrent();
		gDdcLastB = percent;
		gDdcSent = 1;
		gDdcSaveAt = (now < gDdcSyncAt && gDdcSyncAt < now + 13.0 ? gDdcSyncAt : now) + 2.0;   /* once the worker could apply it */
	}
}
/* tick: its next time. Sooner than the app needs only for a moment (the menu is open, the level is moving, the dimming
   is due back, a level to save), so the long sleeps stay with an external screen too (W7) */
static double ddcNext(double next, double now) {
	if (!gDdcOn || gDdcOff) return next;
	if (gDdcBackAt && gDdcBackAt < next) next = gDdcBackAt;
	if (ddc_count() > 0 && (ddcFast(now) || gDdcSaveAt) && next > now + 0.5) next = now + 0.5;
	return next < now + 0.1 ? now + 0.1 : next;
}
