/*
 * XPSSMC - menu bar item for the Dell XPS 15 9550 (macOS 15 Sequoia / 26 Tahoe), forked from the Acer 5920G monitor.
 *
 * XPS 2.7 (20 Nov 2026, owner): the menu bar glyph is a D in a ring (template image, the system tints it); no Lock
 * Screen item; Keyboard Light (Off / Dim / Bright) and Fans (Automatic / Low / High) submenus through XPSSMC 1.3.0;
 * PrtScr (VoodooPS2 e037 -> F13) opens the preference pane; the Wi-Fi key (Fn + PrtScr: HIDD event 8, which XPSSMC
 * passes on as a message) switches Wi-Fi on / off with CoreWLAN, with the on-screen display. The Acer notes below are
 * history; the Acer keys are not registered on the XPS.
 *
 * Menu bar: an engraved "e" drawn at run time in the system font (dark glyph, white shadow, white when highlighted), and
 * optionally the hottest CPU core + fan RPM ("Show Readings in Menu Bar"). Menu (1.2: 256 pt wide, 12 pt rows): the
 * panel brightness slider first (small sun / large sun, like the system's brightness marks), then sections (Processor,
 * Graphics, Cooling, Battery, System; each header has a small line-art icon drawn by mon_draw.c) of two-column rows -
 * grey label left, value right - drawn as menu item views so they never highlight; then the fan minimum level,
 * WiFi (radio + its front light) / Bluetooth, Lights, Lock Screen, the preference pane, Start at Login, Quit.
 * Keys (1.2): the blue "e" key (VoodooPS2 e074 -> F18) opens the Acer 5920G preference pane, the little-man key
 * (e073 -> F19) locks the screen (login window, session kept) - Carbon hot keys, no accessibility access needed.
 * 1.3: WiFi > Light Pin picks the card GPIO that drives the light (XPSSMC 1.5.5 wlan-led-user), tooltip = its status.
 * 1.4: Lights > All Lights Off / Caps Lock Light / Num Lock Light (VoodooPS2Keyboard "LEDMask", 5920G build), saved
 * and re-applied at login like the WiFi light; Install EFI... and Create USB Installer... (the copies in
 * /Library/Application Support/XPSSMC/EFI-Installer, from install-all-extras.command).
 * 1.8 (19 Nov): owner
 *
 *. The slider is a regular-size control across a wider menu (288 pt,
 * so no value is cut short); Install EFI / Create USB Installer / Collect Logs live in the preference pane only. An
 * on-screen display - a translucent rounded panel low on the screen, white line-art symbol, 16 level blocks or a short
 * caption, fading out after 1.3 s (drawn here, no system artwork) - shows panel brightness changes (the Fn keys go
 * through the EC, so the system shows nothing itself), the WiFi / Bluetooth switches, power adapter in / out, battery at
 * 10 %, and the launch keys. Two more keys: Web (scancode e032 -> F20) opens the default web browser, Mail (e06c ->
 * keycode 0x66) opens Mail. Preference ShowOSD (pane: Lights & Keys) switches the display off.
 * Data: XPSSMC (1.5.4: wlan-led-mode), AppleSmartBattery and the panel's AppleBacklightDisplay (brightness via
 * ACPIBacklight.kext), through mon_io.c. Saved at login and re-applied: fan floor, WiFi light mode.
 *
 * Plain C against the Objective-C runtime (class "AcerMonitor" registered at start), CoreFoundation and IOKit, so it
 * builds without an Apple SDK (build.sh). Refresh: a CFRunLoopTimer in the common modes (keeps running while the
 * menu is open); values are re-read every 2 s while the menu is open, every 5 s while the readings are in the menu bar,
 * every 30 s otherwise; the on-screen display's three readings (brightness, radios, power) every 0.5 s while ShowOSD is
 * on. UI round 3: while the display or the system sleeps only the once-a-minute sleep watch runs (see tick).
 */
#include "mon_sys.h"
#include "mon_model.h"
#include "mon_io.h"
#include "mon_draw.h"
#include "mon_audio.h"
#include "mon_disp.h"

/* ---- Objective-C runtime ---- */
typedef struct objc_object *id;
typedef struct objc_selector *SEL;
typedef struct objc_class *Class;
typedef id (*IMP)(id, SEL, ...);
typedef signed char BOOL;
typedef double CGFloat;
typedef struct { CGFloat x, y; } NSPoint;
typedef struct { CGFloat width, height; } NSSize;
typedef struct { NSPoint origin; NSSize size; } NSRect;
extern id objc_getClass(const char *name);
extern SEL sel_registerName(const char *name);
extern Class objc_allocateClassPair(Class superclass, const char *name, size_t extraBytes);
extern void objc_registerClassPair(Class cls);
extern BOOL class_addMethod(Class cls, SEL name, IMP imp, const char *types);
extern id objc_msgSend(id self, SEL op, ...);
extern void objc_msgSend_stret(void);            /* for methods that return an NSRect */
/* ---- AppKit ---- */
extern void NSBeep(void);
extern id NSFontAttributeName, NSForegroundColorAttributeName;

#define APP_ID "org.xpssmc.monitor"
#define AGENT "Library/LaunchAgents/" APP_ID ".plist"

/* layout of the info rows (points); 1.2: narrower and tighter (was 300 / 19 / 22, 13 pt) */
#define ROW_W   288
#define ROW_H   17
#define HEAD_H  20
#define INSET_L 21                              /* lines up with the titles of ordinary menu items */
#define INSET_R 14
#define LABEL_W 116
#define FONT_SZ 12.0

extern void syslog(int, const char *, ...);
/* ---- Carbon hot keys (HIToolbox; tbd/HIToolbox.tbd) ---- */
typedef int32_t OSStatus;
typedef void *EventTargetRef, *EventHandlerRef, *EventHotKeyRef, *EventRef, *EventHandlerCallRef;
typedef struct { uint32_t eventClass, eventKind; } EventTypeSpec;
typedef struct { uint32_t signature, id; } EventHotKeyID;
typedef OSStatus (*EventHandlerProcPtr)(EventHandlerCallRef, EventRef, void *);
extern EventTargetRef GetApplicationEventTarget(void);
extern OSStatus InstallEventHandler(EventTargetRef, EventHandlerProcPtr, unsigned long, const EventTypeSpec *, void *,
	EventHandlerRef *);
extern OSStatus RegisterEventHotKey(uint32_t keyCode, uint32_t modifiers, EventHotKeyID hkid, EventTargetRef target,
	uint32_t options, EventHotKeyRef *out);
extern OSStatus GetEventParameter(EventRef, uint32_t name, uint32_t desiredType, uint32_t *actualType,
	unsigned long bufferSize, unsigned long *actualSize, void *outData);
#define kEventClassKeyboard     0x6B657962u     /* 'keyb' */
#define kEventHotKeyPressed     5
#define kEventParamDirectObject 0x2D2D2D2Du     /* '----' */
#define typeEventHotKeyID       0x686B6964u     /* 'hkid' */
#define kVK_F18 0x4F                            /* VoodooPS2 profile XPSSMC: e074 (blue "e") */
#define kVK_F19 0x50                            /*                              e073 (little-man key) */
#define kVK_F20 0x5A                            /* 1.8:                         e032 (Web key) */
#define kVK_MAILKEY 0x66                        /* 1.8: e06c (Mail key) -> the keycode a JIS keyboard's Eisu key has;
                                                   nothing else on this keyboard sends it */
extern CFStringRef LSCopyDefaultHandlerForURLScheme(CFStringRef scheme);     /* CoreServices (LaunchServices) */
#define CGSESSION "/System/Library/CoreServices/Menu Extras/User.menu/Contents/Resources/CGSession"
#include "ui_native.h"                           /* ctl7f (after the runtime types) */
#include "ui_controls.h"                         /* ctl7f: uiCtlGlass, uiCtlMenuHeader, uiCtlSymbol */
#include "ui_tahoe.h"                            /* tahoe1: menu icons (26), status item autosave, Reduce Motion */

