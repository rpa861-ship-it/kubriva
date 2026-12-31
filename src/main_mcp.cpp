// Kubriva — headless MCP application (no window, no OpenGL, stdio JSON-RPC only).
// Build target: kubriva-mcp.exe
#include "mcp.hpp"
#include "works.hpp"
#include "json.hpp"
#include "version.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace sf;

static void printUsage(FILE* f) {
    std::fprintf(f,
        "kubriva-mcp — Kubriva MCP-сервер (headless: без окна и OpenGL)\n"
        "\n"
        "Использование:\n"
        "  kubriva-mcp [--root <dir>] [--works <dir>]   запустить MCP-сервер (JSON-RPC 2.0 по stdio)\n"
        "      --root <dir>                  рабочая папка для относительных путей (по умолчанию текущая)\n"
        "      --works <dir>                 папка работ ИИ (по умолчанию: env KUBRIVA_WORKS, затем\n"
        "                                    kubriva-gui.settings.json рядом с exe — та же, что выбрана в GUI)\n"
        "      --settings <file>             файл настроек с \"worksDir\" (по умолчанию kubriva-gui.settings.json)\n"
        "  kubriva-mcp --list-tools       напечатать список инструментов и выйти\n"
        "  kubriva-mcp --check            самопроверка (initialize + tools/list) без stdio\n"
        "  kubriva-mcp --version          версия\n"
        "  kubriva-mcp --help             эта справка\n"
        "\n"
        "Инструменты: kubriva_docs, kubriva_schema, kubriva_new_scene, kubriva_validate,\n"
        "kubriva_describe, kubriva_render, kubriva_render_frames, kubriva_export_glb,\n"
        "kubriva_save_work, kubriva_list_works, kubriva_load_work, kubriva_view_work,\n"
        "kubriva_delete_work.\n"
        "Ресурсы: kubriva://guide, kubriva://schema, kubriva://works, kubriva://works/<id>.\n"
        "\n"
        "Работа ИИ = один файл <id>.sfwork.json в папке работ (сцена + миниатюра). kubriva_save_work\n"
        "сохраняет сцену/анимацию, kubriva_list_works / kubriva_load_work / kubriva_delete_work\n"
        "управляют работами; в kubriva-gui.exe они показываются вкладками с превью.\n"
        "\n"
        "Пример подключения (MCP-клиент): command = путь к kubriva-mcp.exe, args = [\"--root\", <папка проекта>].\n");
}

static bool isHelp(const std::string& a) { return a == "--help" || a == "-h" || a == "help" || a == "/?"; }

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::string root, works, settings;
    bool worksSet = false;
    enum class Mode { Serve, ListTools, Check, Help, Version } mode = Mode::Serve;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--root" || a == "-r") {
            if (i + 1 >= argc) { std::fprintf(stderr, "kubriva-mcp: missing value for %s\n", a.c_str()); return 1; }
            root = argv[++i];
        } else if (a == "--works" || a == "-w") {
            if (i + 1 >= argc) { std::fprintf(stderr, "kubriva-mcp: missing value for %s\n", a.c_str()); return 1; }
            works = argv[++i];
            worksSet = true;
        } else if (a == "--settings") {
            if (i + 1 >= argc) { std::fprintf(stderr, "kubriva-mcp: missing value for %s\n", a.c_str()); return 1; }
            settings = argv[++i];
            worksSet = true;
        } else if (a == "--list-tools") mode = Mode::ListTools;
        else if (a == "--check") mode = Mode::Check;
        else if (a == "--version" || a == "-V") mode = Mode::Version;
        else if (isHelp(a)) mode = Mode::Help;
        else {
            std::fprintf(stderr, "kubriva-mcp: unknown option '%s' (see --help)\n", a.c_str());
            return 1;
        }
    }
    if (mode == Mode::Help) { printUsage(stdout); return 0; }
    if (mode == Mode::Version) { std::printf("Kubriva MCP " SF_VERSION " (headless)\n"); return 0; }
    if (worksSet) mcpSetWorksDir(worksResolveDir(works, settings));
    if (mode == Mode::ListTools) {
        Json res = mcpListTools(root, nullptr);
        const Json* tools = res.get("tools");
        int n = 0;
        if (tools && tools->isArray()) {
            for (const Json& t : tools->arr) {
                const Json* name = t.get("name");
                const Json* desc = t.get("description");
                if (!name || !name->isString()) continue;
                std::string d = (desc && desc->isString()) ? desc->str : "";
                size_t dot = d.find(". ");
                if (dot != std::string::npos) d = d.substr(0, dot + 1);
                std::printf("%s — %s\n", name->str.c_str(), d.c_str());
                n++;
            }
        }
        std::printf("Total: %d tool(s)\n", n);
        return n > 0 ? 0 : 1;
    }
    if (mode == Mode::Check) {
        Json init = mcpInitialize("2025-06-18", nullptr);
        Json list = mcpListTools(root, nullptr);
        const Json* tools = list.get("tools");
        const Json* info = init.get("serverInfo");
        int n = (tools && tools->isArray()) ? (int)tools->arr.size() : 0;
        bool ok = info && info->get("name") && info->get("name")->isString() && init.get("capabilities") && n >= 8;
        std::printf("%s: headless MCP server '%s' %s, %d tool(s), protocol %s\n", ok ? "OK" : "FAIL",
                    (info && info->get("name")) ? info->get("name")->str.c_str() : "?",
                    (info && info->get("version")) ? info->get("version")->str.c_str() : "?",
                    n, (init.get("protocolVersion") && init.get("protocolVersion")->isString()) ? init.get("protocolVersion")->str.c_str() : "?");
        return ok ? 0 : 1;
    }
    return runMcpServer(root, nullptr);
}
