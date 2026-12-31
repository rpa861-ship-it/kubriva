// SceneForge — software 3D renderer: z-buffer rasterizer, PBR-lite shading, shadow maps, SSAA
#include "render.hpp"
#include "anim.hpp"
#include <cmath>
#include <cstring>
#include <functional>
#include <algorithm>

namespace sf {

namespace {

struct RLight {
    int type = 0;  // 0 = directional, 1 = point, 2 = spot
    Vec3 dir{0, -1, 0};       // travel direction (directional / spot)
    Vec3 pos{0, 0, 0};        // world position (point / spot)
    Vec3 radiance{0, 0, 0};   // color * intensity (linear)
    float range = 0.0f;
    float cosOuter = 0.0f;    // spot cone outer half-angle cosine
    float cosInner = 1.0f;    // spot cone inner (penumbra) half-angle cosine
    bool shadow = false;
    int shadowSlot = -1;      // index in Renderer::shadowMaps, -1 = no shadow map
};

static const int kMaxShadowLights = 4;
static const int kDirShadowSize = 1536;
static const int kSpotShadowSize = 1024;
static const int kPointShadowSize = 512;

struct ShadowMap {
    int lightIdx = -1;
    int kind = 0;   // 0 = directional (ortho 2D), 1 = spot (perspective 2D), 2 = point (cube 6 faces)
    int size = 0;   // face size
    std::vector<float> depth;  // NDC depth [0..1] stored; cube: 6 * size * size
    Mat4 vp;                   // directional / spot view-projection
    Mat4 faceVP[6];            // point cube face view-projections
    float nearZ = 0.05f, farZ = 100.0f;
    float texelWorld = 0.0f;   // directional only: world size of one texel
    float range = 1.0f;        // farZ - nearZ (used for depth bias scaling)
};

static const Vec3 kCubeFaceDir[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
static const Vec3 kCubeFaceUp[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};

// Convert stored NDC depth [0..1] of a perspective projection back to linear distance along the view axis.
inline float linearDepthFromNdc(float d01, float n, float f) {
    float zNdc = d01 * 2.0f - 1.0f;
    float den = (f + n) - zNdc * (f - n);
    if (std::fabs(den) < 1e-12f) return f;
    return 2.0f * f * n / den;
}

struct DrawItem {
    int node = -1;
    const Mesh* mesh = nullptr;
    Material mat;
    Mat4 world;
    Mat4 normalMat;
    Vec3 center;
    float eyeDist = 0.0f;
};

struct ClipVert {
    Vec4 clip;
    Vec3 wp;
    Vec3 n;
    Vec2 uv;
};

struct ScreenVert {
    float sx = 0, sy = 0, z = 0, iw = 0;
    Vec3 p, n;
    Vec2 uv;
};

inline float edgeFn(const ScreenVert& a, const ScreenVert& b, float px, float py) {
    return (b.sx - a.sx) * (py - a.sy) - (b.sy - a.sy) * (px - a.sx);
}

inline float aces(float x) {
    if (x < 0.0f) x = 0.0f;
    return (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
}

struct Renderer {
    const Scene& scene;
    int W = 0, H = 0;
    std::vector<float> color;  // W*H*3, sRGB [0..1]
    std::vector<float> zbuf;   // W*H, NDC z, +inf = empty
    std::vector<DrawItem> items;
    Vec3 eye{0, 0, 0};
    Vec3 sceneCenter{0, 0, 0};
    float sceneRadius = 1.0f;
    RLight lights[16];
    int nLights = 0;
    std::vector<ShadowMap> shadowMaps;
    Vec3 ambient{0, 0, 0};
    float exposure = 1.0f;
    float fovY = 45.0f;
    bool envEnabled = true;
    float envIntensity = 1.0f;

    explicit Renderer(const Scene& s) : scene(s) {}

    void project(const ClipVert& c, ScreenVert& s) const {
        float iw = 1.0f / c.clip.w;
        s.sx = (c.clip.x * iw * 0.5f + 0.5f) * (float)W;
        s.sy = (1.0f - (c.clip.y * iw * 0.5f + 0.5f)) * (float)H;
        s.z = c.clip.z * iw;
        s.iw = iw;
        s.p = c.wp * iw;
        s.n = c.n * iw;
        s.uv = {c.uv.x * iw, c.uv.y * iw};
    }

    static int clipNear(const ClipVert in[3], ClipVert out[4]) {
        auto dist = [](const ClipVert& v) { return v.clip.z + v.clip.w; };
        int n = 0;
        for (int i = 0; i < 3; i++) {
            const ClipVert& a = in[i];
            const ClipVert& b = in[(i + 1) % 3];
            float da = dist(a), db = dist(b);
            if (da >= 0.0f) out[n++] = a;
            if ((da >= 0.0f) != (db >= 0.0f)) {
                float t = da / (da - db);
                ClipVert c;
                c.clip = {lerpf(a.clip.x, b.clip.x, t), lerpf(a.clip.y, b.clip.y, t), lerpf(a.clip.z, b.clip.z, t), lerpf(a.clip.w, b.clip.w, t)};
                c.wp = lerp(a.wp, b.wp, t);
                c.n = lerp(a.n, b.n, t);
                c.uv = {lerpf(a.uv.x, b.uv.x, t), lerpf(a.uv.y, b.uv.y, t)};
                out[n++] = c;
            }
        }
        return n;
    }

    // ---------- shadow maps ----------
    // World-space bias for perspective/cube shadow maps (linear depth comparison).
    static float worldBias(float ndl, float tanT, float texel, float range) {
        return 0.0007f * range + std::min(0.025f * range, 2.5f * tanT * texel) + 0.0012f * range * (1.0f - ndl);
    }

    // Directional light: orthographic 2D map compared in NDC depth space (unchanged legacy path).
    float sampleShadowDirectional(const ShadowMap& sm, const Vec3& wp, const Vec3& N, const Vec3& L) const {
        Vec4 c = sm.vp * Vec4{wp.x, wp.y, wp.z, 1.0f};
        if (c.w <= 1e-8f) return 1.0f;
        float ndcX = c.x / c.w, ndcY = c.y / c.w, ndcZ = c.z / c.w;
        float u = ndcX * 0.5f + 0.5f;
        float v = ndcY * 0.5f + 0.5f;
        float z = ndcZ * 0.5f + 0.5f;
        if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f || z > 1.0f) return 1.0f;
        // slope-scaled depth bias: grazing surfaces change light-space depth quickly across a texel,
        // so they need a larger bias to avoid shadow acne (PCF samples 3x3 texels).
        float ndlRaw = dot(N, L);
        float ndl = std::max(0.08f, std::max(0.0f, ndlRaw));
        float tanT = std::sqrt(std::max(0.0f, 1.0f - ndl * ndl)) / ndl;
        float slopeBias = 2.5f * tanT * sm.texelWorld / std::max(1e-6f, sm.range);
        float bias = 0.0007f + std::min(0.025f, slopeBias) + 0.0012f * (1.0f - ndl);
        float zc = z - bias;
        int size = sm.size;
        float fx = u * (size - 1);
        float fy = (1.0f - v) * (size - 1);
        int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
        float lit = 0.0f;
        int cnt = 0;
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int sx = ix + dx, sy = iy + dy;
                if (sx < 0 || sy < 0 || sx >= size || sy >= size) { lit += 1.0f; cnt++; continue; }
                float d = sm.depth[(size_t)sy * size + sx];
                if (zc <= d) lit += 1.0f;
                cnt++;
            }
        }
        return cnt > 0 ? lit / (float)cnt : 1.0f;
    }

