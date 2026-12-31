//  XPSSMC_uv.h - processor voltage offset and power limits (Skylake-H, the 9550's i7-6700HQ)
//
//  uv1 (30 Dec 2026, owner
//). Own code for the publicly documented registers; nothing
//        of VoltageShift (GPL) is in here. What is different from it, on purpose:
//        - no way in for any program to read or write any register it likes: three fixed, clamped commands, root only
//        - the overclocking lock (MSR 0x194 bit 20) is read first, every time. Locked: register 0x150 is never written (on a
//          locked processor that write does nothing or faults, and a fault here is a kernel panic)
//        - the driver never undervolts by itself. xps-undervolt asks for it after its crash note is on the disk, so a start-up
//          always runs at the firmware's own voltage and can't end in a loop
//        - the firmware's own voltage and limits are back before every sleep, at stop, and as soon as the processor reports a
//          corrected memory error in one of its caches
//        - limits only ever go down from what the firmware (or macOS) had set
//        MSR 0x774 (speed / energy preference: XCPM, CPUFriend) is not touched here; see XPSSMC_epp.h.
//
//  Commands ("xpssmc-command"): uv-mv <0..125>     that many millivolts below stock on core + cache (one supply, one value)
//                               uv-watts <a> <b>   long / short power limit in watts, 0 0 = as the firmware set them
//                               uv-off             both back to stock
//  Properties: cpu-uv (text), uv-lock (1 locked, 0 open, 2 other processor), uv-mv, uv-pl1, uv-pl2 (watts), uv-errors,
//              cpu-watts (text, average of the last 30 s and the highest since the last change),
//              cpu-limits (text, 1.4.26: what holds the processor back, and every power limit there is)
//  Message 0xE3FF85A4 (arg = count) when the processor reported cache errors and the voltage went back to stock.
//  Boot-arg -xpssmc-nouv: none of it.
//
#ifndef XPSSMC_UV_H
#define XPSSMC_UV_H

extern "C" void mp_rendezvous_no_intrs(void (*action)(void *), void *arg);   // kpi.unsupported, 10.13 to 26
extern "C" int rdmsr_carefully(uint32_t msr, uint32_t *lo, uint32_t *hi);       // the same; not 0 when the register is not there

static const uint32_t kXPSSMCUvMessage = 0xE3FF85A4;     // iokit_vendor_specific_msg(0x5A4)

enum { UV_MAX_MV = 125, UV_MIN_WATTS = 10, UV_DRIFTS = 5 };
enum : uint32_t { MSR_OCMB = 0x150, MSR_FLEX = 0x194, MSR_PUNIT = 0x606, MSR_PLIM = 0x610, MSR_PENERGY = 0x611,
                MSR_PEAK = 0x601, MSR_WHY = 0x64F, MSR_PSYS = 0x65C };

struct UvState {
	IOLock   *lock;
	bool     on;                                   // a processor this file knows
	bool     sleeping;                             // from WillSleep to HasPoweredOn: commands are refused
	bool     stockKnown;
	uint32_t stock[2];                             // the firmware's own offsets (bits 31:21), core and cache
	int      mv;                                   // applied now, 0 = stock
	uint64_t before, want;                         // 0x610 before the first change and as we set it (want 0 = not ours)
	uint32_t drift;                                // how often something else raised 0x610 again
	uint32_t errBase, errs;
	uint32_t e0; uint64_t t0; uint32_t mwLast, mwTop;  // package energy
	char     note[96];
};
static UvState gUv;

// 1.4.27 uvguard1 (31 Dec 2026, first run of cpu-limits): on battery something outside the processor (most likely the embedded controller,
// guarding the battery) pulls PROCHOT at 57 C as soon as the load is high, in 11 of 30 looks. Each time the processor falls to its slowest and climbs
// again: 15.6 W and 1.5 GHz on average where 38 W are asked for. The brake stays as Dell made it. Instead the power limits go down a little, only
// while that happens, so that the laptop stays just below the point where it brakes; a minute without the brake gives a watt back. Never above the
// limits that are set anyway. Not for heat (85 C and up is the processor's own business). If even the lowest value does not help, the brake
// has another reason: everything back, until the charger comes or goes. Boot-arg -xpssmc-noguard: none of it.
enum { GRD_START = 28, GRD_FLOOR = 16, GRD_HOT = 85 };
struct UvGuard {
	bool     no, off;                              // switched off; gave up
	int      w, low, ac;                           // watts held now (0 = nothing), the lowest so far, power source
	uint32_t downs, hits, calm, floor, looks, brakes;
	uint64_t base, set;                            // 0x610 without us, and as we set it
};
static UvGuard gGrd;

