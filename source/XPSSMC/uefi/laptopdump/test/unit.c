#define main bench_main
#include "bench.c"
#undef main
#include <assert.h>
#include <setjmp.h>
static jmp_buf jb; static int cut=-1; static void op(void){if(cut>=0&&cut--==0)longjmp(jb,1);}   /* power cut before the n-th change */
/* mock volume whose Delete only closes (OcVirtualFs) and with a write limit */
typedef struct {char n[64];u8*d;UN l;int used;} F; static F fs[64]; static long room=1<<30; 
typedef struct {FILEP p; F*f; UN pos;} H;
static EFI_STATUS EFIAPI o_(FILEP*s,FILEP**o,const u16*n,u64 m,u64 a);
static EFI_STATUS EFIAPI cl(FILEP*s){free(s);return 0;} static EFI_STATUS EFIAPI del(FILEP*s){free(s);return 0;}
static EFI_STATUS EFIAPI rd(FILEP*s,UN*n,void*b){H*h=(H*)s;UN k=h->f->l-h->pos;if(k>*n)k=*n;memcpy(b,h->f->d+h->pos,k);h->pos+=k;*n=k;return 0;}
static EFI_STATUS EFIAPI wr(FILEP*s,UN*n,const void*b){H*h=(H*)s;op();if((long)*n>room){*n=0;return 1;}room-=*n;if(h->pos+*n>h->f->l)h->f->l=h->pos+*n;h->f->d=realloc(h->f->d,h->f->l+1);memcpy(h->f->d+h->pos,b,*n);h->pos+=*n;return 0;}
static EFI_STATUS EFIAPI sp(FILEP*s,u64 p){H*h=(H*)s;h->pos=p==~0ull?h->f->l:p;return 0;}
static EFI_STATUS EFIAPI gi(FILEP*s,const EFI_GUID*g,UN*n,void*b){memset(b,0,*n);((u64*)b)[1]=((H*)s)->f?((H*)s)->f->l:0;((u64*)b)[3]=1<<30;*n=100;return 0;}
static EFI_STATUS EFIAPI si(FILEP*s,const EFI_GUID*g,UN n,void*b){H*h=(H*)s;op();h->f->l=((u64*)b)[1];return 0;}
static EFI_STATUS EFIAPI fl_(void*f){return 0;}
static void mk(H*h){h->p.Flush=(void*)fl_;h->p.Open=(void*)o_;h->p.Close=(void*)cl;h->p.Delete=(void*)del;h->p.Read=(void*)rd;h->p.Write=(void*)wr;h->p.SetPosition=(void*)sp;h->p.GetInfo=(void*)gi;h->p.SetInfo=(void*)si;}
static F*look(const char*n,int c){for(int i=0;i<64;i++)if(fs[i].used&&!strcmp(fs[i].n,n))return fs+i;if(c)for(int i=0;i<64;i++)if(!fs[i].used){fs[i].used=1;strcpy(fs[i].n,n);fs[i].d=malloc(1);fs[i].l=0;return fs+i;}return 0;}
static EFI_STATUS EFIAPI o_(FILEP*s,FILEP**o,const u16*n,u64 m,u64 a){char t[64];int i=0;while(n[i]&&i<63){t[i]=n[i];i++;}t[i]=0;F*f=look(t,m==MODE_CREATE);if(!f)return 14;H*h=calloc(1,sizeof*h);mk(h);h->f=f;*o=&h->p;return 0;}
static void put(const char*n,const char*s){F*f=look(n,1);f->l=strlen(s);f->d=realloc(f->d,f->l+1);memcpy(f->d,s,f->l);}
static const char*get(const char*n){F*f=look(n,0);if(!f)return "-";f->d=realloc(f->d,f->l+1);f->d[f->l]=0;return (char*)f->d;}
static u16*W(const char*s){static u16 w[64];int i=0;for(;s[i];i++)w[i]=s[i];w[i]=0;return w;}
static void skipt(const char*r,const char*k,int cleaned,u64 want){memset(fs,0,sizeof fs);if(r)put("00-running.txt",r);if(k)put("00-skip.txt",k);if(cleaned)put("00-cleaned2.txt","x");skipload();u64 a=gSkip;skipload();printf("skip run=%-10s old=%-12s cleaned=%d -> %08llx again %08llx file %08llx running '%s' %s\n",r?r:"-",k?k:"-",cleaned,a,gSkip,numbits(get("00-skip.txt")),get("00-running.txt"),a==want&&gSkip==want&&numbits(look("00-skip.txt",0)?get("00-skip.txt"):"")==want?"OK":"BAD");}
static void cuts(const char*r,const char*k,u64 want){int bad=0,n=0;for(;n<20;n++){memset(fs,0,sizeof fs);if(r)put("00-running.txt",r);if(k)put("00-skip.txt",k);cut=n;int c=setjmp(jb);if(!c)skipload();cut=-1;if(c)skipload();
  if(numbits(look("00-skip.txt",0)?get("00-skip.txt"):"")!=want||gSkip!=want){bad++;printf("  cut %d: %08llx\n",n,gSkip);}if(!c)break;}printf("power cut run=%s old=%s: %d places, %d wrong\n",r?r:"-",k?k:"-",n,bad);}
