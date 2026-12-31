// SceneForge — MCP server (JSON-RPC 2.0 over stdio, newline-delimited messages)
// Gives AI agents stateless, safe tools: validate / describe / render / export / templates / docs.
#include "mcp.hpp"
#include "scene.hpp"
#include "anim.hpp"
#include "render.hpp"
#include "works.hpp"
#include "version.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <filesystem>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#endif

namespace sf {

static const char* kGuide = R"GUIDE(# SceneForge — декларативный 3D-движок для ИИ

Ты НЕ пишешь код движка. Ты пишешь только JSON-описание сцены (`scene`), а движок SceneForge
валидирует его (ошибки с точным путём и подсказкой "did you mean"), рендерит PNG и экспортирует .glb.

## Рабочий цикл
1. `sceneforge_new_scene` (basic|product|animation|empty) — получить стартовую сцену.
2. Меняй JSON: узлы, материалы, свет, камеру, анимации.
3. `sceneforge_validate` {scene} — исправь ВСЕ ошибки (WARN можно игнорировать).
4. `sceneforge_render` {scene, time} — посмотри PNG (вернётся картинкой) и проверь композицию/свет.
5. `sceneforge_render_frames` {scene, times:[...]} — проверь анимацию в нескольких моментах.
6. `sceneforge_save_work` {scene, title} — сохранить готовую работу (сцену/анимацию) в папку работ ИИ:
   один самодостаточный файл `<id>.sfwork.json` (сцена + встроенное превью). В GUI-окне работа появится
   вкладкой с миниатюрой (открыть/удалить). Возвращает id, путь к файлу, ссылку `sceneforge://works/<id>`
   и картинку-превью (чтобы ты сразу видел, что сохранил).
7. `sceneforge_list_works` / `sceneforge_load_work` {work} / `sceneforge_view_work` {work, time?, clip?, times?} /
   `sceneforge_delete_work` {work} — список, загрузка (JSON + картинка-превью), просмотр работы картинкой
   (один момент времени или до 12 кадров, можно указать клип) и удаление работ (удаление = удаление файла работы).
   `sceneforge_view_work` показывает ЛЮБУЮ сохранённую работу — так ты видишь, что у тебя получилось, и можешь
   проверить/улучшить результат. Ресурсы MCP: `sceneforge://works` (список) и `sceneforge://works/<id>` (файл
   работы целиком). В папке работ лежит универсальный MCP-конфиг `sceneforge-mcp.json` (блоки `mcpServers` и `mcp`,
   `--root <проект> --works <папка работ>`): его понимают mcp-client.exe, OpenCode и Claude/Cursor; в GUI он
   пересоздаётся кнопкой «Сбросить»/меню «Работы».
8. `sceneforge_export_glb` {scene, out:"model.glb"} — экспорт для Blender/Three.js.

Все инструменты принимают `scene` как JSON-объект ИЛИ как строку с JSON. Пути `gltf.src` и `out`
относительны рабочей папке сервера.

## Формат сцены (version 1). Все поля опциональны, кроме указанных.
{
  "version": 1,
  "name": "my scene",
  "render": {
    "width": 800, "height": 600,
    "background": "#0d1018" | { "top": "#1b2438", "bottom": "#07090f" },
    "ssaa": 2,                  // 1..4 сглаживание (суперсэмплинг)
    "shadows": true,            // тени от источников с "shadow": true (directional/spot/point, до 4)
    "ambient": "#ffffff" | { "color": "#9fb4ff", "intensity": 0.25 },
    "exposure": 1.0,
    "environment": true,        // аналитическое студийное окружение (IBL-lite) для металлов/PBR
    "envIntensity": 1.0         // яркость окружения; 0 или environment:false — выключить
  },
  "camera": { "position": [6,4,8], "target": [0,1,0], "up": [0,1,0], "fov": 45, "near": 0.1, "far": 500 },
  // если "position" не задан — камера сама кадрирует сцену по центру и размеру
  "lights": [                   // сокращение: создаёт узлы-источники света
    { "id": "sun", "type": "directional", "direction": [-0.6,-1,-0.5], "color": "#fff4e0", "intensity": 2.6, "shadow": true },
    { "id": "lamp", "type": "point", "position": [2,3,1], "color": "#ffb27a", "intensity": 12, "range": 12, "shadow": true },
    { "id": "spot", "type": "spot", "position": [0,3,2], "direction": [0,-1,-0.5], "color": "#ffe2a8", "intensity": 30, "range": 12, "angle": 30, "penumbra": 0.35, "shadow": true }
  ],
  "nodes": [
    {
      "id": "cube",                       // уникальный id; если нет — генерируется
      "parent": "root",                   // ИЛИ вложенность через "children": [ ... ]
      "position": [0, 0.5, 0],
      "rotation": [0, 25, 0],             // эйлеровы углы в градусах, порядок XYZ (как в three.js)
      "quaternion": [0,0,0,1],            // альтернатива rotation: [x,y,z,w]
      "scale": 1,                         // число или [x,y,z]
      "visible": true,
      "mesh": { "type": "box", "size": [1,2,1] },
      "material": { "color": "#ff7a2f", "emissive": "#000000", "metallic": 0.0, "roughness": 0.45, "opacity": 1.0, "doubleSided": false },
      "light": { "type": "point", "color": "#ffffff", "intensity": 1.0, "range": 0 },  // или directional с "direction" и "shadow"; или spot с "direction", "angle", "penumbra", "range"
      "gltf": "models/helmet.glb"         // или { "src": "a.glb", "position": [...], "rotation": [...], "scale": ... }
    }
  ],
  "animations": {
    "clips": {
      "spin": {
        "duration": 2.0,                  // если не задано — максимальное время ключа
        "loop": "loop",                   // loop | once | pingpong | true | false
        "speed": 1.0,
        "tracks": [
          { "node": "cube", "property": "rotation", "easing": "linear",
            "keys": [ [0, [0,0,0]], [2, [0,360,0], "easeInOutCubic"] ] }
        ]
      }
    },
    "autoplay": "spin",
    "timeline": [                         // декларативный сценарий воспроизведения (без кода)
      { "at": 0.0, "action": "play", "clip": "idle" },
      { "at": 2.0, "action": "crossfade", "clip": "walk", "duration": 0.4 },
      { "at": 6.0, "action": "stop" }
    ]
  }
}

## Меши (mesh.type)
Базовые примитивы:
- "box": size (число или [x,y,z], по умолчанию 1)
- "sphere": radius (0.5), segments (32), rings (16)
- "plane": size (число или [width, depth], по умолчанию 1); лежит в плоскости XZ, смотрит в +Y, двусторонний
- "cylinder": radius (0.5) | radiusTop/radiusBottom, height (1), segments (32), caps (true)
- "cone": radius (0.5), height (1), segments (32)
- "torus": radius (1), tube (0.3), segments (32), tubeSegments (16)
- "capsule": radius (0.3), height (1.6, полная высота >= 2*radius), segments (24), capSegments (8)
Процедурные тела (для детализированных моделей):
- "extrude": points [[x,y],...] (внешний контур в плоскости XY, порядок любой, без самопересечений), holes [[[x,y],...],...]
  (отверстия внутри контура), depth (1, толщина по Z, центрировано по z=0), bevel (0, фаска-склейка кромок по Z).
  Идеально для плоских деталей: рукоять, затвор, рама, спусковая скоба, пластины с вырезами/окнами, магазин.
- "lathe": profile [[r,y],...] (r>=0, вращение вокруг оси Y), segments (32), smooth (true).
  Тела вращения: ствол, дульный тормоз, патрон/пуля, колбы, рукояти, винты, прицелы, навершия. Замкнутый профиль = сплошное тело.
- "sweep": points [[x,y,z],...], radius (0.1), segments (16), closed (false), caps (true).
  Труба постоянного радиуса вдоль 3D-ломаной: спусковая скоба, провода, пружины, ручки, перила.
- "helix": radius (0.3), tube (0.04), height (1), coils (6), segments (8), pointsPerCoil (16).
  Винтовая пружина вдоль оси Y (центр в 0): возвратная пружина, амортизатор.
Можно писать строкой: "mesh": "box".

## Свойства треков (property)
position, rotation ([x,y,z] градусы ИЛИ кватернион [x,y,z,w]), scale (число или [x,y,z]),
color (#hex | имя | [r,g,b] 0..1; у меша — цвет материала, у света — цвет света), emissive,
opacity (0..1), intensity (яркость света), visible (true/false — скрыть/показать узел; скрытый свет не светит).
Ключ: [time, value] или [time, value, "easing"] или { "time":0, "value":[...], "easing":"..." }.

Easing: linear, step, easeInQuad, easeOutQuad, easeInOutQuad, easeInCubic, easeOutCubic, easeInOutCubic,
easeInQuart, easeOutQuart, easeInOutQuart, easeInSine, easeOutSine, easeInOutSine, easeInExpo, easeOutExpo,
easeInOutExpo, easeInBack, easeOutBack, easeInOutBack, easeOutBounce, easeOutElastic.

## Цвета
"#rrggbb", "#rgb", имена (red, orange, gold, skyblue, ...), [r,g,b] в диапазоне 0..1. Экспозиция/тонмаппинг
применяются движком: задавай "нормальные" sRGB-цвета.

## Ориентиры по свету и PBR
- directional intensity 2..3.5 (основной свет), 0.8..1.5 (контровой/заполняющий)
- point intensity 8..25 при range 8..15 (или 1..4 без range)
- spot: angle 20..45° (полуугол конуса), penumbra 0.2..0.5, intensity 15..40 при range 8..15; direction — ось конуса
- тени: "shadow": true у directional, spot или point (point — cube shadow map, 6 граней); до 4 теневых источников на кадр
- ambient intensity 0.15..0.35
- environment (IBL-lite) включён по умолчанию: даёт отражения на металлах и мягкий свет; envIntensity 0.6..1.4
- металлы: metallic 0.85..1.0, roughness 0.12..0.35, цвет — оттенок металла (сталь #b8bcc4, воронёная сталь #3a3d44, латунь #c9a24a, алюминий #c8ccd2)
- пластик/полимер: metallic 0, roughness 0.35..0.6; резина: metallic 0, roughness 0.85..0.95
- тёмный фон + контрастный объект + два источника света = хорошо выглядит

## Детализированное моделирование
- Собирай объект из множества узлов-деталей; пустые узлы (без mesh) — пивоты/группы. Положение дочернего узла
  задавай относительно пивота (например, магазин — отдельный узел с position в точке входа в рукоять).
- Плоские детали (затвор, рама, рукоять, магазин, пластины) — "extrude" с "bevel" 0.004..0.02 для ловли бликов на кромках.
- Тела вращения (ствол, патрон, дульный тормоз, винты, прицелы) — "lathe"; для пули и патрона строй профиль от 0 радиуса.
- Спусковая скоба, провода, тяги — "sweep"; пружины — "helix".
- Мелкие винты/оси — "cylinder" или "lathe" с 6-12 сегментами; шлицы — тонкий "box".
- Для анимации разбирай модель на узлы с пивотами: затвор (откат по -Z), магазин (выход вниз), курок (вращение), спусковой крючок.
- Вспышка выстрела: emissive-меш + point-свет, включай/выключай треком "visible" (true/false) и opacity/emissive.
- Анимации: отдельные клипы (idle/inspect/reload/fire) + timeline с crossfade; ключи возвращай к базовой позе в конце клипа.
- Примеры: examples/pistol.json (пистолет с отдельным магазином и анимациями), examples/robot.json, examples/showcase.json.

## Ограничения
- Текстур нет (только цвет/металличность/шероховатость/эмиссия/прозрачность).
- Импорт glTF: только .glb (геометрия, материалы-факторы, иерархия узлов; без скинов/текстур/анимаций).
- Экспорт .glb: меши, материалы, узлы, свет (KHR_lights_punctual), анимации запекаются с частотой fps.
- Максимум 16 источников света в кадре; тени — до 4 источников с "shadow": true (directional 1536² PCF, spot 1024² PCF, point cube 6×512²). В GL-превью тени только от первого directional/spot; полный рендер — CLI/MCP render и экспорт PNG.
- У spot "direction" у узла — локальное направление (вращается вместе с узлом), у directional — мировое.
- GLB-экспорт: intensity пишется в KHR_lights_punctual как есть (без пересчёта в люксы/канделы), spot — с inner/outerConeAngle.

## Советы
- Не знаешь точные размеры — начни с примитивов и авто-камеры, отрендерь и поправь.
- Анимация вращения: используй градусы Эйлера (например [0,0,0] -> [0,360,0]) — движок сам сделает кватернион.
- Для паузы/смены клипа используй "timeline", а не несколько autoplay.

## Программы
- sceneforge-mcp.exe — полностью headless MCP-сервер (без окна и OpenGL): те же 8 инструментов, что и здесь.
- sceneforge-gui.exe — графическое окно (OpenGL): человек открывает сцену и крутит её мышью, а ИИ при запуске
  с флагом --mcp управляет этим же живым окном: sceneforge_gui_open (открыть сцену в окне),
  sceneforge_gui_control (play/pause, time, clip, camera {yaw,pitch,dist,target,position,fov,fit}, reload),
  sceneforge_gui_state (что сейчас в окне), sceneforge_gui_screenshot (снимок живого окна PNG),
  sceneforge_gui_render (софтверный рендер текущей сцены/камеры/момента времени). Сцена передаётся как объект,
  JSON-строка или путь к файлу; после открытия проверяй результат через sceneforge_gui_screenshot.
- sceneforge-connect.exe — публичный MCP-коннектор для Claude с телефона/веба и других remote-MCP клиентов:
  окно с публичным HTTPS URL, QR-кодом, кнопкой копирования и статистикой; локальный сервер Streamable HTTP
  (POST /<token>/mcp) + туннель (localhost.run через OpenSSH или cloudflared quick tunnel).
- sceneforge.exe — CLI: validate / info / render / export / new / view / mcp.

## Remote-режим (Claude с телефона или веба)
- Если ты работаешь через sceneforge-connect.exe, включён remote-режим: размер картинки автоматически
  ограничивается (максимальная сторона 480 px, не более 172800 пикселей на вызов, ssaa по умолчанию 1,
  суммарный результат — не больше ~140 000 символов). В ответе sceneforge_render появляется строка
  "Remote mode: image adapted to WxH, ssaa=N ...". Это нормально: не проси большие width/height — их всё равно
  уменьшат; для проверки композиции достаточно 480x360.
- Для sceneforge_render_frames бюджет пикселей делится на число кадров, поэтому 2-4 кадра в remote-режиме
  получаются меньше; для детальной проверки анимации делай несколько вызовов с 1-2 кадрами.
- Параметр out сохраняет на компьютере уже уменьшенную (адаптированную) картинку. Полноразмерный рендер
  возможен только локально: sceneforge.exe render <scene.json> --width ... --height ... --out big.png.
)GUIDE";

// ------------------------------------------------------------------

namespace {

std::string g_root;
McpHost* g_host = nullptr;
McpRenderPolicy g_policy;
std::string g_worksOverride;
bool g_worksOverrideSet = false;

// Effective AI works folder: explicit override (--works / GUI selection) > env > settings file.
std::string worksDir() {
    if (g_worksOverrideSet) return g_worksOverride;
    return worksResolveDir("", "");
}

void notifyWorksChanged() {
    if (g_host && g_host->worksChanged) g_host->worksChanged(g_host->user);
}

Json worksInfoJson(const WorkInfo& w) {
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

std::string joinPath(const std::string& a, const std::string& b) {
    if (b.empty()) return a;
    if (b.size() > 1 && b[1] == ':') return b;  // absolute windows path
    if (b[0] == '/' || b[0] == '\\') return b;
    if (a.empty()) return b;
    return a + "/" + b;
}

bool ensureParentDir(const std::string& path) {
    std::error_code ec;
    std::filesystem::path p(path);
    auto parent = p.parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    return true;
}

std::string hexOfLinear(const Vec3& linear) {
    Vec3 s = linearToSrgb(linear);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", (int)std::lround(clampf(s.x, 0, 1) * 255), (int)std::lround(clampf(s.y, 0, 1) * 255), (int)std::lround(clampf(s.z, 0, 1) * 255));
    return buf;
}

std::string diagsText(const LoadResult& r) {
    std::string s;
    for (const auto& d : r.diags) { s += d.toString(); s += "\n"; }
    return s;
}

Json textResult(const std::string& text, bool isError = false) {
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

Json imageResult(const std::string& text, const std::string& pngBytes) {
    Json res = Json::object();
    Json content = Json::array();
    Json t = Json::object();
    t.set("type", "text");
    t.set("text", text);
    content.push(t);
    Json im = Json::object();
    im.set("type", "image");
    im.set("data", base64Encode((const uint8_t*)pngBytes.data(), pngBytes.size()));
    im.set("mimeType", "image/png");
    content.push(im);
    res.set("content", content);
    return res;
}

std::string describeScene(const Scene& s) {
    std::string o;
    char buf[512];
    o += "Scene: " + s.name + "\n";
    const RenderSettings& r = s.render;
    std::snprintf(buf, sizeof(buf), "Render: %dx%d ssaa=%d shadows=%s exposure=%.2f ambient=%s*%.2f env=%s*%.2f\n", r.width, r.height, r.ssaa, r.shadows ? "on" : "off", r.exposure, hexOfLinear(r.ambient).c_str(), r.ambientIntensity, r.environment ? "on" : "off", r.envIntensity);
    o += buf;
    if (r.gradient) o += "Background: gradient " + hexOfLinear(r.gradientTop) + " -> " + hexOfLinear(r.gradientBottom) + "\n";
    else o += "Background: " + hexOfLinear(r.background) + "\n";
    const CameraSettings& c = s.camera;
    if (c.autoFrame) { std::snprintf(buf, sizeof(buf), "Camera: auto-frame fov=%.1f\n", c.fov); o += buf; }
    else {
        std::snprintf(buf, sizeof(buf), "Camera: pos=(%.4g,%.4g,%.4g) %starget=(%.4g,%.4g,%.4g) fov=%.1f\n", c.position.x, c.position.y, c.position.z, c.targetSet ? "" : "auto-", c.target.x, c.target.y, c.target.z, c.fov);
        o += buf;
    }
    std::snprintf(buf, sizeof(buf), "Nodes (%d):\n", (int)s.nodes.size());
    o += buf;
    for (const Node& n : s.nodes) {
        o += "  - " + n.id;
        if (n.parent >= 0) o += " (parent: " + s.nodes[n.parent].id + ")";
        std::snprintf(buf, sizeof(buf), " pos=(%.4g,%.4g,%.4g) scale=(%.3g,%.3g,%.3g)", n.position.x, n.position.y, n.position.z, n.scale.x, n.scale.y, n.scale.z);
        o += buf;
        if (n.mesh) {
            std::snprintf(buf, sizeof(buf), " [mesh %d verts/%d tris color=%s metallic=%.2f roughness=%.2f opacity=%.2f]", (int)n.mesh->verts.size(), (int)(n.mesh->indices.size() / 3), hexOfLinear(n.material.color).c_str(), n.material.metallic, n.material.roughness, n.material.opacity);
            o += buf;
        }
        if (n.lightType == LightType::Directional) {
            std::snprintf(buf, sizeof(buf), " [directional dir=(%.2f,%.2f,%.2f) color=%s intensity=%.2f shadow=%s]", n.lightDirection.x, n.lightDirection.y, n.lightDirection.z, hexOfLinear(n.lightColor).c_str(), n.lightIntensity, n.lightShadow ? "on" : "off");
            o += buf;
        }
        if (n.lightType == LightType::Point) {
            std::snprintf(buf, sizeof(buf), " [point color=%s intensity=%.2f range=%.2f shadow=%s]", hexOfLinear(n.lightColor).c_str(), n.lightIntensity, n.lightRange, n.lightShadow ? "on" : "off");
            o += buf;
        }
        if (n.lightType == LightType::Spot) {
            std::snprintf(buf, sizeof(buf), " [spot dir=(%.2f,%.2f,%.2f) color=%s intensity=%.2f range=%.2f angle=%.1f penumbra=%.2f shadow=%s]", n.lightDirection.x, n.lightDirection.y, n.lightDirection.z, hexOfLinear(n.lightColor).c_str(), n.lightIntensity, n.lightRange, n.lightAngle, n.lightPenumbra, n.lightShadow ? "on" : "off");
            o += buf;
        }
        if (n.isGltfWrapper) o += " [gltf wrapper]";
        o += "\n";
    }
    std::snprintf(buf, sizeof(buf), "Animations: %d clip(s)\n", (int)s.anim.clips.size());
    o += buf;
    for (const Clip& c2 : s.anim.clips) {
        std::snprintf(buf, sizeof(buf), "  clip '%s': duration=%.3gs loop=%s speed=%.2f tracks=%d\n", c2.name.c_str(), c2.duration, c2.loop == LoopMode::Loop ? "loop" : (c2.loop == LoopMode::Once ? "once" : "pingpong"), c2.speed, (int)c2.tracks.size());
        o += buf;
        for (const AnimTrack& tr : c2.tracks) {
            const char* nid = (tr.node >= 0 && tr.node < (int)s.nodes.size()) ? s.nodes[tr.node].id.c_str() : "?";
            static const char* pn[] = {"position", "rotation", "scale", "color", "emissive", "opacity", "intensity", "visible"};
            std::snprintf(buf, sizeof(buf), "    - %s.%s (%d keys, %.2fs..%.2fs)\n", nid, pn[(int)tr.prop], (int)tr.keys.size(), tr.keys.empty() ? 0.0f : tr.keys.front().time, tr.keys.empty() ? 0.0f : tr.keys.back().time);
            o += buf;
        }
    }
    if (!s.anim.autoplay.empty()) o += "  autoplay: " + s.anim.autoplay + "\n";
    for (const TimelineEvent& e : s.anim.timeline) {
        const char* an = e.action == TimelineAction::Play ? "play" : (e.action == TimelineAction::Crossfade ? "crossfade" : "stop");
        if (e.action == TimelineAction::Crossfade) std::snprintf(buf, sizeof(buf), "  timeline at %.3fs: crossfade '%s' (%.3fs)\n", e.at, e.clip.c_str(), e.duration);
        else std::snprintf(buf, sizeof(buf), "  timeline at %.3fs: %s %s\n", e.at, an, e.clip.c_str());
        o += buf;
    }
    return o;
}

// Loads scene from tool argument "scene" (object or JSON string).
bool sceneArg(const Json& args, const std::string& root, Scene& outScene, std::string& errText) {
    const Json* sc = args.get("scene");
    if (!sc) { errText = "missing required argument 'scene' (scene JSON object or string)"; return false; }
    Json rootJson;
    if (sc->isString()) {
        JsonError je;
        if (!parseJson(sc->str, rootJson, je)) {
            errText = "scene string is not valid JSON (line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + "): " + je.message;
            return false;
        }
    } else if (sc->isObject()) {
        rootJson = *sc;
    } else {
        errText = "'scene' must be a JSON object or a JSON string";
        return false;
    }
    LoadResult r = loadSceneFromJson(rootJson, root);
    if (!r.ok) {
        errText = "scene validation failed (" + std::to_string(r.errorCount) + " error(s)):\n" + diagsText(r);
        return false;
    }
    outScene = std::move(r.scene);
    if (r.warningCount > 0) errText = "WARNINGS:\n" + diagsText(r);  // passed back as non-fatal note via out param usage
    return true;
}

int clampInt(double v, int lo, int hi) { return (int)clampf((float)v, (float)lo, (float)hi); }

Json parseCameraArg(const Json& args, const CameraSettings& base, bool& ok, std::string& err) {
    CameraSettings cam = base;
    ok = false;
    const Json* cj = args.get("camera");
    if (!cj) return Json();
    if (!cj->isObject()) { err = "'camera' must be an object {position:[x,y,z], target:[x,y,z], fov:number}"; return Json(); }
    auto readVec = [&](const Json* v, Vec3& out) -> bool {
        if (v->isArray() && v->arr.size() == 3) {
            for (int i = 0; i < 3; i++) if (!v->arr[i].isNumber()) return false;
            out = {(float)v->arr[0].num, (float)v->arr[1].num, (float)v->arr[2].num};
            return true;
        }
        return false;
    };
    if (const Json* p = cj->get("position")) { if (!readVec(p, cam.position)) { err = "camera.position must be [x,y,z]"; return Json(); } cam.autoFrame = false; }
    if (const Json* t = cj->get("target")) {
        if (!readVec(t, cam.target)) { err = "camera.target must be [x,y,z]"; return Json(); }
        if (cam.autoFrame) { err = "camera.target requires camera.position when the scene camera uses auto-framing"; return Json(); }
        cam.targetSet = true;
    }
    if (const Json* f = cj->get("fov")) { if (!f->isNumber() || f->num < 1 || f->num > 179) { err = "camera.fov must be in 1..179"; return Json(); } cam.fov = (float)f->num; }
    ok = true;
    Json out = Json::object();
    // pack into CameraSettings via separate out-param is cleaner; use a static thread-local hack avoided:
    // Instead we serialize as JSON fields and re-read later.
    Json p = Json::array(); p.push(cam.position.x); p.push(cam.position.y); p.push(cam.position.z);
    Json t = Json::array(); t.push(cam.target.x); t.push(cam.target.y); t.push(cam.target.z);
    Json u = Json::array(); u.push(cam.up.x); u.push(cam.up.y); u.push(cam.up.z);
    out.set("position", p); out.set("target", t); out.set("up", u);
    out.set("fov", cam.fov); out.set("autoFrame", cam.autoFrame); out.set("targetSet", cam.targetSet);
    out.set("near", cam.nearPlane); out.set("far", cam.farPlane); out.set("nearSet", cam.nearSet); out.set("farSet", cam.farSet);
    return out;
}

CameraSettings cameraFromJson(const Json& j) {
    CameraSettings c;
    auto rd = [&](const Json* v, Vec3& o) { if (v && v->isArray() && v->arr.size() == 3) o = {(float)v->arr[0].num, (float)v->arr[1].num, (float)v->arr[2].num}; };
    rd(j.get("position"), c.position); rd(j.get("target"), c.target); rd(j.get("up"), c.up);
    if (const Json* v = j.get("fov")) c.fov = (float)v->num;
    if (const Json* v = j.get("autoFrame")) c.autoFrame = v->boolean();
    if (const Json* v = j.get("targetSet")) c.targetSet = v->boolean();
    if (const Json* v = j.get("near")) c.nearPlane = (float)v->num;
    if (const Json* v = j.get("far")) c.farPlane = (float)v->num;
    if (const Json* v = j.get("nearSet")) c.nearSet = v->boolean();
    if (const Json* v = j.get("farSet")) c.farSet = v->boolean();
    return c;
}

// -------- tools --------

Json toolValidate(const Json& args) {
    const Json* sc = args.get("scene");
    if (!sc) return textResult("missing required argument 'scene'", true);
    Scene dummy;
    std::string note;
    bool ok = sceneArg(args, g_root, dummy, note);
    if (!ok) return textResult(note, true);
    char buf[256];
    std::snprintf(buf, sizeof(buf), "OK: valid scene '%s' — %d node(s), %d clip(s), %d light(s).\n", dummy.name.c_str(), (int)dummy.nodes.size(), (int)dummy.anim.clips.size(), (int)std::count_if(dummy.nodes.begin(), dummy.nodes.end(), [](const Node& n) { return n.lightType != LightType::None; }));
    return textResult(std::string(buf) + note);
}

Json toolDescribe(const Json& args) {
    Scene scene;
    std::string note;
    if (!sceneArg(args, g_root, scene, note)) return textResult(note, true);
    double t = 0;
    if (const Json* tj = args.get("time")) if (tj->isNumber()) t = tj->num;
    std::string out = describeScene(scene);
    // world-space positions at time t
    std::vector<Pose> poses;
    evaluatePose(scene, t, poses);
    std::vector<Mat4> world;
    computeWorld(scene, poses, world);
    char buf[512];
    std::snprintf(buf, sizeof(buf), "World positions at t=%.3fs:\n", t);
    out += buf;
    for (size_t i = 0; i < scene.nodes.size(); i++) {
        Vec3 p = world[i].transformPoint({0, 0, 0});
        std::snprintf(buf, sizeof(buf), "  %s: (%.4g, %.4g, %.4g)\n", scene.nodes[i].id.c_str(), p.x, p.y, p.z);
        out += buf;
    }
    if (!note.empty()) out += "\n" + note;
    return textResult(out);
}

void applyRenderSize(const Scene& scene, const Json& args, int& w, int& h) {
    // default: scene resolution scaled down so max side <= 768 (keeps MCP payloads small)
    double sw = scene.render.width, sh = scene.render.height;
    double scale = std::min(1.0, 768.0 / std::max(sw, sh));
    w = (int)std::lround(sw * scale);
    h = (int)std::lround(sh * scale);
    if (const Json* v = args.get("width")) if (v->isNumber()) w = clampInt(v->num, 64, 1600);
    if (const Json* v = args.get("height")) if (v->isNumber()) h = clampInt(v->num, 64, 1600);
}

// Fit an image size into a remote-client budget (max side + total pixels), preserving aspect.
static void remoteFit(int& w, int& h, int maxSide, int maxPixels) {
    double scale = 1.0;
    int side = std::max(w, h);
    if (side > maxSide) scale = std::min(scale, (double)maxSide / (double)side);
    double px = (double)w * (double)h;
    if (px > (double)maxPixels) scale = std::min(scale, std::sqrt((double)maxPixels / px));
    if (scale < 1.0) {
        int nw = std::max(48, (int)std::lround(w * scale));
        int nh = std::max(48, (int)std::lround(h * scale));
        w = nw;
        h = nh;
    }
}

Json toolRender(const Json& args) {
    Scene scene;
    std::string note;
    if (!sceneArg(args, g_root, scene, note)) return textResult(note, true);
    RenderRequest req;
    applyRenderSize(scene, args, req.width, req.height);
    bool remote = g_policy.enabled;
    if (remote) remoteFit(req.width, req.height, g_policy.maxSide, g_policy.maxPixelsPerCall);
    if (const Json* v = args.get("ssaa")) if (v->isNumber()) req.ssaa = clampInt(v->num, 1, 4);
    if (remote && req.ssaa <= 0) req.ssaa = 1;
    double t = 0.0;
    if (const Json* v = args.get("time")) { if (v->isNumber()) t = v->num; else return textResult("'time' must be a number (seconds)", true); }
    req.time = t;
    bool ok = false; std::string err;
    Json camJ = parseCameraArg(args, scene.camera, ok, err);
    if (!err.empty()) return textResult(err, true);
    if (ok) { req.hasCamera = true; req.camera = cameraFromJson(camJ); }

    Image img;
    std::string png;
    for (int attempt = 0;; attempt++) {
        img = renderScene(scene, req);
        png = encodePng(img.width, img.height, 3, img.rgb.data());
        if (png.empty()) return textResult("render failed: PNG encode error", true);
        if (!remote) break;
        long approxChars = (long)png.size() * 4 / 3 + 512 + (long)note.size();
        if (approxChars <= g_policy.maxResultChars || attempt >= 4) break;
        int nw = std::max(48, (int)std::lround(req.width * 0.78));
        int nh = std::max(48, (int)std::lround(req.height * 0.78));
        if (nw == req.width && nh == req.height) break;
        req.width = nw;
        req.height = nh;
    }

    std::string text;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "Rendered '%s' at t=%.3fs, %dx%d (ssaa=%d).\n", scene.name.c_str(), t, img.width, img.height, req.ssaa > 0 ? req.ssaa : scene.render.ssaa);
    text = buf;
    if (remote) {
        std::snprintf(buf, sizeof(buf), "Remote mode: image adapted to %dx%d, ssaa=%d for hosted client result limits.\n", img.width, img.height, req.ssaa > 0 ? req.ssaa : 1);
        text += buf;
    }
    if (const Json* outJ = args.get("out")) {
        if (outJ->isString() && !outJ->str.empty()) {
            std::string path = joinPath(g_root, outJ->str);
            ensureParentDir(path);
            if (!writeFileBytes(path, png.data(), png.size())) return textResult("cannot write output file '" + path + "'", true);
            text += "Saved PNG: " + path + "\n";
        }
    }
    if (!note.empty()) text += note;
    return imageResult(text, png);
}

Json toolRenderFrames(const Json& args) {
    Scene scene;
    std::string note;
    if (!sceneArg(args, g_root, scene, note)) return textResult(note, true);
    const Json* timesJ = args.get("times");
    if (!timesJ || !timesJ->isArray() || timesJ->arr.empty()) return textResult("missing 'times': array of numbers (seconds), e.g. [0, 0.5, 1.0]", true);
    if (timesJ->arr.size() > 12) return textResult("too many frames: max 12 per call", true);
    std::vector<double> times;
    for (const Json& t : timesJ->arr) { if (!t.isNumber()) return textResult("'times' must contain numbers", true); times.push_back(t.num); }
    RenderRequest req;
    applyRenderSize(scene, args, req.width, req.height);
    bool remote = g_policy.enabled;
    if (remote) {
        int perFramePixels = std::max(4096, g_policy.maxPixelsPerCall / (int)times.size());
        remoteFit(req.width, req.height, g_policy.maxSide, perFramePixels);
    }
    if (const Json* v = args.get("ssaa")) if (v->isNumber()) req.ssaa = clampInt(v->num, 1, 4);
    if (remote && req.ssaa <= 0) req.ssaa = 1;
    bool ok = false; std::string err;
    Json camJ = parseCameraArg(args, scene.camera, ok, err);
    if (!err.empty()) return textResult(err, true);
    if (ok) { req.hasCamera = true; req.camera = cameraFromJson(camJ); }
    std::string outDir;
    if (const Json* od = args.get("outDir")) if (od->isString()) outDir = joinPath(g_root, od->str);
    std::string prefix = "frame";
    if (const Json* pf = args.get("prefix")) if (pf->isString() && !pf->str.empty()) prefix = pf->str;

    Json content = Json::array();
    std::string summary;
    for (int attempt = 0;; attempt++) {
        content = Json::array();
        summary = "Rendered " + std::to_string(times.size()) + " frame(s) of '" + scene.name + "' at " + std::to_string(req.width) + "x" + std::to_string(req.height) + ":";
        long approxChars = 512 + (long)times.size() * 320;
        for (size_t k = 0; k < times.size(); k++) {
            req.time = times[k];
            Image img = renderScene(scene, req);
            std::string png = encodePng(img.width, img.height, 3, img.rgb.data());
            if (png.empty()) return textResult("render failed: PNG encode error", true);
            approxChars += (long)png.size() * 4 / 3;
            char buf[256];
            std::snprintf(buf, sizeof(buf), "\n- frame %d: t=%.3fs", (int)k, times[k]);
            summary += buf;
            if (!outDir.empty()) {
                char name[256];
                std::snprintf(name, sizeof(name), "/%s_%02d.png", prefix.c_str(), (int)k);
                std::string path = outDir + name;
                ensureParentDir(path);
                if (writeFileBytes(path, png.data(), png.size())) summary += " saved: " + path;
            }
            Json im = Json::object();
            im.set("type", "image");
            im.set("data", base64Encode((const uint8_t*)png.data(), png.size()));
            im.set("mimeType", "image/png");
            content.push(im);
        }
        if (!remote || approxChars <= g_policy.maxResultChars || attempt >= 4) break;
        int nw = std::max(48, (int)std::lround(req.width * 0.8));
        int nh = std::max(48, (int)std::lround(req.height * 0.8));
        if (nw == req.width && nh == req.height) break;
        req.width = nw;
        req.height = nh;
    }
    if (remote) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "\nRemote mode: frames adapted to %dx%d, ssaa=%d for hosted client result limits.", req.width, req.height, req.ssaa > 0 ? req.ssaa : 1);
        summary += buf;
    }
    if (!note.empty()) summary += "\n" + note;
    Json res = Json::object();
    Json t = Json::object();
    t.set("type", "text");
    t.set("text", summary);
    Json all = Json::array();
    all.push(t);
    for (auto& c : content.arr) all.push(c);
    res.set("content", all);
    return res;
}

// ---------------------------------------------------------------- viewing saved works

void eraseJsonKey(Json& obj, const std::string& key) {
    if (!obj.isObject()) return;
    for (size_t i = 0; i < obj.obj.size();) {
        if (obj.obj[i].first == key) obj.obj.erase(obj.obj.begin() + (std::ptrdiff_t)i);
        else i++;
    }
}

// Rewrites a scene JSON so that only the named clip plays from t=0 (clip-local time), ignoring autoplay/timeline.
bool applyClipSelection(Json& sceneJson, const std::string& clip, std::string& err) {
    Json* anim = sceneJson.getMut("animations");
    if (!anim || !anim->isObject()) { err = "scene has no animations (available clips: none)"; return false; }
    Json* clips = anim->getMut("clips");
    std::vector<std::string> names;
    bool found = false;
    if (clips && clips->isObject()) {
        for (const auto& kv : clips->obj) { names.push_back(kv.first); if (kv.first == clip) found = true; }
    } else if (clips && clips->isArray()) {
        for (const Json& c : clips->arr) {
            if (c.isObject()) { std::string n = c.get("name") && c.get("name")->isString() ? c.get("name")->str : std::string(); if (!n.empty()) { names.push_back(n); if (n == clip) found = true; } }
        }
    }
    if (!found) {
        std::string avail = names.empty() ? std::string("none") : std::string();
        for (size_t i = 0; i < names.size(); i++) { if (i) avail += ", "; avail += "'" + names[i] + "'"; }
        err = "unknown clip '" + clip + "' (available clips: " + avail + ")";
        return false;
    }
    eraseJsonKey(*anim, "autoplay");
    Json tl = Json::array();
    Json ev = Json::object();
    ev.set("at", 0);
    ev.set("action", "play");
    ev.set("clip", clip);
    tl.push(ev);
    anim->set("timeline", tl);
    return true;
}

// Prepends text to the first text content item of a tool result (keeps images and isError intact).
Json prependTextResult(Json res, const std::string& prefix) {
    if (!res.isObject()) return res;
    Json* content = res.getMut("content");
    if (!content || !content->isArray()) return res;
    for (Json& c : content->arr) {
        if (!c.isObject()) continue;
        const Json* ty = c.get("type");
        if (!ty || !ty->isString() || ty->str != "text") continue;
        Json* t = c.getMut("text");
        if (t && t->isString()) { t->str = prefix + t->str; return res; }
    }
    Json t = Json::object();
    t.set("type", "text");
    t.set("text", prefix);
    content->arr.insert(content->arr.begin(), t);
    return res;
}

// Renders a saved work (by id, title or file name) into PNG image(s) + text, so the AI can look at what it made.
// Supports 'time' (timeline seconds), 'times' (up to 12 moments, like sceneforge_render_frames), 'clip' (clip-local time),
// 'width'/'height'/'ssaa'/'out'/'outDir'/'prefix'/'camera' — the same render options as sceneforge_render[_frames].
Json toolViewWork(const Json& args) {
    std::string ref;
    if (const Json* w = args.get("work")) if (w->isString()) ref = w->str;
    if (ref.empty()) if (const Json* w = args.get("id")) if (w->isString()) ref = w->str;
    if (ref.empty()) return textResult("missing required argument 'work' (work id, title, or file name)", true);
    std::string dir = worksDir();
    if (dir.empty()) return textResult("works folder is not selected: choose it on first launch of sceneforge-gui.exe, pass --works <dir>, or set SCENEFORGE_WORKS", true);
    WorkInfo wi;
    std::string err;
    if (!worksFindByRef(dir, ref, wi, err)) return textResult(err, true);
    Json env;
    if (!worksReadFile(wi.file, env, wi, err)) return textResult(err, true);
    const Json* sc = env.get("scene");
    if (!sc || !sc->isObject()) return textResult("work '" + wi.title + "' has no scene object", true);
    Json sceneJson = *sc;
    std::string clip;
    if (const Json* c = args.get("clip")) {
        if (c->isString()) clip = c->str;
        else if (!c->isNull()) return textResult("'clip' must be a string (clip name)", true);
    }
    if (!clip.empty()) {
        if (!applyClipSelection(sceneJson, clip, err)) return textResult(err, true);
    }
    Json sub = args;
    sub.set("scene", sceneJson);
    bool frames = args.get("times") && args.get("times")->isArray();
    Json res = frames ? toolRenderFrames(sub) : toolRender(sub);
    const Json* isErr = res.get("isError");
    if (isErr && isErr->isBool() && isErr->b) return res;
    std::string head = "Work '" + wi.title + "' (id: " + wi.id + ", kind: " + wi.kind + ", clips: " + std::to_string(wi.clips) + ", file: " + wi.file + ")\n";
    if (!clip.empty()) head += "Playing clip '" + clip + "' (time is clip-local).\n";
    head += "You are viewing the saved work: this image is exactly what is stored on disk and shown in the GUI.\n";
    return prependTextResult(res, head);
}

Json toolExportGlb(const Json& args) {
    Scene scene;
    std::string note;
    if (!sceneArg(args, g_root, scene, note)) return textResult(note, true);
    const Json* outJ = args.get("out");
    if (!outJ || !outJ->isString() || outJ->str.empty()) return textResult("missing required argument 'out' (e.g. \"model.glb\")", true);
    float fps = 30.0f;
    if (const Json* f = args.get("fps")) if (f->isNumber()) fps = clampf((float)f->num, 1.0f, 120.0f);
    std::string path = joinPath(g_root, outJ->str);
    ensureParentDir(path);
    std::string err;
    if (!exportGlbFile(scene, path, fps, err)) return textResult("export failed: " + err, true);
    std::vector<uint8_t> bytes;
    size_t sz = readFileBytes(path, bytes) ? bytes.size() : 0;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "Exported GLB: %s (%.1f KB, fps=%.0f, clips=%d)\n", path.c_str(), sz / 1024.0, fps, (int)scene.anim.clips.size());
    return textResult(std::string(buf) + note);
}

