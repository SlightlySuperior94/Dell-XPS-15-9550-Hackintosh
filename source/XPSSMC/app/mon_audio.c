/* mon_audio.c - see mon_audio.h */
#include "mon_audio.h"

/* ---- CoreAudio HAL (CoreAudio.framework, AudioHardware.h; all 10.4+) ---- */
typedef struct { uint32_t sel, scope, el; } AOPA;
extern int AudioObjectGetPropertyData(uint32_t obj, const AOPA *a, uint32_t qsize, const void *q, uint32_t *size, void *out);
extern int AudioObjectSetPropertyData(uint32_t obj, const AOPA *a, uint32_t qsize, const void *q, uint32_t size, const void *in);
extern int AudioObjectGetPropertyDataSize(uint32_t obj, const AOPA *a, uint32_t qsize, const void *q, uint32_t *size);
extern Boolean AudioObjectHasProperty(uint32_t obj, const AOPA *a);
extern int AudioObjectIsPropertySettable(uint32_t obj, const AOPA *a, Boolean *settable);
extern kern_return_t IOServiceOpen(io_object_t service, uint32_t owningTask, uint32_t type, uint32_t *connect);
extern kern_return_t IOServiceClose(uint32_t connect);
extern kern_return_t IOConnectCallStructMethod(uint32_t connect, uint32_t selector, const void *in, size_t inCnt, void *out, size_t *outCnt);
extern kern_return_t IOConnectMapMemory(uint32_t connect, uint32_t type, uint32_t task, uint64_t *address, uint64_t *size, uint32_t options);
extern kern_return_t IOConnectUnmapMemory(uint32_t connect, uint32_t type, uint32_t task, uint64_t address);

#define FCC(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))
#define SC_GLOBAL FCC('g', 'l', 'o', 'b')
#define SC_IN     FCC('i', 'n', 'p', 't')
#define SC_OUT    FCC('o', 'u', 't', 'p')
#define SC_THRU   FCC('p', 't', 'r', 'u')
#define P_DEVICES FCC('d', 'e', 'v', '#')
#define P_DEF_OUT FCC('d', 'O', 'u', 't')
#define P_DEF_IN  FCC('d', 'I', 'n', ' ')
#define P_SYS_OUT FCC('s', 'O', 'u', 't')
#define P_NAME    FCC('l', 'n', 'a', 'm')
#define P_STREAMS FCC('s', 't', 'm', '#')
#define P_VOLUME  FCC('v', 'o', 'l', 'm')
#define P_VOL_DB  FCC('v', 'o', 'l', 'd')
#define P_MUTE    FCC('m', 'u', 't', 'e')
#define P_PAN     FCC('s', 'p', 'a', 'n')
#define P_STEREO  FCC('d', 'c', 'h', '2')
#define P_SOURCE  FCC('s', 's', 'r', 'c')
#define P_SOURCES FCC('s', 's', 'c', '#')
#define P_SRCNAME FCC('l', 's', 'c', 'n')
#define P_RATE    FCC('n', 's', 'r', 't')
#define P_RATES   FCC('n', 's', 'r', '#')
#define P_THRU    FCC('t', 'h', 'r', 'u')
#define SYS_OBJ 1u

