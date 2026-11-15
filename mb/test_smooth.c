/* Linux test harness: runs mb_render against Mesa (GLX pbuffer) and dumps PPM images. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mb_render.h"
extern void glScissor(int,int,int,int);
typedef struct _XDisplay Display;
typedef void* GLXFBConfig; typedef void* GLXContext; typedef unsigned long GLXPbuffer;
extern Display* XOpenDisplay(const char*);
extern GLXFBConfig* glXChooseFBConfig(Display*, int, const int*, int*);
extern GLXPbuffer glXCreatePbuffer(Display*, GLXFBConfig, const int*);
extern GLXContext glXCreateNewContext(Display*, GLXFBConfig, int, GLXContext, int);
extern int glXMakeContextCurrent(Display*, GLXPbuffer, GLXPbuffer, GLXContext);
extern void* glXGetProcAddressARB(const unsigned char*);
extern const unsigned char* glGetString(unsigned);
extern void glClearColor(float,float,float,float); extern void glClear(unsigned);
extern void glEnable(unsigned); extern void glDisable(unsigned); extern void glScissor(int,int,int,int);
extern void glReadBuffer(unsigned); extern void glReadPixels(int,int,int,int,unsigned,unsigned,void*);
extern unsigned glGetError(void); extern void glGetIntegerv(unsigned,int*); extern unsigned char glIsEnabled(unsigned);
extern void glViewport(int,int,int,int);

#include <math.h>
/* CPU reference of DPX (Loadus) -> Technicolor2 (Prod80/CeeJay), straight from the HLSL, then mix(in, out, amount) */
static void ref_color(const float in[3], float amount, float out[3]){
  static const float RGBm[3][3]={{2.6714711726599600f,-1.2672360578624100f,-0.4109956021722270f},{-1.0251070293466400f,1.9840911624108900f,0.0439502493584124f},{0.0610009456429445f,-0.2236707508128630f,1.1590210416706100f}};
  static const float XYZm[3][3]={{0.5003033835433160f,0.3380975732227390f,0.1645897795458570f},{0.2579688942747580f,0.6761952591447060f,0.0658358459823868f},{0.0234517888692628f,0.1126992737203000f,0.8668396731242010f}};
  const float curve=8.f, C[3]={0.36f,0.36f,0.34f}, contrast=0.1f, sat=3.f, colorful=2.5f, dstr=0.2f;
  float B[3], Bt=1.f/(1.f+expf(curve/2.f)), v, c0[3], t[3], d[3], col[3], luma; int i;
  for(i=0;i<3;i++){ B[i]=in[i]*(1.f-contrast)+0.5f*contrast;
    B[i]=(1.f/(1.f+expf(-curve*(B[i]-C[i]))))/(-2.f*Bt+1.f)+(-Bt/(-2.f*Bt+1.f)); }
  v=fmaxf(fmaxf(B[0],B[1]),B[2]);
  for(i=0;i<3;i++) c0[i]=powf(fabsf(B[i]/fmaxf(v,1e-5f)),1.f/colorful)*v;
  for(i=0;i<3;i++) t[i]=XYZm[i][0]*c0[0]+XYZm[i][1]*c0[1]+XYZm[i][2]*c0[2];
  luma=t[0]*0.30f+t[1]*0.59f+t[2]*0.11f;
  for(i=0;i<3;i++) t[i]=(1.f-sat)*luma+sat*t[i];
  for(i=0;i<3;i++) c0[i]=RGBm[i][0]*t[0]+RGBm[i][1]*t[1]+RGBm[i][2]*t[2];
  for(i=0;i<3;i++){ d[i]=in[i]+(c0[i]-in[i])*dstr; d[i]=fminf(fmaxf(d[i],0.f),1.f); }
  { const float cs=0.2f; float tmp[3]={1-d[0],1-d[1],1-d[2]}; float tg[3]={tmp[1],tmp[0],tmp[1]}, tg2[3]={tmp[2],tmp[2],tmp[0]};
    float t2[3]; for(i=0;i<3;i++) t2[i]=d[i]*tg[i]*tg2[i];
    { float tt[3]={t2[0]*cs,t2[1]*cs,t2[2]*cs}; float a[3]={tt[1],tt[0],tt[1]}, b[3]={tt[2],tt[2],tt[0]};
      for(i=0;i<3;i++) col[i]=d[i]-a[i]+t2[i]-b[i]; } }
  for(i=0;i<3;i++) col[i]=fminf(fmaxf(in[i]+(col[i]-in[i])*amount,0.f),1.f);   /* TC strength 1.0, saturation 1.0 -> pass through */
  for(i=0;i<3;i++) out[i]=col[i];
}
static void* loader(const char* n){ return glXGetProcAddressARB((const unsigned char*)n); }
static void logf_(const char* s){ printf("  [log] %s\n", s); }
#define W 960
#define H 540
static void dump(const char* fn){
  static unsigned char px[W*H*4]; FILE* f; int x,y;
  glReadBuffer(0x0405); glReadPixels(0,0,W,H,0x1908,0x1401,px);
  f=fopen(fn,"wb"); fprintf(f,"P6\n%d %d\n255\n",W,H);
  for(y=H-1;y>=0;y--) for(x=0;x<W;x++) fwrite(px+(y*W+x)*4,1,3,f);
  fclose(f);
}
static void scene(void){
  int i; float cols[8][3]={{1,0,0},{1,1,0},{0,1,0},{0,1,1},{0,0,1},{1,0,1},{1,1,1},{0.1f,0.1f,0.1f}};
  glEnable(0x0C11);
  for(i=0;i<16;i++){ int c=i%8; glScissor(i*W/16,0,W/16,H); glClearColor(cols[c][0],cols[c][1],cols[c][2],1); glClear(0x4000); }
  for(i=0;i<9;i++){ glScissor(0,i*H/9,W,H/90+2); glClearColor(0,0,0,1); glClear(0x4000); }
  glDisable(0x0C11);
}