Json toolNewScene(const Json& args) {
    static const char* tplBasic = R"({
  "version": 1,
  "name": "basic",
  "render": { "width": 800, "height": 600, "ssaa": 2, "shadows": true, "background": { "top": "#1b2438", "bottom": "#07090f" } },
  "lights": [
    { "id": "sun", "type": "directional", "direction": [-1.0, -1.0, 0.4], "color": "#fff4e0", "intensity": 2.3, "shadow": true }
  ],
  "nodes": [
    { "id": "ground", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#2c3340", "roughness": 0.95 } },
    { "id": "cube", "position": [0, 0.5, 0], "rotation": [0, 25, 0], "mesh": { "type": "box", "size": 1 }, "material": { "color": "#ff7a2f", "roughness": 0.45 } }
  ]
})";
    static const char* tplProduct = R"({
  "version": 1,
  "name": "product",
  "render": { "width": 900, "height": 700, "ssaa": 3, "shadows": true, "exposure": 1.05, "background": { "top": "#2a2f3a", "bottom": "#0c0e12" }, "ambient": { "color": "#9fb4ff", "intensity": 0.25 } },
  "camera": { "fov": 35 },
  "lights": [
    { "id": "key", "type": "directional", "direction": [0.5, -1.0, 0.7], "color": "#fff1dd", "intensity": 3.0, "shadow": true },
    { "id": "rim", "type": "directional", "direction": [-0.8, -0.3, -0.9], "color": "#7fa8ff", "intensity": 1.4, "shadow": false },
    { "id": "fill", "type": "point", "position": [-2.5, 2.0, 2.0], "color": "#ffb27a", "intensity": 10, "range": 12 }
  ],
  "nodes": [
    { "id": "floor", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#14161c", "roughness": 0.35, "metallic": 0.1 } },
    { "id": "pedestal", "position": [0, 0.2, 0], "mesh": { "type": "cylinder", "radius": 1.15, "height": 0.4, "segments": 64 }, "material": { "color": "#23262e", "roughness": 0.3, "metallic": 0.4 } },
    { "id": "product", "position": [0, 0.63, 0], "rotation": [0, 30, 0], "mesh": { "type": "torus", "radius": 0.55, "tube": 0.22, "segments": 64, "tubeSegments": 32 }, "material": { "color": "#e8b04a", "metallic": 0.9, "roughness": 0.18 } }
  ],
  "animations": {
    "clips": {
      "turn": { "duration": 6, "loop": "loop", "tracks": [ { "node": "product", "property": "rotation", "keys": [[0, [0, 30, 0]], [6, [0, 390, 0]]] } ] }
    },
    "autoplay": "turn"
  }
})";
    static const char* tplAnimation = R"({
  "version": 1,
  "name": "animation",
  "render": { "width": 800, "height": 600, "ssaa": 2, "shadows": true, "background": { "top": "#141c2e", "bottom": "#05070c" } },
  "lights": [
    { "id": "sun", "type": "directional", "direction": [-0.9, -1.0, 0.35], "color": "#fff4e0", "intensity": 2.4, "shadow": true },
    { "id": "accent", "type": "point", "position": [2.2, 2.2, 1.5], "color": "#ff8a3d", "intensity": 14, "range": 14 }
  ],
  "nodes": [
    { "id": "ground", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#2a303c", "roughness": 0.9 } },
    { "id": "ball", "position": [-2.5, 0.5, 0], "mesh": { "type": "sphere", "radius": 0.5, "segments": 48, "rings": 24 }, "material": { "color": "#4da3ff", "roughness": 0.25, "metallic": 0.15 } },
    { "id": "box", "position": [2.5, 0.5, 0], "mesh": { "type": "box", "size": 1 }, "material": { "color": "#ff5e5e", "roughness": 0.4 } }
  ],
  "animations": {
    "clips": {
      "bounce": {
        "duration": 1.0, "loop": "loop",
        "tracks": [
          { "node": "ball", "property": "position", "keys": [ [0, [-2.5, 0.5, 0], "easeOutQuad"], [0.4, [-2.5, 2.2, 0], "easeInQuad"], [0.8, [-2.5, 0.5, 0], "easeOutQuad"], [1.0, [-2.5, 0.5, 0]] ] },
          { "node": "ball", "property": "scale", "keys": [ [0, [1.15, 0.8, 1.15]], [0.08, [0.92, 1.12, 0.92]], [0.4, [1, 1, 1]], [0.8, [1.15, 0.8, 1.15]], [1.0, [1.15, 0.8, 1.15]] ] }
        ]
      },
      "spincube": { "duration": 2.0, "loop": "loop", "tracks": [ { "node": "box", "property": "rotation", "keys": [[0, [0, 0, 0]], [2, [0, 360, 0]]] } ] }
    },
    "autoplay": "bounce",
    "timeline": [ { "at": 4.0, "action": "crossfade", "clip": "spincube", "duration": 0.6 } ]
  }
})";
    static const char* tplEmpty = R"({
  "version": 1,
  "name": "empty",
  "render": { "width": 800, "height": 600, "background": "#0d1018", "ssaa": 2, "shadows": true },
  "nodes": []
})";
    std::string tpl = "basic";
    if (const Json* t = args.get("template")) if (t->isString()) tpl = t->str;
    const char* c = nullptr;
    if (tpl == "basic") c = tplBasic;
    else if (tpl == "product") c = tplProduct;
    else if (tpl == "animation") c = tplAnimation;
    else if (tpl == "empty") c = tplEmpty;
    else return textResult("unknown template '" + tpl + "' (available: basic, product, animation, empty)", true);
    return textResult(std::string(c));
}

