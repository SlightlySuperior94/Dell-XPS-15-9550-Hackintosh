/* xps_more.inc (pv10, 17 Dec 2026; owner
   ): Devices > Camera,
   System > Storage, a Network tab (Wi-Fi, Ethernet, Bluetooth), and PaneOpen=<tab> so the menu bar app can open the
   pane on any page. Included by XPSSMCPane.c after xps_input.inc. */

/* ---- one command's output, a "Key: value" line from it ---- */
static void cmdOut(const char *cmd, char *out, size_t n) {
	FILE *f = popen(cmd, "r");
	size_t o = 0;
	out[0] = 0;
	if (!f)
		return;
	char b[256];
	while (fgets(b, sizeof(b), f))
		if (o + strlen(b) + 1 < n) {
			snprintf(out + o, n - o, "%s", b);
			o += strlen(b);
		}
	pclose(f);
}
static int kvLine(const char *text, const char *key, char *out, size_t n) {   /* "   Key:   value" -> value */
	out[0] = 0;
	for (const char *p = text; p && *p;) {
		const char *e = strchr(p, '\n');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		const char *q = p;
		while (q < p + l && (*q == ' ' || *q == '\t')) q++;
		size_t kl = strlen(key);
		if ((size_t)(p + l - q) > kl && !strncmp(q, key, kl) && q[kl] == ':') {
			q += kl + 1;
			while (q < p + l && (*q == ' ' || *q == '\t')) q++;
			size_t vl = (size_t)(p + l - q);
			if (vl >= n) vl = n - 1;
			memcpy(out, q, vl);
			out[vl] = 0;
			return 1;
		}
		p = e ? e + 1 : 0;
	}
	return 0;
}

/* ---- System > Storage: the startup disk (diskutil), its health and NVMeFix ---- */
static id gStV[3][8];
static const char *const kStRow[8] = {"Startup disk", "Drive", "Capacity", "Free", "Format", "Connection", "Health", "Driver"};
static const char *const kStTip[8] = {"The name of the disk macOS starts from.", "The make and model of the drive the startup disk is on.",
	"How much the whole drive holds.", "Space still free on the startup disk.", "How macOS has formatted the startup disk, for example APFS.",
	"How the drive is connected, and whether it is a solid-state drive.",
	"The drive\xE2\x80\x99s own health report. If it shows a fault, back up your files soon.",
	"Which driver runs the drive, and whether its power saving is on."};
static char gStVol[4096], gStPhy[4096], gStSsd[256];
static void storageFetch(void) {                   /* pv19: on the open-time thread (bgWork) */
	char t[128], store[32] = "";
	char *vol = gStVol, *phy = gStPhy;
	cmdOut("/usr/sbin/diskutil info / 2>/dev/null", vol, sizeof(gStVol));
	if (kvLine(vol, "APFS Physical Store", t, sizeof(t)) || kvLine(vol, "Part of Whole", t, sizeof(t))) {
		size_t i = 0;                              /* disk0s2 -> disk0 */
		for (; t[i] && i < sizeof(store) - 1; i++) {
			if (i > 4 && t[i] == 's') break;
			store[i] = t[i];
		}
		store[i] = 0;
	}
	phy[0] = 0;
	if (store[0] && strspn(store, "disk0123456789") == strlen(store)) {
		char c[96];
		snprintf(c, sizeof(c), "/usr/sbin/diskutil info %s 2>/dev/null", store);
		cmdOut(c, phy, sizeof(gStPhy));
	}
	gStSsd[0] = 0;                                 /* ssd1: the SSD's own health log, read only */
	if (kvLine(phy, "Protocol", t, sizeof(t)) && strstr(t, "PCI")) {   /* store is diskN here, checked above */
		char c[320];
		snprintf(c, sizeof(c), "for d in /Library \"$HOME/Library\"; do t=\"$d/PreferencePanes/XPSSMC.prefPane/Contents/Helpers/xps-ssd\"; "
			"[ -x \"$t\" ] && { \"$t\" --short %s 2>/dev/null; break; }; done", store);
		cmdOut(c, gStSsd, sizeof(gStSsd));
	}
	char *nl = strchr(gStSsd, '\n');
	if (nl) *nl = 0;
}
static void storageApply(void) {                   /* main thread, after storageFetch */
	char *vol = gStVol, *phy = gStPhy, t[128];
	char v[8][96];
	for (int i = 0; i < 8; i++) snprintf(v[i], sizeof(v[i]), DASH);
	kvLine(vol, "Volume Name", v[0], sizeof(v[0]));
	kvLine(phy, "Device / Media Name", v[1], sizeof(v[1]));
	if (kvLine(phy, "Disk Size", t, sizeof(t))) { char *b = strchr(t, '('); if (b) { while (b > t && b[-1] == ' ') b--; *b = 0; } snprintf(v[2], sizeof(v[2]), "%s", t); }
	if (kvLine(vol, "Container Free Space", t, sizeof(t)) || kvLine(vol, "Volume Free Space", t, sizeof(t))) { char *b = strchr(t, '('); if (b) { while (b > t && b[-1] == ' ') b--; *b = 0; } snprintf(v[3], sizeof(v[3]), "%s", t); }
	kvLine(vol, "File System Personality", v[4], sizeof(v[4]));
	if (kvLine(phy, "Protocol", t, sizeof(t))) {
		char ss[32] = "";
		kvLine(phy, "Solid State", ss, sizeof(ss));
		snprintf(v[5], sizeof(v[5]), "%s%s", t, !strcmp(ss, "Yes") ? ", solid state" : "");
	}
	if (kvLine(phy, "SMART Status", t, sizeof(t)))
		snprintf(v[6], sizeof(v[6]), "%s", !strcmp(t, "Verified") ? "Good (SMART verified)" : !strcmp(t, "Not Supported") ? "Not reported by this drive" : t);
	if (gStSsd[0] && (!strcmp(t, "Verified") || !strcmp(t, "Not Supported")))   /* ssd1: a failing drive keeps macOS's word */
		snprintf(v[6], sizeof(v[6]), "%s", gStSsd);
	io_object_t nf = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("NVMeFix"));
	io_object_t nv = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("IONVMeController"));
	CFTypeRef ap = 0;                              /* ssd1: NVMeFix sets apst on the controller once the drive has it on */
	CFStringRef apk = CFStringCreateWithCString(0, "apst", kCFStringEncodingUTF8);
	if (nv && apk) ap = IORegistryEntryCreateCFProperty(nv, apk, 0, 0);
	int apOn = ap && CFGetTypeID(ap) == CFBooleanGetTypeID() && CFBooleanGetValue((CFBooleanRef)ap);
	if (ap) CFRelease(ap);
	if (apk) CFRelease(apk);
	snprintf(v[7], sizeof(v[7]), "%s", nv ? (nf ? (apOn ? "NVMeFix, power saving on" : "NVMeFix, power saving off") : "macOS NVMe") : "macOS (SATA)");
	if (nf) IOObjectRelease(nf);
	if (nv) IOObjectRelease(nv);
	for (int m = 0; m < 3; m++)
		for (int i = 0; i < 8; i++)                /* lay2: "SMART verified" is Debug's (m == 2) */
			setStr(gStV[m][i], "setStringValue:", m != 2 && i == 6 && !strcmp(v[6], "Good (SMART verified)") ? "Good" : v[i]);
	for (int m = 0; m < 3; m++)                    /* cut1: a long drive name is cut in its row, so the whole name is its tip */
		if (strlen(v[1]) > 22)
			setStr(gStV[m][1], "setToolTip:", v[1]);
}
static void storageRead(void) { bgKick(2); }
static void storageRefresh(id self, SEL _cmd, id sender) { storageRead(); note("Reading again\xE2\x80\xA6"); }
static void diskUtility(id self, SEL _cmd, id sender) { runQuiet("/usr/bin/open -b com.apple.DiskUtility"); }
static void storageSettings(id self, SEL _cmd, id sender) {
	openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.settings.Storage" : "x-apple.systempreferences:com.apple.preference.storage");
}
static void tabStorage(id v) {
	int m = (int)(gU - gUIs);
	CGFloat y = section(v, COL_L, 6, "Startup Disk", MON_ICON_SYSTEM);
	for (int i = 0; i < 8; i++)                    /* lay2, lay3: the Driver (NVMeFix) and Connection rows are Debug's */
		if (DBG || (i != 5 && i != 7)) {
			y = rowAt(v, COL_L, y, kStRow[i], &gStV[m][i], 100);
			setStr(gStV[m][i], "setToolTip:", kStTip[i]);
		}
	if (DBG)                                       /* ssd2: a driver choice is for fault finding (owner 23 Dec) */
		y = xsetRow(v, COL_L, y + 2, 6);
	endCard(v, y);
	CGFloat yr = section(v, COL_R, 6, "Tools", MON_ICON_KEY);
	static const char *const bt[3] = {"Disk Utility\xE2\x80\xA6", "Storage Settings\xE2\x80\xA6", "Read Again"};
	static const char *const ba[3] = {"diskUtility:", "storageSettings:", "storageRefresh:"};
	static const char *const tp[3] = {"Opens Apple\xE2\x80\x99s disk tool; its First Aid checks and repairs the disk.",
		"Shows what fills the disk and what can be removed to free space.", "Refreshes the details on this page, for example after freeing space."};
	for (int i = 0; i < (DBG ? 3 : 2); i++) {      /* lay2: Read Again is Debug's (the page reads the disk when it opens) */
		setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), bt[i], ba[i], 0), "setToolTip:", tp[i]);
		yr += 30;
	}
	if (DBG) {
		wrapL(label(v, R(COL_R - 2, yr + 4, COL_W, 17), "Health is the drive\xE2\x80\x99s own report on itself.", 11.0, 0, uiSecondaryColor(), 0));
		yr += 21;
	} else
		yr += 4;
	endCard(v, yr);
	storageRead();
}

