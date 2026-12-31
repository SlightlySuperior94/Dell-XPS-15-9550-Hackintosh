/* xps_preview.inc - XPSSMC pane 2.9.x: the Debug-view Preview, ported from AspireSMC (16 Dec 2026, owner
   ). A preview swaps in a made-up XPS 15 9550: its identity
   (gSys), XPSSMC readings (gR), statistics (gX) and SD reader, for a chosen macOS, EFI config and scenario, so the pane
   can be judged without taking it to each install. It stays on through Simple, Full and Debug view and every tab until
   "This Laptop" is picked again in Debug view. Read-only: a transparent shield lies over the tab area (the tabs and the
   USB-C / SD Card page switch still work); nothing is read from or sent to the laptop. Sound and the hibernate line
   stay this laptop's own (shielded). Included by XPSSMCPane.c after the tab builders. */

enum { PVOS_104, PVOS_105, PVOS_106, PVOS_109, PVOS_1015, PVOS_11, PVOS_12, PVOS_13, PVOS_14, PVOS_15, PVOS_26, PVOS_COUNT };
static const struct { const char *name, *ver, *build, *kernel; int darwin; } kPvOs[PVOS_COUNT] = {
	/* pv13 (owner 16 Dec): every era of the device pages (NATIVE-PANES.md E0-E3), also ones this laptop can't run */
	{"Mac OS X 10.4.11 Tiger (preview only)", "10.4.11", "8S2167", "Darwin 8.11.1 i386", 8},
	{"Mac OS X 10.5.8 Leopard (preview only)", "10.5.8", "9L31a", "Darwin 9.8.0 i386", 9},
	{"Mac OS X 10.6.8 Snow Leopard (preview only)", "10.6.8", "10K549", "Darwin 10.8.0 x86_64", 10},
	{"OS X 10.9.5 Mavericks (preview only)", "10.9.5", "13F1911", "Darwin 13.4.0 x86_64", 13},
	{"macOS 10.15.7 Catalina", "10.15.7", "19H2", "Darwin 19.6.0 x86_64", 19},
	{"macOS 11.7 Big Sur", "11.7.10", "20G1427", "Darwin 20.6.0 x86_64", 20},
	{"macOS 12.7 Monterey", "12.7.6", "21H1320", "Darwin 21.6.0 x86_64", 21},
	{"macOS 13.7 Ventura", "13.7", "22H123", "Darwin 22.6.0 x86_64", 22},
	{"macOS 14.7 Sonoma", "14.7", "23H124", "Darwin 23.6.0 x86_64", 23},
	{"macOS 15.1 Sequoia", "15.1", "24B83", "Darwin 24.1.0 x86_64", 24},
	{"macOS 26.1 Tahoe", "26.1", "25B78", "Darwin 25.1.0 x86_64", 25},
};
/* EFI config (Install XPS EFI's choices): cfg = what NVRAM would name, tb = Thunderbolt test stage, dbg = DEBUG OpenCore */
static const struct { const char *name, *cfg, *args, *tables; int tb, dbg; } kPvCfg[] = {
	{"Main config", "main", "", "", 0, 0},
	{"Debug (verbose start)", "main", "-v keepsyms=1 debug=0x100", "", 0, 1},
	{"Graphics test: render control off", "main (graphics: norps)", "", "", 0, 0},
	{"Graphics test: newer brightness fix", "main (graphics: blt)", "", "", 0, 0},
	{"Thunderbolt (older test)", "main (thunderbolt: 2)", "", "TBDBG TBHP", 2, 0},
	{"Thunderbolt on", "main (thunderbolt: 4)", "", "TBDBG TBHP TBNAT", 4, 0},
	{"Safe boot", "main", "-x", "", 0, 0},
};
#define PV_NCFG ((int)(sizeof(kPvCfg) / sizeof(kPvCfg[0])))
enum { SC_NORMAL, SC_BUSY, SC_IDLE, SC_BATTERY, SC_LOWBAT, SC_CHARGING, SC_RADIOS, SC_LIGHTS, SC_COUNT };
static const char *const kPvScen[SC_COUNT] = {"Normal use, on the adapter", "Busy and hot (slowing itself)", "Idle and cool",
	"On battery", "Low battery (8 %)", "Charging", "Radios off", "Lights off"};
typedef struct {
	const char *menu, *cpu, *gpu, *what, *model, *sig;   /* pv9: + SMBIOS model, CPU signature */
	int os, cores, threads, mhz, memGB, l3KB, batDesign, batWh, panel4k, sdCard;
	int grp, mc, l2KB, tb, reader, fans, adapterW, year, vramMB, touch;   /* pv9: tb 0 none / 2 TB2 / 3 TB3; reader 0 / 1 SD / 2 microSD */
} PvMachine;
#include "xps_pvmach.inc"                      /* pv9: 31 XPS / Precision machines + every other laptop (grp 1) */
#define PV_CUSTOM 1000                          /* the menu's "Custom Preview…" item */
#define PV_OTHER 1001                           /* pv9: the menu's item for a previewed "Other laptops" machine */
static int gPreview;                             /* the previewed machine (kPvMach), 0 = this laptop */
static struct { int os, cfg, scen; double t0; } gPv;
/* pv13: the macOS the device pages are laid out for: the previewed one, else this laptop's (eras as NATIVE-PANES.md:
   0 = 10.4-10.5, 1 = 10.6, 2 = 10.7-12, 3 = 13-26) */