Json toolDocs(const Json&) { return textResult(kGuide); }

Json toolSchema(const Json&) {
    // schema file is looked up relative to the executable: ../schema/scene.schema.json
    std::vector<std::string> candidates;
#ifdef _WIN32
    wchar_t buf[2048];
    DWORD len = GetModuleFileNameW(nullptr, buf, 2048);
    if (len > 0 && len < 2048) {
        std::filesystem::path exe(buf);
        candidates.push_back((exe.parent_path().parent_path() / "schema" / "scene.schema.json").string());
        candidates.push_back((exe.parent_path() / "schema" / "scene.schema.json").string());
    }
#endif
    candidates.push_back(joinPath(g_root, "schema/scene.schema.json"));
    for (auto& c : candidates) {
        std::vector<uint8_t> bytes;
        if (readFileBytes(c, bytes) && !bytes.empty()) return textResult(std::string((const char*)bytes.data(), bytes.size()));
    }
    return textResult("schema file not found; use sceneforge_docs for the format reference", true);
}

// -------- AI works library (one .sfwork.json file per work) --------

// Parses the "scene" tool argument (JSON object, JSON string, or path to a .json file relative to the server root).
bool parseSceneArgJson(const Json& args, Json& sceneJson, std::string& baseDir, std::string& err) {
    err.clear();
    const Json* sc = args.get("scene");
    baseDir = g_root;
    if (!sc) { err = "missing required argument 'scene' (scene JSON object, JSON string, or path to a .json file)"; return false; }
    if (sc->isObject()) { sceneJson = *sc; return true; }
    if (!sc->isString()) { err = "'scene' must be a JSON object, a JSON string, or a path to a .json file"; return false; }
    std::string s = sc->str;
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) { err = "'scene' string is empty"; return false; }
    if (s[a] == '{') {
        JsonError je;
        if (!parseJson(s, sceneJson, je)) {
            err = "scene string is not valid JSON (line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + "): " + je.message;
            return false;
        }
        return true;
    }
    std::string full = joinPath(g_root, s);
    std::vector<uint8_t> bytes;
    if (!readFileBytes(full, bytes)) { err = "cannot read scene file '" + full + "'"; return false; }
    std::string text((const char*)bytes.data(), bytes.size());
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    JsonError je;
    if (!parseJson(text, sceneJson, je)) {
        err = "scene file '" + full + "' is not valid JSON (line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + "): " + je.message;
        return false;
    }
    std::filesystem::path fp = std::filesystem::u8path(full);
    baseDir = fp.parent_path().u8string();
    return true;
}

