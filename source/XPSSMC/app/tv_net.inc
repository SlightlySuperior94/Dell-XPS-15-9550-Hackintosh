/* tv_net.inc (tn3): volume and mute of a TV over the network, for TVs that take no volume command over the cable.
   LG webOS: its own remote-app protocol (SSAP, a WebSocket over TLS, port 3001; the TV asks its owner once).
   Google TV / Chromecast built-in: Google Cast's volume (TLS, port 8009; the TV itself asks nobody).
   - Nothing is sent to a TV, and no TV is looked for, before the owner asks for it in the pane (Displays > TV on Wi-Fi).
     After that a TV is contacted only when the menu or the pane shows its volume, or when the volume is changed.
   - Only addresses of the own network (10/8, 172.16/12, 192.168/16, 169.254/16). TVs sign their own certificates, so the
     line is encrypted, but who answers is not proven; what could be lost is the right to change that TV's volume.
   - All network work runs on gTnQ, one job at a time; the main thread never waits. A connection is closed 5 s after its last
     use and at sleep. No timer otherwise, no power assertion.
   - Everything not used elsewhere in this app is looked up at run time (SecureTransport 10.8+, dns_sd). macOS 15+ asks
     the owner about the local network (NSLocalNetworkUsageDescription, NSBonjourServices).
   Protocols checked against Connect SDK (LG), aiowebostv and pychromecast; no code taken from them. */
#include "tv_pref.h"
#if defined(__LP64__)
typedef struct { int kind; char id[2][72], host[16], name[64]; } TnTv;
typedef struct { int fd; short ev, rev; } TnPoll;
typedef struct { uint8_t len, fam; uint16_t port; uint32_t ip; char z[8]; } TnAddr;   /* sockaddr_in */
typedef void (*TnBrowseCb)(void *, uint32_t, uint32_t, int32_t, const char *, const char *, const char *, void *);
typedef void (*TnResCb)(void *, uint32_t, uint32_t, int32_t, const char *, const char *, uint16_t, uint16_t, const unsigned char *, void *);
typedef void (*TnAddrCb)(void *, uint32_t, uint32_t, int32_t, const char *, const TnAddr *, uint32_t, void *);
static struct {
	int (*socket)(int, int, int), (*connect)(int, const void *, uint32_t), (*fcntl)(int, int, ...);
	int (*poll)(TnPoll *, unsigned, int), (*close)(int);
	int (*setopt)(int, int, int, const void *, uint32_t), (*getopt)(int, int, int, void *, uint32_t *);
	long (*read)(int, void *, unsigned long), (*write)(int, const void *, unsigned long);
	long (*sendto)(int, const void *, unsigned long, int, const void *, uint32_t);
	int *(*err)(void);
	uint32_t (*rnd)(void);
	void (*after)(uint64_t, void *, void *, void (*)(void *));
	uint64_t (*when)(uint64_t, int64_t);
	void *(*sNew)(const void *, int, int);
	int (*sIO)(void *, int (*)(const void *, void *, size_t *), int (*)(const void *, const void *, size_t *));
	int (*sConn)(void *, const void *), (*sOpt)(void *, int, unsigned char), (*sShake)(void *), (*sClose)(void *);
	int (*sRead)(void *, void *, size_t, size_t *), (*sWrite)(void *, const void *, size_t, size_t *);
	int32_t (*dBrowse)(void **, uint32_t, uint32_t, const char *, const char *, TnBrowseCb, void *);
	int32_t (*dRes)(void **, uint32_t, uint32_t, const char *, const char *, const char *, TnResCb, void *);
	int32_t (*dAddr)(void **, uint32_t, uint32_t, uint32_t, const char *, TnAddrCb, void *);
	int32_t (*dWork)(void *);
	int (*dFd)(void *);
	void (*dFree)(void *);
} Tn;
#define TN_LISTN 8
/* one job: filled by the main thread, then gTnQ's until tnDone gives it back */
static struct {
	int slot, find, pair, vol, mute, step, read;   /* vol, mute: -1 leave alone; mute 2: the other way */
	TnTv tv;
	char key[80];
	uint32_t scr;                                  /* the display it is for */
	int seen;                                      /* a search has just found this very TV, by its id, at tv.host */
	int st, gotVol, gotMute, moved, n;             /* the answer; moved: the TV has another address now */
	TnTv list[TN_LISTN];
} gTnJob;
static volatile uint32_t gTnTapScr;                /* from ddcTvMain: the screen whose sound the laptop turns down now, */
static volatile int gTnTapPct = 100;               /* and to what. Pairing ends that, so the TV takes the level over first */
static mon_dq gTnQ;
static volatile int gTnStop;                       /* sleep, switched out, forgotten: the job ends within 0.25 s */
/* gTnQ only */
static struct { int fd, kind, seq; short want; void *ssl; char host[16]; double used; int n; unsigned char b[16384]; } gTnC = {-1};
static int gTnArmed, gTnDenied;           /* denied: macOS refused the last search (Local Network) */
static struct { double at; char id[72], host[16]; } gTnSure;   /* the Google TV seen by its id at this address, and when */
static char gTnOdd[16];                            /* an LG here asked for pairing and may not be ours: nothing is sent there before a search */
static double gTnLost;                             /* when a search for a TV that moved last failed */
static char gTnMsg[16384];

/* ---- text from the network ---- */
static int tnLocal(const char *s, uint32_t *ip) {  /* dotted, and of a home network; ip in network order */
	unsigned v[4] = {0}, i = 0, dig = 0;
	for (; *s; s++) {
		if (*s >= '0' && *s <= '9' && dig < 3) { v[i] = v[i] * 10 + (unsigned)(*s - '0'); dig++; }
		else if (*s == '.' && dig && i < 3) { i++; dig = 0; }
		else return 0;
	}
	if (i != 3 || !dig || v[0] > 255 || v[1] > 255 || v[2] > 255 || v[3] > 255) return 0;
	if (ip) *ip = v[0] | v[1] << 8 | v[2] << 16 | v[3] << 24;
	return v[0] == 10 || (v[0] == 172 && v[1] >= 16 && v[1] < 32) || (v[0] == 192 && v[1] == 168) || (v[0] == 169 && v[1] == 254);
}
static int tnHex(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
/* a name for people: %xx decoded, no control characters, whole UTF-8 characters only */
static void tnName(char *out, int n, const char *s, int len) {
	int o = 0;
	unsigned char t[256];
	int k = 0;
	for (int i = 0; i < len && k < (int)sizeof t; i++) {
		int a, b;
		if (s[i] == '%' && i + 2 < len && (a = tnHex(s[i + 1])) >= 0 && (b = tnHex(s[i + 2])) >= 0) { t[k++] = (unsigned char)(a << 4 | b); i += 2; }
		else t[k++] = (unsigned char)s[i];
	}
	for (int i = 0; i < k;) {
		int c = t[i], w = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0, ok = w && i + w <= k;
		for (int j = 1; ok && j < w; j++) if ((t[i + j] & 0xC0) != 0x80) ok = 0;
		if (ok && w == 3 && ((c == 0xE0 && t[i + 1] < 0xA0) || (c == 0xED && t[i + 1] > 0x9F))) ok = 0;
		if (ok && w == 4 && ((c == 0xF0 && t[i + 1] < 0x90) || (c == 0xF4 && t[i + 1] > 0x8F))) ok = 0;
		if (!ok || c < 0x20 || c == 0x7F) { i++; continue; }
		if (o + w >= n) break;
		while (w--) out[o++] = (char)t[i++];
	}
	out[o] = 0;
}
static void tnId(char *out, int n, const char *s, int len) {
	int o = 0;
	for (int i = 0; i < len && o < n - 1; i++) {
		char c = s[i];
		if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == ':') out[o++] = c;
	}
	out[o] = 0;
}
/* the value after "key": in a JSON text, 0 when there is none; found by name, whatever object it is in */
static const char *tnVal(const char *j, const char *key) {
	size_t l = strlen(key);
	for (const char *p = j; p && (p = strchr(p, '"')) != 0; p++) {
		if (strncmp(p + 1, key, l) || p[l + 1] != '"') continue;
		const char *v = p + l + 2;
		while (*v == ' ') v++;
		if (*v != ':') continue;
		for (v++; *v == ' '; v++) ;
		return v;
	}
	return 0;
}
static int tnStr(const char *j, const char *key, char *out, int n) {   /* plain strings: one with a \ is refused */
	const char *v = tnVal(j, key);
	int o = 0;
	out[0] = 0;
	if (!v || *v++ != '"') return 0;
	while (*v && *v != '"' && *v != '\\' && o < n - 1) out[o++] = *v++;
	if (*v != '"') o = 0;
	out[o] = 0;
	return o;
}
static int tnThou(const char *v) {                 /* 12 -> 12000, 0.345 -> 345, -1 no number */
	int w = 0, f = 0, k = 100;
	if (!v || *v < '0' || *v > '9') return -1;
	for (; *v >= '0' && *v <= '9'; v++) if (w < 10000) w = w * 10 + (*v - '0');
	if (*v == '.') for (v++; *v >= '0' && *v <= '9'; v++) { f += (*v - '0') * k; k /= 10; }
	return (*v | 32) == 'e' ? 0 : w * 1000 + f;      /* 1.0e-05 */
}
static int tnBool(const char *v) { return !v ? -1 : !strncmp(v, "true", 4) ? 1 : !strncmp(v, "false", 5) ? 0 : -1; }

