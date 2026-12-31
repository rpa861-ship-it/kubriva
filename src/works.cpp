// Kubriva — AI works library (one self-contained .sfwork.json file per work).
#include "works.hpp"
#include "mcp_config.hpp"
#include "mcp_image.hpp"
#include "render.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace sf {
namespace {

bool readTextFileUtf8(const std::string& path, std::string& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamoff sz = f.tellg();
    if (sz < 0) return false;
    out.resize((size_t)sz);
    f.seekg(0, std::ios::beg);
    if (sz > 0 && !f.read(&out[0], (std::streamsize)sz)) return false;
    return true;
}

bool writeTextFileUtf8(const std::string& path, const std::string& data) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), (std::streamsize)data.size());
    return (bool)f;
}

std::string lowerAscii(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool endsWithNoCase(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    return lowerAscii(s.substr(s.size() - suffix.size())) == lowerAscii(suffix);
}

std::string idFromFileName(const std::string& file) {
    fs::path p = fs::u8path(file);
    std::string name = p.filename().u8string();
    const std::string suf = ".sfwork.json";
    if (name.size() > suf.size() && lowerAscii(name.substr(name.size() - suf.size())) == suf) return name.substr(0, name.size() - suf.size());
    return name;
}

int sceneNodeCount(const Json& scene) {
    const Json* n = scene.get("nodes");
    return (n && n->isArray()) ? (int)n->arr.size() : 0;
}

int sceneClipCount(const Json& scene) {
    const Json* a = scene.get("animations");
    if (!a || !a->isObject()) return 0;
    const Json* c = a->get("clips");
    if (!c) return 0;
    if (c->isObject()) return (int)c->obj.size();
    if (c->isArray()) return (int)c->arr.size();
    return 0;
}

double sceneDuration(const Json& scene) {
    double dur = 0.0;
    const Json* a = scene.get("animations");
    if (!a || !a->isObject()) return 0.0;
    const Json* c = a->get("clips");
    if (c && c->isObject()) {
        for (const auto& kv : c->obj) {
            const Json* d = kv.second.get("duration");
            if (d && d->isNumber()) dur = std::max(dur, d->num);
        }
    } else if (c && c->isArray()) {
        for (const Json& cl : c->arr) {
            const Json* d = cl.get("duration");
            if (d && d->isNumber()) dur = std::max(dur, d->num);
        }
    }
    const Json* tl = a->get("timeline");
    if (tl && tl->isArray()) {
        for (const Json& ev : tl->arr) {
            const Json* at = ev.get("at");
            if (at && at->isNumber()) dur = std::max(dur, at->num);
            const Json* d = ev.get("duration");
            if (d && d->isNumber() && at && at->isNumber()) dur = std::max(dur, at->num + d->num);
        }
    }
    return dur;
}

std::string jsonStr(const Json& obj, const char* key, const std::string& def = std::string()) {
    const Json* v = obj.get(key);
    return (v && v->isString()) ? v->str : def;
}

double jsonNum(const Json& obj, const char* key, double def = 0.0) {
    const Json* v = obj.get(key);
    return (v && v->isNumber()) ? v->num : def;
}

}  // namespace

std::string worksNowIso() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return std::string(buf);
}

std::string worksDefaultSettingsPath() {
#ifdef _WIN32
    wchar_t buf[4096];
    DWORD n = GetModuleFileNameW(nullptr, buf, 4095);
    if (n > 0 && n < 4095) {
        buf[n] = 0;
        fs::path p = fs::path(buf).parent_path() / L"kubriva-gui.settings.json";
        return p.u8string();
    }
#endif
    return "kubriva-gui.settings.json";
}

std::string worksSettingsPath(const std::string& cliSettings) {
    if (!cliSettings.empty()) return cliSettings;
    const char* env = std::getenv("KUBRIVA_SETTINGS");
    if (env && *env) return std::string(env);
    return worksDefaultSettingsPath();
}

std::string worksResolveDir(const std::string& cliWorks, const std::string& cliSettings) {
    if (!cliWorks.empty()) return cliWorks;
    const char* envW = std::getenv("KUBRIVA_WORKS");
    if (envW && *envW) return std::string(envW);
    std::string dir;
    worksLoadSettings(worksSettingsPath(cliSettings), dir);
    return dir;
}

