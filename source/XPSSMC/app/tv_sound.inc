/* tv_sound.inc (tv2): the volume of a TV or monitor that takes no volume command: the laptop turns down the sound it
   sends there. macOS 14.2+ (Core Audio process taps). Included by mon_ddc.inc; everything newer is looked up at run time.
   - A tap on the TV's own output only: AirPods, headphones and speakers are never touched.
   - The tap mutes what the apps send there (CATapMuted); while something plays, tvRender puts it back, scaled. Muted
     (level 0) needs the tap alone. At 100 %, or with nothing playing, nothing runs here.
   - tvDown() gives the normal sound back; so does the end of this process (the tap is private to it).
   - Permission: "System Audio Recording". Needs NSAudioCaptureUsageDescription in Info.plist (asking without it ends the
     program, so it is checked). Asked only after the user moved the control.
   All calls to coreaudiod and tccd, lookups too, happen on gTvQ, one after another. The main thread uses what the last
   look found (gTvFound) and never waits for them. */
#if defined(__LP64__)
extern int getpid(void);
typedef struct { uint32_t sel, scope, el; } TvAddr;
typedef struct { uint32_t ch, bytes; float *data; } TvBuf;
typedef struct { uint32_t n; TvBuf b[1]; } TvList;
typedef struct { double rate; uint32_t id, flags, bpp, fpp, bpf, ch, bits, pad; } TvFmt;
typedef int (*TvIO)(uint32_t dev, const void *now, const TvList *in, const void *inT, TvList *out, const void *outT, void *ctx);
typedef int (*TvEvt)(uint32_t obj, uint32_t n, const TvAddr *a, void *ctx);
static struct {
	int (*get)(uint32_t, const TvAddr *, uint32_t, const void *, uint32_t *, void *);
	int (*size)(uint32_t, const TvAddr *, uint32_t, const void *, uint32_t *);
	int (*listen)(uint32_t, const TvAddr *, TvEvt, void *);
	int (*unlisten)(uint32_t, const TvAddr *, TvEvt, void *);
	int (*tapNew)(id, uint32_t *);
	int (*tapFree)(uint32_t);
	int (*aggNew)(CFDictionaryRef, uint32_t *);
	int (*aggFree)(uint32_t);
	int (*ioNew)(uint32_t, TvIO, void *, void **);
	int (*ioFree)(uint32_t, void *);
	int (*start)(uint32_t, void *);
	int (*stop)(uint32_t, void *);
	void *(*queue)(const char *, void *);
	void (*async)(void *, void *, void (*)(void *));
	void (*after)(uint64_t, void *, void *, void (*)(void *));
	uint64_t (*when)(uint64_t, int64_t);
	int (*tccGet)(CFStringRef, CFDictionaryRef);
	void (*tccAsk)(CFStringRef, CFDictionaryRef, void *);
	const void *(*bundle)(void), *(*info)(const void *, CFStringRef);
	CFTypeRef (*arr)(const void *, const void **, long, const void *);
	CFMutableDictionaryRef (*dict)(const void *, long, const void *, const void *);
	void (*put)(CFMutableDictionaryRef, const void *, const void *);
	void *mainq, *blk;
	const void *acb, *kcb, *vcb;
} Tv;
static void *gTvQ;
static void ddcTvMain(void *x);                    /* mon_ddc.inc: which screen, which level (main thread) */
/* gTvQ only */
static uint32_t gTvDev, gTvTap, gTvAgg;
static void *gTvProc;
static int gTvPct = 100, gTvOn, gTvArmed;
static unsigned gTvSeen;
static int gTvEars;                                /* the two system listeners are in */
/* shared with the audio thread */
static volatile float gTvGain;
static volatile unsigned gTvCalls;
static float gTvNow;                               /* the audio thread's, except while it is stopped */
static uint32_t gTvBad;                            /* a device where this failed: normal sound, no control */

