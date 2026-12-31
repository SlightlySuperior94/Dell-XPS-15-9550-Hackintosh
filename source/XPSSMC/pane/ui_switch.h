/* ui_switch.h: one on/off setting, drawn the way the running OS draws it.
   macOS 10.15 and later: a native NSSwitch with its own label (System Settings style: label on the left, switch
   right-aligned in the row). 10.4 to 10.14: a native NSButton check box with the title. Owner rule, 10 Dec 2026.

   Include it after ui_native.h (it uses UI_S, UI_C, ui_m0, ui_m1, ui_responds, ui_cellSize, ui_setFrame, ui_rect,
   uiFont, uiTextColor, ui_log, UI_SAY, UI_GAP). Everything here is static and prefixed uiToggle / ui_tg.
   Plain C on the ObjC runtime, no Foundation imports, safe on i386 ObjC 1 (NSSwitch is only looked up by name).

     id   uiToggle(superview, row, title, target, action, on)  make it; row is the whole line the setting may use
     int  uiToggleOn(t)                     1 if on (also works on the action's sender, either kind)
     void uiToggleSet(t, on)                set without firing the action
     void uiToggleEnable(t, on)             enable / dim (the switch's label dims with it)
     void uiToggleHide(t, hidden)
     void uiToggleTip(t, "Help tag")        help tag on the control and its label
     id   uiToggleLabel(t)                  the NSTextField beside a switch, or the check box itself
     int  uiToggleIsSwitch(t)
     void uiToggleSetTitle(t, title)        re-title and re-fit
     void uiToggleFont(t, role)             label font by role (UI_SMALL in small forms: small switch too), re-fit

   The action fires with the switch or the check box as sender; both answer -state, so uiToggleOn(sender) is the same
   code either way. UI_TOGGLE_CHECKBOX=1 in the environment forces check boxes (for side-by-side checks on 10.15+).
   Menus never get switches: NSMenuItem keeps its checkmark on every OS. */
#ifndef UI_SWITCH_H
#define UI_SWITCH_H

#ifndef UI_NATIVE_H
#error "include ui_native.h before ui_switch.h"
#endif

#define UI_TG_MAX 256
static struct { id sw, label; } ui_tg[UI_TG_MAX];
static int ui_tgn;

static id ui_tgStr(const char *s) {
	return ((id (*)(id, SEL, const char *))objc_msgSend)(UI_C("NSString"), UI_S("stringWithUTF8String:"), s ? s : "");
}
static void ui_tgSetInt(id o, const char *sel, long v) { ((void (*)(id, SEL, long))objc_msgSend)(o, UI_S(sel), v); }
static void ui_tgSetBool(id o, const char *sel, BOOL v) { ((void (*)(id, SEL, BOOL))objc_msgSend)(o, UI_S(sel), v); }
static id ui_tgNew(const char *cls, NSRect r) {
	id o = ui_m0(UI_C(cls), "alloc");
	return ((id (*)(id, SEL, NSRect))objc_msgSend)(o, UI_S("initWithFrame:"), r);
}
static void ui_tgAdd(id sup, id v) { ui_m1(sup, "addSubview:", v); ui_m0(v, "release"); }

/* cls-ok(NSSwitch): only made when ui_tgUseSwitch() found the class (UI_C), else a check box */
static int ui_tgUseSwitch(void) {
	static int u = -1;
	if (u < 0) {
		const char *e = getenv("UI_TOGGLE_CHECKBOX");
		u = UI_C("NSSwitch") != 0 && !(e && *e == '1');
	}
	return u;
}
static id ui_tgLabelOf(id t) {
	int i;
	for (i = 0; i < ui_tgn; i++)
		if (ui_tg[i].sw == t)
			return ui_tg[i].label;
	return 0;
}
__attribute__((unused)) static int uiToggleIsSwitch(id t) { return ui_tgLabelOf(t) != 0; }
__attribute__((unused)) static id uiToggleLabel(id t) { id l = ui_tgLabelOf(t); return l ? l : t; }

