# SceneForge

**Декларативный 3D-движок для ИИ.** Сцена и анимация описываются одним JSON-файлом; движок (нативный C++17,
без внешних зависимостей) сам проверяет его, рендерит в PNG, показывает в окне OpenGL и экспортирует в
glTF 2.0 (`.glb`). Для ИИ-агентов есть MCP-сервер: агент описывает сцену JSON, валидирует, рендерит картинку
и **видит результат**, а не пишет хрупкий императивный код. Отдельная программа `sceneforge-connect.exe`
поднимает публичный HTTPS-туннель к MCP-серверу — SceneForge можно подключить как кастомный коннектор
в **Claude на телефоне или в вебе** (и в любом другом remote-MCP клиенте). А `mcp-client.exe` — отдельный
**универсальный MCP-клиент** (CLI + окно Win32): понимает тот же JSON-конфиг `{"mcpServers": {...}}`, что
Claude Desktop и Cursor, подключается к удалённым серверам по `url` (Streamable HTTP/HTTPS) и к локальным
по `command`/`args` (stdio), показывает инструменты/ресурсы/промпты, вызывает инструменты и показывает
текст, JSON и PNG-картинки. А **`sceneforge-setup.exe`** — отдельный автономный установщик: спрашивает папку,
записывает туда все программы, примеры, схему, документацию, настройки и **все MCP-конфиги**
(`sceneforge-mcp.json`, `mcp_servers.json`, `opencode.json`) и создаёт папку работ. Умеет обновляться с GitHub Releases: кнопка «Обновление» в окне или `--check-update` / `--update`.

```
JSON-сцена  ──validate──▶  ошибки с путём и подсказкой «did you mean»
     │
     ├──render──▶ PNG (софтверный растеризатор: GGX PBR + студийное окружение, тени PCF, SSAA, ACES)
     ├──gui─────▶ окно OpenGL 3.3 (орбитальная камера, клипы, timeline, рендер PNG, экспорт GLB)
     ├──export──▶ .glb (glTF 2.0: меши, материалы, узлы, свет, запечённые анимации)
     ├──mcp─────▶ MCP-сервер (stdio JSON-RPC): инструменты + PNG-картинки для ИИ
     ├──connect─▶ публичный HTTPS-туннель + Streamable HTTP MCP + QR/URL для Claude с телефона
     ├──client──▶ mcp-client.exe: любой MCP-сервер по mcpServers-конфигу (url / command), CLI + окно
     └──setup───▶ sceneforge-setup.exe: всё сразу (5 программ + примеры + документация + MCP-конфиги) в выбранную папку
```

## Шесть программ

| Файл | Назначение |
|---|---|
| **`build\sceneforge-mcp.exe`** | **Полностью headless** MCP-сервер для ИИ: без окна, без OpenGL, без GUI-библиотек (импортирует только `KERNEL32`/`msvcrt`). Без аргументов — stdio JSON-RPC сервер с 13 инструментами и 2 ресурсами (+2 ресурса работ, если выбрана папка работ). Опции: `--root <dir>`, `--works <dir>`, `--settings <file>`, `--list-tools`, `--check`, `--version`, `--help`. |
| **`build\sceneforge-gui.exe`** | **Графическое приложение** (Win32 + OpenGL 3.3): окно с меню File/View/Animation/Works/Help, строка статуса, орбитальная камера, клипы/timeline/пауза/рестарт/шаг, drag&drop, «File → Render PNG» (софтверный рендерер), «File → Export GLB», **панель работ ИИ вкладками** (превью, имя, «×» — удалить файл; при первом запуске выбирается папка работ). С флагом `--mcp` **то же живое окно** управляется ИИ по MCP (stdio): к 13 общим инструментам добавляются 6 GUI-инструментов. |
| **`build\sceneforge-connect.exe`** | **Публичный MCP-коннектор для Claude (телефон/веб)**: окно с публичным HTTPS URL, кнопкой «Копировать URL», QR-кодом, пошаговой инструкцией и статистикой. Внутри — локальный Streamable HTTP MCP-сервер (только `127.0.0.1`) и публичный туннель (localhost.run через OpenSSH, резервно cloudflared). Поддерживает `--console`, `--no-tunnel`, `--qr <text>`, `--port`, `--root`, `--works`, `--settings`, `--token`, `--tunnel`. |
| **`build\mcp-client.exe`** | **Универсальный MCP-клиент** (не только для SceneForge): конфиг `mcpServers` (как в Claude Desktop/Cursor) или `mcp` (OpenCode), серверы `url` (Streamable HTTP/HTTPS, SSE, `Mcp-Session-Id`, заголовки, Bearer-токен) и `command`/`args` (stdio). CLI (`--list/--info/--tools/--resources/--read/--prompts/--prompt/--call/--ping/--check/--png-info`) и окно Win32 (список серверов, редактор конфига, инструменты, аргументы, ответ, превью PNG). Собственный PNG-декодер, WinHTTP/Schannel, без внешних зависимостей. |
| `build\sceneforge.exe` | Единый CLI (`validate/info/render/export/new/view/work/mcp`) — для скриптов и обратной совместимости; `view` открывает то же окно, что и `sceneforge-gui.exe`. |
| **`build\sceneforge-setup.exe`** | **Отдельный автономный установщик** (Win32-окно или `--silent`): в себя уже встроены все 5 программ, примеры, JSON-схема, `README.md` и `AGENTS.md`. Пользователь выбирает папку установки и папку работ — установщик записывает туда программы и документацию, `sceneforge-gui.settings.json` с выбранной папкой работ, универсальный `sceneforge-mcp.json` (в папку установки и в папку работ), `mcp_servers.json` (mcp-client / Claude Desktop / Cursor) и `opencode.json` (OpenCode). Существующие работы, чужие файлы и чужие MCP-конфиги не перезаписывает и не удаляет. Режим «У меня уже есть движок» выбирает папку с файлами SceneForge и обновляет их; кнопка «Обновление» проверяет GitHub Releases и ставит новую версию. |

```
ИИ ◀──stdio JSON-RPC──▶ sceneforge-mcp.exe        (headless: строит, валидирует, рендерит, сохраняет работы)
Человек ◀──мышь/клавиатура──▶ sceneforge-gui.exe   (окно: вкладки работ, смотрит, крутит камеру, клипы)
ИИ ◀──stdio JSON-RPC──▶ sceneforge-gui.exe --mcp  (управляет тем же окном: open/control/screenshot/render/works)
папка работ ИИ (один файл <id>.sfwork.json на работу) ◀──▶ вкладки в GUI, MCP-ресурсы sceneforge://works/<id>, CLI work
Claude (телефон/веб) ◀──HTTPS Streamable HTTP──▶ туннель ◀──▶ sceneforge-connect.exe ◀──▶ локальный MCP
mcp-client.exe ◀──stdio / Streamable HTTP──▶ любой MCP-сервер (sceneforge-mcp.exe, туннель, другие)
```

## Возможности

- **Декларативный формат сцены v1** — только JSON; мягкие значения по умолчанию, строгая валидация, подсказки
  «did you mean» (расстояние Левенштейна), авто-сортировка ключей/событий, авто-уникализация id, комментарии
  через `$`/`_`/`description`.
- **11 типов мешей**: 7 базовых примитивов (`box`, `sphere`, `plane`, `cylinder` в т.ч. усечённый конус, `cone`,
  `torus`, `capsule`) и 4 процедурных для детализированных моделей: **`extrude`** (выдавливание 2D-контура с
  отверстиями и фаской-bevel), **`lathe`** (тело вращения по профилю), **`sweep`** (труба вдоль 3D-ломаной),
  **`helix`** (винтовая пружина).
- **Иерархия узлов**: `parent`/`children`, пустые узлы-пивоты, TRS + кватернионы, `visible` (с наследованием).
- **PBR-материалы (GGX Cook-Torrance)**: цвет, металличность, шероховатость, эмиссия, прозрачность,
  двусторонность.
- **Аналитическое студийное окружение (IBL-lite)**: 6 мягких источников (key/rim/fill/фронтальный софтбокс/
  верхняя полоса/отражение от пола) в отражениях и диффузном свете; `render.environment`, `render.envIntensity`.
- **Свет**: directional, spot (`angle` — полуугол конуса 1..90°, `penumbra` 0..1, `direction` вращается с узлом)
  и point (затухание, `range`), до 16 источников. **Тени** (`"shadow": true`, до 4 источников в кадре):
  directional — ортогональная shadow map 1536², spot — перспективная 1024², point — кубическая 6×512²;
  PCF 3×3, slope-scaled bias. Ambient, экспозиция, ACES-тонмаппинг, sRGB.
- **Софтверный рендерер**: z-буфер, отсечение ближней плоскостью, перспективно-корректная интерполяция,
  суперсэмплинг 1–4×, градиентный фон, полупрозрачность с сортировкой, детерминизм до байта.
- **Анимации**: клипы с треками `position/rotation/scale/color/emissive/opacity/intensity/visible`,
  22 easing-функции, режимы `loop/once/pingpong`, скорость, `autoplay`, декларативный `timeline`
  (`play/crossfade/stop`). Всё вычисляется без состояния — поза зависит только от абсолютного времени `t`.
- **Авто-камера**: если не задать `position`, камера сама кадрирует сцену (игнорируя плоскости-полы).
- **glTF 2.0**: экспорт `.glb` (меши с нормалями/UV/индексами, материалы, иерархия, `KHR_lights_punctual`,
  запечённые анимации); импорт `.glb` (геометрия, материалы, иерархия) прямо из JSON сцены через `"gltf"`.
- **MCP-сервер** (stdio, JSON-RPC 2.0): в headless-версии 13 инструментов и 2 ресурса (+ ресурсы работ, если
  выбрана папка работ); в GUI-версии с `--mcp` ещё 6 инструментов живого окна. Возврат изображений base64 PNG.
  У всех 13 общих инструментов есть `annotations` (`readOnlyHint`, `destructiveHint`, `openWorldHint=false`),
  которые требует Claude.
- **Работы ИИ**: выбранная папка, одна работа = один самодостаточный файл `<id>.sfwork.json` (сцена/анимация +
  встроенная base64-миниатюра PNG + метаданные `format: "sceneforge.work"`); в GUI — вкладки с превью и кнопкой
  «×» (удаление = удаление файла); `sceneforge_save_work/list/load/view_work/delete_work` (`save_work`/`load_work` возвращают превью-картинку, `view_work` рендерит работу в PNG) и MCP-ресурсы
  `sceneforge://works` / `sceneforge://works/<id>`; CLI `sceneforge work save/list/show/delete`. Чужие файлы в
  папке игнорируются. Папка выбирается при первом запуске GUI и запоминается в `sceneforge-gui.settings.json`.
  В выбранной папке автоматически создаётся **универсальный MCP-конфиг** `sceneforge-mcp.json` (один файл с
  блоками `mcpServers` и `mcp`, указывающий на `sceneforge-mcp.exe --root <проект> --works <папка работ>`);
  кнопка «Сбросить» на панели работ очищает выбор папки и удаляет этот конфиг (работы не удаляются); CLI `work mcp`.
