// SceneForge — AI works library: one self-contained work file per scene/animation.
// A work is stored as "<id>.sfwork.json" inside the selected works folder:
//   { "format": "sceneforge.work", "version": 1, "id", "title", "kind", "source", "created", "updated",
//     "nodes", "clips", "duration", "preview": "<base64 PNG>", "scene": { ...SceneForge scene JSON... } }
// Shared by the GUI (works tabs), the MCP server (sceneforge_save_work / list / delete, resources)
// and the CLI (sceneforge work save/list/delete).
#pragma once
#include "json.hpp"
#include "scene.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace sf {

struct WorkInfo {
    std::string id;          // file id: <id>.sfwork.json
    std::string file;        // full path to the work file
    std::string title;       // display name (tab)
    std::string kind;        // "scene" | "animation"
    std::string source;      // "mcp" | "json" | "gui" | ...
    std::string created;     // ISO-8601 UTC
    std::string updated;     // ISO-8601 UTC
    int nodes = 0;
    int clips = 0;
    double duration = 0.0;
    std::string previewB64;  // embedded PNG preview (base64), may be empty
    // Thumbnail RGBA8 (top-to-bottom rows), filled by worksEnsureThumb().
    int thumbW = 0, thumbH = 0;
    std::vector<uint8_t> thumbRgba;
};

struct WorkSaveOptions {
    std::string title;       // display title (default: scene.name)
    std::string id;          // explicit file id (default: slug of title)
    std::string kind;        // "scene" | "animation" | "auto"/empty
    std::string source = "json";
    bool overwrite = true;   // update an existing work with the same id (keeps "created")
    bool preview = true;     // render and embed a small PNG preview
    double previewTime = 0.35;
};

// Settings: <exe dir>/sceneforge-gui.settings.json  {"version":1,"worksDir":"..."}
// Precedence for the works folder: --works  >  env SCENEFORGE_WORKS  >  settings file.
std::string worksDefaultSettingsPath();
std::string worksSettingsPath(const std::string& cliSettings);
std::string worksResolveDir(const std::string& cliWorks, const std::string& cliSettings);
std::string worksDefaultDirCandidate();          // suggested folder for the first-run picker
bool worksLoadSettings(const std::string& settingsPath, std::string& worksDirOut);
bool worksSaveSettings(const std::string& settingsPath, const std::string& worksDir, std::string& err);

bool worksDirUsable(const std::string& dir);     // exists + directory + writable probe
bool worksEnsureDir(const std::string& dir, std::string& err);

// Universal MCP config for a works folder: "<works folder>/sceneforge-mcp.json"
//   { "format": "sceneforge.mcp", "version": 1, "worksDir": "...", "root": "...",
//     "mcpServers": { "sceneforge": { "command": "...\\sceneforge-mcp.exe", "args": ["--root", root, "--works", dir], "timeout": 120 } },
//     "mcp": { "sceneforge": { "type": "local", "command": ["...\\sceneforge-mcp.exe", "--root", root, "--works", dir], "enabled": true } } }
// One file for every client: mcp-client.exe / Claude / Cursor read "mcpServers", OpenCode reads "mcp".
// The file is written automatically into the selected works folder (GUI, MCP, CLI work save) and can be
// removed by the GUI "Сбросить" button; foreign files with the same name are never overwritten or deleted.
std::string worksMcpConfigFileName();                        // "sceneforge-mcp.json"
std::string worksMcpConfigPath(const std::string& worksDir); // <worksDir>/sceneforge-mcp.json
std::string worksMcpExePath();                               // <exe dir>\sceneforge-mcp.exe
std::string worksProjectRoot();                              // project root (with examples/ or schema/) for --root
bool worksIsMcpConfigFile(const std::string& file);          // true if the JSON has "format": "sceneforge.mcp"
bool worksWriteMcpConfig(const std::string& worksDir, std::string& outPath, std::string& err,
                         const std::string& root = std::string(), const std::string& mcpExe = std::string());
std::string worksFindMcpConfig(const std::string& worksDir); // path of our generated config, or ""
bool worksRemoveMcpConfig(const std::string& worksDir, std::vector<std::string>& removed, std::string& err);

bool worksList(const std::string& dir, std::vector<WorkInfo>& out, std::string* err = nullptr);
bool worksReadFile(const std::string& file, Json& envelope, WorkInfo& info, std::string& err);
bool worksSave(const std::string& dir, const Json& sceneJson, const Scene& scene, const WorkSaveOptions& opt,
               WorkInfo& out, bool& updatedExisting, std::string& err);
bool worksDelete(const std::string& file, std::string& err);
bool worksEnsureThumb(WorkInfo& w);              // embedded preview -> RGBA, else renders a fallback
bool worksRenderPreview(const Scene& scene, double time, int targetW, int targetH, std::string& pngBase64, int* outW = nullptr, int* outH = nullptr);
bool worksFindByRef(const std::string& dir, const std::string& ref, WorkInfo& out, std::string& err);

std::string worksSlug(const std::string& title);
std::string worksFileName(const std::string& id); // <id>.sfwork.json
std::string worksUri(const std::string& id);      // sceneforge://works/<id>
std::string worksNowIso();

}  // namespace sf