std::string worksDefaultDirCandidate() {
    std::error_code ec;
    fs::path exeDir;
#ifdef _WIN32
    wchar_t buf[4096];
    DWORD n = GetModuleFileNameW(nullptr, buf, 4095);
    if (n > 0 && n < 4095) { buf[n] = 0; exeDir = fs::path(buf).parent_path(); }
#endif
    std::vector<fs::path> cands;
    if (!exeDir.empty()) {
        cands.push_back(exeDir.parent_path() / "works");
        cands.push_back(exeDir / "works");
        cands.push_back(exeDir.parent_path());
    }
    cands.push_back(fs::current_path(ec));
    for (const auto& c : cands) {
        if (fs::exists(c, ec) && fs::is_directory(c, ec)) return c.u8string();
    }
    return std::string();
}

bool worksLoadSettings(const std::string& settingsPath, std::string& worksDirOut) {
    worksDirOut.clear();
    if (settingsPath.empty()) return false;
    std::string text;
    if (!readTextFileUtf8(settingsPath, text)) return false;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    Json j;
    JsonError je;
    if (!parseJson(text, j, je) || !j.isObject()) return false;
    std::string dir = jsonStr(j, "worksDir");
    if (dir.empty()) return false;
    worksDirOut = dir;
    return true;
}

bool worksSaveSettings(const std::string& settingsPath, const std::string& worksDir, std::string& err) {
    err.clear();
    if (settingsPath.empty()) { err = "empty settings path"; return false; }
    fs::path sp = fs::u8path(settingsPath);
    std::error_code ec;
    if (!sp.parent_path().empty()) fs::create_directories(sp.parent_path(), ec);
    Json j = Json::object();
    j.set("version", 1);
    j.set("worksDir", worksDir);
    if (!writeTextFileUtf8(settingsPath, j.dump(2) + "\n")) { err = "cannot write settings file '" + settingsPath + "'"; return false; }
    return true;
}

bool worksDirUsable(const std::string& dir) {
    if (dir.empty()) return false;
    std::error_code ec;
    fs::path p = fs::u8path(dir);
    if (!fs::exists(p, ec) || !fs::is_directory(p, ec)) return false;
    fs::path probe = p / fs::u8path(".sfwrite_probe.tmp");
    {
        std::ofstream f(probe, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.put('x');
        if (!f) return false;
    }
    fs::remove(probe, ec);
    return true;
}

bool worksEnsureDir(const std::string& dir, std::string& err) {
    err.clear();
    if (dir.empty()) { err = "empty works folder path"; return false; }
    std::error_code ec;
    fs::path p = fs::u8path(dir);
    if (!fs::exists(p, ec)) {
        fs::create_directories(p, ec);
        if (ec) { err = "cannot create works folder '" + dir + "': " + ec.message(); return false; }
    }
    if (!fs::is_directory(p, ec)) { err = "works folder is not a directory: " + dir; return false; }
    if (!worksDirUsable(dir)) { err = "works folder is not writable: " + dir; return false; }
    return true;
}

namespace {

fs::path currentExeDir() {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buf[4096];
    DWORD n = GetModuleFileNameW(nullptr, buf, 4095);
    if (n > 0 && n < 4095) { buf[n] = 0; return fs::path(buf).parent_path(); }
#endif
    return fs::current_path(ec);
}

}  // namespace

std::string worksMcpConfigFileName() { return mcpConfigFileName(); }

std::string worksMcpConfigPath(const std::string& worksDir) {
    if (worksDir.empty()) return std::string();
    return (fs::u8path(worksDir) / fs::u8path(worksMcpConfigFileName())).u8string();
}

std::string worksMcpExePath() {
    fs::path d = currentExeDir();
    if (d.empty()) return "kubriva-mcp.exe";
    return (d / "kubriva-mcp.exe").u8string();
}

std::string worksProjectRoot() {
    std::error_code ec;
    auto hasMarkers = [](const fs::path& p) {
        if (p.empty()) return false;
        std::error_code e;
        return fs::is_directory(p / "examples", e) || fs::is_directory(p / "schema", e);
    };
    fs::path cwd = fs::current_path(ec);
    if (hasMarkers(cwd)) return cwd.u8string();
    fs::path exeDir = currentExeDir();
    if (!exeDir.empty() && exeDir.has_parent_path()) {
        if (hasMarkers(exeDir.parent_path())) return exeDir.parent_path().u8string();
        if (hasMarkers(exeDir)) return exeDir.u8string();
        return exeDir.parent_path().u8string();
    }
    return cwd.u8string();
}

bool worksIsMcpConfigFile(const std::string& file) { return mcpIsUniversalConfigFile(file); }

bool worksWriteMcpConfig(const std::string& worksDirIn, std::string& outPath, std::string& err,
                         const std::string& rootIn, const std::string& mcpExeIn) {
    outPath.clear();
    err.clear();
    if (worksDirIn.empty()) { err = "empty works folder path"; return false; }
    if (!worksDirUsable(worksDirIn) && !worksEnsureDir(worksDirIn, err)) return false;
    std::string root = rootIn.empty() ? worksProjectRoot() : rootIn;
    std::string exe = mcpExeIn.empty() ? worksMcpExePath() : mcpExeIn;
    return mcpWriteUniversalConfig(worksDirIn, root, exe, outPath, err);
}

std::string worksFindMcpConfig(const std::string& worksDir) { return mcpFindUniversalConfig(worksDir); }

bool worksRemoveMcpConfig(const std::string& worksDir, std::vector<std::string>& removed, std::string& err) {
    return mcpRemoveUniversalConfigs(worksDir, removed, err);
}

std::string worksSlug(const std::string& title) {
    std::string out;
    bool lastDash = false;
    for (size_t i = 0; i < title.size();) {
        unsigned char c = (unsigned char)title[i];
        if (c >= 0x80) {
            size_t len = 1;
            if ((c & 0xE0) == 0xC0) len = 2;
            else if ((c & 0xF0) == 0xE0) len = 3;
            else if ((c & 0xF8) == 0xF0) len = 4;
            if (i + len > title.size()) break;
            out.append(title, i, len);
            i += len;
            lastDash = false;
            continue;
        }
        if (std::isalnum(c)) {
            out.push_back((char)std::tolower(c));
            lastDash = false;
        } else if (c == ' ' || c == '-' || c == '_' || c == '.') {
            if (!out.empty() && !lastDash) { out.push_back('-'); lastDash = true; }
        }
        i++;
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.size() > 64) {
        size_t n = 64;
        while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80) n--;
        out.resize(n);
        while (!out.empty() && out.back() == '-') out.pop_back();
    }
    if (out.empty()) out = "work";
    // Windows reserved device names (CON, PRN, AUX, NUL, COM1..9, LPT1..9)
    std::string low = lowerAscii(out);
    bool reserved = (low == "con" || low == "prn" || low == "aux" || low == "nul");
    if (!reserved && low.size() == 4 && (low.compare(0, 3, "com") == 0 || low.compare(0, 3, "lpt") == 0) && low[3] >= '1' && low[3] <= '9') reserved = true;
    if (reserved) out = "work-" + out;
    return out;
}

