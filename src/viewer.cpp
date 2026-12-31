// SceneForge — GUI application (Win32 + WGL, OpenGL 3.3 core, no external dependencies)
// Window: menu bar (File / View / Animation / Help), OpenGL orbit viewport (GGX + analytic studio
// environment + shadow map), status bar, animation clips + timeline, software PNG render, GLB export,
// drag & drop, and live MCP control (--mcp) so an AI agent can drive the same window a human sees.
#include "viewer.hpp"
#include "version.hpp"
#include "anim.hpp"
#include "render.hpp"
#include "mcp.hpp"
#include "works.hpp"
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <functional>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <GL/gl.h>
#include <io.h>
#include <fcntl.h>

using namespace sf;

#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_DEPTH_COMPONENT24 0x81A6
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_DEPTH_COMPONENT
#define GL_DEPTH_COMPONENT 0x1902
#endif
#ifndef GL_POLYGON_OFFSET_FILL
#define GL_POLYGON_OFFSET_FILL 0x8037
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001

typedef char sfGLchar;
typedef ptrdiff_t sfGLsizeiptr;
typedef unsigned int sfGLuint;
typedef int sfGLint;
typedef int sfGLsizei;
typedef unsigned int sfGLenum;
typedef unsigned int sfGLbitfield;
typedef float sfGLfloat;
typedef unsigned char sfGLboolean;

typedef sfGLuint(APIENTRY* PFN_glCreateShader)(sfGLenum);
typedef void(APIENTRY* PFN_glShaderSource)(sfGLuint, sfGLsizei, const sfGLchar* const*, const sfGLint*);
typedef void(APIENTRY* PFN_glCompileShader)(sfGLuint);
typedef void(APIENTRY* PFN_glGetShaderiv)(sfGLuint, sfGLenum, sfGLint*);
typedef void(APIENTRY* PFN_glGetShaderInfoLog)(sfGLuint, sfGLsizei, sfGLsizei*, sfGLchar*);
typedef sfGLuint(APIENTRY* PFN_glCreateProgram)(void);
typedef void(APIENTRY* PFN_glAttachShader)(sfGLuint, sfGLuint);
typedef void(APIENTRY* PFN_glLinkProgram)(sfGLuint);
typedef void(APIENTRY* PFN_glGetProgramiv)(sfGLuint, sfGLenum, sfGLint*);
typedef void(APIENTRY* PFN_glGetProgramInfoLog)(sfGLuint, sfGLsizei, sfGLsizei*, sfGLchar*);
typedef void(APIENTRY* PFN_glUseProgram)(sfGLuint);
typedef sfGLint(APIENTRY* PFN_glGetUniformLocation)(sfGLuint, const sfGLchar*);
typedef void(APIENTRY* PFN_glUniformMatrix4fv)(sfGLint, sfGLsizei, sfGLboolean, const sfGLfloat*);
typedef void(APIENTRY* PFN_glUniform3f)(sfGLint, sfGLfloat, sfGLfloat, sfGLfloat);
typedef void(APIENTRY* PFN_glUniform1f)(sfGLint, sfGLfloat);
typedef void(APIENTRY* PFN_glUniform1i)(sfGLint, sfGLint);
typedef void(APIENTRY* PFN_glUniform3fv)(sfGLint, sfGLsizei, const sfGLfloat*);
typedef void(APIENTRY* PFN_glUniform1fv)(sfGLint, sfGLsizei, const sfGLfloat*);
typedef void(APIENTRY* PFN_glUniform1iv)(sfGLint, sfGLsizei, const sfGLint*);
typedef void(APIENTRY* PFN_glGenVertexArrays)(sfGLsizei, sfGLuint*);
typedef void(APIENTRY* PFN_glBindVertexArray)(sfGLuint);
typedef void(APIENTRY* PFN_glGenBuffers)(sfGLsizei, sfGLuint*);
typedef void(APIENTRY* PFN_glBindBuffer)(sfGLenum, sfGLuint);
typedef void(APIENTRY* PFN_glBufferData)(sfGLenum, sfGLsizeiptr, const void*, sfGLenum);
typedef void(APIENTRY* PFN_glVertexAttribPointer)(sfGLuint, sfGLint, sfGLenum, sfGLboolean, sfGLsizei, const void*);
typedef void(APIENTRY* PFN_glEnableVertexAttribArray)(sfGLuint);
typedef void(APIENTRY* PFN_glActiveTexture)(sfGLenum);
typedef void(APIENTRY* PFN_glGenFramebuffers)(sfGLsizei, sfGLuint*);
typedef void(APIENTRY* PFN_glBindFramebuffer)(sfGLenum, sfGLuint);
typedef void(APIENTRY* PFN_glDeleteFramebuffers)(sfGLsizei, const sfGLuint*);
typedef void(APIENTRY* PFN_glFramebufferTexture2D)(sfGLenum, sfGLenum, sfGLenum, sfGLuint, sfGLint);
typedef sfGLenum(APIENTRY* PFN_glCheckFramebufferStatus)(sfGLenum);
typedef HGLRC(APIENTRY* PFN_wglCreateContextAttribsARB)(HDC, HGLRC, const int*);
typedef BOOL(APIENTRY* PFN_wglSwapIntervalEXT)(int);

struct GL {
    PFN_glCreateShader CreateShader = nullptr;
    PFN_glShaderSource ShaderSource = nullptr;
    PFN_glCompileShader CompileShader = nullptr;
    PFN_glGetShaderiv GetShaderiv = nullptr;
    PFN_glGetShaderInfoLog GetShaderInfoLog = nullptr;
    PFN_glCreateProgram CreateProgram = nullptr;
    PFN_glAttachShader AttachShader = nullptr;
    PFN_glLinkProgram LinkProgram = nullptr;
    PFN_glGetProgramiv GetProgramiv = nullptr;
    PFN_glGetProgramInfoLog GetProgramInfoLog = nullptr;
    PFN_glUseProgram UseProgram = nullptr;
    PFN_glGetUniformLocation GetUniformLocation = nullptr;
    PFN_glUniformMatrix4fv UniformMatrix4fv = nullptr;
    PFN_glUniform3f Uniform3f = nullptr;
    PFN_glUniform1f Uniform1f = nullptr;
    PFN_glUniform1i Uniform1i = nullptr;
    PFN_glUniform3fv Uniform3fv = nullptr;
    PFN_glUniform1fv Uniform1fv = nullptr;
    PFN_glUniform1iv Uniform1iv = nullptr;
    PFN_glGenVertexArrays GenVertexArrays = nullptr;
    PFN_glBindVertexArray BindVertexArray = nullptr;
    PFN_glGenBuffers GenBuffers = nullptr;
    PFN_glBindBuffer BindBuffer = nullptr;
    PFN_glBufferData BufferData = nullptr;
    PFN_glVertexAttribPointer VertexAttribPointer = nullptr;
    PFN_glEnableVertexAttribArray EnableVertexAttribArray = nullptr;
    PFN_glActiveTexture ActiveTexture = nullptr;
    PFN_glGenFramebuffers GenFramebuffers = nullptr;
    PFN_glBindFramebuffer BindFramebuffer = nullptr;
    PFN_glDeleteFramebuffers DeleteFramebuffers = nullptr;
    PFN_glFramebufferTexture2D FramebufferTexture2D = nullptr;
    PFN_glCheckFramebufferStatus CheckFramebufferStatus = nullptr;
};

static GL g_gl;

template <typename T>
static bool loadProc(T& fn, const char* name) {
    fn = reinterpret_cast<T>(reinterpret_cast<void*>(wglGetProcAddress(name)));
    return fn != nullptr;
}

// ---------- GLSL 330 shaders (mirror of render.cpp: GGX Cook-Torrance, analytic studio env, shadow PCF) ----------

static const char* kBgVS =
    "#version 330 core\n"
    "out vec2 vNdc;\n"
    "void main() {\n"
    "  vec2 p = vec2(float((gl_VertexID & 1) << 2) - 1.0, float((gl_VertexID & 2) << 1) - 1.0);\n"
    "  vNdc = p;\n"
    "  gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

static const char* kBgFS =
    "#version 330 core\n"
    "in vec2 vNdc;\n"
    "out vec4 FragColor;\n"
    "uniform vec3 uTop;\n"
    "uniform vec3 uBottom;\n"
    "uniform int uGradient;\n"
    "void main() {\n"
    "  float t = 1.0 - (vNdc.y * 0.5 + 0.5);\n"
    "  vec3 c = (uGradient != 0) ? mix(uTop, uBottom, t) : uBottom;\n"
    "  FragColor = vec4(c, 1.0);\n"
    "}\n";

static const char* kDepthVS =
    "#version 330 core\n"
    "layout(location=0) in vec3 aPos;\n"
    "uniform mat4 uLightVP;\n"
    "uniform mat4 uModel;\n"
    "void main() { gl_Position = uLightVP * uModel * vec4(aPos, 1.0); }\n";

static const char* kDepthFS =
    "#version 330 core\n"
    "void main() {}\n";

static const char* kVS =
    "#version 330 core\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec3 aNormal;\n"
    "uniform mat4 uVP;\n"
    "uniform mat4 uModel;\n"
    "uniform mat4 uNormalMat;\n"
    "out vec3 vWorldPos;\n"
    "out vec3 vNormal;\n"
    "void main() {\n"
    "  vec4 wp = uModel * vec4(aPos, 1.0);\n"
    "  vWorldPos = wp.xyz;\n"
    "  vNormal = mat3(uNormalMat) * aNormal;\n"
    "  gl_Position = uVP * wp;\n"
    "}\n";

static const char* kFS =
    "#version 330 core\n"
    "in vec3 vWorldPos;\n"
    "in vec3 vNormal;\n"
    "out vec4 FragColor;\n"
    "#define PI 3.14159265358979\n"
    "uniform vec3 uColor;\n"
    "uniform vec3 uEmissive;\n"
    "uniform float uMetallic;\n"
    "uniform float uRoughness;\n"
    "uniform float uOpacity;\n"
    "uniform int uDoubleSided;\n"
    "uniform vec3 uEye;\n"
    "uniform vec3 uAmbient;\n"
    "uniform float uExposure;\n"
    "uniform int uEnvEnabled;\n"
    "uniform float uEnvIntensity;\n"
    "uniform int uLightCount;\n"
    "uniform int uLightType[16];\n"
    "uniform vec3 uLightDir[16];\n"
    "uniform vec3 uLightPos[16];\n"
    "uniform vec3 uLightColor[16];\n"
    "uniform float uLightRange[16];\n"
    "uniform float uLightCosOuter[16];\n"
    "uniform float uLightCosInner[16];\n"
    "uniform int uShadows;\n"
    "uniform int uShadowLight;\n"
    "uniform int uShadowKind;\n"
    "uniform mat4 uLightVP;\n"
    "uniform sampler2D uShadowMap;\n"
    "uniform float uShadowSize;\n"
    "uniform float uShadowRange;\n"
    "uniform float uShadowTexelWorld;\n"
    "uniform float uShadowNear;\n"
    "uniform float uShadowFar;\n"
    "uniform float uShadowTanHalf;\n"
    "float aces(float x) { if (x < 0.0) x = 0.0; return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14); }\n"
    "float linToSrgb(float c) { c = clamp(c, 0.0, 1.0); return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }\n"
    "vec3 envRadiance(vec3 d, float rough) {\n"
    "  float up = d.y * (1.0 - 0.72 * rough);\n"
    "  float h = clamp(up * 0.5 + 0.5, 0.0, 1.0);\n"
    "  vec3 horizon = vec3(0.085, 0.095, 0.115);\n"
    "  vec3 zenith = vec3(0.045, 0.065, 0.11);\n"
    "  vec3 ground = vec3(0.020, 0.018, 0.016);\n"
    "  vec3 col = up >= 0.0 ? mix(horizon, zenith, pow(h, 0.7)) : mix(horizon * 0.6, ground, clamp(-up * 2.0, 0.0, 1.0));\n"
    "  float widen = pow(1.0 - rough, 3.0);\n"
    "  float p; float c; float v;\n"
    "  p = 2.0 + (90.0 - 2.0) * widen; c = max(0.0, dot(d, normalize(vec3(0.55, 0.72, 0.42)))); v = pow(c, p) * ((p + 1.0) / 91.0); col += vec3(1.0, 0.92, 0.80) * (v * 8.5);\n"
    "  p = 2.0 + (52.0 - 2.0) * widen; c = max(0.0, dot(d, normalize(vec3(-0.72, 0.42, -0.55)))); v = pow(c, p) * ((p + 1.0) / 53.0); col += vec3(0.48, 0.68, 1.0) * (v * 5.5);\n"
    "  p = 2.0 + (70.0 - 2.0) * widen; c = max(0.0, dot(d, normalize(vec3(-0.55, 0.35, 0.75)))); v = pow(c, p) * ((p + 1.0) / 71.0); col += vec3(0.88, 0.94, 1.0) * (v * 2.6);\n"
    "  p = 2.0 + (14.0 - 2.0) * widen; c = max(0.0, dot(d, normalize(vec3(0.25, 0.25, 0.93)))); v = pow(c, p) * ((p + 1.0) / 15.0); col += vec3(0.90, 0.94, 1.0) * (v * 4.2);\n"
    "  p = 2.0 + (20.0 - 2.0) * widen; c = max(0.0, dot(d, normalize(vec3(0.05, 0.96, 0.28)))); v = pow(c, p) * ((p + 1.0) / 21.0); col += vec3(1.0, 0.96, 0.90) * (v * 2.8);\n"
    "  p = 2.0 + (28.0 - 2.0) * widen; c = max(0.0, dot(d, normalize(vec3(0.15, -0.92, 0.36)))); v = pow(c, p) * ((p + 1.0) / 29.0); col += vec3(0.95, 0.55, 0.34) * (v * 0.5);\n"
    "  return col;\n"
    "}\n"
    "float linearizeShadowDepth(float d01) {\n"
    "  float zn = d01 * 2.0 - 1.0;\n"
    "  return 2.0 * uShadowFar * uShadowNear / ((uShadowFar + uShadowNear) - zn * (uShadowFar - uShadowNear));\n"
    "}\n"
    "float sampleShadow(vec3 wp, vec3 N, vec3 L) {\n"
    "  if (uShadows == 0 || uShadowLight < 0) return 1.0;\n"
    "  vec4 c = uLightVP * vec4(wp, 1.0);\n"
    "  if (c.w <= 1e-8) return 1.0;\n"
    "  float u = c.x / c.w * 0.5 + 0.5;\n"
    "  float v = c.y / c.w * 0.5 + 0.5;\n"
    "  float z = c.z / c.w * 0.5 + 0.5;\n"
    "  if (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0 || z > 1.0) return 1.0;\n"
    "  float ndlRaw = dot(N, L);\n"
    "  float ndl = max(0.08, max(0.0, ndlRaw));\n"
    "  float tanT = sqrt(max(0.0, 1.0 - ndl * ndl)) / ndl;\n"
    "  int size = int(uShadowSize + 0.5);\n"
    "  float zc;\n"
    "  if (uShadowKind == 1) {\n"
    "    float D = c.w;\n"
    "    if (D <= uShadowNear) return 1.0;\n"
    "    float texel = 2.0 * D * uShadowTanHalf / float(size);\n"
    "    float bias = 0.0007 * uShadowRange + min(0.025 * uShadowRange, 2.5 * tanT * texel) + 0.0012 * uShadowRange * (1.0 - ndl);\n"
    "    zc = D - bias;\n"
    "  } else {\n"
    "    float bias = 0.0007 + min(0.025, 2.5 * tanT * uShadowTexelWorld / max(1e-6, uShadowRange)) + 0.0012 * (1.0 - ndl);\n"
    "    zc = z - bias;\n"
    "  }\n"
    "  int ix = int(floor(u * float(size - 1)));\n"
    "  int iy = int(floor(v * float(size - 1)));\n"
    "  float lit = 0.0; int cnt = 0;\n"
    "  for (int dy = -1; dy <= 1; dy++) {\n"
    "    for (int dx = -1; dx <= 1; dx++) {\n"
    "      int sx = ix + dx; int sy = iy + dy;\n"
    "      if (sx < 0 || sy < 0 || sx >= size || sy >= size) { lit += 1.0; cnt++; continue; }\n"
    "      float d = texelFetch(uShadowMap, ivec2(sx, sy), 0).r;\n"
    "      float stored = (uShadowKind == 1) ? linearizeShadowDepth(d) : d;\n"
    "      if (zc <= stored) lit += 1.0;\n"
    "      cnt++;\n"
    "    }\n"
    "  }\n"
    "  return cnt > 0 ? lit / float(cnt) : 1.0;\n"
    "}\n"
    "vec3 shade(vec3 wp, vec3 N, vec3 V) {\n"
    "  float nlen = length(N);\n"
    "  if (nlen < 1e-12) return uEmissive;\n"
    "  N = N / nlen;\n"
    "  if (uDoubleSided != 0 && dot(N, V) < 0.0) N = -N;\n"
    "  vec3 base = uColor;\n"
    "  vec3 diffCol = base * (1.0 - uMetallic);\n"
    "  vec3 F0 = mix(vec3(0.04), base, uMetallic);\n"
    "  float rough = clamp(uRoughness, 0.03, 1.0);\n"
    "  float a2 = rough * rough * rough * rough;\n"
    "  float ndvRaw = dot(N, V);\n"
    "  float ndv = max(1e-4, ndvRaw);\n"
    "  vec3 col = diffCol * uAmbient + F0 * uAmbient * 0.35;\n"
    "  for (int i = 0; i < uLightCount; i++) {\n"
    "    vec3 ldir; float atten = 1.0; float spotAtten = 1.0;\n"
    "    if (uLightType[i] == 0) { ldir = -uLightDir[i]; }\n"
    "    else {\n"
    "      vec3 d = uLightPos[i] - wp; float dist = length(d);\n"
    "      if (dist < 1e-6) continue;\n"
    "      ldir = d / dist;\n"
    "      if (uLightRange[i] > 0.0) { float t = clamp(1.0 - dist / uLightRange[i], 0.0, 1.0); atten = t * t / (1.0 + 0.05 * dist); }\n"
    "      else { atten = 1.0 / (1.0 + 0.08 * dist + 0.03 * dist * dist); }\n"
    "      if (uLightType[i] == 2) {\n"
    "        float cosA = dot(-ldir, uLightDir[i]);\n"
    "        if (cosA <= uLightCosOuter[i]) continue;\n"
    "        if (uLightCosInner[i] > uLightCosOuter[i] + 1e-5) {\n"
    "          float tt = clamp((cosA - uLightCosOuter[i]) / (uLightCosInner[i] - uLightCosOuter[i]), 0.0, 1.0);\n"
    "          spotAtten = tt * tt * (3.0 - 2.0 * tt);\n"
    "        }\n"
    "      }\n"
    "    }\n"
    "    float ndl = dot(N, ldir);\n"
    "    if (ndl <= 0.0) continue;\n"
    "    float sh = (i == uShadowLight) ? sampleShadow(wp, N, ldir) : 1.0;\n"
    "    if (sh <= 0.0) continue;\n"
    "    vec3 rad = uLightColor[i] * (atten * spotAtten * sh);\n"
    "    col += diffCol * rad * ndl;\n"
    "    vec3 H = normalize(ldir + V);\n"
    "    float ndh = max(0.0, dot(N, H));\n"
    "    float vdh = max(0.0, dot(V, H));\n"
    "    float den = ndh * ndh * (a2 - 1.0) + 1.0;\n"
    "    float D = a2 / (PI * den * den + 1e-7);\n"
    "    float gv = ndl * sqrt(ndv * ndv * (1.0 - a2) + a2);\n"
    "    float gl = ndv * sqrt(ndl * ndl * (1.0 - a2) + a2);\n"
    "    float Vis = 0.5 / (gv + gl + 1e-6);\n"
    "    float fh = pow(1.0 - vdh, 5.0) * (1.0 - 0.65 * rough);\n"
    "    vec3 F = F0 + (vec3(1.0) - F0) * fh;\n"
    "    col += F * rad * (D * Vis * ndl);\n"
    "  }\n"
    "  if (uEnvEnabled != 0 && uEnvIntensity > 0.0) {\n"
    "    vec3 R = normalize(N * (2.0 * dot(N, V)) - V);\n"
    "    vec3 envSpec = envRadiance(R, rough);\n"
    "    float f5 = pow(1.0 - clamp(ndvRaw, 0.0, 1.0), 5.0);\n"
    "    float mr = 1.0 - rough;\n"
    "    vec3 Fr = F0 + (max(vec3(mr), F0) - F0) * f5;\n"
    "    col += envSpec * Fr * (uEnvIntensity * (1.0 - 0.35 * rough));\n"
    "    vec3 envDiff = envRadiance(N, 1.0);\n"
    "    col += diffCol * envDiff * (uEnvIntensity * 0.28);\n"
    "  }\n"
    "  col += uEmissive;\n"
    "  col = col * uExposure;\n"
    "  return vec3(linToSrgb(aces(col.r)), linToSrgb(aces(col.g)), linToSrgb(aces(col.b)));\n"
    "}\n"
    "void main() {\n"
    "  vec3 N = normalize(vNormal);\n"
    "  vec3 V = normalize(uEye - vWorldPos);\n"
    "  vec3 c = shade(vWorldPos, N, V);\n"
    "  FragColor = vec4(c, uOpacity);\n"
    "}\n";

