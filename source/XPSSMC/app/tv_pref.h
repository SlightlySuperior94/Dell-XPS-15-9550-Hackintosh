/* tv_pref.h (tn1): org.xpssmc.tv, the TVs paired over Wi-Fi. A domain of its own: Collect Logs copies org.xpssmc.monitor,
   and a TV's key and address belong in no log. Shared by the menu app (does all the talking) and the pane (asks, shows).
     Tv.<v>.<m>.<s>   kind, id, second id, address, name (tab between them): the TV that screen is
     Key.<v>.<m>.<s>  the key an LG gave us when it was paired
     Now.<v>.<m>.<s>  state, volume, muted (for the pane)
     List             the last search: a line per TV: kind, id, name
     Ask              the pane's wish: second, counter, <v>.<m>.<s>, verb (f find, p pair, x forget, v volume, m mute, r read), value */
#ifndef TV_PREF_H
#define TV_PREF_H
enum { TN_IDLE, TN_OK, TN_LOOKING, TN_PROMPT, TN_NOANSWER, TN_REFUSED, TN_REPAIR, TN_FIXED, TN_BLOCKED, TN_NONE };
enum { TN_LG = 1, TN_CAST = 2 };
static void twSet(const char *key, const char *v) {   /* "" removes it */
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef a = CFStringCreateWithCString(0, "org.xpssmc.tv", kCFStringEncodingUTF8);
	CFStringRef s = v && v[0] ? CFStringCreateWithCString(0, v, kCFStringEncodingUTF8) : 0;
	if (k && a) {
		CFPreferencesSetAppValue(k, s, a);
		CFPreferencesAppSynchronize(a);
	}
	if (s) CFRelease(s);
	if (k) CFRelease(k);
	if (a) CFRelease(a);
}
static void twSync(void) {                         /* what the other program wrote */
	CFStringRef a = CFStringCreateWithCString(0, "org.xpssmc.tv", kCFStringEncodingUTF8);
	if (a) { CFPreferencesAppSynchronize(a); CFRelease(a); }
}
static int twGet(const char *key, char *out, int n) {   /* 1 when there is one */
	CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingUTF8);
	CFStringRef a = CFStringCreateWithCString(0, "org.xpssmc.tv", kCFStringEncodingUTF8);
	CFTypeRef v = k && a ? CFPreferencesCopyAppValue(k, a) : 0;
	int ok = v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)v, out, n, kCFStringEncodingUTF8);
	if (!ok) out[0] = 0;
	if (v) CFRelease(v);
	if (k) CFRelease(k);
	if (a) CFRelease(a);
	return ok && out[0];
}
/* the next field of a tab-separated line; the line is cut up */
static char *twField(char **p) {
	char *s = *p, *t = s;
	while (*t && *t != '\t' && *t != '\n') t++;
	*p = *t == '\t' ? t + 1 : t;
	*t = 0;
	return s;
}
static void twKey(const char *what, const DdcScreen *s, char *k, int n) {
	snprintf(k, (size_t)n, "%s.%u.%u.%u", what, (unsigned)s->vendor, (unsigned)s->model, (unsigned)s->serial);
}
#endif
