//
//  XPSSMC_dell.h - 1.3.0 (20 Nov 2026): the Dell side of XPSSMC, included once by XPSSMC.cpp.
//
//  Owner, 20 Nov,
//  "charge control options and limits for battery", "see if you can also add fan control".
//
//  1. Dell SMBIOS calls (what Linux dell-smbios-wmi + dell-laptop do): the DSDT's \_SB.AMW0.WMBA(0, 1, buffer)
//     copies a 0x2C byte calling-interface buffer {u16 class, u16 select, u32 input[4], u32 output[4], u32 argattrib,
//     u32 blength} into the BIOS SMI buffer, raises SMI 0xE0 and hands the buffer back. WQAA(0) must answer
//     "DELL WMI" first or nothing is called.
//       keyboard backlight   class 4 select 11 (input[0] 0 info, 1 state, 2 set)
//       tokens               class 0 / 1 select 0 (read / write), location + value from the SMBIOS type 0xDA table
//       battery charge       tokens 0x0346 Standard, 0x0347 ExpressCharge, 0x0341 Primarily AC, 0x0342 Adaptive,
//                            0x0343 Custom, 0x0349 / 0x034A custom start / stop (start 50-95, stop 55-100, 5 apart)
//     The 0xDA table comes from the firmware's own SMBIOS: OpenCore (UpdateSMBIOSMode Custom) leaves it under the
//     standard SMBIOS GUID and gives macOS the Mac one under EB9D2D35, so /efi/configuration-table still points at
//     Dell's. Read only, mapped for the parse and unmapped again.
//  2. The Wi-Fi key (Fn + PrtScr): the EC raises EV10 -> \_SB.HIDD.NRBT, which only notifies HIDD (INT33D5, event 8)
//     once the OS has called HDSM(1). XPSSMC calls HDSM(1), listens on HIDD, reads the event with HDEM and tells user
//     space (messageClients 0xE3FF85A1, property wifi-key-count). The menu bar app switches Wi-Fi with CoreWLAN.
//     _WAK also runs NRBT, so events from sleep until 10 s after wake are dropped (logged).
//  BIOS settings: every token of the 0xDA tables is kept (id, location, value); "bios-read" reads the settings of
//     xps_bios.h that this BIOS has (one SMI per location) into the property bios (one byte per setting: option
//     index, 0xFE unknown, 0xFF not on this BIOS); "bios-set <setting> <option>" writes that option's token. Only
//     the xps_bios.h settings can be written. Most take effect at the next start.
//  3. Fans: SMCDellSensors already turns the VirtualSMC keys F<n>Md (1 = manual) and F<n>Tg (target rpm) into Dell
//     SMM fan levels. The pane asks XPSSMC ("fan-auto", "fan-low", "fan-high"); XPSSMC writes the keys from its work
//     loop through an AppleSMC user client of its own (kernel task, so the write is allowed). Back to automatic on
//     sleep, at stop, and when the package temperature (MSR 0x1B1 against Tj max from MSR 0x1A2) reaches 90 C.
//
#ifndef XPSSMC_DELL_H
#define XPSSMC_DELL_H
#include "xps_bios.h"

static const uint32_t kXPSSMCWifiKeyMessage = 0xE3FF85A1;   // iokit_vendor_specific_msg(0x5A1)
static const uint32_t kXPSSMCKbdLightMessage = 0xE3FF85A2;  // 1.3.2: Fn + F10 changed the keyboard light (arg = level)

enum { TOK_PRI_AC = 0x0341, TOK_ADAPTIVE = 0x0342, TOK_CUSTOM = 0x0343, TOK_STANDARD = 0x0346, TOK_EXPRESS = 0x0347,
       TOK_START = 0x0349, TOK_STOP = 0x034A, TOK_KBD_AC = 0x0451 };

// battery modes in the order the pane shows them (index = charge-mode property)
static const uint16_t kBatModeTok[5] = {TOK_STANDARD, TOK_EXPRESS, TOK_PRI_AC, TOK_ADAPTIVE, TOK_CUSTOM};
static const char *const kBatModeName[5] = {"Standard", "ExpressCharge", "Primarily AC", "Adaptive", "Custom"};

static const char *l0(const char *s);

static uint64_t nsUp() {
	uint64_t ns = 0;
	absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
	return ns;
}

static uint64_t rdmsr64x(uint32_t msr) {
	uint32_t lo, hi;
	__asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
	return ((uint64_t)hi << 32) | lo;
}

// 1.4.2: the CPU's hardware P-states as macOS's X86PlatformPlugin set them (CPUFriendDataProvider's "epp" per vector).
// Read on whichever CPU the timer runs on - XCPM writes the same request to every thread. Only when CPUID says HWP is
// there (leaf 6 EAX bit 7) and IA32_PM_ENABLE bit 0 is set, so no MSR here can fault.
void XPSSMC::cpuHwp(const char *why) {
	uint32_t a, b, c, d;
	__asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(6), "c"(0));
	char res[200];
	if (!(a & (1u << 7)))
		snprintf(res, sizeof(res), "HWP: not offered by this CPU (CPUID 6 EAX %08x)", a);
	else {
		uint64_t en = rdmsr64x(0x770);
		if (!(en & 1))
			snprintf(res, sizeof(res), "HWP: offered, not enabled (BIOS Speed Shift off, or macOS without HWP)");
		else {
			uint64_t cap = rdmsr64x(0x771), rq = rdmsr64x(0x774);
			unsigned epp = (unsigned)((rq >> 24) & 0xFF);
			const char *what = epp < 0x40 ? "max performance" : epp < 0x80 ? "balanced performance" : epp < 0xC0 ? "balanced power" :
			                   "max power saving";
			snprintf(res, sizeof(res), "HWP on, EPP 0x%02x (%s); request min %u max %u desired %u; CPU highest %u guaranteed %u "
			         "efficient %u lowest %u (x100 MHz)", epp, what, (unsigned)(rq & 0xFF), (unsigned)((rq >> 8) & 0xFF),
			         (unsigned)((rq >> 16) & 0xFF), (unsigned)(cap & 0xFF), (unsigned)((cap >> 8) & 0xFF),
			         (unsigned)((cap >> 16) & 0xFF), (unsigned)((cap >> 24) & 0xFF));
			setProperty("cpu-epp", (unsigned long long)epp, 32);
		}
	}
	if (strcmp(res, hwpLast)) {
		IOLog(LOGP "CPU (%s): %s\n", why, res);
		snprintf(hwpLast, sizeof(hwpLast), "%s", res);
		setProperty("cpu-hwp", res);
	}
}

// package temperature in C (0 when the MSRs are not there)
static int packageTemp() {
	uint64_t tt = rdmsr64x(0x1A2), st = rdmsr64x(0x1B1);
	int tj = (int)((tt >> 16) & 0xFF);
	if (tj < 80 || tj > 120)
		tj = 100;
	if (!(st & (1ULL << 31)))                      // reading not valid
		return 0;
	return tj - (int)((st >> 16) & 0x7F);
}

static IOACPIPlatformDevice *acpiPath(const char *path) {
	IORegistryEntry *e = IORegistryEntry::fromPath(path);
	IOACPIPlatformDevice *a = OSDynamicCast(IOACPIPlatformDevice, e);
	if (!a && e)
		e->release();
	return a;                                      // retained by fromPath
}

