/* ui_controls.h: the owner's ten approved control upgrades, which cover all twelve items of the ui-catalog/CATALOG.md pick list, one call each. Every call makes
   the real AppKit control of the running OS and falls back to the older native control the catalog names. Owner
   approval 10 Dec 2026. Nothing here draws a control, picks a colour or runs a timer.

   Include it after ui_native.h and ui_switch.h (it uses UI_S, UI_C, ui_m0, ui_m1, ui_responds, ui_isKind, ui_count,
   ui_at, ui_rect, ui_cellSize, ui_setFrame, uiFont, uiTextColor, ui_log, UI_SAY, UI_GAP from ui_native.h; nothing
   from ui_switch.h, but uiCtlGroupRowRect is made for uiToggle rows). Everything here is static and prefixed uiCtl / ui_ctl. Plain C on the ObjC runtime, safe
   on i386 ObjC 1: every class newer than 10.4 is looked up by name (objc_getClass), every newer selector is asked
   with respondsToSelector: or sits behind ui_ctlDarwin() (kern.osrelease), so selgate and symgate pass.

   call                                               first OS   fallback (what older systems get)
   id   uiCtlTickSlider(view, rect, min, max, ticks, target, action)
                                                      10.4       none needed: NSSlider with tick marks below (right of a
                                                                 vertical one, rect taller than wide) that snaps to them
   id   uiCtlLevel(view, rect, kind, max)             10.4       none needed: NSLevelIndicator, style set on its cell
                                                                 (the control's own setter is 10.10). UI_CTL_BATTERY:
                                                                 continuous, warning at 20 %, critical at 10 % of max
                                                                 (battery, AirPods L / R / Case); UI_CTL_SIGNAL: discrete,
                                                                 max segments (Wi-Fi signal); UI_CTL_PLAIN: continuous.
                                                                 The OS picks the fill colour (green when normal).
   void uiCtlLevelSet(level, value)                   10.4
   id   uiCtlPopover(anchor, content, size)           10.7       NSPopover (transient) under the anchor. 10.4-10.6: one
                                                                 reusable utility NSPanel (closable, hides when the app
                                                                 is inactive) just below the anchor; not a sheet, so it
                                                                 never blocks the pane or the window. Returns either
                                                                 (the panel: nil when the anchor is in no window).
   void uiCtlPopoverClose(p)                          10.4
   id   uiCtlFilterBar(view, rect, titles, n, target, action)
                                                      10.4       none needed: recessed push-on/push-off buttons (tag =
                                                                 index), small, the first one on. Returns the bar view.
   int  uiCtlFilterPick(sender)                       10.4       call in the action: keeps exactly the clicked one on
                                                                 (clicking the selected one keeps it on), returns its tag
   id   uiCtlComboButton(view, rect, title, menu, target, action)
                                                      13         NSComboButton (split): click runs the current kind, the
                                                                 arrow's menu runs and remembers a kind. 10.4-12: a
                                                                 pop-up of the same menu on the left and a push button
                                                                 with the title on the right. The menu's items carry
                                                                 the kinds as tags and no actions of their own.
   int  uiCtlComboKind(combo, sender)                 10.4       in the action: the kind (tag) to run, either way
   id   uiCtlColorWell(view, rect, colour, target, action)
                                                      13         minimal style (NSColorWellStyleMinimal); 10.4-12: the
                                                                 classic bordered well
   id   uiCtlSymbol(name, fallbackImage, description) 11         SF Symbol; 10.4-10.15, or a name this OS lacks: a copy
                                                                 of the app's own image, made a template (10.5+) with the
                                                                 description as accessibility text (10.6+)
   id   uiCtlGroup(view, rect, title)                 11         grouped inset rows (System Settings look): bold heading
                                                                 above an untitled NSBox, which 11+ draws as the rounded
                                                                 filled group; rows: label left, control right, a
                                                                 separator line between rows. 10.4-10.15: a titled NSBox,
                                                                 labels right-aligned with a colon in one column,
                                                                 controls left-aligned after them. Returns the content
                                                                 view (add rows with the calls below).
   NSRect uiCtlGroupRowRect(group)                    10.4       the next row's rect in the content view (for uiToggle,
                                                                 whose switch row already is label left / switch right)
   id   uiCtlGroupRow(group, label, control)          10.4       one row: places label and control, returns the label
   id   uiCtlMenuHeader(menu, title)                  14         +[NSMenuItem sectionHeaderWithTitle:]; 10.4-13: a
                                                                 disabled item with the title (the OS greys it)
   void uiCtlMenuBadge(item, count)                   14         NSMenuItemBadge with the count (0 removes it); 10.4-13:
                                                                 " (2)" after the item's own title
   void uiCtlNeutral(slider, value)                   26         -[NSSlider setNeutralValue:] (fill from the centre);
                                                                 older: nothing, a plain slider
   id   uiCtlGlass(view, rect)                        26         NSGlassEffectView; 10.10-15: NSVisualEffectView (behind
                                                                 window, active; HUD material on 10.14+, appearance based
                                                                 before); 10.4-10.9: a plain NSView. Returns the view to
                                                                 put the content in.
   void uiCtlGlassButton(button)                      26         NSBezelStyleGlass (16); older: rounded push bezel (1)
   void uiCtlCompact(windowOrView)                    26         -[NSView setPrefersCompactControlSizeMetrics:YES] on the
                                                                 view (a window: its content view), so Tahoe sizes the
                                                                 controls as 15 did and 1280x800 still fits; older: nothing
   void uiCtlBigButton(button)                        11         large control size (3) on 11-15, extra large (4) on 26,
                                                                 the font that size takes, re-fitted keeping its right
                                                                 and bottom edges; 10.4-10.15: unchanged (regular)

   Evidence for every first OS: ctl7f/sel_extra.tsv and ctl7f/sym_extra.tsv. UI_FIT_LOG=1 logs each branch taken. */
