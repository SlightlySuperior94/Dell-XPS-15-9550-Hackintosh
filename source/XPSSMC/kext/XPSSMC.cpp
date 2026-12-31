//
//  XPSSMC.cpp - Dell XPS 15 9550 companion for the XPSSMC menu bar app and preference pane.
//
//  Thin on purpose (owner, 20 Nov 2026): sensors and fans stay with VirtualSMC / SMCDellSensors; this kext only
//  publishes what user space cannot see for itself, and logs it.
//
//  - wake-count, last-sleep / last-wake (time since boot, s)
//  - the RTS525A SD card reader (10ec:525a behind RP02 Pci(0x1C,0x1)) checked at start, before sleep and after
//    every wake: config space alive (vendor id), PCIe link status, driver attached, DMA mapper. One kernel log line
//    each ("XPSSMC: SD reader ..."), and the property sd-check.
//  - xpssmc-version
//
//  1.0 - 1.2 wrote nothing to any hardware. 1.3.0 writes only when the owner asks from the pane or menu bar app
//  (keyboard backlight, charge mode / limits, fan level, reader power saving / reset) - see XPSSMC_dell.h.
//
//  1.0.0 (20 Nov 2026) first version.
//  1.1.0 (20 Nov 2026) logs of 13:07 showed what happens on card insert: RP02 reports the link down and presence lost,
//        IOPCIFamily removes the reader, then RP02 flaps (presence on / off every 25 ms, link training, thousands of
//        hot-plug interrupts) until the next restart. Now:
//        - the PCIe capability offset is found properly (findPCICapability returns the register value, the offset
//          comes back through its second argument): 1.0.0 printed "link DOWN ? GT/s x63" from an unset offset
//        - a 1 s watch of the reader and of RP02 (link / slot status) logs the moment the reader drops off the bus
//        - storm guard: when the reader has been gone for 10 s and RP02 is still flapping, RP02's hot-plug
//          interrupts are masked (Slot Control) so the flood stops; logged, and skipped with -xpssmc-nostormguard
//        - DMA mapper of the driver: "not set" when the driver never published one
//
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/pci/IOPCIBridge.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <IOKit/IOMessage.h>
#include <IOKit/IOMapper.h>
#include <IOKit/IOLocks.h>
#include <libkern/c++/OSString.h>
#include <pexpert/pexpert.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/acpi/IOACPITypes.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <kern/thread_call.h>
#include <libkern/version.h>   /* wake1c */

//  1.2.0 (20 Nov 2026, owner):
//        Thunderbolt / Type-C telemetry, read only: RP15 (8086:a11e) link / slot / bus range, the Alpine Ridge
//        switch 8086:1576, NHI 8086:1575, Type-C xHCI 8086:15b5 and their drivers, the force-power GPIO
//        (\_GPE.TFPS, which only reads it), IOThunderboltController count. Property tb-status (text) and tb-state
//        (numbers), logged on every change, before sleep and after wake.
//        Test commands for the pane (setProperties "xpssmc-command"): "refresh" always; "tb-force-power-on",
//        "tb-force-power-off" (\_SB.TBFP 1 / 0) and "tb-rescan" (RP15 kernelRequestProbe) ONLY with boot-arg
//        -xpssmc-tbtest (1.3.0: any user; the boot-arg is the gate). Thunderbolt-and-Type-C.md: TBFP at the wrong moment hung boot
//        and broke wake, so these are for deliberate experiments, one per boot.
//  1.3.0 (20 Nov 2026): keyboard backlight, battery charge mode and limits (Dell SMBIOS calls through \_SB.AMW0),
//        the Wi-Fi key (HIDD event 8 -> user space), fan level (SMCDellSensors keys) - XPSSMC_dell.h. SD reader:
//        logs of 13:38 (Debug EFI): the card initialised, its media was published and two 512 byte DMA reads worked;
//        the third DMA read never finished (BIPR 80010000: command done, no data done), timed out after 10 s and
//        75 ms later the reader fell off the bus. So: the link state now comes from RP02 (the reader's own LnkSta
//        has no DLLLA bit - 1.2.0 said "link DOWN" while it was up), presence too (IOPCIFamily keeps answering
//        config reads of a dead nub from its shadow, so 1.2.0 never saw it go), power-management registers of both
//        ends are logged, and two commands for the SD tab: "sd-pm-off" (L1 substates, ASPM, clock PM, LTR off on
//        the reader and RP02 until restart) and "sd-reset" (Link Disable / retrain RP02, then rescan). The storm
//        guard also remembers the slot control it masked so a reset can put it back.
//        Commands no longer need root: the Thunderbolt ones stay behind -xpssmc-tbtest, the rest are harmless.
//  1.3.2 (20 Nov 2026): RP02 is found (the reader's provider is the bridge driver, RP02 is ITS provider; or 8086:a111
//        directly), so link state, the watch, the storm guard, Power Saving Off and Reset Reader work. Keyboard
//        backlight on this BIOS: levels 0 and modes 0141 = off / 50 % / 100 % as mode bits (Linux kbd_mode_levels):
//        Dim = 50 %, Bright = 100 %. Dell WMI events (AMW0 0xD0 -> _WED) logged; a keyboard light change (Fn + F10)
//        is read and passed on (message 0xE3FF85A2) so the menu bar app can show it.
//  1.4.9 (10 Dec 2026, owner: hibernate below 20 % on battery
//). The 20:22 boot log: AppleRTC "Only single RAM bank (128 bytes)", so the
//        image key (IOHibernateRTCVariables, 44 bytes) has nowhere to go but NVRAM, and HibernationFixup 1.5.4's only
//        NVRAM copy sits in its IOHibernateSystemSleep hook - "failed to solve _IOHibernateSystemSleep" on 26.x, so
//        no hook, no key: OpenCore (HibernateMode NVRAM) found the image but no key and booted fresh. XPSSMC now
//        joins the power tree under IOPMrootDomain (states off / on); xnu calls IOHibernateSystemSleep from
//        willNotifyPowerChildren, before any power child drops, so at XPSSMC's setPowerState(off) the key is on the
//        root domain. It is copied to /options (Apple's NVRAM GUID, as AppleRTC would put it in RTC), and
//        IOHibernateSystemHasSlept's NVRAM sync writes it out; OpenCore reads and erases it, xnu removes it at wake.
//        No kernel hooks, no symbols. Each sleep logs power source, battery, hibernate mode / standby as macOS set
//        them and whether the key went to NVRAM (property hibernate-key). -xpssmc-nohibkey: not done.
//        1.4.14 (22 Dec 2026, owner: hibernation off, with a button to test it): done only with -xpssmc-hib.
//        1.4.16 (23 Dec 2026, resume proven, owner: on by default): the delay follows the battery (3 h, 1 h under 50 %,
//        2 min under 20 %; pmset has two steps only, and HibernationFixup reads the root domain's values), standby
//        is held off on a macOS whose own values nobody set up, and NVRAM xpssmc-hibtry marks an image that has not
//        come back yet (written with the key, taken out at wake; still there at a new start = it never resumed).
//  1.4.8 (20 Nov 2026, logs 20:15 / 22:48 - a card in the slot at boot never started; Reset Reader (20:15) or a sleep
//        (22:48) made it work, 16 GB read and written): with RealtekCardReader 0.9.43's "xps-card" state on the
//        reader's nub, a card that failed to start gets a reader reset (at most 2 per boot / wake, not while asleep,
//        -xpssmc-nosdauto off). Max Payload Size checked from the first second, not after 30 s. The SD power line
//        has the reader's PCI power state (D0-D3).
//  1.4.7 (20 Nov 2026, 22:48 log - 1.4.6's wake worked: force power at the upstream bridge's power-on, the NHI back,
//        the ICM halted again, Apple's root switch and DP adapters re-plugged, System Information "Up to 40 Gb/s"):
//        the ICM step stops waiting once the controller has read halted for 500 ms (it held Apple's driver 2 s).
//  1.4.6 (20 Nov 2026, 22:25 log - first sleep / wake with Apple's driver; no panic, XPSTBQuiet held the speed test
//        off): the Ridge kept its bridges through S3 but force power read off, so the NHI was hidden when IOPCIFamily
//        restored the Ridge's tunnel devices - "NHI0: thunderbolt power on failed", never restored, the Thunderbolt
//        port dead ("Link Status 0xe00002eb"). Stage 4: tbRidgeWake turns force power on and waits for the NHI
//        behind DSB0 (raw reads through the Ridge's own bus numbers) before acknowledging the upstream bridge.
//  1.4.5 (20 Nov 2026, 22:02 log - 1.4.4 brought Apple's Thunderbolt stack up: HAL, NHIType3, root switch, ports,
//        DP / PCIe adapters, local node, Thunderbolt IP; System Information shows the bus, 40 Gb/s): the boot before
//        panicked in AppleThunderboltNHISpeedTestPort::finalize (registry corrupted by an over-release). XPSTBQuiet
//        takes the speed-test service's match category on IOThunderboltLocalNode. The ICM step skips a controller
//        that is halted already (Apple's driver powers the NHI off and on while starting; 1.4.4 reset the CIO again).
//  1.4.4 (20 Nov 2026, 21:30 log - 1.4.3: RP15's windows right, XE42 clean, no AE_ALREADY_EXISTS): two things left.
//        At wake the Ridge was off (S3 takes force power; nothing plugged in) when IOPCIFamily powered its upstream
//        bridge on: 2 s of ffffffff, "PXSX: thunderbolt power on failed", IOPCIDeviceDeadOnRestore, never restored -
//        buses 0/0-0, cmd 0 once force power came 4 s later, and the NHI / Type-C xHCI with it. Stages 2+: the
//        upstream bridge's power-on now waits for XPSSMC (interested driver, thread call): SOHP 0, force power on,
//        RP15 link and the Ridge's vendor ID, then IOPCIFamily restores it (tbRidgeWake, property tb-wake-ridge).
//        A Ridge macOS marked dead is reported (a restart brings it back). And the ICM: after the CIO reset
//        REG_FW_STS read 000001a3 - bit 0 is the enable bit the write put back, NVM_AUTH_DONE (the firmware's "up"
//        flag Linux waits for) and ICM_EN_CPU clear: halted, so Apple's driver starts now. -xpssmc-icmstrict: the
//        bit-0 test of 1.4.1 - 1.4.3 (Apple's driver kept off).
//  1.4.3 (20 Nov 2026, 20:40 log - 1.4.2's first run: SOHP 1 -> 0 worked, no "TBT SW SMI" any more): with nothing
//        plugged at boot RP15's memory window read "off" in the hardware although IOPCIFamily's "ranges" for RP15
//        say c4000000 + 0x18100000 (the Ridge's bridges below had their windows): config cycles reached the NHI and the
//        Type-C xHCI, memory cycles did not - REG_FW_STS ffffffff, "hardware exception" in the xHCI driver (20:15 the
//        same). XPSSMC now writes RP15's memory / prefetchable / I/O windows as IOPCIFamily assigned them whenever the
//        hardware differs (stages 2+, every second and before force power on); XPSTBProbe does it too and reads the
//        ICM again when the NHI did not answer. Bus tables show the prefetchable windows. The ACPI trace ring is 128
//        (SSDT-TBDBG); _E42's re-run goes to SSDT-TFGF's XE42 (config patch). CPU HWP / EPP read-out (cpu-hwp),
//        wake type from IOPMrootDomain (last-wake-type).
//  1.4.2 (20 Nov 2026, the 19:34 and 18:44 logs read again): every time Dell's _E42 sent its software hot-plug SMI
//        (SOHP 1 -> SMI 0xBC "TBT SW SMI") the firmware renumbered the Ridge behind macOS: the Type-C xHCI read ffff
//        right after it (19:34, 8.24 s) and the whole Ridge went (18:44, from 49 s). Stages 2+: SOHP 0 at start and
//        after each wake through SSDT-TBDBG 1.4.2's XSOH, so _E42 only notifies RP15 (-xpssmc-tbsmi: keep the SMI;
//        stage 1 keeps it, it needs the firmware's bus room). Test stages: the Ridge's bus table (hardware bus numbers
//        and windows next to macOS's) 4 s after start, right after a Dell SMI, 2 s after each _E42 and when a listed
//        device stops answering; the helper now also catches a device that stops answering while its bridge's link
//        stays up. The ICM step after the NHI powers on runs in a thread call that acknowledges the power change
//        itself, not in the power-management callout. Watch line buffer 300 -> 440.
//  1.4.1 (20 Nov 2026, 19:34 log + a panic the boot before): REG_FW_STS read 800001a1 - the ICM RUNS (bit 0 is
//        Linux's ICM_EN), so 1.4.0 (ThunderboltReset's test) left it alone; Apple's driver started anyway
//        (AppleThunderboltGenericHAL, NHIType3, IOThunderboltController - no root switch, "No drivers are loaded" in
//        System Information), the Type-C xHCI died at its start, and the boot before panicked (page fault in
//        IOEventSource::closeGate from IOThunderboltConnectionManager::configurationThreadDone; debug=0x100 kept it
//        on the panic screen: the "hold the power button"). Now a running ICM is stopped the documented way (Linux
//        icm_firmware_reset without ICM_EN_CPU + Alpine Ridge CIO reset), and if bit 0 does not clear XPSTBProbe
//        attaches to the NHI so Apple's driver does not start (-xpssmc-tbapple: start it anyway).
//  1.4.0 (20 Nov 2026, owner
//). 18:44 log (stage 3): once the Ridge went (nothing plugged, force power off: the ICM powers it down),
//        IOPCIFamily powered RP15 off (setDevicePowerState 2 -> 0, config "paused (shadowed)") and every rescan read
//        the shadow (link status 5021, "nolink") while the port was really up (7023), so the Ridge never came back.
//        - stages 2+ (SSDT-TBHP): RP15, its bridge driver and the Ridge's upstream bridge are kept powered while awake
//          (makeUsable; system sleep still powers them down as before)
//        - the helper also looks behind every Ridge downstream bridge (config read of its secondary bus, device 0):
//          something answering there but not listed (the NHI after force power on) gets a scan
//        - stage 4 (SSDT-TBNAT): force power on 2 s after start and after wake (only when it reads off), and the ICM
//          is held off for Apple's driver: class XPSTBProbe (probe only, IOProbeScore above Apple's, 8086:1575) sets
//          REG_FW_STS (NHI BAR0 + 0x39944) bit 1 ICM_EN_INVERT when bit 0 reads 0, then waits 1 s - osy86's
//          ThunderboltReset step, done before AppleThunderboltHAL starts instead of inside resetNHI (no Lilu). Again
//          each time the NHI is powered on (XPSSMC watches its power). Nothing is flashed: the setting goes with the
//          controller's power. -xpssmc-notbnative: none of it; -xpssmc-icmon: the ICM is left alone
//  1.3.1 (20 Nov 2026, owner: fan and backlight work;
//): AER of RP02 and the reader logged every second as it happens (replay timer
//        timeouts, surprise down, completion timeouts ... decoded), and once at each reader check.
#define XPSSMC_VERSION "1.4.30"   /* quiet1 wake1c hib3k tsd2 hibk1 tbquiet1 hib13 uv1 */
#define LOGP "XPSSMC: "
// 1.4.20 quiet1 (owner, 25 Dec 2026: no logging on a Release install): kernel log lines and the crash recorders in NVRAM
// (xpssmc-wake, xpssmc-hidterm) only with the boot-arg -liludbgall, which Troubleshooting sets. The hibernation marks stay.
// 1.4.21 flav2 (owner, 25 Dec 2026): the release build (-DXPS_RELEASE) has no log
// line at all; the debug build has all of them, behind the same flag.
// 1.4.22 uv1 (owner, 30 Dec 2026: a voltage shift): XPSSMC_uv.h.
#ifdef XPS_RELEASE
static constexpr bool xpsLogOn() { return false; }
#else
static bool xpsLogOn() {
	static int on = -1;
	if (on < 0) {
		char f[8];
		on = PE_parse_boot_argn("-liludbgall", f, sizeof(f)) ? 1 : 0;
	}
	return on == 1;
}
#endif
#define IOLog(...) do { if (xpsLogOn()) (IOLog)(__VA_ARGS__); } while (0)

// hib13: what to do with the hibernation delay macOS set. Pure, so it can be tested away from the kernel.
// kHibSched = the schedule's low delay (xps-hibtest.sh, pmset standbydelaylow); a shorter delay is a test and is left alone.
static const uint32_t kHibNone = 0xFFFFFFFF, kHibSched = 3600;
struct HibDo { uint32_t delay; int standby; bool apo; };   // kHibNone / -1 = leave it; apo = switch auto power off off
static HibDo hibPlan(int ac, int pct, uint32_t mode, uint32_t delay, bool standby, bool apo, uint32_t &set, bool &nixed) {
	HibDo d = {kHibNone, -1, false};
	bool ours = delay == kHibSched || (set != kHibNone && delay == set);
	if (!ours)
		set = kHibNone;                            // a test, or macOS's own value: nothing of the schedule stays behind
	if (delay == kHibNone && mode == 3) {          // no standby on this macOS, but HibernationFixup takes auto power off for it
		d.apo = apo;
		return d;
	}
	if (!ours && mode == 3 && delay > kHibSched) {
		// macOS's own values: nobody chose hibernation on this macOS. On the adapter too, it can be unplugged asleep
		if (standby) {
			d.standby = 0;
			nixed = true;
		}
		d.apo = apo;                               // HibernationFixup takes auto power off for standby
		return d;
	}
	if (ac != 0 || mode != 3) {                    // the adapter, or plain sleep: macOS's value back, nothing else
		if (set != kHibNone && delay == set && set != kHibSched)
			d.delay = kHibSched;
		set = kHibNone;
		return d;
	}
	if (nixed) {                                   // the schedule or a test has arrived
		d.standby = standby ? -1 : 1;
		nixed = false;
		standby = true;
	}
	if (!ours || !standby || pct < 0)
		return d;
	// under 20 %: 2 minutes, not 0: with 0 HibernationFixup leaves macOS's own RTC alarm set, which could switch the
	// laptop on again in a bag; with a delay it sets its own alarm and drops the others
	uint32_t want = pct < 20 ? 120 : pct < 50 ? 3600 : 10800;
	if (delay != want)
		d.delay = want;
	set = want;
	return d;
}

// crit2: awake on battery and nearly empty. Nothing on this laptop sleeps it then (on a Mac the battery driver does), so it
// ran on until the power was gone. Called every 5 s while awake. true = sleep now, and again every 35 s while still awake.
// crit4 (31 Dec 2026, 01:43 and 01:44): macOS darkens the screen first, and a key or a touch in those 2 to 3 s takes the whole sleep back, without a
// word to the drivers. 35 s is more than the 30 s that programs may take to answer.
// 18 readings first (85 s): the battery is read once a minute, so one wrong value cannot do it. An unknown level counts for
// nothing. 2 minutes are left free after a start or wake, to save or plug in.
static const int kCritPct = 8;                 // crit3: at 5 % the battery was gone about when this acted
static bool critPlan(int ac, int pct, uint64_t awake, uint32_t &n) {
	if (ac != 0 || pct > kCritPct || awake < 120) {
		n = 0;
		return false;
	}
	if (pct < 0)
		return false;
	n++;
	return n >= 18 && (n - 18) % 7 == 0;
}