static sfGLuint compileShader(GLenum type, const char* src, const char* label) {
    sfGLuint sh = g_gl.CreateShader(type);
    g_gl.ShaderSource(sh, 1, &src, nullptr);
    g_gl.CompileShader(sh);
    sfGLint ok = 0;
    g_gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        sfGLsizei len = 0;
        g_gl.GetShaderInfoLog(sh, sizeof(log) - 1, &len, log);
        log[len < (int)sizeof(log) ? len : (int)sizeof(log) - 1] = 0;
        std::fprintf(stderr, "shader compile error (%s): %s\n", label, log);
    }
    return sh;
}

static sfGLuint linkProgram(const char* vsSrc, const char* fsSrc, const char* label) {
    sfGLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc, label);
    sfGLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc, label);
    sfGLuint prog = g_gl.CreateProgram();
    g_gl.AttachShader(prog, vs);
    g_gl.AttachShader(prog, fs);
    g_gl.LinkProgram(prog);
    sfGLint linked = 0;
    g_gl.GetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048];
        sfGLsizei len = 0;
        g_gl.GetProgramInfoLog(prog, sizeof(log) - 1, &len, log);
        log[len < (int)sizeof(log) ? len : (int)sizeof(log) - 1] = 0;
        std::fprintf(stderr, "shader link error (%s): %s\n", label, log);
        return 0;
    }
    return prog;
}

// ---------- state ----------

static const int kShadowSize = 1536;
static const int kStatusH = 26;

struct GpuMesh {
    sfGLuint vao = 0, vbo = 0, ebo = 0;
    int indexCount = 0;
    int nodeIdx = -1;
};

struct DrawEntry {
    int node = -1;
    const Mesh* mesh = nullptr;
    Material mat;
    Mat4 world;
    Mat4 normalMat;
    Vec3 center;
};

struct ViewScene {
    Scene scene;
    bool loaded = false;
    std::string path;   // file path (empty if opened from JSON in memory)
    std::string label;  // display name
    int mode = 0;       // 0 = timeline / autoplay, 1..N = clip index + 1
    bool playing = true;
    double time = 0.0;      // timeline time, seconds
    double clipTime = 0.0;  // clip-local time when mode > 0
    float speed = 1.0f;
    std::string workId;     // non-empty when opened from a saved AI work (.sfwork.json)
    Json json;              // scene JSON source (for "save as work" and reopen)
    bool hasJson = false;
};

struct OrbitCam {
    Vec3 target{0, 0, 0};
    float yaw = 0.785f, pitch = 0.41f, dist = 6.0f, fov = 45.0f;
    float baseYaw = 0.785f, basePitch = 0.41f, baseDist = 6.0f, baseFov = 45.0f;
    Vec3 baseTarget{0, 0, 0};
};

struct MainU {
    sfGLint VP = -1, Model = -1, NormalMat = -1, Color = -1, Emissive = -1, Metallic = -1, Roughness = -1,
        Opacity = -1, DoubleSided = -1, Eye = -1, Ambient = -1, Exposure = -1, EnvEnabled = -1, EnvIntensity = -1,
        LightCount = -1, LightType = -1, LightDir = -1, LightPos = -1, LightColor = -1, LightRange = -1,
        LightCosOuter = -1, LightCosInner = -1,
        Shadows = -1, ShadowLight = -1, ShadowKind = -1, LightVP = -1, ShadowMap = -1, ShadowSize = -1, ShadowRange = -1, ShadowTexelWorld = -1,
        ShadowNear = -1, ShadowFar = -1, ShadowTanHalf = -1;
};

struct GuiState {
    HWND hwnd = nullptr, canvas = nullptr, status = nullptr;
    HDC canvasDC = nullptr;
    HGLRC glrc = nullptr;
    HINSTANCE hinst = nullptr;
    HMENU menu = nullptr;
    int canvasW = 1180, canvasH = 772;
    int winW = 1180, winH = 800;  // client size incl. status bar
    bool running = true;
    bool noDialogs = false;
    bool glReady = false;
    std::string root;
    bool dirty = true;
    bool shadowsOn = true, envOn = true;
    double lastTick = 0.0, fps = 60.0;
    double lastStatus = 0.0;
    bool lmb = false, rmb = false;
    int lastMouseX = 0, lastMouseY = 0;
    ViewScene v;
    OrbitCam cam;
    std::vector<GpuMesh> gpu;
    Vec3 lastCenter{0, 0, 0};
    float lastRadius = 1.0f;
    std::string pendingShotPath;  // non-empty: save a GL framebuffer PNG after the next draw
    std::string title;
    // AI works tabs (top bar above the 3D canvas)
    HWND worksBar = nullptr;
    int worksBarH = 0;               // kWorksBarH (tabs) or kWorksViewOnlyH (view-only hint)
    bool worksEnabled = false;       // works folder selected and usable
    bool worksViewOnly = false;      // view-only mode: tabs disabled
    bool worksNoWorks = false;       // --no-works
    std::string settingsPath;        // settings file (worksDir)
    std::string worksDir;            // resolved works folder (may be an unavailable saved path)
    std::vector<WorkInfo> works;
    std::vector<std::vector<uint8_t>> workThumbBgra;  // cached thumbnails (BGRA, top-down), aligned with works
    std::vector<int> workThumbW, workThumbH;
    std::string worksSignature;      // folder fingerprint for auto-refresh
    int worksScroll = 0;             // horizontal tab scroll, px
    int worksHover = -1;             // hovered tab index
    bool worksHoverDel = false;      // hovering the delete button of worksHover
    int worksHoverArrow = 0;         // -1 left / +1 right scroll arrow
    bool worksHoverBtn = false;      // hovering the "choose folder" button (view-only bar)
    bool worksHoverReset = false;    // hovering the "Сбросить" button (reset works folder + MCP config)
    int activeWork = -1;             // index in works of the open work (-1 = none)
    double lastWorksPoll = 0.0;
    HFONT worksFont = nullptr, worksFontBold = nullptr, worksFontSmall = nullptr;
};

static GuiState g;

static sfGLuint g_progMain = 0, g_progBg = 0, g_progDepth = 0, g_dummyVao = 0;
static MainU g_u;
static sfGLint g_udLightVP = -1, g_udModel = -1;
static sfGLint g_ubTop = -1, g_ubBottom = -1, g_ubGradient = -1;
static sfGLuint g_shadowFbo = 0, g_shadowTex = 0;
static int g_shadowSize = 0;
static bool g_shadowInitTried = false, g_shadowOk = false;

static std::string sfmt(const char* f, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return std::string(buf);
}

static std::wstring toWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::string fromWide(const wchar_t* w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s((size_t)(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n - 1, nullptr, nullptr);
    return s;
}

static Vec3 camDir(const OrbitCam& c) {
    return {std::cos(c.pitch) * std::sin(c.yaw), std::sin(c.pitch), std::cos(c.pitch) * std::cos(c.yaw)};
}
static Vec3 camEye(const OrbitCam& c) { return c.target + camDir(c) * c.dist; }

static void computeVisibility(const Scene& scene, const std::vector<Pose>& poses, std::vector<char>& vis) {
    int n = (int)scene.nodes.size();
    vis.assign(n, 0);
    std::vector<char> done(n, 0);
    std::function<bool(int)> isVisible = [&](int i) -> bool {
        if (i < 0 || i >= n) return true;
        if (done[i]) return vis[i] != 0;
        done[i] = 1;
        bool v = poses[i].visible >= 0.5f;
        int p = scene.nodes[i].parent;
        if (v && p >= 0 && p < n && p != i) v = isVisible(p);
        vis[i] = v ? 1 : 0;
        return v;
    };
    for (int i = 0; i < n; i++) isVisible(i);
}

static void sampleCurrentPoses(std::vector<Pose>& poses) {
    ViewScene& vs = g.v;
    if (vs.mode > 0 && vs.mode <= (int)vs.scene.anim.clips.size()) {
        sampleClip(vs.scene.anim.clips[vs.mode - 1], (float)vs.clipTime, vs.scene, poses);
    } else {
        evaluatePose(vs.scene, vs.time, poses);
    }
}

static void computeFramingBounds(const Scene& scene, std::vector<Pose>& poses, std::vector<Mat4>& world, std::vector<char>& vis, Vec3& center, float& radius) {
    sampleCurrentPoses(poses);
    computeWorld(scene, poses, world);
    computeVisibility(scene, poses, vis);
    Vec3 bmin{1e30f, 1e30f, 1e30f}, bmax{-1e30f, -1e30f, -1e30f};
    Vec3 allMin{1e30f, 1e30f, 1e30f}, allMax{-1e30f, -1e30f, -1e30f};
    bool any = false, anyAll = false;
    for (size_t i = 0; i < scene.nodes.size(); i++) {
        const Node& nd = scene.nodes[i];
        if (!nd.mesh || nd.mesh->verts.empty() || !vis[i]) continue;
        const Mesh& m = *nd.mesh;
        for (int k = 0; k < 8; k++) {
            Vec3 c{(k & 1) ? m.aabbMax.x : m.aabbMin.x, (k & 2) ? m.aabbMax.y : m.aabbMin.y, (k & 4) ? m.aabbMax.z : m.aabbMin.z};
            Vec3 wc = world[i].transformPoint(c);
            allMin = vmin(allMin, wc); allMax = vmax(allMax, wc); anyAll = true;
            if (!nd.excludeFromAutoFrame) { bmin = vmin(bmin, wc); bmax = vmax(bmax, wc); any = true; }
        }
    }
    if (!any && anyAll) { bmin = allMin; bmax = allMax; any = true; }
    if (!any) { bmin = {-1, -1, -1}; bmax = {1, 1, 1}; }
    center = (bmin + bmax) * 0.5f;
    radius = std::max(0.25f, length(bmax - bmin) * 0.5f);
}

static void applyDefaultCamera(const Scene& scene, const Vec3& center, float radius) {
    OrbitCam& c = g.cam;
    if (scene.camera.autoFrame) {
        c.fov = scene.camera.fov;
        c.target = center;
        float aspect = (float)std::max(1, g.canvasW) / (float)std::max(1, g.canvasH);
        float vhalf = c.fov * DEG2RAD * 0.5f;
        float hhalf = std::atan(std::tan(vhalf) * aspect);
        float half = std::min(vhalf, hhalf);
        c.dist = radius / std::max(0.05f, std::sin(half)) * 1.16f;
        c.yaw = std::atan2(1.0f, 1.0f);
        c.pitch = std::atan2(0.62f, std::sqrt(2.0f));
    } else {
        c.fov = scene.camera.fov;
        Vec3 tgt = scene.camera.targetSet ? scene.camera.target : center;
        Vec3 off = scene.camera.position - tgt;
        float d = length(off);
        c.target = tgt;
        c.dist = d > 1e-4f ? d : radius * 3.0f;
        if (d > 1e-4f) {
            c.pitch = clampf(std::asin(clampf(off.y / d, -1.0f, 1.0f)), -1.45f, 1.45f);
            c.yaw = std::atan2(off.x, off.z);
        } else {
            c.yaw = 0.785f; c.pitch = 0.41f;
        }
    }
    c.baseYaw = c.yaw; c.basePitch = c.pitch; c.baseDist = c.dist; c.baseFov = c.fov; c.baseTarget = c.target;
}

static void resetCamera() {
    OrbitCam& c = g.cam;
    c.yaw = c.baseYaw; c.pitch = c.basePitch; c.dist = c.baseDist; c.fov = c.baseFov; c.target = c.baseTarget;
    g.dirty = true;
}

static void fitCameraNow() {
    if (!g.v.loaded) return;
    std::vector<Pose> poses; std::vector<Mat4> world; std::vector<char> vis;
    Vec3 center; float radius;
    computeFramingBounds(g.v.scene, poses, world, vis, center, radius);
    applyDefaultCamera(g.v.scene, center, radius);
    g.dirty = true;
}

// ---------- scene loading ----------

static std::string diagLines(const LoadResult& r, int maxLines) {
    std::string s;
    int shown = 0;
    for (const auto& d : r.diags) {
        if (shown >= maxLines) { s += "  ...\n"; break; }
        s += "  " + d.toString() + "\n";
        shown++;
    }
    return s;
}

static void uploadSceneMeshes() {
    for (auto& gm : g.gpu) { (void)gm; }
    g.gpu.clear();
    const Scene& scene = g.v.scene;
    for (size_t i = 0; i < scene.nodes.size(); i++) {
        const Node& nd = scene.nodes[i];
        if (!nd.mesh || nd.mesh->verts.empty() || nd.mesh->indices.empty()) continue;
        GpuMesh gm;
        gm.nodeIdx = (int)i;
        gm.indexCount = (int)nd.mesh->indices.size();
        std::vector<float> data(nd.mesh->verts.size() * 8);
        for (size_t v = 0; v < nd.mesh->verts.size(); v++) {
            const Vertex& vt = nd.mesh->verts[v];
            data[v * 8 + 0] = vt.pos.x; data[v * 8 + 1] = vt.pos.y; data[v * 8 + 2] = vt.pos.z;
            data[v * 8 + 3] = vt.normal.x; data[v * 8 + 4] = vt.normal.y; data[v * 8 + 5] = vt.normal.z;
            data[v * 8 + 6] = vt.uv.x; data[v * 8 + 7] = vt.uv.y;
        }
        g_gl.GenVertexArrays(1, &gm.vao);
        g_gl.BindVertexArray(gm.vao);
        g_gl.GenBuffers(1, &gm.vbo);
        g_gl.BindBuffer(GL_ARRAY_BUFFER, gm.vbo);
        g_gl.BufferData(GL_ARRAY_BUFFER, (sfGLsizeiptr)(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
        g_gl.GenBuffers(1, &gm.ebo);
        g_gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, gm.ebo);
        g_gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (sfGLsizeiptr)(nd.mesh->indices.size() * sizeof(uint32_t)), nd.mesh->indices.data(), GL_STATIC_DRAW);
        g_gl.EnableVertexAttribArray(0);
        g_gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (const void*)0);
        g_gl.EnableVertexAttribArray(1);
        g_gl.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (const void*)(3 * sizeof(float)));
        g.gpu.push_back(gm);
    }
    g_gl.BindVertexArray(0);
}

static void rebuildMenu();
static void updateTitle();
static void updateStatus(bool force);

static void setScene(Scene&& sc, const std::string& path, const std::string& label, const Json* sourceJson = nullptr) {
    ViewScene& vs = g.v;
    vs.scene = std::move(sc);
    vs.loaded = true;
    vs.path = path;
    vs.label = label.empty() ? vs.scene.name : label;
    vs.mode = 0;
    vs.playing = true;
    vs.time = 0.0;
    vs.clipTime = 0.0;
    vs.speed = 1.0f;
    vs.workId.clear();
    g.activeWork = -1;
    vs.hasJson = sourceJson != nullptr;
    vs.json = sourceJson ? *sourceJson : Json();
    g.shadowsOn = vs.scene.render.shadows;
    g.envOn = vs.scene.render.environment;
    if (g.glReady) uploadSceneMeshes();
    std::vector<Pose> poses; std::vector<Mat4> world; std::vector<char> vis; Vec3 center; float radius;
    computeFramingBounds(vs.scene, poses, world, vis, center, radius);
    g.lastCenter = center; g.lastRadius = radius;
    applyDefaultCamera(vs.scene, center, radius);
    rebuildMenu();
    updateTitle();
    updateStatus(true);
    if (g.worksBar) InvalidateRect(g.worksBar, nullptr, FALSE);
    g.dirty = true;
}

static bool openSceneFile(const std::string& path, std::string& err) {
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::u8path(path), ec)) {
        err = "file not found: " + path;
        return false;
    }
    std::vector<uint8_t> bytes;
    if (!readFileBytes(path, bytes)) {
        err = "cannot read file '" + path + "'";
        return false;
    }
    std::string text((const char*)bytes.data(), bytes.size());
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    Json rootJ;
    JsonError je;
    if (!parseJson(text, rootJ, je)) {
        err = "scene file is not valid JSON (line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + "): " + je.message;
        return false;
    }
    std::filesystem::path fp = std::filesystem::u8path(path);
    LoadResult r = loadSceneFromJson(rootJ, fp.parent_path().u8string());
    if (!r.ok) {
        err = "scene validation failed (" + std::to_string(r.errorCount) + " error(s)):\n" + diagLines(r, 10);
        return false;
    }
    std::string label = fp.filename().u8string();
    setScene(std::move(r.scene), path, label, &rootJ);
    return true;
}

static bool openSceneJson(const Json& rootJ, const std::string& baseDir, std::string& err, const std::string& label) {
    LoadResult r = loadSceneFromJson(rootJ, baseDir);
    if (!r.ok) {
        err = "scene validation failed (" + std::to_string(r.errorCount) + " error(s)):\n" + diagLines(r, 10);
        return false;
    }
    std::string nm = label.empty() ? r.scene.name : label;
    setScene(std::move(r.scene), std::string(), nm, &rootJ);
    return true;
}

// "scene" argument of MCP tools: object, JSON string, or path to a .json file.
static bool openSceneArg(const Json& args, std::string& err) {
    const Json* sc = args.get("scene");
    if (!sc) { err = "missing required argument 'scene' (scene JSON object, JSON string, or path to a .json file)"; return false; }
    if (sc->isObject()) {
        return openSceneJson(*sc, g.root, err, std::string());
    }
    if (sc->isString()) {
        std::string s = sc->str;
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) { err = "'scene' string is empty"; return false; }
        if (s[a] == '{') {
            Json j;
            JsonError je;
            if (!parseJson(s, j, je)) { err = "scene string is not valid JSON (line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + "): " + je.message; return false; }
            return openSceneJson(j, g.root, err, std::string());
        }
        std::filesystem::path p = std::filesystem::u8path(s);
        std::string full = p.is_absolute() ? s : (std::filesystem::path(g.root) / p).string();
        return openSceneFile(full, err);
    }
    err = "'scene' must be a JSON object, a JSON string, or a file path";
    return false;
}

// ---------- GL rendering ----------

