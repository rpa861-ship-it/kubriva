// SceneForge Connect — Win32 GUI window: public URL, copy/open buttons, QR code, Claude instructions, stats.
#include "connect.hpp"
#include "http_mcp.hpp"
#include "mcp.hpp"
#include "qrcode.hpp"
#include "tunnel.hpp"
#include "version.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sf {
namespace {

// ---------------------------------------------------------------- helpers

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

std::string trimStr(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

// ---------------------------------------------------------------- health probe (curl.exe)

std::string findCurl() {
    wchar_t winDir[MAX_PATH];
    if (GetWindowsDirectoryW(winDir, MAX_PATH) > 0) {
        std::wstring p = std::wstring(winDir) + L"\\System32\\curl.exe";
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return fromWide(p);
    }
    wchar_t buf[MAX_PATH * 4];
    DWORD n = SearchPathW(nullptr, L"curl.exe", nullptr, (DWORD)(sizeof(buf) / sizeof(buf[0])), buf, nullptr);
    if (n > 0 && n < (DWORD)(sizeof(buf) / sizeof(buf[0]))) return fromWide(std::wstring(buf, n));
    return "";
}

std::string quoteArg(const std::string& a) {
    if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos) return a;
    std::string out = "\"";
    for (char ch : a) {
        if (ch == '"') out += "\\\"";
        else out += ch;
    }
    out += "\"";
    return out;
}

bool probeHealth(const std::string& url, int timeoutSec, std::string& detail) {
    std::string curl = findCurl();
    if (curl.empty()) {
        detail = "curl.exe not found";
        return false;
    }
    std::string args = "-sS -m " + std::to_string(timeoutSec) + " -o NUL -w \"%{http_code}\" " + quoteArg(url);
    SECURITY_ATTRIBUTES sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE outRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0)) return false;
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    HANDLE nulIn = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si;
    std::memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = outWrite;
    si.hStdError = outWrite;
    si.hStdInput = nulIn;
    std::wstring wcmd = toWide(quoteArg(curl) + " " + args);
    std::vector<wchar_t> cmd(wcmd.begin(), wcmd.end());
    cmd.push_back(L'\0');
    PROCESS_INFORMATION pi;
    std::memset(&pi, 0, sizeof(pi));
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(outWrite);
    if (nulIn != INVALID_HANDLE_VALUE) CloseHandle(nulIn);
    if (!ok) {
        CloseHandle(outRead);
        detail = "cannot start curl";
        return false;
    }
    std::string out;
    char buf[512];
    for (;;) {
        DWORD n = 0;
        if (!ReadFile(outRead, buf, sizeof(buf), &n, nullptr) || n == 0) break;
        if (out.size() < 4096) out.append(buf, n);
    }
    CloseHandle(outRead);
    DWORD wr = WaitForSingleObject(pi.hProcess, (DWORD)(timeoutSec + 4) * 1000u);
    if (wr != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    detail = trimStr(out);
    return code == 0 && detail == "200";
}

// ---------------------------------------------------------------- background verifier (public /healthz probe)

// One dedicated background thread probes the public URL; the UI thread never blocks on curl.
struct Verifier {
    std::mutex mu;
    std::condition_variable cv;
    std::string target;              // health URL being probed ("" = idle)
    unsigned gen = 0;                // increments on every request/clear
    bool quit = false;
    std::atomic<int> state{0};       // 0 idle, 1 checking, 2 ok, 3 failed
    std::thread thread;

    Verifier() { thread = std::thread([this]() { run(); }); }
    ~Verifier() { stop(); }
    Verifier(const Verifier&) = delete;
    Verifier& operator=(const Verifier&) = delete;