#define TV_GLOB 0x676C6F62u /* 'glob' */
#define TV_OUT 0x6F757470u /* 'outp' */
static int tvGet(uint32_t o, uint32_t sel, uint32_t scope, void *p, uint32_t n) {
	TvAddr a = {sel, scope, 0};
	uint32_t got = n;
	return Tv.get(o, &a, 0, 0, &got, p) == 0 && got == n ? 0 : -1;
}
static uint32_t tvU32(uint32_t o, uint32_t sel, uint32_t scope) {
	uint32_t v = 0;
	return tvGet(o, sel, scope, &v, 4) == 0 ? v : 0;
}
static int tvIds(uint32_t o, uint32_t sel, uint32_t scope, uint32_t *v, int max) {
	TvAddr a = {sel, scope, 0};
	uint32_t n = (uint32_t)max * 4, need = 0;
	if (Tv.size(o, &a, 0, 0, &need) != 0) return 0;
	return Tv.get(o, &a, 0, 0, &n, v) == 0 ? (int)(n / 4) : 0;   /* a longer list is cut at max */
}

/* ---- the audio thread: no locks, no allocation, no calls out ---- */
static int tvChans(const TvList *l, float **p, int *step, unsigned *frames) {
	int n = 0;
	for (uint32_t i = 0; i < l->n; i++) {
		const TvBuf *b = &l->b[i];
		if (!b->ch || !b->data) continue;
		unsigned f = b->bytes / (4 * b->ch);
		if (f < *frames) *frames = f;
		for (uint32_t c = 0; c < b->ch && n < 16; c++, n++) { p[n] = b->data + c; step[n] = (int)b->ch; }
	}
	return n;
}
static int tvRender(uint32_t dev, const void *now, const TvList *in, const void *inT, TvList *out, const void *outT, void *ctx) {
	float *ip[16], *op[16], g = gTvNow, to = gTvGain;
	int is[16], os[16];
	unsigned f = ~0u, outF = ~0u;
	int no = tvChans(out, op, os, &outF), ni = in ? tvChans(in, ip, is, &f) : 0;
	gTvCalls++;
	if (!no) return 0;
	if (!ni || f > outF) f = ni ? outF : 0;
	float d = f ? (to - g) / (float)f : 0;     /* one buffer from the old level to the new: no click */
	for (int c = 0; c < no; c++) {
		float v = g;
		for (unsigned k = 0; k < outF; k++) {
			if (c < ni && k < f) { v += d; op[c][k * (unsigned)os[c]] = ip[c][k * (unsigned)is[c]] * v; }
			else op[c][k * (unsigned)os[c]] = 0;
		}
	}
	if (f) gTvNow = to;
	return 0;
}

