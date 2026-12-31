#include "scene.hpp"
#include <cmath>
#include <algorithm>

namespace sf {

void Mesh::computeBounds() {
    if (verts.empty()) { aabbMin = aabbMax = Vec3{0, 0, 0}; return; }
    Vec3 mn = verts[0].pos, mx = verts[0].pos;
    for (auto& v : verts) { mn = vmin(mn, v.pos); mx = vmax(mx, v.pos); }
    aabbMin = mn;
    aabbMax = mx;
}

static void addQuad(Mesh& m, const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, const Vec3& n) {
    uint32_t base = (uint32_t)m.verts.size();
    m.verts.push_back({p0, n, {0, 0}});
    m.verts.push_back({p1, n, {1, 0}});
    m.verts.push_back({p2, n, {1, 1}});
    m.verts.push_back({p3, n, {0, 1}});
    m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

Mesh makeBox(const Vec3& size) {
    Mesh m;
    Vec3 h = size * 0.5f;
    addQuad(m, {h.x, -h.y, h.z}, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {h.x, h.y, h.z}, {1, 0, 0});
    addQuad(m, {-h.x, -h.y, -h.z}, {-h.x, -h.y, h.z}, {-h.x, h.y, h.z}, {-h.x, h.y, -h.z}, {-1, 0, 0});
    addQuad(m, {-h.x, h.y, h.z}, {h.x, h.y, h.z}, {h.x, h.y, -h.z}, {-h.x, h.y, -h.z}, {0, 1, 0});
    addQuad(m, {-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, -h.y, h.z}, {-h.x, -h.y, h.z}, {0, -1, 0});
    addQuad(m, {-h.x, -h.y, h.z}, {h.x, -h.y, h.z}, {h.x, h.y, h.z}, {-h.x, h.y, h.z}, {0, 0, 1});
    addQuad(m, {h.x, -h.y, -h.z}, {-h.x, -h.y, -h.z}, {-h.x, h.y, -h.z}, {h.x, h.y, -h.z}, {0, 0, -1});
    m.computeBounds();
    return m;
}

Mesh makePlane(float width, float height) {
    Mesh m;
    float hw = width * 0.5f, hh = height * 0.5f;
    addQuad(m, {-hw, 0, hh}, {hw, 0, hh}, {hw, 0, -hh}, {-hw, 0, -hh}, {0, 1, 0});
    m.computeBounds();
    return m;
}

Mesh makeSphere(float radius, int segments, int rings) {
    Mesh m;
    segments = std::max(3, segments);
    rings = std::max(2, rings);
    for (int i = 0; i <= rings; i++) {
        float v = (float)i / rings;
        float lat = -PI * 0.5f + v * PI;
        float cl = std::cos(lat), sl = std::sin(lat);
        for (int j = 0; j <= segments; j++) {
            float u = (float)j / segments;
            float lon = u * 2.0f * PI;
            Vec3 n{cl * std::cos(lon), sl, cl * std::sin(lon)};
            m.verts.push_back({n * radius, n, {u, 1.0f - v}});
        }
    }
    int stride = segments + 1;
    for (int i = 0; i < rings; i++) {
        for (int j = 0; j < segments; j++) {
            uint32_t a = (uint32_t)(i * stride + j);
            uint32_t b = a + stride;
            m.indices.insert(m.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    m.computeBounds();
    return m;
}

Mesh makeCylinder(float radiusTop, float radiusBottom, float height, int segments, bool caps) {
    Mesh m;
    segments = std::max(3, segments);
    float hh = height * 0.5f;
    // side normals slope
    float slope = radiusBottom - radiusTop;
    for (int j = 0; j <= segments; j++) {
        float u = (float)j / segments;
        float a = u * 2.0f * PI;
        float c = std::cos(a), s = std::sin(a);
        Vec3 n = normalize(Vec3{c * height, slope, s * height});
        m.verts.push_back({{radiusBottom * c, -hh, radiusBottom * s}, n, {u, 1}});
        m.verts.push_back({{radiusTop * c, hh, radiusTop * s}, n, {u, 0}});
    }
    for (int j = 0; j < segments; j++) {
        uint32_t a = (uint32_t)(j * 2), b = a + 1, a2 = a + 2, b2 = a + 3;
        m.indices.insert(m.indices.end(), {a, b, a2, a2, b, b2});
    }
    if (caps) {
        // top cap
        if (radiusTop > 1e-6f) {
            uint32_t center = (uint32_t)m.verts.size();
            m.verts.push_back({{0, hh, 0}, {0, 1, 0}, {0.5f, 0.5f}});
            uint32_t ringStart = (uint32_t)m.verts.size();
            for (int j = 0; j <= segments; j++) {
                float a = (float)j / segments * 2.0f * PI;
                m.verts.push_back({{radiusTop * std::cos(a), hh, radiusTop * std::sin(a)}, {0, 1, 0}, {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
            }
            for (int j = 0; j < segments; j++) {
                m.indices.insert(m.indices.end(), {center, ringStart + j + 1, ringStart + j});
            }
        }
        // bottom cap
        if (radiusBottom > 1e-6f) {
            uint32_t center = (uint32_t)m.verts.size();
            m.verts.push_back({{0, -hh, 0}, {0, -1, 0}, {0.5f, 0.5f}});
            uint32_t ringStart = (uint32_t)m.verts.size();
            for (int j = 0; j <= segments; j++) {
                float a = (float)j / segments * 2.0f * PI;
                m.verts.push_back({{radiusBottom * std::cos(a), -hh, radiusBottom * std::sin(a)}, {0, -1, 0}, {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
            }
            for (int j = 0; j < segments; j++) {
                m.indices.insert(m.indices.end(), {center, ringStart + j, ringStart + j + 1});
            }
        }
    }
    m.computeBounds();
    return m;
}

Mesh makeCone(float radius, float height, int segments) {
    return makeCylinder(0.0f, radius, height, segments, true);
}

Mesh makeTorus(float radius, float tube, int segments, int tubeSegments) {
    Mesh m;
    segments = std::max(3, segments);
    tubeSegments = std::max(3, tubeSegments);
    for (int i = 0; i <= segments; i++) {
        float u = (float)i / segments;
        float a = u * 2.0f * PI;
        float ca = std::cos(a), sa = std::sin(a);
        for (int j = 0; j <= tubeSegments; j++) {
            float w = (float)j / tubeSegments;
            float b = w * 2.0f * PI;
            float cb = std::cos(b), sb = std::sin(b);
            Vec3 n{cb * ca, sb, cb * sa};
            Vec3 p{(radius + tube * cb) * ca, tube * sb, (radius + tube * cb) * sa};
            m.verts.push_back({p, n, {u, w}});
        }
    }
    int stride = tubeSegments + 1;
    for (int i = 0; i < segments; i++) {
        for (int j = 0; j < tubeSegments; j++) {
            uint32_t a = (uint32_t)(i * stride + j);
            uint32_t a1 = a + 1;
            uint32_t b = a + stride;
            uint32_t b1 = b + 1;
            m.indices.insert(m.indices.end(), {a, a1, b1, a, b1, b});
        }
    }
    m.computeBounds();
    return m;
}

Mesh makeCapsule(float radius, float height, int segments, int capSegments) {
    Mesh m;
    segments = std::max(3, segments);
    capSegments = std::max(1, capSegments);
    height = std::max(height, 2.0f * radius);
    float halfCyl = height * 0.5f - radius;
    struct Ring { float y; float ringR; float ny; };
    std::vector<Ring> rings;
    for (int k = 0; k <= capSegments; k++) {
        float phi = -PI * 0.5f + (PI * 0.5f) * (float)k / capSegments;
        rings.push_back({-halfCyl + radius * std::sin(phi), radius * std::cos(phi), std::sin(phi)});
    }
    for (int k = 0; k <= capSegments; k++) {
        float phi = (PI * 0.5f) * (float)k / capSegments;
        rings.push_back({halfCyl + radius * std::sin(phi), radius * std::cos(phi), std::sin(phi)});
    }
    int nr = (int)rings.size();
    for (int i = 0; i < nr; i++) {
        float v = (float)i / (nr - 1);
        for (int j = 0; j <= segments; j++) {
            float u = (float)j / segments;
            float a = u * 2.0f * PI;
            float c = std::cos(a), s = std::sin(a);
            Vec3 n = normalize(Vec3{rings[i].ringR * c, rings[i].ny * radius, rings[i].ringR * s});
            if (rings[i].ringR < 1e-6f) n = {0, rings[i].ny >= 0 ? 1.0f : -1.0f, 0};
            m.verts.push_back({{rings[i].ringR * c, rings[i].y, rings[i].ringR * s}, n, {u, 1.0f - v}});
        }
    }
    int stride = segments + 1;
    for (int i = 0; i < nr - 1; i++) {
        for (int j = 0; j < segments; j++) {
            uint32_t a = (uint32_t)(i * stride + j);
            uint32_t b = a + stride;
            m.indices.insert(m.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    m.computeBounds();
    return m;
}

// ============================================================================
// Advanced procedural meshes: extrude (with holes & bevel), lathe, sweep, helix
// ============================================================================
namespace {

inline float cross2(const Vec2& a, const Vec2& b, const Vec2& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}
inline bool ptEq2(const Vec2& a, const Vec2& b, float eps = 1e-6f) {
    return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps;
}
float polygonArea(const std::vector<Vec2>& poly) {
    float s = 0; size_t n = poly.size();
    for (size_t i = 0; i < n; i++) {
        const Vec2& a = poly[i]; const Vec2& b = poly[(i + 1) % n];
        s += a.x * b.y - b.x * a.y;
    }
    return s * 0.5f;
}
bool pointInPoly(const std::vector<Vec2>& poly, const Vec2& q) {
    bool inside = false; size_t n = poly.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const Vec2& a = poly[i]; const Vec2& b = poly[j];
        if (((a.y > q.y) != (b.y > q.y)) && (q.x < (b.x - a.x) * (q.y - a.y) / (b.y - a.y) + a.x)) inside = !inside;
    }
    return inside;
}
bool segIntersectProper(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d) {
    const float e = 1e-9f;
    float d1 = cross2(a, b, c), d2 = cross2(a, b, d), d3 = cross2(c, d, a), d4 = cross2(c, d, b);
    return ((d1 > e && d2 < -e) || (d1 < -e && d2 > e)) && ((d3 > e && d4 < -e) || (d3 < -e && d4 > e));
}
bool pointOnSegment(const Vec2& p, const Vec2& a, const Vec2& b) {
    // p on open segment (a,b)?
    if (ptEq2(p, a, 1e-7f) || ptEq2(p, b, 1e-7f)) return false;
    float cr = std::fabs(cross2(a, b, p));
    float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    if (len < 1e-12f) return false;
    if (cr / len > 1e-6f) return false;
    float t = ((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / (len * len);
    return t > 1e-7f && t < 1.0f - 1e-7f;
}
bool pointInTriIncl(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
    const float e = 1e-9f;
    float d1 = cross2(a, b, p), d2 = cross2(b, c, p), d3 = cross2(c, a, p);
    bool neg = (d1 < -e) || (d2 < -e) || (d3 < -e);
    bool pos = (d1 > e) || (d2 > e) || (d3 > e);
    return !(neg && pos);
}

struct TriNode { Vec2 p; int idx; int prev = -1; int next = -1; bool removed = false; };

// Triangulate loops (loops[0] = outer CCW, loops[1..] = holes CW). Output triangles index into
// the concatenated `pts` array (outer first, then holes in order).
bool triangulateLoops(const std::vector<std::vector<Vec2>>& loops, std::vector<Vec2>& pts, std::vector<int>& tris) {
    pts.clear(); tris.clear();
    if (loops.empty() || loops[0].size() < 3) return false;
    std::vector<int> starts, counts;
    for (auto& l : loops) {
        starts.push_back((int)pts.size());
        counts.push_back((int)l.size());
        for (auto& p : l) pts.push_back(p);
    }
    std::vector<TriNode> nodes;
    int outerCount = counts[0];
    for (int i = 0; i < outerCount; i++) nodes.push_back({pts[starts[0] + i], starts[0] + i});
    for (int i = 0; i < outerCount; i++) {
        nodes[i].prev = (i + outerCount - 1) % outerCount;
        nodes[i].next = (i + 1) % outerCount;
    }
    int ringStart = 0, ringCount = outerCount;

    std::vector<int> holeOrder;
    for (size_t h = 1; h < loops.size(); h++) holeOrder.push_back((int)h);
    std::sort(holeOrder.begin(), holeOrder.end(), [&](int a, int b) {
        float ax = 1e30f, bx = 1e30f;
        for (auto& p : loops[a]) ax = std::min(ax, p.x);
        for (auto& p : loops[b]) bx = std::min(bx, p.x);
        return ax < bx;
    });

    auto ringNodes = [&]() {
        std::vector<int> r;
        int cur = ringStart;
        for (int k = 0; k < ringCount; k++) { r.push_back(cur); cur = nodes[cur].next; }
        return r;
    };

    for (int h : holeOrder) {
        const auto& hp = loops[h];
        int hn = (int)hp.size();
        if (hn < 3) continue;
        int hl = 0;
        for (int i = 1; i < hn; i++)
            if (hp[i].x < hp[hl].x - 1e-9f || (std::fabs(hp[i].x - hp[hl].x) <= 1e-9f && hp[i].y < hp[hl].y)) hl = i;
        Vec2 H = hp[hl];
        std::vector<int> order = ringNodes();
        std::vector<std::pair<float, int>> cands;
        for (int nidx : order) {
            float dx = nodes[nidx].p.x - H.x, dy = nodes[nidx].p.y - H.y;
            cands.push_back({dx * dx + dy * dy, nidx});
        }
        std::sort(cands.begin(), cands.end());
        auto visible = [&](const Vec2& P) -> bool {
            // Never cross/touch current ring edges (except those touching P), any hole edge (except those touching H/P),
            // and the open segment must stay inside outer polygon and outside all holes.
            std::vector<int> r = ringNodes();
            int rn = (int)r.size();
            for (int k = 0; k < rn; k++) {
                const Vec2& a = nodes[r[k]].p; const Vec2& b = nodes[r[(k + 1) % rn]].p;
                if (ptEq2(a, P, 1e-7f) || ptEq2(b, P, 1e-7f) || ptEq2(a, H, 1e-7f) || ptEq2(b, H, 1e-7f)) continue;
                if (segIntersectProper(H, P, a, b)) return false;
                if (pointOnSegment(a, H, P) || pointOnSegment(b, H, P)) return false;
            }
            for (size_t hh = 1; hh < loops.size(); hh++) {
                const auto& L = loops[hh]; int n = (int)L.size();
                bool isCur = ((int)hh == h);
                for (int k = 0; k < n; k++) {
                    int k1 = (k + 1) % n;
                    const Vec2& a = L[k]; const Vec2& b = L[k1];
                    bool incident = ptEq2(a, P, 1e-7f) || ptEq2(b, P, 1e-7f);
                    if (isCur && (k == hl || k1 == hl)) incident = true;
                    if (incident) continue;
                    if (segIntersectProper(H, P, a, b)) return false;
                    if (pointOnSegment(a, H, P) || pointOnSegment(b, H, P)) return false;
                }
            }
            for (float t : {0.2f, 0.5f, 0.8f}) {
                Vec2 q{lerpf(H.x, P.x, t), lerpf(H.y, P.y, t)};
                if (!pointInPoly(loops[0], q)) return false;
                for (size_t hh = 1; hh < loops.size(); hh++) if (pointInPoly(loops[hh], q)) return false;
            }
            return true;
        };
        int bridge = -1;
        for (auto& c : cands) {
            if (ptEq2(nodes[c.second].p, H, 1e-7f)) continue;
            if (visible(nodes[c.second].p)) { bridge = c.second; break; }
        }
        if (bridge < 0) continue;  // cannot connect this hole: dropped (loader warns via empty/degenerate caps)
        int holeStart = (int)nodes.size();
        for (int i = 0; i < hn; i++) {
            int idx = starts[h] + ((hl + i) % hn);
            nodes.push_back({pts[idx], idx});
        }
        for (int i = 0; i < hn; i++) {
            int a = holeStart + i, b = holeStart + (i + 1) % hn;
            nodes[a].next = b; nodes[b].prev = a;
        }
        int Q = nodes[bridge].next;
        int copyBridge = (int)nodes.size(); nodes.push_back(nodes[bridge]);
        int copyHole = (int)nodes.size(); nodes.push_back(nodes[holeStart]);
        int lastHole = holeStart + hn - 1;
        nodes[bridge].next = holeStart; nodes[holeStart].prev = bridge;
        nodes[lastHole].next = copyHole; nodes[copyHole].prev = lastHole;
        nodes[copyHole].next = copyBridge; nodes[copyBridge].prev = copyHole;
        nodes[copyBridge].next = Q; nodes[Q].prev = copyBridge;
        ringCount += hn + 2;
    }

    // ear clipping
    int remaining = ringCount;
    int cur = ringStart;
    int guard = 0;
    while (remaining > 3 && guard++ < 500000) {
        bool clipped = false;
        int scanStart = cur;
        do {
            TriNode& c = nodes[cur];
            if (c.removed) { cur = c.next; continue; }
            int ip = c.prev, in = c.next;
            const Vec2& a = nodes[ip].p; const Vec2& b = c.p; const Vec2& d = nodes[in].p;
            if (cross2(a, b, d) > 1e-12f) {
                bool ok = true;
                int j = nodes[in].next;
                while (j != ip) {
                    const TriNode& qn = nodes[j];
                    if (!qn.removed) {
                        const Vec2& q = qn.p;
                        if (!ptEq2(q, a, 1e-7f) && !ptEq2(q, b, 1e-7f) && !ptEq2(q, d, 1e-7f) && pointInTriIncl(q, a, b, d)) { ok = false; break; }
                    }
                    j = nodes[j].next;
                }
                if (ok) {
                    tris.insert(tris.end(), {nodes[ip].idx, c.idx, nodes[in].idx});
                    nodes[ip].next = in; nodes[in].prev = ip; c.removed = true;
                    remaining--; cur = in; clipped = true; break;
                }
            }
            cur = c.next;
        } while (cur != scanStart);
        if (clipped) continue;
        // no ear: drop a degenerate vertex if any
        bool dropped = false;
        int scan2 = cur;
        do {
            TriNode& c = nodes[cur];
            if (!c.removed) {
                int ip = c.prev, in = c.next;
                if (std::fabs(cross2(nodes[ip].p, c.p, nodes[in].p)) <= 1e-12f) {
                    nodes[ip].next = in; nodes[in].prev = ip; c.removed = true;
                    remaining--; cur = in; dropped = true; break;
                }
            }
            cur = c.next;
        } while (cur != scan2);
        if (dropped) continue;
        // forced clip of any convex vertex
        bool forced = false;
        int scan3 = cur;
        do {
            TriNode& c = nodes[cur];
            if (!c.removed) {
                int ip = c.prev, in = c.next;
                if (cross2(nodes[ip].p, c.p, nodes[in].p) > 1e-12f) {
                    tris.insert(tris.end(), {nodes[ip].idx, c.idx, nodes[in].idx});
                    nodes[ip].next = in; nodes[in].prev = ip; c.removed = true;
                    remaining--; cur = in; forced = true; break;
                }
            }
            cur = c.next;
        } while (cur != scan3);
        if (!forced) break;
    }
    if (remaining == 3) {
        int a = -1, b = -1, c = -1;
        int cnt = 0, j = cur;
        for (int k = 0; k < ringCount && cnt < 3; k++) {
            if (!nodes[j].removed) {
                if (cnt == 0) a = j; else if (cnt == 1) b = j; else c = j;
                cnt++;
            }
            j = nodes[j].next;
        }
        if (cnt == 3 && cross2(nodes[a].p, nodes[b].p, nodes[c].p) > 1e-12f) {
            tris.insert(tris.end(), {nodes[a].idx, nodes[b].idx, nodes[c].idx});
        }
    }
    return !tris.empty();
}

// Offset a closed 2D polygon along the left-hand side of its directed edges (positive d = left).
// For a CCW polygon this shrinks it; for a CW loop (hole) it expands the hole.
std::vector<Vec2> offsetPolygon(const std::vector<Vec2>& poly, float d) {
    size_t n = poly.size();
    std::vector<Vec2> out(poly);
    if (std::fabs(d) < 1e-9f || n < 3) return out;
    auto leftN = [&](size_t i) {
        const Vec2& a = poly[i]; const Vec2& b = poly[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-12f) return Vec2{0, 0};
        return Vec2{-dy / len, dx / len};
    };
    for (size_t i = 0; i < n; i++) {
        size_t ip = (i + n - 1) % n;
        Vec2 n1 = leftN(ip), n2 = leftN(i);
        const Vec2& a = poly[ip]; const Vec2& b = poly[i]; const Vec2& c = poly[(i + 1) % n];
        Vec2 q1{a.x + n1.x * d, a.y + n1.y * d};
        Vec2 q2{b.x + n2.x * d, b.y + n2.y * d};
        Vec2 dir1{b.x - a.x, b.y - a.y};
        Vec2 dir2{c.x - b.x, c.y - b.y};
        float den = dir1.x * dir2.y - dir1.y * dir2.x;
        bool done = false;
        if (std::fabs(den) > 1e-9f) {
            float s = ((q2.x - q1.x) * dir2.y - (q2.y - q1.y) * dir2.x) / den;
            Vec2 inter{q1.x + dir1.x * s, q1.y + dir1.y * s};
            float ex = inter.x - b.x, ey = inter.y - b.y;
            float dist = std::sqrt(ex * ex + ey * ey);
            if (dist <= std::fabs(d) * 4.0f + 1e-6f) { out[i] = inter; done = true; }
        }
        if (!done) {
            Vec2 nn{n1.x + n2.x, n1.y + n2.y};
            float nl = std::sqrt(nn.x * nn.x + nn.y * nn.y);
            if (nl < 1e-6f) nn = n1; else { nn.x /= nl; nn.y /= nl; }
            out[i] = Vec2{b.x + nn.x * d, b.y + nn.y * d};
        }
    }
    return out;
}

// Add a flat-shaded quad with winding a->b->c->d; normal is computed from geometry.
void addFlatQuadAuto(Mesh& m, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    Vec3 n = normalize(cross(b - a, c - a));
    if (length(n) < 0.5f) n = normalize(cross(c - a, d - a));
    uint32_t base = (uint32_t)m.verts.size();
    m.verts.push_back({a, n, {0, 0}});
    m.verts.push_back({b, n, {1, 0}});
    m.verts.push_back({c, n, {1, 1}});
    m.verts.push_back({d, n, {0, 1}});
    m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}
void addFlatTriAuto(Mesh& m, const Vec3& a, const Vec3& b, const Vec3& c, const Vec2& ua, const Vec2& ub, const Vec2& uc) {
    Vec3 cr = cross(b - a, c - a);
    float l = length(cr);
    if (l < 1e-12f) return;
    Vec3 n = cr / l;
    uint32_t base = (uint32_t)m.verts.size();
    m.verts.push_back({a, n, ua});
    m.verts.push_back({b, n, ub});
    m.verts.push_back({c, n, uc});
    m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
}

}  // namespace

Mesh makeExtrude(const std::vector<Vec2>& outerIn, const std::vector<std::vector<Vec2>>& holesIn, float depth, float bevel) {
    Mesh m;
    if (outerIn.size() < 3) return m;
    depth = std::max(1e-5f, depth);
    float hh = depth * 0.5f;
    bevel = clampf(bevel, 0.0f, std::min(depth * 0.45f, hh * 0.9f));

    std::vector<std::vector<Vec2>> loops;
    std::vector<Vec2> outer = outerIn;
    if (polygonArea(outer) < 0.0f) std::reverse(outer.begin(), outer.end());
    loops.push_back(outer);
    for (auto h : holesIn) {
        if (h.size() < 3) continue;
        if (polygonArea(h) > 0.0f) std::reverse(h.begin(), h.end());
        loops.push_back(h);
    }

    bool hasBevel = bevel > 1e-6f;
    std::vector<std::vector<Vec2>> insetLoops;
    for (auto& l : loops) insetLoops.push_back(hasBevel ? offsetPolygon(l, bevel) : l);

    // perimeter-based U coordinates for side walls
    std::vector<std::vector<float>> perim(loops.size(), std::vector<float>(0));
    for (size_t li = 0; li < loops.size(); li++) {
        perim[li].resize(loops[li].size() + 1, 0.0f);
        for (size_t i = 0; i < loops[li].size(); i++) {
            const Vec2& a = loops[li][i]; const Vec2& b = loops[li][(i + 1) % loops[li].size()];
            perim[li][i + 1] = perim[li][i] + std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        }
        float tot = std::max(1e-9f, perim[li].back());
        for (auto& s : perim[li]) s /= tot;
    }

    float zSide = hasBevel ? (hh - bevel) : hh;
    // side walls (flat shaded per edge, hard-surface look)
    for (size_t li = 0; li < loops.size(); li++) {
        const auto& L = loops[li]; size_t n = L.size();
        for (size_t i = 0; i < n; i++) {
            const Vec2& p = L[i]; const Vec2& q = L[(i + 1) % n];
            float u0 = perim[li][i], u1 = perim[li][i + 1];
            Vec3 a{p.x, p.y, -zSide}, b{q.x, q.y, -zSide}, c{q.x, q.y, zSide}, d{p.x, p.y, zSide};
            Vec3 cr = cross(b - a, c - a);
            float l = length(cr);
            if (l < 1e-12f) continue;
            Vec3 nrm = cr / l;
            uint32_t base = (uint32_t)m.verts.size();
            m.verts.push_back({a, nrm, {u0, 0}});
            m.verts.push_back({b, nrm, {u1, 0}});
            m.verts.push_back({c, nrm, {u1, 1}});
            m.verts.push_back({d, nrm, {u0, 1}});
            m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }
    if (hasBevel) {
        for (size_t li = 0; li < loops.size(); li++) {
            const auto& L = loops[li]; const auto& O = insetLoops[li]; size_t n = L.size();
            for (size_t i = 0; i < n; i++) {
                size_t j = (i + 1) % n;
                // top chamfer band (full outline at zSide -> inset outline at +hh)
                addFlatQuadAuto(m, {L[i].x, L[i].y, zSide}, {L[j].x, L[j].y, zSide}, {O[j].x, O[j].y, hh}, {O[i].x, O[i].y, hh});
                // bottom chamfer band
                addFlatQuadAuto(m, {O[i].x, O[i].y, -hh}, {O[j].x, O[j].y, -hh}, {L[j].x, L[j].y, -zSide}, {L[i].x, L[i].y, -zSide});
            }
        }
    }

    // caps
    std::vector<Vec2> capPts; std::vector<int> capTris;
    bool capOk = triangulateLoops(insetLoops, capPts, capTris);
    if (!capOk) return m;
    int expected = 0;
    for (auto& l : insetLoops) expected += (int)l.size();
    if ((int)capPts.size() != expected) return m;
    auto addCap = [&](float z, float nz, bool front) {
        uint32_t base = (uint32_t)m.verts.size();
        for (auto& p : capPts) m.verts.push_back({{p.x, p.y, z}, {0, 0, nz}, {p.x * 0.5f + 0.5f, p.y * 0.5f + 0.5f}});
        for (size_t t = 0; t + 2 < capTris.size(); t += 3) {
            uint32_t a = base + (uint32_t)capTris[t], b = base + (uint32_t)capTris[t + 1], c = base + (uint32_t)capTris[t + 2];
            if (front) m.indices.insert(m.indices.end(), {a, b, c});
            else m.indices.insert(m.indices.end(), {a, c, b});
        }
    };
    addCap(hh, 1.0f, true);
    addCap(-hh, -1.0f, false);
    m.computeBounds();
    return m;
}

Mesh makeLathe(const std::vector<Vec2>& profileIn, int segments, bool smooth) {
    Mesh m;
    if (profileIn.size() < 2) return m;
    segments = std::max(3, segments);
    std::vector<Vec2> prof{profileIn.begin(), profileIn.end()};
    // remove consecutive duplicates
    {
        std::vector<Vec2> cleaned;
        for (auto& p : prof) if (cleaned.empty() || !ptEq2(p, cleaned.back(), 1e-7f)) cleaned.push_back(p);
        prof.swap(cleaned);
        if (prof.size() >= 2 && ptEq2(prof.front(), prof.back(), 1e-7f)) prof.pop_back();
    }
    if (prof.size() < 2) return m;
    // orient: outer surface goes "upward" so that closed signed area in (r, y) is positive
    float area = 0.0f;
    for (size_t i = 0; i < prof.size(); i++) {
        const Vec2& a = prof[i]; const Vec2& b = prof[(i + 1) % prof.size()];
        area += a.x * b.y - b.x * a.y;
    }
    if (area < 0.0f) std::reverse(prof.begin(), prof.end());
    int np = (int)prof.size();
    // segment normals in (r,y): (dy, -dr)
    std::vector<Vec2> segN(np - 1, Vec2{0, 0});
    std::vector<float> arc(np, 0.0f);
    for (int k = 0; k < np - 1; k++) {
        float dr = prof[k + 1].x - prof[k].x, dy = prof[k + 1].y - prof[k].y;
        float len = std::sqrt(dr * dr + dy * dy);
        if (len > 1e-12f) segN[k] = Vec2{dy / len, -dr / len};
        arc[k + 1] = arc[k] + len;
    }
    float totalArc = std::max(1e-9f, arc.back());
    for (auto& a : arc) a /= totalArc;

    auto ringPos = [&](int k, int j, float& outX, float& outY, float& outZ, float& c, float& s) {
        float a = (float)j / segments * 2.0f * PI;
        c = std::cos(a); s = std::sin(a);
        outX = prof[k].x * c; outY = prof[k].y; outZ = prof[k].x * s;
    };

    if (smooth) {
        int stride = segments + 1;
        for (int k = 0; k < np; k++) {
            Vec2 n2;
            if (k == 0) n2 = segN[0];
            else if (k == np - 1) n2 = segN[np - 2];
            else {
                n2 = Vec2{segN[k - 1].x + segN[k].x, segN[k - 1].y + segN[k].y};
                float l = std::sqrt(n2.x * n2.x + n2.y * n2.y);
                if (l < 1e-9f) n2 = segN[k]; else { n2.x /= l; n2.y /= l; }
            }
            for (int j = 0; j <= segments; j++) {
                float x, y, z, c, s;
                ringPos(k, j, x, y, z, c, s);
                m.verts.push_back({{x, y, z}, normalize(Vec3{n2.x * c, n2.y, n2.x * s}), {(float)j / segments, arc[k]}});
            }
        }
        for (int k = 0; k < np - 1; k++) {
            bool zeroA = prof[k].x < 1e-7f, zeroB = prof[k + 1].x < 1e-7f;
            for (int j = 0; j < segments; j++) {
                uint32_t a = (uint32_t)(k * stride + j), b = a + stride, a1 = a + 1, b1 = b + 1;
                // quad order: (k,j), (k+1,j), (k+1,j+1), (k,j+1)
                if (!zeroA) m.indices.insert(m.indices.end(), {a, b, b1});
                if (!zeroB) m.indices.insert(m.indices.end(), {a, b1, a1});
            }
        }
    } else {
        for (int k = 0; k < np - 1; k++) {
            for (int j = 0; j < segments; j++) {
                float x0, y0, z0, c0, s0, x1, y1, z1, c1, s1, x2, y2, z2, c2, s2, x3, y3, z3, c3, s3;
                ringPos(k, j, x0, y0, z0, c0, s0);
                ringPos(k + 1, j, x1, y1, z1, c1, s1);
                ringPos(k + 1, j + 1, x2, y2, z2, c2, s2);
                ringPos(k, j + 1, x3, y3, z3, c3, s3);
                Vec3 a{x0, y0, z0}, b{x1, y1, z1}, cc{x2, y2, z2}, d{x3, y3, z3};
                float u0 = (float)j / segments, u1 = (float)(j + 1) / segments, v0 = arc[k], v1 = arc[k + 1];
                addFlatTriAuto(m, a, b, cc, {u0, v0}, {u0, v1}, {u1, v1});
                addFlatTriAuto(m, a, cc, d, {u0, v0}, {u1, v1}, {u1, v0});
            }
        }
    }
    m.computeBounds();
    return m;
}

namespace {

Vec3 rotateAround(const Vec3& v, const Vec3& axis, float rad) {
    float c = std::cos(rad), s = std::sin(rad);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0f - c));
}

}  // namespace

Mesh makeSweep(const std::vector<Vec3>& ptsIn, float radius, int segments, bool closed, bool caps) {
    Mesh m;
    std::vector<Vec3> P;
    for (auto& p : ptsIn) if (P.empty() || length(p - P.back()) > 1e-7f) P.push_back(p);
    if (P.size() >= 2 && closed && length(P.front() - P.back()) < 1e-7f) P.pop_back();
    int mp = (int)P.size();
    if (mp < 2 || radius <= 0.0f) return m;
    segments = std::max(3, segments);
    int nRings = closed ? mp + 1 : mp;
    auto at = [&](int k) -> const Vec3& { return P[((k % mp) + mp) % mp]; };

    // tangents
    std::vector<Vec3> T(nRings);
    for (int k = 0; k < nRings; k++) {
        Vec3 t;
        if (closed) t = at(k + 1) - at(k - 1);
        else if (k == 0) t = at(1) - at(0);
        else if (k == nRings - 1) t = at(mp - 1) - at(mp - 2);
        else t = at(k + 1) - at(k - 1);
        T[k] = normalize(t);
        if (length(T[k]) < 0.5f) T[k] = (k > 0) ? T[k - 1] : Vec3{0, 1, 0};
    }
    // parallel transport frame
    std::vector<Vec3> U(nRings), V(nRings);
    Vec3 ref = std::fabs(T[0].y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    U[0] = normalize(cross(T[0], ref));
    V[0] = cross(T[0], U[0]);
    for (int k = 1; k < nRings; k++) {
        U[k] = U[k - 1]; V[k] = V[k - 1];
        Vec3 axis = cross(T[k - 1], T[k]);
        float sl = length(axis), c = dot(T[k - 1], T[k]);
        if (sl > 1e-7f) {
            axis = axis / sl;
            float ang = std::atan2(sl, c);
            U[k] = rotateAround(U[k], axis, ang);
            V[k] = rotateAround(V[k], axis, ang);
        }
        // re-orthogonalize
        U[k] = normalize(U[k] - T[k] * dot(U[k], T[k]));
        V[k] = cross(T[k], U[k]);
    }
    if (closed) {
        // distribute closure twist so the duplicated last ring matches ring 0
        Vec3 Tt = T[0];
        Vec3 Ue = normalize(U[mp] - Tt * dot(U[mp], Tt));
        float ang = std::atan2(dot(cross(Ue, U[0]), Tt), dot(Ue, U[0]));
        if (std::fabs(ang) > 1e-6f) {
            for (int k = 0; k <= mp; k++) {
                float a = ang * (float)k / (float)mp;
                U[k] = rotateAround(U[k], T[k], a);
                V[k] = cross(T[k], U[k]);
            }
        }
    }

    // side surface
    int stride = segments + 1;
    float vTot = 0.0f;
    std::vector<float> vCoord(nRings, 0.0f);
    for (int k = 1; k < nRings; k++) { vTot += length(at(k) - at(k - 1)); vCoord[k] = vTot; }
    if (vTot < 1e-9f) vTot = 1.0f;
    for (int k = 0; k < nRings; k++) {
        for (int j = 0; j <= segments; j++) {
            float a = (float)j / segments * 2.0f * PI;
            Vec3 nrm = U[k] * std::cos(a) + V[k] * std::sin(a);
            Vec3 pos = at(k) + nrm * radius;
            m.verts.push_back({pos, nrm, {(float)j / segments, vCoord[k] / vTot}});
        }
    }
    int ringCount = closed ? mp : nRings - 1;
    for (int k = 0; k < ringCount; k++) {
        for (int j = 0; j < segments; j++) {
            uint32_t a = (uint32_t)(k * stride + j), a1 = a + 1, b = a + stride, b1 = b + 1;
            m.indices.insert(m.indices.end(), {a, a1, b, a1, b1, b});
        }
    }
    // caps for open paths
    if (!closed && caps) {
        auto addCap = [&](int k, bool startCap) {
            Vec3 dir = T[k] * (startCap ? -1.0f : 1.0f);
            uint32_t center = (uint32_t)m.verts.size();
            m.verts.push_back({at(k), dir, {0.5f, 0.5f}});
            uint32_t ringStart = (uint32_t)m.verts.size();
            for (int j = 0; j <= segments; j++) {
                float a = (float)j / segments * 2.0f * PI;
                Vec3 off = (U[k] * std::cos(a) + V[k] * std::sin(a)) * radius;
                m.verts.push_back({at(k) + off, dir, {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
            }
            for (int j = 0; j < segments; j++) {
                if (startCap) m.indices.insert(m.indices.end(), {center, ringStart + j + 1, ringStart + j});
                else m.indices.insert(m.indices.end(), {center, ringStart + j, ringStart + j + 1});
            }
        };
        addCap(0, true);
        addCap(nRings - 1, false);
    }
    m.computeBounds();
    return m;
}

Mesh makeHelix(float radius, float tube, float height, float coils, int segments, int pointsPerCoil) {
    radius = std::max(1e-4f, radius);
    tube = std::max(1e-4f, tube);
    coils = clampf(coils, 0.05f, 1000.0f);
    pointsPerCoil = std::max(4, std::min(128, pointsPerCoil));
    int steps = (int)std::lround(coils * pointsPerCoil);
    steps = std::max(4, std::min(8192, steps));
    std::vector<Vec3> pts;
    pts.reserve(steps + 1);
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float a = t * coils * 2.0f * PI;
        pts.push_back({radius * std::cos(a), -height * 0.5f + height * t, radius * std::sin(a)});
    }
    return makeSweep(pts, tube, segments, false, true);
}

}  // namespace sf
