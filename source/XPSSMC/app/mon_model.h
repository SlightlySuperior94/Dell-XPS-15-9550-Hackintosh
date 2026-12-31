/* Acer 5920G Monitor - readings and the text of the menu (pure C, no Apple headers: host-testable). */
#ifndef MON_MODEL_H
#define MON_MODEL_H
#include <stddef.h>
#include <stdint.h>

#define MON_NA INT32_MIN                       /* value not available (older kext, no battery, ...) */

typedef struct MonReadings {
	int have_smc;                          /* XPSSMC found */
	int cpu_t[2];                          /* core temperatures, C */
	int cpu_mhz[2], cpu_busy_pm[2];        /* effective MHz, busy per mille */
	int gpu_t, gpu_core, gpu_shader, gpu_mem;
	int mch_t, ec_t;                       /* chipset (MCH) and EC sensor (CPU proximity), C */
	int fan_rpm, fan_auto, fan_held, fan_menu;
	int lvl_rpm[4][2];                     /* fan level 1-4 window {low, high} rpm */
	int ida_s[2], tcc_s, prochot_s, vid;
	int bat_present, bat_design, bat_max, bat_cycles, bat_temp_c100, bat_mv, bat_ma;
	int wlan, bt;                          /* 1 on, 0 off, MON_NA unknown */
	int wake_stage;                        /* XPSSMC trace stage of the last / current wake (0-7) */
	int bright;                            /* built-in panel brightness, percent (AppleBacklightDisplay / ACPIBacklight) */
	int led_mode;                          /* XPSSMC 1.5.4 wlan-led-mode: MON_LED_* */
	int led_user;                          /* XPSSMC 1.5.5 wlan-led-user: 0xFF automatic, GPIO 0-3 | 0x80 inverted */
	int led_gpio;                          /* XPSSMC 1.5.5 wlan-led-gpio: the GPIO in use (same encoding) */
	int kbd_leds;                          /* VoodooPS2Keyboard (5920G build) LEDMask: MON_KBD_* lights allowed */
	/* 1.8 */
	int cpu_ratio[2];                      /* multiplier x10 (cpuN-ratio-x10) */
	int cpu_mhz_max[2];                    /* highest effective MHz seen */
	int cpu_nominal_khz, tjmax, plimit;    /* nominal clock, Tj max, P-state limit sent to the platform plugin */
	int ec_gpu_t;                          /* the EC's own GPU sensor */
	int bat_cur, bat_charging, bat_ac, bat_full, bat_time;   /* mAh now, flags, minutes remaining (to empty / full) */
	int wakes;                             /* wakes since boot (wake-count) */
	int fan2_rpm;                          /* XPS: second fan (F1Ac) */
	int amb_t, mem_t;                      /* XPS: Dell ambient and memory sensors (SMCDellSensors), C */
	int sd_link, sd_card;                  /* XPS: RTS525A link up (XPSSMC sd-link-up), card present (driver) */
	/* XPS: Thunderbolt / Type-C (XPSSMC 1.2.0 tb-state) */
	int tb_present, tb_lnk, tb_slot, tb_sec, tb_sub, tb_ridge, tb_nhi, tb_xhc, tb_fp, tb_ctl, tb_test;
	int tb_tunnel, tb_pcitb, tb_xtun;          /* 2.7.9: XPSSMC 1.3.6 tunnel-bridges, pci-thunderbolt (2 unknown), xhci-tunnelled */
	int lid;                               /* 1 open, 0 closed (XPSSMC 1.5.12+ lid-open: the lid switch pin) */
	int ec_blvl;                           /* EC backlight level 0 - 9 (XPSSMC 1.5.15+ ec-backlight) */
	int ec_ok;                             /* ec[] holds the EC RAM dump (XPSSMC ec-ram, every EcDumpSec) */
	/* XPS (XPSSMC 1.3.0, AppleSmartBattery details) */
	int bat_raw_cur, bat_raw_max, bat_nominal, bat_adapter_w, bat_ncell, bat_cell_mv[4], bat_mfg_date;
	int kbd_ok, kbd_level, kbd_levels, kbd_tmo_bat, kbd_tmo_ac, kbd_triggers, kbd_max_sec, kbd_max_min, kbd_max_hour;
	int chg_modes, chg_mode, chg_start, chg_stop, chg_limits;   /* charge-mode bits / index: Standard, Express, AC, Adaptive, Custom */
	int fan_mode, wifi_keys, bios_n;       /* 0 auto 1 low 2 high; Wi-Fi key presses; bytes in bios[] */
	int bios_tokens;                       /* XPSSMC bios-token-count (Dell token table entries) */
	int kbd_map;                           /* 2.7.4: 1 SSDT-PS2K XPS map active, 0 another VoodooPS2 profile */
	int key_log;                           /* 2.7.4: XPSSMC key-log (VoodooPS2 LogScanCodes) on */
	int kbd_swap;                          /* 2.7.4: VoodooPS2 "Swap command and option" */
	char sata[64];                         /* XPSSMC sata-boot tail ("host LPM off"); first non-int field (mon_clear) */
	char led[48];                          /* XPSSMC wlan-led ("on (radio on)", "off: no LED in the card's SPROM ...") */
	char bt_wake[160];                     /* XPSSMC bt-wake: what the Bluetooth wake watchdog did */
	char gates[96];                        /* XPSSMC radio-gates */
	char tb_acpi[600];                     /* 2.7.6: XPSSMC tb-acpi (SSDT-TBDBG firmware trace, last messages) */
	char tb_fw[300];                       /* 2.7.9: XPSSMC tb-firmware (Thunderbolt GNVS settings) */
	char tb_reset[200];                    /* 2.7.9: XPSSMC tb-reset (last Type-C port reset) */
	char tb_tables[100];                    /* 2.7.7: XPSSMC tb-tables ("TBDBG TBHP": the Thunderbolt test tables loaded) */
	char tb_icm[240];                      /* 2.8.0: XPSSMC tb-icm (stage 4: the last step holding Dell's ICM off) */
	char tb_wake[300];                     /* 2.8.2: XPSSMC tb-wake-ridge (stages 2+: the Ridge at the last wake) */
	char tb_bb[160];                       /* 2.8.4: a USB-C device that came up as its USB billboard only (alt mode failed) */
	char tb_smi[200];                      /* 2.8.1: XPSSMC tb-smi (stages 2+: Dell's hot-plug SMI off) */
	char cpu_hwp[200];                     /* 2.8.1: XPSSMC cpu-hwp (HWP request: EPP, min / max) */
	char bat_maker[24], bat_name[24];
	char sd[96];                           /* XPS: reader summary (mon_sd_text) */
	char sd_check[240];                    /* XPS: XPSSMC sd-check (last start / sleep / wake check) */
	char sd_auto[300];                     /* XPS: XPSSMC 1.4.8 sd-auto (the reader reset after a card did not start) */
	char tb_text[300], tb_nhi_drv[64], tb_xhc_drv[64], cmd_result[240];   /* XPS: tb-status, drivers, command-result */
	char bat_serial[24], sd_pm[160], fan_status[96];
	unsigned char bios[64];                /* XPS: XPSSMC bios (xps_bios.h order): option index, 0xFE unknown, 0xFF absent */
	unsigned char ec[256];
} MonReadings;

