// MCP Client — command line interface (--list / --info / --tools / --call / --read / --resources / --prompts).
#include "mcp_client.hpp"
#include "mcp_image.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace sf {
namespace {

void out(const std::string& s) {
    std::fwrite(s.data(), 1, s.size(), stdout);
    std::fflush(stdout);
}

int fail(const std::string& msg) {
    std::fprintf(stderr, "mcp-client: %s\n", msg.c_str());
    std::fflush(stderr);
    return 1;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string oneLine(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    while (s.find("  ") != std::string::npos) s.replace(s.find("  "), 2, " ");
    return trim(s);
}

std::string capList(const Json& caps) {
    std::string s;
    if (!caps.isObject()) return s;
    for (const auto& kv : caps.obj) {
        const Json& v = kv.second;
        if (v.isObject() || (v.isBool() && v.b)) {
            if (!s.empty()) s += ", ";
            s += kv.first;
        }
    }
    return s;
}

std::vector<std::string> serverNames(const McpConfig& cfg) {
    std::vector<std::string> names;
    for (const auto& s : cfg.servers) names.push_back(s.name);
    return names;
}

const McpServerConfig* pickServer(const McpConfig& cfg, const std::string& name, std::string& err) {
    if (const McpServerConfig* sc = cfg.find(name)) return sc;
    err = "unknown server '" + name + "' (available: ";
    auto names = serverNames(cfg);
    for (size_t i = 0; i < names.size(); i++) { if (i) err += ", "; err += names[i]; }
    err += ")";
    return nullptr;
}

bool readJsonArgs(const McpClientOptions& o, Json& args, std::string& err) {
    std::string text = "{}";
    if (!o.argsFile.empty()) {
        std::vector<uint8_t> bytes;
        if (!readFileBytes(o.argsFile, bytes)) { err = "cannot read --args-file '" + o.argsFile + "'"; return false; }
        text.assign(bytes.begin(), bytes.end());
    } else if (!o.argsJson.empty()) {
        text = o.argsJson;
    }
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    JsonError je;
    Json parsed;
    if (!parseJson(text, parsed, je)) {
        err = "invalid arguments JSON at line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + ": " + je.message;
        return false;
    }
    if (!parsed.isObject()) { err = "tool arguments must be a JSON object (e.g. {})"; return false; }
    args = parsed;
    return true;
}

std::vector<std::string> saveImages(const std::string& dir, const std::vector<McpImage>& images) {
    std::vector<std::string> paths;
    if (dir.empty() || images.empty()) return paths;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
    int n = 0;
    for (const auto& im : images) {
        n++;
        std::string name = "image_" + std::to_string(n) + "." + mcpMimeExt(im.mime);
        std::filesystem::path p = std::filesystem::u8path(dir) / name;
        if (writeFileBytes(p.u8string(), im.bytes.data(), im.bytes.size())) paths.push_back(p.u8string());
    }
    return paths;
}

// Prints a tools/call, resources/read or prompts/get result. Returns true when no tool-level error.
bool printResult(const McpClientOptions& o, const Json& result, bool& toolError) {
    toolError = false;
    if (result.isObject()) {
        if (const Json* ie = result.get("isError")) if (ie->isBool() && ie->b) toolError = true;
    }
    std::string text;
    std::vector<McpImage> images;
    mcpExtractContent(result, text, images);
    if (o.json) {
        out(result.dump(2) + "\n");
        // --out still works with --json: images are decoded from the result and written to disk.
        if (!o.outDir.empty() && !images.empty()) {
            auto saved = saveImages(o.outDir, images);
            for (const auto& p : saved) {
                std::fprintf(stderr, "[saved: %s]\n", p.c_str());
            }
            std::fflush(stderr);
        }
        return true;
    }
    if (text.empty() && images.empty()) {
        out(result.dump(2) + "\n");
        return true;
    }
    if (!text.empty()) out(text + "\n");
    auto saved = saveImages(o.outDir, images);
    for (const auto& p : saved) out("[saved: " + p + "]\n");
    return true;
}

void printServerBrief(const McpClient& c) {
    std::string name = c.serverInfo().get("name") ? c.serverInfo().get("name")->string() : "?";
    std::string ver = c.serverInfo().get("version") ? c.serverInfo().get("version")->string() : "";
    std::string caps = capList(c.capabilities());
    out("Server: " + c.config().name + "\n");
    out("Transport: " + c.config().transport() + "\n");
    out("Target: " + c.config().target() + "\n");
    out("Protocol: " + c.protocolVersion() + "\n");
    out("Server info: " + name + (ver.empty() ? "" : " " + ver) + "\n");
    out("Capabilities: " + (caps.empty() ? std::string("(none)") : caps) + "\n");
    if (!c.instructions().empty()) out("Instructions: " + c.instructions() + "\n");
}

}  // namespace

int runMcpClientCli(const McpClientOptions& o) {
    if (o.mode == "png-info") {
        std::vector<uint8_t> bytes;
        if (!readFileBytes(o.file, bytes)) return fail("cannot read '" + o.file + "'");
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;
        std::string err;
        if (!decodePngBytes(bytes.data(), bytes.size(), w, h, rgba, err)) return fail("decode '" + o.file + "': " + err);
        if (o.json) {
            // FNV-1a 32-bit over RGBA rows: lets tests verify unfiltering and pixel conversion exactly.
            uint32_t hash = 2166136261u;
            for (uint8_t b : rgba) { hash ^= b; hash *= 16777619u; }
            char hex[16];
            std::snprintf(hex, sizeof(hex), "%08x", (unsigned)hash);
            Json j = Json::object();
            j.set("width", w);
            j.set("height", h);
            j.set("hash", std::string(hex));
            out(j.dump() + "\n");
        } else {
            out(std::to_string(w) + "x" + std::to_string(h) + "\n");
        }
        return 0;
    }

    McpConfig cfg;
    cfg.path = o.configPath;
    std::string err;
    if (!loadMcpConfig(o.configPath, cfg, err)) return fail(err);
    cfg.path = o.configPath;

    if (o.mode == "list") {
        if (o.json) {
            Json arr = Json::array();
            for (const auto& s : cfg.servers) {
                Json j = Json::object();
                j.set("name", s.name);
                j.set("transport", s.transport());
                if (!s.url.empty()) j.set("url", s.url);
                if (!s.command.empty()) {
                    Json cmd = Json::array();
                    for (const auto& c : s.command) cmd.push(c);
                    j.set("command", cmd);
                    if (!s.cwd.empty()) j.set("cwd", s.cwd);
                }
                j.set("timeout", s.timeoutSec);
                arr.push(j);
            }
            out(arr.dump(2) + "\n");
        } else {
            size_t w = 0;
            for (const auto& s : cfg.servers) w = std::max(w, s.name.size());
            for (const auto& s : cfg.servers) {
                std::string line = s.name;
                line.append(w - s.name.size() + 2, ' ');
                line += s.transport();
                line.append(6 - std::min<size_t>(6, s.transport().size()), ' ');
                line += s.target();
                out(line + "\n");
            }
        }
        return 0;
    }
    if (o.mode == "check") {
        out("OK: " + std::to_string(cfg.servers.size()) + " server(s) in " + o.configPath + "\n");
        return 0;
    }

    // Validate tool arguments before launching/connecting to the server.
    Json callArgs;
    if (o.mode == "call" || o.mode == "prompt") {
        if (o.mode == "call" && o.tool.empty()) return fail("--call requires a tool name");
        if (!readJsonArgs(o, callArgs, err)) return fail(err);
    }

    const McpServerConfig* sc = pickServer(cfg, o.server, err);
    if (!sc) return fail(err);
    McpServerConfig use = *sc;
    if (o.timeoutOverride > 0) use.timeoutSec = o.timeoutOverride;

    McpClient client;
    if (!client.connect(use, err)) return fail(use.name + ": " + err);

    if (o.mode == "info") {
        if (o.json) {
            Json j = Json::object();
            j.set("server", use.name);
            j.set("transport", use.transport());
            j.set("target", use.target());
            j.set("protocolVersion", client.protocolVersion());
            j.set("serverInfo", client.serverInfo());
            j.set("capabilities", client.capabilities());
            j.set("instructions", client.instructions());
            out(j.dump(2) + "\n");
        } else {
            printServerBrief(client);
        }
        return 0;
    }
    if (o.mode == "ping") {
        if (!client.ping(err)) return fail(use.name + ": ping failed: " + err);
        if (o.json) out("{\"ok\":true}\n");
        else out("pong\n");
        return 0;
    }
    if (o.mode == "tools") {
        Json tools;
        if (!client.listTools(tools, err)) return fail(use.name + ": " + err);
        if (o.json) {
            Json j = Json::object();
            j.set("server", use.name);
            j.set("tools", tools);
            out(j.dump(2) + "\n");
        } else {
            for (const auto& t : tools.arr) {
                std::string name = t.get("name") ? t.get("name")->string() : "?";
                std::string desk = t.get("description") ? oneLine(t.get("description")->string()) : "";
                std::string title = t.get("title") ? oneLine(t.get("title")->string()) : "";
                std::string line = name;
                if (!title.empty()) line += " (" + title + ")";
                if (!desk.empty()) line += " — " + desk;
                out(line + "\n");
            }
        }
        return 0;
    }
    if (o.mode == "resources") {
        Json res;
        if (!client.listResources(res, err)) return fail(use.name + ": " + err);
        if (o.json) {
            Json j = Json::object();
            j.set("server", use.name);
            j.set("resources", res);
            out(j.dump(2) + "\n");
        } else {
            for (const auto& r : res.arr) {
                std::string uri = r.get("uri") ? r.get("uri")->string() : "?";
                std::string name = r.get("name") ? r.get("name")->string() : "";
                std::string mime = r.get("mimeType") ? r.get("mimeType")->string() : "";
                out(uri + (name.empty() ? "" : "  " + name) + (mime.empty() ? "" : "  " + mime) + "\n");
            }
        }
        return 0;
    }
    if (o.mode == "prompts") {
        Json pr;
        if (!client.listPrompts(pr, err)) return fail(use.name + ": " + err);
        if (o.json) {
            Json j = Json::object();
            j.set("server", use.name);
            j.set("prompts", pr);
            out(j.dump(2) + "\n");
        } else {
            for (const auto& p : pr.arr) {
                std::string name = p.get("name") ? p.get("name")->string() : "?";
                std::string desk = p.get("description") ? oneLine(p.get("description")->string()) : "";
                out(name + (desk.empty() ? "" : " — " + desk) + "\n");
            }
        }
        return 0;
    }
    if (o.mode == "call") {
        Json result;
        if (!client.callTool(o.tool, callArgs, result, err)) return fail(use.name + ": " + o.tool + ": " + err);
        bool toolError = false;
        printResult(o, result, toolError);
        if (toolError) {
            std::fprintf(stderr, "mcp-client: tool '%s' returned isError=true\n", o.tool.c_str());
            std::fflush(stderr);
            return 1;
        }
        return 0;
    }
    if (o.mode == "read") {
        Json result;
        if (!client.readResource(o.uri, result, err)) return fail(use.name + ": " + err);
        bool toolError = false;
        printResult(o, result, toolError);
        return 0;
    }
    if (o.mode == "prompt") {
        Json result;
        if (!client.getPrompt(o.name, callArgs, result, err)) return fail(use.name + ": " + err);
        bool toolError = false;
        printResult(o, result, toolError);
        return 0;
    }
    return fail("unknown mode '" + o.mode + "'");
}

}  // namespace sf