#ifndef UI_CONTROLS_H
#define UI_CONTROLS_H

#ifndef UI_NATIVE_H
#error "include ui_native.h before ui_controls.h"
#endif

extern int sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen);

/* Darwin major of the running kernel (8 = 10.4 ... 19 = 10.15, 20 = 11, 24 = 15, 25 = 26) */
static int ui_ctlDarwin(void) {
	static int v;
	if (!v) {
		char b[32] = "";
		size_t n = sizeof(b) - 1;
		int x = 0;
		const char *p;
		v = 8;
		if (!sysctlbyname("kern.osrelease", b, &n, 0, 0)) {
			for (p = b; *p >= '0' && *p <= '9'; p++)
				x = x * 10 + (*p - '0');
			if (x >= 8)
				v = x;
		}
	}
	return v;
}
#define UI_CTL_SAY(...) do { if (ui_log()) UI_SAY(__VA_ARGS__); } while (0)

static id ui_ctlStr(const char *s) {
	return ((id (*)(id, SEL, const char *))objc_msgSend)(UI_C("NSString"), UI_S("stringWithUTF8String:"), s ? s : "");
}
static void ui_ctlInt(id o, const char *sel, long v) { ((void (*)(id, SEL, long))objc_msgSend)(o, UI_S(sel), v); }
static void ui_ctlBool(id o, const char *sel, BOOL v) { ((void (*)(id, SEL, BOOL))objc_msgSend)(o, UI_S(sel), v); }
static void ui_ctlAdd(id sup, id v) { ui_m1(sup, "addSubview:", v); ui_m0(v, "release"); }
/* one constructor per class, so the class of each new control is plain to read (and to selgate) */
static id ui_ctlNewSlider(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSSlider"), "alloc"), UI_S("initWithFrame:"), r);
}
static id ui_ctlNewLevelIndicator(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSLevelIndicator"), "alloc"), UI_S("initWithFrame:"), r);
}
static id ui_ctlNewView(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSView"), "alloc"), UI_S("initWithFrame:"), r);
}
static id ui_ctlNewButton(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSButton"), "alloc"), UI_S("initWithFrame:"), r);
}
static id ui_ctlNewColorWell(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSColorWell"), "alloc"), UI_S("initWithFrame:"), r);
}
static id ui_ctlNewTextField(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSTextField"), "alloc"), UI_S("initWithFrame:"), r);
}
static id ui_ctlNewBox(NSRect r) {
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSBox"), "alloc"), UI_S("initWithFrame:"), r);
}
static void ui_ctlDouble(id o, const char *s, double v) { ((void (*)(id, SEL, double))objc_msgSend)(o, UI_S(s), v); }
static void ui_ctlSel(id o, const char *s, SEL v) { ((void (*)(id, SEL, SEL))objc_msgSend)(o, UI_S(s), v); }
static long ui_ctlLong(id o, const char *s) { return ((long (*)(id, SEL))objc_msgSend)(o, UI_S(s)); }
static void ui_ctlWire(id c, id target, SEL action) {
	ui_m1(c, "setTarget:", target);
	ui_ctlSel(c, "setAction:", action);
}
/* -convertRect:toView: (one NSRect back through the stret entry on i386 / x86_64) */
#if defined(__arm64__) || defined(__aarch64__)
static NSRect ui_ctlConvRect(id v, NSRect r) {
	return ((NSRect (*)(id, SEL, NSRect, id))objc_msgSend)(v, UI_S("convertRect:toView:"), r, 0);
}
#else
static NSRect ui_ctlConvRect(id v, NSRect r) {
	return ((NSRect (*)(id, SEL, NSRect, id))objc_msgSend_stret)(v, UI_S("convertRect:toView:"), r, 0);
}
#endif
static NSRect ui_ctlR(CGFloat x, CGFloat y, CGFloat w, CGFloat h) {
	NSRect r;
	r.origin.x = x; r.origin.y = y; r.size.width = w; r.size.height = h;
	return r;
}

