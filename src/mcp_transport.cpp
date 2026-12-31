// MCP Client — transports: Streamable HTTP (WinHTTP, TLS via Schannel) and stdio (child process pipes).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include "mcp_client.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sf {
namespace {

std::wstring toWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string fromWide(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::string winErr(unsigned long code) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, (DWORD)code, 0, (LPWSTR)&buf, 0, nullptr);
    std::string msg;
    if (n && buf) {
        msg = fromWide(std::wstring(buf, n));
        while (!msg.empty() && (unsigned char)msg.back() <= ' ') msg.pop_back();
        LocalFree(buf);
    }
    if (msg.empty()) {
        // WinHTTP error codes (12001..12180) live in winhttp.dll, not in the system message table.
        HMODULE winhttp = GetModuleHandleW(L"winhttp.dll");
        if (!winhttp) winhttp = LoadLibraryExW(L"winhttp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (winhttp) {
            buf = nullptr;
            DWORD m = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS,
                                     winhttp, (DWORD)code, 0, (LPWSTR)&buf, 0, nullptr);
            if (m && buf) {
                msg = fromWide(std::wstring(buf, m));
                while (!msg.empty() && (unsigned char)msg.back() <= ' ') msg.pop_back();
                LocalFree(buf);
            }
        }
    }
    if (msg.empty()) msg = "Windows error";
    return msg + " (" + std::to_string(code) + ")";
}

