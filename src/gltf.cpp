// SceneForge — GLB (glTF 2.0 binary) export and import
#include "scene.hpp"
#include "anim.hpp"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <map>
#include <set>
#include <algorithm>

namespace sf {

static Quat quatFromTo(const Vec3& a, const Vec3& b) {
    Vec3 u = normalize(a), v = normalize(b);
    float d = dot(u, v);
    if (d > 0.99999f) return Quat::identity();
    if (d < -0.99999f) {
        Vec3 axis = cross(Vec3{1, 0, 0}, u);
        if (length(axis) < 1e-4f) axis = cross(Vec3{0, 1, 0}, u);
        return Quat::fromAxisAngle(axis, PI);
    }
    Vec3 c = cross(u, v);
    Quat q{c.x, c.y, c.z, 1.0f + d};
    return q.normalized();
}

namespace {

struct GlbWriter {
    Json accessors = Json::array();
    Json bufferViews = Json::array();
    std::string bin;

    void align4() { while (bin.size() % 4) bin += '\0'; }

    Json view(const void* data, size_t bytes, int target) {
        align4();
        Json v = Json::object();
        v.set("buffer", 0);
        v.set("byteOffset", (int64_t)bin.size());
        v.set("byteLength", (int64_t)bytes);
        if (target) v.set("target", target);
        bin.append((const char*)data, bytes);
        int idx = (int)bufferViews.size();
        bufferViews.push(v);
        return idx;
    }

    int addFloatAccessor(const float* data, size_t count, int comps, const char* type, bool minMax) {
        Json a = Json::object();
        a.set("bufferView", view(data, count * comps * sizeof(float), 34962));
        a.set("componentType", 5126);
        a.set("count", (int64_t)count);
        a.set("type", type);
        if (minMax && count > 0) {
            Json mn = Json::array(), mx = Json::array();
            for (int c = 0; c < comps; c++) {
                float lo = data[c], hi = data[c];
                for (size_t i = 1; i < count; i++) {
                    lo = std::min(lo, data[i * comps + c]);
                    hi = std::max(hi, data[i * comps + c]);
                }
                if (comps == 1) { mn = Json(lo); mx = Json(hi); }
                else { mn.push(Json(lo)); mx.push(Json(hi)); }
            }
            a.set("min", mn);
            a.set("max", mx);
        }
        int idx = (int)accessors.size();
        accessors.push(a);
        return idx;
    }

