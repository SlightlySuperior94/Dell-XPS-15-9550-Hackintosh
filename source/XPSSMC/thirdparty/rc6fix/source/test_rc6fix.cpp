// Host test of rc6fix.h on pretend registers. Build: g++ -std=gnu++17 -fsanitize=address,undefined -I../source test_rc6fix.cpp
#include "rc6fix.h"
#include <cstdio>
#include <cstdlib>
#include <map>
using namespace rc6;

struct Chip {
	bool ackWorks = true;		// the chip answers our wake request
	uint32_t ackDelayUs = 40;
	uint32_t heldByOthers = 0;	// request bits of other drivers (GT domain)
	uint32_t ctxInfo = 0x00a40001;	// what 0x8504 holds when the GT is awake
	uint32_t rcControl = 0x90040000, rcState = 0x00040000;
	uint32_t ours = 0; uint64_t us = 0, askedAt = 0; int writesRC = 0, lostWrites = 0;
	bool awake() const { return heldByOthers || (ours && ackWorks && us - askedAt >= ackDelayUs); }
};
static uint32_t rd(void *c, uint32_t reg) {
	auto &h = *static_cast<Chip *>(c);
	switch (reg) {
	case FW_ACK_GT: return h.heldByOthers | ((h.ours && h.ackWorks && h.us - h.askedAt >= h.ackDelayUs) ? OurBit : 0);
	case FW_ACK_RENDER: case FW_ACK_MEDIA: return h.heldByOthers;
	case RC6_CTX_INFO: return h.awake() ? h.ctxInfo : 0;		// a sleeping GT reads 0
	case RC_CONTROL: return h.awake() ? h.rcControl : 0;
	}
	std::printf("unexpected read %x\n", reg); std::exit(2);
}
static void wr(void *c, uint32_t reg, uint32_t v) {
	auto &h = *static_cast<Chip *>(c);
	if (reg == FW_REQ_GT) {
		if ((v >> 16) != OurBit) { std::printf("touched another requester's bit: %08x\n", v); std::exit(2); }
		bool was = h.ours; h.ours = v & OurBit;
		if (h.ours && !was) h.askedAt = h.us;
		return;
	}
	if (reg == RC_CONTROL || reg == RC_STATE) {
		if (!h.awake()) { h.lostWrites++; return; }
		(reg == RC_CONTROL ? h.rcControl : h.rcState) = v; h.writesRC++; return;
	}
	std::printf("unexpected write %x\n", reg); std::exit(2);
}
static void delayUs(void *c, uint32_t us) { static_cast<Chip *>(c)->us += us; }
static uint64_t nowMs(void *c) { return static_cast<Chip *>(c)->us / 1000; }
static int fails;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)

int main() {
	{	// 1. Apple read a sleeping GT (nobody held it awake): a false alarm, nothing changes.
		Chip h; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		onInit(s, io);
		CHECK(onAlarm(s, io) == FalseAlarm);
		CHECK(!s.blocked && h.rcControl == 0x90040000 && h.writesRC == 0 && !h.ours);
		CHECK(s.alarms == 1 && s.falseAlarms == 1 && s.last.ackGT == 0 && s.last.ctx == 0x00a40001 && s.last.waitedUs == 40);
		CHECK(mayEnable(s) && s.skipped == 0);
	}
	{	// 2. The context really is 0 with the GT awake: RC6 off like Apple, held until the next init, then free again.
		Chip h; h.ctxInfo = 0; h.heldByOthers = 0x0008; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		onInit(s, io);
		CHECK(onAlarm(s, io) == Real);
		CHECK(s.blocked && h.rcControl == 0 && h.rcState == 0 && h.writesRC == 2 && !h.ours);
		CHECK(s.last.ackGT == 0x0008 && s.last.rcBefore == 0x90040000 && s.real == 1);
		CHECK(!mayEnable(s) && !mayEnable(s) && s.skipped == 2);
		onInit(s, io);
		CHECK(!s.blocked && mayEnable(s) && s.inits == 2);
	}
	{	// 3. Awake through another driver's request and the context is fine: a false alarm.
		Chip h; h.heldByOthers = 0x0010; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		CHECK(onAlarm(s, io) == FalseAlarm && !s.blocked && h.writesRC == 0);
	}
	{	// 4. The chip never answers our request: unchecked, so do what Apple does, until the next init. Our bit is given back.
		Chip h; h.ackWorks = false; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		CHECK(onAlarm(s, io) == Unverified);
		CHECK(s.blocked && !h.ours && s.unverified == 1 && s.last.waitedUs == WakeLimitUs && h.lostWrites == 2);
		CHECK(h.us <= 2600);	// the busy wait stays short
	}
	{	// 5. A slow answer inside the limit still counts.
		Chip h; h.ackDelayUs = 1900; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		CHECK(onAlarm(s, io) == FalseAlarm && s.last.waitedUs == 1900);
	}
	{	// 6. Many alarms in a row: counters add up, the snapshot sequence ends even.
		Chip h; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		for (int i = 0; i < 1000; i++) { h.ctxInfo = (i % 10) ? 0x00a40001 : 0; if (!(i % 10)) h.heldByOthers = 2; else h.heldByOthers = 0; onAlarm(s, io); }
		CHECK(s.alarms == 1000 && s.falseAlarms == 900 && s.real == 100 && !(s.seq & 1) && !h.ours);
	}
	{	// 7. Time since the last init is what is reported.
		Chip h; State s {}; Io io {&h, rd, wr, delayUs, nowMs};
		h.us = 5000000; onInit(s, io); h.us += 12000000; onAlarm(s, io);
		CHECK(s.last.sinceInitMs == 12000);
	}
	std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
	return fails != 0;
}
