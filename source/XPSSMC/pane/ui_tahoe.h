/* ui_tahoe.h (tahoe1, 17 Dec 2026): the macOS 26 Tahoe / 15 Sequoia layer for the project's apps and panes, on top of
   ui_native.h and ui_controls.h. Plain C on the Objective-C runtime, no SDK; i386 (10.4+), x86_64 (10.6+), arm64 (11+).

   Every call does the native thing of the running OS and nothing on an OS that lacks it. Each newer selector is behind
   a respondsToSelector: test, each newer class behind a lookup, and each Tahoe-only choice behind uiThDesign(), which
   is true only when AppKit itself is drawing the Liquid Glass design for this process (see below). Nothing here draws
   a control, starts a timer or keeps the laptop awake. Research and sources: research/tahoe-ui/RESEARCH.md.

   Include after ui_native.h and ui_controls.h:
       #include "ui_native.h"
       #include "ui_controls.h"
       #include "ui_tahoe.h"

   Liquid Glass is decided per PROCESS by AppKit, from the SDK version recorded in the main executable
   (LC_BUILD_VERSION / LC_VERSION_MIN_MACOSX "sdk" field): 26 or later on macOS 26 = the new design; older = the
   classic design (old control sizes, no glass controls). Below SDK 27, Info.plist UIDesignRequiresCompatibility=YES
   also forces classic. A prefpane runs inside Apple's own host, so it always gets the host's design (glass on 26).
   Apps linked with "-platform_version macos 10.6.0 10.6.0" record SDK 10.6: on 10.14+ they are also kept in the Light
   appearance (Dark Mode needs SDK 10.14+). See RESEARCH.md section 1 for the linker change. */
#ifndef UI_TAHOE_H
#define UI_TAHOE_H

extern void *dlsym(void *handle, const char *symbol);
#define UI_TH_DEFAULT ((void *)-2)                 /* RTLD_DEFAULT */

/* ---- 1. which design and which accessibility settings are in force ---------------------------------------------- */

/* major SDK version recorded in this process's main executable (0 if unknown) */
static int ui_thSdk(void) {
	static int v = -1;
	if (v >= 0)
		return v;
	v = 0;
	const void *(*hdr)(unsigned) = (const void *(*)(unsigned))dlsym(UI_TH_DEFAULT, "_dyld_get_image_header");   /* sym-ok: NULL-tested on the next line */
	const unsigned char *h = hdr ? (const unsigned char *)hdr(0) : 0;   /* image 0 is the main executable */
	if (!h)
		return v;
	unsigned magic = *(const unsigned *)h, ncmds = *(const unsigned *)(h + 16);
	const unsigned char *c = h + (magic == 0xfeedfacfu ? 32 : 28);
	for (unsigned i = 0; i < ncmds && i < 256; i++) {
		unsigned cmd = *(const unsigned *)c, sz = *(const unsigned *)(c + 4);
		if (cmd == 0x32) {                         /* LC_BUILD_VERSION: platform, minos, sdk */
			v = (int)(*(const unsigned *)(c + 16) >> 16);
			break;
		}
		if (cmd == 0x24) {                         /* LC_VERSION_MIN_MACOSX: version, sdk */
			v = (int)(*(const unsigned *)(c + 12) >> 16);
			break;
		}
		if (sz < 8)
			break;
		c += sz;
	}
	return v;
}

/* 1 when AppKit draws this process in the Liquid Glass design (macOS 26+, SDK 26+, no compatibility opt-out) */
__attribute__((unused)) static int uiThDesign(void) {
	static int v = -1;
	if (v >= 0)
		return v;
	v = 0;
	if (ui_ctlDarwin() < 25)
		return v;
	int sdk = ui_thSdk();
	if (sdk && sdk < 26)
		return v;                                  /* classic design on Tahoe */
	if (sdk < 27) {
		id b = ui_m0(UI_C("NSBundle"), "mainBundle");
		id o = b ? ui_m1(b, "objectForInfoDictionaryKey:", ui_ctlStr("UIDesignRequiresCompatibility")) : 0;
		if (o && ui_responds(o, "boolValue") && ((BOOL (*)(id, SEL))objc_msgSend)(o, UI_S("boolValue")))
			return v;
	}
	v = 1;
	return v;
}