std::string trimStr(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

// -------------------------------------------------------------------------------- HTTP transport

class HttpTransport : public McpTransport {
public:
    explicit HttpTransport(const McpServerConfig& cfg) : cfg_(cfg) {}
    ~HttpTransport() override { stop(); }
    std::string kind() const override { return "http"; }
    void setProtocolVersion(const std::string& v) override { protocolVersion_ = v; }

    bool start(std::string& err) override {
        stop();
        err.clear();
        std::wstring wurl = toWide(cfg_.url);
        if (wurl.empty()) { err = "empty URL"; return false; }
        URL_COMPONENTS uc;
        std::memset(&uc, 0, sizeof(uc));
        uc.dwStructSize = sizeof(uc);
        wchar_t scheme[32] = {0}, host[512] = {0}, path[4096] = {0}, extra[4096] = {0};
        uc.lpszScheme = scheme; uc.dwSchemeLength = 32;
        uc.lpszHostName = host; uc.dwHostNameLength = 512;
        uc.lpszUrlPath = path; uc.dwUrlPathLength = 4096;
        uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
        if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) {
            err = "invalid URL '" + cfg_.url + "': " + winErr(GetLastError());
            return false;
        }
        secure_ = uc.nScheme == INTERNET_SCHEME_HTTPS;
        host_ = host;
        port_ = uc.nPort ? uc.nPort : (secure_ ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT);
        target_ = path;
        target_ += extra;
        if (target_.empty()) target_ = L"/";
        if (target_[0] != L'/') target_ = L"/" + target_;

        session_ = WinHttpOpen(L"mcp-client/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session_) { err = "WinHttpOpen failed: " + winErr(GetLastError()); return false; }
        WinHttpSetTimeouts(session_, 15000, 15000, 30000, std::max(1, cfg_.timeoutSec) * 1000);
        // Local servers must never go through a system proxy.
        std::wstring lowHost = host_;
        for (auto& c : lowHost) c = (wchar_t)towlower(c);
        if (lowHost == L"localhost" || lowHost == L"127.0.0.1" || lowHost == L"::1") {
            WINHTTP_PROXY_INFO pi;
            std::memset(&pi, 0, sizeof(pi));
            pi.dwAccessType = WINHTTP_ACCESS_TYPE_NO_PROXY;
            WinHttpSetOption(session_, WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
        }
        connect_ = WinHttpConnect(session_, host_.c_str(), (INTERNET_PORT)port_, 0);
        if (!connect_) { err = "WinHttpConnect failed: " + winErr(GetLastError()); stop(); return false; }
        return true;
    }

    void stop() override {
        if (request_) { WinHttpCloseHandle(request_); request_ = nullptr; }
        if (connect_) { WinHttpCloseHandle(connect_); connect_ = nullptr; }
        if (session_) { WinHttpCloseHandle(session_); session_ = nullptr; }
        sessionId_.clear();
    }

    bool exchange(const Json& message, Json& response, std::string& err) override {
        err.clear();
        response = Json();
        if (!session_ || !connect_) { err = "transport is not started"; return false; }
        bool isRequest = message.has("id");
        std::string body = message.dump();
        if (body.empty()) body = "{}";

        std::string headers = "Content-Type: application/json\r\nAccept: application/json, text/event-stream\r\nUser-Agent: mcp-client/1.0\r\n";
        if (!sessionId_.empty()) headers += "Mcp-Session-Id: " + sessionId_ + "\r\n";
        if (!protocolVersion_.empty()) headers += "MCP-Protocol-Version: " + protocolVersion_ + "\r\n";
        for (const auto& h : cfg_.headers) {
            std::string low = lowerAscii(h.first);
            if (low == "content-type" || low == "accept" || low == "user-agent" || low == "mcp-session-id" || low == "mcp-protocol-version") continue;
            headers += h.first + ": " + h.second + "\r\n";
        }
        std::wstring wheaders = toWide(headers);

        HINTERNET req = WinHttpOpenRequest(connect_, L"POST", target_.c_str(), nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, secure_ ? WINHTTP_FLAG_SECURE : 0);
        if (!req) { err = "WinHttpOpenRequest failed: " + winErr(GetLastError()); return false; }
        request_ = req;
        auto closeReq = [&]() {
            if (request_ == req) request_ = nullptr;
            WinHttpCloseHandle(req);
        };
        BOOL ok = WinHttpSendRequest(req, wheaders.c_str(), (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0);
        if (!ok) {
            unsigned long code = GetLastError();
            closeReq();
            err = "WinHttpSendRequest failed: " + winErr(code);
            return false;
        }
        if (!WinHttpReceiveResponse(req, nullptr)) {
            unsigned long code = GetLastError();
            closeReq();
            err = "WinHttpReceiveResponse failed: " + winErr(code);
            return false;
        }
        DWORD status = 0, statusSize = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
        std::string respSession = queryHeader(req, L"Mcp-Session-Id");
        if (!respSession.empty()) sessionId_ = trimStr(respSession);
        std::string ctype = lowerAscii(queryHeader(req, L"Content-Type"));
        std::string respBody;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                unsigned long code = GetLastError();
                closeReq();
                err = "WinHttpQueryDataAvailable failed: " + winErr(code);
                return false;
            }
            if (avail == 0) break;
            if (respBody.size() + avail > (size_t)256 * 1024 * 1024) {
                closeReq();
                err = "response too large (>256 MB)";
                return false;
            }
            std::vector<char> chunk(avail);
            DWORD got = 0;
            if (!WinHttpReadData(req, chunk.data(), avail, &got)) {
                unsigned long code = GetLastError();
                closeReq();
                err = "WinHttpReadData failed: " + winErr(code);
                return false;
            }
            if (got == 0) break;
            respBody.append(chunk.data(), got);
        }
        closeReq();

        if (status < 200 || status >= 300) {
            if (status == 404 || status == 400) sessionId_.clear();
            std::string snip = trimStr(respBody.substr(0, 400));
            err = "HTTP " + std::to_string((unsigned long)status) + (snip.empty() ? "" : ": " + snip);
            return false;
        }
        if (!isRequest) return true;
        if (trimStr(respBody).empty()) { err = "empty response body for request"; return false; }
        int wantId = 0;
        if (const Json* id = message.get("id")) wantId = (int)id->num;
        if (ctype.find("text/event-stream") != std::string::npos) {
            return parseSse(respBody, wantId, response, err);
        }
        Json parsed;
        JsonError je;
        if (!parseJson(respBody, parsed, je)) {
            err = "invalid JSON response: " + je.message + " (line " + std::to_string(je.line) + ")";
            return false;
        }
        if (parsed.isArray()) {
            for (const auto& item : parsed.arr) {
                if (item.isObject() && item.get("id") && (long long)item.get("id")->num == wantId) { response = item; return true; }
            }
            err = "no JSON-RPC response for id " + std::to_string(wantId) + " in batch";
            return false;
        }
        response = parsed;
        return true;
    }

private:
    static std::string queryHeader(HINTERNET req, const wchar_t* name) {
        wchar_t buf[1024];
        std::memset(buf, 0, sizeof(buf));
        DWORD len = (DWORD)(sizeof(buf) / sizeof(buf[0]));
        if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, buf, &len, WINHTTP_NO_HEADER_INDEX)) return "";
        size_t chars = 0;
        while (chars < 1024 && buf[chars]) chars++;
        while (chars > 0 && (buf[chars - 1] == L' ' || buf[chars - 1] == L'\r' || buf[chars - 1] == L'\n')) chars--;
        return fromWide(std::wstring(buf, chars));
    }

    static bool parseSse(const std::string& body, int wantId, Json& response, std::string& err) {
        std::string data;
        std::string lastParseErr;
        bool found = false;
        auto dispatch = [&]() {
            if (found || data.empty()) { data.clear(); return; }
            Json parsed;
            JsonError je;
            if (!parseJson(data, parsed, je)) {
                lastParseErr = je.message;
                data.clear();
                return;
            }
            data.clear();
            auto check = [&](const Json& item) -> bool {
                if (!item.isObject()) return false;
                if (!item.has("id") || !item.get("id")->isNumber()) return false;
                if ((long long)item.get("id")->num != wantId) return false;
                response = item;
                found = true;
                return true;
            };
            if (parsed.isArray()) { for (const auto& item : parsed.arr) if (check(item)) break; }
            else check(parsed);
        };
        size_t pos = 0;
        while (pos <= body.size()) {
            size_t nl = body.find('\n', pos);
            std::string line = nl == std::string::npos ? body.substr(pos) : body.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) {
                dispatch();
                if (found) break;
            } else if (line.rfind("data:", 0) == 0) {
                std::string v = line.substr(5);
                if (!v.empty() && v[0] == ' ') v.erase(0, 1);
                if (!data.empty()) data += "\n";
                data += v;
            }
            // event:, id:, retry: and comment lines (:) are ignored
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
        dispatch();
        if (found) return true;
        err = "no JSON-RPC response for id " + std::to_string(wantId) + " in SSE stream" +
              (lastParseErr.empty() ? "" : " (" + lastParseErr + ")");
        return false;
    }

    McpServerConfig cfg_;
    HINTERNET session_ = nullptr;
    HINTERNET connect_ = nullptr;
    HINTERNET request_ = nullptr;
    std::wstring host_;
    std::wstring target_;
    INTERNET_PORT port_ = 0;
    bool secure_ = false;
    std::string sessionId_;
    std::string protocolVersion_;
};

