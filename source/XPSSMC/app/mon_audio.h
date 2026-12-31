/* mon_audio: sound controls for the XPSSMC pane (20 Nov). Two back ends, both plain C:
 *  - CoreAudio's HAL (AudioObject* property calls, 10.6+): works with whichever driver owns the codec, Apple's AppleHDA
 *    (native, 10.8+ default since 19 Nov) or VoodooHDA: devices, default device, port / source, volume, balance, mute,
 *    sample rate, play-through.
 *  - VoodooHDA's own mixer through VoodooHDAUserClient (Shared.h of github.com/CloverHackyColor/VoodooHDA: channel
 *    table mapped with kVoodooHDAChannelNames, kVoodooHDAActionSetMixer / SetMath through struct method 0), the same
 *    protocol VoodooHDA.prefPane 1.2 uses: every OSS mixer control the codec path has, noise reduction, stereo base. */
#ifndef MON_AUDIO_H
#define MON_AUDIO_H
#include "mon_sys.h"

#define AUD_MAXDEV 8
#define AUD_MAXSRC 8
#define AUD_MAXRATE 8
typedef struct {
	int ndev, cur;                               /* devices with streams in this direction; index of the default (-1) */
	uint32_t dev[AUD_MAXDEV];
	char devName[AUD_MAXDEV][64];
	int nsrc, curSrc, srcSettable;               /* ports / sources of the default device */
	uint32_t src[AUD_MAXSRC];
	char srcName[AUD_MAXSRC][48];
	int hasVol, volSettable, vol;                /* 0 - 100 */
	int hasDb; double db;
	int hasBal, bal;                             /* -100 (left) .. 100 (right) */
	int hasMute, mute;
	int nrate, curRate, rateSettable;            /* Hz */
	int rate[AUD_MAXRATE];
	int hasThru, thru;
	int channels;
} AudSide;
typedef struct { AudSide out, in; int applehda, voodoohda; } AudState;

void aud_read(AudState *s);
int aud_set_default(int input, uint32_t dev);
int aud_set_source(int input, uint32_t src);
int aud_set_volume(int input, int pct);
int aud_set_balance(int input, int bal);
int aud_set_mute(int input, int on);
int aud_set_rate(int input, int hz);
int aud_set_thru(int on);

#define VH_MAXCH 8
#define VH_MIX 25
typedef struct {
	int present, nch;
	char chName[VH_MAXCH][33];
	struct { int id, value, enabled; char name[33]; } mix[VH_MAXCH][VH_MIX];
	int noise[VH_MAXCH], base[VH_MAXCH], vectorize[VH_MAXCH], stereo[VH_MAXCH];
} VhState;
void vh_read(VhState *s);
int vh_set_mixer(int ch, int mixId, int value);          /* value 0 - 100 */
int vh_set_math(int ch, int vectorize, int stereo, int noise, int base);   /* noise, base 0 - 15 */
const char *vh_mixer_title(const char *oss);             /* "pcm" -> "PCM" ... */

/* UI round 2: no subwoofer code (the XPS 15 9550 has none); the codec dump stays (XPSSMC --codec-dump) */
int aud_out_running(void);                      /* the default output device is playing (no verbs sent) */
int sub_codec_dump(void);                       /* 2.6: prints every widget (the app's --codec-dump) */
#endif
