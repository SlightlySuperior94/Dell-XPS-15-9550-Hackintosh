/* mon_touch27.inc - tch2 (23 Dec 2026): macOS 27's touch behaviour for the XPS touchscreen (owner, 23 Dec
 *). Included by mon_touch.inc.
 *
 * From Apple's own pages (AppKit "Adopting gesture recognizers in your app"; MacBook Pro guide "Use touch gestures"):
 *  1. Drag one finger to scroll, a quick swipe scrolls on; touch, hold briefly, then drag to drag or select.  [TouchScroll]
 *  2. The red, yellow and green buttons grow when touched, then a tap picks one. Beside them: left half, right half,
 *     fill (macOS 27 offers its layouts from the green button).                                             [TouchButtons]
 *     tch3: they grow out of the real ones where these are, a little too far and back, on Liquid Glass (macOS 26), and the
 *     one under the finger grows further: measured from films of the touchscreen MacBook Pro (about 0.3 s, 26 pt wide at
 *     34 pt; here 34 at 44, as the hit areas of tch2d stay as they are).
 *  3. Flick a window by its title bar to the side: it takes that half of the screen.                          [TouchFlick]
 *     tch4: drag such a window away by touch and it has its old size again when the finger lifts, as Tahoe's own tiles do.
 *  4. tch4: swipe up from the bottom edge for a hidden Dock, down from the top edge for a hidden menu bar.    [TouchEdges]
 *     macOS has a shortcut for each (Move focus to the Dock / to the menu bar); it is what the swipe types, so nothing is
 *     changed in the settings. Only when that one is hidden and its shortcut is on; otherwise the touch works as before.
 *     tch14: macOS 15 and later does it itself, with its own animation, margins and memory of the old size: the app's own
 *     Window menu has the item, and pressing it is the same as choosing it. Any other app: as before.         [TouchTileNative]
 *  5. tch15: in VacuumTube a drag scrolls, seeks or goes back: its page does it (touch-gestures.js) when Option comes with the
 *     scrolling.                                                                                         [TouchVacuumTube]
 *  6. tch16: a large button the window doesn't offer (missing, greyed out) is grey and dead; green is full screen or zoom,
 *     whichever the window has.
 *  7. tch18: Home and other iPad-style (Catalyst) apps: they name no scroll areas, so a drag there never scrolled. In Home a
 *     drag moves tiles, sliders and dials and scrolls everywhere else; in Weather, Maps, Messages... it scrolls except on
 *     sliders, sideways too. [TouchCatalyst]
 *  8. tch19: in an open menu a drag scrolls it (long pop-up menus); a tap picks, and so does resting first and then sliding.
 *     Before, the drag was a press and its lift picked whatever lay there.                                 [TouchMenuScroll]
 *  9. tch20: a swipe in from the right edge opens Notification Center, down from the top right corner Control Center, down from
 *     the middle of the top edge Spotlight, as on the touchscreen MacBook Pro.   [TouchEdgeRight, TouchEdgeCorner, TouchEdgeTop]
 * 10. tch20: a notification: a swipe to the right closes it; resting on it only shows its buttons, as the pointer does, and they
 *     are easier to hit (tchResolve).                                                                    [TouchNotifications]
 * 11. tch20: turning two fingers rotates the photo in Photos, which has no such gesture itself.          [TouchPhotosRotate]
 * 12. tch21: Split View: a sideways drag that starts beside the divider of two full-screen windows takes hold of it.  [TouchSplitView]
 * TouchHold: how long a finger may rest and still scroll (250 ms; Apple gives no figure).
 *
 * How: what is under the finger is asked through Accessibility at touch-down (touch queue). A press that the touchscreen
 * driver sends for such a touch is held back by the tap that Touch Assist already has, together with its release. Trackpad
 * and mouse events are passed on as they are. Without Accessibility, or when the app doesn't answer in time, a touch works
 * as before. The one timer runs only while a swipe scrolls on (about 2 s at most) and once after a flick.
 */
extern void CGEventSetType(CGEventRef e, uint32_t type);   /* tch9 */
extern CGEventRef CGEventCreateScrollWheelEvent(void *source, uint32_t units, uint32_t wheels, int32_t w1, ...);
extern void CGEventSetIntegerValueField(CGEventRef e, uint32_t field, int64_t v);
static void tchArm(double secs);
static int tchFromTouch(void);
enum { T27_WAIT, T27_SCROLL, T27_LEAVE, T27_CATCH, T27_PICK, T27_EDGE };
static struct {
	int gen, mode, live, scroll, flick, native, buttons, lock, begun, pressed, eatL, eatR, pick, asked, wait, edge, edged, icon, note, split;
	double pressAt, hold, restUntil, last[2], at[2], frac[2], v[2], tick, until;
	struct { double t, x, y; } s[8];
	int ns;
	double speed, glide;                           /* tch9: 1 = as the finger moves, as iOS glides */
	TchRect panel;
} g27;                                             /* main thread */
typedef struct { int gen, recheck, seen, scroll, fixed, title, strip, btn, direct, rows, has[3], plus, edge, key, icon, only, vt, cat, menu, mid, note, off[3], fix, split, leave; unsigned long mods; TchRect b[3], win; } T27Ctx;   /* only: tch12, the one button a tap picked. off: tch16, greyed out by the app; fix: no halves, no fill */
static struct { double at; TchPoint p; int btn, direct, over; } g27o;   /* when, where, on which button the large ones were opened; over = the row lies on it */
static struct { int edge, key; unsigned long mods; } g27Was[3];   /* tch20: what the swipes from the bottom and the top did last */
static int g27Home;                                /* tch18: the last touch was in Home (written on the touch queue) */
static T27Ctx g27c;                                /* the newest answer (main thread) */
static AXRef g27Win;                               /* the window touched last (touch queue only) */
static int g27WinGen;
static AXRef g27Note;                              /* tch20: the notification touched last (touch queue only) */
static TchRect g27WinAt;
static id g27Pan, g27Lay[6], g27Half[3], g27Txt[3], g27Cut[8], g27Sep;
static int g27Grow;                                /* tch3: 1 = past their size, the timer brings them back */
static CFRunLoopTimerRef g27Timer;
static int g27Flick;                               /* 1 left, 2 right, 4 (tch4) old size: done when the timer fires */
#define T27_CELL 44.0                              /* 36 pt targets, 8 pt apart */
#define T27_N 6
#define T27_SHOWN (t27Can(3) ? T27_N : 3)          /* tch21: Apple's three alone where halves and fill can't be had */
#define T27_H 52.0
#define T27_SPOT 12.0                              /* pt: a second tap within this is on the same spot */

#define T27_EDGE_PT 24.0                           /* tch4: a swipe that starts this close to the edge ... */
#define T27_EDGE_R 20.0                            /* tch20: the right one; the bezel hides the first of a finger */
#define T27_CORNER 160.0
#define T27_SPLIT 24.0                             /* tch21: this close to the divider */
#define T27_EDGE_GO 40.0                           /* ... and goes this far in (about 7 mm) */
static int symHotKey(int n, int *key, unsigned long *mods);   /* mon_app.c */

/* ---- touch queue: what is under the finger ---- */
static int t27In(const char *s, const char *const *l) {
	for (int i = 0; l[i]; i++)
		if (!strcmp(s, l[i]))
			return 1;
	return 0;
}
static AXRef t27Attr(AXRef e, const char *name) {  /* the caller releases it */
	CFStringRef k = CFStringCreateWithCString(0, name, kCFStringEncodingUTF8);
	CFTypeRef v = 0;
	if (k && pAXCopy(e, k, &v) != 0)
		v = 0;
	if (k)
		CFRelease(k);
	return (AXRef)v;
}
static int t27Is(AXRef e, const char *name, int unknown) {   /* tch16: a yes/no answer */
	AXRef v = e ? t27Attr(e, name) : 0;
	int is = v && CFGetTypeID((CFTypeRef)v) == CFBooleanGetTypeID() ? CFBooleanGetValue((CFTypeRef)v) != 0 : unknown;
	if (v) CFRelease(v);
	return is;
}
/* tch21: is the finger beside the edge at which two full-screen windows meet? The divider, about 10 points, lies outside of both */
static void t27Split(T27Ctx *c, AXRef e, double x) {
	TchRect f;
	AXRef w = t27Attr(e, "AXWindow");
	if (w && tchFrame(w, &f) && f.size.width < gT.disp.size.width - 40) {
		double l = f.origin.x, r = l + f.size.width;
		int at = r < gT.disp.origin.x + gT.disp.size.width - 40 && r - x < T27_SPLIT && x <= r ? (int)r + 5
			: l > gT.disp.origin.x + 40 && x - l < T27_SPLIT && x >= l ? (int)l - 5 : 0;
		if (at && t27Is(w, "AXFullScreen", 0))
			c->split = at;
	}
	if (w) CFRelease(w);
}
static void t27Buttons(T27Ctx *c) {
	static const char *const at[3] = {"AXCloseButton", "AXMinimizeButton", "AXFullScreenButton"};
	for (int i = 0; i < 3 && g27Win; i++) {
		if (c->recheck && c->only != i)            /* tch12: each question costs a slow app time */
			continue;
		AXRef b = t27Attr(g27Win, at[i]);
		int on = t27Is(b, "AXEnabled", 1);         /* tch16: an app that doesn't say has it on */
		if (i == 2 && (!b || !on)) {               /* tch5: this window only zooms: macOS shows a plus */
			AXRef z = t27Attr(g27Win, "AXZoomButton");
			int zon = t27Is(z, "AXEnabled", 1);
			if (z && (!b || zon)) {
				if (b) CFRelease(b);
				b = z; on = zon;
				c->plus = 1;
			} else if (z)
				CFRelease(z);
		} else if (i == 2) {                       /* tch16: the green button itself says which of the two it is */
			char sub[32];
			c->plus = tchStr(b, kSubrole, sub, sizeof sub) && !strcmp(sub, "AXZoomButton");
		}
		if (b) {
			c->off[i] = !on;
			if (i == 2 && !on)                     /* macOS greys it out where the window can't change its size */
				c->fix = 1;
			c->has[i] = tchFrame(b, &c->b[i]);
			CFRelease(b);
			TchRect f = c->b[i], g;
			AXRef h = 0;                           /* covered by something else: not offered. Our own large buttons don't count */
			int pid = 0;
			if (c->has[i] && pAXAt(gAXSys, (float)(f.origin.x + f.size.width / 2), (float)(f.origin.y + f.size.height / 2), &h) == 0 && h) {
				if (!(pAXPid && pAXPid(h, &pid) == 0 && pid == getpid()))
					c->has[i] = tchFrame(h, &g) && tchDist(f.origin.x, f.origin.y, g) < 3 && g.size.width < f.size.width + 6 && g.size.height < f.size.height + 6;
				CFRelease(h);
			}
		}
	}
}
static int t27Set(const char *name, const char *app) {   /* tch4: a yes/no setting of macOS; -1 = not set */
	CFStringRef k = CFStringCreateWithCString(0, name, kCFStringEncodingUTF8), a = CFStringCreateWithCString(0, app, kCFStringEncodingUTF8);
	int on = -1;
	if (k && a) {
		CFPreferencesAppSynchronize(a);
		CFTypeRef v = CFPreferencesCopyAppValue(k, a);
		if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
			on = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
		else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
			int n = 0;
			CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &n);
			on = n != 0;
		}
		if (v) CFRelease(v);
	}
	if (k) CFRelease(k);
	if (a) CFRelease(a);
	return on;
}
static int t27DockSide(void) {                     /* tch4: 1 = the Dock is at the left or right */
	CFStringRef k = CFStringCreateWithCString(0, "orientation", kCFStringEncodingUTF8), a = CFStringCreateWithCString(0, "com.apple.dock", kCFStringEncodingUTF8);
	CFTypeRef v = k && a ? CFPreferencesCopyAppValue(k, a) : 0;
	char b[16] = "";
	if (v && CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8);
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (a) CFRelease(a);
	return !strcmp(b, "left") || !strcmp(b, "right");
}
/* tch4: a touch that began at the bottom (1) or top (2) edge: is the Dock / menu bar hidden, and which keys show it? */
static void t27Edge(T27Ctx *c, AXRef e) {
	char role[48];
	AXRef w = t27Attr(e, "AXWindow"), f = 0;
	if (!w && (f = t27Attr(gAXSys, "AXFocusedApplication"))) {   /* tch20: the very edge can belong to the Dock or to nobody */
		w = t27Attr(f, "AXFocusedWindow");
		CFRelease(f);
	}
	AXRef fs = t27Attr(w ? w : e, "AXFullScreen");
	int full = fs && CFGetTypeID((CFTypeRef)fs) == CFBooleanGetTypeID() && CFBooleanGetValue((CFTypeRef)fs), hid, on;
	if (fs) CFRelease(fs);
	if (w) CFRelease(w);
	if (c->edge == 1)
		hid = (full || t27Set("autohide", "com.apple.dock") == 1) && !t27DockSide();
	else
		hid = full ? t27Set("AppleMenuBarVisibleInFullscreen", "com.apple.dock") != 1 : t27Set("_HIHideMenuBar", "com.apple.dock") == 1;   /* global settings: any app's view has them */
	c->key = c->edge == 1 ? 99 : 120;              /* F3 / F2 with Control, unless chosen otherwise in Keyboard Shortcuts */
	c->mods = 0x840000;
	on = hid ? symHotKey(c->edge == 1 ? 8 : 7, &c->key, &c->mods) : 0;
	if (!hid && c->mid && !(tchStr(e, kRole, role, sizeof role) && !strcmp(role, "AXMenuBarItem"))) {   /* tch20: Spotlight; not from an app's menu */
		c->edge = 5; c->key = 49; c->mods = 0x100000;
		hid = 1;
		on = symHotKey(64, &c->key, &c->mods);
	}
	if (!hid || !on)
		c->edge = 0;
}
static void t27Show(void *ctx);
static void t27Arm(double secs);
static void tchOpacity(id layer, double v);
static int osdIsDark(void);
static int responds(id o, const char *sel);
/* tch15: VacuumTube (YouTube's TV screens) in front? What it shows can belong to WebKit's own process. Names are only compared */
static int t27App(int pid, const char *app, int n) {
	static int (*nameOf)(int, void *, uint32_t);
	char nm[128] = "";
	if (!nameOf) nameOf = (int (*)(int, void *, uint32_t))dlsym((void *)-2, "proc_name");
	if (!nameOf || pid <= 0 || nameOf(pid, nm, sizeof nm - 1) <= 0)
		return 0;
	if (strstr(nm, "WebKit.Web")) {
		AXRef f = t27Attr(gAXSys, "AXFocusedApplication");
		nm[0] = pid = 0;
		if (f && pAXPid && pAXPid(f, &pid) == 0 && nameOf(pid, nm, sizeof nm - 1) <= 0)
			nm[0] = 0;
		if (f) CFRelease(f);
	}
	return !strncmp(nm, app, n);
}
/* tch18: a tile or control of Home, by kind and size (points): what is wider or taller holds many of them */
static int t27Thing(AXRef e, const char *role) {
	TchRect r;
	int ctl = tchKind(role, "") == 1;
	if (!ctl && strcmp(role, "AXGroup") && strcmp(role, "AXCell") && strcmp(role, "AXImage") && strcmp(role, "AXUnknown"))
		return 0;
	return tchFrame(e, &r) && r.size.width <= 440 && r.size.height <= 400 && (ctl || (r.size.width >= 60 && r.size.height >= 40));
}
/* tch18: one big element with nothing inside: a game or a drawing, a drag belongs to the app */
static int t27Canvas(AXRef e) {
	TchRect r;
	if (!tchFrame(e, &r) || r.size.width * r.size.height < 300000)
		return 0;
	AXRef kids = t27Attr(e, "AXChildren");
	int none = !kids || CFGetTypeID((CFTypeRef)kids) != CFArrayGetTypeID() || !CFArrayGetCount((CFArrayRef)kids);
	if (kids) CFRelease(kids);
	return none;
}
/* tch23, touch queue: is the program of this process built for Mac Catalyst? Its own file says so: load command LC_BUILD_VERSION (0x32),
   platform 6. 1 yes, 0 no, -1 can't tell. Only the start of the file is read, once while the same app is in use */