static uint32_t scopeOf(int input) { return input ? SC_IN : SC_OUT; }
static int has(uint32_t o, uint32_t sel, uint32_t scope, uint32_t el) {
	AOPA a = {sel, scope, el};
	return o && AudioObjectHasProperty(o, &a);
}
static int settable(uint32_t o, uint32_t sel, uint32_t scope, uint32_t el) {
	AOPA a = {sel, scope, el};
	Boolean b = 0;
	return has(o, sel, scope, el) && AudioObjectIsPropertySettable(o, &a, &b) == 0 && b;
}
static int get(uint32_t o, uint32_t sel, uint32_t scope, uint32_t el, void *out, uint32_t size) {
	AOPA a = {sel, scope, el};
	uint32_t n = size;
	if (!has(o, sel, scope, el))
		return -1;
	return AudioObjectGetPropertyData(o, &a, 0, 0, &n, out) == 0 && n == size ? 0 : -1;
}
static int set(uint32_t o, uint32_t sel, uint32_t scope, uint32_t el, const void *in, uint32_t size) {
	AOPA a = {sel, scope, el};
	if (!has(o, sel, scope, el))
		return -1;
	return AudioObjectSetPropertyData(o, &a, 0, 0, size, in);
}
/* up to max 4-byte items of an array property; returns the count */
static int getList(uint32_t o, uint32_t sel, uint32_t scope, uint32_t *out, int max) {
	AOPA a = {sel, scope, 0};
	uint32_t size = 0;
	uint32_t buf[64];
	if (!has(o, sel, scope, 0) || AudioObjectGetPropertyDataSize(o, &a, 0, 0, &size) || size < 4)
		return 0;
	if (size > sizeof(buf))
		size = sizeof(buf);
	if (AudioObjectGetPropertyData(o, &a, 0, 0, &size, buf))
		return 0;
	int n = (int)(size / 4);
	if (n > max)
		n = max;
	for (int i = 0; i < n; i++)
		out[i] = buf[i];
	return n;
}
static void cfName(CFStringRef s, char *out, size_t n) {
	out[0] = 0;
	if (s) {
		if (CFGetTypeID(s) == CFStringGetTypeID())
			CFStringGetCString(s, out, (CFIndex)n, 0x08000100);
		CFRelease(s);
	}
}
static uint32_t defDev(int input) {
	uint32_t d = 0;
	return get(SYS_OBJ, input ? P_DEF_IN : P_DEF_OUT, SC_GLOBAL, 0, &d, 4) ? 0 : d;
}
/* the two channels a stereo pair uses (1, 2 unless the device says otherwise) */
static void stereo(uint32_t d, uint32_t scope, uint32_t ch[2]) {
	ch[0] = 1;
	ch[1] = 2;
	uint32_t v[2];
	if (get(d, P_STEREO, scope, 0, v, 8) == 0 && v[0] && v[1]) {
		ch[0] = v[0];
		ch[1] = v[1];
	}
}
static int pct(float f) { int p = (int)(f * 100.0f + 0.5f); return p < 0 ? 0 : p > 100 ? 100 : p; }

