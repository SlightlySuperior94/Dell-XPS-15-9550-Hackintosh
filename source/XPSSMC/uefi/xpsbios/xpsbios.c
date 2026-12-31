/*
 * XPSBios.efi - Dell XPS 15 9550 BIOS settings: read, check, change, back up, restore (XPSSMC project, 20 Nov 2026)
 *
 * One OpenCore tool in place of BIOS.efi, FirmwareDump.efi, BIOSRead.efi / BIOSApply.efi (setup_var.efi copies),
 * FullDump (an OpenShell copy) and IfrDump (a modGRUBShell copy whose "setup_var -d" never wrote an IFR dump).
 *
 * What is new: it reads the firmware's own setup forms (the IFR in the HII database, exported at run time), so every
 * offset is shown with the name, help text and allowed values the firmware itself gives it - nothing is taken on
 * trust from a list. The project's list (the offsets the old tools wrote) is checked against those forms:
 *   - a value is only written when the form at that offset has the expected name and allows the value
 *   - "Apply" also needs SMBIOS Dell / XPS 15 9550 / BIOS 1.14.0 (when visible) and the Setup variable at 0x126E bytes
 *   - every write first saves the whole variable to EFI\OC\dumps\<Name>-backup-NNN.bin, writes once, reads back
 *   - Restore puts a backup back
 * Browse lists every setting the forms describe (hidden ones too) and changes one, with the same backup and checks.
 * Export writes everything (ifr.txt, hii.bin, the variables, bios-check.txt) to EFI\OC\dumps.
 *
 * Arguments (OpenCore Misc > Tools > Arguments, or the shell): check | export | apply | (none: menu)
 * Build: build.sh (clang -target x86_64-unknown-windows, lld-link /subsystem:efi_application).
 */
#include "efi.h"
#include "ifr.h"

#define XPSBIOS_VERSION "1.3"
#define SETUP_SIZE_1140 0x126E

static EFI_SYSTEM_TABLE *ST;
static EFI_BOOT_SERVICES *BS;
static EFI_RUNTIME_SERVICES *RT;
static EFI_HANDLE Img;
static EFI_FILE_PROTOCOL *Root;
static UINTN Cols = 80, Rows = 25;