/* ---- Devices > Camera ---- */
static id gCamV[3][3];
static id gCamBox[3], gCamBtn[3], gCamMsg[3];
static int gCamM = -1;
static void cameraRead(void) {
	char name[96] = "", conn[32] = DASH;
	io_iterator_t it = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOUSBHostDevice"), &it) == KERN_SUCCESS) {
		io_object_t o;
		while ((o = IOIteratorNext(it))) {
			char pn[96] = "";
			if (!name[0] && regStr(o, "USB Product Name", pn, sizeof(pn)) && (strstr(pn, "Camera") || strstr(pn, "camera") ||
				strstr(pn, "Webcam") || strstr(pn, "webcam") || strstr(pn, "FaceTime"))) {
				snprintf(name, sizeof(name), "%s", pn);
				snprintf(conn, sizeof(conn), "USB, %s", usbSpeed(regNum(o, "Device Speed", -1))[0] ? usbSpeed(regNum(o, "Device Speed", -1)) : "built in");
			}
			IOObjectRelease(o);
		}
		IOObjectRelease(it);
	}
	for (int m = 0; m < 3; m++) {
		setStr(gCamV[m][0], "setStringValue:", name[0] ? name : "None found");
		setStr(gCamV[m][1], "setStringValue:", conn);
		setStr(gCamV[m][2], "setStringValue:", name[0] ? "macOS\xE2\x80\x99s own (USB video class)" : DASH);
		if (gCamBtn[m] && gCamM != m)
			mBool(gCamBtn[m], "setEnabled:", name[0] != 0);   /* pv18: no camera, nothing to preview */
	}
}
static void photoBooth(id self, SEL _cmd, id sender) { runQuiet("/usr/bin/open -b com.apple.PhotoBooth"); }
static void camPrivacy(id self, SEL _cmd, id sender) {
	openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension?Privacy_Camera"
		: "x-apple.systempreferences:com.apple.preference.security?Privacy_Camera");
}
/* pv18 (owner 17 Dec): a small live preview through the shared
   cam_preview.h (webcam thread, 5d79a84f: AVFoundation on 10.7+, QTKit before). It starts only when the person presses
   Start Preview, so the camera light never comes on by itself, and stops when the page, tab or pane is left or the
   window hides (refresh checks every 2 s). On 10.14+ it never asks for access from System Settings: without it, the
   pane says to open Photo Booth once. */
#define CAMP_HAVE_DECLS
#include "cam_preview.h"
extern CFDataRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern int rmdir(const char *);
#include "cam_feed.h"
static CamPreview gCamP;
/* cam1 (owner 17 Dec):
   the pane runs inside System Settings / System Preferences, so macOS would ask for the camera on behalf of that host,
   which has no NSCameraUsageDescription (TCC kills it): the pane never asks. Where the host is not already allowed
   (10.14 on, in practice always), Contents/Helpers/Camera Preview.app (org.xpssmc.camera, its own usage text) asks for
   itself. Opened through Launch Services, so macOS treats it as its own app.
   ddc1z (owner 23 Dec): that
   app has no window any more; it sends its pictures here (cam_feed.h, shared with the Acer pane) and ends with the
   preview: page or pane left, window hidden or covered, screen asleep, other user, two minutes. Its own window is only
   the way out if the pictures can't be sent. Before 10.14 the pane takes the picture itself. */