    int addIndexAccessor(const std::vector<uint32_t>& idxs) {
        Json a = Json::object();
        a.set("bufferView", view(idxs.data(), idxs.size() * sizeof(uint32_t), 34963));
        a.set("componentType", 5125);
        a.set("count", (int64_t)idxs.size());
        a.set("type", "SCALAR");
        int idx = (int)accessors.size();
        accessors.push(a);
        return idx;
    }
};

}  // namespace

bool exportGlbFile(const Scene& scene, const std::string& absPath, float fps, std::string& error) {
    if (fps <= 0.0f) fps = 30.0f;
    const int n = (int)scene.nodes.size();
    std::vector<std::vector<int>> children(n);
    std::vector<int> roots;
    for (int i = 0; i < n; i++) {
        int p = scene.nodes[i].parent;
        if (p >= 0 && p < n && p != i) children[p].push_back(i);
        else roots.push_back(i);
    }

    GlbWriter w;
    Json meshes = Json::array();
    Json materials = Json::array();
    std::map<std::string, int> matCache;
    std::vector<int> nodeMesh(n, -1);

    for (int i = 0; i < n; i++) {
        const Node& node = scene.nodes[i];
        if (!node.mesh || node.mesh->verts.empty() || node.mesh->indices.empty()) continue;
        const Mesh& m = *node.mesh;
        // material
        const Material& mat = node.material;
        char key[256];
        std::snprintf(key, sizeof(key), "%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%d",
                      mat.color.x, mat.color.y, mat.color.z, mat.emissive.x, mat.emissive.y, mat.emissive.z,
                      mat.metallic, mat.roughness, mat.opacity, (int)mat.doubleSided);
        int matIdx;
        auto it = matCache.find(key);
        if (it != matCache.end()) matIdx = it->second;
        else {
            Json mj = Json::object();
            mj.set("name", "mat_" + std::to_string(materials.size()));
            Json pbr = Json::object();
            Json bc = Json::array();
            bc.push(Json(mat.color.x)); bc.push(Json(mat.color.y)); bc.push(Json(mat.color.z)); bc.push(Json(mat.opacity));
            pbr.set("baseColorFactor", bc);
            pbr.set("metallicFactor", Json(mat.metallic));
            pbr.set("roughnessFactor", Json(mat.roughness));
            mj.set("pbrMetallicRoughness", pbr);
            if (mat.emissive.x > 0 || mat.emissive.y > 0 || mat.emissive.z > 0) {
                Json em = Json::array();
                em.push(Json(mat.emissive.x)); em.push(Json(mat.emissive.y)); em.push(Json(mat.emissive.z));
                mj.set("emissiveFactor", em);
            }
            mj.set("doubleSided", Json(mat.doubleSided));
            if (mat.opacity < 0.999f) mj.set("alphaMode", "BLEND");
            matIdx = (int)materials.size();
            materials.push(mj);
            matCache[key] = matIdx;
        }
        // geometry
        size_t vc = m.verts.size();
        std::vector<float> pos(vc * 3), nrm(vc * 3), uv(vc * 2);
        for (size_t v = 0; v < vc; v++) {
            pos[v * 3 + 0] = m.verts[v].pos.x; pos[v * 3 + 1] = m.verts[v].pos.y; pos[v * 3 + 2] = m.verts[v].pos.z;
            nrm[v * 3 + 0] = m.verts[v].normal.x; nrm[v * 3 + 1] = m.verts[v].normal.y; nrm[v * 3 + 2] = m.verts[v].normal.z;
            uv[v * 2 + 0] = m.verts[v].uv.x; uv[v * 2 + 1] = m.verts[v].uv.y;
        }
        Json prim = Json::object();
        Json attrs = Json::object();
        attrs.set("POSITION", w.addFloatAccessor(pos.data(), vc, 3, "VEC3", true));
        attrs.set("NORMAL", w.addFloatAccessor(nrm.data(), vc, 3, "VEC3", false));
        attrs.set("TEXCOORD_0", w.addFloatAccessor(uv.data(), vc, 2, "VEC2", false));
        prim.set("attributes", attrs);
        prim.set("indices", w.addIndexAccessor(m.indices));
        prim.set("material", matIdx);
        prim.set("mode", 4);
        Json meshJ = Json::object();
        meshJ.set("name", node.id + "_mesh");
        Json prims = Json::array();
        prims.push(prim);
        meshJ.set("primitives", prims);
        nodeMesh[i] = (int)meshes.size();
        meshes.push(meshJ);
    }

    // nodes
    Json gltfNodes = Json::array();
    for (int i = 0; i < n; i++) {
        const Node& node = scene.nodes[i];
        Json nj = Json::object();
        nj.set("name", node.id);
        Json t = Json::array(); t.push(Json(node.position.x)); t.push(Json(node.position.y)); t.push(Json(node.position.z));
        Json r = Json::array(); r.push(Json(node.rotation.x)); r.push(Json(node.rotation.y)); r.push(Json(node.rotation.z)); r.push(Json(node.rotation.w));
        Json s = Json::array(); s.push(Json(node.scale.x)); s.push(Json(node.scale.y)); s.push(Json(node.scale.z));
        nj.set("translation", t);
        nj.set("rotation", r);
        nj.set("scale", s);
        if (nodeMesh[i] >= 0) nj.set("mesh", nodeMesh[i]);
        gltfNodes.push(nj);
    }

    // lights (KHR_lights_punctual)
    // World rotation of a node = parent chain rotations composed (used to orient spot/directional beams).
    auto nodeWorldRot = [&](int idx) -> Quat {
        std::vector<int> chain;
        int cur = idx, guard = 0;
        while (cur >= 0 && cur < n && guard++ <= n) {
            chain.push_back(cur);
            int p = scene.nodes[cur].parent;
            if (p == cur) break;
            cur = p;
        }
        Quat q = Quat::identity();
        for (size_t k = chain.size(); k-- > 0;) q = q * scene.nodes[chain[k]].rotation;
        return q.normalized();
    };
    Json lights = Json::array();
    std::vector<std::vector<int>> allChildren = children;
    for (int i = 0; i < n; i++) {
        const Node& node = scene.nodes[i];
        if (node.lightType == LightType::None) continue;
        Json lj = Json::object();
        lj.set("name", node.id + "_light");
        const char* ltype = node.lightType == LightType::Directional ? "directional"
                          : node.lightType == LightType::Spot ? "spot" : "point";
        lj.set("type", ltype);
        Json lc = Json::array(); lc.push(Json(node.lightColor.x)); lc.push(Json(node.lightColor.y)); lc.push(Json(node.lightColor.z));
        lj.set("color", lc);
        // Units: KHR_lights_punctual uses lux for directional and candela for point/spot; SceneForge intensity is
        // exported as-is (artistic units, matching what the SceneForge renderer displays).
        lj.set("intensity", Json(std::max(0.0f, node.lightIntensity)));
        if (node.lightType == LightType::Spot) {
            float outer = clampf(node.lightAngle, 1.0f, 90.0f) * DEG2RAD;
            float inner = outer * clampf(1.0f - node.lightPenumbra, 0.0f, 1.0f);
            if (inner >= outer) inner = std::max(0.0f, outer - 1e-4f);
            Json spot = Json::object();
            spot.set("innerConeAngle", Json(inner));
            spot.set("outerConeAngle", Json(outer));
            lj.set("spot", spot);
        }
        int li = (int)lights.size();
        lights.push(lj);
        Json ext = Json::object();
        Json khr = Json::object();
        khr.set("light", li);
        ext.set("KHR_lights_punctual", khr);
        if (node.lightType == LightType::Point) {
            gltfNodes.arr[i].set("extensions", ext);
        } else {
            Quat wrot = nodeWorldRot(i);
            Vec3 worldDir = node.lightType == LightType::Spot ? wrot.rotate(node.lightDirection) : node.lightDirection;
            if (length(worldDir) < 1e-6f) worldDir = {0, -1, 0};
            Quat qWorld = quatFromTo({0, 0, -1}, worldDir);
            Quat q = (wrot.conjugate() * qWorld).normalized();  // local rotation for the extra child node
            Json extra = Json::object();
            extra.set("name", node.id + "_light_node");
            Json r = Json::array(); r.push(Json(q.x)); r.push(Json(q.y)); r.push(Json(q.z)); r.push(Json(q.w));
            extra.set("rotation", r);
            extra.set("extensions", ext);
            int extraIdx = (int)gltfNodes.size();
            gltfNodes.push(extra);
            allChildren[i].push_back(extraIdx);
        }
    }
    for (int i = 0; i < n; i++) {
        if (allChildren[i].empty()) continue;
        Json ch = Json::array();
        for (int c : allChildren[i]) ch.push(c);
        gltfNodes.arr[i].set("children", ch);
    }

    // animations (baked at fps)
    Json animations = Json::array();
    for (const Clip& clip : scene.anim.clips) {
        std::set<int> animated;
        for (const AnimTrack& tr : clip.tracks) if (tr.node >= 0 && tr.node < n) animated.insert(tr.node);
        if (animated.empty()) continue;
        std::vector<float> times;
        int steps = std::max(1, (int)std::ceil(clip.duration * fps - 1e-4f));
        for (int k = 0; k <= steps; k++) {
            float t = std::min(clip.duration, (float)k / fps);
            if (times.empty() || t > times.back() + 1e-6f) times.push_back(t);
        }
        if (times.back() < clip.duration - 1e-5f) times.push_back(clip.duration);
        int inputAcc = w.addFloatAccessor(times.data(), times.size(), 1, "SCALAR", true);
        Json samplers = Json::array();
        Json channels = Json::array();
        for (int nodeIdx : animated) {
            std::vector<float> tr(3 * times.size()), rot(4 * times.size()), sc(3 * times.size());
            Quat prevRot = Quat::identity();
            bool havePrev = false;
            for (size_t k = 0; k < times.size(); k++) {
                Pose p;
                sampleTrackPose(clip, times[k], scene, nodeIdx, p);
                tr[k * 3 + 0] = p.position.x; tr[k * 3 + 1] = p.position.y; tr[k * 3 + 2] = p.position.z;
                sc[k * 3 + 0] = p.scale.x; sc[k * 3 + 1] = p.scale.y; sc[k * 3 + 2] = p.scale.z;
                Quat q = p.rotation.normalized();
                if (havePrev && dot(q, prevRot) < 0.0f) q = {-q.x, -q.y, -q.z, -q.w};
                prevRot = q; havePrev = true;
                rot[k * 4 + 0] = q.x; rot[k * 4 + 1] = q.y; rot[k * 4 + 2] = q.z; rot[k * 4 + 3] = q.w;
            }
            struct ChDef { const char* path; const std::vector<float>* data; int comps; const char* type; };
            ChDef defs[3] = {{"translation", &tr, 3, "VEC3"}, {"rotation", &rot, 4, "VEC4"}, {"scale", &sc, 3, "VEC3"}};
            for (auto& d : defs) {
                int outAcc = w.addFloatAccessor(d.data->data(), times.size(), d.comps, d.type, false);
                Json sm = Json::object();
                sm.set("input", inputAcc);
                sm.set("output", outAcc);
                sm.set("interpolation", "LINEAR");
                int si = (int)samplers.size();
                samplers.push(sm);
                Json ch = Json::object();
                ch.set("sampler", si);
                Json tgt = Json::object();
                tgt.set("node", nodeIdx);
                tgt.set("path", d.path);
                ch.set("target", tgt);
                channels.push(ch);
            }
        }
        Json aj = Json::object();
        aj.set("name", clip.name);
        aj.set("samplers", samplers);
        aj.set("channels", channels);
        animations.push(aj);
    }

    // root document
    Json doc = Json::object();
    Json asset = Json::object();
    asset.set("version", "2.0");
    asset.set("generator", "SceneForge 1.0");
    doc.set("asset", asset);
    doc.set("scene", 0);
    Json scenes = Json::array();
    Json sj = Json::object();
    sj.set("name", scene.name);
    Json rootArr = Json::array();
    for (int r : roots) rootArr.push(r);
    sj.set("nodes", rootArr);
    scenes.push(sj);
    doc.set("scenes", scenes);
    if (!gltfNodes.arr.empty()) doc.set("nodes", gltfNodes);
    if (!meshes.arr.empty()) doc.set("meshes", meshes);
    if (!materials.arr.empty()) doc.set("materials", materials);
    if (!w.accessors.arr.empty()) doc.set("accessors", w.accessors);
    if (!w.bufferViews.arr.empty()) doc.set("bufferViews", w.bufferViews);
    Json buffers = Json::array();
    Json bj = Json::object();
    bj.set("byteLength", (int64_t)w.bin.size());
    buffers.push(bj);
    doc.set("buffers", buffers);
    if (!animations.arr.empty()) doc.set("animations", animations);
    if (!lights.arr.empty()) {
        Json extUsed = Json::array();
        extUsed.push("KHR_lights_punctual");
        doc.set("extensionsUsed", extUsed);
        Json exts = Json::object();
        Json khr = Json::object();
        khr.set("lights", lights);
        exts.set("KHR_lights_punctual", khr);
        doc.set("extensions", exts);
    }

    std::string json = doc.dump(-1);
    while (json.size() % 4) json += ' ';
    while (w.bin.size() % 4) w.bin += '\0';

    std::string glb;
    auto u32 = [&](uint32_t v) { glb += (char)(v & 0xFF); glb += (char)((v >> 8) & 0xFF); glb += (char)((v >> 16) & 0xFF); glb += (char)((v >> 24) & 0xFF); };
    u32(0x46546C67u);  // "glTF"
    u32(2);
    u32((uint32_t)(12 + 8 + json.size() + 8 + w.bin.size()));
    u32((uint32_t)json.size());
    u32(0x4E4F534Au);  // "JSON"
    glb += json;
    u32((uint32_t)w.bin.size());
    u32(0x004E4942u);  // "BIN\0"
    glb += w.bin;
    if (!writeFileBytes(absPath, glb.data(), glb.size())) {
        error = "cannot write file '" + absPath + "'";
        return false;
    }
    return true;
}

// ---------------- Import ----------------

namespace {

struct GlbReader {
    Json doc;
    std::vector<uint8_t> bin;
    mutable std::string error;

