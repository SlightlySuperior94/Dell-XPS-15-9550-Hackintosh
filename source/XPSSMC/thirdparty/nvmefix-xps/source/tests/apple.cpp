// Runs the driver's own set-up and wake retry against Apple's real IONVMeFamily, loaded into this process, with a
// simulated SSD behind its register functions. Usage: apple <prefix from flat.py> <load address>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <stdatomic.h>
#include <sys/mman.h>
#include <uuid/uuid.h>
extern "C" {
#include "hde64.h"
}
#include "nvme.h"
#include "drive_profile.hpp"
#include "enable_retry.hpp"
using mach_vm_address_t = uint64_t;
using IOReturn = int;
constexpr int kIOReturnSuccess = 0;
#define assertf(c, ...) assert(c)
std::vector<std::string> logs;
template <typename... A> void say(const char*, const char* f, A... a) { char t[400]; snprintf(t, sizeof(t), f, a...); logs.push_back(t); }
#define SYSLOG(...) say(__VA_ARGS__)
#define DBGLOG(...) ((void)0)
#define DBGLOG_COND(...) ((void)0)
namespace Log { constexpr const char *Plugin = "", *APST = "", *PM = "", *Feature = "", *Disasm = ""; }
template <typename T> T& getMember(void* that, size_t off) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(that) + off); }
template <typename T, size_t N> constexpr size_t arrsize(const T (&)[N]) { return N; }
struct Disassembler { static size_t hdeDisasm(mach_vm_address_t code, hde64s* hs) { return hde64_disasm(reinterpret_cast<void*>(code), hs); } };
enum KernelVersion { Ventura = 22, Sonoma = 23 };
int kernelVersion = 25;
KernelVersion getKernelVersion() { return static_cast<KernelVersion>(kernelVersion); }

std::map<std::string, uint64_t> symbols;
uint64_t kernelTable[1024];
bool kernelSymbols = true;
struct KernelPatcher {
	static constexpr size_t KernelID = 0;
	void clearError() {}
	mach_vm_address_t solveSymbol(size_t id, const char* name) {
		if (id == KernelID) {
			if (!kernelSymbols) return 0;
			if (!strcmp(name, "__ZTV9IOService")) return reinterpret_cast<uint64_t>(kernelTable);
			return symbols.count(name) ? symbols[name] : 0;
		}
		return symbols.count(name) ? symbols[name] : 0;
	}
	mach_vm_address_t routeFunction(mach_vm_address_t, mach_vm_address_t, bool) { abort(); }
	template <typename T> static bool routeVirtual(void* obj, size_t off, T func, T* orgFunc = nullptr) {   // as in Lilu
		auto vt = obj ? reinterpret_cast<T**>(obj)[0] : nullptr;
		if (!vt || vt[off] == func) return false;
		if (orgFunc) *orgFunc = vt[off];
		vt[off] = func;
		return true;
	}
};
struct IOPCIAddressSpace {};
struct IOPCIDevice { uint32_t configRead32(IOPCIAddressSpace, uint8_t); void retain() {} };
static IOPCIAddressSpace configSpace(IOPCIDevice*, uint64_t) { return {}; }
struct IOMemoryDescriptor; struct IOBufferMemoryDescriptor; struct IOFilterInterruptEventSource;
struct IOService;
IOPCIDevice pciSSD;
bool linkPartners(IOService*, IOPCIDevice*& ssd, IOPCIDevice*& bridge) { ssd = bridge = &pciSSD; return true; }

uint64_t now = 0;   // ns
uint64_t getCurrentTimeNs() { return now; }
void IOSleep(unsigned ms) { now += (ms * 1000000ull) * 21 / 20; }