/* ---- 1. tick-mark slider that snaps ------------------------------------------------------------------------------- */
__attribute__((unused)) static id uiCtlTickSlider(id view, NSRect r, double min, double max, int ticks, id target, SEL action) {
	id s = ui_ctlNewSlider(r);
	ui_ctlDouble(s, "setMinValue:", min);
	ui_ctlDouble(s, "setMaxValue:", max);
	ui_ctlInt(s, "setNumberOfTickMarks:", ticks < 2 ? 2 : ticks);
	ui_ctlBool(s, "setAllowsTickMarkValuesOnly:", 1);
	ui_ctlInt(s, "setTickMarkPosition:", 0);                         /* NSTickMarkBelow (NSTickMarkRight if vertical) */
	ui_ctlDouble(s, "setDoubleValue:", min);
	ui_ctlWire(s, target, action);
	if (r.size.width >= r.size.height) {                                /* horizontal: the OS's height, centred in r */
		NSSize cs = ui_cellSize(s);
		if (cs.height > 0 && cs.height < r.size.height) {
			r.origin.y += (r.size.height - cs.height) / 2;
			r.size.height = cs.height;
			ui_setFrame(s, r);
		}
	}
	ui_ctlAdd(view, s);
	return s;
}

/* ---- 2. level indicator --------------------------------------------------------------------------------------------- */
enum { UI_CTL_BATTERY, UI_CTL_SIGNAL, UI_CTL_PLAIN };
__attribute__((unused)) static id uiCtlLevel(id view, NSRect r, int kind, double max) {
	id lv = ui_ctlNewLevelIndicator(r);
	id cell = ui_m0(lv, "cell");
	ui_ctlInt(cell, "setLevelIndicatorStyle:", kind == UI_CTL_SIGNAL ? 2 : 1);   /* discrete : continuous capacity */
	ui_ctlDouble(lv, "setMinValue:", 0);
	ui_ctlDouble(lv, "setMaxValue:", max);
	if (kind == UI_CTL_BATTERY) {                                       /* warning above critical: low is the bad end */
		ui_ctlDouble(lv, "setWarningValue:", max * 0.2);
		ui_ctlDouble(lv, "setCriticalValue:", max * 0.1);
	}
	ui_ctlDouble(lv, "setDoubleValue:", 0);
	ui_ctlAdd(view, lv);
	return lv;
}
__attribute__((unused)) static void uiCtlLevelSet(id lv, double v) {
	if (lv)
		ui_ctlDouble(lv, "setDoubleValue:", v);
}

/* ---- 3. popover, utility panel below 10.7 ---------------------------------------------------------------------------- */
static id ui_ctlPop, ui_ctlPanel;
__attribute__((unused)) static id uiCtlPopover(id anchor, id content, NSSize size) {
	NSRect b = ui_rect(anchor, "bounds");
	if (UI_C("NSPopover") && UI_C("NSViewController")) {
		id pop = ui_m0(ui_m0(UI_C("NSPopover"), "alloc"), "init");
		id vc = ui_m0(ui_m0(UI_C("NSViewController"), "alloc"), "init");
		ui_m1(vc, "setView:", content);
		ui_m1(pop, "setContentViewController:", vc);
		ui_m0(vc, "release");
		((void (*)(id, SEL, NSSize))objc_msgSend)(pop, UI_S("setContentSize:"), size);
		ui_ctlInt(pop, "setBehavior:", 1);                            /* NSPopoverBehaviorTransient */
		if (ui_ctlPop) {
			ui_m0(ui_ctlPop, "close");
			ui_m0(ui_ctlPop, "autorelease");                       /* close may still animate, or we may be in its action */
		}
		ui_ctlPop = pop;
		/* below the anchor: NSMaxYEdge (3) in a flipped view, NSMinYEdge (1) otherwise */
		((void (*)(id, SEL, NSRect, id, unsigned long))objc_msgSend)(pop, UI_S("showRelativeToRect:ofView:preferredEdge:"),
			b, anchor, ((BOOL (*)(id, SEL))objc_msgSend)(anchor, UI_S("isFlipped")) ? 3UL : 1UL);
		UI_CTL_SAY("ui_controls: popover: NSPopover");
		return pop;
	} else {
		id win = ui_m0(anchor, "window");
		NSRect a, wf, f;
		if (!win) {                                                     /* stret to nil leaves garbage on i386 ObjC 1 */
			if (ui_ctlPanel)
				ui_m1(ui_ctlPanel, "orderOut:", 0);
			UI_CTL_SAY("ui_controls: popover: anchor not in a window");
			return 0;
		}
		a = ui_ctlConvRect(anchor, b);
		wf = ui_rect(win, "frame");
		if (!ui_ctlPanel) {
			/* titled | closable | NSUtilityWindowMask (1 << 4), buffered */
			ui_ctlPanel = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(
				ui_m0(UI_C("NSPanel"), "alloc"), UI_S("initWithContentRect:styleMask:backing:defer:"),
				ui_ctlR(0, 0, size.width, size.height), 1UL | 2UL | 16UL, 2UL, 1);
			ui_ctlBool(ui_ctlPanel, "setReleasedWhenClosed:", 0);
			ui_ctlBool(ui_ctlPanel, "setHidesOnDeactivate:", 1);
			ui_ctlBool(ui_ctlPanel, "setFloatingPanel:", 1);
		}
		ui_m1(ui_ctlPanel, "setContentView:", content);
		((void (*)(id, SEL, NSSize))objc_msgSend)(ui_ctlPanel, UI_S("setContentSize:"), size);
		f = ui_rect(ui_ctlPanel, "frame");
		f.origin.x = wf.origin.x + a.origin.x + (a.size.width - f.size.width) / 2;
		f.origin.y = wf.origin.y + a.origin.y - f.size.height - 4;
		((void (*)(id, SEL, NSPoint))objc_msgSend)(ui_ctlPanel, UI_S("setFrameOrigin:"), f.origin);
		ui_m1(ui_ctlPanel, "orderFront:", 0);
		UI_CTL_SAY("ui_controls: popover: NSPanel");
		return ui_ctlPanel;
	}
}
__attribute__((unused)) static void uiCtlPopoverClose(id p) {
	if (p && p == ui_ctlPop)
		ui_m0(ui_ctlPop, "close");
	else if (p && p == ui_ctlPanel)
		ui_m1(ui_ctlPanel, "orderOut:", 0);
}

