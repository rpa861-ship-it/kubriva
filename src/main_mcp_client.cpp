// MCP Client — entry point (universal MCP client: GUI by default, CLI subcommands; config is "mcpServers" JSON).
// Build target: mcp-client.exe (Windows GUI subsystem, -mwindows; CLI stdout/stderr work when redirected or from a terminal).
#include "mcp_client.hpp"
#include "version.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace sf {
namespace {

std::string argFromWide(const wchar_t* w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s((size_t)(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n - 1, nullptr, nullptr);
    return s;
}

std::wstring toWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

bool dirExistsW(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool fileExistsW(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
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

std::string exeDirUtf8() {
    wchar_t buf[4096];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= (DWORD)(sizeof(buf) / sizeof(buf[0]))) return std::string();
    std::wstring p(buf, n);
    size_t slash = p.find_last_of(L"\\/");
    if (slash != std::wstring::npos) p.resize(slash);
    return argFromWide(p.c_str());
}

// Default config: ./mcp_servers.json if present, else <project root>/mcp_servers.json (parent of build\), else exe dir.
std::string defaultConfigPath() {
    wchar_t cwd[4096];
    DWORD cn = GetCurrentDirectoryW((DWORD)(sizeof(cwd) / sizeof(cwd[0])), cwd);
    if (cn > 0 && cn < (DWORD)(sizeof(cwd) / sizeof(cwd[0]))) {
        std::wstring c = std::wstring(cwd) + L"\\mcp_servers.json";
        if (fileExistsW(c)) return argFromWide(c.c_str());
    }
    std::string dir = exeDirUtf8();
    if (dir.empty()) return "mcp_servers.json";
    std::wstring w = toWide(dir);
    size_t slash = w.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        std::wstring parent = w.substr(0, slash);
        if (dirExistsW(parent + L"\\examples") || dirExistsW(parent + L"\\schema")) {
            return argFromWide((parent + L"\\mcp_servers.json").c_str());
        }
    }
    return argFromWide((w + L"\\mcp_servers.json").c_str());
}

void printUsage(FILE* f) {
    std::fprintf(f,
        "MCP Client — универсальный MCP-клиент: Streamable HTTP (url) и stdio (command) по JSON-конфигу.\n"
        "\n"
        "Использование:\n"
        "  mcp-client [--config <file>] [--width N --height N] [--shot out.png]   открыть окно (GUI)\n"
        "  mcp-client [--config <file>] --list            список серверов из конфига\n"
        "  mcp-client [--config <file>] --info <server>   подключиться и показать serverInfo/capabilities\n"
        "  mcp-client [--config <file>] --tools <server>  список инструментов сервера\n"
        "  mcp-client [--config <file>] --call <server> <tool> [--args '<json>' | --args-file <file>] [--out <dir>]\n"
        "  mcp-client [--config <file>] --read <server> <uri>\n"
        "  mcp-client [--config <file>] --resources <server>\n"
        "  mcp-client [--config <file>] --prompts <server>\n"
        "  mcp-client [--config <file>] --prompt <server> <name> [--args '<json>']\n"
        "  mcp-client [--config <file>] --ping <server>\n"
        "  mcp-client [--config <file>] --check           проверить конфиг\n"
        "  mcp-client --png-info <file.png>               размер PNG (проверка декодера)\n"
        "\n"
        "Конфиг (как в Claude / Cursor / других MCP-клиентах):\n"
        "  {\n"
        "    \"mcpServers\": {\n"
        "      \"sceneforge\": { \"url\": \"https://<туннель>.app.lhr.life/<токен>/mcp\" },\n"
        "      \"sceneforge-local\": {\n"
        "        \"command\": \"D:\\\\AI\\\\projects\\\\sceneforge\\\\build\\\\sceneforge-mcp.exe\",\n"
        "        \"args\": [\"--root\", \"D:\\\\AI\\\\projects\\\\sceneforge\"]\n"
        "      }\n"
        "    }\n"
        "  }\n"
        "Также понимается формат OpenCode (\"mcp\": { \"name\": { \"type\": \"remote\"|\"local\", ... } }).\n"
        "Поля сервера: url; command + args; env/environment; cwd; headers (Header: value); token (Bearer); timeout (сек).\n"
        "По умолчанию конфиг: ./mcp_servers.json, иначе <корень проекта>\\mcp_servers.json.\n"
        "\n"
        "Опции:\n"
        "  --config, -c <file>   путь к JSON-конфигу\n"
        "  --args <json>         аргументы инструмента (объект JSON), по умолчанию {}\n"
        "  --args-file <file>    аргументы инструмента из файла\n"
        "  --out <dir>           сохранять изображения из ответа (image_1.png, image_2.png, ...)\n"
        "  --json                выводить сырой JSON (для --list/--info/--tools/--call/...)\n"
        "  --timeout <sec>       переопределить таймаут сервера (1..3600)\n"
        "  --width/--height <n>  размер окна GUI\n"
        "  --shot <out.png>      GUI: снять скриншот окна в PNG и выйти\n"
        "  --shot-delay <ms>     GUI: задержка перед скриншотом (по умолчанию 900 мс)\n"
        "  --connect <server>    GUI: автоматически подключиться к серверу при запуске ('*' — первый)\n"
        "  --run <tool>          GUI: после подключения выбрать инструмент и вызвать его с --args\n"
        "  --version             версия\n"
        "  --help, -h            эта справка\n");
}

}  // namespace
}  // namespace sf