- **Remote MCP для Claude с телефона** (`sceneforge-connect.exe`): Streamable HTTP (stateless), секрет в пути
  `/<token>/mcp`, публичный HTTPS-туннель (localhost.run / cloudflared), QR-код, мобильная страница-помощник
  с кнопкой копирования, авто-уменьшение рендеров в remote-режиме (до 480 px, `ssaa=1`, результат ≤ ~150 000 символов).
- **Универсальный MCP-клиент** (`mcp-client.exe`): один JSON-конфиг `mcpServers` — и удалённые серверы
  (`url`, Streamable HTTP/HTTPS через WinHTTP + Schannel, SSE-ответы, сессии, пользовательские заголовки,
  Bearer-токен), и локальные (`command` + `args`, пайпы stdin/stdout, Job Object, таймаут, дренаж stderr).
  Понимает и формат OpenCode (`mcp` с `type: remote|local`, `command` массивом, `environment`). Инструменты,
  ресурсы, промпты, вызов с шаблоном аргументов из `inputSchema`, вывод текста/JSON и сохранение PNG;
  CLI и окно Win32 с превью картинки (свой PNG-декодер: inflate + фильтры 0..4, типы 0/2/3/4/6).
- **Установщик** (`sceneforge-setup.exe`): один автономный exe со встроенными программами, примерами, схемой и
  документацией. Окно с выбором папки установки и папки работ (или `--silent --dir <папка> [--works <папка>] --json`):
  записывает всё в выбранную папку и создаёт все MCP-конфиги — универсальный `sceneforge-mcp.json` (`mcpServers` + `mcp`),
  `mcp_servers.json` для `mcp-client.exe`/Claude Desktop/Cursor и `opencode.json` для OpenCode, а также
  `sceneforge-gui.settings.json` с папкой работ. Повторная установка восстанавливает программы, сохраняя работы,
  настройки и чужие файлы.
- **GUI (Win32 + WGL, OpenGL 3.3 core)**: меню, статусная строка, орбитальная камера, панорамирование, зум,
  клипы/timeline, drag&drop, скриншоты (`--shot` — только 3D-кадр, `--shot-window` — всё окно с вкладками),
  рендер PNG софтверным рендерером, экспорт GLB, панель работ ИИ (вкладки с миниатюрами, «×», выбор папки,
  F6, режим просмотра); GL-превью повторяет софтверный рендер (GGX + окружение + свет spot + тени PCF +
  прозрачность + ACES).
- **Ноль внешних зависимостей**: собственные JSON, PNG, base64, math, glTF, рендер, MCP, Win32/OpenGL GUI.

## Сборка

Требуется Windows x64 и `g++` из w64devkit (в этом окружении — `D:\AI\tools\w64devkit\w64devkit\bin\g++.exe`).
Ничего дополнительно устанавливать не нужно.

```powershell
cd D:\AI\projects\sceneforge
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1
# или: build.bat
```

Результат — шесть статически слинкованных исполняемых файлов в `build\` (компиляция ~2–3 мин):

- `sceneforge.exe` — CLI + `view` (линкует GUI-библиотеки);
- `sceneforge-mcp.exe` — headless MCP (без GUI/OpenGL);
- `sceneforge-gui.exe` — GUI (`-mwindows`, без консольного окна; stdio работает при перенаправлении/`--mcp`);
- `sceneforge-connect.exe` — публичный MCP-коннектор (`-mwindows`; манифест с Common Controls v6 и DPI-awareness
  встраивается через `windres` из `src\connect.rc`/`src\connect.manifest`; линкует `ws2_32`, `bcrypt`);
- `mcp-client.exe` — универсальный MCP-клиент (`-mwindows`; манифест из `src\mcp_client.rc`/`src\mcp_client.manifest`;
  линкует `comctl32`, `comdlg32`, `winhttp`; собственные `json.cpp`, `png.cpp`, `mcp_client*.cpp`, `mcp_transport.cpp`,
  `mcp_image.cpp`);
- `sceneforge-setup.exe` — установщик (`-mwindows`; `src\installer.cpp`, `json.cpp`, `mcp_config.cpp`; манифест из
  `src\setup.manifest`; линкует `comctl32`, `shell32`, `ole32`, `winhttp`). `build.ps1` генерирует `build\setup_payload.rc`
  и через `windres` встраивает в exe RCDATA-ресурсы: пять программ, `examples\*.json`, `schema\scene.schema.json`,
  `README.md`, `AGENTS.md` (поэтому установщик автономный — один файл ~11 МБ). Без `windres` собирается вариант
  без встроенных файлов (берёт их рядом с собой).

Скрипт сам добавляет `g++` в `PATH`, использует `TEMP/TMP = D:\AI\temp`.

## Быстрый старт

```powershell
$sf  = "D:\AI\projects\sceneforge\build\sceneforge.exe"
$mcp = "D:\AI\projects\sceneforge\build\sceneforge-mcp.exe"
$gui = "D:\AI\projects\sceneforge\build\sceneforge-gui.exe"

# --- CLI ---
& $sf new product -o my_scene.json          # шаблон: basic | product | animation | empty
& $sf validate my_scene.json                # проверка (код возврата 0 = OK, 2 = ошибки)
& $sf info my_scene.json                    # сводка по сцене
& $sf render my_scene.json -o out.png       # рендер текущего кадра (t=0)
& $sf render examples\pistol.json --clip reload --time 1.2 -o reload.png
& $sf render examples\animation.json --frames 0,0.2,0.4,0.6,0.8,1.0 --sheet sheet.png --width 400 --height 300
& $sf export examples\showcase.json -o showcase.glb --fps 30

# --- Работы ИИ (одна работа = один файл <id>.sfwork.json) ---
& $sf work save examples\pistol.json --works D:\AI\my_works --title "Мой пистолет" --id my-pistol
& $sf work list --works D:\AI\my_works      # список (с --json — для скриптов)
& $sf work show my-pistol --works D:\AI\my_works
& $sf work delete my-pistol --works D:\AI\my_works   # удаляет файл работы
& $sf work mcp --works D:\AI\my_works       # универсальный MCP-конфиг sceneforge-mcp.json в папке работ

# --- GUI (для человека) ---
& $gui                                      # откроет examples\pistol.json; при первом запуске спросит папку работ
& $gui examples\showcase.json               # открыть конкретную сцену
& $gui examples\pistol.json --clip reload --time 1.2 --pause
& $gui examples\pistol.json --shot out.png --width 960 --height 640 --clip fire --time 0.35
& $gui --works D:\AI\my_works --open-work my-pistol     # папка работ и открытая вкладка
& $gui --works D:\AI\my_works --shot-window win.png     # снимок всего окна (вкладки + 3D + статус)
& $gui examples\pistol.json --mcp           # окно + MCP-сервер по stdio (ИИ управляет этим окном)

# --- Headless MCP (для ИИ) ---
& $mcp --check                              # самопроверка
& $mcp --list-tools                         # список инструментов (13)
& $mcp --root D:\AI\projects\sceneforge     # stdio MCP-сервер (без окна и OpenGL); папку работ возьмёт из настроек GUI
& $mcp --root D:\AI\projects\sceneforge --works D:\AI\my_works   # явная папка работ

# --- Remote MCP для Claude с телефона ---
$connect = "D:\AI\projects\sceneforge\build\sceneforge-connect.exe"
& $connect                                  # окно: публичный URL, QR, «Копировать URL», инструкция, статистика
& $connect --console --no-tunnel            # без окна и без туннеля: печатает URL и ждёт EOF stdin
& $connect --qr "https://example.com/abc"   # напечатать ASCII QR-код и выйти

# --- Универсальный MCP-клиент (CLI + окно) ---
$mc = "D:\AI\projects\sceneforge\build\mcp-client.exe"
& $mc                                       # окно: конфиг mcp_servers.json (или --config <file>)
& $mc --check                               # проверить конфиг (код 0 = OK)
& $mc --list                                # серверы из конфига: имя, транспорт, цель
& $mc --info local                          # подключиться и показать serverInfo/capabilities/инструкции
& $mc --tools local                         # инструменты сервера
& $mc --call local sceneforge_validate --args '{"scene":{"version":1,"nodes":[{"id":"b","mesh":"box"}]}}'
& $mc --call local sceneforge_render --args-file args.json --out out   # сохранит out\image_1.png
& $mc --read local sceneforge://guide       # прочитать MCP-ресурс
& $mc --shot window.png --connect '*' --run sceneforge_render --args-file args.json   # скриншот окна

