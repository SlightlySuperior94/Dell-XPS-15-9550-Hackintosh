/* ui_anim.h (ui7i, 16 Dec 2026): native transitions, "Show unavailable options" and closing up rows, shared by the
   AspireSMC pane, the menu bar app, Install Acer EFI, USB Installer Maker and Collect Logs (and the XPSSMC, LegacySMC
   and HP trees). Owner rule, 16 Dec
   
    API and rules: NOTES.md next to this file.

   Include it after ui_native.h (UI_S, UI_C, ui_m0, ui_m1, ui_responds, ui_isKind, ui_count, ui_at, ui_rect,
   ui_setFrame). Plain C on the Objective-C runtime; every call newer than 10.4 is behind respondsToSelector: or a
   class lookup. No timers, no blocks, nothing runs unless a caller calls it.

   Motion (the system's own animation APIs, never a faked one):
     int  uiAnimReduceMotion(void)        1 when Reduce motion is on (NSWorkspace, 10.12+): nothing animates
     int  uiAnimBegin(void)               open an NSAnimationContext group (10.5+); 0 = set things at once
     void uiAnimEnd(int g)
     void uiAnimFrame(id v, NSRect r, int g)   frame through the view's animator inside a group, else at once
     void uiAnimShow(id v, int show, int g)    show: fade in (animator alphaValue 10.5+, NSViewAnimation 10.4);
                                               hide: at once (the rows around it then slide)
     void uiAnimWindowFrame(id w, NSRect r)    -setFrame:display:animate: (YES unless Reduce motion)
   Unavailable controls (one switch per window, "Show unavailable options", saved in the app's preferences):
     void uiAvailTrack(id ctl, id label, const char *why)   a control that can be unavailable, and its label
     void uiAvailUsable(id ctl, int usable)  1 = can be used here; 0 = hidden (or shown dimmed with the switch on)
     void uiAvailCodeHidden(id ctl, int hidden)   the app's own setHidden: (it wins over everything)
     int  uiAvailIsTracked(id ctl)
     int  uiAvailShowAll(void) / void uiAvailSetShowAll(int on)   (UI_AVAIL_GET / UI_AVAIL_SET override the storage)
     int  uiAvailApply(id root, int animate) hide / show / dim every tracked control under root; returns 1 if
                                             something changed (then call uiReflow)
     void uiAvailForget(id root)             drop the controls under root (before a view tree is thrown away)
     void uiAvailScan(id root, int busy)     apps: track every pop-up, check box, radio and plain push button under
                                             root, usable = isEnabled (default / Cancel buttons and anything while
                                             busy are left alone)
   Closing up:
     void uiReflowToggle(id v)               mark an on/off control (switch, its label, check box) for the row pitch
     void uiReflow(id container, int (*isCard)(id), int animate)
           rows (views whose vertical extents overlap) inside a card, or inside the container when it has no cards,
           close up when every view in them is hidden, and stacked on/off rows get the running OS's pitch (check box
           24, NSSwitch 28 on 10.15 - 15, 30 on 26+) where the container has room. A card shrinks or grows with its
           rows, and whatever stands below it in the same column moves with it (never over a neighbour). NSBox content
           views and isCard-less subpages are walked too. Frames the app moves itself are taken as the new base.
   ui7k (16 Dec): a frame met while our own slide is going is never a base; only rows hidden by "Show unavailable
   options" close up (views the app hides itself are left alone); remembered views are retained (uiReflowForgetAll()
   lets them go); app windows (uiAvailWindowSync) hide in place and close no rows. */
#ifndef UI_ANIM_H
#define UI_ANIM_H
#ifndef UI_NATIVE_H
#error "include ui_native.h before ui_anim.h"
#endif