static void wrmsr64x(uint32_t msr, uint64_t v) {
	__asm__ volatile("wrmsr" : : "c"(msr), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)));
}

// 1 locked, 0 open. A read that fails counts as locked.
static int uvLocked() {
	uint32_t lo = 0, hi = 0;
	return rdmsr_carefully(MSR_FLEX, &lo, &hi) || (lo & (1u << 20)) ? 1 : 0;
}

// One transaction with the overclocking mailbox: bit 63 = run / busy, 47:40 plane, 39:32 command going in (0x10 read,
// 0x11 write) and result coming back (0 = fine), 31:21 offset in 1/1024 V, two's complement. Only with the lock open.
static bool uvMailbox(uint32_t cmd, uint32_t plane, uint32_t data, uint32_t *out) {
	uint64_t v = 0;
	for (int pass = 0; pass < 2; pass++) {         // first: anything still running ends; second: ours
		int i = 0;
		for (; i < 100; i++) {
			v = rdmsr64x(MSR_OCMB);
			if (!(v >> 63))
				break;
			IODelay(20);
		}
		if (i == 100)
			return false;
		if (!pass)
			wrmsr64x(MSR_OCMB, (1ULL << 63) | ((uint64_t)plane << 40) | ((uint64_t)cmd << 32) | data);
	}
	if ((v >> 32) & 0xFF)
		return false;
	*out = (uint32_t)v;
	return true;
}

static uint32_t uvEncode(int mv) {                 // millivolts below stock
	uint32_t u = ((uint32_t)mv * 1024 + 500) / 1000;
	return ((0x800 - u) & 0x7FF) << 21;
}

static bool uvPlanes(uint32_t core, uint32_t cache) {   // write both, then read both back
	uint32_t r = 0, a = 0, b = 0;
	bool w0 = uvMailbox(0x11, 0, core, &r), w1 = uvMailbox(0x11, 2, cache, &r);
	return w0 && w1 && uvMailbox(0x10, 0, 0, &a) && uvMailbox(0x10, 2, 0, &b) &&
	       (a & 0xFFE00000u) == core && (b & 0xFFE00000u) == cache;
}

static uint32_t gKept;                             // 1.4.28: limits put back since the start, see uvKeep
static int uvWatts(uint64_t v, int shift) {        // rounded, for people
	unsigned pu = (unsigned)(rdmsr64x(MSR_PUNIT) & 0xF);
	return (int)((((v >> shift) & 0x7FFF) + (1u << pu >> 1)) >> pu);
}

// 1.4.26 uvlim1 (31 Dec 2026): on battery, at 60 C and with 45 / 56 W allowed, the processor did 11 to 17 W and 1.0 to 1.8 GHz in a test, and
// nothing we read said why. 0x64F does: a bit is set while that limit keeps the speed below what macOS asks for (bits 31:16: ever since the
// start). 0x65C is a limit for the whole laptop, 0x601 the peak current, and MCHBAR + 0x59A0 the chipset's own copy of 0x610, which the firmware
// and the embedded controller can lower behind it. Only reads: one a second in the timer that runs anyway, the text every 30 s.
static const struct { uint8_t bit; const char *name; } kUvWhy[] = {
	{0, "PROCHOT"}, {1, "heat"}, {4, "residency"}, {5, "average heat"}, {6, "regulator heat"}, {7, "regulator current"}, {8, "electrical"},
	{10, "long power limit"}, {11, "short power limit"}, {12, "turbo limit"}, {13, "turbo steps"} };
enum { UV_WHYS = sizeof(kUvWhy) / sizeof(kUvWhy[0]) };
struct UvWhy { uint32_t looks, n[UV_WHYS]; };
static UvWhy gWhy[3];                              // the last 30 s, and since the start: on battery, on the charger
static int gWhyAC = -1;                            // -1 not known
static IOMemoryMap *gMch;

