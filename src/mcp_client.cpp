// MCP Client — JSON config parsing, JSON-RPC MCP client, args template, result content extraction.
#include "mcp_client.hpp"
#include "scene.hpp"
#include "version.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

namespace sf {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

std::string jsonToEnvString(const Json& v) {
    if (v.isString()) return v.str;
    if (v.isNumber()) {
        char buf[64];
        if (v.num == (double)(long long)v.num) std::snprintf(buf, sizeof(buf), "%lld", (long long)v.num);
        else std::snprintf(buf, sizeof(buf), "%.17g", v.num);
        return buf;
    }
    if (v.isBool()) return v.b ? "true" : "false";
    if (v.isNull()) return "";
    return v.dump();
}

// --- arguments template from JSON Schema ---------------------------------------------------

Json templateForSchema(const Json& schema, int depth) {
    if (depth > 12 || !schema.isObject()) return Json();
    if (const Json* d = schema.get("default")) return *d;
    if (const Json* c = schema.get("const")) return *c;
    if (const Json* e = schema.get("enum")) {
        if (e->isArray() && !e->arr.empty()) return e->arr[0];
    }
    for (const char* comb : {"oneOf", "anyOf"}) {
        if (const Json* c = schema.get(comb)) {
            if (c->isArray() && !c->arr.empty()) return templateForSchema(c->arr[0], depth + 1);
        }
    }
    if (const Json* all = schema.get("allOf")) {
        if (all->isArray()) {
            Json merged = Json::object();
            for (const auto& sub : all->arr) {
                Json t = templateForSchema(sub, depth + 1);
                if (t.isObject()) for (const auto& kv : t.obj) merged.set(kv.first, kv.second);
            }
            return merged;
        }
    }
    std::string type;
    if (const Json* t = schema.get("type")) {
        if (t->isString()) type = t->str;
        else if (t->isArray()) {
            for (const auto& x : t->arr) if (x.isString() && x.str != "null") { type = x.str; break; }
        }
    }
    if (type.empty()) {
        if (schema.has("properties") || schema.has("required")) type = "object";
        else if (schema.has("items")) type = "array";
    }
    if (type == "object") {
        Json obj = Json::object();
        const Json* props = schema.get("properties");
        if (props && props->isObject()) {
            std::set<std::string> names;
            if (const Json* req = schema.get("required")) {
                if (req->isArray()) for (const auto& r : req->arr) if (r.isString()) names.insert(r.str);
            }
            // No "required" list: include every property (a compact but complete template).
            if (!schema.has("required")) for (const auto& kv : props->obj) names.insert(kv.first);
            for (const auto& kv : props->obj) {
                if (!names.count(kv.first)) continue;
                obj.set(kv.first, templateForSchema(kv.second, depth + 1));
            }
        }
        return obj;
    }
    if (type == "array") {
        // Empty array is a valid starting point; keeps large nested required schemas compact.
        return Json::array();
    }
    if (type == "string") return Json("");
    if (type == "integer" || type == "number") return Json(0);
    if (type == "boolean") return Json(false);
    if (type == "null") return Json(nullptr);
    return Json::object();  // untyped schema (e.g. "Scene JSON object, or a JSON string"): an empty object is the best placeholder
}

bool hasHeader(const std::vector<std::pair<std::string, std::string>>& hs, const std::string& name) {
    for (const auto& h : hs) if (lowerAscii(h.first) == lowerAscii(name)) return true;
    return false;
}

bool parseServerEntry(const std::string& name, const Json& j, const std::string& p, bool opencode, McpServerConfig& sc, std::string& err) {
    if (!j.isObject()) { err = p + ": expected an object with 'url' or 'command'"; return false; }
    if (const Json* en = j.get("enabled")) if (en->isBool() && !en->b) return false;
    if (const Json* dis = j.get("disabled")) if (dis->isBool() && dis->b) return false;
    sc.name = name;

    std::string type;
    if (const Json* t = j.get("type")) {
        if (t->isString()) type = lowerAscii(t->str);
        else if (!t->isNull()) { err = p + ".type: expected a string"; return false; }
    }
    if (const Json* u = j.get("url")) {
        if (!u->isString()) { err = p + ".url: expected a string"; return false; }
        sc.url = trim(u->str);
    }
    if (const Json* c = j.get("command")) {
        if (c->isString()) {
            sc.command.push_back(c->str);
        } else if (c->isArray()) {
            for (size_t i = 0; i < c->arr.size(); i++) {
                if (!c->arr[i].isString()) { err = p + ".command[" + std::to_string(i) + "]: expected a string"; return false; }
                sc.command.push_back(c->arr[i].str);
            }
        } else if (!c->isNull()) {
            err = p + ".command: expected a string or an array of strings";
            return false;
        }
    }
    if (const Json* a = j.get("args")) {
        if (!a->isArray()) { err = p + ".args: expected an array of strings"; return false; }
        for (size_t i = 0; i < a->arr.size(); i++) {
            if (!a->arr[i].isString()) { err = p + ".args[" + std::to_string(i) + "]: expected a string"; return false; }
            sc.command.push_back(a->arr[i].str);
        }
    }
    bool hasUrl = !sc.url.empty();
    bool hasCmd = !sc.command.empty() && !sc.command[0].empty();
    if (hasUrl && hasCmd) { err = p + ": has both 'url' and 'command' (use one transport per server)"; return false; }
    if (!hasUrl && !hasCmd) {
        if (opencode && type == "remote") err = p + ": remote server has no 'url'";
        else if (opencode && type == "local") err = p + ": local server has no 'command'";
        else err = p + ": missing 'url' or 'command'";
        return false;
    }
    if (opencode && type == "remote" && !hasUrl) { err = p + ": type 'remote' requires 'url'"; return false; }
    if (opencode && type == "local" && !hasCmd) { err = p + ": type 'local' requires 'command'"; return false; }
    if (opencode && type == "remote" && hasCmd) { err = p + ": type 'remote' cannot have 'command'"; return false; }
    if (opencode && type == "local" && hasUrl) { err = p + ": type 'local' cannot have 'url'"; return false; }
    if (hasUrl) {
        std::string low = lowerAscii(sc.url);
        if (low.rfind("http://", 0) != 0 && low.rfind("https://", 0) != 0) {
            err = p + ".url: expected an http:// or https:// URL";
            return false;
        }
    }
    if (const Json* cw = j.get("cwd")) {
        if (cw->isString()) sc.cwd = cw->str;
        else { err = p + ".cwd: expected a string"; return false; }
    }
    const Json* env = j.get("env");
    if (!env) env = j.get("environment");
    if (env) {
        if (!env->isObject()) { err = p + ".env: expected an object of KEY -> value"; return false; }
        for (const auto& kv : env->obj) {
            if (kv.second.isObject() || kv.second.isArray()) { err = p + ".env." + kv.first + ": expected a string"; return false; }
            sc.env.emplace_back(kv.first, jsonToEnvString(kv.second));
        }
    }
    if (const Json* hs = j.get("headers")) {
        if (!hs->isObject()) { err = p + ".headers: expected an object of Header -> value"; return false; }
        for (const auto& kv : hs->obj) {
            if (!kv.second.isString()) { err = p + ".headers." + kv.first + ": expected a string"; return false; }
            std::string val = kv.second.str;
            val.erase(std::remove(val.begin(), val.end(), '\r'), val.end());
            val.erase(std::remove(val.begin(), val.end(), '\n'), val.end());
            sc.headers.emplace_back(kv.first, val);
        }
    }
    if (const Json* tk = j.get("token")) {
        if (!tk->isString()) { err = p + ".token: expected a string"; return false; }
        if (!tk->str.empty() && !hasHeader(sc.headers, "authorization")) {
            sc.headers.emplace_back("Authorization", "Bearer " + tk->str);
        }
    }
    const Json* to = j.get("timeout");
    if (!to) to = j.get("timeoutSec");
    if (to) {
        if (!to->isNumber()) { err = p + ".timeout: expected a number of seconds"; return false; }
        if (to->num < 1 || to->num > 3600) { err = p + ".timeout: expected 1..3600 seconds"; return false; }
        sc.timeoutSec = (int)to->num;
    }
    return true;
}

}  // namespace