/* ---------------- motion ---------------- */
__attribute__((unused)) static int uiAnimReduceMotion(void) {
	id ws = ui_m0(UI_C("NSWorkspace"), "sharedWorkspace");
	if (ws && ui_responds(ws, "accessibilityDisplayShouldReduceMotion"))   /* 10.12 */
		return ((BOOL (*)(id, SEL))objc_msgSend)(ws, UI_S("accessibilityDisplayShouldReduceMotion")) != 0;
	return 0;
}
static int ui_anOff(void) { const char *e = getenv("UI_NO_ANIM"); return e && *e == '1'; }
__attribute__((unused)) static int uiAnimBegin(void) {
	id ac = UI_C("NSAnimationContext");            /* 10.5 */
	if (!ac || ui_anOff() || uiAnimReduceMotion() || !ui_responds(ac, "beginGrouping"))
		return 0;
	ui_m0(ac, "beginGrouping");
	id cx = ui_m0(ac, "currentContext");
	if (cx && ui_responds(cx, "setDuration:"))
		((void (*)(id, SEL, double))objc_msgSend)(cx, UI_S("setDuration:"), 0.2);
	return 1;
}
__attribute__((unused)) static void uiAnimEnd(int g) {
	id ac = UI_C("NSAnimationContext");
	if (g && ac && ui_responds(ac, "endGrouping"))
		ui_m0(ac, "endGrouping");
}
__attribute__((unused)) static void uiAnimFrame(id v, NSRect r, int g) {
	if (g && ui_responds(v, "animator")) {         /* 10.5 */
		id a = ui_m0(v, "animator");
		if (a) { ((void (*)(id, SEL, NSRect))objc_msgSend)(a, UI_S("setFrame:"), r); return; }
	}
	ui_setFrame(v, r);
}
static void ui_anHidden(id v, int h) { ((void (*)(id, SEL, BOOL))objc_msgSend)(v, UI_S("setHidden:"), (BOOL)(h != 0)); }   /* sel-ok: views only (NSView setHidden: 10.3) */
static int ui_anIsHidden(id v) { return ((BOOL (*)(id, SEL))objc_msgSend)(v, UI_S("isHidden")) != 0; }   /* sel-ok: views only (NSView isHidden 10.3) */
static id ui_anStr(const char *s) {
	return ((id (*)(id, SEL, const char *))objc_msgSend)(UI_C("NSString"), UI_S("stringWithUTF8String:"), s ? s : "");
}
static void ui_anFade104(id v) {                   /* 10.4: NSViewAnimation's own fade-in, then make sure it shows */
	id cls = UI_C("NSViewAnimation"), A = UI_C("NSDictionary");   /* cls-ok: 10.4 path, tested for nil */
	if (cls && A && !ui_anOff()) {
		id d = ((id (*)(id, SEL, id, id, id, id, id))objc_msgSend)(A, UI_S("dictionaryWithObjectsAndKeys:"),
			v, ui_anStr("NSViewAnimationTargetKey"), ui_anStr("NSViewAnimationFadeInEffect"),
			ui_anStr("NSViewAnimationEffectKey"), (id)0);
		id arr = ((id (*)(id, SEL, id))objc_msgSend)(UI_C("NSArray"), UI_S("arrayWithObject:"), d);
		id an = ((id (*)(id, SEL, id))objc_msgSend)(ui_m0(cls, "alloc"), UI_S("initWithViewAnimations:"), arr);
		if (an) {
			((void (*)(id, SEL, double))objc_msgSend)(an, UI_S("setDuration:"), 0.15);
			((void (*)(id, SEL, unsigned long))objc_msgSend)(an, UI_S("setAnimationBlockingMode:"), 0UL);   /* NSAnimationBlocking */
			ui_m0(an, "startAnimation");
			ui_m0(an, "release");
		}
	}
	ui_anHidden(v, 0);
}
__attribute__((unused)) static void uiAnimShow(id v, int show, int g) {
	if (!v)
		return;
	int was = !ui_anIsHidden(v);
	if (!show) {
		if (was) ui_anHidden(v, 1);
		return;
	}
	if (was)
		return;
	if (g && ui_responds(v, "setAlphaValue:") && ui_responds(v, "animator")) {   /* 10.5 */
		((void (*)(id, SEL, CGFloat))objc_msgSend)(v, UI_S("setAlphaValue:"), 0.0);
		ui_anHidden(v, 0);
		id a = ui_m0(v, "animator");
		if (a) ((void (*)(id, SEL, CGFloat))objc_msgSend)(a, UI_S("setAlphaValue:"), 1.0);
		else ((void (*)(id, SEL, CGFloat))objc_msgSend)(v, UI_S("setAlphaValue:"), 1.0);
		return;
	}
	if (!g && !UI_C("NSAnimationContext") && !uiAnimReduceMotion()) {
		ui_anFade104(v);
		return;
	}
	if (ui_responds(v, "setAlphaValue:"))
		((void (*)(id, SEL, CGFloat))objc_msgSend)(v, UI_S("setAlphaValue:"), 1.0);
	ui_anHidden(v, 0);
}
__attribute__((unused)) static void uiAnimWindowFrame(id w, NSRect r) {
	((void (*)(id, SEL, NSRect, BOOL, BOOL))objc_msgSend)(w, UI_S("setFrame:display:animate:"), r, 1,
		(BOOL)!(uiAnimReduceMotion() || ui_anOff()));
}

