# SceneForge — руководство для ИИ-агентов

Ты создаёшь 3D-сцены и анимации **декларативно**: пишешь только JSON-описание сцены, а движок SceneForge
сам валидирует его, рендерит PNG, показывает интерактивно и экспортирует в `.glb`. Код движка писать не нужно.

## Главный цикл работы

1. **Прочитай формат**: MCP-ресурс `sceneforge://guide` / инструмент `sceneforge_docs` или этот файл.
2. **Возьми шаблон**: `sceneforge_new_scene` (`basic`, `product`, `animation`, `empty`) — или CLI `sceneforge new <template> -o scene.json`.
3. **Меняй JSON**: узлы, меши, материалы, свет, камеру, анимации.
4. **Проверь**: `sceneforge_validate` — исправь **все** ошибки (ERROR). Предупреждения (WARN) можно оставить.
   Ошибки содержат точный путь (`nodes[2].material.roughnes`) и подсказку `did you mean 'roughness'?`.
5. **Посмотри глазами**: `sceneforge_render` возвращает PNG-картинку — проверь кадр, композицию, свет, материалы.
6. **Проверь анимацию**: `sceneforge_render_frames` с массивом моментов времени (до 12 кадров за вызов).
7. **Экспорт** (по запросу): `sceneforge_export_glb` — бинарный glTF 2.0 для Blender / Three.js / Unity.
8. **Сохрани работу** (если сцена/анимация готова и нужна пользователю): `sceneforge_save_work` — один файл
   `<id>.sfwork.json` в папке работ; он появится вкладкой с превью в окне SceneForge и как ресурс
   `sceneforge://works/<id>`. list/load/delete — `sceneforge_list_works` / `sceneforge_load_work` / `sceneforge_delete_work`.

> Никогда не сдавай сцену, не увидев рендер. Один-два цикла «отрендерил → поправил» дают качественный результат.

## Шесть программ: headless для ИИ, окно для человека (и ИИ), коннектор, MCP-клиент и установщик

| Программа | Что это | Когда использовать |
|---|---|---|
| `build\sceneforge-mcp.exe` | **Полностью headless** MCP-сервер: без окна, без OpenGL (только `KERNEL32`/`msvcrt`). Запуск без аргументов — stdio JSON-RPC сервер (13 инструментов: 8 авторских + 5 инструментов работ); опции `--root <dir>`, `--works <dir>`, `--settings <file>`, `--list-tools`, `--check`, `--version`, `--help`. | ИИ строит/валидирует/рендерит сцены автономно, в фоне, на сервере, без GUI; сохраняет готовые работы в папку работ. |
| `build\sceneforge-gui.exe` | **Графическое приложение** (Win32 + OpenGL 3.3): окно, меню File/View/Animation/Работы/Help, статусная строка, орбитальная камера, клипы/timeline, drag&drop, `File > Render PNG` (софтверный рендерер), `File > Export GLB`, панель работ ИИ вкладками (превью, название, «×» — удалить файл), кнопка «Сбросить» на панели работ (забыть папку и удалить сгенерированный `sceneforge-mcp.json`), универсальный MCP-конфиг `sceneforge-mcp.json` в выбранной папке работ. С флагом `--mcp` — то же живое окно управляется ИИ по MCP (stdio). | Человек смотрит сцену вживую и открывает работы ИИ вкладками; ИИ может открыть сцену в этом окне, покрутить камеру/время, снять скриншот, сохранить/открыть/удалить работу. |
| `build\sceneforge-connect.exe` | **Публичный MCP-коннектор для Claude с телефона/веба**: окно с HTTPS URL, «Копировать URL», QR, инструкцией и статистикой; локальный Streamable HTTP MCP (`127.0.0.1`, `/<token>/mcp`) + туннель (auto: SSH `localhost.run`, резервно `cloudflared`). Флаги: `--console`, `--no-tunnel`, `--tunnel auto\|ssh\|cloudflared\|none`, `--port`, `--token`, `--root`, `--works`, `--settings`, `--qr <text>`. | Человек подключает SceneForge как custom connector в Claude на телефоне или в вебе. В remote-режиме рендеры автоматически уменьшаются (480 px, ≤ 172800 px на вызов, `ssaa=1`, ответ ≤ ~140k символов); работы ИИ тоже доступны. |
| `build\mcp-client.exe` | **Универсальный MCP-клиент** (не только для SceneForge): конфиг `mcpServers` (Claude Desktop/Cursor: `url` или `command`+`args`) и `mcp` (OpenCode), remote Streamable HTTP/HTTPS (WinHTTP/Schannel, SSE, сессии, `headers`, `token`, `timeout`) и локальный stdio. CLI: `--list`, `--check`, `--info <s>`, `--tools <s>`, `--resources <s>`, `--read <s> <uri>`, `--prompts <s>`, `--prompt <s> <name>`, `--ping <s>`, `--call <s> <tool> [--args JSON \| --args-file f] [--out dir] [--json]`, `--png-info <file>`, `--config <file>`. Без команд — окно Win32 (серверы, редактор конфига, инструменты, аргументы по `inputSchema`, ответ, превью PNG). | Человек или скрипт подключается к любому MCP-серверу (локальному `sceneforge-mcp.exe`, туннелю `sceneforge-connect.exe` или стороннему) и вызывает инструменты, читает ресурсы/промпты, смотрит PNG. Конфиг по умолчанию — `mcp_servers.json` в корне проекта. |
| `build\sceneforge.exe` | CLI-компиляция всего (`validate/info/render/export/new/view/work/mcp`). | Скрипты, отладка, обратная совместимость. |
| `build\sceneforge-setup.exe` | **Отдельный автономный установщик** (Win32-окно или `--silent`): внутри RCDATA-ресурсы — все 5 программ, `examples\*.json`, `schema\scene.schema.json`, `README.md`, `AGENTS.md` (~11 МБ). Выбирает папку установки и папку работ и записывает туда всё сразу: программы, примеры, схему, документацию, `sceneforge-gui.settings.json`, универсальный `sceneforge-mcp.json` (в папку установки и в папку работ), `mcp_servers.json` (mcp-client / Claude Desktop / Cursor), `opencode.json` (OpenCode), создаёт папку работ. CLI: `--dir <папка> [--works <папка>] --silent [--json] [--run]`, `--existing <папка> [--works <папка>] --silent [--json] [--run]`, `--check-update [--json] [--update-url <url>]`, `--update [--dir <папка> | --existing <папка>] [--works <папка>] [--json] [--run]`, `--version`, `--help`. | Развернуть SceneForge в любую выбранную пользователем папку одним файлом — со всеми MCP-конфигами и готовыми настройками; обновить/переустановить существующую папку с движком, сохранив работы; кнопка «Обновление» / `--update` скачивает новый `sceneforge-setup.exe` из GitHub Releases (репозиторий `rpa861-ship-it/sceneforge`, `SF_UPDATE_REPO` в `src\version.hpp`). |

