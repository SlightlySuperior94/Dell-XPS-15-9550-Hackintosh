// XPSRC6Fix: the graphics chip's deep idle (RC6) comes back after a sleep on the XPS 15 9550, and a false alarm no longer ends it.
//
// The why and every decision are in rc6fix.h. This file only connects them to Apple's driver through Lilu:
//   AppleIntelFramebufferController::secureDisableRC6            replaced by rc6::onAlarm
//   AppleIntelFramebufferController::enableRenderStandbyFlow     passed on unless RC6 is held off
//   AppleIntelFramebufferController::updateRenderStandbyFlow     the same
//   AppleIntelFramebufferController::initPMRegisters             ends the hold, then passed on
// All four or none. Registers are read and written through Apple's own ReadRegister32 / WriteRegister32, as WhateverGreen does.
// Nothing is written to NVRAM or disk. The counters are in the property "xps-rc6fix" on the graphics device (Release too);
// a kernel log line only with -liludbgall or -xrc6dbg. Off switch: boot-arg -xrc6off.
#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include <Headers/kern_devinfo.hpp>
#include <IOKit/IOLib.h>
#include <IOKit/IORegistryEntry.h>
#include <kern/thread_call.h>
#include <kern/clock.h>
#include <libkern/OSAtomic.h>
#include "rc6fix.h"

#define MODULE_SHORT "xrc6"

static const char *pathSKLFb[] {"/System/Library/Extensions/AppleIntelSKLGraphicsFramebuffer.kext/Contents/MacOS/AppleIntelSKLGraphicsFramebuffer"};
static const char *pathKBLFb[] {"/System/Library/Extensions/AppleIntelKBLGraphicsFramebuffer.kext/Contents/MacOS/AppleIntelKBLGraphicsFramebuffer"};
static KernelPatcher::KextInfo kexts[] {
	{"com.apple.driver.AppleIntelKBLGraphicsFramebuffer", pathKBLFb, arrsize(pathKBLFb), {}, {}, KernelPatcher::KextInfo::Unloaded},
	{"com.apple.driver.AppleIntelSKLGraphicsFramebuffer", pathSKLFb, arrsize(pathSKLFb), {}, {}, KernelPatcher::KextInfo::Unloaded},
};

static mach_vm_address_t orgSecureDisableRC6, orgEnableFlow, orgUpdateFlow, orgInitPM;
static uint32_t (*fbRead)(void *that, unsigned long reg);
static void (*fbWrite)(void *that, unsigned long reg, uint32_t value);
static void *controller;
static rc6::State state;
static thread_call_t publishCall;
static IORegistryEntry *igpu;
static bool verbose;
static volatile UInt32 publishPending;
static const char *routedText = "not routed yet";

static uint32_t ioRd(void *, uint32_t reg) { return fbRead(controller, reg); }
static void ioWr(void *, uint32_t reg, uint32_t value) { fbWrite(controller, reg, value); }
static void ioDelay(void *, uint32_t us) { IODelay(us); }
static uint64_t ioNowMs(void *) {
	uint64_t t, ns;
	clock_get_uptime(&t);
	absolutetime_to_nanoseconds(t, &ns);
	return ns / 1000000;
}
static const rc6::Io io {nullptr, ioRd, ioWr, ioDelay, ioNowMs};

// Thread context only.
static void publish(thread_call_param_t, thread_call_param_t) {
	publishPending = 0;
	if (!igpu) {
		auto info = DeviceInfo::create();
		if (info) {
			if (info->videoBuiltin) { igpu = info->videoBuiltin; igpu->retain(); }
			DeviceInfo::deleter(info);
		}
		if (!igpu) return;
	}
	rc6::Last l;
	uint32_t a, f, r, u, n, k, b, q;
	do {
		q = state.seq;
		l = state.last; a = state.alarms; f = state.falseAlarms; r = state.real; u = state.unverified;
		n = state.inits; k = state.skipped; b = state.blocked;
	} while ((q & 1) || q != state.seq);
	// Not a table of strings: clang turns one into offsets between sections, which the kext packer (mkkext.py) refuses.
	const char *verdict = "none";
	if (l.verdict == rc6::FalseAlarm) verdict = "false alarm, nothing switched off";
	else if (l.verdict == rc6::Real) verdict = "real, RC6 off until the next wake";
	else if (l.verdict == rc6::Unverified) verdict = "could not wake the chip to check, RC6 off until the next wake";
	char s[420];
	if (a)
		snprintf(s, sizeof(s), "%s; alarms %u: false %u, real %u, unchecked %u; RC6 held off now: %s; starts and wakes %u, enables skipped %u; "
			"last alarm %llu s after the start or wake: %s; held awake then GT %04x, render %04x, media %04x; "
			"after our own wake (%u us) context %08x, RC control %08x",
			routedText, a, f, r, u, b ? "yes" : "no", n, k, l.sinceInitMs / 1000, verdict,
			l.ackGT & 0xffff, l.ackRender & 0xffff, l.ackMedia & 0xffff, l.waitedUs, l.ctx, l.rcBefore);
	else
		snprintf(s, sizeof(s), "%s; alarms 0; starts and wakes %u", routedText, n);
	igpu->setProperty("xps-rc6fix", s);
	if (verbose) SYSLOG(MODULE_SHORT, "%s", s);
}