static int t27Built(int pid) {
	static int (*pathOf)(int, void *, uint32_t);
	static char last[1024];
	static unsigned char b[49152];
	static int is;
	char path[1024] = "";
	if (!pathOf) pathOf = (int (*)(int, void *, uint32_t))dlsym((void *)-2, "proc_pidpath");
	if (!pathOf || pid <= 0 || pathOf(pid, path, sizeof path - 1) <= 0)
		return -1;
	if (!strcmp(path, last))
		return is;
	FILE *f = fopen(path, "r");
	size_t n = f ? fread(b, 1, sizeof b, f) : 0, at = 0;
	if (f) fclose(f);
	memcpy(last, path, sizeof last);
	is = -1;
#define T27_BE(o) ((uint32_t)b[o] << 24 | (uint32_t)b[(o) + 1] << 16 | (uint32_t)b[(o) + 2] << 8 | b[(o) + 3])
	if (n > 28 && T27_BE(0) == 0xcafebabe)         /* a universal file: every part is for the same kind of app, the first one will do */
		at = T27_BE(16);
#undef T27_BE
	uint32_t h[8], c[3];                           /* mach_header_64; cmd, cmdsize, platform */
	if (n < sizeof h || at > n - sizeof h)
		return is;
	memcpy(h, b + at, sizeof h);
	if (h[0] != 0xfeedfacf)
		return is;
	at += sizeof h;
	for (uint32_t i = 0; i < h[4]; i++, at += c[1]) {
		if (n < sizeof c || at > n - sizeof c)
			return is;                             /* longer than what was read */
		memcpy(c, b + at, sizeof c);
		if (c[0] == 0x32)
			return is = c[2] == 6;
		if (c[1] < 8 || c[1] > n)
			return is;
	}
	return is = 0;                                 /* older than the command: a Mac app */
}
/* tch18: an iPad-style (Catalyst) app: tch23: by its program file; else Apple's own by name, others by their window: macOS puts
   the iPad side into a group of its own. 0 no, else 1 file, 2 name, 3 window */