    const Json* accessor(int idx) const {
        const Json* arr = doc.get("accessors");
        if (!arr || !arr->isArray() || idx < 0 || idx >= (int)arr->arr.size()) return nullptr;
        return &arr->arr[idx];
    }

    // Reads accessor into floats (applying normalization for integer types).
    bool readFloats(int accIdx, std::vector<float>& out, int& comps) const {
        const Json* acc = accessor(accIdx);
        if (!acc) { error = "invalid accessor " + std::to_string(accIdx); return false; }
        const Json* typeJ = acc->get("type");
        const Json* compJ = acc->get("componentType");
        const Json* countJ = acc->get("count");
        if (!typeJ || !compJ || !countJ) { error = "accessor missing fields"; return false; }
        std::string type = typeJ->str;
        comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
        if (comps == 0) { error = "unsupported accessor type '" + type + "'"; return false; }
        int ct = (int)compJ->num;
        int compSize = (ct == 5126 || ct == 5125) ? 4 : (ct == 5123 || ct == 5122) ? 2 : 1;
        size_t count = (size_t)countJ->num;
        bool normalized = acc->get("normalized") && acc->get("normalized")->boolean();
        const Json* bvJ = acc->get("bufferView");
        if (!bvJ) { out.assign(count * comps, 0.0f); return true; }
        const Json* bvs = doc.get("bufferViews");
        if (!bvs || !bvs->isArray() || bvJ->num < 0 || bvJ->num >= (int64_t)bvs->arr.size()) { error = "invalid bufferView"; return false; }
        const Json& bv = bvs->arr[(size_t)bvJ->num];
        size_t bvOffset = (size_t)(bv.get("byteOffset") ? bv.get("byteOffset")->num : 0);
        size_t bvLength = (size_t)(bv.get("byteLength") ? bv.get("byteLength")->num : 0);
        size_t accOffset = (size_t)(acc->get("byteOffset") ? acc->get("byteOffset")->num : 0);
        size_t stride = bv.get("byteStride") ? (size_t)bv.get("byteStride")->num : (size_t)(comps * compSize);
        size_t start = bvOffset + accOffset;
        if (start + (count > 0 ? (count - 1) * stride + (size_t)(comps * compSize) : 0) > bin.size() || bvOffset + bvLength > bin.size()) {
            error = "accessor data out of bounds";
            return false;
        }
        out.resize(count * comps);
        for (size_t i = 0; i < count; i++) {
            const uint8_t* p = bin.data() + start + i * stride;
            for (int c = 0; c < comps; c++) {
                const uint8_t* q = p + c * compSize;
                float v = 0.0f;
                switch (ct) {
                    case 5126: { float f; std::memcpy(&f, q, 4); v = f; break; }
                    case 5125: { uint32_t u; std::memcpy(&u, q, 4); v = (float)u; break; }
                    case 5123: { uint16_t u; std::memcpy(&u, q, 2); v = normalized ? (float)u / 65535.0f : (float)u; break; }
                    case 5122: { int16_t s; std::memcpy(&s, q, 2); v = normalized ? std::max((float)s / 32767.0f, -1.0f) : (float)s; break; }
                    case 5121: { uint8_t u = *q; v = normalized ? (float)u / 255.0f : (float)u; break; }
                    case 5120: { int8_t s = (int8_t)*q; v = normalized ? std::max((float)s / 127.0f, -1.0f) : (float)s; break; }
                    default: error = "unsupported accessor componentType"; return false;
                }
                out[i * comps + c] = v;
            }
        }
        return true;
    }