// 1.3.5: AppleACPIPlatform's evaluateObject () takes names relative to the device only: every absolute name
// ("\\_SB.TBFP", "\\MDCN", "\\_SB.PCI0.LPCB.PS2K.RMCF") came back 0xe00002c2 (20 Nov 16:43 / 16:50 logs). So find
// the device by its ACPI path in the IOACPIPlane ("\\_SB.PCI0.LPCB.PS2K", unit addresses ignored) and evaluate the
// last name on it. Retained; nullptr if any segment is missing.
static bool acpiNameEq(const char *a, const char *b) {           // "PCI0" == "PCI0", "_SB" == "_SB_"
	size_t la = 0, lb = 0;
	while (a[la] && a[la] != '@' && la < 4)
		la++;
	while (lb < 4 && b[lb])
		lb++;
	while (la > 1 && a[la - 1] == '_')
		la--;
	while (lb > 1 && b[lb - 1] == '_')
		lb--;
	return la == lb && !strncmp(a, b, la);
}
// 1.3.6: the walk starts at the plane's own root (what "IOACPIPlane:/" means - the registry root's child in that
// plane), not at the registry root: 1.3.5 never got past "_SB" (17:39 log: PS2K, PXSX and WMTF "not found").
static IOACPIPlatformDevice *acpiWalk(IORegistryEntry *cur, const IORegistryPlane *pl, const char *path);
static IOACPIPlatformDevice *acpiDev(const char *path) {
	const IORegistryPlane *pl = IORegistryEntry::getPlane("IOACPIPlane");
	IORegistryEntry *root = IORegistryEntry::getRegistryRoot();
	if (!pl || !root || !path)
		return nullptr;
	IORegistryEntry *top = root->getChildEntry(pl);             // not retained
	IOACPIPlatformDevice *a = top ? acpiWalk(top, pl, path) : nullptr;
	if (!a)
		a = acpiWalk(root, pl, path);
	if (!a) {                                                    // last try: the plane path itself ("IOACPIPlane:/_SB/WMTF")
		char p[96] = "IOACPIPlane:/";
		size_t l = strlen(p);
		for (const char *c = *path == '\\' ? path + 1 : path; *c && l + 1 < sizeof(p); c++)
			p[l++] = *c == '.' ? '/' : *c;
		p[l] = 0;
		a = acpiPath(p);
	}
	return a;
}
static IOACPIPlatformDevice *acpiWalk(IORegistryEntry *cur, const IORegistryPlane *pl, const char *path) {
	cur->retain();
	if (*path == '\\')
		path++;
	while (*path && cur) {
		char seg[5];
		int n = 0;
		while (*path && *path != '.' && n < 4)
			seg[n++] = *path++;
		seg[n] = 0;
		while (*path && *path != '.')
			path++;
		if (*path == '.')
			path++;
		IORegistryEntry *next = nullptr;
		OSIterator *it = cur->getChildIterator(pl);
		if (it) {
			while (IORegistryEntry *c = OSDynamicCast(IORegistryEntry, it->getNextObject())) {
				const char *nm = c->getName(pl);
				if (nm && acpiNameEq(nm, seg)) {
					next = c;
					next->retain();
					break;
				}
			}
			it->release();
		}
		cur->release();
		cur = next;
	}
	IOACPIPlatformDevice *a = OSDynamicCast(IOACPIPlatformDevice, cur);
	if (!a && cur)
		cur->release();
	return a;
}

// ---- Dell SMBIOS calling interface ----
bool XPSSMC::dellCall(uint16_t cls, uint16_t sel, const uint32_t in[4], uint32_t out[4]) {
	memset(out, 0xFF, 16);
	if (!amw0 || !dellOk)
		return false;
	uint8_t buf[0x2C];
	memset(buf, 0, sizeof(buf));
	memcpy(buf, &cls, 2);
	memcpy(buf + 2, &sel, 2);
	memcpy(buf + 4, in, 16);
	OSData *d = OSData::withBytes(buf, sizeof(buf));
	OSNumber *inst = OSNumber::withNumber(0ULL, 32), *mid = OSNumber::withNumber(1ULL, 32);
	OSObject *ret = nullptr;
	IOReturn r = kIOReturnNoMemory;
	if (d && inst && mid) {
		OSObject *params[3] = {inst, mid, d};
		IOLockLock(dlock);
		r = amw0->evaluateObject("WMBA", &ret, params, 3);
		IOLockUnlock(dlock);
	}
	OSSafeReleaseNULL(d);
	OSSafeReleaseNULL(inst);
	OSSafeReleaseNULL(mid);
	OSData *o = OSDynamicCast(OSData, ret);
	bool ok = r == kIOReturnSuccess && o && o->getLength() >= 36;
	if (ok)
		memcpy(out, (const uint8_t *)o->getBytesNoCopy() + 20, 16);
	OSSafeReleaseNULL(ret);
	if (!ok)
		IOLog(LOGP "Dell call %u/%u failed: 0x%x\n", cls, sel, r);
	return ok;
}

// the firmware's own SMBIOS, type 0xDA calling-interface tokens
static const int kMaxTok = 1024;

void XPSSMC::readTokens() {
	ntok = 0;
	if (!toks)
		toks = (Tok *)IOMalloc(sizeof(Tok) * kMaxTok);
	if (!toks)
		return;
	IORegistryEntry *ct = IORegistryEntry::fromPath("/efi/configuration-table", gIODTPlane);
	if (!ct) {
		IOLog(LOGP "Dell tokens: no /efi/configuration-table\n");
		return;
	}
	uint64_t ep = 0;
	bool v3 = false;
	OSIterator *it = ct->getChildIterator(gIODTPlane);
	while (it && !ep) {
		IORegistryEntry *c = OSDynamicCast(IORegistryEntry, it->getNextObject());
		if (!c)
			break;
		const char *n = c->getName(gIODTPlane);
		bool is2 = n && !strncasecmp(n, "EB9D2D31-2D88-11D3-9A16-0090273FC14D", 36);
		bool is3 = n && !strncasecmp(n, "F2FD1544-9794-4A2C-992E-E5BBCF20E394", 36);
		OSData *t = (is2 || is3) ? OSDynamicCast(OSData, c->getProperty("table")) : nullptr;
		if (t && (t->getLength() == 8 || t->getLength() == 4)) {
			uint64_t a = 0;
			memcpy(&a, t->getBytesNoCopy(), t->getLength());
			if (a) {
				ep = a;
				v3 = is3;
			}
		}
	}
	OSSafeReleaseNULL(it);
	ct->release();
	if (!ep) {
		IOLog(LOGP "Dell tokens: firmware SMBIOS entry point not found\n");
		return;
	}
	uint64_t tab = 0;
	uint32_t len = 0;
	IOMemoryDescriptor *md = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)ep, 0x20, kIODirectionIn);
	IOMemoryMap *mm = md ? md->map() : nullptr;
	if (mm) {
		const uint8_t *e = (const uint8_t *)mm->getVirtualAddress();
		if (!v3 && !memcmp(e, "_SM_", 4) && !memcmp(e + 0x10, "_DMI_", 5)) {
			len = *(const uint16_t *)(e + 0x16);
			tab = *(const uint32_t *)(e + 0x18);
		} else if (v3 && !memcmp(e, "_SM3_", 5)) {
			len = *(const uint32_t *)(e + 0x0C);
			tab = *(const uint64_t *)(e + 0x10);
		}
	}
	OSSafeReleaseNULL(mm);
	OSSafeReleaseNULL(md);
	if (!tab || len < 4 || len > 0x40000) {
		IOLog(LOGP "Dell tokens: SMBIOS entry point at 0x%llx not usable\n", ep);
		return;
	}
	md = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)tab, len, kIODirectionIn);
	mm = md ? md->map() : nullptr;
	uint32_t das = 0;
	if (mm) {
		const uint8_t *p = (const uint8_t *)mm->getVirtualAddress(), *end = p + len;
		while (p + 4 <= end && p[0] != 127) {
			uint8_t type = p[0], hl = p[1];
			if (hl < 4 || p + hl > end)
				break;
			if (type == 0xDA && hl >= 17) {
				das++;
				int n = (hl - 11) / 6 - 1;           // the last entry is the terminator
				for (int i = 0; i < n && ntok < kMaxTok; i++) {
					const uint8_t *t = p + 11 + i * 6;
					uint16_t id = *(const uint16_t *)t;
					if (id == 0 || id == 0xFFFF)
						continue;
					bool dup = false;
					for (int j = 0; j < ntok && !dup; j++)
						dup = toks[j].id == id;
					if (!dup) {
						toks[ntok].id = id;
						toks[ntok].loc = *(const uint16_t *)(t + 2);
						toks[ntok].val = *(const uint16_t *)(t + 4);
						ntok++;
					}
				}
			}
			const uint8_t *s = p + hl;                // skip the string set (ends with two zero bytes)
			while (s + 1 < end && (s[0] || s[1]))
				s++;
			p = s + 2;
		}
	}
	OSSafeReleaseNULL(mm);
	OSSafeReleaseNULL(md);
	char list[200] = "";
	static const uint16_t show[] = {TOK_STANDARD, TOK_EXPRESS, TOK_PRI_AC, TOK_ADAPTIVE, TOK_CUSTOM, TOK_START, TOK_STOP, TOK_KBD_AC};
	for (size_t i = 0; i < sizeof(show) / sizeof(show[0]); i++) {
		const Tok *t = tok(show[i]);
		size_t l = strlen(list);
		if (t)
			snprintf(list + l, sizeof(list) - l, "%s%04x@%04x=%u", l ? " " : "", t->id, t->loc, t->val);
	}
	int bios = 0;
	for (int i = 0; i < XPS_BIOS_COUNT; i++)
		bios += tok(kXpsBios[i].tok[0]) != nullptr;
	IOLog(LOGP "Dell tokens: SMBIOS %s at 0x%llx, %u bytes, %u calling-interface tables, %d tokens, %d of %d pane BIOS "
	      "settings; charge / keyboard: %s\n", v3 ? "3" : "2", tab, len, das, ntok, bios, XPS_BIOS_COUNT, l0(list));
	setProperty("bios-token-count", (unsigned long long)ntok, 32);
}

