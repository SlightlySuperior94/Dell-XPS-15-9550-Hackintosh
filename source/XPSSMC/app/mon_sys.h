/* The few CoreFoundation / IOKit / libSystem declarations the monitor uses (built without an Apple SDK; the matching
 * symbols are listed in the tbd files). Types and constants as in the 10.6 SDK headers. */
#ifndef MON_SYS_H
#define MON_SYS_H
#include <stddef.h>
#include <stdint.h>

typedef const void *CFTypeRef;
typedef const struct __CFString *CFStringRef;
typedef const struct __CFBoolean *CFBooleanRef;
typedef const struct __CFNumber *CFNumberRef;
typedef const struct __CFDictionary *CFDictionaryRef;
typedef struct __CFDictionary *CFMutableDictionaryRef;
typedef const struct __CFData *CFDataRef;
typedef const struct __CFAllocator *CFAllocatorRef;
typedef struct __CFRunLoop *CFRunLoopRef;
typedef struct __CFRunLoopTimer *CFRunLoopTimerRef;
typedef const struct __CFURL *CFURLRef;
typedef unsigned long CFTypeID;
typedef long CFIndex;
typedef uint32_t CFStringEncoding;
typedef unsigned char Boolean;
typedef double CFAbsoluteTime;
typedef double CFTimeInterval;
typedef unsigned long CFOptionFlags;
#define kCFStringEncodingUTF8 0x08000100
#define kCFNumberSInt32Type 3
#define kCFNumberSInt64Type 4
typedef struct { CFIndex version; void *info; const void *(*retain)(const void *); void (*release)(const void *);
	CFStringRef (*copyDescription)(const void *); } CFRunLoopTimerContext;
typedef void (*CFRunLoopTimerCallBack)(CFRunLoopTimerRef timer, void *info);

extern CFStringRef CFStringCreateWithCString(CFAllocatorRef alloc, const char *cStr, CFStringEncoding encoding);
extern Boolean CFStringGetCString(CFStringRef s, char *buffer, CFIndex bufferSize, CFStringEncoding encoding);
extern CFTypeRef CFRetain(CFTypeRef cf);
extern void CFRelease(CFTypeRef cf);
extern CFTypeID CFGetTypeID(CFTypeRef cf);
extern CFTypeID CFBooleanGetTypeID(void);
extern Boolean CFBooleanGetValue(CFBooleanRef b);
extern CFTypeID CFNumberGetTypeID(void);
extern Boolean CFNumberGetValue(CFNumberRef n, int type, void *valuePtr);
extern CFNumberRef CFNumberCreate(CFAllocatorRef alloc, int type, const void *valuePtr);
extern CFTypeID CFStringGetTypeID(void);
extern CFTypeID CFDictionaryGetTypeID(void);
extern const void *CFDictionaryGetValue(CFDictionaryRef d, const void *key);
extern CFTypeID CFDataGetTypeID(void);
typedef const struct __CFArray *CFArrayRef;
extern CFTypeID CFArrayGetTypeID(void);
extern CFIndex CFArrayGetCount(CFArrayRef a);
extern const void *CFArrayGetValueAtIndex(CFArrayRef a, CFIndex i);
extern CFIndex CFDataGetLength(CFDataRef d);
extern const uint8_t *CFDataGetBytePtr(CFDataRef d);
extern const CFBooleanRef kCFBooleanTrue;
extern const CFBooleanRef kCFBooleanFalse;
extern CFRunLoopRef CFRunLoopGetMain(void);
extern const CFStringRef kCFRunLoopCommonModes;
extern CFAbsoluteTime CFAbsoluteTimeGetCurrent(void);
extern CFRunLoopTimerRef CFRunLoopTimerCreate(CFAllocatorRef allocator, CFAbsoluteTime fireDate, CFTimeInterval interval,
	CFOptionFlags flags, CFIndex order, CFRunLoopTimerCallBack callout, CFRunLoopTimerContext *context);
extern void CFRunLoopAddTimer(CFRunLoopRef rl, CFRunLoopTimerRef timer, CFStringRef mode);
extern void CFRunLoopTimerSetNextFireDate(CFRunLoopTimerRef timer, CFAbsoluteTime fireDate);
extern CFTypeRef CFPreferencesCopyAppValue(CFStringRef key, CFStringRef applicationID);
extern void CFPreferencesSetAppValue(CFStringRef key, CFTypeRef value, CFStringRef applicationID);
extern Boolean CFPreferencesAppSynchronize(CFStringRef applicationID);

typedef uint32_t io_object_t;
typedef int kern_return_t;
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern io_object_t IOServiceGetMatchingService(uint32_t masterPort, CFDictionaryRef matching);
extern kern_return_t IOServiceGetMatchingServices(uint32_t masterPort, CFDictionaryRef matching, io_object_t *existing);
extern io_object_t IOIteratorNext(io_object_t iterator);
extern kern_return_t IORegistryEntryCreateIterator(io_object_t entry, const char *plane, uint32_t options, io_object_t *iterator);
extern kern_return_t IOObjectGetClass(io_object_t object, char *className);
extern kern_return_t IORegistryEntryCreateCFProperties(io_object_t entry, CFMutableDictionaryRef *properties,
	CFAllocatorRef allocator, uint32_t options);
