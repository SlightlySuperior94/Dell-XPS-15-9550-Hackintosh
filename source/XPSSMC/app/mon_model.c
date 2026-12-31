/* Acer 5920G Monitor - menu text from MonReadings. Integer arithmetic only. */
#include "mon_model.h"

/* declared here, not from <stdio.h> / <string.h>: the Mac build has no SDK headers (libSystem provides both) */
extern int snprintf(char *str, size_t size, const char *format, ...);
extern char *strstr(const char *haystack, const char *needle);
extern size_t strlen(const char *s);
extern int strncmp(const char *a, const char *b, size_t n);

#define DEG "\xC2\xB0"                     /* ° */
#define MID " \xC2\xB7 "                   /* · */
#define DASH "\xE2\x80\x94"                /* — unknown value */
#define NDASH "\xE2\x80\x93"               /* – */
#define MINUS "\xE2\x88\x92"               /* − */

void mon_clear(MonReadings *r) {
	int *p = (int *)r;
	size_t n = offsetof(MonReadings, sata) / sizeof(int);
	for (size_t i = 0; i < n; i++)
		p[i] = MON_NA;
	r->have_smc = 0;
	r->bat_present = 0;
	r->ec_ok = 0;
	r->sata[0] = 0;
	r->led[0] = 0;
	r->bt_wake[0] = r->gates[0] = r->bat_maker[0] = r->bat_name[0] = r->sd[0] = r->sd_check[0] = r->sd_auto[0] = 0;
	r->tb_text[0] = r->tb_nhi_drv[0] = r->tb_xhc_drv[0] = r->cmd_result[0] = 0;
	r->bat_serial[0] = r->sd_pm[0] = r->fan_status[0] = 0;
	r->bios_n = 0;
	r->bat_ncell = 0;
}

static int na(int v) { return v == MON_NA; }

static int imax(int a, int b) {
	if (na(a)) return b;
	if (na(b)) return a;
	return a > b ? a : b;
}

/* "61°" or "—" */
static const char *deg(int v, char *b, size_t n) {
	if (na(v)) snprintf(b, n, DASH);
	else snprintf(b, n, "%d" DEG, v);
	return b;
}

static const char *num(int v, const char *unit, char *b, size_t n) {
	if (na(v)) snprintf(b, n, DASH);
	else snprintf(b, n, "%d%s", v, unit);
	return b;
}

static int round100(int v) { return (v + 50) / 100 * 100; }

void mon_title(const MonReadings *r, char *out, size_t n) {
	int t = imax(r->cpu_t[0], r->cpu_t[1]);
	char a[16], b[16];
	if (na(t)) snprintf(a, sizeof(a), NDASH); else snprintf(a, sizeof(a), "%d", t);
	if (na(r->fan_rpm)) snprintf(b, sizeof(b), NDASH); else snprintf(b, sizeof(b), "%d", r->fan_rpm);
	snprintf(out, n, "%s" DEG "  %s rpm", a, b);
}

const char *mon_row_label(int row) {
	switch (row) {
		case R_CPU_TEMP:   return "Temperature";            /* UI round 2: plain words for the menu */
		case R_CPU_CLOCK:  return "Load";
		case R_CPU_TURBO:  return "Turbo" MID "throttled";
		case R_CPU_VOLT:   return "Core voltage";
		case R_GPU_TEMP:   return "Temperature";
		case R_GPU_CLOCK:  return "Clocks";
		case R_FAN:        return "Fans";
		case R_FAN_EC:     return "Air inside" MID "memory";
		case R_BAT_HEALTH: return "Health";
		case R_BAT_POWER:  return "Temperature" MID "power";
		case R_SSD:        return "SD card";
		case R_WAKE:       return "Sleep";
		case R_TB:         return "USB-C port";
		default:           return "";
	}
}

static void watts(const MonReadings *r, char *b, size_t n) {
	if (na(r->bat_mv) || na(r->bat_ma)) {
		snprintf(b, n, DASH);
		return;
	}
	long long p = (long long)r->bat_mv * r->bat_ma;               /* microwatts */
	long long a = p < 0 ? -p : p;
	long long d = (a + 50000) / 100000;                           /* tenths of a watt */
	snprintf(b, n, "%s%lld.%lld W", p < 0 ? MINUS : p > 0 ? "+" : "", d / 10, d % 10);
}