static void readSide(AudSide *s, int input) {
	uint32_t scope = scopeOf(input), all[32], d = defDev(input);
	memset(s, 0, sizeof(*s));
	s->cur = s->curSrc = -1;
	int n = getList(SYS_OBJ, P_DEVICES, SC_GLOBAL, all, 32);
	for (int i = 0; i < n && s->ndev < AUD_MAXDEV; i++) {
		AOPA a = {P_STREAMS, scope, 0};
		uint32_t size = 0;
		if (!has(all[i], P_STREAMS, scope, 0) || AudioObjectGetPropertyDataSize(all[i], &a, 0, 0, &size) || size < 4)
			continue;
		CFStringRef nm = 0;
		get(all[i], P_NAME, SC_GLOBAL, 0, &nm, sizeof(nm));
		cfName(nm, s->devName[s->ndev], sizeof(s->devName[0]));
		if (!s->devName[s->ndev][0])
			snprintf(s->devName[s->ndev], sizeof(s->devName[0]), "Device %u", (unsigned)all[i]);
		if (all[i] == d)
			s->cur = s->ndev;
		s->dev[s->ndev++] = all[i];
	}
	if (!d || s->cur < 0)
		return;
	/* ports / sources */
	uint32_t cs = 0;
	s->nsrc = getList(d, P_SOURCES, scope, s->src, AUD_MAXSRC);
	int haveCur = get(d, P_SOURCE, scope, 0, &cs, 4) == 0;
	s->srcSettable = s->nsrc > 1 && settable(d, P_SOURCE, scope, 0);
	for (int i = 0; i < s->nsrc; i++) {
		struct { void *in; uint32_t inSize; void *out; uint32_t outSize; } tr;
		CFStringRef nm = 0;
		AOPA a = {P_SRCNAME, scope, 0};
		uint32_t size = sizeof(tr);
		tr.in = &s->src[i];
		tr.inSize = 4;
		tr.out = &nm;
		tr.outSize = sizeof(nm);
		if (has(d, P_SRCNAME, scope, 0))
			AudioObjectGetPropertyData(d, &a, 0, 0, &size, &tr);
		cfName(nm, s->srcName[i], sizeof(s->srcName[0]));
		if (!s->srcName[i][0]) {
			uint32_t c = s->src[i];
			snprintf(s->srcName[i], sizeof(s->srcName[0]), "%c%c%c%c", (int)(c >> 24 & 0x7f), (int)(c >> 16 & 0x7f), (int)(c >> 8 & 0x7f), (int)(c & 0x7f));
		}
		if (haveCur && s->src[i] == cs)
			s->curSrc = i;
	}
	/* volume, balance, mute */
	uint32_t ch[2];
	float m = 0, l = 0, r = 0;
	stereo(d, scope, ch);
	int hm = get(d, P_VOLUME, scope, 0, &m, 4) == 0;
	int hl = get(d, P_VOLUME, scope, ch[0], &l, 4) == 0, hr = get(d, P_VOLUME, scope, ch[1], &r, 4) == 0;
	s->channels = hl && hr ? 2 : hl ? 1 : 0;
	if (hm) {
		s->hasVol = 1;
		s->vol = pct(m);
		s->volSettable = settable(d, P_VOLUME, scope, 0);
	} else if (hl) {
		s->hasVol = 1;
		s->vol = pct(hr && r > l ? r : l);
		s->volSettable = settable(d, P_VOLUME, scope, ch[0]);
	}
	float db = 0;
	if (get(d, P_VOL_DB, scope, hm ? 0 : ch[0], &db, 4) == 0) {
		s->hasDb = 1;
		s->db = db;
	}
	float pan = 0.5f;
	if (get(d, P_PAN, scope, 0, &pan, 4) == 0) {
		s->hasBal = 1;
		s->bal = (int)((pan - 0.5f) * 200.0f + (pan >= 0.5f ? 0.5f : -0.5f));
	} else if (hl && hr && settable(d, P_VOLUME, scope, ch[0]) && settable(d, P_VOLUME, scope, ch[1])) {
		float top = l > r ? l : r;
		s->hasBal = 1;
		s->bal = top > 0.001f ? (int)((r - l) / top * 100.0f) : 0;
	}
	uint32_t mu = 0;
	if (get(d, P_MUTE, scope, 0, &mu, 4) == 0 || get(d, P_MUTE, scope, ch[0], &mu, 4) == 0) {
		s->hasMute = 1;
		s->mute = mu != 0;
	}
	/* sample rates (a range that is not a single rate offers the common ones inside it) */
	double cur = 0;
	if (get(d, P_RATE, SC_GLOBAL, 0, &cur, 8) == 0)
		s->curRate = (int)(cur + 0.5);
	{
		AOPA a = {P_RATES, SC_GLOBAL, 0};
		struct { double lo, hi; } rg[16];
		uint32_t size = sizeof(rg);
		static const int common[] = {44100, 48000, 88200, 96000, 176400, 192000};
		if (has(d, P_RATES, SC_GLOBAL, 0) && AudioObjectGetPropertyData(d, &a, 0, 0, &size, rg) == 0)
			for (uint32_t i = 0; i < size / sizeof(rg[0]); i++)
				for (int c = 0; c < 6; c++) {
					int dup = 0;
					if (common[c] < rg[i].lo - 0.5 || common[c] > rg[i].hi + 0.5)
						continue;
					for (int k = 0; k < s->nrate; k++)
						dup |= s->rate[k] == common[c];
					if (!dup && s->nrate < AUD_MAXRATE)
						s->rate[s->nrate++] = common[c];
				}
		for (int i = 1; i < s->nrate; i++)           /* ascending */
			for (int k = i; k > 0 && s->rate[k] < s->rate[k - 1]; k--) {
				int t = s->rate[k];
				s->rate[k] = s->rate[k - 1];
				s->rate[k - 1] = t;
			}
		s->rateSettable = s->nrate > 1 && settable(d, P_RATE, SC_GLOBAL, 0);
	}
	if (input) {
		uint32_t t = 0;
		if (get(d, P_THRU, SC_THRU, 0, &t, 4) == 0 || get(d, P_THRU, SC_IN, 0, &t, 4) == 0) {
			s->hasThru = 1;
			s->thru = t != 0;
		}
	}
}

static int classLoaded(const char *cls) {
	io_object_t o = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching(cls));
	if (o)
		IOObjectRelease(o);
	return o != 0;
}

void aud_read(AudState *s) {
	readSide(&s->out, 0);
	readSide(&s->in, 1);
	s->applehda = classLoaded("AppleHDADriver");
	s->voodoohda = classLoaded("VoodooHDADevice");
}

int aud_set_default(int input, uint32_t dev) {
	int r = set(SYS_OBJ, input ? P_DEF_IN : P_DEF_OUT, SC_GLOBAL, 0, &dev, 4);
	if (!input && r == 0)
		set(SYS_OBJ, P_SYS_OUT, SC_GLOBAL, 0, &dev, 4);   /* alerts follow, as in the Sound pane */
	return r;
}