# --- Установщик (всё в одну выбранную папку + все MCP-конфиги) ---
$setup = "D:\AI\projects\sceneforge\build\sceneforge-setup.exe"
& $setup                                    # окно: выбрать папку установки и папку работ, «Установить»
& $setup --dir D:\AI\SceneForge --works D:\AI\my_works --silent --json   # тихая установка + отчёт JSON
& "D:\AI\SceneForge\mcp-client.exe" --config D:\AI\my_works\sceneforge-mcp.json --tools sceneforge
```

## CLI

| Команда | Описание |
|---|---|
| `sceneforge validate <scene.json>` | Проверить сцену. Ошибки: `ERROR путь: сообщение (did you mean ...?)`. Коды: 0 — OK (возможны WARN), 2 — ошибки. |
| `sceneforge info <scene.json>` | Сводка: настройки рендера, камера, узлы (меши/материалы/свет/скрытые), клипы, треки, timeline. |
| `sceneforge render <scene.json> [опции]` | Отрендерить PNG. |
| `sceneforge export <scene.json> -o <out.glb> [--fps N]` | Экспорт в бинарный glTF 2.0 (по умолчанию 30 fps). |
| `sceneforge new <basic\|product\|animation\|empty> [-o file.json]` | Создать стартовую сцену (без `-o` печатает в stdout). |
| `sceneforge view <scene.json>` | Открыть окно GUI (то же, что `sceneforge-gui.exe <scene.json>`). |
| `sceneforge work save <scene.json> [--title <name>] [--id <id>] [--kind scene\|animation\|auto] [--no-preview] [--new] [--time <t>] [--json]` | Сохранить работу ИИ: один файл `<id>.sfwork.json` (сцена + встроенная миниатюра) в папке работ, заодно создаёт/обновляет универсальный `sceneforge-mcp.json`. По умолчанию обновляет работу с тем же id/названием (`--new` — всегда новый файл), `source: "json"`. `--json` печатает метаданные работы. |
| `sceneforge work list [--json]` | Список работ в папке работ (новые сверху; чужие файлы игнорируются); в JSON есть `mcpConfig` — путь универсального MCP-конфига. |
| `sceneforge work show <id\|title\|file>` | Напечатать JSON-конверт работы (сцена + превью). |
| `sceneforge work delete <id\|title\|file>` | Удалить работу — удаляет её файл из папки работ. |
| `sceneforge work mcp [--json]` | Создать папку (если её нет) и записать/обновить универсальный MCP-конфиг `sceneforge-mcp.json` в папке работ; печатает путь (с `--json` — `{worksDir, mcpConfig}`). |
| `sceneforge mcp [--root <dir>] [--works <dir>] [--settings <file>]` | MCP-сервер по stdio (старый способ; для ИИ предпочтительнее `sceneforge-mcp.exe`). |
| `sceneforge help` / `version` | Справка / версия. |

Команды `work` принимают `--works <dir>` или `--settings <file>`; без них папка берётся из env `SCENEFORGE_WORKS`,
затем из файла настроек GUI (`sceneforge-gui.settings.json` рядом с exe). Если папка не выбрана — код 1 и
подсказка `no works folder`. `work save --works <новая папка>` создаёт папку при первой записи.

Опции `render`:

| Опция | Значение |
|---|---|
| `-o`, `--out <file.png>` | Выходной файл (по умолчанию `render.png`). |
| `--time <t>`, `-t <t>` | Момент времени анимации в секундах (по умолчанию 0). |
| `--clip <name>`, `-c <name>` | Воспроизвести только указанный клип (время `--time` — локальное время клипа). |
| `--width <N>`, `--height <N>` | Размер кадра (по умолчанию — из `render.width/height` сцены, 16..4096). |
| `--ssaa <1..4>` | Суперсэмплинг (по умолчанию — из сцены). |
| `--camera x,y,z` | Переопределить позицию камеры. |
| `--target x,y,z` | Переопределить точку взгляда (нужна `--camera`, если у сцены нет явной позиции камеры). |
| `--fov <deg>` | Переопределить угол обзора (авто-кадрирование сохраняется). |
| `--frames t1,t2,...` | Отрендерить несколько моментов времени (отдельные `*_f00.png, *_f01.png...`). |
| `--sheet <file.png>` | Вместе с `--frames`: собрать контактный лист-сетку в один PNG. |
| `--cols <N>` | Число колонок в контактном листе (по умолчанию ≈ квадратная сетка). |

## GUI (`sceneforge-gui.exe`)

Окно Win32 с дочерним OpenGL 3.3 core canvas (создаётся через `wglCreateContextAttribsARB`; если драйвер не
даёт 3.3 — используется обычный контекст), меню, строка статуса, орбитальная камера, анимация в реальном времени.
Без сцены автоматически открывается `examples\pistol.json` (или `showcase.json`), иначе — встроенная сцена.

| Управление | Действие |
|---|---|
| ЛКМ + перетаскивание | Вращение камеры вокруг цели |
| ПКМ + перетаскивание (или Shift+ЛКМ) | Панорамирование |
| Колесо мыши | Приближение/отдаление |
| Двойной клик | Сброс камеры |
| `Space` | Пауза / продолжить |
| `R` | Рестарт анимации (с начала клипа/timeline) |
| `0` | Режим `timeline` / `autoplay` |
| `1`…`9` | Воспроизвести клип по номеру |
| `Home` / `F` | Сбросить камеру / вписать сцену |
| `Ctrl+O` / `F5` | Открыть файл / перезагрузить файл |
| `Ctrl+S` | «Render PNG» — софтверный рендер текущего кадра в файл |
| `Ctrl+E` | «Export GLB» — экспорт сцены в `.glb` |
| `F6` | Обновить вкладки работ из папки |
| `F1` | Подсказка по управлению |
| `Esc` | Выход |
| Drag&drop | Перетащить `.json` сцены в окно |

Меню: **File** (Open, Reload, Render PNG (software), Export GLB, Exit), **View** (Reset Camera, Fit Scene,
Shadows, Studio Environment), **Animation** (Play/Pause, Restart, Timeline/Autoplay, список клипов с временем),
**Работы** (Выбрать папку работ…, Обновить вкладки, Открыть папку в проводнике, Записать MCP-конфиг в папку
работ, Сохранить сцену как работу, Сбросить папку работ и MCP…),
**Help** (Controls, About). В статусной строке: сцена, режим/клип, время/длительность, playing/PAUSED, fps,
число узлов/клипов/света.

### Работы ИИ в окне (вкладки)

Над 3D-вьюером (высота 96 px) показываются работы из выбранной папки: вкладка = миниатюра 76×56 из
встроенного превью, название, бейдж `Сцена`/`Анимация` и источник (`mcp`, `json`, `gui`), кнопка «×».
Клик по вкладке открывает работу в 3D-вьюере (её сцена/анимация загружается, вкладка подсвечивается оранжевой
рамкой), «×» удаляет работу — **удаляется её файл** из папки. При переполнении — стрелки ‹ › и колесо мыши.
Список обновляется автоматически (раз в ~1.2 с по изменению файлов папки), так что работа, сохранённая ИИ
через MCP или CLI, появляется вкладкой сама, без перезапуска. `Ctrl+O`/drag&drop сбрасывают активную вкладку
(открытая сцена больше не привязана к работе). Меню «Работы → Сохранить сцену как работу» сохраняет текущую
сцену в папку с `source: "gui"` (название по умолчанию — `name` сцены; существующая работа с тем же id
обновляется), после чего вкладка с превью появляется сверху.

Справа на панели работ — кнопка **«Сбросить»**: после подтверждения выбор папки забывается (в
`sceneforge-gui.settings.json` очищается `worksDir`), сгенерированный универсальный MCP-конфиг
`sceneforge-mcp.json` удаляется из папки, а окно переходит в режим просмотра с кнопкой «Выбрать папку…».
Сами работы (`.sfwork.json`) не удаляются; чужой файл `sceneforge-mcp*.json` (без маркера
`"format": "sceneforge.mcp"`) тоже не трогается. То же действие — пункт меню «Работы → Сбросить папку работ и
MCP…» и MCP-инструмент `sceneforge_gui_works {action: "reset"}`. Пункт «Работы → Записать MCP-конфиг в папку
работ» пересоздаёт/обновляет конфиг вручную.

**Папка работ.** При первом интерактивном запуске показывается диалог выбора папки (предлагается `works`
рядом с exe или `..`); путь сохраняется в `sceneforge-gui.settings.json` рядом с exe
(`{"version":1,"worksDir":"..."}`, `--settings <file>` — другой файл) и при следующих запусках не спрашивается.
Если сохранённая папка недоступна (удалена, нет прав, диск отключён) — вопрос «Выбрать другую папку?»;
«Нет» — **режим просмотра**: вместо вкладок узкая полоса (30 px) с сообщением и кнопкой «Выбрать папку…»,
сцены открываются, но работы не показываются и не сохраняются. Явный `--works <dir>` создаёт папку при первой
записи. При выборе папки (диалог, старт, `--works`) и при сохранении работы в неё автоматически пишется
универсальный MCP-конфиг `sceneforge-mcp.json` (см. «Универсальный MCP-конфиг в папке работ» ниже). В
автоматическом режиме (`--mcp`, `--shot`, `--shot-window`, `--no-works`) диалоги не показываются.

Опции командной строки `sceneforge-gui.exe`:

| Опция | Значение |
|---|---|
| `[scene.json]` | Открыть сцену (по умолчанию — `examples\pistol.json` или `showcase.json` рядом с exe). |
| `--clip <name>`, `-c <name>` | Запустить клип по имени. |
| `--time <sec>`, `-t <sec>` | Начальное время (timeline или клипа). |
| `--pause` | Стартовать на паузе. |
| `--width <n>`, `--height <n>` | Размер области просмотра 3D (по умолчанию 1180×800); панель работ и строка статуса добавляются к клиентской высоте окна. |
| `--works <dir>`, `-w <dir>` | Папка работ ИИ (переопределяет сохранённую настройку; не записывается в настройки). |
| `--settings <file>` | Файл настроек с `"worksDir"` (по умолчанию `sceneforge-gui.settings.json` рядом с exe). |
| `--open-work <id\|title\|file>` | Открыть сохранённую работу при запуске (её вкладка станет активной; нет работы — код 2). |
| `--no-works` | Режим просмотра: без вкладок работ и без диалогов. |
| `--shot <out.png>` | Автоматика: нарисовать GL-кадр (ровно `width×height`), сохранить PNG и выйти (без диалогов). |
| `--shot-window <out.png>` | Автоматика: снимок всего клиента — вкладки работ + 3D-кадр + строка статуса (`width × (height + панель + 26)`), и выйти. |
| `--mcp` | Поднять MCP-сервер по stdio внутри GUI-процесса (ИИ управляет этим же окном). |
| `--root <dir>` | Рабочая папка MCP (для относительных путей). |
| `--version`, `--help`/`-h` | Версия / справка. |

GL-превью повторяет софтверный рендер: шейдеры GLSL 330 реализуют GGX Cook-Torrance и то же аналитическое
студийное окружение (6 лобов), тени — shadow map 1536² + PCF 3×3 для первого directional- или spot-источника
с `shadow: true` (чтение через `texelFetch` из depth-текстуры FBO; у spot — перспективная проекция и линейная
глубина), фон — градиентный fullscreen-треугольник, прозрачность — сортировка back-to-front, `visible` с наследованием,
свет из анимированных `poses` (цвет/яркость; spot с конусом `angle`/`penumbra`), ACES + sRGB, `doubleSided`.
Кубические тени point-источников считает софтверный рендерер (CLI/MCP `render`, GUI «Render PNG»), в GL-превью
point-свет светит без теней.

## Примеры (`examples/`)

| Файл | Что демонстрирует |
|---|---|
| `basic.json` | Минимум: пол, куб, один directional-свет с тенью, авто-камера. |
| `product.json` | «Товарная» сцена: подиум, металлический тор, 3 источника света (key/rim/fill), автовращение. |
| `animation.json` | Анимация: прыгающий шар (easeInQuad/easeOutQuad + squash & stretch), вращающийся куб, `timeline` с `crossfade`. |
| `showcase.json` | Примитивы, иерархия (пивот с «луной»), прозрачная сфера, эмиссия, 4 света, 3 клипа (`showcase`, `drop` с `easeOutBounce`/`easeOutElastic`, `moon_orbit`), `pingpong`/`once`/`loop`, `timeline`. |
| `robot.json` | Персонаж-робот целиком из примитивов (37 узлов, своя иерархия, цвета материалов, 4 света) и 3 клипа: `idle`, `wave` (`easeOutBack`), `jump` (`easeOutBounce`); `timeline` переключает их кроссфейдами. |
| `pistol.json` | **Детализированный пистолет** (77 узлов): `extrude` (затвор, рама, рукоять, магазин, спусковая скоба, пластины с вырезами и bevel), `lathe` (ствол, дульный срез, патрон, винты, прицелы), `sweep` (скоба), `helix` (возвратная пружина), `torus`/`box`/`cylinder`; отдельный пивот `pistol` и отдельный узел магазина `mag`; 4 клипа (`idle`, `fire`, `inspect`, `reload`, треки `visible` для вспышки и гильзы, `opacity`/`emissive`/`intensity` для вспышки и света) + `timeline` с `crossfade`. Сгенерирован `tools/gen_pistol.mjs`. |

`basic`, `product`, `animation` созданы шаблонами `sceneforge new`; `showcase.json`, `robot.json` и `pistol.json`
написаны с нуля (пистолет — скриптом-генератором `tools/gen_pistol.mjs`, перезапуск: `node tools/gen_pistol.mjs`).

## Формат сцены

Кратко: `version`, `name`, `render`, `camera`, `lights` (шорткаты света), `nodes` (узлы с `mesh`/`light`/`gltf`/
`material`/`children`/`parent`/`visible`), `animations` (`clips`, `autoplay`, `timeline`).

- **Подробное руководство для ИИ и людей**: [`AGENTS.md`](AGENTS.md)
- **JSON Schema (draft 2020-12)**: [`schema/scene.schema.json`](schema/scene.schema.json)
- В самом движке: `sceneforge help`, MCP-инструменты `sceneforge_docs` / `sceneforge_schema`.

```json
{
  "version": 1,
  "name": "hello",
  "render": { "width": 800, "height": 600, "ssaa": 2, "environment": true, "envIntensity": 1.0,
              "background": { "top": "#1b2438", "bottom": "#07090f" } },
  "lights": [
    { "id": "sun", "type": "directional", "direction": [-1, -1, 0.4], "color": "#fff4e0", "intensity": 2.3, "shadow": true },
    { "id": "spot", "type": "spot", "position": [2, 3, 2], "direction": [-0.6, -1, -0.5], "color": "#ffe2a8",
      "intensity": 30, "range": 12, "angle": 28, "penumbra": 0.35, "shadow": true }
  ],
  "nodes": [
    { "id": "ground", "mesh": { "type": "plane", "size": 400 }, "material": { "color": "#2c3340", "roughness": 0.95 } },
    { "id": "bracket", "position": [0, 0.5, 0], "rotation": [0, 25, 0],
      "mesh": { "type": "extrude", "points": [[-0.6, -0.4], [0.6, -0.4], [0.7, 0.2], [0.0, 0.6], [-0.7, 0.2]],
                "holes": [[[-0.2, -0.1], [0.2, -0.1], [0.2, 0.15], [-0.2, 0.15]]], "depth": 0.2, "bevel": 0.02 },
      "material": { "color": "#c9a24a", "metallic": 0.9, "roughness": 0.28 } },
    { "id": "spring", "position": [1.2, 0.5, 0],
      "mesh": { "type": "helix", "radius": 0.25, "tube": 0.035, "height": 0.9, "coils": 6 },
      "material": { "color": "#b8bcc4", "metallic": 1.0, "roughness": 0.25 } }
  ],
  "animations": {
    "clips": {
      "spin": { "duration": 2, "loop": "loop",
        "tracks": [ { "node": "bracket", "property": "rotation", "keys": [[0, [0, 25, 0]], [2, [0, 385, 0]]] } ] }
    },
    "autoplay": "spin"
  }
}
```

## Работы ИИ (папка работ, один файл на работу)

Готовая сцена или анимация сохраняется как **работа** — один самодостаточный файл `<id>.sfwork.json` в
выбранной папке работ. Его можно скопировать, перенести или удалить одним действием; exe и установщик не нужны.

```json
{
  "format": "sceneforge.work", "version": 1,
  "id": "my-pistol", "title": "Мой пистолет", "kind": "animation", "source": "mcp",
  "created": "2026-12-30T10:00:00Z", "updated": "2026-12-30T10:05:00Z",
  "nodes": 77, "clips": 4, "duration": 13.05,
  "preview": "iVBORw0KGgo... (base64 PNG ~160×107)",
  "scene": { "...": "исходный JSON сцены (version, camera, lights, nodes, animations)" }
}
```

- `kind` — `scene` (нет клипов/timeline) или `animation` (есть клипы/timeline), по умолчанию авто;
  `source` — кто сохранил: `mcp`, `json` (CLI), `gui`.
- `preview` — встроенная миниатюра (base64 PNG, рендерится софтверным рендерером на `time`, по умолчанию 0.35 с);
  `preview: false` / `--no-preview` — без миниатюры. `scene` — полный JSON сцены, так что файл самодостаточен.
- Сохранение с тем же id/названием обновляет работу на месте (файл один, `created` сохраняется); `--new` /
  `overwrite: false` — всегда новый файл. Id — slug названия (кириллица сохраняется), явный `id` — как указан.
- В папке могут лежать и другие файлы: читаются только `*.sfwork.json` с `"format": "sceneforge.work"` и
  объектом `"scene"`; чужие и битые файлы игнорируются при листинге и никогда не удаляются.

**Где лежит папка работ** (одинаково для GUI, `sceneforge-mcp.exe`, `sceneforge-connect.exe` и CLI `work`):
`--works <dir>` (у CLI также `-w`) → env `SCENEFORGE_WORKS` → файл настроек
`sceneforge-gui.settings.json` рядом с exe (`{"version":1,"worksDir":"..."}`; другой файл — `--settings <file>`
или env `SCENEFORGE_SETTINGS`). GUI записывает выбранную при первом запуске папку в этот файл, поэтому
`sceneforge-mcp.exe` без `--works` сразу сохраняет работы туда же, куда смотрит окно.

| Кто | Как работает с работами |
|---|---|
| GUI `sceneforge-gui.exe` | Вкладки сверху окна (превью, название, «×»), клик — открыть в 3D-вьюере, «×» — удалить файл; справа кнопка «Сбросить» (забыть папку и удалить `sceneforge-mcp.json`); меню «Работы» (папка, обновить, записать MCP-конфиг, сохранить сцену, проводник, сбросить), `F6`, `--open-work <id>`, режим просмотра без папки. |
| MCP (headless / GUI / connect) | Инструменты `sceneforge_save_work`, `sceneforge_list_works`, `sceneforge_load_work`, `sceneforge_delete_work`; ресурсы `sceneforge://works` (список JSON) и `sceneforge://works/<id>` (JSON работы) — только если папка работ настроена. `save_work`/`list_works` поддерживают универсальный `sceneforge-mcp.json` актуальным. |
| GUI MCP (`--mcp`) | То же + `sceneforge_gui_works` (`list/refresh/open/delete/save/reset`) для вкладок живого окна; после сохранения/удаления вкладки обновляются сразу. |
| CLI `sceneforge work` | `save <scene.json>`, `list`, `show <ref>`, `delete <ref>`, `mcp`; `--json`, `--title`, `--id`, `--kind`, `--no-preview`, `--new`, `--time`, `--works`, `--settings`. |

