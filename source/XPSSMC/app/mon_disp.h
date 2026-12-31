/* mon_disp - the laptop's outside screens (XPS 2.8.8, 26 Nov 2026). Used by the menu bar app and the pane. */
#ifndef MON_DISP_H
#define MON_DISP_H
#include <stddef.h>

/* Looks at every outside connector of the graphics driver (every framebuffer but the built-in screen's) and asks the
   driver to probe it again, the way Detect Displays did in older macOS: all = 1 every outside connector, all = 0 only
   the ones without a screen. out gets one line for the log ("fb1 port 5 DP: probed, no screen; ..."). Returns how many
   outside connectors have a screen afterwards (counted before the driver has answered: call disp_outside() a second
   later for the result), or -1 when there is no graphics driver. */
int disp_detect(int all, char *out, size_t n);

/* How many outside connectors have a screen attached now (-1: no graphics driver). Nothing is probed. */
int disp_outside(void);

/* hdmi30: 1 when a screen is on the laptop's own HDMI port (port 5), with its vendor, its model and the pixel clock the
   port runs at now, in Hz. Nothing is probed. */
int disp_hdmi(unsigned int *vendor, unsigned int *model, double *clock);

/* 1 when this registry entry sits behind the USB-C port's root port (RP15 on the XPS 15 9550). */
int disp_behind_typec(unsigned int service);

#endif