static int liveDarwinX(void);
/* ddc1h (review F3): set while a page that eraRefresh does not rebuild is made, so one first opened during a preview
   still gets this laptop's own look (as when every tab was made before a preview could start) */
static int gLiveBuild;
static int uiDarwin(void) { return gPreview && !gLiveBuild ? kPvOs[gPv.os].darwin : liveDarwinX(); }
static int uiEra(void) { int d = uiDarwin(); return d <= 9 ? 0 : d == 10 ? 1 : d <= 21 ? 2 : 3; }
static void eraRefresh(void);
static int gEraBuilt;                              /* ddc1h (review F2): the look eraRefresh last gave the pages; set in loadMainView */
static MonSysInfo gSysLive;                      /* this laptop's identity while a preview shows */
static id gLayoutPopup, gLayoutLabel, gShield, gSheetBtn;
static char gLiveName[40] = "This Laptop";
static const PvMachine *pvM(void) {               /* pv9: with a typical laptop's values where a spec is not built in */
	static PvMachine c;
	if (gPreview <= 0 || gPreview >= PV_N)
		return 0;
	c = kPvMach[gPreview];
	if (!c.cpu) c.cpu = "Not built in", c.gpu = "Not built in", c.cores = 2, c.threads = 4, c.mhz = 2400, c.memGB = 8,
		c.l3KB = 3072, c.l2KB = 256, c.batDesign = 4200, c.batWh = 48, c.reader = 1, c.fans = 1, c.adapterW = 65, c.year = 2014;
	if (!c.model) c.model = "MacBookPro11,1";
	if (!c.sig) c.sig = "";
	if (!c.fans) c.fans = 1;
	if (!c.adapterW) c.adapterW = 90;
	if (!c.year) c.year = 2016;
	if (!c.vramMB) c.vramMB = 1536;
	if (!c.l2KB && !strstr(c.cpu, "Core 2")) c.l2KB = 256;
	return &c;
}

static unsigned gPvSeed = 20261216u;
static int pvRand(int n) { gPvSeed = gPvSeed * 1103515245u + 12345u; return n > 0 ? (int)((gPvSeed >> 16) % (unsigned)n) : 0; }
static int pvWave(int period, int amp) {         /* a slow triangle wave, so graphs move */
	int t = (int)(CFAbsoluteTimeGetCurrent() / 2.0) % (period > 1 ? period : 2), h = period / 2 > 0 ? period / 2 : 1;
	return (t < h ? t : period - t) * amp / h;
}
static int pvSecs(void) { double s = CFAbsoluteTimeGetCurrent() - gPv.t0; return s > 0 ? (int)s : 0; }

static void pvSys(MonSysInfo *s) {
	const PvMachine *m = pvM();
	if (!m)
		return;
	*s = gSysLive;                                 /* the laptop's own id (lap, hb_sub, picture) stays */
	snprintf(s->os_ver, sizeof(s->os_ver), "%s", kPvOs[gPv.os].ver);
	snprintf(s->os_build, sizeof(s->os_build), "%s", kPvOs[gPv.os].build);
	snprintf(s->kernel, sizeof(s->kernel), "%s", kPvOs[gPv.os].kernel);
	snprintf(s->model, sizeof(s->model), "%s", m->model);
	snprintf(s->cpu, sizeof(s->cpu), "%s", m->cpu);
	snprintf(s->gpu, sizeof(s->gpu), "%s", m->gpu);
	snprintf(s->oc, sizeof(s->oc), "%s", kPvCfg[gPv.cfg].dbg ? "1.0.9 DEBUG" : "1.0.9 RELEASE");
	snprintf(s->cfg, sizeof(s->cfg), "%s", kPvCfg[gPv.cfg].cfg);
	snprintf(s->smc, sizeof(s->smc), "1.5.15");
	s->smc_loaded = 1;
	snprintf(s->bootargs, sizeof(s->bootargs), "%s", kPvCfg[gPv.cfg].args);
	snprintf(s->cpusig, sizeof(s->cpusig), "%s", m->sig);
	s->vram_mb = m->vramMB;
	s->ncpu = m->threads;
	s->cores = m->cores;
	s->l2_kb = m->l2KB;
	s->l3_kb = m->l3KB;
	s->microcode = m->mc;
	s->mem_bytes = (long long)m->memGB << 30;
}

