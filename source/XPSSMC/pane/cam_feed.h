/* cam_feed.h (c9, 23 Dec 2026; owner: the live camera picture inside the pane's own preview): 10.14 to 26.
   A pane runs inside System Preferences / System Settings (legacyLoader), which has no NSCameraUsageDescription, so it can
   never open the camera itself. Camera Preview.app (camhelper.c) is opened by Launch Services with --feed <socket>, asks
   macOS in its own name and sends small pictures over a Unix socket; the pane draws them into a layer.
     pane:   camFeedStart(helper app path, view, w, h, callback)   camFeedStop()   camFeedOn()      all on the main thread
             callback(state), main thread: CAMF_LIVE, CAMF_ASKING, or an end state (the feed has stopped by then)
     helper: #define CAM_FEED_SENDER, camFeedConnect / camFeedState / camFeedFrame
   Safety: the socket sits in a 0700 folder of its own; the helper talks only to System Preferences, System Settings or
   legacyLoader (by the other end's process), or any program could borrow its camera permission. The pane checks every size.
   Awake rule: the helper ends when the pane's end closes, so the camera is on only while the preview shows, 2 minutes at most.
   64-bit only (10.14 on has no 32-bit host). Before including, as the panes have them: id, SEL, the runtime calls, dlsym,
   CFDataCreate, CFRelease, CFStringCreateWithCString, CFAbsoluteTimeGetCurrent, pthread_*, popen, the usual C calls.
   No SDK headers. Implicit animation: setContents: fades over 0.25 s unless the layer's actions say otherwise (camfLayer). */
#ifndef CAM_FEED_H
#define CAM_FEED_H
enum { CAMF_LIVE = 1, CAMF_ASKING, CAMF_OFF, CAMF_LIMITED, CAMF_NONE, CAMF_FAILED, CAMF_PAUSED, CAMF_ENDED };
#define CAMF_MAGIC 0x43414D46u                     /* "CAMF" */
#define CAMF_MAXW 1280
#define CAMF_MAXH 1280
#define CAMF_SECONDS 120.0
typedef struct { unsigned magic, state, w, h; } CamfHdr;   /* CAMF_LIVE: w * h * 4 bytes of BGRA follow */

#ifndef CAMF_HOST_TEST
struct camf_un { unsigned char len, family; char path[104]; };
struct camf_poll { int fd; short events, revents; };
extern int socket(int, int, int), connect(int, const void *, unsigned), bind(int, const void *, unsigned), listen(int, int);
extern int accept(int, void *, unsigned *), shutdown(int, int), setsockopt(int, int, int, const void *, unsigned), getsockopt(int, int, int, void *, unsigned *);
extern int poll(struct camf_poll *, unsigned, int), fcntl(int, int, ...);
#ifndef CAM_FEED_SENDER
typedef void *camf_thread;
extern int pthread_create(camf_thread *, const void *, void *(*)(void *), void *), pthread_detach(camf_thread);
extern void *malloc(unsigned long), *calloc(unsigned long, unsigned long);
extern void free(void *);
extern char *mkdtemp(char *);
extern int usleep(unsigned), close(int);
extern long read(int, void *, unsigned long), write(int, const void *, unsigned long);
#endif
#define CAMF_UN(a) a.len = sizeof(a); a.family = 1
static int camfQuiet(int fd) {                     /* SO_NOSIGPIPE; fails once the other end is gone: then never write */
	int one = 1;
	return setsockopt(fd, 0xffff, 0x1022, &one, sizeof(one)) == 0;
}
#endif
static int camfAddr(struct camf_un *a, const char *p) {
	unsigned i = 0;
	__builtin_memset(a, 0, sizeof(*a));
	CAMF_UN((*a));
	for (; p[i]; i++) {
		if (i + 1 >= sizeof(a->path)) return 0;
		a->path[i] = p[i];
	}
	return i > 0;
}

