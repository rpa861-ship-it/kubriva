// SceneForge — installer / updater (sceneforge-setup.exe).
// Copies all SceneForge programs, examples, schema, docs, GUI settings and MCP configs into a folder
// chosen by the user. Two modes in the GUI: fresh install OR "engine already exists" (pick the folder with
// SceneForge files and refresh/repair it, keeping works, settings and foreign files).
// The "Обновление" button checks GitHub Releases (SF_UPDATE_REPO in version.hpp), downloads the new
// sceneforge-setup.exe, verifies its SHA-256 digest (when GitHub provides it) and runs it silently into
// the chosen folder. Only Win32 APIs are used (WinHTTP for HTTPS); no external dependencies.
// Payload (exes, examples, schema, README.md, AGENTS.md) is embedded as RCDATA resources by build.ps1;
// when resources are missing (dev build without windres) the files are taken next to the installer.
//
// Silent CLI:  sceneforge-setup --dir <folder> [--works <folder>] --silent [--json] [--run]
//              sceneforge-setup --existing <folder> [--works <folder>] --silent [--json]
//              sceneforge-setup --check-update [--json] [--update-url <url>]
//              sceneforge-setup --update [--dir <folder> | --existing <folder>] [--works <folder>] [--json]
// GUI (no CLI action): a Win32 window with mode radios, folder pickers, options, log, progress,
// "Установить" / "Обновить файлы", "Обновление" (GitHub) and "Открыть папку".
#include "json.hpp"
#include "mcp_config.hpp"
#include "version.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#endif

namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------- payload (embedded resources)

struct PayloadItem {
    int resId;
    const char* rel;  // path relative to the install folder (backslash-separated)
};

const PayloadItem kPayload[] = {
    {201, "sceneforge.exe"},
    {202, "sceneforge-mcp.exe"},
    {203, "sceneforge-gui.exe"},
    {204, "sceneforge-connect.exe"},
    {205, "mcp-client.exe"},
    {210, "examples\\basic.json"},
    {211, "examples\\animation.json"},
    {212, "examples\\mcp_servers.json"},
    {213, "examples\\pistol.json"},
    {214, "examples\\product.json"},
    {215, "examples\\robot.json"},
    {216, "examples\\showcase.json"},
    {220, "schema\\scene.schema.json"},
    {230, "README.md"},
    {231, "AGENTS.md"},
};

// ---------------------------------------------------------------- small helpers

std::string trimStr(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool endsWithNoCase(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    return lowerAscii(s.substr(s.size() - suffix.size())) == lowerAscii(suffix);
}

bool readBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamoff sz = f.tellg();
    if (sz < 0) return false;
    out.resize((size_t)sz);
    f.seekg(0, std::ios::beg);
    if (sz > 0 && !f.read((char*)out.data(), (std::streamsize)sz)) return false;
    return true;
}

bool readText(const std::string& path, std::string& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamoff sz = f.tellg();
    if (sz < 0) return false;
    out.resize((size_t)sz);
    f.seekg(0, std::ios::beg);
    if (sz > 0 && !f.read(&out[0], (std::streamsize)sz)) return false;
    return true;
}

bool writeText(const std::string& path, const std::string& data) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), (std::streamsize)data.size());
    return (bool)f;
}

bool writeBytes(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (!data.empty()) f.write((const char*)data.data(), (std::streamsize)data.size());
    return (bool)f;
}

bool writeIfChanged(const std::string& path, const std::string& content) {
    std::string old;
    if (readText(path, old) && old == content) return true;
    return writeText(path, content);
}

fs::path exeDir() {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buf[4096];
    DWORD n = GetModuleFileNameW(nullptr, buf, 4095);
    if (n > 0 && n < 4095) { buf[n] = 0; return fs::path(buf).parent_path(); }
#endif
    return fs::current_path(ec);
}

std::string absolutePath(const std::string& p) {
    std::error_code ec;
    fs::path fp = fs::u8path(p);
    if (!fp.is_absolute()) fp = fs::absolute(fp, ec);
    return fp.lexically_normal().u8string();
}

bool samePath(const std::string& a, const std::string& b) {
    return lowerAscii(fs::u8path(a).lexically_normal().u8string()) == lowerAscii(fs::u8path(b).lexically_normal().u8string());
}

bool writableDir(const std::string& dir) {
    std::error_code ec;
    fs::path p = fs::u8path(dir) / fs::u8path(".sfsetup_probe.tmp");
    {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.put('x');
        if (!f) return false;
    }
    fs::remove(p, ec);
    return true;
}

bool loadPayload(const PayloadItem& it, std::vector<uint8_t>& out) {
    out.clear();
#ifdef _WIN32
    HRSRC h = FindResourceW(nullptr, MAKEINTRESOURCEW(it.resId), MAKEINTRESOURCEW(10));  // RT_RCDATA
    if (h) {
        DWORD sz = SizeofResource(nullptr, h);
        HGLOBAL g = LoadResource(nullptr, h);
        const void* p = g ? LockResource(g) : nullptr;
        if (p && sz > 0) {
            out.assign((const uint8_t*)p, (const uint8_t*)p + sz);
            return true;
        }
    }
#endif
    // Fallback for dev builds without embedded resources: next to the installer (build\*.exe)
    // or next to its parent folder (project root: examples\, schema\, README.md, AGENTS.md).
    std::string rel = it.rel;
    for (char& c : rel) if (c == '\\') c = '/';
    fs::path ed = exeDir();
    fs::path rp = fs::u8path(rel);
    const fs::path cands[3] = {ed / rp, ed.parent_path() / rp, ed / rp.filename()};
    for (const auto& c : cands) {
        if (readBytes(c.u8string(), out) && !out.empty()) return true;
        out.clear();
    }
    return false;
}

// ---------------------------------------------------------------- UTF-8 <-> UTF-16, Win32 mutex

std::wstring widenUtf8(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string narrowUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::string envUtf8(const char* name) {
#ifdef _WIN32
    std::wstring wn = widenUtf8(name);
    DWORD n = GetEnvironmentVariableW(wn.c_str(), nullptr, 0);
    if (n == 0) return std::string();
    std::wstring buf(n, L'\0');
    DWORD got = GetEnvironmentVariableW(wn.c_str(), &buf[0], n);
    if (got == 0) return std::string();
    buf.resize(got);
    return narrowUtf8(buf);
#else
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
#endif
}

std::string selfExePathUtf8() {
#ifdef _WIN32
    wchar_t buf[4096];
    DWORD n = GetModuleFileNameW(nullptr, buf, 4095);
    if (n > 0 && n < 4095) { buf[n] = 0; return narrowUtf8(std::wstring(buf, (size_t)n)); }
#endif
    return std::string();
}

std::string joinVec(const std::vector<std::string>& v, const std::string& sep) {
    std::string o;
    for (size_t i = 0; i < v.size(); i++) { if (i) o += sep; o += v[i]; }
    return o;
}

// Small Win32 mutex wrapper usable with std::lock_guard (no extra threading libraries needed).
class CritSec {
public:
    CritSec() { InitializeCriticalSection(&cs_); }
    ~CritSec() { DeleteCriticalSection(&cs_); }
    CritSec(const CritSec&) = delete;
    CritSec& operator=(const CritSec&) = delete;
    void lock() { EnterCriticalSection(&cs_); }
    void unlock() { LeaveCriticalSection(&cs_); }
private:
    CRITICAL_SECTION cs_;
};

// ---------------------------------------------------------------- engine detection / versions

const char* const kEngineExeNames[] = {
    "sceneforge.exe", "sceneforge-gui.exe", "sceneforge-mcp.exe", "sceneforge-connect.exe", "mcp-client.exe",
};

// Returns the names of SceneForge programs present in 'dir' (empty = no engine found there).
std::vector<std::string> detectEngineFiles(const std::string& dir) {
    std::vector<std::string> found;
    std::string d = trimStr(dir);
    if (d.empty()) return found;
    std::error_code ec;
    fs::path dp = fs::u8path(d);
    if (!fs::is_directory(dp, ec)) return found;
    for (const char* n : kEngineExeNames) {
        std::error_code e2;
        if (fs::is_regular_file(dp / n, e2)) found.push_back(n);
    }
    return found;
}

// "v1.2.0" -> "1.2.0", "release-1.2" -> "1.2" (first numeric dotted sequence found in the tag).
std::string versionFromTag(const std::string& tag) {
    size_t i = 0;
    while (i < tag.size() && (tag[i] < '0' || tag[i] > '9')) i++;
    std::string out;
    while (i < tag.size() && ((tag[i] >= '0' && tag[i] <= '9') || tag[i] == '.')) { out += tag[i]; i++; }
    while (!out.empty() && out.back() == '.') out.pop_back();
    return out;
}

std::vector<int> versionParts(const std::string& v) {
    std::vector<int> parts;
    int cur = 0;
    bool have = false;
    for (char c : v) {
        if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); have = true; }
        else if (c == '.') { parts.push_back(have ? cur : 0); cur = 0; have = false; }
        else break;
    }
    if (have) parts.push_back(cur);
    return parts;
}