static int gCamOff[3];                             /* macOS said no: the button opens the Privacy settings */
static double gCamT;
static int gCamSeen;                              /* cam2: pictures have come since Start Preview */
static int camHelperPath(char *p, size_t n) {
	CFStringRef bid = CFStringCreateWithCString(0, "org.xpssmc.prefpane", kCFStringEncodingUTF8);
	id b = bid ? m1(C("NSBundle"), "bundleWithIdentifier:", (id)bid) : 0;
	if (bid) CFRelease(bid);
	id bp = b ? m0(b, "bundlePath") : 0;
	char d[1024];
	if (!bp || !((BOOL (*)(id, SEL, char *, unsigned long))objc_msgSend)(bp, S("getFileSystemRepresentation:maxLength:"),
		d, sizeof(d)))
		return 0;
	snprintf(p, n, "%s/Contents/Helpers/Camera Preview.app", d);
	return access(p, 0) == 0;
}
static void camSay(int m, const char *t) {
	setStr(gCamMsg[m], "setStringValue:", t);
	hide(gCamMsg[m], !t[0]);
}
static void camPrevEnd(const char *t) {            /* t: why, shown on the black screen; "" for nothing */
	int m = gCamM;
	if (m < 0)
		return;
	gCamM = -1;
	if (gCamP.kind)
		camPreviewStop(&gCamP);
	camFeedStop();
	setStr(gCamBtn[m], "setTitle:", gCamOff[m] ? "Privacy Settings\xE2\x80\xA6" : "Start Preview");
	camSay(m, t);
}
static void camPrevStop(void) { camPrevEnd(""); }
static int camPrevOn(void) { return gCamM >= 0; }
static void camPrevWatch(void) {                   /* refresh, a new tab or page: stop once the preview can't be seen */
	if (gCamM < 0)
		return;
	id b = gCamBox[gCamM];
	if (!b || !m0(b, "window") || ((signed char (*)(id, SEL))objc_msgSend)(b, S("isHiddenOrHasHiddenAncestor")))
		camPrevStop();
	else if (gCamP.kind && CFAbsoluteTimeGetCurrent() - gCamT > CAMF_SECONDS)
		camPrevEnd("Paused after two minutes.");
}
#define CAM_CANT "The preview couldn\xE2\x80\x99t start. Photo Booth shows the camera too."
static void camFeedSays(int st) {                  /* main thread, from cam_feed.h; end states: the feed has stopped */
	int m = gCamM;
	if (m < 0)
		return;
	if (st == CAMF_LIVE) {
		gCamSeen = 1;
		camSay(m, "");
	}
	else if (st == CAMF_ASKING)
		camSay(m, "macOS is asking if Camera Preview may use the camera.");
	else {
		gCamOff[m] = st == CAMF_OFF;
		camPrevEnd(st == CAMF_OFF ? "Camera Preview isn\xE2\x80\x99t allowed to use the camera. Turn it on in the Privacy settings." :
			st == CAMF_LIMITED ? "The camera isn\xE2\x80\x99t allowed on this account." :
			st == CAMF_NONE ? "No camera found." : st == CAMF_PAUSED ? "Paused after two minutes." :
			gCamSeen ? "The preview stopped." : CAM_CANT);
	}
}
static void camPrevToggle(id self, SEL _cmd, id sender) {
	int m = (int)mGetLong(sender, "tag");
	if (m < 0 || m > 2 || !gCamBox[m] || gPreview)
		return;
	if (gCamM >= 0) {
		camPrevStop();
		return;
	}
	if (gCamOff[m]) {
		gCamOff[m] = 0;
		setStr(gCamBtn[m], "setTitle:", "Start Preview");
		camSay(m, "");
		camPrivacy(self, _cmd, sender);
		return;
	}
	NSRect f = ui_rect(gCamBox[m], "frame");
	gCamM = m;
	gCamT = CFAbsoluteTimeGetCurrent();
	gCamSeen = 0;
	setStr(gCamBtn[m], "setTitle:", "Stop Preview");
	if (liveDarwinX() < 18) {
		int r = camPreviewStart(&gCamP, gCamBox[m], f.size.width, f.size.height, 1);
		if (r == CAMP_OK) camSay(m, "");
		else camPrevEnd(r == CAMP_NO_CAMERA ? "No camera found." : CAM_CANT);
		return;
	}
	char p[1100];
	int have = camHelperPath(p, sizeof(p));
	if (have && camFeedStart(p, gCamBox[m], f.size.width, f.size.height, camFeedSays))
		camSay(m, "Starting\xE2\x80\xA6");
	else
		camPrevEnd(have && openWith(p, 0) ? "The preview opened in its own window, Camera Preview." : CAM_CANT);
}
static void tabCamera(id v) {
	int m = (int)(gU - gUIs);
	static const char *const rn[3] = {"Camera", "Connection", "Driver"};
	static const char *const rt[3] = {"The camera this laptop found. None found: macOS can\xE2\x80\x99t see one.",
		"How the camera is connected to the laptop.", "Runs on macOS\xE2\x80\x99s own built-in camera support."};
	CGFloat y = section(v, COL_L, 6, "Camera", MON_ICON_DISPLAY);
	for (int i = 0; i < (DBG ? 3 : 1); i++) {      /* lay2, lay3: the Driver and Connection rows are Debug's */
		y = rowAt(v, COL_L, y, rn[i], &gCamV[m][i], 100);
		setStr(gCamV[m][i], "setToolTip:", rt[i]);
	}
	endCard(v, y);
	y = section(v, COL_L, y + 10, "Preview", MON_ICON_DISPLAY);
	CGFloat ph = (CGFloat)(int)(COL_W * 9 / 16);
	id bk = mRect(m0(C("NSBox"), "alloc"), "initWithFrame:", R(COL_L, y + 2, COL_W, ph));
	mLong(bk, "setBoxType:", 4);                   /* NSBoxCustom: a black screen until the picture comes */
	mLong(bk, "setTitlePosition:", 0);
	mLong(bk, "setBorderType:", 0);
	if (responds(bk, "setFillColor:")) m1(bk, "setFillColor:", m0(C("NSColor"), "blackColor"));
	if (responds(bk, "setCornerRadius:")) mFloat(bk, "setCornerRadius:", 4.0);
	m1(v, "addSubview:", bk);
	m0(bk, "release");
	gCamBox[m] = keep(flipView(R(COL_L, y + 2, COL_W, ph)));
	m1(v, "addSubview:", gCamBox[m]);
	m0(gCamBox[m], "release");
	gCamOff[m] = 0;
	gCamMsg[m] = keep(wrapL(label(v, R(COL_L + 10, y + ph / 2 - 22, COL_W - 20, 44), "", 11.0, 0,
		m0(C("NSColor"), "whiteColor"), 2)));
	hide(gCamMsg[m], 1);
	y += ph + 6;
	gCamBtn[m] = keep(button(v, R(COL_L - 4, y, COL_W + 8, 26), "Start Preview", "camPrevToggle:", m));
	setStr(gCamBtn[m], "setToolTip:", "Shows the camera here for up to two minutes; its light is on meanwhile. If macOS blocked the camera, opens the "
		"Privacy settings.");
	y += 30;
	endCard(v, y);
	CGFloat yr = section(v, COL_R, 6, "Tools", MON_ICON_KEY);
	setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), "Open Photo Booth", "photoBooth:", 0), "setToolTip:",
		"Apple\xE2\x80\x99s camera app: a quick way to check that the camera works.");
	yr += 30;
	setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), "Camera Privacy\xE2\x80\xA6", "camPrivacy:", 0), "setToolTip:",
		"Choose which apps may use the camera, in macOS\xE2\x80\x99s privacy list.");
	yr += 30;
	wrapL(label(v, R(COL_R - 2, yr + 4, COL_W, 17), "The camera\xE2\x80\x99s light is on while an app uses it.", 11.0, 0,
		uiSecondaryColor(), 0));
	yr += 21;
	endCard(v, yr);
	cameraRead();
}