/* WiFi indicator light (XPSSMC 1.5.4 wlan-led-mode) */
enum { MON_LED_AUTO = 0, MON_LED_ON = 1, MON_LED_OFF = 2 };
/* keyboard lock lights (PS/2 ED bits; VoodooPS2Keyboard "LEDMask", 5920G build of 1.9.2, 10.5 - 10.11) */
enum { MON_KBD_SCROLL = 1, MON_KBD_NUM = 2, MON_KBD_CAPS = 4, MON_KBD_ALL = 7 };

/* what is running: header line of the preference pane */
typedef struct MonSysInfo {
	char os_ver[16], os_build[16];         /* SystemVersion.plist: "10.6.8", "10K549" */
	char model[32];                        /* hw.model: "MacBookPro4,1" */
	char oc[40];                           /* NVRAM acer5920g-opencore ("1.0.8 DEBUG"), or opencore-version ("REL-108-...") */
	char cfg[64];                          /* NVRAM acer5920g-config ("main", "config-sata-lpm", "by-os/10.7-installed") */
	char smc[16];                          /* XPSSMC xpssmc-version ("1.5.4") */
	int smc_loaded;                        /* XPSSMC found (older builds have no version property) */
	char lap[16];                          /* 15 Nov: laptop profile id (NVRAM acer5920g-model, else from the PCI ids) */
	char cpu[48];                          /* "Core 2 Duo T9300" (machdep.cpu.brand_string, shortened) */
	char gpu[48];                          /* "GeForce 8600M GS" (the display controller's model property / ids) */
	/* 1.8 */
	char kernel[40];                       /* "Darwin 10.8.0 x86_64" */
	char bootargs[256];                    /* shots1: 96 was too small for the XPS boot-args ("None") */
	char cpusig[48];                       /* "family 6 model 23 stepping 6, microcode 0x60c" */
	int vram_mb, ncpu, l2_kb, fsb_mhz, microcode;
	int l3_kb, cores;                      /* XPS: hw.l3cachesize, hw.physicalcpu */
	long long mem_bytes;
	uint32_t hb_sub;                       /* 2.8.3: host bridge (00:00.0) subsystem, vendor << 16 | id (XPS 15 9550: 102806e4) */
} MonSysInfo;

