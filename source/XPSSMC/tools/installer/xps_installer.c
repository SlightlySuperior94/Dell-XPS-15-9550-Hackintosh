/*
 * Install XPS EFI.app - one window in front of install-xps-efi.command (owner, 20 Nov 2026
 *, then "a more persistent window with progress bars and also
 * offer to install the extras").
 *
 * The window stays up the whole time: how to start (Normal / Troubleshooting, Thunderbolt test buttons), what else
 * to install (menu bar app, preference pane, this installer), a progress bar with the step being done, the plan and
 * the result in a text box, and Restart Now at the end. Saved EFIs (~/XPSSMC-EFI-backups) can be put back from the
 * same window.
 *
 * The EFI work is install-xps-efi.command run as root by "do shell script ... with administrator privileges"
 * (NSAppleScript; macOS asks for the password itself and remembers it for a few minutes, so plan + install is one
 * prompt). It runs in the background and writes "P <percent> <step>" and finally "EXIT <code>" lines to a progress
 * file, its plan / result lines to a result file; a 0.2 s timer here reads both. The extras are copied as the user
 * (install-xps-extras.command), no root needed.
 *
 * Plain C on the Objective-C runtime like the pane and the menu bar app; build-xps.command builds it with xcrun clang
 * (AppKit, Foundation), build.sh here is the cloud compile / link check.
 */
#include "../../app/mon_sys.h"

typedef struct objc_object *id;
typedef struct objc_selector *SEL;
typedef struct objc_class *Class;
typedef signed char BOOL;
typedef id (*IMP)(id, SEL, ...);
typedef double CGFloat;
typedef struct { CGFloat x, y; } NSPoint;
typedef struct { CGFloat width, height; } NSSize;
typedef struct { NSPoint origin; NSSize size; } NSRect;
extern id objc_getClass(const char *name);
extern SEL sel_registerName(const char *name);
extern id objc_msgSend(id self, SEL op, ...);
extern Class objc_allocateClassPair(Class superclass, const char *name, size_t extraBytes);
extern void objc_registerClassPair(Class cls);
extern BOOL class_addMethod(Class cls, SEL name, IMP imp, const char *types);
extern int getpid(void);
extern unsigned getuid(void);
extern char *fgets(char *s, int n, FILE *f);
extern int atoi(const char *s);

static SEL S(const char *n) { return sel_registerName(n); }
static id C(const char *n) { return objc_getClass(n); }
static id m0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, S(s)); }
static id m1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static id m2(id o, const char *s, id a, id b) { return ((id (*)(id, SEL, id, id))objc_msgSend)(o, S(s), a, b); }
static id mRect(id o, const char *s, NSRect r) { return ((id (*)(id, SEL, NSRect))objc_msgSend)(o, S(s), r); }
static void mBool(id o, const char *s, BOOL b) { ((void (*)(id, SEL, BOOL))objc_msgSend)(o, S(s), b); }
static void mLong(id o, const char *s, long v) { ((void (*)(id, SEL, long))objc_msgSend)(o, S(s), v); }
static long mGetLong(id o, const char *s) { return ((long (*)(id, SEL))objc_msgSend)(o, S(s)); }
static void mDouble(id o, const char *s, double v) { ((void (*)(id, SEL, double))objc_msgSend)(o, S(s), v); }
static id mFloat(id o, const char *s, CGFloat v) { return ((id (*)(id, SEL, CGFloat))objc_msgSend)(o, S(s), v); }
static void mSel(id o, const char *s, SEL v) { ((void (*)(id, SEL, SEL))objc_msgSend)(o, S(s), v); }
static NSRect R(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { NSRect r = {{x, y}, {w, h}}; return r; }
static id ns(const char *u) {
	id s = ((id (*)(id, SEL, const char *))objc_msgSend)(C("NSString"), S("stringWithUTF8String:"), u ? u : "");
	return s ? s : m0(C("NSString"), "string");
}
static const char *utf8(id s) { return s ? ((const char *(*)(id, SEL))objc_msgSend)(s, S("UTF8String")) : ""; }
#include "ui_native.h"                           /* UI round 1: uiFont, uiTextColor, uiSecondaryColor, uiFitTree */
#include "ui_anim.h"                             /* ui7i: Show Unavailable Options, rows close up, native motion */
#include "ui_controls.h"                         /* ctl7f: big main button (11+), compact metrics (26) */
#include "ui_tahoe.h"                            /* tahoe1: no window tabs */
/* UI round 1: the system's own sizes only - 13 for 13 and up, 11 (small) below */
static id font(CGFloat size, int bold) {
	id F = C("NSFont");
	CGFloat sz = ((CGFloat (*)(id, SEL))objc_msgSend)(F, S(size >= 12.5 ? "systemFontSize" : "smallSystemFontSize"));
	return mFloat(F, bold ? "boldSystemFontOfSize:" : "systemFontOfSize:", sz);
}
/* 2.8.1 (owner): text greys are AppKit's label colours (up to 0.35 the label
   colour, up to 0.6 the secondary one), so the window follows Light / Dark; the step marks keep their colours */
static id grey(CGFloat w) {
	id c = C("NSColor");
	const char *n = w <= 0.35 ? "labelColor" : w < 0.60 ? "secondaryLabelColor" : "tertiaryLabelColor";
	if (((signed char (*)(id, SEL, SEL))objc_msgSend)(c, S("respondsToSelector:"), S(n)))
		return m0(c, n);
	return ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(c, S("colorWithCalibratedWhite:alpha:"), w, 1.0);
}

#define W 740                                  /* 2.8.8: wider than tall, the output in its own log window (as Install Acer EFI 2.9.8) */
#define H 742                                  /* UI round 1: 740 x 624, the options as a form (was 592) */
static id gWin, gView, gTarget;
static int gExDone;                             /* 2.7.4: the extras went in this run */
static int gRescue;                             /* 2.7.7: state 7 is a rescue USB, not a restore */
static id gLpRow;                               /* lp1: root patches row, never available on the XPS */
static id gRadio[2], gDump, gBootText, gTb, gGfx, gCpu, gHib, gUv, gBt, gBass, gSd, gTouch, gPar, gEx[4], gStatus, gBar, gText, gLogWin, gLogItem, gMain, gSecond, gSaved, gPutBack, gRunning;
static char gPayload[1024], gProg[256], gRes[256];
static int gState;                                 /* 0 idle, 5 done, 6 failed, 7 restoring, 8 installing everything */
/* 2.7.5 (owner): one button,
   one password, one run as root (EFI, then the extras), five steps ticked off on screen, then the Restart window */
#define NSTEP 5
static id gStepMark[NSTEP], gStepText[NSTEP];
static int gStepState[NSTEP];                      /* 0 waiting, 1 now, 2 done, 3 failed, 4 skipped */
static int gPhase;                                 /* 1 the EFI, 2 the extras */
static long gProgOff, gResOff, gLogOff;
#define INSTALL_LOG "/tmp/xpssmc-install.log"
static int gSeq;
static char gRestore[512];
static char gRescueFrom[256];                      /* rescue1: the saved EFI for the rescue USB; empty = the partition's */

static id label(NSRect r, const char *text, CGFloat size, int bold, id color) {
	id t = mRect(m0(C("NSTextField"), "alloc"), "initWithFrame:", r);
	m1(t, "setStringValue:", ns(text));
	mBool(t, "setBezeled:", 0);
	mBool(t, "setDrawsBackground:", 0);
	mBool(t, "setEditable:", 0);
	mBool(t, "setSelectable:", 0);
	m1(t, "setFont:", font(size, bold));
	if (color)
		m1(t, "setTextColor:", color);
	mBool(m0(t, "cell"), "setWraps:", 1);
	m1(gView, "addSubview:", t);
	m0(t, "release");
	return t;
}
static id button(NSRect r, const char *title, const char *action, long type) {
	id b = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", r);
	m1(b, "setTitle:", ns(title));
	m1(b, "setFont:", font(13.0, 0));
	if (type >= 0)
		mLong(b, "setButtonType:", type);          /* 3 switch (checkbox), 4 radio */
	else
		mLong(b, "setBezelStyle:", 1);             /* rounded push button */
	m1(b, "setTarget:", gTarget);
	mSel(b, "setAction:", S(action));
	m1(gView, "addSubview:", b);
	m0(b, "release");
	return b;
}
static void setText(id f, const char *t) { m1(f, "setStringValue:", ns(t)); }
static void say(const char *t) { setText(gStatus, t); }
/* 2.8.2 (owner): a line appended as an attributed string
   with no attributes draws in black Helvetica 12 whatever the appearance - black on the dark details well in Dark, and
   not the fixed-pitch font the well was given. Every line now carries that font and AppKit's textColor (dynamic), the
   well draws textBackgroundColor, and clearing it keeps the same attributes. */
static id gTextAttrs;
static id textAttrs(void) {
	if (!gTextAttrs) {
		id keys[2] = {ns("NSFont"), ns("NSColor")};       /* NSFontAttributeName, NSForegroundColorAttributeName */
		id vals[2] = {mFloat(C("NSFont"), "userFixedPitchFontOfSize:", 10.5), m0(C("NSColor"), "textColor")};
		gTextAttrs = ((id (*)(id, SEL, const id *, const id *, unsigned long))objc_msgSend)(C("NSDictionary"),
			S("dictionaryWithObjects:forKeys:count:"), vals, keys, 2UL);
		m0(gTextAttrs, "retain");
	}
	return gTextAttrs;
}
static id textLine(const char *t) {                    /* retained */
	return m2(m0(C("NSAttributedString"), "alloc"), "initWithString:attributes:", ns(t), textAttrs());
}
static void textSet(const char *t) {
	id as = textLine(t);
	m1(m0(gText, "textStorage"), "setAttributedString:", as);
	m0(as, "release");
}
static void logShow(int on);
static void textAdd(const char *t) {
	id ts = m0(gText, "textStorage");
	id as = textLine(t);
	m1(ts, "appendAttributedString:", as);
	m0(as, "release");
	m1(gText, "scrollToEndOfDocument:", (id)0);
}

/* loaded kexts (KextManager) and what this installer carries */
extern CFDictionaryRef KextManagerCopyLoadedKextInfo(CFArrayRef ids, CFArrayRef keys);
static void kextVer(CFDictionaryRef all, const char *bid, char *out, size_t n) {
	snprintf(out, n, "not loaded");
	CFStringRef k = CFStringCreateWithCString(0, bid, kCFStringEncodingUTF8);
	CFTypeRef d = (all && k) ? CFDictionaryGetValue(all, k) : 0;
	if (k) CFRelease(k);
	if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID())
		return;
	CFStringRef vk = CFStringCreateWithCString(0, "CFBundleVersion", kCFStringEncodingUTF8);
	CFTypeRef v = vk ? CFDictionaryGetValue((CFDictionaryRef)d, vk) : 0;
	if (vk) CFRelease(vk);
	if (v && CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, out, (CFIndex)n, kCFStringEncodingUTF8);
}
static void payloadVer(const char *kext, char *out, size_t n) {
	char p[1400];
	snprintf(p, sizeof(p), "%s/kexts/release/%s/Contents/Info.plist", gPayload, kext);
	id d = m1(C("NSDictionary"), "dictionaryWithContentsOfFile:", ns(p));
	id v = d ? m1(d, "objectForKey:", ns("CFBundleShortVersionString")) : 0;
	snprintf(out, n, "%s", v ? utf8(v) : "?");
}
/* lay1i (owner 23 Dec 2026: test and driver text only in Advanced): the versions line is kept in both wordings and
   vmApply shows the one for the view. Basic says only whether this version runs. */
static int gAdvanced;
static char gRunAdv[560], gRunBasic[160];
static void uvShow(void);                          /* uv1b */
static void showRunning(void) {
	uvShow();
	CFDictionaryRef all = KextManagerCopyLoadedKextInfo(0, 0);
	char a[40], b[40], pa[40], pb[40], t[520];
	kextVer(all, "org.xpssmc.kext", a, sizeof(a));
	kextVer(all, "science.firewolf.rtsx", b, sizeof(b));
	if (all) CFRelease(all);
	payloadVer("XPSSMC.kext", pa, sizeof(pa));
	payloadVer("RealtekCardReader.kext", pb, sizeof(pb));
	int same = !strcmp(a, pa) && !strcmp(b, pb);
	char built[120] = "", bf[1200];
	snprintf(bf, sizeof(bf), "%s/BUILD.txt", gPayload);
	FILE *f = fopen(bf, "r");
	if (f) {
		if (fgets(built, sizeof(built), f))
			for (char *q = built; *q; q++) if (*q == '\n') *q = 0;
		fclose(f);
	}
	/* 2.7.6: the keyboard map running now - XPSSMC 1.3.4 reads PS2K's RMCF (the RELEASE VoodooPS2 publishes nothing) */
	const char *km = "keyboard map ?";
	static char kmb[80];
	io_object_t xs = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
	if (xs) {
		CFStringRef mk = CFStringCreateWithCString(0, "kbd-map", kCFStringEncodingUTF8);
		CFTypeRef v = mk ? IORegistryEntryCreateCFProperty(xs, mk, 0, 0) : 0;
		if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
			char b[64] = "";
			CFStringGetCString((CFStringRef)v, b, sizeof(b), kCFStringEncodingUTF8);
			snprintf(kmb, sizeof(kmb), "keyboard map %s", strstr(b, "XPS 9550") ? "XPS 9550" : "old");
			km = kmb;
		}
		if (v) CFRelease(v);
		if (mk) CFRelease(mk);
		IOObjectRelease(xs);
	}
	snprintf(t, sizeof(t), "This installer: %s, XPSSMC %s, RealtekCardReader %s, keyboard map XPS 9550.  Running now: XPSSMC %s, "
		"RealtekCardReader %s, %s%s", built[0] ? built : "build date unknown", pa, pb, a, b, km,
		same && strstr(km, "XPS") ? "  \xE2\x9C\x93 the same" : "  (what is installed loads at the next restart)");
	snprintf(gRunAdv, sizeof(gRunAdv), "%s", t);
	snprintf(gRunBasic, sizeof(gRunBasic), "%s", same && strstr(km, "XPS") ? "This laptop already runs this installer\xE2\x80\x99" "s drivers."
		: "This laptop is not running this installer\xE2\x80\x99" "s drivers yet. They run once installed and the laptop has "
		"restarted.");
	setText(gRunning, gAdvanced ? gRunAdv : gRunBasic);
}

static void markLog(void);

/* 'single quoted' for /bin/sh */
static void shq(const char *in, char *out, size_t n) {
	size_t o = 0;
	if (n < 3)
		return;
	out[o++] = '\'';
	for (; *in && o + 6 < n; in++) {
		if (*in == '\'') {
			out[o++] = '\''; out[o++] = '\\'; out[o++] = '\''; out[o++] = '\'';
		} else {
			out[o++] = *in;
		}
	}
	out[o++] = '\'';
	out[o] = 0;
}

/* UI round 1 (owner): cmd as root through "do shell script ... with administrator
   privileges", run by /usr/bin/osascript as a background process instead of NSAppleScript on the main thread (which
   held the window, spinning, for as long as the password dialog was up). Until osascript has answered, this keeps
   the window's events and the tick: timer going; gRootBusy makes every button ignore presses meanwhile. The script
   goes in a private mkdtemp folder (0700); the shell writes osascript's exit status (rc) and stderr (err), then makes
   the folder g. 0 = started, -128 = cancelled (no password), -1 = failed. */
