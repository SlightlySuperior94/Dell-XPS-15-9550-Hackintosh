/* Camera Preview.app (camhelper.c, pane round xps-1217-cam1; owner 17 Dec
   ).
   Why a helper: a preference pane runs inside System Settings / System Preferences (legacyLoader on 13+), so macOS asks
   for camera access on behalf of that host, whose Info.plist has no NSCameraUsageDescription. Asking from there gets the
   host killed by TCC, so the pane never asks, and on 10.14+ the host is never allowed: the in-pane preview could not
   start. This small app has its own NSCameraUsageDescription and bundle id (org.xpssmc.camera), is opened by Launch
   Services (so macOS treats it as its own app, not the pane's child) and asks for itself:
     10.14+: authorizationStatusForMediaType first; requestAccessForMediaType only when not asked yet; when off or
             restricted: a note and "Open Privacy Settings..." (Privacy & Security > Camera, per release).
     before 10.14: no prompt exists, the camera simply opens (cam_preview.h: AVFoundation 10.7+, else QTKit).
   It writes its switch to PermState_camera (1 on, 2 off, 3 not asked) in the domain named by CamPermDomain in its
   Info.plist, for the Permissions window. Idle-sleep rules: the camera runs only while the window is on screen; it stops
   when the window closes (the app quits), is minimized, the app is hidden or the screens sleep. No power assertion.
   c9 (23 Dec 2026): opened with --feed <socket> it shows no window and sends its pictures to the pane instead, which draws
   them in its own preview (cam_feed.h). It then ends as soon as the pane closes its end, or when the screens sleep.
   Plain C on the Objective-C runtime, no SDK headers, manual retain/release; x86_64 10.15+ for the XPS (the source has
   no 10.15-only call, so the Acer side can build it for older releases too). */
#include "../cam_preview.h"

typedef signed char BOOL;
typedef unsigned long NSUInteger;
typedef struct { double x, y, w, h; } HRect;
typedef const struct __CFString *CFStringRef;
typedef const void *CFTypeRef;
typedef const struct __CFNumber *CFNumberRef;
extern CFStringRef CFStringCreateWithCString(const void *, const char *, unsigned int);
extern void CFRelease(CFTypeRef);
extern CFTypeRef CFPreferencesCopyAppValue(CFStringRef, CFStringRef);
extern void CFPreferencesSetAppValue(CFStringRef, CFTypeRef, CFStringRef);
extern BOOL CFPreferencesAppSynchronize(CFStringRef);
extern CFNumberRef CFNumberCreate(const void *, long, const void *);
extern BOOL CFNumberGetValue(CFNumberRef, long, void *);
extern unsigned long CFGetTypeID(CFTypeRef);
extern unsigned long CFNumberGetTypeID(void);
extern unsigned long CFStringGetTypeID(void);
extern BOOL CFStringGetCString(CFStringRef, char *, long, unsigned int);
extern id objc_allocateClassPair(id, const char *, unsigned long);
extern void objc_registerClassPair(id);
extern BOOL class_addMethod(id, SEL, void (*)(void), const char *);
extern int sysctlbyname(const char *, void *, unsigned long *, void *, unsigned long);
extern int atoi(const char *);
extern int snprintf(char *, unsigned long, const char *, ...);
extern int strcmp(const char *, const char *), strncmp(const char *, const char *, unsigned long);
extern char *strrchr(const char *, int);
extern long read(int, void *, unsigned long), write(int, const void *, unsigned long);
extern void *malloc(unsigned long);
extern void free(void *);
extern void _exit(int) __attribute__((noreturn));
extern int pthread_create(void **, const void *, void *(*)(void *), void *);
#define CAM_FEED_SENDER
#include "../cam_feed.h"
#define UTF8 0x08000100u