### Универсальный MCP-конфиг в папке работ (`sceneforge-mcp.json`)

В выбранной папке работ SceneForge автоматически держит **один универсальный MCP-конфиг для всех ИИ-клиентов** —
`sceneforge-mcp.json` (рядом с работами; создаётся/обновляется при сохранении работы, старте и выборе папки в GUI,
`work mcp`, `sceneforge_list_works`). Он привязан к этой папке и всегда указывает на `sceneforge-mcp.exe` с
`--root <проект>` и `--works <папка работ>`:

```json
{
  "format": "sceneforge.mcp", "version": 1, "generatedBy": "SceneForge",
  "worksDir": "D:\\AI\\my_works", "root": "D:\\AI\\projects\\sceneforge",
  "mcpServers": {
    "sceneforge": {
      "command": "D:\\AI\\projects\\sceneforge\\build\\sceneforge-mcp.exe",
      "args": ["--root", "D:\\AI\\projects\\sceneforge", "--works", "D:\\AI\\my_works"],
      "cwd": "D:\\AI\\projects\\sceneforge", "timeout": 120
    }
  },
  "mcp": {
    "sceneforge": {
      "type": "local",
      "command": ["D:\\AI\\projects\\sceneforge\\build\\sceneforge-mcp.exe", "--root", "D:\\AI\\projects\\sceneforge", "--works", "D:\\AI\\my_works"],
      "enabled": true
    }
  }
}
```

- Блок `mcpServers` читают `mcp-client.exe`, Claude Desktop, Cursor и др.; блок `mcp` — OpenCode. Один файл
  подходит любому клиенту (проверка: `mcp-client.exe --config <папка работ>\sceneforge-mcp.json --tools sceneforge`).
- Папку работ пользователь выбирает как угодно (в GUI — тем же выбором папки, что и для сохранений); конфиг
  создаётся/обновляется автоматически именно в этой папке. Если имя `sceneforge-mcp.json` уже занято чужим файлом
  (без маркера `"format": "sceneforge.mcp"`), он не перезаписывается — берётся `sceneforge-mcp-1.json`, `-2` и т.д.
- **Сбросить**: кнопка «Сбросить» на панели работ, пункт меню «Работы → Сбросить папку работ и MCP…» или
  `sceneforge_gui_works {action: "reset"}` очищают выбор папки в настройках и удаляют только сгенерированные
  SceneForge конфиги (`format: "sceneforge.mcp"`); работы и чужие файлы остаются. После этого окно — в режиме
  просмотра, можно выбрать другую папку («Выбрать папку…»), и конфиг появится в ней.
- Вручную: `sceneforge work mcp [--works <dir> | --settings <file>] [--json]`; в GUI — «Работы → Записать
  MCP-конфиг в папку работ». `root` определяется автоматически (текущая папка с `examples/`/`schema/`, иначе
  каталог проекта рядом с exe).

## Установщик и обновление (`sceneforge-setup.exe`)

Отдельная программа `sceneforge-setup.exe` ставит SceneForge в **любую выбранную пользователем папку** и сразу
создаёт там всё необходимое, включая MCP-конфиги. В установщик уже встроены пять программ, примеры, схема и
документация — достаточно одного exe. Сеть нужна только для кнопки «Обновление» / `--check-update` / `--update`
(GitHub Releases репозитория `rpa861-ship-it/sceneforge`, WinHTTP + проверка SHA-256).

