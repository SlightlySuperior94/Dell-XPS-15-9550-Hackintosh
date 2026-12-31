/* mon_disp.c - the laptop's outside screens (XPS 2.8.8, 26 Nov 2026).
 *
 * Owner, 26 Nov 2026
 *. The XPS 15 9550's USB-C port gets its video from the Thunderbolt chip (Alpine Ridge, behind
 * RP15), and that chip sleeps while the port is empty. Plugging a video cable into the empty port wakes it, and its
 * video path only settles after the graphics driver has already looked at the connector and found nothing. Nothing
 * makes the driver look again until the cable is pulled out and put back, which is the replug. Asking the driver to
 * probe the connector again once the chip is awake does what the second plug does. The menu bar app does this
 * automatically (mon_app.c) and from Detect Displays; this file is the probe itself, shared with the pane.
 *
 * IOServiceRequestProbe(framebuffer, kIOFBUserRequestProbe) is what Detect Displays in System Preferences called. It
 * reaches AppleIntelFramebuffer's connection probe, the same "[Connection_probe] FBn, options=0x00000001" the kernel
 * log shows at every login. The built-in screen's framebuffer is never probed, so it cannot blink.
 */
#include "mon_sys.h"
#include "mon_disp.h"

extern kern_return_t IOServiceRequestProbe(io_object_t service, uint32_t options);
extern kern_return_t IORegistryEntryGetChildIterator(io_object_t entry, const char *plane, io_object_t *iterator);
extern kern_return_t IORegistryEntryGetName(io_object_t entry, char *name);      /* io_name_t: 128 bytes */

#define kIOFBUserRequestProbe 0x00000001

static long propl(io_object_t s, const char *key, long dflt) {
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFTypeRef v = k ? IORegistryEntryCreateCFProperty(s, k, 0, 0) : 0;
	long r = dflt;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
		int64_t x = 0;
		if (CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &x))
			r = (long)x;
	} else if (v && CFGetTypeID(v) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)v) >= 4) {
		const uint8_t *b = CFDataGetBytePtr((CFDataRef)v);
		r = (long)b[0] | (long)b[1] << 8 | (long)b[2] << 16 | (long)b[3] << 24;
	}
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	return r;
}

/* 0 no screen, 1 an outside screen, 2 the built-in screen (AppleBacklightDisplay) */
static int screenOn(io_object_t fb) {
	io_object_t it = 0, c, g;
	int r = 0;
	if (IORegistryEntryGetChildIterator(fb, "IOService", &it) || !it)
		return 0;
	while ((c = IOIteratorNext(it))) {
		if (IOObjectConformsTo(c, "IODisplayConnect")) {
			io_object_t it2 = 0;
			if (r < 1) r = 1;
			if (!IORegistryEntryGetChildIterator(c, "IOService", &it2) && it2) {
				while ((g = IOIteratorNext(it2))) {
					if (IOObjectConformsTo(g, "AppleBacklightDisplay"))
						r = 2;
					IOObjectRelease(g);
				}
				IOObjectRelease(it2);
			}
		}
		IOObjectRelease(c);
	}
	IOObjectRelease(it);
	return r;
}

static const char *ctype(long t) {
	return t == 0x400 ? "DP" : t == 0x800 ? "HDMI" : t == 0x2 ? "built-in" : t == 0x80 ? "VGA" : t == 0x4 ? "DVI" : "?";
}

static int walk(int probe, int all, char *out, size_t n) {
	io_object_t it = 0, fb;
	int found = 0, outside = 0;
	size_t len = 0;
	if (out && n)
		out[0] = 0;
	if (IOServiceGetMatchingServices(0, IOServiceMatching("IOFramebuffer"), &it) || !it)
		return -1;
	while ((fb = IOIteratorNext(it))) {
		long port = propl(fb, "port-number", -1), idx = propl(fb, "IOFramebufferOpenGLIndex", -1);
		long typ = propl(fb, "connector-type", 0);
		int on = screenOn(fb);
		found++;
		if (on == 2 || port == 0) {                 /* the built-in screen (eDP, port 0): never probed */
			IOObjectRelease(fb);
			continue;
		}
		if (on)
			outside++;
		const char *what = on ? "screen on" : "no screen";
		if (probe && (all || !on)) {
			kern_return_t kr = IOServiceRequestProbe(fb, kIOFBUserRequestProbe);
			what = kr ? "probe refused" : on ? "screen on, probed" : "no screen, probed";
		}
		if (out && len + 1 < n) {
			int w = snprintf(out + len, n - len, "%sfb%ld port %ld %s: %s", len ? "; " : "", idx, port, ctype(typ), what);
			if (w > 0)
				len += (size_t)w < n - len ? (size_t)w : n - len - 1;
		}
		IOObjectRelease(fb);
	}
	IOObjectRelease(it);
	return found ? outside : -1;
}

int disp_detect(int all, char *out, size_t n) { return walk(1, all, out, n); }
int disp_outside(void) { return walk(0, 0, 0, 0); }

int disp_hdmi(unsigned int *vendor, unsigned int *model, double *clock) {   /* hdmi30 */
	io_object_t it = 0, fb, i2, i3, c, g;
	int hit = 0;
	if (IOServiceGetMatchingServices(0, IOServiceMatching("IOFramebuffer"), &it) || !it)
		return 0;
	while ((fb = IOIteratorNext(it))) {
		i2 = 0;
		if (!hit && propl(fb, "connector-type", 0) == 0x800 && propl(fb, "port-number", -1) == 5
			&& !IORegistryEntryGetChildIterator(fb, "IOService", &i2) && i2) {
			*clock = (double)propl(fb, "IOFBCurrentPixelClock", 0);
			while ((c = IOIteratorNext(i2))) {
				i3 = 0;
				if (IOObjectConformsTo(c, "IODisplayConnect") && !IORegistryEntryGetChildIterator(c, "IOService", &i3) && i3) {
					while ((g = IOIteratorNext(i3))) {
						if (IOObjectConformsTo(g, "IODisplay")) {
							*vendor = (unsigned int)propl(g, "DisplayVendorID", 0);
							*model = (unsigned int)propl(g, "DisplayProductID", 0);
							hit = 1;
						}
						IOObjectRelease(g);
					}
					IOObjectRelease(i3);
				}
				IOObjectRelease(c);
			}
			IOObjectRelease(i2);
		}
		IOObjectRelease(fb);
	}
	IOObjectRelease(it);
	return hit;
}

int disp_behind_typec(unsigned int service) {
	io_object_t e = service, p;
	char name[128];
	int hit = 0, own = 0;
	for (int i = 0; i < 24 && e && !hit; i++) {
		name[0] = 0;
		if (!IORegistryEntryGetName(e, name) && !strncmp(name, "RP15", 4))
			hit = 1;
		p = 0;
		if (hit || IORegistryEntryGetParentEntry(e, "IOService", &p))
			p = 0;
		if (own)
			IOObjectRelease(e);
		e = p;
		own = 1;
	}
	if (own && e)
		IOObjectRelease(e);
	return hit;
}
