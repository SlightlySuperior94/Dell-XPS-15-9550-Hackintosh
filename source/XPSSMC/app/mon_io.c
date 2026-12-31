/* Acer 5920G Monitor - IORegistry reads (XPSSMC, AppleSmartBattery, the panel's AppleBacklightDisplay) and the
 * writes the menu offers. */
#include "mon_sys.h"
#include "mon_model.h"
#include "mon_io.h"

static io_object_t smcEntry, batEntry, kbdEntry;   /* bri3: the panel is never kept: macOS builds AppleBacklightDisplay anew
   after some sleeps and a hibernation, and a kept old one still answers reads but moves nothing */
extern void syslog(int, const char *, ...);
#include "xps_log.h"                             /* quiet1 */

/* bri1 (17 Dec): macOS's own brightness sliders go through DisplayServices on the built-in display; the raw
   AppleBacklightDisplay "brightness" parameter is a different curve, so ours never matched them. DisplayServices
   first (private framework, dlopen'd: absent before 10.12 or on other systems -> IOGraphics as before). */
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *handle, const char *symbol);
static int (*dsGet)(uint32_t, float *);
static int (*dsSet)(uint32_t, float);
static unsigned char (*dsCan)(uint32_t);
static int (*cgList)(uint32_t, uint32_t *, uint32_t *);
static unsigned int (*cgBuiltin)(uint32_t);
static uint32_t dsDisp;
/* bri3: one line whenever the way to the panel changes. how: 0 DisplayServices, 1 the raw panel, 2 none; rc: its result */
static void briNote(const char *what, int how, int rc) {
	static int last[2] = {-1, -1};
	int w = what[0] == 's', now = how << 1 | (rc != 0);
	if (last[w] == now)
		return;
	last[w] = now;
	syslog(5, "XPSSMC: brightness %s: %s, display 0x%x, result 0x%x, unlock %d", what,
		how == 0 ? "DisplayServices" : how == 1 ? "raw panel" : "no panel", (unsigned)dsDisp, (unsigned)rc,
		mon_pref_get_int("UnlockBrightness", 0, 1, 0));
}
static int dsDead;                                 /* bri3: DisplayServices took a level and the panel did not move */
static int dsReady(void) {
	static int tried;
	if (!tried) {
		tried = 1;
		void *h = dlopen("/System/Library/PrivateFrameworks/DisplayServices.framework/DisplayServices", 1);
		if (h) {
			dsGet = (int (*)(uint32_t, float *))dlsym(h, "DisplayServicesGetBrightness");
			dsSet = (int (*)(uint32_t, float))dlsym(h, "DisplayServicesSetBrightness");
			dsCan = (unsigned char (*)(uint32_t))dlsym(h, "DisplayServicesCanChangeBrightness");
		}
		cgList = (int (*)(uint32_t, uint32_t *, uint32_t *))dlsym((void *)-2, "CGGetOnlineDisplayList");
		cgBuiltin = (unsigned int (*)(uint32_t))dlsym((void *)-2, "CGDisplayIsBuiltin");
	}
	dsDisp = 0;
	if (!dsGet || !dsSet || !dsCan || !cgList || !cgBuiltin)
		return 0;
	/* bri2 (owner 17 Dec: the old slider got the panel): Unlock Full Brightness
	   (pane / menu app) keeps the raw panel level, past macOS's own top; macOS's slider then no longer matches */
	if (mon_pref_get_int("UnlockBrightness", 0, 1, 0) || dsDead)
		return 0;
	uint32_t ids[16], n = 0;   /* the built-in panel's id, looked up each time: it goes offline with the lid shut */
	if (cgList(16, ids, &n) == 0)
		for (uint32_t i = 0; i < n && i < 16; i++)
			if (cgBuiltin(ids[i])) { dsDisp = ids[i]; break; }
	return dsDisp && dsCan(dsDisp);
}

static io_object_t service(io_object_t *cache, const char *cls) {
	if (!*cache)
		*cache = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(cls));
	return *cache;
}

static CFDictionaryRef props(io_object_t *cache, const char *cls) {
	io_object_t e = service(cache, cls);
	if (!e)
		return 0;
	CFMutableDictionaryRef d = 0;
	if (IORegistryEntryCreateCFProperties(e, &d, 0, 0) != 0 || !d) {
		IOObjectRelease(e);                        /* gone (kext unloaded?): look it up again next time */
		*cache = 0;
		return 0;
	}
	return d;
}

static CFTypeRef get(CFDictionaryRef d, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	if (!k)
		return 0;
	CFTypeRef v = CFDictionaryGetValue(d, k);
	CFRelease(k);
	return v;
}

static int num(CFDictionaryRef d, const char *key) {
	CFTypeRef v = get(d, key);
	long long x = 0;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &x))
		return MON_NA;
	if (x > 0x7FFFFFFFLL || x < -0x7FFFFFFFLL)
		return MON_NA;
	return (int)x;
}

/* AppleSmartBattery "Amperage": signed, but some providers publish the raw 16- or 32-bit register */
static int snum(CFDictionaryRef d, const char *key) {
	CFTypeRef v = get(d, key);
	long long x = 0;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &x))
		return MON_NA;
	if (x >= 0x8000LL && x <= 0xFFFFLL)
		x -= 0x10000LL;
	else if (x >= 0x80000000LL && x <= 0xFFFFFFFFLL)
		x -= 0x100000000LL;
	return (int)x;
}

static int boolean(CFDictionaryRef d, const char *key) {
	CFTypeRef v = get(d, key);
	if (!v || CFGetTypeID(v) != CFBooleanGetTypeID())
		return MON_NA;
	return CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
}

static int u32s(CFDictionaryRef d, const char *key, uint32_t *out, int count) {
	CFTypeRef v = get(d, key);
	if (!v || CFGetTypeID(v) != CFDataGetTypeID() || CFDataGetLength((CFDataRef)v) < (CFIndex)(count * 4))
		return 0;
	const uint8_t *p = CFDataGetBytePtr((CFDataRef)v);
	for (int i = 0; i < count; i++)
		out[i] = (uint32_t)p[i * 4] | ((uint32_t)p[i * 4 + 1] << 8) | ((uint32_t)p[i * 4 + 2] << 16) | ((uint32_t)p[i * 4 + 3] << 24);
	return 1;
}

static int str(CFTypeRef v, char *out, size_t n) {
	if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString((CFStringRef)v, out, (CFIndex)n, kCFStringEncodingUTF8)) {
		out[0] = 0;
		return 0;
	}
	return 1;
}

/* bri3: the panel's own level (raw, 0-1024), -1 without one */
static int lcdRaw(void) {
	io_object_t e = 0;
	CFDictionaryRef d = props(&e, "AppleBacklightDisplay");
	CFTypeRef p = d ? get(d, "IODisplayParameters") : 0;
	CFTypeRef br = (p && CFGetTypeID(p) == CFDictionaryGetTypeID()) ? get((CFDictionaryRef)p, "brightness") : 0;
	int v = (br && CFGetTypeID(br) == CFDictionaryGetTypeID()) ? num((CFDictionaryRef)br, "value") : MON_NA;
	if (d) CFRelease(d);
	if (e) IOObjectRelease(e);
	return v == MON_NA ? -1 : v;
}
/* bri3: after a rebuilt panel DisplayServices may keep answering 0 in this process while nothing changes. A move of 10 %
   or more that leaves the panel's own level where it was for a second = the raw panel from now on, until a restart of ours */
