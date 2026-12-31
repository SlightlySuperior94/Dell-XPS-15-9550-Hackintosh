/* ui_native.h: shared native-UI helpers for the 5920G apps (pane, menu app, Install Acer EFI, USB Installer Maker,
   Collect Logs). Rules: research/acer-mac-ui/SKILL.md ("acer-mac-ui-design").

   Include it after the file's own runtime declarations (id, SEL, BOOL, CGFloat, NSSize, NSRect, objc_msgSend,
   objc_getClass, sel_registerName), e.g. #include "../common/ui_native.h". Everything here is static and prefixed
   ui_ / UI_, so it does not clash with each app's own m0 / S / C / grey helpers.

   Tiger-safe: only NSView/NSControl/NSCell API from 10.0-10.4 is used unconditionally; newer colours are looked up with
   respondsToSelector:.

   uiFitTree(view): after a window or pane is built, widens every titled push button, checkbox and radio button whose
   frame is narrower than the text the running OS needs (Tahoe's controls and fonts are larger than the frames were
   planned for), into free space only: away from the nearer window edge, never over a sibling control, never past the
   20 pt margin. It also lifts a control's height to the OS's own minimum, centred on the old frame. Pop-ups are left
   alone (they truncate their title in the middle by themselves). Set UI_FIT_LOG=1 in the environment to print every
   control it changed or could not fit, and every wrapped label whose text is taller than its frame. */
#ifndef UI_NATIVE_H
#define UI_NATIVE_H

extern char *getenv(const char *name);
extern void syslog(int pri, const char *fmt, ...);    /* in the apps' libSystem stub; Console shows it on every OS */
#include "xps_log.h"                             /* quiet1: only on a Troubleshooting install */
#define UI_SAY(...) do { char ui_b_[256]; snprintf(ui_b_, sizeof(ui_b_), __VA_ARGS__); syslog(5, "%s", ui_b_); } while (0)

static SEL UI_S(const char *n) { return sel_registerName(n); }
static id UI_C(const char *n) { return (id)objc_getClass(n); }
static id ui_m0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, UI_S(s)); }
__attribute__((unused)) static id ui_m1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, UI_S(s), a); }
static BOOL ui_responds(id o, const char *s) {
	return o && ((BOOL (*)(id, SEL, SEL))objc_msgSend)(o, UI_S("respondsToSelector:"), UI_S(s));
}
static BOOL ui_isKind(id o, const char *cls) {
	id c = UI_C(cls);
	return o && c && ((BOOL (*)(id, SEL, id))objc_msgSend)(o, UI_S("isKindOfClass:"), c);
}
static unsigned long ui_count(id arr) { return arr ? ((unsigned long (*)(id, SEL))objc_msgSend)(arr, UI_S("count")) : 0; }
static id ui_at(id arr, unsigned long i) { return ((id (*)(id, SEL, unsigned long))objc_msgSend)(arr, UI_S("objectAtIndex:"), i); }

#if defined(__arm64__) || defined(__aarch64__)
static NSRect ui_rect(id o, const char *s) { return ((NSRect (*)(id, SEL))objc_msgSend)(o, UI_S(s)); }
#else
extern void objc_msgSend_stret(void);
static NSRect ui_rect(id o, const char *s) { return ((NSRect (*)(id, SEL))objc_msgSend_stret)(o, UI_S(s)); }
#endif
__attribute__((unused)) static NSSize ui_cellSize(id ctl) {
	id cell = ui_m0(ctl, "cell");
	NSSize z = {0, 0};
	return cell ? ((NSSize (*)(id, SEL))objc_msgSend)(cell, UI_S("cellSize")) : z;
}
static void ui_setFrame(id v, NSRect r) { ((void (*)(id, SEL, NSRect))objc_msgSend)(v, UI_S("setFrame:"), r); }

/* ---- fonts by role (13 regular, 11 small, 9 mini, 10 label): never a size picked by eye ---- */
enum { UI_REGULAR, UI_SMALL, UI_MINI, UI_LABEL, UI_SMALL_BOLD };
__attribute__((unused)) static id uiFont(int role) {
	id F = UI_C("NSFont");
	CGFloat sz;
	switch (role) {
	case UI_SMALL: case UI_SMALL_BOLD: sz = ((CGFloat (*)(id, SEL))objc_msgSend)(F, UI_S("smallSystemFontSize")); break;
	case UI_MINI:  sz = ((CGFloat (*)(id, SEL, unsigned long))objc_msgSend)(F, UI_S("systemFontSizeForControlSize:"), 2UL); break;
	case UI_LABEL: sz = ((CGFloat (*)(id, SEL))objc_msgSend)(F, UI_S("labelFontSize"));
	               return ((id (*)(id, SEL, CGFloat))objc_msgSend)(F, UI_S("labelFontOfSize:"), sz);
	default:       sz = ((CGFloat (*)(id, SEL))objc_msgSend)(F, UI_S("systemFontSize")); break;
	}
	return ((id (*)(id, SEL, CGFloat))objc_msgSend)(F, UI_S(role == UI_SMALL_BOLD ? "boldSystemFontOfSize:" : "systemFontOfSize:"), sz);
}

