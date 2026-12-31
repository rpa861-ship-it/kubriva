// MCP Client — GUI (Win32): config editor ("mcpServers" JSON), servers, tools, JSON arguments, call,
// response viewer, PNG preview + save. Works with any MCP server (Streamable HTTP url or stdio command).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include "mcp_client.hpp"
#include "mcp_image.hpp"
#include "scene.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sf {
namespace {

// ---------------------------------------------------------------- utf8 / win32 helpers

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
    // Edit controls need CRLF line breaks; normalize LF-only text (configs, JSON dumps).
    std::string t;
    t.reserve(s.size() + s.size() / 16 + 8);
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\r') {
            if (i + 1 < s.size() && s[i + 1] == '\n') continue;  // CRLF -> LF handled below
            t += "\r\n";
        } else if (s[i] == '\n') {
            t += "\r\n";
        } else {
            t += s[i];
        }
    }
    std::wstring w = toWide(t);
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

std::string trimStr(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string oneLine(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    while (s.find("  ") != std::string::npos) s.replace(s.find("  "), 2, " ");
    return trimStr(s);
}

const char* kSampleConfig =
    "{\n"
    "  \"mcpServers\": {\n"
    "    \"sceneforge\": {\n"
    "      \"url\": \"https://<туннель>.app.lhr.life/<токен>/mcp\"\n"
    "    }\n"
    "  }\n"
    "}\n";

// ---------------------------------------------------------------- ids / state

enum {
    ID_PATH = 101, ID_SERVERS = 102, ID_CONFIG = 103, ID_TOOLS = 104, ID_ARGS = 105, ID_RESPONSE = 106, ID_PREVIEW = 107, ID_STATUS = 108,
    ID_BTN_OPEN = 201, ID_BTN_APPLY = 202, ID_BTN_SAVE = 203, ID_BTN_CALL = 204, ID_BTN_TEMPLATE = 205,
    ID_BTN_RESOURCES = 206, ID_BTN_PROMPTS = 207, ID_BTN_SAVEIMG = 208, ID_BTN_CONNECT = 209, ID_CHK_RAW = 210,
    WM_APP_RESULT = WM_APP + 1, WM_APP_AUTOCONNECT = WM_APP + 2
};

enum class ResultKind { Connect, Call, Resources, Prompts };

struct AsyncResult {
    ResultKind kind = ResultKind::Connect;
    std::string server;
    std::string tool;
    bool ok = false;
    std::string error;
    std::string warning;
    std::shared_ptr<McpClient> client;
    Json tools;
    Json result;
};

struct GuiState {
    std::atomic<HWND> hwnd{nullptr};
    HINSTANCE inst = nullptr;
    int dpi = 96;
    HFONT fUi = nullptr, fBold = nullptr, fMono = nullptr, fSmall = nullptr;
    int clientW = 0, clientH = 0;

    HWND hPath = nullptr, hServers = nullptr, hConfig = nullptr, hTools = nullptr, hArgs = nullptr, hResponse = nullptr, hPreview = nullptr, hStatus = nullptr;
    HWND hBtnOpen = nullptr, hBtnApply = nullptr, hBtnSave = nullptr, hBtnConnect = nullptr, hBtnCall = nullptr, hBtnTemplate = nullptr;
    HWND hBtnResources = nullptr, hBtnPrompts = nullptr, hBtnSaveImg = nullptr, hChkRaw = nullptr;
    HWND hLblConfig = nullptr, hLblServers = nullptr, hLblTools = nullptr, hLblArgs = nullptr, hLblResponse = nullptr, hLblImage = nullptr, hLblPath = nullptr;

    McpClientOptions opt;
    McpConfig cfg;
    std::vector<std::string> serverNames;
    std::vector<Json> tools;
    std::vector<std::vector<Json>> serverTools;  // aligned with serverNames
    std::map<std::string, std::shared_ptr<McpClient>> clients;
    std::vector<std::string> serverInfoLine;     // aligned with serverNames ("" = not connected)

    bool busy = false;
    int selectedServer = -1;
    int selectedTool = -1;

    std::string lastDisplay, lastRaw;
    bool hasRaw = false;

    std::vector<uint8_t> lastImageBytes;
    std::string lastImageMime;
    std::vector<uint8_t> previewBGRA;
    int previewW = 0, previewH = 0;
    bool hasPreview = false;
    std::string previewNote;

    bool shotMode = false;
    std::string shotPath;
    int shotTimerMs = 1200;
    bool shotFailed = false;

    // GUI automation (--connect / --run / --args):
    std::string autoTool;
    Json autoArgs;
    bool haveAutoArgs = false;
    bool autoConnectDone = false;
};

void resetShotTimer(GuiState& st, int ms) {
    if (!st.shotMode) return;
    HWND h = st.hwnd.load();
    if (!h) return;
    KillTimer(h, 1);
    SetTimer(h, 1, (UINT)std::max(50, ms), nullptr);
}

std::shared_ptr<GuiState> g_state;
std::mutex g_workerMu;
int g_workers = 0;

// ---------------------------------------------------------------- DPI-aware layout

struct RectI { int x = 0, y = 0, w = 0, h = 0; RECT toRect() const { RECT r{x, y, x + w, y + h}; return r; } };

struct Layout {
    int dpi = 96;
    int clientW = 0, clientH = 0;
    RectI path, open, apply, save;
    RectI lblServers, servers, btnConnect, lblConfig, config;
    RectI lblTools, tools, lblArgs, args, call, templ, res, prom;
    RectI lblResp, chkRaw, response, lblImg, preview, saveImg;
    RectI status;
    int S(int v) const { return MulDiv(v, dpi, 96); }
};

Layout computeLayout(int W, int H, int dpi) {
    Layout L;
    L.dpi = dpi;
    L.clientW = W;
    L.clientH = H;
    int M = L.S(12), gap = L.S(8);
    int topY = L.S(10), rowH = L.S(26);
    int btnW = L.S(108);
    L.save = {W - M - btnW, topY, btnW, rowH};
    L.apply = {L.save.x - gap - btnW, topY, btnW, rowH};
    L.open = {L.apply.x - gap - btnW, topY, btnW, rowH};
    int pathX = M + L.S(58);
    L.path = {pathX, topY, std::max(L.S(120), L.open.x - gap - pathX), rowH};

    int statusH = L.S(20), statusY = H - M - statusH;
    int contentBottom = statusY - L.S(8);
    int mainTop = topY + rowH + L.S(10);
    int leftW = L.S(340), midW = L.S(310);
    int leftX = M, midX = leftX + leftW + L.S(14), rightX = midX + midW + L.S(14), rightW = std::max(L.S(160), W - M - rightX);
    int lblH = L.S(18), gapY = L.S(4);

    // left column
    L.lblServers = {leftX, mainTop, leftW, lblH};
    int servH = std::min(L.S(116), std::max(L.S(60), (contentBottom - mainTop) / 5));
    L.servers = {leftX, L.lblServers.y + lblH + gapY, leftW, servH};
    L.btnConnect = {leftX, L.servers.y + servH + L.S(6), L.S(130), L.S(28)};
    L.lblConfig = {leftX, L.btnConnect.y + L.btnConnect.h + L.S(8), leftW, lblH};
    L.config = {leftX, L.lblConfig.y + lblH + gapY, leftW, std::max(L.S(60), contentBottom - (L.lblConfig.y + lblH + gapY))};

    // middle column
    L.lblTools = {midX, mainTop, midW, lblH};
    int toolsH = std::min(L.S(214), std::max(L.S(80), (contentBottom - mainTop) / 3));
    L.tools = {midX, L.lblTools.y + lblH + gapY, midW, toolsH};
    L.lblArgs = {midX, L.tools.y + toolsH + L.S(8), midW, lblH};
    int argsH = std::min(L.S(122), std::max(L.S(60), (contentBottom - L.lblArgs.y) / 3));
    L.args = {midX, L.lblArgs.y + lblH + gapY, midW, argsH};
    int btnH = L.S(32);
    L.call = {midX, L.args.y + argsH + L.S(8), L.S(150), btnH};
    L.templ = {L.call.x + L.call.w + L.S(6), L.call.y, std::max(L.S(60), midW - L.call.w - L.S(6)), btnH};
    int half = (midW - L.S(6)) / 2;
    L.res = {midX, L.call.y + btnH + L.S(8), half, L.S(28)};
    L.prom = {L.res.x + half + L.S(6), L.res.y, half, L.S(28)};

    // right column
    L.lblResp = {rightX, mainTop, L.S(120), lblH};
    L.chkRaw = {rightX + rightW - L.S(180), mainTop - L.S(2), L.S(180), L.S(22)};
    int respH = std::max(L.S(100), (contentBottom - mainTop) * 47 / 100);
    L.response = {rightX, L.lblResp.y + lblH + gapY, rightW, respH};
    L.lblImg = {rightX, L.response.y + respH + L.S(8), L.S(150), lblH};
    L.saveImg = {rightX + rightW - L.S(190), L.lblImg.y - L.S(2), L.S(190), L.S(24)};
    int prevY = L.lblImg.y + lblH + gapY;
    L.preview = {rightX, prevY, rightW, std::max(L.S(60), contentBottom - prevY)};

    L.status = {M, statusY, W - 2 * M, statusH};
    return L;
}

void place(HWND h, const RectI& r, bool show = true) {
    if (!h) return;
    MoveWindow(h, r.x, r.y, std::max(1, r.w), std::max(1, r.h), TRUE);
    if (show) ShowWindow(h, SW_SHOW);
}

void applyLayout(GuiState& st) {
    RECT rc;
    if (!GetClientRect(st.hwnd.load(), &rc)) return;
    st.clientW = rc.right - rc.left;
    st.clientH = rc.bottom - rc.top;
    Layout L = computeLayout(st.clientW, st.clientH, st.dpi);
    RectI lblPath{L.S(12), L.path.y + L.S(4), L.S(54), L.S(20)};
    place(st.hLblPath, lblPath);
    place(st.hPath, L.path);
    place(st.hBtnOpen, L.open);
    place(st.hBtnApply, L.apply);
    place(st.hBtnSave, L.save);
    place(st.hLblServers, L.lblServers);
    place(st.hServers, L.servers);
    place(st.hBtnConnect, L.btnConnect);
    place(st.hLblConfig, L.lblConfig);
    place(st.hConfig, L.config);
    place(st.hLblTools, L.lblTools);
    place(st.hTools, L.tools);
    place(st.hLblArgs, L.lblArgs);
    place(st.hArgs, L.args);
    place(st.hBtnCall, L.call);
    place(st.hBtnTemplate, L.templ);
    place(st.hBtnResources, L.res);
    place(st.hBtnPrompts, L.prom);
    place(st.hLblResponse, L.lblResp);
    place(st.hChkRaw, L.chkRaw);
    place(st.hResponse, L.response);
    place(st.hLblImage, L.lblImg);
    place(st.hBtnSaveImg, L.saveImg);
    place(st.hPreview, L.preview);
    place(st.hStatus, L.status);
    InvalidateRect(st.hwnd.load(), nullptr, TRUE);
}

// ---------------------------------------------------------------- UI updates

void setStatus(GuiState& st, const std::string& text) {
    if (st.hStatus) setEditUtf8(st.hStatus, text);
}

bool rawChecked(const GuiState& st) {
    return st.hChkRaw && SendMessageW(st.hChkRaw, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void updateResponseText(GuiState& st) {
    if (!st.hResponse) return;
    bool raw = st.hasRaw && rawChecked(st);
    setEditUtf8(st.hResponse, raw ? st.lastRaw : st.lastDisplay);
    // keep the start visible
    SendMessageW(st.hResponse, EM_SETSEL, 0, 0);
    SendMessageW(st.hResponse, EM_SCROLLCARET, 0, 0);
}

void updateEnabled(GuiState& st) {
    bool idle = !st.busy;
    bool connected = st.selectedServer >= 0 && st.selectedServer < (int)st.serverNames.size() &&
                     st.clients.count(st.serverNames[st.selectedServer]) &&
                     st.clients[st.serverNames[st.selectedServer]]->connected();
    EnableWindow(st.hBtnOpen, idle);
    EnableWindow(st.hBtnApply, idle);
    EnableWindow(st.hBtnSave, idle);
    EnableWindow(st.hBtnConnect, idle && st.selectedServer >= 0);
    EnableWindow(st.hServers, idle);
    EnableWindow(st.hTools, idle);
    EnableWindow(st.hBtnCall, idle && connected && st.selectedTool >= 0);
    EnableWindow(st.hBtnTemplate, idle && st.selectedTool >= 0);
    EnableWindow(st.hBtnResources, idle && connected);
    EnableWindow(st.hBtnPrompts, idle && connected);
    EnableWindow(st.hBtnSaveImg, idle && !st.lastImageBytes.empty());
    EnableWindow(st.hChkRaw, true);
}

void clearPreview(GuiState& st) {
    st.hasPreview = false;
    st.previewBGRA.clear();
    st.previewW = st.previewH = 0;
    st.lastImageBytes.clear();
    st.lastImageMime.clear();
    st.previewNote.clear();
    if (st.hPreview) InvalidateRect(st.hPreview, nullptr, TRUE);
}

void loadPreviewFromResult(GuiState& st, const std::vector<McpImage>& images) {
    st.lastImageBytes.clear();
    st.lastImageMime.clear();
    st.previewBGRA.clear();
    st.previewW = st.previewH = 0;
    st.hasPreview = false;
    st.previewNote.clear();
    if (images.empty()) return;
    const McpImage& im = images.front();
    st.lastImageBytes = im.bytes;
    st.lastImageMime = im.mime;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    std::string err;
    if (decodePngBytes(im.bytes.data(), im.bytes.size(), w, h, rgba, err)) {
        st.previewBGRA.resize((size_t)w * (size_t)h * 4);
        for (size_t i = 0, n = (size_t)w * (size_t)h; i < n; i++) {
            st.previewBGRA[i * 4 + 0] = rgba[i * 4 + 2];
            st.previewBGRA[i * 4 + 1] = rgba[i * 4 + 1];
            st.previewBGRA[i * 4 + 2] = rgba[i * 4 + 0];
            st.previewBGRA[i * 4 + 3] = 255;
        }
        st.previewW = w;
        st.previewH = h;
        st.hasPreview = true;
    } else {
        st.previewNote = "PNG не декодирован: " + err;
    }
    if (st.hPreview) InvalidateRect(st.hPreview, nullptr, TRUE);
}

void showResult(GuiState& st, const Json& result, const std::string& prefix) {
    std::string text;
    std::vector<McpImage> images;
    mcpExtractContent(result, text, images);
    bool isError = result.isObject() && result.get("isError") && result.get("isError")->isBool() && result.get("isError")->b;
    if (!prefix.empty()) text = prefix + "\n" + text;
    if (text.empty() && images.empty()) text = result.dump(2);
    if (isError) text = "ОШИБКА ИНСТРУМЕНТА:\n" + text;
    st.lastDisplay = text;
    st.lastRaw = result.dump(2);
    st.hasRaw = true;
    loadPreviewFromResult(st, images);
    updateResponseText(st);
    updateEnabled(st);
}

void fillTools(GuiState& st, int serverIdx) {
    SendMessageW(st.hTools, LB_RESETCONTENT, 0, 0);
    st.tools.clear();
    st.selectedTool = -1;
    if (serverIdx >= 0 && serverIdx < (int)st.serverTools.size()) st.tools = st.serverTools[serverIdx];
    for (const auto& t : st.tools) {
        std::string name = t.get("name") ? t.get("name")->string() : "?";
        std::string title = t.get("title") ? t.get("title")->string() : "";
        std::wstring w = toWide(title.empty() ? name : name + " — " + title);
        SendMessageW(st.hTools, LB_ADDSTRING, 0, (LPARAM)w.c_str());
    }
    if (!st.tools.empty()) {
        SendMessageW(st.hTools, LB_SETCURSEL, 0, 0);
        st.selectedTool = 0;
        Json schema = st.tools[0].get("inputSchema") ? *st.tools[0].get("inputSchema") : Json::object();
        setEditUtf8(st.hArgs, mcpArgsTemplate(schema).dump(2));
    } else {
        setEditUtf8(st.hArgs, "{}");
    }
    updateEnabled(st);
}

void selectServer(GuiState& st, int idx) {
    if (idx < 0 || idx >= (int)st.serverNames.size()) {
        st.selectedServer = -1;
        fillTools(st, -1);
        return;
    }
    st.selectedServer = idx;
    SendMessageW(st.hServers, LB_SETCURSEL, idx, 0);
    const std::string& name = st.serverNames[idx];
    auto it = st.clients.find(name);
    if (it != st.clients.end() && it->second && it->second->connected()) {
        fillTools(st, idx);
        if (!st.tools.empty()) {
            std::string tname = st.tools[0].get("name") ? st.tools[0].get("name")->string() : "";
            setStatus(st, "Подключено: " + name + " — " + st.serverInfoLine[idx] + "; инструментов: " + std::to_string(st.tools.size()) + " (выбран " + tname + ")");
        } else {
            setStatus(st, "Подключено: " + name + " — " + st.serverInfoLine[idx] + "; инструментов нет");
        }
    } else {
        fillTools(st, -1);
        st.selectedTool = -1;
        setEditUtf8(st.hArgs, "{}");
        setStatus(st, "Сервер '" + name + "' не подключён — нажмите «Подключить» (или двойной клик по серверу)");
    }
    updateEnabled(st);
}

void selectToolIndex(GuiState& st, int idx) {
    if (idx < 0 || idx >= (int)st.tools.size()) { st.selectedTool = -1; updateEnabled(st); return; }
    st.selectedTool = idx;
    const Json& t = st.tools[idx];
    std::string name = t.get("name") ? t.get("name")->string() : "?";
    std::string desk = t.get("description") ? oneLine(t.get("description")->string()) : "";
    Json schema = t.get("inputSchema") ? *t.get("inputSchema") : Json::object();
    setEditUtf8(st.hArgs, mcpArgsTemplate(schema).dump(2));
    if (desk.size() > 180) desk = desk.substr(0, 177) + "...";
    setStatus(st, "Инструмент: " + name + (desk.empty() ? "" : " — " + desk));
    updateEnabled(st);
}

// ---------------------------------------------------------------- background worker

void startWorker(const std::shared_ptr<GuiState>& st, std::function<void(AsyncResult&)> work, ResultKind kind, const std::string& server) {
    st->busy = true;
    updateEnabled(*st);
    setStatus(*st, "Выполняется…");
    {
        std::lock_guard<std::mutex> lk(g_workerMu);
        g_workers++;
    }
    std::thread([st, work, kind, server]() {
        auto res = std::make_unique<AsyncResult>();
        res->kind = kind;
        res->server = server;
        try { work(*res); } catch (const std::exception& e) { res->ok = false; res->error = e.what(); }
        catch (...) { res->ok = false; res->error = "неизвестная ошибка"; }
        {
            std::lock_guard<std::mutex> lk(g_workerMu);
            g_workers--;
        }
        HWND h = st->hwnd.load();
        if (h && PostMessageW(h, WM_APP_RESULT, 0, (LPARAM)res.get())) res.release();
    }).detach();
}

void startConnect(const std::shared_ptr<GuiState>& st, int idx) {
    if (st->busy || idx < 0 || idx >= (int)st->serverNames.size()) return;
    McpServerConfig sc = st->cfg.servers[idx];
    st->selectedServer = idx;
    SendMessageW(st->hServers, LB_SETCURSEL, idx, 0);
    std::string name = sc.name;
    startWorker(st, [sc, name](AsyncResult& res) {
        auto c = std::make_shared<McpClient>();
        std::string err;
        if (!c->connect(sc, err)) { res.ok = false; res.error = err; return; }
        res.client = c;
        std::string terr;
        if (!c->listTools(res.tools, terr)) {
            res.tools = Json::array();
            res.warning = "tools/list: " + terr;
        }
        res.ok = true;
    }, ResultKind::Connect, name);
}

void startCall(const std::shared_ptr<GuiState>& st) {
    if (st->busy || st->selectedServer < 0 || st->selectedTool < 0) return;
    const std::string& sname = st->serverNames[st->selectedServer];
    auto it = st->clients.find(sname);
    if (it == st->clients.end() || !it->second || !it->second->connected()) return;
    auto client = it->second;
    if (st->selectedTool < 0 || st->selectedTool >= (int)st->tools.size()) return;
    std::string tool = st->tools[st->selectedTool].get("name") ? st->tools[st->selectedTool].get("name")->string() : "";
    if (tool.empty()) return;
    std::string argsText = getEditUtf8(st->hArgs);
    if (trimStr(argsText).empty()) argsText = "{}";
    if (argsText.size() >= 3 && (unsigned char)argsText[0] == 0xEF && (unsigned char)argsText[1] == 0xBB && (unsigned char)argsText[2] == 0xBF) argsText.erase(0, 3);
    Json args;
    JsonError je;
    if (!parseJson(argsText, args, je)) {
        std::string msg = "Аргументы: ошибка JSON (строка " + std::to_string(je.line) + ", колонка " + std::to_string(je.col) + "): " + je.message;
        setStatus(*st, msg);
        st->lastRaw = "{\"error\":" + Json(msg).dump() + "}";
        st->lastDisplay = msg;
        st->hasRaw = false;
        updateResponseText(*st);
        resetShotTimer(*st, 500);
        return;
    }
    if (!args.isObject()) {
        std::string msg = "Аргументы должны быть JSON-объектом, например {}";
        setStatus(*st, msg);
        st->lastDisplay = msg;
        st->lastRaw = msg;
        st->hasRaw = false;
        updateResponseText(*st);
        resetShotTimer(*st, 500);
        return;
    }
    startWorker(st, [client, tool, args](AsyncResult& res) {
        res.tool = tool;
        std::string err;
        if (!client->callTool(tool, args, res.result, err)) { res.ok = false; res.error = err; return; }
        res.ok = true;
    }, ResultKind::Call, sname);
}

void startList(const std::shared_ptr<GuiState>& st, bool prompts) {
    if (st->busy || st->selectedServer < 0) return;
    const std::string& sname = st->serverNames[st->selectedServer];
    auto it = st->clients.find(sname);
    if (it == st->clients.end() || !it->second || !it->second->connected()) return;
    auto client = it->second;
    startWorker(st, [client, prompts](AsyncResult& res) {
        std::string err;
        if (prompts) {
            Json arr;
            if (!client->listPrompts(arr, err)) { res.ok = false; res.error = err; return; }
            res.result = Json::object();
            res.result.set("prompts", arr);
        } else {
            Json arr;
            if (!client->listResources(arr, err)) { res.ok = false; res.error = err; return; }
            res.result = Json::object();
            res.result.set("resources", arr);
        }
        res.ok = true;
    }, prompts ? ResultKind::Prompts : ResultKind::Resources, sname);
}

void handleAsync(const std::shared_ptr<GuiState>& st, std::unique_ptr<AsyncResult> res) {
    st->busy = false;
    if (res->kind == ResultKind::Connect) {
        if (!res->ok) {
            st->serverInfoLine[std::max(0, st->selectedServer)] = "";
            setStatus(*st, "Ошибка подключения '" + res->server + "': " + res->error);
            st->lastDisplay = "Не удалось подключить '" + res->server + "':\n" + res->error;
            st->lastRaw = st->lastDisplay;
            st->hasRaw = false;
            updateResponseText(*st);
            updateEnabled(*st);
            resetShotTimer(*st, 900);
            return;
        }
        int idx = -1;
        for (int i = 0; i < (int)st->serverNames.size(); i++) if (st->serverNames[i] == res->server) { idx = i; break; }
        if (idx < 0) { updateEnabled(*st); return; }
        st->clients[res->server] = res->client;
        st->serverTools[idx].clear();
        if (res->tools.isArray()) for (const auto& t : res->tools.arr) st->serverTools[idx].push_back(t);
        const Json& si = res->client->serverInfo();
        std::string sn = si.get("name") ? si.get("name")->string() : "?";
        std::string sv = si.get("version") ? si.get("version")->string() : "";
        st->serverInfoLine[idx] = sn + (sv.empty() ? "" : " " + sv);
        if (st->selectedServer == idx) {
            fillTools(*st, idx);
            std::string status = "Подключено: " + res->server + " — " + st->serverInfoLine[idx] + " (" + res->client->config().transport() + "); инструментов: " +
                                 std::to_string(st->serverTools[idx].size());
            if (!res->warning.empty()) status += " [" + res->warning + "]";
            setStatus(*st, status);
            // Show server summary in the response area.
            Json summary = Json::object();
            summary.set("serverInfo", res->client->serverInfo());
            summary.set("protocolVersion", res->client->protocolVersion());
            summary.set("capabilities", res->client->capabilities());
            if (!res->client->instructions().empty()) summary.set("instructions", res->client->instructions());
            st->lastDisplay = "Подключено к " + res->server + " (" + res->client->config().transport() + ")\n" + summary.dump(2);
            st->lastRaw = summary.dump(2);
            st->hasRaw = true;
            updateResponseText(*st);
        }
        updateEnabled(*st);
        resetShotTimer(*st, 350);
        if (!st->autoTool.empty() && idx == st->selectedServer) {
            int ti = -1;
            for (int i = 0; i < (int)st->serverTools[idx].size(); i++) {
                const Json& tj = st->serverTools[idx][i];
                if (tj.get("name") && tj.get("name")->isString() && tj.get("name")->str == st->autoTool) { ti = i; break; }
            }
            if (ti >= 0) {
                SendMessageW(st->hTools, LB_SETCURSEL, ti, 0);
                selectToolIndex(*st, ti);
                if (st->haveAutoArgs) setEditUtf8(st->hArgs, st->autoArgs.dump(2));
                startCall(st);
            } else {
                setStatus(*st, "Инструмент '" + st->autoTool + "' не найден у сервера '" + res->server + "'");
            }
        }
        return;
    }
    if (res->kind == ResultKind::Call) {
        if (!res->ok) {
            setStatus(*st, "Ошибка вызова '" + res->tool + "': " + res->error);
            st->lastDisplay = "Ошибка вызова '" + res->tool + "':\n" + res->error;
            st->lastRaw = st->lastDisplay;
            st->hasRaw = false;
            updateResponseText(*st);
            updateEnabled(*st);
            resetShotTimer(*st, 500);
            return;
        }
        showResult(*st, res->result, "");
        bool isError = res->result.isObject() && res->result.get("isError") && res->result.get("isError")->isBool() && res->result.get("isError")->b;
        setStatus(*st, std::string(isError ? "Инструмент вернул ошибку: " : "Готово: ") + res->tool +
                         (st->hasPreview ? " (изображение " + std::to_string(st->previewW) + "x" + std::to_string(st->previewH) + ")" : "") +
                         (st->previewNote.empty() ? "" : " [" + st->previewNote + "]"));
        resetShotTimer(*st, 500);
        return;
    }
    if (res->kind == ResultKind::Resources || res->kind == ResultKind::Prompts) {
        if (!res->ok) {
            setStatus(*st, std::string(res->kind == ResultKind::Resources ? "resources/list: " : "prompts/list: ") + res->error);
            st->lastDisplay = res->error;
            st->lastRaw = res->error;
            st->hasRaw = false;
            updateResponseText(*st);
            updateEnabled(*st);
            resetShotTimer(*st, 500);
            return;
        }
        clearPreview(*st);
        if (res->kind == ResultKind::Resources) {
            const Json* arr = res->result.get("resources");
            std::string text = "Ресурсы (" + std::to_string(arr && arr->isArray() ? arr->arr.size() : 0) + "):";
            if (arr && arr->isArray()) {
                for (const auto& r : arr->arr) {
                    std::string uri = r.get("uri") ? r.get("uri")->string() : "?";
                    std::string name = r.get("name") ? r.get("name")->string() : "";
                    std::string mime = r.get("mimeType") ? r.get("mimeType")->string() : "";
                    text += "\n" + uri + (name.empty() ? "" : "  " + name) + (mime.empty() ? "" : "  " + mime);
                }
            }
            st->lastDisplay = text;
            st->lastRaw = res->result.dump(2);
            setStatus(*st, "Список ресурсов получен (" + std::to_string(arr && arr->isArray() ? arr->arr.size() : 0) + ")");
        } else {
            const Json* arr = res->result.get("prompts");
            std::string text = "Промпты (" + std::to_string(arr && arr->isArray() ? arr->arr.size() : 0) + "):";
            if (arr && arr->isArray()) {
                for (const auto& p : arr->arr) {
                    std::string name = p.get("name") ? p.get("name")->string() : "?";
                    std::string desk = p.get("description") ? oneLine(p.get("description")->string()) : "";
                    text += "\n" + name + (desk.empty() ? "" : " — " + desk);
                }
            }
            st->lastDisplay = text;
            st->lastRaw = res->result.dump(2);
            setStatus(*st, "Список промптов получен (" + std::to_string(arr && arr->isArray() ? arr->arr.size() : 0) + ")");
        }
        st->hasRaw = true;
        updateResponseText(*st);
        updateEnabled(*st);
        resetShotTimer(*st, 500);
    }
}

// ---------------------------------------------------------------- actions

bool loadConfigFileToEditor(GuiState& st, const std::string& path, bool showError) {
    std::vector<uint8_t> bytes;
    if (!readFileBytes(path, bytes)) {
        if (showError) setStatus(st, "Не удалось прочитать файл: " + path);
        return false;
    }
    std::string text(bytes.begin(), bytes.end());
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    setEditUtf8(st.hConfig, text);
    return true;
}

void disconnectAll(GuiState& st) {
    for (auto& kv : st.clients) if (kv.second) kv.second->disconnect();
    st.clients.clear();
    for (auto& v : st.serverTools) v.clear();
    for (auto& s : st.serverInfoLine) s.clear();
}

void applyConfig(GuiState& st, bool fromSave) {
    (void)fromSave;
    if (st.busy) return;
    std::string text = getEditUtf8(st.hConfig);
    McpConfig cfg;
    std::string err;
    if (!parseMcpConfigText(text, cfg, err)) {
        setStatus(st, "Ошибка конфига: " + err);
        st.lastDisplay = "Ошибка конфига:\n" + err + "\n\nОжидается JSON вида:\n" + kSampleConfig;
        st.lastRaw = st.lastDisplay;
        st.hasRaw = false;
        updateResponseText(st);
        return;
    }
    disconnectAll(st);
    st.cfg = cfg;
    st.serverNames.clear();
    for (const auto& s : cfg.servers) st.serverNames.push_back(s.name);
    st.serverTools.assign(st.serverNames.size(), {});
    st.serverInfoLine.assign(st.serverNames.size(), "");
    st.tools.clear();
    st.selectedServer = -1;
    st.selectedTool = -1;
    SendMessageW(st.hServers, LB_RESETCONTENT, 0, 0);
    for (const auto& name : st.serverNames) {
        std::wstring w = toWide(name);
        SendMessageW(st.hServers, LB_ADDSTRING, 0, (LPARAM)w.c_str());
    }
    clearPreview(st);
    st.lastDisplay.clear();
    st.lastRaw.clear();
    st.hasRaw = false;
    updateResponseText(st);
    if (st.serverNames.empty()) {
        setStatus(st, "Конфиг применён, но серверов нет");
        fillTools(st, -1);
        updateEnabled(st);
        return;
    }
    std::string path = getEditUtf8(st.hPath);
    setStatus(st, "Конфиг применён: " + std::to_string(st.serverNames.size()) + " сервер(ов)" + (path.empty() ? "" : " из " + path));
    selectServer(st, 0);
    updateEnabled(st);
}

bool saveConfigFile(GuiState& st) {
    if (st.busy) return false;
    std::string path = trimStr(getEditUtf8(st.hPath));
    if (path.empty()) path = st.opt.configPath;
    if (path.empty()) { setStatus(st, "Укажите путь к конфигу"); return false; }
    std::string text = getEditUtf8(st.hConfig);
    if (!writeFileBytes(path, text.data(), text.size())) {
        setStatus(st, "Не удалось записать конфиг: " + path);
        return false;
    }
    st.opt.configPath = path;
    applyConfig(st, true);
    return true;
}

void onOpenDialog(GuiState& st) {
    if (st.busy) return;
    wchar_t file[MAX_PATH * 4] = {0};
    std::string cur = trimStr(getEditUtf8(st.hPath));
    if (!cur.empty()) {
        std::wstring w = toWide(cur);
        wcsncpy(file, w.c_str(), (sizeof(file) / sizeof(file[0])) - 1);
    }
    OPENFILENAMEW ofn;
    std::memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = st.hwnd.load();
    ofn.lpstrFilter = L"JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)(sizeof(file) / sizeof(file[0]));
    ofn.lpstrTitle = L"Открыть конфиг MCP (mcpServers JSON)";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrDefExt = L"json";
    if (!GetOpenFileNameW(&ofn)) return;
    std::string path = fromWide(file);
    setEditUtf8(st.hPath, path);
    if (loadConfigFileToEditor(st, path, true)) applyConfig(st, false);
}

void onSaveImageDialog(GuiState& st) {
    if (st.busy || st.lastImageBytes.empty()) return;
    wchar_t file[MAX_PATH * 4] = L"mcp_image.png";
    OPENFILENAMEW ofn;
    std::memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = st.hwnd.load();
    ofn.lpstrFilter = L"PNG (*.png)\0*.png\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)(sizeof(file) / sizeof(file[0]));
    ofn.lpstrTitle = L"Сохранить изображение";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrDefExt = L"png";
    if (!GetSaveFileNameW(&ofn)) return;
    std::string path = fromWide(file);
    if (writeFileBytes(path, st.lastImageBytes.data(), st.lastImageBytes.size())) {
        setStatus(st, "Изображение сохранено: " + path);
    } else {
        setStatus(st, "Не удалось сохранить изображение: " + path);
    }
}

// ---------------------------------------------------------------- preview drawing + screenshot

void drawPreview(GuiState& st, HDC dc, const RECT& rc) {
    HBRUSH bg = CreateSolidBrush(RGB(24, 26, 32));
    FillRect(dc, &rc, bg);
    DeleteObject(bg);
    HGDIOBJ oldFont = SelectObject(dc, st.fUi);
    SetBkMode(dc, TRANSPARENT);
    if (st.hasPreview && !st.previewBGRA.empty() && st.previewW > 0 && st.previewH > 0) {
        int availW = rc.right - rc.left - 8, availH = rc.bottom - rc.top - 8;
        double s = std::min((double)availW / st.previewW, (double)availH / st.previewH);
        if (s > 0) {
            int dw = std::max(1, (int)(st.previewW * s)), dh = std::max(1, (int)(st.previewH * s));
            int dx = rc.left + ((rc.right - rc.left) - dw) / 2, dy = rc.top + ((rc.bottom - rc.top) - dh) / 2;
            BITMAPINFO bmi;
            std::memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = st.previewW;
            bmi.bmiHeader.biHeight = -st.previewH;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, dx, dy, dw, dh, 0, 0, st.previewW, st.previewH, st.previewBGRA.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
        }
    } else {
        SetTextColor(dc, RGB(150, 156, 170));
        std::wstring msg = toWide(st.previewNote.empty() ? "Изображения нет" : st.previewNote);
        RECT r = rc;
        DrawTextW(dc, msg.c_str(), (int)msg.size(), &r, DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_SINGLELINE);
    }
    SelectObject(dc, oldFont);
}

bool captureWindowPng(HWND hwnd, const std::string& path, std::string& err) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) { err = "empty client area"; return false; }
    // PrintWindow(PW_RENDERFULLCONTENT) renders the whole window (title bar + borders) from the window's top-left,
    // so the DIB must be window-sized and the client area is cropped out afterwards.
    RECT wr;
    GetWindowRect(hwnd, &wr);
    int ww = std::max(w, (int)(wr.right - wr.left)), wh = std::max(h, (int)(wr.bottom - wr.top));
    POINT org{0, 0};
    ClientToScreen(hwnd, &org);
    int offX = std::max(0, (int)(org.x - wr.left)), offY = std::max(0, (int)(org.y - wr.top));
    HDC wdc = GetDC(hwnd);
    HDC mem = CreateCompatibleDC(wdc);
    BITMAPINFO bmi;
    std::memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = ww;
    bmi.bmiHeader.biHeight = -wh;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(hwnd, wdc);
        err = "CreateDIBSection failed";
        return false;
    }
    HGDIOBJ old = SelectObject(mem, bmp);
    BOOL ok = PrintWindow(hwnd, mem, 2 /* PW_RENDERFULLCONTENT */);
    if (!ok) {
        ok = BitBlt(mem, offX, offY, w, h, wdc, 0, 0, SRCCOPY);
    }
    std::vector<uint8_t> rgba((size_t)w * (size_t)h * 4);
    const uint8_t* src = (const uint8_t*)bits;
    for (int y = 0; y < h; y++) {
        const uint8_t* row = src + ((size_t)(y + offY) * (size_t)ww + (size_t)offX) * 4;
        uint8_t* dst = rgba.data() + (size_t)y * (size_t)w * 4;
        for (int x = 0; x < w; x++) {
            dst[x * 4 + 0] = row[x * 4 + 2];
            dst[x * 4 + 1] = row[x * 4 + 1];
            dst[x * 4 + 2] = row[x * 4 + 0];
            dst[x * 4 + 3] = 255;
        }
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(hwnd, wdc);
    std::string png = encodePng(w, h, 4, rgba.data());
    if (png.empty() || !writeFileBytes(path, png.data(), png.size())) { err = "cannot write PNG"; return false; }
    if (!ok) { err = "PrintWindow failed"; return false; }
    return true;
}

// ---------------------------------------------------------------- window procedure

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto st = g_state;
    switch (msg) {
        case WM_SIZE:
            if (st && wp != SIZE_MINIMIZED) applyLayout(*st);
            return 0;
        case WM_COMMAND: {
            if (!st) break;
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            HWND ctl = (HWND)lp;
            if (ctl == st->hServers && code == LBN_SELCHANGE) {
                int idx = (int)SendMessageW(st->hServers, LB_GETCURSEL, 0, 0);
                if (!st->busy && idx != st->selectedServer) selectServer(*st, idx);
                return 0;
            }
            if (ctl == st->hServers && code == LBN_DBLCLK) {
                int idx = (int)SendMessageW(st->hServers, LB_GETCURSEL, 0, 0);
                if (idx >= 0) startConnect(st, idx);
                return 0;
            }
            if (ctl == st->hTools && code == LBN_SELCHANGE) {
                int idx = (int)SendMessageW(st->hTools, LB_GETCURSEL, 0, 0);
                if (!st->busy) selectToolIndex(*st, idx);
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
                    case ID_BTN_OPEN: onOpenDialog(*st); return 0;
                    case ID_BTN_APPLY: applyConfig(*st, false); return 0;
                    case ID_BTN_SAVE: saveConfigFile(*st); return 0;
                    case ID_BTN_CONNECT: startConnect(st, st->selectedServer); return 0;
                    case ID_BTN_CALL: startCall(st); return 0;
                    case ID_BTN_TEMPLATE:
                        if (st->selectedTool >= 0 && st->selectedTool < (int)st->tools.size()) {
                            Json schema = st->tools[st->selectedTool].get("inputSchema") ? *st->tools[st->selectedTool].get("inputSchema") : Json::object();
                            setEditUtf8(st->hArgs, mcpArgsTemplate(schema).dump(2));
                            setStatus(*st, "Шаблон аргументов обновлён");
                        }
                        return 0;
                    case ID_BTN_RESOURCES: startList(st, false); return 0;
                    case ID_BTN_PROMPTS: startList(st, true); return 0;
                    case ID_BTN_SAVEIMG: onSaveImageDialog(*st); return 0;
                    case ID_CHK_RAW: {
                        updateResponseText(*st);
                        return 0;
                    }
                    default: break;
                }
            }
            break;
        }
        case WM_APP_RESULT: {
            if (!st) { delete (AsyncResult*)lp; break; }
            std::unique_ptr<AsyncResult> res((AsyncResult*)lp);
            handleAsync(st, std::move(res));
            return 0;
        }
        case WM_APP_AUTOCONNECT: {
            if (!st) break;
            if (st->autoConnectDone || st->serverNames.empty()) return 0;
            st->autoConnectDone = true;
            int idx = 0;
            if (st->opt.autoConnect != "*") {
                idx = -1;
                for (int i = 0; i < (int)st->serverNames.size(); i++) if (st->serverNames[i] == st->opt.autoConnect) { idx = i; break; }
            }
            if (idx < 0) {
                setStatus(*st, "Сервер '" + st->opt.autoConnect + "' не найден в конфиге");
                resetShotTimer(*st, 900);
                return 0;
            }
            selectServer(*st, idx);
            startConnect(st, idx);
            return 0;
        }
        case WM_DRAWITEM: {
            if (!st) break;
            DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp;
            if (di && di->CtlID == ID_PREVIEW) {
                drawPreview(*st, di->hDC, di->rcItem);
                return TRUE;
            }
            break;
        }
        case WM_TIMER: {
            if (!st) break;
            if (wp == 1 && st->shotMode) {
                KillTimer(hwnd, 1);
                std::string err;
                if (!captureWindowPng(hwnd, st->shotPath, err)) {
                    st->shotFailed = true;
                    std::fprintf(stderr, "mcp-client: --shot failed: %s\n", err.c_str());
                    std::fflush(stderr);
                }
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY: {
            if (st) {
                st->hwnd.store(nullptr);
                // While a worker is running it may still use clients; skip explicit disconnect (job object cleans up on exit).
                if (!st->busy) {
                    for (auto& kv : st->clients) if (kv.second) kv.second->disconnect();
                }
                st->clients.clear();
            }
            PostQuitMessage(0);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int runMcpClientGui(const McpClientOptions& o) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    auto st = std::make_shared<GuiState>();
    g_state = st;
    st->opt = o;
    st->shotMode = !o.shotPath.empty();
    st->shotPath = o.shotPath;

    HDC screen = GetDC(nullptr);
    int realDpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(nullptr, screen);
    if (realDpi <= 0) realDpi = 96;

    // Logical size 1160x740, scaled to DPI and clamped to the work area so the window always fits.
    RECT work{0, 0, 1920, 1040};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int workW = std::max(320, (int)(work.right - work.left)), workH = std::max(240, (int)(work.bottom - work.top));
    int baseW = o.width > 0 ? o.width : 1160;
    int baseH = o.height > 0 ? o.height : 740;
    int dpi = realDpi;
    int fullW = MulDiv(baseW, dpi, 96), fullH = MulDiv(baseH, dpi, 96);
    if (fullW + 24 > workW || fullH + 60 > workH) {
        int maxDpiW = MulDiv(96, workW - 24, baseW);
        int maxDpiH = MulDiv(96, workH - 60, baseH);
        dpi = std::max(72, std::min(realDpi, std::min(maxDpiW, maxDpiH)));
        fullW = MulDiv(baseW, dpi, 96);
        fullH = MulDiv(baseH, dpi, 96);
    }
    st->dpi = dpi;
    st->fUi = makeFont(92, false, L"Segoe UI", dpi);
    st->fBold = makeFont(92, true, L"Segoe UI", dpi);
    st->fMono = makeFont(92, false, L"Consolas", dpi);
    st->fSmall = makeFont(82, false, L"Segoe UI", dpi);

    WNDCLASSEXW wc;
    std::memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"McpClientWindow";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT wr{0, 0, fullW, fullH};
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int winW = wr.right - wr.left, winH = wr.bottom - wr.top;
    int winX = work.left + std::max(0, (workW - winW) / 2);
    int winY = work.top + std::max(0, (workH - winH) / 2);
    HWND hwnd = CreateWindowExW(0, L"McpClientWindow", L"MCP Client — универсальный пульт MCP (mcpServers)", style,
                                winX, winY, winW, winH, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) { g_state.reset(); return 1; }
    st->hwnd.store(hwnd);
    st->inst = wc.hInstance;

    auto mkEdit = [&](const std::wstring& text, DWORD addStyle, HFONT font, int id, DWORD exStyle = WS_EX_CLIENTEDGE) -> HWND {
        HWND h = CreateWindowExW(exStyle, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | addStyle,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
        return h;
    };
    auto mkBtn = [&](const std::wstring& text, int id) -> HWND {
        HWND h = CreateWindowExW(0, L"BUTTON", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)st->fUi, TRUE);
        return h;
    };
    auto mkLabel = [&](const std::wstring& text) -> HWND {
        HWND h = CreateWindowExW(0, L"STATIC", text.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT,
                                 0, 0, 10, 10, hwnd, nullptr, wc.hInstance, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)st->fUi, TRUE);
        return h;
    };

    st->hLblPath = mkLabel(L"Конфиг:");
    st->hPath = mkEdit(L"", ES_AUTOHSCROLL, st->fUi, ID_PATH);
    st->hBtnOpen = mkBtn(L"Открыть…", ID_BTN_OPEN);
    st->hBtnApply = mkBtn(L"Применить", ID_BTN_APPLY);
    st->hBtnSave = mkBtn(L"Сохранить", ID_BTN_SAVE);

    st->hLblServers = mkLabel(L"Серверы (mcpServers)");
    st->hServers = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                   0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_SERVERS, wc.hInstance, nullptr);
    SendMessageW(st->hServers, WM_SETFONT, (WPARAM)st->fUi, TRUE);
    st->hBtnConnect = mkBtn(L"Подключить", ID_BTN_CONNECT);
    st->hLblConfig = mkLabel(L"Конфиг JSON (вставьте сюда mcpServers)");
    st->hConfig = mkEdit(L"", WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL, st->fMono, ID_CONFIG);

    st->hLblTools = mkLabel(L"Инструменты");
    st->hTools = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_TOOLS, wc.hInstance, nullptr);
    SendMessageW(st->hTools, WM_SETFONT, (WPARAM)st->fUi, TRUE);
    st->hLblArgs = mkLabel(L"Аргументы (JSON)");
    st->hArgs = mkEdit(L"{}", WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL, st->fMono, ID_ARGS);
    st->hBtnCall = mkBtn(L"Вызвать", ID_BTN_CALL);
    st->hBtnTemplate = mkBtn(L"Шаблон", ID_BTN_TEMPLATE);
    st->hBtnResources = mkBtn(L"Ресурсы", ID_BTN_RESOURCES);
    st->hBtnPrompts = mkBtn(L"Промпты", ID_BTN_PROMPTS);

    st->hLblResponse = mkLabel(L"Ответ");
    st->hChkRaw = CreateWindowExW(0, L"BUTTON", L"Сырой JSON", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                  0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_CHK_RAW, wc.hInstance, nullptr);
    SendMessageW(st->hChkRaw, WM_SETFONT, (WPARAM)st->fUi, TRUE);
    st->hResponse = mkEdit(L"", WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY | ES_NOHIDESEL, st->fMono, ID_RESPONSE);
    st->hLblImage = mkLabel(L"Изображение из ответа");
    st->hBtnSaveImg = mkBtn(L"Сохранить PNG…", ID_BTN_SAVEIMG);
    st->hPreview = CreateWindowExW(WS_EX_CLIENTEDGE, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_PREVIEW, wc.hInstance, nullptr);

    st->hStatus = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_READONLY | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)ID_STATUS, wc.hInstance, nullptr);
    SendMessageW(st->hStatus, WM_SETFONT, (WPARAM)st->fSmall, TRUE);

    // Initial config: --config path, or default ./mcp_servers.json.
    std::string path = o.configPath.empty() ? "mcp_servers.json" : o.configPath;
    setEditUtf8(st->hPath, path);
    if (loadConfigFileToEditor(*st, path, false)) {
        applyConfig(*st, false);
    } else {
        setEditUtf8(st->hConfig, kSampleConfig);
        setStatus(*st, "Файл конфига не найден: вставьте JSON mcpServers и нажмите «Применить» или «Сохранить»");
        updateEnabled(*st);
    }
    st->autoTool = o.autoTool;
    {
        std::string argsText;
        if (!o.argsFile.empty()) {
            std::vector<uint8_t> bytes;
            if (readFileBytes(o.argsFile, bytes)) argsText.assign(bytes.begin(), bytes.end());
        } else {
            argsText = o.argsJson;
        }
        if (argsText.size() >= 3 && (unsigned char)argsText[0] == 0xEF && (unsigned char)argsText[1] == 0xBB && (unsigned char)argsText[2] == 0xBF) argsText.erase(0, 3);
        Json a;
        JsonError je;
        if (!argsText.empty() && parseJson(argsText, a, je) && a.isObject()) { st->autoArgs = a; st->haveAutoArgs = true; }
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    if (st->shotMode) {
        int ms = o.shotDelayMs > 0 ? o.shotDelayMs : (o.autoConnect.empty() ? 900 : 15000);
        SetTimer(hwnd, 1, (UINT)std::max(50, ms), nullptr);
    }
    if (!o.autoConnect.empty()) PostMessageW(hwnd, WM_APP_AUTOCONNECT, 0, 0);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    int rc = st->shotFailed ? 1 : 0;
    // Allow detached workers to finish only if they are idle; process exit cleans up the rest.
    g_state.reset();
    if (st->fUi) DeleteObject(st->fUi);
    if (st->fBold) DeleteObject(st->fBold);
    if (st->fMono) DeleteObject(st->fMono);
    if (st->fSmall) DeleteObject(st->fSmall);
    UnregisterClassW(L"McpClientWindow", wc.hInstance);
    return rc;
}

}  // namespace sf
