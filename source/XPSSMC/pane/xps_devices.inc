#ifndef TG_STEP
#define TG_STEP 28
#endif
/* pv8: the pane has no SDK headers; what this file and xps_input.inc use beyond mon_sys.h */
typedef io_object_t io_iterator_t;
extern kern_return_t IORegistryEntryGetName(io_object_t entry, char *name);
/* ddc1f: the kernel call fills a whole io_name_t (128 bytes, zeros to the end), so never hand it a smaller buffer */
static void regName(io_object_t o, char *out, size_t n) {
	char nm[128] = "";
	IORegistryEntryGetName(o, nm);
	snprintf(out, n, "%s", nm);
}
extern long long atoll(const char *s);
extern void *dlopen(const char *path, int mode);
typedef CFTypeRef CFPropertyListRef;
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];   /* structs, only their address is used */
extern CFDictionaryRef CFDictionaryCreate(CFAllocatorRef a, const void **keys, const void **values, CFIndex n, const void *kcb, const void *vcb);
static id popRow(id view, CGFloat x, CGFloat y, CGFloat lw, const char *name, const char **items, int n, const char *action, long tag);
static void tip(id control, const char *t);
/* local helpers, so the pane imports nothing new (symgate) */
static void xcat(char *dst, size_t n, const char *src) { size_t l = strlen(dst); snprintf(dst + l, n > l ? n - l : 0, "%s", src); }
static double xfabs(double v) { return v < 0 ? -v : v; }
static long long xllabs(long long v) { return v < 0 ? -v : v; }
#ifndef KERN_SUCCESS
#define KERN_SUCCESS 0
#endif
#define kXCFNumberDoubleType 13
/* xps_devices.inc (pv8, 17 Dec 2026; owner
   
   ). Devices > Thunderbolt and
   SD Card lose their graphs and gain what is plugged in; Devices > USB lists every USB device by port; Devices >
   Displays lists the screens, with Detect Displays (moved from Thunderbolt), automatic detection and mirroring.
   Lists are read from the I/O Registry at most every 3 s while the pane shows. Included before xps_input.inc. */

/* ---- one property as text ---- */
static int regStr(io_object_t o, const char *key, char *out, size_t n) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef p = k ? IORegistryEntryCreateCFProperty(o, k, 0, 0) : 0;
	if (k) CFRelease(k);
	out[0] = 0;
	if (p && CFGetTypeID(p) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)p, out, (CFIndex)n, kCFStringEncodingUTF8);
	else if (p && CFGetTypeID(p) == CFDataGetTypeID()) {
		long l = CFDataGetLength((CFDataRef)p);
		if (l > (long)n - 1) l = (long)n - 1;
		if (l > 0) memcpy(out, CFDataGetBytePtr((CFDataRef)p), (size_t)l);
		out[l > 0 ? l : 0] = 0;
	}
	if (p) CFRelease(p);
	return out[0] != 0;
}
static long long regNum(io_object_t o, const char *key, long long def) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef p = k ? IORegistryEntryCreateCFProperty(o, k, 0, 0) : 0;
	if (k) CFRelease(k);
	long long v = def;
	if (p && CFGetTypeID(p) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)p, kCFNumberSInt64Type, &v);
	else if (p && CFGetTypeID(p) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)p) >= 2) {
		const unsigned char *b = CFDataGetBytePtr((CFDataRef)p);
		v = b[0] | (b[1] << 8);
	}
	if (p) CFRelease(p);
	return v;
}
/* pv28: the layout AppleALC was given (HDEF alc-layout-id, else layout-id); -1 when unknown */
static long long hdefLayout(void) {
	long long lay = -1;
	io_iterator_t it = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOPCIDevice"), &it) == KERN_SUCCESS && it) {
		io_object_t o;
		while ((o = IOIteratorNext(it))) {
			char nm[128] = "";
			IORegistryEntryGetName(o, nm);
			if (lay < 0 && !strcmp(nm, "HDEF"))
				lay = regNum(o, "alc-layout-id", regNum(o, "layout-id", -1));
			IOObjectRelease(o);
		}
		IOObjectRelease(it);
	}
	return lay;
}
/* 1 = o sits under the USB-C port's Alpine Ridge controller (Thunderbolt 3 USB 3.1: 8086:15b5 / 15b6 / 15c1 / 15d4 / 15db) */
static int onTypeC(io_object_t o) {
	io_object_t cur = o, par;                      /* o stays the caller's: only parents are released here */
	for (int d = 0; d < 24; d++) {
		if (IORegistryEntryGetParentEntry(cur, "IOService", &par)) {
			if (cur != o) IOObjectRelease(cur);
			return 0;
		}
		if (cur != o) IOObjectRelease(cur);
		cur = par;
		long long ven = regNum(cur, "vendor-id", -1), dev = regNum(cur, "device-id", -1);
		if (ven == 0x8086 && (dev == 0x15b5 || dev == 0x15b6 || dev == 0x15c1 || dev == 0x15d4 || dev == 0x15db)) {
			IOObjectRelease(cur);
			return 1;
		}
		if (ven >= 0) {                            /* the first PCI device up the tree decides */
			IOObjectRelease(cur);
			return 0;
		}
	}
	IOObjectRelease(cur);
	return 0;
}
static const char *usbSpeed(long long s) {
	switch (s) {
	case 0: return "1.5 Mb/s";
	case 1: return "12 Mb/s";
	case 2: return "480 Mb/s";
	case 3: return "5 Gb/s";
	case 4: return "10 Gb/s";
	default: return "";
	}
}

/* pv21 (owner 17 Dec): a built-in device is one whose port the USB map
   marks internal (UsbConnector 255 on the parent port), or one this laptop always has inside, even on a port
   the map gets wrong: the Bluetooth radio, the touchscreen, the integrated camera, a fingerprint reader and an internal USB card reader
   (the 9550's own reader is PCIe, so it shows under SD Card instead). They get a "Built-in" group and plain names. */
static int xhas(const char *h, const char *n) {    /* case-blind strstr (SDK-less: no strcasestr) */
	size_t ln = strlen(n);
	for (; *h; h++) {
		size_t i = 0;
		while (i < ln && h[i] && (h[i] | 32) == (n[i] | 32)) i++;
		if (i == ln) return 1;
	}
	return 0;
}
static int usbBuiltIn(io_object_t o, const char *name, long long cls, long long vid, char *nice, size_t n, int *kind) {
	long long conn = -1;
	io_object_t par;
	nice[0] = 0;
	*kind = 0;
	if (!IORegistryEntryGetParentEntry(o, "IOService", &par)) {
		conn = regNum(par, "UsbConnector", -1);
		if (conn < 0 && regNum(par, "port-type", -1) == 2)   /* pv23 (Acer 7m parity): AppleUSBHostPort "internal" */
			conn = 255;
		IOObjectRelease(par);
	}
	if (cls == 0xE0 || xhas(name, "Bluetooth") || (vid == 0x8087 && !xhas(name, "hub"))) *kind = 1;
	else if (vid == 0x04f3 || xhas(name, "Touchscreen") || xhas(name, "Touch Screen")) *kind = 2;
	else if (((xhas(name, "Webcam") || xhas(name, "Camera")) &&
	          (xhas(name, "Integrated") || xhas(name, "Internal") || xhas(name, "Built-in") || conn == 255)) ||
	         xhas(name, "Crystal Eye") || xhas(name, "EasyCamera") || xhas(name, "Chicony") || xhas(name, "Suyin") ||
	         xhas(name, "Bison")) *kind = 3;                /* laptop camera makers (Acer 7m parity) */
	else if (vid == 0x138a || vid == 0x27c6 || xhas(name, "Fingerprint")) *kind = 4;   /* Validity / Goodix readers */
	else if (xhas(name, "Card Reader") && (xhas(name, "Integrated") || xhas(name, "Internal") || conn == 255)) *kind = 5;
	if (*kind == 1) snprintf(nice, n, vid == 0x8087 ? "Bluetooth (Intel)" : "Bluetooth");
	else if (*kind == 2) snprintf(nice, n, vid == 0x04f3 ? "Touchscreen (ELAN)" : "Touchscreen");
	else if (*kind == 3) snprintf(nice, n, "Camera");
	else if (*kind == 4) snprintf(nice, n, "Fingerprint Reader");
	else if (*kind == 5) snprintf(nice, n, "SD Card Reader");
	return conn == 255 || *kind != 0;              /* a port mapped internal, or a part only ever found inside */
}
/* ---- the lists ---- */
#define DEV_TXT 1600
static char gUsbTxt[DEV_TXT], gTbTxt[DEV_TXT], gDispTxt[DEV_TXT];
static int gUsbN, gTbN, gDispN;
static double gDevAt;
static void usbList(void) {                         /* pv13 (mockup 17 Dec): a tree, hubs with what hangs off them */
	char a[DEV_TXT] = "", c[DEV_TXT] = "", bi[DEV_TXT] = "", name[96], ven[64], pn[32], nice[64];
	int na_ = 0, nc = 0, nb = 0, ne = 0;
	static struct { unsigned loc; int tc, bi; char line[200]; } e[32];
	io_iterator_t it = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOUSBHostDevice"), &it) == 0 && it) {
		io_object_t o;
		while ((o = IOIteratorNext(it))) {
			if (ne >= 32) { IOObjectRelease(o); continue; }
			if (!regStr(o, "USB Product Name", name, sizeof(name)) && !regStr(o, "kUSBProductString", name, sizeof(name)))
				regName(o, name, sizeof(name));
			ven[0] = 0;
			regStr(o, "USB Vendor Name", ven, sizeof(ven));
			long long sp = regNum(o, "Device Speed", regNum(o, "kUSBCurrentSpeed", -1));
			long long cls = regNum(o, "bDeviceClass", -1);
			unsigned loc = (unsigned)regNum(o, "locationID", 0);
			int tc = onTypeC(o);
			pn[0] = 0;
			if (DBG) {
				io_object_t par;
				if (!IORegistryEntryGetParentEntry(o, "IOService", &par)) {
					regName(par, pn, sizeof(pn));
					IOObjectRelease(par);
				}
			}
			int kind, in = usbBuiltIn(o, name, cls, regNum(o, "idVendor", -1), nice, sizeof(nice), &kind);
			if (in && nice[0]) {                   /* plain name; the USB name stays in Debug */
				if (DBG) snprintf(pn + strlen(pn), sizeof(pn) - strlen(pn), "%s%.20s", pn[0] ? ", " : "", name);
				snprintf(name, sizeof(name), "%s", nice);
				ven[0] = 0;
			}
			int tier = 0;                          /* locationID: bus in the top byte, then one nibble per hub tier */
			for (int b = 20; b >= 0 && ((loc >> b) & 0xF); b -= 4) tier++;
			int vn = ven[0] && !strstr(name, ven);
			char ports[32] = "";
			if (cls == 9) {
				long long np = regNum(o, "bNumPorts", -1);
				if (np > 0) snprintf(ports, sizeof(ports), ", hub with %lld ports", np);
				else snprintf(ports, sizeof(ports), ", hub");
			}
			if (in) tier = 0;                      /* built-in: no tree, one row each */
			snprintf(e[ne].line, sizeof(e[ne].line), "%*s%s%s%s%s%s\t%s%s%s\n", tier > 1 ? (tier - 2) * 3 : 0, "",   /* pv18: name \t detail */
				name, vn ? " (" : "", vn ? ven : "", vn ? ")" : "", ports,
				usbSpeed(sp), pn[0] && usbSpeed(sp)[0] ? ", " : "", pn);
			e[ne].loc = loc, e[ne].tc = tc, e[ne].bi = in;
			ne++;
			IOObjectRelease(o);
		}
		IOObjectRelease(it);
	}
	for (int i = 1; i < ne; i++)                   /* in port order, so a hub comes just before what is on it */
		for (int j = i; j > 0 && e[j - 1].loc > e[j].loc; j--) {
			char t[sizeof(e[0])];
			memcpy(t, &e[j], sizeof(t)); memcpy(&e[j], &e[j - 1], sizeof(t)); memcpy(&e[j - 1], t, sizeof(t));
		}
	for (int i = 0; i < ne; i++) {
		char *dst = e[i].bi ? bi : e[i].tc ? c : a;
		if (strlen(dst) + strlen(e[i].line) < DEV_TXT - 1)
			xcat(dst, DEV_TXT, e[i].line);
		if (e[i].bi) nb++; else if (e[i].tc) nc++; else na_++;
	}
	char hb[DEV_TXT + 24] = "";
	if (nb) snprintf(hb, sizeof(hb), "#Built-in\t%d\n%s", nb, bi);
	snprintf(gUsbTxt, sizeof(gUsbTxt), "%s#USB-A ports\t%d\n%s#USB-C port\t%d\n%s", hb, na_, na_ ? a : "-Nothing plugged in\n",
		nc, nc ? c : "-Nothing plugged in\n");      /* pv18: # = group heading, - = empty port */
	gUsbN = na_ + nc;                              /* plugged in: the built-ins don't count */
	/* Thunderbolt: every switch past the laptop's own (Route String 0), with its depth in the chain */
	char t[DEV_TXT] = "";
	int nt = 0;
	it = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOThunderboltSwitch"), &it) == 0 && it) {
		io_object_t o;
		while ((o = IOIteratorNext(it))) {
			long long depth = regNum(o, "Depth", -1), route = regNum(o, "Route String", 0);
			if (depth > 0 || route != 0) {
				char vn[64], mn[64], line[200];
				if (!regStr(o, "Device Vendor Name", vn, sizeof(vn))) snprintf(vn, sizeof(vn), "Thunderbolt");
				if (!regStr(o, "Device Model Name", mn, sizeof(mn))) snprintf(mn, sizeof(mn), "device");
				int dd = depth > 0 ? (int)depth : 1;
				snprintf(line, sizeof(line), "%*s%s %s\t%s\n", (dd - 1) * 3, "", vn, mn, dd > 1 ? "Chained" : "Thunderbolt");
				if (strlen(t) + strlen(line) < DEV_TXT - 1)
					xcat(t, DEV_TXT, line);
				nt++;
			}
			IOObjectRelease(o);
		}
		IOObjectRelease(it);
	}
	char tc[DEV_TXT];
	snprintf(tc, sizeof(tc), "%s", nc ? c : "");
	snprintf(gTbTxt, sizeof(gTbTxt), "%s%s%s%s", nt ? "#Thunderbolt\n" : "", t, nc ? "#USB\n" : "", tc);
	if (!nt && !nc)
		snprintf(gTbTxt, sizeof(gTbTxt), "-Nothing plugged in");
	gTbN = nt + nc;
}