/* ---- gTvQ ---- */
static void tvLook(void *x);
static void tvRun(void *x);
static void tvUp(uint32_t dev);
static void tvDown(void);
static void tvRate(void *x) { uint32_t d = gTvDev; if (d) { tvDown(); tvUp(d); tvRun(0); } }
static int tvEvt(uint32_t obj, uint32_t n, const TvAddr *a, void *ctx) {   /* a Core Audio thread */
	int run = 0, rate = 0;
	for (uint32_t i = 0; i < n; i++) {
		if (a[i].sel == 0x676F6E65u) run = 1;      /* 'gone': the output runs or stopped */
		if (a[i].sel == 0x6E737274u) rate = 1;     /* 'nsrt' */
	}
	if (rate) Tv.async(gTvQ, 0, tvRate);
	else if (run) Tv.async(gTvQ, 0, tvRun);
	return 0;
}
static int tvEvtSys(uint32_t obj, uint32_t n, const TvAddr *a, void *ctx) {   /* another output, or devices came or went */
	Tv.async(Tv.mainq, 0, tvLook);
	return 0;
}
static const TvAddr kTvDevA[2] = {{0x676F6E65u, TV_GLOB, 0}, {0x6E737274u, TV_GLOB, 0}};
static void tvDown(void) {
	if (gTvProc) for (int i = 0; i < 2; i++) Tv.unlisten(gTvDev, &kTvDevA[i], tvEvt, 0);
	if (gTvOn) Tv.stop(gTvAgg, gTvProc);
	if (gTvProc) Tv.ioFree(gTvAgg, gTvProc);
	if (gTvAgg) Tv.aggFree(gTvAgg);
	if (gTvTap) Tv.tapFree(gTvTap);
	gTvProc = 0;
	gTvDev = gTvAgg = gTvTap = 0;
	gTvOn = 0;
}
static void tvFail(const char *what, int r) {
	syslog(LOGN, "TV sound: %s failed (%d): normal sound", what, r);
	gTvBad = gTvDev;
	tvDown();
	Tv.async(Tv.mainq, 0, tvLook);
}
static CFStringRef tvStr(const char *s) { return CFStringCreateWithCString(0, s, kCFStringEncodingUTF8); }
static void tvPut(CFMutableDictionaryRef d, const char *k, CFTypeRef v) {   /* takes over v */
	CFStringRef ks = tvStr(k);
	if (ks && v) Tv.put(d, ks, v);
	if (ks) CFRelease(ks);
	if (v) CFRelease(v);
}
static CFTypeRef tvNum(int v) { return CFNumberCreate(0, kCFNumberSInt32Type, &v); }
static CFMutableDictionaryRef tvDict(void) {
	return Tv.dict(0, 0, Tv.kcb, Tv.vcb);
}
static CFTypeRef tvOne(CFTypeRef v) {              /* an array of one; takes over v */
	CFTypeRef a = Tv.arr(0, (const void **)&v, 1, Tv.acb);
	CFRelease(v);
	return a;
}
static int tvFloat(const TvFmt *f) { return f->id == 0x6C70636Du && (f->flags & 1) && f->bits == 32; }   /* 'lpcm' */
static void tvUp(uint32_t dev) {
	int pid = getpid(), r;
	uint32_t me = 0, n = 4;
	TvAddr a = {0x69643270u, TV_GLOB, 0};          /* 'id2p': this program, left out of the tap (it plays the result) */
	gTvDev = dev;
	if ((r = Tv.get(1, &a, 4, &pid, &n, &me)) != 0 || !me) { tvFail("own process", r); return; }
	CFStringRef uid = 0, tapUid = 0;
	TvFmt tf, of;
	memset(&tf, 0, sizeof tf);
	memset(&of, 0, sizeof of);
	if (tvGet(dev, 0x75696420u, TV_GLOB, &uid, sizeof uid) != 0 || !uid) { tvFail("device id", 0); return; }
	CFTypeRef arr = tvOne(tvNum((int)me));
	id td = C("CATapDescription");
	td = td ? m0(td, "alloc") : 0;
	if (td) td = ((id (*)(id, SEL, id, id, long))objc_msgSend)(td, S("initExcludingProcesses:andDeviceUID:withStream:"), (id)arr, (id)uid, 0);
	if (td) {
		mLong(td, "setMuteBehavior:", 1);          /* CATapMuted */
		mBool(td, "setPrivate:", 1);
	}
	r = td ? Tv.tapNew(td, &gTvTap) : -1;
	if (td) m0(td, "release");
	CFRelease(arr);
	if (r != 0 || !gTvTap) { gTvTap = 0; CFRelease(uid); tvFail("tap", r); return; }
	if (tvGet(gTvTap, 0x74666D74u, TV_GLOB, &tf, sizeof tf) != 0 || tvGet(dev, 0x73666D74u, TV_OUT, &of, sizeof of) != 0 ||
	    !tvFloat(&tf) || !tvFloat(&of) || tvGet(gTvTap, 0x74756964u, TV_GLOB, &tapUid, sizeof tapUid) != 0 || !tapUid) {
		CFRelease(uid);
		tvFail("format", (int)of.ch);
		return;
	}
	char nm[64];
	snprintf(nm, sizeof nm, "tv-sound-%d-%u", pid, gTvTap);
	CFMutableDictionaryRef d = tvDict(), sub = tvDict(), tap = tvDict();
	CFRetain(uid);
	tvPut(sub, "uid", uid);
	tvPut(tap, "uid", tapUid);
	tvPut(tap, "drift", tvNum(1));
	tvPut(d, "name", tvStr("TV sound"));
	tvPut(d, "uid", tvStr(nm));
	tvPut(d, "private", tvNum(1));
	tvPut(d, "stacked", tvNum(0));
	tvPut(d, "tapautostart", tvNum(1));
	tvPut(d, "master", uid);
	tvPut(d, "subdevices", tvOne(sub));
	tvPut(d, "taps", tvOne(tap));
	r = Tv.aggNew(d, &gTvAgg);
	CFRelease(d);
	if (r != 0 || !gTvAgg) { gTvAgg = 0; tvFail("aggregate", r); return; }
	if ((r = Tv.ioNew(gTvAgg, tvRender, 0, &gTvProc)) != 0 || !gTvProc) { gTvProc = 0; tvFail("callback", r); return; }
	for (int i = 0; i < 2; i++) Tv.listen(dev, &kTvDevA[i], tvEvt, 0);
	syslog(LOGN, "TV sound: on, %u channels, %d Hz", of.ch, (int)of.rate);
}
static int tvOthers(void) {                        /* another program plays to this output */
	uint32_t p[256], d[16], me = 0, n = 4;
	int pid = getpid(), np = tvIds(1, 0x70727323u, TV_GLOB, p, 256);
	TvAddr a = {0x69643270u, TV_GLOB, 0};
	Tv.get(1, &a, 4, &pid, &n, &me);
	for (int i = 0; i < np; i++) {
		if (p[i] == me || !tvU32(p[i], 0x7069726Fu, TV_GLOB)) continue;   /* 'piro' */
		int nd = tvIds(p[i], 0x70647623u, TV_OUT, d, 16);                 /* 'pdv#' */
		for (int k = 0; k < nd; k++) if (d[k] == gTvDev) return 1;
	}
	return 0;
}
static void tvAgain(void *x) { gTvArmed = 0; tvRun(0); }
/* runs when the output starts or stops, when the level changes, and every 3 s only while sound goes through here (our own
   part keeps the output running, so nothing else says that the others have stopped) */