class XPSSMC : public IOService {
	OSDeclareDefaultStructors(XPSSMC)
public:
	bool start(IOService *provider) override;
	void stop(IOService *provider) override;
private:
	IONotifier *powerNote {nullptr};
	IOWorkLoop *loop {nullptr};
	IOTimerEventSource *timer {nullptr};
	uint32_t wakes {0};
	bool pendingWakeCheck {false}, pendingStart {false};
	IOPCIDevice *rp {nullptr};                     // the reader's root port (RP02), kept after the reader goes
	UInt8 rpCap {0};
	bool readerSeen {false}, readerGone {false}, guardOn {true}, guarded {false};
	bool pmOffPending {false};                    // 1.3.3: Power Saving Off asked while the reader was off the bus
	uint32_t keyLogUntil {0};                     // 1.3.3: VoodooPS2 LogScanCodes on until this tick
	int acpiTraceState {0};                       // 1.3.4: SSDT-TBDBG \MDCN: 0 not looked yet, 1 there, -1 absent
	uint64_t acpiSeen {0};
	uint32_t acpiLines {0};
	char acpiLast[600];
	void acpiTrace();
	void tbFirmware();                            // 1.3.4: the firmware's Thunderbolt settings (GNVS), once
	void cpuHwp(const char *why);                 // 1.4.2: the CPU's HWP state (EPP) as macOS set it
	char hwpLast[200] {};
	void kbdMapCheck();                           // 1.3.4: is SSDT-PS2K's XPS map the one VoodooPS2 reads
	void mpsCheck(IOPCIDevice *d, const char *why);
	IOReturn keyLog(int secs, char *res, size_t n);
	uint32_t goneSec {0}, flaps {0}, ticks {0}, wakeTick {0};
	uint16_t lastSlot {0};
	void watch();
	// 1.2.0 Thunderbolt
	IOPCIDevice *rp15 {nullptr};
	UInt8 rp15Cap {0};
	bool tbTest {false};
	int tbForce {-1};
	struct TbPort { uint64_t id; bool up; unsigned since; uint8_t tries; bool done; bool seen; bool dead; };
	TbPort tbPorts[8] {};                         // 1.3.6: the hot-plug helper's view of RP15 and the Ridge's bridges
	bool tbAgent {true};                          // -xpssmc-notbagent turns it off
	bool tbXhcBeforeSleep {false};
	void tbAgentTick();
	static IOPCIDevice *pciChildOf(IOPCIDevice *bridge);
	unsigned tbWakeTick {0};                      // 1.3.6: Type-C check after wake (ticks)
	bool tbWakeFix {true};                        // -xpssmc-notbwake turns the automatic port reset off
	void tbWakeRecover();
	IOReturn tbPortReset(const char *why, char *res, size_t n);
	// 1.4.0 stage 4 (Apple's Thunderbolt driver) and the keep-powered fix for stages 2+
	bool tbHp {false};                            // SSDT-TBHP live: RP15 is a tunnel root for IOPCIFamily
	bool tbNat {false};                           // SSDT-TBNAT loaded (stage 4)
	bool tbNatOn {true};                          // -xpssmc-notbnative turns stage 4's steps off
	unsigned tbNatTick {0};                       // force power check due at this tick
	uint64_t tbKeptId {0};                        // the upstream bridge last kept powered
	IOPCIDevice *tbNhi {nullptr};                 // the NHI whose power XPSSMC watches
	uint64_t tbNhiId {0};
	void tbFindRp15();
	void tbKeepOn(const char *why);
	void tbNatStep(const char *why);
	void tbNhiWatch();
	IOReturn tbForcePower(bool on);
	static IOService *bridgeDriverOf(IOPCIDevice *b);
	static uint32_t peekBehind(IOPCIDevice *bridge);
	static uint32_t rawCfg(IOPCIDevice *via, uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off);
	// 1.4.2: Dell's hot-plug SMI off for stages 2+, the Ridge's bus table, the ICM step off the PM thread
	int tbSmi {-1};                               // SOHP as XPSSMC left it (-1: not touched)
	bool tbSmiKeep {false};                       // -xpssmc-tbsmi: the SMI stays on
	unsigned tbSmiTick {0};                       // SOHP check due at this tick (after wake)
	unsigned tbBusTick {0};                       // bus table due at this tick
	const char *tbBusWhy {""};
	unsigned tbBusLate {0};                       // ... and 2 s after an _E42
	unsigned tbBusLogs {0};
	void tbSmiStep(const char *why);
	void tbBusTable(const char *why);
	void tbBusLine(const char *why, IOPCIDevice *b, const char *kind);
	thread_call_t tbIcmCall {nullptr};
	IOPCIDevice *tbIcmNhi {nullptr};              // the NHI whose power-on acknowledgement tbIcmThread owes
	static void tbIcmThread(thread_call_param_t self, thread_call_param_t nhi);
	// 1.4.4: the Ridge at wake - force power on before IOPCIFamily restores its upstream bridge
	IOPCIDevice *tbUp {nullptr};                  // the Ridge's upstream bridge (6:0.0) whose power XPSSMC watches
	thread_call_t tbUpCall {nullptr};
	IOPCIDevice *tbUpAck {nullptr};               // whose power-on acknowledgement tbUpThread owes
	bool tbUpDeadSaid {false};
	void tbUpWatch(IOPCIDevice *up);
	static bool tbAppleRunning();                 // 1.4.5: an IOThunderboltController (Apple's stack) is up
	void tbRidgeWake(IOPCIDevice *up);
	static void tbUpThread(thread_call_param_t self, thread_call_param_t up);
	// 1.4.8: a card that failed to start (RealtekCardReader 0.9.43 "xps-card" = "failed ...") gets one reader reset
	// (the same as Reset Reader: logs 20:15, a reset made the card work; 22:48, a sleep did), at most 2 per boot / wake
	thread_call_t sdAutoCall {nullptr};
	volatile bool sdAutoBusy {false};
	bool sdAutoOff {false};
	uint32_t sdAutoCount {0}, sdFailSeen {0};
	void sdAuto();
	static void sdAutoThread(thread_call_param_t self, thread_call_param_t);
public:
	IOReturn powerStateWillChangeTo(IOPMPowerFlags caps, unsigned long state, IOService *dev) override;
	IOReturn powerStateDidChangeTo(IOPMPowerFlags caps, unsigned long state, IOService *dev) override;
	IOReturn setPowerState(unsigned long state, IOService *dev) override;   // 1.4.9: power child of IOPMrootDomain
private:
	bool hibPM {false}, hibKeyOn {false};         // 1.4.9: in the power tree; 1.4.14: only with -xpssmc-hib
	uint32_t hibKeys {0};                         // keys handed to NVRAM since boot
	void hibSleepNote();
	void hibKeyToNvram();
	uint32_t hibSet {kHibNone};                   // hib13: the delay put on the root domain here
	bool hibNixed {false};                        // hib13: standby held off here
	uint32_t hibBusy {0};                         // hib13: a tick and WillSleep never plan at the same time
	bool hibTry {false};                          // hib13: xpssmc-hibtry is set
	void hibPower(int &ac, int &pct, bool *charging = nullptr);
	void hibTiers(bool sleeping);
	uint32_t critN {0};                           // crit2
	bool critOff {false};
	void critCheck();
	// 1.4.10 (hidterm1): HID devices that start terminating around a wake, kept in NVRAM (xpssmc-hidterm)
	IONotifier *hidTermNote {nullptr};
	IOLock *hidTermLock {nullptr};
	char hidTerm[400] {};
	// 1.4.11 (wake1c): display-wake stages in NVRAM xpssmc-wake (a forced restart keeps them)
	char wakeRec[768] {};
	IOLock *wkLock {nullptr};
	thread_call_t wkCall {nullptr};
	bool wkLoaded {false}, wkSync {false}, wkDark {false};
	unsigned wkSyncs {0}, wkLoadTries {0}, wkTryWr {0}, wkTryPanel {0}, wkTryIg {0};
	IOService *wkWr {nullptr}, *wkPanel {nullptr};
	IOPCIDevice *wkIg {nullptr};
	int wkWrLast {-1}, wkIgLast {-1}, wkBlLast {-1};
	bool wkOk {true};
	uint64_t wkT0 {0};                            // start of the 120 s window (W#, or FW+ of a dark wake)
	enum { WK_APPEND = 0, WK_IOREG = 1, WK_SYNC = 2, WK_SLEEP = 3 };
	void wakeAdd(const char *e, int mode);
	void wakeBegin(const char *e, bool dark);
	static bool sysGraphics();
	bool wakeLoad();
	static void wakeFlush(thread_call_param_t self, thread_call_param_t);
	void wakeWatch();
	static IOService *firstOfClass(const char *cls);
	static IOPCIDevice *igpuAt020();
	static bool hidWillTerm(void *target, void *ref, IOService *svc, IONotifier *n);
	// 1.4.13 (tsd1): VoodooI2C leaves the USB touchscreen before sleep (owner 17 Dec), back after wake
	bool tsdOn {false};
	uint32_t tsdBackTick {0};
	OSArray *tsdIfs {nullptr};                    // the touchscreens' IOHIDInterfaces (retained) until tsdBack
	IOLock *tsdLock {nullptr};                    // tsd1 v2: tsdIfs is swapped / merged only under this
	volatile bool tsdBusy {false};                // tsd1 v2: our own detach is running (hidWillTerm skips it)
	bool tsdDark {false};                         // tsd1 v3: the back tick saw a dark wake
	static bool tsdUnderVoodoo(IOService *s);
	static bool tsdOnUsb(IOService *s);
	void tsdDetach();
	void tsdBack(const char *why);
	char tbLast[440] {};
	void tbCheck(const char *why, bool readForce);
	static IOPCIDevice *findPCI(uint16_t ven, uint16_t dev);
	static IOPCIDevice *findPCIProp(uint16_t ven, uint16_t dev);
	static int countPCIProp(uint16_t ven, uint16_t dev, const char *key);
	static int countPCI(uint16_t ven, uint16_t dev);
	static const char *driverOf(IOPCIDevice *d, char *out, size_t n);
	IOACPIPlatformDevice *acpiOf(IOPCIDevice *d);
public:
	IOReturn setProperties(OSObject *props) override;
private:
	static UInt8 expCap(IOPCIDevice *d);
	static IOReturn powerHandler(void *target, void *refCon, UInt32 messageType, IOService *provider,
	                             void *messageArgument, vm_size_t argSize);
	void timerFired(IOTimerEventSource *sender);
	void checkReader(const char *when);
	static IOPCIDevice *findReader();
	static IOPCIDevice *rootPortOf(IOPCIDevice *d);
	void findRootPort();
	// 1.3.0 Dell: keyboard backlight, charge, Wi-Fi key, fans, reader power test / reset (XPSSMC_dell.h)
	IOLock *dlock {nullptr}, *flock {nullptr};
	IOACPIPlatformDevice *amw0 {nullptr}, *hidd {nullptr};
	IONotifier *hiddNote {nullptr}, *amwNote {nullptr};
	int kbdLevel {-1};
	static IOReturn amwHandler(void *target, void *refCon, UInt32 messageType, IOService *provider,
	                           void *messageArgument, vm_size_t argSize);
	bool dellOk {false}, asleep {false};
	uint64_t wakeNs {0};
	uint32_t wifiKeys {0};
	struct Tok { uint16_t id, loc, val; };
	Tok *toks {nullptr};
	int ntok {0};
	struct { bool ok; uint32_t modes, type, triggers, levels, maxSec, maxMin, maxHour, state1, state2; } kbd {};
	IOUserClient *smcUC {nullptr};
	volatile int fanWant {0};
	int fanMode {0};
	char fanMsg[96] {};
	uint16_t guardSctl {0};
	bool dellCall(uint16_t cls, uint16_t sel, const uint32_t in[4], uint32_t out[4]);
	void readTokens();
	const Tok *tok(uint16_t id) const;
	int tokRead(uint16_t id, uint32_t *v);
	int tokWrite(uint16_t id, uint32_t v);
	bool kbdEncode(uint32_t secs, uint32_t *v, uint32_t *unit);
	void kbdRefresh();
	IOReturn kbdSet(int level, uint32_t tmoBat, uint32_t tmoAc, char *res, size_t n);
	void batRefresh();
	IOReturn batSetMode(int m, char *res, size_t n);
	IOReturn batSetLimits(int start, int stop, char *res, size_t n);
	void biosRead();
	IOReturn biosSet(int s, int o, char *res, size_t n);
	static IOReturn hiddHandler(void *target, void *refCon, UInt32 messageType, IOService *provider,
	                            void *messageArgument, vm_size_t argSize);
	IOReturn smcKey(uint32_t key, uint8_t op, uint8_t *data, uint32_t *size);
	void fanApply();
	void fanWatch();
	static void pmText(IOPCIDevice *d, const char *who, char *out, size_t n);
	bool aerText(IOPCIDevice *d, const char *who, char *out, size_t n);
	uint32_t aerCount {0};
	IOReturn sdPmOff(char *res, size_t n);
	IOReturn sdReset(char *res, size_t n);
	void dellInit();
	void dellStop();
};

OSDefineMetaClassAndStructors(XPSSMC, IOService)

// ---- 1.4.0 Thunderbolt stage 4: the ICM held off for Apple's driver -------------------------------------------------
// Alpine Ridge NHI firmware status (Linux drivers/thunderbolt/icm.c REG_FW_STS, BAR0 + 0x39944): bit 0 ICM_EN, bit 1
// ICM_EN_INVERT, bit 2 ICM_EN_CPU, bit 30 CIO_RESET_REQ, bit 31 NVM_AUTH_DONE. osy86's ThunderboltReset (Hades Canyon
// NUC, Alpine Ridge, stock firmware) sets ICM_EN_INVERT when bit 0 reads 0, waits 1 s and lets Apple's resetNHI run:
// the ICM's processor does not come back and macOS is the connection manager. Volatile: power cycling the controller
// (force power off with nothing plugged in, shutdown) brings Dell's ICM back.
#define TB_REG_FW_STS 0x39944
#define TB_FW_ICM_EN 0x1u                                       // Linux nhi_regs.h: ICM enable (written back, 1.4.4)
#define TB_FW_INVERT 0x2u
#define TB_FW_CPU 0x4u
#define TB_FW_CIO_RESET_REQ 0x40000000u
#define TB_FW_NVM_AUTH_DONE 0x80000000u                         // the ICM firmware is up (Linux icm.c)
static char gIcmLast[220];
// 1 held off (was not running), 2 (1.4.0: bit 0 set, left), 3 left on (boot-arg), 4 failed, 5 stopped (was running),
// 6 still running after the stop sequence - Apple's driver kept off
static int gIcmState;

static bool tbNatTables(IOPCIDevice *nhi) {                      // SSDT-TBNAT's NHI0 is this NHI's ACPI node
	IOACPIPlatformDevice *a = nhi ? OSDynamicCast(IOACPIPlatformDevice, nhi->getProperty("acpi-device")) : nullptr;
	return a && a->validateObject("XTNA") == kIOReturnSuccess;
}

// Linux get_upstream_port (): the Ridge's upstream bridge above the NHI (PCIe type 5, 8086:1576)
static IOPCIDevice *tbUpstreamOf(IOPCIDevice *nhi) {
	IORegistryEntry *e = nhi;
	for (int i = 0; i < 8 && e; i++) {
		e = e->getParentEntry(gIOServicePlane);
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, e);
		UInt8 c = 0;
		if (!d || !d->findPCICapability(kIOPCICapabilityIDPCIExpress, &c) || !c)
			continue;
		if (((d->configRead16(c + 2) >> 4) & 0xF) == 0x5)
			return d->configRead16(kIOPCIConfigVendorID) == 0x8086 && d->configRead16(kIOPCIConfigDeviceID) == 0x1576 ? d : nullptr;
	}
	return nullptr;
}

// 1.4.3 (20:40 log, nothing plugged at boot): RP15's memory window read "off" in the hardware (base above limit) while
// IOPCIFamily's own "ranges" for RP15 say c4000000 + 0x18100000 (and the Ridge's upstream bridge below it had
// c4000000-dc0fffff): config cycles reached the Ridge, its NHI and Type-C xHCI, but no memory cycle passed RP15 -
// REG_FW_STS read ffffffff, the xHCI driver hit "hardware exception" at start (20:15 the same). With the adapter in
// from power on (19:34) the firmware had set the window at POST and the NHI answered. This writes RP15's three windows
// (memory, prefetchable 64-bit, I/O) as IOPCIFamily assigned them, when the hardware differs; the bridges below already
// match their own "ranges". Returns 1 when something was written.
static IOPCIDevice *tbRootPortOf(IOPCIDevice *d) {
	IORegistryEntry *e = d;
	for (int i = 0; i < 12 && e; i++) {
		IOPCIDevice *p = OSDynamicCast(IOPCIDevice, e);
		if (p && p->configRead16(kIOPCIConfigVendorID) == 0x8086 && p->configRead16(kIOPCIConfigDeviceID) == 0xa11e)
			return p;
		e = e->getParentEntry(gIOServicePlane);
	}
	return nullptr;
}
static int tbRootWindows(IOPCIDevice *rp, const char *why, char *res, size_t n) {
	res[0] = 0;
	OSData *r = rp ? OSDynamicCast(OSData, rp->getProperty("ranges")) : nullptr;
	if (!r || r->getLength() < 32 || rp->configRead16(kIOPCIConfigVendorID) == 0xFFFF)
		return 0;
	const uint32_t *w = (const uint32_t *)r->getBytesNoCopy();
	unsigned nw = r->getLength() / 4;
	uint64_t mb = 0, ms = 0, pb = 0, ps = 0, ib = 0, is = 0;
	for (unsigned i = 0; i + 8 <= nw; i += 8) {                // child phys.hi/mid/lo, parent x3, size hi/lo
		uint32_t sp = (w[i] >> 24) & 0x03, pf = (w[i] >> 30) & 1;
		uint64_t a = ((uint64_t)w[i + 1] << 32) | w[i + 2], z = ((uint64_t)w[i + 6] << 32) | w[i + 7];
		if (sp == 1) { ib = a; is = z; }
		else if (sp >= 2 && pf) { pb = a; ps = z; }
		else if (sp >= 2) { mb = a; ms = z; }
	}
	int wrote = 0;
	size_t l = 0;
	uint32_t m0 = rp->configRead32(0x20), p0 = rp->configRead32(0x24), pu0 = rp->configRead32(0x28), pl0 = rp->configRead32(0x2C);
	uint32_t i0 = rp->configRead32(0x1C), iu0 = rp->configRead32(0x30);
	if (ms && mb + ms - 1 <= 0xFFFFFFFFULL) {
		uint64_t lim = mb + ms - 1;
		uint32_t want = (uint32_t)(((mb >> 16) & 0xFFF0) | (((lim >> 16) & 0xFFF0) << 16));
		if ((m0 & 0xFFF0FFF0) != want) {
			rp->configWrite32(0x20, want);
			wrote = 1;
			l += (size_t)snprintf(res + l, n > l ? n - l : 0, "memory %08x -> %08x (%llx-%llx)", m0, rp->configRead32(0x20), mb, lim);
		}
	}
	if (ps && (p0 & 0xF) == 1) {                               // the prefetchable window decodes 64-bit addresses
		uint64_t lim = pb + ps - 1;
		uint32_t want = (uint32_t)((((pb >> 16) & 0xFFF0) | 1) | ((((lim >> 16) & 0xFFF0) | 1) << 16));
		if (p0 != want || pu0 != (uint32_t)(pb >> 32) || pl0 != (uint32_t)(lim >> 32)) {
			rp->configWrite32(0x28, (uint32_t)(pb >> 32));
			rp->configWrite32(0x2C, (uint32_t)(lim >> 32));
			rp->configWrite32(0x24, want);
			wrote = 1;
			l += (size_t)snprintf(res + l, n > l ? n - l : 0, "%sprefetchable %08x/%x/%x -> %08x (%llx-%llx)", l ? ", " : "", p0, pu0, pl0,
			              rp->configRead32(0x24), pb, lim);
		}
	}
	if (is && ib + is - 1 <= 0xFFFF) {
		uint64_t lim = ib + is - 1;
		uint32_t cap = i0 & 0x0F;                                  // 16- or 32-bit decode, read only
		uint32_t want = (uint32_t)((((ib >> 8) & 0xF0) | cap) | ((((lim >> 8) & 0xF0) | cap) << 8));
		if ((i0 & 0xFFFF) != want || (cap == 1 && iu0 != 0)) {
			if (cap == 1)
				rp->configWrite32(0x30, 0);
			rp->configWrite16(0x1C, (uint16_t)want);
			wrote = 1;
			l += (size_t)snprintf(res + l, n > l ? n - l : 0, "%sI/O %04x -> %04x (%llx-%llx)", l ? ", " : "", i0 & 0xFFFF,
			              rp->configRead16(0x1C), ib, lim);
		}
	}
	if (wrote) {
		char t[300];
		snprintf(t, sizeof(t), "Thunderbolt: RP15 windows (%s) set as IOPCIFamily assigned them: %s", why, res);
		IOLog(LOGP "%s\n", t);
		snprintf(res, n, "%s", t);
	}
	return wrote;
}

// Linux pcie2cio_write (): the Ridge's PCIe-to-CIO mailbox in the upstream bridge's vendor-specific extended
// capability (+0x30 command, +0x34 write data), polled 5 s for completion
static IOReturn tbPcie2Cio(IOPCIDevice *up, IOByteCount vs, uint32_t cs, uint32_t port, uint32_t index, uint32_t data) {
	up->extendedConfigWrite32(vs + 0x34, data);
	uint32_t cmd = index | ((port << 13) & 0x7E000) | ((cs << 19) & 0x180000) | (1u << 21) | (1u << 30);
	up->extendedConfigWrite32(vs + 0x30, cmd);
	for (int ms = 0; ms < 5000; ms += 50) {
		cmd = up->extendedConfigRead32(vs + 0x30);
		if (!(cmd & (1u << 30)))
			return (cmd & (1u << 31)) ? kIOReturnTimeout : kIOReturnSuccess;
		IOSleep(50);
	}
	return kIOReturnTimeout;
}

// Hold Dell's ICM off so Apple's driver is the connection manager.
//  - bit 0 (ICM_EN) clear: osy86's ThunderboltReset step - set ICM_EN_INVERT, wait 1 s (Apple's resetNHI follows)
//  - bit 0 set (19:34 log: 800001a1 - the ICM runs; Apple's driver then never found the root switch, the Type-C xHCI
//    died, and the boot before panicked in IOThunderboltConnectionManager::configurationThreadDone): Linux's
//    icm_firmware_reset () without ICM_EN_CPU, as osy86 describes it ("masking out REG_FW_STS_ICM_EN_CPU"):
//    CIO_RESET_REQ, then ICM_EN_INVERT with ICM_EN_CPU clear, then the Alpine Ridge CIO reset (switch config 0x50
//    bit 9 through the upstream bridge's mailbox), then up to 3 s for bit 0 to clear.
// Returns gIcmState.
static int tbIcmOff(IOPCIDevice *nhi, const char *why) {
	char res[220];
	uint16_t cmd = nhi->configRead16(kIOPCIConfigCommand);
	if (!(cmd & kIOPCICommandMemorySpace))
		nhi->setMemoryEnable(true);
	IOMemoryMap *map = nhi->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
	if (!map || map->getLength() < TB_REG_FW_STS + 4) {
		snprintf(res, sizeof(res), "ICM (%s): NHI BAR0 not mapped (%llu bytes)", why, map ? (unsigned long long)map->getLength() : 0ULL);
		gIcmState = 4;
	} else {
		volatile uint32_t *reg = (volatile uint32_t *)(map->getVirtualAddress() + TB_REG_FW_STS);
		uint32_t v = *reg;
		if (v == 0xFFFFFFFF) {
			snprintf(res, sizeof(res), "ICM (%s): NHI not answering (REG_FW_STS ffffffff)", why);
			gIcmState = 4;
		} else if ((v & TB_FW_ICM_EN) && !(v & (TB_FW_NVM_AUTH_DONE | TB_FW_CPU)) && (v & TB_FW_INVERT) &&
		           !PE_parse_boot_argn("-xpssmc-icmstrict", res, sizeof(res))) {
			// 1.4.5 (22:02 log): Apple's driver powers the NHI off and on as it starts (and the ICM stays halted -
			// 000001a3); 1.4.4 did the whole CIO reset again under it each time. Halted already: nothing to do.
			// After a power loss (S3, force power) the firmware is up again (NVM_AUTH_DONE) and the reset runs.
			gIcmState = 5;
			snprintf(res, sizeof(res), "ICM (%s): REG_FW_STS %08x - already halted (NVM_AUTH_DONE and ICM_EN_CPU clear), "
			         "nothing done", why, v);
		} else if (!(v & TB_FW_ICM_EN)) {
			*reg = v | TB_FW_INVERT;
			IOSleep(1000);
			gIcmState = 1;
			snprintf(res, sizeof(res), "ICM (%s): REG_FW_STS %08x -> %08x (not running; ICM_EN_INVERT set, held off)", why, v, *reg);
		} else {
			IOPCIDevice *up = tbUpstreamOf(nhi);
			IOByteCount vs = 0;
			if (up && !up->extendedFindPCICapability((UInt32)-0x0B, &vs))
				vs = 0;
			if (!up || !vs) {
				snprintf(res, sizeof(res), "ICM (%s): REG_FW_STS %08x, running; %s - not stopped", why, v,
				         up ? "no vendor capability on the upstream bridge" : "upstream bridge 8086:1576 not found");
				gIcmState = 6;
			} else {
				*reg = v | TB_FW_CIO_RESET_REQ;                  // the ICM's processor waits for the CIO reset
				uint32_t v1 = *reg;
				*reg = (v1 | TB_FW_INVERT) & ~TB_FW_CPU;           // ... and does not start again after it
				uint32_t v2 = *reg;
				IOReturn cr = tbPcie2Cio(up, vs, 2, 0, 0x50, 1u << 9);
				// 1.4.4: bit 0 is the enable bit this read-modify-write puts back, not a status (21:30 log: 000001a3
				// after 3 s). The firmware's own "up" flag is NVM_AUTH_DONE (bit 31): Linux waits for it after
				// starting the ICM, and reads it instead of bit 0 where bit 0 is always set. Halted: NVM_AUTH_DONE
				// and ICM_EN_CPU clear, ICM_EN_INVERT set. -xpssmc-icmstrict: the 1.4.1 test (bit 0 clear) again.
				char sf[8];
				bool strict = PE_parse_boot_argn("-xpssmc-icmstrict", sf, sizeof(sf));
				uint32_t v3 = v2;
				int ms = 0, held = 0;
				// 1.4.7 (22:48 log): halted is reached within the first reads and stayed so for 3 s every time
				// (21:30, 22:02, 22:25, 22:48); 500 ms of it is enough - the wait held Apple's driver 2 s at each wake
				for (; ms < (strict ? 3000 : 2000); ms += 50) {
					IOSleep(50);
					v3 = *reg;
					if (v3 == 0xFFFFFFFF || !(v3 & TB_FW_ICM_EN) || (v3 & TB_FW_NVM_AUTH_DONE))
						break;
					if (!strict && !(v3 & (TB_FW_NVM_AUTH_DONE | TB_FW_CPU)) && (v3 & TB_FW_INVERT)) {
						if ((held += 50) >= 500)
							break;
					} else
						held = 0;
				}
				bool halted = v3 != 0xFFFFFFFF && !(v3 & (TB_FW_NVM_AUTH_DONE | TB_FW_CPU)) && (v3 & TB_FW_INVERT);
				bool ok = v3 != 0xFFFFFFFF && (!(v3 & TB_FW_ICM_EN) || (!strict && halted));
				gIcmState = ok ? 5 : 6;
				snprintf(res, sizeof(res), "ICM (%s): REG_FW_STS %08x running -> %08x -> %08x, CIO reset (mailbox at 0x%llx) 0x%x, "
				         "after %d ms %08x: %s", why, v, v1, v2, (unsigned long long)vs, cr, ms, v3,
				         !ok ? (v3 & TB_FW_NVM_AUTH_DONE ? "still running (NVM_AUTH_DONE set again)" : "still running")
				         : (v3 & TB_FW_ICM_EN) ? "halted (NVM_AUTH_DONE and ICM_EN_CPU clear) - Apple's driver is the connection manager"
				         : "stopped - Apple's driver is the connection manager");
			}
		}
	}
	OSSafeReleaseNULL(map);
	if (!(cmd & kIOPCICommandMemorySpace))
		nhi->setMemoryEnable(false);
	IOLog(LOGP "Thunderbolt stage 4: %s\n", res);
	snprintf(gIcmLast, sizeof(gIcmLast), "%s", res);
	nhi->setProperty("xpssmc-icm", res);
	return gIcmState;
}

