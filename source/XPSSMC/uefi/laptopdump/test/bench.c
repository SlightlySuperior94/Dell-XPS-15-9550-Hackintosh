#include "ld_t.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static u64 us; static int mode_mux, palm, scen; /* scen: 0 nothing,1 three taps,2 slide up,3 keys+palm,4 steady key per prompt */
#define QN 65536
static struct {u8 v,aux,port; u64 at;} q[QN]; static unsigned qh,qt;
static u64 lastat;
static void push(u8 v,int aux,int port,u64 d){ u64 a=us+d; if(a<lastat+100&&qh!=qt)a=lastat+100; q[qt%QN].v=v;q[qt%QN].aux=aux;q[qt%QN].port=port;q[qt%QN].at=a;lastat=a;qt++; }
static u8 cbyte=0x47; static int muxon,cmd,argD4,argport,loopn; static u8 wr60;
static struct dev{int en,arg,abs; u8 res[4],rate; int nres; u64 next; int px,py,held; u64 lift;} D[4];
static u64 scenAt; static int prompt=-1; static char scr[1<<16]; static int scrn; static u64 pt[64]; static u64 slack;
/* 1.7.2: an EC on 62/66 that needs ecus us for a byte (0 = none), and waits of the firmware that last stretch times as long as asked */
static u64 ecus,ecat; static unsigned stretch=1; static int ecph,ecdead; static u8 eca; static void adv(u64 n);
static u8 ecst(void){ if(!ecus)return 0xFF; if(ecdead)return 2; if(us<ecat)return 2; return ecph==3?1:0; }
static void ecout(int c,u8 v){ if(!ecus||ecdead)return; if(c){ecph=v==0x80?1:0;ecat=us+ecus/2;} else if(ecph==1){eca=v;ecph=3;ecat=us+ecus/2;} }
static u8 ecin(void){ ecph=0; return (u8)(eca*7+3); }
static int finger(int p,int*x,int*y){ /* touch pattern on port p */
  u64 t=us-scenAt; 
  if(palm&&p==0){*x=3000+(int)(us/12500%5)*3;*y=2500+(int)(us/9000%7)*3;return 60;}
  if(!scenAt||p!=(mode_mux?1:0))return 0;
  if(scen==1){ for(int k=0;k<3;k++) if(t>=500000+1500000u*k&&t<1500000+1500000u*k){*x=1800;*y=4200-1300*k;return 60;} }
  if(scen==2&&t>=500000&&t<1700000){*x=1800;*y=1600+(int)((t-500000)/400);return 60;}
  return 0; }
static void tick(void){ for(int p=0;p<4;p++){ struct dev*d=&D[p]; if(!(p==0||(muxon&&p==1)))continue; if(!d->en||us<d->next)continue; d->next=us+12500;
   int x=0,y=0,z=finger(p,&x,&y); if(z)d->lift=us; if(!z&&(!d->lift||us-d->lift>1000000)){d->held=0;continue;} if(qt-qh>64)continue;
   u8 b[6]; int n; if(d->abs){ if(!z)x=y=0; int w=z?5:0; b[0]=0x80|((w>>2&3)<<4)|((w>>1&1)<<2); b[3]=0xC0|(x>>12&1)<<4|(y>>12&1)<<5|(w&1)<<2; b[1]=(y>>8&15)<<4|(x>>8&15); b[2]=z; b[4]=x;b[5]=y; n=6; }
   else { if(!z){d->held=0;continue;} int dx=d->held?(x-d->px)/8:0,dy=d->held?(y-d->py)/8:0; d->px=x;d->py=y;d->held=1; if(!dx&&!dy)continue; b[0]=8|(dx<0?16:0)|(dy<0?32:0);b[1]=dx;b[2]=dy;n=3; }
   for(int i=0;i<n;i++)push(b[i],1,p,i*1000); } }
static void adv(u64 n){ while(n){u64 k=n>500?500:n; us+=k; n-=k; tick();} }
static void dcmd(int p,u8 v){ struct dev*d=&D[p]; int there=(p==0||(muxon&&p==1)); if(!there)return; 
  #define A(x) push(x,1,p,300)
  if(d->arg){ int c=d->arg; d->arg=0; if(c==0xE8){ if(d->nres==4)memmove(d->res,d->res+1,3),d->nres=3; d->res[d->nres++]=v&3; } else { d->rate=v; if(v==0x14&&d->nres==4){u8 m=d->res[0]<<6|d->res[1]<<4|d->res[2]<<2|d->res[3]; d->abs=m>>7; d->nres=0;} } A(0xFA); return; }
  if(v==0xE8||v==0xF3){d->arg=v;A(0xFA);return;}
  A(0xFA);
  if(v==0xE9){ if(d->nres==4){u8 m=d->res[0]<<6|d->res[1]<<4|d->res[2]<<2|d->res[3]; if(m==0){A(0x12);A(0x47);A(0x18);} else if(m==1){A(d->abs?0xC1:0);A(0x47);A(0);} else {A(1);A(2);A(3);} } else {A(d->en?0x20:0);A(2);A(100);} d->nres=0; return; }
  if(v==0xE6||v==0xE7){d->nres=0;return;} if(v==0xF5)d->en=0; if(v==0xF4){d->en=1;d->next=us;} if(v==0xF2)A(0); if(v==0xFF){d->abs=0;d->en=0;A(0xAA);A(0);} }