/* ---- the line (gTnQ) ---- */
static int tnWait(int fd, short ev, double until) {   /* 1 ready, 0 time is up or stopped */
	for (;;) {
		double left = until - CFAbsoluteTimeGetCurrent();
		TnPoll p = {fd, ev, 0};
		if (gTnStop || left <= 0 || left > 200) return 0;
		int r = Tn.poll(&p, 1, left < 0.25 ? (int)(left * 1000) + 1 : 250);
		if (r > 0) return 1;
	}
}
static int tnIn(const void *c, void *b, size_t *n) {
	size_t want = *n, got = 0;
	gTnC.want = 1;                                 /* POLLIN */
	while (got < want) {
		long r = Tn.read(gTnC.fd, (char *)b + got, want - got);
		if (r <= 0) { *n = got; return r == 0 ? -9806 : *Tn.err() == 35 ? -9803 : -9806; }   /* closed; EAGAIN: errSSLWouldBlock */
		got += (size_t)r;
	}
	return 0;
}
static int tnOut(const void *c, const void *b, size_t *n) {
	size_t want = *n, put = 0;
	gTnC.want = 4;                                 /* POLLOUT */
	while (put < want) {
		long r = Tn.write(gTnC.fd, (const char *)b + put, want - put);
		if (r <= 0) { *n = put; return r < 0 && *Tn.err() == 35 ? -9803 : -9806; }
		put += (size_t)r;
	}
	return 0;
}
static void tnClose(void *x) {
	if (gTnC.ssl) { Tn.sClose(gTnC.ssl); CFRelease(gTnC.ssl); }
	if (gTnC.fd >= 0) Tn.close(gTnC.fd);
	gTnC.ssl = 0;
	gTnC.fd = -1;
	gTnC.n = 0;
	gTnC.host[0] = 0;
}
static int tnSend(const void *b, size_t n) {
	double until = CFAbsoluteTimeGetCurrent() + 3.0;
	const char *p = b;
	for (;;) {
		size_t did = 0;
		int r = Tn.sWrite(gTnC.ssl, p, n, &did);
		p += did; n -= did < n ? did : n;
		if (r == 0 && !n) return 1;
		if (r != 0 && r != -9803) return 0;
		if (r == -9803 && !tnWait(gTnC.fd, 4, until)) return 0;   /* POLLOUT */
	}
}
static int tnMore(double until) {                  /* more bytes into gTnC.b */
	for (;;) {
		size_t got = 0;
		if (gTnC.n >= (int)sizeof gTnC.b) return 0;
		int r = Tn.sRead(gTnC.ssl, gTnC.b + gTnC.n, sizeof gTnC.b - (size_t)gTnC.n, &got);
		gTnC.n += (int)got;
		if (got) return 1;
		if (r != -9803 || !tnWait(gTnC.fd, 1, until)) return 0;   /* POLLIN */
	}
}
static void tnEat(int n) { gTnC.n -= n; for (int i = 0; i < gTnC.n; i++) gTnC.b[i] = gTnC.b[i + n]; }
static int tnTls(const char *host, int port) {
	TnAddr a = {16, 2, (uint16_t)(port << 8 | port >> 8), 0, {0}};
	int one = 1, e = 0, r;
	uint32_t el = 4;
	double until = CFAbsoluteTimeGetCurrent() + 3.0;
	if (!tnLocal(host, &a.ip) || (gTnC.fd = Tn.socket(2, 1, 0)) < 0) return 0;
	Tn.fcntl(gTnC.fd, 4, 4);                       /* F_SETFL, O_NONBLOCK */
	Tn.fcntl(gTnC.fd, 2, 1);                       /* F_SETFD, FD_CLOEXEC */
	Tn.setopt(gTnC.fd, 0xFFFF, 0x1022, &one, 4);   /* SO_NOSIGPIPE */
	Tn.setopt(gTnC.fd, 6, 1, &one, 4);             /* TCP_NODELAY */
	if (Tn.connect(gTnC.fd, &a, 16) != 0 && *Tn.err() != 36) return 0;   /* EINPROGRESS */
	e = 0;
	if (!tnWait(gTnC.fd, 4, until)) return 0;
	if (Tn.getopt(gTnC.fd, 0xFFFF, 0x1007, &e, &el) != 0 || e) return 0;   /* SO_ERROR */
	if (!(gTnC.ssl = Tn.sNew(0, 1, 0))) return 0;  /* client, stream */
	if (Tn.sIO(gTnC.ssl, tnIn, tnOut) || Tn.sConn(gTnC.ssl, &gTnC) || Tn.sOpt(gTnC.ssl, 0, 1)) return 0;   /* the TV's own certificate */
	until += 3.0;
	while ((r = Tn.sShake(gTnC.ssl)) != 0) {
		if (r == -9841) continue;                  /* errSSLServerAuthCompleted: go on */
		if (r != -9803) return 0;
		if (!tnWait(gTnC.fd, gTnC.want, until)) return 0;
	}
	return 1;
}