static void initShadowResources() {
    if (g_shadowInitTried) return;
    g_shadowInitTried = true;
    g_gl.GenFramebuffers(1, &g_shadowFbo);
    glGenTextures(1, &g_shadowTex);
    glBindTexture(GL_TEXTURE_2D, g_shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g_gl.BindFramebuffer(GL_FRAMEBUFFER, g_shadowFbo);
    g_gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_shadowTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    sfGLenum st = g_gl.CheckFramebufferStatus(GL_FRAMEBUFFER);
    g_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    g_shadowSize = kShadowSize;
    g_shadowOk = (st == GL_FRAMEBUFFER_COMPLETE);
    if (!g_shadowOk) std::fprintf(stderr, "gui: shadow framebuffer incomplete (0x%x), shadows disabled\n", (unsigned)st);
}

static bool initGL() {
    g_progBg = linkProgram(kBgVS, kBgFS, "background");
    g_progDepth = linkProgram(kDepthVS, kDepthFS, "depth");
    g_progMain = linkProgram(kVS, kFS, "pbr");
    if (!g_progBg || !g_progDepth || !g_progMain) return false;
    g_udLightVP = g_gl.GetUniformLocation(g_progDepth, "uLightVP");
    g_udModel = g_gl.GetUniformLocation(g_progDepth, "uModel");
    g_ubTop = g_gl.GetUniformLocation(g_progBg, "uTop");
    g_ubBottom = g_gl.GetUniformLocation(g_progBg, "uBottom");
    g_ubGradient = g_gl.GetUniformLocation(g_progBg, "uGradient");
    auto U = [&](const char* nm) { return g_gl.GetUniformLocation(g_progMain, nm); };
    g_u.VP = U("uVP"); g_u.Model = U("uModel"); g_u.NormalMat = U("uNormalMat");
    g_u.Color = U("uColor"); g_u.Emissive = U("uEmissive"); g_u.Metallic = U("uMetallic"); g_u.Roughness = U("uRoughness");
    g_u.Opacity = U("uOpacity"); g_u.DoubleSided = U("uDoubleSided"); g_u.Eye = U("uEye"); g_u.Ambient = U("uAmbient");
    g_u.Exposure = U("uExposure"); g_u.EnvEnabled = U("uEnvEnabled"); g_u.EnvIntensity = U("uEnvIntensity");
    g_u.LightCount = U("uLightCount"); g_u.LightType = U("uLightType"); g_u.LightDir = U("uLightDir");
    g_u.LightPos = U("uLightPos"); g_u.LightColor = U("uLightColor"); g_u.LightRange = U("uLightRange");
    g_u.LightCosOuter = U("uLightCosOuter"); g_u.LightCosInner = U("uLightCosInner");
    g_u.Shadows = U("uShadows"); g_u.ShadowLight = U("uShadowLight"); g_u.ShadowKind = U("uShadowKind"); g_u.LightVP = U("uLightVP");
    g_u.ShadowMap = U("uShadowMap"); g_u.ShadowSize = U("uShadowSize"); g_u.ShadowRange = U("uShadowRange");
    g_u.ShadowTexelWorld = U("uShadowTexelWorld");
    g_u.ShadowNear = U("uShadowNear"); g_u.ShadowFar = U("uShadowFar"); g_u.ShadowTanHalf = U("uShadowTanHalf");
    g_gl.GenVertexArrays(1, &g_dummyVao);
    initShadowResources();
    return true;
}

// Draws the current scene into the GL canvas back buffer. Returns false if nothing was drawn.
static bool drawSceneGL() {
    if (!g.glReady || !g.v.loaded) return false;
    int W = std::max(1, g.canvasW), H = std::max(1, g.canvasH);
    const Scene& sc = g.v.scene;
    const RenderSettings& rs = sc.render;
    int n = (int)sc.nodes.size();
    std::vector<Pose> poses;
    sampleCurrentPoses(poses);
    std::vector<Mat4> world;
    computeWorld(sc, poses, world);
    std::vector<char> vis;
    computeVisibility(sc, poses, vis);

    // build draw lists + framing bounds (matches render.cpp)
    std::vector<DrawEntry> opaque, trans, all;
    Vec3 bmin{1e30f, 1e30f, 1e30f}, bmax{-1e30f, -1e30f, -1e30f};
    Vec3 allMin{1e30f, 1e30f, 1e30f}, allMax{-1e30f, -1e30f, -1e30f};
    bool anyBounds = false, anyAll = false;
    for (int i = 0; i < n; i++) {
        const Node& node = sc.nodes[i];
        if (!node.mesh || node.mesh->verts.empty() || node.mesh->indices.empty()) continue;
        if (!vis[i]) continue;
        DrawEntry it;
        it.node = i;
        it.mesh = node.mesh.get();
        it.mat = node.material;
        it.mat.color = poses[i].color;
        it.mat.emissive = poses[i].emissive;
        it.mat.opacity = poses[i].opacity;
        it.world = world[i];
        it.normalMat = world[i].inverse().transposed();
        const Mesh& m = *it.mesh;
        it.center = it.world.transformPoint((m.aabbMin + m.aabbMax) * 0.5f);
        for (int k = 0; k < 8; k++) {
            Vec3 corner{(k & 1) ? m.aabbMax.x : m.aabbMin.x, (k & 2) ? m.aabbMax.y : m.aabbMin.y, (k & 4) ? m.aabbMax.z : m.aabbMin.z};
            Vec3 wc = it.world.transformPoint(corner);
            allMin = vmin(allMin, wc); allMax = vmax(allMax, wc); anyAll = true;
            if (!node.excludeFromAutoFrame) { bmin = vmin(bmin, wc); bmax = vmax(bmax, wc); anyBounds = true; }
        }
        all.push_back(it);
        if (it.mat.opacity < 0.999f) trans.push_back(it); else opaque.push_back(it);
    }
    if (!anyBounds && anyAll) { bmin = allMin; bmax = allMax; anyBounds = true; }
    if (!anyBounds) { bmin = {-1, -1, -1}; bmax = {1, 1, 1}; }
    Vec3 center = (bmin + bmax) * 0.5f;
    float radius = std::max(0.25f, length(bmax - bmin) * 0.5f);
    g.lastCenter = center; g.lastRadius = radius;

    // camera
    OrbitCam& c = g.cam;
    Vec3 eye = camEye(c);
    Vec3 tgt = c.target;
    float camDist = std::max(1e-4f, length(eye - tgt));
    float aspect = (float)W / (float)H;
    float znear = std::max(0.002f, camDist * 0.01f);
    float zfar = camDist + std::max(radius * 80.0f, 400.0f);
    Mat4 view = Mat4::lookAt(eye, tgt, {0, 1, 0});
    Mat4 proj = Mat4::perspective(c.fov, aspect, znear, zfar);
    Mat4 VP = proj * view;

    // lights
    int lt[16] = {0}; float ldir[48] = {0}, lpos[48] = {0}, lcol[48] = {0}, lrange[16] = {0};
    float lcosOuter[16], lcosInner[16];
    for (int k = 0; k < 16; k++) { lcosOuter[k] = -2.0f; lcosInner[k] = 1.0f; }
    int nl = 0, shadowLight = -1, shadowKind = 0;
    for (int i = 0; i < n && nl < 16; i++) {
        const Node& node = sc.nodes[i];
        if (node.lightType == LightType::None) continue;
        if (!vis[i]) continue;
        Vec3 rad = poses[i].color * std::max(0.0f, poses[i].intensity);
        if (node.lightType == LightType::Directional) {
            Vec3 d = normalize(node.lightDirection);
            if (length(d) < 1e-6f) d = {0, -1, 0};
            lt[nl] = 0;
            ldir[nl * 3 + 0] = d.x; ldir[nl * 3 + 1] = d.y; ldir[nl * 3 + 2] = d.z;
            if (node.lightShadow && g.shadowsOn && shadowLight < 0) { shadowLight = nl; shadowKind = 0; }
        } else if (node.lightType == LightType::Spot) {
            Vec3 p = world[i].transformPoint({0, 0, 0});
            Vec3 d = world[i].transformDir(node.lightDirection);
            if (length(d) < 1e-6f) d = node.lightDirection;
            d = normalize(d);
            if (length(d) < 1e-6f) d = {0, -1, 0};
            lt[nl] = 2;
            lpos[nl * 3 + 0] = p.x; lpos[nl * 3 + 1] = p.y; lpos[nl * 3 + 2] = p.z;
            ldir[nl * 3 + 0] = d.x; ldir[nl * 3 + 1] = d.y; ldir[nl * 3 + 2] = d.z;
            float outer = clampf(node.lightAngle, 1.0f, 90.0f) * DEG2RAD;
            float inner = outer * clampf(1.0f - node.lightPenumbra, 0.0f, 1.0f);
            lcosOuter[nl] = std::cos(outer);
            lcosInner[nl] = std::cos(inner);
            // GL preview shadows: one 2D shadow map, first directional/spot light with shadow: true.
            // Point-light cube shadows are rendered by the software renderer and exported to GLB; the preview skips them.
            if (node.lightShadow && g.shadowsOn && shadowLight < 0) { shadowLight = nl; shadowKind = 1; }
        } else {
            Vec3 p = world[i].transformPoint({0, 0, 0});
            lt[nl] = 1;
            lpos[nl * 3 + 0] = p.x; lpos[nl * 3 + 1] = p.y; lpos[nl * 3 + 2] = p.z;
        }
        lcol[nl * 3 + 0] = rad.x; lcol[nl * 3 + 1] = rad.y; lcol[nl * 3 + 2] = rad.z;
        lrange[nl] = node.lightRange;
        nl++;
    }

    // shadow map pass (first shadow-casting directional or spot light, like the software renderer)
    Mat4 lightVP = Mat4::identity();
    float shadowTexelWorld = 0.0f, shadowRange = 1.0f;
    float shadowNear = 0.01f, shadowFar = 100.0f, shadowTanHalf = 1.0f;
    bool shadowPass = false;
    if (shadowLight >= 0 && g_shadowOk) {
        Vec3 Ldir{ldir[shadowLight * 3 + 0], ldir[shadowLight * 3 + 1], ldir[shadowLight * 3 + 2]};
        if (shadowKind == 0) {
            float r = radius * 1.05f + 0.05f;
            Vec3 up = std::fabs(Ldir.y) > 0.95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            Vec3 lightEye = center - Ldir * (radius * 2.5f + 1.0f);
            Mat4 lv = Mat4::lookAt(lightEye, center, up);
            float lNear = 0.01f, lFar = radius * 6.0f + 4.0f;
            Mat4 lp = Mat4::ortho(-r, r, -r, r, lNear, lFar);
            lightVP = lp * lv;
            shadowTexelWorld = (2.0f * r) / (float)kShadowSize;
            shadowRange = lFar - lNear;
        } else {
            Vec3 Lpos{lpos[shadowLight * 3 + 0], lpos[shadowLight * 3 + 1], lpos[shadowLight * 3 + 2]};
            float distCenter = length(center - Lpos);
            float lNear = 0.05f;
            float lRange = lrange[shadowLight];
            float lFar = lRange > 0.0f ? std::max(lRange, lNear + 0.1f)
                                       : std::max(distCenter + radius * 2.5f + 1.0f, lNear + 1.0f);
            float outerDeg = std::acos(clampf(lcosOuter[shadowLight], -1.0f, 1.0f)) / DEG2RAD;
            float fov = std::min(175.0f, 2.0f * outerDeg + 2.0f);
            Vec3 up = std::fabs(Ldir.y) > 0.95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            lightVP = Mat4::perspective(fov, 1.0f, lNear, lFar) * Mat4::lookAt(Lpos, Lpos + Ldir, up);
            shadowRange = lFar - lNear;
            shadowNear = lNear; shadowFar = lFar;
            shadowTanHalf = std::tan(clampf(fov * 0.5f, 1.0f, 89.0f) * DEG2RAD);
        }
        g_gl.BindFramebuffer(GL_FRAMEBUFFER, g_shadowFbo);
        glViewport(0, 0, kShadowSize, kShadowSize);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClearDepth(1.0);
        glClear(GL_DEPTH_BUFFER_BIT);
        g_gl.UseProgram(g_progDepth);
        g_gl.UniformMatrix4fv(g_udLightVP, 1, GL_FALSE, lightVP.m);
        for (const DrawEntry& it : all) {
            g_gl.UniformMatrix4fv(g_udModel, 1, GL_FALSE, it.world.m);
            for (const GpuMesh& gm : g.gpu) {
                if (gm.nodeIdx != it.node) continue;
                g_gl.BindVertexArray(gm.vao);
                glDrawElements(GL_TRIANGLES, gm.indexCount, GL_UNSIGNED_INT, nullptr);
                break;
            }
        }
        g_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        shadowPass = true;
    }

    // default framebuffer: background gradient + geometry
    glViewport(0, 0, W, H);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    g_gl.UseProgram(g_progBg);
    Vec3 bgTopS = linearToSrgb(rs.gradient ? rs.gradientTop : rs.background);
    Vec3 bgBotS = linearToSrgb(rs.gradient ? rs.gradientBottom : rs.background);
    g_gl.Uniform3f(g_ubTop, bgTopS.x, bgTopS.y, bgTopS.z);
    g_gl.Uniform3f(g_ubBottom, bgBotS.x, bgBotS.y, bgBotS.z);
    g_gl.Uniform1i(g_ubGradient, rs.gradient ? 1 : 0);
    g_gl.BindVertexArray(g_dummyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);

    g_gl.UseProgram(g_progMain);
    Vec3 amb = rs.ambient * rs.ambientIntensity;
    g_gl.Uniform3f(g_u.Eye, eye.x, eye.y, eye.z);
    g_gl.Uniform3f(g_u.Ambient, amb.x, amb.y, amb.z);
    g_gl.Uniform1f(g_u.Exposure, rs.exposure);
    g_gl.Uniform1i(g_u.EnvEnabled, g.envOn ? 1 : 0);
    g_gl.Uniform1f(g_u.EnvIntensity, rs.envIntensity);
    g_gl.Uniform1i(g_u.LightCount, nl);
    if (nl > 0) {
        g_gl.Uniform1iv(g_u.LightType, nl, lt);
        g_gl.Uniform3fv(g_u.LightDir, nl, ldir);
        g_gl.Uniform3fv(g_u.LightPos, nl, lpos);
        g_gl.Uniform3fv(g_u.LightColor, nl, lcol);
        g_gl.Uniform1fv(g_u.LightRange, nl, lrange);
        g_gl.Uniform1fv(g_u.LightCosOuter, nl, lcosOuter);
        g_gl.Uniform1fv(g_u.LightCosInner, nl, lcosInner);
    }
    if (shadowPass) {
        g_gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_shadowTex);
        g_gl.Uniform1i(g_u.ShadowMap, 0);
        g_gl.Uniform1i(g_u.Shadows, 1);
        g_gl.Uniform1i(g_u.ShadowLight, shadowLight);
        g_gl.Uniform1i(g_u.ShadowKind, shadowKind);
        g_gl.UniformMatrix4fv(g_u.LightVP, 1, GL_FALSE, lightVP.m);
        g_gl.Uniform1f(g_u.ShadowSize, (float)kShadowSize);
        g_gl.Uniform1f(g_u.ShadowRange, shadowRange);
        g_gl.Uniform1f(g_u.ShadowTexelWorld, shadowTexelWorld);
        g_gl.Uniform1f(g_u.ShadowNear, shadowNear);
        g_gl.Uniform1f(g_u.ShadowFar, shadowFar);
        g_gl.Uniform1f(g_u.ShadowTanHalf, shadowTanHalf);
    } else {
        g_gl.Uniform1i(g_u.Shadows, 0);
        g_gl.Uniform1i(g_u.ShadowLight, -1);
        g_gl.Uniform1i(g_u.ShadowKind, 0);
        g_gl.Uniform1f(g_u.ShadowSize, 1.0f);
        g_gl.Uniform1f(g_u.ShadowRange, 1.0f);
        g_gl.Uniform1f(g_u.ShadowTexelWorld, 1.0f);
        g_gl.Uniform1f(g_u.ShadowNear, 0.01f);
        g_gl.Uniform1f(g_u.ShadowFar, 100.0f);
        g_gl.Uniform1f(g_u.ShadowTanHalf, 1.0f);
    }
    g_gl.UniformMatrix4fv(g_u.VP, 1, GL_FALSE, VP.m);

    auto drawEntry = [&](const DrawEntry& it, bool blend) {
        g_gl.UniformMatrix4fv(g_u.Model, 1, GL_FALSE, it.world.m);
        g_gl.UniformMatrix4fv(g_u.NormalMat, 1, GL_FALSE, it.normalMat.m);
        g_gl.Uniform3f(g_u.Color, it.mat.color.x, it.mat.color.y, it.mat.color.z);
        g_gl.Uniform3f(g_u.Emissive, it.mat.emissive.x, it.mat.emissive.y, it.mat.emissive.z);
        g_gl.Uniform1f(g_u.Metallic, it.mat.metallic);
        g_gl.Uniform1f(g_u.Roughness, it.mat.roughness);
        g_gl.Uniform1f(g_u.Opacity, blend ? clampf(it.mat.opacity, 0.0f, 1.0f) : 1.0f);
        g_gl.Uniform1i(g_u.DoubleSided, it.mat.doubleSided ? 1 : 0);
        for (const GpuMesh& gm : g.gpu) {
            if (gm.nodeIdx != it.node) continue;
            g_gl.BindVertexArray(gm.vao);
            glDrawElements(GL_TRIANGLES, gm.indexCount, GL_UNSIGNED_INT, nullptr);
            break;
        }
    };
    for (const DrawEntry& it : opaque) drawEntry(it, false);
    std::sort(trans.begin(), trans.end(), [&](const DrawEntry& a, const DrawEntry& b) {
        return length(a.center - eye) > length(b.center - eye);
    });
    if (!trans.empty()) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (const DrawEntry& it : trans) drawEntry(it, true);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    g_gl.BindVertexArray(0);
    g_gl.UseProgram(0);
    g.dirty = false;
    return true;
}

// Reads the current GL back buffer into PNG bytes (call right after drawSceneGL, before SwapBuffers).
static bool captureCanvasPng(std::string& outPng) {
    int W = std::max(1, g.canvasW), H = std::max(1, g.canvasH);
    std::vector<uint8_t> px((size_t)W * H * 3);
    glFinish();
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::vector<uint8_t> flipped((size_t)W * H * 3);
    for (int y = 0; y < H; y++) std::memcpy(&flipped[(size_t)y * W * 3], &px[(size_t)(H - 1 - y) * W * 3], (size_t)W * 3);
    outPng = encodePng(W, H, 3, flipped.data());
    return !outPng.empty();
}

// Software render (renderScene) with the GUI's current camera, animation state and toggles.
static Image renderCurrentSoftware(int width, int height, int ssaa) {
    ViewScene& vs = g.v;
    Scene tmp = vs.scene;
    RenderRequest req;
    req.width = width;
    req.height = height;
    req.ssaa = ssaa;
    OrbitCam& c = g.cam;
    req.hasCamera = true;
    req.camera = CameraSettings();
    req.camera.autoFrame = false;
    req.camera.position = camEye(c);
    req.camera.target = c.target;
    req.camera.targetSet = true;
    req.camera.up = {0, 1, 0};
    req.camera.fov = c.fov;
    req.camera.nearSet = false;
    req.camera.farSet = false;
    if (vs.mode > 0 && vs.mode <= (int)tmp.anim.clips.size()) {
        tmp.anim.autoplay.clear();
        tmp.anim.timeline.clear();
        TimelineEvent ev;
        ev.at = 0.0f;
        ev.action = TimelineAction::Play;
        ev.clip = tmp.anim.clips[vs.mode - 1].name;
        tmp.anim.timeline.push_back(ev);
        req.time = vs.clipTime;
    } else {
        req.time = vs.time;
    }
    tmp.render.shadows = g.shadowsOn;
    tmp.render.environment = g.envOn;
    return renderScene(tmp, req);
}

// ---------- commands & UI helpers ----------

enum {
    ID_FILE_OPEN = 1001, ID_FILE_RELOAD = 1002, ID_FILE_RENDER_PNG = 1003, ID_FILE_EXPORT_GLB = 1004, ID_FILE_EXIT = 1005,
    ID_VIEW_RESET = 1010, ID_VIEW_FIT = 1011, ID_VIEW_SHADOWS = 1012, ID_VIEW_ENV = 1013,
    ID_ANIM_PLAY = 1020, ID_ANIM_RESTART = 1021, ID_ANIM_TIMELINE = 1022,
    ID_HELP_CONTROLS = 1030, ID_HELP_ABOUT = 1031,
    ID_WORKS_CHOOSE = 1040, ID_WORKS_REFRESH = 1041, ID_WORKS_SAVE = 1042, ID_WORKS_FOLDER = 1043,
    ID_WORKS_MCP_CONFIG = 1044, ID_WORKS_RESET = 1045,
    ID_CLIP_BASE = 1100
};

