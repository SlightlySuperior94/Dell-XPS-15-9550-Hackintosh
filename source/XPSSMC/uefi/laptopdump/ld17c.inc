/* ---- 1.7 processor and memory side: cpu-all.txt, msr-all.txt, hostbridge.txt, smbus.txt, spd-NN.bin ---- */
static u32 bf(u32 v, int hi, int lo) { return (v >> lo) & (hi - lo > 30 ? ~0u : (1u << (hi - lo + 1)) - 1); }
static void bits(u32 v, const char *const *n, int cnt) { int k = 0; for (int i = 0; i < cnt; i++) if ((v >> i & 1) && n[i]) { ps(k++ ? ", " : " "); ps(n[i]); } if (!k) ps(" none"); }

static const char *const gWhy[] = {"PROCHOT", "thermal", 0, 0, "residency limit", "running average thermal", "VR hot", "VR current", "other (electrical)", 0, "power limit 1", "power limit 2", "turbo limit (graphics: inefficient)", "turbo attenuation"};
static void why(const char *n, u32 v) { ps(n); ps(": now"); bits(v & 0xFFFF, gWhy, 14); ps("; since the log was last cleared"); bits(v >> 16, gWhy, 14); nl(); }

/* == 1. rdmsr that survives #GP. Our own copy of the IDT is live only around one rdmsr, interrupts off. == */
#if defined(__x86_64__) && (!defined(DUMP_DRIVER) || defined(FULL_ONCE))
#define HAVE_TRAP 1
#ifdef MOCK_MMIO
int msr_try(u32 m, u32 *lo, u32 *hi); int trap_test(void);
#else
__attribute__((used)) u64 ld_old13;                /* the firmware's own #GP handler, for a fault that is not ours */
__asm__(".text\n.globl ld_gp, ld_rdmsr\n"
        "ld_gp:  pushq %rax\n leaq ld_rd(%rip), %rax\n cmpq %rax, 16(%rsp)\n jne 1f\n"       /* 0 rax, 8 error code, 16 RIP */
        "        leaq ld_fix(%rip), %rax\n movq %rax, 16(%rsp)\n popq %rax\n addq $8, %rsp\n iretq\n"
        "1:      popq %rax\n jmpq *ld_old13(%rip)\n"
        "ld_rdmsr: movq %rdx, %r8\n xorl %eax, %eax\n xorl %edx, %edx\n"                      /* ecx = msr, rdx = u32 out[2] */
        "ld_rd:  rdmsr\n movl %eax, (%r8)\n movl %edx, 4(%r8)\n movl $1, %eax\n retq\n"
        "ld_fix: xorl %eax, %eax\n retq\n");
extern void ld_gp(void); extern int __attribute__((ms_abi)) ld_rdmsr(u32 msr, u32 *out);
#pragma pack(push, 1)
typedef struct { u16 lim; u64 base; } DTR;
#pragma pack(pop)
static u64 gIdt[512] __attribute__((aligned(16))); static DTR gOurs = {4095, 0};
static int trap_arm(void) {                        /* build the copy; nothing is loaded yet */
    u64 cr4, h = (u64)(UN)ld_gp; u16 cs; DTR o;
    __asm__ volatile("movq %%cr4, %0" : "=r"(cr4)); __asm__ volatile("movw %%cs, %0" : "=r"(cs)); __asm__ volatile("sidt %0" : "=m"(o));
    if ((cr4 >> 23 & 1) || (cr4 >> 32 & 1) || o.lim < 14 * 16 - 1) return 0;                 /* CET or FRED: an iretq fix-up is not enough */
    const u64 *f = (const u64 *)(UN)o.base; u32 n = (o.lim + 1u) / 8; if (n > 512) n = 512;
    for (u32 i = 0; i < 512; i++) gIdt[i] = i < n ? f[i] : 0;
    if (!(gIdt[26] >> 47 & 1)) return 0;
    ld_old13 = (gIdt[26] & 0xFFFF) | (gIdt[26] >> 32 & 0xFFFF0000u) | gIdt[27] << 32;
    gIdt[26] = (h & 0xFFFF) | (u64)cs << 16 | 0x8E00ull << 32 | (h >> 16 & 0xFFFF) << 48;    /* interrupt gate, DPL 0, IST 0 */
    gIdt[27] = h >> 32; gOurs.base = (u64)(UN)gIdt;
    return 1;
}
static int msr_try(u32 m, u32 *lo, u32 *hi) {      /* 1 = read, 0 = the processor refused it (#GP) */
    u64 fl; DTR o; u32 v[2] = {0, 0}; int ok;
    __asm__ volatile("pushfq\n popq %0\n cli" : "=r"(fl) : : "memory");
    __asm__ volatile("sidt %0" : "=m"(o)); __asm__ volatile("lidt %0" : : "m"(gOurs) : "memory");
    ok = ld_rdmsr(m, v);
    __asm__ volatile("lidt %0" : : "m"(o) : "memory"); __asm__ volatile("pushq %0\n popfq" : : "r"(fl) : "memory", "cc");
    *lo = v[0]; *hi = v[1]; return ok;
}
static int trap_test(void) {                       /* 400000F0h can never exist (SDM), 1Bh always does; the IDT must be back */
    DTR a, b; u32 l, h;
    if (!trap_arm()) return 0;
    __asm__ volatile("sidt %0" : "=m"(a));
    int bad = msr_try(0x400000F0, &l, &h), good = msr_try(0x1B, &l, &h) && (l >> 11 & 1);
    __asm__ volatile("sidt %0" : "=m"(b));
    return !bad && good && a.lim == b.lim && a.base == b.base;
}
#endif
#endif

