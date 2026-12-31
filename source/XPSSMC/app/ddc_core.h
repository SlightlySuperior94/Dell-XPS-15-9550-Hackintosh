/* ddc_core.h - external monitor / TV control over DDC/CI for AspireSMC, XPSSMC and LegacySMC (ddc1, 17 Dec 2026).
   Owner 17 Dec
   . One plain-C unit (ddc_core.c), no SDK headers, every OS call looked up
   with dlsym and NULL-checked, so the same file builds for i386 10.4 (mlink32), x86_64 10.6+ and arm64 11+, on Linux
   or in Xcode. How it talks to the screen, per machine (see RESEARCH-DDC.md):
     - Intel / NVIDIA / AMD framebuffers, 10.4 - 26 (x86_64, i386): IOFramebuffer I2C (IOFBCopyI2CInterfaceForBus,
       IOI2CSendRequest), the framebuffer found by CGSServiceForDisplayNumber, CGDisplayIOServicePort or EDID ids;
     - Apple silicon, 11+: IOAVService (IOAVServiceWriteI2C / ReadI2C at 0x37, sub-address 0x51), the service under
       the screen's own framebuffer (DCPAVServiceProxy, Location External);
     - a screen that does not answer (many TVs, docks, DisplayLink): software dimming with the gamma table.
   Nothing here blocks the caller: a worker thread does the bus work, at most one DDC message at a time across every
   process (a lock file), with the DDC/CI timing (40 ms before a reply, 50 ms between messages). The built-in panel is
   never touched. Only the framebuffer's own I2C bus is used (no HID, no USB): the XPS display rule. */
#ifndef DDC_CORE_H
#define DDC_CORE_H
#include <stdint.h>

#define DDC_MAXS 8                       /* screens */
#define DDC_NAME 64
enum {                                   /* value slots, each one VCP code */
	DDC_BRIGHT, DDC_CONTRAST, DDC_VOLUME, DDC_MUTE, DDC_INPUT, DDC_SHARP, DDC_PRESET, DDC_RED, DDC_GREEN, DDC_BLUE,
	DDC_NV
};
enum { DDC_VIA_NONE, DDC_VIA_I2C, DDC_VIA_AV };
typedef struct {
	int cur, max;                        /* max 0 = never read */
	int known;                           /* 1: read from the screen; 0: what we last sent (or a default) */
	int listed;                          /* the screen's capabilities: 1 lists it, 0 does not, -1 not read (yet) */
} DdcVal;
typedef struct {
	uint32_t id;                         /* CGDirectDisplayID */
	uint32_t vendor, model, serial;
	char name[DDC_NAME];
	int via;                             /* DDC_VIA_* */
	int answers;                         /* 1: it has replied to a read; 0: no reply yet (writes may still work) */
	int soft;                            /* software dimming is in use for brightness */
	int softpct;                         /* its level, 100 = off */
	int busy;                            /* reads or capabilities still being fetched */
	DdcVal v[DDC_NV];
	unsigned char inputs[16];            /* input codes from the capabilities (VCP 0x60 values) */
	int ninputs;
	char caps[512];                      /* the capabilities string as the screen sent it ("" when none) */
} DdcScreen;

int  ddc_start(void (*log)(const char *line)); /* once; 0 ok, -1 not available on this OS. log may be 0 */
void ddc_stop(void);                       /* end the worker (pane closed); the screens keep their settings */
void ddc_restore(void);                    /* software dimming off (the menu app quits) */
void ddc_soft_reapply(void);               /* the dimmed screens' gamma again (another process reset it) */
int  ddc_count(void);                      /* external screens known now */
int  ddc_get(int i, DdcScreen *out);       /* a copy; 0 ok */
int  ddc_index_of(uint32_t id);            /* the slot of a CGDirectDisplayID, -1 */
void ddc_set(int i, int slot, int value);  /* queued, newest wins; the copy shows it at once */
void ddc_set_bright_all(int percent);      /* every external screen, 0-100: the main slider, keys, sync */
void ddc_rescan(int delay_ms);             /* screens changed (plug, wake, mirror): look again after delay_ms */
void ddc_refresh(void);                    /* read the values again */
void ddc_pause(int ms);                    /* no bus traffic for ms (wake: framebuffers powering); < 0 held until the next >= 0 (sleep, switched out) */
void ddc_set_nogamma(int on);              /* 1 in the pane: levels only, the menu app sets the gamma */
void ddc_soft_hold(int on);                /* 1 at sleep / switch-out: saved gamma back; 0 at wake: dim again */
void ddc_set_softdim(int mode);            /* 0 never, 1 when DDC does not answer (default), 2 always */
int  ddc_vcp(int slot);                    /* the VCP code of a slot */
const char *ddc_input_name(int code, char *buf, int n);
const char *ddc_via_name(int via);
int  ddc_is_soft(int i);                   /* brightness goes by gamma (DDCSoftDim and whether it answers): the pane writes DDCSoftPct */
int  ddc_generation(void);                 /* bumps when anything a UI shows changed */
#endif