static int t27Cat(int pid, AXRef win, int built) {
	if (built == 1)
		return 1;
	static const char *const own[] = {"Home", "Weather", "Stocks", "News", "Podcasts", "Maps", "Messages", "Books", "VoiceMemos", "FindMy", 0};
	for (int i = 0; own[i]; i++)
		if (t27App(pid, own[i], (int)strlen(own[i]) + 1))
			return 2;
	if (!win)
		return 0;
	AXRef kids = t27Attr(win, "AXChildren");
	char sub[48];
	int is = 0;
	if (kids && CFGetTypeID((CFTypeRef)kids) == CFArrayGetTypeID())
		for (long i = 0, n = CFArrayGetCount((CFArrayRef)kids); i < n && i < 12 && !is; i++) {
			tchStr((AXRef)CFArrayGetValueAtIndex((CFArrayRef)kids, i), kSubrole, sub, sizeof sub);
			is = !strcmp(sub, "iOSContentGroup");
		}
	if (kids) CFRelease(kids);
	return is ? 3 : 0;
}
static void t27Look(void *ctx) {
	static const char *const fixed[] = {"AXSlider", "AXScrollBar", "AXValueIndicator", "AXSplitter", "AXHandle", "AXGrowArea",
		"AXIncrementor", "AXColorWell", "AXDockItem", "AXMenu", "AXMenuItem", "AXMenuBar", "AXMenuBarItem", "AXRuler", "AXLevelIndicator", 0};
	static const char *const rows[] = {"AXTable", "AXOutline", "AXList", 0};
	static const char *const lists[] = {"AXRow", "AXCell", "AXTable", "AXOutline", "AXList", "AXHandle", 0}, *const bare[] = {"AXGroup", "AXUnknown", 0};
	static const char *const scrolls[] = {"AXScrollArea", "AXWebArea", "AXTable", "AXOutline", "AXList", "AXBrowser", "AXTextArea", 0};
	T27Ctx *c = (T27Ctx *)ctx;
	AXRef e = 0;
	double x = c->win.origin.x, y = c->win.origin.y;
	int vt = c->vt;                                /* the setting; from here on: is it one */
	c->vt = 0;
	c->btn = -1;
	if (c->recheck) {                              /* a tap on the large buttons: where are the real ones now? */
		t27Buttons(c);
		c->seen = 1;
		dispatch_async_f(&_dispatch_main_q, c, t27Show);
		return;
	}
	if (g27Win)
		CFRelease(g27Win);
	g27Win = 0;
	if (g27Note)
		CFRelease(g27Note);
	g27Note = 0;
	int note = c->note, pid = 0, home = 0, pic = 0, canvas = 0, slider = 0;
	if (pAXAt(gAXSys, (float)x, (float)y, &e) == 0 && e && !(pAXPid && pAXPid(e, &pid) == 0 && pid == getpid())) {
		char role[48], sub[48];
		int first = -1;
		if (c->edge)
			t27Edge(c, e);
		if (c->split) {
			c->split = 0;
			t27Split(c, e, x);
		}
		c->vt = vt && t27App(pid, "VacuumTube", 10);
		home = c->cat && t27App(pid, "Home", 5);       /* with its end: the whole name */
		note = note && t27App(pid, "NotificationCenter", 19);
		c->note = 0;
		double stop = CFAbsoluteTimeGetCurrent() + 0.12;   /* web pages nest deeply; a slow app must not hold the queue */
		for (int up = 0; up < 40 && e && CFAbsoluteTimeGetCurrent() < stop; up++) {
			tchStr(e, kRole, role, sizeof role);
			if (!up)
				c->icon = pic = !strcmp(role, "AXImage");    /* tch9 */
			/* tch22: a row, a list or a bare spot, such as a handle that names itself nothing: dragged after a rest, too */
			if (!pic && first < 1 && (t27In(role, lists) || (!up && t27In(role, bare))))
				c->icon = 1;
			if (first < 0 || (first == 0 && up < 4)) {
				tchStr(e, kSubrole, sub, sizeof sub);
				first = tchKind(role, sub) == 1 || !strcmp(role, "AXTextField") || !strcmp(role, "AXSearchField");
			}
			if (!strcmp(role, "AXWindow"))
				break;
			TchRect h;
			/* tch22: our pane's rows call themselves handles: only their right end drags at once, the rest scrolls */
			if (strcmp(role, "AXHandle") || !tchFrame(e, &h) || h.size.width < 60 || h.size.height < 20 || x > h.origin.x + h.size.width - 36)
				c->fixed |= t27In(role, fixed);
			if (note && !g27Note && tchStr(e, kSubrole, sub, sizeof sub) && !strncmp(sub, "AXNotificationCenter", 20)) {   /* ...Banner, ...Alert, ...AlertStack */
				g27Note = (AXRef)CFRetain((CFTypeRef)e);
				c->note = 1;
			}
			slider |= !strcmp(role, "AXSlider") || !strcmp(role, "AXValueIndicator");
			if (home && !c->fixed && up < 6 && t27Thing(e, role))
				c->fixed = c->icon = 1;            /* dragged at once; after a rest, too: the right click waits as on icons */
			if (!up && c->cat && !home && (!strcmp(role, "AXGroup") || !strcmp(role, "AXUnknown")))
				canvas = t27Canvas(e);
			c->rows |= t27In(role, rows);
			c->strip |= !strcmp(role, "AXToolbar");
			if (c->menu && !strcmp(role, "AXMenu")) {
				c->scroll = c->rows = 1;           /* up and down only */
				c->fixed = slider;                 /* a volume slider in a menu */
				c->icon = c->edge = 0;
				break;
			}
			if ((c->scroll = t27In(role, scrolls)))
			{                                      /* all there is to know: title and buttons are never inside one */
				if (!strcmp(role, "AXWebArea") || !strcmp(role, "AXTextArea"))
					c->icon = pic;                 /* tch22: pages and text keep their quick menu */
				break;
			}
			CFTypeRef p = 0;
			if (pAXCopy(e, kParent, &p) != 0)
				p = 0;
			CFRelease(e);
			e = (AXRef)p;
		}
		if (c->vt && strcmp(role, "AXWindow")) {   /* its rows and its seek bar: a drag anywhere is a swipe, sideways too */
			c->scroll = 1;
			c->fixed = c->rows = c->icon = 0;
		}
		if (e && !c->scroll && !note && !strcmp(role, "AXWindow") && tchFrame(e, &c->win)) {
			g27Win = e;                            /* kept until the next touch */
			e = 0;
			g27WinGen = c->gen;
			g27WinAt = c->win;
			double in = y - c->win.origin.y;
			c->title = !c->fixed && first != 1 && in >= 0 && in < 52;
			c->strip = in < 28 || c->strip;
			int btns = in >= 0 && in < 60 && x - c->win.origin.x < 110, full = 0;
			if (c->title || btns) {                /* a full-screen window is never flicked */
				AXRef fs = t27Attr(g27Win, "AXFullScreen");
				if (fs) {
					if (CFGetTypeID((CFTypeRef)fs) == CFBooleanGetTypeID() && CFBooleanGetValue((CFTypeRef)fs))
						c->title = 0, c->fix = full = 1;
					CFRelease(fs);
				}
			}
			if (btns) {
				t27Buttons(c);
				if (full)
					c->plus = 0, c->leave = 1;     /* tch21: there the green one leaves full screen */
				double best = first == 1 ? 0.01 : 14;   /* on a button, or this close to one and on no other control */
				for (int i = 0; i < 3; i++)
					if (c->has[i] && tchDist(x, y, c->b[i]) < best) {
						best = tchDist(x, y, c->b[i]);
						c->btn = i;
						c->direct = best <= 0;
					}
			}
		}
		if (c->cat && !c->vt && (!c->scroll || c->rows)) {   /* tch18 */
			AXRef w = g27Win || !e ? 0 : t27Attr(e, "AXWindow");
			int built = t27Built(pid), cat = t27Cat(pid, g27Win ? g27Win : w, built);
			tlStyle(c->gen, cat ? cat : built < 0 ? 5 : 4);
			if (cat) {
				c->icon |= slider;
				if (c->scroll && !strcmp(role, "AXList"))
					c->rows = 0;                   /* its lists can lie sideways: Weather's hours */
				if (!c->scroll && !canvas && (!g27Win || y - c->win.origin.y >= 52))
					c->scroll = 1;
			}
			if (w) CFRelease(w);
		}
		c->seen = 1;
	} else
		{
		c->note = c->split = 0;
		if (c->edge && !pid)                       /* tch20 */
			t27Edge(c, gAXSys);
		else
			c->edge = 0;
	}
	g27Home = home;
	if (e)
		CFRelease(e);
	dispatch_async_f(&_dispatch_main_q, c, t27Show);
}
typedef struct { int gen, how, flick, pressed, native; double x; TchRect vis; } T27Tile;
static struct { int pid; TchRect at; double w, h; } g27Old[8];   /* tch4: windows we made a half or full, and their size before (touch queue) */
static int g27OldN;
static int t27OldFind(int pid, TchRect r) {        /* by app and exact place: moved or resized any other way = not ours any more */
	for (int i = 1; i <= 8; i++) {
		int k = (g27OldN + 8 - i) % 8;             /* the newest first */
		double a = r.origin.x - g27Old[k].at.origin.x, b = r.origin.y - g27Old[k].at.origin.y,
			w = r.size.width - g27Old[k].at.size.width, h = r.size.height - g27Old[k].at.size.height;
		if (pid && g27Old[k].pid == pid && a * a + b * b + w * w + h * h < 1)
			return k;
	}
	return -1;
}
static void t27OldBack(T27Tile *t, int (*set)(AXRef, CFStringRef, CFTypeRef), CFTypeRef (*mk)(int, const void *)) {
	TchRect was, now, to;
	int pid = 0, k = pAXPid && pAXPid(g27Win, &pid) == 0 ? t27OldFind(pid, g27WinAt) : -1;
	if (k < 0 || !tchFrame(g27Win, &was))
		return;
	double dx = was.origin.x - g27WinAt.origin.x, dy = was.origin.y - g27WinAt.origin.y,
		dw = was.size.width - g27WinAt.size.width, dh = was.size.height - g27WinAt.size.height;
	if (dx * dx + dy * dy <= 25)                   /* not moved: it stays as it is */
		return;
	if (dw * dw + dh * dh >= 1) {                  /* something else gave it a size meanwhile */
		g27Old[k].pid = 0;
		return;
	}
	double in = (t->x - was.origin.x) / was.size.width;
	in = in < 0 ? 0 : in > 1 ? 1 : in;
	to.size.width = g27Old[k].w; to.size.height = g27Old[k].h;
	to.origin.x = t->x - in * to.size.width;       /* the same part of the title bar stays under the finger */
	to.origin.y = was.origin.y;
	g27Old[k].pid = 0;
	CFTypeRef p = mk(1, &to.origin), s = mk(2, &to.size);
	if (p && s) {
		set(g27Win, kSize, s);
		if (tchFrame(g27Win, &now) && (now.size.width != was.size.width || now.size.height != was.size.height)) {
			set(g27Win, kPos, p);
			set(g27Win, kSize, s);                 /* again: at the old place there may have been no room */
		}
	}
	if (p) CFRelease(p);
	if (s) CFRelease(s);
}
/* tch14: the item with this identifier in a menu (deep: also in its submenus). The identifiers are the same in every language */
static AXRef t27Item(AXRef menu, const char *id, int deep, double end) {
	AXRef kids = t27Attr(menu, "AXChildren"), got = 0;
	CFStringRef k = CFStringCreateWithCString(0, "AXIdentifier", kCFStringEncodingUTF8);
	if (kids && k && CFGetTypeID((CFTypeRef)kids) == CFArrayGetTypeID())
		for (long i = 0, n = CFArrayGetCount((CFArrayRef)kids); i < n && !got && CFAbsoluteTimeGetCurrent() < end; i++) {
			AXRef e = (AXRef)CFArrayGetValueAtIndex((CFArrayRef)kids, i);
			char s[48];
			if (tchStr(e, k, s, sizeof s) && !strcmp(s, id))
				got = (AXRef)CFRetain((CFTypeRef)e);
			else if (deep)
				got = t27Item(e, id, deep - 1, end);
		}
	if (k) CFRelease(k);
	if (kids) CFRelease(kids);
	return got;
}
/* tch14: macOS's own tiling of the window touched last. It works on the window in front only, so anything else is left to
   the old way; so is an app without these items. 1 = macOS does it */
static int t27Native(int how) {
	static int (*press)(AXRef, CFStringRef);
	static const char *const id[3] = {"_zoomLeft:", "_zoomRight:", "_zoomFill:"};
	double end = CFAbsoluteTimeGetCurrent() + 0.25;
	int done = 0;
	TchRect a, b;
	if (!press) press = (int (*)(AXRef, CFStringRef))dlsym((void *)-2, "AXUIElementPerformAction");
	if (!press)
		return 0;
	AXRef app = t27Attr(g27Win, "AXParent"), front = app ? t27Attr(app, "AXFrontmost") : 0, win = app ? t27Attr(app, "AXFocusedWindow") : 0;
	if (front && win && CFGetTypeID((CFTypeRef)front) == CFBooleanGetTypeID() && CFBooleanGetValue((CFTypeRef)front)
		&& tchFrame(win, &a) && tchFrame(g27Win, &b) && tlSameRect(a, b)) {
		AXRef bar = t27Attr(app, "AXMenuBar"), kids = bar ? t27Attr(bar, "AXChildren") : 0, item = 0;
		if (kids && CFGetTypeID((CFTypeRef)kids) == CFArrayGetTypeID())
			for (long i = CFArrayGetCount((CFArrayRef)kids) - 1; i > 0 && !item && CFAbsoluteTimeGetCurrent() < end; i--) {   /* Window is near the end; its Fill tells which it is */
				AXRef m = (AXRef)CFArrayGetValueAtIndex((CFArrayRef)kids, i), fill = t27Item(m, id[2], 1, end);
				if (fill && how == 2)
					item = (AXRef)CFRetain((CFTypeRef)fill);
				else if (fill)
					item = t27Item(m, id[how], 3, end);
				if (fill) {
					CFRelease(fill);
					break;
				}
			}
		AXRef on = item ? t27Attr(item, "AXEnabled") : 0;
		CFStringRef go = CFStringCreateWithCString(0, "AXPress", kCFStringEncodingUTF8);
		if (on && go && CFGetTypeID((CFTypeRef)on) == CFBooleanGetTypeID() && CFBooleanGetValue((CFTypeRef)on)) {
			int err = press(item, go);
			done = !err || err == -25204;          /* no answer in time: the app is busy moving it */
		}
		if (go) CFRelease(go);
		if (on) CFRelease(on);
		if (item) CFRelease(item);
		if (kids) CFRelease(kids);
		if (bar) CFRelease(bar);
	}
	if (win) CFRelease(win);
	if (front) CFRelease(front);
	if (app) CFRelease(app);
	return done;
}
static void t27TileJob(void *ctx) {                /* touch queue: 0 left half, 1 right half, 2 fill, 3 old size (tch4) */
	static int (*set)(AXRef, CFStringRef, CFTypeRef);
	static CFTypeRef (*mk)(int, const void *);
	T27Tile *t = (T27Tile *)ctx;
	TchRect was, now, to = t->vis;
	if (!set) set = (int (*)(AXRef, CFStringRef, CFTypeRef))dlsym((void *)-2, "AXUIElementSetAttributeValue");   /* sym-ok: NULL-tested below */
	if (!mk) mk = (CFTypeRef (*)(int, const void *))dlsym((void *)-2, "AXValueCreate");   /* sym-ok: NULL-tested below */
	if (t->how == 3) {
		if (set && mk && g27Win && g27WinGen == t->gen)
			t27OldBack(t, set, mk);
		free(t);
		return;
	}
	int go = set && mk && g27Win && g27WinGen == t->gen && tchFrame(g27Win, &was);
	if (go && t->flick && t->pressed) {            /* it was a drag of something else, if the window did not move with it */
		double dx = was.origin.x - g27WinAt.origin.x, dy = was.origin.y - g27WinAt.origin.y;
		go = dx * dx + dy * dy > 25;
	}
	if (go && t->native) {                         /* tch14; a window that we gave its size keeps our way: only we know its old one */
		int pid = 0;
		if (!(pAXPid && pAXPid(g27Win, &pid) == 0 && t27OldFind(pid, g27WinAt) >= 0) && t27Native(t->how))
			go = 0;
	}
	if (go) {
		if (t->how < 2) {
			to.size.width = (double)(int)(to.size.width / 2);
			if (t->how == 1)
				to.origin.x += t->vis.size.width - to.size.width;
		}
		CFTypeRef p = mk(1, &to.origin), s = mk(2, &to.size);
		if (p && s) {
			set(g27Win, kSize, s);
			if (tchFrame(g27Win, &now)) {
				double dw = now.size.width - to.size.width, sw = now.size.width - was.size.width, sh = now.size.height - was.size.height;
				if ((dw > 2 || dw < -2) && sw * sw + sh * sh < 1)
					go = 0;                        /* a window that can't change its size stays where it is */
			}
			if (go) {
				set(g27Win, kPos, p);
				set(g27Win, kSize, s);             /* again: at the old place there may have been no room */
				if (t->how == 1 && tchFrame(g27Win, &now) && now.size.width > to.size.width + 2) {
					to.origin.x = t->vis.origin.x + t->vis.size.width - now.size.width;   /* wider than half: keep the right edge */
					CFTypeRef q = mk(1, &to.origin);
					if (q) {
						set(g27Win, kPos, q);
						CFRelease(q);
					}
				}
				int pid = 0;                       /* tch4: remember the size it had */
				if (pAXPid && pAXPid(g27Win, &pid) == 0 && pid && tchFrame(g27Win, &now)) {
					int k = t27OldFind(pid, g27WinAt);   /* from one half to the other: the size before the first */
					if (k < 0) {
						k = g27OldN++ % 8;
						g27Old[k].w = was.size.width; g27Old[k].h = was.size.height;
					}
					g27Old[k].pid = pid;
					g27Old[k].at = now;
				}
			}
		}
		if (p) CFRelease(p);
		if (s) CFRelease(s);
	}
	free(t);
}