// Matches 8086:1575 with a probe score above Apple's AppleThunderboltHAL (IOPCIMatch 0x15008086&0xff00ffff, class
// 0x0880, score 0, default category - 19:34 log). IOKit probes every candidate of a category before it starts one,
// so this runs first. ICM held off: no attach, Apple's driver starts. ICM still running: XPSTBProbe attaches (and
// does nothing) so Apple's driver does NOT start - with the ICM running it cannot find the root switch, kills the
// Type-C xHCI and once panicked the machine. -xpssmc-tbapple: Apple's driver starts anyway.
class XPSTBProbe : public IOService {
	OSDeclareDefaultStructors(XPSTBProbe)
public:
	IOService *probe(IOService *provider, SInt32 *score) override;
	bool start(IOService *provider) override;
};
OSDefineMetaClassAndStructors(XPSTBProbe, IOService)

IOService *XPSTBProbe::probe(IOService *provider, SInt32 *score) {
	IOPCIDevice *nhi = OSDynamicCast(IOPCIDevice, provider);
	char flag[8];
	if (!nhi || !tbNatTables(nhi))                              // stages 0 - 3: nothing at all
		return nullptr;
	if (PE_parse_boot_argn("-xpssmc-notbnative", flag, sizeof(flag)) || PE_parse_boot_argn("-xpssmc-icmon", flag, sizeof(flag))) {
		IOLog(LOGP "Thunderbolt stage 4: NHI found, ICM left on (boot-arg)\n");
		nhi->setProperty("xpssmc-icm", "ICM left on (boot-arg)");
		snprintf(gIcmLast, sizeof(gIcmLast), "ICM left on (boot-arg)");
		gIcmState = 3;
		return nullptr;
	}
	int st = tbIcmOff(nhi, "before Apple's driver");
	if (st == 4) {                                              // 1.4.3: no memory cycles through RP15? set its windows, again
		char wr[300];
		if (tbRootWindows(tbRootPortOf(nhi), "the NHI did not answer", wr, sizeof(wr)))
			st = tbIcmOff(nhi, "before Apple's driver, RP15 windows set");
	}
	if (st == 1 || st == 5 || PE_parse_boot_argn("-xpssmc-tbapple", flag, sizeof(flag)))
		return nullptr;
	if (score)
		*score = 2000000;
	return this;                                                // keep the NHI from Apple's driver
}

bool XPSTBProbe::start(IOService *provider) {
	if (!IOService::start(provider))
		return false;
	IOLog(LOGP "Thunderbolt stage 4: the ICM is still running - Apple's Thunderbolt driver kept off the NHI (it panicked "
	      "with a running ICM); -xpssmc-tbapple lets it start anyway\n");
	setProperty("xpssmc-icm", gIcmLast);
	return true;
}

// 1.4.5 (22:02 log: the boot before panicked 193 s in - "A kext releasing a(n) AppleThunderboltNHISpeedTestService ...
// has corrupted the registry", AppleThunderboltNHISpeedTestPort::finalize, in IOService's terminate thread): Apple's
// NHI speed-test service (a diagnostic: Thunderbolt link speed tests, nothing else uses it) over-releases itself when
// the local node it sits on goes away. Matches the same provider (IOThunderboltLocalNode) in the same match category
// with a higher probe score, so IOKit starts this one there and never Apple's. -xpssmc-tbspeedtest: Apple's starts.
class XPSTBQuiet : public IOService {
	OSDeclareDefaultStructors(XPSTBQuiet)
public:
	IOService *probe(IOService *provider, SInt32 *score) override;
	bool start(IOService *provider) override;
};
OSDefineMetaClassAndStructors(XPSTBQuiet, IOService)

IOService *XPSTBQuiet::probe(IOService *provider, SInt32 *score) {
	char flag[8];
	if (PE_parse_boot_argn("-xpssmc-tbspeedtest", flag, sizeof(flag)))
		return nullptr;
	return this;
}

bool XPSTBQuiet::start(IOService *provider) {
	if (!IOService::start(provider))
		return false;
	IOLog(LOGP "Thunderbolt: Apple's NHI speed-test service kept off the local node (its finalize panicked); "
	      "-xpssmc-tbspeedtest lets it start\n");
	return true;
}

#include "XPSSMC_dell.h"

static uint64_t secondsUp() {
	uint64_t ns = 0, now = mach_absolute_time();
	absolutetime_to_nanoseconds(now, &ns);
	return ns / 1000000000ULL;
}

// 1.4.9: hibernation key hand-off. Two power states: on needs the root domain's power (kIOPMPowerOn), so XPSSMC drops
// to off as the system sleeps - after IOHibernateSystemSleep has put the key on the root domain, before the root
// domain's own setPowerState (IOHibernateSystemHasSlept syncs NVRAM there). Nothing here can keep the system awake:
// setPowerState answers at once, no assertion, no IOCancelPowerChange.
static IOPMPowerState xpsPowerStates[2] = {
	{kIOPMPowerStateVersion1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{kIOPMPowerStateVersion1, kIOPMPowerOn, kIOPMPowerOn, kIOPMPowerOn, 0, 0, 0, 0, 0, 0, 0, 0},
};

static uint32_t numProp(IORegistryEntry *e, const char *k, uint32_t dflt) {
	OSObject *o = e ? e->copyProperty(k) : nullptr;   // hib3k v2: a retained copy (powerd replaces these on another thread)
	OSNumber *n = OSDynamicCast(OSNumber, o);
	uint32_t v = n ? n->unsigned32BitValue() : dflt;
	if (o)
		o->release();
	return v;
}

// what macOS decided for this sleep, from the root domain (powerd's settings) and the battery's IOPMPowerSource
void XPSSMC::hibPower(int &ac, int &pct, bool *charging) {
	OSDictionary *m = IOService::serviceMatching("IOPMPowerSource");
	OSIterator *it = m ? IOService::getMatchingServices(m) : nullptr;
	OSSafeReleaseNULL(m);
	if (it) {
		while (IOService *s = OSDynamicCast(IOService, it->getNextObject())) {
			OSBoolean *ext = OSDynamicCast(OSBoolean, s->getProperty("ExternalConnected"));
			uint32_t cur = numProp(s, "CurrentCapacity", 0), max = numProp(s, "MaxCapacity", 0);
			if (!ext && !max)
				continue;
			if (ext)
				ac = ext->isTrue() ? 1 : 0;
			if (charging)
				*charging = s->getProperty("IsCharging") == kOSBooleanTrue;
			if (max && cur > 1)                   // crit2: a failed reading arrives as 0 or 1 mAh = not known
				pct = (int)((uint64_t)cur * 100 / max);
			break;
		}
		it->release();
	}
}

// hib13: timer (awake) and WillSleep. HibernationFixup sets its alarm from "Standby Delay" and hibernates by the
// larger of that and "Standby Timer", which powerd writes just before a sleep.
void XPSSMC::hibTiers(bool sleeping) {
	IOPMrootDomain *rd = getPMRootDomain();
	if (!hibKeyOn || !rd)
		return;
	for (int i = 0; !__sync_bool_compare_and_swap(&hibBusy, 0, 1); i++) {   // the other one is about to do the same
		if (i >= 50)
			return;
		IOSleep(1);
	}
	int ac = -1, pct = -1;
	hibPower(ac, pct);
	OSObject *seo = rd->copyProperty("Standby Enabled");
	bool se = seo == kOSBooleanTrue;
	OSSafeReleaseNULL(seo);
	seo = rd->copyProperty("AutoPowerOff Enabled");
	bool apo = seo == kOSBooleanTrue;
	OSSafeReleaseNULL(seo);
	uint32_t mode = numProp(rd, "Hibernate Mode", 0), sd = numProp(rd, "Standby Delay", kHibNone);
	uint32_t was = hibSet;
	HibDo d = hibPlan(ac, pct, mode, sd, se, apo, hibSet, hibNixed);
	if (d.standby >= 0) {
		rd->setProperty("Standby Enabled", d.standby ? kOSBooleanTrue : kOSBooleanFalse);
		IOLog(LOGP "hibernation: %s\n", d.standby ? "standby on again" : "held off, this macOS has no hibernation schedule yet");
	}
	if (d.apo)
		rd->setProperty("AutoPowerOff Enabled", kOSBooleanFalse);
	if (d.delay != kHibNone)
		rd->setProperty("Standby Delay", sd = d.delay, 32);
	if (sleeping && ac == 0 && mode == 3 && sd != kHibNone)   // always: an earlier sleep's timer may still be there
		rd->setProperty("Standby Timer", sd, 32);
	if (hibSet != was && hibSet != kHibNone)
		IOLog(LOGP "hibernation: %u min after sleep (battery %d %%)\n", hibSet / 60, pct);
	__sync_lock_release(&hibBusy);
}

// crit2: the same request as Apple menu > Sleep. Under 20 % hibTiers has the delay at 2 minutes already.
void XPSSMC::critCheck() {
	IOPMrootDomain *rd = getPMRootDomain();
	int ac = -1, pct = -1;
	if (critOff || !rd)
		return;
	bool charging = false;
	hibPower(ac, pct, &charging);
	if (!critPlan(charging ? 1 : ac, pct, (nsUp() - wakeNs) / 1000000000ULL, critN))
		return;
	IOLog(LOGP "battery at %d %%: going to sleep\n", pct);
	rd->receivePowerNotification(kIOPMSleepNow);
}

void XPSSMC::hibSleepNote() {
	IOPMrootDomain *rd = getPMRootDomain();
	int ac = -1, pct = -1;
	hibPower(ac, pct);
	uint32_t hm = numProp(rd, "Hibernate Mode", 0), sdl = numProp(rd, "Standby Delay", 0);   // hib3k v2: read once
	OSObject *seo = rd ? rd->copyProperty("Standby Enabled") : nullptr;
	int se = seo == kOSBooleanTrue ? 1 : 0;
	if (seo)
		seo->release();
	char w[200];
	snprintf(w, sizeof(w), "sleep #%u: %s, battery %d %%, Hibernate Mode %u, standby %s (delay %u s)", wakes + 1,
	         ac < 0 ? "power source ?" : ac ? "on the adapter" : "on battery", pct, hm, se ? "on" : "off", sdl);
	IOLog(LOGP "%s\n", w);
	setProperty("last-sleep-policy", w);
	char e[64];                                    // 1.4.12 hib3k: into the wake ring (RAM; flushed with the next W#)
	if (se)
		snprintf(e, sizeof(e), "p=b%d,a%d,h%u,s1,d%u ", pct, ac, hm, sdl);
	else
		snprintf(e, sizeof(e), "p=b%d,a%d,h%u,s0 ", pct, ac, hm);
	wakeAdd(e, WK_APPEND);
}

void XPSSMC::hibKeyToNvram() {
	IOPMrootDomain *rd = getPMRootDomain();
	OSData *rtc = rd ? OSDynamicCast(OSData, rd->getProperty("IOHibernateRTCVariables")) : nullptr;
	char w[160];
	if (!rtc) {                                    // no image this sleep (hibernatemode 0, or it was not written)
		setProperty("hibernate-key", "none at the last sleep (plain sleep, no image)");
		wakeAdd("K0 ", WK_APPEND);                   // 1.4.12 hib3k
		return;
	}
	const uint8_t *b = (const uint8_t *)rtc->getBytesNoCopy();
	if (rtc->getLength() != 44 || !b || b[0] != 'A' || b[1] != 'A' || b[2] != 'P' || b[3] != 'L') {
		snprintf(w, sizeof(w), "NOT handed over: IOHibernateRTCVariables is %u bytes, not AppleRTCHibernateVars",
		         rtc->getLength());
		char e[24];                                // 1.4.12 hib3k
		snprintf(e, sizeof(e), "Kbad%u ", rtc->getLength());
		wakeAdd(e, WK_APPEND);
	} else {
		IORegistryEntry *opt = IORegistryEntry::fromPath("/options", gIODTPlane);
		bool ok = opt && opt->setProperty("IOHibernateRTCVariables", rtc);
		OSObject *back = opt ? opt->copyProperty("IOHibernateRTCVariables") : nullptr;
		OSData *bd = OSDynamicCast(OSData, back);
		ok = ok && bd && bd->isEqualTo(rtc);
		OSSafeReleaseNULL(back);
		if (ok) {
			hibKeys++;
			if (OSData *t = OSData::withBytes("1", 1)) {   // hib13: goes out with the key
				hibTry = opt->setProperty("xpssmc-hibtry", t);
				t->release();
			}
		}
		OSSafeReleaseNULL(opt);
		wakeAdd(ok ? "K44 " : "Kfail ", WK_APPEND);   // 1.4.12 hib3k: RAM only; goes out with the next W# flush
		snprintf(w, sizeof(w), ok ? "handed to NVRAM at sleep (%u since start) - OpenCore can wake from the image"
		         : "NVRAM write FAILED (%u since start) - OpenCore will boot fresh", hibKeys);
	}
	IOLog(LOGP "hibernation key: %s\n", w);
	setProperty("hibernate-key", w);
}

IOReturn XPSSMC::setPowerState(unsigned long state, IOService *dev) {
	if (state == 0 && hibKeyOn)
		hibKeyToNvram();
	return IOPMAckImplied;
}

UInt8 XPSSMC::expCap(IOPCIDevice *d) {
	UInt8 off = 0;
	if (!d || !d->findPCICapability(kIOPCICapabilityIDPCIExpress, &off))
		return 0;
	return off;
}

IOPCIDevice *XPSSMC::findPCI(uint16_t ven, uint16_t dev) {
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	if (!m)
		return nullptr;
	IOPCIDevice *found = nullptr;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	if (!it)
		return nullptr;
	while (OSObject *o = it->getNextObject()) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
		if (d && d->configRead16(kIOPCIConfigVendorID) == ven && d->configRead16(kIOPCIConfigDeviceID) == dev) {
			found = d;
			found->retain();
			break;
		}
	}
	it->release();
	return found;
}

// 1.3.5: by the registry's vendor-id / device-id (no config read), so a device that stopped answering is still found
// 1.3.6: how many 8086:<dev> registry entries carry property <key> (IOPCIFamily's tunnel flags)
int XPSSMC::countPCIProp(uint16_t ven, uint16_t dev, const char *key) {
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	int n = 0;
	if (!m)
		return 0;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	if (!it)
		return 0;
	while (OSObject *o = it->getNextObject()) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
		OSData *v = d ? OSDynamicCast(OSData, d->getProperty("vendor-id")) : nullptr;
		OSData *i = d ? OSDynamicCast(OSData, d->getProperty("device-id")) : nullptr;
		if (v && i && v->getLength() >= 2 && i->getLength() >= 2 && *(const uint16_t *)v->getBytesNoCopy() == ven &&
		    *(const uint16_t *)i->getBytesNoCopy() == dev && d->getProperty(key))
			n++;
	}
	it->release();
	return n;
}

IOPCIDevice *XPSSMC::findPCIProp(uint16_t ven, uint16_t dev) {
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	if (!m)
		return nullptr;
	IOPCIDevice *found = nullptr;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	if (!it)
		return nullptr;
	while (OSObject *o = it->getNextObject()) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
		OSData *v = d ? OSDynamicCast(OSData, d->getProperty("vendor-id")) : nullptr;
		OSData *i = d ? OSDynamicCast(OSData, d->getProperty("device-id")) : nullptr;
		if (v && i && v->getLength() >= 2 && i->getLength() >= 2 &&
		    *(const uint16_t *)v->getBytesNoCopy() == ven && *(const uint16_t *)i->getBytesNoCopy() == dev) {
			found = d;
			found->retain();
			break;
		}
	}
	it->release();
	return found;
}

int XPSSMC::countPCI(uint16_t ven, uint16_t dev) {
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	int n = 0;
	if (!m)
		return 0;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	if (!it)
		return 0;
	while (OSObject *o = it->getNextObject()) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
		if (d && d->configRead16(kIOPCIConfigVendorID) == ven && d->configRead16(kIOPCIConfigDeviceID) == dev)
			n++;
	}
	it->release();
	return n;
}

const char *XPSSMC::driverOf(IOPCIDevice *d, char *out, size_t n) {
	snprintf(out, n, "no driver");
	if (!d)
		return out;
	OSIterator *kids = d->getChildIterator(gIOServicePlane);
	if (kids) {
		while (OSObject *o = kids->getNextObject()) {
			IOService *s = OSDynamicCast(IOService, o);
			if (s) {
				snprintf(out, n, "%s", s->getMetaClass()->getClassName());
				break;
			}
		}
		kids->release();
	}
	return out;
}

IOACPIPlatformDevice *XPSSMC::acpiOf(IOPCIDevice *d) {
	return d ? OSDynamicCast(IOACPIPlatformDevice, d->getProperty("acpi-device")) : nullptr;
}

// Thunderbolt / Type-C state; readForce also evaluates \_GPE.TFPS (a GPIO read, ADBG only)
void XPSSMC::tbCheck(const char *why, bool readForce) {
	tbFindRp15();
	uint16_t lnk = 0xFFFF, ssta = 0xFFFF;
	uint8_t sec = 0, sub = 0;
	if (rp15 && rp15Cap) {
		lnk = rp15->configRead16(rp15Cap + 0x12);
		ssta = rp15->configRead16(rp15Cap + 0x1A);
		sec = rp15->configRead8(0x19);
		sub = rp15->configRead8(0x1A);
	}
	if (readForce && amw0) {
		// 1.3.5: \_GPE.TFPS (GPIO read) through SSDT-TBDBG's \_SB.AMW0.XTFP - absolute names do not evaluate
		UInt32 v = 0;
		if (amw0->evaluateInteger("XTFP", &v) == kIOReturnSuccess && v != 0xFFFFFFFF)
			tbForce = v ? 1 : 0;
	}
	int ar = countPCI(0x8086, 0x1576);
	// 1.3.5: found by their registry IDs, so a controller that stopped answering shows as "not responding" (16:40 log:
	// the Type-C xHCI read 0xFFFF after its system error and the watch line said "no")
	IOPCIDevice *nhi = findPCIProp(0x8086, 0x1575), *xhc = findPCIProp(0x8086, 0x15b5);
	char dn[80], dx[80];
	driverOf(nhi, dn, sizeof(dn));
	driverOf(xhc, dx, sizeof(dx));
	if (nhi && nhi->configRead16(kIOPCIConfigVendorID) == 0xFFFF)
		strlcat(dn, ", not responding", sizeof(dn));
	if (xhc && xhc->configRead16(kIOPCIConfigVendorID) == 0xFFFF)
		strlcat(dx, ", not responding", sizeof(dx));
	int ctl = 0;
	OSDictionary *m = IOService::serviceMatching("IOThunderboltController");
	if (m) {
		OSIterator *it = IOService::getMatchingServices(m);
		m->release();
		if (it) {
			while (it->getNextObject())
				ctl++;
			it->release();
		}
	}
	bool up = lnk != 0xFFFF && (lnk & 0x2000);
	// 1.3.6: what IOPCIFamily made of it (stage 2): bridges with tunnel link-change interrupts, a tunnelled xHCI,
	// and whether its "PCI-Thunderbolt" lookup (RP15's ACPI node, recursive, device-tree plane) finds the key at all
	int tl = countPCIProp(0x8086, 0x1576, "IOPCITunnelLinkChange");
	bool xtun = xhc && xhc->getProperty("IOPCITunnelled");
	int pciTb = -1;
	if (IOACPIPlatformDevice *ra = acpiOf(rp15)) {
		OSObject *o = ra->copyProperty("PCI-Thunderbolt", gIODTPlane, kIORegistryIterateRecursively);
		pciTb = o || tl > 0 ? 1 : 0;                  // IOPCIFamily's tunnel bridges prove it saw the key
		OSSafeReleaseNULL(o);
	}
	char buf[440];
	if (!rp15)
		snprintf(buf, sizeof(buf), "RP15 (8086:a11e) not found");
	else
		snprintf(buf, sizeof(buf), "RP15 link %s %s GT/s x%u (%04x), slot %04x, bus %u-%u; Alpine Ridge 1576 x%d; NHI 1575 %s%s%s; "
		         "Type-C xHCI 15b5 %s%s%s%s; force power %s; IOThunderboltController x%d; PCI-Thunderbolt %s, tunnel bridges %d",
		         up ? "up" : "down", (lnk & 0xF) == 1 ? "2.5" : (lnk & 0xF) == 2 ? "5" : (lnk & 0xF) == 3 ? "8" : "?",
		         (lnk >> 4) & 0x3F, lnk, ssta, sec, sub, ar, nhi ? "yes (" : "no", nhi ? dn : "", nhi ? ")" : "",
		         xhc ? "yes (" : "no", xhc ? dx : "", xhc ? ")" : "", xtun ? " tunnelled" : "",
		         tbForce < 0 ? "unknown" : tbForce ? "on" : "off", ctl, pciTb < 0 ? "?" : pciTb ? "seen" : "not seen", tl);
	if (tbNat) {                                   // 1.4.0: stage 4 - the last ICM step, short
		static const char *icn[] = {"not seen yet", "held off", "bit 0 set, left", "left on (boot-arg)", "step failed",
		                            "stopped", "still running, Apple's driver kept off"};
		const char *ic = icn[gIcmState >= 0 && gIcmState <= 6 ? gIcmState : 4];
		size_t bl = strlen(buf);
		snprintf(buf + bl, sizeof(buf) - bl, "; stage 4, ICM %s", ic);
		setProperty("tb-icm", gIcmLast[0] ? gIcmLast : "not seen yet");
	}
	if (tbHp || tbNat) {                           // 1.4.2
		size_t bl = strlen(buf);
		snprintf(buf + bl, sizeof(buf) - bl, "; Dell hot-plug SMI %s", tbSmi == 0 ? "off" : tbSmi > 0 ? "on" : "not changed");
	}
	if (tbNhi && tbNhi->getProperty("IOPCIDeviceDeadOnRestore")) { // 1.4.6: the NHI the same way (22:25 log)
		size_t bl = strlen(buf);
		snprintf(buf + bl, sizeof(buf) - bl, "; macOS marked the NHI dead at a wake (a restart brings it back)");
	}
	if (tbUp && tbUp->getProperty("IOPCIDeviceDeadOnRestore")) {   // 1.4.4: IOPCIFamily does not restore it again
		size_t bl = strlen(buf);
		snprintf(buf + bl, sizeof(buf) - bl, "; macOS marked the Ridge dead at a wake (a restart brings it back)");
		if (!tbUpDeadSaid) {
			tbUpDeadSaid = true;
			IOLog(LOGP "Thunderbolt: macOS marked the Ridge's upstream bridge dead at a wake (IOPCIDeviceDeadOnRestore) - "
			      "IOPCIFamily does not restore it again; a restart brings it back\n");
		}
	}
	OSDictionary *st = OSDictionary::withCapacity(10);
	if (st) {
		OSNumber *n;
#define PUTN(k, v) if ((n = OSNumber::withNumber((unsigned long long)(v), 32))) { st->setObject(k, n); n->release(); }
		PUTN("rp15-present", rp15 ? 1 : 0);
		PUTN("rp15-link", lnk);
		PUTN("tunnel-bridges", tl);                // 1.3.6
		PUTN("pci-thunderbolt", pciTb < 0 ? 2 : pciTb);
		PUTN("xhci-tunnelled", xtun ? 1 : 0);
		PUTN("rp15-slot", ssta);
		PUTN("rp15-bus-secondary", sec);
		PUTN("rp15-bus-subordinate", sub);
		PUTN("ridge-bridges", ar);
		PUTN("nhi", nhi ? 1 : 0);
		PUTN("typec-xhci", xhc ? 1 : 0);
		PUTN("force-power", tbForce < 0 ? 2 : tbForce);
		PUTN("tb-controllers", ctl);
		PUTN("test-commands", tbTest ? 1 : 0);
#undef PUTN
		OSString *s1 = OSString::withCString(dn), *s2 = OSString::withCString(dx);
		if (s1) { st->setObject("nhi-driver", s1); s1->release(); }
		if (s2) { st->setObject("typec-driver", s2); s2->release(); }
		setProperty("tb-state", st);
		st->release();
	}
	if (nhi)
		nhi->release();
	if (xhc)
		xhc->release();
	if (strcmp(buf, tbLast) || readForce) {
		if (strcmp(buf, tbLast))
			IOLog(LOGP "Thunderbolt (%s): %s\n", why, buf);
		snprintf(tbLast, sizeof(tbLast), "%s", buf);
		setProperty("tb-status", buf);
	}
}