static void showMsg(const std::string& title, const std::string& text, bool isError) {
    if (g.noDialogs || !g.hwnd) {
        std::fprintf(isError ? stderr : stdout, "%s: %s\n", title.c_str(), text.c_str());
        return;
    }
    MessageBoxW(g.hwnd, toWide(text).c_str(), toWide(title).c_str(), MB_OK | (isError ? MB_ICONERROR : MB_ICONINFORMATION));
}

static int currentClipIndex() {
    if (g.v.mode > 0 && g.v.mode <= (int)g.v.scene.anim.clips.size()) return g.v.mode - 1;
    return -1;
}

static double activeTime() { return g.v.mode > 0 ? g.v.clipTime : g.v.time; }

static void setActiveTime(double t) {
    if (g.v.mode > 0) g.v.clipTime = t; else g.v.time = t;
}

static double activeDuration() {
    int ci = currentClipIndex();
    if (ci >= 0) return (double)g.v.scene.anim.clips[ci].duration;
    double last = 0.0;
    for (const auto& e : g.v.scene.anim.timeline) last = std::max(last, (double)e.at);
    return last;
}

static void rebuildMenu() {
    if (!g.hwnd) return;
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, ID_FILE_OPEN, L"&Open...\tCtrl+O");
    AppendMenuW(file, MF_STRING, ID_FILE_RELOAD, L"&Reload\tF5");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, ID_FILE_RENDER_PNG, L"&Render PNG (software)...\tCtrl+S");
    AppendMenuW(file, MF_STRING, ID_FILE_EXPORT_GLB, L"&Export GLB...\tCtrl+E");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, ID_FILE_EXIT, L"E&xit\tAlt+F4");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"&File");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, ID_VIEW_RESET, L"&Reset Camera\tHome");
    AppendMenuW(view, MF_STRING, ID_VIEW_FIT, L"&Fit Scene\tF");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING | (g.shadowsOn ? MF_CHECKED : MF_UNCHECKED), ID_VIEW_SHADOWS, L"&Shadows");
    AppendMenuW(view, MF_STRING | (g.envOn ? MF_CHECKED : MF_UNCHECKED), ID_VIEW_ENV, L"Studio &Environment");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"&View");

    HMENU anim = CreatePopupMenu();
    AppendMenuW(anim, MF_STRING | (g.v.playing ? MF_CHECKED : MF_UNCHECKED), ID_ANIM_PLAY, L"&Play / Pause\tSpace");
    AppendMenuW(anim, MF_STRING, ID_ANIM_RESTART, L"&Restart\tR");
    AppendMenuW(anim, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(anim, MF_STRING | (g.v.loaded && g.v.mode == 0 ? MF_CHECKED : MF_UNCHECKED), ID_ANIM_TIMELINE, L"&Timeline / Autoplay\t0");
    if (g.v.loaded && !g.v.scene.anim.clips.empty()) {
        AppendMenuW(anim, MF_SEPARATOR, 0, nullptr);
        int n = (int)g.v.scene.anim.clips.size();
        for (int i = 0; i < n && i < 99; i++) {
            const Clip& cl = g.v.scene.anim.clips[i];
            std::string label = cl.name + sfmt("  (%.2fs)", cl.duration);
            if (i < 9) label += sfmt("\t%d", i + 1);
            AppendMenuW(anim, MF_STRING | (g.v.mode == i + 1 ? MF_CHECKED : MF_UNCHECKED), ID_CLIP_BASE + i, toWide(label).c_str());
        }
    }
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)anim, L"&Animation");

    HMENU works = CreatePopupMenu();
    AppendMenuW(works, MF_STRING | (g.noDialogs ? MF_GRAYED : MF_ENABLED), ID_WORKS_CHOOSE, L"&Выбрать папку работ…");
    AppendMenuW(works, MF_STRING | (g.worksEnabled ? MF_ENABLED : MF_GRAYED), ID_WORKS_REFRESH, L"&Обновить вкладки\tF6");
    AppendMenuW(works, MF_STRING | ((g.worksEnabled && !g.worksDir.empty()) ? MF_ENABLED : MF_GRAYED), ID_WORKS_FOLDER, L"Открыть папку в &проводнике");
    AppendMenuW(works, MF_STRING | (g.worksEnabled ? MF_ENABLED : MF_GRAYED), ID_WORKS_MCP_CONFIG, L"&Записать MCP-конфиг в папку работ");
    AppendMenuW(works, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(works, MF_STRING | ((g.worksEnabled && g.v.loaded) ? MF_ENABLED : MF_GRAYED), ID_WORKS_SAVE, L"&Сохранить сцену как работу");
    AppendMenuW(works, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(works, MF_STRING | ((!g.noDialogs && (g.worksEnabled || !g.worksDir.empty())) ? MF_ENABLED : MF_GRAYED), ID_WORKS_RESET, L"С&бросить папку работ и MCP…");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)works, L"&Работы");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, ID_HELP_CONTROLS, L"&Controls\tF1");
    AppendMenuW(help, MF_STRING, ID_HELP_ABOUT, L"&About");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"&Help");

    HMENU old = g.menu;
    g.menu = bar;
    SetMenu(g.hwnd, bar);
    if (old) DestroyMenu(old);
    DrawMenuBar(g.hwnd);
}

static void updateTitle() {
    if (!g.hwnd) return;
    std::string t;
    if (!g.v.loaded) {
        t = "SceneForge";
    } else {
        std::string modeName = "timeline";
        int ci = currentClipIndex();
        if (ci >= 0) modeName = "clip: " + g.v.scene.anim.clips[ci].name;
        t = "SceneForge \xE2\x80\x94 " + g.v.label + " \xE2\x80\x94 " + modeName + (g.v.playing ? "" : " (paused)");
    }
    if (t != g.title) {
        g.title = t;
        SetWindowTextW(g.hwnd, toWide(t).c_str());
    }
}

static void updateStatus(bool force) {
    if (!g.hwnd) return;
    double now = (double)GetTickCount64();
    if (!force && now - g.lastStatus < 200.0) return;
    g.lastStatus = now;
    updateTitle();
    if (!g.status) return;
    std::string s;
    if (!g.v.loaded) {
        s = "No scene loaded \xE2\x80\x94 File > Open (Ctrl+O) or drop a .json file onto the window";
    } else {
        ViewScene& vs = g.v;
        std::string modeName;
        double t = 0, dur = 0;
        int ci = currentClipIndex();
        if (ci >= 0) {
            const Clip& cl = vs.scene.anim.clips[ci];
            modeName = "clip '" + cl.name + "'";
            t = vs.clipTime; dur = cl.duration;
        } else {
            modeName = "timeline";
            t = vs.time; dur = activeDuration();
        }
        int lights = 0;
        for (const auto& nd : vs.scene.nodes) if (nd.lightType != LightType::None) lights++;
        s = sfmt("%s  |  %s  %.2f / %.2fs  |  %s  |  %.0f fps  |  %d nodes, %d clips, %d lights  |  LMB orbit \xC2\xB7 RMB pan \xC2\xB7 wheel zoom \xC2\xB7 Space play/pause \xC2\xB7 R restart \xC2\xB7 0..9 clips \xC2\xB7 F1 help",
                 vs.label.c_str(), modeName.c_str(), t, dur, vs.playing ? "playing" : "PAUSED", g.fps,
                 (int)vs.scene.nodes.size(), (int)vs.scene.anim.clips.size(), lights);
    }
    SetWindowTextW(g.status, toWide(s).c_str());
}

// ---------- AI works tabs (top bar: thumbnail tabs, open/delete, choose folder) ----------

static const int kWorksBarH = 96;
static const int kWorksViewOnlyH = 30;
static const int kWorksTabW = 164;
static const int kWorksTabH = 86;
static const int kWorksTabGap = 6;
static const int kWorksPadX = 6;
static const int kWorksArrowW = 22;
static const int kWorksResetW = 84;      // right strip of the works bar reserved for the "Сбросить" button
static const int kWorksResetBtnW = 72;
static const int kWorksResetBtnH = 24;
static const wchar_t* kWorksBarClass = L"SceneForgeGuiWorks";

static void layoutChildren();

static std::string worksLower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// Cheap fingerprint of the works folder: file names + sizes + mtimes of *.sfwork.json (for auto-refresh).
static std::string worksDirSignature(const std::string& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> parts;
    fs::path dp = fs::u8path(dir);
    for (fs::directory_iterator it(dp, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        std::string n = it->path().filename().u8string();
        std::string low = worksLower(n);
        if (low.size() <= 12 || low.compare(low.size() - 12, 12, ".sfwork.json") != 0) continue;
        long long sz = (long long)it->file_size(e2);
        auto tm = fs::last_write_time(it->path(), e2);
        parts.push_back(n + "|" + std::to_string(sz) + "|" + std::to_string((long long)tm.time_since_epoch().count()));
    }
    std::sort(parts.begin(), parts.end());
    std::string out;
    for (const auto& p : parts) { out += p; out += "\n"; }
    return out;
}

struct WorksLayout {
    int W = 0, H = 0;
    bool overflow = false;
    int clipL = 0, clipR = 0;
    int total = 0;
    int maxScroll = 0;
};

static int worksContentW(int W) { return std::max(0, W - kWorksResetW); }

static RECT worksResetBtnRect(int W, int H) {
    RECT r;
    r.right = W - 6;
    r.left = r.right - kWorksResetBtnW;
    r.top = std::max(4, (H - kWorksResetBtnH) / 2);
    r.bottom = r.top + kWorksResetBtnH;
    return r;
}

static WorksLayout worksLayout(int W, int H) {
    WorksLayout L;
    L.W = W; L.H = H;
    int contentW = worksContentW(W);
    int n = (int)g.works.size();
    L.total = kWorksPadX + n * (kWorksTabW + kWorksTabGap);
    if (L.total > contentW) {
        L.overflow = true;
        L.clipL = kWorksArrowW;
        L.clipR = std::max(L.clipL, contentW - kWorksArrowW);
        L.maxScroll = std::max(0, L.total - (L.clipR - L.clipL) + kWorksPadX);
    } else {
        L.overflow = false;
        L.clipL = 0;
        L.clipR = contentW;
        L.maxScroll = 0;
    }
    return L;
}

static void worksClampScroll(int W) {
    WorksLayout L = worksLayout(W, 1);
    if (!L.overflow) { g.worksScroll = 0; return; }
    if (g.worksScroll > L.maxScroll) g.worksScroll = L.maxScroll;
    if (g.worksScroll < 0) g.worksScroll = 0;
}

static RECT worksTabRect(const WorksLayout&, int i) {
    RECT r;
    r.left = kWorksPadX + i * (kWorksTabW + kWorksTabGap) - g.worksScroll;
    r.top = 5;
    r.right = r.left + kWorksTabW;
    r.bottom = r.top + kWorksTabH;
    return r;
}

static RECT worksDeleteRect(const RECT& tab) {
    RECT r;
    r.right = tab.right - 6;
    r.left = r.right - 18;
    r.top = tab.top + 6;
    r.bottom = r.top + 18;
    return r;
}

static RECT worksViewOnlyBtn(int W, int H) {
    RECT r;
    int bw = 150, bh = 22;
    r.right = W - 8;
    r.left = r.right - bw;
    r.top = (H - bh) / 2;
    r.bottom = r.top + bh;
    return r;
}

static int worksTabAt(const WorksLayout& L, int x, int y) {
    if (x < L.clipL || x >= L.clipR) return -1;
    if (y < 5 || y >= 5 + kWorksTabH) return -1;
    for (int i = 0; i < (int)g.works.size(); i++) {
        RECT r = worksTabRect(L, i);
        if (x >= r.left && x < r.right) return i;
    }
    return -1;
}

static void worksRebuildThumbs() {
    g.workThumbBgra.assign(g.works.size(), std::vector<uint8_t>());
    g.workThumbW.assign(g.works.size(), 0);
    g.workThumbH.assign(g.works.size(), 0);
    for (size_t i = 0; i < g.works.size(); i++) {
        WorkInfo& w = g.works[i];
        if (!worksEnsureThumb(w)) continue;
        int tw = w.thumbW, th = w.thumbH;
        if (tw <= 0 || th <= 0 || w.thumbRgba.size() < (size_t)tw * th * 4) continue;
        std::vector<uint8_t>& bgra = g.workThumbBgra[i];
        bgra.resize((size_t)tw * th * 4);
        for (size_t k = 0; k < (size_t)tw * th; k++) {
            bgra[k * 4 + 0] = w.thumbRgba[k * 4 + 2];
            bgra[k * 4 + 1] = w.thumbRgba[k * 4 + 1];
            bgra[k * 4 + 2] = w.thumbRgba[k * 4 + 0];
            bgra[k * 4 + 3] = 255;
        }
        g.workThumbW[i] = tw;
        g.workThumbH[i] = th;
        // thumbnails are cached as BGRA for GDI; drop the RGBA copy
        w.thumbRgba.clear();
        w.thumbW = w.thumbH = 0;
    }
}

// Re-reads the works folder (works + previews), keeps the active tab by work id.
static void refreshWorks() {
    if (!g.worksEnabled) {
        g.works.clear();
        g.workThumbBgra.clear();
        g.workThumbW.clear();
        g.workThumbH.clear();
        g.activeWork = -1;
        g.worksSignature.clear();
        if (g.worksBar) InvalidateRect(g.worksBar, nullptr, FALSE);
        return;
    }
    std::vector<WorkInfo> list;
    std::string err;
    if (!worksList(g.worksDir, list, &err)) list.clear();
    g.worksSignature = worksDirSignature(g.worksDir);
    g.works = std::move(list);
    worksRebuildThumbs();
    g.activeWork = -1;
    if (!g.v.workId.empty()) {
        for (size_t i = 0; i < g.works.size(); i++) {
            if (worksLower(g.works[i].id) == worksLower(g.v.workId)) { g.activeWork = (int)i; break; }
        }
        // The open work was deleted (from the folder, the GUI or another process): keep the scene
        // in memory, but it is no longer a saved work with a tab.
        if (g.activeWork < 0) g.v.workId.clear();
    }
    if (g.worksBar) {
        RECT rc{};
        GetClientRect(g.worksBar, &rc);
        worksClampScroll(std::max(1, (int)(rc.right - rc.left)));
        InvalidateRect(g.worksBar, nullptr, FALSE);
    }
}

static void worksPollTick(double now) {
    if (!g.worksEnabled) return;
    if (now - g.lastWorksPoll < 1200.0) return;
    g.lastWorksPoll = now;
    std::string sig = worksDirSignature(g.worksDir);
    if (sig != g.worksSignature) refreshWorks();
}

static int CALLBACK worksBrowseCb(HWND hwnd, UINT msg, LPARAM, LPARAM data) {
    if (msg == BFFM_INITIALIZED && data) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
    return 0;
}

static bool pickFolderDialog(const std::wstring& title, const std::wstring& initial, std::wstring& out) {
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool ok = false;
    std::wstring init = initial;
    BROWSEINFOW bi{};
    bi.hwndOwner = g.hwnd;
    bi.lpszTitle = title.c_str();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    if (!init.empty()) { bi.lpfn = worksBrowseCb; bi.lParam = (LPARAM)init.c_str(); }
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t buf[MAX_PATH] = L"";
        if (SHGetPathFromIDListW(pidl, buf) && buf[0]) { out = buf; ok = true; }
        CoTaskMemFree(pidl);
    }
    if (SUCCEEDED(hrCo)) CoUninitialize();
    return ok;
}

// "Работы > Выбрать папку…" (interactive only): pick, create if needed, remember in settings.
static void chooseWorksFolder() {
    if (g.noDialogs || !g.hwnd) return;
    std::wstring initial = toWide(!g.worksDir.empty() ? g.worksDir : worksDefaultDirCandidate());
    std::wstring picked;
    while (true) {
        if (!pickFolderDialog(L"SceneForge — выберите папку для работ ИИ (сцены и анимации)", initial, picked)) return;
        std::string dir = fromWide(picked.c_str());
        std::string err;
        if (!worksEnsureDir(dir, err)) { showMsg("Папка работ", err, true); initial = picked; continue; }
        if (!worksSaveSettings(g.settingsPath, dir, err)) showMsg("Настройки", "Не удалось сохранить настройки: " + err, true);
        std::string cfgPath, cfgErr;
        if (!worksWriteMcpConfig(dir, cfgPath, cfgErr)) showMsg("MCP-конфиг", "Не удалось записать MCP-конфиг в папку работ: " + cfgErr, true);
        g.worksDir = dir;
        g.worksEnabled = true;
        g.worksViewOnly = false;
        g.worksBarH = kWorksBarH;
        g.worksScroll = 0;
        mcpSetWorksDir(dir);
        refreshWorks();
        layoutChildren();
        rebuildMenu();
        updateStatus(true);
        return;
    }
}

// Forgets the selected works folder and deletes our generated universal MCP config from it.
// Work files (.sfwork.json) are never deleted. Returns to view-only mode (folder can be chosen again).
static void resetWorksState(std::vector<std::string>& removed, std::string& err) {
    removed.clear();
    err.clear();
    std::string oldDir = g.worksDir;
    if (!oldDir.empty()) worksRemoveMcpConfig(oldDir, removed, err);
    if (!g.settingsPath.empty()) {
        std::string e;
        if (!worksSaveSettings(g.settingsPath, "", e) && err.empty()) err = "не удалось сохранить настройки: " + e;
    }
    g.worksDir.clear();
    g.worksEnabled = false;
    g.worksViewOnly = true;
    g.worksBarH = kWorksViewOnlyH;
    g.worksScroll = 0;
    g.activeWork = -1;
    g.v.workId.clear();
    g.worksHover = -1;
    g.worksHoverDel = false;
    g.worksHoverArrow = 0;
    g.worksHoverBtn = false;
    g.worksHoverReset = false;
    mcpSetWorksDir(std::string(""));
    refreshWorks();
    layoutChildren();
    rebuildMenu();
    updateTitle();
    updateStatus(true);
    if (g.worksBar) InvalidateRect(g.worksBar, nullptr, FALSE);
}