extern int system(const char *cmd);
extern int rmdir(const char *path);
extern char *mkdtemp(char *path);
static int gRootBusy;
static void rootClean(const char *dir) {
	static const char *f[] = {"s.applescript", "rc", "err", "o"};
	char p[96];
	for (int i = 0; i < 4; i++) {
		snprintf(p, sizeof(p), "%s/%s", dir, f[i]);
		unlink(p);
	}
	snprintf(p, sizeof(p), "%s/g", dir);
	rmdir(p);
	rmdir(dir);
}
static char gRunDir[64];                           /* the private folder newFiles made for this run */
static int runRoot(const char *cmd) {
	static char src[16384];                        /* rvw7: was 8192, less than the longest cmd */
	size_t o = 0;
	/* rvw7: root checks that folder itself, after the password: a real folder, ours, 0700 (newer systems add @ or + to the mode) */
	char guard[256];
	snprintf(guard, sizeof(guard), "( set -- $(/bin/ls -ldn '%s' 2>/dev/null); case \"$1 $3\" in (drwx------*\" %u\") exit 0;; esac; "
		"exit 1 ) || exit 1; ", gRunDir, getuid());
	const char *a = "do shell script \"";
	for (const char *p = a; *p; p++) src[o++] = *p;
	for (const char *p = guard; *p || cmd; p++) {
		if (!*p) {                                 /* the guard is in: now the command */
			p = cmd;
			cmd = 0;
		}
		if (!*p)
			break;
		if (o + 64 >= sizeof(src))
			return -1;                             /* never run a command cut short */
		if (*p == '"' || *p == '\\')
			src[o++] = '\\';
		src[o++] = *p;
	}
	const char *b = "\" with administrator privileges";
	for (const char *p = b; *p; p++) src[o++] = *p;
	src[o] = 0;
	if (gRootBusy)
		return -1;
	char dir[64], p[96], sh[700];
	snprintf(dir, sizeof(dir), "/tmp/xpssmc-root-%u-XXXXXX", getuid());
	if (!mkdtemp(dir))
		return -1;
	snprintf(p, sizeof(p), "%s/s.applescript", dir);
	FILE *f = fopen(p, "w");
	int bad = !f || fputs(src, f) < 0;
	if (f && fclose(f) != 0)
		bad = 1;
	snprintf(sh, sizeof(sh), "( /usr/bin/osascript %s/s.applescript > %s/o 2> %s/err; echo $? > %s/rc; /bin/mkdir %s/g ) "
		"< /dev/null > /dev/null 2>&1 &", dir, dir, dir, dir, dir);
	if (bad || system(sh) != 0) {               /* sh only starts the background job: this returns at once */
		rootClean(dir);
		return -1;
	}
	gRootBusy = 1;
	id app = m0(C("NSApplication"), "sharedApplication");
	id mode = ns("kCFRunLoopDefaultMode");         /* NSDefaultRunLoopMode */
	snprintf(p, sizeof(p), "%s/g", dir);
	while (access(p, 0) != 0) {                    /* the window stays usable while macOS asks */
		id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
		id until = ((id (*)(id, SEL, double))objc_msgSend)(C("NSDate"), S("dateWithTimeIntervalSinceNow:"), 0.1);
		id ev = ((id (*)(id, SEL, unsigned long long, id, id, BOOL))objc_msgSend)(app,
			S("nextEventMatchingMask:untilDate:inMode:dequeue:"), ~0ULL, until, mode, 1);
		if (ev)
			m1(app, "sendEvent:", ev);
		m0(pool, "drain");
	}
	gRootBusy = 0;
	int rc = 1, e;
	char l[300];
	snprintf(p, sizeof(p), "%s/rc", dir);
	if ((f = fopen(p, "r"))) {
		if (fgets(l, sizeof(l), f) && l[0] >= '0' && l[0] <= '9')
			rc = atoi(l);
		fclose(f);
	}
	e = rc == 0 ? 0 : -1;
	snprintf(p, sizeof(p), "%s/err", dir);
	if (e && (f = fopen(p, "r"))) {
		while (fgets(l, sizeof(l), f))
			if (strstr(l, "(-128)"))               /* osascript: "User canceled. (-128)" */
				e = -128;
		fclose(f);
	}
	rootClean(dir);
	mBool(app, "activateIgnoringOtherApps:", 1);   /* back from the password dialog */
	if (gWin)
		m1(gWin, "makeKeyAndOrderFront:", (id)0);
	return e;
}

/* rvw5 (I1, I3): the last run's files and their folder go. Only called while no run is going */
static void runClean(void) {
	if (!gRunDir[0])
		return;
	unlink(gProg);
	unlink(gRes);
	rmdir(gRunDir);
	gRunDir[0] = gProg[0] = gRes[0] = 0;
}
/* new progress / result files for the next background run. 0, or -1: no folder for them, so nothing may be started */
static int newFiles(char *q1, size_t n1, char *q2, size_t n2) {
	gSeq++;
	markLog();
	runClean();
	/* last1: a private folder, so nobody can put a link there first. rvw5: a new one for every run, because macOS clears
	   /tmp of old folders while the window stays open */
	snprintf(gRunDir, sizeof(gRunDir), "/tmp/xpssmc-inst-%u-XXXXXX", getuid());
	if (!mkdtemp(gRunDir)) {
		gRunDir[0] = 0;
		return -1;
	}
	snprintf(gProg, sizeof(gProg), "%s/%d.progress", gRunDir, gSeq);
	snprintf(gRes, sizeof(gRes), "%s/%d.result", gRunDir, gSeq);
	gProgOff = gResOff = 0;
	shq(gProg, q1, n1);
	shq(gRes, q2, n2);
	return 0;
}

/* 2.8.3: Parallels Desktop set up (setup-parallels.command, with the extras) - only where it is installed */
static int parInstalled(void) {
	return ((signed char (*)(id, SEL, id))objc_msgSend)(m0(C("NSFileManager"), "defaultManager"), S("fileExistsAtPath:"),
		ns("/Applications/Parallels Desktop.app")) != 0;
}
static int parWanted(void) { return gPar && parInstalled() && mGetLong(gPar, "state") != 0; }

/* start install-xps-efi.command (mode, plan only?) as root; progress / result files are new each time */
/* 2.8.1: the Thunderbolt stage, the CPU energy preference and the sleep settings for install-xps-efi.command */
/* 2.8.8: the graphics set (install-xps-efi.command XPSSMC_IGPU), in the pop-up's order */
/* xpsgfx3 (10 Dec 2026): Recommended is the full fix set; each test takes one fix out or adds no-AGDC */
static const char *kGfx[] = {"rec", "rpsoff", "rc6off", "keep"};   /* defs1: h620, dp0 gone */   /* gfx8: rec = render control on */   /* gfx7c: rc6off test */   /* gfx6: blt removed */   /* gfx5: thinned 17 Dec */   /* flk1, hdmi3 */   /* blt1, h630def */
#define NGFX (sizeof(kGfx) / sizeof(kGfx[0]))
/* the iGPU property as the running system has it: its 32-bit value, 8 for an 8-byte one, -1 when it is not there */
static long igpuProp(io_object_t ig, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = (ig && k) ? IORegistryEntryCreateCFProperty(ig, k, 0, 0) : 0;
	long r = -1;
	if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
		CFIndex n = CFDataGetLength((CFDataRef)v);
		const unsigned char *b = CFDataGetBytePtr((CFDataRef)v);
		r = n == 8 ? 8 : n >= 4 ? (long)(b[0] | b[1] << 8 | b[2] << 16 | (unsigned long)b[3] << 24) : n > 0 ? b[0] : -1;
	}
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	return r;
}
/* 2.8.8: which item of the graphics pop-up matches what this boot runs (the same sets as install-xps-efi.command's
   gnow); the 20 Nov EFI's own (render control on) and anything unknown start on Recommended / Keep */
extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);   /* flk1 */
static long gfxNow(void) {
	io_object_t ig = IORegistryEntryFromPath(0, "IOService:/AppleACPIPlatformExpert/PCI0@0/AppleACPIPCI/IGPU@2");
	if (!ig)
		return 0;
	long r = igpuProp(ig, "rps-control"), y = igpuProp(ig, "AAPL,GfxYTile"), b = igpuProp(ig, "enable-backlight-registers-fix");
	long d = igpuProp(ig, "enable-dpcd-max-link-rate-fix"), a = igpuProp(ig, "disable-agdc");
	long f = igpuProp(ig, "force-online-framebuffers"), t = igpuProp(ig, "enable-backlight-registers-alternative-fix");
	long id = igpuProp(ig, "device-id"), c0 = igpuProp(ig, "framebuffer-con0-type");   /* hdmi3 */
	IOObjectRelease(ig);
	if (id == 0x5916)                              /* h620fix: the old HD 620 identity starts on Recommended */
		return 0;
	(void)b; (void)t;   /* bkl1: the backlight fixes come out in every mode, so they no longer tell the sets apart */
	if (c0 == 0x400)                               /* defs1: the dp0 test is gone: Recommended is the next step */
		return 0;
	int Y = y == 1, D = d == 1, A = a == 1, F = f == 8;
	if ((y >= 0 && !Y) || (d >= 0 && !D) || (a >= 0 && !A) || (f >= 0 && !F))
		return NGFX - 1;                           /* something set by hand: keep it */
	if (!Y || !D || !F) return 0;                  /* xpsgfx3: a set from before 10 Dec: Recommended is the next step */
	/* (history; gfx8b: the current rule is the gfx8 one below) flk1 (17 Dec): Recommended = render control off + forceRenderStandby=0; the old rps-on set also starts on
	   Recommended (the next step); render control on WITH standby off is the rpson test, standby on the rc6on test */
	/* gfx7 (17 Dec 11:55 log): Recommended has render standby ON again. A laptop on the 1530k set (render control
	   off + forceRenderStandby=0) opens on Recommended as the next step, like xpsgfx3 did for older sets; the
	   rc6off test is only ever picked by hand. Render control on is the rpson test with or without standby */
	/* gfx7b (17 Dec 04:12 UTC): Recommended is render standby OFF again (wake hangs with it on); render control off
	   still opens on Recommended, so a laptop on the standby-on test goes back to it as the next step */
	/* gfx7c (owner 17 Dec): Recommended = render control off + standby ON again; render control off opens
	   on Recommended whatever the standby flag, so a 1530l laptop (standby off) gets it as the next step */
	/* gfx8 (owner 17 Dec): Recommended = render control on + smoother + standby on; a laptop on the old
	   render-control-off Recommended opens on the new one as the next step; the rpsoff test is only picked by hand */
	(void)r;
	if (Y && D && F && !A) return 0;
	return NGFX - 1;
}
/* hdmi5: the HDMI pop-up is gone (layout final, 17 Dec); every install sends XPSSMC_HDMI=1 */
static const char *kTouch[] = {"keep", "voodoo", "native"};   /* touchopt1, tsd1, tsd2: install-xps-efi XPSSMC_TOUCH */
static id gCas;                                    /* casync3: smoother window animations, install-xps-efi XPSSMC_CASYNC */
static int gCasAll;                                /* the kexts are in this build; without them only Keep and Off */
static id gMusic;                                  /* music1: Apple Music fix, install-xps-efi XPSSMC_MUSIC */
static long gMusicWas;
static long musicNow(void) {                       /* what the EFI on this laptop has: the "opt" line install-xps-efi leaves */
	char l[900];
	long on = 0;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f) return 0;
	while (fgets(l, sizeof(l), f))
		if (!strncmp(l, "opt\tmusic\ton\t", 13)) on = 1;
	fclose(f);
	return on;
}
static const char *musicPick(void) {               /* untouched: as the EFI has it */
	long on = gMusic && mGetLong(gMusic, "state") ? 1 : 0;
	return !gMusic || on == gMusicWas ? "keep" : on ? "on" : "off";
}
static const char *casPick(void) {
	static const char *all[] = {"keep", "own", "author", "off"}, *few[] = {"keep", "off"};
	long i = gCas ? mGetLong(gCas, "indexOfSelectedItem") : 0;
	return i <= 0 || i >= (gCasAll ? 4 : 2) ? "keep" : (gCasAll ? all : few)[i];
}
static id gOld;                                    /* osv1: older macOS next to 15 and 26, install-xps-efi XPSSMC_OLDOS */
static const char *kOld[] = {"keep", "none", "sonoma", "ventura", "monterey", "bigsur", "catalina", "mojave", "highsierra"};
#define NOLD ((long)(sizeof(kOld) / sizeof(kOld[0])))
static const char *oldPick(void) { long i = gOld ? mGetLong(gOld, "indexOfSelectedItem") : 0; return kOld[i > 0 && i < NOLD ? i : 0]; }
/* wifi6k: XPSSMC_WIFICARD / XPSSMC_WLMODE. With the driver on Keep the card is passed only when picked by hand */
/* cards1: every card that fits the 9550's M.2 key E slot (CARDS.tsv beside xps-devopt.sh); 0 = the one in this laptop */
static const char *kWcard[] = {"auto", "killer1535", "ac8260", "ac7265", "ac8265", "ac3165", "ac3168", "ac9260", "ax1650",
	"ax200", "ax1675", "ax210", "be200", "cnvi", "bcm94360ng", "dw1560", "dw1820a", "dw1830"};   /* brcm1: + dw1830 */
static const char *kWcardT[] = {"Card in This Laptop", "Killer 1535 (Factory)", "Intel AC 8260 (Factory)",
	"Intel AC 7265", "Intel AC 8265", "Intel AC 3165", "Intel AC 3168", "Intel AC 9260", "Killer AX1650", "Intel AX200",
	"Killer AX1675", "Intel AX210", "Intel BE200", "Intel CNVi (AX201, AX211\u2026)", "Broadcom BCM94360NG",
	"Dell DW1560", "Dell DW1820A", "Dell DW1830"};
#define NWCARD ((long)(sizeof(kWcard) / sizeof(kWcard[0])))
static id gWcard, gWmode;
static void wmodeSync(void);                     /* sheet3: in xps_wifiextras.inc */
static void orEnv(char *out, size_t n);          /* rvw8: in xps_wifiextras.inc */
static void newDefs(void);                       /* defs1: in xps_wifiextras.inc */
static char gWcTip[NWCARD][400], gWcFam[NWCARD][8], gWcDet[16];
static const char *kWmode[] = {"keep", "standard", "airdrop", "eric", "brcm", "brcmtb"};   /* brcm1: Broadcom drivers */
#define NWMODE ((long)(sizeof(kWmode) / sizeof(kWmode[0])))
static long wmodeIdx(void) { long m = gWmode ? mGetLong(gWmode, "indexOfSelectedItem") : 0; return m >= 0 && m < NWMODE ? m : 0; }
static const char *wifiCard(void) {
	long c = gWcard ? mGetLong(gWcard, "indexOfSelectedItem") : 0, m = gWmode ? mGetLong(gWmode, "indexOfSelectedItem") : 0;
	if (c < 0 || c >= NWCARD) c = 0;
	return (c == 0 && m <= 0) ? "keep" : kWcard[c];
}
extern size_t strcspn(const char *s, const char *reject);
static void wcLoad(void) {                        /* cards1: support text + family per card, and the card found now */
	char p[1300], line[1200];
	snprintf(p, sizeof(p), "%s/CARDS.tsv", gPayload);
	FILE *f = fopen(p, "r");
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			char *fld[8] = {0}, *s = line;
			int n = 0;
			if (line[0] == '#') continue;
			line[strcspn(line, "\r\n")] = 0;
			while (n < 8) { char *t = strchr(s, '\t'); fld[n++] = s; if (!t) break; *t = 0; s = t + 1; }
			if (n < 8) continue;
			for (long i = 1; i < NWCARD; i++)
				if (!strcmp(fld[0], kWcard[i])) {
					snprintf(gWcFam[i], sizeof(gWcFam[i]), "%s", fld[4]);
					snprintf(gWcTip[i], sizeof(gWcTip[i]), "%s", fld[7]);
				}
		}
		fclose(f);
	}
	snprintf(p, sizeof(p), "/bin/bash '%s/xps-devopt.sh' detect 2>/dev/null", gPayload);
	if (!strchr(gPayload, '\'') && (f = popen(p, "r"))) {
		while (fgets(line, sizeof(line), f))
			if (!strncmp(line, "X\twifi\t", 7)) {
				line[strcspn(line, "\r\n")] = 0;
				snprintf(gWcDet, sizeof(gWcDet), "%s", line + 7);
			}
		pclose(f);
	}
}
static const char *wcFam(const char *id) {         /* iwm, iwx, be (Intel, itlwm), qca, cnvi, brcm */
	for (long i = 1; i < NWCARD; i++)
		if (!strcmp(id, kWcard[i]) && gWcFam[i][0]) return gWcFam[i];
	return !strncmp(id, "ax", 2) ? "iwx" : !strncmp(id, "be", 2) ? "be" : !strncmp(id, "ac", 2) ? "iwm" : "-";
}
static int wcIntel(const char *id) { const char *f = wcFam(id); return !strcmp(f, "iwm") || !strcmp(f, "iwx") || !strcmp(f, "be"); }
static int gOcvForce;                              /* ocv1: Deploy Anyway after an ocvalidate stop (one run) */
static int gWxUsed, gWxMissing;                    /* wx1: Extra Options sheet used / no EXTRAS.tsv; its picks */
static char gWxOut[640];                          /* rows1: was 400, for up to 48 rows */
static id gWxBtn;
static id gAoBtn;                                  /* addons1: Add-ons… (xps_addons.inc) */
/* uv1b (owner, 30 Dec 2026): the undervolt of XPSSMC 1.4.22 and its
   helper. A pick goes to install-xps-extras.command as the word uv-off or uv-<millivolts>.
   uv1c (owner, 30 Dec) and uv100 (owner, 31 Dec): 100 mV is picked
   on a laptop where nothing was chosen yet (no undervolt.conf). */