__attribute__((unused)) static int uiToggleOn(id t) {
	return t && ((long (*)(id, SEL))objc_msgSend)(t, UI_S("state")) != 0;
}
__attribute__((unused)) static void uiToggleSet(id t, int on) { if (t) ui_tgSetInt(t, "setState:", on ? 1 : 0); }

__attribute__((unused)) static void uiToggleEnable(id t, int on) {
	id l = ui_tgLabelOf(t);
	if (!t)
		return;
	ui_tgSetBool(t, "setEnabled:", on ? 1 : 0);
	if (l)
		ui_m1(l, "setTextColor:", on ? uiTextColor() : ui_m0(UI_C("NSColor"), "disabledControlTextColor"));
}
__attribute__((unused)) static void uiToggleHide(id t, int hidden) {
	id l = ui_tgLabelOf(t);
	if (!t)
		return;
	ui_tgSetBool(t, "setHidden:", hidden ? 1 : 0);
	if (l)
		ui_tgSetBool(l, "setHidden:", hidden ? 1 : 0);
}
__attribute__((unused)) static void uiToggleTip(id t, const char *tip) {
	id l = ui_tgLabelOf(t), s = ui_tgStr(tip);
	if (!t)
		return;
	ui_m1(t, "setToolTip:", s);
	if (l)
		ui_m1(l, "setToolTip:", s);
}

/* lay out a switch row: switch right-aligned and centred in the row, label from the left edge up to UI_GAP short of
   the switch, as wide as its text needs (shorter text leaves the row's middle empty, like System Settings) */
static void ui_tgLayoutSwitch(id sw, id label, NSRect row) {
	NSSize ss = {38, 22}, ls;
	NSRect sr, lr;
	CGFloat room;
	if (ui_responds(sw, "intrinsicContentSize"))
		ss = ((NSSize (*)(id, SEL))objc_msgSend)(sw, UI_S("intrinsicContentSize"));
	if (ss.width < 20 || ss.width > 80) ss.width = 38;
	if (ss.height < 12 || ss.height > 40) ss.height = 22;
	sr.size = ss;
	sr.origin.x = row.origin.x + row.size.width - ss.width;
	sr.origin.y = row.origin.y + (row.size.height - ss.height) / 2;
	ui_setFrame(sw, sr);
	ls = ui_cellSize(label);
	room = sr.origin.x - UI_GAP - row.origin.x;
	lr.size.width = ls.width < room ? ls.width + 2 : room;
	lr.size.height = ls.height;
	lr.origin.x = row.origin.x;
	lr.origin.y = row.origin.y + (row.size.height - ls.height) / 2;
	ui_setFrame(label, lr);
	if (ls.width > room && ui_log())
		UI_SAY("ui_switch: label \"%s\" needs %.0f, has %.0f", ui_title(label), (double)ls.width, (double)room);
}
/* lay out a check box row: as wide as the OS's cell needs, capped at the row, centred vertically */
static void ui_tgLayoutCheck(id cb, NSRect row) {
	NSSize cs = ui_cellSize(cb);
	NSRect r = row;
	if (cs.width > 0)
		r.size.width = cs.width < row.size.width ? cs.width : row.size.width;
	if (cs.height > 0 && cs.height < row.size.height) {
		r.origin.y = row.origin.y + (row.size.height - cs.height) / 2;
		r.size.height = cs.height;
	}
	ui_setFrame(cb, r);
	if (cs.width > row.size.width && ui_log())
		UI_SAY("ui_switch: check box \"%s\" needs %.0f, has %.0f", ui_title(cb), (double)cs.width, (double)row.size.width);
}

