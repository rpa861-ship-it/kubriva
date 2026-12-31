#pragma once
#include <string>
#include "json.hpp"
#include "version.hpp"

namespace sf {

// Optional hook for embedding host-specific tools into the MCP server (used by the GUI app).
struct McpHost {
    void* user = nullptr;
    std::string serverName = "sceneforge";
    std::string serverVersion = SF_VERSION;
    std::string instructions;
    // Return a JSON array of extra tool descriptors (name/description/inputSchema); may be null/undefined.
    Json (*listTools)(void* user) = nullptr;
    // Handle an extra tool call. Set handled=true when the tool is known (even on error).
    Json (*callTool)(void* user, const std::string& name, const Json& args, bool& handled) = nullptr;
    // Optional notification: the shared works tools saved/deleted a work (the GUI refreshes its tabs).
    void (*worksChanged)(void* user) = nullptr;
};

// Headless MCP server: reads newline-delimited JSON-RPC 2.0 from stdin, writes responses to stdout.
int runMcpServer(const std::string& rootDir, McpHost* host = nullptr);

// Process one JSON-RPC line; returns the response text (no trailing newline) or "" when no response is due.
std::string mcpProcessLine(const std::string& line, const std::string& rootDir, McpHost* host = nullptr);

// Returns the "result" object of a tools/list request (for --list-tools and self checks).
Json mcpListTools(const std::string& rootDir, McpHost* host = nullptr);

// Returns the "result" object of an initialize request.
Json mcpInitialize(const std::string& protocolVersion, McpHost* host = nullptr);

// Optional output-size policy for image tools. Disabled by default (local clients get full renders).
// The remote connector (sceneforge-connect.exe) enables it so each tool result stays under the
// character limit of hosted clients such as Claude (resolutions are adapted, PNGs are compressed).
struct McpRenderPolicy {
    bool enabled = false;
    int maxSide = 480;            // max width/height of a single rendered image
    int maxPixelsPerCall = 172800; // total pixel budget per tool call (split across frames)
    int maxResultChars = 140000;  // re-render smaller if the JSON result exceeds this
};
void mcpSetRenderPolicy(const McpRenderPolicy& policy);

// Folder for saved AI works (one .sfwork.json file per work). When never set, it is resolved
// dynamically: env SCENEFORGE_WORKS > settings file (see works.hpp).
void mcpSetWorksDir(const std::string& dir, bool isSet = true);

}  // namespace sf