static SEL S(const char *n) { return sel_registerName(n); }
static id C(const char *n) { return objc_getClass(n); }
static id m0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, S(s)); }
static id m1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static id m2(id o, const char *s, id a, id b) { return ((id (*)(id, SEL, id, id))objc_msgSend)(o, S(s), a, b); }
static BOOL mB1(id o, const char *s, id a) { return ((BOOL (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static void mBool(id o, const char *s, BOOL b) { ((void (*)(id, SEL, BOOL))objc_msgSend)(o, S(s), b); }
static void mLong(id o, const char *s, long v) { ((void (*)(id, SEL, long))objc_msgSend)(o, S(s), v); }
static long mGetLong(id o, const char *s) { return ((long (*)(id, SEL))objc_msgSend)(o, S(s)); }
static double mGetDouble(id o, const char *s) { return ((double (*)(id, SEL))objc_msgSend)(o, S(s)); }
static void mDouble(id o, const char *s, double v) { ((void (*)(id, SEL, double))objc_msgSend)(o, S(s), v); }
static void mSel(id o, const char *s, SEL v) { ((void (*)(id, SEL, SEL))objc_msgSend)(o, S(s), v); }
static id mFloat(id o, const char *s, CGFloat v) { return ((id (*)(id, SEL, CGFloat))objc_msgSend)(o, S(s), v); }
static id mRect(id o, const char *s, NSRect r) { return ((id (*)(id, SEL, NSRect))objc_msgSend)(o, S(s), r); }
static NSRect R(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { NSRect r = {{x, y}, {w, h}}; return r; }
static id grey(CGFloat w) { return ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSColor"), S("colorWithCalibratedWhite:alpha:"), w, 1.0); }
/* 2.8.1 (owner): the menu's own rows use AppKit's label colours, so they follow
   the menu's Light / Dark look; grey () stays for the menu bar image (a template) and the on-screen display, which
   picks its ink from the appearance itself */
static id greyT(CGFloat w) {
	id c = C("NSColor");
	const char *n = w <= 0.35 ? "labelColor" : w < 0.60 ? "secondaryLabelColor" : "tertiaryLabelColor";
	return ((BOOL (*)(id, SEL, SEL))objc_msgSend)(c, S("respondsToSelector:"), S(n)) ? m0(c, n) : grey(w);
}

/* the menu bar glyph, drawn black as a TEMPLATE image, so macOS tints it like its own menu bar icons (light / dark
   menu bar, tinted wallpaper, highlighted when open). Generic shapes and the system font only.
   2.8.8 (26 Nov, carried over from AspireSMC 2.8: menu bar icon choices "cog, spanner, ellipsis, chevron, OSx86-style"):
   preference MenuIcon (org.xpssmc.monitor, set in the pane's Lights & Keys tab, read again every 5 s):
     0 D        - a bold D in a ring (the XPSSMC icon, as before)
     1 - 5      - cog, spanner, three dots, chevron, an "x86" chip (OSx86 style, no Apple logo)
   18 x 18 pt. */
static id dImage(void) {
	NSSize sz = {18.0, 18.0};
	id img = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
	m0(img, "lockFocus");
	m0(grey(0.0), "set");
	id ring = ((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithOvalInRect:"), R(1.6, 1.6, 14.8, 14.8));
	((void (*)(id, SEL, CGFloat))objc_msgSend)(ring, S("setLineWidth:"), 1.7);
	m0(ring, "stroke");
	CFStringRef d = CFStringCreateWithCString(0, "D", kCFStringEncodingUTF8);
	id font = ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSFont"), S("systemFontOfSize:weight:"), 10.5, 0.56);  /* heavy */
	if (!font)
		font = mFloat(C("NSFont"), "boldSystemFontOfSize:", 10.5);
	id keys[2] = {NSFontAttributeName, NSForegroundColorAttributeName};
	id vals[2] = {font, grey(0.0)};
	id attr = ((id (*)(id, SEL, id *, id *, unsigned long))objc_msgSend)(C("NSDictionary"),
		S("dictionaryWithObjects:forKeys:count:"), vals, keys, 2);
	NSSize ts = ((NSSize (*)(id, SEL, id))objc_msgSend)((id)d, S("sizeWithAttributes:"), attr);
	NSPoint at = {(sz.width - ts.width) / 2.0 + 0.3, (sz.height - ts.height) / 2.0 + 0.2};
	((void (*)(id, SEL, NSPoint, id))objc_msgSend)((id)d, S("drawAtPoint:withAttributes:"), at, attr);
	m0(img, "unlockFocus");
	CFRelease(d);
	return img;                                    /* +1 */
}
/* AspireSMC's shapes, as they are there (styles 6 cog, 7 spanner, 8 ellipsis, 9 chevron, 10 x86 chip) */
static const CGFloat kCog[32][2] = {{0.9952, -0.0980}, {0.9952, 0.0980}, {0.9569, 0.2903}, {0.8819, 0.4714}, {0.7730, 0.6344}, {0.6344, 0.7730}, {0.4714, 0.8819}, {0.2903, 0.9569}, {0.0980, 0.9952}, {-0.0980, 0.9952}, {-0.2903, 0.9569}, {-0.4714, 0.8819}, {-0.6344, 0.7730}, {-0.7730, 0.6344}, {-0.8819, 0.4714}, {-0.9569, 0.2903}, {-0.9952, 0.0980}, {-0.9952, -0.0980}, {-0.9569, -0.2903}, {-0.8819, -0.4714}, {-0.7730, -0.6344}, {-0.6344, -0.7730}, {-0.4714, -0.8819}, {-0.2903, -0.9569}, {-0.0980, -0.9952}, {0.0980, -0.9952}, {0.2903, -0.9569}, {0.4714, -0.8819}, {0.6344, -0.7730}, {0.7730, -0.6344}, {0.8819, -0.4714}, {0.9569, -0.2903}};
static id bpath(void) { return m0(C("NSBezierPath"), "bezierPath"); }
static void bmove(id p, CGFloat x, CGFloat y) { NSPoint q = {x, y}; ((void (*)(id, SEL, NSPoint))objc_msgSend)(p, S("moveToPoint:"), q); }
static void bline(id p, CGFloat x, CGFloat y) { NSPoint q = {x, y}; ((void (*)(id, SEL, NSPoint))objc_msgSend)(p, S("lineToPoint:"), q); }
static void bwidth(id p, CGFloat w) { ((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), w); }
static void shapeDraw(int style, CGFloat dy, id ink) {
	m0(ink, "set");
	if (style == 6) {                              /* cog: 8 teeth, a hole in the middle */
		id p = bpath();
		for (int k = 0; k < 32; k++) {
			CGFloat r = (k % 4) < 2 ? 8.1 : 6.0;
			CGFloat x = 9.0 + r * kCog[k][0], y = 9.0 + dy + r * kCog[k][1];
			if (k == 0) bmove(p, x, y); else bline(p, x, y);
		}
		m0(p, "closePath");
		NSRect h = {{6.4, 6.4 + dy}, {5.2, 5.2}};
		((void (*)(id, SEL, NSRect))objc_msgSend)(p, S("appendBezierPathWithOvalInRect:"), h);
		mLong(p, "setWindingRule:", 1);            /* NSEvenOddWindingRule: the hole stays open */
		m0(p, "fill");
	} else if (style == 7) {                       /* spanner: open-end head and handle, at 45 degrees */
		id t = m0(C("NSAffineTransform"), "transform");
		((void (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(t, S("translateXBy:yBy:"), 9.0, 9.0 + dy);
		((void (*)(id, SEL, CGFloat))objc_msgSend)(t, S("rotateByDegrees:"), 45.0);
		id h = bpath();
		bmove(h, -7.4, 0.0);
		bline(h, 1.6, 0.0);
		bwidth(h, 2.7);
		mLong(h, "setLineCapStyle:", 1);           /* NSRoundLineCapStyle */
		id a = bpath();
		NSPoint c = {4.3, 0.0};
		((void (*)(id, SEL, NSPoint, CGFloat, CGFloat, CGFloat))objc_msgSend)(a,
			S("appendBezierPathWithArcWithCenter:radius:startAngle:endAngle:"), c, 2.55, 42.0, 318.0);
		bwidth(a, 2.5);
		mLong(a, "setLineCapStyle:", 0);           /* butt ends: square jaws */
		m1(h, "transformUsingAffineTransform:", t);
		m1(a, "transformUsingAffineTransform:", t);
		m0(h, "stroke");
		m0(a, "stroke");
	} else if (style == 8) {                       /* ellipsis: three dots */
		for (int i = 0; i < 3; i++) {
			NSRect o = {{2.4 + i * 5.0, 7.3 + dy}, {3.4, 3.4}};
			m0(((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithOvalInRect:"), o), "fill");
		}
	} else if (style == 9) {                       /* chevron, pointing down like a menu's */
		id p = bpath();
		bmove(p, 4.2, 11.6 + dy);
		bline(p, 9.0, 6.8 + dy);
		bline(p, 13.8, 11.6 + dy);
		bwidth(p, 2.3);
		mLong(p, "setLineCapStyle:", 1);
		mLong(p, "setLineJoinStyle:", 1);          /* NSRoundLineJoinStyle */
		m0(p, "stroke");
	} else {                                       /* 10: "x86" on a chip with pins, the OSx86 look */
		NSRect b = {{1.8, 3.6 + dy}, {14.4, 10.8}};   /* inner 13 pt: room for "x86" at 6.2 pt */
		id r = ((BOOL (*)(id, SEL, SEL))objc_msgSend)(C("NSBezierPath"), S("respondsToSelector:"),
			S("bezierPathWithRoundedRect:xRadius:yRadius:")) ?           /* 10.5+; square corners on 10.4 */
			((id (*)(id, SEL, NSRect, CGFloat, CGFloat))objc_msgSend)(C("NSBezierPath"),
			S("bezierPathWithRoundedRect:xRadius:yRadius:"), b, 2.0, 2.0) :
			((id (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("bezierPathWithRect:"), b);
		bwidth(r, 1.3);
		m0(r, "stroke");
		id pins = bpath();
		for (int i = 0; i < 3; i++) {
			CGFloat x = 5.6 + i * 3.4;
			bmove(pins, x, 1.4 + dy); bline(pins, x, 3.6 + dy);
			bmove(pins, x, 14.4 + dy); bline(pins, x, 16.6 + dy);
		}
		bwidth(pins, 1.1);
		m0(pins, "stroke");
		CFStringRef t = CFStringCreateWithCString(0, "x86", kCFStringEncodingUTF8);
		id font = mFloat(C("NSFont"), "boldSystemFontOfSize:", 6.2);
		id keys[2] = {NSFontAttributeName, NSForegroundColorAttributeName};
		id vals[2] = {font, ink};
		id attr = ((id (*)(id, SEL, id *, id *, unsigned long))objc_msgSend)(C("NSDictionary"),
			S("dictionaryWithObjects:forKeys:count:"), vals, keys, 2);
		NSSize ts = ((NSSize (*)(id, SEL, id))objc_msgSend)((id)t, S("sizeWithAttributes:"), attr);
		NSPoint at = {(18.0 - ts.width) / 2.0, 9.0 - ts.height / 2.0 + dy};
		((void (*)(id, SEL, NSPoint, id))objc_msgSend)((id)t, S("drawAtPoint:withAttributes:"), at, attr);
		CFRelease(t);
	}
}
static id shapeImage(int style) {
	NSSize sz = {18.0, 18.0};
	id img = ((id (*)(id, SEL, NSSize))objc_msgSend)(m0(C("NSImage"), "alloc"), S("initWithSize:"), sz);
	m0(img, "lockFocus");
	shapeDraw(style, 0.0, grey(0.0));
	m0(img, "unlockFocus");
	return img;                                    /* +1 */
}
/* +1 template image for MenuIcon style st (0 D, 1 - 5 the shapes) */
static id glyphImage(int st) {
	id img = st >= 1 && st <= 5 ? shapeImage(st + 5) : dImage();
	mBool(img, "setTemplate:", 1);
	return img;
}
static id gItem;
static int gIconStyle = -1;                        /* the style the status item shows */
static void applyIcon(int force) {                 /* on start, and every 5 s in case the pane changed MenuIcon */
	int st = mon_pref_get_int("MenuIcon", 0, 5, 0);
	if ((!force && st == gIconStyle) || !gItem)
		return;
	gIconStyle = st;
	id img = glyphImage(st), btn = m0(gItem, "button");
	m1(btn ? btn : gItem, "setImage:", img);       /* macOS 10.10+: the button carries it (and highlights it) */
	m0(img, "release");                            /* the status item / button keeps it */
}

/* autoreleased NSString (CFString is toll-free bridged) */
static id ns(const char *utf8) {
	CFStringRef s = CFStringCreateWithCString(0, utf8, kCFStringEncodingUTF8);
	if (!s)
		s = CFStringCreateWithCString(0, "?", kCFStringEncodingUTF8);
	return m0((id)s, "autorelease");
}

static id gTarget, gMenu, gValue[MON_ROWS], gFan[5], gFanParent, gRadioParent[2], gRadio[2][3], gLed[3], gLogin,
	gShowItem, gBright, gUnlockBright, gPinParent, gPin[MON_LED_GPIO_ITEMS], gLightsParent, gLightsOff, gKbd[2];
static MonReadings gR;
static int gOpen, gWantFan = -1, gFanApplied, gWantLed = -1, gLedApplied, gWantPin = -1, gPinApplied, gShowReadings,
	gBrightSent = -1, gWantKbd = -1, gKbdApplied;
static double gBrightHold;                       /* the slider is the user's until then (dragging, ACPIBacklight's fade) */
static double gSdAt, gLastRefresh;                 /* UI round 3: the SD reader's after-wake step, the last refresh */

#define LOGN 5                                   /* LOG_NOTICE */
static id gXKbdParent, gXKbd[3], gXFanParent, gXFan[3];   /* XPS 2.7 */
static id gIconHoldParent, gIconHold[5];          /* bv: TouchIconHold (tch9) */
static int gTchOn;                                /* mon_touch.inc: the touchscreen is being read */
static io_object_t gNoteObj;                       /* XPS 2.7: the Wi-Fi key listener */
static void watchWifiKey(void);
static void watchMediaKeys(void);
static void openDisplays(void);
static void openSpotlight(void);
static void setupWindow(int fromPane);
static void touchSleep(void), touchWake(void), touchWatch(void), touchClose(void), touchArmWake(void);   /* tch1c */
static double gSlpAt;                             /* tch1c: when the last Will Sleep notice came */
static void setupPublish(void);
static struct __CFMachPort *gMediaTap;
static void refresh(void);
static int responds(id o, const char *sel);   /* avail1 */
static void rdApply(const char *t);              /* readings7f: mon_readings.inc */
/* lay1a (owner 23 Dec 2026: test and debug items only in the pane's Debug view; short hover text on everything).
   The app has no view switch of its own: it follows the pane's (PaneView 2 = Debug; Simple when the pref is missing). */
static int layDbg(void) { return mon_pref_get_int("PaneView", 0, 2, 1) == 2; }
static id gFlickItem, gAvailItem, gDbgEfiItem;
/* one short tooltip per plain menu item, by its title when it is made (a trailing * matches any ending; an action
   narrows a title that several menus share). A caller's own setToolTip: afterwards wins. */
static const char *layTip(const char *title, const char *action) {
	static const char *const k[][3] = {
		{"Detect Displays", 0, "Looks again for a screen or TV that was plugged in but stayed dark."},
		{"Mark a Flicker", 0, "Writes a marker in the system log so Collect Logs can find the moment."},
		{"Eject SD Card", 0, "Makes the SD card safe to pull out."},
		{"Lock Screen", 0, "Locks the screen now. Your apps stay open."},
		{"Keep Awake", 0, "Stops this laptop from sleeping by itself for as long as you choose."},
		{"Turn Off", "awake:", "Lets this laptop sleep by itself again."},
		{"Until Turned Off", 0, "Keeps this laptop awake with no time limit."},
		{"For *", "awake:", "Keeps this laptop awake for this long, then lets it sleep as usual."},
		{"Keep the Display On", 0, "Also stops the screen from turning off while Keep Awake is on."},
		{"Stop at 20 % Battery", 0, "Turns Keep Awake off when the battery runs low, so this laptop can sleep."},
		{"Show Readings in Menu Bar", 0, "Shows live readings, such as temperature and fan speed, beside the icon."},
		{"Menu Bar Readings\xE2\x80\xA6" "", 0, "Opens the settings for which readings show and how they look."},
		{"Open at Login", 0, "Starts this menu bar app by itself every time you log in."},
		{"Show Unavailable Items", 0, "Also lists menus for hardware this laptop lacks, greyed out."},
		{"Permissions\xE2\x80\xA6" "", 0, "Shows what this app needs macOS to allow, and helps you switch it on."},
		{"XPSSMC Settings\xE2\x80\xA6" "", 0, "Opens the XPSSMC settings for this laptop."},
		{"XPSSMC Preferences\xE2\x80\xA6" "", 0, "Opens the XPSSMC settings for this laptop."},
		{"Quit XPSSMC", 0, "Closes this menu bar app and turns Keep Awake off."},
		{"Minimum Fan Speed", 0, "The slowest the fan may run. The laptop still speeds it up when it gets hot."},
		{"WiFi", 0, "Switches this laptop\xE2\x80\x99" "s Wi-Fi on or off, or restarts it."},
		{"Bluetooth", 0, "Switches this laptop\xE2\x80\x99" "s Bluetooth on or off, or restarts it."},
		{"Turn On", 0, "Switches it on now."},
		{"Turn Off", 0, "Switches it off now."},
		{"Restart *", 0, "Switches it off and on again. Try this when it won\xE2\x80\x99" "t connect."},
		{"Follows WiFi", 0, "The light on the front is lit while Wi-Fi is on."},
		{"Always On", 0, "The light on the front stays lit."},
		{"Always Off", 0, "The light on the front stays dark."},
		{"Light Pin", 0, "Picks which pin of the Wi-Fi card drives the front light."},
		{"Lights", 0, "Switches this laptop\xE2\x80\x99" "s indicator lights on or off."},
		{"All Lights Off", 0, "Turns the Wi-Fi and keyboard lights off. Choose it again to bring them back."},
		{"Keyboard Light", 0, "Sets how bright the keyboard\xE2\x80\x99" "s backlight is."},
		{"Off", "xkbd:", "Turns the keyboard backlight off."},
		{"Dim", "xkbd:", "Sets the keyboard backlight to its lower level."},
		{"Bright", "xkbd:", "Sets the keyboard backlight to its brightest level."},
		{"Fans", 0, "Chooses how the fans run: by themselves, quieter or cooler."},
		{"Automatic", "xfan:", "This laptop sets the fan speed by itself."},
		{"Quiet", "xfan:", "Runs the fans slower and quieter. This laptop may run warmer."},
		{"Cool", "xfan:", "Runs the fans faster to keep this laptop cooler. They are louder."},
		{"Hold an Icon for Its Menu", 0, "How long you hold an icon on the touchscreen before its menu opens. Move sooner to drag it."},
		{"Open Activity Monitor", 0, "Shows what every app is using, and lets you quit one that is stuck."},
		{"Open System Information", 0, "Opens Apple\xE2\x80\x99" "s list of everything inside this laptop."},
		{"Open Disk Utility", 0, "Opens Apple\xE2\x80\x99" "s app for checking, erasing and setting up disks."},
		{"Network Settings\xE2\x80\xA6" "", 0, "Opens the network page of macOS, to join or fix a connection."},
		{"Open Network Preferences\xE2\x80\xA6" "", 0, "Opens the network page of macOS, to join or fix a connection."},
		{"Battery Settings\xE2\x80\xA6" "", 0, "Opens the battery page of macOS."},
		{"Open Battery Preferences\xE2\x80\xA6" "", 0, "Opens the battery page of macOS."},
		{"Open Energy Saver Preferences\xE2\x80\xA6" "", 0, "Opens the battery page of macOS."},
		{"Cooling Settings\xE2\x80\xA6" "", 0, "Opens XPSSMC\xE2\x80\x99" "s cooling settings."},
		{"Hide This Reading", 0, "Takes this reading out of the menu bar. Menu Bar Readings\xE2\x80\xA6" " under the XPSSMC icon brings it back."},
		{"Readings Options\xE2\x80\xA6" "", 0, "Chooses which readings the menu bar shows, and how."},
	};
	for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
		size_t n = strlen(k[i][0]);
		if (k[i][1] && (!action || strcmp(action, k[i][1]))) continue;
		if (n && k[i][0][n - 1] == '*' ? !strncmp(title, k[i][0], n - 1) : !strcmp(title, k[i][0])) return k[i][2];
	}
	return 0;
}
static id addItem(id menu, const char *title, const char *action, long tag) {
	id it = m0(C("NSMenuItem"), "alloc");
	it = ((id (*)(id, SEL, id, SEL, id))objc_msgSend)(it, S("initWithTitle:action:keyEquivalent:"), ns(title),
		action ? S(action) : (SEL)0, ns(""));
	if (action)
		m1(it, "setTarget:", gTarget);
	mLong(it, "setTag:", tag);
	mBool(it, "setEnabled:", 1);
	{
		const char *tp = layTip(title, action);    /* lay1a */
		if (tp) m1(it, "setToolTip:", ns(tp));
	}
	m1(menu, "addItem:", it);
	m0(it, "release");                         /* the menu holds it */
	return it;
}

static void addSeparator(id menu) { m1(menu, "addItem:", m0(C("NSMenuItem"), "separatorItem")); }

static id newMenu(const char *title) {
	id m = m1(m0(C("NSMenu"), "alloc"), "initWithTitle:", ns(title));
	mBool(m, "setAutoenablesItems:", 0);
	return m;
}

/* a label: no bezel, no background, not editable or selectable */
static id label(id view, NSRect r, const char *text, id font, id color, long align) {
	id f = mRect(m0(C("NSTextField"), "alloc"), "initWithFrame:", r);
	mBool(f, "setBezeled:", 0);
	mBool(f, "setDrawsBackground:", 0);
	mBool(f, "setEditable:", 0);
	mBool(f, "setSelectable:", 0);
	m1(f, "setFont:", font);
	m1(f, "setTextColor:", color);
	mLong(f, "setAlignment:", align);              /* 0 left, 1 right (NSRightTextAlignment) */
	mLong(m0(f, "cell"), "setLineBreakMode:", 4);  /* NSLineBreakByTruncatingTail */
	m1(f, "setStringValue:", ns(text));
	m1(view, "addSubview:", f);
	m0(f, "release");
	return f;
}

/* menu item whose view is v (views in menus never highlight) */
static void addViewItem(id menu, id v) {
	id it = addItem(menu, "", 0, 0);
	m1(it, "setView:", v);
	m0(v, "release");
}

/* section header: a 13-point icon (mon_draw.c) and the title in small bold caps */
static void addHeader(id menu, const char *text, int icon) {
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, ROW_W, HEAD_H));
	mLong(v, "setAutoresizingMask:", 2);           /* NSViewWidthSizable */
	id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(INSET_L - 2, 3, 13, 13));
	id img = (id)mon_icon_image(icon, 13.0, 0.47);
	if (img)
		mBool(img, "setTemplate:", 1);             /* 2.8.1: tinted for Light / Dark */
	const char *sym = icon == MON_ICON_CPU ? "cpu" : icon == MON_ICON_GPU ? "display" : icon == MON_ICON_FAN ? "fan" :
		icon == MON_ICON_BATTERY ? "battery.100" : icon == MON_ICON_SYSTEM ? "laptopcomputer" :
		icon == MON_ICON_MEMORY ? "memorychip" : icon == MON_ICON_NET ? "network" :
		icon == MON_ICON_TEMP ? "thermometer.medium" : icon == MON_ICON_POWER ? "bolt" : 0;
	id sf = sym && img && ui_ctlDarwin() >= 20 ? uiCtlSymbol(sym, img, text) : 0;   /* ctl7f: SF Symbol on 11+ */
	m1(iv, "setImage:", sf ? sf : img);
	if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(iv, S("respondsToSelector:"), S("setContentTintColor:")))
		m1(iv, "setContentTintColor:", greyT(0.47));
	if (img)
		m0(img, "release");
	mLong(iv, "setImageScaling:", sf ? 0 : 2);     /* a symbol: proportionally down into 13 pt; ours: NSImageScaleNone */
	m1(v, "addSubview:", iv);
	m0(iv, "release");
	label(v, R(INSET_L + 15, 2, ROW_W - INSET_L - 15 - INSET_R, 14), text, mFloat(C("NSFont"), "boldSystemFontOfSize:",   /* UI round 1 */
	      ((CGFloat (*)(id, SEL))objc_msgSend)(C("NSFont"), S("smallSystemFontSize"))),
		  greyT(0.47), 0);
	addViewItem(menu, v);
}

static void addRow(id menu, int row) {
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, ROW_W, ROW_H));
	mLong(v, "setAutoresizingMask:", 2);
	id l = label(v, R(INSET_L - 2, 0, LABEL_W, 16), mon_row_label(row), mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ),
				 greyT(0.42), 0);
	mLong(l, "setAutoresizingMask:", 4);           /* NSViewMaxXMargin */
	gValue[row] = label(v, R(INSET_L + LABEL_W - 12, 0, ROW_W - INSET_L - LABEL_W - INSET_R + 12, 16), "\xE2\x80\x94",
						mFloat(C("NSFont"), "systemFontOfSize:", FONT_SZ), greyT(0.0), 1);
	mLong(gValue[row], "setAutoresizingMask:", 1); /* NSViewMinXMargin: stays right-aligned if the menu widens */
	addViewItem(menu, v);
}

/* an image view showing a sun of the given size (points), centred at y = mid */
static id sun(id view, CGFloat x, CGFloat mid, CGFloat size, long mask) {
	id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(x, mid - size / 2.0, size, size));
	id img = (id)mon_sun_image(size, 0.42);
	m1(iv, "setImage:", img);
	if (img)
		m0(img, "release");
	mLong(iv, "setImageScaling:", 2);                /* NSImageScaleNone */
	mLong(iv, "setAutoresizingMask:", mask);
	m1(view, "addSubview:", iv);
	m0(iv, "release");
	return iv;
}

/* small sun, slider, large sun (built-in panel, 0-100 %): the first item of the menu. 1.8: a regular-size slider
   across the menu, the size of the system's own volume slider */
#define BRIGHT_H 36
static void addBrightRow(id menu) {
	id v = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, ROW_W, BRIGHT_H));
	mLong(v, "setAutoresizingMask:", 2);
	sun(v, INSET_L - 3, BRIGHT_H / 2.0, 14.0, 4);
	gBright = mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", R(INSET_L + 17, 7, ROW_W - INSET_L - 17 - INSET_R - 27, 22));
	/* VoiceOver: "Brightness, slider" */
	m2(m0(gBright, "cell"), "accessibilitySetOverrideValue:forAttribute:", ns("Brightness"), ns("AXDescription"));
	mDouble(gBright, "setMinValue:", 0.0);
	mDouble(gBright, "setMaxValue:", 100.0);
	mBool(gBright, "setContinuous:", 1);
	m1(gBright, "setTarget:", gTarget);
	mSel(gBright, "setAction:", S("brightness:"));
	mBool(gBright, "setEnabled:", 0);
	mLong(gBright, "setAutoresizingMask:", 2);
	m1(v, "addSubview:", gBright);
	m0(gBright, "release");                          /* the view holds it; the menu holds the view */
	sun(v, ROW_W - INSET_R - 21, BRIGHT_H / 2.0, 21.0, 1);
	addViewItem(menu, v);
}

static int na(int v) { return v == MON_NA; }

static void agentPath(char *out, size_t n) {
	const char *home = getenv("HOME");
	snprintf(out, n, "%s/%s", home ? home : "", AGENT);
}
/* dmg1: the program a login item may name: this one, or from a disk image / a download's random path the installed copy */
static int ownExe(char *exe, long n) {
	id ep = m0(m0(C("NSBundle"), "mainBundle"), "executablePath");
	if (!ep || !CFStringGetCString((CFStringRef)ep, exe, n, kCFStringEncodingUTF8))
		return 0;
	if (strncmp(exe, "/Volumes/", 9) && !strstr(exe, "/AppTranslocation/"))
		return 1;
	snprintf(exe, (size_t)n, "/Applications/XPSSMC.app/Contents/MacOS/XPSSMCMonitor");
	return access(exe, 0) == 0;
}

static int gFusBg;                               /* fus1: 1 = this session is in the background (another user at the screen) */
static double gFusAwUntil = -1;                  /* fus1: Keep Awake to take back: its end (0 = until turned off), -1 = none */
static void refresh(void) {
	gLastRefresh = CFAbsoluteTimeGetCurrent();
	mon_read(&gR);
	{   /* XPS 2.7.1: the SD tab's "Power saving off at every login and wake" (pref SdPmOffAuto) */
		static int lastWakes = -2;
		if (gR.have_smc && mon_pref_get_int("SdPmOffAuto", 0, 1, 0)) {
			int w = na(gR.wakes) ? -1 : gR.wakes;
			double now = CFAbsoluteTimeGetCurrent();
			if (w != lastWakes) {
				lastWakes = w;
				gSdAt = now + (w > 0 ? 6.0 : 0.0);    /* after a wake: once the reader's driver has resumed */
			}
			if (gSdAt > 0 && now >= gSdAt && !gFusBg) {   /* fus1 */
				gSdAt = 0;
				int r = mon_xpssmc_command("sd-pm-off");
				syslog(LOGN, "XPSSMC: SD reader power saving off (automatic, wake %d): %d", w, r);
			}
		}
	}
	if (gXKbdParent) {                             /* XPS 2.7 */
		int kok = gR.have_smc && gR.kbd_ok == 1;
		int lv = na(gR.kbd_levels) ? 2 : gR.kbd_levels;
		for (int i = 0; i < 3; i++) {
			mBool(gXKbd[i], "setEnabled:", kok && i <= lv);
			mLong(gXKbd[i], "setState:", kok && gR.kbd_level == i);
		}
		mBool(gXKbdParent, "setHidden:", !kok);
		int fok = gR.have_smc && !na(gR.fan_mode);
		for (int i = 0; i < 3; i++) {
			mBool(gXFan[i], "setEnabled:", fok);
			mLong(gXFan[i], "setState:", fok && gR.fan_mode == i);
		}
		mBool(gXFanParent, "setHidden:", !fok);
	}
	char b[200], t[220];
	mon_title(&gR, b, sizeof(b));
	snprintf(t, sizeof(t), " %s", b);              /* a space between the glyph and the readings */
	rdApply(t);                                    /* readings7f: styles, graphs, separate items, the tea cup (mon_readings.inc) */
	mLong(gShowItem, "setState:", gShowReadings);   /* UI round 2 verify pass: menus keep checkmarks */
	for (int i = 0; i < MON_ROWS; i++) {
		mon_row_value(&gR, i, b, sizeof(b));
		m1(gValue[i], "setStringValue:", ns(b));
	}
	/* fan: needs XPSSMC 1.5.3 (fan-level-rpm + fan-menu-level) */
	int canFan = !na(gR.lvl_rpm[0][0]) && !na(gR.fan_menu);
	/* the saved level is applied once per launch (login); after that the kext's value is the truth, so a change made
	   in the preference pane is not undone here */
	if (canFan && !gFanApplied && !gFusBg) {   /* fus1 */
		if (gWantFan < 0 || gWantFan == gR.fan_menu || mon_set_fan(gWantFan) == 0)
			gFanApplied = 1;
		if (gWantFan > 0)
			gR.fan_menu = gWantFan;
	}
	MonReadings shown = gR;
	mon_fan_title(&shown, b, sizeof(b));
	m1(gFanParent, "setTitle:", ns(b));
	for (int l = 0; l <= 4; l++) {
		mon_fan_label(&gR, l, b, sizeof(b));
		m1(gFan[l], "setTitle:", ns(b));
		mBool(gFan[l], "setEnabled:", canFan);
		mLong(gFan[l], "setState:", canFan && shown.fan_menu == l);
	}
	mBool(gFanParent, "setEnabled:", canFan);
	int st[2] = {gR.wlan, gR.bt};
	for (int d = 0; d < 2; d++) {
		mon_radio_title(d, st[d], b, sizeof(b));
		m1(gRadioParent[d], "setTitle:", ns(b));
		mBool(gRadio[d][MON_RADIO_ON], "setEnabled:", gR.have_smc && st[d] != 1);
		mBool(gRadio[d][MON_RADIO_OFF], "setEnabled:", gR.have_smc && st[d] != 0);
		mBool(gRadio[d][MON_RADIO_RESTART], "setEnabled:", gR.have_smc);
		mBool(gRadioParent[d], "setEnabled:", gR.have_smc);
	}
	/* WiFi light (XPSSMC 1.5.4): the saved mode is applied once per launch, like the fan floor */
	int canLed = !na(gR.led_mode);
	if (canLed && !gLedApplied && !gFusBg) {   /* fus1 */
		if (gWantLed < 0 || gWantLed == gR.led_mode || mon_set_led(gWantLed) == 0)
			gLedApplied = 1;
		if (gWantLed >= 0)
			gR.led_mode = gWantLed;
	}
	for (int m = 0; m < 3; m++) {
		mBool(gLed[m], "setEnabled:", canLed);
		mLong(gLed[m], "setState:", canLed && gR.led_mode == m);
	}
	/* which GPIO drives it (XPSSMC 1.5.5): saved choice re-applied once per launch */
	int canPin = !na(gR.led_user);
	if (canPin && !gPinApplied && !gFusBg) {   /* fus1 */
		if (gWantPin < 0 || gWantPin == gR.led_user || mon_set_led_gpio(gWantPin) == 0)
			gPinApplied = 1;
		if (gWantPin >= 0)
			gR.led_user = gWantPin;
	}
	int sel = canPin ? mon_led_gpio_index(gR.led_user) : -1;
	for (int i = 0; i < MON_LED_GPIO_ITEMS; i++) {
		mon_led_gpio_label(i, gR.led_gpio, b, sizeof(b));
		m1(gPin[i], "setTitle:", ns(b));
		mBool(gPin[i], "setEnabled:", canPin);
		mLong(gPin[i], "setState:", i == sel);
	}
	mBool(gPinParent, "setEnabled:", canPin);
	if (gR.led[0])
		m1(gPinParent, "setToolTip:", ns(gR.led));
	/* keyboard lock lights (VoodooPS2Keyboard LEDMask, 5920G build): saved mask re-applied once per launch */
	int canKbd = !na(gR.kbd_leds);
	if (canKbd && !gKbdApplied && !gFusBg) {   /* fus1 */
		if (gWantKbd < 0 || gWantKbd == gR.kbd_leds || mon_set_kbd_leds(gWantKbd) == 0)
			gKbdApplied = 1;
		if (gWantKbd >= 0)
			gR.kbd_leds = gWantKbd;
	}
	static const int kbit[2] = {MON_KBD_CAPS, MON_KBD_NUM};
	for (int i = 0; i < 2; i++) {
		mBool(gKbd[i], "setEnabled:", canKbd);
		mLong(gKbd[i], "setState:", canKbd && (gR.kbd_leds & kbit[i]));
		m1(gKbd[i], "setToolTip:", canKbd ? (id)0 : ns("This laptop can\xE2\x80\x99" "t switch these lights."));   /* lay1a */
	}
	int allOff = (canLed || canKbd) && (!canLed || gR.led_mode == MON_LED_OFF) && (!canKbd || gR.kbd_leds == 0);
	mBool(gLightsOff, "setEnabled:", canLed || canKbd);
	mLong(gLightsOff, "setState:", allOff);
	mBool(gLightsParent, "setEnabled:", canLed || canKbd);
	int dbg = layDbg();                            /* lay1a */
	{   /* avail1 (ui7i parity): a greyed menu that can't work here is hidden, unless Show Unavailable Items is ticked */
		static int hid[5];
		int all = mon_pref_get_int("MenuShowUnavailable", 0, 1, 0);
		id it[5] = {gFanParent, gRadioParent[0], gRadioParent[1], gLightsParent, gPinParent};
		int off[5] = {!canFan, !gR.have_smc, !gR.have_smc, !(canLed || canKbd), !canPin};
		for (int i = 0; i < 5; i++) {
			int h = (off[i] && !all) || (i == 4 && !dbg);   /* lay1a: Light Pin is a Debug view item */
			if (h == hid[i] || !it[i] || !responds(it[i], "setHidden:"))   /* NSMenuItem setHidden: 10.5 */
				continue;
			mBool(it[i], "setHidden:", h);
			hid[i] = h;
		}
	}
	{   /* lay1a: the log marker and the unavailable-items switch show only in Debug view; the Debug EFI line stays, in
	       plain words outside it. Set when the view changes, not at every 2 s refresh. Nothing is switched. */
		static int was = -1;
		if (was != dbg) {
			was = dbg;
			if (gFlickItem) mBool(gFlickItem, "setHidden:", !dbg);
			if (gAvailItem) mBool(gAvailItem, "setHidden:", !dbg);
			if (gDbgEfiItem)
				m1(gDbgEfiItem, "setTitle:", ns(dbg ? "Debug EFI: Full Logs On" : "Troubleshooting Mode Is On (Uses More Battery)"));
		}
	}
	agentPath(b, sizeof(b));
	mLong(gLogin, "setState:", access(b, 0) == 0);
	mBool(gBright, "setEnabled:", !na(gR.bright));
	mLong(gUnlockBright, "setState:", mon_pref_get_int("UnlockBrightness", 0, 1, 0));   /* bri2 */
	if (!na(gR.bright) && CFAbsoluteTimeGetCurrent() >= gBrightHold) {
		mDouble(gBright, "setDoubleValue:", (double)gR.bright);
		gBrightSent = gR.bright;
	}
}

/* ---- XPS 2.8.8 (from AspireSMC 2.9.9; owner, 26 Nov 2026
   ). Nothing XPSSMC ships holds a sleep assertion or
   sends input by itself (checked 26 Nov: app, pane, kext, installer). When the laptop is still awake 2 minutes past its
   own sleep timer with no key or trackpad use, the log says who holds it (what pmset -g assertions lists), once per idle
   stretch and then every hour. Read only: it never holds, delays or cancels a sleep. */
extern void *dlsym(void *handle, const char *symbol);
/* osv1: looked up, so the app also starts on macOS older than these calls (Input Monitoring 10.15, the event ones 11) */
static int accHid(int type) {                      /* 0 = allowed; no such permission before 10.15 */
	int (*f)(int) = (int (*)(int))dlsym((void *)-2, "IOHIDCheckAccess");
	return f ? f(type) : 0;
}
static unsigned char accHidAsk(int type) {
	unsigned char (*f)(int) = (unsigned char (*)(int))dlsym((void *)-2, "IOHIDRequestAccess");
	return f ? f(type) : 1;
}
static unsigned char accPost(void) {
	unsigned char (*f)(void) = (unsigned char (*)(void))dlsym((void *)-2, "CGPreflightPostEventAccess");
	unsigned char (*t)(void) = (unsigned char (*)(void))dlsym((void *)-2, "AXIsProcessTrusted");
	return f ? f() : t ? t() : 1;
}
static void accPostAsk(void) {
	unsigned char (*f)(void) = (unsigned char (*)(void))dlsym((void *)-2, "CGRequestPostEventAccess");
	if (f) f();
}
static long long hidIdleMs(void) {
	long long ns = -1;
	io_object_t s = IOServiceGetMatchingService(0, IOServiceMatching("IOHIDSystem"));
	CFStringRef k = CFStringCreateWithCString(0, "HIDIdleTime", kCFStringEncodingUTF8);
	CFTypeRef v = (s && k) ? IORegistryEntryCreateCFProperty(s, k, 0, 0) : 0;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &ns);
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (s) IOObjectRelease(s);
	return ns < 0 ? -1 : ns / 1000000;
}
static int sleepTimerMin(void) {                   /* the current power source's "Computer sleep", minutes; 0 never */
	static int cached = -2;
	static CFAbsoluteTime at;
	CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
	if (cached != -2 && now - at < 300)
		return cached;
	at = now;
	cached = -1;
	CFStringRef k = CFStringCreateWithCString(0, "System Sleep Timer", kCFStringEncodingUTF8);
	CFDictionaryRef (*act)(void) = (CFDictionaryRef (*)(void))dlsym((void *)-2, "IOPMCopyActivePMPreferences");
	CFDictionaryRef d = (act && k) ? act() : 0;
	if (d) {
		CFTypeRef v = CFDictionaryGetValue(d, k);
		int m = -1;
		if (v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &m))
			cached = m;
		CFRelease(d);
	} else if (k) {                                /* no active profile call: the longer of the AC and battery timers */
		CFDictionaryRef (*all)(void) = (CFDictionaryRef (*)(void))dlsym((void *)-2, "IOPMCopyPMPreferences");
		CFDictionaryRef p = all ? all() : 0;
		static const char *const src[2] = {"AC Power", "Battery Power"};
		for (int i = 0; p && i < 2; i++) {
			CFStringRef sk = CFStringCreateWithCString(0, src[i], kCFStringEncodingUTF8);
			CFTypeRef sd = sk ? CFDictionaryGetValue(p, sk) : 0;
			CFTypeRef v = (sd && CFGetTypeID(sd) == CFDictionaryGetTypeID()) ? CFDictionaryGetValue((CFDictionaryRef)sd, k) : 0;
			int m = -1;
			if (v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &m) && m >= 0)
				cached = (m == 0 || cached == 0) ? 0 : m > cached ? m : cached;    /* never wins: no false alarm */
			if (sk) CFRelease(sk);
		}
		if (p) CFRelease(p);
	}
	if (k) CFRelease(k);
	return cached;
}
/* "coreaudiod (PreventUserIdleSystemSleep "com.apple.audio..."), iTunes (...)"; -1 = this system cannot list them */
static int sleepHolders(char *b, size_t n, int *ours) {
	void *rt = (void *)-2;
	int (*byPid)(CFDictionaryRef *) = (int (*)(CFDictionaryRef *))dlsym(rt, "IOPMCopyAssertionsByProcess");
	CFIndex (*dCount)(CFDictionaryRef) = (CFIndex (*)(CFDictionaryRef))dlsym(rt, "CFDictionaryGetCount");
	void (*dKV)(CFDictionaryRef, const void **, const void **) =
		(void (*)(CFDictionaryRef, const void **, const void **))dlsym(rt, "CFDictionaryGetKeysAndValues");
	CFIndex (*aCount)(CFArrayRef) = (CFIndex (*)(CFArrayRef))dlsym(rt, "CFArrayGetCount");
	const void *(*aAt)(CFArrayRef, CFIndex) = (const void *(*)(CFArrayRef, CFIndex))dlsym(rt, "CFArrayGetValueAtIndex");
	int (*pName)(int, void *, uint32_t) = (int (*)(int, void *, uint32_t))dlsym(rt, "proc_name");
	b[0] = 0;
	*ours = 0;
	CFDictionaryRef all = 0;
	if (!byPid || !dCount || !dKV || !aCount || !aAt || byPid(&all) != 0 || !all)
		return -1;
	enum { MAXP = 24 };
	const void *pk[MAXP], *pv[MAXP];
	CFIndex np = dCount(all);
	if (np > MAXP)
		np = MAXP;                                 /* GetKeysAndValues fills them all: only call it when they fit */
	size_t len = 0;
	int found = 0;
	if (dCount(all) <= MAXP) {
		dKV(all, pk, pv);
		CFStringRef kT = CFStringCreateWithCString(0, "AssertType", kCFStringEncodingUTF8);
		CFStringRef kN = CFStringCreateWithCString(0, "AssertName", kCFStringEncodingUTF8);
		CFStringRef kL = CFStringCreateWithCString(0, "AssertLevel", kCFStringEncodingUTF8);
		for (CFIndex i = 0; i < np && kT && kN && kL; i++) {
			int pid = -1;
			if (!pk[i] || CFGetTypeID(pk[i]) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)pk[i], kCFNumberSInt32Type, &pid))
				continue;
			char proc[64] = "";
			if (!pName || pName(pid, proc, sizeof(proc)) <= 0)
				snprintf(proc, sizeof(proc), "pid %d", pid);
			CFArrayRef arr = (CFArrayRef)pv[i];
			for (CFIndex j = 0, na = arr ? aCount(arr) : 0; j < na && j < 8; j++) {
				CFDictionaryRef a = (CFDictionaryRef)aAt(arr, j);
				if (!a || CFGetTypeID(a) != CFDictionaryGetTypeID())
					continue;
				CFTypeRef lv = CFDictionaryGetValue(a, kL);
				int level = 255;
				if (lv && CFGetTypeID(lv) == CFNumberGetTypeID())
					CFNumberGetValue((CFNumberRef)lv, kCFNumberSInt32Type, &level);
				if (level == 0)
					continue;                      /* released: pmset does not count it either */
				char type[48] = "?", name[64] = "";
				CFTypeRef tv = CFDictionaryGetValue(a, kT), nv = CFDictionaryGetValue(a, kN);
				if (tv && CFGetTypeID(tv) == CFStringGetTypeID())
					CFStringGetCString((CFStringRef)tv, type, sizeof(type), kCFStringEncodingUTF8);
				if (nv && CFGetTypeID(nv) == CFStringGetTypeID())
					CFStringGetCString((CFStringRef)nv, name, sizeof(name), kCFStringEncodingUTF8);
				if (strstr(proc, "XPSSMC") || strstr(name, "XPSSMC"))
					*ours = 1;
				if (len + 8 < n) {
					int w = snprintf(b + len, n - len, "%s%s (%s%s%s%s)", found ? ", " : "", proc, type, name[0] ? " \"" : "",
						name, name[0] ? "\"" : "");
					len = w > 0 && (size_t)w < n - len ? len + (size_t)w : n - 1;
				}
				found++;
			}
		}
		if (kT) CFRelease(kT);
		if (kN) CFRelease(kN);
		if (kL) CFRelease(kL);
	} else
		snprintf(b, n, "%ld programs hold power assertions (too many to list here: pmset -g assertions)", (long)dCount(all));
	CFRelease(all);
	return found;
}
static void idleWatch(void) {
	static int reported;                           /* idle minutes at the last line, 0 = none in this idle stretch */
	long long ms = hidIdleMs();
	int timer = sleepTimerMin();
	if (ms < 0 || timer <= 0) {
		reported = 0;
		return;
	}
	int idle = (int)(ms / 60000);
	if (idle < timer) {
		reported = 0;
		return;
	}
	if (idle < timer + 2 || (reported && idle < reported + 60))
		return;
	reported = idle;
	char who[700];
	int ours = 0, r = sleepHolders(who, sizeof(who), &ours);
	syslog(LOGN, "XPSSMC: power: no key or trackpad use for %d min, past the %d min sleep timer, the laptop is still awake: %s%s",
		idle, timer, r < 0 ? "this system cannot list what holds it" : r == 0 && !who[0] ?
		"no program holds a sleep assertion (a driver, an open ssh / Terminal session with ttyskeepawake, or the kernel)" : who,
		r > 0 ? (ours ? " - one of them is XPSSMC, please send this log" : " (none of them are ours)") : "");
}