/* ---------------- unavailable controls ---------------- */
#define UI_AV_MAX 640
typedef struct { id ctl, lbl; char why[120]; int usable, code, ours, tip; } UiAv;
static UiAv ui_av[UI_AV_MAX];
static int ui_avN, ui_avAll = -1;
#ifndef UI_AVAIL_GET
static int ui_avGetDef(void) {
	id d = ui_m0(UI_C("NSUserDefaults"), "standardUserDefaults");
	return d ? ((BOOL (*)(id, SEL, id))objc_msgSend)(d, UI_S("boolForKey:"), ui_anStr("ShowUnavailableOptions")) != 0 : 0;
}
static void ui_avSetDef(int on) {
	id d = ui_m0(UI_C("NSUserDefaults"), "standardUserDefaults");
	if (d) ((void (*)(id, SEL, BOOL, id))objc_msgSend)(d, UI_S("setBool:forKey:"), (BOOL)(on != 0), ui_anStr("ShowUnavailableOptions"));
}
#define UI_AVAIL_GET() ui_avGetDef()
#define UI_AVAIL_SET(v) ui_avSetDef(v)
#endif
__attribute__((unused)) static int uiAvailShowAll(void) {
	if (ui_avAll < 0)
		ui_avAll = UI_AVAIL_GET() ? 1 : 0;
	return ui_avAll;
}
__attribute__((unused)) static void uiAvailSetShowAll(int on) { ui_avAll = on ? 1 : 0; UI_AVAIL_SET(ui_avAll); }
static int ui_avFind(id c) {
	for (int i = 0; c && i < ui_avN; i++)
		if (ui_av[i].ctl == c)
			return i;
	return -1;
}
__attribute__((unused)) static int uiAvailIsTracked(id c) { return ui_avFind(c) >= 0; }
__attribute__((unused)) static void uiAvailTrack(id ctl, id lbl, const char *why) {
	int i = ui_avFind(ctl);
	if (!ctl)
		return;
	if (i < 0) {
		if (ui_avN >= UI_AV_MAX)
			return;
		i = ui_avN++;
		memset(&ui_av[i], 0, sizeof(ui_av[i]));
		ui_av[i].ctl = ctl;
		ui_m0(ctl, "retain");
		ui_av[i].usable = 1;
		ui_av[i].code = ui_anIsHidden(ctl);
	}
	if (lbl && lbl != ui_av[i].lbl) {
		if (ui_av[i].lbl) ui_m0(ui_av[i].lbl, "release");
		ui_av[i].lbl = lbl;
		ui_m0(lbl, "retain");
	}
	if (why && why[0])
		snprintf(ui_av[i].why, sizeof(ui_av[i].why), "%s", why);
}
__attribute__((unused)) static void uiAvailUsable(id ctl, int usable) { int i = ui_avFind(ctl); if (i >= 0) ui_av[i].usable = usable != 0; }
__attribute__((unused)) static void uiAvailCodeHidden(id ctl, int h) { int i = ui_avFind(ctl); if (i >= 0) ui_av[i].code = h != 0; }
static int ui_avUnder(id v, id root) {
	return !root || v == root || ((BOOL (*)(id, SEL, id))objc_msgSend)(v, UI_S("isDescendantOf:"), root);
}
__attribute__((unused)) static void uiAvailForget(id root) {
	int k = 0;
	for (int i = 0; i < ui_avN; i++) {
		if (ui_avUnder(ui_av[i].ctl, root)) {
			ui_m0(ui_av[i].ctl, "release");
			if (ui_av[i].lbl) ui_m0(ui_av[i].lbl, "release");
			continue;
		}
		ui_av[k++] = ui_av[i];
	}
	ui_avN = k;
}
__attribute__((unused)) static int uiAvailApply(id root, int animate) {
	int g = animate ? uiAnimBegin() : 0, changed = 0;
	for (int i = 0; i < ui_avN; i++) {
		UiAv *a = &ui_av[i];
		if (!ui_avUnder(a->ctl, root))
			continue;
		int hide = a->code || (!a->usable && !uiAvailShowAll());
		int now = ui_anIsHidden(a->ctl);
		if (hide != now) {
			changed = 1;
			uiAnimShow(a->ctl, !hide, g);
			if (a->lbl) uiAnimShow(a->lbl, !hide, g);
			a->ours = hide && !a->code;
		} else if (a->lbl && ui_anIsHidden(a->lbl) != hide)
			uiAnimShow(a->lbl, !hide, g);
		if (!hide && !a->usable && a->why[0] && !a->tip) {   /* shown dimmed: the reason as its help tag */
			id t = ui_responds(a->ctl, "toolTip") ? ui_m0(a->ctl, "toolTip") : 0;
			if (!t || !((unsigned long (*)(id, SEL))objc_msgSend)(t, UI_S("length"))) {
				ui_m1(a->ctl, "setToolTip:", ui_anStr(a->why));
				if (a->lbl) ui_m1(a->lbl, "setToolTip:", ui_anStr(a->why));
			}
			a->tip = 1;
		}
	}
	uiAnimEnd(g);
	return changed;
}
static int ui_avIsPush(id b) {                     /* a push button: rounded or textured bezel, not a check box / radio */
	if (!ui_isKind(b, "NSButton") || ui_isKind(b, "NSPopUpButton"))
		return 0;
	id cell = ui_m0(b, "cell");
	long bz = cell && ui_responds(cell, "bezelStyle") ? ((long (*)(id, SEL))objc_msgSend)(cell, UI_S("bezelStyle")) : 0;
	return bz == 1 || bz == 11 || bz == 13;        /* NSRoundedBezelStyle, NSTexturedRoundedBezelStyle, NSRecessed */
}
static id ui_avLabelFor(id ctl, id sup) {          /* the plain text field just left of a control, on its row */
	NSRect c = ui_rect(ctl, "frame");
	id subs = ui_m0(sup, "subviews"), best = 0;
	CGFloat bestGap = 40;
	for (unsigned long i = 0, n = ui_count(subs); i < n; i++) {
		id v = ui_at(subs, i);
		if (v == ctl || !ui_isKind(v, "NSTextField") || ((BOOL (*)(id, SEL))objc_msgSend)(v, UI_S("isEditable")))
			continue;
		NSRect f = ui_rect(v, "frame");
		CGFloat cy = c.origin.y + c.size.height / 2, fy = f.origin.y + f.size.height / 2;
		CGFloat gap = c.origin.x - (f.origin.x + f.size.width);
		if (fy - cy > 6 || cy - fy > 6 || gap < -2 || gap >= bestGap)
			continue;
		best = v;
		bestGap = gap;
	}
	return best;
}
#define UI_AV_NEVER 24
static id ui_avNever[UI_AV_NEVER];
static int ui_avNeverN;
__attribute__((unused)) static void uiAvailNever(id c) { if (c && ui_avNeverN < UI_AV_NEVER) ui_avNever[ui_avNeverN++] = c; }
static int ui_avIsNever(id c) {
	for (int i = 0; i < ui_avNeverN; i++)
		if (ui_avNever[i] == c)
			return 1;
	return 0;
}
static void ui_avScanIn(id v, int busy) {
	id subs = ui_m0(v, "subviews");
	for (unsigned long i = 0, n = ui_count(subs); i < n; i++) {
		id s = ui_at(subs, i);
		if (ui_isKind(s, "NSBox")) { id cv = ui_m0(s, "contentView"); if (cv) ui_avScanIn(cv, busy); continue; }
		if (ui_isKind(s, "NSTabView") || ui_isKind(s, "NSScrollView"))
			continue;
		int pop = ui_isKind(s, "NSPopUpButton"), sw = UI_C("NSSwitch") && ui_isKind(s, "NSSwitch"), btn = ui_isKind(s, "NSButton");
		if (ui_avIsNever(s))
			continue;
		if (!pop && !sw && !btn) {
			if (ui_count(ui_m0(s, "subviews")) && !ui_isKind(s, "NSControl"))
				ui_avScanIn(s, busy);
			continue;
		}
		if (btn && !pop && ui_avIsPush(s)) {       /* the window's main actions stay where they are */
			id k = ui_m0(s, "keyEquivalent");
			const char *ks = k ? ((const char *(*)(id, SEL))objc_msgSend)(k, UI_S("UTF8String")) : "";
			if (ks && (ks[0] == '\r' || ks[0] == 0x1b))
				continue;
		}
		int en = ((BOOL (*)(id, SEL))objc_msgSend)(s, UI_S("isEnabled")) != 0;
		int i0 = ui_avFind(s);
		if (i0 < 0) {
			if (en || busy)                        /* only a control met while it is unavailable is tracked */
				continue;
			uiAvailTrack(s, ui_avLabelFor(s, v), "Not available on this laptop or this version of macOS.");
			uiAvailUsable(s, 0);
			continue;
		}
		if (!ui_av[i0].ours)                       /* the app's own hiding, as it is now */
			ui_av[i0].code = ui_anIsHidden(s);
		if (!busy)
			uiAvailUsable(s, en);
	}
}
__attribute__((unused)) static void uiAvailScan(id root, int busy) { if (root) ui_avScanIn(root, busy); }