static void pvReadings(MonReadings *r) {
	const PvMachine *m = pvM();
	mon_clear(r);
	if (!m)
		return;
	int sc = gPv.scen, busy = sc == SC_BUSY, idle = sc == SC_IDLE;
	int onBat = sc == SC_BATTERY || sc == SC_LOWBAT, chg = sc == SC_CHARGING;
	int load = busy ? 880 + pvWave(20, 100) : idle ? 20 + pvWave(30, 30) : 160 + pvWave(40, 220);
	int t0 = busy ? 92 : idle ? 41 : onBat ? 52 : 58;
	r->have_smc = 1;
	for (int k = 0; k < 2; k++) {
		r->cpu_t[k] = t0 + pvWave(24, busy ? 6 : 8) + k;
		r->cpu_busy_pm[k] = load - 40 * k;
		r->cpu_mhz[k] = busy ? (m->mhz * 108 / 100) : idle ? 800 : onBat ? 1600 + pvWave(30, 800) : 2200 + pvWave(30, 1000);
		r->cpu_ratio[k] = r->cpu_mhz[k] / 10;
		r->cpu_mhz_max[k] = m->mhz + 900;
		r->ida_s[k] = busy ? 1 : 0;
	}
	r->tcc_s = busy;
	r->prochot_s = 0;
	r->cpu_nominal_khz = m->mhz * 1000;
	r->tjmax = 100;
	r->plimit = busy ? 2 : 0;
	r->gpu_t = t0 - 4 + pvWave(30, 4);
	r->ec_t = t0 - 6;
	r->amb_t = idle ? 31 : 38;
	r->mem_t = t0 - 12;
	r->fan_rpm = busy ? 5100 + pvWave(10, 300) : idle ? 0 : 2300 + pvWave(30, 600);
	r->fan2_rpm = m->fans > 1 && r->fan_rpm ? r->fan_rpm - 120 : MON_NA;   /* pv9: one-fan laptops */
	r->fan_auto = 1;
	r->fan_mode = 0;
	r->bat_present = 1;
	r->bat_design = m->batDesign;
	r->bat_max = m->batDesign * 87 / 100;
	r->bat_cycles = 212;
	r->bat_temp_c100 = (onBat ? 3300 : 3050);
	r->bat_ac = !onBat;
	r->bat_charging = chg;
	int pct = sc == SC_LOWBAT ? 8 : onBat ? 64 - pvSecs() / 120 : chg ? 41 + pvSecs() / 60 : 100;
	pct = pct < 1 ? 1 : pct > 100 ? 100 : pct;
	r->bat_full = !onBat && !chg;
	r->bat_cur = r->bat_max * pct / 100;
	r->bat_mv = 11400 + pct * 15;
	r->bat_ma = onBat ? -(busy ? 4100 : 1450) : chg ? 3200 : 0;
	r->bat_time = onBat ? (sc == SC_LOWBAT ? 19 : 205) : chg ? 74 : MON_NA;
	r->bat_raw_cur = r->bat_cur;
	r->bat_raw_max = r->bat_max;
	r->bat_nominal = 11400;
	r->bat_adapter_w = onBat ? MON_NA : m->adapterW;
	r->bat_ncell = 3;
	for (int c = 0; c < 3; c++)
		r->bat_cell_mv[c] = r->bat_mv / 3 + c * 3;
	r->bat_mfg_date = (m->year - 1980) << 9 | 4 << 5 | 12;   /* SBS date: 12 Apr of the model year */
	r->wlan = sc == SC_RADIOS ? 0 : 1;
	r->bt = sc == SC_RADIOS ? 0 : 1;
	r->bright = sc == SC_LIGHTS ? 10 : onBat ? 55 : 80;
	r->ec_blvl = r->bright * 9 / 100;
	r->lid = 1;
	r->wakes = 3;
	r->wake_stage = 7;
	r->kbd_ok = 1;
	r->kbd_levels = 2;
	r->kbd_level = sc == SC_LIGHTS ? 0 : idle ? 1 : 2;
	r->kbd_tmo_bat = 10;
	r->kbd_tmo_ac = 60;
	r->kbd_map = 1;
	r->chg_modes = 0x1F;
	r->chg_mode = 3;                               /* Adaptive */
	r->chg_start = 50;
	r->chg_stop = 90;
	r->chg_limits = 1;
	r->bios_tokens = 1093;
	r->bios_n = XPS_BIOS_COUNT < (int)sizeof(r->bios) ? XPS_BIOS_COUNT : (int)sizeof(r->bios);
	for (int i = 0; i < r->bios_n; i++)            /* as Dell ships the BIOS: the first option, Off for these two */
		r->bios[i] = !strcmp(kXpsBios[i].name, "Block sleep") || !strcmp(kXpsBios[i].name, "Peak Shift") ? 1 : 0;
	r->sd_link = m->reader > 0;
	r->sd_card = m->sdCard;
	r->tb_present = m->tb == 3;                     /* pv9: Alpine/Titan Ridge only on the TB3 models */
	r->tb_test = kPvCfg[gPv.cfg].tb;
	snprintf(r->tb_tables, sizeof(r->tb_tables), "%s", kPvCfg[gPv.cfg].tables);
	snprintf(r->sata, sizeof(r->sata), "host LPM off");
	snprintf(r->gates, sizeof(r->gates), "%s", sc == SC_RADIOS ? "Wi-Fi off, Bluetooth off" : "Wi-Fi on, Bluetooth on");
}