/* ---- WebSocket (LG) and Cast frames ---- */
static int tnWsSend(int op, const char *t, size_t n) {
	static unsigned char f[2048 + 8];
	uint32_t m = Tn.rnd();
	int h = 2;
	if (n > 2048 - 8) return 0;
	f[0] = (unsigned char)(0x80 | op);
	if (n < 126) f[1] = (unsigned char)(0x80 | n);
	else { f[1] = 0x80 | 126; f[2] = (unsigned char)(n >> 8); f[3] = (unsigned char)n; h = 4; }
	memcpy(f + h, &m, 4);
	for (size_t i = 0; i < n; i++) f[h + 4 + i] = (unsigned char)t[i] ^ f[h + (i & 3)];
	return tnSend(f, (size_t)h + 4 + n);
}
static int tnPbStr(unsigned char *f, int o, int tag, const char *s) {   /* a protobuf string, up to 16383 bytes */
	size_t l = strlen(s);
	f[o++] = (unsigned char)tag;
	if (l > 127) f[o++] = (unsigned char)(l | 0x80), f[o++] = (unsigned char)(l >> 7);
	else f[o++] = (unsigned char)l;
	memcpy(f + o, s, l);
	return o + (int)l;
}
static int tnCastSend(const char *ns, const char *t) {
	static unsigned char f[600];
	int o = 4;
	if (strlen(t) > 400) return 0;
	f[o++] = 0x08; f[o++] = 0;                     /* protocol 0 */
	o = tnPbStr(f, o, 0x12, "sender-0");
	o = tnPbStr(f, o, 0x1A, "receiver-0");
	o = tnPbStr(f, o, 0x22, ns);
	f[o++] = 0x28; f[o++] = 0;                     /* text */
	o = tnPbStr(f, o, 0x32, t);
	f[0] = f[1] = 0; f[2] = (unsigned char)((o - 4) >> 8); f[3] = (unsigned char)(o - 4);
	return tnSend(f, (size_t)o);
}
static int tnVarint(const unsigned char *b, int n, int *o, uint64_t *v) {
	*v = 0;
	for (int s = 0; s < 64 && *o < n; s += 7) {
		unsigned c = b[(*o)++];
		*v |= (uint64_t)(c & 127) << s;
		if (!(c & 128)) return 1;
	}
	return 0;
}
static int tnCastText(const unsigned char *b, int n) {   /* the message's text into gTnMsg */
	uint64_t k, l;
	int o = 0, got = 0;
	while (o < n) {
		if (!tnVarint(b, n, &o, &k) || !tnVarint(b, n, &o, &l)) return 0;
		if ((k & 7) == 0) continue;
		if ((k & 7) != 2 || l > (uint64_t)(n - o)) return 0;
		if (k >> 3 == 6 && l < sizeof gTnMsg) { memcpy(gTnMsg, b + o, l); gTnMsg[l] = 0; got = 1; }
		o += (int)l;
	}
	return got;
}
static int tnGet(double until) {                   /* the next message into gTnMsg; the TV's pings are answered here */
	int have = 0;                                  /* bytes of a WebSocket message in several frames */
	for (;;) {
		if (gTnStop || CFAbsoluteTimeGetCurrent() >= until) return 0;   /* also while it keeps sending */
		const unsigned char *b = gTnC.b;
		int h, n;
		if (gTnC.kind == TN_CAST) {
			h = 4;
			n = gTnC.n < 4 ? -1 : b[0] || b[1] ? 1 << 20 : b[2] << 8 | b[3];
		} else {
			h = gTnC.n < 2 ? 2 : (b[1] & 127) == 126 ? 4 : 2;
			n = gTnC.n < h ? -1 : (b[1] & 127) == 127 || b[1] & 128 ? 1 << 20 : h == 4 ? b[2] << 8 | b[3] : b[1] & 127;
		}
		if (n > (int)sizeof gTnC.b - h) return 0;
		if (n < 0 || gTnC.n < h + n) { if (!tnMore(until)) return 0; continue; }
		if (gTnC.kind == TN_CAST) {
			int ok = tnCastText(b + h, n);
			char t[24];
			tnEat(h + n);
			if (!ok) continue;
			if (tnStr(gTnMsg, "type", t, sizeof t) && !strcmp(t, "PING")) {
				if (!tnCastSend("urn:x-cast:com.google.cast.tp.heartbeat", "{\"type\":\"PONG\"}")) return 0;
				continue;
			}
			if (!strcmp(t, "CLOSE")) return 0;
			return 1;
		}
		int op = b[0] & 15, fin = b[0] & 128;
		if (op == 9) {
			char p[126];
			if (n > 125) return 0;
			memcpy(p, b + h, (size_t)n);
			tnEat(h + n);
			if (!tnWsSend(10, p, (size_t)n)) return 0;
			continue;
		}
		if (op > 2) { tnEat(h + n); if (op == 8) return 0; continue; }
		if (have + n >= (int)sizeof gTnMsg) return 0;
		memcpy(gTnMsg + have, b + h, (size_t)n);
		have += n;
		gTnMsg[have] = 0;
		tnEat(h + n);
		if (fin) return 1;
	}
}
/* LG: a request and its answer: TN_OK, TN_FIXED (the TV said no), TN_NOANSWER */
static int tnLgAsk(const char *uri, const char *payload) {
	char m[256], id[16], got[16], ty[24];
	double until = CFAbsoluteTimeGetCurrent() + 3.0;
	snprintf(id, sizeof id, "x%d", ++gTnC.seq);
	snprintf(m, sizeof m, "{\"type\":\"request\",\"id\":\"%s\",\"uri\":\"ssap://audio/%s\",\"payload\":%s}", id, uri, payload);
	if (!tnWsSend(1, m, strlen(m))) return TN_NOANSWER;
	while (tnGet(until)) {
		if (!tnStr(gTnMsg, "id", got, sizeof got) || strcmp(got, id)) continue;
		return (tnStr(gTnMsg, "type", ty, sizeof ty) && !strcmp(ty, "error")) || tnBool(tnVal(gTnMsg, "returnValue")) == 0 ? TN_FIXED : TN_OK;
	}
	return TN_NOANSWER;
}
static int tnCastAsk(const char *body) {           /* body: the message without its number */
	char m[256];
	double until = CFAbsoluteTimeGetCurrent() + 3.0;
	int id = ++gTnC.seq;
	snprintf(m, sizeof m, "{%s,\"requestId\":%d}", body, id);
	if (!tnCastSend("urn:x-cast:com.google.cast.receiver", m)) return TN_NOANSWER;
	while (tnGet(until)) {
		if (tnThou(tnVal(gTnMsg, "requestId")) != id * 1000) continue;
		return strstr(gTnMsg, "\"RECEIVER_STATUS\"") ? TN_OK : TN_FIXED;
	}
	return TN_NOANSWER;
}
static void tnPrompted(void *x);
static void tnToMain(void (*f)(void *)) { dispatch_async_f(&_dispatch_main_q, 0, f); }
static int tnLgHello(int pair) {                   /* the WebSocket, then who we are */
	static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char m[512], k[25], t[24];
	double until = CFAbsoluteTimeGetCurrent() + 4.0;
	int asked = 0;
	for (int i = 0; i < 21; i++) k[i] = b64[Tn.rnd() & 63];
	k[21] = "AQgw"[Tn.rnd() & 3]; k[22] = k[23] = '='; k[24] = 0;   /* 16 random bytes */
	snprintf(m, sizeof m, "GET / HTTP/1.1\r\nHost: %s:3001\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
		"Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n", gTnC.host, k);
	if (!tnSend(m, strlen(m))) return TN_NOANSWER;
	for (int at = 0;;) {
		for (; at + 4 <= gTnC.n && (gTnC.b[at] != '\r' || gTnC.b[at + 1] != '\n' || gTnC.b[at + 2] != '\r' || gTnC.b[at + 3] != '\n'); at++) ;
		if (at + 4 <= gTnC.n) {
			if (strncmp((char *)gTnC.b, "HTTP/1.1 101", 12)) return TN_NOANSWER;
			tnEat(at + 4);
			break;
		}
		if (!tnMore(until)) return TN_NOANSWER;
	}
	snprintf(m, sizeof m, "{\"type\":\"register\",\"id\":\"register_0\",\"payload\":{\"forcePairing\":false,\"pairingType\":\"PROMPT\","
		"%s%s%s\"manifest\":{\"manifestVersion\":1,\"permissions\":[\"CONTROL_AUDIO\"]}}}",
		gTnJob.key[0] ? "\"client-key\":\"" : "", gTnJob.key, gTnJob.key[0] ? "\"," : "");
	if (!tnWsSend(1, m, strlen(m))) return TN_NOANSWER;
	while (tnGet(until)) {
		if (!tnStr(gTnMsg, "type", t, sizeof t)) continue;
		if (!strcmp(t, "registered")) {
			char key[80];
			if (tnStr(gTnMsg, "client-key", key, sizeof key)) snprintf(gTnJob.key, sizeof gTnJob.key, "%s", key);
			return gTnJob.key[0] ? TN_OK : TN_REFUSED;
		}
		if (!strcmp(t, "error")) return pair ? TN_REFUSED : TN_REPAIR;
		if (tnStr(gTnMsg, "pairingType", t, sizeof t) && !strcmp(t, "PROMPT")) {
			if (!pair) return TN_REPAIR;           /* the TV forgot us; only the pane asks for a new pairing */
			if (asked) continue;
			until = CFAbsoluteTimeGetCurrent() + 90.0;
			asked = 1;
			tnToMain(tnPrompted);
		}
	}
	return asked ? TN_REFUSED : TN_NOANSWER;
}
static int tnOpen(void) {
	tnClose(0);
	gTnC.kind = gTnJob.tv.kind;
	gTnC.seq = 0;
	snprintf(gTnC.host, sizeof gTnC.host, "%s", gTnJob.tv.host);
	if (!tnTls(gTnC.host, gTnC.kind == TN_LG ? 3001 : 8009)) return TN_NOANSWER;
	gTnDenied = 0;
	if (gTnC.kind == TN_LG) return tnLgHello(gTnJob.pair);
	return tnCastSend("urn:x-cast:com.google.cast.tp.connection", "{\"type\":\"CONNECT\",\"origin\":{}}") ? TN_OK : TN_NOANSWER;
}
static int tnLevel(void) {                         /* what the TV is at, into the job */
	int r, lg = gTnC.kind == TN_LG, v;
	const char *s = gTnMsg, *o;
	char ct[16];
	r = lg ? tnLgAsk("getVolume", "{}") : tnCastAsk("\"type\":\"GET_STATUS\"");
	if (r != TN_OK) return r;
	if (lg) {
		if ((o = tnVal(s, "volumeStatus")) != 0) s = o;   /* webOS 5 and later put it in an object of its own */
		v = tnThou(tnVal(s, "volume"));
		gTnJob.gotVol = v < 0 || v > 100000 ? -1 : v / 1000;
		gTnJob.gotMute = tnBool(tnVal(s, "muteStatus"));
		if (gTnJob.gotMute < 0) gTnJob.gotMute = tnBool(tnVal(s, "muted"));
		if (gTnJob.gotMute < 0) gTnJob.gotMute = tnBool(tnVal(s, "mute"));
	} else {
		v = tnThou(tnVal(s, "level"));
		gTnJob.gotVol = v < 0 || v > 1000 ? -1 : (v + 5) / 10;
		gTnJob.gotMute = tnBool(tnVal(s, "muted"));
		if (tnStr(s, "controlType", ct, sizeof ct) && !strcmp(ct, "fixed")) return TN_FIXED;
	}
	return gTnJob.gotVol < 0 ? TN_FIXED : TN_OK;
}
static int tnTalk(void) {                          /* the job's own part on an open line */
	char b[96];
	int r = TN_OK, lg = gTnC.kind == TN_LG, vol = gTnJob.vol, mute = gTnJob.mute;
	if (gTnJob.read || gTnJob.step || mute == 2) {  /* a key's step starts from what the TV is at now, never from an old value */
		if ((r = tnLevel()) != TN_OK) return r;
		if (gTnJob.step) {
			vol = (vol < 0 ? gTnJob.gotVol : vol) + gTnJob.step;
			vol = vol < 0 ? 0 : vol > 100 ? 100 : vol;
			if (gTnJob.step > 0 && gTnJob.gotMute == 1 && mute < 0) mute = 0;
		}
		if (mute == 2) mute = gTnJob.gotMute != 1;
		if (gTnJob.pair && gTnTapScr == gTnJob.scr && gTnTapPct < 100) vol = gTnJob.gotVol * gTnTapPct / 100;
		gTnJob.vol = vol;                          /* tn2: from here on a fixed level: asked again it is not a second step */
		gTnJob.mute = mute;
		gTnJob.step = 0;
	}
	if (vol >= 0) {
		if (lg) snprintf(b, sizeof b, "{\"volume\":%d}", vol);
		else snprintf(b, sizeof b, "\"type\":\"SET_VOLUME\",\"volume\":{\"level\":%d.%02d}", vol / 100, vol % 100);
		r = lg ? tnLgAsk("setVolume", b) : tnCastAsk(b);
		if (r != TN_OK) return r;
		gTnJob.gotVol = vol;
	}
	if (mute >= 0) {
		const char *m = mute ? "true" : "false";
		if (lg) snprintf(b, sizeof b, "{\"mute\":%s}", m);
		else snprintf(b, sizeof b, "\"type\":\"SET_VOLUME\",\"volume\":{\"muted\":%s}", m);
		r = lg ? tnLgAsk("setMute", b) : tnCastAsk(b);
		if (r != TN_OK) return r;
		gTnJob.gotMute = mute;
	}
	return r;
}