/* ---- 4. recessed filter bar ----------------------------------------------------------------------------------------- */
__attribute__((unused)) static id uiCtlFilterBar(id view, NSRect r, const char **titles, int n, id target, SEL action) {
	id bar = ui_ctlNewView(r);
	CGFloat x = 0;
	int i;
	for (i = 0; i < n; i++) {
		id b = ui_ctlNewButton(ui_ctlR(x, 0, 60, r.size.height));
		NSSize cs;
		ui_ctlInt(b, "setButtonType:", 1);                           /* NSPushOnPushOffButton */
		ui_ctlInt(b, "setBezelStyle:", 13);                          /* NSRecessedBezelStyle (10.4) */
		ui_ctlInt(ui_m0(b, "cell"), "setControlSize:", 1);            /* small, as Finder's scope bar */
		ui_m1(b, "setFont:", uiFont(UI_SMALL_BOLD));
		ui_m1(b, "setTitle:", ui_ctlStr(titles[i]));
		ui_ctlBool(b, "setShowsBorderOnlyWhileMouseInside:", 1);
		ui_ctlInt(b, "setTag:", i);
		ui_ctlInt(b, "setState:", i == 0);
		ui_ctlWire(b, target, action);
		cs = ui_cellSize(b);
		ui_setFrame(b, ui_ctlR(x, (r.size.height - cs.height) / 2, cs.width, cs.height));
		x += cs.width + UI_GAP / 2;
		ui_ctlAdd(bar, b);
	}
	if (x - UI_GAP / 2 > r.size.width)
		UI_CTL_SAY("ui_controls: filter bar needs %.0f, has %.0f", (double)(x - UI_GAP / 2), (double)r.size.width);
	ui_ctlAdd(view, bar);
	return bar;
}
__attribute__((unused)) static int uiCtlFilterPick(id sender) {
	id subs;
	unsigned long i, n;
	if (!ui_isKind(sender, "NSButton"))
		return -1;
	subs = ui_m0(ui_m0(sender, "superview"), "subviews");
	n = ui_count(subs);
	for (i = 0; i < n; i++) {
		id b = ui_at(subs, i);
		if (ui_isKind(b, "NSButton"))
			ui_ctlInt(b, "setState:", b == sender);
	}
	return (int)ui_ctlLong(sender, "tag");
}