struct NVMeFixPlugin {
#include "funcs.inc"
	struct ControllerEntry { IOService* controller; const DriveProfile* profile; };
	struct { const char* id; size_t loadIndex; } kextInfo {"", 1};
	enum Layout : uint8_t { LayoutUnchecked, LayoutValid, LayoutInvalid };
	uint8_t requestLayout {LayoutUnchecked};
	atomic_bool closing = false;
	atomic_uintptr_t retryController = 0;
	IOPCIDevice* retryPci {nullptr};
	uint32_t retryId {0};
	atomic_uint enableTries = 0, enableRecovered = 0;
	bool enableHooked {false}, tickleHooked {false};
	static constexpr size_t enableSlots {512};
	bool solveSymbols(KernelPatcher&);
	bool validateRequestLayout();
	void solveEnableRetry(KernelPatcher&);
	void watchEnable(ControllerEntry&, uint32_t, uint32_t);
	static IOReturn wrapEnableController(void*);
	static NVMeFixPlugin& globalPlugin();
	struct PM {
		NVMeFixPlugin& plugin;
		static constexpr size_t legacyTickleSlot {249};
		static constexpr size_t maxVtableSlots {1024};
		bool solveSymbols(KernelPatcher&);
		static bool activityTickle(void*, unsigned long, unsigned long) { return true; }
	} PM {*this};
};
static NVMeFixPlugin plugin;
NVMeFixPlugin& NVMeFixPlugin::globalPlugin() { return plugin; }
#include "apple.inc"

/* ---- the simulated SSD ---- */
struct Drive {
	bool link = true, ready = false, fatal = false;
	uint64_t linkAt = 0;            // the link comes back at this time
	uint64_t readyAfter = 3;        // ms from CC.EN to CSTS.RDY
	unsigned fatalStarts = 0;       // this many starts end with the fatal bit
	unsigned deadStarts = 0;        // this many starts never get ready
	uint32_t cc = 0; uint64_t enabledAt = 0, resetAt = 0; bool dead = false, dies = false;
	void settle() { if (resetAt && now >= resetAt) { fatal = false; resetAt = 0; } }     // the reset that clears the fatal bit takes 2 ms
	unsigned starts = 0, queues = 0, asserts = 0;
	bool there() { return link || now >= linkAt; }
	uint32_t csts() {
		if (!there()) return UINT32_MAX;
		settle();
		if (cc & 1) {
			if (dies && now >= enabledAt + 1000000) fatal = true;
			ready = !dead && !dies && now >= enabledAt + readyAfter * 1000000;
		} else {
			ready = false;
		}
		return ready | fatal << 1;
	}
	void write(uint32_t value) {
		if (!there()) return;
		if (!(value & 1)) { settle(); cc = value; ready = false; resetAt = now + 2000000; return; }
		if (resetAt) { fatal = false; resetAt = 0; }
		cc = value; enabledAt = now; ++starts;
		dies = fatalStarts && fatalStarts--;
		dead = !dies && deadStarts && deadStarts--;
	}
} drive;
uint32_t IOPCIDevice::configRead32(IOPCIAddressSpace, uint8_t offset) { assert(!offset); return drive.there() ? 0xa808144d : UINT32_MAX; }

uint32_t read32(void*, uint32_t reg) { return !drive.there() ? UINT32_MAX : reg == 0x1c ? drive.csts() : reg == 0x14 ? drive.cc : 0; }
uint64_t read64(void*, uint32_t) { return drive.there() ? 0x003c033fff : UINT64_MAX; }
void write32(void*, uint32_t reg, uint32_t v) { if (reg == 0x14) drive.write(v); }
void write64(void*, uint32_t, uint64_t) {}
int queues(void*) { ++drive.queues; return 0; }
int two(void*) { return 6; }
void noString(void*) {}
void forceAssert(void*, uint32_t) { ++drive.asserts; }
void pollWait(void*, uint32_t ms) { IOSleep(ms); }
int ioLog(const char* f, ...) { return 0; }

std::vector<std::string> importNames;
extern "C" void unknown(uint64_t i) { fprintf(stderr, "Apple's code called %s\n", importNames[i].c_str()); abort(); }

