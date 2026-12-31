// SceneForge — local HTTP server exposing the MCP core over Streamable HTTP (stateless, JSON responses).
// Used by sceneforge-connect.exe (remote connector for Claude and other hosted MCP clients).
// Endpoints (token is a secret path segment, no OAuth / no auth headers):
//   POST   /<token>/mcp   - MCP JSON-RPC (Streamable HTTP; notifications -> 202; GET -> 405; DELETE -> 200)
//   GET    /<token>/      - mobile helper page (big "copy MCP URL" button + instructions)
//   GET    /              - neutral landing page (no token)
//   GET    /healthz       - "ok" (tunnel liveness probe)
//   OPTIONS *             - CORS preflight (204)
#pragma once
#include <atomic>
#include <string>

namespace sf {

struct McpStats {
    long long mcpRequests = 0;   // POSTs to /<token>/mcp
    long long toolCalls = 0;     // JSON-RPC tools/call
    long long initRequests = 0;  // JSON-RPC initialize
    long long helperViews = 0;   // GET /<token>/
    std::string lastTool;        // last tool name from tools/call
    std::string lastMethod;      // last JSON-RPC method
    long long lastCallUnix = 0;  // unix time of last MCP POST
    long long startedUnix = 0;
};

struct HttpMcpConfig {
    std::string rootDir;        // working folder for MCP tools (relative paths)
    std::string token;          // secret path segment, 8..64 chars [A-Za-z0-9_-]
    int port = 18765;           // preferred port; 0 = ephemeral; if busy, next ports are tried
    int portTries = 24;
    std::string publicUrl;      // optional public base URL, "https://host" (no trailing slash)
};

// True when token is acceptable as a URL path segment (8..64 chars: letters, digits, '_' or '-').
bool httpTokenValid(const std::string& token);

class HttpMcpServer {
public:
    HttpMcpServer();
    ~HttpMcpServer();
    HttpMcpServer(const HttpMcpServer&) = delete;
    HttpMcpServer& operator=(const HttpMcpServer&) = delete;

    // Bind on 127.0.0.1 and start the server threads. Returns false and fills error on failure.
    bool start(const HttpMcpConfig& cfg, std::string& error);
    // Stop accepting, wait for in-flight requests, release Winsock.
    void stop();
    bool running() const;
    int port() const;
    std::string token() const;

    void setPublicUrl(const std::string& url);  // "" = no tunnel (local URLs only)
    std::string publicUrl() const;

    McpStats stats() const;

    std::string localBaseUrl() const;     // http://127.0.0.1:<port>
    std::string localMcpUrl() const;      // http://127.0.0.1:<port>/<token>/mcp
    std::string localHelperUrl() const;   // http://127.0.0.1:<port>/<token>/
    std::string publicMcpUrl() const;     // https://<host>/<token>/mcp ("" when no public URL)
    std::string publicHelperUrl() const;  // https://<host>/<token>/ ("" when no public URL)

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace sf