// Safe from any context. At most one property write a second, however often the alarm fires.
static void wantPublish() {
	if (!publishCall || !OSCompareAndSwap(0, 1, &publishPending)) return;
	uint64_t deadline;
	clock_interval_to_deadline(1, kSecondScale, &deadline);
	thread_call_enter_delayed(publishCall, deadline);
}

// May run where sleeping is not allowed: registers, busy waits and counters only.
static void wrapSecureDisableRC6(void *that) {
	controller = that;
	rc6::onAlarm(state, io);
	wantPublish();
}

static void wrapEnableFlow(void *that) {
	controller = that;
	if (rc6::mayEnable(state))
		FunctionCast(wrapEnableFlow, orgEnableFlow)(that);
}

static void wrapUpdateFlow(void *that) {
	controller = that;
	if (rc6::mayEnable(state))
		FunctionCast(wrapUpdateFlow, orgUpdateFlow)(that);
}

static void wrapInitPM(void *that) {
	controller = that;
	rc6::onInit(state, io);
	FunctionCast(wrapInitPM, orgInitPM)(that);
	wantPublish();
}

static void onKext(void *, KernelPatcher &patcher, size_t index, mach_vm_address_t address, size_t size) {
	for (size_t i = 0; i < arrsize(kexts); i++) {
		if (kexts[i].loadIndex != index) continue;
		// The two register functions first: without them nothing is routed.
		KernelPatcher::SolveRequest solve[] {
			{"__ZN31AppleIntelFramebufferController14ReadRegister32Em", fbRead},
			{"__ZN31AppleIntelFramebufferController15WriteRegister32Emj", fbWrite},
		};
		if (!patcher.solveMultiple(index, solve, arrsize(solve), address, size)) {
			patcher.clearError();
			routedText = "off: Apple's register functions not found";
			wantPublish();
			return;
		}
		KernelPatcher::RouteRequest routes[] {
			// secureDisableRC6 stays last: the three before it only pass calls on until it is routed too. If Lilu stops
			// half way, the driver therefore behaves exactly as Apple's.
			{"__ZN31AppleIntelFramebufferController15initPMRegistersEv", wrapInitPM, orgInitPM},
			{"__ZN31AppleIntelFramebufferController23enableRenderStandbyFlowEv", wrapEnableFlow, orgEnableFlow},
			{"__ZN31AppleIntelFramebufferController23updateRenderStandbyFlowEv", wrapUpdateFlow, orgUpdateFlow},
			{"__ZN31AppleIntelFramebufferController16secureDisableRC6Ev", wrapSecureDisableRC6, orgSecureDisableRC6},
		};
		// All four must be there before one is touched.
		mach_vm_address_t at[arrsize(routes)];
		for (size_t j = 0; j < arrsize(routes); j++) {
			at[j] = patcher.solveSymbol<mach_vm_address_t>(index, routes[j].symbol, address, size);
			if (!at[j]) {
				patcher.clearError();
				routedText = "off: one of the four driver functions not found";
				wantPublish();
				return;
			}
		}
		// Apple builds this driver with a counter instruction (inc [rip+x]) after the pushes of every function. Lilu copies the first
		// 5 to 16 bytes of a routed function elsewhere and blanks that instruction only if it is among the first five. Blank it
		// wherever it sits in the part that can be copied, so that a differently built driver is as safe as the one that was read.
		for (auto a : at)
			patcher.eraseCoverageInstPrefix(a, 10, 21);	// 21 = Lilu's longest jump (14 bytes) + the longest instruction that can straddle its end
		if (!patcher.routeMultiple(index, routes, arrsize(routes), address, size)) {
			patcher.clearError();
			routedText = "off: Lilu could not route all four functions, the driver behaves as Apple's";
		} else
			routedText = "routed 4 of 4";
		wantPublish();
		return;
	}
}

static void pluginStart() {
	verbose = checkKernelArgument("-liludbgall") || checkKernelArgument("-xrc6dbg");
	publishCall = thread_call_allocate(publish, nullptr);
	auto err = lilu.onKextLoad(kexts, arrsize(kexts), onKext);
	if (err != LiluAPI::Error::NoError) {	// never a panic: without this kext the driver behaves as Apple's
		routedText = "off: Lilu refused the request to watch Apple's driver";
		wantPublish();
	}
}

static const char *bootargOff[] {"-xrc6off"};
static const char *bootargDebug[] {"-xrc6dbg"};
static const char *bootargBeta[] {"-xrc6beta"};

PluginConfiguration ADDPR(config) {
	xStringify(PRODUCT_NAME),
	parseModuleVersion(xStringify(MODULE_VERSION)),
	LiluAPI::AllowNormal,
	bootargOff, arrsize(bootargOff),
	bootargDebug, arrsize(bootargDebug),
	bootargBeta, arrsize(bootargBeta),
	KernelVersion::Sequoia,
	KernelVersion::Tahoe,
	pluginStart
};