static void uvLook() {                             // once a second, on the timer
	uint32_t lo = 0, hi = 0;
	if (!gUv.on || gUv.sleeping || rdmsr_carefully(MSR_WHY, &lo, &hi))
		return;
	gGrd.looks++;                                  // 1.4.27
	gGrd.brakes += lo & 1;
	for (int k = 0; k < 3; k++) {
		if (k && gWhyAC != k - 1)
			continue;
		gWhy[k].looks++;
		for (int i = 0; i < UV_WHYS; i++)
			gWhy[k].n[i] += (lo >> kUvWhy[i].bit) & 1;
	}
}

static void uvWhyText(char *t, size_t n, const char *when, const UvWhy &w) {
	if (!w.looks)
		return;
	char p[48];
	snprintf(p, sizeof(p), "; %s, %u looks:", when, w.looks);
	strlcat(t, p, n);
	bool any = false;
	for (int i = 0; i < UV_WHYS; i++)
		if (w.n[i]) {
			snprintf(p, sizeof(p), "%s %s %u", any ? "," : "", kUvWhy[i].name, w.n[i]);
			strlcat(t, p, n);
			any = true;
		}
	if (!any)
		strlcat(t, " nothing", n);
}

static void uvLimitText(char *t, size_t n, const char *name, bool there, uint64_t v) {
	char p[64];
	if (!there)
		snprintf(p, sizeof(p), "; %s not readable", name);
	else if (!((v >> 15) & 1) && !((v >> 47) & 1))
		snprintf(p, sizeof(p), "; %s off", name);
	else
		snprintf(p, sizeof(p), "; %s %d / %d W", name, uvWatts(v, 0), uvWatts(v, 32));
	strlcat(t, p, n);
}

static void uvWhyShow(IOService *s, IOPCIDevice *host, int ac) {   // every 30 s; host = 00:00.0, only until the map is there
	if (!gUv.on)
		return;
	if (!gMch && host) {
		uint32_t b = host->configRead32(0x48);     // MCHBAR; bit 0 = on, 32 KB, below 4 GB on this laptop
		if ((b & 1) && b != 0xFFFFFFFFu && !host->configRead32(0x4C))
			if (IOMemoryDescriptor *md = IOMemoryDescriptor::withPhysicalAddress((b & ~0x7FFFu) + 0x5000, 0x1000, kIODirectionIn)) {
				gMch = md->map(kIOMapInhibitCache | kIOMapReadOnly);
				md->release();
			}
	}
	char t[960] = "limits: processor", p[64];
	uint32_t lo = 0, hi = 0;
	snprintf(p, sizeof(p), " %d / %d W", uvWatts(rdmsr64x(MSR_PLIM), 0), uvWatts(rdmsr64x(MSR_PLIM), 32));
	strlcat(t, p, sizeof(t));
	volatile uint32_t *m = gMch ? (volatile uint32_t *)(gMch->getVirtualAddress() + 0x9A0) : nullptr;
	uvLimitText(t, sizeof(t), "chipset", m && m[0] != 0xFFFFFFFFu, m ? m[0] | (uint64_t)m[1] << 32 : 0);
	bool r = !rdmsr_carefully(MSR_PSYS, &lo, &hi);
	uvLimitText(t, sizeof(t), "whole laptop", r, lo | (uint64_t)hi << 32);
	if (!rdmsr_carefully(MSR_PEAK, &lo, &hi)) {    // 1.4.28: watts on this processor, not amperes
		if (lo & 0x1FFF)
			snprintf(p, sizeof(p), "; peak %d W", uvWatts(lo & 0x1FFF, 0));
		else
			strlcpy(p, "; peak off", sizeof(p));
		strlcat(t, p, sizeof(t));
	}
	if (gKept) {
		snprintf(p, sizeof(p), "; put back after a sleep: %u", gKept);
		strlcat(t, p, sizeof(t));
	}
	if (gGrd.no || gGrd.off)
		strlcat(t, gGrd.no ? "; brake guard switched off" : "; brake guard: did not help, off", sizeof(t));
	else if (gGrd.downs) {
		if (gGrd.w)
			snprintf(p, sizeof(p), "; brake guard: %d W now, lowest %d, lowered %u times", gGrd.w, gGrd.low, gGrd.downs);
		else
			snprintf(p, sizeof(p), "; brake guard: resting, lowest %d W, lowered %u times", gGrd.low, gGrd.downs);
		strlcat(t, p, sizeof(t));
	}
	if (rdmsr_carefully(MSR_WHY, &lo, &hi))
		strlcpy(p, "; what holds it back can't be read", sizeof(p));
	else
		snprintf(p, sizeof(p), "; held back (register %08x)", lo);
	strlcat(t, p, sizeof(t));
	uvWhyText(t, sizeof(t), "last 30 s", gWhy[0]);
	uvWhyText(t, sizeof(t), "on battery", gWhy[1]);
	uvWhyText(t, sizeof(t), "on the charger", gWhy[2]);
	s->setProperty("cpu-limits", t);
	memset(&gWhy[0], 0, sizeof(gWhy[0]));
	gWhyAC = ac;
}

