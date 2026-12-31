/* mon_cj.inc - xps-cj1 (10 Dec 2026): the menu bar app's side of the headphone jack helper (xps-combojack, a root
 * LaunchDaemon). The helper reads the jack; this does what a person expects from what it read, in their session:
 *   - a short on-screen display when headphones or a headset go in ("Headset", "Headphones") - pane switch "Show what
 *     is plugged in" (combojack.conf notice=1);
 *   - inline buttons: play / pause, next, previous, volume up / down. With the Accessibility "control your computer"
 *     permission already granted they are posted as the media keys (macOS shows its own volume display and the
 *     focused player gets them); without it, play / next / previous go through MediaRemote (what Control Centre's
 *     Now Playing uses) and volume through CoreAudio with XPSSMC's own display. Nothing here asks for a permission.
 * Events arrive as notify(3) "org.xpssmc.combojack.button" with state = sequence << 8 | event. No timers. */
extern uint32_t notify_register_mach_port(const char *name, uint32_t *notify_port, int flags, int *out_token);
extern uint32_t notify_get_state(int token, uint64_t *state64);
extern int notify_check(int token, int *check);
typedef struct { CFIndex version; void *info; const void *(*retain)(const void *); void (*release)(const void *);
	CFStringRef (*copyDescription)(const void *); } CjMachPortContext;
extern CFMachPortRef CFMachPortCreateWithPort(CFAllocatorRef a, uint32_t port, void (*cb)(CFMachPortRef, void *, CFIndex, void *),
	CjMachPortContext *ctx, unsigned char *shouldFree);
extern void CGEventPost(uint32_t tap, CGEventRef event);
static int gCjTok = -1;
static uint64_t gCjLast;

static int cjPostKey(int key) {                    /* NX_KEYTYPE_*: down and up, as the keyboard sends them */
	if (accHid(0) != 0)                  /* kIOHIDRequestTypePostEvent not granted: the other way */
		return 0;
	for (int up = 0; up < 2; up++) {
		NSPoint z = {0, 0};
		id ev = ((id (*)(id, SEL, unsigned long, NSPoint, unsigned long, double, long, id, short, long, long))objc_msgSend)(
			C("NSEvent"), S("otherEventWithType:location:modifierFlags:timestamp:windowNumber:context:subtype:data1:data2:"),
			14 /* NSEventTypeSystemDefined */, z, up ? 0xb00 : 0xa00, 0.0, 0, (id)0, 8, (long)key << 16 | (up ? 0xb : 0xa) << 8, -1);
		CGEventRef cg = ev ? (CGEventRef)m0(ev, "CGEvent") : 0;
		if (!cg)
			return 0;
		CGEventPost(0 /* kCGHIDEventTap */, cg);
	}
	return 1;
}
static int cjRemote(int cmd) {                     /* MRMediaRemoteSendCommand: 2 toggle play / pause, 4 next, 5 previous */
	static unsigned char (*send)(int, CFDictionaryRef);
	static int looked;
	if (!looked) {
		looked = 1;
		void *h = dlopen("/System/Library/PrivateFrameworks/MediaRemote.framework/MediaRemote", 1);
		send = h ? (unsigned char (*)(int, CFDictionaryRef))dlsym(h, "MRMediaRemoteSendCommand") : 0;   /* sym-ok: tested below */
	}
	return send ? send(cmd, 0) != 0 : 0;
}
static void cjVolume(int up) {
	AudState s;
	aud_read(&s);
	if (!s.out.hasVol || !s.out.volSettable)
		return;
	int v = s.out.vol + (up ? 6 : -6);              /* 1/16 of the range, as the volume keys step */
	v = v < 0 ? 0 : v > 100 ? 100 : v;
	aud_set_volume(0, v);
	if (s.out.mute && up)
		aud_set_mute(0, 0);
	osdShow(MON_ICON_RADIO, (v * 16 + 50) / 100, "Volume");
}
static void cjEvent(int ev) {
	static const int key[6] = {0, 16, 17, 18, 0, 1};   /* PLAY, NEXT, PREVIOUS, SOUND_UP, SOUND_DOWN */
	static const int cmd[4] = {0, 2, 4, 5};
	static const char *name[6] = {"", "Play / Pause", "Next", "Previous", "Volume up", "Volume down"};
	if (ev == 6 || ev == 7) {                      /* plugged in / out */
		char kind[24] = "", line[80];
		FILE *f = ev == 6 ? fopen("/Library/Application Support/XPSSMC/combojack.state", "r") : 0;
		if (f) {
			while (fgets(line, sizeof(line), f))
				if (!strncmp(line, "kind=", 5))
					sscanf(line + 5, "%23s", kind);
			fclose(f);
		}
		if (ev == 6)
			osdShow(MON_ICON_RADIO, -1, !strcmp(kind, "headset") ? "Headset" : "Headphones");
		syslog(LOGN, "XPSSMC: headphone jack: %s %s", ev == 6 ? "plugged in" : "unplugged", kind);
		return;
	}
	if (ev < 1 || ev > 5)
		return;
	int done = cjPostKey(ev == 4 ? 0 : ev == 5 ? 1 : key[ev]);
	if (!done && ev <= 3) {
		done = cjRemote(cmd[ev]);
		if (done)
			osdShow(MON_ICON_PLAY, -1, name[ev]);
	} else if (!done) {
		cjVolume(ev == 4);
		done = 1;
	}
	syslog(LOGN, "XPSSMC: headset button: %s (%s)", name[ev], done ? "done" : "no player answered");
}
static void cjPort(CFMachPortRef port, void *msg, CFIndex size, void *info) {
	uint64_t st = 0;
	if (gCjTok < 0 || notify_get_state(gCjTok, &st) != 0 || st == gCjLast)
		return;
	gCjLast = st;
	cjEvent((int)(st & 0xFF));
}
static void cjWatch(void) {
	uint32_t port = 0;
	if (gCjTok >= 0 || notify_register_mach_port("org.xpssmc.combojack.button", &port, 0, &gCjTok) != 0)
		return;
	notify_get_state(gCjTok, &gCjLast);           /* an event from before this launch is not done again */
	CFMachPortRef mp = CFMachPortCreateWithPort(0, port, cjPort, 0, 0);
	if (mp)
		CFRunLoopAddSource(CFRunLoopGetMain(), CFMachPortCreateRunLoopSource(0, mp, 0), kCFRunLoopCommonModes);
	syslog(LOGN, "XPSSMC: headphone jack helper events: %s", mp ? "listening" : "no port");
}
