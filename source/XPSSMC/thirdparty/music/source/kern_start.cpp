// XPSMusicFix: Apple Music plays through macOS's own software key exchange on the XPS 15 9550.
//
// macOS 26's AppleGVA (flow_KE1) asks the graphics chip's video engine for the music key exchange, which goes to the Intel
// Management Engine. This laptop's engine refuses it (OSStatus -15842), so nothing plays. When AppleGVA finds no IOVARendererID it
// drops the accelerator (LoadAllGPUAccelerators), flow_KE1 cannot be made, and the caller uses the software method, as it does
// on models without one. So the video engine's properties are hidden from the Music app only. Every other app reads
// them as before and keeps hardware video. Videos inside Music are decoded by the processor.
//
// Nothing is written: no NVRAM, no registry, no other process. Off switch: boot-arg -xmusicoff.
#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include <sys/proc.h>
#include "hide.h"

#define MODULE_SHORT "xmusic"

static mach_vm_address_t orgGetProperty, orgFilterProperties;
static int hidden, seen;

static bool isMusic() {
	char n[64] {};
	proc_selfname(n, sizeof(n));
	return isMusicName(n);
}

// Not 0 = the read is refused and the app sees no such property.
static int wrapGetProperty(void *cred, void *entry, const char *name) {
	if (isVideoEngineKey(name) && isMusic()) {
		if (__atomic_fetch_add(&hidden, 1, __ATOMIC_RELAXED) < 4)
			SYSLOG(MODULE_SHORT, "hid %s from Music", name);
		return EPERM;
	}
	return FunctionCast(wrapGetProperty, orgGetProperty)(cred, entry, name);
}

// Not 0 = when all properties are read at once, each one is put to wrapGetProperty first.
static int wrapFilterProperties(void *cred, void *entry) {
	int r = FunctionCast(wrapFilterProperties, orgFilterProperties)(cred, entry);
	if (r || !isMusic()) return r;
	if (__atomic_fetch_add(&seen, 1, __ATOMIC_RELAXED) == 0)
		SYSLOG(MODULE_SHORT, "Music reads whole property lists, filtering them");
	return 1;
}

static void pluginStart() {
	auto err = lilu.onPatcherLoad([](void *, KernelPatcher &patcher) {
		// The filter goes in first: on its own it changes nothing.
		KernelPatcher::RouteRequest filter("_mac_iokit_check_filter_properties", wrapFilterProperties, orgFilterProperties);
		if (!patcher.routeMultipleLong(KernelPatcher::KernelID, &filter, 1)) {
			SYSLOG(MODULE_SHORT, "could not route the property list check");
			patcher.clearError();
		}
		KernelPatcher::RouteRequest get("_mac_iokit_check_get_property", wrapGetProperty, orgGetProperty);
		if (!patcher.routeMultipleLong(KernelPatcher::KernelID, &get, 1)) {
			SYSLOG(MODULE_SHORT, "could not route the property check, Music is left as it was");
			patcher.clearError();
		} else
			SYSLOG(MODULE_SHORT, "ready");
	});
	if (err != LiluAPI::Error::NoError)		// never a panic: without this driver only Music is affected
		SYSLOG(MODULE_SHORT, "Lilu refused the patcher callback (%d), Music is left as it was", (int)err);
}

static const char *bootargOff[] {"-xmusicoff"};
static const char *bootargDebug[] {"-xmusicdbg"};
static const char *bootargBeta[] {"-xmusicbeta"};

PluginConfiguration ADDPR(config) {
	xStringify(PRODUCT_NAME),
	parseModuleVersion(xStringify(MODULE_VERSION)),
	LiluAPI::AllowNormal,
	bootargOff, arrsize(bootargOff),
	bootargDebug, arrsize(bootargDebug),
	bootargBeta, arrsize(bootargBeta),
	KernelVersion::Tahoe,
	KernelVersion::Tahoe,
	pluginStart
};