#define C(n) objc_getClass(n)
#define S(n) sel_registerName(n)
static id m0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, S(s)); }
static id m1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static void mB(id o, const char *s, BOOL b) { ((void (*)(id, SEL, BOOL))objc_msgSend)(o, S(s), b); }
static void mL(id o, const char *s, long l) { ((void (*)(id, SEL, long))objc_msgSend)(o, S(s), l); }
static BOOL rB(id o, const char *s) { return o ? ((BOOL (*)(id, SEL))objc_msgSend)(o, S(s)) : 0; }
static BOOL r1(id o, const char *s, id a) { return o ? ((BOOL (*)(id, SEL, id))objc_msgSend)(o, S(s), a) : 0; }
static BOOL responds(id o, const char *s) { return o && ((BOOL (*)(id, SEL, SEL))objc_msgSend)(o, S("respondsToSelector:"), S(s)); }
static id ns(const char *u) {
	CFStringRef s = CFStringCreateWithCString(0, u, UTF8);
	return s ? m0((id)s, "autorelease") : 0;
}
static int darwin(void) {
	char b[32] = "";
	unsigned long n = sizeof(b);
	return sysctlbyname("kern.osrelease", b, &n, 0, 0) == 0 ? atoi(b) : 19;
}

/* ---- PermState_camera for the Permissions window (domain from Info.plist CamPermDomain; none: nothing written) ---- */
static char gDom[96];
static void permState(int v) {
	static int last = -1;
	if (!gDom[0] || v == last)
		return;
	last = v;
	CFStringRef k = CFStringCreateWithCString(0, "PermState_camera", UTF8), a = CFStringCreateWithCString(0, gDom, UTF8);
	CFNumberRef n = CFNumberCreate(0, 3 /* kCFNumberSInt32Type */, &v);
	int old = -99;
	CFTypeRef o = k && a ? CFPreferencesCopyAppValue(k, a) : 0;
	if (o && CFGetTypeID(o) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)o, 3, &old);
	if (o) CFRelease(o);
	if (k && a && n && old != v) {                 /* written only when it changes */
		CFPreferencesSetAppValue(k, n, a);
		CFPreferencesAppSynchronize(a);
	}
	if (n) CFRelease(n);
	if (k) CFRelease(k);
	if (a) CFRelease(a);
}

/* ---- the window ---- */
static id gWin, gView, gMsg, gBtn, gCtl;
static CamPreview gCam;
static int gAsking;                                /* the system's prompt is up: wait for its answer */
static const double kW = 640, kH = 480;

static void showMsg(const char *t, int button) {
	m1(gMsg, "setStringValue:", ns(t));
	mB(gMsg, "setHidden:", !t[0]);
	mB(gBtn, "setHidden:", !button);
}
static void camStop(void) {
	if (gCam.kind)
		camPreviewStop(&gCam);
}
static int onScreen(void) {
	return gWin && rB(gWin, "isVisible") && !rB(gWin, "isMiniaturized") &&
		!rB(m0(C("NSApplication"), "sharedApplication"), "isHidden");
}
static long camStatus(void) {                      /* 0 not asked, 1 restricted, 2 denied, 3 allowed; 3 before 10.14 */
	void *av = dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", 1);
	id D = C("AVCaptureDevice"), video = campSym(av, "AVMediaTypeVideo");
	if (!D || !video || !responds(D, "authorizationStatusForMediaType:"))
		return 3;
	return ((long (*)(id, SEL, id))objc_msgSend)(D, S("authorizationStatusForMediaType:"), video);
}

/* requestAccessForMediaType:completionHandler: takes a block; with no blocks runtime headers, a global block literal
   (flags BLOCK_IS_GLOBAL: copying it is a no-op) does the same. The answer comes on another queue: back to main. */
typedef struct { unsigned long reserved, size; } BlkDesc;
typedef struct { void *isa; int flags, reserved; void (*invoke)(void *, BOOL); const BlkDesc *desc; } BlkLit;
static void askAnswered(void *blk, BOOL granted) {
	((void (*)(id, SEL, SEL, id, BOOL))objc_msgSend)(gCtl, S("performSelectorOnMainThread:withObject:waitUntilDone:"),
		S("camAsked:"), (id)0, 0);
}
static const BlkDesc kAskDesc = {0, sizeof(BlkLit)};
static BlkLit gAskBlk = {0, 1 << 28, 0, askAnswered, &kAskDesc};
static int camAsk(void) {
	void *av = dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", 1);
	id D = C("AVCaptureDevice"), video = campSym(av, "AVMediaTypeVideo");
	gAskBlk.isa = dlsym((void *)-2, "_NSConcreteGlobalBlock");
	if (!D || !video || !gAskBlk.isa || !responds(D, "requestAccessForMediaType:completionHandler:"))
		return 0;
	gAsking = 1;
	((void (*)(id, SEL, id, void *))objc_msgSend)(D, S("requestAccessForMediaType:completionHandler:"), video, &gAskBlk);
	return 1;
}