extern kern_return_t IORegistryEntrySetCFProperty(io_object_t entry, CFStringRef propertyName, CFTypeRef property);
extern kern_return_t IOObjectRelease(io_object_t object);
extern io_object_t IORegistryEntryFromPath(uint32_t masterPort, const char *path);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_object_t entry, CFStringRef key, CFAllocatorRef allocator, uint32_t options);
/* IOGraphicsLib (IOKit.framework): value 0.0-1.0 of an IODisplayParameters range, here "brightness" */
extern kern_return_t IODisplaySetFloatParameter(io_object_t service, uint32_t options, CFStringRef parameterName, float value);

extern kern_return_t IORegistryEntryGetParentEntry(io_object_t entry, const char *plane, io_object_t *parent);
/* XPS 2.7: interest notifications (the XPSSMC Wi-Fi key message) */
typedef struct IONotificationPort *IONotificationPortRef;
typedef struct __CFRunLoopSource *CFRunLoopSourceRef;
typedef void (*IOServiceInterestCallback)(void *refcon, io_object_t service, uint32_t messageType, void *messageArgument);
extern IONotificationPortRef IONotificationPortCreate(uint32_t masterPort);
extern CFRunLoopSourceRef IONotificationPortGetRunLoopSource(IONotificationPortRef notify);
extern kern_return_t IOServiceAddInterestNotification(IONotificationPortRef notifyPort, io_object_t service,
	const char *interestType, IOServiceInterestCallback callback, void *refCon, io_object_t *notification);
extern void CFRunLoopAddSource(CFRunLoopRef rl, CFRunLoopSourceRef source, CFStringRef mode);
extern int system(const char *command);
extern Boolean IOObjectConformsTo(io_object_t object, const char *className);
/* XPS 2.8.8: new devices behind the USB-C port (mon_app.c re-detects outside screens) */
typedef void (*IOServiceMatchingCallback)(void *refcon, io_object_t iterator);
extern kern_return_t IOServiceAddMatchingNotification(IONotificationPortRef notifyPort, const char *notificationType,
	CFMutableDictionaryRef matching, IOServiceMatchingCallback callback, void *refCon, io_object_t *notification);

/* 1.8: Mach host statistics, interfaces, file system (libSystem) */
extern uint32_t mach_host_self(void);
extern uint32_t mach_task_self_;
extern kern_return_t host_processor_info(uint32_t host, int flavor, uint32_t *out_count, int **out_info, uint32_t *out_info_count);
extern kern_return_t host_statistics(uint32_t host, int flavor, int *info, uint32_t *count);
extern kern_return_t host_statistics64(uint32_t host, int flavor, int *info, uint32_t *count);   /* 10.6+ */
extern kern_return_t vm_deallocate(uint32_t task, uintptr_t address, uintptr_t size);
extern kern_return_t mach_port_deallocate(uint32_t task, uint32_t name);
struct mon_ifaddrs { struct mon_ifaddrs *ifa_next; char *ifa_name; unsigned int ifa_flags; unsigned char *ifa_addr;
	unsigned char *ifa_netmask; unsigned char *ifa_dstaddr; unsigned char *ifa_data; };
extern int getifaddrs(struct mon_ifaddrs **out);
extern void freeifaddrs(struct mon_ifaddrs *p);
struct mon_statvfs { unsigned long f_bsize, f_frsize; unsigned int f_blocks, f_bfree, f_bavail, f_files, f_ffree, f_favail;
	unsigned long f_fsid, f_flag, f_namemax; unsigned long pad[4]; };
extern int statvfs(const char *path, struct mon_statvfs *out);
extern int getloadavg(double *avg, int n);
extern int strcmp(const char *a, const char *b);
extern void *memset(void *p, int c, size_t n);
extern void *memcpy(void *d, const void *s, size_t n);

extern int snprintf(char *str, size_t size, const char *format, ...);
extern char *strstr(const char *haystack, const char *needle);
extern char *strchr(const char *s, int c);            /* readings7f */
extern long time(long *t);                            /* readings7f */
extern void CFRunLoopTimerInvalidate(CFRunLoopTimerRef t);
extern int strncmp(const char *a, const char *b, size_t n);
extern size_t strlen(const char *s);
extern size_t strspn(const char *s, const char *accept);
extern char *getenv(const char *name);
extern int access(const char *path, int mode);
extern int sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen);
extern int unlink(const char *path);
extern int mkdir(const char *path, unsigned short mode);
typedef struct __sFILE FILE;
extern FILE *fopen(const char *path, const char *mode);
extern int fputs(const char *s, FILE *f);
extern int fclose(FILE *f);
extern char *fgets(char *s, int n, FILE *f);                   /* 2.8.1: the pane reads pmset -g custom */
extern FILE *popen(const char *command, const char *mode);
extern int pclose(FILE *f);
extern int sscanf(const char *s, const char *format, ...);


/* 2.7.7: distributed notifications (the pane asks the menu bar app to show Permissions & Setup) */
typedef struct __CFNotificationCenter *CFNotificationCenterRef;
typedef void (*CFNotificationCallback)(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object,
	CFDictionaryRef userInfo);
extern CFNotificationCenterRef CFNotificationCenterGetDistributedCenter(void);
extern void CFNotificationCenterAddObserver(CFNotificationCenterRef center, const void *observer, CFNotificationCallback cb,
	CFStringRef name, const void *object, long suspensionBehavior);
extern void CFNotificationCenterPostNotification(CFNotificationCenterRef center, CFStringRef name, const void *object,
	CFDictionaryRef userInfo, Boolean deliverImmediately);

#endif
