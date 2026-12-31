/* 1.7: steps 19-20 on the XPS and its sisters with a model 8042: quiet, with keys, on a Dell and (counter-check) as if not a Dell */
#define main xps_main
#include "xps.c"
#undef main
int main(void) { static F top, dir; static u8 bs[4096]; static SYSTEM_TABLE st; static struct { void *a, *b; } co; setup(&top); setup(&dir); gDir = &dir.p; gTop = &top.p; gStall = (STALL)m_stall; gST = &st; st.BS = (void *)bs; for (int i = 0; i < 60; i++) st.BS->f[i] = (void *)none;
    st.BS->f[0] = (void *)m_rtpl; st.BS->f[1] = (void *)m_dtpl; co.b = (void *)cprint; st.ConOut = con = (void *)&co; setvbuf(stdout, 0, 2, 0); int fail = 0;
    for (int c = 0; c < 4; c++) { clean(); machine(); gDell = c != 3; keyson = c & 1; kh = kt = 0; kaux = 0; bad = 0; printf("-- %s, %s keys\n", c == 3 ? "NOT marked as a Dell" : "XPS 15 9550", keyson ? "with" : "no"); if (c == 2) keyson = 0;
        ps2(); ps2mux(1); F *f = find("media-keys.txt"); printf("%d pointer-side bytes, %d bad, media-keys.txt %d bytes\n", kaux, bad, f ? (int)f->l : -1); if (c == 1 && f) printf("%.*s\n", (int)f->l > 1900 ? 1900 : (int)f->l, (char *)f->d); if (c == 3 ? !kaux : bad || kaux) fail = 1; }
    static const struct { int k; u16 id; const char *n; } sc[] = {{1, 0x4601, "SMSC"}, {1, 0x8601, "SMSC"}, {2, 0x8512, "ITE"}, {3, 0x8521, "Winbond"}, {0, 0, "nothing there"}, {4, 0xFC11, "Winbond / Nuvoton"}, {4, 0x8512, "ITE"}, {4, 0x8570, "ITE"}};
    for (int c = 0; c < 8; c++) { clean(); machine(); dev(0, 31, 0)->c[0x82] |= 0; *(u16 *)(void *)&((u8 *)dev(0, 31, 0)->c)[0x82] = 0x1000; sk = sc[c].k; sid = sc[c].id; sopen = sk == 4; bad = 0; superio(); if (sk == 4) sopen = !sopen;        /* 4: always open, as laptop controllers are */ F *f = find("superio.txt"); int hit = 0; const char *q = sc[c].n; int l = 0; while (q[l]) l++;
        for (u32 i = 0; f && i + l <= f->l; i++) { int j = 0; while (j < l && f->d[i + j] == q[j]) j++; if (j == l) hit = 1; } printf("Super I/O model %d id %04x: named %s %s, left %s, %d bad\n", sk, sid, q, hit ? "yes" : "NO", sopen ? "OPEN" : "closed", bad); if (!hit || sopen || bad) fail = 1; }
    printf(fail ? "BAD\n" : "ALL OK\n"); return fail; }