static double dsAt;
static int dsFrom, dsTo, dsRaw, dsOdd;
static void dsVerify(void) {
	double age = CFAbsoluteTimeGetCurrent() - dsAt;
	float v = -1.0f;
	if (dsAt <= 0 || (age >= 0 && age < 1.0))
		return;
	dsAt = 0;                                      /* bri4: no verdict when the check is old or a key moved the panel since */
	if (age < 0 || age > 3.0 || dsRaw < 0 || (dsTo - dsFrom < 10 && dsFrom - dsTo < 10))
		return;
	if (lcdRaw() != dsRaw) {
		dsOdd = 0;
		return;
	}
	if (dsGet(dsDisp, &v) != 0)
		return;
	/* bri5: it says our level and the panel stands still: dead. It still says the old level: dead at the second such move
	   in a row (once can be the brightness keys going back), without setting ours again. Anything else: no verdict */
	int now = v * 100.0f > dsTo - 1.5f && v * 100.0f < dsTo + 1.5f, was = v * 100.0f > dsFrom - 1.5f && v * 100.0f < dsFrom + 1.5f;
	if (!now && (!was || ++dsOdd < 2))
		return;
	dsDead = 1;
	syslog(5, "XPSSMC: brightness: DisplayServices no longer moves the panel (%d to %d %%, raw stays %d): raw panel from now on", dsFrom, dsTo, dsRaw);
	if (now)
		mon_set_brightness(dsTo);
}
static void dsCheck(CFRunLoopTimerRef t, void *ctx) { (void)t; (void)ctx; dsVerify(); }
static void dsCheckSoon(void) {                    /* bri5: one look 1.5 s after the last step of a move, nothing steady */
	static CFRunLoopTimerRef t;
	if (!t && (t = CFRunLoopTimerCreate(0, dsAt + 1.5, 1e10, 0, 0, dsCheck, 0)))
		CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopCommonModes);
	if (t)
		CFRunLoopTimerSetNextFireDate(t, dsAt + 1.5);
}

/* ---- AppleSMC keys (the usual user client: selector 2, 80-byte parameter block) ---- */
extern kern_return_t IOServiceOpen(io_object_t service, uint32_t owningTask, uint32_t type, uint32_t *connect);
extern kern_return_t IOConnectCallStructMethod(uint32_t connect, uint32_t selector, const void *in, size_t inCnt, void *out, size_t *outCnt);
typedef struct {
	uint32_t key;
	struct { uint8_t major, minor, build, reserved; uint16_t release; } vers;
	struct { uint16_t version, length; uint32_t cpuPLimit, gpuPLimit, memPLimit; } pLimit;
	struct { uint32_t dataSize, dataType; uint8_t dataAttributes; } info;
	uint8_t result, status, data8;
	uint32_t data32;
	uint8_t bytes[32];
} SmcParam;
static uint32_t gSmcConn;
static int na(int v) { return v == MON_NA; }
static int smcCall(SmcParam *in, SmcParam *out) {
	static int skip;
	if (!gSmcConn) {
		static io_object_t svc;
		if (skip > 0) { skip--; return -1; }
		if (!service(&svc, "AppleSMC") || IOServiceOpen(svc, mach_task_self_, 0, &gSmcConn) != 0 || !gSmcConn) {
			gSmcConn = 0;
			skip = 20;
			return -1;
		}
	}
	size_t n = sizeof(*out);
	memset(out, 0, sizeof(*out));
	return IOConnectCallStructMethod(gSmcConn, 2, in, sizeof(*in), out, &n) == 0 && out->result == 0 ? 0 : -1;
}
/* value of a key as a number x 1 (temperatures in C, fans in rpm); MON_NA when the key is not there */
/* bat1: a key this laptop doesn't have (cores 4 to 7) is asked for three times, then once in 2 minutes. A key that
   answered once is always asked, so a slow moment after a wake hides nothing */
static struct { char k[5]; signed char miss; double at; } gSmcNo[40];
static int smcRead1(const char *k, double *val);
static int smcRead(const char *k, double *val) {
	int n = (int)(sizeof(gSmcNo) / sizeof(gSmcNo[0])), i = 0;
	while (i < n && gSmcNo[i].k[0] && strncmp(gSmcNo[i].k, k, 4)) i++;
	double now = CFAbsoluteTimeGetCurrent();
	if (i < n && gSmcNo[i].miss >= 3 && now < gSmcNo[i].at && gSmcNo[i].at < now + 121.0)
		return -1;
	int r = smcRead1(k, val);
	if (i < n && gSmcConn && gSmcNo[i].miss >= 0) {
		memcpy(gSmcNo[i].k, k, 4);
		if (r == 0) gSmcNo[i].miss = -1;
		else if (gSmcNo[i].miss < 3) gSmcNo[i].miss++;
		gSmcNo[i].at = now + 120.0;
	}
	return r;
}
static int smcRead1(const char *k, double *val) {
	SmcParam in, out;
	_Static_assert(sizeof(SmcParam) == 80, "SMC parameter block");
	memset(&in, 0, sizeof(in));
	in.key = ((uint32_t)k[0] << 24) | ((uint32_t)k[1] << 16) | ((uint32_t)k[2] << 8) | (uint32_t)k[3];
	in.data8 = 9;                                  /* key info */
	if (smcCall(&in, &out) || out.info.dataSize == 0 || out.info.dataSize > 32)
		return -1;
	uint32_t type = out.info.dataType, size = out.info.dataSize;
	in.info.dataSize = size;
	in.data8 = 5;                                  /* read */
	if (smcCall(&in, &out))
		return -1;
	const uint8_t *b = out.bytes;
	if (type == 0x73703738 && size == 2)           /* sp78 */
		*val = (double)(int16_t)((b[0] << 8) | b[1]) / 256.0;
	else if (type == 0x66706532 && size == 2)      /* fpe2 */
		*val = (double)((b[0] << 8) | b[1]) / 4.0;
	else if (type == 0x666C7420 && size == 4) {    /* flt */
		float f;
		memcpy(&f, b, 4);
		*val = (double)f;
	} else if ((type == 0x75693820 || type == 0x75693136 || type == 0x75693332) && size <= 4) {   /* ui8 / ui16 / ui32 */
		uint32_t x = 0;
		for (uint32_t i = 0; i < size; i++)
			x = (x << 8) | b[i];
		*val = (double)x;
	} else
		return -1;
	return 0;
}
static int smcTemp(const char *k) {
	double v;
	if (smcRead(k, &v) || v < 1.0 || v > 125.0)
		return MON_NA;
	return (int)(v + 0.5);
}
static int smcNum(const char *k) {
	double v;
	if (smcRead(k, &v) || v < 0.0 || v > 20000.0)
		return MON_NA;
	return (int)(v + 0.5);
}
/* load of all cores together since the last call, per mille (host_processor_info ticks) */
static void cpuLoad(MonReadings *r) {
	static uint32_t lastBusy, lastAll;
	uint32_t ncpu = 0, cnt = 0, busy = 0, all = 0;
	int *info = 0;
	if (host_processor_info(mach_host_self(), 2 /* PROCESSOR_CPU_LOAD_INFO */, &ncpu, &info, &cnt) != 0 || !info)
		return;
	for (uint32_t c = 0; c < ncpu && c * 4 + 3 < cnt; c++) {
		const uint32_t *t = (const uint32_t *)info + c * 4;        /* user, system, idle, nice */
		busy += t[0] + t[1] + t[3];
		all += t[0] + t[1] + t[2] + t[3];
	}
	vm_deallocate(mach_task_self_, (uintptr_t)info, (uintptr_t)cnt * sizeof(int));
	if (lastAll && all - lastAll > 0)
		r->cpu_busy_pm[0] = r->cpu_busy_pm[1] = (int)((uint64_t)(busy - lastBusy) * 1000 / (all - lastAll));
	lastBusy = busy;
	lastAll = all;
}

/* 2.8.4: a USB-C device whose alternate mode the port did not enter shows only its USB "billboard" (AppleUSBHostBillboard-
   Device, UsbBillboardAltModeFailed). The 22:25 / 22:48 logs: Apple's TB3 (USB-C) to TB2 adapter, with Dell's ICM and
   with Apple's driver alike - Dell's USB-C (PD controller) firmware on the XPS 15 9550 does not offer the legacy
   Thunderbolt 2 adapter mode (Dell community, Dec 2016; Dell's own engineer on linux-usb, Sep 2018). */
