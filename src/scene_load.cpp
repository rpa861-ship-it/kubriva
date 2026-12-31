// SceneForge — declarative scene loader + strict validation with helpful errors
#include "scene.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <functional>
#include <algorithm>
#include <cmath>

namespace sf {

static const char* typeName(const Json& j) {
    switch (j.type) {
        case Json::Null: return "null";
        case Json::Bool: return "boolean";
        case Json::Number: return "number";
        case Json::String: return "string";
        case Json::Array: return "array";
        case Json::Object: return "object";
    }
    return "?";
}

struct ColorName { const char* name; const char* hex; };
static const ColorName kColors[] = {
    {"black", "#000000"}, {"white", "#ffffff"}, {"red", "#ff0000"}, {"green", "#008000"},
    {"lime", "#00ff00"}, {"blue", "#0000ff"}, {"yellow", "#ffff00"}, {"orange", "#ffa500"},
    {"purple", "#800080"}, {"pink", "#ffc0cb"}, {"gray", "#808080"}, {"grey", "#808080"},
    {"cyan", "#00ffff"}, {"magenta", "#ff00ff"}, {"brown", "#8b4513"}, {"navy", "#000080"},
    {"teal", "#008080"}, {"olive", "#808000"}, {"maroon", "#800000"}, {"silver", "#c0c0c0"},
    {"gold", "#ffd700"}, {"skyblue", "#87ceeb"}, {"darkgray", "#404040"}, {"darkgrey", "#404040"},
    {"lightgray", "#d3d3d3"}, {"lightgrey", "#d3d3d3"}, {"darkgreen", "#006400"}, {"darkblue", "#00008b"},
    {"darkred", "#8b0000"}, {"coral", "#ff7f50"}, {"salmon", "#fa8072"}, {"violet", "#ee82ee"},
    {"indigo", "#4b0082"}, {"turquoise", "#40e0d0"}, {"beige", "#f5f5dc"}, {"tan", "#d2b48c"},
    {"chocolate", "#d2691e"}, {"crimson", "#dc143c"}, {"orchid", "#da70d6"}, {"khaki", "#f0e68c"},
    {"lavender", "#e6e6fa"}, {"plum", "#dda0dd"}, {"wheat", "#f5deb3"}, {"mintcream", "#f5fffa"},
    {"crimsonred", "#dc143c"}, {"steelblue", "#4682b4"}, {"tomato", "#ff6347"}, {"slategray", "#708090"},
    {"dimgray", "#696969"}, {"midnightblue", "#191970"}, {"forestgreen", "#228b22"}, {"seagreen", "#2e8b57"},
    {"aqua", "#00ffff"}, {"fuchsia", "#ff00ff"}, {"lightblue", "#add8e6"}, {"lightgreen", "#90ee90"},
    {"lightyellow", "#ffffe0"}, {"lightpink", "#ffb6c1"}, {"darkorange", "#ff8c00"}, {"darkviolet", "#9400d3"},
    {"darkcyan", "#008b8b"}, {"darkmagenta", "#8b008b"}, {"snow", "#fffafa"}, {"ivory", "#fffff0"},
    {"azure", "#f0ffff"}, {"linen", "#faf0e6"}, {"peru", "#cd853f"}, {"sienna", "#a0522d"},
};

static bool parseHexColor(const std::string& hex, Vec3& outLinear) {
    std::string h = hex;
    if (h.empty() || h[0] != '#') return false;
    h = h.substr(1);
    if (h.size() == 3) h = std::string{h[0], h[0], h[1], h[1], h[2], h[2]};
    if (h.size() != 6) return false;
    auto hv = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    int v[6];
    for (int i = 0; i < 6; i++) { v[i] = hv(h[i]); if (v[i] < 0) return false; }
    float r = (v[0] * 16 + v[1]) / 255.0f, g = (v[2] * 16 + v[3]) / 255.0f, b = (v[4] * 16 + v[5]) / 255.0f;
    outLinear = srgbToLinear(Vec3{r, g, b});
    return true;
}

static std::string lowerStr(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Parse a color (sRGB in, linear out). Accepts "#rrggbb", "#rgb", color names, [r,g,b] in 0..1.
static bool parseColorValue(const Json& j, Vec3& outLinear, std::string& msg) {
    if (j.type == Json::String) {
        std::string s = j.str;
        // trim
        size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
        s = (a == std::string::npos) ? "" : s.substr(a, b - a + 1);
        std::string low = lowerStr(s);
        for (const auto& c : kColors) {
            if (low == c.name) { parseHexColor(c.hex, outLinear); return true; }
        }
        if (parseHexColor(s, outLinear)) return true;
        msg = "invalid color '" + j.str + "' (expected \"#rrggbb\", \"#rgb\", a color name like \"orange\", or [r,g,b] in 0..1)";
        return false;
    }
    if (j.type == Json::Number) {
        double v = j.num;
        if (v < 0 || v > 1) { msg = "color number must be in 0..1 (grayscale)"; return false; }
        outLinear = srgbToLinear(Vec3{(float)v, (float)v, (float)v});
        return true;
    }
    if (j.type == Json::Array) {
        if (j.arr.size() != 3) { msg = "color array must have exactly 3 numbers [r,g,b] in 0..1 (got " + std::to_string(j.arr.size()) + ")"; return false; }
        float c[3];
        for (int i = 0; i < 3; i++) {
            if (!j.arr[i].isNumber()) { msg = "color component [" + std::to_string(i) + "] must be a number"; return false; }
            if (j.arr[i].num < 0 || j.arr[i].num > 1) {
                msg = "color component [" + std::to_string(i) + "] is " + std::to_string(j.arr[i].num) +
                      " but must be in 0..1 (for 0..255 values use \"#rrggbb\")";
                return false;
            }
            c[i] = (float)j.arr[i].num;
        }
        outLinear = srgbToLinear(Vec3{c[0], c[1], c[2]});
        return true;
    }
    msg = std::string("expected a color (\"#rrggbb\", color name, or [r,g,b]), got ") + typeName(j);
    return false;
}

struct Loader {
    Scene scene;
    std::vector<Diagnostic> diags;
    int errors = 0, warnings = 0;
    std::map<std::string, int> idMap;
    std::vector<std::pair<int, std::string>> pendingParents;  // (nodeIdx, parentId)
    std::vector<std::string> pendingParentPaths;
    int autoNodeId = 0, autoLightId = 0;

    void err(const std::string& path, const std::string& msg) {
        diags.push_back({true, path, msg});
        errors++;
    }
    void warn(const std::string& path, const std::string& msg) {
        diags.push_back({false, path, msg});
        warnings++;
    }

    // hints: (field name, fully qualified suggestion) for fields that belong to a nested object
    // (e.g. "color" on a node -> "material.color").
    bool checkKeys(const Json& obj, const std::string& path, const std::vector<std::string>& allowed,
                   const std::vector<std::pair<std::string, std::string>>& hints = {}) {
        if (!obj.isObject()) return false;
        bool ok = true;
        for (auto& kv : obj.obj) {
            const std::string& k = kv.first;
            if (k.empty()) continue;
            if (k[0] == '$' || k[0] == '_' || k == "description" || k == "comment" || k == "title") continue;
            if (std::find(allowed.begin(), allowed.end(), k) != allowed.end()) continue;
            std::string sug = closestMatch(k, allowed, 3);
            if (!hints.empty()) {
                std::vector<std::string> hk;
                for (auto& h : hints) hk.push_back(h.first);
                std::string hs = closestMatch(k, hk, 3);
                if (!hs.empty()) {
                    for (auto& h : hints) if (h.first == hs) { sug = h.second; break; }
                }
            }
            err(path.empty() ? k : path + "." + k,
                "unknown field '" + k + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)"));
            ok = false;
        }
        return ok;
    }

    // ---------- scalar/vector helpers ----------
    bool getNumber(const Json& j, const std::string& path, float& out, float lo, float hi) {
        if (!j.isNumber()) { err(path, std::string("expected a number, got ") + typeName(j)); return false; }
        double v = j.num;
        if (v < lo || v > hi) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "value %.6g is out of range [%.6g, %.6g]", v, (double)lo, (double)hi);
            err(path, buf);
            return false;
        }
        out = (float)v;
        return true;
    }
    bool getInt(const Json& j, const std::string& path, int& out, int lo, int hi) {
        if (!j.isNumber()) { err(path, std::string("expected an integer, got ") + typeName(j)); return false; }
        double v = j.num;
        if (v != std::floor(v)) { err(path, "expected an integer, got " + std::to_string(v)); return false; }
        if (v < lo || v > hi) {
            err(path, "value " + std::to_string((long long)v) + " is out of range [" + std::to_string(lo) + ", " + std::to_string(hi) + "]");
            return false;
        }
        out = (int)v;
        return true;
    }
    bool getVec3(const Json& j, const std::string& path, Vec3& out, bool allowScalar) {
        if (j.isNumber()) {
            if (!allowScalar) { err(path, "expected an array of 3 numbers [x,y,z], got a single number"); return false; }
            out = Vec3{(float)j.num, (float)j.num, (float)j.num};
            return true;
        }
        if (!j.isArray()) { err(path, std::string("expected an array of 3 numbers [x,y,z], got ") + typeName(j)); return false; }
        if (j.arr.size() != 3) {
            err(path, "expected 3 numbers [x,y,z], got " + std::to_string(j.arr.size()) + " element(s)");
            return false;
        }
        float c[3];
        bool ok = true;
        for (int i = 0; i < 3; i++) {
            if (!j.arr[i].isNumber()) { err(path + "[" + std::to_string(i) + "]", std::string("expected a number, got ") + typeName(j.arr[i])); ok = false; c[i] = 0; }
            else c[i] = (float)j.arr[i].num;
        }
        if (!ok) return false;
        out = Vec3{c[0], c[1], c[2]};
        return true;
    }
    bool getColor(const Json& j, const std::string& path, Vec3& outLinear) {
        std::string msg;
        if (!parseColorValue(j, outLinear, msg)) { err(path, msg); return false; }
        return true;
    }