// this->timeout, from Apple's own "mov esi, [this + offset]"
size_t timeoutOffset(uint64_t enable) {
	hde64s d;
	for (int i = 0; i < 40; i++, enable += d.len) {
		hde64_disasm(reinterpret_cast<void*>(enable), &d);
		if (d.opcode == 0x8b && d.modrm_reg == 6 && d.modrm_mod == 2) return d.disp.disp32;
	}
	abort();
}

int main(int argc, char** argv) {
	assert(argc == 4);
	std::string prefix = argv[1];
	uint64_t base = strtoull(argv[2], nullptr, 16);
	kernelVersion = atoi(argv[3]);
	std::ifstream in(prefix + ".img", std::ios::binary);
	std::vector<char> img((std::istreambuf_iterator<char>(in)), {});
	size_t total = img.size() + 0x40000;
	auto mem = static_cast<uint8_t*>(mmap(reinterpret_cast<void*>(base), total, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0));
	assert(reinterpret_cast<uint64_t>(mem) == base);
	memcpy(mem, img.data(), img.size());
	{ std::ifstream f(prefix + ".sym"); uint64_t a; std::string n; while (f >> std::hex >> a >> n) symbols.emplace(n, a); }
	std::map<std::string, void*> kernel {{"_IOLog", (void*)ioLog}, {"_kprintf", (void*)ioLog}, {"_strlen", (void*)strlen}, {"_IOSleep", (void*)IOSleep}, {"_memcpy", (void*)memcpy}, {"_memset", (void*)memset}, {"_bzero", (void*)bzero}};
	auto common = mem + total - 64;
	{ uint8_t c[] {0x4c, 0x89, 0xdf, 0x48, 0xb8}; memcpy(common, c, 5); auto p = (void*)unknown; memcpy(common + 5, &p, 8); common[13] = 0xff; common[14] = 0xe0; }
	{ std::ifstream f(prefix + ".imp"); uint64_t a; std::string n;
	  while (f >> std::hex >> a >> n) {
		auto s = reinterpret_cast<uint8_t*>(a); assert(s + 16 < common);
		if (kernel.count(n)) { s[0] = 0x49; s[1] = 0xbb; memcpy(s + 2, &kernel[n], 8); s[10] = 0x41; s[11] = 0xff; s[12] = 0xe3; }
		else { uint32_t i = importNames.size(); s[0] = 0x41; s[1] = 0xbb; memcpy(s + 2, &i, 4); s[6] = 0xe9; int32_t d = common - (s + 11); memcpy(s + 7, &d, 4); }
		importNames.push_back(n);
	  } }

	auto vt = reinterpret_cast<uint64_t*>(symbols.at("__ZTV16IONVMeController"));
	auto tickle = symbols.at("__ZN9IOService14activityTickleEmm");
	assert(vt[249] == tickle);                      // Apple's driver inherits it, at the slot stock NVMeFix uses
	kernelTable[249] = tickle;
	auto slotOf = [&](const char* name) { size_t at = 0; for (size_t i = 2; i < 512; i++) if (vt[i] == symbols.at(name)) { assert(!at); at = i; } assert(at); return at; };
	auto enable = symbols.at("__ZN16IONVMeController16EnableControllerEv");
	auto slot = slotOf("__ZN16IONVMeController16EnableControllerEv");
	std::vector<uint64_t> before(vt, vt + 390);

	/* 1. The driver's own set-up on Apple's code */
	KernelPatcher kp;
	assert(plugin.solveSymbols(kp) && plugin.tickleHooked && plugin.enableHooked && logs.empty());
	assert(vt[slot] == (uint64_t)NVMeFixPlugin::wrapEnableController && plugin.kextFuncs.IONVMeController.EnableController.fptr == enable);
	assert(vt[249] == (uint64_t)NVMeFixPlugin::PM::activityTickle && plugin.kextFuncs.IONVMeController.activityTickle.fptr == tickle);
	unsigned changed = 0;
	for (size_t i = 0; i < before.size(); i++) changed += vt[i] != before[i];
	assert(changed == 2);
	auto& m = plugin.kextMembers.AppleNVMeRequest;

	/* 2. Apple's functions build the command where the driver expects it */
	{
		alignas(16) uint8_t req[0x400];
		for (bool set : {true, false}) {
			memset(req, 0, sizeof(req));
			auto& f = plugin.kextFuncs.AppleNVMeRequest;
			set ? f.BuildCommandSetFeaturesCommon(req, 0x0c) : f.BuildCommandGetFeatures(req, 0x0c);
			auto cmd = reinterpret_cast<uint8_t*>(&m.command.get(req));
			assert(cmd[0] == (set ? 9 : 10) && *reinterpret_cast<uint32_t*>(cmd + 40) == 0x0c && !(cmd[43] & 0x80));   // no SAVE bit
			assert(f.GetOpcode(req) == cmd[0]);
			m.command.get(req).features.dword11 = 0x11223344;
			assert(*reinterpret_cast<uint32_t*>(cmd + 44) == 0x11223344);
		}
		m.result.get(req) = 0; 
	}

	/* 3. Apple's own start routine through the wrapper, with a simulated SSD */
	alignas(16) static uint8_t controller[0x8000], queueA[0x400], queueB[0x400], unused;
	std::map<const char*, void*> ours {
		{"__ZN16IONVMeController14ReadRegister32Ej", (void*)read32}, {"__ZN16IONVMeController14ReadRegister64Ej", (void*)read64},
		{"__ZN16IONVMeController15WriteRegister32Ejj", (void*)write32}, {"__ZN16IONVMeController15WriteRegister64Ejy", (void*)write64},
		{"__ZN16IONVMeController15SetupAdminQueueEv", (void*)queues}, {"__ZN16IONVMeController11ForceAssertEj", (void*)forceAssert},
		{"__ZN16IONVMeController8PollWaitEj", (void*)pollWait}, {"__ZN16IONVMeController9GetIOSQESEv", (void*)two}, {"__ZN16IONVMeController9GetIOCQESEv", (void*)two}};
	for (auto& o : ours) vt[slotOf(o.first)] = (uint64_t)o.second;
	for (auto name : {"__ZN16IONVMeController19SetFatalErrorStringEPcj", "__ZN16IONVMeController19SetFatalErrorStringEPcm", "__ZN16IONVMeController17SetupIOQARegisterEv"})
		if (symbols.count(name)) vt[slotOf(name)] = strstr(name, "IOQA") ? (uint64_t)two : (uint64_t)noString;
	auto call = [&] { return reinterpret_cast<int (*)(void*)>(vt[slot])(controller); };
	uint32_t timeoutMs = 30000;
	auto fresh = [&](Drive d) {
		memset(controller, 0, sizeof(controller));
		// Every pointer-sized member points at zeroes, so the two queues and the text buffer are found wherever they are
		for (size_t i = 8; i < 0x1000; i += 8) *reinterpret_cast<uint8_t**>(controller + i) = i % 16 ? queueA : queueB;
		*reinterpret_cast<uint64_t**>(controller) = vt + 2;
		auto poll = plugin.kextFuncs.IONVMeController;
		poll.SetPreventPolledIO(controller, false);
		*reinterpret_cast<uint32_t*>(controller + timeoutOffset(enable)) = timeoutMs;
		now = 1000000000; drive = d; logs.clear();
		plugin.enableTries = 0; plugin.enableRecovered = 0;
	};
	(void)unused;
	const bool blocksPolled = *reinterpret_cast<uint32_t*>(symbols.at("_gAssertOnCSTSTimeout")) != 0;
	auto prevented = [&] { return plugin.kextFuncs.IONVMeController.GetPreventPolledIO(controller); };
	struct Case { const char* name; Drive d; int alone, with; unsigned tries; };
	Drive good; Drive fatalAtStart; fatalAtStart.fatal = true; Drive fatal1; fatal1.fatalStarts = 1; Drive fatal9; fatal9.fatalStarts = 99;
	Drive late; late.link = false; late.linkAt = 1000000000 + 120000000; Drive gone; gone.link = false; gone.linkAt = UINT64_MAX; Drive dead1; dead1.deadStarts = 1; Drive dead9; dead9.deadStarts = 99;
	const int Fatal = 0xe00002e9, Gone = 0xe00002d7, Late = 0xe00002d6;
	Case cases[] {
		{"starts at once", good, 0, 0, 0},
		{"fatal bit left over from sleep", fatalAtStart, Fatal, 0, 1},
		{"fatal bit during the first start", fatal1, Fatal, 0, 2},
		{"link comes up 120 ms late", late, Gone, 0, 1},
		{"not ready in 30 s, then fine", dead1, Late, 0, 1},
		{"always fatal", fatal9, Fatal, Fatal, 4},
		{"gone for good", gone, Gone, Gone, 0},
		{"never ready", dead9, Late, Late, 1},
	};
	NVMeFixPlugin::ControllerEntry entry {reinterpret_cast<IOService*>(controller), driveProfileFor(0x144d, 0xa808)};
	for (auto& c : cases) {
		plugin.retryController = 0;                 // like stock, and like the first start of a cold boot
		fresh(c.d);
		int r = call(); auto t = now;
		if (r != c.alone || prevented() != (r != 0 && blocksPolled)) printf("%s: %x, expected %x, polled I/O off %d, flag %d, cc %x\n", c.name, r, c.alone, prevented(), blocksPolled, drive.cc), fflush(stdout);
		assert(r == c.alone && logs.empty() && prevented() == (r != 0 && blocksPolled));
		plugin.retryPci = nullptr;
		plugin.watchEnable(entry, 0x144d, 0xa808);
		assert(plugin.retryController == (uintptr_t)controller && plugin.retryId == 0xa808144d);
		fresh(c.d);
		r = call();
		printf("   %-34s Apple alone %-10s %6.0f ms, with retry %-10s %6.0f ms, %u more\n", c.name, c.alone ? "PANIC" : "ok", (t - 1000000000) / 1e6, r ? "PANIC" : "ok", (now - 1000000000) / 1e6, (unsigned)plugin.enableTries);
		fflush(stdout);
		assert(r == c.with && plugin.enableTries == c.tries && plugin.enableRecovered == (c.alone && !r));
		assert(now - 1000000000 < 95000000000ull && logs.size() == (c.alone ? 2 : 0));
		if (!r) assert(!prevented() && (drive.csts() & 3) == 1);
		if (c.alone == 0) assert(drive.starts == 1);
	}
	plugin.closing = true;                          // macOS is shutting down: one try, as Apple does it
	fresh(fatal1); assert(call() == Fatal && !plugin.enableTries); plugin.closing = false;

	/* 4. Without the kernel's own table the fixed slot is used, and an unknown layout switches the hook off */
	{
		static NVMeFixPlugin p2; kernelSymbols = false;
		vt[249] = tickle; vt[slot] = enable;
		symbols["__ZN16IONVMeController14activityTickleEmm"] = tickle;
		assert(p2.PM.solveSymbols(kp)); vt[249] = 0x1234; static NVMeFixPlugin p3; assert(!p3.PM.solveSymbols(kp) && vt[249] == 0x1234);
		vt[slot] = 0x1234; static NVMeFixPlugin p4; p4.solveEnableRetry(kp); assert(!p4.enableHooked && vt[slot] == 0x1234);
	}
	printf("   request: command 0x%llx, result 0x%llx, controller 0x%llx, buffer 0x%llx; start routine at slot %zu; interrupt workaround flag %s\n",
		(unsigned long long)m.command.offs, (unsigned long long)m.result.offs, (unsigned long long)m.controller.offs, (unsigned long long)m.prpDescriptor.offs, slot,
		plugin.kextMembers.IONVMeController.ANS2MSIWorkaround.has() ? "found" : "not found");
}
