/* Linux test harness: runs mb_render against Mesa (GLX pbuffer) and dumps PPM images. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mb_render.h"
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
int main(int argc,char**argv){
  int core = argc>1 && !strcmp(argv[1],"core"); int legacy = argc>2 && !strcmp(argv[2],"120");
  extern int mb_debug_force120; MBCtx c; MBFrame f; int n=0, i, ok;
  Display* d = XOpenDisplay(0);
  int fba[]={0x8010,1 /*PBUFFER_BIT*/,0x8011,1,8,8,9,8,10,8,5,1,0};  /* DRAWABLE_TYPE, RENDER_TYPE?,... */
  int fba2[]={0x8010,0x4,0x22,0x8002 /*unused*/,0};
  GLXFBConfig* cfg; GLXPbuffer pb; GLXContext ctx; int pba[]={0x8041,W,0x8040,H,0};
  (void)fba;(void)fba2;
  if(!d){puts("no display");return 1;}
  { int a[]={0x8010,0x4 /*GLX_PBUFFER_BIT*/,0x8011,0x1 /*RGBA_BIT*/,8,8,9,8,10,8,11,8,5,1,0}; cfg=glXChooseFBConfig(d,0,a,&n);
    if(!n){ int b[]={0x8010,0x4,0x8011,0x1,8,8,9,8,10,8,11,8,0}; cfg=glXChooseFBConfig(d,0,b,&n);} }
  if(!n){puts("no fbconfig");return 1;}
  pb=glXCreatePbuffer(d,cfg[0],pba);
  if(core){
    typedef GLXContext (*CC)(Display*,GLXFBConfig,GLXContext,int,const int*);
    CC cc=(CC)glXGetProcAddressARB((const unsigned char*)"glXCreateContextAttribsARB");
    int at[]={0x2091,3,0x2092,3,0x9126,1,0};
    ctx=cc(d,cfg[0],0,1,at);
  } else ctx=glXCreateNewContext(d,cfg[0],0x8014,0,1);
  if(!ctx||!glXMakeContextCurrent(d,pb,pb,ctx)){puts("context failed");return 1;}
  printf("GL_VERSION=%s  core=%d legacy=%d\n",glGetString(0x1F02),core,legacy);
  mb_logfn=logf_; mb_debug_force120=legacy;
  memset(&c,0,sizeof c);
  glViewport(0,0,W,H);
  if(argc>4){ glEnable(0x0C11); glScissor(0,0,W,H); glClearColor(0,0,0,1); glClear(0x4000); glScissor(W/2-3,H/2-3,6,6); glClearColor(1,1,1,1); glClear(0x4000); glDisable(0x0C11);} else scene();
  memset(&f,0,sizeof f);
  f.winW=W;f.winH=H;f.effect=1;f.speedX=argc>4?12:18;f.speedY=argc>4?-12:-6;f.dist=argc>4?0:1;f.sigma=4;f.samples=20;f.gauss=1;
  f.panel=argc>4?0:1;{int r;for(r=0;r<MB_NROWS;r++){f.percent[r]=20.f+15.f*r;f.fill[r]=f.percent[r]/100.f;}}f.hover=1;f.panelAge=5.f;f.color=.7f;f.help="F1 Close  F6 Smooth ON";f.time=1.2f;f.title="Developer: AliAnSel Xcc";
  /* state canary */
  glEnable(0x0B71); glViewport(5,6,70,80);
  ok=mb_render(&c,loader,&f);
  { int vp[4]; glGetIntegerv(0x0BA2,vp); printf("render=%d state=%d vid=%d ver=%d.%d  depth_test_restored=%d viewport_restored=%d,%d,%d,%d err=%u\n",ok,c.state,c.vid,c.major,c.minor,glIsEnabled(0x0B71),vp[0],vp[1],vp[2],vp[3],glGetError()); }
  glViewport(0,0,W,H);
  dump(argc>3?argv[3]:"out.ppm");
  /* second frame, effect only with no motion -> must be a no-op draw */
  scene(); f.speedX=0;f.speedY=0; f.panel=0; f.effect=1; f.speedX=40; f.panel=0;
  for(i=0;i<3;i++){ scene(); ok=mb_render(&c,loader,&f);} printf("repeat frames ok=%d err=%u\n",ok,glGetError());
  (void)ok; return 0;
}