/* ---- Network: Ethernet / Wi-Fi details and the radios (tabNetwork) + shortcuts ---- */
static id gWifiName[3];
static char gWifiOut[256];
static void wifiFetch(void) { cmdOut("/usr/sbin/networksetup -getairportnetwork en0 2>/dev/null", gWifiOut, sizeof(gWifiOut)); }
static void wifiApply(void) {
	char *t = gWifiOut, n[96] = DASH;
	const char *p = strstr(t, "Network: ");
	if (p) {
		snprintf(n, sizeof(n), "%s", p + 9);
		char *e = strchr(n, '\n');
		if (e) *e = 0;
	} else if (strstr(t, "not associated"))
		snprintf(n, sizeof(n), "Not connected");
	for (int m = 0; m < 3; m++)
		setStr(gWifiName[m], "setStringValue:", n);
}
static void wifiRead(void) { bgKick(3); }
static void netSettings(id self, SEL _cmd, id sender) {
	long t = mGetLong(sender, "tag");
	if (t == 2)
		runQuiet("/usr/bin/open \"/System/Library/CoreServices/Applications/Wireless Diagnostics.app\"");
	else if (t == 1)
		openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.BluetoothSettings" : "x-apple.systempreferences:com.apple.preferences.Bluetooth");
	else
		openUrlStr(liveDarwinX() >= 22 ? "x-apple.systempreferences:com.apple.wifi-settings-extension" : "x-apple.systempreferences:com.apple.preference.network");
	if (t == 3)
		wifiRead();
}
static void tabNet(id v) {
	int m = (int)(gU - gUIs);
	tabNetwork(v);
	CGFloat yr = section(v, COL_R, DBG ? 352 : 186, "Wi-Fi network", MON_ICON_WIFI);
	yr = rowAt(v, COL_R, yr, "Network", &gWifiName[m], 80);
	setStr(gWifiName[m], "setToolTip:", "The Wi-Fi network this laptop is connected to.");
	static const char *const bt[3] = {"Wi-Fi Settings\xE2\x80\xA6", "Bluetooth Settings\xE2\x80\xA6", "Wireless Diagnostics"};
	static const char *const tp[3] = {"Join another Wi-Fi network, or manage the ones this laptop remembers.",
		"Pair, connect or remove Bluetooth devices such as headphones or a mouse.",
		"Apple\xE2\x80\x99s Wi-Fi troubleshooter: checks the connection and suggests fixes."};
	for (int i = 0; i < (DBG ? 3 : 2); i++) {      /* lay3: Wireless Diagnostics is Debug's */
		setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), i == 0 ? eraName(bt[0], "Network Preferences\xE2\x80\xA6") : i == 1 ? eraName(bt[1], "Bluetooth Preferences\xE2\x80\xA6") : bt[2], "netSettings:", i), "setToolTip:", tp[i]);
		yr += 30;
	}
	endCard(v, yr);
	wifiRead();
}

/* ---- PaneOpen=<page>: the menu bar app opens the pane on a page ---- */
static const struct { const char *key; int tab, g, page; } kPaneOpen[] = {
	{"overview", 0, -1, 0}, {"power", 1, -1, 0}, {"cooling", 1, -1, 0}, {"battery", 1, -1, 0}, {"sound", 2, -1, 0},
	{"input", 3, -1, 0}, {"keyboard", 3, 0, 0}, {"trackpad", 3, 0, 1}, {"touchscreen", 3, 0, 2},
	{"devices", 4, -1, 0}, {"thunderbolt", 4, 1, 0}, {"sd", 4, 1, 1}, {"usb", 4, 1, 2}, {"displays", 4, 1, 3}, {"camera", 4, 1, 4},
	{"network", 5, -1, 0}, {"wifi", 5, -1, 0}, {"bluetooth", 5, -1, 0},          /* pv17: Network is tab 5, System tab 6 */
	{"system", 6, -1, 0}, {"laptop", 6, 2, 0}, {"storage", 6, 2, 1}, {"bios", 6, 2, 2}, {"graphics", 6, 2, 3}, {0, 0, 0, 0}};
static int paneOpenTab(const char *k) {            /* 1 = known (the pref is cleared) */
	for (int i = 0; kPaneOpen[i].key; i++)
		if (!strcmp(k, kPaneOpen[i].key)) {
			if (kPaneOpen[i].g >= 0) {
				mon_pref_set_int(kSubPref[kPaneOpen[i].g], kPaneOpen[i].page);
				subShow(kPaneOpen[i].g, kPaneOpen[i].page);
			}
			for (int m = 0; m < 3; m++)
				if (gCont[m] && responds(gCont[m], "selectTabViewItemAtIndex:"))
					mLong(gCont[m], "selectTabViewItemAtIndex:", kPaneOpen[i].tab);
			return 1;
		}
	return 0;
}