/* == 2. CPUID, all subleaves; microcode revision without a write == */
static u32 gCpuMax;
static void cpul(u32 l, u32 s, u32 *r) { cpuid(l, s, r); hx(l, 8); pc(' '); hx(s, 2); ps(": "); for (int k = 0; k < 4; k++) { hx(r[k], 8); pc(' '); } nl(); }
static void cpuid17(void) {
    u32 r[4], q[4], e7[4] = {0, 0, 0, 0}, emax; u64 xs;
    cpuid(0, 0, r); gCpuMax = r[0]; if (gCpuMax >= 7) cpuid(7, 0, e7);
    ps("CPUID (leaf subleaf: eax ebx ecx edx)\r\n");
    for (u32 l = 0; l <= gCpuMax && l < 0x24; l++) {
        if ((l == 0x12 && !(e7[1] >> 2 & 1)) || (l == 0x14 && !(e7[1] >> 25 & 1))) { hx(l, 8); ps(" not supported (CPUID 7 says so)"); nl(); continue; }
        cpul(l, 0, r); u32 n = r[0];
        if (l == 4) for (u32 s = 1; s < 16 && (r[0] & 31); s++) cpul(l, s, r);
        else if (l == 7 || l == 0x14 || l == 0x17 || l == 0x18) for (u32 s = 1; s <= n && s < 32; s++) cpul(l, s, r);
        else if (l == 0xB || l == 0x1F) for (u32 s = 1; s < 8 && (r[2] >> 8 & 255); s++) cpul(l, s, r);
        else if (l == 0xD) { cpul(l, 1, q); xs = (u64)(r[3] | q[3]) << 32 | (r[0] | q[2]); for (u32 s = 2; s < 63; s++) if (xs >> s & 1) cpul(l, s, r); }
        else if (l == 0xF || l == 0x10) { for (u32 s = 1; s < 4; s++) cpul(l, s, r); }
        else if (l == 0x12) { cpul(l, 1, r); for (u32 s = 2; s < 10; s++) { cpul(l, s, r); if (!(r[0] & 15)) break; } }
    }
    cpuid(0x80000000u, 0, r); emax = r[0];
    for (u32 l = 0x80000000u; l <= emax && l < 0x80000020u; l++) cpul(l, 0, r);
    ps("Max leaf "); hx(gCpuMax, 2); ps(gCpuMax < 0x16 ? " (below 16h: check \"limit CPUID\", MSR 1A0 bit 22)" : ""); nl();
    if (gCpuMax >= 0x16) { cpuid(0x15, 0, r); cpuid(0x16, 0, q); ps("Base "); dec(q[0] & 0xFFFF); ps(" MHz, max turbo "); dec(q[1] & 0xFFFF); ps(" MHz, bus "); dec(q[2] & 0xFFFF); ps(" MHz, TSC = crystal * "); dec(r[1]); pc('/'); dec(r[0]); nl(); }
    if (gCpuMax >= 7) { ps("HWP "); cpuid(6, 0, r); dec(r[0] >> 7 & 1); ps(", HDC "); dec(r[0] >> 13 & 1); ps(", SGX "); dec(e7[1] >> 2 & 1); ps(", microcode adds IBRS "); dec(e7[3] >> 26 & 1); ps(" STIBP "); dec(e7[3] >> 27 & 1);
        ps(" L1D flush "); dec(e7[3] >> 28 & 1); ps(" SSBD "); dec(e7[3] >> 31); ps(" MD_CLEAR "); dec(e7[3] >> 10 & 1); ps(" SRBDS_CTRL "); dec(e7[3] >> 9 & 1); nl(); }
}

#ifdef HAVE_TRAP
/* == 3. MSRs. Every one goes through the trap, so an MSR that is absent, or off, is a line "refused", not a crash == */
static const struct { u32 m; const char *n; } gM[] = {
    {0x10, "TSC"}, {0x17, "PLATFORM_ID"}, {0x1B, "APIC_BASE"}, {0x34, "SMI_COUNT"}, {0x35, "CORE_THREAD_COUNT"}, {0x3A, "FEATURE_CONTROL"}, {0x3B, "TSC_ADJUST"}, {0x48, "SPEC_CTRL"},
    {0xCE, "PLATFORM_INFO"}, {0xE2, "PKG_CST_CONFIG_CONTROL"}, {0xE4, "PMG_IO_CAPTURE_BASE"}, {0xE7, "MPERF"}, {0xE8, "APERF"}, {0xFE, "MTRRCAP"}, {0x10A, "ARCH_CAPABILITIES"}, {0x122, "TSX_CTRL"}, {0x123, "MCU_OPT_CTRL"},
    {0x13A, "BOOT_GUARD_SACM_INFO"}, {0x13C, "FEATURE_CONFIG"}, {0x140, "MISC_FEATURES_ENABLES"}, {0x179, "MCG_CAP"}, {0x17A, "MCG_STATUS"}, {0x198, "PERF_STATUS"}, {0x199, "PERF_CTL"}, {0x19A, "CLOCK_MODULATION"},
    {0x19B, "THERM_INTERRUPT"}, {0x19C, "THERM_STATUS"}, {0x1A0, "MISC_ENABLE"}, {0x1A2, "TEMPERATURE_TARGET"}, {0x1A4, "MISC_FEATURE_CONTROL"}, {0x1AA, "MISC_PWR_MGMT"}, {0x1AD, "TURBO_RATIO_LIMIT"},
    {0x1B0, "ENERGY_PERF_BIAS"}, {0x1B1, "PACKAGE_THERM_STATUS"}, {0x1B2, "PACKAGE_THERM_INTERRUPT"}, {0x1D9, "DEBUGCTL"}, {0x1F2, "SMRR_PHYSBASE"}, {0x1F3, "SMRR_PHYSMASK"}, {0x1FC, "POWER_CTL"},
    {0x250, "MTRR_FIX64K_00000"}, {0x258, "MTRR_FIX16K_80000"}, {0x259, "MTRR_FIX16K_A0000"}, {0x268, "MTRR_FIX4K_C0000"}, {0x269, "MTRR_FIX4K_C8000"}, {0x26A, "MTRR_FIX4K_D0000"}, {0x26B, "MTRR_FIX4K_D8000"},
    {0x26C, "MTRR_FIX4K_E0000"}, {0x26D, "MTRR_FIX4K_E8000"}, {0x26E, "MTRR_FIX4K_F0000"}, {0x26F, "MTRR_FIX4K_F8000"}, {0x277, "PAT"}, {0x2FF, "MTRR_DEF_TYPE"},
    {0x3F8, "PKG_C3_RESIDENCY"}, {0x3F9, "PKG_C6_RESIDENCY"}, {0x3FA, "PKG_C7_RESIDENCY"}, {0x3FC, "CORE_C3_RESIDENCY"}, {0x3FD, "CORE_C6_RESIDENCY"}, {0x3FE, "CORE_C7_RESIDENCY"},
    {0x480, "VMX_BASIC"}, {0x481, "VMX_PINBASED_CTLS"}, {0x482, "VMX_PROCBASED_CTLS"}, {0x483, "VMX_EXIT_CTLS"}, {0x484, "VMX_ENTRY_CTLS"}, {0x485, "VMX_MISC"}, {0x486, "VMX_CR0_FIXED0"}, {0x487, "VMX_CR0_FIXED1"}, {0x488, "VMX_CR4_FIXED0"},
    {0x489, "VMX_CR4_FIXED1"}, {0x48A, "VMX_VMCS_ENUM"}, {0x48B, "VMX_PROCBASED_CTLS2"}, {0x48C, "VMX_EPT_VPID_CAP"}, {0x48D, "VMX_TRUE_PINBASED"}, {0x48E, "VMX_TRUE_PROCBASED"}, {0x48F, "VMX_TRUE_EXIT"}, {0x490, "VMX_TRUE_ENTRY"}, {0x491, "VMX_VMFUNC"},
    {0x500, "SGX_SVN_STATUS"}, {0x601, "VR_CURRENT_CONFIG (PL4)"}, {0x606, "RAPL_POWER_UNIT"}, {0x60A, "PKGC3_IRTL"}, {0x60B, "PKGC6_IRTL"}, {0x60C, "PKGC7_IRTL"}, {0x60D, "PKG_C2_RESIDENCY"},
    {0x610, "PKG_POWER_LIMIT"}, {0x611, "PKG_ENERGY_STATUS"}, {0x613, "PKG_PERF_STATUS"}, {0x614, "PKG_POWER_INFO"}, {0x618, "DRAM_POWER_LIMIT"}, {0x619, "DRAM_ENERGY_STATUS"}, {0x61B, "DRAM_PERF_STATUS"}, {0x61C, "DRAM_POWER_INFO"}, {0x620, "RING_RATIO_LIMIT"},
    {0x630, "PKG_C8_RESIDENCY"}, {0x631, "PKG_C9_RESIDENCY"}, {0x632, "PKG_C10_RESIDENCY"}, {0x633, "PKGC8_IRTL"}, {0x634, "PKGC9_IRTL"}, {0x635, "PKGC10_IRTL"}, {0x638, "PP0_POWER_LIMIT"}, {0x639, "PP0_ENERGY_STATUS"}, {0x63A, "PP0_POLICY"},
    {0x640, "PP1_POWER_LIMIT"}, {0x641, "PP1_ENERGY_STATUS"}, {0x642, "PP1_POLICY"}, {0x648, "CONFIG_TDP_NOMINAL"}, {0x649, "CONFIG_TDP_LEVEL_1"}, {0x64A, "CONFIG_TDP_LEVEL_2"}, {0x64B, "CONFIG_TDP_CONTROL"}, {0x64C, "TURBO_ACTIVATION_RATIO"},
    {0x64D, "PLATFORM_ENERGY_COUNTER"}, {0x64E, "PPERF"}, {0x64F, "CORE_PERF_LIMIT_REASONS"}, {0x652, "PKG_HDC_CONFIG"}, {0x658, "WEIGHTED_CORE_C0"}, {0x659, "ANY_CORE_C0"}, {0x65A, "ANY_GFXE_C0"}, {0x65B, "CORE_GFXE_OVERLAP_C0"}, {0x65C, "PLATFORM_POWER_LIMIT"},
    {0x6B0, "GRAPHICS_PERF_LIMIT_REASONS"}, {0x6B1, "RING_PERF_LIMIT_REASONS"}, {0x770, "PM_ENABLE"}, {0x771, "HWP_CAPABILITIES"}, {0x772, "HWP_REQUEST_PKG"}, {0x773, "HWP_INTERRUPT"}, {0x774, "HWP_REQUEST"}, {0x777, "HWP_STATUS"},
    {0xC80, "DEBUG_INTERFACE"}, {0xDA0, "XSS"}, {0xDB0, "PKG_HDC_CTL"}, {0xC0000080u, "EFER"}};
