// clang++ -std=c++17 -fsanitize=address,undefined -Wall -I../source test_tbwake.cpp && ./a.out [driver code file]
#include "tbwake.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tbw;
static int bad;
#define CHECK(x) do { if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
struct Hw { uint32_t t = 0, upAt = 0, dropAt = ~0u, backAt = ~0u; bool map = true, dead = false; uint32_t reads = 0; };
static bool rd(void *c, uint32_t *v) {
	auto h = (Hw *)c; h->reads++;
	if (!h->map) return false;
	bool up = h->t >= h->upAt && !(h->t >= h->dropAt && h->t < h->backAt);
	*v = h->dead ? 0xFFFFFFFF : up ? 0x800001a1 : 0x000001a0;
	return true;
}
static void sl(void *c, uint32_t ms) { ((Hw *)c)->t += ms; }
static State run(Link l, Hw &h, uint32_t ms = 1000) { State s; s.link = l; Io io {&h, rd, sl}; wait(s, io, ms); CHECK(s.link == Unknown); return s; }
int main(int n, char **a) {
	{ Hw h; auto s = run(Nothing, h); CHECK(h.t == 50 && s.why == FirmwareUp && s.shortened == 1 && s.waited == 50); }
	{ Hw h; h.upAt = 300; auto s = run(Nothing, h); CHECK(h.t == 350 && s.why == FirmwareUp && s.status == 0x800001a1); }
	{ Hw h; h.upAt = 100; h.dropAt = 120; h.backAt = 400; run(Nothing, h); CHECK(h.t == 450); }	// a flicker does not count
	{ Hw h; h.upAt = 5000; auto s = run(Nothing, h); CHECK(h.t == 1000 && s.why == Late && !s.shortened); }
	{ Hw h; h.dead = true; auto s = run(Nothing, h); CHECK(h.t == 1000 && s.why == Late); }
	{ Hw h; h.map = false; auto s = run(Nothing, h); CHECK(h.t == 1000 && s.why == NoChip); }
	{ Hw h; auto s = run(Something, h); CHECK(h.t == 1000 && s.why == Connected && !h.reads); }
	{ Hw h; auto s = run(Unknown, h); CHECK(h.t == 1000 && s.why == NotAsked && !h.reads); }
	{ Hw h; h.upAt = 5000; run(Nothing, h, 25); CHECK(h.t == 25); }
	{ State s; Hw h; Io io {&h, rd, sl}; s.link = Nothing; wait(s, io, 1000); h.t = 0; wait(s, io, 1000); CHECK(h.t == 1000 && s.waits == 2 && s.shortened == 1); }	// second wake without a sleep answer
	uint8_t w[] {0xBF, 0xE8, 3, 0, 0, 0xE8, 1, 2, 3, 4};
	std::vector<uint8_t> c(200, 0x90);
	CHECK(!findWait(c.data(), 200));
	std::copy(w, w + 10, c.begin() + 190); CHECK(findWait(c.data(), 200) == 190);
	CHECK(!findWait(c.data(), 199));
	std::copy(w, w + 10, c.begin() + 40); CHECK(!findWait(c.data(), 200));
	if (n > 1) {
		auto f = fopen(a[1], "rb"); std::vector<uint8_t> d(0x4000); d.resize(fread(d.data(), 1, d.size(), f)); fclose(f);
		CHECK(findWait(d.data(), d.size()) == 0x6fa); printf("driver code read: %zu bytes\n", d.size());
	}
	puts(bad ? "BAD" : "all ok"); return bad != 0;
}