__attribute__((unused)) static id uiToggle(id sup, NSRect row, const char *title, id target, SEL action, int on) {
	id t;
	if (ui_tgUseSwitch() && ui_tgn < UI_TG_MAX) {
		id label = ui_tgNew("NSTextField", row);
		ui_m1(label, "setStringValue:", ui_tgStr(title));
		ui_tgSetBool(label, "setBezeled:", 0);
		ui_tgSetBool(label, "setBordered:", 0);
		ui_tgSetBool(label, "setDrawsBackground:", 0);
		ui_tgSetBool(label, "setEditable:", 0);
		ui_tgSetBool(label, "setSelectable:", 0);
		ui_m1(label, "setFont:", uiFont(UI_REGULAR));
		ui_m1(label, "setTextColor:", uiTextColor());
		ui_tgSetInt(ui_m0(label, "cell"), "setLineBreakMode:", 4);   /* NSLineBreakByTruncatingTail */
		t = ui_tgNew("NSSwitch", row);
		if (row.size.height < 24)
			ui_tgSetInt(t, "setControlSize:", 1);                     /* NSControlSizeSmall, as in System Settings lists */
		if (ui_responds(t, "setAccessibilityLabel:"))
			ui_m1(t, "setAccessibilityLabel:", ui_tgStr(title));
		ui_tg[ui_tgn].sw = t;
		ui_tg[ui_tgn].label = label;
		ui_tgn++;
		ui_tgLayoutSwitch(t, label, row);
		ui_tgAdd(sup, label);
	} else {
		t = ui_tgNew("NSButton", row);
		ui_tgSetInt(t, "setButtonType:", 3);                          /* NSSwitchButton: the check box */
		ui_m1(t, "setTitle:", ui_tgStr(title));
		ui_m1(t, "setFont:", uiFont(UI_REGULAR));
		ui_tgLayoutCheck(t, row);
	}
	ui_m1(t, "setTarget:", target);
	((void (*)(id, SEL, SEL))objc_msgSend)(t, UI_S("setAction:"), action);
	uiToggleSet(t, on);
	ui_tgAdd(sup, t);
	return t;
}

__attribute__((unused)) static void uiToggleSetTitle(id t, const char *title) {
	id l = ui_tgLabelOf(t);
	if (!t)
		return;
	if (l) {
		NSRect sr = ui_rect(t, "frame"), lr = ui_rect(l, "frame"), row;
		ui_m1(l, "setStringValue:", ui_tgStr(title));
		if (ui_responds(t, "setAccessibilityLabel:"))
			ui_m1(t, "setAccessibilityLabel:", ui_tgStr(title));
		row.origin.x = lr.origin.x;
		row.origin.y = sr.origin.y < lr.origin.y ? sr.origin.y : lr.origin.y;
		row.size.width = sr.origin.x + sr.size.width - lr.origin.x;
		row.size.height = sr.size.height > lr.size.height ? sr.size.height : lr.size.height;
		ui_tgLayoutSwitch(t, l, row);
	} else {
		NSRect r = ui_rect(t, "frame");
		NSRect sup = ui_rect(ui_m0(t, "superview"), "bounds");
		ui_m1(t, "setTitle:", ui_tgStr(title));
		r.size.width = sup.size.width - UI_MARGIN - r.origin.x;      /* let it grow to the margin, then fit */
		ui_tgLayoutCheck(t, r);
	}
}

__attribute__((unused)) static void uiToggleFont(id t, int role) {
	id l = ui_tgLabelOf(t);
	if (!t)
		return;
	ui_m1(l ? l : t, "setFont:", uiFont(role));
	if (!l && role == UI_SMALL)
		ui_tgSetInt(ui_m0(t, "cell"), "setControlSize:", 1);
	if (l && role == UI_SMALL)
		ui_tgSetInt(t, "setControlSize:", 1);
	{
		id s = l ? ui_m0(l, "stringValue") : ui_m0(t, "title");
		const char *u = s ? ((const char *(*)(id, SEL))objc_msgSend)(s, UI_S("UTF8String")) : "";
		char b[256];
		snprintf(b, sizeof(b), "%s", u ? u : "");
		uiToggleSetTitle(t, b);
	}
}

#endif /* UI_SWITCH_H */