static void tvRun(void *x) {
	if (!gTvDev) return;
	int need = gTvPct > 0 && tvOthers();
	if (need && gTvOn && !gTvArmed) {              /* 3 s later: does it still turn? */
		if (gTvCalls == gTvSeen) { tvFail("playing", 0); return; }
	} else if (need && !gTvOn) {
		gTvNow = gTvGain;
		int r = Tv.start(gTvAgg, gTvProc);
		if (r != 0) { tvFail("start", r); return; }
		gTvOn = 1;
	} else if (!need && gTvOn) {
		Tv.stop(gTvAgg, gTvProc);
		gTvOn = 0;
		if (gTvPct > 0 && tvOthers()) Tv.async(gTvQ, 0, tvRun);   /* one started in between */
	}
	if (gTvOn && !gTvArmed) {
		gTvArmed = 1;
		gTvSeen = gTvCalls;
		Tv.after(Tv.when(0, 3000000000ll), gTvQ, 0, tvAgain);
	}
}
static void tvApply(void *x) {
	uint32_t dev = (uint32_t)((uintptr_t)x >> 8);
	int pct = (int)((uintptr_t)x & 0xFF);
	if (dev == gTvBad) dev = 0;                    /* it failed here before the main thread heard of it */
	if (dev != gTvDev || pct >= 100) tvDown();
	if (!dev || pct >= 100) return;
	gTvGain = (float)pct / 100 * (float)pct / 100; /* the ear hears it about evenly */
	gTvPct = pct;
	if (!gTvDev) tvUp(dev);
	tvRun(0);
}

