/* Portable OpenGL part: motion-blur pass + hologram panel.
   No CRT dependency (built freestanding on Windows). */
#include "mb_render.h"
#include "font_data.h"

typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean, GLubyte;
typedef char GLchar;

#ifdef _WIN32
#define MBCALL __stdcall
#else
#define MBCALL
#endif

void (*mb_logfn)(const char*) = 0;
int mb_debug_force120 = 0;   /* test hook: force the GLSL 120 / immediate-mode path */
static void logs(const char* s) { if (mb_logfn) mb_logfn(s); }

/* ---- GL function table -------------------------------------------------------------------- */
#define GL_FUNCS(X) \
 X(GLenum, glGetError, (void)) \
 X(void, glGetIntegerv, (GLenum, GLint*)) \
 X(void, glGetBooleanv, (GLenum, GLboolean*)) \
 X(const GLubyte*, glGetString, (GLenum)) \
 X(GLboolean, glIsEnabled, (GLenum)) \
 X(void, glEnable, (GLenum)) \
 X(void, glDisable, (GLenum)) \
 X(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
 X(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
 X(void, glBindTexture, (GLenum, GLuint)) \
 X(void, glGenTextures, (GLsizei, GLuint*)) \
 X(void, glDeleteTextures, (GLsizei, const GLuint*)) \
 X(void, glTexParameteri, (GLenum, GLenum, GLint)) \
 X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
 X(void, glCopyTexImage2D, (GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint)) \
 X(void, glCopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
 X(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
 X(void, glReadBuffer, (GLenum)) \
 X(void, glBegin, (GLenum)) \
 X(void, glEnd, (void)) \
 X(void, glVertex2f, (GLfloat, GLfloat)) \
 X(void, glPolygonMode, (GLenum, GLenum)) \
 X(void, glBlendFunc, (GLenum, GLenum)) \
 X(void, glPixelStorei, (GLenum, GLint))

#define GL_FUNCS_EXT(X) \
 X(void, glActiveTexture, (GLenum)) \
 X(GLuint, glCreateShader, (GLenum)) \
 X(void, glShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
 X(void, glCompileShader, (GLuint)) \
 X(void, glGetShaderiv, (GLuint, GLenum, GLint*)) \
 X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
 X(GLuint, glCreateProgram, (void)) \
 X(void, glAttachShader, (GLuint, GLuint)) \
 X(void, glLinkProgram, (GLuint)) \
 X(void, glGetProgramiv, (GLuint, GLenum, GLint*)) \
 X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
 X(void, glUseProgram, (GLuint)) \
 X(void, glDeleteShader, (GLuint)) \
 X(void, glDeleteProgram, (GLuint)) \
 X(GLint, glGetUniformLocation, (GLuint, const GLchar*)) \
 X(void, glUniform1i, (GLint, GLint)) \
 X(void, glUniform1f, (GLint, GLfloat)) \
 X(void, glUniform2f, (GLint, GLfloat, GLfloat)) \
 X(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))

#define GL_FUNCS_OPT(X) \
 X(void, glGenVertexArrays, (GLsizei, GLuint*)) \
 X(void, glBindVertexArray, (GLuint)) \
 X(void, glDeleteVertexArrays, (GLsizei, const GLuint*)) \
 X(void, glBindFramebuffer, (GLenum, GLuint)) \
 X(void, glBindSampler, (GLuint, GLuint)) \
 X(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
 X(void, glBlendEquationSeparate, (GLenum, GLenum)) \
 X(void, glBindBuffer, (GLenum, GLuint))

#define DECL(R, N, A) static R (MBCALL *N) A;
GL_FUNCS(DECL)
GL_FUNCS_EXT(DECL)
GL_FUNCS_OPT(DECL)
#undef DECL

static int g_glLoaded = 0;   /* 0 = no, 1 = ok, 2 = failed */

static int load_gl(MBLoader ld)
{
    int ok = 1;
    if (g_glLoaded) return g_glLoaded == 1;
#define LD(R, N, A) N = (R (MBCALL *) A)ld(#N); if (!N) { ok = 0; logs("missing GL function: " #N); }
    GL_FUNCS(LD)
    GL_FUNCS_EXT(LD)
#undef LD
#define LDO(R, N, A) N = (R (MBCALL *) A)ld(#N);
    GL_FUNCS_OPT(LDO)
#undef LDO
    g_glLoaded = ok ? 1 : 2;
    return ok;
}

/* ---- tiny helpers (no CRT) ------------------------------------------------------------------ */
static float f_floor(float x) { int i = (int)x; return (float)(x < (float)i ? i - 1 : i); }
static float f_round(float x) { return f_floor(x + 0.5f); }
static int   s_len(const char* s) { int n = 0; while (s[n]) n++; return n; }
static float f_clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float f_fract(float x) { return x - f_floor(x); }
static float f_tri(float x) { float t = f_fract(x) * 2.0f - 1.0f; return t < 0.f ? -t : t; }   /* 0..1 triangle wave */
static unsigned ihash(unsigned x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float rnd(unsigned x) { return (float)(ihash(x) & 0xFFFFFFu) / 16777216.0f; }   /* 0..1, no libm */

/* ---- layout (design units, 330 x 132; text is drawn at half the atlas size) ---------------- */
#define PANEL_W 330.0f
#define PANEL_H (40.0f + 32.0f * (float)MB_NROWS + 28.0f)
#define MB_TS   0.5f                       /* text scale relative to the layout scale */
void mb_layout(int winW, int winH, MBLayout* o)
{
    float sc = (float)winH / 900.0f;
    int i;
    if (sc > 3.0f) sc = 3.0f;
    if (sc < 0.5f) sc = 0.5f;
    if (PANEL_W * sc > (float)winW * 0.92f) sc = (float)winW * 0.92f / PANEL_W;
    o->sc = sc;
    o->pw = PANEL_W * sc; o->ph = PANEL_H * sc;
    o->px = f_round(((float)winW - o->pw) * 0.5f);
    o->py = f_round((float)winH * 0.03f + 8.0f);
    o->tx = o->px + 16.0f * sc; o->tw = o->pw - 32.0f * sc; o->th = 6.0f * sc;
    o->rowH = 32.0f * sc;
    for (i = 0; i < MB_NROWS; i++) {
        o->rowTop[i] = o->py + (40.0f + 32.0f * (float)i) * sc;
        o->ty[i] = o->rowTop[i] + 24.0f * sc;
    }
}

/* ---- shaders -------------------------------------------------------------------------------- */
static const char* VS_BODY =
 "uniform vec4 uRect;\n"
 "uniform vec2 uScreen;\n"
 "VOUT vec2 vUV;\n"
 "void main(){\n"
 "#ifdef VID\n"
 "  vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
 "#else\n"
 "  vec2 q = gl_Vertex.xy * 0.5 + 0.5;\n"
 "#endif\n"
 "  vUV = q;\n"
 "  vec2 p = uRect.xy + q * uRect.zw;\n"
 "  gl_Position = vec4(p.x / uScreen.x * 2.0 - 1.0, 1.0 - p.y / uScreen.y * 2.0, 0.0, 1.0);\n"
 "}\n";

static const char* FX_BODY =
 "VIN vec2 vUV;\n"
 "uniform sampler2D uTex;\n"
 "uniform vec2  uPixel;\n"
 "uniform vec2  uSpeed;\n"
 "uniform float uDist;\n"
 "uniform float uSigma;\n"
 "uniform int   uSamples;\n"
 "uniform int   uGauss;\n"
 "uniform float uDither;\n"
 "float gauss(float x, float s){\n"
 "  return (1.0 / sqrt(2.0 * 3.1415 * (s * s))) * exp(-((x * x) / (2.0 * (s * s))));\n"
 "}\n"
 "void main(){\n"
 "  vec2 uv = vUV;\n"                                       /* image space, y down */
 "  vec2 ps = uPixel * uSpeed;\n"
 "  vec2 distort = 1.0 - abs(uv - 0.5) * 2.0;\n"
 "  ps *= mix(vec2(1.0), distort.yx * uDist, clamp(uDist, 0.0, 1.0));\n"
 "  vec2 tc  = vec2(uv.x, 1.0 - uv.y);\n"                   /* GL texture space, y up */
 "  vec2 stp = vec2(ps.x, -ps.y);\n"
 "  int h = uSamples / 2;\n"
 "  if (h > 64) h = 64;\n"
 "  float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
 "  float jit = (ign - 0.5) * uDither;\n"
 "  vec4 acc = vec4(0.0);\n"
 "#ifdef DYNLOOP\n"
 "  for (int i = -h; i <= h; ++i) {\n"
 "#else\n"
 "  for (int i = -64; i <= 64; ++i) {\n"
 "    if (i < -h || i > h) continue;\n"
 "#endif\n"
 "    float o = float(i);\n"
 "    float w = (uGauss != 0) ? gauss(o, uSigma) : 1.0;\n"
 "    acc += vec4(TEX(uTex, tc + stp * (o + jit)).rgb, 1.0) * w;\n"
 "  }\n"
 "  SETCOL(vec4(acc.rgb / acc.a, 1.0));\n"
 "}\n";

/* colour pass: ReShade "DPX/Cineon" (Loadus) followed by "Technicolor2" (Prod80 / CeeJay.dk), blended by uAmount.
   HLSL float3x3 is row-major and mul(M, v) = M*v; GLSL mat3 is filled column-major, so mul(M, v) becomes v * M here. */
static const char* GR_BODY =
 "VIN vec2 vUV;\n"
 "uniform sampler2D uTex;\n"
 "uniform float uAmount;\n"
 "const vec3  DPX_CURVE = vec3(8.0, 8.0, 8.0);\n"
 "const vec3  DPX_C = vec3(0.36, 0.36, 0.34);\n"
 "const float DPX_CONTRAST = 0.1;\n"
 "const float DPX_SAT = 3.0;\n"
 "const float DPX_COLORFUL = 2.5;\n"
 "const float DPX_STRENGTH = 0.20;\n"
 "const vec3  TC_COLOR = vec3(0.2, 0.2, 0.2);\n"
 "const float TC_BRIGHT = 1.0;\n"
 "const float TC_SAT = 1.0;\n"
 "const float TC_STRENGTH = 1.0;\n"
 "const mat3 DPX_RGB = mat3(2.6714711726599600, -1.2672360578624100, -0.4109956021722270,\n"
 "                          -1.0251070293466400,  1.9840911624108900,  0.0439502493584124,\n"
 "                           0.0610009456429445, -0.2236707508128630,  1.1590210416706100);\n"
 "const mat3 DPX_XYZ = mat3(0.5003033835433160, 0.3380975732227390, 0.1645897795458570,\n"
 "                          0.2579688942747580, 0.6761952591447060, 0.0658358459823868,\n"
 "                          0.0234517888692628, 0.1126992737203000, 0.8668396731242010);\n"
 "void main(){\n"
 "  vec3 inp = TEX(uTex, vec2(vUV.x, 1.0 - vUV.y)).rgb;\n"
 /* ---- DPX ---- */
 "  vec3 B = inp * (1.0 - DPX_CONTRAST) + vec3(0.5 * DPX_CONTRAST);\n"
 "  vec3 Bt = 1.0 / (1.0 + exp(DPX_CURVE / 2.0));\n"
 "  B = (1.0 / (1.0 + exp(-DPX_CURVE * (B - DPX_C)))) / (-2.0 * Bt + 1.0) + (-Bt / (-2.0 * Bt + 1.0));\n"
 "  float value = max(max(B.r, B.g), B.b);\n"
 "  vec3 col = B / max(value, 0.00001);\n"
 "  col = pow(abs(col), vec3(1.0 / DPX_COLORFUL));\n"
 "  vec3 c0 = col * value;\n"
 "  c0 = c0 * DPX_XYZ;\n"
 "  float luma = dot(c0, vec3(0.30, 0.59, 0.11));\n"
 "  c0 = vec3((1.0 - DPX_SAT) * luma) + DPX_SAT * c0;\n"
 "  c0 = c0 * DPX_RGB;\n"
 "  vec3 d = mix(inp, c0, DPX_STRENGTH);\n"
 /* ---- Technicolor2 on the DPX result ---- */
 "  vec3 color = clamp(d, 0.0, 1.0);\n"
 "  vec3 temp = 1.0 - color;\n"
 "  vec3 target = temp.grg;\n"
 "  vec3 target2 = temp.bbr;\n"
 "  vec3 temp2 = color * target;\n"
 "  temp2 *= target2;\n"
 "  temp = temp2 * TC_COLOR;\n"
 "  temp2 *= TC_BRIGHT;\n"
 "  target = temp.grg;\n"
 "  target2 = temp.bbr;\n"
 "  temp = color - target;\n"
 "  temp += temp2;\n"
 "  temp2 = temp - target2;\n"
 "  color = mix(color, temp2, TC_STRENGTH);\n"
 "  color = mix(vec3(dot(color, vec3(0.333))), color, TC_SAT);\n"
 "  SETCOL(vec4(clamp(mix(inp, color, uAmount), 0.0, 1.0), 1.0));\n"
 "}\n";

static const char* UI_BODY =
 "VIN vec2 vUV;\n"
 "uniform sampler2D uTex;\n"
 "uniform vec4  uColor;\n"
 "uniform vec4  uColor2;\n"
 "uniform vec4  uUV;\n"
 "uniform int   uMode;\n"
 "uniform float uTime;\n"
 "void main(){\n"
 "  vec4 c = uColor;\n"
 "  if (uMode == 1) {\n"
 "    c.a *= TEX(uTex, uUV.xy + vUV * uUV.zw).a;\n"
 "  } else if (uMode == 2) {\n"                           /* panel body: scanlines + falling code rain + sweep (uUV = w, h, scale) */
 "    vec2 p = vec2(vUV.x * uUV.x, vUV.y * uUV.y);\n"
 "    float s = max(uUV.z, 0.5);\n"
 "    float cw = 9.0 * s;\n"
 "    float rh = 12.0 * s;\n"
 "    float col = floor(p.x / cw);\n"
 "    float row = floor(p.y / rh);\n"
 "    float h1 = fract(sin(col * 12.9898) * 43758.5453);\n"
 "    float h2 = fract(sin(col * 78.233 + 1.7) * 12543.1357);\n"
 "    float head = fract(h1 + uTime * (0.15 + 0.30 * h2)) * (uUV.y / rh + 10.0);\n"
 "    float d = head - row;\n"
 "    float tr = (d >= 0.0 && d < 10.0) ? (1.0 - d / 10.0) : 0.0;\n"
 "    float g = step(0.4, fract(sin(col * 7.1 + row * 3.7 + floor(uTime * 6.0) * 1.3) * 9999.0));\n"
 "    float rain = tr * tr * g * step(0.45, h2) * step(fract(p.x / cw), 0.6) * step(fract(p.y / rh), 0.75);\n"
 "    float sl = 0.5 + 0.5 * sin(gl_FragCoord.y * 1.3 - uTime * 3.0);\n"
 "    c.a *= 0.88 + 0.12 * sl;\n"
 "    c.rgb = mix(c.rgb, uColor2.rgb, vUV.y * 0.7);\n"
 "    c.rgb += vec3(0.10, 0.85, 0.30) * rain * 0.45;\n"
 "    c.rgb += vec3(0.10, 0.60, 0.25) * 0.12 * clamp(1.0 - abs(vUV.y - fract(uTime * 0.30)) * 14.0, 0.0, 1.0);\n"
 "    c.rgb += vec3(uColor2.a * 0.10);\n"                /* uColor2.a = glitch flash */
 "    c.a = clamp(c.a + rain * 0.25, 0.0, 1.0);\n"
 "  } else if (uMode == 3) {\n"
 "    c = mix(uColor, uColor2, vUV.x);\n"
 "  } else if (uMode == 4) {\n"                          /* temporal blend: previous frame */
 "    float w = 1.0 - pow(1.0 - clamp(uColor.a, 0.0, 0.95), uColor2.x);\n"
 "    c = vec4(TEX(uTex, vec2(vUV.x, 1.0 - vUV.y)).rgb, w);\n"
 "  }\n"
 "  SETCOL(c);\n"
 "}\n";

static unsigned compile(int type, const char* prefix, const char* body, const char* what)
{
    const char* src[2]; GLint ok = 0; char log[512]; GLsizei n = 0;
    unsigned s = glCreateShader(type);
    src[0] = prefix; src[1] = body;
    glShaderSource(s, 2, src, 0);
    glCompileShader(s);
    glGetShaderiv(s, 0x8B81, &ok);
    if (!ok) {
        log[0] = 0;
        glGetShaderInfoLog(s, 500, &n, log); if (n < 0 || n > 500) n = 0; log[n] = 0;
        logs("shader compile error:"); logs(what); logs(log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static unsigned link2(unsigned vs, unsigned fs, const char* what)
{
    GLint ok = 0; char log[512]; GLsizei n = 0;
    unsigned p;
    if (!vs || !fs) return 0;
    p = glCreateProgram();
    glAttachShader(p, vs); glAttachShader(p, fs);
    glLinkProgram(p);
    glGetProgramiv(p, 0x8B82, &ok);
    if (!ok) {
        log[0] = 0;
        glGetProgramInfoLog(p, 500, &n, log); if (n < 0 || n > 500) n = 0; log[n] = 0;
        logs("program link error:"); logs(what); logs(log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

static int build_programs(MBCtx* c, int vid, const char* ver)
{
    char vsP[160], fsP[260], fxP[300]; unsigned vs, fx, gr, ui;
    const char* a; char* d;

    /* vertex prefix */
    d = vsP; a = ver; while (*a) *d++ = *a++;
    a = vid ? "\n#define VID 1\n#define VOUT out\n" : "\n#define VOUT varying\n";
    while (*a) *d++ = *a++;
    *d = 0;
    /* fragment prefix */
    d = fsP; a = ver; while (*a) *d++ = *a++;
    a = vid ? "\n#define VIN in\n#define TEX texture\nout vec4 oColor;\n#define SETCOL(c) oColor = (c)\n"
            : "\n#define VIN varying\n#define TEX texture2D\n#define SETCOL(c) gl_FragColor = (c)\n";
    while (*a) *d++ = *a++;
    *d = 0;

    vs = compile(0x8B31, vsP, VS_BODY, "vertex");
    /* first try the dynamic-bound loop, fall back to the constant-bound one on picky drivers */
    d = fxP; a = fsP; while (*a) *d++ = *a++;
    a = "\n#define DYNLOOP 1\n"; while (*a) *d++ = *a++;
    *d = 0;
    fx = compile(0x8B30, fxP, FX_BODY, "effect fragment");
    c->progFx = link2(vs, fx, "effect");
    if (!c->progFx) {
        logs("retrying effect shader with constant loop bounds");
        if (fx) glDeleteShader(fx);
        fx = compile(0x8B30, fsP, FX_BODY, "effect fragment (fallback)");
        c->progFx = link2(vs, fx, "effect (fallback)");
    }
    gr = compile(0x8B30, fsP, GR_BODY, "colour fragment");
    c->progGr = link2(vs, gr, "colour");
    ui = compile(0x8B30, fsP, UI_BODY, "ui fragment");
    c->progUi = link2(vs, ui, "ui");
    if (vs) glDeleteShader(vs);
    if (fx) glDeleteShader(fx);
    if (gr) glDeleteShader(gr);
    if (ui) glDeleteShader(ui);
    if (!c->progGr) logs("colour pass unavailable (DPX / Technicolor2 disabled)");   /* blur + panel still work */
    if (!c->progFx || !c->progUi) {
        if (c->progFx) { glDeleteProgram(c->progFx); c->progFx = 0; }
        if (c->progGr) { glDeleteProgram(c->progGr); c->progGr = 0; }
        if (c->progUi) { glDeleteProgram(c->progUi); c->progUi = 0; }
        return 0;
    }
    c->fx_uTex = glGetUniformLocation(c->progFx, "uTex");
    c->fx_uRect = glGetUniformLocation(c->progFx, "uRect");
    c->fx_uScreen = glGetUniformLocation(c->progFx, "uScreen");
    c->fx_uPixel = glGetUniformLocation(c->progFx, "uPixel");
    c->fx_uSpeed = glGetUniformLocation(c->progFx, "uSpeed");
    c->fx_uDist = glGetUniformLocation(c->progFx, "uDist");
    c->fx_uSigma = glGetUniformLocation(c->progFx, "uSigma");
    c->fx_uSamples = glGetUniformLocation(c->progFx, "uSamples");
    c->fx_uGauss = glGetUniformLocation(c->progFx, "uGauss");
    c->fx_uDither = glGetUniformLocation(c->progFx, "uDither");
    if (c->progGr) {
        c->gr_uTex = glGetUniformLocation(c->progGr, "uTex");
        c->gr_uRect = glGetUniformLocation(c->progGr, "uRect");
        c->gr_uScreen = glGetUniformLocation(c->progGr, "uScreen");
        c->gr_uAmount = glGetUniformLocation(c->progGr, "uAmount");
    }
    c->ui_uTex = glGetUniformLocation(c->progUi, "uTex");
    c->ui_uRect = glGetUniformLocation(c->progUi, "uRect");
    c->ui_uScreen = glGetUniformLocation(c->progUi, "uScreen");
    c->ui_uColor = glGetUniformLocation(c->progUi, "uColor");
    c->ui_uColor2 = glGetUniformLocation(c->progUi, "uColor2");
    c->ui_uUV = glGetUniformLocation(c->progUi, "uUV");
    c->ui_uMode = glGetUniformLocation(c->progUi, "uMode");
    c->ui_uTime = glGetUniformLocation(c->progUi, "uTime");
    return 1;
}

/* ---- saved GL state ------------------------------------------------------------------------ */
#define NCAPS 10
typedef struct Saved {
    GLint prog, activeTex, tex0, sampler0, vao, drawFbo, readFbo, readBuf, vp[4];
    GLint pm[2], bsrc, bdst, bsrcA, bdstA, beq, beqA;
    GLint ps[4];
    GLboolean cap[NCAPS];
    GLboolean cm[4];
} Saved;

static GLenum capList[NCAPS];
static int capCount;

static void quad(MBCtx* c)
{
    if (c->vid) {
        glDrawArrays(0x0005, 0, 4);
    } else {
        glBegin(0x0005);
        glVertex2f(-1.f, -1.f); glVertex2f(1.f, -1.f); glVertex2f(-1.f, 1.f); glVertex2f(1.f, 1.f);
        glEnd();
    }
}

/* ---- UI primitives ------------------------------------------------------------------------- */
static int g_W, g_H;

static void ui_rect(MBCtx* c, float x, float y, float w, float h,
                    float r, float g, float b, float a,
                    int mode, float r2, float g2, float b2, float a2)
{
    float x0 = f_round(x), y0 = f_round(y);
    float x1 = f_round(x + w), y1 = f_round(y + h);
    if (x1 - x0 < 1.f) x1 = x0 + 1.f;
    if (y1 - y0 < 1.f) y1 = y0 + 1.f;
    glUniform4f(c->ui_uRect, x0, y0, x1 - x0, y1 - y0);
    glUniform4f(c->ui_uColor, r, g, b, a);
    glUniform4f(c->ui_uColor2, r2, g2, b2, a2);
    glUniform1i(c->ui_uMode, mode);
    quad(c);
}

static void ui_flat(MBCtx* c, float x, float y, float w, float h, float r, float g, float b, float a)
{
    ui_rect(c, x, y, w, h, r, g, b, a, 0, 0, 0, 0, 0);
}

/* text; atlas is bound to unit 0, glyph quad = 24x40 design units, advance MB_ADV */
static void ui_text(MBCtx* c, float x, float y, float sc, const char* s,
                    float r, float g, float b, float a)
{
    int i;
    glUniform1i(c->ui_uMode, 1);
    glUniform4f(c->ui_uColor, r, g, b, a);
    for (i = 0; s[i]; i++) {
        int ch = (unsigned char)s[i];
        int idx, col, row;
        if (ch < 33 || ch > 126) continue;       /* space or unsupported */
        idx = ch - 32; col = idx % 16; row = idx / 16;
        glUniform4f(c->ui_uUV, (float)(col * MB_CELL_W) / (float)MB_FONT_W,
                               (float)(row * MB_CELL_H) / (float)MB_FONT_H,
                               (float)MB_CELL_W / (float)MB_FONT_W,
                               (float)MB_CELL_H / (float)MB_FONT_H);
        glUniform4f(c->ui_uRect, f_round(x + (float)(i * MB_ADV) * sc), f_round(y),
                    (float)MB_CELL_W * sc, (float)MB_CELL_H * sc);
        quad(c);
    }
}

static float text_w(const char* s, float sc) { return (float)(s_len(s) * MB_ADV) * sc; }

static void itoa_pct(char* out, int v)
{
    char t[16]; int n = 0, neg = 0, i = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) t[n++] = '0';
    while (v > 0 && n < 12) { t[n++] = (char)('0' + v % 10); v /= 10; }
    if (neg) out[i++] = '-';
    while (n > 0) out[i++] = t[--n];
    out[i++] = '%'; out[i] = 0;
}

static void draw_panel(MBCtx* c, const MBFrame* f)
{
    static const char* const LABEL[MB_NROWS] = { "BLUR", "COLOR" };
    MBLayout L; float sc, ts, X, Y, age, rv, bodyH, tAge, pulse, bt, bl, fade;
    unsigned slot = 0; float gl = 0.f; int i, k;
    char pct[24];

    mb_layout(f->winW, f->winH, &L);
    sc = L.sc; ts = sc * MB_TS; X = L.px; Y = L.py;
    age = f->panelAge < 0.f ? 0.f : f->panelAge;
    rv = f_clamp(age / 0.30f, 0.f, 1.f); rv = 1.f - (1.f - rv) * (1.f - rv);     /* boot: body unrolls in 0.3 s */
    bodyH = L.ph * rv;
    tAge = age - 0.30f;                                                          /* time since the body finished unrolling */
    if (tAge > 1.0f) {                                                           /* occasional glitch burst (~every 2-3 s) */
        slot = (unsigned)(f->time * 6.0f);
        if (rnd(slot * 2654435761u + 17u) > 0.93f) gl = 1.f;
    }
    pulse = 0.55f + 0.30f * f_tri(f->time * 0.7f);

    /* scanline / code-rain body */
    glUniform4f(c->ui_uUV, L.pw, bodyH, sc, 0.f);
    ui_rect(c, X, Y, L.pw, bodyH, 0.01f, 0.06f, 0.03f, 0.74f, 2, 0.02f, 0.20f, 0.09f, gl);

    /* border + corner brackets (they follow the unrolling body) */
    bt = f_round(1.5f * sc); if (bt < 1.f) bt = 1.f;
    ui_flat(c, X, Y, L.pw, bt, 0.20f, 1.f, 0.45f, pulse);
    ui_flat(c, X, Y + bodyH - bt, L.pw, bt, 0.20f, 1.f, 0.45f, pulse);
    ui_flat(c, X, Y, bt, bodyH, 0.20f, 1.f, 0.45f, pulse);
    ui_flat(c, X + L.pw - bt, Y, bt, bodyH, 0.20f, 1.f, 0.45f, pulse);
    bl = 14.0f * sc; if (bl > bodyH) bl = bodyH;
    {
        float t = f_round(2.5f * sc); if (t < 2.f) t = 2.f;
        ui_flat(c, X - 1, Y - 1, bl, t, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X - 1, Y - 1, t, bl, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X + L.pw - bl + 1, Y - 1, bl, t, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X + L.pw - t + 1, Y - 1, t, bl, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X - 1, Y + bodyH - t + 1, bl, t, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X - 1, Y + bodyH - bl + 1, t, bl, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X + L.pw - bl + 1, Y + bodyH - t + 1, bl, t, 0.55f, 1.f, 0.70f, 1.f);
        ui_flat(c, X + L.pw - t + 1, Y + bodyH - bl + 1, t, bl, 0.55f, 1.f, 0.70f, 1.f);
    }
    if (gl > 0.f) {                                                              /* glitch tear: a bright horizontal band */
        float hh = (3.0f + 6.0f * rnd(slot * 77u + 9u)) * sc;
        ui_flat(c, X, Y + rnd(slot * 31u + 5u) * (L.ph - hh), L.pw, hh, 0.30f, 1.f, 0.60f, 0.20f);
    }
    if (rv < 1.f) return;                                                        /* contents appear once the body is open */

    glBindTexture(0x0DE1, c->fontTex);
    glUniform1i(c->ui_uTex, 0);

    /* title: typed out character by character with a blinking cursor, chromatic split while glitching */
    {
        const char* t = f->title ? f->title : "";
        int len = s_len(t), n = (int)(tAge * 38.0f), nn = 0; char buf[64];
        float tw, tx, ty = Y + 8.0f * sc, fa = 0.88f + 0.12f * f_tri(f->time * 5.0f);
        if (len > 48) len = 48;
        if (n > len) n = len;
        for (k = 0; k < n; k++) buf[nn++] = t[k];
        if (n < len || f_fract(f->time * 1.6f) < 0.5f) buf[nn++] = '_';
        buf[nn] = 0;
        tw = (float)(len * MB_ADV) * ts; tx = X + (L.pw - tw) * 0.5f;           /* centred on the full title: no jumping while typing */
        ui_text(c, tx - 1.0f * sc, ty, ts, buf, 0.15f, 1.f, 0.45f, 0.28f);
        ui_text(c, tx + 1.0f * sc, ty, ts, buf, 0.15f, 1.f, 0.45f, 0.28f);
        if (gl > 0.f) {
            ui_text(c, tx - 3.0f * sc, ty, ts, buf, 1.f, 0.20f, 0.25f, 0.75f);
            ui_text(c, tx + 3.0f * sc, ty, ts, buf, 0.20f, 0.90f, 1.f, 0.75f);
            tx += (rnd(slot * 13u + 3u) - 0.5f) * 6.0f * sc;
        }
        ui_text(c, tx, ty, ts, buf, 0.75f, 1.f, 0.82f, fa);
    }
    /* divider draws itself from the left */
    ui_flat(c, X + 16.0f * sc, Y + 32.0f * sc, (L.pw - 32.0f * sc) * f_clamp(tAge * 3.0f, 0.f, 1.f), bt, 0.20f, 1.f, 0.45f, 0.5f);

    /* slider rows (fade in one after another) */
    for (i = 0; i < MB_NROWS; i++) {
        float a = f_clamp((tAge - 0.10f - 0.07f * (float)i) / 0.18f, 0.f, 1.f);
        float top = L.rowTop[i], ty = L.ty[i], fl = f_clamp(f->fill[i], 0.f, 1.f);
        float kx = L.tx + fl * L.tw, tk = f_round(0.8f * sc);
        int act = f->drag == i + 1, hov = f->hover == i + 1;
        if (a <= 0.f) continue;
        if (tk < 1.f) tk = 1.f;
        ui_text(c, X + 16.0f * sc, top, ts, LABEL[i],
                act ? 0.90f : 0.40f, act ? 1.f : 0.95f, act ? 0.95f : 0.60f, 0.95f * a);
        itoa_pct(pct, (int)f_round(f->percent[i]));
        ui_text(c, X + L.pw - 16.0f * sc - text_w(pct, ts), top, ts, pct, 0.85f, 1.f, 0.90f, a);

        ui_flat(c, L.tx, ty, L.tw, L.th, 0.02f, 0.16f, 0.07f, 0.90f * a);
        if (fl > 0.f)
            ui_rect(c, L.tx, ty, fl * L.tw, L.th, 0.10f, 0.90f, 0.35f, a, 3, 0.30f, 1.0f, 0.95f, a);
        for (k = 1; k < 10; k++)                                                 /* 10% tick marks */
            ui_flat(c, L.tx + L.tw * (float)k * 0.1f, ty, tk, L.th, 0.f, 0.05f, 0.02f, 0.55f * a);
        if (act || hov) {
            ui_flat(c, L.tx, ty - tk, L.tw, tk, 0.50f, 1.f, 0.70f, 0.80f * a);
            ui_flat(c, L.tx, ty + L.th, L.tw, tk, 0.50f, 1.f, 0.70f, 0.80f * a);
        }
        ui_flat(c, kx - 5.0f * sc, ty + L.th * 0.5f - 11.0f * sc, 10.0f * sc, 22.0f * sc, 0.20f, 1.f, 0.45f, (act ? 0.45f : 0.22f) * a);
        ui_flat(c, kx - 2.5f * sc, ty + L.th * 0.5f - 8.0f * sc, 5.0f * sc, 16.0f * sc, 0.85f, 1.f, 0.90f, a);
    }

    /* footer hint */
    fade = f_clamp((tAge - 0.50f) / 0.30f, 0.f, 1.f);
    {
        const char* h = f->help ? f->help : "F1 Close";
        ui_text(c, X + (L.pw - text_w(h, ts)) * 0.5f, Y + (PANEL_H - 24.0f) * sc, ts, h, 0.45f, 0.90f, 0.60f, 0.85f * fade);
    }
}

/* ---- context init / main entry -------------------------------------------------------------- */
static void upload_font(MBCtx* c)
{
    static unsigned char rgba[MB_FONT_W * MB_FONT_H * 4];
    GLint pb = 0, a = 4, rl = 0, sr = 0, sp = 0;
    int i;
    for (i = 0; i < MB_FONT_W * MB_FONT_H; i++) {
        rgba[i * 4 + 0] = 255; rgba[i * 4 + 1] = 255; rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = MB_FONT[i];
    }
    glGenTextures(1, &c->fontTex);
    glBindTexture(0x0DE1, c->fontTex);
    glTexParameteri(0x0DE1, 0x2801, 0x2601);
    glTexParameteri(0x0DE1, 0x2800, 0x2601);
    glTexParameteri(0x0DE1, 0x2802, 0x812F);
    glTexParameteri(0x0DE1, 0x2803, 0x812F);
    if (glBindBuffer) { glGetIntegerv(0x88EF, &pb); if (pb) glBindBuffer(0x88EC, 0); }
    glGetIntegerv(0x0CF5, &a); glGetIntegerv(0x0CF2, &rl); glGetIntegerv(0x0CF3, &sr); glGetIntegerv(0x0CF4, &sp);
    glPixelStorei(0x0CF5, 4); glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF3, 0); glPixelStorei(0x0CF4, 0);
    glTexImage2D(0x0DE1, 0, 0x8058, MB_FONT_W, MB_FONT_H, 0, 0x1908, 0x1401, rgba);
    glPixelStorei(0x0CF5, a); glPixelStorei(0x0CF2, rl); glPixelStorei(0x0CF3, sr); glPixelStorei(0x0CF4, sp);
    if (pb) glBindBuffer(0x88EC, (GLuint)pb);
}

static int parse_version(MBCtx* c)
{
    const GLubyte* v = glGetString(0x1F02);
    const char* s = (const char*)v;
    if (!s) return 0;
    if (s[0] == 'O' && s[1] == 'p' && s[2] == 'e' && s[3] == 'n' && s[4] == 'G' && s[5] == 'L' && s[6] == ' ' && s[7] == 'E')
        { logs("GLES context, skipping"); return 0; }
    c->major = s[0] - '0';
    c->minor = (s[1] == '.') ? s[2] - '0' : 0;
    if (c->major < 2 || c->major > 9) { logs("unsupported GL_VERSION"); return 0; }
    return 1;
}

static void init_caps(MBCtx* c)
{
    GLint mask = 0;
    capCount = 0;
    capList[capCount++] = 0x0B71; /* depth test */
    capList[capCount++] = 0x0BE2; /* blend */
    capList[capCount++] = 0x0B44; /* cull */
    capList[capCount++] = 0x0C11; /* scissor */
    capList[capCount++] = 0x0B90; /* stencil */
    capList[capCount++] = 0x0BF2; /* color logic op */
    capList[capCount++] = 0x809E; /* sample alpha to coverage */
    c->compat = 1;
    if (c->major > 3 || (c->major == 3 && c->minor >= 2)) {
        glGetIntegerv(0x9126, &mask);
        c->compat = (mask & 2) ? 1 : 0;
    }
    c->useAlphaTest = c->compat;
    if (c->useAlphaTest) capList[capCount++] = 0x0BC0;
    c->hasSrgb = c->major >= 3;
    if (c->hasSrgb) capList[capCount++] = 0x8DB9;
}

static int init_ctx(MBCtx* c, MBLoader ld)
{
    const char* ver;
    if (!load_gl(ld)) return 0;
    if (!parse_version(c)) return 0;
    init_caps(c);
    c->hasVao = (c->major >= 3) && glGenVertexArrays && glBindVertexArray;
    c->hasFbo = (c->major >= 3) && glBindFramebuffer;
    c->hasSampler = (c->major > 3 || (c->major == 3 && c->minor >= 3)) && glBindSampler;
    ver = (c->major > 3 || (c->major == 3 && c->minor >= 2)) ? "#version 150" : "#version 130";
    c->vid = 0;
    if (c->hasVao && !mb_debug_force120) {
        c->vid = 1;
        if (!build_programs(c, 1, ver)) c->vid = 0;
    }
    if (!c->vid) {
        if (!(c->compat || c->major < 3)) { logs("core context without usable shaders, effect disabled"); return 0; }
        if (!build_programs(c, 0, "#version 120")) return 0;
    }
    glGenTextures(1, &c->tex);
    glGenTextures(1, &c->hist);
    if (c->hasVao) glGenVertexArrays(1, &c->vao);
    return 1;
}

static void restore_caps(Saved* s)
{
    int i;
    for (i = 0; i < capCount; i++) { if (s->cap[i]) glEnable(capList[i]); else glDisable(capList[i]); }
}

/* copy the finished back buffer into c->tex (unit 0) so a pass can read it while drawing over it */
static void grab_frame(MBCtx* c, const MBFrame* f)
{
    glBindTexture(0x0DE1, c->tex);
    if (c->texW != f->winW || c->texH != f->winH) {
        glCopyTexImage2D(0x0DE1, 0, 0x1907, 0, 0, f->winW, f->winH, 0);
        glTexParameteri(0x0DE1, 0x2801, 0x2601);
        glTexParameteri(0x0DE1, 0x2800, 0x2601);
        glTexParameteri(0x0DE1, 0x2802, 0x812F);
        glTexParameteri(0x0DE1, 0x2803, 0x812F);
        c->texW = f->winW; c->texH = f->winH;
    } else {
        glCopyTexSubImage2D(0x0DE1, 0, 0, 0, 0, 0, f->winW, f->winH);
    }
}

int mb_render(MBCtx* c, MBLoader ld, const MBFrame* f)
{
    Saved s; int i, freshFont = 0, needTmp, grade;
    { char* z = (char*)&s; for (i = 0; i < (int)sizeof s; i++) z[i] = 0; }
    if (c->state == 2) return 0;
    if (c->state == 0) {
        if (!init_ctx(c, ld)) { int k; c->state = 2; for (k = 0; k < 8; k++) if (glGetError() == 0) break; return 0; }
        c->state = 1;
        freshFont = 1;
        logs("effect initialised for context");
    }
    g_W = f->winW; g_H = f->winH;

    /* ---- save ---- */
    glGetIntegerv(0x8B8D, &s.prog);
    glGetIntegerv(0x84E0, &s.activeTex);
    if (c->hasFbo) { glGetIntegerv(0x8CA6, &s.drawFbo); glGetIntegerv(0x8CAA, &s.readFbo); }
    glGetIntegerv(0x0BA2, s.vp);
    glActiveTexture(0x84C0);
    glGetIntegerv(0x8069, &s.tex0);
    if (c->hasSampler) glGetIntegerv(0x8919, &s.sampler0);
    if (c->hasVao) glGetIntegerv(0x85B5, &s.vao);
    glGetIntegerv(0x0B40, s.pm);
    glGetIntegerv(0x0C02, &s.readBuf);
    glGetBooleanv(0x0C23, s.cm);
    for (i = 0; i < capCount; i++) s.cap[i] = glIsEnabled(capList[i]);
    if (glBlendFuncSeparate) {
        glGetIntegerv(0x80C9, &s.bsrc); glGetIntegerv(0x80C8, &s.bdst);
        glGetIntegerv(0x80CB, &s.bsrcA); glGetIntegerv(0x80CA, &s.bdstA);
    } else { glGetIntegerv(0x0BE1, &s.bsrc); glGetIntegerv(0x0BE0, &s.bdst); s.bsrcA = s.bsrc; s.bdstA = s.bdst; }
    if (glBlendEquationSeparate) { glGetIntegerv(0x8009, &s.beq); glGetIntegerv(0x883D, &s.beqA); }

    /* ---- set our state ---- */
    if (c->hasFbo) glBindFramebuffer(0x8D40, 0);
    glReadBuffer(0x0405);
    glViewport(0, 0, f->winW, f->winH);
    for (i = 0; i < capCount; i++) glDisable(capList[i]);
    glColorMask(1, 1, 1, 1);
    if (s.pm[0] != 0x1B02 || s.pm[1] != 0x1B02) glPolygonMode(0x0408, 0x1B02);
    if (c->hasVao) glBindVertexArray(c->vao);
    if (c->hasSampler) glBindSampler(0, 0);
    if (freshFont) upload_font(c);

    /* ---- blur pass ---- */
    if (f->effect) {
        grab_frame(c, f);
        glUseProgram(c->progFx);
        glUniform1i(c->fx_uTex, 0);
        glUniform4f(c->fx_uRect, 0.f, 0.f, (float)f->winW, (float)f->winH);
        glUniform2f(c->fx_uScreen, (float)f->winW, (float)f->winH);
        glUniform2f(c->fx_uPixel, 1.0f / (float)f->winW, 1.0f / (float)f->winH);
        glUniform2f(c->fx_uSpeed, f->speedX, f->speedY);
        glUniform1f(c->fx_uDist, f->dist);
        glUniform1f(c->fx_uSigma, f->sigma < 0.01f ? 0.01f : f->sigma);
        glUniform1i(c->fx_uSamples, f->samples);
        glUniform1i(c->fx_uGauss, f->gauss);
        glUniform1f(c->fx_uDither, f->dither);
        quad(c);
    }

    /* ---- colour pass: DPX + Technicolor2 (reads the already blurred frame) ---- */
    grade = c->progGr && f->color > 0.001f;
    if (grade) {
        grab_frame(c, f);
        glUseProgram(c->progGr);
        glUniform1i(c->gr_uTex, 0);
        glUniform4f(c->gr_uRect, 0.f, 0.f, (float)f->winW, (float)f->winH);
        glUniform2f(c->gr_uScreen, (float)f->winW, (float)f->winH);
        glUniform1f(c->gr_uAmount, f_clamp(f->color, 0.f, 1.f));
        quad(c);
    }

    /* ---- shared state for the temporal blend and the panel ---- */
    needTmp = f->temporal > 0.001f;
    if (needTmp || f->panel) {
        glEnable(0x0BE2);
        if (glBlendFuncSeparate) glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
        else glBlendFunc(0x0302, 0x0303);
        if (glBlendEquationSeparate) glBlendEquationSeparate(0x8006, 0x8006);
        glUseProgram(c->progUi);
        glUniform2f(c->ui_uScreen, (float)f->winW, (float)f->winH);
        glUniform1f(c->ui_uTime, f->time);
        glUniform1i(c->ui_uTex, 0);
    }

    /* ---- temporal smoothing: mix in the previous finished frame, then store this one ---- */
    if (needTmp) {
        if (f->histReset) c->histW = 0;
        glBindTexture(0x0DE1, c->hist);
        if (c->histW != f->winW || c->histH != f->winH) {
            /* (re)capture: nothing to blend with yet, so this frame passes through unchanged */
            glCopyTexImage2D(0x0DE1, 0, 0x1907, 0, 0, f->winW, f->winH, 0);
            glTexParameteri(0x0DE1, 0x2801, 0x2601);
            glTexParameteri(0x0DE1, 0x2800, 0x2601);
            glTexParameteri(0x0DE1, 0x2802, 0x812F);
            glTexParameteri(0x0DE1, 0x2803, 0x812F);
            c->histW = f->winW; c->histH = f->winH;
        } else {
            ui_rect(c, 0.f, 0.f, (float)f->winW, (float)f->winH, 1.f, 1.f, 1.f, f->temporal,
                    4, f->dtRatio < 0.05f ? 0.05f : f->dtRatio, 0.f, 0.f, 0.f);
            glCopyTexSubImage2D(0x0DE1, 0, 0, 0, 0, 0, f->winW, f->winH);
        }
    } else {
        c->histW = 0;
    }

    /* ---- panel ---- */
    if (f->panel) draw_panel(c, f);

    /* ---- restore ---- */
    glUseProgram((GLuint)s.prog);
    if (c->hasVao) glBindVertexArray((GLuint)s.vao);
    glActiveTexture(0x84C0);
    if (c->hasSampler) glBindSampler(0, (GLuint)s.sampler0);
    glBindTexture(0x0DE1, (GLuint)s.tex0);
    glActiveTexture((GLenum)s.activeTex);
    if (s.pm[0] != 0x1B02 || s.pm[1] != 0x1B02) {
        if (s.pm[0] == s.pm[1]) glPolygonMode(0x0408, (GLenum)s.pm[0]);
        else { glPolygonMode(0x0404, (GLenum)s.pm[0]); glPolygonMode(0x0405, (GLenum)s.pm[1]); }
    }
    glColorMask(s.cm[0], s.cm[1], s.cm[2], s.cm[3]);
    if (glBlendFuncSeparate) glBlendFuncSeparate((GLenum)s.bsrc, (GLenum)s.bdst, (GLenum)s.bsrcA, (GLenum)s.bdstA);
    else glBlendFunc((GLenum)s.bsrc, (GLenum)s.bdst);
    if (glBlendEquationSeparate) glBlendEquationSeparate((GLenum)s.beq, (GLenum)s.beqA);
    restore_caps(&s);
    glReadBuffer((GLenum)s.readBuf);
    if (c->hasFbo) {
        glBindFramebuffer(0x8CA9, (GLuint)s.drawFbo);
        glBindFramebuffer(0x8CA8, (GLuint)s.readFbo);
    }
    glViewport(s.vp[0], s.vp[1], s.vp[2], s.vp[3]);
    for (i = 0; i < 8; i++) if (glGetError() == 0) break;
    return 1;
}