Json toolSaveWork(const Json& args) {
    Json sceneJson;
    std::string baseDir, err;
    if (!parseSceneArgJson(args, sceneJson, baseDir, err)) return textResult(err, true);
    LoadResult lr = loadSceneFromJson(sceneJson, baseDir);
    if (!lr.ok) return textResult("scene validation failed (" + std::to_string(lr.errorCount) + " error(s)):\n" + diagsText(lr), true);
    std::string dir = worksDir();
    if (dir.empty()) return textResult("works folder is not selected: choose it on first launch of sceneforge-gui.exe, pass --works <dir>, or set SCENEFORGE_WORKS", true);
    WorkSaveOptions opt;
    opt.source = "mcp";
    if (const Json* t = args.get("title")) if (t->isString()) opt.title = t->str;
    if (const Json* i = args.get("id")) if (i->isString()) opt.id = i->str;
    if (const Json* k = args.get("kind")) if (k->isString()) opt.kind = k->str;
    if (const Json* o = args.get("overwrite")) if (o->isBool()) opt.overwrite = o->b;
    if (const Json* p = args.get("preview")) if (p->isBool()) opt.preview = p->b;
    if (const Json* tm = args.get("time")) if (tm->isNumber()) opt.previewTime = std::max(0.0, tm->num);
    WorkInfo info;
    bool updated = false;
    if (!worksSave(dir, sceneJson, lr.scene, opt, info, updated, err)) return textResult(err, true);
    notifyWorksChanged();
    std::string out = std::string(updated ? "Updated work '" : "Saved work '") + info.title + "' (id: " + info.id + ")\n";
    char buf[256];
    std::snprintf(buf, sizeof(buf), "kind: %s, nodes: %d, clips: %d, duration: %.3fs\n", info.kind.c_str(), info.nodes, info.clips, info.duration);
    out += buf;
    out += "file: " + info.file + "\n";
    out += "uri: " + worksUri(info.id) + "\n";
    out += "The work is now a tab in the SceneForge GUI and is available as the MCP resource " + worksUri(info.id) + ".\n";
    if (!info.previewB64.empty()) {
        out += "Preview image attached (" + std::to_string(info.nodes) + " nodes) — this is what the saved work looks like.\n";
        out += "For a larger image or any animation moment call sceneforge_view_work {work: \"" + info.id + "\", time: ...} (add clip: \"<name>\" or times: [...]).\n";
    } else {
        out += "No preview was embedded (preview=false); call sceneforge_view_work {work: \"" + info.id + "\"} to see the work.\n";
    }
    if (lr.warningCount > 0) out += "WARNINGS:\n" + diagsText(lr);
    if (!info.previewB64.empty()) {
        Json res = Json::object();
        Json content = Json::array();
        Json t = Json::object();
        t.set("type", "text");
        t.set("text", out);
        content.push(t);
        Json im = Json::object();
        im.set("type", "image");
        im.set("data", info.previewB64);
        im.set("mimeType", "image/png");
        content.push(im);
        res.set("content", content);
        return res;
    }
    return textResult(out);
}