/* ---- main thread ---- */
static void t27Tile(int how, int flick) {
	T27Tile *t = gTchQ ? (T27Tile *)malloc(sizeof *t) : 0;
	if (!t)
		return;
	t->gen = g27c.gen; t->how = how; t->flick = flick; t->native = g27.native; t->x = gT.cur[0];
	/* tch6: a press at the very end moves no window. tch7: only the title bar itself or a toolbar is trusted then; anywhere
	   else the window must have moved */
	t->pressed = !g27c.strip || (g27.pressed && gT.liftAt - g27.pressAt > 0.03);
	t->vis = gT.disp;
	id all = m0(C("NSScreen"), "screens");
	double top = CGDisplayBounds(CGMainDisplayID()).size.height;
	for (long i = 0, n = all ? mGetLong(all, "count") : 0; i < n; i++) {
		id s = ((id (*)(id, SEL, unsigned long))objc_msgSend)(all, S("objectAtIndex:"), (unsigned long)i);
		NSRect f = ((NSRect (*)(id, SEL))objc_msgSend_stret)(s, S("frame"));
		if (f.origin.x == gT.disp.origin.x && f.size.width == gT.disp.size.width && top - f.origin.y - f.size.height == gT.disp.origin.y) {
			f = ((NSRect (*)(id, SEL))objc_msgSend_stret)(s, S("visibleFrame"));   /* without the menu bar and the Dock */
			t->vis.origin.x = f.origin.x; t->vis.origin.y = top - f.origin.y - f.size.height;
			t->vis.size.width = f.size.width; t->vis.size.height = f.size.height;
		}
	}
	dispatch_async_f(gTchQ, t, t27TileJob);
}
static id t27RGB(double r, double g, double b) {
	return ((id (*)(id, SEL, CGFloat, CGFloat, CGFloat, CGFloat))objc_msgSend)(C("NSColor"), S("colorWithCalibratedRed:green:blue:alpha:"), r, g, b, 1.0);
}
static void t27Rect(id l, double x, double y, double w, double h) {   /* in the panel, from its bottom left */
	((void (*)(id, SEL, NSRect))objc_msgSend)(l, S("setFrame:"), R(x, y, w, h));
}
static void t27Dot(int i, double cx, double cy, double d) {
	t27Rect(g27Lay[i], cx - d / 2, cy - d / 2, d, d);
	mDouble(g27Lay[i], "setCornerRadius:", d / 2);
	mDouble(g27Lay[i], "setBorderWidth:", 0.5 + (d - 14) * 0.015);   /* tch5: the hairline macOS has, a little stronger when large */
	if (g27Txt[i]) {                               /* tch5: the sign grows with its button */
		TchAffine t = {d / 34, 0, 0, d / 34, 0, 0};
		TchPoint c = {cx, cy};
		((void (*)(id, SEL, TchPoint))objc_msgSend)(g27Txt[i], S("setPosition:"), c);
		((void (*)(id, SEL, TchAffine))objc_msgSend)(g27Txt[i], S("setAffineTransform:"), t);
	}
}
/* tch5: one stroke of a sign, w x h around the middle of a 34 pt button, turned by 45 degrees times turn */
static id t27Bar(id sign, double w, double h, double r, int turn, id color) {
	id l = tchLayer(sign);
	double k = turn ? 0.70710678 : 1, n = turn * 0.70710678;
	TchAffine t = {k, n, -n, k, 0, 0};
	TchPoint c = {17, 17};
	if (!l)
		return 0;
	((void (*)(id, SEL, NSRect))objc_msgSend)(l, S("setBounds:"), R(0, 0, w, h));
	((void (*)(id, SEL, TchPoint))objc_msgSend)(l, S("setPosition:"), c);
	((void (*)(id, SEL, TchAffine))objc_msgSend)(l, S("setAffineTransform:"), t);
	mDouble(l, "setCornerRadius:", r);
	if (responds(l, "setAllowsEdgeAntialiasing:"))   /* sel-ok: tested here; 10.10 */
		mBool(l, "setAllowsEdgeAntialiasing:", 1);   /* sel-ok: tested above */
	tchSetCG(l, "setBackgroundColor:", color);
	return l;
}
static double t27X(int i) { return 26 + i * T27_CELL; }   /* the middle of a cell; t27Cell() has the same places */
static void t27Rest(int i, int down) {             /* a button at its size; down = the finger is on it */
	if (i < 3) {
		t27Dot(i, t27X(i), T27_H / 2, down ? 46 : 34);
	} else
		tchOpacity(g27Lay[i], down ? 0.55 : 1.0);
}
static const double kDot[3][3] = {{.99, .26, .30}, {.97, .75, .04}, {.18, .75, .28}}, kRim[3][3] = {{.91, 0, .05}, {.93, .63, .03}, {.08, .64, .02}};
static int t27PanelMake(void) {
	if (g27Pan)
		return 1;
	id root = m0(m0(gTchWin, "contentView"), "layer");
	if (!root || !(g27Pan = tchLayer(root)))
		return 0;
	mDouble(g27Pan, "setCornerRadius:", T27_H / 2);
	((void (*)(id, SEL, float))objc_msgSend)(g27Pan, S("setShadowOpacity:"), 0.3f);
	/* tch5: fill, edge and sign as macOS 26 draws them (measured from a screenshot of the laptop, in the calibrated colours used here) */
	static const double k[3][3] = {{.46, .09, .11}, {.46, .33, .02}, {.04, .34, .10}};
	for (int i = 0; i < T27_N; i++) {
		id l = g27Lay[i] = tchLayer(g27Pan);
		if (!l)
			return 0;
		if (i > 2) {                               /* a small screen with the part the window will take */
			t27Rect(l, t27X(i) - 17, 14, 34, 24);
			mDouble(l, "setCornerRadius:", 6);
			mDouble(l, "setBorderWidth:", 1.5);
			id h = g27Half[i - 3] = tchLayer(l);
			if (!h)
				continue;
			mDouble(h, "setCornerRadius:", 3);
			t27Rect(h, i == 4 ? 18 : 4, 4, i == 5 ? 26 : 12, 16);
		}
	}
	for (int i = 0; i < 3; i++) {                  /* the signs lie over the buttons and only fade in */
		id t = g27Txt[i] = tchLayer(g27Pan), ink = t27RGB(k[i][0], k[i][1], k[i][2]);
		if (!t)
			continue;
		((void (*)(id, SEL, NSRect))objc_msgSend)(t, S("setBounds:"), R(0, 0, 34, 34));
		if (i == 0) {                              /* a cross */
			t27Bar(t, 22, 4.9, 2.4, 1, ink);
			t27Bar(t, 22, 4.9, 2.4, -1, ink);
		} else if (i == 1)                         /* a bar */
			t27Bar(t, 19.4, 4.9, 1.8, 0, ink);
		else {                                     /* a rounded square cut from corner to corner; a plus where the window only zooms */
			g27Cut[0] = t27Bar(t, 14.6, 14.6, 2, 0, ink);
			g27Cut[1] = t27Bar(t, 23, 3.4, 0, 1, t27RGB(kDot[2][0], kDot[2][1], kDot[2][2]));
			for (int j = 0; j < 4; j++) {          /* tch21: two corners that point at each other: leave full screen */
				double at = (j < 2 ? 5.1 : 7.4) * (j & 1 ? -1 : 1);
				TchPoint q = {17 - at, 17 + at};
				id l = g27Cut[4 + j] = j < 2 ? t27Bar(t, 8.5, 8.5, 1, 0, ink) : t27Bar(t, 13, 6.4, 0, 1, t27RGB(kDot[2][0], kDot[2][1], kDot[2][2]));
				if (l)
					((void (*)(id, SEL, TchPoint))objc_msgSend)(l, S("setPosition:"), q);
			}
			g27Cut[2] = t27Bar(t, 19.4, 4.9, 1.8, 0, ink);
			g27Cut[3] = t27Bar(t, 4.9, 19.4, 1.8, 0, ink);
		}
	}
	if ((g27Sep = tchLayer(g27Pan)))               /* between Apple's three and ours */
		t27Rect(g27Sep, t27X(2) + T27_CELL / 2 - 0.5, 15, 1, T27_H - 30);
	return 1;
}
/* tch16: does the window offer it? Missing, greyed out or covered = no */
static int t27Can(int i) { return i > 2 ? !g27c.fix : g27c.has[i] && !g27c.off[i]; }
static void t27Ink(void) {                         /* light or dark, as the system is now */
	int dark = osdIsDark();
	id ink = tchColor(dark ? 1 : 0, dark ? 0.8 : 0.62);
	/* tch21: solid. Glass bent the real buttons under it into its rim, and they shone through a grey one */
	tchSetCG(g27Pan, "setBackgroundColor:", tchColor(dark ? 0.16 : 0.97, 1));
	for (int i = 0; i < 3; i++) {
		tchSetCG(g27Lay[i], "setBackgroundColor:", t27Can(i) ? t27RGB(kDot[i][0], kDot[i][1], kDot[i][2]) : tchColor(dark ? 1 : 0, dark ? 0.24 : 0.16));   /* tch16: plain grey without a sign, as macOS */
		tchSetCG(g27Lay[i], "setBorderColor:", t27Can(i) ? t27RGB(kRim[i][0], kRim[i][1], kRim[i][2]) : tchColor(dark ? 1 : 0, 0.08));
		tchSetCG(g27Lay[3 + i], "setBorderColor:", ink);
		if (g27Half[i])
			tchSetCG(g27Half[i], "setBackgroundColor:", ink);
	}
	if (g27Sep)
		tchSetCG(g27Sep, "setBackgroundColor:", tchColor(dark ? 1 : 0, 0.18));
}
static void t27GrowTo(double by) {                 /* the three at their size, times by, spread from the touched one */
	for (int i = 0; i < 3; i++)
		t27Dot(i, t27X(g27o.btn) + (i - g27o.btn) * T27_CELL * by, T27_H / 2, 34 * by);
}
static void t27Close(void) {
	g27.until = 0;
	g27Grow = 0;
	if (g27Pan) {
		tchAnim(0.12);
		tchOpacity(g27Pan, 0.0);
		tchCommit();
	}
}
static void t27Open(void) {                        /* the buttons grow where they are */
	if (!tchWinMake() || !t27PanelMake())
		return;
	double w = 8 + T27_SHOWN * T27_CELL, h = T27_H, x = 0, y = 0;
	/* the large twin of the touched button lies over it, so a second tap in the same place can only mean that one */
	TchRect o = g27c.b[g27c.btn];
	double want = o.origin.x + o.size.width / 2 - 8 - 18 - g27c.btn * T27_CELL;
	x = want;
	y = o.origin.y + o.size.height / 2 - h / 2;
	double r = gT.disp.origin.x + gT.disp.size.width - w - 4, b = gT.disp.origin.y + gT.disp.size.height - h - 4;
	x = x < gT.disp.origin.x ? gT.disp.origin.x : x > r ? r : x;
	/* tch13: a window at the left edge: the row stays where the finger is, only a little to the right. Below it, a second tap in the same
	   place met no large button and only brought the row again. No room to the right, above or below: below or above the real ones */
	if (x < want || y < gT.disp.origin.y + 4 || y > b) {
		y = o.origin.y + o.size.height + 12;
		if (y > b)
			y = o.origin.y - 12 - h;
	}
	TchRect p = {{x, y}, {w, h}};
	g27.panel = p;
	g27o.at = CFAbsoluteTimeGetCurrent();
	g27.until = g27o.at + 4.0;
	g27o.p.x = gT.start[0]; g27o.p.y = gT.start[1];
	g27o.btn = g27c.btn; g27o.direct = g27c.direct;
	gTl.row = 8;                                   /* tch12: for the log */
	for (int i = 0; i < 3; i++)
		if (t27Can(i))
			gTl.row -= 1 << i;
	g27o.over = tchDist(o.origin.x + o.size.width / 2, o.origin.y + o.size.height / 2, p) <= 0;
	if (gT.down)
		tchArm(4.0);                               /* should the lift get lost; a lift sets it anew */
	tchAnim(0);                                    /* first where and as large as the real ones are */
	tchFrameL(g27Pan, x, y, w, h);
	if (g27Sep)
		mBool(g27Sep, "setHidden:", !t27Can(3));
	mBool(gTchBub, "setHidden:", 1);
	mBool(gTchHi, "setHidden:", 1);
	t27Ink();
	for (int i = 0; i < 8; i++)                    /* tch5; from 4: tch21 */
		if (g27Cut[i])
			mBool(g27Cut[i], "setHidden:", i > 3 ? !g27c.leave : i > 1 ? !g27c.plus : g27c.plus || g27c.leave);
	for (int i = 0; i < T27_N; i++) {
		TchRect q = g27c.b[i < 3 ? i : 0];
		if (i < 3 && g27c.has[i] && q.size.width > 0)
			t27Dot(i, q.origin.x + q.size.width / 2 - x, h - (q.origin.y + q.size.height / 2 - y), q.size.width);
		else if (i < 3)
			t27Dot(i, t27X(i), h / 2, 14);
		tchOpacity(g27Lay[i], i < 3 ? 1.0 : 0.0);
		if (i < 3 && g27Txt[i])
			tchOpacity(g27Txt[i], 0.0);
	}
	tchOpacity(g27Pan, 0.0);
	tchCommit();
	m1(gTchWin, "orderFrontRegardless", 0);
	tchAnim(0.15);                                 /* then grown, a little too far; t27Fire brings them back */
	t27GrowTo(1.07);
	for (int i = 0; i < T27_N; i++) {
		if (i > 2)
			tchOpacity(g27Lay[i], t27Can(i) ? 1.0 : 0.0);
		else if (g27Txt[i] && t27Can(i))
			tchOpacity(g27Txt[i], 1.0);
	}
	tchOpacity(g27Pan, 1.0);
	tchCommit();
	g27Grow = 1;
	t27Arm(0.15);
}
static int t27Cell(double x, double y) {           /* the large button at a point; T27_N = none, but not the page's either */
	double dx = x - g27o.p.x, dy = y - g27o.p.y, rx = x - g27.panel.origin.x - 26, ry = y - g27.panel.origin.y - 26;
	int red = rx * rx + ry * ry <= 18 * 18 ? 0 : T27_N;   /* only inside its circle. tch12: whichever button was touched first */
	if (g27o.over && dx * dx + dy * dy <= T27_SPOT * T27_SPOT)  /* the first touch's own spot: that button */
		return g27o.btn ? g27o.btn : red;
	if (tchDist(x, y, g27.panel) > 0)
		return -1;
	int i = (int)((x - g27.panel.origin.x - 4) / T27_CELL);
	return i <= 0 ? red : i >= T27_SHOWN ? T27_SHOWN - 1 : i;
}
static int t27Showing(void) { return g27.until > 0; }
static int t27Keep(void) {                         /* the lift timer: the large buttons stay 4 s */
	double left = g27.until - CFAbsoluteTimeGetCurrent();
	if (left <= 0.05) {
		t27Close();
		return 0;
	}
	tchArm(left);
	return 1;
}
/* tch12: a tap on a large button, but a slow app has not yet said where the real one is: the click waits for the answer */
static struct { int gen, i, pass; CGEventRef dn, up; } gPk;   /* pass = our own two to let by */
static void pkFree(void) {
	if (gPk.dn) CFRelease(gPk.dn);
	if (gPk.up) CFRelease(gPk.up);
	gPk.dn = gPk.up = 0;
}
static void icMouse(CGEventRef e, uint32_t type, TchPoint p);
static void pkGo(void) {                           /* once the release and the answer are here */
	int i = gPk.i;
	if (!gPk.up || g27.asked != 2)
		return;
	if (gPk.gen == gT.gen && !gT.down && CFAbsoluteTimeGetCurrent() - gT.liftAt < 1.0) {
		t27Close();
		gTl.got = t27Can(i) ? 2 : 3;
		if (i > 2)
			t27Tile(i - 3, 0);
		else if (t27Can(i)) {
			TchPoint p = {g27c.b[i].origin.x + g27c.b[i].size.width / 2, g27c.b[i].origin.y + g27c.b[i].size.height / 2};
			icMouse(gPk.dn, 1, p);
			icMouse(gPk.up, 2, p);
			gPk.pass = gTchTap && CGEventTapIsEnabled(gTchTap) ? 2 : 0;
			CGEventPost(1 /* session */, gPk.dn);
			CGEventPost(1, gPk.up);
		}
	}
	pkFree();
}
static void t27Show(void *ctx) {                   /* the answer from the touch queue */
	T27Ctx *c = (T27Ctx *)ctx;
	if (c->gen == gT.gen) {
		if (c->recheck) {                          /* keep what was found when the buttons grew, only newer places */
			if (c->only < 3) {
				g27c.has[c->only] &= c->has[c->only];
				g27c.off[c->only] |= c->off[c->only];
				g27c.b[c->only] = c->b[c->only];
			}
			g27.asked = 2;
			pkGo();                                /* tch12 */
		} else {
			g27c = *c;
			if (g27.edge == 1 || g27.edge == 2) {
				g27Was[g27.edge].edge = c->edge; g27Was[g27.edge].key = c->key; g27Was[g27.edge].mods = c->mods;
			}
			if (c->seen && c->btn >= 0 && (t27Can(0) || t27Can(1) || t27Can(2)) && g27.buttons && g27.live && !gT.moved && !gT.multi && g27.mode == T27_WAIT
				&& (!g27.pressed || (!c->direct && !gT.down && gT.liftAt - gT.downAt < 0.45
					&& CFAbsoluteTimeGetCurrent() - gT.liftAt < 1.0))   /* tch12: a slow app: the tap beside them has pressed nothing */
				&& tchFromTouch())
				t27Open();
		}
	}
	free(c);
}
static void t27Post(double dx, double dy, int phase, int glide) {   /* a scroll as the trackpad's, at the landing point */
	g27.frac[0] += dx; g27.frac[1] += dy;
	int ix = (int)g27.frac[0], iy = (int)g27.frac[1];
	if (!ix && !iy && (phase == 2 || glide == 2))           /* less than a point: with the next one */
		return;
	g27.frac[0] -= ix; g27.frac[1] -= iy;
	CGEventRef e = CGEventCreateScrollWheelEvent(0, 0 /* pixels */, 2, iy, ix);
	if (!e)
		return;
	TchPoint p = {g27.at[0], g27.at[1]};
	CGEventSetIntegerValueField(e, 88, 1);         /* kCGScrollWheelEventIsContinuous */
	CGEventSetIntegerValueField(e, 99, phase);     /* scroll phase: 1 began, 2 changed, 4 ended */
	CGEventSetIntegerValueField(e, 123, glide);    /* momentum phase: 1 began, 2 going on, 3 ended */
	CGEventSetLocation(e, p);
	if (g27c.vt && !glide && g27c.gen == gT.gen)   /* tch15: Option tells its page that a finger does it, not the trackpad */
		CGEventSetFlags(e, 0x80000);
	CGEventPost(1 /* session */, e);
	CFRelease(e);
}
#define TH3_MOVE 14.0                              /* pt any of them may move */
#define TH3_TIME 0.9
static struct { int gen, n, has, key; unsigned long mods; double s[TCH_SLOTS][2], x, y, peak, v[2], turn; } gTh;   /* v, turn: tch20 */
static struct { int want, no, key; unsigned long mods; double at; } gKb;   /* tch17: want = 1 + what the on-screen keyboard was asked to be; no = macOS refused: the shortcut from now on */
static void kbCheck(void);
static void t27Keys(int key, unsigned long mods) {
	CGEventRef dn = CGEventCreateKeyboardEvent(0, (uint16_t)key, 1), up = CGEventCreateKeyboardEvent(0, (uint16_t)key, 0);
	if (dn && up) {
		CGEventSetFlags(dn, mods & 0x9F0000ul);
		CGEventSetFlags(up, mods & 0x9F0000ul);
		CGEventPost(0 /* as from the keyboard */, dn);
		CGEventPost(0, up);
	}
	if (dn) CFRelease(dn);
	if (up) CFRelease(up);
}
static int t27Do(AXRef e, const char *what) {      /* touch queue; 1 = done, or the app is busy doing it */
	static int (*press)(AXRef, CFStringRef);
	if (!press) press = (int (*)(AXRef, CFStringRef))dlsym((void *)-2, "AXUIElementPerformAction");
	CFStringRef k = CFStringCreateWithCString(0, what, kCFStringEncodingUTF8);
	int err = press && k ? press(e, k) : -1;
	if (k) CFRelease(k);
	return !err || err == -25204;
}
/* tch20, touch queue: 3 = Notification Center, 4 = Control Center: the clock and the switches at the right of the menu bar are
   pressed; without a menu bar (full screen) macOS's own shortcuts, Fn-N and Fn-C */