// -1 if a < b, 0 if equal (missing parts count as 0), 1 if a > b.
int compareVersions(const std::string& a, const std::string& b) {
    std::vector<int> pa = versionParts(a), pb = versionParts(b);
    size_t n = std::max(pa.size(), pb.size());
    for (size_t i = 0; i < n; i++) {
        int x = i < pa.size() ? pa[i] : 0;
        int y = i < pb.size() ? pb[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

// ---------------------------------------------------------------- updates (GitHub Releases)

std::string resolveUrl(const std::string& base, const std::string& refIn) {
    std::string r = trimStr(refIn);
    if (r.size() >= 7 && lowerAscii(r.substr(0, 7)) == "http://") return r;
    if (r.size() >= 8 && lowerAscii(r.substr(0, 8)) == "https://") return r;
    size_t schemeEnd = base.find("://");
    if (schemeEnd == std::string::npos) return r;
    std::string scheme = base.substr(0, schemeEnd);
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = base.find('/', hostStart);
    std::string origin = pathStart == std::string::npos ? base : base.substr(0, pathStart);
    if (r.size() >= 2 && r[0] == '/' && r[1] == '/') return scheme + ":" + r;
    if (!r.empty() && r[0] == '/') return origin + r;
    if (r.empty()) return base;
    std::string dir = pathStart == std::string::npos ? origin + "/" : base.substr(0, base.rfind('/') + 1);
    return dir + r;
}

std::string updateUrlFor(const std::string& overrideUrl, const std::string& overrideRepo) {
    std::string u = trimStr(overrideUrl);
    if (!u.empty()) return u;
    u = trimStr(envUtf8("SCENEFORGE_UPDATE_URL"));
    if (!u.empty()) return u;
    std::string repo = trimStr(overrideRepo);
    if (repo.empty()) repo = trimStr(envUtf8("SCENEFORGE_UPDATE_REPO"));
    if (repo.empty()) repo = SF_UPDATE_REPO;
    return "https://api.github.com/repos/" + repo + "/releases/latest";
}

struct UpdateAsset {
    std::string name;
    std::string url;
    std::string digest;  // e.g. "sha256:<hex>" (GitHub release asset digest), may be empty
    size_t size = 0;
};

struct UpdateInfo {
    bool ok = false;
    std::string error;
    std::string currentVersion = SF_VERSION;
    std::string latestVersion;  // normalized tag, e.g. "1.2.0"
    std::string tag;
    std::string name;
    std::string notes;
    std::string pageUrl;
    bool updateAvailable = false;
    UpdateAsset asset;
};

std::string winErrText(DWORD code) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "код WinHTTP %lu", (unsigned long)code);
    return buf;
}

// Minimal SHA-256 (FIPS 180-4) — used to verify the downloaded update against the release asset digest.
std::string sha256Hex(const uint8_t* data, size_t len) {
    static const uint32_t K[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
    };
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    auto process = [&](const uint8_t* block) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
                   ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    };
    size_t pos = 0;
    while (pos + 64 <= len) { process(data + pos); pos += 64; }
    uint8_t tail[128];
    std::memset(tail, 0, sizeof(tail));
    size_t rem = len - pos;
    if (rem) std::memcpy(tail, data + pos, rem);
    tail[rem] = 0x80;
    size_t padLen = rem < 56 ? 64 : 128;
    uint64_t bits = (uint64_t)len * 8;
    for (int i = 0; i < 8; i++) tail[padLen - 1 - (size_t)i] = (uint8_t)(bits >> (8 * i));
    process(tail);
    if (padLen == 128) process(tail + 64);
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (int i = 0; i < 8; i++) {
        for (int j = 3; j >= 0; j--) {
            uint8_t byte = (uint8_t)(h[i] >> (8 * j));
            out += hex[byte >> 4];
            out += hex[byte & 15];
        }
    }
    return out;
}

std::wstring queryHeaderW(HINTERNET req, const wchar_t* name) {
    DWORD len = 0;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, WINHTTP_NO_OUTPUT_BUFFER, &len, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || len == 0) return std::wstring();
    std::wstring buf(len / sizeof(wchar_t) + 1, L'\0');
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, &buf[0], &len, WINHTTP_NO_HEADER_INDEX)) return std::wstring();
    buf.resize(len / sizeof(wchar_t));
    while (!buf.empty() && (buf.back() == L'\0' || buf.back() == L' ')) buf.pop_back();
    return buf;
}

// HTTPS/HTTP GET via WinHTTP (follows up to 5 redirects, no system proxy for localhost).
bool httpGet(const std::string& urlIn, const std::string& accept, std::vector<uint8_t>& out, int& statusOut,
             std::string& err, size_t maxBytes = 4u * 1024 * 1024,
             const std::function<void(size_t, size_t)>& progress = nullptr) {
    out.clear();
    statusOut = 0;
    err.clear();
    std::string url = urlIn;
    for (int hop = 0; hop < 6; hop++) {
        std::wstring wurl = widenUtf8(url);
        if (wurl.empty()) { err = "пустой URL"; return false; }
        URL_COMPONENTS uc;
        std::memset(&uc, 0, sizeof(uc));
        uc.dwStructSize = sizeof(uc);
        wchar_t scheme[32] = {0}, host[512] = {0}, path[4096] = {0}, extra[4096] = {0};
        uc.lpszScheme = scheme; uc.dwSchemeLength = 32;
        uc.lpszHostName = host; uc.dwHostNameLength = 512;
        uc.lpszUrlPath = path; uc.dwUrlPathLength = 4096;
        uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
        if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) {
            err = "некорректный URL '" + url + "'";
            return false;
        }
        bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
        if (!secure && uc.nScheme != INTERNET_SCHEME_HTTP) { err = "поддерживаются только http/https URL"; return false; }
        std::wstring wpath = path;
        wpath += extra;
        if (wpath.empty()) wpath = L"/";
        if (wpath[0] != L'/') wpath = L"/" + wpath;
        std::wstring hostName = host;
        std::wstring lowHost = hostName;
        for (auto& c : lowHost) c = (wchar_t)towlower(c);

        HINTERNET session = WinHttpOpen(L"SceneForgeSetup/" SF_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) { err = "WinHttpOpen: " + winErrText(GetLastError()); return false; }
        WinHttpSetTimeouts(session, 15000, 15000, 30000, 120000);
        if (lowHost == L"localhost" || lowHost == L"127.0.0.1" || lowHost == L"::1") {
            WINHTTP_PROXY_INFO pi;
            std::memset(&pi, 0, sizeof(pi));
            pi.dwAccessType = WINHTTP_ACCESS_TYPE_NO_PROXY;
            WinHttpSetOption(session, WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
        }
        HINTERNET connect = WinHttpConnect(session, hostName.c_str(), uc.nPort, 0);
        HINTERNET req = nullptr;
        if (connect) {
            req = WinHttpOpenRequest(connect, L"GET", wpath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
        }
        auto cleanup = [&]() {
            if (req) WinHttpCloseHandle(req);
            if (connect) WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            req = nullptr;
            connect = nullptr;
        };
        if (!connect || !req) { err = "WinHttpConnect/OpenRequest: " + winErrText(GetLastError()); cleanup(); return false; }

        std::string headers = "Accept: " + accept + "\r\nUser-Agent: SceneForgeSetup/" SF_VERSION "\r\n";
        std::wstring wheaders = widenUtf8(headers);
        if (!WinHttpSendRequest(req, wheaders.c_str(), (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(req, nullptr)) {
            err = "сетевая ошибка: " + winErrText(GetLastError());
            cleanup();
            return false;
        }
        DWORD status = 0, statusSize = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
        statusOut = (int)status;
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            std::wstring loc = queryHeaderW(req, L"Location");
            cleanup();
            std::string locUtf8 = narrowUtf8(loc);
            if (locUtf8.empty()) { err = "редирект без заголовка Location"; return false; }
            url = resolveUrl(url, locUtf8);
            continue;
        }
        size_t total = 0;
        DWORD clen = 0, clenSize = sizeof(clen);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &clen, &clenSize, WINHTTP_NO_HEADER_INDEX)) total = clen;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                err = "WinHttpQueryDataAvailable: " + winErrText(GetLastError());
                cleanup();
                return false;
            }
            if (avail == 0) break;
            if (out.size() + avail > maxBytes) {
                err = "ответ слишком большой (> " + std::to_string(maxBytes / (1024 * 1024)) + " МБ)";
                cleanup();
                return false;
            }
            size_t old = out.size();
            out.resize(old + avail);
            DWORD got = 0;
            if (!WinHttpReadData(req, out.data() + old, avail, &got)) {
                err = "WinHttpReadData: " + winErrText(GetLastError());
                cleanup();
                return false;
            }
            out.resize(old + got);
            if (got == 0) break;
            if (progress) progress(out.size(), total);
        }
        cleanup();
        if (status != 200) {
            std::string snip = trimStr(std::string((const char*)out.data(), out.size()).substr(0, 300));
            err = "HTTP " + std::to_string((unsigned long)status) + (snip.empty() ? "" : ": " + snip);
            return false;
        }
        return true;
    }
    err = "слишком много перенаправлений";
    return false;
}

// Asks the update URL (GitHub "releases/latest" by default) for the latest release and compares it with SF_VERSION.
UpdateInfo checkForUpdate(const std::string& overrideUrl, const std::string& overrideRepo = std::string()) {
    UpdateInfo info;
    std::string url = updateUrlFor(overrideUrl, overrideRepo);
    std::vector<uint8_t> body;
    int status = 0;
    std::string err;
    if (!httpGet(url, "application/vnd.github+json, application/json", body, status, err, 4u * 1024 * 1024)) {
        info.error = "не удалось проверить обновления (" + err + ")";
        return info;
    }
    std::string text((const char*)body.data(), body.size());
    sf::Json j;
    sf::JsonError je;
    if (!sf::parseJson(text, j, je) || !j.isObject()) {
        info.error = "ответ сервера обновлений — не JSON";
        return info;
    }
    auto strOf = [&](const char* k) -> std::string {
        const sf::Json* v = j.get(k);
        return v && v->isString() ? v->str : std::string();
    };
    info.tag = strOf("tag_name");
    info.name = strOf("name");
    info.notes = strOf("body");
    info.pageUrl = strOf("html_url");
    if (info.tag.empty()) info.tag = info.name;
    info.latestVersion = versionFromTag(info.tag);
    if (info.latestVersion.empty()) {
        info.error = "в ответе GitHub нет версии релиза (tag_name)";
        return info;
    }
    if (const sf::Json* assets = j.get("assets"); assets && assets->isArray()) {
        const sf::Json* pick = nullptr;
        for (const sf::Json& a : assets->arr) {
            if (!a.isObject()) continue;
            const sf::Json* n = a.get("name");
            if (n && n->isString() && lowerAscii(n->str) == "sceneforge-setup.exe") { pick = &a; break; }
        }
        if (!pick) {
            for (const sf::Json& a : assets->arr) {
                if (!a.isObject()) continue;
                const sf::Json* n = a.get("name");
                if (n && n->isString() && endsWithNoCase(n->str, ".exe") && lowerAscii(n->str).find("setup") != std::string::npos) {
                    pick = &a;
                    break;
                }
            }
        }
        if (pick) {
            if (const sf::Json* n = pick->get("name")) if (n->isString()) info.asset.name = n->str;
            if (const sf::Json* u = pick->get("browser_download_url")) if (u->isString()) info.asset.url = u->str;
            if (const sf::Json* sz = pick->get("size")) if (sz->isNumber() && sz->num > 0) info.asset.size = (size_t)sz->num;
            if (const sf::Json* dg = pick->get("digest")) if (dg->isString()) info.asset.digest = dg->str;
        }
    }
    info.updateAvailable = compareVersions(info.latestVersion, SF_VERSION) > 0;
    info.ok = true;
    return info;
}

