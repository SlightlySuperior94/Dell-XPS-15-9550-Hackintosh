/* xps_log.h - quiet1 (25 Dec 2026, owner): the one
 * flag for our apps, pane and tools. The boot-arg -liludbgall is there only on a Troubleshooting install. Include it after
 * syslog's declaration: every syslog() below it, UI_SAY too, then does nothing on a Release install. */
#ifndef XPS_LOG_H
#define XPS_LOG_H
extern int sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen);
static int xpsLogOn(void) {
	static int on = -1;                          /* the boot-args can't change without a restart */
	if (on < 0) {
		char ba[2048];
		size_t n = sizeof ba - 1;
		ba[0] = 0;
		if (sysctlbyname("kern.bootargs", ba, &n, 0, 0)) n = 0;
		ba[n < sizeof ba ? n : sizeof ba - 1] = 0;
		on = __builtin_strstr(ba, "-liludbgall") != 0;
	}
	return on;
}
#define syslog(...) do { if (xpsLogOn()) (syslog)(__VA_ARGS__); } while (0)
#endif