/* ---- screens (AppKit's NSScreen; CoreGraphics by name for mirroring) ---- */
typedef int (*CGBeginFn)(void **);
typedef int (*CGMirFn)(void *, unsigned, unsigned);
typedef int (*CGDoneFn)(void *, int);
typedef int (*CGListFn)(unsigned, unsigned *, unsigned *);
typedef unsigned (*CGMainFn)(void);
typedef unsigned (*CGMirrorsFn)(unsigned);
static void *cgSym(const char *n) {
	static void *h;
	if (!h)
		h = dlopen("/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics", 1);
	return h ? dlsym(h, n) : 0;   /* sym-ok: every caller tests the result */
}
/* pv9 (owner 17 Dec
   ): each screen
   as a tile, as macOS's Displays settings shows them */
static struct { char name[96], size[64]; int builtin, tv; unsigned did; } gScr[4];
static id gLapImg;                                 /* the header's laptop picture (loadMainView), for the built-in screen */
typedef int (*CGBuiltinFn)(unsigned);
static void *cgSym(const char *n);
typedef const void *(*CGCurModeFn)(unsigned);
typedef void (*CGModeRelFn)(const void *);
typedef double (*CGModeHzFn)(const void *);
static int scrHz(unsigned did) {                   /* ext1: the rate a screen runs at; 0 when macOS doesn't say */
	CGCurModeFn cur = (CGCurModeFn)cgSym("CGDisplayCopyDisplayMode");
	CGModeRelFn rel = (CGModeRelFn)cgSym("CGDisplayModeRelease");
	CGModeHzFn hz = (CGModeHzFn)cgSym("CGDisplayModeGetRefreshRate");
	const void *md = did && cur && rel && hz ? cur(did) : 0;   /* sym-ok: every pointer tested here */
	int v = md ? (int)(hz(md) + 0.5) : 0;
	if (md) rel(md);
	return v;
}
static void dispList(void) {
	char t[DEV_TXT] = "";
	int n = 0;
	CGBuiltinFn isB = (CGBuiltinFn)cgSym("CGDisplayIsBuiltin");
	CFStringRef nk = CFStringCreateWithCString(0, "NSScreenNumber", kCFStringEncodingUTF8);
	id scr = m0(C("NSScreen"), "screens");
	long cnt = scr ? mGetLong(scr, "count") : 0;
	for (long i = 0; i < cnt && i < 8; i++) {
		id s = mIdx(scr, "objectAtIndex:", i);
		char name[96] = "";
		if (responds(s, "localizedName")) {        /* 10.15+ */
			id ln = m0(s, "localizedName");
			const char *u = ln ? ((const char *(*)(id, SEL))objc_msgSend)(ln, S("UTF8String")) : 0;
			if (u) snprintf(name, sizeof(name), "%s", u);
		}
		if (!name[0])
			snprintf(name, sizeof(name), i ? "Screen %ld" : "Built-in Screen", i + 1);
		NSRect f = ui_rect(s, "frame");
		double sc = responds(s, "backingScaleFactor") ? ((double (*)(id, SEL))objc_msgSend)(s, S("backingScaleFactor")) : 1.0;
		char line[200];
		snprintf(line, sizeof(line), "%s%s\t%.0f \xC3\x97 %.0f%s\n", name, i == 0 ? " (main)" : "", f.size.width, f.size.height,
			sc > 1.5 ? " Retina" : "");
		if (strlen(t) + strlen(line) < DEV_TXT - 1)
			xcat(t, DEV_TXT, line);
		if (i < 4) {                               /* pv9: the tile's facts */
			id dd = m0(s, "deviceDescription"), num = dd && nk ? m1(dd, "objectForKey:", (id)nk) : 0;
			gScr[i].did = num ? (unsigned)mGetLong(num, "unsignedIntValue") : 0;
			gScr[i].builtin = gScr[i].did && isB ? isB(gScr[i].did) != 0 : i == 0 && !strstr(name, "Screen ");   /* sym-ok: isB tested */
			gScr[i].tv = strstr(name, "TV") || strstr(name, "Television");
			snprintf(gScr[i].name, sizeof(gScr[i].name), "%s", gScr[i].builtin && !strncmp(name, "Built-in Screen", 15) ? "Built-in Display" : name);
			int rate = scrHz(gScr[i].did);         /* ext1 (owner 23 Dec: a TV was sent 4K at 60 Hz): the rate in plain sight */
			snprintf(gScr[i].size, sizeof(gScr[i].size), "%.0f \xC3\x97 %.0f", f.size.width, f.size.height);
			if (rate) snprintf(gScr[i].size + strlen(gScr[i].size), 16, ", %d Hz", rate);
			else if (sc > 1.5) xcat(gScr[i].size, sizeof(gScr[i].size), " Retina");
		}
		n++;
	}
	if (nk) CFRelease(nk);
	snprintf(gDispTxt, sizeof(gDispTxt), "%s", n ? t : "-No screen found");
	gDispN = n;
}
static int dispMirrored(void) {
	CGListFn list = (CGListFn)cgSym("CGGetOnlineDisplayList");
	CGMirrorsFn mir = (CGMirrorsFn)cgSym("CGDisplayMirrorsDisplay");
	unsigned ids[8], n = 0;
	if (!list || !mir || list(8, ids, &n))   /* sym-ok: tested here */
		return 0;
	for (unsigned i = 0; i < n; i++)
		if (mir(ids[i]))
			return 1;
	return 0;
}

/* ---- per view: the labels and buttons the lists fill ---- */
static id gUsbL[3], gTbL[3], gDispL[3], gMirror[3], gSdOpen[3][2];
static id gTileImg[3][4], gTileName[3][4], gTileSub[3][4], gResPop[3];
static int gTileKind[3][4];                        /* 0 empty, 1 the laptop, 2 a monitor, 3 a TV: the picture shown */
static CGFloat gTileX0, gTileW;
/* pv12 (NATIVE-PANES.md 47c2b94f [S]): Apple's own word for the settings app on this macOS (System Preferences before 13) */
static id wrapL(id f) {                            /* pv13: a hint that may need two lines (label() truncates) */
	mLong(m0(f, "cell"), "setLineBreakMode:", 0);
	mBool(m0(f, "cell"), "setWraps:", 1);
	return f;
}
static const char *eraName(const char *e3, const char *e2) { return uiDarwin() < 22 ? e2 : e3; }
static id screenCrop(id view) {                    /* pv11: Model-<subsystem>-screen[-dark].png, the screen only (+1) */
	char nm[48];
	if (!gSysLive.hb_sub && !gSys.hb_sub)
		return 0;
	snprintf(nm, sizeof(nm), "Model-%08x-screen%s", (unsigned)(gPreview ? gSysLive.hb_sub : gSys.hb_sub), isDark(view) ? "-dark" : "");
	CFStringRef k = CFStringCreateWithCString(0, nm, kCFStringEncodingUTF8), t = CFStringCreateWithCString(0, "png", kCFStringEncodingUTF8);
	id p = k && t ? m2(m0(gSelf, "bundle"), "pathForResource:ofType:", (id)k, (id)t) : 0;
	if (k) CFRelease(k);
	if (t) CFRelease(t);
	return p ? m1(m0(C("NSImage"), "alloc"), "initWithContentsOfFile:", p) : 0;
}
static id gTileView[3];
/* pv18 (owner 17 Dec): an external screen
   gets the running macOS's own picture of it, loaded at run time (no Apple art ships): first the display's entry in
   /System/Library/Displays/.../Overrides/Icons.plist (vendor -> products -> display-icon, as Displays settings uses
   for Apple screens), then CoreTypes' photo-real display pictures, the SF symbol last. */