**Установщик/обновлятор (`sceneforge-setup.exe`).** Без аргументов открывает окно с выбором режима:
радиокнопка «Установить SceneForge в выбранную папку (новая установка)» или «У меня уже есть движок — выбрать
папку с файлами SceneForge» (тогда строка «Движок найден: …» и главная кнопка «Обновить файлы»); поля «Папка
SceneForge» и «Папка работ ИИ» (по умолчанию `<dir>\works` или прежняя из `<dir>\sceneforge-gui.settings.json`),
галочка «Запустить SceneForge после установки», кнопки «Обзор…», «Установить»/«Обновить файлы», **«Обновление»**
(проверка GitHub Releases в фоновом потоке, подтверждение, прогресс, журнал), «Открыть папку», «Закрыть»,
журнал и прогресс-бар. Если сетап лежит в папке, где уже есть движок (например `D:\TEST`), окно сразу
открывается в режиме «уже есть» с этой папкой; `--existing <папка>` открывает окно в этом режиме принудительно.
Тихий режим: `sceneforge-setup --dir <папка> [--works <папка>] --silent [--json] [--run]` или
`sceneforge-setup --existing <папка> [--works <папка>] --silent [--json] [--run]` (без папки — exit 1; для
`--existing` папка без файлов SceneForge — exit 1 и ничего не пишется; `--json` — отчёт `{ok, error, target,
worksDir, settings, settingsPreserved, mcpConfig, targetMcpConfig, mcpServersConfig, opencodeConfig,
mcpConfigs[], files[], skipped[], mode, engineFiles[], setupCopy, setupCopyError}`).
После установки сетап копирует себя в `<dir>\sceneforge-setup.exe` (в `files[]` не входит), чтобы папка могла
обновляться сама.
**Обновления:** `--check-update [--json]` запрашивает `https://api.github.com/repos/rpa861-ship-it/sceneforge/releases/latest`
(WinHTTP, редиректы; `--update-url <url>` / env `SCENEFORGE_UPDATE_URL`, `--update-repo <owner/repo>` / env
`SCENEFORGE_UPDATE_REPO`), сравнивает `tag_name` с `SF_VERSION` (`src\version.hpp`) и отдаёт JSON `{ok, error,
currentVersion, latestVersion, updateAvailable, tag, name, notes, pageUrl, asset{name,url,size,digest}}`.
`--update [--dir <папка> | --existing <папка>] [--json] [--run]` скачивает ассет `sceneforge-setup.exe` во
временную папку, проверяет сигнатуру MZ, размер и `digest` (`sha256:<hex>`, если есть; несовпадение — отказ до
установки), затем запускает скачанный сетап тихо (`--silent --json --dir <папка>`) и возвращает `{ok, updated,
updateAvailable, currentVersion, latestVersion, downloadedBytes, target, error, install}`. Если сетап запущен из
самой папки установки, он переименовывает свой exe в `sceneforge-setup.exe.old` перед запуском дочернего, при
ошибке возвращает имя обратно, при успехе удаляет `.old` (или `MOVEFILE_DELAY_UNTIL_REBOOT`); остаток `.old`
удаляется при следующем старте. Будущие релизы: `node tools\publish-release.mjs --tag v1.2.0 --asset build\sceneforge-setup.exe`
(токен — env `GITHUB_TOKEN` / файл `--token-file`, см. `--help`). Раскладка установки: exe и конфиги лежат прямо в `<dir>`,
рядом `examples\`, `schema\`, `README.md`, `AGENTS.md`. Универсальный конфиг `<dir>\sceneforge-mcp.json` и
`<папка работ>\sceneforge-mcp.json` идентичны: `root` = `<dir>`, `worksDir` = папка работ, `command` =
`<dir>\sceneforge-mcp.exe`. `mcp_servers.json` и `opencode.json` содержат только соответствующие блоки
(`mcpServers.sceneforge` / `mcp.sceneforge`) с теми же `--root`/`--works`. Повторная установка перезаписывает
свои программы/документацию/конфиги и восстанавливает недостающие файлы, но сохраняет выбранную ранее папку
работ (если `--works` не передан), работы `*.sfwork.json`, чужие файлы и чужие `mcp_servers.json`/`opencode.json`
(они попадают в `skipped` и не изменяются); чужой `sceneforge-mcp.json` не трогается — универсальный конфиг
пишется как `sceneforge-mcp-1.json` (та же логика `mcpWriteUniversalConfig`/`mcpWriteUniversalConfigTo` из
`src\mcp_config.cpp`, что и у `works.cpp`). Установщик не пишет в реестр, на `C:`, в системные каталоги и не
создаёт ярлыков — только в выбранные папки установки и работ.

`sceneforge-gui.exe` без сцены сам открывает `examples\pistol.json` (или `showcase.json` рядом с exe).
Флаги GUI: `--shot out.png` (нарисовать 3D-кадр и выйти — для автотестов), `--shot-window out.png` (снимок всего
окна: вкладки работ + 3D + статус), `--clip <name>`, `--time <sec>`, `--pause`, `--width/--height` (размер 3D-области),
`--works <dir>` (папка работ ИИ), `--settings <file>` (файл настроек с `worksDir`), `--open-work <id|title|file>`,
`--no-works` (режим просмотра), `--mcp`, `--root <dir>`, `--version`, `--help`.

При первом интерактивном запуске GUI просит выбрать папку работ (диалог) и запоминает её в
`sceneforge-gui.settings.json` рядом с exe — этой же папкой пользуются `sceneforge-mcp.exe`, коннектор и CLI `work`.
В `--mcp`/`--shot`/`--shot-window` диалоги не показываются: без выбранной папки окно стартует в режиме просмотра
(узкая полоса «Режим просмотра» вместо вкладок).

**Универсальный MCP-конфиг под выбранную папку работ.** В выбранной папке работ автоматически лежит
`sceneforge-mcp.json` (`"format": "sceneforge.mcp"`, `version: 1`, `worksDir`, `root`): один файл для всех
клиентов — блок `mcpServers.sceneforge` (`command` + `args: ["--root", root, "--works", worksDir]`, `cwd`,
`timeout: 120`) для `mcp-client.exe`/Claude Desktop/Cursor и блок `mcp.sceneforge` (`type: "local"`, `command`
массивом, `enabled: true`) для OpenCode; `command` — `<папка exe>\sceneforge-mcp.exe`. Пишется/обновляется
автоматически при выборе папки в GUI, при старте GUI с `--works`/настройками, в `work save`, `work mcp`,
`sceneforge_list_works`. Чужой `sceneforge-mcp.json` (без маркера `"format": "sceneforge.mcp"`) не перезаписывается
и не удаляется — берётся `sceneforge-mcp-1.json`, `-2`… **Сбросить**: кнопка «Сбросить» на панели работ, меню
«Работы → Сбросить папку работ и MCP…», `sceneforge_gui_works {action: "reset"}` — очищают `worksDir` в настройках,
удаляют только сгенерированные SceneForge конфиги (`format: "sceneforge.mcp"`), очищают вкладки и переходят в
режим просмотра; работы `.sfwork.json` не удаляются. «Работы → Записать MCP-конфиг в папку работ» и
`sceneforge work mcp [--json]` делают то же вручную.

**Живое MCP-управление окном** (`sceneforge-gui.exe --mcp`): к 13 общим инструментам добавляются 6 GUI-инструментов:

| Инструмент | Аргументы | Что делает |
|---|---|---|
| `sceneforge_gui_open` | `scene` (объект/JSON-строка/путь), `clip?`, `time?`, `playing?` | Открывает сцену в живом окне; возвращает состояние. |
| `sceneforge_gui_control` | `action?` (`play/pause/toggle/restart/step/timeline`), `step?`, `time?`, `playing?`, `clip?` (имя/индекс/`"timeline"`), `speed?`, `shadows?`, `environment?`, `camera?` (`yaw`/`pitch` в градусах, `dist`, `target`, `position`, `fov`, `fit`), `reload?` | Управляет воспроизведением, клипом, камерой и переключателями. `time` применяется ПОСЛЕ `clip`/`action`. |
| `sceneforge_gui_state` | — | JSON состояния окна: сцена, клипы, режим, время, playing, камера, canvas, fps, `worksDir`, `mcpConfig`. |
| `sceneforge_gui_screenshot` | `out?` | PNG живого GL-кадра окна (text + image). |
| `sceneforge_gui_render` | `width?`, `height?`, `ssaa?`, `out?` | Софтверный рендер текущей сцены/камеры/времени/режима окна (text + image). |
| `sceneforge_gui_works` | `action?` (`list/refresh/open/delete/save/reset`), `work?` (id/title/файл для open/delete), `title?`, `id?`, `kind?`, `overwrite?`, `preview?` (для save) | Вкладки работ ИИ в живом окне: список/обновить (`worksDir`, `mcpConfig`, …), открыть работу в 3D-вьюере (вкладка активна), удалить (удаляет файл работы), сохранить текущую сцену окна как работу (`source: "gui"`), `reset` — как кнопка «Сбросить» (забыть папку, удалить сгенерированный MCP-конфиг, режим просмотра; работы не трогает; возвращает `reset`, `previousWorksDir`, `removedMcpConfigs`). |

## MCP-инструменты

Все инструменты принимают `scene` как **JSON-объект**, **строку с JSON** или (для `save_work`) путь к `.json`.
Пути (`out`, `outDir`) — относительно рабочей папки MCP-сервера (`--root`).

| Инструмент | Аргументы | Что делает |
|---|---|---|
| `sceneforge_docs` | — | Полный справочник формата (этот файл). |
| `sceneforge_schema` | — | JSON Schema (draft 2020-12) формата сцены. |
| `sceneforge_new_scene` | `template?` = basic/product/animation/empty | Возвращает стартовый JSON сцены. |
| `sceneforge_validate` | `scene` | Проверка. `OK: ...` или список ошибок с путями и подсказками. |
| `sceneforge_describe` | `scene`, `time?` | Сводка: настройки, узлы, свет, клипы, мировые позиции узлов в момент `time`. |
| `sceneforge_render` | `scene`, `time?`, `width?`, `height?`, `ssaa?`, `out?`, `camera?` | Рендер одного кадра (PNG возвращается картинкой). `camera`: `{position:[x,y,z], target:[x,y,z], fov}`. |
| `sceneforge_render_frames` | `scene`, `times:[...]`, `width?`, `height?`, `ssaa?`, `outDir?`, `prefix?`, `camera?` | До 12 кадров за вызов (проверка анимации). |
| `sceneforge_export_glb` | `scene`, `out`, `fps?` (30) | Экспорт `.glb` (меши, материалы, узлы, свет KHR_lights_punctual, запечённые анимации). |
| `sceneforge_save_work` | `scene` (объект/JSON-строка/путь), `title?`, `id?`, `kind?` (`scene/animation/auto`), `overwrite?` (true), `preview?` (true), `time?` (0.35) | Сохранить сцену/анимацию как работу ИИ: один файл `<id>.sfwork.json` в папке работ (`format: "sceneforge.work"`, сцена + base64-превью PNG, `source: "mcp"`). Валидирует сцену; в ответе `id`, `file`, `uri` (`sceneforge://works/<id>`) **и превью PNG-картинкой**, чтобы ИИ видел, что сохранил. То же название/id обновляет работу на месте (сохраняя `created`). |
| `sceneforge_list_works` | — | JSON `{worksDir, mcpConfig, count, works[]}`: `id`, `title`, `kind`, `source`, `file`, `uri`, `created`, `updated`, `nodes`, `clips`, `duration`, `hasPreview` (новые сверху; чужие/битые файлы в папке игнорируются; заодно обновляется универсальный `sceneforge-mcp.json`, его путь — `mcpConfig`). |
| `sceneforge_load_work` | `work` (id / title / имя файла) | Полный JSON работы (`format`, метаданные, `preview` base64 PNG, `scene`) и встроенное превью PNG-картинкой. |
| `sceneforge_view_work` | `work`, `time?` (0), `times?` (до 12 кадров), `clip?`, `width?`, `height?`, `ssaa?`, `out?`, `outDir?`, `prefix?`, `camera?` | **Посмотреть, что получилось**: рендерит сохранённую работу (id / title / имя файла) и возвращает PNG-картинку(и) — один момент, раскадровку анимации (`times`) или только выбранный клип (`clip`, время от его начала). Работает для сцен и анимаций; в remote-режиме картинки уменьшаются как у `render`/`render_frames`. |
| `sceneforge_delete_work` | `work` (id / title / имя файла) | Удалить работу — удаляет её файл `<id>.sfwork.json` из папки работ (и вкладку в GUI). Чужие файлы не трогает. |