```powershell
# Окно: выбор режима («Установить SceneForge в выбранную папку» или «У меня уже есть движок — выбрать папку
# с файлами SceneForge»), папки установки и работ, «Установить» / «Обновить файлы», «Обновление» (GitHub), журнал
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe

# Открыть окно сразу в режиме «движок уже есть» с выбранной папкой
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --existing D:\TEST

# Тихая установка / обновление существующей папки (для скриптов и автотестов)
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --dir D:\AI\SceneForge --works D:\AI\my_works --silent --json
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --existing D:\TEST --silent --json

# Проверка обновлений на GitHub (JSON или текст; код 0 — проверка удалась, 1 — ошибка сети/сервера)
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --check-update --json

# Скачать новый sceneforge-setup.exe из последнего релиза, проверить SHA-256 и установить в папку
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --update --existing D:\TEST --json
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --version    # SceneForge Setup 1.1.0
& D:\AI\projects\sceneforge\build\sceneforge-setup.exe --help
```

**Режимы работы**

- **Новая установка** (`--dir <папка>` или радиокнопка «Установить SceneForge в выбранную папку»): записывает
  программы, примеры, схему, документацию, настройки и MCP-конфиги; если в папке уже есть движок, окно само
  переключается в режим «уже есть», а `--dir` по-прежнему работает как установка/переустановка.
- **Движок уже есть** (`--existing <папка>` или радиокнопка «У меня уже есть движок — выбрать папку с файлами
  SceneForge»): установщик проверяет, что в папке действительно есть файлы SceneForge (`sceneforge.exe`,
  `sceneforge-gui.exe`, `sceneforge-mcp.exe`, `sceneforge-connect.exe`, `mcp-client.exe`); если их нет —
  ошибка (exit 1, `ok:false`, в папку ничего не пишется). Если есть — обновляет/восстанавливает программы,
  примеры, схему, документацию и конфиги, **сохраняя** работы `*.sfwork.json`, выбранную папку работ, настройки
  и чужие файлы. В окне под полем папки показывается строка «Движок найден: …» / «Файлы SceneForge не найдены…».
- В окне: радиокнопки режима, поля «Папка SceneForge» и «Папка работ ИИ» с кнопками «Обзор…», строка
  автоопределения движка, галочка «Запустить SceneForge после установки», кнопки «Установить» / «Обновить файлы»
  (меняется по режиму), **«Обновление»**, «Открыть папку», «Закрыть», журнал и прогресс-бар. Ошибки показываются
  в журнале и в окне сообщения.
- **Обновление** (кнопка «Обновление» в окне, `--check-update`, `--update`): запрашивает
  `https://api.github.com/repos/rpa861-ship-it/sceneforge/releases/latest` (WinHTTP, редиректы, для localhost —
  без системного прокси), сравнивает `tag_name` с версией установщика, берёт ассет `sceneforge-setup.exe` (или
  первый `*.exe` со словом `setup`). Если версия новее — скачивает во временную папку, сверяет размер и
  `digest` (`sha256:<hex>`, если GitHub его отдал; несовпадение — отказ до установки) и запускает скачанный
  сетап тихо в выбранную папку (`--silent --json`), показывая прогресс и журнал. В окне перед установкой —
  подтверждение с номером версии и текстом «Что нового» из релиза. Свой exe установщик копирует в папку установки
  (`<dir>\sceneforge-setup.exe`), поэтому папка может обновляться сама; если сетап запущен из самой папки
  установки, перед заменой он переименовывает себя в `sceneforge-setup.exe.old`, а при следующем запуске
  удаляет остаток (при невозможности удалить — `MOVEFILE_DELAY_UNTIL_REBOOT`).
- Для тестов и зеркал URL JSON последнего релиза переопределяется `--update-url <url>` или env
  `SCENEFORGE_UPDATE_URL`, репозиторий — `--update-repo <owner/repo>` или env `SCENEFORGE_UPDATE_REPO`.
  Без токена GitHub API даёт 60 запросов/час на IP.
- Будущие релизы публикуются скриптом `tools\publish-release.mjs` (GitHub REST API, без git/gh): тег →
  release → загрузка `build\sceneforge-setup.exe` ассетом `sceneforge-setup.exe` (см. `--help` скрипта).

**Что появляется в выбранной папке установки `<dir>`** (папка работ по умолчанию — `<dir>\works`, если `--works`
не задан и в папке ещё нет `sceneforge-gui.settings.json`):

| Что | Куда |
|---|---|
| Программы | `<dir>\sceneforge.exe`, `sceneforge-mcp.exe`, `sceneforge-gui.exe`, `sceneforge-connect.exe`, `mcp-client.exe` |
| Сам установщик | `<dir>\sceneforge-setup.exe` (копия запущенного сетапа — для кнопки «Обновление»; в `files[]` не входит, поле `setupCopy`) |
| Примеры и схема | `<dir>\examples\*.json` (7 файлов), `<dir>\schema\scene.schema.json` |
| Документация | `<dir>\README.md`, `<dir>\AGENTS.md` |
| Настройки GUI | `<dir>\sceneforge-gui.settings.json` → `{"version": 1, "worksDir": "<папка работ>"}` |
| Универсальный MCP-конфиг | `<dir>\sceneforge-mcp.json` **и** `<папка работ>\sceneforge-mcp.json` — блоки `mcpServers` + `mcp`, `root` = `<dir>`, `worksDir` = папка работ, `command` = `<dir>\sceneforge-mcp.exe` |
| Конфиг для `mcp-client.exe` / Claude Desktop / Cursor | `<dir>\mcp_servers.json` (`mcpServers.sceneforge` → `<dir>\sceneforge-mcp.exe --root <dir> --works <папка работ>`) |
| Конфиг для OpenCode | `<dir>\opencode.json` (`mcp.sceneforge` → `type: "local"`, `command` массивом, `enabled: true`) |

- Папка работ создаётся автоматически (если её нет) и запоминается в `sceneforge-gui.settings.json`, поэтому
  установленный `sceneforge-gui.exe` при первом же запуске открывает именно её и видит работы; `sceneforge-mcp.exe`,
  `mcp-client.exe` и CLI из `<dir>` тоже работают без дополнительных настроек (`mcp-client.exe` без `--config`
  берёт `mcp_servers.json` из папки установки, универсальный конфиг проверяется через
  `mcp-client.exe --config <папка работ>\sceneforge-mcp.json --list/--check/--tools`).
- **Повторная установка** в ту же папку обновляет программы и документацию, восстанавливает недостающие файлы и
  конфиги SceneForge, но сохраняет выбранную ранее папку работ (если `--works` не указан), все работы
  `*.sfwork.json`, чужие файлы и чужие `mcp_servers.json` / `opencode.json` (они не перезаписываются — попадают в
  `skipped` отчёта). Универсальный `sceneforge-mcp.json` при занятом имени чужим файлом пишется как
  `sceneforge-mcp-1.json` (правило то же, что у `worksWriteMcpConfig`).
- Тихий режим: `--dir <папка>` или `--existing <папка>`, `--works <папка>`, `--silent`, `--json`, `--run` /
  `--no-run` (запуск установленного `sceneforge-gui.exe`). Отчёт JSON установки: `ok`, `error`, `target`,
  `worksDir`, `settings`, `settingsPreserved`, `mcpConfig`, `targetMcpConfig`, `mcpServersConfig`,
  `opencodeConfig`, `mcpConfigs[]`, `files[]`, `skipped[]`, `mode` (`install`/`existing`), `engineFiles[]`
  (что нашлось в папке до записи), `setupCopy`, `setupCopyError`. Отчёт `--check-update --json`: `ok`, `error`,
  `currentVersion`, `latestVersion`, `updateAvailable`, `tag`, `name`, `notes`, `pageUrl`, `asset{name,url,size,digest}`.
  Отчёт `--update --json`: `ok`, `updated`, `updateAvailable`, `currentVersion`, `latestVersion`,
  `downloadedBytes`, `target`, `error`, `install` (отчёт дочернего сетапа).
- Установщик ничего не пишет за пределами выбранных папок установки и работ (и временной папки для скачанного
  обновления): ни в реестр, ни в `C:`, ни в системные каталоги; ярлыки не создаются. Для удаления достаточно
  удалить папку установки (работы в отдельной папке при этом сохраняются).

## MCP-сервер для ИИ-агентов

### Headless: `sceneforge-mcp.exe` (13 инструментов)

Запускается без аргументов; транспорт — stdio (по одному JSON-RPC 2.0 сообщению на строку), логи не пишет,
ничего не пишет в stderr, по EOF на stdin завершается с кодом 0. `--root <dir>` — рабочая папка для
относительных путей, `--works <dir>` / `--settings <file>` — папка работ.

| Инструмент | Назначение |
|---|---|
| `sceneforge_docs` | Справочник формата (текст `AGENTS.md`-уровня, включая обе программы и новые меши). |
| `sceneforge_schema` | JSON Schema сцены. |
| `sceneforge_new_scene` | Стартовая сцена (`template`: `basic`, `product`, `animation`, `empty`). |
| `sceneforge_validate` | Валидация с подсказками. |
| `sceneforge_describe` | Сводка по сцене + мировые позиции узлов в момент `time`. |
| `sceneforge_render` | Рендер кадра → **изображение PNG** (+ текст). Параметры: `time`, `width`, `height`, `ssaa`, `out`, `camera`. |
| `sceneforge_render_frames` | До 12 кадров за вызов → несколько PNG (проверка анимации). |
| `sceneforge_export_glb` | Экспорт `.glb` (`out` относительно `--root`, `fps`). |
| `sceneforge_save_work` | Сохранить сцену/анимацию как работу: `scene` (объект/JSON-строка/путь), `title?`, `id?`, `kind?` (`scene/animation/auto`), `overwrite?` (true), `preview?` (true), `time?` (0.35). Валидирует сцену, рендерит превью, пишет `<id>.sfwork.json` с `source: "mcp"`; в ответе `id`, `file`, `uri` и **картинка-превью PNG** (ИИ видит, что сохранил). |
| `sceneforge_list_works` | JSON `{worksDir, mcpConfig, count, works: [{id, title, kind, source, file, uri, created, updated, nodes, clips, duration, hasPreview}]}` (новые сверху; `mcpConfig` — путь универсального `sceneforge-mcp.json`, который обновляется при вызове). |
| `sceneforge_load_work` | `work` (id / title / имя файла) → полный JSON работы (метаданные, `preview`, `scene`) и встроенное превью PNG-картинкой. |
| `sceneforge_view_work` | `work` (id / title / имя файла) + `time?` (0), `times?` (до 12 кадров), `clip?` (только этот клип, время от него), `width?`, `height?`, `ssaa?`, `out?`, `outDir?`, `prefix?`, `camera?` → **PNG-картинка(и)** любой сохранённой работы: посмотреть, что получилось; один момент, раскадровка анимации или конкретный клип. В remote-режиме картинки уменьшаются так же, как у `render`/`render_frames`. |
| `sceneforge_delete_work` | `work` (id / title / имя файла) → удаляет файл работы из папки (вкладка в GUI исчезает). |

