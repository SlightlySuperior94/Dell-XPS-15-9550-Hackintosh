/*
 * ifr.c - HII package lists -> strings and setup questions (see ifr.h)
 */
#include "ifr.h"

#define RD16(p) ((UINT16)((p)[0] | ((p)[1] << 8)))
#define RD32(p) ((UINT32)((p)[0] | ((p)[1] << 8) | ((p)[2] << 16) | ((UINT32)(p)[3] << 24)))

static UINT64 rdn(const UINT8 *p, unsigned n) {
	UINT64 v = 0;
	for (unsigned i = 0; i < n; i++)
		v |= (UINT64)p[i] << (8 * i);
	return v;
}

int ifr_guid_eq(const EFI_GUID *a, const EFI_GUID *b) { return !x_memcmp(a, b, sizeof(EFI_GUID)); }

/* grow an array of elements of size es to hold one more; returns the new element (zeroed) or NULL */
static void *grow(void **arr, UINT32 *n, UINT32 *cap, UINTN es) {
	if (*n == *cap) {
		UINT32 nc = *cap ? *cap * 2 : 64;
		void *na = x_alloc((UINTN)nc * es);
		if (!na)
			return 0;
		if (*arr) {
			x_memcpy(na, *arr, (UINTN)*n * es);
			x_free(*arr);
		}
		*arr = na;
		*cap = nc;
	}
	void *e = (UINT8 *)*arr + (UINTN)*n * es;
	x_memset(e, 0, es);
	(*n)++;
	return e;
}
#define GROW(x, arr, n, cap) grow((void **)&(x)->arr, &(x)->n, &(x)->cap, sizeof(*(x)->arr))

static const CHAR16 kEmpty[1] = {0};

const CHAR16 *ifr_str(const XIfr *x, UINT32 pl, UINT16 id) {
	if (pl >= x->npl || !id || id >= x->pl[pl].n || !x->pl[pl].s[id])
		return kEmpty;
	return x->pl[pl].s[id];
}

static int setstr(XStrings *t, UINT32 id, CHAR16 *s) {
	if (id >= 0x10000)
		return -1;
	if (id >= t->n) {
		UINT32 nn = t->n ? t->n : 256;
		while (nn <= id)
			nn *= 2;
		CHAR16 **na = x_alloc((UINTN)nn * sizeof(CHAR16 *));
		if (!na)
			return -1;
		x_memset(na, 0, (UINTN)nn * sizeof(CHAR16 *));
		if (t->s) {
			x_memcpy(na, t->s, (UINTN)t->n * sizeof(CHAR16 *));
			x_free(t->s);
		}
		t->s = na;
		t->n = nn;
	}
	if (t->s[id])
		x_free(t->s[id]);
	t->s[id] = s;
	return 0;
}

/* a UCS-2 string at p (maybe unaligned) up to end; returns bytes used including the terminator, 0 when cut off */
static UINTN ucs2(const UINT8 *p, const UINT8 *end, CHAR16 **out) {
	UINTN n = 0;
	while (p + 2 * n + 1 < end && RD16(p + 2 * n))
		n++;
	if (p + 2 * n + 1 >= end)
		return 0;
	CHAR16 *s = x_alloc((n + 1) * 2);
	if (s) {
		for (UINTN i = 0; i < n; i++)
			s[i] = RD16(p + 2 * i);
		s[n] = 0;
	}
	*out = s;
	return 2 * (n + 1);
}

static UINTN scsu(const UINT8 *p, const UINT8 *end, CHAR16 **out) {   /* plain 8-bit (no SCSU tags in practice) */
	UINTN n = 0;
	while (p + n < end && p[n])
		n++;
	if (p + n >= end)
		return 0;
	CHAR16 *s = x_alloc((n + 1) * 2);
	if (s) {
		for (UINTN i = 0; i < n; i++)
			s[i] = p[i];
		s[n] = 0;
	}
	*out = s;
	return n + 1;
}