static void text(CFTypeRef v, char *out, size_t n);
static void tbBillboard(MonReadings *r) {
	io_object_t it = 0, e;
	r->tb_bb[0] = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("AppleUSBHostBillboardDevice"), &it) != 0 || !it)
		return;
	while ((e = IOIteratorNext(it)) != 0) {
		CFStringRef k = CFStringCreateWithCString(0, "UsbBillboardAltModeFailed", kCFStringEncodingUTF8);
		CFTypeRef f = k ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
		if (k) CFRelease(k);
		int failed = f && CFGetTypeID(f) == CFBooleanGetTypeID() && CFBooleanGetValue((CFBooleanRef)f);
		if (f) CFRelease(f);
		if (failed && !r->tb_bb[0]) {
			char name[96] = "";
			io_object_t cur = e, par = 0;                  /* e is released below; parents as we go */
			for (int up = 0; up < 3 && !name[0]; up++) {      /* billboard driver -> interface -> USB device */
				if (IORegistryEntryGetParentEntry(cur, "IOService", &par) != 0)
					break;
				if (cur != e)
					IOObjectRelease(cur);
				cur = par;
				CFStringRef pk = CFStringCreateWithCString(0, "USB Product Name", kCFStringEncodingUTF8);
				CFTypeRef pn = pk ? IORegistryEntryCreateCFProperty(cur, pk, 0, 0) : 0;
				if (pk) CFRelease(pk);
				text(pn, name, sizeof(name));
				if (pn) CFRelease(pn);
			}
			if (cur != e)
				IOObjectRelease(cur);
			snprintf(r->tb_bb, sizeof(r->tb_bb), "%s", name[0] ? name : "a USB-C device");
		}
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
}

void mon_read(MonReadings *r) {
	mon_clear(r);
	tbBillboard(r);
	CFDictionaryRef k = props(&kbdEntry, "ApplePS2Keyboard");     /* LEDMask: only the 5920G build has it */
	if (k) {
		r->kbd_leds = num(k, "LEDMask");
		/* 2.7.4: which keyboard map VoodooPS2 runs: SSDT-PS2K's XPS map has a Macro Inversion and no F-key swap */
		CFTypeRef mc = get(k, "Merged Configuration");
		if (mc && CFGetTypeID(mc) == CFDictionaryGetTypeID())
			r->kbd_map = get((CFDictionaryRef)mc, "Macro Inversion") && !get((CFDictionaryRef)mc, "Function Keys Special");
		r->kbd_swap = boolean(k, "Swap command and option");
		CFRelease(k);
	}
	/* XPS 9550: sensors come from VirtualSMC's plug-ins (SMCProcessor, SMCDellSensors) through AppleSMC's keys */
	{
		int hot = MON_NA, v;
		for (int c = 0; c < 8; c++) {
			char key[5] = {'T', 'C', (char)('0' + c), 'C', 0};
			v = smcTemp(key);
			if (!na(v) && (na(hot) || v > hot))
				hot = v;
		}
		r->cpu_t[0] = hot;
		r->cpu_t[1] = smcTemp("TC0P");
		if (na(r->cpu_t[1]))
			r->cpu_t[1] = smcTemp("TCXC");
		r->gpu_t = smcTemp("TCGC");
		if (na(r->gpu_t))
			r->gpu_t = smcTemp("TG0P");
		r->amb_t = smcTemp("TA0P");
		r->mem_t = smcTemp("Tm0P");
		r->fan_rpm = smcNum("F0Ac");
		r->fan2_rpm = smcNum("F1Ac");
		cpuLoad(r);
	}
	CFDictionaryRef s = props(&smcEntry, "XPSSMC");
	if (s) {
		r->have_smc = 1;
		r->wakes = num(s, "wake-count");
		r->sd_link = boolean(s, "sd-link-up");
		str(get(s, "sd-check"), r->sd_check, sizeof(r->sd_check));
		str(get(s, "sd-auto"), r->sd_auto, sizeof(r->sd_auto));
		str(get(s, "tb-status"), r->tb_text, sizeof(r->tb_text));
		str(get(s, "command-result"), r->cmd_result, sizeof(r->cmd_result));
		{
			CFTypeRef t = get(s, "tb-state");
			if (t && CFGetTypeID(t) == CFDictionaryGetTypeID()) {
				CFDictionaryRef td = (CFDictionaryRef)t;
				r->tb_present = num(td, "rp15-present");
				r->tb_lnk = num(td, "rp15-link");
				r->tb_slot = num(td, "rp15-slot");
				r->tb_sec = num(td, "rp15-bus-secondary");
				r->tb_sub = num(td, "rp15-bus-subordinate");
				r->tb_ridge = num(td, "ridge-bridges");
				r->tb_nhi = num(td, "nhi");
				r->tb_xhc = num(td, "typec-xhci");
				r->tb_fp = num(td, "force-power");
				r->tb_ctl = num(td, "tb-controllers");
				r->tb_test = num(td, "test-commands");
				r->tb_tunnel = num(td, "tunnel-bridges");
				r->tb_pcitb = num(td, "pci-thunderbolt");
				r->tb_xtun = num(td, "xhci-tunnelled");
				str(get(td, "nhi-driver"), r->tb_nhi_drv, sizeof(r->tb_nhi_drv));
				str(get(td, "typec-driver"), r->tb_xhc_drv, sizeof(r->tb_xhc_drv));
			}
		}
		{   /* XPSSMC 1.3.0: keyboard backlight, charge configuration, fans, BIOS settings, Wi-Fi key */
			CFTypeRef k = get(s, "kbd");
			if (k && CFGetTypeID(k) == CFDictionaryGetTypeID()) {
				CFDictionaryRef kd = (CFDictionaryRef)k;
				r->kbd_ok = num(kd, "ok");
				r->kbd_level = num(kd, "level");
				r->kbd_levels = num(kd, "levels");
				r->kbd_tmo_bat = num(kd, "timeout-battery");
				r->kbd_tmo_ac = num(kd, "timeout-ac");
				r->kbd_triggers = num(kd, "triggers");
				r->kbd_max_sec = num(kd, "max-seconds");
				r->kbd_max_min = num(kd, "max-minutes");
				r->kbd_max_hour = num(kd, "max-hours");
			}
			CFTypeRef c = get(s, "charge");
			if (c && CFGetTypeID(c) == CFDictionaryGetTypeID()) {
				CFDictionaryRef cd = (CFDictionaryRef)c;
				r->chg_modes = num(cd, "modes");
				r->chg_mode = num(cd, "mode");
				r->chg_start = num(cd, "start");
				r->chg_stop = num(cd, "stop");
				r->chg_limits = num(cd, "limits");
			}
			r->fan_mode = num(s, "fan-mode");
			r->wifi_keys = num(s, "wifi-key-count");
			r->key_log = boolean(s, "key-log");
			{   /* 2.7.6: XPSSMC 1.3.4 says which map PS2K's RMCF carries (the RELEASE VoodooPS2 publishes nothing) */
				char km[64] = "";
				str(get(s, "kbd-map"), km, sizeof(km));
				if (km[0])
					r->kbd_map = strstr(km, "XPS 9550") != 0;
			}
			r->bios_tokens = num(s, "bios-token-count");
			str(get(s, "fan-status"), r->fan_status, sizeof(r->fan_status));
			str(get(s, "sd-pm"), r->sd_pm, sizeof(r->sd_pm));
			str(get(s, "tb-acpi"), r->tb_acpi, sizeof(r->tb_acpi));
			str(get(s, "tb-firmware"), r->tb_fw, sizeof(r->tb_fw));
			str(get(s, "tb-reset"), r->tb_reset, sizeof(r->tb_reset));
			str(get(s, "tb-tables"), r->tb_tables, sizeof(r->tb_tables));
			str(get(s, "tb-icm"), r->tb_icm, sizeof(r->tb_icm));
			str(get(s, "tb-smi"), r->tb_smi, sizeof(r->tb_smi));
			str(get(s, "tb-wake-ridge"), r->tb_wake, sizeof(r->tb_wake));
			str(get(s, "cpu-hwp"), r->cpu_hwp, sizeof(r->cpu_hwp));
			CFTypeRef bd = get(s, "bios");
			if (bd && CFGetTypeID(bd) == CFDataGetTypeID()) {
				CFIndex n = CFDataGetLength((CFDataRef)bd);
				if (n > (CFIndex)sizeof(r->bios))
					n = sizeof(r->bios);
				memcpy(r->bios, CFDataGetBytePtr((CFDataRef)bd), (size_t)n);
				r->bios_n = (int)n;
			} else {
				r->bios_n = 0;
			}
		}

		CFRelease(s);
	}
	{
		MonSD sd;
		mon_sd_read(&sd);
		mon_sd_text(&sd, r->sd, sizeof(r->sd));
		r->sd_card = sd.card;
		r->tjmax = 100;                            /* Core i7-6700HQ */
	}
	{   /* lid: the power manager's own clamshell state */
		static io_object_t root;
		CFDictionaryRef p = props(&root, "IOPMrootDomain");
		if (p) {
			int c = boolean(p, "AppleClamshellState");
			r->lid = na(c) ? MON_NA : !c;
			CFRelease(p);
		}
	}
	CFDictionaryRef b = props(&batEntry, "AppleSmartBattery");
	if (b) {
		r->bat_present = boolean(b, "BatteryInstalled") == 1;
		r->bat_design = num(b, "DesignCapacity");
		r->bat_max = num(b, "MaxCapacity");
		r->bat_cycles = num(b, "CycleCount");
		r->bat_temp_c100 = num(b, "Temperature");
		r->bat_mv = num(b, "Voltage");
		r->bat_ma = snum(b, "Amperage");
		r->bat_cur = num(b, "CurrentCapacity");
		r->bat_charging = boolean(b, "IsCharging");
		r->bat_ac = boolean(b, "ExternalConnected");
		r->bat_full = boolean(b, "FullyCharged");
		r->bat_time = num(b, "TimeRemaining");
		str(get(b, "Manufacturer"), r->bat_maker, sizeof(r->bat_maker));
		str(get(b, "DeviceName"), r->bat_name, sizeof(r->bat_name));
		/* macOS 11+: MaxCapacity / CurrentCapacity are percentages; the mAh are the AppleRaw ones */
		r->bat_raw_cur = num(b, "AppleRawCurrentCapacity");
		r->bat_raw_max = num(b, "AppleRawMaxCapacity");
		r->bat_nominal = num(b, "NominalChargeCapacity");
		r->bat_mfg_date = num(b, "ManufactureDate");
		if (!str(get(b, "BatterySerialNumber"), r->bat_serial, sizeof(r->bat_serial)))
			str(get(b, "Serial"), r->bat_serial, sizeof(r->bat_serial));
		CFTypeRef ad = get(b, "AdapterDetails");
		if (ad && CFGetTypeID(ad) == CFDictionaryGetTypeID()) {
			r->bat_adapter_w = num((CFDictionaryRef)ad, "Watts");
			/* 2.7.8: VirtualSMC's SMCBatteryManager answers the SMC adapter key (ACID) with a fixed stand-in -
			   60 W, family 0xBA, serial 0x453CBE - because ACPI only says "plugged in". Not the real adapter. */
			if (num((CFDictionaryRef)ad, "FamilyCode") == 186 && num((CFDictionaryRef)ad, "SerialNumber") == 4537534)
				r->bat_adapter_w = -2;
		}
		CFTypeRef bdat = get(b, "BatteryData");
		CFTypeRef cv = (bdat && CFGetTypeID(bdat) == CFDictionaryGetTypeID()) ? get((CFDictionaryRef)bdat, "CellVoltage") : 0;
		if (cv && CFGetTypeID(cv) == CFArrayGetTypeID()) {
			CFIndex n = CFArrayGetCount((CFArrayRef)cv);
			r->bat_ncell = 0;
			for (CFIndex i = 0; i < n && i < 4; i++) {
				CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)cv, i);
				int mv = 0;
				if (e && CFGetTypeID(e) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)e, kCFNumberSInt32Type, &mv) && mv > 0)
					r->bat_cell_mv[r->bat_ncell++] = mv;
			}
		}
		if (!na(r->bat_raw_max) && r->bat_raw_max > 0 && !na(r->bat_raw_cur)) {   /* everything else works in mAh */
			r->bat_max = r->bat_raw_max;
			r->bat_cur = r->bat_raw_cur;
		}
		CFRelease(b);
	}
	/* built-in panel: IOGraphics' AppleBacklightDisplay, whose "brightness" parameter ACPIBacklight.kext (EFI) handles
	   through LCD._BCM -> EC BLVL; the Fn keys change it too (EC -> _Q8E/_Q8F -> notify 0x86/0x87 -> ACPIBacklight) */
	float dsv = -1.0f;
	dsVerify();
	io_object_t lcd = 0;
	int dsOk = dsReady(), dsRc = dsOk ? dsGet(dsDisp, &dsv) : 0;
	CFDictionaryRef d = (dsOk && dsRc == 0 && dsv >= 0.0f && dsv <= 1.0f) ? 0
		: props(&lcd, "AppleBacklightDisplay");        /* bri1 */
	briNote("read", (dsv >= 0.0f && dsv <= 1.0f) ? 0 : d ? 1 : 2, dsRc);
	if (lcd) IOObjectRelease(lcd);
	if (dsv >= 0.0f && dsv <= 1.0f)
		r->bright = (int)(dsv * 100.0f + 0.5f);
	if (d) {
		CFTypeRef p = get(d, "IODisplayParameters");
		CFTypeRef br = (p && CFGetTypeID(p) == CFDictionaryGetTypeID()) ? get((CFDictionaryRef)p, "brightness") : 0;
		if (br && CFGetTypeID(br) == CFDictionaryGetTypeID())
			r->bright = mon_percent(num((CFDictionaryRef)br, "min"), num((CFDictionaryRef)br, "max"), num((CFDictionaryRef)br, "value"));
		CFRelease(d);
	}
}