static const int kUv[] = {-1, 0, 50, 80, 100};     /* the pop-up's items: keep, off, millivolts */
static int gUvAll;                                 /* the helper is in this copy of the installer */
static int uvNow(void) {                           /* millivolts set up on this laptop, 0 = off */
	int on = 1, mv = 0;
	char l[200];
	if (access("/Library/LaunchDaemons/org.xpssmc.undervolt.plist", 0) != 0) return 0;
	FILE *f = fopen("/Library/Application Support/XPSSMC/undervolt.conf", "r");
	if (!f) return 0;
	while (fgets(l, sizeof(l), f)) {
		if (!strncmp(l, "on=", 3)) on = atoi(l + 3);
		if (!strncmp(l, "mv=", 3)) mv = atoi(l + 3);
	}
	fclose(f);
	return on ? mv : 0;
}
static long uvDef(void) {                          /* the item to start on: 100 mV once, after that what was chosen stays */
	return gUvAll && access("/Library/Application Support/XPSSMC/undervolt.conf", 0) != 0 ? 4 : 0;
}
static int uvPick(void) {                          /* -1: leave it as it is */
	long i = gUv && gUvAll ? mGetLong(gUv, "indexOfSelectedItem") : 0;
	return kUv[i > 0 && i < (long)(sizeof(kUv) / sizeof(kUv[0])) ? i : 0];
}
static void uvWord(char *out, size_t n) {
	int p = uvPick();
	size_t l = strlen(out);
	if (p == 0) snprintf(out + l, n - l, "uv-off ");
	else if (p > 0) snprintf(out + l, n - l, "uv-%d ", p);
}
static int uvOwnDriver(void) {                     /* uv2: XPSUnlock.efi is on the laptop's EFI (install-xps-efi's "driver" line) */
	char l[900];
	int on = 0;
	FILE *f = fopen("/Library/Application Support/XPSSMC/efi-options.txt", "r");
	if (!f) return 0;
	while (fgets(l, sizeof(l), f))
		if (!strncmp(l, "driver\tunlock\ton", 16)) on = 1;
	fclose(f);
	return on;
}
static int uvNeedsBios(void) {                     /* 1: an undervolt is on, and the BIOS is not known to allow it yet; 2 (uv2): XPSUnlock.efi sees to it */
	int lock = -1;
	if (uvNow() <= 0) return 0;
	io_object_t xs = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
	CFStringRef k = CFStringCreateWithCString(0, "uv-lock", kCFStringEncodingUTF8);
	CFTypeRef v = (xs && k) ? IORegistryEntryCreateCFProperty(xs, k, 0, 0) : 0;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &lock);
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (xs) IOObjectRelease(xs);
	return lock == 0 ? 0 : uvOwnDriver() ? 2 : 1;
}
static void aoEnv(char *out, size_t n);
static void aoWords(char *out, size_t n);
static void powerEnv(char *out, size_t n) {
	static const char *cpu[] = {"keep", "performance", "balanced", "battery"};
	long c = gCpu ? mGetLong(gCpu, "indexOfSelectedItem") : 0;
	long g = gGfx ? mGetLong(gGfx, "indexOfSelectedItem") : (long)NGFX - 1;
	snprintf(out, n, "XPSSMC_DEFS=1223 XPSSMC_TBSTAGE=%d XPSSMC_CPU=%s XPSSMC_HIBER=%d XPSSMC_IGPU=%s XPSSMC_BTA2DP=%d XPSSMC_SPKBASS=%d XPSSMC_SDBOOT=%d XPSSMC_TOUCH=%s XPSSMC_HDMI=1 XPSSMC_MUSIC=%s XPSSMC_CASYNC=%s XPSSMC_OLDOS=%s XPSSMC_WIFICARD=%s XPSSMC_WLMODE=%s", mGetLong(gTb, "indexOfSelectedItem") == 0 ? 4 : 0,
	         cpu[c >= 0 && c < 4 ? c : 0], gHib && mGetLong(gHib, "state") ? 1 : 0, kGfx[g >= 0 && g < (long)NGFX ? g : (long)NGFX - 1],
	         gBt && mGetLong(gBt, "state") ? 1 : 0, gBass && mGetLong(gBass, "state") ? 1 : 0, gSd && mGetLong(gSd, "state") ? 1 : 0,
	         kTouch[gTouch ? (mGetLong(gTouch, "indexOfSelectedItem") & 3) % 3 : 0],
	         musicPick(), casPick(), oldPick(), wifiCard(), kWmode[wmodeIdx()]);   /* brcm1: no "& 3" mask, six driver items */   /* bt1, sdopt1, touchopt1, wifi6k */
	if (gWxUsed && strlen(out) + 21 + strlen(gWxOut) < n)   /* wx1 */
		snprintf(out + strlen(out), n - strlen(out), " XPSSMC_WIFIEXTRAS=%s", gWxOut);
	if (strlen(out) + 20 < n)                      /* autodump1 */
		snprintf(out + strlen(out), n - strlen(out), " XPSSMC_AUTODUMP=%d", gDump && mGetLong(gRadio[1], "state") && mGetLong(gDump, "state") ? 1 : 0);
	if (strlen(out) + 20 < n)                      /* text1 */
		snprintf(out + strlen(out), n - strlen(out), " XPSSMC_BOOTTEXT=%d", gBootText && mGetLong(gRadio[1], "state") && mGetLong(gBootText, "state") ? 1 : 0);
	if (gUvAll && strlen(out) + 15 < n)            /* uv2: XPSUnlock.efi goes with the undervolt */
		snprintf(out + strlen(out), n - strlen(out), " XPSSMC_UV=%s", uvPick() > 0 || (uvPick() < 0 && uvNow() > 0) ? "on" : "off");
	orEnv(out, n);                                 /* rvw8 */
	aoEnv(out, n);                                 /* addons1: only what the Add-ons sheet changed */
	if (gOcvForce && strlen(out) + 22 < n)          /* ocv1 */
		snprintf(out + strlen(out), n - strlen(out), " EFI5920G_OCV_FORCE=1");
}

static int startEfi(const char *mode, int planOnly, const char *restoreDir) {
	const char *home = getenv("HOME"), *user = getenv("USER");
	char qh[600], qu[200], qp[1100], qr[600], q1[300], q2[300], cmd[4096];
	if (newFiles(q1, sizeof(q1), q2, sizeof(q2)) != 0)
		return -1;
	char bk[600];
	snprintf(bk, sizeof(bk), "%s/XPSSMC-EFI-backups", home ? home : "/tmp");
	shq(bk, qh, sizeof(qh));
	shq(user ? user : "", qu, sizeof(qu));
	shq(gPayload, qp, sizeof(qp));
	qr[0] = 0;
	if (restoreDir)
		shq(restoreDir, qr, sizeof(qr));
	char tb[1200];                                 /* wx1: was 96 */
	powerEnv(tb, sizeof(tb));
	if (restoreDir) {                              /* rescue1 */
		char qf[600];
		tb[0] = 0;
		if (gRescueFrom[0]) {
			shq(gRescueFrom, qf, sizeof(qf));
			snprintf(tb, sizeof(tb), "XPSSMC_RESCUE_FROM=%s", qf);
		}
	}
	snprintf(cmd, sizeof(cmd),
		"rm -f %s %s; cd %s && ( /usr/bin/env XPSSMC_GUI=1 %s XPSSMC_BACKUP_DIR=%s XPSSMC_OWNER=%s XPSSMC_PROGRESS=%s %s "
		"/bin/bash ./install-xps-efi.command %s %s; echo \"EXIT $?\" >> %s ) > %s 2>&1 < /dev/null &",
		q1, q2, qp, planOnly ? "XPSSMC_PLAN_ONLY=1" : "XPSSMC_YES=1", qh, qu, q1, tb,
		mode, restoreDir ? qr : "", q1, q2);
	return runRoot(cmd);
}

/* usb1: the EFI-XPS9550-READY folder this app is in (Extras/Install XPS EFI.app), for USB Installer Maker's copy. From a
   download macOS runs the app from a random read-only path (App Translocation, 10.12+), so its real place is asked for.
   Opening a file there as the user brings up macOS's Downloads question for this app, before the root script reads it. */
extern void *dlopen(const char *path, int mode);
static void pkgDir(char *q, size_t n) {
	char bp[1024], p[1100], f[1200];
	snprintf(bp, sizeof(bp), "%s", utf8(m0(m0(C("NSBundle"), "mainBundle"), "bundlePath")));
	if (strstr(bp, "/AppTranslocation/")) {
		void *sec = dlopen("/System/Library/Frameworks/Security.framework/Security", 1);
		CFTypeRef (*orig)(CFTypeRef, void *) = sec ? (CFTypeRef (*)(CFTypeRef, void *))dlsym(sec, "SecTranslocateCreateOriginalPathForURL") : 0;
		CFTypeRef (*mk)(void *, const unsigned char *, long, unsigned char) =
			(CFTypeRef (*)(void *, const unsigned char *, long, unsigned char))dlsym((void *)-2, "CFURLCreateFromFileSystemRepresentation");
		unsigned char (*get)(CFTypeRef, unsigned char, unsigned char *, long) =
			(unsigned char (*)(CFTypeRef, unsigned char, unsigned char *, long))dlsym((void *)-2, "CFURLGetFileSystemRepresentation");
		CFTypeRef u = orig && mk && get ? mk(0, (const unsigned char *)bp, (long)strlen(bp), 1) : 0;
		CFTypeRef o = u ? orig(u, 0) : 0;
		if (o && get(o, 1, (unsigned char *)p, sizeof(p)))
			snprintf(bp, sizeof(bp), "%s", p);
		if (o) CFRelease(o);
		if (u) CFRelease(u);
	}
	snprintf(p, sizeof(p), "%s/../..", bp);
	snprintf(f, sizeof(f), "%s/EFI/OC/config.plist", p);
	FILE *h = fopen(f, "r");
	if (h) fclose(h);
	shq(h ? p : "", q, n);
}

/* 2.7.2: the extras are installed as root too (macOS remembers the password from the EFI step), so an old copy owned
   by someone else cannot stop them; install-xps-extras.command checks every copy file by file and says so */
static int startExtras(int app, int login, int pane, int inst) {
	const char *home = getenv("HOME"), *user = getenv("USER");
	char q1[300], q2[300], qx[1200], qh[600], qu[200], qb[1200], qk[1300], bp[1024], ex[1100], cmd[6400], ao[60];
	aoWords(ao, sizeof(ao));                       /* addons1 */
	uvWord(ao, sizeof(ao));                        /* uv1b */
	pkgDir(qk, sizeof(qk));                        /* usb1 */
	if (newFiles(q1, sizeof(q1), q2, sizeof(q2)) != 0)
		return -1;
	snprintf(ex, sizeof(ex), "%s/extras", gPayload);
	shq(ex, qx, sizeof(qx));
	shq(home ? home : "", qh, sizeof(qh));
	shq(user ? user : "", qu, sizeof(qu));
	snprintf(bp, sizeof(bp), "%s", utf8(m0(m0(C("NSBundle"), "mainBundle"), "bundlePath")));
	shq(bp, qb, sizeof(qb));
	snprintf(cmd, sizeof(cmd),
		"rm -f %s %s; cd %s && ( /usr/bin/env XPSSMC_EXTRAS='%s%s%s%s%s%s' XPSSMC_USER=%s XPSSMC_HOME=%s XPSSMC_INSTALLER_APP=%s "
		"XPSSMC_PKG=%s XPSSMC_PROGRESS=%s /bin/bash ./install-xps-extras.command; echo \"EXIT $?\" >> %s ) > %s 2>&1 < /dev/null &",
		q1, q2, qx, app ? "app " : "", login ? "login " : "", pane ? "pane " : "", inst ? "installer " : "", ao,
		parWanted() ? "parallels" : "", qu, qh, qb, qk, q1, q1, q2);
	return runRoot(cmd);
}

/* everything in one root run: install-xps-efi.command (no questions), then - only if that worked - the extras;
   one progress file ("EFIEXIT n" between the two), one result file */
static int startAll(const char *mode, int app, int login, int pane, int inst) {
	const char *home = getenv("HOME"), *user = getenv("USER");
	char qh[600], qbk[600], qu[200], qp[1100], qx[1200], qb[1200], qk[1300], q1[300], q2[300], bk[600], ex[1100], bp[1024], cmd[8400];
	pkgDir(qk, sizeof(qk));                        /* usb1 */
	if (newFiles(q1, sizeof(q1), q2, sizeof(q2)) != 0)
		return -1;
	snprintf(bk, sizeof(bk), "%s/XPSSMC-EFI-backups", home ? home : "/tmp");
	shq(bk, qbk, sizeof(qbk));
	shq(home ? home : "", qh, sizeof(qh));
	shq(user ? user : "", qu, sizeof(qu));
	shq(gPayload, qp, sizeof(qp));
	snprintf(ex, sizeof(ex), "%s/extras", gPayload);
	shq(ex, qx, sizeof(qx));
	snprintf(bp, sizeof(bp), "%s", utf8(m0(m0(C("NSBundle"), "mainBundle"), "bundlePath")));
	shq(bp, qb, sizeof(qb));
	char tb[1200];                                 /* wx1: was 96 */
	powerEnv(tb, sizeof(tb));
	char extras[140], ao[60];
	aoWords(ao, sizeof(ao));                       /* addons1 */
	uvWord(ao, sizeof(ao));                        /* uv1b */
	snprintf(extras, sizeof(extras), "%s%s%s%s%s%s", app ? "app " : "", login ? "login " : "", pane ? "pane " : "", inst ? "installer " : "", ao,
	         parWanted() ? "parallels" : "");
	snprintf(cmd, sizeof(cmd),
		"rm -f %s %s; ( cd %s && /usr/bin/env XPSSMC_GUI=1 XPSSMC_YES=1 %s XPSSMC_BACKUP_DIR=%s XPSSMC_OWNER=%s XPSSMC_PROGRESS=%s "
		"/bin/bash ./install-xps-efi.command %s; rc=$?; echo \"EFIEXIT $rc\" >> %s; "
		"if [ $rc = 0 ] && [ -n '%s' ]; then cd %s && /usr/bin/env XPSSMC_EXTRAS='%s' XPSSMC_USER=%s XPSSMC_HOME=%s "
		"XPSSMC_INSTALLER_APP=%s XPSSMC_PKG=%s XPSSMC_PROGRESS=%s /bin/bash ./install-xps-extras.command; rc=$?; fi; "
		"echo \"EXIT $rc\" >> %s ) > %s 2>&1 < /dev/null &",
		q1, q2, qp, tb, qbk, qu, q1, mode, q1, extras, qx, extras, qu, qh, qb, qk, q1, q1, q2);
	return runRoot(cmd);
}

static void step(int i, int st) {
	static const char *mark[5] = {"\xE2\x97\x8B", "\xE2\x96\xB6", "\xE2\x9C\x93", "\xE2\x9C\x97", "\xE2\x80\x93"};   /* ○ ▶ ✓ ✗ – */
	static const CGFloat ink[5][3] = {{0.55, 0.55, 0.55}, {0.10, 0.40, 0.95}, {0.15, 0.62, 0.25}, {0.85, 0.15, 0.12}, {0.55, 0.55, 0.55}};
	if (i < 0 || i >= NSTEP || !gStepMark[i])
		return;
	gStepState[i] = st;
	m1(gStepMark[i], "setStringValue:", ns(mark[st]));
	static const char *sys[5] = {"systemGrayColor", "systemBlueColor", "systemGreenColor", "systemRedColor", "systemGrayColor"};
	id col = ((signed char (*)(id, SEL, SEL))objc_msgSend)(C("NSColor"), S("respondsToSelector:"), S(sys[st])) ?
		m0(C("NSColor"), sys[st]) :                     /* 2.8.2: AppKit's own, a lighter shade in Dark */
		((id (*)(id, SEL, CGFloat, CGFloat, CGFloat, CGFloat))objc_msgSend)(C("NSColor"),
		S("colorWithCalibratedRed:green:blue:alpha:"), ink[st][0], ink[st][1], ink[st][2], 1.0);
	m1(gStepMark[i], "setTextColor:", col);
	m1(gStepText[i], "setFont:", font(13.0, st == 1));
	m1(gStepText[i], "setTextColor:", st == 0 || st == 4 ? grey(0.45) : grey(0.10));
}
static void stepsReset(void) { for (int i = 0; i < NSTEP; i++) step(i, 0); }
static int stepNow(void) { for (int i = 0; i < NSTEP; i++) if (gStepState[i] == 1) return i; return -1; }
static void stepTo(int i) {                        /* everything before i done, i now */
	for (int k = 0; k < i && k < NSTEP; k++)
		if (gStepState[k] < 2) step(k, 2);
	if (i < NSTEP && gStepState[i] == 0) step(i, 1);
}


/* simple1: Simple (default) / Advanced views. Rows are told apart by their place in the (flipped) form: the Options
   block down to Also Install, and Parallels, are Advanced; Also Install and the bottom row move up in Simple. */
