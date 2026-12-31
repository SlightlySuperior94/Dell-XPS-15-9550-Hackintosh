/* host_ifr.c - the IFR reader on a desktop: host_ifr hii.bin [Setup-var.bin] -> question list (for tests / analysis) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ifr.h"
void *x_alloc(UINTN n) { return malloc(n ? n : 1); }
void x_free(void *p) { free(p); }
void x_memcpy(void *d, const void *s, UINTN n) { memcpy(d, s, n); }
void x_memset(void *d, int c, UINTN n) { memset(d, c, n); }
int x_memcmp(const void *a, const void *b, UINTN n) { return memcmp(a, b, n); }
static void u8(const CHAR16 *s) {
	for (; *s; s++) {
		unsigned c = *s;
		if (c < 0x80) putchar(c);
		else if (c < 0x800) { putchar(0xC0 | (c >> 6)); putchar(0x80 | (c & 0x3F)); }
		else { putchar(0xE0 | (c >> 12)); putchar(0x80 | ((c >> 6) & 0x3F)); putchar(0x80 | (c & 0x3F)); }
	}
}
static unsigned char *rd(const char *f, size_t *n) {
	FILE *fp = fopen(f, "rb");
	if (!fp) return 0;
	fseek(fp, 0, SEEK_END); *n = ftell(fp); fseek(fp, 0, SEEK_SET);
	unsigned char *b = malloc(*n);
	if (fread(b, 1, *n, fp) != *n) { fclose(fp); free(b); return 0; }
	fclose(fp);
	return b;
}
int main(int argc, char **argv) {
	size_t n, vn = 0;
	unsigned char *b = argc > 1 ? rd(argv[1], &n) : 0, *var = argc > 2 ? rd(argv[2], &vn) : 0;
	const char *want = argc > 3 ? argv[3] : "Setup";
	if (!b) { fprintf(stderr, "usage: host_ifr hii.bin [var.bin [varname]]\n"); return 2; }
	XIfr x;
	ifr_parse(&x, b, n);
	printf("lists %u formsets %u forms %u questions %u options %u varstores %u bad %u\n", x.npl, x.nfs, x.nf, x.nq, x.no, x.nvs, x.badpkg);
	for (unsigned i = 0; i < x.nvs; i++)
		printf("vs %u id %x '%s' size %x kind %x fs %u\n", i, x.vs[i].id, x.vs[i].name, x.vs[i].size, x.vs[i].kind, x.vs[i].fs);
	for (unsigned i = 0; i < x.nq; i++) {
		XQuestion *q = &x.q[i];
		printf("%02x %-20s", q->op, q->vs != 0xFFFFFFFF ? x.vs[q->vs].name : "-");
		printf(" %04x/%u h%u ", q->offset, q->size, q->hidden);
		u8(ifr_str(&x, q->pl, q->prompt));
		if (var && q->vs != 0xFFFFFFFF && !strcmp(x.vs[q->vs].name, want) && q->size && q->size <= 8 && q->offset + q->size <= vn) {
			unsigned long long v = 0;
			for (unsigned k = 0; k < q->size; k++) v |= (unsigned long long)var[q->offset + k] << (8 * k);
			printf(" = %llx", v);
		}
		for (unsigned k = 0; k < q->nopt; k++) { printf(k ? " | " : "  ["); printf("%llx ", (unsigned long long)x.o[q->opt0 + k].val); u8(ifr_str(&x, q->pl, x.o[q->opt0 + k].str)); }
		if (q->nopt) printf("]");
		if (q->hasdef) printf(" def %llx", (unsigned long long)q->defval);
		printf("\n");
	}
	ifr_free(&x);
	return 0;
}
