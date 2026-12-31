/* ==== 1.7: private strings, Dell and UEFI side. Everything here only reads; what is changed is changed in RAM copies. ==== */
#define L16(p) v16((const u8 *)(p))
#define L32(p) v32((const u8 *)(p))
#define L64(p) v64((const u8 *)(p))
static u8 gMap[48 * 1024]; static UN gMapSz, gMapDs;
static int maps(void) { UN k = 0; u32 v = 0; gMapSz = sizeof(gMap); gMapDs = 0;
    if (((GETMEMMAP)gST->BS->f[4])(&gMapSz, gMap, &k, &gMapDs, &v) || gMapDs < 40) { gMapSz = 0; return 0; } return 1; }
static int inram(u64 a, u64 n) {                    /* every byte in a RAM descriptor (types 1-7, 9, 10): no holes, no MMIO */
    if (!a || !n || n > 0x10000000 || a + n < a || !mmok(a, n)) return 0;
    for (int g = 0; g < 256; g++) {
        int hit = 0;
        for (UN o = 0; o + gMapDs <= gMapSz; o += gMapDs) {
            const u8 *d = gMap + o; u32 t = L32(d); u64 s = L64(d + 8), e = s + (L64(d + 24) << 12);
            if (a < s || a >= e || !((t >= 1 && t <= 7) || t == 9 || t == 10)) continue;
            if (a + n <= e) return 1;
            n -= e - a; a = e; hit = 1; break;
        }
        if (!hit) return 0;
    }
    return 0;
}
static void gd(const void *q) { const u8 *g = q; hx(L32(g), 8); pc('-'); hx(L16(g + 4), 4); pc('-'); hx(L16(g + 6), 4); pc('-');
    for (int k = 8; k < 16; k++) { hx(g[k], 2); if (k == 9) pc('-'); } }

/* ---- private strings (serial numbers, service tag, network addresses): collected before the first step from every SMBIOS copy,
   the ACPI tables, the device paths and the drives, then blanked in every raw copy that is written ---- */