static void osdPoll(void);
/* UI round 2 (owner, 10 Dec): no subwoofer keeper - the XPS 15 9550 has no separate subwoofer */

/* UI round 3 (owner rule: nothing polls while hidden or keeps the laptop awake). Each job runs only while it is needed:
   - osdPoll, every 0.5 s: the on-screen display for Wi-Fi / Bluetooth / adapter / low battery. Only while ShowOSD is
     on and the display is awake.
   - refresh: the menu, every 2 s while it is open; the readings in the menu bar, every 5 s while they are shown;
     otherwise every 30 s for the background work in it (the SD reader's after-wake step, which the timer still wakes
     for on time, and the saved fan / light settings once per launch).
   - the menu bar icon and the pane's Permissions rows every 5 s; the Wi-Fi key and media key listeners every 10 s
     until they are up; the sleep watch once a minute.
   While the display or the system sleeps only the sleep watch runs (once a minute: it is what reports a laptop that
   stays awake with its display off). A timer only waits; it never keeps the laptop awake. */
static CFRunLoopTimerRef gTick;
static int gScreensOff, gSysOff, gOsdOn = -1, gOsdRebase;   /* rebase: 1 after a pause, 2 after a system sleep */
static double gDrvDue;                             /* drvw2: set at every kind of wake, see aFusBecome */
static int gSysSlept;                              /* the system slept during this pause (not only the display) */
static double gNextIcon, gNextRefresh, gNextIdle, gNextWatch, gNextLive, gNextOsd;   /* istat8: gNextLive; bat1: gNextOsd */

static int displayAsleep(void) {                   /* 1 / 0, or -1 when CoreGraphics does not say */
	static int (*isAsleep)(uint32_t);
	static uint32_t (*mainDisplay)(void);
	static int looked;
	if (!looked) {
		looked = 1;
		isAsleep = (int (*)(uint32_t))dlsym((void *)-2, "CGDisplayIsAsleep");
		mainDisplay = (uint32_t (*)(void))dlsym((void *)-2, "CGMainDisplayID");
	}
	return isAsleep && mainDisplay ? isAsleep(mainDisplay()) != 0 : -1;
}
static int darwinMajor(void);
static int flat(void) { return 1; }               /* readings7f: XPSSMC runs on 10.15+, always the flat menu bar */
static const char *wifiText(const char *t) { return t; }   /* readings7f: "Wi-Fi" is right on 10.15+ */
static void mon_notice(const char *kind, const char *title, const char *body) {   /* readings7f: Notification Center */
	id c = C("NSUserNotificationCenter"), n = C("NSUserNotification");
	if (!c || !n)
		return;
	id note = m0(m0(n, "alloc"), "init");
	m1(note, "setTitle:", ns(title));
	m1(note, "setInformativeText:", ns(body));
	m1(m0(c, "defaultUserNotificationCenter"), "deliverNotification:", note);
	m0(note, "release");
	syslog(LOGN, "XPSSMC: notice (%s): %s", kind, title);
}
extern double strtod(const char *, char **);      /* 1216i: mon_awake.inc parses the sleep time */
#include "mon_awake.inc"                       /* readings7f: Keep Awake (from AspireSMC 10 Dec) */
/* open1 (17 Dec): shell commands never run on the main thread (the app's menus and keys stay responsive) */
typedef struct dispatch_queue_s *mon_dq;
extern struct dispatch_queue_s _dispatch_main_q;
extern mon_dq dispatch_get_global_queue(long prio, unsigned long flags);
extern void dispatch_async_f(mon_dq q, void *ctx, void (*fn)(void *));
extern FILE *fmemopen(void *buf, size_t size, const char *mode);          /* 10.13+; this app is 10.15+ */
extern unsigned long fread(void *ptr, unsigned long size, unsigned long n, void *stream);   /* as declared further down */
extern void *calloc(size_t n, size_t sz);
extern void *realloc(void *p, size_t sz);
extern void free(void *p);
extern char *strdup(const char *s);
static void bgRunJob(void *c) { system((const char *)c); free(c); }
static void bgRun(const char *cmd) {               /* fire and forget, on a background queue */
	char *c = strdup(cmd);
	if (c) dispatch_async_f(dispatch_get_global_queue(0, 0), c, bgRunJob);
}
#define BG_SLOTS 4
static struct { const char *cmd; char *out; size_t len; double t; int busy; } gBgOut[BG_SLOTS];
typedef struct { int slot; char *buf; size_t len; } BgDone;
static void bgOutSet(void *p) {                    /* main queue: swap the new output in */
	BgDone *d = p;
	free(gBgOut[d->slot].out);
	gBgOut[d->slot].out = d->buf;
	gBgOut[d->slot].len = d->len;
	gBgOut[d->slot].t = CFAbsoluteTimeGetCurrent();
	gBgOut[d->slot].busy = 0;
	free(d);
}
static void bgOutJob(void *p) {                    /* background queue: run the command, collect at most 256 KB */
	BgDone *d = p;
	FILE *f = popen(gBgOut[d->slot].cmd, "r");
	if (f) {
		char tmp[4096];
		size_t n;
		while ((n = fread(tmp, 1, sizeof(tmp), f)) > 0 && d->len < 262144) {
			char *nb = realloc(d->buf, d->len + n + 1);
			if (!nb) break;
			d->buf = nb;
			memcpy(d->buf + d->len, tmp, n);
			d->len += n;
		}
		pclose(f);
	}
	dispatch_async_f(&_dispatch_main_q, d, bgOutSet);
}
/* the last output of a fixed command as a FILE to read with fgets (0 before the first run); asks for a fresh run in
   the background when the one held is older than 2 s. Main thread only; cmd must be a string literal. */