/* ---- 5. combo button, pop-up + button below 13 ---------------------------------------------------------------------- */
#define UI_CTL_COMBO_MAX 16
static struct { id combo, popup; long cur; } ui_ctlCb[UI_CTL_COMBO_MAX];
static int ui_ctlCbn;
__attribute__((unused)) static id uiCtlComboButton(id view, NSRect r, const char *title, id menu, id target, SEL action) {
	id CB = UI_C("NSComboButton"), items = ui_m0(menu, "itemArray");
	unsigned long i, n = ui_count(items);
	long first = n ? ui_ctlLong(ui_at(items, 0), "tag") : 0;
	if (ui_ctlCbn >= UI_CTL_COMBO_MAX)
		return 0;
	if (CB && ui_responds(CB, "comboButtonWithTitle:menu:target:action:")) {
		id cb = ((id (*)(id, SEL, id, id, id, SEL))objc_msgSend)(CB, UI_S("comboButtonWithTitle:menu:target:action:"),
			ui_ctlStr(title), menu, target, action);
		NSSize cs = {0, 0};
		for (i = 0; i < n; i++)                                         /* each kind in the arrow's menu runs at once */
			ui_ctlWire(ui_at(items, i), target, action);
		if (ui_responds(cb, "setStyle:"))
			ui_ctlInt(cb, "setStyle:", 0);                            /* NSComboButtonStyleSplit */
		if (ui_responds(cb, "intrinsicContentSize"))
			cs = ((NSSize (*)(id, SEL))objc_msgSend)(cb, UI_S("intrinsicContentSize"));
		if (cs.width > 0 && cs.width < r.size.width) {                  /* keep the right edge: the action goes rightmost */
			r.origin.x += r.size.width - cs.width;
			r.size.width = cs.width;
		}
		if (cs.height > 0 && cs.height < r.size.height) {               /* the OS's height, centred in r */
			r.origin.y += (r.size.height - cs.height) / 2;
			r.size.height = cs.height;
		}
		ui_setFrame(cb, r);
		ui_m1(view, "addSubview:", cb);                                 /* autoreleased: the superview keeps it */
		ui_ctlCb[ui_ctlCbn].combo = cb;
		ui_ctlCb[ui_ctlCbn].popup = 0;
		ui_ctlCb[ui_ctlCbn++].cur = first;
		UI_CTL_SAY("ui_controls: combo: NSComboButton");
		return cb;
	} else {
		id b = ui_ctlNewButton(r), pop;
		NSSize bs, ps;
		ui_ctlInt(b, "setBezelStyle:", 1);                            /* NSRoundedBezelStyle */
		ui_m1(b, "setTitle:", ui_ctlStr(title));
		ui_m1(b, "setFont:", uiFont(UI_REGULAR));
		ui_ctlWire(b, target, action);
		bs = ui_cellSize(b);
		if (bs.width < 80) bs.width = 80;
		ui_setFrame(b, ui_ctlR(r.origin.x + r.size.width - bs.width, r.origin.y, bs.width, r.size.height));
		pop = ((id (*)(id, SEL, NSRect, BOOL))objc_msgSend)(ui_m0(UI_C("NSPopUpButton"), "alloc"),
			UI_S("initWithFrame:pullsDown:"), r, 0);
		for (i = 0; i < n; i++)                                         /* picking only chooses: the button runs it */
			ui_ctlSel(ui_at(items, i), "setAction:", 0);
		ui_m1(pop, "setMenu:", menu);
		ui_m1(pop, "setFont:", uiFont(UI_REGULAR));
		ui_ctlInt(pop, "selectItemAtIndex:", 0);
		ps = ui_cellSize(pop);
		if (ps.width > r.size.width - bs.width - UI_GAP)
			ps.width = r.size.width - bs.width - UI_GAP;
		ui_setFrame(pop, ui_ctlR(r.origin.x + r.size.width - bs.width - UI_GAP - ps.width, r.origin.y, ps.width, r.size.height));
		ui_ctlAdd(view, pop);
		ui_ctlAdd(view, b);
		ui_ctlCb[ui_ctlCbn].combo = b;
		ui_ctlCb[ui_ctlCbn].popup = pop;
		ui_ctlCb[ui_ctlCbn++].cur = first;
		UI_CTL_SAY("ui_controls: combo: NSButton + NSPopUpButton");
		return b;
	}
}
__attribute__((unused)) static int uiCtlComboKind(id combo, id sender) {
	int i;
	for (i = 0; i < ui_ctlCbn; i++)
		if (ui_ctlCb[i].combo == combo)
			break;
	if (i == ui_ctlCbn)
		return -1;
	if (ui_isKind(sender, "NSMenuItem"))
		ui_ctlCb[i].cur = ui_ctlLong(sender, "tag");                    /* picked in the arrow's menu: run it, remember it */
	else if (ui_isKind(ui_ctlCb[i].popup, "NSPopUpButton"))
		ui_ctlCb[i].cur = ui_ctlLong(ui_m0(ui_ctlCb[i].popup, "selectedItem"), "tag");
	return (int)ui_ctlCb[i].cur;
}

/* ---- 6. colour well ------------------------------------------------------------------------------------------------- */
__attribute__((unused)) static id uiCtlColorWell(id view, NSRect r, id colour, id target, SEL action) {
	id w = ui_ctlNewColorWell(r);
	if (colour)
		ui_m1(w, "setColor:", colour);
	ui_ctlWire(w, target, action);
	if (ui_responds(w, "setColorWellStyle:")) {
		NSSize cs = {0, 0};
		ui_ctlInt(w, "setColorWellStyle:", 1);                       /* NSColorWellStyleMinimal */
		if (ui_responds(w, "intrinsicContentSize"))
			cs = ((NSSize (*)(id, SEL))objc_msgSend)(w, UI_S("intrinsicContentSize"));
		if (cs.width > 0 && cs.height > 0 && cs.width <= r.size.width && cs.height <= r.size.height)
			ui_setFrame(w, ui_ctlR(r.origin.x, r.origin.y + (r.size.height - cs.height) / 2, cs.width, cs.height));
		UI_CTL_SAY("ui_controls: colour well: minimal");
	} else
		ui_ctlBool(w, "setBordered:", 1);
	ui_ctlAdd(view, w);
	return w;
}

