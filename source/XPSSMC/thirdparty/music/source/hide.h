// hide.h: which property reads are refused, and for whom. No kernel headers, so test/ can build it on its own.
#pragma once

// The graphics chip's video-engine properties: IOGVACodec, IOGVAHEVCDecode, ..., IOVARendererID, IOVARendererSubID.
static inline bool isVideoEngineKey(const char *n) {
	if (!n || n[0] != 'I' || n[1] != 'O') return false;
	if (n[2] == 'G' && n[3] == 'V' && n[4] == 'A') return true;
	static const char r[] = "IOVARenderer";
	for (int i = 0; r[i]; i++) if (n[i] != r[i]) return false;
	return true;
}

// Exactly "Music", so "Music Player" or "MusicCacheExtension" keep the normal answer.
static inline bool isMusicName(const char *p) {
	return p && p[0] == 'M' && p[1] == 'u' && p[2] == 's' && p[3] == 'i' && p[4] == 'c' && p[5] == 0;
}