bool downloadUpdate(const UpdateInfo& info, const std::string& overrideUrl, const std::string& overrideRepo,
                    std::vector<uint8_t>& bytes, std::string& err,
                    const std::function<void(size_t, size_t)>& progress = nullptr) {
    err.clear();
    bytes.clear();
    if (info.asset.url.empty()) {
        err = "в релизе " + info.latestVersion + " нет файла sceneforge-setup.exe";
        return false;
    }
    std::string url = resolveUrl(updateUrlFor(overrideUrl, overrideRepo), info.asset.url);
    int status = 0;
    if (!httpGet(url, "application/octet-stream, application/vnd.github+json, */*", bytes, status, err,
                 128u * 1024 * 1024, progress)) {
        err = "не удалось скачать обновление (" + err + ")";
        bytes.clear();
        return false;
    }
    if (bytes.size() < 2 || bytes[0] != 'M' || bytes[1] != 'Z') {
        err = "скачанный файл не похож на программу (нет сигнатуры MZ)";
        bytes.clear();
        return false;
    }
    if (info.asset.size > 0 && bytes.size() != info.asset.size) {
        err = "размер скачанного файла (" + std::to_string(bytes.size()) + " байт) не совпадает с указанным в релизе (" +
              std::to_string(info.asset.size) + " байт)";
        bytes.clear();
        return false;
    }
    std::string digest = trimStr(info.asset.digest);
    if (digest.size() > 7 && lowerAscii(digest.substr(0, 7)) == "sha256:") {
        std::string want = lowerAscii(trimStr(digest.substr(7)));
        std::string got = sha256Hex(bytes.data(), bytes.size());
        if (want != got) {
            err = "контрольная сумма обновления не совпадает (ожидалось " + want.substr(0, 16) + "…, получено " +
                  got.substr(0, 16) + "…)";
            bytes.clear();
            return false;
        }
    }
    return true;
}