static FILE *bgOut(int slot, const char *cmd) {
	if (slot < 0 || slot >= BG_SLOTS) return 0;
	gBgOut[slot].cmd = cmd;
	if (!gBgOut[slot].busy && CFAbsoluteTimeGetCurrent() - gBgOut[slot].t > 2.0) {
		BgDone *d = calloc(1, sizeof(*d));
		if (d) {
			d->slot = slot;
			gBgOut[slot].busy = 1;
			dispatch_async_f(dispatch_get_global_queue(0, 0), d, bgOutJob);
		}
	}
	return gBgOut[slot].out && gBgOut[slot].len ? fmemopen(gBgOut[slot].out, gBgOut[slot].len, "r") : 0;
}
#include "mon_wakelog.inc"                     /* wake2b: wake.log, one line per sleep / wake step (background queue) */
/* drain1: from the minute tick. Awake time only: a gap (sleep), the adapter or a rising charge starts again */
static void drainWatch(double now) {
	static double t0, last, e;                     /* start, the last minute, mWh used since the start */
	static int m0h, mvLast, off;
	int mah, mv, pct;
	int ok = mon_read_drain(&mah, &mv, &pct);
	if (!ok || !t0 || now - last > 90.0 || now < last || mah > m0h) {
		t0 = ok ? now : 0;
		e = 0; off = 0;
	} else {
		e += (m0h - mah) * (mv + mvLast) / 2000.0;
		off += gScreensOff != 0;
	}
	m0h = mah; mvLast = mv; last = now;
	if (!t0 || now - t0 < 600.0)
		return;
	char s[60];
	int w = (int)(e * 36.0 / (now - t0) + 0.5);    /* tenths of a watt */
	snprintf(s, sizeof s, "battery %d %%, %d.%d W over %d min%s", pct, w / 10, w % 10, (int)((now - t0) / 60.0 + 0.5),
	         off > 5 ? ", display off" : "");
	if (!gWlQ)
		gWlQ = dispatch_queue_create("org.xpssmc.wakelog", 0);
	wlPushBat(time(0), s, mon_read_bright());      /* batline1: + backlight, Thunderbolt chip, link power saving */
	t0 = now;
	e = 0; off = 0;
}
#include "mon_readings.inc"                    /* readings7f: menu bar readings */
#include "mon_readitems.inc"                   /* readings7f: one item and menu per reading */
#include "mon_ddc.inc"                         /* ddc1x: external monitors and TVs (DDC/CI) */
static void tickSoon(void) {
	if (gTick)
		CFRunLoopTimerSetNextFireDate(gTick, CFAbsoluteTimeGetCurrent() + 0.05);
}
static void tick(CFRunLoopTimerRef t, void *info) {
	double now = CFAbsoluteTimeGetCurrent();
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	double *due[6] = {&gNextIcon, &gNextRefresh, &gNextIdle, &gNextWatch, &gNextLive, &gNextOsd};
	for (int i = 0; i < 6; i++)                    /* br: the clock went back (time server, start-up): due now, not then */
		if (*due[i] > now + 61.0) *due[i] = now;
	if (now >= gNextIdle) {
		idleWatch();                               /* 2.8.8: once a minute, also while the display sleeps */
		drainWatch(now);                           /* drain1 */
		gNextIdle = now + 60.0;
	}
	if ((gScreensOff || gSysOff) && (!gSysOff || now - gSlpAt >= 60.0) && displayAsleep() == 0) {   /* a wake notice that never came: the display is on, */
		gScreensOff = gSysOff = 0;                 /* so someone may be looking (verify: also a missed DidWake) */
		wlog("wake: display on without a wake notice", 0);   /* wake2b */
		gDrvDue = CFAbsoluteTimeGetCurrent() + 10.0;   /* drvw2 */
		gOsdRebase = gSysSlept ? 2 : 1;            /* gSysSlept stays for the DidWake that may still come */
		touchArmWake();                            /* tch1c */
		gNextRefresh = gNextIcon = now;
	}
	awakeTick();                                   /* readings7f: Keep Awake end and guards, also with the screen off */
	if (gScreensOff || gSysOff) {
		CFRunLoopTimerSetNextFireDate(t, gNextIdle);
		m0(pool, "drain");
		return;
	}
	if (now >= gNextWatch) {                       /* every 10 s until XPSSMC is up / Input Monitoring is allowed */
		if (!gNoteObj)
			watchWifiKey();
		if (!gMediaTap)
			watchMediaKeys();
		touchWatch();                              /* tch1: until Input Monitoring is on */
		gNextWatch = now + 10.0;
	}
	if (now >= gNextIcon) {
		setupPublish();                            /* 2.7.7: for the pane's Permissions rows */
		applyIcon(0);                              /* 2.8.8: the pane may have changed the menu bar icon */
		int on = mon_pref_get_int("ShowOSD", 0, 1, 1);   /* the pane's Show keys and events on screen */
		if (on && gOsdOn == 0)
			gOsdRebase = 1;
		gOsdOn = on;
		gNextIcon = now + 5.0;
	}
	if (gOsdOn && now >= gNextOsd) {               /* bat1: every 5 s; powerNote brings it forward */
		osdPoll();
		gNextOsd = now + 5.0;
	}
	if (gSdAt > gLastRefresh && gSdAt < gNextRefresh)
		gNextRefresh = gSdAt;
	if (now >= gNextRefresh) {
		refresh();
		gNextRefresh = now + (gOpen ? 2.0 : gShowReadings ? 5.0 : 30.0);
		if (gSdAt > gLastRefresh && gSdAt < gNextRefresh)
			gNextRefresh = gSdAt;
	}
	if (isOpen >= 0 && now >= gNextLive) {         /* istat8: an open reading menu, every 2 s (nothing while closed) */
		isLive();
		gNextLive = now + 2.0;
	}
	double next = gNextIcon;                       /* bat1: always sleeps until the next job (was twice a second) */
	if (isOpen >= 0 && gNextLive < next) next = gNextLive;
	if (gNextRefresh < next) next = gNextRefresh;
	if (gNextWatch < next && (!gNoteObj || !gMediaTap)) next = gNextWatch;
	if (gNextIdle < next) next = gNextIdle;
	if (gOsdOn && gNextOsd < next) next = gNextOsd;
	if (next < now + 0.5) next = now + 0.5;
	if (gDdcOn && !gMediaTap && ddc_count() > 0 && mon_pref_get_int("DDCSync", 0, 1, 1) && next > now + 1.0)
		next = now + 1.0;                      /* an external screen follows the brightness, and the keys can't be seen */
	ddcTick();                                      /* ddc1x: built-in brightness -> external screens; a missed wake notice */
	next = ddcNext(next, now);                      /* ddc1x: sooner only for a moment */
	CFRunLoopTimerSetNextFireDate(t, next);
	m0(pool, "drain");
}
/* NSWorkspace sleep / wake notices: the display and the system each have a flag (as the pane); the tick resumes when
   both are awake */
static void sleepNote(id note, int off) {
	id nm = note ? m0(note, "name") : 0;
	const char *u = nm ? (const char *)m0(nm, "UTF8String") : 0;
	if (!u)
		return;
	int sys = strstr(u, "Screens") == 0;
	if (sys)
		gSysOff = off;
	else
		gScreensOff = off;
	ddcPower(!gSysOff && !gScreensOff);            /* ddc1x: no DDC until 12 s after the last wake notice */
	if (sys && off)
		gSysSlept = 1;
	if (sys && off)
		gSlpAt = CFAbsoluteTimeGetCurrent();
	if (off)
		touchSleep();                              /* tch1: let go of the touchscreen before the sleep */
	wlog(off ? (sys ? "sleep: system" : "sleep: screens") : (sys ? "wake: system" : "wake: screens"), 0);   /* wake2b */
	if (off || gScreensOff || gSysOff)
		return;
	gOsdRebase = gSysSlept ? 2 : 1;
	gSysSlept = 0;
	gNextRefresh = gNextIcon = CFAbsoluteTimeGetCurrent();
	tickSoon();
}
static void aWillSleep(id self, SEL _c, id note) { sleepNote(note, 1); }

/* ---- actions (types "v@:@") ---- */
static void aFan(id self, SEL _c, id sender) {
	int l = (int)mGetLong(sender, "tag");
	if (mon_set_fan(l) != 0) {
		NSBeep();
		return;
	}
	gWantFan = l;
	gFanApplied = 1;
	mon_save_fan_pref(l);
	refresh();
}

/* bri2: Unlock Full Brightness - the raw panel level instead of macOS's brightness (mon_io.c reads the preference) */
static void aUnlockBright(id self, SEL _c, id sender) {
	mon_pref_set_int("UnlockBrightness", !mon_pref_get_int("UnlockBrightness", 0, 1, 0));
	gBrightSent = -1;
	refresh();
}
/* continuous: every step of a drag; only whole-percent changes go to the display */
static void aBright(id self, SEL _c, id sender) {
	int v = (int)(mGetDouble(sender, "doubleValue") + 0.5);
	gBrightHold = CFAbsoluteTimeGetCurrent() + 3.0;
	if (v == gBrightSent)
		return;
	double t0 = CFAbsoluteTimeGetCurrent();
	int kr = mon_set_brightness(v);
	ddcFollow(v);                                  /* ddc1x: the external screens at once */
	double ms = (CFAbsoluteTimeGetCurrent() - t0) * 1000.0;
	if (kr == 0)
		gBrightSent = v;
	/* 1.8: "the system freezes for a second when changing brightness" (10.7+): how long the set call itself takes */
	if (ms >= 40.0)
		syslog(5, "XPSSMC: brightness %d %% took %d ms (result 0x%x)", v, (int)ms, (unsigned)kr);
}

static void radio(int dev, id sender) {
	if (mon_set_radio(dev, (int)mGetLong(sender, "tag")) != 0)
		NSBeep();
	refresh();
}
static void aWifi(id self, SEL _c, id sender) { radio(0, sender); }
static void aBt(id self, SEL _c, id sender) { radio(1, sender); }

static void aPin(id self, SEL _c, id sender) {
	int code = mon_led_gpio_code((int)mGetLong(sender, "tag"));
	if (mon_set_led_gpio(code) != 0) {
		NSBeep();
		return;
	}
	gWantPin = code;
	gPinApplied = 1;
	mon_pref_set_int("WlanLedGpio", code);
	refresh();
}

static void aLed(id self, SEL _c, id sender) {
	int m = (int)mGetLong(sender, "tag");
	if (mon_set_led(m) != 0) {
		NSBeep();
		return;
	}
	gWantLed = m;
	gLedApplied = 1;
	mon_pref_set_int("WlanLedMode", m);
	refresh();
}

/* Caps Lock / Num Lock light on / off (tag = LEDMask bit) */
static void aKbd(id self, SEL _c, id sender) {
	int bit = (int)mGetLong(sender, "tag");
	MonReadings r;
	mon_read(&r);
	if (na(r.kbd_leds)) {
		NSBeep();
		return;
	}
	int mask = (r.kbd_leds & bit) ? (r.kbd_leds & ~bit) : (r.kbd_leds | bit);
	if (mon_set_kbd_leds(mask) != 0) {
		NSBeep();
		return;
	}
	gWantKbd = mask;
	gKbdApplied = 1;
	refresh();
}

/* All Lights Off (checked) / back on: WiFi light + keyboard lights, the old settings kept by mon_lights_off */
static void aLights(id self, SEL _c, id sender) {
	int off = mGetLong(sender, "state") == 0;
	if (mon_lights_off(off) != 0)
		NSBeep();
	gWantLed = mon_pref_get_int("WlanLedMode", MON_LED_AUTO, MON_LED_OFF, -1);
	gWantKbd = mon_pref_get_int("KbdLedMask", 0, MON_KBD_ALL, -1);
	gLedApplied = gKbdApplied = 1;
	refresh();
}

static void aPrefs(id self, SEL _c, id sender) {
	char p[512];
	{   /* paneopen1: pane 2.10.0 opens the page named in PaneOpen (tag 1 cooling, 2 battery) */
		long t = sender ? mGetLong(sender, "tag") : 0;
		if (t == 1) mon_pref_set_str("PaneOpen", "cooling");
		else if (t == 2) mon_pref_set_str("PaneOpen", "battery");
	}
	const char *home = getenv("HOME");
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	snprintf(p, sizeof(p), "/Library/PreferencePanes/XPSSMC.prefPane");      /* 1.9: renamed; the old name as fallback */
	if (access(p, 0) != 0)
		snprintf(p, sizeof(p), "/Library/PreferencePanes/XPSSMC.prefPane");
	if (access(p, 0) != 0)
		snprintf(p, sizeof(p), "%s/Library/PreferencePanes/XPSSMC.prefPane", home ? home : "");
	if (access(p, 0) != 0 || !mB1(ws, "openFile:", ns(p)))
		NSBeep();
}

/* XML-escape a path into the LaunchAgent plist */
static void xmlPath(const char *in, char *out, size_t n) {
	size_t w = 0;
	for (size_t i = 0; in[i] && w + 6 < n; i++) {
		const char *rep = in[i] == '&' ? "&amp;" : in[i] == '<' ? "&lt;" : in[i] == '>' ? "&gt;" : 0;
		if (rep)
			for (size_t k = 0; rep[k]; k++) out[w++] = rep[k];
		else
			out[w++] = in[i];
	}
	out[w] = 0;
}

static void aAvail(id self, SEL _c, id sender) {   /* avail1: Show Unavailable Items */
	int on = !mon_pref_get_int("MenuShowUnavailable", 0, 1, 0);
	mon_pref_set_int("MenuShowUnavailable", on);
	mLong(sender, "setState:", on);
	refresh();
}
static void aLogin(id self, SEL _c, id sender) {
	char p[512], dir[512], exe[1024], esc[1200];
	agentPath(p, sizeof(p));
	if (sender && access(p, 0) != 0 && !ownExe(exe, sizeof(exe))) {   /* dmg1 */
		syslog(LOGN, "XPSSMC: open at login: opened from a disk image and not in Applications yet, nothing changed");
		NSBeep();
		return;
	}
	if (access(p, 0) == 0) {
		if (unlink(p) != 0)
			NSBeep();
		if (sender)
			mon_pref_set_int("LoginOff", 1);       /* 2.7.7: the owner turned it off - Setup leaves it off */
		refresh();
		return;
	}
	if (sender)
		mon_pref_set_int("LoginOff", 0);
	if (!ownExe(exe, sizeof(exe)))                 /* dmg1 */
		return;
	const char *home = getenv("HOME");
	snprintf(dir, sizeof(dir), "%s/Library/LaunchAgents", home ? home : "");
	mkdir(dir, 0755);
	xmlPath(exe, esc, sizeof(esc));
	FILE *f = fopen(p, "w");
	if (!f) {
		NSBeep();
		return;
	}
	fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		  "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		  "<plist version=\"1.0\">\n<dict>\n\t<key>Label</key>\n\t<string>" APP_ID "</string>\n"
		  "\t<key>ProgramArguments</key>\n\t<array>\n\t\t<string>", f);
	fputs(esc, f);
	fputs("</string>\n\t</array>\n\t<key>RunAtLoad</key>\n\t<true/>\n\t<key>LimitLoadToSessionType</key>\n"
		  "\t<string>Aqua</string>\n</dict>\n</plist>\n", f);
	fclose(f);
	refresh();
}

static void aShowReadings(id self, SEL _c, id sender) {
	gShowReadings = !gShowReadings;
	CFStringRef k = CFStringCreateWithCString(0, "ShowReadings", kCFStringEncodingUTF8);
	CFStringRef a = CFStringCreateWithCString(0, APP_ID, kCFStringEncodingUTF8);
	if (k && a) {
		CFPreferencesSetAppValue(k, gShowReadings ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse, a);
		CFPreferencesAppSynchronize(a);
	}
	if (k) CFRelease(k);
	if (a) CFRelease(a);
	refresh();
	gNextRefresh = CFAbsoluteTimeGetCurrent() + (gShowReadings ? 5.0 : 30.0);   /* UI round 3 */
	tickSoon();
}

static void aQuit(id self, SEL _c, id sender) { ddcQuit(); awStop("quit"); m1(m0(C("NSApplication"), "sharedApplication"), "terminate:", (id)0); }

/* ---- 1.8: on-screen display ---- */
/* 2.6 (owner):
   - brightness (Fn + arrows) is shown by the system's own bezel: BezelServices' BSDoGraphicWithMeterAndTimeout
     (BezelUIServer, 10.5 - 10.12) or OSD.framework's OSDManager (10.10 and later) - the very picture F1 / F2 give on
     a Mac of that OS X version. Preference OsdNative = 0 goes back to our own panel.
   - our own panel (WiFi, Bluetooth, power source, battery low: the system has no picture for these) follows the
     system's look: 10.6 - 10.9 dark translucent 210 x 206 with white art and blocks; 10.10 - 10.15 light frosted
     200 x 200 with dark art; 11 and later dark frosted 200 x 200 with a thin bar. */
/* XPS 2.7.2 (owner): style 3 = macOS 26 Tahoe - a glass pill at
   the top right under the menu bar, symbol left, caption and a thin bar; style 2 = macOS 11 - 15 - the 200 point
   frosted square low in the middle with one thin bar. Both follow Light / Dark appearance. */
/* 2.9.17:
    style 3 ONLY. The capsule has the size of the system's own (308 x 64, ends fully
   round) and sits 8 pt under the menu bar and 8 pt from the edge like it; its window is 16 pt larger on every side
   (gOsdPad), because the glass draws its rim and shadow outside its own frame - flush with the window they were cut
   off straight, which made the ends look wrong - and the window's own shadow is off. The ink follows the SYSTEM's
   Light / Dark setting alone and the glass is tinted towards it (preference OsdTint, percent, 0 = plain glass), so
   a bright window behind it no longer turns a Dark panel light. Styles 0 - 2 are untouched. */
#define OSD_W (gOsdStyle == 3 ? 308 : gOsdStyle ? 200 : 210)
#define OSD_H (gOsdStyle == 3 ? 64 : gOsdStyle ? 200 : 206)
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *handle, const char *symbol);
static int gOsdStyle;                              /* 0 classic, 1 light (10.10 - 10.15), 2 dark (11+) */
static int darwinMajor(void) {
	static int v;
	if (!v) {
		char b[32] = "";
		size_t n = sizeof(b) - 1;
		v = 10;
		if (!sysctlbyname("kern.osrelease", b, &n, 0, 0)) {
			int x = 0;
			for (const char *p = b; *p >= '0' && *p <= '9'; p++)
				x = x * 10 + (*p - '0');
			if (x >= 8)
				v = x;
		}
	}
	return v;
}
/* level 0 - 16. Returns 1 when the system's bezel was asked to show it. */
static int osdNativeBright(int level) {
	static int tried, logged;
	static void *(*bs)(uint32_t, uint32_t, int, float, int);
	static id mgr;
	static const char *osdSel = "showImage:onDisplayID:priority:msecUntilFade:filledChiclets:totalChiclets:locked:";
	if (!mon_pref_get_int("OsdNative", 0, 1, 1) || level < 0)
		return 0;
	if (!tried) {
		tried = 1;
		void *h = dlopen("/System/Library/PrivateFrameworks/BezelServices.framework/Versions/A/BezelServices", 1);
		if (h)
			bs = (void *(*)(uint32_t, uint32_t, int, float, int))dlsym(h, "BSDoGraphicWithMeterAndTimeout");
		if (!bs && dlopen("/System/Library/PrivateFrameworks/OSD.framework/Versions/A/OSD", 1)) {
			mgr = m0(C("OSDManager"), "sharedManager");
			if (mgr && !((BOOL (*)(id, SEL, SEL))objc_msgSend)(mgr, S("respondsToSelector:"), S(osdSel)))
				mgr = 0;
		}
	}
	if (!logged) {
		logged = 1;
		syslog(5, "XPSSMC: brightness display: %s", bs ? "the system's bezel (BezelServices)" : mgr ?
			"the system's bezel (OSD.framework)" : "our own panel (no system bezel interface found)");
	}
	uint32_t (*mainDisplay)(void) = (uint32_t (*)(void))dlsym((void *)-2, "CGMainDisplayID");
	uint32_t disp = mainDisplay ? mainDisplay() : 0;
	if (bs) {
		bs(disp, 0xFFFFFFF7u, 0, (float)level / 16.0f, 1);         /* BSGraphicBacklightMeter */
		return 1;
	}
	if (mgr) {
		((void (*)(id, SEL, long long, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, BOOL))objc_msgSend)(mgr, S(osdSel),
			1LL, disp, 0x1F4u, 1000u, (uint32_t)level, 16u, 0);      /* OSDGraphicBacklight */
		return 1;
	}
	return 0;
}
extern void CFRunLoopTimerInvalidate(CFRunLoopTimerRef timer);
static id gOsdWin, gOsdView, gOsdImg[MON_ICON_KBDLIGHT + 1];
static int gOsdDark = -1;                          /* the appearance the cached art was drawn for */
static int osdIsDark(void) {
	id app = m0(C("NSApplication"), "sharedApplication");
	id ap = app && ((BOOL (*)(id, SEL, SEL))objc_msgSend)(app, S("respondsToSelector:"), S("effectiveAppearance"))
		? m0(app, "effectiveAppearance") : 0;      /* rvw2: 10.14 and later */
	id nm = ap ? m0(ap, "name") : 0;
	const char *u = nm ? (const char *)m0(nm, "UTF8String") : 0;
	return u && strstr(u, "Dark") != 0;
}
static int gOsdIcon, gOsdLevel = -1, gOsdState;      /* state: 0 hidden, 1 shown, 2 fading */
static char gOsdText[48];
static double gOsdUntil, gOsdAlpha, gQuietUntil;
static CFRunLoopTimerRef gOsdFade;