/* EFI_HII_STRING_PACKAGE_HDR: Header(4) HdrSize(4) StringInfoOffset(4) LanguageWindow[16](32) LanguageName(2) Language[] */
static void strings(XStrings *t, const UINT8 *pk, UINT32 len) {
	if (len < 46)
		return;
	UINT32 info = RD32(pk + 8);
	if (info >= len)
		return;
	const UINT8 *p = pk + info, *end = pk + len;
	UINT32 id = 1;
	while (p < end) {
		UINT8 bt = *p++;
		CHAR16 *s = 0;
		UINTN u;
		UINT16 cnt;
		switch (bt) {
		case 0x00:                                   /* SIBT_END */
			return;
		case 0x10:                                   /* SIBT_STRING_SCSU */
			if (!(u = scsu(p, end, &s))) return;
			setstr(t, id++, s);
			p += u;
			break;
		case 0x11:                                   /* SIBT_STRING_SCSU_FONT */
			p++;
			if (!(u = scsu(p, end, &s))) return;
			setstr(t, id++, s);
			p += u;
			break;
		case 0x12: case 0x13:                        /* SIBT_STRINGS_SCSU(_FONT) */
			if (bt == 0x13) p++;
			if (p + 2 > end) return;
			cnt = RD16(p);
			p += 2;
			while (cnt--) {
				if (!(u = scsu(p, end, &s))) return;
				setstr(t, id++, s);
				p += u;
			}
			break;
		case 0x14:                                   /* SIBT_STRING_UCS2 */
			if (!(u = ucs2(p, end, &s))) return;
			setstr(t, id++, s);
			p += u;
			break;
		case 0x15:                                   /* SIBT_STRING_UCS2_FONT */
			p++;
			if (!(u = ucs2(p, end, &s))) return;
			setstr(t, id++, s);
			p += u;
			break;
		case 0x16: case 0x17:                        /* SIBT_STRINGS_UCS2(_FONT) */
			if (bt == 0x17) p++;
			if (p + 2 > end) return;
			cnt = RD16(p);
			p += 2;
			while (cnt--) {
				if (!(u = ucs2(p, end, &s))) return;
				setstr(t, id++, s);
				p += u;
			}
			break;
		case 0x20:                                   /* SIBT_DUPLICATE: same text as StringId */
			if (p + 2 > end) return;
			{
				UINT16 from = RD16(p);
				const CHAR16 *src = from < t->n && t->s[from] ? t->s[from] : 0;
				CHAR16 *c = 0;
				if (src) {
					UINTN n = 0;
					while (src[n]) n++;
					c = x_alloc((n + 1) * 2);
					if (c) x_memcpy(c, src, (n + 1) * 2);
				}
				setstr(t, id++, c);
			}
			p += 2;
			break;
		case 0x21:                                   /* SIBT_SKIP2 */
			if (p + 2 > end) return;
			id += RD16(p);
			p += 2;
			break;
		case 0x22:                                   /* SIBT_SKIP1 */
			if (p + 1 > end) return;
			id += *p++;
			break;
		case 0x30:                                   /* SIBT_EXT1: BlockType2, Length(1) - whole block */
			if (p + 2 > end || p[1] < 3) return;
			p += p[1] - 1;
			break;
		case 0x31:                                   /* SIBT_EXT2 */
			if (p + 3 > end || RD16(p + 1) < 4) return;
			p += RD16(p + 1) - 1;
			break;
		case 0x32:                                   /* SIBT_EXT4 */
			if (p + 5 > end || RD32(p + 1) < 6) return;
			p += RD32(p + 1) - 1;
			break;
		default:                                     /* unknown block: stop rather than misnumber */
			return;
		}
	}
}

/* language of a string package: ASCII after the fixed header (offset 46) */
static void lang(const UINT8 *pk, UINT32 len, char *out, UINTN n) {
	UINTN i = 0;
	for (const UINT8 *p = pk + 46; p < pk + len && *p && i + 1 < n; p++)
		out[i++] = (char)*p;
	out[i] = 0;
}

static int langscore(const char *l) {                 /* en-US best, then any en, then anything */
	if (l[0] == 'e' && l[1] == 'n' && l[2] == '-' && l[3] == 'U' && l[4] == 'S' && !l[5]) return 3;
	if (l[0] == 'e' && l[1] == 'n') return 2;
	return 1;
}

static int qop(UINT8 op) {
	return op == 0x05 || op == 0x06 || op == 0x07 || op == 0x1C || op == 0x23 || op == 0x08;
}