static void uvPublish(IOService *s) {
	uint64_t pl = rdmsr64x(MSR_PLIM);
	int lk = uvLocked(), a = uvWatts(pl, 0), b = uvWatts(pl, 32);
	char t[260];
	snprintf(t, sizeof(t), "voltage %s%d mV%s; power limits %d / %d W (%s)%s%s", gUv.mv ? "-" : "", gUv.mv,
	         lk ? " (the BIOS setting Overclocking lock is on, so it can't change)" : "", a, b,
	         gGrd.w ? "lower for now, so that the laptop does not brake" : gUv.want ? "ours" : "the firmware's", gUv.note[0] ? "; " : "", gUv.note);
	s->setProperty("cpu-uv", t);
	s->setProperty("uv-lock", (unsigned long long)lk, 32);
	s->setProperty("uv-mv", (unsigned long long)gUv.mv, 32);
	s->setProperty("uv-pl1", (unsigned long long)a, 32);
	s->setProperty("uv-pl2", (unsigned long long)b, 32);
	s->setProperty("uv-errors", (unsigned long long)gUv.errs, 32);
}

// Corrected errors the processor counted in its own caches: banks 0-3 (each core: instruction, data, address, L2) and 6-9 (L3).
// Banks 4 and 5 report other things. The count is bits 52:38 while bit 63 says the bank holds something.
static void uvErrCpu(void *arg) {
	uint32_t banks = (uint32_t)(rdmsr64x(0x179) & 0xFF), sum = 0;
	for (uint32_t i = 0; i < 10 && i < banks; i++) {
		if (i == 4 || i == 5)
			continue;
		uint64_t st = rdmsr64x(0x401 + 4 * i);
		if (st >> 63)
			sum += 1 + (uint32_t)((st >> 38) & 0x7FFF);
	}
	__sync_fetch_and_add((volatile uint32_t *)arg, sum);
}
static uint32_t uvErrSum() {
	volatile uint32_t sum = 0;
	mp_rendezvous_no_intrs(uvErrCpu, (void *)&sum);
	return sum;
}

// ---- the functions below run with gUv.lock held
static bool uvVoltage(int mv) {                    // 0 = the firmware's own offsets
	if (uvLocked()) {                              // nothing was written, or a sleep locked it again and reset it
		gUv.mv = 0;
		return mv == 0;
	}
	if (!gUv.stockKnown) {
		uint32_t a = 0, b = 0;
		if (!uvMailbox(0x10, 0, 0, &a) || !uvMailbox(0x10, 2, 0, &b))
			return false;
		gUv.stock[0] = a & 0xFFE00000u;
		gUv.stock[1] = b & 0xFFE00000u;
		gUv.stockKnown = true;
	}
	if (mv && uvPlanes(uvEncode(mv), uvEncode(mv))) {
		gUv.mv = mv;
		return true;
	}
	bool ok = false;
	for (int i = 0; i < 3 && !ok; i++)
		ok = uvPlanes(gUv.stock[0], gUv.stock[1]);
	if (ok)
		gUv.mv = 0;
	return ok && !mv;
}

// 1.4.28 uvwake1 (31 Dec 2026, bundle 173409): Dell's firmware sets the peak limit (0x601, 90 W) and the limit for the whole laptop (0x65C,
// 45 / 130 W) at a start, but after a sleep both are off. What stood there before comes back within 30 s; no other value is ever written.
static struct UvKeep { uint32_t msr; uint64_t lock, on, seen; } gKeep[2] = {
	{MSR_PEAK, 1ULL << 31, 0x1FFF, 0}, {MSR_PSYS, 1ULL << 63, 1ULL << 15 | 1ULL << 47, 0} };
static uint32_t gKeepTries;                        // rounds since the last wake