/* 1.8: the things the on-screen display follows, read on their own (cheap enough for twice a second):
   panel brightness percent, radio bits (bit 0 WiFi, bit 1 Bluetooth; MON_NA without XPSSMC), AC adapter (1 / 0),
   battery charge percent */
static CFTypeRef prop1(io_object_t e, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = (e && k) ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
	if (k) CFRelease(k);
	return v;
}
/* ddc1x: the built-in brightness on its own (percent), for the external screens that follow it. MON_NA with the lid
   closed: the raw parameter of a panel that is off says nothing. The same two sources as mon_read */
int mon_read_bright(void) {
	int ok = dsReady(), r = MON_NA;
	uint32_t ids[16], n = 0, i = 0;
	if (cgList && cgBuiltin) {
		if (cgList(16, ids, &n) != 0)
			return MON_NA;
		while (i < n && i < 16 && !cgBuiltin(ids[i])) i++;
		if (i >= n || i >= 16)
			return MON_NA;
	}
	float v = -1.0f;
	if (ok && dsGet(dsDisp, &v) == 0 && v >= 0.0f && v <= 1.0f)
		return (int)(v * 100.0f + 0.5f);
	io_object_t e = 0;
	CFTypeRef p = prop1(service(&e, "AppleBacklightDisplay"), "IODisplayParameters");
	if (e) IOObjectRelease(e);
	if (!p)
		return MON_NA;
	CFTypeRef br = CFGetTypeID(p) == CFDictionaryGetTypeID() ? get((CFDictionaryRef)p, "brightness") : 0;
	if (br && CFGetTypeID(br) == CFDictionaryGetTypeID())
		r = mon_percent(num((CFDictionaryRef)br, "min"), num((CFDictionaryRef)br, "max"), num((CFDictionaryRef)br, "value"));
	CFRelease(p);
	return r;
}
/* a service that is not there (other laptops: no XPSSMC) is looked up again only every 20th call */
static io_object_t lazy(io_object_t *cache, const char *cls, int *skip) {
	if (*cache)
		return *cache;
	if (*skip > 0) {
		(*skip)--;
		return 0;
	}
	if (!service(cache, cls))
		*skip = 20;
	return *cache;
}
void mon_read_quick(int *bright, int *radios, int *ac, int *charge) {
	static int skipS, skipB;
	/* XPS 2.7.4: the display's brightness is not read here any more - macOS shows its own panel for it, and nothing
	   of ours follows or touches it (owner) */
	*bright = *radios = *ac = *charge = MON_NA;
	io_object_t s = lazy(&smcEntry, "XPSSMC", &skipS);
	CFTypeRef w = prop1(s, "wlan-radio"), b = prop1(s, "bt-radio");
	if (w && b && CFGetTypeID(w) == CFBooleanGetTypeID() && CFGetTypeID(b) == CFBooleanGetTypeID())
		*radios = (CFBooleanGetValue((CFBooleanRef)w) ? 1 : 0) | (CFBooleanGetValue((CFBooleanRef)b) ? 2 : 0);
	if (w) CFRelease(w);
	if (b) CFRelease(b);
	io_object_t bat = lazy(&batEntry, "AppleSmartBattery", &skipB);
	CFTypeRef x = prop1(bat, "ExternalConnected");
	if (x && CFGetTypeID(x) == CFBooleanGetTypeID())
		*ac = CFBooleanGetValue((CFBooleanRef)x) ? 1 : 0;
	if (x) CFRelease(x);
	CFTypeRef c = prop1(bat, "CurrentCapacity"), m = prop1(bat, "MaxCapacity");
	long long cv = 0, mv = 0;
	if (c && m && CFGetTypeID(c) == CFNumberGetTypeID() && CFGetTypeID(m) == CFNumberGetTypeID() &&
		CFNumberGetValue((CFNumberRef)c, kCFNumberSInt64Type, &cv) && CFNumberGetValue((CFNumberRef)m, kCFNumberSInt64Type, &mv) && mv > 0)
		*charge = (int)((cv * 100 + mv / 2) / mv);
	if (c) CFRelease(c);
	if (m) CFRelease(m);
}

