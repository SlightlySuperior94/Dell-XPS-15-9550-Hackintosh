/* mon_touch.inc - tch1 (17 Dec 2026): Touch Assist for the 4K panel's USB touchscreen (ELAN 04f3:21d4, any HID
 * digitizer TouchScreen 0x0D/0x04), included by mon_app.c after mon_cj.inc.
 *
 * Goal: make touch on macOS 26 feel like the rumoured touch MacBook Pro ("Golden Gate") and like iPadOS, without
 * touching the owner's VoodooI2C / VoodooI2CHID / VoodooInput kexts (rule: never rebuilt). Those kexts turn the
 * touchscreen into pointer events: finger down = pointer moves (no button), tap = click sent ~50 ms after the lift,
 * drag = button pressed 50 ms after the finger leaves the "fat finger" zone (so at the CURRENT finger position, not
 * where the finger landed), hold 0.5 s = right click at the landing point, two fingers = scroll / gestures.
 *
 * What this adds, all from user space and only while a finger is on the glass (no timers, no polling when idle):
 *  1. Touch targets (Apple HIG / iPadOS 44 pt rule): at touch-down a background AX hit test looks around the finger
 *     (rings at 11 and 22 pt). If the finger landed on nothing clickable but a button, check box, pop-up, tab,
 *     menu bar item, link etc. is within 22 pt, the click is moved onto it ("magnetism"). A direct hit, text, web
 *     content, table rows and a window's close button are never moved.
 *  2. Drag fix: the drag's mouse-down is moved back to where the finger LANDED (as AppKit's own touch emulation does,
 *     Apple TN3216: mouseMoved to the drag start, mouseDown, mouseDragged...). Title-bar window drags, slider knobs,
 *     text selection and file drags now start on what the finger touched.
 *  3. Feedback (tch1c, owner 17 Dec): nothing under the finger by default; the pane's
 *     Touchscreen switch TouchTrail turns on a tiny near-invisible dot with a short fading trail and the target highlight; the target it will hit
 *     is highlighted (iPadOS highlight effect) and, for menu bar items and small controls, its name is shown
 *     enlarged above the finger (the rumoured "menu bar items grow under the finger").
 *  4. The pointer hides while touching and comes back on the first trackpad / mouse movement (iPadOS behaviour).
 * Preferences (org.xpssmc.monitor; pane thread adds the switches): TouchAssist (master, 1), TouchSnap (1),
 * TouchQuickTaps (1; tch6: quick taps on neighbouring controls each go to their own),
 * TouchHighlight (1; tch5: 0 none, 1 a faint shade that fades with the finger, 2 the blue one),
 * TouchDragFix (1), TouchTrail (0), TouchLabel (1), TouchHideCursor (1), TouchSnapRadius (22, 8-40 pt).
 * Needs Input Monitoring (already asked for the media keys) and Accessibility (event tap that edits clicks, and the hit
 * tests). It is asked for once, at the first touch, and a later grant is noticed at the next touch. Without it nothing
 * is moved and the pointer is never hidden, because only the tap can bring the pointer back (tch1b).
 * Sleep / wake (xps-input-rules): the HID listener is closed at Will Sleep / Screens Sleep and reopened only from
 * drvTimer, 10 s after the wake; it never seizes, writes to, resets or re-probes the device.
 * tch1b, tch1c (22 Dec 2026): fixes for the reviews REVIEW-tch1-1222 (T1-T10) and REVIEW-tch1b-ps2-1222 (N1-N4).
 */
typedef void *IOHIDManagerRef, *IOHIDValueRef, *IOHIDElementRef;
typedef void (*IOHIDValueCallback)(void *context, int result, void *sender, IOHIDValueRef value);
extern IOHIDManagerRef IOHIDManagerCreate(CFAllocatorRef allocator, uint32_t options);
extern void IOHIDManagerSetDeviceMatching(IOHIDManagerRef m, CFDictionaryRef matching);
extern void IOHIDManagerRegisterInputValueCallback(IOHIDManagerRef m, IOHIDValueCallback cb, void *context);
extern void IOHIDManagerScheduleWithRunLoop(IOHIDManagerRef m, CFRunLoopRef rl, CFStringRef mode);
extern void IOHIDManagerUnscheduleFromRunLoop(IOHIDManagerRef m, CFRunLoopRef rl, CFStringRef mode);
extern int IOHIDManagerOpen(IOHIDManagerRef m, uint32_t options);
extern int IOHIDManagerClose(IOHIDManagerRef m, uint32_t options);
extern IOHIDElementRef IOHIDValueGetElement(IOHIDValueRef v);
extern CFIndex IOHIDValueGetIntegerValue(IOHIDValueRef v);
extern uint32_t IOHIDElementGetUsagePage(IOHIDElementRef e);
extern uint32_t IOHIDElementGetUsage(IOHIDElementRef e);
extern IOHIDElementRef IOHIDElementGetParent(IOHIDElementRef e);
extern CFIndex IOHIDElementGetLogicalMin(IOHIDElementRef e);
extern CFIndex IOHIDElementGetLogicalMax(IOHIDElementRef e);
typedef struct { double x, y; } TchPoint;
typedef struct { TchPoint origin; struct { double width, height; } size; } TchRect;
extern TchPoint CGEventGetLocation(CGEventRef e);
extern void CGEventSetLocation(CGEventRef e, TchPoint p);
extern unsigned char CGEventTapIsEnabled(CFMachPortRef tap);
extern void CFMachPortInvalidate(CFMachPortRef port);
extern int getpid(void);
extern int CGGetActiveDisplayList(uint32_t max, uint32_t *displays, uint32_t *count);
extern int CGDisplayIsBuiltin(uint32_t display);
extern TchRect CGDisplayBounds(uint32_t display);
extern uint32_t CGMainDisplayID(void);
extern int CGDisplayHideCursor(uint32_t display);
extern int CGDisplayShowCursor(uint32_t display);
typedef struct dispatch_queue_s *dispatch_queue_t;
extern struct dispatch_queue_s _dispatch_main_q;
extern dispatch_queue_t dispatch_queue_create(const char *label, void *attr);
extern void dispatch_async_f(dispatch_queue_t q, void *context, void (*work)(void *));
extern void *malloc(size_t), free(void *);

#define TCH_SLOTS 10
#define TCH_LIFT_WINDOW 0.45                       /* s after the lift that the kext's click / hover events arrive */
static IOHIDManagerRef gTchMgr;
static CFMachPortRef gTchTap;
static CFRunLoopTimerRef gTchTimer;
static dispatch_queue_t gTchQ;
static int gTchOn, gTchAsleep, gTchFrameQueued;
static struct { void *parent; int tip; double x, y; int w, h; } gTchSlot[TCH_SLOTS];   /* w, h: contact size (tlg1) */
static struct {
	int down, fingers, multi, moved, gen, hidden, dragFixed, tapSnapped, rmSnapped;
	double start[2], cur[2], liftAt, downAt, movedAt, rest;   /* tch6: when it left the zone; the time since the touch before */
	TchRect disp;                                  /* built-in panel, global top-left points */
	int snap, drag, ring, label, hide, hi;         /* hi: tch5; preferences, read at each touch-down */
	double radius;
	TchPoint last;                                 /* tch6: where the driver ended the touch before, as it came */
	TchPoint tapAt, rmAt;                          /* where a snapped press went: its release goes to the same point */
	int log, tapDone;                              /* tlg1: record this touch; its press was moved onto a control */
} gT;
static struct { int gen, ok, move, own; double sx, sy; TchRect f; char label[64]; int showLabel;
	int seen, kind, priv, near; const char *role; TchRect nf; double at;   /* tlg1: for the touch log only */
} gTres;
static struct { int on, up; } gTwo;               /* tch6: quick taps on neighbours */
/* tch8: is the tap still being given events? due = a touch ended and is not judged yet; miss = taps in a row without a press;
   out = until then the tap stays away. The rest counts what came to the tap since the touch-down, for touch.log:
   moves, presses, those of them away from the finger, and how often macOS found the tap too slow. */