#define VM_MAX 200
static int gAdvanced, vmAdvN, vmMoveN, vmReady;
static CGFloat gAlsoY, gParY, vmDA, vmDB;
static id gAdvBtn, vmAdv[VM_MAX], vmMove[VM_MAX], gCcItem;
static NSRect vmMoveF[VM_MAX];
static int vmBottom[VM_MAX];
static void vmCapture(void) {
	id sv = m0(gView, "subviews");
	long n = mGetLong(sv, "count");
	vmAdvN = vmMoveN = 0;
	for (long i = 0; i < n; i++) {
		id v = ((id (*)(id, SEL, unsigned long))objc_msgSend)(sv, S("objectAtIndex:"), (unsigned long)i);
		if (v == gAdvBtn) continue;
		NSRect f = ui_rect(v, "frame");
		CGFloat y = f.origin.y;
		if ((y >= 346 && y < gAlsoY - 4) || (y >= gParY - 4 && y < H - 62)) {
			if (vmAdvN < VM_MAX) vmAdv[vmAdvN++] = v;
		} else if (y >= gAlsoY - 4 && y < gParY - 4) {
			if (vmMoveN < VM_MAX) { vmMove[vmMoveN] = v; vmMoveF[vmMoveN] = f; vmBottom[vmMoveN++] = 0; }
		} else if (y >= H - 62) {
			if (vmMoveN < VM_MAX) { vmMove[vmMoveN] = v; vmMoveF[vmMoveN] = f; vmBottom[vmMoveN++] = 1; }
		}
	}
	vmDA = gAlsoY - 350;                           /* Also Install takes the Options header's place */
	vmDB = vmDA + (H - 58 - gParY) - 18;           /* the bottom row follows, with the gap it has in Advanced */
	if (vmDB < vmDA) vmDB = vmDA;
	vmReady = 1;
}
/* hib13: on, unless it was switched off here or in the pane */
static long hibDef(void) { return access("/Library/Preferences/org.xpssmc.hibernate-off", 0) != 0; }
static void vmDefaults(void) {                     /* Simple: the recommended choice on every hidden row */
	if (gGfx) mLong(gGfx, "selectItemAtIndex:", 0);
	mLong(gRadio[0], "setState:", 1);
	mLong(gRadio[1], "setState:", 0);
	if (gDump) mLong(gDump, "setState:", 0);
	if (gBootText) mLong(gBootText, "setState:", 0);
	if (gTouch) mLong(gTouch, "selectItemAtIndex:", 0);
	if (gCas) mLong(gCas, "selectItemAtIndex:", 0);   /* casync3 */
	if (gWcard) mLong(gWcard, "selectItemAtIndex:", 0);
	wmodeSync();                                   /* sheet3 */
	if (gWmode) mLong(gWmode, "selectItemAtIndex:", 0);
	if (gCpu) mLong(gCpu, "selectItemAtIndex:", 0);
	newDefs();                                     /* defs1 */
	if (gHib) mLong(gHib, "setState:", hibDef());  /* hib13 */
	if (gUv) mLong(gUv, "selectItemAtIndex:", uvDef());   /* uv1b */
}
static void vmApply(int anim) {
	if (!vmReady) return;
	int adv = gAdvanced;
	if (!adv)
		for (int i = 0; i < vmAdvN; i++)
			mBool(vmAdv[i], "setHidden:", 1);
	for (int i = 0; i < vmMoveN; i++) {
		NSRect f = vmMoveF[i];
		if (!adv) f.origin.y -= vmBottom[i] ? vmDB : vmDA;
		ui_setFrame(vmMove[i], f);
	}
	CGFloat hc = adv ? H : H - vmDB;
	NSRect cv = ui_rect(gView, "frame");
	if (cv.size.height != hc) {
		NSRect wf = ui_rect(gWin, "frame");
		CGFloat d = cv.size.height - hc;
		wf.origin.y += d;
		wf.size.height -= d;
		((void (*)(id, SEL, NSRect, BOOL, BOOL))objc_msgSend)(gWin, S("setFrame:display:animate:"), wf, 1,
			(BOOL)(anim && !uiAnimReduceMotion()));
		ui_setFrame(gView, R(0, 0, W, hc));
	}
	if (gAdvBtn) m1(gAdvBtn, "setTitle:", ns(adv ? "Basic" : "Advanced"));
	if (gRunning && gRunBasic[0]) setText(gRunning, adv ? gRunAdv : gRunBasic);   /* lay1i */
	if (gCcItem) mBool(gCcItem, "setHidden:", !adv);   /* lay1i: Check Config is an expert's tool */
}
static void dumpShow(void) {                       /* autodump1 */
	if (gDump) mBool(gDump, "setHidden:", !gAdvanced || !mGetLong(gRadio[1], "state"));
	if (gBootText) mBool(gBootText, "setHidden:", !gAdvanced || !mGetLong(gRadio[1], "state"));   /* text1 */
}
static void enableChoices(int on);
static void pw_prefSet(const char *key, int val);   /* perm_win_xps.h, included below */
static int pw_prefInt(const char *key, int def);
static void advPressed(id self, SEL _c, id sender) {
	gAdvanced = !gAdvanced;
	pw_prefSet("InstallerAdvanced", gAdvanced);
	if (gAdvanced)
		for (int i = 0; i < vmAdvN; i++)
			mBool(vmAdv[i], "setHidden:", 0);
	else
		vmDefaults();
	vmApply(1);
	enableChoices(gState == 0 || gState == 5 || gState == 6);   /* "Show unavailable options" hides its own again */
}
static void enableChoices(int on) {
	for (int i = 0; i < 2; i++)
		mBool(gRadio[i], "setEnabled:", on);
	if (gDump) mBool(gDump, "setEnabled:", on);
	dumpShow();
	mBool(gTb, "setEnabled:", on);
	if (gGfx) mBool(gGfx, "setEnabled:", on);
	if (gCpu) mBool(gCpu, "setEnabled:", on);
	if (gHib) mBool(gHib, "setEnabled:", on);
	if (gUv) mBool(gUv, "setEnabled:", on && gUvAll);   /* uv1b */
	if (gBt) mBool(gBt, "setEnabled:", on);        /* bt1 */
	if (gBass) mBool(gBass, "setEnabled:", on);    /* bass1 */
	if (gMusic) mBool(gMusic, "setEnabled:", on);  /* music1 */
	if (gSd) mBool(gSd, "setEnabled:", on);        /* sdopt1 */
	if (gTouch) mBool(gTouch, "setEnabled:", on);  /* touchopt1 */
	if (gOld) mBool(gOld, "setEnabled:", on);      /* osv1 */
	if (gCas) mBool(gCas, "setEnabled:", on);      /* casync3 */
	if (gWcard) mBool(gWcard, "setEnabled:", on);  /* wifi6k */
	if (gWmode) mBool(gWmode, "setEnabled:", on);
	if (gWxBtn) mBool(gWxBtn, "setEnabled:", on && !gWxMissing);   /* wx1 */
	if (gAoBtn) mBool(gAoBtn, "setEnabled:", on);  /* addons1 */
	if (gPar) mBool(gPar, "setEnabled:", on && parInstalled());
	for (int i = 0; i < 3; i++)
		mBool(gEx[i], "setEnabled:", on);
	mBool(gEx[3], "setEnabled:", on && mGetLong(gEx[0], "state"));
	mBool(gSaved, "setEnabled:", on && mGetLong(gSaved, "numberOfItems") > 0 &&
		strncmp(utf8(m0(gSaved, "titleOfSelectedItem")), "EFI-", 4) == 0);
	mBool(gPutBack, "setEnabled:", on && mGetLong(gSaved, "numberOfItems") > 0 &&
		strncmp(utf8(m0(gSaved, "titleOfSelectedItem")), "EFI-", 4) == 0);
	if (gWin) {                                   /* ui7i: never hidden: the run buttons, the sub-option of a switch */
		static int never;
		if (!never) { never = 1; uiAvailNever(gMain); uiAvailNever(gSecond); uiAvailNever(gEx[3]); }
		uiAvailWindowSync(m0(gWin, "contentView"), !on);
	}
	vmApply(0);                                    /* simple1 */
}
/* lay1i: the two bottom buttons change title with the state, so their tooltips are set with the title */
static const char *btnTip(const char *t) {
	static const char *k[][2] = {
		{"Install Everything", "Installs the EFI and what is ticked under Also Install. macOS asks for your password once."},
		{"Try Again", "Runs the install again from the start."},
		{"Install Now", "Writes the listed changes. The EFI there now is saved first."},
		{"Restart\xE2\x80\xA6", "Asks whether to restart now or later."},
		{"Quit", "Closes the installer without changing anything more."},
		{"Back", "Goes back without installing anything."},
	};
	for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
		if (!strcmp(t, k[i][0])) return k[i][1];
	return 0;
}
static void btnSet(id b, const char *t, int enabled) {
	const char *tip = btnTip(t);
	m1(b, "setTitle:", ns(t));
	mBool(b, "setEnabled:", enabled);
	m1(b, "setToolTip:", tip ? ns(tip) : (id)0);
}
static void setMain(const char *t, int enabled) { btnSet(gMain, t, enabled); }
static void setSecond(const char *t, int enabled) { btnSet(gSecond, t, enabled); }
static void bar(double pct, int busy) {
	mBool(gBar, "setIndeterminate:", busy);
	if (busy)
		m1(gBar, "startAnimation:", (id)0);
	else {
		m1(gBar, "stopAnimation:", (id)0);
		mDouble(gBar, "setDoubleValue:", pct);
	}
}

static int filled(const char *p) {                  /* rvw2: can be read and is not empty */
	char b[8];
	void *f = fopen(p, "r");
	int r = f && fgets(b, sizeof(b), f);
	if (f) fclose(f);
	return r;
}
static long addSaved(id pop) {                     /* rescue1: also the rescue USB's list */
	const char *home = getenv("HOME");
	char dir[600];
	snprintf(dir, sizeof(dir), "%s/XPSSMC-EFI-backups", home ? home : "/tmp");
	id fm = m0(C("NSFileManager"), "defaultManager");
	id list = ((id (*)(id, SEL, id, id *))objc_msgSend)(fm, S("contentsOfDirectoryAtPath:error:"), ns(dir), (id *)0);
	id sorted = list ? m1(list, "sortedArrayUsingSelector:", (id)S("compare:")) : 0;
	long n = sorted ? mGetLong(sorted, "count") : 0, added = 0;
	for (long i = n - 1; i >= 0; i--) {            /* newest first */
		const char *nm = utf8(((id (*)(id, SEL, long))objc_msgSend)(sorted, S("objectAtIndex:"), i));
		if (strncmp(nm, "EFI-", 4))
			continue;
		char cfg[900];
		snprintf(cfg, sizeof(cfg), "%s/%s/OC/config.plist", dir, nm);
		if (!filled(cfg))
			continue;
		snprintf(cfg, sizeof(cfg), "%s/%s/OC/OpenCore.efi", dir, nm);   /* rescue2: only complete ones */
		if (!filled(cfg))
			continue;
		snprintf(cfg, sizeof(cfg), "%s/%s/BOOT/BOOTx64.efi", dir, nm);
		if (!filled(cfg))
			continue;
		m1(pop, "addItemWithTitle:", ns(nm));
		added++;
	}
	return added;
}
/* bq: the copies the XPSSMC settings make before one changed option. They belong to root, so their names are all this app can see;
   the installer checks the picked one before it touches anything */
#define QUICKBK "/Library/Application Support/XPSSMC/EFI-backups"
#define QUICKTAG " (settings change)"
static long addQuick(id pop) {
	id fm = m0(C("NSFileManager"), "defaultManager");
	id list = ((id (*)(id, SEL, id, id *))objc_msgSend)(fm, S("contentsOfDirectoryAtPath:error:"), ns(QUICKBK), (id *)0);
	id sorted = list ? m1(list, "sortedArrayUsingSelector:", (id)S("compare:")) : 0;
	long n = sorted ? mGetLong(sorted, "count") : 0, added = 0;
	for (long i = n - 1; i >= 0; i--) {
		const char *nm = utf8(((id (*)(id, SEL, long))objc_msgSend)(sorted, S("objectAtIndex:"), i));
		char t[300];
		if (strncmp(nm, "EFI-", 4) || strlen(nm) > 200)
			continue;
		snprintf(t, sizeof(t), "%s" QUICKTAG, nm);
		m1(pop, "addItemWithTitle:", ns(t));
		added++;
	}
	return added;
}
static void loadSaved(void) {
	m0(gSaved, "removeAllItems");
	if (!(addSaved(gSaved) + addQuick(gSaved)))
		m1(gSaved, "addItemWithTitle:", ns("No Saved EFIs Yet"));
}

static void reset(void) {
	gState = 0;
	enableChoices(1);
	setMain("Install Everything", 1);
	setSecond("Quit", 1);
	bar(0, 0);
	stepsReset();
	say("Press Install Everything. macOS asks for your password once; everything else is done for you.");
}

/* lines appended to a file since the last look */
static void readNew(const char *path, long *off, void (*line)(const char *)) {
	void *f = fopen(path, "r");
	if (!f)
		return;
	char b[600];
	long pos = 0;
	while (fgets(b, sizeof(b), f)) {
		long l = 0;
		while (b[l]) l++;
		if (pos >= *off) {
			line(b);
			*off = pos + l;
		}
		pos += l;
	}
	fclose(f);
	if (pos < *off)                             /* last1: the installer started a new log file */
		*off = 0;
}
static int gExit = -999;
static char gPlan[16000];
static void progLine(const char *l) {
	if (!strncmp(l, "EXIT ", 5)) {
		gExit = atoi(l + 5);
		return;
	}
	if (!strncmp(l, "EFIEXIT ", 8)) {              /* one-button run: the EFI part is over */
		int rc = atoi(l + 8);
		if (rc == 0) {
			if (gMusic) gMusicWas = mGetLong(gMusic, "state");   /* br: the EFI has it, also when Extras fail after this */
			gPhase = 2;
			stepTo(3);
			if (gStepState[3] == 4) stepTo(4);
			bar(72, 0);
		}
		return;
	}
	if (l[0] == 'P' && l[1] == ' ' && gState == 8) {
		int pct = atoi(l + 2);
		const char *t = l + 2;
		while (*t && *t != ' ') t++;
		while (*t == ' ') t++;
		char s[300];
		snprintf(s, sizeof(s), "%s", t);
		for (char *p = s; *p; p++) if (*p == '\n') *p = 0;
		if (gPhase == 1) {
			bar(pct * 0.72, 0);
			stepTo(pct >= 60 ? 2 : pct >= 30 ? 1 : 0);
		} else {
			bar(72 + pct * 0.28, 0);
		}
		if (strcmp(s, "Done."))
			say(s);
		return;
	}
	if (l[0] == 'P' && l[1] == ' ') {
		int pct = atoi(l + 2);
		const char *t = l + 2;
		while (*t && *t != ' ') t++;
		while (*t == ' ') t++;
		char s[300];
		snprintf(s, sizeof(s), "%s", t);
		for (char *p = s; *p; p++) if (*p == '\n') *p = 0;
		bar(pct, 0);
		say(s);
	}
}
/* ocv1: the OCV<TAB>rc<TAB>version<TAB>text line in plain words; returns rc, or -1 when there is none */
static int ocvWords(char *w, size_t n) {
	const char *p = strstr(gPlan, "OCV\t");
	if (!p || n < 2) { if (n) w[0] = 0; return -1; }
	int rc = atoi(p + 4);
	const char *v = strchr(p + 4, '\t'), *t = v ? strchr(v + 1, '\t') : 0;
	char ver[24] = "", msg[240] = "";
	if (v && t) snprintf(ver, sizeof(ver), "%.*s", (int)(t - v - 1) < 23 ? (int)(t - v - 1) : 23, v + 1);
	if (t) { snprintf(msg, sizeof(msg), "%s", t + 1); char *e = strchr(msg, '\n'); if (e) *e = 0; }
	if (rc == 0) snprintf(w, n, "OpenCore's own check (ocvalidate %s) found no problems in the new config.", ver);
	else if (rc == 1) snprintf(w, n, "OpenCore's own check (ocvalidate %s) found a problem in the new config: %s", ver, msg);
	else snprintf(w, n, "OpenCore's own config check could not run here (%s), so it was skipped.", msg);
	return rc;
}
static void mainPressed(id self, SEL _c, id sender);
static int xaLine(const char *l);                 /* xapps1: xps_extraapps.inc */
static void xaTick(void);
static void xaFinished(int rc, const char *why);
static void resLine(const char *l) {
	if (gState == 9 && xaLine(l))                 /* xapps1: the @@ lines go to the sheet */
		return;
	size_t o = 0;
	while (gPlan[o]) o++;
	snprintf(gPlan + o, sizeof(gPlan) - o, "%s", l);
	textAdd(l);
}

static void skipLine(const char *l) { (void)l; }
static int gLogExtras;                           /* log2: the log is at lines of the extras step */
static void logLine(const char *l) {
	if (!strncmp(l, "==== ", 5)) {               /* a script's own start line */
		gLogExtras = strstr(l, " extras: ") != 0;   /* log2: those lines come through the result file */
		return;
	}
	if (gLogExtras)
		return;
	textAdd("  ");
	textAdd(l);
}
static void markLog(void) { gLogOff = 0; gLogExtras = 0; readNew(INSTALL_LOG, &gLogOff, skipLine); }
static int gOffer;
/* perm3 (perm7h port): the shared Permissions window; Install XPS EFI owns the loginwindow row (Restart Now) */
static int instDarwin(void) {
	char b[32] = ""; size_t n = sizeof(b);
	return sysctlbyname("kern.osrelease", b, &n, 0, 0) == 0 ? atoi(b) : 19;
}
#define PW_HOST PW_INST
#define PW_DARWIN() instDarwin()
#define PW_THIS(lower) ((lower) ? "this laptop" : "This Laptop")
#include "perm_win_xps.h"
static void restartNow(void) {
	id as = m1(m0(C("NSAppleScript"), "alloc"), "initWithSource:",
		ns("tell application \"loginwindow\" to \xC2\xAB" "event aevtrrst\xC2\xBB"));
	id err = 0;
	((id (*)(id, SEL, id *))objc_msgSend)(as, S("executeAndReturnError:"), &err);
	m0(as, "release");
	long en = err ? mGetLong(m1(err, "objectForKey:", ns("NSAppleScriptErrorNumber")), "longValue") : 0;
	if (en == -1743 || en == -1744) {             /* Automation refused: the window, at its Restart Now row */
		pw_prefSet("PermState_restart", 2);
		pw_open("Restart Now needs your OK first.");
	}
}
/* 2.7.2 (owner): its own small window
   over the installer, Restart Now / Later; the installer's main button opens it again */