#define NM (sizeof(gM) / sizeof(gM[0]))
static u32 gMl[NM], gMh[NM]; static u8 gMk[NM];
static int mg(u32 m, u32 *l, u32 *h) { for (u32 i = 0; i < NM; i++) if (gM[i].m == m) { *l = gMl[i]; *h = gMh[i]; return gMk[i]; } *l = *h = 0; return 0; }
static void mline(u32 m, u32 l, u32 h, int ok, const char *n) { hx(m, m > 0xFFFF ? 8 : 4); ps(": "); if (ok) { hx(h, 8); pc(' '); hx(l, 8); } else ps("refused (#GP)    "); pc(' '); ps(n); nl(); }
static void d1(u32 tenths) { dec(tenths / 10); pc('.'); dec(tenths % 10); }
static void watt(u32 raw, u32 pu) { d1(((raw & 0x7FFF) * 10) >> pu); ps(" W"); }
static void plim(const char *n, u32 v, u32 un) {   /* one 32-bit half of a RAPL limit: 14:0 power, 15 on, 16 clamp, 21:17 Y, 23:22 Z */
    u32 y = bf(v, 21, 17), z = bf(v, 23, 22), tu = bf(un, 19, 16); u64 ms = ((u64)(1000 * (4 + z)) << y) >> (2 + tu);
    ps(n); watt(v, un & 15); ps(v >> 15 & 1 ? " on" : " off"); ps(v >> 16 & 1 ? ", clamp, " : ", "); if (ms >> 32) ps("very long"); else { dec((u32)ms); ps(" ms"); }
}
static void msrdec(void) {
    u32 l, h, un = 0, tj = 100; int hu = mg(0x606, &un, &h);
    static const char *cs[] = {"C0/C1", "C2", "C3", "C6", "C7", "C7s", "C8", "C9", "C10"};
    nl(); ps("Decoded\r\n");
    if (mg(0xE2, &l, &h)) { ps("Deepest package C-state allowed "); ps((l & 15) < 9 ? cs[l & 15] : "?"); ps(", CFG lock "); ps(l >> 15 & 1 ? "ON (writes to E2 refused)" : "off"); ps(", IO redirect "); dec(l >> 10 & 1); ps(", demote C3/C1 "); dec(l >> 25 & 1); dec(l >> 26 & 1); ps(", undemote "); dec(l >> 27 & 1); dec(l >> 28 & 1); nl();
        sum("CPU: CFG lock "); sum(l >> 15 & 1 ? "ON\r\n" : "off\r\n"); }
    if (mg(0xCE, &l, &h)) { ps("Ratios: base "); dec(bf(l, 15, 8)); ps(", lowest "); dec(bf(h, 15, 8)); ps(", turbo limits programmable "); dec(l >> 28 & 1); ps(", TDP limits programmable "); dec(l >> 29 & 1); ps(", extra TDP levels "); dec(h >> 1 & 3); nl(); }
    if (mg(0x1AD, &l, &h)) { ps("Turbo ratios 1/2/3/4 cores "); for (int i = 0; i < 4; i++) { if (i) pc('/'); dec(l >> 8 * i & 255); } nl(); }
    if (mg(0x1A2, &l, &h)) { tj = bf(l, 23, 16); ps("TjMax "); dec(tj); ps(" C, throttles "); dec(bf(l, 29, 24)); ps(" C earlier"); nl(); }
    if (mg(0x19C, &l, &h) && (l >> 31)) { ps("Core 0 "); dec(tj - bf(l, 22, 16)); ps(" C; log: thermal "); dec(l >> 1 & 1); ps(" PROCHOT "); dec(l >> 3 & 1); ps(" critical "); dec(l >> 5 & 1); ps(" power limit "); dec(l >> 11 & 1); nl(); }
    if (mg(0x1B1, &l, &h)) { ps("Package "); dec(tj - bf(l, 22, 16)); ps(" C; log: thermal "); dec(l >> 1 & 1); ps(" PROCHOT "); dec(l >> 3 & 1); ps(" critical "); dec(l >> 5 & 1); ps(" power limit "); dec(l >> 11 & 1); nl(); }
    if (hu && mg(0x610, &l, &h)) { ps("Package limits:"); plim(" PL1 ", l, un); plim("; PL2 ", h, un); ps(h >> 31 ? "; LOCKED" : "; not locked"); nl(); }
    if (hu && mg(0x614, &l, &h)) { ps("TDP "); watt(l, un & 15); nl(); }
    if (mg(0x601, &l, &h)) { ps("PL4 (peak) "); watt(bf(l, 12, 0), un & 15); ps(l >> 31 ? ", locked" : ""); nl(); }
    if (mg(0x64F, &l, &h)) why("Cores held back by", l);
    if (mg(0x6B0, &l, &h)) why("Graphics held back by", l);
    if (mg(0x6B1, &l, &h)) why("Ring held back by", l);
    if (mg(0x1FC, &l, &h)) { ps("Outside PROCHOT can throttle the CPU (BD PROCHOT) "); ps(l & 1 ? "yes" : "no"); ps(", C1E "); dec(l >> 1 & 1); nl(); }
    if (mg(0x1A0, &l, &h)) { ps("SpeedStep "); dec(l >> 16 & 1); ps(", turbo "); dec(!(h >> 6 & 1)); ps(", CPUID limited "); dec(l >> 22 & 1); ps(", MONITOR "); dec(l >> 18 & 1); nl(); }
    if (mg(0x770, &l, &h)) { ps("HWP (Speed Shift) "); ps(l & 1 ? "ON" : "off (so 771-777 are refused)"); if (mg(0x771, &l, &h)) { ps(": highest "); dec(l & 255); ps(" guaranteed "); dec(l >> 8 & 255); ps(" efficient "); dec(l >> 16 & 255); ps(" lowest "); dec(l >> 24); } if (mg(0x774, &l, &h)) { ps(", EPP "); dec(l >> 24); } nl(); }
    if (mg(0x3A, &l, &h)) { ps("VMX "); ps(l >> 2 & 1 ? "on" : "off"); ps(", SGX "); ps(l >> 18 & 1 ? "on" : "off"); ps(l & 1 ? ", locked" : ", not locked"); nl(); }
    if (mg(0x13A, &l, &h)) { ps("Boot Guard: capable "); dec(h & 1); ps(", verified boot "); dec(l >> 6 & 1); ps(", measured boot "); dec(l >> 5 & 1); ps(", enforced by fuses "); dec(l >> 4 & 1); nl(); }
    if (mg(0x34, &l, &h)) { ps("SMIs since reset "); dec(l); nl(); }
    static const struct { u16 m; const char *n; } ir[] = {{0x60A, "C3"}, {0x60B, "C6"}, {0x60C, "C7"}, {0x633, "C8"}, {0x634, "C9"}, {0x635, "C10"}};
    static const u32 tu[] = {1, 32, 1024, 32768, 1048576, 33554432, 0, 0};
    ps("Package C-state latency limits:"); for (int i = 0; i < 6; i++) if (mg(ir[i].m, &l, &h)) { pc(' '); ps(ir[i].n); pc(' '); if (l >> 15 & 1) { dec((u32)((u64)(l & 1023) * tu[l >> 10 & 7] >> 10)); ps(" us"); } else ps("unset"); } nl();
    static const struct { u16 m; const char *n; } rs[] = {{0x60D, "PC2"}, {0x3F8, "PC3"}, {0x3F9, "PC6"}, {0x3FA, "PC7"}, {0x630, "PC8"}, {0x631, "PC9"}, {0x632, "PC10"}};
    ps("Package C-states reached since reset:"); for (int i = 0; i < 7; i++) if (mg(rs[i].m, &l, &h)) { pc(' '); ps(rs[i].n); ps(l | h ? " yes" : " no"); } nl();
}
#endif
static void cpu17(void) {                          /* its own step: cpu() has written the short list before, so a stop here loses nothing */
    cpuid17(); flush("cpu-all.txt");
#ifdef HAVE_TRAP
    u32 r[4], f1[4], lo, hi; cpuid(1, 0, f1); u32 md = (f1[0] >> 4 & 15) | (f1[0] >> 12 & 0xF0);
    cpuid(0, 0, r); if (r[1] != 0x756E6547 || (f1[0] >> 8 & 15) != 6 || (md != 0x4E && md != 0x5E && md != 0x8E && md != 0x9E && md != 0xA5 && md != 0xA6)) return;       /* the table is for the Skylake family */
    if (f1[2] >> 31) { sum("MSRs: a hypervisor answers, only the short list in msr.txt\r\n"); return; }
    if (!trap_test()) { sum("MSRs: the fault trap did not pass its self test, only the short list in msr.txt\r\n"); return; }
    ps("MSRs of logical processor 0 (msr: high low name). \"refused\" = this processor or its state does not have it\r\n");
    cpuid(1, 0, r);                                /* loads the revision into 8Bh; no write of 8Bh needed */
    if (msr_try(0x8B, &lo, &hi)) { mline(0x8B, lo, hi, 1, "BIOS_SIGN_ID"); ps("Microcode revision "); hx(hi, 8); nl(); sum("CPU: microcode revision "); sumhx(hi, 8); sum("\r\n"); }
    int ref = 0;
    for (u32 i = 0; i < NM; i++) { gMk[i] = (u8)msr_try(gM[i].m, &gMl[i], &gMh[i]); ref += !gMk[i]; mline(gM[i].m, gMl[i], gMh[i], gMk[i], gM[i].n); }
    u32 l, h; int nv = mg(0xFE, &l, &h) ? (int)(l & 255) : 0;
    for (int i = 0; i < nv && i < 16; i++) { u32 b, m, bh, mh; if (msr_try(0x200 + 2 * i, &b, &bh) && msr_try(0x201 + 2 * i, &m, &mh)) { mline(0x200 + 2 * i, b, bh, 1, "MTRR_PHYSBASE"); mline(0x201 + 2 * i, m, mh, 1, m >> 11 & 1 ? "MTRR_PHYSMASK" : "MTRR_PHYSMASK (off)"); } }
    /* machine-check banks: what a crash or hang left behind survives a warm reset. STATUS first; ADDR / MISC only when it says they are valid */
    int nb = mg(0x179, &l, &h) ? (int)(l & 255) : 0, nerr = 0;
    for (int i = 0; i < nb && i < 32; i++) {
        u32 sl, sh; if (!msr_try(0x401 + 4 * i, &sl, &sh)) continue;
        mline(0x401 + 4 * i, sl, sh, 1, sh >> 31 ? "MC_STATUS: AN ERROR IS RECORDED" : "MC_STATUS");
        if (!(sh >> 31)) continue;
        nerr++;
        if (sh >> 26 & 1) { int ok = msr_try(0x402 + 4 * i, &l, &h); mline(0x402 + 4 * i, l, h, ok, "MC_ADDR"); }
        if (sh >> 27 & 1) { int ok = msr_try(0x403 + 4 * i, &l, &h); mline(0x403 + 4 * i, l, h, ok, "MC_MISC"); }
        ps("  bank "); dec((u32)i); ps(": code "); hx(sl & 0xFFFF, 4); ps(" model code "); hx(sl >> 16, 4); ps(sh >> 29 & 1 ? ", uncorrected" : ", corrected"); ps(sh >> 25 & 1 ? ", processor context lost" : ""); nl();
    }
    msrdec(); flush("msr-all.txt");
    sum("MSRs: msr-all.txt, "); sumhx((u32)ref, 2); sum(" refused, "); sumhx((u32)nerr, 2); sum(" machine-check bank(s) with an error left\r\n");
#endif
}