static void fillRound(NSRect r, CGFloat rad, CGFloat white, CGFloat alpha) {
	id p = ((id (*)(id, SEL, NSRect, CGFloat, CGFloat))objc_msgSend)(C("NSBezierPath"),
		S("bezierPathWithRoundedRect:xRadius:yRadius:"), r, rad, rad);
	m0(((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSColor"), S("colorWithCalibratedWhite:alpha:"), white, alpha), "set");
	m0(p, "fill");
}

static id gOsdFx;                                  /* NSVisualEffectView behind the art (10.10 and later) */
static void osdDraw3(void);
static void osdDraw(id self, SEL _c, NSRect dirty) {
	if (gOsdStyle == 3) {
		osdDraw3();
		return;
	}
	CGFloat ink = gOsdStyle == 1 ? 0.27 : gOsdStyle == 2 && !gOsdDark ? 0.18 : 1.0;   /* art, lit blocks, text */
	if (gOsdStyle == 0)
		fillRound(R(0, 0, OSD_W, OSD_H), 22.0, 0.0, 0.42);
	else if (!gOsdFx)                                  /* no frosted view: a plain fill in its tone */
		fillRound(R(0, 0, OSD_W, OSD_H), 18.0, gOsdStyle == 1 ? 0.93 : 0.12, gOsdStyle == 1 ? 0.86 : 0.78);
	if (gOsdIcon >= 0 && gOsdIcon <= MON_ICON_KBDLIGHT) {
		if (!gOsdImg[gOsdIcon])
			gOsdImg[gOsdIcon] = (id)mon_icon_image(gOsdIcon, 104.0, ink);      /* kept for the app's life */
		if (gOsdImg[gOsdIcon]) {
			NSRect zero = {{0, 0}, {0, 0}};
			((void (*)(id, SEL, NSRect, NSRect, unsigned long, CGFloat))objc_msgSend)(gOsdImg[gOsdIcon],
				S("drawInRect:fromRect:operation:fraction:"), R((OSD_W - 104) / 2.0, gOsdStyle ? 66 : 72, 104, 104), zero, 2, 1.0);
		}
	}
	if (gOsdLevel >= 0 && gOsdStyle == 2) {            /* 11 and later: one thin bar */
		fillRound(R(20, 28, OSD_W - 40, 6), 3.0, ink, 0.22);
		if (gOsdLevel > 0)
			fillRound(R(20, 28, (OSD_W - 40) * gOsdLevel / 16.0, 6), 3.0, ink, 0.95);
	} else if (gOsdLevel >= 0) {                       /* 16 blocks, lit from the left */
		CGFloat x0 = (OSD_W - (16 * 9 + 15 * 2)) / 2.0;
		for (int i = 0; i < 16; i++)
			fillRound(R(x0 + i * 11, gOsdStyle ? 26 : 32, 9, gOsdStyle ? 6 : 8), gOsdStyle ? 0.0 : 1.0,
				i < gOsdLevel ? ink : 0.0, i < gOsdLevel ? 1.0 : gOsdStyle == 1 ? 0.16 : 0.40);
	}
	if (gOsdText[0]) {
		id str = ns(gOsdText);
		id keys[2] = {NSFontAttributeName, NSForegroundColorAttributeName};
		id vals[2] = {mFloat(C("NSFont"), gOsdStyle ? "systemFontOfSize:" : "boldSystemFontOfSize:", gOsdStyle ? 16.0 : 15.0), grey(ink)};
		id attr = ((id (*)(id, SEL, id *, id *, unsigned long))objc_msgSend)(C("NSDictionary"),
			S("dictionaryWithObjects:forKeys:count:"), vals, keys, 2);
		NSSize ts = ((NSSize (*)(id, SEL, id))objc_msgSend)(str, S("sizeWithAttributes:"), attr);
		NSPoint at = {(OSD_W - ts.width) / 2.0, gOsdLevel >= 0 ? (gOsdStyle ? 40.0 : 46.0) : 28.0};
		((void (*)(id, SEL, NSPoint, id))objc_msgSend)(str, S("drawAtPoint:withAttributes:"), at, attr);
	}
}

static void osdDraw3(void) {
	/* 2.9.17: gOsdDark is the system's setting (osdShow); the glass is tinted to it, so the ink no longer follows
	   whatever appearance the glass picks for its content */
	CGFloat ink = gOsdDark ? 1.0 : 0.12;
	if (!gOsdFx)
		fillRound(R(0, 0, OSD_W, OSD_H), OSD_H / 2.0, gOsdDark ? 0.16 : 0.96, 0.88);
	if (gOsdIcon >= 0 && gOsdIcon <= MON_ICON_KBDLIGHT) {
		if (!gOsdImg[gOsdIcon])
			gOsdImg[gOsdIcon] = (id)mon_icon_image(gOsdIcon, 30.0, ink);
		if (gOsdImg[gOsdIcon]) {
			NSRect zero = {{0, 0}, {0, 0}};
			((void (*)(id, SEL, NSRect, NSRect, unsigned long, CGFloat))objc_msgSend)(gOsdImg[gOsdIcon],
				S("drawInRect:fromRect:operation:fraction:"), R(20, (OSD_H - 30) / 2.0, 30, 30), zero, 2, 1.0);
		}
	}
	CGFloat tx = 64, tw = OSD_W - tx - 24;
	if (gOsdText[0]) {
		id str = ns(gOsdText);
		id keys[2] = {NSFontAttributeName, NSForegroundColorAttributeName};
		id f = C("NSFont") ? ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSFont"), S("systemFontOfSize:weight:"), 13.0, 0.3) : 0;
		id vals[2] = {f ? f : mFloat(C("NSFont"), "boldSystemFontOfSize:", 13.0), grey(ink)};
		id attr = ((id (*)(id, SEL, id *, id *, unsigned long))objc_msgSend)(C("NSDictionary"),
			S("dictionaryWithObjects:forKeys:count:"), vals, keys, 2);
		NSSize ts = ((NSSize (*)(id, SEL, id))objc_msgSend)(str, S("sizeWithAttributes:"), attr);
		NSPoint at = {tx, gOsdLevel >= 0 ? 32.0 : (OSD_H - ts.height) / 2.0};
		((void (*)(id, SEL, NSPoint, id))objc_msgSend)(str, S("drawAtPoint:withAttributes:"), at, attr);
	}
	if (gOsdLevel >= 0) {                          /* a thin bar under the caption */
		fillRound(R(tx, 18, tw, 6), 3.0, ink, 0.20);
		if (gOsdLevel > 0)
			fillRound(R(tx, 18, tw * gOsdLevel / 16.0, 6), 3.0, ink, 0.92);
	}
}

/* 2.7.4 (owner): the panel slides
   and fades with Core Animation (NSAnimationContext + the window's animator: drawn by WindowServer, no timer ticks
   of ours), and one one-shot timer per panel decides when it goes. Nothing runs while it is hidden. */
static int responds(id o, const char *sel) {
	return o && ((BOOL (*)(id, SEL, SEL))objc_msgSend)(o, S("respondsToSelector:"), S(sel));
}
static void osdAnimate(NSRect to, double alpha, double secs) {
	id ctx = C("NSAnimationContext");
	if (!ctx || !responds(gOsdWin, "animator")) {
		((void (*)(id, SEL, NSRect, BOOL))objc_msgSend)(gOsdWin, S("setFrame:display:"), to, 1);
		mDouble(gOsdWin, "setAlphaValue:", alpha);
		return;
	}
	m0(ctx, "beginGrouping");
	id cur = m0(ctx, "currentContext");
	mDouble(cur, "setDuration:", secs);
	id tf = C("CAMediaTimingFunction");
	if (tf && responds(cur, "setTimingFunction:"))       /* ease out in, ease in out */
		m1(cur, "setTimingFunction:", m1(tf, "functionWithName:", ns(alpha > 0.5 ? "easeOut" : "easeInEaseOut")));
	id an = m0(gOsdWin, "animator");
	((void (*)(id, SEL, NSRect, BOOL))objc_msgSend)(an, S("setFrame:display:"), to, 1);
	mDouble(an, "setAlphaValue:", alpha);
	m0(ctx, "endGrouping");
}
static NSRect gOsdRect;                            /* where the panel rests */
static void osdTimer(CFRunLoopTimerRef t, void *info) {
	double now = CFAbsoluteTimeGetCurrent();
	if (gOsdState == 1 && now >= gOsdUntil - 0.01) {   /* time is up: drift up a little and fade (0.45 s) */
		gOsdState = 2;
		NSRect up = gOsdRect;
		up.origin.y += gOsdStyle == 3 ? 6 : 0;
		osdAnimate(up, 0.0, 0.45);
		CFRunLoopTimerSetNextFireDate(t, now + 0.5);
	} else if (gOsdState == 2) {                   /* faded: off the screen, nothing left running */
		m1(gOsdWin, "orderOut:", (id)0);
		gOsdState = 0;
	} else if (gOsdState == 1) {
		CFRunLoopTimerSetNextFireDate(t, gOsdUntil);
	}
}
static void osdArm(double at) {
	if (!gOsdFade) {
		gOsdFade = CFRunLoopTimerCreate(0, at, 1.0e9, 0, 0, osdTimer, 0);   /* one-shot in practice: re-armed */
		CFRunLoopAddTimer(CFRunLoopGetMain(), gOsdFade, kCFRunLoopCommonModes);
	} else {
		CFRunLoopTimerSetNextFireDate(gOsdFade, at);
	}
}

static int gOsdPad;                                /* 2.9.17: clear space around the Tahoe capsule inside its window */
static id gOsdGlass;                               /* the NSGlassEffectView (macOS 26) when it takes a tint */
static int gOsdTint = -1;                          /* what the glass was last tinted for: dark * 1000 + percent */
static NSRect osdPlace(id screen) {
	NSRect fr = ((NSRect (*)(id, SEL))objc_msgSend_stret)(screen, S("frame"));
	if (gOsdStyle != 3)
		return R(fr.origin.x + (fr.size.width - OSD_W) / 2.0, fr.origin.y + 140.0, OSD_W, OSD_H);
	/* Tahoe: top right; the capsule 8 pt under the menu bar and 8 pt from the edge, as the system's own */
	NSRect vf = ((NSRect (*)(id, SEL))objc_msgSend_stret)(screen, S("visibleFrame"));
	return R(vf.origin.x + vf.size.width - OSD_W - 8 - gOsdPad, vf.origin.y + vf.size.height - OSD_H - 8 - gOsdPad,
		OSD_W + 2 * gOsdPad, OSD_H + 2 * gOsdPad);
}
/* icon = MON_ICON_*, level 0-16 or -1, caption or "" */
static void osdShow(int icon, int level, const char *text) {
	if (!mon_pref_get_int("ShowOSD", 0, 1, 1))
		return;
	id screen = m0(C("NSScreen"), "mainScreen");
	if (!screen)
		return;
	if (!gOsdWin) {
		gOsdStyle = darwinMajor() >= 25 ? 3 : darwinMajor() >= 20 ? 2 : darwinMajor() >= 14 ? 1 : 0;
		gOsdPad = gOsdStyle == 3 && C("NSGlassEffectView") ? 16 : 0;
	}
	{   /* Light / Dark changed: draw the art again in the other ink */
		int dk = osdIsDark();
		if (dk != gOsdDark) {
			gOsdDark = dk;
			for (int i = 0; i <= MON_ICON_KBDLIGHT; i++)
				if (gOsdImg[i]) {
					m0(gOsdImg[i], "release");
					gOsdImg[i] = 0;
				}
		}
	}
	NSRect wr = osdPlace(screen);
	if (!gOsdWin) {
		gOsdWin = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSWindow"), "alloc"),
			S("initWithContentRect:styleMask:backing:defer:"), wr, 0, 2, 0);       /* borderless, buffered */
		if (!gOsdWin)
			return;
		mBool(gOsdWin, "setReleasedWhenClosed:", 0);
		mBool(gOsdWin, "setOpaque:", 0);
		m1(gOsdWin, "setBackgroundColor:", m0(C("NSColor"), "clearColor"));
		mBool(gOsdWin, "setHasShadow:", 0);
		mBool(gOsdWin, "setIgnoresMouseEvents:", 1);
		mLong(gOsdWin, "setLevel:", 1000);             /* above everything but the screen saver */
		mLong(gOsdWin, "setCollectionBehavior:", 1 | 16 | 64);   /* all Spaces, stationary, not in window cycling */
		gOsdView = mRect(m0(C("AcerOSDView"), "alloc"), "initWithFrame:", R(0, 0, OSD_W, OSD_H));
		if (gOsdStyle == 3 && C("NSGlassEffectView")) {   /* ctl-ok: macOS 26 Liquid Glass, built by uiCtlGlass (ctl7f) */
			id box = mRect(m0(C("NSView"), "alloc"), "initWithFrame:", R(0, 0, OSD_W + 2 * gOsdPad, OSD_H + 2 * gOsdPad));
			id in = box ? uiCtlGlass(box, R(gOsdPad, gOsdPad, OSD_W, OSD_H)) : 0;   /* the glass's content view */
			id g = in ? m0(in, "superview") : 0;
			if (g && g != box && responds(g, "setCornerRadius:")) {   /* sel-ok: g is the NSGlassEffectView (26) */
				mDouble(g, "setCornerRadius:", OSD_H / 2.0);   /* sel-ok: NSGlassEffectView 26, responds-tested above */
				/* 2.7.4: the regular glass, as the system's own panels: it follows Appearance > Liquid Glass (Clear /
				   Tinted) and Accessibility > Reduce transparency by itself; 2.9.17: tinted to Light / Dark below */
				if (responds(g, "setStyle:"))
					mLong(g, "setStyle:", 0);
				if (responds(g, "setTintColor:"))
					gOsdGlass = g;
				mLong(g, "setAutoresizingMask:", 18);
				mLong(gOsdView, "setAutoresizingMask:", 18);
				m1(in, "addSubview:", gOsdView);
				gOsdFx = box;
				m1(gOsdWin, "setContentView:", gOsdFx);   /* 2.9.17: no window shadow, the glass has its own */
			} else {                               /* no glass after all: the frosted panel fills its window */
				if (box)
					m0(box, "release");
				gOsdPad = 0;
				wr = osdPlace(screen);
			}
		}
		if (!gOsdFx && gOsdStyle && C("NSVisualEffectView")) {    /* the frosted panel of 10.10 and later */
			gOsdFx = mRect(m0(C("NSVisualEffectView"), "alloc"), "initWithFrame:", R(0, 0, OSD_W, OSD_H));
			if (gOsdFx) {
				/* light (10.10 - 10.15); 11+: popover, which follows Light / Dark like the system's own */
				mLong(gOsdFx, "setMaterial:", gOsdStyle == 1 ? 1 : gOsdStyle >= 2 ? 6 : darwinMajor() >= 18 ? 13 : 2);
				mLong(gOsdFx, "setBlendingMode:", 0);  /* behind the window */
				mLong(gOsdFx, "setState:", 1);         /* always active */
				mBool(gOsdFx, "setWantsLayer:", 1);
				id layer = m0(gOsdFx, "layer");
				if (layer) {
					mDouble(layer, "setCornerRadius:", gOsdStyle == 3 ? OSD_H / 2.0 : 18.0);
					mBool(layer, "setMasksToBounds:", 1);
				}
				m1(gOsdFx, "addSubview:", gOsdView);
				m1(gOsdWin, "setContentView:", gOsdFx);
			}
		}
		if (!gOsdFx)
			m1(gOsdWin, "setContentView:", gOsdView);
	}
	if (gOsdGlass) {                               /* 2.9.17: lean the glass to the system's Light or Dark */
		int pct = mon_pref_get_int("OsdTint", 0, 100, 50);
		if (gOsdTint != gOsdDark * 1000 + pct) {
			gOsdTint = gOsdDark * 1000 + pct;
			m1(gOsdGlass, "setTintColor:", pct ? ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSColor"),   /* sel-ok: NSGlassEffectView 26, responds-tested where gOsdGlass is set */
				S("colorWithCalibratedWhite:alpha:"), gOsdDark ? 0.08 : 1.0, pct * (gOsdDark ? 0.010 : 0.009)) : (id)0);
		}
	}
	gOsdIcon = icon;
	gOsdLevel = level;
	snprintf(gOsdText, sizeof(gOsdText), "%s", text ? text : "");
	mBool(gOsdView, "setNeedsDisplay:", 1);
	gOsdRect = wr;
	if (gOsdState != 1) {                          /* coming in: from 8 pt higher and transparent, 0.22 s */
		NSRect from = wr;
		from.origin.y += gOsdStyle == 3 && !uiThA11y(UI_TH_REDUCE_MOTION) ? 8 : 0;   /* tahoe1 */
		if (gOsdState == 0) {
			((void (*)(id, SEL, NSRect, BOOL))objc_msgSend)(gOsdWin, S("setFrame:display:"), from, 0);
			mDouble(gOsdWin, "setAlphaValue:", 0.0);
		}
		m0(gOsdWin, "orderFrontRegardless");
		osdAnimate(wr, 1.0, gOsdState == 2 ? 0.12 : 0.22);
	}
	gOsdState = 1;
	gOsdAlpha = 1.0;
	gOsdUntil = CFAbsoluteTimeGetCurrent() + 1.5;    /* another key press keeps it up, no new animation */
	osdArm(gOsdUntil);
}

/* bat1: powerd says the power source or the charge changed: look now, not at the next 5 s step */
extern CFRunLoopSourceRef IOPSNotificationCreateRunLoopSource(void (*callback)(void *), void *context);
static void powerNote(void *ctx) {
	if (gScreensOff || gSysOff)
		return;                                /* the wake looks by itself */
	gNextOsd = 0;
	tickSoon();
}
static void powerWatch(void) {
	CFRunLoopSourceRef s = IOPSNotificationCreateRunLoopSource(powerNote, 0);
	if (!s)
		return;
	CFRunLoopAddSource(CFRunLoopGetMain(), s, kCFRunLoopCommonModes);
	CFRelease(s);
}
/* every 5 s (bat1), and when powerd reports a change: follow the radios, the power source and the battery */
static void osdPoll(void) {
	static int pb = MON_NA, pr = MON_NA, pa = MON_NA, pc = MON_NA, first = 1;
	static double last;
	double now = CFAbsoluteTimeGetCurrent();
	if (gOsdRebase) {                              /* UI round 3: the tick paused (display or system asleep, ShowOSD */
		if (gOsdRebase == 2)                       /* off): this reading is the new start; after a system sleep */
			gQuietUntil = now + 45.0;              /* radios and power settle for a while */
		first = 1;
		gOsdRebase = 0;
	} else if (last > 0 && now - last > 20.0)      /* the Mac slept: radios and power settle for a while (bat1: steps of 5 s) */
		gQuietUntil = now + 45.0;
	last = now;
	int b, r, a, c;
	mon_read_quick(&b, &r, &a, &c);
	if (!first && now >= gQuietUntil) {
		/* 2.4:
		    no display for brightness changes OS X makes (it shows its own); Fn + arrows: ecBright() */
		if (!na(r) && !na(pr) && ((r ^ pr) & 1))
			osdShow(MON_ICON_WIFI, -1, (r & 1) ? "WiFi On" : "WiFi Off");
		else if (!na(r) && !na(pr) && ((r ^ pr) & 2))
			osdShow(MON_ICON_RADIO, -1, (r & 2) ? "Bluetooth On" : "Bluetooth Off");
		else if (!na(a) && !na(pa) && a != pa)
			osdShow(a ? MON_ICON_PLUG : MON_ICON_BATTERY, -1, a ? "Power Adapter" : "On Battery");
		else if (a == 0 && !na(c) && !na(pc) && c <= 10 && pc > 10)
			osdShow(MON_ICON_BATTERY, (c * 16 + 50) / 100, "Battery Low");
	}
	first = 0;
	pb = b; pr = r; pa = a; pc = c;
}

/* 1.8: Web key -> the default handler of http, Mail key -> Mail */
static void launchBundle(const char *bid, const char *fallback) {
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	const char *ids[2] = {bid, fallback};
	for (int i = 0; i < 2; i++) {
		if (!ids[i] || !ids[i][0])
			continue;
		BOOL ok = ((BOOL (*)(id, SEL, id, unsigned long, id, id *))objc_msgSend)(ws,
			S("launchAppWithBundleIdentifier:options:additionalEventParamDescriptor:launchIdentifier:"), ns(ids[i]),
			0x00010000 /* NSWorkspaceLaunchAsync */, (id)0, (id *)0);
		syslog(5, "XPSSMC: launch %s %s", ids[i], ok ? "ok" : "failed");
		if (ok)
			return;
	}
	NSBeep();
}
static void openBrowser(void) {
	char bid[128] = "";
	CFStringRef http = CFStringCreateWithCString(0, "http", kCFStringEncodingUTF8);
	CFStringRef h = http ? LSCopyDefaultHandlerForURLScheme(http) : 0;
	if (h) {
		CFStringGetCString(h, bid, sizeof(bid), kCFStringEncodingUTF8);
		CFRelease(h);
	}
	if (http) CFRelease(http);
	launchBundle(bid, "com.apple.Safari");
}

/* little-man key / Lock Screen menu item. 1.7 (19 Nov): the key did nothing on the owner's installs, with no way to tell
   whether F19 arrived or the lock failed: every step is logged (system.log, "XPSSMC Monitor"), the menu has a Lock
   Screen item (same code without the key), and 10.7+ locks through login.framework's SACLockScreenImmediate (the lock
   screen itself), CGSession -suspend (login window, session kept) being the 10.6 way and the fallback. */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
static void lockScreen(const char *why) {
	void *h = dlopen("/System/Library/PrivateFrameworks/login.framework/Versions/Current/login", 1);
	int (*sac)(void) = h ? (int (*)(void))dlsym(h, "SACLockScreenImmediate") : 0;
	if (sac) {
		int r = sac();
		syslog(LOGN, "XPSSMC: lock (%s) SACLockScreenImmediate = %d", why, r);
		if (r == 0)
			return;
	}
	if (access(CGSESSION, 1) != 0) {
		syslog(LOGN, "XPSSMC: lock (%s) no CGSession on this system", why);
		NSBeep();
		return;
	}
	id args = m1(C("NSArray"), "arrayWithObject:", ns("-suspend"));
	id t = m2(C("NSTask"), "launchedTaskWithLaunchPath:arguments:", ns(CGSESSION), args);
	syslog(LOGN, "XPSSMC: lock (%s) CGSession -suspend %s", why, t ? "started" : "failed");
	if (!t)
		NSBeep();
}
static void aLock(id self, SEL _c, id sender) { lockScreen("menu"); }
/* 1210m (Acer parity): Eject SD Card, shown while a card is in (the reader's BSD disk); diskutil ejects every volume */
static id gSdEject;
static char gSdDev[64];
static void sdEjectUpdate(void) {
	MonSD sd;
	memset(&sd, 0, sizeof(sd));
	mon_sd_read(&sd);
	int on = sd.card == 1 && sd.media[0];
	if (on)
		snprintf(gSdDev, sizeof(gSdDev), "/dev/%s", sd.media);
	else
		gSdDev[0] = 0;
	if (gSdEject)
		mBool(gSdEject, "setHidden:", !on);
}
static void aEjectSd(id self, SEL _c, id sender) {
	if (!gSdDev[0])
		return;
	id objs[2] = {ns("eject"), ns(gSdDev)};
	id args = ((id (*)(id, SEL, id *, unsigned long))objc_msgSend)(C("NSArray"), S("arrayWithObjects:count:"), objs, 2UL);
	id t = m2(C("NSTask"), "launchedTaskWithLaunchPath:arguments:", ns("/usr/sbin/diskutil"), args);
	syslog(LOGN, "XPSSMC: eject SD card %s: %s", gSdDev, t ? "started" : "failed");
	if (!t)
		NSBeep();
}

/* 2.4: Fn + Right / Left. The EC has already changed the backlight by one of its ten levels and typed e04e / e06f
   (key map: F17 / 0x68); OS X knows nothing of it, so this is the one brightness change that gets our display.
   The level shown = the EC level XPSSMC last published, moved one step (the next reading corrects it). */
static void ecBright(int dir) {
	int l = na(gR.ec_blvl) ? -1 : gR.ec_blvl + dir;
	if (l < 0 && !na(gR.ec_blvl)) l = 0;
	if (l > 9) l = 9;
	if (l >= 0)
		gR.ec_blvl = l;
	int lv = l < 0 ? -1 : ((l + 1) * 16 + 5) / 10;
	if (!mon_pref_get_int("ShowOSD", 0, 1, 1) || osdNativeBright(lv))
		return;
	osdShow(MON_ICON_SUN, lv, "");
}

/* 2.4: the little-person key (e012 -> F16): Launchpad on 10.7 and later, the Applications folder on 10.6 */
static void openApps(void) {
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	BOOL ok = ((BOOL (*)(id, SEL, id, unsigned long, id, id *))objc_msgSend)(ws,
		S("launchAppWithBundleIdentifier:options:additionalEventParamDescriptor:launchIdentifier:"), ns("com.apple.launchpad.launcher"),
		0x00010000 /* NSWorkspaceLaunchAsync */, (id)0, (id *)0);
	if (!ok)
		ok = ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("openFile:"), ns("/Applications"));
	syslog(5, "XPSSMC: little-person key: %s", ok ? "Launchpad / Applications opened" : "failed");
	if (!ok)
		NSBeep();
}