Json toolListWorks(const Json&) {
    std::string dir = worksDir();
    if (dir.empty()) return textResult("works folder is not selected: choose it on first launch of sceneforge-gui.exe, pass --works <dir>, or set SCENEFORGE_WORKS", true);
    std::vector<WorkInfo> list;
    std::string err;
    if (!worksList(dir, list, &err)) return textResult(err, true);
    std::string cfgPath, cfgErr;
    if (!worksWriteMcpConfig(dir, cfgPath, cfgErr)) cfgPath = worksFindMcpConfig(dir);
    Json out = Json::object();
    out.set("worksDir", dir);
    out.set("mcpConfig", cfgPath);
    out.set("count", (int)list.size());
    Json arr = Json::array();
    for (const WorkInfo& w : list) arr.push(worksInfoJson(w));
    out.set("works", arr);
    return textResult(out.dump(2));
}

Json toolLoadWork(const Json& args) {
    std::string ref;
    if (const Json* w = args.get("work")) if (w->isString()) ref = w->str;
    if (ref.empty()) if (const Json* w = args.get("id")) if (w->isString()) ref = w->str;
    if (ref.empty()) return textResult("missing required argument 'work' (work id, title, or file name)", true);
    std::string dir = worksDir();
    if (dir.empty()) return textResult("works folder is not selected: choose it on first launch of sceneforge-gui.exe, pass --works <dir>, or set SCENEFORGE_WORKS", true);
    WorkInfo wi;
    std::string err;
    if (!worksFindByRef(dir, ref, wi, err)) return textResult(err, true);
    Json env;
    if (!worksReadFile(wi.file, env, wi, err)) return textResult(err, true);
    // Full work JSON as text + the embedded preview image (if any), so the AI can see the saved work.
    if (wi.previewB64.empty()) return textResult(env.dump(2));
    Json res = Json::object();
    Json content = Json::array();
    Json t = Json::object();
    t.set("type", "text");
    t.set("text", env.dump(2));
    content.push(t);
    Json im = Json::object();
    im.set("type", "image");
    im.set("data", wi.previewB64);
    im.set("mimeType", "image/png");
    content.push(im);
    res.set("content", content);
    return res;
}