static void pvStats(MonStats *x) {
	const PvMachine *m = pvM();
	memset(x, 0, sizeof(*x));
	if (!m)
		return;
	int sc = gPv.scen, busy = sc == SC_BUSY, idle = sc == SC_IDLE;
	x->ncpu = m->threads > MON_MAXCPU ? MON_MAXCPU : m->threads;
	for (int k = 0; k < x->ncpu; k++)
		x->cpu_pct[k] = busy ? 86 + pvRand(14) : idle ? 1 + pvRand(4) : 8 + pvRand(18) + pvWave(30, 12);
	x->mem_total = (long long)m->memGB << 30;
	x->mem_used = x->mem_total * (busy ? 82 : idle ? 38 : 61) / 100;
	x->mem_wired = x->mem_total / 7;
	x->mem_active = x->mem_used - x->mem_wired;
	x->mem_comp = busy ? x->mem_total / 10 : 0;
	x->mem_free = x->mem_total - x->mem_used;
	x->swap_total = busy ? 2LL << 30 : 0;
	x->swap_used = busy ? 700LL << 20 : 0;
	x->disk_total = 1000LL * 1000 * 1000 * 1000;
	x->disk_free = 412LL * 1000 * 1000 * 1000;
	x->load100[0] = busy ? 712 : idle ? 18 : 164;
	x->load100[1] = x->load100[0] * 9 / 10;
	x->load100[2] = x->load100[0] * 8 / 10;
	x->uptime_s = 3 * 86400 + 4 * 3600 + pvSecs();
	x->gpu_pct = busy ? 71 : idle ? 2 : 14 + pvWave(20, 10);
	x->gpu_mem_pct = busy ? 48 : 22;
	x->vram_used = (long long)(busy ? 980 : 420) << 20;
	x->vram_free = ((long long)m->vramMB << 20) - x->vram_used;
	x->nnet = 1;
	snprintf(x->net[0].name, sizeof(x->net[0].name), "en0");
	x->net[0].wifi = 1;
	x->net[0].link = sc == SC_RADIOS ? 0 : 1;
	x->net[0].mbit = sc == SC_RADIOS ? 0 : 867;
	snprintf(x->net[0].ip, sizeof(x->net[0].ip), "%s", sc == SC_RADIOS ? "" : "192.168.1.42");
	snprintf(x->net[0].mac, sizeof(x->net[0].mac), "a4:34:d9:12:34:56");
	x->net[0].rx_rate = sc == SC_RADIOS ? 0 : 20000 + pvRand(90000);
	x->net[0].tx_rate = sc == SC_RADIOS ? 0 : 3000 + pvRand(9000);
}

static void pvSd(MonSD *s) {
	const PvMachine *m = pvM();
	memset(s, 0, sizeof(*s));
	if (!m)
		return;
	s->found = m->reader > 0;                       /* pv9 */
	s->link_speed = 1;
	s->link_width = 1;
	s->link_up = 1;
	s->ejectable = 1;
	s->iommu = 1;
	snprintf(s->driver, sizeof(s->driver), "RealtekRTS525AController");
	snprintf(s->mapper, sizeof(s->mapper), "RTSX DMA Mapper");
	s->card = m->sdCard;
	s->speed_mode = m->sdCard ? 2 : MON_NA;
	s->init_fail = 0;
	s->media_bytes = m->sdCard ? 63864569856LL : 0;
	snprintf(s->media, sizeof(s->media), "%s", m->sdCard ? "disk4" : "");
	snprintf(s->xps_card, sizeof(s->xps_card), "%s", m->sdCard ? "ready at 50 MHz, 4-bit (SDR25)" : "");
	s->xps_fails = 0;
}

/* the pane's reads go through these: a preview's, else this laptop's */
static void pvRead(MonReadings *r) {
	if (gPreview)
		pvReadings(r);
	else
		mon_read(r);
}
static void pvStatsRead(MonStats *x) {
	if (gPreview)
		pvStats(x);
	else
		mon_stats(x);
}
static void pvSdRead(MonSD *s) {
	if (gPreview)
		pvSd(s);
	else
		mon_sd_read(s);
}

/* the shield (class XPSSMCShield, an NSButton): over the shown view while a preview runs, so no click reaches the
   laptop; the USB-C / SD Card page switch under it gets its clicks */