/* the system's accessibility display settings (10.10+; 0 on older systems). They can change while running: read them
   when drawing, never cache them across a redraw. */
enum { UI_TH_REDUCE_TRANSPARENCY, UI_TH_INCREASE_CONTRAST, UI_TH_REDUCE_MOTION, UI_TH_NO_COLOUR_ONLY };
__attribute__((unused)) static int uiThA11y(int which) {
	static const char *sel[] = {"accessibilityDisplayShouldReduceTransparency", "accessibilityDisplayShouldIncreaseContrast",
		"accessibilityDisplayShouldReduceMotion", "accessibilityDisplayShouldDifferentiateWithoutColor"};
	id ws = ui_m0(UI_C("NSWorkspace"), "sharedWorkspace");
	if (which < 0 || which > 3 || !ui_responds(ws, sel[which]))   /* sel-ok: 10.10 (reduce motion 10.12) */
		return 0;
	return ((BOOL (*)(id, SEL))objc_msgSend)(ws, UI_S(sel[which])) ? 1 : 0;
}

/* 1 if the view (or, with nil, the app) is drawn Dark, from its effective appearance (10.14+; 0 before) */
__attribute__((unused)) static int uiThDark(id view) {
	id o = view ? view : ui_m0(UI_C("NSApplication"), "sharedApplication");
	id ap = ui_responds(o, "effectiveAppearance") ? ui_m0(o, "effectiveAppearance") : 0;   /* sel-ok: 10.14 */
	if (!ap || !ui_responds(ap, "bestMatchFromAppearancesWithNames:"))
		return 0;
	id names[2] = {ui_ctlStr("NSAppearanceNameAqua"), ui_ctlStr("NSAppearanceNameDarkAqua")};
	id arr = ((id (*)(id, SEL, id *, unsigned long))objc_msgSend)(UI_C("NSArray"), UI_S("arrayWithObjects:count:"), names, 2UL);
	id best = ui_m1(ap, "bestMatchFromAppearancesWithNames:", arr);
	return best && ((BOOL (*)(id, SEL, id))objc_msgSend)(best, UI_S("isEqualToString:"), names[1]);
}

/* an animation length that honours Reduce Motion (0 = jump straight to the end state) */
__attribute__((unused)) static double uiThAnim(double seconds) { return uiThA11y(UI_TH_REDUCE_MOTION) ? 0.0 : seconds; }

/* ---- 2. Liquid Glass surfaces ------------------------------------------------------------------------------------ */

/* Glass for a FLOATING surface only (OSD, a floating button cluster over a graph): never behind a whole page, never
   glass on glass, never inside a view whose alpha is below 1. Returns the view to put content in. style 0 = regular
   (follows the user's Clear / Tinted choice by itself), 1 = clear (only over rich content such as a camera preview).
   tint: nil, or a semantic colour at low alpha for a state (never decoration). Older systems: what uiCtlGlass gives
   (NSVisualEffectView 10.10-15, plain view before). */
__attribute__((unused)) static id uiThGlass(id parent, NSRect r, double radius, int style, id tint) {
	id in = uiCtlGlass(parent, r);
	id g = in ? ui_m0(in, "superview") : 0;
	if (!g || !ui_isKind(g, "NSGlassEffectView"))
		return in;
	if (ui_responds(g, "setCornerRadius:"))      /* sel-ok: NSGlassEffectView 26 */
		((void (*)(id, SEL, CGFloat))objc_msgSend)(g, UI_S("setCornerRadius:"), (CGFloat)radius);
	if (ui_responds(g, "setStyle:"))             /* sel-ok: NSGlassEffectViewStyleRegular 0 / Clear 1 (26.0) */
		ui_ctlInt(g, "setStyle:", style ? 1 : 0);
	if (ui_responds(g, "setTintColor:"))         /* sel-ok: 26 */
		ui_m1(g, "setTintColor:", tint);
	return in;
}

/* A group for two or more glass surfaces that sit near each other (they must share one sampling region, or they look
   wrong). spacing 0 = batch them without merging. Put each uiThGlass in the returned view. Older: a plain view. */
