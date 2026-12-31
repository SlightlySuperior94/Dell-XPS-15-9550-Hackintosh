//  XPSSMC_epp.h - Speed Shift's energy preference under load on battery, held by macOS itself
//
//  1.4.29 epp1 (31 Dec 2026, owner). In the place of IntelSpeedShiftEPP, own code.
//  - What was wrong: macOS writes its own preference (128) with every change of speed, so a value written into MSR 0x774 from outside
//    is gone within seconds, and writing it again every 15 s helps for some of them only.
//  - macOS has a setting for exactly this: the number behind the sysctl machdep.xcpm.epp_override. When it isn't 0, macOS writes it
//    in the place of its own value whenever the processor may run at full speed (read in Apple's 26.7.3 kernel and run in an
//    emulator). The sysctl can't be written from a program, so the number is found through the kernel's list of sysctls: no address
//    in here, and nothing is written when a name or a type is different.
//  - When: on battery, after 10 s with 12 W or more in the processor. At 176 it then holds 2.6 GHz on all cores (2.7 on one) at 18 W;
//    at 128 it swung between 2.2 and 2.55 GHz at 19 to 21 W, because the laptop braked it (bundle 233434). Short bursts keep
//    their full speed. Back to macOS's own value after 30 s below 8 W, and within 5 s of the charger.
//  - In Low Power Mode macOS caps the speed itself and uses its own value; so nothing is set then.
//  - macOS stays the only one that writes the register, except once on the way back: threads under steady load would keep 176.
//  - Seen not to hold in the first minute: off until the next start. IntelSpeedShiftEPP beside it does no harm (same value).
//  1.4.30 epp2 (1 Jan 2027): in the first log (20270101-010627) it was "off". macOS switches Speed Shift on when X86PlatformPlugin
//    comes, some 8 s into the start, and the only look was before that. Now it looks again every 5 s for 5 minutes.
//  Property cpu-speedshift (text). Boot-arg xpssmc-epp=<1..255> another value, xpssmc-epp=0 none of it.
//
#ifndef XPSSMC_EPP_H
#define XPSSMC_EPP_H

#include <sys/sysctl.h>
SYSCTL_DECL(_machdep);                             // kpi.bsd

enum { EPP_LOAD = 176, EPP_HOT = 12000, EPP_COOL = 8000 };       // milliwatts
static struct EppState {
	volatile int *var;                             // the kernel's number, once found
	int      want, own;                            // ours; macOS's own (the highest seen: with the disk busy it uses 32)
	bool     set, ready, seen;                     // seen: own is known
	uint8_t  tries, hot, cool;
	uint32_t e0; uint64_t t0, since;               // package energy; when it was set
	uint32_t times, secs, held, disk, missed;
	const char *off;                               // why not, nullptr = in use
} gEpp;

static struct sysctl_oid *eppOid(struct sysctl_oid_list *l, const char *name, int type) {
	struct sysctl_oid *o;
	SLIST_FOREACH(o, l, oid_link)
		if (o->oid_name && !strcmp(o->oid_name, name))
			return (o->oid_kind & CTLTYPE) == type && o->oid_arg1 ? o : nullptr;
	return nullptr;
}

static void eppFind() {
	uint32_t a = 1, b, c = 0, d;
	__asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
	bool cpu = ((a >> 8) & 0xF) == 6 && (((a >> 12) & 0xF0) | ((a >> 4) & 0xF)) == 0x5E;
	a = 6; c = 0;
	__asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
	uint32_t v = EPP_LOAD;
	bool again = false;                            // may still change during the start
	gEpp.off = nullptr;
	if (PE_parse_boot_argn("xpssmc-epp", &v, sizeof(v)) && (!v || v > 255))
		gEpp.off = "switched off";
	else if (!cpu || !(a & (1u << 7)))
		gEpp.off = "not with this processor";
	else if (version_major != 25)                  // read in macOS 26's kernel only
		gEpp.off = "not on this macOS";
	else if ((again = !(rdmsr64x(0x770) & 1)))
		gEpp.off = "Speed Shift is not on";
	else {
		struct sysctl_oid *x = eppOid(&sysctl__machdep_children, "xcpm", CTLTYPE_NODE);
		struct sysctl_oid *o = x ? eppOid((struct sysctl_oid_list *)x->oid_arg1, "epp_override", CTLTYPE_INT) : nullptr;
		if (o && o->oid_handler == sysctl_handle_int && !*(volatile int *)o->oid_arg1) {
			gEpp.var = (volatile int *)o->oid_arg1;
			gEpp.want = (int)v;
		} else {
			gEpp.off = "macOS's setting was not found, or is in use";
			again = true;
		}
	}
	gEpp.ready = !again || ++gEpp.tries >= 60;     // else once more in 5 s
}

