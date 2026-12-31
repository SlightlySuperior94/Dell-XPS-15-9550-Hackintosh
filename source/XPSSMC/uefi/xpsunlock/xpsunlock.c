/*
 * XPSUnlock.efi - Dell XPS 15 9550: keep the BIOS "Overclocking lock" off on every start (XPSSMC project, 31 Dec 2026).
 *
 * Why this exists
 *   The undervolt (XPSSMC 1.4.22+) needs the Setup byte "Overclocking lock" (Setup+0x183, GUID
 *   EC87D643-EBA4-4BB5-A1E5-3F3E36B20DA9) to be 0 so macOS may lower the CPU voltage. Dell's firmware DxeCore puts
 *   a 1 back into that byte on EVERY start, as soon as variables can be written and long before OpenCore. So the
 *   XPSBios picker tool only ever opens the lock for the ONE start after it is run; the next start is locked again.
 *   That is why owner kept finding it re-locked after a full power-off (the power-off was not the trigger - the
 *   next start was). the owner chose to keep the lock off (30 Dec 2026); SGX is off on this laptop, so Plundervolt
 *   (DSA-2019-184) does not apply here.
 *
 * What it does
 *   Loaded by OpenCore as a UEFI driver (UEFI > Drivers), it runs after the firmware's own DXE has already set the
 *   byte to 1. It writes 0 back. PEI on the NEXT start then reads 0 and leaves MSR 0x194 bit 20 clear, so the lock
 *   is open that start. Because the driver runs that start too, the state sustains itself: the lock stays open for
 *   good, with no extra restart and no loop. A start that skips OpenCore (or a BIOS reset) is locked for that one
 *   start and open again by itself the next. The by-hand step (Space, XPS BIOS, 2, Y) is no longer needed.
 *
 * Guards (so it can only touch the machine it was written for)
 *   - the Setup variable must exist and be the BIOS 1.14.0 size (0x126E)
 *   - SMBIOS must say Dell, XPS 15 9550, BIOS 1.14.0. OpenCore loads its drivers before it touches SMBIOS (seen in its own
 *     log), so these are the firmware's values (uv2: anything else is refused)
 *   - boot-arg -xpssmc-nouv (the undervolt's own off switch): the lock is left to the firmware
 *   - it changes that one byte only, after saving the whole variable once to EFI\OC\dumps\Setup-prelock-orig.bin,
 *     and reads the write back
 *   - EFI\OC\dumps\xpsunlock.txt holds the last result, one line. It is written only when the result differs from the one
 *     in it, so a normal start writes nothing to the EFI partition (uv2, 31 Dec 2026)
 *   It is never placed on a rescue USB (that config does not load it).
 *
 * Build:  build.sh  (clang -target x86_64-unknown-windows, lld-link /subsystem:efi_boot_service_driver)
 */
#include "efi.h"

#define SETUP_OFF_OCLOCK 0x183
#define SETUP_SIZE_1140  0x126E

static EFI_SYSTEM_TABLE  *ST;
static EFI_BOOT_SERVICES *BS;
static EFI_RUNTIME_SERVICES *RT;
static EFI_HANDLE Img;
static EFI_FILE_PROTOCOL *Root;   /* the driver's own volume, or 0 if it could not be opened */