static const char *l0(const char *s) { return s[0] ? s : "none"; }

const XPSSMC::Tok *XPSSMC::tok(uint16_t id) const {
	for (int i = 0; toks && i < ntok; i++)
		if (toks[i].id == id)
			return &toks[i];
	return nullptr;
}

int XPSSMC::tokRead(uint16_t id, uint32_t *v) {
	const Tok *t = tok(id);
	if (!t)
		return -1;
	uint32_t in[4] = {t->loc, 0, 0, 0}, out[4];
	if (!dellCall(0, 0, in, out) || out[0] != 0)
		return -2;
	*v = out[1];
	return 0;
}

int XPSSMC::tokWrite(uint16_t id, uint32_t v) {
	const Tok *t = tok(id);
	if (!t)
		return -1;
	uint32_t in[4] = {t->loc, v, 0, 0}, out[4];
	if (!dellCall(1, 0, in, out) || out[0] != 0)
		return -2;
	return 0;
}

// ---- keyboard backlight ----
// BIOSes that report no brightness levels (this one: levels 0, modes 0141) give the levels as mode bits instead:
// 5 = 25 %, 6 = 50 %, 7 = 75 %, 8 = 100 % (Linux kbd_mode_levels). Fills out[] with the ones offered, dimmest first.
static int kbdModeLevels(uint32_t modes, int out[4]) {
	int n = 0;
	for (int b = 5; b <= 8; b++)
		if (modes & (1u << b))
			out[n++] = b;
	return n;
}
static uint32_t kbdSecs(uint32_t v, uint32_t unit) {
	static const uint32_t mul[4] = {1, 60, 3600, 86400};
	return (v & 0x3F) * mul[unit & 3];
}

bool XPSSMC::kbdEncode(uint32_t secs, uint32_t *v, uint32_t *unit) {
	if (secs == 0) {                               // never (stays on while there is activity)
		*v = 0;
		*unit = 0;
		return kbd.triggers != 0;
	}
	if (secs <= kbd.maxSec && secs <= 63) { *v = secs; *unit = 0; return true; }
	if (secs % 60 == 0 && secs / 60 <= kbd.maxMin && secs / 60 <= 63) { *v = secs / 60; *unit = 1; return true; }
	if (secs % 3600 == 0 && secs / 3600 <= kbd.maxHour && secs / 3600 <= 63) { *v = secs / 3600; *unit = 2; return true; }
	return false;
}

void XPSSMC::kbdRefresh() {
	uint32_t in[4] = {0, 0, 0, 0}, out[4];
	kbd.ok = false;
	if (dellCall(4, 11, in, out) && out[0] == 0) {
		kbd.modes = out[1] & 0xFFFF;
		kbd.type = (out[1] >> 24) & 0xFF;
		kbd.triggers = out[2] & 0xFF;
		uint32_t units = (out[2] >> 8) & 0xFF;
		kbd.levels = (out[2] >> 16) & 0xFF;
		kbd.maxSec = (units & 1) ? (out[3] & 0xFF) : 0;
		kbd.maxMin = (units & 2) ? ((out[3] >> 8) & 0xFF) : 0;
		kbd.maxHour = (units & 4) ? ((out[3] >> 16) & 0xFF) : 0;
		in[0] = 1;
		if (dellCall(4, 11, in, out) && out[0] == 0) {
			kbd.state1 = out[1];
			kbd.state2 = out[2];
			kbd.ok = true;
		}
	}
	OSDictionary *d = OSDictionary::withCapacity(10);
	if (!d)
		return;
	auto num = [&](const char *k, uint64_t v) {
		OSNumber *n = OSNumber::withNumber(v, 32);
		if (n) {
			d->setObject(k, n);
			n->release();
		}
	};
	num("ok", kbd.ok);
	if (kbd.ok) {
		uint32_t modeBits = kbd.state1 & 0xFFFF;
		int mode = 0;
		while (mode < 16 && !(modeBits & (1u << mode)))
			mode++;
		int level = 0, ml[4], nml = kbdModeLevels(kbd.modes, ml);
		if (kbd.levels)
			level = mode == 0 ? 0 : (int)((kbd.state2 >> 16) & 0xFF);
		else
			for (int i = 0; i < nml; i++)
				if (ml[i] == mode)
					level = i + 1;
		num("levels", kbd.levels ? kbd.levels : (uint32_t)nml);
		num("level", (uint64_t)level);
		kbdLevel = level;
		num("mode", (uint64_t)mode);
		num("modes", kbd.modes);
		num("type", kbd.type);
		num("triggers", kbd.triggers);
		num("timeout-battery", kbdSecs(kbd.state1 >> 24, kbd.state1 >> 30));
		num("timeout-ac", tok(TOK_KBD_AC) ? kbdSecs(kbd.state2 >> 24, kbd.state2 >> 30) : 0xFFFFFFFFu);
		num("max-seconds", kbd.maxSec);
		num("max-minutes", kbd.maxMin);
		num("max-hours", kbd.maxHour);
	}
	setProperty("kbd", d);
	d->release();
}

// level -1 / timeout 0xFFFFFFFF = keep
IOReturn XPSSMC::kbdSet(int level, uint32_t tmoBat, uint32_t tmoAc, char *res, size_t n) {
	kbdRefresh();
	if (!kbd.ok) {
		snprintf(res, n, "keyboard backlight: the Dell call is not available");
		return kIOReturnUnsupported;
	}
	uint32_t s1 = kbd.state1, s2 = kbd.state2;
	uint32_t modeBits = s1 & 0xFFFF;
	int mode = 0;
	while (mode < 16 && !(modeBits & (1u << mode)))
		mode++;
	if (level >= 0) {
		if (kbd.levels) {
			if (level > (int)kbd.levels)
				level = (int)kbd.levels;
			if (level == 0) {
				mode = 0;
			} else {
				s2 = (s2 & ~0x00FF0000u) | ((uint32_t)level << 16);
				if (mode == 0 || mode == 1) {          // Linux: "ON mode ... turned backlight off", use an auto mode
					uint32_t usable = kbd.modes & ~3u;
					mode = 0;
					while (mode < 16 && !(usable & (1u << mode)))
						mode++;
					if (mode >= 16)
						mode = 1;
				}
			}
		} else {
			int ml[4], nml = kbdModeLevels(kbd.modes, ml);
			if (level > nml) {
				snprintf(res, n, "keyboard backlight: this keyboard has %d levels", nml);
				return kIOReturnBadArgument;
			}
			mode = level == 0 ? 0 : ml[level - 1];
		}
	}
	uint32_t v, u;
	if (tmoBat != 0xFFFFFFFFu) {
		if (!kbdEncode(tmoBat, &v, &u)) {
			snprintf(res, n, "keyboard backlight: %u s is not a timeout this keyboard takes", tmoBat);
			return kIOReturnBadArgument;
		}
		s1 = (s1 & 0x00FFFFFFu) | (v << 24) | (u << 30);
	}
	if (tmoAc != 0xFFFFFFFFu && tok(TOK_KBD_AC)) {
		if (!kbdEncode(tmoAc, &v, &u)) {
			snprintf(res, n, "keyboard backlight: %u s is not a timeout this keyboard takes", tmoAc);
			return kIOReturnBadArgument;
		}
		s2 = (s2 & 0x00FFFFFFu) | (v << 24) | (u << 30);
	}
	s1 = (s1 & ~0xFFFFu) | (1u << mode);
	uint32_t in[4] = {2, s1, s2, 0}, out[4];
	bool ok = dellCall(4, 11, in, out) && out[0] == 0;
	if (!ok) {                                     // put the old state back (some BIOSes go dark on a bad set)
		uint32_t back[4] = {2, kbd.state1, kbd.state2, 0};
		dellCall(4, 11, back, out);
	}
	kbdRefresh();
	snprintf(res, n, "keyboard backlight: %s (mode bit %d, state %08x %08x)", ok ? "set" : "REFUSED by the BIOS", mode, s1, s2);
	return ok ? kIOReturnSuccess : kIOReturnError;
}