static id gRestartWin;
static void restartPressed(id self, SEL _c, id sender) {
	long t = mGetLong(sender, "tag");
	m1(gRestartWin, "orderOut:", (id)0);   /* sheet1 */
	if (t == 1)
		restartNow();
}
static void offerRestart(void) {
	static int had;
	int uv = uvNeedsBios();                        /* uv1b: the one step only the laptop's start-up can do */
	CGFloat more = uv ? 50 : 0;
	if (gRestartWin && had != uv) {                /* made without (or with) that step */
		m0(gRestartWin, "close");
		m0(gRestartWin, "release");
		gRestartWin = 0;
	}
	had = uv;
	if (!gRestartWin) {
		gRestartWin = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSPanel"), "alloc"),
			S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, 420, 170 + more), 1, 2, 0);   /* titled */
		m1(gRestartWin, "setTitle:", ns("Restart"));
		mBool(gRestartWin, "setReleasedWhenClosed:", 0);
		mLong(gRestartWin, "setLevel:", 3);         /* floating, above the installer */
		id cv = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, 420, 170 + more));
		m1(gRestartWin, "setContentView:", cv);
		m0(cv, "release");
		id was = gView;
		gView = cv;
		id ipath = m1(m0(m0(C("NSBundle"), "mainBundle"), "resourcePath"), "stringByAppendingPathComponent:", ns("AppIcon.icns"));
		id img = m1(m0(C("NSImage"), "alloc"), "initWithContentsOfFile:", ipath);
		if (img) {
			id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(20, 18, 56, 56));
			m1(iv, "setImage:", img);
			m1(cv, "addSubview:", iv);
			m0(iv, "release");
			m0(img, "release");
		}
		label(R(92, 20, 310, 18), "Restart now?", 13.0, 1, 0);
		label(R(92, 44, 310, 60), "Everything is installed and checked. It is used from the next "
			"start. Save your work in other apps first.", 11.0, 0, uiSecondaryColor());
		if (uv)
			label(R(92, 92, 310, 60), uv == 2 ? "The undervolt needs one more restart after this one: Dell's BIOS allows it from then on. "
				"There is nothing to set by hand." :          /* uv2 */
				"One more step for the undervolt: Dell's BIOS blocks it. In the start-up picker press "
				"Space, choose XPS BIOS, press 2, then Y, and shut the laptop down fully.", 11.0, 0, uiTextColor());
		id later = button(R(420 - 20 - 130 - 12 - 96, 118 + more, 96, 32), "Later", "restartPressed:", -1);
		mLong(later, "setTag:", 0);
		m1(later, "setToolTip:", ns("Closes this window. The new files are used after the next restart."));
		id now = button(R(420 - 20 - 130, 118 + more, 130, 32), "Restart Now", "restartPressed:", -1);
		mLong(now, "setTag:", 1);
		m1(now, "setToolTip:", ns("Restarts the laptop now. Save your work in other apps first."));
		m1(now, "setKeyEquivalent:", ns("\r"));
		gView = was;
	}
	for (int i = 0; i < PW_N; i++)                 /* perm3: store the Restart Now switch for the pane's window */
		if (kPw[i].owner == PW_INST && pw_needed(i))
			(void)pw_read(i);
	uiFitTree(m0(gRestartWin, "contentView"));
	m0(gRestartWin, "center");
	m1(gRestartWin, "makeKeyAndOrderFront:", (id)0);
}
static void tick(id self, SEL _c, id timer) {
	xaTick();                                      /* xapps1 */
	if (gOffer) {
		gOffer = 0;
		offerRestart();
		return;
	}
	if (gState != 1 && gState != 3 && gState != 4 && gState != 7 && gState != 8 && gState != 9)
		return;
	readNew(gProg, &gProgOff, progLine);
	readNew(INSTALL_LOG, &gLogOff, logLine);
	readNew(gRes, &gResOff, resLine);
	if (gExit == -999)
		return;
	int rc = gExit;
	gExit = -999;
	if (gState == 9) {                             /* xapps1 */
		xaFinished(rc, 0);
		return;
	}
	if (gState == 1) {                             /* the plan is in */
		if (rc != 0) {
			gState = 6;
			bar(0, 0);
			say(rc == 2 ? "This laptop's EFI could not be found, so nothing was changed. Run Collect Logs and send the file to get help." :
				"The EFI could not be read. Nothing was changed. The log says why (Window > Show Log, Command-L).");
			setMain("Try Again", 1);
			return;
		}
		gState = 2;
		bar(100, 0);
		{ char ow[400]; int orc = ocvWords(ow, sizeof(ow));   /* ocv1: Check Config */
		  if (orc >= 0) { char s2[600]; snprintf(s2, sizeof(s2), "%s The changes are in the log window.", ow); say(s2); }
		  else say("The changes are in the log window. Install Now writes them (the current EFI is saved first)."); }
		logShow(1);                                /* 2.8.8: the changes are the answer: show them */
		setMain("Install Now", 1);
		setSecond("Back", 1);
		return;
	}
	if (gState == 8) {                             /* the one-button run is over */
		int failed = rc != 0 || strstr(gPlan, "FAILED") != 0;
		if (failed) {
			int i = stepNow();
			step(i >= 0 ? i : 1, 3);
			gState = 6;
			bar(0, 0);
			say(gPhase == 1 ? (rc == 2 ? "This laptop's EFI could not be found, so nothing was changed. Run Collect Logs and send the file to get help." :
				"Something went wrong, so the EFI was not changed. The log says why (Command-L).") :
				"The EFI is installed, but the menu bar app or pane did not install fully. The log says which (Command-L).");
			textAdd("\n(Full log: /tmp/xpssmc-install.log)\n");
			logShow(1);
			setMain("Try Again", 1);
			setSecond("Quit", 1);
			enableChoices(1);
			loadSaved();
			char ow[400];
			if (gPhase == 1 && ocvWords(ow, sizeof(ow)) == 1) {   /* ocv1: the 1530l contract's Deploy Anyway */
				char s2[600];
				snprintf(s2, sizeof(s2), "%s The EFI was not changed.", ow);
				say(gAdvanced ? s2 : "The new EFI did not pass its check. Nothing was changed.");   /* lay1i */
				id al = m0(m0(C("NSAlert"), "alloc"), "init");
				/* lay1i: Basic gets plain words and no way to install a config that failed its check */
				m1(al, "setMessageText:", ns(gAdvanced ? "OpenCore's own check found a problem in the new config.plist"
					: "The new EFI did not pass its check"));
				m1(al, "setInformativeText:", ns(gAdvanced ? ow : "Nothing was changed, and this laptop still starts as "
					"before. Try again. If it happens again, run Collect Logs and send the file to get help."));
				m1(al, "addButtonWithTitle:", ns(gAdvanced ? "Don't Install" : "OK"));
				if (gAdvanced) m1(al, "addButtonWithTitle:", ns("Deploy Anyway\xE2\x80\xA6"));
				long ar = mGetLong(al, "runModal");
				m0(al, "release");
				if (ar == 1001) {                   /* NSAlertSecondButtonReturn */
					gOcvForce = 1;
					mainPressed(0, 0, 0);
					gOcvForce = 0;
				}
			}
			return;
		}
		gExDone = gStepState[3] != 4;
		stepTo(4);
		gState = 5;
		if (gMusic) gMusicWas = mGetLong(gMusic, "state");   /* INST-1: what the EFI has now */
		bar(100, 0);
		say(gAdvanced ? "All done and checked. Restart the laptop to use it. (The EFI from before is saved in "
			"XPSSMC-EFI-backups.)" : "All done and checked. Restart the laptop to use it. The EFI from before is saved.");
		if (gExDone)
			textAdd("\n- Note: macOS may ask again for Input Monitoring (media key pictures) and Accessibility (the Search "
				"key) for the new XPSSMC Monitor - allow them in System Settings > Privacy & Security.\n");
		setMain("Restart\xE2\x80\xA6", 1);
		setSecond("Quit", 1);
		loadSaved();
		showRunning();
		gOffer = 1;
		return;
	}
	if (rc != 0 && gState != 4) {
		int was = gState;
		gState = 6;
		bar(0, 0);
		say(was == 7 && gRescue ? "The rescue USB was not made. It has to be an MS-DOS (FAT32) USB stick. The log says more (Command-L)." :
			was == 7 ? "Putting the saved EFI back did not finish. The log says why (Command-L)." :
			"Installing did not finish. Your saved EFI is in XPSSMC-EFI-backups in your home folder. The log says why (Command-L).");
		textAdd("\n(Full log: /tmp/xpssmc-install.log)\n");
		logShow(1);
		setMain(gRescue ? "Install Everything" : "Try Again", 1);
		setSecond("Quit", 1);
		if (gRescue) {
			gState = 0;
			enableChoices(1);
		}
		gRescue = 0;
		return;
	}
	if (gState == 3) {
		int app = mGetLong(gEx[0], "state") != 0, login = app && mGetLong(gEx[3], "state"),
			pane = mGetLong(gEx[1], "state") != 0, inst = mGetLong(gEx[2], "state") != 0;
		if (app || pane || inst || uvPick() >= 0) {    /* uv1b */
			textAdd("\nExtras (each copy checked file by file):\n");
			say("Installing the extras\xE2\x80\xA6");
			bar(0, 0);
			int r = startExtras(app, login, pane, inst);
			if (r == 0) {
				gState = 4;
				return;
			}
			textAdd(r == -128 ? "- Extras skipped (no password)\n" : "- Extras could not start as administrator\n");
		}
	} else if (gState == 4) {
		textAdd(rc == 0 ? "- Extras: all installed and verified\n" : "- Extras: something FAILED - see the lines above\n");
		gExDone = rc == 0;
	}
	if (gRescue) {                                 /* 2.7.7: the rescue USB is done - nothing to restart */
		gRescue = 0;
		gState = 0;
		bar(100, 0);
		say("Rescue USB ready. If the laptop ever does not start: press F12 at the Dell logo and pick the USB stick's UEFI entry. It holds this laptop's serial numbers, so don't share it.");
		setMain("Install Everything", 1);
		setSecond("Quit", 1);
		enableChoices(1);
		return;
	}
	gState = 5;
	if (gMusic) gMusicWas = gRestore[0] ? -1 : mGetLong(gMusic, "state");   /* INST-1; br: after Put Back what the EFI has is not known, so the box is sent as shown */
	gRestore[0] = 0;
	bar(100, 0);
	say(strstr(gPlan, "FAILED") ? "Finished, but something failed. Read the log (Command-L) before restarting." :
		gAdvanced ? "Done and verified. Restart the laptop to start with it. The EFI from before is saved in "
		"XPSSMC-EFI-backups." : "Done and checked. Restart the laptop to use it. The EFI from before is saved.");
	if (!strstr(gPlan, "FAILED") && gExDone)    /* 2.7.4: a new build has a new signature: macOS asks again */
		textAdd("- Note: a new XPSSMC Monitor build may need Input Monitoring (media key pictures) and Accessibility "
			"(the Search key) allowed again in System Settings > Privacy & Security.\n");
	setMain("Restart\xE2\x80\xA6", 1);
	setSecond("Quit", 1);
	loadSaved();
	showRunning();
	gOffer = 1;                                    /* the restart question, once the window has redrawn */
}

static void mainPressed(id self, SEL _c, id sender) {
	if (gRootBusy)                                 /* UI round 1: the password dialog is up */
		return;
	if (gState == 0 || gState == 6) {              /* 2.7.5: one press does everything */
		int app = mGetLong(gEx[0], "state") != 0, login = app && mGetLong(gEx[3], "state"),
			pane = mGetLong(gEx[1], "state") != 0, inst = mGetLong(gEx[2], "state") != 0;
		gPlan[0] = 0;
		textSet("");
		enableChoices(0);
		stepsReset();
		if (!app && !pane && !inst)
			step(3, 4);
		step(0, 1);
		setMain("Installing\xE2\x80\xA6", 0);
		setSecond("Quit", 0);
		bar(0, 1);
		say("Waiting for your password (macOS asks for it once)\xE2\x80\xA6");
		gPhase = 1;
		const char *mode = mGetLong(gRadio[1], "state") ? "debug" : "release";
		int r = startAll(mode, app, login, pane, inst);
		if (r != 0) {
			reset();
			say(r == -128 ? "Nothing was changed (no password). Press Install Everything to try again." :
				"Could not start as administrator. Nothing was changed.");
			return;
		}
		bar(0, 0);
		say("Installing. This takes about a minute. Keep this window open.");
		gState = 8;
		return;
	}
	if (gState == -1) {
		gPlan[0] = 0;
		textSet("");
		enableChoices(0);
		setMain("Working\xE2\x80\xA6", 0);
		setSecond("Quit", 0);
		bar(0, 1);
		say("Reading this laptop's EFI (macOS asks for your password)\xE2\x80\xA6");
		const char *mode = mGetLong(gRadio[1], "state") ? "debug" : "release";
		int r = startEfi(mode, 1, 0);
		if (r != 0) {
			reset();
			if (r != -128)
				say("Could not start the installer as administrator.");
			return;
		}
		gState = 1;
	} else if (gState == 2) {
		textAdd("\n");
		setMain("Installing\xE2\x80\xA6", 0);
		setSecond("Quit", 0);
		bar(0, 0);
		say("Installing\xE2\x80\xA6");
		const char *mode = mGetLong(gRadio[1], "state") ? "debug" : "release";
		int r = startEfi(mode, 0, 0);
		if (r != 0) {
			gState = 2;
			setMain("Install Now", 1);
			setSecond("Back", 1);
			say(r == -128 ? "Not installed (no password)." : "Could not start the installer as administrator.");
			return;
		}
		gState = 3;
	} else if (gState == 5) {
		offerRestart();
	}
}
static void secondPressed(id self, SEL _c, id sender) {
	if (gRootBusy)                                 /* UI round 1: the password dialog is up */
		return;
	if (gState == 2) {
		reset();
		textSet("");
		return;
	}
	m1(m0(C("NSApplication"), "sharedApplication"), "terminate:", (id)0);
}
static void radioPressed(id self, SEL _c, id sender) {
	long t = mGetLong(sender, "tag");
	mLong(gRadio[0], "setState:", t == 0);
	mLong(gRadio[1], "setState:", t == 1);
	dumpShow();
}
static void putBack(id self, SEL _c, id sender) {
	if (gRootBusy)                                 /* UI round 1: the password dialog is up */
		return;
	const char *nm = utf8(m0(gSaved, "titleOfSelectedItem"));
	if (strncmp(nm, "EFI-", 4))
		return;
	id al = m0(m0(C("NSAlert"), "alloc"), "init");
	char t[300];
	snprintf(t, sizeof(t), "Put back the EFI saved as %s?", nm);
	m1(al, "setMessageText:", ns(t));
	m1(al, "setInformativeText:", ns("The EFI on the laptop now is saved first, too, so this can be undone the same way."));
	m1(al, "addButtonWithTitle:", ns("Put Back"));
	m1(al, "addButtonWithTitle:", ns("Cancel"));
	long r = mGetLong(al, "runModal");
	m0(al, "release");
	if (r != 1000)                                 /* NSAlertFirstButtonReturn */
		return;
	const char *home = getenv("HOME"), *qt = strstr(nm, QUICKTAG);
	if (qt) snprintf(gRestore, sizeof(gRestore), QUICKBK "/%.*s", (int)(qt - nm), nm);
	else snprintf(gRestore, sizeof(gRestore), "%s/XPSSMC-EFI-backups/%s", home ? home : "/tmp", nm);
	textSet("");
	gPlan[0] = 0;
	enableChoices(0);
	setMain("Working\xE2\x80\xA6", 0);
	setSecond("Quit", 0);
	bar(0, 0);
	say("Putting the saved EFI back (macOS asks for your password)\xE2\x80\xA6");
	gRescueFrom[0] = 0;
	int rr = startEfi("restore", 0, gRestore);
	if (rr != 0) {
		reset();
		if (rr != -128)
			say("Could not start the installer as administrator.");
		return;
	}
	gState = 7;
}
/* rescue1: which EFI goes on the stick, a pop-up on the open panel; the caller releases the pop-up */
static id rescuePick(id op) {
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, 420, 44));
	id t = mRect(m0(C("NSTextField"), "alloc"), "initWithFrame:", R(12, 12, 90, 18));
	id pop = ((id (*)(id, SEL, NSRect, BOOL))objc_msgSend)(m0(C("NSPopUpButton"), "alloc"), S("initWithFrame:pullsDown:"),
		R(104, 9, 304, 26), 0);
	m1(t, "setStringValue:", ns("EFI to use:"));
	mBool(t, "setBezeled:", 0);
	mBool(t, "setDrawsBackground:", 0);
	mBool(t, "setEditable:", 0);
	mBool(t, "setSelectable:", 0);
	m1(t, "setFont:", font(13.0, 0));
	m1(pop, "addItemWithTitle:", ns("On This Laptop Now"));
	addSaved(pop);
	m1(pop, "setToolTip:", ns("Pick a saved EFI if the one on the laptop is damaged or doesn't start."));
	m1(v, "addSubview:", t);
	m1(v, "addSubview:", pop);
	m0(t, "release");
	m1(op, "setAccessoryView:", v);
	m0(v, "release");
	if (((signed char (*)(id, SEL, SEL))objc_msgSend)(op, S("respondsToSelector:"), S("setAccessoryViewDisclosed:")))
		mBool(op, "setAccessoryViewDisclosed:", 1);   /* 10.11+: shown, not behind Options */
	return pop;
}
/* 2.7.7: a rescue USB stick - this Mac's EFI as it is now, Thunderbolt tests off - before trying a test stage */
static void rescuePressed(id self, SEL _c, id sender) {
	if (gRootBusy)                                 /* UI round 1: the password dialog is up */
		return;
	if (gState != 0 && gState != 5 && gState != 6)
		return;
	id op = m0(C("NSOpenPanel"), "openPanel");
	mBool(op, "setCanChooseDirectories:", 1);
	mBool(op, "setCanChooseFiles:", 0);
	mBool(op, "setAllowsMultipleSelection:", 0);
	m1(op, "setMessage:", ns("Pick a USB stick formatted MS-DOS (FAT32), or a macOS installer stick. Its files stay, and so does the installer; an EFI folder on it is kept as EFI-old."));   /* rescue3 (xps-usbmaker-5b) */
	m1(op, "setPrompt:", ns("Use This Stick"));
	m1(op, "setDirectoryURL:", m1(C("NSURL"), "fileURLWithPath:", ns("/Volumes")));
	id pop = rescuePick(op);
	long ok = mGetLong(op, "runModal");
	const char *from = utf8(m0(pop, "titleOfSelectedItem"));
	snprintf(gRescueFrom, sizeof(gRescueFrom), "%s", strncmp(from, "EFI-", 4) ? "" : from);
	m0(pop, "release");
	if (ok != 1)
		return;
	id url = m0(op, "URL");
	const char *path = utf8(m0(url, "path"));
	int deep = 0; for (const char *q = path + 9; *q; q++) if (*q == '/') deep = 1;
	if (strncmp(path, "/Volumes/", 9) || deep) {
		say("Pick the USB stick itself, not a folder on it.");
		return;
	}
	static char vol[600];
	snprintf(vol, sizeof(vol), "%s", path);
	textSet("");
	gPlan[0] = 0;
	enableChoices(0);
	setMain("Working\xE2\x80\xA6", 0);
	setSecond("Quit", 0);
	bar(0, 0);
	say("Making the rescue USB (macOS asks for your password)\xE2\x80\xA6");
	gRescue = 1;
	int rr = startEfi("rescue", 0, vol);
	if (rr != 0) {
		gRescue = 0;
		reset();
		if (rr != -128)
			say("Could not start as administrator. Nothing was written.");
		return;
	}
	gState = 7;
}
static void appPressed(id self, SEL _c, id sender) {
	int on = mGetLong(gEx[0], "state") != 0;
	mBool(gEx[3], "setEnabled:", on);
	if (!on)
		mLong(gEx[3], "setState:", 0);
}
static void savedPicked(id self, SEL _c, id sender) { enableChoices(gState == 0 || gState == 5 || gState == 6); }
static BOOL yes(id self, SEL _c) { return 1; }
static BOOL termAfterClose(id self, SEL _c, id app) { return 1; }
static unsigned long shouldTerm(id self, SEL _c, id app) {
	if (gRootBusy)
		return 0;                                  /* NSTerminateCancel */
	if (gState != 1 && gState != 3 && gState != 4 && gState != 7 && gState != 8 && gState != 9)   /* rvw5: as in tick: no run is going */
		runClean();
	return 1;                                      /* NSTerminateNow */
}
static BOOL shouldClose(id self, SEL _c, id w) { return !gRootBusy; }