Ресурсы: `sceneforge://guide`, `sceneforge://schema`; если папка работ настроена и читается — ещё
`sceneforge://works` (JSON-список, как у `list_works`) и `sceneforge://works/<id>` (JSON работы, как у
`load_work`), по одному на каждую работу. Без папки работ ресурсов 2, а `save/list/load/view_work/delete_work` отвечают
`isError` с подсказкой `works folder is not selected...`. Реализованы `initialize`, `ping`, `tools/list`,
`tools/call`, `resources/list`, `resources/read`, `prompts/list`; уведомления игнорируются без ответа.

Пример подключения в **OpenCode** (`opencode.json`):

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

Пример для **Claude Desktop** (`claude_desktop_config.json`):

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

### Живое окно: `sceneforge-gui.exe --mcp` (13 общих + 6 GUI-инструментов)

Запустите окно с `--mcp`, и тот же процесс станет MCP-сервером (`serverInfo.name = "sceneforge-gui"`). Команды
выполняются на UI-потоке (окно обновляется на глазах у человека), ответы идут в stdout. При закрытии stdin окно
закрывается и процесс выходит с кодом 0. Общие инструменты (включая `sceneforge_save_work/list_works/
load_work/view_work/delete_work`) работают в этом же процессе с тем же `--works`/настройками; сохранённые/удалённые работы
сразу появляются/исчезают во вкладках окна. В состоянии `sceneforge_gui_state` есть `work` (id открытой работы
или `null`), `worksEnabled`, `worksViewOnly`, `worksDir`, `mcpConfig` (путь универсального `sceneforge-mcp.json`).

| Инструмент | Аргументы | Назначение |
|---|---|---|
| `sceneforge_gui_open` | `scene` (объект/JSON-строка/путь), `clip?`, `time?`, `playing?` | Открыть сцену в окне; вернуть состояние. |
| `sceneforge_gui_control` | `action?` (`play/pause/toggle/restart/step/timeline`), `step?`, `time?`, `playing?`, `clip?` (имя/индекс/`"timeline"`), `speed?`, `shadows?`, `environment?`, `camera?` (`yaw`/`pitch` в градусах, `dist`, `target`, `position`, `fov`, `fit`), `reload?` | Управление воспроизведением, клипом, камерой, переключателями. `time` применяется после `clip`/`action`. |
| `sceneforge_gui_state` | — | JSON: сцена, клипы, режим, время, playing, камера, canvas, fps. |
| `sceneforge_gui_screenshot` | `out?` | PNG живого GL-кадра окна (glReadPixels back buffer), опционально сохранить в `out`. |
| `sceneforge_gui_render` | `width?`, `height?`, `ssaa?`, `out?` | Софтверный рендер текущей сцены/камеры/режима/времени окна (эталонное качество). |
| `sceneforge_gui_works` | `action?` (`list/refresh/open/delete/save/reset`), `work?` (id/title/файл для open/delete), `title?`, `id?`, `kind?`, `overwrite?`, `preview?` (для save) | Вкладки работ ИИ в живом окне. `list`/`refresh` → `{worksDir, mcpConfig, enabled, viewOnly, count, active, works[]}`; `open` загружает работу в 3D-вьюер (вкладка активна); `delete` удаляет файл работы и вкладку; `save` сохраняет текущую сцену окна с `source: "gui"`; `reset` — как кнопка «Сбросить»: забыть папку, удалить сгенерированный `sceneforge-mcp.json`, режим просмотра (возвращает `reset`, `previousWorksDir`, `removedMcpConfigs`). |

Конфиг для OpenCode (окно с живым управлением; к `--root` можно добавить `--works <папка работ>`, хотя по
умолчанию папка берётся из настроек, выбранных в GUI):

```json
{
  "mcp": {
    "sceneforge-live": {
      "type": "local",
      "command": ["D:\\AI\\projects\\sceneforge\\build\\sceneforge-gui.exe", "--mcp", "--root", "D:\\AI\\projects\\sceneforge"],
      "enabled": true
    }
  }
}
```

## Remote MCP для Claude с телефона (`sceneforge-connect.exe`)

Программа запускается двойным кликом (или из консоли) и сама делает всё для подключения SceneForge как
пользовательского remote-MCP коннектора:

1. поднимает локальный MCP-сервер Streamable HTTP только на `127.0.0.1` (наружу не смотрит);
2. открывает публичный HTTPS-туннель (по умолчанию `--tunnel auto`: сначала SSH `localhost.run`, при неудаче
   `cloudflared` quick tunnel);
3. показывает в окне публичный URL вида `https://<host>/<token>/mcp`, кнопку **«Копировать URL»**, QR-код на
   приватную helper-страницу, кнопки «Открыть тест-страницу» и «Перезапустить туннель», пошаговую инструкцию для
   Claude и строку статистики (запросы, вызовы инструментов, последний метод, проверка доступности из интернета).

**Подключение в Claude (телефон или веб):** Настройки → Коннекторы → «Добавить пользовательский коннектор»
(Settings → Connectors → Add custom connector) → вставить скопированный URL → **No sign-in** → Add → в чате
«+» → Connectors → включить SceneForge. В Claude URL коннектора нельзя редактировать: после перезапуска туннеля
или программы токен/адрес меняются — коннектор нужно создать заново.

Безопасность: 128-битный случайный токен (`BCryptGenRandom`, 32 hex-символа) — часть пути; сравнение токена без
утечек по времени; `GET /` — нейтральная страница без токена; helper-страница отдаётся только по токену, с CSP
без внешних ресурсов и `Referrer-Policy: no-referrer`, `Cache-Control: no-store`. Ссылку с токеном никому не
передавайте — кто её знает, тот может вызывать инструменты, пока программа запущена.

| Маршрут | Назначение |
|---|---|
| `POST /<token>/mcp` | Streamable HTTP MCP (stateless): `initialize`, `ping`, `tools/list`, `tools/call`, `resources/*`, уведомления → `202`; ответ `application/json` или SSE (`text/event-stream`), если клиент просит только SSE. Поддержка `chunked`, `Expect: 100-continue`, тело до 64 МБ. |
| `GET /<token>/mcp` / `DELETE` / `OPTIONS` | `405` с `Allow: POST, DELETE, OPTIONS` / `200 {"ok":true}` / `204` CORS preflight. |
| `GET /<token>/` и `GET /<token>` | Мобильная helper-страница: публичный URL, большая кнопка копирования, инструкция для Claude, предупреждения. |
| `GET /` | Нейтральная точка входа без токена. |
| `GET /healthz` | `200 ok\n` (используется для проверки туннеля). |
| прочее | `404` JSON; неверный токен — `404` (существование путей не раскрывается). |

Remote-режим рендера (включается в `sceneforge-connect.exe` автоматически; локальные `sceneforge.exe`/
`sceneforge-mcp.exe` не затронуты): у `sceneforge_render`/`sceneforge_render_frames` максимальная сторона
картинки — **480 px**, не более **172 800 пикселей** на вызов (для `render_frames` бюджет делится на число
кадров), `ssaa` по умолчанию `1`; если ответ всё ещё длиннее ~140 000 символов, размер уменьшается повторно
(до 4 попыток). В тексте ответа появляется строка `Remote mode: image adapted to WxH, ssaa=N ...` /
`Remote mode: frames adapted to ...`. Это нужно, потому что Claude ограничивает результат одного инструмента
примерно 150 000 символов (base64 PNG). Полноразмерный рендер — локально через `sceneforge.exe render`.
В `tools/list` у всех 13 общих инструментов есть `annotations` (`readOnlyHint`, `destructiveHint`, `openWorldHint:false`).
Работы ИИ (`sceneforge_save_work/list_works/load_work/view_work/delete_work` и ресурсы `sceneforge://works*`) доступны и
через remote-коннектор — он берёт папку работ из env `SCENEFORGE_WORKS`, `--works`/`--settings` или настроек GUI.

Опции `sceneforge-connect.exe`:

| Опция | Значение |
|---|---|
| `--console` | Без окна: печатает `KEY=VALUE` (`PORT`, `TOKEN`, `LOCAL_MCP_URL`, `MCP_URL`, `HELPER_URL`, `PUBLIC_URL`, `TUNNEL`, `ROOT`), строку `READY` и ждёт EOF stdin; выход по EOF — код 0. |
| `--no-tunnel` | Не поднимать туннель (локальный режим; удобно для тестов и локальных клиентов). |
| `--tunnel <auto\|ssh\|cloudflared\|none>` | Выбор туннеля. `auto` (по умолчанию) — `ssh` (`localhost.run` через системный OpenSSH), при неудаче `cloudflared`. |
| `--port <N>` | Начальный локальный порт (по умолчанию 0 — эфемерный); если порт занят, берётся следующий свободный. |
| `--token <str>` | Свой токен: 8..64 символа `[A-Za-z0-9_-]` (по умолчанию — 32 hex-символа). |
| `--root <dir>` | Рабочая папка для относительных путей инструментов (по умолчанию — папка проекта). |
| `--works <dir>`, `-w <dir>` | Папка работ ИИ для `sceneforge_save_work/list/load/delete_work` (по умолчанию: env `SCENEFORGE_WORKS`, затем настройки GUI). |
| `--settings <file>` | Файл настроек с `"worksDir"` (по умолчанию `sceneforge-gui.settings.json` рядом с exe). |
| `--qr <text>` | Напечатать ASCII QR-код (до 213 байт, версия 10-M) и выйти. |
| `--version`, `--help`/`-h` | Версия / справка. |

Туннели: `ssh` запускает `ssh.exe -o BatchMode=yes -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile=NUL
-R 80:127.0.0.1:<port> nokey@localhost.run` (stdin-пайп держится открытым, URL берётся из баннера
`https://<id>.app.lhr.life`); `cloudflared` — `cloudflared tunnel --url http://127.0.0.1:<port> --no-autoupdate`.
Дочерние процессы создаются приостановленными в Job Object с `KILL_ON_JOB_CLOSE`, поэтому закрытие окна/EOF
гарантированно останавливает туннель. В сетях, где `argotunnel.com` не резолвится, `cloudflared` не работает —
тогда используется SSH-туннель (`--tunnel auto` сам выбирает рабочий вариант). Проверка URL из интернета идёт
в фоновом потоке (`curl.exe -m 6` по `/healthz`, до 3 попыток) и не блокирует окно.

## Универсальный MCP-клиент (`mcp-client.exe`)

Отдельная программа, не привязанная к SceneForge: подключается к **любому** MCP-серверу по JSON-конфигу в
формате Claude Desktop / Cursor (`mcpServers`) или OpenCode (`mcp`). По умолчанию читает `.\mcp_servers.json`,
иначе `<корень проекта>\mcp_servers.json` (в корне лежит готовый пример с локальным `sceneforge-mcp.exe`).

### Конфиг

