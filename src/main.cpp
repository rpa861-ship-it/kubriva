// SceneForge — CLI entry point
#include "scene.hpp"
#include "anim.hpp"
#include "render.hpp"
#include "mcp.hpp"
#include "works.hpp"
#include "viewer.hpp"
#include "version.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace sf;

static void printDiags(const LoadResult& r) {
    for (const auto& d : r.diags) std::printf("%s\n", d.toString().c_str());
}

static std::string hexOf(const Vec3& linear) {
    Vec3 s = linearToSrgb(linear);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", (int)std::lround(clampf(s.x, 0, 1) * 255), (int)std::lround(clampf(s.y, 0, 1) * 255), (int)std::lround(clampf(s.z, 0, 1) * 255));
    return buf;
}

static const char* propName(Property p) {
    switch (p) {
        case Property::Position: return "position";
        case Property::Rotation: return "rotation";
        case Property::Scale: return "scale";
        case Property::Color: return "color";
        case Property::Emissive: return "emissive";
        case Property::Opacity: return "opacity";
        case Property::Intensity: return "intensity";
        case Property::Visible: return "visible";
    }
    return "?";
}

static void printInfo(const Scene& s) {
    std::printf("Scene: %s\n", s.name.c_str());
    if (!s.sourcePath.empty()) std::printf("Source: %s\n", s.sourcePath.c_str());
    const RenderSettings& r = s.render;
    std::printf("Render: %dx%d, ssaa=%d, shadows=%s, exposure=%.2f, ambient=%s*%.2f, environment=%s*%.2f\n", r.width, r.height, r.ssaa, r.shadows ? "on" : "off", r.exposure, hexOf(r.ambient).c_str(), r.ambientIntensity, r.environment ? "on" : "off", r.envIntensity);
    if (r.gradient) std::printf("Background: gradient %s -> %s\n", hexOf(r.gradientTop).c_str(), hexOf(r.gradientBottom).c_str());
    else std::printf("Background: %s\n", hexOf(r.background).c_str());
    const CameraSettings& c = s.camera;
    if (c.autoFrame) std::printf("Camera: auto-frame (fov=%.1f)\n", c.fov);
    else std::printf("Camera: pos=(%.3g,%.3g,%.3g) target=%s(%.3g,%.3g,%.3g) fov=%.1f\n", c.position.x, c.position.y, c.position.z, c.targetSet ? "" : "auto ", c.target.x, c.target.y, c.target.z, c.fov);
    std::printf("Nodes (%d):\n", (int)s.nodes.size());
    for (const Node& n : s.nodes) {
        std::printf("  - %s", n.id.c_str());
        if (n.parent >= 0) std::printf(" (parent: %s)", s.nodes[n.parent].id.c_str());
        if (!n.visible) std::printf(" [hidden]");
        if (n.mesh) {
            std::printf(" [mesh: %d verts, %d tris, color=%s, metallic=%.2f, roughness=%.2f, opacity=%.2f%s]",
                        (int)n.mesh->verts.size(), (int)(n.mesh->indices.size() / 3), hexOf(n.material.color).c_str(),
                        n.material.metallic, n.material.roughness, n.material.opacity, n.material.doubleSided ? ", doubleSided" : "");
        }
        if (n.lightType == LightType::Directional) std::printf(" [directional light, dir=(%.2f,%.2f,%.2f), color=%s, intensity=%.2f, shadow=%s]", n.lightDirection.x, n.lightDirection.y, n.lightDirection.z, hexOf(n.lightColor).c_str(), n.lightIntensity, n.lightShadow ? "on" : "off");
        if (n.lightType == LightType::Point) std::printf(" [point light, color=%s, intensity=%.2f, range=%.2f, shadow=%s]", hexOf(n.lightColor).c_str(), n.lightIntensity, n.lightRange, n.lightShadow ? "on" : "off");
        if (n.lightType == LightType::Spot) std::printf(" [spot light, dir=(%.2f,%.2f,%.2f), color=%s, intensity=%.2f, range=%.2f, angle=%.1f, penumbra=%.2f, shadow=%s]", n.lightDirection.x, n.lightDirection.y, n.lightDirection.z, hexOf(n.lightColor).c_str(), n.lightIntensity, n.lightRange, n.lightAngle, n.lightPenumbra, n.lightShadow ? "on" : "off");
        if (n.isGltfWrapper) std::printf(" [gltf wrapper]");
        std::printf("\n");
    }
    std::printf("Animations: %d clip(s)\n", (int)s.anim.clips.size());
    for (const Clip& c2 : s.anim.clips) {
        std::printf("  clip '%s': duration=%.3gs, loop=%s, speed=%.2f, tracks=%d\n", c2.name.c_str(), c2.duration,
                    c2.loop == LoopMode::Loop ? "loop" : (c2.loop == LoopMode::Once ? "once" : "pingpong"), c2.speed, (int)c2.tracks.size());
        for (const AnimTrack& tr : c2.tracks) {
            const char* nid = (tr.node >= 0 && tr.node < (int)s.nodes.size()) ? s.nodes[tr.node].id.c_str() : "?";
            std::printf("    - %s.%s (%d keys, %.2fs..%.2fs)\n", nid, propName(tr.prop), (int)tr.keys.size(),
                        tr.keys.empty() ? 0.0f : tr.keys.front().time, tr.keys.empty() ? 0.0f : tr.keys.back().time);
        }
    }
    if (!s.anim.autoplay.empty()) std::printf("  autoplay: %s\n", s.anim.autoplay.c_str());
    if (!s.anim.timeline.empty()) {
        std::printf("  timeline (%d events):\n", (int)s.anim.timeline.size());
        for (const TimelineEvent& e : s.anim.timeline) {
            const char* an = e.action == TimelineAction::Play ? "play" : (e.action == TimelineAction::Crossfade ? "crossfade" : "stop");
            if (e.action == TimelineAction::Crossfade) std::printf("    at %.3fs: %s '%s' (duration %.3fs)\n", e.at, an, e.clip.c_str(), e.duration);
            else if (e.clip.empty()) std::printf("    at %.3fs: %s\n", e.at, an);
            else std::printf("    at %.3fs: %s %s\n", e.at, an, e.clip.c_str());
        }
    }
}

