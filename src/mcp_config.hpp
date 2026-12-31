// SceneForge — MCP config JSON builders and the universal "sceneforge-mcp.json" config.
// Shared by works.cpp (config in the selected works folder) and the installer (sceneforge-setup.exe,
// which writes the universal config plus client configs into the chosen install folder).
// The universal config has two blocks and fits every client:
//   { "format": "sceneforge.mcp", "version": 1, "generatedBy": "SceneForge", "worksDir": "...", "root": "...",
//     "mcpServers": { "sceneforge": { "command": "...\\sceneforge-mcp.exe", "args": ["--root", root, "--works", dir],
//                                     "cwd": root, "timeout": 120 } },          // mcp-client / Claude Desktop / Cursor
//     "mcp": { "sceneforge": { "type": "local", "command": ["...\\sceneforge-mcp.exe", "--root", root, "--works", dir],
//                              "enabled": true } } }                           // OpenCode
// Foreign files named sceneforge-mcp*.json (without the marker "format": "sceneforge.mcp") are never overwritten
// or deleted: sceneforge-mcp-1.json, -2, ... are used instead.
#pragma once
#include <string>
#include <vector>

namespace sf {

std::string mcpConfigFileName();                        // "sceneforge-mcp.json"
std::string mcpConfigAltFileName(int i);                // i=0 -> sceneforge-mcp.json, i>=1 -> sceneforge-mcp-<i>.json
bool mcpIsUniversalConfigFile(const std::string& file); // true if the JSON has "format": "sceneforge.mcp"
std::string mcpFindUniversalConfig(const std::string& dir);

// Individual blocks (without the universal marker) for client-specific config files.
std::string mcpServersConfigJson(const std::string& root, const std::string& worksDir, const std::string& mcpExe);
std::string mcpOpencodeConfigJson(const std::string& root, const std::string& worksDir, const std::string& mcpExe);
std::string mcpUniversalConfigJson(const std::string& root, const std::string& worksDir, const std::string& mcpExe);

// Writes/updates the universal config in dir (creates dir if needed). Picks the first free or own
// sceneforge-mcp*.json name, so foreign files stay untouched.
bool mcpWriteUniversalConfig(const std::string& dir, const std::string& root, const std::string& mcpExe,
                             std::string& outPath, std::string& err);

// Same, but the config is written into outDir while its "worksDir"/"--works" point to worksDir
// (the installer puts a copy into the install folder that still references the chosen works folder).
bool mcpWriteUniversalConfigTo(const std::string& outDir, const std::string& worksDir, const std::string& root,
                               const std::string& mcpExe, std::string& outPath, std::string& err);

// Removes only generated SceneForge universal configs ("format": "sceneforge.mcp") from dir.
bool mcpRemoveUniversalConfigs(const std::string& dir, std::vector<std::string>& removed, std::string& err);

}  // namespace sf