static char gPriv[64][40]; static u32 gPl[64], gNPriv; static int gPrivOk, gDell;     /* gPrivOk: an SMBIOS table was found and searched */
static int same1(u8 a, char b) { return a == (u8)b || ((a | 32) == ((u8)b | 32) && (a | 32) >= 'a' && (a | 32) <= 'z'); }
static void privadd(const char *s, u32 max) {       /* one word of 5 and more characters with a digit in it; spaces around it are dropped */
    u32 l = 0, dg = 0, diff = 0;
    while (max && *s == ' ') { s++; max--; }
    while (l < max && s[l]) l++;
    while (l && s[l - 1] == ' ') l--;
    for (u32 i = 0; i < l; i++) { if (s[i] <= ' ' || s[i] > '~') return; if (s[i] >= '0' && s[i] <= '9') dg = 1; if (s[i] != s[0]) diff = 1; }
    if (l < 5 || l > 39 || !dg || !diff || gNPriv >= 64) return;
    for (u32 k = 0; k < gNPriv; k++) if (gPl[k] == l && eq(gPriv[k], s, l)) return;
    memcpy(gPriv[gNPriv], s, l); gPriv[gNPriv][l] = 0; gPl[gNPriv++] = l;
    for (u32 i = 0, a = 0; i <= l; i++) if (i == l || s[i] == '/') { if (i - a < l) privadd(s + a, i - a); a = i + 1; }       /* Dell board: /tag/number/ */
}
static void privmac(const u8 *m) {                  /* a network address: 12 digits, and with : or - */
    char t[18]; u32 z = 0; for (int i = 0; i < 6; i++) z |= m[i];
    if (!z || (m[0] & m[1] & m[2] & m[3] & m[4] & m[5]) == 0xFF) return;
    for (int w = 0; w < 3; w++) { u32 o = 0; for (int i = 0; i < 6; i++) { if (w && i) t[o++] = w == 1 ? ':' : '-'; hxto(t + o, m[i], 2); o += 2; }
        t[o] = 0; int dg = 0; for (u32 i = 0; i < o; i++) if (t[i] >= '0' && t[i] <= '9') dg = 1; if (dg) privadd(t, o); }
}
static u8 gUu[4][16]; static u32 gNUu;
static int fillu(const u8 *u) {                     /* 1.7.1: a UUID that many laptops share: all bytes the same, AMI's samples, 12345678-1234-5678-90AB-CDDEEFAABBCC */
    static const u8 k[16] = {0x78, 0x56, 0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x90, 0xAB, 0xCD, 0xDE, 0xEF, 0xAA, 0xBB, 0xCC};
    int df = 0, hi = 0; for (int i = 0; i < 16; i++) { df |= u[i] ^ u[0]; hi |= u[i] & 0xF0; }
    return !df || !hi || eq(u, k, 16);
}
static int fills(const char *s, u32 l) {            /* a serial number that was never filled in: it counts up, but for 3 characters (0123456789, 123456789ABC, MB-1234567890) */
    u32 r = 1, b = 1; for (u32 i = 1; i < l; i++) { r = s[i] == s[i - 1] + 1 || (s[i - 1] == '9' && (s[i] == '0' || (s[i] | 32) == 'a')) ? r + 1 : 1; if (r > b) b = r; }
    return b >= 5 && b + 3 >= l;
}
static void privuuid(const u8 *u) {                 /* the SMBIOS UUID: its 16 bytes, and as text */
    static const u8 od[16] = {3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15}; char t[37]; u32 o = 0;
    for (u32 k = 0; k < gNUu; k++) if (eq(gUu[k], u, 16)) return;
    if (fillu(u) || gNUu >= 4) return;
    for (int k = 0; k < 16; k++) { hxto(t + o, u[od[k]], 2); o += 2; if (k == 3 || k == 5 || k == 7 || k == 9) t[o++] = '-'; }
    t[36] = 0; privadd(t, 36); memcpy(gUu[gNUu++], u, 16);
}
static int hexval(u8 c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static u32 privblank(u8 *p, UN n) {                 /* 8 and 16 bits wide, large and small letters */
    u32 c = 0;
    for (u32 k = 0; k < gNPriv; k++) for (u32 w = 1; w <= 2; w++) {
        u32 l = gPl[k]; const char *s = gPriv[k];
        for (UN i = 0; i + l * w <= n; i++) {
            if (!same1(p[i], s[0])) continue;
            u32 j = 0; while (j < l && same1(p[i + j * w], s[j]) && (w == 1 || !p[i + j * w + 1])) j++;
            if (j == l) { for (j = 0; j < l; j++) p[i + j * w] = 'X'; c++; }
        }
    }
    for (u32 k = 0; k < gNUu; k++) for (UN i = 0; i + 16 <= n; i++) if (p[i] == gUu[k][0] && eq(p + i, gUu[k], 16)) { memset(p + i, 'X', 16); c++; }
    for (UN i = 0; i + 21 <= n; i++) if (p[i] == '_' && eq(p + i, "_AUXMAC_#", 9) && p[i + 9] != 'X') { memset(p + i + 9, 'X', 12); c++; }
    return c;
}
/* s = one SMBIOS structure. blank 0: remember its private strings. blank 1: overwrite them (RAM copy only). */
static void smpriv1(u8 *s, const u8 *end, int blank) {
    static const u8 f[][6] = {{1, 7}, {2, 7, 8}, {3, 7, 8}, {4, 0x20, 0x21}, {17, 0x18, 0x19}, {22, 7}, {39, 8, 9}};
    for (u32 i = 0; i < sizeof(f) / 6; i++) if (f[i][0] == s[0]) for (int k = 1; k < 6 && f[i][k]; k++) {
        if (f[i][k] >= s[1] || !s[f[i][k]]) continue;
        char *t = (char *)(UN)smstr(s, end, s[f[i][k]]);
        if (!blank) privadd(t, (u32)(end - (u8 *)t)); else while ((u8 *)t < end && *t) *t++ = 'X';
    }
    if (!blank && s[0] == 1 && s[1] >= 0x18) privuuid(s + 8);
    if (blank && s[0] == 1 && s[1] >= 0x18) memset(s + 8, 0, 16);                 /* UUID */
    if (blank && s[0] == 22 && s[1] >= 0x12) { s[0x10] = s[0x11] = 0; }          /* SBDS serial */
    if (s[0] == 11 && s[1] >= 5) for (u32 i = 1; i <= s[4]; i++) {                /* Dell 27[n]: Express Service Code = the service tag in base 10 */
        char *t = (char *)(UN)smstr(s, end, (u8)i); u32 l = 0, m = (u32)(end - (u8 *)t);
        if ((u8 *)t + 4 > end || !eq(t, "27[", 3)) continue;
        t += 3; m -= 3; while (l < m && l < 39 && t[l] && t[l] != ']') l++;
        if (!blank) privadd(t, l); else memset(t, 'X', l);
    }
}
static u8 *smnext(u8 *s, const u8 *end) { u8 *p = s + s[1]; while (p + 1 < end && (p[0] || p[1])) p++; return p + 2; }
static void smpriv(u8 *t, u32 tl, int blank) {
    u8 *end = t + tl; for (u8 *s = t; s + 4 <= end && s[1] >= 4 && s + s[1] <= end; s = smnext(s, end)) { smpriv1(s, end, blank); if (s[0] == 127) break; }
}
static const char *smmaker(const u8 *t, u32 tl) {
    const u8 *end = t + tl; for (u8 *s = (u8 *)(UN)t; s + 5 <= end && s[1] >= 5 && s + s[1] <= end && s[0] != 127; s = smnext(s, end)) if (s[0] == 1) return smstr(s, end, s[4]);
    return "";
}
/* 10000h + 16 bits of the MD5 of this laptop's own UUID, 0 = not found. No more bits: a Dell's UUID is its service tag. Without a
   real UUID the first real serial number of the laptop itself, its board or its case (1.7.1: not a memory module's, and no filler) */
static u32 gMe;
static void smid(const u8 *t, u32 tl) {
    const u8 *end = t + tl; MD5 m; char d[33];
    for (u8 *s = (u8 *)(UN)t; !gMe && s + 4 <= end && s[1] >= 4 && s + s[1] <= end && s[0] != 127; s = smnext(s, end)) if (s[0] == 1 && s[1] >= 0x18) {
        if (fillu(s + 8)) break;
        md5_start(&m); md5_add(&m, s + 8, 16); md5_end(&m, d); gMe = 0x10000 | (m.h[0] & 0xFFFF);
    }
    for (u8 *s = (u8 *)(UN)t; !gMe && s + 4 <= end && s[1] >= 4 && s + s[1] <= end && s[0] != 127; s = smnext(s, end)) if (s[0] >= 1 && s[0] <= 3 && s[1] > 7) {
        const char *q = smstr(s, end, s[7]); u32 l = 0; while (*q == ' ') q++;
        while ((const u8 *)q + l < end && q[l]) l++;
        while (l && q[l - 1] == ' ') l--;
        for (u32 k = 0; k < gNPriv && !gMe; k++) if (gPl[k] == l && eq(gPriv[k], q, l) && !fills(q, l)) { md5_start(&m); md5_add(&m, (const u8 *)q, l); md5_end(&m, d); gMe = 0x10000 | (m.h[0] & 0xFFFF); }
    }
}
static void privsm(const u8 *ep) {                  /* one SMBIOS entry point */
    u64 ta; u32 tl = smtab(ep, &ta); if (!tl) return;
    smpriv((u8 *)(UN)ta, tl, 0); if (!eq(smmaker((const u8 *)(UN)ta, tl), "Apple", 5)) { gPrivOk = 1; smid((const u8 *)(UN)ta, tl); }       /* the Mac's table alone does not know the laptop's */
    if (eq(smmaker((const u8 *)(UN)ta, tl), "Dell", 4)) gDell = 1;
}
/* whose dump from before 1.7 is it? gMe = this laptop's, 0 = it can't be told, else another one's. 1.6.x wrote the tables as they are */
static u32 oldid(const u16 *dir) {
    static const char *const f[] = {"smbios-bios.bin", "smbios3-bios.bin", "smbios-efi.bin", "smbios3-efi.bin"};
    static char kp[sizeof(gPriv)]; static u32 kl[sizeof(gPl) / 4]; static u8 ku[sizeof(gUu)]; u32 kn = gNPriv, kk = gNUu, me = gMe, got = 0;
    memcpy(kp, gPriv, sizeof(gPriv)); memcpy(kl, gPl, sizeof(gPl)); memcpy(ku, gUu, sizeof(gUu));
    for (int i = 0; i < 4 && !(got && got == me); i++) {
        u32 n = slurp(pth(dir, f[i]), big, 0x10001);
        if (n < 32 || eq(smmaker(big, n), "Apple", 5)) continue;
        gNPriv = gNUu = gMe = 0; smpriv(big, n, 0); smid(big, n); if (gMe) got = gMe;
    }
    memcpy(gPriv, kp, sizeof(gPriv)); memcpy(gPl, kl, sizeof(gPl)); memcpy(gUu, ku, sizeof(gUu)); gNPriv = kn; gNUu = kk; gMe = me;
    return got;
}
static int smsum(const u8 *p) {                     /* a real entry point: right length, bytes add up to 0 */
    u32 n = p[3] == '3' ? p[6] : p[5]; u8 c = 0; if (n < 0x18 || n > 0x20) return 0;
    while (n--) c = (u8)(c + *p++);
    return !c;
}
static void privcollect(void) {
    EFI_HANDLE *h = 0; UN n;
    if ((cfg(0, 0, 0, 0x2C) & 0xFFFF) == 0x1028) gDell = 1;
    for (u32 a = 0xF0000; a < 0x100000; a += 16) { const u8 *p = (const u8 *)(UN)a; if ((eq(p, "_SM3_", 5) || eq(p, "_SM_", 4)) && smsum(p)) privsm(p); }
    for (UN i = 0; i < gST->NTab; i++) { const u8 *p = gST->Tab[i].Table;
        if ((eq(&gST->Tab[i].Guid, &gSmbios, 16) || eq(&gST->Tab[i].Guid, &gSmbiosA, 16)) && eq(p, "_SM_", 4)) privsm(p);
        if ((eq(&gST->Tab[i].Guid, &gSmbios3, 16) || eq(&gST->Tab[i].Guid, &gSmbios3A, 16)) && eq(p, "_SM3_", 5)) privsm(p); }
    n = located(&gDevPath, &h);
    for (UN i = 0; i < n && i < 2048; i++) { const u8 *d = proto(h[i], &gDevPath);
        for (int k = 0; d && k < 32; k++) { u32 l = L16(d + 2); if (d[0] == 0x7F || l < 4) break;
            if (d[0] == 3 && d[1] == 0x0B && l >= 10) privmac(d + 4);
            if (d[0] == 3 && d[1] == 0x17 && l >= 16) { char t[17]; for (int q = 0; q < 8; q++) hxto(t + 2 * q, d[8 + q], 2); t[16] = 0; privadd(t, 16); }
            d += l; } }
    freepool(h);
}
static void privacpi(void) {                        /* the address a Dell passes on to its docks */
    for (int i = 0; i < gNTab; i++) { const u8 *t = gTab[i]; u32 l = tlen(t); u8 m[6];
        if (l < 60 || l > 0x200000) continue;
        for (u32 p = 36; p + 21 <= l; p++) if (t[p] == '_' && eq(t + p, "_AUXMAC_#", 9)) { int ok = 1;
            for (int k = 0; k < 6; k++) { int a = hexval(t[p + 9 + 2 * k]), b = hexval(t[p + 10 + 2 * k]); if (a < 0 || b < 0) ok = 0; m[k] = (u8)(a << 4 | b); }
            if (ok) privmac(m); } }
}
/* an ACPI table as it is written: the Windows product key and private strings blanked in a copy, the checksum made right again */
static const u8 *aclean(const u8 *t, u32 l) {
    u32 c = 0; if (l > sizeof(big)) return t;
    memcpy(big, t, l); if (l < 36 || eq(t, "FACS", 4)) return big;
    if (eq(t, "MSDM", 4)) { memset(big + 36, 0, l - 36); c = 1; }
    c += privblank(big + 36, l - 36);
    if (c) { u8 s = 0; big[9] = 0; for (u32 i = 0; i < l; i++) s = (u8)(s + big[i]); big[9] = (u8)-s; }
    return big;
}

/* ---- (4) Dell and Intel OEM structures of the firmware's own table: dell-smbios.txt ---- */
static const struct { u16 id; const char *n; } gTok[] = {
    {0x0346, "battery charge: Standard"}, {0x0347, "battery charge: ExpressCharge"}, {0x0341, "battery charge: Primarily AC"},
    {0x0342, "battery charge: Adaptive"}, {0x0343, "battery charge: Custom"}, {0x0349, "custom charge start %"}, {0x034A, "custom charge stop %"},
    {0x0451, "keyboard light timeout on AC"}, {0x007D, "panel brightness"}, {0x01E1, "keyboard light off"}, {0x01E2, "keyboard light on"},
    {0x01E3, "keyboard light auto"}, {0x02EA, "keyboard light 25%"}, {0x02EB, "keyboard light 50%"}, {0x02EC, "keyboard light 75%"}, {0x02F6, "keyboard light 100%"},
    {0x03A2, "Thunderbolt on"}, {0x03A3, "Thunderbolt off"}, {0x03C5, "Thunderbolt security level, first of four"}, {0x03C1, "Thunderbolt security level, second"},
    {0x03C2, "Thunderbolt security level, third"}, {0x03C3, "Thunderbolt security level, fourth"}, {0x0440, "Thunderbolt boot support on"},
    {0x0441, "Thunderbolt boot support off"}, {0x0442, "Thunderbolt pre-boot modules on"}, {0x0443, "Thunderbolt pre-boot modules off"},
    {0x02E5, "block sleep on"}, {0x02E4, "block sleep off"}, {0x0453, "lid switch on"}, {0x0454, "lid switch off"},
    {0x0147, "wake on USB on"}, {0x0146, "wake on USB off"}, {0x03BF, "USB wake from hibernate on"}, {0x03C0, "USB wake from hibernate off"},
    {0x0180, "wireless LAN on"}, {0x017F, "wireless LAN off"}, {0x01EB, "Turbo on"}, {0x01EA, "Turbo off"}, {0x024B, "C-states on"}, {0x024C, "C-states off"},
    {0x04EC, "WSMT on"}, {0x04ED, "WSMT off"}};
static void dell_smbios(const u8 *t, u32 tl) {
    const u8 *end = t + tl; u32 ntok = 0, nda = 0;
    ps("Dell / Intel OEM structures of the firmware's own SMBIOS. A token here means: this BIOS has the setting. Its value is the number that stands for\r\n"
       "this choice, NOT the present state (that takes an SMI; the BIOS setup storage in uefi-vars.txt / vars\\ has the state).\r\n\r\n");
    for (const u8 *s = t; s + 4 <= end && s[1] >= 4 && s + s[1] <= end && s[0] != 127; s = smnext((u8 *)(UN)s, end)) {
        u32 hl = s[1];
        if (s[0] == 0xDA && hl >= 17) {
            if (!nda++) { ps("Calling interface (type DA):"); kv("port", L16(s + 4), 4); kv("code", s[6], 2); kv("classes", L32(s + 7), 8); nl(); }      /* never called */
            for (u32 i = 0, n = (hl - 11) / 6; i < n; i++) {
                const u8 *q = s + 11 + 6 * i; u16 id = L16(q); if (!id || id == 0xFFFF) continue;
                ps("token "); hx(id, 4); kv("location", L16(q + 2), 4); kv("value", L16(q + 4), 4); ntok++;
                for (u32 k = 0; k < sizeof(gTok) / sizeof(gTok[0]); k++) if (gTok[k].id == id) { ps("  "); ps(gTok[k].n); }
                nl();
            }
        }
        if (s[0] == 0xDD && hl >= 12) for (u32 i = 0; i < s[4] && 5 + 7 * i + 7 <= hl; i++) {      /* Intel firmware version info */
            const u8 *q = s + 5 + 7 * i; if (!smstr(s, end, q[0])[0]) continue;
            ps("version: "); ps(smstr(s, end, q[0])); ps(" = ");
            if (q[2] == 0xFF && q[3] == 0xFF) ps("not given"); else { dec(q[2]); pc('.'); dec(q[3]); pc('.'); dec(q[4]); pc('.'); dec(L16(q + 5)); }
            if (q[1]) { ps(" ("); ps(smstr(s, end, q[1])); ps(")"); } nl();
        }
        if (s[0] == 22 && hl >= 16) {                   /* portable battery, without its serial number */
            static const char *const ch[] = {"?", "other", "unknown", "lead acid", "NiCd", "NiMH", "Li-ion", "zinc air", "Li-polymer"};
            ps("battery: "); ps(smstr(s, end, s[5])); pc(' '); ps(smstr(s, end, s[8])); ps(", "); ps(s[9] == 2 && hl >= 0x1A ? smstr(s, end, s[0x14]) : ch[s[9] < 9 ? s[9] : 0]);
            ps(", design "); dec((u32)L16(s + 10) * (hl >= 0x16 && s[0x15] ? s[0x15] : 1)); ps(" mWh, "); dec(L16(s + 12)); ps(" mV\r\n");
        }
        if (s[0] == 27 && hl >= 14) { ps("fan: "); ps(hl > 14 ? smstr(s, end, s[14]) : ""); ps(", nominal "); dec(L16(s + 12)); ps(" rpm"); nl(); }
        if (s[0] == 0xB2) {                             /* the BIOS's hotkey table: WMI event code -> key (Linux dell-wmi-base.c) */
            static const char *const kn[] = {"media", "next track", "play / pause", "previous track", "stop", 0, 0, 0, "web browser", 0, "volume down", "mute", "volume up", 0, "battery",
                "eject", 0, "sleep", "program 1", "brightness down", "brightness up", "automatic brightness", "keyboard light", 0, "switch display", 0, 0, "switch display", 0, 0, "program 2",
                0, 0, 0, 0, 0, 0, 0, "microphone mute"};
            for (u32 o = 4; o + 4 <= hl; o += 4) { u16 e = L16(s + o), k = L16(s + o + 2); const char *n = k < sizeof(kn) / sizeof(kn[0]) ? kn[k] : k == 255 ? "program 3" : 0;
                ps("hotkey: WMI event "); hx(e, 4); kv("key", k, 4); ps("  "); ps(n ? n : "no public name"); nl(); }
        }
        if (s[0] == 0xB1 && hl >= 12) { ps("BIOS flags (type B1): "); hx(L32(s + 4), 8); pc(' '); hx(L32(s + 8), 8); ps(L16(s + 2) != 0xB100 ? "\r\n" : L32(s + 4) & 2 ? "  settings can be reached through ACPI WMI\r\n" : "  no ACPI WMI for the settings\r\n"); }
        if (s[0] == 0xD0 || s[0] == 0xD8 || s[0] == 0xD9 || s[0] == 0xDC || s[0] == 0xDE) {
            ps("type "); hx(s[0], 2); pd(": ", hl, " bytes, no public description (in smbios-*.bin)\r\n"); }
    }
    ps("tokens: "); dec(ntok); ps(" in "); dec(nda); ps(" structures"); nl(); flush("dell-smbios.txt");
    if (nda) { sum("Dell calling interface: "); sumhx(ntok, 3); sum(" tokens (hex) in dell-smbios.txt\r\n"); }
}
/* the SMBIOS tables are written from a blanked copy. own = the firmware's own copy */
static void smbios_raw(const u8 *ta, u32 tl, const char *f2, int own) {
    if (tl > sizeof(big)) return;
    memcpy(big, ta, tl);
    if (own && gDell) dell_smbios(big, tl);
    smpriv(big, tl, 1); privblank(big, tl); fwrite_all(f2, big, tl);
}

/* ---- (1) BIOS setup forms ---- */
static const EFI_GUID gHiiDb = {0xEF9FC172, 0xA1B2, 0x4693, {0xB3, 0x27, 0x6D, 0x32, 0xFC, 0x41, 0x60, 0x42}};
typedef struct { void *New, *Remove, *Update, *List; EFI_STATUS (EFIAPI *Export)(void *, void *, UN *, void *); } HIIDB;
typedef EFI_STATUS (EFIAPI *LOCPROT)(const EFI_GUID *, void *, void **);
typedef EFI_STATUS (EFIAPI *ALLOCPOOL)(u32, UN, void **);
static void hiiforms(void) {
    HIIDB *db = 0; u8 *b = 0; UN n = 0, cap = 0; EFI_STATUS s = 1;
    if (!gPrivOk) { sum("Setup forms: not written, no SMBIOS to know the private strings from\r\n"); return; }
    if (((LOCPROT)gST->BS->f[37])(&gHiiDb, 0, (void **)&db) || !db) { sum("Setup forms: no HII database\r\n"); return; }
    for (int t = 0; t < 4; t++) {
        n = cap; s = db->Export(db, 0, &n, b);
        if (!s || !(s >> (sizeof(UN) * 8 - 1)) || (s & 0xFF) != 5 || n > 0x1000000) break;      /* 5 = buffer too small: n is the size wanted */
        freepool(b); b = 0; cap = n + 0x10000;
        if (((ALLOCPOOL)gST->BS->f[5])(2, cap, (void **)&b)) { b = 0; break; }
    }
    if (s || !b || n < 20 || n > cap) { freepool(b); sum("Setup forms: export refused, status "); sumhx((u32)s, 8); sum("\r\n"); return; }
    u32 np = 0, nf = 0, ns = 0, bl = privblank(b, n);
    for (UN o = 0; o + 24 <= n;) {                  /* list: GUID, u32 length; packages: 24-bit length, 8-bit type */
        u32 l = L32(b + o + 16); if (l < 24 || l > n - o) break;
        np++;
        for (u32 q = 20; q + 4 <= l;) { u32 h = L32(b + o + q), pl = h & 0xFFFFFF; if (pl < 4 || pl > l - q) break;
            if (h >> 24 == 2) nf++; if (h >> 24 == 4) ns++; if (h >> 24 == 0xDF) break; q += pl; }
        o += l;
    }
    fwrite_all("hii.bin", b, n); freepool(b);
    sum("Setup forms: hii.bin, "); sumhx((u32)n, 8); sum(" bytes, "); sumhx(np, 3); sum(" package lists, "); sumhx(nf, 3); sum(" form and ");
    sumhx(ns, 3); sum(" string packages, "); sumhx(bl, 2); sum(" private strings blanked\r\n");
}

/* ---- (2) configuration tables ---- */
static const struct { EFI_GUID g; const char *n; } gCT[] = {
    {{0x8868E871, 0xE4F1, 0x11D3, {0xBC, 0x22, 0x00, 0x80, 0xC7, 0x3C, 0x88, 0x81}}, "ACPI 2.0 RSDP"},
    {{0xEB9D2D30, 0x2D88, 0x11D3, {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}}, "ACPI 1.0 RSDP"},
    {{0xEB9D2D31, 0x2D88, 0x11D3, {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}}, "SMBIOS"},
    {{0xF2FD1544, 0x9794, 0x4A2C, {0x99, 0x2E, 0xE5, 0xBB, 0xCF, 0x20, 0xE3, 0x94}}, "SMBIOS 3"},
    {{0xEB9D2D35, 0x2D88, 0x11D3, {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}}, "SMBIOS for macOS (OpenCore, Custom mode)"},
    {{0xF2FD1545, 0x9794, 0x4A2C, {0x99, 0x2E, 0xE5, 0xBB, 0xCF, 0x20, 0xE3, 0x94}}, "SMBIOS 3 for macOS (OpenCore, Custom mode)"},
    {{0xEB9D2D2F, 0x2D88, 0x11D3, {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}}, "MP table"},
    {{0x7739F24C, 0x93D7, 0x11D4, {0x9A, 0x3A, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}}, "HOB list"},                                    /* 7 */
    {{0x05AD34BA, 0x6F02, 0x4214, {0x95, 0x2E, 0x4D, 0xA0, 0x39, 0x8E, 0x2B, 0xB9}}, "DXE services"},                                /* 8 */
    {{0x49152E77, 0x1ADA, 0x4764, {0xB7, 0xA2, 0x7A, 0xFE, 0xFE, 0xD9, 0x5E, 0x8B}}, "debug image info"},
    {{0xDCFA911D, 0x26EB, 0x469F, {0xA2, 0x20, 0x38, 0xB7, 0xDC, 0x46, 0x12, 0x20}}, "memory attributes"},                           /* 10 */
    {{0xEB66918A, 0x7EEF, 0x402A, {0x84, 0x2E, 0x93, 0x1D, 0x21, 0xC3, 0x8A, 0xE9}}, "runtime properties"},                          /* 11 */
    {{0xB122A263, 0x3661, 0x4F68, {0x99, 0x29, 0x78, 0xF8, 0xB0, 0xD6, 0x21, 0x80}}, "firmware update resources (ESRT)"},            /* 12 */
    {{0x4C19049F, 0x4137, 0x4DD3, {0x9C, 0x10, 0x8B, 0x97, 0xA8, 0x3F, 0xFD, 0xFA}}, "memory type information"},
    {{0xEE4E5898, 0x3914, 0x4259, {0x9D, 0x6E, 0xDC, 0x7B, 0xD7, 0x94, 0x03, 0xCF}}, "LZMA decoder (a function)"},
    {{0xD42AE6BD, 0x1352, 0x4BFB, {0x90, 0x9A, 0xCA, 0x72, 0xA6, 0xEA, 0xE8, 0x89}}, "LZMA x86 decoder (a function)"},
    {{0xD719B2CB, 0x3D3A, 0x4596, {0xA3, 0xBC, 0xDA, 0xD0, 0x0E, 0x67, 0x65, 0x6F}}, "image execution information (Secure Boot)"},
    {{0x1E2ED096, 0x30E2, 0x4254, {0xBD, 0x89, 0x86, 0x3B, 0xBE, 0xF8, 0x23, 0x25}}, "TPM 2 final events"},
    {{0x4E28CA50, 0xD582, 0x44AC, {0xA1, 0x1F, 0xE3, 0xD5, 0x65, 0x26, 0xDB, 0x34}}, "SMM communication region"}};
static void hoblist(const u8 *p) {
    static const char *const rt[] = {"RAM", "MMIO", "I/O", "firmware device", "MMIO port", "reserved memory", "reserved I/O"};
    if (!inram((u64)(UN)p, 56) || L16(p) != 1 || L16(p + 2) != 56) { ps("  no hand-off block at the start, not walked"); nl(); return; }
    u32 bm = L32(p + 12), tot = 0;
    ps("  boot mode "); hx(bm, 2); ps(bm == 0x05 ? " (wake from S4 / hibernation)" : bm == 0x11 ? " (S3 resume)" : bm == 0x12 ? " (flash update)" : bm == 0x20 ? " (recovery)" : bm == 4 ? " (default settings)" : "");
    ps(", memory top "); hx64(L64(p + 16)); nl();
    for (u32 n = 0; n < 4096 && tot < 0x100000; n++) {
        if (!inram((u64)(UN)p, 8)) break;
        u32 t = L16(p), l = L16(p + 2); if (t == 0xFFFF) { ps("  end after "); dec(n); ps(" blocks"); nl(); return; }
        if (l < 8 || (l & 7) || !inram((u64)(UN)p, l)) { ps("  bad block, stopped"); nl(); return; }
        if (t == 3 && l >= 48) { ps("  resource "); u32 r = L32(p + 24); ps(r < 7 ? rt[r] : "?"); pc(' '); hx64(L64(p + 32)); kv("length", (u32)(L64(p + 40) >> 32), 8); hx((u32)L64(p + 40), 8); kv("attributes", L32(p + 28), 8); nl(); }
        if (t == 2 && l >= 48) { ps("  allocation "); gd(p + 8); pc(' '); hx64(L64(p + 24)); kv("length", (u32)L64(p + 32), 8); kv("type", L32(p + 40), 2); nl(); }
        if ((t == 5 || t == 9 || t == 12) && l >= 24) { ps("  firmware volume "); hx64(L64(p + 8)); kv("length", (u32)L64(p + 16), 8); nl(); }
        if (t == 4 && l >= 24) { ps("  data "); gd(p + 8); kv("size", l - 24, 4); nl(); }                   /* size only: the content is not described anywhere */
        tot += l; p += l;
    }
    ps("  too long, stopped"); nl();
}
typedef struct { u64 Base, Len, Cap, Attr; u32 Type; void *Image, *Dev; } GCDM; typedef struct { u64 Base, Len; u32 Type; void *Image, *Dev; } GCDI;
static const EFI_GUID *fvguid(EFI_HANDLE h);
static void owner(EFI_HANDLE h) { const EFI_GUID *g = h ? fvguid(h) : 0; if (g) { ps(" by "); gd(g); } }
static void cfgtabs(void) {
    maps(); ps("UEFI configuration tables"); nl();
    for (UN i = 0; i < gST->NTab && i < 64; i++) {
        const u8 *p = gST->Tab[i].Table; int w = -1;
        for (u32 k = 0; k < sizeof(gCT) / sizeof(gCT[0]); k++) if (eq(&gCT[k].g, &gST->Tab[i].Guid, 16)) w = (int)k;
        gd(&gST->Tab[i].Guid); ps(" at "); hx64((u64)(UN)p); pc(' '); ps(w < 0 ? "(no known name)" : gCT[w].n); nl();
        if (w == 7) hoblist(p);
        if (w == 8 && inram((u64)(UN)p, 24 + 20 * sizeof(void *)) && eq(p, "DXE_SERV", 8)) {
            void *const *f = (void *const *)(p + 24); UN n = 0; GCDM *m = 0; GCDI *q = 0;
            if (!((EFI_STATUS (EFIAPI *)(UN *, GCDM **))f[6])(&n, &m)) { for (UN k = 0; k < n && k < 1024; k++) if (m[k].Type) {
                static const char *const ty[] = {"", "reserved", "RAM", "MMIO", "persistent", "more reliable", "unaccepted"};
                ps("  memory space "); hx64(m[k].Base); pc(' '); hx64(m[k].Len); pc(' '); ps(m[k].Type < 7 ? ty[m[k].Type] : "?"); kv("attributes", (u32)m[k].Attr, 8); owner(m[k].Image); nl(); }
                freepool(m); }
            if (!((EFI_STATUS (EFIAPI *)(UN *, GCDI **))f[12])(&n, &q)) { for (UN k = 0; k < n && k < 512; k++) if (q[k].Type) {
                ps("  I/O space "); hx((u32)q[k].Base, 4); pc('-'); hx((u32)(q[k].Base + q[k].Len - 1), 4); ps(q[k].Type == 1 ? " reserved" : " I/O"); owner(q[k].Image); nl(); }
                freepool(q); }
        }
        if (w == 10 && inram((u64)(UN)p, 16)) { u32 n = L32(p + 4), d = L32(p + 8); kv("  version", L32(p), 1); kv("entries", n, 4); nl();
            if (d >= 40 && n <= 1024 && inram((u64)(UN)p, 16 + (u64)n * d)) for (u32 k = 0; k < n; k++) { const u8 *e = p + 16 + k * d;
                ps("  runtime type "); hx(L32(e), 2); pc(' '); hx64(L64(e + 8)); kv("pages", L32(e + 24), 5); ps(L64(e + 32) >> 14 & 1 ? " no-execute" : ""); ps(L64(e + 32) >> 17 & 1 ? " read-only" : ""); nl(); } }
        if (w == 11 && inram((u64)(UN)p, 8)) { ps("  "); kv("version", L16(p), 1); kv("services", L32(p + 4), 4); nl(); }
        if (w == 12 && inram((u64)(UN)p, 16)) { u32 n = L32(p);
            if (L64(p + 8) == 1 && n <= 64 && inram((u64)(UN)p, 16 + 40ull * n)) for (u32 k = 0; k < n; k++) { const u8 *e = p + 16 + 40 * k;
                ps("  "); gd(e); ps(L32(e + 16) == 1 ? " system firmware" : L32(e + 16) == 2 ? " device firmware" : " other"); kv("version", L32(e + 20), 8); kv("lowest", L32(e + 24), 8);
                kv("last-attempt", L32(e + 32), 8); kv("status", L32(e + 36), 8); nl(); } }
        if (len > BUFSZ - 65536) { ps("(stopped: too long)"); nl(); break; }
    }
    flush("uefi-tables.txt"); sum("UEFI configuration tables: "); sumhx((u32)gST->NTab, 2); sum(" in uefi-tables.txt\r\n");
}

/* ---- (2) loaded images, driver bindings and what they hold, protocol census ---- */
static const EFI_GUID gDrvBind = {0x18A031AB, 0xB443, 0x4D1A, {0xA5, 0xC0, 0x0C, 0x09, 0x26, 0x1E, 0x9F, 0x71}};
typedef struct { void *Supported, *Start, *Stop; u32 Version; EFI_HANDLE Image, Handle; } DRVBIND;
typedef struct { EFI_HANDLE Agent, Controller; u32 Attr, Count; } OPENINFO;
static void dpt(const u8 *d, UN max) {              /* device path as text; unique ids (MAC, NVMe EUI, partition GUID, SSID) are left out */
    for (UN o = 0; o + 4 <= max;) {
        const u8 *n = d + o; u32 l = L16(n + 2), t = n[0] << 8 | n[1];
        if (n[0] == 0x7F || l < 4 || l > max - o) break;
        if (o) pc('/');
        if (t == 0x0101 && l >= 6) { ps("Pci("); hx(n[5], 1); pc(','); hx(n[4], 1); pc(')'); }
        else if (t == 0x0201 && l >= 12) { ps(L32(n + 4) == 0x0A0341D0 ? "PciRoot(" : "Acpi("); hx(L32(n + 8), 1); pc(')'); }
        else if (t == 0x0317) { ps("NVMe(ns "); dec(L32(n + 4)); pc(')'); }
        else if (t == 0x0401 && l >= 42) { ps("HD("); dec(L32(n + 4)); pc(')'); }
        else if (t == 0x0305 && l >= 6) { ps("USB("); hx(n[4], 1); pc(','); hx(n[5], 1); pc(')'); }
        else if (t == 0x0406 && l >= 20) { ps("FvFile("); gd(n + 4); pc(')'); }
        else if (t == 0x0407 && l >= 20) { ps("Fv("); gd(n + 4); pc(')'); }
        else if (t == 0x0404) { for (u32 i = 4; i + 1 < l; i += 2) { u16 c = L16(n + i); if (!c) break; pc(c >= 0x20 && c < 0x7F ? (char)c : '?'); } }
        else { ps("node "); hx(t, 4); }
        o += l;
    }
}
static UN dplen(const u8 *d) { UN o = 0; for (int i = 0; i < 32; i++) { u32 l = L16(d + o + 2); if (d[o] == 0x7F || l < 4) return o + 4; o += l; } return o; }
static const EFI_GUID *fvguid(EFI_HANDLE h) {       /* image handle -> the GUID of its file in the firmware volume */
    LOADED_IMAGE *li = proto(h, &gLoadedImage); const u8 *d = li ? li->FilePath : 0;
    return d && d[0] == 4 && d[1] == 6 && L16(d + 2) >= 20 ? (const EFI_GUID *)(d + 4) : 0;
}
static void images(void) {
    EFI_HANDLE *h = 0; UN n = located(&gLoadedImage, &h);
    ps("Loaded images: base, size, file"); nl();
    for (UN i = 0; i < n && i < 1024; i++) { LOADED_IMAGE *li = proto(h[i], &gLoadedImage); if (!li) continue;
        hx64((u64)(UN)li->ImageBase); pc(' '); hx((u32)li->ImageSize, 7); pc(' '); hx((u32)li->CodeType, 1); pc(' ');
        if (li->FilePath) dpt(li->FilePath, dplen(li->FilePath)); else ps("(no path)"); nl(); }
    freepool(h); sum("UEFI images: "); sumhx((u32)n, 3); sum(" loaded, in uefi-images.txt\r\n");
    n = located(&gPciIo, &h); nl(); ps("PCI functions held by a firmware driver (open BY_DRIVER): do not touch their registers without need"); nl();
    for (UN i = 0; i < n && i < 256; i++) {
        PCIIO *p = proto(h[i], &gPciIo); UN sg, b, d, f, m = 0; OPENINFO *oi = 0;
        if (!p || ((PCILOC)p->f[14])(p, &sg, &b, &d, &f)) continue;
        hx((u32)b, 2); pc(':'); hx((u32)d, 2); pc('.'); hx((u32)f, 1);
        if (!((EFI_STATUS (EFIAPI *)(EFI_HANDLE, const EFI_GUID *, OPENINFO **, UN *))gST->BS->f[34])(h[i], &gPciIo, &oi, &m)) {
            for (UN k = 0; k < m && k < 32; k++) if (oi[k].Attr & 0x10) { DRVBIND *v = proto(oi[k].Agent, &gDrvBind); const EFI_GUID *g = v ? fvguid(v->Image) : 0;
                ps(" driver "); if (g) gd(g); else hx64((u64)(UN)oi[k].Agent); if (v) kv("version", v->Version, 1); }
            freepool(oi); }
        nl(); }
    freepool(h); flush("uefi-images.txt");
}
static void census(void) {
    static EFI_GUID u[1024]; static u16 c[1024]; u32 nu = 0; EFI_HANDLE *h = 0; UN n = 0;
    if (((LOCATEBUF)gST->BS->f[36])(0, 0, 0, &n, &h)) return;                       /* 0 = AllHandles */
    for (UN i = 0; i < n && i < 8192; i++) { const EFI_GUID **g = 0; UN m = 0;
        if (((EFI_STATUS (EFIAPI *)(EFI_HANDLE, const EFI_GUID ***, UN *))gST->BS->f[35])(h[i], &g, &m)) continue;
        for (UN k = 0; k < m; k++) { u32 j = 0; while (j < nu && !eq(&u[j], g[k], 16)) j++; if (j == nu && nu < 1024) { memcpy(&u[nu], g[k], 16); c[nu++] = 0; } if (j < nu) c[j]++; }
        freepool((void *)g); }
    freepool(h); ps("Protocols: handles, GUID"); nl();
    for (u32 j = 0; j < nu; j++) { dec(c[j]); pc(' '); gd(&u[j]); nl(); }
    flush("uefi-protocols.txt"); sum("UEFI protocols: "); sumhx(nu, 3); sum(" kinds on "); sumhx((u32)n, 4); sum(" handles, in uefi-protocols.txt\r\n");
}

/* ---- (2) start entries and Secure Boot ---- */
static EFI_GUID gGlob = {0x8BE4DF61, 0x93CA, 0x11D2, {0xAA, 0x0D, 0x00, 0xE0, 0x98, 0x03, 0x2B, 0x8C}};
static EFI_GUID gSecDb = {0xD719B2CB, 0x3D3A, 0x4596, {0xA3, 0xBC, 0xDA, 0xD0, 0x0E, 0x67, 0x65, 0x6F}};
static UN gv(const u16 *n, EFI_GUID *g) { UN s = sizeof(big); u32 a; return ((GETVAR)gST->RT->f[6])((u16 *)(UN)n, g, &a, &s, big) ? 0 : s; }
static void bootopts(void) {
    static const u16 *const ord[] = {L"BootOrder", L"DriverOrder", L"SysPrepOrder"}; static const u16 *const pre[] = {L"Boot", L"Driver", L"SysPrep"};
    ps("Start entries as this program sees them. Started from the OpenCore picker with RequestBootVarRouting on and FullNvramAccess off, Boot* are\r\n"
       "OpenCore's own copies (OCBt*), not the BIOS's list; Driver* and Secure Boot are the BIOS's own."); nl();
    for (int k = 0; k < 3; k++) {
        static u16 o[128]; UN n = gv(ord[k], &gGlob) / 2; if (n > 128) n = 128; memcpy(o, big, n * 2);
        for (UN i = 0; i < n; i++) {
            u16 nm[16]; int q = 0; while (pre[k][q]) { nm[q] = pre[k][q]; q++; }
            for (int z = 3; z >= 0; z--) nm[q++] = (u16)"0123456789ABCDEF"[(o[i] >> (4 * z)) & 15]; nm[q] = 0;
            UN s = gv(nm, &gGlob), e = 6; if (s < 8) continue;
            for (int z = 0; nm[z]; z++) pc((char)nm[z]);
            ps(L32(big) & 1 ? " on  " : " off "); if (L32(big) & 8) ps("hidden ");
            privblank(big, s); UN st = len;
            while (e + 1 < s && L16(big + e)) { u16 c = L16(big + e); pc(c >= 0x20 && c < 0x7F ? (char)c : '?'); e += 2; }
            for (UN z = st, r = 0; z <= len; z++) {  /* a word of 12 and more capitals and digits is a serial number (disk entries) */
                char c = z < len ? buf[z] : ' '; if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) { r++; continue; }
                if (r >= 12) for (UN y = z - r; y < z; y++) buf[y] = 'X'; r = 0; }
            e += 2; u32 fl = L16(big + 4); ps(" = "); if (e + fl <= s) { dpt(big + e, fl); if (s > e + fl) { ps("  +"); dec((u32)(s - e - fl)); ps(" bytes of options"); } } nl();
        }
    }
    static const struct { const u16 *n; const char *t; int db; } sb[] = {{L"SecureBoot", "SecureBoot", 0}, {L"SetupMode", "SetupMode", 0}, {L"PK", "PK", 0}, {L"KEK", "KEK", 0}, {L"db", "db", 1}, {L"dbx", "dbx", 1}, {L"dbt", "dbt", 1}};
    nl();
    for (u32 k = 0; k < sizeof(sb) / sizeof(sb[0]); k++) {
        UN s = gv(sb[k].n, sb[k].db ? &gSecDb : &gGlob); ps(sb[k].t); ps(": "); if (!s) { ps("not set"); nl(); continue; }
        if (s == 1) { dec(big[0]); nl(); continue; }
        u32 cert = 0, hash = 0; for (UN o = 0; o + 28 <= s;) { u32 ls = L32(big + o + 16), hs = L32(big + o + 20), ss = L32(big + o + 24); if (ls < 28 || ls > s - o || !ss || hs > ls - 28) break;
            if (L32(big + o) == 0xA5C059A1) cert += (ls - 28 - hs) / ss; else hash += (ls - 28 - hs) / ss; o += ls; }
        dec((u32)s); ps(" bytes, "); dec(cert); ps(" certificates, "); dec(hash); ps(" other entries"); nl();
    }
    memset(big, 0, 65536); flush("boot-options.txt");
}