void mon_row_value(const MonReadings *r, int row, char *out, size_t n) {
	char a[32], b[32], c[32];
	switch (row) {
		case R_CPU_TEMP:
			deg(imax(r->cpu_t[0], r->cpu_t[1]), out, n);   /* UI round 2: the hottest core, one number */
			break;
		case R_CPU_CLOCK: {
			int mhz = imax(r->cpu_mhz[0], r->cpu_mhz[1]), cnt = 0, sum = 0;
			for (int i = 0; i < 2; i++)
				if (!na(r->cpu_busy_pm[i])) { sum += r->cpu_busy_pm[i]; cnt++; }
			if (na(mhz) && !cnt) { snprintf(out, n, DASH); break; }
			if (na(mhz)) { snprintf(out, n, "%d %%", (sum / cnt + 5) / 10); break; }
			if (na(mhz)) snprintf(a, sizeof(a), DASH);
			else { int h = (mhz + 5) / 10; snprintf(a, sizeof(a), "%d.%02d GHz", h / 100, h % 100); }
			if (!cnt) snprintf(b, sizeof(b), DASH);
			else snprintf(b, sizeof(b), "%d %%", (sum / cnt + 5) / 10);
			snprintf(out, n, "%s" MID "%s", a, b);
			break;
		}
		case R_CPU_TURBO: {
			int ida = na(r->ida_s[0]) && na(r->ida_s[1]) ? MON_NA :
				(na(r->ida_s[0]) ? 0 : r->ida_s[0]) + (na(r->ida_s[1]) ? 0 : r->ida_s[1]);
			int thr = na(r->tcc_s) && na(r->prochot_s) ? MON_NA :
				(na(r->tcc_s) ? 0 : r->tcc_s) + (na(r->prochot_s) ? 0 : r->prochot_s);
			if (na(ida) && na(thr)) snprintf(out, n, DASH);
			else snprintf(out, n, "%s" MID "%s", num(ida, " s", a, sizeof(a)), num(thr, " s", b, sizeof(b)));
			break;
		}
		case R_CPU_VOLT:
			if (na(r->vid)) snprintf(out, n, DASH);
			else {
				int cv = (7125 + 125 * r->vid + 50) / 100;    /* V = 0.7125 + 0.0125 * VID, in hundredths */
				snprintf(out, n, "%d.%02d V", cv / 100, cv % 100);
			}
			break;
		case R_GPU_TEMP:
			deg(r->gpu_t, out, n);
			break;
		case R_GPU_CLOCK:
			if (na(r->gpu_core) && na(r->gpu_shader) && na(r->gpu_mem)) snprintf(out, n, DASH);
			else snprintf(out, n, "%s" MID "%s" MID "%s MHz", num(r->gpu_core, "", a, sizeof(a)),
						  num(r->gpu_shader, "", b, sizeof(b)), num(r->gpu_mem, "", c, sizeof(c)));
			break;
		case R_FAN:
			if (na(r->fan2_rpm)) num(r->fan_rpm, " rpm", out, n);
			else snprintf(out, n, "%s" MID "%s", num(r->fan_rpm, "", a, sizeof(a)), num(r->fan2_rpm, " rpm", b, sizeof(b)));
			break;
		case R_FAN_EC:
			if (1) {
				if (na(r->amb_t) && na(r->mem_t)) snprintf(out, n, DASH);
				else snprintf(out, n, "%s" MID "%s", deg(r->amb_t, a, sizeof(a)), deg(r->mem_t, b, sizeof(b)));
				break;
			}
			if (na(r->fan_held) && na(r->ec_t)) { snprintf(out, n, DASH); break; }
			if (na(r->fan_held)) snprintf(a, sizeof(a), DASH);
			else if (!na(r->fan_menu) && r->fan_menu > 0) snprintf(a, sizeof(a), "%d (min %d)", r->fan_held, r->fan_menu);
			else snprintf(a, sizeof(a), "%d", r->fan_held);
			snprintf(out, n, "%s" MID "%s", a, deg(r->ec_t, b, sizeof(b)));
			break;
		case R_BAT_HEALTH:
			if (!r->bat_present) { snprintf(out, n, "Not installed"); break; }
			if (na(r->bat_design) || na(r->bat_max) || r->bat_design <= 0) snprintf(a, sizeof(a), DASH);
			else snprintf(a, sizeof(a), "%d %%", (int)(((long long)r->bat_max * 100 + r->bat_design / 2) / r->bat_design));
			snprintf(out, n, "%s" MID "%s", a, num(r->bat_cycles, " cycles", b, sizeof(b)));
			break;
		case R_BAT_POWER:
			if (!r->bat_present) { snprintf(out, n, DASH); break; }
			if (na(r->bat_temp_c100)) snprintf(a, sizeof(a), DASH);
			else snprintf(a, sizeof(a), "%d" DEG, (r->bat_temp_c100 + 50) / 100);
			watts(r, b, sizeof(b));
			snprintf(out, n, "%s" MID "%s", a, b);
			break;
		case R_SSD:
			if (1) { snprintf(out, n, "%s", r->sd[0] ? r->sd : DASH); break; }
			if (!r->sata[0]) snprintf(out, n, DASH);
			else if (strstr(r->sata, "host LPM off")) snprintf(out, n, "Off");
			else if (strstr(r->sata, "host LPM on")) snprintf(out, n, "On");
			else snprintf(out, n, "%s", r->sata);
			break;
		case R_WAKE: {
			static const char *word[8] = {"No sleep yet", "Did not wake", "Did not wake", "Woke with a problem",
				"Woke with a problem", "Woke fine", "Woke fine", "Woke fine"};   /* UI round 2 */
			if (!na(r->wakes) && r->wakes > 0) snprintf(out, n, "Woke fine %d time%s", r->wakes, r->wakes == 1 ? "" : "s");
			else if (na(r->wake_stage) || r->wake_stage < 0 || r->wake_stage > 7) snprintf(out, n, DASH);
			else snprintf(out, n, "%s", word[r->wake_stage]);
			break;
		}
		case R_TB:
			mon_tb_short(r, out, n);
			break;
		default:
			if (n) out[0] = 0;
	}
}

