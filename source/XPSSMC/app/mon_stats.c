/* Acer 5920G Monitor 1.8 - system statistics (see mon_stats.h). libSystem (Mach host calls, getifaddrs, statvfs) and
 * IOKit only; state between calls (previous CPU ticks / byte counters) is kept here, so one caller per process. */
#include "mon_sys.h"
#include "mon_stats.h"

static uint32_t prevTicks[MON_MAXCPU][4];
static int haveTicks;
static struct { char name[12]; uint32_t rx, tx; unsigned long long rxT, txT; } prevNet[MON_MAXNET];
static int prevNets;
static double prevTime;

static void cpuLoad(MonStats *s) {
	uint32_t n = 0, cnt = 0;
	int *info = 0;
	uint32_t host = mach_host_self();
	for (int i = 0; i < MON_MAXCPU; i++)
		s->cpu_pct[i] = MON_NA;
	s->ncpu = 0;
	if (host_processor_info(host, 2 /* PROCESSOR_CPU_LOAD_INFO */, &n, &info, &cnt) == 0 && info) {
		if (n > MON_MAXCPU) n = MON_MAXCPU;
		s->ncpu = (int)n;
		for (uint32_t c = 0; c < n; c++) {
			uint32_t *t = (uint32_t *)info + c * 4;            /* user, system, idle, nice */
			if (haveTicks) {
				uint32_t d[4], tot = 0;
				for (int k = 0; k < 4; k++) { d[k] = t[k] - prevTicks[c][k]; tot += d[k]; }
				if (tot)
					s->cpu_pct[c] = (int)(((unsigned long long)(tot - d[2]) * 100 + tot / 2) / tot);
			}
			for (int k = 0; k < 4; k++) prevTicks[c][k] = t[k];
		}
		haveTicks = 1;
		vm_deallocate(mach_task_self_, (uintptr_t)info, (uintptr_t)cnt * sizeof(int));
	}
	mach_port_deallocate(mach_task_self_, host);
}

static void memory(MonStats *s) {
	uint32_t vm[15], cnt = 15, host = mach_host_self();
	long long page = 4096, v = 0;
	size_t len = sizeof(v);
	s->mem_used = s->mem_comp = 0;
	s->mem_total = s->mem_wired = s->mem_active = s->mem_inactive = s->mem_free = 0;
	s->swap_used = s->swap_total = 0;
	if (sysctlbyname("hw.memsize", &v, &len, 0, 0) == 0)
		s->mem_total = v;
	len = sizeof(v); v = 0;
	if (sysctlbyname("hw.pagesize", &v, &len, 0, 0) == 0 && v >= 4096)
		page = v;
	memset(vm, 0, sizeof(vm));
	if (host_statistics(host, 2 /* HOST_VM_INFO */, (int *)vm, &cnt) == 0) {
		/* free, active, inactive, wire, ... */
		s->mem_free = (long long)vm[0] * page;
		s->mem_active = (long long)vm[1] * page;
		s->mem_inactive = (long long)vm[2] * page;
		s->mem_wired = (long long)vm[3] * page;
	}
	/* 1210k (UI lesson 5): HOST_VM_INFO64 (10.9+): app memory = internal - purgeable, + wired + compressor pages */
	s->mem_used = s->mem_comp = 0;
	uint32_t v64[38], c64 = 38;
	memset(v64, 0, sizeof(v64));
	if (host_statistics64(host, 4 /* HOST_VM_INFO64 */, (int *)v64, &c64) == 0 && c64 >= 37) {
		long long wire = v64[3], purg = v64[22], comp = v64[32], intl = v64[35];
		long long app = intl > purg ? intl - purg : 0;
		s->mem_comp = comp * page;
		s->mem_used = (app + wire + comp) * page;
	}
	mach_port_deallocate(mach_task_self_, host);
	struct { unsigned long long total, avail, used; uint32_t pagesize; int enc; } sw;
	len = sizeof(sw);
	memset(&sw, 0, sizeof(sw));
	if (sysctlbyname("vm.swapusage", &sw, &len, 0, 0) == 0) {
		s->swap_used = (long long)sw.used;
		s->swap_total = (long long)sw.total;
	}
}