static CGFloat gShW, gShH;
static id shieldHit(id self, SEL _cmd, NSPoint p) {
	if (((BOOL (*)(id, SEL))objc_msgSend)(self, S("isHidden")))
		return 0;
	id sup = m0(self, "superview");
	NSPoint q = ((NSPoint (*)(id, SEL, NSPoint, id))objc_msgSend)(self, S("convertPoint:fromView:"), p, sup);
	if (q.x < 0 || q.y < 0 || q.x >= gShW || q.y >= gShH)
		return 0;
	id c = gUIs[gMode < 0 || gMode > 2 ? 0 : gMode].portsSeg;
	if (c && m0(c, "window") && !((BOOL (*)(id, SEL))objc_msgSend)(c, S("isHiddenOrHasHiddenAncestor"))) {
		id cs = m0(c, "superview");
		NSPoint r = ((NSPoint (*)(id, SEL, NSPoint, id))objc_msgSend)(cs, S("convertPoint:fromView:"), p, sup);
		if (((id (*)(id, SEL, NSPoint))objc_msgSend)(c, S("hitTest:"), r))
			return 0;                              /* the page switch below takes it */
	}
	return self;
}
static void shieldPlace(void) {                    /* over the shown view, on top of everything built since */
	if (!gShield || !gMain)
		return;
	NSRect r = gMode == 1 ? R(TAB_X, HEAD_H, TAB_W, TAB_H) : R(TAB_X + 2, HEAD_H + 30, TAB_W - 4, TAB_H - 34);
	gShW = r.size.width;
	gShH = r.size.height;
	ui_setFrame(gShield, r);
	m0(gShield, "removeFromSuperview");
	m1(gMain, "addSubview:", gShield);
	mBool(gShield, "setHidden:", gPreview == 0);
}

/* the right-hand header column, as AspireSMC's: view pop-up, Preview (Debug view, or while one runs), Menu Bar… just
   above the tabs; the header lines end 10 pt before the column */
static void hdrFit(void) {
	CGFloat r = PANE_W - 16;
	if (gModePopup)
		r = ui_rect(gModePopup, "frame").origin.x;
	if (gLayoutPopup && !((BOOL (*)(id, SEL))objc_msgSend)(gLayoutPopup, S("isHidden"))) {
		NSRect p = ui_rect(gLayoutPopup, "frame");
		p.origin.x = PANE_W - 16 - p.size.width;
		ui_setFrame(gLayoutPopup, p);
		NSRect l = ui_rect(gLayoutLabel, "frame");
		l.origin.x = p.origin.x;
		l.size.width = p.size.width;
		ui_setFrame(gLayoutLabel, l);
		if (p.origin.x < r)
			r = p.origin.x;
	}
	if (gSheetBtn) {
		NSRect b = ui_rect(gSheetBtn, "frame");
		b.origin.x = PANE_W - 16 - b.size.width;
		ui_setFrame(gSheetBtn, b);
		if (b.origin.x < r)
			r = b.origin.x;
	}
	id l[5] = {gNameLine, gHwLine, gOsLine, gEfiLine, gStatLine};
	for (int i = 0; i < 5; i++) {
		if (!l[i])
			continue;
		NSRect f = ui_rect(l[i], "frame");
		f.size.width = r - 10 - f.origin.x;
		ui_setFrame(l[i], f);
	}
}
static void pvPickerShow(void) {                   /* Debug view, or any view while a preview runs */
	int h = gMode != 2 && !gPreview;
	if (gLayoutPopup)
		mBool(gLayoutPopup, "setHidden:", h);
	if (gLayoutLabel)
		mBool(gLayoutLabel, "setHidden:", h);
	hdrFit();
}
static void pvMenuSync(void) {
	if (!gLayoutPopup)
		return;
	int other = gPreview > 0 && gPreview < PV_N && kPvMach[gPreview].grp;   /* pv9: an "Other laptops" machine */
	id oi = mIdx(m0(gLayoutPopup, "menu"), "itemWithTag:", PV_OTHER);
	if (oi) {
		setStr(oi, "setTitle:", other ? kPvMach[gPreview].menu : "Other Laptop");
		mBool(oi, "setHidden:", !other);
	}
	((BOOL (*)(id, SEL, long))objc_msgSend)(gLayoutPopup, S("selectItemWithTag:"), other ? (long)PV_OTHER : (long)gPreview);
}
static void pvNote(void) {
	const PvMachine *m = pvM();
	char t[480];
	if (!m)
		return;
	snprintf(t, sizeof(t), "Preview: %s" MID "%s" MID "%s" MID "%s", m->menu, kPvOs[gPv.os].name, kPvCfg[gPv.cfg].name,
		kPvScen[gPv.scen]);
	note(t);
	snprintf(t, sizeof(t), "Made-up data; the controls are read-only. Ends with Preview > %s.", gLiveName);
	setStr(gNote, "setToolTip:", t);
}
static void tchSync(void);
static void pvApply(void) {                         /* the shown values follow the new machine at once */
	for (int m = 0; m < 3; m++)
		memset(gValHash[m], 0, sizeof(gValHash[m]));
	headerLines();
	pvPickerShow();
	shieldPlace();
	pvMenuSync();
	eraRefresh();                                  /* pv13: the device pages take the previewed macOS's look */
	tchSync();                                     /* ddc1h: Touch Assist dims in a preview, comes back after it */
	refresh(gSelf, 0, 0);
}
static void pvStart(int mach, int os, int cfg, int sc) {
	if (mach <= 0 || mach >= PV_N)
		return;
	if (!gPreview)
		gSysLive = gSys;                           /* this laptop's identity, back with "This Laptop" */
	gPreview = mach;
	gPv.os = os < 0 || os >= PVOS_COUNT ? kPvMach[mach].os : os;
	gPv.cfg = cfg < 0 || cfg >= PV_NCFG ? 0 : cfg;
	gPv.scen = sc < 0 || sc >= SC_COUNT ? 0 : sc;
	gPv.t0 = CFAbsoluteTimeGetCurrent();
	pvSys(&gSys);
	pvApply();
	pvNote();
}
static void pvStop(void) {
	if (!gPreview)
		return;
	gPreview = 0;
	gSys = gSysLive;
	mon_sysinfo(&gSys);
	pvApply();
	setStr(gNote, "setToolTip:", "PrtScr opens this pane. Fn + PrtScr turns Wi-Fi on or off.");
	noteIdle();
}