int mon_read_drain(int *mah, int *mv, int *pct) {   /* drain1 */
	static int skip;
	io_object_t b = lazy(&batEntry, "AppleSmartBattery", &skip);
	CFTypeRef x = prop1(b, "ExternalConnected");
	int ac = !x || CFGetTypeID(x) != CFBooleanGetTypeID() || CFBooleanGetValue((CFBooleanRef)x);
	if (x) CFRelease(x);
	if (ac) return 0;
	static const char *k[3] = {"AppleRawCurrentCapacity", "Voltage", "MaxCapacity"};
	int v[3] = {0, 0, 0};
	for (int i = 0; i < 3; i++) {
		CFTypeRef c = prop1(b, k[i]);
		long long n = 0;
		if (c && CFGetTypeID(c) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)c, kCFNumberSInt64Type, &n) && n > 0 && n < 100000)
			v[i] = (int)n;
		if (c) CFRelease(c);
	}
	*mah = v[0]; *mv = v[1];
	*pct = v[2] ? (v[0] * 100 + v[2] / 2) / v[2] : 0;
	return v[0] && v[1] && v[2];
}
static int set(const char *key, CFTypeRef value) {
	io_object_t e = service(&smcEntry, "XPSSMC");
	if (!e || !value)
		return -1;
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	if (!k)
		return -1;
	int kr = IORegistryEntrySetCFProperty(e, k, value);
	CFRelease(k);
	return kr;
}

int mon_set_fan(int level) {
	int v = level < 0 ? 0 : level > 4 ? 4 : level;
	CFNumberRef n = CFNumberCreate(0, kCFNumberSInt32Type, &v);
	if (!n)
		return -1;
	int kr = set("fan-menu-level", n);
	CFRelease(n);
	return kr;
}

int mon_set_radio(int dev, int action) {
	static const char key[2][2][20] = {{"wlan-radio", "wlan-radio-cycle"}, {"bt-radio", "bt-radio-cycle"}};
	if (dev < 0 || dev > 1)
		return -1;
	if (action == MON_RADIO_RESTART)
		return set(key[dev][1], kCFBooleanTrue);
	return set(key[dev][0], action == MON_RADIO_ON ? kCFBooleanTrue : kCFBooleanFalse);
}

/* the same call System Preferences > Displays makes (IOGraphicsLib); no privileges needed */
int mon_set_brightness(int percent) {
	if (percent < 0) percent = 0;
	if (percent > 100) percent = 100;
	dsVerify();
	int ds = dsReady();
	if (ds && dsAt <= 0) {                         /* bri3: where a drag starts */
		float v = -1.0f;
		dsRaw = dsGet(dsDisp, &v) == 0 && v >= 0.0f && v <= 1.0f ? lcdRaw() : -1;
		dsFrom = (int)(v * 100.0f + 0.5f);
	}
	if (ds && dsSet(dsDisp, (float)percent / 100.0f) == 0) {   /* bri1: macOS's own sliders follow */
		dsTo = percent;
		dsAt = CFAbsoluteTimeGetCurrent();
		dsCheckSoon();
		briNote("set", 0, 0);
		return 0;
	}
	io_object_t e = 0;
	CFStringRef k = CFStringCreateWithCString(0, "brightness", kCFStringEncodingUTF8);
	int kr = -1;
	if (service(&e, "AppleBacklightDisplay") && k)
		kr = IODisplaySetFloatParameter(e, 0, k, (float)percent / 100.0f);
	briNote("set", e ? 1 : 2, kr);
	if (e) IOObjectRelease(e);
	if (k) CFRelease(k);
	return kr;
}

/* org.xpssmc.monitor: written by the app and the pane, re-applied by the app at login */
void mon_pref_set_int(const char *key, int v) {
	CFNumberRef n = CFNumberCreate(0, kCFNumberSInt32Type, &v);
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef app = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	if (n && k && app) {
		CFPreferencesSetAppValue(k, n, app);
		CFPreferencesAppSynchronize(app);
	}
	if (n) CFRelease(n);
	if (k) CFRelease(k);
	if (app) CFRelease(app);
}

int mon_pref_get_int(const char *key, int lo, int hi, int def) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef app = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	mon_pref_sync_once(app);                       /* prefs1: once a second at most (cfprefsd load); the pane shares these */
	CFTypeRef v = (k && app) ? CFPreferencesCopyAppValue(k, app) : 0;
	int x = def;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &x) || x < lo ||
		x > hi)
		x = def;
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (app) CFRelease(app);
	return x;
}

/* readings7f (from AspireSMC): one sync a second at most; string preferences */
void mon_pref_sync_once(CFStringRef app) {
	static long at = -1;
	long now = time(0);
	if (!app || at == now)
		return;
	at = now;
	CFPreferencesAppSynchronize(app);
}
void mon_pref_set_str(const char *key, const char *v) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef app = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	CFStringRef s = v && v[0] ? CFStringCreateWithCString(0, v, kCFStringEncodingUTF8) : 0;
	if (k && app) {
		CFPreferencesSetAppValue(k, s, app);           /* 0 removes the key */
		CFPreferencesAppSynchronize(app);
	}
	if (s) CFRelease(s);
	if (k) CFRelease(k);
	if (app) CFRelease(app);
}
int mon_pref_get_str(const char *key, char *out, int n) {
	if (!out || n < 1)
		return -1;
	out[0] = 0;
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef app = CFStringCreateWithCString(0, "org.xpssmc.monitor", kCFStringEncodingUTF8);
	mon_pref_sync_once(app);
	CFTypeRef v = (k && app) ? CFPreferencesCopyAppValue(k, app) : 0;
	int ok = v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)v, out, n, kCFStringEncodingUTF8);
	if (!ok)
		out[0] = 0;
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (app) CFRelease(app);
	return ok && out[0] ? 0 : -1;
}

void mon_save_fan_pref(int level) { mon_pref_set_int("FanFloorLevel", level); }

int mon_set_led_gpio(int code) {
	int v = (code == 0xFF || !(code & ~0x83)) ? code : 0xFF;
	CFNumberRef n = CFNumberCreate(0, kCFNumberSInt32Type, &v);
	if (!n)
		return -1;
	int kr = set("wlan-led-user", n);
	CFRelease(n);
	return kr;
}

/* the keyboard driver's own setProperties (command gate): which lock lights may light; the lock state is unchanged */
int mon_set_kbd_leds(int mask) {
	io_object_t e = service(&kbdEntry, "ApplePS2Keyboard");
	int v = mask & MON_KBD_ALL;
	CFNumberRef n = CFNumberCreate(0, kCFNumberSInt32Type, &v);
	CFStringRef k = CFStringCreateWithCString(0, "LEDMask", kCFStringEncodingUTF8);
	int kr = (e && n && k) ? IORegistryEntrySetCFProperty(e, k, n) : -1;
	if (n) CFRelease(n);
	if (k) CFRelease(k);
	if (kr == 0)
		mon_pref_set_int("KbdLedMask", v);         /* the menu bar app re-applies it at login */
	return kr;
}