    // PCF 3x3 over a linear-depth perspective/cube face. `depthBase` points to the face's depth buffer.
    float sampleShadowLinear(const ShadowMap& sm, const float* depthBase, float u, float v, float viewDist,
                             float bias) const {
        int size = sm.size;
        float fx = u * (size - 1);
        float fy = (1.0f - v) * (size - 1);
        int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
        float lit = 0.0f;
        int cnt = 0;
        float zc = viewDist - bias;
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int sx = ix + dx, sy = iy + dy;
                if (sx < 0 || sy < 0 || sx >= size || sy >= size) { lit += 1.0f; cnt++; continue; }
                float d01 = depthBase[(size_t)sy * size + sx];
                float stored = linearDepthFromNdc(d01, sm.nearZ, sm.farZ);
                if (zc <= stored) lit += 1.0f;
                cnt++;
            }
        }
        return cnt > 0 ? lit / (float)cnt : 1.0f;
    }

    float sampleShadow(const RLight& L, const ShadowMap& sm, const Vec3& wp, const Vec3& N, const Vec3& ldir) const {
        float ndlRaw = dot(N, ldir);
        float ndl = std::max(0.08f, std::max(0.0f, ndlRaw));
        float tanT = std::sqrt(std::max(0.0f, 1.0f - ndl * ndl)) / ndl;
        if (sm.kind == 0) return sampleShadowDirectional(sm, wp, N, ldir);
        if (sm.kind == 1) {
            // Spot: perspective 2D map; compare linear distance along the light axis.
            Vec4 c = sm.vp * Vec4{wp.x, wp.y, wp.z, 1.0f};
            if (c.w <= 1e-6f) return 1.0f;
            float ndcX = c.x / c.w, ndcY = c.y / c.w, ndcZ = c.z / c.w;
            float u = ndcX * 0.5f + 0.5f;
            float v = ndcY * 0.5f + 0.5f;
            if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f || ndcZ < -1.0f || ndcZ > 1.0f) return 1.0f;
            float D = c.w;
            if (D <= sm.nearZ) return 1.0f;
            float tanHalf = 1.0f / std::max(1e-6f, sm.vp.m[5]);  // m[5] = 1 / tan(fovY / 2)
            float texel = 2.0f * D * tanHalf / (float)sm.size;
            float bias = worldBias(ndl, tanT, texel, sm.range);
            return sampleShadowLinear(sm, sm.depth.data(), u, v, D, bias);
        }
        // Point light: 6-face cube shadow map.
        Vec3 d = wp - L.pos;
        float ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z);
        int face;
        if (ax >= ay && ax >= az) face = d.x >= 0.0f ? 0 : 1;
        else if (ay >= az) face = d.y >= 0.0f ? 2 : 3;
        else face = d.z >= 0.0f ? 4 : 5;
        Vec4 c = sm.faceVP[face] * Vec4{wp.x, wp.y, wp.z, 1.0f};
        if (c.w <= 1e-6f) return 1.0f;
        float ndcX = c.x / c.w, ndcY = c.y / c.w, ndcZ = c.z / c.w;
        float u = ndcX * 0.5f + 0.5f;
        float v = ndcY * 0.5f + 0.5f;
        if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f || ndcZ < -1.0f || ndcZ > 1.0f) return 1.0f;
        float D = c.w;
        if (D <= sm.nearZ) return 1.0f;
        float texel = 2.0f * D / (float)sm.size;  // 90-degree fov: tanHalf = 1
        float bias = worldBias(ndl, tanT, texel, sm.range);
        const float* base = sm.depth.data() + (size_t)face * sm.size * sm.size;
        return sampleShadowLinear(sm, base, u, v, D, bias);
    }

    // ---------- shading ----------
    // Analytic studio environment for reflections (IBL-lite): sky/ground gradient + soft light panels.
    Vec3 envRadiance(const Vec3& d, float rough) const {
        float up = d.y * (1.0f - 0.72f * rough);
        float h = clampf(up * 0.5f + 0.5f, 0.0f, 1.0f);
        Vec3 horizon{0.085f, 0.095f, 0.115f};
        Vec3 zenith{0.045f, 0.065f, 0.11f};
        Vec3 ground{0.020f, 0.018f, 0.016f};
        Vec3 col = up >= 0.0f ? lerp(horizon, zenith, std::pow(h, 0.7f))
                              : lerp(horizon * 0.6f, ground, clampf(-up * 2.0f, 0.0f, 1.0f));
        float widen = std::pow(1.0f - rough, 3.0f);
        auto lobe = [&](const Vec3& ld, float sharp, const Vec3& lc, float weight) {
            float p = 2.0f + (sharp - 2.0f) * widen;
            float c = std::max(0.0f, dot(d, ld));
            float v = std::pow(c, p) * ((p + 1.0f) / (sharp + 1.0f));  // energy-preserving widening
            col += lc * (v * weight);
        };
        lobe(normalize(Vec3{0.55f, 0.72f, 0.42f}), 90.0f, Vec3{1.0f, 0.92f, 0.80f}, 8.5f);    // warm key softbox
        lobe(normalize(Vec3{-0.72f, 0.42f, -0.55f}), 52.0f, Vec3{0.48f, 0.68f, 1.0f}, 5.5f);  // cool rim panel
        lobe(normalize(Vec3{-0.55f, 0.35f, 0.75f}), 70.0f, Vec3{0.88f, 0.94f, 1.0f}, 2.6f);   // neutral fill strip
        lobe(normalize(Vec3{0.25f, 0.25f, 0.93f}), 14.0f, Vec3{0.90f, 0.94f, 1.0f}, 4.2f);    // big frontal softbox (camera side)
        lobe(normalize(Vec3{0.05f, 0.96f, 0.28f}), 20.0f, Vec3{1.0f, 0.96f, 0.90f}, 2.8f);    // overhead strip
        lobe(normalize(Vec3{0.15f, -0.92f, 0.36f}), 28.0f, Vec3{0.95f, 0.55f, 0.34f}, 0.5f);  // warm floor bounce
        return col;
    }

    Vec3 shade(const Vec3& wp, Vec3 N, const Vec3& V, const Material& mat, float shadowFactorScalar) const {
        float nlen = length(N);
        if (nlen < 1e-12f) return mat.emissive;
        N = N / nlen;
        if (mat.doubleSided && dot(N, V) < 0.0f) N = -N;
        Vec3 base = mat.color;
        Vec3 diffCol = base * (1.0f - mat.metallic);
        Vec3 F0 = lerp(Vec3{0.04f, 0.04f, 0.04f}, base, mat.metallic);
        float rough = clampf(mat.roughness, 0.03f, 1.0f);
        float a2 = rough * rough * rough * rough;  // alpha^2 where alpha = rough^2
        float ndvRaw = dot(N, V);
        float ndv = std::max(1e-4f, ndvRaw);

        Vec3 col = diffCol * ambient + F0 * ambient * 0.35f;
        for (int i = 0; i < nLights; i++) {
            const RLight& L = lights[i];
            Vec3 ldir;
            float atten = 1.0f;
            float spotAtten = 1.0f;
            if (L.type == 0) {
                ldir = -L.dir;
            } else {
                Vec3 d = L.pos - wp;
                float dist = length(d);
                if (dist < 1e-6f) continue;
                ldir = d / dist;
                if (L.range > 0.0f) {
                    float t = clampf(1.0f - dist / L.range, 0.0f, 1.0f);
                    atten = (t * t) / (1.0f + 0.05f * dist);
                } else {
                    atten = 1.0f / (1.0f + 0.08f * dist + 0.03f * dist * dist);
                }
                if (L.type == 2) {
                    // Spot cone: cosine between the light travel direction and the direction to the surface.
                    float cosA = dot(-ldir, L.dir);
                    if (cosA <= L.cosOuter) continue;
                    if (L.cosInner > L.cosOuter + 1e-6f) {
                        float t = clampf((cosA - L.cosOuter) / (L.cosInner - L.cosOuter), 0.0f, 1.0f);
                        spotAtten = t * t * (3.0f - 2.0f * t);
                    }
                }
            }
            float ndl = dot(N, ldir);
            if (ndl <= 0.0f) continue;
            float sh = 1.0f;
            if (L.shadowSlot >= 0 && shadowFactorScalar > 0.0f) {
                sh = sampleShadow(L, shadowMaps[(size_t)L.shadowSlot], wp, N, ldir) * shadowFactorScalar;
            }
            if (sh <= 0.0f) continue;
            Vec3 rad = L.radiance * (atten * spotAtten * sh);
            col += diffCol * rad * ndl;
            // GGX specular (Cook-Torrance: GGX NDF, height-correlated Smith visibility, Schlick Fresnel)
            Vec3 H = normalize(ldir + V);
            float ndh = std::max(0.0f, dot(N, H));
            float vdh = std::max(0.0f, dot(V, H));
            float den = ndh * ndh * (a2 - 1.0f) + 1.0f;
            float D = a2 / (PI * den * den + 1e-7f);
            float gv = ndl * std::sqrt(ndv * ndv * (1.0f - a2) + a2);
            float gl = ndv * std::sqrt(ndl * ndl * (1.0f - a2) + a2);
            float Vis = 0.5f / (gv + gl + 1e-6f);
            float fh = std::pow(1.0f - vdh, 5.0f) * (1.0f - 0.65f * rough);  // roughness dampens grazing sheen
            Vec3 F = F0 + (Vec3{1.0f, 1.0f, 1.0f} - F0) * fh;
            col += F * rad * (D * Vis * ndl);
        }
        if (envEnabled && envIntensity > 0.0f) {
            Vec3 R = normalize(N * (2.0f * dot(N, V)) - V);
            Vec3 envSpec = envRadiance(R, rough);
            float f5 = std::pow(1.0f - clampf(ndvRaw, 0.0f, 1.0f), 5.0f);
            float mr = 1.0f - rough;
            Vec3 Fr{F0.x + (std::max(mr, F0.x) - F0.x) * f5,
                     F0.y + (std::max(mr, F0.y) - F0.y) * f5,
                     F0.z + (std::max(mr, F0.z) - F0.z) * f5};
            col += envSpec * Fr * (envIntensity * (1.0f - 0.35f * rough));
            Vec3 envDiff = envRadiance(N, 1.0f);
            col += diffCol * envDiff * (envIntensity * 0.28f);
        }
        col += mat.emissive;
        col = col * exposure;
        return {linearToSrgb(aces(col.x)), linearToSrgb(aces(col.y)), linearToSrgb(aces(col.z))};
    }

    // ---------- rasterization ----------
    void rasterColorTri(const ScreenVert& v0, const ScreenVert& v1, const ScreenVert& v2, const DrawItem& it, bool blend) {
        float area = edgeFn(v0, v1, v2.sx, v2.sy);
        if (std::fabs(area) < 1e-9f) return;
        float minX = std::min({v0.sx, v1.sx, v2.sx});
        float maxX = std::max({v0.sx, v1.sx, v2.sx});
        float minY = std::min({v0.sy, v1.sy, v2.sy});
        float maxY = std::max({v0.sy, v1.sy, v2.sy});
        int x0 = std::max(0, (int)std::floor(minX));
        int x1 = std::min(W - 1, (int)std::ceil(maxX));
        int y0 = std::max(0, (int)std::floor(minY));
        int y1 = std::min(H - 1, (int)std::ceil(maxY));
        if (x0 > x1 || y0 > y1) return;
        float invArea = 1.0f / area;
        float alpha = blend ? clampf(it.mat.opacity, 0.0f, 1.0f) : 1.0f;
        for (int y = y0; y <= y1; y++) {
            float py = y + 0.5f;
            for (int x = x0; x <= x1; x++) {
                float px = x + 0.5f;
                float w0 = edgeFn(v1, v2, px, py) * invArea;
                float w1 = edgeFn(v2, v0, px, py) * invArea;
                float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                float z = w0 * v0.z + w1 * v1.z + w2 * v2.z;
                size_t idx = (size_t)y * W + x;
                if (z >= zbuf[idx]) continue;
                float iw = w0 * v0.iw + w1 * v1.iw + w2 * v2.iw;
                if (iw <= 1e-12f) continue;
                float invIw = 1.0f / iw;
                Vec3 wp = (v0.p * w0 + v1.p * w1 + v2.p * w2) * invIw;
                Vec3 nrm = (v0.n * w0 + v1.n * w1 + v2.n * w2) * invIw;
                Vec3 V = normalize(eye - wp);
                Vec3 c = shade(wp, nrm, V, it.mat, 1.0f);
                float* dst = &color[idx * 3];
                if (blend) {
                    dst[0] = dst[0] + (c.x - dst[0]) * alpha;
                    dst[1] = dst[1] + (c.y - dst[1]) * alpha;
                    dst[2] = dst[2] + (c.z - dst[2]) * alpha;
                } else {
                    dst[0] = c.x; dst[1] = c.y; dst[2] = c.z;
                    zbuf[idx] = z;
                }
            }
        }
    }

    void rasterDepthTri(const ScreenVert& v0, const ScreenVert& v1, const ScreenVert& v2, int size, float* depth) {
        float area = edgeFn(v0, v1, v2.sx, v2.sy);
        if (std::fabs(area) < 1e-9f) return;
        float minX = std::min({v0.sx, v1.sx, v2.sx});
        float maxX = std::max({v0.sx, v1.sx, v2.sx});
        float minY = std::min({v0.sy, v1.sy, v2.sy});
        float maxY = std::max({v0.sy, v1.sy, v2.sy});
        int x0 = std::max(0, (int)std::floor(minX));
        int x1 = std::min(size - 1, (int)std::ceil(maxX));
        int y0 = std::max(0, (int)std::floor(minY));
        int y1 = std::min(size - 1, (int)std::ceil(maxY));
        if (x0 > x1 || y0 > y1) return;
        float invArea = 1.0f / area;
        for (int y = y0; y <= y1; y++) {
            float py = y + 0.5f;
            for (int x = x0; x <= x1; x++) {
                float px = x + 0.5f;
                float w0 = edgeFn(v1, v2, px, py) * invArea;
                float w1 = edgeFn(v2, v0, px, py) * invArea;
                float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                float z = w0 * v0.z + w1 * v1.z + w2 * v2.z;
                float zd = z * 0.5f + 0.5f;
                size_t idx = (size_t)y * size + x;
                if (zd < depth[idx]) depth[idx] = zd;
            }
        }
    }

    // Draw one mesh for color pass
    void drawItem(const DrawItem& it, const Mat4& VP, bool blend) {
        const Mesh& m = *it.mesh;
        size_t nv = m.verts.size();
        if (nv == 0 || m.indices.empty()) return;
        // transform vertices to clip space once
        std::vector<ClipVert> cv(nv);
        for (size_t i = 0; i < nv; i++) {
            const Vertex& v = m.verts[i];
            Vec4 world = Vec4{v.pos.x, v.pos.y, v.pos.z, 1.0f};
            world = it.world * world;
            cv[i].clip = VP * world;
            cv[i].wp = {world.x, world.y, world.z};
            Vec3 nn = it.normalMat.transformDir(v.normal);
            cv[i].n = nn;
            cv[i].uv = v.uv;
        }
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            uint32_t ia = m.indices[t], ib = m.indices[t + 1], ic = m.indices[t + 2];
            if (ia >= nv || ib >= nv || ic >= nv) continue;
            ClipVert in[3] = {cv[ia], cv[ib], cv[ic]};
            ClipVert poly[4];
            int pn = clipNear(in, poly);
            if (pn < 3) continue;
            ScreenVert sv[4];
            for (int k = 0; k < pn; k++) project(poly[k], sv[k]);
            for (int k = 1; k + 1 < pn; k++) rasterColorTri(sv[0], sv[k], sv[k + 1], it, blend);
        }
    }

    static void projectDepth(const ClipVert& c, int size, ScreenVert& s) {
        float iw = 1.0f / c.clip.w;
        s.sx = (c.clip.x * iw * 0.5f + 0.5f) * (float)size;
        s.sy = (1.0f - (c.clip.y * iw * 0.5f + 0.5f)) * (float)size;
        s.z = c.clip.z * iw;
        s.iw = iw;
        s.p = {0, 0, 0};
        s.n = {0, 0, 0};
        s.uv = {0, 0};
    }

    void drawItemDepth(const DrawItem& it, const Mat4& lightVPm, int size, float* depth) {
        const Mesh& m = *it.mesh;
        size_t nv = m.verts.size();
        if (nv == 0 || m.indices.empty()) return;
        std::vector<ClipVert> cv(nv);
        for (size_t i = 0; i < nv; i++) {
            const Vertex& v = m.verts[i];
            Vec4 world = it.world * Vec4{v.pos.x, v.pos.y, v.pos.z, 1.0f};
            cv[i].clip = lightVPm * world;
            cv[i].wp = {0, 0, 0};
            cv[i].n = {0, 0, 0};
            cv[i].uv = {0, 0};
        }
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            uint32_t ia = m.indices[t], ib = m.indices[t + 1], ic = m.indices[t + 2];
            if (ia >= nv || ib >= nv || ic >= nv) continue;
            ClipVert in[3] = {cv[ia], cv[ib], cv[ic]};
            ClipVert poly[4];
            int pn = clipNear(in, poly);
            if (pn < 3) continue;
            ScreenVert sv[4];
            for (int k = 0; k < pn; k++) projectDepth(poly[k], size, sv[k]);
            for (int k = 1; k + 1 < pn; k++) rasterDepthTri(sv[0], sv[k], sv[k + 1], size, depth);
        }
    }
};

}  // namespace