__attribute__((unused)) static id uiThGlassGroup(id parent, NSRect r, double spacing) {
	id k = UI_C("NSGlassEffectContainerView");
	if (k && uiThDesign()) {
		id c = ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(k, "alloc"), UI_S("initWithFrame:"), r);   /* sel-ok: k is nil before 26; NSView initializer */
		id in = c ? ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSView"), "alloc"), UI_S("initWithFrame:"), r) : 0;
		if (c && in) {
			NSRect b = {{0, 0}, r.size};
			ui_setFrame(in, b);
			ui_ctlInt(in, "setAutoresizingMask:", 18);
			if (ui_responds(c, "setSpacing:"))   /* sel-ok: NSGlassEffectContainerView 26 */
				((void (*)(id, SEL, CGFloat))objc_msgSend)(c, UI_S("setSpacing:"), (CGFloat)spacing);
			ui_m1(c, "setContentView:", in);     /* sel-ok: NSGlassEffectContainerView 26 */
			ui_m0(in, "release");
			ui_ctlAdd(parent, c);
			return in;
		}
	}
	id v = ((id (*)(id, SEL, NSRect))objc_msgSend)(ui_m0(UI_C("NSView"), "alloc"), UI_S("initWithFrame:"), r);
	ui_ctlAdd(parent, v);
	return v;
}

/* NSGlassEffectView / glass-bezel buttons can keep the old appearance after Light/Dark changes (Apple forum 800927):
   call from the owner's appearance-change hook. Flips the bezel off and back on; guarded against re-entry. */
__attribute__((unused)) static void uiThGlassButtonRefresh(id b) {
	static int busy;
	if (busy || !uiThDesign() || !ui_responds(b, "bezelStyle"))
		return;
	busy = 1;
	if (((long (*)(id, SEL))objc_msgSend)(b, UI_S("bezelStyle")) == 16) {   /* NSBezelStyleGlass */
		ui_ctlInt(b, "setBezelStyle:", 11);      /* NSBezelStyleToolbar */
		ui_ctlInt(b, "setBezelStyle:", 16);
	}
	busy = 0;
}

/* ---- 3. Tahoe control properties (26.0) --------------------------------------------------------------------------- */

/* tint prominence (NSButton, NSSlider): 0 automatic, 1 none, 2 primary, 3 secondary. Use primary for the one
   preferred action of a window, secondary for a reasonable alternative; leave everything else automatic. On a slider,
   automatic tints a plain slider and leaves a tick-mark slider untinted; 2 forces the tint on a tick slider. */
enum { UI_TH_PROM_AUTO, UI_TH_PROM_NONE, UI_TH_PROM_PRIMARY, UI_TH_PROM_SECONDARY };
__attribute__((unused)) static void uiThProminence(id ctl, long p) {
	if (uiThDesign() && ui_responds(ctl, "setTintProminence:"))   /* sel-ok: NSButton / NSSlider 26 */
		ui_ctlInt(ctl, "setTintProminence:", p);
}

/* border shape (NSButton incl. pop-ups, NSSegmentedControl): 0 automatic (mini-medium rounded rect, large and extra
   large capsule), 1 capsule, 2 rounded rectangle, 3 circle. Only set it where automatic is wrong for the place, e.g. a
   round icon-only button (3). */
enum { UI_TH_SHAPE_AUTO, UI_TH_SHAPE_CAPSULE, UI_TH_SHAPE_RRECT, UI_TH_SHAPE_CIRCLE };
__attribute__((unused)) static void uiThShape(id ctl, long shape) {
	if (uiThDesign() && ui_responds(ctl, "setBorderShape:"))   /* sel-ok: NSButton / NSSegmentedControl 26 */
		ui_ctlInt(ctl, "setBorderShape:", shape);
}

/* corner radius for the project's own rounded cards, so they nest inside Tahoe's larger window corners: 12 on 26
   (approximate, check against a System Settings grouped box on the owner's Mac), 10 on 11-15, 6 before. */
__attribute__((unused)) static double uiThCardRadius(void) {
	int d = ui_ctlDarwin();
	return d >= 25 ? 12.0 : d >= 20 ? 10.0 : 6.0;
}

/* A custom NSBox card (NSBoxCustom) in the running OS's grouped-box look. Tahoe's grouped boxes have no outline, so the
   hairline goes clear on 26 unless Increase Contrast is on (then the system adds outlines everywhere, and so do we).
   Keep the caller's own fill colours (the owner likes them); call again from viewDidChangeEffectiveAppearance. */