static bool saveImage(const Image& img, const std::string& path, std::string& err) {
    std::string png = encodePng(img.width, img.height, 3, img.rgb.data());
    if (png.empty()) { err = "failed to encode PNG"; return false; }
    if (!writeFileBytes(path, png.data(), png.size())) { err = "cannot write file '" + path + "'"; return false; }
    return true;
}

static bool parseFloatList(const std::string& s, std::vector<float>& out) {
    out.clear();
    size_t start = 0;
    while (start <= s.size()) {
        size_t comma = s.find(',', start);
        std::string tok = s.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (tok.empty()) return false;
        char* end = nullptr;
        float v = std::strtof(tok.c_str(), &end);
        if (!end || *end != '\0') return false;
        out.push_back(v);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return !out.empty();
}

static bool parseVec3Arg(const std::string& s, Vec3& out) {
    std::vector<float> v;
    if (!parseFloatList(s, v) || v.size() != 3) return false;
    out = {v[0], v[1], v[2]};
    return true;
}

static void printHelp() {
    std::printf(
        "SceneForge — декларативный 3D-движок для ИИ (сцена = JSON, движок = C++)\n"
        "\n"
        "Использование:\n"
        "  sceneforge validate <scene.json>            проверить сцену (ошибки с путями и подсказками)\n"
        "  sceneforge info <scene.json>                краткая сводка по сцене\n"
        "  sceneforge render <scene.json> [опции]      отрендерить кадр(ы) в PNG (софтверный рендерер)\n"
        "      -o <out.png>        выходной файл (по умолчанию render.png)\n"
        "      --time <t>          время анимации в секундах (по умолчанию 0)\n"
        "      --clip <name>       играть только указанный клип (--time = локальное время клипа)\n"
        "      --width <N> --height <N> --ssaa <1..4>\n"
        "      --camera x,y,z      переопределить позицию камеры\n"
        "      --target x,y,z      переопределить точку взгляда\n"
        "      --fov <deg>         переопределить угол обзора\n"
        "      --frames t1,t2,...  отрендерить несколько моментов времени\n"
        "      --sheet <out.png>   контактный лист (сетка кадров) для --frames\n"
        "      --cols <N>          число колонок в контактном листе\n"
        "  sceneforge export <scene.json> -o <out.glb> экспорт в glTF 2.0 binary (.glb), анимации запекаются\n"
        "      --fps <N>           частота запекания анимации (по умолчанию 30)\n"
        "  sceneforge new <template> [-o file.json]    создать стартовую сцену (basic, product, animation, empty)\n"
        "  sceneforge view <scene.json>                GUI-окно (OpenGL 3.3, то же, что sceneforge-gui.exe)\n"
        "  sceneforge work save <scene.json> [--title <name>] [--id <id>] [--kind scene|animation|auto] [--no-preview]\n"
        "      сохранить работу ИИ: один файл <id>.sfwork.json в папке работ (сцена + миниатюра);\n"
        "      --works <dir> | --settings <file> (по умолчанию: env SCENEFORGE_WORKS, затем настройки GUI)\n"
        "  sceneforge work list [--json]               список работ в папке работ\n"
        "  sceneforge work delete <id|title|file>      удалить работу (удаляет её файл из папки)\n"
        "  sceneforge work mcp [--json]                записать универсальный MCP-конфиг sceneforge-mcp.json в папку работ\n"
        "  sceneforge mcp [--root <dir>] [--works <dir>] [--settings <file>]  MCP-сервер по stdio\n"
        "  (отдельные программы: sceneforge-mcp.exe — headless MCP для ИИ, sceneforge-gui.exe — окно + --mcp)\n"
        "  sceneforge help | version\n"
        "\n"
        "Формат сцены: schema/scene.schema.json, примеры: examples/, руководство для ИИ: AGENTS.md\n");
}

static const char* kTemplateEmpty = R"({
  "version": 1,
  "name": "empty",
  "render": { "width": 800, "height": 600, "background": "#0d1018", "ssaa": 2, "shadows": true },
  "nodes": []
}
)";