static void uvKeep() {                             // every 30 s while awake
	bool wrote = false;
	for (UvKeep &k : gKeep) {
		uint32_t lo = 0, hi = 0;
		if (rdmsr_carefully(k.msr, &lo, &hi))
			continue;
		uint64_t v = lo | (uint64_t)hi << 32;
		if (v & k.on)
			k.seen = v;
		else if (k.seen && !(v & k.lock) && gKeepTries < 3) {   // three rounds without staying: whoever clears them wins
			wrmsr64x(k.msr, k.seen & ~k.lock);
			wrote = true;
			gKept++;
		}
	}
	gKeepTries += wrote;
}

static void grdDrop() {                            // the limits without the guard
	if (gGrd.w && rdmsr64x(MSR_PLIM) == gGrd.set)
		wrmsr64x(MSR_PLIM, gGrd.base);
	gGrd.w = 0;
}

static bool uvLimits(int a, int b) {               // 0 0 = back to what was there before
	grdDrop();
	uint64_t cur = rdmsr64x(MSR_PLIM);
	if (cur >> 63)                                 // locked until the next start: leave it
		return !a && !b;
	if (!a && !b) {
		if (gUv.want && cur == gUv.want)           // changed by someone else since: theirs stays
			wrmsr64x(MSR_PLIM, gUv.before);
		gUv.want = 0;
		return true;
	}
	if (!gUv.want || cur != gUv.want)
		gUv.before = cur;
	unsigned pu = (unsigned)(rdmsr64x(MSR_PUNIT) & 0xF);
	uint64_t base = gUv.before, p1 = (uint64_t)a << pu, p2 = (uint64_t)b << pu;
	if (p1 > (base & 0x7FFF))
		p1 = base & 0x7FFF;
	if (p2 > ((base >> 32) & 0x7FFF))
		p2 = (base >> 32) & 0x7FFF;
	if (p2 < p1)
		p2 = p1;
	uint64_t v = (base & ~0x00007FFF00007FFFULL) | p1 | (p2 << 32);
	wrmsr64x(MSR_PLIM, v);
	bool ok = rdmsr64x(MSR_PLIM) == v;
	gUv.want = ok ? v : 0;
	return ok;
}

static void uvStock() {
	grdDrop();
	if (gUv.mv && !uvVoltage(0))
		IOLog(LOGP "undervolt: the firmware's voltage could not be set again\n");
	if (gUv.want)
		uvLimits(0, 0);
}
// ----

static void uvInit(IOService *s) {
	uint32_t a = 1, b, c = 0, d;
	__asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
	char f[8];
	gUv.on = ((a >> 8) & 0xF) == 6 && (((a >> 12) & 0xF0) | ((a >> 4) & 0xF)) == 0x5E &&
	         !PE_parse_boot_argn("-xpssmc-nouv", f, sizeof(f)) && (gUv.lock = IOLockAlloc());
	gGrd.no = PE_parse_boot_argn("-xpssmc-noguard", f, sizeof(f));   // 1.4.27
	gGrd.ac = -2;
	if (!gUv.on) {
		s->setProperty("uv-lock", 2ULL, 32);
		return;
	}
	uvPublish(s);
	IOLog(LOGP "undervolt: overclocking lock %s, power limits 0x%llx\n", uvLocked() ? "on" : "off", rdmsr64x(MSR_PLIM));
}

static void uvSleep() {                            // WillSleep, and stop
	if (!gUv.on)
		return;
	IOLockLock(gUv.lock);
	gUv.sleeping = true;
	uvStock();
	IOLockUnlock(gUv.lock);
}

static void uvWake(IOService *s) {                 // HasPoweredOn (a dark wake too): stock until the helper asks again
	if (!gUv.on)
		return;
	IOLockLock(gUv.lock);
	uvStock();                                     // only when no WillSleep came first
	gUv.sleeping = false;
	gUv.t0 = 0;
	gUv.drift = 0;
	gKeepTries = 0;
	uvPublish(s);
	IOLockUnlock(gUv.lock);
}