```json
{
  "mcpServers": {
    "sceneforge": { "url": "https://<туннель>.app.lhr.life/<токен>/mcp", "timeout": 120 },
    "sceneforge-local": {
      "command": "D:\\AI\\projects\\sceneforge\\build\\sceneforge-mcp.exe",
      "args": ["--root", "D:\\AI\\projects\\sceneforge"],
      "cwd": "D:\\AI\\projects\\sceneforge",
      "env": { "SCENEFORGE_ROOT": "D:\\AI\\projects\\sceneforge" },
      "timeout": 120
    }
  }
}
```

| Поле | Значение |
|---|---|
| `url` | Адрес Streamable HTTP/HTTPS MCP-сервера (`http://` или `https://`). |
| `command`, `args` | Локальный stdio-сервер: программа и массив аргументов (`command` может быть и массивом `[exe, ...]`). |
| `env` / `environment` | Переменные окружения дочернего процесса (строки; числа и булевы приводятся к строке). |
| `cwd` | Рабочая папка для stdio-сервера. |
| `headers` | Дополнительные HTTP-заголовки (`{"X-Client": "mcp-client"}`). |
| `token` | Bearer-токен: добавляет `Authorization: Bearer <token>`. |
| `timeout` | Таймаут запроса в секундах, 1..3600 (по умолчанию 120). |
| `enabled`: `false` / `disabled`: `true` | Сервер пропускается. |

Понимаются также: формат OpenCode `{"mcp": {"name": {"type": "remote", "url": ...}}}` / `{"type": "local",
"command": ["exe", "--flag"], "environment": {...}}`, одиночная запись `{"url": ...}` / `{"command": ...}` и
UTF-8 BOM. Ошибки конфига печатаются с точным путём (`mcpServers.a.url: expected an http:// or https:// URL`).
Примеры: `mcp_servers.json` (рабочий локальный сервер) и `examples\mcp_servers.json` (все варианты полей).

### CLI

| Команда | Что делает |
|---|---|
| `--list` | Список серверов из конфига (имя, транспорт, URL/команда). |
| `--check` | Проверить конфиг: `OK: N server(s) in <file>`. |
| `--info <server>` | Подключиться (initialize → notifications/initialized) и показать transport, target, protocolVersion, serverInfo, capabilities, instructions. |
| `--tools <server>` | `tools/list` (с пагинацией по `nextCursor`). |
| `--resources <server>` | `resources/list` (с пагинацией). |
| `--read <server> <uri>` | `resources/read` — текст или картинка. |
| `--prompts <server>` / `--prompt <server> <name>` | `prompts/list` / `prompts/get` (сообщения `[user] ...`). |
| `--ping <server>` | `ping` → `pong`. |
| `--call <server> <tool> [--args '<json>' \| --args-file <file>] [--out <dir>]` | `tools/call`. Текст печатается, картинки сохраняются в `--out` как `image_1.png`, `image_2.png`, … (`[saved: <path>]`). `--json` печатает сырой JSON-ответ (с `--out` картинки тоже сохраняются, `[saved: ...]` уходит в stderr). |
| `--png-info <file.png>` | Проверка встроенного PNG-декодера: `WxH` (с `--json` — `{"width":..,"height":..,"hash":"<FNV-1a RGBA>"}`). |
| `--version`, `--help` | Версия / справка. |

Общие опции: `--config`/`-c <file>`, `--json`, `--timeout <sec>` (1..3600, переопределяет таймаут сервера).
Коды возврата: **0** — успех; **1** — ошибка конфига/подключения/сервера (в stderr `mcp-client: ...`), в том числе
`isError: true` у инструмента (`mcp-client: tool '<name>' returned isError=true`); **2** — ошибка аргументов CLI.

Транспорты:
- **Streamable HTTP**: `POST` JSON-RPC с `Accept: application/json, text/event-stream`; ответ — JSON или SSE
  (события `data:` до пустой строки, ищется ответ со своим `id`, уведомления пропускаются); `Mcp-Session-Id`
  из ответа `initialize` сохраняется и шлётся дальше (сбрасывается при 400/404); `MCP-Protocol-Version`
  равен версии, которую вернул сервер (по умолчанию `2025-03-26`); `token` → `Authorization: Bearer`;
  `headers`; для `localhost`/`127.0.0.1` прокси обходится; тело до 256 МБ.
- **stdio**: `CreateProcessW` с пайпами, `Job Object` с `KILL_ON_JOB_CLOSE`, чтение построчного JSON-RPC,
  пропуск чужих строк и уведомлений, ответ `-32601` на встречные запросы сервера, дренаж stderr (попадает
  в текст ошибок, до 8 КБ), таймаут; при остановке — закрытие stdin, ожидание 250 мс, затем `TerminateProcess`.

Типы содержимого ответа: `text`, `image` (`data` base64 → PNG), вложенный `resource` (text/blob), `resource_link`,
`audio`, `messages` (промпты), `structuredContent`; неизвестное печатается сырым JSON.

### Окно (Win32)

`mcp-client.exe` без команд открывает окно в три колонки:

- **слева** — путь к конфигу и кнопки «Открыть…», «Применить», «Сохранить», список серверов и кнопка
  «Подключить» (двойной клик тоже), редактор JSON-конфига (можно вставить конфиг из Claude/Cursor и нажать
  «Применить»);
- **в центре** — инструменты сервера, редактор аргументов (при выборе инструмента подставляется шаблон из
  `inputSchema`: значения по умолчанию, `enum`/`oneOf`, объекты, массивы, числа, строки, булевы; кнопка
  «Шаблон» возвращает шаблон), кнопки «Вызвать», «Ресурсы», «Промпты»;
- **справа** — поле ответа (читаемый текст; сырой JSON — по чекбоксу «Сырой JSON»), превью картинки
  (декодирование PNG → BGRA → `StretchDIBits`) и кнопка «Сохранить PNG…»;
- **внизу** — строка статуса (в т.ч. `Готово: <tool> (изображение WxH)`).

Подключение, вызовы и списки выполняются в фоновом потоке, UI не блокируется. Манифест: Common Controls v6
(визуальные стили) + DPI awareness, размеры масштабируются от DPI.

Автоматизация для тестов/демо: `--connect <server|*>` (подключиться при старте; `*` — первый сервер),
`--run <tool>` (после подключения вызвать инструмент с `--args`/`--args-file`), `--shot <out.png>`
(снять клиентскую область окна в PNG и выйти), `--shot-delay <ms>` (задержка; по умолчанию 900 мс, с
`--connect` — 15000 мс, после событий таймер перезапускается на 350–900 мс), `--width/--height` (логический
размер окна, минимум 600×420).

## Тесты

```powershell
D:\AI\tools\node\node.exe tests\run_tests.mjs
# + живая проверка SSH-туннеля (нужна сеть):
$env:SCENEFORGE_TEST_TUNNEL = "1"; D:\AI\tools\node\node.exe tests\run_tests.mjs
```

517 проверок (527 с `SCENEFORGE_TEST_TUNNEL=1`): CLI (`help/version/validate/info/new`), валидация и подсказки «did you mean», предупреждения,
новые меши (`extrude` с отверстиями/bevel, `lathe`, `sweep`, `helix` — валидация, негативные кейсы, рендер,
GLB-экспорт), `visible` (наследование + трек, побайтовое совпадение со статикой), `environment`/`envIntensity`,
**spot-свет и тени** (валидация `angle`/`penumbra`/`range`/`direction`, пиксельные проверки конуса и penumbra,
поворот spot вместе с узлом, тени point/spot/directional и несколько теневых источников в кадре, экспорт spot
в GLB `KHR_lights_punctual` с углами конуса и ориентацией, spot в GL-превью GUI),
рендер (размеры PNG, детерминизм, контактный лист, переопределения камеры, `--clip`, `pistol`), экспорт GLB (структура,
аксессоры, `KHR_lights_punctual`, анимации) и импорт GLB (round-trip), MCP через legacy `sceneforge mcp`,
**headless `sceneforge-mcp.exe`** (опции, отсутствие импортов OpenGL/User32/GDI32, initialize/tools/list/
validate/describe/render/docs/resources/ошибки/EOF), **GUI `sceneforge-gui.exe`** (`--version/--help`, `--shot` →
PNG, разные клипы дают разные кадры, ошибки, живой `--mcp`: 19 инструментов, open/control/state/screenshot/render,
камера, клипы, step/restart/timeline, скриншот 640×420 из GL, софтверный рендер, общие инструменты, EOF → exit 0),
**работы ИИ** (формат `<id>.sfwork.json` с `format: "sceneforge.work"`, сцена + base64-превью, перезапись с
сохранением `created`, фильтрация чужих/битых файлов; CLI `work save/list/show/delete --json`, создание папки,
`--settings`, без папки → exit 1; MCP `save/list/load/view_work/delete_work` и ресурсы `sceneforge://works*`, ошибки
валидации без записи файла; GUI `--shot-window` с вкладками/превью/подсветкой/«×», `--shot` ровно `width×height`,
`--settings`/`--works`/`--open-work`/`--no-works`, недоступная папка → режим просмотра без диалогов; живой GUI
`sceneforge_gui_works` list/open/delete/save, `source: "gui"`, автообновление вкладок после MCP/CLI и `reload`;
**универсальный MCP-конфиг** `sceneforge-mcp.json` с блоками `mcpServers`+`mcp` и `--root/--works`: создаётся при
`work save`/`work mcp`/старте GUI, читается `mcp-client --list/--check/--tools`, чужой файл не перезаписывается
(берётся `sceneforge-mcp-1.json`), кнопка «Сбросить» на панели работ (пиксельная проверка) и MCP `reset` очищают
настройку и конфиг, не трогая работы; повторное сохранение/`--works` пересоздаёт конфиг),
**установщик `sceneforge-setup.exe`** (`--version/--help/--silent без --dir`, манифест, встроенные 5 программ
извлекаются с точными размерами, примеры/схема/документация — байт-в-байт, `sceneforge-gui.settings.json`,
универсальный `sceneforge-mcp.json` в папке работ и в папке установки, `mcp_servers.json` и `opencode.json`;
установленные `mcp-client.exe`, CLI и GUI работают без файлов проекта: `--check/--tools` = 13 инструментов,
`--call sceneforge_validate/list_works`, `work save`, `--shot-window` со вкладками; повторная установка
восстанавливает недостающие программы, сохраняет папку работ, работы и чужие файлы; без `--works` папка работ —
`<dir>\works`; чужие `mcp_servers.json`/`opencode.json`/`sceneforge-mcp.json` не перезаписываются (универсальный —
`sceneforge-mcp-1.json`); ошибка «папка установки — файл» → exit 1 и `ok:false`; **режим «движок уже есть»** `--existing`: без файлов SceneForge → exit 1 и ничего не записано, с движком — восстанавливает недостающие программы, сохраняет работы/настройки/чужие файлы и копирует `sceneforge-setup.exe` в папку; **обновления** `--check-update`/`--update` против локального HTTP-сервера релизов: версия/ассет/размер/digest, «обновлений нет», 404, редирект ассета, релиз без ассета, несовпадение SHA-256, установка нового сетапа в папку и замена собственного exe (переименование `.old` + очистка при следующем запуске); `sceneforge_view_work` и превью в ответах `save_work`/`load_work`),
**remote-коннектор `sceneforge-connect.exe`** (`--version/--help`, ошибки флагов, `--qr` до 213 байт, манифест в exe,
`--console --no-tunnel` + EOF → exit 0, занятый порт → следующий, свой `--token`, `/healthz`, `/` без токена, helper
с CSP/no-referrer и кириллицей, неверный токен → 404, initialize/notification → 202/tools/list с annotations/SSE/405/204,
chunked-тело, validate/render, remote-лимиты 480×360, `render_frames`, 5 параллельных вызовов, остановка сервера
после EOF; live SSH-туннель — опционально), **универсальный MCP-клиент `mcp-client.exe`** (CLI-база и коды
возврата 0/1/2, манифест, `--check`/`--list` для `mcpServers` и OpenCode `mcp`, BOM, отключение серверов, 26 ошибок
конфига с путём, PNG-декодер против независимой JS-реализации: color type 0/2/3+tRNS/4/6, фильтры 0..4,
stored/fixed/dynamic deflate, 11 отказов; локальный stdio `sceneforge-mcp.exe`: `--info/--tools/--ping/--call/
--resources/--read/--prompts`, кириллица, `isError`, `--args-file`, рендер → `image_1.png` с проверкой пикселей,
`render_frames` → 2 файла, `--json --out`; таймаут/код выхода/нет команды/stderr/stdout-шум; фейковый stdio-сервер:
пагинация, уведомления, встречный запрос → `-32601`, echo с картинкой, resource blob, resource_link/audio, промпты;
локальный HTTP `sceneforge-connect.exe --no-tunnel`: все команды, рендер/кадры/ресурсы, неверный токен → 404,
закрытый порт; Node-mock Streamable HTTP: `Accept`, Bearer-токен, пользовательские заголовки, `Mcp-Session-Id`
только после initialize, `MCP-Protocol-Version: 2025-06-18`, SSE с уведомлениями и многострочным `data:`, HTTP
403/500, JSON-RPC `-32602`/`-32601`; GUI `--shot`: пустое окно, битый конфиг, неизвестный сервер, `--connect * --run`
с локальным сервером и по HTTP — в скриншоте видны оранжевый куб и синий фон превью; live HTTPS в туннеле:
`--info/--tools/--call` (validate + render → PNG), неверный токен → 404).