/* "All Lights Off": the WiFi light to Always Off and every keyboard light off, the old settings kept in the
   preferences (LightsOffLed / LightsOffKbd) for "Lights Back On". Returns the first failure, 0 = ok. */
int mon_lights_off(int off) {
	MonReadings r;
	mon_read(&r);
	int kr = 0, k2 = 0;
	if (off) {
		if (r.led_mode != MON_NA && r.led_mode != MON_LED_OFF)
			mon_pref_set_int("LightsOffLed", r.led_mode);
		if (r.kbd_leds != MON_NA && r.kbd_leds != 0)
			mon_pref_set_int("LightsOffKbd", r.kbd_leds);
		if (r.led_mode != MON_NA && (kr = mon_set_led(MON_LED_OFF)) == 0)
			mon_pref_set_int("WlanLedMode", MON_LED_OFF);
		if (r.kbd_leds != MON_NA)
			k2 = mon_set_kbd_leds(0);
	} else {
		int m = mon_pref_get_int("LightsOffLed", MON_LED_AUTO, MON_LED_ON, MON_LED_AUTO);
		int b = mon_pref_get_int("LightsOffKbd", 1, MON_KBD_ALL, MON_KBD_ALL);
		if (r.led_mode != MON_NA && (kr = mon_set_led(m)) == 0)
			mon_pref_set_int("WlanLedMode", m);
		if (r.kbd_leds != MON_NA)
			k2 = mon_set_kbd_leds(b);
	}
	if (r.led_mode == MON_NA && r.kbd_leds == MON_NA)
		return -1;
	return kr ? kr : k2;
}

int mon_set_led(int mode) {
	int v = mode < MON_LED_AUTO || mode > MON_LED_OFF ? MON_LED_AUTO : mode;
	CFNumberRef n = CFNumberCreate(0, kCFNumberSInt32Type, &v);
	if (!n)
		return -1;
	int kr = set("wlan-led-mode", n);
	CFRelease(n);
	return kr;
}

/* CFString or CFData (AppleEFINVRAM gives unknown variables as data) -> C string */
static void text(CFTypeRef v, char *out, size_t n) {
	out[0] = 0;
	if (!v || !n)
		return;
	if (CFGetTypeID(v) == CFStringGetTypeID()) {
		str(v, out, n);
	} else if (CFGetTypeID(v) == CFDataGetTypeID()) {
		const uint8_t *p = CFDataGetBytePtr((CFDataRef)v);
		CFIndex len = CFDataGetLength((CFDataRef)v), i = 0;
		for (; i < len && (size_t)i + 1 < n && p[i] >= 0x20 && p[i] < 0x7F; i++)
			out[i] = (char)p[i];
		out[i] = 0;
	}
}

static void nvram(io_object_t opts, const char *key, char *out, size_t n) {
	out[0] = 0;
	CFStringRef k = opts ? CFStringCreateWithCString(0, key, kCFStringEncodingUTF8) : 0;
	if (!k)
		return;
	CFTypeRef v = IORegistryEntryCreateCFProperty(opts, k, 0, 0);
	CFRelease(k);
	text(v, out, n);
	if (v) CFRelease(v);
}

/* a string sysctl (its length includes the NUL); too long for out: empty */
static void sysctlStr(const char *name, char *out, size_t n) {
	/* shots1: sysctl gives nothing at all (ENOMEM) when the value is longer than the buffer: read it into 1024 bytes
	   (xnu's longest boot line) and cut it to fit */
	char t[1024];
	size_t len = sizeof(t) - 1;
	out[0] = 0;
	if (sysctlbyname(name, t, &len, 0, 0) != 0)
		return;
	t[len < sizeof(t) ? len : sizeof(t) - 1] = 0;
	snprintf(out, n, "%s", t);
}

static void sysPlist(const char *key, char *out, size_t n) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef f = CFStringCreateWithCString(0, "/System/Library/CoreServices/SystemVersion", kCFStringEncodingUTF8);
	CFTypeRef v = (k && f) ? CFPreferencesCopyAppValue(k, f) : 0;     /* an absolute path is a valid preferences domain */
	if (!str(v, out, n))
		out[0] = 0;
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (f) CFRelease(f);
}

/* little-endian number from a CFData property (vendor-id etc.), or 0 */
static uint32_t dataNum(io_object_t e, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
	uint32_t x = 0;
	if (k) CFRelease(k);
	if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
		const uint8_t *p = CFDataGetBytePtr((CFDataRef)v);
		CFIndex len = CFDataGetLength((CFDataRef)v);
		for (CFIndex i = len < 4 ? len : 4; i > 0; i--)
			x = (x << 8) | p[i - 1];
	}
	if (v) CFRelease(v);
	return x;
}

