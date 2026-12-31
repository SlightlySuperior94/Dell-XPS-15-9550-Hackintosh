// xps_flavour.h (xps-1224t, 25 Dec 2026): our Lilu plug-ins come as a release and a debug build of the same source.
// Release (-DXPS_RELEASE): no log line is built in. Debug (-DDEBUG): all of them; the detailed ones with -liludbgall,
// which Troubleshooting sets. The arguments are still checked by the compiler, never evaluated. panic() stays in both.
#pragma once
#ifdef XPS_RELEASE
#define lilu_os_log xpsNoLog     // the lines inside Lilu's own headers (evector) go here
#endif
#include <Headers/kern_util.hpp>
#if defined(XPS_RELEASE) == defined(DEBUG)
#error "one of XPS_RELEASE and DEBUG"
#endif
#ifdef XPS_RELEASE
extern "C" void xpsNoLog(const char *, ...) {}
#undef SYSLOG_COND
#undef SYSTRACE_COND
#define SYSLOG_COND(cond, module, str, ...) do { if (0 && (cond)) lilu_os_log("%s" str, module, ## __VA_ARGS__); } while (0)
#define SYSTRACE_COND(cond, module, str, ...) SYSLOG_COND(cond, module, str, ## __VA_ARGS__)
#endif