int main(void){ static H top;static F tf;top.f=&tf;mk(&top);gTop=gDir=&top.p; static TXT T;static SYSTEM_TABLE S;static u8 m[4096];S.BS=(void*)m;S.BS->f[0]=(void*)m_rtpl;S.BS->f[1]=(void*)m_dtpl;T.OutputString=(void*)m_out;con=&T;gST=&S;gStall=(STALL)m_stall;
 skipt("26",0,0,0);skipt("25","26\r\n",0,0);skipt(0,"24\r\n25\r\n26\r\n",0,0);skipt("26","6\r\n",0,1<<6);skipt("6","26\r\n",0,1<<6);skipt("26",0,1,1<<26);skipt("27","11\r\n",0,1<<11);skipt(0,0,0,0);skipt("6",0,1,1<<6);
 skipt("25",0,0,0);skipt("24",0,0,0);skipt(0,"25\r\n",0,0);skipt("20",0,0,1<<20);skipt(0,"20\r\n26\r\n",0,1<<20);skipt("19","20\r\n21\r\n22\r\n23\r\n24\r\n25\r\n26\r\n",0,0);skipt("6","12",1,1<<6|1<<12);
 /* 1.7: steps past 31 */ skipt("45",0,1,1ull<<45);skipt("63","31\r\n45\r\n",1,1ull<<63|1ull<<31|1ull<<45);skipt("39","6\r\n25\r\n",0,1ull<<39|1<<6);skipt("64",0,1,0);cuts("45","12\r\n38",1ull<<45|1<<12|1ull<<38);
 cuts("26",0,0);cuts("6","12",1<<6|1<<12);cuts("6","12\r\n",1<<6|1<<12);cuts("26","12\r\n",1<<12);cuts(0,"12\r\n25\r\n",1<<12);
 {memset(fs,0,sizeof fs);put("00-cleaned2.txt","x");put("00-skip.txt","6\r\n12\r\n27\r\n");skipload();gSkip&=1u<<27;put("00-running.txt","12");skipload();printf("R then hang in 12: %08llx %s\n",gSkip,gSkip==(1u<<6|1u<<12|1u<<27)?"OK":"BAD");gSkip&=1u<<27;skipsave(gSkip);skipload();printf("R then clean end: %08llx %s\n",gSkip,gSkip==1u<<27?"OK":"BAD");}
 const char*k[]={"Setup","SetupVolatileData","SetupDefault","PchSetup","AMITSESetup","TSESetup","SecuritySetup","SetupPassword","BootOrder","SystemConfig","fmm-mobileme-token-FMM","SetupMode","AdminPwdSetup","DefaultSetup","ChipsetSetup","TbtSetup","AmiTseSetup",0};
 for(int i=0;k[i];i++)printf("%s=%d ",k[i],varkeep(W(k[i])));puts("");
 static u8 big1[300000];memset(fs,0,sizeof fs);room=130000;int r=fwrite_all("mem-c0000.bin",big1,300000);printf("bin full: %d len %lu sum '%.*s'\n",r,look("mem-c0000.bin",0)->l,(int)gSumLen,gSum);printf("lost %d\n",gLost);gLost=0;
 room=70000;gSumLen=0;put("summary.txt","good");r=fwrite_all("big.txt",big1,300000);printf("txt full: %d len %lu sum %lu\n",r,look("big.txt",0)->l,(unsigned long)gSumLen);
 /* input_to: key byte in front of the command answer */
 room=1<<30; struct{int n;}z;(void)z; for(int t=0;t<3;t++){len=0;memset(fs,0,sizeof fs);qh=qt=0;cbyte=0x47;if(t==1)push(0x9C,0,0,150),lastat=0;if(t==2)for(int i=0;i<8;i++)push(0x9C+i,1,0,250+i*1000);
  u8 cb=0;int ok=kbc_cmdbyte(&cb);printf("command byte case %d: ok %d %02x\n",t,ok,cb);}
 return 0;}
