/* inplive1 (24 Dec 2026, owner).
   The panes only wrote the preference files, which macOS reads at login. macOS keeps the values in use in IOHIDSystem's
   parameters, which every trackpad and keyboard driver follows. Call inpBackEnd() before the preference is written (Apple's
   class may skip a value that is already there) and inpLive() after it:
   1. MTTGestureBackEnd (PreferencePanesSupport), the class Apple's own Trackpad pane uses. It also keeps the per-computer
      copies (com.apple.mouse.tapBehavior and so on). Used only when it is there and takes the argument we expect.
   2. IOHIDSetCFTypeParameter, IOKit's own way, for every key, also where the class is missing.
   Everything is looked up at run time, so an older or newer macOS without a piece just skips it.
   Needs from the including file: objc_getClass, sel_registerName, objc_msgSend, dlopen, dlsym, usleep, IOKit and CoreFoundation.
   Main thread only. inpLive returns 1 when the running macOS has the new value, 0 when it will only have it after the next login. */
extern int usleep(unsigned);
static const struct { const char *key, *sel; } kInpSel[] = {
	{"Clicking", "setTapBehavior:"}, {"TrackpadRightClick", "setTwoFingerSecondaryClick:"},
	{"TrackpadCornerSecondaryClick", "setCornerClickBehavior:"}, {"TrackpadThreeFingerTapGesture", "setThreeFingerTap:"},
	{"FirstClickThreshold", "setClickPressureLevel:"}, {"ForceSuppressed", "setForceSuppressed:"},
	{"com.apple.trackpad.forceClick", "setForceClick:"}, {"com.apple.trackpad.scaling", "setTrackSpeedRaw:"},
	{"TrackpadPinch", "setTwoFingerPinch:"}, {"TrackpadRotate", "setTwoFingerRotate:"},
	{"TrackpadTwoFingerDoubleTapGesture", "setTwoFingerDoubleTap:"}, {"TrackpadScroll", "setScroll:"},
	{"TrackpadTwoFingerFromRightEdgeSwipeGesture", "setTwoFingerFromRightEdgeSwipe:"},
	{"TrackpadThreeFingerHorizSwipeGesture", "setThreeFingerHorizSwipe:"}, {"TrackpadFourFingerHorizSwipeGesture", "setFourFingerHorizSwipe:"},
	{"TrackpadThreeFingerVertSwipeGesture", "setThreeFingerVertSwipe:"}, {"TrackpadFourFingerVertSwipeGesture", "setFourFingerVertSwipe:"},
	{"TrackpadFourFingerPinchGesture", "setMultiFingerPinch:"}, {0, 0}};