static void misc(MonStats *s) {
	struct mon_statvfs fs;
	double la[3] = {0, 0, 0};
	struct { long sec; int usec; } bt = {0, 0};
	size_t len = sizeof(bt);
	s->disk_total = s->disk_free = 0;
	memset(&fs, 0, sizeof(fs));
	if (statvfs("/", &fs) == 0) {
		s->disk_total = (long long)fs.f_blocks * (long long)fs.f_frsize;
		s->disk_free = (long long)fs.f_bavail * (long long)fs.f_frsize;
	}
	int n = getloadavg(la, 3);
	for (int i = 0; i < 3; i++)
		s->load100[i] = i < n ? (int)(la[i] * 100.0 + 0.5) : MON_NA;
	s->uptime_s = 0;
	if (sysctlbyname("kern.boottime", &bt, &len, 0, 0) == 0 && bt.sec > 0)
		s->uptime_s = (long long)(CFAbsoluteTimeGetCurrent() + 978307200.0) - (long long)bt.sec;
	if (s->uptime_s < 0) s->uptime_s = 0;
}

static CFTypeRef dget(CFDictionaryRef d, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k ? CFDictionaryGetValue(d, k) : 0;
	if (k) CFRelease(k);
	return v;
}
static long long dnum(CFDictionaryRef d, const char *key) {
	CFTypeRef v = dget(d, key);
	long long x = -1;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &x))
		return -1;
	return x;
}
static CFTypeRef eprop(io_object_t e, const char *key) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k ? IORegistryEntryCreateCFProperty(e, k, 0, 0) : 0;
	if (k) CFRelease(k);
	return v;
}

/* the accelerator's own counters (GeForce / ATI / Intel drivers publish "PerformanceStatistics"); the busiest one wins */
static void gpu(MonStats *s) {
	io_object_t it = 0, e;
	s->gpu_pct = s->gpu_mem_pct = MON_NA;
	s->vram_used = s->vram_free = -1;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IOAccelerator"), &it) != 0 || !it)
		return;
	while ((e = IOIteratorNext(it)) != 0) {
		CFTypeRef p = eprop(e, "PerformanceStatistics");
		if (p && CFGetTypeID(p) == CFDictionaryGetTypeID()) {
			CFDictionaryRef d = (CFDictionaryRef)p;
			long long u = dnum(d, "GPU Core Utilization"), dv = dnum(d, "Device Utilization %");
			long long mu = dnum(d, "GPU Memory Utilization"), vu = dnum(d, "vramUsedBytes"), vf = dnum(d, "vramFreeBytes");
			int pct = u >= 0 ? (int)((u + 5000000) / 10000000) : dv >= 0 ? (int)dv : MON_NA;      /* 10^9 = 100 % */
			if (pct != MON_NA && pct > 100) pct = 100;
			if (pct != MON_NA && (s->gpu_pct == MON_NA || pct > s->gpu_pct)) s->gpu_pct = pct;
			if (mu >= 0) { int m = (int)((mu + 5000000) / 10000000); s->gpu_mem_pct = m > 100 ? 100 : m; }
			if (vu >= 0 && vf >= 0 && vu + vf > 0) { s->vram_used = vu; s->vram_free = vf; }
			else if (s->vram_used < 0 && (vu = dnum(d, "inUseSysMemoryBytes")) > 0) s->vram_used = vu;   /* gpumenu1: Intel, shared memory */
		}
		if (p) CFRelease(p);
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
}

/* link state / speed / WiFi-or-not of a BSD interface, from its IONetworkController */
static void netCtl(MonNet *nw) {
	io_object_t it = 0, e;
	nw->link = MON_NA; nw->mbit = 0; nw->wifi = 0;
	if (IOServiceGetMatchingServices(0, (CFDictionaryRef)IOServiceMatching("IONetworkInterface"), &it) != 0 || !it)
		return;
	while ((e = IOIteratorNext(it)) != 0) {
		char bsd[16] = "";
		CFTypeRef b = eprop(e, "BSD Name");
		if (b && CFGetTypeID(b) == CFStringGetTypeID())
			CFStringGetCString((CFStringRef)b, bsd, sizeof(bsd), kCFStringEncodingUTF8);
		if (b) CFRelease(b);
		if (bsd[0] && !strcmp(bsd, nw->name)) {
			io_object_t ctl = 0;
			nw->wifi = IOObjectConformsTo(e, "IO80211Interface") ? 1 : 0;
			if (IORegistryEntryGetParentEntry(e, "IOService", &ctl) == 0 && ctl) {
				CFTypeRef st = eprop(ctl, "IOLinkStatus"), sp = eprop(ctl, "IOLinkSpeed");
				long long x = 0;
				if (st && CFGetTypeID(st) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)st, kCFNumberSInt64Type, &x))
					nw->link = (x & 1) ? ((x & 2) ? 1 : 0) : MON_NA;      /* bit 0 valid, bit 1 active */
				x = 0;
				if (sp && CFGetTypeID(sp) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)sp, kCFNumberSInt64Type, &x))
					nw->mbit = (int)(x / 1000000);
				if (st) CFRelease(st);
				if (sp) CFRelease(sp);
				if (IOObjectConformsTo(ctl, "IO80211Controller"))
					nw->wifi = 1;
				IOObjectRelease(ctl);
			}
			IOObjectRelease(e);
			break;
		}
		IOObjectRelease(e);
	}
	IOObjectRelease(it);
}