// Runs the freshly downloaded installer silently into 'target' (captures its JSON report via a temp file).
bool runChildSetup(const std::string& exePath, const std::string& target, const std::string& works,
                   sf::Json& reportOut, std::string& err) {
    reportOut = sf::Json();
    err.clear();
    wchar_t tmpDir[MAX_PATH + 1];
    DWORD tn = GetTempPathW(MAX_PATH, tmpDir);
    std::wstring tmpBase = tn ? std::wstring(tmpDir) : L".";
    std::wstring reportPath = tmpBase + L"sceneforge-update-report-" + std::to_wstring((unsigned long)GetCurrentProcessId()) + L".json";
    // The report file must be inheritable: the child setup is a GUI-subsystem exe and writes its JSON report
    // to the inherited stdout handle (STARTF_USESTDHANDLES below).
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = nullptr;
    sa.bInheritHandle = TRUE;
    HANDLE hFile = CreateFileW(reportPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        err = "не удалось создать временный файл отчёта обновления";
        return false;
    }
    std::wstring wexe = widenUtf8(exePath);
    std::wstring cmd = L"\"" + wexe + L"\" --silent --json --dir \"" + widenUtf8(target) + L"\"";
    if (!trimStr(works).empty()) cmd += L" --works \"" + widenUtf8(works) + L"\"";
    cmd += L" --no-run";
    STARTUPINFOW si;
    std::memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hFile;
    si.hStdError = hFile;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    std::memset(&pi, 0, sizeof(pi));
    std::vector<wchar_t> cmdbuf(cmd.begin(), cmd.end());
    cmdbuf.push_back(0);
    BOOL ok = CreateProcessW(wexe.c_str(), cmdbuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(hFile);
    if (!ok) {
        err = "не удалось запустить новый установщик (код " + std::to_string((unsigned long)GetLastError()) + ")";
        DeleteFileW(reportPath.c_str());
        return false;
    }
    DWORD wait = WaitForSingleObject(pi.hProcess, 10 * 60 * 1000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    if (wait == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        code = 1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    std::string rep;
    readText(narrowUtf8(reportPath), rep);
    DeleteFileW(reportPath.c_str());
    sf::JsonError je;
    bool parsed = !trimStr(rep).empty() && sf::parseJson(rep, reportOut, je) && reportOut.isObject();
    bool childOk = parsed && reportOut.get("ok") && reportOut.get("ok")->isBool() && reportOut.get("ok")->b;
    if (code != 0 || !childOk) {
        std::string detail;
        if (parsed && reportOut.get("error") && reportOut.get("error")->isString()) detail = reportOut.get("error")->str;
        if (detail.empty()) {
            if (wait == WAIT_TIMEOUT) detail = "новый установщик не завершился за 10 минут";
            else detail = "код выхода " + std::to_string((unsigned long)code);
        }
        err = "установка обновления не удалась: " + detail;
        return false;
    }
    return true;
}

// Downloads the release asset, verifies it, replaces this setup exe (if it lives in the target folder) and
// runs the new installer silently into 'target'. Works folders, settings and foreign files are preserved.
bool installDownloadedUpdate(const UpdateInfo& info, const std::string& overrideUrl, const std::string& overrideRepo,
                             const std::string& target, const std::string& works, std::string& err,
                             sf::Json* outReport, size_t* outDownloaded,
                             const std::function<void(const std::string&)>& log,
                             const std::function<void(size_t, size_t)>& progress = nullptr) {
    auto L = [&](const std::string& s) { if (log) log(s); };
    err.clear();
    if (outReport) *outReport = sf::Json();
    if (outDownloaded) *outDownloaded = 0;
    if (trimStr(target).empty()) { err = "не указана папка для обновления"; return false; }
    std::vector<uint8_t> bytes;
    L("Скачивание sceneforge-setup.exe (" + info.latestVersion + ")…");
    if (!downloadUpdate(info, overrideUrl, overrideRepo, bytes, err, progress)) return false;
    if (outDownloaded) *outDownloaded = bytes.size();
    L("Скачано " + std::to_string(bytes.size()) + " байт.");
    wchar_t tmpDir[MAX_PATH + 1];
    DWORD tn = GetTempPathW(MAX_PATH, tmpDir);
    std::wstring tpath = (tn ? std::wstring(tmpDir) : L".") + L"sceneforge-setup-" + widenUtf8(info.latestVersion) +
                         L"-" + std::to_wstring((unsigned long)GetCurrentProcessId()) + L".exe";
    if (!writeBytes(narrowUtf8(tpath), bytes)) {
        err = "не удалось сохранить скачанный установщик во временную папку";
        return false;
    }
    struct TmpGuard {
        std::wstring p;
        ~TmpGuard() { DeleteFileW(p.c_str()); }
    } guard{tpath};

    std::string self = selfExePathUtf8();
    std::string tgtSetup = (fs::u8path(target) / "sceneforge-setup.exe").u8string();
    std::string oldSelf = tgtSetup + ".old";
    bool renamedSelf = false;
    if (!self.empty() && samePath(self, tgtSetup)) {
        // Windows locks a running exe for writing, but allows renaming it: free the name for the new setup.
        if (MoveFileExW(widenUtf8(self).c_str(), widenUtf8(oldSelf).c_str(), MOVEFILE_REPLACE_EXISTING)) {
            renamedSelf = true;
            L("Прежний сетап переименован на время обновления.");
        } else {
            L("ПРЕДУПРЕЖДЕНИЕ: не удалось переименовать текущий sceneforge-setup.exe — файл сетапа в папке может остаться старым.");
        }
    }
    sf::Json report;
    L("Запуск нового установщика (тихая установка в " + target + ")…");
    bool ok = runChildSetup(narrowUtf8(tpath), target, works, report, err);
    if (!ok) {
        if (renamedSelf) MoveFileExW(widenUtf8(oldSelf).c_str(), widenUtf8(self).c_str(), MOVEFILE_REPLACE_EXISTING);
        return false;
    }
    if (renamedSelf) {
        if (!DeleteFileW(widenUtf8(oldSelf).c_str())) {
            // The old (running) exe cannot be deleted until this process exits: delete at reboot / next launch.
            MoveFileExW(widenUtf8(oldSelf).c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }
    // The child copies itself into the target folder; make sure the new setup is really there.
    std::vector<uint8_t> have;
    if (!readBytes(tgtSetup, have) || have != bytes) {
        if (writeBytes(tgtSetup, bytes)) L("Файл sceneforge-setup.exe в папке установки обновлён.");
        else L("ПРЕДУПРЕЖДЕНИЕ: файл sceneforge-setup.exe в папке установки не обновлён (возможно, он запущен в другом окне).");
    }
    L("Готово: файлы SceneForge обновлены до версии " + info.latestVersion + ".");
    if (outReport) *outReport = report;
    return true;
}

sf::Json updateInfoToJson(const UpdateInfo& info) {
    sf::Json j = sf::Json::object();
    j.set("ok", info.ok);
    j.set("error", info.error);
    j.set("currentVersion", std::string(SF_VERSION));
    j.set("latestVersion", info.latestVersion);
    j.set("updateAvailable", info.updateAvailable);
    j.set("tag", info.tag);
    j.set("name", info.name);
    j.set("notes", info.notes);
    j.set("pageUrl", info.pageUrl);
    sf::Json a = sf::Json::object();
    a.set("name", info.asset.name);
    a.set("url", info.asset.url);
    a.set("size", (double)info.asset.size);
    a.set("digest", info.asset.digest);
    j.set("asset", a);
    return j;
}

// ---------------------------------------------------------------- settings / client configs

bool readSettingsWorksDir(const std::string& settingsPath, std::string& dir) {
    dir.clear();
    std::string text;
    if (!readText(settingsPath, text)) return false;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    sf::Json j;
    sf::JsonError je;
    if (!sf::parseJson(text, j, je) || !j.isObject()) return false;
    const sf::Json* w = j.get("worksDir");
    if (!w || !w->isString() || w->str.empty()) return false;
    dir = w->str;
    return true;
}

bool writeSettingsFile(const std::string& settingsPath, const std::string& worksDir, std::string& err) {
    sf::Json j = sf::Json::object();
    j.set("version", 1);
    j.set("worksDir", worksDir);
    if (!writeText(settingsPath, j.dump(2) + "\n")) {
        err = "не удалось записать файл настроек '" + settingsPath + "'";
        return false;
    }
    return true;
}

std::string mcpExeName() { return "sceneforge-mcp.exe"; }

bool isOursMcpServersConfig(const std::string& path) {
    std::string text;
    if (!readText(path, text)) return false;
    sf::Json j;
    sf::JsonError je;
    if (!sf::parseJson(text, j, je) || !j.isObject()) return false;
    const sf::Json* s = j.get("mcpServers");
    if (!s || !s->isObject()) return false;
    const sf::Json* e = s->get("sceneforge");
    if (!e || !e->isObject()) return false;
    const sf::Json* c = e->get("command");
    return c && c->isString() && endsWithNoCase(c->str, "\\" + mcpExeName());
}

bool isOursOpencodeConfig(const std::string& path) {
    std::string text;
    if (!readText(path, text)) return false;
    sf::Json j;
    sf::JsonError je;
    if (!sf::parseJson(text, j, je) || !j.isObject()) return false;
    const sf::Json* m = j.get("mcp");
    if (!m || !m->isObject()) return false;
    const sf::Json* e = m->get("sceneforge");
    if (!e || !e->isObject()) return false;
    const sf::Json* c = e->get("command");
    if (!c || !c->isArray() || c->arr.empty()) return false;
    return c->arr[0].isString() && endsWithNoCase(c->arr[0].str, "\\" + mcpExeName());
}

// ---------------------------------------------------------------- install core

struct InstallResult {
    bool ok = false;
    std::string error;
    std::string target;
    std::string worksDir;
    std::string settingsPath;
    std::string universalConfig;        // <works folder>\sceneforge-mcp.json (or -1, -2...)
    std::string targetUniversalConfig;  // <target>\sceneforge-mcp.json
    std::string mcpServersConfig;       // <target>\mcp_servers.json ("" if a foreign file was kept)
    std::string opencodeConfig;         // <target>\opencode.json   ("" if a foreign file was kept)
    std::vector<std::string> configs;   // absolute paths of all MCP configs written
    std::vector<std::string> files;     // payload files written (relative paths)
    std::vector<std::string> skipped;   // foreign files left untouched
    bool settingsPreserved = false;     // previous worksDir from settings was kept
    bool existingMode = false;          // user picked "engine already exists" (--existing / GUI radio)
    std::vector<std::string> engineFiles;  // SceneForge programs found in target before writing
    std::string setupCopy;              // <target>\sceneforge-setup.exe (copy of this setup)
    std::string setupCopyError;         // non-fatal warning when the setup copy could not be written
};

struct InstallCallbacks {
    std::function<void(const std::string&)> log;
    std::function<void(int done, int total)> progress;
};

bool installTo(const std::string& targetIn, const std::string& worksIn, InstallResult& res, const InstallCallbacks& cb) {
    const bool wantExisting = res.existingMode;  // set by the caller (--existing / GUI radio) before the call
    res = InstallResult();
    res.existingMode = wantExisting;
    auto log = [&](const std::string& s) { if (cb.log) cb.log(s); };
    auto prog = [&](int done, int total) { if (cb.progress) cb.progress(done, total); };
    const int total = (int)(sizeof(kPayload) / sizeof(kPayload[0])) + 8;
    int step = 0;

    std::string target = trimStr(targetIn);
    if (target.empty()) { res.error = "не указана папка установки"; return false; }
    std::error_code ec;
    fs::path tp = fs::u8path(target);
    if (fs::exists(tp, ec) && !fs::is_directory(tp, ec)) { res.error = "путь установки указывает на файл, а не на папку: " + target; return false; }
    if (!fs::exists(tp, ec)) {
        fs::create_directories(tp, ec);
        if (ec) { res.error = "не удалось создать папку установки '" + target + "': " + ec.message(); return false; }
    }
    target = absolutePath(target);
    if (!writableDir(target)) { res.error = "нет прав на запись в папку установки: " + target; return false; }
    res.target = target;
    res.engineFiles = detectEngineFiles(target);
    if (!res.engineFiles.empty()) log("В папке уже есть SceneForge: " + joinVec(res.engineFiles, ", "));
    log("Папка установки: " + target);
    prog(++step, total);

    // Works folder: explicit --works, else the previous one from the target settings, else <target>\works.
    std::string settingsPath = (fs::u8path(target) / "sceneforge-gui.settings.json").u8string();
    std::string works = trimStr(worksIn);
    if (works.empty()) {
        std::string prev;
        if (readSettingsWorksDir(settingsPath, prev)) {
            works = prev;
            res.settingsPreserved = true;
            log("Сохранена прежняя папка работ: " + works);
        } else {
            works = (fs::u8path(target) / "works").u8string();
        }
    } else {
        works = absolutePath(works);
    }
    fs::path wp = fs::u8path(works);
    if (fs::exists(wp, ec) && !fs::is_directory(wp, ec)) { res.error = "папка работ указывает на файл, а не на папку: " + works; return false; }
    if (!fs::exists(wp, ec)) {
        fs::create_directories(wp, ec);
        if (ec) { res.error = "не удалось создать папку работ '" + works + "': " + ec.message(); return false; }
    }
    if (!writableDir(works)) { res.error = "нет прав на запись в папку работ: " + works; return false; }
    res.worksDir = works;
    log("Папка работ ИИ: " + works);
    prog(++step, total);

    // Payload files (programs, examples, schema, docs).
    for (const PayloadItem& it : kPayload) {
        std::vector<uint8_t> data;
        if (!loadPayload(it, data)) {
            res.error = std::string("в установщике нет файла ") + it.rel + " (установщик повреждён или собран без встроенных файлов)";
            return false;
        }
        fs::path dst = fs::u8path(target) / fs::u8path(it.rel);
        std::error_code e2;
        if (!dst.parent_path().empty()) fs::create_directories(dst.parent_path(), e2);
        if (!writeBytes(dst.u8string(), data)) {
            res.error = "не удалось записать '" + dst.u8string() + "' (файл занят? закройте SceneForge и повторите)";
            return false;
        }
        res.files.push_back(it.rel);
        log("  записан " + std::string(it.rel) + " (" + std::to_string(data.size()) + " байт)");
        prog(++step, total);
    }

    // Copy this setup next to the installed programs, so the folder can check for updates later
    // (the running setup itself is skipped: Windows does not allow overwriting a running exe).
    {
        std::string self = selfExePathUtf8();
        std::string dst = (fs::u8path(target) / "sceneforge-setup.exe").u8string();
        if (!self.empty() && samePath(self, dst)) {
            res.setupCopy = dst;
        } else if (!self.empty()) {
            std::vector<uint8_t> me;
            if (readBytes(self, me) && !me.empty() && writeBytes(dst, me)) {
                res.setupCopy = dst;
                log("  записан sceneforge-setup.exe (" + std::to_string(me.size()) + " байт)");
            } else {
                res.setupCopyError = "не удалось скопировать sceneforge-setup.exe в папку установки (файл занят?)";
                log("ПРЕДУПРЕЖДЕНИЕ: " + res.setupCopyError);
            }
        }
        prog(++step, total);
    }

    // GUI settings: remember the chosen works folder next to the installed exe.
    {
        std::string serr;
        if (!writeSettingsFile(settingsPath, works, serr)) { res.error = serr; return false; }
        res.settingsPath = settingsPath;
        log("Настройки GUI: " + settingsPath);
        prog(++step, total);
    }

    const std::string root = target;
    const std::string mcpExe = (fs::u8path(target) / mcpExeName()).u8string();

    // Universal MCP config (mcpServers + mcp): in the works folder and in the install folder.
    bool haveUniversal = false;
    {
        std::string err, out;
        if (!sf::mcpWriteUniversalConfig(works, root, mcpExe, out, err)) {
            res.error = "не удалось записать MCP-конфиг в папку работ: " + err;
            return false;
        }
        res.universalConfig = out;
        res.configs.push_back(out);
        log("MCP-конфиг (универсальный): " + out);
        haveUniversal = true;
    }
    prog(++step, total);
    {
        if (samePath(works, target)) {
            res.targetUniversalConfig = res.universalConfig;
        } else if (haveUniversal) {
            std::string err, out;
            if (!sf::mcpWriteUniversalConfigTo(target, works, root, mcpExe, out, err)) {
                res.error = "не удалось записать MCP-конфиг в папку установки: " + err;
                return false;
            }
            res.targetUniversalConfig = out;
            res.configs.push_back(out);
            log("MCP-конфиг (универсальный): " + out);
        }
    }
    prog(++step, total);

    // mcp_servers.json (mcp-client.exe / Claude Desktop / Cursor): written only if missing or ours.
    {
        std::string p = (fs::u8path(target) / "mcp_servers.json").u8string();
        if (fs::exists(fs::u8path(p), ec) && !isOursMcpServersConfig(p)) {
            res.skipped.push_back("mcp_servers.json");
            log("Пропущен существующий mcp_servers.json (создан не SceneForge)");
        } else {
            if (!writeIfChanged(p, sf::mcpServersConfigJson(root, works, mcpExe))) {
                res.error = "не удалось записать '" + p + "'";
                return false;
            }
            res.mcpServersConfig = p;
            res.configs.push_back(p);
            log("MCP-конфиг mcp_servers.json: " + p);
        }
    }
    prog(++step, total);

    // opencode.json (OpenCode): written only if missing or ours.
    {
        std::string p = (fs::u8path(target) / "opencode.json").u8string();
        if (fs::exists(fs::u8path(p), ec) && !isOursOpencodeConfig(p)) {
            res.skipped.push_back("opencode.json");
            log("Пропущен существующий opencode.json (создан не SceneForge)");
        } else {
            if (!writeIfChanged(p, sf::mcpOpencodeConfigJson(root, works, mcpExe))) {
                res.error = "не удалось записать '" + p + "'";
                return false;
            }
            res.opencodeConfig = p;
            res.configs.push_back(p);
            log("MCP-конфиг opencode.json: " + p);
        }
    }
    prog(++step, total);

    res.ok = true;
    return true;
}

sf::Json resultToJson(const InstallResult& r) {
    sf::Json j = sf::Json::object();
    j.set("ok", r.ok);
    j.set("error", r.error);
    j.set("target", r.target);
    j.set("worksDir", r.worksDir);
    j.set("settings", r.settingsPath);
    j.set("settingsPreserved", r.settingsPreserved);
    j.set("mcpConfig", r.universalConfig);
    j.set("targetMcpConfig", r.targetUniversalConfig);
    j.set("mcpServersConfig", r.mcpServersConfig);
    j.set("opencodeConfig", r.opencodeConfig);
    auto arrOf = [](const std::vector<std::string>& v) {
        sf::Json a = sf::Json::array();
        for (const auto& s : v) a.push(s);
        return a;
    };
    j.set("mcpConfigs", arrOf(r.configs));
    j.set("files", arrOf(r.files));
    j.set("skipped", arrOf(r.skipped));
    j.set("mode", r.existingMode ? "existing" : "install");
    j.set("engineFiles", arrOf(r.engineFiles));
    j.set("setupCopy", r.setupCopy);
    j.set("setupCopyError", r.setupCopyError);
    return j;
}

// ---------------------------------------------------------------- launchers

bool launchGui(const std::string& target, std::string& err) {
    fs::path exe = fs::u8path(target) / "sceneforge-gui.exe";
    std::wstring wexe = exe.wstring();
    std::wstring wdir = fs::u8path(target).wstring();
    HINSTANCE r = ShellExecuteW(nullptr, L"open", wexe.c_str(), nullptr, wdir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) { err = "код ошибки " + std::to_string((int)(INT_PTR)r); return false; }
    return true;
}

bool openFolder(const std::string& dir) {
    if (dir.empty()) return false;
    std::wstring wdir = fs::u8path(dir).wstring();
    HINSTANCE r = ShellExecuteW(nullptr, L"open", wdir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)r > 32;
}

}  // namespace

// ================================================================ GUI (Win32)

#ifdef _WIN32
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

std::string getEditUtf8(HWND h) {
    int n = GetWindowTextLengthW(h);
    if (n <= 0) return std::string();
    std::wstring w((size_t)n + 1, L'\0');
    int got = GetWindowTextW(h, &w[0], n + 1);
    w.resize((size_t)std::max(0, got));
    return fromWide(w);
}

void setEditUtf8(HWND h, const std::string& s) {
    std::wstring w = toWide(s);
    SetWindowTextW(h, w.c_str());
}

HFONT makeFont(int pt10, bool bold, const wchar_t* face, int dpi) {
    LOGFONTW lf;
    std::memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -MulDiv(pt10, dpi, 720);
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy(lf.lfFaceName, face, 31);
    lf.lfFaceName[31] = 0;
    return CreateFontIndirectW(&lf);
}

void ensureStdio() {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == nullptr || hOut == INVALID_HANDLE_VALUE || GetFileType(hOut) == FILE_TYPE_UNKNOWN) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            freopen("CONOUT$", "w", stdout);
            freopen("CONOUT$", "w", stderr);
            freopen("CONIN$", "r", stdin);
        }
    }
}

enum {
    ID_DIR = 101, ID_WORKS = 102, ID_LOG = 103, ID_STATUS = 104, ID_PROGRESS = 105, ID_DETECT = 106,
    ID_RADIO_INSTALL = 110, ID_RADIO_EXISTING = 111,
    ID_BTN_BROWSE_DIR = 201, ID_BTN_BROWSE_WORKS = 202, ID_BTN_INSTALL = 203, ID_BTN_OPEN = 204,
    ID_BTN_CLOSE = 205, ID_CHK_RUN = 206, ID_BTN_UPDATE = 207,
    ID_TIMER_UPD = 301
};

struct SetupGui {
    HWND hwnd = nullptr, hDir = nullptr, hWorks = nullptr, hLog = nullptr, hStatus = nullptr, hProgress = nullptr;
    HWND hLblDir = nullptr, hLblWorks = nullptr, hTitle = nullptr, hSub = nullptr, hDetect = nullptr;
    HWND hRadioInstall = nullptr, hRadioExisting = nullptr;
    HWND hBrowseDir = nullptr, hBrowseWorks = nullptr, hInstall = nullptr, hUpdate = nullptr, hOpen = nullptr, hClose = nullptr, hChkRun = nullptr;
    HFONT fUi = nullptr, fBold = nullptr, fTitle = nullptr;
    HINSTANCE inst = nullptr;
    int dpi = 96;
    bool installed = false;
    std::string lastTarget;
    std::string updateUrlOverride, updateRepoOverride;
};
SetupGui g_gui;

// State shared between the update worker thread and the UI thread (polled by a timer).
struct UpdateJob {
    CritSec mu;
    bool running = false;
    bool finished = false;
    int phase = 0;         // 1 = check for update, 2 = download + install
    bool ok = false;
    bool available = false;
    bool updated = false;
    int progress = -1;     // -1 = indeterminate, 0..100
    std::string status;
    std::string error;
    std::vector<std::string> logs;
    size_t logsSent = 0;
    UpdateInfo info;
    std::string target, works;
    std::string updateUrlOverride, repoOverride;
};
UpdateJob g_ujob;

std::string defaultInstallDir() {
    std::error_code ec;
    if (fs::exists(fs::u8path("D:\\AI"), ec)) return "D:\\AI\\sceneforge";
    if (fs::exists(fs::u8path("D:\\"), ec)) return "D:\\SceneForge";
    fs::path ed = exeDir();
    if (!ed.empty()) return (ed.parent_path() / "SceneForge").u8string();
    return "SceneForge";
}

std::string defaultWorksFor(const std::string& dir, const std::string& explicitWorks) {
    std::string w = trimStr(explicitWorks);
    if (!w.empty()) return w;
    std::string d = trimStr(dir);
    if (d.empty()) return std::string();
    std::string prev;
    if (readSettingsWorksDir((fs::u8path(d) / "sceneforge-gui.settings.json").u8string(), prev)) return prev;
    return (fs::u8path(d) / "works").u8string();
}

struct BrowseCtx { const wchar_t* initial; };

int CALLBACK browseCb(HWND hwnd, UINT msg, LPARAM, LPARAM data) {
    if (msg == BFFM_INITIALIZED && data) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
    return 0;
}

bool pickFolder(HWND owner, const std::wstring& title, const std::string& initialUtf8, std::string& outUtf8) {
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::wstring init = toWide(initialUtf8);
    BROWSEINFOW bi;
    std::memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = owner;
    bi.lpszTitle = title.c_str();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    if (!init.empty()) { bi.lpfn = browseCb; bi.lParam = (LPARAM)init.c_str(); }
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    bool ok = false;
    if (pidl) {
        wchar_t buf[MAX_PATH] = L"";
        if (SHGetPathFromIDListW(pidl, buf) && buf[0]) { outUtf8 = fromWide(buf); ok = true; }
        CoTaskMemFree(pidl);
    }
    if (SUCCEEDED(hrCo)) CoUninitialize();
    return ok;
}

void logLine(HWND hLog, const std::string& utf8) {
    std::wstring w = toWide(utf8 + "\n");
    for (size_t i = 0; i < w.size(); i++) {
        if (w[i] == L'\n') { w.insert(i, L"\r"); i++; }
    }
    int len = GetWindowTextLengthW(hLog);
    SendMessageW(hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)w.c_str());
    SendMessageW(hLog, EM_SCROLLCARET, 0, 0);
}