/* ---- pv19 (owner 17 Dec
   ): System > Graphics, Debug view only. WhateverGreen's boot flags (README table: each matches an IGPU property)
   and macOS's forceRenderStandby. OpenCore rewrites boot-args at every start (NVRAM > Delete), so a switch edits
   boot-args in the start-up EFI's config.plist (efi script "args", root; the first edit keeps config.plist.before-pane).
   A fix the EFI already sets as an IGPU property shows on and can't be switched here. Everything: next start-up. ---- */
/* gfxw1 (parity thread, from the 17 Dec 16:16 log: these switches had put igfxrpsc=1 and -igfxblt in the EFI): warn is a
   one-line caution shown under the switch on this laptop.
   gfxp1 (owner 17 Dec): mode says what a switch edits.
   0: the boot flag only. 1: the IGPU property the EFI sets (efi script "prop": on = <01000000>, off = the key removed
   together with the boot flag), so a fix the EFI turns on can be turned off here. 2: RPS control, the boot flag only:
   WhateverGreen reads igfxrpsc before the rps-control property, so the flag works over an older EFI's rps-control 0.
   ddc1c (owner card 17 Dec, gfx8): Recommended is rps-control 1 + smoother + render standby on, so the RPS row
   shows on and dimmed when the EFI sets rps-control 1 (as the mode-0 rows whose property the EFI sets) and its old
   "Can bring back the flicker" caution is gone.
   The backlight fixes (registers fix, alternative fix, max-backlight-freq) are never offered here (bkl1 build gate). */
static const struct { const char *arg, *prop, *title, *tip, *warn; int mode; } kGfx[] = {
	{"igfxrpsc=1", "rps-control", "Faster graphics clocks (RPS control)", "RPS control: the graphics chip picks its own clock speed. On in the shipped EFI.", 0, 2},
	/* bkl1 (17 Dec): WhateverGreen's two backlight registers fixes (-igfxblr, -igfxblt) are for Coffee Lake and newer
	   chipsets; on this laptop's Sunrise Point they hold the brightness at its start-up level, so they are not offered.
	   macOS's own backlight path runs the screen; the smoother works with it. */
	{"-igfxbls", "enable-backlight-smoother", "Smoother brightness changes", "Fades each brightness step instead of jumping.", 0, 0},
	{"-igfxmlr", "enable-dpcd-max-link-rate-fix", "Built-in screen link rate fix", "Uses the link rate the built-in panel reports. Try it for a black or flickering screen.", 0, 1},
	/* usbc1 (owner 23 Dec: DisplayPort by default): framebuffer-con2-type 00040000 in the EFI does it, so the row shows on
	   and dimmed. The flag does something else: it takes off WhateverGreen's IsTypeCOnlySystem patch. */
	{"-igfxtypec", "framebuffer-con2-type", "USB-C screens as DisplayPort", "The USB-C port is set up as DisplayPort in the shipped EFI. USB-C to HDMI adapters use it too.", 0, 0},
	{"igfxonln=1", "force-online", "Keep every screen online", "Tells macOS every connector has a screen; helps screens that only show after a replug.", 0, 1},
	{"-igfxhdmidivs", "enable-hdmi-dividers-fix", "HDMI high resolution fix", "Fixes the HDMI hang at higher pixel clocks (4K, high refresh) on Skylake to Coffee Lake.", 0, 1},
	{"-igfxnohdmi", "disable-hdmi-patches", "No HDMI sound patches", "Leaves the HDMI connectors as DisplayPort; HDMI sound goes away.", 0, 1},
	{"igfxagdc=0", "disable-agdc", "Graphics device control (AGDC) off", "Can help external screens that don\xE2\x80\x99t work properly.", 0, 1},
	{"igfxfcms=1", "complete-modeset", "Full mode set at start-up", "Forces a complete mode set; for a garbled screen at start-up.", 0, 1},
	{"forceRenderStandby=0", 0, "Render standby off", "Keeps the GPU\xE2\x80\x99s render engine out of standby. A test for sleep or flicker trouble.", 0, 0},
	{"-igfxvesa", 0, "No graphics acceleration (test only)", "Very slow. Only to find out whether a fault comes from graphics acceleration.", 0, 0},
};
#define GFX_N ((int)(sizeof(kGfx) / sizeof(kGfx[0])))
static id gGfxT[3][16], gGfxSt[3];
static char gGfxNext[600];                          /* boot-args the EFI has now, as the last change left it */
static int gfxProp(const char *prop) {              /* the EFI sets this IGPU property: -1 no, else its value (gfxw1: a
                                                       0, like the flicker fix's rps-control 0, is set too: locked off) */
	if (!prop)
		return -1;
	int on = -1;
	io_iterator_t it = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOPCIDevice"), &it) == KERN_SUCCESS && it) {
		io_object_t o;
		while ((o = IOIteratorNext(it))) {
			char nm[128] = "";
			IORegistryEntryGetName(o, nm);
			if (!strcmp(nm, "IGPU") || !strcmp(nm, "GFX0"))
			{
				int v = regNum(o, prop, -1);
				if (v >= 0 && v > on)
					on = v;
			}
			IOObjectRelease(o);
		}
		IOObjectRelease(it);
	}
	return on;
}
static int hasKey(const char *args, const char *k) {   /* ddc1e (review F3): a token that starts with k */
	for (const char *p = args; (p = strstr(p, k)); p++)
		if (p == args || p[-1] == ' ')
			return 1;
	return 0;
}
static int hasTok(const char *args, const char *t) {
	size_t L = strlen(t);
	for (const char *p = args; (p = strstr(p, t)); p += L)
		if ((p == args || p[-1] == ' ') && (p[L] == 0 || p[L] == ' '))
			return 1;
	return 0;
}
/* gfxp1: the IGPU properties as the last "prop" run left them in the EFI ("key=1 key=0 ..."), valid until the next
   start-up (then the registry shows them). */