/* ---------------- closing up rows ---------------- */
#define UI_RF_MAX 4096
static struct { id v; NSRect base, set, from; CGFloat ch; double until; } ui_rf[UI_RF_MAX];   /* ui7k b: from */   /* ui7k: ch, until; v retained */
static int ui_rfN;
extern double CFAbsoluteTimeGetCurrent(void);
static double ui_rfNow(void) { return CFAbsoluteTimeGetCurrent(); }
#define UI_RF_SLIDE 0.45                           /* a 0.2 s slide, with room for a busy main thread */
__attribute__((unused)) static void uiReflowForgetAll(void) {   /* ui7k: before the views are thrown away */
	for (int i = 0; i < ui_rfN; i++)
		if (ui_rf[i].v) ui_m0(ui_rf[i].v, "release");
	ui_rfN = 0;
}
#define UI_TGL_MAX 640
static id ui_rfTgl[UI_TGL_MAX];
static int ui_rfTglN;
__attribute__((unused)) static void uiReflowToggle(id v) {
	for (int i = 0; i < ui_rfTglN; i++)
		if (ui_rfTgl[i] == v)
			return;
	if (ui_rfTglN < UI_TGL_MAX)
		ui_rfTgl[ui_rfTglN++] = v;
	else
		ui_rfTgl[(ui_rfTglN++) % UI_TGL_MAX] = v;   /* a ring: views rebuilt later win */
}
static int ui_rfIsTgl(id v) {
	int n = ui_rfTglN < UI_TGL_MAX ? ui_rfTglN : UI_TGL_MAX;
	for (int i = 0; i < n; i++)
		if (ui_rfTgl[i] == v)
			return 1;
	return 0;
}
static int ui_rfEq(NSRect a, NSRect b) {
	return a.origin.x - b.origin.x < 0.5 && b.origin.x - a.origin.x < 0.5 && a.origin.y - b.origin.y < 0.5 &&
		b.origin.y - a.origin.y < 0.5 && a.size.width - b.size.width < 0.5 && b.size.width - a.size.width < 0.5 &&
		a.size.height - b.size.height < 0.5 && b.size.height - a.size.height < 0.5;
}
static int ui_rfIn(CGFloat c, CGFloat a, CGFloat b) { return a < b ? c > a - 0.5 && c < b + 0.5 : c > b - 0.5 && c < a + 0.5; }
static int ui_rfStep(int i, NSRect c) {          /* ui7k b: on the way from ui_rf[i].from to ui_rf[i].set */
	NSRect a = ui_rf[i].from, b = ui_rf[i].set;
	return ui_rfIn(c.origin.x, a.origin.x, b.origin.x) && ui_rfIn(c.origin.y, a.origin.y, b.origin.y) &&
		ui_rfIn(c.size.width, a.size.width, b.size.width) && ui_rfIn(c.size.height, a.size.height, b.size.height);
}
static int ui_rfSlot(id v, NSRect cur, CGFloat ch) {   /* the frame the app meant: ours, unless it moved the view itself */
	int i;
	for (i = 0; i < ui_rfN; i++)
		if (ui_rf[i].v == v)
			break;
	if (i == ui_rfN) {
		if (ui_rfN >= UI_RF_MAX) {                 /* full: forget everything (frames as they are now are the base) */
			uiReflowForgetAll();
			i = 0;
		}
		ui_rfN++;
		ui_rf[i].v = v;
		ui_m0(v, "retain");                        /* ui7k: no other view can take this address while we remember it */
		ui_rf[i].base = ui_rf[i].set = ui_rf[i].from = cur;
		ui_rf[i].ch = ch;
		ui_rf[i].until = 0;
		return i;
	}
	NSRect s = ui_rf[i].set, b = ui_rf[i].base;
	if (!ui_rfEq(cur, s) && ui_rfNow() < ui_rf[i].until && !ui_rfStep(i, cur))
		ui_rf[i].until = 0;                        /* ui7k b: the app moved it mid-slide: its frame wins */
	if (!ui_rfEq(cur, s) && ui_rfNow() >= ui_rf[i].until) {   /* ui7k: a frame met during our own slide is a step of it */
		CGFloat dy = cur.origin.y - s.origin.y, dh = cur.size.height - s.size.height, dc = ch - ui_rf[i].ch;
		b.origin.x = cur.origin.x;                 /* across: always the app's */
		b.size.width = cur.size.width;
		if (dy > 0.5 || dy < -0.5 || dh > 0.5 || dh < -0.5) {
			if (dc > 0.5 || dc < -0.5) {           /* the container grew or shrank: autoresizing moved it, keep our offset */
				b.origin.y += dy;
				b.size.height += dh;
			} else
				b = cur;                           /* the app placed it itself */
		}
		ui_rf[i].base = b;
		ui_rf[i].set = cur;
	}
	ui_rf[i].ch = ch;
	return i;
}
static int ui_rfOurs(id v) {                       /* ui7k: hidden by "Show unavailable options" (not by the app) */
	for (int i = 0; i < ui_avN; i++)
		if ((ui_av[i].ctl == v || ui_av[i].lbl == v) && ui_av[i].ours)
			return 1;
	return 0;
}
/* the pitch of stacked on/off rows on the running OS */
static CGFloat ui_rfPitch(void) {
	static CGFloat p;
	if (!p) {
		id g = UI_C("NSGlassEffectView");          /* cls-ok: only tested for nil (26.0+) */ /* ctl-ok: nil test only */
		p = !UI_C("NSSwitch") ? 24 : g ? 30 : 28;  /* cls-ok: only tested for nil (10.15+) */
	}
	return p;
}
static int ui_rfKeepCards;                         /* apps: a box keeps its height (the rows close up inside it) */
#define UI_RF_NODES 400
typedef struct { id v; NSRect b; CGFloat top, bot, x0, x1; int card, in, hid, tgl, band; CGFloat inner, shift, dh; } UiRfN;
static UiRfN ui_rfNd[UI_RF_NODES];
static void ui_rfLayout(int n, int nc, const int *cards, CGFloat scale) {
	for (int i = 0; i < n; i++) { ui_rfNd[i].inner = 0; ui_rfNd[i].shift = 0; ui_rfNd[i].dh = 0; }
	for (int ci = -1; ci < nc; ci++) {             /* -1: the container itself when it has no cards */
		if (ci < 0 && nc)
			continue;
		int c = ci < 0 ? -1 : cards[ci];
		int mem[UI_RF_NODES], m = 0;
		for (int i = 0; i < n; i++)
			if (!ui_rfNd[i].card && ui_rfNd[i].in == c)
				mem[m++] = i;
		for (int a = 1; a < m; a++)                /* by top */
			for (int b = a; b > 0 && ui_rfNd[mem[b]].top < ui_rfNd[mem[b - 1]].top; b--) { int t = mem[b]; mem[b] = mem[b - 1]; mem[b - 1] = t; }
		CGFloat btop[UI_RF_NODES], bbot[UI_RF_NODES];
		int bhid[UI_RF_NODES], btgl[UI_RF_NODES], nb = 0;
		for (int k = 0; k < m; k++) {
			UiRfN *d = &ui_rfNd[mem[k]];
			if (nb && d->top < bbot[nb - 1] - 1) {
				if (d->bot > bbot[nb - 1]) bbot[nb - 1] = d->bot;
				bhid[nb - 1] &= d->hid;
				btgl[nb - 1] |= d->tgl && !d->hid;
			} else {
				btop[nb] = d->top; bbot[nb] = d->bot; bhid[nb] = d->hid; btgl[nb] = d->tgl && !d->hid;
				nb++;
			}
			d->band = nb - 1;
		}
		int vis = 0;
		for (int k = 0; k < nb; k++) vis += !bhid[k];
		CGFloat sh[UI_RF_NODES], dd = 0;
		int prevVis = -1;
		for (int k = 0; k < nb; k++) {
			sh[k] = dd;
			if (bhid[k] && vis) {                  /* a row with nothing showing closes up */
				if (k + 1 < nb) dd -= btop[k + 1] - btop[k];
				else if (prevVis >= 0) dd -= bbot[k] - bbot[prevVis];
				continue;
			}
			if (btgl[k]) {                         /* the next showing row: at least the OS's pitch below */
				int nx = k + 1;
				while (nx < nb && bhid[nx]) nx++;
				if (nx < nb && btgl[nx]) {
					CGFloat have = btop[nx] - btop[k] + (nx > k + 1 ? -(btop[nx] - btop[k + 1]) : 0);
					CGFloat want = ui_rfPitch();
					if (have < want) dd += (want - have) * scale;
				}
			}
			prevVis = k;
		}
		for (int k = 0; k < m; k++) ui_rfNd[mem[k]].inner = sh[ui_rfNd[mem[k]].band];
		if (c >= 0) ui_rfNd[c].dh = ui_rfKeepCards && dd < 0 ? 0 : dd;
	}
	/* cards and loose views: whatever is below a card in its column follows it (never over a neighbour) */
	int ord[UI_RF_NODES], no = 0;
	for (int i = 0; i < n; i++) if (ui_rfNd[i].card || ui_rfNd[i].in < 0) ord[no++] = i;
	for (int a = 1; a < no; a++)
		for (int b = a; b > 0 && ui_rfNd[ord[b]].top < ui_rfNd[ord[b - 1]].top; b--) { int t = ord[b]; ord[b] = ord[b - 1]; ord[b - 1] = t; }
	if (nc)
		for (int a = 0; a < no; a++) {
			UiRfN *j = &ui_rfNd[ord[a]];
			CGFloat best = 0;
			int any = 0;
			for (CGFloat x = j->x0 + 1; x < j->x1 - 1; x += 4) {   /* the lowest view above j in each strip */
				int lo = -1;
				for (int b = 0; b < a; b++) {
					UiRfN *i = &ui_rfNd[ord[b]];
					if (i->bot > j->top + 2 || x < i->x0 || x > i->x1)
						continue;
					if (lo < 0 || i->bot > ui_rfNd[lo].bot) lo = ord[b];
				}
				if (lo < 0) continue;
				CGFloat s = ui_rfNd[lo].shift + ui_rfNd[lo].dh;
				if (!any || s > best) best = s;
				any = 1;
			}
			j->shift = any ? best : 0;
		}
	for (int i = 0; i < n; i++)
		if (!ui_rfNd[i].card && ui_rfNd[i].in >= 0)
			ui_rfNd[i].shift = ui_rfNd[ui_rfNd[i].in].shift + ui_rfNd[i].inner;
		else if (!ui_rfNd[i].card && !nc)
			ui_rfNd[i].shift = ui_rfNd[i].inner;
}
static void ui_rfDo(id cont, int (*isCard)(id), int g, int depth) {
	if (!cont || depth > 4)
		return;
	id subs = ui_m0(cont, "subviews");
	unsigned long cnt = ui_count(subs);
	if (cnt < 2 || cnt > UI_RF_NODES)
		return;
	int flip = ((BOOL (*)(id, SEL))objc_msgSend)(cont, UI_S("isFlipped")) != 0;
	NSRect cb = ui_rect(cont, "bounds");
	int n = 0, nc = 0, cards[UI_RF_NODES], moved = 0;
	for (unsigned long i = 0; i < cnt; i++) {
		id v = ui_at(subs, i);
		if (ui_isKind(v, "NSBox") && !(isCard && isCard(v))) {
			id cv = ui_m0(v, "contentView");
			if (cv) ui_rfDo(cv, isCard, g, depth + 1);
		}
		if (isCard && !isCard(v) && ui_isKind(v, "NSView") && !ui_isKind(v, "NSControl") && !ui_isKind(v, "NSBox") &&
				!ui_isKind(v, "NSScrollView") && !ui_isKind(v, "NSTabView") && ui_count(ui_m0(v, "subviews")) > 1)
			ui_rfDo(v, isCard, g, depth + 1);      /* a page inside the page (AirPods sub-pages) */
		if (ui_anIsHidden(v) && !ui_rfOurs(v))     /* ui7k: the app hid it and laid out around it itself */
			continue;
		int s = ui_rfSlot(v, ui_rect(v, "frame"), cb.size.height);
		UiRfN *d = &ui_rfNd[n];
		d->v = v;
		d->b = ui_rf[s].base;
		d->top = flip ? d->b.origin.y : cb.size.height - (d->b.origin.y + d->b.size.height);
		d->bot = d->top + d->b.size.height;
		d->x0 = d->b.origin.x;
		d->x1 = d->b.origin.x + d->b.size.width;
		d->card = isCard && isCard(v);
		d->hid = ui_anIsHidden(v);
		d->tgl = ui_rfIsTgl(v);
		d->in = -1;
		if (d->card) cards[nc++] = n;
		n++;
	}
	for (int i = 0; i < n; i++) {                  /* which card a view stands in */
		if (ui_rfNd[i].card) continue;
		CGFloat cx = (ui_rfNd[i].x0 + ui_rfNd[i].x1) / 2, cy = (ui_rfNd[i].top + ui_rfNd[i].bot) / 2;
		for (int k = 0; k < nc; k++) {
			UiRfN *c = &ui_rfNd[cards[k]];
			if (cx > c->x0 && cx < c->x1 && cy > c->top && cy < c->bot) { ui_rfNd[i].in = cards[k]; break; }
		}
		if (!nc) ui_rfNd[i].in = -1;
	}
	if (!nc)                                       /* no cards: the container is the one card */
		for (int i = 0; i < n; i++) ui_rfNd[i].in = -1;
	/* without cards, views in the container are members of card -1 */
	if (!nc)
		for (int i = 0; i < n; i++) ui_rfNd[i].card = 0;
	CGFloat maxBase = 0;
	for (int i = 0; i < n; i++) if (!ui_rfNd[i].hid && ui_rfNd[i].bot > maxBase) maxBase = ui_rfNd[i].bot;
	CGFloat room = cb.size.height - 2;
	if (room < maxBase) room = maxBase;
	CGFloat lo = 0, hi = 1, sc = 1;
	for (int it = 0; it < 7; it++) {               /* as much of the pitch as the container has room for */
		ui_rfLayout(n, nc, cards, sc);
		CGFloat mx = 0;
		for (int i = 0; i < n; i++) {
			if (ui_rfNd[i].hid) continue;
			CGFloat b = ui_rfNd[i].bot + ui_rfNd[i].shift + (ui_rfNd[i].card ? ui_rfNd[i].dh : 0);
			if (b > mx) mx = b;
		}
		if (it == 0 && mx <= room) break;
		if (mx <= room) lo = sc; else hi = sc;
		sc = it == 6 ? lo : (lo + hi) / 2;
		if (it == 6) ui_rfLayout(n, nc, cards, sc);
	}
	for (int i = 0; i < n; i++) {
		UiRfN *d = &ui_rfNd[i];
		NSRect r = d->b;
		CGFloat h = r.size.height + (d->card ? d->dh : 0);
		if (h < 1) h = 1;
		CGFloat top = d->top + d->shift;
		r.size.height = h;
		r.origin.y = flip ? top : cb.size.height - top - h;
		int s = ui_rfSlot(d->v, ui_rect(d->v, "frame"), cb.size.height);
		int slide = g && !d->hid, going = ui_rfNow() < ui_rf[s].until;
		if (!ui_rfEq(r, ui_rf[s].set) || (!going && !ui_rfEq(r, ui_rect(d->v, "frame")))) {
			ui_rf[s].from = ui_rect(d->v, "frame");   /* ui7k b: where this slide starts */
			if (!slide && going) {                 /* ui7k: stop a slide that is still going (a plain setFrame: would not) */
				int g0 = uiAnimBegin();
				if (g0) {
					id cx = ui_m0(UI_C("NSAnimationContext"), "currentContext");
					if (cx) ((void (*)(id, SEL, double))objc_msgSend)(cx, UI_S("setDuration:"), 0.0);
				}
				uiAnimFrame(d->v, r, g0);
				uiAnimEnd(g0);
			} else
				uiAnimFrame(d->v, r, slide);
			ui_rf[s].until = slide ? ui_rfNow() + UI_RF_SLIDE : 0;
			moved = 1;
		}
		ui_rf[s].set = r;
	}
	if (moved && depth == 0) {                     /* ui7k: no stale text where views were (non-layer views, 10.5-13) */
		((void (*)(id, SEL, BOOL))objc_msgSend)(cont, UI_S("setNeedsDisplay:"), 1);
		if (g)
			((void (*)(id, SEL, SEL, id, double))objc_msgSend)(cont, UI_S("performSelector:withObject:afterDelay:"),
				UI_S("display"), (id)0, UI_RF_SLIDE);
	}
}
__attribute__((unused)) static void uiReflow(id container, int (*isCard)(id), int animate) {
	int g = animate ? uiAnimBegin() : 0;
	ui_rfDo(container, isCard, g, 0);
	uiAnimEnd(g);
}

