/* mon_touchlog.inc - tlg1 (23 Dec 2026): how touches on the touchscreen go, so touch targets can be tuned from real use
 * (owner, 23 Dec).
 * Included by mon_touch.inc. Each finished touch is one line in ~/Library/Logs/XPSSMC/touch.log (0600; at 512 KB
 * touch-2.log takes over and back, so the newest 512 KB or more stay). Collect Logs picks both up.
 *
 * Only records: it changes no event, no timing and no setting. It sees the touchscreen only: its input is mon_touch.inc's
 * own copy of the finger, plus the clicks the tap already matched to that finger. Trackpad and mouse are never recorded.
 * No timer of its own, and nothing runs while nobody touches the screen.
 *
 * Private by design. Never recorded: typed text, names, titles, window contents, which app, exact positions (only one of
 * nine areas of the panel, and distances to the control). Of a control only its kind (from the closed lists in tchKind)
 * and its size. Touches on an on-screen keyboard, the login window and password panels are left out altogether, and the
 * distance between two different controls is never written, so key presses can't be worked out from it.
 * Off: defaults write org.xpssmc.monitor TouchLog -int 0 (pane: Record touches). Read at each touch-down.
 */
#define TL_MAX (512 * 1024)
#define TL_GAP 2.5                                 /* s: a second try comes within this */
#define TL_DOUBLE 0.45                             /* s: the kext's double-click time: a double tap is not a second try */
#define TL_REACH 48.0                              /* pt: and lands within this */
static struct {
	int open, lifted, maxN, act, mapped, live, cw, ch, row, pick, got, far3, why, go, res, style;   /* tch12: row = 1 + the large buttons that came up dimmed; pick, got: see TL_ADD */
	double peak, goAt, liftAt, lag, x, y, ex, ey;
} gTl;                                             /* the touch being recorded (main thread) */
static struct { int valid, kind, moved; double x, y, liftAt; TchRect f; } gTlPrev;   /* the tap before it */
static struct { int n, tap, drag, hold, multi, miss, none, same, dead, snap; } gTlSum;
typedef struct { long t; char line[320]; } TlJob;