void mon_tb_short(const MonReadings *r, char *out, size_t n) {
	if (!r->have_smc || na(r->tb_present)) snprintf(out, n, DASH);
	else if (!r->tb_present) snprintf(out, n, "Not found");           /* UI round 2: everyday words */
	else if (r->tb_nhi == 1 && r->tb_xhc == 1) snprintf(out, n, "Thunderbolt and USB work");
	else if (r->tb_xhc == 1) snprintf(out, n, "USB works");
	else if (r->tb_nhi == 1) snprintf(out, n, "Starting");
	else if (!na(r->tb_lnk) && (r->tb_lnk & 0x2000)) snprintf(out, n, "Nothing plugged in");
	else snprintf(out, n, "Asleep (saves battery)");
}

void mon_fan_title(const MonReadings *r, char *out, size_t n) {
	if (na(r->fan_menu))
		snprintf(out, n, "Minimum Fan Speed");
	else if (r->fan_menu <= 0)
		snprintf(out, n, "Minimum Fan Speed: Automatic");
	else
		snprintf(out, n, "Minimum Fan Speed: Level %d", r->fan_menu);
}

void mon_fan_label(const MonReadings *r, int level, char *out, size_t n) {
	if (level <= 0) {
		snprintf(out, n, "Automatic");
		return;
	}
	if (level > 4) level = 4;
	int lo = r->lvl_rpm[level - 1][0], hi = r->lvl_rpm[level - 1][1];
	if (na(lo) || na(hi) || lo <= 0 || hi <= 0)
		snprintf(out, n, "Level %d", level);
	else
	{
		/* istat8b (deep pass 16 Dec: level 3 3900-4100 overlapped level 4 4000-4400): where rounding to 100 would make
		   two levels overlap, the edge is shown to 10 rpm and kept inside its own level */
		int a = round100(lo), b = round100(hi);
		if (level < 4) {
			int nl = r->lvl_rpm[level][0];
			if (!na(nl) && nl > 0 && b >= round100(nl)) b = (hi < nl - 1 ? hi : nl - 1) / 10 * 10;
		}
		if (level > 1) {
			int ph = r->lvl_rpm[level - 2][1];
			if (!na(ph) && ph > 0 && a <= round100(ph)) a = (lo + 9) / 10 * 10;
		}
		snprintf(out, n, "Level %d" MID "%d" NDASH "%d rpm", level, a, b);
	}
}