/* 15 Nov: the PCI ids say which laptop this is (host bridge subsystem) and what the display controller is */
static void pciInfo(MonSysInfo *s, uint32_t *hb, uint32_t *gv, int *mv) {
	io_object_t it = 0, e;
	*hb = 0; *gv = 0; *mv = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOPCIDevice"), &it) != 0 || !it)
		return;
	while ((e = IOIteratorNext(it)) != 0) {
		uint32_t ven = dataNum(e, "vendor-id") & 0xFFFF, dev = dataNum(e, "device-id") & 0xFFFF;
		uint32_t cls = dataNum(e, "class-code") >> 8;
		if (cls == 0x0600 && !s->hb_sub)                         /* 2.8.3: any PC's host bridge - the pane's model picture */
			s->hb_sub = ((dataNum(e, "subsystem-vendor-id") & 0xFFFF) << 16) | (dataNum(e, "subsystem-id") & 0xFFFF);
		if (ven == 0x8086 && (dev == 0x2a00 || dev == 0x2a40) && !*hb) {
			*mv = dev == 0x2a40;
			*hb = ((dataNum(e, "subsystem-vendor-id") & 0xFFFF) << 16) | (dataNum(e, "subsystem-id") & 0xFFFF);
		}
		if (cls == 0x0300 && (!*gv || ven != 0x8086)) {          /* the discrete GPU wins over the Intel one */
			*gv = ven;
			char m[48];
			CFStringRef k = CFStringCreateWithCString(0, "model", kCFStringEncodingUTF8);
			CFTypeRef v = k ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
			if (k) CFRelease(k);
			text(v, m, sizeof(m));
			if (v) CFRelease(v);
			const char *t = m;
			if (!strncmp(t, "NVIDIA ", 7)) t += 7;               /* "NVIDIA GeForce 8600M GS" -> "GeForce 8600M GS" */
			if (!strncmp(t, "ATI ", 4)) t += 4;
			if (!strncmp(t, "Intel ", 6)) t += 6;
			{   /* video memory: "VRAM,totalsize" (bytes, data) or "VRAM,totalMB" */
				uint32_t vb = dataNum(e, "VRAM,totalsize"), vm = dataNum(e, "VRAM,totalMB");
				if (vb >= (1u << 20)) s->vram_mb = (int)(vb >> 20);
				else if (vm) s->vram_mb = (int)vm;
			}
			if (t[0]) snprintf(s->gpu, sizeof(s->gpu), "%s", t);
			else snprintf(s->gpu, sizeof(s->gpu), "%s", ven == 0x10de ? "NVIDIA" : ven == 0x1002 ? "ATI Radeon" :
						  dev == 0x2a02 ? "GMA X3100" : dev == 0x2a42 ? "GMA 4500MHD" : "");
		}
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
}

void mon_sysinfo(MonSysInfo *s) {
	char tmp[96];
	uint32_t hb, gv;
	int mv;
	s->os_ver[0] = s->os_build[0] = s->model[0] = s->oc[0] = s->cfg[0] = s->smc[0] = 0;
	s->lap[0] = s->cpu[0] = s->gpu[0] = 0;
	s->kernel[0] = s->bootargs[0] = s->cpusig[0] = 0;
	s->vram_mb = s->ncpu = s->l2_kb = s->fsb_mhz = s->microcode = s->l3_kb = s->cores = 0;
	s->mem_bytes = 0;
	s->hb_sub = 0;
	sysctlStr("machdep.cpu.brand_string", tmp, sizeof(tmp));
	mon_cpu_short(tmp, s->cpu, sizeof(s->cpu));
	pciInfo(s, &hb, &gv, &mv);
	sysPlist("ProductVersion", s->os_ver, sizeof(s->os_ver));
	sysPlist("ProductBuildVersion", s->os_build, sizeof(s->os_build));
	if (!s->os_build[0])
		sysctlStr("kern.osversion", s->os_build, sizeof(s->os_build));
	sysctlStr("hw.model", s->model, sizeof(s->model));
	{   /* 1.8: kernel, boot arguments, CPU signature, cache, bus, memory */
		char rel[24], mach[16];
		int fam = 0, mod = 0, step = 0, mc = 0, n = 0;
		long long v = 0;
		size_t len;
		sysctlStr("kern.osrelease", rel, sizeof(rel));
		sysctlStr("hw.machine", mach, sizeof(mach));
		snprintf(s->kernel, sizeof(s->kernel), "Darwin %s %s", rel, mach);
		sysctlStr("kern.bootargs", s->bootargs, sizeof(s->bootargs));
		len = sizeof(fam); sysctlbyname("machdep.cpu.family", &fam, &len, 0, 0);
		len = sizeof(mod); sysctlbyname("machdep.cpu.model", &mod, &len, 0, 0);
		len = sizeof(step); sysctlbyname("machdep.cpu.stepping", &step, &len, 0, 0);
		len = sizeof(mc); sysctlbyname("machdep.cpu.microcode_version", &mc, &len, 0, 0);
		snprintf(s->cpusig, sizeof(s->cpusig), "Family %d" " \xC2\xB7 " "model %d" " \xC2\xB7 " "stepping %d", fam, mod, step);
		s->microcode = mc;
		len = sizeof(n); s->ncpu = sysctlbyname("hw.ncpu", &n, &len, 0, 0) == 0 ? n : 0;
		len = sizeof(v); v = 0; s->l2_kb = sysctlbyname("hw.l2cachesize", &v, &len, 0, 0) == 0 ? (int)(v >> 10) : 0;
		len = sizeof(v); v = 0; s->l3_kb = sysctlbyname("hw.l3cachesize", &v, &len, 0, 0) == 0 ? (int)(v >> 10) : 0;
		len = sizeof(n); n = 0; s->cores = sysctlbyname("hw.physicalcpu", &n, &len, 0, 0) == 0 ? n : 0;
		len = sizeof(v); v = 0; s->fsb_mhz = sysctlbyname("hw.busfrequency", &v, &len, 0, 0) == 0 ? (int)((v + 500000) / 1000000) : 0;
		len = sizeof(v); v = 0; s->mem_bytes = sysctlbyname("hw.memsize", &v, &len, 0, 0) == 0 ? v : 0;
	}
	/* the EFI's own variables (Apple GUID: 10.5 - 10.7's AppleEFINVRAM shows no other namespace), then OpenCore's */
	io_object_t o = IORegistryEntryFromPath(0, "IODeviceTree:/options");
	nvram(o, "xpssmc-opencore", s->oc, sizeof(s->oc));
	if (!s->oc[0])
		nvram(o, "4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102:opencore-version", s->oc, sizeof(s->oc));
	nvram(o, "xpssmc-config", s->cfg, sizeof(s->cfg));
	nvram(o, "xpssmc-model", s->lap, sizeof(s->lap));     /* install-efi's laptop profile */
	if (!s->lap[0])
		snprintf(s->lap, sizeof(s->lap), "%s", mon_lap_detect(hb, gv, mv));
	if (o)
		IOObjectRelease(o);
	CFDictionaryRef d = props(&smcEntry, "XPSSMC");
	s->smc_loaded = d != 0;
	if (d) {
		str(get(d, "xpssmc-version"), tmp, sizeof(tmp));
		snprintf(s->smc, sizeof(s->smc), "%s", tmp);
		CFRelease(d);
	}
}

/* 1.8: VoodooHDA's per-device sound treatment has no Info.plist defaults for "Enhance stereo" / "Stereo base" and
   forgets them at every start; the owner's defaults are sent the way its preference pane does (user client method 0,
   action 0x60 = set math: byte 1 device tab, byte 2 bit 0 SSE2 / bit 1 enhance stereo, byte 3 noise | base << 4).
   Device tabs on the 5920G: 0 speakers, 1 S/PDIF, 2 HDMI, 3 microphone, 4 line-in. Outputs: SSE2 + enhance stereo,
   noise reduction 8, base 7 (centre). Inputs: SSE2 only, noise reduction 4 (it works by dropping low bits: more than
   that roughens speech). Returns 0 when every call was accepted, -1 when VoodooHDA is not loaded. */
extern kern_return_t IOServiceClose(uint32_t connect);
int mon_vhda_defaults(void) {
	io_object_t s = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("VoodooHDADevice"));
	uint32_t c = 0;
	int kr = 0;
	if (!s)
		return -1;
	if (IOServiceOpen(s, mach_task_self_, 0, &c) != 0 || !c) {
		IOObjectRelease(s);
		return -2;
	}
	for (int ch = 0; ch < 5; ch++) {
		uint8_t in[4] = {0x60, (uint8_t)ch, (uint8_t)(ch < 3 ? 3 : 1), (uint8_t)((ch < 3 ? 8 : 4) | (7 << 4))}, out[8];
		size_t n = 4;
		int r = IOConnectCallStructMethod(c, 0, in, 4, out, &n);
		if (r && !kr)
			kr = r;
	}
	IOServiceClose(c);
	IOObjectRelease(s);
	return kr;
}