По умолчанию `sceneforge_render` масштабирует картинку так, чтобы большая сторона была ≤ 768 px (чтобы не
раздувать ответ). Хочешь точный размер — передай `width`/`height` (64..1600).

MCP-ресурсы: `sceneforge://guide` (text/markdown), `sceneforge://schema` (application/schema+json); если папка
работ настроена и читается — ещё `sceneforge://works` (JSON-список, как `list_works`) и `sceneforge://works/<id>`
(JSON работы, как `load_work`) для каждой работы. Без папки работ ресурсов 2, а `save/list/load/view_work/delete_work`
возвращают `isError` с подсказкой `works folder is not selected...`.

## Работы ИИ (папка работ)

- **Одна работа = один файл** `<id>.sfwork.json` в папке работ: `{"format":"sceneforge.work","version":1,"id",
  "title","kind":"scene"|"animation","source":"mcp"|"json"|"gui","created","updated","nodes","clips","duration",
  "preview":"<base64 PNG>","scene":{...}}`. Файл самодостаточен: `scene` — исходный JSON сцены, `preview` —
  встроенная миниатюра ~160×107 (её показывает вкладка GUI). Удалить работу = удалить её файл.
- **Где папка**: `--works <dir>` → env `SCENEFORGE_WORKS` → `sceneforge-gui.settings.json` рядом с exe
  (`{"version":1,"worksDir":"..."}`, другой файл — `--settings <file>` / env `SCENEFORGE_SETTINGS`). GUI при первом
  запуске спрашивает папку и записывает её туда — поэтому `sceneforge-mcp.exe` без `--works` сохраняет работы в ту
  же папку, что показывает окно. Если папка недоступна, GUI предлагает выбрать другую или работает в режиме просмотра.