/* == 4. host bridge 00:00.0 and its memory blocks (reads only) == */
static int skl_host(void) { u32 id = cfg(0, 0, 0, 0); return (id & 0xFFFF) == 0x8086 && (id >> 16) >= 0x1900 && (id >> 16) <= 0x191F; }
static u64 hb64(u32 o) { return cfg(0, 0, 0, o) | (u64)cfg(0, 0, 0, o + 4) << 32; }
static void rl(u64 b, u32 o, const char *n) { hx(o, 4); ps(": "); hx(rr(b + o), 8); pc(' '); ps(n); nl(); }
static void vtd(const char *n, u64 bar) {
    ps("VT-d unit "); ps(n); ps(": "); hx64(bar); u64 b = bar & 0x7FFFFFF000ull;
    if (!(bar & 1) || !mmok(b, 0x1000)) { ps(" off"); nl(); return; }
    if (b < 0xFE000000u || b > 0xFEFFF000u) { ps(" is not where a chipset keeps it: not read"); nl(); return; }
    u32 ver = rr(b); if (ver == ~0u || !ver || ver > 0xFF) { ps(" gives no sane version: not read"); nl(); return; }
    u32 c = rr(b + 8), ch = rr(b + 12), g = rr(b + 0x1C), nf = bf(ch, 15, 8) + 1, fo = ((ch & 3) << 8 | c >> 24) * 16;       /* NFR 47:40, FRO 33:24 */
    kv("version", ver, 2); ps(" CAP "); hx(ch, 8); hx(c, 8); ps(" ECAP "); hx(rr(b + 0x14), 8); hx(rr(b + 0x10), 8); kv("GSTS", g, 8); ps(" root "); hx(rr(b + 0x24), 8); hx(rr(b + 0x20), 8); kv("FSTS", rr(b + 0x34), 8); kv("PMEN", rr(b + 0x64), 8); nl();
    ps("  DMA remapping "); ps(g >> 31 ? "ON" : "off"); ps(", interrupt remapping "); ps(g >> 25 & 1 ? "ON" : "off"); nl();
    for (u32 i = 0; i < nf && i < 8 && fo + 16 * i + 16 <= 0x1000; i++) { u64 f = b + fo + 16 * i; u32 w3 = rr(f + 12); if (w3 >> 31) { ps("  fault: device "); bdf(rr(f + 8) & 0xFFFF); kv("reason", w3 & 255, 2); ps(w3 >> 30 & 1 ? " read " : " write "); hx(rr(f + 4), 8); hx(rr(f), 8); nl(); } }
}
static void host17(void) {
    if (!skl_host()) return;
    static const struct { u8 o; const char *n; } hc[] = {{0x40, "PXPEPBAR"}, {0x48, "MCHBAR"}, {0x50, "GGC"}, {0x54, "DEVEN"}, {0x58, "PAVPC"}, {0x5C, "DPR"}, {0x60, "PCIEXBAR"}, {0x68, "DMIBAR"}, {0x70, "MESEG_BASE"}, {0x78, "MESEG_MASK"},
        {0x80, "PAM0-3"}, {0x84, "PAM4-6, LAC"}, {0x88, "SMRAMC"}, {0x90, "REMAPBASE"}, {0x98, "REMAPLIMIT"}, {0xA0, "TOM"}, {0xA8, "TOUUD"}, {0xB0, "BDSM"}, {0xB4, "BGSM"}, {0xB8, "TSEGMB"}, {0xBC, "TOLUD"}, {0xE4, "CAPID0_A"}, {0xE8, "CAPID0_B"}, {0xEC, "CAPID0_C"}};
    ps("Host bridge 00:00.0\r\n"); for (u32 i = 0; i < sizeof(hc) / sizeof(hc[0]); i++) { u32 o = hc[i].o; hx(o, 2); ps(": "); if (o == 0x40 || o == 0x48 || (o >= 0x60 && o <= 0x78) || (o >= 0x90 && o <= 0xA8)) hx(cfg(0, 0, 0, o + 4), 8); hx(cfg(0, 0, 0, o), 8); pc(' '); ps(hc[i].n); nl(); }
    u32 g = cfg(0, 0, 0, 0x50), de = cfg(0, 0, 0, 0x54), ca = cfg(0, 0, 0, 0xE4), cc = cfg(0, 0, 0, 0xEC), gms = g >> 8 & 255;
    static const char *dd[] = {"unlimited", "2667", "2400", "2133", "1867", "1600", "2933", "3200"};
    ps("Graphics stolen memory "); dec(gms < 0xF0 ? gms * 32 : (gms - 0xEF) * 4); ps(" MB at "); hx(cfg(0, 0, 0, 0xB0) & 0xFFF00000u, 8); ps(", GTT "); dec(bf(g, 7, 6) ? 1u << bf(g, 7, 6) : 0); ps(" MB, VGA "); ps(g >> 1 & 1 ? "off" : "on"); nl();
    ps("Devices on: PEG0 "); dec(de >> 3 & 1); ps(" PEG1 "); dec(de >> 2 & 1); ps(" PEG2 "); dec(de >> 1 & 1); ps(" graphics "); dec(de >> 4 & 1); ps(" thermal "); dec(de >> 7 & 1); ps("; VT-d "); ps(ca >> 23 & 1 ? "fused off" : "available"); ps("; DDR4 limit "); ps(dd[bf(cc, 19, 17)]); nl(); nl();
    u64 v = hb64(0x48), m = v & 0x7FFFFF8000ull;
    if ((v & 1) && mmok(m, 0x8000) && rr(m + 0x5000) != ~0u) {
        static const struct { u16 o; const char *n; } r[] = {{0x5000, "MAD_INTER_CHANNEL"}, {0x5004, "MAD_INTRA_CH0"}, {0x5008, "MAD_INTRA_CH1"}, {0x500C, "MAD_DIMM_CH0"}, {0x5010, "MAD_DIMM_CH1"}, {0x5060, "PM_SREF_CONFIG"}, {0x5400, "GFXVTBAR"}, {0x5404, "GFXVTBAR high"}, {0x5410, "VTVC0BAR"}, {0x5414, "VTVC0BAR high"},
            {0x5880, "DDR_PTM_CTL"}, {0x588C, "DDR_THERM_PERDIMM_STATUS"}, {0x58A8, "PACKAGE_THERM_MARGIN"}, {0x58B0, "DDR_DIMM_TEMPERATURE_C0"}, {0x58B4, "DDR_DIMM_TEMPERATURE_C1"}, {0x58E0, "DDR_POWER_LIMIT"}, {0x58E4, "DDR_POWER_LIMIT high"}, {0x58F0, "PACKAGE_RAPL_PERF_STATUS"},
            {0x58FC, "IA_PERF_LIMIT_REASONS"}, {0x5900, "GT_PERF_LIMIT_REASONS"}, {0x5918, "SA_PERF_STATUS"}, {0x5948, "GT_PERF_STATUS"}, {0x5978, "PACKAGE_TEMPERATURE"}, {0x597C, "PP0_TEMPERATURE"}, {0x5980, "PP1_TEMPERATURE"}, {0x5994, "RP_STATE_LIMITS"}, {0x5998, "RP_STATE_CAP"},
            {0x59A0, "PACKAGE_POWER_LIMIT"}, {0x59A4, "PACKAGE_POWER_LIMIT high"}, {0x5D10, "SSKPD"}, {0x5D14, "SSKPD high"}, {0x5DA8, "BIOS_RESET_CPL"}, {0x5E00, "MC_BIOS_REQ"}, {0x5E04, "MC_BIOS_DATA"}, {0x5F3C, "CONFIG_TDP_NOMINAL"}, {0x5F40, "CONFIG_TDP_LEVEL1"}, {0x5F48, "CONFIG_TDP_LEVEL2"}, {0x5F50, "CONFIG_TDP_CONTROL"}, {0x5F54, "TURBO_ACTIVATION_RATIO"}};
        ps("MCHBAR "); hx64(m); nl(); for (u32 i = 0; i < sizeof(r) / sizeof(r[0]); i++) rl(m, r[i].o, r[i].n);
        static const char *ty[] = {"DDR4", "DDR3", "LPDDR3", "?"}; u32 clk = rr(m + 0x5E04) & 15;
        ps("Memory "); ps(ty[rr(m + 0x5000) & 3]); ps(", clock multiplier "); dec(clk); ps(" x 133.33 MHz = about "); dec(clk * 26667 / 100); ps(" MT/s"); nl();
        for (u32 c = 0; c < 2; c++) {
            u32 d = rr(m + 0x500C + 4 * c); u64 t = m + 0x4000 + 0x400 * c; if (!(d & 0x3F003F)) { ps("Channel "); dec(c); ps(" empty\r\n"); continue; }
            for (u32 k = 0; k < 2; k++) { u32 w = d >> 16 * k; if (w & 63) { ps("Channel "); dec(c); ps(k ? " slot S " : " slot L "); dec(w & 63); ps(" GB x"); dec(8u << bf(w, 9, 8)); ps(", ranks "); dec((w >> 10 & 1) + 1); nl(); } }
            u32 p = rr(t), a = rr(t + 4), s = rr(t + 0x1C), o = rr(t + 0x70), f = rr(t + 0x23C);
            kv("TC_PRE", p, 8); kv("TC_ACT", a, 8); kv("SC_GS_CFG", s, 8); kv("TC_ODT", o, 8); kv("TC_RFTP", f, 8); nl();
            ps("  CL "); dec(bf(o, 20, 16)); ps(" tRCD/tRP "); dec(bf(p, 5, 0)); ps(" tRAS "); dec(bf(p, 14, 8)); ps(" CWL "); dec(bf(o, 25, 21)); ps(" tFAW "); dec(bf(a, 6, 0)); ps(" tRFC "); dec(bf(f, 25, 16)); ps(" tREFI "); dec(bf(f, 15, 0)); { static const char *const cr[4] = {"1N", "2N", "3N", "1N"}; ps(" command rate "); ps(cr[bf(s, 3, 2)]); } nl();
        }
        u32 gp = rr(m + 0x5948), rp = rr(m + 0x5998);
        ps("Graphics clocks: max "); dec((rp & 255) * 50); ps(" efficient "); dec((rp >> 8 & 255) * 50); ps(" min "); dec((rp >> 16 & 255) * 50); ps(" now "); dec(bf(gp, 25, 17) * 1667 / 100); ps(" MHz (0 = asleep)"); nl();
        ps("Temperatures: package "); dec(rr(m + 0x5978) & 255); ps(" cores "); dec(rr(m + 0x597C) & 255); ps(" graphics "); dec(rr(m + 0x5980) & 255); ps(" C; BIOS setup of power management finished "); dec(rr(m + 0x5DA8) & 1); nl();
        why("Graphics (MCHBAR) held back by", rr(m + 0x5900)); nl();
        if (!(ca >> 23 & 1)) { if (de >> 4 & 1) vtd("graphics", rr(m + 0x5400) | (u64)rr(m + 0x5404) << 32); vtd("everything else", rr(m + 0x5410) | (u64)rr(m + 0x5414) << 32); }
    } else { ps("MCHBAR off or silent: not read"); nl(); }
    v = hb64(0x68); m = v & 0x7FFFFFF000ull;
    if ((v & 1) && mmok(m, 0x1000) && rr(m) != ~0u) {
        u32 lc = rr(m + 0x84), ls = rr(m + 0x88); static const char *gt[] = {"?", "2.5", "5", "8"};
        ps("DMI link x"); dec(bf(ls, 25, 20)); pc(' '); ps(gt[bf(ls, 17, 16)]); ps(" GT/s, able to do x"); dec(bf(lc, 9, 4)); pc(' '); ps(gt[bf(lc, 1, 0)]); ps(", ASPM "); dec(ls & 3); kv("LCAP", lc, 8); kv("LCTL/LSTS", ls, 8); kv("LCTL2/LSTS2", rr(m + 0x98), 8); kv("UESTS", rr(m + 0x1C4), 8); kv("CESTS", rr(m + 0x1D0), 8); nl();
    }
    flush("hostbridge.txt"); sum("Host bridge, memory timings, power limits, VT-d: hostbridge.txt\r\n");
}