std::string worksFileName(const std::string& id) { return id + ".sfwork.json"; }
std::string worksUri(const std::string& id) { return "kubriva://works/" + id; }

bool worksReadFile(const std::string& file, Json& envelope, WorkInfo& info, std::string& err) {
    err.clear();
    std::string text;
    if (!readTextFileUtf8(file, text)) { err = "cannot read work file '" + file + "'"; return false; }
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    Json j;
    JsonError je;
    if (!parseJson(text, j, je)) { err = "not a Kubriva work (invalid JSON: " + je.message + ")"; return false; }
    if (!j.isObject()) { err = "not a Kubriva work (JSON root is not an object)"; return false; }
    std::string fmt = jsonStr(j, "format");
    // Old works saved before the rename carry format "sceneforge.work" and must stay readable.
    if (fmt != "kubriva.work" && fmt != "sceneforge.work") { err = "not a Kubriva work (missing format 'kubriva.work')"; return false; }
    const Json* sc = j.get("scene");
    if (!sc || !sc->isObject()) { err = "not a Kubriva work (missing scene object)"; return false; }
    envelope = std::move(j);
    info = WorkInfo();
    info.file = file;
    info.id = jsonStr(envelope, "id");
    if (info.id.empty()) info.id = idFromFileName(file);
    info.title = jsonStr(envelope, "title");
    if (info.title.empty()) info.title = jsonStr(*sc, "name", info.id);
    info.kind = jsonStr(envelope, "kind");
    if (info.kind.empty()) info.kind = (sceneClipCount(*sc) > 0 || sceneDuration(*sc) > 0.0) ? "animation" : "scene";
    info.source = jsonStr(envelope, "source");
    info.created = jsonStr(envelope, "created");
    info.updated = jsonStr(envelope, "updated");
    info.nodes = (int)jsonNum(envelope, "nodes", (double)sceneNodeCount(*sc));
    info.clips = (int)jsonNum(envelope, "clips", (double)sceneClipCount(*sc));
    info.duration = jsonNum(envelope, "duration", sceneDuration(*sc));
    info.previewB64 = jsonStr(envelope, "preview");
    return true;
}