u8 inb(u16 p){ adv(1); if(p==0x66)return ecst(); if(p==0x62)return ecin(); if(p==0x64){ if(qh==qt||q[qh%QN].at>us)return 0; u8 s=1; if(q[qh%QN].aux)s|=0x20|(muxon?q[qh%QN].port<<6:0); return s;} if(p==0x60){ if(qh==qt||q[qh%QN].at>us)return 0; return q[qh++%QN].v;} return 0xFF; }
void outb(u16 p,u8 v){ adv(1); if(p==0x66||p==0x62){ecout(p==0x66,v);return;} if(p==0x64){ if(v==0x20){push(cbyte,0,0,200);return;} if(v>=0x90&&v<=0x93){argport=v&3;cmd=0xD4;return;} if(v==0xD4)argport=0; cmd=v; if(v==0xA8||v==0xAE)cmd=0; return; }
  if(p==0x60){ int c=cmd;cmd=0; if(c==0x60){cbyte=v;return;} if(c==0xD4){dcmd(argport,v);return;} if(c==0xD3){ if(mode_mux){ static u8 h; if(h==0x56&&v==0xA4){muxon=1;push(0x11,1,0,200);} else { if(v==0xA5)muxon=0; push(v,1,0,200);} h=v; } else push(v,1,0,200); return;} push(0xFA,0,0,200); if(v==0xF2){push(0xAB,0,0,200);push(0x41,0,0,200);} } }
void outl(u16 p,u32 v){(void)p;(void)v;} u32 inl(u16 p){(void)p;return ~0u;} void outw16(u16 p,u16 v){(void)p;(void)v;} u16 inw16(u16 p){(void)p;return 0xffff;}
u64 tsc(void){adv(1);return us*2000;} void rdmsr(u32 a,u32*l,u32*h){(void)a;*l=*h=0;} void cpuid(u32 a,u32 b,u32*r){(void)a;(void)b;r[0]=r[1]=r[2]=r[3]=0;}
static EFI_STATUS EFIAPI m_stall(UN n){adv(n<1000?n*stretch:n);return 0;} static EFI_STATUS EFIAPI m_out(void*c,const u16*s){(void)c;while(*s&&scrn<65000)scr[scrn++]=(char)*s++;scr[scrn]=0;
  char*e=scr+(scrn>90?scrn-90:0); if(scrn>4&&!strcmp(scr+scrn-5," ... ")){ prompt++; pt[prompt]=us; const char*want=scen==1?"tap the top":scen==2?"finger UP it":"\1"; if(strstr(e,want)&&strrchr(e,'\n')&&strstr(strrchr(e,'\n'),want))scenAt=us; if(scen==3||scen==4){push(0xE0,0,0,600000);push(0x74,0,0,600000);} } return 0;}
static UN EFIAPI m_rtpl(UN t){(void)t;return 4;} static void EFIAPI m_dtpl(UN t){(void)t;}
int main(int c,char**v){ (void)c; mode_mux=atoi(v[1]);palm=atoi(v[2]);scen=atoi(v[3]);
  static struct{ TXT t; } T; static SYSTEM_TABLE S; static u8 bsmem[4096]; S.BS=(void*)bsmem; S.BS->f[0]=(void*)m_rtpl; S.BS->f[1]=(void*)m_dtpl; T.t.OutputString=(void*)m_out; con=&T.t; gST=&S; gStall=(STALL)m_stall; gMaker=2; if(c>4)gMaker=1; D[0].en=1;D[1].en=1;D[0].rate=D[1].rate=100;
  u64 t0=us; ps2mux(1); int s[6]={0}; 
  printf("mux %d palm %d scen %d: %.1f s, events %u, lost %u",mode_mux,palm,scen,(us-t0)/1e6,gNEv,gEvLost);
  #ifdef NEW
  printf(", thinned %u",gThin);
  #endif
  printf(", heard %d noted %d nothing %d, pad abs left %d en %d cb %02x\n",0,0,0,D[0].abs,D[0].en,cbyte);
  int cur=-1; unsigned per[32]={0},kb[32]={0}; int ymin[32],ymax[32]; for(int i=0;i<32;i++)ymin[i]=99999,ymax[i]=-1;
  for(u32 i=0;i<gNEv;i++){int x=gEv[i].src&0x7f; if(x==9)cur=gEv[i].v; else if(cur>=0){ if(x==0)kb[cur]++; else if(x<6)per[cur]++;} }
  for(int i=0;i<20;i++) if(per[i]||kb[i])printf("  [%d] %.30s: pad bytes %u key bytes %u\n",i,gKeys[i],per[i],kb[i]);
  int h=0,n=0,o=0; for(char*p=scr;(p=strstr(p,"... "));p+=4){ if(!strncmp(p+4,"heard",5))h++; else if(!strncmp(p+4,"noted",5))n++; else if(!strncmp(p+4,"nothing",7))o++; } printf("  heard %d noted %d nothing %d\n",h,n,o);
  if(c>5||getenv("RAW")){ for(u32 i=0;i+5<gNEv;i++) if(gEv[i].src==5&&(gEv[i].v&0xC8)==0x80&&gEv[i+5].src==5&&(gEv[i+3].v&0xC8)==0xC0){printf("   %.2fs z%d y%d\n",gEv[i].ms/1000.,gEv[i+2].v,(gEv[i+3].v&0x20)<<7|(gEv[i+1].v&0xF0)<<4|gEv[i+5].v);i+=5;} }
  (void)s;(void)ymin;(void)ymax;(void)slack; return 0; }