static struct { int due, miss, went, moves, press, far, slow; double out; } gTchG;
static id gTchWin, gTchRing, gTchHi, gTchBub, gTchTxt, gTchTrail[6];
static int gTchTrailAt;
#define TCH_DOT 9.0                                /* tch1b: a tiny, nearly invisible dot (owner: no big ring) */

/* ---- Accessibility (HIServices, in ApplicationServices; resolved at run time) ---- */
typedef void *AXRef;
static AXRef (*pAXSys)(void);
static int (*pAXAt)(AXRef, float, float, AXRef *);
static int (*pAXCopy)(AXRef, CFStringRef, CFTypeRef *);
static unsigned char (*pAXVal)(CFTypeRef, int, void *);
static int (*pAXTimeout)(AXRef, float);
static int (*pAXPid)(AXRef, int *);
static AXRef gAXSys;
static CFStringRef kRole, kSubrole, kPos, kSize, kParent, kTitle, kDesc;
static int tchAXLoad(void) {
	if (pAXAt)
		return 1;
	if (!(pAXSys = (AXRef (*)(void))dlsym((void *)-2, "AXUIElementCreateSystemWide"))) return 0;
	if (!(pAXCopy = (int (*)(AXRef, CFStringRef, CFTypeRef *))dlsym((void *)-2, "AXUIElementCopyAttributeValue"))) return 0;
	if (!(pAXVal = (unsigned char (*)(CFTypeRef, int, void *))dlsym((void *)-2, "AXValueGetValue"))) return 0;
	if (!(pAXTimeout = (int (*)(AXRef, float))dlsym((void *)-2, "AXUIElementSetMessagingTimeout"))) return 0;
	pAXPid = (int (*)(AXRef, int *))dlsym((void *)-2, "AXUIElementGetPid");   /* sym-ok: NULL-tested in tchHit */
	gAXSys = pAXSys();
	if (!gAXSys) return 0;
	pAXTimeout(gAXSys, 0.08f);                     /* a hung app costs at most 80 ms per question, off the main thread */
#define TCH_CFS(v, s) v = CFStringCreateWithCString(0, s, kCFStringEncodingUTF8)
	TCH_CFS(kRole, "AXRole"); TCH_CFS(kSubrole, "AXSubrole"); TCH_CFS(kPos, "AXPosition"); TCH_CFS(kSize, "AXSize");
	TCH_CFS(kParent, "AXParent"); TCH_CFS(kTitle, "AXTitle"); TCH_CFS(kDesc, "AXDescription");
	if (!(pAXAt = (int (*)(AXRef, float, float, AXRef *))dlsym((void *)-2, "AXUIElementCopyElementAtPosition"))) return 0;
	return 1;
}
static int tchStr(AXRef e, CFStringRef k, char *buf, int n) {
	CFTypeRef v = 0;
	buf[0] = 0;
	if (pAXCopy(e, k, &v) != 0 || !v)
		return 0;
	int ok = CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)v, buf, n, kCFStringEncodingUTF8);
	CFRelease(v);
	return ok;
}
static int tchFrame(AXRef e, TchRect *r) {
	CFTypeRef p = 0, s = 0;
	int ok = pAXCopy(e, kPos, &p) == 0 && p && pAXCopy(e, kSize, &s) == 0 && s
		&& pAXVal(p, 1 /* kAXValueCGPointType */, &r->origin) && pAXVal(s, 2 /* kAXValueCGSizeType */, &r->size);
	if (p) CFRelease(p);
	if (s) CFRelease(s);
	return ok && r->size.width > 0 && r->size.height > 0;
}
/* 1 = something a finger means to press; 2 = content where a touch must land exactly (never moved); 0 = background */
static const char *gTchRole = "-";                 /* tlg1: the list entry the last tchHit ended on (touch queue only) */
static int gTchPid;                                /* tlg1: and its app, only to leave keyboards out */
static int tchKind(const char *role, const char *sub) {
	static const char *act[] = {"AXButton", "AXCheckBox", "AXRadioButton", "AXPopUpButton", "AXMenuButton",
		"AXMenuBarItem", "AXMenuItem", "AXDisclosureTriangle", "AXLink", "AXComboBox", "AXIncrementor",
		"AXColorWell", "AXDockItem", "AXSegment", 0};
	static const char *content[] = {"AXTextField", "AXTextArea", "AXWebArea", "AXStaticText", "AXTable", "AXOutline",
		"AXRow", "AXCell", "AXList", "AXBrowser", "AXSlider", "AXScrollBar", "AXValueIndicator", "AXSplitter",
		"AXImage", "AXSearchField", "AXSecureTextField", 0};
	for (int i = 0; act[i]; i++)
		if (!strcmp(role, act[i])) {
			gTchRole = act[i];
			return 1;
		}
	for (int i = 0; content[i]; i++)
		if (!strcmp(role, content[i])) {
			gTchRole = content[i];
			return 2;
		}
	gTchRole = "-";
	(void)sub;
	return 0;
}
/* what the finger would hit at (x, y): the nearest pressable element within 3 parents */
static int tchHit(double x, double y, TchRect *f, char *label, int n, int *menuBar, int *closeBtn) {
	AXRef e = 0;
	char role[48], sub[48];
	*menuBar = *closeBtn = 0;
	gTchRole = "-";
	gTchPid = 0;
	if (pAXAt(gAXSys, (float)x, (float)y, &e) != 0 || !e)
		return -1;
	int pid = 0;
	if (pAXPid && pAXPid(e, &pid) == 0 && pid == getpid()) {   /* our own menus and windows: left alone */
		CFRelease(e);
		return -2;
	}
	gTchPid = pid;
	int kind = 0;
	for (int up = 0; up < 4 && e; up++) {
		tchStr(e, kRole, role, sizeof role);
		tchStr(e, kSubrole, sub, sizeof sub);
		kind = tchKind(role, sub);
		if (kind)
			break;
		CFTypeRef p = 0;
		if (pAXCopy(e, kParent, &p) != 0)
			p = 0;
		CFRelease(e);
		e = (AXRef)p;
	}
	if (kind == 1 && e) {
		*menuBar = !strcmp(role, "AXMenuBarItem");
		*closeBtn = !strcmp(sub, "AXCloseButton") || !strcmp(sub, "AXMinimizeButton") || !strcmp(sub, "AXFullScreenButton")
			|| !strcmp(sub, "AXZoomButton");           /* tch2: any window button */
		if (!tchFrame(e, f))
			kind = 0;
		else if (!tchStr(e, kTitle, label, n) || !label[0])
			tchStr(e, kDesc, label, n);
	}
	if (e)
		CFRelease(e);
	return kind;
}
static double tchDist(double x, double y, TchRect r) {
	double dx = x < r.origin.x ? r.origin.x - x : x > r.origin.x + r.size.width ? x - r.origin.x - r.size.width : 0;
	double dy = y < r.origin.y ? r.origin.y - y : y > r.origin.y + r.size.height ? y - r.origin.y - r.size.height : 0;
	return __builtin_sqrt(dx * dx + dy * dy);
}
typedef struct { int gen; double x, y, radius; int snap, log; } TchJob;
/* tlg1: an on-screen keyboard, the login window or a password panel: such touches are never recorded. The name is only
   compared here, on the touch queue; it is not kept. Unknown = treated as private. */