typedef unsigned (*CGVendFn)(unsigned);
static id fileImage(const char *path) {           /* +1, or 0 */
	if (!path || !path[0] || access(path, 4))
		return 0;
	CFStringRef p = CFStringCreateWithCString(0, path, kCFStringEncodingUTF8);
	id im = p ? m1(m0(C("NSImage"), "alloc"), "initWithContentsOfFile:", (id)p) : 0;
	if (p) CFRelease(p);
	return im;
}
static id overrideIcon(unsigned did) {             /* +1, or 0 */
	CGVendFn ven = (CGVendFn)cgSym("CGDisplayVendorNumber"), mod = (CGVendFn)cgSym("CGDisplayModelNumber");
	if (!did || !ven || !mod)                      /* sym-ok: both tested here */
		return 0;
	char vk[16], pk[16];
	snprintf(vk, sizeof(vk), "%u", ven(did));
	snprintf(pk, sizeof(pk), "%u", mod(did));
	CFStringRef f = CFStringCreateWithCString(0, "/System/Library/Displays/Contents/Resources/Overrides/Icons.plist", kCFStringEncodingUTF8);
	id d = f ? m1(C("NSDictionary"), "dictionaryWithContentsOfFile:", (id)f) : 0;
	if (f) CFRelease(f);
	const char *keys[5] = {"vendors", vk, "products", pk, "display-icon"};
	for (int i = 0; i < 5 && d; i++) {
		if (!responds(d, "objectForKey:"))
			return 0;
		CFStringRef k = CFStringCreateWithCString(0, keys[i], kCFStringEncodingUTF8);
		d = k ? m1(d, "objectForKey:", (id)k) : 0;
		if (k) CFRelease(k);
	}
	if (!d || !responds(d, "UTF8String"))
		return 0;
	return fileImage(((const char *(*)(id, SEL))objc_msgSend)(d, S("UTF8String")));
}
static int gIconSym;                               /* the last dispIcon() was an SF symbol (tinted) */
static id dispIcon(int kind, unsigned did) {       /* +1 */
	gIconSym = 0;
	if (kind == 1) {                               /* pv11 (owner 17 Dec): the laptop's own screen, glossy fade-out */
		id sc = screenCrop(gTileView[gU - gUIs]);
		return sc ? sc : gLapImg ? m0(gLapImg, "copy") : 0;
	}
	id cls = C("NSImage");
	id ov = overrideIcon(did);
	if (ov)
		return ov;
	static const char *const ct[4] = {"com.apple.studio-display", "com.apple.led-cinema-display-27",
		"com.apple.cinema-display", "com.apple.cinema-display-20"};
	for (int i = 0; i < 4; i++) {
		char path[160];
		snprintf(path, sizeof(path), "/System/Library/CoreServices/CoreTypes.bundle/Contents/Resources/%s.icns", ct[i]);
		id im = fileImage(path);
		if (im)
			return im;
	}
	if (responds(cls, "imageWithSystemSymbolName:accessibilityDescription:")) {   /* 11+: Displays settings' own symbols */
		CFStringRef n = CFStringCreateWithCString(0, kind == 3 ? "tv" : "display", kCFStringEncodingUTF8);
		id im = n ? m2(cls, "imageWithSystemSymbolName:accessibilityDescription:", (id)n, (id)0) : 0;
		if (n) CFRelease(n);
		if (im) {
			gIconSym = 1;
			return m0(im, "retain");
		}
	}
	id im = 0;
	{
		CFStringRef c = CFStringCreateWithCString(0, "NSComputer", kCFStringEncodingUTF8);
		im = c ? m1(cls, "imageNamed:", (id)c) : 0;
		if (c) CFRelease(c);
		if (im) m0(im, "retain");
	}
	return im;
}
static unsigned resDisplay(void);
static int gTileMax = 4;                           /* pv11: 1 on 10.15-12 (one Display page per screen, as those had) */
static void tilesSync(int m) {                     /* the tiles follow the screens: centred, as in Displays settings */
	int n = gDispN < gTileMax ? gDispN : gTileMax;
	CGFloat x = gTileX0 + (gTileW - n * 150) / 2;
	for (int i = 0; i < 4; i++) {
		if (!gTileImg[m][i])
			continue;
		int show = i < n, kind = !show ? 0 : gScr[i].builtin ? 1 : gScr[i].tv ? 3 : 2;
		int key = kind + 4 * (int)(gScr[i].did & 0xFFFFFF);   /* pv18: each screen has its own picture */
		mBool(gTileImg[m][i], "setHidden:", !show);
		mBool(gTileName[m][i], "setHidden:", !show);
		mBool(gTileSub[m][i], "setHidden:", !show);
		if (!show)
			continue;
		if (key != gTileKind[m][i]) {
			id im = dispIcon(kind, gScr[i].did);
			if (im && responds(im, "setScalesWhenResized:")) mBool(im, "setScalesWhenResized:", 1);
			m1(gTileImg[m][i], "setImage:", im);
			if (im) m0(im, "release");
			if (responds(gTileImg[m][i], "setContentTintColor:"))
				m1(gTileImg[m][i], "setContentTintColor:", gIconSym ? uiSecondaryColor() : (id)0);
			gTileKind[m][i] = key;
		}
		NSRect f = ui_rect(gTileImg[m][i], "frame");
		f.origin.x = x + i * 150 + (150 - f.size.width) / 2;
		ui_setFrame(gTileImg[m][i], f);
		f = ui_rect(gTileName[m][i], "frame"); f.origin.x = x + i * 150; ui_setFrame(gTileName[m][i], f);
		f = ui_rect(gTileSub[m][i], "frame"); f.origin.x = x + i * 150; ui_setFrame(gTileSub[m][i], f);
		setStr(gTileName[m][i], "setStringValue:", gScr[i].name);
		m1(gTileName[m][i], "setTextColor:", gDispN < 2 || gScr[i].did == resDisplay() ? uiTextColor() : uiSecondaryColor());   /* ext1 */
		setStr(gTileSub[m][i], "setStringValue:", gScr[i].size);
	}
}
/* Resolution: the built-in screen's sizes, "looks like" as in Displays settings (CoreGraphics, dlsym) */
typedef CFArrayRef (*CGModesFn)(unsigned, CFDictionaryRef);
typedef size_t (*CGModeSzFn)(const void *);
typedef int (*CGModeOkFn)(const void *);
typedef int (*CGSetModeFn)(unsigned, const void *, CFDictionaryRef);
typedef unsigned (*CGModeFlFn)(const void *);
static CFArrayRef gModes;
static unsigned gModesDid;                         /* ddc1z: the screen gModes is about */
#define RES_MAX 256                                /* ddc1z: 64 cut long lists */
#define CG_INTERLACED 0x40u                        /* kDisplayModeInterlacedFlag: a TV's 1080i */
#define CG_NATIVE_PX 0x02000000u                   /* kDisplayModeNativeFlag */
static int gModeSel[3] = {-1, -1, -1}, gRefSel[3] = {-1, -1, -1};   /* ddc1t (P4): the item in use */
static int gModeIdx[3][RES_MAX], gModeN[3];        /* ddc1s: one per menu item: a mode, -1 a separator, -2 "Advanced…" */
static int gResAll;                                /* ddc1s: Advanced was chosen: every size is listed */
static void refFill(int m);
static void profFill(int m);
static int gRefN[3];
static unsigned gResTgt;                           /* pv19: the screen the Display card sets, by its id (0 = the built-in one) */
static unsigned resDisplay(void) {
	for (int i = 0; i < gDispN && i < 4; i++)
		if (gResTgt && gScr[i].did == gResTgt)
			return gResTgt;
	for (int i = 0; i < gDispN && i < 4; i++)
		if (gScr[i].builtin)
			return gScr[i].did;
	return gDispN ? gScr[0].did : 0;
}
/* ddc1s (owner 23 Dec
   ): which modes are the main ones. On a Retina screen: sharp
   (HiDPI) modes in the panel's shape, the five nearest to its default (half its pixels). On others: one-to-one modes in
   the panel's shape, the five largest. */
typedef struct { int idx, w, h, pw, hz, main; } ResMode;
/* ext1 (owner 23 Dec: 4K at 60 Hz went out to a TV on the HDMI port and; USB-C to HDMI does 4K60
   "just fine"): the 9550's HDMI port is HDMI 1.4, 300 MHz at most = 4K at 30 Hz. USB-C is a DisplayPort framebuffer in our
   config and has no such limit. gNat*: the screen's own pixels: a sharp size is sent at most at those. */
static int gNatW, gNatH, gHdmi;
#define LINK_PX 268000000.0                        /* pixels a second in the picture; 4096 x 2160 at 30 Hz is 265 million */
static int fbHdmi(io_object_t fb) {                /* HDMI on port 5: the socket itself. USB-C is port 6, adapters included */
	return regNum(fb, "connector-type", 0) == 0x800 && regNum(fb, "port-number", 5) == 5;
}
static int linkHdmi(unsigned did) {
	int (*svc)(unsigned, io_object_t *) = (int (*)(unsigned, io_object_t *))cgSym("CGSServiceForDisplayNumber");
	unsigned (*port)(unsigned) = (unsigned (*)(unsigned))cgSym("CGDisplayIOServicePort");
	io_object_t fb = 0;
	int yes = 0;
	if (svc && svc(did, &fb) == 0 && fb) {         /* sym-ok: tested */
		yes = fbHdmi(fb);                      /* CoreGraphics keeps this port too: never release it (crash of 23 Dec) */
	} else if (port && (fb = port(did)) != 0)      /* sym-ok: tested; CoreGraphics keeps this one */
		yes = fbHdmi(fb);
	return yes;
}
/* ext4 (XPS log of 23 Dec 18:40): macOS stretches a scaled size, Retina or not, to the panel's own pixels, so 1600 x 900
   at 60 Hz went out as 4K at 60 Hz (594 MHz). Only a TV's standard formats have a signal of their own */