static bool cmdArg(const char *c, const char *name, int *a, int *b) {
	size_t l = strlen(name);
	if (strncmp(c, name, l) || (c[l] != ' ' && c[l] != 0))
		return false;
	const char *p = c + l;
	int *out[2] = {a, b};
	for (int i = 0; i < 2 && out[i]; i++) {
		while (*p == ' ')
			p++;
		if (*p < '0' || *p > '9')
			return false;
		int v = 0;
		while (*p >= '0' && *p <= '9' && v < 10000000)
			v = v * 10 + (*p++ - '0');
		*out[i] = v;
	}
	return true;
}

#include "XPSSMC_uv.h"                               // 1.4.22 uv1: needs cmdArg and rdmsr64x
#include "XPSSMC_epp.h"                              // 1.4.29 epp1: after XPSSMC_uv.h

// bkl1 (17 Dec 2026): the panel backlight as the hardware has it, read only (nothing is ever written here).
// Sunrise Point, the 9550's PCH: BLC_PWM_PCH_CTL1 0xC8250 (bit 31 PWM on, bit 29 inverted) and BLC_PWM_PCH_CTL2
// 0xC8254 (period << 16 | duty); SOUTH_CHICKEN1 0xC2000 bit 0 sets the PWM step (set 128, clear 16 clocks of 24 MHz).
// Apple's Kaby Lake framebuffer writes period 0x56C (1388) with each level. WhateverGreen's Coffee Lake fixes
// (BLR / BLT) write the firmware's start-up value back and the level to 0xC8258, which this PCH lacks: the report
// says so when one is on. "xpssmc-backlight" keeps the last 4 reports; each also goes to the kernel log.
static uint32_t gBklTick;
static volatile UInt32 gBklBusy;
static char gBklHist[4][200];
static void bklReport(IOService *me, const char *why) {
	if (!OSCompareAndSwap(0, 1, &gBklBusy))
		return;
	IOPCIDevice *gpu = nullptr;
	if (OSDictionary *m = IOService::serviceMatching("IOPCIDevice")) {
		if (OSIterator *it = IOService::getMatchingServices(m)) {
			while (OSObject *o = it->getNextObject()) {
				IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
				if (d && !d->isInactive() && d->getBusNumber() == 0 && d->getDeviceNumber() == 2 && d->getFunctionNumber() == 0 &&
				    d->configRead16(kIOPCIConfigVendorID) == 0x8086) {
					d->retain();
					gpu = d;
					break;
				}
			}
			it->release();
		}
		m->release();
	}
	char line[200];
	if (!gpu) {
		snprintf(line, sizeof(line), "%s: no Intel graphics at 0:2.0", why);
	} else {
		IOMemoryMap *map = (gpu->configRead16(kIOPCIConfigCommand) & kIOPCICommandMemorySpace) ?
			gpu->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0) : nullptr;
		if (!map || map->getLength() < 0xC8258) {
			snprintf(line, sizeof(line), "%s: graphics registers not mapped", why);
		} else {
			volatile uint8_t *base = (volatile uint8_t *)map->getVirtualAddress();
			uint32_t c1 = *(volatile uint32_t *)(base + 0xC8250), c2 = *(volatile uint32_t *)(base + 0xC8254);
			uint32_t sc = *(volatile uint32_t *)(base + 0xC2000);
			uint32_t per = c2 >> 16, duty = c2 & 0xFFFF, step = (sc & 1) ? 128 : 16;
			char f[8];
			bool cfl = gpu->getProperty("enable-backlight-registers-fix") || gpu->getProperty("enable-backlight-registers-alternative-fix") ||
			           PE_parse_boot_argn("-igfxblr", f, sizeof(f)) || PE_parse_boot_argn("-igfxblt", f, sizeof(f));
			if (c2 == 0xFFFFFFFFu)
				snprintf(line, sizeof(line), "%s: registers not answering (ffffffff)", why);
			else
				snprintf(line, sizeof(line), "%s: PWM %s%s, period %u, duty %u (%u %%), step %u, %u Hz%s", why,
				         (c1 & 0x80000000u) ? "on" : "off", (c1 & 0x20000000u) ? " inverted" : "", per, duty,
				         per ? duty * 100u / per : 0u, step, per ? 24000000u / (per * step) : 0u,
				         cfl ? " - WhateverGreen BLR/BLT is on: it holds this level (wrong on Sunrise Point)" : "");
		}
		OSSafeReleaseNULL(map);
		gpu->release();
	}
	IOLog(LOGP "backlight %s\n", line);
	memmove(gBklHist[1], gBklHist[0], sizeof(gBklHist) - sizeof(gBklHist[0]));
	snprintf(gBklHist[0], sizeof(gBklHist[0]), "%s", line);
	char all[4 * 200 + 8];
	size_t o = 0;
	for (int i = 0; i < 4 && gBklHist[i][0] && o < sizeof(all) - 1; i++)
		o += (size_t)snprintf(all + o, sizeof(all) - o, "%s%s", i ? " | " : "", gBklHist[i]);
	me->setProperty("xpssmc-backlight", all);
	OSCompareAndSwap(1, 0, &gBklBusy);
}

// 1.4.17 pwr1 (24 Dec 2026): two readings for the battery, nothing is ever written. About 16 W of the 24 W on battery is drawn
// outside the processor, so: is the NVIDIA chip really off (SSDT-TFGF's XDGP: the levels Dell's own PGOF sets), and does the panel
// refresh itself (PSR), which the display engine needs for its deep idle states DC5 / DC6 (powermetrics: DC6 always 0 %)?
// Offsets from Linux i915: 0x45504 DC_STATE_EN, 0x45404 power wells (bit 28 = well 1 on), 0x46000 CDCLK_CTL, 0x80000 firmware (DMC),
// 0x80030 / 0x8002C DC5 / DC6 counts, 0x6F800 / 40 / 44 PSR control / status / count, 0x6F900 PSR2 control. Read twice, 10 s apart.
static uint32_t gPwrTick;
static const char *gPwrWhy = "";
static bool gPwrSecond;
static uint32_t gPwrWas[3];
static char gPwrHist[4][420];
static void pwrPlan(const char *why, uint32_t at) {
	gPwrWhy = why;
	gPwrSecond = false;
	gPwrTick = at;
}
static IOPCIDevice *pciAt(int dev, int bus = 0) {      // retained: <bus>:<dev>.0
	IOPCIDevice *r = nullptr;
	if (OSDictionary *m = IOService::serviceMatching("IOPCIDevice")) {
		if (OSIterator *it = IOService::getMatchingServices(m)) {
			while (OSObject *o = it->getNextObject()) {
				IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
				if (d && !d->isInactive() && d->getBusNumber() == bus && d->getDeviceNumber() == dev && d->getFunctionNumber() == 0) {
					d->retain();
					r = d;
					break;
				}
			}
			it->release();
		}
		m->release();
	}
	return r;
}
// true = first half done, call again in 10 s
static bool pwrReport(IOService *me, IOACPIPlatformDevice *amw) {
	static const uint32_t cnt[3] = {0x80030, 0x8002C, 0x6F844};
	char gfx[230] = "graphics registers not mapped", nv[170];
	IOPCIDevice *g = pciAt(2);
	IOMemoryMap *map = g && g->configRead16(kIOPCIConfigVendorID) == 0x8086 && (g->configRead16(kIOPCIConfigCommand) & kIOPCICommandMemorySpace) ?
		g->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0) : nullptr;
	if (map && map->getLength() >= 0x90000) {
		volatile uint8_t *b = (volatile uint8_t *)map->getVirtualAddress();
		auto rd = [b](uint32_t o) { return *(volatile uint32_t *)(b + o); };
		uint32_t wells = rd(0x45404), now[3];
		bool up = wells != 0xFFFFFFFFu && (wells & 0x10000000u);     // the PSR registers sit in power well 1
		for (int i = 0; i < 3; i++)
			now[i] = i < 2 || up ? rd(cnt[i]) : 0;
		if (!gPwrSecond) {
			for (int i = 0; i < 3; i++)
				gPwrWas[i] = now[i];
		} else if (wells == 0xFFFFFFFFu) {
			snprintf(gfx, sizeof(gfx), "graphics registers not answering");
		} else {
			uint32_t c = up ? rd(0x6F800) : 0, st = up ? rd(0x6F840) : 0, c2 = up ? rd(0x6F900) : 0;
			snprintf(gfx, sizeof(gfx), "panel self refresh %s (%08x %08x %08x, count +%u), display idle allowed %x, DC5 +%u, DC6 +%u, "
			         "display firmware %s, power wells %08x, clock %08x", !up ? "not readable" : (c | c2) & 0x80000000u ? "on" : "off", c, st, c2,
			         (now[2] - gPwrWas[2]) & 0xFFFFFFu, rd(0x45504), now[0] - gPwrWas[0], now[1] - gPwrWas[1], rd(0x80000) ? "loaded" : "NOT loaded",
			         wells, rd(0x46000));
		}
	}
	OSSafeReleaseNULL(map);
	OSSafeReleaseNULL(g);
	if (!gPwrSecond)
		return gPwrSecond = true;
	gPwrSecond = false;
	UInt32 v = 0;
	if (!amw || amw->validateObject("XDGP") != kIOReturnSuccess || amw->evaluateInteger("XDGP", &v) != kIOReturnSuccess || !(v & 0x100))
		snprintf(nv, sizeof(nv), "NVIDIA chip: power line not readable (%x)", (unsigned)v);
	else
		snprintf(nv, sizeof(nv), "NVIDIA chip: power line %s, reset %s, third line %u", (v & 1) ? "ON" : "off", (v & 2) ? "held" : "released",
		         (unsigned)(v >> 2) & 1);
	size_t n = strlen(nv);
	if (IOPCIDevice *p = pciAt(1)) {
		UInt8 cap = 0;
		uint16_t ls = p->findPCICapability(kIOPCICapabilityIDPCIExpress, &cap) && cap ? p->configRead16(cap + 0x12) : 0xFFFF;
		snprintf(nv + n, sizeof(nv) - n, ", its PCIe port %04x, link status %04x", p->configRead16(kIOPCIConfigDeviceID), ls);
		p->release();
	} else {
		snprintf(nv + n, sizeof(nv) - n, ", its PCIe port not listed");
	}
	memmove(gPwrHist[1], gPwrHist[0], sizeof(gPwrHist) - sizeof(gPwrHist[0]));
	snprintf(gPwrHist[0], sizeof(gPwrHist[0]), "%s: %s; %s", gPwrWhy, nv, gfx);
	IOLog(LOGP "power, %s: %s\n", gPwrWhy, nv);
	IOLog(LOGP "power, %s: %s\n", gPwrWhy, gfx);
	static char all[4 * 422];
	size_t o = 0;
	for (int i = 0; i < 4 && gPwrHist[i][0] && o < sizeof(all) - 1; i++)
		o += (size_t)snprintf(all + o, sizeof(all) - o, "%s%s", i ? " | " : "", gPwrHist[i]);
	me->setProperty("xpssmc-power", all);
	return false;
}

// 1.4.23 gidle1 (30 Dec 2026): does the graphics chip still rest (RC6)? In a session of 26 Dec it stopped after the wake of 15:38: RC6 97 % before,
// 0 % after, also after three hibernations, and then the processor package never idles either. Reads only: no forcewake is taken, nothing is
// written. Offsets from Linux i915: acks of forcewake 0x130044 GT, 0x0D84 render, 0x0D88 media (WhateverGreen uses bits 1 and 2, 15 as a fallback),
// 0x138108 RC6 counter (1.28 us a step): readable at any time. 0xA090 RC control, 0xA094 RC state, 0x8504 RC6 context (0 = lost, a known fault of
// Gen8 / Gen9) mean something only while the GT is awake. One look a second, 10 seconds long. A bit that is set in every look = somebody holds the
// chip awake; no such bit and a counter that stands = RC6 is off or broken, and the last three say which.
// 1.4.25 gfreq1 (31 Dec 2026): powermetrics says 350 MHz at any load, so each look also reads the speed itself: 0xA01C (RPSTAT), bits 31 to 23
// in steps of 50 / 3 MHz. It reads 0 while the chip rests: such a look is not counted. Command "gfx-load" = one series now, during a load.
static uint32_t gIdlTick, gIdlCnt, gIdlAnd[3], gIdlSet[3], gIdlFn, gIdlFsum, gIdlFlo, gIdlFhi;
static int gIdlN;
static const char *gIdlWhy = "";
static char gIdlHist[4][370];
static void idlPlan(const char *why, uint32_t at) {
	gIdlWhy = why;
	gIdlN = 0;
	gIdlTick = at;
}
static bool idlLook(IOService *me, IOPCIDevice *g) {   // true = again in a second
	static const uint32_t ack[3] = {0x130044, 0x0D84, 0x0D88};
	char s[330] = "graphics registers not mapped";
	IOMemoryMap *map = g && g->configRead16(kIOPCIConfigVendorID) == 0x8086 && (g->configRead16(kIOPCIConfigCommand) & kIOPCICommandMemorySpace) ?
		g->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0) : nullptr;
	if (map && map->getLength() >= 0x140000) {
		volatile uint8_t *b = (volatile uint8_t *)map->getVirtualAddress();
		auto rd = [b](uint32_t o) { return *(volatile uint32_t *)(b + o); };
		uint32_t c = rd(0x138108);
		if (!gIdlN) {
			gIdlCnt = c;
			gIdlFn = gIdlFsum = gIdlFhi = 0;
			gIdlFlo = ~0u;
			for (int i = 0; i < 3; i++) {
				gIdlAnd[i] = 0xFFFFFFFFu;
				gIdlSet[i] = 0;
			}
		}
		for (int i = 0; i < 3; i++) {
			uint32_t v = rd(ack[i]);
			gIdlAnd[i] &= v;
			gIdlSet[i] += (v & 0xFFFF) != 0;
		}
		uint32_t f = rd(0xA01C), mhz = f == 0xFFFFFFFFu ? 0 : ((f >> 23) * 50 + 1) / 3;
		if (mhz) {
			gIdlFn++;
			gIdlFsum += mhz;
			gIdlFlo = mhz < gIdlFlo ? mhz : gIdlFlo;
			gIdlFhi = mhz > gIdlFhi ? mhz : gIdlFhi;
		}
		if (++gIdlN <= 10) {
			map->release();
			return true;
		}
		uint32_t d = c - gIdlCnt, pct = (uint32_t)((uint64_t)d * 128 / 10000000);      // of about 10 s
		if (c == 0xFFFFFFFFu && gIdlAnd[0] == 0xFFFFFFFFu) {
			snprintf(s, sizeof(s), "graphics registers not answering");
		} else {
			int n = snprintf(s, sizeof(s), "deep idle (RC6) about %u %% (counter +%u); held awake in every look: GT %04x, render %04x, media %04x; "
			                 "awake in %u, %u, %u of 11 looks", pct > 100 ? 100 : pct, d, gIdlAnd[0] & 0xFFFF, gIdlAnd[1] & 0xFFFF, gIdlAnd[2] & 0xFFFF,
			                 gIdlSet[0], gIdlSet[1], gIdlSet[2]);
			if (gIdlFn)
				n += snprintf(s + n, sizeof(s) - n, "; speed %u to %u MHz, average %u, in %u looks", gIdlFlo, gIdlFhi, gIdlFsum / gIdlFn, gIdlFn);
			else
				n += snprintf(s + n, sizeof(s) - n, "; speed reads 0 in every look");
			if (!d || (rd(ack[0]) & 0xFFFF))
				snprintf(s + n, sizeof(s) - n, "; RC control %08x, state %08x, context %08x", rd(0xA090), rd(0xA094), rd(0x8504));
			else
				snprintf(s + n, sizeof(s) - n, "; asleep at the end, as it should be");
		}
	}
	OSSafeReleaseNULL(map);
	gIdlN = 0;
	memmove(gIdlHist[1], gIdlHist[0], sizeof(gIdlHist) - sizeof(gIdlHist[0]));
	snprintf(gIdlHist[0], sizeof(gIdlHist[0]), "%s: %s", gIdlWhy, s);
	IOLog(LOGP "graphics idle, %s\n", gIdlHist[0]);
	static char all[4 * 373 + 4];
	size_t o = 0;
	for (int i = 0; i < 4 && gIdlHist[i][0] && o < sizeof(all) - 1; i++)
		o += (size_t)snprintf(all + o, sizeof(all) - o, "%s%s", i ? " | " : "", gIdlHist[i]);
	me->setProperty("xpssmc-gfxidle", all);
	return false;
}

// 1.4.18 irq2 (24 Dec 2026): irq1 named the holder of the old line, in every reading: 0:1d.0 (8086:a118, RP09), the port the SSD sits behind, about
// 100,000 interrupts a second. Nothing in macOS answers for that port (no hot plug, no link change handler), and the SSD has its own
// messages (MSI-X), so the port's own interrupt has no use. Here: what is switched on and what has happened goes into the property xpssmc-rp09;
// the cause that is both on and pending is switched off at its source; then the port's own line is switched off (command bit 10, which leaves
// the interrupts of the SSD alone). Only this port's own registers, never the SSD or its link; no status bit is cleared. The settings come
// back at a wake, so it runs with every irqReport. Off with -xpssmc-noirqfix (it still reports).
static char gPortHist[3][360];
static unsigned portHeld(IOPCIDevice *p) {
	unsigned hits = 0;
	for (int i = 0; i < 8; i++) {
		uint16_t st = p->configRead16(kIOPCIConfigStatus);
		hits += st != 0xFFFF && (st & 0x8);
		IODelay(100);
	}
	return hits;
}
static void portQuiet(IOService *me, const char *why) {
	IOPCIDevice *p = pciAt(0x1D);
	UInt8 c = 0, m = 0;
	if (!p || p->configRead32(kIOPCIConfigVendorID) != 0xA1188086 || p->getProperty("IOPCIHotPlug") ||
	    !p->findPCICapability(kIOPCICapabilityIDPCIExpress, &c) || !c) {
		OSSafeReleaseNULL(p);
		return;
	}
	IOByteCount aer = 0;
	if (!p->extendedFindPCICapability((UInt32)kIOPCIExpressCapabilityIDErrorReporting, &aer) || aer < 0x100)
		aer = 0;
	unsigned held = portHeld(p), after = held;
	uint16_t cmd = p->configRead16(kIOPCIConfigCommand), lc = p->configRead16(c + 0x10), ls = p->configRead16(c + 0x12), sc = p->configRead16(c + 0x18),
	         ss = p->configRead16(c + 0x1A), rc = p->configRead16(c + 0x1C);
	uint32_t rs = p->configRead32(c + 0x20), ec = aer ? p->extendedConfigRead32(aer + 0x2C) : 0, es = aer ? p->extendedConfigRead32(aer + 0x30) : 0,
	         cor = aer ? p->extendedConfigRead32(aer + 0x10) : 0, unc = aer ? p->extendedConfigRead32(aer + 4) : 0;
	bool msi = p->findPCICapability(0x05, &m) && m && (p->configRead16(m + 2) & 1);
	char f[24], did[90] = "";
	bool ok = !msi && cmd != 0xFFFF && lc != 0xFFFF && sc != 0xFFFF && rc != 0xFFFF && ec != 0xFFFFFFFFu && !PE_parse_boot_argn("-xpssmc-noirqfix", f, sizeof(f));
	if (ok && held == 8) {
		uint16_t lb = (uint16_t)(((ls & 0x4000) ? 0x400 : 0) | ((ls & 0x8000) ? 0x800 : 0)) & lc;     // link bandwidth: by itself, by request
		if (lb) {
			p->configWrite16(c + 0x10, lc & (uint16_t)~lb);
			strlcat(did, " link speed notice off,", sizeof(did));
		}
		// slot: the events that are on (bits 0 to 4, 12) and have happened (status bits 0 to 4, 8), sent while bit 5 is set
		if ((sc & 0x20) && ((sc & ss & 0x1F) || ((sc & 0x1000) && (ss & 0x100)))) {
			p->configWrite16(c + 0x18, sc & (uint16_t)~0x20);
			strlcat(did, " slot notice off,", sizeof(did));
		}
		if ((rc & 0x8) && (rs & 0x10000)) {
			p->configWrite16(c + 0x1C, rc & (uint16_t)~0x8);
			strlcat(did, " wake notice off,", sizeof(did));
		}
		// errors: corrected (status bit 0), not fatal (5), fatal (6); each with its own switch, bits 0 to 2
		uint32_t eb = ec & (((es & 0x1) ? 1u : 0) | ((es & 0x20) ? 2u : 0) | ((es & 0x40) ? 4u : 0));
		if (eb) {
			p->extendedConfigWrite32(aer + 0x2C, ec & ~eb);
			strlcat(did, " error notice off,", sizeof(did));
		}
		if (did[0])
			after = portHeld(p);
	}
	if (ok && !(cmd & 0x400)) {
		p->configWrite16(kIOPCIConfigCommand, cmd | 0x400);
		strlcat(did, (p->configRead16(kIOPCIConfigCommand) & 0x400) ? " line off," : " line NOT off,", sizeof(did));
	}
	memmove(gPortHist[1], gPortHist[0], sizeof(gPortHist) - sizeof(gPortHist[0]));
	snprintf(gPortHist[0], sizeof(gPortHist[0]), "%s: held %u/8, then %u/8;%s command %04x, link %04x %04x, slot %04x %04x, root %04x %08x, "
	         "errors %x %08x corrected %x other %x%s", why, held, after, did[0] ? did : ok ? " nothing to do," : " not changed,", cmd, lc, ls, sc, ss, rc, (unsigned)rs,
	         (unsigned)ec, (unsigned)es, (unsigned)cor, (unsigned)unc, msi ? ", MSI" : "");
	// lnk1: the SSD's end of the link as well (link control bit 6, common clock, must be the same at both ends). Only read
	int bus = p->configRead8(0x19);
	if (IOPCIDevice *d = bus > 0 && bus < 0xFF ? pciAt(0, bus) : nullptr) {
		UInt8 dc = 0;
		size_t l = strlen(gPortHist[0]);
		if (d->findPCICapability(kIOPCICapabilityIDPCIExpress, &dc) && dc)
			snprintf(gPortHist[0] + l, sizeof(gPortHist[0]) - l, ", SSD link %04x %04x", d->configRead16(dc + 0x10), d->configRead16(dc + 0x12));
		d->release();
	}
	IOLog(LOGP "SSD port, %s\n", gPortHist[0]);
	static char all[3 * 363];
	size_t n = 0;
	for (int i = 0; i < 3 && gPortHist[i][0] && n < sizeof(all) - 1; i++)
		n += (size_t)snprintf(all + n, sizeof(all) - n, "%s%s", i ? " | " : "", gPortHist[i]);
	me->setProperty("xpssmc-rp09", all);
	p->release();
}