- **Как сохранять**: `sceneforge_save_work { scene, title? }` (MCP, `source: "mcp"`; в GUI-процессе с `--mcp` —
  тоже, вкладка появляется сама) или CLI `sceneforge work save scene.json [--works <dir>] [--title <name>]
  [--id <id>] [--kind scene|animation|auto] [--no-preview] [--new] [--json]` (`source: "json"`). Меню GUI «Работы →
  Сохранить сцену как работу» / `sceneforge_gui_works {action:"save"}` — `source: "gui"`.
- **CLI**: `sceneforge work list [--json]` (в JSON есть `mcpConfig`), `sceneforge work show <id|title|file>`,
  `sceneforge work delete <id|title|file>`, `sceneforge work mcp [--json]` (записать/обновить универсальный
  MCP-конфиг в папке работ); без папки — код 1 и `no works folder`.
- **Универсальный MCP-конфиг** `<папка работ>\sceneforge-mcp.json`: `"format": "sceneforge.mcp"`, `version: 1`,
  `worksDir`, `root`, `mcpServers.sceneforge` (`command`, `args:["--root",root,"--works",worksDir]`, `cwd`,
  `timeout:120`) и `mcp.sceneforge` (`type:"local"`, `command:[exe,"--root",root,"--works",dir]`, `enabled:true`),
  где `exe = <папка exe>\sceneforge-mcp.exe`, `root` — папка проекта (`examples/`/`schema/` в cwd или рядом с exe).
  Создаётся/обновляется при выборе папки и старте GUI, `work save`, `work mcp`, `list_works`. `mcp-client.exe`
  читает его как обычный конфиг (`--config <...>\sceneforge-mcp.json --list/--check/--tools sceneforge`); OpenCode
  берёт блок `mcp`. Чужой файл с именем `sceneforge-mcp.json` (без маркера) не перезаписывается — используется
  `sceneforge-mcp-1.json` и т.д. Сборка JSON и запись/поиск/удаление конфига вынесены в `src\mcp_config.hpp/.cpp`
  (ими пользуются и `works.cpp`, и установщик `sceneforge-setup.exe`: он пишет универсальный конфиг ещё и в папку
  установки, а также `mcp_servers.json` и `opencode.json`).
- **Сбросить** (кнопка «Сбросить» справа на панели работ, меню «Работы → Сбросить папку работ и MCP…»,
  `sceneforge_gui_works {action:"reset"}`): очищает `worksDir` в настройках, удаляет из папки только
  сгенерированные SceneForge конфиги (`format: "sceneforge.mcp"`), очищает вкладки/открытую работу и переходит в
  режим просмотра. Работы `.sfwork.json` и чужие файлы не удаляются; следующий выбор папки создаёт конфиг заново.
- **Вкладки в GUI**: сверху окна (96 px) — миниатюра, название, бейдж `Сцена`/`Анимация`, источник и «×»
  (удалить файл). Клик — загрузить работу в 3D-вьюер (вкладка подсвечивается). Список обновляется сам при
  изменении папки (MCP/CLI сохранили/удалили работу). Меню «Работы»: выбрать папку, обновить (F6), открыть папку в
  проводнике, записать MCP-конфиг в папку работ, сохранить сцену, сбросить папку работ и MCP. Справа на панели
  работ — кнопка «Сбросить». `--open-work <id|title|file>` открывает работу при старте.
- **Чужие файлы** в папке (не `*.sfwork.json` или без `"format": "sceneforge.work"`) не показываются, не читаются
  и не удаляются.

## Формат сцены (version 1)

Все поля опциональны, кроме явно обязательных. Ключи, начинающиеся с `$` или `_`, а также `description`,
`comment`, `title` **игнорируются загрузчиком** — используй их для комментариев прямо в JSON.

```jsonc
{
  "version": 1,                      // рекомендуется указывать всегда
  "name": "my scene",
  "render": {
    "width": 800, "height": 600,     // 16..4096
    "background": "#0d1018",         // цвет ИЛИ { "top": "#1b2438", "bottom": "#07090f" }
    "ssaa": 2,                       // 1..4, суперсэмплинг (2 — баланс, 3-4 — качество)
    "shadows": true,                 // тени от источников с "shadow": true (directional / spot / point, до 4)
    "ambient": { "color": "#9fb4ff", "intensity": 0.28 },   // или просто цвет
    "exposure": 1.0,                 // 0.02..20, экспозиция до ACES-тонмаппинга
    "environment": true,             // аналитическое студийное окружение (IBL-lite) для металлов/PBR
    "envIntensity": 1.0              // 0..10, яркость окружения; 0 или environment:false — выключить
  },
  "camera": {
    "position": [6, 4, 8],           // ЕСЛИ НЕ ЗАДАНО — авто-кадрирование сцены
    "target": [0, 1, 0],             // по умолчанию — центр сцены
    "up": [0, 1, 0],
    "fov": 45,                       // вертикальный угол обзора, 1..179
    "near": 0.1, "far": 500          // опционально; по умолчанию подбираются
  },
  "lights": [                        // сокращение: создаёт узлы-источники света с указанным id
    { "id": "sun",  "type": "directional", "direction": [-0.6, -1, -0.5], "color": "#fff4e0", "intensity": 2.6, "shadow": true },
    { "id": "lamp", "type": "point", "position": [2, 3, 1], "color": "#ffb27a", "intensity": 12, "range": 12, "shadow": true },
    { "id": "spot", "type": "spot", "position": [0, 3, 2], "direction": [0, -1, -0.5], "color": "#ffe2a8",
      "intensity": 30, "range": 12, "angle": 30, "penumbra": 0.35, "shadow": true }
  ],
  "nodes": [ /* см. ниже */ ],
  "animations": { /* см. ниже */ }
}
```