    void stop() {
        {
            std::lock_guard<std::mutex> lk(mu);
            quit = true;
            target.clear();
        }
        cv.notify_all();
        if (thread.joinable()) thread.join();
    }
    void request(const std::string& healthUrl) {
        {
            std::lock_guard<std::mutex> lk(mu);
            target = healthUrl;
            gen++;
            state.store(1);
        }
        cv.notify_all();
    }
    void clear() {
        {
            std::lock_guard<std::mutex> lk(mu);
            target.clear();
            gen++;
            state.store(0);
        }
        cv.notify_all();
    }
    void run() {
        for (;;) {
            std::string url;
            unsigned myGen = 0;
            {
                std::unique_lock<std::mutex> lk(mu);
                cv.wait(lk, [&]() { return quit || !target.empty(); });
                if (quit) return;
                url = target;
                myGen = gen;
            }
            bool ok = false, stillCurrent = true;
            for (int i = 0; i < 3 && stillCurrent; i++) {
                std::string detail;
                if (probeHealth(url, 6, detail)) { ok = true; break; }
                for (int k = 0; k < 12; k++) {
                    {
                        std::unique_lock<std::mutex> lk(mu);
                        if (quit || gen != myGen || target != url) { stillCurrent = false; break; }
                    }
                    Sleep(100);
                }
            }
            if (!stillCurrent) continue;
            {
                std::lock_guard<std::mutex> lk(mu);
                if (!quit && gen == myGen && target == url) {
                    state.store(ok ? 2 : 3);
                    target.clear();
                }
            }
        }
    }
};

// ---------------------------------------------------------------- shared state

struct GuiState {
    ConnectOptions opt;
    HttpMcpServer server;
    TunnelManager tunnel;
    Verifier verifier;
};

struct RectI {
    int x = 0, y = 0, w = 0, h = 0;
};

struct Layout {
    int dpi = 96;
    int clientW = 0, clientH = 0;
    RectI statusCard, urlCard, edit, btnCopy, btnOpen, btnRetry, qrCard, stepsCard, warnCard, statsLine;
    int L(int v) const { return MulDiv(v, dpi, 96); }
};

struct ViewModel {
    std::string status;
    COLORREF color = RGB(100, 116, 139);
    std::string detail;
    std::string urlLabel;
    std::string url;
    std::string helperUrl;
    bool isPublic = false;
    int verifyState = 0;
    int port = 0;
    McpStats stats;
};

struct GuiCtx {
    GuiState* st = nullptr;
    HWND hwnd = nullptr, hEdit = nullptr, hBtnCopy = nullptr, hBtnOpen = nullptr, hBtnRetry = nullptr;
    Layout lay;
    HFONT fTitle = nullptr, fSub = nullptr, fStatus = nullptr, fH2 = nullptr, fBody = nullptr, fSmall = nullptr, fTiny = nullptr, fMono = nullptr, fBtn = nullptr, fBtnBold = nullptr, fNum = nullptr;
    ViewModel vm;
    std::string shownUrl;
    std::string qrPayload;
    QrCode qr;
    int qrState = 0;  // 0 no public url, 1 ok, 2 too long
    std::string verifyHealthUrl;
    ULONGLONG copyFlashUntil = 0;
    bool copyFlash = false;
    bool firstPaint = true;
};

GuiCtx* g_ctx = nullptr;

// ---------------------------------------------------------------- drawing helpers

void fillRoundRect(HDC dc, int x, int y, int w, int h, int r, COLORREF fill, COLORREF border) {
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HBRUSH br = CreateSolidBrush(fill);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, br);
    RoundRect(dc, x, y, x + w, y + h, r, r);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pen);
    DeleteObject(br);
}

void fillCircle(HDC dc, int cx, int cy, int r, COLORREF color) {
    HBRUSH br = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, br);
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pen);
    DeleteObject(br);
}

void drawTextUtf8(HDC dc, const std::string& utf8, RECT r, HFONT font, COLORREF color, UINT flags) {
    if (utf8.empty()) return;
    std::wstring w = toWide(utf8);
    HGDIOBJ of = SelectObject(dc, font);
    SetTextColor(dc, color);
    DrawTextW(dc, w.c_str(), (int)w.size(), &r, flags);
    SelectObject(dc, of);
}