/* 2.8.8 (carried over from Install Acer EFI 2.9.8, owner
   ): the output of every run in its own window, Window > Show Log (Command-L), as the macOS
   Installer's Window > Installer Log. It opens by itself when the changes are listed and when something did not
   finish; the text is kept while the window is closed. */
#ifdef __arm64__
#define GET_RECT(dst, obj, sel) (*(dst) = ((NSRect (*)(id, SEL))objc_msgSend)((obj), S(sel)))
#else
extern void objc_msgSend_stret(void);
#define GET_RECT(dst, obj, sel) ((void (*)(NSRect *, id, SEL))objc_msgSend_stret)((dst), (obj), S(sel))
#endif
static void logPlace(void) {
	NSRect fr = {{0, 0}, {0, 0}}, vf = {{0, 0}, {0, 0}};
	GET_RECT(&fr, gWin, "frame");
	id scr = m0(gWin, "screen");
	if (!scr)
		scr = m0(C("NSScreen"), "mainScreen");
	if (scr)
		GET_RECT(&vf, scr, "visibleFrame");
	CGFloat lw = 600;
	CGFloat x = fr.origin.x + fr.size.width + 10, top = fr.origin.y + fr.size.height;
	if (vf.size.width > 0 && x + lw > vf.origin.x + vf.size.width) {   /* no room on the right: over the window, a bit down */
		x = fr.origin.x + 40;
		top -= 60;
	}
	((void (*)(id, SEL, NSPoint))objc_msgSend)(gLogWin, S("setFrameTopLeftPoint:"), (NSPoint){x, top});
}
static void logShow(int on) {
	static int placed;
	if (!gLogWin)
		return;
	if (on) {
		if (!placed) {
			logPlace();
			placed = 1;
		}
		m1(gLogWin, "orderFront:", (id)0);
		m1(gText, "scrollToEndOfDocument:", (id)0);
	} else
		m1(gLogWin, "orderOut:", (id)0);
	if (gLogItem)
		m1(gLogItem, "setTitle:", ns(on ? "Hide Log" : "Show Log"));
}
static void checkConfig(id self, SEL _c, id sender) {   /* ocv1: plan only, which runs ocvalidate on the new config */
	if (gRootBusy || (gState != 0 && gState != 6))
		return;
	gState = -1;
	mainPressed(0, 0, 0);
	if (gState == -1) gState = 0;
}
static void showUnavail(id self, SEL _c, id sender) { uiAvailMenuPicked(m0(gWin, "contentView"), sender); vmApply(0); }   /* ui7i, simple1 */
static void toggleLog(id self, SEL _c, id sender) {
	logShow(!((BOOL (*)(id, SEL))objc_msgSend)(gLogWin, S("isVisible")));
}
static void windowWillClose(id self, SEL _c, id note) {
	id w = m0(note, "object");
	if (w == gLogWin) {
		if (gLogItem)
			m1(gLogItem, "setTitle:", ns("Show Log"));
	} else if (w == gWin) {                        /* the main window closing ends the app, as before */
		if (gLogWin)
			m1(gLogWin, "orderOut:", (id)0);
		m1(m0(C("NSApplication"), "sharedApplication"), "terminate:", (id)0);
	}
}
static void logBuild(void) {
	gLogWin = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSWindow"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, 600, 420), 1 | 2 | 4 | 8, 2, 1);   /* + resizable */
	m1(gLogWin, "setTitle:", ns("Install XPS EFI Log"));
	uiThNoTabs(gLogWin);                           /* tahoe1: no View > Show Tab Bar */
	mBool(gLogWin, "setReleasedWhenClosed:", 0);
	m1(gLogWin, "setDelegate:", gTarget);
	((void (*)(id, SEL, NSSize))objc_msgSend)(gLogWin, S("setMinSize:"), (NSSize){360, 200});
	id sv = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", R(0, 0, 600, 420));
	mBool(sv, "setHasVerticalScroller:", 1);
	mLong(sv, "setBorderType:", 0);
	mLong(sv, "setAutoresizingMask:", 2 | 16);     /* width and height follow the window */
	gText = mRect(m0(C("NSTextView"), "alloc"), "initWithFrame:", R(0, 0, 600, 420));
	mBool(gText, "setEditable:", 0);
	mBool(gText, "setRichText:", 0);
	m1(gText, "setFont:", mFloat(C("NSFont"), "userFixedPitchFontOfSize:", 10.5));
	m1(gText, "setTextColor:", m0(C("NSColor"), "textColor"));
	m1(gText, "setBackgroundColor:", m0(C("NSColor"), "textBackgroundColor"));
	mBool(gText, "setDrawsBackground:", 1);
	m1(gText, "setTypingAttributes:", textAttrs());
	((void (*)(id, SEL, NSSize))objc_msgSend)(gText, S("setTextContainerInset:"), (NSSize){6, 6});
	mLong(gText, "setAutoresizingMask:", 2);
	mBool(gText, "setVerticallyResizable:", 1);
	mBool(gText, "setHorizontallyResizable:", 0);
	((void (*)(id, SEL, NSSize))objc_msgSend)(gText, S("setMaxSize:"), (NSSize){1e7, 1e7});
	mBool(m0(gText, "textContainer"), "setWidthTracksTextView:", 1);
	m1(sv, "setDocumentView:", gText);
	m0(gText, "release");
	m1(gLogWin, "setContentView:", sv);
	m0(sv, "release");
}

/* UI round 1: form rows. NSRightTextAlignment is 1 on Intel (2 on arm64). */
#if defined(__arm64__) || defined(__aarch64__)
#define UI_RIGHT 2L
#else
#define UI_RIGHT 1L
#endif
#define FORM_X 150                                 /* the controls' column; the labels end 8 pt before it */
static id formLabel(CGFloat y, const char *t) {
	id l = label(R(20, y, FORM_X - 8 - 20, 17), t, 11.0, 0, uiTextColor());
	mLong(l, "setAlignment:", UI_RIGHT);
	return l;
}
static id formPopup(CGFloat y) {                   /* small pop-up on the controls' column, filled by the caller */
	id p = ((id (*)(id, SEL, NSRect, BOOL))objc_msgSend)(m0(C("NSPopUpButton"), "alloc"), S("initWithFrame:pullsDown:"),
		R(FORM_X, y - 4, 200, 22), 0);
	mLong(m0(p, "cell"), "setControlSize:", 1);    /* NSSmallControlSize */
	m1(p, "setFont:", font(11.0, 0));
	m1(gView, "addSubview:", p);
	m0(p, "release");
	return p;
}
static void formFit(id p) {                        /* as wide as its longest item, never past the window's margin */
	m0(p, "sizeToFit");
	NSRect r = ui_rect(p, "frame");
	if (r.size.width < 120)
		r.size.width = 120;
	if (r.origin.x + r.size.width > W - 20)
		r.size.width = W - 20 - r.origin.x;
	ui_setFrame(p, r);
}
static void uvShow(void) {                         /* uv1b: what is set up now, in the "keep" item */
	char t[80];
	int mv = uvNow();
	if (!gUv) return;
	if (mv > 0) snprintf(t, sizeof(t), "Undervolt: Keep As It Is (Now %d mV)", mv);
	else snprintf(t, sizeof(t), "Undervolt: Keep As It Is (Now Off)");
	id it = ((id (*)(id, SEL, long))objc_msgSend)(gUv, S("itemAtIndex:"), 0L);
	if (it) m1(it, "setTitle:", ns(t));
	formFit(gUv);
	NSRect a = ui_rect(gHib, "frame"), b = ui_rect(gUv, "frame");
	b.origin.x = a.origin.x + a.size.width + 12;
	ui_setFrame(gUv, b);
}
/* check boxes / radio buttons of one row, each as wide as its text, gap apart from FORM_X; wraps to a new line 22
   lower when the next one would pass the margin. Returns the y of the last line. */
static CGFloat formFlow(CGFloat y, id *c, int n, CGFloat gap) {
	CGFloat x = FORM_X;
	for (int i = 0; i < n; i++) {
		mLong(m0(c[i], "cell"), "setControlSize:", 1);
		m1(c[i], "setFont:", font(11.0, 0));
		m0(c[i], "sizeToFit");
		NSRect r = ui_rect(c[i], "frame");
		if (x > FORM_X && x + r.size.width > W - 20) {
			x = FORM_X;
			y += 22;
		}
		r.origin.x = x;
		r.origin.y = y - 1;
		ui_setFrame(c[i], r);
		x += r.size.width + gap;
	}
	return y;
}

#include "xps_wifiextras.inc"                   /* wx1: Wi-Fi Extra Options sheet */
#include "xps_addons.inc"                       /* addons1: Add-ons sheet */
static void xappsPressed(id self, SEL _c, id sender);
#include "xps_extraapps.inc"                    /* xapps1: Extra Apps & Tools sheet */

