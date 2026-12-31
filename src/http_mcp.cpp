// SceneForge — local HTTP server exposing the MCP core over Streamable HTTP (stateless).
#include "http_mcp.hpp"
#include "mcp.hpp"
#include "json.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

namespace sf {
namespace {

long long nowUnix() { return (long long)std::time(nullptr); }

std::string toLower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

std::string htmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c; break;
        }
    }
    return out;
}

bool ctEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        volatile unsigned char sink = 0;
        for (size_t i = 0; i < b.size(); i++) sink ^= (unsigned char)b[i];
        (void)sink;
        return false;
    }
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); i++) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

// True when target == "/" + token + suffix, comparing the token in constant time.
bool matchTokenPath(const std::string& target, const std::string& token, const std::string& suffix) {
    if (target.size() != 1 + token.size() + suffix.size()) return false;
    if (target.empty() || target[0] != '/') return false;
    std::string got = target.substr(1, token.size());
    if (!ctEqual(got, token)) return false;
    return target.compare(1 + token.size(), suffix.size(), suffix) == 0;
}

bool hostLooksValid(const std::string& host) {
    if (host.empty() || host.size() > 255) return false;
    for (char c : host) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '.' || c == '-' || c == ':' || c == '[' || c == ']';
        if (!ok) return false;
    }
    return true;
}

// ---------------------------------------------------------------- HTTP plumbing

struct HttpRequest {
    std::string method;
    std::string target;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;

    const std::string* header(const std::string& lowerName) const {
        for (const auto& kv : headers) if (kv.first == lowerName) return &kv.second;
        return nullptr;
    }
    std::string headerOr(const std::string& lowerName, const std::string& def) const {
        const std::string* v = header(lowerName);
        return v ? *v : def;
    }
};

struct Response {
    int code = 200;
    std::string contentType;   // empty = no Content-Type header
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
};

struct Conn {
    SOCKET s = INVALID_SOCKET;
    std::string buf;
    size_t pos = 0;

    bool fill() {
        char tmp[16384];
        int n = recv(s, tmp, (int)sizeof(tmp), 0);
        if (n <= 0) return false;
        buf.append(tmp, (size_t)n);
        return true;
    }
    bool readLine(std::string& line, size_t maxLen = 65536) {
        for (;;) {
            size_t i = buf.find("\r\n", pos);
            if (i != std::string::npos) {
                line = buf.substr(pos, i - pos);
                pos = i + 2;
                return true;
            }
            if (buf.size() - pos > maxLen) return false;
            if (!fill()) return false;
        }
    }
    bool readExact(std::string& out, size_t n) {
        while (buf.size() - pos < n) {
            if (!fill()) return false;
        }
        out.assign(buf, pos, n);
        pos += n;
        return true;
    }
};

const size_t kMaxBodyBytes = 64u * 1024u * 1024u;

bool readChunked(Conn& c, std::string& body) {
    for (;;) {
        std::string line;
        if (!c.readLine(line, 4096)) return false;
        size_t semi = line.find(';');
        std::string hex = trim(semi == std::string::npos ? line : line.substr(0, semi));
        if (hex.empty()) return false;
        char* end = nullptr;
        unsigned long long sz = std::strtoull(hex.c_str(), &end, 16);
        if (end == hex.c_str() || *end != '\0') return false;
        if (sz == 0) {
            for (;;) {
                std::string t;
                if (!c.readLine(t)) return false;
                if (t.empty()) break;
            }
            return true;
        }
        if (sz > kMaxBodyBytes || body.size() + (size_t)sz > kMaxBodyBytes) return false;
        std::string chunk;
        if (!c.readExact(chunk, (size_t)sz)) return false;
        body += chunk;
        std::string crlf;
        if (!c.readExact(crlf, 2)) return false;
    }
}