static void *inpPPS(void) {                        /* Apple's framework; since macOS 11 it is only in the shared cache, dlopen finds it there */
	static void *h;
	static int tried;
	if (!tried) {
		tried = 1;
		h = dlopen("/System/Library/PrivateFrameworks/PreferencePanesSupport.framework/Versions/A/PreferencePanesSupport", 1);
	}
	return h;
}
static void inpBackEnd(const char *key, double v) {
	const char *sel = 0;
	for (int i = 0; kInpSel[i].key; i++)
		if (!strcmp(kInpSel[i].key, key)) sel = kInpSel[i].sel;
	if (!sel || !inpPPS())
		return;
	id cls = (id)objc_getClass("MTTGestureBackEnd"), o = 0;
	void *(*getM)(id, SEL) = (void *(*)(id, SEL))dlsym((void *)-2, "class_getInstanceMethod");
	const char *(*enc)(void *) = (const char *(*)(void *))dlsym((void *)-2, "method_getTypeEncoding");
	if (!cls || !getM || !enc)
		return;
	static const char *const acc[2] = {"sharedInstance", "shared"};
	for (int i = 0; i < 2 && !o; i++)
		if (((signed char (*)(id, SEL, SEL))objc_msgSend)(cls, sel_registerName("respondsToSelector:"), sel_registerName(acc[i])))
			o = ((id (*)(id, SEL))objc_msgSend)(cls, sel_registerName(acc[i]));
	SEL s = sel_registerName(sel);
	void *m = o ? getM(cls, s) : 0;                /* sym-ok: getM and enc tested above */
	const char *t = m ? enc(m) : 0;                /* "v24@0:8q16": what comes after the ':' and its offset is the argument */
	if (!t || t[0] != 'v' || !(t = strchr(t, ':')))
		return;
	for (t++; *t >= '0' && *t <= '9'; t++) {}
	if (*t == 'q')
		((void (*)(id, SEL, long long))objc_msgSend)(o, s, (long long)v);
	else if (*t == 'i')
		((void (*)(id, SEL, int))objc_msgSend)(o, s, (int)v);
	else if (*t == 'c' || *t == 'B')
		((void (*)(id, SEL, signed char))objc_msgSend)(o, s, v != 0);
	else if (*t == 'd')
		((void (*)(id, SEL, double))objc_msgSend)(o, s, v);
}
static double inpNum(CFTypeRef p, double def) {
	double v = def;
	if (p && CFGetTypeID(p) == CFBooleanGetTypeID())
		v = CFBooleanGetValue((CFBooleanRef)p) ? 1 : 0;
	else if (p && CFGetTypeID(p) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)p, 13 /* double */, &v);
	return v;
}
static int inpHid(const char *key, long long v, int isBool) {   /* 1 = macOS took it */
	unsigned int (*op)(void) = (unsigned int (*)(void))dlsym((void *)-2, "NXOpenEventStatus");
	void (*cl)(unsigned int) = (void (*)(unsigned int))dlsym((void *)-2, "NXCloseEventStatus");
	int (*set)(unsigned int, CFStringRef, CFTypeRef) = (int (*)(unsigned int, CFStringRef, CFTypeRef))dlsym((void *)-2, "IOHIDSetCFTypeParameter");
	int (*cp)(unsigned int, CFStringRef, CFTypeRef *) = (int (*)(unsigned int, CFStringRef, CFTypeRef *))dlsym((void *)-2, "IOHIDCopyCFTypeParameter");
	if (!op || !cl || !set || !cp)
		return 0;
	unsigned int h = op();
	if (!h)
		return 0;
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef old = 0, val = 0;
	int ok = 0;
	if (k && !cp(h, k, &old) && old)               /* the same kind of value as macOS has there now */
		isBool = CFGetTypeID(old) == CFBooleanGetTypeID();
	val = isBool ? CFRetain(v ? kCFBooleanTrue : kCFBooleanFalse) : (CFTypeRef)CFNumberCreate(0, kCFNumberSInt64Type, &v);
	if (k && val)
		ok = set(h, k, val) == 0;
	if (old) CFRelease(old);
	if (val) CFRelease(val);
	if (k) CFRelease(k);
	cl(h);
	return ok;
}
static int inpDriver(const char *key, double v) {  /* what the running trackpad driver holds: 1 = v, 0 = something else, -1 = no trackpad or no such key */
	io_iterator_t it = 0;
	int r = -1;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("AppleMultitouchDevice"), &it) || !it)
		return -1;
	CFStringRef pk = CFStringCreateWithCString(0, "MultitouchPreferences", kCFStringEncodingUTF8),
		k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	io_object_t e;
	while ((e = IOIteratorNext(it))) {
		CFTypeRef d = pk ? IORegistryEntryCreateCFProperty(e, pk, 0, 0) : 0;
		CFTypeRef p = d && k && CFGetTypeID(d) == CFDictionaryGetTypeID() ? CFDictionaryGetValue((CFDictionaryRef)d, k) : 0;
		if (p && r != 0)
			r = inpNum(p, -1) == v;
		if (d) CFRelease(d);
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
	if (pk) CFRelease(pk);
	if (k) CFRelease(k);
	return r;
}
static void inpNote(const char *name) {
	CFStringRef n = CFStringCreateWithCString(0, name, kCFStringEncodingUTF8);
	if (!n)
		return;
	CFNotificationCenterPostNotification(CFNotificationCenterGetDistributedCenter(), n, 0, 0, 1);
	CFRelease(n);
}
/* key = the preference's own name, v = the value just written there */
static int inpLive(const char *key, char kind, double v) {
	if (!strcmp(key, "com.apple.swipescrolldirection")) {
		void *h = inpPPS();
		void (*dir)(signed char) = h ? (void (*)(signed char))dlsym(h, "setSwipeScrollDirection") : 0;
		if (!dir)
			return 0;
		dir(v != 0);
		inpNote("SwipeScrollDirectionDidChangeNotification");
		return 1;
	}
	if (!strcmp(key, "AppleEnableSwipeNavigateWithScrolls")) {
		inpNote("AppleEnableSwipeNavigateWithScrollsDidChangeNotification");
		return 1;
	}
	if (!strcmp(key, "com.apple.trackpad.scaling"))
		return inpHid("HIDTrackpadAcceleration", (long long)(v * 65536.0 + 0.5), 0);
	if (!strcmp(key, "KeyRepeat"))                 /* the preference counts in 15 ms steps, the driver in nanoseconds */
		return inpHid("HIDKeyRepeat", (long long)(v * 15000000.0), 0);
	if (!strcmp(key, "InitialKeyRepeat"))
		return inpHid("HIDInitialKeyRepeat", (long long)(v * 15000000.0), 0);
	if (!strcmp(key, "com.apple.keyboard.fnState"))
		return inpHid("HIDFKeyMode", v != 0, 0);
	if (!strcmp(key, "com.apple.trackpad.forceClick"))
		return 1;                                  /* apps read the preference; ForceSuppressed carries it to the driver */
	int ok = inpHid(key, (long long)v, kind == 'b'), d = inpDriver(key, v);
	for (int i = 0; i < 5 && d == 0; i++) {        /* the driver may take a moment */
		usleep(30000);
		d = inpDriver(key, v);
	}
	return d < 0 ? ok : d;
}