static unsigned char px_[W*H*4];
static int pix(int x,int y){ glReadBuffer(0x0405); glReadPixels(x,y,1,1,0x1908,0x1401,px_); return px_[0]; }
static void pix3(int x,int y,int*r,int*g,int*b){ glReadBuffer(0x0405); glReadPixels(x,y,1,1,0x1908,0x1401,px_); *r=px_[0]; *g=px_[1]; *b=px_[2]; }
static void fillc(float r,float g,float b){ glEnable(0x0C11); glScissor(0,0,W,H); glClearColor(r,g,b,1); glClear(0x4000); glDisable(0x0C11); }
static void square(int x0){ glEnable(0x0C11); glScissor(0,0,W,H); glClearColor(0,0,0,1); glClear(0x4000);
  glScissor(x0,H/2-20,40,40); glClearColor(1,1,1,1); glClear(0x4000); glDisable(0x0C11); }
int main(int argc,char**argv){
  int core = argc>1 && !strcmp(argv[1],"core"); int legacy = argc>2 && !strcmp(argv[2],"120");
  extern int mb_debug_force120; MBCtx c; MBFrame f; int n=0, ok, fails=0;
  Display* d = XOpenDisplay(0); GLXFBConfig* cfg; GLXPbuffer pb; GLXContext ctx; int pba[]={0x8041,W,0x8040,H,0};
  int a[]={0x8010,0x4,0x8011,0x1,8,8,9,8,10,8,11,8,5,1,0};
  if(!d){puts("no display");return 1;}
  cfg=glXChooseFBConfig(d,0,a,&n); if(!n){puts("no fbconfig");return 1;}
  pb=glXCreatePbuffer(d,cfg[0],pba);
  if(core){ typedef GLXContext (*CC)(Display*,GLXFBConfig,GLXContext,int,const int*);
    CC cc=(CC)glXGetProcAddressARB((const unsigned char*)"glXCreateContextAttribsARB");
    int at[]={0x2091,3,0x2092,3,0x9126,1,0}; ctx=cc(d,cfg[0],0,1,at);
  } else ctx=glXCreateNewContext(d,cfg[0],0x8014,0,1);
  if(!ctx||!glXMakeContextCurrent(d,pb,pb,ctx)){puts("context failed");return 1;}
  printf("GL_VERSION=%s core=%d legacy=%d\n",glGetString(0x1F02),core,legacy);
  mb_logfn=logf_; mb_debug_force120=legacy;
  memset(&c,0,sizeof c); glViewport(0,0,W,H);
  memset(&f,0,sizeof f); f.winW=W; f.winH=H; f.title="t"; f.sigma=4; f.samples=20; f.gauss=1; f.dtRatio=1;

  /* A: blur, no dither vs dither (images for eyeballing) */
  scene(); f.effect=1; f.speedX=40; f.speedY=0; f.dither=0; ok=mb_render(&c,loader,&f); printf("A0 ok=%d err=%u\n",ok,glGetError()); dump("a0.ppm");
  scene(); f.dither=1; ok=mb_render(&c,loader,&f); printf("A1 ok=%d err=%u\n",ok,glGetError()); dump("a1.ppm");

  /* B: temporal blend. frame1 square at x=100, frame2 square at x=500, weight .5, ratio 1 -> ~127 ghost */
  f.effect=0; f.panel=0; f.temporal=0.5f; f.dtRatio=1.f; f.histReset=1;
  square(100); ok=mb_render(&c,loader,&f); f.histReset=0;   /* capture frame */
  { int v=pix(110,H/2); printf("B1 capture: square pixel=%d (want 255)\n",v); if(v<250) fails++; }
  square(500); ok=mb_render(&c,loader,&f);
  { int g=pix(110,H/2), cur=pix(510,H/2), bg=pix(300,H/2);
    printf("B2 ghost=%d (want ~127) current=%d (want ~127) background=%d (want 0) ok=%d\n",g,cur,bg,ok);
    if(g<115||g>140||cur<115||cur>140||bg>3) fails++; }
  dump("b.ppm");
  /* ratio .5 -> w = 1-0.5^.5 = 0.293 -> ghost ~75 */
  square(100); f.histReset=1; ok=mb_render(&c,loader,&f); f.histReset=0; f.dtRatio=0.5f;
  square(500); ok=mb_render(&c,loader,&f);
  { int g=pix(110,H/2); printf("B3 ghost@ratio.5=%d (want ~75)\n",g); if(g<65||g>85) fails++; }
  /* temporal off -> clean frame, history dropped */
  f.temporal=0; square(500); ok=mb_render(&c,loader,&f); /* nothing to do but must not crash */
  f.temporal=0.5f; f.dtRatio=1; square(300); ok=mb_render(&c,loader,&f); /* histW was 0 -> capture, no ghost of old */
  { int g=pix(510,H/2); printf("B4 no stale ghost=%d (want 0)\n",g); if(g>3) fails++; }
  /* state canary around a temporal+panel frame */
  glEnable(0x0B71); glViewport(5,6,70,80); glEnable(0x0BE2);
  f.panel=1; f.help="F1 Close  F6 Smooth ON"; f.title="Developer: AliAnSel Xcc"; f.panelAge=5.f; f.time=3.3f; { int r; for(r=0;r<MB_NROWS;r++){ f.fill[r]=.25f*(r+1); f.percent[r]=25.f*(r+1);} } f.drag=2; square(200); ok=mb_render(&c,loader,&f);
  { int vp[4]; glGetIntegerv(0x0BA2,vp); printf("C canary: depth=%d blend=%d vp=%d,%d,%d,%d err=%u\n",glIsEnabled(0x0B71),glIsEnabled(0x0BE2),vp[0],vp[1],vp[2],vp[3],glGetError());
    if(!glIsEnabled(0x0B71)||!glIsEnabled(0x0BE2)||vp[0]!=5||vp[2]!=70) fails++; }
  glViewport(0,0,W,H); dump("c.ppm");
  f.panel=0; f.temporal=0; f.drag=0;

  /* D: colour pass (DPX + Technicolor2) vs. the CPU reference, blur off */
  f.effect=0; f.color=0;
  { int r0,g0,b0,k; static const float tests[8][3]={{.6f,.5f,.4f},{.5f,.5f,.5f},{.25f,.25f,.25f},{.9f,.2f,.1f},{.1f,.6f,.9f},{.8f,.8f,.2f},{0,0,0},{1,1,1}};
    /* D1 amount 0 -> frame untouched, no pass */
    fillc(.6f,.5f,.4f); ok=mb_render(&c,loader,&f); pix3(300,200,&r0,&g0,&b0);
    printf("D1 colour off: %d,%d,%d (want 153,127,102) ok=%d\n",r0,g0,b0,ok);
    if(abs(r0-153)>1||abs(g0-127)>1||abs(b0-102)>1) fails++;
    /* D2 amounts 1.0 and 0.5 on 8 colours: GPU must match the reference within +-3 (8-bit rounding) */
    for(k=0;k<16;k++){ float am=(k<8)?1.f:0.5f; const float* in=tests[k%8]; float want[3]; int gr,gg,gb,bad;
      f.color=am; fillc(in[0],in[1],in[2]); ok=mb_render(&c,loader,&f); pix3(300,200,&gr,&gg,&gb);
      ref_color(in,am,want);
      bad = abs(gr-(int)(want[0]*255.f+.5f))>3 || abs(gg-(int)(want[1]*255.f+.5f))>3 || abs(gb-(int)(want[2]*255.f+.5f))>3;
      printf("D2.%02d amount=%.1f in=(%.2f,%.2f,%.2f) gpu=%3d,%3d,%3d ref=%3d,%3d,%3d %s\n",k,am,in[0],in[1],in[2],gr,gg,gb,
             (int)(want[0]*255.f+.5f),(int)(want[1]*255.f+.5f),(int)(want[2]*255.f+.5f),bad?"MISMATCH":"ok");
      if(bad) fails++; }
    /* D3 the effect must actually change a muted colour noticeably (otherwise a broken pass could 'match' by doing nothing) */
    f.color=1.f; fillc(.6f,.5f,.4f); ok=mb_render(&c,loader,&f); pix3(300,200,&r0,&g0,&b0);
    printf("D3 visible change: spread R-B %d -> %d (want clearly larger)\n",153-102,r0-b0); if((r0-b0)<(153-102)+10) fails++;
    /* D4 blur + colour together must not error and must keep GL state */
    f.effect=1; f.speedX=30; f.speedY=0; f.color=.7f; scene(); ok=mb_render(&c,loader,&f);
    printf("D4 blur+colour ok=%d err=%u\n",ok,glGetError()); if(!ok||glGetError()) fails++;
    f.effect=0;
  }

  /* E: panel animation frames (boot, typing, open, glitch) must render without GL errors */
  f.color=0; f.panel=1; f.help="F1 Close  F6 Smooth ON";
  { static const float ages[4]={0.1f,0.6f,0.9f,6.f}; static const float times[4]={1.f,1.5f,2.f,6.35f}; int k; char fn[16];
    for(k=0;k<4;k++){ f.panelAge=ages[k]; f.time=times[k]; f.hover=(k==3)?2:0; scene(); ok=mb_render(&c,loader,&f);
      printf("E%d panelAge=%.2f ok=%d err=%u\n",k,ages[k],ok,glGetError()); if(!ok||glGetError()) fails++;
      fn[0]='d'; fn[1]=(char)('0'+k); fn[2]='.'; fn[3]='p'; fn[4]='p'; fn[5]='m'; fn[6]=0; dump(fn); } }
  printf(fails?"RESULT: FAIL (%d)\n":"RESULT: PASS\n",fails); return fails?1:0;
}
