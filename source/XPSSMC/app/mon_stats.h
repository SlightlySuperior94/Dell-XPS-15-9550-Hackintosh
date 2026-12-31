/* Acer 5920G Monitor 1.8 - system statistics that need no kext: CPU load per core, memory, swap, disk, load average,
 * uptime, GPU load / video memory (the accelerator's PerformanceStatistics), network interfaces with their rates. */
#ifndef MON_STATS_H
#define MON_STATS_H
#include "mon_model.h"

#define MON_MAXCPU 32                          /* acc1: was 8 */
#define MON_MAXNET 4

typedef struct MonNet {
	char name[12];                         /* "en0" */
	int wifi;                              /* an IO80211 interface */
	int link;                              /* 1 link up, 0 down, MON_NA unknown */
	int mbit;                              /* link speed, Mbit/s (0 unknown) */
	char ip[20], mac[20];
	unsigned long long rx, tx;             /* bytes since boot (32-bit kernel counters, unwrapped here) */
	int rx_rate, tx_rate;                  /* bytes per second since the previous call; MON_NA on the first */
} MonNet;

typedef struct MonStats {
	int ncpu, cpu_pct[MON_MAXCPU];         /* busy percent since the previous call; MON_NA on the first */
	long long mem_total, mem_wired, mem_active, mem_inactive, mem_free;      /* bytes */
	long long mem_used, mem_comp;          /* 1210k: Activity Monitor's Memory Used (app + wired + compressed), compressed; 0 = unknown */
	long long swap_used, swap_total;
	long long disk_total, disk_free;       /* the startup volume */
	int load100[3];                        /* load averages x 100 */
	long long uptime_s;
	int gpu_pct, gpu_mem_pct;              /* accelerator load; MON_NA when the driver has no statistics */
	long long vram_used, vram_free;        /* bytes; -1 unknown */
	int nnet;
	MonNet net[MON_MAXNET];
} MonStats;

void mon_stats(MonStats *s);
#define MON_STATS_BASE 1                   /* processor, memory, disk space, uptime */
#define MON_STATS_GPU 2                    /* reads the graphics driver's registry entry */
#define MON_STATS_NET 4                    /* reads the network interfaces' registry entries */
void mon_stats_part(MonStats *s, int what);

/* text helpers (integer arithmetic) */
void mon_bytes(long long v, char *out, size_t n);          /* "1.52 GB", "734 MB", "12 KB" */
void mon_rate(int bytes_per_s, char *out, size_t n);       /* "1.2 MB/s", "340 KB/s", "0 KB/s" */
void mon_duration(long long s, char *out, size_t n);       /* "3 d 4 h", "5 h 12 min", "42 min" */

#endif