static void build(void) {
	Class f = objc_allocateClassPair((Class)C("NSView"), "XPSInstFlip", 0);
	if (f) {
		class_addMethod(f, S("isFlipped"), (IMP)yes, "c@:");
		objc_registerClassPair(f);
	}
	Class c = objc_allocateClassPair((Class)C("NSObject"), "XPSInstTarget", 0);
	static const struct { const char *sel; IMP imp; } m[] = {
		{"mainPressed:", (IMP)mainPressed}, {"secondPressed:", (IMP)secondPressed}, {"radioPressed:", (IMP)radioPressed},
		{"putBack:", (IMP)putBack}, {"rescuePressed:", (IMP)rescuePressed}, {"savedPicked:", (IMP)savedPicked}, {"appPressed:", (IMP)appPressed}, {"restartPressed:", (IMP)restartPressed}, {"tick:", (IMP)tick}, {"noop:", (IMP)savedPicked},
		{"toggleLog:", (IMP)toggleLog}, {"showUnavail:", (IMP)showUnavail}, {"checkConfig:", (IMP)checkConfig}, {"windowWillClose:", (IMP)windowWillClose},
		{"wxOpen:", (IMP)wxOpen}, {"wxChanged:", (IMP)wxChanged}, {"wxDone:", (IMP)wxDone},   /* wx1 */
		{"wcChanged:", (IMP)wcChanged},                                                      /* sheet3 */
		{"advPressed:", (IMP)advPressed},   /* simple1 */
		{"xappsPressed:", (IMP)xappsPressed}, {"xaPicked:", (IMP)xaPicked}, {"xaButton:", (IMP)xaButton},   /* xapps1 */
		{"applicationDidBecomeActive:", (IMP)xaActive},                                     /* xapps1: the pane's button */
	};
	for (size_t i = 0; i < sizeof(m) / sizeof(m[0]); i++)
		class_addMethod(c, S(m[i].sel), m[i].imp, "v@:@");
	class_addMethod(c, S("applicationShouldTerminateAfterLastWindowClosed:"), (IMP)termAfterClose, "c@:@");
	class_addMethod(c, S("applicationShouldTerminate:"), (IMP)shouldTerm, "Q@:@");   /* verify pass */
	class_addMethod(c, S("windowShouldClose:"), (IMP)shouldClose, "c@:@");
	objc_registerClassPair(c);
	gTarget = m0(m0(C("XPSInstTarget"), "alloc"), "init");

	gWin = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSWindow"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, W, H), 1 | 2 | 4, 2, 0);   /* titled, closable, miniaturizable */
	m1(gWin, "setTitle:", ns("Install XPS EFI"));
	uiThNoTabs(gWin);                              /* tahoe1 */
	m1(gWin, "setDelegate:", gTarget);             /* 2.8.8: windowWillClose: (the log window has its own) */
	gView = mRect(m0(C("XPSInstFlip"), "alloc"), "initWithFrame:", R(0, 0, W, H));
	m1(gWin, "setContentView:", gView);
	m0(gView, "release");

	id icon = m0(m0(C("NSBundle"), "mainBundle"), "resourcePath");
	id ipath = m1(icon, "stringByAppendingPathComponent:", ns("AppIcon.icns"));
	id img = m1(m0(C("NSImage"), "alloc"), "initWithContentsOfFile:", ipath);
	if (img) {
		id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(20, 16, 72, 72));
		m1(iv, "setImage:", img);
		m1(gView, "addSubview:", iv);
		m0(iv, "release");
		m0(img, "release");
	}
	label(R(108, 20, W - 128, 18), "Install XPS EFI", 13.0, 1, 0);
	label(R(108, 42, W - 128, 18), "Installs everything this Dell XPS 15 needs for macOS. What is there now is saved "
		"first.", 11.0, 0, uiSecondaryColor());

	gRunning = label(R(108, 66, W - 128, 46), "", 11.0, 0, uiSecondaryColor());   /* bt: three lines in Advanced */

	/* the five steps, ticked off as they happen */
	label(R(20, 132, 250, 18), "Install Everything does this:", 13.0, 1, 0);
	{
		id rb = button(R(W - 20 - 150, 126, 150, 26), "Make Rescue USB\xE2\x80\xA6", "rescuePressed:", -1);
		m1(rb, "setToolTip:", ns("Makes a USB stick that starts this laptop if it ever won\xE2\x80\x99t start (F12 at the Dell logo)."));
		gAdvBtn = button(R(W - 20 - 150 - 8 - 110, 126, 110, 26), "Advanced", "advPressed:", -1);   /* simple1; bt: beside the other one, same size */
		m1(gAdvBtn, "setToolTip:", ns("Show or hide the test and driver choices."));
		id xb = button(R(W - 20 - 150 - 8 - 110 - 8 - 160, 126, 160, 26), "Extra Apps & Tools\xE2\x80\xA6", "xappsPressed:", -1);   /* xapps1 */
		m1(xb, "setToolTip:", ns("Pick apps, browsers and tools to install."));
	}
	static const char *steps[NSTEP] = {
		"Check this laptop's startup EFI",
		"Save a copy of the EFI that is there now",
		"Install the new EFI and check every file",
		"Install the XPSSMC menu bar app and settings pane, and start the app",
		"Restart the laptop when you like",
	};
	for (int i = 0; i < NSTEP; i++) {
		gStepMark[i] = label(R(36, 160 + i * 24, 22, 20), "", 13.0, 1, 0);
		gStepText[i] = label(R(62, 160 + i * 24, W - 82, 20), steps[i], 13.0, 0, grey(0.45));
	}

	gStatus = label(R(20, 284, W - 40, 34), "", 13.0, 0, uiTextColor());
	gBar = mRect(m0(C("NSProgressIndicator"), "alloc"), "initWithFrame:", R(20, 318, W - 40, 20));
	mLong(gBar, "setStyle:", 0);                   /* bar */
	mBool(gBar, "setIndeterminate:", 0);
	mDouble(gBar, "setMinValue:", 0.0);
	mDouble(gBar, "setMaxValue:", 100.0);
	m1(gView, "addSubview:", gBar);
	m0(gBar, "release");

	logBuild();                                    /* 2.8.8: the details are in the log window (Window > Show Log) */

	/* UI round 1: the options as a form - title-case labels with colons, right-aligned in one column (FORM_X - 8),
	   the controls left-aligned at FORM_X; pop-ups as wide as their longest item, check boxes and radio buttons as
	   wide as their text; a row of check boxes wraps rather than run off the window */
	CGFloat y = 350;
	label(R(20, y, 80, 16), "Options", 11.0, 1, uiTextColor());
	label(R(80, y, W - 100, 16), "The recommended settings are already picked.", 11.0, 0, uiSecondaryColor());
	y += 24;
	/* 2.8.8 (owner, 26 Nov 2026):
	   the iGPU's device properties. Recommended is the owner-tested one (gfx8b: render control on + smoother + render
	   standby on, owner 17 Dec); each test adds one change
	   for one restart, and Recommended takes it out again. */
	formLabel(y, "Graphics:");
	gGfx = formPopup(y);
	{
		static const char *gt[] = {
			"Recommended",
			"Test: Render Control Off",   /* gfx8 */
			"Test: Render Standby Off",   /* gfx7c */
			"Keep As It Is"};   /* gfx5: allon, noytile, nodpcd, noagdc, lvds settled and removed */
		for (size_t i = 0; i < NGFX; i++)
			m1(gGfx, "addItemWithTitle:", ns(gt[i]));
	}
	m1(gGfx, "setToolTip:", ns("Recommended is right for everyday use. The two tests are only for tracking down screen flicker: try one per restart, then go back to Recommended."));
	formFit(gGfx);
	{   /* lp1 (legacypatch contract v2 s8.1): shown only with Show Unavailable Options, greyed, with the reason */
		gLpRow = button(R(FORM_X, y - 1, 200, 20), "Root patches (graphics acceleration)", "noop:", 3);
		mLong(m0(gLpRow, "cell"), "setControlSize:", 1);
		m1(gLpRow, "setFont:", font(11.0, 0));
		m0(gLpRow, "sizeToFit");
		NSRect a = ui_rect(gGfx, "frame"), b = ui_rect(gLpRow, "frame");
		b.origin.x = a.origin.x + a.size.width + 12;
		b.origin.y = y - 1;
		if (b.origin.x + b.size.width > W - 20)
			b.size.width = W - 20 - b.origin.x;
		ui_setFrame(gLpRow, b);
		mBool(gLpRow, "setEnabled:", 0);
		uiAvailTrack(gLpRow, (id)0, "This laptop's hardware works without root patches");
		uiAvailUsable(gLpRow, 0);
	}
	y += 26;
	formLabel(y, "Startup:");
	gRadio[0] = button(R(FORM_X, y - 1, 80, 20), "Normal", "radioPressed:", 4);
	gRadio[1] = button(R(FORM_X + 90, y - 1, 200, 20), "Troubleshooting", "radioPressed:", 4);   /* text1: the title lost more width than the new box takes */
	mLong(gRadio[0], "setTag:", 0);
	mLong(gRadio[1], "setTag:", 1);
	mLong(gRadio[0], "setState:", 1);
	m1(gRadio[0], "setToolTip:", ns("Start quietly and fast, for everyday use."));
	m1(gRadio[1], "setToolTip:", ns("Write detailed logs and list Hardware Dump in the start-up picker, to find a problem. Starts stay fast."));
	/* autodump1 (owner, 25 Dec 2026): only with Troubleshooting, off by default, one dump */
	gDump = button(R(FORM_X + 300, y - 1, 200, 20), "Hardware dump at next start (once)", "noop:", 3);
	m1(gDump, "setToolTip:", ns("Read every chip of this laptop once, by itself, at the next start. That start takes several minutes longer and the "
		"screen can stay dark. Off: Hardware Dump is only in the start-up picker."));
	/* text1 (31 Dec 2026): the start-up text made a start take 151 s instead of 15 on the 4K panel, and the logs
	   are the same without it: only with Troubleshooting, off by default */
	gBootText = button(R(FORM_X + 510, y - 1, 100, 20), "Startup text", "noop:", 3);
	m1(gBootText, "setToolTip:", ns("Show the system's text on the screen while starting, to see where a start stops. Every start "
		"then takes minutes on this screen. Off: the same lines are still in the logs."));
	{
		id row[4] = {gRadio[0], gRadio[1], gDump, gBootText};
		y = formFlow(y, row, 4, 20) + 24;
	}
	dumpShow();
	/* 2.7.6: Thunderbolt test stages (owner) */
	formLabel(y, "Thunderbolt:");
	gTb = formPopup(y);
	m1(gTb, "addItemWithTitle:", ns("On (Recommended)"));      /* defs1: what was test stage 4 */
	m1(gTb, "addItemWithTitle:", ns("Off (USB-C Still Works)"));
	m1(gTb, "setToolTip:", ns("On runs the USB-C port's Thunderbolt controller with macOS's own Thunderbolt driver. Off leaves USB, "
		"charging and screens on that port working. If the laptop doesn't start with On, unplug what is in the USB-C port and "
		"start again. A rescue USB always starts with it off."));
	formFit(gTb);
	{                                              /* casync3: beside it, the window keeps its size */
		char cp[1200];
		snprintf(cp, sizeof(cp), "%s/kexts/casync/CASyncXPS.kext", gPayload);
		gCasAll = access(cp, 0) == 0;              /* not in every build */
		gCas = formPopup(y);
		m1(gCas, "addItemWithTitle:", ns("Animations: Keep As It Is"));
		if (gCasAll) {
			m1(gCas, "addItemWithTitle:", ns("Animations: Live Contents (New)"));
			m1(gCas, "addItemWithTitle:", ns("Animations: Original CASyncFix"));
		}
		m1(gCas, "addItemWithTitle:", ns("Animations: Off"));
		m1(gCas, "setToolTip:", ns("Smoother window animations on macOS 26 Tahoe. Both have started and run on this laptop. Live Contents is the newer one: it keeps "
			"windows updating while they move, and turns itself off after a start that crashes. If the screen stays black, hold the "
			"power button within 3 minutes of logging in until the laptop turns off; the next start then leaves it off. If that "
			"doesn't help, start from a rescue USB, then pick Off here. The original pauses a window's contents until it stops moving, and has no automatic off."));
		formFit(gCas);
		NSRect a = ui_rect(gTb, "frame"), b = ui_rect(gCas, "frame");
		b.origin.x = a.origin.x + a.size.width + 12;
		if (b.origin.x + b.size.width > W - 20)
			b.size.width = W - 20 - b.origin.x;
		ui_setFrame(gCas, b);
	}
	y += 26;
	/* touchopt1: which driver runs the USB touchscreen; starts on Keep, the label says which one runs now */
	{
		io_object_t tv = IOServiceGetMatchingService(0, IOServiceMatching("VoodooI2CTouchscreenHIDEventDriver"));
		int voodoo = tv != 0;
		if (tv) IOObjectRelease(tv);
		formLabel(y, "Touchscreen:");
		gTouch = formPopup(y);
		m1(gTouch, "addItemWithTitle:", ns(voodoo ? "Keep As It Is (Now With Gestures)" : "Keep As It Is"));
		m1(gTouch, "addItemWithTitle:", ns("With Gestures (Recommended)"));
		m1(gTouch, "addItemWithTitle:", ns("Basic Touch (Tap and Drag Only)"));
		m1(gTouch, "setToolTip:", ns("With Gestures: tap, drag, and scroll, zoom and swipe with two or more fingers on the screen (VoodooI2C "
			"driver). Basic Touch: one finger taps and drags, no gestures (macOS's own driver). Pick it if the laptop restarts just "
			"after waking. Keep changes nothing. The trackpad works the same with all of them."));
		formFit(gTouch);
		y += 26;
	}
	/* wifi6k: Wi-Fi card (pre-set from the one in this laptop) and driver, one row */
	{
		formLabel(y, "Wi-Fi:");
		gWcard = formPopup(y);
		wcLoad();                                  /* cards1: every card that fits; each item says what works */
		for (long i = 0; i < NWCARD; i++) {
			m1(gWcard, "addItemWithTitle:", ns(kWcardT[i]));
			id it = ((id (*)(id, SEL, long))objc_msgSend)(gWcard, S("itemAtIndex:"), i);
			char tip[600];
			long d = 0;
			if (i == 0) {
				for (long k = 1; k < NWCARD; k++)
					if (gWcDet[0] && !strcmp(gWcDet, kWcard[k])) d = k;
				if (d) snprintf(tip, sizeof(tip), "Found in this laptop: %s. %s", kWcardT[d], gWcTip[d]);
				else snprintf(tip, sizeof(tip), "No card this installer knows was found. The Wi-Fi setup stays as it is.");
			} else
				snprintf(tip, sizeof(tip), "%s", gWcTip[i]);
			if (it && tip[0]) m1(it, "setToolTip:", ns(tip));
		}
		m1(gWcard, "setToolTip:", ns("Every card that fits this laptop's Wi-Fi slot. Point at a card to see what works in "
			"macOS. Card in This Laptop uses the one found when installing."));
		formFit(gWcard);
		gWmode = formPopup(y);
		m1(gWmode, "addItemWithTitle:", ns("Driver: Keep As It Is"));
		m1(gWmode, "addItemWithTitle:", ns("Driver: Standard (No AirDrop)"));
		m1(gWmode, "addItemWithTitle:", ns("Driver: AirDrop and Hotspot (AX Cards)"));
		m1(gWmode, "addItemWithTitle:", ns("Driver: Experimental (WPA3, Test)"));
		m1(gWmode, "addItemWithTitle:", ns("Driver: Broadcom (SimpleBCM, AirDrop)"));      /* brcm1 */
		m1(gWmode, "addItemWithTitle:", ns("Driver: Broadcom Alternative (macOS 26, Test)"));
		m1(gWmode, "setToolTip:", ns("Intel cards: AirDrop and Hotspot adds AirDrop, Handoff, Instant Hotspot and WPA3, and is the default on AX cards. "
			"Keep moves a newly fitted AX card to it. "
			"Standard is plain Wi-Fi. Before a macOS update, choose Standard and "
			"restart. Broadcom cards (BCM94360NG, DW1560, DW1820A, DW1830): SimpleBCM gives "
			"Wi-Fi, AirDrop and Handoff on macOS 14-26 without root patches; the alternative (WiFiTahoeBridge) is for macOS 26 "
			"only. A Broadcom card always gets a Broadcom driver and an Intel card an Intel one, whatever is picked here."));
		formFit(gWmode);
		NSRect a = ui_rect(gWcard, "frame"), b = ui_rect(gWmode, "frame");
		b.origin.x = a.origin.x + a.size.width + 8;
		if (b.origin.x + b.size.width > W - 20)
			b.size.width = W - 20 - b.origin.x;
		ui_setFrame(gWmode, b);
		m1(gWcard, "setTarget:", gTarget);         /* sheet3: the driver list follows the card */
		mSel(gWcard, "setAction:", S("wcChanged:"));
		wmodeSync();
		wxAddButton();                             /* wx1 */
		y += 26;
	}
	/* 2.8.1: power - the CPU's energy preference (CPUFriendDataProvider's EPP) and macOS's sleep settings */
	formLabel(y, "Processor:");
	gCpu = formPopup(y);
	m1(gCpu, "addItemWithTitle:", ns("Keep As It Is"));
	m1(gCpu, "addItemWithTitle:", ns("Maximum Performance"));
	m1(gCpu, "addItemWithTitle:", ns("Balanced"));
	m1(gCpu, "addItemWithTitle:", ns("Battery Saver"));
	m1(gCpu, "setToolTip:", ns("How quickly the processor speeds up. Maximum Performance is the fastest; Battery Saver "
		"makes the battery last longest."));   /* UI round 2: plain words */
	formFit(gCpu);
	aoAddButton();                                 /* addons1 */
	y += 26;
	formLabel(y, "Power:");                        /* uv1b: was "Sleep:" */
	gHib = button(R(FORM_X, y - 1, 200, 20), "Hibernation", "noop:", 3);   /* hib13: on by default */
	mLong(gHib, "setState:", hibDef());
	m1(gHib, "setToolTip:", ns("On battery the laptop powers off after 3 hours asleep (1 hour under 50 %, 2 minutes under 20 %) and comes back "
		"with everything open when you press the power button. On the adapter it only sleeps. If a "
		"hibernation fails, it only sleeps from then on. Starts with the next restart."));   /* hib15b */
	{                                              /* uv1b: beside it, the window keeps its size */
		static const char *t[] = {"Undervolt: Keep As It Is", "Undervolt: Off", "Undervolt: 50 mV", "Undervolt: 80 mV",
			"Undervolt: 100 mV (Recommended)"};
		char up[1200];
		CGFloat uy = y;
		y = formFlow(y, &gHib, 1, 16) + 24;
		snprintf(up, sizeof(up), "%s/extras/undervolt/xps-undervolt", gPayload);
		gUvAll = access(up, 0) == 0;
		gUv = formPopup(uy);
		for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++)
			m1(gUv, "addItemWithTitle:", ns(t[i]));
		m1(gUv, "setToolTip:", ns("Gives the processor a little less voltage, so it runs cooler and holds its speed longer. Low Power Mode "
			"then also limits it to 20 watts (25 for short bursts). After a freeze it lowers the voltage less the next time. "
			"Dell's BIOS blocks the voltage part at every start; a small start-up driver opens it again, so it works from the second "
			"restart on. 100 mV runs on this laptop without errors; more millivolts can freeze it."));
		uvShow();
		mLong(gUv, "selectItemAtIndex:", uvDef());
	}
	/* bt1: BlueToolFixup's Fast-Connect A2DP patch (-btlfxa2dpcheck), for AirPods that connect but stay silent */
	formLabel(y, "Sound:");                        /* bass1: one row with the speaker bass box, the window keeps its size */
	gBt = button(R(FORM_X, y - 1, 200, 20), "AirPods sound fix (macOS 14 and later)", "noop:", 3);
	m1(gBt, "setToolTip:", ns("For AirPods and Beats that connect but play no sound, on macOS 14 and later. On by default."));
	m0(gBt, "retain");                             /* apdbg1 (owner 25 Dec): it only keeps the */
	m0(gBt, "removeFromSuperview");                /* choice; the switch is in the Wi-Fi extra options, under "Show test and unavailable options" */
	/* bass1: AppleALC layout 99 = layout 16 with the speaker EQ's 100-220 Hz cuts eased (combo jack thread spkbass1) */
	gBass = button(R(FORM_X, y - 1, 200, 20), "Fuller bass on the built-in speakers", "noop:", 3);
	m1(gBass, "setToolTip:", ns("More low end from the laptop's own speakers. Headphones and the headset jack work the same "
		"either way. On by default. Takes effect after a restart."));
	{
		gMusic = button(R(FORM_X, y - 1, 200, 20), "Apple Music fix", "noop:", 3);    /* music1 */
		gMusicWas = musicNow();
		mLong(gMusic, "setState:", gMusicWas);
		m1(gMusic, "setToolTip:", ns("Apple Music plays without sound on this laptop. This makes only the Music app use macOS's software method "
			"(macOS 26). Videos in Music use more battery. For Netflix and Disney+, use Chrome or Firefox: Safari needs a protected video path this "
			"laptop doesn't have. To go back, untick it and install again."));
		id row[2] = {gBass, gMusic};
		y = formFlow(y, row, 2, 16) + 24;
	}
	/* sdopt1: SD cards in the start-up picker (ScanPolicy bit 23). The RTS525A reader is not SDHCI, so only Dell's
	   firmware can read a card, with "Enable Secure Digital (SD) Card Boot" on in Dell setup */
	formLabel(y, "Also Start:");
	gSd = button(R(FORM_X, y - 1, 200, 20), "SD cards", "noop:", 3);
	mLong(gSd, "setState:", 1);
	m1(gSd, "setToolTip:", ns("Shows a bootable SD card in the start-up picker. Also turn on \"Enable Secure Digital (SD) "
		"Card Boot\" in Dell setup (F2): this laptop's card reader can only be read by Dell's own firmware."));
	{                                              /* osv1: beside the SD card box, the window keeps its size */
		static const char *t[] = {"Older macOS: Keep As It Is", "Older macOS: None", "Older macOS: 14 Sonoma", "Older macOS: 13 Ventura",
			"Older macOS: 12 Monterey", "Older macOS: 11 Big Sur", "Older macOS: 10.15 Catalina", "Older macOS: 10.14 Mojave",
			"Older macOS: 10.13 High Sierra"};
		CGFloat oy = y;
		y = formFlow(y, &gSd, 1, 16) + 24;
		gOld = formPopup(oy);
		for (long i = 0; i < NOLD; i++)
			m1(gOld, "addItemWithTitle:", ns(t[i]));
		m1(gOld, "setToolTip:", ns("Adds the drivers one older macOS needs, so it can be installed next to Sequoia and Tahoe, which stay as "
			"they are. A new pick replaces the one before. Uses about 17 MB of the EFI partition (34 MB for Sonoma). Not tested on this laptop yet. Sierra isn't offered: "
			"it can't use this laptop's NVMe SSD."));
		formFit(gOld);
		NSRect a = ui_rect(gSd, "frame"), b = ui_rect(gOld, "frame");
		b.origin.x = a.origin.x + a.size.width + 12;
		if (b.origin.x + b.size.width > W - 20)
			b.size.width = W - 20 - b.origin.x;
		ui_setFrame(gOld, b);
	}
	gAlsoY = y;                                    /* simple1 */
	formLabel(y, "Also Install:");
	gEx[0] = button(R(FORM_X, y - 1, 100, 20), "Menu bar app", "appPressed:", 3);
	gEx[3] = button(R(FORM_X, y - 1, 100, 20), "Open at login", "noop:", 3);
	gEx[1] = button(R(FORM_X, y - 1, 100, 20), "Settings pane", "noop:", 3);
	gEx[2] = button(R(FORM_X, y - 1, 100, 20), "This installer in Applications", "noop:", 3);
	for (int i = 0; i < 4; i++)
		mLong(gEx[i], "setState:", 1);
	m1(gEx[0], "setToolTip:", ns("Temperatures, fans, keyboard light, the Wi-Fi, project and search keys."));
	m1(gEx[1], "setToolTip:", ns(ui_ctlDarwin() >= 22 ? "Adds the XPSSMC settings to System Settings."
		: "Adds the XPSSMC settings to System Preferences."));   /* UI round 2; lay1i: the name this macOS uses */
	m1(gEx[3], "setToolTip:", ns("Starts the menu bar app each time you log in."));
	m1(gEx[2], "setToolTip:", ns("Keeps a copy of this installer in Applications for next time."));
	{
		id row[4] = {gEx[0], gEx[3], gEx[1], gEx[2]};
		y = formFlow(y, row, 4, 16) + 24;
	}
	/* 2.8.3 (owner) */
	gParY = y;                                     /* simple1 */
	formLabel(y, "Parallels:");
	gPar = button(R(FORM_X, y - 1, 200, 20), parInstalled() ? "Set up Parallels Desktop (USB, camera and Bluetooth sharing)"
		: "Parallels Desktop is not installed", "noop:", 3);
	mLong(gPar, "setState:", parInstalled() ? 1 : 0);
	mBool(gPar, "setEnabled:", parInstalled());
	m1(gPar, "setToolTip:", ns("Lets Windows in Parallels Desktop use USB devices, the camera and Bluetooth."));   /* UI round 2 */
	formFlow(y, &gPar, 1, 16);

	/* bottom row: saved EFIs left, Quit / Install right, 12 pt gaps */
	gSaved = ((id (*)(id, SEL, NSRect, BOOL))objc_msgSend)(m0(C("NSPopUpButton"), "alloc"), S("initWithFrame:pullsDown:"),
		R(18, H - 45, 166, 26), 0);
	m1(gSaved, "setTarget:", gTarget);
	mSel(gSaved, "setAction:", S("savedPicked:"));
	m1(gView, "addSubview:", gSaved);
	m0(gSaved, "release");
	gPutBack = button(R(188, H - 48, 100, 32), "Put Back", "putBack:", -1);
	m1(gPutBack, "setToolTip:", ns("Puts the picked saved EFI back on this laptop. The one there now is saved first."));
	m1(gSaved, "setToolTip:", ns("Saved copies of this laptop\xE2\x80\x99s EFI. Pick one, then press Put Back."));
	gMain = button(R(W - 20 - 170, H - 48, 170, 32), "Install Everything", "mainPressed:", -1);
	gSecond = button(R(W - 20 - 170 - 12 - 90, H - 48, 90, 32), "Quit", "secondPressed:", -1);
	m1(gMain, "setKeyEquivalent:", ns("\r"));
	/* simple1 (owner): a normal default push button, no uiCtlBigButton */
	{   /* a hairline above the bottom row */
		id ln = mRect(m0(C("NSBox"), "alloc"), "initWithFrame:", R(20, H - 58, W - 40, 1));
		mLong(ln, "setBoxType:", 2);               /* NSBoxSeparator */
		m1(gView, "addSubview:", ln);
		m0(ln, "release");
	}
	{   /* 2.7.6: the Thunderbolt stage this Mac runs now is the default (boot-args, the Apple driver loaded) */
		long st = 0;
		io_object_t opt = IORegistryEntryFromPath(0, "IODeviceTree:/options");
		CFStringRef bk = CFStringCreateWithCString(0, "boot-args", kCFStringEncodingUTF8);
		CFTypeRef ba = (opt && bk) ? IORegistryEntryCreateCFProperty(opt, bk, 0, 0) : 0;
		char b[1024] = "";
		if (ba && CFGetTypeID(ba) == CFDataGetTypeID()) {
			CFIndex n = CFDataGetLength((CFDataRef)ba);
			if (n > (CFIndex)sizeof(b) - 1) n = sizeof(b) - 1;
			memcpy(b, CFDataGetBytePtr((CFDataRef)ba), (size_t)n);
			b[n] = 0;
		} else if (ba && CFGetTypeID(ba) == CFStringGetTypeID()) {
			CFStringGetCString((CFStringRef)ba, b, sizeof(b), kCFStringEncodingUTF8);
		}
		if (optRec())                              /* optrec1: what the laptop's own EFI has, not the rescue USB's */
			snprintf(b, sizeof(b), "%s", gOr[1]);
		if (strstr(b, "-xpssmc-tbtest"))
			st = 1;
		if (gBt)                                   /* bt1: the box starts on what this boot runs */
			mLong(gBt, "setState:", strstr(b, "-btlfxa2dpcheck") ? 1 : 0);
		if (gBass) {                               /* bass1: on when this boot runs layout 99. bass2: only AppleALC writes alc-layout-id; with
		                                              IOAudioHDA the box always opened empty, so layout-id counts where it is missing */
			CFStringRef lp = CFStringCreateWithCString(0, "layout-id", kCFStringEncodingUTF8);
			CFStringRef lk = CFStringCreateWithCString(0, "alc-layout-id", kCFStringEncodingUTF8);
			io_object_t it = 0, e;
			int lay = 0;                           /* AppleALC puts alc-layout-id on HDEF, an IOPCIDevice */
			if (lk && IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOPCIDevice"), &it) == 0 && it) {
				while (!lay && (e = IOIteratorNext(it)) != 0) {
					CFTypeRef lv = IORegistryEntryCreateCFProperty(e, lk, 0, 0);
					if (!lv && lp) lv = IORegistryEntryCreateCFProperty(e, lp, 0, 0);
					if (lv && CFGetTypeID(lv) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)lv) >= 1)
						lay = CFDataGetBytePtr((CFDataRef)lv)[0];
					else if (lv && CFGetTypeID(lv) == CFNumberGetTypeID())
						CFNumberGetValue((CFNumberRef)lv, kCFNumberSInt32Type, &lay);
					if (lv) CFRelease(lv);
					IOObjectRelease(e);
				}
				IOObjectRelease(it);
			}
			if (optRec()) lay = atoi(gOr[3]);
			if (lk) CFRelease(lk);
			if (lp) CFRelease(lp);
			mLong(gBass, "setState:", lay == 99 || bassNew() ? 1 : 0);   /* bass2: a default since 31 Dec 2026, put on once */
		}
		int nat = 0;
		{   /* XPSSMC 1.3.4: tb-tables "TBDBG TBHP" (1.4.0: "TBNAT" = stage 4) */
			io_object_t xs = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
			CFStringRef tk = CFStringCreateWithCString(0, "tb-tables", kCFStringEncodingUTF8);
			CFTypeRef tv = (xs && tk) ? IORegistryEntryCreateCFProperty(xs, tk, 0, 0) : 0;
			char tt[100] = "";
			if (tv && CFGetTypeID(tv) == CFStringGetTypeID())
				CFStringGetCString((CFStringRef)tv, tt, sizeof(tt), kCFStringEncodingUTF8);
			if (st && strstr(tt, "TBHP"))
				st = 2;
			nat = st && strstr(tt, "TBNAT") != 0;
			if (tv) CFRelease(tv);
			if (tk) CFRelease(tk);
			/* 2.8.1: what the CPU runs now (XPSSMC 1.4.2 cpu-epp) in the "keep" item */
			CFStringRef ek = CFStringCreateWithCString(0, "cpu-epp", kCFStringEncodingUTF8);
			CFTypeRef ev = (xs && ek) ? IORegistryEntryCreateCFProperty(xs, ek, 0, 0) : 0;
			int epp = -1;
			if (ev && CFGetTypeID(ev) == CFNumberGetTypeID())
				CFNumberGetValue((CFNumberRef)ev, kCFNumberSInt32Type, &epp);
			if (epp >= 0 && gCpu) {
				char t[80];
				int e = epp & 0xFF;
				snprintf(t, sizeof(t), "Keep As It Is (Now %s)", e == 0x00 ? "Maximum Performance" : e == 0x80 ? "Balanced" :
					e == 0xC0 ? "Battery Saver" : "Custom");
				id it = ((id (*)(id, SEL, long))objc_msgSend)(gCpu, S("itemAtIndex:"), 0L);
				if (it) m1(it, "setTitle:", ns(t));
				formFit(gCpu);                         /* bt: the longer item was cut */
				aoPlace();                             /* addons1: the button stays beside it */
			}
			if (ev) CFRelease(ev);
			if (ek) CFRelease(ek);
			if (xs) IOObjectRelease(xs);
		}
		CFDictionaryRef all = KextManagerCopyLoadedKextInfo(0, 0);
		char nv[40];
		kextVer(all, "com.apple.driver.AppleThunderboltNHI", nv, sizeof(nv));
		if (all) CFRelease(all);
		if (st && strcmp(nv, "not loaded") && strcmp(nv, "?") && nv[0])
			st = 3;
		if (nat)
			st = 4;
		{
			const char *ts = optRec() ? strstr(gOr[0], "Thunderbolt stage ") : 0;
			if (ts && ts[18] >= '0' && ts[18] <= '4') st = ts[18] - '0';
			if (ts && gStick) st = 0;              /* rvw8: Thunderbolt may be why the laptop was started from a stick */
		}
		mLong(gTb, "selectItemAtIndex:", st ? 0 : 1);   /* defs1: On, Off */
		mLong(gGfx, "selectItemAtIndex:", gfxNow());   /* 2.8.8: the graphics set this boot runs */
		if (ba) CFRelease(ba);
		if (bk) CFRelease(bk);
		if (opt) IOObjectRelease(opt);
	}
	showRunning();
	loadSaved();
	reset();

	uiCtlCompact(gView);                           /* ctl7f: 26 keeps the window fit */
	uiFitTree(gView);                              /* UI round 1: every button as wide as its text */
	vmCapture();                                   /* simple1: Simple unless Advanced was left on */
	gAdvanced = pw_prefInt("InstallerAdvanced", 0) != 0;
	newDefs();                                     /* defs1 */
	if (!gAdvanced) vmDefaults();
	vmApply(0);
	m0(gWin, "center");
	m1(gWin, "makeKeyAndOrderFront:", (id)0);
	id t = ((id (*)(id, SEL, double, id, SEL, id, BOOL))objc_msgSend)(C("NSTimer"),
		S("scheduledTimerWithTimeInterval:target:selector:userInfo:repeats:"), 0.2, gTarget, S("tick:"), (id)0, 1);
	(void)t;
}