// ---- battery charge configuration ----
void XPSSMC::batRefresh() {
	OSDictionary *d = OSDictionary::withCapacity(8);
	if (!d)
		return;
	uint32_t have = 0, active = 0xFF, v;
	for (int i = 0; i < 5; i++) {
		const Tok *t = tok(kBatModeTok[i]);
		if (!t)
			continue;
		have |= 1u << i;
		if (active == 0xFF && tokRead(kBatModeTok[i], &v) == 0 && v == t->val)
			active = (uint32_t)i;
	}
	uint32_t start = 0, stop = 0;
	bool lim = tokRead(TOK_START, &start) == 0 && tokRead(TOK_STOP, &stop) == 0;
	auto num = [&](const char *k, uint64_t x) {
		OSNumber *nn = OSNumber::withNumber(x, 32);
		if (nn) {
			d->setObject(k, nn);
			nn->release();
		}
	};
	num("modes", have);
	num("mode", active);
	num("start", lim ? start : 0);
	num("stop", lim ? stop : 0);
	num("limits", lim);
	setProperty("charge", d);
	d->release();
}

IOReturn XPSSMC::batSetMode(int m, char *res, size_t n) {
	if (m < 0 || m > 4 || !tok(kBatModeTok[m])) {
		snprintf(res, n, "charge mode: not offered by this BIOS");
		return kIOReturnUnsupported;
	}
	int r = tokWrite(kBatModeTok[m], tok(kBatModeTok[m])->val);
	batRefresh();
	snprintf(res, n, "charge mode %s: %s", kBatModeName[m], r == 0 ? "set" : "REFUSED by the BIOS");
	return r == 0 ? kIOReturnSuccess : kIOReturnError;
}

IOReturn XPSSMC::batSetLimits(int start, int stop, char *res, size_t n) {
	if (!tok(TOK_START) || !tok(TOK_STOP)) {
		snprintf(res, n, "charge limits: not offered by this BIOS");
		return kIOReturnUnsupported;
	}
	if (stop < 55) stop = 55;
	if (stop > 100) stop = 100;
	if (start < 50) start = 50;
	if (start > 95) start = 95;
	if (stop - start < 5)
		start = stop - 5;
	// write in the order that never leaves start >= stop - 5 on the way
	uint32_t curStart = 0;
	tokRead(TOK_START, &curStart);
	int r;
	if ((int)curStart > stop - 5)
		r = tokWrite(TOK_START, (uint32_t)start) | tokWrite(TOK_STOP, (uint32_t)stop);
	else
		r = tokWrite(TOK_STOP, (uint32_t)stop) | tokWrite(TOK_START, (uint32_t)start);
	int rm = r == 0 && tok(TOK_CUSTOM) ? tokWrite(TOK_CUSTOM, tok(TOK_CUSTOM)->val) : 0;
	batRefresh();
	snprintf(res, n, "charge limits %d-%d %%: %s", start, stop, r == 0 && rm == 0 ? "set, mode Custom" : "REFUSED by the BIOS");
	return r == 0 && rm == 0 ? kIOReturnSuccess : kIOReturnError;
}

// ---- BIOS settings (xps_bios.h) ----
void XPSSMC::biosRead() {
	uint8_t st[XPS_BIOS_COUNT];
	uint16_t locs[XPS_BIOS_COUNT * 4];
	uint32_t vals[XPS_BIOS_COUNT * 4];
	int nl = 0;
	for (int i = 0; i < XPS_BIOS_COUNT; i++) {
		const XpsBiosSetting *b = &kXpsBios[i];
		st[i] = 0xFF;
		if (!tok(b->tok[0]))
			continue;
		st[i] = 0xFE;
		for (int j = 0; j < b->n && st[i] == 0xFE; j++) {
			const Tok *t = tok(b->tok[j]);
			if (!t)
				continue;
			int k = 0;
			while (k < nl && locs[k] != t->loc)
				k++;
			if (k == nl) {                         // one SMI per location
				uint32_t v = 0xFFFFFFFFu;
				if (tokRead(t->id, &v) != 0)
					v = 0xFFFFFFFFu;
				locs[nl] = t->loc;
				vals[nl] = v;
				nl++;
			}
			if (vals[k] == t->val)
				st[i] = (uint8_t)j;
		}
	}
	OSData *d = OSData::withBytes(st, sizeof(st));
	if (d) {
		setProperty("bios", d);
		d->release();
	}
}

IOReturn XPSSMC::biosSet(int s, int o, char *res, size_t n) {
	if (s < 0 || s >= XPS_BIOS_COUNT || o < 0 || o >= kXpsBios[s].n || !tok(kXpsBios[s].tok[o])) {
		snprintf(res, n, "BIOS setting: not one this pane may change");
		return kIOReturnBadArgument;
	}
	const Tok *t = tok(kXpsBios[s].tok[o]);
	int r = tokWrite(t->id, t->val);
	biosRead();
	snprintf(res, n, "BIOS %s -> %s: %s", kXpsBios[s].name, kXpsBios[s].opt[o],
	         r == 0 ? "saved (most settings apply at the next start)" : "REFUSED by the BIOS (a BIOS admin password blocks it?)");
	return r == 0 ? kIOReturnSuccess : kIOReturnError;
}

// ---- the Wi-Fi key ----
IOReturn XPSSMC::hiddHandler(void *target, void *refCon, UInt32 messageType, IOService *provider,
                             void *messageArgument, vm_size_t argSize) {
	XPSSMC *self = static_cast<XPSSMC *>(target);
	if (messageType != kIOACPIMessageDeviceNotification || !self->hidd)
		return kIOReturnSuccess;
	UInt32 note = messageArgument ? *(UInt32 *)messageArgument : 0;
	UInt32 code = 0;
	self->hidd->evaluateInteger("HDEM", &code);   // reads the event and clears HBSY (HPEM waits up to 1 s for it)
	uint64_t now = nsUp();
	const char *why = nullptr;
	if (code != 8)
		why = "not the Wi-Fi key";
	else if (self->asleep)
		why = "ignored, system going to sleep";
	else if (now - self->wakeNs < 10000000000ULL)
		why = "ignored, just woke (_WAK sends this one)";
	IOLog(LOGP "HIDD notify 0x%x event %u%s%s\n", note, code, why ? ": " : " = Wi-Fi key", why ? why : "");
	if (!why) {
		self->wifiKeys++;
		self->setProperty("wifi-key-count", self->wifiKeys, 32);
		self->messageClients(kXPSSMCWifiKeyMessage, nullptr, 0);
	}
	return kIOReturnSuccess;
}