static int tlOpen(int which) {
	const char *h = getenv("HOME");
	char d[512], p[600];
	if (!h)
		return -1;
	snprintf(d, sizeof d, "%s/Library/Logs/XPSSMC", h);
	mkdir(d, 0755);
	snprintf(p, sizeof p, "%s/touch%s.log", d, which ? "-2" : "");
	return open(p, WL_WRONLY | WL_APPEND | WL_CREAT, 0600);
}
static void tlWrite(void *ctx) {                   /* on the touch queue */
	static int cur = -1;                           /* the file in use */
	TlJob *j = (TlJob *)ctx;
	int fd = -1;
	if (cur < 0) {                                 /* first line since launch: the one with room */
		cur = 0;
		fd = tlOpen(0);
		if (fd >= 0 && lseek(fd, 0, 2) >= TL_MAX) {
			close(fd);
			cur = 1;
			fd = tlOpen(1);
		}
	} else
		fd = tlOpen(cur);
	if (fd >= 0 && lseek(fd, 0, 2) >= TL_MAX) {    /* full: the other one starts again */
		close(fd);
		cur = !cur;
		fd = tlOpen(cur);
		if (fd >= 0)
			ftruncate(fd, 0);
	}
	if (fd >= 0) {
		struct wl_tm tm;
		char out[360];
		int n = 0;
		if (localtime_r(&j->t, &tm))               /* to the minute: enough to match it with a day's use */
			n = snprintf(out, sizeof out, "%04d-%02d-%02d %02d:%02d %s\n", tm.year + 1900, tm.mon + 1, tm.mday, tm.hour, tm.min, j->line);
		if (n > 0)
			write(fd, out, (size_t)(n < (int)sizeof out ? n : (int)sizeof out - 1));
		close(fd);
	}
	free(j);
}
static int tlI(double v) { return (int)(v < 0 ? v - .5 : v + .5); }   /* no "-0" */
static const char *tlKind(void) {
	return gTres.kind == 1 ? "control" : gTres.kind == 2 ? "content" : gTres.kind == 0 ? "gap" : "unknown";
}
static int tlSameRect(TchRect a, TchRect b) {
	double d[4] = {a.origin.x - b.origin.x, a.origin.y - b.origin.y, a.size.width - b.size.width, a.size.height - b.size.height};
	for (int i = 0; i < 4; i++)
		if (d[i] > 2 || d[i] < -2)
			return 0;
	return 1;
}
/* the touch is over (its click, if any, has come): write it. cut = the next touch began before the click was due */
static void tlFlush(int cut) {
	if (!gTl.open)
		return;
	static double last;                            /* the lift of the touch before this one, whatever it was */
	double lastLift = last;
	gTl.open = 0;
	last = gTl.lifted ? gTl.liftAt : CFAbsoluteTimeGetCurrent();
	int have = gTres.seen && gTres.gen == gT.gen;
	if (!gTl.mapped || (have && gTres.priv)) {     /* keyboard, password or login: nothing, and no second try from it */
		gTlPrev.valid = 0;
		return;
	}
	if (!have)                                     /* the app did not answer in time: it could be a keyboard */
		gTlPrev.valid = 0;
	double ms = (gTl.liftAt - gT.downAt) * 1000;
	const char *type = !gTl.lifted ? "lost" : gT.multi ? "multi" : gT.moved ? "drag" : ms >= 500 ? "hold" : "tap";
	int tap = gTl.lifted && !gT.multi && !gT.moved && ms < 500;
	int dead = tap && gTl.live && !gTl.act && !cut;   /* a tap that never became a click */
	char s[320];
	int n = 0;
	double fx = (gTl.x - gT.disp.origin.x) / gT.disp.size.width, fy = (gTl.y - gT.disp.origin.y) / gT.disp.size.height;
	double ex = fx < .5 ? gTl.x - gT.disp.origin.x : gT.disp.origin.x + gT.disp.size.width - gTl.x;
	double ey = fy < .5 ? gTl.y - gT.disp.origin.y : gT.disp.origin.y + gT.disp.size.height - gTl.y;
#define TL_ADD(...) do { if (n >= 0 && n < (int)sizeof s) n += snprintf(s + n, sizeof s - (size_t)n, __VA_ARGS__); } while (0)
	TL_ADD("v1 type=%s ms=%.0f fingers=%d contact=%dx%d move=%.0f", type, gTl.lifted ? ms : 0, gTl.maxN, gTl.cw, gTl.ch, gTl.peak);
	/* where on the panel: not for touches in quick succession (key pads), nor when it isn't known what was touched */
	if (have && gTres.kind >= 0 && gT.downAt - lastLift >= TL_GAP)
		TL_ADD(" area=%c%c edge=%s", fy < 1 / 3. ? 'T' : fy < 2 / 3. ? 'M' : 'B', fx < 1 / 3. ? 'L' : fx < 2 / 3. ? 'C' : 'R',
			ey < 36 ? (fy < .5 ? "top" : "bottom") : ex < 36 ? (fx < .5 ? "left" : "right") : "no");
	if (gT.moved && !gT.multi)                     /* scroll or drag? the wait before it moved, and which way it went */
		TL_ADD(" wait=%.0f dx=%d dy=%d", gTl.goAt ? (gTl.goAt - gT.downAt) * 1000 : 0, tlI(gTl.ex - gTl.x), tlI(gTl.ey - gTl.y));
	TL_ADD(" act=%s", !gTl.live ? "?" : gTl.act == 1 ? "click" : gTl.act == 2 ? "drag" : gTl.act == 3 ? "right" : gTl.act == 4 ? "scroll"
		: gTl.act == 5 ? "tile" : gTl.act == 6 ? "button" : gTl.act == 7 ? "stop" : gTl.act == 8 ? "lookup" : gTl.act == 9 ? "keyboard" : cut ? "cut" : "none");
	if (gTl.act)
		TL_ADD(" lag=%.0f", gTl.lag * 1000);
	if (gTl.row)                                   /* tch12: this touch brought the large buttons; 1 red, 2 yellow, 4 green were dimmed */
		TL_ADD(" dim=%d", gTl.row - 1);
	if (gTl.pick) {                                /* tch12: a tap on them: which one, and what came of it */
		static const char *const nm[] = {"red", "yellow", "green", "left", "right", "fill", "none"};
		static const char *const did[] = {"no", "done", "late", "covered", "soon"};
		TL_ADD(" pick=%s got=%s", nm[gTl.pick - 1], did[gTl.got]);
	}
	if (gTl.far3) {                                /* tch13: three fingers: how far the farthest went, and what kept a tap from working */
		static const char *const no[] = {"-", "moved", "long", "notext", "behind", "off"};
		TL_ADD(" far3=%d why=%s", gTl.far3 - 1, no[gTl.why]);
	}
	if (gTl.go) {                                  /* tch22: which gesture of ours ran, and what came of it: asked = no answer yet, or
	                                                  keys sent; other = the first way was refused, the second one used */
		static const char *const nm[] = {"dock", "menubar", "notifications", "controls", "spotlight", "close", "photos", "divider"};
		static const char *const did[] = {"asked", "done", "other"};
		TL_ADD(" go=%s went=%s", nm[gTl.go - 1], did[gTl.res]);
	}
	if (gTl.style) {                               /* tch23: an iPad-style app? its program file says so; or by name, by window; mac; unread = neither */
		static const char *const st[] = {"ipad", "named", "window", "mac", "unread"};
		TL_ADD(" style=%s", st[gTl.style - 1]);
	}
	if (have) {
		TL_ADD(" on=%s role=%s answer=%.0f", tlKind(), gTres.role, (gTres.at - gT.downAt) * 1000);
		if (gTres.near) {                          /* a control under or close to the finger; ox, oy = finger from its middle */
			TchRect f = gTres.nf;
			TL_ADD(" size=%.0fx%.0f", f.size.width, f.size.height);
			if (f.size.width <= 120)
				TL_ADD(" ox=%d", tlI(gTl.x - f.origin.x - f.size.width / 2));
			if (f.size.height <= 120)
				TL_ADD(" oy=%d", tlI(gTl.y - f.origin.y - f.size.height / 2));
			TL_ADD(" off=%.0f snap=%d", tchDist(gTl.x, gTl.y, f), gT.tapDone);
		}
	} else
		TL_ADD(" on=late");
	int hit = have && gTres.near && (gTres.kind == 1 || gT.tapDone);   /* this tap reached a control */
	const char *again = 0;
	if (tap && have && gTlPrev.valid) {
		double gap = gT.downAt - gTlPrev.liftAt, dx = gTl.x - gTlPrev.x, dy = gTl.y - gTlPrev.y;
		double dist = __builtin_sqrt(dx * dx + dy * dy);
		if (gap < TL_GAP) {
			if (hit && gTlPrev.kind == 1) {        /* two controls: no distance between them (private) */
				if (tlSameRect(gTres.nf, gTlPrev.f))
					again = gap < TL_DOUBLE ? "double" : "same";
				else if (dist <= TL_REACH)
					again = "other";
			} else if (hit) {                      /* the first try hit nothing: how far off was it? */
				double off = tchDist(gTlPrev.x, gTlPrev.y, gTres.nf);
				if (off > 0 && off <= TL_REACH) {
					again = "miss";
					TL_ADD(" mx=%d my=%d moff=%.0f", tlI(gTlPrev.x - gTres.nf.origin.x - gTres.nf.size.width / 2),
						tlI(gTlPrev.y - gTres.nf.origin.y - gTres.nf.size.height / 2), off);
				}
			} else if (gTlPrev.kind != 1 && dist <= TL_REACH && gap >= TL_DOUBLE)
				again = "nothing";                 /* tapping the same spot again, and still no control */
		}
		if (again)
			TL_ADD(" again=%s gap=%.1f", again, gap);
	}
	gTlPrev.valid = tap && have;
	gTlPrev.kind = hit ? 1 : 0;
	gTlPrev.x = gTl.x; gTlPrev.y = gTl.y;
	gTlPrev.liftAt = gTl.liftAt;
	gTlPrev.f = gTres.nf;

	gTlSum.n++;
	gTlSum.tap += tap;
	gTlSum.drag += type[0] == 'd'; gTlSum.hold += type[0] == 'h'; gTlSum.multi += type[0] == 'm';
	gTlSum.dead += dead;
	gTlSum.snap += tap && gT.tapDone;
	if (again) {
		gTlSum.miss += !strcmp(again, "miss"); gTlSum.same += !strcmp(again, "same"); gTlSum.none += !strcmp(again, "nothing");
	}
	if (gTlSum.n % 50 == 0)                        /* also in the system log, a line per 50 touches */
		syslog(LOGN, "XPSSMC: touch log: %d touches since launch: %d taps, %d drags, %d holds, %d with more fingers; "
			"%d moved onto a control, %d likely misses, %d repeats on one control, %d repeats on nothing, %d taps without a click",
			gTlSum.n, gTlSum.tap, gTlSum.drag, gTlSum.hold, gTlSum.multi, gTlSum.snap, gTlSum.miss, gTlSum.same, gTlSum.none, gTlSum.dead);
	TlJob *j = gTchQ ? (TlJob *)malloc(sizeof *j) : 0;
	if (!j)
		return;
	j->t = time(0);
	snprintf(j->line, sizeof j->line, "%s", s);
	dispatch_async_f(gTchQ, j, tlWrite);
	/* tch8: no click: a line of its own (collectors before it leave that out, not the touch itself) with what did reach the click
	   tap: moves, presses, those away from the finger, times too slow; and the seconds, to find it in the system log */
	if (!(tap && gTl.live && !gTl.act) && !gTchG.went)
		return;
	if (!(j = (TlJob *)malloc(sizeof *j)))
		return;
	j->t = time(0);
	snprintf(j->line, sizeof j->line, "v1 noclick moves=%d presses=%d far=%d slow=%d sec=%d row=%d%s", gTchG.moves, gTchG.press, gTchG.far,
		gTchG.slow, (int)(j->t % 60), gTchG.miss + gTchG.went, gTchG.went ? " guard=out" : "");
	dispatch_async_f(gTchQ, j, tlWrite);
}
static void tlDown(double x, double y) {           /* a finger landed (gT is set up) */
	memset(&gTl, 0, sizeof gTl);
	gT.tapDone = 0;
	if (!gT.log) {
		gTlPrev.valid = 0;
		return;
	}
	gTl.open = 1;
	gTl.x = gTl.ex = x; gTl.y = gTl.ey = y;
	gTl.maxN = 1;
}
static void tlMove(int n, double x, double y, int w, int h) {   /* each report, also the first */
	if (!gTl.open)
		return;
	double dx = x - gTl.x, dy = y - gTl.y, d = __builtin_sqrt(dx * dx + dy * dy);
	if (n > gTl.maxN) gTl.maxN = n;
	if (w > gTl.cw) gTl.cw = w;
	if (h > gTl.ch) gTl.ch = h;
	if (gT.multi)                                  /* the first finger may be a different one now */
		return;
	if (d > gTl.peak) gTl.peak = d;
	if (gT.moved && !gTl.goAt)
		gTl.goAt = CFAbsoluteTimeGetCurrent();
	gTl.ex = x; gTl.ey = y;
}
static void tlLift(void) {
	gTl.lifted = 1;
	gTl.liftAt = gT.liftAt;
}
static void tlAct(int a) {                         /* tch2: 4 scrolled, 5 window flicked, 6 large window buttons, 7 (tch9) stopped a glide, 8 and 9 (tch11) three-finger tap */
	if (gTl.open) {
		gTl.act = a;
		gTl.lag = CFAbsoluteTimeGetCurrent() - gT.downAt;
	}
}
static void tlGo(int gen, int go, int res) {       /* tch22 */
	if (gTl.open && gT.gen == gen) {
		gTl.res = res;
		gTl.go = go;
	}
}
static void tlStyle(int gen, int s) {              /* tch23 */
	if (gTl.open && gT.gen == gen)
		gTl.style = s;
}
static void tlEvent(int type) {                    /* a press the tap matched to the finger */
	if (!gTl.open || gTl.act)
		return;
	if (type == 1 && gT.down && !gT.moved)         /* the click of the touch before this one */
		return;
	gTl.act = type == 3 ? 3 : gT.moved ? 2 : 1;
	gTl.lag = CFAbsoluteTimeGetCurrent() - (gTl.act == 1 ? gT.liftAt : gT.downAt);
}