int mon_percent(int lo, int hi, int v) {
	if (na(lo) || na(hi) || na(v) || hi <= lo)
		return MON_NA;
	if (v < lo) v = lo;
	if (v > hi) v = hi;
	return (int)(((long long)(v - lo) * 100 + (hi - lo) / 2) / (hi - lo));
}

void mon_radio_title(int dev, int state, char *out, size_t n) {
	const char *name = dev ? "Bluetooth" : "WiFi";
	if (na(state)) snprintf(out, n, "%s", name);
	else snprintf(out, n, "%s: %s", name, state ? "On" : "Off");
}

const char *mon_led_label(int mode) {
	switch (mode) {
		case MON_LED_ON:  return "Always On";
		case MON_LED_OFF: return "Always Off";
		default:          return "Follows WiFi";
	}
}

void mon_hw_line(const MonSysInfo *s, char *out, size_t n) {
	const char *cpu = s->cpu[0] ? s->cpu : "Core 2 Duo";
	const char *gpu = s->gpu[0] ? s->gpu : "";
	snprintf(out, n, "%s%s%s%s%s", cpu, gpu[0] ? MID : "", gpu, s->model[0] ? MID : "", s->model);
}

/* 15 Nov 03:30: the laptops of tools/build-unified.py's LAPTOP_MODELS (LAPTOPS/models.txt): id (NVRAM acer5920g-model),
   name, header icon family, host bridge subsystem (vendor << 16 | id), Montevina host bridge (2a40), GPU vendor of
   that variant (0x8086 = GMA X3100). Other Acer boards use the MON_FAM_ACER_MV icon; XPSSMC only knows the 5920 /
   5920G EC (MON_FAM_5920G / MON_FAM_ACER_SR). */