static int tchPrivate(int pid) {
	static int last, was;
	static int (*pName)(int, void *, uint32_t);
	static const char *no[] = {"eyboard", "Assistive", "nputMethod", "nputmethod", "TextInput", "CharacterPalette", "PressAndHold",
		"loginwindow", "SecurityAgent", "coreautha", "LocalAuthentication", 0};
	if (pid <= 0)
		return 1;
	if (pid == last)
		return was;
	if (!pName)
		pName = (int (*)(int, void *, uint32_t))dlsym((void *)-2, "proc_name");   /* sym-ok: NULL-tested below */
	char nm[128] = "";
	was = !pName || pName(pid, nm, sizeof nm - 1) <= 0;
	for (int i = 0; no[i] && !was; i++)
		was = strstr(nm, no[i]) != 0;
	last = pid;
	return was;
}
/* tch5: menus light up by themselves (as do the window buttons, which grow) */
static int tchOwn(void) { return !strcmp(gTchRole, "AXMenuItem") || !strcmp(gTchRole, "AXMenuBarItem"); }
static void tchShowResult(void *ctx);
static int t27App(int pid, const char *app, int n);
static void tchResolve(void *ctx) {                /* background queue: AX can take a while */
	TchJob *j = (TchJob *)ctx;
	TchJob *r = (TchJob *)malloc(sizeof(TchJob) + sizeof gTres);
	if (!r) { free(j); return; }
	*r = *j;
	__typeof__(gTres) *o = (void *)(r + 1);
	memset(o, 0, sizeof *o);
	o->gen = j->gen;
	TchRect f;
	char lab[64];
	double t0 = CFAbsoluteTimeGetCurrent();
	int mb, cb, kind = tchHit(j->x, j->y, &f, lab, sizeof lab, &mb, &cb);
	int big = kind == 1 && f.size.height >= 44 && (j->snap & 2) && t27App(gTchPid, "NotificationCenter", 19);   /* tch20: on a notification: is one of its buttons beside the finger? */
	if (j->log) {                                  /* tlg1: what was under the finger (kind and size, never its name) */
		o->seen = 1; o->kind = kind; o->role = gTchRole;
		o->priv = kind >= 0 && tchPrivate(gTchPid);
		if (kind == 1) { o->near = 1; o->nf = f; }
	}
	if (kind == 1) {                               /* a direct hit: never moved, only highlighted */
		o->ok = 1; o->f = f; o->sx = j->x; o->sy = j->y;
		memcpy(o->label, lab, sizeof lab);
		o->showLabel = mb || f.size.height < 26;
		o->own = cb || tchOwn();                   /* tch5 */
	}
	if (big || (j->snap && (kind == 0 || (kind == -1 && CFAbsoluteTimeGetCurrent() - t0 < 0.03)))) {   /* tch19: also where the app names nothing (1 touch in 10), unless it is slow */
		/* background: look for something pressable within the radius */
		static const double c8[8] = {1, .7071, 0, -.7071, -1, -.7071, 0, .7071}, s8[8] = {0, .7071, 1, .7071, 0, -.7071, -1, -.7071};
		double best = j->radius + 0.5;
		for (int ring = 1; ring <= 2; ring++)
			for (int a = 0; a < 8; a++) {
				double px = j->x + c8[a] * j->radius * ring / 2.0, py = j->y + s8[a] * j->radius * ring / 2.0;
				TchRect g;
				char l2[64];
				int mb2, cb2;
				if (tchHit(px, py, &g, l2, sizeof l2, &mb2, &cb2) != 1 || cb2 || (big && g.size.height >= 44))   /* never pulled onto a close button */
					continue;
				double d = tchDist(j->x, j->y, g);
				if (d < best) {
					best = d; o->ok = o->move = 1; o->f = g;
					memcpy(o->label, l2, sizeof l2);
					o->showLabel = mb2 || g.size.height < 26;
					o->role = gTchRole;            /* tlg1 */
					o->own = tchOwn();
					if (j->log && tchPrivate(gTchPid)) o->priv = 1;
				}
			}
		if (o->move) {                             /* small controls: their centre; big ones: the nearest point inside */
			TchRect g = o->f;
			if (g.size.width <= 44 && g.size.height <= 44) {
				o->sx = g.origin.x + g.size.width / 2; o->sy = g.origin.y + g.size.height / 2;
			} else {
				double lo = g.origin.x + 4, hi = g.origin.x + g.size.width - 4;
				o->sx = j->x < lo ? lo : j->x > hi ? hi : j->x;
				lo = g.origin.y + 4; hi = g.origin.y + g.size.height - 4;
				o->sy = j->y < lo ? lo : j->y > hi ? hi : j->y;
			}
		}
	}
	free(j);
	if (o->seen) {                                 /* tlg1: the control beside the finger, and when the answer came */
		if (o->move) { o->near = 1; o->nf = o->f; }
		o->at = CFAbsoluteTimeGetCurrent();
	}
	dispatch_async_f(&_dispatch_main_q, r, tchShowResult);
}

