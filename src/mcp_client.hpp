// MCP Client — universal MCP client (Streamable HTTP + stdio), JSON config ("mcpServers"), CLI + GUI.
#pragma once
#include "json.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sf {

// One entry of "mcpServers": either a remote URL (Streamable HTTP) or a local command (stdio).
struct McpServerConfig {
    std::string name;
    std::string url;                     // http(s)://... endpoint (Streamable HTTP)
    std::vector<std::string> command;    // argv (stdio)
    std::string cwd;
    std::vector<std::pair<std::string, std::string>> env;
    std::vector<std::pair<std::string, std::string>> headers;
    int timeoutSec = 120;

    std::string transport() const { return !url.empty() ? "http" : "stdio"; }
    std::string target() const {
        if (!url.empty()) return url;
        std::string s;
        for (size_t i = 0; i < command.size(); i++) {
            if (i) s += " ";
            const std::string& a = command[i];
            if (a.find_first_of(" \t\"") == std::string::npos) s += a;
            else { s += "\""; for (char ch : a) { if (ch == '"') s += "\\\""; else s += ch; } s += "\""; }
        }
        return s;
    }
};

struct McpConfig {
    std::string path;
    std::vector<McpServerConfig> servers;
    const McpServerConfig* find(const std::string& name) const {
        for (const auto& s : servers) if (s.name == name) return &s;
        return nullptr;
    }
};

// Accepts:
//   { "mcpServers": { "name": { "url": "https://..." } } }          (Claude / Cursor / generic remote config)
//   { "mcpServers": { "name": { "command": "...", "args": [...] } } } (stdio)
//   { "mcp": { "name": { "type": "remote"|"local", "url"/"command": ..., "enabled": true } } } (OpenCode)
// A single server entry may also be an object with "url" or "command".
bool parseMcpConfig(const Json& root, McpConfig& out, std::string& err);
bool parseMcpConfigText(const std::string& text, McpConfig& out, std::string& err);
bool loadMcpConfig(const std::string& path, McpConfig& out, std::string& err);

// Build a JSON arguments template from a tool inputSchema (defaults, required/optional properties, enums, arrays).
Json mcpArgsTemplate(const Json& schema);

class McpTransport {
public:
    virtual ~McpTransport() = default;
    virtual std::string kind() const = 0;
    virtual bool start(std::string& err) = 0;
    virtual void stop() = 0;
    // Sends one JSON-RPC message. For requests (with "id") fills response; for notifications response is left null.
    virtual bool exchange(const Json& message, Json& response, std::string& err) = 0;
    virtual void setProtocolVersion(const std::string&) {}
};

std::unique_ptr<McpTransport> createHttpTransport(const McpServerConfig& cfg);
std::unique_ptr<McpTransport> createStdioTransport(const McpServerConfig& cfg);

class McpClient {
public:
    McpClient();
    ~McpClient();

    bool connect(const McpServerConfig& cfg, std::string& err);
    void disconnect();
    bool connected() const { return connected_; }

    const McpServerConfig& config() const { return cfg_; }
    const Json& serverInfo() const { return serverInfo_; }
    const Json& capabilities() const { return capabilities_; }
    const std::string& instructions() const { return instructions_; }
    const std::string& protocolVersion() const { return protocolVersion_; }

    bool ping(std::string& err);
    bool listTools(Json& tools, std::string& err);
    bool callTool(const std::string& name, const Json& args, Json& result, std::string& err);
    bool listResources(Json& resources, std::string& err);
    bool readResource(const std::string& uri, Json& result, std::string& err);
    bool listPrompts(Json& prompts, std::string& err);
    bool getPrompt(const std::string& name, const Json& args, Json& result, std::string& err);

    bool request(const std::string& method, const Json& params, Json& result, std::string& err);
    bool notify(const std::string& method, const Json& params, std::string& err);

private:
    bool rpc(const std::string& method, const Json& params, bool notification, Json& result, std::string& err);

    McpServerConfig cfg_;
    std::unique_ptr<McpTransport> transport_;
    bool connected_ = false;
    int nextId_ = 1;
    Json serverInfo_, capabilities_;
    std::string instructions_, protocolVersion_;
};

struct McpImage {
    std::string mime;
    std::string name;       // optional title / uri
    std::vector<uint8_t> bytes;
};

// Extracts text and images from a tools/call (or resources/read) result.
// Supported content item types: text, image {data, mimeType}, resource {resource:{uri,mimeType,blob|text}},
// audio (reported as [audio ...]), resource_link.
void mcpExtractContent(const Json& result, std::string& text, std::vector<McpImage>& images);

std::string mcpMimeExt(const std::string& mime);

// CLI / GUI options (parsed in main_mcp_client.cpp).
struct McpClientOptions {
    std::string configPath;
    std::string mode;          // "" (GUI) | list | info | tools | call | read | resources | prompts | prompt | ping | check | png-info
    std::string server;
    std::string tool;
    std::string uri;
    std::string name;
    std::string argsJson;
    std::string argsFile;
    std::string outDir;
    std::string shotPath;
    std::string file;           // for png-info
    bool json = false;
    int timeoutOverride = 0;
    int width = 0, height = 0;
    // GUI automation (also useful for demos and tests):
    std::string autoConnect;   // server name, or "*" for the first server
    std::string autoTool;      // tool to call automatically after connecting
    int shotDelayMs = 0;       // delay before --shot capture (0 = default)
};

int runMcpClientCli(const McpClientOptions& o);
int runMcpClientGui(const McpClientOptions& o);

}  // namespace sf
