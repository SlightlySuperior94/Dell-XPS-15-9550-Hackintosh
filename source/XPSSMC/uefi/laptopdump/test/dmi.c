#define main xps_main
#include "xps.c"
#undef main
int main(void) { static F top, dir; setup(&top); setup(&dir); gDir = &dir.p; gTop = &top.p; clean(); gDell = 1; static u8 t[] = {0xB2, 20, 0, 0xB2, 0x51, 0xE0, 11, 0, 0x5F, 0xE0, 10, 0, 0x57, 0, 0x13, 0, 9, 9, 0xFF, 0xFF, 0, 0, 0xB1, 12, 0, 0xB1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 127, 4, 0, 0, 0, 0};
    dell_smbios(t, sizeof t); F *f = find("dell-smbios.txt"); printf("%.*s\n", f ? (int)f->l : 0, f ? (char *)f->d : ""); return 0; }
