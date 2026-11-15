/* Portable (Windows / Linux-test) OpenGL part: motion-blur pass, colour pass (DPX + Technicolor2) + hologram panel. */
#ifndef MB_RENDER_H
#define MB_RENDER_H

#define MB_NROWS 2                 /* panel sliders: 0 blur, 1 colour (DPX + Technicolor2) */

typedef struct MBCtx {
    int state;                 /* 0 = not initialised, 1 = ready, 2 = failed/disabled */
    int vid;                   /* 1 = gl_VertexID path (GLSL 130/150), 0 = immediate mode (GLSL 120) */
    int major, minor, compat;
    int hasVao, hasFbo, hasSampler, useAlphaTest, hasSrgb;
    unsigned progFx, progGr, progUi, tex, hist, fontTex, vao;
    int texW, texH;
    int histW, histH;          /* 0 = temporal history not valid (re-captured on next use) */
    int fx_uTex, fx_uRect, fx_uScreen, fx_uPixel, fx_uSpeed, fx_uDist, fx_uSigma, fx_uSamples, fx_uGauss, fx_uDither;
    int gr_uTex, gr_uRect, gr_uScreen, gr_uAmount;
    int ui_uTex, ui_uRect, ui_uScreen, ui_uColor, ui_uColor2, ui_uUV, ui_uMode, ui_uTime;
} MBCtx;

typedef struct MBLayout {
    float sc;                          /* design-unit -> pixel scale */
    float px, py, pw, ph;              /* panel */
    float tx, tw, th;                  /* slider track x / width / height (same for every row) */
    float rowTop[MB_NROWS];            /* top of each row (label line) */
    float ty[MB_NROWS];                /* y of each row's track */
    float rowH;                        /* hit height of a row */
} MBLayout;

typedef struct MBFrame {
    int   winW, winH;
    int   effect;                      /* draw blur pass */
    float speedX, speedY;              /* blur vector in pixels (image space, y down) */
    float dist, sigma;
    int   samples, gauss;
    float color;                       /* 0..1 strength of the DPX + Technicolor2 colour effect (0 = off, no extra pass) */
    int   panel;                       /* draw panel */
    float percent[MB_NROWS];           /* numbers shown in the panel */
    float fill[MB_NROWS];              /* slider fill 0..1 */
    int   hover, drag;                 /* 0 = none, 1..MB_NROWS = row + 1 */
    float panelAge;                    /* seconds since the panel was opened (boot / typing animation) */
    float dither;                      /* 0..2: per-pixel jitter of the blur taps (hides stepping/ghost copies) */
    float temporal;                    /* 0..0.9: weight of the previous frame (frame blending), 0 = off */
    float dtRatio;                     /* frame time / 16.667 ms, makes the blend frame-rate independent */
    int   histReset;                   /* discard the stored previous frame */
    float time;                        /* seconds, for the hologram animation */
    const char* title;
    const char* help;                  /* hint line under the sliders (NULL = default) */
} MBFrame;

extern void (*mb_logfn)(const char*);

typedef void* (*MBLoader)(const char* name);

void mb_layout(int winW, int winH, MBLayout* out);
/* returns 1 if something was drawn */
int  mb_render(MBCtx* c, MBLoader loader, const MBFrame* f);

#endif