static OSStatus hotKey(EventHandlerCallRef call, EventRef ev, void *info) {
	EventHotKeyID hk = {0, 0};
	if (GetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, 0, sizeof(hk), 0, &hk) != 0)
		return -9874;                              /* eventNotHandledErr */
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	if (hk.id == 1) {
		osdShow(MON_ICON_SYSTEM, -1, "XPSSMC");
		aPrefs(gTarget, 0, 0);
	} else if (hk.id == 2) {
		osdShow(MON_ICON_LOCK, -1, "Lock Screen");
		lockScreen("F19 key");
	} else if (hk.id == 3) {
		osdShow(MON_ICON_GLOBE, -1, "Web");
		openBrowser();
	} else if (hk.id == 4) {
		osdShow(MON_ICON_MAIL, -1, "Mail");
		launchBundle("com.apple.mail", 0);
	} else if (hk.id == 5 || hk.id == 6) {
		ecBright(hk.id == 5 ? 1 : -1);
	} else if (hk.id == 7) {
		openApps();
	} else if (hk.id == 8) {                       /* XPS: PrtScr (F13) */
		osdShow(MON_ICON_SYSTEM, -1, "XPSSMC");
		aPrefs(gTarget, 0, 0);
	} else if (hk.id == 9) {                       /* XPS: Project key (Win+P macro -> SSDT-PS2K -> F18) */
		osdShow(MON_ICON_DISPLAY, -1, "Displays");
		openDisplays();
	} else if (hk.id == 10) {                      /* XPS 2.7.4: Search key (Win+S / Win+Q macro -> F19) */
		openSpotlight();
	}
	syslog(LOGN, "XPSSMC: hot key %u", (unsigned)hk.id);
	m0(pool, "drain");
	return 0;
}

/* ---- XPS 2.7: PrtScr, the Wi-Fi key, Keyboard Light and Fans ---- */
static void registerXpsKeys(void) {
	static const EventTypeSpec spec = {kEventClassKeyboard, kEventHotKeyPressed};
	EventHotKeyRef ref;
	EventHotKeyID pk = {0x58505353u /* 'XPSS' */, 8};
	OSStatus h = InstallEventHandler(GetApplicationEventTarget(), hotKey, 1, &spec, 0, 0);
	OSStatus r = h == 0 ? RegisterEventHotKey(0x69 /* F13: VoodooPS2 maps PrtScr e037 to it */, 0, pk,
		GetApplicationEventTarget(), 0, &ref) : h;
	/* 2.7.4: SSDT-PS2K turns the keyboard's Win+P (project) and Win+S / Win+Q (search) macros into F18 / F19, so
	   Cmd+P, Cmd+S and Cmd+Q stay Print, Save and Quit (2.7 caught Option+P, which the project key never sent) */
	EventHotKeyID dk = {0x58505353u, 9}, sk = {0x58505353u, 10};
	OSStatus d = h == 0 ? RegisterEventHotKey(0x4F /* F18 */, 0, dk, GetApplicationEventTarget(), 0, &ref) : h;
	OSStatus f = h == 0 ? RegisterEventHotKey(0x50 /* F19 */, 0, sk, GetApplicationEventTarget(), 0, &ref) : h;
	syslog(LOGN, "XPSSMC: PrtScr (F13) opens the preference pane: %d; Project (F18) opens Displays: %d; Search (F19) "
		"opens Spotlight: %d", (int)r, (int)d, (int)f);
}

static void wifiToggle(void) {
	static void *wl;
	if (!wl)
		wl = dlopen("/System/Library/Frameworks/CoreWLAN.framework/CoreWLAN", 1);
	id cls = C("CWWiFiClient");
	id cl = cls ? m0(cls, "sharedWiFiClient") : 0;
	id ifc = cl ? m0(cl, "interface") : 0;
	if (!ifc) {
		syslog(LOGN, "XPSSMC: Wi-Fi key: no Wi-Fi interface (CoreWLAN)");
		osdShow(MON_ICON_WIFI, -1, "No Wi-Fi");
		return;
	}
	BOOL on = ((BOOL (*)(id, SEL))objc_msgSend)(ifc, S("powerOn"));
	id err = 0;
	BOOL ok = ((BOOL (*)(id, SEL, BOOL, id *))objc_msgSend)(ifc, S("setPower:error:"), !on, &err);
	if (!ok) {                                     /* the same switch, the command-line way */
		char dev[32] = "en0", cmd[96];
		id nm = m0(ifc, "interfaceName");
		const char *u = nm ? (const char *)m0(nm, "UTF8String") : 0;
		if (u && strlen(u) < sizeof(dev) && strspn(u, "abcdefghijklmnopqrstuvwxyz0123456789") == strlen(u))
			snprintf(dev, sizeof(dev), "%s", u);
		snprintf(cmd, sizeof(cmd), "/usr/sbin/networksetup -setairportpower %s %s", dev, on ? "off" : "on");
		bgRun(cmd);                                /* open1: not on the main thread */
		ok = 1;
	}
	syslog(LOGN, "XPSSMC: Wi-Fi key: Wi-Fi %s %s", on ? "off" : "on", ok ? "done" : "FAILED");
	osdShow(MON_ICON_WIFI, -1, !ok ? "Wi-Fi: no change" : on ? "Wi-Fi Off" : "Wi-Fi On");
}

static IONotificationPortRef gNotePort;
static io_object_t gNoteSvc;
static void kbdLightOsd(int level) {
	static const char *kn[3] = {"Keyboard Light Off", "Keyboard Light Dim", "Keyboard Light Bright"};
	int lv = level < 0 ? 0 : level > 2 ? 2 : level;
	osdShow(MON_ICON_KBDLIGHT, lv * 8, kn[lv]);
}
static int gDbgEfi;                              /* flav1: a Debug EFI is running (its boot-arg -liludbgall) */
static void flavInit(void) {
	static char ba[2048];
	size_t n = sizeof ba - 1;
	gDbgEfi = !sysctlbyname("kern.bootargs", ba, &n, 0, 0) && strstr(ba, "-liludbgall");
	syslog(LOGN, "XPSSMC: started, boot-arg -liludbgall %s", gDbgEfi ? "on (Debug EFI)" : "off");
}
static void smcMessage(void *refcon, io_object_t service, uint32_t type, void *arg) {
	if (gDbgEfi)
		syslog(LOGN, "XPSSMC: debug: kext message 0x%x (%#lx)", type, (unsigned long)(uintptr_t)arg);
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	if (type == 0xE3FF85A1u) {                     /* XPSSMC 1.3.0: the Wi-Fi key */
		wifiToggle();
	} else if (type == 0xE3FF85A2u) {              /* XPSSMC 1.3.2: Fn + F10 changed the keyboard light */
		mon_read(&gR);
		int lv = gR.kbd_ok == 1 && !na(gR.kbd_level) ? gR.kbd_level : (int)(uintptr_t)arg;
		kbdLightOsd(lv);
		syslog(LOGN, "XPSSMC: keyboard light key: level %d", lv);
	}
	m0(pool, "drain");
}

/* XPS 2.7.2: Project (Fn + F8) sends Win + P; VoodooPS2 (Swap command and option off) makes that Option + P. A hot key
   on Option + P opens the Displays settings (Option + P no longer types the pi sign). Media keys (play / pause, next,
   previous) get the on-screen display through a listen-only event tap (macOS asks once for Input Monitoring);
   volume and brightness already have macOS's own. */
/* ---- XPS 2.8.8: outside screens on the USB-C port (owner, 26 Nov 2026
   ). The port's Thunderbolt chip sleeps while
   the port is empty; a video cable wakes it, and its video path settles only after the graphics driver has looked at
   the connector and found nothing, so the screen stays dark until the replug. When anything new appears behind RP15
   (the chip's bridges and USB controller, the adapter's USB billboard), or the laptop wakes, the driver is asked to
   look at its outside connectors again (mon_disp.c) 1.5, 4 and 9 s later; it stops as soon as an outside screen is
   there. Detect Displays in the menu and the Project key (Fn + F8) do it at once, and 2.5 and 7.5 s later.
   Only one-shot timers and IOKit notifications: nothing keeps the laptop awake, nothing is sent while it sleeps.
   Pref TypeCRedetect = 0 turns the automatic part off; the menu item and the key always work. */
static CFRunLoopTimerRef gDispTimer;
static int gDispStep = -1, gDispBase, gDispAll;
static char gDispWhy[80];
static IONotificationPortRef gDispPort;
static void dispTimer(CFRunLoopTimerRef t, void *info) {
	static const double next[3] = {2.5, 5.0, 0};      /* 1.5 s, 4 s, 9 s after the trigger */
	char d[400];
	if (gDispStep < 0)
		return;
	int now = disp_outside();
	if (now > gDispBase) {                          /* the screen came up (by itself or from the last probe) */
		syslog(LOGN, "XPSSMC: displays (%s): outside screen up after %d re-detect(s); outside screens %d -> %d",
			gDispWhy, gDispStep, gDispBase, now);
		gDispStep = -1;
		return;
	}
	int r = disp_detect(gDispAll, d, sizeof(d));
	syslog(LOGN, "XPSSMC: displays (%s): re-detect %d of 3: %s", gDispWhy, gDispStep + 1, r < 0 ? "no graphics driver" : d);
	gDispAll = 0;                                  /* only the first round of a manual detect probes screens that are on */
	if (r < 0 || next[gDispStep] == 0) {
		if (r >= 0)
			syslog(LOGN, "XPSSMC: displays (%s): done; outside screens with a picture: %d", gDispWhy, disp_outside());
		gDispStep = -1;
		return;
	}
	CFRunLoopTimerSetNextFireDate(gDispTimer, CFAbsoluteTimeGetCurrent() + next[gDispStep++]);
}
static void dispKick(const char *why, int manual) {
	if (!manual && gFusBg)                         /* fus1: the user at the screen re-probes */
		return;
	if (!manual && !mon_pref_get_int("TypeCRedetect", 0, 1, 1))
		return;
	int was = gDispStep >= 0;
	snprintf(gDispWhy, sizeof(gDispWhy), "%s", why);
	gDispBase = disp_outside();
	gDispAll = manual;
	gDispStep = 0;
	double at = CFAbsoluteTimeGetCurrent() + (manual ? 0.05 : 1.5);
	if (!gDispTimer) {
		gDispTimer = CFRunLoopTimerCreate(0, at, 1.0e9, 0, 0, dispTimer, 0);   /* one-shot in practice: re-armed */
		CFRunLoopAddTimer(CFRunLoopGetMain(), gDispTimer, kCFRunLoopCommonModes);
	} else {
		CFRunLoopTimerSetNextFireDate(gDispTimer, at);
	}
	if (!was || manual)
		syslog(LOGN, "XPSSMC: displays (%s): outside screens now %d; re-detecting %s", why, gDispBase,
			manual ? "now, again 2.5 and 7.5 s later" : "1.5, 4 and 9 s from now");
}
static void dispNew(void *refcon, io_object_t it) {
	io_object_t s;
	char cls[128] = "";
	int hit = 0;
	while ((s = IOIteratorNext(it))) {               /* drain it every time, or the notification stops */
		if (!hit && disp_behind_typec(s)) {
			hit = 1;
			IOObjectGetClass(s, cls);
		}
		IOObjectRelease(s);
	}
	if (hit) {
		char why[100];
		snprintf(why, sizeof(why), "USB-C port: %s appeared", cls[0] ? cls : "a device");
		dispKick(why, 0);
	}
}
static void dispDrain(io_object_t it) {
	io_object_t s;
	while ((s = IOIteratorNext(it)))
		IOObjectRelease(s);
}
static void dispWatch(void) {
	static const char *what[3] = {"IOPCIDevice", "IOUSBHostDevice", "IOUSBDevice"};
	gDispPort = IONotificationPortCreate(0);
	if (!gDispPort)
		return;
	CFRunLoopAddSource(CFRunLoopGetMain(), IONotificationPortGetRunLoopSource(gDispPort), kCFRunLoopCommonModes);
	int ok = 0;
	for (int i = 0; i < 3; i++) {
		io_object_t it = 0;                        /* kept for good: it is the notification */
		if (!IOServiceAddMatchingNotification(gDispPort, "IOServiceFirstMatch", IOServiceMatching(what[i]), dispNew, 0, &it) && it) {
			dispDrain(it);                             /* what is there already; draining arms it */
			ok++;
		}
	}
	syslog(LOGN, "XPSSMC: displays: watching the USB-C port (%d listeners), automatic re-detect %s", ok,
		mon_pref_get_int("TypeCRedetect", 0, 1, 1) ? "on" : "off (pref TypeCRedetect 0)");
}
static void aDetect(id self, SEL _c, id sender) { dispKick("Detect Displays", 1); }
/* readings7f: a marker in the system log when the screen flickers, so Collect Logs can line it up with the graphics
   driver's own lines (collect-xps-logs greps "flicker mark") */
static int gFlickN;
static void aFlicker(id self, SEL _c, id sender) {
	gFlickN++;
	syslog(LOGN, "XPSSMC: flicker mark %d (seen by the user just now)", gFlickN);
	mon_notice("flicker", "Flicker Marked", "Noted in the log. Collect Logs picks it up with the graphics lines around it.");
}
static void permCheck(const char *when);
static int drvWoke(void) {                         /* drvw2: started within 10 s of a wake (kern.waketime): wait too */
	if (wokeAgo() >= 10.0)                         /* mon_ddc.inc; 0 when the clock was set back a little since the wake */
		return 0;
	gDrvDue = CFAbsoluteTimeGetCurrent() + 10.0;
	touchArmWake();                                /* drvTimer sets them */
	return 1;
}
static void drvAgain(const char *why) {             /* drv1: the pane's driver settings, set again */
	if (gFusBg || gScreensOff || gSysOff)          /* fus1: the user at the screen owns the drivers; drvw1: asleep again */
		return;
	int kl = 0, n = mon_drv_reapply(&kl);
	if (kl) syslog(LOGN, "XPSSMC: key-code logging was on in ApplePS2Keyboard: switched off");
	if (n > 0) syslog(LOGN, "XPSSMC: %d remembered driver settings set again (%s)", n, why);
}
/* fus1 (multi-user, APP-SPEC-FUS 17 Dec): with fast user switching every logged-in user runs a copy of this app. Only
   the copy in the session at the screen touches hardware; a copy whose session goes to the background lets go of Keep
   Awake (nothing in a background session may keep the laptop awake) and takes it back when its user returns. */
static void aFusResign(id self, SEL _c, id note) {
	gFusBg = 1;
	touchClose();                                  /* tch1 */
	ddcFus(1);                                     /* ddc1x */
	gDispStep = -1;                                /* fus1c: a running re-probe chain stops; the user at the screen owns it */
	if (gAwOn) {
		double u = gAwUntil > 0 ? gAwUntil : 0;
		awStop("this user's session moved to the background");   /* clears gFusAwUntil (fus1c) */
		gFusAwUntil = u;
	}
	syslog(LOGN, "XPSSMC: session in the background: hardware left to the user at the screen");
}
static double gDrvDue;                             /* drvw1: 10 s after the last wake */
static void hdmiBack(void);                        /* hdmi30 */
static void aFusBecome(id self, SEL _c, id note) {
	gFusBg = 0;
	ddcFus(0);                                     /* ddc1x */
	syslog(LOGN, "XPSSMC: session at the screen again");
	hdmiBack();                                    /* hdmi30 */
	if (gDrvDue <= 0)                              /* drvw1: in the 10 s after a wake, drvTimer does it */
		drvAgain("user switch");
	double u = gFusAwUntil, now = CFAbsoluteTimeGetCurrent();
	gFusAwUntil = -1;
	if (u == 0)
		awStart(0);
	else if (u > now + 1.0) {                      /* still to run: the same end as before, not a new full length */
		awStart((int)((u - now) / 60.0) + 1);
		if (gAwOn && gAwTimer) {
			gAwUntil = u;
			CFRunLoopTimerSetNextFireDate(gAwTimer, u);
			mon_pref_set_int("AwakeUntil", (int)u);
			awMenu();
		}
	}
}
static int fusOnConsole(void) {                    /* 1 at the screen (or unknown), 0 in the background */
	CFDictionaryRef (*cp)(void) = (CFDictionaryRef (*)(void))dlsym((void *)-2, "CGSessionCopyCurrentDictionary");
	CFDictionaryRef d = cp ? cp() : 0;
	CFStringRef k = CFStringCreateWithCString(0, "kCGSSessionOnConsoleKey", kCFStringEncodingUTF8);
	int on = 1;
	CFTypeRef v = (d && k) ? CFDictionaryGetValue(d, k) : 0;
	if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
		on = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
	if (k) CFRelease(k);
	if (d) CFRelease(d);
	return on;
}
static CFRunLoopTimerRef gDrvTimer;               /* inp1: one-shot, nothing keeps the laptop awake */
static void drvTimer(CFRunLoopTimerRef t, void *info) { gDrvDue = 0; drvAgain("wake"); wlKext(); touchWake(); }   /* tch1: touch listener back 10 s after wake */   /* wake2b: + the kext's stages */
static void aDidWake(id self, SEL _c, id note) {
	wlog("wake: did-wake notice", 0);   /* wake2b */
	permCheck("wake");                             /* perm3 */
	{   /* inp1: input drivers are left alone while the touchscreen re-enumerates after wake; drv1 waits 10 s */
		CFAbsoluteTime at = gDrvDue = CFAbsoluteTimeGetCurrent() + 10.0;
		if (!gDrvTimer) {
			gDrvTimer = CFRunLoopTimerCreate(0, at, 1.0e9, 0, 0, drvTimer, 0);   /* one-shot in practice: re-armed */
			CFRunLoopAddTimer(CFRunLoopGetMain(), gDrvTimer, kCFRunLoopCommonModes);
		} else
			CFRunLoopTimerSetNextFireDate(gDrvTimer, at);
	}
	dispKick("wake", 0);
	sleepNote(note, 0);                            /* UI round 3: the tick resumes once display and system are awake */
}

static void openDisplays(void) {
	dispKick("Project key", 1);                    /* 2.8.8: a screen plugged in a moment ago gets found first */
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	id url = m1(C("NSURL"), "URLWithString:", ns("x-apple.systempreferences:com.apple.Displays-Settings.extension"));
	BOOL ok = url && ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("openURL:"), url);
	if (!ok)
		ok = ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("openFile:"), ns("/System/Library/PreferencePanes/Displays.prefPane"));
	syslog(LOGN, "XPSSMC: Project key: Displays settings %s", ok ? "opened" : "FAILED");
}

/* 2.7.4: the Search key -> Spotlight. Spotlight has no API to open it, so the menu bar app types the user's own
   Spotlight shortcut (System Settings > Keyboard > Keyboard Shortcuts > Spotlight; Cmd+Space when none is set).
   Typing keys for another app needs XPSSMC Monitor in Privacy & Security > Accessibility: asked for once. */