// irq1 (24 Dec 2026): who holds an interrupt line. In three of five readings processor 0 took 65,000 to 160,000 interrupts a second on vector
// 0x50, the old shared line (GSI 16), so far only with the charger in. A device with an interrupt pending (status bit 3), the old line not switched
// off (command bit 10) and no MSI is the one. Eight looks 100 us apart, nothing for a device in D3.
// The one write, from 5 min after the start on (every driver has attached by then): a device that no driver uses (no client) and that holds the
// line in all eight looks gets command bit 10, as Linux does. Nobody answers for it. A device with a driver is only named, never changed.
static uint32_t gIrqTick, gIrqAcTick;                  // 5 min after a wake; 10 s after the charger came or went
static int gIrqAc = -1;
static char gIrqHist[6][360];
static void irqReport(IOService *me, const char *why, bool settled) {
	char hold[230] = "", quiet[90] = "";
	size_t h = 0, q = 0;
	unsigned seen = 0, silent = 0, asleep3 = 0;
	IOService *rd = (IOService *)IOService::getPMRootDomain();
	OSObject *hso = rd ? rd->copyProperty("IOHibernateState") : nullptr;
	OSNumber *hn = OSDynamicCast(OSNumber, hso);
	OSData *hd = OSDynamicCast(OSData, hso);
	unsigned hib = hn ? hn->unsigned32BitValue() : hd && hd->getLength() >= 4 ? *(const uint32_t *)hd->getBytesNoCopy() : 0;
	OSSafeReleaseNULL(hso);
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	OSIterator *it = m ? IOService::getMatchingServices(m) : nullptr;
	while (OSObject *o = it ? it->getNextObject() : nullptr) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
		if (!d || d->isInactive())
			continue;
		// behind the graphics port (0:1.0) sits the NVIDIA chip, switched off: never asked
		IORegistryEntry *up = d->getParentEntry(gIOServicePlane);
		IOPCIDevice *port = up ? OSDynamicCast(IOPCIDevice, up->getParentEntry(gIOServicePlane)) : nullptr;
		if (port && port->getBusNumber() == 0 && port->getDeviceNumber() == 1)
			continue;
		uint16_t ven = d->configRead16(kIOPCIConfigVendorID);
		if (ven == 0xFFFF) {
			silent++;
			continue;
		}
		UInt8 pm = 0;
		if (d->findPCICapability(kIOPCICapabilityIDPowerManagement, &pm) && pm && (d->configRead16(pm + 4) & 3) == 3) {
			asleep3++;
			continue;
		}
		seen++;
		unsigned hits = 0;
		for (int i = 0; i < 8; i++) {
			uint16_t st = d->configRead16(kIOPCIConfigStatus);
			hits += st != 0xFFFF && (st & 0x8);
			IODelay(100);
		}
		if (!hits)
			continue;
		UInt8 a = 0, b = 0;
		bool msi = (d->findPCICapability(0x05, &a) && a && (d->configRead16(a + 2) & 1)) || (d->findPCICapability(0x11, &b) && b && (d->configRead16(b + 2) & 0x8000));
		bool off = msi || (d->configRead16(kIOPCIConfigCommand) & 0x400);
		bool mute = settled && !off && hits == 8 && !d->getClient() && !(d->getBusNumber() == 0 && d->getDeviceNumber() == 0x15);   // 0:15.x: trackpad, touchscreen
		if (mute)
			d->configWrite16(kIOPCIConfigCommand, (uint16_t)(d->configRead16(kIOPCIConfigCommand) | 0x400));
		char one[80];
		int l = snprintf(one, sizeof(one), " %x:%x.%x %04x:%04x %u/8 pin %u line %u%s", d->getBusNumber(), d->getDeviceNumber(), d->getFunctionNumber(), ven,
		                 d->configRead16(kIOPCIConfigDeviceID), hits, d->configRead8(kIOPCIConfigInterruptPin),
		                 d->configRead8(kIOPCIConfigInterruptLine),
		                 mute ? " (no driver: switched off)" : d->getClient() ? "" : " (no driver)");
		if (l <= 0 || l >= (int)sizeof(one))
			continue;
		if (off) {
			if (q + l < sizeof(quiet)) { strlcpy(quiet + q, one, sizeof(quiet) - q); q += l; }
		} else if (h + l < sizeof(hold)) {
			strlcpy(hold + h, one, sizeof(hold) - h);
			h += l;
		}
	}
	OSSafeReleaseNULL(it);
	OSSafeReleaseNULL(m);
	memmove(gIrqHist[1], gIrqHist[0], sizeof(gIrqHist) - sizeof(gIrqHist[0]));
	snprintf(gIrqHist[0], sizeof(gIrqHist[0]), "%s%s%s: holding the old line:%s; pending but not on it:%s; %u read, %u in D3, %u silent", why,
	         hib == 2 ? " (last wake from hibernation)" : "", gIrqAc < 0 ? "" : gIrqAc ? ", charger in" : ", on battery", h ? hold : " none", q ? quiet : " none", seen, asleep3, silent);
	IOLog(LOGP "interrupts, %s\n", gIrqHist[0]);
	static char all[6 * 362];
	size_t n = 0;
	for (int i = 0; i < 6 && gIrqHist[i][0] && n < sizeof(all) - 1; i++)
		n += (size_t)snprintf(all + n, sizeof(all) - n, "%s%s", i ? " | " : "", gIrqHist[i]);
	me->setProperty("xpssmc-irq", all);
	portQuiet(me, why);                            // irq2
}

IOReturn XPSSMC::setProperties(OSObject *props) {
	OSDictionary *d = OSDynamicCast(OSDictionary, props);
	OSString *cs = d ? OSDynamicCast(OSString, d->getObject("xpssmc-command")) : nullptr;
	if (!cs || cs->getLength() > 60)
		return kIOReturnUnsupported;
	const char *c = cs->getCStringNoCopy();
	char res[240];
	IOReturn r = kIOReturnSuccess;
	int a = 0, b = 0;
	if (!strcmp(c, "refresh")) {
		tbCheck("refresh", true);
		kbdRefresh();
		batRefresh();
		bklReport(this, "refresh");                // bkl1
		pwrPlan("refresh", ticks + 1);
		idlPlan("refresh", ticks + 1);
		snprintf(res, sizeof(res), "refreshed");
	} else if (!strcmp(c, "gfx-load")) {           // gfreq1: never in the place of a series that is planned or running
		if (asleep || gIdlTick)
			r = kIOReturnBusy;
		else
			idlPlan("under load", ticks + 1);
		snprintf(res, sizeof(res), "graphics speed: %s", r ? "busy, not started" : "read for 10 seconds");
	} else if (!strcmp(c, "kbd-refresh")) {
		kbdRefresh();
		snprintf(res, sizeof(res), "keyboard backlight read");
	} else if (cmdArg(c, "kbd-level", &a, nullptr)) {
		r = kbdSet(a, 0xFFFFFFFFu, 0xFFFFFFFFu, res, sizeof(res));
	} else if (cmdArg(c, "kbd-timeout-battery", &a, nullptr)) {
		r = kbdSet(-1, (uint32_t)a, 0xFFFFFFFFu, res, sizeof(res));
	} else if (cmdArg(c, "kbd-timeout-ac", &a, nullptr)) {
		r = kbdSet(-1, 0xFFFFFFFFu, (uint32_t)a, res, sizeof(res));
	} else if (cmdArg(c, "charge-mode", &a, nullptr)) {
		r = batSetMode(a, res, sizeof(res));
	} else if (cmdArg(c, "charge-limits", &a, &b)) {
		r = batSetLimits(a, b, res, sizeof(res));
	} else if (!strcmp(c, "bios-read")) {
		biosRead();
		snprintf(res, sizeof(res), "BIOS settings read");
	} else if (cmdArg(c, "bios-set", &a, &b)) {
		r = biosSet(a, b, res, sizeof(res));
	} else if (!strcmp(c, "fan-auto") || !strcmp(c, "fan-low") || !strcmp(c, "fan-high")) {
		fanWant = !strcmp(c, "fan-high") ? 2 : !strcmp(c, "fan-low") ? 1 : 0;
		snprintf(res, sizeof(res), "fans: %s requested (applied within a second)", c + 4);
	} else if (!strncmp(c, "uv-", 3)) {            // 1.4.22 uv1: root only
		r = uvCommand(this, c, !asleep && sysGraphics(), res, sizeof(res));
	} else if (!strcmp(c, "sd-pm-off")) {
		r = sdPmOff(res, sizeof(res));
	} else if (!strcmp(c, "sd-reset")) {
		r = sdReset(res, sizeof(res));
	} else if (cmdArg(c, "key-log", &a, nullptr)) {
		r = keyLog(a, res, sizeof(res));
	} else if (!strncmp(c, "tb-", 3) && !tbTest) {
		snprintf(res, sizeof(res), "refused: Thunderbolt test commands need the boot-arg -xpssmc-tbtest");
		r = kIOReturnNotPermitted;
	} else if ((!strcmp(c, "tb-force-power-off") || !strcmp(c, "tb-reset") || !strcmp(c, "tb-rescan")) && tbAppleRunning() &&
	           !PE_parse_boot_argn("-xpssmc-tbforce", res, sizeof(res))) {
		// 1.4.5: with Apple's Thunderbolt driver as the connection manager, pulling the Ridge (force power off, a port
		// reset, a rescan of RP15) takes its whole stack down under it - and Apple's speed-test service panicked as it
		// went (22:02 log). -xpssmc-tbforce allows them anyway.
		snprintf(res, sizeof(res), "refused: Apple's Thunderbolt driver runs the controller - %s would pull the Ridge from "
		         "under it (boot-arg -xpssmc-tbforce allows it)", c);
		r = kIOReturnNotPermitted;
	} else if (!strcmp(c, "tb-force-power-on") || !strcmp(c, "tb-force-power-off")) {
		bool on = !strcmp(c, "tb-force-power-on");
		r = tbForcePower(on);
		snprintf(res, sizeof(res), "WMTF force power %s (TBFP %d): 0x%x%s", on ? "on" : "off", on ? 1 : 0, r,
		         r == kIOReturnNotFound ? " - \\_SB.WMTF not found" : "");
		IOSleep(200);
		tbCheck(on ? "force power on" : "force power off", true);
	} else if (!strcmp(c, "tb-reset")) {
		r = tbPortReset("by hand", res, sizeof(res));
	} else if (!strcmp(c, "tb-rescan")) {
		r = rp15 ? rp15->kernelRequestProbe(kIOPCIProbeOptionNeedsScan | kIOPCIProbeOptionDone) : kIOReturnNotFound;
		snprintf(res, sizeof(res), "RP15 rescan requested: 0x%x", r);
		IOSleep(500);
		tbCheck("rescan", true);
	} else {
		snprintf(res, sizeof(res), "unknown command");
		r = kIOReturnBadArgument;
	}
	setProperty("command-result", res);
	IOLog(LOGP "command %s: %s\n", c, res);
	return r;
}

IOPCIDevice *XPSSMC::findReader() {
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	if (!m)
		return nullptr;
	IOPCIDevice *found = nullptr;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	if (!it)
		return nullptr;
	while (OSObject *o = it->getNextObject()) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
		if (d && d->configRead16(kIOPCIConfigVendorID) == 0x10ec && d->configRead16(kIOPCIConfigDeviceID) == 0x525a) {
			found = d;
			found->retain();
			break;
		}
	}
	it->release();
	return found;
}

// 1.3.2 (logs 14:35 / 14:44: "RP02 not found", so no watch, no storm guard, no reset): in the service plane the
// reader's parent is the IOPCI2PCIBridge driver, and only ITS provider is RP02's IOPCIDevice. Walk the providers;
// without the reader, RP02 is the PCH root port 8086:a111 (0:1c.1).
IOPCIDevice *XPSSMC::rootPortOf(IOPCIDevice *d) {
	IOService *p = d ? d->getProvider() : nullptr;
	for (int i = 0; p && i < 4; i++, p = p->getProvider()) {
		IOPCIDevice *b = OSDynamicCast(IOPCIDevice, p);
		if (b)
			return b;
	}
	return nullptr;
}
void XPSSMC::findRootPort() {
	if (rp)
		return;
	IOPCIDevice *b = findPCI(0x8086, 0xa111);   // retained
	if (b) {
		rp = b;
		rpCap = expCap(b);
		IOLog(LOGP "SD: RP02 found directly (8086:a111), PCIe capability at 0x%x\n", rpCap);
	}
}

void XPSSMC::checkReader(const char *when) {
	char buf[240];
	IOPCIDevice *d = findReader();
	if (!d) {
		snprintf(buf, sizeof(buf), "%s: no 10ec:525a on the PCI bus", when);
		setProperty("sd-check", buf);
		setProperty("sd-link-up", false);
		IOLog(LOGP "SD reader %s\n", buf);
		return;
	}
	uint16_t ven = d->configRead16(kIOPCIConfigVendorID);
	UInt8 cap = expCap(d);
	uint16_t lnksta = 0xFFFF, lnkctl = 0xFFFF;
	if (cap) {
		lnkctl = d->configRead16(cap + 0x10);
		lnksta = d->configRead16(cap + 0x12);
	}
	const char *driver = "none";
	const char *mapperName = "not set (driver did not publish one)";
	OSIterator *kids = d->getChildIterator(gIOServicePlane);
	if (kids) {
		while (OSObject *o = kids->getNextObject()) {
			IOService *s = OSDynamicCast(IOService, o);
			if (s && strncmp(s->getMetaClass()->getClassName(), "Realtek", 7) == 0) {
				driver = s->getMetaClass()->getClassName();
				OSString *mp = OSDynamicCast(OSString, s->getProperty("RTSX DMA Mapper"));
				if (mp)
					mapperName = mp->getCStringNoCopy();
				break;
			}
		}
		kids->release();
	}
	IOMapper *mp = IOMapper::copyMapperForDevice(d);
	bool alive = ven == 0x10ec;
	// 1.3.0: an endpoint has no DLLLA bit; the link state is RP02's (the reader's parent)
	IOPCIDevice *par = rootPortOf(d);              // 1.3.2: the bridge driver sits between them
	UInt8 pcap = par ? expCap(par) : 0;
	uint16_t plnk = pcap ? par->configRead16(pcap + 0x12) : 0xFFFF;
	bool up = alive && plnk != 0xFFFF && (plnk & 0x2000);
	if (plnk != 0xFFFF)
		lnksta = plnk;
	snprintf(buf, sizeof(buf), "%s: config %s, link %s %s GT/s x%u (LnkCtl %04x ASPM %u), driver %s, its DMA mapper %s, "
	         "device mapper %s", when, alive ? "ok" : "dead (reads ffff)", up ? "up" : "DOWN",
	         (lnksta & 0xF) == 1 ? "2.5" : (lnksta & 0xF) == 2 ? "5" : "?", (lnksta >> 4) & 0x3F, lnkctl, lnkctl & 3,
	         driver, mapperName, mp ? mp->getMetaClass()->getClassName() : "none");
	if (mp)
		mp->release();
	setProperty("sd-check", buf);
	setProperty("sd-link-up", up);
	IOLog(LOGP "SD reader %s\n", buf);
	{
		char a[160], b[160];
		pmText(d, "reader", a, sizeof(a));
		if (par)
			pmText(par, "RP02", b, sizeof(b));
		else
			snprintf(b, sizeof(b), "RP02 not found");
		IOLog(LOGP "SD power management (%s): %s; %s\n", when, a, b);
		setProperty("sd-pm", a);
		char e[260];
		if (aerText(d, "reader", e, sizeof(e)))
			IOLog(LOGP "SD %s: %s\n", when, e);
	}
	if (!rp && par) {                              // remember the root port for the watch
		par->retain();
		rp = par;
		rpCap = expCap(par);
	}
	readerSeen = true;
	d->release();
}

// 1.4.8: RealtekCardReader 0.9.43 writes the card's state on the reader's nub. "failed" for 2 s in a row (the
// driver has tried every clock) -> one reader reset on a thread (link disable + rescan, as the pane's Reset Reader).
// Not while asleep or in the first 3 s after a wake / start; at most 2 per boot / wake; -xpssmc-nosdauto turns it off.
void XPSSMC::sdAuto() {
	if (sdAutoOff || !sdAutoCall || asleep || nsUp() - wakeNs < 3000000000ULL)
		return;
	IOPCIDevice *d = findReader();
	if (!d)
		return;
	char st[96] = "";
	if (OSString *o = OSDynamicCast(OSString, d->getProperty("xps-card")))
		snprintf(st, sizeof(st), "%s", o->getCStringNoCopy());
	bool inactive = d->isInactive();
	d->release();
	if (inactive || strncmp(st, "failed", 6)) {
		sdFailSeen = 0;
		return;
	}
	if (++sdFailSeen < 2)
		return;
	sdFailSeen = 0;
	char buf[200];
	if (sdAutoCount >= 2) {
		if (sdAutoCount == 2) {
			sdAutoCount++;
			snprintf(buf, sizeof(buf), "card still not starting after 2 reader resets (\"%s\") - left alone; take the card out "
			         "and in, or Reset Reader", st);
			IOLog(LOGP "SD auto reset: %s\n", buf);
			setProperty("sd-auto", buf);
		}
		return;
	}
	sdAutoCount++;
	snprintf(buf, sizeof(buf), "reader reset %u of 2: the driver said \"%s\"", sdAutoCount, st);
	IOLog(LOGP "SD auto reset: %s\n", buf);
	setProperty("sd-auto", buf);
	sdAutoBusy = true;                             // the thread clears it
	thread_call_enter(sdAutoCall);
}

void XPSSMC::sdAutoThread(thread_call_param_t s, thread_call_param_t) {
	XPSSMC *self = static_cast<XPSSMC *>(s);
	if (!self->asleep) {
		char res[240], buf[300];
		self->sdReset(res, sizeof(res));
		snprintf(buf, sizeof(buf), "reset %u of 2: %s", self->sdAutoCount, res);
		self->setProperty("sd-auto", buf);
	}
	self->sdAutoBusy = false;
}

// once a second: is the reader still on the bus, what does its root port say
void XPSSMC::watch() {
	if (!rp || !rpCap || sdAutoBusy)
		return;
	// 1.4.8: Max Payload Size from the first second (the card's first reads start a few seconds after the driver;
	// 1.3.3-1.4.7 waited for readerSeen and the 30 s quiet time, so a card in the slot at boot read with 256 bytes)
	if (!asleep) {
		IOPCIDevice *md = findReader();
		if (md) {
			if (!md->isInactive())
				mpsCheck(md, "watch");
			md->release();
		}
		sdAuto();
	}
	if (!readerSeen)
		return;
	// 1.3.2: nothing during sleep and the first 30 s after a wake - the reader's link is allowed to take its time
	// coming back (sleep, wake and hibernation must stay as they are); the storm guard only acts on a reader that
	// went while the laptop was awake
	if (asleep || nsUp() - wakeNs < 30000000000ULL) {
		flaps = 0;
		goneSec = 0;
		return;
	}
	uint16_t lnk = rp->configRead16(rpCap + 0x12), sctl = rp->configRead16(rpCap + 0x18), ssta = rp->configRead16(rpCap + 0x1A);
	IOPCIDevice *d = findReader();
	// 1.3.0: IOPCIFamily answers config reads of a dead nub from its shadow copy, so the vendor id alone says
	// nothing; the link has to be up at RP02 (DLLLA) and the nub still active
	bool present = d != nullptr && !d->isInactive() && (lnk & 0x2000);
	if (d)
		d->release();
	if (ssta != lastSlot)
		flaps++;
	lastSlot = ssta;
	char buf[240];
	{   // 1.3.1: PCIe errors on the reader's link, as they happen (both ends; RW1C cleared after each line)
		char e1[260], e2[260];
		bool a1 = aerText(rp, "RP02", e1, sizeof(e1));
		IOPCIDevice *rd = present ? findReader() : nullptr;
		bool a2 = rd && aerText(rd, "reader", e2, sizeof(e2));
		if (rd)
			rd->release();
		if ((a1 || a2) && aerCount < 200) {
			aerCount++;
			IOLog(LOGP "SD %s%s%s\n", a1 ? e1 : "", a1 && a2 ? "; " : "", a2 ? e2 : "");
			if (aerCount == 200)
				IOLog(LOGP "SD AER: 200 lines, quiet from now on\n");
		}
	}
	if (!present && !readerGone) {
		readerGone = true;
		goneSec = 0;
		flaps = 0;
		snprintf(buf, sizeof(buf), "reader GONE from the PCI bus (RP02 link status %04x, slot status %04x, slot control %04x) - "
		         "it dropped off when a card went in, IOPCIFamily removed it", lnk, ssta, sctl);
		setProperty("sd-check", buf);
		setProperty("sd-link-up", false);
		IOLog(LOGP "SD %s\n", buf);
	} else if (present && readerGone) {
		readerGone = false;
		IOLog(LOGP "SD reader is back on the PCI bus (RP02 link status %04x)\n", lnk);
		checkReader("back on the bus");
		if (pmOffPending) {
			char r2[240];
			pmOffPending = false;
			sdPmOff(r2, sizeof(r2));
			IOLog(LOGP "SD (asked while it was gone) %s\n", r2);
		}
	} else if (!present) {
		goneSec++;
		if (guardOn && !guarded && goneSec >= 10 && flaps >= 5) {
			// Slot Control: HPIE (5), PDCE (3), DLLSCE (12), CCIE (4), ABPE (0), PFDE (1), MSCE (2) off
			uint16_t now = sctl & ~(uint16_t)((1 << 5) | (1 << 3) | (1 << 12) | (1 << 4) | 0x7);
			guardSctl = sctl;
			rp->configWrite16(rpCap + 0x18, now);
			guarded = true;
			snprintf(buf, sizeof(buf), "storm guard: RP02 kept flapping %u times in %u s after the reader went; its hot-plug "
			         "interrupts are now off (slot control %04x -> %04x). Try Reset Reader in the SD Card tab, or restart.",
			         flaps, goneSec, sctl, now);
			setProperty("sd-check", buf);
			IOLog(LOGP "SD %s\n", buf);
		}
	}
	setProperty("rp02-status", ((uint64_t)lnk << 32) | ((uint64_t)sctl << 16) | ssta, 64);
}

// 1.3.6: a USB-C device left plugged in over a sleep did not come back (17:39 / 17:48 logs; 10 s after wake now). macOS puts the Type-C
// xHCI (8086:15b5) in D3 for sleep, the Alpine Ridge's firmware (ICM) then drops it, and after wake its bridge has
// no link ("pci restore no link"), the driver stays in "controller not ready" and macOS never looks behind the
// Ridge's internal bridge again - while unplugging and plugging back in always works. So 7 s after a wake, if the
// port's link is up but that xHCI reads 0xFFFF, XPSSMC does what an unplug / replug does: Link Disable on RP15
// (IOPCIFamily sees the Ridge go and removes it), link on again, then Dell's own "OS up" message (TINI, through
// SSDT-TFGF's \_SB.AMW0.XTIN) - and IOPCIFamily enumerates the Ridge and the xHCI fresh. Nothing happens when
// nothing is plugged in, when the xHCI answers, or with the boot-arg -xpssmc-notbwake.
// 1.3.6: XPSSMC as the hot-plug helper the Alpine Ridge never had in macOS. IOPCIFamily watches RP15's own link
// only without PCI-Thunderbolt (stage 2 makes RP15 a tunnel root parent: no link interrupts on it), and the Ridge's
// downstream bridges only with it - so in every stage one of the two levels changed unseen (18:22 log: the Ridge
// reset by force power and the xHCI coming back on 7:2:0 went unnoticed; stage 1: the xHCI "died in place" on
// unplug). Every second, awake: the link (DLL active) of RP15 and of each 8086:1576 downstream bridge. 3 s after a
// change - IOPCIFamily's own handling takes about 2 s - if the link is down but a device is still listed under the
// bridge, or up with no device (or one reading 0xFFFF), XPSSMC asks IOPCIFamily to scan that bridge (the same
// kernelRequestProbe its own hot-plug handler issues), up to 3 times, 3 s apart. Nothing else is touched.
IOPCIDevice *XPSSMC::pciChildOf(IOPCIDevice *bridge) {
	IOPCIDevice *found = nullptr;
	OSIterator *it = bridge ? bridge->getChildIterator(gIOServicePlane) : nullptr;  // -> IOPCI2PCIBridge (driver)
	if (!it)
		return nullptr;
	while (IORegistryEntry *drv = OSDynamicCast(IORegistryEntry, it->getNextObject())) {
		OSIterator *ci = drv->getChildIterator(gIOServicePlane);
		if (!ci)
			continue;
		while (IORegistryEntry *c = OSDynamicCast(IORegistryEntry, ci->getNextObject()))
			if ((found = OSDynamicCast(IOPCIDevice, c))) {
				found->retain();
				break;
			}
		ci->release();
		if (found)
			break;
	}
	it->release();
	return found;
}

