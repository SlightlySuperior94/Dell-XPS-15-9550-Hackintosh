/* rddrag.h (30 Dec 2026): rows that are dragged into order, for the panes' menu bar readings (AspireSMC, XPSSMC, E6230).
   Owner, 30 Dec.
   Include it after ui_native.h and ui_anim.h. Plain C on the Objective-C runtime, 10.4 to 26; every call is 10.0-10.4.
   No timers and no dragging pasteboard: the row under the pointer follows it, the others step aside.

   Before including:  #define RDD_ADD / RDD_DONE    the pane's class helpers (Tiger has no runtime API)
   Use:
     rddClass(k, made)                   once, where the pane registers its classes: k = the pane's new NSView class with a
                                         name of its own (panes share System Preferences' process), or the one that is
                                         there already with made = 1
     rddBegin(n, shown, on, drop, menuTarget, menuUp, menuDown)   a new list; then for each row, top to bottom:
     id row = rddRow(view, r, frame)     a flipped view; put the row's native controls in it (its own coordinates) ...
     rddCtl(r, control)                  ... and name each control that keeps its clicks (at most RDD_CTL)
     rddState(shown, on)                 after every change: rows 0..shown-1 are in the menu bar; on 0: nothing drags
     drop(from, to)                      the pane's: save the order and fill the rows again. Rows never change place for
                                         good: a row is a slot, the pane puts the reading of that slot in it.
     rddSlide(old)                       after filling: old[r] = the slot the reading now in slot r had before (or -1);
                                         each row glides from there to its slot
   A right-click (or VoiceOver's menu) offers Move Up and Move Down; the item's tag is the row. */
#ifndef RDDRAG_H
#define RDDRAG_H
#define RDD_MAX 16
#define RDD_CTL 4
#define RDD_GRIP 26                                /* the grip's room at the row's right end */
static struct {
	int n, shown, on;                              /* rows; those in the menu bar; can they be dragged */
	id row[RDD_MAX], ctl[RDD_MAX][RDD_CTL];
	NSRect slot[RDD_MAX];
	int from, to, moving;                          /* the row held (-1: none), where it would land, past the first 3 points */
	CGFloat grab, y0;                              /* pointer to row top; pointer at the press */
	CGFloat dropY;                                 /* where the row was let go (rddSlide starts there) */
	int dropTo, dropFrom;
	void (*drop)(int from, int to);
	id target;
	SEL up, down;
} gRdd = {.from = -1, .dropTo = -1};

