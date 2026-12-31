/* names.c: is every file name this tool writes on the list in ld17r.inc (kNames)? Reads names from stdin, one a line, relative to a dump
   folder (acpi/01-DSDT-X.aml), and prints those that would stay behind. names.sh feeds it the names in the sources and in dump folders */
#define main hmain
#include "hist.c"
#undef main
int main(void) { char t[300]; int n = 0, bad = 0;
    while (fgets(t, sizeof t, stdin)) { t[strcspn(t, "\r\n")] = 0; if (!*t) continue; char *s = strrchr(t, '/'); u16 w[300]; u32 at = 15; const char *f = s ? s + 1 : t;
        for (u32 i = 0; i < 15; i++) gRp[i] = '0'; if (s) { gRp[at++] = '\\'; for (char *p = t; p < s; p++) gRp[at++] = (u8)*p; } gRp[at] = 0;
        u32 k = 0; for (; f[k]; k++) w[k] = (u8)f[k]; w[k] = 0; n++; if (!mine(w, 0, at)) { bad++; printf("not on the list: %s\n", t); }
        if (s) { *s = 0; for (k = 0; t[k]; k++) w[k] = (u8)t[k]; w[k] = 0; if (!mine(w, 1, 15)) { bad++; printf("folder not on the list: %s\n", t); } } }
    printf("%d names, %d not on the list\n", n, bad); return bad != 0; }