typedef struct { uint32_t dev; int ok; char name[128]; } TvFound;
static TvFound gTvNew;                             /* gTvQ's while gTvLooking, else the main thread's */
static void tvTake(void *x);
static void tvLookQ(void *x) {                     /* the permission, and the sound output if it is HDMI or DisplayPort */
	static const TvAddr sys[2] = {{0x644F7574u, TV_GLOB, 0}, {0x64657623u, TV_GLOB, 0}};   /* 'dOut', 'dev#' */
	if (!gTvEars) for (int i = 0; i < 2; i++) Tv.listen(1, &sys[i], tvEvtSys, 0);
	gTvEars = 1;
	memset(&gTvNew, 0, sizeof gTvNew);
	CFStringRef s = tvStr("kTCCServiceAudioCapture");
	int r = s ? Tv.tccGet(s, 0) : 1;               /* 0 allowed, 1 refused, 2 not asked */
	if (s) CFRelease(s);
	gTvNew.ok = r == 0 ? 1 : r == 2 ? 2 : 0;
	uint32_t dev = tvU32(1, 0x644F7574u, TV_GLOB), tr = dev ? tvU32(dev, 0x7472616Eu, TV_GLOB) : 0;
	if ((tr == 0x68646D69u || tr == 0x64707274u) && dev != gTvBad) {   /* 'hdmi', 'dprt' */
		uint32_t src = tvU32(dev, 0x73737263u, TV_OUT);    /* 'ssrc', its name 'lscn'; else the device's name 'lnam' */
		struct { void *in; uint32_t nin; void *out; uint32_t nout; } tl = {&src, 4, &s, sizeof s};
		s = 0;
		if (!src || tvGet(dev, 0x6C73636Eu, TV_OUT, &tl, sizeof tl) != 0 || !s)
			if (tvGet(dev, 0x6C6E616Du, TV_GLOB, &s, sizeof s) != 0) s = 0;
		if (s) { CFStringGetCString(s, gTvNew.name, sizeof gTvNew.name, kCFStringEncodingUTF8); CFRelease(s); }
		gTvNew.dev = dev;
	}
	Tv.async(Tv.mainq, 0, tvTake);
}