int aud_set_source(int input, uint32_t src) {
	return set(defDev(input), P_SOURCE, scopeOf(input), 0, &src, 4);
}

/* per-channel devices: v = the louder channel, the other keeps its share (the balance) */
static int setPair(uint32_t d, uint32_t scope, float top, int bal) {
	uint32_t ch[2];
	stereo(d, scope, ch);
	float l = top, r = top;
	if (bal > 0)
		l = top * (float)(100 - bal) / 100.0f;
	if (bal < 0)
		r = top * (float)(100 + bal) / 100.0f;
	int a = set(d, P_VOLUME, scope, ch[0], &l, 4);
	int b = set(d, P_VOLUME, scope, ch[1], &r, 4);
	return a == 0 || b == 0 ? 0 : a;
}

int aud_set_volume(int input, int p) {
	uint32_t d = defDev(input), scope = scopeOf(input);
	float v = (float)(p < 0 ? 0 : p > 100 ? 100 : p) / 100.0f;
	if (!d)
		return -1;
	if (has(d, P_VOLUME, scope, 0))
		return set(d, P_VOLUME, scope, 0, &v, 4);
	AudSide s;
	readSide(&s, input);
	return setPair(d, scope, v, s.hasBal ? s.bal : 0);
}

int aud_set_balance(int input, int bal) {
	uint32_t d = defDev(input), scope = scopeOf(input);
	if (!d)
		return -1;
	bal = bal < -100 ? -100 : bal > 100 ? 100 : bal;
	if (has(d, P_PAN, scope, 0)) {
		float pan = 0.5f + (float)bal / 200.0f;
		return set(d, P_PAN, scope, 0, &pan, 4);
	}
	uint32_t ch[2];
	float l = 0, r = 0;
	stereo(d, scope, ch);
	if (get(d, P_VOLUME, scope, ch[0], &l, 4) || get(d, P_VOLUME, scope, ch[1], &r, 4))
		return -1;
	return setPair(d, scope, l > r ? l : r, bal);
}

int aud_set_mute(int input, int on) {
	uint32_t d = defDev(input), scope = scopeOf(input), v = on ? 1 : 0, ch[2];
	if (!d)
		return -1;
	if (has(d, P_MUTE, scope, 0))
		return set(d, P_MUTE, scope, 0, &v, 4);
	stereo(d, scope, ch);
	int a = set(d, P_MUTE, scope, ch[0], &v, 4);
	int b = set(d, P_MUTE, scope, ch[1], &v, 4);
	return a == 0 || b == 0 ? 0 : a;
}

int aud_set_rate(int input, int hz) {
	double r = (double)hz;
	return set(defDev(input), P_RATE, SC_GLOBAL, 0, &r, 8);
}

int aud_set_thru(int on) {
	uint32_t d = defDev(1), v = on ? 1 : 0;
	if (has(d, P_THRU, SC_THRU, 0))
		return set(d, P_THRU, SC_THRU, 0, &v, 4);
	return set(d, P_THRU, SC_IN, 0, &v, 4);
}

/* ---- VoodooHDA user client ---- */
#pragma pack(push, 1)
typedef struct { uint8_t mixId, value; char name[32]; uint8_t enabled, non[5]; } VhMix;                 /* 40 bytes */
typedef struct { char name[32]; VhMix mix[VH_MIX]; uint8_t numChannels, vectorize, useStereo, noiseLevel, stereoBase, empty[3]; } VhChan;   /* 1040 */
#pragma pack(pop)
typedef char vh_size_check[sizeof(VhChan) == 1040 ? 1 : -1];
#define VH_CHANNEL_NAMES 0x3000
#define VH_SET_MIXER 0x40
#define VH_SET_MATH 0x60

static uint32_t vhOpen(void) {
	io_object_t o = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("VoodooHDADevice"));
	uint32_t c = 0;
	if (!o)
		return 0;
	if (IOServiceOpen(o, mach_task_self_, 0, &c))
		c = 0;
	IOObjectRelease(o);
	return c;
}

