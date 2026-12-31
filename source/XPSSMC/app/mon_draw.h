/* Acer 5920G Monitor - images drawn at run time (shared by the menu bar app and the preference pane). */
#ifndef MON_DRAW_H
#define MON_DRAW_H

enum { MON_ICON_SUN, MON_ICON_CPU, MON_ICON_GPU, MON_ICON_DISPLAY, MON_ICON_FAN, MON_ICON_BATTERY, MON_ICON_WIFI,
	MON_ICON_SYSTEM, MON_ICON_LIGHT,
	/* 1.8 */
	MON_ICON_MEMORY, MON_ICON_NET, MON_ICON_KEY, MON_ICON_LOCK, MON_ICON_GLOBE, MON_ICON_MAIL, MON_ICON_PLUG,
	MON_ICON_RADIO, MON_ICON_TEMP, MON_ICON_POWER,
	/* XPS 2.7.2: Thunderbolt (a lightning bolt), media keys, keyboard light */
	MON_ICON_BOLT, MON_ICON_PLAY, MON_ICON_KBDLIGHT,
	/* XPS 2.8.6: an SD card (the reader's sections) */
	MON_ICON_SDCARD };

/* NSImage (+1, from alloc), size x size points, flat grey of the given white level (0 black - 1 white) */
void *mon_icon_image(int kind, double size, double white);
void *mon_sun_image(double size, double white);         /* = mon_icon_image(MON_ICON_SUN, ...) */
void *mon_laptop_image(int fam, double size);           /* 15 Nov: generic laptop for the other models (MON_FAM_*) */

#endif
