// The decisions of XPSTBWake, free of kernel calls so that test/test_tbwake.cpp runs them on pretend hardware.
//
// Fault: at every wake Apple's Thunderbolt driver waits a fixed second (IOThunderboltSwitch::wakeAllPorts, "fDidQuiesce =
// true, wait 1 second") for links to come up, also with nothing plugged in. IOPCIFamily holds the graphics chip and the sound
// chip until the Thunderbolt devices are restored (IOPCIHostBridgeData::tunnelsWait), so the screen stays dark that long.
// Here: with nothing connected when the laptop went to sleep, the wait ends once the chip's own firmware is up, which
// XPSSMC needs before it stops it. With anything connected, or on any doubt, it is Apple's full second.
#pragma once
#include <stdint.h>

namespace tbw {
constexpr uint32_t FwStatus = 0x39944;		// REG_FW_STS of the 8086:1575 (Linux drivers/thunderbolt/icm.c)
constexpr uint32_t NvmAuthDone = 1u << 31;	// the firmware's own "up" flag
constexpr uint32_t IcmEn = 1u << 0;
constexpr uint32_t StepMs = 10, SettleMs = 50;

enum Link : uint32_t { Unknown, Nothing, Something };	// what was connected as the laptop went to sleep
enum Why : uint32_t { None, FirmwareUp, Connected, NotAsked, NoChip, Late };

struct Io {
	void *ctx;
	bool (*read)(void *, uint32_t *value);	// REG_FW_STS; false = the chip cannot be read
	void (*sleep)(void *, uint32_t ms);
};
struct State {
	volatile uint32_t link {Unknown};
	uint32_t waits {0}, shortened {0}, why {None}, waited {0}, status {0};
};

// In place of the driver's sleep. Never longer than what it asked for, except for the reads themselves.
static inline void wait(State &s, const Io &io, uint32_t ms) {
	uint32_t link = s.link, done = 0, up = 0, v = 0;
	s.link = Unknown;			// one sleep, one answer
	s.waits++;
	s.status = 0;
	if (link != Nothing) {
		s.why = link == Something ? Connected : NotAsked;
	} else {
		s.why = Late;
		while (done < ms) {
			if (!io.read(io.ctx, &v)) { s.why = NoChip; break; }
			s.status = v;
			// up, and still up SettleMs later
			up = v != 0xFFFFFFFF && (v & NvmAuthDone) && (v & IcmEn) ? up + 1 : 0;
			if (up > SettleMs / StepMs) {
				s.why = FirmwareUp;
				s.shortened++;
				s.waited = done;
				return;
			}
			uint32_t step = ms - done < StepMs ? ms - done : StepMs;
			io.sleep(io.ctx, step);
			done += step;
		}
	}
	if (done < ms) io.sleep(io.ctx, ms - done);
	s.waited = ms;
}

// Finds the one "mov edi, 1000; call" in the function. 0 = none or more than one: hands off.
static inline uint32_t findWait(const uint8_t *p, uint32_t size) {
	uint32_t at = 0, n = 0;
	for (uint32_t i = 1; i + 10 <= size; i++)
		if (p[i] == 0xBF && p[i+1] == 0xE8 && p[i+2] == 3 && !p[i+3] && !p[i+4] && p[i+5] == 0xE8) { at = i; n++; }
	return n == 1 ? at : 0;
}
}