/* == 5. SMBus and DDR4 SPD, both pages == */
/* 1 = done, 0 = no answer (NACK), -1 = the controller hung, -2 = lost arbitration three times. prot 04 byte, 08 byte data, 0C word data */
static int smt(u16 b, u8 a, int rd, u8 cmd, u8 prot, u16 *v) {
    for (int t = 0; t < 3; t++) {
        u8 s = 0; for (int i = 0; i < 250 && (inb(b) & 1); i++) gStall(100);
        if (inb(b) & 1) return -1;
        outb(b, 0x9E);                             /* clear only the result bits: not 40 (semaphore), not 20 (alert) */
        outb((u16)(b + 4), (u8)(a << 1 | (rd ? 1 : 0))); outb((u16)(b + 3), cmd); outb((u16)(b + 2), (u8)(0x40 | prot));     /* INTREN 0: no SMI, no IRQ */
        for (int i = 0; i < 500; i++) { gStall(50); s = inb(b); if ((s & 0x1E) && !(s & 1)) break; }
        if (!(s & 0x1E) || (s & 1)) { outb((u16)(b + 2), 0x02); gStall(1000); outb((u16)(b + 2), 0); outb(b, 0x9E); return -1; }
        if (rd && (s & 0x1E) == 2) *v = (u16)(inb((u16)(b + 5)) | (prot == 0x0C ? inb((u16)(b + 6)) << 8 : 0));
        outb(b, (u8)(s & 0x9E));
        if (s & 0x10) return -1;
        if (s & 0x04) return 0;
        if (!(s & 0x08)) return 1;
        gStall(1000);
    }
    return -2;
}
static int spg_is(u16 b) { u16 v = 0; int r = smt(b, 0x36, 1, 0, 0x04, &v); return r == 1 ? 0 : r == 0 ? 1 : -1; }           /* ACK = page 0, NACK = page 1 */
static int spg(u16 b, int pg) { u16 v; for (int t = 0; t < 3; t++) { smt(b, (u8)(0x36 + pg), 0, 0, 0x04, &v); if (spg_is(b) == pg) return 1; } return 0; }
static u16 crc16(const u8 *p, u32 n) { u32 c = 0; while (n--) { c ^= (u32)*p++ << 8; for (int i = 0; i < 8; i++) c = c & 0x8000 ? c << 1 ^ 0x1021 : c << 1; } return (u16)c; }
static int spdread(u16 b, u8 a, u8 *d) { u16 v; int bad = 0; memset(d, 0xFF, 256); for (u32 o = 0; o < 256; o++) { int r = smt(b, a, 1, (u8)o, 0x08, &v); if (r == 1) d[o] = (u8)v; else if (r == -1 || ++bad > 8) return -1; } return bad; }
static void ns(const char *n, u32 mtb, u8 ftb) { u32 p = mtb * 125 + (u32)(int)(signed char)ftb; ps(n); dec(p / 1000); pc('.'); dec(p / 100 % 10); dec(p / 10 % 10); ps(" ns"); }
static void ddr4(const u8 *s, int p1) {
    static const u16 cap[] = {256, 512, 1024, 2048, 4096, 8192, 16384, 32768}; u32 w = 4u << (s[12] & 7), rk = bf(s[12], 5, 3) + 1, bus = 8u << (s[13] & 7), ck = s[18] * 125u + (u32)(int)(signed char)s[125];
    ps("  "); dec(cap[s[4] & 7] / 8 * (bus / w) * rk / 1024); ps(" GB, ranks "); dec(rk); ps(", chips x"); dec(w); ps((s[3] & 15) == 3 ? ", SO-DIMM" : ", other form"); ps(", rated "); dec(ck ? 2000000 / ck : 0); ps(" MT/s");
    ns(", tAA ", s[24], s[123]); ns(", tRCD ", s[25], s[122]); ns(", tRP ", s[26], s[121]); nl();
    ps("  checksum 1 "); ps(crc16(s, 126) == v16(s + 126) ? "good" : "BAD"); ps(", checksum 2 "); ps(crc16(s + 128, 126) == v16(s + 254) ? "good" : "BAD"); nl();
    if (p1) { ps("  maker "); hx(s[320], 2); hx(s[321], 2); ps(", part "); strz(s + 329, 20); ps(", made 20"); hx(s[323], 2); ps(" week "); hx(s[324], 2); ps(s[384] == 0x0C && s[385] == 0x4A ? ", has XMP" : ", no XMP"); nl(); chip(", part "); chipstr(s + 329, 20); }
}
static void smbus17(void) {                        /* replaces smbus() */
    u32 x = ~0u; for (u32 i = 0; i < gNDev; i++) { u32 y = gDev[i]; if ((cfg(DB(y), 0) & 0xffff) == 0x8086 && (cfg(DB(y), 8) >> 8) == 0x0C0500) { x = y; break; } }
    ps("Memory modules over the SMBus\r\n\r\n");
    if (x == ~0u) { ps("No Intel SMBus controller (class 0C05).\r\n"); goto out; }
    u16 b = (u16)(cfg(DB(x), 0x20) & 0xFFE0), v; u8 hc = cfg8(DB(x), 0x40);
    bdf(x); kv("id", cfg(DB(x), 0) >> 16, 4); kv("io", b, 4); kv("hostcfg", hc, 2); ps(hc >> 4 & 1 ? " (writes to 50-57 blocked until reset)" : " (SPD write lock is OFF)"); nl();
    if (!b || !(cfg16(DB(x), 4) & 1) || !(hc & 1) || (hc & 0x0C)) { ps("Host interface off, in I2C mode or in reset: not touched.\r\n"); goto out; }
    int mine = 0, was = 0; for (int i = 0; i < 250; i++) { u8 s = inb(b); if (s == 0xFF) { ps("No registers behind the port: not touched.\r\n"); goto out; } if (!(s & 0x40)) { mine = 1; break; } was |= s & 1; gStall(1000); }       /* the read that gives 0 takes the semaphore */
    if (!mine && was) { ps("In use by the firmware for 250 ms: not touched.\r\n"); goto out; }
    if (!mine) { ps("Semaphore left set with the bus idle for 250 ms: going on, and leaving it set.\r\n"); }
    u8 aux = inb((u16)(b + 0x0D)); if (aux & 3) outb((u16)(b + 0x0D), (u8)(aux & ~3));                                          /* no PEC, no 32-byte buffer; put back below */
    static u8 spd[8][512]; u8 ad[8], ty[8]; int n = 0, all4 = 1, odd = 0, dead = 0, half = lenovo();
    for (u32 a = 0x50; a <= (half ? 0x53u : 0x57u) && !dead; a++) { int r = smt(b, (u8)a, 1, 2, 0x08, &v); if (r == -1) dead = 1; if (r == 1) { ad[n] = (u8)a; ty[n] = (u8)v; if (v != 0x0C && v != 0x0E) { all4 = 0; if (v) odd = 1; } n++; } }
    if (dead) { ps("The controller stopped answering: given up.\r\n"); goto rel; }
    /* 36h / 37h are the page select of DDR4 SPD chips only. On DDR3 and older the same addresses WRITE-PROTECT THE CHIP FOR EVER. */
    int ddr = n && all4, p0 = 0, pg = 0;             /* byte 2 reads 0 when a chip arrives on page 1, so ask the memory controller too */
    if (n && skl_host()) { u64 m = hb64(0x48); if ((m & 1) && mmok(m & 0x7FFFFF8000ull, 0x8000)) { u32 t = rr((m & 0x7FFFFF8000ull) + 0x5000); ddr = t != ~0u && (t & 3) == 0 && !odd; } }
    if (ddr) {
        UN t = tplup(); pg = spg_is(b); p0 = pg == 0 || (pg == 1 && spg(b, 0));
        for (int i = 0; i < n && p0; i++) { if (smt(b, ad[i], 1, 2, 0x08, &v) == 1) ty[i] = (u8)v; if (ty[i] != 0x0C && ty[i] != 0x0E) p0 = ddr = 0; }
        tpldown(t); if (pg) { ps(pg == 1 ? "SPD page 1 was selected on arrival, set to 0 (the power-on state)\r\n" : "SPD page unknown\r\n"); }
    }
    for (int i = 0; i < n && !dead; i++) {
        u8 *d = spd[i]; memset(d, 0xFF, 512); int p1 = 0;
        if (spdread(b, ad[i], d) < 0) { hx(ad[i], 2); ps(": stopped answering"); nl(); continue; }
        if (ddr && p0) {
            UN t = tplup();
            if (spg(b, 1)) p1 = spdread(b, ad[i], d + 256) == 0;
            int back = spg(b, 0) && smt(b, ad[i], 1, 2, 0x08, &v) == 1 && v == ty[i]; tpldown(t);
            if (!back) { ps("PAGE 0 DID NOT COME BACK: shut down (not restart) before the next start\r\n"); sum("SMBus: SPD page 0 not restored, power off once\r\n"); dead = 1; }
            if (p1 && eq(d, d + 256, 256)) p1 = 0;
        }
        char nm[16] = "spd-00.bin"; hxto(nm + 4, ad[i], 2); fwrite_all(nm, d, p1 ? 512 : 256);
        hx(ad[i], 2); ps(": "); ps(ty[i] == 0x0C || ty[i] == 0x0E ? "DDR4" : ty[i] == 0x0B ? "DDR3" : ty[i] == 8 ? "DDR2" : "type "); if (ty[i] != 0x0C && ty[i] != 0x0E && ty[i] != 0x0B && ty[i] != 8) hx(ty[i], 2);
        ps(p1 ? ", 512 bytes in " : ", 256 bytes in "); ps(nm); nl(); chip("Memory module at SMBus "); chiphx(ad[i], 2);
        if (ddr) { ddr4(d, p1); if (d[14] >> 7) { static const u8 rg[] = {0, 1, 5, 6, 7}; ps("  temperature sensor"); for (int k = 0; k < 5; k++) if (smt(b, (u8)(0x18 | (ad[i] & 7)), 1, rg[k], 0x0C, &v) == 1) { pc(' '); hx(rg[k], 1); pc('='); hx((v >> 8 | v << 8) & 0xFFFF, 4); } nl(); } }
        else if (ty[i] == 0x0B) { ps("  part "); strz(d + 128, 18); nl(); chip(", part "); chipstr(d + 128, 18); } else if (ty[i] == 8) { ps("  part "); strz(d + 73, 18); nl(); chip(", part "); chipstr(d + 73, 18); }
        chip("\r\n");
    }
    if (!n) { ps("No module answers at 50-57"); nl(); }
rel:
    if (aux & 3) outb((u16)(b + 0x0D), aux);
    if (mine) outb(b, 0x40);                       /* give the semaphore back */
    sum("SMBus: "); sumhx((u32)n, 2); sum(" memory module(s) (smbus.txt, spd-*.bin)\r\n");
out:
    flush("smbus.txt");
}