    bool readIndices(int accIdx, std::vector<uint32_t>& out) const {
        std::vector<float> f;
        int comps = 0;
        if (!readFloats(accIdx, f, comps)) return false;
        out.resize(f.size());
        for (size_t i = 0; i < f.size(); i++) out[i] = (uint32_t)std::llround(f[i]);
        return true;
    }
};

static std::string sanitizeName(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == '"' || (unsigned char)c < 0x20) out += '_';
        else out += c;
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace

bool importGlbFile(const std::string& absPath, Scene& scene, int parentIdx, std::vector<int>& addedNodes, std::string& error) {
    addedNodes.clear();
    std::vector<uint8_t> bytes;
    if (!readFileBytes(absPath, bytes)) { error = "cannot read file"; return false; }
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "glTF", 4) != 0) { error = "not a GLB file (bad magic); only binary .glb is supported for import"; return false; }
    uint32_t version, totalLength;
    std::memcpy(&version, bytes.data() + 4, 4);
    std::memcpy(&totalLength, bytes.data() + 8, 4);
    if (version != 2) { error = "unsupported glTF version " + std::to_string(version) + " (only glTF 2.0 is supported)"; return false; }
    GlbReader R;
    bool haveJson = false;
    size_t off = 12;
    while (off + 8 <= bytes.size() && off + 8 <= totalLength) {
        uint32_t clen, ctype;
        std::memcpy(&clen, bytes.data() + off, 4);
        std::memcpy(&ctype, bytes.data() + off + 4, 4);
        off += 8;
        if (off + clen > bytes.size()) break;
        if (ctype == 0x4E4F534Au) {
            std::string js((const char*)bytes.data() + off, clen);
            JsonError je;
            if (!parseJson(js, R.doc, je)) { error = "GLB JSON chunk parse error: " + je.message; return false; }
            haveJson = true;
        } else if (ctype == 0x004E4942u) {
            R.bin.assign(bytes.begin() + off, bytes.begin() + off + clen);
        }
        off += clen + ((4 - (clen % 4)) % 4) * 0;  // chunks are already 4-byte aligned in valid files
    }
    if (!haveJson) { error = "GLB has no JSON chunk"; return false; }
    // buffers[0] may be a data: URI instead of BIN chunk
    if (R.bin.empty()) {
        const Json* bufs = R.doc.get("buffers");
        if (bufs && bufs->isArray() && !bufs->arr.empty()) {
            const Json* uri = bufs->arr[0].get("uri");
            if (uri && uri->isString() && uri->str.rfind("data:", 0) == 0) {
                size_t comma = uri->str.find(',');
                if (comma != std::string::npos) base64Decode(uri->str.substr(comma + 1), R.bin);
            }
        }
    }