static char gGfxProps[400];
static int gGfxPropsSet;
static long bootSec(void) {
	long tv[2] = {0, 0};
	size_t n = sizeof(tv);
	return sysctlbyname("kern.boottime", tv, &n, 0, 0) == 0 ? tv[0] : 0;
}
static long xatol(const char *p) {                 /* SDK-less: no atol */
	long v = 0;
	while (*p >= '0' && *p <= '9')
		v = v * 10 + (*p++ - '0');
	return v;
}
/* ddc1w: this start-up's stamp? kern.boottime moves a little when the clock is set; two start-ups are minutes apart */
static int bootIs(const char *key) {
	char b[40] = "";
	long now = bootSec(), was = mon_pref_get_str(key, b, sizeof(b)) == 0 ? xatol(b) : 0;
	return now && was && now - was < 60 && was - now < 60;
}
static void bootStamp(const char *key) {
	char b[40];
	snprintf(b, sizeof(b), "%ld", bootSec());
	mon_pref_set_str(key, b);
}
static void gfxPropsLoad(void) {
	if (gGfxPropsSet)
		return;
	gGfxPropsSet = 1;
	if (bootIs("GfxNextPropsBoot") && mon_pref_get_str("GfxNextProps", gGfxProps, sizeof(gGfxProps)) == 0)
		gGfxPropsSet = 2;                          /* changed since this start-up */
}
static int gfxPropNext(const char *prop, int live) {   /* -1 absent, else its value, at the next start-up */
	gfxPropsLoad();
	if (gGfxPropsSet != 2 || !prop)
		return live;
	char t[80];
	size_t L = (size_t)snprintf(t, sizeof(t), "%s=", prop);
	for (const char *p = gGfxProps; (p = strstr(p, t)); p += L)
		if (p == gGfxProps || p[-1] == ' ')
			return p[L] == '0' ? 0 : 1;
	return -1;
}
static void gfxForget(void) {                       /* ddc1w (F1): another graphics set replaced what the switches had set */
	gGfxNext[0] = gGfxProps[0] = 0;
	gGfxPropsSet = 1;
	mon_pref_set_str("GfxNextArgsBoot", "0");
	mon_pref_set_str("GfxNextPropsBoot", "0");
}
static void gfxFill(void) {
	char live[600] = "";
	size_t n = sizeof(live) - 1;
	if (sysctlbyname("kern.bootargs", live, &n, 0, 0)) live[0] = 0;
	if (!gGfxNext[0] && (!bootIs("GfxNextArgsBoot") || mon_pref_get_str("GfxNextArgs", gGfxNext, sizeof(gGfxNext)) != 0))
		gGfxNext[0] = 0;                           /* ddc1w (F1): what an earlier start-up was waiting for is over */
	int pend = (gGfxNext[0] && strcmp(gGfxNext, live)) || xsetPend("gfx");
	const char *want = gGfxNext[0] ? gGfxNext : live;
	int pv[16], lock[16];
	for (int i = 0; i < GFX_N && i < 16; i++) {
		int lv = kGfx[i].mode == 1 ? gfxProp(kGfx[i].prop) : -1, nx = kGfx[i].mode == 1 ? gfxPropNext(kGfx[i].prop, lv) : -1;
		pend |= (lv > 0) != (nx > 0);
		pv[i] = nx;
		/* gfxp1e: a flag-only row whose property the EFI sets itself (e.g. enable-backlight-smoother) can't be switched
		   off with the flag: it shows on and dimmed, as before gfxp1 */
		/* ddc1d (review D3): a boot flag (igfxrpsc=0/1, read first by WhateverGreen) beats the property, so no lock then */
		lock[i] = (kGfx[i].mode == 0 || (kGfx[i].mode == 2 && !hasKey(want, "igfxrpsc="))) && kGfx[i].prop && kGfx[i].prop[0] && gfxProp(kGfx[i].prop) > 0;
	}
	for (int m = 0; m < 3; m++) {
		for (int i = 0; i < GFX_N && i < 16; i++) {
			if (!gGfxT[m][i])
				continue;
			uiToggleSet(gGfxT[m][i], lock[i] || pv[i] > 0 || hasTok(want, kGfx[i].arg));
			uiToggleEnable(gGfxT[m][i], !gPreview && !lock[i]);
		}
		setStr(gGfxSt[m], "setStringValue:", pend ? "Changed: takes effect at the next start-up." : "");
	}
}
/* gfxp1b (review 17 Dec: no root run on the main thread): a switch or Use Defaults only queues the edit; bgWork job 6
   finds the start-up EFI (the id pv19's job 1 found, else diskutil there), runs the efi script as root (the password
   dialog comes from that run) and bgDone applies the answer on the main thread. One edit at a time. */