// ---- 1.3.2: Dell WMI events (AMW0 notify 0xD0): the EC reports hot keys handled by the firmware, among them the
// keyboard light (Fn + F10: event type 0x0011, code = the keyboard light token, as Linux dell-wmi maps them). _WED
// fills the event buffer {u16 length, u16 type, u16 code, ...}. Every event is logged; a keyboard light event reads
// the new state and tells user space (the menu bar app shows it on screen).
IOReturn XPSSMC::amwHandler(void *target, void *refCon, UInt32 messageType, IOService *provider,
                            void *messageArgument, vm_size_t argSize) {
	XPSSMC *self = static_cast<XPSSMC *>(target);
	if (messageType != kIOACPIMessageDeviceNotification || !self->amw0)
		return kIOReturnSuccess;
	UInt32 note = messageArgument ? *(UInt32 *)messageArgument : 0;
	OSNumber *arg = OSNumber::withNumber((uint64_t)note, 32);
	OSObject *params[1] = {arg}, *ret = nullptr;
	IOReturn r = arg ? self->amw0->evaluateObject("_WED", &ret, params, 1) : kIOReturnNoMemory;
	OSSafeReleaseNULL(arg);
	OSData *d = OSDynamicCast(OSData, ret);
	uint16_t w[8] = {};
	if (r == kIOReturnSuccess && d)
		memcpy(w, d->getBytesNoCopy(), d->getLength() < sizeof(w) ? d->getLength() : sizeof(w));
	OSSafeReleaseNULL(ret);
	bool kbdEv = w[1] == 0x0011 && ((w[2] >= 0x01E1 && w[2] <= 0x01E3) || (w[2] >= 0x02EA && w[2] <= 0x02F6) || w[2] == TOK_KBD_AC);
	bool hot = w[1] == 0x0000 && w[2] == 0xE00C;    // "keyboard illumination" hot key on some BIOSes
	IOLog(LOGP "WMI event 0x%x: len %u type %04x code %04x %04x %04x%s\n", note, w[0], w[1], w[2], w[3], w[4],
	      kbdEv || hot ? " = keyboard light" : "");
	if (kbdEv || hot || w[0] == 0) {               // unknown / empty: the state may have changed anyway
		int before = self->kbdLevel;
		self->kbdRefresh();
		if (self->kbdLevel != before || kbdEv || hot)
			self->messageClients(kXPSSMCKbdLightMessage, (void *)(uintptr_t)self->kbdLevel, 0);
	}
	return kIOReturnSuccess;
}

// ---- fans through AppleSMC (work loop thread only: current_task() is the kernel task there) ----
IOReturn XPSSMC::smcKey(uint32_t key, uint8_t op, uint8_t *data, uint32_t *size) {
	struct SmcParam {
		uint32_t key;
		struct { uint8_t major, minor, build, reserved; uint16_t release; } vers;
		struct { uint16_t version, length; uint32_t cpuPLimit, gpuPLimit, memPLimit; } pLimit;
		struct { uint32_t dataSize, dataType; uint8_t dataAttributes; } info;
		uint8_t result, status, data8;
		uint32_t data32;
		uint8_t bytes[32];
	} in, out;
	static_assert(sizeof(SmcParam) == 80, "SMC parameter block");
	if (!smcUC) {
		OSDictionary *m = IOService::serviceMatching("AppleSMC");
		IOService *smc = m ? IOService::copyMatchingService(m) : nullptr;
		OSSafeReleaseNULL(m);
		if (!smc)
			return kIOReturnNotFound;
		IOReturn r = smc->newUserClient(current_task(), current_task(), 0, nullptr, &smcUC);
		smc->release();
		if (r != kIOReturnSuccess || !smcUC) {
			smcUC = nullptr;
			IOLog(LOGP "fans: AppleSMC user client refused: 0x%x\n", r);
			return r ? r : kIOReturnError;
		}
	}
	auto call = [&](void) -> IOReturn {
		IOExternalMethodArguments a;
		memset(&a, 0, sizeof(a));
		a.version = kIOExternalMethodArgumentsCurrentVersion;
		a.selector = 2;
		a.structureInput = &in;
		a.structureInputSize = sizeof(in);
		a.structureOutput = &out;
		a.structureOutputSize = sizeof(out);
		memset(&out, 0, sizeof(out));
		IOReturn r = smcUC->externalMethod(2, &a, nullptr, nullptr, nullptr);
		return r != kIOReturnSuccess ? r : out.result ? kIOReturnError : kIOReturnSuccess;
	};
	memset(&in, 0, sizeof(in));
	in.key = key;
	in.data8 = 9;                                  // key info
	IOReturn r = call();
	if (r != kIOReturnSuccess || !out.info.dataSize || out.info.dataSize > 32)
		return r ? r : kIOReturnNotFound;
	uint32_t ks = out.info.dataSize;
	in.info.dataSize = ks;
	in.data8 = op;                                 // 5 read, 6 write
	if (op == 6)
		memcpy(in.bytes, data, *size < ks ? *size : ks);
	r = call();
	if (r == kIOReturnSuccess && op == 5) {
		memcpy(data, out.bytes, ks);
		*size = ks;
	}
	return r;
}

static uint32_t smcName(char a, char b, char c, char d) {
	return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | (uint32_t)d;
}

void XPSSMC::fanApply() {
	int want = fanWant;
	if (want == fanMode || !flock)
		return;
	IOLockLock(flock);
	uint8_t buf[32];
	uint32_t n = sizeof(buf);
	int fans = 2;
	if (smcKey(smcName('F', 'N', 'u', 'm'), 5, buf, &n) == kIOReturnSuccess && n >= 1)
		fans = buf[0] > 4 ? 4 : buf[0];
	IOReturn r = kIOReturnSuccess;
	for (int i = 0; i < fans; i++) {
		char c = (char)('0' + i);
		if (want) {
			uint32_t rpm = 0;
			n = sizeof(buf);
			if (smcKey(smcName('F', c, 'M', want == 2 ? 'x' : 'n'), 5, buf, &n) == kIOReturnSuccess && n == 2)
				rpm = ((uint32_t)buf[0] << 8 | buf[1]) >> 2;
			if (!rpm)
				rpm = want == 2 ? 5000 : 2000;
			uint8_t md = 1;
			uint32_t one = 1, two = 2;
			r |= smcKey(smcName('F', c, 'M', 'd'), 6, &md, &one);
			uint16_t fp = (uint16_t)(rpm << 2);
			uint8_t tg[2] = {(uint8_t)(fp >> 8), (uint8_t)fp};
			r |= smcKey(smcName('F', c, 'T', 'g'), 6, tg, &two);
		} else {
			uint8_t md = 0;
			uint32_t one = 1;
			r |= smcKey(smcName('F', c, 'M', 'd'), 6, &md, &one);
		}
	}
	fanMode = r == kIOReturnSuccess ? want : 0;
	if (r != kIOReturnSuccess)
		fanWant = 0;
	static const char *const nm[3] = {"automatic", "low", "high"};
	snprintf(fanMsg, sizeof(fanMsg), "fans %s%s (%d fans, SMCDellSensors keys)", nm[want],
	         r == kIOReturnSuccess ? "" : " FAILED, left automatic", fans);
	IOLog(LOGP "%s: 0x%x\n", fanMsg, r);
	setProperty("fan-mode", (unsigned long long)fanMode, 32);
	setProperty("fan-status", fanMsg);
	IOLockUnlock(flock);
}

void XPSSMC::fanWatch() {
	if (fanMode == 0 && fanWant == 0)
		return;
	int t = packageTemp();
	if (t >= 90) {
		fanWant = 0;
		IOLog(LOGP "fans: package at %d C, back to automatic\n", t);
	}
}

// ---- SD reader power management test and recovery ----
static uint16_t extCap(IOPCIDevice *d, uint16_t id) {
	uint16_t off = 0x100;
	for (int i = 0; i < 48 && off >= 0x100; i++) {
		uint32_t h = d->configRead32(off);
		if (h == 0 || h == 0xFFFFFFFF)
			return 0;
		if ((h & 0xFFFF) == id)
			return off;
		off = (h >> 20) & 0xFFC;
	}
	return 0;
}