static EFI_GUID gLoadedImage = {0x5B1B31A1, 0x9562, 0x11D2, {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
static EFI_GUID gSfs         = {0x964E5B22, 0x6459, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
static EFI_GUID gSmbios      = {0xEB9D2D31, 0x2D88, 0x11D3, {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}};
static EFI_GUID gSmbios3     = {0xF2FD1544, 0x9794, 0x4A2C, {0x99, 0x2E, 0xE5, 0xBB, 0xCF, 0x20, 0xE3, 0x94}};
static EFI_GUID gAmiSetup    = {0xEC87D643, 0xEBA4, 0x4BB5, {0xA1, 0xE5, 0x3F, 0x3E, 0x36, 0xB2, 0x0D, 0xA9}};
static EFI_GUID gBootArgs    = {0x7C436110, 0xAB2A, 0x4BBB, {0xA8, 0x80, 0xFE, 0x41, 0x99, 0x5C, 0x9F, 0x82}};

/* ---- memory (the compiler may emit calls to these itself) ------------------------------------------------------- */
void *memcpy(void *d, const void *s, UINTN n) { UINT8 *a = d; const UINT8 *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, UINTN n) { UINT8 *a = d; while (n--) *a++ = (UINT8)c; return d; }

static int guideq(const EFI_GUID *a, const EFI_GUID *b) {
	const UINT8 *p = (const UINT8 *)a, *q = (const UINT8 *)b;
	for (UINTN i = 0; i < sizeof(EFI_GUID); i++) if (p[i] != q[i]) return 0;
	return 1;
}
/* is w one of the space-separated words in the n bytes at b? NVRAM strings may or may not end in a 0 (uv2) */
static int hasword(const UINT8 *b, UINTN n, const char *w) {
	UINTN l = 0;
	while (w[l]) l++;
	for (UINTN i = 0; i + l <= n; i++) {
		if (i && b[i - 1] != ' ') continue;
		UINTN k = 0;
		while (k < l && b[i + k] == (UINT8)w[k]) k++;
		if (k == l && (i + l == n || b[i + l] == ' ' || b[i + l] == 0)) return 1;
	}
	return 0;
}
static int cstr_has(const char *h, const char *n) {      /* n is a substring of h? */
	for (; *h; h++) { const char *a = h, *b = n; while (*b && *a == *b) { a++; b++; } if (!*b) return 1; }
	return 0;
}

/* ---- variables -------------------------------------------------------------------------------------------------- */
/* read a whole variable into a fresh buffer; caller FreePool()s it. 0 on failure. */
static UINT8 *getvar(CHAR16 *name, EFI_GUID *g, UINTN *len, UINT32 *attr) {
	UINTN n = 0;
	EFI_STATUS s = RT->GetVariable(name, g, 0, &n, 0);
	if (s != EFI_BUFFER_TOO_SMALL || !n) return 0;
	UINT8 *d = 0;
	if (BS->AllocatePool(EfiLoaderData, n, (VOID **)&d) || !d) return 0;
	if (RT->GetVariable(name, g, attr, &n, d)) { BS->FreePool(d); return 0; }
	*len = n;
	return d;
}

/* ---- SMBIOS identity (same values the XPSBios tool reads) ------------------------------------------------------- */
static char gVendor[64], gProduct[64], gBiosVer[32];
static int  gSmbiosDell;   /* 1 Dell/9550/1.14.0, 0 Dell but not that, 2 another vendor (OC SMBIOS), -1 not readable */

static void smstr(const UINT8 *s, const UINT8 *end, UINT8 idx, char *out, UINTN cap) {
	const UINT8 *p = s;
	out[0] = 0;
	if (!idx) return;
	for (UINT8 i = 1; p < end && *p; i++) {
		if (i == idx) { UINTN n = 0; while (p < end && *p && n + 1 < cap) out[n++] = (char)*p++;
			while (n && out[n - 1] == ' ') n--; out[n] = 0; return; }
		while (p < end && *p) p++;
		p++;
	}
}
static void smbios(void) {
	const UINT8 *t = 0; UINTN len = 0;
	for (UINTN i = 0; i < ST->NumberOfTableEntries; i++) {
		EFI_CONFIGURATION_TABLE *c = &ST->ConfigurationTable[i];
		const UINT8 *e = c->VendorTable;
		if (guideq(&c->VendorGuid, &gSmbios3) && e && e[0] == '_' && e[1] == 'S' && e[2] == 'M' && e[3] == '3') {
			t = (const UINT8 *)(UINTN)*(const UINT64 *)(e + 0x10); len = *(const UINT32 *)(e + 0x0C); break; }
		if (guideq(&c->VendorGuid, &gSmbios) && e && e[0] == '_' && e[1] == 'S' && e[2] == 'M' && e[3] == '_' && !t) {
			t = (const UINT8 *)(UINTN)*(const UINT32 *)(e + 0x18); len = *(const UINT16 *)(e + 0x16); }
	}
	gSmbiosDell = -1;
	if (!t || !len) return;
	const UINT8 *p = t, *end = t + len;
	while (p + 4 <= end) {
		UINT8 ty = p[0], l = p[1];
		if (l < 4 || p + l > end) break;
		const UINT8 *s = p + l, *q = s;
		while (q + 1 < end && (q[0] || q[1])) q++;
		if (ty == 0 && l >= 9) smstr(s, q + 1, p[5], gBiosVer, sizeof(gBiosVer)), smstr(s, q + 1, p[4], gVendor, sizeof(gVendor));
		else if (ty == 1 && l >= 6) smstr(s, q + 1, p[5], gProduct, sizeof(gProduct));
		if (ty == 127) break;
		p = q + 2;
	}
	if (!gVendor[0]) { gSmbiosDell = -1; return; }
	if (cstr_has(gVendor, "Dell"))
		gSmbiosDell = (cstr_has(gProduct, "9550") && gBiosVer[0] == '1' && gBiosVer[1] == '.' && gBiosVer[2] == '1' &&
		               gBiosVer[3] == '4' && gBiosVer[4] == '.' && gBiosVer[5] == '0' && !gBiosVer[6]) ? 1 : 0;
	else gSmbiosDell = 2;
}

/* ---- files on the driver's own volume: EFI\OC\dumps ------------------------------------------------------------- */
static void openRoot(void) {
	EFI_LOADED_IMAGE_PROTOCOL *li = 0;
	if (BS->HandleProtocol(Img, &gLoadedImage, (VOID **)&li) || !li) return;
	EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = 0;
	if (!li->DeviceHandle || BS->HandleProtocol(li->DeviceHandle, &gSfs, (VOID **)&sfs) || !sfs) {
		/* OpenCore starts its drivers from memory, so the volume is the one OpenCore itself (the parent) came from (uv2) */
		EFI_LOADED_IMAGE_PROTOCOL *pl = 0;
		if (!li->ParentHandle || BS->HandleProtocol(li->ParentHandle, &gLoadedImage, (VOID **)&pl) || !pl || !pl->DeviceHandle) return;
		if (BS->HandleProtocol(pl->DeviceHandle, &gSfs, (VOID **)&sfs) || !sfs) return;
	}
	EFI_FILE_PROTOCOL *vol = 0;
	if (sfs->OpenVolume(sfs, &vol) || !vol) return;
	/* walk into EFI\OC\dumps, making each level if needed */
	CHAR16 *parts[] = {L"EFI", L"OC", L"dumps"};
	EFI_FILE_PROTOCOL *cur = vol;
	for (int i = 0; i < 3; i++) {
		EFI_FILE_PROTOCOL *nx = 0;
		if (cur->Open(cur, &nx, parts[i], EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, EFI_FILE_DIRECTORY) || !nx) {
			if (cur != vol) cur->Close(cur); return; }
		if (cur != vol) cur->Close(cur);
		cur = nx;
	}
	Root = cur;
}
static int fexists(CHAR16 *name) {
	EFI_FILE_PROTOCOL *f = 0;
	if (!Root || Root->Open(Root, &f, name, EFI_FILE_MODE_READ, 0) || !f) return 0;
	f->Close(f); return 1;
}
static int fwrite_new(CHAR16 *name, const void *buf, UINTN n) {   /* create+write; fails if it already exists is fine */
	if (!Root) return -1;
	EFI_FILE_PROTOCOL *f = 0;
	if (Root->Open(Root, &f, name, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0) || !f) return -1;
	UINTN w = n; int e = f->Write(f, &w, (VOID *)buf) || w != n;
	f->Flush(f); f->Close(f);
	return e ? -1 : 0;
}

/* the last result in EFI\OC\dumps\xpsunlock.txt, rewritten only when it changed (uv2: was a line at every start) */
static void logline(const char *msg) {
	char now[160], was[160];
	UINTN n = 0, w = sizeof(was);
	EFI_FILE_PROTOCOL *f = 0;
	for (; msg[n] && n < sizeof(now) - 1; n++) now[n] = msg[n];
	now[n++] = '\n';
	if (!Root) return;
	if (!Root->Open(Root, &f, L"xpsunlock.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0) && f) {
		UINTN i = 0;
		if (!f->Read(f, &w, was) && w == n) while (i < n && was[i] == now[i]) i++;
		if (i == n) { f->Close(f); return; }
		f->Delete(f);                          /* closes it too; a shorter line must not keep the old one's end */
	}
	fwrite_new(L"xpsunlock.txt", now, n);
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st) {
	ST = st; BS = st->BootServices; RT = st->RuntimeServices; Img = image; Root = 0;
	openRoot();
	smbios();

	/* undervolt switched off at the kernel: leave Dell's lock to the firmware */
	UINTN bl = 0; UINT8 *ba = getvar(L"boot-args", &gBootArgs, &bl, 0);
	if (ba) { int off = hasword(ba, bl, "-xpssmc-nouv"); BS->FreePool(ba);
		if (off) { logline("skip: -xpssmc-nouv set, lock left to firmware"); return EFI_SUCCESS; } }

	UINTN sl = 0; UINT32 sa = 0;
	UINT8 *setup = getvar(L"Setup", &gAmiSetup, &sl, &sa);
	if (!setup) { logline("skip: Setup variable not readable"); return EFI_SUCCESS; }
	if (sl != SETUP_SIZE_1140) { logline("skip: Setup size is not 0x126E (not BIOS 1.14.0)"); BS->FreePool(setup); return EFI_SUCCESS; }
	if (gSmbiosDell != 1) { logline("skip: this is not a Dell XPS 15 9550 with BIOS 1.14.0"); BS->FreePool(setup); return EFI_SUCCESS; }

	if (setup[SETUP_OFF_OCLOCK] == 0) { logline("already open (0x183=0), nothing written"); BS->FreePool(setup); return EFI_SUCCESS; }

	/* keep the pristine variable once, before the first ever change */
	if (!fexists(L"Setup-prelock-orig.bin")) fwrite_new(L"Setup-prelock-orig.bin", setup, sl);

	setup[SETUP_OFF_OCLOCK] = 0;
	EFI_STATUS s = RT->SetVariable(L"Setup", &gAmiSetup, sa, sl, setup);
	BS->FreePool(setup);
	if (EFI_ERROR(s)) { logline("write REFUSED by firmware, lock unchanged"); return EFI_SUCCESS; }

	/* read back the one byte */
	UINTN rl = 0; UINT8 *rb = getvar(L"Setup", &gAmiSetup, &rl, 0);
	int ok = rb && rl == sl && rb[SETUP_OFF_OCLOCK] == 0;
	if (rb) BS->FreePool(rb);
	logline(ok ? "opened: 0x183 set to 0 and read back (next start unlocked)" : "wrote 0x183=0 but READ BACK DIFFERS");
	return EFI_SUCCESS;
}