/* 15 Nov: the laptops install-efi.command has configs for (LAPTOPS/models.txt ids) */
enum { MON_FAM_5920G = 0, MON_FAM_ACER_SR = 1, MON_FAM_ACER_MV = 2, MON_FAM_DELL = 3 };
const char *mon_lap_name(const char *id);                               /* "Acer Aspire 5930G"; the 5920G for "" / unknown */
int mon_lap_family(const char *id);                                     /* MON_FAM_*: which header icon */
const char *mon_lap_detect(uint32_t hbSubsys, uint32_t gpuVendor, int montevina);   /* host bridge subsystem (vendor << 16 | id) -> id */
void mon_cpu_short(const char *brand, char *out, size_t n);             /* "Intel(R) Core(TM)2 Duo CPU T9300 @ 2.50GHz" -> "Core 2 Duo T9300" */

/* XPS 9550: the RTS525A SD card reader, read from the IORegistry (mon_sd_read) */
typedef struct MonSD {
	int found;                             /* PCI 10ec:525a present */
	int link_speed, link_width, link_up;   /* IOPCIExpressLinkStatus: 1 = 2.5, 2 = 5 GT/s; lanes; data link active */
	int ejectable, iommu;                  /* IOPCIEjectable (the Eject menu entry); iommu-parent (AppleVTD client) */
	char driver[48];                       /* driver class on the nub ("RealtekRTS525AController"), "" none */
	char mapper[40];                       /* RTSX DMA Mapper (XPSSMC build 0.9.40+), "" older driver */
	int card;                              /* 1 card in, 0 empty, MON_NA no driver */
	int speed_mode, init_fail;             /* Card Speed Mode, Card Init Failures (IOSDCard), MON_NA */
	long long media_bytes;                 /* whole IOMedia size, 0 no media */
	char media[48];                        /* BSD name ("disk4") */
	char xps_card[96];                     /* RealtekCardReader 0.9.43 "xps-card" on the nub ("ready at 400 kHz ...", "failed ..."), "" */
	char xps_mps[160];                     /* 0.9.43 "xps-mps": the driver's Max Payload Size check */
	int xps_fails;                         /* "xps-card-failures", MON_NA */
} MonSD;
void mon_sd_text(const MonSD *s, char *out, size_t n);                 /* "Card in, 31.9 GB" / "Empty" / "No driver" */

/* rows of the menu, in display order within their sections (the app owns the section headers) */
enum { R_CPU_TEMP, R_CPU_CLOCK, R_CPU_TURBO, R_CPU_VOLT, R_GPU_TEMP, R_GPU_CLOCK, R_FAN, R_FAN_EC, R_BAT_HEALTH,
	R_BAT_POWER, R_SSD, R_WAKE, R_TB, MON_ROWS };
void mon_tb_short(const MonReadings *r, char *out, size_t n);        /* "Off", "Type-C USB only", ... */

void mon_clear(MonReadings *r);                                         /* every value MON_NA, strings empty */
void mon_title(const MonReadings *r, char *out, size_t n);              /* menu bar: "63°  3900 rpm" */
const char *mon_row_label(int row);                                     /* left column */
void mon_row_value(const MonReadings *r, int row, char *out, size_t n); /* right column, "—" when unknown */
void mon_fan_title(const MonReadings *r, char *out, size_t n);          /* "Minimum Fan Speed: Level 2" */
void mon_fan_label(const MonReadings *r, int level, char *out, size_t n);   /* 0 "Automatic", "Level 2 · 3300–3500 rpm" */
void mon_radio_title(int dev, int state, char *out, size_t n);          /* "WiFi: On" */
int mon_percent(int lo, int hi, int v);                                 /* v in [lo, hi] as 0-100, rounded; MON_NA if unusable */
const char *mon_led_label(int mode);                                    /* "Follows WiFi", "Always On", "Always Off" */
void mon_hw_line(const MonSysInfo *s, char *out, size_t n);            /* "Core 2 Duo T9300 · GeForce 8600M GS · MacBookPro4,1" */
void mon_os_line(const MonSysInfo *s, char *out, size_t n);            /* "Mac OS X 10.6.8 (10K549) · XPSSMC 1.5.5" */
void mon_efi_line(const MonSysInfo *s, char *out, size_t n);           /* "OpenCore 1.0.8 Debug · config: main" */
#define MON_LED_GPIO_ITEMS 9                                            /* Automatic, GPIO 0-3, GPIO 0-3 inverted */
int mon_led_gpio_code(int index);                                       /* menu index -> wlan-led-user value */
int mon_led_gpio_index(int code);                                       /* wlan-led-user value -> menu index (0 auto) */
void mon_led_gpio_label(int index, int inUse, char *out, size_t n);     /* "Automatic (GPIO 1)", "GPIO 2", "GPIO 0, inverted" */

#endif