static int rddIndex(id v) {
	for (int r = 0; r < gRdd.n; r++)
		if (gRdd.row[r] == v)
			return r;
	return -1;
}
static id rddInk(CGFloat a) {                      /* the text colour, thinned: right in Dark Mode and with more contrast */
	return ((id (*)(id, SEL, CGFloat))objc_msgSend)(ui_m0(UI_C("NSColor"), "controlTextColor"), UI_S("colorWithAlphaComponent:"), a);
}
static void rddPt(id p, const char *s, CGFloat x, CGFloat y) { ((void (*)(id, SEL, NSPoint))objc_msgSend)(p, UI_S(s), (NSPoint){x, y}); }
static void rddArc(id p, CGFloat x0, CGFloat y0, CGFloat x1, CGFloat y1, CGFloat rad) {
	((void (*)(id, SEL, NSPoint, NSPoint, CGFloat))objc_msgSend)(p, UI_S("appendBezierPathWithArcFromPoint:toPoint:radius:"),
		(NSPoint){x0, y0}, (NSPoint){x1, y1}, rad);
}
static void rddWidth(id p, CGFloat w) { ((void (*)(id, SEL, CGFloat))objc_msgSend)(p, UI_S("setLineWidth:"), w); }
static void rddDraw(id self, SEL _cmd, NSRect dirty) {
	int r = rddIndex(self);
	if (r < 0)
		return;
	NSRect b = ui_rect(self, "bounds");
	CGFloat W = b.size.width, H = b.size.height, m = H / 2;
	int held = gRdd.moving && gRdd.from == r;
	id B = UI_C("NSBezierPath"), p;
	if (held) {                                    /* lifted: a plate of its own over the rows */
		CGFloat l = 0.5, t = 0.5, rt = W - 0.5, bt = H - 0.5, rad = 5;
		p = ui_m0(B, "bezierPath");
		rddPt(p, "moveToPoint:", W / 2, t);
		rddArc(p, rt, t, rt, bt, rad);
		rddArc(p, rt, bt, l, bt, rad);
		rddArc(p, l, bt, l, t, rad);
		rddArc(p, l, t, rt, t, rad);
		ui_m0(p, "closePath");
		ui_m0(ui_m0(UI_C("NSColor"), "controlBackgroundColor"), "set");
		ui_m0(p, "fill");
		ui_m0(rddInk(0.30), "set");
		rddWidth(p, 1.0);
		ui_m0(p, "stroke");
	} else if (r < gRdd.n - 1) {                   /* a hairline under each row; whole under the last reading shown */
		int edge = r == gRdd.shown - 1;
		p = ui_m0(B, "bezierPath");
		rddWidth(p, 1.0);
		rddPt(p, "moveToPoint:", edge ? 0 : 28, H - 0.5);
		rddPt(p, "lineToPoint:", W, H - 0.5);
		ui_m0(rddInk(edge ? 0.28 : 0.10), "set");
		ui_m0(p, "stroke");
	}
	p = ui_m0(B, "bezierPath");                    /* the grip */
	rddWidth(p, 1.0);
	CGFloat gx = W - 19, gy = (CGFloat)(int)m + 0.5;
	for (int i = -1; i <= 1; i++) {
		rddPt(p, "moveToPoint:", gx, gy + i * 3);
		rddPt(p, "lineToPoint:", gx + 11, gy + i * 3);
	}
	ui_m0(rddInk(!gRdd.on ? 0.15 : held ? 0.75 : 0.42), "set");
	ui_m0(p, "stroke");
}
static signed char rddYes(id self, SEL _cmd) { return 1; }
static signed char rddFirst(id self, SEL _cmd, id ev) { return 1; }
static signed char rddHidden(id v) { return ((BOOL (*)(id, SEL))objc_msgSend)(v, UI_S("isHidden")); }   /* sel-ok: views only (NSView isHidden 10.3) */
static id rddHit(id self, SEL _cmd, NSPoint p) {   /* the row takes every press that isn't on one of its controls */
	NSRect f = ui_rect(self, "frame");
	int r = rddIndex(self);
	p.x -= f.origin.x;                             /* row and list are both flipped */
	p.y -= f.origin.y;
	if (r < 0 || p.x < 0 || p.y < 0 || p.x >= f.size.width || p.y >= f.size.height)
		return 0;
	for (int i = 0; i < RDD_CTL; i++) {
		id c = gRdd.ctl[r][i];
		if (!c || rddHidden(c))
			continue;
		id h = ((id (*)(id, SEL, NSPoint))objc_msgSend)(c, UI_S("hitTest:"), p);
		if (h)
			return h;
	}
	return self;
}
static CGFloat rddY(id self, id ev) {              /* the pointer in the list */
	NSPoint p = ((NSPoint (*)(id, SEL))objc_msgSend)(ev, UI_S("locationInWindow"));
	return ((NSPoint (*)(id, SEL, NSPoint, id))objc_msgSend)(ui_m0(self, "superview"), UI_S("convertPoint:fromView:"), p, (id)0).y;
}
static void rddDirty(id v) { ((void (*)(id, SEL, BOOL))objc_msgSend)(v, UI_S("setNeedsDisplay:"), (BOOL)1); }
static void rddPress(id self, CGFloat y) {
	int r = rddIndex(self);
	if (r < 0 || !gRdd.on)
		return;
	gRdd.from = gRdd.to = r;
	gRdd.moving = 0;
	gRdd.y0 = y;
	gRdd.grab = gRdd.y0 - gRdd.slot[r].origin.y;
}
static int rddAside(int r, int from, int to) {     /* the rows between the held one's slot and its landing place step aside */
	return r > from && r <= to ? r - 1 : r < from && r >= to ? r + 1 : r;
}
static void rddSet(id v, NSRect f) {              /* there at once: a plain setFrame: doesn't end a glide that is still going */
	id ac = UI_C("NSAnimationContext");            /* 10.5 */
	if (ac && ui_responds(v, "animator")) {
		ui_m0(ac, "beginGrouping");
		((void (*)(id, SEL, double))objc_msgSend)(ui_m0(ac, "currentContext"), UI_S("setDuration:"), 0.0);
		((void (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(v, "animator"), UI_S("setFrame:"), f);
		ui_m0(ac, "endGrouping");
	}
	ui_setFrame(v, f);
}
static void rddPlace(void) {
	int g = uiAnimBegin();
	for (int r = 0; r < gRdd.n; r++)
		if (r != gRdd.from)
			uiAnimFrame(gRdd.row[r], gRdd.slot[rddAside(r, gRdd.from, gRdd.to)], g);
	uiAnimEnd(g);
}
/* tchsw1: the list scrolls along when the held row reaches the edge of what shows (a list taller than its window) */
static void rddFollow(id self, NSRect f) {
	id cv = ui_m0(ui_m0(self, "superview"), "superview"), sv = cv ? ui_m0(cv, "superview") : 0;   /* list, clip view, scroll view */
	if (!sv || !ui_responds(cv, "scrollToPoint:") || !ui_responds(sv, "reflectScrolledClipView:"))
		return;
	NSRect b = ui_rect(cv, "bounds");
	CGFloat up = b.origin.y - f.origin.y, dn = f.origin.y + f.size.height - b.origin.y - b.size.height;
	if (b.size.height < 2 * f.size.height || (up <= 0 && dn <= 0))
		return;
	b.origin.y += up > 0 ? -(up < 12 ? up : 12) : dn < 12 ? dn : 12;
	((void (*)(id, SEL, NSPoint))objc_msgSend)(cv, UI_S("scrollToPoint:"), b.origin);
	ui_m1(sv, "reflectScrolledClipView:", cv);
}
static void rddDown(id self, SEL _cmd, id ev) { rddPress(self, rddY(self, ev)); }
static void rddPull(id self, CGFloat y) {
	int r = gRdd.from;
	if (r < 0 || gRdd.row[r] != self)
		return;
	CGFloat d = y - gRdd.y0, h = gRdd.slot[r].size.height;
	if (!gRdd.moving) {
		if (d < 3 && d > -3)
			return;
		gRdd.moving = 1;
		((void (*)(id, SEL, id, long, id))objc_msgSend)(ui_m0(self, "superview"), UI_S("addSubview:positioned:relativeTo:"),
			self, 1L, (id)0);                      /* NSWindowAbove: over the others */
		rddSet(self, gRdd.slot[r]);
		rddDirty(self);
	}
	CGFloat top = gRdd.slot[0].origin.y, end = gRdd.slot[gRdd.n - 1].origin.y;
	NSRect f = gRdd.slot[r];
	f.origin.y = y - gRdd.grab;
	if (f.origin.y < top - 4) f.origin.y = top - 4;
	if (f.origin.y > end + 4) f.origin.y = end + 4;
	ui_setFrame(self, f);
	rddFollow(self, f);
	int to = (int)((f.origin.y - top) / h + (CGFloat)0.5);
	if (to < 0) to = 0;
	if (to > gRdd.n - 1) to = gRdd.n - 1;
	if (to != gRdd.to) {
		gRdd.to = to;
		rddPlace();
	}
}
static void rddDragged(id self, SEL _cmd, id ev) { rddPull(self, rddY(self, ev)); }
static void rddUp(id self, SEL _cmd, id ev) {
	int from = gRdd.from, to = gRdd.to;
	if (from < 0 || gRdd.row[from] != self)
		return;
	if (gRdd.moving) {
		gRdd.dropY = ui_rect(self, "frame").origin.y;
		gRdd.moving = 0;
		for (int r = 0; r < gRdd.n; r++)           /* every row back in its slot: the pane fills them in the new order */
			rddSet(gRdd.row[r], gRdd.slot[r]);
		gRdd.from = -1;
		gRdd.dropTo = to;
		gRdd.dropFrom = from;
		if (gRdd.drop)
			gRdd.drop(from, to);
		gRdd.dropTo = -1;
		for (int r = 0; r < gRdd.n; r++)
			rddDirty(gRdd.row[r]);
	}
	gRdd.from = -1;
}
/* Each row starts where its reading was last seen (after a drop: where it was let go, or had stepped aside to) and glides
   to its slot. */
__attribute__((unused)) static void rddSlide(const int *old) {
	int dropped = gRdd.dropTo >= 0;
	for (int r = 0; r < gRdd.n; r++) {
		NSRect f = gRdd.slot[r];
		if (old[r] < 0 || old[r] >= gRdd.n)
			continue;
		f.origin.y = !dropped ? gRdd.slot[old[r]].origin.y : old[r] == gRdd.dropFrom ? gRdd.dropY :
			gRdd.slot[rddAside(old[r], gRdd.dropFrom, gRdd.dropTo)].origin.y;
		rddSet(gRdd.row[r], f);
	}
	int g = uiAnimBegin();
	for (int r = 0; r < gRdd.n; r++)
		uiAnimFrame(gRdd.row[r], gRdd.slot[r], g);
	uiAnimEnd(g);
}
static void rddItem(id menu, const char *title, SEL act, long tag) {
	CFStringRef t = CFStringCreateWithCString(0, title, kCFStringEncodingUTF8), e = CFStringCreateWithCString(0, "", kCFStringEncodingUTF8);
	id it = ((id (*)(id, SEL, id, SEL, id))objc_msgSend)(menu, UI_S("addItemWithTitle:action:keyEquivalent:"), (id)t, act, (id)e);
	ui_m1(it, "setTarget:", gRdd.target);          /* sel-ok: an NSMenuItem (10.0) */
	((void (*)(id, SEL, long))objc_msgSend)(it, UI_S("setTag:"), tag);   /* sel-ok: an NSMenuItem (10.0) */
	if (t) CFRelease(t);
	if (e) CFRelease(e);
}
static id rddMenu(id self, SEL _cmd, id ev) {
	int r = rddIndex(self);
	if (r < 0 || !gRdd.on || r >= gRdd.shown || gRdd.shown < 2)
		return 0;
	id m = ui_m0(ui_m0(ui_m0(UI_C("NSMenu"), "alloc"), "init"), "autorelease");
	if (r > 0)
		rddItem(m, "Move Up", gRdd.up, r);
	if (r < gRdd.shown - 1)
		rddItem(m, "Move Down", gRdd.down, r);
	return m;
}
__attribute__((unused)) static void rddBegin(int n, int shown, int on, void (*drop)(int, int), id target, SEL up, SEL down) {
	memset(&gRdd, 0, sizeof gRdd);
	gRdd.n = n > RDD_MAX ? RDD_MAX : n;
	gRdd.shown = shown;
	gRdd.on = on;
	gRdd.from = gRdd.dropTo = -1;
	gRdd.drop = drop;
	gRdd.target = target;
	gRdd.up = up;
	gRdd.down = down;
}
static Class gRddK;
__attribute__((unused)) static id rddRow(id view, int r, NSRect f) {   /* the view keeps it; the pane drops the list with its sheet */
	id v = ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0((id)gRddK, "alloc"), UI_S("initWithFrame:"), f);
	if (!v || r < 0 || r >= RDD_MAX)
		return 0;
	gRdd.row[r] = v;
	gRdd.slot[r] = f;
	ui_m1(view, "addSubview:", v);
	return v;
}
__attribute__((unused)) static void rddCtl(int r, id c) {
	for (int i = 0; i < RDD_CTL; i++)
		if (!gRdd.ctl[r][i]) {
			gRdd.ctl[r][i] = c;
			return;
		}
}
__attribute__((unused)) static void rddState(int shown, int on) {
	gRdd.shown = shown;
	gRdd.on = on;
	for (int r = 0; r < gRdd.n; r++)
		rddDirty(gRdd.row[r]);
}
#if defined(__LP64__)
#define RDD_PT "{CGPoint=dd}"
#define RDD_RC "{CGRect={CGPoint=dd}{CGSize=dd}}"
#else
#define RDD_PT "{_NSPoint=ff}"
#define RDD_RC "{_NSRect={_NSPoint=ff}{_NSSize=ff}}"
#endif
__attribute__((unused)) static void rddClass(Class k, int made) {   /* k: the pane's new NSView class; made: it was there already */
	gRddK = k;
	if (!k || made)
		return;
	RDD_ADD(k, UI_S("drawRect:"), (IMP)rddDraw, "v@:" RDD_RC);
	RDD_ADD(k, UI_S("isFlipped"), (IMP)rddYes, "c@:");
	RDD_ADD(k, UI_S("acceptsFirstMouse:"), (IMP)rddFirst, "c@:@");
	RDD_ADD(k, UI_S("hitTest:"), (IMP)rddHit, "@@:" RDD_PT);
	RDD_ADD(k, UI_S("mouseDown:"), (IMP)rddDown, "v@:@");
	RDD_ADD(k, UI_S("mouseDragged:"), (IMP)rddDragged, "v@:@");
	RDD_ADD(k, UI_S("mouseUp:"), (IMP)rddUp, "v@:@");
	RDD_ADD(k, UI_S("menuForEvent:"), (IMP)rddMenu, "@@:@");
	RDD_DONE(k);
}
#endif