/* ---- (3) the ACPI tables before OpenCore ---- */
static int cs0(const u8 *p, u32 n) { u8 c = 0; while (n--) c = (u8)(c + *p++); return !c; }
static void acpi_orig(void) {
    u64 cur = 0, tot = 0; u32 nx = 0, nw = 0, ns = 0;
    if (!maps()) return;
    if (!gPrivOk) { sum("ACPI before OpenCore: not written, no SMBIOS to know the private strings from\r\n"); return; }
    for (int i = 0; i < gNTab; i++) if (eq(gTab[i], "XSDT", 4)) cur = (u64)(UN)gTab[i];
    ps("Older ACPI table lists still in memory (OpenCore builds a new XSDT and leaves the firmware's in place).\r\n"
       "\"same place\" = also in the list used now: OpenCore patches those in place, so the bytes may be changed already.\r\n"
       "The DSDT is in none of these lists (the FACP points to it): if OpenCore ran first, the one in acpi\\ has its patches in it. For the\r\n"
       "BIOS's own, start this program from a USB stick without OpenCore."); nl();
    for (UN o = 0; o + gMapDs <= gMapSz; o += gMapDs) {
        const u8 *d = gMap + o; u32 t = L32(d); u64 a = L64(d + 8), e = a + (L64(d + 24) << 12);
        if ((t != 9 && t != 10) || !mmok(a, e - a)) continue;
        for (; a + 44 <= e && tot < 0x8000000 && nx < 4; a += 8, tot += 8) {
            const u8 *x = (const u8 *)(UN)a; u32 l;
            if (L32(x) != 0x54445358 || a == cur || (l = L32(x + 4)) < 44 || l > 36 + 8 * 96 || ((l - 36) & 7) || a + l > e || !cs0(x, l)) continue;
            nx++; nl(); ps("XSDT at "); hx64(a); ps(", "); dec((l - 36) / 8); ps(" tables"); nl();
            if (nx == 1) { mkdir(L"acpi-orig"); fwrite_all("acpi-orig\\00-XSDT.aml", x, l); }
            for (u32 i = 0; i < (l - 36) / 8; i++) {
                u64 p = L64(x + 36 + 8 * i); if (!inram(p, 36)) { hx64(p); ps(" outside memory"); nl(); continue; }
                const u8 *q = (const u8 *)(UN)p; u32 ql = L32(q + 4); int now = 0;
                for (int k = 0; k < gNTab; k++) if (gTab[k] == q) now = 1;
                ps("  "); strz(q, 4); pc(' '); strz(q + 16, 8); pc(' '); hx64(p); pc(' '); dec(ql); ps(now ? " same place" : " taken out or replaced by OpenCore");
                if (ql < 36 || ql > sizeof(big) || !inram(p, ql)) { ps(", bad length"); nl(); continue; }
                ps(cs0(q, ql) ? "" : ", checksum wrong"); nl(); ns++;
                if (now || nw >= 90) continue;
                nw++;
                char nm[40] = "acpi-orig\\"; int c = 10; nm[c++] = (char)('0' + nw / 10); nm[c++] = (char)('0' + nw % 10); nm[c++] = '-';
                for (int k = 0; k < 4; k++) { char y = (char)q[k]; nm[c++] = (y >= 'A' && y <= 'Z') || (y >= '0' && y <= '9') ? y : '_'; }
                memcpy(nm + c, ".aml", 5); fwrite_all(nm, aclean(q, ql), ql);
            }
        }
    }
    flush("acpi-orig.txt"); sum("ACPI before OpenCore: "); sumhx(nx, 1); sum(" older list(s), "); sumhx(ns, 2); sum(" tables seen, "); sumhx(nw, 2); sum(" not in use now written to acpi-orig\\\r\n");
}