static void t27Extra(void *ctx) {
	int cc = ((long)ctx & 7) == 4, gen = (int)((long)ctx >> 3), ok = 0, key = cc ? 8 : 45;
	unsigned long mods = 0x800000;
	char role[48];
	AXRef e = 0, bar = 0, item = 0;
	if (pAXAt(gAXSys, (float)(gT.disp.size.width - 12), 10, &e) == 0 && e && tchStr(e, kRole, role, sizeof role) && !strcmp(role, "AXMenuBarItem"))
		bar = t27Attr(e, "AXParent");
	if (bar)
		item = t27Item(bar, cc ? "com.apple.menuextra.controlcenter" : "com.apple.menuextra.clock", 0, CFAbsoluteTimeGetCurrent() + 0.25);
	if (item)
		ok = t27Do(item, "AXPress");
	else if (cc || symHotKey(163, &key, &mods) != 0)
		t27Keys(key, mods);
	tlGo(gen, cc ? 4 : 3, ok ? 1 : 2);
	if (item) CFRelease(item);
	if (bar) CFRelease(bar);
	if (e) CFRelease(e);
}
/* tch20: the swipe that a trackpad would make, for a notification that knows no such action (another language) */
static void t27NoteBack(void *ctx) {
	if ((long)ctx != gT.gen)
		return;
	g27.frac[0] = g27.frac[1] = 0;
	t27Post(0, 0, 1, 0);
	for (int i = 0; i < 8; i++)
		t27Post(40, 0, 2, 0);
	t27Post(0, 0, 4, 0);
}
static void t27NoteJob(void *ctx) {                /* touch queue: as its own close button; a stack goes as a whole */
	static const char *const act[] = {"Close", "Clear All", "Clear", 0};
	char s[64];
	int ok = 0;
	for (int i = 0; g27Note && act[i] && !ok; i++) {
		snprintf(s, sizeof s, "Name:%s\nTarget:0x0\nSelector:(null)", act[i]);
		ok = t27Do(g27Note, s);
	}
	tlGo((int)(long)ctx, 6, ok ? 1 : 2);
	if (g27Note && !ok)
		dispatch_async_f(&_dispatch_main_q, ctx, t27NoteBack);
}
static void t27EdgeGo(void) {                      /* tch4: macOS shows it, and keeps it until something is chosen or tapped */
	tlGo(gT.gen, g27.edge < 3 && g27c.edge == 5 ? 5 : g27.edge, 0);
	if (g27.edge < 3)
		t27Keys(g27c.key, g27c.mods);
	else if (gTchQ)
		dispatch_async_f(gTchQ, (void *)((long)gT.gen << 3 | g27.edge), t27Extra);
}
static void t27Fire(CFRunLoopTimerRef t, void *info);
static void t27Arm(double secs) {
	CFAbsoluteTime at = CFAbsoluteTimeGetCurrent() + secs;
	if (!g27Timer) {
		g27Timer = CFRunLoopTimerCreate(0, at, 1.0e9, 0, 0, t27Fire, 0);
		CFRunLoopAddTimer(CFRunLoopGetMain(), g27Timer, kCFRunLoopCommonModes);
	} else
		CFRunLoopTimerSetNextFireDate(g27Timer, at);
}
/* tch9: a finger that rests on an icon before it drags it. After half a second the driver sends a right click, and from then on it
   never drags. On an icon that click is held back for TouchIconHold ms. The finger leaves its zone first: the driver's moves
   become a drag, and the click it sends at the lift ends it. The finger rests on, or lifts: the right click goes out as it came. */