__attribute__((unused)) static void uiThCard(id box) {
	if (!box || !ui_responds(box, "setCornerRadius:"))
		return;
	((void (*)(id, SEL, CGFloat))objc_msgSend)(box, UI_S("setCornerRadius:"), (CGFloat)uiThCardRadius());
	if (ui_ctlDarwin() >= 25 && !uiThA11y(UI_TH_INCREASE_CONTRAST))
		ui_m1(box, "setBorderColor:", ui_m0(UI_C("NSColor"), "clearColor"));
}

/* the part of a view clear of the window's rounded corners (26: NSViewLayoutRegion safe area, corner-adapted
   horizontally); the bounds on older systems */
__attribute__((unused)) static NSRect uiThSafeRect(id view) {
	NSRect b = ui_rect(view, "bounds");
	id k = UI_C("NSViewLayoutRegion");
	if (!k || !ui_responds(k, "safeAreaLayoutRegionWithCornerAdaptation:") || !ui_responds(view, "rectForLayoutRegion:"))   /* sel-ok: 26 */
		return b;
	id reg = ((id (*)(id, SEL, long))objc_msgSend)(k, UI_S("safeAreaLayoutRegionWithCornerAdaptation:"), 1L);   /* horizontal */
	if (!reg)
		return b;
#if defined(__arm64__) || defined(__aarch64__)
	return ((NSRect (*)(id, SEL, id))objc_msgSend)(view, UI_S("rectForLayoutRegion:"), reg);
#else
	return ((NSRect (*)(id, SEL, id))objc_msgSend_stret)(view, UI_S("rectForLayoutRegion:"), reg);
#endif
}

/* macOS 14+ no longer clips a view's drawing to its bounds once the app is linked with SDK 14 or later. Call on every
   custom-drawn view (graphs, gauges, the laptop picture) before the SDK stamp of an app is raised. */
__attribute__((unused)) static void uiThClip(id view) {
	if (ui_responds(view, "setClipsToBounds:"))   /* sel-ok: 14 */
		ui_ctlBool(view, "setClipsToBounds:", 1);
}

/* Pre-14 clipping for a whole view tree (an app stamped SDK 14+ gets clipsToBounds NO by default; one stamped older
   got YES everywhere). Call once the window's views exist; views made later need their own uiThClip. 10.4-13: no-op. */
__attribute__((unused)) static void uiThClipTree(id view) {
	if (!view || !ui_responds(view, "setClipsToBounds:"))   /* sel-ok: 14 */
		return;
	ui_ctlBool(view, "setClipsToBounds:", 1);
	id subs = ui_m0(view, "subviews");
	unsigned long n = subs ? ((unsigned long (*)(id, SEL))objc_msgSend)(subs, UI_S("count")) : 0;
	for (unsigned long i = 0; i < n; i++)
		uiThClipTree(((id (*)(id, SEL, unsigned long))objc_msgSend)(subs, UI_S("objectAtIndex:"), i));
}

/* Big Sur 11+: mark a button whose action erases or replaces something (an alert's Erase / Replace). AppKit gives it
   a cautionary look in alerts and guards against accidental presses. Older systems: nothing. */
__attribute__((unused)) static void uiThDestructive(id button) {
	if (ui_responds(button, "setHasDestructiveAction:"))   /* sel-ok: 11 */
		ui_ctlBool(button, "setHasDestructiveAction:", 1);
}

/* utility windows: no "Show Tab Bar" / "Merge All Windows" items and no tab bar (10.12+) */
__attribute__((unused)) static void uiThNoTabs(id window) {
	if (ui_responds(window, "setTabbingMode:"))   /* sel-ok: 10.12 */
		ui_ctlInt(window, "setTabbingMode:", 2);   /* NSWindowTabbingModeDisallowed */
}

/* ---- 4. SF Symbols (11+) ------------------------------------------------------------------------------------------ */

/* A template SF Symbol at a point size and weight (weights: NSFontWeight values, e.g. 0 regular, 0.23 medium),
   or nil below 11 / when the name is unknown (the caller keeps its own image then). variable: 0...1 fills a variable
   symbol (wifi, speaker.wave.3, fan...) on 13+; pass -1 for none. desc: VoiceOver text. */