### Узлы (`nodes`)

```jsonc
{
  "id": "cube",                     // уникальный id; если нет — генерируется node_N
  "parent": "root",                 // id родителя (нельзя вместе с вложением в children родителя)
  // ИЛИ вложенность:
  "children": [ { "id": "moon", "position": [1, 0, 0], "mesh": "sphere" } ],

  "position": [0, 0.5, 0],
  "rotation": [0, 25, 0],           // эйлеровы углы в ГРАДУСАХ, порядок XYZ (R = Rx*Ry*Rz, как в three.js)
  "quaternion": [0, 0, 0, 1],       // альтернатива rotation: [x,y,z,w]
  "scale": 1,                       // число или [x,y,z]
  "visible": true,

  // РОВНО ОДНО из трёх (или ничего — тогда это пустая группа/пивот):
  "mesh": { "type": "box", "size": [1, 2, 1] },
  "light": { "type": "point", "color": "#ffffff", "intensity": 1.0, "range": 0 },  // или "spot" с "direction"/"angle"/"penumbra"/"range"
  "gltf": "models/helmet.glb",      // или { "src": "a.glb", "position": [...], "rotation": [...], "scale": ... }

  "material": { /* только вместе с mesh */ }
}
```

- `rotation` и `quaternion` вместе указывать нельзя.
- Пустые узлы — это группы/пивоты для иерархии (удобно для орбит: пивот вращается, дети движутся вокруг).
- `gltf` — путь относительно JSON-файла сцены (в MCP — относительно `--root`). Импортируются только `.glb`:
  геометрия, материалы-факторы, иерархия узлов. Текстуры, скины, анимации и свет из glTF **не** импортируются.

### Меши (`mesh`)

Можно строкой: `"mesh": "box"` (все параметры по умолчанию) или объектом:
`{ "type": "sphere", "radius": 0.5, "segments": 48, "rings": 24 }`.

| Тип | Параметры (значения по умолчанию) | Геометрия |
|---|---|---|
| `box` | `size`: число или `[x,y,z]` (1) | Параллелепипед с центром в начале координат. |
| `sphere` | `radius` 0.5, `segments` 32 (3..512), `rings` 16 (2..512) | Сфера с центром в начале координат. |
| `plane` | `size`: число или `[width, depth]` (1) | Горизонтальная плоскость XZ (нормаль +Y). По умолчанию двусторонняя и **не учитывается авто-камерой**. |
| `cylinder` | `radius` 0.5, `radiusTop`, `radiusBottom`, `height` 1, `segments` 32 (3..512), `caps` true | Ось Y, центр в начале координат. `radiusTop/Bottom` переопределяют `radius`. |
| `cone` | `radius` 0.5, `height` 1, `segments` 32 (3..512) | Основание на `y = -height/2`, вершина на `y = +height/2`. |
| `torus` | `radius` 1, `tube` 0.3, `segments` 32, `tubeSegments` 16 (3..256) | Лежит в плоскости XZ (ось Y), полная высота `2*tube`. |
| `capsule` | `radius` 0.3, `height` 1.6, `segments` 24, `capSegments` 8 | Ось Y, `height` — полная высота (≥ 2*radius). |
| `extrude` | `points` `[[x,y],...]` (обязательно), `holes` `[[[x,y],...],...]`, `depth` 1, `bevel` 0 | Выдавливание 2D-контура (плоскость XY, порядок вершин любой, без самопересечений) по Z на `depth`, центрировано по z=0. `holes` — отверстия строго внутри контура. `bevel` — фаска по кромкам Z (0.004..0.02 — ловит блики). |
| `lathe` | `profile` `[[r,y],...]` (обязательно, `r>=0`), `segments` 32 (3..256), `smooth` true | Тело вращения вокруг оси Y. Замкнутый профиль (например от `r=0` внизу до `r=0` вверху) — сплошное тело. |
| `sweep` | `points` `[[x,y,z],...]` (обязательно, ≥2 различных), `radius` 0.1, `segments` 16, `closed` false, `caps` true | Труба постоянного радиуса вдоль 3D-ломаной (дуги, скобы, провода, ручки). |
| `helix` | `radius` 0.3, `tube` 0.04, `height` 1, `coils` 6 (0.05..500), `segments` 8, `pointsPerCoil` 16 | Винтовая пружина вдоль оси Y (центр в 0). Нужно `height/coils >= 2*tube`, иначе витки пересекаются (WARN). |

Полезные формулы: шар радиуса `r`, стоящий на полу: `position.y = r`. Кулон/цилиндр высоты `h` на полу:
`position.y = h/2`. Тор с `tube`: `position.y = tube`. Капсула: `position.y = height/2`.
`extrude` центрирован по Z (толщина `depth` идёт от `-depth/2` до `+depth/2`); `lathe` — по Y от `min(y)` профиля
до `max(y)`; `helix` — по Y от `-height/2` до `+height/2`.

**Детализированное моделирование** (так построен `examples/pistol.json` — 77 узлов, 4 клипа):
- Собирай объект из множества узлов-деталей; пустые узлы — пивоты/группы, дети задаются относительно пивота
  (магазин `mag` — отдельный узел внутри пивота `pistol` в точке входа в рукоять, чтобы анимироваться независимо).
- Плоские детали (затвор, рама, рукоять, магазин, пластины с окнами) — `extrude` + `bevel` 0.004..0.02.
- Тела вращения (ствол, патрон, дульный тормоз, винты, прицелы, навершия) — `lathe`; пуля/патрон — профиль от `r=0`.
- Спусковая скоба, провода, тяги — `sweep`; возвратные пружины — `helix`.
- Мелкие винты/оси — `cylinder`/`lathe` с 6–12 сегментами; насечки — тонкие `box`.
- Анимация: затвор — откат по `-Z` (`position`), курок/спуск — `rotation`, магазин — выход вниз и возврат,
  вспышка — emissive-меш + point-свет, включаемые треком `visible: true/false` + `opacity`/`emissive`/`intensity`.
- Клипы: `idle`, `fire`, `inspect`, `reload` + `timeline` с `crossfade`; в конце клипа ключи возвращаются к базовой позе.
- Генератор пистолета (как пример параметрического подхода): `tools/gen_pistol.mjs`.

### Материал (`material`)

| Поле | По умолчанию | Описание |
|---|---|---|
| `color` | `#cccccc` | Базовый цвет (sRGB). |
| `emissive` | `#000000` | Свечение (не освещается и не светит на другие объекты). |
| `metallic` | 0 | 0..1. Металл: цветной блик, почти нет диффуза, отражает студийное окружение. |
| `roughness` | 0.6 | 0.02..1. Гладкий (чёткие блики) ↔ матовый. Модель GGX Cook-Torrance. |
| `opacity` | 1 | 0..1. Меньше 1 — полупрозрачный (альфа-смешивание). |
| `doubleSided` | false (true у `plane`) | Не отсекать обратные стороны (нормаль разворачивается к камере). |