/* ---- text colours that follow the running OS (Dark Mode on 10.14+) ---- */
__attribute__((unused)) static id uiTextColor(void) { return ui_m0(UI_C("NSColor"), "controlTextColor"); }
__attribute__((unused)) static id uiSecondaryColor(void) {
	id N = UI_C("NSColor");
	return ui_m0(N, ui_responds(N, "secondaryLabelColor") ? "secondaryLabelColor" : "disabledControlTextColor");
}

/* ---- fitting ---- */
static int ui_log(void) { static int l = -1; if (l < 0) { const char *e = getenv("UI_FIT_LOG"); l = e && *e == '1'; } return l; }
static const char *ui_title(id ctl) {
	id t = ui_responds(ctl, "title") ? ui_m0(ctl, "title") : 0;
	return t ? ((const char *(*)(id, SEL))objc_msgSend)(t, UI_S("UTF8String")) : "";
}
#define UI_MARGIN 20.0
#define UI_GAP 8.0
static int ui_vOverlap(NSRect a, NSRect b) {
	return a.origin.y < b.origin.y + b.size.height && b.origin.y < a.origin.y + a.size.height;
}
/* free room to the right (dir 1) or left (dir -1) of r inside its superview, stopping UI_GAP short of any sibling in the
   same horizontal band and UI_MARGIN short of the edge */
static CGFloat ui_room(id sup, id self_, NSRect r, int dir) {
	NSRect b = ui_rect(sup, "bounds");
	CGFloat lim = dir > 0 ? b.size.width - UI_MARGIN - (r.origin.x + r.size.width) : r.origin.x - UI_MARGIN;
	id subs = ui_m0(sup, "subviews");
	unsigned long n = ui_count(subs), i;
	for (i = 0; i < n; i++) {
		id s = ui_at(subs, i);
		NSRect f;
		CGFloat gap;
		if (s == self_ || (ui_responds(s, "isHidden") && ((BOOL (*)(id, SEL))objc_msgSend)(s, UI_S("isHidden"))))
			continue;
		if (ui_isKind(s, "NSBox") && !ui_isKind(s, "NSControl"))   /* a group box behind the controls is not in the way */
			continue;
		f = ui_rect(s, "frame");
		if (!ui_vOverlap(f, r))
			continue;
		gap = dir > 0 ? f.origin.x - (r.origin.x + r.size.width) : r.origin.x - (f.origin.x + f.size.width);
		if (gap < -0.5)                                            /* on the other side of (or under) the control */
			continue;
		gap -= UI_GAP;                                             /* a neighbour already closer than UI_GAP leaves no room */
		if (gap < lim)
			lim = gap;
	}
	return lim > 0 ? lim : 0;
}
static int ui_hOverlap(NSRect a, NSRect b) {
	return a.origin.x < b.origin.x + b.size.width && b.origin.x < a.origin.x + a.size.width;
}
/* free room below (dir -1, smaller y) or above (dir 1, larger y) r in frame coordinates, stopping UI_VGAP short of any
   sibling in the same vertical band and at the superview's edge; works for flipped and unflipped views alike */
