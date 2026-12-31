/*
 * XPSSMC.prefPane - System Preferences pane for the Dell XPS 15 9550 (Mac OS X 10.6 and later, x86_64).
 * 2.0 (20 Nov): owner
 *.
 *   - Sound tab (mon_audio.c): output and input device, port / source, volume, balance, mute, sample rate, play-through
 *     through CoreAudio (same for AppleHDA and VoodooHDA), and VoodooHDA's own mixer (every enabled OSS control of the
 *     chosen channel, noise reduction, stereo base, SSE, stereo enhance) through its user client when it is loaded.
 *   - View pop-up in the header: "Full view" (the tabs) / "Simple view" (one page as in 1.7: two columns of plain rows
 *     and the controls, no bars, graphs or tabs). Remembered (PaneSimple). Each view has its own set of controls
 *     (PaneUI); only the visible one is refreshed.
 * 2.1 (19 Nov, later): owner
 *
 *. Three views: Full (tabs, plain-language rows only), Simple, Debug (the tabs with everything:
 *   multiplier, voltages, EC bytes, light pin, boot arguments, EFI config, wake internals). Pref PaneView (0 / 1 / 2).
 *   Value fields end in an ellipsis instead of spilling over, with the whole text as their tool tip.
 * 2.2 (19 Nov, later still): Simple view follows the same split: plain rows only (no EC level, SSD link state, light
 *   pin, wake internals), plus a Sound section (volume, mute).
 * 2.3 (19 Nov, from the owner's screenshots of 2.2 on 10.9.5): graphs were blank in whichever view was built first
 *   (one view pointer per graph; now one per view, history shared); tool tips never appeared (every value's tip was
 *   set again every 2 s; now only when the text changes) and each row explains itself in its tip; the header no
 *   longer leaves a blank line where the EFI line is hidden; the VoodooHDA cards disappear when VoodooHDA is not
 *   loaded; Lid comes from the lid switch itself (XPSSMC lid-open), Last wake says something without the sleep
 *   trace; clipped help text in Lights; key list matches the new key map (brightness keys, Mission Control key).
 * 1.9 (19 Nov): renamed XPSSMC (bundle XPSSMC.prefPane; identifier, class and settings domain unchanged);
 *   sections drawn as cards, rows 21 high (owner).
 * 1.8 (19 Nov): owner
 *
 *
 *   The pane is 668 wide (the System Preferences window's own width) with a 96-point laptop icon and a live status
 *   line in the header, and five tabs of the same two-column sections (bold header with a line-art icon, hairline,
 *   grey label / right-aligned value):
 *     Overview         Processor (a load bar per core with clock and temperature, load history, turbo, multiplier,
 *                      voltage, throttling), Memory (bar, wired / active / inactive / free, swap), Graphics (load and
 *                      video memory bars, load history, temperature, clocks), Temperatures (every sensor + history)
 *     Power & Cooling  Cooling (fan bar, EC level, minimum speed), Battery (charge bar, state, health, capacity,
 *                      power, pack), Display (brightness), Power (source, lid, wakes, SSD link power)
 *     Network          one section per en* interface (link, address, live rates, totals), Wireless (radio switches),
 *                      what XPSSMC did to Bluetooth on the last wake
 *     Lights & Keys    the lights software can switch (WiFi, Caps Lock, Num Lock) and the state of the ones the EC
 *                      firmware drives (power, charge; decoded from the EC RAM with the firmware's own table), the
 *                      launch keys and what they do, on-screen display on / off (menu bar app)
 *     System           hardware and software details, uptime, load, startup disk bar, EC facts, and the buttons
 *                      (System Report, Software Update, Install EFI, USB Installer, Collect Logs)
 *   Bars are NSLevelIndicators (the system's own capacity bars); the history graphs are a small NSView subclass.
 *   System statistics come from mon_stats.c (Mach host calls, getifaddrs, the accelerator's PerformanceStatistics),
 *   so those parts also work on the other laptops, where XPSSMC does not load.
 * 1.7 (15 Nov 03:30): every laptop of LAPTOPS/models.txt by name and icon.
 *
 * Everything else goes through XPSSMC.kext (EFI), VoodooPS2Keyboard, AppleSmartBattery and the panel's
 * AppleBacklightDisplay (ACPIBacklight.kext); refreshes every 2 s while shown.
 *
 * Written in plain C against the Objective-C runtime API (objc_allocateClassPair at load time) so it builds without
 * an Apple SDK: no Objective-C metadata in the image, which also keeps it loadable in 10.6's garbage-collected 64-bit
 * System Preferences (images without ObjC metadata are not GC-checked). Every object kept in a static is CFRetain'ed
 * (a root under GC, +1 without), strings are CFRelease'd right after use (nothing autoreleased: GC-safe).
 * tip1b (23 Dec, UI overhaul thread; owner in the tooltips): a short,
 *   plain, true tooltip on every control and reading of this file; technical wording only in Debug view.
 */
#include "mon_sys.h"
#include "mon_model.h"
#include "mon_io.h"
#include "mon_draw.h"
#include "mon_stats.h"
#include "mon_audio.h"
#include "mon_disp.h"
#include "../kext/xps_bios.h"

/* ---- Objective-C runtime (libobjc.A.dylib) ---- */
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

static SEL S(const char *n) { return sel_registerName(n); }
static id C(const char *n) { return objc_getClass(n); }
static id m0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, S(s)); }
static id m1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static id m2(id o, const char *s, id a, id b) { return ((id (*)(id, SEL, id, id))objc_msgSend)(o, S(s), a, b); }
static id mRect(id o, const char *s, NSRect r) { return ((id (*)(id, SEL, NSRect))objc_msgSend)(o, S(s), r); }
static void mBool(id o, const char *s, BOOL b) { ((void (*)(id, SEL, BOOL))objc_msgSend)(o, S(s), b); }
static void mLong(id o, const char *s, long v) { ((void (*)(id, SEL, long))objc_msgSend)(o, S(s), v); }
static long mGetLong(id o, const char *s) { return ((long (*)(id, SEL))objc_msgSend)(o, S(s)); }
static id mIdx(id o, const char *s, long v) { return ((id (*)(id, SEL, long))objc_msgSend)(o, S(s), v); }
static void mSel(id o, const char *s, SEL v) { ((void (*)(id, SEL, SEL))objc_msgSend)(o, S(s), v); }
static double mGetDouble(id o, const char *s) { return ((double (*)(id, SEL))objc_msgSend)(o, S(s)); }
static void mDouble(id o, const char *s, double v) { ((void (*)(id, SEL, double))objc_msgSend)(o, S(s), v); }
static id mFloat(id o, const char *s, CGFloat v) { return ((id (*)(id, SEL, CGFloat))objc_msgSend)(o, S(s), v); }
/* 2.8.1 (owner): every grey here is one of AppKit's own label colours, so text
   follows Light / Dark (and the accessibility contrast settings) by itself - up to 0.35 the label colour, up to 0.6 the
   secondary one, lighter the tertiary one. The light look stays within a few percent of the old fixed greys. */
static int responds(id o, const char *sel) {
	return o && ((BOOL (*)(id, SEL, SEL))objc_msgSend)(o, S("respondsToSelector:"), S(sel));
}
static id sysColor(const char *name, const char *fallback) {
	id c = C("NSColor");
	return m0(c, responds(c, name) ? name : fallback);
}
static id grey(CGFloat w) {
	return sysColor(w <= 0.35 ? "labelColor" : w < 0.60 ? "secondaryLabelColor" : "tertiaryLabelColor", "controlTextColor");
}
static int isDark(id view) {                       /* the view's own appearance: System Settings may differ from the app's */
	id ap = responds(view, "effectiveAppearance") ? m0(view, "effectiveAppearance") : 0;
	id nm = ap ? m0(ap, "name") : 0;
	const char *u = nm ? ((const char *(*)(id, SEL))objc_msgSend)(nm, S("UTF8String")) : 0;
	return u && strstr(u, "Dark") != 0;
}
static NSRect R(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { NSRect r = {{x, y}, {w, h}}; return r; }
#include "ui_native.h"                           /* UI round 1: the project's native-UI helpers */
#include "ui_anim.h"                             /* read30: rows glide (shared ui-anim-7k) */
#include "ui_switch.h"                           /* UI round 2: uiToggle - a native switch for an on / off setting */
#include "ui_controls.h"                         /* tahoe1: uiCtlNeutral, uiCtlGlass */
#include "ui_tahoe.h"                            /* tahoe1: 26 card radius, no hairline (Increase Contrast keeps it) */

#define DASH "\xE2\x80\x94"
#define MID  " \xC2\xB7 "
#define DEG  "\xC2\xB0"

/* layout (points). The main view and every tab's content view are flipped: y runs down from the top. */
#define PANE_W 668
#define PANE_H 612
#define HEAD_H 116                              /* icon 96, name, hardware / OS / EFI / status lines */
#define TAB_X  12
#define TAB_W  (PANE_W - 2 * TAB_X)
#define TAB_H  (PANE_H - HEAD_H - 38)
#define CONT_W 620                              /* what the columns need inside a tab */
#define CONT_H (TAB_H - 48)
#define COL_W  270                              /* xsym2 (owner 17 Dec, spacing): System Settings-style 12-14 pt inset inside each card; card edges as before */
#define COL_L  20
#define COL_R  (COL_L + COL_W + 40)
#define ROW    21
#define CARD_PAD 14
#define LAB_W  122
#define EFI_INSTALLER "/Library/Application Support/XPSSMC/EFI-Installer/install-efi.command"
#define USB_MAKER "/Library/Application Support/XPSSMC/EFI-Installer/make-installer-usb.command"
#define USB_APP "/Library/Application Support/XPSSMC/EFI-Installer/USB Installer Maker.app"

/* value fields */
enum { V_CORE0, V_CORE1, V_TURBO, V_MULT, V_VOLT, V_THROT, V_PLIMIT, V_CPUT, V_MEMUSED, V_MEM1, V_MEM2, V_SWAP,
	V_GPULOAD, V_VRAM, V_GPUT, V_GPUCLK, V_T_CORES, V_T_PROX, V_T_GPU, V_T_MISC,
	V_FAN, V_FANEC, V_FANWIN, V_BATCHG, V_BATSTATE, V_BATHEALTH, V_BATCAP, V_BATPOW, V_BATTEMP, V_BATPACK,
	V_BATADP, V_BATCELLS, V_BATSER,
	V_D_FANS, V_D_KBD, V_D_CHG, V_D_KEYS, V_D_SMC, V_D_SD, V_D_TB, V_D_CMD,
	V_PSRC, V_LID, V_WAKE, V_WAKES, V_SSD, V_BLVL, V_CPUEPP, V_HIBER, V_HIBTEST,
	V_L_POWER, V_L_CHARGE, V_L_DISK, V_L_BT,
	V_S_MODEL, V_S_CPU, V_S_SIG, V_S_MICRO, V_S_BUS, V_S_MEM, V_S_GPU, V_S_OS, V_S_KERNEL, V_S_BOOTARGS, V_S_OC, V_S_CFG, V_S_SMC,
	V_S_UP, V_S_LOAD, V_S_DISK, V_S_ECT, V_S_ECFLAGS, V_S_ECMISC, V_S_GATES, V_COUNT };
enum { B_CORE0, B_CORE1, B_MEM, B_GPU, B_VRAM, B_FAN, B_BAT, B_DISK, B_COUNT };
enum { G_CPU, G_GPU, G_TEMP, G_TB, G_SD, G_COUNT };   /* UI round 1: + the USB-C port and the card reader */
/* UI round 2: where each graph turns orange (warning) and red (critical), as its level bar; 0 = none */
static const int kGraphWarn[G_COUNT] = {70, 70, 85, 0, 0}, kGraphCrit[G_COUNT] = {90, 90, 95, 0, 0};
#define G_SAMPLES 73                            /* 4 points each across a column: about two and a half minutes */
#define NET_SLOTS 2
enum { N_STATUS, N_IP, N_MAC, N_RX, N_TX, N_TOTAL, N_ROWS };

#define VH_ROWS 11                              /* VoodooHDA mixer sliders shown (6 left, 5 right) */
/* every control / value field a view has; one set per view (0 full, 1 simple), gU = the visible one */
typedef struct {
	id value[V_COUNT], bar[B_COUNT], popup, radioState[2], toggle[2], restart[2], bright, ledPopup, pinPopup, ledStatus,
		kbdPopup[2], allLights, btWake, netTitle[NET_SLOTS], netV[NET_SLOTS][N_ROWS], netBox[NET_SLOTS], netPic[NET_SLOTS], osd, iconPop;   /* 2.8.8: menu bar icon */
	id aDev[2], aSrc[2], aVol[2], aVolTxt[2], aBal, aMute[2], aRate[2], aThru, aDriver,   /* UI round 2: no subwoofer */
		vhChan, vhName[VH_ROWS], vhSl[VH_ROWS], vhTxt[VH_ROWS], vhNoise, vhNoiseTxt, vhBase, vhBaseTxt, vhVec, vhSt, vhNote,
		vhFixed[5], vhBox;
	int netPicK[NET_SLOTS];                        /* review F1: 1 Wi-Fi symbol shown, 0 Ethernet */
	id sdV[10], sdBtn[2], sdAuto, sdDot, sdWord, sdCmd;   /* 2.8.5: state dot + word, Tools' last command */
	id tbV[10], tbBtn[5], tbLast, tbDot, tbWord, tbAuto;   /* 2.8.8: Detect Displays + automatic */
	id coolDot, coolWord, batDot, batWord, dispDot, dispWord, pwrDot, pwrWord;   /* 2.8.5: Power & Cooling dots */
	id permV[4];                                   /* 2.7.7: System tab, Permissions & Setup */
	id portsPage[2], portsSeg;                     /* UI round 1: USB-C & SD Card tab, its two pages and their switch */
	id fanPop, fanTxt, chgPop, limPop[2], kbdLvl, kbdTmo[2], keyTxt, biosPop[XPS_BIOS_COUNT], biosNote, tpV[2];
} PaneUI;
static PaneUI gUIs[3], *gU = &gUIs[0];         /* 0 full, 1 simple, 2 debug */
#define DBG (gU == &gUIs[2])               /* lay1 (owner 23 Dec): what is for fault finding is built only when this is true */
#define SIMPLE (gU == &gUIs[1])                   /* UI round 2 */
#define gValue gU->value
#define gBar gU->bar
#define gPopup gU->popup
#define gRadioState gU->radioState
#define gToggle gU->toggle
#define gRestart gU->restart
#define gBright gU->bright
#define gLedPopup gU->ledPopup
#define gPinPopup gU->pinPopup
#define gLedStatus gU->ledStatus
#define gKbdPopup gU->kbdPopup
#define gAllLights gU->allLights
#define gBtWake gU->btWake
#define gNetTitle gU->netTitle
#define gNetV gU->netV
#define gNetBox gU->netBox
#define gNetPic gU->netPic                       /* review F1 */
#define gNetPicK gU->netPicK
#define gOsd gU->osd
static id gNote, gTimer, gSelf, gHwLine, gOsLine, gEfiLine, gStatLine, gNameLine, gMain, gCont[3], gModePopup;
static int gMode;
static id gGV[3][G_COUNT];                       /* a graph view per view; the samples (gG) are shared */
static uint32_t gValHash[3][V_COUNT];            /* text each value field shows now: set (and its tool tip) only on change */
static id gNameL[3][V_COUNT];                    /* the row's name label, for its tool tip */
static CGFloat gHdrX;
static AudState gA;
static VhState gVh;
static int gVhCh, gVhMap[VH_ROWS];
static double gAudHold;                          /* a sound slider is the user's until then */
static char gSig[7][420];                        /* what each sound pop-up lists now (rebuilt only when it changes) */
static struct { id view; CGFloat w, h; int n; signed char v[2][G_SAMPLES]; int style[2]; CGFloat rgb[2][3]; } gG[G_COUNT];
static MonReadings gR;
static MonSysInfo gSys;
static MonStats gX;
static int wfMbit(const MonNet *nw);             /* wfr1: xps_more.inc */
static int gBrightSent = -1;
static double gBrightHold;                       /* the slider is the user's until then (dragging, ACPIBacklight's fade) */

/* one-shot CFString for a setter (no autorelease: GC-safe) */
static void setStr(id o, const char *sel, const char *utf8) {
	CFStringRef s = CFStringCreateWithCString(0, utf8, kCFStringEncodingUTF8);
	if (!s)
		return;
	if (strcmp(sel, "setToolTip:") || !(signed char)(long)m1(m0(o, "toolTip"), "isEqual:", (id)s))   /* rev1: setting the same tip every 2 s kept it from showing */
		m1(o, sel, (id)s);
	CFRelease(s);
}
static id ns(const char *utf8) {                 /* readings7f: a CFString kept for good (built once: sheet labels) */
	return (id)CFStringCreateWithCString(0, utf8, kCFStringEncodingUTF8);
}

static id keep(id o) { CFRetain(o); return o; }      /* static reference: GC root / +1 */
static int na(int v) { return v == MON_NA; }

/* a view whose y axis runs down (class XPSSMCFlip, registered with the pane class) */
static id flipView(NSRect r) { return mRect(m0(C("XPSSMCFlip"), "alloc"), "initWithFrame:", r); }

static id label(id view, NSRect r, const char *text, CGFloat size, int bold, id color, long align) {
	id f = mRect(m0(C("NSTextField"), "alloc"), "initWithFrame:", r);
	mBool(f, "setBezeled:", 0);
	mBool(f, "setDrawsBackground:", 0);
	mBool(f, "setEditable:", 0);
	mBool(f, "setSelectable:", 0);
	m1(f, "setFont:", mFloat(C("NSFont"), bold ? "boldSystemFontOfSize:" : "systemFontOfSize:", size));
	m1(f, "setTextColor:", color);
	mLong(f, "setAlignment:", align);              /* 0 left, 1 right */
	mLong(m0(f, "cell"), "setLineBreakMode:", 4);  /* NSLineBreakByTruncatingTail: never spills into the next column */
	mLong(m0(f, "cell"), "setLineBreakMode:", 4);  /* NSLineBreakByTruncatingTail */
	setStr(f, "setStringValue:", text);
	m1(view, "addSubview:", f);
	m0(f, "release");                              /* the view holds it (no-op under GC) */
	return f;
}

/* small grey text that may wrap over several lines */
static id wrapped(id view, NSRect r, const char *text) {
	id f = label(view, r, text, 10.0, 0, grey(0.45), 0);
	mLong(m0(f, "cell"), "setLineBreakMode:", 0);  /* NSLineBreakByWordWrapping */
	mBool(m0(f, "cell"), "setWraps:", 1);
	return f;
}

static id button(id view, NSRect r, const char *title, const char *action, long tag) {
	r.origin.x += 4; r.size.width -= 8;            /* XPS: macOS 11+ draws the bezel to the frame's edge */
	r.origin.y += 1; r.size.height -= 2;
	id b = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", r);
	mLong(b, "setBezelStyle:", 1);                 /* NSRoundedBezelStyle */
	mLong(m0(b, "cell"), "setControlSize:", 1);    /* NSSmallControlSize */
	m1(b, "setFont:", mFloat(C("NSFont"), "systemFontOfSize:", 11.0));
	setStr(b, "setTitle:", title);
	m1(b, "setTarget:", gSelf);
	mSel(b, "setAction:", S(action));
	mLong(b, "setTag:", tag);
	m1(view, "addSubview:", b);
	m0(b, "release");
	return b;
}
/* ddc1c (owner 17 Dec, Tahoe thread's acer-esc1): Done
   owns Return, so an invisible zero-size twin with the same target and action carries Escape (10.4+; it refuses first
   responder, so Tab never lands on it) */
static void escTwin(id view, id b) {
	if (!view || !b)
		return;
	id t = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(0, 0, 0, 0));
	mBool(t, "setTransparent:", 1);
	mBool(t, "setRefusesFirstResponder:", 1);
	m1(t, "setTarget:", gSelf);                    /* every pane button targets the pane */
	((void (*)(id, SEL, SEL))objc_msgSend)(t, S("setAction:"), ((SEL (*)(id, SEL))objc_msgSend)(b, S("action")));
	mLong(t, "setTag:", mGetLong(b, "tag"));
	setStr(t, "setKeyEquivalent:", "\x1b");
	m1(view, "addSubview:", t);
	m0(t, "release");
}

/* 2.8.1: the drawn line-art icons (mon_draw.c) as template images tinted with the secondary label colour, so they
   are dark grey in Light and light grey in Dark */
static id gSecPic;                                /* review F1: the last pictureTint view (a section's icon) */
static void pictureTint(id view, NSRect r, id img) {
	if (img)
		mBool(img, "setTemplate:", 1);
	id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", r);
	m1(iv, "setImage:", img);
	if (img)
		m0(img, "release");
	mLong(iv, "setImageScaling:", 0);
	if (responds(iv, "setContentTintColor:"))
		m1(iv, "setContentTintColor:", grey(0.42));
	m1(view, "addSubview:", iv);
	gSecPic = iv;
	m0(iv, "release");
}

/* image view of img (+1, released here: the view keeps it) */
static void picture(id view, NSRect r, id img, long scaling) {
	id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", r);
	m1(iv, "setImage:", img);
	if (img)
		m0(img, "release");
	mLong(iv, "setImageScaling:", scaling);          /* 0 proportionally down, 3 proportionally up or down */
	m1(view, "addSubview:", iv);
	m0(iv, "release");
}

/* small pop-up (11 pt) at r, kept */
static id popup(id view, NSRect r, const char **items, int n, const char *action, long tag) {
	id p = keep(((id (*)(id, SEL, NSRect, BOOL))objc_msgSend)(m0(C("NSPopUpButton"), "alloc"), S("initWithFrame:pullsDown:"), r, 0));
	mLong(m0(p, "cell"), "setControlSize:", 1);
	m1(p, "setFont:", mFloat(C("NSFont"), "systemFontOfSize:", 11.0));
	for (int i = 0; i < n; i++)
		setStr(p, "addItemWithTitle:", items[i]);
	mLong(p, "setTag:", tag);
	if (action) {                                  /* click gate: a display-only pop-up (Keep Awake For) has none; S(0) crashed the sheet */
		m1(p, "setTarget:", gSelf);
		mSel(p, "setAction:", S(action));
	}
	m1(view, "addSubview:", p);
	m0(p, "release");
	return p;
}

/* label + pop-up row; returns the pop-up (kept) */
static id popupRow(id view, CGFloat x, CGFloat y, const char *name, const char **items, int n, const char *action, long tag) {
	label(view, R(x - 2, y + 4, 104, 17), name, 12.0, 0, grey(0.42), 0);
	return popup(view, R(x + 104, y, COL_W - 102, 24), items, n, action, tag);
}

/* section header (14-point icon from mon_draw.c + bold title) + hairline; returns the y of the first row */
/* 1.9 (19 Nov, owner): every section is a title line
   above a rounded, lightly filled card that holds its rows; taller rows (21), wider gutters. A card is closed by the
   next section in the same column (callers pass the previous end + 10) or by endCard() at the end of a column. */
static int gCmdPage;                            /* shots1: 1 = SD card tools sent the last command, 2 = Thunderbolt tools */
static id gCardView;
static CGFloat gCardX, gCardTop, gHdrY;
static int gCardOpen;
static id greyA(CGFloat w, CGFloat a) { return ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(C("NSColor"), S("colorWithCalibratedWhite:alpha:"), w, a); }
/* 2.8.1: a card is white at 50 % with a dark hairline in Light; in Dark a faint light fill and a light hairline (as
   System Settings' own grouped boxes). Every card is kept, and XPSSMCFlip's viewDidChangeEffectiveAppearance colours
   them again when the appearance changes while the pane is open. */
static id gCards[512];
static int gCardN;
static void cardColours(id b) {
	int d = isDark(b);
	m1(b, "setBorderColor:", d ? greyA(1.0, 0.10) : greyA(0.0, 0.13));
	m1(b, "setFillColor:", d ? greyA(1.0, 0.055) : greyA(1.0, 0.50));
	uiThCard(b);                                   /* tahoe1: 12 pt, borderless on 26; 6 pt before 11 */
}
static void flipAppearance(id self, SEL _cmd) {
	for (int i = 0; i < gCardN; i++)
		cardColours(gCards[i]);
}
static CGFloat gCardWide;                         /* readings7f: endCard's width for the next card (0 = a column) */
static void endCard(id view, CGFloat y) {
	if (!gCardOpen)
		return;
	gCardOpen = 0;
	id b = mRect(m0(C("NSBox"), "alloc"), "initWithFrame:", R(gCardX - CARD_PAD, gCardTop, (gCardWide > 0 ? gCardWide : COL_W) + 2 * CARD_PAD, y - gCardTop + 5));
	mLong(b, "setBoxType:", 4);                    /* NSBoxCustom */
	mLong(b, "setTitlePosition:", 0);              /* NSNoTitle */
	mLong(b, "setBorderType:", 1);                 /* NSLineBorder */
	mFloat(b, "setCornerRadius:", 6.0);
	mFloat(b, "setBorderWidth:", 1.0);
	((void (*)(id, SEL, id, long, id))objc_msgSend)(gCardView, S("addSubview:positioned:relativeTo:"), b, -1L, (id)0);   /* below the rows */
	cardColours(b);                                /* 2.8.1: after addSubview: its appearance is the pane's */
	if (gCardN < 512)
		gCards[gCardN++] = keep(b);
	m0(b, "release");
	(void)view;
}
/* xsym1 (owner 17 Dec, Tahoe shots
   ): on 11+ (live and shown release both Darwin 20+) each section heading gets its own SF Symbol, tinted
   like System Settings' section icons, with a 13 pt bold title (port of the Acer pane's acer-sym1). A name the running
   OS lacks returns nil and falls to the second name, then to the drawn icon; 10.4-10.15 keep the drawn icons. */
static int uiDarwin(void);
static int liveDarwinX(void);
static const struct { const char *t, *a, *b; } kXSymTitle[] = {
	{"Battery", "battery.100", 0}, {"Processor", "cpu", 0}, {"Memory", "memorychip", 0}, {"Graphics", "cube", 0},
	{"Temperatures", "thermometer", 0}, {"Cooling", "fan", "wind"}, {"Activity", "waveform.path.ecg", 0},
	{"Readings", "gauge", "speedometer"}, {"How readings are drawn", "chart.xyaxis.line", "chart.bar"},
	{"Shapes", "square.on.circle", "circle.square"}, {"Menu bar icon", "menubar.rectangle", 0},
	{"In the menu bar", "menubar.rectangle", 0}, {"On-screen display", "rectangle.inset.filled", "rectangle"},
	{"Keep Awake", "cup.and.saucer", "sun.max"}, {"Monitors & TVs", "tv.and.mediabox", "tv"}, {"Touch Assist", "hand.tap", "hand.point.up"}, {"While it is on", "moon.zzz", "power"},
	{"Output", "speaker.wave.2", 0}, {"Input", "mic", 0}, {"Sound", "speaker.wave.2", 0},
	{"Headphone Jack", "headphones", 0}, {"Headset Buttons", "playpause", 0},
	{"VoodooHDA mixer", "slider.vertical.3", "slider.horizontal.3"}, {"VoodooHDA sound processing", "waveform", 0},
	{"Mixer", "slider.vertical.3", "slider.horizontal.3"}, {"Sound processing", "waveform", 0},   /* lay3: the same cards outside Debug */
	{"Keyboard", "keyboard", 0}, {"Keyboard driver", "puzzlepiece.extension", "puzzlepiece"},
	{"Modifier keys", "command", 0}, {"Launch keys", "square.grid.2x2", 0},
	{"Trackpad", "rectangle.and.hand.point.up.left", "hand.point.up.left"}, {"Point & Click", "cursorarrow.click", "cursorarrow"},
	{"Scroll & Zoom", "arrow.up.and.down.and.arrow.left.and.right", "arrow.up.arrow.down"},
	{"More Gestures", "hand.draw", 0}, {"Touchscreen", "hand.tap", 0}, {"Scrolling & Gestures", "arrow.up.and.down", "arrow.up.arrow.down"}, {"Windows & Icons", "macwindow", "rectangle"},   /* tch9 */ {"I2C facts", "list.bullet.rectangle", "list.bullet"},
	{"Driver", "puzzlepiece.extension", "puzzlepiece"}, {"Drivers (debug)", "puzzlepiece.extension", "puzzlepiece"},
	{"Tools", "wrench.and.screwdriver", 0}, {"Camera", "web.camera", "camera"}, {"Preview", "eye", 0},
	{"Display", "display", 0}, {"Displays", "display.2", "display"}, {"Display Settings", "sun.max", 0},
	{"More Displays", "display.2", "display"}, {"Screens", "rectangle.on.rectangle", "display"},
	{"USB Devices", "cable.connector", "powerplug"}, {"SD card", "sdcard", 0}, {"SD card reader", "sdcard", 0},
	{"Thunderbolt", "bolt", 0}, {"Cards", "rectangle.stack", 0}, {"Startup Disk", "internaldrive", 0},
	{"Wireless", "antenna.radiowaves.left.and.right", 0}, {"Bluetooth after sleep", "dot.radiowaves.left.and.right", 0},
	{"Wi-Fi network", "wifi", 0}, {"Hardware", "laptopcomputer", 0}, {"Laptop (debug)", "laptopcomputer", 0},
	{"Software", "shippingbox", "app"}, {"Last check", "checkmark.circle", 0}, {"Permissions", "lock.shield", "lock"},
	{"Permissions & Setup", "lock.shield", "lock"}, {"Lights you can switch", "lightbulb", 0},
	{"Lights the laptop drives itself", "light.max", "lightbulb"}, {"Start-up Graphics Options", "cpu", 0},
	{"More Options", "slider.horizontal.3", 0}, {"macOS", "apple.logo", "applelogo"}, {"Power", "bolt.circle", "power"},
	{"Boot", "power.circle", "power"}, {"Edges & Notifications", "bell", 0}, {"In Apps", "app.badge", "app"}, {"Performance", "speedometer", 0}, {"Devices", "cable.connector", "powerplug"},
	{0, 0, 0}};
static const struct { const char *k, *a, *b; } kXSymWord[] = {   /* titles made at run time */
	{"Wi-Fi", "wifi", 0}, {"WiFi", "wifi", 0}, {"Ethernet", "network", 0}, {"Bluetooth", "dot.radiowaves.left.and.right", 0},
	{"Headphone", "headphones", 0}, {"Headset", "playpause", 0}, {"Microphone", "mic", 0}, {"Speaker", "speaker.wave.2", 0},
	{"Trackpad", "hand.point.up.left", 0}, {"Keyboard", "keyboard", 0}, {"USB", "cable.connector", 0},
	{"Display", "display", 0}, {"Battery", "battery.100", 0}, {"Light", "lightbulb", 0}, {0, 0, 0}};
static id xsymNamed(const char *n, CGFloat pt) {   /* +1, or 0 when this release's symbol set has no such name */
	id cls = C("NSImage");
	if (!n || !cls || !responds(cls, "imageWithSystemSymbolName:accessibilityDescription:"))
		return 0;
	CFStringRef ns0 = CFStringCreateWithCString(0, n, kCFStringEncodingUTF8);
	id img = ns0 ? ((id (*)(id, SEL, id, id))objc_msgSend)(cls, S("imageWithSystemSymbolName:accessibilityDescription:"), (id)ns0, 0) : 0;   /* sel-ok: 11.0, after the responds test */
	if (ns0)
		CFRelease(ns0);
	if (!img)
		return 0;
	id cfgC = C("NSImageSymbolConfiguration");
	if (cfgC && responds(cfgC, "configurationWithPointSize:weight:")) {
		id cfg = ((id (*)(id, SEL, CGFloat, CGFloat))objc_msgSend)(cfgC, S("configurationWithPointSize:weight:"), pt, 0.0);   /* sel-ok: 11.0, after the responds test */
		id sized = cfg && responds(img, "imageWithSymbolConfiguration:") ? m1(img, "imageWithSymbolConfiguration:", cfg) : 0;   /* sel-ok: 11.0, after the responds test */
		if (sized)
			img = sized;
	}
	return m0(img, "retain");
}
static id xsymImage(const char *title, CGFloat pt) {   /* +1 or 0 (then the drawn icon) */
	if (liveDarwinX() < 20 || uiDarwin() < 20 || !title)
		return 0;
	id img = 0;
	for (int i = 0; kXSymTitle[i].t && !img; i++)
		if (!strcmp(kXSymTitle[i].t, title) && !(img = xsymNamed(kXSymTitle[i].a, pt)))
			img = xsymNamed(kXSymTitle[i].b, pt);
	for (int i = 0; kXSymWord[i].k && !img; i++)
		if (strstr(title, kXSymWord[i].k) && !(img = xsymNamed(kXSymWord[i].a, pt)))
			img = xsymNamed(kXSymWord[i].b, pt);
	return img;
}
static id gHdrT;                                  /* pv6: the last section title (dotAt starts its word after it) */
static CGFloat sectionT(id view, CGFloat x, CGFloat y, const char *title, int icon, id *titleOut) {
	if (gCardOpen && gCardView == view && gCardX == x) {
		endCard(view, y - 10);
		y += 4;
	}
	gCardOpen = 0;
	gHdrY = y;                                     /* 2.8.5: for the state dot (dotAt) */
	id sym = xsymImage(title, 13.0);              /* xsym1 */
	int tx = sym ? 21 : 18;
	if (sym)
		pictureTint(view, R(x - 1, y - 1, 17, 17), sym);
	else
		pictureTint(view, R(x - 1, y + 1, 14, 14), (id)mon_icon_image(icon, 14.0, 0.34));
	id t = sym ? label(view, R(x + tx, y - 1, COL_W - tx - 2, 18), title, 13.0, 1, grey(0.30), 0)
	           : label(view, R(x + 18, y, COL_W - 20, 16), title, 11.5, 1, grey(0.30), 0);
	if (!titleOut) {                               /* pv6: as wide as its text, so a status word can sit beside it
	                                                  (xsym1: a title set later, e.g. "Wi-Fi (en0)", keeps the full width) */
		NSSize ts = ui_cellSize(t);
		if (ts.width > 8 && ts.width + 4 < COL_W - tx - 2)
			ui_setFrame(t, R(x + tx, sym ? y - 1 : y, (int)ts.width + 4, sym ? 18 : 16));
	}
	gHdrT = t;
	if (titleOut)
		*titleOut = keep(t);
	gCardView = view;
	gCardX = x;
	gCardTop = y + 20;
	gCardOpen = 1;
	return y + 27;
}
static CGFloat section(id view, CGFloat x, CGFloat y, const char *title, int icon) { return sectionT(view, x, y, title, icon, 0); }

/* grey label left, value right; returns the next y */
static CGFloat rowAt(id view, CGFloat x, CGFloat y, const char *name, id *out, CGFloat labW) {
	id nl = label(view, R(x - 2, y, labW, 17), name, 12.0, 0, grey(0.42), 0);
	if (out >= gU->value && out < gU->value + V_COUNT)
		gNameL[gU - gUIs][out - gU->value] = keep(nl);
	*out = keep(label(view, R(x + labW, y, COL_W - labW + 2, 17), DASH, 12.0, 0, grey(0.0), 1));
	return y + ROW;
}
static CGFloat row(id view, CGFloat x, CGFloat y, const char *name, int v) { return rowAt(view, x, y, name, &gValue[v], LAB_W); }

/* label, capacity bar, value: "Core 1  [=====    ]  23 % · 2.41 GHz · 69°"; warn / crit colour the bar */
static CGFloat barRow(id view, CGFloat x, CGFloat y, const char *name, int b, int v, CGFloat labW, CGFloat barW, double warn, double crit) {
	label(view, R(x - 2, y + 1, labW, 17), name, 12.0, 0, grey(0.42), 0);
	id li = keep(mRect(m0(C("NSLevelIndicator"), "alloc"), "initWithFrame:", R(x + labW, y + 2, barW, 14)));
	mLong(m0(li, "cell"), "setLevelIndicatorStyle:", 1);   /* NSContinuousCapacityLevelIndicatorStyle */
	mDouble(li, "setMinValue:", 0.0);
	mDouble(li, "setMaxValue:", 100.0);
	mDouble(li, "setWarningValue:", warn);
	mDouble(li, "setCriticalValue:", crit);
	mBool(li, "setEnabled:", 1);
	mBool(m0(li, "cell"), "setEditable:", 0);
	{                                              /* pv4: a 14 pt frame clipped the bar's top on 11+ (taller capsule) */
		NSSize cs = ui_cellSize(li);
		CGFloat bh = cs.height >= 12 && cs.height <= 20 ? cs.height : 16;
		ui_setFrame(li, R(x + labW, y + (int)((20 - bh) / 2), barW, bh));
	}
	m1(view, "addSubview:", li);
	m0(li, "release");
	gBar[b] = li;
	gValue[v] = keep(label(view, R(x + labW + barW + 4, y + 1, COL_W - labW - barW - 2, 17), DASH, 12.0, 0, grey(0.0), 1));
	return y + 22;
}

static void setBar(int b, int pct) { mDouble(gBar[b], "setDoubleValue:", na(pct) || pct < 0 ? 0.0 : pct > 100 ? 100.0 : (double)pct); }

/* ---- history graphs (class XPSSMCGraph: an NSView that draws gG[i]) ---- */
static CGFloat graph(id view, CGFloat x, CGFloat y, CGFloat h, int g, int style0, int style1) {
	static const CGFloat blue[3] = {0.00, 0.478, 1.00}, orange[3] = {1.00, 0.584, 0.00};   /* UI round 2 (owner, 10 Dec): history graphs blue, a second series orange */
	id v = keep(mRect(m0(C("XPSSMCGraph"), "alloc"), "initWithFrame:", R(x, y + 2, COL_W, h)));
	if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(v, S("respondsToSelector:"), S("setClipsToBounds:")))
		mBool(v, "setClipsToBounds:", 1);          /* macOS 14+: views no longer clip their drawing by default */
	gGV[gU - gUIs][g] = v;
	if (!gG[g].view)
		gG[g].n = 0;
	gG[g].view = v; gG[g].w = COL_W; gG[g].h = h;
	gG[g].style[0] = style0; gG[g].style[1] = style1;
	for (int k = 0; k < 3; k++) {
		gG[g].rgb[0][k] = blue[k];
		gG[g].rgb[1][k] = orange[k];
	}
	m1(view, "addSubview:", v);
	m0(v, "release");
	return y + h + 8;
}

/* UI round 1: a 28 pt history graph across the left column of a USB-C & SD Card page, with its help tag */
static CGFloat portGraph(id view, CGFloat y, int g, const char *tipText) {
	CGFloat ny = graph(view, COL_L, y, 28, g, 1, 0);
	id gv = gGV[gU - gUIs][g];
	setStr(gv, "setToolTip:", tipText);
	if (responds(gv, "setAccessibilityLabel:"))
		setStr(gv, "setAccessibilityLabel:", tipText);
	return ny;
}

static void graphPush(int g, int a, int b) {
	if (!gG[g].view)
		return;
	if (gG[g].n == G_SAMPLES) {
		for (int s = 0; s < 2; s++)
			for (int i = 1; i < G_SAMPLES; i++)
				gG[g].v[s][i - 1] = gG[g].v[s][i];
		gG[g].n--;
	}
	gG[g].v[0][gG[g].n] = (signed char)(na(a) || a < 0 ? -1 : a > 100 ? 100 : a);
	gG[g].v[1][gG[g].n] = (signed char)(na(b) || b < 0 ? -1 : b > 100 ? 100 : b);
	gG[g].n++;
	for (int m = 0; m < 3; m++)
		if (gGV[m][g])
			mBool(gGV[m][g], "setNeedsDisplay:", 1);
}

static void setRGB(const CGFloat *c, CGFloat a) {
	m0(((id (*)(id, SEL, CGFloat, CGFloat, CGFloat, CGFloat))objc_msgSend)(C("NSColor"),
		S("colorWithCalibratedRed:green:blue:alpha:"), c[0], c[1], c[2], a), "set");
}
static void fillR(NSRect r) { ((void (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("fillRect:"), r); }

/* white well, 25 / 50 / 75 % rules, newest sample at the right edge; style 1 = bars, 2 = line */
static void graphDraw(id self, SEL _cmd, NSRect dirty) {
	int g = -1;
	for (int i = 0; i < G_COUNT; i++)
		for (int m = 0; m < 3; m++)
			if (gGV[m][i] == self)
				g = i;
	if (g < 0)
		return;
	CGFloat w = gG[g].w, h = gG[g].h;
	m0(sysColor("textBackgroundColor", "whiteColor"), "set");     /* 2.8.1: white well in Light, dark in Dark */
	fillR(R(0, 0, w, h));
	static const CGFloat warnC[3] = {1.00, 0.584, 0.00}, critC[3] = {1.00, 0.231, 0.188};   /* UI round 2 */
	if (kGraphWarn[g] > 0) {                       /* the warning zone faint orange, the critical zone faint red */
		CGFloat yw = 1 + (h - 2) * kGraphWarn[g] / 100.0, yc = 1 + (h - 2) * kGraphCrit[g] / 100.0;
		setRGB(warnC, 0.12);
		fillR(R(1, yw, w - 2, yc - yw));
		setRGB(critC, 0.14);
		fillR(R(1, yc, w - 2, h - 1 - yc));
	}
	m0(sysColor("gridColor", "lightGrayColor"), "set");
	for (int k = 1; k < 4; k++)
		fillR(R(1, (CGFloat)(int)(h * k / 4.0), w - 2, 1));
	for (int s = 1; s >= 0; s--) {
		if (!gG[g].style[s])
			continue;
		setRGB(gG[g].rgb[s], 1.0);
		int first = gG[g].n - (int)((w - 3) / 4.0);   /* oldest sample that still fits inside the frame */
		if (first < 0)
			first = 0;
		if (gG[g].style[s] == 1) {
			for (int i = first; i < gG[g].n; i++) {
				int v = gG[g].v[s][i];
				if (v < 0)
					continue;
				CGFloat bh = (h - 2) * v / 100.0;
				setRGB(kGraphCrit[g] && v >= kGraphCrit[g] ? critC : kGraphWarn[g] && v >= kGraphWarn[g] ? warnC : gG[g].rgb[s], 1.0);
				fillR(R(w - 1 - (gG[g].n - i) * 4.0, 1, 3, bh < 1 ? 1 : bh));
			}
		} else {
			id p = m0(C("NSBezierPath"), "bezierPath");
			int started = 0;
			((void (*)(id, SEL, CGFloat))objc_msgSend)(p, S("setLineWidth:"), 1.5);
			for (int i = first; i < gG[g].n; i++) {
				int v = gG[g].v[s][i];
				if (v < 0)
					continue;
				NSPoint pt = {w - 1 - (gG[g].n - i) * 4.0 + 2.0, 1 + (h - 3) * v / 100.0};
				((void (*)(id, SEL, NSPoint))objc_msgSend)(p, S(started ? "lineToPoint:" : "moveToPoint:"), pt);
				started = 1;
			}
			if (started)
				m0(p, "stroke");
		}
	}
	m0(sysColor("separatorColor", "gridColor"), "set");
	((void (*)(id, SEL, NSRect))objc_msgSend)(C("NSBezierPath"), S("strokeRect:"), R(0.5, 0.5, w - 1, h - 1));
}

static BOOL yes(id self, SEL _cmd) { return 1; }

static double gNoteAt;                         /* pv4: when note() last wrote; refresh() clears it after 20 s */
static void note(const char *t) { setStr(gNote, "setStringValue:", t); gNoteAt = t && *t ? CFAbsoluteTimeGetCurrent() : 0; }
static void noteIdle(void);
static void refresh(id self, SEL _cmd, id timer);
static void camPrevStop(void);
static int camPrevOn(void);
static void camPrevWatch(void);
static void tchWatch(void);
static void devRefresh(int force);   /* pv8: xps_devices.inc */
static void resKeepTick(void);
static void tabPending(void);
static void hdrMeasure(void);                     /* xps_preview.inc */
static void subPending(void);                      /* pv26: xps_input.inc */
static id gDispBright[3];                         /* pv9: Devices > Displays' brightness slider (xps_devices.inc) */
static void headerLines(void);
#include "xps_preview.inc"                       /* pv1: the Debug-view Preview, as AspireSMC's */
/* UI round 1: the footer at rest - "XPSSMC <version>" (the bundle's own), as AspireSMC 3.4.6 */
static void noteIdle(void) {
	if (gPreview) {                                /* pv1: a preview's line stays while it runs */
		pvNote();
		return;
	}
	char t[64] = "XPSSMC";
	id d = gSelf ? m0(m0(gSelf, "bundle"), "infoDictionary") : 0;
	CFStringRef k = CFStringCreateWithCString(0, "CFBundleShortVersionString", kCFStringEncodingUTF8);
	id v = d && k ? m1(d, "objectForKey:", (id)k) : 0;
	if (k) CFRelease(k);
	const char *u = v ? ((const char *(*)(id, SEL))objc_msgSend)(v, S("UTF8String")) : 0;
	if (u && *u)
		snprintf(t, sizeof(t), "XPSSMC %s", u);
	note(t);
}

/* Brightness  [small sun] ----o---- [large sun]; returns the next y */
static CGFloat brightRow(id view, CGFloat x, CGFloat y) {
	label(view, R(x - 2, y + 4, 76, 17), "Brightness", 12.0, 0, grey(0.42), 0);
	pictureTint(view, R(x + 80, y + 5, 13, 13), (id)mon_sun_image(13.0, 0.42));
	gBright = keep(mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", R(x + 98, y + 1, COL_W - 98 - 26, 21)));
	mDouble(gBright, "setMinValue:", 0.0);
	mDouble(gBright, "setMaxValue:", 100.0);
	mBool(gBright, "setContinuous:", 1);
	m1(gBright, "setTarget:", gSelf);
	mSel(gBright, "setAction:", S("brightness:"));
	mBool(gBright, "setEnabled:", 0);
	{   /* VoiceOver: "Brightness, slider" */
		CFStringRef d = CFStringCreateWithCString(0, "Brightness", kCFStringEncodingUTF8);
		CFStringRef a = CFStringCreateWithCString(0, "AXDescription", kCFStringEncodingUTF8);
		if (d && a)
			m2(m0(gBright, "cell"), "accessibilitySetOverrideValue:forAttribute:", (id)d, (id)a);
		if (d) CFRelease(d);
		if (a) CFRelease(a);
	}
	m1(view, "addSubview:", gBright);
	m0(gBright, "release");
	pictureTint(view, R(x + COL_W - 21, y + 1, 21, 21), (id)mon_sun_image(21.0, 0.42));
	return y + 28;
}

/* ---- text of the value fields ---- */
static const char *deg(int v, char *b, size_t n) {
	if (na(v)) snprintf(b, n, DASH); else snprintf(b, n, "%d" DEG, v);
	return b;
}
static void ghz(int mhz, char *b, size_t n) {
	if (na(mhz)) { snprintf(b, n, DASH); return; }
	int h = (mhz + 5) / 10;
	snprintf(b, n, "%d.%02d GHz", h / 100, h % 100);
}

/* the two lights the EC firmware drives, read back from the EC RAM dump with the firmware's own rules (LED engine at
   0xB928: state from EC 0x40 / 0x41 and the battery status bytes 0x71-0x73 / second bay 0xA1-0xA3, blink patterns
   from its tables at 0xDDE2 / 0xDDFA) */
static void powerLight(char *b, size_t n) {
	if (!gR.ec_ok) { snprintf(b, n, "On" MID "EC"); return; }
	const unsigned char *e = gR.ec;
	int st = 0;
	if (!(e[0x43] & 0x10)) { snprintf(b, n, "Frozen (EC light engine off)"); return; }
	if (!(e[0x40] & 0x02)) st = 3;
	if (e[0x40] & 0x08) st = 2;
	if (e[0x40] & 0x04) st = 1;
	if (e[0x41] & 0x20) st = 4;
	snprintf(b, n, "%s", st == 0 ? "On" MID "running" : st == 1 ? "Slow blink" MID "sleep" : st == 4 ? "Blinking" MID "hibernate" : "Off");
}
static void chargeLight(char *b, size_t n) {
	if (!gR.ec_ok) {
		if (!gR.bat_present) snprintf(b, n, DASH);
		else snprintf(b, n, "%s", gR.bat_charging == 1 ? "On" MID "charging" : gR.bat_ac == 1 ? "On" MID "charged" : "Off" MID "on battery");
		return;
	}
	const unsigned char *e = gR.ec;
	int st = ((e[0x72] | e[0xA2]) & 0x20) ? 1 : 5;
	if ((e[0x71] | e[0xA1]) & 0x0A) st = 0;
	if ((e[0x71] | e[0xA1]) & 0x20) st = 4;
	if ((e[0x73] | e[0xA3]) & 0x20) st = 3;
	if ((e[0x71] | e[0xA1]) & 0x04) st = 2;
	snprintf(b, n, "%s", st == 0 ? "On" MID "charged" : st == 1 ? "On" MID "charging" : st == 2 ? "Slow blink" MID "battery low" :
			 st == 3 ? "Alternating" MID "battery fault" : st == 4 ? "Fast blink" MID "battery critical" : "Off" MID "on battery");
}

static int cpuAverage(void) {
	int sum = 0, cnt = 0;
	for (int k = 0; k < gX.ncpu && k < MON_MAXCPU; k++)
		if (!na(gX.cpu_pct[k])) { sum += gX.cpu_pct[k]; cnt++; }
	return cnt ? sum / cnt : !na(gR.cpu_busy_pm[0]) ? (gR.cpu_busy_pm[0] + 5) / 10 : MON_NA;
}
static void coreText(int c, char *b, size_t n) {
	char p[16], g[24], t[16];
	if (c == 0) {                                  /* XPS: all eight threads together, hottest core */
		int pct = cpuAverage();
		if (na(pct)) snprintf(p, sizeof(p), DASH); else snprintf(p, sizeof(p), "%d %%", pct);
		if (na(gR.cpu_t[0])) snprintf(b, n, "%s", p);
		else snprintf(b, n, "%s" MID "%s", p, deg(gR.cpu_t[0], t, sizeof(t)));
		(void)g;
		return;
	}
	int pct = c < gX.ncpu ? gX.cpu_pct[c] : MON_NA;
	if (na(pct) && !na(gR.cpu_busy_pm[c]))
		pct = (gR.cpu_busy_pm[c] + 5) / 10;
	if (na(pct)) snprintf(p, sizeof(p), DASH); else snprintf(p, sizeof(p), "%d %%", pct);
	ghz(gR.cpu_mhz[c], g, sizeof(g));
	if (na(gR.cpu_mhz[c]) && na(gR.cpu_t[c])) snprintf(b, n, "%s", p);
	else snprintf(b, n, "%s" MID "%s" MID "%s", p, g, deg(gR.cpu_t[c], t, sizeof(t)));
}

/* 2.8.1: macOS's sleep settings (pmset -g custom), read at most every 30 s. Owner's policy (Install XPS EFI > Power):
   battery - safe-sleep image, standby below 20 % after 5 min; adapter - sleep only. */
static char gHib[200], gHibTip[700];
static double gHibAt;
/* pv20 (reviewer): pmset can stall for seconds on a busy or waking Mac, so it runs on the background thread
   (bgKick(4) -> hiberFetch) and the pane shows the last value meanwhile. */
static char gHibOut[4096];
static int gHibOk;
static void bgKick(int job);
/* ddc1v (builder's review): a script runs as root only when it and its folder belong to root, are no links and nobody else
   can write to them; anything find has to say, an error included, counts as no */
#define XP_DIR "'/Library/Application Support/XPSSMC'"
#define ROOT_BAD(sh) "[ -n \"$(/usr/bin/find " XP_DIR " " sh " -maxdepth 0 '(' ! -user root -o -perm -020 -o -perm -002 -o -type l ')' 2>&1)\" ]"
#define ROOT_ONLY(sh) ROOT_BAD(sh) " && { echo 'Nothing was changed: the helper files are not safe to use. Run Install XPS EFI again.'; echo 'rc 1'; exit 0; }; "
#define HT_SH "'/Library/Application Support/XPSSMC/xps-hibtest.sh'"
static char gHtLast[400], gHtCode[12], gHtNew[420];
/* ddc1u (owner 23 Dec, driver swaps too): xps-set.sh
   (xps-1222ba) changes one installer option in the start-up EFI with the installer's own backup, checks and undo.
   "get" = key TAB value TAB pending TAB value=Label|value=Label ...; "set key value" (root) = one sentence, 0 done, 3 same */
#define XS_SH "'/Library/Application Support/XPSSMC/xps-set.sh'"
static char gXsOut[9000], gXsNew[9000];            /* worker; main thread */
static volatile int gXsRead = 1;                   /* 1 = ask again (first open, after a change); 2 = a new answer is in gXsOut */
static int gXsGen;                                 /* goes up when the menus must be filled again */
static CGFloat xsetRow(id v, CGFloat x, CGFloat y, int k);
static int xsetIs(const char *key, char *val, size_t n);
static void xsetGo(const char *key, const char *val);
static void xsetApply(void);
static int xsetPend(const char *key);
static void gfxFill(void);
static void gfxForget(void);
static id gMusic[3];                               /* ddc1x: "Apple Music fix", shown only when the package has it */
static double gXsAt;                               /* ddc1w (F3): when it was last asked */
static void xsetSync(void);
#define HT_FILE "/var/db/org.xpssmc.hibtest"
/* ddc1s (xps-hib13): "xps-hibtest.sh mode" = on|off|held TAB sentence; "" = an older script (no switch) */
static char gHibModeNew[300], gHibMode[8], gHibSay[280];
static id gHibSw[3], gHibTxt[3];
static int gHibWait;                               /* ddc1t (P1): readings still to come before the switch may follow them again */
static int gHtVerb;                                /* job 8: 0 run, 1 on, 2 off (ddc1s), 3 xps-set.sh (ddc1u) */
static int gHtMet;                                 /* ddc1t (P3): the running test's settings file has been seen */
static int gHtRun;                                 /* ddc1i: the script still works on a test (its settings file is there) */
static int gHtRan, gHtSeen;                        /* gHtRan: started from this pane, no result yet; gHtSeen: status read since the sheet opened */
static double gHtT0;                               /* when it was started */
static char gHtWas[400];                           /* the result before it */
static void hiberFetch(void) {                     /* background thread */
	gHibOut[0] = 0;
	gHibOk = 0;
	gHtRun = access(HT_FILE, 0) == 0;   /* before the status: gone = the result is written */
	FILE *f = popen("/usr/bin/pmset -g custom 2>/dev/null", "r");
	if (!f)
		return;
	size_t k = 0;                                  /* SDK-less: no fread; fgets until full */
	while (k < sizeof(gHibOut) - 1 && fgets(gHibOut + k, (int)(sizeof(gHibOut) - k), f))
		k += strlen(gHibOut + k);
	pclose(f);
	gHibOk = 1;
	gHibModeNew[0] = 0;                            /* ddc1s: an older script fails here and prints nothing we take */
	f = popen("[ -f " HT_SH " ] && m=$(/bin/bash " HT_SH " mode 2>/dev/null) && echo \"$m\"", "r");
	if (f) {
		if (!fgets(gHibModeNew, sizeof(gHibModeNew), f))
			gHibModeNew[0] = 0;
		pclose(f);
	}
	if (gXsRead == 1) {                            /* ddc1u */
		size_t o = 0;
		gXsOut[0] = 0;
		f = popen("[ -f " XS_SH " ] && ! " ROOT_BAD(XS_SH) " && /bin/bash " XS_SH " get 2>/dev/null", "r");
		if (f) {
			while (o < sizeof(gXsOut) - 1 && fgets(gXsOut + o, (int)(sizeof(gXsOut) - o), f))
				o += strlen(gXsOut + o);
			pclose(f);
		}
		gXsRead = 2;
	}
	gHtNew[0] = 0;                                 /* ddc1h: the last hibernation test, "code|time: sentence" */
	f = popen("/bin/bash " HT_SH " status 2>/dev/null | (IFS='\t' read -r c t b m; [ -n \"$t\" ] && "
		"echo \"$c|$(/bin/date -r \"$t\" '+%d %b %H:%M'): $m\")", "r");
	if (!f)
		return;
	if (!fgets(gHtNew, sizeof(gHtNew), f))
		gHtNew[0] = 0;
	pclose(f);
}
static void hiberRead(void) {
	double now = CFAbsoluteTimeGetCurrent();
	if (gHibAt > 0 && now - gHibAt < (gHtRun ? 4.0 : 30.0))
		return;
	gHibAt = now;
	bgKick(4);
}
/* ddc1h (xps-hib6, 22 Dec, owner: hibernation off by default and a button to test it): the installed test script. The pane
   only asks it; it sets the sleep settings, hibernates once and puts them back itself (its own one-shot launchd job). */
static const char *htWord(void) {
	return gHtRun ? "Checking\xE2\x80\xA6" : !strcmp(gHtCode, "passed") ? "Worked" : !strcmp(gHtCode, "slept") ? "Only slept" : !strcmp(gHtCode, "cold") ?
		"Did not come back" : !strcmp(gHtCode, "awake") ? "Did not sleep" : "Not run yet";
}
static void htLastApply(void) {                    /* main thread */
	char *p = strchr(gHtNew, '|'), *e = strchr(gHtNew, '\n');
	if (e) *e = 0;
	if (p) {
		snprintf(gHtCode, sizeof(gHtCode), "%.*s", (int)(p - gHtNew), gHtNew);
		if (strncmp(gHtLast, p + 1, sizeof(gHtLast) - 1)) {
			snprintf(gHtLast, sizeof(gHtLast), "%s", p + 1);
			for (int m = 0; m < 3; m++)            /* ddc1i (R4): same word, new test: the help tag too */
				gValHash[m][V_HIBTEST] = 0;
		}
	}
	gHtSeen = !gHtRun;                             /* ddc1k (N1): not while the last test is still being judged */
	if (gHtRan && gHtRun)
		gHtMet = 1;
	if (gHtRan && (strcmp(gHtWas, gHtLast) || (!gHtRun && CFAbsoluteTimeGetCurrent() - gHtT0 > (gHtMet ? 20 : 900))))
		gHtRan = 0;                                /* the result is in, the test was stopped, or nothing came in 15 minutes */
}
static CGFloat htButton(id v, CGFloat x, CGFloat y);
static int hibIs(const char *m) { return !strcmp(gHibMode, m); }
static void hibModeApply(void) {                   /* main thread */
	char *t = strchr(gHibModeNew, '\t'), *e = strchr(gHibModeNew, '\n');
	if (e) *e = 0;
	if (t) *t = 0;
	int ok = t && (!strcmp(gHibModeNew, "on") || !strcmp(gHibModeNew, "off") || !strcmp(gHibModeNew, "held"));
	snprintf(gHibMode, sizeof(gHibMode), "%s", ok ? gHibModeNew : "");
	snprintf(gHibSay, sizeof(gHibSay), "%s", ok ? t + 1 : "");
}
static void hibSwSync(void);
static void hiberApply(void) {                     /* main thread, after hiberFetch */
	htLastApply();
	hibModeApply();
	xsetApply();
	if (gHibWait > 0 && --gHibWait) {              /* this reading began before the change: the next refresh reads again */
		gHibAt = 0;
		gXsRead = 1;
	}
	hibSwSync();
	if (!gHibOk) {
		snprintf(gHib, sizeof(gHib), DASH);
		return;
	}
	char line[200], *cur = gHibOut;
	int sec = 0;                                   /* 1 battery, 2 adapter */
	long bs = -1, bthr = -1, bone = -1, blow = -1, bhigh = -1, bmode = -1, cs = -1, cmode = -1;
	while (*cur) {
		char *nl = strchr(cur, '\n');
		size_t ln = nl ? (size_t)(nl - cur) : strlen(cur);
		if (ln >= sizeof(line)) ln = sizeof(line) - 1;
		memcpy(line, cur, ln);
		line[ln] = 0;
		cur = nl ? nl + 1 : cur + strlen(cur);
		if (!strncmp(line, "Battery Power", 13)) { sec = 1; continue; }
		if (!strncmp(line, "AC Power", 8)) { sec = 2; continue; }
		char k[64];
		long v;
		if (sscanf(line, " %63s %ld", k, &v) != 2)
			continue;
		if (sec == 1) {
			if (!strcmp(k, "standby")) bs = v;
			else if (!strcmp(k, "highstandbythreshold")) bthr = v;
			else if (!strcmp(k, "standbydelay")) bone = v;   /* ddc1i (H5): 10.12 has only this one */
			else if (!strcmp(k, "standbydelaylow")) blow = v;
			else if (!strcmp(k, "standbydelayhigh")) bhigh = v;
			else if (!strcmp(k, "hibernatemode")) bmode = v;
		} else if (sec == 2) {
			if (!strcmp(k, "standby")) cs = v;
			else if (!strcmp(k, "hibernatemode")) cmode = v;
		}
	}
	if (blow < 0) blow = bone;
	if (bhigh < 0) bhigh = bone;
	if (bmode < 0 && cmode < 0) {
		snprintf(gHib, sizeof(gHib), DASH);
		return;
	}
	if (hibIs("held"))                             /* ddc1s: switched on, kept on plain sleep; the switch's line says why */
		snprintf(gHib, sizeof(gHib), "On hold (sleep only)");
	else if (bmode == 25 || cmode == 25)
		snprintf(gHib, sizeof(gHib), "Mode 25 (only sleeps here)");
	else if (bmode == 0 && cmode == 0)
		snprintf(gHib, sizeof(gHib), "Off (sleep only)");
	else if (bs == 1 && bthr > 0 && bhigh >= 604800 && cs == 0)
		snprintf(gHib, sizeof(gHib), "Below %ld %% on battery, after %ld min", bthr, blow >= 0 ? (blow + 59) / 60 : 0);
	else if (bs == 1)
		if (DBG && bthr >= 0) snprintf(gHib, sizeof(gHib), "Battery: %ld h, %ld min below %ld %%",   /* shots1: fits */
		         bhigh >= 0 ? bhigh / 3600 : 0, blow >= 0 ? (blow + 59) / 60 : 0, bthr);
		else snprintf(gHib, sizeof(gHib), "On battery after %ld h", bhigh >= 0 ? bhigh / 3600 : 0);
	else
		snprintf(gHib, sizeof(gHib), "Not on battery (standby off)");
	if (hibIs("on") || hibIs("held"))              /* ddc1y: the script's own sentence, so the times are always its own */
		snprintf(gHibTip, sizeof(gHibTip), "%s", gHibSay);
	/* ddc1h (xps-hib6): plain sleeps on this laptop write no image, so nothing here says so */
	else if (bmode == 0 && cmode == 0)
		snprintf(gHibTip, sizeof(gHibTip), DBG ? "The laptop uses plain sleep. Test Hibernation checks whether it can power off and "
			"come back with everything open." : "The laptop uses plain sleep. Save your work before a long sleep: if the "
			"battery runs out, open work is lost.");
	else if (!DBG)                                 /* lay1: the pmset numbers are Debug's */
		snprintf(gHibTip, sizeof(gHibTip), "macOS is set to hibernate. Save your work before a long sleep: if the battery "
			"runs out, open work can be lost.");
	else if (bthr < 0)
		snprintf(gHibTip, sizeof(gHibTip), "macOS\xE2\x80\x99" "s sleep settings (pmset).\nOn battery: hibernatemode %ld, standby %ld, "
			"after %ld s.\nOn the adapter: hibernatemode %ld, standby %ld.\n\n"
			"Save your work before a long sleep: if the battery runs out, open work is lost.", bmode, bs, bhigh, cmode, cs);
	else
		snprintf(gHibTip, sizeof(gHibTip), "macOS\xE2\x80\x99" "s sleep settings (pmset).\nOn battery: hibernatemode %ld, standby %ld, below "
			"%ld %% hibernate %ld s after sleep, above it after %ld s.\nOn the adapter: hibernatemode %ld, standby %ld.\n\n"
			"Save your work before a long sleep: if the battery runs out, open work is lost.", bmode, bs, bthr, blow, bhigh,
			cmode, cs);
}

static void val(int v, char *b, size_t n) {
	char a[64], c[64], d[64];
	snprintf(b, n, DASH);
	switch (v) {
		case V_CORE0:
			coreText(0, b, n);
			if (SIMPLE && strstr(b, MID))           /* UI round 2: Simple View, the load only */
				*strstr(b, MID) = 0;
			break;
		case V_CORE1: coreText(1, b, n); break;
		case V_TURBO: {
			int ida = na(gR.ida_s[0]) && na(gR.ida_s[1]) ? MON_NA : (na(gR.ida_s[0]) ? 0 : gR.ida_s[0]) + (na(gR.ida_s[1]) ? 0 : gR.ida_s[1]);
			int nom = na(gR.cpu_nominal_khz) ? MON_NA : gR.cpu_nominal_khz / 1000;
			int now = !na(nom) && ((!na(gR.cpu_mhz[0]) && gR.cpu_mhz[0] > nom + 40) || (!na(gR.cpu_mhz[1]) && gR.cpu_mhz[1] > nom + 40));
			if (na(ida) && na(nom)) break;
			if (na(ida)) snprintf(b, n, "%s", now ? "Active" : "Idle");
			else snprintf(b, n, "%s" MID "%d s in total", now ? "Active" : "Idle", ida);
			break;
		}
		case V_MULT: {
			int r = na(gR.cpu_ratio[0]) ? gR.cpu_ratio[1] : gR.cpu_ratio[0];
			if (na(r) || r <= 0) break;
			snprintf(a, sizeof(a), "\xC3\x97 %d.%d", r / 10, r % 10);
			if (!na(gR.cpu_nominal_khz))                 /* bus clock = nominal clock / multiplier */
				snprintf(b, n, "%s" MID "%d MHz", a, (gR.cpu_nominal_khz / 100 * 10 / r + 5) / 10);
			else snprintf(b, n, "%s", a);
			break;
		}
		case V_VOLT:
			if (!na(gR.vid)) { int cv = (7125 + 125 * gR.vid + 50) / 100; snprintf(b, n, "%d.%02d V", cv / 100, cv % 100); }
			break;
		case V_THROT: {
			if (na(gR.tcc_s) && na(gR.prochot_s)) break;
			int t = (na(gR.tcc_s) ? 0 : gR.tcc_s), p = (na(gR.prochot_s) ? 0 : gR.prochot_s);
			if (!t && !p) snprintf(b, n, "Never");
			else snprintf(b, n, "%d s thermal" MID "%d s PROCHOT", t, p);
			break;
		}
		case V_PLIMIT:
			if (!na(gR.plimit)) snprintf(b, n, gR.plimit ? "P-state %d (hot)" : "None", gR.plimit);
			break;
		case V_CPUT: {
			int t = na(gR.cpu_t[0]) ? gR.cpu_t[1] : na(gR.cpu_t[1]) ? gR.cpu_t[0] : gR.cpu_t[0] > gR.cpu_t[1] ? gR.cpu_t[0] : gR.cpu_t[1];
			if (na(t) && na(gR.tjmax)) break;
			if (!DBG)                              /* UI round 2: the temperature; Debug adds the limit (Tj max) */
				deg(t, b, n);
			else
				snprintf(b, n, "%s" MID "%s", deg(t, a, sizeof(a)), deg(gR.tjmax, c, sizeof(c)));
			break;
		}
		case V_MEMUSED:
			if (gX.mem_total > 0) {
				mon_bytes(gX.mem_used > 0 ? gX.mem_used : gX.mem_wired + gX.mem_active, a, sizeof(a));
				mon_bytes(gX.mem_total, c, sizeof(c));
				snprintf(b, n, "%s of %s", a, c);
			}
			break;
		case V_MEM1:
			if (gX.mem_total > 0) { mon_bytes(gX.mem_wired, a, sizeof(a)); mon_bytes(gX.mem_active, c, sizeof(c)); snprintf(b, n, "%s" MID "%s", a, c); }
			break;
		case V_MEM2:
			if (gX.mem_total > 0) { mon_bytes(gX.mem_inactive, a, sizeof(a)); mon_bytes(gX.mem_free, c, sizeof(c)); snprintf(b, n, "%s" MID "%s", a, c); }
			break;
		case V_SWAP:
			if (gX.mem_total > 0) {
				if (gX.swap_total <= 0) snprintf(b, n, "None");
				else { mon_bytes(gX.swap_used, a, sizeof(a)); mon_bytes(gX.swap_total, c, sizeof(c)); snprintf(b, n, "%s of %s", a, c); }
			}
			break;
		case V_GPULOAD:
			if (!na(gX.gpu_pct)) snprintf(b, n, "%d %%", gX.gpu_pct);
			break;
		case V_VRAM:
			if (gX.vram_used >= 0) {
				snprintf(b, n, "%lld of %lld MB", (gX.vram_used + (1 << 19)) >> 20, (gX.vram_used + gX.vram_free + (1 << 19)) >> 20);
			} else if (gSys.vram_mb) snprintf(b, n, "%d MB", gSys.vram_mb);
			break;
		case V_GPUT:
			if (na(gR.gpu_t) && na(gR.ec_gpu_t)) break;
			if (na(gR.ec_gpu_t) || (!DBG && !na(gR.gpu_t))) deg(gR.gpu_t, b, n);   /* UI round 2: "EC" in Debug only */
			else snprintf(b, n, "%s" MID "EC %s", deg(gR.gpu_t, a, sizeof(a)), deg(gR.ec_gpu_t, c, sizeof(c)));
			break;
		case V_GPUCLK: mon_row_value(&gR, R_GPU_CLOCK, b, n); break;
		case V_T_CORES:
			if (na(gR.cpu_t[0]) && na(gR.cpu_t[1])) break;
			snprintf(b, n, "%s" MID "%s", deg(gR.cpu_t[0], a, sizeof(a)), deg(gR.cpu_t[1], c, sizeof(c)));
			break;
		case V_T_PROX: deg(gR.ec_t, b, n); break;
		case V_T_GPU:
			if (na(gR.gpu_t) && na(gR.ec_gpu_t)) break;
			snprintf(b, n, "%s" MID "%s", deg(gR.gpu_t, a, sizeof(a)), deg(gR.ec_gpu_t, c, sizeof(c)));
			break;
		case V_T_MISC:
			if (na(gR.amb_t) && na(gR.mem_t)) break;
			snprintf(b, n, "%s" MID "%s", deg(gR.amb_t, a, sizeof(a)), deg(gR.mem_t, c, sizeof(c)));
			break;
		case V_FAN: mon_row_value(&gR, R_FAN, b, n); break;
		case V_FANEC: mon_row_value(&gR, R_FAN_EC, b, n); break;
		case V_FANWIN: {
			int l = na(gR.fan_held) ? 0 : gR.fan_held;
			if (l >= 1 && l <= 4 && !na(gR.lvl_rpm[l - 1][0]) && gR.lvl_rpm[l - 1][0] > 0)
				snprintf(b, n, "%d\xE2\x80\x93%d rpm", (gR.lvl_rpm[l - 1][0] + 50) / 100 * 100, (gR.lvl_rpm[l - 1][1] + 50) / 100 * 100);
			else if (!na(gR.fan_held)) snprintf(b, n, "Off");
			break;
		}
		case V_BATCHG:
			if (!gR.bat_present) snprintf(b, n, DASH);   /* cut1: the card's title line says "Not installed" */
			else if (!na(gR.bat_cur) && !na(gR.bat_max) && gR.bat_max > 0) snprintf(b, n, "%d %%", (gR.bat_cur * 100 + gR.bat_max / 2) / gR.bat_max);
			break;
		case V_BATSTATE: {
			if (!gR.bat_present) break;
			int t = gR.bat_time;
			if (!na(t) && (t <= 0 || t >= 6000)) t = MON_NA;
			if (!na(t)) snprintf(a, sizeof(a), MID "%d:%02d", t / 60, t % 60); else a[0] = 0;
			if (gR.bat_full == 1) snprintf(b, n, "Charged");
			else if (gR.bat_charging == 1) snprintf(b, n, "Charging%s%s", a, a[0] ? " to full" : "");
			else if (gR.bat_ac == 1) snprintf(b, n, "Not charging");
			else snprintf(b, n, "On battery%s%s", a, a[0] ? " left" : "");
			break;
		}
		case V_BATHEALTH: if (gR.bat_present) mon_row_value(&gR, R_BAT_HEALTH, b, n); break;
		case V_BATCAP:
			if (gR.bat_present && !na(gR.bat_cur) && !na(gR.bat_max)) {
				if (na(gR.bat_design)) snprintf(b, n, "%d of %d mAh", gR.bat_cur, gR.bat_max);
				else snprintf(b, n, "%d of %d mAh" MID "%d when new", gR.bat_cur, gR.bat_max, gR.bat_design);
			}
			break;
		case V_BATPOW: {
			if (!gR.bat_present || na(gR.bat_mv)) break;
			MonReadings t = gR;
			t.bat_temp_c100 = MON_NA;
			mon_row_value(&t, R_BAT_POWER, c, sizeof(c));       /* "— · +8.7 W" */
			const char *w = strstr(c, MID);
			snprintf(b, n, "%d.%02d V" MID "%s", gR.bat_mv / 1000, (gR.bat_mv % 1000) / 10, w ? w + strlen(MID) : DASH);
			break;
		}
		case V_BATTEMP: if (gR.bat_present && !na(gR.bat_temp_c100)) snprintf(b, n, "%d" DEG, (gR.bat_temp_c100 + 50) / 100); break;
		case V_BATPACK:
			if (gR.bat_present && (gR.bat_maker[0] || gR.bat_name[0]))
				snprintf(b, n, "%s%s%s", gR.bat_maker, gR.bat_maker[0] && gR.bat_name[0] ? " " : "", gR.bat_name);
			break;
		case V_BATADP:
			if (!DBG && gR.bat_ac == 1 && (gR.bat_adapter_w == -2 || na(gR.bat_adapter_w) || gR.bat_adapter_w <= 0))
				snprintf(b, n, "Connected");
			else if (!DBG && gR.bat_ac == 1) snprintf(b, n, "Connected" MID "%d W", gR.bat_adapter_w);
			else if (!DBG && gR.bat_ac == 0) snprintf(b, n, "Not connected");
			else if (gR.bat_ac == 1 && gR.bat_adapter_w == -2) snprintf(b, n, "connected (its watts are not reported)");
			else if (gR.bat_ac == 1 && !na(gR.bat_adapter_w) && gR.bat_adapter_w > 0) snprintf(b, n, "%d W, connected", gR.bat_adapter_w);
			else if (gR.bat_ac == 1) snprintf(b, n, "connected");
			else if (gR.bat_ac == 0) snprintf(b, n, "not connected");
			break;
		case V_BATCELLS:
			if (gR.bat_present && gR.bat_ncell > 0) {
				size_t l = 0;
				for (int i = 0; i < gR.bat_ncell && l + 12 < n; i++)
					l += (size_t)snprintf(b + l, n - l, "%s%d.%03d V", i ? MID : "", gR.bat_cell_mv[i] / 1000, gR.bat_cell_mv[i] % 1000);
			}
			break;
		case V_BATSER:
			if (gR.bat_present && (gR.bat_serial[0] || !na(gR.bat_mfg_date))) {
				int d = gR.bat_mfg_date;
				char made[24] = "";
				if (!na(d) && d > 0)
					snprintf(made, sizeof(made), "made %04d-%02d-%02d", 1980 + (d >> 9), (d >> 5) & 15, d & 31);
				snprintf(b, n, "%s%s%s", gR.bat_serial, gR.bat_serial[0] && made[0] ? MID : "", made);
			}
			break;
		/* XPS 2.7.2 Debug view, Overview */
		case V_D_FANS: {
			static const char *fm[3] = {"automatic", "low", "high"};
			snprintf(b, n, "%s / %s rpm" MID "%s", na(gR.fan_rpm) ? "?" : "", na(gR.fan2_rpm) ? "?" : "",
				!na(gR.fan_mode) && gR.fan_mode >= 0 && gR.fan_mode <= 2 ? fm[gR.fan_mode] : DASH);
			if (!na(gR.fan_rpm) && !na(gR.fan2_rpm))
				snprintf(b, n, "%d / %d rpm" MID "%s", gR.fan_rpm, gR.fan2_rpm,
					!na(gR.fan_mode) && gR.fan_mode >= 0 && gR.fan_mode <= 2 ? fm[gR.fan_mode] : DASH);
			break;
		}
		case V_D_KBD:
			if (gR.kbd_ok == 1)
				snprintf(b, n, "level %d of %d" MID "off after %ds / %ds", gR.kbd_level, gR.kbd_levels, gR.kbd_tmo_bat,
					gR.kbd_tmo_ac);
			else
				snprintf(b, n, "%s", gR.have_smc ? "no answer from the BIOS" : DASH);
			break;
		case V_D_CHG: {
			static const char *cm[5] = {"Standard", "Express", "AC", "Adaptive", "Custom"};
			if (!na(gR.chg_mode) && gR.chg_mode >= 0 && gR.chg_mode < 5)
				snprintf(b, n, "%s" MID "%d-%d %%" MID "modes %02x", cm[gR.chg_mode], gR.chg_start, gR.chg_stop, gR.chg_modes);
			break;
		}
		case V_D_KEYS:
			snprintf(b, n, "Wi-Fi key %d" MID "wakes %d", na(gR.wifi_keys) ? 0 : gR.wifi_keys, na(gR.wakes) ? 0 : gR.wakes);
			break;
		case V_D_SMC: {
			int have = 0;
			for (int i = 0; i < gR.bios_n; i++)
				have += gR.bios[i] != 0xFF;
			snprintf(b, n, "%s" MID "%d tokens" MID "%d/%d BIOS", gSys.smc[0] ? gSys.smc : "?",
				na(gR.bios_tokens) ? 0 : gR.bios_tokens, have, XPS_BIOS_COUNT);
			break;
		}
		case V_D_SD: snprintf(b, n, "%s", gR.sd[0] ? gR.sd : DASH); break;
		case V_D_TB: mon_tb_short(&gR, b, n); break;
		case V_D_CMD: snprintf(b, n, "%s", gR.cmd_result[0] ? gR.cmd_result : DASH); break;
		case V_PSRC:
			if (gR.bat_ac == 1) snprintf(b, n, "Power adapter");
			else if (gR.bat_ac == 0) snprintf(b, n, "Battery");
			else if (gR.ec_ok) snprintf(b, n, "%s", (gR.ec[0x40] & 1) ? "Power adapter" : "Battery");
			break;
		case V_LID:
			if (!na(gR.lid) && gR.ec_ok && DBG) snprintf(b, n, "%s" MID "LAN cable %s", gR.lid ? "Open" : "Closed", (gR.ec[0x4C] & 0x20) ? "in" : "out");
			else if (!na(gR.lid)) snprintf(b, n, "%s", gR.lid ? "Open" : "Closed");
			else if (gR.ec_ok) snprintf(b, n, "%s", (gR.ec[0x4C] & 0x40) ? "Open" : "Closed");
			break;
		case V_WAKE:
			if (!DBG && !na(gR.wake_stage) && gR.wake_stage >= 1 && gR.wake_stage <= 4 && (na(gR.wakes) || gR.wakes == 0)) {
				snprintf(b, n, "Last wake had a problem");
				break;
			}
			if (!DBG && gR.have_smc) {
				if (na(gR.wakes) || gR.wakes == 0) snprintf(b, n, "Not slept since start");
				else snprintf(b, n, "Woke fine %d time%s", gR.wakes, gR.wakes == 1 ? "" : "s");
				break;
			}
			mon_row_value(&gR, R_WAKE, b, n);
			if (gR.have_smc && (!b[0] || !strcmp(b, DASH))) {
				if (na(gR.wakes) || gR.wakes == 0) snprintf(b, n, "No sleep since start");
				else snprintf(b, n, "Woke normally (%d since start)", gR.wakes);
			}
			break;
		case V_WAKES: if (gR.have_smc) snprintf(b, n, "%d", na(gR.wakes) ? 0 : gR.wakes); break;
		case V_SSD: mon_row_value(&gR, R_SSD, b, n); break;
		case V_CPUEPP: {                       /* 2.8.1: "HWP on, EPP 0x00 (max performance); ..." -> "0x00 - max performance" */
			const char *e = strstr(gR.cpu_hwp, "EPP 0x"), *p = e ? strstr(e, "(") : 0, *q = p ? strstr(p, ")") : 0;
			if (e && p && q && !DBG) {             /* 2.8.5: "Balanced power" */
				snprintf(b, n, "%.*s", (int)(q - p - 1), p + 1);
				if (b[0] >= 'a' && b[0] <= 'z')
					b[0] = (char)(b[0] - 32);
			} else if (e && p && q)
				snprintf(b, n, "%.4s" MID "%.*s", e + 4, (int)(q - p - 1), p + 1);
			else if (gR.cpu_hwp[0] && DBG)           /* lay3: the driver's own text is Debug's; a dash elsewhere */
				snprintf(b, n, "%s", gR.cpu_hwp);
			break;
		}
		case V_HIBTEST: hiberRead(); snprintf(b, n, "%s", htWord()); break;
		case V_HIBER:
			hiberRead();
			if (!DBG && !strncmp(gHib, "Off", 3)) snprintf(b, n, "Off (sleep only)");
			else if (!DBG && !strncmp(gHib, "Mode 25", 7)) snprintf(b, n, "Set, but only sleeps");   /* lay3: gHib stays (powRefresh reads it) */
			else if (!DBG && !strncmp(gHib, "Not on", 6)) snprintf(b, n, "Not on battery");
			else snprintf(b, n, "%s", gHib[0] ? gHib : DASH);
			break;
		case V_BLVL:
			if (gR.ec_ok) snprintf(b, n, "%d of 9", gR.ec[0x51]);
			break;
		case V_L_POWER: powerLight(b, n); break;
		case V_L_CHARGE: chargeLight(b, n); break;
		case V_L_DISK: snprintf(b, n, "Disk activity"); break;
		case V_L_BT: snprintf(b, n, "%s", na(gR.bt) ? "With the Bluetooth radio" : gR.bt ? "On" MID "radio on" : "Off" MID "radio off"); break;
		case V_S_MODEL: snprintf(b, n, "%s", gSys.model[0] ? gSys.model : DASH); break;
		case V_S_CPU:
			if (gSys.cpu[0] && gSys.cores && gSys.ncpu > gSys.cores && DBG)
				snprintf(b, n, "%s" MID "%dC / %dT", gSys.cpu, gSys.cores, gSys.ncpu);
			else if (gSys.cpu[0] && gSys.cores && gSys.ncpu > gSys.cores)   /* lay3 */
				snprintf(b, n, "%s" MID "%d cores", gSys.cpu, gSys.cores);
			else if (gSys.cpu[0]) snprintf(b, n, "%s" MID "%d cores", gSys.cpu, gSys.ncpu ? gSys.ncpu : 2);
			break;
		case V_S_SIG: if (gSys.cpusig[0]) snprintf(b, n, "%s", gSys.cpusig); break;
		case V_S_MICRO: if (gSys.microcode) snprintf(b, n, "0x%x", gSys.microcode); break;
		case V_S_BUS:
			if (gSys.l2_kb && gSys.l3_kb)                  /* XPS: per-core L2, shared L3 */
				snprintf(b, n, "%d KB L2" MID "%d MB L3", gSys.l2_kb, gSys.l3_kb >> 10);
			else if (gSys.l2_kb)
				snprintf(b, n, "%d KB L2", gSys.l2_kb);
			break;
		case V_S_MEM: if (gSys.mem_bytes > 0) mon_bytes(gSys.mem_bytes, b, n); break;
		case V_S_GPU:
			if (gSys.gpu[0] && gSys.vram_mb) snprintf(b, n, "%s" MID "%d MB", gSys.gpu, gSys.vram_mb);
			else if (gSys.gpu[0]) snprintf(b, n, "%s", gSys.gpu);
			break;
		case V_S_OS:
			mon_os_line(&gSys, a, sizeof(a));
			{ char *m = strstr(a, MID); if (m) *m = 0; }
			snprintf(b, n, "%s", a);
			break;
		case V_S_KERNEL: if (gSys.kernel[0]) snprintf(b, n, "%s", gSys.kernel); break;
		case V_S_BOOTARGS: snprintf(b, n, "%s", gSys.bootargs[0] ? gSys.bootargs : "None"); break;
		case V_S_OC:
			mon_efi_line(&gSys, a, sizeof(a));
			{ char *m = strstr(a, MID); if (m) *m = 0; }
			snprintf(b, n, "%s", a);
			break;
		case V_S_CFG: snprintf(b, n, "%s", gSys.cfg[0] ? gSys.cfg : DASH); break;
		case V_S_SMC: snprintf(b, n, "%s", gSys.smc[0] ? gSys.smc : gSys.smc_loaded ? "before 1.5.4" : "Not loaded"); break;
		case V_S_UP: mon_duration(gX.uptime_s, b, n); break;
		case V_S_LOAD:
			if (!na(gX.load100[0]))
				snprintf(b, n, "%d.%02d" MID "%d.%02d" MID "%d.%02d", gX.load100[0] / 100, gX.load100[0] % 100,
						 gX.load100[1] / 100, gX.load100[1] % 100, gX.load100[2] / 100, gX.load100[2] % 100);
			break;
		case V_S_DISK:
			if (gX.disk_total > 0) { mon_bytes(gX.disk_free, a, sizeof(a)); snprintf(b, n, "%s free", a); }
			break;
		case V_S_ECT:
			if (gR.ec_ok) snprintf(b, n, "%d" DEG MID "%d" DEG MID "%d" DEG, gR.ec[0x58], gR.ec[0x59], gR.ec[0x54]);
			else deg(gR.ec_t, b, n);
			break;
		case V_S_ECFLAGS:
			if (gR.ec_ok) snprintf(b, n, "40:%02x  43:%02x  4C:%02x  60:%02x", gR.ec[0x40], gR.ec[0x43], gR.ec[0x4C], gR.ec[0x60]);
			break;
		case V_S_ECMISC:
			if (gR.ec_ok) snprintf(b, n, "Level %d" MID "%d %%", gR.ec[0x51], gR.ec[0x77]);
			break;
		case V_S_GATES:
			if (gR.gates[0]) {
				int w = strstr(gR.gates, "WiFi button on") != 0, t = strstr(gR.gates, "BT button on") != 0;
				snprintf(b, n, "WiFi %s" MID "Bluetooth %s", w ? "armed" : "ignored", t ? "armed" : "ignored");
			}
			break;
		default: break;
	}
	(void)d;
}

static void headerLines(void) {
	char line[220];
	if (gPreview) {                                /* pv1 */
		snprintf(line, sizeof(line), "%s" MID "Preview", pvM()->menu);
		setStr(gNameLine, "setStringValue:", line);
	} else
		setStr(gNameLine, "setStringValue:", mon_lap_name(gSys.lap));
	mon_hw_line(&gSys, line, sizeof(line));
	setStr(gHwLine, "setStringValue:", line);
	mon_os_line(&gSys, line, sizeof(line));
	setStr(gOsLine, "setStringValue:", line);
	mon_efi_line(&gSys, line, sizeof(line));
	setStr(gEfiLine, "setStringValue:", line);
	setStr(gEfiLine, "setToolTip:", line);
}

/* what a row means, for its tool tip */
static const char *valHelp(int v) {
	switch (v) {
		case V_CORE0: case V_CORE1:                    /* tip3: one row for the whole processor on the XPS */
			return SIMPLE ? "How busy the processor is." : "How busy the processor is, and the temperature of its hottest core.";
		case V_TURBO: return "Turbo Boost: the processor runs faster than its normal speed while it is busy.";
		case V_MULT: return "Clock multiplier and bus speed; multiplier x bus = the core\xE2\x80\x99" "s clock.";
		case V_VOLT: return "Voltage the processor is asking for at its current speed.";
		case V_THROT: return "Whether the processor has slowed itself because it got too hot since start.";
		case V_PLIMIT: return "A speed limit macOS has put on the processor (for heat or battery). None means full speed is allowed.";
		case V_CPUT: return DBG ? "Hottest core now, and the temperature at which the processor starts to slow itself." :
			"How hot the processor is. It slows itself down before it gets too hot.";
		case V_MEMUSED: return "Memory in use out of the memory installed.";
		case V_MEM1: return "Wired: memory the system cannot move. Active: memory in use by open applications.";
		case V_MEM2: return "Inactive: recently used, kept in case it is needed again. Free: not used at all.";
		case V_SWAP: return "How much macOS has moved from memory to the drive because memory ran short.";
		case V_GPULOAD: return "How busy the graphics chip is.";
		case V_VRAM: return "Video memory in use out of the memory the graphics chip has.";
		case V_GPUT: return "Temperature of the graphics chip.";
		case V_GPUCLK: return "Speed of the graphics chip: core, shader and memory clocks. They rise under load and drop on battery.";
		case V_T_CORES: return DBG ? "Temperature of each processor core." :
			"The processor\xE2\x80\x99" "s temperature: its hottest core, then the chip as a whole.";
		case V_T_PROX: return "Processor temperature as the laptop\xE2\x80\x99" "s own controller measures it (it sets the fan from this).";
		case V_T_GPU: return "Graphics chip temperature: its own sensor, and the controller\xE2\x80\x99" "s reading.";
		case V_T_MISC: return "How warm it is inside the laptop, then how warm its memory is.";
		case V_FAN: return "How fast the fans turn. On Automatic the laptop sets this from its temperatures.";
		case V_FANEC: return "The fan level (0 - 4) the controller has chosen and the temperature it chose it from.";
		case V_FANWIN: return "The speed range of the current fan level.";
		case V_BATCHG: return "How full the battery is.";
		case V_BATSTATE: return "Charging, running on battery or full, with the time left when macOS has an estimate.";
		case V_BATHEALTH: return "How much the battery still holds compared with new, and how many full charges it has been through.";
		case V_BATCAP: return "Charge now, charge when full, and the design capacity.";
		case V_BATPOW: return "Battery voltage and the power flowing out of it (negative) or into it.";
		case V_BATTEMP: return "Battery temperature.";
		case V_BATPACK: return "Who made the battery pack.";
		case V_BATADP: return !DBG ? "The power adapter. macOS always shows 60 W for it; charging is not affected." :   /* lay3 */
			"The power adapter. Its rating is not passed on to macOS: the 60 W in System Information and "
			"the battery menu is VirtualSMC\xE2\x80\x99" "s fixed stand-in for every adapter. The Dell EC and BIOS read the real "
			"adapter themselves (charging and power limits), so the 60 W changes nothing.";
		case V_BATCELLS: return "Each cell\xE2\x80\x99" "s voltage (SMCBatteryManager).";
		case V_BATSER: return "The pack\xE2\x80\x99" "s serial number and the date it was made.";
		case V_D_FANS: return "Both fans (SMCDellSensors F0Ac / F1Ac) and the level XPSSMC set.";
		case V_D_KBD: return "Keyboard light from the Dell BIOS: level, levels, and the timeouts on battery / adapter (0 = never).";
		case V_D_CHG: return "Charge mode, custom start - stop, and the modes this BIOS offers (bits: Standard, Express, AC, Adaptive, Custom).";
		case V_D_KEYS: return "Fn + PrtScr presses XPSSMC passed on, and wakes since start.";
		case V_D_SMC: return "XPSSMC version, Dell token table size, BIOS settings this pane can change.";
		case V_D_SD: return "The SD card reader right now.";
		case V_D_TB: return "Thunderbolt / Type-C right now.";
		case V_D_CMD: return "What XPSSMC said to the last change made here.";
		case V_PSRC: return "Whether the laptop is running from the power adapter or the battery.";
		case V_LID: return "Whether the lid is open. Closing it puts the laptop to sleep; a key or the power button wakes it.";
		case V_WAKE: return "How the last wake from sleep went.";
		case V_WAKES: return "Times the laptop has woken from sleep since it was started.";
		case V_CPUEPP: {
			static char t[400];
			if (!DBG)                              /* lay3: no driver names or hex outside Debug */
				return "What the processor prefers: speed or battery life. Power use, below, changes it.";
			snprintf(t, sizeof(t), "How eagerly the processor clocks up (Energy Performance Preference, from the EFI\xE2\x80\x99" "s "
				"CPUFriendDataProvider): 0x00 maximum performance to 0xFF most saving. Install XPS EFI > Processor changes it.\n\n%s",
				gR.cpu_hwp[0] ? gR.cpu_hwp : "XPSSMC 1.4.2 or later reads it.");
			return t;
		}
		case V_HIBTEST: return gHtLast[0] ? gHtLast : "Test Hibernation has not been run yet.";
		case V_HIBER: hiberRead(); return gHibTip[0] ? gHibTip : "macOS\xE2\x80\x99" "s sleep settings.";
		case V_SSD: return "Whether the drive\xE2\x80\x99" "s link is allowed to save power while idle.";
		case V_BLVL: return "Backlight level (0 - 9) as the laptop\xE2\x80\x99" "s controller has it.";
		case V_L_POWER: case V_L_CHARGE: case V_L_DISK: case V_L_BT: return "The laptop works this light itself, so it can only be shown here.";
		case V_S_UP: return "Time since the laptop was started.";
		case V_S_LOAD: return "How much work was waiting over the last 1, 5 and 15 minutes. Above 8, the processor is fully busy.";
		case V_S_DISK: return "Space used and free on the startup disk.";
		case V_S_BOOTARGS: return "Options macOS was started with, from the startup files (EFI).";
		case V_S_CFG: return "The settings file (config.plist) this start used.";
		case V_S_OC: return "The boot loader and its build.";
		case V_S_GATES: return "Whether the wireless and Bluetooth buttons on the front are being watched.";
		default: return "";
	}
}

static void audioRefresh(void);
static void xpsRefresh(void);
static void sdRefresh(void);
static void tbRefresh(void);
static void powRefresh(void);
/* UI round 1 (owner: nothing may keep the laptop awake): the 2 s refresh runs only while the pane is shown, its window
   can be seen (not hidden, minimised or covered) and neither the display nor the system sleeps. No power assertion. */
static int gShown, gAsleep, gDispOff, gSysOff, gSessOff;   /* gSessOff: another user is at the screen (ddc1f) */
static double gWokeAt;                             /* ddc1h: the last wake or switch back; screens need a few seconds */
static int gDispStale;                             /* ddc1n (P6): the laptop woke while gDispOff was still set */
static int paneSeen(void) {
	if (gDispOff || gSysOff || gSessOff)
		return 0;
	id w = gMain ? m0(gMain, "window") : 0;
	if (!w)
		return 1;
	if (!((BOOL (*)(id, SEL))objc_msgSend)(w, S("isVisible")) || ((BOOL (*)(id, SEL))objc_msgSend)(w, S("isMiniaturized")))
		return 0;
	if (responds(w, "occlusionState") && !(mGetLong(w, "occlusionState") & 2))   /* NSWindowOcclusionStateVisible */
		return 0;
	return 1;
}
static void timerStop(void);
static id gMbSheet;                               /* readings7f (xps_menubar7f.inc) */
static void awSync(void);
static void mbPaneOpen(id self);
static void htWatch(void);                         /* ddc1h: xps_input.inc */
static void ddcWatch(void);                        /* ddc1: xps_ddc.inc */
static void ddcPaneClose(void);
static void ddcPaneFollow(int pct);
static void refresh(id self, SEL _cmd, id timer) {
	if (timer && !paneSeen()) {                    /* the timer stops; paneWake starts it when the window shows */
		camPrevStop();                             /* pv18 */
		ddcPaneClose();                            /* ddc1: no DDC worker while the pane can't be seen */
		timerStop();
		gAsleep = 1;
		return;
	}
	hdrMeasure();                                  /* ddc1h: the header is measured only in a window */
	tabPending();                                  /* ddc1f: and so do the tabs */
	subPending();                                  /* pv26: sub-pages wait for a window */
	sdRefresh();
	tbRefresh();
	devRefresh(0);                                 /* pv8: plugged-in lists, 3 s apart */
	camPrevWatch();                                /* pv18: the camera preview stops once it can't be seen */
	tchWatch();
	xsetSync();                                    /* ddc1u */
	resKeepTick();                                 /* ddc1s: "Keep this size?" counts down */
	htWatch();                                     /* ddc1h: Test Hibernation's sheet */
	ddcWatch();                                    /* ddc1: the DDC worker runs only while Monitors & TVs is seen */
	if (gNoteAt > 0 && CFAbsoluteTimeGetCurrent() - gNoteAt > 20) {   /* pv4: "Sample rate changed." stayed for minutes */
		gNoteAt = 0;
		noteIdle();
	}
	if (gMbSheet && ((signed char (*)(id, SEL))objc_msgSend)(gMbSheet, S("isVisible")))
		awSync();                                  /* readings7f: Keep Awake's state line while the sheet is open */
	else if (timer)
		mbPaneOpen(self);                          /* readings7f: "Menu Bar Readings…" while the pane is already open */
	char b[220], a[64], c[64];
	pvRead(&gR);                                   /* pv1: a preview's made-up readings */
	pvStatsRead(&gX);
	powRefresh();
	for (int i = 0; i < V_COUNT; i++) {
		if (!gValue[i])
			continue;
		val(i, b, sizeof(b));
		uint32_t hh = 2166136261u;
		for (const char *q = b; *q; q++)
			hh = (hh ^ (uint8_t)*q) * 16777619u;
		int mi = (int)(gU - gUIs);
		if (hh == gValHash[mi][i] && hh != 2166136261u)
			continue;                                  /* unchanged: leave the field and its tool tip alone */
		gValHash[mi][i] = hh;
		setStr(gValue[i], "setStringValue:", b);
		{
			char tip[420];
			const char *hp = valHelp(i);
			if (hp[0])
				snprintf(tip, sizeof(tip), "%s\n\nNow: %s", hp, b);
			else
				snprintf(tip, sizeof(tip), "%s", b);
			setStr(gValue[i], "setToolTip:", tip);
			if (gNameL[mi][i] && hp[0])
				setStr(gNameL[mi][i], "setToolTip:", hp);
		}
	}
	/* bars and graphs */
	int core[2], sum = 0, cnt = 0;
	for (int k = 0; k < 2; k++) {
		core[k] = k < gX.ncpu ? gX.cpu_pct[k] : MON_NA;
		if (na(core[k]) && !na(gR.cpu_busy_pm[k]))
			core[k] = (gR.cpu_busy_pm[k] + 5) / 10;
		setBar(B_CORE0 + k, core[k]);
	}
	for (int k = 0; k < gX.ncpu && k < MON_MAXCPU; k++)
		if (!na(gX.cpu_pct[k])) { sum += gX.cpu_pct[k]; cnt++; }
	int cpuAvg = cnt ? sum / cnt : (!na(core[0]) && !na(core[1])) ? (core[0] + core[1]) / 2 : MON_NA;
	setBar(B_CORE0, cpuAvg);                       /* XPS: one bar for all threads */
	graphPush(G_CPU, cpuAvg, MON_NA);
	int memPct = gX.mem_total > 0 ? (int)((gX.mem_used > 0 ? gX.mem_used : gX.mem_wired + gX.mem_active) * 100 / gX.mem_total) : MON_NA;
	setBar(B_MEM, memPct);
	setBar(B_GPU, gX.gpu_pct);
	graphPush(G_GPU, gX.gpu_pct, MON_NA);
	setBar(B_VRAM, gX.vram_used >= 0 && gX.vram_used + gX.vram_free > 0 ? (int)(gX.vram_used * 100 / (gX.vram_used + gX.vram_free)) : MON_NA);
	{
		int ct = na(gR.cpu_t[0]) ? gR.cpu_t[1] : na(gR.cpu_t[1]) ? gR.cpu_t[0] : gR.cpu_t[0] > gR.cpu_t[1] ? gR.cpu_t[0] : gR.cpu_t[1];
		graphPush(G_TEMP, ct, gR.gpu_t);               /* degrees C on the 0-100 scale */
	}
	{
		int max = 6000;                            /* XPS 9550 fans top out near 6000 rpm */
		int f = na(gR.fan_rpm) ? gR.fan2_rpm : na(gR.fan2_rpm) ? gR.fan_rpm : gR.fan_rpm > gR.fan2_rpm ? gR.fan_rpm : gR.fan2_rpm;
		setBar(B_FAN, na(f) ? MON_NA : f * 100 / max);
	}
	setBar(B_BAT, gR.bat_present && !na(gR.bat_cur) && !na(gR.bat_max) && gR.bat_max > 0 ? gR.bat_cur * 100 / gR.bat_max : MON_NA);
	setBar(B_DISK, gX.disk_total > 0 ? (int)((gX.disk_total - gX.disk_free) * 100 / gX.disk_total) : MON_NA);
	/* header status line */
	mon_duration(gX.uptime_s, a, sizeof(a));
	mon_bytes(gX.mem_used > 0 ? gX.mem_used : gX.mem_wired + gX.mem_active, c, sizeof(c));
	if (na(cpuAvg)) snprintf(b, sizeof(b), "Up %s" MID "%s memory in use", a, c);
	else snprintf(b, sizeof(b), "Up %s" MID "processor %d %%" MID "%s memory in use", a, cpuAvg, c);
	setStr(gStatLine, "setStringValue:", b);
	/* network */
	for (int s = 0; s < NET_SLOTS; s++) {
		int have = s < gX.nnet;
		mBool(gNetBox[s], "setHidden:", !have);
		if (!have)
			continue;
		MonNet *nw = &gX.net[s];
		snprintf(b, sizeof(b), "%s (%s)", nw->wifi ? "Wi-Fi" : "Ethernet", nw->name);
		setStr(gNetTitle[s], "setStringValue:", b);
		if (gNetPic[s] && gNetPicK[s] != (nw->wifi != 0)) {   /* review F1: a Wi-Fi-only laptop's first slot */
			id im = xsymImage(nw->wifi ? "Wi-Fi" : "Ethernet", 13.0);
			if (im) {
				mBool(im, "setTemplate:", 1);
				m1(gNetPic[s], "setImage:", im);
				m0(im, "release");
			}
			gNetPicK[s] = nw->wifi != 0;
		}
		int mbit = nw->wifi && !gPreview ? wfMbit(nw) : nw->mbit;      /* wfr1: the Wi-Fi driver's own figure stays at 54 */
		int gb = mbit >= 1000 ? (mbit + 50) / 100 : 0;                /* in tenths of a Gbit/s, as the menu bar app shows it */
		if (nw->link == 1 && gb && gb % 10) snprintf(b, sizeof(b), "Connected" MID "%d.%d Gbit/s", gb / 10, gb % 10);
		else if (nw->link == 1 && gb) snprintf(b, sizeof(b), "Connected" MID "%d Gbit/s", gb / 10);
		else if (nw->link == 1 && mbit > 0) snprintf(b, sizeof(b), "Connected" MID "%d Mbit/s", mbit);
		else if (nw->link == 1) snprintf(b, sizeof(b), "Connected");
		else if (nw->link == 0) snprintf(b, sizeof(b), "%s", nw->wifi ? (gR.wlan == 0 ? "Radio off" : "Not connected") : "Cable unplugged");
		else snprintf(b, sizeof(b), "%s", nw->ip[0] ? "Connected" : DASH);
		setStr(gNetV[s][N_STATUS], "setStringValue:", b);
		setStr(gNetV[s][N_IP], "setStringValue:", nw->ip[0] ? nw->ip : DASH);
		setStr(gNetV[s][N_MAC], "setStringValue:", nw->mac);
		mon_rate(nw->rx_rate, b, sizeof(b));
		setStr(gNetV[s][N_RX], "setStringValue:", b);
		mon_rate(nw->tx_rate, b, sizeof(b));
		setStr(gNetV[s][N_TX], "setStringValue:", b);
		mon_bytes((long long)nw->rx, a, sizeof(a));
		mon_bytes((long long)nw->tx, c, sizeof(c));
		snprintf(b, sizeof(b), "%s" MID "%s", a, c);
		setStr(gNetV[s][N_TOTAL], "setStringValue:", b);
	}
	setStr(gBtWake, "setStringValue:", gR.bt_wake[0] ? gR.bt_wake : gR.have_smc ? "" : "Needs XPSSMC.");
	setStr(gBtWake, "setToolTip:", gR.bt_wake);
	/* controls */
	int canFan = !na(gR.lvl_rpm[0][0]) && !na(gR.fan_menu);
	for (int l = 0; l <= 4; l++) {
		mon_fan_label(&gR, l, b, sizeof(b));
		setStr(mIdx(gPopup, "itemAtIndex:", l), "setTitle:", b);
	}
	mBool(gPopup, "setEnabled:", canFan);
	if (canFan && gR.fan_menu >= 0 && gR.fan_menu <= 4)
		mLong(gPopup, "selectItemAtIndex:", gR.fan_menu);
	int st[2] = {gR.wlan, gR.bt};
	for (int d = 0; d < 2; d++) {
		setStr(gRadioState[d], "setStringValue:", na(st[d]) ? DASH : st[d] ? "On" : "Off");
		setStr(gToggle[d], "setTitle:", st[d] == 1 ? "Turn Off" : "Turn On");
		mLong(gToggle[d], "setTag:", st[d] == 1 ? MON_RADIO_OFF : MON_RADIO_ON);
		mBool(gToggle[d], "setEnabled:", gR.have_smc && !na(st[d]));
		mBool(gRestart[d], "setEnabled:", gR.have_smc);
	}
	int canLed = !na(gR.led_mode);
	mBool(gLedPopup, "setEnabled:", canLed);
	if (canLed && gR.led_mode >= MON_LED_AUTO && gR.led_mode <= MON_LED_OFF)
		mLong(gLedPopup, "selectItemAtIndex:", gR.led_mode);
	setStr(gLedPopup, "setToolTip:", gR.led[0] ? gR.led : canLed ? "" : "Needs XPSSMC 1.5.4 (EFI of 14 Nov 20:00 or later).");
	int canPin = !na(gR.led_user);
	mBool(gPinPopup, "setEnabled:", canPin);
	for (int i = 0; i < MON_LED_GPIO_ITEMS; i++) {
		mon_led_gpio_label(i, gR.led_gpio, b, sizeof(b));
		setStr(mIdx(gPinPopup, "itemAtIndex:", i), "setTitle:", b);
	}
	if (canPin)
		mLong(gPinPopup, "selectItemAtIndex:", mon_led_gpio_index(gR.led_user));
	setStr(gLedStatus, "setStringValue:", gR.led[0] ? gR.led : canPin ? "" : "Light pin needs XPSSMC 1.5.5.");
	setStr(gLedStatus, "setToolTip:", gR.led);
	int canKbd = !na(gR.kbd_leds);
	for (int i = 0; i < 2; i++) {
		mBool(gKbdPopup[i], "setEnabled:", canKbd);
		if (canKbd)
			mLong(gKbdPopup[i], "selectItemAtIndex:", (gR.kbd_leds & mGetLong(gKbdPopup[i], "tag")) ? 0 : 1);
		setStr(gKbdPopup[i], "setToolTip:", canKbd ? "" :
			"The keyboard driver this laptop uses can\xE2\x80\x99t switch these lights.");
	}
	int allOff = (canLed || canKbd) && (!canLed || gR.led_mode == MON_LED_OFF) && (!canKbd || gR.kbd_leds == 0);
	mBool(gAllLights, "setEnabled:", canLed || canKbd);
	setStr(gAllLights, "setTitle:", allOff ? "Turn Back On" : "Turn All Off");
	mLong(gAllLights, "setTag:", !allOff);
	mBool(gBright, "setEnabled:", !na(gR.bright));
	mBool(gDispBright[gU - gUIs], "setEnabled:", !na(gR.bright));   /* pv9 */
	if (!na(gR.bright) && CFAbsoluteTimeGetCurrent() >= gBrightHold) {
		mDouble(gBright, "setDoubleValue:", (double)gR.bright);
		mDouble(gDispBright[gU - gUIs], "setDoubleValue:", (double)gR.bright);
		gBrightSent = gR.bright;
	}
	mLong(gOsd, "setState:", mon_pref_get_int("ShowOSD", 0, 1, 1));
	if (gU->iconPop) {
		int ic = mon_pref_get_int("MenuIcon", 0, 5, 0);
		if (mGetLong(gU->iconPop, "indexOfSelectedItem") != ic)
			mLong(gU->iconPop, "selectItemAtIndex:", ic);
	}
	audioRefresh();
	xpsRefresh();
	if (!gR.have_smc)
		note(!DBG ? "The XPSSMC driver is not running, so a few readings are missing. Install XPS EFI (System tab) adds it." :
			 "XPSSMC.kext is not loaded: everything here works without it except the SD reader\xE2\x80\x99" "s sleep / wake check "
			 "and the wake count (install the XPSSMC EFI to add it).");
}

/* ---- Sound tab ---- */
static id slider(id view, NSRect r, double lo, double hi, const char *action, long tag, int small) {
	id sl = keep(mRect(m0(C("NSSlider"), "alloc"), "initWithFrame:", r));
	if (small)
		mLong(m0(sl, "cell"), "setControlSize:", 1);
	mDouble(sl, "setMinValue:", lo);
	mDouble(sl, "setMaxValue:", hi);
	mBool(sl, "setContinuous:", 1);
	m1(sl, "setTarget:", gSelf);
	mSel(sl, "setAction:", S(action));
	mLong(sl, "setTag:", tag);
	mBool(sl, "setEnabled:", 0);
	m1(view, "addSubview:", sl);
	m0(sl, "release");
	return sl;
}
/* UI round 2 (owner, 10 Dec): one on / off setting is a
   native switch (ui_switch.h: NSSwitch on 10.15+, a check box before), its label on the left in the pane's row font and
   the switch at the right end of the row. row is the whole line the setting may use. The action gets the switch as
   its sender; -state / -setState: work the same on both kinds. */
static id toggle(id view, NSRect row, const char *title, const char *action, long tag) {
	id t = uiToggle(view, row, title, gSelf, S(action), 0);
	if (!t)
		return 0;
	keep(t);
	mLong(t, "setTag:", tag);
	m1(uiToggleLabel(t), "setFont:", mFloat(C("NSFont"), "systemFontOfSize:", 12.0));
	uiToggleSetTitle(t, title);                    /* measured again in that font */
	return t;
}
/* pop-up p shows names[0..n) with sel chosen; the items are replaced only when the list changed. NSPopUpButton keeps
   titles unique (adding an existing title moves it), so a repeated name gets its position appended. */
static void fillPopup(id p, int slot, const char *names, size_t stride, int n, int sel) {
	char sig[420], t[80];
	size_t o = 0;
	if (!p)
		return;
	sig[0] = 0;
	for (int i = 0; i < n && o + 70 < sizeof(sig); i++)
		o += (size_t)snprintf(sig + o, sizeof(sig) - o, "%s\n", names + (size_t)i * stride);
	if (strcmp(sig, gSig[slot]) || mGetLong(p, "numberOfItems") != (n ? n : 1)) {
		snprintf(gSig[slot], sizeof(gSig[slot]), "%s", sig);
		m0(p, "removeAllItems");
		for (int i = 0; i < n; i++) {
			const char *nm = names + (size_t)i * stride;
			int dup = 0;
			for (int k = 0; k < i; k++)
				dup |= !strcmp(nm, names + (size_t)k * stride);
			if (dup)
				snprintf(t, sizeof(t), "%.60s (%d)", nm, i + 1);
			else
				snprintf(t, sizeof(t), "%.70s", nm);
			setStr(p, "addItemWithTitle:", t);
		}
		if (!n)
			setStr(p, "addItemWithTitle:", DASH);
	}
	if (n && sel >= 0 && sel < n)
		mLong(p, "selectItemAtIndex:", sel);
}
static void hide(id o, int h) { if (o) mBool(o, "setHidden:", h ? 1 : 0); }
#include "xps_combojack.inc"            /* xps-cj1: Sound > Headphone Jack + Headset Buttons */

static void audioRefresh(void) {
	char t[200];
	if ((!gU->aDev[0] && !gU->aVol[0]) || CFAbsoluteTimeGetCurrent() < gAudHold)
		return;
	aud_read(&gA);
	if (gU->vhChan)
		vh_read(&gVh);
	for (int side = 0; side < 2; side++) {
		AudSide *a = side ? &gA.in : &gA.out;
		fillPopup(gU->aDev[side], side, a->devName[0], sizeof(a->devName[0]), a->ndev, a->cur);
		mBool(gU->aDev[side], "setEnabled:", a->ndev > 0);
		fillPopup(gU->aSrc[side], 2 + side, a->srcName[0], sizeof(a->srcName[0]), a->nsrc, a->curSrc);
		mBool(gU->aSrc[side], "setEnabled:", a->srcSettable);
		mDouble(gU->aVol[side], "setDoubleValue:", a->hasVol ? (double)a->vol : 0.0);
		mBool(gU->aVol[side], "setEnabled:", a->hasVol && a->volSettable);
		if (!a->hasVol)
			snprintf(t, sizeof(t), DASH);
		else if (a->hasDb && DBG)                  /* lay3: decibels are Debug's */
			snprintf(t, sizeof(t), "%d %%" MID "%.0f dB", a->vol, a->db);
		else
			snprintf(t, sizeof(t), "%d %%", a->vol);
		setStr(gU->aVolTxt[side], "setStringValue:", t);
		mLong(gU->aMute[side], "setState:", a->mute);
		uiToggleEnable(gU->aMute[side], a->hasMute);
		{
			char rn[AUD_MAXRATE][24];
			int sel = -1;
			for (int i = 0; i < a->nrate; i++) {
				snprintf(rn[i], sizeof(rn[i]), a->rate[i] % 1000 ? "%.1f kHz" : "%.0f kHz", a->rate[i] / 1000.0);
				if (a->rate[i] == a->curRate)
					sel = i;
			}
			if (!a->nrate && a->curRate) {
				snprintf(rn[0], sizeof(rn[0]), a->curRate % 1000 ? "%.1f kHz" : "%.0f kHz", a->curRate / 1000.0);
				fillPopup(gU->aRate[side], 4 + side, rn[0], sizeof(rn[0]), 1, 0);
			} else
				fillPopup(gU->aRate[side], 4 + side, rn[0], sizeof(rn[0]), a->nrate, sel);
			mBool(gU->aRate[side], "setEnabled:", a->rateSettable);
		}
	}
	mDouble(gU->aBal, "setDoubleValue:", gA.out.hasBal ? (double)gA.out.bal : 0.0);
	mBool(gU->aBal, "setEnabled:", gA.out.hasBal);
	mLong(gU->aThru, "setState:", gA.in.thru);
	uiToggleEnable(gU->aThru, gA.in.hasThru);
	setStr(gU->aDriver, "setStringValue:", gA.applehda && gA.voodoohda ? "AppleHDA + VoodooHDA" : gA.applehda ? "AppleHDA (Apple, native)" :
		gA.voodoohda ? "VoodooHDA" : gA.out.ndev ? "other" : "none loaded");
	/* UI round 2 (owner, 10 Dec): no subwoofer on the XPS 15 9550 - nothing here asks the sound chip about one */
	if (!gU->vhChan)                               /* Simple view: volume and mute only */
		return;
	/* VoodooHDA's own mixer */
	int on = gVh.present && gVh.nch > 0;
	if (gVhCh >= gVh.nch)
		gVhCh = 0;
	int cjOn = cjRefresh(on);                      /* xps-cj1: jack cards replace the one-line note */
	hide(gU->vhNote, on || cjOn || !DBG);          /* lay3: the note says nothing to act on */
	hide(gU->vhBox, !on);
	hide(gU->vhChan, !on);
	hide(gU->vhNoise, !on); hide(gU->vhNoiseTxt, !on); hide(gU->vhBase, !on); hide(gU->vhBaseTxt, !on);
	uiToggleHide(gU->vhVec, !on || !DBG); uiToggleHide(gU->vhSt, !on);   /* lay3: built in every view (vhMath reads it), shown in Debug */
	for (int i = 0; i < 5; i++)
		hide(gU->vhFixed[i], !on);
	if (!on)
		setStr(gU->vhNote, "setStringValue:", !DBG ? (gA.applehda ?   /* lay2: no driver names outside Debug */
			"macOS\xE2\x80\x99" "s own sound driver is in use; the controls above work on the device chosen in each column." : "") :
			gA.applehda ?
			"macOS\xE2\x80\x99" "s own sound driver (AppleHDA with AppleALC) is in use; the controls above work on the device chosen "
			"in each column." :
			"No VoodooHDA: its extra mixer has nothing to show.");
	int rows = 0;
	if (on) {
		char cn[VH_MAXCH][44];
		for (int i = 0; i < gVh.nch; i++)
			snprintf(cn[i], sizeof(cn[i]), "%d: %.36s", i + 1, gVh.chName[i][0] ? gVh.chName[i] : "Channel");
		fillPopup(gU->vhChan, 6, cn[0], sizeof(cn[0]), gVh.nch, gVhCh);
		for (int k = 0; k < VH_MIX && rows < VH_ROWS; k++) {
			int idx = k == 0 ? VH_MIX - 1 : k - 1;       /* master (last entry) first */
			if (!gVh.mix[gVhCh][idx].enabled)
				continue;
			gVhMap[rows] = idx;
			const char *nm = gVh.mix[gVhCh][idx].name;
			setStr(gU->vhName[rows], "setStringValue:", nm[0] ? vh_mixer_title(nm) : gVh.mix[gVhCh][idx].id == 0 ? "Master" : "Control");
			mDouble(gU->vhSl[rows], "setDoubleValue:", (double)gVh.mix[gVhCh][idx].value);
			mBool(gU->vhSl[rows], "setEnabled:", 1);
			snprintf(t, sizeof(t), "%d", gVh.mix[gVhCh][idx].value);
			setStr(gU->vhTxt[rows], "setStringValue:", t);
			rows++;
		}
		mDouble(gU->vhNoise, "setDoubleValue:", (double)gVh.noise[gVhCh]);
		mBool(gU->vhNoise, "setEnabled:", 1);
		snprintf(t, sizeof(t), "%d", gVh.noise[gVhCh]);
		setStr(gU->vhNoiseTxt, "setStringValue:", t);
		mDouble(gU->vhBase, "setDoubleValue:", (double)gVh.base[gVhCh]);
		mBool(gU->vhBase, "setEnabled:", 1);
		snprintf(t, sizeof(t), "%d", gVh.base[gVhCh]);
		setStr(gU->vhBaseTxt, "setStringValue:", t);
		mLong(gU->vhVec, "setState:", gVh.vectorize[gVhCh]);
		mLong(gU->vhSt, "setState:", gVh.stereo[gVhCh]);
	}
	for (int i = 0; i < VH_ROWS; i++) {
		hide(gU->vhName[i], i >= rows);
		hide(gU->vhSl[i], i >= rows);
		hide(gU->vhTxt[i], i >= rows);
	}
}

static int openWith(const char *path, const char *app);
static long long hdefLayout(void);                 /* pv28: xps_devices.inc */
static id gSpkBass[3];
static int cjBassRest(void);                     /* jackrest2: xps_combojack.inc */
static id gSpkNote[3];
static void spkBass(id self, SEL _cmd, id sender) {
	char cur[32];
	if (xsetIs("bass", cur, sizeof(cur))) {        /* ddc1u: changed right here */
		xsetGo("bass", mGetLong(sender, "state") ? "on" : "off");   /* sel-ok: toggle(): NSSwitch (10.15) or NSButton (10.0) */
		return;
	}
	int now = hdefLayout() == 99;
	for (int i = 0; i < 3; i++)                    /* the switch shows what the startup files do until a restart */
		if (gSpkBass[i])
			mLong(gSpkBass[i], "setState:", now);
	static const char app[] = "/Applications/Install XPS EFI.app";
	if (access(app, 0) != 0)
		note("Install XPS EFI is not in Applications yet. Open it from the Extras folder on the XPS disk image.");
	else if (!openWith(app, 0))
		note("Install XPS EFI could not be opened.");
	else
		note(now ? "Install XPS EFI opened: under Sound, turn Fuller bass off, install, then restart." :
			"Install XPS EFI opened: under Sound, turn Fuller bass on, install, then restart.");
}
static void musicT(id self, SEL _cmd, id sender) {
	xsetGo("music", mGetLong(sender, "state") ? "on" : "off");   /* sel-ok: toggle(): NSSwitch (10.15) or NSButton (10.0) */
}
static void tabSound(id v) {
	static const char *one[1] = {DASH};
	static const char *title[2] = {"Output", "Input"};
	static const char *srcName[2] = {"Port", "Source"};
	static const char *volName[2] = {"Volume", "Gain"};
	/* tip1: one tool tip per control, [0] Output, [1] Input; a pop-up or slider row's label gets the same text */
	static const char *devTip[2] = {"Where sound plays: the built-in speakers, headphones or another device.",
		"Which microphone or other input the laptop listens to."};
	static const char *srcTip[2] = {"Which socket of the chosen device plays, for example speakers or headphones.",
		"Which socket of the chosen device is recorded, for example the built-in microphone."};
	static const char *volTip[2] = {"How loud the chosen device plays.",
		"How strongly the chosen input picks up sound. Lower it if recordings distort."};
	static const char *muteTip[2] = {"Silences this output without changing its volume.",
		"Stops this input picking up sound, without changing its gain."};
	static const char balTip[] = "Moves the sound towards the left or the right speaker. The middle is even.";
	static const char rateTip[] = "The quality the device runs at. Leave it unless an app asks for another rate.";
	CGFloat yEnd = 0;
	for (int side = 0; side < 2; side++) {
		CGFloat x = side ? COL_R : COL_L;
		CGFloat y = section(v, x, 6, title[side], side ? MON_ICON_RADIO : MON_ICON_RADIO);
		setStr(label(v, R(x - 2, y + 4, 104, 17), "Device", 12.0, 0, grey(0.42), 0), "setToolTip:", devTip[side]);   /* as popupRow */
		gU->aDev[side] = popup(v, R(x + 104, y, COL_W - 102, 24), one, 1, "audDev:", side);
		setStr(gU->aDev[side], "setToolTip:", devTip[side]);
		y += 26;
		setStr(label(v, R(x - 2, y + 4, 104, 17), srcName[side], 12.0, 0, grey(0.42), 0), "setToolTip:", srcTip[side]);
		gU->aSrc[side] = popup(v, R(x + 104, y, COL_W - 102, 24), one, 1, "audSrc:", side);
		setStr(gU->aSrc[side], "setToolTip:", srcTip[side]);
		y += 26;
		setStr(label(v, R(x - 2, y + 4, 60, 17), volName[side], 12.0, 0, grey(0.42), 0), "setToolTip:", volTip[side]);
		gU->aVol[side] = slider(v, R(x + 58, y + 1, COL_W - 58 - 86, 21), 0.0, 100.0, "audVol:", side, 0);
		setStr(gU->aVol[side], "setToolTip:", volTip[side]);
		gU->aVolTxt[side] = keep(label(v, R(x + COL_W - 86, y + 4, 88, 17), DASH, 11.0, 0, grey(0.0), 1));
		y += 26;
		if (side == 0) {
			setStr(label(v, R(x - 2, y + 4, 60, 17), "Balance", 12.0, 0, grey(0.42), 0), "setToolTip:", balTip);
			label(v, R(x + 58, y + 5, 12, 14), "L", 10.0, 0, grey(0.50), 0);
			gU->aBal = slider(v, R(x + 72, y + 1, COL_W - 72 - 16, 21), -100.0, 100.0, "audBal:", 0, 0);
			setStr(gU->aBal, "setToolTip:", balTip);
			uiCtlNeutral(gU->aBal, 0.0);              /* tahoe1: 26 fills from the centre */
			mLong(gU->aBal, "setNumberOfTickMarks:", 3);
			label(v, R(x + COL_W - 12, y + 5, 14, 14), "R", 10.0, 0, grey(0.50), 0);
		} else {
			gU->aThru = toggle(v, R(x - 2, y + 2, COL_W + 1, 22), "Play the input through the output", "audThru:", 0);
			uiToggleTip(gU->aThru, "Lets you hear the microphone or line-in live through the speakers or headphones.");
		}
		y += 26;
		/* UI round 2 (owner, 10 Dec): no Subwoofer switch or level - the XPS 15 9550 has no separate subwoofer */
		if (DBG) {
			rowAt(v, x, y + 4, "Sound driver", &gU->aDriver, 90);
			setStr(gU->aDriver, "setToolTip:", "Which sound driver is loaded: AppleHDA, VoodooHDA or both.");   /* tip1: not per device */
		} else
			label(v, R(x - 2, y + 4, COL_W, 17), side ? "Source and gain apply to the device chosen above." :
				"Port and volume apply to the device chosen above.", 10.0, 0, grey(0.50), 0);
		y += 26;
		gU->aMute[side] = toggle(v, R(x - 2, y + 2, COL_W + 1, 22), "Mute", "audMute:", side);   /* pv4 (X26): one setting a row */
		uiToggleTip(gU->aMute[side], muteTip[side]);
		y += 28;
		if (DBG) {                                 /* lay3: Debug only; audioRefresh skips a nil pop-up */
			setStr(label(v, R(x - 2, y + 4, 104, 17), "Sample rate", 12.0, 0, grey(0.42), 0), "setToolTip:", rateTip);
			gU->aRate[side] = popup(v, R(x + 104, y, COL_W - 102, 24), one, 1, "audRate:", side);
			setStr(gU->aRate[side], "setToolTip:", rateTip);
			y += 30;
		}
		if (side == 0) {                           /* pv28 (spkbass1, owner 17 Dec): AppleALC layout 99 = 16 + gentler speaker EQ */
			id t = toggle(v, R(x - 2, y + 2, COL_W + 1, 22), "Fuller bass on the built-in speakers", "spkBass:", 0);
			if (t) {
				char cur[32];
				mLong(t, "setState:", hdefLayout() == 99);
				uiToggleTip(t, xsetIs("bass", cur, sizeof(cur)) ?   /* tip1: xsetSync's words (xps_input.inc), which replace this */
					"Gives the built-in speakers a fuller sound. Asks for your password; restart to hear it." :
					"Opens Install XPS EFI, where the fuller speaker sound is turned on or off.");
			}
			gSpkBass[(int)(gU - gUIs)] = t;
			y += 26;
			gSpkNote[(int)(gU - gUIs)] = keep(wrapped(v, R(x - 2, y, COL_W, 14), "Takes effect after a restart."));   /* tip1: one line */
			y += 18;
			if (DBG) {                             /* mudbg1 (owner 25 Dec): the fix switch is Debug's; the fix itself stays as it is */
				t = toggle(v, R(x - 2, y + 2, COL_W + 1, 22), "Apple Music fix", "musicT:", 0);
				gMusic[(int)(gU - gUIs)] = t;
				uiToggleTip(t, "Fixes songs that play silently in Apple Music on macOS 26. Asks for your password; restart to use it.");
				y += 26;
			}
			xsetSync();
		}
		endCard(v, y);
		if (y > yEnd)
			yEnd = y;
	}
	/* VoodooHDA's mixer: channel + 6 sliders left; 5 more and the processing controls right. Both cards live in their
	   own container (2.3), hidden whole when VoodooHDA is not loaded; a one-line note takes their place. */
	gU->vhNote = keep(wrapped(v, R(COL_L - 2, yEnd + 12, CONT_W - 2 * COL_L, 30), ""));
	id box = keep(flipView(R(0, yEnd + 4, CONT_W, CONT_H - yEnd - 4)));
	m1(v, "addSubview:", box);
	m0(box, "release");
	gU->vhBox = box;
	CGFloat y = section(box, COL_L, 6, DBG ? "VoodooHDA mixer" : "Mixer", MON_ICON_SYSTEM);   /* lay3 */
	gU->vhFixed[2] = keep(label(box, R(COL_L - 2, y + 4, 104, 17), "Channel", 12.0, 0, grey(0.42), 0));
	gU->vhChan = popup(box, R(COL_L + 104, y, COL_W - 102, 24), one, 1, "vhChan:", 0);
	setStr(gU->vhChan, "setToolTip:", "Which sound channel the sliders below adjust.");   /* tip1: and the rows' labels */
	setStr(gU->vhFixed[2], "setToolTip:", "Which sound channel the sliders below adjust.");
	y += 27;
	for (int i = 0; i < VH_ROWS; i++) {
		CGFloat x = i < 6 ? COL_L : COL_R;
		CGFloat ry = i < 6 ? y + i * 20 : 6 + 27 + (i - 6) * 20;
		gU->vhName[i] = keep(label(box, R(x - 2, ry + 2, 84, 16), "", 11.0, 0, grey(0.42), 0));
		gU->vhSl[i] = slider(box, R(x + 84, ry, COL_W - 84 - 32, 17), 0.0, 100.0, "vhSlide:", i, 1);
		gU->vhTxt[i] = keep(label(box, R(x + COL_W - 30, ry + 2, 32, 16), "", 11.0, 0, grey(0.0), 1));
		setStr(gU->vhSl[i], "setToolTip:", "The level of this part of the channel chosen above.");
		setStr(gU->vhName[i], "setToolTip:", "The level of this part of the channel chosen above.");
	}
	endCard(box, y + 6 * 20 + 2);
	y = section(box, COL_R, 6, DBG ? "VoodooHDA sound processing" : "Sound processing", MON_ICON_SYSTEM);
	y += 5 * 20 + 2;
	gU->vhFixed[0] = keep(label(box, R(COL_R - 2, y + 2, 100, 16), "Noise reduction", 11.0, 0, grey(0.42), 0));
	gU->vhNoise = slider(box, R(COL_R + 100, y, COL_W - 100 - 32, 17), 0.0, 15.0, "vhMath:", 0, 1);
	gU->vhNoiseTxt = keep(label(box, R(COL_R + COL_W - 30, y + 2, 32, 16), "", 11.0, 0, grey(0.0), 1));
	setStr(gU->vhNoise, "setToolTip:", "How strongly quiet background noise is cut out on this channel, 0 to 15.");   /* tip1 */
	setStr(gU->vhFixed[0], "setToolTip:", "How strongly quiet background noise is cut out on this channel, 0 to 15.");
	y += 21;
	gU->vhFixed[1] = keep(label(box, R(COL_R - 2, y + 2, 100, 16), "Stereo base", 11.0, 0, grey(0.42), 0));
	gU->vhBase = slider(box, R(COL_R + 100, y, COL_W - 100 - 32, 17), 0.0, 15.0, "vhMath:", 1, 1);
	gU->vhBaseTxt = keep(label(box, R(COL_R + COL_W - 30, y + 2, 32, 16), "", 11.0, 0, grey(0.0), 1));
	setStr(gU->vhBase, "setToolTip:", "How far apart left and right sound on this channel, 0 to 15.");
	setStr(gU->vhFixed[1], "setToolTip:", "How far apart left and right sound on this channel, 0 to 15.");
	y += 22;
	gU->vhVec = toggle(box, R(COL_R - 2, y, COL_W + 1, 22), "Faster mixing (SSE2)", "vhMath:", 2);   /* UI round 2: one a row */
	uiToggleTip(gU->vhVec, "Uses faster processor instructions to mix this channel.");
	if (!DBG)                                      /* lay3: hidden from the start, Wider stereo takes its row */
		uiToggleHide(gU->vhVec, 1);
	gU->vhSt = toggle(box, R(COL_R - 2, y + (DBG ? 24 : 0), COL_W + 1, 22), "Wider stereo", "vhMath:", 3);
	uiToggleTip(gU->vhSt, "Spreads left and right further apart on this channel.");
	y += DBG ? 48 : 24;
	endCard(box, y);
	mBool(box, "setHidden:", 1);
	cjBuild(v, yEnd);                              /* xps-cj1 */
}

static void audHold(void) { gAudHold = CFAbsoluteTimeGetCurrent() + 1.5; }
static void audDone(id self, int r, const char *what) {
	char b[120];
	if (r && !DBG)                                 /* lay3: the code is Debug's */
		snprintf(b, sizeof(b), "That did not work. Try again in a moment.");
	else if (r)
		snprintf(b, sizeof(b), "%s: the sound driver refused (%d).", what, r);
	else
		snprintf(b, sizeof(b), "%s.", what);
	note(b);
}
static void audDev(id self, SEL _cmd, id sender) {
	int side = (int)mGetLong(sender, "tag"), i = (int)mGetLong(sender, "indexOfSelectedItem");
	AudSide *a = side ? &gA.in : &gA.out;
	if (i < 0 || i >= a->ndev)
		return;
	audDone(self, aud_set_default(side, a->dev[i]), side ? "Input device changed" : "Output device changed");
	gAudHold = 0;
	audioRefresh();
}
static void audSrc(id self, SEL _cmd, id sender) {
	int side = (int)mGetLong(sender, "tag"), i = (int)mGetLong(sender, "indexOfSelectedItem");
	AudSide *a = side ? &gA.in : &gA.out;
	if (i < 0 || i >= a->nsrc)
		return;
	audDone(self, aud_set_source(side, a->src[i]), side ? "Input source changed" : "Output port changed");
	gAudHold = 0;
	audioRefresh();
}
static void audVol(id self, SEL _cmd, id sender) {
	int side = (int)mGetLong(sender, "tag"), p = (int)(mGetDouble(sender, "doubleValue") + 0.5);
	char t[24];
	aud_set_volume(side, p);
	snprintf(t, sizeof(t), "%d %%", p);
	setStr(gU->aVolTxt[side], "setStringValue:", t);
	audHold();
}
static void audBal(id self, SEL _cmd, id sender) {
	double d = mGetDouble(sender, "doubleValue");
	int b = (int)(d < 0 ? d - 0.5 : d + 0.5);
	if (b > -6 && b < 6)
		b = 0;                                     /* a little detent at the centre */
	aud_set_balance(0, b);
	audHold();
}
static void audMute(id self, SEL _cmd, id sender) {
	int side = (int)mGetLong(sender, "tag");
	aud_set_mute(side, mGetLong(sender, "state") != 0);
}
static void audRate(id self, SEL _cmd, id sender) {
	int side = (int)mGetLong(sender, "tag"), i = (int)mGetLong(sender, "indexOfSelectedItem");
	AudSide *a = side ? &gA.in : &gA.out;
	if (i < 0 || i >= a->nrate)
		return;
	audDone(self, aud_set_rate(side, a->rate[i]), "Sample rate changed");
	gAudHold = 0;
	audioRefresh();
}
static void audThru(id self, SEL _cmd, id sender) {
	audDone(self, aud_set_thru(mGetLong(sender, "state") != 0), "Play-through changed");
}
static void vhChan(id self, SEL _cmd, id sender) {
	gVhCh = (int)mGetLong(sender, "indexOfSelectedItem");
	if (gVhCh < 0)
		gVhCh = 0;
	gAudHold = 0;
	audioRefresh();
}
static void vhSlide(id self, SEL _cmd, id sender) {
	int row = (int)mGetLong(sender, "tag"), val = (int)(mGetDouble(sender, "doubleValue") + 0.5);
	char t[16];
	if (row < 0 || row >= VH_ROWS || !gVh.present || gVhCh >= gVh.nch)
		return;
	vh_set_mixer(gVhCh, gVh.mix[gVhCh][gVhMap[row]].id, val);
	snprintf(t, sizeof(t), "%d", val);
	setStr(gU->vhTxt[row], "setStringValue:", t);
	audHold();
}
static void vhMath(id self, SEL _cmd, id sender) {
	char t[16];
	if (!gVh.present || gVhCh >= gVh.nch)
		return;
	int noise = (int)(mGetDouble(gU->vhNoise, "doubleValue") + 0.5), base = (int)(mGetDouble(gU->vhBase, "doubleValue") + 0.5);
	vh_set_math(gVhCh, mGetLong(gU->vhVec, "state") != 0, mGetLong(gU->vhSt, "state") != 0, noise, base);
	snprintf(t, sizeof(t), "%d", noise);
	setStr(gU->vhNoiseTxt, "setStringValue:", t);
	snprintf(t, sizeof(t), "%d", base);
	setStr(gU->vhBaseTxt, "setStringValue:", t);
	audHold();
}

static void result(int kr, const char *what) {
	char b[160];
	if (kr == 0)
		snprintf(b, sizeof(b), "%s", what);
	else if ((uint32_t)kr == 0xE00002D8u)
		snprintf(b, sizeof(b), "Sleep or wake in progress \xE2\x80\x94 try again in a few seconds.");
	else if ((uint32_t)kr == 0xE00002E2u)
		snprintf(b, sizeof(b), "Fan control is off in XPSSMC (FanControl = 0 or -smc5920g-nofanctl).");
	else if (!DBG)                                 /* lay3: the code is Debug's */
		snprintf(b, sizeof(b), "That did not work. Try again in a moment.");
	else
		snprintf(b, sizeof(b), "Failed (0x%x).", (unsigned)kr);
	note(b);
}

static void fanPick(id self, SEL _cmd, id sender) {
	int l = (int)mGetLong(sender, "indexOfSelectedItem");
	int kr = mon_set_fan(l);
	if (kr == 0)
		mon_save_fan_pref(l);
	result(kr, l ? "Minimum fan speed set. The EC can still run the fan faster when it gets hot."
				 : "Fan back to the EC\xE2\x80\x99" "s automatic control.");
	refresh(self, 0, 0);
}

/* continuous: every step of a drag; only whole-percent changes go to the display */
static void brightness(id self, SEL _cmd, id sender) {
	int v = (int)(mGetDouble(sender, "doubleValue") + 0.5);
	gBrightHold = CFAbsoluteTimeGetCurrent() + 3.0;
	if (v == gBrightSent)
		return;
	int kr = mon_set_brightness(v);
	if (kr == 0)
		gBrightSent = v;
	else
		result(kr, "");
	ddcPaneFollow(v);                              /* ddc1: monitors and TVs follow (DDCSync) */
}

static void pinPick(id self, SEL _cmd, id sender) {
	int code = mon_led_gpio_code((int)mGetLong(sender, "indexOfSelectedItem"));
	int kr = mon_set_led_gpio(code);
	if (kr == 0)
		mon_pref_set_int("WlanLedGpio", code);        /* the menu bar app re-applies it at login */
	result(kr, code == 0xFF ? "The light pin is chosen automatically again (card SPROM, else GPIO 1)." :
			   "Light pin set. If the light does not change within 2 s, try the next pin (or inverted).");
	refresh(self, 0, 0);
}

static void ledPick(id self, SEL _cmd, id sender) {
	int m = (int)mGetLong(sender, "indexOfSelectedItem");
	int kr = mon_set_led(m);
	if (kr == 0)
		mon_pref_set_int("WlanLedMode", m);           /* the menu bar app re-applies it at login */
	result(kr, m == MON_LED_AUTO ? "The front WiFi light now follows the WiFi radio." :
			   m == MON_LED_ON ? "The front WiFi light stays on while the WiFi card is powered." :
			   "The front WiFi light stays off.");
	refresh(self, 0, 0);
}

/* Caps Lock / Num Lock light: tag = its LEDMask bit; item 0 "With Caps Lock" (normal), item 1 "Always Off" */
static void kbdPick(id self, SEL _cmd, id sender) {
	int bit = (int)mGetLong(sender, "tag");
	int on = mGetLong(sender, "indexOfSelectedItem") == 0;
	MonReadings r;
	mon_read(&r);
	int mask = na(r.kbd_leds) ? MON_KBD_ALL : r.kbd_leds;
	mask = on ? (mask | bit) : (mask & ~bit);
	int kr = mon_set_kbd_leds(mask);
	result(kr, on ? "The light follows its lock key again." : "The light stays off (the lock key itself still works).");
	refresh(self, 0, 0);
}

static void allLights(id self, SEL _cmd, id sender) {
	int off = (int)mGetLong(sender, "tag");
	int kr = mon_lights_off(off);
	int kbd = !na(gR.kbd_leds);
	result(kr, off ? (kbd ? "WiFi, Caps Lock and Num Lock lights off. The power, charge, disk and Bluetooth lights belong to the EC / hardware."
						  : "WiFi light off. The keyboard driver this laptop uses can\xE2\x80\x99t switch the Caps Lock and Num Lock lights.")
				   : "Lights back to how they were.");
	refresh(self, 0, 0);
}

/* 2.8.8 (carried over from AspireSMC 2.8): MenuIcon for the menu bar app, which looks at it every 5 s */
static void iconPick(id self, SEL _cmd, id sender) {
	int i = (int)mGetLong(sender, "indexOfSelectedItem");
	if (i < 0 || i > 5)
		return;
	mon_pref_set_int("MenuIcon", i);
	static const char *what[6] = {"the D in a ring.", "a cog.", "a spanner.", "three dots.", "a chevron.",
		"an x86 chip, OSx86 style."};
	char t[160];
	snprintf(t, sizeof(t), "Menu bar icon: %s The menu bar app changes it within 5 seconds.", what[i]);
	note(t);
}

static void osdToggle(id self, SEL _cmd, id sender) {
	int on = mGetLong(sender, "state") != 0;
	mon_pref_set_int("ShowOSD", on);
	note(on ? "The menu bar app shows brightness, wireless, power and launch-key events on screen."
			: "On-screen display off (the keys themselves still work).");
}

/* open a file / app (CFStrings released at once: GC-safe) */
static int openWith(const char *path, const char *app) {
	CFStringRef p = CFStringCreateWithCString(0, path, kCFStringEncodingUTF8);
	CFStringRef a = app ? CFStringCreateWithCString(0, app, kCFStringEncodingUTF8) : 0;
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	BOOL ok = 0;
	if (p && (!app || a))
		ok = app ? ((BOOL (*)(id, SEL, id, id))objc_msgSend)(ws, S("openFile:withApplication:"), (id)p, (id)a)
				 : ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("launchApplication:"), (id)p);
	if (p) CFRelease(p);
	if (a) CFRelease(a);
	return ok;
}

/* 2.8.4:
    10.15 moved System Information to /System/Applications/Utilities (the old code looked only in
   /Applications/Utilities), and Software Update has been five different things over the years. Both now go by what
   this Mac's macOS has: an app found by its bundle id, else by its path, opened as a URL (NSWorkspace openURL:, 10.0
   and later, not deprecated); Software Update by its System Settings / System Preferences / App Store URL. */
static int openUrlStr(const char *u) {
	CFStringRef s = CFStringCreateWithCString(0, u, kCFStringEncodingUTF8);
	id url = s ? m1(C("NSURL"), "URLWithString:", (id)s) : 0;
	BOOL ok = url ? ((BOOL (*)(id, SEL, id))objc_msgSend)(m0(C("NSWorkspace"), "sharedWorkspace"), S("openURL:"), url) : 0;
	if (s) CFRelease(s);
	return ok;
}
static int openAppPath(const char *path) {           /* a .app as a file URL: launches it (or brings it forward) */
	if (access(path, 0) != 0)
		return 0;
	CFStringRef s = CFStringCreateWithCString(0, path, kCFStringEncodingUTF8);
	id url = s ? m1(C("NSURL"), "fileURLWithPath:", (id)s) : 0;
	BOOL ok = url ? ((BOOL (*)(id, SEL, id))objc_msgSend)(m0(C("NSWorkspace"), "sharedWorkspace"), S("openURL:"), url) : 0;
	if (s) CFRelease(s);
	return ok;
}
static int openAppId(const char *bid) {               /* 10.6+: where Launch Services knows the app to be */
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	if (!((signed char (*)(id, SEL, SEL))objc_msgSend)(ws, S("respondsToSelector:"), S("URLForApplicationWithBundleIdentifier:")))
		return 0;
	CFStringRef s = CFStringCreateWithCString(0, bid, kCFStringEncodingUTF8);
	id url = s ? m1(ws, "URLForApplicationWithBundleIdentifier:", (id)s) : 0;
	BOOL ok = url ? ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("openURL:"), url) : 0;
	if (s) CFRelease(s);
	return ok;
}
static void osVer(int *maj, int *min) {               /* "10.6.8" -> 10, 6; "26.1" -> 26, 1 */
	*maj = *min = 0;
	sscanf(gSys.os_ver, "%d.%d", maj, min);
}

static void sysInfo(id self, SEL _cmd, id sender) {
	/* the full report window, as About This Mac > More Info (10.5 / 10.6) or System Report (10.7+) opens it:
	   com.apple.SystemProfiler is the bundle id of System Profiler (to 10.6) and System Information (10.7 on) */
	static const char *paths[] = {"/System/Applications/Utilities/System Information.app",     /* 10.15 and later */
	                              "/Applications/Utilities/System Information.app",            /* 10.7 - 10.14 */
	                              "/Applications/Utilities/System Profiler.app"};              /* 10.6 and earlier */
	int ok = openAppId("com.apple.SystemProfiler");
	for (int i = 0; !ok && i < 3; i++)
		ok = openAppPath(paths[i]);
	if (!ok)
		ok = openWith("/Applications/Utilities/System Profiler.app", 0);    /* 10.5: launchApplication: */
	note(ok ? "System Information opened (the full system report)." : "System Information could not be opened.");
}

static void swUpdateOld(id self);
static int optClick(void);
static void swUpdate(id self, SEL _cmd, id sender) {
	int maj, min, ok = 0;
	const char *where = "Software Update";
	if (optClick()) {                              /* tools7f: Option-click: Legacy Software Update */
		swUpdateOld(self);
		return;
	}
	osVer(&maj, &min);
	if (maj >= 13) {                                  /* macOS 13 - 26: System Settings > General > Software Update */
		ok = openUrlStr("x-apple.systempreferences:com.apple.Software-Update-Settings.extension");
		where = "System Settings > General > Software Update";
		if (!ok)
			ok = openAppPath("/System/Applications/System Settings.app");
	} else if (maj >= 11 || (maj == 10 && min >= 14)) {   /* 10.14 - 12: System Preferences > Software Update */
		ok = openUrlStr("x-apple.systempreferences:com.apple.preferences.softwareupdate");
		if (!ok)
			ok = openAppPath("/System/Library/PreferencePanes/SoftwareUpdate.prefPane");
		where = "System Preferences > Software Update";
	} else if (maj == 10 && min >= 8) {               /* 10.8 - 10.13: the App Store's Updates tab */
		ok = openUrlStr("macappstore://showUpdatesPage");
		where = "App Store > Updates";
	} else {                                          /* 10.5 - 10.7: the Software Update app */
		ok = openAppPath("/System/Library/CoreServices/Software Update.app") ||
		     openWith("/System/Library/CoreServices/Software Update.app", 0);
	}
	if (!ok)
		ok = openAppId("com.apple.systempreferences");
	char t[160];
	snprintf(t, sizeof(t), !ok ? "%s could not be opened." : !DBG ? "%s opened. Before a big macOS update, run Install XPS EFI first." :
	         "%s opened. (With OpenCore keep the EFI up to date before a macOS update - Install XPS EFI.)", where);   /* lay3 */
	note(t);
}

static int resPath(id self, const char *name, char *p, size_t n) {
	CFStringRef nm = CFStringCreateWithCString(0, name, kCFStringEncodingUTF8);
	CFStringRef t = CFStringCreateWithCString(0, "command", kCFStringEncodingUTF8);
	id path = (nm && t) ? m2(m0(self, "bundle"), "pathForResource:ofType:", (id)nm, (id)t) : 0;
	if (nm) CFRelease(nm);
	if (t) CFRelease(t);
	return path && CFStringGetCString((CFStringRef)path, p, (CFIndex)n, kCFStringEncodingUTF8);
}
static void installEfi(id self, SEL _cmd, id sender) {
	/* XPS: the button app (installed into /Applications by install-xps-extras.command) */
	static const char app[] = "/Applications/Install XPS EFI.app";
	if (access(app, 0) != 0)
		note("Install XPS EFI is not in Applications yet. Open it from the Extras folder on the XPS disk image.");
	else if (!openWith(app, 0))
		note("Install XPS EFI could not be opened.");
	else
		note("Install XPS EFI opened. It shows every change before making it.");
}
/* pv24: OpenExtraApps = now in org.xpssmc.installer; Install XPS EFI shows its Extra Apps sheet when the stamp is under
   2 minutes old (an installer without the sheet just opens). */
static void extraApps(id self, SEL _cmd, id sender) {
	static const char app[] = "/Applications/Install XPS EFI.app";
	if (access(app, 0) != 0) {
		note("Install XPS EFI is not in Applications yet. Open it from the Extras folder on the XPS disk image.");
		return;
	}
	double now = CFAbsoluteTimeGetCurrent();
	CFNumberRef t = CFNumberCreate(0, 13 /* kCFNumberDoubleType */, &now);
	CFStringRef d = CFStringCreateWithCString(0, "org.xpssmc.installer", kCFStringEncodingUTF8),
		k = CFStringCreateWithCString(0, "OpenExtraApps", kCFStringEncodingUTF8);
	if (t && d && k) {
		CFPreferencesSetAppValue(k, t, d);
		CFPreferencesAppSynchronize(d);
	}
	if (t) CFRelease(t);
	if (d) CFRelease(d);
	if (k) CFRelease(k);
	note(openWith(app, 0) ? "Install XPS EFI opened at Extra Apps & Tools." : "Install XPS EFI could not be opened.");
}

static void usbMaker(id self, SEL _cmd, id sender) {
	/* 1.8: the window app when install-all-extras put it there, else the Terminal script */
	if (access(USB_APP, 0) == 0 && openWith(USB_APP, 0)) {
		note("USB Installer Maker opened.");
		return;
	}
	if (access(USB_MAKER, 0) != 0) {
		note(DBG ? "USB Installer Maker is not on this laptop yet: open Install XPS EFI (EFI-XPS9550-READY > Extras) and install the extras once." :
			"USB Installer Maker is not on this laptop yet: open Install XPS EFI and install the extras once.");   /* lay3 */
		return;
	}
	if (!openWith(USB_MAKER, "Terminal"))
		note("Terminal could not be opened.");
	else
		note("The USB installer maker opened in Terminal. Nothing is erased before you confirm.");
}


/* ==== tools7f (XPS parity thread, 10 Dec 2026): the Acer pane's Tools buttons, ported (owner
   ; Option-click rules
   from AspireSMC 7b / simple7d). A plain click does the default thing, an Option-click the Terminal version; while
   Option is held the titles gain "...". Collect Logs: Collect Logs.app (XPS copy: CLKinds = collect-xps-logs) from
   /Library/Application Support/XPSSMC, /Applications or this pane's Resources, else the collector in Terminal.
   Software Update: Option-click opens Legacy Software Update (Apple's old catalogs, for 10.12 - 10.15). Mount EFI:
   this laptop's own EFI partition (the startup disk's), mounted as root through the password dialog and opened in the
   Finder; it reads Unmount EFI while that partition is mounted. The disk script is AspireSMC's (10.4 - 26 tools). */
extern FILE *popen(const char *cmd, const char *mode);
extern int pclose(FILE *f);
extern char *fgets(char *s, int n, FILE *f);
extern unsigned int getuid(void);
extern unsigned int getgid(void);
extern void *dlsym(void *handle, const char *symbol);
#define XPS_SUPPORT "/Library/Application Support/XPSSMC/"
static int gOptDown, gEfiUp;
static char gEfiId[16];
static id gToolBtn[2][6];                          /* per view (0 full, 1 simple): the buttons whose title follows Option */
static int optClick(void) {                        /* the click's event, or (10.6+) the keyboard's state now */
	id e = m0(m0(C("NSApplication"), "sharedApplication"), "currentEvent"), E = C("NSEvent");
	return (e && (mGetLong(e, "modifierFlags") & (1L << 19)) != 0) ||   /* NSAlternateKeyMask */
		(responds(E, "modifierFlags") && (mGetLong(E, "modifierFlags") & (1L << 19)) != 0);
}
static void toolTitles(void);
static void optReset(void) { if (gOptDown) { gOptDown = 0; toolTitles(); } }
static int gTermDenied;                            /* perm2: Terminal's Automation consent refused */
static int liveDarwinX(void) {
	char b[32] = ""; size_t n = sizeof(b);
	return sysctlbyname("kern.osrelease", b, &n, 0, 0) == 0 ? atoi(b) : 19;
}
static void openPrivacyX(const char *anchor) {   /* perm2: the Privacy & Security pane at one list, per release */
	char u[200];
	if (liveDarwinX() >= 26)
		snprintf(u, sizeof(u), "x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension?%s", anchor);
	else
		snprintf(u, sizeof(u), "x-apple.systempreferences:com.apple.preference.security?%s", anchor);
	openUrlStr(u);
}
/* perm3 (perm7h port): the shared Permissions window, from the pane (it owns the Terminal row) */
#define PW_HOST PW_PANE
#define PW_DARWIN() liveDarwinX()
#define PW_THIS(lower) ((lower) ? "this laptop" : "This Laptop")
#include "perm_win_xps.h"
static int gPermAuto;                              /* opened by itself once per pane session */
static const char *termWhy(const char *plain) {
	return !gTermDenied ? plain : liveDarwinX() >= 22 ?   /* tip1: macOS 13 renamed the app and the pane */
		"Terminal needs your OK: turn it on under System Settings > Privacy & Security > Automation." :
		"Terminal needs your OK: turn it on under System Preferences > Security & Privacy > Privacy > Automation.";
}
static int termRun(const char *sh) {
	static char src[12000];
	size_t o = (size_t)snprintf(src, sizeof(src), "tell application \"Terminal\"\nactivate\ndo script \"/bin/bash -c '");
	for (const char *p = sh; *p; p++) {
		if (*p == '\'' || o + 64 >= sizeof(src))
			return 0;
		if (*p == '"' || *p == '\\')
			src[o++] = '\\';
		src[o++] = *p;
	}
	snprintf(src + o, sizeof(src) - o, "'\"\nend tell");
	CFStringRef s = CFStringCreateWithCString(0, src, kCFStringEncodingUTF8);
	if (!s)
		return 0;
	id as = m1(m0(C("NSAppleScript"), "alloc"), "initWithSource:", (id)s);
	CFRelease(s);
	id err = 0;
	id r = as ? ((id (*)(id, SEL, id *))objc_msgSend)(as, S("executeAndReturnError:"), &err) : 0;
	if (as)
		m0(as, "release");
	if (r)                                         /* Terminal is in front: Option is let go there, unseen here */
		optReset();
	gTermDenied = 0;
	if (!r && err) {                               /* perm2: -1743 refused, -1744 would need a prompt */
		CFStringRef k = CFStringCreateWithCString(0, "NSAppleScriptErrorNumber", kCFStringEncodingUTF8);
		id n = k ? m1(err, "objectForKey:", (id)k) : 0;
		if (k) CFRelease(k);
		long e = n ? mGetLong(n, "longValue") : 0;
		if (e == -1743 || e == -1744) {
			gTermDenied = 1;
			openPrivacyX("Privacy_Automation");
		}
	}
	return r != 0;
}
static int safePath(const char *p) {               /* fits inside "..." in the bash line */
	for (; *p; p++)
		if (*p == '\'' || *p == '"' || *p == '$' || *p == '`' || *p == '\\' || *p == '\n' || *p == '!')
			return 0;
	return 1;
}
/* pv19 background jobs (gBgBusy[6] = a start-up EFI edit is running); defined once, here, before Mount EFI and
   xps_more.inc use them */
static volatile int gBgBusy[10];
static char gBgEfi[32];
static const char kEfiSh[] =
	"PATH=/usr/sbin:/usr/bin:/bin:/sbin; export PATH\n"
	"mp() { mount | sed -n \"s|^/dev/$1 on \\(/.*\\) (.*|\\1|p\" | head -1; }\n"
	"ok() { case $1 in disk[0-9]*s[0-9]*) case $1 in *[!a-z0-9]*) return 1;; esac; return 0;; esac; return 1; }\n"
	"efi() { diskutil list 2>/dev/null | awk -v p=\"$1\" '$1 ~ /^[0-9][0-9]*:$/ && ($2 == \"EFI\" || $2 ~ /FAT_32/) && (p == \"\" || $NF == p) && NF >= 5 {\n"
	" v = \"\"; for (i = 3; i <= NF - 3; i++) v = v (v == \"\" ? \"\" : \" \") $i\n"
	" print $NF \"\\t\" $2 \"\\t\" $(NF-2) \" \" $(NF-1) \"\\t\" v }'; }\n"
	/* gfxp1f (review 17 Dec, 2.12.5 HOLD): the edit runs on a PRIVATE mount. pm unmounts the ESP if the user has it
	   mounted (refuses if it stays mounted), mounts it as root, nobrowse, at a 0700 mktemp -d mount point, and the trap's
	   cl unmounts it and removes the mount point at the end (never rm -r: if the unmount fails the directory stays).
	   While it runs no one else can reach the ESP, so a link can't be swapped in during the edit. lk then refuses
	   anything that is already a link (msdos XSym links planted earlier, or a hard link); EFI and EFI/OC are checked too.
	   bk keeps a first-state copy (.before-pane, replaced if it doesn't lint or has the backlight register fixes in
	   it), this run's copy (.pane-run) and the copy that is edited ($w/c, off the ESP), each cmp-checked. pb puts a file
	   back as $1 via $1.pane-new + mv -f; rs puts this run's copy back (ERR write) or keeps it and names it
	   (ERR restore <path>, returns 1). */
	"lk() { for f; do [ -L \"$f\" ] && return 0; [ -e \"$f\" ] && [ \"`ls -ln \"$f\" | awk '{print $2}'`\" != 1 ] && return 0; done; return 1; }\n"
	/* gfxp1g: cl forces the private (root-only) mount off if a plain umount fails, says LEFT-MOUNTED if it still is,
	   and UNMOUNTED when pm took the user's own mount away; each on its own line after the answer */
	"cl() { [ -n \"$w\" ] || return 0; umount \"$w/m\" >/dev/null 2>&1 || diskutil unmount force \"$w/m\" >/dev/null 2>&1\n"
	" rm -f \"$w/c\"; case \"`mp $d`\" in \"$w/m\"|\"/private$w/m\") echo LEFT-MOUNTED;; *) rmdir \"$w/m\" 2>/dev/null && rmdir \"$w\" 2>/dev/null;; esac\n"
	" [ \"$un\" = 1 ] && echo UNMOUNTED; w=; }\n"
	"pm() { d=$1; efi $d | cut -f2 | grep -qx EFI || exit 3\n"
	" x=`mp $d`; if [ -n \"$x\" ]; then case $x in /tmp/xpssmc-efi.*|/private/tmp/xpssmc-efi.*) ;; *) un=1;; esac\n"
	"  diskutil unmount \"$d\" >/dev/null 2>&1; [ -z \"`mp $d`\" ] || { un=; echo ERR mounted; exit 0; }; fi\n"
	" w=`mktemp -d /tmp/xpssmc-efi.XXXXXX` || { echo ERR backup; exit 0; }\n"
	" trap cl 0; trap 'exit 1' 1 2 15; chmod 700 \"$w\" && mkdir -m 700 \"$w/m\" || { echo ERR backup; exit 0; }\n"
	" if [ -x /sbin/mount_msdos ]; then /sbin/mount_msdos -o nobrowse \"/dev/$d\" \"$w/m\"; else mount -t msdos -o nobrowse \"/dev/$d\" \"$w/m\"; fi >/dev/null 2>&1\n"
	" case \"`mp $d`\" in \"$w/m\"|\"/private$w/m\") ;; *) echo ERR mount; exit 0;; esac\n"
	" m=$w/m; c=\"$m/EFI/OC/config.plist\"; }\n"
	"bk() { if [ -f \"$1.before-pane\" ] && plutil -lint \"$1.before-pane\" >/dev/null 2>&1 &&\n"
	"  ! grep -qE 'enable-backlight-registers-(alternative-)?fix|-igfxbl[rt]' \"$1.before-pane\"; then :\n"
	" else rm -f \"$1.before-pane\"; cp \"$1\" \"$1.before-pane\" && cmp -s \"$1\" \"$1.before-pane\" || { rm -f \"$1.before-pane\"; return 1; }; fi\n"
	" rm -f \"$1.pane-run\" \"$1.pane-new\" || return 1\n"
	" { cp \"$1\" \"$1.pane-run\" && cmp -s \"$1\" \"$1.pane-run\"; } || { rm -f \"$1.pane-run\"; return 1; }\n"
	" cp \"$1\" \"$w/c\" && cmp -s \"$1\" \"$w/c\"; }\n"
	"pb() { rm -f \"$1.pane-new\" && cp \"$2\" \"$1.pane-new\" && mv -f \"$1.pane-new\" \"$1\"; }\n"
	"fn() { plutil -lint \"$w/c\" >/dev/null && pb \"$1\" \"$w/c\" && cmp -s \"$1\" \"$w/c\"; }\n"
	"rs() { rm -f \"$1.pane-new\"; if cmp -s \"$1\" \"$1.pane-run\" || pb \"$1\" \"$1.pane-run\"; then echo ERR write; return 0; fi\n"
	" echo \"ERR restore ${1#$m/}.pane-run\"; return 1; }\n"
	"w=; d=; un=\n"
	"case $1 in\n"
	"list)\n"
	" b=`mount | sed -n 's|^/dev/\\(disk[0-9]*\\)[^ ]* on / (.*|\\1|p' | head -1`\n"
	" s=`diskutil info \"$b\" 2>/dev/null | sed -n 's|^ *APFS Physical Store: *\\(disk[0-9]*\\).*|\\1|p' | head -1`\n"
	" [ -n \"$s\" ] || s=`diskutil list \"$b\" 2>/dev/null | sed -n -e 's|^ *Physical Stores* \\(disk[0-9]*\\).*|\\1|p' -e 's|^ *Logical Volume on \\(disk[0-9]*\\).*|\\1|p' | head -1`\n"
	" [ -n \"$s\" ] && b=$s\n"
	" t=`printf '\\t'`; lw=; dn=\n"
	" efi \"\" | while IFS=\"$t\" read id ty sz vn; do\n"
	"  ok \"$id\" || continue\n"
	"  w=${id%s*}; st=0; [ \"$w\" = \"$b\" ] && st=1\n"
	"  if [ \"$w\" != \"$lw\" ]; then\n"
	"   lw=$w\n"
	"   dn=`diskutil info \"$w\" 2>/dev/null | sed -n -e 's|^ *Device / Media Name: *||p' -e 's|^ *Media Name: *||p' | head -1 | sed -e 's| *$||' -e 's| Media$||'`\n"
	"  fi\n"
	"  printf '%s\\t%s\\t%s\\t%s\\t%s\\t%s\\t%s\\n' \"$id\" \"$ty\" \"$sz\" \"$st\" \"$dn\" \"$vn\" \"`mp $id`\"\n"
	" done ;;\n"
	"mount)\n"
	" ok \"$2\" || exit 2\n"
	" for n in \"$3\" \"$4\"; do case $n in \"\"|*[!0-9]*) exit 2;; esac; done\n"
	" [ -n \"`efi $2`\" ] || exit 3\n"
	" m=`mp $2`\n"
	" case $m in /tmp/xpssmc-efi.*|/private/tmp/xpssmc-efi.*) diskutil unmount force \"$2\" >/dev/null 2>&1; m=`mp $2`;; esac\n"
	" if [ -z \"$m\" ]; then diskutil mount \"$2\" >/dev/null 2>&1; m=`mp $2`; fi\n"
	" if [ -z \"$m\" ]; then\n"
	"  d=/Volumes/EFI; i=1\n"
	"  while [ -e \"$d\" ]; do d=/Volumes/EFI-$i; i=`expr $i + 1`; done\n"
	"  if mkdir \"$d\"; then\n"
	"   if [ -x /sbin/mount_msdos ]; then /sbin/mount_msdos -u \"$3\" -g \"$4\" -m 755 \"/dev/$2\" \"$d\"; else mount -t msdos \"/dev/$2\" \"$d\"; fi >/dev/null 2>&1 ||\n"
	"    rmdir \"$d\"\n"
	"  fi\n"
	"  m=`mp $2`\n"
	" fi\n"
	" [ -n \"$m\" ] || exit 1\n"
	" echo \"$m\" ;;\n"
	"unmount)\n"
	" ok \"$2\" || exit 2\n"
	" [ -n \"`efi $2`\" ] || exit 3\n"
	" m=`mp $2`; [ -n \"$m\" ] || exit 0\n"
	" diskutil unmount \"$2\" >/dev/null 2>&1 || case $m in /Volumes/EFI|/Volumes/EFI-[0-9]*|/tmp/xpssmc-efi.*|/private/tmp/xpssmc-efi.*) umount \"$m\" >/dev/null 2>&1;; *) false;; esac || exit 1\n"
	" case $m in /Volumes/EFI|/Volumes/EFI-[0-9]*) [ -d \"$m\" ] && rmdir \"$m\" 2>/dev/null;; esac\n"
	" [ -z \"`mp $2`\" ] ;;\n"
	/* gfxp1b (review 17 Dec): args and prop edit only the EFI partition this script lists (type EFI), refuse symlinks
	   and hard links on config.plist and its backups, stop if a backup can't be made, and restore from this run's own
	   copy (config.plist.pane-run) when a write or plutil -lint fails; config.plist.before-pane stays the first state. */
	"args)\n"
	" ok \"$2\" || exit 2\n"
	" case $3 in add|del) ;; *) exit 2;; esac\n"
	" case $4 in -igfxblr|-igfxblt|-igfxbls|-igfxmlr|-igfxhdmidivs|-igfxtypec|-igfxnohdmi|-igfxvesa|igfxrpsc=1|igfxonln=1|igfxagdc=0|igfxfcms=1|forceRenderStandby=0|ALL) ;; *) exit 2;; esac\n"
	" [ \"$3\" = add ] && case $4 in -igfxblr|-igfxblt) exit 2;; esac\n"   /* bkl1: taken out, never added */
	" pm \"$2\"\n"
	" k=NVRAM.Add.7C436110-AB2A-4BBB-A880-FE41995C9F82.boot-args\n"
	" if [ -L \"$m/EFI\" ] || [ -L \"$m/EFI/OC\" ] || lk \"$c\" \"$c.pane-run\" \"$c.before-pane\" \"$c.pane-new\"; then echo ERR link\n"
	" elif [ ! -f \"$c\" ]; then echo ERR noconfig\n"
	" elif ! bk \"$c\"; then echo ERR backup\n"
	" else\n"
	"  a=`/usr/libexec/PlistBuddy -c \"Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args\" \"$w/c\" 2>/dev/null`\n"
	"  n=\n"
	"  for t in $a; do\n"
	"   case $4$t in igfxrpsc=1igfxrpsc=*|ALLigfxrpsc=*) continue;; esac\n"   /* ddc1e (review F2): any igfxrpsc= goes when it is set or cleared */
	"   case $t in -igfxblr|-igfxblt|-igfxbls|-igfxmlr|-igfxhdmidivs|-igfxtypec|-igfxnohdmi|-igfxvesa|igfxrpsc=1|igfxonln=1|igfxagdc=0|igfxfcms=1|forceRenderStandby=0) [ \"$4\" = ALL ] && continue; [ \"$t\" = \"$4\" ] && continue;; esac\n"
	"   n=\"$n${n:+ }$t\"\n"
	"  done\n"
	"  [ \"$3\" = add ] && [ \"$4\" != ALL ] && n=\"$n${n:+ }$4\"\n"
	"  if plutil -replace \"$k\" -string \"$n\" \"$w/c\" && fn \"$c\"; then echo \"OK $n\"; rm -f \"$c.pane-run\"\n"
	"  else rs \"$c\" && rm -f \"$c.pane-run\"; fi\n"
	" fi\n"
	" cl\n"
	" exit 0 ;;\n"
	/* gfxp1 (owner 17 Dec): the IGPU properties the EFI sets can't be undone
	   with a boot flag, so a switch edits DeviceProperties > Add > PciRoot(0x0)/Pci(0x2,0x0) > <key> itself (on =
	   <01000000>, off = key removed), and can drop its own boot flag in the same run. Only the keys in W: never
	   rps-control (the flicker fix), device-id, ig-platform-id, framebuffer-* or the backlight fixes. Prints OK and every
	   key of R the IGPU now has (key=1 / key=0). */
	"prop)\n"
	" ok \"$2\" || exit 2\n"
	" case $3 in set|del|defaults) ;; *) exit 2;; esac\n"
	/* gfxp1c/d (builder, parity 17 Dec): "defaults" = Use Defaults = the shipped EFI: D on (<01000000>),
	   disable-hdmi-patches removed, boot-args with igfxonln=1 igfxfcms=1 and no other pane flag, in one run; prints the
	   props, then " ARGS <boot-args>" */
	" D='force-online enable-hdmi-dividers-fix complete-modeset'\n"
	" [ \"$3\" = defaults ] && set -- \"$1\" \"$2\" defaults force-online \"\"\n"
	" W='enable-dpcd-max-link-rate-fix force-online enable-hdmi-dividers-fix disable-hdmi-patches disable-agdc complete-modeset'\n"
	" R=\"rps-control $W\"\n"
	" case \" $W \" in *\" $4 \"*) ;; *) exit 2;; esac\n"
	" case $4 in \"\"|*[!a-z-]*) exit 2;; esac\n"
	" case $5 in \"\"|-igfxmlr|igfxonln=1|-igfxhdmidivs|-igfxnohdmi|igfxagdc=0|igfxfcms=1) ;; *) exit 2;; esac\n"
	" pm \"$2\"; g='DeviceProperties.Add.PciRoot(0x0)/Pci(0x2,0x0)'\n"
	" k=NVRAM.Add.7C436110-AB2A-4BBB-A880-FE41995C9F82.boot-args\n"
	" if [ -L \"$m/EFI\" ] || [ -L \"$m/EFI/OC\" ] || lk \"$c\" \"$c.pane-run\" \"$c.before-pane\" \"$c.pane-new\"; then echo ERR link\n"
	" elif [ ! -f \"$c\" ]; then echo ERR noconfig\n"
	" elif ! plutil -extract \"$g\" xml1 -o /dev/null \"$c\" 2>/dev/null; then echo ERR noigpu\n"
	" elif ! bk \"$c\"; then echo ERR backup\n"
	" else\n"
	"  r=0\n"
	"  if [ \"$3\" = defaults ]; then for q in $D; do plutil -replace \"$g.$q\" -data AQAAAA== \"$w/c\" || r=1; done\n"
	/* gfxp1f: every W key back to the shipped state: D on, the rest of W absent (rps-control untouched) */
	"   for q in $W; do case \" $D \" in *\" $q \"*) continue;; esac\n"
	"    plutil -extract \"$g.$q\" xml1 -o /dev/null \"$w/c\" 2>/dev/null && { plutil -remove \"$g.$q\" \"$w/c\" || r=1; }; done\n"
	"   a=`/usr/libexec/PlistBuddy -c \"Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args\" \"$w/c\" 2>/dev/null`\n"
	/* gfxp1d: the shipped boot-args keep igfxonln=1 igfxfcms=1 (HDMI works, no flicker): every other pane flag out */
	"   n=; for t in $a; do case $t in -igfxblr|-igfxblt|-igfxbls|-igfxmlr|-igfxhdmidivs|-igfxtypec|-igfxnohdmi|-igfxvesa|igfxrpsc=*|igfxonln=1|igfxagdc=0|igfxfcms=1|forceRenderStandby=0) continue;; esac; n=\"$n${n:+ }$t\"; done\n"
	"   n=\"$n${n:+ }igfxonln=1 igfxfcms=1\"\n"
	"   [ $r = 0 ] && { [ \"$n\" = \"$a\" ] || plutil -replace \"$k\" -string \"$n\" \"$w/c\" || r=1; }\n"
	"  elif [ \"$3\" = set ]; then plutil -replace \"$g.$4\" -data AQAAAA== \"$w/c\" || r=1\n"
	"  else plutil -extract \"$g.$4\" xml1 -o /dev/null \"$w/c\" 2>/dev/null && { plutil -remove \"$g.$4\" \"$w/c\" || r=1; }; fi\n"
	"  if [ $r = 0 ] && [ -n \"$5\" ]; then\n"
	"   a=`/usr/libexec/PlistBuddy -c \"Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args\" \"$w/c\" 2>/dev/null`\n"
	"   n=; for t in $a; do [ \"$t\" = \"$5\" ] && continue; n=\"$n${n:+ }$t\"; done\n"
	"   [ \"$n\" = \"$a\" ] || plutil -replace \"$k\" -string \"$n\" \"$w/c\" || r=1\n"
	"  fi\n"
	"  if [ $r = 0 ] && fn \"$c\"; then\n"
	"   o=OK; for q in $R; do\n"
	"    v=`plutil -extract \"$g.$q\" xml1 -o - \"$w/c\" 2>/dev/null | tr -d ' \\t\\n'`\n"
	"    case $v in *\\<data\\>AAAAAA==*) o=\"$o $q=0\";; *\\<data\\>*) o=\"$o $q=1\";; esac\n"
	"   done\n"
	/* gfxp1e: every prop run answers the boot-args the EFI now has, so a switch whose flag went out shows off */
	"   a=`/usr/libexec/PlistBuddy -c \"Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args\" \"$c\" 2>/dev/null`\n"
	"   [ \"$o\" = OK ] && o=\"OK -\"; echo \"$o ARGS $a\"; rm -f \"$c.pane-run\"\n"
	"  else rs \"$c\" && rm -f \"$c.pane-run\"; fi\n"
	" fi\n"
	" cl\n"
	" exit 0 ;;\n"
	"esac\n";
static const char kEfiTerm[] =
	"clear; echo \"EFI partitions (the password is asked for):\"; IFS=$(printf \"\\nx\"); IFS=${IFS%x}; "
	"L=($(diskutil list | grep -E \"^ +[0-9]+: +(EFI|[A-Za-z_]*FAT_32) \" | sed -e \"s/^ *[0-9]*: *//\" -e \"s/   */  /g\")); "
	"[ ${#L[@]} -gt 0 ] || { echo \"No EFI partition found.\"; exit; }; "
	"mp() { mount | sed -n \"s|^/dev/$1 on \\(.*\\) (.*|\\1|p\" | head -1; }; "
	"M=(); for x in \"${L[@]}\"; do m=$(mp ${x##* }); M[${#M[@]}]=\"$x${m:+  (mounted at $m)}\"; done; "
	"PS3=\"Number to mount or unmount (Ctrl-C quits): \"; select x in \"${M[@]}\"; do [ -n \"$x\" ] && break; done; "
	"[ -n \"$x\" ] || exit; d=${L[REPLY-1]##* }; case $d in disk[0-9]*s[0-9]*) ;; *) exit 1;; esac; "
	"if [ -n \"$(mp $d)\" ]; then sudo diskutil unmount $d; else "
	"sudo diskutil mount $d || { sudo mkdir -p /Volumes/EFI && sudo mount -t msdos /dev/$d /Volumes/EFI; }; "
	"m=$(mp $d); [ -n \"$m\" ] && open \"$m\"; fi";
static int efiIdOk(const char *s) {                 /* disk<n>s<n>, nothing else */
	if (strncmp(s, "disk", 4) || s[4] < '0' || s[4] > '9')
		return 0;
	s += 4;
	while (*s >= '0' && *s <= '9')
		s++;
	if (*s++ != 's' || *s < '0' || *s > '9')
		return 0;
	while (*s >= '0' && *s <= '9')
		s++;
	return *s == 0;
}
static int efiCmd(char *out, size_t n, const char *args) {
	size_t o = (size_t)snprintf(out, n, "/bin/sh -c '");
	for (const char *p = kEfiSh; *p; p++) {
		if (o + 8 >= n)
			return 0;
		if (*p == '\'') {
			memcpy(out + o, "'\\''", 4);
			o += 4;
		} else
			out[o++] = *p;
	}
	return (size_t)snprintf(out + o, n - o, "' efi %s", args) < n - o;
}
static int efiRoot(const char *cmd, char *out, size_t n) {
	char src[18000];                                /* gfxp1b: also runs on bgWork's thread */
	size_t o = (size_t)snprintf(src, sizeof(src), "do shell script \"");
	out[0] = 0;
	for (const char *p = cmd; *p; p++) {
		if (o + 64 >= sizeof(src))
			return -1;                             /* never a command cut short */
		if (*p == '"' || *p == '\\')
			src[o++] = '\\';
		src[o++] = *p;
	}
	snprintf(src + o, sizeof(src) - o, "\" with administrator privileges");
	CFStringRef s = CFStringCreateWithCString(0, src, kCFStringEncodingUTF8);
	if (!s)
		return -1;
	id as = m1(m0(C("NSAppleScript"), "alloc"), "initWithSource:", (id)s);
	CFRelease(s);
	id err = 0;
	id r = as ? ((id (*)(id, SEL, id *))objc_msgSend)(as, S("executeAndReturnError:"), &err) : 0;
	id rs = r ? m0(r, "stringValue") : 0;
	if (rs)
		CFStringGetCString((CFStringRef)rs, out, (CFIndex)n, kCFStringEncodingUTF8);
	long e = -1;
	if (!r && err) {
		CFStringRef k = CFStringCreateWithCString(0, "NSAppleScriptErrorNumber", kCFStringEncodingUTF8);
		id num = k ? m1(err, "objectForKey:", (id)k) : 0;
		if (k) CFRelease(k);
		e = num ? mGetLong(num, "longValue") : -1;
	}
	if (as)
		m0(as, "release");
	return r ? 0 : e == -128 ? -128 : -1;        /* gfxp1e: no AppKit here, efiRoot also runs on bgWork's thread */
}
static void appFront(void) {                       /* main thread only: back from the password dialog */
	mBool(m0(C("NSApplication"), "sharedApplication"), "activateIgnoringOtherApps:", 1);
}
/* where /dev/<id> is mounted ("" when it is not): the mount table, as the disk script reads it */
static int mntOf(const char *id, char *mnt, size_t n) {
	char line[1200], pre[40];
	mnt[0] = 0;
	if (!efiIdOk(id))
		return 0;
	snprintf(pre, sizeof(pre), "/dev/%s on ", id);
	FILE *f = popen("/sbin/mount", "r");
	if (!f)
		return 0;
	while (fgets(line, sizeof(line), f))
		if (!strncmp(line, pre, strlen(pre)) && !mnt[0]) {
			char *s = line + strlen(pre), *e = strstr(s, " (");
			if (e) *e = 0;
			if (s[0] != '/' || !strncmp(s, "/tmp/xpssmc-efi.", 16) || !strncmp(s, "/private/tmp/xpssmc-efi.", 24))
				continue;                          /* gfxp1g: a graphics edit's own private mount is not "mounted" */
			snprintf(mnt, n, "%s", s);
		}
	pclose(f);
	return mnt[0] != 0;
}
/* this laptop's EFI partition: the startup disk's first EFI (the disk script's "list" marks it with 1) */
static char *tabAfter(char *s) {                   /* the next tab in s, or 0 */
	for (; s && *s; s++)
		if (*s == '\t')
			return s;
	return 0;
}
static int efiBoot(char *id, size_t n) {
	char cmd[16000];                               /* pv19: not static, efiBoot also runs on the open-time thread */
	char line[1024];
	id[0] = 0;
	if (!efiCmd(cmd, sizeof(cmd), "list"))
		return 0;
	FILE *f = popen(cmd, "r");
	if (!f)
		return 0;
	while (fgets(line, sizeof(line), f)) {
		char *t1 = tabAfter(line), *t2 = t1 ? tabAfter(t1 + 1) : 0, *t3 = t2 ? tabAfter(t2 + 1) : 0;
		if (!t3 || t3[1] != '1' || id[0])
			continue;
		*t1 = 0;
		if (efiIdOk(line) && !strncmp(t1 + 1, "EFI", 3))
			snprintf(id, n, "%s", line);
	}
	pclose(f);
	return id[0] != 0;
}
static const char *const kToolPlain[6] = {"System Report", "Software Update", "Install EFI", "Collect Logs", "Mount EFI",
	"USB Installer"};
static const char *const kToolTip[6];              /* tip3: defined with System > Tools below */
static void toolTitles(void) {
	for (int v = 0; v < 2; v++)
		for (int i = 0; i < 6; i++) {
			id b = gToolBtn[v][i];
			if (!b)
				continue;
			char t[64];
			const char *p = i == 4 && gEfiUp && !gOptDown ? "Unmount EFI" : kToolPlain[i];
			snprintf(t, sizeof(t), i == 1 || i == 2 || i == 3 || (gOptDown && i == 4) ? "%s\xE2\x80\xA6" : "%s", p);   /* pv4 (X13c) */
			setStr(b, "setTitle:", t);
			if (i == 4)                                /* tip3: the tip says what this click does */
				setStr(b, "setToolTip:", gOptDown ? "Opens Terminal with a list of every EFI partition, to mount or unmount one." :
					gEfiUp ? "Puts the EFI partition away again. Close its files first." : kToolTip[4]);
		}
}
static void bgKick(int job);
static void efiState(void) {                       /* the Mount EFI title: looked up when the pane is shown and per click */
	if (!gEfiId[0]) {                              /* pv19 (owner 17 Dec: pane opens on 26): diskutil list + info
		                                              for every disk took seconds on the main thread while System Settings'
		                                              legacy host waited, and it gave up ("Couldn't communicate with a helper
		                                              application"). The lookup runs on its own thread now. */
		bgKick(1);
		gEfiUp = 0;
		toolTitles();
		return;
	}
	bgKick(5);                                     /* pv20: /sbin/mount on the background thread too */
	toolTitles();
}
static void efiStateSync(void) {                   /* the Mount EFI action only: it reports gEfiUp right away */
	char mnt[300];
	gEfiUp = gEfiId[0] && mntOf(gEfiId, mnt, sizeof(mnt));
	toolTitles();
}
/* an NSEvent local monitor (10.6+) for flagsChanged; a global block made by hand (this file is plain C, no -fblocks) */
struct OptBlock { void *isa; int flags, reserved; void *invoke; const void *desc; };
static const struct { unsigned long reserved, size; } kOptDesc = {0, sizeof(struct OptBlock)};
static struct OptBlock gOptBlk;
static id gOptMon;
static id optEvent(void *blk, id ev) {
	int o = ev && (mGetLong(ev, "modifierFlags") & (1L << 19)) != 0;
	if (o != gOptDown) {
		gOptDown = o;
		toolTitles();
	}
	return ev;
}
static void optWatch(int on) {
	id E = C("NSEvent");
	if (on && !gOptMon && responds(E, "addLocalMonitorForEventsMatchingMask:handler:")) {
		void *isa = dlsym((void *)-2, "_NSConcreteGlobalBlock");
		if (!isa)   /* sym-ok: checked */
			return;
		gOptBlk.isa = isa;
		gOptBlk.flags = 1 << 28;                   /* BLOCK_IS_GLOBAL */
		gOptBlk.invoke = (void *)optEvent;
		gOptBlk.desc = &kOptDesc;
		gOptMon = ((id (*)(id, SEL, unsigned long long, void *))objc_msgSend)(E,
			S("addLocalMonitorForEventsMatchingMask:handler:"), 1ULL << 12 /* NSFlagsChangedMask */, &gOptBlk);
	} else if (!on && gOptMon) {
		m1(E, "removeMonitor:", gOptMon);
		gOptMon = 0;
	}
	if (!on)
		optReset();
}
/* 1210j: a Collect Logs.app is ours only when its Info.plist names the XPS collector (CLKinds collect-xps-logs); the
   Acer package's copy (Acer kinds) says "the log collectors are not on this Hackintosh" here */
static int toolOk(const char *app, const char *name) {
	char p[1300], l[512];
	if (access(app, 0) != 0)
		return 0;
	if (strcmp(name, "Collect Logs.app"))
		return 1;
	snprintf(p, sizeof(p), "%s/Contents/Info.plist", app);
	FILE *f = fopen(p, "r");
	int ok = 0;
	while (f && !ok && fgets(l, sizeof(l), f))
		ok = strstr(l, "collect-xps-logs") != 0;
	if (f) fclose(f);
	return ok;
}
static int toolApp(id self, const char *name) {    /* the XPSSMC support folder, /Applications, ~/Applications, Resources */
	char p[1200];
	const char *home = getenv("HOME");
	snprintf(p, sizeof(p), XPS_SUPPORT "%s", name);
	if (toolOk(p, name) && openAppPath(p))
		return 1;
	snprintf(p, sizeof(p), "/Applications/%s", name);
	if (toolOk(p, name) && openAppPath(p))
		return 1;
	snprintf(p, sizeof(p), "%s/Applications/%s", home ? home : "", name);
	if (toolOk(p, name) && openAppPath(p))
		return 1;
	id rp = m0(m0(self, "bundle"), "resourcePath");
	if (!rp || !CFStringGetCString((CFStringRef)rp, p, sizeof(p) - 120, kCFStringEncodingUTF8))
		return 0;
	snprintf(p + strlen(p), sizeof(p) - strlen(p), "/%s", name);
	return toolOk(p, name) && openAppPath(p);       /* 1210j: build-xps.command puts Collect Logs.app here too */
}
#define LSU_DIR "/Library/Application Support/Acer5920G/EFI-Installer/"   /* extras7f: where the updater looks for itself */
static void swUpdateOld(id self) {                 /* Option-click: the updater for older macOS (10.12 - 10.15 here) */
	static const char sh[] = LSU_DIR "Extras/update-old-macos.command";
	if ((access(LSU_DIR "Legacy Software Update.app", 0) == 0 && openAppPath(LSU_DIR "Legacy Software Update.app")) ||
	    toolApp(self, "Legacy Software Update.app")) {
		note("Legacy Software Update opened in its own window.");
		return;
	}
	if (access(sh, 0) != 0 || !safePath(sh)) {
		note("The updater for older macOS is not installed yet. Install XPS EFI > Install Everything adds it.");
		return;
	}
	note(termRun("clear; exec /bin/bash \"" LSU_DIR "Extras/update-old-macos.command\"") ?
		"The updater for older macOS runs in Terminal. It asks for your password and what to install." :
		termWhy("Terminal could not be opened for the updater."));
}
static int htBusy(void) { return gBgBusy[8] || gHtRan || access(HT_FILE, 0) == 0; }   /* the file: also a test another pane started */
static const char *htBusyWhy(void) {
	return gBgBusy[8] && gHtVerb ? "A setting is still being changed. Try again in a moment." :
		"A hibernation test is running or being checked. Try again after it.";
}
static void hibSwSync(void) {                      /* refresh, all views */
	int show = gHibMode[0] && !gPreview;
	for (int m = 0; m < 3; m++) {
		if (!gHibSw[m])
			continue;
		mBool(gHibSw[m], "setHidden:", !show);
		if (uiToggleLabel(gHibSw[m]) && uiToggleLabel(gHibSw[m]) != gHibSw[m])
			mBool(uiToggleLabel(gHibSw[m]), "setHidden:", !show);
		mBool(gHibTxt[m], "setHidden:", !show);
		if (!gBgBusy[8] && !gHibWait)              /* the click stays visible until the script has answered */
			uiToggleSet(gHibSw[m], !hibIs("off"));
		uiToggleEnable(gHibSw[m], show && !htBusy() && !gHibWait);
		setStr(gHibTxt[m], "setStringValue:", gHibSay);
		setStr(gHibTxt[m], "setToolTip:", gHibSay);
	}
}
static void mountEfi(id self, SEL _cmd, id sender) {
	static char cmd[16000];
	char a[64], m[600], mnt[300], out[300];
	int up = gEfiUp;                               /* what the button said when it was clicked */
	if (htBusy()) {                                /* ddc1i (H3), ddc1k (N2): the laptop may be about to power off */
		note(htBusyWhy());
		return;
	}
	if (optClick()) {                              /* any EFI partition, chosen in Terminal */
		note(termRun(kEfiTerm) ? "Mount EFI in Terminal: type the number of the EFI partition to mount or unmount." :
			termWhy("Terminal could not be opened for Mount EFI."));
		return;
	}
	if (gBgBusy[6]) {                              /* gfxp1e: never mount/unmount under a running EFI edit */
		note("Still changing the start-up EFI. Try Mount EFI again in a moment.");
		return;
	}
	gEfiId[0] = 0;                                 /* fresh: disk numbers change when disks come and go */
	if (!efiBoot(gEfiId, sizeof(gEfiId))) {
		efiStateSync();
		note("This laptop\xE2\x80\x99" "s EFI partition was not found (Option-click lists every EFI partition).");
		return;
	}
	int mounted = mntOf(gEfiId, mnt, sizeof(mnt));
	if (mounted && up) {
		snprintf(a, sizeof(a), "unmount %s", gEfiId);
		int r = efiCmd(cmd, sizeof(cmd), a) ? efiRoot(cmd, out, sizeof(out)) : -1;
		appFront();
		efiStateSync();
		note(r == -128 ? "Unmount EFI cancelled: no password was given." : gEfiUp ?
			"The EFI partition could not be unmounted: is a file on it still open?" : "The EFI partition is unmounted.");
		return;
	}
	if (mounted) {
		efiStateSync();
		snprintf(m, sizeof(m), openWith(mnt, 0) ? "The EFI partition was mounted already (%s): opened in the Finder." :
			"The EFI partition is mounted at %s.", mnt);
		note(m);
		return;
	}
	snprintf(a, sizeof(a), "mount %s %u %u", gEfiId, getuid(), getgid());
	int r = efiCmd(cmd, sizeof(cmd), a) ? efiRoot(cmd, out, sizeof(out)) : -1;
	appFront();
	efiStateSync();
	if (r == -128) {
		note("Mount EFI cancelled: no password was given.");
		return;
	}
	if (r || !mntOf(gEfiId, mnt, sizeof(mnt))) {
		note("The EFI partition could not be mounted.");
		return;
	}
	snprintf(m, sizeof(m), openWith(mnt, 0) ? "The EFI partition is mounted at %s and open in the Finder. Unmount EFI puts it "
		"away again." : "The EFI partition is mounted at %s. Unmount EFI puts it away again.", mnt);
	note(m);
}
/* ==== end tools7f */
static void collectTerminal(id self) {
	char p[1024];
	if (!resPath(self, "collect-xps-logs", p, sizeof(p)) || !safePath(p) || !openWith(p, "Terminal"))
		note("The log collector could not be opened.");
	else
		note("Collecting in Terminal (about a minute). The folder and its zip go to the Downloads folder.");
}
/* pv16 (Acer ui-7m-b parity): Launch Services' "yes" is not proof; 3 s later the app must be running, else Terminal */
static void collectCheck(id self, SEL _cmd, id arg) {
	id apps = m0(m0(C("NSWorkspace"), "sharedWorkspace"), "runningApplications");
	long n = apps ? mGetLong(apps, "count") : 0;
	for (long i = 0; i < n; i++) {
		id nm = m0(mIdx(apps, "objectAtIndex:", i), "localizedName");
		const char *c = nm ? (const char *)m0(nm, "UTF8String") : 0;
		if (c && !strcmp(c, "Collect Logs"))
			return;
	}
	collectTerminal(self);
}
static void collectLogs(id self, SEL _cmd, id sender) {
	char p[1024];
	if (!optClick() && toolApp(self, "Collect Logs.app")) {   /* tools7f: the window app first */
		note("Collect Logs opened. Click Collect in its window; the result goes to the Downloads folder.");
		((void (*)(id, SEL, SEL, id, double))objc_msgSend)(self, S("performSelector:withObject:afterDelay:"), S("collectCheck:"), (id)0, 3.0);
		optReset();
		return;
	}
	if (!resPath(self, "collect-xps-logs", p, sizeof(p)) || !safePath(p) || !openWith(p, "Terminal"))
		note("The log collector could not be opened.");
	else
		note("Collecting in Terminal (about a minute). The folder and its zip go to the Downloads folder.");
	optReset();
}

/* ---- 2.8.5: state dots. macOS's own status images (NSStatusAvailable / PartiallyAvailable / Unavailable / None, the
   ones Network and Sharing show), so the dot is drawn by the macOS that runs the pane and looks like its own on 13, 14,
   15 and 26 (and the older systems the pane still starts on). Top right of a section header, a short word left of
   it; the tool tip says it in a sentence. */
enum { DOT_NONE, DOT_GREEN, DOT_AMBER, DOT_RED };
static void dotAt(id view, CGFloat x, id *dot, id *word) {   /* after section(): its header line */
	CGFloat y = gHdrY;
	CGFloat wx = x + COL_W - 170;                  /* pv6: never under the title */
	if (gHdrT) {
		NSRect tf = ui_rect(gHdrT, "frame");
		if (tf.origin.x + tf.size.width + 6 > wx)
			wx = tf.origin.x + tf.size.width + 6;
	}
	*word = keep(label(view, R(wx, y + 1, x + COL_W - 18 - wx, 15), "", 11.0, 0, grey(0.42), 1));
	id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(x + COL_W - 14, y + 1, 14, 14));
	mLong(iv, "setImageScaling:", 0);              /* proportionally down: the image's own size up to 14 pt */
	m1(view, "addSubview:", iv);
	*dot = keep(iv);
	m0(iv, "release");
}
static void dotSet(id dot, id word, int state, const char *text, const char *tipText) {
	static const char *const img[4] = {"NSStatusNone", "NSStatusAvailable", "NSStatusPartiallyAvailable", "NSStatusUnavailable"};
	if (!dot)
		return;
	if (state < DOT_NONE || state > DOT_RED)
		state = DOT_NONE;
	CFStringRef nm = CFStringCreateWithCString(0, img[state], kCFStringEncodingUTF8);
	id im = nm ? m1(C("NSImage"), "imageNamed:", (id)nm) : 0;
	if (nm) CFRelease(nm);
	if (m0(dot, "image") != im)
		m1(dot, "setImage:", im);
	setStr(word, "setStringValue:", text);
	setStr(dot, "setToolTip:", tipText);
	setStr(word, "setToolTip:", tipText);
}

/* ---- XPS 9550: the RTS525A SD card reader (registry only; XPSSMC.kext adds its sleep / wake check)
   2.8.5 (owner, same as Thunderbolt): the full view says it in plain words
   (Reader, Card, Card speed, Disk), the Debug view keeps every technical row; "Tests" became Tools with the last
   command; the 0.9.42 paragraph is gone. ---- */
static const char *kSdRow[10] = {"Reader", "Connection", "Driver", "DMA mapping", "Card", "Card speed", "Card errors",
	"Eject menu", "Sleep / wake check", "Volume"};
/* tip1: each row's tool tip, on its value field: [0] Full, [1] Debug. Card's ([4]) and Debug's Eject menu are written
   by sdRefresh; [8] is the Last check text. */
static const char *const kSdTip[2][10] = {
	{"Whether the card reader is working.", 0, 0, 0, 0, "How fast this card can exchange data with the laptop.", 0, 0,
	 "How the reader\xE2\x80\x99" "s last self-check went, after start, sleep or wake.", 0},
	{"The reader\xE2\x80\x99" "s PCI device (Realtek RTS525A), or that it is missing from the bus.",
	 "The reader\xE2\x80\x99" "s PCIe link: up or down, speed and width.",
	 "The kernel driver attached to the reader.",
	 "Which DMA mapper the reader\xE2\x80\x99" "s driver uses, and whether AppleVTD is on.", 0,
	 "The bus mode the card runs in: Default, High speed or UHS-I.",
	 "How many times the reader or a card failed to start since the laptop started.", 0, 0,
	 "The card\xE2\x80\x99" "s disk device, once macOS has one."}};
#include "xps_devices.inc"                       /* pv8: USB, Displays, plugged-in lists */
static void tabSD(id v) {
	CGFloat y = section(v, COL_L, 6, "SD card reader", MON_ICON_SDCARD);
	dotAt(v, COL_L, &gU->sdDot, &gU->sdWord);
	if (DBG) {
		for (int i = 0; i < 8; i++)
			y = rowAt(v, COL_L, y, kSdRow[i], &gU->sdV[i], 100);
		y = rowAt(v, COL_L, y, kSdRow[9], &gU->sdV[9], 100);
	} else {
		y = rowAt(v, COL_L, y, "Reader", &gU->sdV[0], 100);
		y = rowAt(v, COL_L, y, "Card", &gU->sdV[4], 100);
		y = rowAt(v, COL_L, y, "Card speed", &gU->sdV[5], 100);   /* lay3: no "Disk" row here (a device name); Debug has "Volume" */
	}
	y += 4;                                        /* pv8: no graph (owner) */
	{
		int m = (int)(gU - gUIs);
		gSdOpen[m][0] = keep(button(v, R(COL_L - 4, y, (COL_W + 8) / 2 - 2, 26), "Show in Finder", "sdOpen:", 0));
		gSdOpen[m][1] = keep(button(v, R(COL_L - 2 + (COL_W + 8) / 2, y, (COL_W + 8) / 2 - 2, 26), "Eject Card", "sdOpen:", 1));
		setStr(gSdOpen[m][0], "setToolTip:", "Opens the card in a Finder window.");
		setStr(gSdOpen[m][1], "setToolTip:", "Ejects the card so it can be taken out safely.");
		mBool(gSdOpen[m][0], "setEnabled:", gSdMedia[0] != 0);
		mBool(gSdOpen[m][1], "setEnabled:", gSdMedia[0] != 0);
		y += 32;
	}
	endCard(v, y);
	CGFloat yr = section(v, COL_R, 6, "Last check", MON_ICON_SDCARD);
	gU->sdV[8] = keep(wrapped(v, R(COL_R - 2, yr, COL_W + 4, DBG ? 96 : 64), DASH));
	for (int i = 0; i < 10; i++)                   /* tip1 */
		if (gU->sdV[i] && kSdTip[DBG][i])
			setStr(gU->sdV[i], "setToolTip:", kSdTip[DBG][i]);
	yr += DBG ? 100 : 68;
	endCard(v, yr);
	yr = section(v, COL_R, yr + 10, "Tools", MON_ICON_SDCARD);
	/* lay1: "Power Saving Off" lasts until the next restart, a test; the switch below is the setting. Reset Reader is
	   the plain fix and has the row to itself outside Debug. */
	gU->sdBtn[0] = DBG ? button(v, R(COL_R - 4, yr, (COL_W + 8) / 2 - 2, 26), "Power Saving Off", "sdPick:", 0) : 0;
	gU->sdBtn[1] = button(v, DBG ? R(COL_R - 2 + (COL_W + 8) / 2, yr, (COL_W + 8) / 2 - 2, 26) : R(COL_R - 4, yr, COL_W + 8, 26),
		"Reset Reader", "sdPick:", 1);
	if (gU->sdBtn[0])
		setStr(gU->sdBtn[0], "setToolTip:", "Keeps the reader from saving power until the next restart. Try it when a card "
		"stops working while you use it.");
	setStr(gU->sdBtn[1], "setToolTip:", "Turns the reader off and on again. Try it when a card does not show up.");
	yr += 30;
	gU->sdAuto = toggle(v, R(COL_R - 2, yr, COL_W + 1, 22), "Keep the card reader always ready", "sdAuto:", 0);
	uiToggleTip(gU->sdAuto, "Stops the reader from dozing off, so cards start reliably. Uses a little more battery.");
	yr += 26;
	if (DBG)                                       /* lay1 */
		yr = rowAt(v, COL_R, yr, "Last command", &gU->sdCmd, 100);
	endCard(v, yr);
}

/* "after wake #1: config ok, link up ..." -> "Reader OK after the last wake." */
static void sdCheckFriendly(char *out, size_t n) {
	const char *c = gR.sd_check, *colon = strstr(c, ":");
	char when[64] = "";
	if (colon && colon - c < (long)sizeof(when)) {
		memcpy(when, c, (size_t)(colon - c));
		when[colon - c] = 0;
	}
	const char *w = !when[0] ? "" : strstr(when, "wake") ? " after the last wake" : strstr(when, "before sleep") ?
		" before the last sleep" : strstr(when, "start") ? " at startup" : strstr(when, "back") ? " after it came back" : "";
	if (!c[0])
		snprintf(out, n, "Not checked yet.");
	else if (strstr(c, "config ok") && strstr(c, "link up"))
		snprintf(out, n, "Last checked%s: the reader works.", w);
	else if (strstr(c, "no 10ec:525a") || strstr(c, "GONE"))
		snprintf(out, n, "The reader was not there%s. Reset Reader or a restart brings it back.", w);
	else if (strstr(c, "reader reset"))
		snprintf(out, n, "%s", strstr(c, "link UP") ? "Reader turned off and on again - it is back." :
			"Reader turned off and on again - it did not come back yet. A restart brings it back.");
	else
		snprintf(out, n, "Reader not answering%s.", w);
	if (gR.sd_auto[0]) {                           /* XPSSMC 1.4.8: it reset the reader by itself */
		size_t l = strlen(out);
		snprintf(out + l, n - l, " %s", strstr(gR.sd_auto, "still not starting") ?
			"The card did not start even after two resets: take it out and put it back in." :
			"The card did not start at first, so the reader was turned off and on again by itself.");
	}
}

static double gSdStart;                            /* pv3: when the card started "Starting" (0: not starting) */
static int sdDotState(const MonSD *sd, const char **word, const char **tipText) {
	if (!(sd->found && sd->driver[0] && sd->card == 1 && !(sd->media_bytes > 0)))
		gSdStart = 0;
	if (!sd->found) {
		*word = "Not found";
		*tipText = DBG ? "The SD card reader is not on the PCI bus. Reset Reader or a restart brings it back." :
			SIMPLE ? "The laptop can\xE2\x80\x99t find its card reader right now. A restart brings it back." :   /* tip1: no Reset Reader there */
			"The card reader was not found. Reset Reader or a restart brings it back.";   /* lay3 */
		return DOT_RED;
	}
	if (!sd->driver[0]) {
		*word = "No driver";
		*tipText = DBG ? "The reader is there but its driver (RealtekCardReader) is not loaded." :
			"The card reader is not ready. Open Install XPS EFI, install, then restart.";
		return DOT_RED;
	}
	if (gR.have_smc && gR.sd_link == 0) {
		*word = "Reconnecting";
		*tipText = "The reader\xE2\x80\x99" "s connection is down for the moment.";
		return DOT_AMBER;
	}
	if (sd->card == 1 && sd->media_bytes > 0) {
		*word = "Card ready";
		*tipText = "The card works: it shows in Finder.";
		return DOT_GREEN;
	}
	if (sd->card == 1 && !strncmp(sd->xps_card, "failed", 6)) {
		int gaveUp = strstr(gR.sd_auto, "still not starting") != 0 || !gR.have_smc;
		*word = gaveUp ? "Card won\xE2\x80\x99" "t start" : "Retrying";
		*tipText = !gaveUp ? "The card did not start at first; the reader is being turned off and on again." :
			SIMPLE ? "The card did not start. Take it out and put it back in." :   /* tip1: no Reset Reader there */
			"The card did not start. Take it out and put it back in, or press Reset Reader.";
		return gaveUp ? DOT_RED : DOT_AMBER;
	}
	if (sd->card == 1) {
		double now = CFAbsoluteTimeGetCurrent();
		if (!gSdStart)
			gSdStart = now;
		if (now - gSdStart > 30.0) {               /* pv3: never "Starting" for ever */
			*word = "Card not ready";
			*tipText = "The card has not shown up. Take it out and put it back in; Disk Utility shows cards macOS "
				"can\xE2\x80\x99t read.";
			return DOT_AMBER;
		}
		*word = "Starting";
		*tipText = "A card is in and is starting.";
		return DOT_AMBER;
	}
	*word = "Ready";
	*tipText = "The reader works. Put a card in and it shows in Finder.";
	return DOT_GREEN;
}

static void sdRefresh(void) {
	MonSD sd;
	char t[400];
	if (!gU->sdV[0] && !gU->sdV[4])
		return;
	pvSdRead(&sd);                                 /* pv1 */
	{
		const char *w = "", *tt = "";
		int st = sdDotState(&sd, &w, &tt);
		dotSet(gU->sdDot, gU->sdWord, st, w, tt);
		graphPush(G_SD, st == DOT_GREEN ? (sd.card == 1 ? 100 : 15) : st == DOT_AMBER ? 50 : MON_NA, MON_NA);   /* UI round 1 */
	}
	if (!DBG) {
		snprintf(t, sizeof(t), !sd.found ? "Not found" : !sd.driver[0] ? "No driver" : gR.have_smc && gR.sd_link == 0 ?
			"Reconnecting" : "Ready");
		setStr(gU->sdV[0], "setStringValue:", t);      /* tip1: its tool tip is kSdTip's, set once */
	} else
		setStr(gU->sdV[0], "setStringValue:", sd.found ? "Realtek RTS525A (PCI Express)" : "not found on the PCI bus");
	if (DBG) {
		if (!sd.found)
			snprintf(t, sizeof(t), DASH);
		else if (!sd.link_up && !sd.link_speed)
			snprintf(t, sizeof(t), "no link status");
		else
			snprintf(t, sizeof(t), "%s" MID "%s GT/s x%d", sd.link_up ? "up" : "DOWN", sd.link_speed == 1 ? "2.5" :
				sd.link_speed == 2 ? "5" : sd.link_speed == 3 ? "8" : "?", sd.link_width);
		setStr(gU->sdV[1], "setStringValue:", t);
		setStr(gU->sdV[2], "setStringValue:", sd.driver[0] ? sd.driver : "none loaded");
		if (!sd.driver[0])
			snprintf(t, sizeof(t), DASH);
		else if (sd.mapper[0])
			snprintf(t, sizeof(t), "%s%s", sd.mapper, sd.iommu == 1 ? " (AppleVTD)" : "");
		else
			snprintf(t, sizeof(t), sd.iommu == 1 ? "system mapper (old driver, AppleVTD on)" : "system mapper");
		setStr(gU->sdV[3], "setStringValue:", t);
	}
	mon_sd_text(&sd, t, sizeof(t));
	setStr(gU->sdV[4], "setStringValue:", t);
	snprintf(t, sizeof(t), "%s%s%s%s", sd.xps_card[0] ? "Driver: card " : "", sd.xps_card,
		sd.xps_mps[0] ? "\nMax Payload Size: " : "", sd.xps_mps);
	setStr(gU->sdV[4], "setToolTip:", DBG ? t : "Whether a card is in the slot, and how much it holds.");   /* tip1: Simple's row too */
	if (sd.card != 1 || na(sd.speed_mode))
		snprintf(t, sizeof(t), DASH);
	else if (DBG)
		snprintf(t, sizeof(t), "%s", sd.speed_mode == 2 ? "UHS-I (1.8 V)" : sd.speed_mode == 1 ? "High speed (3.3 V)" :
			"Default speed (3.3 V)");
	else
		snprintf(t, sizeof(t), "%s", sd.speed_mode == 2 ? "Fastest (UHS-I)" : sd.speed_mode == 1 ? "Fast (High Speed)" :
			"Normal (Default Speed)");
	setStr(gU->sdV[5], "setStringValue:", t);
	if (DBG) {
		if (na(sd.init_fail)) snprintf(t, sizeof(t), DASH); else snprintf(t, sizeof(t), "%d failed start%s", sd.init_fail, sd.init_fail == 1 ? "" : "s");
		if (!na(sd.xps_fails) && sd.xps_fails > 0) {
			size_t l = strlen(t);
			snprintf(t + l, sizeof(t) - l, "%s%d card start%s failed", l ? "; " : "", sd.xps_fails, sd.xps_fails == 1 ? "" : "s");
		}
		setStr(gU->sdV[6], "setStringValue:", t);
		setStr(gU->sdV[7], "setStringValue:", na(sd.ejectable) ? DASH : sd.ejectable ? "shown (the slot is hot-plug capable)" : "hidden");
	}
	if (!gR.have_smc)
		snprintf(t, sizeof(t), DBG ? "XPSSMC.kext not loaded (it adds the sleep / wake check)." :
			"Not checked: the XPSSMC driver is not running. Install XPS EFI (System tab) adds it.");
	else if (DBG)
		snprintf(t, sizeof(t), "%s%s%s", gR.sd_check[0] ? gR.sd_check : DASH, gR.sd_auto[0] ? "\nAuto reset: " : "", gR.sd_auto);
	else
		sdCheckFriendly(t, sizeof(t));
	setStr(gU->sdV[8], "setStringValue:", t);       /* lay3: no raw check string as a tool tip outside Debug */
	if (sd.media_bytes > 0)
		snprintf(t, sizeof(t), DBG ? "/dev/%s" : "%s", sd.media[0] ? sd.media : "?");
	else
		snprintf(t, sizeof(t), DASH);
	setStr(gU->sdV[9], "setStringValue:", t);
	snprintf(gSdMedia, sizeof(gSdMedia), "%s", sd.media_bytes > 0 ? sd.media : "");   /* pv8: Show in Finder / Eject */
	if (gU->sdCmd) {                               /* lay1: Debug only */
		setStr(gU->sdCmd, "setStringValue:", gCmdPage == 1 && gR.cmd_result[0] ? gR.cmd_result : "None yet");   /* shots1 */
		setStr(gU->sdCmd, "setToolTip:", gCmdPage == 1 && gR.cmd_result[0] ? gR.cmd_result : "The answer to this page\xE2\x80\x99" "s last command");
	}
	if (gU->sdBtn[0])
		mBool(gU->sdBtn[0], "setEnabled:", gR.have_smc && sd.found);
	mLong(gU->sdAuto, "setState:", mon_pref_get_int("SdPmOffAuto", 0, 1, 0));
	mBool(gU->sdBtn[1], "setEnabled:", gR.have_smc);
	if (DBG && gR.sd_pm[0])
		setStr(gU->sdV[7], "setToolTip:", gR.sd_pm);
}

/* ---- XPS 9550: Thunderbolt / USB-C (Alpine Ridge behind RP15). XPSSMC reads it.
   2.8.5:
    the full view has four plain rows and a state
   dot; the Debug view keeps the technical rows, the test stage and the firmware trace. ---- */
static const char *kTbRow[9] = {"Root port (RP15)", "Bus range", "Alpine Ridge switch", "Thunderbolt (NHI)",
	"Type-C USB", "Force power", "Apple driver", "Setting", "Last command"};
static void tabTB(id v) {
	CGFloat y = section(v, COL_L, 6, DBG ? "Thunderbolt / Type-C" : "Thunderbolt & USB-C", MON_ICON_BOLT);
	dotAt(v, COL_L, &gU->tbDot, &gU->tbWord);
	if (DBG) {
		static const char *dt[7] = {0,                 /* tip2: one per row; rows 0 and 4 also get theirs in tbRefresh */
			"PCI bus numbers behind the root port, first to last.",
			"Whether the Thunderbolt chip\xE2\x80\x99" "s PCI bridges are on the bus, and how many.",
			"The Thunderbolt host controller (8086:1575) and the driver attached to it.",
			"The port\xE2\x80\x99" "s USB controller (8086:15b5) and the driver attached to it.",
			"Dell\xE2\x80\x99" "s force-power switch for the Thunderbolt chip, as last read.",
			"Whether Apple\xE2\x80\x99" "s Thunderbolt driver is running, and on how many controllers."};
		for (int i = 0; i < 7; i++) {
			y = rowAt(v, COL_L, y, kTbRow[i], &gU->tbV[i], 130);
			if (dt[i])
				setStr(gU->tbV[i], "setToolTip:", dt[i]);
		}
	} else {
		static const char *fr[2] = {"Thunderbolt", "USB-C devices"};   /* lay3: Port chip and Port power are Debug readings */
		static const char *ft[2] = {"Whether Thunderbolt devices work on the USB-C port right now.",   /* tip2: also before the first reading */
			"Whether USB devices on the USB-C port work, also through a dock."};
		for (int i = 0; i < 2; i++) {
			y = rowAt(v, COL_L, y, fr[i], &gU->tbV[i], 110);
			setStr(gU->tbV[i], "setToolTip:", ft[i]);
		}
	}
	endCard(v, y);                                 /* pv8: no graph */
	if (DBG) {
		gU->tbLast = keep(wrapped(v, R(COL_L - 2, y + 10, COL_W + 4, 150), DASH));   /* 2.7.6: the firmware's own steps */
		setStr(gU->tbLast, "setToolTip:", "What the laptop\xE2\x80\x99" "s firmware did last for Thunderbolt (SSDT-TBDBG, the installer\xE2\x80\x99" "s "
			"Thunderbolt setting). Every line is also in the kernel log, starting with \"XPSSMC: ACPI:\".");
	}
	CGFloat yr = section(v, COL_R, 6, "Tools", MON_ICON_KEY);
	if (DBG)
		yr = rowAt(v, COL_R, yr, kTbRow[7], &gU->tbV[7], 100);
	yr = xsetRow(v, COL_R, yr, 2);
	static const char *title[4] = {"Refresh", "Force Power On", "Force Power Off", "Reset Port"};
	static const char *tip[4] = {"Reads everything again now.",
		"Wakes the port\xE2\x80\x99" "s Thunderbolt chip with nothing plugged in. For Thunderbolt tests (Install XPS EFI > Thunderbolt > On).",
		"Lets the port\xE2\x80\x99" "s Thunderbolt chip sleep again. For troubleshooting; never needed before sleep.",
		"Turns the USB-C port off and on again, like replugging everything. For troubleshooting."};
	CGFloat bw = (COL_W + 8) / 2.0;
	int nb = DBG ? 4 : 0;                          /* ddc1r (owner); lay3: Refresh too, the page reads the port by itself */
	for (int i = 0; i < nb; i++) {
		gU->tbBtn[i] = keep(button(v, R(COL_R - 4 + (i % 2) * bw, yr + 4 + (i / 2) * 28, DBG ? bw : 2 * bw, 26), title[i], "tbPick:", i));
		setStr(gU->tbBtn[i], "setToolTip:", tip[i]);
	}
	if (nb)
		yr += 4 + (nb + 1) / 2 * 28 + 4;                      /* pv8: Detect Displays and its switch moved to Devices > Displays */
	if (DBG)                                       /* lay1: "Last command" */
		yr = rowAt(v, COL_R, yr, kTbRow[8], &gU->tbV[8], 100);
	endCard(v, yr);
	yr = devListCard(v, COL_R, yr + 10, "Plugged in", MON_ICON_PLUG, &gTbL[(int)(gU - gUIs)], &gDR[(int)(gU - gUIs)][1], 110,
		"What is plugged into the USB-C port. Indented lines are chained behind the device above.");
	endCard(v, yr);
	devRefresh(1);
}

static int tbDotState(const char **word, const char **tipText) {
	if (!gR.have_smc || na(gR.tb_present)) {
		*word = "Unknown";
		*tipText = DBG ? "XPSSMC.kext is not loaded, so the port\xE2\x80\x99" "s state is not known." :
			"The port\xE2\x80\x99" "s state is not known. Open Install XPS EFI, install, then restart.";   /* tip2 */
		return DOT_NONE;
	}
	if (!gR.tb_present) {
		*word = "Not found";
		*tipText = DBG ? "The USB-C port\xE2\x80\x99" "s controller is not on the PCI bus. A restart brings it back." :
			"The USB-C port was not found. A restart brings it back.";   /* lay3 */
		return DOT_RED;
	}
	int usb = gR.tb_xhc == 1 && gR.tb_xhc_drv[0];
	if (gR.tb_ctl > 0 && !gR.tb_bb[0]) {
		*word = "Working";
		*tipText = "Thunderbolt and USB-C work: docks, displays, drives and USB devices.";
		return DOT_GREEN;
	}
	if (gR.tb_ctl > 0) {
		*word = "Partly working";
		*tipText = "Thunderbolt works, but the device plugged in works as USB only (Thunderbolt 2 adapters cannot work on "
			"this laptop).";
		return DOT_AMBER;
	}
	if (gR.tb_nhi == 1) {
		*word = "Starting";
		*tipText = "The Thunderbolt chip is there; macOS\xE2\x80\x99" "s Thunderbolt driver is starting.";
		return DOT_AMBER;
	}
	if (usb) {
		*word = "USB only";
		*tipText = "USB-C devices work; Thunderbolt is not running.";
		return DOT_AMBER;
	}
	if (gR.tb_ridge > 0) {
		*word = "Not working";
		*tipText = DBG ? "The port\xE2\x80\x99" "s chip is awake but neither Thunderbolt nor USB-C is working. Reset Port or a restart may help." :
			"The port is awake, but Thunderbolt and USB devices don\xE2\x80\x99" "t work on it. A restart may help.";   /* tip2: Reset Port is Debug's */
		return DOT_RED;
	}
	*word = "Asleep";
	*tipText = "Nothing needs the port: its chip sleeps to save battery and wakes when something is plugged in.";
	return DOT_GREEN;
}

static void tbRefresh(void) {
	char t[200];
	if (!gU->tbV[0])
		return;
	{
		const char *w = "", *tt = "";
		int st = tbDotState(&w, &tt);
		dotSet(gU->tbDot, gU->tbWord, st, w, tt);
		graphPush(G_TB, !gR.have_smc || na(gR.tb_present) || !gR.tb_present ? MON_NA :      /* UI round 1: chip awake */
			gR.tb_ridge > 0 ? 100 : !na(gR.tb_lnk) && (gR.tb_lnk & 0x2000) ? 50 : 15, MON_NA);   /* verify pass: as the Port chip row */
	}
	int rows = DBG ? 7 : 4;
	if (!gR.have_smc || na(gR.tb_present)) {
		for (int i = 0; i < rows; i++)
			setStr(gU->tbV[i], "setStringValue:", i ? DASH : DBG ? "Needs XPSSMC 1.2.0" : "Driver not running");
	} else if (!DBG) {
		int usb = gR.tb_xhc == 1 && gR.tb_xhc_drv[0];
		setStr(gU->tbV[0], "setStringValue:", gR.tb_ctl > 0 ? "Working" : gR.tb_nhi == 1 ? "Starting" :
			gR.tb_ridge > 0 ? "Not running" : "Off");
		setStr(gU->tbV[0], "setToolTip:", "Whether Thunderbolt devices work on the USB-C port right now.");   /* lay3: the driver's text is Debug's */
		if (gR.tb_bb[0])                           /* 2.8.4: a device whose alternate mode the port did not enter */
			snprintf(t, sizeof(t), "%s works as USB only", gR.tb_bb);
		else
			snprintf(t, sizeof(t), "%s", usb ? "Working" : gR.tb_xhc == 1 ? "Found, no driver" : gR.tb_ridge > 0 ?
				"Not working" : "Ready when plugged in");
		setStr(gU->tbV[1], "setStringValue:", t);
		setStr(gU->tbV[1], "setToolTip:", gR.tb_bb[0] ? "This device works as USB only: Thunderbolt 1 and 2 adapters can\xE2\x80\x99" "t "
			"work on this laptop." : "Whether USB devices on the USB-C port work, also through a dock.");   /* tip2 */
		setStr(gU->tbV[2], "setStringValue:", gR.tb_ridge > 0 ? "Awake" : !na(gR.tb_lnk) && (gR.tb_lnk & 0x2000) ?
			"Waking up" : "Asleep (saves battery)");
		setStr(gU->tbV[2], "setToolTip:", "The Thunderbolt chip behind the USB-C port (Intel Alpine Ridge).");
		setStr(gU->tbV[3], "setStringValue:", gR.tb_fp == 1 ? "On" : gR.tb_fp == 0 ? "Off (turns on when needed)" : "Not read yet");
		setStr(gU->tbV[3], "setToolTip:", "Power to the port\xE2\x80\x99" "s chip while nothing is plugged in (Dell\xE2\x80\x99" "s force power).");
	} else {
		int up = !na(gR.tb_lnk) && (gR.tb_lnk & 0x2000);
		if (!gR.tb_present) snprintf(t, sizeof(t), "not found");
		else snprintf(t, sizeof(t), "%s" MID "%s GT/s x%d", up ? "link up" : "no link", (gR.tb_lnk & 0xF) == 1 ? "2.5" :
			(gR.tb_lnk & 0xF) == 2 ? "5" : (gR.tb_lnk & 0xF) == 3 ? "8" : "?", (gR.tb_lnk >> 4) & 0x3F);
		setStr(gU->tbV[0], "setStringValue:", t);
		if (gR.tb_sub > gR.tb_sec) snprintf(t, sizeof(t), "%d \xE2\x80\x93 %d", gR.tb_sec, gR.tb_sub);
		else snprintf(t, sizeof(t), "%d (nothing behind it)", gR.tb_sec);
		setStr(gU->tbV[1], "setStringValue:", t);
		if (gR.tb_ridge > 0) snprintf(t, sizeof(t), "on the bus (%d bridge%s)", gR.tb_ridge, gR.tb_ridge == 1 ? "" : "s");
		else snprintf(t, sizeof(t), "not on the bus");
		setStr(gU->tbV[2], "setStringValue:", t);
		snprintf(t, sizeof(t), gR.tb_nhi == 1 ? "8086:1575, %s" : "not on the bus", gR.tb_nhi_drv);
		setStr(gU->tbV[3], "setStringValue:", t);
		snprintf(t, sizeof(t), gR.tb_xhc == 1 ? "8086:15b5, %s" : "not on the bus", gR.tb_xhc_drv);
		if (gR.tb_bb[0]) {
			size_t tl = strlen(t);
			snprintf(t + tl, sizeof(t) - tl, "; %s: USB only (Thunderbolt mode not offered)", gR.tb_bb);
		}
		setStr(gU->tbV[4], "setStringValue:", t);
		setStr(gU->tbV[4], "setToolTip:", gR.tb_bb[0] ? "The port did not enter Thunderbolt mode for this device. Thunderbolt 1 "
			"and 2 adapters can\xE2\x80\x99" "t work on this laptop." :
			"The port\xE2\x80\x99" "s USB controller (8086:15b5) and the driver attached to it.");   /* tip2 */
		setStr(gU->tbV[5], "setStringValue:", gR.tb_fp == 1 ? "on" : gR.tb_fp == 0 ? "off" : "not read yet");
		snprintf(t, sizeof(t), gR.tb_ctl > 0 ? "running (%d controller%s)" : "not running", gR.tb_ctl,
			gR.tb_ctl == 1 ? "" : "s");
		setStr(gU->tbV[6], "setStringValue:", t);
		setStr(gU->tbV[0], "setToolTip:", gR.tb_text);
	}
	int test = gR.tb_test == 1;
	if (gU->tbLast) {
		char t[700];
		snprintf(t, sizeof(t), "Firmware trace: %s", gR.tb_acpi[0] ? gR.tb_acpi :
			test ? "nothing yet - plug something into the USB-C port" : "off (Install XPS EFI > Thunderbolt > On turns it on)");
		setStr(gU->tbLast, "setStringValue:", t);
		char tt[1500];                                 /* 2.7.9: the firmware's settings and the last port reset */
		snprintf(tt, sizeof(tt), "Dell firmware\xE2\x80\x99" "s Thunderbolt settings: %s\n\nDell\xE2\x80\x99" "s hot-plug SMI: %s\n\n"
			"The Ridge at the last wake: %s\n\n"
			"Last USB-C port reset: %s\n\nConnection manager: %s\n\nFirmware trace: %s",
			gR.tb_fw[0] ? gR.tb_fw : "not read (XPSSMC 1.3.5+ with Thunderbolt on)",
			gR.tb_smi[0] ? gR.tb_smi : "not changed (XPSSMC 1.4.2 with Thunderbolt on turns it off)",
			gR.tb_wake[0] ? gR.tb_wake : "no wake yet (XPSSMC 1.4.4 with Thunderbolt on)",
			gR.tb_reset[0] ? gR.tb_reset : "none this boot", gR.tb_icm[0] ? gR.tb_icm : "- (only with Thunderbolt on)",
			gR.tb_acpi[0] ? gR.tb_acpi : "-");
		setStr(gU->tbLast, "setToolTip:", tt);
	}
	if (gU->tbV[7]) {   /* 2.7.7: the installer's Thunderbolt test stage this boot runs (Debug view only since 2.8.5) */
		int hp = strstr(gR.tb_tables, "TBHP") != 0, dbg = strstr(gR.tb_tables, "TBDBG") != 0;
		int nat = strstr(gR.tb_tables, "TBNAT") != 0;  /* 2.8.0: stage 4 */
		const char *cs = strstr(gSys.cfg, "Thunderbolt stage ");      /* 1.3.5: the installer writes it to xpssmc-config */
		int c3 = cs && cs[18] == '3';
		const char *st = !test ? "Off" : nat ? (gR.tb_ctl > 0 ? "On, running" :   /* shots1: fits */
			"On, not up yet") : gR.tb_ctl > 0 ? "Older test (Apple driver on)" :
			c3 ? "Older test (Apple driver not started)" : hp ? "Older test (marked Thunderbolt)" :
			dbg ? "Older test (watch only)" : "test buttons only";
		char st2[160];                                 /* 2.7.9: whether macOS took the Thunderbolt path */
		snprintf(st2, sizeof(st2), "%s%s", st, gR.tb_pcitb == 1 ? (gR.tb_tunnel > 0 ? (gR.tb_xtun == 1 ?
			" - macOS: tunnel, USB-C tunnelled" : " - macOS: tunnel") : " - macOS: Thunderbolt port") : "");
		setStr(gU->tbV[7], "setStringValue:", st2);
		char st3[420];
		snprintf(st3, sizeof(st3), "%s%s%s", gR.tb_pcitb == 1 ? "IOPCIFamily sees PCI-Thunderbolt under RP15: the port gets the "
			"widest bus / memory window and the Ridge\xE2\x80\x99" "s bridges report link changes (devices come and go cleanly)." :
			gR.tb_pcitb == 0 ? "IOPCIFamily does not see PCI-Thunderbolt under RP15 (the Thunderbolt table is not loaded)." : "",
			nat ? "\n\nConnection manager: " : "", nat ? (gR.tb_icm[0] ? gR.tb_icm : "Dell\xE2\x80\x99" "s ICM not reached yet (the NHI has not appeared)") : "");
		setStr(gU->tbV[7], "setToolTip:", st3);
	}
	if (gU->tbV[8]) {                              /* lay1: Debug only */
		setStr(gU->tbV[8], "setStringValue:", gCmdPage == 2 && gR.cmd_result[0] ? gR.cmd_result : "None yet");   /* shots1 */
		setStr(gU->tbV[8], "setToolTip:", gCmdPage == 2 && gR.cmd_result[0] ? gR.cmd_result : "The answer to this page\xE2\x80\x99" "s last command");
	}
	mBool(gU->tbBtn[0], "setEnabled:", gR.have_smc);
	for (int i = 1; i < 4; i++)                    /* Debug view only */
		mBool(gU->tbBtn[i], "setEnabled:", gR.have_smc && test);
}

static void powRefresh(void) {
	if (!gU->coolDot && !gU->batDot)
		return;
	{   /* Cooling: fan readings and who drives them */
		int hot = (!na(gR.cpu_t[0]) && gR.cpu_t[0] >= 95) || (!na(gR.cpu_t[1]) && gR.cpu_t[1] >= 95);
		int rpm = !na(gR.fan_rpm) || !na(gR.fan2_rpm);
		if (!gR.have_smc && !rpm)
			dotSet(gU->coolDot, gU->coolWord, DOT_NONE, "Unknown", DBG ? "XPSSMC is not loaded, so the fans\xE2\x80\x99 state is not known." :
				"The fans\xE2\x80\x99 state is not known. Open Install XPS EFI, install, then restart.");   /* lay3 */
		else if (!rpm || strstr(gR.fan_status, "FAILED"))
			dotSet(gU->coolDot, gU->coolWord, DOT_RED, "Not readable", DBG ? "The fans\xE2\x80\x99 speed cannot be read or set (SMCDellSensors). "
				"The laptop still runs them by itself." :
				"The fans\xE2\x80\x99 speed can\xE2\x80\x99" "t be read or set. The laptop still runs them by itself.");
		else if (hot)
			dotSet(gU->coolDot, gU->coolWord, DOT_AMBER, "Hot", "The processor is at 95 \xC2\xB0" "C or more. The fans are working "
				"hard; it slows itself down if it has to.");
		else if (gR.fan_mode == 1 || gR.fan_mode == 2)
			dotSet(gU->coolDot, gU->coolWord, DOT_AMBER, gR.fan_mode == 1 ? "Quiet" : "Cool", "Fan control is set by hand. It "
				"goes back to Automatic by itself on sleep and at restart.");
		else
			dotSet(gU->coolDot, gU->coolWord, DOT_GREEN, "Automatic", "The fans work and the laptop sets them by itself.");
	}
	{   /* Battery: the word is what it does, the colour how healthy it is */
		int h = gR.bat_present && !na(gR.bat_max) && !na(gR.bat_design) && gR.bat_design > 0 ? gR.bat_max * 100 / gR.bat_design : MON_NA;
		const char *w = !gR.bat_present ? "Not installed" : gR.bat_full == 1 ? "Charged" : gR.bat_charging == 1 ? "Charging" :
			gR.bat_ac == 1 ? "Not charging" : "On battery";
		char tt[200];
		if (!gR.bat_present)
			dotSet(gU->batDot, gU->batWord, DOT_RED, w, "No battery found.");
		else if (na(h))                                /* tip2: a sentence, not the dot's word again */
			dotSet(gU->batDot, gU->batWord, DOT_GREEN, w, gR.bat_full == 1 ? "The battery is full." :
				gR.bat_charging == 1 ? "The battery is filling up." :
				gR.bat_ac == 1 ? "Plugged in, but the battery is not being charged." : "Running from the battery.");
		else {
			if (gR.bat_ac == 1 && gR.bat_charging != 1 && gR.bat_full != 1)   /* tip2: two sentences, not three */
				snprintf(tt, sizeof(tt), "Not charging: normal with Custom or Primarily AC charging. Holds %d %% of what it did "
					"when new%s", h, h >= 80 ? "." : h >= 60 ? " - worn, it runs down sooner." :
					" - it is time to think about a new one.");
			else
				snprintf(tt, sizeof(tt), "%s. The battery holds %d %% of what it did when new%s", w, h, h >= 80 ? " - good." :
					h >= 60 ? " - worn, it runs down sooner." : " - it is time to think about a new one.");
			dotSet(gU->batDot, gU->batWord, h >= 80 ? DOT_GREEN : h >= 60 ? DOT_AMBER : DOT_RED, w, tt);
		}
	}
	if (!na(gR.bright))
		dotSet(gU->dispDot, gU->dispWord, DOT_GREEN, "Working", "The brightness slider and the brightness keys work.");
	else
		dotSet(gU->dispDot, gU->dispWord, DOT_AMBER, "No brightness", "macOS does not offer the panel\xE2\x80\x99" "s brightness yet.");
	{   /* Power and sleep: the last wake, and whether hibernation works */
		hiberRead();
		hibSwSync();
		int bad = !na(gR.wake_stage) && gR.wake_stage >= 1 && gR.wake_stage <= 4 && (na(gR.wakes) || gR.wakes == 0);
		if (bad)
			dotSet(gU->pwrDot, gU->pwrWord, DOT_RED, "Wake problem", "The last wake did not finish. Collect Logs (System tab) "
				"saves what happened.");
		else if (!gR.have_smc)                         /* sleepdot1 (owner, 31 Dec): green when hibernation works; when it is off, the light is about sleep alone */
			dotSet(gU->pwrDot, gU->pwrWord, DOT_NONE, "Unknown", "Sleep and wake can\xE2\x80\x99" "t be checked right now.");
		else if (!gHib[0] || gHtRun)
			dotSet(gU->pwrDot, gU->pwrWord, DOT_NONE, "Checking", gHtRun ? "Hibernation is being tested." : "The sleep settings are being read.");
		else if ((hibIs("on") || hibIs("held")) && !strcmp(gHtCode, "cold"))
			dotSet(gU->pwrDot, gU->pwrWord, DOT_RED, "Hibernation failed", "The laptop did not come back from its last hibernation. Collect Logs "
				"(System tab) saves what happened.");
		else if ((hibIs("on") || hibIs("held")) && (!strcmp(gHtCode, "slept") || !strcmp(gHtCode, "awake")))
			dotSet(gU->pwrDot, gU->pwrWord, DOT_AMBER, gHtCode[0] == 's' ? "Only slept" : "Did not sleep", "The last hibernation test did not power the laptop off. "
				"Save your work before a long sleep.");
		else if (hibIs("on") && strcmp(gHtCode, "passed"))
			dotSet(gU->pwrDot, gU->pwrWord, DOT_NONE, "Not tested", "Hibernation is on, but has not been tested on this laptop yet.");
		else if (hibIs("on"))
			dotSet(gU->pwrDot, gU->pwrWord, DOT_GREEN, "Working", "Sleep and hibernation work.");
		else if (!na(gR.wakes) && gR.wakes > 0)
			dotSet(gU->pwrDot, gU->pwrWord, DOT_GREEN, "Working", "The laptop woke normally from its last sleep.");
		else
			dotSet(gU->pwrDot, gU->pwrWord, DOT_GREEN, "Ready", "No problems found. The laptop has not slept since it was started.");
	}
}

static void tbPick(id self, SEL _cmd, id sender) {
	static const char *cmd[4] = {"refresh", "tb-force-power-on", "tb-force-power-off", "tb-reset"};
	long tag = mGetLong(sender, "tag");
	if (tag == 4) {                                /* 2.8.8: Detect Displays */
		char d[400], t[520];
		int n = disp_detect(1, d, sizeof(d));
		if (n < 0)
			snprintf(t, sizeof(t), "No graphics driver answered, so nothing was asked.");
		else if (DBG)                                  /* tip2: the driver names are Debug's */
			snprintf(t, sizeof(t), "Asked the graphics driver to look again (%s). If a plugged-in screen stays dark, pull its "
				"cable out and put it back.", d);
		else
			snprintf(t, sizeof(t), "Looking for screens again. If a plugged-in screen stays dark, pull its cable out and put it back.");
		note(t);
		return;
	}
	if (tag < 0 || tag > 3)
		return;
	int r = mon_xpssmc_command(cmd[tag]);
	gCmdPage = 2;                                  /* shots1 */
	if (!DBG)                                      /* lay1: only Refresh is offered outside Debug */
		note(r == 0 ? "Read again." : "The laptop\xE2\x80\x99s driver did not answer. Restart, then try again.");
	else
	note(r == 0 ? "Sent to XPSSMC. The result is under Last command." :
		 "XPSSMC refused it (the test commands need the boot-arg -xpssmc-tbtest: Install XPS EFI > Thunderbolt > On).");
	refresh(self, 0, 0);
}

static void radio(int dev, id sender) {
	int a = (int)mGetLong(sender, "tag");
	result(mon_set_radio(dev, a), a == MON_RADIO_RESTART ? "Radio restarted (off, then on)." :
		   DBG ? "Done. The acer-wifi-sync daemon powers the AirPort interface to match." : "Done.");   /* lay3 */
	refresh(gSelf, 0, 0);
}
static void wifi(id self, SEL _cmd, id sender) { radio(0, sender); }
static void bt(id self, SEL _cmd, id sender) { radio(1, sender); }

/* ---- the five tabs ---- */
/* ---- XPS 2.7 (20 Nov 2026, owner): fan level, charge mode and limits (Power & Cooling), keyboard backlight and
   BIOS settings (Keyboard & BIOS tab), reader power-saving test / reset (SD Card tab) - all through XPSSMC 1.3.0 ---- */
static double gXpsHold;                         /* a pop-up the user just changed is theirs for 3 s */
static void xpsHold(void) { gXpsHold = CFAbsoluteTimeGetCurrent() + 3.0; }
static void xpsCmd(const char *cmd, const char *ok) {
	int r = mon_xpssmc_command(cmd);
	gCmdPage = !strncmp(cmd, "sd-", 3) ? 1 : 0;    /* shots1: whose page the answer belongs to */
	xpsHold();
	mon_read(&gR);
	char b[300];                                   /* 2.7.4: XPSSMC's own answer, also when it says no */
	if (!DBG) {                                    /* lay3: outside Debug the caller's sentence, or a plain "no" */
		note(r == 0 ? ok : !strncmp(cmd, "bios-set", 8) || !strncmp(cmd, "charge-", 7) ?   /* rev1: the likely cause by command */
			"The BIOS did not accept the change. A BIOS admin password, if one is set, blocks changes made here." :
			!strncmp(cmd, "sd-reset", 8) ? "The card reader did not come back. Restart the laptop to get it back." :
			"That could not be changed. Try again; if it keeps happening, click Collect Logs.");
		return;
	}
	if (r != 0)
		snprintf(b, sizeof(b), "XPSSMC said no: %s", gR.cmd_result[0] ? gR.cmd_result : "see the kernel log (Collect Logs).");
	note(r != 0 ? b : gR.cmd_result[0] ? gR.cmd_result : ok);
}
static const char *kFanItems[3] = {"Automatic", "Quiet", "Cool"};   /* UI round 2: as the note under it says */
static const char *kChgItems[5] = {"Standard", "ExpressCharge", "Primarily AC Use", "Adaptive", "Custom (Limits Below)"};
static const char *kLimStart[10] = {"50 %", "55 %", "60 %", "65 %", "70 %", "75 %", "80 %", "85 %", "90 %", "95 %"};
static const char *kLimStop[10] = {"55 %", "60 %", "65 %", "70 %", "75 %", "80 %", "85 %", "90 %", "95 %", "100 %"};
static const unsigned kTmoSec[7] = {5, 10, 30, 60, 300, 900, 0};
static const char *kTmoItems[7] = {"5 seconds", "10 seconds", "30 seconds", "1 minute", "5 minutes", "15 minutes", "Never"};

/* label of lw points, then a pop-up filling the rest of the column */
static id gRowLabel;                            /* the label popRow made last (tip() gives it the same tool tip) */
static id popRow(id view, CGFloat x, CGFloat y, CGFloat lw, const char *name, const char **items, int n, const char *action, long tag) {
	gRowLabel = label(view, R(x - 2, y + 4, lw, 17), name, 12.0, 0, grey(0.42), 0);
	return popup(view, R(x + lw, y, COL_W - lw + 2, 24), items, n, action, tag);
}
/* 2.7.2 (owner): the control and
   its label get the same plain-language tip */
static void tip(id control, const char *t) {
	setStr(control, "setToolTip:", t);
	if (gRowLabel)
		setStr(gRowLabel, "setToolTip:", t);
	gRowLabel = 0;
}
/* UI round 2: kext/xps_bios.h is shared with the kext, so the pane says "on" / "off" for its switches here instead of
   the table's "checked" / "unchecked" (the kext's copy is not changed) */
static const char *biosHelp(int i) {
	/* tip2: one or two short sentences for every setting, pop-ups too (the table's own texts run to four lines); the
	   page's note says "Not sure about one? Leave it as it is." once */
	static const struct { const char *name, *help; } k[] = {
		{"Function keys", "What the top row does on its own: F1 to F12, or volume and brightness. Hold Fn for the other set."},
		/* UI round 3: Fn Lock and Fn lock mode are two settings; each says what it does */
		{"Fn Lock", "Lets Fn + Esc swap the top row between F1 to F12 and the media keys. Best left on."},
		{"Fn lock mode", "On: the top row is F1 to F12 and Fn gives volume and brightness. Off: the other way round."},
		{"Num Lock at start", "Whether Num Lock is on when the laptop starts. This keyboard has no number pad, so it hardly matters."},
		{"USB PowerShare", "Lets the USB port marked with a battery charge a phone while the laptop is off or asleep."},
		{"Wake on USB", "Lets a USB keyboard or mouse wake the laptop from sleep. A bumped mouse can then wake it too."},
		{"USB wake from hibernate", "Lets a USB keyboard or mouse wake the laptop from hibernation."},
		{"Lid switch", "Makes the laptop sleep when the lid closes and wake when it opens. Best left on."},
		{"Block sleep", "Stops the laptop from ever sleeping. Only for special uses; best left off."},
		{"Advanced battery charging", "Dell\xE2\x80\x99" "s battery-care mode: charges slowly and at night. Its hours are set in BIOS setup (F2)."},
		{"Peak Shift", "Runs from the battery during set hours to save mains power. The hours are set in BIOS setup (F2)."},
		{"SpeedStep", "Lets the processor slow down when idle, to save battery and heat. Best left on Automatic."},
		{"C-states", "Lets the processor rest between tasks. Off runs hotter, drains the battery and can stop sleep working."},
		{"Turbo Boost", "Lets the processor run faster when it is busy. Off is cooler and quieter but slower."},
		{"Hyper-Threading", "Lets each processor core do two things at once. Off is a little cooler but slower."},
		{"Multi-core", "Off leaves only one processor core working, which is much slower. Only for fault finding."},
		{"Virtualization (VT-x)", "Needed for virtual machines such as Parallels, VMware or Docker. Harmless when you don\xE2\x80\x99" "t use them."},
		{"VT for Direct I/O", "Leave this on: turning it off can stop Wi-Fi and the SD card reader working."},
		{"Fan control override", "Runs both fans at full speed all the time, which is loud. Fan control in Power & Cooling is gentler."},
		{"Wireless LAN", "The Wi-Fi card itself. Off removes it until it is turned on again here or in BIOS setup."},
		{"Bluetooth", "The Bluetooth radio itself. Off removes it at the next start: no Bluetooth mouse or headphones."},
		{"Camera", "Off removes the built-in camera at the next start, for privacy."},
		{"Microphone", "Off removes the built-in microphone at the next start, for privacy."},
		{"SD card reader", "Off removes the SD card slot at the next start. Best left on."},
		{"Media card", "Some BIOS versions have this second switch for the slot. Off removes the slot at the next start."},
		{"Unobtrusive mode", "When on, Fn + Shift + B turns the screen, keyboard light and speakers off at once."},
		{"Thunderbolt", "The Thunderbolt part of the USB-C port. Off leaves the port as plain USB-C."},
		{"Security level", "Which Thunderbolt devices may connect without approval. Some choices stop docks or displays working."},
		{"Boot support", "Needed only to start the laptop from a drive plugged into Thunderbolt."},
		{"Pre-boot modules", "Needed for a Thunderbolt dock\xE2\x80\x99" "s keyboard to work at the startup picker."},
		{"Fastboot", "How much the laptop checks itself at start. Minimal is fastest; Thorough checks everything."},
		{"Extend POST time", "Adds a pause at power on, so F2 (BIOS setup) or F12 (boot menu) is easier to press."},
	};
	for (size_t j = 0; j < sizeof(k) / sizeof(k[0]); j++)
		if (!strcmp(kXpsBios[i].name, k[j].name))
			return k[j].help;
	return kXpsBios[i].help;
}
/* and a plain title for a few switches whose BIOS name means nothing to most people */
static const char *biosTitle(int i) {
	static const struct { const char *chk, *title; } k[] = {
		{"C-states", "Processor power saving (C-states)"}, {"All cores", "Use all processor cores"},
		{"VT-x", "Virtual machines (VT-x)"}, {"VT-d", "Device protection (VT-d)"},
		{"Boot support", "Start from Thunderbolt drives"}, {"Pre-boot modules", "Thunderbolt before macOS starts"},
		{"Block sleep", "Never sleep"}, {"Media card", "SD card slot (second switch)"},
		/* UI round 3: the five that were on / off pop-ups, and Fn lock mode */
		{"Fn Lock", "Fn + Esc swaps the top row"}, {"Fn lock mode", "Top row acts as F1\xE2\x80\x93" "F12 by default"},
		{"USB PowerShare", "Charge USB devices while off"}, {"Turbo Boost", "Turbo Boost (faster when busy)"},
		{"Thunderbolt", "Thunderbolt on the USB-C port"}, {"Wireless LAN", "Wi-Fi card"},
	};
	for (size_t j = 0; j < sizeof(k) / sizeof(k[0]); j++)
		if (kXpsBios[i].chk && !strcmp(kXpsBios[i].chk, k[j].chk))
			return k[j].title;
	return kXpsBios[i].chk;
}

static void fanXps(id self, SEL _cmd, id sender) {
	static const char *c[3] = {"fan-auto", "fan-low", "fan-high"};
	long i = mGetLong(sender, "indexOfSelectedItem");
	if (i >= 0 && i < 3)
		xpsCmd(c[i], "Fan setting changed.");
}
static void chgPick(id self, SEL _cmd, id sender) {
	long i = mGetLong(sender, "indexOfSelectedItem");
	char c[32];
	snprintf(c, sizeof(c), "charge-mode %ld", i);
	if (i >= 0 && i < 5)
		xpsCmd(c, "Charge mode saved in the BIOS.");
}
static void limPick(id self, SEL _cmd, id sender) {
	long a = mGetLong(gU->limPop[0], "indexOfSelectedItem"), b = mGetLong(gU->limPop[1], "indexOfSelectedItem");
	if (a < 0 || b < 0)
		return;
	char c[40];
	snprintf(c, sizeof(c), "charge-limits %ld %ld", 50 + a * 5, 55 + b * 5);
	xpsCmd(c, "Charging limits saved. Charging is now set to Custom.");
}
static void kbdLevel(id self, SEL _cmd, id sender) {
	char c[32];
	snprintf(c, sizeof(c), "kbd-level %ld", mGetLong(sender, "indexOfSelectedItem"));
	xpsCmd(c, "Keyboard light changed.");
}
static void kbdTimeout(id self, SEL _cmd, id sender) {
	long i = mGetLong(sender, "indexOfSelectedItem");
	if (i < 0 || i > 6)
		return;
	char c[48];
	snprintf(c, sizeof(c), "%s %u", mGetLong(sender, "tag") ? "kbd-timeout-ac" : "kbd-timeout-battery", kTmoSec[i]);
	xpsCmd(c, "Keyboard light timer changed.");
}
static void biosPick(id self, SEL _cmd, id sender) {
	long s = mGetLong(sender, "tag"), o = mGetLong(sender, "indexOfSelectedItem");
	if (s < 0 || s >= XPS_BIOS_COUNT || o < 0)
		return;
	char c[32];
	snprintf(c, sizeof(c), "bios-set %ld %ld", s, o);
	xpsCmd(c, "Saved. Most BIOS settings take effect at the next restart.");
}
static void biosReread(id self, SEL _cmd, id sender) {
	mon_xpssmc_command("bios-read");
	mon_xpssmc_command("kbd-refresh");
	gXpsHold = 0;
	refresh(self, 0, 0);
	note("BIOS settings read again.");
}
static void sdPick(id self, SEL _cmd, id sender) {
	long t = mGetLong(sender, "tag");
	xpsCmd(t ? "sd-reset" : "sd-pm-off", t ? "Card reader restarted." : "Card reader stays awake until the next restart.");
	refresh(self, 0, 0);
}

static void keyLogPick(id self, SEL _cmd, id sender) {
	xpsCmd("key-log 30", "Key log on for 30 s: press the keys to check, then Collect Logs. No passwords meanwhile.");
}

static void tbAuto(id self, SEL _cmd, id sender) {   /* 2.8.8 */
	int on = mGetLong(sender, "state") != 0;
	mon_pref_set_int("TypeCRedetect", on);
	note(on ? "Screens plugged into the USB-C port now come on by themselves, also after sleep." :
		"Automatic screen detection is off. Detect Displays or the Project key (Fn + F8) still find a screen.");
}
static void sdAuto(id self, SEL _cmd, id sender) {
	int on = mGetLong(sender, "state") != 0;
	mon_pref_set_int("SdPmOffAuto", on);
	if (on)
		xpsCmd("sd-pm-off", "The card reader will stay ready, also after a restart or sleep.");
	else
		note("The card reader saves power again from the next restart.");
}

static int tmoIndex(int secs) {
	for (int i = 0; i < 7; i++)
		if ((int)kTmoSec[i] == secs)
			return i;
	return -1;
}
static void selectOrNone(id p, long i) { mLong(p, "selectItemAtIndex:", i); }

static void permRefresh(void);
/* rev1: Fn + Esc can change a BIOS setting behind the pane's back, so the Keyboard and BIOS pages read the BIOS again each
   time they come back into view (once, never on a timer) */
static id gBiosVw[3][2], gKbWarn[3];
static int gBiosVis[3][2];                         /* 0 out of view, 1 in view */
static void biosShown(void) {
	for (int m = 0; m < 3; m++)
		for (int k = 0; k < 2; k++) {
			id b = gBiosVw[m][k];
			int on = b && m0(b, "window") && !((signed char (*)(id, SEL))objc_msgSend)(b, S("isHiddenOrHasHiddenAncestor"));
			if (on && !gBiosVis[m][k]) {
				mon_xpssmc_command("bios-read");
				mon_xpssmc_command("kbd-refresh");
				mon_read(&gR);
			}
			gBiosVis[m][k] = on;
		}
}
/* lay3: the Charging pop-up's plain tip; xpsRefresh keeps it outside Debug (it used to be replaced by firmware words) */
static const char kChgTip[] = "How the battery charges. Standard or Adaptive suits most people; Custom uses the limits below.";   /* tip2: one line, was seven */
static void xpsRefresh(void) {
	permRefresh();
	if (CFAbsoluteTimeGetCurrent() < gXpsHold)
		return;
	biosShown();
	int smc = gR.have_smc;
	if (gU->fanPop) {
		int ok = smc && !na(gR.fan_mode);
		mBool(gU->fanPop, "setEnabled:", ok);
		if (ok)
			selectOrNone(gU->fanPop, gR.fan_mode >= 0 && gR.fan_mode <= 2 ? gR.fan_mode : 0);
		if (DBG)
			setStr(gU->fanTxt, "setStringValue:", !ok ? "Fan levels: SMCDellSensors has no fan keys." : gR.fan_status[0] ? gR.fan_status :
				"Quiet / Cool hand the fans to SMCDellSensors; automatic again at 90 \xC2\xB0" "C, on sleep and at restart.");
		else                                       /* 2.8.5: in plain words */
			setStr(gU->fanTxt, "setStringValue:", !smc ? "Fan control is not available. Open Install XPS EFI, install, then restart." : !ok ? "The fans\xE2\x80\x99 speed can\xE2\x80\x99" "t be read, so "
				"they stay automatic." : strstr(gR.fan_status, "FAILED") ? "Fan control did not answer - the fans stay automatic." :
				gR.fan_mode == 1 ? "Quiet: runs warmer. Automatic again at 90 \xC2\xB0" "C, on sleep and at restart." :   /* tip2: the pop-up above names the choice */
				gR.fan_mode == 2 ? "Cool: fast and loud. Automatic again on sleep and at restart." :
				"Automatic: the laptop sets the fans by itself.");
	}
	if (gU->chgPop) {
		int ok = smc && !na(gR.chg_modes) && gR.chg_modes > 0;
		for (int i = 0; i < 5; i++)
			mBool(mIdx(gU->chgPop, "itemAtIndex:", i), "setEnabled:", ok && (gR.chg_modes & (1 << i)));
		mBool(gU->chgPop, "setEnabled:", ok);
		selectOrNone(gU->chgPop, ok && gR.chg_mode >= 0 && gR.chg_mode < 5 ? gR.chg_mode : -1);
		int lim = ok && gR.chg_limits == 1;
		for (int i = 0; i < 2; i++)
			mBool(gU->limPop[i], "setEnabled:", lim);
		if (lim) {
			selectOrNone(gU->limPop[0], gR.chg_start >= 50 && gR.chg_start <= 95 ? (gR.chg_start - 50) / 5 : -1);
			selectOrNone(gU->limPop[1], gR.chg_stop >= 55 && gR.chg_stop <= 100 ? (gR.chg_stop - 55) / 5 : -1);
		}
		if (DBG)
			setStr(gU->chgPop, "setToolTip:", ok ? "Primary Battery Charge Configuration, saved in the BIOS." :
				"The BIOS did not list its battery charge tokens.");
		else
			setStr(gU->chgPop, "setToolTip:", ok ? kChgTip : "Charging choices can\xE2\x80\x99" "t be read on this laptop right now.");
	}
	if (gU->kbdLvl) {
		int ok = smc && gR.kbd_ok == 1;
		mBool(gU->kbdLvl, "setEnabled:", ok);
		int lv = na(gR.kbd_levels) ? 2 : gR.kbd_levels;
		for (int i = 0; i < 3; i++)
			mBool(mIdx(gU->kbdLvl, "itemAtIndex:", i), "setEnabled:", ok && i <= lv);
		selectOrNone(gU->kbdLvl, ok && gR.kbd_level >= 0 && gR.kbd_level <= 2 ? gR.kbd_level : -1);
		mBool(gU->kbdTmo[0], "setEnabled:", ok);
		mBool(gU->kbdTmo[1], "setEnabled:", ok && !na(gR.kbd_tmo_ac) && gR.kbd_tmo_ac != -1);
		if (ok) {
			selectOrNone(gU->kbdTmo[0], tmoIndex(gR.kbd_tmo_bat));
			selectOrNone(gU->kbdTmo[1], gR.kbd_tmo_ac == -1 ? -1 : tmoIndex(gR.kbd_tmo_ac));
		}
		char t[420];
		int sk = mon_pref_get_int("ShotKeys", 0, 31, 0);
		snprintf(t, sizeof(t), "%s PrtScr opens this pane, Fn + PrtScr switches Wi-Fi (%d press%s since start), Project opens "
			"Displays, Search opens Spotlight (menu bar app). Fn + Esc swaps the icons and F1-F12.%s%s",
			gR.kbd_map == 1 ? "Keyboard map: XPS 9550 - every key does what is printed on it." :
			gR.kbd_map == 0 ? "Keyboard map: an old VoodooPS2 profile - install the EFI (SSDT-PS2K) and restart." :
			"Keyboard map: not known yet (needs XPSSMC 1.3.4).",
			na(gR.wifi_keys) ? 0 : gR.wifi_keys, gR.wifi_keys == 1 ? "" : "es",
			sk ? eraName(" Screenshot shortcuts: some are off in System Settings > Keyboard > Keyboard Shortcuts > Screenshots.",
				" Screenshot shortcuts: some are off in System Preferences > Keyboard > Shortcuts > Screenshots.") : "",   /* tip2: before macOS 13 */
			DBG && gR.key_log == 1 ? " Key log: ON." : "");
		setStr(gU->keyTxt, "setStringValue:", t);
	}
	id kw = gKbWarn[gU - gUIs];
	if (kw) {                                      /* rev1: one plain line, only when something is wrong */
		const char *w = smc && gR.kbd_map == 0 ? "Some keys may not do what is printed on them. Open Install XPS EFI, install, then restart." :
			mon_pref_get_int("ShotKeys", 0, 31, 0) ?
			eraName("Some screenshot shortcuts are off. Turn them on in System Settings > Keyboard > Keyboard Shortcuts > Screenshots.",
				"Some screenshot shortcuts are off. Turn them on in System Preferences > Keyboard > Shortcuts > Screenshots.") : 0;
		if (w)
			setStr(kw, "setStringValue:", w);
		hide(kw, !w);
	}
	int shown = 0;
	for (int i = 0; i < XPS_BIOS_COUNT; i++) {
		id p = gU->biosPop[i];
		if (!p)
			continue;
		shown++;
		int st = i < gR.bios_n ? gR.bios[i] : 0xFF;
		if (kXpsBios[i].on >= 0)
			uiToggleEnable(p, smc && st != 0xFF);   /* UI round 2: the label dims too */
		else
			mBool(p, "setEnabled:", smc && st != 0xFF);
		if (kXpsBios[i].on >= 0)
			mLong(p, "setState:", st == kXpsBios[i].on);
		else
			selectOrNone(p, st < kXpsBios[i].n ? st : -1);
	}
	if (gU->biosNote)
		setStr(gU->biosNote, "setStringValue:", !smc ? (DBG ? "XPSSMC.kext is not loaded, so these settings can\xE2\x80\x99" "t be read." :
			"These settings can\xE2\x80\x99" "t be read. Open Install XPS EFI, install, then restart.") :   /* tip2 */
			!gR.bios_n ? (DBG ? "XPSSMC did not find the Dell token table in the firmware\xE2\x80\x99" "s SMBIOS." :
			"This BIOS did not list its settings, so they can\xE2\x80\x99" "t be changed here.") :
			"The same settings as BIOS setup (F2). Not sure about one? Leave it as it is.");
	(void)shown;
}

static void biosCheck(id self, SEL _cmd, id sender) {
	long s = mGetLong(sender, "tag");
	if (s < 0 || s >= XPS_BIOS_COUNT || kXpsBios[s].on < 0)
		return;
	long o = mGetLong(sender, "state") ? kXpsBios[s].on : 1 - kXpsBios[s].on;
	char c[32];
	snprintf(c, sizeof(c), "bios-set %ld %ld", s, o);
	xpsCmd(c, "Saved. Most BIOS settings take effect at the next restart.");
}

/* 2.7.1:
    one pass into a document view that is sized to what was
   built; the scroll view fills the tab item exactly and follows it when the tab view sizes it; on / off settings are
   checkboxes, two to a row. UI round 3 (owner, 10 Dec): every on / off
   setting is a switch, one a row; pop-ups only for settings with more than on / off. */
#include "xps_menubar7f.inc"                     /* readings7f: the "Menu Bar…" sheet (readings, look, Keep Awake) */
#define TG_STEP 28                                 /* pv4 (owner; X17): switch row pitch */
static id gBiosDoc;                                /* pv8: Input > Keyboard puts its Keys and macOS cards here */
static int gBiosPart;                              /* pv4: 0 all, 1 the Keyboard group (Input tab), 2 the rest (System > BIOS) */
static void tabBios(id v) {
	mon_xpssmc_command("bios-read");               /* the settings this BIOS has: only those get a control */
	mon_read(&gR);
	int have[XPS_BIOS_COUNT];
	for (int i = 0; i < XPS_BIOS_COUNT; i++)
		have[i] = gR.bios_n ? (i < gR.bios_n && gR.bios[i] != 0xFF) : 1;   /* no answer: show them all, disabled */
	NSRect vb = ((NSRect (*)(id, SEL))objc_msgSend_stret)(v, S("bounds"));
	id sv = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", vb);
	mBool(sv, "setHasVerticalScroller:", 1);
	mBool(sv, "setHasHorizontalScroller:", 0);
	mBool(sv, "setAutohidesScrollers:", 1);
	mBool(sv, "setDrawsBackground:", 0);
	mLong(sv, "setBorderType:", 0);
	mLong(sv, "setAutoresizingMask:", 2 | 16);     /* width and height follow the tab item */
	if (responds(sv, "setAutomaticallyAdjustsContentInsets:"))   /* pv2 (shots 11-14 Dec): 11+ gave the scroll view the
		                                              window's title-bar inset, so the first row sat under the tab bar */
		mBool(sv, "setAutomaticallyAdjustsContentInsets:", 0);
	id doc = flipView(R(0, 0, vb.size.width, 3000));   /* pv6: full width (the right pop-ups stuck out by 4 pt) */
	gBiosDoc = doc;                                /* pv8 */
	gBiosVw[gU - gUIs][gBiosPart == 1] = keep(sv);  /* rev1 */
	gBiosVis[gU - gUIs][gBiosPart == 1] = 1;       /* read just above */
	mLong(doc, "setAutoresizingMask:", 2);
	m1(sv, "setDocumentView:", doc);
	m0(doc, "release");
	m1(v, "addSubview:", sv);
	m0(sv, "release");

	/* 1210k (XPS shots item 10: the tab scrolled and Thunderbolt was cut off at 1280x800): the six groups go to the
	   shorter column in turn, measured with the same steps the layout below takes, so the two columns end level */
	static const char *allG[6] = {"Keyboard", "Power", "Boot", "Performance", "Devices", "Thunderbolt"};
	static const int allI[6] = {MON_ICON_KBDLIGHT, MON_ICON_POWER, MON_ICON_SYSTEM, MON_ICON_CPU, MON_ICON_PLUG, MON_ICON_BOLT};
	const char *colG[2][6];
	int colI[2][6], colN[2] = {0, 0};
	CGFloat colH[2] = {0, 0};
	for (int g = 0; g < 6; g++) {
		int kb = g == 0, pops = 0, chks = 0;
		if ((gBiosPart == 1 && !kb) || (gBiosPart == 2 && kb))
			continue;
		for (int i = 0; i < XPS_BIOS_COUNT; i++)
			if (have[i] && !strcmp(kXpsBios[i].group, allG[g])) {
				if (kXpsBios[i].on < 0) pops++; else chks++;
			}
		if (!kb && !pops && !chks)
			continue;
		CGFloat h = 27 + pops * 26 + (chks ? 6 + chks * TG_STEP : 0) + (kb ? 82 + 6 + TG_STEP : 0);
		int c = kb ? 0 : colH[1] < colH[0] ? 1 : 0;
		h += colN[c] ? 14 : 0;
		colG[c][colN[c]] = allG[g];
		colI[c][colN[c]++] = allI[g];
		colH[c] += h;
	}
	CGFloat bottom = 0;
	for (int c = 0; c < 2; c++) {
		CGFloat x = c ? COL_R : COL_L, y = 6;
		int first = 1;
		for (int g = 0; g < colN[c]; g++) {
			const char *gn = colG[c][g];
			int kb = !strcmp(gn, "Keyboard"), any = kb;
			for (int i = 0; i < XPS_BIOS_COUNT; i++)
				any |= have[i] && !strcmp(kXpsBios[i].group, gn);
			if (!any)
				continue;
			y = section(doc, x, first ? y : y + 10, gn, colI[c][g]);
			first = 0;
			if (kb) {
				static const char *lv[3] = {"Off", "Dim", "Bright"};
				gU->kbdLvl = popRow(doc, x, y, 150, "Backlight", lv, 3, "kbdLevel:", 0);
				tip(gU->kbdLvl, "How brightly the keys light up in the dark. Fn + F10 does the same.");
				gU->kbdTmo[0] = popRow(doc, x, y + 26, 150, "Light off after (battery)", kTmoItems, 7, "kbdTimeout:", 0);
				tip(gU->kbdTmo[0], "On battery: how long the keyboard light stays on after the last key press.");
				gU->kbdTmo[1] = popRow(doc, x, y + 52, 150, "Light off after (adapter)", kTmoItems, 7, "kbdTimeout:", 1);
				tip(gU->kbdTmo[1], "On the power adapter: how long the keyboard light stays on after the last key press.");
				y += 82;
			}
			for (int i = 0; i < XPS_BIOS_COUNT; i++) {     /* pop-ups: the settings with more than on / off */
				if (!have[i] || strcmp(kXpsBios[i].group, gn) || kXpsBios[i].on >= 0)
					continue;
				gU->biosPop[i] = popRow(doc, x, y, kb ? 150 : 110, kXpsBios[i].name, (const char **)kXpsBios[i].opt, kXpsBios[i].n, "biosPick:", i);
				tip(gU->biosPop[i], biosHelp(i));          /* tip2: the pane's short words, as for the switches */
				y += 26;
			}
			int anyChk = 0;
			for (int i = 0; i < XPS_BIOS_COUNT; i++) {     /* UI round 2: switches, one a row, label left, switch right */
				if (!have[i] || strcmp(kXpsBios[i].group, gn) || kXpsBios[i].on < 0)
					continue;
				if (!anyChk) {
					y += 4;                        /* a little air below the pop-ups */
					anyChk = 1;
				}
				gU->biosPop[i] = toggle(doc, R(x - 2, y, COL_W + 1, 22), biosTitle(i), "biosCheck:", i);
				uiToggleTip(gU->biosPop[i], biosHelp(i));
				y += TG_STEP;
			}
			if (anyChk)
				y += 2;
			if (kb) {                              /* pv4: the key map text and Log Keys moved to Keyboard: Advanced... */
				gOsd = toggle(doc, R(x - 2, y + 4, COL_W + 1, 22), "Show keys and events on screen", "osdToggle:", 0);
				uiToggleTip(gOsd, "Shows a small picture on screen for the Wi-Fi key, keyboard light and similar. "
					"Safe to change any time.");
				y += 6 + TG_STEP;
			}
		}
		endCard(doc, y);
		if (y + 6 > bottom)
			bottom = y + 6;
	}
	if (gBiosPart == 1) {                          /* pv4: Input > Keyboard: Advanced... at the bottom right */
		CGFloat ya = bottom + 10 > vb.size.height - 40 ? bottom + 10 : vb.size.height - 40;
		if (DBG)                                   /* lay3: the sheet holds only fault-finding things */
			setStr(button(doc, R(COL_R + COL_W - 118, ya, 120, 26), "Advanced\xE2\x80\xA6", "kbAdv:", 0), "setToolTip:",
				"The keyboard map, reading the keyboard settings again, and logging the keys for fault finding.");
		else {
			id kw = gKbWarn[gU - gUIs] = keep(wrapped(doc, R(COL_L - 2, bottom + 10, COL_W + 4, 44), DASH));   /* rev1: under the left card */
			if (ya < bottom + 24)
				ya = bottom + 24;
			hide(kw, 1);
		}
		bottom = ya - 10;
	} else {
		gU->biosNote = keep(wrapped(doc, R(COL_L - 2, bottom + 10, COL_R + COL_W - COL_L - 130, 44), DASH));
		if (DBG)                                   /* lay3: the page reads the BIOS when it is built */
			setStr(button(doc, R(COL_R + COL_W - 118, bottom + 10, 120, 26), "Read Again", "biosReread:", 0), "setToolTip:",
				"Reads the settings from the BIOS again (after you changed something in BIOS setup or with Fn keys). Changes nothing.");
	}
	NSSize ds = {vb.size.width, gBiosPart == 1 ? bottom + 40 : bottom + 64};
	((void (*)(id, SEL, NSSize))objc_msgSend)(doc, S("setFrameSize:"), ds);
	NSPoint top = {0, 0};                          /* flipped document: (0, 0) is the top */
	((void (*)(id, SEL, NSPoint))objc_msgSend)(m0(sv, "contentView"), S("scrollToPoint:"), top);
	m1(sv, "reflectScrolledClipView:", m0(sv, "contentView"));   /* pv2: the scroller shows the top too */
	m1(sv, "reflectScrolledClipView:", m0(sv, "contentView"));
}

static void tabOverview(id v) {
	CGFloat y = section(v, COL_L, 6, "Processor", MON_ICON_CPU);
	y = barRow(v, COL_L, y, "Load", B_CORE0, V_CORE0, 46, 84, 70.0, 90.0);
	y = graph(v, COL_L, y, 38, G_CPU, 1, 0);
	setStr(gGV[gU - gUIs][G_CPU], "setToolTip:", "Processor load over about the last two minutes. Orange from 70 %, red from 90 %.");   /* tip2 */
	y = row(v, COL_L, y, DBG ? "Hottest" MID "Tj max" : "Temperature", V_CPUT);
	y = section(v, COL_L, y + 10, "Memory", MON_ICON_MEMORY);
	y = barRow(v, COL_L, y, "In use", B_MEM, V_MEMUSED, 46, 84, 80.0, 92.0);
	if (DBG) {                                     /* lay3: "In use" above says how full memory is */
		y = row(v, COL_L, y, "Wired" MID "active", V_MEM1);
		y = row(v, COL_L, y, "Inactive" MID "free", V_MEM2);
	}
	y = row(v, COL_L, y, "Swap used", V_SWAP);
	if (DBG) {                                     /* 2.7.2: the laptop's own state, for fault finding */
		y = section(v, COL_L, y + 10, "Laptop (debug)", MON_ICON_SYSTEM);
		y = rowAt(v, COL_L, y, "Fans", &gValue[V_D_FANS], 70);
		y = rowAt(v, COL_L, y, "Keyboard light", &gValue[V_D_KBD], 96);
		y = rowAt(v, COL_L, y, "Charging", &gValue[V_D_CHG], 70);
		y = rowAt(v, COL_L, y, "Keys" MID "wakes", &gValue[V_D_KEYS], 96);
	}
	endCard(v, y);

	y = section(v, COL_R, 6, "Graphics", MON_ICON_GPU);
	y = barRow(v, COL_R, y, "Load", B_GPU, V_GPULOAD, 96, 120, 70.0, 90.0);
	y = graph(v, COL_R, y, 38, G_GPU, 1, 0);
	setStr(gGV[gU - gUIs][G_GPU], "setToolTip:", "Graphics load over about the last two minutes. Orange from 70 %, red from 90 %.");
	y = row(v, COL_R, y, "Temperature", V_GPUT);
	y = section(v, COL_R, y + 10, "Temperatures", MON_ICON_TEMP);
	y = row(v, COL_R, y, DBG ? "Core" MID "package" : "Processor", V_T_CORES);   /* lay3 */
	y = row(v, COL_R, y, "Ambient" MID "memory", V_T_MISC);
	y = graph(v, COL_R, y + 2, 44, G_TEMP, 2, 2);
	setStr(gGV[gU - gUIs][G_TEMP], "setToolTip:", "How hot the processor and the graphics chip were over about the last two minutes.");
	label(v, R(COL_R - 2, y - 4, COL_W + 4, 13), "0\xE2\x80\x93" "100" DEG ": processor blue, graphics orange", 10.0, 0, grey(0.50), 0);
	y += 12;
	if (DBG) {
		y = section(v, COL_R, y + 10, "Drivers (debug)", MON_ICON_KEY);
		y = rowAt(v, COL_R, y, "XPSSMC", &gValue[V_D_SMC], 60);
		y = rowAt(v, COL_R, y, "SD reader", &gValue[V_D_SD], 70);
		y = rowAt(v, COL_R, y, "Thunderbolt", &gValue[V_D_TB], 80);
		y = rowAt(v, COL_R, y, "Last change", &gValue[V_D_CMD], 80);
	}
	endCard(v, y);
}

/* 2.8.5 (owner): a state dot on Cooling, Battery, Display and Power; the full view
   drops the technical rows (mAh, volts / watts, the EPP number) and says the fan state in a sentence; the Debug view
   keeps everything */
/* tip2: one short tip each for the two controls that Power & Cooling and the Simple view both have */
static const char kFanTip[] = "Quiet runs warmer; Cool is louder. Back to Automatic at 90 \xC2\xB0" "C, on sleep and at restart.";
static const char kBrightTip[] = "Makes the laptop\xE2\x80\x99" "s own screen brighter or dimmer, like the brightness keys.";
static void tabPower(id v) {
	CGFloat y = section(v, COL_L, 6, "Cooling", MON_ICON_FAN);
	dotAt(v, COL_L, &gU->coolDot, &gU->coolWord);
	y = barRow(v, COL_L, y, "Fans", B_FAN, V_FAN, 46, 112, 101.0, 102.0);
	gU->fanPop = popRow(v, COL_L, y + 1, 104, "Fan control", kFanItems, 3, "fanXps:", 0);
	tip(gU->fanPop, kFanTip);
	y += 28;
	gU->fanTxt = keep(wrapped(v, R(COL_L - 2, y, COL_W + 4, 28), DASH));
	y += 28;
	y = section(v, COL_L, y + 10, "Battery", MON_ICON_BATTERY);
	dotAt(v, COL_L, &gU->batDot, &gU->batWord);
	y = barRow(v, COL_L, y, "Charge", B_BAT, V_BATCHG, 46, 150, 25.0, 10.0);
	y = rowAt(v, COL_L, y, "State", &gValue[V_BATSTATE], 60);
	y = row(v, COL_L, y, "Health", V_BATHEALTH);
	if (DBG) {
		y = rowAt(v, COL_L, y, "Capacity", &gValue[V_BATCAP], 64);
		y = row(v, COL_L, y, "Voltage" MID "power", V_BATPOW);
	}
	y = rowAt(v, COL_L, y, "Adapter", &gValue[V_BATADP], 64);
	gU->chgPop = popRow(v, COL_L, y + 1, 104, "Charging", kChgItems, 5, "chgPick:", 0);
	tip(gU->chgPop, kChgTip);
	y += 27;
	label(v, R(COL_L - 2, y + 5, 104, 17), "Custom limits", 12.0, 0, grey(0.42), 0);
	gU->limPop[0] = popup(v, R(COL_L + 104, y + 1, 78, 24), kLimStart, 10, "limPick:", 0);
	label(v, R(COL_L + 183, y + 5, 10, 17), "\xE2\x80\x93", 12.0, 0, grey(0.42), 0);
	gU->limPop[1] = popup(v, R(COL_L + COL_W - 76, y + 1, 78, 24), kLimStop, 10, "limPick:", 1);
	setStr(gU->limPop[0], "setToolTip:", "With Custom, charging starts below this, at least 5 % under the other limit. Picking a limit switches to Custom.");
	setStr(gU->limPop[1], "setToolTip:", "With Custom, charging stops here; 80 % is kind to a battery that is mostly plugged in. Picking a limit switches to Custom.");
	y += 28;
	if (DBG) {
		y = row(v, COL_L, y, "Temperature", V_BATTEMP);
		y = rowAt(v, COL_L, y, "Pack", &gValue[V_BATPACK], 60);
		y = rowAt(v, COL_L, y, "Cells", &gValue[V_BATCELLS], 60);
		y = rowAt(v, COL_L, y, "Serial", &gValue[V_BATSER], 60);
	}
	endCard(v, y);

	y = section(v, COL_R, 6, "Display", MON_ICON_DISPLAY);
	dotAt(v, COL_R, &gU->dispDot, &gU->dispWord);
	y = brightRow(v, COL_R, y);
	setStr(gBright, "setToolTip:", kBrightTip);
	y = section(v, COL_R, y + 10, DBG ? "Power" : "Power and sleep", MON_ICON_POWER);
	dotAt(v, COL_R, &gU->pwrDot, &gU->pwrWord);
	y = row(v, COL_R, y, "Power source", V_PSRC);
	y = rowAt(v, COL_R, y, "Lid", &gValue[V_LID], 40);
	y = row(v, COL_R, y, DBG ? "Wakes" : "Sleep", V_WAKE);
	y = row(v, COL_R, y, "Hibernation", V_HIBER);             /* 2.8.1 */
	/* lay1 (owner 23 Dec): the test and its
	   result are for fault finding. The switch below and its line stay in every view and say when it is on hold. */
	if (DBG)
		y = row(v, COL_R, y, "Last test", V_HIBTEST);         /* ddc1h */
	y = row(v, COL_R, y, DBG ? "CPU preference" : "Processor", V_CPUEPP);
	y = xsetRow(v, COL_R, y, 3);
	if (DBG)                                       /* lay1: kept (owner), in the Debug view */
		y = htButton(v, COL_R, y + 2);
	{                                              /* ddc1s: last, so an older script leaves no hole between rows */
		int m = (int)(gU - gUIs);
		gHibSw[m] = toggle(v, R(COL_R - 2, y + 2, COL_W + 1, 22), "Hibernate on battery", "hibT:", 0);
		uiToggleTip(gHibSw[m], "Saves your open work to the SSD and powers off after a long sleep on battery.");
		gHibTxt[m] = keep(wrapped(v, R(COL_R - 2, y + 28, COL_W + 4, 42), ""));
		y += 72;
		hibSwSync();
	}
	endCard(v, y);
}

static void tabNetwork(id v) {
	static const char *names[N_ROWS] = {"Status", "IP address", "MAC address", "Receiving", "Sending", "Received" MID "sent"};
	static const char *const tips[N_ROWS] = {"Whether this connection is up, and its speed when known.",   /* tip2 */
		"The address this laptop has on the network.",
		"The fixed hardware address of this network card. Routers use it to tell devices apart.",
		"How fast data is coming in right now.", "How fast data is going out right now.",
		"The totals received and sent on this connection so far."};
	for (int s = 0; s < NET_SLOTS; s++) {
		id box = keep(flipView(R((s ? COL_R : COL_L) - CARD_PAD, 0, COL_W + 2 * CARD_PAD, 178)));
		m1(v, "addSubview:", box);
		m0(box, "release");
		gNetBox[s] = box;
		CGFloat y = sectionT(box, CARD_PAD, 6, s ? "Wi-Fi" : "Ethernet", MON_ICON_NET, &gNetTitle[s]);
		gNetPic[s] = keep(gSecPic);                /* review F1: its symbol follows the slot's kind at refresh */
		gNetPicK[s] = s;
		for (int r = 0; r < N_ROWS; r++) {
			y = rowAt(box, CARD_PAD, y, names[r], &gNetV[s][r], 96);
			setStr(gNetV[s][r], "setToolTip:", tips[r]);
		}
		endCard(box, y);
		mBool(box, "setHidden:", 1);
	}
	CGFloat y = section(v, COL_L, 186, "Wireless", MON_ICON_WIFI);
	static const char *rname[2] = {"Wi-Fi", "Bluetooth"};
	static const char *ract[2] = {"wifi:", "bt:"};
	static const char *const rtip[2][3] = {{"Whether the Wi-Fi radio is switched on. Fn + PrtScr switches it too.",   /* tip2: state, switch, restart */
		"Switches the Wi-Fi radio on or off, like Fn + PrtScr.", "Turns Wi-Fi off and on again. Try it when Wi-Fi stops connecting."},
		{"Whether the Bluetooth radio is switched on.", "Switches the Bluetooth radio on or off.",
		"Turns Bluetooth off and on again. Try it when a mouse or headphones won\xE2\x80\x99" "t connect."}};
	for (int d = 0; d < 2; d++) {
		setStr(label(v, R(COL_L - 2, y + 4, 66, 17), rname[d], 12.0, 0, grey(0.42), 0), "setToolTip:", rtip[d][0]);
		gRadioState[d] = keep(label(v, R(COL_L + 64, y + 4, 32, 17), DASH, 12.0, 0, grey(0.0), 0));
		setStr(gRadioState[d], "setToolTip:", rtip[d][0]);
		gToggle[d] = keep(button(v, R(COL_L + COL_W - 174, y, 80, 24), "Turn On", ract[d], MON_RADIO_ON));
		setStr(gToggle[d], "setToolTip:", rtip[d][1]);
		gRestart[d] = keep(button(v, R(COL_L + COL_W - 94, y, 96, 24), DBG ? "Restart" : "Reconnect", ract[d], MON_RADIO_RESTART));   /* lay3: not the laptop */
		setStr(gRestart[d], "setToolTip:", rtip[d][2]);
		y += 27;
	}
	y = xsetRow(v, COL_L, y, 5);
	if (DBG)
		y = row(v, COL_L, y + 4, "Wireless buttons", V_S_GATES);
	endCard(v, y);
	if (DBG) {
		y = section(v, COL_R, 186, "Bluetooth after sleep", MON_ICON_RADIO);
		wrapped(v, R(COL_R - 2, y, COL_W + 4, 28), "The Bluetooth module is switched off and on after every wake. Restart "
			"does the same by hand.");             /* xsym1: the explanation first, the last wake under it, no empty band; tip2: two lines */
		gBtWake = keep(wrapped(v, R(COL_R - 2, y + 32, COL_W + 4, 34), ""));
		endCard(v, y + 66);
	}
}

static void tabLights(id v) {
	static const char *modes[3] = {"Follows WiFi", "Always On", "Always Off"};
	CGFloat y = section(v, COL_L, 6, "Lights you can switch", MON_ICON_LIGHT);
	gLedPopup = popupRow(v, COL_L, y, "WiFi light", modes, 3, "ledPick:", 0);
	y += 26;
	if (DBG) {
		{
			const char *items[MON_LED_GPIO_ITEMS];
			static char t[MON_LED_GPIO_ITEMS][40];
			for (int i = 0; i < MON_LED_GPIO_ITEMS; i++) {
				mon_led_gpio_label(i, MON_NA, t[i], sizeof(t[i]));
				items[i] = t[i];
			}
			gPinPopup = popupRow(v, COL_L, y, "WiFi light pin", items, MON_LED_GPIO_ITEMS, "pinPick:", 0);
		}
		y += 26;
		gLedStatus = keep(label(v, R(COL_L - 2, y, COL_W + 4, 14), "", 10.0, 0, grey(0.50), 0));
		y += 18;
	}
	{
		static const char *caps[2] = {"With Caps Lock", "Always Off"};
		static const char *numl[2] = {"With Num Lock", "Always Off"};
		gKbdPopup[0] = popupRow(v, COL_L, y, "Caps Lock light", caps, 2, "kbdPick:", MON_KBD_CAPS);
		y += 26;
		gKbdPopup[1] = popupRow(v, COL_L, y, "Num Lock light", numl, 2, "kbdPick:", MON_KBD_NUM);
		y += 26;
	}
	label(v, R(COL_L - 2, y + 4, 104, 17), "All of the above", 12.0, 0, grey(0.42), 0);
	gAllLights = keep(button(v, R(COL_L + 100, y, COL_W - 94, 24), "Turn All Off", "allLights:", 1));
	y += 30;
	y = section(v, COL_L, y + 10, "Lights the laptop drives itself", MON_ICON_POWER);
	y = row(v, COL_L, y, "Power button light", V_L_POWER);
	y = row(v, COL_L, y, "Charge light", V_L_CHARGE);
	y = row(v, COL_L, y, "Disk light", V_L_DISK);
	y = row(v, COL_L, y, "Bluetooth light", V_L_BT);
	{
		id hw = wrapped(v, R(COL_L - 2, y + 4, COL_W + 4, 68), "The power and charge lights are run by the controller\xE2\x80\x99" "s own "
			"firmware (shown here as it has them now), the disk light by the drive and the Bluetooth light by its module: "
			"no switch for them from OS X yet. All lights are on / off only.");
		setStr(hw, "setToolTip:", "The EC firmware\xE2\x80\x99" "s light engine picks a blink pattern for the power button light and the "
			"charge light from the power state and the battery status every tick; the host can stop that engine (EC RAM "
			"0x43 bit 4) but has no command for the light pins themselves. The WiFi light is a GPIO of the WiFi card; the "
			"Caps Lock and Num Lock lights are set by the keyboard (PS/2 command ED), which this laptop\xE2\x80\x99s "
			"keyboard driver doesn\xE2\x80\x99t pass on.");
	}
	endCard(v, y + 72);

	y = section(v, COL_R, 6, "Launch keys", MON_ICON_KEY);
	{
		static const char *k[2][2] = {{"PrtScr", "This pane"}, {"Fn + PrtScr", "Wi-Fi on / off"}};
		for (int i = 0; i < 2; i++) {
			label(v, R(COL_R - 2, y, 110, 17), k[i][0], 12.0, 0, grey(0.42), 0);
			label(v, R(COL_R + 110, y, COL_W - 108, 17), k[i][1], 12.0, 0, grey(0.0), 1);
			y += ROW;
		}
	}
	y = section(v, COL_R, y + 10, "On-screen display", MON_ICON_DISPLAY);
	gOsd = toggle(v, R(COL_R - 2, y - 2, COL_W + 1, 22), "Show keys and events on screen", "osdToggle:", 0);   /* UI round 2 */
	wrapped(v, R(COL_R - 2, y + 24, COL_W + 4, 54), "Brightness, WiFi and Bluetooth switches, power adapter, low battery "
		"and the keys. The keys and the display need the XPSSMC menu bar app running (the D in the menu bar, or the "
		"icon picked below; Open at Login is in its menu).");
	y = section(v, COL_R, y + 88, "Menu bar icon", MON_ICON_DISPLAY);   /* 2.8.8: from AspireSMC 2.8 */
	{
		static const char *ic[6] = {"D in a ring", "Cog", "Spanner", "Three dots", "Chevron", "x86 chip (OSx86)"};
		gU->iconPop = popupRow(v, COL_R, y, "Icon", ic, 6, "iconPick:", 0);
		setStr(gU->iconPop, "setToolTip:", "The XPSSMC menu bar app\xE2\x80\x99" "s icon. The D in a ring is XPSSMC\xE2\x80\x99" "s own; the cog, "
			"spanner, dots, chevron and x86 chip are plain shapes. All of them follow the menu bar\xE2\x80\x99" "s colour and Dark Mode.");
	}
	endCard(v, y + 30);
}

/* pv7: the card picks Install Acer EFI stored ("wifi=dw1830 bt=brcm ..."); 0 when there are none */
static int devPicks(char *out, size_t n) {
	out[0] = 0;
	io_object_t o = IORegistryEntryFromPath(0, "IODeviceTree:/options");
	if (!o)
		return 0;
	CFStringRef k = CFStringCreateWithCString(0, "7C436110-AB2A-4BBB-A880-FE41995C9F82:acer5920g-devices", kCFStringEncodingUTF8);
	CFTypeRef v = k ? IORegistryEntryCreateCFProperty(o, k, 0, 0) : 0;
	if (k) CFRelease(k);
	IOObjectRelease(o);
	if (!v)
		return 0;
	if (CFGetTypeID(v) == CFDataGetTypeID()) {
		long l = CFDataGetLength((CFDataRef)v);
		if (l > (long)n - 1) l = (long)n - 1;
		memcpy(out, CFDataGetBytePtr((CFDataRef)v), (size_t)(l > 0 ? l : 0));
		out[l > 0 ? l : 0] = 0;
	} else if (CFGetTypeID(v) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)v, out, (CFIndex)n, kCFStringEncodingUTF8);
	CFRelease(v);
	return out[0] != 0;
}
static CGFloat devPicksCard(id v, CGFloat x, CGFloat y) {
	char b[512];
	if (gPreview || !devPicks(b, sizeof(b)))
		return y;
	static const char *const slot[][2] = {{"wifi", "Wi-Fi"}, {"bt", "Bluetooth"}, {"wwan", "Mobile broadband"},
		{"tv", "TV tuner"}, {"gpu", "Graphics card"}, {"cam", "Camera"}, {0, 0}};
	y = section(v, x, y + 10, "Cards", MON_ICON_PLUG);
	int rows = 0;
	for (char *t = b, *nx; *t && rows < 8; t = nx) {   /* space-separated slot=opt words (no strtok_r in the stubs) */
		while (*t == ' ' || *t == '\t' || *t == '\n') t++;
		if (!*t) break;
		for (nx = t; *nx && *nx != ' ' && *nx != '\t' && *nx != '\n'; nx++) ;
		if (*nx) *nx++ = 0;
		char *eq = strchr(t, '=');
		if (!eq || eq == t || !eq[1])
			continue;
		*eq = 0;
		const char *name = t;
		for (int i = 0; slot[i][0]; i++)
			if (!strcmp(slot[i][0], t))
				name = slot[i][1];
		for (char *c = eq + 1; *c; c++)
			if (*c == '-' || *c == '_') *c = ' ';
		id val = 0;
		y = rowAt(v, x, y, name, &val, 120);
		setStr(val, "setStringValue:", !strcmp(eq + 1, "auto") ? "Found by itself" : !strcmp(eq + 1, "none") ? "None" : eq + 1);
		setStr(val, "setToolTip:", "The driver choice saved for this card slot when the EFI was installed.");   /* tip2 */
		rows++;
	}
	setStr(button(v, R(x - 4, y + 4, COL_W + 8, 26), "Change Cards\xE2\x80\xA6", "installEfi:", 0), "setToolTip:",
		"Opens Install XPS EFI, where a different Wi-Fi or other card can be picked.");
	y += 34;
	endCard(v, y);
	return y;
}
/* tip2: the tool buttons' tips in kToolPlain's order, for System > Tools and the Simple view's bottom row. The tip
   here says what Mount EFI does; toolTitles changes it with the title (tip3) */
static const char *const kToolTip[6] = {"Opens System Information, the full list of this laptop\xE2\x80\x99" "s hardware and software.",
	"Checks for macOS updates. Hold Option for the updater for older macOS.",
	"Installs or updates the startup files (EFI) on this laptop. The old ones are saved first.",
	"Saves a report for fault finding (startup, sleep, SD card, screen) to the Downloads folder. Hold Option for the Terminal "
	"version.", "Opens this laptop\xE2\x80\x99" "s EFI partition in the Finder; asks for your password. Hold Option to pick any EFI "
	"partition.", "Opens the tool that turns a USB stick into a macOS installer."};
static void tabSystem(id v) {
	CGFloat y = section(v, COL_L, 6, "Hardware", MON_ICON_CPU);
	y = rowAt(v, COL_L, y, "Model", &gValue[V_S_MODEL], 84);
	y = rowAt(v, COL_L, y, "Processor", &gValue[V_S_CPU], 84);
	if (DBG)
		y = rowAt(v, COL_L, y, "Signature", &gValue[V_S_SIG], 70);
	if (DBG)
		y = rowAt(v, COL_L, y, "Microcode", &gValue[V_S_MICRO], 84);
	if (DBG)                                       /* lay3 */
		y = rowAt(v, COL_L, y, "Cache", &gValue[V_S_BUS], 84);
	y = rowAt(v, COL_L, y, "Memory", &gValue[V_S_MEM], 84);
	y = rowAt(v, COL_L, y, "Graphics", &gValue[V_S_GPU], 84);
	y = section(v, COL_L, y + 10, "Software", MON_ICON_SYSTEM);
	y = rowAt(v, COL_L, y, "System", &gValue[V_S_OS], 84);
	if (DBG)
		y = rowAt(v, COL_L, y, "Kernel", &gValue[V_S_KERNEL], 84);
	if (DBG)
		y = rowAt(v, COL_L, y, "Boot arguments", &gValue[V_S_BOOTARGS], 100);
	if (DBG)                                       /* lay3 */
		y = rowAt(v, COL_L, y, "Boot loader", &gValue[V_S_OC], 84);
	if (DBG)
		y = rowAt(v, COL_L, y, "EFI config", &gValue[V_S_CFG], 84);
	if (DBG)
		y = rowAt(v, COL_L, y, "XPSSMC", &gValue[V_S_SMC], 84);
	endCard(v, y);
	if (DBG)                                       /* lay3: the installer's own option words per slot */
		y = devPicksCard(v, COL_L, y);             /* pv7: only on an XPS installed from the Acer package */

	y = section(v, COL_R, 6, "Activity", MON_ICON_SYSTEM);
	y = row(v, COL_R, y, "Up for", V_S_UP);
	if (DBG)                                       /* lay3 */
		y = row(v, COL_R, y, "Load average", V_S_LOAD);
	y = barRow(v, COL_R, y, "Startup disk", B_DISK, V_S_DISK, 84, 96, 85.0, 95.0);
	y = section(v, COL_R, y + 10, "Tools", MON_ICON_KEY);
	{
		static const char *act[6] = {"sysInfo:", "swUpdate:", "installEfi:", "collectLogs:", "mountEfi:", "usbMaker:"};
		CGFloat bw = (COL_W + 8) / 2.0;
		for (int i = 0; i < 6; i++) {             /* tools7f */
			if (i == 4 && !DBG)                    /* lay3: Mount EFI is Debug's; gToolBtn[0][4] stays Debug's button */
				continue;
			int wide = i == 5 && !DBG;             /* USB Installer then has the row to itself */
			id b = button(v, R(COL_R - 4 + (wide ? 0 : (i % 2) * bw), y + (i / 2) * 30, wide ? 2 * bw : bw, 26), kToolPlain[i], act[i], 0);   /* pv4: 27 -> 30 */
			gToolBtn[0][i] = keep(b);
			setStr(b, "setToolTip:", kToolTip[i]);
		}
		/* pv24 (Acer 7m parity): Install XPS EFI's Extra Apps sheet, asked for through its settings */
		setStr(keep(button(v, R(COL_R - 4, y + 3 * 30, COL_W + 8, 26), "Extra Apps & Tools\xE2\x80\xA6", "extraApps:", 0)),
			"setToolTip:", "Opens Install XPS EFI at its list of extra apps (VLC, Mactracker and more) for each macOS.");
	}
	endCard(v, y + 4 * 30 + 2);
	{   /* 2.7.7: what the menu bar app needs from macOS, and one button that checks and fixes it */
		static const char *nm[4] = {"Menu bar app", "Input Monitoring", "Accessibility", "Open at login"};
		CGFloat yp = section(v, COL_R, y + 4 * 30 + 16, "Permissions & Setup", MON_ICON_LOCK);
		for (int i = 0; i < 4; i++)
			yp = rowAt(v, COL_R, yp, nm[i], &gU->permV[i], 130);
		/* pv1: Menu Bar... is in the header now; Permissions... has the card's width */
		id b = button(v, R(COL_R - 4, yp + 4, COL_W + 8, 26), "Permissions\xE2\x80\xA6", "permFix:", 0);
		setStr(b, "setToolTip:", "Shows the macOS permissions the XPSSMC tools use, and helps turn on any that are off.");
		setStr(gU->permV[0], "setToolTip:", "Whether the XPSSMC menu bar app is running. The on-screen key pictures need it.");   /* tip2 */
		setStr(gU->permV[1], "setToolTip:", "The on-screen pictures for the media and keyboard light keys.");
		setStr(gU->permV[2], "setToolTip:", "The Search key opens Spotlight by typing its shortcut.");
		setStr(gU->permV[3], "setToolTip:", "Whether the menu bar app starts by itself when you log in.");
		endCard(v, yp + 4 + 34);
	}
}

static void permRefresh(void) {
	if (!gU->permV[0])
		return;
	int beat = mon_pref_get_int("PermApp", 0, 0x7FFFFFFF, 0);
	int alive = beat && (int)(CFAbsoluteTimeGetCurrent() / 10) - beat <= 2;
	setStr(gU->permV[0], "setStringValue:", alive ? "Running" : "Not running");
	const char *k[3] = {"PermInput", "PermPost", "PermLogin"};
	for (int i = 0; i < 3; i++) {
		int v = mon_pref_get_int(k[i], 0, 2, -1);
		setStr(gU->permV[i + 1], "setStringValue:", !alive && v < 0 ? DASH : v == 1 ? (i == 2 ? "On" : "Allowed") :
			v == 2 ? "Given to an older copy" : i == 2 ? "Off" : "Not allowed");   /* UI round 1: words, no emoji */
	}
}

static void permFix(id self, SEL _cmd, id sender) {
	if (pw_count()) {                              /* perm3: the shared window, here in the pane */
		int beat = mon_pref_get_int("PermApp", 0, 0x7FFFFFFF, 0);
		if (!(beat && (int)(CFAbsoluteTimeGetCurrent() / 10) - beat <= 2)) {   /* its switches need it running */
			id ws = m0(C("NSWorkspace"), "sharedWorkspace");
			CFStringRef bid = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
			if (bid) {
				((BOOL (*)(id, SEL, id, unsigned long, id, id *))objc_msgSend)(ws,
					S("launchAppWithBundleIdentifier:options:additionalEventParamDescriptor:launchIdentifier:"), (id)bid,
					0x00010000 | 0x00100000 /* async, without activation */, (id)0, (id *)0);
				CFRelease(bid);
			}
		}
		pw_open(0);
		return;
	}
	int beat = mon_pref_get_int("PermApp", 0, 0x7FFFFFFF, 0);
	int alive = beat && (int)(CFAbsoluteTimeGetCurrent() / 10) - beat <= 2;
	if (!alive) {                                  /* start it; at start it checks and asks on its own */
		id ws = m0(C("NSWorkspace"), "sharedWorkspace");
		CFStringRef bid = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
		BOOL ok = bid && ((BOOL (*)(id, SEL, id, unsigned long, id, id *))objc_msgSend)(ws,
			S("launchAppWithBundleIdentifier:options:additionalEventParamDescriptor:launchIdentifier:"), (id)bid,
			0x00010000 /* NSWorkspaceLaunchAsync */, (id)0, (id *)0);
		if (bid) CFRelease(bid);
		note(ok ? "Started the menu bar app. Press Permissions\xE2\x80\xA6 again for the full list." :
			"The XPSSMC menu bar app is not installed. Install EFI puts it in.");
		return;
	}
	CFStringRef nm = CFStringCreateWithCString(0, "org.xpssmc.monitor.setup", kCFStringEncodingUTF8);
	if (nm) {
		CFNotificationCenterPostNotification(CFNotificationCenterGetDistributedCenter(), nm, 0, 0, 1);
		CFRelease(nm);
	}
	note("Permissions & Setup opened in the menu bar app.");
}

/* ---- Simple view: the 1.7 page (two columns of plain rows and the controls; no bars, graphs or tabs) ---- */
/* tch2 (xps-touch thread, 17 Dec; menu app tch1 Touch Assist, build/xps-touch/tch1/README.md): the Touchscreen card.
   Prefs in org.xpssmc.monitor, read by the app at each touch; after Touch Assist was off, the app
   notices it is on again within about 10 s (its own watch). Shown only when an IOHIDDevice
   with PrimaryUsagePage 0x0D / PrimaryUsage 0x04 is there (tsFind sets gTsHid). Full: the switch, its five parts and
   the target size; Simple: the switch alone. The parts dim while Touch Assist is off. */
static int gTsHid;
#define TCH_N 23
static int tsFind(char *conn, size_t n);
static const struct { const char *key, *title, *tip; int def; } kTch[TCH_N] = {
	{"TouchAssist", "Touch Assist", "Makes the touchscreen easier to use with macOS. Turning it on can take about 10 seconds.", 1},
	{"TouchSnap", "Bigger touch targets", "A tap just beside a button, check box, menu or link lands on it.", 1},
	{"TouchDragFix", "Drag from where your finger lands", "Window, slider and file drags start on what you touched.", 1},
	{"TouchTrail", "Show a touch trail", "Draws a short line behind your finger, so you can see where you touched.", 0},   /* owner: replaces Show touches */
	{"TouchLabel", "Show names of small buttons", "Small controls and menu bar items show their name above your finger.", 1},
	{"TouchHideCursor", "Hide the pointer while touching", "The pointer comes back when you use the trackpad or a mouse.", 1},
	{"TouchLog", "Record how touches go", "Notes the timing and distance of each touch, never text, names or what is in a window, so targets can be "
		"tuned. Collect Logs includes it.", 1},   /* tlg1 */
	/* tch9 (owner 23 Dec): needs the menu app's tch9 */
	{"TouchQuickTaps", "Separate quick taps", "Two quick taps on neighbouring buttons count as one tap on each.", 1},
	{"TouchScroll", "Scroll with one finger", "Swipe up or down on a page or list to scroll it.", 1},
	{"TouchButtons", "Larger window buttons", "Tap near the red, yellow and green buttons to see bigger ones.", 1},
	{"TouchFlick", "Flick windows to one side", "Flick a window by its title bar and it fills that half of the screen.", 1},
	{"TouchEdges", "Swipe in for the Dock and menu bar", "When they are hidden, swipe in from the edge of the screen to show them.", 1},
	/* tchsw1 (owner, 31 Dec): the menu app's tch19 to tch21 */
	{"TouchEdgeRight", "Swipe in for Notification Center", "Swipe in from the right edge of the screen to open it.", 1},
	{"TouchEdgeCorner", "Swipe down for Control Center", "Swipe down from the top right corner of the screen to open it.", 1},
	{"TouchEdgeTop", "Swipe down for Spotlight", "Swipe down from the middle of the top edge to open it.", 1},
	{"TouchNotifications", "Swipe notifications away", "Swipe a notification to the right to close it. Rest a finger on it to see its buttons.", 1},
	{"TouchSplitView", "Easier Split View divider", "Drag sideways from beside the divider to resize two full screen apps.", 1},
	{"TouchPhotosRotate", "Rotate photos with two fingers", "Turn two fingers on a photo in Photos to rotate it by a quarter turn.", 1},
	{"TouchMenuScroll", "Scroll long menus", "Swipe up or down on a long menu to scroll it.", 1},
	{"TouchCatalyst", "Touch in iPad-style apps", "Mac Catalyst apps such as Home and Weather: scroll, tap and drag with one finger.", 1},
	{"TouchVacuumTube", "Touch in VacuumTube", "Scroll, seek and go back with one finger.", 1},
	{"TouchTileNative", "Let macOS animate flicked windows", "Off moves the window without the animation.", 1},
	{"TouchKeyboardDirect", "Switch the keyboard directly", "Off uses the Accessibility shortcut to show the on-screen keyboard.", 1},
};
#define TCH_SCROLL 8
#define TCH_EDGES 11
#define TCH_SPLIT 16
#define TCH_TILE 21                                /* this one and the next: Debug view only */
static const struct { const char *key, *title, *tip; int lo, hi, step, def; } kTchS[4] = {
	{"TouchScrollSpeed", "Scrolling speed", "At 100 % the page moves exactly with your finger.", 50, 300, 25, 100},
	{"TouchGlide", "Glide", "How far a page keeps moving after you let go.", 0, 200, 25, 100},
	{"TouchIconHold", "Icon menu after", "How long to hold an icon until its menu opens. Move sooner to drag the icon.", 500, 2000, 100, 900},
	{"TouchHold", "Rest before drag", "If your finger rests this long before it moves, it drags instead of scrolling.", 100, 480, 10, 250},
};
static id gTch[3][TCH_N], gTchHi[3], gTchSl[3], gTchSz[3], gTchV[3][4], gTchVt[3][4], gTch3[3], gTch3N[3], gTch3B[3];
static void tchSync(void) {
	int on = mon_pref_get_int("TouchAssist", 0, 1, 1), r = mon_pref_get_int("TouchSnapRadius", 8, 40, 22);
	char b[16];
	snprintf(b, sizeof b, "%d pt", r);
	for (int m = 0; m < 3; m++) {
		for (int i = 0; i < TCH_N; i++)
			if (gTch[m][i]) {
				uiToggleSet(gTch[m][i], mon_pref_get_int(kTch[i].key, 0, 1, kTch[i].def));
				uiToggleEnable(gTch[m][i], !gPreview && gTsHid && (i == 0 || on) &&
					(i <= TCH_EDGES || i > TCH_EDGES + 3 || mon_pref_get_int("TouchEdges", 0, 1, 1)));   /* tchsw1: it switches off every edge */
			}
		if (gTchHi[m]) {                           /* tch5 (owner 23 Dec: the highlight's look is a choice) */
			mLong(gTchHi[m], "selectItemAtIndex:", mon_pref_get_int("TouchHighlight", 0, 2, 1));
			mBool(gTchHi[m], "setEnabled:", !gPreview && gTsHid && on);
		}
		if (gTch3[m]) {                            /* tch11: the menu's order is Look Up 1, On-Screen Keyboard 2, Nothing 0 */
			int k = mon_pref_get_int("TouchThreeTap", 0, 2, 1);
			mLong(gTch3[m], "selectItemAtIndex:", k ? k - 1 : 2);
			mBool(gTch3[m], "setEnabled:", !gPreview && gTsHid && on);
			hide(gTch3N[m], k != 2);
			hide(gTch3B[m], k != 2);
		}
		if (gTchSl[m]) {
			mDouble(gTchSl[m], "setDoubleValue:", r);
			mBool(gTchSl[m], "setEnabled:", !gPreview && gTsHid && on && mon_pref_get_int("TouchSnap", 0, 1, 1));
			setStr(gTchSz[m], "setStringValue:", b);
		}
		for (int i = 0; i < 4; i++) {
			if (!gTchV[m][i])
				continue;
			int v = mon_pref_get_int(kTchS[i].key, kTchS[i].lo, kTchS[i].hi, kTchS[i].def);
			char t[24];
			if (i < 2) snprintf(t, sizeof t, v ? "%d %%" : "Off", v);
			else if (i == 2) snprintf(t, sizeof t, "%d.%d s", v / 1000, v % 1000 / 100);
			else snprintf(t, sizeof t, "%d ms", v);
			mDouble(gTchV[m][i], "setDoubleValue:", v);
			mBool(gTchV[m][i], "setEnabled:", !gPreview && gTsHid && on && (i == 2 || mon_pref_get_int("TouchScroll", 0, 1, 1)));
			setStr(gTchVt[m][i], "setStringValue:", t);
		}
	}
}
static void tchWatch(void) {                       /* tch9: the menu app's menu changes the icon hold time too */
	static int last = -1;
	int v = mon_pref_get_int(kTchS[2].key, kTchS[2].lo, kTchS[2].hi, kTchS[2].def);
	if (v != last)
		tchSync();
	last = v;
}
static void tchT(id self, SEL _cmd, id sender) {
	long i = mGetLong(sender, "tag");
	if (i < 0 || i >= TCH_N)
		return;
	if (!gPreview)                                 /* ddc1h: a preview never writes this laptop's settings */
		mon_pref_set_int(kTch[i].key, uiToggleOn(sender) != 0);
	tchSync();
}
static void tchHiPick(id self, SEL _cmd, id sender) {
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (!gPreview && k >= 0 && k <= 2)
		mon_pref_set_int("TouchHighlight", (int)k);
	tchSync();
}
static void tch3Pick(id self, SEL _cmd, id sender) {   /* tch11 (owner 23 Dec) */
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (!gPreview && k >= 0 && k <= 2)
		mon_pref_set_int("TouchThreeTap", k == 2 ? 0 : (int)k + 1);
	tchSync();
}
static void tch3Open(id self, SEL _cmd, id sender) {   /* with several ticked, Option-Command-F5 opens a panel instead */
	openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.Accessibility-Settings.extension?Shortcut" :
		"x-apple.systempreferences:com.apple.preference.universalaccess?Shortcut");
}
static void tchSizeSlide(id self, SEL _cmd, id sender) {
	int r = (int)(mGetDouble(sender, "doubleValue") + 0.5);
	r = r < 8 ? 8 : r > 40 ? 40 : r;
	if (!gPreview)
		mon_pref_set_int("TouchSnapRadius", r);
	tchSync();
}
static void tchSlide(id self, SEL _cmd, id sender) {   /* tch9 */
	long i = mGetLong(sender, "tag");
	if (i < 0 || i > 3)
		return;
	int s = kTchS[i].step, r = (int)(mGetDouble(sender, "doubleValue") / s + 0.5) * s;
	r = r < kTchS[i].lo ? kTchS[i].lo : r > kTchS[i].hi ? kTchS[i].hi : r;
	if (!gPreview && r != mon_pref_get_int(kTchS[i].key, kTchS[i].lo, kTchS[i].hi, kTchS[i].def))
		mon_pref_set_int(kTchS[i].key, r);
	tchSync();
}
static void tchReset(id self, SEL _cmd, id sender) {   /* all but Touch Assist itself and the touch log */
	if (gPreview)
		return;
	for (int i = 1; i < TCH_N; i++)
		if (strcmp(kTch[i].key, "TouchLog"))
			mon_pref_set_int(kTch[i].key, kTch[i].def);
	for (int i = 0; i < 4; i++)
		mon_pref_set_int(kTchS[i].key, kTchS[i].def);
	mon_pref_set_int("TouchHighlight", 1);
	mon_pref_set_int("TouchThreeTap", 1);
	mon_pref_set_int("TouchSnapRadius", 22);
	tchSync();
	note("The touch settings are back to how they came.");
}
static CGFloat tchSwRow(id v, CGFloat x, CGFloat y, int i) {
	int m = (int)(gU - gUIs);
	gTch[m][i] = toggle(v, R(x - 2, y, COL_W + 1, 22), kTch[i].title, "tchT:", i);
	uiToggleTip(gTch[m][i], kTch[i].tip);
	return y + TG_STEP;
}
static CGFloat tchSlRow(id v, CGFloat x, CGFloat y, int i) {
	int m = (int)(gU - gUIs);
	setStr(label(v, R(x - 2, y + 4, 110, 17), kTchS[i].title, 12.0, 0, uiSecondaryColor(), 0), "setToolTip:", kTchS[i].tip);
	gTchV[m][i] = slider(v, R(x + 112, y + 1, COL_W - 112 - 46, 21), kTchS[i].lo, kTchS[i].hi, "tchSlide:", i, 0);
	setStr(gTchV[m][i], "setToolTip:", kTchS[i].tip);
	if (responds(gTchV[m][i], "setAccessibilityLabel:"))
		setStr(gTchV[m][i], "setAccessibilityLabel:", kTchS[i].title);
	gTchVt[m][i] = keep(label(v, R(x + COL_W - 44, y + 4, 44, 17), "", 11.0, 0, uiSecondaryColor(), 2));
	return y + 28;
}
/* tch9: Scrolling (left, under the driver's options) and Windows & Icons (right, under Touch Assist) */
static void touchMore(id v, CGFloat yl, CGFloat yr) {
	if (!gTsHid && !gPreview)
		return;
	CGFloat y = section(v, COL_L, yl + 10, "Scrolling & Gestures", MON_ICON_KEY);
	y = tchSwRow(v, COL_L, y, TCH_SCROLL);
	y = tchSlRow(v, COL_L, y, 0);
	y = tchSlRow(v, COL_L, y, 1);
	if (DBG) {
		y = tchSlRow(v, COL_L, y, 3);
		y = tchSwRow(v, COL_L, y, TCH_TILE + 1);
	}
	{
		static const char *t3[] = {"Look Up", "On-Screen Keyboard", "Nothing"};
		static const char tt[] = "Tap a word with three fingers to look it up, or show the keyboard instead. Three-finger swipes stay as they are.";
		int m = (int)(gU - gUIs);
		setStr(label(v, R(COL_L - 2, y + 4, 105, 17), "Three-finger tap", 12.0, 0, uiSecondaryColor(), 0), "setToolTip:", tt);
		gTch3[m] = popup(v, R(COL_L + 104, y, COL_W - 102, 24), t3, 3, "tch3Pick:", 0);
		setStr(gTch3[m], "setToolTip:", tt);
		if (responds(gTch3[m], "setAccessibilityLabel:"))
			setStr(gTch3[m], "setAccessibilityLabel:", "Three-finger tap");
		gTch3N[m] = keep(wrapped(v, R(COL_L - 2, y + 29, COL_W + 4, 28),
			"To show the keyboard, tick only Accessibility Keyboard in Accessibility > Shortcut."));
		gTch3B[m] = keep(button(v, R(COL_L - 4, y + 59, COL_W + 8, 26), "Open Accessibility Shortcut\xE2\x80\xA6", "tch3Open:", 0));
		setStr(gTch3B[m], "setToolTip:", "With only Accessibility Keyboard ticked, a three-finger tap shows and hides it.");
		y += 90;
	}
	endCard(v, y);
	y = section(v, COL_L, y + 10, "Edges & Notifications", MON_ICON_KEY);   /* tchsw1 */
	for (int i = TCH_EDGES; i < TCH_SPLIT; i++)
		y = tchSwRow(v, COL_L, y, i);
	endCard(v, y);
	y = section(v, COL_R, yr + 10, "Windows & Icons", MON_ICON_KEY);
	for (int i = TCH_SCROLL + 1; i < TCH_EDGES; i++)
		y = tchSwRow(v, COL_R, y, i);
	if (DBG)
		y = tchSwRow(v, COL_R, y, TCH_TILE);
	y = tchSwRow(v, COL_R, y, TCH_SPLIT);
	y = tchSlRow(v, COL_R, y, 2);
	endCard(v, y);
	y = section(v, COL_R, y + 10, "In Apps", MON_ICON_KEY);   /* tchsw1 */
	for (int i = TCH_SPLIT + 1; i < TCH_TILE; i++)
		y = tchSwRow(v, COL_R, y, i);
	endCard(v, y);
	tchSync();
}
/* y: the card's title line; returns the next y (y unchanged when there is no touchscreen) */
static CGFloat touchCard(id v, CGFloat x, CGFloat y, int full) {
	int m = (int)(gU - gUIs);
	char conn[40];
	tsFind(conn, sizeof conn);
	if (!gTsHid && !gPreview)
		return y;
	y = section(v, x, y, "Touch Assist", MON_ICON_KEY);
	for (int i = 0; i < (full ? TCH_SCROLL : 1); i++) {
		if (i >= 6 && !DBG)                        /* lay1: the touch log's switch; its pref is left as it is; tch9: + Separate quick taps */
			continue;
		gTch[m][i] = toggle(v, R(x - 2, y, COL_W + 1, 22), i || full ? kTch[i].title : "Touch Assist", "tchT:", i);
		uiToggleTip(gTch[m][i], kTch[i].tip);
		y += TG_STEP;
		if (full && !strcmp(kTch[i].key, "TouchTrail")) {
			static const char *hi[] = {"None", "Subtle", "Blue"};
			label(v, R(x - 2, y + 4, 110, 17), "Touch highlight", 12.0, 0, uiSecondaryColor(), 0);
			gTchHi[m] = popup(v, R(x + 110, y, COL_W - 108, 24), hi, 3, "tchHiPick:", 0);
			setStr(gTchHi[m], "setToolTip:", "Shade the control under your finger while you touch it");
			if (responds(gTchHi[m], "setAccessibilityLabel:"))
				setStr(gTchHi[m], "setAccessibilityLabel:", "Touch highlight");
			y += 28;
		}
	}
	if (full) {
		label(v, R(x - 2, y + 4, 110, 17), "Touch target size", 12.0, 0, uiSecondaryColor(), 0);
		gTchSl[m] = slider(v, R(x + 112, y + 1, COL_W - 112 - 46, 21), 8, 40, "tchSizeSlide:", 0, 0);
		setStr(gTchSl[m], "setToolTip:", "How far beside a button a tap may land and still press it.");
		if (responds(gTchSl[m], "setAccessibilityLabel:"))
			setStr(gTchSl[m], "setAccessibilityLabel:", "Touch target size");
		gTchSz[m] = keep(label(v, R(x + COL_W - 44, y + 4, 44, 17), "", 11.0, 0, uiSecondaryColor(), 2));
		y += 28;
		setStr(button(v, R(x - 4, y + 2, 170, 26), "Reset Touch Settings", "tchReset:", 0), "setToolTip:",
			"Puts every touch setting on this page back to how it came.");
		y += 32;
	}
	endCard(v, y);
	tchSync();
	return y;
}
static void simpleView(id v) {
	/* XPS 9550: the essentials on one page */
	const CGFloat L = COL_L + 12, Rc = COL_R + 12;
	CGFloat y = section(v, L, 8, "Processor", MON_ICON_CPU);
	y = rowAt(v, L, y, "Load", &gValue[V_CORE0], 60);
	y = row(v, L, y, "Temperature", V_CPUT);
	y = section(v, L, y + 10, "Graphics", MON_ICON_GPU);
	y = row(v, L, y, "Temperature", V_GPUT);
	y = section(v, L, y + 10, "Display", MON_ICON_DISPLAY);
	y = brightRow(v, L, y);
	setStr(gBright, "setToolTip:", kBrightTip);    /* tip2 */
	y = section(v, L, y + 10, "Battery", MON_ICON_BATTERY);
	y = rowAt(v, L, y, "Charge", &gValue[V_BATCHG], 60);
	y = rowAt(v, L, y, "State", &gValue[V_BATSTATE], 60);
	y = row(v, L, y, "Power source", V_PSRC);
	/* pv1: Menu Bar... is in the header in every view; this card keeps Permissions... */
	y = section(v, L, y + 10, "Permissions", MON_ICON_LOCK);
	setStr(button(v, R(L - 4, y, COL_W + 8, 24), "Permissions\xE2\x80\xA6", "permFix:", 0), "setToolTip:",
		"Every switch the XPSSMC tools use in Privacy & Security, on or off right now.");   /* perm3: Simple view too */
	y += 28;
	endCard(v, y);

	y = section(v, Rc, 8, "Cooling", MON_ICON_FAN);
	y = rowAt(v, Rc, y, "Fans", &gValue[V_FAN], 60);
	gU->fanPop = popRow(v, Rc, y + 1, 104, "Fan control", kFanItems, 3, "fanXps:", 0);
	tip(gU->fanPop, kFanTip);
	y += 28;
	y = section(v, Rc, y + 10, "SD card", MON_ICON_SDCARD);
	dotAt(v, Rc, &gU->sdDot, &gU->sdWord);         /* 2.8.5 */
	y = rowAt(v, Rc, y, "Card", &gU->sdV[4], 60);
	y = section(v, Rc, y + 10, "Sound", MON_ICON_RADIO);
	label(v, R(Rc - 2, y + 4, 60, 17), "Volume", 12.0, 0, grey(0.42), 0);
	gU->aVol[0] = slider(v, R(Rc + 58, y + 1, COL_W - 58 - 92, 21), 0.0, 100.0, "audVol:", 0, 0);
	setStr(gU->aVol[0], "setToolTip:", "How loud the speakers or headphones play.");   /* tip2 */
	gU->aVolTxt[0] = keep(label(v, R(Rc + COL_W - 92, y + 4, 94, 17), DASH, 11.0, 0, grey(0.0), 1));
	y += 26;
	gU->aMute[0] = toggle(v, R(Rc - 2, y + 1, COL_W + 1, 22), "Mute", "audMute:", 0);   /* UI round 2: the whole row */
	uiToggleTip(gU->aMute[0], "Silences the speakers or headphones without changing the volume.");
	y += 24;
	char tsc[40];                                  /* tch2: the Touch Assist switch joins this card (no room for its own) */
	tsFind(tsc, sizeof tsc);
	int tch = gTsHid || gPreview;
	y = section(v, Rc, y + 10, tch ? "Keyboard & Touchscreen" : "Keyboard", MON_ICON_KBDLIGHT);
	{
		static const char *lv[3] = {"Off", "Dim", "Bright"};
		gU->kbdLvl = popRow(v, Rc, y, 104, "Keyboard light", lv, 3, "kbdLevel:", 0);
		tip(gU->kbdLvl, "How brightly the keys light up in the dark. Fn + F10 does the same.");
		y += 28;
	}
	if (tch) {
		gTch[gU - gUIs][0] = toggle(v, R(Rc - 2, y, COL_W + 1, 22), "Touch Assist", "tchT:", 0);
		uiToggleTip(gTch[gU - gUIs][0], kTch[0].tip);
		y += TG_STEP;
		tchSync();
	}
	endCard(v, y);                                 /* lay1: the Sleep card was the test button alone; Debug has it */
	{
		static const char *act[4] = {"sysInfo:", "installEfi:", "swUpdate:", "collectLogs:"};
		static const int kIdx[4] = {0, 2, 1, 3};   /* tools7f: kToolPlain's order */
		CGFloat bw = (COL_W + 8) / 2.0;
		for (int i = 0; i < 4; i++) {
			gToolBtn[1][kIdx[i]] = keep(button(v, R((i < 2 ? L : Rc) - 4 + (i % 2) * bw, TAB_H - 30, bw, 24),
				kToolPlain[kIdx[i]], act[i], 0));
			setStr(gToolBtn[1][kIdx[i]], "setToolTip:", kToolTip[kIdx[i]]);   /* tip2 */
		}
	}
}

static void tabOverview(id v);
static void tabPower(id v);
static void tabNetwork(id v);
static void tabLights(id v);
static void tabSystem(id v);

/* build view m (0 full, 1 simple) the first time it is wanted; its controls land in gUIs[m] */
static void tabSD(id v);
static void tabTB(id v);
/* UI round 1: Thunderbolt & USB-C and the SD card reader share one tab, with a page switch at the top (as AspireSMC
   round 7's Sound / System pages); the page is remembered (PanePortsPage: 0 Thunderbolt & USB-C, 1 SD Card) */
static void portsShow(int p) {
	for (int m = 0; m < 3; m++) {
		if (!gUIs[m].portsSeg)
			continue;
		mLong(gUIs[m].portsSeg, "setSelectedSegment:", p);
		mBool(gUIs[m].portsPage[0], "setHidden:", p != 0);
		mBool(gUIs[m].portsPage[1], "setHidden:", p != 1);
	}
}
static void portsSeg(id self, SEL _cmd, id sender) {
	int p = mGetLong(sender, "selectedSegment") == 1;
	mon_pref_set_int("PanePortsPage", p);
	portsShow(p);
}
static void tabPorts(id v) {
	static const char *lab[2] = {"Thunderbolt & USB-C", "SD Card"};
	id seg = mRect(m0(C("NSSegmentedControl"), "alloc"), "initWithFrame:", R(0, 2, 300, 22));
	mLong(seg, "setSegmentCount:", 2);
	for (long i = 0; i < 2; i++) {
		CFStringRef t = CFStringCreateWithCString(0, lab[i], kCFStringEncodingUTF8);
		((void (*)(id, SEL, id, long))objc_msgSend)(seg, S("setLabel:forSegment:"), (id)t, i);
		if (t) CFRelease(t);
	}
	mLong(m0(seg, "cell"), "setControlSize:", 1);  /* NSSmallControlSize, as the pane's other controls */
	m1(seg, "setFont:", uiFont(UI_SMALL));
	m1(seg, "setTarget:", gSelf);
	mSel(seg, "setAction:", S("portsSeg:"));
	m0(seg, "sizeToFit");
	NSRect r = ui_rect(seg, "frame");
	r.origin.x = (CGFloat)(int)((CONT_W - r.size.width) / 2);
	r.origin.y = 2;
	ui_setFrame(seg, r);
	setStr(seg, "setToolTip:", "Choose what to show: the USB-C port or the SD card reader.");
	m1(v, "addSubview:", seg);
	gU->portsSeg = keep(seg);
	m0(seg, "release");
	for (int i = 0; i < 2; i++) {
		id pg = flipView(R(0, 30, CONT_W, CONT_H - 30));
		if (i)
			tabSD(pg);
		else
			tabTB(pg);
		m1(v, "addSubview:", pg);
		gU->portsPage[i] = keep(pg);
		m0(pg, "release");
	}
	int p = mon_pref_get_int("PanePortsPage", 0, 1, 0);
	mLong(seg, "setSelectedSegment:", p);
	mBool(gU->portsPage[0], "setHidden:", p != 0);
	mBool(gU->portsPage[1], "setHidden:", p != 1);
}

#include "xps_input.inc"                         /* pv4: Input, Ports and System with their pages */
#include "xps_more.inc"                          /* pv10: Camera, Storage, Network, PaneOpen=<page> */
/* ddc1f (18-20 Dec logs: four crashes on 26 inside SwiftUI while loadMainView measured every button of all seven tabs
   with no window yet): a tab, or the whole Simple view, is built when it is first on screen, from refresh (tabPending)
   or from the tab view's delegate. loadMainView only makes the header and the empty tabs. */
#define TAB_N 7
static id gTabPg[3][TAB_N];                        /* each tab's view; the Simple view is gTabPg[1][0] */
static signed char gTabUp[3][TAB_N];               /* its contents are built */
static void (*const kTabBld[TAB_N])(id) = {tabOverview, tabPower, tabSound, tabInput, tabPortsN, tabNet, tabSystemN};
static void viewStale(int m) {                     /* new or newly shown controls: every value is written again */
	memset(gValHash[m], 0, sizeof(gValHash[m]));
	memset(gSig, 0, sizeof(gSig));                 /* the sound pop-ups of this view are filled again */
	gBrightSent = -1;
}
static void tabBuild(int m, int i) {
	if (m < 0 || m > 2 || i < 0 || i >= TAB_N || gTabUp[m][i] || !gTabPg[m][i])
		return;
	gTabUp[m][i] = 1;
	PaneUI *was = gU;
	gU = &gUIs[m];
	gLiveBuild = 1;
	(m == 1 ? simpleView : kTabBld[i])(gTabPg[m][i]);
	gLiveBuild = 0;
	toolTitles();
	uiFitTree(gTabPg[m][i]);                       /* UI round 1: buttons and check boxes as wide as their text */
	gU = was;
	viewStale(m);
}
static int tabNow(int m) {                         /* the tab view m shows */
	id it = m != 1 && gCont[m] ? m0(gCont[m], "selectedTabViewItem") : 0;
	return it ? (int)((long (*)(id, SEL, id))objc_msgSend)(gCont[m], S("indexOfTabViewItem:"), it) : 0;
}
static void tabPending(void) {
	if (gCont[gMode] && m0(gCont[gMode], "window"))
		tabBuild(gMode, tabNow(gMode));
}
static void tabPicked(id self, SEL _cmd, id tv, id item) {
	if (tv != gCont[gMode] || !m0(tv, "window"))   /* not on screen: refresh builds it (tabPending) */
		return;
	tabBuild(gMode, tabNow(gMode));
	refresh(self, 0, 0);
}
static void buildMode(int m) {
	if (gCont[m] || !gMain)
		return;
	if (m != 1) {
		id tabs = mRect(m0(C("NSTabView"), "alloc"), "initWithFrame:", R(TAB_X, HEAD_H, TAB_W, TAB_H));
		m1(tabs, "setFont:", uiFont(UI_SMALL));         /* UI round 1: the system's small size, small tabs */
		mLong(tabs, "setControlSize:", 1);
		/* XPS 9550: no Acer radios, lights or keys on Sequoia / Tahoe */
		/* UI round 1: six tabs, full names; Keyboard & BIOS right after Sound; Thunderbolt & USB-C and SD Card are
		   the two pages of one tab */
		/* pv4 (owner 16 Dec): Input (Keyboard / Trackpad), Ports (Thunderbolt / SD Card), System (This Laptop / BIOS) */
		static const char *tname[7] = {"Overview", "Power & Cooling", "Sound", "Input", "Devices", "Network", "System"};   /* pv10: + Network; pv17: Network before System, as System Settings groups it */
		/* tip2: what each tab holds; System has one more page (Graphics) in the Debug view (m == 2) */
		static const char *const ttip[7] = {"Processor, memory, graphics and temperatures at a glance.",
			"Fans, battery, charging, screen brightness and sleep.", "Output, input and volume.",
			"Keyboard, trackpad and touchscreen.", "The USB-C port, the SD card reader, USB, displays and the camera.",
			"Ethernet, Wi-Fi and Bluetooth.", "Hardware, software, tools, disks and BIOS settings."};
		(void)tabLights; (void)tabPorts;
		for (int i = 0; i < 7; i++) {
			CFStringRef ident = CFStringCreateWithCString(0, tname[i], kCFStringEncodingUTF8);
			id item = m1(m0(C("NSTabViewItem"), "alloc"), "initWithIdentifier:", (id)ident);
			if (ident) CFRelease(ident);
			setStr(item, "setLabel:", tname[i]);
			if (responds(item, "setToolTip:"))
				setStr(item, "setToolTip:", i == 6 && m == 2 ? "Hardware, software, tools, disks, BIOS settings and graphics." : ttip[i]);
			id cv = flipView(R(0, 0, CONT_W, CONT_H));
			gTabPg[m][i] = keep(cv);
			m1(item, "setView:", cv);
			m0(cv, "release");
			m1(tabs, "addTabViewItem:", item);
			m0(item, "release");
		}
		m1(tabs, "setDelegate:", gSelf);           /* tabPicked: after the items, so building them calls nothing */
		m1(gMain, "addSubview:", tabs);
		gCont[m] = keep(tabs);
		m0(tabs, "release");
	} else {
		id sv = flipView(R(TAB_X, HEAD_H, TAB_W, TAB_H));
		gTabPg[1][0] = keep(sv);
		m1(gMain, "addSubview:", sv);
		gCont[1] = keep(sv);
		m0(sv, "release");
	}
}
static void showMode(int m) {
	m = m < 0 || m > 2 ? 0 : m;
	buildMode(m);
	if (!gCont[m])
		return;
	gMode = m;
	gU = &gUIs[m];
	for (int i = 0; i < 3; i++)
		if (gCont[i])
			mBool(gCont[i], "setHidden:", i != m);
	if (gEfiLine)
		mBool(gEfiLine, "setHidden:", m != 2);         /* which EFI config booted: Debug view */
	if (gStatLine) {                               /* no blank line where it is hidden */
		NSPoint o = {gHdrX, m == 2 ? 85 : 70};
		((void (*)(id, SEL, NSPoint))objc_msgSend)(gStatLine, S("setFrameOrigin:"), o);
	}
	viewStale(m);
	pvPickerShow();                                /* pv1: Preview in Debug view (or while one runs); the header lines fit */
	shieldPlace();
	gBrightHold = 0;
	gAudHold = 0;
}
static void modePick(id self, SEL _cmd, id sender) {
	int m = (int)mGetLong(sender, "indexOfSelectedItem");
	mon_pref_set_int("PaneView", m);
	gHibAt = 0;                                    /* lay1: the Hibernation help tag is worded per view */
	showMode(m);
	refresh(self, 0, 0);
	noteIdle();                                    /* UI round 1: the pop-up already says which view */
}

static id loadMainView(id self, SEL _cmd) {
	gSelf = self;
	id view = flipView(R(0, 0, PANE_W, PANE_H));
	/* header: the owner's Acer laptop icon at 96 points, name, hardware / OS / EFI lines and a live status line */
	CFStringRef ln = CFStringCreateWithCString(0, "Laptop", kCFStringEncodingUTF8);
	CFStringRef lt = CFStringCreateWithCString(0, "icns", kCFStringEncodingUTF8);
	id lp = (ln && lt) ? m2(m0(self, "bundle"), "pathForResource:ofType:", (id)ln, (id)lt) : 0;
	if (ln) CFRelease(ln);
	if (lt) CFRelease(lt);
	mon_sysinfo(&gSys);
	/* 2.8.3:
	    a picture made for
	   this model - Resources/Model-<host bridge subsystem, 8 hex digits>.png (the XPS 15 9550: Model-102806e4.png, the
	   owner's photo cut out, as macOS shows a Mac) - else the XPSSMC laptop icon (Laptop.icns), else a drawn laptop */
	id mimg = 0;
	if (gSys.hb_sub) {
		char mn[24];
		snprintf(mn, sizeof(mn), "Model-%08x", (unsigned)gSys.hb_sub);
		CFStringRef mk = CFStringCreateWithCString(0, mn, kCFStringEncodingUTF8);
		CFStringRef mt = CFStringCreateWithCString(0, "png", kCFStringEncodingUTF8);
		id mp = (mk && mt) ? m2(m0(self, "bundle"), "pathForResource:ofType:", (id)mk, (id)mt) : 0;
		if (mk) CFRelease(mk);
		if (mt) CFRelease(mt);
		if (mp)
			mimg = m1(m0(C("NSImage"), "alloc"), "initWithContentsOfFile:", mp);
	}
	int fam = mon_lap_family(gSys.lap);
	id limg = mimg ? mimg : lp ? m1(m0(C("NSImage"), "alloc"), "initWithContentsOfFile:", lp) : (id)mon_laptop_image(fam, 96.0);
	gLapImg = limg ? keep(m0(limg, "copy")) : 0;   /* pv9: Devices > Displays shows the built-in screen as this laptop */
	CGFloat tx = 22;
	if (limg) {
		NSSize sz = {96.0, 96.0};
		((void (*)(id, SEL, NSSize))objc_msgSend)(limg, S("setSize:"), sz);
		picture(view, R(16, 8, 96, 96), limg, 3);
		tx = 126;
	}
	/* UI round 1 (as AspireSMC 3.4.6): the machine in bold small, the rest small in the secondary colour */
	gNameLine = keep(label(view, R(tx, 22, PANE_W - tx - 20 - 124, 16), "", 11.0, 1, uiTextColor(), 0));
	gHwLine = keep(label(view, R(tx, 40, PANE_W - tx - 20, 16), "", 11.0, 0, uiSecondaryColor(), 0));
	gOsLine = keep(label(view, R(tx, 55, PANE_W - tx - 20, 16), "", 11.0, 0, uiSecondaryColor(), 0));
	gEfiLine = keep(label(view, R(tx, 70, PANE_W - tx - 20, 16), "", 11.0, 0, uiSecondaryColor(), 0));
	gStatLine = keep(label(view, R(tx, 85, PANE_W - tx - 20, 16), "", 11.0, 0, uiSecondaryColor(), 0));
	m1(gNameLine, "setFont:", uiFont(UI_SMALL_BOLD));
	m1(gHwLine, "setFont:", uiFont(UI_SMALL));
	m1(gOsLine, "setFont:", uiFont(UI_SMALL));
	m1(gEfiLine, "setFont:", uiFont(UI_SMALL));
	m1(gStatLine, "setFont:", uiFont(UI_SMALL));
	gHdrX = tx;
	headerLines();

	gMain = keep(view);
	gEraBuilt = uiDarwin();
	{
		static const char *modes[3] = {"Full View", "Simple View", "Debug View"};   /* UI round 1: title case items */
		gModePopup = popup(view, R(PANE_W - 132, 16, 116, 22), modes, 3, "modePick:", 0);
		setStr(gModePopup, "setToolTip:", "Choose how much the pane shows: the essentials, everything, or every detail.");
		/* 2.7.3 (owner): Simple unless the owner picks another; the switch to
		   Simple happens once for an earlier saved choice too */
		if (mon_pref_get_int("PaneViewSimpleDefault", 0, 2, 0) < 2) {   /* simple2: once more (owner, 30 Dec) */
			mon_pref_set_int("PaneView", 1);
			mon_pref_set_int("PaneViewSimpleDefault", 2);
		}
		gMode = mon_pref_get_int("PaneView", 0, 2, 1);
		mLong(gModePopup, "selectItemAtIndex:", gMode);
		pvHeader(view);                            /* pv1: Preview (Debug view) and Menu Bar... above the tabs */
	}
	showMode(gMode);

	/* UI round 1: the name and version only; a message wraps onto a second line instead of being cut */
	gNote = keep(label(view, R(22, PANE_H - 34, PANE_W - 44, 30), "", 11.0, 0, uiSecondaryColor(), 0));
	m1(gNote, "setFont:", uiFont(UI_SMALL));
	mLong(m0(gNote, "cell"), "setLineBreakMode:", 0);   /* NSLineBreakByWordWrapping */
	mBool(m0(gNote, "cell"), "setWraps:", 1);
	setStr(gNote, "setToolTip:", "PrtScr opens this pane. Fn + PrtScr turns Wi-Fi on or off.");
	noteIdle();

	m1(self, "setMainView:", view);
	m0(self, "mainViewDidLoad");
	m0(view, "release");                           /* NSPreferencePane holds it (setMainView:) */
	return view;
}

static void timerStop(void) {
	if (gTimer) {
		m0(gTimer, "invalidate");
		CFRelease(gTimer);
		gTimer = 0;
	}
}
static void timerStart(id self) {
	if (gTimer || !gShown || gDispOff || gSysOff || gSessOff)    /* a timer while the window is covered stops at its first tick */
		return;
	id t = ((id (*)(id, SEL, double, id, SEL, id, BOOL))objc_msgSend)(C("NSTimer"),
		S("scheduledTimerWithTimeInterval:target:selector:userInfo:repeats:"), 2.0, self, S("refresh:"), (id)0, 1);
	if (t)
		gTimer = keep(t);
}
/* the window may show again (unhide, deminiaturise, occlusion, key / main window, a wake that clears the last flag) */
static void paneWake(id self, SEL _cmd, id n) {
	if (camPrevOn() && !paneSeen())
		camPrevStop();                             /* ddc1z: at once, not at the next refresh */
	if (gShown && gXsRead == 0 && CFAbsoluteTimeGetCurrent() - gXsAt > 3) {
		gXsRead = 1;                               /* ddc1w (F3): back from another app, perhaps the installer: the next refresh asks again */
		gHibAt = 0;
	}
	if (!gShown || !gAsleep)
		return;
	int stale = gDispStale;                        /* only a window or app notice gets here with it set: someone is at the pane, */
	if (stale) gDispOff = 0;                       /* so the screens-wake notice was missed: do not stay held */
	if (!paneSeen()) {
		if (stale) gDispOff = 1;
		return;
	}
	if (stale) {
		gDispStale = 0;
		gWokeAt = CFAbsoluteTimeGetCurrent();
	}
	gAsleep = 0;
	refresh(self, 0, 0);
	timerStart(self);
}
/* the display, the system and the login session each have their own flag: a system wake (a dark wake too) does not restart the refresh
   while the display still sleeps; only the notice that clears the last flag does */
static void wsNote(id self, SEL _cmd, id n) {
	id nm = n ? m0(n, "name") : 0;
	const char *u = nm ? ((const char *(*)(id, SEL))objc_msgSend)(nm, S("UTF8String")) : 0;
	if (!u)
		return;
	int *f = strstr(u, "Session") ? &gSessOff : strstr(u, "Screens") ? &gDispOff : &gSysOff;
	int off = strstr(u, "Sleep") != 0 || strstr(u, "Resign") != 0;
	*f = off;
	if (f == &gDispOff) gDispStale = 0;
	else if (f == &gSysOff) gDispStale = !off && gDispOff;
	if (off) {
		camPrevStop();                             /* ddc1f: the timer stops below, so refresh can't do these */
		ddc_pause(-1);                             /* ddc1j (V9-2): drop queued slider values; ddc1m (K1): always, a worker may still
		                                              be sending the last ones after its page was left */
		ddcPaneClose();
		if (gTimer) {
			timerStop();
			gAsleep = 1;
		}
		return;
	}
	gWokeAt = CFAbsoluteTimeGetCurrent();
	if (!gDispOff && !gSysOff && !gSessOff)
		paneWake(self, _cmd, n);
}
static void wsWatch(id self, int on) {
	static const char *wn[6] = {"NSWorkspaceScreensDidSleepNotification", "NSWorkspaceScreensDidWakeNotification",
		"NSWorkspaceWillSleepNotification", "NSWorkspaceDidWakeNotification",
		"NSWorkspaceSessionDidResignActiveNotification", "NSWorkspaceSessionDidBecomeActiveNotification"};   /* ddc1f */
	static const char *an[6] = {"NSApplicationDidUnhideNotification", "NSApplicationDidBecomeActiveNotification",
		"NSWindowDidDeminiaturizeNotification", "NSWindowDidBecomeKeyNotification", "NSWindowDidBecomeMainNotification",
		"NSWindowDidChangeOcclusionStateNotification"};
	static int watching;
	id wc = m0(m0(C("NSWorkspace"), "sharedWorkspace"), "notificationCenter"), nc = m0(C("NSNotificationCenter"), "defaultCenter");
	if (on == watching)
		return;
	watching = on;
	if (!on) {
		if (wc) m1(wc, "removeObserver:", self);
		if (nc) m1(nc, "removeObserver:", self);
		return;
	}
	for (int i = 0; i < 12; i++) {
		id c = i < 6 ? wc : nc;
		CFStringRef n = CFStringCreateWithCString(0, i < 6 ? wn[i] : an[i - 6], kCFStringEncodingUTF8);
		if (c && n)
			((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(c, S("addObserver:selector:name:object:"), self,
				S(i < 6 ? "wsNote:" : "paneWake:"), (id)n, (id)0);
		if (n) CFRelease(n);
	}
}

static void didSelect(id self, SEL _cmd) {
	gXsRead = 1;                                   /* ddc1u: the installer may have run since */
	gShown = 1;
	gAsleep = 0;
	gDispOff = gSysOff = gSessOff = gDispStale = 0;   /* picked by hand, so the display is on */
	wsWatch(self, 1);
	mon_sysinfo(gPreview ? &gSysLive : &gSys);     /* XPSSMC may have loaded / been replaced since the pane was built
	                                                  (pv1: a running preview keeps its made-up identity) */
	flipAppearance(self, _cmd);                    /* shots1: the cards in the window's own appearance */
	headerLines();
	refresh(self, 0, 0);
	timerStart(self);
	optWatch(1);                                   /* tools7f: titles follow Option; Mount EFI says what a click does */
	efiState();
	mbPaneOpen(self);                              /* readings7f: the menu bar app's "Menu Bar Readings…" */
	if (!gPermAuto && pw_count()) {                /* perm3: a needed switch is off: the window, once per session */
		gPermAuto = 1;
		pw_sync();
		if (pw_missing(0))
			pw_open("Something the XPSSMC tools need is switched off.");
	}
}

static void didUnselect(id self, SEL _cmd) {
	resKeepDone(1);                                /* keep18: closing the pane keeps the size that was picked */
	optWatch(0);                                   /* tools7f */
	camPrevStop();                                 /* pv18: the camera light goes off with the pane */
	ddcPaneClose();                                /* ddc1 */
	gShown = 0;
	gAsleep = 0;
	wsWatch(self, 0);
	timerStop();
}

__attribute__((constructor)) static void registerPane(void) {
	if (objc_getClass("XPSSMCPane"))
		return;
	Class super = (Class)objc_getClass("NSPreferencePane");
	Class nsview = (Class)objc_getClass("NSView");
	if (!super || !nsview)
		return;
	if (!objc_getClass("XPSSMCFlip")) {
		Class f = objc_allocateClassPair(nsview, "XPSSMCFlip", 0);
		if (f) {
			class_addMethod(f, S("isFlipped"), (IMP)yes, "c@:");
			class_addMethod(f, S("viewDidChangeEffectiveAppearance"), (IMP)flipAppearance, "v@:");   /* 2.8.1 */
			class_addMethod(f, S("viewDidMoveToWindow"), (IMP)flipAppearance, "v@:");   /* shots1: dark from the start */
			objc_registerClassPair(f);
		}
	}
	if (!objc_getClass("XPSSMCGraph")) {
		Class g = objc_allocateClassPair(nsview, "XPSSMCGraph", 0);
		if (g) {
			class_addMethod(g, S("drawRect:"), (IMP)graphDraw, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
			class_addMethod(g, S("isOpaque"), (IMP)yes, "c@:");
			objc_registerClassPair(g);
		}
	}
	{                                              /* read30: the Menu Bar sheet's rows */
		Class w = (Class)objc_getClass("XPSSMCReadingRow");
		rddClass(w ? w : objc_allocateClassPair(nsview, "XPSSMCReadingRow", 0), w != 0);
	}
	pvRegister();                                  /* pv1: the preview's shield */
	Class c = objc_allocateClassPair(super, "XPSSMCPane", 0);
	if (!c)
		return;
	class_addMethod(c, S("loadMainView"), (IMP)loadMainView, "@@:");
	class_addMethod(c, S("didSelect"), (IMP)didSelect, "v@:");
	class_addMethod(c, S("didUnselect"), (IMP)didUnselect, "v@:");
	class_addMethod(c, S("bgWork:"), (IMP)bgWork, "v@:@");     /* pv19: slow commands off the main thread */
	class_addMethod(c, S("bgDone:"), (IMP)bgDone, "v@:@");
	static const struct { const char *sel; IMP imp; } m[] = {
		{"refresh:", (IMP)refresh}, {"fanPick:", (IMP)fanPick}, {"wifi:", (IMP)wifi}, {"bt:", (IMP)bt},
		{"brightness:", (IMP)brightness}, {"ledPick:", (IMP)ledPick}, {"pinPick:", (IMP)pinPick}, {"sysInfo:", (IMP)sysInfo},
		{"swUpdate:", (IMP)swUpdate}, {"installEfi:", (IMP)installEfi}, {"extraApps:", (IMP)extraApps}, {"unlockBright:", (IMP)unlockBright}, {"spkBass:", (IMP)spkBass}, {"musicT:", (IMP)musicT}, {"collectLogs:", (IMP)collectLogs}, {"mountEfi:", (IMP)mountEfi},
		{"usbMaker:", (IMP)usbMaker}, {"kbdPick:", (IMP)kbdPick}, {"allLights:", (IMP)allLights}, {"osdToggle:", (IMP)osdToggle}, {"iconPick:", (IMP)iconPick},
		{"audDev:", (IMP)audDev}, {"audSrc:", (IMP)audSrc}, {"audVol:", (IMP)audVol}, {"audBal:", (IMP)audBal}, {"audMute:", (IMP)audMute},
		{"audRate:", (IMP)audRate}, {"audThru:", (IMP)audThru}, {"cjMode:", (IMP)cjMode}, {"cjSet:", (IMP)cjSet}, {"cjLearn:", (IMP)cjLearn}, {"vhChan:", (IMP)vhChan}, {"vhSlide:", (IMP)vhSlide}, {"vhMath:", (IMP)vhMath},
		{"modePick:", (IMP)modePick}, {"tbPick:", (IMP)tbPick},
		{"fanXps:", (IMP)fanXps}, {"chgPick:", (IMP)chgPick}, {"limPick:", (IMP)limPick}, {"kbdLevel:", (IMP)kbdLevel},
		{"kbdTimeout:", (IMP)kbdTimeout}, {"biosPick:", (IMP)biosPick}, {"biosCheck:", (IMP)biosCheck}, {"sdAuto:", (IMP)sdAuto}, {"tbAuto:", (IMP)tbAuto}, {"keyLogPick:", (IMP)keyLogPick}, {"permFix:", (IMP)permFix}, {"biosReread:", (IMP)biosReread}, {"rdBox:", (IMP)rdBoxT}, {"rdSty:", (IMP)rdStyT}, {"rdLbl:", (IMP)rdLblT}, {"rdUp:", (IMP)rdUpT}, {"rdDown:", (IMP)rdDownT}, {"rdSw:", (IMP)rdSwT}, {"rdLook:", (IMP)rdLookT}, {"awGo:", (IMP)awGoT}, {"awStop:", (IMP)awStopT}, {"awOpt:", (IMP)awOptT}, {"mbSeg:", (IMP)mbSegT}, {"mbDone:", (IMP)mbDoneT}, {"menuBarSheet:", (IMP)menuBarSheet}, {"sdPick:", (IMP)sdPick},
		{"portsSeg:", (IMP)portsSeg}, {"subSeg:", (IMP)subSeg}, {"xinT:", (IMP)xinT}, {"modT:", (IMP)modT}, {"collectCheck:", (IMP)collectCheck}, {"hibT:", (IMP)hibT}, {"xsetPick:", (IMP)xsetPick}, {"resKeep:", (IMP)resKeep}, {"resBack:", (IMP)resBack}, {"xinReset:", (IMP)xinReset}, {"xmacT:", (IMP)xmacT}, {"kbSettings:", (IMP)kbSettings}, {"devRefresh:", (IMP)devRefreshT}, {"usbEject:", (IMP)usbEject}, {"usbReport:", (IMP)usbReport}, {"sdOpen:", (IMP)sdOpen}, {"dispSettings:", (IMP)dispSettings}, {"dispMirror:", (IMP)dispMirrorT},   /* pv8 */ {"advClose:", (IMP)advClose}, {"hibSheet:", (IMP)htSheet}, {"hibGo:", (IMP)htGo}, {"hibClose:", (IMP)htClose}, {"kbAdv:", (IMP)kbAdv}, {"tpAdv:", (IMP)tpAdv}, {"tpSettings:", (IMP)tpSettings}, {"tpPointer:", (IMP)tpPointer},   /* pv4 */ {"tabView:didSelectTabViewItem:", (IMP)tabPicked}, {"wsNote:", (IMP)wsNote}, {"paneWake:", (IMP)paneWake},   /* UI round 1 */
		{"layoutPick:", (IMP)layoutPick}, {"pvSheetMach:", (IMP)pvSheetMach}, {"pvSheetGrp:", (IMP)pvSheetGrp}, {"resPick:", (IMP)resPick}, {"resRadio:", (IMP)resRadio}, {"tpRowT:", (IMP)tpRowT}, {"storageRefresh:", (IMP)storageRefresh}, {"diskUtility:", (IMP)diskUtility}, {"storageSettings:", (IMP)storageSettings}, {"photoBooth:", (IMP)photoBooth}, {"camPrivacy:", (IMP)camPrivacy}, {"camPrevToggle:", (IMP)camPrevToggle}, {"ddcSlide:", (IMP)ddcSl}, {"tchT:", (IMP)tchT}, {"tchHiPick:", (IMP)tchHiPick}, {"tchSizeSlide:", (IMP)tchSizeSlide}, {"tchSlide:", (IMP)tchSlide}, {"tchReset:", (IMP)tchReset}, {"tch3Pick:", (IMP)tch3Pick}, {"tch3Open:", (IMP)tch3Open},   /* tch2 */ {"ddcPick:", (IMP)ddcPick}, {"tnPick:", (IMP)tnPickP}, {"ddcMuteP:", (IMP)ddcMuteP}, {"ddcInPick:", (IMP)ddcInP}, {"ddcPrePick:", (IMP)ddcPreP}, {"ddcSync:", (IMP)ddcSync}, {"ddcOnT:", (IMP)ddcOnT}, {"ddcSoftPick:", (IMP)ddcSoft},   /* ddc1 */ {"refPick:", (IMP)refPick}, {"profPick:", (IMP)profPick}, {"tgtPick:", (IMP)tgtPick}, {"tgtTile:", (IMP)tgtTile}, {"gfxT:", (IMP)gfxT}, {"gfxDefaults:", (IMP)gfxDefaults},   /* pv19 */ {"netSettings:", (IMP)netSettings},   /* pv10 */ {"pvSheetCancel:", (IMP)pvSheetCancel},
		{"pvSheetGo:", (IMP)pvSheetGo},             /* pv1 */
	};
	for (size_t i = 0; i < sizeof(m) / sizeof(m[0]); i++)
		class_addMethod(c, S(m[i].sel), m[i].imp, "v@:@");
	objc_registerClassPair(c);
}