// -------------------------------------------------------------------------------- stdio transport

std::wstring quoteWinArg(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring out = L"\"";
    size_t i = 0;
    while (i < a.size()) {
        size_t bs = 0;
        while (i < a.size() && a[i] == L'\\') { bs++; i++; }
        if (i == a.size()) {
            out.append(bs * 2, L'\\');
            break;
        }
        if (a[i] == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out += L'"';
            i++;
        } else {
            out.append(bs, L'\\');
            out += a[i++];
        }
    }
    out += L'"';
    return out;
}

std::wstring buildEnvBlock(const std::vector<std::pair<std::string, std::string>>& overrides) {
    struct CI {
        bool operator()(const std::wstring& a, const std::wstring& b) const {
            return CompareStringOrdinal(a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), TRUE) == CSTR_LESS_THAN;
        }
    };
    std::map<std::wstring, std::wstring, CI> vars;
    LPWCH env = GetEnvironmentStringsW();
    if (env) {
        for (LPWCH p = env; *p;) {
            std::wstring entry(p);
            p += entry.size() + 1;
            if (entry.empty() || entry[0] == L'=') continue;
            size_t eq = entry.find(L'=');
            if (eq == std::wstring::npos) continue;
            vars[entry.substr(0, eq)] = entry.substr(eq + 1);
        }
        FreeEnvironmentStringsW(env);
    }
    for (const auto& kv : overrides) vars[toWide(kv.first)] = toWide(kv.second);
    std::wstring block;
    for (const auto& kv : vars) {
        block += kv.first;
        block += L'=';
        block += kv.second;
        block += L'\0';
    }
    block += L'\0';
    return block;
}

class StdioTransport : public McpTransport {
public:
    explicit StdioTransport(const McpServerConfig& cfg) : cfg_(cfg) {}
    ~StdioTransport() override { stop(); }
    std::string kind() const override { return "stdio"; }