void XPSSMC::tbAgentTick() {
	if (!tbAgent || asleep || !rp15 || !rp15Cap)
		return;
	IOPCIDevice *list[8];
	int n = 0;
	rp15->retain();
	list[n++] = rp15;
	uint16_t rl = rp15->configRead16(rp15Cap + 0x12);
	if (rl != 0xFFFF && (rl & 0x2000)) {                       // the Ridge's downstream bridges only exist with RP15 up
		OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
		OSIterator *it = m ? IOService::getMatchingServices(m) : nullptr;
		OSSafeReleaseNULL(m);
		while (it && n < 8) {
			IOPCIDevice *d = OSDynamicCast(IOPCIDevice, it->getNextObject());
			if (!d)
				break;
			OSData *v = OSDynamicCast(OSData, d->getProperty("vendor-id")), *i = OSDynamicCast(OSData, d->getProperty("device-id"));
			if (!v || !i || v->getLength() < 2 || i->getLength() < 2 || *(const uint16_t *)v->getBytesNoCopy() != 0x8086 ||
			    *(const uint16_t *)i->getBytesNoCopy() != 0x1576)
				continue;
			UInt8 c = expCap(d);
			if (!c || ((d->configRead16(c + 0x02) >> 4) & 0xF) != 0x6)  // downstream ports only
				continue;
			d->retain();
			list[n++] = d;
		}
		OSSafeReleaseNULL(it);
	}
	if ((tbHp || tbNat) && tbNatOn) {                              // 1.4.3: RP15's windows as IOPCIFamily assigned them
		char wr[300];
		if (tbRootWindows(rp15, wakes ? "watch, after a wake" : "watch", wr, sizeof(wr))) {
			setProperty("tb-windows", wr);
			if (!tbBusTick) {
				tbBusTick = ticks;
				tbBusWhy = "RP15 windows set";
			}
		}
	}
	for (auto &p : tbPorts)
		p.seen = false;
	for (int k = 0; k < n; k++) {
		IOPCIDevice *b = list[k];
		UInt8 c = b == rp15 ? rp15Cap : expCap(b);
		uint16_t ls = c ? b->configRead16(c + 0x12) : 0xFFFF;
		if (ls == 0xFFFF)                                          // a bridge left over from a Ridge that went away
			continue;
		// 1.4.0: a Ridge downstream bridge also counts as up when something answers on its secondary bus (the NHI
		// after force power on: nothing rescans behind DSB0 otherwise)
		uint32_t behind = b == rp15 ? 0xFFFFFFFF : peekBehind(b);
		bool up = (ls & 0x2000) || (behind != 0xFFFFFFFF && behind != 0);
		uint64_t id = b->getRegistryEntryID();
		TbPort *p = nullptr;
		for (auto &q : tbPorts)
			if (q.id == id) { p = &q; break; }
		if (!p)
			for (auto &q : tbPorts)
				// 1.4.0: a Ridge bridge seen for the first time gets its check (after force power on the NHI can already
				// answer behind DSB0 when the bridge appears); RP15's state at start is left alone
				if (!q.id) { p = &q; q.id = id; q.up = up; q.since = ticks; q.done = b == rp15; q.tries = 0; break; }
		if (!p)
			continue;
		p->seen = true;
		if (p->up != up) {
			p->up = up;
			p->since = ticks;
			p->tries = 0;
			p->done = false;
		}
		// 1.4.2: a listed device that stops answering while the bridge's link stays as it was (19:34 log: the Type-C
		// xHCI read ffff right after Dell's hot-plug SMI, and the helper did not look again) gets a check too
		IOPCIDevice *ch = pciChildOf(b);
		bool has = ch != nullptr;
		bool dead = has && ch->configRead16(kIOPCIConfigVendorID) == 0xFFFF;
		if (dead != p->dead) {
			p->dead = dead;
			if (dead) {
				IOLog(LOGP "Thunderbolt helper: %u:%u.%u: the device listed behind it (%u:%u.%u) stopped answering (ffff)\n",
				      b->getBusNumber(), b->getDeviceNumber(), b->getFunctionNumber(), ch->getBusNumber(), ch->getDeviceNumber(),
				      ch->getFunctionNumber());
				p->done = false;
				p->since = ticks;
				p->tries = 0;
				if (!tbBusTick) {
					tbBusTick = ticks;
					tbBusWhy = "a listed device stopped answering";
				}
			}
		}
		OSSafeReleaseNULL(ch);
		if (p->done || ticks - p->since < 3)
			continue;
		bool need = up ? (!has || dead) : has;
		if (need && p->tries < 3) {
			p->tries++;
			p->since = ticks;
			// 1.4.0: no makeUsable () here (1.3.6 y, never run): IOPCIDevice's highest power state is 3 "paused", so it
			// would have paused the bridge. RP15 is kept at state 2 (on) by tbKeepOn () instead (stages 2+).
			IOReturn r = b->kernelRequestProbe(kIOPCIProbeOptionNeedsScan | kIOPCIProbeOptionDone);
			char what[40] = "";
			if (behind != 0xFFFFFFFF && behind)
				snprintf(what, sizeof(what), " (%04x:%04x answers behind it)", behind & 0xFFFF, behind >> 16);
			IOLog(LOGP "Thunderbolt helper: %u:%u.%u link %s%s, %s - scan requested (%u/3): 0x%x\n", b->getBusNumber(),
			      b->getDeviceNumber(), b->getFunctionNumber(), up ? "up" : "down", what,
			      up ? (dead ? "device not answering" : "no device listed") : "device still listed", p->tries, r);
		} else
			p->done = true;
	}
	for (auto &p : tbPorts)                                        // forget bridges that are gone
		if (p.id && !p.seen)
			p = TbPort{};
	for (int k = 0; k < n; k++)
		list[k]->release();
	if ((tbHp || tbNat) && tbNatOn) {                              // 1.4.0: a Ridge that came back is kept powered too
		IOPCIDevice *u = pciChildOf(rp15);
		if (u && u->getRegistryEntryID() != tbKeptId)
			tbKeepOn("Ridge listed again");
		OSSafeReleaseNULL(u);
	}
	if (tbNat)
		tbNhiWatch();
}

// ---- 1.4.0 -----------------------------------------------------------------------------------------------------------
void XPSSMC::tbFindRp15() {
	if (!rp15) {
		rp15 = findPCI(0x8086, 0xa11e);
		if (rp15)
			rp15Cap = expCap(rp15);
	}
}

IOService *XPSSMC::bridgeDriverOf(IOPCIDevice *b) {             // retained
	IOService *drv = nullptr;
	OSIterator *it = b ? b->getChildIterator(gIOServicePlane) : nullptr;
	if (!it)
		return nullptr;
	while (OSObject *o = it->getNextObject())
		if ((drv = OSDynamicCast(IOPCIBridge, o))) {
			drv->retain();
			break;
		}
	it->release();
	return drv;
}

// 1.4.6: a config read of bus / device / function through a bridge's address space (the hardware, never a shadow)
uint32_t XPSSMC::rawCfg(IOPCIDevice *via, uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off) {
	if (!bus || bus == 0xFF)
		return 0xFFFFFFFF;
	IOPCIAddressSpace sp = via->space;
	sp.s.busNum = bus;
	sp.s.deviceNum = dev & 0x1F;
	sp.s.functionNum = fn & 7;
	sp.s.registerNum = 0;
	return via->configRead32(sp, off);
}

// vendor / device of device 0 function 0 on the bridge's secondary bus (0xFFFFFFFF: nothing answers)
uint32_t XPSSMC::peekBehind(IOPCIDevice *bridge) {
	uint8_t sec = bridge->configRead8(0x19), sub = bridge->configRead8(0x1A);
	if (!sec || sec == 0xFF || sub < sec)
		return 0xFFFFFFFF;
	IOPCIAddressSpace sp = bridge->space;
	sp.s.busNum = sec;
	sp.s.deviceNum = 0;
	sp.s.functionNum = 0;
	sp.s.registerNum = 0;
	return bridge->configRead32(sp, kIOPCIConfigVendorID);
}

// Stages 2+: RP15 and the Ridge's upstream bridge (and their bridge drivers) want power state 2 (on) while awake, so
// IOPCIFamily does not power RP15 off - and read only its shadow copy - when the Ridge goes. changePowerStateTo () is
// a driver desire: system sleep still takes them down, and they come back with it.
void XPSSMC::tbKeepOn(const char *why) {
	tbFindRp15();
	if (!rp15)
		return;
	IOService *drv = bridgeDriverOf(rp15);
	IOPCIDevice *up = pciChildOf(rp15);
	IOService *udrv = up ? bridgeDriverOf(up) : nullptr;
	UInt32 p0 = rp15->getPowerState();
	rp15->changePowerStateTo(kIOPCIDeviceOnState);
	if (drv)
		drv->changePowerStateTo(kIOPCIDeviceOnState);
	if (up)
		up->changePowerStateTo(kIOPCIDeviceOnState);
	if (udrv)
		udrv->changePowerStateTo(kIOPCIDeviceOnState);
	tbKeptId = up ? up->getRegistryEntryID() : 0;
	IOLog(LOGP "Thunderbolt: RP15%s%s kept powered while awake (%s; RP15 power state was %u)\n", drv ? " + bridge driver" : "",
	      up ? ", Ridge upstream bridge" : "", why, (unsigned)p0);
	tbUpWatch(up);                                 // 1.4.4
	OSSafeReleaseNULL(drv);
	OSSafeReleaseNULL(udrv);
	OSSafeReleaseNULL(up);
}

IOReturn XPSSMC::tbForcePower(bool on) {
	// 1.3.5: through Dell's Thunderbolt force-power WMI device \_SB.WMTF (GUID 86CCFD48-205E-4A77-9C48-2021CBEDE341,
	// the one Linux's intel-wmi-thunderbolt uses): WMTF (instance 0, method 1, buffer {on}) -> TBFP (on)
	IOACPIPlatformDevice *wm = acpiDev("\\_SB.WMTF");
	uint8_t fp = on ? 1 : 0;
	OSNumber *a0 = OSNumber::withNumber(0ULL, 32), *a1 = OSNumber::withNumber(1ULL, 32);
	OSData *a2 = OSData::withBytes(&fp, 1);
	OSObject *params[3] = {a0, a1, a2};
	IOReturn r = (wm && a0 && a1 && a2) ? wm->evaluateObject("WMTF", nullptr, params, 3) : kIOReturnNotFound;
	OSSafeReleaseNULL(a0);
	OSSafeReleaseNULL(a1);
	OSSafeReleaseNULL(a2);
	OSSafeReleaseNULL(wm);
	return r;
}

// Stage 4, 2 s after start and after each wake: force power on when it reads off (Apple's driver needs the NHI, and
// Dell's ICM firmware only shows it with force power on). Asserting it resets the Ridge once; the helper rescans.
void XPSSMC::tbNatStep(const char *why) {
	tbKeepOn(why);
	{   // 1.4.3: memory cycles must pass RP15 before the Ridge appears
		char wr[300];
		if (tbRootWindows(rp15, why, wr, sizeof(wr)))
			setProperty("tb-windows", wr);
	}
	tbCheck(why, true);
	if (tbForce == 1) {
		IOLog(LOGP "Thunderbolt stage 4 (%s): force power already on\n", why);
		return;
	}
	IOReturn r = tbForcePower(true);
	IOLog(LOGP "Thunderbolt stage 4 (%s): force power on for Apple's Thunderbolt driver: 0x%x\n", why, r);
	IOSleep(200);
	tbCheck(why, true);
}

// Stage 4: watch the NHI's power, so the ICM is held off again each time it is powered on (wake, runtime power)
void XPSSMC::tbNhiWatch() {
	IOPCIDevice *nhi = findPCIProp(0x8086, 0x1575);
	if (nhi && nhi->getRegistryEntryID() == tbNhiId && !nhi->isInactive()) {
		nhi->release();
		return;
	}
	if (tbNhi) {
		if (!tbNhi->isInactive())
			tbNhi->deRegisterInterestedDriver(this);
		OSSafeReleaseNULL(tbNhi);
		tbNhiId = 0;
	}
	if (!nhi || nhi->isInactive()) {
		OSSafeReleaseNULL(nhi);
		return;
	}
	tbNhi = nhi;                                               // keeps the retain from findPCIProp
	tbNhiId = nhi->getRegistryEntryID();
	tbNhi->registerInterestedDriver(this);
	char dn[80];
	OSObject *icm = nhi->getProperty("xpssmc-icm");
	IOLog(LOGP "Thunderbolt stage 4: NHI listed (%s), its power watched; %s\n", driverOf(nhi, dn, sizeof(dn)),
	      OSDynamicCast(OSString, icm) ? ((OSString *)icm)->getCStringNoCopy() : "ICM step not run on it (XPSTBProbe did not see it)");
}

// 1.4.2: the ICM step can take seconds (1 s hold-off, or the CIO reset's mailbox and 3 s for bit 0), so it no longer runs
// in the power-management callout: a thread call does it, then acknowledges the NHI's power change itself (the NHI's
// change still waits for it, as before; the PM thread does not)
IOReturn XPSSMC::powerStateDidChangeTo(IOPMPowerFlags caps, unsigned long state, IOService *dev) {
	if (dev && dev == tbNhi && tbNat && tbNatOn && state == kIOPCIDeviceOnState && !tbNhi->isInactive()) {
		char flag[8], dn[80];
		driverOf(tbNhi, dn, sizeof(dn));
		if (!PE_parse_boot_argn("-xpssmc-icmon", flag, sizeof(flag)) && strncmp(dn, "XPSTBProbe", 10)) {
			if (!tbIcmCall || tbIcmNhi) {
				IOLog(LOGP "Thunderbolt stage 4: NHI powered on, ICM step %s\n", tbIcmCall ? "already running" : "not available");
				return IOPMAckImplied;
			}
			tbNhi->retain();
			tbIcmNhi = tbNhi;
			thread_call_enter1(tbIcmCall, tbNhi);
			return 12 * 1000 * 1000;                           // microseconds; tbIcmThread acknowledges
		}
	}
	return IOPMAckImplied;
}

// 1.4.4 (21:30 log): S3 takes the Ridge's force power, and with nothing plugged in the Ridge then stays off. At wake
// IOPCIFamily powers the upstream bridge (6:0.0) on, reads ffffffff for 2 s, logs "PXSX: thunderbolt power on failed",
// sets IOPCIDeviceDeadOnRestore and never restores it - the Ridge came back with buses 0/0-0 and cmd 0, and with it
// the NHI and the Type-C xHCI. XPSSMC 1.4.3 set force power only 2 s after wake, 4 s too late. Now (stages 2+) the
// upstream bridge's power-on waits for XPSSMC: SOHP 0 again, force power on, RP15's link and the Ridge's vendor ID
// (peeked through RP15, not the bridge's shadow), then IOPCIFamily restores it as it saved it. Up to 2.5 s.
// -xpssmc-notbwake: not done.
bool XPSSMC::tbAppleRunning() {
	OSDictionary *m = IOService::serviceMatching("IOThunderboltController");
	if (!m)
		return false;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	bool any = it && it->getNextObject();
	OSSafeReleaseNULL(it);
	return any;
}

void XPSSMC::tbUpWatch(IOPCIDevice *up) {
	if (!tbWakeFix || !up || up->isInactive() || tbUpAck)
		return;
	if (tbUp && tbUp->getRegistryEntryID() == up->getRegistryEntryID() && !tbUp->isInactive())
		return;
	if (tbUp) {
		if (!tbUp->isInactive())
			tbUp->deRegisterInterestedDriver(this);
		OSSafeReleaseNULL(tbUp);
	}
	up->retain();
	tbUp = up;
	tbUpDeadSaid = false;
	tbUp->registerInterestedDriver(this);
	IOLog(LOGP "Thunderbolt: the Ridge's upstream bridge watched - at wake force power goes on before macOS restores it\n");
}

IOReturn XPSSMC::powerStateWillChangeTo(IOPMPowerFlags caps, unsigned long state, IOService *dev) {
	if (dev && dev == tbUp && state == kIOPCIDeviceOnState && tbUp->getPowerState() < kIOPCIDeviceOnState && !tbUp->isInactive()) {
		if (!tbUpCall || tbUpAck) {
			IOLog(LOGP "Thunderbolt at wake: Ridge step %s\n", tbUpCall ? "already running" : "not available");
			return IOPMAckImplied;
		}
		tbUp->retain();
		tbUpAck = tbUp;
		thread_call_enter1(tbUpCall, tbUp);
		return 4 * 1000 * 1000;                            // microseconds; tbUpThread acknowledges
	}
	return IOPMAckImplied;
}

void XPSSMC::tbUpThread(thread_call_param_t s, thread_call_param_t d) {
	XPSSMC *self = static_cast<XPSSMC *>(s);
	IOPCIDevice *up = static_cast<IOPCIDevice *>(d);
	if (!up->isInactive())
		self->tbRidgeWake(up);
	up->acknowledgePowerChange(self);
	self->tbUpAck = nullptr;
	up->release();
}

void XPSSMC::tbRidgeWake(IOPCIDevice *up) {
	char res[300];
	tbFindRp15();
	uint16_t l0 = rp15 && rp15Cap ? rp15->configRead16(rp15Cap + 0x12) : 0xFFFF;
	uint32_t i0 = rp15 ? peekBehind(rp15) : 0xFFFFFFFF;
	if (!rp15 || !rp15Cap) {
		snprintf(res, sizeof(res), "RP15 not found - nothing done");
	} else if (l0 != 0xFFFF && (l0 & 0x2000) && i0 == 0x15768086) {
		// 1.4.6 (22:25 log, Apple's driver as connection manager): the Ridge kept its bridges through S3, but force
		// power read off and the NHI (which Dell's firmware shows only with force power on) did not answer - IOPCIFamily
		// restores the NHI with the Ridge's other tunnel devices as soon as its downstream bridges power on, waited
		// 2 s, logged "NHI0: thunderbolt power on failed" and never restored it (BAR0 0, cmd 0 once force power came
		// 4 s later; Thunderbolt port "Link Status 0xe00002eb"). Stage 4: force power on here, and wait for the NHI
		// behind DSB0 (read through the Ridge's own bus numbers, still set) before macOS restores any of it.
		if (tbNat && tbNatOn) {
			UInt32 fp = 2;
			if (amw0 && (amw0->evaluateInteger("XTFP", &fp) != kIOReturnSuccess || fp == 0xFFFFFFFF))
				fp = 2;
			IOReturn r = fp == 1 ? kIOReturnSuccess : tbForcePower(true);
			if (r == kIOReturnSuccess)
				tbForce = 1;
			uint8_t sec = rp15->configRead8(0x19);
			uint8_t s1 = (uint8_t)(rawCfg(rp15, sec, 0, 0, 0x18) >> 8);              // the Ridge upstream's secondary
			uint8_t s2 = s1 && s1 != 0xFF ? (uint8_t)(rawCfg(rp15, s1, 0, 0, 0x18) >> 8) : 0;   // DSB0's secondary
			uint32_t nv = s2 && s2 != 0xFF ? rawCfg(rp15, s2, 0, 0, 0) : 0xFFFFFFFF;
			unsigned ms = 0;
			if (s2 && s2 != 0xFF)
				for (; nv != 0x15758086 && ms < 2500; ms += 10) {
					IOSleep(10);
					nv = rawCfg(rp15, s2, 0, 0, 0);
				}
			char t[120];
			if (!s2 || s2 == 0xFF)
				snprintf(t, sizeof(t), "DSB0's bus number not set (%u / %u) - the NHI is left to macOS's own wait", s1, s2);
			else
				snprintf(t, sizeof(t), "NHI at %u:0.0 %s after %u ms", s2, nv == 0x15758086 ? "answered" : "did NOT answer", ms);
			snprintf(res, sizeof(res), "the Ridge answers (RP15 link %04x); stage 4: force power %s (0x%x), %s", l0,
			         fp == 1 ? "was on" : fp == 0 ? "was off, on now" : "?, set on", r, t);
		} else
			snprintf(res, sizeof(res), "the Ridge answers (RP15 link %04x) - nothing done", l0);
	} else {
		tbSmiStep("at wake, before force power");      // S4 resume: the firmware set SOHP 1 again
		UInt32 fp = 2;
		if (amw0 && (amw0->evaluateInteger("XTFP", &fp) != kIOReturnSuccess || fp == 0xFFFFFFFF))
			fp = 2;
		IOReturn r = tbForcePower(true);
		unsigned ms = 0, lms = 0;
		bool ok = false;
		for (ms = 10; ms <= 2500; ms += 10) {
			IOSleep(10);
			uint16_t l = rp15->configRead16(rp15Cap + 0x12);
			if (!lms && l != 0xFFFF && (l & 0x2000))
				lms = ms;
			if (lms && peekBehind(rp15) == 0x15768086) {
				ok = true;
				break;
			}
		}
		if (r == kIOReturnSuccess)
			tbForce = 1;
		char t[90];
		if (ok)
			snprintf(t, sizeof(t), "RP15 link up after %u ms, the Ridge answered after %u ms", lms, ms);
		else
			snprintf(t, sizeof(t), "the Ridge did not answer in 2.5 s (link %s) - macOS will mark it dead", lms ? "up" : "down");
		snprintf(res, sizeof(res), "the Ridge was off (RP15 link %04x, 6:0.0 %08x, force power %s) - force power on before "
		         "macOS restores it (0x%x): %s", l0, i0, fp == 0 ? "off" : fp == 1 ? "on" : "?", r, t);
	}
	IOLog(LOGP "Thunderbolt at wake: %s\n", res);
	setProperty("tb-wake-ridge", res);
}

void XPSSMC::tbIcmThread(thread_call_param_t s, thread_call_param_t n) {
	XPSSMC *self = static_cast<XPSSMC *>(s);
	IOPCIDevice *nhi = static_cast<IOPCIDevice *>(n);
	if (!nhi->isInactive())
		tbIcmOff(nhi, "NHI powered on");
	nhi->acknowledgePowerChange(self);
	self->tbIcmNhi = nullptr;
	nhi->release();
}

// 1.4.2: Dell's _E42 sends SMI 0xBC ("TBT SW SMI") when SOHP is 1, and the firmware then renumbers the Ridge's bridges
// behind macOS - the Type-C xHCI read ffff right after it (19:34 log) and the whole Ridge went (18:44 log), each time.
// Stages 2+ (macOS keeps RP15's bus window and numbers the Ridge itself): SOHP 0, so _E42 only notifies RP15. At start
// and after every wake (S4 resume: the firmware set GNVS again). Stage 1 keeps it (it needs the firmware's bus room).
// -xpssmc-tbsmi leaves it on. Needs SSDT-TBDBG 1.4.2 (XSOH).
void XPSSMC::tbSmiStep(const char *why) {
	if (!amw0 || !(tbHp || tbNat) || !tbNatOn)
		return;
	OSNumber *a = OSNumber::withNumber(tbSmiKeep ? 2ULL : 0ULL, 32);
	OSObject *params[1] = {a};
	OSObject *o = nullptr;
	IOReturn r = a ? amw0->evaluateObject("XSOH", &o, params, 1) : kIOReturnNoMemory;
	OSSafeReleaseNULL(a);
	OSNumber *on = OSDynamicCast(OSNumber, o);
	long long old = on ? (long long)on->unsigned64BitValue() : -1;
	OSSafeReleaseNULL(o);
	char res[200];
	if (r != kIOReturnSuccess || old < 0)
		snprintf(res, sizeof(res), "Dell's hot-plug SMI (%s): SOHP not settable (SSDT-TBDBG older than 1.4.2?): 0x%x", why, r);
	else if (tbSmiKeep)
		snprintf(res, sizeof(res), "Dell's hot-plug SMI (%s): kept, SOHP %lld (-xpssmc-tbsmi)", why, old);
	else
		snprintf(res, sizeof(res), "Dell's hot-plug SMI (%s): off, SOHP %lld -> 0 (_E42 only notifies RP15; macOS numbers the "
		         "Ridge's buses)", why, old);
	bool quiet = tbSmi == 0 && old == 0 && r == kIOReturnSuccess;  // after wake: still off, nothing to say
	tbSmi = r != kIOReturnSuccess || old < 0 ? -1 : tbSmiKeep ? (int)old : 0;
	if (!quiet)
		IOLog(LOGP "Thunderbolt: %s\n", res);
	else
		IOLog(LOGP "Thunderbolt: Dell's hot-plug SMI (%s): still off\n", why);
	setProperty("tb-smi", res);
}