/* ---- 7. SF Symbols ---------------------------------------------------------------------------------------------------- */
__attribute__((unused)) static id uiCtlSymbol(const char *name, id fallback, const char *desc) {
	id I = UI_C("NSImage");
	if (ui_responds(I, "imageWithSystemSymbolName:accessibilityDescription:")) {
		id img = ((id (*)(id, SEL, id, id))objc_msgSend)(I, UI_S("imageWithSystemSymbolName:accessibilityDescription:"),
			ui_ctlStr(name), desc ? ui_ctlStr(desc) : 0);
		if (img)
			return img;
		UI_CTL_SAY("ui_controls: no symbol %s on this OS", name);
	}
	if (fallback)                                                       /* a copy: a shared named image stays as it is */
		fallback = ui_m0(ui_m0(fallback, "copy"), "autorelease");
	if (fallback && ui_responds(fallback, "setTemplate:"))
		ui_ctlBool(fallback, "setTemplate:", 1);
	if (fallback && desc && ui_responds(fallback, "setAccessibilityDescription:"))
		ui_m1(fallback, "setAccessibilityDescription:", ui_ctlStr(desc));
	return fallback;
}

/* ---- 8. grouped inset rows, titled box below 11 --------------------------------------------------------------------- */
#define UI_CTL_GROUP_MAX 32
static struct { id box, content; int inset, rows; } ui_ctlGr[UI_CTL_GROUP_MAX];
static int ui_ctlGrn;
__attribute__((unused)) static id uiCtlGroup(id view, NSRect r, const char *title) {
	id box, content;
	int inset = ui_ctlDarwin() >= 20;
	if (ui_ctlGrn >= UI_CTL_GROUP_MAX)
		return 0;
	if (inset) {
		id h = ui_ctlNewTextField(r);
		NSSize hs;
		NSRect br = r;
		ui_m1(h, "setStringValue:", ui_ctlStr(title));
		ui_ctlBool(h, "setBezeled:", 0);
		ui_ctlBool(h, "setDrawsBackground:", 0);
		ui_ctlBool(h, "setEditable:", 0);
		ui_ctlBool(h, "setSelectable:", 0);
		ui_m1(h, "setFont:", uiFont(UI_SMALL_BOLD));
		ui_m1(h, "setTextColor:", uiTextColor());
		hs = ui_cellSize(h);
		br.size.height -= hs.height + 4;
		if (((BOOL (*)(id, SEL))objc_msgSend)(view, UI_S("isFlipped"))) {
			ui_setFrame(h, ui_ctlR(r.origin.x + 4, r.origin.y, r.size.width - 4, hs.height));
			br.origin.y += hs.height + 4;
		} else
			ui_setFrame(h, ui_ctlR(r.origin.x + 4, r.origin.y + r.size.height - hs.height, r.size.width - 4, hs.height));
		ui_ctlAdd(view, h);
		box = ui_ctlNewBox(br);
		ui_ctlInt(box, "setTitlePosition:", 0);                      /* NSNoTitle: 11+ draws the rounded group */
		((void (*)(id, SEL, NSSize))objc_msgSend)(box, UI_S("setContentViewMargins:"), (NSSize){0, 0});
		UI_CTL_SAY("ui_controls: group: inset rows");
	} else {
		box = ui_ctlNewBox(r);
		ui_ctlInt(box, "setTitlePosition:", 2);                      /* NSAtTop */
		ui_m1(box, "setTitle:", ui_ctlStr(title));
		UI_CTL_SAY("ui_controls: group: titled box");
	}
	ui_ctlAdd(view, box);
	content = ui_m0(box, "contentView");
	ui_ctlGr[ui_ctlGrn].box = box;
	ui_ctlGr[ui_ctlGrn].content = content;
	ui_ctlGr[ui_ctlGrn].inset = inset;
	ui_ctlGr[ui_ctlGrn++].rows = 0;
	return content;
}
static int ui_ctlGroupOf(id content) {
	int i;
	for (i = 0; i < ui_ctlGrn; i++)
		if (ui_ctlGr[i].content == content)
			return i;
	return -1;
}
/* rows from the top of the (unflipped) content view: 36 pt in the inset group, 28 in the titled box */
__attribute__((unused)) static NSRect uiCtlGroupRowRect(id group) {
	int g = ui_ctlGroupOf(group);
	NSRect b = ui_rect(group, "bounds");
	CGFloat h, in;
	if (g < 0)
		return b;
	h = ui_ctlGr[g].inset ? 36 : 28;
	in = ui_ctlGr[g].inset ? 10 : 8;
	if (ui_ctlGr[g].inset && ui_ctlGr[g].rows > 0) {                    /* the hairline between two rows */
		id sep = ui_ctlNewBox(ui_ctlR(in, b.size.height - ui_ctlGr[g].rows * h, b.size.width - 2 * in, 1));
		ui_ctlInt(sep, "setBoxType:", 2);                            /* NSBoxSeparator */
		ui_ctlAdd(group, sep);
	}
	ui_ctlGr[g].rows++;
	return ui_ctlR(in, b.size.height - ui_ctlGr[g].rows * h, b.size.width - 2 * in, h);
}
__attribute__((unused)) static id uiCtlGroupRow(id group, const char *label, id control) {
	int g = ui_ctlGroupOf(group);
	NSRect row, cf, lf;
	id l;
	NSSize ls;
	char b[256];
	if (g < 0 || !control)                                              /* before taking a row: no empty row or separator */
		return 0;
	row = uiCtlGroupRowRect(group);
	l = ui_ctlNewTextField(row);
	snprintf(b, sizeof(b), ui_ctlGr[g].inset ? "%s" : "%s:", label ? label : "");
	ui_m1(l, "setStringValue:", ui_ctlStr(b));
	ui_ctlBool(l, "setBezeled:", 0);
	ui_ctlBool(l, "setDrawsBackground:", 0);
	ui_ctlBool(l, "setEditable:", 0);
	ui_ctlBool(l, "setSelectable:", 0);
	ui_m1(l, "setFont:", uiFont(UI_REGULAR));
	ui_m1(l, "setTextColor:", uiTextColor());
	ui_ctlInt(ui_m0(l, "cell"), "setLineBreakMode:", 4);              /* NSLineBreakByTruncatingTail */
	ls = ui_cellSize(l);
	cf = ui_rect(control, "frame");
	cf.origin.y = row.origin.y + (row.size.height - cf.size.height) / 2;
	lf.size.height = ls.height;
	lf.origin.y = row.origin.y + (row.size.height - ls.height) / 2;
	if (ui_ctlGr[g].inset) {                                            /* label left, control right */
		cf.origin.x = row.origin.x + row.size.width - cf.size.width;
		lf.origin.x = row.origin.x;
		lf.size.width = cf.origin.x - UI_GAP - row.origin.x;
	} else {                                                            /* "Label:" right-aligned in a 40 % column */
		CGFloat col = row.size.width * 0.4;
		ui_ctlInt(l, "setAlignment:", 1);                             /* NSRightTextAlignment (10.4 value) */
		lf.origin.x = row.origin.x;
		lf.size.width = col;
		cf.origin.x = row.origin.x + col + UI_GAP;
		if (cf.size.width > row.size.width - col - UI_GAP)
			cf.size.width = row.size.width - col - UI_GAP;
	}
	if (ls.width > lf.size.width)
		UI_CTL_SAY("ui_controls: row label \"%s\" needs %.0f, has %.0f", b, (double)ls.width, (double)lf.size.width);
	ui_setFrame(l, lf);
	ui_setFrame(control, cf);
	ui_ctlAdd(group, l);
	ui_m1(group, "addSubview:", control);                              /* moves it; the caller keeps its own reference */
	return l;
}