static IOReturn uvCommand(IOService *s, const char *c, bool fullWake, char *res, size_t n) {
	int a = 0, b = 0;
	IOReturn r = kIOReturnSuccess;
	if (IOUserClient::clientHasPrivilege(current_task(), kIOClientPrivilegeAdministrator) != kIOReturnSuccess) {
		snprintf(res, n, "refused: the processor's voltage and power limits are for root only");
		return kIOReturnNotPrivileged;
	}
	if (!gUv.on) {
		snprintf(res, n, "not on this processor, or switched off with -xpssmc-nouv");
		return kIOReturnUnsupported;
	}
	IOLockLock(gUv.lock);
	bool up = !gUv.sleeping && fullWake;
	if (!strcmp(c, "uv-off")) {
		uvStock();
		gUv.note[0] = 0;
		snprintf(res, n, "voltage and power limits as the firmware set them");
		if (gUv.mv)
			r = kIOReturnIOError;
	} else if (cmdArg(c, "uv-mv", &a, nullptr)) {
		if (a > UV_MAX_MV) {
			snprintf(res, n, "refused: at most %d mV below stock", UV_MAX_MV);
			r = kIOReturnBadArgument;
		} else if (a && !up) {
			snprintf(res, n, "not now: the laptop is asleep or in a dark wake");
			r = kIOReturnNotReady;
		} else if (a && uvLocked()) {
			snprintf(res, n, "locked: the BIOS setting Overclocking lock is on");
			r = kIOReturnLockedWrite;
		} else {
			uint32_t e = a ? uvErrSum() : 0;       // what is there already doesn't count
			bool ok = uvVoltage(a);
			gUv.errBase = e;
			gUv.note[0] = 0;
			snprintf(res, n, ok ? "voltage %d mV below stock" : "%d mV below stock was not taken", a);
			r = ok ? kIOReturnSuccess : kIOReturnIOError;
		}
	} else if (cmdArg(c, "uv-watts", &a, &b)) {
		if ((a || b) && (a < UV_MIN_WATTS || b < a)) {
			snprintf(res, n, "refused: at least %d W, and the short limit not below the long one", UV_MIN_WATTS);
			r = kIOReturnBadArgument;
		} else if (a && !up) {
			snprintf(res, n, "not now: the laptop is asleep or in a dark wake");
			r = kIOReturnNotReady;
		} else {
			bool ok = uvLimits(a, b);
			gUv.drift = 0;
			gUv.mwTop = 0;
			gUv.t0 = 0;
			uint64_t v = rdmsr64x(MSR_PLIM);
			snprintf(res, n, "power limits %d / %d W%s", uvWatts(v, 0), uvWatts(v, 32), ok ? "" : " (the change was not taken)");
			r = ok ? kIOReturnSuccess : kIOReturnIOError;
		}
	} else {
		snprintf(res, n, "unknown command");
		r = kIOReturnBadArgument;
	}
	uvPublish(s);
	IOLockUnlock(gUv.lock);
	return r;
}

static void uvWatch(IOService *s, uint64_t now) {  // every 30 s while awake; now = nanoseconds
	if (!gUv.on)
		return;
	uint32_t bad = 0;
	IOLockLock(gUv.lock);
	if (!gUv.sleeping) {
		uvKeep();                                  // 1.4.28
		uint32_t e = (uint32_t)rdmsr64x(MSR_PENERGY), eu = (uint32_t)(rdmsr64x(MSR_PUNIT) >> 8) & 0x1F;
		if (gUv.t0 && now > gUv.t0) {
			uint64_t ms = (now - gUv.t0) / 1000000ULL, mj = ((uint64_t)(uint32_t)(e - gUv.e0) * 1000) >> eu;
			gUv.mwLast = ms ? (uint32_t)(mj * 1000 / ms) : 0;
			if (gUv.mwLast > gUv.mwTop)
				gUv.mwTop = gUv.mwLast;
			char t[96];
			snprintf(t, sizeof(t), "%u.%u W (average of 30 s), highest %u.%u W", gUv.mwLast / 1000, gUv.mwLast / 100 % 10,
			         gUv.mwTop / 1000, gUv.mwTop / 100 % 10);
			s->setProperty("cpu-watts", t);
		}
		gUv.e0 = e;
		gUv.t0 = now;
		uint64_t pl = gUv.want ? rdmsr64x(MSR_PLIM) : 0;
		if (gUv.want && ((pl & 0x7FFF) > (gUv.want & 0x7FFF) || ((pl >> 32) & 0x7FFF) > ((gUv.want >> 32) & 0x7FFF))) {
			// back above ours (lower than ours is fine)
			if (++gUv.drift < UV_DRIFTS)
				wrmsr64x(MSR_PLIM, gUv.want);
			else {
				gUv.want = 0;                      // something else owns it: theirs stays
				snprintf(gUv.note, sizeof(gUv.note), "something else keeps setting the power limits, so ours are off");
			}
			uvPublish(s);
		}
		if (gUv.mv) {
			uint32_t sum = uvErrSum();
			if (sum > gUv.errBase) {
				bad = sum - gUv.errBase;
				gUv.errs += bad;
				snprintf(gUv.note, sizeof(gUv.note), "back to stock: %u cache errors corrected at -%d mV", bad, gUv.mv);
				uvStock();
				uvPublish(s);
			}
			gUv.errBase = sum;
		}
	}
	IOLockUnlock(gUv.lock);
	if (bad) {
		IOLog(LOGP "undervolt: %s\n", gUv.note);
		s->messageClients(kXPSSMCUvMessage, (void *)(uintptr_t)bad, 0);
	}
}