static void camStart(void) {
	if (gCam.kind || gAsking || !onScreen())
		return;
	long st = camStatus();
	permState(st == 3 ? 1 : st == 0 ? 3 : 2);
	if (st == 0) {
		showMsg("", 0);
		if (!camAsk())
			showMsg("macOS did not ask for the camera. Open Privacy Settings and turn on Camera Preview.", 1);
		return;
	}
	if (st == 1 || st == 2) {
		showMsg(st == 1 ? "The camera is not allowed on this Mac account (a profile or Screen Time limits it)." :
			"Camera Preview is not allowed to use the camera. Turn it on in Privacy & Security > Camera, then come back "
			"to this window.", 1);
		return;
	}
	int r = camPreviewStart(&gCam, gView, kW, kH, 1);
	if (r == CAMP_OK)
		showMsg("", 0);
	else {
		camStop();
		showMsg(r == CAMP_NO_CAMERA ? "No camera found." : r == CAMP_NEEDS_ACCESS ?
			"Camera Preview is not allowed to use the camera yet." :
			"The camera could not start. Another app may be using it; try again after closing that app.",
			r == CAMP_NEEDS_ACCESS);
	}
}

/* ---- --feed: the pictures go to the pane ---- */
static struct {
	id (*image)(id);
	int (*lock)(id, unsigned long long), (*unlock)(id, unsigned long long);
	void *(*base)(id);
	unsigned long (*bpr)(id), (*w)(id), (*h)(id);
	unsigned (*fmt)(id);
} gCv;
static int gFeed;
static volatile int gFeedSeen;                     /* pictures since the last look (feedWatch) */
static void feedPicture(id self, SEL _c, id out, id sample, id conn) {   /* on the capture queue */
	id im = gCv.image(sample);
	gFeedSeen = 1;
	if (!im || gCv.fmt(im) != 0x42475241u /* BGRA */ || gCv.lock(im, 1 /* read only */)) return;
	camFeedFrame((const unsigned char *)gCv.base(im), gCv.w(im), gCv.h(im), gCv.bpr(im));
	gCv.unlock(im, 1);
}
static void feedEnd(int st) {
	camFeedState(st);
	_exit(0);
}
static void feedWatchIn(double s) {
	((void (*)(id, SEL, SEL, id, double))objc_msgSend)(gCtl, S("performSelector:withObject:afterDelay:"), S("feedWatch:"), (id)0, s);
}
static void feedWatch(id self, SEL _c, id o) {     /* unplugged, or taken by something else: no picture for 8 s */
	static int n, late;
	if (!gFeedSeen) feedEnd(CAMF_FAILED);
	late = gCamfAck ? 0 : late + 1;
	if (late > 1 || ++n > 16) _exit(0);            /* the pane hangs, or did not stop at two minutes: camera off */
	gFeedSeen = gCamfAck = 0;
	feedWatchIn(8);
}
static int feedOpen(void) {                        /* CAMF_LIVE, or why not */
	void *av = dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", 1);
	void *cm = dlopen("/System/Library/Frameworks/CoreMedia.framework/CoreMedia", 1);
	void *cv = dlopen("/System/Library/Frameworks/CoreVideo.framework/CoreVideo", 1);
	id video = campSym(av, "AVMediaTypeVideo"), key = campSym(cv, "kCVPixelBufferPixelFormatTypeKey");
	id preset = campSym(av, "AVCaptureSessionPreset640x480");
	void *(*queue)(const char *, void *) = (void *(*)(const char *, void *))dlsym((void *)-2, "dispatch_queue_create");
	if (!cm || !cv || !video || !key || !queue) return CAMF_FAILED;
	*(void **)&gCv.image = dlsym(cm, "CMSampleBufferGetImageBuffer");
	*(void **)&gCv.lock = dlsym(cv, "CVPixelBufferLockBaseAddress");
	*(void **)&gCv.unlock = dlsym(cv, "CVPixelBufferUnlockBaseAddress");
	*(void **)&gCv.base = dlsym(cv, "CVPixelBufferGetBaseAddress");
	*(void **)&gCv.bpr = dlsym(cv, "CVPixelBufferGetBytesPerRow");
	*(void **)&gCv.w = dlsym(cv, "CVPixelBufferGetWidth");
	*(void **)&gCv.h = dlsym(cv, "CVPixelBufferGetHeight");
	*(void **)&gCv.fmt = dlsym(cv, "CVPixelBufferGetPixelFormatType");
	if (!gCv.image || !gCv.lock || !gCv.unlock || !gCv.base || !gCv.bpr || !gCv.w || !gCv.h || !gCv.fmt) return CAMF_FAILED;
	id dev = m1(C("AVCaptureDevice"), "defaultDeviceWithMediaType:", video);
	if (!dev) return CAMF_NONE;
	id in = ((id (*)(id, SEL, id, id *))objc_msgSend)(C("AVCaptureDeviceInput"), S("deviceInputWithDevice:error:"), dev, (id *)0);
	id s = m0(m0(C("AVCaptureSession"), "alloc"), "init"), out = m0(m0(C("AVCaptureVideoDataOutput"), "alloc"), "init");
	int bgra = 0x42475241;
	CFNumberRef n = CFNumberCreate(0, 3, &bgra);
	if (!in || !s || !out || !n) return CAMF_FAILED;
	if (preset && r1(s, "canSetSessionPreset:", preset)) m1(s, "setSessionPreset:", preset);
	m1(out, "setVideoSettings:", ((id (*)(id, SEL, id, id))objc_msgSend)(C("NSDictionary"), S("dictionaryWithObject:forKey:"), (id)n, key));
	CFRelease(n);
	((void (*)(id, SEL, id, void *))objc_msgSend)(out, S("setSampleBufferDelegate:queue:"), gCtl, queue("org.camera-preview.feed", (void *)0));
	if (!r1(s, "canAddInput:", in) || !r1(s, "canAddOutput:", out)) return CAMF_FAILED;
	m1(s, "addInput:", in);
	m1(s, "addOutput:", out);
	m0(s, "startRunning");                         /* session, output and queue live until the process ends */
	feedWatchIn(8);
	return CAMF_LIVE;
}
static void feedStart(void) {
	long st = camStatus();
	permState(st == 3 ? 1 : st == 0 ? 3 : 2);
	if (st == 0) {
		camFeedState(CAMF_ASKING);
		if (!camAsk()) feedEnd(CAMF_OFF);
	} else if (st != 3)
		feedEnd(st == 1 ? CAMF_LIMITED : CAMF_OFF);
	else {
		int r = feedOpen();
		if (r != CAMF_LIVE) feedEnd(r);
	}
}
static void feedGone(id self, SEL _c, id o) { _exit(0); }