bool parseMcpConfig(const Json& root, McpConfig& out, std::string& err) {
    out = McpConfig();
    err.clear();
    if (!root.isObject()) { err = "root: expected a JSON object"; return false; }
    std::string container = "mcpServers";
    bool opencode = false;
    const Json* map = root.get("mcpServers");
    if (!map) {
        map = root.get("mcp");
        if (map) { container = "mcp"; opencode = true; }
    }
    if (!map) {
        // A lone server entry is also accepted: { "url": "..." } or { "command": "..." }
        if (root.has("url") || root.has("command")) {
            McpServerConfig sc;
            if (!parseServerEntry("server", root, "server", false, sc, err)) return false;
            out.servers.push_back(std::move(sc));
            return true;
        }
        err = "root: missing 'mcpServers' object (expected { \"mcpServers\": { \"name\": { \"url\": ... } } })";
        return false;
    }
    if (!map->isObject()) { err = container + ": expected an object mapping server name -> settings"; return false; }
    for (const auto& kv : map->obj) {
        const std::string& name = kv.first;
        std::string p = container + "." + name;
        if (trim(name).empty()) { err = container + ": empty server name"; return false; }
        McpServerConfig sc;
        size_t before = out.servers.size();
        std::string e;
        if (!parseServerEntry(name, kv.second, p, opencode, sc, e)) {
            if (!e.empty()) { err = e; return false; }
            continue;  // disabled entry
        }
        (void)before;
        out.servers.push_back(std::move(sc));
    }
    if (out.servers.empty()) { err = container + ": no enabled servers (nothing to connect to)"; return false; }
    return true;
}

