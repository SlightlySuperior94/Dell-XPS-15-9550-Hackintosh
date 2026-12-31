/* Acer 5920G Monitor - IORegistry access (XPSSMC, AppleSmartBattery, AppleBacklightDisplay). */
#ifndef MON_IO_H
#define MON_IO_H
#include "mon_model.h"

enum { MON_RADIO_OFF = 0, MON_RADIO_ON = 1, MON_RADIO_RESTART = 2 };

void mon_read(MonReadings *r);                 /* every field; MON_NA where the registry has nothing */
int mon_set_fan(int level);                    /* XPSSMC fan-menu-level: 0 automatic, 1-4 minimum level; 0 = ok */
int mon_set_radio(int dev, int action);        /* dev 0 WLAN, 1 Bluetooth; MON_RADIO_*; 0 = ok */
int mon_set_brightness(int percent);           /* built-in panel 0-100 (IODisplaySetFloatParameter); 0 = ok */
void mon_save_fan_pref(int level);             /* org.xpssmc.monitor FanFloorLevel (applied by the app at login) */
int mon_set_led(int mode);                     /* XPSSMC 1.5.4 wlan-led-mode MON_LED_*; 0 = ok */
int mon_set_led_gpio(int code);                /* XPSSMC 1.5.5 wlan-led-user: 0xFF automatic, GPIO 0-3 | 0x80; 0 = ok */
int mon_set_kbd_leds(int mask);                /* VoodooPS2Keyboard LEDMask: MON_KBD_* lights allowed, 0 = all off; 0 = ok */
int mon_lights_off(int off);                   /* 1: WiFi light + keyboard lights off (old settings saved); 0: back */
void mon_pref_set_int(const char *key, int v); /* org.xpssmc.monitor (shared by the app and the pane) */
int mon_pref_get_int(const char *key, int lo, int hi, int def);
void mon_pref_sync_once(CFStringRef app);      /* readings7f */
void mon_pref_set_str(const char *key, const char *v);
int mon_pref_get_str(const char *key, char *out, int n);
int mon_read_bright(void);                     /* ddc1x: the built-in brightness percent alone, MON_NA without one */
int mon_read_drain(int *mah, int *mv, int *pct);   /* drain1: 1 = on battery and all three read */
void mon_read_quick(int *bright, int *radios, int *ac, int *charge);   /* 1.8: for the on-screen display */
int mon_vhda_defaults(void);                   /* 1.8: VoodooHDA stereo / noise defaults (5920G); 0 = ok, -1 not loaded */
void mon_sysinfo(MonSysInfo *s);
int mon_xpssmc_command(const char *cmd);        /* XPS: XPSSMC test / refresh command; 0 = accepted */
void mon_sd_read(MonSD *s);                    /* XPS: the RTS525A reader (registry only, no kext needed) */               /* OS version, model, OpenCore / config (NVRAM), XPSSMC version */

#endif
int mon_drv_reapply(int *keylog_off);    /* drv1: the pane's remembered driver settings again; returns how many */