/* ---- controller ---- */
/* the runtime calls of 10.5: this program starts on 10.14 at the earliest (LSMinimumSystemVersion, LC_BUILD_VERSION) */
/* sym-ok(objc_allocateClassPair): 10.14+ program */ /* sym-ok(objc_registerClassPair): 10.14+ program */
/* sym-ok(class_addMethod): 10.14+ program */
/* sym-ok(_NSConcreteGlobalBlock): camAsk returns 0 without it */ /* sym-ok(CMSampleBufferGetImageBuffer): feedOpen returns without it */
static void cAsked(id self, SEL _c, id o) {
	gAsking = 0;
	if (!gFeed) camStart();
	else if (camStatus() == 0) feedEnd(CAMF_OFF);  /* closed without an answer: never ask in a loop */
	else feedStart();
}
static void cPrivacy(id self, SEL _c, id o) {
	id ws = m0(C("NSWorkspace"), "sharedWorkspace");
	const char *u[2] = {"x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension?Privacy_Camera",
		"x-apple.systempreferences:com.apple.preference.security?Privacy_Camera"};
	for (int i = darwin() >= 22 ? 0 : 1; i < 2; i++) {
		id url = m1(C("NSURL"), "URLWithString:", ns(u[i]));
		if (url && ((BOOL (*)(id, SEL, id))objc_msgSend)(ws, S("openURL:"), url))
			return;
	}
}
static void cStart(id self, SEL _c, id o) { camStart(); }
static void cStop(id self, SEL _c, id o) { camStop(); }
static BOOL cLastWin(id self, SEL _c, id app) { return 1; }