static char gGfxVerb[8], gGfxRest[200], gGfxOut[1200];   /* "args" / "prop", then what follows the EFI id */
static int gGfxRow = -1, gGfxOn, gGfxRc, gGfxNoEfi;
static void gfxEdit(void) {                         /* bgWork job 6 */
	char id[32], a[260];
	static char cmd[16000];
	gGfxOut[0] = 0;
	gGfxNoEfi = 0;
	id[0] = 0;                                     /* gfxp1e: the startup disk's ESP, looked up now (never a stale id) */
	if (!efiBoot(id, sizeof(id)) || !efiIdOk(id)) {
		gGfxNoEfi = 1;
		return;
	}
	snprintf(a, sizeof(a), "%s %s %s", gGfxVerb, id, gGfxRest);
	gGfxRc = efiCmd(cmd, sizeof(cmd), a) ? efiRoot(cmd, gGfxOut, sizeof(gGfxOut)) : -1;
}
static const char *gfxRestoreNote(const char *o) {   /* gfxp1e: name the copy the script kept */
	static char t[700];
	const char *p = o[11] == ' ' ? o + 12 : "";
	char f[200];
	snprintf(f, sizeof(f), "%s", *p ? p : "EFI/OC/config.plist.pane-run");
	for (char *q = f; *q; q++)
		if (*q == '\n' || *q == '\r') *q = 0;
	snprintf(t, sizeof(t), "The start-up EFI\xE2\x80\x99s config.plist could not be put back. Its copy from before this change "
		"is kept on the EFI partition at %s. Run Install XPS EFI before restarting.", f);
	return t;
}
static void gfxEditDone(void) {                     /* bgDone job 6, main thread */
	int i = gGfxRow, prop = !strncmp(gGfxVerb, "prop", 4);
	gGfxRow = -1;
	/* gfxp1g: the script adds UNMOUNTED / LEFT-MOUNTED on lines of their own after the answer */
	int unm = strstr(gGfxOut, "UNMOUNTED") != 0, left = strstr(gGfxOut, "LEFT-MOUNTED") != 0;
	for (char *q = gGfxOut; *q; q++)
		if ((*q == '\n' || *q == '\r') && strncmp(gGfxOut, "ERR restore", 11)) { *q = 0; break; }
	const char *o = gGfxOut;
	if (!gGfxNoEfi)
		appFront();                                /* gfxp1e: main thread, after the password dialog */
	if (gGfxNoEfi)
		note("This laptop\xE2\x80\x99s start-up EFI was not found, so nothing was changed.");
	else if (gGfxRc == -128)
		note("Nothing changed: no password was given.");
	else if (gGfxRc || strncmp(o, "OK", 2))
		note(!strncmp(o, "ERR noconfig", 12) ? "No OpenCore config.plist on the start-up EFI, so nothing was changed." :
			!strncmp(o, "ERR noigpu", 10) ? "The start-up EFI has no graphics settings to change, so nothing was changed." :
			!strncmp(o, "ERR mounted", 11) ? "The EFI partition is in use (a file on it is open), so nothing was changed. Close it "
				"and try again." :
			!strncmp(o, "ERR restore", 11) ? gfxRestoreNote(o) :
			"The start-up settings could not be changed. The EFI\xE2\x80\x99s config.plist is as it was.");
	else if (prop) {
		const char *ar = strstr(o, " ARGS");           /* gfxp1c: Use Defaults also answers the new boot-args */
		const char *pb = o[2] == ' ' ? o + 3 : o + 2;
		int pl = (int)(ar && ar >= pb ? (size_t)(ar - pb) : strlen(pb));
		snprintf(gGfxProps, sizeof(gGfxProps), "%.*s", pl, pb);
		if (ar) {
			snprintf(gGfxNext, sizeof(gGfxNext), "%s", ar[5] == ' ' ? ar + 6 : "");
			if (!gGfxNext[0]) snprintf(gGfxNext, sizeof(gGfxNext), " ");
			mon_pref_set_str("GfxNextArgs", gGfxNext);
		}
		gGfxPropsSet = 2;
		mon_pref_set_str("GfxNextProps", gGfxProps);
		bootStamp("GfxNextPropsBoot");
		bootStamp("GfxNextArgsBoot");
		if (!gGfxOn && i >= 0) {                   /* the flag went in the same run */
			char *p = strstr(gGfxNext, kGfx[i].arg);
			size_t L = strlen(kGfx[i].arg);
			if (p && (p == gGfxNext || p[-1] == ' ') && (p[L] == 0 || p[L] == ' ')) {
				for (const char *q = p + L + (p[L] == ' '); (*p++ = *q++);)
					;                              /* SDK-less: no memmove */
				mon_pref_set_str("GfxNextArgs", gGfxNext[0] ? gGfxNext : " ");
			}
		}
	} else {
		snprintf(gGfxNext, sizeof(gGfxNext), "%s", o[2] == ' ' ? o + 3 : "");
		if (!gGfxNext[0]) snprintf(gGfxNext, sizeof(gGfxNext), " ");
		mon_pref_set_str("GfxNextArgs", gGfxNext);
		bootStamp("GfxNextArgsBoot");
	}
	int okd = !gGfxNoEfi && gGfxRc == 0 && !strncmp(o, "OK", 2);
	if (okd) {
		char t[400];
		if (i < 0)
			snprintf(t, sizeof(t), "Every switch here is back to the shipped EFI from the next start-up.");
		else
			snprintf(t, sizeof(t), "%s%s%s", gGfxOn ? "Switched on for the next start-up." : "Switched off for the next "
				"start-up.", gGfxOn && kGfx[i].warn ? " " : "", gGfxOn && kGfx[i].warn ? kGfx[i].warn : "");
		if (left || unm)                           /* gfxp1g (Mount EFI also clears a left-over private mount) */
			snprintf(t + strlen(t), sizeof(t) - strlen(t), " The EFI partition was unmounted for it: use Mount EFI to "
				"open it again.");
		note(t);
	}
	gfxFill();
	bgKick(5);                                     /* gfxp1f: the edit unmounts the EFI; Mount EFI's title follows */
}
static void gfxQueue(int i, int on, const char *verb, const char *rest) {   /* the efi script: <verb> <id> <rest> */
	if (gBgBusy[6]) {
		note("Still changing the start-up EFI. Try again in a moment.");
		gfxFill();
		return;
	}
	if (htBusy()) {                                /* ddc1i (H3): never while the laptop is about to power off */
		note(htBusyWhy());
		gfxFill();
		return;
	}
	gGfxRow = i;
	gGfxOn = on;
	snprintf(gGfxVerb, sizeof(gGfxVerb), "%s", verb);
	snprintf(gGfxRest, sizeof(gGfxRest), "%s", rest);
	note("Changing the start-up EFI\xE2\x80\xA6");
	bgKick(6);
}
static void gfxT(id self, SEL _cmd, id sender) {
	long i = mGetLong(sender, "tag");
	char v[200];
	if (i < 0 || i >= GFX_N)
		return;
	int on = uiToggleOn(sender);
	if (kGfx[i].mode == 1)
		snprintf(v, sizeof(v), "%s %s %s", on ? "set" : "del", kGfx[i].prop, on ? "" : kGfx[i].arg);
	else
		snprintf(v, sizeof(v), "%s %s", on ? "add" : "del", kGfx[i].arg);
	gfxQueue((int)i, on, kGfx[i].mode == 1 ? "prop" : "args", v);
}
static void gfxDefaults(id self, SEL _cmd, id sender) { gfxQueue(-1, 0, "prop", "defaults"); }   /* gfxp1c */
static void tabGfx(id v) {
	int m = (int)(gU - gUIs);
	int half = (GFX_N + 1) / 2;
	CGFloat y = 6, yr = 6;
	y = section(v, COL_L, y, "Start-up Graphics Options", MON_ICON_DISPLAY);
	for (int i = 0; i < half; i++) {
		gGfxT[m][i] = toggle(v, R(COL_L - 2, y, COL_W + 1, 22), kGfx[i].title, "gfxT:", i);
		uiToggleTip(gGfxT[m][i], kGfx[i].tip);
		y += TG_STEP;
		if (kGfx[i].warn) {                       /* gfxw1 */
			label(v, R(COL_L - 2, y - 4, COL_W - 50, 15), kGfx[i].warn, 10.0, 0, uiSecondaryColor(), 0);
			y += 14;                               /* review F6: as the right column (xsym1) */
		}
	}
	endCard(v, y);
	yr = section(v, COL_R, yr, "More Options", MON_ICON_DISPLAY);
	for (int i = half; i < GFX_N; i++) {
		gGfxT[m][i] = toggle(v, R(COL_R - 2, yr, COL_W + 1, 22), kGfx[i].title, "gfxT:", i);
		uiToggleTip(gGfxT[m][i], kGfx[i].tip);
		yr += TG_STEP;
		if (kGfx[i].warn) {                       /* gfxw1 */
			label(v, R(COL_R - 2, yr - 4, COL_W - 50, 15), kGfx[i].warn, 10.0, 0, uiSecondaryColor(), 0);
			yr += 14;                              /* xsym1: caption 4 pt under its switch */
		}
	}
	endCard(v, yr);
	yr = section(v, COL_R, yr + 10, "Tools", MON_ICON_KEY);
	yr = xsetRow(v, COL_R, yr, 4);
	setStr(button(v, R(COL_R - 4, yr + 2, COL_W + 8, 26), "Use Defaults", "gfxDefaults:", 0), "setToolTip:",
		"Puts every switch on this page back to the shipped EFI.");
	yr += 32;
	wrapL(label(v, R(COL_R - 2, yr + 2, COL_W, 30), "Changes apply at the next start-up; choosing a graphics set resets them.", 11.0, 0,
		uiSecondaryColor(), 0));
	yr += 34;
	gGfxSt[m] = keep(label(v, R(COL_R - 2, yr, COL_W, 17), "", 11.0, 1, uiTextColor(), 0));
	yr += 20;
	endCard(v, yr);
	gfxFill();
}