### Цвета

- `"#rrggbb"` или `"#rgb"`;
- имена: `black, white, red, green, lime, blue, yellow, orange, purple, pink, gray, cyan, magenta, brown, navy, teal, olive, maroon, silver, gold, skyblue, darkgray, lightgray, darkgreen, darkblue, darkred, coral, salmon, violet, indigo, turquoise, beige, tan, chocolate, crimson, orchid, khaki, lavender, plum, wheat, steelblue, tomato, ...` (полный список — в `src/scene_load.cpp`);
- `[r, g, b]` — числа **0..1** (sRGB);
- число `0..1` — оттенок серого.

Цвета задаются в sRGB (как в CSS); движок сам переводит в линейное пространство, применяет свет, ACES и
переводит обратно в sRGB. Задавай «обычные» цвета — не пытайся вручную компенсировать гамму.

### Свет

Глобально в кадре учитывается до 16 источников. Тени — от источников с `"shadow": true`, **до 4** в кадре
(первых по порядку): directional — ортогональная shadow map 1536², spot — перспективная 1024², point — кубическая
6×512² (6 граней), PCF 3×3 и slope-scaled bias. `render.shadows: false` отключает все тени. В GL-превью
(`sceneforge-gui.exe` / `view`) тени показывает только первый directional/spot; кубические тени point считает
софтверный рендерер.

| Тип | Поля | Замечания |
|---|---|---|
| `directional` | `direction` (по умолчанию `[0,-1,0]`), `color`, `intensity`, `shadow` | `direction` — направление **распространения** света в мире (от источника на сцену). Тени падают в сторону `direction` по горизонтали. |
| `point` | `position` (только в `lights`), `range`, `color`, `intensity`, `shadow` | Затухание `1/(1+0.08d+0.03d²)`; при `range > 0` — плавное `(1-d/range)²/(1+0.05d)`. Позиция узла-света; `shadow: true` — тени-куб во все стороны. |
| `spot` | `position` (только в `lights`), `direction` (по умолчанию `[0,-1,0]`), `angle` 45°, `penumbra` 0.25, `range`, `color`, `intensity`, `shadow` | Конус: `angle` — полуугол 1..90° (угол от оси до края), `penumbra` 0..1 (0 — резкий край, 1 — плавное затухание от оси). Затухание как у point. `direction` — направление **распространения** (ось конуса): у узла **локальное** (вращается вместе с узлом и родителями), у top-level света — мировое. `shadow: true` — перспективная shadow map. |

Ориентиры по яркости (после ACES):

- основной directional: `intensity` 2.2..3.2; контровой/заполняющий directional: 0.8..1.8;
- point: 8..25 при `range` 8..15 (или 1..4 без `range` — быстро затухает);
- spot: 15..40 при `range` 8..15, `angle` 20..40°, `penumbra` 0.2..0.5 (как «фонарь» или «прожектор»);
- `ambient.intensity`: 0.15..0.35; тёмный фон + контрастный объект = выразительно.

Свет можно анимировать: трек `intensity` (число) или `color` (цвет) на узел света (у `lights` задай `id`).

### Анимации

```jsonc
"animations": {
  "clips": {
    "spin": {
      "duration": 2.0,              // по умолчанию — максимальное время ключа
      "loop": "loop",               // "loop" (true) | "once" (false) | "pingpong"
      "speed": 1.0,                 // множитель скорости, может быть отрицательным
      "tracks": [
        {
          "node": "cube",           // id узла (обязательно)
          "property": "rotation",   // position|rotation|scale|color|emissive|opacity|intensity
          "easing": "linear",       // сглаживание по умолчанию для ключей трека
          "keys": [
            [0, [0, 0, 0]],                     // [time, value]
            [1.0, [0, 180, 0], "easeInOutCubic"], // [time, value, easing] — easing сегмента к СЛЕДУЮЩЕМУ ключу
            { "time": 2.0, "value": [0, 360, 0] } // или объект
          ]
        }
      ]
    }
  },
  "autoplay": "spin",
  "timeline": [
    { "at": 0.0, "action": "play", "clip": "idle" },
    { "at": 2.5, "action": "crossfade", "clip": "spin", "duration": 0.5 },
    { "at": 6.0, "action": "stop" }
  ]
}
```

Тип `value` зависит от `property`:

| property | value | Пример |
|---|---|---|
| `position` | `[x,y,z]` | `[1, 2, 0]` |
| `rotation` | `[x,y,z]` эйлеровы **градусы** или `[x,y,z,w]` кватернион | `[0, 360, 0]` |
| `scale` | число или `[x,y,z]` | `[1.2, 0.8, 1.2]` |
| `color`, `emissive` | любой цвет | `"#ff7a2f"` |
| `opacity` | число 0..1 | `0.4` |
| `intensity` | число | `18` |
| `visible` | `true`/`false` или `0`/`1` | `false` (скрыть узел и всех его детей; скрытый свет не светит) |

`easing` ключа действует на сегмент **от этого ключа к следующему**. Вращение на 360°+ через эйлеровы углы
работает (движок сам переводит в кватернион с учётом знака) — не нужно вручную писать кватернионы.

Доступные easing (22): `linear`, `step`, `easeInQuad`, `easeOutQuad`, `easeInOutQuad`, `easeInCubic`,
`easeOutCubic`, `easeInOutCubic`, `easeInQuart`, `easeOutQuart`, `easeInOutQuart`, `easeInSine`, `easeOutSine`,
`easeInOutSine`, `easeInExpo`, `easeOutExpo`, `easeInOutExpo`, `easeInBack`, `easeOutBack`, `easeInOutBack`,
`easeOutBounce`, `easeOutElastic`.

**Как это вычисляется (без состояния):** поза сцены в момент `t` зависит только от `t`. Сначала запускается
`autoplay` (если задан) с локальным временем `t`. Затем события `timeline` с `at <= t` по порядку:
`play` — заменить активные клипы одним новым; `crossfade` — плавно (за `duration`, по умолчанию 0.3 с) смешать
новый клип с текущими; `stop` — остановить всё. Смешение идёт по весам (линейно для поз/цветов, slerp для
вращений). Клип с `loop: "loop"` цикличен, `"once"` упирается в конец, `"pingpong"` играет туда-обратно.

**Практика:**
- Хочешь несколько одновременных движений — либо один клип с несколькими треками, либо `autoplay` + `timeline`.
- Для «сцены из нескольких актов» используй `timeline` с `crossfade`.
- Клипы `once` удобно запускать событиями `play` на таймлайне.

## Рендер: как получить хороший кадр