/* Custom Preview…: machine, macOS, EFI config and scenario, as a sheet */
static id gPvSheet, gPvPop[4], gPvWhat, gPvGrp;   /* pv9: gPvGrp = Dell XPS and Precision / Other laptops */
static int gPvSheetIsSheet;
static void pvSheetClose(void) {
	if (!gPvSheet)
		return;
	if (gPvSheetIsSheet)
		m1(m0(C("NSApplication"), "sharedApplication"), "endSheet:", gPvSheet);
	m1(gPvSheet, "orderOut:", (id)0);
}
static int pvSheetPick(void) {                     /* pv9: the machine pop-up's items carry kPvMach indexes as tags */
	id it = m0(gPvPop[0], "selectedItem");
	return it ? (int)mGetLong(it, "tag") : 0;
}
static void pvSheetFill(int grp, int sel) {         /* pv9: the machines of one group */
	m0(gPvPop[0], "removeAllItems");
	for (int i = 1; i < PV_N; i++)
		if (kPvMach[i].grp == grp) {
			setStr(gPvPop[0], "addItemWithTitle:", kPvMach[i].menu);
			mLong(m0(gPvPop[0], "lastItem"), "setTag:", i);
		}
	if (!sel || !((BOOL (*)(id, SEL, long))objc_msgSend)(gPvPop[0], S("selectItemWithTag:"), (long)sel))
		mLong(gPvPop[0], "selectItemAtIndex:", 0);
}
static void pvSheetSync(void) {                    /* the machine's line and its usual macOS */
	int mach = pvSheetPick();
	if (mach <= 0 || mach >= PV_N)
		return;
	char t[96];
	snprintf(t, sizeof(t), "Its usual macOS (%s)", kPvOs[kPvMach[mach].os].name);
	setStr(mIdx(gPvPop[1], "itemAtIndex:", 0), "setTitle:", t);
	setStr(gPvWhat, "setStringValue:", kPvMach[mach].what);
}
static void pvSheetMach(id self, SEL _cmd, id sender) { pvSheetSync(); }
static void pvSheetGrp(id self, SEL _cmd, id sender) {   /* pv9 */
	pvSheetFill((int)mGetLong(gPvGrp, "indexOfSelectedItem") ? 1 : 0, 0);
	pvSheetSync();
}
static void pvSheetCancel(id self, SEL _cmd, id sender) {
	pvSheetClose();
	pvMenuSync();
}
static void pvSheetGo(id self, SEL _cmd, id sender) {
	int mach = pvSheetPick();
	int os = (int)mGetLong(gPvPop[1], "indexOfSelectedItem");
	int cfg = (int)mGetLong(gPvPop[2], "indexOfSelectedItem"), sc = (int)mGetLong(gPvPop[3], "indexOfSelectedItem");
	pvSheetClose();
	if (mach > 0 && mach < PV_N)
		pvStart(mach, os > 0 ? os - 1 : kPvMach[mach].os, cfg, sc);
	pvMenuSync();
}
static void pvCustom(void) {
	const CGFloat W = 470, H = 300;                   /* pv9: + Laptops row */
	if (!gPvSheet) {
		id v = flipView(R(0, 0, W, H));
		label(v, R(18, 14, W - 36, 18), "Custom Preview", 13.0, 1, uiTextColor(), 0);
		wrapped(v, R(18, 34, W - 36, 30), "Every reading is made up; nothing is read from or sent to this laptop.");
		static const char *gl[2] = {"Dell XPS and Precision", "Other laptops (Acer package and E6230)"};
		label(v, R(18, 72, 96, 17), "Laptops", 12.0, 0, uiSecondaryColor(), 1);
		gPvGrp = popup(v, R(122, 68, W - 140, 24), gl, 2, "pvSheetGrp:", 0);
		setStr(gPvGrp, "setToolTip:", "Which list the Laptop menu shows. Laptops without built-in specs use typical values.");
		static const char *lab[4] = {"Laptop", "macOS", "EFI config", "Scenario"};
		static const char *const ptip[4] = {"The laptop the preview pretends to be.",
			"The macOS version the preview pretends to run, with that version\xE2\x80\x99s look.",
			"Which start-up configuration the preview pretends to have started with.",
			"What the pretend laptop is doing: busy, idle, on battery and so on."};
		const char *items[16];
		for (int k = 0; k < 4; k++) {
			int n = 0;
			if (k == 0)
				items[n++] = kPvMach[1].menu;             /* pv9: pvSheetFill fills it per group */
			else if (k == 1) {
				items[n++] = "Its usual macOS";
				for (int i = 0; i < PVOS_COUNT; i++) items[n++] = kPvOs[i].name;
			} else if (k == 2)
				for (int i = 0; i < PV_NCFG; i++) items[n++] = kPvCfg[i].name;
			else
				for (int i = 0; i < SC_COUNT; i++) items[n++] = kPvScen[i];
			label(v, R(18, 104 + k * 32, 96, 17), lab[k], 12.0, 0, uiSecondaryColor(), 1);
			gPvPop[k] = popup(v, R(122, 100 + k * 32, W - 140, 24), items, n, "pvSheetMach:", 0);
			setStr(gPvPop[k], "setToolTip:", ptip[k]);
		}
		gPvWhat = keep(wrapped(v, R(122, 228, W - 140, 30), ""));
		id cancel = button(v, R(W - 214, H - 40, 96, 28), "Cancel", "pvSheetCancel:", 0);
		setStr(cancel, "setKeyEquivalent:", "\x1b");
		setStr(cancel, "setToolTip:", "Closes this sheet and leaves the preview as it was.");
		id go = button(v, R(W - 114, H - 40, 96, 28), "Preview", "pvSheetGo:", 0);
		setStr(go, "setKeyEquivalent:", "\r");
		setStr(go, "setToolTip:", "Starts the preview. End it with This Laptop in the header\xE2\x80\x99s Preview menu.");
		gPvSheet = ((id (*)(id, SEL, NSRect, unsigned long, unsigned long, BOOL))objc_msgSend)(m0(C("NSPanel"), "alloc"),
			S("initWithContentRect:styleMask:backing:defer:"), R(0, 0, W, H), 1UL, 2UL, 1);
		gPvSheet = keep(gPvSheet);
		mBool(gPvSheet, "setReleasedWhenClosed:", 0);
		setStr(gPvSheet, "setTitle:", "Custom Preview");
		m1(gPvSheet, "setContentView:", v);
		m0(v, "release");
	}
	int grp = gPreview > 0 && gPreview < PV_N ? kPvMach[gPreview].grp : 0;   /* pv9 */
	mLong(gPvGrp, "selectItemAtIndex:", grp);
	pvSheetFill(grp, gPreview);
	mLong(gPvPop[1], "selectItemAtIndex:", gPreview && gPv.os != kPvMach[gPreview].os ? gPv.os + 1 : 0);
	mLong(gPvPop[2], "selectItemAtIndex:", gPreview ? gPv.cfg : 0);
	mLong(gPvPop[3], "selectItemAtIndex:", gPreview ? gPv.scen : 0);
	pvSheetSync();
	id win = gMain ? m0(gMain, "window") : 0;
	gPvSheetIsSheet = win != 0;
	if (win)
		((void (*)(id, SEL, id, id, id, SEL, void *))objc_msgSend)(m0(C("NSApplication"), "sharedApplication"),
			S("beginSheet:modalForWindow:modalDelegate:didEndSelector:contextInfo:"), gPvSheet, win, (id)0, (SEL)0, (void *)0);
	else {
		m0(gPvSheet, "center");
		m1(gPvSheet, "makeKeyAndOrderFront:", (id)0);
	}
}
static void layoutPick(id self, SEL _cmd, id sender) {
	id it = m0(sender, "selectedItem");
	long k = it ? mGetLong(it, "tag") : 0;
	if (k == PV_CUSTOM || k == PV_OTHER) {
		pvMenuSync();                              /* the menu keeps showing what is previewed until Preview is pressed */
		pvCustom();
	} else if (k <= 0)
		pvStop();
	else
		pvStart((int)k, kPvMach[k].os, 0, 0);
}