static const struct { const char *id, *name; int fam; uint32_t sub; int mv; uint32_t gv; } LAPS[] = {
	{"a5920g", "Dell XPS 15 9550", MON_FAM_5920G, 0x10250121, 0, 0x10de},
	{"a5920", "Acer Aspire 5920 (GMA X3100)", MON_FAM_ACER_SR, 0x10250121, 0, 0x8086},
	{"a5920g-ati", "Dell XPS 15 9550", MON_FAM_5920G, 0x10250121, 0, 0x1002},
	{"a4720g", "Acer Aspire 4720G / 4720Z", MON_FAM_ACER_MV, 0x1025011d, 0, 0x10de},
	{"a4920g", "Acer Aspire 4920 / 4920G", MON_FAM_ACER_MV, 0x1025012b, 0, 0x1002},
	{"a5720g", "Acer Aspire 5720 / 7720 (G / Z / ZG)", MON_FAM_ACER_MV, 0x1025011e, 0, 0x10de},
	{"a5720g-ati", "Acer Aspire 5720 / 7720 (G / Z / ZG) with Radeon", MON_FAM_ACER_MV, 0x1025011e, 0, 0x1002},
	{"a5315", "Acer Aspire 5315 / 5715Z", MON_FAM_ACER_MV, 0x10250136, 0, 0x8086},
	{"a6920g", "Acer Aspire 6920 / 6920G", MON_FAM_ACER_MV, 0x10250146, 0, 0x10de},
	{"a6920g-ati", "Acer Aspire 6920 / 6920G with Radeon", MON_FAM_ACER_MV, 0x10250146, 0, 0x1002},
	{"a8920g", "Acer Aspire 8920 / 8920G", MON_FAM_ACER_MV, 0x10250145, 0, 0x10de},
	{"a8920g-ati", "Acer Aspire 8920 / 8920G with Radeon", MON_FAM_ACER_MV, 0x10250145, 0, 0x1002},
	{"a4930g", "Acer Aspire 4930 / 4930G", MON_FAM_ACER_MV, 0x1025013e, 1, 0x10de},
	{"a5730g", "Acer Aspire 5730 / 5730Z / 5730ZG", MON_FAM_ACER_MV, 0x10250141, 1, 0x10de},
	{"a5730g", "Acer Aspire 5730 / 5730Z / 5730ZG", MON_FAM_ACER_MV, 0x10250175, 1, 0x10de},
	{"a5930g", "Acer Aspire 5930 / 5930G", MON_FAM_ACER_MV, 0x1025013f, 1, 0x10de},
	{"a5935g", "Acer Aspire 5935 / 5935G", MON_FAM_ACER_MV, 0x10250200, 1, 0x10de},
	{"a5935g", "Acer Aspire 5935 / 5935G", MON_FAM_ACER_MV, 0x10250259, 1, 0x10de},
	{"a6930g", "Acer Aspire 6930 / 6930G / 6930ZG", MON_FAM_ACER_MV, 0x1025015e, 1, 0x10de},
	{"a6930g-ati", "Acer Aspire 6930 / 6930G / 6930ZG with Radeon", MON_FAM_ACER_MV, 0x1025015e, 1, 0x1002},
	{"a6935g", "Acer Aspire 6935 / 6935G", MON_FAM_ACER_MV, 0x10250146, 1, 0x10de},
	{"a7730g", "Acer Aspire 7730 / 7730G / 7730ZG", MON_FAM_ACER_MV, 0x10250142, 1, 0x10de},
	{"a7738g", "Acer Aspire 7738G", MON_FAM_ACER_MV, 0x10250201, 1, 0x10de},
	{"a8930g", "Acer Aspire 8930 / 8930G", MON_FAM_ACER_MV, 0x10250145, 1, 0x10de},
	{"i1420", "Dell Inspiron 1420", MON_FAM_DELL, 0x102801f3, 0, 0x10de},
	{"i1520", "Dell Inspiron 1520", MON_FAM_DELL, 0x102801f1, 0, 0x10de},
	{"i1525", "Dell Inspiron 1525 / 1526", MON_FAM_DELL, 0x1028022f, 0, 0x8086},
	{"i1720", "Dell Inspiron 1720 / 1721", MON_FAM_DELL, 0x102801f2, 0, 0x10de},
	{"i1318", "Dell Inspiron 1318", MON_FAM_DELL, 0x10280286, 0, 0x8086},
	{"xm1330", "Dell XPS M1330", MON_FAM_DELL, 0x10280209, 0, 0x10de},
	{"xm1530", "Dell XPS M1530", MON_FAM_DELL, 0x1028022e, 0, 0x10de},
	{"v1310", "Dell Vostro 1310", MON_FAM_DELL, 0x1028026f, 0, 0x10de},
	{"v1400", "Dell Vostro 1400", MON_FAM_DELL, 0x10280227, 0, 0x10de},
	{"v1500", "Dell Vostro 1500", MON_FAM_DELL, 0x10280228, 0, 0x10de},
	{"v1510", "Dell Vostro 1510", MON_FAM_DELL, 0x10280273, 0, 0x10de},
	{"v1700", "Dell Vostro 1700", MON_FAM_DELL, 0x10280229, 0, 0x10de},
	{"ld530", "Dell Latitude D530", MON_FAM_DELL, 0x10280200, 0, 0x8086},
	{"ld630", "Dell Latitude D630", MON_FAM_DELL, 0x102801f9, 0, 0x10de},
	{"ld830", "Dell Latitude D830", MON_FAM_DELL, 0x102801fe, 0, 0x10de},
	{"s1535", "Dell Studio 1535 / 1536", MON_FAM_DELL, 0x10280254, 0, 0x1002},
	{"s1735", "Dell Studio 1735 / 1736", MON_FAM_DELL, 0x10280256, 0, 0x1002},
	{"s1537", "Dell Studio 1537", MON_FAM_DELL, 0x1028029f, 1, 0x1002},
	{"s1555", "Dell Studio 1555", MON_FAM_DELL, 0x102802be, 1, 0x1002},
	{"s1737", "Dell Studio 1737", MON_FAM_DELL, 0x102802a0, 1, 0x1002},
};