/* ---- XPS 9550: the RTS525A reader ---- */
static uint32_t dataU32(CFTypeRef v) {
	uint32_t x = 0;
	if (v && CFGetTypeID(v) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)v) >= 2) {
		const uint8_t *b = CFDataGetBytePtr((CFDataRef)v);
		x = b[0] | (b[1] << 8);
	} else if (v && CFGetTypeID(v) == CFNumberGetTypeID())
		CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &x);
	return x;
}
static int numOf(CFTypeRef v, long long *out) {
	return v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, out);
}
static int boolOf(CFTypeRef v) {
	if (!v) return MON_NA;
	if (CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
	long long x;
	return numOf(v, &x) ? x != 0 : MON_NA;
}
void mon_sd_read(MonSD *s) {
	memset(s, 0, sizeof(*s));
	s->card = s->speed_mode = s->init_fail = MON_NA;
	s->ejectable = s->iommu = s->xps_fails = MON_NA;
	io_object_t it = 0, e, nub = 0;
	if (IOServiceGetMatchingServices(0, IOServiceMatching("IOPCIDevice"), &it) != 0)
		return;
	while (!nub && (e = IOIteratorNext(it))) {
		CFTypeRef ven = prop1(e, "vendor-id"), dev = prop1(e, "device-id");
		if (dataU32(ven) == 0x10ec && dataU32(dev) == 0x525a)
			nub = e;
		else
			IOObjectRelease(e);
		if (ven) CFRelease(ven);
		if (dev) CFRelease(dev);
	}
	IOObjectRelease(it);
	if (!nub)
		return;
	s->found = 1;
	long long x;
	CFTypeRef v = prop1(nub, "IOPCIExpressLinkStatus");
	if (numOf(v, &x)) {
		s->link_speed = (int)(x & 0xF);
		s->link_width = (int)((x >> 4) & 0x3F);
		s->link_up = x & 0xF ? 1 : 0;                  /* an endpoint has no DLLLA bit: ask its root port (RP02) */
	}
	if (v) CFRelease(v);
	{
		io_object_t par = 0;
		if (IORegistryEntryGetParentEntry(nub, "IOService", &par) == 0 && par) {
			CFTypeRef pv = prop1(par, "IOPCIExpressLinkStatus");
			if (numOf(pv, &x))
				s->link_up = (x & 0x2000) ? 1 : 0;
			if (pv) CFRelease(pv);
			IOObjectRelease(par);
		}
	}
	v = prop1(nub, "IOPCIEjectable");
	s->ejectable = boolOf(v);
	if (v) CFRelease(v);
	v = prop1(nub, "iommu-parent");
	s->iommu = v != 0;
	if (v) CFRelease(v);
	v = prop1(nub, "xps-card");                        /* RealtekCardReader 0.9.43 */
	str(v, s->xps_card, sizeof(s->xps_card));
	if (v) CFRelease(v);
	v = prop1(nub, "xps-mps");
	str(v, s->xps_mps, sizeof(s->xps_mps));
	if (v) CFRelease(v);
	v = prop1(nub, "xps-card-failures");
	if (numOf(v, &x)) s->xps_fails = (int)x;
	if (v) CFRelease(v);
	if (IORegistryEntryCreateIterator(nub, "IOService", 1 /* recursively */, &it) == 0) {
		while ((e = IOIteratorNext(it))) {
			char cls[128] = "";
			IOObjectGetClass(e, cls);
			if (!s->driver[0] && strstr(cls, "Realtek") && strstr(cls, "Controller")) {
				snprintf(s->driver, sizeof(s->driver), "%s", cls);
				CFTypeRef m = prop1(e, "RTSX DMA Mapper");
				str(m, s->mapper, sizeof(s->mapper));
				if (m) CFRelease(m);
			}
			CFTypeRef p = prop1(e, "Card Present");
			if (p) {
				s->card = boolOf(p);
				CFRelease(p);
			}
			p = prop1(e, "Card Speed Mode");
			if (numOf(p, &x)) s->speed_mode = (int)x;
			if (p) CFRelease(p);
			p = prop1(e, "Card Init Failures");
			if (numOf(p, &x)) s->init_fail = (int)x;
			if (p) CFRelease(p);
			if (!strcmp(cls, "IOMedia") && !s->media_bytes) {
				CFTypeRef w = prop1(e, "Whole"), sz = prop1(e, "Size"), bn = prop1(e, "BSD Name");
				if (boolOf(w) == 1 && numOf(sz, &x)) {
					s->media_bytes = x;
					str(bn, s->media, sizeof(s->media));
				}
				if (w) CFRelease(w);
				if (sz) CFRelease(sz);
				if (bn) CFRelease(bn);
			}
			IOObjectRelease(e);
		}
		IOObjectRelease(it);
	}
	if (s->driver[0] && na(s->card))
		s->card = 0;
	IOObjectRelease(nub);
}

/* XPS: a command for XPSSMC 1.2.0 ("refresh", "tb-force-power-on", "tb-force-power-off", "tb-rescan"); 0 = accepted */
int mon_xpssmc_command(const char *cmd) {
	CFStringRef v = CFStringCreateWithCString(0, cmd, kCFStringEncodingUTF8);
	int r = set("xpssmc-command", v);
	if (v) CFRelease(v);
	return r;
}

/* ---- drv1 (17 Dec 2026): the pane's driver settings ("Drv:<class>" = "key<TAB>value" lines, value = kind + text:
   n 32-bit, l 64-bit, b bool, s string; class list "DrvList" = "A,B,"), set again at login and after wake. */
static int drvKvGet(const char *pref, const char *key) {          /* 0 = the key is in the list */
	char buf[4096];
	size_t kl = strlen(key);
	if (mon_pref_get_str(pref, buf, sizeof buf))
		return -1;
	for (char *p = buf; *p;) {
		char *e = strchr(p, '\n');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		if (l > kl && !strncmp(p, key, kl) && p[kl] == '\t')
			return 0;
		p += l + (e ? 1 : 0);
	}
	return -1;
}
static void drvKvDrop(const char *pref, const char *key) {
	char buf[4096], nb[4096];
	size_t kl = strlen(key), o = 0;
	if (mon_pref_get_str(pref, buf, sizeof buf))
		return;
	for (char *p = buf; *p;) {
		char *e = strchr(p, '\n');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		if (!(l > kl && !strncmp(p, key, kl) && p[kl] == '\t') && l && o + l + 2 < sizeof nb) {
			memcpy(nb + o, p, l);
			o += l;
			nb[o++] = '\n';
		}
		p += l + (e ? 1 : 0);
	}
	nb[o] = 0;
	mon_pref_set_str(pref, nb);
}
static long long drvNum(const char *s) {
	long long v = 0;
	int neg = *s == '-';
	for (s += neg; *s >= '0' && *s <= '9'; s++)
		v = v * 10 + (*s - '0');
	return neg ? -v : v;
}
static int drvSetOne(io_object_t e, const char *key, int kind, long long v, const char *s);
static int drvSet(const char *cls, const char *key, int kind, long long v, const char *s) {
	/* inp1: every live driver of the class (after a wake VoodooI2CHID can leave a parked instance beside the new one) */
	io_object_t it = 0, e;
	int ok = -1;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching(cls), &it) != 0 || !it)
		return -1;
	while ((e = IOIteratorNext(it)) != 0) {
		if (drvSetOne(e, key, kind, v, s) == 0) ok = 0;
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
	return ok;
}
static int drvSetOne(io_object_t e, const char *key, int kind, long long v, const char *s) {
	CFTypeRef val = 0;
	if (kind == 'b')
		val = CFRetain(v ? kCFBooleanTrue : kCFBooleanFalse);
	else if (kind == 's')
		val = CFStringCreateWithCString(0, s ? s : "", kCFStringEncodingUTF8);
	else if (kind == 'l')
		val = CFNumberCreate(0, 4 /* kCFNumberSInt64Type */, &v);
	else {
		int32_t x = (int32_t)v;
		val = CFNumberCreate(0, 3 /* kCFNumberSInt32Type */, &x);
	}
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	int kr = (k && val) ? IORegistryEntrySetCFProperty(e, k, val) : -1;
	if (kr == 0 && !strcmp(key, "Resolution")) {   /* the pointer reads its speed when it is reset */
		CFStringRef r = CFStringCreateWithCString(0, "HIDResetPointer", kCFStringEncodingUTF8);
		if (r) { IORegistryEntrySetCFProperty(e, r, kCFBooleanTrue); CFRelease(r); }
	}
	if (k) CFRelease(k);
	if (val) CFRelease(val);
	return kr;
}
static int drvOneShot(const char *key) { return !strcmp(key, "ExtButtonLog") || !strcmp(key, "LogScanCodes"); }
int mon_drv_reapply(int *keylog_off) {
	char list[512], pk[96], buf[4096];
	int n = 0;
	if (keylog_off) *keylog_off = 0;
	{   /* a keyboard driver left logging key codes writes passwords to the system log: always off (Acer 1529v) */
		io_object_t e = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("ApplePS2Keyboard"));
		if (e) {
			CFMutableDictionaryRef d = 0;
			long long x = 0;
			if (IORegistryEntryCreateCFProperties(e, &d, 0, 0) == 0 && d) {
				CFTypeRef p = get(d, "LogScanCodes");
				if (p && CFGetTypeID(p) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)p, 4, &x);
				CFRelease(d);
			}
			IOObjectRelease(e);
			if (x != 0 && drvSet("ApplePS2Keyboard", "LogScanCodes", 'n', 0, 0) == 0 && keylog_off) *keylog_off = 1;
		}
	}
	if (mon_pref_get_str("DrvList", list, sizeof list))
		return 0;
	for (char *c = list; *c;) {
		char *e = strchr(c, ',');
		if (e) *e = 0;
		io_object_t s = *c ? IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(c)) : 0;
		if (s) {
			IOObjectRelease(s);
			snprintf(pk, sizeof pk, "Drv:%s", c);
			if (!drvKvGet(pk, "ExtButtonLog")) drvKvDrop(pk, "ExtButtonLog");
			if (!drvKvGet(pk, "LogScanCodes")) drvKvDrop(pk, "LogScanCodes");
			if (!mon_pref_get_str(pk, buf, sizeof buf))
				for (char *p = buf; *p;) {
					char *l = strchr(p, '\n');
					if (l) *l = 0;
					char *t = strchr(p, '\t');
					if (t && t[1]) {
						*t = 0;
						int kind = t[1];
						if (!drvOneShot(p) && (kind == 's' ? drvSet(c, p, 's', 0, t + 2) : drvSet(c, p, kind, drvNum(t + 2), 0)) == 0)
							n++;
					}
					if (!l) break;
					p = l + 1;
				}
		}
		if (!e) break;
		c = e + 1;
	}
	return n;
}