/* ---- the search (gTnQ) ---- */
static struct { void *ref; int step, kind; TnTv tv; char target[256]; } gTnSvc[48];   /* a home full of speakers answers all at once */
static int gTnSvcN;
static void tnFound(const TnTv *t) {
	if (!tnLocal(t->host, 0)) return;
	for (int i = 0; i < gTnJob.n; i++)
		if (gTnJob.list[i].kind == t->kind && !strcmp(gTnJob.list[i].host, t->host)) {   /* one LG, seen both ways */
			for (int k = 0; k < 2; k++) if (t->id[k][0]) memcpy(gTnJob.list[i].id[k], t->id[k], sizeof t->id[k]);
			if (t->id[1][0] && t->name[0]) memcpy(gTnJob.list[i].name, t->name, sizeof t->name);
			return;
		}
	if (gTnJob.n < TN_LISTN) gTnJob.list[gTnJob.n++] = *t;
}
static void tnResCb(void *ref, uint32_t fl, uint32_t ifi, int32_t err, const char *full, const char *target, uint16_t port, uint16_t len, const unsigned char *txt, void *ctx) {
	int i = (int)(intptr_t)ctx, lg = 0, video = 1;
	TnTv *t = &gTnSvc[i].tv;
	if (err) { gTnSvc[i].step = 9; return; }
	for (unsigned o = 0; o < len && txt[o] && o + 1u + txt[o] <= len; o += 1u + txt[o]) {
		const char *s = (const char *)txt + o + 1;
		int l = txt[o];
		if (gTnSvc[i].kind == TN_CAST) {
			if (l > 3 && !strncmp(s, "id=", 3)) tnId(t->id[0], sizeof t->id[0], s + 3, l - 3);
			if (l > 3 && !strncmp(s, "fn=", 3)) tnName(t->name, sizeof t->name, s + 3, l - 3);
			if (l > 3 && !strncmp(s, "ca=", 3)) { int v = 0; for (int k = 3; k < l && k < 11 && s[k] >= '0' && s[k] <= '9'; k++) v = v * 10 + (s[k] - '0'); video = v & 1; }
		} else {
			if (l > 9 && !strncmp(s, "deviceid=", 9)) tnId(t->id[1], sizeof t->id[1], s + 9, l - 9);
			if (l > 14 && !strncmp(s, "manufacturer=LG", 15)) lg = 1;
		}
	}
	if (gTnSvc[i].kind == TN_LG) { if (!lg || !t->id[1][0]) { gTnSvc[i].step = 9; return; } }
	else if (!video || !t->id[0][0] || port != (uint16_t)(8009 << 8 | 8009 >> 8)) { gTnSvc[i].step = 9; return; }   /* a speaker, a group */
	snprintf(gTnSvc[i].target, sizeof gTnSvc[i].target, "%s", target);
	gTnSvc[i].step = 2;
}
static void tnAddrCb(void *ref, uint32_t fl, uint32_t ifi, int32_t err, const char *host, const TnAddr *a, uint32_t ttl, void *ctx) {
	int i = (int)(intptr_t)ctx;
	if (err || !a || a->fam != 2) return;
	const unsigned char *b = (const unsigned char *)&a->ip;
	snprintf(gTnSvc[i].tv.host, sizeof gTnSvc[i].tv.host, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
	gTnSvc[i].step = 9;
	tnFound(&gTnSvc[i].tv);
}
static void tnBrowseCb(void *ref, uint32_t fl, uint32_t ifi, int32_t err, const char *name, const char *type, const char *dom, void *ctx) {
	if (err == -65570) gTnDenied = 1;              /* kDNSServiceErr_PolicyDenied */
	int i = 0;
	while (i < gTnSvcN && (gTnSvc[i].step != 9 || gTnSvc[i].ref)) i++;   /* a finished one's place, or a new one */
	if (err || !(fl & 2) || i >= 48) return;       /* kDNSServiceFlagsAdd */
	if (i == gTnSvcN) gTnSvcN++;
	memset(&gTnSvc[i], 0, sizeof gTnSvc[i]);
	gTnSvc[i].kind = gTnSvc[i].tv.kind = (int)(intptr_t)ctx;
	tnName(gTnSvc[i].tv.name, sizeof gTnSvc[i].tv.name, name, (int)strlen(name));
	gTnSvc[i].step = Tn.dRes(&gTnSvc[i].ref, 0, ifi, name, type, dom, tnResCb, (void *)(intptr_t)i) ? 9 : 1;
	if (gTnSvc[i].step == 9) gTnSvc[i].ref = 0;
}
static int tnHead(const char *m, const char *name, char *out, int n) {   /* a header of an SSDP answer, any case */
	size_t l = strlen(name);
	for (const char *p = m; p; p = strchr(p, '\n')) {
		if (*p == '\n') p++;
		size_t i = 0;
		while (i < l && (p[i] | 32) == (name[i] | 32)) i++;
		if (i < l || p[l] != ':') continue;
		for (p += l + 1; *p == ' '; p++) ;
		int o = 0;
		while (*p && *p != '\r' && *p != '\n' && o < n - 1) out[o++] = *p++;
		out[o] = 0;
		return o;
	}
	return 0;
}
static void tnSsdp(const char *m) {
	char h[256];
	TnTv t;
	memset(&t, 0, sizeof t);
	t.kind = TN_LG;
	if (!tnHead(m, "ST", h, sizeof h) || strncmp(h, "urn:lge-com:service:webos-second-screen:", 40)) return;
	if (!tnHead(m, "LOCATION", h, sizeof h) || strncmp(h, "http", 4)) return;
	const char *p = strstr(h, "://");
	if (!p) return;
	p += 3;
	size_t l = 0;
	while (l < 15 && ((p[l] >= '0' && p[l] <= '9') || p[l] == '.')) l++;
	memcpy(t.host, p, l);
	if (!tnHead(m, "USN", h, sizeof h)) return;
	p = strstr(h, "::");
	tnId(t.id[0], sizeof t.id[0], h, p ? (int)(p - h) : (int)strlen(h));
	if (tnHead(m, "DLNADeviceName.lge.com", h, sizeof h)) tnName(t.name, sizeof t.name, h, (int)strlen(h));
	if (!t.name[0]) snprintf(t.name, sizeof t.name, "LG TV");
	if (t.id[0][0]) tnFound(&t);
}
/* kinds: 0 both; want: stop as soon as this one is found. Up to 4 s */
static int tnSame(const TnTv *a, const TnTv *b) {
	return a->kind == b->kind && ((a->id[0][0] && !strcmp(a->id[0], b->id[0])) || (a->id[1][0] && !strcmp(a->id[1], b->id[1])));
}
static const TnTv *tnSearch(int kinds, const TnTv *want) {
	static const char q[] = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\n"
		"ST: urn:lge-com:service:webos-second-screen:1\r\n\r\n";
	static const char *const type[2] = {"_airplay._tcp", "_googlecast._tcp"};
	static char m[2048];
	void *br[2] = {0, 0};
	double t0 = CFAbsoluteTimeGetCurrent(), now = t0;
	int udp = -1, sent = 0;
	const TnTv *hit = 0;
	gTnJob.n = gTnSvcN = gTnDenied = 0;
	if (kinds != TN_CAST && (udp = Tn.socket(2, 2, 0)) >= 0) { Tn.fcntl(udp, 4, 4); Tn.fcntl(udp, 2, 1); }
	for (int i = 0; i < 2; i++) {
		if (kinds && kinds != i + 1) continue;
		int32_t e = Tn.dBrowse(&br[i], 0, 0, type[i], 0, tnBrowseCb, (void *)(intptr_t)(i + 1));
		if (e) br[i] = 0;
		if (e == -65570) gTnDenied = 1;
	}
	while (!gTnStop && !hit && now >= t0 && now - t0 < 4.0) {
		TnPoll p[51];
		int who[51], n = 0;
		if (udp >= 0 && sent < 3 && now - t0 >= sent * 0.8) {
			TnAddr a = {16, 2, (uint16_t)(1900 << 8 | 1900 >> 8), 239u | 255u << 8 | 255u << 16 | 250u << 24, {0}};
			if (Tn.sendto(udp, q, sizeof q - 1, 0, &a, 16) < 0 && *Tn.err() == 65) gTnDenied = 1;
			sent++;
		}
		if (udp >= 0) { p[n].fd = udp; who[n++] = -1; }
		for (int i = 0; i < 2; i++) if (br[i]) { p[n].fd = Tn.dFd(br[i]); who[n++] = -2 - i; }
		for (int i = 0; i < gTnSvcN; i++) {
			if (gTnSvc[i].step == 2 || (gTnSvc[i].step == 9 && gTnSvc[i].ref)) {
				Tn.dFree(gTnSvc[i].ref);
				gTnSvc[i].ref = 0;
				if (gTnSvc[i].step == 2)
					gTnSvc[i].step = Tn.dAddr(&gTnSvc[i].ref, 0, 0, 1, gTnSvc[i].target, tnAddrCb, (void *)(intptr_t)i) ? 9 : 3;   /* IPv4 */
				if (gTnSvc[i].step == 9) gTnSvc[i].ref = 0;
			}
			if (gTnSvc[i].ref) { p[n].fd = Tn.dFd(gTnSvc[i].ref); who[n++] = i; }
		}
		for (int i = 0; i < n; i++) { p[i].ev = 1; p[i].rev = 0; }
		if (n) Tn.poll(p, (unsigned)n, 200); else break;
		for (int i = 0; i < n; i++) {
			if (!p[i].rev) continue;
			if (who[i] == -1) {
				long r = Tn.read(udp, m, sizeof m - 1);
				if (r > 0) { m[r] = 0; tnSsdp(m); }
				continue;
			}
			void *ref = who[i] < 0 ? br[-2 - who[i]] : gTnSvc[who[i]].ref;
			if (Tn.dWork(ref) == 0) continue;
			if (who[i] < 0) { Tn.dFree(ref); br[-2 - who[i]] = 0; }
			else gTnSvc[who[i]].step = 9;
		}
		for (int i = 0; want && i < gTnJob.n; i++) if (tnSame(want, &gTnJob.list[i])) hit = &gTnJob.list[i];
		now = CFAbsoluteTimeGetCurrent();
	}
	for (int i = 0; i < 2; i++) if (br[i]) Tn.dFree(br[i]);
	for (int i = 0; i < gTnSvcN; i++) if (gTnSvc[i].ref) Tn.dFree(gTnSvc[i].ref);
	if (udp >= 0) Tn.close(udp);
	return hit;
}
static void tnIdle(void *x) {                      /* gTnQ, once, 5 s after a job */
	double t = CFAbsoluteTimeGetCurrent() - gTnC.used;
	gTnArmed = 0;
	if (gTnC.fd < 0) return;
	if (t >= 4.5 || t < 0) { tnClose(0); return; }
	gTnArmed = 1;
	Tn.after(Tn.when(0, (int64_t)((5.0 - t) * 1e9)), gTnQ, 0, tnIdle);
}
static void tnAsleep(void *x) { gTnSure.at = 0; tnClose(0); }
/* tn2: a Google TV doesn't say who it is, so its address counts only for 5 minutes after it was seen there by its id.
   0: not found, and nothing may be sent */
static int tnSureOf(double now) {
	TnTv *t = &gTnJob.tv;
	if (t->kind == TN_LG && (gTnJob.pair || strcmp(gTnOdd, t->host))) return 1;
	if (t->kind == TN_CAST && (gTnSure.at && now >= gTnSure.at && now - gTnSure.at < 300.0 && !strcmp(gTnSure.id, t->id[0]) && !strcmp(gTnSure.host, t->host))) return 1;
	if (now - gTnLost < 10.0 && now >= gTnLost) return 0;
	const TnTv *f = tnSearch(t->kind, t);
	if (f) gTnLost = 0;
	else if (!gTnStop) gTnLost = CFAbsoluteTimeGetCurrent();   /* cut short by sleep: not a failed search */
	if (!f) return 0;
	gTnJob.seen = 1;
	if (strcmp(f->host, t->host)) { memcpy(t->host, f->host, sizeof t->host); gTnJob.moved = 1; }
	if (t->kind == TN_LG) { gTnOdd[0] = 0; return 1; }
	gTnSure.at = now;
	snprintf(gTnSure.id, sizeof gTnSure.id, "%s", t->id[0]);
	snprintf(gTnSure.host, sizeof gTnSure.host, "%s", t->host);
	return 1;
}
static void tnDone(void *x);
static void tnWork(void *x) {
	int r, fresh = 0, sure = 1;
	double start = CFAbsoluteTimeGetCurrent();
	if (gTnJob.find) {
		tnSearch(0, 0);
		gTnJob.st = gTnJob.n ? TN_OK : gTnDenied ? TN_BLOCKED : TN_NONE;
		tnToMain(tnDone);
		return;
	}
	r = TN_OK;
	if (gTnJob.pair) gTnLost = 0;                  /* the owner picked it just now: another TV's failed search doesn't count */
	if (!(sure = tnSureOf(start))) { r = TN_NOANSWER; tnClose(0); }
	else if (gTnJob.pair || gTnC.fd < 0 || gTnC.kind != gTnJob.tv.kind || strcmp(gTnC.host, gTnJob.tv.host)) { r = tnOpen(); fresh = 1; }
	if (r == TN_OK) r = tnTalk();
	if (r == TN_NOANSWER && sure && !fresh && !gTnStop) {  /* the TV had closed the line */
		r = tnOpen();
		if (r == TN_OK) r = tnTalk();
	}
	double now = CFAbsoluteTimeGetCurrent();
	if (r == TN_NOANSWER && sure && gTnJob.tv.kind == TN_CAST && !gTnStop) {   /* moved since it was last seen? */
		char was[16];
		int old = gTnSure.at < start;
		memcpy(was, gTnJob.tv.host, sizeof was);
		gTnSure.at = 0;
		if (old && tnSureOf(now) && strcmp(was, gTnJob.tv.host)) {
			r = tnOpen();
			if (r == TN_OK) r = tnTalk();
		}
	}
	if (((r == TN_NOANSWER && sure) || r == TN_REPAIR) && !gTnJob.seen && gTnJob.tv.kind == TN_LG && !gTnJob.pair && !gTnStop && (now - gTnLost > 60.0 || now < gTnLost)) {   /* another address? */
		const TnTv *t = tnSearch(gTnJob.tv.kind, &gTnJob.tv);
		if (t) gTnJob.seen = 1;
		if (t && strcmp(t->host, gTnJob.tv.host)) {
			memcpy(gTnJob.tv.host, t->host, sizeof t->host);
			gTnJob.moved = 1;
			r = tnOpen();
			if (r == TN_OK) r = tnTalk();
		}
		if (!gTnStop) gTnLost = r == TN_NOANSWER || !t ? now : 0;
	}
	if (r == TN_REPAIR && !gTnJob.pair && !gTnJob.seen) {   /* perhaps another LG at the old address: our key stays */
		snprintf(gTnOdd, sizeof gTnOdd, "%s", gTnJob.tv.host);
		r = TN_NOANSWER;
	}
	if (r == TN_NOANSWER && gTnDenied) r = TN_BLOCKED;
	if ((r != TN_OK && r != TN_FIXED) || gTnStop) tnClose(0);
	gTnJob.st = r;
	gTnC.used = CFAbsoluteTimeGetCurrent();
	if (gTnC.fd >= 0 && !gTnArmed) {
		gTnArmed = 1;
		Tn.after(Tn.when(0, 5000000000ll), gTnQ, 0, tnIdle);
	}
	tnToMain(tnDone);
}

/* ---- main thread ---- */
static struct { char vms[40]; TnTv tv, next; char key[80]; int st, vol, mute, wVol, wMute, wStep, wRead, wFind, wPair; } gTnS[8];
static int gTnBusy;
static TnTv gTnList[TN_LISTN];
static int gTnListN;
#define TN_SYM(f, n) (*(void **)&(f) = dlsym((void *)-2, n))
static int tnReady(void) {
	static int ready;
	if (ready) return ready > 0;
	ready = -1;
	if (!dlopen("/System/Library/Frameworks/Security.framework/Security", 1)) return 0;
	int ok = TN_SYM(Tn.socket, "socket") && TN_SYM(Tn.connect, "connect") && TN_SYM(Tn.fcntl, "fcntl") && TN_SYM(Tn.poll, "poll");
	ok = ok && TN_SYM(Tn.close, "close") && TN_SYM(Tn.setopt, "setsockopt") && TN_SYM(Tn.getopt, "getsockopt") && TN_SYM(Tn.read, "read");
	ok = ok && TN_SYM(Tn.write, "write") && TN_SYM(Tn.sendto, "sendto") && TN_SYM(Tn.err, "__error") && TN_SYM(Tn.rnd, "arc4random");
	ok = ok && TN_SYM(Tn.after, "dispatch_after_f") && TN_SYM(Tn.when, "dispatch_time");
	ok = ok && TN_SYM(Tn.sNew, "SSLCreateContext") && TN_SYM(Tn.sIO, "SSLSetIOFuncs") && TN_SYM(Tn.sConn, "SSLSetConnection");
	ok = ok && TN_SYM(Tn.sOpt, "SSLSetSessionOption") && TN_SYM(Tn.sShake, "SSLHandshake") && TN_SYM(Tn.sClose, "SSLClose");
	ok = ok && TN_SYM(Tn.sRead, "SSLRead") && TN_SYM(Tn.sWrite, "SSLWrite");
	ok = ok && TN_SYM(Tn.dBrowse, "DNSServiceBrowse") && TN_SYM(Tn.dRes, "DNSServiceResolve") && TN_SYM(Tn.dAddr, "DNSServiceGetAddrInfo");
	ok = ok && TN_SYM(Tn.dWork, "DNSServiceProcessResult") && TN_SYM(Tn.dFd, "DNSServiceRefSockFD") && TN_SYM(Tn.dFree, "DNSServiceRefDeallocate");
	if (!ok || !(gTnQ = dispatch_queue_create("tv-net", 0))) return 0;
	ready = 1;
	return 1;
}
static int tnSlotV(const char *vms) {              /* its place in gTnS, read from the prefs the first time; -1 no room */
	char k[64], b[320], *p = b;
	int i = 0;
	while (i < 8 && gTnS[i].vms[0] && strcmp(gTnS[i].vms, vms)) i++;
	if (i == 8) return -1;
	if (gTnS[i].vms[0]) return i;
	memset(&gTnS[i], 0, sizeof gTnS[i]);
	snprintf(gTnS[i].vms, sizeof gTnS[i].vms, "%s", vms);
	gTnS[i].vol = gTnS[i].mute = gTnS[i].wVol = gTnS[i].wMute = -1;
	snprintf(k, sizeof k, "Tv.%s", vms);
	if (!twGet(k, b, sizeof b)) return i;
	TnTv t;
	memset(&t, 0, sizeof t);
	int kind = twField(&p)[0] - '0';
	snprintf(t.id[0], sizeof t.id[0], "%s", twField(&p));
	snprintf(t.id[1], sizeof t.id[1], "%s", twField(&p));
	snprintf(t.host, sizeof t.host, "%s", twField(&p));
	char *nm = twField(&p);
	tnName(t.name, sizeof t.name, nm, (int)strlen(nm));
	if ((kind != TN_LG && kind != TN_CAST) || !tnLocal(t.host, 0)) return i;
	t.kind = kind;
	gTnS[i].tv = t;
	snprintf(k, sizeof k, "Key.%s", vms);
	twGet(k, gTnS[i].key, sizeof gTnS[i].key);
	if (kind == TN_LG && !gTnS[i].key[0]) gTnS[i].st = TN_REPAIR;
	return i;
}
static int tnSlot(const DdcScreen *s) {
	char k[40];
	twKey("", s, k, sizeof k);
	return tnSlotV(k + 1);
}
static int tnHas(const DdcScreen *s) { int i = tnSlot(s); return i >= 0 && gTnS[i].tv.kind; }
static int tnPct(const DdcScreen *s) { int i = tnSlot(s); return i < 0 || gTnS[i].vol < 0 ? 0 : gTnS[i].vol; }
static int tnMuted(const DdcScreen *s) { int i = tnSlot(s); return i >= 0 && gTnS[i].mute == 1; }
static void tnSaveTv(int i) {
	char k[64], b[320];
	const TnTv *t = &gTnS[i].tv;
	snprintf(k, sizeof k, "Tv.%s", gTnS[i].vms);
	snprintf(b, sizeof b, "%d\t%s\t%s\t%s\t%s", t->kind, t->id[0], t->id[1], t->host, t->name);
	twSet(k, t->kind ? b : "");
	snprintf(k, sizeof k, "Key.%s", gTnS[i].vms);
	twSet(k, t->kind ? gTnS[i].key : "");
}
static void tnShow(int i) {                        /* for the pane, and an open menu */
	char k[64], b[40];
	snprintf(k, sizeof k, "Now.%s", gTnS[i].vms);
	snprintf(b, sizeof b, "%d\t%d\t%d", gTnS[i].st, gTnS[i].vol, gTnS[i].mute);
	twSet(k, b);
	gDdcGen = -1;
	tickSoon();
}
static void tnDrop(void) {
	for (int i = 0; i < 8; i++) {
		gTnS[i].wVol = gTnS[i].wMute = -1;
		gTnS[i].wRead = gTnS[i].wStep = gTnS[i].wFind = gTnS[i].wPair = 0;
		if (gTnS[i].st == TN_LOOKING && !(gTnBusy && gTnJob.slot == i)) { gTnS[i].st = TN_IDLE; tnShow(i); }
	}
}
static void tnKick(void) {
	static int last;
	if (gDdcOff || !gDdcOn) { tnDrop(); return; }  /* asleep or switched out: not done later either */
	if (gTnBusy) return;
	if (!tnReady()) { tnDrop(); return; }
	for (int n = 0; n < 8; n++) {
		int i = (last + 1 + n) % 8, tv = gTnS[i].tv.kind && (gTnS[i].wVol >= 0 || gTnS[i].wMute >= 0 || gTnS[i].wStep || gTnS[i].wRead);
		if (tv && gTnS[i].tv.kind == TN_LG && !gTnS[i].key[0]) {   /* tn2: it forgot us. Asking again would put its question on the TV each time */
			gTnS[i].wVol = gTnS[i].wMute = -1;
			gTnS[i].wRead = gTnS[i].wStep = tv = 0;
		}
		if (!gTnS[i].wFind && !gTnS[i].wPair && !tv) continue;
		last = i;
		memset(&gTnJob, 0, sizeof gTnJob);
		gTnJob.slot = i;
		for (int k = 0; k < ddc_count(); k++) {
			DdcScreen s;
			if (ddc_get(k, &s) == 0 && tnSlot(&s) == i) gTnJob.scr = s.id;
		}
		gTnJob.vol = gTnJob.mute = gTnJob.gotVol = gTnJob.gotMute = -1;
		if (gTnS[i].wFind) { gTnJob.find = 1; gTnS[i].wFind = 0; }
		else if (gTnS[i].wPair) { gTnJob.pair = gTnJob.read = 1; gTnJob.tv = gTnS[i].next; gTnS[i].wPair = 0; }
		else {
			gTnJob.tv = gTnS[i].tv;
			snprintf(gTnJob.key, sizeof gTnJob.key, "%s", gTnS[i].key);
			gTnJob.vol = gTnS[i].wVol; gTnJob.mute = gTnS[i].wMute; gTnJob.read = gTnS[i].wRead; gTnJob.step = gTnS[i].wStep;
			gTnS[i].wVol = gTnS[i].wMute = -1;
			gTnS[i].wRead = gTnS[i].wStep = 0;
		}
		gTnStop = 0;
		gTnBusy = 1;
		dispatch_async_f(gTnQ, 0, tnWork);
		return;
	}
}
static void tnPrompted(void *x) {
	if (!gTnBusy || !gTnJob.pair || gTnStop) return;
	gTnS[gTnJob.slot].st = TN_PROMPT;
	tnShow(gTnJob.slot);
}
static void ddcTvMain(void *x);
static void tnDone(void *x) {
	int i = gTnJob.slot, stopped = gTnStop, was = gTnS[i].st;
	gTnBusy = 0;
	if (gTnJob.find && !stopped) {
		char b[1400];
		int o = 0;
		b[0] = 0;
		gTnListN = gTnJob.n;
		memcpy(gTnList, gTnJob.list, sizeof gTnList);
		for (int k = 0; k < gTnListN && o < (int)sizeof b - 220; k++)
			o += snprintf(b + o, sizeof b - (size_t)o, "%d\t%s\t%s\n", gTnList[k].kind, gTnList[k].id[0][0] ? gTnList[k].id[0] : gTnList[k].id[1], gTnList[k].name);
		twSet("List", b);
	}
	if (stopped) {                                 /* forgotten or asleep: nothing it brought counts */
		if ((was == TN_LOOKING || was == TN_PROMPT) && !gTnS[i].wPair && !gTnS[i].wFind) gTnS[i].st = TN_IDLE;
	} else {
		gTnS[i].st = !gTnJob.find || gTnJob.st != TN_OK ? gTnJob.st : gTnS[i].tv.kind == TN_LG && !gTnS[i].key[0] ? TN_REPAIR : TN_IDLE;
		if (gTnJob.st == TN_REPAIR && !gTnJob.pair) {
			memset(gTnS[i].key, 0, sizeof gTnS[i].key);
			tnSaveTv(i);
		}
		if (gTnJob.pair && gTnJob.st == TN_OK) {   /* a TV that can't be set is not kept: the laptop's own way stays */
			gTnS[i].tv = gTnJob.tv;
			snprintf(gTnS[i].key, sizeof gTnS[i].key, "%s", gTnJob.key);
			tnSaveTv(i);
			syslog(LOGN, "XPSSMC: TV on Wi-Fi: paired (%s)", gTnJob.tv.kind == TN_LG ? "LG" : "Google");
			ddcTvMain(0);                          /* the laptop's own sound goes back to normal for it */
		} else if (gTnJob.moved && gTnJob.st == TN_OK) {
			memcpy(gTnS[i].tv.host, gTnJob.tv.host, sizeof gTnJob.tv.host);
			tnSaveTv(i);
		}
		if (gTnJob.st != TN_OK) {                  /* key presses made while it waited don't come out in one jump */
			gTnS[i].wStep = 0;
			if (gTnS[i].wMute == 2) gTnS[i].wMute = -1;
		}
		if (gTnJob.gotVol >= 0 && gTnS[i].wVol < 0) gTnS[i].vol = gTnJob.gotVol;
		if (gTnJob.gotMute >= 0 && gTnS[i].wMute < 0) gTnS[i].mute = gTnJob.gotMute;
		if (gTnS[i].st != was && gTnS[i].st > TN_PROMPT) syslog(LOGN, "XPSSMC: TV on Wi-Fi: state %d", gTnS[i].st);
	}
	tnKick();
	if (!gTnBusy || gTnJob.slot != i) tnShow(i);   /* not at every step of a drag */
}
static void tnRead(const DdcScreen *s) {
	int i = tnSlot(s);
	if (i < 0 || !gTnS[i].tv.kind) return;
	gTnS[i].wRead = 1;
	tnKick();
}
static void tnReadAll(void) {                      /* the menu opens */
	for (int i = 0; i < ddc_count(); i++) {
		DdcScreen s;
		if (ddc_get(i, &s) == 0) tnRead(&s);
	}
}
static void tnVolume(const DdcScreen *s, int pct) {
	int i = tnSlot(s);
	if (i < 0 || !gTnS[i].tv.kind) return;
	gTnS[i].wStep = 0;
	gTnS[i].vol = gTnS[i].wVol = pct < 0 ? 0 : pct > 100 ? 100 : pct;
	if (gTnS[i].mute == 1 && pct > 0) gTnS[i].mute = gTnS[i].wMute = 0;
	tnKick();
}
static void tnMute(const DdcScreen *s, int on) {
	int i = tnSlot(s);
	if (i < 0 || !gTnS[i].tv.kind) return;
	gTnS[i].mute = gTnS[i].wMute = on != 0;
	tnKick();
}
/* a volume key (NX_KEYTYPE_SOUND_UP 0, _DOWN 1, MUTE 7) while the TV plays the Mac's sound: macOS can't turn that up or
   down itself. The TV shows its own volume bar */
static void tnKey(int code, int rep) {
	int n = ddc_count();
	for (int k = 0; k < n; k++) {
		DdcScreen s;
		if (ddc_get(k, &s) != 0 || !tnHas(&s) || !tvFind(s.name, n == 1)) continue;
		int i = tnSlot(&s);
		if (code == 7) { if (!rep) gTnS[i].wMute = gTnS[i].wMute == 2 ? -1 : 2; }
		else if (gTnS[i].wStep < 20 && gTnS[i].wStep > -20) gTnS[i].wStep += code ? -2 : 2;
		tnKick();
		return;
	}
}
static void tnHush(void) {                         /* sleep, switched out, quit: the line is closed, nothing waits */
	tnDrop();
	gTnStop = 1;
	if (gTnQ) dispatch_async_f(gTnQ, 0, tnAsleep);
}
static void tnNote(void) {                         /* the pane's wish, taken once and only while it is new */
	static char seen[32];
	char b[200], n[32], *p = b;
	twSync();
	if (!twGet("Ask", b, sizeof b)) return;
	char *sec = twField(&p), *cnt = twField(&p), *vms = twField(&p), *verb = twField(&p), *arg = twField(&p);
	double t = 0, now = CFAbsoluteTimeGetCurrent();
	snprintf(n, sizeof n, "%s.%s", sec, cnt);
	if (!strcmp(n, seen)) return;
	snprintf(seen, sizeof seen, "%s", n);
	for (; *sec >= '0' && *sec <= '9'; sec++) t = t * 10 + (*sec - '0');
	if (t < now - 15 || t > now + 15 || gDdcOff || !gDdcOn) return;
	DdcScreen s;
	int i = -1, v = 0;
	for (int k = 0; i < 0 && k < ddc_count(); k++) {   /* only for a screen that is there */
		char q[40];
		if (ddc_get(k, &s) != 0) continue;
		twKey("", &s, q, sizeof q);
		if (!strcmp(q + 1, vms)) i = tnSlotV(vms);
	}
	if (i < 0) return;
	for (const char *c = arg; *c >= '0' && *c <= '9' && v < 1000; c++) v = v * 10 + (*c - '0');
	if (*verb == 'v') tnVolume(&s, v);
	else if (*verb == 'm') tnMute(&s, v);
	else if (*verb == 'r') tnRead(&s);
	else if (*verb == 'f') {
		if (!gTnBusy || !gTnJob.find || gTnJob.slot != i) gTnS[i].wFind = 1;
		gTnS[i].st = TN_LOOKING;
		tnShow(i);
	} else if (*verb == 'p') {
		gTnS[i].wFind = !gTnBusy || !gTnJob.find || gTnJob.slot != i;   /* not one of the last search (this app was started again): look again */
		gTnS[i].st = TN_LOOKING;
		for (int k = 0; k < gTnListN; k++) {
			const TnTv *f = &gTnList[k];
			if (strcmp(f->id[0][0] ? f->id[0] : f->id[1], arg)) continue;
			gTnS[i].next = *f;
			gTnS[i].wPair = 1;
			gTnS[i].wFind = 0;
		}
		tnShow(i);
	} else if (*verb == 'x') {
		if (gTnBusy && gTnJob.slot == i) gTnStop = 1;
		gTnS[i].wVol = gTnS[i].wMute = gTnS[i].vol = gTnS[i].mute = -1;
		gTnS[i].wRead = gTnS[i].wStep = gTnS[i].wFind = gTnS[i].wPair = 0;
		memset(&gTnS[i].tv, 0, sizeof gTnS[i].tv);
		memset(gTnS[i].key, 0, sizeof gTnS[i].key);
		gTnS[i].st = TN_IDLE;
		tnSaveTv(i);
		tnShow(i);
		ddcTvMain(0);
	}
	tnKick();
}
#else                                              /* 32-bit: not offered */
static int tnHas(const DdcScreen *s) { return 0; }
static int tnPct(const DdcScreen *s) { return 0; }
static int tnMuted(const DdcScreen *s) { return 0; }
static void tnVolume(const DdcScreen *s, int pct) {}
static void tnMute(const DdcScreen *s, int on) {}
static void tnReadAll(void) {}
static void tnHush(void) {}
static void tnKey(int code, int rep) {}
static void tnNote(void) {}
#endif