static struct { int mode, pass; CGEventRef dn, up; TchPoint at; } gIc;   /* mode 1 = held back, 2 = our drag is on; pass = our own two to let by */
static void icFree(void) {
	if (gIc.dn) CFRelease(gIc.dn);
	if (gIc.up) CFRelease(gIc.up);
	gIc.dn = gIc.up = 0;
	gIc.mode = 0;
}
static void icMouse(CGEventRef e, uint32_t type, TchPoint p) {
	CGEventSetType(e, type);
	CGEventSetLocation(e, p);
	CGEventSetIntegerValueField(e, 0 /* kCGMouseEventNumber: the same from press to release */, 20000 + gT.gen % 10000);
	CGEventSetIntegerValueField(e, 1 /* click state */, 1);
	CGEventSetIntegerValueField(e, 3 /* button number */, 0);
	gIc.at = p;
}
static void icMenu(void) {                         /* the right click, late */
	if (gIc.up) {
		gIc.pass = gTchTap && CGEventTapIsEnabled(gTchTap) ? 2 : 0;
		tlEvent(3);
		CGEventPost(1 /* session */, gIc.dn);
		CGEventPost(1, gIc.up);
	}
	icFree();
}
static void icEnd(void) {                          /* whatever ends the touch early: a drag never stays pressed */
	if (gIc.mode == 2 && gIc.up) {
		icMouse(gIc.up, 2, gIc.at);
		CGEventPost(1, gIc.up);
	}
	icFree();
}
static int icRest(void) {                          /* it has not begun to move */
	double dx = gT.cur[0] - gT.start[0], dy = gT.cur[1] - gT.start[1];
	return !gT.moved && dx * dx + dy * dy <= 100;
}
static int icHold(uint32_t type, CGEventRef ev) {  /* the driver's right click: 1 = held back */
	if (type != 3 || !gT.down || gT.moved || gT.multi || g27c.gen != gT.gen || !g27c.icon)
		return 0;
	double left = gT.downAt + g27.icon / 1000. - CFAbsoluteTimeGetCurrent();
	if (left <= 0.02)
		return 0;
	icFree();
	gIc.mode = 1;
	gIc.dn = (CGEventRef)CFRetain(ev);
	t27Arm(left);
	return 1;
}
static int icEvent(uint32_t type, CGEventRef ev) { /* 1 = made part of our drag */
	TchPoint s = {gT.start[0], gT.start[1]};
	if (!gIc.mode || (type != 1 && type != 2 && type != 5))
		return 0;
	if (gIc.mode == 1) {
		if (type == 2 || !gT.moved || !gIc.up)
			return 0;
		gIc.mode = 2;
		icMouse(ev, 1, s);                         /* pressed where the finger landed */
		tlEvent(1);
	} else {
		icMouse(ev, type == 2 ? 2 : 6, CGEventGetLocation(ev));
		if (type == 2)
			icFree();
	}
	return 1;
}
static int t27Stop(void) {                         /* 1 = it was still scrolling on */
	int was = g27.tick > 0;
	pkFree();                                      /* tch12 */
	icEnd();                                       /* tch9 */
	g27.tick = 0;
	g27Flick = 0;
	if (g27.begun)                                 /* the lift never came */
		t27Post(0, 0, 4, 0);
	g27.begun = 0;
	if (was)
		t27Post(0, 0, 0, 3);
	return was;
}
static void t27Fire(CFRunLoopTimerRef t, void *info) {
	if (gTh.key) {                                 /* tch11 */
		int k = gTh.key;
		gTh.key = 0;
		if (!gT.down)
			t27Keys(k, gTh.mods);                  /* tch11b: goes on: this timer may have been waiting for more */
	}
	if (gKb.want)                                  /* tch17 */
		kbCheck();
	if (gIc.mode == 1 && gT.down && icRest())      /* tch9: rested long enough */
		icMenu();
	if (g27Grow) {                                 /* tch3: the buttons are out: back to their size */
		g27Grow = 0;
		if (g27.until > 0) {
			tchAnim(0.2);
			for (int i = 0; i < 3; i++)
				t27Rest(i, 0);
			tchCommit();
		}
		return;
	}
	if (g27Flick) {                                /* 0.1 s after the lift: the driver has let go of the window */
		int how = g27Flick - 1;
		g27Flick = 0;
		t27Tile(how, 1);
		return;
	}
	if (g27.tick <= 0)
		return;
	double now = CFAbsoluteTimeGetCurrent(), dt = now - g27.tick;
	if (dt > 0.1) dt = 0.1;
	g27.tick = now;
	t27Post(g27.v[0] * dt, g27.v[1] * dt, 0, 2);
	double k = 1 - 2.0 / g27.glide * dt;           /* slows down as iOS does: 0.998 per ms (tch9: times the setting) */
	if (k < 0) k = 0;
	g27.v[0] *= k; g27.v[1] *= k;
	if (g27.v[0] * g27.v[0] + g27.v[1] * g27.v[1] < 60 * 60)
		t27Stop();
	else
		t27Arm(1 / 60.);
}
/* touch-down; 1 = this touch is for the large buttons or only stops a scroll: nothing else looks at it */
static int t27Down(double x, double y) {
	int caught = t27Stop();
	int eatL = g27.eatL, eatR = g27.eatR, open = g27.until > CFAbsoluteTimeGetCurrent();
	double until = g27.until;
	TchRect panel = g27.panel;
	memset(&g27, 0, sizeof g27);
	g27.eatL = eatL; g27.eatR = eatR;              /* a release still to come */
	g27.gen = gT.gen; g27.pick = -1;
	g27.last[0] = x; g27.last[1] = y;
	g27.live = gTl.live;
	g27.scroll = mon_pref_get_int("TouchScroll", 0, 1, 1);
	g27.flick = mon_pref_get_int("TouchFlick", 0, 1, 1);
	g27.native = mon_pref_get_int("TouchTileNative", 0, 1, 1);   /* tch14 */
	g27.buttons = mon_pref_get_int("TouchButtons", 0, 1, 1);
	g27.speed = mon_pref_get_int("TouchScrollSpeed", 50, 300, 100) / 100.;   /* tch9: % */
	g27.glide = mon_pref_get_int("TouchGlide", 0, 200, 100) / 100.;   /* 0 = no glide */
	g27.icon = mon_pref_get_int("TouchIconHold", 500, 2000, 900);   /* tch9: ms; 500 = off, the driver's own */
	g27.hold = mon_pref_get_int("TouchHold", 100, 480, 250) / 1000.;
	if (gT.disp.origin.x == 0 && gT.disp.origin.y == 0 && mon_pref_get_int("TouchEdges", 0, 1, 1))   /* tch4: the screen with the menu bar */
		g27.edge = y >= gT.disp.size.height - T27_EDGE_PT ? 1
			: y < T27_EDGE_PT ? x >= gT.disp.size.width - T27_CORNER && mon_pref_get_int("TouchEdgeCorner", 0, 1, 1) ? 4 : 2
			: x >= gT.disp.size.width - T27_EDGE_R && mon_pref_get_int("TouchEdgeRight", 0, 1, 1) ? 3 : 0;   /* 3, 4: tch20 */
	if (open && g27.live) {
		g27.panel = panel;
		g27.pick = t27Cell(x, y);
		if (g27.pick >= 0) {
			g27.until = until;
			g27.mode = T27_PICK;
			if (gT.downAt - g27o.at < 0.5 && (g27.pick || g27o.btn || !g27o.direct || tchDist(x, y, g27c.b[0]) > 0))   /* the second half of a double tap picks nothing. tch12: but twice right on the real red closes */
				g27.pick = T27_N;
			if (g27.pick < T27_N && t27Can(g27.pick)) {
				tchAnim(0.12);                     /* tch3: the one under the finger grows further */
				t27Rest(g27.pick, 1);
				tchCommit();
			}
		}
	}
	if (g27.mode != T27_PICK) {
		t27Close();
		if (gTchWin)                               /* our own window is never what the hit test finds */
			m1(gTchWin, "orderOut:", 0);
		memset(&g27c, 0, sizeof g27c);
		if (caught && g27.live)
			g27.mode = T27_CATCH;
	} else
		g27.asked = 1;
	if (!g27.live || !(g27.scroll || g27.flick || g27.buttons || g27.edge || g27.icon > 500) || !tchAXLoad())
		return g27.mode >= T27_CATCH;
	if (!gTchQ)
		gTchQ = dispatch_queue_create("org.xpssmc.touch", 0);
	T27Ctx *c = gTchQ ? (T27Ctx *)malloc(sizeof *c) : 0;
	if (c) {
		memset(c, 0, sizeof *c);
		c->gen = gT.gen;
		c->recheck = g27.mode == T27_PICK;
		c->edge = c->recheck || g27.edge > 2 ? 0 : g27.edge;
		double mx = x - gT.disp.size.width / 2;
		c->mid = c->edge == 2 && mx > -150 && mx < 150 && mon_pref_get_int("TouchEdgeTop", 0, 1, 1);   /* tch20 */
		c->note = mon_pref_get_int("TouchNotifications", 0, 1, 1);
		c->split = !c->recheck && mon_pref_get_int("TouchSplitView", 0, 1, 1);
		c->win.origin.x = x; c->win.origin.y = y; c->only = g27.pick;
		c->vt = mon_pref_get_int("TouchVacuumTube", 0, 1, 1);   /* tch15 */
		c->cat = mon_pref_get_int("TouchCatalyst", 0, 1, 1);    /* tch18 */
		c->menu = mon_pref_get_int("TouchMenuScroll", 0, 1, 1); /* tch19 */
		dispatch_async_f(gTchQ, c, t27Look);
	}
	return g27.mode >= T27_CATCH;
}
static void t27Vel(double *vx, double *vy) {       /* points per second over the last 0.1 s; 0 when the finger had stopped */
	double now = CFAbsoluteTimeGetCurrent();
	*vx = *vy = 0;
	if (g27.ns < 2)
		return;
	int n = g27.ns, a = n - 1, z = (n - 1) % 8;
	while (a > 0 && a > n - 8 && now - g27.s[(a - 1) % 8].t < 0.1)
		a--;
	a %= 8;
	double dt = g27.s[z].t - g27.s[a].t;
	if (now - g27.s[z].t > 0.06 || dt < 0.008)
		return;
	*vx = (g27.s[z].x - g27.s[a].x) / dt;
	*vy = (g27.s[z].y - g27.s[a].y) / dt;
}
/* tch11: a tap with three fingers. 1 = Look Up, through macOS's own shortcut (Control-Command-D): the word under the pointer, so
   the pointer goes to the middle of the three first. Only on text of the app in front; elsewhere the shortcut would only beep.
   2 = the on-screen keyboard (tch17: directly, else the Accessibility shortcut, Option-Command-F5). Swipes with three fingers
   move and stay macOS's own. */