/* the app's menu: Quit, Copy / Select All for the log, and (2.8.8) Window with Show Log */
static id menuItem(id menu, const char *title, const char *action, const char *key) {
	id it = m0(C("NSMenuItem"), "alloc");
	it = ((id (*)(id, SEL, id, SEL, id))objc_msgSend)(it, S("initWithTitle:action:keyEquivalent:"), ns(title), S(action), ns(key));
	m1(menu, "addItem:", it);
	m0(it, "release");
	return it;
}
static void mainMenu(id app) {
	id bar0 = m1(m0(C("NSMenu"), "alloc"), "initWithTitle:", ns(""));
	id appItem = menuItem(bar0, "", "noop:", "");
	id am = m1(m0(C("NSMenu"), "alloc"), "initWithTitle:", ns("Install XPS EFI"));
	menuItem(am, "Hide Install XPS EFI", "hide:", "h");
	m1(am, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
	menuItem(am, "Quit Install XPS EFI", "terminate:", "q");
	m1(appItem, "setSubmenu:", am);
	m0(am, "release");
	id editItem = menuItem(bar0, "Edit", "noop:", "");
	id em = m1(m0(C("NSMenu"), "alloc"), "initWithTitle:", ns("Edit"));
	menuItem(em, "Copy", "copy:", "c");
	menuItem(em, "Select All", "selectAll:", "a");
	m1(editItem, "setSubmenu:", em);
	m0(em, "release");
	id winItem = menuItem(bar0, "Window", "noop:", "");
	id wm = m1(m0(C("NSMenu"), "alloc"), "initWithTitle:", ns("Window"));
	menuItem(wm, "Minimize", "performMiniaturize:", "m");
	m1(wm, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
	gLogItem = menuItem(wm, "Show Log", "toggleLog:", "l");
	m1(gLogItem, "setTarget:", gTarget);
	id su = menuItem(wm, "Show Unavailable Options", "showUnavail:", "");   /* ui7i */
	m1(su, "setTarget:", gTarget);
	mLong(su, "setState:", uiAvailShowAll());
	id cc = menuItem(wm, "Check Config", "checkConfig:", "k");   /* ocv1: ocvalidate without installing */
	m1(cc, "setTarget:", gTarget);
	gCcItem = cc;                                  /* lay1i: Advanced only (a hidden item's key does nothing) */
	mBool(cc, "setHidden:", !gAdvanced);
	m1(cc, "setToolTip:", ns("Lists what an install would change and checks the new config, without installing."));
	m1(gLogItem, "setToolTip:", ns("Shows or hides the window with the details of the last run."));
	m1(su, "setToolTip:", ns("Also shows the controls that can\xE2\x80\x99t be used now, dimmed."));
	m1(wm, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
	menuItem(wm, "Bring All to Front", "arrangeInFront:", "");
	m1(winItem, "setSubmenu:", wm);
	m1(app, "setWindowsMenu:", wm);
	m0(wm, "release");
	m1(app, "setMainMenu:", bar0);
	m0(bar0, "release");
}

int main(int argc, char **argv) {
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	id app = m0(C("NSApplication"), "sharedApplication");
	mLong(app, "setActivationPolicy:", 0);         /* regular app: Dock icon, menu bar */
	snprintf(gPayload, sizeof(gPayload), "%s/payload", utf8(m0(m0(C("NSBundle"), "mainBundle"), "resourcePath")));
	build();
	m1(app, "setDelegate:", gTarget);
	mainMenu(app);
	mBool(app, "activateIgnoringOtherApps:", 1);
	m0(pool, "drain");
	m0(app, "run");
	return 0;
}
