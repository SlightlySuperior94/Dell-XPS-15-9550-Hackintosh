// rc6fix.h: every decision XPSRC6Fix takes, free of kernel headers so that test/test_rc6fix.cpp runs them on pretend registers.
//
// Apple's Intel graphics driver (IGHardwareCommandStreamer5::csbProcessActiveToIdle) reads the RC6 context register 0x8504 each time
// an engine goes idle. When it reads 0 it calls AppleIntelFramebufferController::secureDisableRC6(), which switches RC6 off and
// clears the driver's "render standby on" flag. Nothing sets that flag again, so RC6 stays off until a restart, across sleep too.
// It is Intel's Gen8/Gen9 "RC6 context corruption" workaround. Linux (i915 gt/intel_rc6.c, pctx_corrupted) reads the register
// with the GT held awake and switches RC6 on again at the next resume. Apple reads it raw: a GT that is asleep also reads 0.
//
// So, on that call: hold the GT awake with a request bit of our own, read 0x8504 again.
//   not 0: a false alarm. Nothing is switched off.
//   0:     real. RC6 goes off exactly as Apple does it, but only until the driver's next initPMRegisters (start or wake),
//          where Apple's own code switches it on again and Apple's own check judges it again.
#pragma once
#include <stdint.h>

namespace rc6 {

enum : uint32_t {
	RC_CONTROL    = 0xA090,
	RC_STATE      = 0xA094,
	RC6_CTX_INFO  = 0x8504,		// GT forcewake domain on Gen9 (Linux intel_uncore.c, 0x8500 to 0x87ff)
	FW_REQ_GT     = 0xA188,
	FW_ACK_GT     = 0x130044,	// the three ack registers answer without forcewake
	FW_ACK_RENDER = 0x0D84,
	FW_ACK_MEDIA  = 0x0D88,
};

// The request register has 16 separate requesters. Linux uses bit 0 and 15, Apple 1 and 2 and one per engine from 3,
// WhateverGreen's fallback 15. Bit 8 is nobody's.
constexpr uint32_t OurBit = 1u << 8;
constexpr uint32_t WakeLimitUs = 2000;
constexpr uint32_t StepUs = 10;

struct Io {
	void *ctx;
	uint32_t (*rd)(void *ctx, uint32_t reg);
	void (*wr)(void *ctx, uint32_t reg, uint32_t value);
	void (*delayUs)(void *ctx, uint32_t us);	// busy wait: the caller may be in a place that must not sleep
	uint64_t (*nowMs)(void *ctx);
};

enum Verdict : uint32_t { None = 0, FalseAlarm = 1, Real = 2, Unverified = 3 };

struct Last {
	uint64_t atMs, sinceInitMs;
	uint32_t ackGT, ackRender, ackMedia;	// who held the chip awake when Apple's check fired (0000 = nobody: Apple read a sleeping GT)
	uint32_t rcBefore, ctx, waitedUs, verdict;
};

struct State {
	volatile uint32_t blocked;	// 1: RC6 stays off until the next initPMRegisters
	volatile uint32_t seq;		// odd while `last` is being written
	uint32_t alarms, falseAlarms, real, unverified, inits, skipped;
	uint64_t lastInitMs;
	Last last;
};

inline bool wake(const Io &io, uint32_t &waitedUs) {
	uint32_t t = 0;
	// Linux does the same before asking: let an earlier release of this bit settle.
	for (; t < 500 && (io.rd(io.ctx, FW_ACK_GT) & OurBit); t += StepUs)
		io.delayUs(io.ctx, StepUs);
	io.wr(io.ctx, FW_REQ_GT, OurBit | (OurBit << 16));
	for (t = 0; t <= WakeLimitUs; t += StepUs) {
		if (io.rd(io.ctx, FW_ACK_GT) & OurBit) { waitedUs = t; return true; }
		io.delayUs(io.ctx, StepUs);
	}
	io.wr(io.ctx, FW_REQ_GT, OurBit << 16);
	waitedUs = WakeLimitUs;
	return false;
}

inline void release(const Io &io) {
	io.wr(io.ctx, FW_REQ_GT, OurBit << 16);
}

// Apple's driver has just decided to switch RC6 off for good.
inline Verdict onAlarm(State &s, const Io &io) {
	Last l {};
	l.atMs = io.nowMs(io.ctx);
	l.sinceInitMs = l.atMs - s.lastInitMs;
	l.ackGT = io.rd(io.ctx, FW_ACK_GT);
	l.ackRender = io.rd(io.ctx, FW_ACK_RENDER);
	l.ackMedia = io.rd(io.ctx, FW_ACK_MEDIA);

	bool awake = wake(io, l.waitedUs);
	if (awake) {
		l.rcBefore = io.rd(io.ctx, RC_CONTROL);
		for (int i = 0; i < 3 && !l.ctx; i++) {
			l.ctx = io.rd(io.ctx, RC6_CTX_INFO);
			if (!l.ctx) io.delayUs(io.ctx, 20);
		}
	}
	Verdict v = !awake ? Unverified : (l.ctx ? FalseAlarm : Real);
	if (v != FalseAlarm) {
		// The two writes of Apple's secureDisableRC6. Its flag is left alone, so Apple's wake path can switch RC6 on again.
		io.wr(io.ctx, RC_CONTROL, 0);
		io.wr(io.ctx, RC_STATE, 0);
		s.blocked = 1;
	}
	if (awake) release(io);

	l.verdict = v;
	s.seq++;
	s.alarms++;
	if (v == FalseAlarm) s.falseAlarms++; else if (v == Real) s.real++; else s.unverified++;
	s.last = l;
	s.seq++;
	return v;
}

// enableRenderStandbyFlow and updateRenderStandbyFlow: true = pass the call on to Apple.
inline bool mayEnable(State &s) {
	if (!s.blocked) return true;
	s.skipped++;
	return false;
}

// initPMRegisters runs at the driver's start and at every wake, when the chip has been through a power cycle (which is what
// clears the fault, says Linux). Call this before passing the call on.
inline void onInit(State &s, const Io &io) {
	s.blocked = 0;
	s.inits++;
	s.lastInitMs = io.nowMs(io.ctx);
}

}