Json toolDeleteWork(const Json& args) {
    std::string ref;
    if (const Json* w = args.get("work")) if (w->isString()) ref = w->str;
    if (ref.empty()) if (const Json* w = args.get("id")) if (w->isString()) ref = w->str;
    if (ref.empty()) return textResult("missing required argument 'work' (work id, title, or file name)", true);
    std::string dir = worksDir();
    if (dir.empty()) return textResult("works folder is not selected: choose it on first launch of sceneforge-gui.exe, pass --works <dir>, or set SCENEFORGE_WORKS", true);
    WorkInfo wi;
    std::string err;
    if (!worksFindByRef(dir, ref, wi, err)) return textResult(err, true);
    if (!worksDelete(wi.file, err)) return textResult(err, true);
    notifyWorksChanged();
    return textResult("Deleted work '" + wi.title + "' (id: " + wi.id + "): removed file " + wi.file);
}

Json toolList() {
    Json tools = Json::array();
    auto add = [&](const char* name, const char* desc, const char* schemaStr, bool readOnly, bool destructive) {
        Json t = Json::object();
        t.set("name", name);
        t.set("description", desc);
        JsonError je;
        Json inputSchema;
        if (!parseJson(schemaStr, inputSchema, je)) inputSchema = Json::object();
        t.set("inputSchema", inputSchema);
        // MCP tool annotations (required by Claude connectors): both hints are always present.
        Json ann = Json::object();
        ann.set("readOnlyHint", readOnly);
        ann.set("destructiveHint", destructive);
        ann.set("openWorldHint", false);
        t.set("annotations", ann);
        tools.push(t);
    };
    add("sceneforge_validate",
        "Validate a declarative SceneForge scene (JSON). Returns OK or a list of errors with exact field paths and 'did you mean' suggestions. Always call this after editing the scene.",
        R"JSON({"type":"object","properties":{"scene":{"description":"Scene JSON object, or a JSON string of the scene"}},"required":["scene"]})JSON", true, false);
    add("sceneforge_describe",
        "Summarize a scene: settings, nodes (meshes/materials/lights), animations, timeline and world positions at a given time.",
        R"JSON({"type":"object","properties":{"scene":{"description":"Scene JSON object or JSON string"},"time":{"type":"number","description":"Time in seconds for world positions (default 0)"}},"required":["scene"]})JSON", true, false);
    add("sceneforge_render",
        "Render one frame of the scene to a PNG image and return it as MCP image content (so you can visually inspect it). Optionally saves the PNG via 'out' (path relative to the server root).",
        R"JSON({"type":"object","properties":{"scene":{"description":"Scene JSON object or JSON string"},"time":{"type":"number","description":"Animation time in seconds (default 0)"},"width":{"type":"integer","description":"Width in pixels (64..1600); default = scene size scaled to max 768 (remote/Claude mode: adapted to 480px / result size limit)"},"height":{"type":"integer","description":"Height in pixels (64..1600)"},"ssaa":{"type":"integer","description":"Supersampling 1..4 (default = scene setting; remote mode default 1)"},"out":{"type":"string","description":"Optional output PNG path (relative to server root)"},"camera":{"type":"object","description":"Override camera: position [x,y,z], target [x,y,z], fov","properties":{"position":{"type":"array","items":{"type":"number"}},"target":{"type":"array","items":{"type":"number"}},"fov":{"type":"number"}}}},"required":["scene"]})JSON", false, false);
    add("sceneforge_render_frames",
        "Render several animation moments (up to 12) and return all frames as images. Use to verify animation motion, timing and crossfades. Optionally save frames to 'outDir'.",
        R"JSON({"type":"object","properties":{"scene":{"description":"Scene JSON object or JSON string"},"times":{"type":"array","items":{"type":"number"},"description":"Times in seconds, e.g. [0, 0.5, 1.0]"},"width":{"type":"integer"},"height":{"type":"integer"},"ssaa":{"type":"integer"},"outDir":{"type":"string","description":"Optional directory to save PNG frames"},"prefix":{"type":"string","description":"Filename prefix for saved frames (default 'frame')"},"camera":{"type":"object","properties":{"position":{"type":"array","items":{"type":"number"}},"target":{"type":"array","items":{"type":"number"}},"fov":{"type":"number"}}}},"required":["scene","times"]})JSON", false, false);
    add("sceneforge_export_glb",
        "Export the scene to a binary glTF 2.0 file (.glb) for Blender/Three.js/Unity. Animations are baked at fps. 'out' is relative to the server root.",
        R"JSON({"type":"object","properties":{"scene":{"description":"Scene JSON object or JSON string"},"out":{"type":"string","description":"Output .glb path relative to server root"},"fps":{"type":"number","description":"Animation baking fps (default 30)"}},"required":["scene","out"]})JSON", false, false);
    add("sceneforge_new_scene",
        "Return a starter scene JSON document. Templates: basic, product, animation, empty.",
        R"JSON({"type":"object","properties":{"template":{"type":"string","enum":["basic","product","animation","empty"],"description":"Template name (default basic)"}}})JSON", true, false);
    add("sceneforge_docs",
        "Return the SceneForge scene format reference (all fields, mesh types, properties, easings, tips). Read this before authoring a scene.",
        R"JSON({"type":"object","properties":{}})JSON", true, false);
    add("sceneforge_schema",
        "Return the JSON Schema (draft 2020-12) for the scene format.",
        R"JSON({"type":"object","properties":{}})JSON", true, false);
    add("sceneforge_save_work",
        "Save a finished scene or animation as an AI work in the selected works folder (one self-contained '<id>.sfwork.json' file with the scene and an embedded preview). The work appears as a tab in the SceneForge GUI (open/delete) and as the MCP resource sceneforge://works/<id>. Returns id, file path, uri AND the preview PNG image, so you can see what you saved. Overwrites the same id/title by default (keeps 'created').",
        R"JSON({"type":"object","properties":{"scene":{"description":"Scene JSON object, JSON string, or path to a .json file (relative to the server root)"},"title":{"type":"string","description":"Display name of the work (default: scene.name)"},"id":{"type":"string","description":"Explicit work id (file name '<id>.sfwork.json'; default: slug of title)"},"kind":{"type":"string","enum":["scene","animation","auto"],"description":"Work kind (default auto: animation if the scene has clips/timeline)"},"overwrite":{"type":"boolean","description":"Update an existing work with the same id (default true)"},"preview":{"type":"boolean","description":"Render and embed a PNG preview thumbnail (default true)"},"time":{"type":"number","description":"Animation time (seconds) for the preview render (default 0.35)"}},"required":["scene"]})JSON", false, false);
    add("sceneforge_list_works",
        "List saved AI works in the selected works folder as JSON: worksDir, mcpConfig (path of the universal MCP config sceneforge-mcp.json in the works folder), count, works[] (id, title, kind, source, file, uri sceneforge://works/<id>, nodes, clips, duration, updated).",
        R"JSON({"type":"object","properties":{}})JSON", true, false);
    add("sceneforge_load_work",
        "Load a saved AI work by id, title or file name: returns its full work JSON (format, metadata, preview, and the 'scene' object) and, if present, the embedded preview PNG image so you can see the saved work.",
        R"JSON({"type":"object","properties":{"work":{"type":"string","description":"Work id (e.g. 'my-pistol'), title, or file name '<id>.sfwork.json'"}},"required":["work"]})JSON", true, false);
    add("sceneforge_view_work",
        "View (render) a saved AI work by id, title or file name and return PNG image content — look at what you made. Works for any work in the works folder (scene or animation). Use 'time' for one moment of the timeline, 'times' for up to 12 frames (animation check), or 'clip' to play only that clip (then time/times are clip-local). Optional: width/height/ssaa (remote/Claude mode adapts images to result limits), out (PNG path relative to server root) for a single frame, outDir+prefix for frames, camera override.",
        R"JSON({"type":"object","properties":{"work":{"type":"string","description":"Work id (e.g. 'my-pistol'), title, or file name '<id>.sfwork.json'"},"time":{"type":"number","description":"Moment in seconds (timeline time, or clip-local time when 'clip' is set; default 0)"},"times":{"type":"array","items":{"type":"number"},"description":"Render up to 12 moments (like sceneforge_render_frames)"},"clip":{"type":"string","description":"Play only this clip from t=0 (clip-local time)"},"width":{"type":"integer","description":"Width in pixels (64..1600); default = the work's scene size scaled to max 768 (remote mode: 480px)"},"height":{"type":"integer","description":"Height in pixels (64..1600)"},"ssaa":{"type":"integer","description":"Supersampling 1..4 (default = scene setting; remote mode default 1)"},"out":{"type":"string","description":"Optional output PNG path for a single frame (relative to server root)"},"outDir":{"type":"string","description":"Optional directory to save frames (with 'times')"},"prefix":{"type":"string","description":"Filename prefix for saved frames (default 'frame')"},"camera":{"type":"object","properties":{"position":{"type":"array","items":{"type":"number"}},"target":{"type":"array","items":{"type":"number"}},"fov":{"type":"number"}}}},"required":["work"]})JSON", true, false);
    add("sceneforge_delete_work",
        "Delete a saved AI work by id, title or file name: removes its '<id>.sfwork.json' file from the works folder (and its GUI tab).",
        R"JSON({"type":"object","properties":{"work":{"type":"string","description":"Work id, title, or file name '<id>.sfwork.json'"}},"required":["work"]})JSON", false, true);
    if (g_host && g_host->listTools) {
        Json extra = g_host->listTools(g_host->user);
        if (extra.isArray()) {
            for (const Json& t : extra.arr) tools.push(t);
        }
    }
    return tools;
}

Json errorResponse(const Json& id, int code, const std::string& message) {
    Json res = Json::object();
    res.set("jsonrpc", "2.0");
    res.set("id", id);
    Json e = Json::object();
    e.set("code", code);
    e.set("message", message);
    res.set("error", e);
    return res;
}

Json okResponse(const Json& id, Json result) {
    Json res = Json::object();
    res.set("jsonrpc", "2.0");
    res.set("id", id);
    res.set("result", std::move(result));
    return res;
}

Json buildInitializeResult(const std::string& pvIn, McpHost* host) {
    std::string pv = "2025-06-18";
    if (!pvIn.empty()) pv = pvIn;
    Json result = Json::object();
    result.set("protocolVersion", pv);
    Json caps = Json::object();
    Json tools = Json::object(); tools.set("listChanged", false);
    caps.set("tools", tools);
    Json resources = Json::object(); resources.set("subscribe", false); resources.set("listChanged", false);
    caps.set("resources", resources);
    result.set("capabilities", caps);
    Json info = Json::object();
    info.set("name", (host && !host->serverName.empty()) ? host->serverName : std::string("sceneforge"));
    info.set("version", (host && !host->serverVersion.empty()) ? host->serverVersion : std::string(SF_VERSION));
    result.set("serverInfo", info);
    std::string instr = (host && !host->instructions.empty())
        ? host->instructions
        : std::string("SceneForge: declarative 3D engine. Author scenes as JSON (call sceneforge_docs first), validate with sceneforge_validate, inspect visually with sceneforge_render / sceneforge_render_frames, save finished scenes/animations as works with sceneforge_save_work (they appear as tabs in the SceneForge GUI and as sceneforge://works/<id>; the saved preview image is returned to you), look at any saved work with sceneforge_view_work (single moment, up to 12 frames, or a specific clip), and export with sceneforge_export_glb.");
    result.set("instructions", instr);
    return result;
}

std::string dispatchRequest(const Json& req) {
    if (!req.isObject()) return errorResponse(Json(nullptr), -32600, "invalid request").dump(-1);
    const Json* methodJ = req.get("method");
    const Json* idJ = req.get("id");
    bool isNotification = (idJ == nullptr);
    if (!methodJ || !methodJ->isString()) {
        if (!isNotification) return errorResponse(idJ ? *idJ : Json(nullptr), -32600, "invalid request: missing method").dump(-1);
        return std::string();
    }
    const std::string& method = methodJ->str;
    Json params = req.get("params") ? *req.get("params") : Json::object();
    if (isNotification) return std::string();  // notifications/initialized, notifications/cancelled, ...
    const Json& id = *idJ;

    if (method == "initialize") {
        std::string pv;
        if (const Json* p = params.get("protocolVersion")) if (p->isString()) pv = p->str;
        return okResponse(id, buildInitializeResult(pv, g_host)).dump(-1);
    }
    if (method == "ping") return okResponse(id, Json::object()).dump(-1);
    if (method == "tools/list") {
        Json result = Json::object();
        result.set("tools", toolList());
        return okResponse(id, result).dump(-1);
    }
    if (method == "tools/call") {
        const Json* nameJ = params.get("name");
        if (!nameJ || !nameJ->isString()) return errorResponse(id, -32602, "missing tool name").dump(-1);
        Json args = params.get("arguments") ? *params.get("arguments") : Json::object();
        if (!args.isObject()) args = Json::object();
        const std::string& name = nameJ->str;
        Json result;
        bool known = true;
        if (name == "sceneforge_validate") result = toolValidate(args);
        else if (name == "sceneforge_describe") result = toolDescribe(args);
        else if (name == "sceneforge_render") result = toolRender(args);
        else if (name == "sceneforge_render_frames") result = toolRenderFrames(args);
        else if (name == "sceneforge_export_glb") result = toolExportGlb(args);
        else if (name == "sceneforge_new_scene") result = toolNewScene(args);
        else if (name == "sceneforge_docs") result = toolDocs(args);
        else if (name == "sceneforge_schema") result = toolSchema(args);
        else if (name == "sceneforge_save_work") result = toolSaveWork(args);
        else if (name == "sceneforge_list_works") result = toolListWorks(args);
        else if (name == "sceneforge_load_work") result = toolLoadWork(args);
        else if (name == "sceneforge_view_work") result = toolViewWork(args);
        else if (name == "sceneforge_delete_work") result = toolDeleteWork(args);
        else known = false;
        if (!known) {
            bool handled = false;
            if (g_host && g_host->callTool) result = g_host->callTool(g_host->user, name, args, handled);
            if (!handled) return errorResponse(id, -32602, "unknown tool '" + name + "'").dump(-1);
        }
        return okResponse(id, result).dump(-1);
    }
    if (method == "resources/list") {
        Json result = Json::object();
        Json arr = Json::array();
        Json r1 = Json::object(); r1.set("uri", "sceneforge://guide"); r1.set("name", "SceneForge format guide"); r1.set("description", "Full declarative scene format reference"); r1.set("mimeType", "text/markdown");
        arr.push(r1);
        Json r2 = Json::object(); r2.set("uri", "sceneforge://schema"); r2.set("name", "Scene JSON Schema"); r2.set("description", "JSON Schema (draft 2020-12) for scene files"); r2.set("mimeType", "application/schema+json");
        arr.push(r2);
        // AI works: list resource + one resource per saved work (only when a works folder is configured/usable).
        std::string wdir = worksDir();
        std::vector<WorkInfo> wlist;
        if (!wdir.empty() && worksList(wdir, wlist, nullptr)) {
            Json rw = Json::object();
            rw.set("uri", "sceneforge://works");
            rw.set("name", "AI works library");
            rw.set("description", "Saved AI works in the works folder (JSON: worksDir, count, works[]); one .sfwork.json file per work");
            rw.set("mimeType", "application/json");
            arr.push(rw);
            for (const WorkInfo& w : wlist) {
                Json r = Json::object();
                r.set("uri", worksUri(w.id));
                r.set("name", w.title);
                r.set("description", w.kind + " work (" + (w.source.empty() ? std::string("json") : w.source) + "), " + std::to_string(w.nodes) + " nodes, " + std::to_string(w.clips) + " clips");
                r.set("mimeType", "application/json");
                arr.push(r);
            }
        }
        result.set("resources", arr);
        return okResponse(id, result).dump(-1);
    }
    if (method == "resources/read") {
        const Json* uriJ = params.get("uri");
        std::string uri = uriJ && uriJ->isString() ? uriJ->str : "";
        std::string text, mime;
        if (uri == "sceneforge://guide") { text = kGuide; mime = "text/markdown"; }
        else if (uri == "sceneforge://schema") {
            Json r = toolSchema(Json::object());
            const Json* rc = r.get("content");
            if (rc && rc->isArray() && !rc->arr.empty() && rc->arr[0].get("text")) text = rc->arr[0].get("text")->str;
            mime = "application/schema+json";
        } else if (uri == "sceneforge://works") {
            std::string dir = worksDir();
            if (dir.empty()) return errorResponse(id, -32602, "no works folder is selected (choose it on first launch of sceneforge-gui.exe or pass --works <dir>)").dump(-1);
            std::vector<WorkInfo> list;
            std::string err;
            if (!worksList(dir, list, &err)) return errorResponse(id, -32602, err).dump(-1);
            std::string cfgPath, cfgErr;
            if (!worksWriteMcpConfig(dir, cfgPath, cfgErr)) cfgPath = worksFindMcpConfig(dir);
            Json out = Json::object();
            out.set("worksDir", dir);
            out.set("mcpConfig", cfgPath);
            out.set("count", (int)list.size());
            Json arr = Json::array();
            for (const WorkInfo& w : list) arr.push(worksInfoJson(w));
            out.set("works", arr);
            text = out.dump(2);
            mime = "application/json";
        } else if (uri.compare(0, 19, "sceneforge://works/") == 0 && uri.size() > 19) {
            std::string ref = uri.substr(19);
            std::string dir = worksDir();
            if (dir.empty()) return errorResponse(id, -32602, "no works folder is selected (choose it on first launch of sceneforge-gui.exe or pass --works <dir>)").dump(-1);
            WorkInfo wi;
            std::string err;
            if (!worksFindByRef(dir, ref, wi, err)) return errorResponse(id, -32602, err).dump(-1);
            Json env;
            if (!worksReadFile(wi.file, env, wi, err)) return errorResponse(id, -32602, err).dump(-1);
            text = env.dump(2);
            mime = "application/json";
        } else {
            return errorResponse(id, -32602, "unknown resource uri '" + uri + "'").dump(-1);
        }
        Json result = Json::object();
        Json contents = Json::array();
        Json c = Json::object();
        c.set("uri", uri);
        c.set("mimeType", mime);
        c.set("text", text);
        contents.push(c);
        result.set("contents", contents);
        return okResponse(id, result).dump(-1);
    }
    if (method == "prompts/list") {
        Json result = Json::object();
        result.set("prompts", Json::array());
        return okResponse(id, result).dump(-1);
    }
    return errorResponse(id, -32601, "method not found: " + method).dump(-1);
}

}  // namespace

