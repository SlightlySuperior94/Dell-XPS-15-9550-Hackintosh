/*
 * ifr.h - reads the firmware's HII database export (EFI_HII_DATABASE_PROTOCOL.ExportPackageLists, all lists) and
 * lists every setup question the forms describe: prompt, help, variable store, offset, size, options, default,
 * whether a suppressif / grayoutif / disableif scope hides it. Portable C: XPSBios.efi and the host test tool share it.
 * Opcodes and layouts: UEFI specification 2.x, chapter 33 (HII), "IFR" opcodes.
 */
#ifndef XPS_IFR_H
#define XPS_IFR_H
#include "efi.h"

typedef struct { UINT16 id, size; EFI_GUID guid; char name[64]; UINT8 kind; UINT32 fs; } XVarStore;
typedef struct { UINT64 val; UINT16 str; UINT8 flags; } XOpt;   /* flags 0x10 default, 0x20 manufacturing default */
typedef struct {
	UINT8 op;                 /* 0x05 one-of, 0x06 checkbox, 0x07 numeric, 0x1C string, 0x23 ordered list,
	                             0x08 password, 0x02 subtitle (a heading, no storage) */
	UINT8 size;               /* bytes in the variable (0: none) */
	UINT8 flags;              /* the opcode's own flags byte */
	UINT8 hidden;             /* bit 0 inside suppressif, bit 1 grayoutif, bit 2 disableif */
	UINT16 prompt, help, qid, offset;
	UINT32 vs;                /* index into vs[], or 0xFFFFFFFF */
	UINT64 min, max, step;
	UINT32 opt0, nopt;
	UINT64 defval;
	UINT8 hasdef;
	UINT32 form, fs, pl;      /* form, formset, package list (strings) */
} XQuestion;
typedef struct { UINT16 id, title; UINT32 fs; } XForm;
typedef struct { EFI_GUID guid; UINT16 title; UINT32 pl; } XFormSet;
typedef struct { CHAR16 **s; UINT32 n; char lang[16]; } XStrings;

typedef struct {
	XQuestion *q; UINT32 nq, cq;
	XOpt *o; UINT32 no, co;
	XVarStore *vs; UINT32 nvs, cvs;
	XForm *f; UINT32 nf, cf;
	XFormSet *fs; UINT32 nfs, cfs;
	XStrings *pl; UINT32 npl, cpl;
	UINT32 badpkg;            /* form packages that ended early (bad length) */
} XIfr;

/* supplied by the program */
void *x_alloc(UINTN n);
void x_free(void *p);
void x_memcpy(void *d, const void *s, UINTN n);
void x_memset(void *d, int c, UINTN n);
int x_memcmp(const void *a, const void *b, UINTN n);

int ifr_parse(XIfr *x, const UINT8 *buf, UINTN len);       /* 0 ok */
void ifr_free(XIfr *x);
const CHAR16 *ifr_str(const XIfr *x, UINT32 pl, UINT16 id);   /* never NULL ("" when unknown) */
int ifr_guid_eq(const EFI_GUID *a, const EFI_GUID *b);
#endif
