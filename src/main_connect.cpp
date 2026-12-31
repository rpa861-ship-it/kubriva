// SceneForge Connect — entry point: starts the local MCP HTTP server + public tunnel and shows
// everything needed to connect SceneForge to Claude (phone/web) as a custom connector.
// Build target: sceneforge-connect.exe (Windows GUI subsystem, -mwindows; --console works from terminals).
#include "connect.hpp"
#include "http_mcp.hpp"
#include "mcp.hpp"
#include "works.hpp"
#include "qrcode.hpp"
#include "version.hpp"
#include "tunnel.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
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

// Project root: parent of build\ when it looks like the SceneForge project (has examples\ or schema\), else exe dir.
std::string defaultRoot() {
    std::string dir = exeDirUtf8();
    if (dir.empty()) return ".";
    std::wstring w = toWide(dir);
    size_t slash = w.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        std::wstring parent = w.substr(0, slash);
        if (dirExistsW(parent + L"\\examples") || dirExistsW(parent + L"\\schema")) return argFromWide(parent.c_str());
    }
    return dir;
}

std::string generateToken() {
    unsigned char buf[16];
    bool ok = false;
#ifdef _WIN32
    ok = BCryptGenRandom(nullptr, buf, (ULONG)sizeof(buf), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#endif
    if (!ok) {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        unsigned long long x = (unsigned long long)q.QuadPart ^ GetTickCount64() ^ 0x9E3779B97F4A7C15ull;
        for (int i = 0; i < 16; i++) {
            x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
            buf[i] = (unsigned char)((x * 2685821657736338717ull) >> 56);
        }
    }
    static const char* hex = "0123456789abcdef";
    std::string t;
    t.reserve(32);
    for (int i = 0; i < 16; i++) {
        t += hex[(buf[i] >> 4) & 0xF];
        t += hex[buf[i] & 0xF];
    }
    return t;
}

void printUsage(FILE* f) {
    std::fprintf(f,
        "sceneforge-connect — публичный MCP-коннектор SceneForge для Claude (телефон/веб) и других remote-MCP клиентов\n"
        "\n"
        "Программа сама поднимает локальный MCP-сервер (Streamable HTTP), публичный HTTPS-туннель и показывает\n"
        "готовый URL, QR-код и пошаговую инструкцию для добавления кастомного коннектора в Claude.\n"
        "\n"
        "Использование:\n"
        "  sceneforge-connect [options]            открыть окно (URL, QR, кнопки копирования, инструкция, статистика)\n"
        "  sceneforge-connect --console [options]  без окна: печатает MCP_URL=..., HELPER_URL=..., READY и ждёт EOF stdin\n"
        "  sceneforge-connect --qr <text>          напечатать QR-код (ASCII) для текста и выйти\n"
        "  sceneforge-connect --version | --help\n"
        "\n"
        "Опции:\n"
        "  --port <n>            локальный порт (по умолчанию 18765; при занятости берётся следующий свободный)\n"
        "  --root <dir>          рабочая папка MCP-инструментов (по умолчанию корень проекта рядом с build\\)\n"
        "  --works <dir>         папка работ ИИ для sceneforge_save_work/list/delete (по умолчанию: env SCENEFORGE_WORKS,\n"
        "                        затем sceneforge-gui.settings.json — та же папка, что выбрана в sceneforge-gui.exe)\n"
        "  --settings <file>     файл настроек с \"worksDir\" (по умолчанию sceneforge-gui.settings.json)\n"
        "  --token <str>         свой секретный токен (8..64 символа [A-Za-z0-9_-]); по умолчанию случайные 128 бит\n"
        "  --tunnel <name>       auto (по умолчанию: ssh localhost.run, при неудаче cloudflared) | cloudflared | ssh | none\n"
        "  --no-tunnel           не поднимать туннель (то же, что --tunnel none): только локальный URL\n"
        "  --cloudflared <path>  путь к cloudflared.exe (по умолчанию D:\\AI\\tools\\cloudflared\\cloudflared.exe)\n"
        "  --ssh <path>          путь к ssh.exe (по умолчанию системный OpenSSH)\n"
        "  --console             консольный режим (для скриптов и тестов)\n"
        "  --qr <text>           отладочный вывод QR-кода\n"
        "  --version             версия\n"
        "  --help, -h            эта справка\n"
        "\n"
        "HTTP-сервер слушает только 127.0.0.1 и доступен из интернета через туннель:\n"
        "  POST /<token>/mcp     MCP Streamable HTTP (JSON-RPC 2.0, stateless; без OAuth, секрет — в пути)\n"
        "  GET  /<token>/        мобильная страница с кнопкой «Скопировать URL для Claude»\n"
        "  GET  /                нейтральная страница без токена\n"
        "  GET  /healthz         проверка живости (ok)\n"
        "\n"
        "В окне: «Копировать URL», «Открыть тест-страницу», «Перезапустить туннель», QR-код на страницу-помощник.\n"
        "Ссылка содержит секретный токен и меняется при каждом запуске. В remote-режиме рендеры автоматически\n"
        "уменьшаются (до 480 px, ssaa=1), чтобы результат укладывался в лимит Claude ~150 000 символов.\n");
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

    ConnectOptions o;
    bool showHelp = false, showVersion = false;
    std::string qrText;
    bool qrMode = false;
    bool rootSet = false;
    std::string worksDirArg, settingsArg;
    bool worksSet = false;

    for (size_t i = 1; i < args.size(); i++) {
        const std::string& a = args[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= args.size()) {
                std::fprintf(stderr, "sceneforge-connect: missing value for %s\n", name);
                std::exit(1);
            }
            return args[++i];
        };
        if (a == "--help" || a == "-h" || a == "help" || a == "/?" || a == "-?") showHelp = true;
        else if (a == "--version" || a == "-V" || a == "version") showVersion = true;
        else if (a == "--console") o.console = true;
        else if (a == "--qr") { qrText = need("--qr"); qrMode = true; }
        else if (a == "--port") {
            std::string v = need("--port");
            char* end = nullptr;
            long p = std::strtol(v.c_str(), &end, 10);
            if (end == v.c_str() || *end != '\0' || p < 0 || p > 65535) {
                std::fprintf(stderr, "sceneforge-connect: invalid --port '%s' (expected 0..65535)\n", v.c_str());
                return 1;
            }
            o.port = (int)p;
        }
        else if (a == "--root" || a == "-r") { o.root = need("--root"); rootSet = true; }
        else if (a == "--works" || a == "-w") { worksDirArg = need("--works"); worksSet = true; }
        else if (a == "--settings") { settingsArg = need("--settings"); worksSet = true; }
        else if (a == "--token") o.token = need("--token");
        else if (a == "--tunnel") o.provider = need("--tunnel");
        else if (a == "--no-tunnel") o.provider = "none";
        else if (a == "--cloudflared") o.cloudflaredPath = need("--cloudflared");
        else if (a == "--ssh") o.sshPath = need("--ssh");
        else if (!a.empty() && a[0] == '-' && a != "-") {
            std::fprintf(stderr, "sceneforge-connect: unknown option '%s' (see --help)\n", a.c_str());
            return 1;
        } else {
            std::fprintf(stderr, "sceneforge-connect: unexpected argument '%s' (see --help)\n", a.c_str());
            return 1;
        }
    }

    if (showHelp) { printUsage(stdout); return 0; }
    if (showVersion) { std::printf("SceneForge Connect " SF_VERSION "\n"); return 0; }

    if (qrMode) {
        QrCode qr;
        if (!qrEncode(qrText, qr)) {
            std::fprintf(stderr, "sceneforge-connect: text too long for QR (max 213 bytes, version 10-M)\n");
            return 1;
        }
        std::string ascii = qrToAscii(qr, 4);
        std::fwrite(ascii.data(), 1, ascii.size(), stdout);
        std::fflush(stdout);
        return 0;
    }

    if (o.token.empty()) {
#ifdef _WIN32
        o.token = generateToken();
#else
        o.token = "00000000000000000000000000000000";
#endif
    } else if (!httpTokenValid(o.token)) {
        std::fprintf(stderr, "sceneforge-connect: invalid --token (use 8..64 characters: letters, digits, '_' or '-')\n");
        return 1;
    }
    if (o.provider != "auto" && o.provider != "cloudflared" && o.provider != "ssh" && o.provider != "none") {
        std::fprintf(stderr, "sceneforge-connect: invalid --tunnel '%s' (expected: auto, cloudflared, ssh, none)\n", o.provider.c_str());
        return 1;
    }
    if (!rootSet || o.root.empty()) o.root = defaultRoot();
    if (o.root.empty()) o.root = ".";
    if (worksSet) sf::mcpSetWorksDir(sf::worksResolveDir(worksDirArg, settingsArg));

    if (o.console) return sf::runConnectConsole(o);
    return sf::runConnectGui(o);
}