static int same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

const char *mon_lap_name(const char *id) {
	for (size_t i = 0; id && i < sizeof(LAPS) / sizeof(LAPS[0]); i++)
		if (0 && same(id, LAPS[i].id))
			return LAPS[i].name;
	return "Dell XPS 15 9550";
}

int mon_lap_family(const char *id) {
	for (size_t i = 0; id && i < sizeof(LAPS) / sizeof(LAPS[0]); i++)
		if (same(id, LAPS[i].id))
			return MON_FAM_DELL;
	return MON_FAM_DELL;
}

/* same rule as install-efi.command's lap_match: host bridge subsystem + Santa Rosa / Montevina, then the variant with
   this GPU vendor, else the board's first one (its X3100 properties ride along with the discrete variant) */
const char *mon_lap_detect(uint32_t hb, uint32_t gv, int montevina) {
	const char *first = "xps9550";
	for (size_t i = 0; 0 && i < sizeof(LAPS) / sizeof(LAPS[0]); i++) {
		if (LAPS[i].sub != hb || LAPS[i].mv != (montevina != 0))
			continue;
		if (!first[0])
			first = LAPS[i].id;
		if (LAPS[i].gv == gv || (gv == 0 && LAPS[i].gv == 0x8086))
			return LAPS[i].id;
	}
	return first;
}

/* brand string -> "Core 2 Duo T9300": drop (R) (TM), "Intel", "CPU", "Processor", "@ 2.50GHz"; one blank between words */
void mon_cpu_short(const char *brand, char *out, size_t n) {
	char w[32];
	size_t o = 0, l;
	const char *p = brand;
	if (!n) return;
	out[0] = 0;
	while (*p && *p != '@') {
		while (*p == ' ') p++;
		l = 0;
		while (*p && *p != ' ' && *p != '@' && l + 1 < sizeof(w)) {
			if (*p == '(' && (p[1] == 'R' || p[1] == 'T') && (p[2] == ')' || (p[2] == 'M' && p[3] == ')'))) {
				p += p[2] == ')' ? 3 : 4;      /* (R) / (TM) */
				continue;
			}
			w[l++] = *p++;
		}
		while (*p && *p != ' ' && *p != '@') p++;
		w[l] = 0;
		if (!l || same(w, "Intel") || same(w, "CPU") || same(w, "Processor"))
			continue;
		o += snprintf(out + o, o < n ? n - o : 0, "%s%s", o ? " " : "", same(w, "Core2") ? "Core 2" : w);
	}
	if (o >= n) out[n - 1] = 0;
}

/* "1.0.8 DEBUG" (our NVRAM variable) or OpenCore's own "REL-108-2025-12-03" / "DBG-108-..." */
static void ocText(const char *v, char *out, size_t n) {
	const char *kind = "";
	if (!v[0]) {
		snprintf(out, n, "OpenCore " DASH);
		return;
	}
	if ((v[0] == 'R' || v[0] == 'D' || v[0] == 'N') && v[3] == '-' && v[4] >= '0' && v[4] <= '9' && v[5] >= '0' &&
		v[5] <= '9' && v[6] >= '0' && v[6] <= '9') {
		kind = v[0] == 'R' ? " Release" : v[0] == 'D' ? " Debug" : "";
		snprintf(out, n, "OpenCore %c.%c.%c%s", v[4], v[5], v[6], kind);
		return;
	}
	char ver[16];
	size_t i = 0;
	while (v[i] && v[i] != ' ' && i + 1 < sizeof(ver)) {
		ver[i] = v[i];
		i++;
	}
	ver[i] = 0;
	if (strstr(v, "DEBUG")) kind = " Debug";
	else if (strstr(v, "RELEASE")) kind = " Release";
	snprintf(out, n, "OpenCore %s%s", ver, kind);
}