/* ---- 9. menu section headers and badges ------------------------------------------------------------------------------ */
__attribute__((unused)) static id uiCtlMenuHeader(id menu, const char *title) {
	id MI = UI_C("NSMenuItem"), it;
	if (ui_responds(MI, "sectionHeaderWithTitle:")) {
		it = ui_m1(MI, "sectionHeaderWithTitle:", ui_ctlStr(title));
		ui_m1(menu, "addItem:", it);
		return it;
	}
	it = ((id (*)(id, SEL, id, SEL, id))objc_msgSend)(ui_m0(MI, "alloc"), UI_S("initWithTitle:action:keyEquivalent:"),
		ui_ctlStr(title), 0, ui_ctlStr(""));
	ui_ctlBool(it, "setEnabled:", 0);
	ui_m1(menu, "addItem:", it);
	ui_m0(it, "release");
	return it;
}
#define UI_CTL_BADGE_MAX 32
static struct { id item; char title[128]; } ui_ctlBd[UI_CTL_BADGE_MAX];
static int ui_ctlBdn;
__attribute__((unused)) static void uiCtlMenuBadge(id item, int count) {
	id B = UI_C("NSMenuItemBadge");
	char t[160];
	int i;
	if (!item)
		return;
	if (B && ui_responds(item, "setBadge:")) {
		id bd = count > 0 ? ((id (*)(id, SEL, long))objc_msgSend)(ui_m0(B, "alloc"), UI_S("initWithCount:"), (long)count) : 0;
		ui_m1(item, "setBadge:", bd);
		if (bd)
			ui_m0(bd, "release");
		return;
	}
	for (i = 0; i < ui_ctlBdn; i++)                                     /* the item's own title, before any " (n)" */
		if (ui_ctlBd[i].item == item)
			break;
	if (i == ui_ctlBdn) {
		id s = ui_m0(item, "title");
		const char *u = s ? ((const char *(*)(id, SEL))objc_msgSend)(s, UI_S("UTF8String")) : "";
		if (ui_ctlBdn >= UI_CTL_BADGE_MAX)
			return;
		ui_ctlBd[i].item = item;
		snprintf(ui_ctlBd[i].title, sizeof(ui_ctlBd[i].title), "%s", u ? u : "");
		ui_ctlBdn++;
	}
	if (count > 0)
		snprintf(t, sizeof(t), "%s (%d)", ui_ctlBd[i].title, count);
	else
		snprintf(t, sizeof(t), "%s", ui_ctlBd[i].title);
	ui_m1(item, "setTitle:", ui_ctlStr(t));
}