void vh_read(VhState *s) {
	memset(s, 0, sizeof(*s));
	uint32_t c = vhOpen();
	if (!c)
		return;
	uint64_t addr = 0, size = 0;
	if (IOConnectMapMemory(c, VH_CHANNEL_NAMES, mach_task_self_, &addr, &size, 0x1 | 0x1000) == 0 && addr) {   /* anywhere, read-only */
		if (size >= sizeof(VhChan)) {
			const VhChan *ci = (const VhChan *)(uintptr_t)addr;
			int total = (int)(size / sizeof(VhChan));
			int n = ci[0].numChannels;
			if (n <= 0 || n > total)
				n = total;
			if (n > VH_MAXCH)
				n = VH_MAXCH;
			s->present = 1;
			s->nch = n;
			for (int i = 0; i < n; i++) {
				memcpy(s->chName[i], ci[i].name, 32);
				s->chName[i][32] = 0;
				for (int k = 0; k < VH_MIX; k++) {
					s->mix[i][k].id = ci[i].mix[k].mixId;
					s->mix[i][k].value = ci[i].mix[k].value > 100 ? 100 : ci[i].mix[k].value;
					s->mix[i][k].enabled = ci[i].mix[k].enabled != 0;
					memcpy(s->mix[i][k].name, ci[i].mix[k].name, 32);
					s->mix[i][k].name[32] = 0;
				}
				s->noise[i] = ci[i].noiseLevel & 15;
				s->base[i] = ci[i].stereoBase & 15;
				s->vectorize[i] = ci[i].vectorize != 0;
				s->stereo[i] = ci[i].useStereo != 0;
			}
		}
		IOConnectUnmapMemory(c, VH_CHANNEL_NAMES, mach_task_self_, addr);
	}
	IOServiceClose(c);
}

static int vhAction(uint8_t action, uint8_t ch, uint8_t dev, uint8_t val) {
	uint32_t c = vhOpen();
	if (!c)
		return -1;
	uint8_t in[4] = {action, ch, dev, val};
	uint32_t out = 0;
	size_t outSize = sizeof(out);
	int r = IOConnectCallStructMethod(c, 0, in, sizeof(in), &out, &outSize);
	IOServiceClose(c);
	return r;
}

int vh_set_mixer(int ch, int mixId, int value) {
	return vhAction(VH_SET_MIXER, (uint8_t)ch, (uint8_t)mixId, (uint8_t)(value < 0 ? 0 : value > 100 ? 100 : value));
}

int vh_set_math(int ch, int vectorize, int stereo, int noise, int base) {
	return vhAction(VH_SET_MATH, (uint8_t)ch, (uint8_t)((vectorize ? 1 : 0) | (stereo ? 2 : 0)), (uint8_t)((noise & 15) | ((base & 15) << 4)));
}

const char *vh_mixer_title(const char *oss) {
	static const char *const map[][2] = {
		{"vol", "Master"}, {"bass", "Bass"}, {"treble", "Treble"}, {"synth", "Synth"}, {"pcm", "PCM"}, {"speaker", "Speaker"},
		{"line", "Line in"}, {"mic", "Microphone"}, {"cd", "CD"}, {"mix", "Input mix"}, {"pcm2", "PCM 2"}, {"rec", "Recording"},
		{"igain", "Input gain"}, {"ogain", "Output gain"}, {"line1", "Line 1"}, {"line2", "Line 2"}, {"line3", "Line 3"},
		{"dig1", "Digital 1"}, {"dig2", "Digital 2"}, {"dig3", "Digital 3"}, {"phin", "Phone in"}, {"phout", "Phone out"},
		{"video", "Video"}, {"radio", "Radio"}, {"monitor", "Monitor"},
	};
	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (!strcmp(oss, map[i][0]))
			return map[i][1];
	return oss;
}

/* ---- the codec through AppleALC's verb client: read only (UI round 2: the subwoofer code is gone - the XPS 15 9550
   has no separate subwoofer; XPSSMC --codec-dump still lists every widget for Collect Logs) ---- */
extern kern_return_t IOConnectCallScalarMethod(uint32_t connect, uint32_t selector, const uint64_t *in, uint32_t inCnt,
	uint64_t *out, uint32_t *outCnt);
static uint32_t gAlc;                            /* connection, opened once */