bool parseMcpConfigText(const std::string& text, McpConfig& out, std::string& err) {
    std::string t = text;
    if (t.size() >= 3 && (unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) t.erase(0, 3);
    Json root;
    JsonError je;
    if (!parseJson(t, root, je)) {
        err = "JSON parse error at line " + std::to_string(je.line) + ", col " + std::to_string(je.col) + ": " + je.message;
        return false;
    }
    return parseMcpConfig(root, out, err);
}

bool loadMcpConfig(const std::string& path, McpConfig& out, std::string& err) {
    std::vector<uint8_t> bytes;
    if (!readFileBytes(path, bytes)) { err = "cannot read config file '" + path + "'"; return false; }
    std::string text(bytes.begin(), bytes.end());
    if (!parseMcpConfigText(text, out, err)) return false;
    out.path = path;
    return true;
}

Json mcpArgsTemplate(const Json& schema) {
    if (!schema.isObject()) return Json::object();
    return templateForSchema(schema, 0);
}

std::string mcpMimeExt(const std::string& mime) {
    std::string m = lowerAscii(trim(mime));
    size_t semi = m.find(';');
    if (semi != std::string::npos) m = trim(m.substr(0, semi));
    if (m == "image/png" || m == "image/x-png") return "png";
    if (m == "image/jpeg" || m == "image/jpg") return "jpg";
    if (m == "image/gif") return "gif";
    if (m == "image/webp") return "webp";
    if (m == "image/bmp") return "bmp";
    if (m == "image/svg+xml") return "svg";
    return "bin";
}

void mcpExtractContent(const Json& result, std::string& text, std::vector<McpImage>& images) {
    text.clear();
    images.clear();
    if (!result.isObject()) return;
    auto appendText = [&](const std::string& s) {
        if (s.empty()) return;
        if (!text.empty()) text += "\n";
        text += s;
    };
    auto addImage = [&](const std::string& data, const std::string& mime, const std::string& name) {
        McpImage im;
        im.mime = mime.empty() ? "image/png" : mime;
        im.name = name;
        if (base64Decode(data, im.bytes)) images.push_back(std::move(im));
    };
    std::function<void(const Json&, const std::string&)> addItem;
    addItem = [&](const Json& item, const std::string& prefix) {
        if (item.isString()) { appendText(prefix + item.str); return; }
        if (!item.isObject()) return;
        std::string type = item.get("type") ? item.get("type")->string() : "";
        if (type.empty()) {
            // resource contents item: { uri, mimeType, text | blob }
            if (item.has("uri") || item.has("blob")) type = "resource_contents";
        }
        if (type == "text") {
            const Json* t = item.get("text");
            if (t && t->isString()) appendText(prefix + t->str);
        } else if (type == "image") {
            const Json* d = item.get("data");
            const Json* mt = item.get("mimeType");
            std::string mime = mt && mt->isString() ? mt->str : "image/png";
            std::string nm = item.get("title") ? item.get("title")->string() : std::string();
            if (d && d->isString()) {
                size_t before = images.size();
                addImage(d->str, mime, nm);
                size_t sz = images.size() > before ? images.back().bytes.size() : 0;
                appendText(prefix + "[image: " + mime + ", " + std::to_string(sz) + " bytes]");
            } else {
                appendText(prefix + "[image: " + mime + " (no data)]");
            }
        } else if (type == "audio") {
            const Json* d = item.get("data");
            const Json* mt = item.get("mimeType");
            size_t sz = 0;
            if (d && d->isString()) { std::vector<uint8_t> tmp; if (base64Decode(d->str, tmp)) sz = tmp.size(); }
            appendText(prefix + "[audio: " + (mt && mt->isString() ? mt->str : std::string("audio")) + ", " + std::to_string(sz) + " bytes]");
        } else if (type == "resource") {
            const Json* r = item.get("resource");
            if (r && r->isObject()) addItem(*r, prefix);
        } else if (type == "resource_link" || type == "resource_contents") {
            std::string uri = item.get("uri") ? item.get("uri")->string() : "";
            std::string mime = item.get("mimeType") ? item.get("mimeType")->string() : "";
            std::string name = item.get("name") ? item.get("name")->string() : "";
            const Json* t = item.get("text");
            const Json* b = item.get("blob");
            if (t && t->isString()) {
                appendText(prefix + t->str);
            } else if (b && b->isString()) {
                std::vector<uint8_t> tmp;
                if (base64Decode(b->str, tmp)) {
                    std::string low = lowerAscii(mime);
                    if (low.rfind("image/", 0) == 0) {
                        McpImage im;
                        im.mime = mime;
                        im.name = uri.empty() ? name : uri;
                        im.bytes = std::move(tmp);
                        images.push_back(std::move(im));
                        appendText(prefix + "[image: " + mime + ", " + std::to_string(images.back().bytes.size()) + " bytes]");
                    } else {
                        appendText(prefix + "[resource: " + (uri.empty() ? name : uri) + " (" + mime + "), " + std::to_string(tmp.size()) + " bytes]");
                    }
                }
            } else {
                appendText(prefix + "[resource: " + (uri.empty() ? name : uri) + (mime.empty() ? "" : " (" + mime + ")") + "]");
            }
        } else if (item.has("blob") || item.has("text")) {
            // bare resource contents item without type
            Json copy = item;
            copy.set("type", "resource_contents");
            addItem(copy, prefix);
        } else {
            appendText(prefix + item.dump());
        }
    };

    if (const Json* content = result.get("content")) {
        if (content->isArray()) for (const auto& item : content->arr) addItem(item, "");
    }
    if (const Json* contents = result.get("contents")) {
        if (contents->isArray()) for (const auto& item : contents->arr) addItem(item, "");
    }
    if (const Json* messages = result.get("messages")) {
        if (messages->isArray()) {
            for (const auto& msg : messages->arr) {
                if (!msg.isObject()) continue;
                std::string role = msg.get("role") ? msg.get("role")->string() : "";
                const Json* c = msg.get("content");
                std::string prefix = role.empty() ? "" : "[" + role + "] ";
                if (c) {
                    if (c->isArray()) for (const auto& item : c->arr) addItem(item, prefix);
                    else addItem(*c, prefix);
                }
            }
        }
    }
    if (text.empty()) {
        // Fall back to a raw representation when the result has no recognised content fields.
        if (result.has("content") || result.has("contents") || result.has("messages") || result.has("structuredContent")) {
            const Json* sc = result.get("structuredContent");
            if (sc && !sc->isNull()) text = sc->dump(2);
        }
    }
}

// ------------------------------------------------------------------------------ McpClient

McpClient::McpClient() = default;
McpClient::~McpClient() { disconnect(); }

bool McpClient::connect(const McpServerConfig& cfg, std::string& err) {
    disconnect();
    err.clear();
    cfg_ = cfg;
    if (cfg_.url.empty() && (cfg_.command.empty() || cfg_.command[0].empty())) {
        err = "server '" + cfg_.name + "': no url or command";
        return false;
    }
    transport_ = !cfg_.url.empty() ? createHttpTransport(cfg_) : createStdioTransport(cfg_);
    if (!transport_) { err = "cannot create transport"; return false; }
    if (!transport_->start(err)) {
        err = "transport start failed: " + err;
        transport_.reset();
        return false;
    }

    Json params = Json::object();
    params.set("protocolVersion", "2025-03-26");
    params.set("capabilities", Json::object());
    Json ci = Json::object();
    ci.set("name", "mcp-client");
    ci.set("version", SF_VERSION);
    params.set("clientInfo", ci);

    Json res;
    if (!rpc("initialize", params, false, res, err)) {
        err = "initialize failed: " + err;
        disconnect();
        return false;
    }
    if (!res.isObject()) { err = "initialize: server returned a non-object result"; disconnect(); return false; }
    serverInfo_ = res.get("serverInfo") ? *res.get("serverInfo") : Json::object();
    capabilities_ = res.get("capabilities") ? *res.get("capabilities") : Json::object();
    instructions_ = res.get("instructions") && res.get("instructions")->isString() ? res.get("instructions")->str : "";
    protocolVersion_ = res.get("protocolVersion") && res.get("protocolVersion")->isString() ? res.get("protocolVersion")->str : "2025-03-26";
    transport_->setProtocolVersion(protocolVersion_);

    if (!rpc("notifications/initialized", Json::object(), true, res, err)) {
        err = "notifications/initialized failed: " + err;
        disconnect();
        return false;
    }
    connected_ = true;
    return true;
}

void McpClient::disconnect() {
    if (transport_) {
        transport_->stop();
        transport_.reset();
    }
    connected_ = false;
    serverInfo_ = Json();
    capabilities_ = Json();
    instructions_.clear();
    protocolVersion_.clear();
}

bool McpClient::rpc(const std::string& method, const Json& params, bool notification, Json& result, std::string& err) {
    err.clear();
    result = Json();
    if (!transport_) { err = "not connected"; return false; }
    Json msg = Json::object();
    msg.set("jsonrpc", "2.0");
    int id = 0;
    if (!notification) { id = nextId_++; msg.set("id", id); }
    msg.set("method", method);
    msg.set("params", params);
    Json resp;
    if (!transport_->exchange(msg, resp, err)) return false;
    if (notification) return true;
    if (!resp.isObject()) { err = "empty or invalid response from server"; return false; }
    if (const Json* e = resp.get("error")) {
        if (e->isObject()) {
            std::string m = e->get("message") && e->get("message")->isString() ? e->get("message")->str : "unknown error";
            const Json* code = e->get("code");
            err = m + (code && code->isNumber() ? " (code " + std::to_string((long long)code->num) + ")" : "");
        } else {
            err = e->isString() ? e->str : e->dump();
        }
        return false;
    }
    if (const Json* rid = resp.get("id")) {
        if (rid->isNumber() && (long long)rid->num != id) {
            err = "response id mismatch (expected " + std::to_string(id) + ")";
            return false;
        }
    }
    if (const Json* r = resp.get("result")) result = *r;
    return true;
}

bool McpClient::request(const std::string& method, const Json& params, Json& result, std::string& err) {
    return rpc(method, params, false, result, err);
}
bool McpClient::notify(const std::string& method, const Json& params, std::string& err) {
    Json ignored;
    return rpc(method, params, true, ignored, err);
}

bool McpClient::ping(std::string& err) {
    Json res;
    return rpc("ping", Json::object(), false, res, err);
}

bool McpClient::listTools(Json& tools, std::string& err) {
    tools = Json::array();
    Json cursor;
    bool haveCursor = false;
    for (int page = 0; page < 200; page++) {
        Json params = Json::object();
        if (haveCursor) params.set("cursor", cursor);
        Json res;
        if (!rpc("tools/list", params, false, res, err)) return false;
        if (!res.isObject()) { err = "tools/list: non-object result"; return false; }
        if (const Json* arr = res.get("tools")) {
            if (arr->isArray()) for (const auto& t : arr->arr) tools.push(t);
        }
        const Json* nc = res.get("nextCursor");
        if (nc && nc->isString() && !nc->str.empty()) { cursor = *nc; haveCursor = true; }
        else break;
    }
    return true;
}

bool McpClient::callTool(const std::string& name, const Json& args, Json& result, std::string& err) {
    Json params = Json::object();
    params.set("name", name);
    params.set("arguments", args.isObject() ? args : Json::object());
    return rpc("tools/call", params, false, result, err);
}

bool McpClient::listResources(Json& resources, std::string& err) {
    resources = Json::array();
    Json cursor;
    bool haveCursor = false;
    for (int page = 0; page < 200; page++) {
        Json params = Json::object();
        if (haveCursor) params.set("cursor", cursor);
        Json res;
        if (!rpc("resources/list", params, false, res, err)) return false;
        if (!res.isObject()) { err = "resources/list: non-object result"; return false; }
        if (const Json* arr = res.get("resources")) {
            if (arr->isArray()) for (const auto& r : arr->arr) resources.push(r);
        }
        const Json* nc = res.get("nextCursor");
        if (nc && nc->isString() && !nc->str.empty()) { cursor = *nc; haveCursor = true; }
        else break;
    }
    return true;
}

bool McpClient::readResource(const std::string& uri, Json& result, std::string& err) {
    Json params = Json::object();
    params.set("uri", uri);
    return rpc("resources/read", params, false, result, err);
}

bool McpClient::listPrompts(Json& prompts, std::string& err) {
    prompts = Json::array();
    Json cursor;
    bool haveCursor = false;
    for (int page = 0; page < 200; page++) {
        Json params = Json::object();
        if (haveCursor) params.set("cursor", cursor);
        Json res;
        if (!rpc("prompts/list", params, false, res, err)) return false;
        if (!res.isObject()) { err = "prompts/list: non-object result"; return false; }
        if (const Json* arr = res.get("prompts")) {
            if (arr->isArray()) for (const auto& p : arr->arr) prompts.push(p);
        }
        const Json* nc = res.get("nextCursor");
        if (nc && nc->isString() && !nc->str.empty()) { cursor = *nc; haveCursor = true; }
        else break;
    }
    return true;
}

bool McpClient::getPrompt(const std::string& name, const Json& args, Json& result, std::string& err) {
    Json params = Json::object();
    params.set("name", name);
    if (args.isObject()) params.set("arguments", args);
    return rpc("prompts/get", params, false, result, err);
}

}  // namespace sf