Image renderScene(const Scene& scene, const RenderRequest& req) {
    RenderSettings rs = scene.render;
    int outW = req.width > 0 ? req.width : rs.width;
    int outH = req.height > 0 ? req.height : rs.height;
    int ssaa = req.ssaa > 0 ? req.ssaa : rs.ssaa;
    outW = std::max(16, std::min(4096, outW));
    outH = std::max(16, std::min(4096, outH));
    ssaa = std::max(1, std::min(4, ssaa));

    Renderer R(scene);
    R.W = outW * ssaa;
    R.H = outH * ssaa;
    R.exposure = rs.exposure;
    R.ambient = rs.ambient * rs.ambientIntensity;
    R.envEnabled = rs.environment;
    R.envIntensity = rs.envIntensity;

    int n = (int)scene.nodes.size();
    std::vector<Pose> poses;
    evaluatePose(scene, req.time, poses);
    std::vector<Mat4> world;
    computeWorld(scene, poses, world);

    // visibility (inherited)
    std::vector<char> vis(n, 0), vdone(n, 0);
    std::function<bool(int)> isVisible = [&](int i) -> bool {
        if (i < 0 || i >= n) return true;
        if (vdone[i]) return vis[i] != 0;
        vdone[i] = 1;
        bool v = poses[i].visible >= 0.5f;  // base visibility (in basePose) overridden by animated 'visible' track
        int p = scene.nodes[i].parent;
        if (v && p >= 0 && p < n && p != i) v = isVisible(p);
        vis[i] = v ? 1 : 0;
        return v;
    };

    // build draw items
    Vec3 bmin{1e30f, 1e30f, 1e30f}, bmax{-1e30f, -1e30f, -1e30f};      // framing bounds (without ground planes)
    Vec3 allMin{1e30f, 1e30f, 1e30f}, allMax{-1e30f, -1e30f, -1e30f};  // bounds of everything
    bool anyBounds = false, anyAll = false;
    for (int i = 0; i < n; i++) {
        const Node& node = scene.nodes[i];
        if (!node.mesh || node.mesh->verts.empty() || node.mesh->indices.empty()) continue;
        if (!isVisible(i)) continue;
        DrawItem it;
        it.node = i;
        it.mesh = node.mesh.get();
        it.mat = node.material;
        it.mat.color = poses[i].color;
        it.mat.emissive = poses[i].emissive;
        it.mat.opacity = poses[i].opacity;
        it.world = world[i];
        it.normalMat = world[i].inverse().transposed();
        const Mesh& m = *it.mesh;
        // bounds + center
        Vec3 c = (m.aabbMin + m.aabbMax) * 0.5f;
        it.center = it.world.transformPoint(c);
        for (int k = 0; k < 8; k++) {
            Vec3 corner{(k & 1) ? m.aabbMax.x : m.aabbMin.x, (k & 2) ? m.aabbMax.y : m.aabbMin.y, (k & 4) ? m.aabbMax.z : m.aabbMin.z};
            Vec3 wc = it.world.transformPoint(corner);
            allMin = vmin(allMin, wc);
            allMax = vmax(allMax, wc);
            anyAll = true;
            if (!node.excludeFromAutoFrame) {
                bmin = vmin(bmin, wc);
                bmax = vmax(bmax, wc);
                anyBounds = true;
            }
        }
        R.items.push_back(it);
    }
    if (!anyBounds && anyAll) { bmin = allMin; bmax = allMax; anyBounds = true; }
    if (!anyBounds) { bmin = {-1, -1, -1}; bmax = {1, 1, 1}; }
    R.sceneCenter = (bmin + bmax) * 0.5f;
    R.sceneRadius = std::max(0.25f, length(bmax - bmin) * 0.5f);

    // camera
    CameraSettings cam = req.hasCamera ? req.camera : scene.camera;
    float aspect = (float)R.W / (float)R.H;
    float fovy = cam.fov;
    Vec3 eye, target;
    if (cam.autoFrame) {
        float vhalf = fovy * DEG2RAD * 0.5f;
        float hhalf = std::atan(std::tan(vhalf) * aspect);
        float half = std::min(vhalf, hhalf);
        float dist = R.sceneRadius / std::max(0.05f, std::sin(half)) * 1.18f;
        Vec3 dir = normalize(Vec3{1.0f, 0.62f, 1.0f});
        eye = R.sceneCenter + dir * dist;
        target = R.sceneCenter;
    } else {
        eye = cam.position;
        target = cam.targetSet ? cam.target : R.sceneCenter;
    }
    float camDist = std::max(1e-4f, length(eye - target));
    float znear = cam.nearSet ? cam.nearPlane : std::max(0.02f, (camDist - R.sceneRadius) * 0.25f);
    znear = std::max(0.001f, znear);
    // generous far plane in auto mode so that big ground planes reach past the top of the frame
    float zfar = cam.farSet ? cam.farPlane : std::max(camDist + std::max(R.sceneRadius * 80.0f, 400.0f), znear * 1000.0f + 10.0f);
    if (zfar <= znear * 1.001f) zfar = znear * 100.0f + 1.0f;
    R.eye = eye;
    R.fovY = fovy;
    Mat4 view = Mat4::lookAt(eye, target, cam.up);
    Mat4 proj = Mat4::perspective(fovy, aspect, znear, zfar);
    Mat4 VP = proj * view;

    // lights
    R.shadowMaps.clear();
    for (int i = 0; i < n; i++) {
        const Node& node = scene.nodes[i];
        if (node.lightType == LightType::None) continue;
        if (!isVisible(i)) continue;  // hidden lights are off (animatable via the 'visible' track)
        if (R.nLights >= 16) break;
        RLight& L = R.lights[R.nLights];
        L = RLight{};
        if (node.lightType == LightType::Directional) {
            L.type = 0;
            L.dir = normalize(node.lightDirection);
            if (length(L.dir) < 1e-6f) L.dir = {0, -1, 0};
        } else if (node.lightType == LightType::Point) {
            L.type = 1;
            L.pos = world[i].transformPoint({0, 0, 0});
        } else {
            L.type = 2;
            L.pos = world[i].transformPoint({0, 0, 0});
            Vec3 d = world[i].transformDir(node.lightDirection);
            if (length(d) < 1e-6f) d = node.lightDirection;
            L.dir = normalize(d);
            if (length(L.dir) < 1e-6f) L.dir = {0, -1, 0};
            float outer = clampf(node.lightAngle, 1.0f, 90.0f) * DEG2RAD;
            float inner = outer * clampf(1.0f - node.lightPenumbra, 0.0f, 1.0f);
            L.cosOuter = std::cos(outer);
            L.cosInner = std::cos(inner);
        }
        float inten = std::max(0.0f, poses[i].intensity);
        L.radiance = poses[i].color * inten;  // poses[i].color = light color (animatable with a 'color' track)
        L.range = node.lightRange;
        L.shadow = node.lightShadow && rs.shadows;
        R.nLights++;
    }

    // shadow maps: first kMaxShadowLights lights with "shadow": true (directional ortho, spot perspective, point cube)
    auto castsShadow = [](const DrawItem& it) {
        if (it.mat.opacity < 0.999f) return false;  // transparent surfaces do not block light
        return std::max(it.mat.emissive.x, std::max(it.mat.emissive.y, it.mat.emissive.z)) <= 0.3f;  // glowing bulbs do not shadow themselves
    };
    for (int i = 0; i < R.nLights; i++) {
        RLight& L = R.lights[i];
        if (!L.shadow) continue;
        if ((int)R.shadowMaps.size() >= kMaxShadowLights) break;
        ShadowMap sm;
        sm.lightIdx = i;
        if (L.type == 0) {
            sm.kind = 0;
            sm.size = kDirShadowSize;
            float r = R.sceneRadius * 1.05f + 0.05f;
            Vec3 up = std::fabs(L.dir.y) > 0.95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            Vec3 lightEye = R.sceneCenter - L.dir * (R.sceneRadius * 2.5f + 1.0f);
            Mat4 lv = Mat4::lookAt(lightEye, R.sceneCenter, up);
            float lNear = 0.01f, lFar = R.sceneRadius * 6.0f + 4.0f;
            Mat4 lp = Mat4::ortho(-r, r, -r, r, lNear, lFar);
            sm.vp = lp * lv;
            sm.texelWorld = (2.0f * r) / (float)sm.size;
            sm.nearZ = lNear;
            sm.farZ = lFar;
            sm.range = lFar - lNear;
        } else {
            float distCenter = length(R.sceneCenter - L.pos);
            float nearZ = 0.05f;
            float farZ = L.range > 0.0f ? std::max(L.range, nearZ + 0.1f)
                                        : std::max(distCenter + R.sceneRadius * 2.5f + 1.0f, nearZ + 1.0f);
            sm.nearZ = nearZ;
            sm.farZ = farZ;
            sm.range = farZ - nearZ;
            Vec3 up = std::fabs(L.dir.y) > 0.95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            if (L.type == 2) {
                sm.kind = 1;
                sm.size = kSpotShadowSize;
                float outerDeg = std::acos(clampf(L.cosOuter, -1.0f, 1.0f)) / DEG2RAD;
                float fov = std::min(175.0f, 2.0f * outerDeg + 2.0f);
                sm.vp = Mat4::perspective(fov, 1.0f, nearZ, farZ) * Mat4::lookAt(L.pos, L.pos + L.dir, up);
            } else {
                sm.kind = 2;
                sm.size = kPointShadowSize;
                Mat4 pp = Mat4::perspective(90.0f, 1.0f, nearZ, farZ);
                for (int f = 0; f < 6; f++) {
                    sm.faceVP[f] = pp * Mat4::lookAt(L.pos, L.pos + kCubeFaceDir[f], kCubeFaceUp[f]);
                }
            }
        }
        size_t perFace = (size_t)sm.size * sm.size;
        int faces = sm.kind == 2 ? 6 : 1;
        sm.depth.assign(perFace * (size_t)faces, 1.0f);
        R.shadowMaps.push_back(std::move(sm));
        ShadowMap& built = R.shadowMaps.back();
        L.shadowSlot = (int)R.shadowMaps.size() - 1;
        for (auto& it : R.items) {
            if (!castsShadow(it)) continue;
            if (built.kind == 2) {
                for (int f = 0; f < 6; f++) R.drawItemDepth(it, built.faceVP[f], built.size, built.depth.data() + (size_t)f * perFace);
            } else {
                R.drawItemDepth(it, built.vp, built.size, built.depth.data());
            }
        }
    }

    // background
    R.color.resize((size_t)R.W * R.H * 3);
    R.zbuf.assign((size_t)R.W * R.H, 1e30f);
    Vec3 bgTop = rs.gradient ? rs.gradientTop : rs.background;
    Vec3 bgBottom = rs.gradient ? rs.gradientBottom : rs.background;
    Vec3 bgTopS = linearToSrgb(bgTop), bgBotS = linearToSrgb(bgBottom);
    for (int y = 0; y < R.H; y++) {
        float t = (float)y / (float)(R.H - 1);
        Vec3 c = lerp(bgTopS, bgBotS, t);
        float* row = &R.color[(size_t)y * R.W * 3];
        for (int x = 0; x < R.W; x++) { row[x * 3 + 0] = c.x; row[x * 3 + 1] = c.y; row[x * 3 + 2] = c.z; }
    }

    // split opaque / transparent
    std::vector<DrawItem*> opaqueList, transList;
    for (auto& it : R.items) {
        if (it.mat.opacity < 0.999f) transList.push_back(&it);
        else opaqueList.push_back(&it);
    }
    std::sort(transList.begin(), transList.end(), [&](const DrawItem* a, const DrawItem* b) {
        return length(a->center - R.eye) > length(b->center - R.eye);
    });

    for (DrawItem* it : opaqueList) R.drawItem(*it, VP, false);
    for (DrawItem* it : transList) R.drawItem(*it, VP, true);

    // downsample
    Image img;
    img.width = outW;
    img.height = outH;
    img.rgb.resize((size_t)outW * outH * 3);
    float inv = 1.0f / (float)(ssaa * ssaa);
    for (int y = 0; y < outH; y++) {
        for (int x = 0; x < outW; x++) {
            float acc[3] = {0, 0, 0};
            for (int sy = 0; sy < ssaa; sy++) {
                for (int sx = 0; sx < ssaa; sx++) {
                    size_t idx = ((size_t)(y * ssaa + sy) * R.W + (x * ssaa + sx)) * 3;
                    acc[0] += R.color[idx]; acc[1] += R.color[idx + 1]; acc[2] += R.color[idx + 2];
                }
            }
            size_t o = ((size_t)y * outW + x) * 3;
            for (int c = 0; c < 3; c++) {
                float v = clampf(acc[c] * inv, 0.0f, 1.0f);
                img.rgb[o + c] = (uint8_t)std::lround(v * 255.0f);
            }
        }
    }
    return img;
}

}  // namespace sf