void XPSSMC::pmText(IOPCIDevice *d, const char *who, char *out, size_t n) {
	UInt8 c = expCap(d);
	uint16_t l1 = extCap(d, 0x1E);
	if (!c) {
		snprintf(out, n, "%s: no PCIe capability", who);
		return;
	}
	uint16_t lc = d->configRead16(c + 0x10), dc2 = d->configRead16(c + 0x28), dc = d->configRead16(c + 0x08);
	uint32_t ss = l1 ? d->configRead32(l1 + 0x08) : 0;
	char sub[16];
	if (l1)
		snprintf(sub, sizeof(sub), "%x", ss & 0xF);
	else
		snprintf(sub, sizeof(sub), "none");
	UInt8 pm = 0;                                  // 1.4.8: the PCI power state (PMCSR), D0 when it works
	char dst[8] = "?";
	if (d->findPCICapability(kIOPCICapabilityIDPowerManagement, &pm) && pm)
		snprintf(dst, sizeof(dst), "D%u", d->configRead16(pm + 4) & 3);
	snprintf(out, n, "%s %s LnkCtl %04x (ASPM %u, ClkPM %u) DevCtl %04x (RO %u, MPS %u) DevCtl2 %04x (LTR %u) L1SS %s",
	         who, dst, lc, lc & 3, (lc >> 8) & 1, dc, (dc >> 4) & 1, 128 << ((dc >> 5) & 7), dc2, (dc2 >> 10) & 1, sub);
}

// AER of one end: uncorrectable / correctable status (and the root port's root error status), cleared after reading
// (RW1C) so the next change shows. Returns true when anything was set.
bool XPSSMC::aerText(IOPCIDevice *d, const char *who, char *out, size_t n) {
	out[0] = 0;
	uint16_t a = d ? extCap(d, 0x0001) : 0;
	if (!a)
		return false;
	uint32_t ue = d->configRead32(a + 0x04), ce = d->configRead32(a + 0x10);
	bool root = d == rp;
	uint32_t rs = root ? d->configRead32(a + 0x30) : 0, src = root ? d->configRead32(a + 0x34) : 0;
	if (ue == 0xFFFFFFFF || (!ue && !ce && !rs))
		return false;
	static const char *const ceName[16] = {"receiver error", 0, 0, 0, 0, 0, "bad TLP", "bad DLLP", "replay rollover", 0, 0, 0,
		"replay timer timeout", "advisory non-fatal", "corrected internal", "header log overflow"};
	static const char *const ueName[22] = {0, 0, 0, 0, "data link protocol", "surprise down", 0, 0, 0, 0, 0, 0, "poisoned TLP",
		"flow control", "completion timeout", "completer abort", "unexpected completion", "receiver overflow", "malformed TLP",
		"ECRC", "unsupported request", "ACS"};
	char names[160] = "";
	for (int i = 0; i < 22; i++)
		if ((ue & (1u << i)) && ueName[i]) {
			size_t l = strlen(names);
			snprintf(names + l, sizeof(names) - l, "%s%s", l ? ", " : "", ueName[i]);
		}
	for (int i = 0; i < 16; i++)
		if ((ce & (1u << i)) && ceName[i]) {
			size_t l = strlen(names);
			snprintf(names + l, sizeof(names) - l, "%s%s", l ? ", " : "", ceName[i]);
		}
	snprintf(out, n, "%s AER UE %08x CE %08x%s (%s)", who, ue, ce, root ? "" : "", names[0] ? names : "-");
	if (root) {
		size_t l = strlen(out);
		snprintf(out + l, n - l, " root status %08x source %08x", rs, src);
	}
	d->configWrite32(a + 0x04, ue);
	d->configWrite32(a + 0x10, ce);
	if (root)
		d->configWrite32(a + 0x30, rs);
	return true;
}

IOReturn XPSSMC::sdPmOff(char *res, size_t n) {
	IOPCIDevice *d = findReader();
	if (!d || !rp || !rpCap || d->isInactive()) {
		OSSafeReleaseNULL(d);
		if (!rp || !rpCap) {
			snprintf(res, n, "reader power saving: RP02 not found");
			return kIOReturnNotFound;
		}
		pmOffPending = true;                       // 1.3.3: done as soon as the reader is back (watch)
		snprintf(res, n, "reader power saving: the reader is off the bus right now - it goes off as soon as the reader "
		         "is back (Reset Reader, or restart)");
		return kIOReturnSuccess;
	}
	char a[160], b[160];
	pmText(d, "reader", a, sizeof(a));
	pmText(rp, "RP02", b, sizeof(b));
	IOLog(LOGP "SD power saving before: %s; %s\n", a, b);
	// downstream first: L1 substates, ASPM + clock PM, LTR
	IOPCIDevice *dev[2] = {d, rp};
	for (int i = 0; i < 2; i++) {
		uint16_t l1 = extCap(dev[i], 0x1E);
		if (l1)
			dev[i]->configWrite32(l1 + 0x08, dev[i]->configRead32(l1 + 0x08) & ~0xFu);
	}
	for (int i = 0; i < 2; i++) {
		UInt8 c = expCap(dev[i]);
		if (!c)
			continue;
		dev[i]->configWrite16(c + 0x10, dev[i]->configRead16(c + 0x10) & ~(uint16_t)0x103);
		dev[i]->configWrite16(c + 0x28, dev[i]->configRead16(c + 0x28) & ~(uint16_t)0x400);
	}
	pmText(d, "reader", a, sizeof(a));
	pmText(rp, "RP02", b, sizeof(b));
	IOLog(LOGP "SD power saving after:  %s; %s\n", a, b);
	snprintf(res, n, "reader link power saving off until restart (L1 substates, ASPM, clock PM, LTR): %s", a);
	setProperty("sd-pm", a);
	d->release();
	return kIOReturnSuccess;
}

// 1.3.3: PCIe Max Payload Size. IOPCIFamily gives the RTS525A 256 bytes while RP02 stays at 128: the reader's DMA
// writes are then Malformed TLPs for RP02 (AER UE bit 18) and never reach memory. 1.4.8: 0.9.42's own fix never wrote
// (it took findPCICapability()'s register value for the offset; 0.9.43 fixed), so this was the only fix, 30 s late.
// The installer now sets pci-max-payload-size (IOPCIFamily keeps 128 at every scan); this stays as the safety net.
void XPSSMC::mpsCheck(IOPCIDevice *d, const char *why) {
	UInt8 c = expCap(d);
	if (!c || !rp || !rpCap || asleep)
		return;
	uint16_t ctl = d->configRead16(c + 0x08), bctl = rp->configRead16(rpCap + 0x08);
	if (ctl == 0xFFFF || bctl == 0xFFFF)
		return;
	unsigned mine = (ctl >> 5) & 7, theirs = (bctl >> 5) & 7;
	if (mine <= theirs)
		return;
	d->configWrite16(c + 0x08, (uint16_t)((ctl & ~(uint16_t)0xE0) | (theirs << 5)));
	char buf[200];
	snprintf(buf, sizeof(buf), "Max Payload Size (%s): reader %u -> %u bytes to match RP02 (DevCtl %04x -> %04x)", why,
	         128u << mine, 128u << theirs, ctl, d->configRead16(c + 0x08));
	IOLog(LOGP "SD %s\n", buf);
	setProperty("sd-mps", buf);
}