#define UI_VGAP 2.0
static CGFloat ui_vroom(id sup, id self_, NSRect r, int dir) {
	NSRect b = ui_rect(sup, "bounds");
	CGFloat lim = dir > 0 ? b.size.height - (r.origin.y + r.size.height) : r.origin.y;
	id subs = ui_m0(sup, "subviews");
	unsigned long n = ui_count(subs), i;
	for (i = 0; i < n; i++) {
		id s = ui_at(subs, i);
		NSRect f;
		CGFloat gap;
		if (s == self_ || (ui_responds(s, "isHidden") && ((BOOL (*)(id, SEL))objc_msgSend)(s, UI_S("isHidden"))))
			continue;
		if (ui_isKind(s, "NSBox") && !ui_isKind(s, "NSControl"))
			continue;
		f = ui_rect(s, "frame");
		if (!ui_hOverlap(f, r))
			continue;
		gap = dir > 0 ? f.origin.y - (r.origin.y + r.size.height) : r.origin.y - (f.origin.y + f.size.height);
		if (gap < -0.5)
			continue;
		gap -= UI_VGAP;
		if (gap < lim)
			lim = gap;
	}
	return lim > 0 ? lim : 0;
}
__attribute__((unused)) static int uiFit(id ctl) {
	id sup = ui_m0(ctl, "superview");
	NSRect r, b;
	NSSize need;
	CGFloat d, right, left, dh;
	int changed = 0;
	if (!sup || !ui_isKind(ctl, "NSButton") || ui_isKind(ctl, "NSPopUpButton"))
		return 0;
	if (!*ui_title(ctl))                                          /* image-only button */
		return 0;
	r = ui_rect(ctl, "frame");
	need = ui_cellSize(ctl);
	if (need.height > r.size.height + 0.5) {                      /* Tahoe: taller controls, keep the centre line */
		CGFloat lo, hi, down, up;
		dh = need.height - r.size.height;
		lo = ui_vroom(sup, ctl, r, -1);                           /* never grow into a sibling above or below */
		hi = ui_vroom(sup, ctl, r, 1);
		down = dh / 2 < lo ? dh / 2 : lo;
		up = dh - down < hi ? dh - down : hi;
		if (down + up < dh - 0.5) {                               /* one side short: give the rest to the other */
			CGFloat more = dh - down - up;
			down += more < lo - down ? more : lo - down;
		}
		if (down + up > 0.5) {
			r.origin.y -= down;
			r.size.height += down + up;
			changed = 1;
		}
		if (dh - down - up > 0.5 && ui_log())
			UI_SAY("ui_native: \"%s\" kept %.0f pt under the OS height (no room)", ui_title(ctl), (double)(dh - down - up));
	}
	d = need.width - r.size.width;
	if (d > 0.5) {
		b = ui_rect(sup, "bounds");
		right = ui_room(sup, ctl, r, 1);
		left = ui_room(sup, ctl, r, -1);
		if (r.origin.x + r.size.width / 2 > b.size.width / 2) {   /* right half: grow towards the left first */
			CGFloat a = d < left ? d : left;
			r.origin.x -= a; r.size.width += a; d -= a;
			a = d < right ? d : right;
			r.size.width += a; d -= a;
		} else {
			CGFloat a = d < right ? d : right;
			r.size.width += a; d -= a;
			a = d < left ? d : left;
			r.origin.x -= a; r.size.width += a; d -= a;
		}
		changed = 1;
		if (d > 0.5 && ui_log())
			UI_SAY("ui_native: \"%s\" still %.0f pt short", ui_title(ctl), (double)d);
	}
	if (changed) {
		ui_setFrame(ctl, r);
		if (ui_log())
			UI_SAY("ui_native: fitted \"%s\" to %.0f x %.0f", ui_title(ctl), (double)r.size.width, (double)r.size.height);
	}
	return changed;
}
static void ui_checkLabel(id t) {
	id cell;
	NSRect r;
	NSSize need;
	if (!ui_log() || !ui_isKind(t, "NSTextField"))
		return;
	cell = ui_m0(t, "cell");
	if (!ui_responds(cell, "cellSizeForBounds:"))
		return;
	r = ui_rect(t, "frame");
	r.size.height = 10000;
	need = ((NSSize (*)(id, SEL, NSRect))objc_msgSend)(cell, UI_S("cellSizeForBounds:"), r);
	if (need.height > ui_rect(t, "frame").size.height + 1.5) {
		id s = ui_m0(t, "stringValue");
		UI_SAY("ui_native: label clipped (needs %.0f pt): %.60s", (double)need.height,
			s ? ((const char *(*)(id, SEL))objc_msgSend)(s, UI_S("UTF8String")) : "");
	}
}
/* walks the view tree, including every tab of a tab view (not only the one showing) */
__attribute__((unused)) static int uiFitTree(id view) {
	int n = 0;
	unsigned long i, c;
	id subs;
	if (!view)
		return 0;
	if (ui_isKind(view, "NSTabView")) {
		id items = ui_m0(view, "tabViewItems");
		for (i = 0, c = ui_count(items); i < c; i++)
			n += uiFitTree(ui_m0(ui_at(items, i), "view"));
		return n;
	}
	subs = ui_m0(view, "subviews");
	for (i = 0, c = ui_count(subs); i < c; i++) {
		id s = ui_at(subs, i);
		if (ui_isKind(s, "NSButton"))
			n += uiFit(s);
		else if (ui_isKind(s, "NSTextField"))
			ui_checkLabel(s);
		else if (!ui_isKind(s, "NSScrollView"))
			n += uiFitTree(s);
	}
	return n;
}

#endif