static int linkOwn(int w, int h, int pw) {
	return pw == w && ((w == 1920 && h == 1080) || (w == 1280 && h == 720) || (w == 720 && (h == 576 || h == 480)) || (w == 640 && h == 480));
}
static int linkRisky(int w, int h, int pw, double hz) {   /* this rate may stay black on the HDMI port */
	double px = w > 0 ? (double)pw * ((double)h * pw / w) : 0, nat = (double)gNatW * gNatH;
	return gHdmi && (nat > 0 && !linkOwn(w, h, pw) ? nat : px) * hz > LINK_PX;
}
static int rateRank(const ResMode *r, int now) {   /* which rate a size gets: the one in use, else the highest that is safe */
	return linkRisky(r->w, r->h, r->pw, r->hz) ? -r->hz : r->hz == now ? 1000 : r->hz;
}
static int resShape(const ResMode *r, int nw, int nh) {   /* within 1 % of the panel's shape */
	long a = (long)r->w * nh, b = (long)r->h * nw;
	return (a > b ? a - b : b - a) * 100 <= b;
}
static void resMain(ResMode *r, int n, int nw, int nh, int retina) {
	int c[RES_MAX], k = 0;                         /* candidates, by width */
	for (int i = 0; i < n; i++) {
		r[i].main = 0;
		if (retina ? r[i].pw <= r[i].w || r[i].w * 3 < nw || r[i].w * 3 > nw * 2 + 2 : r[i].pw != r[i].w || r[i].w > nw || (r[i].w < 1024 && r[i].h < 1024))
			continue;
		if (!resShape(&r[i], nw, nh))
			continue;
		int j = k++;
		for (; j > 0 && r[c[j - 1]].w > r[i].w; j--)
			c[j] = c[j - 1];
		c[j] = i;
	}
	int from = k > 5 ? k - 5 : 0;
	if (retina && k > 5) {
		int d = 0;
		while (d < k - 1 && r[c[d]].w * 2 < nw) d++;
		from = d - 2 < 0 ? 0 : d - 2 > k - 5 ? k - 5 : d - 2;
	}
	for (int i = from; i < k && i < from + 5; i++)
		r[c[i]].main = 1;
}
static void resItem(int m, const char *t, int idx) {
	if (gModeN[m] >= RES_MAX)
		return;
	if (t) setStr(gResPop[m], "addItemWithTitle:", t);
	else m1(m0(gResPop[m], "menu"), "addItem:", m0(C("NSMenuItem"), "separatorItem"));
	gModeIdx[m][gModeN[m]++] = idx;
}
static void resName(char *t, size_t n, const ResMode *r, int nw, int retina) {
	snprintf(t, n, "%d \xC3\x97 %d%s", r->w, r->h, retina ? (r->pw > r->w ? (r->w * 2 == nw ? " (Default)" : "") :
		r->w >= nw ? " (tiny, not Retina)" : " (low resolution)") : r->pw > r->w ? " (large)" : r->w == nw ? " (Default)" :
		r->w > nw ? "" : " (low resolution)");
}
static void resDrop(void) {                        /* ddc1z: the pop-ups hold places in this list: refill them all after it */
	if (gModes) CFRelease(gModes);
	gModes = 0;
	for (int m = 0; m < 3; m++)
		gModeN[m] = gRefN[m] = 0;
}
static void resFill(int m) {
	CGModesFn all = (CGModesFn)cgSym("CGDisplayCopyAllDisplayModes");
	CGModeSzFn w = (CGModeSzFn)cgSym("CGDisplayModeGetWidth"), h = (CGModeSzFn)cgSym("CGDisplayModeGetHeight");
	CGModeSzFn pw = (CGModeSzFn)cgSym("CGDisplayModeGetPixelWidth");
	CGModeOkFn ok = (CGModeOkFn)cgSym("CGDisplayModeIsUsableForDesktopGUI");
	CGCurModeFn cur = (CGCurModeFn)cgSym("CGDisplayCopyDisplayMode");
	CGModeRelFn rel = (CGModeRelFn)cgSym("CGDisplayModeRelease");
	CGModeHzFn hz = (CGModeHzFn)cgSym("CGDisplayModeGetRefreshRate");
	CGModeFlFn fl = (CGModeFlFn)cgSym("CGDisplayModeGetIOFlags");
	unsigned d = resDisplay();
	gModeN[m] = 0;
	gModeSel[m] = -1;
	if (!gResPop[m])
		return;
	m0(gResPop[m], "removeAllItems");
	if (!all || !w || !h || !pw || !ok || !cur || !rel || !hz || !d) {   /* sym-ok: every pointer tested here */
		setStr(gResPop[m], "addItemWithTitle:", "Default");
		mBool(gResPop[m], "setEnabled:", 0);
		return;
	}
	if (gModes && gModesDid != d)
		resDrop();
	if (!gModes) {
		gModesDid = d;
		/* ext3: the key is CoreGraphics' own constant (its text is not its name), else the Retina sizes are left out */
		const CFStringRef *kp = (const CFStringRef *)cgSym("kCGDisplayShowDuplicateLowResolutionModes");
		const void *ks[1] = {kp ? *kp : 0}, *vs[1] = {kCFBooleanTrue};   /* sym-ok: tested */
		CFDictionaryRef o = ks[0] ? CFDictionaryCreate(0, ks, vs, 1, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks) : 0;
		gModes = all(d, o);
		if (o) CFRelease(o);
	}
	const void *now = cur(d);
	ResMode r[RES_MAX], c = {0};
	if (now) {
		c.w = (int)w(now); c.h = (int)h(now); c.pw = (int)pw(now); c.hz = (int)(hz(now) + 0.5);
		rel(now);
	}
	int n = 0, nw = 0, nh = 0, flag = 0, dense = 0;
	gHdmi = linkHdmi(d);
	gNatW = gNatH = 0;
	CFIndex cnt = gModes ? CFArrayGetCount(gModes) : 0;
	for (CFIndex i = 0; i < cnt; i++) {            /* ext1: the panel first, the rates are judged by it */
		const void *md = CFArrayGetValueAtIndex(gModes, i);
		if (!ok(md))
			continue;
		ResMode x = {(int)i, (int)w(md), (int)h(md), (int)pw(md), 0, 0};
		dense |= x.pw > x.w;
		int nat = fl && x.w && (fl(md) & CG_NATIVE_PX) != 0;   /* sym-ok: fl tested */
		if (x.pw != 4096 && (nat || (!flag && x.pw == x.w)) && (x.pw > nw || (nat && !flag))) {
			nw = x.pw;                             /* the panel's own pixels (ddc1t, P2): the native mode, else the largest */
			nh = (int)((long)x.h * x.pw / x.w);    /* one-to-one mode; 4096 is TVs' second 4K format */
			flag |= nat;
		}
	}
	gNatW = nw;
	gNatH = nh;
	for (CFIndex i = 0; i < cnt; i++) {
		const void *md = CFArrayGetValueAtIndex(gModes, i);
		if (!ok(md) || (fl && (fl(md) & CG_INTERLACED)))   /* sym-ok: fl tested */
			continue;
		ResMode x = {(int)i, (int)w(md), (int)h(md), (int)pw(md), (int)(hz(md) + 0.5), 0};
		int j = 0;                                 /* one item per size and sharpness, at the refresh rate in use if it has it */
		while (j < n && !(r[j].w == x.w && r[j].h == x.h && (r[j].pw > r[j].w) == (x.pw > x.w))) j++;
		if (j == n && n < RES_MAX - 6)             /* room for separators and the Advanced item */
			r[n++] = x;
		else if (j < n && rateRank(&x, c.hz) > rateRank(&r[j], c.hz))
			r[j] = x;
	}
	int bi = 0, sel = -1, more = 0;
	for (int i = 0; i < gDispN && i < 4; i++)
		if (gScr[i].did == d) bi = gScr[i].builtin;
	/* ddc1t: not an ultrawide. ddc1z: an upright 4K counts, and without a single sharp mode nothing is "not Retina" */
	int retina = dense && ((nw >= 3000 && nh >= 1800) || (nw >= 1800 && nh >= 3000) || (bi && (nw >= 2560 || nh >= 2560)));
	resMain(r, n, nw, nh, retina);
	char t[64];
	for (int part = 0; part < 3; part++) {         /* the main sizes, the one in use if it isn't one of them, all others */
		int first = 1;
		if (part == 2 && !gResAll)
			break;
		for (int lim = 0;;) {                      /* by width, smallest first */
			int b = -1;
			for (int i = 0; i < n; i++) {
				int in = r[i].w == c.w && r[i].h == c.h && (r[i].pw > r[i].w) == (c.pw > c.w);
				int p = r[i].main == 1 ? 0 : in ? 1 : 2;
				if (p == part && r[i].main >= 0 && (b < 0 || r[i].w < r[b].w || (r[i].w == r[b].w && r[i].h < r[b].h)))
					b = i;
			}
			if (b < 0 || ++lim > RES_MAX)
				break;
			if (first && part && gModeN[m])
				resItem(m, 0, -1);
			first = 0;
			if (r[b].w == c.w && r[b].h == c.h && (r[b].pw > r[b].w) == (c.pw > c.w))
				sel = gModeN[m];
			resName(t, sizeof(t), &r[b], nw, retina);
			resItem(m, t, r[b].idx);
			r[b].main = -1;                        /* listed */
		}
	}
	for (int i = 0; i < n; i++)
		more |= r[i].main >= 0;
	if (more || gResAll) {
		resItem(m, 0, -1);
		resItem(m, gResAll ? "Main Sizes Only" : "Advanced\xE2\x80\xA6", -2);
	}
	gModeSel[m] = sel;
	if (sel >= 0)
		mLong(gResPop[m], "selectItemAtIndex:", sel);
	mBool(gResPop[m], "setEnabled:", gModeN[m] > 1 && !gPreview);
}
/* keep18 (owner, 25 Dec: a picked size was lost when the pane closed): a new size or refresh rate is stored right when it is
   picked, as Displays settings does it. "Go Back" or 15 seconds without an answer store the old one again; closing the pane keeps the new one. */
#define RES_KEEP 15.0
static id gKeep, gKeepMsg, gKeepWin;               /* Win: the window the question hangs on */
static const void *gKeepOld;
static int gKeepHow, gKeepSeen;                    /* How: 2 stored for good, 1 until logout, 0 until this window closes; Seen: the question was on screen */
static unsigned gKeepDid;
static double gKeepAt;                             /* 0 = no question open */
static void resKeepText(void) {
	char t[120];
	double left = gKeepAt - CFAbsoluteTimeGetCurrent();
	snprintf(t, sizeof(t), "The screen goes back to how it was in %d seconds.", left > 1 ? (int)(left + 0.5) : 1);
	setStr(gKeepMsg, "setStringValue:", t);
}
static void resAll(void) {                         /* every view's Resolution, Refresh rate and Colour profile */
	for (int m = 0; m < 3; m++)
		if (gResPop[m]) { resFill(m); refFill(m); profFill(m); }
}
static int resModeSet(unsigned d, const void *mode) {   /* 0 = done. CGDisplaySetDisplayMode alone lasts only until this program quits */
	int (*begin)(void **) = (int (*)(void **))cgSym("CGBeginDisplayConfiguration");
	int (*conf)(void *, unsigned, const void *, CFDictionaryRef) =
		(int (*)(void *, unsigned, const void *, CFDictionaryRef))cgSym("CGConfigureDisplayWithDisplayMode");
	int (*done)(void *, unsigned) = (int (*)(void *, unsigned))cgSym("CGCompleteDisplayConfiguration");
	CGSetModeFn set = (CGSetModeFn)cgSym("CGDisplaySetDisplayMode");
	int e = -1;
	gKeepHow = 0;
	for (int how = 2; how > 0 && e && begin && conf && done; how--) {   /* 2 = kCGConfigurePermanently, 1 = until logout */
		void *cfg = 0;
		if (begin(&cfg) || !cfg)                   /* sym-ok: every pointer tested */
			break;
		int c = conf(cfg, d, mode, 0);
		e = done(cfg, c ? 0 : how);                /* 0 closes an empty one */
		if (c) e = c;
		if (!e) gKeepHow = how;
	}
	return e && set ? set(d, mode, 0) : e;         /* sym-ok: tested */
}
static void resKeepDone(int keep) {
	if (gKeepAt <= 0)
		return;
	gKeepAt = 0;
	CGModeRelFn rel = (CGModeRelFn)cgSym("CGDisplayModeRelease");
	if (keep)
		note(gKeepHow == 2 ? "The new screen setting is kept." : gKeepHow ? "The new screen setting is kept until you log out." :
			eraName("Not saved: it lasts until this window closes. Use Displays settings to keep it.",
			"Not saved: it lasts until this window closes. Use Displays preferences to keep it."));
	else
		note(resModeSet(gKeepDid, gKeepOld) ? eraName("The old setting could not be set. Pick it in the list, or in Displays settings.",
			"The old setting could not be set. Pick it in the list, or in Displays preferences.") : "The screen is back to how it was.");
	if (rel && gKeepOld) rel(gKeepOld);            /* sym-ok: tested */
	gKeepOld = 0;
	if (gKeepWin) {                                /* ddc1z: also when the pane has left its window */
		m1(gKeepWin, "endSheet:", gKeep);
		m1(gKeep, "orderOut:", (id)0);
		m0(gKeepWin, "release");
		gKeepWin = 0;
	}
	devRefresh(1);
	resAll();
}
static void resKeep(id self, SEL _cmd, id sender) { resKeepDone(1); }
static void resBack(id self, SEL _cmd, id sender) {   /* the button, Escape and Return, or the 15 seconds are over */
	if (!sender && gKeepAt - CFAbsoluteTimeGetCurrent() > 0.5)   /* the timer of an earlier question */
		return;
	resKeepDone(!sender && !gKeepSeen);            /* a question nobody could see takes nothing back */
}
static void resKeepLook(void) {
	if (gKeep && ((signed char (*)(id, SEL))objc_msgSend)(gKeep, S("isVisible")))
		gKeepSeen = 1;
}
static void resKeepTick(void) {                    /* refresh, 2 s */
	if (gKeepAt <= 0)
		return;
	resKeepLook();
	if (CFAbsoluteTimeGetCurrent() >= gKeepAt) resKeepDone(!gKeepSeen);
	else resKeepText();
}
static id advSheet(id v, CGFloat W, CGFloat H, const char *title);
static void advShow(id s);
static void resKeepOpen(void) {
	if (!gKeep) {
		const CGFloat W = 400, H = 140;
		id v = flipView(R(0, 0, W, H));
		gKeepMsg = keep(wrapped(v, R(20, 44, W - 40, 34), ""));
		id b = button(v, R(W - 236, H - 44, 96, 28), "Go Back", "resBack:", 0);
		setStr(b, "setKeyEquivalent:", "\r");
		setStr(b, "setToolTip:", "Puts the screen back as it was. Return or Esc does the same.");
		escTwin(v, b);
		setStr(button(v, R(W - 136, H - 44, 120, 28), "Keep", "resKeep:", 0), "setToolTip:", "Keeps the new size or refresh rate from now on.");
		gKeep = advSheet(v, W, H, "Keep this screen setting?");
	}
	resKeepText();
	id w = gMain ? m0(gMain, "window") : 0;
	if (w && !gKeepWin)
		gKeepWin = m0(w, "retain");
	advShow(gKeep);
	resKeepLook();
}
/* keep12 (owner 24 Dec, Acer pane): macOS can answer with an error although
   the screen did change. 1 = the screen is no longer in the mode it had, so the question must open. */