// Returns 0 = ok, 413 = too large, -1 = malformed / io error.
int readRequest(Conn& c, HttpRequest& req) {
    std::string line;
    if (!c.readLine(line)) return -1;
    if (line.empty()) return -1;  // tolerate nothing; browsers do not send leading CRLF
    // METHOD SP TARGET SP VERSION
    size_t sp1 = line.find(' ');
    size_t sp2 = sp1 == std::string::npos ? std::string::npos : line.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) return -1;
    req.method = line.substr(0, sp1);
    std::string target = line.substr(sp1 + 1, sp2 - sp1 - 1);
    // absolute-form -> origin-form
    if (target.rfind("http://", 0) == 0 || target.rfind("https://", 0) == 0) {
        size_t schemeEnd = target.find("://") + 3;
        size_t slash = target.find('/', schemeEnd);
        target = (slash == std::string::npos) ? "/" : target.substr(slash);
    }
    size_t q = target.find('?');
    if (q != std::string::npos) target.resize(q);
    size_t hash = target.find('#');
    if (hash != std::string::npos) target.resize(hash);
    req.target = target;

    for (;;) {
        std::string h;
        if (!c.readLine(h, 16384)) return -1;
        if (h.empty()) break;
        size_t colon = h.find(':');
        if (colon == std::string::npos) continue;
        std::string name = toLower(trim(h.substr(0, colon)));
        std::string value = trim(h.substr(colon + 1));
        req.headers.emplace_back(std::move(name), std::move(value));
        if (req.headers.size() > 200) return -1;
    }

    long long contentLength = -1;
    if (const std::string* cl = req.header("content-length")) {
        char* end = nullptr;
        contentLength = std::strtoll(cl->c_str(), &end, 10);
        if (end == cl->c_str() || *end != '\0' || contentLength < 0) return -1;
        if ((unsigned long long)contentLength > kMaxBodyBytes) return 413;
    }
    bool chunked = false;
    if (const std::string* te = req.header("transfer-encoding")) {
        if (toLower(*te).find("chunked") != std::string::npos) chunked = true;
    }
    if (contentLength > 0 || chunked) {
        if (const std::string* ex = req.header("expect")) {
            if (toLower(*ex).find("100-continue") != std::string::npos) {
                const char* cont = "HTTP/1.1 100 Continue\r\n\r\n";
                send(c.s, cont, (int)std::strlen(cont), 0);
            }
        }
    }
    if (chunked) {
        if (!readChunked(c, req.body)) return (req.body.size() >= kMaxBodyBytes) ? 413 : -1;
    } else if (contentLength > 0) {
        if (!c.readExact(req.body, (size_t)contentLength)) return -1;
    }
    return 0;
}

const char* reasonPhrase(int code) {
    switch (code) {
        case 200: return "OK";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        default: return "Internal Server Error";
    }
}

bool sendAll(SOCKET s, const char* data, size_t len) {
    size_t off = 0;
    while (off < len) {
        size_t chunk = std::min<size_t>(len - off, 1u << 20);
        int n = send(s, data + off, (int)chunk, 0);
        if (n <= 0) return false;
        off += (size_t)n;
    }
    return true;
}

void sendResponse(SOCKET s, const Response& r) {
    std::string head;
    head.reserve(512);
    head += "HTTP/1.1 " + std::to_string(r.code) + " " + reasonPhrase(r.code) + "\r\n";
    if (!r.contentType.empty()) head += "Content-Type: " + r.contentType + "\r\n";
    head += "Content-Length: " + std::to_string(r.body.size()) + "\r\n";
    head += "Connection: close\r\n";
    head += "Access-Control-Allow-Origin: *\r\n";
    head += "Access-Control-Expose-Headers: Mcp-Session-Id, MCP-Protocol-Version\r\n";
    head += "Cache-Control: no-store\r\n";
    head += "Referrer-Policy: no-referrer\r\n";
    head += "X-Content-Type-Options: nosniff\r\n";
    for (const auto& h : r.headers) head += h.first + ": " + h.second + "\r\n";
    head += "\r\n";
    if (sendAll(s, head.data(), head.size()) && !r.body.empty()) sendAll(s, r.body.data(), r.body.size());
}

// ---------------------------------------------------------------- HTML pages