/* acc1: 64-bit byte counters of every interface (if_msghdr2 + if_data64, sysctl CTL_NET PF_ROUTE 0 0 NET_RT_IFLIST2 0):
   header 32 bytes, if_data64 128 (ibytes +64, obytes +72), then the interface's sockaddr_dl (name) at +160 */
extern void *dlsym(void *handle, const char *symbol);
static struct { char name[12]; unsigned long long rx, tx; } n64[16];
static int n64n;
static void net64Load(void) {
	static int (*sc)(int *, unsigned, void *, size_t *, void *, size_t);
	static char buf[65536];
	int mib[6] = {4, 17, 0, 0, 6, 0};
	size_t len = sizeof(buf);
	n64n = 0;
	if (!sc)
		sc = (int (*)(int *, unsigned, void *, size_t *, void *, size_t))dlsym((void *)-2, "sysctl");
	if (!sc || sc(mib, 6, buf, &len, 0, 0) != 0)
		return;
	for (size_t o = 0; o + 4 <= len && n64n < 16; ) {
		const unsigned char *m = (const unsigned char *)buf + o;
		unsigned ml = m[0] | m[1] << 8;
		if (ml < 4 || o + ml > len)
			break;
		if (m[3] == 0x12 && ml >= 160 + 8) {       /* RTM_IFINFO2, with its sockaddr_dl */
			const unsigned char *d = m + 160;
			unsigned nl = d[5];
			if (d[1] == 18 && nl > 0 && nl < sizeof(n64[0].name) && 8 + nl <= (unsigned)d[0] && 160 + (unsigned)d[0] <= ml) {
				memcpy(n64[n64n].name, d + 8, nl);
				n64[n64n].name[nl] = 0;
				memcpy(&n64[n64n].rx, m + 32 + 64, 8);
				memcpy(&n64[n64n].tx, m + 32 + 72, 8);
				n64n++;
			}
		}
		o += ml;
	}
}
static unsigned long long prev64[MON_MAXNET][2];
static char prev64n[MON_MAXNET][12];
static int prev64c;