    std::string uniquifyId(const std::string& base, const std::string& path, bool warnOnDup) {
        if (base.empty()) return "";
        if (!idMap.count(base)) return base;
        if (warnOnDup) err(path, "duplicate node id '" + base + "' (ids must be unique)");
        for (int n = 2; n < 100000; n++) {
            std::string cand = base + "_" + std::to_string(n);
            if (!idMap.count(cand)) return cand;
        }
        return base + "_x";
    }

    // ---------- render ----------
    void parseRender(const Json& j, const std::string& p) {
        if (!j.isObject()) { err(p, std::string("expected an object, got ") + typeName(j)); return; }
        checkKeys(j, p, {"width", "height", "background", "ssaa", "shadows", "ambient", "exposure", "environment", "envIntensity"});
        RenderSettings& r = scene.render;
        if (const Json* v = j.get("width")) getInt(*v, p + ".width", r.width, 16, 4096);
        if (const Json* v = j.get("height")) getInt(*v, p + ".height", r.height, 16, 4096);
        if (const Json* v = j.get("ssaa")) getInt(*v, p + ".ssaa", r.ssaa, 1, 4);
        if (const Json* v = j.get("shadows")) {
            if (!v->isBool()) err(p + ".shadows", std::string("expected true/false, got ") + typeName(*v));
            else r.shadows = v->b;
        }
        if (const Json* v = j.get("exposure")) getNumber(*v, p + ".exposure", r.exposure, 0.02f, 20.0f);
        if (const Json* v = j.get("environment")) {
            if (!v->isBool()) err(p + ".environment", std::string("expected true/false, got ") + typeName(*v));
            else r.environment = v->b;
        }
        if (const Json* v = j.get("envIntensity")) getNumber(*v, p + ".envIntensity", r.envIntensity, 0.0f, 10.0f);
        if (const Json* bg = j.get("background")) {
            if (bg->isObject()) {
                checkKeys(*bg, p + ".background", {"top", "bottom"});
                Vec3 top = r.background, bottom{r.background.x * 0.3f, r.background.y * 0.3f, r.background.z * 0.3f};
                if (const Json* t = bg->get("top")) getColor(*t, p + ".background.top", top);
                if (const Json* b = bg->get("bottom")) getColor(*b, p + ".background.bottom", bottom);
                r.gradient = true;
                r.gradientTop = top;
                r.gradientBottom = bottom;
            } else {
                getColor(*bg, p + ".background", r.background);
                r.gradient = false;
            }
        }
        if (const Json* amb = j.get("ambient")) {
            if (amb->isObject()) {
                checkKeys(*amb, p + ".ambient", {"color", "intensity"});
                if (const Json* c = amb->get("color")) getColor(*c, p + ".ambient.color", r.ambient);
                if (const Json* i = amb->get("intensity")) getNumber(*i, p + ".ambient.intensity", r.ambientIntensity, 0.0f, 10.0f);
            } else {
                getColor(*amb, p + ".ambient", r.ambient);
            }
        }
    }

    void parseCamera(const Json& j, const std::string& p) {
        if (!j.isObject()) { err(p, std::string("expected an object, got ") + typeName(j)); return; }
        checkKeys(j, p, {"position", "target", "up", "fov", "near", "far"});
        CameraSettings& c = scene.camera;
        if (const Json* v = j.get("position")) {
            if (getVec3(*v, p + ".position", c.position, false)) c.autoFrame = false;
        }
        if (const Json* v = j.get("target")) {
            if (getVec3(*v, p + ".target", c.target, false)) c.targetSet = true;
        }
        if (const Json* v = j.get("up")) getVec3(*v, p + ".up", c.up, false);
        if (const Json* v = j.get("fov")) getNumber(*v, p + ".fov", c.fov, 1.0f, 179.0f);
        if (const Json* v = j.get("near")) { if (getNumber(*v, p + ".near", c.nearPlane, 0.0001f, 1e9f)) c.nearSet = true; }
        if (const Json* v = j.get("far")) { if (getNumber(*v, p + ".far", c.farPlane, 0.0001f, 1e9f)) c.farSet = true; }
        if (c.nearSet && c.farSet && c.nearPlane >= c.farPlane) err(p, "'near' must be less than 'far'");
        if (length(c.up) < 1e-6f) { err(p + ".up", "up vector must be non-zero"); c.up = {0, 1, 0}; }
    }