// 1.4.2 (test stages): RP15 and every Ridge bridge as the hardware has them now, next to macOS's own numbers - after
// each _E42 / Dell SMI and when a listed device stops answering. Shows whether the firmware renumbered anything.
void XPSSMC::tbBusLine(const char *why, IOPCIDevice *b, const char *kind) {
	uint32_t bn = b->configRead32(0x18), mw = b->configRead32(0x20), cmd = b->configRead16(kIOPCIConfigCommand);
	UInt8 c = expCap(b);
	uint16_t ls = c ? b->configRead16(c + 0x12) : 0xFFFF;
	char mem[80];
	uint32_t mb = (mw & 0xFFF0) << 16, ml = ((mw >> 16) & 0xFFF0) << 16 | 0xFFFFF;
	if (bn == 0xFFFFFFFF)
		snprintf(mem, sizeof(mem), "?");
	else if (mb > ml)
		snprintf(mem, sizeof(mem), "off");
	else
		snprintf(mem, sizeof(mem), "%08x-%08x", mb, ml);
	if (bn != 0xFFFFFFFF) {                        // 1.4.3: the prefetchable window too
		uint32_t pw = b->configRead32(0x24);
		uint64_t pb = (uint64_t)(pw & 0xFFF0) << 16, pl = ((uint64_t)((pw >> 16) & 0xFFF0) << 16) | 0xFFFFF;
		if ((pw & 0xF) == 1) {
			pb |= (uint64_t)b->configRead32(0x28) << 32;
			pl |= (uint64_t)b->configRead32(0x2C) << 32;
		}
		size_t ml2 = strlen(mem);
		if (pb > pl)
			snprintf(mem + ml2, sizeof(mem) - ml2, ", pref off");
		else
			snprintf(mem + ml2, sizeof(mem) - ml2, ", pref %llx-%llx", pb, pl);
	}
	OSString *pd = OSDynamicCast(OSString, b->getProperty("pcidebug"));
	IOPCIDevice *ch = pciChildOf(b);
	char kid[90] = "none";
	if (ch) {                                      // 20:15 log: config answered, MMIO read ffffffff - BAR0 vs the window
		uint32_t cv = ch->configRead32(kIOPCIConfigVendorID), b0 = ch->configRead32(kIOPCIConfigBaseAddress0);
		uint16_t cc = ch->configRead16(kIOPCIConfigCommand);
		snprintf(kid, sizeof(kid), "%u:%u.%u %04x:%04x bar0 %08x cmd %04x", ch->getBusNumber(), ch->getDeviceNumber(),
		         ch->getFunctionNumber(), cv & 0xFFFF, cv >> 16, b0, cc);
		ch->release();
	}
	uint32_t at = b == rp15 ? 0xFFFFFFFF : peekBehind(b);
	char ats[24] = "-";
	if (b != rp15)
		snprintf(ats, sizeof(ats), "%04x:%04x", at & 0xFFFF, at >> 16);
	IOLog(LOGP "Thunderbolt buses (%s): %u:%u.%u %s: buses %u/%u-%u (macOS %s), mem %s, cmd %04x, link %04x; listed %s; "
	      "at %u:0.0 %s\n", why, b->getBusNumber(), b->getDeviceNumber(), b->getFunctionNumber(), kind, bn & 0xFF, (bn >> 8) & 0xFF,
	      (bn >> 16) & 0xFF, pd ? pd->getCStringNoCopy() : "?", mem, cmd, ls, kid, (bn >> 8) & 0xFF, ats);
}

void XPSSMC::tbBusTable(const char *why) {
	if (!tbTest || !rp15 || tbBusLogs >= 30)
		return;
	if (++tbBusLogs == 30)
		IOLog(LOGP "Thunderbolt buses: 30 tables, no more this boot\n");
	tbBusLine(why, rp15, "RP15");
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	OSIterator *it = m ? IOService::getMatchingServices(m) : nullptr;
	OSSafeReleaseNULL(m);
	int k = 0;
	while (it && k < 8) {
		IOPCIDevice *d = OSDynamicCast(IOPCIDevice, it->getNextObject());
		if (!d)
			break;
		OSData *v = OSDynamicCast(OSData, d->getProperty("vendor-id")), *i = OSDynamicCast(OSData, d->getProperty("device-id"));
		if (!v || !i || v->getLength() < 2 || i->getLength() < 2 || *(const uint16_t *)v->getBytesNoCopy() != 0x8086 ||
		    *(const uint16_t *)i->getBytesNoCopy() != 0x1576 || d->isInactive())
			continue;
		UInt8 c = expCap(d);
		unsigned t = c ? (d->configRead16(c + 0x02) >> 4) & 0xF : 0xF;
		tbBusLine(why, d, t == 5 ? "Ridge upstream" : t == 6 ? "Ridge downstream" : "Ridge bridge (not answering)");
		k++;
	}
	OSSafeReleaseNULL(it);
}

void XPSSMC::tbWakeRecover() {
	if (!rp15 || !rp15Cap)
		return;
	if (tbNat && tbNatOn) {                                    // 1.4.0: the port reset sends "OS up" to the ICM
		IOLog(LOGP "Thunderbolt after wake #%u: stage 4, no port reset (Apple's driver runs the controller)\n", wakes);
		return;
	}
	uint16_t lnk = rp15->configRead16(rp15Cap + 0x12);
	IOPCIDevice *xhc = findPCIProp(0x8086, 0x15b5);
	bool dead = xhc && xhc->configRead16(kIOPCIConfigVendorID) == 0xFFFF;
	bool gone = !xhc && tbXhcBeforeSleep;                         // answered before sleep, not even listed now
	OSSafeReleaseNULL(xhc);
	if (lnk == 0xFFFF || !(lnk & 0x2000) || !(dead || gone)) {
		IOLog(LOGP "Thunderbolt after wake #%u: %s\n", wakes, !(lnk & 0x2000) || lnk == 0xFFFF ? "nothing on the USB-C port" :
		      "Type-C xHCI fine (or not there)");
		return;
	}
	if (!tbWakeFix) {
		IOLog(LOGP "Thunderbolt after wake #%u: Type-C xHCI not responding; port reset off (-xpssmc-notbwake)\n", wakes);
		return;
	}
	char res[200];
	tbPortReset("after wake", res, sizeof(res));
}

IOReturn XPSSMC::tbPortReset(const char *why, char *res, size_t n) {
	if (!rp15 || !rp15Cap) {
		snprintf(res, n, "Thunderbolt port reset: RP15 not known");
		return kIOReturnNotFound;
	}
	uint16_t lc = rp15->configRead16(rp15Cap + 0x10);
	rp15->configWrite16(rp15Cap + 0x10, lc | 0x10);              // Link Disable: macOS sees the Ridge go (as on unplug)
	IOSleep(1500);                                                // IOPCIFamily removes the dead xHCI and the bridges
	rp15->configWrite16(rp15Cap + 0x10, (uint16_t)((lc & ~0x10) | 0x20));   // on again, retrain
	uint16_t ls = 0;
	int ms = 0;
	for (; ms < 3000; ms += 20) {
		IOSleep(20);
		ls = rp15->configRead16(rp15Cap + 0x12);
		if (ls & 0x2000)
			break;
	}
	bool up = ls & 0x2000;
	UInt32 tin = 0xFF;
	if (up && amw0) {                                             // the ICM wants "OS up" again (as _WAK / _E42 send it)
		IOSleep(300);
		if (amw0->evaluateInteger("XTIN", &tin) != kIOReturnSuccess)
			tin = 0xFE;
	}
	snprintf(res, n, "Thunderbolt port reset (%s): link %s after %d ms (%04x), OS up %s", why, up ? "up" : "still down", ms, ls,
	         tin == 1 ? "sent" : tin == 2 ? "skipped (busy)" : tin == 0xFE ? "not available (SSDT-TFGF 1.3.6)" : up ? "?" : "not sent");
	IOLog(LOGP "%s\n", res);
	setProperty("tb-reset", res);
	return up ? kIOReturnSuccess : kIOReturnNotResponding;
}

IOReturn XPSSMC::powerHandler(void *target, void *refCon, UInt32 messageType, IOService *provider,
                              void *messageArgument, vm_size_t argSize) {
	XPSSMC *self = static_cast<XPSSMC *>(target);
	if (messageType == kIOMessageSystemWillSleep) {
		self->tsdBackTick = 0;                      // tsd1 v2: no re-match from here on
		self->tsdDark = false;
		self->asleep = true;
		self->tsdDetach();                         // 1.4.13 tsd1: first of XPSSMC's sleep steps
		for (int i = 0; self->sdAutoBusy && i < 50; i++)   // 1.4.8: a reader reset in progress ends first (<= 2 s)
			IOSleep(50);
		if (self->fanMode || self->fanWant) {      // the BIOS gets the fans back for sleep
			self->fanWant = 0;
			self->fanApply();
		}
		uvSleep();                                 // 1.4.22 uv1: the firmware's voltage and power limits for the sleep
		self->setProperty("last-sleep", secondsUp(), 64);
		self->hibTiers(true);                      // hib13
		self->hibSleepNote();                      // 1.4.9
		{   // 1.4.11 wake1c: RAM + thread_call only (PM thread)
			char e[40];
			snprintf(e, sizeof(e), "S#%u@%llus ", self->wakes + 1, (unsigned long long)secondsUp());
			self->wakeAdd(e, WK_SLEEP);              // RAM only, and drops any pending sync
		}
		if (self->hidTermLock) {                   // 1.4.10: a fresh list for this sleep (NVRAM keeps the last one)
			IOLockLock(self->hidTermLock);
			self->hidTerm[0] = 0;
			IOLockUnlock(self->hidTermLock);
		}
		self->checkReader("before sleep");
		self->tbCheck("before sleep", true);
		{
			IOPCIDevice *x = findPCIProp(0x8086, 0x15b5);
			self->tbXhcBeforeSleep = x && x->configRead16(kIOPCIConfigVendorID) != 0xFFFF;
			OSSafeReleaseNULL(x);
		}
		acknowledgeSleepWakeNotification(refCon);
	} else if (messageType == kIOMessageCanSystemSleep) {
		acknowledgeSleepWakeNotification(refCon);
	} else if (messageType == kIOMessageSystemHasPoweredOn) {
		self->asleep = false;
		uvWake(self);                              // 1.4.22 uv1
		self->wakeNs = nsUp();
		self->sdAutoCount = 0;                     // 1.4.8
		self->sdFailSeen = 0;
		self->wakes++;
		self->setProperty("wake-count", self->wakes, 32);
		self->setProperty("last-wake", secondsUp(), 64);
		{   // 1.4.11 wake1c: RAM + thread_call only (PM thread); the watch runs on the timer (120 s window)
			char e[40];
			snprintf(e, sizeof(e), "W#%u@%llus ", self->wakes, (unsigned long long)secondsUp());
			bool dark = !sysGraphics();
			if (dark)
				strlcat(e, "dk ", sizeof(e));
			self->wakeBegin(e, dark);              // resets the per-wake state under the lock; syncs only a full wake
		}
		if (self->tsdIfs)                          // 1.4.13 tsd1: input rule - nothing in the first 10 s
			self->tsdBackTick = self->ticks + 10;
		self->pendingWakeCheck = true;
		gBklTick = self->ticks + 5;                // bkl1: the backlight registers, 5 s after wake
		pwrPlan("after wake", self->ticks + 20);
		idlPlan("after wake", self->ticks + 20);
		gIrqTick = self->ticks + 300;              // irq1
		self->wakeTick = self->ticks + 3;          // the reader's driver resumes on its own first
		for (auto &q : self->tbPorts)              // the helper looks at every port again 3 s after wake
			if (q.id) { q.done = false; q.since = self->ticks; q.tries = 0; }
		self->tbWakeTick = self->ticks + 10;       // the Type-C xHCI: Dell's _WAK (TINI), macOS's restore and the helper first
		if (self->tbNat && self->tbNatOn)          // 1.4.0 stage 4: force power back on if sleep took it
			self->tbNatTick = self->ticks + 2;
		if ((self->tbHp || self->tbNat) && self->tbNatOn)   // 1.4.2: SOHP again (S4 resume: the firmware set it to 1)
			self->tbSmiTick = self->ticks + 1;
	}
	return kIOReturnSuccess;
}

void XPSSMC::timerFired(IOTimerEventSource *sender) {
	ticks++;
	if (!wkLoaded && wkCall && wkLoadTries < 120 && ticks % 5 == 0)   // 1.4.11 wake1c: /options not up at start
		thread_call_enter(wkCall);
	if (!asleep && (xpsLogOn() || hibTry))         // quiet1
		wakeWatch();                              // 1.4.11 wake1c
	watch();
	fanWatch();
	if (fanWant != fanMode && !asleep)
		fanApply();
	if (ticks % 2 == 0)
		tbCheck("watch", ticks % 300 == 0);          // 1.4.15 tbquiet1: was every 10 s, two ACPI log lines each
	if (!asleep)
		acpiTrace();
	if (hibKeyOn && (asleep || ticks % 5 == 0))     // hib13. In a dark wake too, every second: no WillSleep comes after one, and powerd
		hibTiers(asleep);                         // may have written its values again. It holds nothing awake
	if (!asleep && ticks % 5 == 0)                 // crit2
		critCheck();
	if (keyLogUntil && ticks >= keyLogUntil) {
		char r2[120];
		keyLog(0, r2, sizeof(r2));
	}
	sender->setTimeoutMS(1000);
	if (pendingStart && ticks >= 30) {             // 30 s after start: the reader's driver has had its chance
		pendingStart = false;
		checkReader("30 s after start");
		tbCheck("30 s after start", true);
		bklReport(this, "30 s after start");       // bkl1
		pwrPlan("after start", ticks + 5);
		idlPlan("after start", ticks + 5);
	}
	if (ticks == 2 && !wakes && !asleep)           // irq3: not only after 30 s. In the start of 25 Dec 14:16 (charger in) the line was held
		portQuiet(this, "2 s after start");       // from the beginning, and the login window took 3 minutes instead of 20 s
	if (ticks == 300) {                            // pwr1: once more, when things have settled
		pwrPlan("5 min after start", ticks);
		idlPlan("5 min after start", ticks);
	}
	if (gIdlTick && ticks >= gIdlTick && !asleep) {   // gidle1
		IOPCIDevice *g = pciAt(2);
		gIdlTick = idlLook(this, g) ? ticks + 1 : 0;
		OSSafeReleaseNULL(g);
	}
	if (gPwrTick && ticks >= gPwrTick && !asleep) {
		if (!gPwrSecond)
			irqReport(this, gPwrWhy, ticks >= 290);   // irq1
		gPwrTick = pwrReport(this, amw0) ? ticks + 10 : 0;
	}
	if (gIrqTick && ticks >= gIrqTick && !asleep) {
		gIrqTick = 0;
		irqReport(this, "5 min after wake", true);
		idlPlan("5 min after wake", ticks + 1);
	}
	if (!asleep && ticks % 5 == 0) {
		int ac = -1, pct = -1;
		hibPower(ac, pct);
		if (ac >= 0 && gIrqAc >= 0 && ac != gIrqAc)
			gIrqAcTick = ticks + 10;
		if (ac >= 0)
			gIrqAc = ac;
	}
	if (gIrqAcTick && ticks >= gIrqAcTick && !asleep) {
		gIrqAcTick = 0;
		irqReport(this, gIrqAc ? "charger plugged in" : "charger pulled", ticks >= 290);
	}
	if (gBklTick && ticks >= gBklTick && !asleep) {   // bkl1
		gBklTick = 0;
		bklReport(this, "5 s after wake");
	}
	if (tbSmiTick && ticks >= tbSmiTick && !asleep) {
		tbSmiTick = 0;
		tbSmiStep("after wake");
	}
	if (tbNatTick && ticks >= tbNatTick && !asleep) {
		tbNatTick = 0;
		tbNatStep(wakes ? "stage 4 after wake" : "stage 4 at start");
	}
	tbAgentTick();
	if (!asleep) {                                 // 1.4.2: the Ridge's bus table (test stages)
		if (ticks == 4 && !wakes)
			tbBusTable("4 s after start");
		if (tbBusTick && ticks >= tbBusTick) {
			tbBusTick = 0;
			tbBusTable(tbBusWhy);
		}
		if (tbBusLate && ticks >= tbBusLate) {
			tbBusLate = 0;
			tbBusTable("2 s after _E42");
		}
		uvLook();                                  // 1.4.26 uvlim1
		if (ticks % 5 == 3) {                      // 1.4.27 uvguard1
			static int ac = -1;                    // 1.4.28: looked up every 30 s, and every 5 s only while it matters
			if (ticks % 30 == 3 || uvGuardAsks() || eppAsks()) {
				int pct = ac = -1;
				hibPower(ac, pct);
			}
			uvGuard(this, ac, packageTemp());
			eppTick(this, ac, nsUp());             // 1.4.29 epp1
		}
		if (ticks % 30 == 17) {                    // 1.4.22 uv1
			uvWatch(this, nsUp());
			int ac = -1, pct = -1;
			hibPower(ac, pct);
			IOPCIDevice *h = gMch ? nullptr : pciAt(0);
			uvWhyShow(this, h, ac);
			OSSafeReleaseNULL(h);
		}
		if (ticks % 30 == 5)                       // 1.4.2: HWP / EPP (X86PlatformPlugin may change it)
			cpuHwp("watch");
	}
	if (tbWakeTick && ticks >= tbWakeTick && !asleep) {
		tbWakeTick = 0;
		tbWakeRecover();
	}
	if (tsdBackTick && ticks >= tsdBackTick && !asleep) {   // 1.4.13 tsd1
		if (!sysGraphics()) {
			tsdDark = true;                       // v3: a dark wake - look again each tick
			tsdBackTick = ticks + 1;
		} else if (tsdDark) {
			tsdDark = false;                      // v3: it just turned full - 10 s from now (input rule)
			tsdBackTick = ticks + 10;
		} else {
			tsdBackTick = 0;
			tsdBack("10 s after wake");
		}
	}
	if (pendingWakeCheck && ticks >= wakeTick) {
		pendingWakeCheck = false;
		char when[32];
		snprintf(when, sizeof(when), "after wake #%u", wakes);
		{   // 1.4.2: sleep or hibernation (owner: hibernate below 20 % on battery) - IOPMrootDomain's own record
			IOPMrootDomain *rd = getPMRootDomain();
			OSObject *hso = rd ? rd->copyProperty("IOHibernateState") : nullptr;   // 1.4.11 wake1c: retained
			OSData *hs = OSDynamicCast(OSData, hso);
			OSObject *wro = rd ? rd->copyProperty("Wake Reason") : nullptr;   // 1.4.11 wake1c: retained
			OSString *wr = OSDynamicCast(OSString, wro);
			if (!wr || !wr->getLength()) {                 // 1.4.6: empty on this firmware (22:25 log); powerd's own
				OSSafeReleaseNULL(wro);
				wro = rd ? rd->copyProperty("Wake Type") : nullptr;
				wr = OSDynamicCast(OSString, wro);
			}
			uint32_t st = hs && hs->getLength() >= 4 ? *(const uint32_t *)hs->getBytesNoCopy() : 0;
			char w[160];
			snprintf(w, sizeof(w), "wake #%u: %s (IOHibernateState %u), reason %s", wakes, st == 2 ? "from HIBERNATION (the image)" :
			         "from sleep", st, wr ? wr->getCStringNoCopy() : "?");
			IOLog(LOGP "%s\n", w);
			setProperty("last-wake-type", w);
			char e[64];                            // 1.4.11 wake1c
			snprintf(e, sizeof(e), "r=%.40s%s ", wr ? wr->getCStringNoCopy() : "?", st == 2 ? "/hib" : "");
			for (char *c = e; *c; c++) if (*c == ';' || *c == ' ') *c = '_';
			e[strlen(e) - 1] = ' ';
			wakeAdd(e, WK_IOREG);
			OSSafeReleaseNULL(wro);
			OSSafeReleaseNULL(hso);
		}
		checkReader(when);
		tbCheck(when, true);
	}
}

