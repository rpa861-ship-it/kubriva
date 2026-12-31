// SceneForge — GUI application entry point (window + OpenGL 3.3 preview, optional live MCP over stdio).
// Build target: sceneforge-gui.exe (Windows GUI subsystem: -mwindows).
#include "viewer.hpp"
#include "version.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

static std::string argFromWide(const wchar_t* w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s((size_t)(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n - 1, nullptr, nullptr);
    return s;
}

static void ensureStdio() {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == nullptr || hOut == INVALID_HANDLE_VALUE || GetFileType(hOut) == FILE_TYPE_UNKNOWN) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            freopen("CONOUT$", "w", stdout);
            freopen("CONOUT$", "w", stderr);
            freopen("CONIN$", "r", stdin);
        }
    }
}
#endif

static void printUsage(FILE* f) {
    std::fprintf(f,
        "sceneforge-gui — SceneForge: графическое окно (OpenGL 3.3) + живое MCP-управление\n"
        "\n"
        "Использование:\n"
        "  sceneforge-gui [scene.json] [options]     открыть окно (без файла откроется пример pistol.json/showcase.json)\n"
        "  sceneforge-gui --mcp [scene.json]         окно + MCP-сервер по stdio (ИИ управляет этим же живым окном)\n"
        "\n"
        "Опции:\n"
        "  --clip <name>, -c <name>   запустить клип по имени (по умолчанию timeline/autoplay)\n"
        "  --time <sec>, -t <sec>     начальное время (timeline или клипа)\n"
        "  --pause                    стартовать на паузе\n"
        "  --width <n> --height <n>   размер области просмотра (по умолчанию 1180x800)\n"
        "  --mcp                      MCP-сервер (JSON-RPC 2.0 по stdio) внутри GUI-процесса\n"
        "  --root <dir>               рабочая папка MCP (для относительных путей и --mcp)\n"
        "  --works <dir>              папка работ ИИ (переопределяет сохранённую настройку; не сохраняется)\n"
        "  --settings <file>          файл настроек с \"worksDir\" (по умолчанию sceneforge-gui.settings.json рядом с exe)\n"
        "  --open-work <id|title|file> открыть сохранённую работу ИИ при запуске (вкладка станет активной)\n"
        "  --no-works                 режим просмотра: без вкладок работ и без диалогов\n"
        "  --shot <out.png>           автоматика: кадр 3D-вьюера (OpenGL), сохранить PNG и выйти\n"
        "  --shot-window <out.png>    автоматика: снимок всего окна (вкладки работ + вьюер + статус) и выйти\n"
        "  --version                  версия\n"
        "  --help, -h                 эта справка\n"
        "\n"
        "Работы ИИ: при первом запуске выбирается папка (запоминается в настройках). Каждая работа — один файл\n"
        "<id>.sfwork.json (сцена/анимация + превью); работы показываются вкладками сверху (клик — открыть,\n"
        "кнопка «×» — удалить файл). Кнопка «×» и меню «Работы»: выбрать папку, обновить (F6), сохранить сцену\n"
        "как работу, записать MCP-конфиг, сбросить папку работ и MCP. Кнопка «Сбросить» на панели работ\n"
        "очищает выбор папки и удаляет сгенерированный универсальный MCP-конфиг sceneforge-mcp.json\n"
        "(работы не удаляются) и возвращает режим просмотра с кнопкой «Выбрать папку…».\n"
        "В выбранной папке работ автоматически создаётся универсальный MCP-конфиг sceneforge-mcp.json:\n"
        "блок «mcpServers» (mcp-client.exe, Claude Desktop, Cursor) и блок «mcp» (OpenCode) с\n"
        "«sceneforge-mcp.exe --root <проект> --works <папка работ>».\n"
        "Если папка недоступна — предлагается выбрать другую или работать в режиме просмотра.\n"
        "В --mcp/--shot диалоги не показываются: без настроек окно стартует в режиме просмотра.\n"
        "\n"
        "В окне: мышь — орбита/пан/зум; Space — пауза, R — рестарт, 0..9 — клипы, Home — сброс камеры,\n"
        "F — вписать сцену, Ctrl+O — открыть, F5 — перезагрузить, Ctrl+S — рендер PNG (софтверный рендерер),\n"
        "Ctrl+E — экспорт GLB, F1 — подсказка. Файл сцены можно перетащить в окно.\n"
        "\n"
        "MCP-инструменты: 12 общих (sceneforge_docs, sceneforge_schema, sceneforge_new_scene, sceneforge_validate,\n"
        "sceneforge_describe, sceneforge_render, sceneforge_render_frames, sceneforge_export_glb,\n"
        "sceneforge_save_work, sceneforge_list_works, sceneforge_load_work, sceneforge_delete_work)\n"
        "и 6 GUI-инструментов: sceneforge_gui_open, sceneforge_gui_control, sceneforge_gui_state,\n"
        "sceneforge_gui_screenshot, sceneforge_gui_render, sceneforge_gui_works.\n");
}

static bool isHelp(const std::string& a) { return a == "--help" || a == "-h" || a == "help" || a == "/?"; }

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
#else
    for (int i = 0; i < argc; i++) args.push_back(argv[i]);
    std::fprintf(stderr, "sceneforge-gui is only available on Windows\n");
    return 1;
#endif

    sf::GuiOptions o;
    bool showHelp = false, showVersion = false;
    for (size_t i = 1; i < args.size(); i++) {
        const std::string& a = args[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= args.size()) { std::fprintf(stderr, "sceneforge-gui: missing value for %s\n", name); std::exit(1); }
            return args[++i];
        };
        if (isHelp(a)) showHelp = true;
        else if (a == "--version" || a == "-V") showVersion = true;
        else if (a == "--mcp") o.mcp = true;
        else if (a == "--pause") o.pause = true;
        else if (a == "--root" || a == "-r") o.root = need("--root");
        else if (a == "--works" || a == "-w") o.worksDir = need("--works");
        else if (a == "--settings") o.settingsPath = need("--settings");
        else if (a == "--open-work") o.openWork = need("--open-work");
        else if (a == "--no-works") o.noWorks = true;
        else if (a == "--clip" || a == "-c") o.clip = need("--clip");
        else if (a == "--time" || a == "-t") { o.time = std::atof(need("--time").c_str()); o.timeSet = 1; }
        else if (a == "--width") o.width = std::atoi(need("--width").c_str());
        else if (a == "--height") o.height = std::atoi(need("--height").c_str());
        else if (a == "--shot") { o.shotPath = need("--shot"); o.noDialogs = true; }
        else if (a == "--shot-window") { o.windowShotPath = need("--shot-window"); o.noDialogs = true; }
        else if (!a.empty() && a[0] == '-' && a != "-") {
            std::fprintf(stderr, "sceneforge-gui: unknown option '%s' (see --help)\n", a.c_str());
            return 1;
        } else {
            if (!o.scenePath.empty()) { std::fprintf(stderr, "sceneforge-gui: more than one scene file given ('%s')\n", a.c_str()); return 1; }
            o.scenePath = a;
        }
    }
    if (showHelp) { printUsage(stdout); return 0; }
    if (showVersion) { std::printf("SceneForge GUI " SF_VERSION "\n"); return 0; }
    if (o.width < 320) o.width = 1180;
    if (o.height < 240) o.height = 800;
    return sf::runGui(o);
}