/* ---- main thread ---- */
static TvFound gTvFound;
static int gTvLooking, gTvMore;                    /* one look at a time; asked again meanwhile */
static void tvLook(void *x) {
	if (!gTvQ) return;
	if (gTvLooking) { gTvMore = 1; return; }
	gTvLooking = 1;
	Tv.async(gTvQ, 0, tvLookQ);
}
static void tvTake(void *x) {
	int same = gTvNew.dev == gTvFound.dev && gTvNew.ok == gTvFound.ok && !strcmp(gTvNew.name, gTvFound.name);
	gTvFound = gTvNew;
	gTvLooking = 0;
	if (gTvMore) { gTvMore = 0; tvLook(0); }
	if (!same) ddcTvMain(0);
}
#define TV_SYM(f, n) (*(void **)&(f) = dlsym((void *)-2, n))
/* 0 not possible here, refused or not looked yet (ddcTvMain is called again then), 1 allowed, 2 not asked yet */
static int tvOk(void) {
	static int ready;
	if (!ready) {
		ready = -1;
		CFStringRef k = tvStr("NSAudioCaptureUsageDescription");
		int said = k && TV_SYM(Tv.bundle, "CFBundleGetMainBundle") && TV_SYM(Tv.info, "CFBundleGetValueForInfoDictionaryKey") &&
			Tv.info(Tv.bundle(), k) != 0;
		if (k) CFRelease(k);
		if (!said || !C("CATapDescription") || !dlopen("/System/Library/PrivateFrameworks/TCC.framework/Versions/A/TCC", 1))
			return 0;
		int ok = TV_SYM(Tv.tapNew, "AudioHardwareCreateProcessTap") && TV_SYM(Tv.tapFree, "AudioHardwareDestroyProcessTap");
		ok = ok && TV_SYM(Tv.aggNew, "AudioHardwareCreateAggregateDevice") && TV_SYM(Tv.aggFree, "AudioHardwareDestroyAggregateDevice");
		ok = ok && TV_SYM(Tv.get, "AudioObjectGetPropertyData") && TV_SYM(Tv.size, "AudioObjectGetPropertyDataSize");
		ok = ok && TV_SYM(Tv.listen, "AudioObjectAddPropertyListener") && TV_SYM(Tv.unlisten, "AudioObjectRemovePropertyListener");
		ok = ok && TV_SYM(Tv.ioNew, "AudioDeviceCreateIOProcID") && TV_SYM(Tv.ioFree, "AudioDeviceDestroyIOProcID");
		ok = ok && TV_SYM(Tv.start, "AudioDeviceStart") && TV_SYM(Tv.stop, "AudioDeviceStop");
		ok = ok && TV_SYM(Tv.queue, "dispatch_queue_create") && TV_SYM(Tv.async, "dispatch_async_f");
		ok = ok && TV_SYM(Tv.after, "dispatch_after_f") && TV_SYM(Tv.when, "dispatch_time");
		ok = ok && TV_SYM(Tv.arr, "CFArrayCreate") && TV_SYM(Tv.acb, "kCFTypeArrayCallBacks");
		ok = ok && TV_SYM(Tv.dict, "CFDictionaryCreateMutable") && TV_SYM(Tv.put, "CFDictionarySetValue");
		ok = ok && TV_SYM(Tv.kcb, "kCFTypeDictionaryKeyCallBacks") && TV_SYM(Tv.vcb, "kCFTypeDictionaryValueCallBacks");
		ok = ok && TV_SYM(Tv.mainq, "_dispatch_main_q") && TV_SYM(Tv.blk, "_NSConcreteGlobalBlock");
		ok = ok && TV_SYM(Tv.tccGet, "TCCAccessPreflight") && TV_SYM(Tv.tccAsk, "TCCAccessRequest");
		if (!ok || !(gTvQ = Tv.queue("tv-sound", 0))) return 0;
		ready = 1;
		tvLook(0);
	}
	return ready > 0 ? gTvFound.ok : 0;
}
static int gTvAsking;                              /* one question, however long the slider is dragged */
static void tvAnswer(void *x) { gTvAsking = 0; tvLook(0); }
static void tvAsked(void *blk, unsigned char ok) { Tv.async(Tv.mainq, 0, tvAnswer); }
static void tvAskQ(void *x) {                      /* macOS's own question; a block built by hand, this file is plain C */
	static const struct { unsigned long reserved, size; } ds = {0, 32};
	static struct { void *isa; int flags, reserved; void *invoke; const void *desc; } b;
	b.isa = Tv.blk; b.flags = 1 << 28; b.invoke = (void *)tvAsked; b.desc = &ds;
	CFStringRef sv = tvStr("kTCCServiceAudioCapture");
	if (sv) { Tv.tccAsk(sv, 0, &b); CFRelease(sv); } else tvAsked(0, 0);
}
static void tvAsk(void) {
	if (gTvAsking || !gTvQ) return;
	gTvAsking = 1;
	Tv.async(gTvQ, 0, tvAskQ);
}
/* the sound output, as last seen, when it is this screen: with the screen's name (or it is the only screen) */
static uint32_t tvFind(const char *name, int lone) {
	return lone || (gTvFound.name[0] && !strcmp(gTvFound.name, name)) ? gTvFound.dev : 0;
}
static void tvSet(uint32_t dev, int pct) {         /* dev 0 or 100 %: the normal sound */
	static uintptr_t last = 100;
	uintptr_t v = (uintptr_t)dev << 8 | (unsigned)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
	if (!dev || pct >= 100) v = 100;
	if (v == last || !gTvQ) return;
	last = v;
	Tv.async(gTvQ, (void *)v, tvApply);
}
#else                                              /* 32-bit: 10.14 and older only */
static int tvOk(void) { return 0; }
static void tvAsk(void) {}
static void tvLook(void *x) {}
static uint32_t tvFind(const char *name, int lone) { return 0; }
static void tvSet(uint32_t dev, int pct) {}
#endif
