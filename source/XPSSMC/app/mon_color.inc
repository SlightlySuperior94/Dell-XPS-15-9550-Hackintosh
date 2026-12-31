/* color1 (owner 17 Dec 2026
   ): Install XPS EFI's extras put five profiles in /Library/ColorSync/Profiles
   (XPS9550-4K-*.icc: "Colour LCD" = a DisplayCAL measurement of a 9550 4K panel, plus MacBook-like 6500K, Warm 5800K,
   D50 Print 5000K and Night 4500K made from it). Once per user, on the 4K panel only (Sharp SHP143E: vendor 0x4D10,
   model 0x143E), the menu app makes "Colour LCD" the built-in display's profile, the way Apple sets a Mac's factory
   one (ColorSyncDeviceSetCustomProfiles, user scope). After that the user's own pick in Displays always stays: pref
   ColorSetDone = 1; ColorAuto = 0 turns the first-run pick off. Everything is looked up with dlsym (none: no change).
   color1b (builder review C1-2): a profile the user already picked for the panel (ColorSyncDeviceCopyDeviceInfo has
   CustomProfiles) is left alone and the first run counts as done. */
extern int access(const char *path, int mode);
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *handle, const char *symbol);
extern CFDictionaryRef CFDictionaryCreate(CFAllocatorRef a, const void **k, const void **v, CFIndex n, const void *kcb, const void *vcb);
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];   /* only their addresses are used */
extern CFURLRef CFURLCreateWithFileSystemPath(CFAllocatorRef a, CFStringRef path, CFIndex style, Boolean isDir);
extern const CFStringRef kCFPreferencesCurrentUser;
extern CFIndex CFDictionaryGetCount(CFDictionaryRef d);   /* color1b */
#define COLOR_LCD "/Library/ColorSync/Profiles/XPS9550-4K-Colour-LCD.icc"
static void colorAutoOnce(void) {
	if (mon_pref_get_int("ColorSetDone", 0, 1, 0) || !mon_pref_get_int("ColorAuto", 0, 1, 1) || access(COLOR_LCD, 4) != 0)
		return;
	void *cs = dlopen("/System/Library/Frameworks/ColorSync.framework/Versions/A/ColorSync", 1);   /* 10.13+; older: ApplicationServices */
	if (!cs) cs = dlopen("/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices", 1);
	if (!cs) return;
	int (*cgList)(uint32_t, uint32_t *, uint32_t *) = (int (*)(uint32_t, uint32_t *, uint32_t *))dlsym((void *)-2, "CGGetOnlineDisplayList");   /* sym-ok: all tested together below */
	unsigned int (*cgBi)(uint32_t) = (unsigned int (*)(uint32_t))dlsym((void *)-2, "CGDisplayIsBuiltin");   /* sym-ok: all tested together below */
	uint32_t (*cgVen)(uint32_t) = (uint32_t (*)(uint32_t))dlsym((void *)-2, "CGDisplayVendorNumber");   /* sym-ok: all tested together below */
	uint32_t (*cgMod)(uint32_t) = (uint32_t (*)(uint32_t))dlsym((void *)-2, "CGDisplayModelNumber");   /* sym-ok: all tested together below */
	CFTypeRef (*mkUuid)(uint32_t) = (CFTypeRef (*)(uint32_t))dlsym(cs, "CGDisplayCreateUUIDFromDisplayID");   /* sym-ok: all tested together below */
	if (!mkUuid) mkUuid = (CFTypeRef (*)(uint32_t))dlsym((void *)-2, "CGDisplayCreateUUIDFromDisplayID");   /* sym-ok: color3, tested below */
	unsigned char (*setP)(CFStringRef, CFTypeRef, CFDictionaryRef) =
		(unsigned char (*)(CFStringRef, CFTypeRef, CFDictionaryRef))dlsym(cs, "ColorSyncDeviceSetCustomProfiles");   /* sym-ok: all tested together below */
	CFStringRef *kCls = (CFStringRef *)dlsym(cs, "kColorSyncDisplayDeviceClass");   /* sym-ok: all tested together below */
	CFStringRef *kDef = (CFStringRef *)dlsym(cs, "kColorSyncDeviceDefaultProfileID");   /* sym-ok: all tested together below */
	CFStringRef *kScope = (CFStringRef *)dlsym(cs, "kColorSyncProfileUserScope");
	CFDictionaryRef (*getInfo)(CFStringRef, CFTypeRef) = (CFDictionaryRef (*)(CFStringRef, CFTypeRef))dlsym(cs, "ColorSyncDeviceCopyDeviceInfo");   /* sym-ok: tested below */
	CFStringRef *kCustom = (CFStringRef *)dlsym(cs, "kColorSyncCustomProfiles");   /* sym-ok: tested below */   /* sym-ok: all tested together below */
	if (!cgList || !cgBi || !cgVen || !cgMod || !mkUuid || !setP || !kCls || !kDef || !kScope || !getInfo || !kCustom)   /* sym-ok */
		return;
	uint32_t ids[16], n = 0, d = 0;
	if (cgList(16, ids, &n) != 0)
		return;
	for (uint32_t i = 0; i < n && !d; i++)
		if (cgBi(ids[i]))
			d = ids[i];
	if (!d)
		return;                                    /* lid shut: try again next launch */
	if (cgVen(d) != 0x4D10 || cgMod(d) != 0x143E) {   /* the FHD panel (or another laptop): these profiles don't fit */
		mon_pref_set_int("ColorSetDone", 1);
		return;
	}
	CFTypeRef u = mkUuid(d);
	if (u) {   /* color1b: the user's own pick for this panel wins, also on the first run */
		CFDictionaryRef di = getInfo(*kCls, u);
		CFTypeRef cp = di ? CFDictionaryGetValue(di, *kCustom) : 0;
		int picked = cp && CFGetTypeID(cp) == CFDictionaryGetTypeID() && CFDictionaryGetCount((CFDictionaryRef)cp) > 0;
		if (di) CFRelease(di);
		if (picked) {
			mon_pref_set_int("ColorSetDone", 1);
			CFRelease(u);
			return;
		}
	}
	CFStringRef ps = CFStringCreateWithCString(0, COLOR_LCD, 0x08000100);   /* UTF-8 */
	CFURLRef url = ps ? CFURLCreateWithFileSystemPath(0, ps, 0, 0) : 0;   /* 0 = kCFURLPOSIXPathStyle */
	if (ps) CFRelease(ps);
	if (u && url) {
		const void *k[2] = {*kDef, *kScope}, *v[2] = {url, kCFPreferencesCurrentUser};
		CFDictionaryRef info = CFDictionaryCreate(0, k, v, 2, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks);
		if (info && setP(*kCls, u, info))
			mon_pref_set_int("ColorSetDone", 1);
		if (info) CFRelease(info);
	}
	if (url) CFRelease(url);
	if (u) CFRelease(u);
}