/* ---- overlay: one transparent, click-through window over the panel, layers only ---- */
typedef struct { double a, b, c, d, tx, ty; } TchAffine;
static id tchColor(double w, double a) { return ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSColor"), S("colorWithWhite:alpha:"), w, a); }
static void *tchCG(id color) { return (void *)m0(color, "CGColor"); }
static void tchSetCG(id layer, const char *sel, id color) { ((void (*)(id, SEL, void *))objc_msgSend)(layer, S(sel), tchCG(color)); }
static void tchFrameL(id layer, double x, double y, double w, double h) {   /* global top-left -> window (bottom-left) */
	NSRect r = R(x - gT.disp.origin.x, gT.disp.size.height - (y - gT.disp.origin.y) - h, w, h);
	((void (*)(id, SEL, NSRect))objc_msgSend)(layer, S("setFrame:"), r);
}
static void tchAnim(double secs) {
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	if (ws && ((BOOL (*)(id, SEL))objc_msgSend)(ws, S("accessibilityDisplayShouldReduceMotion")))
		secs = 0;
	m0(C("CATransaction"), "begin");
	mDouble(C("CATransaction"), "setAnimationDuration:", secs);
	mBool(C("CATransaction"), "setDisableActions:", secs <= 0);
}
static void tchCommit(void) { m0(C("CATransaction"), "commit"); }
static id tchLayer(id parent) {
	id l = m0(C("CALayer"), "layer");
	if (l && parent)
		m1(parent, "addSublayer:", l);
	return l;
}
static int tchWinMake(void) {
	NSRect wr = R(gT.disp.origin.x, CGDisplayBounds(CGMainDisplayID()).size.height - gT.disp.origin.y - gT.disp.size.height,
		gT.disp.size.width, gT.disp.size.height);
	if (gTchWin) {
		((void (*)(id, SEL, NSRect, BOOL))objc_msgSend)(gTchWin, S("setFrame:display:"), wr, 0);
		return 1;
	}
	gTchWin = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSWindow"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), wr, 0, 2, 0);
	if (!gTchWin)
		return 0;
	mBool(gTchWin, "setReleasedWhenClosed:", 0);
	mBool(gTchWin, "setOpaque:", 0);
	m1(gTchWin, "setBackgroundColor:", m0(C("NSColor"), "clearColor"));
	mBool(gTchWin, "setHasShadow:", 0);
	mBool(gTchWin, "setIgnoresMouseEvents:", 1);
	mLong(gTchWin, "setLevel:", 1001);              /* above menus and the OSD */
	mLong(gTchWin, "setCollectionBehavior:", 1 | 16 | 64 | 256);   /* all Spaces, stationary, no cycling, full screen aux */
	id v = m0(gTchWin, "contentView");
	mBool(v, "setWantsLayer:", 1);
	id root = m0(v, "layer");
	gTchHi = tchLayer(root);
	gTchRing = tchLayer(root);
	gTchBub = tchLayer(root);
	gTchTxt = m0(C("CATextLayer"), "layer");
	if (!root || !gTchHi || !gTchRing || !gTchBub || !gTchTxt)
		return 0;
	m1(gTchBub, "addSublayer:", gTchTxt);
	mDouble(gTchRing, "setCornerRadius:", TCH_DOT / 2);
	mDouble(gTchRing, "setBorderWidth:", 0.5);
	tchSetCG(gTchRing, "setBackgroundColor:", tchColor(1, 0.16));
	tchSetCG(gTchRing, "setBorderColor:", tchColor(0, 0.10));
	for (int i = 0; i < 6; i++) {                  /* the trail: a few fading copies of the dot (iPadOS-like) */
		gTchTrail[i] = tchLayer(root);
		if (!gTchTrail[i])
			return 0;
		mDouble(gTchTrail[i], "setCornerRadius:", TCH_DOT / 2 - 1);
		tchSetCG(gTchTrail[i], "setBackgroundColor:", tchColor(1, 0.10));
		mBool(gTchTrail[i], "setHidden:", 1);
	}
	mDouble(gTchBub, "setCornerRadius:", 12);
	tchSetCG(gTchBub, "setBackgroundColor:", tchColor(0.12, 0.86));
	((void (*)(id, SEL, float))objc_msgSend)(gTchBub, S("setShadowOpacity:"), 0.3f);   /* float, as setOpacity: */
	mDouble(gTchTxt, "setFontSize:", 20);
	m1(gTchTxt, "setFont:", ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSFont"), S("systemFontOfSize:weight:"), 20, 0.3));
	tchSetCG(gTchTxt, "setForegroundColor:", tchColor(1, 1));
	m1(gTchTxt, "setAlignmentMode:", ns("center"));
	m1(gTchTxt, "setTruncationMode:", ns("end"));
	id scr = m0(gTchWin, "screen");
	mDouble(gTchTxt, "setContentsScale:", scr ? mGetDouble(scr, "backingScaleFactor") : 2.0);
	mBool(gTchHi, "setHidden:", 1); mBool(gTchRing, "setHidden:", 1); mBool(gTchBub, "setHidden:", 1);
	return 1;
}
static void tchOpacity(id layer, double a) { ((void (*)(id, SEL, float))objc_msgSend)(layer, S("setOpacity:"), (float)a); }
static void tchRingAt(double x, double y, double scale) {   /* bounds + position, never frame, with a transform set */
	TchAffine t = {scale, 0, 0, scale, 0, 0};
	TchPoint c = {x - gT.disp.origin.x, gT.disp.size.height - (y - gT.disp.origin.y)};
	((void (*)(id, SEL, NSRect))objc_msgSend)(gTchRing, S("setBounds:"), R(0, 0, TCH_DOT, TCH_DOT));
	((void (*)(id, SEL, TchPoint))objc_msgSend)(gTchRing, S("setPosition:"), c);
	((void (*)(id, SEL, TchAffine))objc_msgSend)(gTchRing, S("setAffineTransform:"), t);
}
/* tch5: the highlight on the control that will be pressed. Placed first, then faded in, so it never slides over from the last one. */
static void tchHiShow(TchRect f) {
	int blue = gT.hi == 2, dark = !blue && osdIsDark();
	double out = blue ? 3 : 0, h = f.size.height + 2 * out;
	if (f.size.width > 600 || f.size.height > 200 || (!blue && gTres.own))
		return;
	tchAnim(0);
	tchFrameL(gTchHi, f.origin.x - out, f.origin.y - out, f.size.width + 2 * out, h);
	mDouble(gTchHi, "setCornerRadius:", blue ? (f.size.height < 30 ? h / 2 : 10) : f.size.width > 8 * h ? 6 : h < 44 ? (f.size.width < h ? f.size.width : h) / 2 : 12);
	mDouble(gTchHi, "setBorderWidth:", blue ? 1 : 0);
	if (blue) {
		id ns_ = C("NSColor");                     /* rvw2: controlAccentColor is 10.14 and later */
		id accent = ((BOOL (*)(id, SEL, SEL))objc_msgSend)(ns_, S("respondsToSelector:"), S("controlAccentColor"))
			? m0(ns_, "controlAccentColor") : m0(ns_, "alternateSelectedControlColor");
		tchSetCG(gTchHi, "setBackgroundColor:", ((id (*)(id, SEL, CGFloat))objc_msgSend)(accent, S("colorWithAlphaComponent:"), 0.10));
		tchSetCG(gTchHi, "setBorderColor:", ((id (*)(id, SEL, CGFloat))objc_msgSend)(accent, S("colorWithAlphaComponent:"), 0.35));
	} else
		{
		id ws = m0(C("NSWorkspace"), "sharedWorkspace");   /* tch6: Increase Contrast: twice as strong */
		int more = ws && responds(ws, "accessibilityDisplayShouldIncreaseContrast")
			&& ((BOOL (*)(id, SEL))objc_msgSend)(ws, S("accessibilityDisplayShouldIncreaseContrast"));   /* sel-ok: tested above; 10.10 */
		tchSetCG(gTchHi, "setBackgroundColor:", tchColor(dark ? 1 : 0, (dark ? 0.10 : 0.07) * (more ? 2 : 1)));
	}
	tchCommit();
	tchAnim(0.10);
	mBool(gTchHi, "setHidden:", 0);
	tchCommit();
	m1(gTchWin, "orderFrontRegardless", 0);
}
static void tchOverlayDown(void) {
	if (!(gT.ring || gT.label || gT.hi) || !tchWinMake())
		return;
	if (!gT.ring)                                  /* N3: a label left from the last tap is not in front of the hit test */
		m1(gTchWin, "orderOut:", 0);
	tchAnim(0);
	mBool(gTchHi, "setHidden:", 1);
	mBool(gTchBub, "setHidden:", 1);
	mBool(gTchRing, "setHidden:", !gT.ring);
	tchOpacity(gTchRing, 1.0);
	tchRingAt(gT.start[0], gT.start[1], 1.0);
	tchCommit();
	if (gT.ring)                                   /* a label alone comes to the front in tchShowResult */
		m1(gTchWin, "orderFrontRegardless", 0);
}
static void tchOverlayMove(void) {
	if (gTchWin && !gT.ring && gT.hi) {            /* tch5: no trail: only the highlight goes when the finger moves on */
		tchAnim(0.12);
		mBool(gTchHi, "setHidden:", 1);
		tchCommit();
	}
	if (!gTchWin || !gT.ring)
		return;
	id tr = gTchTrail[gTchTrailAt++ % 6];          /* drop a trail copy where the dot was, then fade it */
	tchAnim(0);
	if (tr) {
		TchPoint c = {gT.cur[0] - gT.disp.origin.x, gT.disp.size.height - (gT.cur[1] - gT.disp.origin.y)};
		((void (*)(id, SEL, NSRect))objc_msgSend)(tr, S("setBounds:"), R(0, 0, TCH_DOT - 2, TCH_DOT - 2));
		((void (*)(id, SEL, TchPoint))objc_msgSend)(tr, S("setPosition:"), c);
		tchOpacity(tr, 1.0);
		mBool(tr, "setHidden:", 0);
	}
	tchRingAt(gT.cur[0], gT.cur[1], 1.0);
	if (gT.moved && (gT.hi != 2 || !gTres.move))
		mBool(gTchHi, "setHidden:", 1);
	mBool(gTchBub, "setHidden:", 1);
	tchCommit();
	if (tr) {
		tchAnim(0.28);
		tchOpacity(tr, 0.0);
		tchCommit();
	}
}
static void tchOverlayHide(double secs) {
	if (!gTchWin)
		return;
	tchAnim(secs);
	mBool(gTchRing, "setHidden:", 1);
	mBool(gTchHi, "setHidden:", 1);
	mBool(gTchBub, "setHidden:", 1);
	for (int i = 0; i < 6; i++)
		if (gTchTrail[i])
			tchOpacity(gTchTrail[i], 0.0);
	tchCommit();
}
static int t27Showing(void);
static void tchShowResult(void *ctx) {             /* main queue */
	TchJob *j = (TchJob *)ctx;
	__typeof__(gTres) *o = (void *)(j + 1);
	if (o->gen == gT.gen) {
		gTres = *o;
		if (gTres.ok && gT.down && !gT.moved && !gT.multi && gTchWin && !t27Showing()) {
			if (gT.hi)
				tchHiShow(gTres.f);
			tchAnim(0);                            /* tch5: placed first, then faded in */
			if (gT.label && gTres.showLabel && gTres.label[0]) {
				m1(gTchTxt, "setString:", ns(gTres.label));
				double w = 24 + 11.5 * (double)strlen(gTres.label);
				if (w > 360) w = 360;
				if (w < 64) w = 64;
				double bx = gT.start[0] - w / 2, by = gT.start[1] - 44 - 56;   /* above the finger */
				if (by < gT.disp.origin.y + 4)
					by = gT.start[1] + 40;     /* at the top edge (menu bar): below the finger instead */
				if (bx < gT.disp.origin.x + 4) bx = gT.disp.origin.x + 4;
				if (bx + w > gT.disp.origin.x + gT.disp.size.width - 4) bx = gT.disp.origin.x + gT.disp.size.width - 4 - w;
				tchFrameL(gTchBub, bx, by, w, 40);
				((void (*)(id, SEL, NSRect))objc_msgSend)(gTchTxt, S("setFrame:"), R(10, 7, w - 20, 26));
				tchCommit();
				tchAnim(0.12);
				mBool(gTchBub, "setHidden:", 0);
				m1(gTchWin, "orderFrontRegardless", 0);
			}
			tchCommit();
		}
	}
	free(j);
}

/* ---- pointer: hidden while touching (needs the background cursor right of the window server connection) ---- */
static void tchCursor(int hide) {
	if (hide == gT.hidden)
		return;
	if (hide) {
		static int prop;
		if (!prop) {
			int (*conn)(void) = (int (*)(void))dlsym((void *)-2, "_CGSDefaultConnection");
			int (*set)(int, int, CFStringRef, CFTypeRef) = (int (*)(int, int, CFStringRef, CFTypeRef))dlsym((void *)-2, "CGSSetConnectionProperty");
			prop = (conn && set) ? 1 : -1;     /* sym-ok: both NULL-tested here */
			if (prop == 1) {
				CFStringRef k = CFStringCreateWithCString(0, "SetsCursorInBackground", kCFStringEncodingUTF8);
				set(conn(), conn(), k, kCFBooleanTrue);
				CFRelease(k);
			}
		}
		if (prop != 1)
			return;
		CGDisplayHideCursor(0);
	} else
		CGDisplayShowCursor(0);
	gT.hidden = hide;
}

#include "mon_touchlog.inc"                       /* tlg1: the touch log (records only) */
#include "mon_touch27.inc"                        /* tch2: one-finger scroll, large window buttons, flick */

/* ---- event tap: edits only clicks that come from the touchscreen, enabled only around a touch ---- */
static double gTchHidAt;                          /* last touchscreen value */
static int tchFromTouch(void) {
	return gT.down || CFAbsoluteTimeGetCurrent() - gT.liftAt < TCH_LIFT_WINDOW;
}
static int tchNear(CGEventRef ev) {               /* the kext's events sit where our copy of the finger is */
	TchPoint p = CGEventGetLocation(ev);
	double dx = p.x - gT.cur[0], dy = p.y - gT.cur[1];
	return dx * dx + dy * dy < 48.0 * 48.0;
}
/* tch6: for 0.45 s after a click the driver puts the next tap back where that click was, if it lands within its zone (44 x 25 pt).
   Good for double taps, wrong when the finger is on another control by now: then the click goes where the finger is.
   tch7: controls only. An icon and its name are two elements but one item, so rows, icons and text stay with the driver. */
static void tchNext(CGEventRef ev) {
	TchPoint p = CGEventGetLocation(ev), c = {gT.cur[0], gT.cur[1]};
	TchRect f = gTres.f;
	if (!gTwo.on || gTres.gen != gT.gen || !gTres.ok || gTres.move || gT.moved || gT.multi || CFAbsoluteTimeGetCurrent() - gT.liftAt > 0.2)
		return;
	if (tchDist(c.x, c.y, f) > 0 || tchDist(p.x, p.y, f) <= 0)
		return;
	CGEventSetLocation(ev, c);
	CGEventSetIntegerValueField(ev, 1 /* kCGMouseEventClickState */, 1);
	gT.tapAt = c;
	gT.tapSnapped = 1;
	gTwo.up = 1;
}
static CGEventRef tchTap(void *proxy, uint32_t type, CGEventRef ev, void *info) {
	if (type == 0xFFFFFFFEu && ++gTchG.slow > 1) {  /* tch8: too slow again: never hold up the pointer by insisting */
		tchCursor(0);
		return ev;
	}
	if (type == 0xFFFFFFFEu || type == 0xFFFFFFFFu) {   /* disabled by timeout / user input */
		if (gTchTap && (gT.down || gT.hidden || t27Showing() || CFAbsoluteTimeGetCurrent() - gT.liftAt < TCH_LIFT_WINDOW))
			CGEventTapEnable(gTchTap, 1);
		return ev;
	}
	if (gIc.pass && (type == 3 || type == 4)) {    /* tch9: the right click we held back, on its way */
		gIc.pass--;
		return ev;
	}
	if (gPk.pass && (type == 1 || type == 2)) {    /* tch12: the click for a slow app */
		gPk.pass--;
		return ev;
	}
	if (type < 0xFFFFFFF0u) {                      /* tch8 */
		int press = type == 1 || type == 3;
		if (press)
			gTchG.miss = 0;
		gTchG.press += press;
		gTchG.moves += type == 5 || type == 6;
		if ((press || type == 5 || type == 6) && !t27Near(CGEventGetLocation(ev)))
			gTchG.far++;
	}
	if ((type == 1 || type == 2) && !gT.down && tchFromTouch() && t27Near(CGEventGetLocation(ev)))
		gT.last = CGEventGetLocation(ev);          /* tch6 */
	if (type == 1)                                 /* a new press: an older release was lost */
		gT.tapSnapped = g27.eatL = gTwo.up = 0;
	if (type == 3)
		gT.rmSnapped = g27.eatR = 0;
	if (type == 5 && gT.down && gThMoveGen != gT.gen) {   /* tch11 */
		if (gThMove) CFRelease(gThMove);
		gThMove = (CGEventRef)CFRetain(ev);
		gThMoveGen = gT.gen;
	}
	if (type == 5)                                 /* moved with no button down: so was the release of a held-back press */
		g27.eatL = 0;
	if (g27.eatL && (type == 2 || (type == 6 && t27Near(CGEventGetLocation(ev))))) {    /* tch2: what belongs to a press that was held back */
		if (type == 2) {
			g27.eatL = 0;
			if (gPk.dn && !gPk.up) {               /* tch12 */
				gPk.up = (CGEventRef)CFRetain(ev);
				pkGo();
			}
		}
		return 0;
	}
	if (gIc.mode == 1 && type == 4 && !gIc.up) {   /* tch9 */
		gIc.up = (CGEventRef)CFRetain(ev);
		return 0;
	}
	if (g27.eatR && type == 4) {
		g27.eatR = 0;
		return 0;
	}
	if (type == 2 && gT.tapSnapped) {              /* the release of a moved press goes where the press went, */
		CGEventSetLocation(ev, gT.tapAt);          /* also when the next touch has already begun */
		if (gTwo.up)
			CGEventSetIntegerValueField(ev, 1 /* click state */, 1);
		gTwo.up = 0;
		gT.tapSnapped = 0;
		return ev;
	}
	if (type == 4 && gT.rmSnapped) {
		CGEventSetLocation(ev, gT.rmAt);
		gT.rmSnapped = 0;
		return ev;
	}
	if (gT.down && CFAbsoluteTimeGetCurrent() - gTchHidAt > 1.0 && (type == 5 || type == 6) && !tchNear(ev)) {
		gT.down = 0;                               /* a lift report was lost and the pointer moves elsewhere: */
		gT.liftAt = 0;                             /* not a finger (stuck state never edits trackpad clicks) */
		memset(gTchSlot, 0, sizeof gTchSlot);
		t27Stop();                                 /* tch2 */
		t27Close();
		tchArm(TCH_LIFT_WINDOW);
	}
	if (!tchFromTouch()) {
		if (type == 5 || type == 6 || type == 27) {    /* the trackpad / a mouse moved: the pointer comes back */
			tchCursor(0);
			t27Stop();
			if (t27Showing()) {                    /* the pointer is about to click what lies under them */
				t27Close();
				if (gTchWin)
					m1(gTchWin, "orderOut:", 0);
			}
			gT.tapSnapped = gT.rmSnapped = g27.eatL = g27.eatR = 0;   /* N4: with the tap off, a later release is not ours to move */
			if (gTchTap)
				CGEventTapEnable(gTchTap, 0);
		}
		return ev;
	}
	TchPoint at = CGEventGetLocation(ev);
	double sx = at.x - gT.start[0], sy = at.y - gT.start[1], lx = at.x - gT.last.x, ly = at.y - gT.last.y;
	/* tch6: 50 ms after the finger has left its zone the driver starts a drag where it landed (or on the click just before) */
	int start = type == 1 && gT.movedAt > 0 && CFAbsoluteTimeGetCurrent() - gT.movedAt < 0.2 && !g27.pressed
		&& (sx * sx + sy * sy < 9 || (gT.rest < 0.5 && lx * lx + ly * ly < 9));
	if (!start && !t27Near(at)) {   /* trackpad or mouse during a touch: left alone */
		pkFree();                                  /* tch12: and no late click while it is in use */
		return ev;
	}
	int useSnap = gT.snap && gTres.gen == gT.gen && gTres.ok && gTres.move && !gT.moved && !gT.multi;
	TchPoint sp = {gTres.sx, gTres.sy};
	if (icEvent(type, ev))                         /* tch9 */
		return ev;
	int own = t27Event(type, &sp);                 /* tch2 */
	if (own == 1) {
		if (g27.wait && type == 1) {               /* tch12 */
			g27.wait = 0;
			pkFree();
			gPk.dn = (CGEventRef)CFRetain(ev);
		}
		return 0;
	}
	if (own == 2) {
		CGEventSetLocation(ev, sp);
		gT.tapAt = sp;
		gT.tapSnapped = 1;
		return ev;
	}
	if (!useSnap && icHold(type, ev))              /* tch9 */
		return 0;
	if (type == 1 || type == 3)
		tlEvent((int)type);                        /* tlg1 */
	switch (type) {
	case 1:                                        /* left down */
		if (gT.down && gT.moved && !gT.multi && gT.drag && !gT.dragFixed) {   /* the kext's late drag start */
			TchPoint p = {g27.split ? g27c.split : gT.start[0], gT.start[1]};   /* tch21: the divider of Split View */
			CGEventSetLocation(ev, p);
			gT.dragFixed = 1;
		} else if (!gT.down && useSnap) {          /* a tap, sent after the lift */
			CGEventSetLocation(ev, sp);
			gT.tapAt = sp;
			gT.tapSnapped = 1;
			gT.tapDone = 1;                        /* tlg1 */
		} else if (!gT.down)
			tchNext(ev);                       /* tch6 */
		break;
	case 3:                                        /* the kext's long-press right click */
		if (useSnap) {
			CGEventSetLocation(ev, sp);
			gT.rmAt = sp;
			gT.rmSnapped = 1;
		}
		break;
	}
	return ev;
}
static int tchTapLive(void) { return gTchTap && CGEventTapIsEnabled(gTchTap); }
static int tchTrusted(void) {                     /* Accessibility, read at each touch-down (no polling) */
	static unsigned char (*t)(void);
	if (!t)
		t = (unsigned char (*)(void))dlsym((void *)-2, "AXIsProcessTrusted");
	return t && t();
}
static void tchAsk(void) {                         /* the system's own prompt, once per account */
	if (mon_pref_get_int("TouchAsked", 0, 1, 0))
		return;
	unsigned char (*t)(id) = (unsigned char (*)(id))dlsym((void *)-2, "AXIsProcessTrustedWithOptions");
	id *k = (id *)dlsym((void *)-2, "kAXTrustedCheckOptionPrompt");
	if (!t || !k || !*k)
		return;
	mon_pref_set_int("TouchAsked", 1);
	t(((id (*)(id, SEL, id, id))objc_msgSend)(C("NSDictionary"), S("dictionaryWithObject:forKey:"), (id)kCFBooleanTrue, *k));
}
static void tchTapOff(void) {
	if (gTchTap)
		CGEventTapEnable(gTchTap, 0);
}
static void tchTapDrop(void) {
	if (gTchTap) {
		CFMachPortInvalidate(gTchTap);
		CFRelease(gTchTap);
		gTchTap = 0;
	}
}
static void tchTapMake(void) {
	uint64_t mask = (1ULL << 1) | (1ULL << 2) | (1ULL << 3) | (1ULL << 4) | (1ULL << 5) | (1ULL << 6) | (1ULL << 27);
	gTchTap = CGEventTapCreate(1 /* session */, 0 /* head */, 0 /* default: may edit */, mask, tchTap, 0);
	CFRunLoopSourceRef src = gTchTap ? CFMachPortCreateRunLoopSource(0, gTchTap, 0) : 0;
	if (src) {
		CFRunLoopAddSource(CFRunLoopGetMain(), src, kCFRunLoopCommonModes);
		CFRelease(src);
	}
	if (gTchTap)
		CGEventTapEnable(gTchTap, 1);
}
/* tch8: a finished touch is judged once. Every tap must bring a press from the driver within 50 ms; when none comes, the way
   from the driver through macOS to this tap has stopped (24 Dec 2026: six in a row, then a forced restart). The first miss shows
   the pointer, the third takes our tap out of that way for 30 s. No timer of its own, nothing runs without a touch. */
#define TCH_MISSES 3
#define TCH_OUT 30.0
static void tchJudge(void) {
	double now = CFAbsoluteTimeGetCurrent();
	gTchG.went = 0;
	if (!gTchG.due)
		return;
	gTchG.due = 0;
	if (!gTl.live || gTchG.press || gT.moved || gT.multi || gT.liftAt - gT.downAt >= 0.45 || now - gT.liftAt < 0.15)
		return;
	tchCursor(0);
	if (++gTchG.miss < TCH_MISSES)
		return;
	gTchG.miss = TCH_MISSES - 1;                   /* when it comes back, one more is enough */
	gTchG.out = now + TCH_OUT;
	gTchG.went = 1;
	t27Stop();
	t27Close();
	tchTapDrop();
	gT.tapSnapped = gT.rmSnapped = gTwo.up = g27.eatL = g27.eatR = 0;
	syslog(LOGN, "XPSSMC: touch assist: taps bring no click any more: click tap taken out for %d s", (int)TCH_OUT);
}
static int tchTapOn(void) {                        /* 1 = the tap is live, so it can also bring the pointer back */
	static int said = -1;
	if (gTchG.out > 0) {
		double left = gTchG.out - CFAbsoluteTimeGetCurrent();
		if (left > 0 && left <= TCH_OUT)           /* the clock may have been set back */
			return 0;
		gTchG.out = 0;
	}
	if (!tchTrusted()) {                           /* not allowed (yet), or taken away: a tap from before is dead */
		tchTapDrop();
		tchAsk();
	} else {
		if (gTchTap)
			CGEventTapEnable(gTchTap, 1);
		if (!tchTapLive()) {                       /* none yet, or N2: dead since an off and on in System Settings */
			tchTapDrop();
			tchTapMake();
		}
	}
	int live = tchTapLive();
	if (live != said)
		syslog(LOGN, "XPSSMC: touch assist: click tap %s", live ? "on" : "not allowed (Accessibility): touches are left as they are");
	said = live;
	return live;
}

/* ---- the touchscreen itself ---- */
static void tchTimerFire(CFRunLoopTimerRef t, void *info) {   /* one-shot, re-armed at each lift */
	if (gT.down) {
		if (t27Showing())                          /* tch2: a lost lift must not keep the large buttons */
			t27Keep();
		return;
	}
	icEnd();                                       /* tch9 */
	tchJudge();                                    /* tch8 */
	tlFlush(0);                                    /* tlg1: the click, if any, has come */
	tchOverlayHide(0.18);
	if (!t27Keep() && gTchWin)
		m1(gTchWin, "orderOut:", 0);
	if (gT.hidden && !tchTapLive())                /* the tap died: nothing else would bring the pointer back */
		tchCursor(0);
	if (!gT.hidden && !gT.tapSnapped && !gT.rmSnapped && !g27.eatL && !g27.eatR && !t27Showing())
		tchTapOff();                               /* while the pointer is hidden the tap waits for a real move */
}
static void tchArm(double secs) {
	CFAbsoluteTime at = CFAbsoluteTimeGetCurrent() + secs;
	if (!gTchTimer) {
		gTchTimer = CFRunLoopTimerCreate(0, at, 1.0e9, 0, 0, tchTimerFire, 0);
		CFRunLoopAddTimer(CFRunLoopGetMain(), gTchTimer, kCFRunLoopCommonModes);
	} else
		CFRunLoopTimerSetNextFireDate(gTchTimer, at);
}
static void tchPanel(void) {
	uint32_t ids[8], n = 0;
	gT.disp = CGDisplayBounds(CGMainDisplayID());
	if (CGGetActiveDisplayList(8, ids, &n) == 0)
		for (uint32_t i = 0; i < n; i++)
			if (CGDisplayIsBuiltin(ids[i])) {
				gT.disp = CGDisplayBounds(ids[i]);
				break;
			}
}
static void touchClose(void);
static void tchFrameProc(void *ctx) {              /* main queue, once per HID report */
	gTchFrameQueued = 0;
	if (!gTchOn || gTchAsleep)
		return;
	int n = 0, first = -1;
	for (int i = 0; i < TCH_SLOTS; i++)
		if (gTchSlot[i].parent && gTchSlot[i].tip) {
			n++;
			if (first < 0) first = i;
		}
	double x = 0, y = 0;
	if (first >= 0) {
		x = gT.disp.origin.x + gTchSlot[first].x * gT.disp.size.width;
		y = gT.disp.origin.y + gTchSlot[first].y * gT.disp.size.height;
	}
	if (n && !gT.down && !mon_pref_get_int("TouchAssist", 0, 1, 1)) {   /* switched off in the pane */
		touchClose();
		return;
	}
	if (n && !gT.down) {                           /* touch-down */
		tchJudge();                                /* tch8 */
		tlFlush(1);                                /* tlg1: the touch before, if its lift timer has not run yet */
		tchPanel();
		x = gT.disp.origin.x + gTchSlot[first].x * gT.disp.size.width;
		y = gT.disp.origin.y + gTchSlot[first].y * gT.disp.size.height;
		gT.down = 1; gT.moved = gT.multi = gT.dragFixed = 0;   /* a moved press keeps its flag until its release */
		gT.start[0] = gT.cur[0] = x; gT.start[1] = gT.cur[1] = y;
		gT.downAt = CFAbsoluteTimeGetCurrent();
		gT.rest = gT.downAt - gT.liftAt; gT.movedAt = 0;
		gTchG.moves = gTchG.press = gTchG.far = gTchG.slow = 0;
		gT.gen++;
		gT.snap = mon_pref_get_int("TouchSnap", 0, 1, 1);
		gT.drag = mon_pref_get_int("TouchDragFix", 0, 1, 1);
		gT.ring = mon_pref_get_int("TouchTrail", 0, 1, 0);   /* tch1c: owner: just hide the pointer; trail is opt-in */
		gTwo.on = mon_pref_get_int("TouchQuickTaps", 0, 1, 1);   /* tch6 */
		gT.hi = mon_pref_get_int("TouchHighlight", 0, 2, 1);   /* tch5 */
		gT.label = mon_pref_get_int("TouchLabel", 0, 1, 1);
		gT.hide = mon_pref_get_int("TouchHideCursor", 0, 1, 1);
		gT.radius = mon_pref_get_int("TouchSnapRadius", 8, 40, 22);
		gT.log = xpsLogOn() && mon_pref_get_int("TouchLog", 0, 1, 1);   /* tlg1, quiet1 */
		tlDown(x, y);
		memset(&gTres, 0, sizeof gTres);
		gTl.live = tchTapOn();
		tchCursor(gTl.live && gT.hide);            /* T1: hidden only while the tap can bring it back */
		if (t27Down(x, y)) {                       /* tch2: for the large buttons, or it stopped a scroll */
			gT.snap = gT.ring = gT.label = gT.log = gT.hi = gTwo.on = 0;
			gTl.mapped = 1;
		} else
			tchOverlayDown();
		if ((gT.snap || gT.ring || gT.label || gT.log || gT.hi || gTwo.on) && tchAXLoad()) {
			gTl.mapped = 1;                        /* tlg1: without the answer a keyboard can't be told: not recorded */
			TchJob *j = (TchJob *)malloc(sizeof *j);
			if (j) {
				j->gen = gT.gen; j->x = x; j->y = y; j->radius = gT.radius; j->snap = gT.snap ? 1 + 2 * mon_pref_get_int("TouchNotifications", 0, 1, 1) : 0; j->log = gT.log;
				if (!gTchQ)
					gTchQ = dispatch_queue_create("org.xpssmc.touch", 0);
				if (gTchQ)
					dispatch_async_f(gTchQ, j, tchResolve);
				else
					free(j);
			}
		}
		if (n >= 2) {                              /* tch11b: all in the first report: there may be no second one */
			gT.multi = 1;
			tchOverlayHide(0.1);
		}
		th3Frame(n);                               /* tch11 */
		tlMove(n, x, y, gTchSlot[first].w, gTchSlot[first].h);
	} else if (n && gT.down) {                     /* moving / more fingers */
		if (n >= 2 && !gT.multi) {
			gT.multi = 1;
			tchOverlayHide(0.1);
		}
		gT.cur[0] = x; gT.cur[1] = y;
		double dx = x - gT.start[0], dy = y - gT.start[1];
		/* the kext's fat-finger zone is 1500 of 65535 of the panel, across and down (tch6: not a circle); past it the kext starts a drag */
		double zx = dx / (gT.disp.size.width * 1500.0 / 65535.0), zy = dy / (gT.disp.size.height * 1500.0 / 65535.0);
		if (!gT.movedAt && zx * zx + zy * zy >= 1) {
			gT.moved = 1;
			gT.movedAt = CFAbsoluteTimeGetCurrent();
		}
		th3Frame(n);                               /* tch11 */
		t27Move(x, y);                             /* tch2 */
		tlMove(n, x, y, gTchSlot[first].w, gTchSlot[first].h);
		if (!gT.multi && (gT.moved || dx * dx + dy * dy > 4))
			tchOverlayMove();
	} else if (!n && gT.down) {                    /* lift */
		gT.down = 0;
		gTchG.due = 1;
		gT.liftAt = CFAbsoluteTimeGetCurrent();
		if (gTchWin && gT.ring && !gT.multi) {
			tchAnim(0.2);
			tchRingAt(gT.cur[0], gT.cur[1], 0.5);
			tchOpacity(gTchRing, 0.0);
			tchCommit();
		}
		if (gTchWin && gT.hi == 1) {               /* tch5: the faint one goes with the finger */
			tchAnim(0.25);
			mBool(gTchHi, "setHidden:", 1);
			tchCommit();
		}
		tlLift();
		th3Lift();                                 /* tch11 */
		t27Lift();                                 /* tch2 */
		tchArm(TCH_LIFT_WINDOW);
	}
}
static void tchValue(void *ctx, int result, void *sender, IOHIDValueRef v) {
	IOHIDElementRef e = v ? IOHIDValueGetElement(v) : 0;
	if (!e || gTchAsleep)
		return;
	gTchHidAt = CFAbsoluteTimeGetCurrent();
	uint32_t page = IOHIDElementGetUsagePage(e), use = IOHIDElementGetUsage(e);
	int what = page == 0x0D && use == 0x42 ? 1 : page == 0x01 && use == 0x30 ? 2 : page == 0x01 && use == 0x31 ? 3
		: page == 0x0D && use == 0x48 ? 4 : page == 0x0D && use == 0x49 ? 5 : 0;   /* 4, 5: contact width, height (tlg1) */
	if (!what)
		return;
	IOHIDElementRef par = IOHIDElementGetParent(e);
	if (!par || IOHIDElementGetUsagePage(par) != 0x0D || IOHIDElementGetUsage(par) != 0x22)   /* fingers only, no pen */
		return;
	int s = -1;
	for (int i = 0; i < TCH_SLOTS; i++)
		if (gTchSlot[i].parent == par) { s = i; break; }
	if (what >= 4) {                               /* tlg1: noted for a finger already known, starts nothing */
		if (s >= 0) {
			int cv = (int)IOHIDValueGetIntegerValue(v);
			if (what == 4) gTchSlot[s].w = cv; else gTchSlot[s].h = cv;
		}
		return;
	}
	for (int i = 0; s < 0 && i < TCH_SLOTS; i++)
		if (!gTchSlot[i].parent) { s = i; gTchSlot[i].parent = par; }
	if (s < 0) {                                   /* the device came back with new elements: start over */
		memset(gTchSlot, 0, sizeof gTchSlot);
		s = 0;
		gTchSlot[0].parent = par;
	}
	CFIndex iv = IOHIDValueGetIntegerValue(v);
	if (what == 1)
		gTchSlot[s].tip = iv != 0;
	else {
		CFIndex lo = IOHIDElementGetLogicalMin(e), hi = IOHIDElementGetLogicalMax(e);
		if (hi > 0 && hi <= 0xFFFF)                /* tchpos1: the XPS's ELAN sends each place twice (the touch, then the contact's */
			iv &= 0xFFFF;                          /* middle) in one 32-bit value; the driver, too, uses the lower half */
		double f = hi > lo ? (double)(iv - lo) / (double)(hi - lo) : 0;
		if (f < 0) f = 0;
		if (f > 1) f = 1;
		if (what == 2) gTchSlot[s].x = f; else gTchSlot[s].y = f;
	}
	if (!gTchFrameQueued) {                        /* one pass after the whole report (all its values come together) */
		gTchFrameQueued = 1;
		dispatch_async_f(&_dispatch_main_q, 0, tchFrameProc);
	}
}
static void touchOpen(void) {
	if (gTchMgr || gTchAsleep || gFusBg || !mon_pref_get_int("TouchAssist", 0, 1, 1))
		return;
	if (accHid(1) != 0)                  /* Input Monitoring: watchMediaKeys asks; tick tries again */
		return;
	gTchMgr = IOHIDManagerCreate(0, 0);
	if (!gTchMgr)
		return;
	id d = m0(C("NSMutableDictionary"), "dictionary");
	m2(d, "setObject:forKey:", m1(C("NSNumber"), "numberWithInt:", (id)(long)0x0D), ns("PrimaryUsagePage"));
	m2(d, "setObject:forKey:", m1(C("NSNumber"), "numberWithInt:", (id)(long)0x04), ns("PrimaryUsage"));
	IOHIDManagerSetDeviceMatching(gTchMgr, (CFDictionaryRef)d);
	IOHIDManagerRegisterInputValueCallback(gTchMgr, tchValue, 0);
	IOHIDManagerScheduleWithRunLoop(gTchMgr, CFRunLoopGetMain(), kCFRunLoopCommonModes);
	static int failed;
	int r = IOHIDManagerOpen(gTchMgr, 0);          /* kIOHIDOptionsTypeNone: shared, never seized */
	if (r) {                                       /* the 10 s tick tries again; one log line, not one per try */
		if (!failed)
			syslog(LOGN, "XPSSMC: touch assist: the touchscreen could not be opened (%#x), will try again", r);
		failed = 1;
		touchClose();
		return;
	}
	failed = 0;
	gTchOn = 1;
	syslog(LOGN, "XPSSMC: touch assist: listening to the touchscreen");
}
static void touchClose(void) {
	if (gTchMgr) {
		IOHIDManagerUnscheduleFromRunLoop(gTchMgr, CFRunLoopGetMain(), kCFRunLoopCommonModes);
		IOHIDManagerClose(gTchMgr, 0);
		CFRelease(gTchMgr);
		gTchMgr = 0;
	}
	if (gThMove) CFRelease(gThMove);               /* tch11 */
	gThMove = 0;
	gTh.key = 0;
	gTchOn = 0;
	memset(gTchSlot, 0, sizeof gTchSlot);
	t27Stop();
	t27Close();
	g27.eatL = g27.eatR = 0;
	gT.down = gT.tapSnapped = gT.rmSnapped = 0;
	tchCursor(0);
	tchTapOff();
	if (gTchWin) {
		tchOverlayHide(0);
		m1(gTchWin, "orderOut:", 0);
	}
}
static void touchWatch(void) {                     /* launch, and the existing 10 s tick */
	if (gFusBg) {                                  /* another user is at the screen: it is that user's touchscreen */
		if (gTchMgr)
			touchClose();
		return;
	}
	if (gT.hidden && !gT.down && !tchTapLive())    /* Accessibility taken away while the pointer was hidden */
		tchCursor(0);
	touchOpen();
}
static void touchSleep(void) {                     /* Will Sleep / Screens Sleep: let go of the device first */
	gTchAsleep = 1;
	touchClose();
}
static void touchWake(void) {                      /* drvTimer: 10 s after the wake, the touchscreen is back */
	if (gScreensOff || gSysOff)                    /* asleep again since: the next wake arms the timer again */
		return;
	gTchAsleep = 0;
	touchWatch();
}
static void touchArmWake(void) {                   /* a wake without a notice: the same 10 s as aDidWake */
	CFAbsoluteTime at = CFAbsoluteTimeGetCurrent() + 10.0;
	if (!gDrvTimer) {
		gDrvTimer = CFRunLoopTimerCreate(0, at, 1.0e9, 0, 0, drvTimer, 0);
		CFRunLoopAddTimer(CFRunLoopGetMain(), gDrvTimer, kCFRunLoopCommonModes);
	} else
		CFRunLoopTimerSetNextFireDate(gDrvTimer, at);
}