static const char* kTemplateBasic = R"({
  "version": 1,
  "name": "basic",
  "render": {
    "width": 800, "height": 600, "ssaa": 2, "shadows": true,
    "background": { "top": "#1b2438", "bottom": "#07090f" }
  },
  "camera": { "fov": 45 },
  "lights": [
    { "id": "sun", "type": "directional", "direction": [-1.0, -1.0, 0.4], "color": "#fff4e0", "intensity": 2.3, "shadow": true }
  ],
  "nodes": [
    { "id": "ground", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#2c3340", "roughness": 0.95 } },
    { "id": "cube", "position": [0, 0.5, 0], "rotation": [0, 25, 0],
      "mesh": { "type": "box", "size": 1 }, "material": { "color": "#ff7a2f", "roughness": 0.45 } }
  ]
}
)";

static const char* kTemplateProduct = R"({
  "version": 1,
  "name": "product",
  "render": {
    "width": 900, "height": 700, "ssaa": 3, "shadows": true, "exposure": 1.05,
    "background": { "top": "#2a2f3a", "bottom": "#0c0e12" },
    "ambient": { "color": "#9fb4ff", "intensity": 0.25 }
  },
  "camera": { "fov": 35 },
  "lights": [
    { "id": "key", "type": "directional", "direction": [0.5, -1.0, 0.7], "color": "#fff1dd", "intensity": 3.0, "shadow": true },
    { "id": "rim", "type": "directional", "direction": [-0.8, -0.3, -0.9], "color": "#7fa8ff", "intensity": 1.4, "shadow": false },
    { "id": "fill", "type": "point", "position": [-2.5, 2.0, 2.0], "color": "#ffb27a", "intensity": 10, "range": 12 }
  ],
  "nodes": [
    { "id": "floor", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#14161c", "roughness": 0.35, "metallic": 0.1 } },
    { "id": "pedestal", "position": [0, 0.2, 0], "mesh": { "type": "cylinder", "radius": 1.15, "height": 0.4, "segments": 64 },
      "material": { "color": "#23262e", "roughness": 0.3, "metallic": 0.4 } },
    { "id": "product", "position": [0, 0.63, 0], "rotation": [0, 30, 0],
      "mesh": { "type": "torus", "radius": 0.55, "tube": 0.22, "segments": 64, "tubeSegments": 32 },
      "material": { "color": "#e8b04a", "metallic": 0.9, "roughness": 0.18 } }
  ],
  "animations": {
    "clips": {
      "turn": {
        "duration": 6, "loop": "loop",
        "tracks": [
          { "node": "product", "property": "rotation", "keys": [[0, [0, 30, 0]], [6, [0, 390, 0]]] }
        ]
      }
    },
    "autoplay": "turn"
  }
}
)";