typedef struct __CGEvent *CGEventRef0;
extern CGEventRef0 CGEventCreateKeyboardEvent(void *source, uint16_t key, unsigned char down);
extern void CGEventSetFlags(CGEventRef0 e, uint64_t flags);
extern void CGEventPost(uint32_t tap, CGEventRef0 e);
/* one AppleSymbolicHotKeys entry: 1 on, 0 off, -1 not set (the system default applies); key / modifiers when set */
static int symHotKey(int n, int *key, unsigned long *mods) {
	CFStringRef k = CFStringCreateWithCString(0, "AppleSymbolicHotKeys", kCFStringEncodingUTF8);
	CFStringRef a = CFStringCreateWithCString(0, "com.apple.symbolichotkeys", kCFStringEncodingUTF8);
	if (a)
		CFPreferencesAppSynchronize(a);            /* System Settings (or we) may have just changed it */
	CFTypeRef all = (k && a) ? CFPreferencesCopyAppValue(k, a) : 0;
	int on = -1;
	if (all && CFGetTypeID(all) == CFDictionaryGetTypeID()) {
		char nb[8];
		snprintf(nb, sizeof(nb), "%d", n);
		CFStringRef nk = CFStringCreateWithCString(0, nb, kCFStringEncodingUTF8);
		CFTypeRef e = nk ? CFDictionaryGetValue((CFDictionaryRef)all, nk) : 0;
		if (e && CFGetTypeID(e) == CFDictionaryGetTypeID()) {
			CFStringRef en = CFStringCreateWithCString(0, "enabled", kCFStringEncodingUTF8);
			CFTypeRef b = en ? CFDictionaryGetValue((CFDictionaryRef)e, en) : 0;
			if (b && CFGetTypeID(b) == CFBooleanGetTypeID())
				on = CFBooleanGetValue((CFBooleanRef)b) ? 1 : 0;
			else if (b && CFGetTypeID(b) == CFNumberGetTypeID()) {
				long long v = 0;
				CFNumberGetValue((CFNumberRef)b, kCFNumberSInt64Type, &v);
				on = v != 0;
			}
			CFStringRef vk = CFStringCreateWithCString(0, "value", kCFStringEncodingUTF8);
			CFStringRef pk = CFStringCreateWithCString(0, "parameters", kCFStringEncodingUTF8);
			CFTypeRef v = vk ? CFDictionaryGetValue((CFDictionaryRef)e, vk) : 0;
			CFTypeRef pa = (v && CFGetTypeID(v) == CFDictionaryGetTypeID() && pk) ? CFDictionaryGetValue((CFDictionaryRef)v, pk) : 0;
			if (pa && CFGetTypeID(pa) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)pa) >= 3 && key && mods) {
				long long kc = -1, md = -1;
				CFTypeRef x1 = CFArrayGetValueAtIndex((CFArrayRef)pa, 1), x2 = CFArrayGetValueAtIndex((CFArrayRef)pa, 2);
				if (x1 && CFGetTypeID(x1) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)x1, kCFNumberSInt64Type, &kc);
				if (x2 && CFGetTypeID(x2) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)x2, kCFNumberSInt64Type, &md);
				if (kc >= 0 && kc < 128 && md >= 0) {
					*key = (int)kc;
					*mods = (unsigned long)md;
				}
			}
			if (vk) CFRelease(vk);
			if (pk) CFRelease(pk);
			if (en) CFRelease(en);
		}
		if (nk) CFRelease(nk);
	}
	if (all) CFRelease(all);
	if (k) CFRelease(k);
	if (a) CFRelease(a);
	return on;
}
static void openSpotlight(void) {
	int key = 49;                                  /* Space */
	unsigned long mods = 0x100000;                 /* Command */
	int on = symHotKey(64, &key, &mods);           /* 64: Show Spotlight search */
	if (on == 0) {
		osdShow(MON_ICON_KEY, -1, "Spotlight shortcut is off");
		syslog(LOGN, "XPSSMC: Search key: the Spotlight shortcut is turned off in Keyboard Shortcuts");
		return;
	}
	if (!accPost()) {
		accPostAsk();                /* the system's own prompt, once */
		osdShow(MON_ICON_KEY, -1, "Allow in Accessibility");
		syslog(LOGN, "XPSSMC: Search key: XPSSMC Monitor needs Privacy & Security > Accessibility to open Spotlight");
		return;
	}
	CGEventRef0 dn = CGEventCreateKeyboardEvent(0, (uint16_t)key, 1), up = CGEventCreateKeyboardEvent(0, (uint16_t)key, 0);
	if (dn && up) {
		CGEventSetFlags(dn, mods & 0x1F0000ul);
		CGEventSetFlags(up, mods & 0x1F0000ul);
		CGEventPost(0 /* kCGHIDEventTap */, dn);
		CGEventPost(0, up);
	}
	if (dn) CFRelease(dn);
	if (up) CFRelease(up);
	syslog(LOGN, "XPSSMC: Search key: Spotlight (key %d, modifiers %#lx)", key, mods);
}

/* ---- 2.7.7:
    what the menu bar app needs from macOS, checked at every start and every 5 s,
   published for the pane (prefs Perm*), asked for at start, and one window to see and fix all of it
   (menu: Permissions & Setup..., or the pane's System tab). ---- */
extern void exit(int);
extern unsigned long fread(void *ptr, unsigned long size, unsigned long n, void *stream);
static int loginOk(void) {                         /* the LaunchAgent is there and starts this very app */
	char p[512], exe[1024], b[4096];
	agentPath(p, sizeof(p));
	FILE *f = fopen(p, "r");
	if (!f)
		return 0;
	size_t n = fread(b, 1, sizeof(b) - 1, f);
	fclose(f);
	b[n] = 0;
	if (!ownExe(exe, sizeof(exe)))
		return 1;                                  /* dmg1: not ours to change */
	return strstr(b, exe) != 0 ? 1 : 2;            /* 2: there, but for another copy of the app */
}
/* perm3 (perm7h port): the shared Permissions window; this app owns Input Monitoring and Accessibility (posting) */
#define PW_HOST PW_MENU
#define PW_DARWIN() darwinMajor()
#define PW_THIS(lower) ((lower) ? "this laptop" : "This Laptop")
#include "perm_win_xps.h"
static void setupPublish(void) {
	for (int i = 0; i < PW_N; i++)                 /* perm3: PermState_<key> for the window in the pane / installer */
		if (kPw[i].owner == PW_MENU && pw_needed(i))
			(void)pw_read(i);
	mon_pref_set_int("PermInput", accHid(1) == 0);
	mon_pref_set_int("PermPost", accPost() != 0);
	mon_pref_set_int("PermLogin", loginOk());
	mon_pref_set_int("PermApp", (int)(CFAbsoluteTimeGetCurrent() / 10));   /* "running" heartbeat for the pane */
}
static void setupAskAtStart(void) {
	if (accHid(1) != 0)
		accHidAsk(1);                     /* Input Monitoring: the pictures for media keys */
	if (!accPost())
		accPostAsk();                /* Accessibility: the Search key types the Spotlight shortcut */
	syslog(LOGN, "XPSSMC: setup at start: Input Monitoring %s, Accessibility %s, login item %s",
		accHid(1) == 0 ? "allowed" : "NOT allowed", accPost() ? "allowed" : "NOT allowed",
		loginOk() == 1 ? "ok" : loginOk() == 2 ? "for another copy" : "missing");
	setupPublish();
}
static void openPrivacy(const char *anchor) {
	char u[200];
	snprintf(u, sizeof(u), "x-apple.systempreferences:com.apple.preference.security?%s", anchor);
	id url = m1(C("NSURL"), "URLWithString:", ns(u));
	if (url)
		((BOOL (*)(id, SEL, id))objc_msgSend)(m0(C("NSWorkspace"), "sharedWorkspace"), S("openURL:"), url);
}
static void setupReset(void) {                     /* stale or refused permissions: forget them, start again, ask again */
	int r = system("/usr/bin/tccutil reset ListenEvent " APP_ID " >/dev/null 2>&1; "
		"/usr/bin/tccutil reset PostEvent " APP_ID " >/dev/null 2>&1; "
		"/usr/bin/tccutil reset Accessibility " APP_ID " >/dev/null 2>&1");
	syslog(LOGN, "XPSSMC: setup: permissions reset (%d), starting again to ask", r);
	char cmd[1400], exe[1024];
	id bp = m0(m0(C("NSBundle"), "mainBundle"), "bundlePath");
	if (bp && CFStringGetCString((CFStringRef)bp, exe, sizeof(exe), kCFStringEncodingUTF8)) {
		/* a fresh process: macOS only asks a process that has not asked before */
		snprintf(cmd, sizeof(cmd), "(sleep 1; /usr/bin/open -n '%s') >/dev/null 2>&1 &", exe);
		system(cmd);
	}
	exit(0);
}
static void setupWindow(int fromPane) {
	int in = accHid(1) == 0, post = accPost() != 0, lg = loginOk();
	if (lg != 1 && (lg == 2 || !mon_pref_get_int("LoginOff", 0, 1, 0))) {   /* ours to fix, unless turned off on purpose */
		char p[512];
		agentPath(p, sizeof(p));
		if (lg == 2)
			unlink(p);
		aLogin(0, 0, 0);
		lg = loginOk();
	}
	char info[900];
	snprintf(info, sizeof(info),
		/* UI round 2: words, not check and cross emoji (as the pane's Permissions rows) */
		"Input Monitoring: %s. It shows a picture on screen for the media and keyboard light keys.\n"
		"Accessibility: %s. It lets the Search key open Spotlight.\n"
		"Open at login: %s.\n"
		"Spotlight shortcut: %s.\n\n"
		"%s",
		in ? "allowed" : "not allowed", post ? "allowed" : "not allowed", lg == 1 ? "on" : "off",
		symHotKey(64, 0, 0) != 0 ? "on" : "off in Keyboard Shortcuts",
		in && post ? "Everything XPSSMC needs is set up." :
		"Something is missing. Click Open Privacy Settings and switch XPSSMC on in the list. If it is already on there "
		"but still shows as missing here, click Reset and Ask Again.");
	syslog(LOGN, "XPSSMC: setup window (%s): input %d, accessibility %d, login %d", fromPane ? "pane" : "menu", in, post, lg);
	id app = m0(C("NSApplication"), "sharedApplication");
	((void (*)(id, SEL, BOOL))objc_msgSend)(app, S("activateIgnoringOtherApps:"), 1);
	syslog(LOGN, "XPSSMC: setup: %s", info);       /* perm3: the Permissions window replaces the alert (no quit and reopen) */
	(void)setupReset; (void)openPrivacy; (void)app;
	setupPublish();
	pw_open((const char *)0);
}
/* perm3: the pane / installer window asks this app to ask for its own switch, or to read them now */
static void permAskNote(CFNotificationCenterRef c, void *obs, CFStringRef name, const void *object, CFDictionaryRef info) {
	char n[120] = "";
	if (!name || !CFStringGetCString(name, n, sizeof(n), kCFStringEncodingUTF8))
		return;
	const char *pre = "org.xpssmc.monitor.perm.ask.";
	for (int i = 0; i < PW_N; i++)
		if (!strncmp(n, pre, strlen(pre)) && !strcmp(n + strlen(pre), kPw[i].key) && kPw[i].owner == PW_MENU)
			pw_ask(i, 0);
	setupPublish();
}
static void permCheck(const char *when) {         /* a switch that was on and is off now: show the window */
	if (pw_missing(1)) {
		syslog(LOGN, "XPSSMC: permissions: a switch went off (%s), Permissions window shown", when);
		pw_open("A switch XPSSMC uses was turned off.");
	}
}
static void aSetup(id self, SEL _c, id sender) { setupWindow(0); }
static void setupNote(CFNotificationCenterRef c, void *obs, CFStringRef name, const void *object, CFDictionaryRef info) {
	setupWindow(1);
}

/* 2.7.5 (15:47 logs: "Search key: Spotlight (key 101, modifiers 0)"): Spotlight was on a bare F9 - the old way to
   reach it from the search key, and it took F9 away from the function row.
    Now that the search key arrives as its own key, Spotlight goes back to its default, Cmd + Space,
   once (pref SpotlightKeyRestored); a shortcut the owner sets later is left alone. */
static void restoreSpotlightKey(void) {
	static const int fk[12] = {122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 103, 111};   /* F1 - F12 */
	if (mon_pref_get_int("SpotlightKeyRestored", 0, 1, 0))
		return;
	int key = -1;
	unsigned long mods = 0;
	int on = symHotKey(64, &key, &mods), bare = 0;
	for (int i = 0; i < 12; i++)
		if (key == fk[i] && (mods & 0x1E0000ul) == 0)
			bare = 1;
	mon_pref_set_int("SpotlightKeyRestored", 1);
	if (on == 0 || !bare) {
		syslog(LOGN, "XPSSMC: Spotlight shortcut left as it is (key %d, modifiers %#lx, %s)", key, mods, on ? "on" : "off");
		return;
	}
	int r = 0;                                     /* open1: in the background */
	bgRun("/usr/bin/defaults write com.apple.symbolichotkeys AppleSymbolicHotKeys -dict-add 64 '<dict><key>enabled</key>"
		"<true/><key>value</key><dict><key>parameters</key><array><integer>32</integer><integer>49</integer><integer>1048576"
		"</integer></array><key>type</key><string>standard</string></dict></dict>' && "
		"{ /System/Library/PrivateFrameworks/SystemAdministration.framework/Resources/activateSettings -u >/dev/null 2>&1 || true; }");
	syslog(LOGN, "XPSSMC: Spotlight shortcut was the bare F-key %d - back to Cmd + Space (%d); the Search key opens it now", key, r);
}

/* 2.7.4: the screenshot shortcuts (28 / 29 Cmd+Shift+3 file / clipboard, 30 / 31 Cmd+Shift+4, 184 Cmd+Shift+5):
   off in Keyboard Shortcuts is the one thing outside the keyboard map that stops them. Published for the pane as
   pref ShotKeys: bit n set = that shortcut is off (0 = all on). */
static void checkShotKeys(void) {
	static const int ids[5] = {28, 29, 30, 31, 184};
	int off = 0;
	for (int i = 0; i < 5; i++)
		if (symHotKey(ids[i], 0, 0) == 0)
			off |= 1 << i;
	mon_pref_set_int("ShotKeys", off);
	syslog(LOGN, "XPSSMC: screenshot shortcuts: %s (mask %#x)", off ? "some are OFF in Keyboard Shortcuts" : "on", off);
}
typedef struct __CGEvent *CGEventRef;
typedef struct __CFMachPort *CFMachPortRef;
typedef CGEventRef (*CGEventTapCallBack)(void *proxy, uint32_t type, CGEventRef event, void *info);
extern CFMachPortRef CGEventTapCreate(uint32_t tap, uint32_t place, uint32_t options, uint64_t mask, CGEventTapCallBack cb, void *info);
extern void CGEventTapEnable(CFMachPortRef tap, unsigned char enable);
extern CFRunLoopSourceRef CFMachPortCreateRunLoopSource(CFAllocatorRef a, CFMachPortRef port, CFIndex order);
static CGEventRef mediaTap(void *proxy, uint32_t type, CGEventRef event, void *info) {
	if (type == 0xFFFFFFFEu || type == 0xFFFFFFFFu) {   /* disabled by timeout / user input: switch it back on */
		if (gMediaTap)
			CGEventTapEnable(gMediaTap, 1);
		return event;
	}
	if (type != 14)                                /* NX_SYSDEFINED */
		return event;
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	id ev = m1(C("NSEvent"), "eventWithCGEvent:", (id)event);
	if (ev && mGetLong(ev, "subtype") == 8) {       /* NX_SUBTYPE_AUX_CONTROL_BUTTONS */
		long d1 = mGetLong(ev, "data1");
		int code = (int)((d1 & 0xFFFF0000) >> 16), state = (int)((d1 & 0xFF00) >> 8), rep = (int)(d1 & 1);
		if (state == 0x0A && (code == 2 || code == 3))   /* ddc1x: NX_KEYTYPE_BRIGHTNESS_UP / _DOWN */
			ddcBrightKey();
		if (state == 0x0A && (code == 0 || code == 1 || code == 7))   /* tn1: volume up, down, mute */
			tnKey(code, rep);
		if (state == 0x0A && !rep) {               /* key down */
			if (code == 16) osdShow(MON_ICON_PLAY, -1, "Play / Pause");
			else if (code == 17 || code == 19) osdShow(MON_ICON_PLAY, -1, "Next");
			else if (code == 18 || code == 20) osdShow(MON_ICON_PLAY, -1, "Previous");
		}
	}
	m0(pool, "drain");
	return event;
}
static void watchMediaKeys(void) {
	if (gMediaTap || !mon_pref_get_int("MediaKeyOSD", 0, 1, 1))
		return;
	static int asked;
	if (accHid(1) != 0) {               /* kIOHIDRequestTypeListenEvent: not granted (yet) */
		if (!asked) {
			asked = 1;
			accHidAsk(1);                 /* macOS asks once; tick tries again */
		}
		return;
	}
	gMediaTap = CGEventTapCreate(1 /* session */, 0 /* head */, 1 /* listen only */, 1ULL << 14, mediaTap, 0);
	if (gMediaTap) {
		CFRunLoopSourceRef src = CFMachPortCreateRunLoopSource(0, gMediaTap, 0);
		if (src)
			CFRunLoopAddSource(CFRunLoopGetMain(), src, kCFRunLoopCommonModes);
	}
	syslog(LOGN, "XPSSMC: media key on-screen display: %s", gMediaTap ? "on" : "no event tap");
}
#include "mon_color.inc"                       /* color1: "Colour LCD" on the 4K panel, once */
#include "mon_hdmi.inc"                        /* hdmi30: 4K at 30 Hz on the HDMI port */
#include "mon_cj.inc"                            /* xps-cj1: the headphone jack helper's events (buttons, plug) */
#include "mon_touch.inc"                          /* tch1: Touch Assist (touch targets, drag fix, pointer hide) */
static void watchWifiKey(void) {                   /* called from tick until XPSSMC is there */
	if (gNoteObj)
		return;
	gNoteSvc = IOServiceGetMatchingService(0, IOServiceMatching("XPSSMC"));
	if (!gNoteSvc)
		return;
	if (!gNotePort) {
		gNotePort = IONotificationPortCreate(0);
		if (gNotePort)
			CFRunLoopAddSource(CFRunLoopGetMain(), IONotificationPortGetRunLoopSource(gNotePort), kCFRunLoopCommonModes);
	}
	int r = gNotePort ? (int)IOServiceAddInterestNotification(gNotePort, gNoteSvc, "IOGeneralInterest", smcMessage, 0, &gNoteObj) : -1;
	syslog(LOGN, "XPSSMC: Wi-Fi key listener: %d", r);
	if (r != 0) {
		gNoteObj = 0;
		IOObjectRelease(gNoteSvc);
		gNoteSvc = 0;
	}
}

static void iconHoldMenu(void) {                   /* bv: at each opening of the menu */
	int show = gTchOn && mon_pref_get_int("TouchAssist", 0, 1, 1), v = show ? mon_pref_get_int("TouchIconHold", 500, 2000, 900) : 0;
	for (int i = 0; i < 5; i++) mLong(gIconHold[i], "setState:", mGetLong(gIconHold[i], "tag") == v);
	mBool(gIconHoldParent, "setHidden:", !show);
}
static void aIconHold(id self, SEL _c, id sender) { mon_pref_set_int("TouchIconHold", (int)mGetLong(sender, "tag")); }   /* read at the next touch */
static void aXKbd(id self, SEL _c, id sender) {
	char c[32];
	snprintf(c, sizeof(c), "kbd-level %ld", mGetLong(sender, "tag"));
	int r = mon_xpssmc_command(c);
	static const char *kn[3] = {"Keyboard Light Off", "Keyboard Light Dim", "Keyboard Light Bright"};
	long t = mGetLong(sender, "tag");
	osdShow(MON_ICON_KEY, -1, r == 0 && t >= 0 && t < 3 ? kn[t] : "Keyboard Light: no change");
	refresh();
}
static void aXFan(id self, SEL _c, id sender) {
	static const char *cmd[3] = {"fan-auto", "fan-low", "fan-high"};
	long t = mGetLong(sender, "tag");
	if (t >= 0 && t < 3)
		mon_xpssmc_command(cmd[t]);
	refresh();
}

static void registerKeys(void) {
	static const EventTypeSpec spec = {kEventClassKeyboard, kEventHotKeyPressed};
	EventHotKeyRef ref;
	EventHotKeyID e = {0x41353947u /* 'A59G' */, 1}, p = {0x41353947u, 2}, w = {0x41353947u, 3}, ml = {0x41353947u, 4};
	if (InstallEventHandler(GetApplicationEventTarget(), hotKey, 1, &spec, 0, 0) != 0)
		return;
	OSStatus r18 = RegisterEventHotKey(kVK_F18, 0, e, GetApplicationEventTarget(), 0, &ref);
	OSStatus r19 = RegisterEventHotKey(kVK_F19, 0, p, GetApplicationEventTarget(), 0, &ref);
	OSStatus r20 = RegisterEventHotKey(kVK_F20, 0, w, GetApplicationEventTarget(), 0, &ref);
	OSStatus rml = RegisterEventHotKey(kVK_MAILKEY, 0, ml, GetApplicationEventTarget(), 0, &ref);
	{   /* 2.4: Fn + Right (F17), Fn + Left (0x68), little-person key (F16) */
		EventHotKeyID up = {0x41353947u, 5}, dn = {0x41353947u, 6}, ap = {0x41353947u, 7};
		OSStatus a = RegisterEventHotKey(0x40, 0, up, GetApplicationEventTarget(), 0, &ref);
		OSStatus b = RegisterEventHotKey(0x68, 0, dn, GetApplicationEventTarget(), 0, &ref);
		OSStatus c = RegisterEventHotKey(0x6A, 0, ap, GetApplicationEventTarget(), 0, &ref);
		syslog(LOGN, "XPSSMC: hot keys Fn+Right (F17) = %d, Fn+Left (0x68) = %d, little-person key (F16) = %d", (int)a, (int)b, (int)c);
	}
	syslog(LOGN, "XPSSMC: hot keys registered, F18 = %d, F19 (little-man key) = %d, F20 (Web key) = %d, "
		"0x66 (Mail key) = %d", (int)r18, (int)r19, (int)r20, (int)rml);
}