int main(int argc, char** argv) {
    using namespace sf;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    ensureStdio();
#endif
    std::vector<std::string> args;
#ifdef _WIN32
    int wargc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (wargv) {
        for (int i = 0; i < wargc; i++) args.push_back(argFromWide(wargv[i]));
        LocalFree(wargv);
    } else {
        for (int i = 0; i < argc; i++) args.push_back(argv[i]);
    }
#else
    for (int i = 0; i < argc; i++) args.push_back(argv[i]);
#endif

    McpClientOptions o;
    bool showHelp = false, showVersion = false;
    for (size_t i = 1; i < args.size(); i++) {
        const std::string& a = args[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= args.size()) {
                std::fprintf(stderr, "mcp-client: missing value for %s\n", name);
                std::exit(2);
            }
            return args[++i];
        };
        auto setMode = [&](const std::string& m) -> bool {
            if (!o.mode.empty() && o.mode != m) {
                std::fprintf(stderr, "mcp-client: only one command at a time ('%s' and '%s')\n", o.mode.c_str(), m.c_str());
                std::exit(2);
            }
            o.mode = m;
            return true;
        };
        if (a == "--help" || a == "-h" || a == "help" || a == "/?" || a == "-?") showHelp = true;
        else if (a == "--version" || a == "-V" || a == "version") showVersion = true;
        else if (a == "--gui") { /* default mode */ }
        else if (a == "--config" || a == "-c") o.configPath = need("--config");
        else if (a == "--list") setMode("list");
        else if (a == "--check" || a == "--check-config" || a == "--validate") setMode("check");
        else if (a == "--info") { setMode("info"); o.server = need("--info"); }
        else if (a == "--tools") { setMode("tools"); o.server = need("--tools"); }
        else if (a == "--resources") { setMode("resources"); o.server = need("--resources"); }
        else if (a == "--prompts") { setMode("prompts"); o.server = need("--prompts"); }
        else if (a == "--ping") { setMode("ping"); o.server = need("--ping"); }
        else if (a == "--call") {
            setMode("call");
            o.server = need("--call");
            if (i + 1 >= args.size()) { std::fprintf(stderr, "mcp-client: --call requires <server> <tool>\n"); return 2; }
            o.tool = args[++i];
        }
        else if (a == "--read") {
            setMode("read");
            o.server = need("--read");
            if (i + 1 >= args.size()) { std::fprintf(stderr, "mcp-client: --read requires <server> <uri>\n"); return 2; }
            o.uri = args[++i];
        }
        else if (a == "--prompt") {
            setMode("prompt");
            o.server = need("--prompt");
            if (i + 1 >= args.size()) { std::fprintf(stderr, "mcp-client: --prompt requires <server> <name>\n"); return 2; }
            o.name = args[++i];
        }
        else if (a == "--args") o.argsJson = need("--args");
        else if (a == "--args-file") o.argsFile = need("--args-file");
        else if (a == "--out") o.outDir = need("--out");
        else if (a == "--json") o.json = true;
        else if (a == "--timeout") {
            std::string v = need("--timeout");
            char* end = nullptr;
            long t = std::strtol(v.c_str(), &end, 10);
            if (end == v.c_str() || *end != '\0' || t < 1 || t > 3600) {
                std::fprintf(stderr, "mcp-client: invalid --timeout '%s' (expected 1..3600)\n", v.c_str());
                return 2;
            }
            o.timeoutOverride = (int)t;
        }
        else if (a == "--png-info") { setMode("png-info"); o.file = need("--png-info"); }
        else if (a == "--shot") o.shotPath = need("--shot");
        else if (a == "--shot-delay") {
            std::string v = need("--shot-delay");
            o.shotDelayMs = std::atoi(v.c_str());
            if (o.shotDelayMs < 0 || o.shotDelayMs > 600000) { std::fprintf(stderr, "mcp-client: invalid --shot-delay '%s'\n", v.c_str()); return 2; }
        }
        else if (a == "--connect") o.autoConnect = need("--connect");
        else if (a == "--run") o.autoTool = need("--run");
        else if (a == "--width") {
            std::string v = need("--width");
            o.width = std::atoi(v.c_str());
            if (o.width < 600) { std::fprintf(stderr, "mcp-client: invalid --width '%s' (min 600)\n", v.c_str()); return 2; }
        }
        else if (a == "--height") {
            std::string v = need("--height");
            o.height = std::atoi(v.c_str());
            if (o.height < 420) { std::fprintf(stderr, "mcp-client: invalid --height '%s' (min 420)\n", v.c_str()); return 2; }
        }
        else if (!a.empty() && a[0] == '-' && a != "-") {
            std::fprintf(stderr, "mcp-client: unknown option '%s' (see --help)\n", a.c_str());
            return 2;
        } else {
            std::fprintf(stderr, "mcp-client: unexpected argument '%s' (see --help)\n", a.c_str());
            return 2;
        }
    }

    if (showHelp) { printUsage(stdout); return 0; }
    if (showVersion) { std::printf("MCP Client " SF_VERSION "\n"); return 0; }
    if (o.configPath.empty()) o.configPath = defaultConfigPath();

    if (o.mode.empty()) return runMcpClientGui(o);
    return runMcpClientCli(o);
}