static const char* kTemplateAnimation = R"({
  "version": 1,
  "name": "animation",
  "render": {
    "width": 800, "height": 600, "ssaa": 2, "shadows": true,
    "background": { "top": "#141c2e", "bottom": "#05070c" }
  },
  "camera": { "fov": 42 },
  "lights": [
    { "id": "sun", "type": "directional", "direction": [-0.9, -1.0, 0.35], "color": "#fff4e0", "intensity": 2.4, "shadow": true },
    { "id": "accent", "type": "point", "position": [2.2, 2.2, 1.5], "color": "#ff8a3d", "intensity": 14, "range": 14 }
  ],
  "nodes": [
    { "id": "ground", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#2a303c", "roughness": 0.9 } },
    { "id": "ball", "position": [-2.5, 0.5, 0], "mesh": { "type": "sphere", "radius": 0.5, "segments": 48, "rings": 24 },
      "material": { "color": "#4da3ff", "roughness": 0.25, "metallic": 0.15 } },
    { "id": "box", "position": [2.5, 0.5, 0], "mesh": { "type": "box", "size": 1 },
      "material": { "color": "#ff5e5e", "roughness": 0.4 } }
  ],
  "animations": {
    "clips": {
      "bounce": {
        "duration": 1.0, "loop": "loop",
        "tracks": [
          { "node": "ball", "property": "position", "keys": [
              [0, [-2.5, 0.5, 0], "easeOutQuad"],
              [0.4, [-2.5, 2.2, 0], "easeInQuad"],
              [0.8, [-2.5, 0.5, 0], "easeOutQuad"],
              [1.0, [-2.5, 0.5, 0]]
          ], "easing": "linear" },
          { "node": "ball", "property": "scale", "keys": [
              [0, [1.15, 0.8, 1.15]], [0.08, [0.92, 1.12, 0.92]], [0.4, [1, 1, 1]], [0.8, [1.15, 0.8, 1.15]], [1.0, [1.15, 0.8, 1.15]]
          ] }
        ]
      },
      "spincube": {
        "duration": 2.0, "loop": "loop",
        "tracks": [
          { "node": "box", "property": "rotation", "keys": [[0, [0, 0, 0]], [2, [0, 360, 0]]] }
        ]
      }
    },
    "autoplay": "bounce",
    "timeline": [
      { "at": 4.0, "action": "crossfade", "clip": "spincube", "duration": 0.6 }
    ]
  }
}
)";

static Json workInfoJson(const WorkInfo& w) {
    Json j = Json::object();
    j.set("id", w.id);
    j.set("title", w.title);
    j.set("kind", w.kind);
    j.set("source", w.source);
    j.set("file", w.file);
    j.set("uri", worksUri(w.id));
    j.set("created", w.created);
    j.set("updated", w.updated);
    j.set("nodes", w.nodes);
    j.set("clips", w.clips);
    j.set("duration", w.duration);
    j.set("hasPreview", !w.previewB64.empty());
    return j;
}