    auto getInt2 = [](const Json* obj, const char* key, int def) -> int {
        if (!obj) return def;
        const Json* v = obj->get(key);
        return (v && v->isNumber()) ? (int)v->num : def;
    };

    // materials
    std::vector<Material> mats;
    if (const Json* mj = R.doc.get("materials")) {
        if (mj->isArray()) {
            for (const Json& m : mj->arr) {
                Material mat;
                mat.color = {0.8f, 0.8f, 0.8f};
                mat.roughness = 0.7f;
                if (const Json* pbr = m.get("pbrMetallicRoughness")) {
                    if (const Json* bc = pbr->get("baseColorFactor")) {
                        if (bc->isArray() && bc->arr.size() >= 3) {
                            mat.color = {(float)bc->arr[0].num, (float)bc->arr[1].num, (float)bc->arr[2].num};
                            if (bc->arr.size() >= 4) mat.opacity = clampf((float)bc->arr[3].num, 0.0f, 1.0f);
                        }
                    }
                    if (const Json* v = pbr->get("metallicFactor")) mat.metallic = clampf((float)v->num, 0.0f, 1.0f);
                    if (const Json* v = pbr->get("roughnessFactor")) mat.roughness = clampf((float)v->num, 0.02f, 1.0f);
                }
                if (const Json* em = m.get("emissiveFactor")) {
                    if (em->isArray() && em->arr.size() >= 3) mat.emissive = {(float)em->arr[0].num, (float)em->arr[1].num, (float)em->arr[2].num};
                }
                if (const Json* ds = m.get("doubleSided")) mat.doubleSided = ds->boolean();
                if (const Json* am = m.get("alphaMode")) {
                    if (am->isString() && am->str == "BLEND") { /* opacity already from baseColorFactor[3] */ }
                }
                mats.push_back(mat);
            }
        }
    }