static id menuItem(id menu, const char *t, const char *act, const char *key) {
	id it = ((id (*)(id, SEL, id, SEL, id))objc_msgSend)(m0(C("NSMenuItem"), "alloc"),
		S("initWithTitle:action:keyEquivalent:"), ns(t), act ? S(act) : (SEL)0, ns(key));
	m1(menu, "addItem:", it);
	m0(it, "release");
	return it;
}
static id subMenu(id bar, const char *t) {
	id it = menuItem(bar, t, 0, "");
	id m = m1(m0(C("NSMenu"), "alloc"), "initWithTitle:", ns(t));
	m1(it, "setSubmenu:", m);
	m0(m, "release");
	return m;
}

int main(int argc, char **argv) {
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	gFeed = argc == 3 && !strcmp(argv[1], "--feed");
	id app = m0(C("NSApplication"), "sharedApplication");   /* first: open may wait until we have registered */
	if (gFeed && !camFeedConnect(argv[2])) return 1;
	if (!gFeed && responds(app, "setActivationPolicy:"))   /* LSUIElement: no Dock icon while it feeds the pane */
		mL(app, "setActivationPolicy:", 0);
	id dom = m1(m0(C("NSBundle"), "mainBundle"), "objectForInfoDictionaryKey:", ns("CamPermDomain"));
	if (dom && CFGetTypeID((CFTypeRef)dom) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)dom, gDom, sizeof(gDom), UTF8);

	id cls = objc_allocateClassPair(C("NSObject"), "XPSCameraPreviewCtl", 0);
	class_addMethod(cls, S("camAsked:"), (void (*)(void))cAsked, "v@:@");
	class_addMethod(cls, S("openPrivacy:"), (void (*)(void))cPrivacy, "v@:@");
	class_addMethod(cls, S("applicationShouldTerminateAfterLastWindowClosed:"), (void (*)(void))cLastWin, "c@:@");
	class_addMethod(cls, S("applicationDidBecomeActive:"), (void (*)(void))cStart, "v@:@");
	class_addMethod(cls, S("applicationDidUnhide:"), (void (*)(void))cStart, "v@:@");
	class_addMethod(cls, S("applicationDidHide:"), (void (*)(void))cStop, "v@:@");
	class_addMethod(cls, S("windowDidDeminiaturize:"), (void (*)(void))cStart, "v@:@");
	class_addMethod(cls, S("windowDidMiniaturize:"), (void (*)(void))cStop, "v@:@");
	class_addMethod(cls, S("windowWillClose:"), (void (*)(void))cStop, "v@:@");
	class_addMethod(cls, S("screensWoke:"), (void (*)(void))cStart, "v@:@");
	class_addMethod(cls, S("screensSlept:"), (void (*)(void))cStop, "v@:@");
	class_addMethod(cls, S("feedWatch:"), (void (*)(void))feedWatch, "v@:@");
	class_addMethod(cls, S("feedGone:"), (void (*)(void))feedGone, "v@:@");
	class_addMethod(cls, S("captureOutput:didOutputSampleBuffer:fromConnection:"), (void (*)(void))feedPicture, "v@:@@@");
	objc_registerClassPair(cls);
	gCtl = m0(m0(cls, "alloc"), "init");
	m1(app, "setDelegate:", gCtl);

	if (gFeed) {
		void *t;
		((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(m0(m0(C("NSWorkspace"), "sharedWorkspace"), "notificationCenter"),
			S("addObserver:selector:name:object:"), gCtl, S("feedGone:"), ns("NSWorkspaceScreensDidSleepNotification"), (id)0);
		if (pthread_create(&t, 0, camfAcks, 0)) return 1;
		feedStart();
		m0(app, "run");
		return 0;
	}
	id bar = m0(m0(C("NSMenu"), "alloc"), "init");
	id am = subMenu(bar, "Camera Preview");
	menuItem(am, "Hide Camera Preview", "hide:", "h");
	menuItem(am, "Quit Camera Preview", "terminate:", "q");
	id wm = subMenu(bar, "Window");
	menuItem(wm, "Close", "performClose:", "w");
	menuItem(wm, "Minimize", "performMiniaturize:", "m");
	m1(app, "setMainMenu:", bar);
	if (responds(app, "setWindowsMenu:"))
		m1(app, "setWindowsMenu:", wm);
	m0(bar, "release");

	gWin = ((id (*)(id, SEL, HRect, NSUInteger, NSUInteger, BOOL))objc_msgSend)(m0(C("NSWindow"), "alloc"),
		S("initWithContentRect:styleMask:backing:defer:"), (HRect){0, 0, kW, kH}, 1UL | 2UL | 4UL, 2UL, 0);
	m1(gWin, "setTitle:", ns("Camera Preview"));
	mB(gWin, "setReleasedWhenClosed:", 0);
	m1(gWin, "setDelegate:", gCtl);
	m1(gWin, "setBackgroundColor:", m0(C("NSColor"), "blackColor"));
	id cv = m0(gWin, "contentView");
	id esc = ((id (*)(id, SEL, HRect))objc_msgSend)(m0(C("NSButton"), "alloc"), S("initWithFrame:"), (HRect){0, 0, 0, 0});
	mB(esc, "setTransparent:", 1);                 /* Escape closes the window, as the pane's sheets do (escTwin) */
	mB(esc, "setRefusesFirstResponder:", 1);
	m1(esc, "setTarget:", gWin);
	((void (*)(id, SEL, SEL))objc_msgSend)(esc, S("setAction:"), S("performClose:"));
	m1(esc, "setKeyEquivalent:", ns("\x1b"));
	m1(cv, "addSubview:", esc);
	m0(esc, "release");
	gView = ((id (*)(id, SEL, HRect))objc_msgSend)(m0(C("NSView"), "alloc"), S("initWithFrame:"), (HRect){0, 0, kW, kH});
	m1(cv, "addSubview:", gView);
	m0(gView, "release");
	gMsg = ((id (*)(id, SEL, HRect))objc_msgSend)(m0(C("NSTextField"), "alloc"), S("initWithFrame:"),
		(HRect){60, kH / 2 - 10, kW - 120, 60});
	mB(gMsg, "setEditable:", 0);
	mB(gMsg, "setSelectable:", 0);
	mB(gMsg, "setBezeled:", 0);
	mB(gMsg, "setDrawsBackground:", 0);
	mL(gMsg, "setAlignment:", 2);                  /* centred (NSTextAlignmentCenter on the Mac) */
	m1(gMsg, "setTextColor:", m0(C("NSColor"), "whiteColor"));
	m1(gMsg, "setFont:", ((id (*)(id, SEL, double))objc_msgSend)(C("NSFont"), S("systemFontOfSize:"), 13.0));
	m1(cv, "addSubview:", gMsg);
	m0(gMsg, "release");
	gBtn = ((id (*)(id, SEL, HRect))objc_msgSend)(m0(C("NSButton"), "alloc"), S("initWithFrame:"),
		(HRect){kW / 2 - 110, kH / 2 - 54, 220, 32});
	mL(gBtn, "setBezelStyle:", 1);                 /* rounded push button */
	m1(gBtn, "setTitle:", ns("Open Privacy Settings\xE2\x80\xA6"));
	m1(gBtn, "setTarget:", gCtl);
	((void (*)(id, SEL, SEL))objc_msgSend)(gBtn, S("setAction:"), S("openPrivacy:"));
	m1(cv, "addSubview:", gBtn);
	m0(gBtn, "release");
	showMsg("", 0);

	id nc = m0(m0(C("NSWorkspace"), "sharedWorkspace"), "notificationCenter");
	((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(nc, S("addObserver:selector:name:object:"), gCtl, S("screensSlept:"),
		ns("NSWorkspaceScreensDidSleepNotification"), (id)0);
	((void (*)(id, SEL, id, SEL, id, id))objc_msgSend)(nc, S("addObserver:selector:name:object:"), gCtl, S("screensWoke:"),
		ns("NSWorkspaceScreensDidWakeNotification"), (id)0);

	if (!responds(gWin, "setFrameUsingName:") || !((BOOL (*)(id, SEL, id))objc_msgSend)(gWin, S("setFrameUsingName:"),
		ns("CameraPreview")))
		m0(gWin, "center");
	m1(gWin, "setFrameAutosaveName:", ns("CameraPreview"));
	m1(gWin, "makeKeyAndOrderFront:", (id)0);
	mB(app, "activateIgnoringOtherApps:", 1);
	camStart();                                    /* again on becoming active, once the window is really on screen */
	m0(app, "run");
	camStop();
	m0(pool, "drain");
	return 0;
}