// 1.3.3: VoodooPS2's own scan-code log ("ApplePS2Keyboard: sending key e05b=37 down") for a few seconds, so the
// Fn / search / project keys can be checked. Everything typed meanwhile goes into the kernel log: the pane says so.
IOReturn XPSSMC::keyLog(int secs, char *res, size_t n) {
	if (secs < 0 || secs > 120) {
		snprintf(res, n, "key log: 0-120 s");
		return kIOReturnBadArgument;
	}
	OSDictionary *m = IOService::serviceMatching("ApplePS2Keyboard");
	OSIterator *it = m ? IOService::getMatchingServices(m) : nullptr;
	OSSafeReleaseNULL(m);
	IOService *kb = it ? OSDynamicCast(IOService, it->getNextObject()) : nullptr;
	IOReturn r = kIOReturnNotFound;
	if (kb) {
		OSDictionary *d = OSDictionary::withCapacity(1);
		OSNumber *v = OSNumber::withNumber(secs ? 1ULL : 0ULL, 32);
		if (d && v) {
			d->setObject("LogScanCodes", v);
			r = kb->setProperties(d);
		}
		OSSafeReleaseNULL(v);
		OSSafeReleaseNULL(d);
	}
	OSSafeReleaseNULL(it);
	keyLogUntil = (r == kIOReturnSuccess && secs) ? ticks + (uint32_t)secs : 0;
	if (!kb)
		snprintf(res, n, "key log: VoodooPS2 keyboard (ApplePS2Keyboard) not found");
	else if (r != kIOReturnSuccess)
		snprintf(res, n, "key log: VoodooPS2 refused (0x%x)", r);
	else if (secs)
		snprintf(res, n, "key log: on for %d s - press the keys to check (not a password)", secs);
	else
		snprintf(res, n, "key log: off");
	IOLog(LOGP "%s\n", res);
	setProperty("key-log", secs && r == kIOReturnSuccess);
	return r;
}

IOReturn XPSSMC::sdReset(char *res, size_t n) {
	if (!rp || !rpCap) {
		snprintf(res, n, "reader reset: RP02 not known yet");
		return kIOReturnNotFound;
	}
	uint16_t sctl = rp->configRead16(rpCap + 0x18);
	uint16_t masked = sctl & ~(uint16_t)((1 << 5) | (1 << 3) | (1 << 12) | (1 << 4) | 0x7);
	rp->configWrite16(rpCap + 0x18, masked);       // no hot-plug interrupts while the link goes down and up
	uint16_t lc = rp->configRead16(rpCap + 0x10);
	rp->configWrite16(rpCap + 0x10, lc | 0x10);    // Link Disable: the reader sees a hot reset
	IOSleep(120);
	rp->configWrite16(rpCap + 0x10, (lc & ~(uint16_t)0x10) | 0x20);   // enable again and retrain
	uint16_t ls = 0;
	int ms = 0;
	for (; ms < 1500; ms += 20) {
		IOSleep(20);
		ls = rp->configRead16(rpCap + 0x12);
		if (ls & 0x2000)
			break;
	}
	bool up = ls & 0x2000;
	uint16_t orig = guarded && guardSctl ? guardSctl : sctl;
	IOSleep(100);
	rp->configWrite16(rpCap + 0x1A, 0x11F);      // clear the stale change bits (RW1C) before interrupts come back
	IOReturn r = kIOReturnSuccess;
	if (up) {
		rp->configWrite16(rpCap + 0x18, orig);
		guarded = false;
		r = rp->kernelRequestProbe(kIOPCIProbeOptionNeedsScan | kIOPCIProbeOptionDone);
	} else {
		guarded = true;                            // stays quiet; the watch will not mask it again
		if (!guardSctl)
			guardSctl = orig;
	}
	snprintf(res, n, "reader reset: link %s after %d ms (RP02 link status %04x), %s", up ? "UP" : "still down", ms, ls,
	         up ? "rescan requested - the reader's driver should start again" : "slot left quiet; a restart brings it back");
	IOLog(LOGP "SD %s (rescan 0x%x)\n", res, r);
	setProperty("sd-check", res);
	return up ? kIOReturnSuccess : kIOReturnNotResponding;
}

static bool hasString(OSObject *o, const char *want, int depth) {
	if (!o || depth > 4)
		return false;
	if (OSString *st = OSDynamicCast(OSString, o))
		return !strcmp(st->getCStringNoCopy(), want);
	if (OSArray *a = OSDynamicCast(OSArray, o))
		for (unsigned i = 0; i < a->getCount(); i++)
			if (hasString(a->getObject(i), want, depth + 1))
				return true;
	return false;
}
// 1.3.4: VoodooPS2's RELEASE build publishes nothing about its map, so the pane and the installer ask XPSSMC: does
// PS2K's RMCF (SSDT-PS2K) carry the XPS map's Macro Inversion?
void XPSSMC::kbdMapCheck() {
	OSObject *o = nullptr;
	IOACPIPlatformDevice *ps2k = acpiDev("\\_SB.PCI0.LPCB.PS2K");
	IOReturn r = ps2k ? ps2k->evaluateObject("RMCF", &o) : kIOReturnNotFound;
	OSSafeReleaseNULL(ps2k);
	const char *m = r != kIOReturnSuccess ? "stock VoodooPS2 profile (no RMCF)" :
		hasString(o, "Macro Inversion", 0) ? "XPS 9550 (SSDT-PS2K)" : "another RMCF (not the XPS map)";
	OSSafeReleaseNULL(o);
	setProperty("kbd-map", m);
	IOLog(LOGP "keyboard map: %s\n", m);
}

// 1.3.4: the firmware's Thunderbolt settings, as Dell's ASL reads them (GNVS): TBTS Thunderbolt on, TBSE its root
// port, NOHP / SOHP how hot-plug is reported (Notify / SMI), TNAT native mode, force-power GPIO, GPE source pad
void XPSSMC::tbFirmware() {
	static const char *nm[] = {"TBTS", "TBSE", "NOHP", "SOHP", "TNAT", "CF2T", "CPGN", "FPAT", "FPEN", "FPGN", "FPLV"};
	char buf[300];
	size_t l = 0;
	if (!amw0)
		return;
	buf[0] = 0;
	// 1.3.5: GNVS fields are root names, which evaluateObject () cannot reach; SSDT-TBDBG's \_SB.AMW0.XTGN returns them
	OSObject *o = nullptr;
	IOReturn r = amw0->evaluateObject("XTGN", &o);
	OSArray *a = OSDynamicCast(OSArray, o);
	for (unsigned i = 0; i < sizeof(nm) / sizeof(nm[0]); i++) {
		char item[40];
		OSNumber *n = a ? OSDynamicCast(OSNumber, a->getObject(i)) : nullptr;
		if (r == kIOReturnSuccess && n)
			snprintf(item, sizeof(item), "%s%s 0x%llx", i ? ", " : "", nm[i], n->unsigned64BitValue());
		else
			snprintf(item, sizeof(item), "%s%s ?", i ? ", " : "", nm[i]);
		if (l + strlen(item) + 1 >= sizeof(buf))
			break;
		memcpy(buf + l, item, strlen(item) + 1);
		l += strlen(item);
	}
	OSSafeReleaseNULL(o);
	if (r != kIOReturnSuccess)
		snprintf(buf, sizeof(buf), "not readable (needs SSDT-TBDBG: Thunderbolt test stage 1 or higher), 0x%x", r);
	IOLog(LOGP "Thunderbolt firmware settings: %s\n", buf);
	setProperty("tb-firmware", buf);
	// which of the installer's Thunderbolt test tables this boot has: SSDT-TBDBG puts XDCN in AMW0, SSDT-TBHP puts
	// XTHP in RP15.PXSX (it only loads when the config's patch renamed Dell's own PXSX._DSM to XDSM)
	bool dbg = amw0->validateObject("XDCN") == kIOReturnSuccess;
	IOACPIPlatformDevice *px = acpiDev("\\_SB.PCI0.RP15.PXSX");
	bool mk = px && px->validateObject("XTHP") == kIOReturnSuccess;
	bool ren = px && px->validateObject("XDSM") == kIOReturnSuccess;
	bool hp = mk && ren;                           // its _DSM is only the live one when Dell's was renamed
	OSSafeReleaseNULL(px);
	// 1.4.0: SSDT-TBNAT (stage 4) puts XTNA in RP15.PXSX.DSB0.NHI0
	IOACPIPlatformDevice *nh = acpiDev("\\_SB.PCI0.RP15.PXSX.DSB0.NHI0");
	bool nat = nh && nh->validateObject("XTNA") == kIOReturnSuccess;
	OSSafeReleaseNULL(nh);
	tbHp = hp;
	tbNat = nat;
	char t[100];                                   // the pane and the installer look for the words TBDBG / TBHP / TBNAT
	snprintf(t, sizeof(t), "%s%s%s%s%s", dbg ? "TBDBG" : "", dbg && (hp || mk || ren) ? " " : "", hp ? "TBHP" : "",
	         hp ? "" : mk ? "hot-plug table without the _DSM rename (not active)" : ren ? "_DSM renamed, hot-plug table not loaded" : "",
	         nat ? (dbg || hp || mk || ren ? " TBNAT" : "TBNAT") : "");
	setProperty("tb-tables", t);
	IOLog(LOGP "Thunderbolt test tables: %s\n", t[0] ? t : "none");
}