## Структура проекта

```
D:\AI\projects\sceneforge\
├─ src\
│  ├─ math.hpp          Vec2/3/4, Quat, Mat4 (column-major), sRGB↔linear, clamp/lerp/slerp
│  ├─ json.hpp/.cpp     JSON DOM (с сохранением порядка ключей), парсер, dump, Левенштейн
│  ├─ scene.hpp         модель сцены: Scene/Node/Mesh/Material/Clip/AnimTrack/RenderSettings/CameraSettings
│  ├─ scene_load.cpp    загрузчик + строгий валидатор с подсказками (11 типов мешей)
│  ├─ anim.hpp/.cpp     easing (22), сэмплирование треков (вкл. visible), слои/кроссфейды, evaluatePose, computeWorld
│  ├─ primitives.cpp    11 генераторов мешей (box…capsule, extrude, lathe, sweep, helix)
│  ├─ render.hpp/.cpp   софтверный растеризатор (GGX PBR + окружение, тени directional/spot/point + PCF, SSAA, ACES, прозрачность)
│  ├─ png.cpp           PNG-энкодер (stored deflate, zlib+CRC32+Adler32), base64, файловый I/O
│  ├─ gltf.cpp          экспорт GLB (KHR_lights_punctual, запекание анимаций) и импорт GLB
│  ├─ works.hpp/.cpp    работы ИИ: папка/настройки, <id>.sfwork.json (сцена + превью), список/чтение/запись/удаление, миниатюры
│  ├─ mcp_config.hpp/.cpp  универсальный MCP-конфиг sceneforge-mcp.json: JSON (mcpServers + mcp), запись/поиск/удаление (общие для works.cpp и установщика)
│  ├─ mcp.hpp/.cpp      MCP-ядро (stdio JSON-RPC, 13 инструментов, 2 ресурса + sceneforge://works*, хост-хуки для GUI)
│  ├─ mcp_image.cpp     общий PNG-декодер для превью (mcp-client, миниатюры работ в GUI)
│  ├─ viewer.hpp/.cpp   GUI: Win32-окно, OpenGL 3.3 превью, меню/статус, панель работ-вкладок, рендер PNG/GLB, 6 GUI MCP-инструментов
│  ├─ qrcode.hpp/.cpp   QR-энкодер (байтовый режим, версии 1..10, ECC M, маски)
│  ├─ http_mcp.hpp/.cpp Streamable HTTP MCP-сервер (127.0.0.1, токен в пути, helper/landing/healthz, CORS, статистика)
│  ├─ tunnel.hpp/.cpp   менеджер туннелей (ssh localhost.run, cloudflared, auto, Job Object, статусы)
│  ├─ connect.hpp       общие опции/константы коннектора
│  ├─ connect_console.cpp  режим --console (KEY=VALUE, READY, ожидание EOF)
│  ├─ connect_gui.cpp   окно sceneforge-connect.exe (Win32 GDI, ownerdraw-кнопки, QR, фоновый Verifier)
│  ├─ connect.rc/.manifest  ресурсы: Common Controls v6, DPI awareness, asInvoker
│  ├─ mcp_client.hpp/.cpp   универсальный MCP-клиент: конфиг mcpServers/mcp, шаблон аргументов из inputSchema, McpClient, извлечение контента
│  ├─ mcp_transport.cpp  транспорты клиента: Streamable HTTP (WinHTTP, SSE, сессии, заголовки) и stdio (пайпы, Job Object, таймаут)
│  ├─ mcp_image.hpp/.cpp собственный PNG-декодер для превью (inflate + фильтры 0..4, 8 бит, color type 0/2/3/4/6)
│  ├─ mcp_client_cli.cpp CLI mcp-client.exe (--list/--info/--tools/--call/--read/--prompts/--prompt/--ping/--check/--png-info)
│  ├─ mcp_client_gui.cpp окно mcp-client.exe (Win32, 3 колонки, превью PNG, --shot/--connect/--run)
│  ├─ mcp_client.rc/.manifest  манифест клиента (Common Controls v6, DPI awareness)
│  ├─ main.cpp          CLI sceneforge.exe (validate/info/render/export/new/view/work/mcp)
│  ├─ main_mcp.cpp      headless sceneforge-mcp.exe
│  ├─ main_gui.cpp      GUI sceneforge-gui.exe (разбор флагов, stdio для --mcp/--help/--version)
│  ├─ main_connect.cpp  точка входа sceneforge-connect.exe (флаги, токен, --qr)
│  ├─ main_mcp_client.cpp  точка входа mcp-client.exe (флаги, справка, конфиг по умолчанию)
│  ├─ version.hpp       единая версия SF_VERSION («1.1.0») и репозиторий обновлений SF_UPDATE_REPO
│  ├─ installer.cpp     установщик/обновлятор sceneforge-setup.exe: встроенные ресурсы, режим «движок уже есть», запись программ/документации/настроек/MCP-конфигов, проверка и установка обновлений с GitHub (WinHTTP, SHA-256), окно + CLI
│  └─ setup.manifest    манифест установщика (Common Controls v6, DPI awareness, asInvoker)
├─ schema\scene.schema.json   JSON Schema (draft 2020-12)
├─ examples\            basic, product, animation, showcase, robot, pistol; mcp_servers.json (пример конфига MCP-клиента)
├─ mcp_servers.json     рабочий конфиг MCP-клиента по умолчанию (локальный sceneforge-mcp.exe)
├─ tools\gen_pistol.mjs генератор examples/pistol.json (Node.js, без зависимостей)
├─ tools\publish-release.mjs  публикация релиза на GitHub (REST API): исходники в репозиторий, release с тегом и ассетом sceneforge-setup.exe
├─ tests\run_tests.mjs  автотесты (Node.js, без зависимостей)
├─ build.ps1 / build.bat  сборка шести exe (w64devkit g++, статическая линковка, windres для манифестов и встроенных файлов установщика)
├─ AGENTS.md            руководство для ИИ-агентов
└─ README.md
```

## Ограничения

- Нет текстур, карт нормалей, скелетной анимации, морфов, физики, трассировки лучей и полноценного GI; отражения
  окружения — аналитическое студийное окружение (IBL-lite, 6 лобов), без HDRI-картинки.
- Полупрозрачность приближённая: сортировка по центру объекта, без преломления; полупрозрачные объекты не
  пишут в z-буфер.
- Тени — до 4 источников с `"shadow": true` (directional, spot, point); в GL-превью — только от первого
  directional/spot. До 16 источников света в кадре.
- Экспорт GLB: `intensity` пишется в `KHR_lights_punctual` как есть (1:1, без пересчёта в люксы/канделы).
- Импорт glTF: только `.glb`, без анимаций, текстур, скинов и света (свет добавляется в сцене SceneForge).
- Экспорт анимаций в glTF: запекаются `translation`, `rotation`, `scale`; цвет/эмиссия/прозрачность/яркость/
  `visible` остаются особенностью SceneForge.
- PNG-энкодер без сжатия (stored deflate): файлы больше, чем у zlib, но кодирование мгновенное и без зависимостей.
- Работы ИИ: файл `<id>.sfwork.json` содержит полную сцену и base64-превью PNG ~160×107 (~12 КБ PNG / ~16 КБ
  base64), поэтому работа пистолета занимает ~130 КБ. Сцены с `"gltf": "<path>"` ссылаются на внешний `.glb`
  (он в файл работы не копируется).
- Встроенный PNG-декодер `mcp-client.exe` (для превью и `--png-info`) читает 8-битные неинтерлейсные PNG
  (color type 0/2/3/4/6, tRNS для палитры; stored/fixed/dynamic deflate); 16-битные, интерлейсные и прочие
  варианты отклоняются с понятной ошибкой (картинки SceneForge и большинства MCP-серверов — 8-битные RGB/RGBA).
- `mcp-client.exe` — только Windows (Win32 + WinHTTP/Schannel), как и остальные GUI-программы.
- GUI (`sceneforge-gui.exe`) и `view` — только Windows (Win32/WGL, OpenGL 3.3); headless `sceneforge-mcp.exe`,
  софтверный рендер и CLI — без GUI-зависимостей.