static int alcOpen(void) {
	if (gAlc)
		return 1;
	io_object_t o = IOServiceGetMatchingService(0, (CFDictionaryRef)IOServiceMatching("ALCUserClientProvider"));
	if (!o)
		return 0;
	if (IOServiceOpen(o, mach_task_self_, 0, &gAlc))
		gAlc = 0;
	IOObjectRelease(o);
	return gAlc != 0;
}
/* verb: 12-bit (0x701, 0xF00 ...) with an 8-bit parameter, or 4-bit (0x2, 0x3, 0xA, 0xB) with a 16-bit one */
static int verb(int nid, int v, int param, uint32_t *resp) {
	uint64_t in[3] = {(uint64_t)nid, (uint64_t)v, (uint64_t)param}, out = 0;
	uint32_t n = 1;
	if (!alcOpen())
		return -1;
	if (IOConnectCallScalarMethod(gAlc, 0, in, 3, &out, &n)) {
		IOServiceClose(gAlc);                    /* AppleALC reloaded / the codec went away: open again next time */
		gAlc = 0;
		return -1;
	}
	if (resp)
		*resp = (uint32_t)out;
	return 0;
}
static uint32_t getv(int nid, int v, int param) {
	uint32_t r = 0;
	return verb(nid, v, param, &r) ? 0xFFFFFFFFu : r;
}
/* entry idx of a widget's connection list (short form: four 8-bit entries per response), 0 if none */
static int connEntry(int nid, int idx) {
	uint32_t len = getv(nid, 0xF00, 0x0E);
	if (len == 0xFFFFFFFFu || (len & 0x80) || idx >= (int)(len & 0x7F))
		return 0;
	uint32_t r = getv(nid, 0xF02, idx & ~3);
	return r == 0xFFFFFFFFu ? 0 : (int)((r >> (8 * (idx & 3))) & 0xFF);
}
/* 2.6: every widget of the codec through AppleALC's verb client, one line each (collect-boot-logs: audio.txt) */
extern int printf(const char *, ...);
int sub_codec_dump(void) {
	if (!alcOpen()) {
		printf("codec dump: AppleALC verb client (ALCUserClientProvider) not available\n");
		return 1;
	}
	uint32_t vid = getv(0, 0xF00, 0), rev = getv(0, 0xF00, 2), sub = getv(1, 0xF20, 0), cnt = getv(1, 0xF00, 4);
	printf("codec vendor %08x revision %08x subsystem %08x, function group 1 nodes: start 0x%02x count %u\n", vid, rev, sub,
		(cnt >> 16) & 0xFF, cnt & 0xFF);
	int start = (int)((cnt >> 16) & 0xFF), num = (int)(cnt & 0xFF);
	if (vid == 0xFFFFFFFFu || num <= 0 || num > 64)
		return 1;
	static const char *tn[16] = {"out", "in", "mixer", "selector", "pin", "power", "volume", "beep", "?", "?", "?", "?", "?", "?", "?", "vendor"};
	for (int nid = start; nid < start + num; nid++) {
		uint32_t caps = getv(nid, 0xF00, 9), len = getv(nid, 0xF00, 0x0E);
		int type = (int)((caps >> 20) & 0xF), nc = (len & 0x80) ? 0 : (int)(len & 0x7F);
		printf("nid 0x%02x %-8s caps %08x", nid, tn[type], caps);
		if (nc) {
			printf(" conn");
			for (int i = 0; i < nc && i < 12; i++)
				printf(" %02x", connEntry(nid, i));
			if (nc > 1)
				printf(" sel %u", getv(nid, 0xF01, 0) & 0xFF);
		}
		if (type == 4)
			printf(" | default %08x ctl %02x eapd %x pincap %08x", getv(nid, 0xF1C, 0), getv(nid, 0xF07, 0) & 0xFF,
				getv(nid, 0xF0C, 0) & 0xF, getv(nid, 0xF00, 0x0C));
		if (type == 0 || type == 1)
			printf(" | stream %02x format %04x power %x", getv(nid, 0xF06, 0) & 0xFF, getv(nid, 0xA, 0) & 0xFFFF, getv(nid, 0xF05, 0) & 0xFF);
		if (caps & 0x4)
			printf(" | out amp L %02x R %02x (caps %08x)", getv(nid, 0xB, 0xA000) & 0xFF, getv(nid, 0xB, 0x8000) & 0xFF, getv(nid, 0xF00, 0x12));
		if (caps & 0x2) {
			printf(" | in amp");
			for (int i = 0; i < (nc ? nc : 1) && i < 12; i++)
				printf(" %02x", getv(nid, 0xB, 0x2000 | i) & 0xFF);
		}
		printf("\n");
	}
	return 0;
}

int aud_out_running(void) {
	uint32_t d = defDev(0), r = 0;
	return d && get(d, FCC('g', 'o', 'n', 'e'), SC_GLOBAL, 0, &r, 4) == 0 && r != 0;
}