static void forms(XIfr *x, UINT32 pl, const UINT8 *pk, UINT32 len) {
	const UINT8 *p = pk + 4, *end = pk + len;
	UINT8 sop[128], shide[128];
	UINT32 sq[128];
	int sp = 0;
	UINT32 curfs = 0xFFFFFFFF, curform = 0xFFFFFFFF;
	while (p + 2 <= end) {
		UINT8 op = p[0], l = p[1] & 0x7F, scope = p[1] >> 7;
		if (l < 2 || p + l > end) {
			x->badpkg++;
			return;
		}
		UINT32 newq = 0xFFFFFFFF;
		UINT8 hide = 0;
		for (int i = 0; i < sp; i++)
			hide |= shide[i];
		UINT32 inq = 0xFFFFFFFF;                     /* innermost open question */
		for (int i = sp - 1; i >= 0; i--)
			if (sq[i] != 0xFFFFFFFF) { inq = sq[i]; break; }
		if (op == 0x0E && l >= 22) {                 /* FORM_SET */
			XFormSet *f = GROW(x, fs, nfs, cfs);
			if (f) {
				x_memcpy(&f->guid, p + 2, 16);
				f->title = RD16(p + 18);
				f->pl = pl;
				curfs = x->nfs - 1;
			}
		} else if (op == 0x01 && l >= 6) {           /* FORM */
			XForm *f = GROW(x, f, nf, cf);
			if (f) {
				f->id = RD16(p + 2);
				f->title = RD16(p + 4);
				f->fs = curfs;
				curform = x->nf - 1;
			}
		} else if ((op == 0x24 && l >= 22) || (op == 0x26 && l >= 20) || (op == 0x25 && l >= 20)) {
			XVarStore *v = GROW(x, vs, nvs, cvs);   /* VARSTORE, VARSTORE_EFI, VARSTORE_NAME_VALUE */
			if (v) {
				const UINT8 *nm = 0;
				v->kind = op;
				v->fs = curfs;
				if (op == 0x24) {
					x_memcpy(&v->guid, p + 2, 16);
					v->id = RD16(p + 18);
					v->size = RD16(p + 20);
					nm = p + 22;
				} else {
					v->id = RD16(p + 2);
					x_memcpy(&v->guid, p + 4, 16);
					if (op == 0x26 && l >= 26) {
						v->size = RD16(p + 24);
						nm = p + 26;
					}
				}
				UINTN i = 0;
				if (nm)
					while (nm + i < p + l && nm[i] && i + 1 < sizeof(v->name)) {
						v->name[i] = (char)nm[i];
						i++;
					}
				v->name[i] = 0;
			}
		} else if ((qop(op) && l >= 13) || (op == 0x02 && l >= 6)) {
			XQuestion *q = GROW(x, q, nq, cq);
			if (q) {
				q->op = op;
				q->prompt = RD16(p + 2);
				q->help = RD16(p + 4);
				q->vs = 0xFFFFFFFF;
				q->form = curform;
				q->fs = curfs;
				q->pl = pl;
				q->hidden = hide;
				if (op != 0x02) {
					q->qid = RD16(p + 6);
					UINT16 vsid = RD16(p + 8);
					q->offset = RD16(p + 10);
					if (vsid)
						for (UINT32 i = x->nvs; i-- > 0;)
							if (x->vs[i].id == vsid && x->vs[i].fs == curfs) { q->vs = i; break; }
					if (l > 13)
						q->flags = p[13];
					if ((op == 0x05 || op == 0x07) && l >= 14) {
						unsigned n = 1u << (q->flags & 3);
						q->size = (UINT8)n;
						if (l >= 14 + 3 * n) {
							q->min = rdn(p + 14, n);
							q->max = rdn(p + 14 + n, n);
							q->step = rdn(p + 14 + 2 * n, n);
						}
					} else if (op == 0x06) {
						q->size = 1;
						q->hasdef = 1;                   /* EFI_IFR_CHECKBOX_DEFAULT bit, else off */
						q->defval = q->flags & 1;
						q->max = 1;
					} else if (op == 0x1C && l >= 15) {
						q->size = (UINT8)(p[14] * 2 > 255 ? 255 : p[14] * 2);
					} else if (op == 0x08 && l >= 17) {
						UINT16 mx = RD16(p + 15);
						q->size = (UINT8)(mx * 2 > 255 ? 255 : mx * 2);
					} else if (op == 0x23 && l >= 15) {
						q->size = p[13];                 /* containers; element size from the options */
						q->flags = p[14];
					}
				}
				newq = x->nq - 1;
			}
		} else if (op == 0x09 && l >= 7 && inq != 0xFFFFFFFF) {   /* ONE_OF_OPTION */
			XQuestion *q = &x->q[inq];
			XOpt *o = GROW(x, o, no, co);
			if (o) {
				UINT8 t = p[5];
				unsigned n = t == 0 ? 1 : t == 1 ? 2 : t == 2 ? 4 : t == 3 ? 8 : t == 4 ? 1 : 0;
				o->str = RD16(p + 2);
				o->flags = p[4];
				o->val = n && l >= 6 + n ? rdn(p + 6, n) : 0;
				if (!q->nopt) {
					q->opt0 = x->no - 1;
					if (q->op == 0x23 && n && (UINTN)q->size * n < 256)   /* ordered list: containers x element */
						q->size = (UINT8)(q->size * n);
				}
				q->nopt++;
				if ((o->flags & 0x10) && !q->hasdef) {
					q->hasdef = 1;
					q->defval = o->val;
				}
			}
		} else if (op == 0x5B && l >= 6 && inq != 0xFFFFFFFF) {   /* DEFAULT (standard default id 0) */
			XQuestion *q = &x->q[inq];
			UINT8 t = p[4];
			unsigned n = t == 0 ? 1 : t == 1 ? 2 : t == 2 ? 4 : t == 3 ? 8 : t == 4 ? 1 : 0;
			if (RD16(p + 2) == 0 && n && l >= 5 + n) {
				q->hasdef = 1;
				q->defval = rdn(p + 5, n);
			}
		}
		if (op == 0x29) {                            /* END */
			if (sp > 0)
				sp--;
		} else if (scope) {
			if (sp < 128) {
				sop[sp] = op;
				sq[sp] = newq;
				shide[sp] = op == 0x0A ? 1 : op == 0x19 ? 2 : op == 0x30 ? 4 : 0;
				sp++;
			} else {
				x->badpkg++;
				return;
			}
		}
		p += l;
	}
	(void)sop;
}