__attribute__((unused)) static id uiThSymbol(const char *name, double points, double weight, double variable, const char *desc) {
	id I = UI_C("NSImage");
	id img = 0;
	if (variable >= 0 && ui_responds(I, "imageWithSystemSymbolName:variableValue:accessibilityDescription:"))   /* sel-ok: 13 */
		img = ((id (*)(id, SEL, id, double, id))objc_msgSend)(I, UI_S("imageWithSystemSymbolName:variableValue:accessibilityDescription:"),
			ui_ctlStr(name), variable > 1 ? 1.0 : variable, desc ? ui_ctlStr(desc) : 0);
	else if (ui_responds(I, "imageWithSystemSymbolName:accessibilityDescription:"))   /* sel-ok: 11 */
		img = ((id (*)(id, SEL, id, id))objc_msgSend)(I, UI_S("imageWithSystemSymbolName:accessibilityDescription:"),
			ui_ctlStr(name), desc ? ui_ctlStr(desc) : 0);
	if (!img)
		return 0;
	id SC = UI_C("NSImageSymbolConfiguration");
	if (points > 0 && SC && ui_responds(SC, "configurationWithPointSize:weight:") && ui_responds(img, "imageWithSymbolConfiguration:")) {   /* sel-ok: 11 */
		id cfg = ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(SC, UI_S("configurationWithPointSize:weight:"), (CGFloat)points, (CGFloat)weight);
		id sized = cfg ? ui_m1(img, "imageWithSymbolConfiguration:", cfg) : 0;
		if (sized)
			img = sized;
	}
	ui_ctlBool(img, "setTemplate:", 1);              /* sel-ok: img is only non-nil on 11+ (symbol images) */
	return img;
}

/* A short, system-drawn bounce on an image view's symbol (14+), e.g. when Keep Awake turns on; nothing with Reduce
   Motion or below 14. Never loops. */
__attribute__((unused)) static void uiThBounce(id imageView) {
	id E = UI_C("NSSymbolBounceEffect"), O = UI_C("NSSymbolEffectOptions");
	if (!E || !O || uiThA11y(UI_TH_REDUCE_MOTION) || !ui_responds(imageView, "addSymbolEffect:options:animated:"))   /* sel-ok: 14 */
		return;
	id e = ui_m0(E, "effect"), o = ui_m0(O, "options");   /* sel-ok: E and O are nil before 14 (tested above) */
	if (e && o)
		((void (*)(id, SEL, id, id, BOOL))objc_msgSend)(imageView, UI_S("addSymbolEffect:options:animated:"), e, o, 1);
}

/* ---- 5. menus and the menu bar ------------------------------------------------------------------------------------ */

/* An icon on a menu item, Tahoe style: only on 26+ (menus of older systems carry no icons) and only for a KEY action
   whose symbol alone would say what it does (Apple HIG "Menus": "Not all menu items need an icon"; don't show one you
   can't find a clear symbol for). On 27+ AppKit decides the visibility itself (preferredImageVisibility automatic). */
__attribute__((unused)) static void uiThMenuIcon(id item, const char *symbol) {
	if (!item || ui_ctlDarwin() < 25)
		return;
	id img = uiThSymbol(symbol, 0, 0, -1, 0);
	if (img)
		ui_m1(item, "setImage:", img);
}

/* a second line under a menu item's title (14.4+; nothing before, so keep the title self-explanatory) */
__attribute__((unused)) static void uiThMenuSubtitle(id item, const char *text) {
	if (ui_responds(item, "setSubtitle:"))       /* sel-ok: 14.4 */
		ui_m1(item, "setSubtitle:", ui_ctlStr(text));
}

/* A status item that keeps the place the user drags it to (10.13+). On Tahoe the user can also hide it in System
   Settings > Menu Bar, which lists it by the app's name and icon: give the app a CFBundleName and icon. The button
   image must be a template (uiThSymbol or setTemplate:) so the transparent Tahoe menu bar draws it light or dark. */
__attribute__((unused)) static void uiThStatusItem(id item, const char *autosaveName) {
	if (item && autosaveName && ui_responds(item, "setAutosaveName:"))   /* sel-ok: 10.13 */
		ui_m1(item, "setAutosaveName:", ui_ctlStr(autosaveName));
}

#endif