void layoutGui() {
    SetupGui& s = g_gui;
    if (!s.hwnd) return;
    auto S = [&](int v) { return MulDiv(v, s.dpi, 96); };
    auto place = [&](HWND h, int x, int y, int w, int hgt) {
        if (h) MoveWindow(h, S(x), S(y), S(w), S(hgt), TRUE);
    };
    place(s.hTitle, 20, 12, 680, 28);
    place(s.hSub, 20, 42, 680, 20);
    place(s.hRadioInstall, 20, 72, 680, 22);
    place(s.hRadioExisting, 20, 96, 680, 22);
    place(s.hLblDir, 20, 128, 300, 18);
    place(s.hDir, 20, 146, 560, 24);
    place(s.hBrowseDir, 590, 145, 110, 26);
    place(s.hDetect, 20, 176, 680, 18);
    place(s.hLblWorks, 20, 202, 300, 18);
    place(s.hWorks, 20, 220, 560, 24);
    place(s.hBrowseWorks, 590, 219, 110, 26);
    place(s.hChkRun, 20, 262, 320, 22);
    place(s.hInstall, 350, 258, 110, 28);
    place(s.hUpdate, 470, 258, 110, 28);
    place(s.hOpen, 590, 258, 110, 28);
    place(s.hLog, 20, 300, 680, 170);
    place(s.hStatus, 20, 478, 560, 20);
    place(s.hProgress, 20, 504, 560, 18);
    place(s.hClose, 590, 500, 110, 28);
}