- **Камера.** Не задавай `position` — авто-кадрирование отлично работает для большинства сцен: камера смотрит
  спереди-справа-сверху (направление `(1, 0.62, 1)`), игнорирует плоскости-полы и кадрирует остальное с запасом.
  Задавай `position`/`target` вручную для нестандартных ракурсов (крупный план, вид сбоку, «из глаз»).
  Авто-камера считается по позе в текущий момент времени: если объект улетает за кадр в анимации — задай камеру явно.
- **Пол.** `{ "type": "plane", "size": 400 }` — большой пол, чтобы его край не был виден в кадре. Плоскость
  не учитывается авто-камерой и двусторонняя по умолчанию. Цвет пола — тёмный (`#1a1f2b`, `#2a303c`), шероховатость 0.6..0.95.
- **Свет.** Классика: тёплый directional (`shadow: true`) + холодный rim-light directional (0.8..1.8) + 1-2
  цветных point-света для акцентов. Направление основного света не должно совпадать с направлением камеры,
  иначе тени спрячутся за объектами.
- **Тени.** Работают от directional, spot и point с `"shadow": true` (до 4 источников). Тени мягкие (PCF 3×3). Если объект стоит на полу —
  убедись, что он касается пола (см. формулы выше), иначе будет выглядеть парящим. Светящиеся (emissive) и полупрозрачные
  поверхности тени не отбрасывают — колба лампы не заслоняет свет, если у неё emissive.
- **Композиция.** Тёмный градиентный фон `{ "top": "#24304e", "bottom": "#070910" }`, яркий акцентный объект,
  1-3 второстепенных детали. Не ставь всё в центр — используй пивоты, группы, разные высоты.
- **Материалы.** Металл: `metallic` 0.7..0.95, `roughness` 0.15..0.3. Пластик: `metallic` 0, `roughness` 0.3..0.5.
  Мат: `roughness` 0.8..1. `emissive` — для «светящихся» деталей (луны, лампы, неон); помни, что emissive не светит на соседей.
  Цвета металлов: сталь `#b8bcc4`, воронёная сталь `#3a3d44`, латунь `#c9a24a`, алюминий `#c8ccd2`, медь `#b87333`.
- **Окружение (IBL-lite).** `render.environment` (по умолчанию `true`) добавляет аналитическое студийное окружение —
  6 мягких источников (key, rim, fill, фронтальный софтбокс, верхняя полоса, отражение от пола) в отражениях GGX
  и диффузном свете. `envIntensity` 0.6..1.4 усиливает/ослабляет. Без него металлы почти чёрные; `environment: false`
  или `envIntensity: 0` — полностью выключить.
- **Тени и PCF.** Directional 1536², spot 1024², point cube 6×512²; PCF 3×3, slope-scaled bias. Для настольной
  лампы: `spot` в голове с `direction: [0,-1,0]` (локально), `angle` 35..60°, `penumbra` 0.25..0.45, `range` 6..10,
  `intensity` 20..35 и `shadow: true` — даёт световой конус и тень от абажура/предметов.
- **Скорость.** `ssaa: 2` — быстро и чисто. Для черновиков передавай в `sceneforge_render` `width: 320, height: 240` и `ssaa: 1`.
  Финальный кадр — `width: 960+`, `ssaa: 3`.

## Экспорт GLB

`sceneforge_export_glb { scene, out: "model.glb", fps: 30 }` (CLI: `sceneforge export scene.json -o model.glb [--fps N]`).

- Меши: позиции, нормали, UV, индексы (POSITION/NORMAL/TEXCOORD_0), с `min`/`max`.
- Материалы: `pbrMetallicRoughness` (`baseColorFactor` в линейном пространстве, `metallicFactor`,
  `roughnessFactor`), `emissiveFactor`, `alphaMode: "BLEND"` при `opacity < 1`, `doubleSided`.
- Узлы: иерархия с TRS (матрица не используется).
- Свет: `KHR_lights_punctual` (directional/point/spot, color, intensity; spot — `spot.outerConeAngle` = `angle`
  в радианах, `spot.innerConeAngle` = `outer * (1 - penumbra)`; направление — ориентация узла, ось света −Z).
  `intensity` пишется 1:1 без пересчёта в люксы/канделы; `range` в glTF не экспортируется.
- Анимации: каждый клип запекается с частотой `fps` в каналы `translation`, `rotation` и `scale`
  (треки `color`, `emissive`, `opacity`, `intensity` в glTF-анимацию не входят — это особенности SceneForge).

## Типичные ошибки и как их читать

| Сообщение | Что делать |
|---|---|
| `unknown field 'colour' (did you mean 'material.color'?)` | Поля материала живут внутри `"material": {...}`. |
| `unknown field 'rendr' (did you mean 'render'?)` | Опечатка в имени поля — используй подсказку. |
| `unknown mesh type 'boks' (supported: ...; did you mean 'box'?)` | Исправь тип меша. |
| `unknown node 'cube1' (did you mean 'cube'?)` | Трек/родитель ссылается на несуществующий id узла. |
| `unknown easing 'easeInOutCubik' (did you mean 'easeInOutCubic'?)` | Исправь имя easing. |
| `duplicate node id 'x'` | id узлов должны быть уникальны (включая узлы, созданные из `lights`). |
| `unknown parent node 'x'` / `parent reference creates a cycle` | Родитель должен существовать, циклы запрещены. |
| `a node may have only one of: 'mesh', 'light', 'gltf'` | Раздели на родителя и ребёнка. |
| `specify either 'rotation' (euler degrees) or 'quaternion', not both` | Оставь одно. |
| `'material' requires 'mesh' on the same node` | Материал задаётся только узлу с мешем. |
| `WARN ... capsule height ... clamped` | У капсулы `height` должен быть ≥ `2*radius`. |
| `WARN ... keys are not sorted ... sorting automatically` | Ключи/события будут отсортированы — можно не исправлять. |
| `scene validation failed (N error(s)): ...` | Исправь все ERROR и повтори вызов. |

**Claude с телефона или веба (remote MCP)** — запустите `sceneforge-connect.exe` (двойной клик), скопируйте URL
кнопкой «Копировать URL» или отсканируйте QR (откроется helper-страница с кнопкой копирования), затем в Claude:
Настройки → Коннекторы → «Добавить пользовательский коннектор» (Settings → Connectors → Add custom connector) →
вставить URL → **No sign-in** → Add → в чате «+» → Connectors → включить. URL имеет вид
`https://<host>/<token>/mcp`: токен — секрет (128 бит), не публикуйте ссылку. После перезапуска программы или
туннеля адрес меняется; в Claude URL не редактируется — коннектор создаётся заново. Для локальных проверок:
`--console --no-tunnel` печатает `MCP_URL=http://127.0.0.1:<port>/<token>/mcp` и ждёт EOF stdin. Сервер отдаёт
`/healthz`, нейтральный `/` без токена и helper-страницу `/<token>/`. При работе через коннектор ИИ видит в
ответах строку `Remote mode: image adapted to ...` — размеры рендера уменьшены под лимит Claude ~150k символов;
полноразмерный рендер — только локально (`sceneforge.exe render ...`).