    // meshes
    std::vector<std::shared_ptr<Mesh>> meshes;
    std::vector<Material> meshMats;
    if (const Json* mj = R.doc.get("meshes")) {
        if (mj->isArray()) {
            for (const Json& m : mj->arr) {
                auto mesh = std::make_shared<Mesh>();
                Material meshMat;
                meshMat.color = {0.8f, 0.8f, 0.8f};
                meshMat.roughness = 0.7f;
                int matIdx = -1;
                const Json* prims = m.get("primitives");
                if (prims && prims->isArray()) {
                    for (const Json& prim : prims->arr) {
                        int mode = getInt2(&prim, "mode", 4);
                        if (mode != 4) continue;  // only triangles
                        const Json* attrs = prim.get("attributes");
                        if (!attrs) { error = "mesh primitive missing attributes"; return false; }
                        int posAcc = getInt2(attrs, "POSITION", -1);
                        if (posAcc < 0) continue;
                        std::vector<float> pos;
                        int comps = 0;
                        if (!R.readFloats(posAcc, pos, comps) || comps != 3) { error = "bad POSITION accessor: " + R.error; return false; }
                        size_t vcount = pos.size() / 3;
                        std::vector<float> nrm;
                        bool hasNormals = false;
                        int nrmAcc = getInt2(attrs, "NORMAL", -1);
                        if (nrmAcc >= 0) {
                            int nc = 0;
                            if (R.readFloats(nrmAcc, nrm, nc) && nc == 3 && nrm.size() == vcount * 3) hasNormals = true;
                        }
                        std::vector<float> uv;
                        int uvAcc = getInt2(attrs, "TEXCOORD_0", -1);
                        if (uvAcc >= 0) {
                            int uc = 0;
                            if (!R.readFloats(uvAcc, uv, uc) || uc != 2 || uv.size() != vcount * 2) uv.clear();
                        }
                        std::vector<uint32_t> idx;
                        int idxAcc = getInt2(&prim, "indices", -1);
                        if (idxAcc >= 0) {
                            if (!R.readIndices(idxAcc, idx)) { error = "bad indices accessor: " + R.error; return false; }
                        } else {
                            idx.resize(vcount);
                            for (size_t i = 0; i < vcount; i++) idx[i] = (uint32_t)i;
                        }
                        uint32_t base = (uint32_t)mesh->verts.size();
                        for (size_t v = 0; v < vcount; v++) {
                            Vertex vt;
                            vt.pos = {pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2]};
                            if (hasNormals) vt.normal = normalize({nrm[v * 3], nrm[v * 3 + 1], nrm[v * 3 + 2]});
                            if (!uv.empty()) vt.uv = {uv[v * 2], uv[v * 2 + 1]};
                            mesh->verts.push_back(vt);
                        }
                        for (uint32_t i : idx) {
                            if (i >= vcount) continue;
                            mesh->indices.push_back(base + i);
                        }
                        if (!hasNormals) {
                            // compute smooth normals
                            for (size_t t = 0; t + 2 < mesh->indices.size(); t += 3) {
                                // find indices belonging to this primitive via global mesh arrays
                            }
                        }
                        if (matIdx < 0) matIdx = getInt2(&prim, "material", -1);
                    }
                }
                // compute missing normals for whole mesh if any vertex has zero normal
                bool needNormals = false;
                for (auto& vt : mesh->verts) if (length(vt.normal) < 1e-6f) { needNormals = true; break; }
                if (needNormals) {
                    std::vector<Vec3> acc(mesh->verts.size(), Vec3{0, 0, 0});
                    for (size_t t = 0; t + 2 < mesh->indices.size(); t += 3) {
                        uint32_t a = mesh->indices[t], b = mesh->indices[t + 1], c = mesh->indices[t + 2];
                        if (a >= mesh->verts.size() || b >= mesh->verts.size() || c >= mesh->verts.size()) continue;
                        Vec3 fn = cross(mesh->verts[b].pos - mesh->verts[a].pos, mesh->verts[c].pos - mesh->verts[a].pos);
                        acc[a] += fn; acc[b] += fn; acc[c] += fn;
                    }
                    for (size_t v = 0; v < mesh->verts.size(); v++) {
                        if (length(mesh->verts[v].normal) < 1e-6f) {
                            Vec3 n = normalize(acc[v]);
                            mesh->verts[v].normal = length(n) < 1e-6f ? Vec3{0, 1, 0} : n;
                        }
                    }
                }
                mesh->computeBounds();
                if (matIdx >= 0 && matIdx < (int)mats.size()) meshMat = mats[matIdx];
                meshes.push_back(mesh);
                meshMats.push_back(meshMat);
            }
        }
    }

    // nodes
    const Json* nodesJ = R.doc.get("nodes");
    if (!nodesJ || !nodesJ->isArray() || nodesJ->arr.empty()) {
        error = "GLB contains no nodes";
        return false;
    }
    int gn = (int)nodesJ->arr.size();
    std::vector<int> gParent(gn, -1);
    for (int i = 0; i < gn; i++) {
        const Json* ch = nodesJ->arr[i].get("children");
        if (ch && ch->isArray()) for (const Json& c : ch->arr) {
            int ci = (int)c.num;
            if (ci >= 0 && ci < gn) gParent[ci] = i;
        }
    }
    // determine roots from scene
    std::vector<char> isRoot(gn, 0);
    int sceneIdx = getInt2(&R.doc, "scene", 0);
    const Json* scenesJ = R.doc.get("scenes");
    if (scenesJ && scenesJ->isArray() && sceneIdx >= 0 && sceneIdx < (int)scenesJ->arr.size()) {
        const Json* rn = scenesJ->arr[sceneIdx].get("nodes");
        if (rn && rn->isArray()) for (const Json& r : rn->arr) { int ri = (int)r.num; if (ri >= 0 && ri < gn) isRoot[ri] = 1; }
    }
    std::set<std::string> usedIds;
    for (auto& nd : scene.nodes) usedIds.insert(nd.id);
    std::vector<int> g2s(gn, -1);
    int maxDepthGuard = gn + 2;
    (void)maxDepthGuard;
    for (int i = 0; i < gn; i++) {
        const Json& nj = nodesJ->arr[i];
        Node node;
        std::string name = nj.get("name") && nj.get("name")->isString() ? sanitizeName(nj.get("name")->str) : "";
        if (name.empty()) name = "mesh_" + std::to_string(i);
        std::string id = name;
        int k = 2;
        while (usedIds.count(id)) id = name + "_" + std::to_string(k++);
        usedIds.insert(id);
        node.id = id;
        if (const Json* m = nj.get("matrix")) {
            if (m->isArray() && m->arr.size() == 16) {
                float mm[16];
                for (int q = 0; q < 16; q++) mm[q] = (float)m->arr[q].num;
                Vec3 c0{mm[0], mm[1], mm[2]}, c1{mm[4], mm[5], mm[6]}, c2{mm[8], mm[9], mm[10]};
                float sx = length(c0), sy = length(c1), sz = length(c2);
                if (dot(c0, cross(c1, c2)) < 0) sx = -sx;
                node.position = {mm[12], mm[13], mm[14]};
                node.scale = {sx, sy > 1e-9f ? sy : 1.0f, sz > 1e-9f ? sz : 1.0f};
                float r3[9];
                float r0[3] = {c0.x / (std::fabs(sx) > 1e-9f ? sx : 1.0f), c0.y / (std::fabs(sx) > 1e-9f ? sx : 1.0f), c0.z / (std::fabs(sx) > 1e-9f ? sx : 1.0f)};
                float r1[3] = {c1.x / (sy > 1e-9f ? sy : 1.0f), c1.y / (sy > 1e-9f ? sy : 1.0f), c1.z / (sy > 1e-9f ? sy : 1.0f)};
                float r2[3] = {c2.x / (sz > 1e-9f ? sz : 1.0f), c2.y / (sz > 1e-9f ? sz : 1.0f), c2.z / (sz > 1e-9f ? sz : 1.0f)};
                for (int r = 0; r < 3; r++) { r3[r * 3 + 0] = r0[r]; r3[r * 3 + 1] = r1[r]; r3[r * 3 + 2] = r2[r]; }
                node.rotation = Quat::fromMat3(r3);
            }
        } else {
            if (const Json* t = nj.get("translation")) if (t->isArray() && t->arr.size() == 3) node.position = {(float)t->arr[0].num, (float)t->arr[1].num, (float)t->arr[2].num};
            if (const Json* r = nj.get("rotation")) if (r->isArray() && r->arr.size() == 4) node.rotation = Quat{(float)r->arr[0].num, (float)r->arr[1].num, (float)r->arr[2].num, (float)r->arr[3].num}.normalized();
            if (const Json* s = nj.get("scale")) if (s->isArray() && s->arr.size() == 3) node.scale = {(float)s->arr[0].num, (float)s->arr[1].num, (float)s->arr[2].num};
        }
        int mi = getInt2(&nj, "mesh", -1);
        if (mi >= 0 && mi < (int)meshes.size()) {
            node.mesh = meshes[mi];
            node.material = meshMats[mi];
        }
        int sidx = (int)scene.nodes.size();
        scene.nodes.push_back(node);
        g2s[i] = sidx;
        addedNodes.push_back(sidx);
    }
    // link hierarchy
    for (int i = 0; i < gn; i++) {
        int p = gParent[i];
        int pi;
        if (p >= 0 && g2s[p] >= 0) pi = g2s[p];
        else if (isRoot[i] || p < 0) pi = parentIdx;
        else pi = g2s[p];
        if (pi >= 0 && pi != g2s[i]) {
            scene.nodes[g2s[i]].parent = pi;
            scene.nodes[pi].children.push_back(g2s[i]);
        }
    }
    return true;
}

}  // namespace sf