bool worksList(const std::string& dir, std::vector<WorkInfo>& out, std::string* err) {
    out.clear();
    auto setErr = [&](const std::string& e) { if (err) *err = e; };
    if (dir.empty()) { setErr("works folder is not selected"); return false; }
    if (!worksDirUsable(dir)) { setErr("works folder is unavailable: " + dir); return false; }
    std::error_code ec;
    fs::path dp = fs::u8path(dir);
    for (fs::directory_iterator it(dp, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ec2;
        if (!it->is_regular_file(ec2)) continue;
        std::string name = it->path().filename().u8string();
        if (!endsWithNoCase(name, ".sfwork.json")) continue;
        Json env;
        WorkInfo wi;
        std::string e;
        if (!worksReadFile(it->path().u8string(), env, wi, e)) continue;  // foreign / broken files are ignored
        out.push_back(std::move(wi));
    }
    std::sort(out.begin(), out.end(), [](const WorkInfo& a, const WorkInfo& b) {
        if (a.updated != b.updated) return a.updated > b.updated;
        return a.id < b.id;
    });
    return true;
}

bool worksFindByRef(const std::string& dir, const std::string& ref, WorkInfo& out, std::string& err) {
    err.clear();
    if (dir.empty()) { err = "works folder is not selected (choose it in kubriva-gui.exe or pass --works <dir>)"; return false; }
    std::vector<WorkInfo> list;
    if (!worksList(dir, list, &err)) return false;
    std::string r = lowerAscii(ref);
    std::string rId = r;
    if (endsWithNoCase(rId, ".sfwork.json")) rId = rId.substr(0, rId.size() - 12);
    for (const WorkInfo& w : list) if (lowerAscii(w.id) == rId) { out = w; return true; }
    for (const WorkInfo& w : list) if (lowerAscii(w.title) == r) { out = w; return true; }
    for (const WorkInfo& w : list) {
        std::string fn = fs::u8path(w.file).filename().u8string();
        if (lowerAscii(fn) == r) { out = w; return true; }
    }
    err = "work not found: '" + ref + "' (available: ";
    if (list.empty()) err += "none";
    else for (size_t i = 0; i < list.size(); i++) err += (i ? ", " : "") + list[i].id;
    err += ")";
    return false;
}

bool worksRenderPreview(const Scene& scene, double time, int targetW, int targetH, std::string& pngBase64, int* outW, int* outH) {
    pngBase64.clear();
    int w0 = std::max(1, scene.render.width), h0 = std::max(1, scene.render.height);
    if (targetW < 16) targetW = 16;
    if (targetH < 16) targetH = 16;
    double scale = std::min((double)targetW / (double)w0, (double)targetH / (double)h0);
    int pw = std::max(16, (int)std::lround((double)w0 * scale));
    int ph = std::max(16, (int)std::lround((double)h0 * scale));
    pw = std::min(pw, targetW);
    ph = std::min(ph, targetH);
    RenderRequest req;
    req.width = pw;
    req.height = ph;
    req.ssaa = 1;
    req.time = std::max(0.0, time);
    Image img = renderScene(scene, req);
    if (img.width <= 0 || img.height <= 0 || img.rgb.empty()) return false;
    std::string png = encodePng(img.width, img.height, 3, img.rgb.data());
    if (png.empty()) return false;
    pngBase64 = base64Encode((const uint8_t*)png.data(), png.size());
    if (outW) *outW = img.width;
    if (outH) *outH = img.height;
    return true;
}

bool worksEnsureThumb(WorkInfo& w) {
    if (!w.thumbRgba.empty() && w.thumbW > 0 && w.thumbH > 0) return true;
    w.thumbRgba.clear();
    w.thumbW = w.thumbH = 0;
    if (!w.previewB64.empty()) {
        std::vector<uint8_t> png;
        int tw = 0, th = 0;
        std::string derr;
        if (base64Decode(w.previewB64, png) && decodePngBytes(png.data(), png.size(), tw, th, w.thumbRgba, derr) && tw > 0 && th > 0) {
            w.thumbW = tw; w.thumbH = th;
            return true;
        }
        w.thumbRgba.clear();
    }
    // Fallback: render a small preview from the scene stored in the file.
    Json env;
    WorkInfo tmp;
    std::string e;
    if (!worksReadFile(w.file, env, tmp, e)) return false;
    const Json* sc = env.get("scene");
    if (!sc || !sc->isObject()) return false;
    fs::path fp = fs::u8path(w.file);
    LoadResult lr = loadSceneFromJson(*sc, fp.parent_path().u8string());
    if (!lr.ok) return false;
    std::string b64;
    int pw = 0, ph = 0;
    if (!worksRenderPreview(lr.scene, 0.35, 144, 108, b64, &pw, &ph)) return false;
    std::vector<uint8_t> png;
    int tw = 0, th = 0;
    std::string derr;
    if (!base64Decode(b64, png) || !decodePngBytes(png.data(), png.size(), tw, th, w.thumbRgba, derr) || tw <= 0 || th <= 0) return false;
    w.thumbW = tw; w.thumbH = th;
    return true;
}

bool worksSave(const std::string& dir, const Json& sceneJson, const Scene& scene, const WorkSaveOptions& opt,
               WorkInfo& out, bool& updatedExisting, std::string& err) {
    err.clear();
    updatedExisting = false;
    if (dir.empty()) { err = "works folder is not selected (choose it on first launch of kubriva-gui.exe or pass --works <dir>)"; return false; }
    // Explicit/selected folder that does not exist yet is created on first save (e.g. --works D:\...\works).
    if (!worksDirUsable(dir) && !worksEnsureDir(dir, err)) return false;
    if (!sceneJson.isObject()) { err = "scene must be a JSON object"; return false; }

    std::string kind = opt.kind;
    if (kind.empty() || kind == "auto") kind = (scene.anim.clips.empty() && scene.anim.timeline.empty()) ? "scene" : "animation";
    if (kind != "scene" && kind != "animation") { err = "unknown work kind '" + kind + "' (expected scene, animation or auto)"; return false; }
    {
        // Keep the universal MCP config for this works folder up to date (one file for all AI clients).
        std::string cfgPath, cfgErr;
        worksWriteMcpConfig(dir, cfgPath, cfgErr);
    }

    std::string title = opt.title.empty() ? scene.name : opt.title;
    if (title.empty()) title = "work";
    std::string baseId = !opt.id.empty() ? worksSlug(opt.id) : worksSlug(title);
    std::string id = baseId;
    fs::path dirP = fs::u8path(dir);
    auto targetFor = [&](const std::string& wid) { return dirP / fs::u8path(worksFileName(wid)); };
    std::error_code ec;
    std::string created = worksNowIso();
    bool existed = false;
    if (opt.overwrite) {
        fs::path target = targetFor(id);
        if (fs::exists(target, ec)) {
            Json oldEnv;
            WorkInfo oldInfo;
            std::string e;
            if (worksReadFile(target.u8string(), oldEnv, oldInfo, e)) {
                if (!oldInfo.created.empty()) created = oldInfo.created;
                existed = true;
            } else {
                // never clobber a file that is not a Kubriva work: pick a fresh id instead
                int n = 2;
                while (fs::exists(targetFor(baseId + "-" + std::to_string(n)), ec)) n++;
                id = baseId + "-" + std::to_string(n);
            }
        }
    } else {
        int n = 2;
        while (fs::exists(targetFor(id), ec)) { id = baseId + "-" + std::to_string(n++); }
    }

    Json env = Json::object();
    env.set("format", "kubriva.work");
    env.set("version", 1);
    env.set("id", id);
    env.set("title", title);
    env.set("kind", kind);
    env.set("source", opt.source.empty() ? std::string("json") : opt.source);
    env.set("created", created);
    env.set("updated", worksNowIso());
    env.set("nodes", (int)scene.nodes.size());
    env.set("clips", (int)scene.anim.clips.size());
    env.set("duration", (double)sceneDuration(sceneJson));
    std::string previewB64;
    if (opt.preview) {
        if (worksRenderPreview(scene, opt.previewTime, 160, 120, previewB64)) env.set("preview", previewB64);
    }
    env.set("scene", sceneJson);

    std::string fullPath = targetFor(id).u8string();
    if (!writeTextFileUtf8(fullPath, env.dump(2) + "\n")) { err = "cannot write work file '" + fullPath + "'"; return false; }

    out = WorkInfo();
    out.id = id;
    out.file = fullPath;
    out.title = title;
    out.kind = kind;
    out.source = opt.source.empty() ? std::string("json") : opt.source;
    out.created = created;
    out.updated = jsonStr(env, "updated");
    out.nodes = (int)scene.nodes.size();
    out.clips = (int)scene.anim.clips.size();
    out.duration = sceneDuration(sceneJson);
    out.previewB64 = previewB64;
    updatedExisting = existed;
    return true;
}

bool worksDelete(const std::string& file, std::string& err) {
    err.clear();
    if (file.empty()) { err = "empty work file path"; return false; }
    std::error_code ec;
    fs::path p = fs::u8path(file);
    if (!fs::exists(p, ec)) { err = "work file not found: " + file; return false; }
    if (!fs::remove(p, ec) || ec) { err = "cannot delete work file '" + file + "': " + (ec ? ec.message() : std::string("unknown error")); return false; }
    return true;
}

}  // namespace sf