static int runWorkCommand(const std::vector<std::string>& args) {
    const char* usage =
        "usage:\n"
        "  sceneforge work save <scene.json> [--title <name>] [--id <id>] [--kind scene|animation|auto] [--no-preview] [--new]\n"
        "  sceneforge work list [--json]\n"
        "  sceneforge work show <id|title|file>\n"
        "  sceneforge work delete <id|title|file>\n"
        "  sceneforge work mcp [--json]                 записать универсальный MCP-конфиг в папку работ\n"
        "  options: --works <dir> | --settings <file>   (default: env SCENEFORGE_WORKS, then GUI settings)\n";
    if (args.size() < 2) { std::fprintf(stderr, "%s", usage); return 1; }
    const std::string& sub = args[1];
    std::string works, settings, title, id, kind = "auto";
    bool overwrite = true, preview = true, jsonOut = false;
    double previewTime = 0.35;
    std::vector<std::string> pos;
    for (size_t i = 2; i < args.size(); i++) {
        const std::string& a = args[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= args.size()) { std::fprintf(stderr, "sceneforge work: missing value for %s\n", name); std::exit(1); }
            return args[++i];
        };
        if (a == "--works" || a == "-w") works = need("--works");
        else if (a == "--settings") settings = need("--settings");
        else if (a == "--title") title = need("--title");
        else if (a == "--id") id = need("--id");
        else if (a == "--kind") kind = need("--kind");
        else if (a == "--time") previewTime = std::atof(need("--time").c_str());
        else if (a == "--no-preview") preview = false;
        else if (a == "--new" || a == "--no-overwrite") overwrite = false;
        else if (a == "--json") jsonOut = true;
        else if (!a.empty() && a[0] == '-' && a != "-") { std::fprintf(stderr, "sceneforge work: unknown option '%s'\n", a.c_str()); return 1; }
        else pos.push_back(a);
    }
    std::string dir = worksResolveDir(works, settings);
    auto noDir = [&]() {
        std::fprintf(stderr, "no works folder: pass --works <dir>, set SCENEFORGE_WORKS, or choose a folder on first launch of sceneforge-gui.exe\n");
        return 1;
    };
    if (sub == "save") {
        if (pos.empty()) { std::fprintf(stderr, "%s", usage); return 1; }
        const std::string& path = pos[0];
        std::vector<uint8_t> bytes;
        if (!readFileBytes(path, bytes)) { std::fprintf(stderr, "cannot read scene file '%s'\n", path.c_str()); return 1; }
        std::string text((const char*)bytes.data(), bytes.size());
        if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
        Json rootJson;
        JsonError je;
        if (!parseJson(text, rootJson, je)) {
            std::fprintf(stderr, "scene file '%s' is not valid JSON (line %d, col %d): %s\n", path.c_str(), je.line, je.col, je.message.c_str());
            return 1;
        }
        std::filesystem::path fp = std::filesystem::u8path(path);
        LoadResult lr = loadSceneFromJson(rootJson, fp.parent_path().u8string());
        if (!lr.ok) {
            std::fprintf(stderr, "scene validation failed (%d error(s)):\n", lr.errorCount);
            for (const auto& d : lr.diags) std::fprintf(stderr, "%s\n", d.toString().c_str());
            return 1;
        }
        if (dir.empty()) return noDir();
        WorkSaveOptions opt;
        opt.title = title; opt.id = id; opt.kind = kind; opt.source = "json";
        opt.overwrite = overwrite; opt.preview = preview; opt.previewTime = previewTime;
        WorkInfo info;
        bool updated = false;
        std::string err;
        if (!worksSave(dir, rootJson, lr.scene, opt, info, updated, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        if (jsonOut) {
            Json out = workInfoJson(info);
            out.set("updated", info.updated);
            std::printf("%s\n", out.dump(2).c_str());
            return 0;
        }
        std::printf("%s work '%s' (id: %s)\nkind: %s, nodes: %d, clips: %d, duration: %.3fs\nfile: %s\nuri: %s\n",
                    updated ? "Updated" : "Saved", info.title.c_str(), info.id.c_str(), info.kind.c_str(),
                    info.nodes, info.clips, info.duration, info.file.c_str(), worksUri(info.id).c_str());
        return 0;
    }
    if (sub == "mcp") {
        if (dir.empty()) return noDir();
        std::string err, cfgPath;
        if (!worksWriteMcpConfig(dir, cfgPath, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        if (jsonOut) {
            Json out = Json::object();
            out.set("worksDir", dir);
            out.set("mcpConfig", cfgPath);
            std::printf("%s\n", out.dump(2).c_str());
            return 0;
        }
        std::printf("Universal MCP config: %s\n", cfgPath.c_str());
        std::printf("MCP server 'sceneforge': %s --root <project> --works <works folder>\n", worksMcpExePath().c_str());
        std::printf("Clients: mcp-client.exe / Claude Desktop / Cursor read \"mcpServers\"; OpenCode reads \"mcp\".\n");
        std::printf("Check: mcp-client --config \"%s\" --tools sceneforge\n", cfgPath.c_str());
        return 0;
    }
    if (sub == "list") {
        if (dir.empty()) return noDir();
        std::vector<WorkInfo> list;
        std::string err;
        if (!worksList(dir, list, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        if (jsonOut) {
            Json out = Json::object();
            out.set("worksDir", dir);
            out.set("mcpConfig", worksFindMcpConfig(dir));
            out.set("count", (int)list.size());
            Json arr = Json::array();
            for (const WorkInfo& w : list) arr.push(workInfoJson(w));
            out.set("works", arr);
            std::printf("%s\n", out.dump(2).c_str());
            return 0;
        }
        std::printf("Works folder: %s (%d work(s))\n", dir.c_str(), (int)list.size());
        std::string cfgPath = worksFindMcpConfig(dir);
        if (!cfgPath.empty()) std::printf("MCP config: %s\n", cfgPath.c_str());
        for (const WorkInfo& w : list) {
            std::printf("  %-24s %-9s %-28s %2d nodes %2d clips  %s\n", w.id.c_str(), w.kind.c_str(), w.title.c_str(), w.nodes, w.clips, w.updated.c_str());
        }
        return 0;
    }
    if (sub == "show" || sub == "delete") {
        if (pos.empty()) { std::fprintf(stderr, "%s", usage); return 1; }
        if (dir.empty()) return noDir();
        WorkInfo wi;
        std::string err;
        if (!worksFindByRef(dir, pos[0], wi, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        if (sub == "show") {
            Json env;
            if (!worksReadFile(wi.file, env, wi, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
            std::printf("%s\n", env.dump(2).c_str());
            return 0;
        }
        if (!worksDelete(wi.file, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        std::printf("Deleted work '%s' (id: %s): removed file %s\n", wi.title.c_str(), wi.id.c_str(), wi.file.c_str());
        return 0;
    }
    std::fprintf(stderr, "unknown work command '%s'\n%s", sub.c_str(), usage);
    return 1;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) args.push_back(argv[i]);
    if (args.empty() || args[0] == "help" || args[0] == "--help" || args[0] == "-h") { printHelp(); return args.empty() ? 1 : 0; }
    const std::string& cmd = args[0];
    if (cmd == "version") { std::printf("SceneForge " SF_VERSION "\n"); return 0; }

    if (cmd == "work") return runWorkCommand(args);

    if (cmd == "mcp") {
        std::string root, works, settings;
        bool worksSet = false;
        for (size_t i = 1; i < args.size(); i++) {
            if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
            else if (args[i] == "--works" && i + 1 < args.size()) { works = args[++i]; worksSet = true; }
            else if (args[i] == "--settings" && i + 1 < args.size()) { settings = args[++i]; worksSet = true; }
        }
        if (worksSet) mcpSetWorksDir(worksResolveDir(works, settings));
        return runMcpServer(root);
    }

    if (cmd == "new") {
        if (args.size() < 2) { std::fprintf(stderr, "usage: sceneforge new <basic|product|animation|empty> [-o file.json]\n"); return 1; }
        const std::string& tpl = args[1];
        const char* content = nullptr;
        if (tpl == "basic") content = kTemplateBasic;
        else if (tpl == "product") content = kTemplateProduct;
        else if (tpl == "animation") content = kTemplateAnimation;
        else if (tpl == "empty") content = kTemplateEmpty;
        else { std::fprintf(stderr, "unknown template '%s' (available: basic, product, animation, empty)\n", tpl.c_str()); return 1; }
        std::string out;
        for (size_t i = 2; i < args.size(); i++) if (args[i] == "-o" && i + 1 < args.size()) out = args[++i];
        if (out.empty()) { std::printf("%s", content); return 0; }
        if (!writeFileBytes(out, content, std::strlen(content))) { std::fprintf(stderr, "cannot write '%s'\n", out.c_str()); return 1; }
        std::printf("wrote %s\n", out.c_str());
        return 0;
    }

    if (cmd != "validate" && cmd != "info" && cmd != "render" && cmd != "export" && cmd != "view") {
        std::fprintf(stderr, "unknown command '%s' (see sceneforge help)\n", cmd.c_str());
        return 1;
    }
    if (args.size() < 2) {
        printHelp();
        return 1;
    }
    std::string scenePath = args[1];

    if (cmd == "validate") {
        LoadResult r = loadSceneFromFile(scenePath);
        printDiags(r);
        if (r.ok) std::printf("OK: %s (%d warning(s), %d node(s), %d clip(s))\n", scenePath.c_str(), r.warningCount, (int)r.scene.nodes.size(), (int)r.scene.anim.clips.size());
        else std::printf("INVALID: %d error(s), %d warning(s)\n", r.errorCount, r.warningCount);
        return r.ok ? 0 : 2;
    }
    if (cmd == "info") {
        LoadResult r = loadSceneFromFile(scenePath);
        if (!r.ok) { printDiags(r); return 2; }
        for (const auto& d : r.diags) std::printf("%s\n", d.toString().c_str());
        printInfo(r.scene);
        return 0;
    }
    if (cmd == "render") {
        std::string out = "render.png", sheet, camS, tgtS, clipName;
        double time = 0.0;
        int width = 0, height = 0, ssaa = 0, cols = 0;
        float fov = -1;
        std::vector<float> frames;
        bool haveFrames = false;
        for (size_t i = 2; i < args.size(); i++) {
            const std::string& a = args[i];
            auto next = [&](const char* name) -> std::string {
                if (i + 1 >= args.size()) { std::fprintf(stderr, "missing value for %s\n", name); std::exit(1); }
                return args[++i];
            };
            if (a == "-o" || a == "--out") out = next("-o");
            else if (a == "--time" || a == "-t") time = std::atof(next("--time").c_str());
            else if (a == "--clip" || a == "-c") clipName = next("--clip");
            else if (a == "--width") width = std::atoi(next("--width").c_str());
            else if (a == "--height") height = std::atoi(next("--height").c_str());
            else if (a == "--ssaa") ssaa = std::atoi(next("--ssaa").c_str());
            else if (a == "--camera") camS = next("--camera");
            else if (a == "--target") tgtS = next("--target");
            else if (a == "--fov") fov = (float)std::atof(next("--fov").c_str());
            else if (a == "--frames") { if (!parseFloatList(next("--frames"), frames)) { std::fprintf(stderr, "bad --frames list\n"); return 1; } haveFrames = true; }
            else if (a == "--sheet") sheet = next("--sheet");
            else if (a == "--cols") cols = std::atoi(next("--cols").c_str());
            else { std::fprintf(stderr, "unknown option '%s' (see sceneforge help)\n", a.c_str()); return 1; }
        }
        LoadResult r = loadSceneFromFile(scenePath);
        if (!r.ok) { printDiags(r); return 2; }
        for (const auto& d : r.diags) std::printf("%s\n", d.toString().c_str());
        Scene scene = r.scene;
        if (!clipName.empty()) {
            int found = -1;
            for (size_t ci = 0; ci < scene.anim.clips.size(); ci++) if (scene.anim.clips[ci].name == clipName) found = (int)ci;
            if (found < 0) {
                std::fprintf(stderr, "unknown clip '%s' (available:", clipName.c_str());
                for (const Clip& cl : scene.anim.clips) std::fprintf(stderr, " %s", cl.name.c_str());
                std::fprintf(stderr, ")\n");
                return 1;
            }
            // play only this clip from t=0 (clip-local time), ignoring autoplay and timeline
            scene.anim.autoplay.clear();
            scene.anim.timeline.clear();
            TimelineEvent ev;
            ev.at = 0.0f;
            ev.action = TimelineAction::Play;
            ev.clip = clipName;
            scene.anim.timeline.push_back(ev);
        }
        RenderRequest base;
        base.width = width; base.height = height; base.ssaa = ssaa;
        if (!camS.empty() || !tgtS.empty() || fov > 0) {
            base.hasCamera = true;
            base.camera = scene.camera;
            if (!camS.empty()) {
                if (!parseVec3Arg(camS, base.camera.position)) { std::fprintf(stderr, "bad --camera (expected x,y,z)\n"); return 1; }
                base.camera.autoFrame = false;
            }
            if (!tgtS.empty()) {
                if (base.camera.autoFrame) { std::fprintf(stderr, "--target requires --camera (the scene camera has no explicit position)\n"); return 1; }
                if (!parseVec3Arg(tgtS, base.camera.target)) { std::fprintf(stderr, "bad --target (expected x,y,z)\n"); return 1; }
                base.camera.targetSet = true;
            }
            if (fov > 0) base.camera.fov = fov;
        }
        if (!haveFrames) {
            base.time = time;
            Image img = renderScene(scene, base);
            std::string err;
            if (!saveImage(img, out, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
            std::printf("rendered %dx%d t=%.3fs -> %s\n", img.width, img.height, time, out.c_str());
            return 0;
        }
        // multiple frames
        std::vector<Image> imgs;
        for (float ft : frames) {
            base.time = ft;
            imgs.push_back(renderScene(scene, base));
        }
        if (!sheet.empty()) {
            int n = (int)imgs.size();
            int c = cols > 0 ? cols : std::max(1, (int)std::ceil(std::sqrt((double)n)));
            while (c > n) c--;
            int rows = (n + c - 1) / c;
            int cw = imgs[0].width, ch = imgs[0].height;
            Image sh;
            sh.width = cw * c; sh.height = ch * rows;
            sh.rgb.assign((size_t)sh.width * sh.height * 3, 0);
            for (int k = 0; k < n; k++) {
                int cx = k % c, cy = k / c;
                for (int y = 0; y < ch; y++) {
                    std::memcpy(&sh.rgb[((size_t)(cy * ch + y) * sh.width + cx * cw) * 3], &imgs[k].rgb[(size_t)y * cw * 3], (size_t)cw * 3);
                }
            }
            std::string err;
            if (!saveImage(sh, sheet, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
            std::printf("sheet %dx%d (%d frames, %d cols, t =", sh.width, sh.height, n, c);
            for (float ft : frames) std::printf(" %.2f", ft);
            std::printf(") -> %s\n", sheet.c_str());
            return 0;
        }
        // individual files
        std::string baseOut = out;
        if (baseOut.size() > 4 && baseOut.substr(baseOut.size() - 4) == ".png") baseOut = baseOut.substr(0, baseOut.size() - 4);
        for (size_t k = 0; k < imgs.size(); k++) {
            char idx[32];
            std::snprintf(idx, sizeof(idx), "_f%02d.png", (int)k);
            std::string p = baseOut + idx;
            std::string err;
            if (!saveImage(imgs[k], p, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
            std::printf("frame %d t=%.3fs -> %s\n", (int)k, frames[k], p.c_str());
        }
        return 0;
    }
    if (cmd == "export") {
        std::string out;
        float fps = 30.0f;
        for (size_t i = 2; i < args.size(); i++) {
            const std::string& a = args[i];
            if ((a == "-o" || a == "--out") && i + 1 < args.size()) out = args[++i];
            else if (a == "--fps" && i + 1 < args.size()) fps = (float)std::atof(args[++i].c_str());
            else { std::fprintf(stderr, "unknown option '%s'\n", a.c_str()); return 1; }
        }
        if (out.empty()) { std::fprintf(stderr, "usage: sceneforge export <scene.json> -o out.glb [--fps 30]\n"); return 1; }
        LoadResult r = loadSceneFromFile(scenePath);
        if (!r.ok) { printDiags(r); return 2; }
        std::string err;
        if (!exportGlbFile(r.scene, out, fps, err)) { std::fprintf(stderr, "export failed: %s\n", err.c_str()); return 1; }
        std::printf("exported -> %s\n", out.c_str());
        return 0;
    }
    if (cmd == "view") {
        LoadResult r = loadSceneFromFile(scenePath);
        if (!r.ok) { printDiags(r); return 2; }
        for (const auto& d : r.diags) std::printf("%s\n", d.toString().c_str());
        return runViewer(r.scene);
    }
    std::fprintf(stderr, "unknown command '%s' (see sceneforge help)\n", cmd.c_str());
    return 1;
}