static int resMoved(unsigned d, const void *old) {
	CGCurModeFn cur = (CGCurModeFn)cgSym("CGDisplayCopyDisplayMode");
	CGModeRelFn rel = (CGModeRelFn)cgSym("CGDisplayModeRelease");
	CGModeSzFn w = (CGModeSzFn)cgSym("CGDisplayModeGetWidth"), h = (CGModeSzFn)cgSym("CGDisplayModeGetHeight");
	CGModeSzFn pw = (CGModeSzFn)cgSym("CGDisplayModeGetPixelWidth");
	CGModeHzFn hz = (CGModeHzFn)cgSym("CGDisplayModeGetRefreshRate");
	const void *now = cur && rel && w && h && pw && hz ? cur(d) : 0;   /* sym-ok: every pointer tested here */
	if (!now)
		return 0;
	int r = w(now) != w(old) || h(now) != h(old) || pw(now) != pw(old) || (int)(hz(now) * 100 + 0.5) != (int)(hz(old) * 100 + 0.5);
	rel(now);
	return r;
}
static int resTry(const void *mode) {              /* 0 = set, and the question is open */
	CGCurModeFn cur = (CGCurModeFn)cgSym("CGDisplayCopyDisplayMode");
	if (!cur || !mode || gKeepAt > 0)      /* sym-ok: tested */
		return -1;
	gKeepDid = resDisplay();
	gKeepOld = cur(gKeepDid);
	if (!gKeepOld)
		return -1;
	if (resModeSet(gKeepDid, mode) && !resMoved(gKeepDid, gKeepOld)) {
		CGModeRelFn rel = (CGModeRelFn)cgSym("CGDisplayModeRelease");
		if (rel) rel(gKeepOld);                    /* sym-ok: tested */
		gKeepOld = 0;
		return -1;
	}
	gKeepSeen = 0;
	gKeepAt = CFAbsoluteTimeGetCurrent() + RES_KEEP;
	((void (*)(id, SEL, SEL, id, double))objc_msgSend)(gSelf, S("performSelector:withObject:afterDelay:"), S("resBack:"), (id)0, RES_KEEP);   /* before the sheet: it counts even if that fails */
	resKeepOpen();
	return 0;
}
static void resPick(id self, SEL _cmd, id sender) {
	int m = (int)(gU - gUIs);
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (!gModes || k < 0 || k >= gModeN[m])
		return;
	int i = gModeIdx[m][k];
	if (i < 0) {                                   /* Advanced… / Main Sizes Only: the same list, longer or shorter */
		if (i == -2) {
			gResAll = !gResAll;
			note(gResAll ? "Open Resolution again: every size is listed now. Low resolution ones look blurry." : "");
		}
		resFill(m);
		return;
	}
	if (k == gModeSel[m])
		return;
	if (resTry(CFArrayGetValueAtIndex(gModes, i)))
		note("That size could not be set.");
	devRefresh(1);
	resAll();
}
/* pv19 (owner 17 Dec): which
   screen the card sets, its refresh rate and its colour profile, as macOS's Displays settings has them. All live. */
static id gTgtPop[3], gRefPop[3], gProfPop[3];
#define REF_MAX 16
static int gRefIdx[3][REF_MAX];
static void refFill(int m) {
	if (!gRefPop[m])
		return;
	m0(gRefPop[m], "removeAllItems");
	gRefN[m] = 0;
	CGModeSzFn w = (CGModeSzFn)cgSym("CGDisplayModeGetWidth"), h = (CGModeSzFn)cgSym("CGDisplayModeGetHeight");
	CGModeSzFn pw = (CGModeSzFn)cgSym("CGDisplayModeGetPixelWidth");
	CGModeHzFn hz = (CGModeHzFn)cgSym("CGDisplayModeGetRefreshRate");
	CGCurModeFn cur = (CGCurModeFn)cgSym("CGDisplayCopyDisplayMode");
	CGModeRelFn rel = (CGModeRelFn)cgSym("CGDisplayModeRelease");
	CGModeOkFn ok = (CGModeOkFn)cgSym("CGDisplayModeIsUsableForDesktopGUI");
	CGModeFlFn fl = (CGModeFlFn)cgSym("CGDisplayModeGetIOFlags");
	unsigned d = resDisplay();
	const void *now = w && h && pw && hz && cur && rel && ok && d && gModes ? cur(d) : 0;   /* sym-ok: every pointer tested here */
	if (!now) {
		setStr(gRefPop[m], "addItemWithTitle:", "Default");
		mBool(gRefPop[m], "setEnabled:", 0);
		return;
	}
	size_t nw = w(now), nh = h(now), npw = pw(now);
	double nhz = hz(now);
	rel(now);
	int sel = 0, inUse = -1;
	double rate[REF_MAX];
	CFIndex cnt = CFArrayGetCount(gModes);
	for (CFIndex i = 0; i < cnt && gRefN[m] < REF_MAX; i++) {   /* ext1: every rate once, highest first; 8 cut a TV's list */
		const void *md = CFArrayGetValueAtIndex(gModes, i);
		if (!ok(md) || w(md) != nw || h(md) != nh || pw(md) != npw || (fl && (fl(md) & CG_INTERLACED)))   /* sym-ok: fl tested */
			continue;
		double r = hz(md);
		if (linkRisky((int)nw, (int)nh, (int)npw, r) && (int)(r * 100 + 0.5) != (int)(nhz * 100 + 0.5))
			continue;                              /* ext4: the HDMI port can't send it; listed only while it is in use */
		int j = 0;
		while (j < gRefN[m] && (int)(rate[j] * 100 + 0.5) > (int)(r * 100 + 0.5)) j++;
		if (j < gRefN[m] && (int)(rate[j] * 100 + 0.5) == (int)(r * 100 + 0.5))
			continue;
		for (int q = gRefN[m]++; q > j; q--) {
			rate[q] = rate[q - 1];
			gRefIdx[m][q] = gRefIdx[m][q - 1];
		}
		rate[j] = r;
		gRefIdx[m][j] = (int)i;
	}
	for (int j = 0; j < gRefN[m]; j++) {
		char t[64];
		double r = rate[j];
		if (r < 1) snprintf(t, sizeof(t), "Default");
		else snprintf(t, sizeof(t), (int)(r * 100 + 0.5) % 100 ? "%.2f Hertz%s" : "%.0f Hertz%s", r,
			linkRisky((int)nw, (int)nh, (int)npw, r) ? " (may stay black)" : "");
		setStr(gRefPop[m], "addItemWithTitle:", t);
		if ((int)(r * 100 + 0.5) == (int)(nhz * 100 + 0.5))
			sel = inUse = j;
	}
	if (!gRefN[m])
		setStr(gRefPop[m], "addItemWithTitle:", "Default");
	mLong(gRefPop[m], "selectItemAtIndex:", sel);
	gRefSel[m] = inUse;
	mBool(gRefPop[m], "setEnabled:", gRefN[m] > 1 && !gPreview);
}
static void refPick(id self, SEL _cmd, id sender) {
	int m = (int)(gU - gUIs);
	long k = mGetLong(sender, "indexOfSelectedItem");
	if (!gModes || k < 0 || k >= gRefN[m] || k == gRefSel[m])
		return;
	if (resTry(CFArrayGetValueAtIndex(gModes, gRefIdx[m][k])))
		note("That refresh rate could not be set.");
	refFill(m);
}
/* colour profiles: ColorSync (dlsym; 10.6+), the list from the ColorSync profile folders (display, RGB only) */
static void *csLib(void) {
	static void *h;
	if (!h) h = dlopen("/System/Library/Frameworks/ColorSync.framework/Versions/A/ColorSync", 1);
	if (!h) h = dlopen("/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ColorSync.framework/Versions/A/ColorSync", 1);
	return h;
}
static id csConst(const char *n) {
	void *h = csLib();
	id *p = h ? (id *)dlsym(h, n) : 0;             /* sym-ok: tested */
	return p ? *p : 0;
}
typedef id (*CSUUIDFn)(unsigned);
typedef id (*CSInfoFn)(id, id);
typedef unsigned char (*CSSetFn)(id, id, id);
static id csUUID(unsigned did) {                   /* +1 */
	void *h = csLib();
	CSUUIDFn f = h ? (CSUUIDFn)dlsym(h, "CGDisplayCreateUUIDFromDisplayID") : 0;   /* sym-ok: tested */
	if (!f) f = (CSUUIDFn)cgSym("CGDisplayCreateUUIDFromDisplayID");
	return f && did ? f(did) : 0;                  /* sym-ok: f tested */
}
static id dictAt(id d, id k) { return d && k && responds(d, "objectForKey:") ? m1(d, "objectForKey:", k) : 0; }
static void csCurrent(unsigned did, char *path, size_t n) {   /* the profile the screen uses now */
	path[0] = 0;
	void *h = csLib();
	CSInfoFn info = h ? (CSInfoFn)dlsym(h, "ColorSyncDeviceCopyDeviceInfo") : 0;   /* sym-ok: tested */
	id cls = csConst("kColorSyncDisplayDeviceClass"), u = csUUID(did);
	id di = info && cls && u ? info(cls, u) : 0;   /* sym-ok: info tested */
	if (u) CFRelease((CFTypeRef)u);
	if (!di)
		return;
	id fac = dictAt(di, csConst("kColorSyncFactoryProfiles")), cus = dictAt(di, csConst("kColorSyncCustomProfiles"));
	id defId = dictAt(fac, csConst("kColorSyncDeviceDefaultProfileID"));
	id url = dictAt(cus, defId);
	if (!url || !responds(url, "path"))
		url = dictAt(dictAt(fac, defId), csConst("kColorSyncDeviceProfileURL"));
	id ps = url && responds(url, "path") ? m0(url, "path") : 0;
	const char *c = ps ? ((const char *(*)(id, SEL))objc_msgSend)(ps, S("UTF8String")) : 0;
	if (c) snprintf(path, n, "%s", c);
	CFRelease((CFTypeRef)di);
}
static const char *xrchr(const char *s, int c) {   /* pv19: no strrchr in the SDK-less libc table */
	const char *r = 0;
	for (; *s; s++) if (*s == c) r = s;
	return r;
}
#define PROF_MAX 40
static struct { char path[200], name[80]; } gProf[PROF_MAX];
static int gProfN;
static int profIsDisplay(const char *path) {      /* ICC header: class 'mntr', colour space 'RGB ' */
	CFStringRef p = CFStringCreateWithCString(0, path, kCFStringEncodingUTF8);
	id d = p ? m1(C("NSData"), "dataWithContentsOfFile:", (id)p) : 0;
	if (p) CFRelease(p);
	unsigned char b[20];
	if (!d || mGetLong(d, "length") < 20)
		return 0;
	((void (*)(id, SEL, void *, unsigned long))objc_msgSend)(d, S("getBytes:length:"), b, 20);
	return !strncmp((const char *)b + 12, "mntr", 4) && !strncmp((const char *)b + 16, "RGB ", 4);
}
static void profAdd(const char *path) {
	if (gProfN >= PROF_MAX || !path[0])
		return;
	for (int i = 0; i < gProfN; i++)
		if (!strcmp(gProf[i].path, path))
			return;
	const char *b = xrchr(path, '/');
	b = b ? b + 1 : path;
	snprintf(gProf[gProfN].path, sizeof(gProf[0].path), "%s", path);
	snprintf(gProf[gProfN].name, sizeof(gProf[0].name), "%s", b);
	char *dot = (char *)xrchr(gProf[gProfN].name, '.');
	if (dot && (!strcmp(dot, ".icc") || !strcmp(dot, ".icm") || !strcmp(dot, ".ICC"))) *dot = 0;
	gProfN++;
}
static void profScan(void) {
	gProfN = 0;
	char home[160] = "";
	const char *hm = getenv("HOME");
	if (hm) snprintf(home, sizeof(home), "%s", hm);
	char dirs[5][220];
	snprintf(dirs[0], sizeof(dirs[0]), "%s/Library/ColorSync/Profiles", home);
	snprintf(dirs[1], sizeof(dirs[1]), "/Library/ColorSync/Profiles/Displays");
	snprintf(dirs[2], sizeof(dirs[2]), "/Library/ColorSync/Profiles");
	snprintf(dirs[3], sizeof(dirs[3]), "/System/Library/ColorSync/Profiles");
	snprintf(dirs[4], sizeof(dirs[4]), "%s/Library/ColorSync/Profiles/Displays", home);
	id fm = m0(C("NSFileManager"), "defaultManager");
	for (int k = 0; k < 5 && fm; k++) {
		CFStringRef ds = CFStringCreateWithCString(0, dirs[k], kCFStringEncodingUTF8);
		id ls = ds && responds(fm, "contentsOfDirectoryAtPath:error:") ? m2(fm, "contentsOfDirectoryAtPath:error:", (id)ds, (id)0) : 0;
		if (ds) CFRelease(ds);
		long n = ls ? mGetLong(ls, "count") : 0;
		for (long i = 0; i < n && gProfN < PROF_MAX; i++) {
			id f = mIdx(ls, "objectAtIndex:", i);
			const char *c = f ? ((const char *(*)(id, SEL))objc_msgSend)(f, S("UTF8String")) : 0;
			const char *dot = c ? xrchr(c, '.') : 0;
			if (!dot || (strcmp(dot, ".icc") && strcmp(dot, ".icm") && strcmp(dot, ".ICC")))
				continue;
			char full[300];
			snprintf(full, sizeof(full), "%s/%s", dirs[k], c);
			if (strlen(full) < sizeof(gProf[0].path) && profIsDisplay(full))
				profAdd(full);
		}
	}
	for (int i = 1; i < gProfN; i++)               /* by name, as the Displays list */
		for (int j = i; j > 0 && strcmp(gProf[j - 1].name, gProf[j].name) > 0; j--) {
			char t[sizeof(gProf[0])];
			memcpy(t, &gProf[j], sizeof(t)); memcpy(&gProf[j], &gProf[j - 1], sizeof(t)); memcpy(&gProf[j - 1], t, sizeof(t));
		}
}
static void profFill(int m) {
	if (!gProfPop[m])
		return;
	m0(gProfPop[m], "removeAllItems");
	char now[200];
	csCurrent(resDisplay(), now, sizeof(now));
	if (!gProfN) profScan();
	if (now[0]) profAdd(now);
	int sel = -1;
	for (int i = 0; i < gProfN; i++) {
		setStr(gProfPop[m], "addItemWithTitle:", gProf[i].name);
		if (!strcmp(gProf[i].path, now)) sel = i;
	}
	if (!gProfN) setStr(gProfPop[m], "addItemWithTitle:", "Default");
	if (sel >= 0) mLong(gProfPop[m], "selectItemAtIndex:", sel);
	mBool(gProfPop[m], "setEnabled:", gProfN > 0 && now[0] && !gPreview);
}
static void profPick(id self, SEL _cmd, id sender) {
	int m = (int)(gU - gUIs);
	long k = mGetLong(sender, "indexOfSelectedItem");
	void *h = csLib();
	CSSetFn set = h ? (CSSetFn)dlsym(h, "ColorSyncDeviceSetCustomProfiles") : 0;   /* sym-ok: tested */
	id cls = csConst("kColorSyncDisplayDeviceClass"), key = csConst("kColorSyncDeviceDefaultProfileID");
	if (!set || !cls || !key || k < 0 || k >= gProfN) {
		note("The colour profile could not be changed here: use Displays settings.");
		profFill(m);
		return;
	}
	CFStringRef ps = CFStringCreateWithCString(0, gProf[k].path, kCFStringEncodingUTF8);
	id url = ps ? m1(C("NSURL"), "fileURLWithPath:", (id)ps) : 0;
	if (ps) CFRelease(ps);
	id d = url ? m2(C("NSDictionary"), "dictionaryWithObject:forKey:", url, key) : 0;
	id u = csUUID(resDisplay());
	int okk = d && u ? set(cls, u, d) != 0 : 0;   /* sym-ok: set tested */
	if (u) CFRelease((CFTypeRef)u);
	note(okk ? "Colour profile changed." : "The colour profile could not be changed.");
	profFill(m);
}
static void tgtFill(int m);
static void tgtSet(long k) {
	if (gPreview)
		return;
	gResTgt = k >= 0 && k < gDispN && k < 4 ? gScr[k].did : 0;
	gResAll = 0;
	resDrop();
	resAll();
	for (int m = 0; m < 3; m++) {
		tgtFill(m);
		tilesSync(m);
	}
}
static void tgtPick(id self, SEL _cmd, id sender) {
	tgtSet(mGetLong(sender, "indexOfSelectedItem"));
}
static void tgtTile(id self, SEL _cmd, id sender) { tgtSet(mGetLong(sender, "tag")); }   /* ext1: click a screen, as in Displays settings */
static void tgtFill(int m) {
	if (!gTgtPop[m])
		return;
	m0(gTgtPop[m], "removeAllItems");
	unsigned d = resDisplay();
	int sel = 0;
	for (int i = 0; i < gDispN && i < 4; i++) {
		setStr(gTgtPop[m], "addItemWithTitle:", gScr[i].name);
		if (gScr[i].did == d) sel = i;
	}
	if (!gDispN) setStr(gTgtPop[m], "addItemWithTitle:", "Built-in Display");
	mLong(gTgtPop[m], "selectItemAtIndex:", sel);
	mBool(gTgtPop[m], "setEnabled:", gDispN > 1 && !gPreview);
}
/* pv18 (owner 17 Dec): a plugged-in
   list is rows in the card, as System Information and Network settings show them: macOS's own status dot, the name,
   the speed or size on the right, a small heading per port group, a grey dot on an empty port. Lines come from the
   list builders: "#Heading\tcount", "-Empty text", "   name\tdetail" (3 spaces per tier). */