int measureTextUtf8(HDC dc, const std::string& utf8, int width, HFONT font, UINT flags) {
    std::wstring w = toWide(utf8);
    HGDIOBJ of = SelectObject(dc, font);
    RECT r{0, 0, width, 0};
    DrawTextW(dc, w.c_str(), (int)w.size(), &r, flags | DT_CALCRECT);
    SelectObject(dc, of);
    return r.bottom - r.top;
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

// ---------------------------------------------------------------- content

const char* kSteps[] = {
    "Откройте Claude (на телефоне или на claude.ai) и войдите в аккаунт.",
    "Настройки → Коннекторы → Добавить пользовательский коннектор (Settings → Connectors → Add custom connector).",
    "Вставьте скопированный URL в поле URL.",
    "Выберите «No sign-in» (без входа) и нажмите «Добавить» / «Add».",
    "В чате нажмите «+» → «Коннекторы» (Connectors) и включите переключатель SceneForge.",
    "Напишите: «Вызови sceneforge_docs, создай сцену с кубом, отрендери и покажи картинку».",
};
const int kStepCount = (int)(sizeof(kSteps) / sizeof(kSteps[0]));

const char* kWarnText =
    "Ссылка содержит секретный токен — не пересылайте её другим: любой, у кого она есть, может управлять SceneForge на этом компьютере. "
    "URL меняется при каждом запуске (бесплатный туннель): после перезапуска удалите старый коннектор в Claude (Настройки → Коннекторы) "
    "и добавьте новый — изменить URL у существующего коннектора нельзя. В remote-режиме рендеры автоматически уменьшаются до 480 px "
    "(ssaa=1), чтобы уложиться в лимит результата Claude ~150 000 символов.";

std::string formatClock(long long unixTime) {
    if (unixTime <= 0) return "";
    std::time_t t = (std::time_t)unixTime;
    std::tm tmv;
    std::tm* p = std::localtime(&t);
    if (!p) return "";
    tmv = *p;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    return buf;
}

// ---------------------------------------------------------------- QR drawing

void drawQr(HDC dc, GuiCtx* c, int x, int y, int area) {
    if (c->qrState == 1 && c->qr.size > 0) {
        int total = c->qr.size + 8;
        int ms = area / total;
        if (ms < 1) ms = 1;
        int used = ms * total;
        int ox = x + (area - used) / 2;
        int oy = y + (area - used) / 2;
        HBRUSH black = CreateSolidBrush(RGB(0, 0, 0));
        for (int my = 0; my < c->qr.size; my++) {
            for (int mx = 0; mx < c->qr.size; mx++) {
                if (!c->qr.module(mx, my)) continue;
                RECT r{ox + (mx + 4) * ms, oy + (my + 4) * ms, ox + (mx + 5) * ms, oy + (my + 5) * ms};
                FillRect(dc, &r, black);
            }
        }
        DeleteObject(black);
        return;
    }
    fillRoundRect(dc, x, y, area, area, c->lay.L(12), RGB(248, 250, 252), RGB(226, 232, 240));
    RECT tr{x + c->lay.L(10), y + area / 2 - c->lay.L(30), x + area - c->lay.L(10), y + area / 2 + c->lay.L(30)};
    std::string msg = c->qrState == 2 ? "URL слишком длинный для QR-кода — скопируйте его кнопкой"
                                      : "QR-код появится, когда туннель будет активен";
    drawTextUtf8(dc, msg, tr, c->fSmall, RGB(100, 116, 139), DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_VCENTER);
}

// ---------------------------------------------------------------- painting

void paintWindow(GuiCtx* c) {
    if (!c || !c->hwnd) return;
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(c->hwnd, &ps);
    RECT rc;
    GetClientRect(c->hwnd, &rc);
    const int W = rc.right, H = rc.bottom;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    HBRUSH bg = CreateSolidBrush(RGB(243, 246, 251));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);
    SetBkMode(mem, TRANSPARENT);

    const Layout& L = c->lay;
    const int s = L.L(1);
    const COLORREF kDark = RGB(15, 23, 42), kMuted = RGB(71, 85, 105), kFaint = RGB(100, 116, 139);
    const COLORREF kCard = RGB(255, 255, 255), kBorder = RGB(226, 232, 240), kAccent = RGB(37, 99, 235);

    // Header
    {
        RECT r{L.L(20), L.L(10), W - L.L(20), L.L(42)};
        drawTextUtf8(mem, "SceneForge Connect", r, c->fTitle, kDark, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
        RECT rs{L.L(20), L.L(43), W - L.L(20), L.L(61)};
        drawTextUtf8(mem, "Публичный MCP-коннектор для Claude (телефон и веб) и других remote-MCP клиентов", rs, c->fSub, kFaint,
                     DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
        RECT rv{W - L.L(160), L.L(14), W - L.L(20), L.L(32)};
        drawTextUtf8(mem, "Streamable HTTP · v" SF_VERSION, rv, c->fTiny, kFaint, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
    }

    // Status card
    {
        const RectI& k = L.statusCard;
        fillRoundRect(mem, k.x, k.y, k.w, k.h, L.L(12), kCard, kBorder);
        fillCircle(mem, k.x + L.L(22), k.y + L.L(21), L.L(6), c->vm.color);
        RECT rt{k.x + L.L(36), k.y + L.L(9), k.x + k.w - L.L(14), k.y + L.L(34)};
        drawTextUtf8(mem, c->vm.status, rt, c->fStatus, kDark, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER | DT_END_ELLIPSIS);
        RECT rd{k.x + L.L(36), k.y + L.L(34), k.x + k.w - L.L(14), k.y + k.h - L.L(4)};
        drawTextUtf8(mem, c->vm.detail, rd, c->fSmall, kMuted, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    }

    // URL card (the edit control itself is a child window drawn by the system)
    {
        const RectI& k = L.urlCard;
        fillRoundRect(mem, k.x, k.y, k.w, k.h, L.L(12), kCard, kBorder);
        RECT rt{k.x + L.L(14), k.y + L.L(6), k.x + k.w - L.L(14), k.y + L.L(25)};
        drawTextUtf8(mem, c->vm.urlLabel, rt, c->fH2, c->vm.isPublic ? kDark : kMuted, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER | DT_END_ELLIPSIS);
    }

    // Hint right of the buttons
    {
        RECT rh{W - L.L(360), L.L(232), W - L.L(20), L.L(248)};
        drawTextUtf8(mem, "Ссылка = пароль. Не пересылайте её другим.", rh, c->fTiny, kFaint, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
    }

    // QR card
    {
        const RectI& k = L.qrCard;
        fillRoundRect(mem, k.x, k.y, k.w, k.h, L.L(12), kCard, kBorder);
        RECT rt{k.x + L.L(14), k.y + L.L(8), k.x + k.w - L.L(14), k.y + L.L(28)};
        drawTextUtf8(mem, "QR-код для телефона", rt, c->fH2, kDark, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
        int area = L.L(176);
        int qx = k.x + (k.w - area) / 2;
        int qy = k.y + L.L(32);
        drawQr(mem, c, qx, qy, area);
        RECT rc2{k.x + L.L(10), k.y + k.h - L.L(38), k.x + k.w - L.L(10), k.y + k.h - L.L(6)};
        drawTextUtf8(mem, "Наведите камеру телефона — откроется страница со ссылкой и кнопкой «Скопировать»", rc2, c->fTiny, kFaint,
                     DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }

    // Steps card
    {
        const RectI& k = L.stepsCard;
        fillRoundRect(mem, k.x, k.y, k.w, k.h, L.L(12), kCard, kBorder);
        RECT rt{k.x + L.L(16), k.y + L.L(8), k.x + k.w - L.L(16), k.y + L.L(28)};
        drawTextUtf8(mem, "Как добавить в Claude", rt, c->fH2, kDark, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
        int y = k.y + L.L(34);
        int tx = k.x + L.L(44);
        int tw = k.w - L.L(44) - L.L(14);
        const UINT tf = DT_LEFT | DT_WORDBREAK | DT_NOPREFIX;
        for (int i = 0; i < kStepCount; i++) {
            int th = measureTextUtf8(mem, kSteps[i], tw, c->fBody, tf);
            int rowH = std::max(th, L.L(21)) + L.L(4);
            if (y + rowH > k.y + k.h - L.L(4)) break;
            fillCircle(mem, k.x + L.L(25), y + L.L(10), L.L(9), kAccent);
            RECT rn{k.x + L.L(16), y, k.x + L.L(34), y + L.L(20)};
            drawTextUtf8(mem, std::to_string(i + 1), rn, c->fNum, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
            RECT rtx{tx, y, tx + tw, y + th + L.L(2)};
            drawTextUtf8(mem, kSteps[i], rtx, c->fBody, kDark, tf);
            y += rowH;
        }
    }

    // Warning card
    {
        const RectI& k = L.warnCard;
        fillRoundRect(mem, k.x, k.y, k.w, k.h, L.L(12), RGB(255, 247, 237), RGB(253, 186, 116));
        RECT rt{k.x + L.L(12), k.y + L.L(8), k.x + k.w - L.L(12), k.y + k.h - L.L(6)};
        drawTextUtf8(mem, kWarnText, rt, c->fSmall, RGB(154, 52, 18), DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    }

    // Stats line
    {
        const McpStats& s2 = c->vm.stats;
        std::string last = "—";
        if (s2.lastCallUnix > 0) {
            std::string name = !s2.lastTool.empty() ? s2.lastTool : (!s2.lastMethod.empty() ? s2.lastMethod : "запрос");
            last = name + " (" + formatClock(s2.lastCallUnix) + ")";
        }
        std::string line = "Запросов к MCP: " + std::to_string(s2.mcpRequests) +
                           "  ·  вызовов инструментов: " + std::to_string(s2.toolCalls) +
                           "  ·  последний вызов: " + last +
                           "  ·  порт: " + std::to_string(c->vm.port) +
                           "  ·  папка: " + c->st->opt.root;
        const RectI& k = L.statsLine;
        RECT rt{k.x, k.y, k.x + k.w, k.y + k.h};
        drawTextUtf8(mem, line, rt, c->fTiny, kFaint, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER | DT_END_ELLIPSIS);
    }

    (void)s;
    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(c->hwnd, &ps);
}

// ---------------------------------------------------------------- state updates

void startTunnel(GuiCtx* c) {
    GuiState* st = c->st;
    st->tunnel.stop();
    TunnelConfig tc;
    tc.localPort = st->server.port();
    tc.provider = c->st->opt.provider;
    tc.cloudflaredPath = c->st->opt.cloudflaredPath;
    tc.sshPath = c->st->opt.sshPath;
    st->tunnel.start(tc);
}

void updateState(GuiCtx* c) {
    GuiState* st = c->st;
    TunnelStatus ts = st->tunnel.status();
    if (ts.phase == "active" && !ts.publicUrl.empty()) {
        if (st->server.publicUrl() != ts.publicUrl) st->server.setPublicUrl(ts.publicUrl);
    } else {
        if (!st->server.publicUrl().empty()) st->server.setPublicUrl("");
    }
    if (ts.phase == "active" && !ts.publicUrl.empty()) {
        std::string health = ts.publicUrl + "/healthz";
        if (c->verifyHealthUrl != health) {
            c->verifyHealthUrl = health;
            st->verifier.request(health);
        }
    } else if (!c->verifyHealthUrl.empty()) {
        c->verifyHealthUrl.clear();
        st->verifier.clear();
    }

    ViewModel vm;
    vm.port = st->server.port();
    vm.stats = st->server.stats();
    const std::string localMcp = st->server.localMcpUrl();
    const std::string localHelper = st->server.localHelperUrl();
    const std::string localLabel = "Локальный URL (только этот компьютер — публичный туннель не активен):";
    const std::string publicLabel = "Публичный URL для Claude — скопируйте и вставьте в коннектор:";
    vm.verifyState = st->verifier.state.load();
    if (ts.phase == "active" && !ts.publicUrl.empty()) {
        vm.isPublic = true;
        vm.status = "Туннель активен — URL готов к подключению";
        vm.color = RGB(22, 163, 74);
        std::string prov = ts.provider == "ssh" ? "localhost.run (SSH-туннель)" : "Cloudflare quick tunnel (HTTPS)";
        std::string vnote;
        if (vm.verifyState == 2) vnote = " · проверено из интернета ✓";
        else if (vm.verifyState == 3) vnote = " · проверка из интернета не прошла — откройте тест-страницу в браузере или нажмите «Перезапустить туннель»";
        else vnote = " · идёт проверка доступности из интернета…";
        vm.detail = "Провайдер: " + prov + vnote + ".";
        vm.urlLabel = publicLabel;
        vm.url = st->server.publicMcpUrl();
        vm.helperUrl = st->server.publicHelperUrl();
    } else if (ts.phase == "starting" || ts.phase == "connecting") {
        vm.status = "Подключение публичного туннеля…";
        vm.color = RGB(217, 119, 6);
        vm.detail = ts.detail.empty() ? "Запуск туннеля, подождите несколько секунд…" : ts.detail;
        vm.urlLabel = localLabel;
        vm.url = localMcp;
        vm.helperUrl = localHelper;
    } else if (ts.phase == "error") {
        vm.status = "Туннель недоступен — остался только локальный доступ";
        vm.color = RGB(220, 38, 38);
        vm.detail = ts.error.empty() ? "Не удалось поднять туннель." : ts.error;
        vm.urlLabel = localLabel;
        vm.url = localMcp;
        vm.helperUrl = localHelper;
    } else if (ts.phase == "disabled") {
        vm.status = "Локальный режим (туннель отключён)";
        vm.color = RGB(71, 85, 105);
        vm.detail = "Публичный URL не создаётся: Claude с телефона не сможет подключиться. Перезапустите программу без --no-tunnel, чтобы поднять туннель.";
        vm.urlLabel = localLabel;
        vm.url = localMcp;
        vm.helperUrl = localHelper;
    } else {
        vm.status = "Запуск…";
        vm.color = RGB(217, 119, 6);
        vm.detail = ts.detail.empty() ? "Подготовка локального MCP-сервера и туннеля…" : ts.detail;
        vm.urlLabel = localLabel;
        vm.url = localMcp;
        vm.helperUrl = localHelper;
    }

    const ViewModel& old = c->vm;
    bool changed = c->firstPaint || old.status != vm.status || old.detail != vm.detail || old.url != vm.url || old.helperUrl != vm.helperUrl ||
                   old.urlLabel != vm.urlLabel || old.isPublic != vm.isPublic || old.port != vm.port || old.verifyState != vm.verifyState ||
                   old.stats.mcpRequests != vm.stats.mcpRequests || old.stats.toolCalls != vm.stats.toolCalls ||
                   old.stats.helperViews != vm.stats.helperViews || old.stats.initRequests != vm.stats.initRequests ||
                   old.stats.lastTool != vm.stats.lastTool || old.stats.lastMethod != vm.stats.lastMethod ||
                   old.stats.lastCallUnix != vm.stats.lastCallUnix;
    if (!changed) return;
    c->firstPaint = false;
    c->vm = vm;

    if (vm.url != c->shownUrl) {
        c->shownUrl = vm.url;
        std::wstring w = toWide(vm.url);
        SetWindowTextW(c->hEdit, w.c_str());
    }
    std::string qrWant = vm.isPublic ? vm.helperUrl : std::string();
    if (qrWant != c->qrPayload) {
        c->qrPayload = qrWant;
        c->qr = QrCode();
        if (qrWant.empty()) c->qrState = 0;
        else if (qrEncode(qrWant, c->qr)) c->qrState = 1;
        else c->qrState = 2;
    }
    InvalidateRect(c->hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------- window proc

void copyToClipboard(HWND hwnd, const std::string& utf8) {
    if (utf8.empty()) return;
    std::wstring w = toWide(utf8);
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            std::memcpy(p, w.c_str(), bytes);
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
}

void drawOwnerButton(const DRAWITEMSTRUCT* dis, GuiCtx* c) {
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    const bool isCopy = (dis->hwndItem == c->hBtnCopy);
    const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    const bool focused = (dis->itemState & ODS_FOCUS) != 0;

    HBRUSH pageBg = CreateSolidBrush(RGB(243, 246, 251));
    FillRect(dc, &rc, pageBg);
    DeleteObject(pageBg);

    COLORREF fill, border, textColor;
    if (isCopy) {
        fill = c->copyFlash ? RGB(22, 163, 74) : RGB(37, 99, 235);
        border = fill;
        if (pressed) fill = c->copyFlash ? RGB(21, 128, 61) : RGB(29, 78, 216);
        textColor = RGB(255, 255, 255);
    } else {
        fill = pressed ? RGB(219, 234, 254) : RGB(255, 255, 255);
        border = focused ? RGB(37, 99, 235) : RGB(203, 213, 225);
        textColor = RGB(15, 23, 42);
    }
    if (disabled) {
        fill = RGB(226, 232, 240);
        border = fill;
        textColor = RGB(148, 163, 184);
    }
    RECT rr = rc;
    InflateRect(&rr, -1, -1);
    if (pressed) OffsetRect(&rr, 0, 1);
    fillRoundRect(dc, rr.left, rr.top, rr.right - rr.left, rr.bottom - rr.top, c->lay.L(8), fill, border);

    wchar_t text[128];
    text[0] = 0;
    GetWindowTextW(dis->hwndItem, text, 128);
    RECT tr = rr;
    HGDIOBJ oldFont = SelectObject(dc, isCopy ? c->fBtnBold : c->fBtn);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, textColor);
    DrawTextW(dc, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, oldFont);
    if (focused && !disabled) {
        RECT fr = rc;
        InflateRect(&fr, -c->lay.L(4), -c->lay.L(4));
        DrawFocusRect(dc, &fr);
    }
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    GuiCtx* c = g_ctx;
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            paintWindow(c);
            return 0;
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT* dis = (const DRAWITEMSTRUCT*)lp;
            if (c && dis && dis->CtlType == ODT_BUTTON && (dis->CtlID == 1001 || dis->CtlID == 1002 || dis->CtlID == 1003)) {
                drawOwnerButton(dis, c);
                return TRUE;
            }
            break;
        }
        case WM_TIMER:
            if (wp == 1 && c) {
                updateState(c);
                if (c->copyFlash && GetTickCount64() >= c->copyFlashUntil) {
                    c->copyFlash = false;
                    SetWindowTextW(c->hBtnCopy, L"Копировать URL");
                    InvalidateRect(c->hBtnCopy, nullptr, FALSE);
                }
            }
            return 0;
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND ctl = (HWND)lp;
            if (c && ctl == c->hEdit) {
                SetTextColor(dc, RGB(15, 23, 42));
                SetBkColor(dc, RGB(255, 255, 255));
                return (LRESULT)GetStockObject(WHITE_BRUSH);
            }
            break;
        }
        case WM_COMMAND: {
            if (!c || HIWORD(wp) != BN_CLICKED) break;
            HWND ctl = (HWND)lp;
            if (ctl == c->hBtnCopy) {
                if (!c->vm.url.empty()) {
                    copyToClipboard(hwnd, c->vm.url);
                    c->copyFlash = true;
                    c->copyFlashUntil = GetTickCount64() + 1600;
                    SetWindowTextW(c->hBtnCopy, L"Скопировано ✓");
                    InvalidateRect(c->hBtnCopy, nullptr, FALSE);
                }
            } else if (ctl == c->hBtnOpen) {
                if (!c->vm.helperUrl.empty()) {
                    std::wstring w = toWide(c->vm.helperUrl);
                    ShellExecuteW(hwnd, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            } else if (ctl == c->hBtnRetry) {
                c->verifyHealthUrl.clear();
                c->st->verifier.clear();
                c->vm = ViewModel();
                c->copyFlash = false;
                SetWindowTextW(c->hBtnCopy, L"Копировать URL");
                InvalidateRect(c->hBtnCopy, nullptr, FALSE);
                startTunnel(c);
                updateState(c);
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int runConnectGui(const ConnectOptions& o) {
    SetProcessDPIAware();
    McpRenderPolicy pol;
    pol.enabled = true;
    mcpSetRenderPolicy(pol);

    GuiState st;
    st.opt = o;
    HttpMcpConfig hc;
    hc.rootDir = o.root;
    hc.token = o.token;
    hc.port = o.port;
    hc.portTries = 24;
    std::string err;
    if (!st.server.start(hc, err)) {
        std::wstring msg = L"Не удалось запустить локальный HTTP-сервер:\n" + toWide(err);
        MessageBoxW(nullptr, msg.c_str(), L"SceneForge Connect", MB_ICONERROR | MB_OK);
        return 1;
    }

    GuiCtx ctx;
    ctx.st = &st;
    HDC screen = GetDC(nullptr);
    int realDpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(nullptr, screen);
    if (realDpi <= 0) realDpi = 96;
    // Logical layout 940 x 628. Shrink the effective scale if the whole window would not fit
    // into the work area (e.g. 1366x768 laptops at 125%), so nothing is ever cut off.
    RECT work{0, 0, 1920, 1040};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int workW = std::max(320, (int)(work.right - work.left)), workH = std::max(240, (int)(work.bottom - work.top));
    int maxByW = (int)((long long)96 * (workW - 4) / 945);
    int maxByH = (int)((long long)96 * (workH - 4) / 668);
    int dpi = std::max(72, std::min(realDpi, std::min(maxByW, maxByH)));
    ctx.lay.dpi = dpi;
    Layout& L = ctx.lay;

    const int W = 940, H = 628, M = 20;
    L.clientW = L.L(W);
    L.clientH = L.L(H);
    L.statusCard = {L.L(M), L.L(70), L.L(W - 2 * M), L.L(66)};
    L.urlCard = {L.L(M), L.L(144), L.L(W - 2 * M), L.L(72)};
    L.edit = {L.urlCard.x + L.L(14), L.urlCard.y + L.L(30), L.urlCard.w - L.L(28), L.L(32)};
    L.btnCopy = {L.L(M), L.L(224), L.L(150), L.L(32)};
    L.btnOpen = {L.L(M + 158), L.L(224), L.L(190), L.L(32)};
    L.btnRetry = {L.L(M + 356), L.L(224), L.L(200), L.L(32)};
    L.qrCard = {L.L(M), L.L(266), L.L(254), L.L(252)};
    L.stepsCard = {L.L(286), L.L(266), L.L(W - 286 - M), L.L(252)};
    L.warnCard = {L.L(M), L.L(526), L.L(W - 2 * M), L.L(64)};
    L.statsLine = {L.L(M), L.L(597), L.L(W - 2 * M), L.L(18)};

    ctx.fTitle = makeFont(190, true, L"Segoe UI", dpi);
    ctx.fSub = makeFont(90, false, L"Segoe UI", dpi);
    ctx.fStatus = makeFont(135, true, L"Segoe UI", dpi);
    ctx.fH2 = makeFont(105, true, L"Segoe UI", dpi);
    ctx.fBody = makeFont(95, false, L"Segoe UI", dpi);
    ctx.fSmall = makeFont(85, false, L"Segoe UI", dpi);
    ctx.fTiny = makeFont(80, false, L"Segoe UI", dpi);
    ctx.fMono = makeFont(110, false, L"Consolas", dpi);
    ctx.fBtn = makeFont(95, false, L"Segoe UI", dpi);
    ctx.fBtnBold = makeFont(95, true, L"Segoe UI", dpi);
    ctx.fNum = makeFont(95, true, L"Segoe UI", dpi);

    WNDCLASSEXW wc;
    std::memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"SceneForgeConnectWindow";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    DWORD exStyle = 0;
    RECT wr{0, 0, L.clientW, L.clientH};
    AdjustWindowRectEx(&wr, style, FALSE, exStyle);
    const int winW = wr.right - wr.left, winH = wr.bottom - wr.top;
    const int winX = work.left + std::max(0, (workW - winW) / 2);
    const int winY = work.top + std::max(0, (workH - winH) / 2);
    HWND hwnd = CreateWindowExW(exStyle, L"SceneForgeConnectWindow", L"SceneForge Connect — MCP для Claude", style,
                                winX, winY, winW, winH, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        st.server.stop();
        return 1;
    }
    ctx.hwnd = hwnd;
    g_ctx = &ctx;

    auto makeBtn = [&](const wchar_t* text, RectI r, int id, bool primary) -> HWND {
        HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, r.x, r.y, r.w, r.h, hwnd,
                                 (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)(primary ? ctx.fBtnBold : ctx.fBtn), TRUE);
        return b;
    };
    ctx.hBtnCopy = makeBtn(L"Копировать URL", L.btnCopy, 1001, true);
    ctx.hBtnOpen = makeBtn(L"Открыть тест-страницу", L.btnOpen, 1002, false);
    ctx.hBtnRetry = makeBtn(L"Перезапустить туннель", L.btnRetry, 1003, false);
    ctx.hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL,
                                L.edit.x, L.edit.y, L.edit.w, L.edit.h, hwnd, (HMENU)1004, wc.hInstance, nullptr);
    SendMessageW(ctx.hEdit, WM_SETFONT, (WPARAM)ctx.fMono, TRUE);
    SendMessageW(ctx.hEdit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(L.L(8), L.L(8)));
    // vertical centering for single-line edit: approximate with EM_SETRECTNP is multiline-only, so pad via font choice (ok).

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetTimer(hwnd, 1, 250, nullptr);

    updateState(&ctx);
    startTunnel(&ctx);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    g_ctx = nullptr;
    st.verifier.stop();
    st.tunnel.stop();
    st.server.stop();

    auto delFont = [](HFONT& f) { if (f) { DeleteObject(f); f = nullptr; } };
    delFont(ctx.fTitle); delFont(ctx.fSub); delFont(ctx.fStatus); delFont(ctx.fH2); delFont(ctx.fBody);
    delFont(ctx.fSmall); delFont(ctx.fTiny); delFont(ctx.fMono); delFont(ctx.fBtn); delFont(ctx.fBtnBold); delFont(ctx.fNum);
    UnregisterClassW(L"SceneForgeConnectWindow", wc.hInstance);
    return 0;
}

}  // namespace sf