static CGEventRef gThMove; static int gThMoveGen;  /* the pointer move of the newest touch, to be sent once more */
typedef struct { int gen, key, why; unsigned long mods; double x, y; } Th3Job;
static void th3Frame(int n) {                      /* every report while fingers are down */
	double w = gT.disp.size.width, h = gT.disp.size.height, sx = 0, sy = 0, vx = 0, vy = 0, ox = 0, oy = 0;
	if (gTh.gen != gT.gen) {
		memset(&gTh, 0, sizeof gTh);
		gTh.gen = gT.gen;
	}
	for (int i = 0; i < TCH_SLOTS; i++) {
		if (!gTchSlot[i].parent || !gTchSlot[i].tip)
			continue;
		double x = gT.disp.origin.x + gTchSlot[i].x * w, y = gT.disp.origin.y + gTchSlot[i].y * h;
		sx += x; sy += y;
		vx = x - ox; vy = y - oy;                  /* tch20: between the two of them */
		ox = x; oy = y;
		if (!(gTh.has >> i & 1)) {
			gTh.has |= 1 << i;
			gTh.s[i][0] = x; gTh.s[i][1] = y;
		}
		double dx = x - gTh.s[i][0], dy = y - gTh.s[i][1], d = __builtin_sqrt(dx * dx + dy * dy);
		if (d > gTh.peak) gTh.peak = d;
	}
	if (n == 2 && gTh.n <= 2) {                    /* tch20: how far they have turned (radians, clockwise) */
		double a = __builtin_sqrt((vx * vx + vy * vy) * (gTh.v[0] * gTh.v[0] + gTh.v[1] * gTh.v[1]));
		if (a > 2500)
			gTh.turn += (gTh.v[0] * vy - gTh.v[1] * vx) / a;
		gTh.v[0] = vx; gTh.v[1] = vy;
	}
	if (n > gTh.n) {
		gTh.n = n;
		gTh.x = sx / n; gTh.y = sy / n;
	}
}
static void th3Go(void *ctx) {
	Th3Job *j = (Th3Job *)ctx;
	if (j->gen == gT.gen)
		gTl.why = j->why;                          /* tch13: for the log */
	if (j->gen == gT.gen && !gT.down && j->key && gThMove) {
		TchPoint p = {j->x, j->y};
		CGEventSetLocation(gThMove, p);
		CGEventPost(0, gThMove);
		gTh.key = j->key; gTh.mods = j->mods;
		tlAct(8);
		t27Arm(0.06);                              /* the pointer is there first */
	}
	free(j);
}
static void th3Look(void *ctx) {                   /* touch queue: is it text, of the app in front? The text itself is never read */
	static const char *const text[] = {"AXStaticText", "AXTextArea", "AXTextField", "AXTextView", "AXHeading", 0};
	Th3Job *j = (Th3Job *)ctx;
	AXRef e = 0, f;
	int a = 0, b = -1, on = 0;
	char role[48], sub[48];
	if (pAXAt(gAXSys, (float)j->x, (float)j->y, &e) == 0 && e) {
		tchStr(e, kRole, role, sizeof role);
		tchStr(e, kSubrole, sub, sizeof sub);
		f = t27Attr(gAXSys, "AXFocusedApplication");
		if (f && pAXPid && pAXPid(e, &a) == 0 && pAXPid(f, &b) == 0)
			on = a == b && a != getpid() && t27In(role, text) && strcmp(sub, "AXSecureTextField");
		j->why = !t27In(role, text) ? 3 : a != b ? 4 : 0;
		if (f) CFRelease(f);
		CFRelease(e);
	}
	if (on && (t27Set("TrackpadThreeFingerTapGesture", "com.apple.AppleMultitouchTrackpad") == 1   /* macOS then does it by itself */
		|| symHotKey(70, &j->key, &j->mods) == 0)) {
		on = 0;
		j->why = 5;
	}
	if (!on)
		j->key = 0;
	dispatch_async_f(&_dispatch_main_q, j, th3Go);
}
/* tch17: the on-screen keyboard, switched as macOS's own Input menu does it. The shortcut alone opens Apple's list of features
   unless the keyboard is the only one ticked there. Private functions: all looked up, and where one is missing, or macOS doesn't
   take the change, the shortcut does it as before */
static int kbUA(int set) {                         /* -1 = is it on? 0 / 1 = off / on; -2 = not here */
	static int (*is)(void), (*dwell)(void), looked;
	static void (*to)(int, int, int, int);
	if (!looked) {
		looked = 1;
		void *h = dlopen("/System/Library/PrivateFrameworks/UniversalAccess.framework/Versions/A/UniversalAccess", 1);
		if (h) {
			is = (int (*)(void))dlsym(h, "UAVirtualKeyboardIsEnabled");   /* sym-ok: NULL-tested below */
			dwell = (int (*)(void))dlsym(h, "UADwellIsEnabled");          /* sym-ok: NULL-tested below */
			to = (void (*)(int, int, int, int))dlsym(h, "UAVirtualKeyboardSetEnabled");   /* sym-ok: NULL-tested below */
		}
	}
	if (!is || !dwell || !to)
		return -2;
	if (set >= 0)
		to(set, (dwell() & 0xff) != 0, 1, 1);      /* Dwell stays as it is */
	return (is() & 0xff) != 0;
}
static void kbAsked(void *ctx) {                   /* main thread */
	gKb.want = (int)(long)ctx;
	if (gKb.want)
		t27Arm(0.6);
	else {
		gKb.no = 1;
		t27Keys(gKb.key, gKb.mods);
	}
}
static void kbJob(void *ctx) {                     /* touch queue: macOS may take a moment */
	int on = kbUA(-1);
	if (on >= 0)
		kbUA(!on);
	dispatch_async_f(&_dispatch_main_q, (void *)(long)(on < 0 ? 0 : 1 + !on), kbAsked);
}
static void kbCheck(void) {                        /* 0.6 s later: did macOS take it? */
	int want = gKb.want - 1, is = kbUA(-1);
	gKb.want = 0;
	syslog(LOGN, "XPSSMC: touch assist: on-screen keyboard: asked for %d, macOS says %d", want, is);
	if (is == want)
		return;
	gKb.no = 1;
	if (!gT.down)
		t27Keys(gKb.key, gKb.mods);
}
/* tch20: Photos has no turning gesture (Apple's list for it names none): its own Rotate shortcuts, a quarter turn each */
static void th2Go(void *ctx) {                     /* touch queue */
	int pid = 0, n = (int)((long)ctx & 7) - 2;
	AXRef f = t27Attr(gAXSys, "AXFocusedApplication");
	if (f && pAXPid && pAXPid(f, &pid) == 0 && t27App(pid, "Photos", 7)) {
		tlGo((int)((long)ctx >> 3), 7, 0);
		for (int i = 0; i < (n < 0 ? -n : n); i++)
			t27Keys(15 /* R */, n > 0 ? 0x180000 : 0x100000);
	}
	if (f) CFRelease(f);
}
static void th3Lift(void) {
	double t = gTh.turn < 0 ? -gTh.turn : gTh.turn;
	if (gTl.live && gTh.gen == gT.gen && gTh.n == 2 && t > 0.6 && tchAXLoad() && gTchQ && mon_pref_get_int("TouchPhotosRotate", 0, 1, 1))
		dispatch_async_f(gTchQ, (void *)((long)gT.gen << 3 | ((t > 2.36 ? 2 : 1) * (gTh.turn < 0 ? -1 : 1) + 2)), th2Go);
	int what = mon_pref_get_int("TouchThreeTap", 0, 2, 1);
	if (gTh.gen == gT.gen && gTh.n == 3) {         /* tch13: why nothing came of it */
		gTl.far3 = 1 + (int)(gTh.peak > 999 ? 999 : gTh.peak);
		gTl.why = !what ? 5 : gTh.peak > TH3_MOVE ? 1 : gT.liftAt - gT.downAt > TH3_TIME ? 2 : 0;
	}
	if (!what || !gTl.live || gTh.gen != gT.gen || gTh.n != 3 || gTh.peak > TH3_MOVE || gT.liftAt - gT.downAt > TH3_TIME)
		return;
	if (what == 2) {
		int key = 96;                              /* F5, unless chosen otherwise in Keyboard Shortcuts */
		unsigned long mods = 0x980000;
		if (symHotKey(162, &key, &mods) != 0) {
			tlAct(9);
			double now = CFAbsoluteTimeGetCurrent();
			if (now - gKb.at >= 0 && now - gKb.at < 1.0)   /* the last one is still under way */
				return;
			gKb.key = key; gKb.mods = mods; gKb.at = now;
			if (!gKb.no && gTchQ && mon_pref_get_int("TouchKeyboardDirect", 0, 1, 1))
				dispatch_async_f(gTchQ, 0, kbJob);
			else
				t27Keys(key, mods);
		}
		return;
	}
	Th3Job *j = tchAXLoad() && gTchQ ? (Th3Job *)malloc(sizeof *j) : 0;
	if (!j)
		return;
	j->gen = gT.gen; j->key = 2 /* D */; j->mods = 0x140000;
	j->x = gTh.x; j->y = gTh.y; j->why = 3;
	dispatch_async_f(gTchQ, j, th3Look);
}
/* tch10: the app under the finger has not answered yet (it is slow, often just after a start or a wake), but the swipe plainly
   goes up or down: then it scrolls. Nothing in the answer could make a sideways swipe safe, so those still wait. */