#define DR_MAX 14
#define DR_H 20
typedef struct { id dot[DR_MAX], nm[DR_MAX], dt[DR_MAX]; int n; CGFloat x, w; const char *tip, *dtTip; } DevRows;   /* tip1: the card's and the detail's tooltip */
static DevRows gDR[3][3];                          /* [view][USB, Thunderbolt, Displays] */
static void drDot(id iv, int state) {
	static const char *const img[3] = {"NSStatusNone", "NSStatusAvailable", "NSStatusPartiallyAvailable"};
	CFStringRef nm = CFStringCreateWithCString(0, img[state], kCFStringEncodingUTF8);
	id im = nm ? m1(C("NSImage"), "imageNamed:", (id)nm) : 0;
	if (nm) CFRelease(nm);
	if (m0(iv, "image") != im)
		m1(iv, "setImage:", im);
}
static void drSet(DevRows *d, const char *txt) {
	if (!d->n)
		return;
	char ln[256];
	const char *p = txt;
	int i = 0, more = 0;
	CGFloat y0 = ui_rect(d->nm[0], "frame").origin.y - 2;
	CGFloat y = y0;
	while (*p) {
		const char *e = strchr(p, '\n');
		size_t L = e ? (size_t)(e - p) : strlen(p);
		if (L >= sizeof(ln)) L = sizeof(ln) - 1;
		memcpy(ln, p, L); ln[L] = 0;
		p = e ? e + 1 : p + L;
		if (!ln[0])
			continue;
		if (i >= d->n) { more++; continue; }
		int head = ln[0] == '#', empty = ln[0] == '-', ind = 0;
		char *nm = ln + (head || empty);
		while (*nm == ' ') { nm++; ind++; }
		char *dt = strchr(nm, '\t');
		if (dt) *dt++ = 0;
		if (head && i)
			y += 6;                                /* a little air above each port group */
		CGFloat ix = d->x + (ind / 3) * 14 + (head ? 0 : 2);
		NSRect r = ui_rect(d->nm[i], "frame");
		mRect(d->dot[i], "setFrame:", R(ix, y + 3, 14, 14));
		hide(d->dot[i], head);
		if (!head) drDot(d->dot[i], empty ? 0 : 1);
		CGFloat nx = head ? ix : ix + 20;
		CGFloat dw = 0;                            /* cut1: the detail takes only the width it needs, the name gets the rest */
		setStr(d->dt[i], "setStringValue:", dt ? dt : "");
		if (dt && *dt) {
			dw = (CGFloat)(int)ui_cellSize(d->dt[i]).width + 6;
			if (dw < 20 || dw > 116) dw = 116;
		}
		mRect(d->nm[i], "setFrame:", R(nx, y + 2, d->x + d->w - nx - (dw > 0 ? dw + 2 : 0), r.size.height));
		mRect(d->dt[i], "setFrame:", R(d->x + d->w - (dw > 0 ? dw : 116), y + 2, dw > 0 ? dw : 116, r.size.height));
		m1(d->nm[i], "setFont:", mFloat(C("NSFont"), head ? "boldSystemFontOfSize:" : "systemFontOfSize:", head ? 11.0 : 12.0));
		m1(d->nm[i], "setTextColor:", grey(head || empty ? 0.42 : 0.0));
		setStr(d->nm[i], "setStringValue:", nm);
		setStr(d->nm[i], "setToolTip:", (head || empty) && d->tip ? d->tip : nm);   /* tip1: a heading or an empty port says what the card lists */
		if (d->dtTip) {                            /* tip1: a device's detail; a heading's count has none */
			if (head) m1(d->dt[i], "setToolTip:", (id)0);
			else setStr(d->dt[i], "setToolTip:", d->dtTip);
		}
		hide(d->nm[i], 0);
		hide(d->dt[i], !dt || !*dt);
		y += DR_H;
		i++;
	}
	if (more && i) {                               /* the last row says how many did not fit */
		char t[48];
		snprintf(t, sizeof(t), "and %d more", more + 1);
		hide(d->dot[i - 1], 1);
		setStr(d->nm[i - 1], "setStringValue:", t);
		m1(d->nm[i - 1], "setTextColor:", grey(0.42));
		hide(d->dt[i - 1], 1);
	}
	for (; i < d->n; i++) {
		hide(d->dot[i], 1); hide(d->nm[i], 1); hide(d->dt[i], 1);
	}
}
static char gSdMedia[32];
static void devRefresh(int force) {
	double now = CFAbsoluteTimeGetCurrent();
	if (!force && now - gDevAt < 3.0 && now >= gDevAt)
		return;
	gDevAt = now;
	int any = 0;
	for (int m = 0; m < 3; m++)
		any |= gUsbL[m] || gTbL[m] || gDispL[m] || gTileImg[m][0];
	if (!any)
		return;
	usbList();
	dispList();
	int mir = dispMirrored();                      /* ext3: macOS leaves a mirroring screen out of the list: gDispN is 1 then */
	static unsigned sig;                           /* ddc1z: a screen came, went or changed its size: new lists everywhere */
	unsigned s = (unsigned)gDispN + 1;
	for (int i = 0; i < gDispN && i < 4; i++) {
		s = s * 31 + gScr[i].did;
		for (const char *c = gScr[i].size; *c; c++) s = s * 31 + (unsigned char)*c;
	}
	if (s != sig) {
		static unsigned had[4];
		int was = sig != 0;
		sig = s;
		for (int i = 0; i < gDispN && i < 4 && was; i++)   /* ext1: a screen that was just plugged in is the one to set */
			if (!gScr[i].builtin && gScr[i].did && gScr[i].did != had[0] && gScr[i].did != had[1] && gScr[i].did != had[2] && gScr[i].did != had[3])
				gResTgt = gScr[i].did;
		for (int i = 0; i < 4; i++)
			had[i] = i < gDispN ? gScr[i].did : 0;
		if (was) {
			resDrop();
			resAll();
			for (int m = 0; m < 3; m++) tgtFill(m);
		}
	}
	for (int m = 0; m < 3; m++) {
		drSet(&gDR[m][0], gUsbTxt);               /* pv18: rows with status dots, not a text box */
		drSet(&gDR[m][1], gTbTxt);
		drSet(&gDR[m][2], gDispTxt);
		tilesSync(m);                              /* pv9 */
		if (gTgtPop[m] && mGetLong(gTgtPop[m], "numberOfItems") != (gDispN ? gDispN : 1))
			tgtFill(m);                            /* pv19: a screen came or went */
		if (gMirror[m]) {
			uiToggleSet(gMirror[m], mir);
			uiToggleEnable(gMirror[m], gDispN > 1 || mir);
		}
		for (int b = 0; b < 2; b++)
			if (gSdOpen[m][b])
				mBool(gSdOpen[m][b], "setEnabled:", gSdMedia[0] != 0);
	}
}
static void devRefreshT(id self, SEL _cmd, id sender) {
	devRefresh(1);
	note("Read again.");
}
static void runQuiet(const char *cmd) {            /* a short command, its output thrown away */
	FILE *f = popen(cmd, "r");
	if (!f)
		return;
	char b[256];
	while (fgets(b, sizeof(b), f))
		;
	pclose(f);
}
static void usbEject(id self, SEL _cmd, id sender) {
	runQuiet("for d in $(/usr/sbin/diskutil list external physical 2>/dev/null | /usr/bin/awk '/^\\/dev\\/disk/{print $1}'); "
		"do /usr/sbin/diskutil eject \"$d\" >/dev/null 2>&1; done");
	note("Every USB and SD card disk was ejected. They can be unplugged now.");
	devRefresh(1);
}
static void usbReport(id self, SEL _cmd, id sender) {
	runQuiet("/usr/bin/open -b com.apple.SystemProfiler");
}
static void sdOpen(id self, SEL _cmd, id sender) { /* tag 0 show in Finder, 1 eject */
	char c[160];
	if (!gSdMedia[0] || strspn(gSdMedia, "abcdefghijklmnopqrstuvwxyz0123456789") != strlen(gSdMedia))
		return;
	if (mGetLong(sender, "tag"))
		snprintf(c, sizeof(c), "/usr/sbin/diskutil eject /dev/%s >/dev/null 2>&1", gSdMedia);
	else
		snprintf(c, sizeof(c), "p=$(/usr/sbin/diskutil info /dev/%ss1 2>/dev/null | /usr/bin/sed -n 's/^ *Mount Point: *//p'); "
			"[ -z \"$p\" ] && p=$(/usr/sbin/diskutil info /dev/%s 2>/dev/null | /usr/bin/sed -n 's/^ *Mount Point: *//p'); "
			"[ -n \"$p\" ] && /usr/bin/open \"$p\"", gSdMedia, gSdMedia);
	runQuiet(c);
	note(mGetLong(sender, "tag") ? "The card was ejected. It can be taken out now." : "Opened the card in the Finder.");
	devRefresh(1);
}
static void dispSettings(id self, SEL _cmd, id sender) {
	openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.Displays-Settings.extension" :
		"x-apple.systempreferences:com.apple.preference.displays");
}
static void dispMirrorT(id self, SEL _cmd, id sender) {
	CGBeginFn begin = (CGBeginFn)cgSym("CGBeginDisplayConfiguration");
	CGMirFn mir = (CGMirFn)cgSym("CGConfigureDisplayMirrorOfDisplay");
	CGDoneFn done = (CGDoneFn)cgSym("CGCompleteDisplayConfiguration");
	CGListFn list = (CGListFn)cgSym("CGGetOnlineDisplayList");
	CGMainFn mainId = (CGMainFn)cgSym("CGMainDisplayID");
	unsigned ids[8], n = 0;
	void *cfg = 0;
	if (!begin || !mir || !done || !list || !mainId || list(8, ids, &n) || n < 2 || begin(&cfg) || !cfg) {   /* sym-ok: tested */
		note("Mirroring could not be changed here. Displays settings can do it.");
		return;
	}
	int on = uiToggleOn(sender);
	unsigned main = mainId();
	for (unsigned i = 0; i < n; i++)
		if (ids[i] != main)
			mir(cfg, ids[i], on ? main : 0);
	done(cfg, 2);                                  /* keep18: kCGConfigurePermanently, as Displays settings does */
	note(on ? "The screens show the same picture now." : "Each screen has its own desktop now.");
	devRefresh(1);
}