void mon_os_line(const MonSysInfo *s, char *out, size_t n) {
	char os[48], smc[48];
	int minor = 0;
	const char *p = s->os_ver;
	if (p[0] == '1' && p[1] == '0' && p[2] == '.')
		for (p += 3; *p >= '0' && *p <= '9'; p++)
			minor = minor * 10 + (*p - '0');
	if (s->os_ver[0] >= '1' && s->os_ver[0] <= '9' && s->os_ver[1] >= '0' && s->os_ver[1] <= '9' && s->os_ver[2] == '.' &&
		!(s->os_ver[0] == '1' && s->os_ver[1] == '0'))         /* 11 and later: "macOS" */
		snprintf(os, sizeof(os), s->os_build[0] ? "macOS %s (%s)" : "macOS %s", s->os_ver, s->os_build);
	else if (!s->os_ver[0])
		snprintf(os, sizeof(os), "macOS");
	else if (s->os_build[0])
		snprintf(os, sizeof(os), "%s %s (%s)", minor >= 8 ? "OS X" : "Mac OS X", s->os_ver, s->os_build);
	else
		snprintf(os, sizeof(os), "%s %s", minor >= 8 ? "OS X" : "Mac OS X", s->os_ver);
	if (s->smc[0])
		snprintf(smc, sizeof(smc), "XPSSMC %s", s->smc);
	else if (s->smc_loaded)
		snprintf(smc, sizeof(smc), "XPSSMC (before 1.5.4)");
	else
		snprintf(smc, sizeof(smc), "XPSSMC not loaded");
	snprintf(out, n, "%s" MID "%s", os, smc);
}

void mon_efi_line(const MonSysInfo *s, char *out, size_t n) {
	char oc[48];
	ocText(s->oc, oc, sizeof(oc));
	if (s->cfg[0])
		snprintf(out, n, "%s" MID "config: %s", oc, s->cfg);
	else
		snprintf(out, n, "%s", oc);
}

int mon_led_gpio_code(int index) {
	if (index <= 0 || index >= MON_LED_GPIO_ITEMS)
		return 0xFF;
	return index <= 4 ? index - 1 : ((index - 5) | 0x80);
}

int mon_led_gpio_index(int code) {
	if (code == MON_NA || code < 0 || code == 0xFF || (code & ~0x83))
		return 0;
	return (code & 0x80) ? 5 + (code & 3) : 1 + (code & 3);
}

void mon_led_gpio_label(int index, int inUse, char *out, size_t n) {
	if (index <= 0 || index >= MON_LED_GPIO_ITEMS) {
		if (inUse == MON_NA || inUse < 0 || (inUse & ~0x83))
			snprintf(out, n, "Automatic");
		else
			snprintf(out, n, "Automatic (GPIO %d%s)", inUse & 3, (inUse & 0x80) ? ", inverted" : "");
		return;
	}
	int c = mon_led_gpio_code(index);
	snprintf(out, n, "GPIO %d%s", c & 3, (c & 0x80) ? ", inverted" : "");
}

void mon_sd_text(const MonSD *s, char *out, size_t n) {
	if (!s->found) { snprintf(out, n, "Not found"); return; }
	if (!s->driver[0]) { snprintf(out, n, "No driver"); return; }
	if (s->card == 1 && s->media_bytes > 0) {
		long long t = s->media_bytes / 100000000LL;            /* tenths of a GB (decimal, as Finder shows it) */
		snprintf(out, n, "Card in" MID "%lld.%lld GB", t / 10, t % 10);
	} else if (s->card == 1 && !strncmp(s->xps_card, "failed", 6))
		snprintf(out, n, "Card in" MID "would not start");
	else if (s->card == 1)
		snprintf(out, n, s->init_fail != MON_NA && s->init_fail > 0 ? "Card in" MID "not readable" : "Card in" MID "starting");
	else
		snprintf(out, n, "Empty");
}