/* ---- pv19: slow work off the main thread. System Settings' legacy pane host gives up on a pane whose main thread is
   busy for seconds while it opens; diskutil (EFI lookup, Storage) and networksetup (Wi-Fi name) now run on a
   background thread (performSelectorInBackground:, 10.5+) and their results are applied on the main thread. ---- */
static char gBgMntId[32];                          /* gBgBusy / gBgEfi: XPSSMCPane.c, before kEfiSh */
static int gBgMntUp;
static int gBgEfiUp;
/* wfr1 (the owner's screenshot, 24 Dec): the Wi-Fi speed is CoreWLAN's transmit rate, asked off the main thread every
   10 s while Wi-Fi is connected; 0 = no answer, and then no speed is shown. */
static char gWfName[16];
static volatile int gWfMbit;
static void wfFetch(void) {
	static int tried;
	if (!tried) {
		tried = 1;
		dlopen("/System/Library/Frameworks/CoreWLAN.framework/CoreWLAN", 1);
	}
	id cl = C("CWWiFiClient"), c = cl && responds(cl, "sharedWiFiClient") ? m0(cl, "sharedWiFiClient") : 0;
	id nm = ns(gWfName);                           /* +1: released below, this runs again and again */
	id ifc = c && nm && responds(c, "interfaceWithName:") ? m1(c, "interfaceWithName:", nm) : 0;
	double r = ifc && responds(ifc, "transmitRate") ? ((double (*)(id, SEL))objc_msgSend)(ifc, S("transmitRate")) : 0;
	gWfMbit = r > 0.5 && r < 100000 ? (int)(r + 0.5) : 0;
	if (nm) CFRelease(nm);
}
static void bgKick(int job);
static int wfMbit(const MonNet *nw) {
	static double at;
	double now = CFAbsoluteTimeGetCurrent();
	if (nw->link != 1) {
		at = 0;
		if (!gBgBusy[9]) gWfMbit = 0;
		return 0;
	}
	if (!gBgBusy[9] && (at == 0 || now - at >= 10 || now < at)) {
		at = now;
		snprintf(gWfName, sizeof(gWfName), "%s", nw->name);
		bgKick(9);
	}
	return gWfMbit;
}
static void bgKick(int job) {
	if (job < 1 || job > 9 || gBgBusy[job])
		return;
	gBgBusy[job] = 1;
	if (job == 5)
		snprintf(gBgMntId, sizeof(gBgMntId), "%s", gEfiId);
	id num = ((id (*)(id, SEL, int))objc_msgSend)(C("NSNumber"), S("numberWithInt:"), job);
	if (gSelf && responds(gSelf, "performSelectorInBackground:withObject:"))
		((void (*)(id, SEL, SEL, id))objc_msgSend)(gSelf, S("performSelectorInBackground:withObject:"), S("bgWork:"), num);
	else {                                         /* no threads to hand: do it now */
		m1(gSelf, "bgWork:", num);
	}
}
static void bgWork(id self, SEL _cmd, id num) {
	id pool = m0(m0(C("NSAutoreleasePool"), "alloc"), "init");
	int job = (int)((int (*)(id, SEL))objc_msgSend)(num, S("intValue"));
	if (job == 1) {
		char mnt[300];
		gBgEfi[0] = 0;
		efiBoot(gBgEfi, sizeof(gBgEfi));
		gBgEfiUp = gBgEfi[0] && mntOf(gBgEfi, mnt, sizeof(mnt));
	} else if (job == 2)
		storageFetch();
	else if (job == 3)
		wifiFetch();
	else if (job == 4)
		hiberFetch();
	else if (job == 6)
		gfxEdit();                                 /* gfxp1b */
	else if (job == 7)
		htCheck();                                 /* ddc1h */
	else if (job == 8)
		htRun();
	else if (job == 9)
		wfFetch();
	else if (job == 5) {
		char mnt[300];
		gBgMntUp = gBgMntId[0] && mntOf(gBgMntId, mnt, sizeof(mnt));
	}
	if (responds(self, "performSelectorOnMainThread:withObject:waitUntilDone:"))
		((void (*)(id, SEL, SEL, id, signed char))objc_msgSend)(self, S("performSelectorOnMainThread:withObject:waitUntilDone:"), S("bgDone:"), num, 0);
	else
		m1(self, "bgDone:", num);
	m0(pool, "drain");
}
static void bgDone(id self, SEL _cmd, id num) {
	int job = (int)((int (*)(id, SEL))objc_msgSend)(num, S("intValue"));
	if (job == 1) {
		if (gBgEfi[0]) snprintf(gEfiId, sizeof(gEfiId), "%s", gBgEfi);
		gEfiUp = gBgEfiUp;
		toolTitles();
	} else if (job == 2)
		storageApply();
	else if (job == 3)
		wifiApply();
	else if (job == 4)
		hiberApply();
	else if (job == 5 && !strcmp(gBgMntId, gEfiId)) {
		gEfiUp = gBgMntUp;
		toolTitles();
	}
	else if (job == 6)
		gfxEditDone();
	else if (job == 7 || job == 8) {
		htDone(job);
		gBgBusy[job] = 0;
	}
	if ((job >= 1 && job <= 6) || job == 9)
		gBgBusy[job] = 0;
}