static EFI_GUID gLoadedImage = {0x5B1B31A1, 0x9562, 0x11D2, {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
static EFI_GUID gSfs = {0x964E5B22, 0x6459, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
static EFI_GUID gHiiDb = {0xEF9FC172, 0xA1B2, 0x4693, {0xB3, 0x27, 0x6D, 0x32, 0xFC, 0x41, 0x60, 0x42}};
static EFI_GUID gSmbios = {0xEB9D2D31, 0x2D88, 0x11D3, {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}};
static EFI_GUID gSmbios3 = {0xF2FD1544, 0x9794, 0x4A2C, {0x99, 0x2E, 0xE5, 0xBB, 0xCF, 0x20, 0xE3, 0x94}};
static EFI_GUID gAmiSetup = {0xEC87D643, 0xEBA4, 0x4BB5, {0xA1, 0xE5, 0x3F, 0x3E, 0x36, 0xB2, 0x0D, 0xA9}};

/* ---- memory (the compiler may call memcpy / memset itself) ---------------------------------------------------- */
void *memcpy(void *d, const void *s, UINTN n) {
	UINT8 *a = d;
	const UINT8 *b = s;
	while (n--) *a++ = *b++;
	return d;
}
void *memset(void *d, int c, UINTN n) {
	UINT8 *a = d;
	while (n--) *a++ = (UINT8)c;
	return d;
}
void x_memcpy(void *d, const void *s, UINTN n) { memcpy(d, s, n); }
void x_memset(void *d, int c, UINTN n) { memset(d, c, n); }
int x_memcmp(const void *a, const void *b, UINTN n) {
	const UINT8 *p = a, *q = b;
	for (; n; n--, p++, q++)
		if (*p != *q) return *p < *q ? -1 : 1;
	return 0;
}
void *x_alloc(UINTN n) {
	void *p = 0;
	return BS->AllocatePool(EfiLoaderData, n ? n : 1, &p) ? 0 : p;
}
void x_free(void *p) { if (p) BS->FreePool(p); }

/* ---- strings and formatting --------------------------------------------------------------------------------------- */
static UINTN slen(const CHAR16 *s) { UINTN n = 0; while (s && s[n]) n++; return n; }
static UINTN alen(const char *s) { UINTN n = 0; while (s && s[n]) n++; return n; }
static CHAR16 lc(CHAR16 c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* case-insensitive: does s contain the ASCII word w (w may hold spaces)? */
static int hasw(const CHAR16 *s, const char *w, UINTN wl) {
	if (!s || !wl) return 0;
	for (; *s; s++) {
		UINTN i = 0;
		while (i < wl && s[i] && lc(s[i]) == lc((CHAR16)w[i])) i++;
		if (i == wl) return 1;
	}
	return 0;
}
/* pattern "a|b&c": any alternative; an alternative needs all its '&' parts */
static int kwmatch(const CHAR16 *s, const char *pat) {
	const char *alt = pat;
	while (*alt) {
		const char *ae = alt;
		while (*ae && *ae != '|') ae++;
		int ok = 1;
		for (const char *pt = alt; pt < ae;) {
			const char *pe = pt;
			while (pe < ae && *pe != '&') pe++;
			if (!hasw(s, pt, (UINTN)(pe - pt))) ok = 0;
			pt = pe < ae ? pe + 1 : pe;
		}
		if (ok) return 1;
		alt = *ae ? ae + 1 : ae;
	}
	return 0;
}

typedef struct { CHAR16 *o; UINTN n, cap; } Buf;
static void bput(Buf *b, CHAR16 c) { if (b->n + 1 < b->cap) b->o[b->n++] = c; }
static void bnum(Buf *b, UINT64 v, unsigned base, int upper, int width, int zero, int neg) {
	char t[24];
	int i = 0;
	do { unsigned d = (unsigned)(v % base); t[i++] = (char)(d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10); v /= base; } while (v);
	if (neg) t[i++] = '-';
	for (int k = i; k < width; k++) bput(b, zero ? '0' : ' ');
	while (i) bput(b, (CHAR16)t[--i]);
}
static const char *stname(EFI_STATUS s) {
	switch (s) {
	case EFI_SUCCESS: return "Success";
	case EFI_INVALID_PARAMETER: return "Invalid Parameter";
	case EFI_UNSUPPORTED: return "Unsupported";
	case EFI_BUFFER_TOO_SMALL: return "Buffer Too Small";
	case EFI_NOT_FOUND: return "Not Found";
	case EFI_ACCESS_DENIED: return "Access Denied";
	case EFI_ERR(8): return "Write Protected";
	case EFI_ERR(9): return "Out of Resources";
	case EFI_ERR(7): return "Device Error";
	case EFI_ERR(26): return "Security Violation";
	default: return 0;
	}
}
/* %a ASCII, %s CHAR16, %c char, %d %u %x %X (l = 64-bit), %g EFI_GUID *, %r EFI_STATUS; width, 0, - */
static UINTN vfmt(CHAR16 *out, UINTN cap, const char *f, __builtin_va_list ap) {
	Buf b = {out, 0, cap};
	for (; *f; f++) {
		if (*f != '%') { bput(&b, (CHAR16)(UINT8)*f); continue; }
		f++;
		int left = 0, zero = 0, width = 0, lng = 0;
		if (*f == '-') { left = 1; f++; }
		if (*f == '0') { zero = 1; f++; }
		while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
		while (*f == 'l') { lng = 1; f++; }
		switch (*f) {
		case 'a': case 's': {
			UINTN start = b.n;
			if (*f == 'a') { const char *s = __builtin_va_arg(ap, const char *); while (s && *s) bput(&b, (CHAR16)(UINT8)*s++); }
			else { const CHAR16 *s = __builtin_va_arg(ap, const CHAR16 *); while (s && *s) bput(&b, *s++); }
			UINTN used = b.n - start;
			if ((UINTN)width > used) {
				if (left) for (UINTN k = used; k < (UINTN)width; k++) bput(&b, ' ');
				else {                                   /* shift right */
					UINTN pad = (UINTN)width - used;
					if (b.n + pad < b.cap) {
						for (UINTN k = b.n; k-- > start;) b.o[k + pad] = b.o[k];
						for (UINTN k = 0; k < pad; k++) b.o[start + k] = ' ';
						b.n += pad;
					}
				}
			}
			break;
		}
		case 'c': bput(&b, (CHAR16)__builtin_va_arg(ap, int)); break;
		case 'd': {
			INT64 v = lng ? __builtin_va_arg(ap, INT64) : __builtin_va_arg(ap, int);
			bnum(&b, (UINT64)(v < 0 ? -v : v), 10, 0, width, zero, v < 0);
			break;
		}
		case 'u': case 'x': case 'X': {
			UINT64 v = lng ? __builtin_va_arg(ap, UINT64) : __builtin_va_arg(ap, unsigned);
			bnum(&b, v, *f == 'u' ? 10 : 16, *f == 'X', width, zero, 0);
			break;
		}
		case 'g': {
			EFI_GUID *g = __builtin_va_arg(ap, EFI_GUID *);
			bnum(&b, g->d1, 16, 1, 8, 1, 0); bput(&b, '-');
			bnum(&b, g->d2, 16, 1, 4, 1, 0); bput(&b, '-');
			bnum(&b, g->d3, 16, 1, 4, 1, 0); bput(&b, '-');
			for (int i = 0; i < 8; i++) { if (i == 2) bput(&b, '-'); bnum(&b, g->d4[i], 16, 1, 2, 1, 0); }
			break;
		}
		case 'r': {
			EFI_STATUS s = __builtin_va_arg(ap, EFI_STATUS);
			const char *n = stname(s);
			if (n) while (*n) bput(&b, (CHAR16)*n++);
			else { bput(&b, '0'); bput(&b, 'x'); bnum(&b, s, 16, 0, 0, 0, 0); }
			break;
		}
		case '%': bput(&b, '%'); break;
		default: bput(&b, '?'); break;
		}
	}
	b.o[b.n] = 0;
	return b.n;
}
static UINTN sfmt(CHAR16 *out, UINTN cap, const char *f, ...) {
	__builtin_va_list ap;
	__builtin_va_start(ap, f);
	UINTN n = vfmt(out, cap, f, ap);
	__builtin_va_end(ap);
	return n;
}

/* ---- console -------------------------------------------------------------------------------------------------------- */
static void con(const CHAR16 *s) {                    /* \n -> \r\n */
	CHAR16 t[260];
	UINTN n = 0;
	for (; *s; s++) {
		if (*s == '\n') t[n++] = '\r';
		t[n++] = *s;
		if (n >= 250) { t[n] = 0; ST->ConOut->OutputString(ST->ConOut, t); n = 0; }
	}
	t[n] = 0;
	if (n) ST->ConOut->OutputString(ST->ConOut, t);
}
static void pr(const char *f, ...) {
	CHAR16 t[1024];
	__builtin_va_list ap;
	__builtin_va_start(ap, f);
	vfmt(t, 1024, f, ap);
	__builtin_va_end(ap);
	con(t);
}
static void color(UINTN a) { ST->ConOut->SetAttribute(ST->ConOut, a); }
static void cls(void) { color(EFI_LIGHTGRAY); ST->ConOut->ClearScreen(ST->ConOut); }
static EFI_INPUT_KEY key(void) {
	EFI_INPUT_KEY k = {0, 0};
	UINTN i;
	for (;;) {
		BS->WaitForEvent(1, &ST->ConIn->WaitForKey, &i);
		if (!ST->ConIn->ReadKeyStroke(ST->ConIn, &k)) return k;
	}
}
static void anykey(void) { color(EFI_LIGHTGRAY); pr("\nPress a key."); key(); }
/* a line of input; -1 when Esc */
static int readline(CHAR16 *buf, UINTN cap) {
	UINTN n = 0;
	buf[0] = 0;
	for (;;) {
		EFI_INPUT_KEY k = key();
		if (k.ScanCode == SCAN_ESC) { pr("\n"); return -1; }
		if (k.UnicodeChar == '\r' || k.UnicodeChar == '\n') { pr("\n"); buf[n] = 0; return (int)n; }
		if (k.UnicodeChar == 8) { if (n) { n--; con(L"\b \b"); } continue; }
		if (k.UnicodeChar >= ' ' && n + 1 < cap) {
			CHAR16 t[2] = {k.UnicodeChar, 0};
			buf[n++] = k.UnicodeChar;
			con(t);
		}
	}
}
static int parsenum(const CHAR16 *s, UINT64 *v) {     /* decimal or 0x hex */
	UINT64 r = 0;
	int any = 0;
	while (*s == ' ') s++;
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
		for (s += 2; *s; s++) {
			CHAR16 c = lc(*s);
			if (c >= '0' && c <= '9') r = r * 16 + (c - '0');
			else if (c >= 'a' && c <= 'f') r = r * 16 + (c - 'a' + 10);
			else if (c == ' ') break;
			else return 0;
			any = 1;
		}
	} else {
		for (; *s; s++) {
			if (*s >= '0' && *s <= '9') r = r * 10 + (*s - '0');
			else if (*s == ' ') break;
			else return 0;
			any = 1;
		}
	}
	*v = r;
	return any;
}

/* ---- files on the tool's own volume: EFI\OC\dumps --------------------------------------------------------------------- */
typedef struct { EFI_FILE_PROTOCOL *f; UINT8 b[4096]; UINTN n; int err; } Out;

static EFI_FILE_PROTOCOL *dumpsDir(void) {
	EFI_FILE_PROTOCOL *d = 0;
	if (!Root) return 0;
	if (Root->Open(Root, &d, L"\\EFI\\OC\\dumps", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
	               EFI_FILE_DIRECTORY))
		return 0;
	return d;
}
static int fexists(const CHAR16 *name) {
	EFI_FILE_PROTOCOL *d = dumpsDir(), *f = 0;
	int r = d && !d->Open(d, &f, (CHAR16 *)name, EFI_FILE_MODE_READ, 0);
	if (f) f->Close(f);
	if (d) d->Close(d);
	return r;
}
/* create or empty a file in dumps (append: keep and write at the end) */
static int oopen(Out *o, const CHAR16 *name, int append) {
	x_memset(o, 0, sizeof(*o));
	EFI_FILE_PROTOCOL *d = dumpsDir(), *f = 0;
	if (!d) return -1;
	if (!append && !d->Open(d, &f, (CHAR16 *)name, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0)) {
		f->Delete(f);                                   /* closes it */
		f = 0;
	}
	EFI_STATUS s = d->Open(d, &f, (CHAR16 *)name, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
	d->Close(d);
	if (s) return -1;
	if (append) f->SetPosition(f, 0xFFFFFFFFFFFFFFFFULL);
	o->f = f;
	return 0;
}
static void oflush(Out *o) {
	if (o->f && o->n) {
		UINTN n = o->n;
		if (o->f->Write(o->f, &n, o->b) || n != o->n) o->err = 1;
	}
	o->n = 0;
}
static void obytes(Out *o, const void *p, UINTN n) {
	const UINT8 *s = p;
	if (!o || !o->f) return;
	while (n) {
		UINTN k = sizeof(o->b) - o->n;
		if (k > n) k = n;
		x_memcpy(o->b + o->n, s, k);
		o->n += k; s += k; n -= k;
		if (o->n == sizeof(o->b)) oflush(o);
	}
}
static void outf(Out *o, const char *f, ...) {         /* UTF-8, \n -> \r\n (readable everywhere) */
	if (!o || !o->f) return;
	CHAR16 t[1024];
	__builtin_va_list ap;
	__builtin_va_start(ap, f);
	vfmt(t, 1024, f, ap);
	__builtin_va_end(ap);
	UINT8 u[3200];
	UINTN n = 0;
	for (CHAR16 *c = t; *c; c++) {
		CHAR16 ch = *c;
		if (ch == '\n') u[n++] = '\r';
		if (ch < 0x80) u[n++] = (UINT8)ch;
		else if (ch < 0x800) { u[n++] = 0xC0 | (ch >> 6); u[n++] = 0x80 | (ch & 0x3F); }
		else { u[n++] = 0xE0 | (ch >> 12); u[n++] = 0x80 | ((ch >> 6) & 0x3F); u[n++] = 0x80 | (ch & 0x3F); }
	}
	obytes(o, u, n);
}
static int oclose(Out *o) {
	if (!o->f) return -1;
	oflush(o);
	o->f->Flush(o->f);
	o->f->Close(o->f);
	o->f = 0;
	return o->err ? -1 : 0;
}
static int fwrite_all(const CHAR16 *name, const void *p, UINTN n) {
	Out o;
	if (oopen(&o, name, 0)) return -1;
	obytes(&o, p, n);
	return oclose(&o);
}
static void *fread_all(const CHAR16 *name, UINTN *size) {
	EFI_FILE_PROTOCOL *d = dumpsDir(), *f = 0;
	void *buf = 0;
	*size = 0;
	if (d && !d->Open(d, &f, (CHAR16 *)name, EFI_FILE_MODE_READ, 0)) {
		UINTN cap = 0x10000, n = 0;
		buf = x_alloc(cap);
		for (;;) {
			if (!buf) break;
			UINTN k = cap - n;
			if (f->Read(f, &k, (UINT8 *)buf + n) || !k) break;
			n += k;
			if (n == cap) {
				void *nb = x_alloc(cap * 2);
				if (!nb) { x_free(buf); buf = 0; break; }
				x_memcpy(nb, buf, n);
				x_free(buf);
				buf = nb;
				cap *= 2;
			}
		}
		*size = n;
		f->Close(f);
	}
	if (d) d->Close(d);
	return buf;
}
static void stamp(CHAR16 *t, UINTN cap) {
	EFI_TIME tm;
	x_memset(&tm, 0, sizeof(tm));
	if (RT->GetTime(&tm, 0)) sfmt(t, cap, "time unknown");
	else sfmt(t, cap, "%04u-%02u-%02u %02u:%02u:%02u", tm.Year, tm.Month, tm.Day, tm.Hour, tm.Minute, tm.Second);
}

/* ---- variables -------------------------------------------------------------------------------------------------------- */
static void a2w(const char *a, CHAR16 *w, UINTN cap) {
	UINTN i = 0;
	for (; a[i] && i + 1 < cap; i++) w[i] = (UINT8)a[i];
	w[i] = 0;
}
static UINT8 *getvar(const CHAR16 *name, EFI_GUID *g, UINTN *size, UINT32 *attr, EFI_STATUS *st) {
	UINTN n = 0;
	UINT32 a = 0;
	EFI_STATUS s = RT->GetVariable((CHAR16 *)name, g, &a, &n, 0);
	UINT8 *b = 0;
	if (s == EFI_BUFFER_TOO_SMALL && n) {
		b = x_alloc(n);
		if (b && (s = RT->GetVariable((CHAR16 *)name, g, &a, &n, b))) { x_free(b); b = 0; }
	}
	if (st) *st = b ? EFI_SUCCESS : s;
	if (size) *size = b ? n : 0;
	if (attr) *attr = a;
	return b;
}
static const char *attrs(UINT32 a, char *t) {
	t[0] = 0;
	UINTN n = 0;
	const char *p[3] = {"NV", "BS", "RT"};
	for (int i = 0; i < 3; i++)
		if (a & (1u << i)) {
			if (n) t[n++] = '+';
			for (const char *c = p[i]; *c; c++) t[n++] = *c;
		}
	if (a & ~7u) { const char *c = "+more"; while (*c) t[n++] = *c++; }
	t[n] = 0;
	return t;
}

/* ---- machine facts: SMBIOS, CPU, Setup ------------------------------------------------------------------------------- */
static char gVendor[64], gBiosVer[32], gBiosDate[32], gMaker[64], gProduct[64];
static int gSmbiosDell;                               /* 1 Dell / 9550 / 1.14.0, 0 something else seen, -1 not readable */
static UINT8 *gSetup;
static UINTN gSetupSize;
static UINT32 gSetupAttr;
static EFI_STATUS gSetupSt;
static XIfr gX;
static int gIfrOk;
static UINT8 *gHii;
static UINTN gHiiSize;
static EFI_STATUS gHiiSt;

static void smstr(const UINT8 *s, const UINT8 *end, UINT8 idx, char *out, UINTN cap) {
	const UINT8 *p = s;
	out[0] = 0;
	if (!idx) return;
	for (UINT8 i = 1; p < end && *p; i++) {
		if (i == idx) {
			UINTN n = 0;
			while (p < end && *p && n + 1 < cap) out[n++] = (char)*p++;
			while (n && out[n - 1] == ' ') n--;
			out[n] = 0;
			return;
		}
		while (p < end && *p) p++;
		p++;
	}
}
static void smbios(void) {
	const UINT8 *t = 0;
	UINTN len = 0;
	for (UINTN i = 0; i < ST->NumberOfTableEntries; i++) {
		EFI_CONFIGURATION_TABLE *c = &ST->ConfigurationTable[i];
		const UINT8 *e = c->VendorTable;
		if (ifr_guid_eq(&c->VendorGuid, &gSmbios3) && !x_memcmp(e, "_SM3_", 5)) {
			t = (const UINT8 *)(UINTN)*(const UINT64 *)(e + 0x10);
			len = *(const UINT32 *)(e + 0x0C);
			break;
		}
		if (ifr_guid_eq(&c->VendorGuid, &gSmbios) && !x_memcmp(e, "_SM_", 4) && !t) {
			t = (const UINT8 *)(UINTN)*(const UINT32 *)(e + 0x18);
			len = *(const UINT16 *)(e + 0x16);
		}
	}
	gSmbiosDell = -1;
	if (!t || !len) return;
	const UINT8 *p = t, *end = t + len;
	while (p + 4 <= end) {
		UINT8 ty = p[0], l = p[1];
		if (l < 4 || p + l > end) break;
		const UINT8 *s = p + l, *q = s;
		while (q + 1 < end && (q[0] || q[1])) q++;
		if (ty == 0 && l >= 9) {
			smstr(s, q + 1, p[4], gVendor, sizeof(gVendor));
			smstr(s, q + 1, p[5], gBiosVer, sizeof(gBiosVer));
			smstr(s, q + 1, p[8], gBiosDate, sizeof(gBiosDate));
		} else if (ty == 1 && l >= 6) {
			smstr(s, q + 1, p[4], gMaker, sizeof(gMaker));
			smstr(s, q + 1, p[5], gProduct, sizeof(gProduct));
		}
		if (ty == 127) break;
		p = q + 2;
	}
	CHAR16 v[64], pr16[64];
	a2w(gVendor, v, 64);
	a2w(gProduct, pr16, 64);
	if (!gVendor[0]) gSmbiosDell = -1;
	else if (hasw(v, "Dell", 4))
		gSmbiosDell = hasw(pr16, "9550", 4) && gBiosVer[0] == '1' && gBiosVer[1] == '.' && gBiosVer[2] == '1' &&
		              gBiosVer[3] == '4' && gBiosVer[4] == '.' && gBiosVer[5] == '0' && !gBiosVer[6] ? 1 : 0;
	else gSmbiosDell = 2;                             /* another vendor (OpenCore's own SMBIOS in front) */
}

static void cpuid(UINT32 leaf, UINT32 r[4]) {
	__asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0));
}
static UINT64 rdmsr(UINT32 m) {
	UINT32 lo, hi;
	__asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(m));
	return ((UINT64)hi << 32) | lo;
}
static int msrok(void) {                              /* Intel Skylake / Kaby Lake only (the MSRs read below exist) */
	UINT32 r[4];
	cpuid(0, r);
	if (r[1] != 0x756E6547 || r[3] != 0x49656E69 || r[2] != 0x6C65746E) return 0;   /* GenuineIntel */
	cpuid(1, r);
	UINT32 fam = (r[0] >> 8) & 0xF, model = ((r[0] >> 4) & 0xF) | ((r[0] >> 12) & 0xF0);
	return fam == 6 && (model == 0x5E || model == 0x4E || model == 0x9E || model == 0x8E);
}

static void loadSetup(void) {
	if (gSetup) x_free(gSetup);
	gSetup = getvar(L"Setup", &gAmiSetup, &gSetupSize, &gSetupAttr, &gSetupSt);
}

static void loadHii(void) {
	EFI_HII_DATABASE_PROTOCOL *db = 0;
	gHiiSt = BS->LocateProtocol(&gHiiDb, 0, (VOID **)&db);
	if (gHiiSt || !db) return;
	UINTN n = 0;
	for (int tries = 0; tries < 4; tries++) {
		EFI_STATUS s = db->ExportPackageLists(db, 0, &n, gHii);
		if (s == EFI_BUFFER_TOO_SMALL) {
			if (gHii) x_free(gHii);
			n += 0x10000;
			gHii = x_alloc(n);
			if (!gHii) { gHiiSt = EFI_ERR(9); return; }
			continue;
		}
		gHiiSt = s;
		break;
	}
	if (gHiiSt || !gHii) return;
	gHiiSize = n;
	gIfrOk = !ifr_parse(&gX, gHii, gHiiSize) && gX.nq > 0;
}

/* ---- questions: values, names ---------------------------------------------------------------------------------------- */
typedef struct { EFI_GUID guid; char name[64]; UINT8 *d; UINTN n; UINT32 attr; EFI_STATUS st; } VarCache;
static VarCache gVc[32];
static UINT32 gNvc;

static VarCache *vcache(UINT32 vsi) {
	if (vsi >= gX.nvs) return 0;
	XVarStore *v = &gX.vs[vsi];
	if (!v->name[0]) return 0;
	for (UINT32 i = 0; i < gNvc; i++)
		if (ifr_guid_eq(&gVc[i].guid, &v->guid) && !x_memcmp(gVc[i].name, v->name, sizeof(v->name))) return &gVc[i];
	if (gNvc >= 32) return 0;
	VarCache *c = &gVc[gNvc++];
	x_memcpy(&c->guid, &v->guid, sizeof(EFI_GUID));
	x_memcpy(c->name, v->name, sizeof(c->name));
	CHAR16 w[64];
	a2w(v->name, w, 64);
	c->d = getvar(w, &c->guid, &c->n, &c->attr, &c->st);
	return c;
}
static void vcacheDrop(void) {
	for (UINT32 i = 0; i < gNvc; i++) x_free(gVc[i].d);
	gNvc = 0;
}
/* the question's current value: 1 read, 0 not readable */
static int qval(const XQuestion *q, UINT64 *v) {
	if (q->vs == 0xFFFFFFFF || !q->size || q->size > 8) return 0;
	VarCache *c = vcache(q->vs);
	if (!c || !c->d || (UINTN)q->offset + q->size > c->n) return 0;
	UINT64 r = 0;
	for (unsigned i = 0; i < q->size; i++) r |= (UINT64)c->d[q->offset + i] << (8 * i);
	*v = r;
	return 1;
}
static const CHAR16 *optname(const XQuestion *q, UINT64 v) {
	for (UINT32 i = 0; i < q->nopt; i++)
		if (gX.o[q->opt0 + i].val == v) return ifr_str(&gX, q->pl, gX.o[q->opt0 + i].str);
	if (q->op == 0x06) return v ? L"Enabled (on)" : L"Disabled (off)";
	return 0;
}
static int qallows(const XQuestion *q, UINT64 v) {
	if (q->op == 0x05) { for (UINT32 i = 0; i < q->nopt; i++) if (gX.o[q->opt0 + i].val == v) return 1; return 0; }
	if (q->op == 0x06) return v <= 1;
	if (q->op == 0x07) return v >= q->min && v <= q->max;
	return 0;
}
static int qeditable(const XQuestion *q) {
	return (q->op == 0x05 || q->op == 0x06 || q->op == 0x07) && q->vs != 0xFFFFFFFF && q->size && q->size <= 8 &&
	       gX.vs[q->vs].kind != 0x25;
}
static const char *opname(UINT8 op) {
	switch (op) {
	case 0x05: return "One-of";
	case 0x06: return "Checkbox";
	case 0x07: return "Numeric";
	case 0x1C: return "String";
	case 0x23: return "List";
	case 0x08: return "Password";
	case 0x02: return "Subtitle";
	default: return "?";
	}
}
/* first question in a variable store with this name / GUID at this offset */
static XQuestion *qat(const EFI_GUID *g, const char *name, UINT16 off) {
	if (!gIfrOk) return 0;
	for (UINT32 i = 0; i < gX.nq; i++) {
		XQuestion *q = &gX.q[i];
		if (q->vs == 0xFFFFFFFF || q->offset != off || q->op == 0x02) continue;
		XVarStore *v = &gX.vs[q->vs];
		if (ifr_guid_eq(&v->guid, g) && !x_memcmp(v->name, name, alen(name) + 1)) return q;
	}
	return 0;
}
/* 1.1: one offset can carry several questions - BIOS 1.14.0 has four "Package C State limit" one-ofs on 0x111, one per
   CPU family (the first stops at C7s, the last goes to C10), all suppressed but the one for this CPU. Take the one
   whose name matches and that allows the wanted value; else the first (1.0 took the first: "value not allowed"). */
static XQuestion *qatFor(const EFI_GUID *g, const char *name, UINT16 off, UINT64 want, const char *kw) {
	XQuestion *first = 0;
	if (!gIfrOk) return 0;
	for (UINT32 i = 0; i < gX.nq; i++) {
		XQuestion *q = &gX.q[i];
		if (q->vs == 0xFFFFFFFF || q->offset != off || q->op == 0x02) continue;
		XVarStore *v = &gX.vs[q->vs];
		if (!ifr_guid_eq(&v->guid, g) || x_memcmp(v->name, name, alen(name) + 1)) continue;
		if (!first) first = q;
		if ((!kw || kwmatch(ifr_str(&gX, q->pl, q->prompt), kw)) && q->size == 1 && qallows(q, want)) return q;
	}
	return first;
}
static UINT16 ifrSetupSize(void) {                     /* the size the forms declare for Setup */
	for (UINT32 i = 0; i < gX.nvs; i++)
		if (ifr_guid_eq(&gX.vs[i].guid, &gAmiSetup) && !x_memcmp(gX.vs[i].name, "Setup", 6) && gX.vs[i].size)
			return gX.vs[i].size;
	return 0;
}

/* ---- the project's list (the offsets BIOS.efi / BIOSApply.efi wrote, BIOS 1.14.0) ------------------------------------ */
typedef struct { UINT16 off; UINT8 want, ro; const char *name, *kw, *why; } Want;
static const Want kWant[] = {
	{0x109, 0, 0, "CFG Lock", "CFG", "0 unlocks MSR 0xE2 (macOS power management)"},
	{0x183, 0, 0, "Overclocking lock", "Overclocking lock", "0: macOS may lower the processor's voltage, so it runs cooler. Dell's own is 1"},
	{0x0D8, 1, 0, "Speed Shift", "Speed Shift|HWP|Hardware P", "1: the CPU picks its own clocks"},
	{0x0D7, 1, 0, "SpeedStep", "SpeedStep|Speed Step|EIST", "1: SpeedStep on (the old tools paired it with Speed Shift)"},
	{0x0DA, 1, 0, "C states", "C state|C-state|CState", "1 allows idle states"},
	{0x0DC, 1, 0, "Turbo", "Turbo", "1 allows turbo"},
	{0x111, 8, 0, "Package C-state limit", "Package C|Pkg C|C-State Limit|C State Limit", "8: C10, the deepest"},
	{0x230, 1, 0, "Native ASPM", "ASPM", "1: macOS owns link power"},
	{0x392, 1, 0, "iGPU RC6", "RC6", "1 lets the graphics idle"},
	{0x432, 4, 0, "DVMT pre-allocated", "DVMT Pre|Pre-Allocated|Pre Allocated", "4: 128 MB, needed for the 4K panel"},
	{0x433, 3, 0, "DVMT total", "DVMT Total|Total Gfx|Total Graphics", "3: MAX"},
	{0x437, 1, 0, "Above 4GB MMIO", "Above 4", "1: room for the Thunderbolt window"},
	{0x436, 1, 1, "VT-d", "VT-d|VTd|VT d", "read only here (AppleVTD can use it)"},
	{0x531, 0, 0, "DeepSx", "DeepSx|Deep Sx|Deep S", "0: no sleep state macOS cannot leave"},
	{0x170, 1, 0, "VT-x", "Virtualization Technology|VMX", "1: VT-x on (Parallels needs it; the old tools called it a sleep option)"},
	{0x532, 0, 0, "LAN wake from DeepSx", "LAN Wake&DeepSx", "0: the LAN does not wake the machine from DeepSx"},
	{0x539, 0, 0, "Wake on LAN", "Wake on LAN", "0: the LAN does not wake the machine"},
	{0x53C, 0, 0, "Wake on WLAN", "Wake on WLAN", "0: Wi-Fi does not wake the machine"},
	{0x53D, 0, 0, "Wake on WLAN from DeepSx", "WLAN&DeepSx", "0: Wi-Fi does not wake the machine from DeepSx"},
	{0x53A, 1, 0, "LAN power cut", "SLP_LAN", "1: SLP_LAN# low on battery - LAN power off in sleep"},
	{0x53E, 1, 0, "CLKRUN", "CLKRUN|CLK RUN|Clock Run", "1: clock-run on"},
	{0xEC2, 0, 0, "USB wake", "USB&Wake", "0: USB does not wake the machine"},
	{0xEC3, 0, 0, "WLAN wake", "WLAN&Wake|Wireless&Wake", "0: Wi-Fi does not wake the machine"},
	{0xED3, 0, 0, "Block Sleep", "Block Sleep", "0: sleep allowed"},
	{0xEBA, 0, 0, "Wake on AC", "Wake on AC", "0: plugging in the adapter does not wake the machine"},
	{0xFE2, 1, 0, "Thunderbolt", "Thunderbolt", "1: controller on"},
	{0xFF0, 0, 0, "Wake from Thunderbolt", "Thunderbolt&Wake", "0: Thunderbolt devices do not wake the machine"},
	{0xFF5, 1, 0, "Thunderbolt security", "Security", "1: No Security, so the port connects"},
	{0x11DA, 0, 0, "Wake from S5", "S5", "0: nothing wakes the machine from off"},
	{0x1203, 0, 0, "Wake on USB-C docks", "Dock", "0: Dell USB-C docks do not wake the machine"},
};
#define NWANT (sizeof(kWant) / sizeof(kWant[0]))

enum { W_OK, W_CHANGE, W_RO, W_UNVERIFIED, W_MISMATCH, W_BADVAL, W_NOFORM, W_NOVAR };
typedef struct { const Want *w; XQuestion *q; UINT64 now; int have; int st; } WRes;

static void wcheck(WRes *r) {
	const Want *w = r->w;
	r->q = qatFor(&gAmiSetup, "Setup", w->off, w->want, w->kw);
	r->have = gSetup && w->off < gSetupSize;
	r->now = r->have ? gSetup[w->off] : 0;
	if (!r->have) { r->st = W_NOVAR; return; }
	if (w->ro) { r->st = W_RO; return; }
	if (!r->q) { r->st = W_NOFORM; return; }
	const CHAR16 *pn = ifr_str(&gX, r->q->pl, r->q->prompt);
	if (!w->kw) r->st = W_UNVERIFIED;
	else if (!kwmatch(pn, w->kw)) r->st = W_MISMATCH;
	else if (r->q->size != 1 || !qallows(r->q, w->want)) r->st = W_BADVAL;
	else r->st = r->now == w->want ? W_OK : W_CHANGE;
}
static const char *wstname(int s) {
	static const char *n[] = {"ok", "WILL CHANGE", "read only", "unverified", "NAME DIFFERS", "value not allowed",
	                          "no form at this offset", "Setup not readable"};
	return n[s];
}
static UINTN wcolor(int s) {
	return s == W_OK ? EFI_LIGHTGREEN : s == W_CHANGE ? EFI_YELLOW : s == W_MISMATCH || s == W_BADVAL ? EFI_LIGHTRED : EFI_LIGHTGRAY;
}
static int guardOk(char *why, UINTN cap) {             /* may the project's list be written on this machine? */
	const char *m = 0;
	if (!gSetup) m = "the Setup variable could not be read";
	else if (gSetupSize != SETUP_SIZE_1140) m = "the Setup variable is not the BIOS 1.14.0 size (0x126E)";
	else if (!gIfrOk) m = "the firmware's setup forms could not be read (nothing could be verified)";
	else if (ifrSetupSize() && ifrSetupSize() != gSetupSize) m = "the forms declare another Setup size than the variable has";
	else if (gSmbiosDell == 0) m = "SMBIOS is Dell, but not XPS 15 9550 with BIOS 1.14.0";
	if (m) { UINTN i = 0; for (; m[i] && i + 1 < cap; i++) why[i] = m[i]; why[i] = 0; return 0; }
	return 1;
}

/* ---- writing ------------------------------------------------------------------------------------------------------------ */
static int nextBackup(const char *var, CHAR16 *name, UINTN cap) {   /* <var>-backup-NNN.bin, first free */
	for (unsigned n = 1; n < 1000; n++) {
		sfmt(name, cap, "%a-backup-%03u.bin", var, n);
		if (!fexists(name)) return (int)n;
	}
	return -1;
}
static void logline(const char *f, const CHAR16 *a) {
	Out o;
	CHAR16 t[40];
	if (oopen(&o, L"xpsbios-log.txt", 1)) return;
	stamp(t, 40);
	outf(&o, "%s  ", t);
	outf(&o, f, a);
	outf(&o, "\n");
	oclose(&o);
}
/* write changed bytes of one variable: backup first, one SetVariable, read back. 0 = written and verified */
typedef struct { UINT16 off; UINT8 size; UINT64 val; } Chg;
static int writeVar(const char *vname, EFI_GUID *g, const Chg *c, UINTN nc, CHAR16 *msg, UINTN mcap) {
	CHAR16 w[64], bk[48];
	a2w(vname, w, 64);
	UINTN n;
	UINT32 a;
	EFI_STATUS s;
	UINT8 *d = getvar(w, g, &n, &a, &s);
	if (!d) { sfmt(msg, mcap, "Could not read %a: %r. Nothing was written.", vname, s); return -1; }
	for (UINTN i = 0; i < nc; i++)
		if ((UINTN)c[i].off + c[i].size > n) { sfmt(msg, mcap, "Offset 0x%x is past the end of %a. Nothing was written.", c[i].off, vname); x_free(d); return -1; }
	int bn = nextBackup(vname, bk, 48);
	if (bn < 0 || fwrite_all(bk, d, n)) {
		sfmt(msg, mcap, "Could not save a backup in EFI\\OC\\dumps. Nothing was written.");
		x_free(d);
		return -1;
	}
	UINT8 *nd = x_alloc(n);
	if (!nd) { x_free(d); sfmt(msg, mcap, "Out of memory. Nothing was written."); return -1; }
	x_memcpy(nd, d, n);
	for (UINTN i = 0; i < nc; i++)
		for (unsigned k = 0; k < c[i].size; k++) nd[c[i].off + k] = (UINT8)(c[i].val >> (8 * k));
	s = RT->SetVariable(w, g, a, n, nd);
	if (s) {
		sfmt(msg, mcap, "The firmware refused the write (%r). Nothing was changed. Backup: EFI\\OC\\dumps\\%s", s, bk);
		logline("write refused, backup %s", bk);
		x_free(d); x_free(nd);
		return -1;
	}
	UINTN n2;
	UINT8 *rb = getvar(w, g, &n2, 0, 0);
	int same = rb && n2 == n && !x_memcmp(rb, nd, n);
	x_free(rb);
	CHAR16 lg[200];
	sfmt(lg, 200, "%a: %u change(s) written%a, backup %s", vname, (unsigned)nc, same ? " and read back" : " - READ BACK DIFFERS", bk);
	logline("%s", lg);
	sfmt(msg, mcap, same ? "Written and read back. Backup: EFI\\OC\\dumps\\%s. Shut the machine down fully, then start it again." :
	                       "Written, but reading it back gave other bytes. Backup: EFI\\OC\\dumps\\%s. Use Restore if in doubt.", bk);
	x_free(d); x_free(nd);
	vcacheDrop();
	loadSetup();
	return same ? 0 : -2;
}

/* ---- screens --------------------------------------------------------------------------------------------------------------- */
static void header(const char *title) {
	cls();
	color(EFI_WHITE);
	pr("XPSBios %a - %a\n", XPSBIOS_VERSION, title);
	color(EFI_LIGHTGRAY);
}
static void facts(Out *o, int toCon) {
	char t[24];
	CHAR16 line[300];
	if (gSmbiosDell < 0) sfmt(line, 300, "SMBIOS: not readable");
	else sfmt(line, 300, "SMBIOS: %a %a, BIOS %a (%a)%a", gMaker[0] ? gMaker : gVendor, gProduct, gBiosVer, gBiosDate,
	          gSmbiosDell == 2 ? " - not Dell's tables (OpenCore's in front?)" : gSmbiosDell == 0 ? " - NOT BIOS 1.14.0 / 9550" : "");
	if (toCon) pr("%s\n", line);
	outf(o, "%s\n", line);
	if (gSetup) sfmt(line, 300, "Setup variable: %g, %u bytes (0x%x), %a%a", &gAmiSetup, (unsigned)gSetupSize, (unsigned)gSetupSize,
	                 attrs(gSetupAttr, t), gSetupSize == SETUP_SIZE_1140 ? "" : " - not the 1.14.0 size 0x126E");
	else sfmt(line, 300, "Setup variable: not readable (%r)", gSetupSt);
	if (toCon) pr("%s\n", line);
	outf(o, "%s\n", line);
	if (gIfrOk) {
		UINT32 sq = 0;
		for (UINT32 i = 0; i < gX.nq; i++)
			if (gX.q[i].vs != 0xFFFFFFFF && ifr_guid_eq(&gX.vs[gX.q[i].vs].guid, &gAmiSetup)) sq++;
		sfmt(line, 300, "Firmware forms: %u settings in %u form sets (%u in Setup), Setup declared 0x%x bytes%a", gX.nq, gX.nfs, sq,
		     ifrSetupSize(), gX.badpkg ? ", some forms cut short" : "");
	} else
		sfmt(line, 300, "Firmware forms: not readable (%r) - offsets cannot be verified, nothing will be written", gHiiSt);
	if (toCon) pr("%s\n", line);
	outf(o, "%s\n", line);
	if (msrok()) {
		UINT64 e2 = rdmsr(0xE2), a0 = rdmsr(0x1A0), f3a = rdmsr(0x3A);
		sfmt(line, 300, "MSR 0xE2 %lx: CFG lock %a, package C-state limit %u; MSR 0x1A0 %lx: SpeedStep %a, turbo %a; MSR 0x3A %lx: VMX %a",
		     e2, (e2 >> 15) & 1 ? "LOCKED" : "unlocked", (unsigned)(e2 & 0xF), a0, (a0 >> 16) & 1 ? "on" : "off",
		     (a0 >> 38) & 1 ? "off" : "on", f3a, (f3a >> 2) & 1 ? "allowed" : "off");
		if (toCon) pr("%s\n", line);
		outf(o, "%s\n", line);
	}
}

static void doCheck(int quiet) {
	Out o;
	CHAR16 t[40];
	int fo = oopen(&o, L"bios-check.txt", 0);
	if (!quiet) header("check (nothing is written)");
	stamp(t, 40);
	outf(&o, "XPSBios %a check, %s\n", XPSBIOS_VERSION, t);
	facts(&o, !quiet);
	pr("\n"); outf(&o, "\n");
	pr(" off    now want  status        firmware's name for it\n");
	outf(&o, "offset  now  want  status              project name              firmware's name (prompt) / value names\n");
	int nchg = 0, nbad = 0;
	for (UINTN i = 0; i < NWANT; i++) {
		WRes r = {&kWant[i], 0, 0, 0, 0};
		wcheck(&r);
		const CHAR16 *pn = r.q ? ifr_str(&gX, r.q->pl, r.q->prompt) : L"-";
		const CHAR16 *vn = r.q ? optname(r.q, r.now) : 0;
		const CHAR16 *wn = r.q ? optname(r.q, kWant[i].want) : 0;
		if (r.st == W_CHANGE) nchg++;
		if (r.st == W_MISMATCH || r.st == W_BADVAL) nbad++;
		color(wcolor(r.st));
		CHAR16 nm[48];
		UINTN k = 0;
		for (; pn[k] && k < 40; k++) nm[k] = pn[k];
		nm[k] = 0;
		if (r.have) pr("%5x  %4x %4x  %-12a  %s\n", kWant[i].off, (unsigned)r.now, kWant[i].want, wstname(r.st), nm);
		else pr("%5x     - %4x  %-12a\n", kWant[i].off, kWant[i].want, wstname(r.st));
		outf(&o, "0x%04x  0x%02x 0x%02x  %-18a  %-24a  \"%s\" now %s, want %s - %a\n", kWant[i].off, (unsigned)r.now, kWant[i].want,
		     wstname(r.st), kWant[i].name, pn, vn ? vn : L"?", wn ? wn : L"?", kWant[i].why);
	}
	color(EFI_LIGHTGRAY);
	char why[120];
	int g = guardOk(why, sizeof(why));
	CHAR16 sum[300];
	sfmt(sum, 300, "%d to change, %d where the firmware's name or values do not match the list. Apply: %a%a", nchg, nbad,
	     g ? "allowed" : "refused - ", g ? "" : why);
	pr("\n%s\n", sum);
	outf(&o, "\n%s\nunverified = the old tools wrote it without a name; the firmware's name is shown so you can decide.\n", sum);
	if (!fo) pr(oclose(&o) ? "Could not write EFI\\OC\\dumps\\bios-check.txt\n" : "Saved EFI\\OC\\dumps\\bios-check.txt\n");
	else pr("Could not open EFI\\OC\\dumps (nothing saved)\n");
}

static void doApply(void) {
	header("apply the project's list");
	char why[120];
	if (!guardOk(why, sizeof(why))) {
		color(EFI_LIGHTRED);
		pr("Nothing will be written: %a.\n", why);
		anykey();
		return;
	}
	Chg c[NWANT];
	UINTN nc = 0;
	pr("Only settings whose firmware name matches and whose value the firmware allows:\n\n");
	for (UINTN i = 0; i < NWANT; i++) {
		WRes r = {&kWant[i], 0, 0, 0, 0};
		wcheck(&r);
		if (r.st != W_CHANGE) continue;
		const CHAR16 *pn = ifr_str(&gX, r.q->pl, r.q->prompt), *a = optname(r.q, r.now), *b = optname(r.q, kWant[i].want);
		pr("  0x%04x  %-32s  %s -> %s\n", kWant[i].off, pn, a ? a : L"?", b ? b : L"?");
		c[nc].off = kWant[i].off;
		c[nc].size = 1;
		c[nc].val = kWant[i].want;
		nc++;
	}
	if (!nc) { color(EFI_LIGHTGREEN); pr("  Every verified value is already right. Nothing to write.\n"); anykey(); return; }
	color(EFI_YELLOW);
	pr("\nType Y to write these %u values (the whole Setup variable is saved first). Any other key cancels.\n", (unsigned)nc);
	EFI_INPUT_KEY k = key();
	color(EFI_LIGHTGRAY);
	if (k.UnicodeChar != 'Y' && k.UnicodeChar != 'y') { pr("Cancelled. Nothing was written.\n"); anykey(); return; }
	CHAR16 msg[300];
	int r = writeVar("Setup", &gAmiSetup, c, nc, msg, 300);
	color(r ? EFI_LIGHTRED : EFI_LIGHTGREEN);
	pr("%s\n", msg);
	anykey();
}

/* one question: details and a change */
static void editQ(XQuestion *q) {
	for (;;) {
		header("one setting");
		XVarStore *v = q->vs != 0xFFFFFFFF ? &gX.vs[q->vs] : 0;
		UINT64 now = 0;
		int hv = qval(q, &now);
		const CHAR16 *fsT = q->fs < gX.nfs ? ifr_str(&gX, gX.fs[q->fs].pl, gX.fs[q->fs].title) : L"";
		const CHAR16 *fT = q->form < gX.nf ? ifr_str(&gX, q->pl, gX.f[q->form].title) : L"";
		color(EFI_WHITE);
		pr("%s\n", ifr_str(&gX, q->pl, q->prompt));
		color(EFI_LIGHTGRAY);
		pr("%s\n\n", ifr_str(&gX, q->pl, q->help));
		pr("Form: %s / %s%a%a\n", fsT, fT, q->hidden & 1 ? "   (hidden by the firmware: suppressif)" : "",
		   q->hidden & 2 ? "   (greyed out: grayoutif)" : "");
		if (v) pr("Stored in: %a %g, offset 0x%x, %u byte(s)\n", v->name[0] ? v->name : "(no name)", &v->guid, q->offset, q->size);
		if (hv) { const CHAR16 *on = optname(q, now); pr("Now: 0x%lx%a%s\n", now, on ? "  " : "", on ? on : L""); }
		else pr("Now: not readable (%a)\n", !v ? "no storage" : v->kind == 0x25 ? "name/value store" : "variable not found");
		if (q->hasdef) { const CHAR16 *dn = optname(q, q->defval); pr("Default: 0x%lx %s\n", q->defval, dn ? dn : L""); }
		if (q->op == 0x07) pr("Range: %lu - %lu, step %lu\n", q->min, q->max, q->step);
		pr("\n");
		for (UINT32 i = 0; i < q->nopt && i < Rows - 14; i++) {
			XOpt *o = &gX.o[q->opt0 + i];
			color(hv && o->val == now ? EFI_LIGHTGREEN : EFI_LIGHTGRAY);
			pr("  %2u  0x%02lx  %s%a\n", i + 1, o->val, ifr_str(&gX, q->pl, o->str), o->flags & 0x10 ? "  (default)" : "");
		}
		if (q->op == 0x06) { pr("   1  0x00  Disabled (off)\n   2  0x01  Enabled (on)\n"); }
		color(EFI_LIGHTGRAY);
		if (!qeditable(q) || !hv) { pr("\nThis one cannot be changed here.\n"); anykey(); return; }
		pr("\n%a, Enter. Esc goes back.\n> ", q->op == 0x07 ? "Type a value (decimal or 0x..)" : "Type the number of the value");
		CHAR16 in[32];
		if (readline(in, 32) <= 0) return;
		UINT64 sel, nv;
		if (!parsenum(in, &sel)) continue;
		if (q->op == 0x05) { if (!sel || sel > q->nopt) continue; nv = gX.o[q->opt0 + sel - 1].val; }
		else if (q->op == 0x06) { if (sel != 1 && sel != 2) continue; nv = sel - 1; }
		else nv = sel;
		if (!qallows(q, nv)) { color(EFI_LIGHTRED); pr("The firmware does not allow 0x%lx here.\n", nv); anykey(); continue; }
		if (nv == now) { pr("It already is.\n"); anykey(); continue; }
		VarCache *c = vcache(q->vs);
		if (v->size && c && c->n != v->size) {
			color(EFI_LIGHTRED);
			pr("The variable is %u bytes but the form says %u: not written.\n", (unsigned)c->n, v->size);
			anykey();
			return;
		}
		const CHAR16 *a = optname(q, now), *b = optname(q, nv);
		color(EFI_YELLOW);
		pr("%a 0x%x: 0x%lx %s -> 0x%lx %s\nType Y to write (the whole variable is saved first). Any other key cancels.\n",
		   v->name, q->offset, now, a ? a : L"", nv, b ? b : L"");
		EFI_INPUT_KEY k = key();
		color(EFI_LIGHTGRAY);
		if (k.UnicodeChar != 'Y' && k.UnicodeChar != 'y') { pr("Cancelled.\n"); anykey(); continue; }
		Chg ch = {q->offset, q->size, nv};
		CHAR16 msg[300];
		EFI_GUID g = v->guid;
		char vn[64];
		x_memcpy(vn, v->name, sizeof(vn));
		int r = writeVar(vn, &g, &ch, 1, msg, 300);
		color(r ? EFI_LIGHTRED : EFI_LIGHTGREEN);
		pr("%s\n", msg);
		anykey();
	}
}

static void doBrowse(void) {
	if (!gIfrOk) { header("browse"); color(EFI_LIGHTRED); pr("The firmware's setup forms could not be read (%r).\n", gHiiSt); anykey(); return; }
	UINT32 *idx = x_alloc((UINTN)gX.nq * sizeof(UINT32));
	if (!idx) return;
	CHAR16 filt[40] = {0};
	UINT32 page = 0;
	for (;;) {
		UINT32 n = 0;
		for (UINT32 i = 0; i < gX.nq; i++) {
			XQuestion *q = &gX.q[i];
			if (q->op == 0x02) continue;
			if (filt[0]) {
				char af[40];
				UINTN k = 0;
				for (; filt[k] && k < 39; k++) af[k] = (char)filt[k];
				af[k] = 0;
				if (!hasw(ifr_str(&gX, q->pl, q->prompt), af, k)) {
					CHAR16 off[8];
					sfmt(off, 8, "%x", q->offset);
					if (!(filt[0] == '0' && filt[1] == 'x' && hasw(off, af + 2, k - 2) && slen(off) == k - 2)) continue;
				}
			}
			idx[n++] = i;
		}
		UINT32 per = Rows > 10 ? (UINT32)Rows - 7 : 10;
		if (page * per >= n) page = 0;
		header("browse every setting the firmware's forms describe");
		pr("%u settings%a%s. H = hidden by the firmware, G = greyed out.\n", n, filt[0] ? " matching " : "", filt);
		for (UINT32 j = page * per; j < n && j < (page + 1) * per; j++) {
			XQuestion *q = &gX.q[idx[j]];
			UINT64 v = 0;
			int hv = qval(q, &v);
			const CHAR16 *on = hv ? optname(q, v) : 0;
			CHAR16 pn[44], vv[28];
			const CHAR16 *p = ifr_str(&gX, q->pl, q->prompt);
			UINTN k = 0;
			for (; p[k] && k < 34; k++) pn[k] = p[k];
			pn[k] = 0;
			if (hv) {
				k = 0;
				if (on) for (; on[k] && k < 20; k++) vv[k] = on[k];
				vv[k] = 0;
			}
			char vsn[8] = "-";
			if (q->vs != 0xFFFFFFFF) { UINTN m = 0; for (; gX.vs[q->vs].name[m] && m < 7; m++) vsn[m] = gX.vs[q->vs].name[m]; vsn[m] = 0; }
			color(q->hidden ? EFI_LIGHTCYAN : EFI_LIGHTGRAY);
			pr("%4u %c%c %-34s %-7a %5x ", j + 1, q->hidden & 1 ? 'H' : ' ', q->hidden & 2 ? 'G' : ' ', pn, vsn,
			   q->vs != 0xFFFFFFFF ? q->offset : 0);
			if (hv) pr("%2lx %s\n", v, on ? vv : L"");
			else pr("-\n");
		}
		color(EFI_LIGHTGRAY);
		pr("Number + Enter: open.  n / p + Enter: next / previous page.  / + Enter: search (name, or 0x offset).  Esc: back\n> ");
		CHAR16 in[40];
		int l = readline(in, 40);
		if (l < 0) break;
		if (l == 0 || (in[0] == 'n' && !in[1])) { page++; continue; }
		if (in[0] == 'p' && !in[1]) { if (page) page--; continue; }
		if (in[0] == '/') {
			pr("Search for: ");
			if (readline(filt, 40) < 0) filt[0] = 0;
			page = 0;
			continue;
		}
		UINT64 sel;
		if (parsenum(in, &sel) && sel >= 1 && sel <= n) editQ(&gX.q[idx[sel - 1]]);
	}
	x_free(idx);
}

static int exportNvram(UINTN *count);                  /* 1.2, below */
static int exportRtc(void);
static void cpuText(Out *o, int toCon);
static void doExport(int quiet) {
	if (!quiet) header("export (nothing is written to the BIOS)");
	int ok = 1;
	if (gHii) ok &= !fwrite_all(L"hii.bin", gHii, gHiiSize);
	Out o;
	CHAR16 t[40];
	if (!oopen(&o, L"ifr.txt", 0)) {
		stamp(t, 40);
		outf(&o, "XPSBios %a export, %s. Every setting the firmware's setup forms describe, with its value now.\n", XPSBIOS_VERSION, t);
		outf(&o, "Firmware: %s, revision 0x%x\n", ST->FirmwareVendor, ST->FirmwareRevision);
		facts(&o, 1);
		outf(&o, "HII: %u bytes, %u package lists, %u form sets, %u forms, %u questions, %u options, %u variable stores\n\n",
		     (unsigned)gHiiSize, gX.npl, gX.nfs, gX.nf, gX.nq, gX.no, gX.nvs);
		for (UINT32 i = 0; i < gX.nvs; i++) {
			XVarStore *v = &gX.vs[i];
			outf(&o, "varstore %3u: id 0x%x %-24a %g size 0x%x kind 0x%x form set %u\n", i, v->id, v->name, &v->guid, v->size, v->kind, v->fs);
		}
		UINT32 lastfs = 0xFFFFFFFE, lastf = 0xFFFFFFFE;
		for (UINT32 i = 0; i < gX.nq; i++) {
			XQuestion *q = &gX.q[i];
			if (q->fs != lastfs) {
				lastfs = q->fs;
				if (q->fs < gX.nfs) outf(&o, "\n== Form set \"%s\" %g (strings: %a)\n", ifr_str(&gX, gX.fs[q->fs].pl, gX.fs[q->fs].title),
				                         &gX.fs[q->fs].guid, gX.pl[gX.fs[q->fs].pl].lang);
			}
			if (q->form != lastf) {
				lastf = q->form;
				if (q->form < gX.nf) outf(&o, "-- Form 0x%x \"%s\"\n", gX.f[q->form].id, ifr_str(&gX, q->pl, gX.f[q->form].title));
			}
			if (q->op == 0x02) {
				const CHAR16 *st = ifr_str(&gX, q->pl, q->prompt);
				UINTN k = 0;
				while (st[k] == ' ') k++;
				if (st[k]) outf(&o, "   [%s]\n", st);
				continue;
			}
			UINT64 v = 0;
			int hv = qval(q, &v);
			const CHAR16 *on = hv ? optname(q, v) : 0;
			if (q->vs != 0xFFFFFFFF)
				outf(&o, "   %-8a \"%s\"  %a 0x%x/%u", opname(q->op), ifr_str(&gX, q->pl, q->prompt),
				     gX.vs[q->vs].name[0] ? gX.vs[q->vs].name : "(store)", q->offset, q->size);
			else
				outf(&o, "   %-8a \"%s\"  (no storage)", opname(q->op), ifr_str(&gX, q->pl, q->prompt));
			if (hv) outf(&o, " = 0x%lx%a%s%a", v, on ? " \"" : "", on ? on : L"", on ? "\"" : "");
			if (q->hasdef) outf(&o, ", default 0x%lx", q->defval);
			if (q->op == 0x07) outf(&o, ", range %lu-%lu step %lu", q->min, q->max, q->step);
			if (q->hidden) outf(&o, "%a%a%a", q->hidden & 1 ? " [hidden]" : "", q->hidden & 2 ? " [greyed]" : "", q->hidden & 4 ? " [disabled]" : "");
			outf(&o, "  qid 0x%x\n", q->qid);
			if (q->nopt) {
				outf(&o, "            ");
				for (UINT32 k = 0; k < q->nopt; k++) {
					XOpt *op = &gX.o[q->opt0 + k];
					outf(&o, "%a0x%lx \"%s\"%a", k ? " | " : "", op->val, ifr_str(&gX, q->pl, op->str), op->flags & 0x10 ? "*" : "");
				}
				outf(&o, "\n");
			}
			const CHAR16 *h = ifr_str(&gX, q->pl, q->help);
			if (h[0]) outf(&o, "            help: %s\n", h);
		}
		ok &= !oclose(&o);
	} else ok = 0;
	/* the variables the forms use, raw */
	UINT32 nv = 0;
	for (UINT32 i = 0; i < gX.nvs; i++) {
		VarCache *c = vcache(i);
		if (!c || !c->d) continue;
		int dup = 0;
		for (UINT32 j = 0; j < i && !dup; j++)
			if (ifr_guid_eq(&gX.vs[j].guid, &gX.vs[i].guid) && !x_memcmp(gX.vs[j].name, gX.vs[i].name, 64)) dup = 1;
		if (dup) continue;
		CHAR16 fn[80];
		sfmt(fn, 80, "var-%a.bin", gX.vs[i].name);
		ok &= !fwrite_all(fn, c->d, c->n);
		nv++;
	}
	if (gSetup) ok &= !fwrite_all(L"setup.bin", gSetup, gSetupSize);
	UINTN nn = 0;
	ok &= !exportNvram(&nn);                           /* 1.2: everything Full Dump / RtcRw / ControlMsrE2 gave */
	ok &= !exportRtc();
	{ Out c; if (!oopen(&c, L"cpu.txt", 0)) { cpuText(&c, 0); ok &= !oclose(&c); } else ok = 0; }
	doCheck(1);
	color(ok ? EFI_LIGHTGREEN : EFI_LIGHTRED);
	pr("\n%a EFI\\OC\\dumps: ifr.txt (%u settings), hii.bin (%u bytes), %a%u var-*.bin, nvram-all.txt (%u variables), "
	   "rtc-cmos.bin, cpu.txt, bios-check.txt.\n",
	   ok ? "Saved in" : "Some files could not be written in", gX.nq, (unsigned)gHiiSize, gSetup ? "setup.bin, " : "", nv, (unsigned)nn);
	color(EFI_LIGHTGRAY);
}

/* ---- 1.2: settings by topic (owner) ------------------------------------------ */
typedef struct { const char *name, *what; UINT16 off[12]; } Topic;
static const Topic kTopics[] = {
	{"CPU and power", "CFG and overclocking lock, Speed Shift / SpeedStep, C-states, turbo, package C-state limit",
	 {0x109, 0x183, 0x0D8, 0x0D7, 0x0DA, 0x0DC, 0x111, 0x53E, 0}},
	{"Graphics", "memory for the Intel graphics, its idle state", {0x432, 0x433, 0x392, 0}},
	{"Sleep and wake", "DeepSx, what may wake the laptop (USB, Wi-Fi, LAN, AC, docks, S5), S3 allowed",
	 {0x531, 0xED3, 0xEC2, 0xEC3, 0x53C, 0x53D, 0x539, 0x532, 0x53A, 0xEBA, 0x11DA, 0x1203}},
	{"Thunderbolt and USB-C", "Thunderbolt on, its security level, wake from Thunderbolt, the 64-bit window",
	 {0xFE2, 0xFF5, 0xFF0, 0x437, 0}},
	{"PCIe and virtualization", "native ASPM, VT-x (Parallels), VT-d", {0x230, 0x170, 0x436, 0}},
};
#define NTOPIC (sizeof(kTopics) / sizeof(kTopics[0]))
static const Want *wantAt(UINT16 off) {
	for (UINTN i = 0; i < NWANT; i++) if (kWant[i].off == off) return &kWant[i];
	return 0;
}
static void doTopic(const Topic *t) {
	for (;;) {
		header(t->name);
		pr("%a.\n\n", t->what);
		WRes r[12];
		UINTN n = 0, nch = 0;
		for (UINTN i = 0; i < 12 && t->off[i]; i++) {
			const Want *w = wantAt(t->off[i]);
			if (!w) continue;
			r[n].w = w; r[n].q = 0; r[n].now = 0; r[n].have = 0; r[n].st = 0;
			wcheck(&r[n]);
			const CHAR16 *pn = r[n].q ? ifr_str(&gX, r[n].q->pl, r[n].q->prompt) : L"(no form)";
			const CHAR16 *a = r[n].q && r[n].have ? optname(r[n].q, r[n].now) : 0, *b = r[n].q ? optname(r[n].q, w->want) : 0;
			CHAR16 pt[40];
			UINTN k = 0, j = 0;
			while (pn[j] == ' ') j++;
			for (; pn[j] && k < 36; j++) pt[k++] = pn[j];
			pt[k] = 0;
			color(wcolor(r[n].st));
			if (r[n].have) pr("  %2u  %-36s %-16s", (unsigned)(n + 1), pt, a ? a : L"?");
			else pr("  %2u  %-36s %-16a", (unsigned)(n + 1), pt, "-");
			color(EFI_LIGHTGRAY);
			pr(" %a %s\n", r[n].st == W_OK ? "ok" : r[n].st == W_CHANGE ? "-> recommended" : wstname(r[n].st),
			   r[n].st == W_CHANGE && b ? b : L"");
			if (r[n].st == W_CHANGE) nch++;
			n++;
		}
		pr("\nNumber + Enter: open that setting (its help, every value the firmware allows, change it).\n");
		if (nch) pr("R + Enter: set the %u marked one(s) to the recommended value.  ", (unsigned)nch);
		pr("Esc: back\n> ");
		CHAR16 in[16];
		int l = readline(in, 16);
		if (l < 0) return;
		if (l == 1 && (in[0] == 'r' || in[0] == 'R') && nch) {
			char why[120];
			if (!guardOk(why, sizeof(why))) { color(EFI_LIGHTRED); pr("Nothing will be written: %a.\n", why); anykey(); continue; }
			Chg c[12];
			UINTN nc = 0;
			for (UINTN i = 0; i < n; i++)
				if (r[i].st == W_CHANGE) { c[nc].off = r[i].w->off; c[nc].size = 1; c[nc].val = r[i].w->want; nc++; }
			color(EFI_YELLOW);
			pr("Type Y to write %u value(s) (the whole Setup variable is saved first). Any other key cancels.\n", (unsigned)nc);
			EFI_INPUT_KEY k = key();
			color(EFI_LIGHTGRAY);
			if (k.UnicodeChar != 'Y' && k.UnicodeChar != 'y') { pr("Cancelled.\n"); anykey(); continue; }
			CHAR16 msg[300];
			int wr = writeVar("Setup", &gAmiSetup, c, nc, msg, 300);
			color(wr ? EFI_LIGHTRED : EFI_LIGHTGREEN);
			pr("%s\n", msg);
			anykey();
			continue;
		}
		UINT64 sel;
		if (parsenum(in, &sel) && sel >= 1 && sel <= n && r[sel - 1].q) editQ(r[sel - 1].q);
	}
}
static void doTopics(void) {
	if (!gIfrOk) { header("settings by topic"); color(EFI_LIGHTRED); pr("The firmware's setup forms could not be read (%r).\n", gHiiSt); anykey(); return; }
	for (;;) {
		header("settings by topic");
		for (UINTN i = 0; i < NTOPIC; i++) pr("  %u  %-24a %a\n", (unsigned)(i + 1), kTopics[i].name, kTopics[i].what);
		pr("  0  back\n\n> ");
		EFI_INPUT_KEY k = key();
		if (k.UnicodeChar == '0' || k.ScanCode == SCAN_ESC || k.UnicodeChar == 'q') return;
		if (k.UnicodeChar >= '1' && k.UnicodeChar < '1' + (CHAR16)NTOPIC) doTopic(&kTopics[k.UnicodeChar - '1']);
	}
}

/* ---- 1.2: the CPU's own registers (in place of ControlMsrE2): read only ---------------------------------------------- */
static void cpuText(Out *o, int toCon) {
	CHAR16 line[300];
#define CL(...) do { sfmt(line, 300, __VA_ARGS__); if (toCon) pr("%s\n", line); if (o) outf(o, "%s\n", line); } while (0)
	if (!msrok()) { CL("CPU registers: not an Intel Skylake / Kaby Lake - not read"); return; }
	UINT32 r[4];
	cpuid(1, r);
	CL("CPUID 1: %x (family %u model 0x%x stepping %u)", r[0], (r[0] >> 8) & 0xF, ((r[0] >> 4) & 0xF) | ((r[0] >> 12) & 0xF0), r[0] & 0xF);
	UINT64 e2 = rdmsr(0xE2), a0 = rdmsr(0x1A0), f3a = rdmsr(0x3A), tt = rdmsr(0x1A2), pi = rdmsr(0xCE);
	CL("MSR 0xE2  %lx  CFG lock %a, package C-state limit %u (0-8: C0 C2 C3 C6 C7 C7s C8 C9 C10)", e2,
	   (e2 >> 15) & 1 ? "LOCKED (macOS needs AppleXcpmCfgLock)" : "unlocked", (unsigned)(e2 & 0xF));
	UINT64 fx = rdmsr(0x194);                      /* 1.3 uv1: the setting's own help text names this register */
	CL("MSR 0x194 %lx  overclocking lock %a", fx, (fx >> 20) & 1 ? "ON (the voltage can't be changed)" : "off (macOS can lower the voltage)");
	CL("MSR 0x1A0 %lx  SpeedStep %a, turbo %a", a0, (a0 >> 16) & 1 ? "on" : "off", (a0 >> 38) & 1 ? "off" : "on");
	CL("MSR 0x3A  %lx  VMX (VT-x) %a, locked %a", f3a, (f3a >> 2) & 1 ? "allowed" : "off", f3a & 1 ? "yes" : "no");
	CL("MSR 0x1A2 %lx  TjMax %u C", tt, (unsigned)((tt >> 16) & 0xFF));
	CL("MSR 0xCE  %lx  ratios: max non-turbo %u, minimum %u (x100 MHz)", pi, (unsigned)((pi >> 8) & 0xFF), (unsigned)((pi >> 40) & 0xFF));
	UINT64 u = rdmsr(0x606), pl = rdmsr(0x610);
	unsigned pu = (unsigned)(u & 0xF);
	UINT64 p1 = pl & 0x7FFF, p2 = (pl >> 32) & 0x7FFF;
	CL("MSR 0x610 %lx  power limit 1 %lu.%02lu W %a, limit 2 %lu.%02lu W %a, %a (units 1/%u W)", pl,
	   (p1 >> pu), ((p1 & ((1u << pu) - 1)) * 100) >> pu, (pl >> 15) & 1 ? "on" : "off",
	   (p2 >> pu), ((p2 & ((1u << pu) - 1)) * 100) >> pu, (pl >> 47) & 1 ? "on" : "off", (pl >> 63) & 1 ? "LOCKED" : "not locked", 1u << pu);
	cpuid(6, r);
	if (!(r[0] & (1u << 7))) { CL("HWP (Speed Shift): not offered (CPUID 6 EAX %x)", r[0]); return; }
	UINT64 en = rdmsr(0x770);
	CL("MSR 0x770 %lx  HWP %a (the firmware's Speed Shift; macOS turns it on)", en, en & 1 ? "on" : "off");
	if (en & 1) {
		UINT64 cap = rdmsr(0x771), rq = rdmsr(0x774);
		CL("MSR 0x771 %lx  highest %u, guaranteed %u, most efficient %u, lowest %u (x100 MHz)", cap, (unsigned)(cap & 0xFF),
		   (unsigned)((cap >> 8) & 0xFF), (unsigned)((cap >> 16) & 0xFF), (unsigned)((cap >> 24) & 0xFF));
		CL("MSR 0x774 %lx  request: min %u, max %u, desired %u, EPP 0x%x (here, before macOS: the firmware's)", rq,
		   (unsigned)(rq & 0xFF), (unsigned)((rq >> 8) & 0xFF), (unsigned)((rq >> 16) & 0xFF), (unsigned)((rq >> 24) & 0xFF));
	}
#undef CL
}
static void doCpu(void) {
	header("the CPU's registers (read only)");
	Out o;
	int fo = oopen(&o, L"cpu.txt", 0);
	cpuText(fo ? 0 : &o, 1);
	if (!fo) oclose(&o);
	pr("\nSaved in EFI\\OC\\dumps\\cpu.txt. CFG lock and the C-state limit follow the BIOS settings (Settings by topic > "
	   "CPU and power); a full shutdown is needed after a change.\n");
}

/* ---- 1.2: every NVRAM variable and the RTC / CMOS bytes (in place of Full Dump and RtcRw) ---------------------------- */
static UINT8 inb(UINT16 p) { UINT8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static void outb(UINT16 p, UINT8 v) { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(p)); }
static int exportNvram(UINTN *count) {
	Out t;
	*count = 0;
	if (oopen(&t, L"nvram-all.txt", 0)) return 1;
	outf(&t, "XPSBios %a: every NVRAM variable the firmware lists now (name, GUID, attributes, size, first 32 bytes)\n\n", XPSBIOS_VERSION);
	CHAR16 *name = x_alloc(2048);
	UINT8 *buf = x_alloc(65536);
	if (!name || !buf) { x_free(name); x_free(buf); oclose(&t); return 1; }
	name[0] = 0;
	EFI_GUID g = {0};
	for (unsigned guard = 0; guard < 4000; guard++) {
		UINTN ns = 2048;
		EFI_STATUS s = RT->GetNextVariableName(&ns, name, &g);
		if (s) break;
		UINT32 a = 0;
		UINTN n = 65536;
		EFI_STATUS gs = RT->GetVariable(name, &g, &a, &n, buf);
		char at[24];
		if (gs) outf(&t, "%g %-36s  (%r, %lu bytes)\n", &g, name, gs, (UINT64)n);
		else {
			outf(&t, "%g %-36s %-9a %6lu ", &g, name, attrs(a, at), (UINT64)n);
			for (UINTN k = 0; k < n && k < 32; k++) outf(&t, "%02x", buf[k]);
			outf(&t, n > 32 ? "...\n" : "\n");
		}
		(*count)++;
	}
	x_free(name);
	x_free(buf);
	return oclose(&t);
}
static int exportRtc(void) {
	UINT8 b[256];
	for (unsigned i = 0; i < 128; i++) { outb(0x70, (UINT8)(i | (inb(0x70) & 0x80))); b[i] = inb(0x71); }
	for (unsigned i = 0; i < 128; i++) { outb(0x72, (UINT8)i); b[128 + i] = inb(0x73); }
	return fwrite_all(L"rtc-cmos.bin", b, 256);
}

static void doRestore(void) {
	header("restore a Setup backup");
	int last = 0;
	CHAR16 nm[48];
	for (unsigned n = 1; n < 1000; n++) {
		sfmt(nm, 48, "Setup-backup-%03u.bin", n);
		if (!fexists(nm)) break;
		last = (int)n;
	}
	if (!last) { pr("No backups yet (EFI\\OC\\dumps\\Setup-backup-NNN.bin is made before every write).\n"); anykey(); return; }
	pr("Backups 001 - %03d. 001 is the state before XPSBios ever wrote; %03d is the newest.\n", last, last);
	pr("Type a backup number and Enter (Esc goes back): ");
	CHAR16 in[8];
	UINT64 sel;
	if (readline(in, 8) <= 0 || !parsenum(in, &sel) || !sel || sel > (UINT64)last) return;
	sfmt(nm, 48, "Setup-backup-%03u.bin", (unsigned)sel);
	UINTN bn;
	UINT8 *b = fread_all(nm, &bn);
	if (!b || !gSetup || bn != gSetupSize) {
		color(EFI_LIGHTRED);
		pr("%s is %u bytes, the Setup variable %u: not restored.\n", nm, (unsigned)bn, (unsigned)gSetupSize);
		x_free(b);
		anykey();
		return;
	}
	UINTN diff = 0;
	for (UINTN i = 0; i < bn; i++) diff += b[i] != gSetup[i];
	pr("%s differs from Setup now in %u byte(s).\n", nm, (unsigned)diff);
	for (UINTN i = 0, shown = 0; i < bn && shown < 12; i++)
		if (b[i] != gSetup[i]) {
			XQuestion *q = qat(&gAmiSetup, "Setup", (UINT16)i);
			pr("  0x%04x  0x%02x -> 0x%02x  %s\n", (unsigned)i, gSetup[i], b[i], q ? ifr_str(&gX, q->pl, q->prompt) : L"");
			shown++;
		}
	if (!diff) { x_free(b); anykey(); return; }
	color(EFI_YELLOW);
	pr("Type Y to restore it (Setup now is saved first). Any other key cancels.\n");
	EFI_INPUT_KEY k = key();
	color(EFI_LIGHTGRAY);
	if (k.UnicodeChar != 'Y' && k.UnicodeChar != 'y') { x_free(b); pr("Cancelled.\n"); anykey(); return; }
	Chg *c = x_alloc(diff * sizeof(Chg));
	UINTN nc = 0;
	if (c) for (UINTN i = 0; i < bn; i++) if (b[i] != gSetup[i]) { c[nc].off = (UINT16)i; c[nc].size = 1; c[nc].val = b[i]; nc++; }
	CHAR16 msg[300];
	int r = c ? writeVar("Setup", &gAmiSetup, c, nc, msg, 300) : -1;
	if (!c) sfmt(msg, 300, "Out of memory. Nothing was written.");
	color(r ? EFI_LIGHTRED : EFI_LIGHTGREEN);
	pr("%s\n", msg);
	x_free(c);
	x_free(b);
	anykey();
}

static void menu(void) {
	for (;;) {
		header("Dell XPS 15 9550 BIOS settings, checked against the firmware's own setup forms");
		facts(0, 1);
		pr("\n  1  Check     the recommended settings: firmware's name, now, recommended (saves bios-check.txt)\n");
		pr("  2  Apply     write every recommended value the firmware's forms confirm (backup first)\n");
		pr("  3  Topics    CPU and power, graphics, sleep and wake, Thunderbolt, PCIe / VT: see and change by topic\n");
		pr("  4  Browse    every setting the forms describe, hidden ones too; search, change one (backup first)\n");
		pr("  5  CPU       the processor's own registers: CFG lock, C-state limit, SpeedStep, VT-x, power limits, HWP\n");
		pr("  6  Export    everything to EFI\\OC\\dumps: forms, variables, all NVRAM, RTC / CMOS, CPU registers\n");
		pr("  7  Restore   put a saved Setup backup back\n");
		pr("  0  Quit\n\n> ");
		EFI_INPUT_KEY k = key();
		CHAR16 c = k.UnicodeChar;
		if (c == '0' || c == 'q' || k.ScanCode == SCAN_ESC) return;
		if (c == '1') { doCheck(0); anykey(); }
		else if (c == '2') doApply();
		else if (c == '3') doTopics();
		else if (c == '4') doBrowse();
		else if (c == '5') { doCpu(); anykey(); }
		else if (c == '6') { doExport(0); anykey(); }
		else if (c == '7') doRestore();
	}
}

#ifdef XPSBIOS_TEST
/* QEMU test build only: an AMI-shaped Setup variable and form set (test/mkpkg.py), so every path can run */
#ifdef XPSBIOS_REAL
#include "test/test_real.h"                        /* the owner's own export (test/mkreal.py), never shipped */
#else
#include "test/test_pkg.h"
#endif
static void testInject(void) {
	if (gSmbiosDell == 1 || hasw((const CHAR16 *)ST->FirmwareVendor, "Dell", 4)) return;   /* never on the real machine */
	if (!gSetup)
		pr("test: Setup created: %r\n", RT->SetVariable(L"Setup", &gAmiSetup, 7, sizeof(kTestSetup), (VOID *)kTestSetup));
	EFI_HII_DATABASE_PROTOCOL *db = 0;
	VOID *h = 0;
	if (!BS->LocateProtocol(&gHiiDb, 0, (VOID **)&db) && db) {
		EFI_STATUS (EFIAPI *np)(EFI_HII_DATABASE_PROTOCOL *, const VOID *, EFI_HANDLE, VOID **) = (VOID *)db->NewPackageList;
#ifdef XPSBIOS_REAL
		for (int i = 0; i < REAL_LISTS; i++)
			pr("test: forms %d added: %r\n", i, np(db, kRealLists[i], 0, &h));
#else
		pr("test: forms added: %r\n", np(db, kTestPkg, 0, &h));
#endif
	}
	ifr_free(&gX);
	x_free(gHii);
	gHii = 0;
	gIfrOk = 0;
	loadSetup();
	loadHii();
}
#endif

/* argument words from the load options (OpenCore: just the Arguments; the shell: the whole command line) */
static int hasArg(const CHAR16 *opt, UINTN n, const char *w) {
	UINTN wl = alen(w);
	for (UINTN i = 0; i < n; i++) {
		if (i && opt[i - 1] != ' ') continue;
		UINTN k = 0;
		while (k < wl && i + k < n && lc(opt[i + k]) == (CHAR16)w[k]) k++;
		if (k == wl && (i + k == n || opt[i + k] == ' ' || !opt[i + k])) return 1;
	}
	return 0;
}

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st) {
	ST = st;
	BS = st->BootServices;
	RT = st->RuntimeServices;
	Img = image;
	BS->SetWatchdogTimer(0, 0, 0, 0);
	UINTN c = 0, r = 0;
	if (!ST->ConOut->QueryMode(ST->ConOut, (UINTN)ST->ConOut->Mode->Mode, &c, &r) && c >= 40 && r >= 10) { Cols = c; Rows = r; }
	ST->ConOut->EnableCursor(ST->ConOut, 1);
	EFI_LOADED_IMAGE_PROTOCOL *li = 0;
	EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = 0;
	if (!BS->HandleProtocol(image, &gLoadedImage, (VOID **)&li) && li &&
	    !BS->HandleProtocol(li->DeviceHandle, &gSfs, (VOID **)&fs) && fs)
		fs->OpenVolume(fs, &Root);
	cls();
	pr("XPSBios %a: reading the firmware's setup forms...\n", XPSBIOS_VERSION);
	smbios();
	loadSetup();
	loadHii();
#ifdef XPSBIOS_TEST
	testInject();
#endif
	const CHAR16 *opt = li ? li->LoadOptions : 0;
	UINTN on = li && li->LoadOptions ? li->LoadOptionsSize / 2 : 0;
	if (opt && hasArg(opt, on, "export")) { doExport(0); anykey(); }
	else if (opt && hasArg(opt, on, "check")) { doCheck(0); anykey(); }
	else if (opt && hasArg(opt, on, "cpu")) { doCpu(); anykey(); }
	else if (opt && hasArg(opt, on, "apply")) { doCheck(0); anykey(); doApply(); }
	else menu();
	if (!Root) { pr("\nNote: the tool's own disk was not found, so nothing could be saved.\n"); }
	if (Root) Root->Close(Root);
	cls();
	return EFI_SUCCESS;
}
