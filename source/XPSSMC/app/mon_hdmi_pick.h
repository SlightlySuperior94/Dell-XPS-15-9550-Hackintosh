/* mon_hdmi_pick.h - hdmi30: which mode a screen on the laptop's HDMI port gets when its present one needs more than the
   port can send. Plain C, so it can be tested anywhere. */
#ifndef MON_HDMI_PICK_H
#define MON_HDMI_PICK_H
#define HDMI_MAX_CLOCK 300000000.0                /* HDMI 1.4, Intel Skylake without an HDMI 2.0 converter chip */
typedef struct { long w, h, pw, ph; double hz; int ok; } HdmiMode;   /* ok: usable for the desktop, not interlaced */
/* clock: what the port is sending now, in Hz. The index of the best mode in m[0..n-1], or -1. Same size first: its clock
   goes down with the refresh rate. 3840 x 2160 at 30 Hz (297 MHz) always fits. */
static int hdmiPick(const HdmiMode *m, int n, const HdmiMode *now, double clock) {
	int best = -1;
	double nhz = now->hz > 1 ? now->hz : 60.0;
	for (int i = 0; i < n; i++) {
		if (!m[i].ok || m[i].hz < 23.0 || m[i].w != now->w || m[i].h != now->h || m[i].pw != now->pw || m[i].ph != now->ph)
			continue;
		if (clock * m[i].hz / nhz > HDMI_MAX_CLOCK && !(now->pw >= 3840 && m[i].hz < 30.5))
			continue;
		if (best < 0 || m[i].hz > m[best].hz)
			best = i;
	}
	for (int i = 0; best < 0 && i < n; i++)        /* no slower rate at this size: plain 1080p, which every TV takes */
		if (m[i].ok && m[i].w == 1920 && m[i].h == 1080 && m[i].pw == 1920 && m[i].hz > 49.0 && m[i].hz < 60.5)
			best = i;
	return best;
}
#endif