/* ---- the pages ---- */
static CGFloat devListCard(id v, CGFloat x, CGFloat y, const char *title, int icon, id *out, DevRows *d, CGFloat h, const char *tipText) {
	y = section(v, x, y, title, icon);
	int n = (int)(h / DR_H);
	if (n > DR_MAX) n = DR_MAX;
	if (n < 1) n = 1;
	d->n = n, d->x = x, d->w = COL_W;
	for (int i = 0; i < n; i++) {
		id iv = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(x + 2, y + i * DR_H + 3, 14, 14));
		mLong(iv, "setImageScaling:", 0);
		m1(v, "addSubview:", iv);
		d->dot[i] = keep(iv);
		m0(iv, "release");
		d->nm[i] = keep(label(v, R(x + 22, y + i * DR_H + 2, COL_W - 140, 17), i ? "" : DASH, 12.0, 0, grey(0.0), 0));
		d->dt[i] = keep(label(v, R(x + COL_W - 116, y + i * DR_H + 2, 116, 17), "", 11.0, 0, grey(0.42), 1));
		hide(d->dot[i], 1);
		hide(d->dt[i], 1);
		if (i) hide(d->nm[i], 1);
	}
	*out = d->nm[0];
	d->tip = tipText;                              /* tip1: drSet gives it to headings and empty ports at every refresh */
	setStr(d->nm[0], "setToolTip:", tipText);
	return y + n * DR_H + 4;
}
static void tabUSB(id v) {
	int m = (int)(gU - gUIs);
	CGFloat y = devListCard(v, COL_L, 6, "USB Devices", MON_ICON_PLUG, &gUsbL[m], &gDR[m][0], 250,
		"What is inside the laptop, then what is plugged into each USB port, hubs included.");
	gDR[m][0].dtTip = "How fast this device is connected.";
	endCard(v, y);
	CGFloat yr = section(v, COL_R, 6, "Tools", MON_ICON_KEY);
	setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), "Eject USB Disks", "usbEject:", 0), "setToolTip:",
		"Ejects every USB drive and SD card so they can be unplugged safely.");
	yr += 32;
	setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), "System Information\xE2\x80\xA6", "usbReport:", 0), "setToolTip:",
		"Opens System Information, which shows each port\xE2\x80\x99s full details under USB.");
	yr += 32;
	if (DBG) {                                     /* lay2: the list reads itself; reading it by hand is for fault finding */
		setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), "Refresh", "devRefresh:", 0), "setToolTip:", "Reads the list again now.");
		yr += 32;
	}
	wrapL(label(v, R(COL_R - 2, yr + 4, COL_W, 58), "Left and right: USB-A. USB-C: also on Thunderbolt.", 11.0, 0,
		uiSecondaryColor(), 0));
	yr += 64;
	endCard(v, yr);
	devRefresh(1);
}
#include "xps_ddc.inc"                             /* ddc1: Monitors & TVs (DDC/CI) */
/* pv13 (NATIVE-PANES.md E0 10.4, E1/E2 10.5-10.7; owner-approved Snow Leopard mockup): the Display tab of those panes:
   Resolutions list left, the screen picture, Colors and Refresh Rate right, Brightness under, Detect Displays bottom right */
static id gResRad[3][24];
static int gResRadN[3];
static void resRadio(id self, SEL _cmd, id sender) {
	int m = (int)(gU - gUIs);
	long k = mGetLong(sender, "tag");
	for (int i = 0; i < gResRadN[m]; i++)
		uiToggleSet(gResRad[m][i], i == k);
	if (gResPop[m] && k >= 0 && k < gModeN[m]) {
		mLong(gResPop[m], "selectItemAtIndex:", k);   /* sel-ok: the hidden pop-up resFill fills */
		resPick(self, _cmd, gResPop[m]);
	}
}
static id oldCheck(id v, NSRect r, const char *title, const char *action) {
	id b = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", r);
	mLong(b, "setButtonType:", 3);                 /* NSSwitchButton: those panes had check boxes */
	setStr(b, "setTitle:", title);
	m1(b, "setFont:", uiFont(UI_REGULAR));
	m1(b, "setTarget:", gSelf);
	mSel(b, "setAction:", S(action));
	m1(v, "addSubview:", b);
	m0(b, "release");
	return keep(b);
}
/* pv27 (owner 17 Dec): UnlockBrightness in org.xpssmc.monitor, shared with the menu app (xps-1216bi) and read
   by mon_io.c: 0 = DisplayServices, in step with macOS; 1 = the panel's raw range (brighter, macOS's slider may differ) */