int ifr_parse(XIfr *x, const UINT8 *buf, UINTN len) {
	x_memset(x, 0, sizeof(*x));
	const UINT8 *p = buf, *end = buf + len;
	while (p + 20 <= end) {                          /* EFI_HII_PACKAGE_LIST_HEADER: GUID, PackageLength */
		UINT32 plen = RD32(p + 16);
		if (plen < 20 || p + plen > end)
			break;
		XStrings *t = GROW(x, pl, npl, cpl);
		if (!t)
			return -1;
		UINT32 pli = x->npl - 1;
		/* pass 1: the string package in the best language */
		const UINT8 *best = 0;
		UINT32 bestlen = 0;
		int bests = 0;
		for (const UINT8 *k = p + 20; k + 4 <= p + plen;) {
			UINT32 h = RD32(k), kl = h & 0xFFFFFF;
			UINT8 ty = (UINT8)(h >> 24);
			if (kl < 4 || k + kl > p + plen)
				break;
			if (ty == 0x04) {
				char lg[16];
				lang(k, kl, lg, sizeof(lg));
				int sc = langscore(lg);
				if (sc > bests) {
					bests = sc;
					best = k;
					bestlen = kl;
					x_memcpy(t->lang, lg, sizeof(t->lang));
				}
			}
			if (ty == 0xDF)
				break;
			k += kl;
		}
		if (best)
			strings(&x->pl[pli], best, bestlen);
		/* pass 2: the forms */
		for (const UINT8 *k = p + 20; k + 4 <= p + plen;) {
			UINT32 h = RD32(k), kl = h & 0xFFFFFF;
			UINT8 ty = (UINT8)(h >> 24);
			if (kl < 4 || k + kl > p + plen)
				break;
			if (ty == 0x02)
				forms(x, pli, k, kl);
			if (ty == 0xDF)
				break;
			k += kl;
		}
		p += plen;
	}
	return 0;
}

void ifr_free(XIfr *x) {
	for (UINT32 i = 0; i < x->npl; i++) {
		for (UINT32 j = 0; j < x->pl[i].n; j++)
			if (x->pl[i].s[j])
				x_free(x->pl[i].s[j]);
		if (x->pl[i].s)
			x_free(x->pl[i].s);
	}
	if (x->pl) x_free(x->pl);
	if (x->q) x_free(x->q);
	if (x->o) x_free(x->o);
	if (x->vs) x_free(x->vs);
	if (x->f) x_free(x->f);
	if (x->fs) x_free(x->fs);
	x_memset(x, 0, sizeof(*x));
}