/* ---------------- an app window: Window > Show Unavailable Options ---------------- */
static int ui_avIsBox(id v) {                      /* a group box (not a separator line) */
	if (!ui_isKind(v, "NSBox"))
		return 0;
	NSRect f = ui_rect(v, "frame");
	return f.size.height > 8 && f.size.width > 8;
}
static int ui_avWinFirst = 1;
/* call at the end of the app's control refresh: busy = a run is going (nothing becomes "unavailable" then) */
__attribute__((unused)) static void uiAvailWindowSync(id root, int busy) {
	if (!root)
		return;
	if (busy >= 0)
		uiAvailScan(root, busy);
	id w = ui_m0(root, "window");
	int anim = !ui_avWinFirst && w && ((BOOL (*)(id, SEL))objc_msgSend)(w, UI_S("isVisible"));
	uiAvailApply(root, anim);                      /* ui7k: app windows lay out their own rows (slots that come and go, a
	                                                  window that grows), so a hidden control keeps its slot and nothing
	                                                  else moves (closing rows here scrambled Install Acer EFI in 1530i) */
	ui_avWinFirst = 0;
}
/* the menu item's action: flips the setting, ticks the item, shows or hides at once */
__attribute__((unused)) static void uiAvailMenuPicked(id root, id item) {
	uiAvailSetShowAll(!uiAvailShowAll());
	for (int i = 0; i < ui_avN; i++)
		ui_av[i].tip = 0;
	if (item)
		((void (*)(id, SEL, long))objc_msgSend)(item, UI_S("setState:"), (long)uiAvailShowAll());
	uiAvailWindowSync(root, -1);
}
#endif /* UI_ANIM_H */