static id gUnlock[3];
static void unlockTip(id t) {
	if (!t)
		return;
	mLong(t, "setState:", mon_pref_get_int("UnlockBrightness", 0, 1, 0));
	setStr(t, "setToolTip:", "Lets the slider go past macOS\xE2\x80\x99s brightness limit. macOS\xE2\x80\x99s own slider may then not match.");
}
static void unlockBright(id self, SEL _cmd, id sender) {
	int on = mGetLong(sender, "state") != 0;
	mon_pref_set_int("UnlockBrightness", on);
	for (int i = 0; i < 3; i++)
		if (gUnlock[i] && gUnlock[i] != sender)
			mLong(gUnlock[i], "setState:", on);
	note(on ? "Full brightness unlocked: the slider uses the panel\xE2\x80\x99s whole range." :
		"Brightness follows macOS again: this slider and macOS\xE2\x80\x99s match.");
}
static void tabDisplaysOld(id v) {
	int m = (int)(gU - gUIs);
	for (int i = 0; i < 4; i++)
		gTileImg[m][i] = 0;
	gTileView[m] = v;
	label(v, R(COL_L, 8, COL_W, 17), "Resolutions:", 13.0, 0, uiTextColor(), 0);
	gResPop[m] = popup(v, R(COL_L, 8, 10, 10), 0, 0, "resPick:", 0);   /* hidden: resFill's list, the radios mirror it */
	mBool(gResPop[m], "setHidden:", 1);
	resFill(m);
	id well = mRect(m0(C("NSScrollView"), "alloc"), "initWithFrame:", R(COL_L, 28, COL_W, 196));
	mBool(well, "setHasVerticalScroller:", 1);
	mLong(well, "setBorderType:", 2);              /* NSBezelBorder, the white list well */
	mBool(well, "setAutohidesScrollers:", 1);
	long n = mGetLong(gResPop[m], "numberOfItems");
	n = n > 24 ? 24 : n;
	for (long i = 0; i < n && i < gModeN[m]; i++)  /* ddc1s: this list has the main sizes only */
		if (gModeIdx[m][i] < 0)
			n = i;
	id doc = flipView(R(0, 0, COL_W - 4, n * 22 + 6 > 190 ? n * 22 + 6 : 190));
	long sel = mGetLong(gResPop[m], "indexOfSelectedItem");   /* sel-ok: a pop-up */
	gResRadN[m] = (int)n;
	for (long i = 0; i < n; i++) {
		id it = mIdx(gResPop[m], "itemAtIndex:", i);
		id b = mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(6, 4 + i * 22, COL_W - 20, 20));
		mLong(b, "setButtonType:", 4);             /* NSRadioButton */
		m1(b, "setTitle:", m0(it, "title"));
		m1(b, "setFont:", uiFont(UI_REGULAR));
		m1(b, "setTarget:", gSelf);
		mSel(b, "setAction:", S("resRadio:"));
		mLong(b, "setTag:", i);
		mBool(b, "setEnabled:", gModeN[m] > 0);
		setStr(b, "setToolTip:", "Bigger numbers fit more on the screen; smaller ones make everything larger.");
		uiToggleSet(b, i == sel);
		m1(doc, "addSubview:", b);
		m0(b, "release");
		gResRad[m][i] = keep(b);
	}
	m1(well, "setDocumentView:", doc);
	m0(doc, "release");
	m1(v, "addSubview:", well);
	m0(well, "release");
	CGFloat yl = 234;
	gMirror[m] = oldCheck(v, R(COL_L, yl, COL_W, 20), "Mirror Displays", "dispMirror:");
	setStr(gMirror[m], "setToolTip:", "Shows the same picture on every screen. Lasts until you log out.");
	yl += 24;
	gU->tbAuto = oldCheck(v, R(COL_L, yl, COL_W, 20), "Detect displays when plugged in", "tbAuto:");
	setStr(gU->tbAuto, "setToolTip:", "Screens on the USB-C port come on by themselves, without replugging, also after sleep.");
	mLong(gU->tbAuto, "setState:", mon_pref_get_int("TypeCRedetect", 0, 1, 1));
	yl += 30;
	{
		id keepB = gU->bright;
		CGFloat yb = brightRow(v, COL_L + 2, yl);
		gDispBright[m] = gU->bright;
		gU->bright = keepB;
		setStr(gDispBright[m], "setToolTip:", "How bright the laptop\xE2\x80\x99s own screen is. Outside screens: Monitors & TVs, below.");
		gUnlock[m] = oldCheck(v, R(COL_L, yb + 2, COL_W, 20), "Unlock full brightness", "unlockBright:");   /* pv27 */
		unlockTip(gUnlock[m]);
	}
	CGFloat xr = COL_R + 10, wr = COL_W - 10;
	id pic = mRect(m0(C("NSImageView"), "alloc"), "initWithFrame:", R(xr + (wr - 200) / 2, 10, 200, 118));
	mLong(pic, "setImageScaling:", 3);
	id im = screenCrop(v);
	if (im) { m1(pic, "setImage:", im); m0(im, "release"); }
	m1(v, "addSubview:", pic);
	m0(pic, "release");
	label(v, R(xr, 134, wr, 17), "Built-in Display", 13.0, 1, uiTextColor(), 2);
	static const char *const col[1] = {"Millions"}, *const hz[1] = {"n/a"};
	label(v, R(xr, 168, 100, 17), "Colors:", 13.0, 0, uiTextColor(), 0);
	id fixed = popup(v, R(xr + 104, 164, wr - 104, 24), (const char **)col, 1, 0, -1);
	mBool(fixed, "setEnabled:", 0);
	setStr(fixed, "setToolTip:", "This laptop\xE2\x80\x99s screen always shows millions of colours.");
	label(v, R(xr, 200, 100, 17), "Refresh Rate:", 13.0, 0, uiTextColor(), 0);
	fixed = popup(v, R(xr + 104, 196, wr - 104, 24), (const char **)hz, 1, 0, -1);
	mBool(fixed, "setEnabled:", 0);
	setStr(fixed, "setToolTip:", "The built-in screen\xE2\x80\x99s refresh rate can\xE2\x80\x99t be changed here.");
	gU->tbBtn[4] = keep(button(v, R(COL_R + COL_W - 150, 300, 154, 28), "Detect Displays", "tbPick:", 4));
	setStr(gU->tbBtn[4], "setToolTip:", "Look for screens on the USB-C and HDMI ports again, like replugging the cable.");
	setStr(button(v, R(COL_R + COL_W - 150, 334, 154, 28), "Displays\xE2\x80\xA6", "dispSettings:", 0), "setToolTip:",
		"Opens macOS\xE2\x80\x99s Displays preferences: arrangement and colour.");
	ddcCard(v, 372);                               /* ddc1 */
	devRefresh(1);
}
static void tabDisplays(id v) {                 /* pv9: laid out like macOS's Displays settings */
	int m = (int)(gU - gUIs);
	if (uiEra() <= 1) {                            /* pv13: Tiger to Snow Leopard */
		tabDisplaysOld(v);
		return;
	}
	int e2 = uiEra() == 2;                   /* pv11 (NATIVE-PANES.md): 10.15-12 = one display picture, controls beside it */
	CGFloat wide = e2 ? COL_W : COL_R + COL_W - COL_L;
	gTileView[m] = v;
	gTileMax = e2 ? 1 : 4;
	gCardWide = e2 ? 0 : wide;
	CGFloat y = section(v, COL_L, 6, e2 ? "Display" : "Displays", MON_ICON_DISPLAY);
	gTileX0 = COL_L, gTileW = wide;
	for (int i = 0; i < 4; i++) {                   /* the screens, as macOS shows them: the laptop itself for its own */
		gTileImg[m][i] = keep(mRect(m0(C("NSButton"), "alloc"), "initWithFrame:", R(COL_L + i * 150 + 15, y + 4, 120, 96)));
		mBool(gTileImg[m][i], "setBordered:", 0);
		mLong(gTileImg[m][i], "setButtonType:", 5);   /* NSButtonTypeMomentaryChange: a plain picture that can be clicked */
		mLong(gTileImg[m][i], "setImagePosition:", 1);
		mLong(gTileImg[m][i], "setImageScaling:", 3);
		setStr(gTileImg[m][i], "setTitle:", "");
		m1(gTileImg[m][i], "setTarget:", gSelf);
		mSel(gTileImg[m][i], "setAction:", S("tgtTile:"));
		mLong(gTileImg[m][i], "setTag:", i);
		setStr(gTileImg[m][i], "setToolTip:", "Click a screen to choose which one the settings are for.");
		m1(v, "addSubview:", gTileImg[m][i]);
		m0(gTileImg[m][i], "release");
		gTileName[m][i] = keep(label(v, R(COL_L + i * 150, y + 104, 150, 17), "", 12.0, 1, uiTextColor(), 2));
		setStr(gTileName[m][i], "setToolTip:", "The screen\xE2\x80\x99s name. Stronger text marks the one the settings are for.");
		gTileSub[m][i] = keep(label(v, R(COL_L + i * 150, y + 120, 150, 16), "", 11.0, 0, uiSecondaryColor(), 2));
		setStr(gTileSub[m][i], "setToolTip:", "The size this screen shows things at and, when known, how often it redraws the picture.");
		gTileKind[m][i] = -1;
	}
	y += 142;
	endCard(v, y);
	gCardWide = 0;
	y += 10;
	CGFloat yt = y, xc = COL_L;
	if (e2) {                                      /* pv11: the controls sit to the right of the picture */
		xc = COL_R;
		yt = y;
		y = 6;
	}
	y = section(v, xc, y, "Display Settings", MON_ICON_DISPLAY);
	gTgtPop[m] = popRow(v, xc, y, 110, "Screen", 0, 0, "tgtPick:", 0);   /* pv19: which screen the rows below set */
	tip(gTgtPop[m], "The screen these settings are for. Brightness is the built-in screen\xE2\x80\x99s.");
	y += 28;
	gResPop[m] = popRow(v, xc, y, 110, "Resolution", 0, 0, "resPick:", 0);
	tip(gResPop[m], "Bigger numbers fit more on the screen; smaller ones make everything larger.");
	y += 28;
	gRefPop[m] = popRow(v, xc, y, 110, "Refresh rate", 0, 0, "refPick:", 0);   /* pv19 */
	tip(gRefPop[m], "How many times a second the picture is redrawn. On the HDMI port, 4K works up to 30.");
	y += 28;
	gProfPop[m] = popRow(v, xc, y, 110, "Colour profile", 0, 0, "profPick:", 0);
	tip(gProfPop[m], "How colours are matched to this screen, as in Displays settings.");
	y += 28;
	{                                              /* Brightness: the same slider as Power, kept in step by refresh */
		id keepB = gU->bright;
		y = brightRow(v, xc, y);
		gDispBright[m] = gU->bright;
		gU->bright = keepB;
		setStr(gDispBright[m], "setToolTip:", "How bright the laptop\xE2\x80\x99s own screen is. Outside screens: Monitors & TVs, below.");
	}
	gUnlock[m] = toggle(v, R(xc - 2, y, COL_W + 1, 22), "Unlock full brightness", "unlockBright:", 0);   /* pv27 */
	unlockTip(gUnlock[m]);
	y += 28;
	if (DBG) {
		y = devListCard(v, xc, y + 6, "Screens", MON_ICON_DISPLAY, &gDispL[m], &gDR[m][2], 80, "Every screen macOS is drawing to "
			"now, with the size it shows things at.");
	}
	endCard(v, y);
	/* moved here from Thunderbolt (owner 17 Dec): Detect Displays and the automatic look after a plug-in or wake */
	CGFloat xm = e2 ? COL_L : COL_R;              /* pv11: under the picture on 10.15-12 */
	CGFloat yr = section(v, xm, yt, "More Displays", MON_ICON_DISPLAY);
	gMirror[m] = toggle(v, R(xm - 2, yr, COL_W + 1, 22), "Mirror the screens", "dispMirror:", 0);
	uiToggleTip(gMirror[m], "Shows the same picture on every screen. Lasts until you log out.");
	yr += TG_STEP;
	gU->tbAuto = toggle(v, R(xm - 2, yr, COL_W + 1, 22), "Detect screens when plugged in", "tbAuto:", 0);
	uiToggleTip(gU->tbAuto, "Screens on the USB-C port come on by themselves, without replugging, also after sleep.");
	mLong(gU->tbAuto, "setState:", mon_pref_get_int("TypeCRedetect", 0, 1, 1));
	yr += TG_STEP;
	gU->tbBtn[4] = keep(button(v, R(xm - 4, yr + 2, COL_W + 8, 26), "Detect Displays", "tbPick:", 4));
	setStr(gU->tbBtn[4], "setToolTip:", "Look for screens on the USB-C and HDMI ports again, like replugging the cable.");
	yr += 32;
	setStr(button(v, R(xm - 4, yr + 2, COL_W + 8, 26), eraName("Displays Settings\xE2\x80\xA6", "Displays Preferences\xE2\x80\xA6"), "dispSettings:", 0), "setToolTip:",
		eraName("Opens macOS\xE2\x80\x99s own Displays settings, for arranging and rotating screens.",
			"Opens macOS\xE2\x80\x99s own Displays preferences, for arranging and rotating screens."));
	yr += 32;
	label(v, R(xm - 2, yr + 2, COL_W, 17), e2 ? "Plug in a screen, then choose it under Screen." :   /* 10.15-12 show one picture only */
		"Plug in a screen, then click its picture to set it up.", 11.0, 0, uiSecondaryColor(), 0);
	yr += 20;
	endCard(v, yr);
	ddcCard(v, (y > yr ? y : yr) + 15);            /* ddc1: Monitors & TVs, across both columns */
	devRefresh(1);
	resFill(m);
	tgtFill(m);                                    /* pv19 */
	refFill(m);
	profFill(m);
}
