import re,sys
src,out=sys.argv[1:3]
L=open(src+'/LaptopDump.c').read(); I=open(src+'/ld15.inc').read()
import shutil,glob,os
for f in glob.glob(src+'/ld1[67]*.inc'): shutil.copy(f,out+'/'+os.path.basename(f))
pat=re.compile(r'^static (?:inline )?\w+ (outb|inb|outl|inl|outw16|inw16|tsc|rdmsr|cpuid)\([^\n]*\{[^\n]*__asm__[^\n]*\}\n',re.M)
L=pat.sub('',L); I=pat.sub('',I)
L=re.sub(r'__asm__ volatile\("wrmsr"[^\n]*;','',L)
# with MOCK_MR (xps.c) plain memory reads go to the model too
for n,t in (('mr32','u32'),('mr8','u8')):
    m=re.search(r'^static %s %s\(u64 a\) \{[^\n]*\}\n'%(t,n),I,re.M); I=I.replace(m.group(0),'#ifdef MOCK_MR\n%s %s(u64 a);\n#else\n%s#endif\n'%(t,n,m.group(0)))
L=L.replace('#include "ld15.inc"','#include "ld15_t.inc"')
i=L.index('static int eq(')
L=L[:i]+'#include "hw.h"\n'+L[i:]
open(out+'/ld_t.c','w').write(L); open(out+'/ld15_t.inc','w').write(I)