static void aMenuWillOpen(id self, SEL _c, id menu) {
	if (isMenuEvent(menu, _c))                     /* istat8: a reading's own menu (fill, then live) */
		return;
	if (_c == S("menuNeedsUpdate:")) {             /* istat8: the main menu only reacts to menuWillOpen: */
		ddcMenuRows();                             /* ddc1x: its items change only here */
		return;
	}
	gOpen = 1;
	sdEjectUpdate();                               /* 1210m */
	iconHoldMenu();                                /* bv */
	if (gScreensOff || gSysOff) {                  /* verify: the menu is open, so someone is looking; never stay paused */
		gScreensOff = gSysOff = 0;
		gDrvDue = CFAbsoluteTimeGetCurrent() + 10.0;   /* drvw2 */
		gOsdRebase = gSysSlept ? 2 : 1;
		touchArmWake();                            /* tch1c */
		gNextIcon = CFAbsoluteTimeGetCurrent();
	}
	refresh();
	ddcMenu();                                     /* ddc1x: the external screens are read */
	gNextRefresh = CFAbsoluteTimeGetCurrent() + 2.0;   /* UI round 3: every 2 s while open */
	tickSoon();
}
static void aMenuDidClose(id self, SEL _c, id menu) { if (isMenuMid(menu) >= 0) { isMenuClosed(menu); return; } gOpen = 0; }   /* istat8 */

static void registerClass(void) {
	Class o = objc_allocateClassPair((Class)C("NSView"), "AcerOSDView", 0);
	if (o) {
		class_addMethod(o, S("drawRect:"), (IMP)osdDraw, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
		objc_registerClassPair(o);
	}
	Class c = objc_allocateClassPair((Class)C("NSObject"), "AcerMonitor", 0);
	if (!c)
		return;
	static const struct { const char *sel; IMP imp; } m[] = {
		{"fan:", (IMP)aFan}, {"wifi:", (IMP)aWifi}, {"bt:", (IMP)aBt}, {"openPrefs:", (IMP)aPrefs}, {"availItems:", (IMP)aAvail}, {"toggleLogin:", (IMP)aLogin},
		{"unlockBright:", (IMP)aUnlockBright}, {"quit:", (IMP)aQuit}, {"lockScreen:", (IMP)aLock}, {"menuWillOpen:", (IMP)aMenuWillOpen}, {"menuNeedsUpdate:", (IMP)aMenuWillOpen}, {"menuDidClose:", (IMP)aMenuDidClose},
		{"showReadings:", (IMP)aShowReadings}, {"brightness:", (IMP)aBright}, {"ddcBright:", (IMP)aDdcBright}, {"ddcVol:", (IMP)aDdcVol}, {"ddcCon:", (IMP)aDdcCon}, {"ddcMute:", (IMP)aDdcMute}, {"ddcInput:", (IMP)aDdcInput},   /* ddc1x */ {"led:", (IMP)aLed}, {"pin:", (IMP)aPin},
		{"kbd:", (IMP)aKbd}, {"lights:", (IMP)aLights}, {"xkbd:", (IMP)aXKbd}, {"iconHold:", (IMP)aIconHold}, {"xfan:", (IMP)aXFan}, {"setup:", (IMP)aSetup},
		{"detectDisplays:", (IMP)aDetect}, {"didWake:", (IMP)aDidWake}, {"willSleep:", (IMP)aWillSleep}, {"fusResign:", (IMP)aFusResign}, {"fusBecome:", (IMP)aFusBecome},
		{"awake:", (IMP)aAwake}, {"awakeOpt:", (IMP)aAwakeOpt}, {"riApp:", (IMP)aRiApp}, {"riPane:", (IMP)aRiPane},
		{"riHide:", (IMP)aRiHide}, {"ejectSd:", (IMP)aEjectSd}, {"markFlicker:", (IMP)aFlicker}, {"riOptions:", (IMP)aRiOptions}, {"riNine:", (IMP)aRiNine},
	};
	for (size_t i = 0; i < sizeof(m) / sizeof(m[0]); i++)
		class_addMethod(c, S(m[i].sel), m[i].imp, "v@:@");
	objc_registerClassPair(c);
}

static void buildMenu(void) {
	gMenu = newMenu("XPSSMC");
	m1(gMenu, "setDelegate:", gTarget);

	addBrightRow(gMenu);
	gUnlockBright = addItem(gMenu, "Unlock Full Brightness", "unlockBright:", 0);   /* bri2 */
	m1(gUnlockBright, "setToolTip:", ns("Lets the slider go past macOS\xE2\x80\x99" "s brightness limit. "
		"macOS\xE2\x80\x99" "s own slider may then not match."));   /* lay1a: shorter */
	addSeparator(gMenu);
	addHeader(gMenu, "Processor", MON_ICON_CPU);         /* XPS: SMCProcessor / SMCDellSensors keys */
	addRow(gMenu, R_CPU_TEMP);
	addRow(gMenu, R_CPU_CLOCK);
	addHeader(gMenu, "Graphics", MON_ICON_GPU);
	addRow(gMenu, R_GPU_TEMP);
	addHeader(gMenu, "Cooling", MON_ICON_FAN);
	addRow(gMenu, R_FAN);
	addRow(gMenu, R_FAN_EC);
	addHeader(gMenu, "Battery", MON_ICON_BATTERY);
	addRow(gMenu, R_BAT_HEALTH);
	addRow(gMenu, R_BAT_POWER);
	addHeader(gMenu, "System", MON_ICON_SYSTEM);
	addRow(gMenu, R_SSD);                                 /* XPS: SD card reader */
	addRow(gMenu, R_TB);
	addRow(gMenu, R_WAKE);
	addSeparator(gMenu);

	gFanParent = addItem(gMenu, "Minimum Fan Speed", 0, 0);
	id fm = newMenu("Minimum Fan Speed");
	for (int l = 0; l <= 4; l++) {
		gFan[l] = addItem(fm, "-", "fan:", l);
		if (l == 0)
			addSeparator(fm);
	}
	m1(gFanParent, "setSubmenu:", fm);
	m0(fm, "release");
	static const char *ract[2] = {"wifi:", "bt:"};
	for (int d = 0; d < 2; d++) {
		gRadioParent[d] = addItem(gMenu, d ? "Bluetooth" : "WiFi", 0, 0);
		id rm = newMenu(d ? "Bluetooth" : "WiFi");
		gRadio[d][MON_RADIO_ON] = addItem(rm, "Turn On", ract[d], MON_RADIO_ON);
		gRadio[d][MON_RADIO_OFF] = addItem(rm, "Turn Off", ract[d], MON_RADIO_OFF);
		addSeparator(rm);
		gRadio[d][MON_RADIO_RESTART] = addItem(rm, d ? "Restart Bluetooth" : "Restart Wi-Fi", ract[d], MON_RADIO_RESTART);   /* lay1a */
		if (d == 0) {                              /* the orange light on the front (XPSSMC 1.5.4) */
			addSeparator(rm);
			uiCtlMenuHeader(rm, "Front Light");     /* ctl7f: a section header on 14+, a disabled item below */
			for (int m = 0; m < 3; m++) {
				gLed[m] = addItem(rm, mon_led_label(m), "led:", m);
				mLong(gLed[m], "setIndentationLevel:", 1);
			}
			/* which card GPIO drives the light: the SPROM's / b43's choice, or one picked by hand */
			gPinParent = addItem(rm, "Light Pin", 0, 0);
			mLong(gPinParent, "setIndentationLevel:", 1);
			id pm = newMenu("Light Pin");
			for (int i = 0; i < MON_LED_GPIO_ITEMS; i++) {
				gPin[i] = addItem(pm, "-", "pin:", i);
				if (i == 0 || i == 4)
					addSeparator(pm);
			}
			m1(gPinParent, "setSubmenu:", pm);
			m0(pm, "release");
		}
		m1(gRadioParent[d], "setSubmenu:", rm);
		m0(rm, "release");
	}
	/* 1.4: every light software can switch (the WiFi light's modes stay under WiFi) */
	gLightsParent = addItem(gMenu, "Lights", 0, 0);
	{
		id lm = newMenu("Lights");
		gLightsOff = addItem(lm, "All Lights Off", "lights:", 0);
		addSeparator(lm);
		gKbd[0] = addItem(lm, "Caps Lock Light", "kbd:", MON_KBD_CAPS);
		gKbd[1] = addItem(lm, "Num Lock Light", "kbd:", MON_KBD_NUM);
		addSeparator(lm);
		id hw = addItem(lm, "Power, Charge, Disk, Bluetooth: Set by the Laptop", 0, 0);
		mBool(hw, "setEnabled:", 0);
		m1(gLightsParent, "setSubmenu:", lm);
		m0(lm, "release");
	}
	addSeparator(gMenu);
	/* XPS 2.7: Keyboard Light and Fans (XPSSMC 1.3.0); no Lock Screen item (owner) */
	{
		gXKbdParent = addItem(gMenu, "Keyboard Light", 0, 0);
		id km = newMenu("Keyboard Light");
		static const char *kn[3] = {"Off", "Dim", "Bright"};
		for (int i = 0; i < 3; i++)
			gXKbd[i] = addItem(km, kn[i], "xkbd:", i);
		m1(gXKbdParent, "setSubmenu:", km);
		gXFanParent = addItem(gMenu, "Fans", 0, 0);
		id fm2 = newMenu("Fans");
		static const char *fnm[3] = {"Automatic", "Quiet", "Cool"};   /* UI round 2: the pane's words */
		for (int i = 0; i < 3; i++)
			gXFan[i] = addItem(fm2, fnm[i], "xfan:", i);
		m1(gXFanParent, "setSubmenu:", fm2);
		gIconHoldParent = addItem(gMenu, "Hold an Icon for Its Menu", 0, 0);   /* bv */
		id hm = newMenu("Hold an Icon for Its Menu");
		static const struct { const char *t; long ms; } ih[5] = {{"0.5 Seconds (No Dragging)", 500}, {"0.7 Seconds", 700},
			{"0.9 Seconds", 900}, {"1.2 Seconds", 1200}, {"1.5 Seconds", 1500}};
		for (int i = 0; i < 5; i++)
			gIconHold[i] = addItem(hm, ih[i].t, "iconHold:", ih[i].ms);
		m1(gIconHoldParent, "setSubmenu:", hm);
		mBool(gIconHoldParent, "setHidden:", 1);
		m0(hm, "release");
	}
	/* XPS 9550: fan levels, radio switches and the Acer lights are 5920G hardware; macOS and SMCDellSensors own these */
	mBool(gFanParent, "setHidden:", 1);
	mBool(gRadioParent[0], "setHidden:", 1);
	mBool(gRadioParent[1], "setHidden:", 1);
	mBool(gLightsParent, "setHidden:", 1);
	/* UI round 1: commands, the two switches, the windows, then Quit on its own; the pane item names the system's own
	   window (System Settings on macOS 13 and later, System Preferences before) */
	uiThMenuIcon(addItem(gMenu, "Detect Displays", "detectDisplays:", 0), "display");   /* tahoe1: icons only on key actions (26) */    /* 2.8.8: the USB-C screen without a replug */
	gFlickItem = addItem(gMenu, "Mark a Flicker", "markFlicker:", 0);   /* readings7f: a log marker for the display work; lay1a: Debug view */
	gSdEject = addItem(gMenu, "Eject SD Card", "ejectSd:", 0);
	uiThMenuIcon(gSdEject, "eject");                /* tahoe1 */  /* 1210m: shown while a card is in */
	mBool(gSdEject, "setHidden:", 1);
	uiThMenuIcon(addItem(gMenu, "Lock Screen", "lockScreen:", 0), "lock");   /* tahoe1 */            /* 1210m: as AspireSMC */
	awBuildMenu(gMenu);                            /* readings7f: Keep Awake */
	addSeparator(gMenu);
	gShowItem = addItem(gMenu, "Show Readings in Menu Bar", "showReadings:", 0);
	addItem(gMenu, "Menu Bar Readings\xE2\x80\xA6", "riOptions:", 0);   /* readings7f: the pane's Menu Bar sheet */
	gLogin = addItem(gMenu, "Open at Login", "toggleLogin:", 0);
	gAvailItem = addItem(gMenu, "Show Unavailable Items", "availItems:", 0);   /* avail1; lay1a: Debug view */
	mLong(gAvailItem, "setState:", mon_pref_get_int("MenuShowUnavailable", 0, 1, 0));
	addSeparator(gMenu);
	addItem(gMenu, "Permissions\xE2\x80\xA6", "setup:", 0);   /* perm3: perm7h's name */
	/* verify pass: the file's own darwinMajor() (kern.osrelease; Darwin 22 = macOS 13) */
	uiThMenuIcon(addItem(gMenu, darwinMajor() >= 22 ? "XPSSMC Settings\xE2\x80\xA6" : "XPSSMC Preferences\xE2\x80\xA6", "openPrefs:", 0), "gearshape");   /* tahoe1 */
	addSeparator(gMenu);
	if (gDbgEfi) {                                 /* flav1; lay1a: every view, plain words outside Debug (refresh) */
		gDbgEfiItem = addItem(gMenu, "Troubleshooting Mode Is On (Uses More Battery)", 0, 0);
		mBool(gDbgEfiItem, "setEnabled:", 0);
		m1(gDbgEfiItem, "setToolTip:", ns("This laptop was started with full logging. Running Install XPS EFI in its Basic "
			"view turns it off."));
	}
	addItem(gMenu, "Quit XPSSMC", "quit:", 0);
}

extern void exit(int);
int main(int argc, char **argv) {
	if (argc > 1 && argv[1] && !strcmp(argv[1], "--codec-dump"))
		exit(sub_codec_dump());                    /* 2.6: for collect-boot-logs (audio.txt) */
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	id app = m0(C("NSApplication"), "sharedApplication");
	registerClass();
	flavInit();                                    /* flav1: before the menu */
	gTarget = m0(m0(C("AcerMonitor"), "alloc"), "init");
	buildMenu();
	awakeInit();                                   /* readings7f: the lid setting back to normal; Keep Awake off */
	gItem = mFloat(m0(C("NSStatusBar"), "systemStatusBar"), "statusItemWithLength:", -1.0);   /* variable length */
	m0(gItem, "retain");
	uiThStatusItem(gItem, "XPSSMC.main");           /* tahoe1: keeps its menu bar place and its Menu Bar settings row */
	{   /* macOS 10.10+: the status item's button carries the template image (tinted and highlighted by macOS) */
		id btn = m0(gItem, "button");
		if (btn) {
			mLong(btn, "setImagePosition:", 2);       /* NSImageLeft: the glyph, then the readings */
			m1(btn, "setToolTip:", ns("Brightness, readings and settings for this laptop."));   /* lay1a */
		}
		else
			mBool(gItem, "setHighlightMode:", 1);
		applyIcon(1);                              /* 2.8.8: MenuIcon (the pane's Menu bar icon choice) */
	}
	m1(gItem, "setMenu:", gMenu);
	{   /* saved fan level */
		CFStringRef k = CFStringCreateWithCString(0, "FanFloorLevel", kCFStringEncodingUTF8);
		CFStringRef a = CFStringCreateWithCString(0, APP_ID, kCFStringEncodingUTF8);
		CFTypeRef v = (k && a) ? CFPreferencesCopyAppValue(k, a) : 0;
		int l = 0;
		if (v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &l) &&
			l >= 0 && l <= 4)
			gWantFan = l;
		if (v) CFRelease(v);
		CFStringRef sk = CFStringCreateWithCString(0, "ShowReadings", kCFStringEncodingUTF8);
		CFTypeRef sv = (sk && a) ? CFPreferencesCopyAppValue(sk, a) : 0;
		if (sv && CFGetTypeID(sv) == CFBooleanGetTypeID())
			gShowReadings = CFBooleanGetValue((CFBooleanRef)sv) ? 1 : 0;
		if (sv) CFRelease(sv);
		if (sk) CFRelease(sk);
		if (k) CFRelease(k);
		if (a) CFRelease(a);
		gWantLed = mon_pref_get_int("WlanLedMode", MON_LED_AUTO, MON_LED_OFF, -1);
		gWantPin = mon_pref_get_int("WlanLedGpio", 0, 0xFF, -1);
		gWantKbd = mon_pref_get_int("KbdLedMask", 0, MON_KBD_ALL, -1);
		if (gWantPin >= 0 && gWantPin != 0xFF && (gWantPin & ~0x83))
			gWantPin = -1;
	}
	(void)registerKeys;                            /* XPS: the Acer launch keys do not exist; BrightnessKeys does the rest */
	registerXpsKeys();                             /* XPS 2.7: PrtScr opens the pane; 2.7.4: project / search keys */
	checkShotKeys();
	restoreSpotlightKey();
	permCheck("launch");                           /* perm3: before setupAskAtStart stores the new states */
	colorAutoOnce();                               /* color1 */
	setupAskAtStart();
	{   /* perm3: perm.ask.<key> and perm.check from the Permissions window in the pane / Install XPS EFI */
		static const char *pn[3] = {"org.xpssmc.monitor.perm.ask.listen", "org.xpssmc.monitor.perm.ask.post",
			"org.xpssmc.monitor.perm.check"};
		for (int i = 0; i < 3; i++) {
			CFStringRef nm = CFStringCreateWithCString(0, pn[i], kCFStringEncodingUTF8);
			if (nm) {
				CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(), 0, permAskNote, nm, 0, 4);
				CFRelease(nm);
			}
		}
	}
	{   /* the pane's "Check and Fix..." button */
		CFStringRef nm = CFStringCreateWithCString(0, "org.xpssmc.monitor.setup", kCFStringEncodingUTF8);
		if (nm)
			CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(), 0, setupNote, nm, 0,
				4 /* CFNotificationSuspensionBehaviorDeliverImmediately */);
	}
	watchWifiKey();
	watchMediaKeys();
	dispWatch();                                   /* 2.8.8: outside screens on the USB-C port */
	cjWatch();                                     /* xps-cj1: headset buttons and plug notices from xps-combojack */
	{   /* 2.8.8: and after every wake (screens that were on before the sleep and stay dark) */
		id nc = m0(m0(C("NSWorkspace"), "sharedWorkspace"), "notificationCenter");
		static const char *wn[2] = {"NSWorkspaceDidWakeNotification", "NSWorkspaceScreensDidWakeNotification"};
		for (int i = 0; nc && i < 2; i++)
			((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(nc, S("addObserver:selector:name:object:"), gTarget,
				S("didWake:"), ns(wn[i]), (id)0);
		static const char *sn[2] = {"NSWorkspaceWillSleepNotification", "NSWorkspaceScreensDidSleepNotification"};
		for (int i = 0; nc && i < 2; i++)          /* UI round 3: the tick pauses while either sleeps */
			((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(nc, S("addObserver:selector:name:object:"), gTarget,
				S("willSleep:"), ns(sn[i]), (id)0);
	}
	{   /* fus1: fast user switching (10.3+); the state at launch first, so drvAgain("login") knows it */
		id nc = m0(m0(C("NSWorkspace"), "sharedWorkspace"), "notificationCenter");
		static const char *fn[2] = {"NSWorkspaceSessionDidResignActiveNotification", "NSWorkspaceSessionDidBecomeActiveNotification"};
		static const char *fs[2] = {"fusResign:", "fusBecome:"};
		for (int i = 0; nc && i < 2; i++)
			((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(nc, S("addObserver:selector:name:object:"), gTarget,
				S(fs[i]), ns(fn[i]), (id)0);
		gFusBg = !fusOnConsole();
		if (gFusBg) syslog(LOGN, "XPSSMC: started in a background session: hardware left to the user at the screen");
		ddcInit();                                 /* ddc1x: pref DDCOn (default on); held when gFusBg (r2 F1) */
		hdmiWatch();                               /* hdmi30: after gFusBg is known */
		ddcWatch();                                /* ddc1x: the pane's org.xpssmc.monitor.ddc */
	}
	int wk = drvWoke();                            /* rvw1: just after a wake drvTimer does both, 10 s later */
	if (wk) gTchAsleep = 1;
	touchWatch();                                  /* tch1c: after gFusBg is known (Touch Assist) */
	if (!wk) drvAgain("login");                    /* drv1 */
	{   /* 1.8: VoodooHDA sound-treatment defaults, once per login, on the 5920 / 5920G only (preference VhdaDefaults = 0
	       leaves VoodooHDA alone) */
		MonSysInfo si;
		mon_sysinfo(&si);
		if (mon_lap_family(si.lap) <= MON_FAM_ACER_SR && mon_pref_get_int("VhdaDefaults", 0, 1, 1)) {
			int r = mon_vhda_defaults();
			syslog(LOGN, "XPSSMC: VoodooHDA defaults %s (%d)", r == 0 ? "applied" : r == -1 ? "skipped, VoodooHDA not loaded" : "failed", r);
		}
	}
	refresh();
	{   /* UI round 3: first tick after 1 s as before; each job then keeps its own time (see tick) */
		double now = CFAbsoluteTimeGetCurrent();
		gNextRefresh = now + 5.0;
		gNextWatch = now + 10.0;
		gNextIdle = now + 60.0;
		gTick = CFRunLoopTimerCreate(0, now + 1.0, 0.5, 0, 0, tick, 0);
	}
	CFRunLoopAddTimer(CFRunLoopGetMain(), gTick, kCFRunLoopCommonModes);
	powerWatch();                                  /* bat1 */
	m0(pool, "drain");
	m0(app, "run");
	return 0;
}