bool existingModeChecked() {
    return g_gui.hRadioExisting && SendMessageW(g_gui.hRadioExisting, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void refreshDetectLabel() {
    SetupGui& s = g_gui;
    if (!s.hDetect) return;
    std::string dir = trimStr(getEditUtf8(s.hDir));
    std::vector<std::string> found = detectEngineFiles(dir);
    bool ex = existingModeChecked();
    std::string text;
    if (found.empty()) {
        if (ex) text = "Файлы SceneForge не найдены — выберите папку с движком (sceneforge.exe, sceneforge-gui.exe…).";
        else text = "Файлы SceneForge в папке не найдены — будет выполнена новая установка.";
    } else {
        std::string shown;
        for (size_t i = 0; i < found.size() && i < 3; i++) { if (i) shown += ", "; shown += found[i]; }
        if (found.size() > 3) shown += ", …";
        text = std::string(ex ? "Движок найден: " : "В папке уже есть: ") + shown +
               " — работы, настройки и чужие файлы сохранятся.";
    }
    SetWindowTextW(s.hDetect, toWide(text).c_str());
}

void setSetupBusy(bool busy) {
    SetupGui& s = g_gui;
    EnableWindow(s.hRadioInstall, !busy);
    EnableWindow(s.hRadioExisting, !busy);
    EnableWindow(s.hDir, !busy);
    EnableWindow(s.hWorks, !busy);
    EnableWindow(s.hBrowseDir, !busy);
    EnableWindow(s.hBrowseWorks, !busy);
    EnableWindow(s.hChkRun, !busy);
    EnableWindow(s.hInstall, !busy);
    EnableWindow(s.hUpdate, !busy);
    EnableWindow(s.hOpen, (!busy && s.installed) ? TRUE : FALSE);
}

void refreshModeUi() {
    SetupGui& s = g_gui;
    bool ex = existingModeChecked();
    SetWindowTextW(s.hInstall, ex ? L"Обновить файлы" : L"Установить");
    refreshDetectLabel();
    if (!s.installed && !g_ujob.running) {
        SetWindowTextW(s.hStatus, ex
            ? L"Выберите папку с движком: «Обновить файлы» перезапишет программы и конфиги, «Обновление» скачает новую версию с GitHub."
            : L"Выберите папки и нажмите «Установить». Кнопка «Обновление» скачает новую версию с GitHub.");
    }
}

void jobLogLine(const std::string& line) {
    std::lock_guard<CritSec> lk(g_ujob.mu);
    g_ujob.logs.push_back(line);
    if (g_ujob.phase == 2) g_ujob.status = line;
}

DWORD WINAPI updateCheckThreadProc(LPVOID) {
    std::string url, repo;
    {
        std::lock_guard<CritSec> lk(g_ujob.mu);
        url = g_ujob.updateUrlOverride;
        repo = g_ujob.repoOverride;
    }
    UpdateInfo info = checkForUpdate(url, repo);
    std::lock_guard<CritSec> lk(g_ujob.mu);
    g_ujob.info = info;
    g_ujob.ok = info.ok;
    g_ujob.error = info.error;
    g_ujob.available = info.updateAvailable;
    if (info.ok) {
        if (info.updateAvailable) g_ujob.status = "Доступно обновление " + info.latestVersion + " (у вас " SF_VERSION ").";
        else g_ujob.status = "У вас последняя версия (" SF_VERSION ").";
    } else {
        g_ujob.status = "Не удалось проверить обновления.";
    }
    g_ujob.finished = true;
    return 0;
}

DWORD WINAPI updateInstallThreadProc(LPVOID) {
    UpdateInfo info;
    std::string target, works, url, repo;
    {
        std::lock_guard<CritSec> lk(g_ujob.mu);
        info = g_ujob.info;
        target = g_ujob.target;
        works = g_ujob.works;
        url = g_ujob.updateUrlOverride;
        repo = g_ujob.repoOverride;
    }
    auto log = [](const std::string& s) { jobLogLine(s); };
    auto prog = [](size_t got, size_t total) {
        std::lock_guard<CritSec> lk(g_ujob.mu);
        if (total > 0) {
            int pct = (int)((got * 100) / total);
            g_ujob.progress = std::min(100, std::max(0, pct));
            double mb = 1024.0 * 1024.0;
            char buf[160];
            std::snprintf(buf, sizeof(buf), "Скачивание обновления… %.1f / %.1f МБ", got / mb, total / mb);
            g_ujob.status = buf;
        } else {
            g_ujob.progress = -1;
            g_ujob.status = "Скачивание обновления… " + std::to_string(got / 1024) + " КБ";
        }
    };
    std::string err;
    sf::Json rep;
    size_t downloaded = 0;
    bool ok = installDownloadedUpdate(info, url, repo, target, works, err, &rep, &downloaded, log, prog);
    std::lock_guard<CritSec> lk(g_ujob.mu);
    g_ujob.ok = ok;
    g_ujob.updated = ok;
    g_ujob.error = err;
    if (ok) g_ujob.status = "Обновлено до версии " + info.latestVersion + ".";
    else g_ujob.status = "Ошибка обновления — подробности в журнале.";
    g_ujob.progress = ok ? 100 : -1;
    g_ujob.finished = true;
    return 0;
}

void startUpdateJob(int phase) {
    SetupGui& s = g_gui;
    {
        std::lock_guard<CritSec> lk(g_ujob.mu);
        if (g_ujob.running) return;
        g_ujob.running = true;
        g_ujob.finished = false;
        g_ujob.logs.clear();
        g_ujob.logsSent = 0;
        g_ujob.progress = -1;
        g_ujob.error.clear();
        g_ujob.phase = phase;
        g_ujob.updateUrlOverride = s.updateUrlOverride;
        g_ujob.repoOverride = s.updateRepoOverride;
        if (phase == 1) {
            g_ujob.target = trimStr(getEditUtf8(s.hDir));
            g_ujob.works = trimStr(getEditUtf8(s.hWorks));
            g_ujob.status = "Проверка обновлений на GitHub…";
            g_ujob.ok = false;
            g_ujob.available = false;
            g_ujob.updated = false;
            g_ujob.info = UpdateInfo();
        } else {
            g_ujob.ok = false;
            g_ujob.updated = false;
            g_ujob.status = "Скачивание обновления…";
        }
    }
    logLine(s.hLog, phase == 1 ? "Проверка обновлений на GitHub…" : "Скачивание и установка обновления…");
    if (phase == 1) SetWindowTextW(s.hStatus, L"Проверка обновлений на GitHub…");
    else SetWindowTextW(s.hStatus, L"Скачивание обновления…");
    SendMessageW(s.hProgress, PBM_SETPOS, 0, 0);
    setSetupBusy(true);
    SetTimer(s.hwnd, ID_TIMER_UPD, 80, nullptr);
    HANDLE th = CreateThread(nullptr, 0, phase == 1 ? updateCheckThreadProc : updateInstallThreadProc, nullptr, 0, nullptr);
    if (th) {
        CloseHandle(th);
    } else {
        std::lock_guard<CritSec> lk(g_ujob.mu);
        g_ujob.running = false;
        g_ujob.finished = true;
        g_ujob.ok = false;
        g_ujob.error = "не удалось запустить фоновую задачу обновления";
        g_ujob.status = "Ошибка обновления — подробности в журнале.";
    }
}

void pollUpdateJob() {
    SetupGui& s = g_gui;
    if (!s.hwnd) return;
    std::vector<std::string> newLogs;
    std::string status, error, latest, target;
    int progress = -2;
    bool finished = false, ok = false, available = false;
    int phase = 0;
    {
        std::lock_guard<CritSec> lk(g_ujob.mu);
        for (size_t i = g_ujob.logsSent; i < g_ujob.logs.size(); i++) newLogs.push_back(g_ujob.logs[i]);
        g_ujob.logsSent = g_ujob.logs.size();
        status = g_ujob.status;
        progress = g_ujob.progress;
        finished = g_ujob.finished;
        phase = g_ujob.phase;
        ok = g_ujob.ok;
        available = g_ujob.available;
        error = g_ujob.error;
        latest = g_ujob.info.latestVersion;
        target = g_ujob.target;
        if (finished) {
            g_ujob.finished = false;
            g_ujob.running = false;
        }
    }
    for (const auto& l : newLogs) logLine(s.hLog, l);
    if (!status.empty()) SetWindowTextW(s.hStatus, toWide(status).c_str());
    if (progress == -1) SendMessageW(s.hProgress, PBM_SETPOS, 0, 0);
    else if (progress >= 0) SendMessageW(s.hProgress, PBM_SETPOS, (WPARAM)progress, 0);
    if (!finished) return;

    KillTimer(s.hwnd, ID_TIMER_UPD);
    setSetupBusy(false);
    SendMessageW(s.hProgress, PBM_SETPOS, ok ? 100 : 0, 0);

    if (phase == 1) {
        if (!ok) {
            logLine(s.hLog, "ОШИБКА: " + error);
            SetWindowTextW(s.hStatus, L"Не удалось проверить обновления — подробности в журнале.");
            MessageBoxW(s.hwnd, toWide(error).c_str(), L"Обновление SceneForge", MB_ICONWARNING | MB_OK);
            return;
        }
        if (!available) {
            logLine(s.hLog, "Обновлений нет: установлена последняя версия " SF_VERSION ".");
            return;
        }
        logLine(s.hLog, "Доступно обновление " + latest + " (у вас " SF_VERSION ").");
        std::string notes;
        {
            std::lock_guard<CritSec> lk(g_ujob.mu);
            notes = g_ujob.info.notes;
        }
        if (notes.size() > 500) notes = notes.substr(0, 500) + "…";
        std::string msg = "Доступно обновление SceneForge " + latest + " (у вас " SF_VERSION ").\n\nСкачать и установить в папку:\n" + target + "\n";
        if (!notes.empty()) msg += "\nЧто нового:\n" + notes + "\n";
        msg += "\nОбновление заменит программы и документацию; работы, настройки и чужие файлы сохранятся. Продолжить?";
        if (MessageBoxW(s.hwnd, toWide(msg).c_str(), L"Обновление SceneForge", MB_ICONQUESTION | MB_YESNO) == IDYES) {
            startUpdateJob(2);
        } else {
            SetWindowTextW(s.hStatus, L"Обновление отменено.");
            logLine(s.hLog, "Обновление отменено пользователем.");
        }
        return;
    }

    if (phase == 2) {
        if (ok) {
            s.installed = true;
            s.lastTarget = target;
            EnableWindow(s.hOpen, TRUE);
            logLine(s.hLog, "Обновление установлено: версия " + latest + ".");
            if (SendMessageW(s.hChkRun, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                std::string lerr;
                if (launchGui(target, lerr)) logLine(s.hLog, "SceneForge запущен.");
                else logLine(s.hLog, "Не удалось запустить SceneForge: " + lerr);
            }
        } else {
            logLine(s.hLog, "ОШИБКА: " + error);
            MessageBoxW(s.hwnd, toWide(error).c_str(), L"Обновление SceneForge", MB_ICONERROR | MB_OK);
        }
    }
}

void doInstallGui() {
    SetupGui& s = g_gui;
    if (!s.hwnd || g_ujob.running) return;
    std::string dir = trimStr(getEditUtf8(s.hDir));
    std::string works = trimStr(getEditUtf8(s.hWorks));
    if (dir.empty()) {
        SetWindowTextW(s.hStatus, L"Укажите папку установки.");
        SetFocus(s.hDir);
        return;
    }
    bool ex = existingModeChecked();
    if (ex && detectEngineFiles(dir).empty()) {
        SetWindowTextW(s.hStatus, L"Движок в выбранной папке не найден.");
        refreshDetectLabel();
        MessageBoxW(s.hwnd,
            L"В выбранной папке не найдены файлы SceneForge (sceneforge.exe, sceneforge-gui.exe, sceneforge-mcp.exe…).\n\n"
            L"Выберите папку, где уже лежит движок, или переключитесь на «Установить SceneForge в выбранную папку».",
            L"SceneForge", MB_ICONWARNING | MB_OK);
        return;
    }
    SetWindowTextW(s.hLog, L"");
    SendMessageW(s.hProgress, PBM_SETPOS, 0, 0);
    SetWindowTextW(s.hStatus, ex ? L"Обновление файлов…" : L"Установка…");
    setSetupBusy(true);
    UpdateWindow(s.hwnd);

    InstallCallbacks cb;
    cb.log = [&](const std::string& line) {
        logLine(s.hLog, line);
        UpdateWindow(s.hwnd);
    };
    cb.progress = [&](int done, int total2) {
        SendMessageW(s.hProgress, PBM_SETPOS, total2 > 0 ? (WPARAM)(done * 100 / total2) : 0, 0);
    };
    InstallResult res;
    res.existingMode = ex;
    bool ok = installTo(dir, works, res, cb);

    setSetupBusy(false);
    if (ok) {
        s.installed = true;
        s.lastTarget = res.target;
        EnableWindow(s.hOpen, TRUE);
        SendMessageW(s.hProgress, PBM_SETPOS, 100, 0);
        std::wstring st = L"Готово: файлов " + std::to_wstring(res.files.size()) + L", MCP-конфигов " + std::to_wstring(res.configs.size()) + L".";
        SetWindowTextW(s.hStatus, st.c_str());
        logLine(s.hLog, "Готово.");
        if (SendMessageW(s.hChkRun, BM_GETCHECK, 0, 0) == BST_CHECKED) {
            std::string lerr;
            if (launchGui(res.target, lerr)) {
                logLine(s.hLog, "SceneForge запущен.");
            } else {
                logLine(s.hLog, "Не удалось запустить SceneForge: " + lerr);
                MessageBoxW(s.hwnd, L"Не удалось запустить sceneforge-gui.exe.", L"SceneForge", MB_ICONWARNING | MB_OK);
            }
        }
    } else {
        SetWindowTextW(s.hStatus, L"Ошибка установки — подробности в журнале.");
        logLine(s.hLog, "ОШИБКА: " + res.error);
        std::wstring msg = toWide(res.error);
        MessageBoxW(s.hwnd, msg.c_str(), L"Установка SceneForge", MB_ICONERROR | MB_OK);
    }
}

void browseDirGui(HWND hwnd) {
    SetupGui& s = g_gui;
    std::string cur = trimStr(getEditUtf8(s.hDir));
    std::string picked;
    const wchar_t* title = existingModeChecked() ? L"Папка с файлами SceneForge (движок уже есть)" : L"Куда установить SceneForge";
    if (pickFolder(hwnd, title, cur.empty() ? defaultInstallDir() : cur, picked)) {
        std::string oldDefault = defaultWorksFor(cur, "");
        std::string curWorks = trimStr(getEditUtf8(s.hWorks));
        setEditUtf8(s.hDir, picked);
        if (curWorks.empty() || samePath(curWorks, oldDefault)) setEditUtf8(s.hWorks, defaultWorksFor(picked, ""));
        refreshDetectLabel();
    }
}

LRESULT CALLBACK setupWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SetupGui& s = g_gui;
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == ID_DIR && code == EN_CHANGE) {
                if (!g_ujob.running) refreshDetectLabel();
                return 0;
            }
            if (id == ID_RADIO_INSTALL || id == ID_RADIO_EXISTING) {
                if (code != BN_CLICKED) return 0;
                if (id == ID_RADIO_EXISTING) {
                    std::string dir = trimStr(getEditUtf8(s.hDir));
                    if (detectEngineFiles(dir).empty()) {
                        browseDirGui(hwnd);
                    }
                }
                refreshModeUi();
                return 0;
            }
            if (id == ID_BTN_BROWSE_DIR) { browseDirGui(hwnd); return 0; }
            if (id == ID_BTN_BROWSE_WORKS) {
                std::string cur = trimStr(getEditUtf8(s.hWorks));
                std::string dir = trimStr(getEditUtf8(s.hDir));
                if (cur.empty() && dir.empty()) cur = defaultInstallDir();
                std::string picked;
                if (pickFolder(hwnd, L"Папка работ ИИ", cur, picked)) setEditUtf8(s.hWorks, picked);
                return 0;
            }
            if (id == ID_BTN_INSTALL) { doInstallGui(); return 0; }
            if (id == ID_BTN_UPDATE) {
                if (g_ujob.running) return 0;
                std::string dir = trimStr(getEditUtf8(s.hDir));
                if (dir.empty()) {
                    SetWindowTextW(s.hStatus, L"Укажите папку установки.");
                    SetFocus(s.hDir);
                    return 0;
                }
                if (existingModeChecked() && detectEngineFiles(dir).empty()) {
                    SetWindowTextW(s.hStatus, L"Движок в выбранной папке не найден.");
                    refreshDetectLabel();
                    MessageBoxW(hwnd,
                        L"В выбранной папке не найдены файлы SceneForge.\n\n"
                        L"Выберите папку с движком или переключитесь на «Установить SceneForge в выбранную папку» — тогда «Обновление» скачает и установит последнюю версию в эту папку.",
                        L"SceneForge", MB_ICONWARNING | MB_OK);
                    return 0;
                }
                startUpdateJob(1);
                return 0;
            }
            if (id == ID_BTN_OPEN) {
                std::string dir = s.installed && !s.lastTarget.empty() ? s.lastTarget : trimStr(getEditUtf8(s.hDir));
                if (!openFolder(dir)) MessageBoxW(hwnd, L"Не удалось открыть папку.", L"SceneForge", MB_ICONWARNING | MB_OK);
                return 0;
            }
            if (id == ID_BTN_CLOSE) { DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_TIMER:
            if (wp == ID_TIMER_UPD) { pollUpdateJob(); return 0; }
            break;
        case WM_CLOSE:
            if (g_ujob.running) {
                MessageBoxW(hwnd, L"Идёт обновление — дождитесь его завершения.", L"SceneForge", MB_ICONINFORMATION | MB_OK);
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int runSetupGui(const std::string& dirArg, const std::string& worksArg, const std::string& existingArg,
                const std::string& updateUrlArg, const std::string& repoArg) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS;
    InitCommonControlsEx(&icc);

    HDC screen = GetDC(nullptr);
    int realDpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(nullptr, screen);
    if (realDpi <= 0) realDpi = 96;

    RECT work{0, 0, 1920, 1040};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int workW = std::max(320, (int)(work.right - work.left)), workH = std::max(240, (int)(work.bottom - work.top));
    const int baseW = 720, baseH = 540;
    int dpi = realDpi;
    int fullW = MulDiv(baseW, dpi, 96), fullH = MulDiv(baseH, dpi, 96);
    if (fullW + 24 > workW || fullH + 60 > workH) {
        int maxDpiW = MulDiv(96, workW - 24, baseW);
        int maxDpiH = MulDiv(96, workH - 60, baseH);
        dpi = std::max(72, std::min(realDpi, std::min(maxDpiW, maxDpiH)));
        fullW = MulDiv(baseW, dpi, 96);
        fullH = MulDiv(baseH, dpi, 96);
    }
    SetupGui& s = g_gui;
    s = SetupGui();
    s.dpi = dpi;
    s.updateUrlOverride = updateUrlArg;
    s.updateRepoOverride = repoArg;
    s.fUi = makeFont(92, false, L"Segoe UI", dpi);
    s.fBold = makeFont(92, true, L"Segoe UI", dpi);
    s.fTitle = makeFont(150, true, L"Segoe UI", dpi);

    WNDCLASSEXW wc;
    std::memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = setupWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"SceneForgeSetupWindow";
    if (!RegisterClassExW(&wc)) return 1;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr{0, 0, fullW, fullH};
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int winW = wr.right - wr.left, winH = wr.bottom - wr.top;
    int winX = work.left + std::max(0, (workW - winW) / 2);
    int winY = work.top + std::max(0, (workH - winH) / 2);
    HWND hwnd = CreateWindowExW(0, L"SceneForgeSetupWindow", L"Установка SceneForge", style,
                                winX, winY, winW, winH, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 1;
    s.hwnd = hwnd;
    s.inst = wc.hInstance;

    auto mkLabel = [&](const std::wstring& text, HFONT f) -> HWND {
        HWND h = CreateWindowExW(0, L"STATIC", text.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT,
                                 0, 0, 10, 10, hwnd, nullptr, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
        return h;
    };
    auto mkEdit = [&](const std::wstring& text, DWORD addStyle, HFONT f, int id, DWORD exStyle) -> HWND {
        HWND h = CreateWindowExW(exStyle, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | addStyle,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
        return h;
    };
    auto mkBtn = [&](const std::wstring& text, int id) -> HWND {
        HWND h = CreateWindowExW(0, L"BUTTON", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)s.fUi, TRUE);
        return h;
    };

    // Initial folder/mode: explicit --existing / --dir wins; otherwise, if the setup sits in a folder
    // that already has the engine (e.g. D:\TEST), start in "engine already exists" mode with that folder.
    std::string initDir = trimStr(existingArg);
    bool initExisting = !initDir.empty();
    if (initDir.empty()) initDir = trimStr(dirArg);
    if (!initDir.empty()) {
        initDir = absolutePath(initDir);
        if (!initExisting && !detectEngineFiles(initDir).empty()) initExisting = true;
    } else {
        std::string ed = exeDir().u8string();
        if (!detectEngineFiles(ed).empty()) { initDir = ed; initExisting = true; }
        else initDir = defaultInstallDir();
    }
    std::string initWorks = defaultWorksFor(initDir, worksArg);

    auto mkRadio = [&](const std::wstring& text, int id, bool checked) -> HWND {
        HWND h = CreateWindowExW(0, L"BUTTON", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTORADIOBUTTON,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)s.fUi, TRUE);
        if (checked) SendMessageW(h, BM_SETCHECK, BST_CHECKED, 0);
        return h;
    };

    s.hTitle = mkLabel(L"SceneForge — установка и обновление", s.fTitle);
    s.hSub = mkLabel(L"Версия " SF_VERSION L" · Новая установка или обновление папки с движком · «Обновление» ищет новую версию на GitHub", s.fUi);
    s.hRadioInstall = mkRadio(L"Установить SceneForge в выбранную папку (новая установка)", ID_RADIO_INSTALL, !initExisting);
    s.hRadioExisting = mkRadio(L"У меня уже есть движок — выбрать папку с файлами SceneForge", ID_RADIO_EXISTING, initExisting);
    s.hLblDir = mkLabel(L"Папка SceneForge:", s.fUi);
    s.hDir = mkEdit(toWide(initDir), ES_AUTOHSCROLL, s.fUi, ID_DIR, WS_EX_CLIENTEDGE);
    s.hBrowseDir = mkBtn(L"Обзор…", ID_BTN_BROWSE_DIR);
    s.hDetect = mkLabel(L"", s.fUi);
    s.hLblWorks = mkLabel(L"Папка работ ИИ:", s.fUi);
    s.hWorks = mkEdit(toWide(initWorks), ES_AUTOHSCROLL, s.fUi, ID_WORKS, WS_EX_CLIENTEDGE);
    s.hBrowseWorks = mkBtn(L"Обзор…", ID_BTN_BROWSE_WORKS);
    s.hChkRun = CreateWindowExW(0, L"BUTTON", L"Запустить SceneForge после установки", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_CHK_RUN, wc.hInstance, nullptr);
    SendMessageW(s.hChkRun, WM_SETFONT, (WPARAM)s.fUi, TRUE);
    SendMessageW(s.hChkRun, BM_SETCHECK, BST_CHECKED, 0);
    s.hInstall = mkBtn(initExisting ? L"Обновить файлы" : L"Установить", ID_BTN_INSTALL);
    s.hUpdate = mkBtn(L"Обновление", ID_BTN_UPDATE);
    s.hOpen = mkBtn(L"Открыть папку", ID_BTN_OPEN);
    EnableWindow(s.hOpen, FALSE);
    s.hClose = mkBtn(L"Закрыть", ID_BTN_CLOSE);
    s.hLog = mkEdit(L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, s.fUi, ID_LOG, WS_EX_CLIENTEDGE);
    s.hStatus = mkLabel(L"", s.fBold);
    s.hProgress = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE,
                                  0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_PROGRESS, wc.hInstance, nullptr);
    SendMessageW(s.hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

    refreshModeUi();
    layoutGui();
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

}  // namespace
#endif  // _WIN32

// ================================================================ CLI

static void printUsage(FILE* f) {
    std::fprintf(f,
        "sceneforge-setup — установщик и обновлятор SceneForge: программы, примеры, схема, документация, настройки и\n"
        "MCP-конфиги в одну папку, выбранную пользователем, плюс обновление с GitHub Releases.\n"
        "\n"
        "Использование:\n"
        "  sceneforge-setup                                  окно: «Установить» или «У меня уже есть движок» + «Обновление»\n"
        "  sceneforge-setup --dir <папка> [--works <папка>] --silent [--json] [--run]\n"
        "                                                    тихая установка/переустановка без окна\n"
        "  sceneforge-setup --existing <папка> [--works <папка>] --silent [--json] [--run]\n"
        "                                                    обновить/восстановить существующую папку с движком\n"
        "  sceneforge-setup --check-update [--json] [--update-url <url>]\n"
        "                                                    проверить, есть ли обновление на GitHub\n"
        "  sceneforge-setup --update [--dir <папка> | --existing <папка>] [--works <папка>] [--json] [--run]\n"
        "                                                    скачать и установить обновление с GitHub\n"
        "\n"
        "Опции:\n"
        "  --dir <folder>, -d <folder>      папка установки (exe, examples, schema, README.md, AGENTS.md, конфиги)\n"
        "  --existing <folder>              папка, где уже лежит движок (sceneforge.exe / sceneforge-gui.exe / …):\n"
        "                                    обновить программы и конфиги, сохранив работы и чужие файлы\n"
        "  --works <folder>, -w <folder>    папка работ ИИ (по умолчанию: прежняя из настроек папки установки,\n"
        "                                    иначе <папка установки>\\works)\n"
        "  --silent                         установить без окна и выйти (нужен --dir или --existing)\n"
        "  --json                           напечатать отчёт в JSON (--silent, --check-update, --update)\n"
        "  --run                            запустить sceneforge-gui.exe после установки/обновления\n"
        "  --no-run                         не запускать (по умолчанию в тихом режиме)\n"
        "  --check-update                   проверить обновления на GitHub и выйти (код 0 — проверка удалась)\n"
        "  --update                         скачать новый sceneforge-setup.exe из GitHub Releases и установить его\n"
        "                                    в --dir/--existing (или в папку этого сетапа, если в ней есть движок)\n"
        "  --update-url <url>               свой URL JSON последнего релиза (по умолчанию GitHub API;\n"
        "                                    также env SCENEFORGE_UPDATE_URL; репозиторий — env SCENEFORGE_UPDATE_REPO)\n"
        "  --version                        версия\n"
        "  --help, -h                       эта справка\n"
        "\n"
        "Что записывается в выбранную папку:\n"
        "  sceneforge.exe, sceneforge-mcp.exe, sceneforge-gui.exe, sceneforge-connect.exe, mcp-client.exe,\n"
        "  sceneforge-setup.exe (копия этого установщика, чтобы папка могла сама обновляться),\n"
        "  examples\\*.json, schema\\scene.schema.json, README.md, AGENTS.md,\n"
        "  sceneforge-gui.settings.json (worksDir = папка работ),\n"
        "  sceneforge-mcp.json — универсальный MCP-конфиг (блоки mcpServers и mcp) в папке установки и в папке работ,\n"
        "  mcp_servers.json (mcp-client / Claude Desktop / Cursor) и opencode.json (OpenCode).\n"
        "Существующие работы *.sfwork.json, чужие файлы и чужие MCP-конфиги не удаляются и не перезаписываются.\n"
        "Обновления: https://github.com/" SF_UPDATE_REPO "/releases (файл sceneforge-setup.exe в релизе).\n");
}

static bool isHelp(const std::string& a) { return a == "--help" || a == "-h" || a == "help" || a == "/?"; }

#ifdef _WIN32
static std::string argFromWide(const wchar_t* w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s((size_t)(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n - 1, nullptr, nullptr);
    return s;
}
#endif

int main(int argc, char** argv) {
    std::vector<std::string> args;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    ensureStdio();
    int wargc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (wargv) {
        for (int i = 0; i < wargc; i++) args.push_back(argFromWide(wargv[i]));
        LocalFree(wargv);
    } else {
        for (int i = 0; i < argc; i++) args.push_back(argv[i]);
    }
    // Remove the leftover of a previous self-update ("sceneforge-setup.exe.old" next to this exe).
    {
        std::error_code ec;
        fs::path oldp = fs::u8path(selfExePathUtf8());
        oldp.replace_filename("sceneforge-setup.exe.old");
        if (fs::exists(oldp, ec)) DeleteFileW(oldp.wstring().c_str());
    }
#else
    for (int i = 0; i < argc; i++) args.push_back(argv[i]);
    std::fprintf(stderr, "sceneforge-setup is only available on Windows\n");
    return 1;
#endif

    bool silent = false, jsonOut = false, runAfter = false, checkUpdate = false, doUpdate = false;
    std::string dirArg, worksArg, existingArg, updateUrlArg, updateRepoArg;
    for (size_t i = 1; i < args.size(); i++) {
        const std::string& a = args[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= args.size()) {
                std::fprintf(stderr, "sceneforge-setup: missing value for %s\n", name);
                std::exit(1);
            }
            return args[++i];
        };
        if (isHelp(a)) { printUsage(stdout); return 0; }
        else if (a == "--version" || a == "-V") { std::printf("SceneForge Setup " SF_VERSION "\n"); return 0; }
        else if (a == "--silent") silent = true;
        else if (a == "--json") jsonOut = true;
        else if (a == "--run") runAfter = true;
        else if (a == "--no-run") runAfter = false;
        else if (a == "--dir" || a == "-d" || a == "--target") dirArg = need("--dir");
        else if (a == "--existing") existingArg = need("--existing");
        else if (a == "--works" || a == "-w") worksArg = need("--works");
        else if (a == "--update-url") updateUrlArg = need("--update-url");
        else if (a == "--update-repo") updateRepoArg = need("--update-repo");
        else if (a == "--check-update") checkUpdate = true;
        else if (a == "--update") doUpdate = true;
        else {
            std::fprintf(stderr, "sceneforge-setup: unknown option '%s' (see --help)\n", a.c_str());
            return 1;
        }
    }

    // ---- --check-update: ask GitHub Releases and compare with SF_VERSION
    if (checkUpdate) {
        UpdateInfo info = checkForUpdate(updateUrlArg, updateRepoArg);
        if (jsonOut) {
            std::string j = updateInfoToJson(info).dump(2) + "\n";
            std::fwrite(j.data(), 1, j.size(), stdout);
            std::fflush(stdout);
        } else if (info.ok) {
            std::printf("Текущая версия: %s\n", SF_VERSION);
            std::printf("Последняя версия: %s\n", info.latestVersion.c_str());
            if (info.updateAvailable) {
                std::printf("Доступно обновление: %s", info.latestVersion.c_str());
                if (!info.asset.name.empty()) std::printf(" (%s, %zu байт)", info.asset.name.c_str(), info.asset.size);
                std::printf("\n");
                if (!info.pageUrl.empty()) std::printf("Страница релиза: %s\n", info.pageUrl.c_str());
            } else {
                std::printf("Обновлений нет: установлена последняя версия %s.\n", SF_VERSION);
            }
        } else {
            std::fprintf(stderr, "sceneforge-setup: %s\n", info.error.c_str());
        }
        return info.ok ? 0 : 1;
    }

    // ---- --update: check, download the new setup from the release, verify it and install it silently
    if (doUpdate) {
        bool useExisting = !trimStr(existingArg).empty();
        std::string targetIn = useExisting ? existingArg : dirArg;
        if (trimStr(targetIn).empty()) {
            std::string ed = exeDir().u8string();
            if (!detectEngineFiles(ed).empty()) targetIn = ed;
        }
        UpdateInfo info = checkForUpdate(updateUrlArg, updateRepoArg);
        bool ok = false, updated = false, available = false;
        std::string error, targetAbs;
        size_t downloaded = 0;
        sf::Json installReport = sf::Json::object();
        auto log = [&](const std::string& line) {
            if (!jsonOut) { std::printf("%s\n", line.c_str()); std::fflush(stdout); }
        };
        if (!info.ok) {
            error = info.error;
        } else if (trimStr(targetIn).empty()) {
            error = "не указана папка для обновления (используйте --dir <папка> или --existing <папка>)";
        } else if (useExisting && detectEngineFiles(targetIn).empty()) {
            error = "в папке '" + targetIn + "' не найдены файлы SceneForge (sceneforge.exe, sceneforge-gui.exe, sceneforge-mcp.exe…) — укажите папку с движком или используйте --dir для новой установки";
        } else {
            targetAbs = absolutePath(targetIn);
            std::string worksAbs = trimStr(worksArg).empty() ? std::string() : absolutePath(worksArg);
            if (!info.updateAvailable) {
                ok = true;
                log("Обновлений нет: установлена последняя версия " SF_VERSION ".");
            } else {
                available = true;
                log("Доступно обновление " + info.latestVersion + " (у вас " SF_VERSION ").");
                ok = installDownloadedUpdate(info, updateUrlArg, updateRepoArg, targetAbs, worksAbs, error,
                                             &installReport, &downloaded, log, nullptr);
                updated = ok;
                if (ok) log("Готово: SceneForge обновлён до версии " + info.latestVersion + " в " + targetAbs + ".");
            }
        }
        if (jsonOut) {
            sf::Json j = sf::Json::object();
            j.set("ok", ok);
            j.set("updated", updated);
            j.set("updateAvailable", available);
            j.set("currentVersion", std::string(SF_VERSION));
            j.set("latestVersion", info.latestVersion);
            j.set("downloadedBytes", (double)downloaded);
            j.set("target", targetAbs);
            j.set("error", error);
            j.set("install", installReport);
            std::string s = j.dump(2) + "\n";
            std::fwrite(s.data(), 1, s.size(), stdout);
            std::fflush(stdout);
        } else if (!ok) {
            std::fprintf(stderr, "sceneforge-setup: ошибка: %s\n", error.c_str());
        }
        if (ok && updated && runAfter) {
            std::string lerr;
            if (!launchGui(targetAbs, lerr)) {
                std::fprintf(stderr, "sceneforge-setup: не удалось запустить sceneforge-gui.exe (%s)\n", lerr.c_str());
                return 1;
            }
        }
        return ok ? 0 : 1;
    }

    // ---- silent install / refresh (--dir or --existing)
    if (silent) {
        bool useExisting = !trimStr(existingArg).empty();
        std::string targetIn = useExisting ? existingArg : dirArg;
        if (trimStr(targetIn).empty()) {
            std::fprintf(stderr, "sceneforge-setup: не указана папка установки (используйте --dir <папка> или --existing <папка>)\n");
            return 1;
        }
        InstallResult res;
        res.existingMode = useExisting;
        if (useExisting && detectEngineFiles(targetIn).empty()) {
            res.ok = false;
            res.target = targetIn;
            res.error = "в папке '" + targetIn + "' не найдены файлы SceneForge (sceneforge.exe, sceneforge-gui.exe, sceneforge-mcp.exe…) — укажите папку с движком или используйте --dir для новой установки";
            if (jsonOut) {
                std::string j = resultToJson(res).dump(2) + "\n";
                std::fwrite(j.data(), 1, j.size(), stdout);
                std::fflush(stdout);
            } else {
                std::fprintf(stderr, "sceneforge-setup: ошибка: %s\n", res.error.c_str());
            }
            return 1;
        }
        InstallCallbacks cb;
        if (!jsonOut) {
            cb.log = [](const std::string& line) {
                std::printf("%s\n", line.c_str());
                std::fflush(stdout);
            };
            cb.progress = [](int, int) {};
        }
        bool ok = installTo(targetIn, worksArg, res, cb);
        if (jsonOut) {
            std::string j = resultToJson(res).dump(2) + "\n";
            std::fwrite(j.data(), 1, j.size(), stdout);
            std::fflush(stdout);
        } else if (ok) {
            std::printf("Готово: %s\n", res.target.c_str());
            std::printf("Папка работ: %s\n", res.worksDir.c_str());
            std::printf("Универсальный MCP-конфиг: %s\n", res.universalConfig.c_str());
            std::printf("Файлов: %d, MCP-конфигов: %d\n", (int)res.files.size(), (int)res.configs.size());
        } else {
            std::fprintf(stderr, "sceneforge-setup: ошибка: %s\n", res.error.c_str());
        }
        if (ok && runAfter) {
            std::string lerr;
            if (!launchGui(res.target, lerr)) {
                std::fprintf(stderr, "sceneforge-setup: не удалось запустить sceneforge-gui.exe (%s)\n", lerr.c_str());
                return 1;
            }
        }
        return ok ? 0 : 1;
    }
    return runSetupGui(dirArg, worksArg, existingArg, updateUrlArg, updateRepoArg);
}