Json mcpListTools(const std::string& rootDir, McpHost* host) {
    g_root = rootDir;
    g_host = host;
    Json result = Json::object();
    result.set("tools", toolList());
    return result;
}

Json mcpInitialize(const std::string& protocolVersion, McpHost* host) {
    g_host = host;
    return buildInitializeResult(protocolVersion, host);
}

void mcpSetRenderPolicy(const McpRenderPolicy& policy) {
    g_policy = policy;
}

void mcpSetWorksDir(const std::string& dir, bool isSet) {
    g_worksOverride = dir;
    g_worksOverrideSet = isSet;
}

std::string mcpProcessLine(const std::string& rawLine, const std::string& rootDir, McpHost* host) {
    g_root = rootDir;
    g_host = host;
    std::string line = rawLine;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.find_first_not_of(" \t\r\n") == std::string::npos) return std::string();
    Json req;
    JsonError je;
    if (!parseJson(line, req, je)) return errorResponse(Json(nullptr), -32700, "parse error: " + je.message).dump(-1);
    return dispatchRequest(req);
}

int runMcpServer(const std::string& rootDir, McpHost* host) {
    g_root = rootDir;
    if (g_root.empty()) {
        std::error_code ec;
        g_root = std::filesystem::current_path(ec).string();
    }
    g_host = host;
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    std::string line;
    while (std::getline(std::cin, line)) {
        std::string resp = mcpProcessLine(line, g_root, host);
        if (resp.empty()) continue;
        resp += '\n';
        std::fwrite(resp.data(), 1, resp.size(), stdout);
        std::fflush(stdout);
    }
    return 0;
}

}  // namespace sf