// 1.3.4: the firmware's own Thunderbolt trace. SSDT-TBDBG (Thunderbolt test stages only) gives Dell's ADBG () calls a
// \MDBG that keeps the last 64 values in \MDBP and counts them in \MDCN; read every second, logged as "ACPI: ...".
void XPSSMC::acpiTrace() {
	if (acpiTraceState < 0 || !amw0)
		return;
	OSObject *o = nullptr;
	if (amw0->evaluateObject("XDCN", &o) != kIOReturnSuccess) {       // 1.3.5: SSDT-TBDBG keeps them in AMW0
		OSSafeReleaseNULL(o);
		if (acpiTraceState == 0)
			IOLog(LOGP "ACPI trace: SSDT-TBDBG not loaded (Thunderbolt test stage off)\n");
		acpiTraceState = -1;
		return;
	}
	OSNumber *cn = OSDynamicCast(OSNumber, o);
	uint64_t n = cn ? cn->unsigned64BitValue() : 0;
	OSSafeReleaseNULL(o);
	if (acpiTraceState == 0) {
		acpiTraceState = 1;
		IOLog(LOGP "ACPI trace: on (SSDT-TBDBG), %llu firmware messages before XPSSMC started\n", n);
	}
	if (n == acpiSeen)
		return;
	if (amw0->evaluateObject("XDBP", &o) != kIOReturnSuccess) {
		OSSafeReleaseNULL(o);
		return;
	}
	OSArray *a = OSDynamicCast(OSArray, o);
	// 1.4.2: the ring's size from the package (SSDT-TBDBG 1.4.2: 128, older: 64); a power of two
	uint64_t ring = a && a->getCount() >= 128 ? 128 : 64;
	uint64_t from = acpiSeen;
	if (n < from || n - from > ring) {
		if (n >= ring)
			IOLog(LOGP "ACPI trace: %llu messages not seen (more than %llu at once)\n", n - from - (n - from > ring ? ring : 0), ring);
		from = n > ring ? n - ring : 0;
	}
	char line[160];
	for (uint64_t i = from; a && i < n; i++) {
		OSObject *e = a->getObject((unsigned)(i & (ring - 1)));
		OSString *es = OSDynamicCast(OSString, e);
		OSNumber *en = OSDynamicCast(OSNumber, e);
		OSData *ed = OSDynamicCast(OSData, e);
		if (es) {
			snprintf(line, sizeof(line), "%s", es->getCStringNoCopy());
			if (!strcmp(line, "TBT SW SMI")) {           // 1.4.2: the Ridge's bus table right after Dell's SMI ...
				tbBusTick = ticks;
				tbBusWhy = "after Dell's hot-plug SMI";
			} else if (!strcmp(line, "_E42") || !strcmp(line, "XE42"))   // ... and 2 s after every hot-plug event
				tbBusLate = ticks + 2;                   // (XE42: SSDT-TFGF 1.4.2's second pass)
		} else if (en)
			snprintf(line, sizeof(line), "0x%llx", en->unsigned64BitValue());
		else if (ed)
			snprintf(line, sizeof(line), "buffer of %u bytes", ed->getLength());
		else
			snprintf(line, sizeof(line), "?");
		if (acpiLines < 4000) {
			acpiLines++;
			IOLog(LOGP "ACPI: %s\n", line);
			if (acpiLines == 4000)
				IOLog(LOGP "ACPI trace: 4000 lines, quiet from now on\n");
		}
		size_t l = strlen(acpiLast);                 // the last few for the pane
		if (l + strlen(line) + 4 >= sizeof(acpiLast)) {
			const char *cut = strchr(acpiLast + l / 2, '|');
			memmove(acpiLast, cut ? cut + 2 : acpiLast + l / 2, strlen(cut ? cut + 2 : acpiLast + l / 2) + 1);
			l = strlen(acpiLast);
		}
		snprintf(acpiLast + l, sizeof(acpiLast) - l, "%s%s", l ? " | " : "", line);
	}
	OSSafeReleaseNULL(o);
	acpiSeen = n;
	setProperty("tb-acpi", acpiLast);
}

// ---- start / stop ----
void XPSSMC::dellInit() {
	dlock = IOLockAlloc();
	flock = IOLockAlloc();
	amw0 = acpiPath("IOACPIPlane:/_SB/AMW0");
	if (amw0) {
		OSNumber *z = OSNumber::withNumber(0ULL, 32);
		OSObject *params[1] = {z}, *ret = nullptr;
		IOReturn r = z ? amw0->evaluateObject("WQAA", &ret, params, 1) : kIOReturnNoMemory;
		OSSafeReleaseNULL(z);
		OSData *o = OSDynamicCast(OSData, ret);
		dellOk = r == kIOReturnSuccess && o && o->getLength() >= 8 && !memcmp(o->getBytesNoCopy(), "DELL WMI", 8);
		OSSafeReleaseNULL(ret);
		IOLog(LOGP "Dell SMBIOS interface (AMW0 WMBA): %s\n", dellOk ? "ok" : "descriptor missing, not used");
	} else {
		IOLog(LOGP "Dell SMBIOS interface: no \\_SB.AMW0\n");
	}
	if (dellOk) {
		readTokens();
		kbdRefresh();
		batRefresh();
		IOLog(LOGP "keyboard backlight: %s, levels %u, modes %04x, timeouts s/m/h %u/%u/%u, AC timeout %s\n",
		      kbd.ok ? "ok" : "not answered", kbd.levels, kbd.modes, kbd.maxSec, kbd.maxMin, kbd.maxHour,
		      tok(TOK_KBD_AC) ? "yes" : "no");
	}
	kbdMapCheck();
	tbFirmware();
	cpuHwp("at start");
	hidd = acpiPath("IOACPIPlane:/_SB/HIDD");
	if (hidd) {
		OSNumber *one = OSNumber::withNumber(1ULL, 32);
		OSObject *params[1] = {one};
		IOReturn r = one ? hidd->evaluateObject("HDSM", nullptr, params, 1) : kIOReturnNoMemory;
		OSSafeReleaseNULL(one);
		hiddNote = hidd->registerInterest(gIOGeneralInterest, &XPSSMC::hiddHandler, this, nullptr);
		IOLog(LOGP "Wi-Fi key: HIDD HDSM(1) 0x%x, listening %s\n", r, hiddNote ? "yes" : "NO");
	} else {
		IOLog(LOGP "Wi-Fi key: no \\_SB.HIDD\n");
	}
	if (amw0 && dellOk) {
		amwNote = amw0->registerInterest(gIOGeneralInterest, &XPSSMC::amwHandler, this, nullptr);
		IOLog(LOGP "Dell WMI events (keyboard light): listening %s\n", amwNote ? "yes" : "NO");
	}
	setProperty("wifi-key-count", 0ULL, 32);
	setProperty("fan-mode", 0ULL, 32);
}

void XPSSMC::dellStop() {
	if (amwNote) {
		amwNote->remove();
		amwNote = nullptr;
	}
	if (hiddNote) {
		hiddNote->remove();
		hiddNote = nullptr;
	}
	OSSafeReleaseNULL(hidd);
	OSSafeReleaseNULL(amw0);
	if (fanMode) {                                 // leave the fans to the BIOS
		fanWant = 0;
		fanApply();
	}
	if (smcUC) {
		smcUC->clientClose();
		smcUC->release();
		smcUC = nullptr;
	}
	if (toks) {
		IOFree(toks, sizeof(Tok) * kMaxTok);
		toks = nullptr;
		ntok = 0;
	}
	if (dlock) {
		IOLockFree(dlock);
		dlock = nullptr;
	}
	if (flock) {
		IOLockFree(flock);
		flock = nullptr;
	}
}

#endif