#ifdef CAM_FEED_SENDER
/* ---- the helper's side ---- */
static int gCamfFd = -1, gCamfPid;
static volatile int gCamfReady, gCamfAck;          /* the pane took the last picture; Ack: since feedWatch looked last */
static int camfHostOk(const char *p) {             /* only Apple's own hosts of preference panes */
	if ((strncmp(p, "/System/", 8) || !strncmp(p, "/System/Volumes/", 16)) && strcmp(p, "/Applications/System Preferences.app/Contents/MacOS/System Preferences"))   /* 10.14 */
		return 0;
	const char *b = strrchr(p, '/') + 1;
	return !strcmp(b, "System Preferences") || !strcmp(b, "System Settings") || !strncmp(b, "legacyLoader", 12);
}
static int camfWrite(const void *p, unsigned long n) {
	const char *c = (const char *)p;
	while (n) {
		long k = write(gCamfFd, c, n);
		if (k <= 0) return 0;
		c += k, n -= (unsigned long)k;
	}
	return 1;
}
/* the process that used the other end last: before the pane took the connection that is only whoever listened, and a program
   could listen and then turn itself into System Preferences (exec keeps the pid), so it is asked again after every byte */
static int camfPeer(void) {
	int pid = 0;
	unsigned n = sizeof(pid);
	char who[4096] = "";
	int (*pp)(int, void *, unsigned) = (int (*)(int, void *, unsigned))dlsym((void *)-2, "proc_pidpath");
	if (!pp || getsockopt(gCamfFd, 0, 2 /* LOCAL_PEERPID */, &pid, &n) || pp(pid, who, sizeof(who)) <= 0 || !camfHostOk(who) ||
		(gCamfPid && pid != gCamfPid))
		return 0;
	gCamfPid = pid;
	return 1;
}
static void *camfAcks(void *u) {                   /* a byte per picture shown; the end: the preview is gone, so are we */
	char c;
	while (read(gCamfFd, &c, 1) == 1 && camfPeer())
		gCamfReady = gCamfAck = 1;
	_exit(0);
	return 0;
}
static int camFeedConnect(const char *path) {
	struct camf_un a;
	char c;
	if (!camfAddr(&a, path) || (gCamfFd = socket(1, 1, 0)) < 0 || connect(gCamfFd, &a, sizeof(a)) || !camfQuiet(gCamfFd) || !camfPeer())
		return 0;
	struct camf_poll p = {gCamfFd, 1, 0};          /* the pane's first byte, before anything touches the camera */
	if (poll(&p, 1, 10000) <= 0 || read(gCamfFd, &c, 1) != 1 || !camfPeer())
		return 0;
	gCamfReady = 1;
	return 1;
}
static void camFeedState(int st) {
	CamfHdr h = {CAMF_MAGIC, (unsigned)st, 0, 0};
	if (!camfWrite(&h, sizeof(h))) _exit(0);
}
/* one BGRA picture, mirrored like a mirror, every n-th pixel so it is at most 640 wide */
static void camFeedFrame(const unsigned char *px, unsigned long w, unsigned long h, unsigned long bpr) {
	static unsigned *out;
	static unsigned long cap;
	unsigned long s = (w + 639) / 640, ow, oh;
	if (!gCamfReady || !px || !w || !h) return;
	while (h / s > CAMF_MAXH) s++;
	ow = w / s, oh = h / s;
	if (ow * oh > cap) {
		free(out);
		out = (unsigned *)malloc(ow * oh * 4);
		cap = out ? ow * oh : 0;
		if (!out) return;
	}
	for (unsigned long y = 0; y < oh; y++) {
		const unsigned *r = (const unsigned *)(px + y * s * bpr);
		for (unsigned long x = 0; x < ow; x++)
			out[y * ow + (ow - 1 - x)] = r[x * s];
	}
	CamfHdr hd = {CAMF_MAGIC, CAMF_LIVE, (unsigned)ow, (unsigned)oh};
	gCamfReady = 0;
	if (!camfWrite(&hd, sizeof(hd)) || !camfWrite(out, ow * oh * 4)) _exit(0);
}
#else
/* ---- the pane's side ---- */
typedef void (*CamfCb)(int state);
#define CAMF_GET(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define CAMF_SET(x, v) __atomic_store_n(&(x), v, __ATOMIC_RELEASE)
typedef struct {
	int stop, refs, busy;                 /* busy: a picture waits for the main thread */
	int lfd;
	char dir[80], sock[100], app[1024];
	id pic;                                        /* the CALayer; main thread only */
	CamfCb cb;
	double t0;
	int live;
} CamFeed;
typedef struct { CamFeed *f; int state; unsigned w, h; unsigned char *px; } CamfMsg;
static CamFeed *gCamf;
#ifndef CAMF_HOST_TEST
static void camfMain(void (*fn)(void *), void *a) {
	static void (*q)(void *, void *, void (*)(void *));
	static void *mq;
	/* sym-ok(_dispatch_main_q): camFeedStart looked both up first */ /* sym-ok(dispatch_async_f): camFeedStart looked both up first */
	if (!q) {
		mq = dlsym((void *)-2, "_dispatch_main_q");
		q = (void (*)(void *, void *, void (*)(void *)))dlsym((void *)-2, "dispatch_async_f");
	}
	q(mq, a, fn);
}
/* CoreGraphics is loaded in every host of a pane; looked up, so that no build needs its stub */
static struct {
	void *(*prov)(CFDataRef);
	void (*provEnd)(void *);
	void *(*rgb)(void);
	void (*rgbEnd)(void *);
	void *(*make)(unsigned long, unsigned long, unsigned long, unsigned long, unsigned long, void *, unsigned, void *, const double *, _Bool, int);
	void (*end)(void *);
} gCamfCg;
static int camfCg(void) {
	*(void **)&gCamfCg.prov = dlsym((void *)-2, "CGDataProviderCreateWithCFData");
	*(void **)&gCamfCg.provEnd = dlsym((void *)-2, "CGDataProviderRelease");
	*(void **)&gCamfCg.rgb = dlsym((void *)-2, "CGColorSpaceCreateDeviceRGB");
	*(void **)&gCamfCg.rgbEnd = dlsym((void *)-2, "CGColorSpaceRelease");
	*(void **)&gCamfCg.make = dlsym((void *)-2, "CGImageCreate");
	*(void **)&gCamfCg.end = dlsym((void *)-2, "CGImageRelease");
	return gCamfCg.prov && gCamfCg.provEnd && gCamfCg.rgb && gCamfCg.rgbEnd && gCamfCg.make && gCamfCg.end;
}
static void camfDraw(CamFeed *f, CamfMsg *m) {
	CFDataRef d = CFDataCreate(0, m->px, (long)(m->w * 4ul * m->h));   /* a copy: the layer keeps it past this message */
	void *p = d ? gCamfCg.prov(d) : 0, *cs = gCamfCg.rgb();
	void *im = p && cs ? gCamfCg.make(m->w, m->h, 8, 32, m->w * 4ul, cs, 6u | 2u << 12 /* BGRX */, p, 0, 0, 0) : 0;
	if (im) ((void (*)(id, SEL, id))objc_msgSend)(f->pic, sel_registerName("setContents:"), (id)im);
	if (im) gCamfCg.end(im);
	if (cs) gCamfCg.rgbEnd(cs);
	if (p) gCamfCg.provEnd(p);
	if (d) CFRelease(d);
}
static id camfLayer(id view, double w, double h) {
	id L = objc_getClass("CALayer");
	if (!L || !view || !((signed char (*)(id, SEL, SEL))objc_msgSend)(view, sel_registerName("respondsToSelector:"), sel_registerName("setWantsLayer:")) ||
		!((signed char (*)(id, SEL, SEL))objc_msgSend)(view, sel_registerName("respondsToSelector:"), sel_registerName("layer"))) return 0;
	((void (*)(id, SEL, signed char))objc_msgSend)(view, sel_registerName("setWantsLayer:"), 1);
	id root = ((id (*)(id, SEL))objc_msgSend)(view, sel_registerName("layer"));
	id l = root ? ((id (*)(id, SEL))objc_msgSend)(((id (*)(id, SEL))objc_msgSend)(L, sel_registerName("layer")), sel_registerName("retain")) : 0;
	struct { double x, y, w, h; } r = {0, 0, w, h};
	if (!l) return 0;
	((void (*)(id, SEL, __typeof__(r)))objc_msgSend)(l, sel_registerName("setFrame:"), r);
	CFStringRef c = CFStringCreateWithCString(0, "contents", 0x08000100u);
	id none = ((id (*)(id, SEL))objc_msgSend)(objc_getClass("NSNull"), sel_registerName("null"));
	if (c) ((void (*)(id, SEL, id))objc_msgSend)(l, sel_registerName("setActions:"), ((id (*)(id, SEL, id, id))objc_msgSend)(
		objc_getClass("NSDictionary"), sel_registerName("dictionaryWithObject:forKey:"), none, (id)c));
	if (c) CFRelease(c);
	CFStringRef g = CFStringCreateWithCString(0, "resizeAspect", 0x08000100u);
	((void (*)(id, SEL, id))objc_msgSend)(l, sel_registerName("setContentsGravity:"), (id)g);
	if (g) CFRelease(g);
	((void (*)(id, SEL, id))objc_msgSend)(root, sel_registerName("addSublayer:"), l);
	return l;
}
static void camfUnlayer(id l) {
	((void (*)(id, SEL))objc_msgSend)(l, sel_registerName("removeFromSuperlayer"));
	((void (*)(id, SEL))objc_msgSend)(l, sel_registerName("release"));
}
#endif
static void camfOnly(int fd) { fcntl(fd, 2 /* F_SETFD */, 1 /* FD_CLOEXEC */); }   /* no command the host starts keeps the camera on */
static void camfDrop(CamFeed *f) {
	if (__sync_sub_and_fetch(&f->refs, 1) == 0) free(f);
}
static int camFeedOn(void) { return gCamf != 0; }
static void camFeedStop(void) {                    /* the thread sees stop within 0.25 s and closes; the helper then ends */
	CamFeed *f = gCamf;
	if (!f) return;
	gCamf = 0;
	CAMF_SET(f->stop, 1);
	if (f->pic) camfUnlayer(f->pic);
	f->pic = 0;
	camfDrop(f);
}
static void camfShow(void *a) {                    /* main thread */
	CamfMsg *m = (CamfMsg *)a;
	CamFeed *f = m->f;
	if (f == gCamf && !CAMF_GET(f->stop)) {
		CamfCb cb = f->cb;
		int st = m->state;
		if (st == CAMF_LIVE) {
			camfDraw(f, m);
			if (!f->live) f->live = 1, f->t0 = CFAbsoluteTimeGetCurrent();
			else if (CFAbsoluteTimeGetCurrent() - f->t0 > CAMF_SECONDS) st = CAMF_PAUSED;
			else st = 0;
		}
		if (st > CAMF_ASKING) camFeedStop();
		if (st) cb(st);
	}
	CAMF_SET(f->busy, 0);
	free(m->px);
	free(m);
	camfDrop(f);
}
static void camfPost(CamFeed *f, int st, unsigned w, unsigned h, unsigned char *px) {
	CamfMsg *m = (CamfMsg *)malloc(sizeof(*m));
	if (!m) { free(px); return; }
	m->f = f, m->state = st, m->w = w, m->h = h, m->px = px;
	__sync_add_and_fetch(&f->refs, 1);
	CAMF_SET(f->busy, 1);
	camfMain(camfShow, m);
}
static int camfWait(CamFeed *f, int fd, double limit) {    /* 1 readable, 0 stopped or timed out (limit 0: none) */
	for (double t = 0; !CAMF_GET(f->stop) && (limit == 0 || t < limit); t += 0.25) {
		struct camf_poll p = {fd, 1, 0};
		if (poll(&p, 1, 250) > 0) return 1;
	}
	return 0;
}
static int camfRead(CamFeed *f, int fd, void *p, unsigned long n) {
	char *c = (char *)p;
	while (n) {
		long k = camfWait(f, fd, 0) ? read(fd, c, n) : 0;
		if (k <= 0) return 0;
		c += k, n -= (unsigned long)k;
	}
	return 1;
}
/* Launch Services, or macOS would ask in the pane's host's name. Not waited for here: open may return only once the helper
   has registered, and the helper waits for our first byte. When open fails, the shell takes the socket's name away. */