static void eppBackCpu(void *) {
	uint64_t rq = rdmsr64x(0x774);
	if (((rq >> 24) & 0xFF) == (uint64_t)gEpp.want)
		wrmsr64x(0x774, (rq & ~0xFF000000ULL) | (uint64_t)gEpp.own << 24);
}

static void eppSet(bool on, uint64_t now) {
	if (on == gEpp.set)
		return;
	*gEpp.var = on ? gEpp.want : 0;
	if (on) {
		gEpp.times++;
		gEpp.since = now;
	} else {
		mp_rendezvous_no_intrs(eppBackCpu, nullptr);
		gEpp.secs += (uint32_t)((now - gEpp.since) / 1000000000ULL);
	}
	gEpp.set = on;
	gEpp.hot = gEpp.cool = 0;
}

static void eppShow(IOService *s, uint64_t now) {
	char t[200];
	if (gEpp.off && !gEpp.times)
		snprintf(t, sizeof(t), "off: %s", gEpp.off);
	else {
		uint32_t sec = gEpp.secs + (gEpp.set ? (uint32_t)((now - gEpp.since) / 1000000000ULL) : 0);
		snprintf(t, sizeof(t), "%s; macOS's own %d, under load on battery %d; used %u times, %u s; there in %u of %u looks, disk busy %u",
		         gEpp.off ? gEpp.off : gEpp.set ? "in use now" : "resting", gEpp.own, gEpp.want, gEpp.times, sec, gEpp.held,
		         gEpp.held + gEpp.missed, gEpp.disk);
	}
	s->setProperty("cpu-speedshift", t);
}

static bool eppAsks() {                            // does it matter now whether the charger is in?
	return gEpp.set || gEpp.hot;
}

static void eppTick(IOService *s, int ac, uint64_t now) {        // every 5 s while awake, on the timer; now = nanoseconds
	bool first = !gEpp.ready;
	if (first)
		eppFind();
	if (!gEpp.var || gEpp.off) {
		if (first && (gEpp.ready || gEpp.tries == 1))
			eppShow(s, now);
		return;
	}
	uint32_t e = (uint32_t)rdmsr64x(MSR_PENERGY), eu = (uint32_t)(rdmsr64x(MSR_PUNIT) >> 8) & 0x1F, mw = 0;
	uint64_t ms = gEpp.t0 && now > gEpp.t0 ? (now - gEpp.t0) / 1000000ULL : 0;
	bool known = ms >= 1000 && ms < 20000;         // not across a sleep
	if (known)
		mw = (uint32_t)((((uint64_t)(uint32_t)(e - gEpp.e0) * 1000) >> eu) * 1000 / ms);
	gEpp.e0 = e;
	gEpp.t0 = now;
	uint64_t rq = rdmsr64x(0x774);
	int epp = (int)((rq >> 24) & 0xFF);
	uint32_t top = (uint32_t)rdmsr64x(0x771) & 0xFF;
	bool full = ((rq >> 8) & 0xFF) >= top, asked = full && ((rq >> 16) & 0xFF) >= top;   // not full: Low Power Mode, or too hot
	bool was = gEpp.set;
	if (!gEpp.set) {
		if (epp != gEpp.want && epp >= gEpp.own) {     // ours = still there from before, or IntelSpeedShiftEPP is loaded too
			gEpp.own = epp;
			gEpp.seen = true;
		}
		gEpp.hot = known && ac == 0 && full && mw >= EPP_HOT ? gEpp.hot + 1 : 0;
		if (gEpp.hot >= 2 && gEpp.seen && gEpp.own < gEpp.want)
			eppSet(true, now);
	} else {
		if (asked) {
			if (epp == gEpp.want)
				gEpp.held++;
			else if (epp < gEpp.own)
				gEpp.disk++;
			else
				gEpp.missed++;
		}
		if (known)
			gEpp.cool = mw < EPP_COOL ? gEpp.cool + 1 : 0;
		if (gEpp.missed >= 12 && !gEpp.held)
			gEpp.off = "off: it does not hold on this macOS";
		if (ac != 0 || !full || gEpp.cool >= 6 || gEpp.off)
			eppSet(false, now);
	}
	static uint8_t n;
	if (first || gEpp.set != was || (gEpp.set && ++n % 6 == 0))
		eppShow(s, now);
}

static void eppStop() {                            // the timer is gone
	if (gEpp.var)
		eppSet(false, gEpp.t0 > gEpp.since ? gEpp.t0 : gEpp.since);
	gEpp.var = nullptr;
}

#endif