    bool start(std::string& err) override {
        stop();
        err.clear();
        if (cfg_.command.empty() || cfg_.command[0].empty()) { err = "empty command"; return false; }
        std::wstring cmdLine;
        for (size_t i = 0; i < cfg_.command.size(); i++) {
            if (i) cmdLine += L' ';
            cmdLine += quoteWinArg(toWide(cfg_.command[i]));
        }
        SECURITY_ATTRIBUTES sa;
        std::memset(&sa, 0, sizeof(sa));
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE inR = nullptr, inW = nullptr, outR = nullptr, outW = nullptr, errR = nullptr, errW = nullptr;
        if (!CreatePipe(&inR, &inW, &sa, 0)) { err = "CreatePipe(stdin) failed: " + winErr(GetLastError()); return false; }
        if (!CreatePipe(&outR, &outW, &sa, 0)) { err = "CreatePipe(stdout) failed: " + winErr(GetLastError()); CloseHandle(inR); CloseHandle(inW); return false; }
        if (!CreatePipe(&errR, &errW, &sa, 0)) { err = "CreatePipe(stderr) failed: " + winErr(GetLastError()); CloseHandle(inR); CloseHandle(inW); CloseHandle(outR); CloseHandle(outW); return false; }
        SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(errR, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si;
        std::memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = inR;
        si.hStdOutput = outW;
        si.hStdError = errW;

        std::wstring cwdW = toWide(cfg_.cwd);
        std::wstring envBlock;
        LPVOID envPtr = nullptr;
        if (!cfg_.env.empty()) { envBlock = buildEnvBlock(cfg_.env); envPtr = (LPVOID)envBlock.data(); }

        std::vector<wchar_t> cmd(cmdLine.begin(), cmdLine.end());
        cmd.push_back(L'\0');
        PROCESS_INFORMATION pi;
        std::memset(&pi, 0, sizeof(pi));
        BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                 envPtr, cwdW.empty() ? nullptr : cwdW.c_str(), &si, &pi);
        DWORD createErr = ok ? 0 : GetLastError();
        CloseHandle(inR);
        CloseHandle(outW);
        CloseHandle(errW);
        if (!ok) {
            CloseHandle(inW); CloseHandle(outR); CloseHandle(errR);
            err = "cannot start '" + cfg_.command[0] + "': " + winErr(createErr);
            return false;
        }
        hStdin_ = inW;
        hStdout_ = outR;
        hStderr_ = errR;
        pi_ = pi;
        job_ = CreateJobObjectW(nullptr, nullptr);
        if (job_) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
            std::memset(&li, 0, sizeof(li));
            li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &li, sizeof(li));
            AssignProcessToJobObject(job_, pi.hProcess);
        }
        stderr_.clear();
        stderrThread_ = std::thread([this]() {
            char buf[1024];
            DWORD n = 0;
            while (hStderr_ && ReadFile(hStderr_, buf, sizeof(buf), &n, nullptr) && n > 0) {
                std::lock_guard<std::mutex> lk(stderrMu_);
                if (stderr_.size() < 8192) stderr_.append(buf, n);
            }
        });
        return true;
    }

    void stop() override {
        if (hStdin_) { CloseHandle(hStdin_); hStdin_ = nullptr; }
        if (pi_.hProcess) {
            if (WaitForSingleObject(pi_.hProcess, 250) != WAIT_OBJECT_0) TerminateProcess(pi_.hProcess, 1);
            CloseHandle(pi_.hThread);
            CloseHandle(pi_.hProcess);
            pi_.hProcess = nullptr;
            pi_.hThread = nullptr;
        }
        if (hStderr_) {
            // The child has exited; the drain thread will see EOF soon.
            if (stderrThread_.joinable()) stderrThread_.join();
            CloseHandle(hStderr_);
            hStderr_ = nullptr;
        } else if (stderrThread_.joinable()) {
            stderrThread_.join();
        }
        if (hStdout_) { CloseHandle(hStdout_); hStdout_ = nullptr; }
        if (job_) { CloseHandle(job_); job_ = nullptr; }
        buffer_.clear();
        stderr_.clear();
    }

    bool exchange(const Json& message, Json& response, std::string& err) override {
        err.clear();
        response = Json();
        if (!hStdin_ || !hStdout_) { err = "stdio transport is not started"; return false; }
        bool isRequest = message.has("id");
        std::string line = message.dump();
        line += "\n";
        if (!writeAll(line, err)) return false;
        if (!isRequest) return true;

        int wantId = 0;
        if (const Json* id = message.get("id")) wantId = (int)id->num;
        unsigned long long deadline = GetTickCount64() + (unsigned long long)std::max(1, cfg_.timeoutSec) * 1000ull;
        std::string strayLog;
        for (;;) {
            std::string ln;
            if (takeLine(ln)) {
                if (ln.empty()) continue;
                Json parsed;
                JsonError je;
                if (!parseJson(ln, parsed, je)) {
                    if (strayLog.size() < 1024) { strayLog += ln.substr(0, 200); strayLog += "\n"; }
                    continue;
                }
                if (!parsed.isObject()) continue;
                bool hasMethod = parsed.has("method");
                if (hasMethod) {
                    // Server-to-client request (sampling/roots/etc.): answer method-not-found, notifications are ignored.
                    if (parsed.has("id")) {
                        Json reply = Json::object();
                        reply.set("jsonrpc", "2.0");
                        reply.set("id", *parsed.get("id"));
                        Json e = Json::object();
                        e.set("code", -32601);
                        e.set("message", "Method not supported by mcp-client");
                        reply.set("error", e);
                        std::string ignored;
                        writeAll(reply.dump() + "\n", ignored);
                    }
                    continue;
                }
                if (parsed.has("id") && parsed.get("id")->isNumber() && (long long)parsed.get("id")->num == wantId) {
                    response = parsed;
                    return true;
                }
                continue;  // stale response or notification from server
            }
            if (GetTickCount64() >= deadline) {
                err = "timeout after " + std::to_string(cfg_.timeoutSec) + "s waiting for server response";
                std::string se = stderrText();
                if (!se.empty()) err += "; stderr: " + se.substr(0, 300);
                return false;
            }
            DWORD avail = 0;
            if (!PeekNamedPipe(hStdout_, nullptr, 0, nullptr, &avail, nullptr)) {
                DWORD e = GetLastError();
                DWORD code = 0;
                GetExitCodeProcess(pi_.hProcess, &code);
                err = "server closed stdout (" + winErr(e) + "), exit code " + std::to_string((unsigned long)code);
                std::string se = stderrText();
                if (!se.empty()) err += ": " + se.substr(0, 300);
                return false;
            }
            if (avail > 0) {
                char buf[4096];
                DWORD got = 0;
                if (!ReadFile(hStdout_, buf, sizeof(buf), &got, nullptr)) {
                    DWORD code = 0;
                    GetExitCodeProcess(pi_.hProcess, &code);
                    err = "cannot read server stdout, exit code " + std::to_string((unsigned long)code);
                    std::string se = stderrText();
                    if (!se.empty()) err += ": " + se.substr(0, 300);
                    return false;
                }
                if (got == 0) continue;
                buffer_.append(buf, got);
                if (buffer_.size() > (size_t)64 * 1024 * 1024) { err = "server output line too large"; return false; }
            } else {
                DWORD code = 0;
                if (GetExitCodeProcess(pi_.hProcess, &code) && code != STILL_ACTIVE) {
                    // Drain anything remaining before reporting the exit.
                    DWORD rem = 0;
                    if (PeekNamedPipe(hStdout_, nullptr, 0, nullptr, &rem, nullptr) && rem > 0) continue;
                    err = "server exited with code " + std::to_string((unsigned long)code) + " before responding";
                    std::string se = stderrText();
                    if (!se.empty()) err += ": " + se.substr(0, 300);
                    return false;
                }
                Sleep(5);
            }
        }
    }

