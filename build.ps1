# SceneForge build script (uses w64devkit g++ from D:\AI\tools, no installs to C:)
# Builds six executables in build\ :
#   sceneforge.exe         - CLI: validate / info / render / export / new / view / mcp / work (save/list/show/delete AI works)
#   sceneforge-mcp.exe     - headless MCP server for AI agents (no window, no OpenGL, stdio JSON-RPC only;
#                            sceneforge_save_work/list_works/load_work/delete_work -> one .sfwork.json per work)
#   sceneforge-gui.exe     - GUI application (Win32 window + OpenGL 3.3 preview, menus, timeline, PNG/GLB export,
#                            AI works tabs at the top: open/delete works, first-run works folder picker;
#                            with --mcp the same live window is controlled by an AI agent over stdio)
#   sceneforge-connect.exe - public MCP connector window for Claude (phone/web) and other remote-MCP clients:
#                            local Streamable HTTP MCP server + public HTTPS tunnel + URL, QR code, instructions
#                            (also supports --console, --no-tunnel, --qr <text>)
#   mcp-client.exe         - universal MCP client: reads "mcpServers" JSON config (remote url / local command+args),
#                            lists tools/resources/prompts, calls tools, shows text/JSON/PNG; CLI commands + Win32 GUI
#   sceneforge-setup.exe   - standalone installer: embeds the five programs + examples + schema + docs and writes
#                            everything (plus GUI settings and MCP configs: sceneforge-mcp.json, mcp_servers.json,
#                            opencode.json) into a folder chosen by the user; GUI window or --silent CLI
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$gpp = "D:\AI\tools\w64devkit\w64devkit\bin\g++.exe"
if (-not (Test-Path $gpp)) {
    $found = Get-ChildItem "D:\AI\tools\w64devkit" -Recurse -Filter g++.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $found) { Write-Error "g++.exe not found in D:\AI\tools\w64devkit"; exit 1 }
    $gpp = $found.FullName
}
$binDir = Split-Path -Parent $gpp
$env:PATH = "$binDir;$env:PATH"
if (Test-Path "D:\AI\temp") { $env:TEMP = "D:\AI\temp"; $env:TMP = "D:\AI\temp" }
$srcDir = Join-Path $root "src"
$outDir = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$core = @("json.cpp", "png.cpp", "primitives.cpp", "scene_load.cpp", "anim.cpp", "render.cpp", "gltf.cpp", "mcp.cpp", "mcp_image.cpp", "mcp_config.cpp", "works.cpp") | ForEach-Object { Join-Path $srcDir $_ }
$flags = @("-std=c++17", "-O2", "-Wall", "-Wextra", "-Wno-cast-function-type", "-static", "-s")
$guiLibs = @("-luser32", "-lgdi32", "-lopengl32", "-lcomdlg32", "-lshell32", "-lole32")

function Build-Target($name, $sources, $extraFlags) {
    $out = Join-Path $outDir $name
    Write-Host "Building $name ..."
    & $gpp @flags -o $out @sources @extraFlags
    if ($LASTEXITCODE -ne 0) { Write-Error "build failed for $name (exit $LASTEXITCODE)"; exit $LASTEXITCODE }
    Write-Host "OK -> $out"
}

# 1) CLI (includes the interactive viewer, so it links the GUI libraries too)
Build-Target "sceneforge.exe" (@($core) + @((Join-Path $srcDir "main.cpp"), (Join-Path $srcDir "viewer.cpp"))) $guiLibs

# 2) Headless MCP server: no GUI sources, no user32/gdi32/opengl32
Build-Target "sceneforge-mcp.exe" (@($core) + @((Join-Path $srcDir "main_mcp.cpp"))) @()

# 3) GUI application (Windows GUI subsystem: no console window; stdio still works when redirected or via AttachConsole)
Build-Target "sceneforge-gui.exe" (@($core) + @((Join-Path $srcDir "viewer.cpp"), (Join-Path $srcDir "main_gui.cpp"))) (@("-mwindows") + $guiLibs)

# 4) Public MCP connector for Claude (window with URL / QR / instructions; HTTP server + tunnel; --console mode)
$connectSrc = @("qrcode.cpp", "http_mcp.cpp", "tunnel.cpp", "connect_console.cpp", "connect_gui.cpp", "main_connect.cpp") | ForEach-Object { Join-Path $srcDir $_ }
$connectLibs = @("-mwindows", "-luser32", "-lgdi32", "-lshell32", "-lws2_32", "-lbcrypt")
# Embed the application manifest (common controls v6 visual styles + DPI awareness) via windres.
$windres = Join-Path $binDir "windres.exe"
$connectRes = Join-Path $outDir "connect_res.o"
if (Test-Path $windres) {
    Push-Location $srcDir
    try {
        & $windres -i "connect.rc" -o $connectRes -O coff
        if ($LASTEXITCODE -ne 0) { Write-Error "windres failed for connect.rc (exit $LASTEXITCODE)"; exit $LASTEXITCODE }
    } finally { Pop-Location }
} else {
    Write-Host "windres.exe not found - building sceneforge-connect.exe without manifest (classic controls)"
    $connectRes = $null
}
$connectObjs = @()
if ($connectRes -and (Test-Path $connectRes)) { $connectObjs += $connectRes }
Build-Target "sceneforge-connect.exe" (@($core) + @($connectSrc) + $connectObjs) $connectLibs