static bool grdSet(int w) {                        // hold w watts; false = these limits can't be changed
	uint64_t cur = rdmsr64x(MSR_PLIM);
	if (gGrd.w && cur != gGrd.set)                 // changed by someone else since: that is the new base
		gGrd.w = 0;
	if (!gGrd.w) {
		if ((cur >> 63) || !((cur >> 15) & 1) || !((cur >> 47) & 1))
			return false;
		gGrd.base = cur;
	}
	int top = uvWatts(gGrd.base, 32);
	if (w >= top)                                  // 1.4.28: the first step has to change something
		w = top - 2;
	uint64_t a = (uint64_t)w << (unsigned)(rdmsr64x(MSR_PUNIT) & 0xF), p1 = gGrd.base & 0x7FFF, p2 = (gGrd.base >> 32) & 0x7FFF;
	uint64_t v = (gGrd.base & ~0x00007FFF00007FFFULL) | (a < p1 ? a : p1) | ((a < p2 ? a : p2) << 32);
	wrmsr64x(MSR_PLIM, v);
	if (rdmsr64x(MSR_PLIM) != v)
		return false;
	gGrd.w = w;
	gGrd.set = v;
	if (!gGrd.low || w < gGrd.low)
		gGrd.low = w;
	return true;
}

static bool uvGuardAsks() {                        // 1.4.28: does it matter now whether the charger is in?
	return gUv.on && !gGrd.no && (gGrd.brakes || gGrd.w || gGrd.off);
}

static void uvGuard(IOService *s, int ac, int temp) {   // every 5 s while awake, on the timer
	if (!gUv.on || gGrd.no)
		return;
	IOLockLock(gUv.lock);
	uint32_t n = gGrd.looks, b = gGrd.brakes;
	int was = gGrd.w;
	gGrd.looks = gGrd.brakes = 0;
	if (gUv.sleeping)
		;
	else if (ac != gGrd.ac) {                      // charger in or out: another limit, so start again
		grdDrop();
		gGrd.ac = ac;
		gGrd.off = false;
		gGrd.hits = gGrd.calm = gGrd.floor = 0;
	} else if (gGrd.off || !n)
		;
	else if (b && temp > 0 && temp < GRD_HOT) {
		gGrd.calm = 0;
		if (gGrd.w > GRD_FLOOR || (!gGrd.w && ++gGrd.hits >= 2)) {   // the first time only when it comes twice within half a minute
			if (grdSet(!gGrd.w ? GRD_START : gGrd.w - 2 > GRD_FLOOR ? gGrd.w - 2 : GRD_FLOOR))
				gGrd.downs++;
			else {
				grdDrop();
				gGrd.off = true;
			}
		} else if (gGrd.w && ++gGrd.floor >= 6) {
			grdDrop();
			gGrd.off = true;
		}
	} else if (!b && ++gGrd.calm >= (gGrd.w ? 12u : 6u)) {
		gGrd.calm = gGrd.hits = gGrd.floor = 0;
		if (gGrd.w && (gGrd.w + 1 >= uvWatts(gGrd.base, 32) || !grdSet(gGrd.w + 1)))
			grdDrop();
	}
	if (gGrd.w != was)
		uvPublish(s);
	IOLockUnlock(gUv.lock);
}

static void uvStop() {                             // the timer and the power notifier are gone
	uvSleep();
	OSSafeReleaseNULL(gMch);
	if (gUv.lock) {
		gUv.on = false;
		IOLockFree(gUv.lock);
		gUv.lock = nullptr;
	}
}

#endif