/* ---- 10. Tahoe: neutral value, glass, compact metrics, large buttons -------------------------------------------------- */
__attribute__((unused)) static void uiCtlNeutral(id slider, double v) {
	if (ui_responds(slider, "setNeutralValue:"))
		ui_ctlDouble(slider, "setNeutralValue:", v);
}
__attribute__((unused)) static id uiCtlGlass(id view, NSRect r) {
	NSRect in = ui_ctlR(0, 0, r.size.width, r.size.height);
	if (UI_C("NSGlassEffectView")) {
		id g = ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSGlassEffectView"), "alloc"), UI_S("initWithFrame:"), r);
		id c = ui_ctlNewView(in);
		ui_ctlInt(c, "setAutoresizingMask:", 18);                     /* width + height sizable: follows a resized OSD */
		if (ui_responds(g, "setContentView:")) {
			ui_m1(g, "setContentView:", c);
			ui_m0(c, "release");
			ui_ctlAdd(view, g);
			UI_CTL_SAY("ui_controls: glass: NSGlassEffectView");
			return c;
		}
		ui_m0(c, "release");
		ui_m0(g, "release");
	}
	if (UI_C("NSVisualEffectView")) {
		id v = ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSVisualEffectView"), "alloc"), UI_S("initWithFrame:"), r);
		ui_ctlInt(v, "setMaterial:", ui_ctlDarwin() >= 18 ? 13 : 0);  /* HUDWindow (10.14) : AppearanceBased */
		ui_ctlInt(v, "setBlendingMode:", 0);                          /* behind window */
		ui_ctlInt(v, "setState:", 1);                                 /* active */
		ui_ctlAdd(view, v);
		UI_CTL_SAY("ui_controls: glass: NSVisualEffectView");
		return v;
	}
	{
		id p = ui_ctlNewView(r);
		ui_ctlAdd(view, p);
		return p;
	}
}
__attribute__((unused)) static void uiCtlGlassButton(id b) {
	if (b)
		ui_ctlInt(b, "setBezelStyle:", ui_ctlDarwin() >= 25 ? 16 : 1);    /* NSBezelStyleGlass : NSRoundedBezelStyle */
}
__attribute__((unused)) static void uiCtlCompact(id o) {
	if (ui_isKind(o, "NSWindow"))
		o = ui_m0(o, "contentView");
	if (ui_responds(o, "setPrefersCompactControlSizeMetrics:"))
		ui_ctlBool(o, "setPrefersCompactControlSizeMetrics:", 1);
}
__attribute__((unused)) static void uiCtlBigButton(id b) {
	int d = ui_ctlDarwin();
	unsigned long sz = d >= 25 ? 4 : 3;                                 /* NSControlSizeExtraLarge (26) : Large (11) */
	NSRect f, g;
	NSSize cs;
	CGFloat fs;
	if (!b || d < 20)
		return;
	f = ui_rect(b, "frame");
	ui_ctlInt(ui_m0(b, "cell"), "setControlSize:", (long)sz);
	fs = ((CGFloat (*)(id, SEL, unsigned long))objc_msgSend)(UI_C("NSFont"), UI_S("systemFontSizeForControlSize:"), sz);
	ui_m1(b, "setFont:", ((id (*)(id, SEL, CGFloat))objc_msgSend)(UI_C("NSFont"), UI_S("systemFontOfSize:"), fs));
	cs = ui_cellSize(b);
	g = f;
	if (cs.width > g.size.width) g.size.width = cs.width;
	if (cs.height > g.size.height) g.size.height = cs.height;
	g.origin.x = f.origin.x + f.size.width - g.size.width;               /* keep the right edge */
	if (((BOOL (*)(id, SEL))objc_msgSend)(ui_m0(b, "superview"), UI_S("isFlipped")))
		g.origin.y = f.origin.y + f.size.height - g.size.height;        /* keep the bottom edge */
	ui_setFrame(b, g);
	UI_CTL_SAY("ui_controls: big button: control size %lu", sz);
}

#endif /* UI_CONTROLS_H */
