/* 1.7: USB strings, variable names, battery record, SMBIOS anchors, ACPI memory regions */
#define main xps_main
#include "xps.c"
#undef main
#include <sys/mman.h>
static unsigned short ustr_[130]; static EFI_STATUS EFIAPI gs_(void *u, u16 l, u8 i, u16 **o) { *o = ustr_; return 0; }
static int has_(const char *f, const char *q) { F *x = find(f); int l = 0; while (q[l]) l++; for (u32 i = 0; x && i + l <= x->l; i++) { int j = 0; while (j < l && x->d[i + j] == (u8)q[j]) j++; if (j == l) return 1; } return 0; }
static int nv_; static EFI_STATUS EFIAPI nxt(UN *n, u16 *w, EFI_GUID *g) { static const char *v[] = {"Boot0000", "A0CEC8112233", "A0CEC8112233\\0005", "Setup", "ConIn"}; if (nv_ >= 5) return 14; int i = 0; for (; v[nv_][i]; i++) w[i] = (u8)v[nv_][i]; w[i] = 0; nv_++; return 0; }
static EFI_STATUS EFIAPI gv_(u16 *w, EFI_GUID *g, u32 *a, UN *n, void *d) { memcpy(d, "xxABCD123yy", 11); *n = 11; *a = 7; return 0; }
static EFI_STATUS EFIAPI mmap_(UN *sz, u8 *m, UN *k, UN *ds, u32 *v) { memset(m, 0, 48); *(u32 *)m = 10; *(u64 *)(m + 8) = 0xBFD9D000u; *(u64 *)(m + 24) = 3; *sz = 48; *ds = 48; *k = 1; *v = 1; return 0; }
int main(void) { static F top, dir; static u8 bs[4096], rs[4096]; static SYSTEM_TABLE st; static struct { void *a, *b; } co; setup(&top); setup(&dir); gDir = &dir.p; gTop = &top.p; gStall = (STALL)m_stall; gST = &st; st.BS = (void *)bs; st.RT = (void *)rs; for (int i = 0; i < 60; i++) st.BS->f[i] = (void *)none; co.b = (void *)cprint; st.ConOut = con = (void *)&co; int fail = 0;
#define CK(n, x) do { int k_ = (x); printf("  %-58s %s\n", n, k_ ? "OK" : "FAIL"); if (!k_) fail = 1; } while (0)
    static USBIO io; ((void **)io.f)[10] = (void *)gs_; static const char *in[] = {"CN0FFX0D72487616B4A2", "CN0FFX0D7248761K09D7A00", "Integrated_Webcam_HD", "BCM20702A0", "Dell Computer Corp"};
    clean(); for (int k = 0; k < 5; k++) { int i = 0; for (; in[k][i]; i++) ustr_[i] = (u8)in[k][i]; ustr_[i] = 0; usbstr(&io, 0x409, 1, 1); } flush("u.txt"); fwrite_all("c.txt", gChip, gChipLen);
    CK("webcam part numbers blanked", !has_("u.txt", "FFX0D") && !has_("c.txt", "FFX0D") && has_("u.txt", "XXXXXXXXXXXXXXXXXXXX")); CK("product names kept", has_("u.txt", "Integrated_Webcam_HD") && has_("u.txt", "BCM20702A0") && has_("u.txt", "Dell Computer Corp"));
    clean(); gNPriv = 0; privadd("ABCD123", 7); st.RT->f[7] = (void *)nxt; st.RT->f[6] = (void *)gv_; vars(); CK("network address as a variable name blanked", !has_("uefi-vars.txt", "A0CEC8") && has_("uefi-vars.txt", "Boot0000") && has_("uefi-vars.txt", "XXXXXXXXXXXX")); CK("Setup contents kept, service tag in them blanked", has_("uefi-vars.txt", "Setup") && !has_("uefi-vars.txt", "ABCD123") && !has_("uefi-vars.txt", "41 42 43 44"));
    clean(); static u8 b[] = {22, 26, 0, 22, 0, 1, 0, 2, 3, 2, 0xD8, 0x20, 0xF8, 0x2A, 0, 5, 0x34, 0x12, 0, 0, 4, 10, 0, 0, 0, 0, 'L', 'G', 'C', 0, '0', '4', '2', '0', '9', 0, 'D', 'E', 'L', 'L', 0, 'L', 'I', 'O', 'N', 0, 0, 127, 4, 0, 0, 0, 0}; dell_smbios(b, sizeof b); { F *f = find("dell-smbios.txt"); int o = 0; for (u32 i = 0; f && i < f->l; i++) if (o || (f->d[i] == 'b' && f->d[i + 1] == 'a' && f->d[i + 2] == 't' && f->d[i + 3] == 't' && f->d[i + 7] == ':')) { o = 1; putchar(f->d[i]); if (f->d[i] == '\n') break; } }
    CK("battery: maker, chemistry, 84080 mWh, no serial", has_("dell-smbios.txt", "battery: LGC DELL, LION, design 84080 mWh, 11000 mV") && !has_("dell-smbios.txt", "04209"));
    u8 e[32]; memset(e, 0, 32); memcpy(e, "_SM_", 4); e[5] = 0x1F; int z = smsum(e); u8 c = 0; for (int i = 0; i < 0x1F; i++) c += e[i]; e[4] = -c; CK("stray SMBIOS anchor refused, a real one taken", !z && smsum(e)); memset(e, 0, 32); memcpy(e, "_SM3_", 5); e[6] = 0x18; c = 0; for (int i = 0; i < 0x18; i++) c += e[i]; e[5] = -c; CK("64-bit anchor taken", smsum(e));
    /* second review */
    clean(); gNPriv = 0; gNUu = 0; privadd("ABCD123", 7); { const char *q = "Dock UART abcd123"; int i = 0; for (; q[i]; i++) ustr_[i] = (u8)q[i]; ustr_[i] = 0; } gChipLen = 0; usbstr(&io, 0x409, 1, 1); flush("u.txt");
    CK("a known private string in a USB name blanked", !has_("u.txt", "abcd123") && has_("u.txt", "Dock UART XXXXXXX"));
    static u8 t1[] = {1, 27, 0, 1, 1, 2, 3, 0, 0x44, 0x45, 0x4C, 0x4C, 0x51, 0, 0x10, 0x4B, 0x80, 0x34, 0xB7, 0xC0, 0x4F, 0x44, 0x50, 0x32, 6, 0, 0, 'D', 0, 'X', 0, '1', 0, 0}; smpriv1(t1, t1 + sizeof(t1), 0);
    u8 z2[96]; memset(z2, 1, 96); memcpy(z2 + 9, t1 + 8, 16); memcpy(z2 + 40, "4c4c4544-0051-4b10-8034-b7c04f445032", 36); privblank(z2, 96); { int l = 0; for (int i = 0; i < 16; i++) l |= z2[9 + i] != 'X'; for (int i = 0; i < 36; i++) l |= z2[40 + i] != 'X'; CK("SMBIOS UUID blanked, raw and as text", !l && z2[8] == 1 && z2[25] == 1 && z2[76] == 1); }
    u8 *o = mmap((void *)0x71000000, 0x10000, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); memcpy(o, "IntelGraphicsMem", 16); o[0x17] = 2; *(u32 *)(o + 0x58) = 0x1F; for (int i = 0x1C00; i < 0x2000; i++) o[i] = 0x77;
    machine(); W(dev(0, 2, 0), 0xFC, 0x71000000); clean(); gSumLen = 0; opregion(); { F *f = find("igd-opregion.bin"); int l = !f; for (int i = 0x1C00; f && i < 0x2000; i++) l |= f->d[i] != (i < 0x1D04 ? 0 : 0x77); CK("graphics OpRegion: the panel's EDID cleared, the rest whole", !l); }
    ((u32 *)(o + 0x58))[0] = 0xF; clean(); opregion(); { F *f = find("igd-opregion.bin"); CK("graphics OpRegion without mailbox 5: untouched", f && f->d[0x1C00] == 0x77); }
    { static u8 T_[128] = "DSDT"; memcpy(T_ + 36, "\x5B\x80GNVS\x00\x0C\x4C\xEC\xD9\xBF\x0B\x00\x01\x5B\x80SMI1\x00\x0C\x4D\xED\xD9\xBF\x0C\x00\x02\x00\x00", 32); u32 l = 90; memcpy(T_ + 4, &l, 4);      /* the published Aspire 6930G DSDT: SMI1 is not aligned */
      for (int i = 0; i < 0x3000; i++) nvb[i] = i * 7 + (i >> 8); st.BS->f[4] = (void *)mmap_; clean(); gTab[0] = T_; gNTab = 1; nvsdump(); F *a = find("acpi-GNVS.bin"), *b = find("acpi-SMI1.bin");
      CK("ACPI memory regions, one not aligned with a 32-bit length", a && a->l == 256 && !memcmp(a->d, nvb + 0x1C4C, 256) && b && b->l == 512 && !memcmp(b->d, nvb + 0x1D4D, 512)); }
    printf(fail ? "BAD\n" : "ALL OK\n"); return fail; }