bool XPSSMC::start(IOService *provider) {
	if (!IOService::start(provider))
		return false;
	setProperty("xpssmc-version", XPSSMC_VERSION);
	setProperty("wake-count", 0ULL, 32);
	loop = IOWorkLoop::workLoop();
	if (loop) {
		timer = IOTimerEventSource::timerEventSource(this,
			OSMemberFunctionCast(IOTimerEventSource::Action, this, &XPSSMC::timerFired));
		if (timer && loop->addEventSource(timer) != kIOReturnSuccess) {
			timer->release();
			timer = nullptr;
		}
	}
	powerNote = registerPrioritySleepWakeInterest(&XPSSMC::powerHandler, this, nullptr);
	IOLog(LOGP "started " XPSSMC_VERSION ", sleep/wake %s\n", powerNote ? "ok" : "NOT registered");
	hidTermLock = IOLockAlloc();                   // 1.4.10: the wake panic's HID device, by name, into NVRAM
	wkLock = IOLockAlloc();                        // 1.4.11 wake1c
	tsdLock = IOLockAlloc();                       // 1.4.13 tsd1 v2
	wkCall = wkLock ? thread_call_allocate_with_options(&XPSSMC::wakeFlush, this, THREAD_CALL_PRIORITY_KERNEL,
	                                                    THREAD_CALL_OPTIONS_ONCE) : nullptr;
	wakeAdd("| boot ", WK_IOREG);                     // the thread_call merges the old record first
	if (OSDictionary *m = hidTermLock && xpsLogOn() ? serviceMatching("IOHIDDevice") : nullptr) {
		hidTermNote = addMatchingNotification(gIOWillTerminateNotification, m, &XPSSMC::hidWillTerm, this, nullptr, 0);
		m->release();                              // addMatchingNotification does not consume it
	}
	IOLog(LOGP "HID terminate watch %s\n", hidTermNote ? "on" : "NOT on");
	{   // 1.4.9: power child of the root domain - the hibernation key hand-off
		char hf[8];
		hibKeyOn = PE_parse_boot_argn("-xpssmc-hib", hf, sizeof(hf)) && !PE_parse_boot_argn("-xpssmc-nohibkey", hf, sizeof(hf));
		IOPMrootDomain *rd = getPMRootDomain();
		if (hibKeyOn && rd) {
			PMinit();
			rd->joinPMtree(this);
			hibPM = registerPowerDriver(this, xpsPowerStates, 2) == kIOReturnSuccess;
			if (!hibPM)
				PMstop();
		}
		IORegistryEntry *opt = IORegistryEntry::fromPath("/options", gIODTPlane);
		OSObject *img = opt ? opt->copyProperty("boot-image") : nullptr;
		OSObject *key = opt ? opt->copyProperty("IOHibernateRTCVariables") : nullptr;
		IOLog(LOGP "hibernation: key hand-off %s; NVRAM now: boot-image %s, IOHibernateRTCVariables %s\n",
		      !hibKeyOn ? "off (no -xpssmc-hib)" : hibPM ? "ready" : "NOT registered",
		      img ? "set" : "none", key ? "set (left from a sleep that did not finish)" : "none");
		setProperty("hibernate-key", !hibKeyOn ? "off (no -xpssmc-hib)" : hibPM ? "ready, no sleep yet" : "NOT registered");
		OSSafeReleaseNULL(img);
		OSSafeReleaseNULL(key);
		OSSafeReleaseNULL(opt);
	}
	findRootPort();
	checkReader("at start");
	wakeNs = nsUp();
	dellInit();
	uvInit(this);                                  // 1.4.22 uv1
	char flag[8];
	guardOn = !PE_parse_boot_argn("-xpssmc-nostormguard", flag, sizeof(flag));
	tbTest = PE_parse_boot_argn("-xpssmc-tbtest", flag, sizeof(flag));
	tbWakeFix = !PE_parse_boot_argn("-xpssmc-notbwake", flag, sizeof(flag));
	tbAgent = !PE_parse_boot_argn("-xpssmc-notbagent", flag, sizeof(flag));
	tbNatOn = !PE_parse_boot_argn("-xpssmc-notbnative", flag, sizeof(flag));
	tbSmiKeep = PE_parse_boot_argn("-xpssmc-tbsmi", flag, sizeof(flag));
	// 1.4.14 tsd2: off unless asked for. 10 of the 11 didTerminate panics (17-18 Dec) came with it on, before any sleep
	// had finished; the next 42 h without it had 6 sleeps and no panic. This does not stop the older panic just after
	// wake (seen with 1.4.10): the fallback for that is macOS's own touchscreen driver (XPSSMC_TOUCH=native).
	tsdOn = PE_parse_boot_argn("-xpssmc-tsdetach", flag, sizeof(flag)) && !PE_parse_boot_argn("-xpssmc-notsdetach", flag, sizeof(flag));
	setProperty("touch-detach", tsdOn ? "on (-xpssmc-tsdetach: VoodooI2C leaves USB touchscreens before sleep)" : "off");
	tbIcmCall = thread_call_allocate(&XPSSMC::tbIcmThread, this);
	tbUpCall = thread_call_allocate(&XPSSMC::tbUpThread, this);   // 1.4.4
	sdAutoCall = thread_call_allocate(&XPSSMC::sdAutoThread, this);   // 1.4.8
	critOff = PE_parse_boot_argn("-xpssmc-nocrit", flag, sizeof(flag));   // crit2
	sdAutoOff = PE_parse_boot_argn("-xpssmc-nosdauto", flag, sizeof(flag));
	tbSmiStep("at start");                         // 1.4.2: stages 2+, before anything powers the Ridge
	if ((tbHp || tbNat) && tbNatOn)                // 1.4.0: SSDT-TBHP / SSDT-TBNAT (stages 2+)
		tbKeepOn("at start");
	if (tbNat && tbNatOn)
		tbNatTick = 2;
	else if (tbNat)
		IOLog(LOGP "Thunderbolt stage 4 tables loaded, its steps off (-xpssmc-notbnative)\n");
	if (tbTest)
		IOLog(LOGP "Thunderbolt test commands enabled (-xpssmc-tbtest)\n");
	if (timer) {
		pendingStart = true;
		timer->setTimeoutMS(1000);
	}
	registerService();
	return true;
}

// 1.4.11 (wake1c): display-wake stages, kept in NVRAM xpssmc-wake (owner 17 Dec: the display sometimes does not wake
// and a forced restart is needed). Ring of the newest ~768 bytes; read-only watching of power states / properties.
IOService *XPSSMC::firstOfClass(const char *cls) {
	OSDictionary *m = IOService::serviceMatching(cls);
	if (!m)
		return nullptr;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	IOService *f = nullptr;
	if (it) {
		if ((f = OSDynamicCast(IOService, it->getNextObject())))
			f->retain();
		it->release();
	}
	return f;
}

IOPCIDevice *XPSSMC::igpuAt020() {                 // by location, no config read (WEG spoofs the device id)
	OSDictionary *m = IOService::serviceMatching("IOPCIDevice");
	if (!m)
		return nullptr;
	OSIterator *it = IOService::getMatchingServices(m);
	m->release();
	IOPCIDevice *f = nullptr;
	if (it) {
		while (OSObject *o = it->getNextObject()) {
			IOPCIDevice *d = OSDynamicCast(IOPCIDevice, o);
			if (d && d->getBusNumber() == 0 && d->getDeviceNumber() == 2 && d->getFunctionNumber() == 0) {
				f = d;
				f->retain();
				break;
			}
		}
		it->release();
	}
	return f;
}

static void wkPut(char *rec, size_t cap, const char *e, size_t add) {   // append, keep the newest
	size_t have = strnlen(rec, cap - 1);
	if (add >= cap) {
		e += add - (cap - 1);
		add = cap - 1;
	}
	if (have + add >= cap) {
		size_t cut = have + add - cap + 1;
		memmove(rec, rec + cut, have - cut + 1);
		have -= cut;
	}
	memcpy(rec + have, e, add);
	rec[have + add] = 0;
}

// Any thread, including the PM thread: RAM only. APPEND stops there (the sleep side), IOREG and SYNC queue the
// thread_call; only SYNC makes it touch /options (and force a flash write). Dark wakes never sync.
void XPSSMC::wakeAdd(const char *e, int mode) {
	if (!e || !wkLock)
		return;
	IOLockLock(wkLock);
	wkPut(wakeRec, sizeof(wakeRec), e, strlen(e));
	if (mode == WK_SLEEP)                          // sleep has begun: nothing more goes to flash until W#
		wkSync = false;
	if (mode == WK_SYNC && !wkDark && !asleep && wkSyncs < 8) {   // at most 8 flash writes per wake
		wkSync = true;
		wkSyncs++;
	}
	IOLockUnlock(wkLock);
	if ((mode == WK_IOREG || mode == WK_SYNC) && wkCall)
		thread_call_enter(wkCall);
}

void XPSSMC::wakeBegin(const char *e, bool dark) { // W#: per-wake state reset under the lock
	if (!wkLock)
		return;
	IOLockLock(wkLock);
	wkSyncs = 0;
	wkOk = false;
	wkDark = dark;
	wkT0 = nsUp();
	IOLockUnlock(wkLock);
	wakeAdd(e, dark ? WK_IOREG : WK_SYNC);
}

bool XPSSMC::sysGraphics() {                       // root domain System Capabilities: graphics bit = a full wake
	IOPMrootDomain *rd = getPMRootDomain();
	OSObject *o = rd ? rd->copyProperty("System Capabilities") : nullptr;
	OSNumber *n = OSDynamicCast(OSNumber, o);
	bool g = !n || (n->unsigned32BitValue() & 0x2); // unknown: treat as full (never hides a hang)
	OSSafeReleaseNULL(o);
	return g;
}

// thread_call only. Puts the old NVRAM record in front of this boot's lines, once.
bool XPSSMC::wakeLoad() {
	IORegistryEntry *opt = IORegistryEntry::fromPath("/options", gIODTPlane);
	if (!opt) {
		wkLoadTries++;
		return false;
	}
	OSObject *o = opt->copyProperty("xpssmc-wake");
	opt->release();
	OSData *old = OSDynamicCast(OSData, o);
	char prev[sizeof(wakeRec)] = {};
	if (old && old->getLength()) {
		size_t n = old->getLength() < sizeof(prev) - 1 ? old->getLength() : sizeof(prev) - 1;
		memcpy(prev, (const char *)old->getBytesNoCopy() + (old->getLength() - n), n);   // newest part
		prev[n] = 0;
	}
	OSSafeReleaseNULL(o);
	bool first = false;
	IOLockLock(wkLock);
	if (!wkLoaded) {
		char cur[sizeof(wakeRec)];
		memcpy(cur, wakeRec, sizeof(cur));
		wakeRec[0] = 0;
		wkPut(wakeRec, sizeof(wakeRec), prev, strnlen(prev, sizeof(prev) - 1));
		wkPut(wakeRec, sizeof(wakeRec), cur, strnlen(cur, sizeof(cur) - 1));
		wkLoaded = first = true;
	}
	IOLockUnlock(wkLock);
	if (first)
		setProperty("wake-stages-prev", prev);
	return true;
}

void XPSSMC::wakeFlush(thread_call_param_t s, thread_call_param_t) {
	XPSSMC *self = (XPSSMC *)s;                    // THREAD_CALL_OPTIONS_ONCE: never runs beside itself
	if (!self->wkLoaded && !self->wakeLoad())
		return;                                    // nothing goes to NVRAM before the old record is merged
	char snap[sizeof(self->wakeRec)];
	IOLockLock(self->wkLock);                      // copy only under the lock; allocate after it
	memcpy(snap, self->wakeRec, sizeof(snap));
	bool sync = self->wkSync;
	self->wkSync = false;
	if (sync && self->asleep) {                   // WillSleep came first: keep it for the W# flush
		self->wkSync = true;
		sync = false;
	}
	IOLockUnlock(self->wkLock);
	snap[sizeof(snap) - 1] = 0;
	size_t n = strnlen(snap, sizeof(snap) - 1);
	bool came = self->hibTry && !self->asleep;     // quiet1: this one is written out on Release too
	if (came)                                      // hib13: the image came back (the sync below writes it out)
		if (IORegistryEntry *opt = IORegistryEntry::fromPath("/options", gIODTPlane)) {
			self->hibTry = false;
			opt->removeProperty("xpssmc-hibtry");
			opt->release();
		}
	if (sync && (came || xpsLogOn()))
		if (IORegistryEntry *opt = IORegistryEntry::fromPath("/options", gIODTPlane)) {
			if (OSData *d = OSData::withBytes(snap, (unsigned)n)) {
				opt->setProperty("xpssmc-wake", d);
				if (version_major >= 20)           // Big Sur+: write it to flash now (a hang never reaches a sync)
					if (OSString *k = OSString::withCString("xpssmc-wake")) {
						opt->setProperty("IONVRAM-FORCESYNCNOW-PROPERTY", k);
						k->release();
					}
				d->release();
			}
			opt->release();
		}
	self->setProperty("wake-stages", snap);
}

void XPSSMC::wakeWatch() {
	bool win = wakes && wkT0 && nsUp() - wkT0 < 120000000000ULL;
	if (!win && ticks % 5)                         // outside the wake window: every 5 s is enough
		return;
	if (wkWr && wkWr->isInactive()) {             // torn down: look it up again
		OSSafeReleaseNULL(wkWr);
		wkTryWr = 0;
	}
	if (wkPanel && wkPanel->isInactive()) {
		OSSafeReleaseNULL(wkPanel);
		wkTryPanel = 0;
	}
	if (wkIg && wkIg->isInactive()) {
		OSSafeReleaseNULL(wkIg);
		wkTryIg = 0;
	}
	if (wkDark && wakes && sysGraphics()) {       // dark wake turned full (any time): the window starts now
		char f[24];
		snprintf(f, sizeof(f), "FW+%u ", (unsigned)((nsUp() - wkT0) / 1000000ULL));
		wakeBegin(f, false);
	}
	if (ticks % 5 == 0) {                          // each lookup gives up after 30 tries
		if (!wkWr && wkTryWr < 30 && ++wkTryWr)
			wkWr = firstOfClass("IODisplayWrangler");
		if (!wkPanel && wkTryPanel < 30 && ++wkTryPanel)
			wkPanel = firstOfClass("AppleIntelPanelA");
		if (!wkIg && wkTryIg < 30 && ++wkTryIg)
			wkIg = igpuAt020();
	}
	int wr = wkWr ? (int)wkWr->getPowerState() : -1;
	int ig = wkIg ? (int)wkIg->getPowerState() : -1;
	int bl = -1;
	if (wkPanel)
		if (IOService *pv = wkPanel->getProvider()) {
			OSObject *o = pv->copyProperty("ApplePanelRawBrightness");
			if (OSNumber *n = OSDynamicCast(OSNumber, o))
				bl = n->unsigned32BitValue() ? 1 : 0;
			OSSafeReleaseNULL(o);
		}
	unsigned ms = win ? (unsigned)((nsUp() - wkT0) / 1000000ULL) : 0;
	char e[40];
	if (wr != wkWrLast && (wkWrLast != -1 || win)) {
		if (win) snprintf(e, sizeof(e), "d%d+%u ", wr, ms);
		else snprintf(e, sizeof(e), "d%d@%llus ", wr, (unsigned long long)secondsUp());
		wakeAdd(e, win && !wkOk ? WK_SYNC : WK_IOREG);
	}
	if (win && ig != wkIgLast) {
		snprintf(e, sizeof(e), "g%d+%u ", ig, ms);
		wakeAdd(e, !wkOk ? WK_SYNC : WK_IOREG);
	}
	if (bl != wkBlLast && wkBlLast != -1) {
		if (win) snprintf(e, sizeof(e), "b%s+%u ", bl > 0 ? "on" : "off", ms);
		else snprintf(e, sizeof(e), "b%s@%llus ", bl > 0 ? "on" : "off", (unsigned long long)secondsUp());
		wakeAdd(e, win && !wkOk ? WK_SYNC : WK_IOREG);
	}
	wkWrLast = wr;
	wkIgLast = ig;
	wkBlLast = bl;
	if (win && !wkOk && wr >= 4 && bl > 0) {
		wkOk = true;
		snprintf(e, sizeof(e), "ok+%u; ", ms);
		wakeAdd(e, WK_SYNC);
	} else if (!win && !wkOk && wakes) {
		wkOk = true;                               // dark wake: nothing to claim; failed lookup: n?
		if (!wkDark)
			wakeAdd(wkWr && wkPanel ? "nd120; " : "n?; ", WK_SYNC);
	}
}

// 1.4.13 tsd1 (owner's pick 17 Dec): the wake panic (IOHIDDevice::didTerminate+0x1e) was the USB ELAN
// touchscreen's DriverKit HID device torn down during sleep with VoodooI2CHID's touchscreen layer still on it
// (xpssmc-hidterm "AppleUserHIDDevice<IOUSBHostInterface ... S"). Before sleep, while the dext is alive, that layer is
// terminated on USB touchscreens only; the I2C trackpad's VoodooI2C driver has no USB in its provider chain.
bool XPSSMC::tsdOnUsb(IOService *s) {
	int n = 0;
	for (IOService *p = s ? s->getProvider() : nullptr; p && n < 8; p = p->getProvider(), n++)
		if (p->metaCast("IOUSBHostInterface") || p->metaCast("IOUSBHostDevice"))
			return true;
	return false;
}

bool XPSSMC::tsdUnderVoodoo(IOService *s) {       // tsd1 v2: s or one of its providers is VoodooI2C's touch driver
	int n = 0;
	for (IOService *p = s; p && n < 10; p = p->getProvider(), n++)
		if (p->metaCast("VoodooI2CMultitouchHIDEventDriver"))
			return true;
	return false;
}

void XPSSMC::tsdDetach() {
	if (!tsdOn || !tsdLock)
		return;
	IOLockLock(tsdLock);                           // v3: scan and merge under the lock tsdBack re-matches under
	OSDictionary *m = serviceMatching("VoodooI2CMultitouchHIDEventDriver");   // touchscreen + stylus subclasses too
	OSIterator *it = m ? getMatchingServices(m) : nullptr;
	OSSafeReleaseNULL(m);
	OSArray *list = it ? OSArray::withCapacity(2) : nullptr;
	if (list)
		while (OSObject *o = it->getNextObject()) {
			IOService *s = OSDynamicCast(IOService, o);
			if (s && !s->isInactive() && tsdOnUsb(s))
				list->setObject(s);
		}
	OSSafeReleaseNULL(it);
	unsigned n = list ? list->getCount() : 0, left = 0, gone = 0;
	if (!n) {
		IOLockUnlock(tsdLock);
		OSSafeReleaseNULL(list);
		return;
	}
	uint64_t t0 = nsUp();
	tsdBusy = true;                                // v2: hidWillTerm skips our own teardown
	if (!tsdIfs)
		tsdIfs = OSArray::withCapacity(2);
	for (unsigned i = 0; i < n; i++) {
		IOService *s = OSDynamicCast(IOService, list->getObject(i));
		IOService *pv = s ? s->getProvider() : nullptr;
		if (pv && tsdIfs && tsdIfs->getNextIndexOfObject(pv, 0) == (unsigned)-1)
			tsdIfs->setObject(pv);                 // the IOHIDInterface, to match again if the device stays
	}
	IOLockUnlock(tsdLock);
	for (unsigned i = 0; i < n; i++) {
		IOService *s = OSDynamicCast(IOService, list->getObject(i));
		if (s && s->terminate())                   // async: stop() and detach run on the terminate thread
			left++;
	}
	for (int w = 0; w < 150; w++) {                // <= 3 s, then sleep goes on whatever
		gone = 0;
		for (unsigned i = 0; i < n; i++) {
			IOService *s = OSDynamicCast(IOService, list->getObject(i));
			if (!s || !s->getProvider())
				gone++;
		}
		if (gone == n)
			break;
		IOSleep(20);
	}
	unsigned ms = (unsigned)((nsUp() - t0) / 1000000ULL);
	tsdBusy = false;
	OSSafeReleaseNULL(list);
	char res[160], e[40];
	snprintf(res, sizeof(res), "VoodooI2C taken off %u USB touchscreen driver%s before sleep: %u of %u gone in %u ms%s",
	         left, left == 1 ? "" : "s", gone, n, ms, gone == n ? "" : " (sleep went on)");
	IOLog(LOGP "%s\n", res);
	setProperty("touch-detach", res);
	snprintf(e, sizeof(e), "T%u/%u+%ums ", gone, n, ms);
	wakeAdd(e, WK_APPEND);                         // RAM only: nothing to NVRAM in the sleep sequence
}

void XPSSMC::tsdBack(const char *why) {
	if (!tsdLock)
		return;
	IOLockLock(tsdLock);                           // v3: re-match under the lock, and never once asleep
	OSArray *ifs = asleep ? nullptr : tsdIfs;      // asleep: the list stays for the next wake
	if (ifs)
		tsdIfs = nullptr;
	if (!ifs) {
		IOLockUnlock(tsdLock);
		return;
	}
	unsigned again = 0, stayed = 0;
	for (unsigned i = 0; i < ifs->getCount(); i++) {
		IOService *s = OSDynamicCast(IOService, ifs->getObject(i));
		if (!s || s->isInactive())
			continue;                              // re-enumerated: the new device matched VoodooI2C by itself
		stayed++;
		bool has = false;
		if (OSIterator *c = s->getClientIterator()) {
			while (OSObject *o = c->getNextObject())
				if (o->metaCast("VoodooI2CMultitouchHIDEventDriver"))
					has = true;
			c->release();
		}
		if (!has) {
			s->registerService();                  // matching again (queued): VoodooI2C (highest score) takes it back
			again++;
		}
	}
	IOLockUnlock(tsdLock);
	ifs->release();
	char res[160], e[24];
	snprintf(res, sizeof(res), "touchscreen after wake (%s): %u kept its device, %u matched again%s", why, stayed, again,
	         stayed ? "" : " (re-enumerated, VoodooI2C matched the new device)");
	IOLog(LOGP "%s\n", res);
	setProperty("touch-back", res);
	snprintf(e, sizeof(e), "Tb%u/%u ", again, stayed);
	wakeAdd(e, WK_IOREG);
}

bool XPSSMC::hidWillTerm(void *target, void *ref, IOService *svc, IONotifier *n) {
	XPSSMC *self = static_cast<XPSSMC *>(target);
	if (!self || !svc || !self->hidTermLock)
		return true;
	bool sleeping = self->asleep;
	if (!sleeping && (!self->wakeNs || nsUp() - self->wakeNs > 30000000000ULL))
		return true;                               // only the wake window: no NVRAM writes the rest of the time
	if (self->tsdBusy && tsdUnderVoodoo(svc))
		return true;                               // tsd1 v2: our own detach of the touchscreen layer, not a lead
	IOService *pv = svc->getProvider();
	char e[112];
	snprintf(e, sizeof(e), "%s<%s %llus%s; ", svc->getMetaClass()->getClassName(),
	         pv ? pv->getMetaClass()->getClassName() : "-", (unsigned long long)secondsUp(), sleeping ? " S" : "");
	IOLog(LOGP "HID terminating: %s\n", e);
	IOLockLock(self->hidTermLock);
	size_t have = strlen(self->hidTerm), add = strlen(e);
	if (have + add >= sizeof(self->hidTerm)) {     // keep the newest: drop the oldest entries
		size_t cut = have + add - sizeof(self->hidTerm) + 1;
		memmove(self->hidTerm, self->hidTerm + cut, have - cut + 1);
		have -= cut;
	}
	strlcpy(self->hidTerm + have, e, sizeof(self->hidTerm) - have);
	OSData *d = OSData::withBytes(self->hidTerm, (unsigned)strlen(self->hidTerm));
	IOLockUnlock(self->hidTermLock);
	IORegistryEntry *opt = IORegistryEntry::fromPath("/options", gIODTPlane);
	if (opt && d)
		opt->setProperty("xpssmc-hidterm", d);
	OSSafeReleaseNULL(d);
	OSSafeReleaseNULL(opt);
	return true;
}

void XPSSMC::stop(IOService *provider) {
	if (hidTermNote) {                             // 1.4.10
		hidTermNote->remove();
		hidTermNote = nullptr;
	}
	if (hidTermLock) {
		IOLockFree(hidTermLock);
		hidTermLock = nullptr;
	}
	dellStop();
	if (hibPM) {                                   // 1.4.9
		PMstop();
		hibPM = false;
	}
	if (powerNote) {
		powerNote->remove();
		powerNote = nullptr;
	}
	if (timer) {
		timer->cancelTimeout();
		if (loop)
			loop->removeEventSource(timer);
		timer->release();
		timer = nullptr;
	}
	eppStop();                                     // 1.4.29 epp1
	uvStop();                                      // 1.4.22 uv1: after the power notifier and the timer are gone
	OSSafeReleaseNULL(loop);
	OSSafeReleaseNULL(tsdIfs);                     // 1.4.13 tsd1 v2: after the power notifier and the timer are gone
	if (tsdLock) {
		IOLockFree(tsdLock);
		tsdLock = nullptr;
	}
	if (wkCall) {                                  // 1.4.11 wake1c
		thread_call_cancel_wait(wkCall);
		thread_call_free(wkCall);
		wkCall = nullptr;
	}
	if (wkLock) {
		IOLockFree(wkLock);
		wkLock = nullptr;
	}
	OSSafeReleaseNULL(wkWr);
	OSSafeReleaseNULL(wkPanel);
	OSSafeReleaseNULL(wkIg);
	if (sdAutoCall) {                              // 1.4.8: before RP02 is released
		thread_call_cancel_wait(sdAutoCall);
		for (int i = 0; sdAutoBusy && i < 50; i++)
			IOSleep(50);
		thread_call_free(sdAutoCall);
		sdAutoCall = nullptr;
	}
	OSSafeReleaseNULL(rp);
	if (tbIcmCall) {                               // 1.4.2
		if (thread_call_cancel_wait(tbIcmCall) && tbIcmNhi) {
			tbIcmNhi->acknowledgePowerChange(this);
			OSSafeReleaseNULL(tbIcmNhi);
		}
		thread_call_free(tbIcmCall);
		tbIcmCall = nullptr;
	}
	if (tbNhi) {
		if (!tbNhi->isInactive())
			tbNhi->deRegisterInterestedDriver(this);
		OSSafeReleaseNULL(tbNhi);
	}
	if (tbUpCall) {                                // 1.4.4
		if (thread_call_cancel_wait(tbUpCall) && tbUpAck) {
			tbUpAck->acknowledgePowerChange(this);
			OSSafeReleaseNULL(tbUpAck);
		}
		thread_call_free(tbUpCall);
		tbUpCall = nullptr;
	}
	if (tbUp) {
		if (!tbUp->isInactive())
			tbUp->deRegisterInterestedDriver(this);
		OSSafeReleaseNULL(tbUp);
	}
	OSSafeReleaseNULL(rp15);
	IOService::stop(provider);
}