private:
    bool writeAll(const std::string& data, std::string& err) {
        size_t off = 0;
        while (off < data.size()) {
            DWORD n = 0;
            DWORD chunk = (DWORD)std::min<size_t>(data.size() - off, 1u << 20);
            if (!WriteFile(hStdin_, data.data() + off, chunk, &n, nullptr) || n == 0) {
                err = "cannot write to server stdin: " + winErr(GetLastError());
                std::string se = stderrText();
                if (!se.empty()) err += "; stderr: " + se.substr(0, 200);
                return false;
            }
            off += n;
        }
        return true;
    }

    bool takeLine(std::string& line) {
        size_t nl = buffer_.find('\n');
        if (nl == std::string::npos) return false;
        line = buffer_.substr(0, nl);
        buffer_.erase(0, nl + 1);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    }

    std::string stderrText() {
        std::lock_guard<std::mutex> lk(stderrMu_);
        return trimStr(stderr_);
    }

    McpServerConfig cfg_;
    HANDLE hStdin_ = nullptr, hStdout_ = nullptr, hStderr_ = nullptr, job_ = nullptr;
    PROCESS_INFORMATION pi_{};
    std::thread stderrThread_;
    std::mutex stderrMu_;
    std::string stderr_;
    std::string buffer_;
};

}  // namespace

std::unique_ptr<McpTransport> createHttpTransport(const McpServerConfig& cfg) {
    return std::unique_ptr<McpTransport>(new HttpTransport(cfg));
}

std::unique_ptr<McpTransport> createStdioTransport(const McpServerConfig& cfg) {
    return std::unique_ptr<McpTransport>(new StdioTransport(cfg));
}

}  // namespace sf
