//
//  Debug.hpp
//  RealtekCardReader
//
//  Created by FireWolf on 2/11/20.
//  Revised by FireWolf on 6/9/20.
//  Adopted by FireWolf on 2/17/21 for Darwin Kernel.
//  Copyright © 2020 FireWolf. All rights reserved.
//

#ifndef Debug_h
#define Debug_h

#include <IOKit/IOLib.h>
#include <stdarg.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOMemoryDescriptor.h>

// xps-1224t (25 Dec 2026): release build (-DXPS_RELEASE): no log line at all; the arguments are checked, never evaluated. Every other
// build logs with the boot-arg -liludbgall, which Troubleshooting sets, and the DInfo lines (every register access, tens of
// thousands a minute) only with -rtsxdbg as well. A failed passert() still stops the system in every build.
static inline bool rtsxArg(const char* name)
{
    char value[8];
    return PE_parse_boot_argn(name, value, sizeof(value));
}

#ifdef XPS_RELEASE
static inline bool rtsxLog() { return false; }
static inline bool rtsxVerbose() { return false; }
#else
static inline bool rtsxLog()
{
    static int on = -1;
    if (on < 0) on = rtsxArg("-liludbgall");
    return on == 1;
}

static inline bool rtsxVerbose()
{
    static int on = -1;
    if (on < 0) on = rtsxLog() && rtsxArg("-rtsxdbg");
    return on == 1;
}
#endif
#define IOLog(...) do { if (rtsxLog()) (IOLog)(__VA_ARGS__); } while (0)
#define OSLog IOLog

#define MODULE "RTSX: "

#ifndef __cplusplus
    #define __PRETTY_FUNCTION__ __func__
#endif

#ifdef DEBUG
#define pinfo(fmt, ...) \
{                       \
    if (rtsxVerbose()) OSLog(MODULE "%s DInfo: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
};
#else
#define pinfo(fmt, ...) {}
#endif

#ifdef DEBUG
#define pinfof(fmt, ...) \
{                        \
    if (rtsxVerbose()) OSLog(MODULE "%s DInfo: " fmt, __PRETTY_FUNCTION__, ##__VA_ARGS__); \
};
#else
#define pinfof(fmt, ...) {}
#endif

#define pmesg(fmt, ...) \
{                       \
    OSLog(MODULE "%s PInfo: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
};

#define perr(fmt, ...) \
{                      \
    OSLog(MODULE "%s Error: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
};

#define pwarning(fmt, ...) \
{                          \
    OSLog(MODULE "%s Warning: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
};

#define passert(cond, fmt, ...) \
{ \
    if (!(cond)) \
    { \
        OSLog(MODULE "%s Assertion Failed: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
        panic(MODULE "Assertion triggered in file %s at line %d\n", __FILE__, __LINE__); \
    } \
};

#define psoftassert(cond, fmt, ...) \
{ \
    if (!(cond)) \
    { \
        OSLog(MODULE "%s Soft Assertion Failed: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
        OSLog(MODULE "Assertion triggered in file %s at line %d\n", __FILE__, __LINE__); \
    } \
};

#define pfatal(fmt, ...) \
{ \
    panic(MODULE "%s Fatal Error: " fmt "\n", __PRETTY_FUNCTION__, ##__VA_ARGS__); \
};

#ifdef DEBUG
static inline void pbufcol(const void* buffer, size_t length)
{
    if (!rtsxVerbose()) return;
    for (auto index = 0; index < length; index += 1)
    {
        pinfo("[%02d] 0x%02X", index, reinterpret_cast<const UInt8*>(buffer)[index]);
    }
}

static inline void pbufrow(const void* buffer, size_t length)
{
    if (!rtsxVerbose()) return;
    for (auto index = 0; index < length; index += 1)
    {
        OSLog("%02X", reinterpret_cast<const UInt8*>(buffer)[index]);
    }
    
    OSLog("\n");
}

static inline void pbuf(const void* buffer, size_t length, size_t column = 8)
{
    if (!rtsxVerbose()) return;
    UInt8* ptr = const_cast<UInt8*>(reinterpret_cast<const UInt8*>(buffer));
    
    auto nrows = length / column;
    
    for (auto row = 0; row < nrows; row += 1)
    {
        OSLog("RTSX: [%04lu] ", row * column);
        
        pbufrow(ptr, column);
        
        ptr += column;
    }
    
    if (nrows * column < length)
    {
        OSLog("RTSX: [%04lu] ", nrows * column);
        
        pbufrow(ptr, length - nrows * column);
    }
}

static inline void pbuf(IOMemoryDescriptor* descriptor, size_t length, size_t column = 8)
{
    if (!rtsxVerbose()) return;
    auto buffer = IOMalloc(length);
    
    psoftassert(descriptor->readBytes(0, buffer, length) == length, "Failed to read the memory descriptor contents.");
    
    pbuf(buffer, length, column);
    
    IOFree(buffer, length);
}

static inline void pdma(IODMACommand* dma, IOByteCount length, IOByteCount column)
{
    if (!rtsxVerbose()) return;
    auto buffer = IOMalloc(length);
    
    psoftassert(dma->readBytes(0, buffer, length) == length, "Failed to read the DMA contents.");
    
    pbuf(buffer, length, column);
    
    IOFree(buffer, length);
}
#else
static inline void pbufcol(const void* buffer, size_t length) {}
static inline void pbufrow(const void* buffer, size_t length) {}
static inline void pbuf(const void* buffer, size_t length, size_t column = 8) {}
static inline void pbuf(const IOMemoryDescriptor*, size_t length, size_t column = 8) {}
static inline void pdma(IODMACommand* dma, IOByteCount length, IOByteCount column) {}
#endif

#endif /* Debug_h */