    // ---------- mesh ----------
    static bool polySelfIntersects(const std::vector<Vec2>& poly) {
        size_t n = poly.size();
        auto cr = [](const Vec2& a, const Vec2& b, const Vec2& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
        auto proper = [&](const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d) {
            float d1 = cr(a, b, c), d2 = cr(a, b, d), d3 = cr(c, d, a), d4 = cr(c, d, b);
            return ((d1 > 1e-9f && d2 < -1e-9f) || (d1 < -1e-9f && d2 > 1e-9f)) && ((d3 > 1e-9f && d4 < -1e-9f) || (d3 < -1e-9f && d4 > 1e-9f));
        };
        for (size_t i = 0; i < n; i++) {
            const Vec2& a = poly[i]; const Vec2& b = poly[(i + 1) % n];
            for (size_t j = i + 1; j < n; j++) {
                if (j == i || (j + 1) % n == i || (i + 1) % n == j) continue;
                if (proper(a, b, poly[j], poly[(j + 1) % n])) return true;
            }
        }
        return false;
    }
    bool parsePolygon2D(const Json& v, const std::string& p, std::vector<Vec2>& out, size_t minPts, size_t maxPts) {
        out.clear();
        if (!v.isArray()) { err(p, std::string("expected an array of [x, y] points, got ") + typeName(v)); return false; }
        if (v.arr.size() < minPts) { err(p, "expected at least " + std::to_string(minPts) + " [x, y] points, got " + std::to_string(v.arr.size())); return false; }
        if (v.arr.size() > maxPts) { err(p, "too many points (max " + std::to_string(maxPts) + ")"); return false; }
        for (size_t i = 0; i < v.arr.size(); i++) {
            const Json& q = v.arr[i];
            std::string qp = p + "[" + std::to_string(i) + "]";
            if (!q.isArray() || q.arr.size() != 2 || !q.arr[0].isNumber() || !q.arr[1].isNumber()) {
                err(qp, "each point must be [x, y] with numbers");
                return false;
            }
            float x = (float)q.arr[0].num, y = (float)q.arr[1].num;
            if (!std::isfinite(x) || !std::isfinite(y) || std::fabs(x) > 1e5f || std::fabs(y) > 1e5f) { err(qp, "point coordinates must be finite numbers in -1e5..1e5"); return false; }
            out.push_back({x, y});
        }
        return true;
    }
    bool parsePoints3D(const Json& v, const std::string& p, std::vector<Vec3>& out, size_t minPts, size_t maxPts) {
        out.clear();
        if (!v.isArray()) { err(p, std::string("expected an array of [x, y, z] points, got ") + typeName(v)); return false; }
        if (v.arr.size() < minPts) { err(p, "expected at least " + std::to_string(minPts) + " [x, y, z] points, got " + std::to_string(v.arr.size())); return false; }
        if (v.arr.size() > maxPts) { err(p, "too many points (max " + std::to_string(maxPts) + ")"); return false; }
        for (size_t i = 0; i < v.arr.size(); i++) {
            const Json& q = v.arr[i];
            std::string qp = p + "[" + std::to_string(i) + "]";
            if (!q.isArray() || q.arr.size() != 3 || !q.arr[0].isNumber() || !q.arr[1].isNumber() || !q.arr[2].isNumber()) {
                err(qp, "each point must be [x, y, z] with numbers");
                return false;
            }
            Vec3 pt{(float)q.arr[0].num, (float)q.arr[1].num, (float)q.arr[2].num};
            if (!std::isfinite(pt.x) || !std::isfinite(pt.y) || !std::isfinite(pt.z) || std::fabs(pt.x) > 1e5f || std::fabs(pt.y) > 1e5f || std::fabs(pt.z) > 1e5f) { err(qp, "point coordinates must be finite numbers in -1e5..1e5"); return false; }
            out.push_back(pt);
        }
        return true;
    }

    std::shared_ptr<Mesh> parseMesh(const Json& j, const std::string& p, bool& isPlane) {
        isPlane = false;
        static const std::vector<std::string> types = {"box", "sphere", "plane", "cylinder", "cone", "torus", "capsule",
                                                       "extrude", "lathe", "sweep", "helix"};
        static const char* kSupportedList = "box, sphere, plane, cylinder, cone, torus, capsule, extrude, lathe, sweep, helix";
        Json tmp;
        const Json* mj = &j;
        if (j.isString()) {
            tmp = Json::object();
            tmp.set("type", j.str);
            mj = &tmp;
        }
        if (!mj->isObject()) { err(p, std::string("expected a mesh object like {\"type\":\"box\",\"size\":1} or a mesh type name, got ") + typeName(*mj)); return nullptr; }
        const Json* tj = mj->get("type");
        if (!tj || !tj->isString()) { err(p + ".type", std::string("mesh requires 'type' (one of: ") + kSupportedList + ")"); return nullptr; }
        const std::string& type = tj->str;
        if (std::find(types.begin(), types.end(), type) == types.end()) {
            std::string sug = closestMatch(type, types, 3);
            err(p + ".type", "unknown mesh type '" + type + "' (supported: " + std::string(kSupportedList) + ")" + (sug.empty() ? "" : "; did you mean '" + sug + "'?"));
            return nullptr;
        }
        auto mesh = std::make_shared<Mesh>();
        if (type == "box") {
            checkKeys(*mj, p, {"type", "size"});
            Vec3 size{1, 1, 1};
            if (const Json* v = mj->get("size")) {
                if (getVec3(*v, p + ".size", size, true)) {
                    if (size.x <= 0.0001f || size.y <= 0.0001f || size.z <= 0.0001f) { err(p + ".size", "size components must be > 0"); size = {1, 1, 1}; }
                }
            }
            *mesh = makeBox(size);
        } else if (type == "sphere") {
            checkKeys(*mj, p, {"type", "radius", "segments", "rings"});
            float radius = 0.5f; int seg = 32, rings = 16;
            if (const Json* v = mj->get("radius")) getNumber(*v, p + ".radius", radius, 0.0001f, 1e5f);
            if (const Json* v = mj->get("segments")) getInt(*v, p + ".segments", seg, 3, 512);
            if (const Json* v = mj->get("rings")) getInt(*v, p + ".rings", rings, 2, 512);
            *mesh = makeSphere(radius, seg, rings);
        } else if (type == "plane") {
            checkKeys(*mj, p, {"type", "size"});
            isPlane = true;
            Vec2 size{1, 1};
            if (const Json* v = mj->get("size")) {
                if (v->isNumber()) { size = {(float)v->num, (float)v->num}; }
                else if (v->isArray() && v->arr.size() == 2 && v->arr[0].isNumber() && v->arr[1].isNumber()) { size = {(float)v->arr[0].num, (float)v->arr[1].num}; }
                else err(p + ".size", "plane size must be a number or [width, depth]");
            }
            if (size.x <= 0.0001f || size.y <= 0.0001f) { err(p + ".size", "plane size must be > 0"); size = {1, 1}; }
            *mesh = makePlane(size.x, size.y);
        } else if (type == "cylinder") {
            checkKeys(*mj, p, {"type", "radius", "radiusTop", "radiusBottom", "height", "segments", "caps"});
            float radius = 0.5f, rTop = 0.5f, rBot = 0.5f, height = 1.0f; int seg = 32; bool caps = true;
            if (const Json* v = mj->get("radius")) getNumber(*v, p + ".radius", radius, 0.0f, 1e5f);
            rTop = rBot = radius;
            if (const Json* v = mj->get("radiusTop")) getNumber(*v, p + ".radiusTop", rTop, 0.0f, 1e5f);
            if (const Json* v = mj->get("radiusBottom")) getNumber(*v, p + ".radiusBottom", rBot, 0.0f, 1e5f);
            if (const Json* v = mj->get("height")) getNumber(*v, p + ".height", height, 0.0001f, 1e5f);
            if (const Json* v = mj->get("segments")) getInt(*v, p + ".segments", seg, 3, 512);
            if (const Json* v = mj->get("caps")) { if (v->isBool()) caps = v->b; else err(p + ".caps", "expected true/false"); }
            if (rTop <= 0.0f && rBot <= 0.0f) { err(p, "cylinder needs radius > 0"); rTop = rBot = 0.5f; }
            *mesh = makeCylinder(rTop, rBot, height, seg, caps);
        } else if (type == "cone") {
            checkKeys(*mj, p, {"type", "radius", "height", "segments"});
            float radius = 0.5f, height = 1.0f; int seg = 32;
            if (const Json* v = mj->get("radius")) getNumber(*v, p + ".radius", radius, 0.0001f, 1e5f);
            if (const Json* v = mj->get("height")) getNumber(*v, p + ".height", height, 0.0001f, 1e5f);
            if (const Json* v = mj->get("segments")) getInt(*v, p + ".segments", seg, 3, 512);
            *mesh = makeCone(radius, height, seg);
        } else if (type == "torus") {
            checkKeys(*mj, p, {"type", "radius", "tube", "segments", "tubeSegments"});
            float radius = 1.0f, tube = 0.3f; int seg = 32, tseg = 16;
            if (const Json* v = mj->get("radius")) getNumber(*v, p + ".radius", radius, 0.0001f, 1e5f);
            if (const Json* v = mj->get("tube")) getNumber(*v, p + ".tube", tube, 0.0001f, 1e5f);
            if (const Json* v = mj->get("segments")) getInt(*v, p + ".segments", seg, 3, 256);
            if (const Json* v = mj->get("tubeSegments")) getInt(*v, p + ".tubeSegments", tseg, 3, 256);
            *mesh = makeTorus(radius, tube, seg, tseg);
        } else if (type == "capsule") {
            checkKeys(*mj, p, {"type", "radius", "height", "segments", "capSegments"});
            float radius = 0.3f, height = 1.6f; int seg = 24, cseg = 8;
            if (const Json* v = mj->get("radius")) getNumber(*v, p + ".radius", radius, 0.0001f, 1e5f);
            if (const Json* v = mj->get("height")) getNumber(*v, p + ".height", height, 0.0001f, 1e5f);
            if (const Json* v = mj->get("segments")) getInt(*v, p + ".segments", seg, 3, 256);
            if (const Json* v = mj->get("capSegments")) getInt(*v, p + ".capSegments", cseg, 1, 64);
            if (height < 2.0f * radius) {
                warn(p + ".height", "capsule height (" + std::to_string(height) + ") < 2*radius; clamped to " + std::to_string(2.0f * radius));
                height = 2.0f * radius;
            }
            *mesh = makeCapsule(radius, height, seg, cseg);
        } else if (type == "extrude") {
            checkKeys(*mj, p, {"type", "points", "holes", "depth", "bevel"});
            std::vector<Vec2> outer;
            std::vector<std::vector<Vec2>> holes;
            float depth = 1.0f, bevel = 0.0f;
            const Json* ptsJ = mj->get("points");
            bool ok = true;
            if (!ptsJ) { err(p + ".points", "extrude requires 'points': a polygon as an array of [x, y] pairs"); ok = false; }
            else ok = parsePolygon2D(*ptsJ, p + ".points", outer, 3, 2048);
            if (const Json* hj = mj->get("holes")) {
                if (!hj->isArray()) { err(p + ".holes", std::string("expected an array of polygons (each an array of [x, y] points), got ") + typeName(*hj)); ok = false; }
                else {
                    for (size_t hi = 0; hi < hj->arr.size(); hi++) {
                        std::vector<Vec2> hole;
                        if (!parsePolygon2D(hj->arr[hi], p + ".holes[" + std::to_string(hi) + "]", hole, 3, 2048)) { ok = false; continue; }
                        holes.push_back(std::move(hole));
                    }
                }
            }
            if (const Json* v = mj->get("depth")) { if (!getNumber(*v, p + ".depth", depth, 0.0001f, 1e5f)) ok = false; }
            if (const Json* v = mj->get("bevel")) { if (!getNumber(*v, p + ".bevel", bevel, 0.0f, 1e5f)) ok = false; }
            if (ok) {
                float area = 0.0f;
                for (size_t i = 0; i < outer.size(); i++) { const Vec2& a = outer[i]; const Vec2& b = outer[(i + 1) % outer.size()]; area += a.x * b.y - b.x * a.y; }
                if (std::fabs(area) * 0.5f < 1e-9f) { err(p + ".points", "extrude polygon has zero area"); ok = false; }
                else if (polySelfIntersects(outer)) { err(p + ".points", "extrude polygon is self-intersecting; use a simple (non-crossing) outline"); ok = false; }
            }
            for (size_t hi = 0; ok && hi < holes.size(); hi++) {
                std::string hp = p + ".holes[" + std::to_string(hi) + "]";
                float ha = 0.0f;
                for (size_t i = 0; i < holes[hi].size(); i++) { const Vec2& a = holes[hi][i]; const Vec2& b = holes[hi][(i + 1) % holes[hi].size()]; ha += a.x * b.y - b.x * a.y; }
                if (std::fabs(ha) * 0.5f < 1e-9f) { err(hp, "hole polygon has zero area"); ok = false; }
                else if (polySelfIntersects(holes[hi])) { err(hp, "hole polygon is self-intersecting"); ok = false; }
            }
            if (ok && bevel > 0.0f) {
                float minX = outer[0].x, maxX = outer[0].x, minY = outer[0].y, maxY = outer[0].y;
                for (auto& q : outer) { minX = std::min(minX, q.x); maxX = std::max(maxX, q.x); minY = std::min(minY, q.y); maxY = std::max(maxY, q.y); }
                float minDim = std::min(maxX - minX, maxY - minY);
                float lim = std::min(depth * 0.45f, minDim * 0.2f);
                if (bevel > lim) {
                    warn(p + ".bevel", "bevel " + std::to_string(bevel) + " is too large for this shape; clamped to " + std::to_string(lim));
                    bevel = std::max(0.0f, lim);
                }
            }
            if (ok) {
                *mesh = makeExtrude(outer, holes, depth, bevel);
                if (mesh->verts.empty() || mesh->indices.empty()) {
                    err(p, "extrude failed to triangulate the polygon (check that holes lie fully inside the outline and do not intersect each other)");
                    return nullptr;
                }
            }
        } else if (type == "lathe") {
            checkKeys(*mj, p, {"type", "profile", "segments", "smooth"});
            int seg = 32; bool smooth = true;
            std::vector<Vec2> prof;
            const Json* pj = mj->get("profile");
            bool ok = true;
            if (!pj) { err(p + ".profile", "lathe requires 'profile': an array of [radius, y] points"); ok = false; }
            else if (!parsePolygon2D(*pj, p + ".profile", prof, 2, 1024)) ok = false;
            for (size_t i = 0; ok && i < prof.size(); i++) {
                if (prof[i].x < 0.0f) { err(p + ".profile[" + std::to_string(i) + "]", "lathe profile radius must be >= 0"); ok = false; }
            }
            if (ok) {
                bool anyR = false;
                for (auto& q : prof) if (q.x > 1e-7f) anyR = true;
                if (!anyR) { err(p + ".profile", "lathe profile needs at least one point with radius > 0"); ok = false; }
            }
            if (const Json* v = mj->get("segments")) { if (!getInt(*v, p + ".segments", seg, 3, 256)) ok = false; }
            if (const Json* v = mj->get("smooth")) {
                if (v->isBool()) smooth = v->b; else { err(p + ".smooth", "expected true/false"); ok = false; }
            }
            if (ok) *mesh = makeLathe(prof, seg, smooth);
        } else if (type == "sweep") {
            checkKeys(*mj, p, {"type", "points", "radius", "segments", "closed", "caps"});
            std::vector<Vec3> pts;
            float radius = 0.1f; int seg = 16; bool closed = false, caps = true;
            bool ok = true;
            const Json* pj = mj->get("points");
            if (!pj) { err(p + ".points", "sweep requires 'points': an array of [x, y, z] points"); ok = false; }
            else if (!parsePoints3D(*pj, p + ".points", pts, 2, 4096)) ok = false;
            if (const Json* v = mj->get("radius")) { if (!getNumber(*v, p + ".radius", radius, 0.0001f, 1e4f)) ok = false; }
            if (const Json* v = mj->get("segments")) { if (!getInt(*v, p + ".segments", seg, 3, 128)) ok = false; }
            if (const Json* v = mj->get("closed")) { if (v->isBool()) closed = v->b; else { err(p + ".closed", "expected true/false"); ok = false; } }
            if (const Json* v = mj->get("caps")) { if (v->isBool()) caps = v->b; else { err(p + ".caps", "expected true/false"); ok = false; } }
            if (ok) {
                // reject consecutive duplicate points (degenerate path)
                std::vector<Vec3> clean;
                for (auto& q : pts) if (clean.empty() || length(q - clean.back()) > 1e-6f) clean.push_back(q);
                if (clean.size() < 2) { err(p + ".points", "sweep path needs at least 2 distinct consecutive points"); ok = false; }
                else *mesh = makeSweep(clean, radius, seg, closed, caps);
            }
        } else if (type == "helix") {
            checkKeys(*mj, p, {"type", "radius", "tube", "height", "coils", "segments", "pointsPerCoil"});
            float radius = 0.3f, tube = 0.04f, height = 1.0f, coils = 6.0f;
            int seg = 8, ppc = 16;
            bool ok = true;
            if (const Json* v = mj->get("radius")) { if (!getNumber(*v, p + ".radius", radius, 0.0001f, 1e4f)) ok = false; }
            if (const Json* v = mj->get("tube")) { if (!getNumber(*v, p + ".tube", tube, 0.0001f, 1e4f)) ok = false; }
            if (const Json* v = mj->get("height")) { if (!getNumber(*v, p + ".height", height, 0.0001f, 1e4f)) ok = false; }
            if (const Json* v = mj->get("coils")) { if (!getNumber(*v, p + ".coils", coils, 0.05f, 500.0f)) ok = false; }
            if (const Json* v = mj->get("segments")) { if (!getInt(*v, p + ".segments", seg, 3, 64)) ok = false; }
            if (const Json* v = mj->get("pointsPerCoil")) { if (!getInt(*v, p + ".pointsPerCoil", ppc, 4, 128)) ok = false; }
            if (ok && height / coils < 2.0f * tube) warn(p, "helix wire may overlap between coils (height/coils < 2*tube)");
            if (ok) *mesh = makeHelix(radius, tube, height, coils, seg, ppc);
        }
        return mesh;
    }

    void parseMaterial(const Json& j, const std::string& p, Material& mat, bool defaultDoubleSided) {
        mat.doubleSided = defaultDoubleSided;
        if (!j.isObject()) { err(p, std::string("expected a material object, got ") + typeName(j)); return; }
        checkKeys(j, p, {"color", "emissive", "metallic", "roughness", "opacity", "doubleSided"});
        if (const Json* v = j.get("color")) getColor(*v, p + ".color", mat.color);
        if (const Json* v = j.get("emissive")) getColor(*v, p + ".emissive", mat.emissive);
        if (const Json* v = j.get("metallic")) getNumber(*v, p + ".metallic", mat.metallic, 0.0f, 1.0f);
        if (const Json* v = j.get("roughness")) getNumber(*v, p + ".roughness", mat.roughness, 0.02f, 1.0f);
        if (const Json* v = j.get("opacity")) getNumber(*v, p + ".opacity", mat.opacity, 0.0f, 1.0f);
        if (const Json* v = j.get("doubleSided")) {
            if (v->isBool()) mat.doubleSided = v->b;
            else err(p + ".doubleSided", std::string("expected true/false, got ") + typeName(*v));
        }
    }

    // Parses light fields into a node. topLevel is true for entries of the top-level "lights" array.
    void parseLight(const Json& j, const std::string& p, Node& node, bool topLevel) {
        if (!j.isObject()) { err(p, std::string("expected a light object, got ") + typeName(j)); return; }
        std::vector<std::string> allowed = {"type", "color", "intensity", "shadow", "range", "direction", "angle", "penumbra"};
        if (topLevel) { allowed.push_back("position"); allowed.push_back("id"); }
        checkKeys(j, p, allowed);
        const Json* tj = j.get("type");
        if (!tj || !tj->isString()) { err(p + ".type", "light requires 'type': \"point\", \"directional\" or \"spot\""); return; }
        if (tj->str == "point") node.lightType = LightType::Point;
        else if (tj->str == "directional") node.lightType = LightType::Directional;
        else if (tj->str == "spot") node.lightType = LightType::Spot;
        else {
            std::string sug = closestMatch(tj->str, {"point", "directional", "spot"}, 4);
            err(p + ".type", "unknown light type '" + tj->str + "' (supported: point, directional, spot)" + (sug.empty() ? "" : "; did you mean '" + sug + "'?"));
            return;
        }
        Vec3 col{1, 1, 1};
        if (const Json* v = j.get("color")) { if (getColor(*v, p + ".color", col)) node.lightColor = col; }
        if (const Json* v = j.get("intensity")) getNumber(*v, p + ".intensity", node.lightIntensity, 0.0f, 1000.0f);
        if (const Json* v = j.get("shadow")) {
            if (v->isBool()) node.lightShadow = v->b;
            else err(p + ".shadow", std::string("expected true/false, got ") + typeName(*v));
        }
        if (const Json* v = j.get("range")) {
            if (node.lightType == LightType::Directional) err(p + ".range", "'range' is only valid for point and spot lights");
            else getNumber(*v, p + ".range", node.lightRange, 0.0f, 1e9f);
        }
        if (node.lightType == LightType::Point) {
            if (j.has("direction")) err(p + ".direction", "'direction' is only valid for directional and spot lights; for point lights use 'position'");
            if (j.has("angle")) err(p + ".angle", "'angle' is only valid for spot lights");
            if (j.has("penumbra")) err(p + ".penumbra", "'penumbra' is only valid for spot lights");
        } else {
            node.lightDirection = {0, -1, 0};
            if (const Json* v = j.get("direction")) {
                Vec3 d;
                if (getVec3(*v, p + ".direction", d, false)) {
                    if (length(d) < 1e-6f) err(p + ".direction", "direction vector must be non-zero");
                    else node.lightDirection = normalize(d);
                }
            }
            if (node.lightType == LightType::Directional) {
                if (j.has("angle")) err(p + ".angle", "'angle' is only valid for spot lights");
                if (j.has("penumbra")) err(p + ".penumbra", "'penumbra' is only valid for spot lights");
            } else {
                if (const Json* v = j.get("angle")) getNumber(*v, p + ".angle", node.lightAngle, 1.0f, 90.0f);
                if (const Json* v = j.get("penumbra")) getNumber(*v, p + ".penumbra", node.lightPenumbra, 0.0f, 1.0f);
            }
        }
        if (topLevel && node.lightType != LightType::Directional) {
            if (const Json* v = j.get("position")) getVec3(*v, p + ".position", node.position, false);
            else node.position = {0, 3, 0};
        }
        if (!topLevel && j.has("position")) err(p + ".position", "light position inside a node is set via the node's 'position' field, not the light object");
    }

    // ---------- nodes ----------
    int addNode(const std::string& requestedId, const std::string& path, int parent, bool silentDupRename = false) {
        Node n;
        std::string id = requestedId;
        if (id.empty()) {
            do { id = "node_" + std::to_string(++autoNodeId); } while (idMap.count(id));
        } else if (idMap.count(id)) {
            if (silentDupRename) id = uniquifyId(id, path, false);
            else { err(path, "duplicate node id '" + id + "' (ids must be unique)"); id = uniquifyId(id, path, false); }
        }
        n.id = id;
        int idx = (int)scene.nodes.size();
        scene.nodes.push_back(n);
        idMap[id] = idx;
        if (parent >= 0) {
            scene.nodes[idx].parent = parent;
            scene.nodes[parent].children.push_back(idx);
        }
        return idx;
    }

    int parseNode(const Json& j, const std::string& p, int parent, bool inChildrenList) {
        if (!j.isObject()) { err(p, std::string("expected a node object, got ") + typeName(j)); return -1; }
        checkKeys(j, p, {"id", "parent", "children", "position", "rotation", "quaternion", "scale", "visible", "mesh", "material", "light", "gltf"},
                  {{"color", "material.color"}, {"emissive", "material.emissive"}, {"metallic", "material.metallic"},
                   {"roughness", "material.roughness"}, {"opacity", "material.opacity"}, {"doubleSided", "material.doubleSided"}});
        std::string requestedId;
        if (const Json* v = j.get("id")) {
            if (v->isString()) requestedId = v->str;
            else if (v->isNumber()) requestedId = v->dump();
            else err(p + ".id", std::string("expected a string, got ") + typeName(*v));
        }
        int idx = addNode(requestedId, p + ".id", parent);
        if (idx < 0) return -1;
        Node& node = scene.nodes[idx];

        if (const Json* v = j.get("position")) getVec3(*v, p + ".position", node.position, false);
        bool hasRot = false, hasQuat = false;
        if (const Json* v = j.get("rotation")) {
            Vec3 e;
            if (getVec3(*v, p + ".rotation", e, false)) { node.rotation = Quat::fromEulerDeg(e.x, e.y, e.z); hasRot = true; }
        }
        if (const Json* v = j.get("quaternion")) {
            hasQuat = true;
            if (v->isArray() && v->arr.size() == 4) {
                float q[4]; bool ok = true;
                for (int i = 0; i < 4; i++) { if (!v->arr[i].isNumber()) { err(p + ".quaternion[" + std::to_string(i) + "]", "expected a number"); ok = false; } else q[i] = (float)v->arr[i].num; }
                if (ok) {
                    Quat qq{q[0], q[1], q[2], q[3]};
                    if (std::fabs(std::sqrt(dot(qq, qq)) - 1.0f) > 0.02f) warn(p + ".quaternion", "quaternion is not normalized; normalizing");
                    node.rotation = qq.normalized();
                }
            } else err(p + ".quaternion", "expected [x,y,z,w] (4 numbers)");
        }
        if (hasRot && hasQuat) err(p, "specify either 'rotation' (euler degrees) or 'quaternion', not both");
        if (const Json* v = j.get("scale")) getVec3(*v, p + ".scale", node.scale, true);
        if (const Json* v = j.get("visible")) {
            if (v->isBool()) node.visible = v->b;
            else err(p + ".visible", std::string("expected true/false, got ") + typeName(*v));
        }
        if (inChildrenList && j.has("parent")) err(p + ".parent", "'parent' cannot be used for nodes nested inside 'children' (hierarchy is implied)");

        bool hasGltf = j.has("gltf");
        bool hasMesh = j.has("mesh");
        bool hasLight = j.has("light");
        if ((int)hasGltf + (int)hasMesh + (int)hasLight > 1) {
            err(p, "a node may have only one of: 'mesh', 'light', 'gltf' (use a parent node with 'gltf' and child nodes for extras)");
        }
        if (hasGltf) {
            const Json* g = j.get("gltf");
            std::string src;
            node.isGltfWrapper = true;
            if (g->isString()) src = g->str;
            else if (g->isObject()) {
                checkKeys(*g, p + ".gltf", {"src", "position", "rotation", "scale"});
                if (const Json* s = g->get("src")) { if (s->isString()) src = s->str; else err(p + ".gltf.src", "expected a path string"); }
                else err(p + ".gltf.src", "missing 'src' (path to a .glb file)");
                if (const Json* v = g->get("position")) { if (!j.has("position")) getVec3(*v, p + ".gltf.position", node.position, false); else err(p + ".gltf.position", "position already set on node"); }
                if (const Json* v = g->get("rotation")) {
                    Vec3 e;
                    if (!j.has("rotation") && !j.has("quaternion")) { if (getVec3(*v, p + ".gltf.rotation", e, false)) node.rotation = Quat::fromEulerDeg(e.x, e.y, e.z); }
                    else err(p + ".gltf.rotation", "rotation already set on node");
                }
                if (const Json* v = g->get("scale")) { if (!j.has("scale")) getVec3(*v, p + ".gltf.scale", node.scale, true); else err(p + ".gltf.scale", "scale already set on node"); }
            } else {
                err(p + ".gltf", "expected a path string (\"model.glb\") or an object {\"src\": \"model.glb\", \"position\": [...], \"scale\": ...}");
            }
            if (!src.empty()) {
                std::string full = src;
                if (!(src.size() > 1 && src[1] == ':') && src[0] != '/' && src[0] != '\\') {
                    full = scene.baseDir.empty() ? src : scene.baseDir + "/" + src;
                }
                std::vector<int> added;
                std::string gerr;
                if (!importGlbFile(full, scene, idx, added, gerr)) {
                    err(p + ".gltf", "failed to import '" + src + "': " + gerr);
                } else {
                    for (int a : added) {
                        std::string old = scene.nodes[a].id;
                        std::string fresh = old;
                        size_t k = 1;
                        while (idMap.count(fresh) && idMap[fresh] != a) { fresh = old + "_" + std::to_string(++k); }
                        if (fresh != old) scene.nodes[a].id = fresh;
                        idMap[fresh] = a;
                    }
                }
            }
        } else if (hasMesh) {
            bool isPlane = false;
            node.mesh = parseMesh(*j.get("mesh"), p + ".mesh", isPlane);
            node.material.doubleSided = isPlane;
            node.excludeFromAutoFrame = isPlane;
            if (const Json* m = j.get("material")) parseMaterial(*m, p + ".material", node.material, isPlane);
        } else if (j.has("material")) {
            err(p + ".material", "'material' requires 'mesh' on the same node");
        }

        if (hasLight) parseLight(*j.get("light"), p + ".light", node, false);

        if (const Json* v = j.get("parent")) {
            if (v->isString()) {
                pendingParents.push_back({idx, v->str});
                pendingParentPaths.push_back(p + ".parent");
            } else err(p + ".parent", std::string("expected a node id string, got ") + typeName(*v));
        }

        if (const Json* ch = j.get("children")) {
            if (!ch->isArray()) err(p + ".children", std::string("expected an array of nodes, got ") + typeName(*ch));
            else {
                for (size_t i = 0; i < ch->arr.size(); i++) {
                    parseNode(ch->arr[i], p + ".children[" + std::to_string(i) + "]", idx, true);
                }
            }
        }
        return idx;
    }

    // ---------- animation ----------
    void parseAnimations(const Json& j, const std::string& p) {
        if (!j.isObject()) { err(p, std::string("expected an object, got ") + typeName(j)); return; }
        checkKeys(j, p, {"clips", "autoplay", "timeline"});
        if (const Json* clipsJ = j.get("clips")) {
            if (!clipsJ->isObject()) err(p + ".clips", std::string("expected an object mapping clip names to clips, got ") + typeName(*clipsJ));
            else {
                for (auto& kv : clipsJ->obj) {
                    std::string cp = p + ".clips." + kv.first;
                    const Json& cj = kv.second;
                    Clip clip;
                    clip.name = kv.first;
                    if (!cj.isObject()) { err(cp, std::string("expected a clip object, got ") + typeName(cj)); continue; }
                    checkKeys(cj, cp, {"duration", "loop", "speed", "tracks"});
                    bool durationSet = false;
                    if (const Json* v = cj.get("duration")) {
                        if (v->isNumber() && v->num > 0 && v->num <= 86400) { clip.duration = (float)v->num; durationSet = true; }
                        else err(cp + ".duration", "duration must be a number > 0 (seconds)");
                    }
                    if (const Json* v = cj.get("loop")) {
                        if (v->isBool()) clip.loop = v->b ? LoopMode::Loop : LoopMode::Once;
                        else if (v->isString()) {
                            if (v->str == "loop") clip.loop = LoopMode::Loop;
                            else if (v->str == "once") clip.loop = LoopMode::Once;
                            else if (v->str == "pingpong") clip.loop = LoopMode::PingPong;
                            else err(cp + ".loop", "invalid loop mode '" + v->str + "' (expected true/false or \"loop\", \"once\", \"pingpong\")");
                        } else err(cp + ".loop", "loop must be true/false or \"loop\"/\"once\"/\"pingpong\"");
                    }
                    if (const Json* v = cj.get("speed")) getNumber(*v, cp + ".speed", clip.speed, -100.0f, 100.0f);
                    float maxKeyTime = 0.0f;
                    if (const Json* tracksJ = cj.get("tracks")) {
                        if (!tracksJ->isArray()) err(cp + ".tracks", std::string("expected an array of tracks, got ") + typeName(*tracksJ));
                        else {
                            for (size_t ti = 0; ti < tracksJ->arr.size(); ti++) {
                                std::string tp = cp + ".tracks[" + std::to_string(ti) + "]";
                                const Json& tj = tracksJ->arr[ti];
                                if (!tj.isObject()) { err(tp, std::string("expected a track object, got ") + typeName(tj)); continue; }
                                checkKeys(tj, tp, {"node", "property", "keys", "easing"});
                                AnimTrack tr;
                                bool trackOk = true;
                                const Json* nj = tj.get("node");
                                if (!nj || !nj->isString()) { err(tp + ".node", "track requires 'node' (an existing node id)"); trackOk = false; }
                                else {
                                    auto it = idMap.find(nj->str);
                                    if (it == idMap.end()) {
                                        std::vector<std::string> ids;
                                        for (auto& kv2 : idMap) ids.push_back(kv2.first);
                                        std::string sug = closestMatch(nj->str, ids, 3);
                                        err(tp + ".node", "unknown node '" + nj->str + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)"));
                                        trackOk = false;
                                    } else tr.node = it->second;
                                }
                                const Json* pj = tj.get("property");
                                if (!pj || !pj->isString()) { err(tp + ".property", "track requires 'property' (position, rotation, scale, color, emissive, opacity, intensity, visible)"); trackOk = false; }
                                else {
                                    std::string pn = pj->str;
                                    if (pn == "translation") pn = "position";  // glTF-style alias
                                    if (pn == "position") tr.prop = Property::Position;
                                    else if (pn == "rotation") tr.prop = Property::Rotation;
                                    else if (pn == "scale") tr.prop = Property::Scale;
                                    else if (pn == "color") tr.prop = Property::Color;
                                    else if (pn == "emissive") tr.prop = Property::Emissive;
                                    else if (pn == "opacity") tr.prop = Property::Opacity;
                                    else if (pn == "intensity") tr.prop = Property::Intensity;
                                    else if (pn == "visible" || pn == "visibility") tr.prop = Property::Visible;
                                    else {
                                        std::vector<std::string> props = {"position", "rotation", "scale", "color", "emissive", "opacity", "intensity", "visible"};
                                        std::string sug = closestMatch(pn, props, 3);
                                        err(tp + ".property", "unknown property '" + pj->str + "' (supported: position, rotation, scale, color, emissive, opacity, intensity, visible)" + (sug.empty() ? "" : "; did you mean '" + sug + "'?"));
                                        trackOk = false;
                                    }
                                }
                                int defaultEasing = EASE_LINEAR;
                                if (const Json* ej = tj.get("easing")) {
                                    if (ej->isString()) {
                                        int e = easingFromName(ej->str);
                                        if (e < 0) {
                                            auto names = easingNames();
                                            std::string sug = closestMatch(ej->str, names, 3);
                                            err(tp + ".easing", "unknown easing '" + ej->str + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)"));
                                        } else defaultEasing = e;
                                    } else err(tp + ".easing", "easing must be a string like \"easeInOutCubic\" or \"linear\"");
                                }
                                const Json* kj = tj.get("keys");
                                if (!kj || !kj->isArray() || kj->arr.empty()) { err(tp + ".keys", "track requires a non-empty 'keys' array of [time, value] or [time, value, easing]"); trackOk = false; }
                                else if (trackOk) {
                                    bool sorted = true; float prevT = -1e30f;
                                    for (size_t ki = 0; ki < kj->arr.size(); ki++) {
                                        std::string kp = tp + ".keys[" + std::to_string(ki) + "]";
                                        const Json& k = kj->arr[ki];
                                        const Json* timeJ = nullptr; const Json* valJ = nullptr; const Json* easeJ = nullptr;
                                        if (k.isArray()) {
                                            if (k.arr.size() < 2 || k.arr.size() > 3) { err(kp, "key must be [time, value] or [time, value, easing]"); continue; }
                                            timeJ = &k.arr[0]; valJ = &k.arr[1]; if (k.arr.size() == 3) easeJ = &k.arr[2];
                                        } else if (k.isObject()) {
                                            checkKeys(k, kp, {"time", "value", "easing"});
                                            timeJ = k.get("time"); valJ = k.get("value"); easeJ = k.get("easing");
                                            if (!timeJ || !valJ) { err(kp, "key object requires 'time' and 'value'"); continue; }
                                        } else { err(kp, std::string("expected [time, value] or {time, value, easing}, got ") + typeName(k)); continue; }
                                        AnimKey key;
                                        bool keyOk = true;
                                        if (!timeJ->isNumber()) { err(kp + (k.isArray() ? "[0]" : ".time"), "key time must be a number >= 0"); keyOk = false; }
                                        else if (timeJ->num < 0) { err(kp + (k.isArray() ? "[0]" : ".time"), "key time must be >= 0"); keyOk = false; }
                                        else {
                                            key.time = (float)timeJ->num;
                                            if (key.time < prevT - 1e-6f) sorted = false;
                                            prevT = key.time;
                                        }
                                        key.easing = defaultEasing;
                                        if (easeJ) {
                                            if (!easeJ->isString()) { err(kp, "key easing must be a string like \"easeOutBounce\""); keyOk = false; }
                                            else {
                                                int e = easingFromName(easeJ->str);
                                                if (e < 0) { std::string sug = closestMatch(easeJ->str, easingNames(), 3); err(kp, "unknown easing '" + easeJ->str + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)")); keyOk = false; }
                                                else key.easing = e;
                                            }
                                        }
                                        // value
                                        Vec3 c3;
                                        float sc;
                                        switch (tr.prop) {
                                            case Property::Position:
                                            case Property::Scale: {
                                                Vec3 v;
                                                if (getVec3(*valJ, kp + (k.isArray() ? "[1]" : ".value"), v, tr.prop == Property::Scale)) key.value = Vec4{v.x, v.y, v.z, 0};
                                                else keyOk = false;
                                                break;
                                            }
                                            case Property::Rotation: {
                                                if (valJ->isArray() && (valJ->arr.size() == 3 || valJ->arr.size() == 4)) {
                                                    bool ok = true; float q[4] = {0, 0, 0, 1};
                                                    for (size_t q2 = 0; q2 < valJ->arr.size(); q2++) if (!valJ->arr[q2].isNumber()) { err(kp, "rotation key values must be numbers"); ok = false; }
                                                    else q[q2] = (float)valJ->arr[q2].num;
                                                    if (ok) {
                                                        Quat qq = valJ->arr.size() == 3 ? Quat::fromEulerDeg(q[0], q[1], q[2]) : Quat{q[0], q[1], q[2], q[3]}.normalized();
                                                        key.value = Vec4{qq.x, qq.y, qq.z, qq.w};
                                                    } else keyOk = false;
                                                } else { err(kp, "rotation values must be [x,y,z] euler degrees or [x,y,z,w] quaternion"); keyOk = false; }
                                                break;
                                            }
                                            case Property::Color:
                                            case Property::Emissive: {
                                                if (getColor(*valJ, kp + (k.isArray() ? "[1]" : ".value"), c3)) key.value = Vec4{c3.x, c3.y, c3.z, 0};
                                                else keyOk = false;
                                                break;
                                            }
                                            case Property::Opacity:
                                            case Property::Intensity:
                                            case Property::Visible: {
                                                const Json* numJ = valJ;
                                                if (valJ->isArray() && valJ->arr.size() == 1) numJ = &valJ->arr[0];
                                                if (tr.prop == Property::Visible && numJ->isBool()) {
                                                    key.value = Vec4{numJ->b ? 1.0f : 0.0f, 0, 0, 0};
                                                } else if (numJ->isNumber()) {
                                                    sc = (float)numJ->num;
                                                    if (tr.prop == Property::Opacity && (sc < 0.0f || sc > 1.0f)) { err(kp, "opacity value must be in 0..1"); keyOk = false; }
                                                    else if (tr.prop == Property::Visible) key.value = Vec4{sc >= 0.5f ? 1.0f : 0.0f, 0, 0, 0};
                                                    else key.value = Vec4{sc, 0, 0, 0};
                                                } else { err(kp, tr.prop == Property::Visible ? std::string("expected true/false or 0/1") : std::string("expected a number value")); keyOk = false; }
                                                break;
                                            }
                                        }
                                        if (keyOk) tr.keys.push_back(key);
                                    }
                                    if (!sorted) {
                                        warn(tp + ".keys", "keys are not sorted by time; sorting automatically");
                                        std::stable_sort(tr.keys.begin(), tr.keys.end(), [](const AnimKey& a, const AnimKey& b) { return a.time < b.time; });
                                    }
                                    for (auto& k : tr.keys) if (k.time > maxKeyTime) maxKeyTime = k.time;
                                }
                                if (trackOk) clip.tracks.push_back(tr);
                            }
                        }
                    }
                    if (!durationSet) clip.duration = maxKeyTime > 0.0f ? maxKeyTime : 1.0f;
                    if (clip.tracks.empty() && !cj.has("tracks")) warn(cp, "clip has no tracks");
                    scene.anim.clips.push_back(clip);
                }
            }
        }
        auto clipNames = [&]() { std::vector<std::string> v; for (auto& c : scene.anim.clips) v.push_back(c.name); return v; };
        if (const Json* ap = j.get("autoplay")) {
            if (!ap->isString()) err(p + ".autoplay", std::string("expected a clip name string, got ") + typeName(*ap));
            else if (!scene.anim.findClip(ap->str)) {
                auto names = clipNames();
                std::string sug = closestMatch(ap->str, names, 3);
                err(p + ".autoplay", "unknown clip '" + ap->str + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)"));
            } else scene.anim.autoplay = ap->str;
        }
        if (const Json* tl = j.get("timeline")) {
            if (!tl->isArray()) err(p + ".timeline", std::string("expected an array, got ") + typeName(*tl));
            else {
                bool sorted = true; float prevAt = -1e30f;
                for (size_t i = 0; i < tl->arr.size(); i++) {
                    std::string ep = p + ".timeline[" + std::to_string(i) + "]";
                    const Json& ej = tl->arr[i];
                    if (!ej.isObject()) { err(ep, std::string("expected an object, got ") + typeName(ej)); continue; }
                    checkKeys(ej, ep, {"at", "action", "clip", "duration"});
                    TimelineEvent ev;
                    const Json* at = ej.get("at");
                    if (!at || !at->isNumber() || at->num < 0) { err(ep + ".at", "timeline event requires 'at' (time in seconds >= 0)"); continue; }
                    ev.at = (float)at->num;
                    if (ev.at < prevAt - 1e-6f) sorted = false;
                    prevAt = ev.at;
                    std::string action = "play";
                    if (const Json* a = ej.get("action")) { if (a->isString()) action = a->str; else { err(ep + ".action", "action must be a string"); continue; } }
                    if (action == "play") ev.action = TimelineAction::Play;
                    else if (action == "crossfade") ev.action = TimelineAction::Crossfade;
                    else if (action == "stop") ev.action = TimelineAction::Stop;
                    else { err(ep + ".action", "unknown action '" + action + "' (supported: play, crossfade, stop)"); continue; }
                    if (ev.action != TimelineAction::Stop) {
                        const Json* cj = ej.get("clip");
                        if (!cj || !cj->isString()) { err(ep + ".clip", "action '" + action + "' requires 'clip' (clip name)"); continue; }
                        if (!scene.anim.findClip(cj->str)) {
                            auto names = clipNames();
                            std::string sug = closestMatch(cj->str, names, 3);
                            err(ep + ".clip", "unknown clip '" + cj->str + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)"));
                            continue;
                        }
                        ev.clip = cj->str;
                    }
                    if (const Json* d = ej.get("duration")) {
                        if (!d->isNumber() || d->num < 0) { err(ep + ".duration", "duration must be a number >= 0"); continue; }
                        ev.duration = (float)d->num;
                    }
                    scene.anim.timeline.push_back(ev);
                }
                if (!sorted) {
                    warn(p + ".timeline", "timeline events are not sorted by 'at'; sorting automatically");
                    std::stable_sort(scene.anim.timeline.begin(), scene.anim.timeline.end(), [](const TimelineEvent& a, const TimelineEvent& b) { return a.at < b.at; });
                }
            }
        }
    }

    void load(const Json& root) {
        if (!root.isObject()) { err("$", std::string("scene root must be a JSON object, got ") + typeName(root)); return; }
        checkKeys(root, "", {"version", "name", "render", "camera", "nodes", "lights", "animations"});
        if (const Json* v = root.get("version")) {
            if (!v->isNumber()) err("version", "expected the number 1");
            else if (v->num != 1) err("version", "unsupported scene version " + v->dump() + " (this engine supports version 1)");
        }
        if (const Json* v = root.get("name")) { if (v->isString()) scene.name = v->str; else err("name", std::string("expected a string, got ") + typeName(*v)); }
        if (const Json* v = root.get("render")) parseRender(*v, "render");
        if (const Json* v = root.get("camera")) parseCamera(*v, "camera");
        if (const Json* v = root.get("nodes")) {
            if (!v->isArray()) err("nodes", std::string("expected an array of nodes, got ") + typeName(*v));
            else for (size_t i = 0; i < v->arr.size(); i++) parseNode(v->arr[i], "nodes[" + std::to_string(i) + "]", -1, false);
        }
        if (const Json* v = root.get("lights")) {
            if (!v->isArray()) err("lights", std::string("expected an array of lights, got ") + typeName(*v));
            else {
                for (size_t i = 0; i < v->arr.size(); i++) {
                    std::string lp = "lights[" + std::to_string(i) + "]";
                    const Json& lj = v->arr[i];
                    if (!lj.isObject()) { err(lp, std::string("expected a light object, got ") + typeName(lj)); continue; }
                    std::string id;
                    if (const Json* idj = lj.get("id")) { if (idj->isString()) id = idj->str; }
                    if (id.empty()) { do { id = "light_" + std::to_string(++autoLightId); } while (idMap.count(id)); }
                    int idx = addNode(id, lp + ".id", -1);
                    parseLight(lj, lp, scene.nodes[idx], true);
                }
            }
        }
        // resolve flat parent references
        for (size_t i = 0; i < pendingParents.size(); i++) {
            int idx = pendingParents[i].first;
            const std::string& pid = pendingParents[i].second;
            auto it = idMap.find(pid);
            if (it == idMap.end()) {
                err(pendingParentPaths[i], "unknown parent node '" + pid + "'");
                continue;
            }
            int pidx = it->second;
            if (pidx == idx) { err(pendingParentPaths[i], "a node cannot be its own parent"); continue; }
            if (scene.nodes[idx].parent >= 0) { err(pendingParentPaths[i], "node already has a parent (hierarchy is implied inside 'children')"); continue; }
            // cycle check
            bool cycle = false;
            int cur = pidx;
            int guard = 0;
            while (cur >= 0 && guard++ < (int)scene.nodes.size() + 2) {
                if (cur == idx) { cycle = true; break; }
                cur = scene.nodes[cur].parent;
            }
            if (cycle) { err(pendingParentPaths[i], "parent reference creates a cycle"); continue; }
            scene.nodes[idx].parent = pidx;
            scene.nodes[pidx].children.push_back(idx);
        }
        if (const Json* v = root.get("animations")) parseAnimations(*v, "animations");
        // post checks: directional lights direction can't be checked here since it's not stored; fine.
    }
};

LoadResult loadSceneFromJson(const Json& root, const std::string& baseDir) {
    Loader L;
    L.scene.baseDir = baseDir;
    L.load(root);
    LoadResult res;
    res.ok = L.errors == 0;
    res.errorCount = L.errors;
    res.warningCount = L.warnings;
    res.scene = std::move(L.scene);
    res.diags = std::move(L.diags);
    return res;
}

LoadResult loadSceneFromFile(const std::string& path, std::string* outIoError) {
    std::vector<uint8_t> bytes;
    LoadResult res;
    if (!readFileBytes(path, bytes)) {
        if (outIoError) *outIoError = "cannot read file '" + path + "'";
        res.ok = false;
        res.errorCount = 1;
        res.diags.push_back({true, "", "cannot read file '" + path + "'"});
        return res;
    }
    std::string text((const char*)bytes.data(), bytes.size());
    Json root;
    JsonError jerr;
    if (!parseJson(text, root, jerr)) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "JSON syntax error at line %d, column %d: ", jerr.line, jerr.col);
        res.ok = false;
        res.errorCount = 1;
        res.diags.push_back({true, "", std::string(buf) + jerr.message});
        return res;
    }
    // directory of the scene file
    std::string base = path;
    size_t slash = base.find_last_of("/\\");
    base = (slash == std::string::npos) ? "." : base.substr(0, slash);
    res = loadSceneFromJson(root, base);
    res.scene.sourcePath = path;
    return res;
}

}  // namespace sf