/* the header column's controls (loadMainView, after the view pop-up) */
static void hdrMeasure(void) {                      /* ddc1h: the header controls as wide as their text, once in a window */
	static int done;
	if (done || !gMain || !m0(gMain, "window"))
		return;
	done = 1;
	m0(gModePopup, "sizeToFit");                   /* as wide as its longest item, right edge 16 pt from the pane's */
	NSRect pr = ui_rect(gModePopup, "frame"), nr = ui_rect(gNameLine, "frame");
	pr.origin.x = PANE_W - 16 - pr.size.width;
	ui_setFrame(gModePopup, pr);
	nr.size.width = pr.origin.x - 10 - nr.origin.x;   /* the machine line ends 10 pt before it */
	ui_setFrame(gNameLine, nr);
	CGFloat w = pr.size.width < 116 ? 116 : pr.size.width;
	ui_setFrame(gLayoutLabel, R(PANE_W - 16 - w, 66, w, 14));
	ui_setFrame(gSheetBtn, R(PANE_W - 16 - w, HEAD_H - 28, w, 24));
	m0(gLayoutPopup, "sizeToFit");                 /* the longest laptop name uncut */
	pr = ui_rect(gLayoutPopup, "frame");
	if (pr.size.width < w)
		pr.size.width = w;
	pr.origin.x = PANE_W - 16 - pr.size.width;
	ui_setFrame(gLayoutPopup, pr);
	pvPickerShow();
}
static void pvHeader(id view) {
	snprintf(gLiveName, sizeof(gLiveName), "This Laptop");
	NSRect mp = ui_rect(gModePopup, "frame");
	CGFloat w = mp.size.width < 116 ? 116 : mp.size.width;
	gLayoutLabel = keep(label(view, R(PANE_W - 16 - w, 66, w, 14), "Preview", 10.0, 0, uiSecondaryColor(), 1));
	gLayoutPopup = popup(view, R(PANE_W - 16 - w, 42, w, 22), 0, 0, "layoutPick:", 0);
	id menu = m0(gLayoutPopup, "menu");
	for (int i = 0; i < PV_N; i++) {
		if (kPvMach[i].grp)                         /* pv9: other laptops only in Custom Preview */
			continue;
		if (i > 1 && strncmp(kPvMach[i].menu, kPvMach[i - 1].menu, 6))   /* pv9: XPS 15 / XPS 13 / Precision */
			m1(menu, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
		setStr(gLayoutPopup, "addItemWithTitle:", i ? kPvMach[i].menu : gLiveName);
		mLong(m0(gLayoutPopup, "lastItem"), "setTag:", i);
		if (i == 0)
			m1(menu, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
	}
	setStr(gLayoutPopup, "addItemWithTitle:", "Other Laptop");   /* pv9: shows an "Other laptops" preview's name */
	mLong(m0(gLayoutPopup, "lastItem"), "setTag:", PV_OTHER);
	mBool(m0(gLayoutPopup, "lastItem"), "setHidden:", 1);
	m1(menu, "addItem:", m0(C("NSMenuItem"), "separatorItem"));
	setStr(gLayoutPopup, "addItemWithTitle:", "Custom Preview\xE2\x80\xA6");
	mLong(m0(gLayoutPopup, "lastItem"), "setTag:", PV_CUSTOM);
	pvMenuSync();
	setStr(gLayoutPopup, "setToolTip:", "Shows the pane as on another laptop, with made-up readings. Pick This Laptop to end it.");
	/* 16 Dec (owner): Menu Bar… where AspireSMC has it, just above the tabs on the right, in every view */
	gSheetBtn = keep(button(view, R(PANE_W - 16 - w, HEAD_H - 28, w, 24), "Settings\xE2\x80\xA6", "menuBarSheet:", 0));   /* pv5 (owner): Settings… */
	setStr(gSheetBtn, "setToolTip:", "Choose what the menu bar shows and how it looks, and keep the laptop awake.");
	gShield = keep(mRect(m0(C(objc_getClass("XPSSMCShield") ? "XPSSMCShield" : "NSButton"), "alloc"), "initWithFrame:",
		R(TAB_X + 2, HEAD_H + 30, TAB_W - 4, TAB_H - 34)));
	mBool(gShield, "setBordered:", 0);
	mBool(gShield, "setTransparent:", 1);
	setStr(gShield, "setTitle:", "");
	mBool(gShield, "setHidden:", 1);
}
static void pvRegister(void) {                     /* registerPane: the shield's class */
	if (objc_getClass("XPSSMCShield"))
		return;
	Class sh = objc_allocateClassPair((Class)objc_getClass("NSButton"), "XPSSMCShield", 0);
	if (!sh)
		return;
	class_addMethod(sh, S("hitTest:"), (IMP)shieldHit, "@@:{CGPoint=dd}");
	objc_registerClassPair(sh);
}