static FILE *camfOpen(CamFeed *f) {
	char cmd[6400];
	const char *s[4] = {f->app, " --args --feed ", f->sock, f->sock};
	unsigned long k = (unsigned long)snprintf(cmd, sizeof(cmd), "/usr/bin/open -n -g ");
	for (int i = 0; i < 4; i++) {
		if (i == 3) k += (unsigned long)snprintf(cmd + k, sizeof(cmd) - k, " > /dev/null 2>&1 || /bin/rm -f ");
		if (i == 1) { k += (unsigned long)snprintf(cmd + k, sizeof(cmd) - k, "%s", s[1]); continue; }
		cmd[k++] = '\'';
		for (const char *p = s[i]; *p && k + 8 < sizeof(cmd); p++) {
			if (*p == '\'') k += (unsigned long)snprintf(cmd + k, sizeof(cmd) - k, "'\\''");
			else cmd[k++] = *p;
		}
		cmd[k++] = '\'', cmd[k] = 0;
	}
	return popen(cmd, "r");
}
static void *camfThread(void *a) {
	CamFeed *f = (CamFeed *)a;
	int fd = -1, end = CAMF_FAILED;
	FILE *o = camfOpen(f);
	for (int i = 0; o && fd < 0 && i < 80 && !CAMF_GET(f->stop) && !access(f->sock, 0); i++)   /* 20 s at most */
		if (camfWait(f, f->lfd, 0.25))
			fd = accept(f->lfd, 0, 0);
	close(f->lfd);
	unlink(f->sock);
	rmdir(f->dir);
	if (fd >= 0) {
		CamfHdr h;
		char ok = 1;
		int quiet = camfQuiet(fd);
		camfOnly(fd);
		end = CAMF_ENDED;
		while (quiet && write(fd, &ok, 1) == 1) {               /* ready for the next one */
			unsigned char *px = 0;
			do {
				if (!camfRead(f, fd, &h, sizeof(h)) || h.magic != CAMF_MAGIC || h.state < CAMF_LIVE || h.state >= CAMF_PAUSED) goto out;
				if (h.state > CAMF_ASKING) { end = (int)h.state; goto out; }
				if (h.state == CAMF_ASKING) camfPost(f, CAMF_ASKING, 0, 0, 0);
			} while (h.state != CAMF_LIVE);
			if (!h.w || !h.h || h.w > CAMF_MAXW || h.h > CAMF_MAXH || !(px = (unsigned char *)malloc(h.w * 4ul * h.h))) break;
			if (!camfRead(f, fd, px, h.w * 4ul * h.h)) { free(px); break; }
			camfPost(f, CAMF_LIVE, h.w, h.h, px);
			while (CAMF_GET(f->busy) && !CAMF_GET(f->stop)) usleep(5000);
			usleep(30000);                         /* every other picture of a 30 fps camera is plenty */
		}
out:
		shutdown(fd, 2);                               /* the helper ends even if a child of the host still holds a copy */
		close(fd);
	}
	if (!CAMF_GET(f->stop)) camfPost(f, end, 0, 0, 0);
	camfDrop(f);
	if (o) pclose(o);                              /* last: it may have to wait for open */
	return 0;
}
static int camFeedStart(const char *app, id view, double w, double h, CamfCb cb) {   /* 0: could not begin */
	struct camf_un a;
	camf_thread t;
	const char *td = getenv("TMPDIR");
	camFeedStop();
	if (access(app, 0) || !dlsym((void *)-2, "dispatch_async_f") || !dlsym((void *)-2, "_dispatch_main_q") || !camfCg()) return 0;
	CamFeed *f = (CamFeed *)calloc(1, sizeof(*f));
	if (!f) return 0;
	f->lfd = -1, f->refs = 2, f->cb = cb;           /* the thread's and gCamf's */
	if (!td || strlen(td) > sizeof(f->dir) - 20) td = "/tmp";
	snprintf(f->dir, sizeof(f->dir), "%s/aspcam.XXXXXX", td);
	snprintf(f->app, sizeof(f->app), "%s", app);
	if (!mkdtemp(f->dir)) { free(f); return 0; }
	snprintf(f->sock, sizeof(f->sock), "%s/s", f->dir);
	if ((f->lfd = socket(1, 1, 0)) >= 0) camfOnly(f->lfd);
	if (camfAddr(&a, f->sock) && f->lfd >= 0 && !bind(f->lfd, &a, sizeof(a)) && !listen(f->lfd, 1) &&
		(f->pic = camfLayer(view, w, h)) != 0) {
		gCamf = f;
		if (!pthread_create(&t, 0, camfThread, f)) {
			pthread_detach(t);
			return 1;
		}
		gCamf = 0;
	}
	if (f->pic) camfUnlayer(f->pic);
	if (f->lfd >= 0) close(f->lfd);
	unlink(f->sock);
	rmdir(f->dir);
	free(f);
	return 0;
}
#endif
#endif