// "Сбросить" button / menu item: confirm (interactive only), then reset the works folder selection + MCP config.
static void resetWorksFolder(bool confirm) {
    if (confirm && !g.noDialogs && g.hwnd) {
        std::string msg = "Сбросить выбор папки работ и удалить сгенерированный MCP-конфиг?\n\n";
        if (!g.worksDir.empty()) msg += "Папка работ: " + g.worksDir + "\n";
        msg += "Настройка папки будет очищена, файл sceneforge-mcp.json (созданный SceneForge) будет удалён.\n"
               "Сами работы (.sfwork.json) не удаляются.\n\nПродолжить?";
        if (MessageBoxW(g.hwnd, toWide(msg).c_str(), L"SceneForge — сброс папки работ", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    }
    std::vector<std::string> removed;
    std::string err;
    resetWorksState(removed, err);
    if (!err.empty()) showMsg("Сбросить папку работ", err, true);
}

// First-run picker / unavailable folder handling; called once before the window is created.
static void initWorksAtStartup(const GuiOptions& opts) {
    g.settingsPath = worksSettingsPath(opts.settingsPath);
    g.worksNoWorks = opts.noWorks;
    bool interactive = !g.noDialogs && !opts.mcp && !opts.noWorks;
    std::string dir = opts.noWorks ? std::string() : worksResolveDir(opts.worksDir, opts.settingsPath);
    bool usable = false;
    if (!dir.empty()) {
        usable = worksDirUsable(dir);
        if (!usable && !opts.worksDir.empty()) {
            std::string err;
            usable = worksEnsureDir(dir, err);  // explicit --works: create the folder if needed
        }
    }
    if (interactive) {
        if (dir.empty()) {
            // first launch: choose the works folder and remember it (cancel = view-only mode)
            std::wstring picked, initial = toWide(worksDefaultDirCandidate());
            if (pickFolderDialog(L"SceneForge — выберите папку для работ ИИ (сцены и анимации)", initial, picked)) {
                std::string d = fromWide(picked.c_str());
                std::string err;
                if (worksEnsureDir(d, err)) {
                    if (!worksSaveSettings(g.settingsPath, d, err)) showMsg("Настройки", "Не удалось сохранить настройки: " + err, true);
                    dir = d;
                    usable = true;
                } else {
                    showMsg("Папка работ", err, true);
                }
            }
        } else if (!usable) {
            std::string msg = "Папка работ недоступна:\n" + dir + "\n\nВыбрать другую папку?\n\n«Да» — выбрать папку заново.\n«Нет» — работать в режиме просмотра (без вкладок работ).";
            if (MessageBoxW(g.hwnd, toWide(msg).c_str(), L"SceneForge — папка работ", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                std::wstring picked, initial = toWide(worksDefaultDirCandidate());
                if (pickFolderDialog(L"SceneForge — выберите папку для работ ИИ (сцены и анимации)", initial, picked)) {
                    std::string d = fromWide(picked.c_str());
                    std::string err;
                    if (worksEnsureDir(d, err)) {
                        if (!worksSaveSettings(g.settingsPath, d, err)) showMsg("Настройки", "Не удалось сохранить настройки: " + err, true);
                        dir = d;
                        usable = true;
                    } else {
                        showMsg("Папка работ", err, true);
                    }
                }
            }
        }
    }
    g.worksDir = dir;
    g.worksEnabled = usable;
    g.worksViewOnly = !usable;
    g.worksBarH = usable ? kWorksBarH : kWorksViewOnlyH;
    mcpSetWorksDir(usable ? g.worksDir : std::string(""));
    if (usable && !g.worksDir.empty()) {
        // universal MCP config for this works folder (one file: mcpServers + mcp blocks)
        std::string cfgPath, cfgErr;
        if (!worksWriteMcpConfig(g.worksDir, cfgPath, cfgErr) && interactive) showMsg("MCP-конфиг", "Не удалось записать MCP-конфиг в папку работ: " + cfgErr, true);
    }
    g.worksFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g.worksFontBold = CreateFontW(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g.worksFontSmall = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    if (g.worksEnabled) refreshWorks();
}

static bool openWorkIndex(int idx, std::string& err) {
    err.clear();
    if (idx < 0 || idx >= (int)g.works.size()) { err = "work not found"; return false; }
    Json env;
    WorkInfo wi;
    if (!worksReadFile(g.works[idx].file, env, wi, err)) return false;
    const Json* sc = env.get("scene");
    if (!sc || !sc->isObject()) { err = "work file has no scene object"; return false; }
    std::filesystem::path fp = std::filesystem::u8path(wi.file);
    LoadResult lr = loadSceneFromJson(*sc, fp.parent_path().u8string());
    if (!lr.ok) { err = "scene validation failed (" + std::to_string(lr.errorCount) + " error(s)):\n" + diagLines(lr, 10); return false; }
    std::string wid = wi.id;
    std::string title = wi.title;
    setScene(std::move(lr.scene), std::string(), title, sc);
    g.v.workId = wid;
    for (size_t i = 0; i < g.works.size(); i++) {
        if (worksLower(g.works[i].id) == worksLower(wid)) { g.activeWork = (int)i; break; }
    }
    if (g.worksBar) InvalidateRect(g.worksBar, nullptr, FALSE);
    return true;
}

static bool openWorkRef(const std::string& ref, std::string& err) {
    if (!g.worksEnabled || g.worksDir.empty()) { err = "works folder is not selected"; return false; }
    refreshWorks();
    std::string low = worksLower(ref);
    for (size_t i = 0; i < g.works.size(); i++) {
        const WorkInfo& w = g.works[i];
        std::string fn = std::filesystem::u8path(w.file).filename().u8string();
        if (worksLower(w.id) == low || worksLower(w.title) == low || worksLower(fn) == low) return openWorkIndex((int)i, err);
    }
    err = "work not found: '" + ref + "'";
    return false;
}

static bool reloadCurrentScene(std::string& err) {
    if (!g.v.loaded) { err = "no scene is open"; return false; }
    if (!g.v.workId.empty()) return openWorkRef(g.v.workId, err);
    if (g.v.path.empty()) { err = "this scene was opened from memory (no file path); use File > Open"; return false; }
    return openSceneFile(g.v.path, err);
}

static void deleteWorkIndex(int idx) {
    if (idx < 0 || idx >= (int)g.works.size()) return;
    std::string title = g.works[idx].title, id = g.works[idx].id, file = g.works[idx].file;
    if (!g.noDialogs && g.hwnd) {
        std::string msg = "Удалить работу «" + title + "»?\n\nФайл будет удалён с диска:\n" + file;
        if (MessageBoxW(g.hwnd, toWide(msg).c_str(), L"SceneForge — удалить работу", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    }
    std::string err;
    if (!worksDelete(file, err)) { showMsg("Удалить работу", err, true); return; }
    if (worksLower(g.v.workId) == worksLower(id)) g.v.workId.clear();
    refreshWorks();
    updateTitle();
    updateStatus(true);
}

static bool saveCurrentWork(const std::string& titleIn, const std::string& idIn, const std::string& kindIn, bool overwrite, bool preview, WorkInfo& info, bool& updated, std::string& err) {
    if (!g.worksEnabled || g.worksDir.empty()) { err = "works folder is not selected (Работы > Выбрать папку…, or start with --works <dir>)"; return false; }
    if (!g.v.loaded) { err = "no scene is open"; return false; }
    if (!g.v.hasJson) { err = "this scene has no JSON source (open a scene file or use the GUI MCP open tool)"; return false; }
    WorkSaveOptions opt;
    opt.title = titleIn.empty() ? (g.v.scene.name.empty() ? g.v.label : g.v.scene.name) : titleIn;
    opt.id = idIn;
    opt.kind = kindIn;
    opt.source = "gui";
    opt.overwrite = overwrite;
    opt.preview = preview;
    opt.previewTime = 0.35;
    if (!worksSave(g.worksDir, g.v.json, g.v.scene, opt, info, updated, err)) return false;
    g.v.workId = info.id;
    g.v.label = info.title;
    g.v.path.clear();
    refreshWorks();
    updateTitle();
    updateStatus(true);
    return true;
}

static void guiWorksChanged(void*) { refreshWorks(); }

// ----- works bar painting / mouse -----

static void worksDrawText(HDC dc, HFONT font, const std::wstring& s, RECT r, COLORREF col, UINT flags) {
    HGDIOBJ old = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetTextColor(dc, col);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

static void worksPaintResetBtn(HDC dc, int W, int H) {
    RECT b = worksResetBtnRect(W, H);
    bool hov = g.worksHoverReset;
    HBRUSH bb = CreateSolidBrush(hov ? RGB(74, 88, 118) : RGB(40, 48, 66));
    HPEN bp = CreatePen(PS_SOLID, 1, hov ? RGB(255, 154, 60) : RGB(74, 86, 112));
    HGDIOBJ ob = SelectObject(dc, bb), op = SelectObject(dc, bp);
    RoundRect(dc, b.left, b.top, b.right, b.bottom, 8, 8);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(bb);
    DeleteObject(bp);
    worksDrawText(dc, g.worksFontBold, L"Сбросить", b, hov ? RGB(255, 255, 255) : RGB(214, 222, 238), DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
}

static void worksPaintTo(HDC dc, int W, int H) {
    if (W <= 0 || H <= 0) return;
    SetBkMode(dc, TRANSPARENT);
    if (!g.worksEnabled) {
        HBRUSH bg = CreateSolidBrush(RGB(38, 34, 30));
        RECT full{0, 0, W, H};
        FillRect(dc, &full, bg);
        DeleteObject(bg);
        RECT btn = worksViewOnlyBtn(W, H);
        std::string txt = g.worksDir.empty()
            ? std::string("Режим просмотра: папка работ не выбрана")
            : ("Режим просмотра: папка работ недоступна (" + g.worksDir + ")");
        RECT tr{10, 0, btn.left - 10, H};
        worksDrawText(dc, g.worksFont, toWide(txt), tr, RGB(255, 206, 150), DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        HBRUSH bb = CreateSolidBrush(g.worksHoverBtn ? RGB(255, 178, 96) : RGB(255, 154, 60));
        HPEN bp = CreatePen(PS_SOLID, 1, RGB(255, 196, 130));
        HGDIOBJ ob = SelectObject(dc, bb), op = SelectObject(dc, bp);
        RoundRect(dc, btn.left, btn.top, btn.right, btn.bottom, 8, 8);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(bb);
        DeleteObject(bp);
        worksDrawText(dc, g.worksFontBold, L"Выбрать папку…", btn, RGB(24, 20, 16), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        return;
    }
    HBRUSH bg = CreateSolidBrush(RGB(24, 28, 38));
    RECT full{0, 0, W, H};
    FillRect(dc, &full, bg);
    DeleteObject(bg);
    {
        HBRUSH dv = CreateSolidBrush(RGB(52, 60, 80));
        RECT div{0, H - 1, W, H};
        FillRect(dc, &div, dv);
        DeleteObject(dv);
    }
    int n = (int)g.works.size();
    if (n == 0) {
        RECT tr{14, 0, std::max(14, worksContentW(W) - 10), H};
        worksDrawText(dc, g.worksFont, L"Пока нет работ ИИ. ИИ сохраняет их через MCP (sceneforge_save_work) или меню «Работы» → «Сохранить сцену как работу».", tr, RGB(170, 180, 200), DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        worksPaintResetBtn(dc, W, H);
        return;
    }
    WorksLayout L = worksLayout(W, H);
    int save = SaveDC(dc);
    IntersectClipRect(dc, L.clipL, 0, L.clipR, H);
    for (int i = 0; i < n; i++) {
        RECT r = worksTabRect(L, i);
        if (r.right < L.clipL || r.left > L.clipR) continue;
        bool sel = (i == g.activeWork);
        bool hov = (i == g.worksHover);
        {
            HBRUSH tb = CreateSolidBrush(sel ? RGB(54, 68, 100) : (hov ? RGB(46, 54, 74) : RGB(36, 42, 56)));
            HPEN tp = CreatePen(PS_SOLID, sel ? 2 : 1, sel ? RGB(255, 154, 60) : RGB(66, 76, 98));
            HGDIOBJ ob = SelectObject(dc, tb), op = SelectObject(dc, tp);
            RoundRect(dc, r.left, r.top, r.right, r.bottom, 10, 10);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(tb);
            DeleteObject(tp);
        }
        RECT trc{r.left + 8, r.top + 8, r.left + 8 + 76, r.top + 8 + 56};
        {
            HBRUSH ph = CreateSolidBrush(RGB(14, 17, 24));
            FillRect(dc, &trc, ph);
            DeleteObject(ph);
        }
        if (i < (int)g.workThumbBgra.size() && g.workThumbW[i] > 0 && g.workThumbH[i] > 0 && !g.workThumbBgra[i].empty()) {
            int tw = g.workThumbW[i], th = g.workThumbH[i];
            double sc = std::min(76.0 / tw, 56.0 / th);
            int dw = std::max(1, (int)std::lround(tw * sc)), dh = std::max(1, (int)std::lround(th * sc));
            int dx = trc.left + (76 - dw) / 2, dy = trc.top + (56 - dh) / 2;
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = tw;
            bi.bmiHeader.biHeight = -th;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            StretchDIBits(dc, dx, dy, dw, dh, 0, 0, tw, th, g.workThumbBgra[i].data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        }
        {
            HPEN fr = CreatePen(PS_SOLID, 1, RGB(80, 92, 118));
            HGDIOBJ of = SelectObject(dc, fr), on = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, trc.left, trc.top, trc.right, trc.bottom);
            SelectObject(dc, of);
            SelectObject(dc, on);
            DeleteObject(fr);
        }
        bool anim = (g.works[i].kind == "animation");
        RECT kr{r.left + 90, r.top + 12, r.right - 8, r.top + 28};
        worksDrawText(dc, g.worksFontSmall, anim ? L"Анимация" : L"Сцена", kr, anim ? RGB(255, 178, 102) : RGB(126, 190, 255), DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);
        std::string src = g.works[i].source.empty() ? std::string("json") : g.works[i].source;
        RECT sr{r.left + 90, r.top + 30, r.right - 8, r.top + 44};
        worksDrawText(dc, g.worksFontSmall, toWide(src), sr, RGB(140, 150, 170), DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);
        RECT dr = worksDeleteRect(r);
        bool hd = hov && g.worksHoverDel;
        if (hd) {
            HBRUSH db = CreateSolidBrush(RGB(206, 66, 66));
            HPEN dp = CreatePen(PS_SOLID, 1, RGB(240, 110, 110));
            HGDIOBJ odb = SelectObject(dc, db), odp = SelectObject(dc, dp);
            RoundRect(dc, dr.left, dr.top, dr.right, dr.bottom, 8, 8);
            SelectObject(dc, odb);
            SelectObject(dc, odp);
            DeleteObject(db);
            DeleteObject(dp);
        }
        worksDrawText(dc, g.worksFontBold, L"\u00D7", dr, hd ? RGB(255, 255, 255) : RGB(160, 170, 190), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        RECT tr2{r.left + 8, r.top + 64, r.right - 8, r.top + 82};
        worksDrawText(dc, g.worksFontBold, toWide(g.works[i].title), tr2, sel ? RGB(255, 255, 255) : RGB(226, 232, 244), DT_SINGLELINE | DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    RestoreDC(dc, save);
    worksPaintResetBtn(dc, W, H);
    if (L.overflow) {
        for (int side = -1; side <= 1; side += 2) {
            RECT ar;
            ar.left = (side < 0) ? 0 : (worksContentW(W) - kWorksArrowW);
            ar.right = ar.left + kWorksArrowW;
            ar.top = 0;
            ar.bottom = H;
            bool hovA = (g.worksHoverArrow == side);
            bool can = (side < 0) ? (g.worksScroll > 0) : (g.worksScroll < L.maxScroll);
            HBRUSH ab = CreateSolidBrush(hovA && can ? RGB(52, 62, 86) : RGB(30, 36, 50));
            FillRect(dc, &ar, ab);
            DeleteObject(ab);
            worksDrawText(dc, g.worksFontBold, side < 0 ? L"\u2039" : L"\u203A", ar, can ? RGB(225, 232, 245) : RGB(90, 100, 120), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        }
    }
}

static void worksPaintWindow(HWND hwnd, HDC target) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int W = std::max(1, (int)(rc.right - rc.left)), H = std::max(1, (int)(rc.bottom - rc.top));
    HDC mem = CreateCompatibleDC(target);
    HBITMAP bmp = CreateCompatibleBitmap(target, W, H);
    HGDIOBJ old = SelectObject(mem, bmp);
    worksPaintTo(mem, W, H);
    BitBlt(target, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

static void worksSetHover(int tab, bool del, int arrow, bool btn, bool reset, HWND hwnd) {
    if (g.worksHover != tab || g.worksHoverDel != del || g.worksHoverArrow != arrow || g.worksHoverBtn != btn || g.worksHoverReset != reset) {
        g.worksHover = tab;
        g.worksHoverDel = del;
        g.worksHoverArrow = arrow;
        g.worksHoverBtn = btn;
        g.worksHoverReset = reset;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static void worksUpdateHover(int x, int y, HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int W = std::max(1, (int)(rc.right - rc.left)), H = std::max(1, (int)(rc.bottom - rc.top));
    if (!g.worksEnabled) {
        RECT b = worksViewOnlyBtn(W, H);
        POINT pt{x, y};
        worksSetHover(-1, false, 0, PtInRect(&b, pt) != 0, false, hwnd);
        return;
    }
    POINT pt{x, y};
    RECT rb = worksResetBtnRect(W, H);
    if (PtInRect(&rb, pt)) {
        worksSetHover(-1, false, 0, false, true, hwnd);
        return;
    }
    int contentW = worksContentW(W);
    WorksLayout L = worksLayout(W, H);
    if (L.overflow && (x < kWorksArrowW || (x >= contentW - kWorksArrowW && x < contentW))) {
        worksSetHover(-1, false, x < kWorksArrowW ? -1 : 1, false, false, hwnd);
        return;
    }
    int idx = worksTabAt(L, x, y);
    bool del = false;
    if (idx >= 0) {
        RECT d = worksDeleteRect(worksTabRect(L, idx));
        del = PtInRect(&d, pt) != 0;
    }
    worksSetHover(idx, del, 0, false, false, hwnd);
}

static void worksClick(int x, int y, HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int W = std::max(1, (int)(rc.right - rc.left)), H = std::max(1, (int)(rc.bottom - rc.top));
    POINT pt{x, y};
    if (!g.worksEnabled) {
        RECT b = worksViewOnlyBtn(W, H);
        if (PtInRect(&b, pt)) chooseWorksFolder();
        return;
    }
    RECT rb = worksResetBtnRect(W, H);
    if (PtInRect(&rb, pt)) { resetWorksFolder(true); return; }
    int contentW = worksContentW(W);
    WorksLayout L = worksLayout(W, H);
    if (L.overflow) {
        if (x < kWorksArrowW) { g.worksScroll -= kWorksTabW; worksClampScroll(W); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (x >= contentW - kWorksArrowW && x < contentW) { g.worksScroll += kWorksTabW; worksClampScroll(W); InvalidateRect(hwnd, nullptr, FALSE); return; }
    }
    int idx = worksTabAt(L, x, y);
    if (idx < 0) return;
    RECT r = worksTabRect(L, idx);
    RECT d = worksDeleteRect(r);
    if (PtInRect(&d, pt)) { deleteWorkIndex(idx); return; }
    std::string err;
    if (!openWorkIndex(idx, err)) showMsg("Открыть работу", err, true);
}

static LRESULT CALLBACK worksProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            worksPaintWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT:
            worksPaintWindow(hwnd, (HDC)wp);
            return 0;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE: {
            int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            worksUpdateHover(x, y, hwnd);
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            worksSetHover(-1, false, 0, false, false, hwnd);
            return 0;
        case WM_MOUSEWHEEL: {
            if (!g.worksEnabled) return 0;
            RECT rc{};
            GetClientRect(hwnd, &rc);
            int W = std::max(1, (int)(rc.right - rc.left));
            WorksLayout L = worksLayout(W, 1);
            if (!L.overflow) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g.worksScroll -= (delta / 120) * 90;
            worksClampScroll(W);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            worksClick(x, y, hwnd);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Reads the GL back buffer of the 3D canvas into top-down RGB (canvasW x canvasH).
static bool readCanvasRgb(std::vector<uint8_t>& rgbTopDown) {
    int W = std::max(1, g.canvasW), H = std::max(1, g.canvasH);
    std::vector<uint8_t> px((size_t)W * H * 3);
    glFinish();
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    rgbTopDown.resize((size_t)W * H * 3);
    for (int y = 0; y < H; y++) std::memcpy(&rgbTopDown[(size_t)y * W * 3], &px[(size_t)(H - 1 - y) * W * 3], (size_t)W * 3);
    return true;
}

// Composes the whole client area: works tabs bar (GDI) + 3D canvas (GL framebuffer) + status bar.
// (PrintWindow is not used: OpenGL child windows are not captured reliably by it.)
static bool captureClientPng(const std::vector<uint8_t>& canvasRgb, std::string& outPng) {
    outPng.clear();
    if (!g.hwnd) return false;
    RECT rc{};
    GetClientRect(g.hwnd, &rc);
    int W = std::max(1, (int)(rc.right - rc.left)), H = std::max(1, (int)(rc.bottom - rc.top));
    HDC wdc = GetDC(g.hwnd);
    HDC mem = CreateCompatibleDC(wdc);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mem, bmp);
        uint8_t* p = (uint8_t*)bits;
        int barH = (g.worksBar && g.worksBarH > 0) ? std::min(g.worksBarH, H) : 0;
        int statusH = std::min(kStatusH, H);
        int canvasY = barH, canvasHh = std::max(0, H - barH - statusH);
        // 1) background: status strip uses the dialog face colour, the rest dark
        COLORREF face = GetSysColor(COLOR_BTNFACE);
        for (int y = 0; y < H; y++) {
            bool st = (y >= H - statusH);
            uint8_t b0 = st ? (uint8_t)(face & 0xFF) : (uint8_t)20;
            uint8_t b1 = st ? (uint8_t)((face >> 8) & 0xFF) : (uint8_t)20;
            uint8_t b2 = st ? (uint8_t)((face >> 16) & 0xFF) : (uint8_t)20;
            for (int x = 0; x < W; x++) { uint8_t* q = p + ((size_t)y * W + x) * 4; q[0] = b0; q[1] = b1; q[2] = b2; q[3] = 255; }
        }
        // 2) works tabs bar at the top
        if (g.worksBar && barH > 0) worksPaintTo(mem, W, barH);
        // 3) 3D canvas below the works bar (GL framebuffer, already flipped to top-down RGB)
        int cw = g.canvasW, chh = g.canvasH;
        if (!canvasRgb.empty() && cw > 0 && chh > 0 && (int)canvasRgb.size() >= (size_t)cw * chh * 3) {
            for (int y = 0; y < chh; y++) {
                int dy = canvasY + y;
                if (dy < 0 || dy >= H) continue;
                const uint8_t* s = &canvasRgb[(size_t)y * cw * 3];
                for (int x = 0; x < cw && x < W; x++) {
                    uint8_t* q = p + ((size_t)dy * W + x) * 4;
                    q[0] = s[(size_t)x * 3 + 2]; q[1] = s[(size_t)x * 3 + 1]; q[2] = s[(size_t)x * 3 + 0]; q[3] = 255;
                }
            }
        }
        (void)canvasHh;
        // 4) status bar (static control) drawn into the bottom strip
        if (g.status && statusH > 0) {
            POINT oldOrg{};
            SetViewportOrgEx(mem, 0, H - statusH, &oldOrg);
            SendMessageW(g.status, WM_PRINTCLIENT, (WPARAM)mem, PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN);
            SetViewportOrgEx(mem, oldOrg.x, oldOrg.y, nullptr);
        }
        GdiFlush();
        std::vector<uint8_t> rgb((size_t)W * H * 3);
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                const uint8_t* s = p + ((size_t)y * W + x) * 4;
                uint8_t* d = &rgb[((size_t)y * W + x) * 3];
                d[0] = s[2]; d[1] = s[1]; d[2] = s[0];
            }
        }
        outPng = encodePng(W, H, 3, rgb.data());
        ok = !outPng.empty();
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(g.hwnd, wdc);
    return ok;
}

static std::wstring defaultFileBase(const char* suffix) {
    std::filesystem::path dir;
    std::string stem = g.v.loaded ? g.v.label : std::string("scene");
    size_t dot = stem.rfind('.');
    if (dot != std::string::npos && dot > 0) stem = stem.substr(0, dot);
    if (g.v.loaded && !g.v.path.empty()) {
        std::filesystem::path sp = std::filesystem::u8path(g.v.path);
        dir = sp.parent_path();
    }
    if (dir.empty()) {
        std::error_code ec;
        dir = std::filesystem::current_path(ec);
    }
    std::filesystem::path full = dir / (stem + suffix);
    return toWide(full.u8string());
}

static bool openFileDialog() {
    wchar_t buf[4096] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g.hwnd;
    ofn.lpstrFilter = L"SceneForge scenes (*.json)\0*.json\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    ofn.lpstrTitle = L"Open scene";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    std::string err;
    if (!openSceneFile(fromWide(buf), err)) { showMsg("Open scene", err, true); return false; }
    return true;
}

static void savePngInteractive() {
    if (!g.v.loaded) return;
    std::wstring def = defaultFileBase("_render.png");
    wchar_t buf[4096];
    wcsncpy(buf, def.c_str(), 4095);
    buf[4095] = 0;
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g.hwnd;
    ofn.lpstrFilter = L"PNG image (*.png)\0*.png\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    ofn.lpstrDefExt = L"png";
    ofn.lpstrTitle = L"Render PNG (software renderer)";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;
    std::string path = fromWide(buf);
    const RenderSettings& rs = g.v.scene.render;
    HCURSOR oldCur = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    Image img = renderCurrentSoftware(rs.width, rs.height, rs.ssaa);
    std::string png = encodePng(img.width, img.height, 3, img.rgb.data());
    SetCursor(oldCur);
    if (png.empty() || !writeFileBytes(path, png.data(), png.size())) {
        showMsg("Render PNG", "cannot write '" + path + "'", true);
        return;
    }
    showMsg("Render PNG", sfmt("Rendered %dx%d (ssaa=%d) at t=%.3fs\n-> %s", img.width, img.height, rs.ssaa, activeTime(), path.c_str()), false);
}

static void exportGlbInteractive() {
    if (!g.v.loaded) return;
    std::wstring def = defaultFileBase(".glb");
    wchar_t buf[4096];
    wcsncpy(buf, def.c_str(), 4095);
    buf[4095] = 0;
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g.hwnd;
    ofn.lpstrFilter = L"glTF binary (*.glb)\0*.glb\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    ofn.lpstrDefExt = L"glb";
    ofn.lpstrTitle = L"Export GLB";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;
    std::string path = fromWide(buf);
    std::string err;
    if (!exportGlbFile(g.v.scene, path, 30.0f, err)) { showMsg("Export GLB", "export failed: " + err, true); return; }
    std::vector<uint8_t> bytes;
    size_t sz = readFileBytes(path, bytes) ? bytes.size() : 0;
    showMsg("Export GLB", sfmt("Exported GLB: %s (%.1f KB, %d clip(s))", path.c_str(), sz / 1024.0, (int)g.v.scene.anim.clips.size()), false);
}

static void showControls() {
    showMsg("SceneForge \xE2\x80\x94 Controls",
        "Mouse: LMB drag = orbit, RMB drag (or Shift+LMB) = pan, wheel = zoom, double-click = reset view\n"
        "Space = play / pause, R = restart, 0 = timeline / autoplay, 1..9 = play clip by index\n"
        "Home = reset camera, F = fit scene, F5 = reload file, Ctrl+O = open, Ctrl+S = render PNG (software),\n"
        "Ctrl+E = export GLB, F1 = this help, Esc = quit\n"
        "Drop a .json scene onto the window to open it.\n"
        "Run with --mcp to let an AI agent drive this same window over MCP (stdio).",
        false);
}

static void showAbout() {
    showMsg("About SceneForge",
        "SceneForge GUI " SF_VERSION "\n"
        "Own C++17 engine, zero external dependencies.\n"
        "OpenGL 3.3 preview: GGX Cook-Torrance PBR, analytic studio environment (IBL-lite), shadow map with PCF,\n"
        "ACES tone mapping. Software renderer (File > Render PNG) produces the identical look as the CLI/MCP render.",
        false);
}

static void togglePlay() {
    if (!g.v.loaded) return;
    g.v.playing = !g.v.playing;
    rebuildMenu();
    updateStatus(true);
    g.dirty = true;
}

static void restartAnim() {
    if (!g.v.loaded) return;
    setActiveTime(0.0);
    g.v.playing = true;
    rebuildMenu();
    updateStatus(true);
    g.dirty = true;
}

static void selectTimeline() {
    if (!g.v.loaded) return;
    g.v.mode = 0;
    g.v.playing = true;
    rebuildMenu();
    updateStatus(true);
    g.dirty = true;
}

static void selectClip(int idx) {
    if (!g.v.loaded || idx < 0 || idx >= (int)g.v.scene.anim.clips.size()) return;
    g.v.mode = idx + 1;
    g.v.clipTime = 0.0;
    g.v.playing = true;
    rebuildMenu();
    updateStatus(true);
    g.dirty = true;
}

static void reloadScene() {
    if (!g.v.loaded) return;
    std::string err;
    if (!reloadCurrentScene(err)) showMsg("Reload", err, true);
}

static void handleCommand(int id) {
    if (id >= ID_CLIP_BASE && id < ID_CLIP_BASE + 99) { selectClip(id - ID_CLIP_BASE); return; }
    switch (id) {
        case ID_FILE_OPEN: openFileDialog(); break;
        case ID_FILE_RELOAD: reloadScene(); break;
        case ID_FILE_RENDER_PNG: savePngInteractive(); break;
        case ID_FILE_EXPORT_GLB: exportGlbInteractive(); break;
        case ID_FILE_EXIT: g.running = false; if (g.hwnd) PostMessageW(g.hwnd, WM_CLOSE, 0, 0); break;
        case ID_VIEW_RESET: resetCamera(); break;
        case ID_VIEW_FIT: fitCameraNow(); break;
        case ID_VIEW_SHADOWS: g.shadowsOn = !g.shadowsOn; rebuildMenu(); g.dirty = true; break;
        case ID_VIEW_ENV: g.envOn = !g.envOn; rebuildMenu(); g.dirty = true; break;
        case ID_ANIM_PLAY: togglePlay(); break;
        case ID_ANIM_RESTART: restartAnim(); break;
        case ID_ANIM_TIMELINE: selectTimeline(); break;
        case ID_WORKS_CHOOSE: chooseWorksFolder(); break;
        case ID_WORKS_REFRESH: if (g.worksEnabled) { refreshWorks(); updateStatus(true); } break;
        case ID_WORKS_SAVE: {
            if (!g.worksEnabled) { showMsg("Работы", "Папка работ не выбрана. Меню «Работы» → «Выбрать папку работ…».", true); break; }
            if (!g.v.loaded) { showMsg("Работы", "Нет открытой сцены.", true); break; }
            WorkInfo info;
            bool updated = false;
            std::string err;
            if (!saveCurrentWork(std::string(), std::string(), std::string(), true, true, info, updated, err)) { showMsg("Сохранить как работу", err, true); break; }
            showMsg("Работа сохранена", std::string(updated ? "Обновлена работа «" : "Сохранена работа «") + info.title + "»\n\nФайл: " + info.file + "\nСсылка MCP: " + worksUri(info.id) + "\n\nВкладка с превью добавлена сверху окна.", false);
            break;
        }
        case ID_WORKS_FOLDER:
            if (g.worksEnabled && !g.worksDir.empty()) {
                std::wstring d = toWide(g.worksDir);
                ShellExecuteW(g.hwnd, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            break;
        case ID_WORKS_MCP_CONFIG: {
            if (!g.worksEnabled || g.worksDir.empty()) { showMsg("MCP-конфиг", "Папка работ не выбрана.", true); break; }
            std::string cfgPath, cfgErr;
            if (!worksWriteMcpConfig(g.worksDir, cfgPath, cfgErr)) { showMsg("MCP-конфиг", cfgErr, true); break; }
            showMsg("MCP-конфиг [OK]", "Универсальный MCP-конфиг записан:\n" + cfgPath +
                "\n\nОдин файл для всех клиентов: блок \"mcpServers\" — mcp-client.exe, Claude Desktop, Cursor;\n"
                "блок \"mcp\" — OpenCode. Сервер: sceneforge-mcp.exe --root <проект> --works <папка работ>.\n\n"
                "Проверка: mcp-client --config \"" + cfgPath + "\" --tools sceneforge", false);
            break;
        }
        case ID_WORKS_RESET: resetWorksFolder(true); break;
        case ID_HELP_CONTROLS: showControls(); break;
        case ID_HELP_ABOUT: showAbout(); break;
        default: break;
    }
}

static bool handleKey(WPARAM vk) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl && vk == 'O') { openFileDialog(); return true; }
    if (ctrl && vk == 'S') { savePngInteractive(); return true; }
    if (ctrl && vk == 'E') { exportGlbInteractive(); return true; }
    if (vk == VK_ESCAPE) { g.running = false; if (g.hwnd) PostMessageW(g.hwnd, WM_CLOSE, 0, 0); return true; }
    if (vk == VK_F1) { showControls(); return true; }
    if (vk == VK_F5) { reloadScene(); return true; }
    if (vk == VK_F6) { if (g.worksEnabled) { refreshWorks(); updateStatus(true); } return true; }
    if (vk == VK_SPACE) { togglePlay(); return true; }
    if (vk == 'R') { restartAnim(); return true; }
    if (vk == VK_HOME) { resetCamera(); return true; }
    if (vk == 'F') { fitCameraNow(); return true; }
    if (vk >= '0' && vk <= '9') {
        if (vk == '0') selectTimeline();
        else {
            int idx = (int)(vk - '1');
            if (g.v.loaded && idx < (int)g.v.scene.anim.clips.size()) selectClip(idx);
        }
        return true;
    }
    return false;
}

static void layoutChildren() {
    if (!g.hwnd) return;
    RECT rc{};
    GetClientRect(g.hwnd, &rc);
    int w = std::max(1, (int)(rc.right - rc.left));
    int h = std::max(1, (int)(rc.bottom - rc.top));
    int ch = std::max(1, h - kStatusH);
    int barH = (g.worksBar && g.worksBarH > 0) ? std::min(g.worksBarH, ch - 1) : 0;
    int canvasH = std::max(1, ch - barH);
    if (g.worksBar) MoveWindow(g.worksBar, 0, 0, w, barH, TRUE);
    if (g.canvas) MoveWindow(g.canvas, 0, barH, w, canvasH, TRUE);
    if (g.status) MoveWindow(g.status, 0, ch, w, kStatusH, TRUE);
    g.winW = w; g.winH = h;
    g.canvasW = std::max(1, w);
    g.canvasH = canvasH;
    g.dirty = true;
}

static LRESULT CALLBACK canvasProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            g.canvasW = std::max(1, (int)LOWORD(lp));
            g.canvasH = std::max(1, (int)HIWORD(lp));
            g.dirty = true;
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            (void)hdc;
            EndPaint(hwnd, &ps);
            g.dirty = true;
            return 0;
        }
        case WM_KEYDOWN:
            if (handleKey(wp)) return 0;
            break;
        case WM_LBUTTONDOWN:
            g.lmb = true; g.lastMouseX = (short)LOWORD(lp); g.lastMouseY = (short)HIWORD(lp); SetCapture(hwnd); SetFocus(hwnd); return 0;
        case WM_LBUTTONUP:
            g.lmb = false; if (!g.rmb) ReleaseCapture(); return 0;
        case WM_RBUTTONDOWN:
            g.rmb = true; g.lastMouseX = (short)LOWORD(lp); g.lastMouseY = (short)HIWORD(lp); SetCapture(hwnd); return 0;
        case WM_RBUTTONUP:
            g.rmb = false; if (!g.lmb) ReleaseCapture(); return 0;
        case WM_LBUTTONDBLCLK:
            resetCamera();
            return 0;
        case WM_CAPTURECHANGED:
            g.lmb = g.rmb = false;
            return 0;
        case WM_MOUSEMOVE: {
            int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            int dx = x - g.lastMouseX, dy = y - g.lastMouseY;
            g.lastMouseX = x; g.lastMouseY = y;
            if (!g.v.loaded) return 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (g.lmb && !shift && !g.rmb) {
                g.cam.yaw -= dx * 0.008f;
                g.cam.pitch = clampf(g.cam.pitch + dy * 0.008f, -1.5f, 1.5f);
                g.dirty = true;
            } else if (g.rmb || (g.lmb && shift)) {
                Vec3 dir = camDir(g.cam);
                Vec3 fwd = dir * -1.0f;
                Vec3 right = normalize(cross(fwd, Vec3{0, 1, 0}));
                Vec3 up = normalize(cross(right, fwd));
                float scale = g.cam.dist * 0.0016f;
                g.cam.target += right * (-dx * scale) + up * (dy * scale);
                g.dirty = true;
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            short delta = GET_WHEEL_DELTA_WPARAM(wp);
            float f = std::pow(0.88f, (float)delta / 120.0f);
            g.cam.dist = clampf(g.cam.dist * f, 0.02f, 100000.0f);
            g.dirty = true;
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK mainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            layoutChildren();
            return 0;
        case WM_COMMAND:
            handleCommand(LOWORD(wp));
            return 0;
        case WM_KEYDOWN:
            if (handleKey(wp)) return 0;
            break;
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, GetSysColor(COLOR_BTNFACE));
            SetTextColor(hdc, GetSysColor(COLOR_BTNTEXT));
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        case WM_DROPFILES: {
            HDROP hd = (HDROP)wp;
            wchar_t path[4096];
            if (DragQueryFileW(hd, 0, path, 4095)) {
                std::string err;
                if (!openSceneFile(fromWide(path), err)) showMsg("Open scene", err, true);
            }
            DragFinish(hd);
            return 0;
        }
        case WM_CLOSE:
            g.running = false;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
#include <deque>
#include <iostream>
#include <cctype>

// ---------- live MCP control (extra tools provided by the GUI host) ----------

static Json guiText(const std::string& text, bool isError = false) {
    Json res = Json::object();
    Json content = Json::array();
    Json c = Json::object();
    c.set("type", "text");
    c.set("text", text);
    content.push(c);
    res.set("content", content);
    if (isError) res.set("isError", true);
    return res;
}

static Json guiImage(const std::string& text, const std::string& png) {
    Json res = Json::object();
    Json content = Json::array();
    Json t = Json::object();
    t.set("type", "text");
    t.set("text", text);
    content.push(t);
    Json im = Json::object();
    im.set("type", "image");
    im.set("data", base64Encode((const uint8_t*)png.data(), png.size()));
    im.set("mimeType", "image/png");
    content.push(im);
    res.set("content", content);
    return res;
}

static Json vec3Json(const Vec3& v) {
    Json a = Json::array();
    a.push(v.x); a.push(v.y); a.push(v.z);
    return a;
}

static std::string modeSummary() {
    int ci = currentClipIndex();
    if (ci >= 0) return "clip '" + g.v.scene.anim.clips[ci].name + "'";
    return "timeline";
}

static Json guiStateJson() {
    Json st = Json::object();
    st.set("open", g.v.loaded);
    if (g.v.loaded) {
        ViewScene& vs = g.v;
        int lights = 0;
        for (const auto& nd : vs.scene.nodes) if (nd.lightType != LightType::None) lights++;
        st.set("scene", vs.scene.name);
        st.set("label", vs.label);
        st.set("path", vs.path);
        st.set("nodes", (int)vs.scene.nodes.size());
        st.set("lights", lights);
        Json clips = Json::array();
        for (const Clip& cl : vs.scene.anim.clips) {
            Json c = Json::object();
            c.set("name", cl.name);
            c.set("duration", (double)cl.duration);
            c.set("tracks", (int)cl.tracks.size());
            clips.push(c);
        }
        st.set("clips", clips);
        int ci = currentClipIndex();
        st.set("mode", ci >= 0 ? "clip" : "timeline");
        if (ci >= 0) st.set("clip", vs.scene.anim.clips[ci].name); else st.set("clip", Json(nullptr));
        st.set("time", activeTime());
        st.set("duration", activeDuration());
        st.set("timelineTime", vs.time);
        st.set("clipTime", vs.clipTime);
        st.set("playing", vs.playing);
        st.set("speed", (double)vs.speed);
        st.set("shadows", g.shadowsOn);
        st.set("environment", g.envOn);
        Json cam = Json::object();
        cam.set("yaw", (double)(g.cam.yaw / DEG2RAD));
        cam.set("pitch", (double)(g.cam.pitch / DEG2RAD));
        cam.set("dist", (double)g.cam.dist);
        cam.set("fov", (double)g.cam.fov);
        cam.set("target", vec3Json(g.cam.target));
        cam.set("position", vec3Json(camEye(g.cam)));
        st.set("camera", cam);
    }
    st.set("work", (g.v.loaded && !g.v.workId.empty()) ? Json(g.v.workId) : Json(nullptr));
    st.set("worksEnabled", g.worksEnabled);
    st.set("worksViewOnly", g.worksViewOnly);
    st.set("worksDir", g.worksDir);
    st.set("mcpConfig", (g.worksEnabled && !g.worksDir.empty()) ? worksFindMcpConfig(g.worksDir) : std::string());
    Json canvas = Json::object();
    canvas.set("width", g.canvasW);
    canvas.set("height", g.canvasH);
    st.set("canvas", canvas);
    st.set("fps", (double)g.fps);
    st.set("window", (g.hwnd && IsWindowVisible(g.hwnd)) ? (IsIconic(g.hwnd) ? "minimized" : "visible") : "hidden");
    return st;
}

static bool applyClipSpec(const Json& cj, std::string& err) {
    ViewScene& vs = g.v;
    const auto& clips = vs.scene.anim.clips;
    if (cj.isNumber()) {
        int idx = (int)cj.num;
        if (idx < 0 || idx >= (int)clips.size()) { err = "clip index out of range (0.." + std::to_string((int)clips.size() - 1) + ")"; return false; }
        vs.mode = idx + 1; vs.clipTime = 0.0; vs.playing = true;
        return true;
    }
    if (!cj.isString()) { err = "'clip' must be a clip name, a 0-based index, or \"timeline\""; return false; }
    std::string s = cj.str;
    std::string low = s;
    for (char& ch : low) ch = (char)tolower((unsigned char)ch);
    if (low == "timeline" || low == "auto" || low == "autoplay" || low.empty()) { vs.mode = 0; vs.playing = true; return true; }
    for (size_t i = 0; i < clips.size(); i++) {
        if (clips[i].name == s) { vs.mode = (int)i + 1; vs.clipTime = 0.0; vs.playing = true; return true; }
    }
    char* endp = nullptr;
    long v = std::strtol(s.c_str(), &endp, 10);
    if (endp && *endp == 0 && v >= 0 && v < (long)clips.size()) { vs.mode = (int)v + 1; vs.clipTime = 0.0; vs.playing = true; return true; }
    std::string names;
    for (const Clip& cl : clips) names += (names.empty() ? "" : ", ") + cl.name;
    err = "unknown clip '" + s + "' (available: " + (names.empty() ? "none" : names) + "; or \"timeline\")";
    return false;
}

static Json guiToolOpen(const Json& args) {
    std::string err;
    if (!openSceneArg(args, err)) return guiText(err, true);
    ViewScene& vs = g.v;
    std::string warn;
    if (const Json* cj = args.get("clip")) {
        std::string e;
        if (!applyClipSpec(*cj, e)) warn = e;
    }
    if (const Json* tj = args.get("time")) {
        if (tj->isNumber()) setActiveTime(std::max(0.0, tj->num));
    }
    bool playing = true;
    if (const Json* pj = args.get("playing")) if (pj->isBool()) playing = pj->b;
    vs.playing = playing;
    rebuildMenu();
    updateStatus(true);
    g.dirty = true;
    Json st = guiStateJson();
    if (!warn.empty()) st.set("warning", warn);
    return guiText(st.dump(2));
}

static Json guiToolControl(const Json& args) {
    if (!g.v.loaded) return guiText("no scene is open in the GUI window (use sceneforge_gui_open first)", true);
    ViewScene& vs = g.v;
    std::string warn;
    if (const Json* rj = args.get("reload")) {
        if (rj->isBool() && rj->b) {
            if (vs.workId.empty() && vs.path.empty()) warn += "reload skipped: scene was opened from memory, not from a file\n";
            else {
                std::string e;
                if (!reloadCurrentScene(e)) return guiText("reload failed: " + e, true);
            }
        }
    }
    if (const Json* cj = args.get("clip")) {
        std::string e;
        if (!applyClipSpec(*cj, e)) warn += e + "\n";
    }
    if (const Json* aj = args.get("action")) {
        if (!aj->isString()) warn += "'action' must be a string (play|pause|toggle|restart|step|timeline)\n";
        else {
            const std::string& a = aj->str;
            if (a == "play") vs.playing = true;
            else if (a == "pause") vs.playing = false;
            else if (a == "toggle") vs.playing = !vs.playing;
            else if (a == "restart") { setActiveTime(0.0); vs.playing = true; }
            else if (a == "timeline") { vs.mode = 0; vs.playing = true; }
            else if (a == "step") {
                double step = 1.0 / 30.0;
                if (const Json* sj = args.get("step")) if (sj->isNumber()) step = sj->num;
                vs.playing = false;
                setActiveTime(std::max(0.0, activeTime() + step));
            } else warn += "unknown action '" + a + "' (play|pause|toggle|restart|step|timeline)\n";
        }
    }
    // 'time' is applied AFTER 'clip'/'action' so { action: "timeline", time: 2 } sets timeline time, and
    // { clip: "reload", time: 1.2 } sets clip-local time.
    if (const Json* tj = args.get("time")) {
        if (tj->isNumber()) setActiveTime(std::max(0.0, tj->num));
        else warn += "'time' must be a number\n";
    }
    if (const Json* pj = args.get("playing")) { if (pj->isBool()) vs.playing = pj->b; else warn += "'playing' must be a boolean\n"; }
    if (const Json* sj = args.get("speed")) { if (sj->isNumber()) vs.speed = clampf((float)sj->num, 0.05f, 16.0f); else warn += "'speed' must be a number\n"; }
    if (const Json* sj = args.get("shadows")) { if (sj->isBool()) g.shadowsOn = sj->b; }
    if (const Json* ej = args.get("environment")) { if (ej->isBool()) g.envOn = ej->b; }
    if (const Json* camJ = args.get("camera")) {
        if (!camJ->isObject()) warn += "'camera' must be an object\n";
        else {
            OrbitCam& c = g.cam;
            auto rdVec = [](const Json* v, Vec3& o) -> bool {
                if (!v || !v->isArray() || v->arr.size() != 3) return false;
                for (int k = 0; k < 3; k++) if (!v->arr[k].isNumber()) return false;
                o = {(float)v->arr[0].num, (float)v->arr[1].num, (float)v->arr[2].num};
                return true;
            };
            bool fit = false;
            if (const Json* fj = camJ->get("fit")) if (fj->isBool()) fit = fj->b;
            if (fit) {
                fitCameraNow();
            } else {
                if (const Json* tj = camJ->get("target")) { Vec3 t; if (rdVec(tj, t)) c.target = t; else warn += "camera.target must be [x,y,z]\n"; }
                if (const Json* pj = camJ->get("position")) {
                    Vec3 p;
                    if (rdVec(pj, p)) {
                        Vec3 off = p - c.target;
                        float d = length(off);
                        if (d > 1e-6f) {
                            c.yaw = std::atan2(off.x, off.z);
                            c.pitch = clampf(std::asin(clampf(off.y / d, -1.0f, 1.0f)), -1.5f, 1.5f);
                            c.dist = d;
                        } else warn += "camera.position coincides with camera.target\n";
                    } else warn += "camera.position must be [x,y,z]\n";
                }
                if (const Json* yj = camJ->get("yaw")) { if (yj->isNumber()) c.yaw = (float)yj->num * DEG2RAD; else warn += "camera.yaw must be a number (degrees)\n"; }
                if (const Json* pj = camJ->get("pitch")) { if (pj->isNumber()) c.pitch = clampf((float)pj->num * DEG2RAD, -1.5f, 1.5f); else warn += "camera.pitch must be a number (degrees)\n"; }
                if (const Json* dj = camJ->get("dist")) { if (dj->isNumber()) c.dist = clampf((float)dj->num, 0.02f, 100000.0f); else warn += "camera.dist must be a number\n"; }
                if (const Json* fj = camJ->get("fov")) { if (fj->isNumber()) c.fov = clampf((float)fj->num, 5.0f, 120.0f); else warn += "camera.fov must be a number\n"; }
            }
        }
    }
    rebuildMenu();
    updateStatus(true);
    g.dirty = true;
    Json st = guiStateJson();
    if (!warn.empty()) st.set("warning", warn);
    return guiText(st.dump(2));
}

static Json guiToolScreenshot(const Json& args) {
    if (!g.v.loaded) return guiText("no scene is open in the GUI window", true);
    drawSceneGL();
    std::string png;
    if (!captureCanvasPng(png) || png.empty()) return guiText("screenshot failed: glReadPixels/PNG encode error", true);
    g.dirty = true;
    std::string text = sfmt("Screenshot of the live GUI window: '%s' (%s, t=%.3fs), %dx%d.", g.v.label.c_str(), modeSummary().c_str(), activeTime(), g.canvasW, g.canvasH);
    if (const Json* oj = args.get("out")) {
        if (oj->isString() && !oj->str.empty()) {
            std::filesystem::path p = std::filesystem::u8path(oj->str);
            std::string full = p.is_absolute() ? oj->str : (std::filesystem::path(g.root) / p).string();
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(full).parent_path(), ec);
            if (writeFileBytes(full, png.data(), png.size())) text += "\nSaved PNG: " + full;
            else text += "\nWARNING: cannot write '" + full + "'";
        }
    }
    return guiImage(text, png);
}

static Json guiToolRender(const Json& args) {
    if (!g.v.loaded) return guiText("no scene is open in the GUI window", true);
    const RenderSettings& rs = g.v.scene.render;
    double scale = std::min(1.0, 1024.0 / (double)std::max(1, std::max(rs.width, rs.height)));
    int w = std::max(64, (int)std::lround(rs.width * scale));
    int h = std::max(64, (int)std::lround(rs.height * scale));
    if (const Json* v = args.get("width")) if (v->isNumber()) w = (int)clampf((float)v->num, 64.0f, 2048.0f);
    if (const Json* v = args.get("height")) if (v->isNumber()) h = (int)clampf((float)v->num, 64.0f, 2048.0f);
    int ssaa = std::max(1, std::min(4, rs.ssaa));
    if (const Json* v = args.get("ssaa")) if (v->isNumber()) ssaa = (int)clampf((float)v->num, 1.0f, 4.0f);
    HCURSOR oldCur = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    Image img = renderCurrentSoftware(w, h, ssaa);
    SetCursor(oldCur);
    std::string png = encodePng(img.width, img.height, 3, img.rgb.data());
    if (png.empty()) return guiText("render failed: PNG encode error", true);
    std::string text = sfmt("Software render of the GUI scene: '%s' (%s, t=%.3fs), %dx%d (ssaa=%d), camera pos=(%.4g,%.4g,%.4g) target=(%.4g,%.4g,%.4g) fov=%.1f.",
                            g.v.label.c_str(), modeSummary().c_str(), activeTime(), img.width, img.height, ssaa,
                            camEye(g.cam).x, camEye(g.cam).y, camEye(g.cam).z, g.cam.target.x, g.cam.target.y, g.cam.target.z, g.cam.fov);
    if (const Json* oj = args.get("out")) {
        if (oj->isString() && !oj->str.empty()) {
            std::filesystem::path p = std::filesystem::u8path(oj->str);
            std::string full = p.is_absolute() ? oj->str : (std::filesystem::path(g.root) / p).string();
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(full).parent_path(), ec);
            if (writeFileBytes(full, png.data(), png.size())) text += "\nSaved PNG: " + full;
            else return guiText("cannot write output file '" + full + "'", true);
        }
    }
    return guiImage(text, png);
}

static Json worksStateJson() {
    Json st = Json::object();
    st.set("enabled", g.worksEnabled);
    st.set("viewOnly", g.worksViewOnly);
    st.set("worksDir", g.worksDir);
    st.set("settings", g.settingsPath);
    st.set("mcpConfig", (g.worksEnabled && !g.worksDir.empty()) ? worksFindMcpConfig(g.worksDir) : std::string());
    st.set("count", (int)g.works.size());
    st.set("active", g.v.workId.empty() ? Json(nullptr) : Json(g.v.workId));
    Json arr = Json::array();
    for (size_t i = 0; i < g.works.size(); i++) {
        const WorkInfo& w = g.works[i];
        Json j = Json::object();
        j.set("id", w.id);
        j.set("title", w.title);
        j.set("kind", w.kind);
        j.set("source", w.source);
        j.set("uri", worksUri(w.id));
        j.set("file", w.file);
        j.set("nodes", w.nodes);
        j.set("clips", w.clips);
        j.set("duration", w.duration);
        j.set("updated", w.updated);
        j.set("open", !g.v.workId.empty() && worksLower(w.id) == worksLower(g.v.workId));
        j.set("hasPreview", (int)i < (int)g.workThumbW.size() && g.workThumbW[i] > 0);
        arr.push(j);
    }
    st.set("works", arr);
    return st;
}

static Json guiToolWorks(const Json& args) {
    std::string action = "list";
    if (const Json* a = args.get("action")) {
        if (a->isString()) action = a->str;
        else return guiText("'action' must be a string (list|refresh|open|delete|save|reset)", true);
    }
    if (action == "list" || action == "refresh") {
        if (action == "refresh" && g.worksEnabled) refreshWorks();
        return guiText(worksStateJson().dump(2));
    }
    if (action == "reset") {
        std::string prevDir = g.worksDir;
        std::vector<std::string> removed;
        std::string err;
        resetWorksState(removed, err);
        Json ws = worksStateJson();
        ws.set("reset", true);
        ws.set("previousWorksDir", prevDir);
        Json rm = Json::array();
        for (const auto& r : removed) rm.push(r);
        ws.set("removedMcpConfigs", rm);
        if (!err.empty()) ws.set("warning", err);
        return guiText(ws.dump(2));
    }
    std::string ref;
    if (const Json* w = args.get("work")) if (w->isString()) ref = w->str;
    if (ref.empty()) if (const Json* w = args.get("id")) if (w->isString()) ref = w->str;
    if (action == "open") {
        if (ref.empty()) return guiText("missing 'work' (work id, title, or file name)", true);
        std::string err;
        if (!openWorkRef(ref, err)) return guiText(err, true);
        Json st = guiStateJson();
        Json ws = worksStateJson();
        st.set("works", ws.get("works") ? *ws.get("works") : Json::array());
        return guiText(st.dump(2));
    }
    if (action == "delete") {
        if (ref.empty()) return guiText("missing 'work' (work id, title, or file name)", true);
        if (!g.worksEnabled || g.worksDir.empty()) return guiText("works folder is not selected", true);
        refreshWorks();
        std::string low = worksLower(ref);
        int idx = -1;
        for (size_t i = 0; i < g.works.size(); i++) {
            std::string fn = std::filesystem::u8path(g.works[i].file).filename().u8string();
            if (worksLower(g.works[i].id) == low || worksLower(g.works[i].title) == low || worksLower(fn) == low) { idx = (int)i; break; }
        }
        if (idx < 0) return guiText("work not found: '" + ref + "'", true);
        std::string id = g.works[idx].id, title = g.works[idx].title, file = g.works[idx].file;
        std::string err;
        if (!worksDelete(file, err)) return guiText(err, true);
        if (worksLower(g.v.workId) == worksLower(id)) g.v.workId.clear();
        refreshWorks();
        updateTitle();
        updateStatus(true);
        Json ws = worksStateJson();
        ws.set("deleted", id);
        ws.set("deletedTitle", title);
        ws.set("deletedFile", file);
        return guiText(ws.dump(2));
    }
    if (action == "save") {
        if (!g.worksEnabled || g.worksDir.empty()) return guiText("works folder is not selected (use --works <dir> or choose it in the GUI)", true);
        std::string title, id, kind;
        if (const Json* v = args.get("title")) if (v->isString()) title = v->str;
        if (const Json* v = args.get("id")) if (v->isString()) id = v->str;
        if (const Json* v = args.get("kind")) if (v->isString()) kind = v->str;
        bool overwrite = true, preview = true;
        if (const Json* v = args.get("overwrite")) if (v->isBool()) overwrite = v->b;
        if (const Json* v = args.get("preview")) if (v->isBool()) preview = v->b;
        WorkInfo info;
        bool updated = false;
        std::string err;
        if (!saveCurrentWork(title, id, kind, overwrite, preview, info, updated, err)) return guiText(err, true);
        Json ws = worksStateJson();
        ws.set("saved", info.id);
        ws.set("savedTitle", info.title);
        ws.set("savedFile", info.file);
        ws.set("updated", updated);
        return guiText(ws.dump(2));
    }
    return guiText("unknown action '" + action + "' (list|refresh|open|delete|save|reset)", true);
}

static Json guiListTools(void*) {
    Json arr = Json::array();
    auto add = [&](const char* name, const char* desc, const char* schema) {
        Json t = Json::object();
        t.set("name", name);
        t.set("description", desc);
        Json s;
        JsonError je;
        if (parseJson(schema, s, je)) t.set("inputSchema", s);
        else t.set("inputSchema", Json::object());
        arr.push(t);
    };
    add("sceneforge_gui_open",
        "Open a scene in the live SceneForge GUI window (the human sees it immediately). 'scene' may be a JSON object, a JSON string, or a path to a .json file (relative to the MCP root). Optional: clip (name to play), time (seconds), playing (bool). Returns the window state JSON.",
        R"JSON({"type":"object","required":["scene"],"properties":{"scene":{"description":"Scene as a JSON object, JSON string, or path to a .json file (relative to the MCP root)"},"clip":{"type":"string","description":"Clip name to play immediately (default: timeline / autoplay)"},"time":{"type":"number","description":"Start time in seconds"},"playing":{"type":"boolean","description":"Start playing (default true)"}}})JSON");
    add("sceneforge_gui_control",
        "Control the live GUI window: play/pause/toggle/restart/step/timeline, set time, switch clip, playback speed, orbit camera (yaw/pitch in degrees, dist, target, position, fov, fit), toggle shadows/environment, reload from disk. Returns the window state JSON.",
        R"JSON({"type":"object","properties":{"action":{"type":"string","enum":["play","pause","toggle","restart","step","timeline"],"description":"Playback action"},"step":{"type":"number","description":"Seconds to advance for action=step (default 0.0333)"},"time":{"type":"number","description":"Set current animation time in seconds (timeline time, or clip-local time in clip mode). Applied AFTER clip/action, so {action:'timeline', time:2} sets timeline time"},"playing":{"type":"boolean","description":"Explicit play/pause state"},"clip":{"description":"Switch clip: clip name, 0-based index, or \"timeline\"/\"auto\" for timeline mode"},"speed":{"type":"number","description":"Playback speed multiplier (1 = normal, 0.05..16)"},"shadows":{"type":"boolean","description":"Enable/disable shadows"},"environment":{"type":"boolean","description":"Enable/disable studio environment reflections"},"camera":{"type":"object","description":"Orbit camera: yaw/pitch in DEGREES, dist, target [x,y,z], position [x,y,z] (eye; keeps target), fov, or fit:true to reframe the scene","properties":{"yaw":{"type":"number"},"pitch":{"type":"number"},"dist":{"type":"number"},"target":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3},"position":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3},"fov":{"type":"number"},"fit":{"type":"boolean"}}},"reload":{"type":"boolean","description":"Reload the scene from its file"}}})JSON");
    add("sceneforge_gui_state",
        "Return the current live GUI window state as JSON: open scene, clips, mode (timeline/clip), time, duration, playing, speed, camera (yaw/pitch degrees, dist, target, position, fov), shadows/environment toggles, canvas size, fps.",
        R"JSON({"type":"object","properties":{}})JSON");
    add("sceneforge_gui_screenshot",
        "Capture what is currently shown in the live GUI window (OpenGL framebuffer) as a PNG image. Optional 'out' saves the PNG file relative to the MCP root. Returns text + image content.",
        R"JSON({"type":"object","properties":{"out":{"type":"string","description":"Optional PNG output path (relative to the MCP root)"}}})JSON");
    add("sceneforge_gui_render",
        "High-quality software render (identical to sceneforge_render) of the scene currently open in the GUI, using the GUI's current camera, animation mode/time and toggles. Optional: width, height, ssaa, out (PNG path relative to the MCP root). Returns text + image content.",
        R"JSON({"type":"object","properties":{"width":{"type":"integer","description":"Output width 64..2048"},"height":{"type":"integer","description":"Output height 64..2048"},"ssaa":{"type":"integer","description":"Supersampling 1..4 (default: scene setting)"},"out":{"type":"string","description":"Optional PNG output path (relative to the MCP root)"}}})JSON");
    add("sceneforge_gui_works",
        "AI works tabs of the live GUI window. Actions: 'list'/'refresh' (return worksDir, mcpConfig, enabled, viewOnly, count, active and works[]), 'open' (load a saved work by id/title/file into the 3D viewer; its tab becomes active; returns GUI state + works), 'delete' (delete the work: removes its <id>.sfwork.json file and its tab), 'save' (save the scene currently open in the GUI as a work in the works folder: optional title, id, kind, overwrite, preview), 'reset' (same as the GUI 'Сбросить' button: forget the selected works folder, delete the generated universal MCP config sceneforge-mcp.json from it, return to view-only mode; work files are not deleted).",
        R"JSON({"type":"object","properties":{"action":{"type":"string","enum":["list","refresh","open","delete","save","reset"],"description":"Action (default list)"},"work":{"type":"string","description":"Work id, title or file name (for open/delete)"},"title":{"type":"string","description":"Display name (for save; default scene.name)"},"id":{"type":"string","description":"Explicit work id (for save)"},"kind":{"type":"string","enum":["scene","animation","auto"],"description":"Work kind (for save)"},"overwrite":{"type":"boolean","description":"Overwrite an existing work with the same id (default true)"},"preview":{"type":"boolean","description":"Render and embed a preview thumbnail (default true)"}}})JSON");
    return arr;
}

static Json guiCallTool(void*, const std::string& name, const Json& args, bool& handled) {
    handled = true;
    if (name == "sceneforge_gui_open") return guiToolOpen(args);
    if (name == "sceneforge_gui_control") return guiToolControl(args);
    if (name == "sceneforge_gui_state") return guiText(guiStateJson().dump(2));
    if (name == "sceneforge_gui_screenshot") return guiToolScreenshot(args);
    if (name == "sceneforge_gui_render") return guiToolRender(args);
    if (name == "sceneforge_gui_works") return guiToolWorks(args);
    handled = false;
    return Json();
}

// ---------- stdin reader thread for --mcp mode ----------

static CRITICAL_SECTION g_mcpCs;
static std::deque<std::string> g_mcpQueue;
static bool g_mcpEof = false;
static bool g_mcpCsInit = false;

static DWORD WINAPI mcpStdinThread(LPVOID) {
    std::string line;
    while (std::getline(std::cin, line)) {
        EnterCriticalSection(&g_mcpCs);
        g_mcpQueue.push_back(line);
        LeaveCriticalSection(&g_mcpCs);
    }
    EnterCriticalSection(&g_mcpCs);
    g_mcpEof = true;
    LeaveCriticalSection(&g_mcpCs);
    return 0;
}

static void drainMcp(McpHost& host) {
    for (;;) {
        std::string line;
        EnterCriticalSection(&g_mcpCs);
        if (g_mcpQueue.empty()) { LeaveCriticalSection(&g_mcpCs); break; }
        line = g_mcpQueue.front();
        g_mcpQueue.pop_front();
        LeaveCriticalSection(&g_mcpCs);
        std::string resp = mcpProcessLine(line, g.root, &host);
        if (resp.empty()) continue;
        resp += '\n';
        std::fwrite(resp.data(), 1, resp.size(), stdout);
        std::fflush(stdout);
    }
}

static bool mcpEofAndEmpty() {
    EnterCriticalSection(&g_mcpCs);
    bool r = g_mcpEof && g_mcpQueue.empty();
    LeaveCriticalSection(&g_mcpCs);
    return r;
}

// ---------- application entry ----------

static void advanceTime(double dt) {
    ViewScene& vs = g.v;
    double d = dt * (double)vs.speed;
    if (vs.mode > 0 && vs.mode <= (int)vs.scene.anim.clips.size()) {
        vs.clipTime += d;
        if (vs.clipTime > 3600.0) vs.clipTime = std::fmod(vs.clipTime, std::max(0.001, (double)vs.scene.anim.clips[vs.mode - 1].duration));
    } else {
        vs.time += d;
    }
}

static const char* kBuiltinScene = R"({"version":1,"name":"welcome","render":{"width":960,"height":640,"ssaa":2,"background":{"top":"#1b2438","bottom":"#07090f"}},"lights":[{"id":"key","type":"directional","direction":[-0.6,-1,-0.5],"color":"#fff4e0","intensity":2.6,"shadow":true},{"id":"rim","type":"directional","direction":[0.8,-0.4,0.6],"color":"#7fa8ff","intensity":1.2}],"nodes":[{"id":"ground","mesh":{"type":"plane","size":40},"material":{"color":"#2c3340","roughness":0.9}},{"id":"cube","position":[0,0.6,0],"rotation":[0,25,0],"mesh":{"type":"box","size":1.2},"material":{"color":"#ff7a2f","roughness":0.4}},{"id":"ball","position":[1.6,0.6,-0.6],"mesh":{"type":"sphere","radius":0.6},"material":{"color":"#c8ccd8","metallic":1.0,"roughness":0.25}}]})";

static std::string findDefaultScene() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path exeDir;
    wchar_t exeBuf[4096];
    DWORD n = GetModuleFileNameW(nullptr, exeBuf, 4095);
    if (n > 0) { exeBuf[n] = 0; exeDir = fs::path(exeBuf).parent_path(); }
    fs::path cwd = fs::current_path(ec);
    std::vector<fs::path> cands;
    if (!exeDir.empty()) {
        cands.push_back(exeDir / ".." / "examples" / "pistol.json");
        cands.push_back(exeDir / ".." / "examples" / "showcase.json");
        cands.push_back(exeDir / "examples" / "pistol.json");
        cands.push_back(exeDir / "examples" / "showcase.json");
        cands.push_back(exeDir / "pistol.json");
        cands.push_back(exeDir / "showcase.json");
    }
    cands.push_back(cwd / "examples" / "pistol.json");
    cands.push_back(cwd / "examples" / "showcase.json");
    for (const auto& c : cands) {
        if (fs::exists(c, ec) && fs::is_regular_file(c, ec)) return c.u8string();
    }
    return std::string();
}

int sf::runGui(const GuiOptions& opts) {
    g = GuiState();
    g.noDialogs = opts.noDialogs || !opts.shotPath.empty() || !opts.windowShotPath.empty();
    {
        std::error_code ec;
        g.root = opts.root.empty() ? std::filesystem::current_path(ec).string() : opts.root;
    }
    g.hinst = GetModuleHandleW(nullptr);
    // AI works: resolve the works folder, first-run picker / view-only fallback (interactive only)
    initWorksAtStartup(opts);
    g.winW = std::max(360, opts.width);
    g.winH = std::max(280, opts.height);
    g.canvasW = g.winW;
    g.canvasH = std::max(1, g.winH);

    WNDCLASSW wcWorks{};
    wcWorks.style = CS_HREDRAW | CS_VREDRAW;
    wcWorks.lpfnWndProc = worksProc;
    wcWorks.hInstance = g.hinst;
    wcWorks.hCursor = LoadCursor(nullptr, IDC_HAND);
    wcWorks.lpszClassName = kWorksBarClass;
    RegisterClassW(&wcWorks);

    WNDCLASSW wcMain{};
    wcMain.style = CS_HREDRAW | CS_VREDRAW;
    wcMain.lpfnWndProc = mainProc;
    wcMain.hInstance = g.hinst;
    wcMain.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcMain.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wcMain.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wcMain.lpszClassName = L"SceneForgeGuiMain";
    RegisterClassW(&wcMain);

    WNDCLASSW wcCanvas{};
    wcCanvas.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wcCanvas.lpfnWndProc = canvasProc;
    wcCanvas.hInstance = g.hinst;
    wcCanvas.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcCanvas.lpszClassName = L"SceneForgeGuiCanvas";
    RegisterClassW(&wcCanvas);

    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    int clientH = g.winH + kStatusH + g.worksBarH;  // --width/--height = 3D canvas size; works bar + status add height
    RECT rc{0, 0, g.winW, clientH};
    AdjustWindowRect(&rc, style, TRUE);
    HWND hwnd = CreateWindowExW(0, L"SceneForgeGuiMain", L"SceneForge", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, g.hinst, nullptr);
    if (!hwnd) { std::fprintf(stderr, "gui: failed to create main window\n"); return 1; }
    g.hwnd = hwnd;
    g.worksBar = CreateWindowExW(0, kWorksBarClass, L"", WS_CHILD | WS_VISIBLE, 0, 0, g.winW, std::max(1, g.worksBarH), hwnd, nullptr, g.hinst, nullptr);
    g.canvas = CreateWindowExW(0, L"SceneForgeGuiCanvas", L"", WS_CHILD | WS_VISIBLE, 0, 0, g.winW, g.winH, hwnd, nullptr, g.hinst, nullptr);
    g.status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE, 0, 0, 10, 10, hwnd, (HMENU)2001, g.hinst, nullptr);
    if (!g.worksBar || !g.canvas || !g.status) { std::fprintf(stderr, "gui: failed to create child windows\n"); return 1; }
    SendMessageW(g.status, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    DragAcceptFiles(hwnd, TRUE);

    // OpenGL 3.3 core context on the canvas
    g.canvasDC = GetDC(g.canvas);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = ChoosePixelFormat(g.canvasDC, &pfd);
    bool glFail = false;
    if (!pf || !SetPixelFormat(g.canvasDC, pf, &pfd)) { glFail = true; }
    HGLRC legacy = nullptr;
    if (!glFail) {
        legacy = wglCreateContext(g.canvasDC);
        if (!legacy || !wglMakeCurrent(g.canvasDC, legacy)) glFail = true;
    }
    if (!glFail) {
        PFN_wglCreateContextAttribsARB createAttribs = reinterpret_cast<PFN_wglCreateContextAttribsARB>(reinterpret_cast<void*>(wglGetProcAddress("wglCreateContextAttribsARB")));
        HGLRC ctx = nullptr;
        if (createAttribs) {
            int attribs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 3, WGL_CONTEXT_MINOR_VERSION_ARB, 3, WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
            ctx = createAttribs(g.canvasDC, nullptr, attribs);
            if (ctx) { wglMakeCurrent(g.canvasDC, nullptr); wglDeleteContext(legacy); legacy = nullptr; wglMakeCurrent(g.canvasDC, ctx); }
        }
        if (!ctx) ctx = legacy;
        g.glrc = ctx;
        bool ok = true;
        ok &= loadProc(g_gl.CreateShader, "glCreateShader");
        ok &= loadProc(g_gl.ShaderSource, "glShaderSource");
        ok &= loadProc(g_gl.CompileShader, "glCompileShader");
        ok &= loadProc(g_gl.GetShaderiv, "glGetShaderiv");
        ok &= loadProc(g_gl.GetShaderInfoLog, "glGetShaderInfoLog");
        ok &= loadProc(g_gl.CreateProgram, "glCreateProgram");
        ok &= loadProc(g_gl.AttachShader, "glAttachShader");
        ok &= loadProc(g_gl.LinkProgram, "glLinkProgram");
        ok &= loadProc(g_gl.GetProgramiv, "glGetProgramiv");
        ok &= loadProc(g_gl.GetProgramInfoLog, "glGetProgramInfoLog");
        ok &= loadProc(g_gl.UseProgram, "glUseProgram");
        ok &= loadProc(g_gl.GetUniformLocation, "glGetUniformLocation");
        ok &= loadProc(g_gl.UniformMatrix4fv, "glUniformMatrix4fv");
        ok &= loadProc(g_gl.Uniform3f, "glUniform3f");
        ok &= loadProc(g_gl.Uniform1f, "glUniform1f");
        ok &= loadProc(g_gl.Uniform1i, "glUniform1i");
        ok &= loadProc(g_gl.Uniform3fv, "glUniform3fv");
        ok &= loadProc(g_gl.Uniform1fv, "glUniform1fv");
        ok &= loadProc(g_gl.Uniform1iv, "glUniform1iv");
        ok &= loadProc(g_gl.GenVertexArrays, "glGenVertexArrays");
        ok &= loadProc(g_gl.BindVertexArray, "glBindVertexArray");
        ok &= loadProc(g_gl.GenBuffers, "glGenBuffers");
        ok &= loadProc(g_gl.BindBuffer, "glBindBuffer");
        ok &= loadProc(g_gl.BufferData, "glBufferData");
        ok &= loadProc(g_gl.VertexAttribPointer, "glVertexAttribPointer");
        ok &= loadProc(g_gl.EnableVertexAttribArray, "glEnableVertexAttribArray");
        ok &= loadProc(g_gl.ActiveTexture, "glActiveTexture");
        ok &= loadProc(g_gl.GenFramebuffers, "glGenFramebuffers");
        ok &= loadProc(g_gl.BindFramebuffer, "glBindFramebuffer");
        ok &= loadProc(g_gl.DeleteFramebuffers, "glDeleteFramebuffers");
        ok &= loadProc(g_gl.FramebufferTexture2D, "glFramebufferTexture2D");
        ok &= loadProc(g_gl.CheckFramebufferStatus, "glCheckFramebufferStatus");
        if (!ok) { std::fprintf(stderr, "gui: OpenGL 3.3 functions not available (old driver?)\n"); glFail = true; }
        else if (!initGL()) { std::fprintf(stderr, "gui: failed to initialise GL shaders/resources\n"); glFail = true; }
        else g.glReady = true;
    }
    if (glFail) {
        if (!g.noDialogs) MessageBoxW(hwnd, L"OpenGL 3.3 is not available on this system (or the driver is too old).\nUse sceneforge-mcp.exe / sceneforge.exe render for software rendering.", L"SceneForge", MB_OK | MB_ICONERROR);
        return 1;
    }
    PFN_wglSwapIntervalEXT swapInterval = reinterpret_cast<PFN_wglSwapIntervalEXT>(reinterpret_cast<void*>(wglGetProcAddress("wglSwapIntervalEXT")));
    if (swapInterval) swapInterval(1);

    // initial scene
    bool loadedOk = false;
    std::string err;
    bool explicitScene = false;
    bool autoMode = !opts.shotPath.empty() || !opts.windowShotPath.empty();
    if (opts.presetScene) {
        explicitScene = true;
        setScene(Scene(*opts.presetScene), std::string(), opts.presetScene->name);
        loadedOk = true;
    } else if (!opts.openWork.empty()) {
        explicitScene = true;
        loadedOk = openWorkRef(opts.openWork, err);
        if (!loadedOk) {
            std::fprintf(stderr, "gui: %s\n", err.c_str());
            if (autoMode) { DestroyWindow(hwnd); return 2; }
            showMsg("Открыть работу", err, true);
        }
    } else if (!opts.scenePath.empty()) {
        explicitScene = true;
        loadedOk = openSceneFile(opts.scenePath, err);
        if (!loadedOk) {
            std::fprintf(stderr, "gui: %s\n", err.c_str());
            if (autoMode) { DestroyWindow(hwnd); return 2; }
            showMsg("Open scene", err, true);
        }
    }
    if (!loadedOk && autoMode && explicitScene) { DestroyWindow(hwnd); return 2; }
    if (!loadedOk) {
        std::string def = findDefaultScene();
        if (!def.empty()) loadedOk = openSceneFile(def, err);
        if (!loadedOk) {
            Json j;
            JsonError je;
            if (parseJson(kBuiltinScene, j, je)) loadedOk = openSceneJson(j, g.root, err, "welcome");
        }
    }

    // startup animation options
    if (g.v.loaded) {
        if (!opts.clip.empty()) {
            int found = -1;
            for (size_t i = 0; i < g.v.scene.anim.clips.size(); i++) if (g.v.scene.anim.clips[i].name == opts.clip) found = (int)i;
            if (found >= 0) {
                g.v.mode = found + 1;
                g.v.clipTime = opts.timeSet ? opts.time : 0.0;
            } else {
                std::fprintf(stderr, "gui: unknown clip '%s' (available: ", opts.clip.c_str());
                for (const Clip& cl : g.v.scene.anim.clips) std::fprintf(stderr, " %s", cl.name.c_str());
                std::fprintf(stderr, ")\n");
                if (opts.timeSet) g.v.time = opts.time;
            }
        } else if (opts.timeSet) {
            g.v.time = opts.time;
        }
        g.v.playing = opts.shotPath.empty() ? !opts.pause : false;
    }
    rebuildMenu();
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    layoutChildren();
    rebuildMenu();
    updateStatus(true);

    // automated screenshot mode: draw once into the back buffer, save PNG, exit
    if (!opts.shotPath.empty()) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        layoutChildren();
        bool drew = g.v.loaded && drawSceneGL();
        std::string png;
        bool okShot = drew && captureCanvasPng(png) && !png.empty() && writeFileBytes(opts.shotPath, png.data(), png.size());
        if (!okShot) std::fprintf(stderr, "gui: failed to save screenshot '%s'\n", opts.shotPath.c_str());
        g.running = false;
        if (g.glrc) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(g.glrc); g.glrc = nullptr; }
        if (IsWindow(hwnd)) DestroyWindow(hwnd);
        return okShot ? 0 : 1;
    }

    // automated whole-window screenshot: works tabs + 3D canvas + status bar
    if (!opts.windowShotPath.empty()) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        layoutChildren();
        bool drew = g.v.loaded && drawSceneGL();
        std::vector<uint8_t> canvasRgb;
        if (drew) readCanvasRgb(canvasRgb);
        if (drew) SwapBuffers(g.canvasDC);
        std::string png;
        bool okShot = drew && captureClientPng(canvasRgb, png) && !png.empty() && writeFileBytes(opts.windowShotPath, png.data(), png.size());
        if (!okShot) std::fprintf(stderr, "gui: failed to save window screenshot '%s'\n", opts.windowShotPath.c_str());
        g.running = false;
        if (g.glrc) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(g.glrc); g.glrc = nullptr; }
        if (IsWindow(hwnd)) DestroyWindow(hwnd);
        return okShot ? 0 : 1;
    }

    // live MCP host
    McpHost host;
    host.user = nullptr;
    host.serverName = "sceneforge-gui";
    host.serverVersion = SF_VERSION;
    host.instructions =
        "SceneForge GUI: a live desktop window (OpenGL preview) that the human is looking at. "
        "You can drive this same window over MCP. Call sceneforge_gui_state to see what is open, "
        "sceneforge_gui_open to load a scene (JSON object, JSON string, or .json path) into the window, "
        "sceneforge_gui_control to play/pause, scrub time, switch clips, move the orbit camera or toggle shadows/environment, "
        "sceneforge_gui_screenshot to see exactly what the window currently shows (PNG), and "
        "sceneforge_gui_render for a high-quality software render of the current GUI view, and "
        "sceneforge_gui_works to list/open/delete/save/reset AI works shown as tabs above the 3D view. "
        "The authoring tools (sceneforge_docs/validate/render/..., sceneforge_save_work/list_works/load_work/view_work/delete_work) work here too. "
        "sceneforge_save_work and sceneforge_load_work return the saved preview PNG, and sceneforge_view_work renders any saved work "
        "(single moment, clip, or up to 12 frames) as PNG so you can look at what you made.";
    host.listTools = &guiListTools;
    host.callTool = &guiCallTool;
    host.worksChanged = &guiWorksChanged;
    if (opts.mcp) {
        _setmode(_fileno(stdin), _O_BINARY);
        _setmode(_fileno(stdout), _O_BINARY);
        InitializeCriticalSection(&g_mcpCs);
        g_mcpCsInit = true;
        g_mcpEof = false;
        CreateThread(nullptr, 0, mcpStdinThread, nullptr, 0, nullptr);
    }

    g.lastTick = (double)GetTickCount64();
    MSG msg;
    while (g.running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g.running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g.running) break;
        if (opts.mcp) {
            drainMcp(host);
            if (mcpEofAndEmpty()) {
                if (IsWindow(hwnd)) PostMessageW(hwnd, WM_CLOSE, 0, 0);
                else g.running = false;
                if (!g.running) break;
            }
        }
        double now = (double)GetTickCount64();
        double dt = std::min(0.1, std::max(0.0, (now - g.lastTick) / 1000.0));
        g.lastTick = now;
        if (dt > 0.0) g.fps = g.fps * 0.9 + (1.0 / std::max(dt, 0.001)) * 0.1;
        if (g.v.loaded && g.v.playing) {
            advanceTime(dt);
            g.dirty = true;
        }
        worksPollTick(now);  // pick up works saved/deleted by external MCP servers or CLI
        if (g.dirty && g.v.loaded && g.glReady) {
            drawSceneGL();
            if (!g.pendingShotPath.empty()) {
                std::string png;
                if (captureCanvasPng(png) && !png.empty()) writeFileBytes(g.pendingShotPath, png.data(), png.size());
                g.pendingShotPath.clear();
            }
            SwapBuffers(g.canvasDC);
        }
        updateStatus(false);
        Sleep(1);
    }
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    if (g.glrc) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(g.glrc); g.glrc = nullptr; }
    if (g.canvasDC && g.canvas) { ReleaseDC(g.canvas, g.canvasDC); g.canvasDC = nullptr; }
    return 0;
}

int sf::runViewer(const Scene& scene) {
    GuiOptions o;
    o.presetScene = &scene;
    o.noDialogs = false;
    return runGui(o);
}

#else
int sf::runGui(const GuiOptions&) { std::fprintf(stderr, "sceneforge-gui is only available on Windows\n"); return 1; }
int sf::runViewer(const Scene&) { std::fprintf(stderr, "viewer is only available on Windows\n"); return 1; }
#endif