static void network(MonStats *s) {
	struct mon_ifaddrs *list = 0, *a;
	double now = CFAbsoluteTimeGetCurrent(), dt = prevTime > 0 ? now - prevTime : 0;
	s->nnet = 0;
	if (getifaddrs(&list) != 0 || !list)
		return;
	net64Load();
	/* pass 1: Ethernet-type link-level entries named en* (AF_LINK 18, IFT_ETHER 6) */
	for (a = list; a && s->nnet < MON_MAXNET; a = a->ifa_next) {
		const unsigned char *sa = a->ifa_addr, *d = a->ifa_data;
		if (!sa || sa[1] != 18 || !a->ifa_name || a->ifa_name[0] != 'e' || a->ifa_name[1] != 'n' || !d)
			continue;
		if (sa[4] != 6 || sa[6] != 6)                         /* sdl_type, sdl_alen */
			continue;
		MonNet *nw = &s->net[s->nnet++];
		memset(nw, 0, sizeof(*nw));
		snprintf(nw->name, sizeof(nw->name), "%s", a->ifa_name);
		const unsigned char *m = sa + 8 + sa[5];              /* after sdl_nlen name bytes */
		snprintf(nw->mac, sizeof(nw->mac), "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
		uint32_t rx, tx;
		memcpy(&rx, d + 40, 4);                               /* if_data.ifi_ibytes / ifi_obytes */
		memcpy(&tx, d + 44, 4);
		nw->rx_rate = nw->tx_rate = MON_NA;
		nw->rx = rx; nw->tx = tx;
		for (int i = 0; i < prevNets; i++)
			if (!strcmp(prevNet[i].name, nw->name)) {
				uint32_t drx = rx - prevNet[i].rx, dtx = tx - prevNet[i].tx;      /* 32-bit wrap handled by the subtraction */
				nw->rx = prevNet[i].rxT + drx;
				nw->tx = prevNet[i].txT + dtx;
				if (dt > 0.2) {
					nw->rx_rate = (int)((double)drx / dt);
					nw->tx_rate = (int)((double)dtx / dt);
				}
			}
		for (int j = 0; j < n64n; j++)                     /* acc1: the 64-bit counters, when the kernel gave them */
			if (!strcmp(n64[j].name, nw->name)) {
				nw->rx = n64[j].rx; nw->tx = n64[j].tx;
				nw->rx_rate = nw->tx_rate = MON_NA;
				for (int i = 0; i < prev64c; i++)
					if (!strcmp(prev64n[i], nw->name) && dt > 0.2 && nw->rx >= prev64[i][0] && nw->tx >= prev64[i][1]) {
						nw->rx_rate = (int)((double)(nw->rx - prev64[i][0]) / dt);
						nw->tx_rate = (int)((double)(nw->tx - prev64[i][1]) / dt);
					}
				break;
			}
		netCtl(nw);
	}
	/* pass 2: IPv4 addresses (AF_INET 2) */
	for (a = list; a; a = a->ifa_next) {
		const unsigned char *sa = a->ifa_addr;
		if (!sa || sa[1] != 2 || !a->ifa_name)
			continue;
		for (int i = 0; i < s->nnet; i++)
			if (!strcmp(s->net[i].name, a->ifa_name) && !s->net[i].ip[0])
				snprintf(s->net[i].ip, sizeof(s->net[i].ip), "%u.%u.%u.%u", sa[4], sa[5], sa[6], sa[7]);
	}
	freeifaddrs(list);
	prevNets = s->nnet;
	for (int i = 0; i < s->nnet; i++) {
		snprintf(prevNet[i].name, sizeof(prevNet[i].name), "%s", s->net[i].name);
		prevNet[i].rx = (uint32_t)s->net[i].rx; prevNet[i].tx = (uint32_t)s->net[i].tx;
		prevNet[i].rxT = s->net[i].rx; prevNet[i].txT = s->net[i].tx;
	}
	prev64c = s->nnet;
	for (int i = 0; i < s->nnet; i++) {
		snprintf(prev64n[i], sizeof(prev64n[i]), "%s", s->net[i].name);
		prev64[i][0] = s->net[i].rx; prev64[i][1] = s->net[i].tx;
	}
	prevTime = now;
}

void mon_stats_part(MonStats *s, int what) {       /* menumerge1: the parts left out keep their last values */
	if (what & MON_STATS_BASE) {
		cpuLoad(s);
		memory(s);
		misc(s);
	}
	if (what & MON_STATS_GPU) gpu(s);
	if (what & MON_STATS_NET) network(s);
}
void mon_stats(MonStats *s) { mon_stats_part(s, MON_STATS_BASE | MON_STATS_GPU | MON_STATS_NET); }

void mon_bytes(long long v, char *out, size_t n) {
	if (v < 0) { snprintf(out, n, "\xE2\x80\x94"); return; }
	if (v >= 10LL * 1024 * 1024 * 1024) { long long t = (v * 10 + (1LL << 29)) >> 30; snprintf(out, n, "%lld.%lld GB", t / 10, t % 10); }
	else if (v >= 1024LL * 1024 * 1024) { long long t = (v * 100 + (1LL << 29)) >> 30; snprintf(out, n, "%lld.%02lld GB", t / 100, t % 100); }
	else if (v >= 1024 * 1024) snprintf(out, n, "%lld MB", (v + (1 << 19)) >> 20);
	else snprintf(out, n, "%lld KB", (v + 512) >> 10);
}

void mon_rate(int b, char *out, size_t n) {
	if (b == MON_NA || b < 0) { snprintf(out, n, "\xE2\x80\x94"); return; }
	if (b >= 1024 * 1024) { int t = (int)(((long long)b * 10 + (1 << 19)) >> 20); snprintf(out, n, "%d.%d MB/s", t / 10, t % 10); }
	else snprintf(out, n, "%d KB/s", (b + 512) >> 10);
}

void mon_duration(long long s, char *out, size_t n) {
	long long d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
	if (s <= 0) snprintf(out, n, "\xE2\x80\x94");
	else if (d) snprintf(out, n, "%lld d %lld h", d, h);
	else if (h) snprintf(out, n, "%lld h %lld min", h, m);
	else snprintf(out, n, "%lld min", m);
}