/* ---- (7) CMOS for a chipset with two banks of 128 bytes (100 series). Read through the second pair of ports (74/75, 76/77): port 70
   also holds the switch for non-maskable interrupts and can't be read back, so it is not touched ---- */
static void cmos_pch(void) {
    static u8 t[128], x[128]; int mac = 0; UN tpl = tplup();
    for (u32 i = 0; i < 128; i++) { t[i] = x[i] = 0; if (i == 0x0C) continue; outb(0x74, (u8)i); t[i] = inb(0x75); }      /* 0C is cleared by reading */
    for (u32 i = 0; i < 128; i++) { if (i == 0x0C) continue; outb(0x76, (u8)i); x[i] = inb(0x77); }                     /* the same, if the bank is off and shows the first */
    tpldown(tpl);
    if (eq(x, "AAPL", 4)) { memset(x + 8, 0, 36); mac = 1; }                      /* macOS: boot signature and hibernation key */
    fwrite_all("cmos.bin", t, 128); fwrite_all("cmos-ext.bin", x, 128); memset(x, 0, 128);
    ps("CMOS, two banks of 128 bytes (byte 0C of both not read; 38-3F can be locked by the BIOS and then show anything).\r\n"
       "On a Dell only the clock registers have a public meaning.\r\n");
    ps("clock battery "); ps(t[0x0D] & 0x80 ? "good" : "LOST POWER"); ps(", alarm "); ps(t[0x0B] & 0x20 ? "ON" : "off"); ps(" set to day "); hx(t[0x0D] & 0x3F, 2); pc(' '); hx(t[5], 2); pc(':'); hx(t[3], 2); pc(':'); hx(t[1], 2);
    ps(t[0x0B] & 4 ? " (binary)" : " (BCD)"); nl(); ps("diagnostic byte 0E "); hx(t[0x0E], 2); ps(t[0x0E] & 0x40 ? " (checksum flagged bad)" : ""); nl();
    ps("macOS hibernation record in the second bank: "); ps(mac ? "yes (key blanked)" : "no"); nl(); flush("cmos.txt");
    sum("CMOS: two banks of 128 bytes read, without byte 0C (cmos.txt)\r\n");
}
