// XPSTBWake: the screen of the XPS 15 9550 comes back up to a second sooner after sleep. The why is in tbwake.h.
//   IOThunderboltConnectionManager::lateSleepPhase2   first asks Apple's own getDevicesConnectedState, then passed on
//   IOThunderboltSwitch::wakeAllPorts                 its one IOSleep(1000) is led to tbw::wait
// Both or none. Nothing is written to the chip, NVRAM or disk; no timer. Result: property "xps-tbwake" on the Thunderbolt
// controller (8086:1575), and "xps-tbwake-hook" on this kext's own node. A kernel log line only with -liludbgall or -xtbwdbg. Off switch: boot-arg -xtbwoff.
#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IODeviceMemory.h>
#include "tbwake.h"

#define MODULE_SHORT "xtbw"

static const char *path[] {"/System/Library/Extensions/IOThunderboltFamily.kext/Contents/MacOS/IOThunderboltFamily"};
static KernelPatcher::KextInfo kexts[] {
	// {true}: also when it is loaded already as Lilu begins to listen. It is in the boot collection; 1.0.0 missed it for that
	// reason (bundle 212321: two wakes, nothing hooked). NVMeFix does the same for IONVMeFamily.
	{"com.apple.iokit.IOThunderboltFamily", path, arrsize(path), {true}, {}, KernelPatcher::KextInfo::Unloaded},
};

static tbw::State state;
static mach_vm_address_t orgLateSleep;
static bool (*connected)(void *that, bool *yes);
static bool verbose;
static const char *hook = "off: the driver was never seen";

// What the hook did, on this kext's own node. It can come before that node exists, so every sleep says it again.
static void tell(const char *s) {
	if (s) hook = s;
	if (ADDPR(selfInstance)) ADDPR(selfInstance)->setProperty("xps-tbwake-hook", hook);
	if (s) SYSLOG_COND(verbose, MODULE_SHORT, "%s", s);
}

struct Chip { IOService *nhi; IOMemoryMap *map; volatile uint32_t *reg; };

static bool ioRead(void *ctx, uint32_t *v) {
	auto c = static_cast<Chip *>(ctx);
	if (!c->reg) return false;
	*v = *c->reg;
	return true;
}
static void ioSleep(void *, uint32_t ms) { IOSleep(ms); }

static void openChip(Chip &c) {
	auto match = IOService::nameMatching("pci8086,1575");
	if (!match) return;
	auto it = IOService::getMatchingServices(match);
	match->release();
	if (!it) return;
	c.nhi = OSDynamicCast(IOService, it->getNextObject());
	if (c.nhi) c.nhi->retain();
	it->release();
	if (!c.nhi) return;
	auto mem = c.nhi->getDeviceMemoryWithIndex(0);
	c.map = mem ? mem->map() : nullptr;
	if (c.map && c.map->getLength() >= tbw::FwStatus + 4)
		c.reg = reinterpret_cast<volatile uint32_t *>(c.map->getVirtualAddress() + tbw::FwStatus);
}

// Called by Apple's driver with its gate open, on a thread that may sleep.
static void wrapWait(unsigned ms) {
	Chip c {};
	openChip(c);
	const tbw::Io io {&c, ioRead, ioSleep};
	tbw::wait(state, io, ms);
	const char *why = "nothing connected and its firmware was up";
	if (state.why == tbw::Connected) why = "full wait, something was connected";
	else if (state.why == tbw::NotAsked) why = "full wait, not known what was connected";
	else if (state.why == tbw::NoChip) why = "full wait, the chip's registers were not reachable";
	else if (state.why == tbw::Late) why = "full wait, its firmware was not up sooner";
	char s[200];
	snprintf(s, sizeof(s), "wakes %u, shortened %u; last wait %u of %u ms: %s (status %08x)",
		state.waits, state.shortened, state.waited, ms, why, state.status);
	if (c.nhi) c.nhi->setProperty("xps-tbwake", s);
	else if (ADDPR(selfInstance)) ADDPR(selfInstance)->setProperty("xps-tbwake", s);
	if (verbose) SYSLOG(MODULE_SHORT, "%s", s);
	if (c.map) c.map->release();
	if (c.nhi) c.nhi->release();
}

static void wrapLateSleep(void *that) {
	tell(nullptr);
	bool yes = true;
	yes = connected(that, &yes) || yes;
	state.link = yes ? tbw::Something : tbw::Nothing;
	FunctionCast(wrapLateSleep, orgLateSleep)(that);
}

static void onKext(void *, KernelPatcher &patcher, size_t index, mach_vm_address_t address, size_t size) {
	if (kexts[0].loadIndex != index) return;
	auto wake = patcher.solveSymbol<mach_vm_address_t>(index, "__ZN19IOThunderboltSwitch12wakeAllPortsEv", address, size);
	auto next = patcher.solveSymbol<mach_vm_address_t>(index, "__ZN19IOThunderboltSwitch20wakeAllPortsInternalEv", address, size);
	connected = patcher.solveSymbol<decltype(connected)>(index, "__ZN30IOThunderboltConnectionManager24getDevicesConnectedStateEPb", address, size);
	patcher.clearError();
	if (!wake || !connected || next <= wake || next - wake > 0x2000) {
		tell("off: functions not found");
		return;
	}
	auto off = tbw::findWait(reinterpret_cast<const uint8_t *>(wake), static_cast<uint32_t>(next - wake));
	int64_t rel = static_cast<int64_t>(reinterpret_cast<mach_vm_address_t>(wrapWait) - (wake + off + 10));
	if (!off || rel != static_cast<int32_t>(rel)) {
		tell("off: the wait not found once, or out of reach");
		return;
	}
	// First the question at sleep: without its answer the wait stays Apple's full second.
	KernelPatcher::RouteRequest route {"__ZN30IOThunderboltConnectionManager15lateSleepPhase2Ev", wrapLateSleep, orgLateSleep};
	if (!patcher.routeMultiple(index, &route, 1, address, size)) {
		patcher.clearError();
		tell("off: Lilu could not route");
		return;
	}
	if (MachInfo::setKernelWriting(true, KernelPatcher::kernelWriteLock) == KERN_SUCCESS) {
		*reinterpret_cast<volatile int32_t *>(wake + off + 6) = static_cast<int32_t>(rel);
		MachInfo::setKernelWriting(false, KernelPatcher::kernelWriteLock);
		tell("on");
	} else tell("off: the driver's code could not be changed");
}

static void pluginStart() {
	verbose = checkKernelArgument("-liludbgall") || checkKernelArgument("-xtbwdbg");
	lilu.onKextLoad(kexts, arrsize(kexts), onKext);	// refused: the driver stays as Apple's
}

static const char *bootargOff[] {"-xtbwoff"};
static const char *bootargDebug[] {"-xtbwdbg"};
static const char *bootargBeta[] {"-xtbwbeta"};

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