static int t27Blind(void) {
	double dx = gT.cur[0] - gT.start[0], dy = gT.cur[1] - gT.start[1];
	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	return !g27Home && g27.mode == T27_WAIT && g27c.gen != gT.gen && g27.live && g27.scroll && (!g27.edge || g27.edge == 3) && !g27.pressed && !gT.multi
		&& g27.restUntil > 0 && g27.restUntil - gT.downAt <= g27.hold && dy > 24 && dy >= 2 * dx;
}
static void t27Begin(double x, double y, int lock) {
	g27.mode = T27_SCROLL;
	g27.lock = lock;
	g27.at[0] = gT.start[0]; g27.at[1] = gT.start[1];
	g27.last[0] = x; g27.last[1] = y;              /* starts here, without a jump */
	gT.moved = 1;
	tlAct(4);
	tchOverlayHide(0.1);
}
static void t27Move(double x, double y) {
	double now = CFAbsoluteTimeGetCurrent(), dx = x - gT.start[0], dy = y - gT.start[1], d = __builtin_sqrt(dx * dx + dy * dy);
	int i = g27.ns++ % 8;
	g27.s[i].t = now; g27.s[i].x = x; g27.s[i].y = y;
	if (gT.multi) {                                /* two fingers: the driver's own gestures */
		icEnd();                                   /* tch9: it never sends the release then */
		if (g27.mode == T27_SCROLL && g27.begun)
			t27Post(0, 0, 4, 0);
		if (g27.mode != T27_PICK)
			g27.mode = T27_LEAVE;
		g27.begun = 0;
		t27Close();
		return;
	}
	if (d > 4 && !g27.restUntil)
		g27.restUntil = now;                       /* how long it rested before it moved */
	if (d > 10 && g27.until > 0 && g27.mode != T27_PICK)
		t27Close();
	double in = g27.edge == 1 ? -dy : g27.edge == 3 ? -dx : dy, by = g27.edge == 3 ? dy : dx;   /* tch4: how far in from the edge */
	int now2 = g27c.gen == gT.gen && g27c.seen, flat = g27.edge == 1 || g27.edge == 2;
	double k = flat ? 0.6 : 1;                     /* tch20: from the bottom and the top it may slant */
	if (flat && in > 24 && g27c.gen != gT.gen && g27Was[g27.edge].edge && g27.mode == T27_WAIT) {   /* tch20: a slow app: as the last time */
		g27c.gen = gT.gen;
		g27c.seen = g27c.note = g27c.fixed = g27c.scroll = 0;
		g27c.edge = g27Was[g27.edge].edge; g27c.key = g27Was[g27.edge].key; g27c.mods = g27Was[g27.edge].mods;
	}
	if ((g27.mode == T27_WAIT || g27.mode == T27_CATCH) && d > 10 && g27.edge && g27.live && !g27.pressed
		&& (g27.edge > 2 || (g27c.gen == gT.gen && g27c.edge)) && in > k * by && in > -k * by && g27.restUntil - gT.downAt <= g27.hold) {
		g27.mode = T27_EDGE;                       /* the driver's press is held back, as for a scroll */
		gT.moved = 1;
		tlAct(4);                                  /* "scroll" in the touch log, with edge=top or bottom beside it */
		tchOverlayHide(0.1);
	}
	if ((g27.mode == T27_WAIT || g27.mode == T27_CATCH) && d > 10 && now2 && g27c.note && g27.live && !g27.pressed && dx > dy && dx > -dy) {   /* tch20 */
		g27.mode = T27_EDGE;
		g27.note = 1;
		g27.at[0] = gT.start[0]; g27.at[1] = gT.start[1];
		gT.moved = 1;
		tlAct(4);
		tchOverlayHide(0.1);
	}
	if ((g27.mode == T27_WAIT || g27.mode == T27_CATCH) && d > 10 && now2 && g27c.split && !g27c.fixed && g27.live && !g27.pressed && !g27.edge && (dx > dy ? dx > -dy : -dx > dy)) {
		g27.mode = T27_LEAVE;                      /* tch21: a drag; its press goes onto the divider */
		g27.split = 1;
		tlGo(gT.gen, 8, 0);
	}
	if (g27.mode == T27_EDGE) {
		if (!g27.note && in >= T27_EDGE_GO && !g27.edged) {
			g27.edged = 1;
			t27EdgeGo();
		}
		return;
	}
	if ((g27.mode == T27_WAIT || g27.mode == T27_CATCH) && d > 10) {   /* also a swipe that begins while the last one glides */
		if (!g27.live || !g27.scroll || g27.pressed || g27.restUntil - gT.downAt > g27.hold)
			g27.mode = T27_LEAVE;
		else if (g27c.gen == gT.gen)
			g27.mode = g27c.seen && g27c.scroll && !g27c.fixed ? T27_SCROLL : T27_LEAVE;
		if (g27.mode == T27_SCROLL) {
			double ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
			t27Begin(x, y, g27c.rows ? 1 : ay >= 2 * ax ? 1 : ax >= 2 * ay ? 2 : 0);   /* mail and file lists: never sideways, that could be "swipe to delete" */
			return;
		}
		if (now - gT.downAt > 0.12 && t27Blind()) {
			t27Begin(x, y, 1);
			return;
		}
	}
	if (g27.mode == T27_SCROLL) {
		double sx = g27.lock == 1 ? 0 : x - g27.last[0], sy = g27.lock == 2 ? 0 : y - g27.last[1];
		g27.last[0] = x; g27.last[1] = y;
		if (!g27.begun) {
			t27Post(0, 0, 1, 0);
			g27.begun = 1;
		}
		t27Post(sx * g27.speed, sy * g27.speed, 2, 0);
	}
}
static void t27Lift(void) {
	if (gIc.mode == 1 && !gT.moved)                /* tch9 */
		icMenu();
	if (g27.mode == T27_PICK && g27.until > 0 && g27.pick >= 0 && g27.pick < T27_N && t27Can(g27.pick)) {   /* tch3: back, should no click follow */
		tchAnim(0.15);
		t27Rest(g27.pick, 0);
		tchCommit();
	}
	double vx, vy;
	t27Vel(&vx, &vy);
	if (g27.mode == T27_WAIT && !gT.multi) {       /* tch10: over before or just as the answer came: it still glides */
		if (t27Blind())
			t27Begin(gT.cur[0], gT.cur[1], 1);
		else if (g27c.gen == gT.gen)
			t27Move(gT.cur[0], gT.cur[1]);
	}
	double fy = g27.edge == 1 ? -vy : g27.edge == 3 ? -vx : vy, far = g27.edge == 1 ? gT.start[1] - gT.cur[1] : g27.edge == 3 ? gT.start[0] - gT.cur[0] : gT.cur[1] - gT.start[1];
	if (g27.mode == T27_EDGE && !g27.note && !g27.edged && !gT.multi && far > 15 && fy > 200) {   /* tch20: a short flick will do */
		g27.edged = 1;
		t27EdgeGo();
	}
	if (g27.note && !gT.multi && gTchQ && (gT.cur[0] - gT.start[0] > 60 || vx > 500)) {   /* tch20: far enough, or flicked */
		tlGo(gT.gen, 6, 0);
		dispatch_async_f(gTchQ, (void *)(long)gT.gen, t27NoteJob);
	}
	if (g27.mode == T27_SCROLL && !g27.begun && !gT.multi) {
		t27Post(0, 0, 1, 0);
		g27.begun = 1;
	}
	if (g27.mode == T27_SCROLL && g27.begun) {
		t27Post(0, 0, 4, 0);
		g27.begun = 0;
		if (g27.lock == 1) vx = 0;
		if (g27.lock == 2) vy = 0;
		double v = __builtin_sqrt(vx * vx + vy * vy);
		if (v > 120 && g27.glide > 0) {
			double m = v > 6000 ? 6000 / v : 1;
			g27.v[0] = vx * m * g27.speed; g27.v[1] = vy * m * g27.speed;
			g27.frac[0] = g27.frac[1] = 0;
			g27.tick = CFAbsoluteTimeGetCurrent();
			t27Post(0, 0, 0, 1);
			t27Arm(1 / 60.);
		}
	} else if (g27.mode == T27_LEAVE && g27.flick && gT.moved && !gT.multi && g27c.gen == gT.gen && g27c.title) {
		double ax = vx < 0 ? -vx : vx, ay = vy < 0 ? -vy : vy;
		if (ax > 900 && ax > 2 * ay) {
			g27Flick = vx < 0 ? 1 : 2;
			tlAct(5);
			t27Arm(0.1);
		} else if (g27OldN) {                      /* tch4: put down somewhere: its old size, if we had made it a half */
			g27Flick = 4;
			t27Arm(0.1);
		}
	}
}
/* near the finger; while it scrolls, a late copy of a fast finger may trail the driver's event */
static int t27Near(TchPoint p) {
	double vx = 0, vy = 0, dx = p.x - gT.cur[0], dy = p.y - gT.cur[1];
	if ((g27.mode == T27_SCROLL || g27.mode == T27_EDGE || gIc.mode == 2) && gT.down)
		t27Vel(&vx, &vy);
	double r = 48 + __builtin_sqrt(vx * vx + vy * vy) * 0.05;
	return dx * dx + dy * dy < (r > 200 ? 200.0 * 200.0 : r * r);
}
/* the tap, for each event of the finger (already matched to it). 1 = held back, 2 = moved to *p, 0 = not ours */
static int t27Event(uint32_t type, TchPoint *p) {
	int l = type == 1, r = type == 3;
	if (!l && !r)
		return 0;
	int after = !gT.down;
	if (r && !after && !gT.multi && g27c.gen == gT.gen && g27c.note) {   /* tch20: no right click: the pointer stays, and with it the buttons */
		g27.eatR = 1;
		return 1;
	}
	if (l && !after && t27Blind())                 /* tch10: the driver's press is here before the answer */
		t27Begin(gT.cur[0], gT.cur[1], 1);
	if (g27.mode == T27_PICK) {
		if (after && l) {
			int i = g27.pick;
			tlAct(6);
			gTl.pick = 1 + (i == T27_N && gT.downAt - g27o.at < 0.5 ? t27Cell(gT.cur[0], gT.cur[1]) : i);
			gTl.pick = gTl.pick < 1 || gTl.pick > T27_N + 1 ? T27_N + 1 : gTl.pick;
			gTl.got = gT.downAt - g27o.at < 0.5 && i == T27_N ? 4 : 0;
			if (i == T27_N && gT.downAt - g27o.at >= 0.5)   /* a dimmed one: start again */
				t27Close();
			if (i < T27_N && !t27Can(i)) {         /* tch16: not offered: nothing happens, the others stay */
				gTl.got = 3;
				g27.eatL = 1;
				return 1;
			}
			if (i < T27_N && g27.asked == 1 && !gT.moved && t27Cell(gT.cur[0], gT.cur[1]) == i) {   /* tch12 */
				gPk.gen = gT.gen; gPk.i = i;
				g27.wait = 1;                      /* tchTap keeps the press */
			}
			if (i < T27_N && g27.asked == 2 && !gT.moved && t27Cell(gT.cur[0], gT.cur[1]) == i) {
				t27Close();
				gTl.got = t27Can(i) ? 1 : 3;
				if (i < 3 && t27Can(i)) {        /* the click goes to the real button */
					p->x = g27c.b[i].origin.x + g27c.b[i].size.width / 2;
					p->y = g27c.b[i].origin.y + g27c.b[i].size.height / 2;
					return 2;
				}
				if (i > 2)
					t27Tile(i - 3, 0);
			}
		}
	} else if (g27.mode != T27_SCROLL && g27.mode != T27_EDGE && g27.mode != T27_CATCH && !(g27.until > 0)) {
		if (!g27.pressed) g27.pressAt = CFAbsoluteTimeGetCurrent();
		g27.pressed = 1;                           /* tch6: a right click, too: no scrolling once its menu is open */
		return 0;
	} else if (g27.mode == T27_WAIT)
		tlAct(6);
	else if (after && CFAbsoluteTimeGetCurrent() - gT.liftAt > 0.2)   /* the driver's click comes sooner: this is the trackpad's */
		return 0;
	else if (g27.mode == T27_CATCH && !gT.moved)
		tlAct(7);                                  /* tch9: the tap that stopped a glide: not a lost one */
	if (l) g27.eatL = 1; else g27.eatR = 1;
	return 1;
}