# 5) Universal MCP client (config "mcpServers": remote Streamable HTTP url + local stdio command; CLI + GUI)
$mcpClientSrc = @("mcp_client.cpp", "mcp_transport.cpp", "mcp_image.cpp", "mcp_client_cli.cpp", "mcp_client_gui.cpp", "main_mcp_client.cpp") | ForEach-Object { Join-Path $srcDir $_ }
$mcpClientLibs = @("-mwindows", "-luser32", "-lgdi32", "-lcomdlg32", "-lcomctl32", "-lshell32", "-lwinhttp")
$mcpClientRes = Join-Path $outDir "mcp_client_res.o"
if (Test-Path $windres) {
    Push-Location $srcDir
    try {
        & $windres -i "mcp_client.rc" -o $mcpClientRes -O coff
        if ($LASTEXITCODE -ne 0) { Write-Error "windres failed for mcp_client.rc (exit $LASTEXITCODE)"; exit $LASTEXITCODE }
    } finally { Pop-Location }
} else {
    Write-Host "windres.exe not found - building mcp-client.exe without manifest (classic controls)"
    $mcpClientRes = $null
}
$mcpClientObjs = @()
if ($mcpClientRes -and (Test-Path $mcpClientRes)) { $mcpClientObjs += $mcpClientRes }
Build-Target "mcp-client.exe" (@((Join-Path $srcDir "json.cpp"), (Join-Path $srcDir "png.cpp")) + @($mcpClientSrc) + $mcpClientObjs) $mcpClientLibs

# 6) Standalone installer: embeds all five programs + examples + schema + docs as RCDATA resources and writes
#    everything (programs, docs, GUI settings, works folder, MCP configs) into a folder chosen by the user.
$setupItems = @(
    @(201, "sceneforge.exe"), @(202, "sceneforge-mcp.exe"), @(203, "sceneforge-gui.exe"),
    @(204, "sceneforge-connect.exe"), @(205, "mcp-client.exe"),
    @(210, "examples\basic.json"), @(211, "examples\animation.json"), @(212, "examples\mcp_servers.json"),
    @(213, "examples\pistol.json"), @(214, "examples\product.json"), @(215, "examples\robot.json"),
    @(216, "examples\showcase.json"),
    @(220, "schema\scene.schema.json"),
    @(230, "README.md"), @(231, "AGENTS.md")
)
$setupRes = $null
if (Test-Path $windres) {
    $rcLines = New-Object System.Collections.Generic.List[string]
    $manifestFwd = (Join-Path $srcDir "setup.manifest").Replace('\', '/')
    $rcLines.Add("1 24 `"$manifestFwd`"")
    $missing = @()
    foreach ($item in $setupItems) {
        $rel = $item[1]
        $srcPath = if ($rel -like "examples\*" -or $rel -like "schema\*" -or $rel -eq "README.md" -or $rel -eq "AGENTS.md") { Join-Path $root $rel } else { Join-Path $outDir $rel }
        if (-not (Test-Path $srcPath)) { $missing += $rel; continue }
        $fwd = (Resolve-Path $srcPath).Path.Replace('\', '/')
        $rcLines.Add("$($item[0]) RCDATA `"$fwd`"")
    }
    if ($missing.Count -gt 0) { Write-Error ("setup payload files not found: " + ($missing -join ", ")); exit 1 }
    $rcPath = Join-Path $outDir "setup_payload.rc"
    [System.IO.File]::WriteAllLines($rcPath, $rcLines, (New-Object System.Text.UTF8Encoding($false)))
    $setupRes = Join-Path $outDir "setup_res.o"
    & $windres -i $rcPath -o $setupRes -O coff
    if ($LASTEXITCODE -ne 0) { Write-Error "windres failed for setup_payload.rc (exit $LASTEXITCODE)"; exit $LASTEXITCODE }
} else {
    Write-Host "windres.exe not found - building sceneforge-setup.exe without embedded payload (files are taken next to the installer)"
}
$setupSrc = @("json.cpp", "mcp_config.cpp", "installer.cpp") | ForEach-Object { Join-Path $srcDir $_ }
$setupObjs = @()
if ($setupRes -and (Test-Path $setupRes)) { $setupObjs += $setupRes }
# WinHTTP is used by the "Обновление" button / --check-update / --update (GitHub Releases over HTTPS).
Build-Target "sceneforge-setup.exe" (@($setupSrc) + $setupObjs) (@("-mwindows", "-luser32", "-lgdi32", "-lcomctl32", "-lshell32", "-lole32", "-lwinhttp"))