## Ограничения движка

- Нет текстур, карт нормалей, скелетной анимации, морфов, физики, трассировки лучей и полноценного GI.
  Отражения окружения — аналитическое студийное окружение (IBL-lite, 6 лобов), без картинки HDRI.
- Полупрозрачность — приближённая (сортировка по центру объекта, без преломления).
- Тени — до 4 источников с `"shadow": true` (directional, spot, point); в GL-превью — только от первого
  directional/spot, кубические тени point видит только софтверный рендер (CLI/MCP `render`, GUI «Render PNG»).
- До 16 источников света в кадре.
- Импорт glTF — только `.glb`, без анимаций/текстур/света.
- `sceneforge-connect.exe` требует Windows и системный OpenSSH (`ssh.exe`) для туннеля `localhost.run` либо
  `cloudflared.exe` (в сетях без DNS для `argotunnel.com` cloudflared не работает — используется SSH-туннель);
  поднятый туннель живёт, пока открыто окно/процесс. Remote-клиент получает уменьшенные рендеры (до 480 px).
- `mcp-client.exe` — только Windows (Win32 + WinHTTP/Schannel); встроенный PNG-декодер читает 8-битные
  неинтерлейсные PNG (color type 0/2/3/4/6), 16-битные и интерлейсные отклоняет.
- `sceneforge-mcp.exe` — headless (без окна и OpenGL). `sceneforge-gui.exe` требует Windows + OpenGL 3.3;
  его окно-превью повторяет софтверный рендер (GGX + окружение + тени PCF + прозрачность + ACES), но эталон
  качества — `sceneforge_render` / `File > Render PNG`.
- Работы ИИ — только локальные файлы `<id>.sfwork.json` (папка работ должна быть доступна на запись). Сцена с
  `"gltf": "<path>"` хранит ссылку на внешний `.glb`, а не копию модели. Автообновление вкладок в GUI —
  опрос папки раз в ~1.2 с (мгновенно после MCP-вызовов внутри того же GUI-процесса).

## Подключение MCP

**Для ИИ (headless, рекомендуется)** — `sceneforge-mcp.exe` без аргументов; `--root` задаёт рабочую папку:

**OpenCode** (`opencode.json` в проекте или глобальный конфиг):

```json
{
  "mcp": {
    "sceneforge": {
      "type": "local",
      "command": ["D:\\AI\\projects\\sceneforge\\build\\sceneforge-mcp.exe", "--root", "D:\\AI\\projects\\sceneforge"],
      "enabled": true
    }
  }
}
```

**Claude Desktop** (`claude_desktop_config.json`):

```json
{
  "mcpServers": {
    "sceneforge": {
      "command": "D:\\AI\\projects\\sceneforge\\build\\sceneforge-mcp.exe",
      "args": ["--root", "D:\\AI\\projects\\sceneforge"]
    }
  }
}
```

Чтобы `sceneforge-mcp.exe` сохранял работы (`sceneforge_save_work`) в свою папку, добавьте в `args`
`--works <папка>` или `--settings <файл>`; без этого используется папка, выбранная в GUI
(`sceneforge-gui.settings.json` рядом с exe). Готовый **универсальный конфиг** под выбранную папку работ
(сразу с блоками `mcpServers` и `mcp` и `--root`/`--works`) SceneForge сам пишет в `<папка работ>\sceneforge-mcp.json`
— его можно подключить в любом клиенте или проверить через `mcp-client.exe --config <...>\sceneforge-mcp.json --list`.
При установке через `sceneforge-setup.exe` в выбранной папке установки сразу появляются готовые `sceneforge-mcp.json`
(универсальный), `mcp_servers.json` (`mcpServers.sceneforge` для `mcp-client.exe`/Claude Desktop/Cursor, он же
конфиг `mcp-client.exe` по умолчанию) и `opencode.json` (`mcp.sceneforge` для OpenCode), а `sceneforge-gui.settings.json`
уже указывает на выбранную папку работ.

**Живое окно для человека + ИИ** — запустите `sceneforge-gui.exe --mcp` и подключите клиент к этому процессу
(тот же stdio; в `command` — `sceneforge-gui.exe`, в аргументах — `--mcp --root ...`, при необходимости
`--works <папка работ>` или `--settings <файл>`). Тогда ИИ доступны 13 общих инструментов (включая
`sceneforge_save_work/list_works/load_work/view_work/delete_work`) и 6 GUI-инструментов
(`sceneforge_gui_open/control/state/screenshot/render/works`).

Транспорт — stdio, по одному JSON-RPC 2.0 сообщению на строку. Поддерживаются `initialize`, `ping`,
`tools/list`, `tools/call`, `resources/list`, `resources/read`, `prompts/list`; уведомления (`notifications/...`)
не требуют ответа. Сервер не пишет ничего лишнего в stdout (и ничего в stderr).

**Проверка сервера без Claude/Cursor** — `mcp-client.exe` (CLI или окно). Конфиг — тот же, что в Claude Desktop:

```json
{
  "mcpServers": {
    "sceneforge": { "url": "https://<туннель>.app.lhr.life/<токен>/mcp", "timeout": 120 },
    "sceneforge-local": {
      "command": "D:\\AI\\projects\\sceneforge\\build\\sceneforge-mcp.exe",
      "args": ["--root", "D:\\AI\\projects\\sceneforge"]
    }
  }
}
```

```powershell
$mc = "D:\AI\projects\sceneforge\build\mcp-client.exe"
& $mc --list                                  # серверы (root\mcp_servers.json по умолчанию)
& $mc --info sceneforge-local                 # initialize + serverInfo/capabilities
& $mc --tools sceneforge-local
& $mc --call sceneforge-local sceneforge_render --args-file args.json --out out   # out\image_1.png
& $mc --read sceneforge-local sceneforge://guide
& $mc --check --config other.json             # проверить конфиг: OK: N server(s)
```

Поля сервера: `url` **или** `command`+`args`; `env`/`environment`, `cwd`, `headers`, `token` (Bearer),
`timeout` 1..3600, `enabled:false`/`disabled:true`. Поля `mcpServers` (Claude/Cursor) и `mcp` (OpenCode)
равнозначны. Коды возврата CLI: 0 — успех, 1 — ошибка конфига/сервера/`isError`, 2 — ошибка аргументов.
Окно: `--config <file>`, `--connect <server|*>`, `--run <tool>`, `--args`/`--args-file`, `--shot out.png`,
`--shot-delay <ms>`, `--width/--height`.