std::string landingHtml() {
    return R"HTML(<!doctype html>
<html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="referrer" content="no-referrer"><title>SceneForge MCP</title>
<style>
:root{color-scheme:light}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;padding:24px;
font:16px/1.55 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;background:#f1f5f9;color:#0f172a}
.card{max-width:540px;background:#fff;border-radius:18px;padding:28px 26px;box-shadow:0 10px 30px rgba(15,23,42,.08)}
.dot{display:inline-block;width:10px;height:10px;border-radius:50%;background:#16a34a;margin-right:8px}
h1{font-size:22px;margin:10px 0 8px}
p{margin:8px 0;color:#334155}
.small{font-size:13px;color:#64748b}
</style></head><body><main class="card">
<div><span class="dot"></span><b>SceneForge remote MCP is running</b></div>
<h1>Точка входа приватного коннектора</h1>
<p>Этот адрес работает, но для подключения нужна приватная ссылка с токеном.</p>
<p>Откройте приватную ссылку или отсканируйте QR-код в окне <b>SceneForge Connect</b> &mdash; на открывшейся странице будет большая кнопка «Скопировать URL» для Claude.</p>
<p class="small" lang="en">Public entry point of a private MCP connector. Open the private token link (or scan the QR code shown in the SceneForge Connect window) to get the connector URL for Claude.</p>
</main></body></html>
)HTML";
}

std::string helperHtml(const std::string& mcpUrl, const McpStats& st, int port) {
    const std::string esc = htmlEscape(mcpUrl);
    std::string html;
    html.reserve(9000);
    html += R"HTML(<!doctype html>
<html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="referrer" content="no-referrer"><title>SceneForge — подключение к Claude</title>
<style>
:root{color-scheme:light}
*{box-sizing:border-box}
body{margin:0;padding:20px 14px 40px;font:16px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;
background:linear-gradient(180deg,#eef4ff 0%,#f8fafc 260px);color:#0f172a}
main{max-width:560px;margin:0 auto}
.badge{display:inline-flex;align-items:center;gap:8px;background:#dcfce7;color:#166534;font-weight:600;
font-size:13px;padding:5px 12px;border-radius:999px}
h1{font-size:26px;line-height:1.2;margin:14px 0 6px}
.sub{margin:0 0 16px;color:#475569}
.card{background:#fff;border-radius:18px;padding:18px;box-shadow:0 10px 30px rgba(15,23,42,.08);margin:14px 0}
.urlrow{display:flex;flex-direction:column;gap:10px}
input#url{width:100%;font:600 15px/1.3 ui-monospace,SFMono-Regular,Consolas,monospace;padding:14px 12px;
border:2px solid #bfdbfe;border-radius:12px;background:#f8fbff;color:#0f172a;-webkit-user-select:all;user-select:all}
button#copy{width:100%;border:0;border-radius:14px;padding:16px;font:700 17px/1.2 inherit;color:#fff;
background:#2563eb;cursor:pointer;box-shadow:0 6px 16px rgba(37,99,235,.35);transition:transform .06s ease,background .15s ease}
button#copy:active{transform:scale(.985);background:#1d4ed8}
.hint{font-size:13px;color:#64748b;margin-top:8px;text-align:center}
.toast{position:fixed;left:50%;bottom:26px;transform:translate(-50%,20px);opacity:0;pointer-events:none;
background:#0f172a;color:#fff;padding:11px 18px;border-radius:999px;font-weight:600;font-size:14px;
transition:opacity .18s ease,transform .18s ease;z-index:9}
.toast.show{opacity:1;transform:translate(-50%,0)}
h2{font-size:16px;margin:0 0 8px}
ol.steps{margin:0;padding-left:22px}
ol.steps li{margin:0 0 10px}
.en{color:#64748b;font-size:13px}
.warn{background:#fff7ed;border:1px solid #fed7aa}
.warn b{color:#9a3412}
.note{font-size:14px;color:#475569}
footer{font-size:12.5px;color:#64748b;text-align:center;margin-top:18px}
</style></head><body><main>
<span class="badge">&#9679; SceneForge MCP работает</span>
<h1>Подключение к Claude</h1>
<p class="sub">Скопируйте ссылку и добавьте её в Claude как пользовательский коннектор.</p>

<div class="card">
  <div class="urlrow">
    <input id="url" readonly value=")HTML";
    html += esc;
    html += R"HTML(" onclick="this.select()">
    <button id="copy" type="button">Скопировать URL для Claude</button>
  </div>
  <div class="hint">Нажмите на поле, чтобы выделить ссылку, или нажмите кнопку — ссылка скопируется в буфер обмена.</div>
</div>

<div class="card">
  <h2>Как добавить в Claude</h2>
  <ol class="steps">
    <li>Откройте <b>Claude</b> (на телефоне или на claude.ai) и войдите в аккаунт.</li>
    <li>Откройте <b>Настройки &rarr; Коннекторы &rarr; Добавить пользовательский коннектор</b>.<br><span class="en">Settings &rarr; Connectors &rarr; Add custom connector</span></li>
    <li>Вставьте скопированную ссылку в поле <b>URL</b>.</li>
    <li>Оставьте <b>No sign-in</b> (без входа) и нажмите <b>Добавить</b> / <b>Add</b>.</li>
    <li>В чате нажмите <b>+ &rarr; Коннекторы</b> (Connectors) и включите <b>SceneForge</b>.</li>
    <li>Напишите в чате: «Вызови sceneforge_docs, создай сцену с кубом, отрендери и покажи картинку».</li>
  </ol>
</div>

<div class="card warn">
  <b>Ссылка секретная.</b> Не пересылайте её другим: любой, у кого она есть, может управлять SceneForge на этом компьютере.
  Ссылка меняется при каждом запуске программы. Если программа была перезапущена, удалите старый коннектор в Claude
  (Настройки &rarr; Коннекторы) и добавьте новый с новой ссылкой: URL уже созданного коннектора изменить нельзя.
</div>

<div class="card note">
  В Claude размер результата одного инструмента ограничен ~150&nbsp;000 символов, поэтому в remote-режиме картинки
  автоматически уменьшаются (до 480&nbsp;px, ssaa&nbsp;=&nbsp;1). Для полноразмерного рендера запустите
  <code>sceneforge.exe render</code> локально; параметр <code>out</code> сохраняет на компьютере уже уменьшенную картинку.
</div>

<footer>Запросов к MCP: )HTML";
    html += std::to_string(st.mcpRequests);
    html += " &middot; вызовов инструментов: ";
    html += std::to_string(st.toolCalls);
    html += " &middot; порт: ";
    html += std::to_string(port);
    html += R"HTML(</footer>
</main>
<div id="toast" class="toast">Скопировано &#10003;</div>
<script>
(function(){
  var input=document.getElementById('url'), btn=document.getElementById('copy'), toast=document.getElementById('toast');
  function showToast(msg){ toast.textContent=msg; toast.classList.add('show'); clearTimeout(showToast._t); showToast._t=setTimeout(function(){ toast.classList.remove('show'); },1900); }
  function fallbackCopy(){
    input.focus(); input.select(); input.setSelectionRange(0, input.value.length);
    try { return document.execCommand('copy'); } catch(e) { return false; }
  }
  function done(ok){
    if(ok){ showToast('Скопировано \u2713'); btn.textContent='Скопировано \u2713'; }
    else { fallbackCopy(); showToast('Ссылка выделена — скопируйте её'); btn.textContent='Ссылка выделена'; }
    setTimeout(function(){ btn.textContent='Скопировать URL для Claude'; },2000);
  }
  btn.addEventListener('click', function(){
    if(navigator.clipboard && navigator.clipboard.writeText){
      navigator.clipboard.writeText(input.value).then(function(){ done(true); }, function(){ done(fallbackCopy()); });
    } else { done(fallbackCopy()); }
  });
})();
</script>
</body></html>
)HTML";
    return html;
}

}  // namespace

bool httpTokenValid(const std::string& token) {
    if (token.size() < 8 || token.size() > 64) return false;
    for (char c : token) {
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

// ---------------------------------------------------------------- server impl

struct HttpMcpServer::Impl {
    HttpMcpConfig cfg;
    SOCKET listenSock = INVALID_SOCKET;
    int port = 0;
    bool wsa = false;
    std::atomic<bool> stopFlag{false};
    std::atomic<bool> runningFlag{false};
    std::thread acceptThread;

    mutable std::mutex mu;  // guards st and publicUrl
    McpStats st;
    std::string publicUrl;

    std::mutex mcpMu;  // mcpProcessLine() uses globals in mcp.cpp -> serialize calls

    std::mutex clientsMu;
    std::condition_variable clientsCv;
    int activeClients = 0;

    Response route(const HttpRequest& req);
    Response handleMcp(const std::string& body, const std::string& accept);
    void clientThread(SOCKET s);
    void acceptLoop();
    void cleanup();
};

Response HttpMcpServer::Impl::handleMcp(const std::string& body, const std::string& accept) {
    {
        std::lock_guard<std::mutex> lk(mu);
        st.mcpRequests++;
        st.lastCallUnix = nowUnix();
        Json req;
        JsonError je;
        if (parseJson(body, req, je) && req.isObject()) {
            const Json* m = req.get("method");
            if (m && m->isString()) {
                st.lastMethod = m->str;
                if (m->str == "tools/call") {
                    st.toolCalls++;
                    const Json* p = req.get("params");
                    if (p && p->isObject()) {
                        const Json* n = p->get("name");
                        if (n && n->isString()) st.lastTool = n->str;
                    }
                } else if (m->str == "initialize") {
                    st.initRequests++;
                }
            }
        }
    }
    std::string resp;
    {
        std::lock_guard<std::mutex> lk(mcpMu);
        resp = mcpProcessLine(body, cfg.rootDir, nullptr);
    }
    if (resp.empty()) {
        Response r;
        r.code = 202;  // notification / response accepted, no body
        return r;
    }
    std::string acc = toLower(accept);
    bool wantsJson = acc.empty() || acc.find("application/json") != std::string::npos || acc.find("*/*") != std::string::npos;
    if (!wantsJson && acc.find("text/event-stream") != std::string::npos) {
        Response r;
        r.code = 200;
        r.contentType = "text/event-stream";
        r.body = "event: message\ndata: " + resp + "\n\n";
        return r;
    }
    Response r;
    r.code = 200;
    r.contentType = "application/json";
    r.body = std::move(resp);
    return r;
}

Response HttpMcpServer::Impl::route(const HttpRequest& req) {
    const std::string& method = req.method;
    const std::string& target = req.target;

    if (method == "OPTIONS") {
        Response r;
        r.code = 204;
        r.headers.emplace_back("Access-Control-Allow-Methods", "GET, POST, DELETE, OPTIONS");
        r.headers.emplace_back("Access-Control-Allow-Headers", "Content-Type, Accept, Mcp-Session-Id, MCP-Protocol-Version, Authorization, Last-Event-ID");
        r.headers.emplace_back("Access-Control-Max-Age", "86400");
        return r;
    }

    if (target == "/healthz") {
        if (method != "GET") {
            Response r; r.code = 405; r.contentType = "text/plain"; r.body = "method not allowed\n"; r.headers.emplace_back("Allow", "GET, OPTIONS"); return r;
        }
        Response r;
        r.code = 200;
        r.contentType = "text/plain; charset=utf-8";
        r.body = "ok\n";
        return r;
    }

    if (target == "/") {
        if (method != "GET") {
            Response r; r.code = 405; r.contentType = "text/plain"; r.body = "method not allowed\n"; r.headers.emplace_back("Allow", "GET, OPTIONS"); return r;
        }
        Response r;
        r.code = 200;
        r.contentType = "text/html; charset=utf-8";
        r.body = landingHtml();
        r.headers.emplace_back("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'");
        return r;
    }

    const bool isMcp = matchTokenPath(target, cfg.token, "/mcp") || matchTokenPath(target, cfg.token, "/mcp/");
    const bool isHelper = matchTokenPath(target, cfg.token, "/") || matchTokenPath(target, cfg.token, "");

    if (isMcp) {
        if (method == "POST") {
            return handleMcp(req.body, req.headerOr("accept", ""));
        }
        if (method == "GET") {
            // Stateless server: no server-initiated SSE stream on GET.
            Response r;
            r.code = 405;
            r.contentType = "application/json";
            r.body = "{\"error\":\"method not allowed: this server is stateless and does not open an SSE stream on GET; use POST\"}";
            r.headers.emplace_back("Allow", "POST, DELETE, OPTIONS");
            return r;
        }
        if (method == "DELETE") {
            // No session state to terminate: acknowledge like a stateless server.
            Response r;
            r.code = 200;
            r.contentType = "application/json";
            r.body = "{\"ok\":true}";
            return r;
        }
        Response r;
        r.code = 405;
        r.contentType = "application/json";
        r.body = "{\"error\":\"method not allowed\"}";
        r.headers.emplace_back("Allow", "POST, DELETE, OPTIONS");
        return r;
    }

    if (isHelper) {
        if (method != "GET") {
            Response r; r.code = 405; r.contentType = "text/plain"; r.body = "method not allowed\n"; r.headers.emplace_back("Allow", "GET, OPTIONS"); return r;
        }
        std::string pub;
        McpStats snap;
        {
            std::lock_guard<std::mutex> lk(mu);
            st.helperViews++;
            pub = publicUrl;
            snap = st;
        }
        std::string base = pub;
        if (base.empty()) {
            std::string host = req.headerOr("host", "");
            if (!hostLooksValid(host) || host.empty()) host = "127.0.0.1:" + std::to_string(port);
            std::string lh = toLower(host);
            bool local = lh.rfind("127.0.0.1", 0) == 0 || lh.rfind("localhost", 0) == 0 || lh.rfind("[::1]", 0) == 0;
            base = (local ? "http://" : "https://") + host;
        }
        Response r;
        r.code = 200;
        r.contentType = "text/html; charset=utf-8";
        r.body = helperHtml(base + "/" + cfg.token + "/mcp", snap, port);
        r.headers.emplace_back("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'");
        return r;
    }

    Response r;
    r.code = 404;
    r.contentType = "application/json";
    r.body = "{\"error\":\"not found\"}";
    return r;
}

void HttpMcpServer::Impl::clientThread(SOCKET s) {
    Response resp;
    try {
        DWORD rcv = 10000, snd = 30000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&rcv, sizeof(rcv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&snd, sizeof(snd));
        // Small send buffer latency tweak: disable Nagle for snappy small responses.
        BOOL nodelay = TRUE;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&nodelay, sizeof(nodelay));

        Conn c;
        c.s = s;
        HttpRequest req;
        int rc = readRequest(c, req);
        if (rc == 413) {
            resp.code = 413;
            resp.contentType = "application/json";
            resp.body = "{\"error\":\"payload too large\"}";
        } else if (rc != 0) {
            resp.code = 400;
            resp.contentType = "application/json";
            resp.body = "{\"error\":\"bad request\"}";
        } else {
            resp = route(req);
        }
        sendResponse(s, resp);
        shutdown(s, SD_SEND);
    } catch (...) {
    }
    closesocket(s);
    {
        std::lock_guard<std::mutex> lk(clientsMu);
        activeClients--;
    }
    clientsCv.notify_all();
}

void HttpMcpServer::Impl::acceptLoop() {
    while (!stopFlag.load()) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(listenSock, &rfds);
        timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r <= 0) continue;
        SOCKET c = accept(listenSock, nullptr, nullptr);
        if (c == INVALID_SOCKET) {
            if (stopFlag.load()) break;
            Sleep(10);
            continue;
        }
        {
            std::lock_guard<std::mutex> lk(clientsMu);
            if (stopFlag.load()) {
                closesocket(c);
                break;
            }
            activeClients++;
        }
        std::thread(&Impl::clientThread, this, c).detach();
    }
    runningFlag.store(false);
}

void HttpMcpServer::Impl::cleanup() {
    if (listenSock != INVALID_SOCKET) {
        closesocket(listenSock);
        listenSock = INVALID_SOCKET;
    }
    if (wsa) {
        WSACleanup();
        wsa = false;
    }
}

// ---------------------------------------------------------------- public API

HttpMcpServer::HttpMcpServer() : impl_(new Impl()) {}
HttpMcpServer::~HttpMcpServer() {
    stop();
    delete impl_;
    impl_ = nullptr;
}

bool HttpMcpServer::start(const HttpMcpConfig& cfg, std::string& error) {
    if (impl_->runningFlag.load()) { error = "server already running"; return false; }
    if (!httpTokenValid(cfg.token)) { error = "invalid token: use 8..64 characters [A-Za-z0-9_-]"; return false; }

    WSADATA wsa;
    int wr = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (wr != 0) { error = "WSAStartup failed (" + std::to_string(wr) + ")"; return false; }
    impl_->wsa = true;
    impl_->cfg = cfg;
    impl_->stopFlag.store(false);
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        impl_->st = McpStats();
        impl_->st.startedUnix = nowUnix();
        impl_->publicUrl = cfg.publicUrl;
        while (!impl_->publicUrl.empty() && impl_->publicUrl.back() == '/') impl_->publicUrl.pop_back();
    }

    int startPort = cfg.port;
    int tries = (startPort == 0) ? 1 : std::max(1, cfg.portTries);
    std::string lastErr = "bind failed";
    for (int i = 0; i < tries; i++) {
        int tryPort = startPort == 0 ? 0 : startPort + i;
        if (tryPort > 65535) break;
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { lastErr = "socket() failed"; continue; }
        BOOL excl = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&excl, sizeof(excl));
        sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons((u_short)tryPort);
        if (bind(s, (sockaddr*)&addr, sizeof(addr)) != 0) {
            lastErr = "port " + std::to_string(tryPort) + " is busy or unavailable (WSA error " + std::to_string(WSAGetLastError()) + ")";
            closesocket(s);
            continue;
        }
        if (listen(s, 64) != 0) {
            lastErr = "listen() failed (WSA error " + std::to_string(WSAGetLastError()) + ")";
            closesocket(s);
            continue;
        }
        sockaddr_in bound;
        int blen = (int)sizeof(bound);
        std::memset(&bound, 0, sizeof(bound));
        if (getsockname(s, (sockaddr*)&bound, &blen) != 0) {
            lastErr = "getsockname() failed";
            closesocket(s);
            continue;
        }
        impl_->listenSock = s;
        impl_->port = (int)ntohs(bound.sin_port);
        lastErr.clear();
        break;
    }
    if (impl_->listenSock == INVALID_SOCKET) {
        impl_->cleanup();
        error = lastErr;
        return false;
    }
    impl_->runningFlag.store(true);
    impl_->acceptThread = std::thread(&Impl::acceptLoop, impl_);
    return true;
}

void HttpMcpServer::stop() {
    if (!impl_) return;
    impl_->stopFlag.store(true);
    if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
    {
        std::unique_lock<std::mutex> lk(impl_->clientsMu);
        impl_->clientsCv.wait(lk, [&] { return impl_->activeClients == 0; });
    }
    impl_->cleanup();
    impl_->runningFlag.store(false);
}

bool HttpMcpServer::running() const { return impl_ && impl_->runningFlag.load(); }
int HttpMcpServer::port() const { return impl_ ? impl_->port : 0; }
std::string HttpMcpServer::token() const { return impl_ ? impl_->cfg.token : std::string(); }

void HttpMcpServer::setPublicUrl(const std::string& url) {
    if (!impl_) return;
    std::string u = url;
    while (!u.empty() && u.back() == '/') u.pop_back();
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->publicUrl = u;
}

std::string HttpMcpServer::publicUrl() const {
    if (!impl_) return std::string();
    std::lock_guard<std::mutex> lk(impl_->mu);
    return impl_->publicUrl;
}

McpStats HttpMcpServer::stats() const {
    if (!impl_) return McpStats();
    std::lock_guard<std::mutex> lk(impl_->mu);
    return impl_->st;
}

std::string HttpMcpServer::localBaseUrl() const {
    return "http://127.0.0.1:" + std::to_string(port());
}
std::string HttpMcpServer::localMcpUrl() const {
    return localBaseUrl() + "/" + token() + "/mcp";
}
std::string HttpMcpServer::localHelperUrl() const {
    return localBaseUrl() + "/" + token() + "/";
}
std::string HttpMcpServer::publicMcpUrl() const {
    std::string base = publicUrl();
    if (base.empty()) return std::string();
    return base + "/" + token() + "/mcp";
}
std::string HttpMcpServer::publicHelperUrl() const {
    std::string base = publicUrl();
    if (base.empty()) return std::string();
    return base + "/" + token() + "/";
}

}  // namespace sf
