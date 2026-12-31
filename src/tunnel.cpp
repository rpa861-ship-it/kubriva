// SceneForge — public tunnel manager (cloudflared quick tunnel / localhost.run over OpenSSH).
#include "tunnel.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <vector>

namespace sf {
namespace {

using Clock = std::chrono::steady_clock;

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

bool fileExistsW(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string searchPathW(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = SearchPathW(nullptr, name, nullptr, (DWORD)(sizeof(buf) / sizeof(buf[0])), buf, nullptr);
    if (n == 0 || n >= (DWORD)(sizeof(buf) / sizeof(buf[0]))) return std::string();
    return fromWide(std::wstring(buf, n));
}

std::string envVar(const wchar_t* name) {
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return std::string();
    std::wstring w((size_t)n, L'\0');
    DWORD m = GetEnvironmentVariableW(name, &w[0], n);
    if (m == 0 || m >= n) return std::string();
    w.resize(m);
    return fromWide(w);
}

std::string toLower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string quoteArg(const std::string& a) {
    if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos) return a;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char ch : a) {
        if (ch == '\\') {
            backslashes++;
        } else if (ch == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out += '"';
            backslashes = 0;
        } else {
            out.append(backslashes, '\\');
            backslashes = 0;
            out += ch;
        }
    }
    out.append(backslashes * 2, '\\');
    out += '"';
    return out;
}

std::string extractUrlWithSuffix(const std::string& line, const std::vector<std::string>& suffixes) {
    size_t search = 0;
    while (true) {
        size_t p = line.find("https://", search);
        if (p == std::string::npos) return std::string();
        size_t h = p + 8;
        size_t e = h;
        while (e < line.size()) {
            char c = line[e];
            bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
            if (!ok) break;
            e++;
        }
        std::string host = toLower(line.substr(h, e - h));
        while (!host.empty() && (host.back() == '.' || host.back() == '-')) host.pop_back();
        for (const std::string& suf : suffixes) {
            if (host.size() > suf.size() && host.compare(host.size() - suf.size(), suf.size(), suf) == 0) {
                return "https://" + host;
            }
        }
        search = p + 8;
    }
}

// ---------------------------------------------------------------- child process

struct Child {
    HANDLE hProcess = nullptr;
    HANDLE hJob = nullptr;
    HANDLE hOutRead = nullptr;
    HANDLE hInWrite = nullptr;
    std::thread reader;
};

bool spawnChild(const std::string& exe, const std::string& args, bool keepStdinOpen, Child& c, std::string& err,
                std::function<void(const std::string&)> onLine) {
    SECURITY_ATTRIBUTES sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0)) {
        err = "CreatePipe failed (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE inRead = nullptr, inWrite = nullptr;
    if (keepStdinOpen) {
        if (!CreatePipe(&inRead, &inWrite, &sa, 0)) {
            CloseHandle(outRead);
            CloseHandle(outWrite);
            err = "CreatePipe(stdin) failed (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    } else {
        inRead = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (inRead == INVALID_HANDLE_VALUE) {
            CloseHandle(outRead);
            CloseHandle(outWrite);
            err = "cannot open NUL for stdin";
            return false;
        }
    }

    STARTUPINFOW si;
    std::memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = outWrite;
    si.hStdError = outWrite;
    si.hStdInput = inRead;

    std::wstring wcmd = toWide(quoteArg(exe) + " " + args);
    std::vector<wchar_t> cmdBuf(wcmd.begin(), wcmd.end());
    cmdBuf.push_back(L'\0');

    PROCESS_INFORMATION pi;
    std::memset(&pi, 0, sizeof(pi));
    BOOL ok = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi);
    DWORD createErr = GetLastError();
    CloseHandle(outWrite);
    CloseHandle(inRead);
    if (!ok) {
        CloseHandle(outRead);
        if (inWrite) CloseHandle(inWrite);
        err = "cannot start '" + exe + "' (CreateProcess error " + std::to_string(createErr) + ")";
        return false;
    }

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli;
        std::memset(&jeli, 0, sizeof(jeli));
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        AssignProcessToJobObject(job, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    c.hProcess = pi.hProcess;
    c.hJob = job;
    c.hOutRead = outRead;
    c.hInWrite = inWrite;
    HANDLE hOut = outRead;
    c.reader = std::thread([hOut, onLine]() {
        std::string pending;
        char buf[4096];
        for (;;) {
            DWORD n = 0;
            BOOL r = ReadFile(hOut, buf, sizeof(buf), &n, nullptr);
            if (!r || n == 0) break;
            pending.append(buf, (size_t)n);
            size_t start = 0, nl;
            while ((nl = pending.find('\n', start)) != std::string::npos) {
                std::string line = pending.substr(start, nl - start);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) onLine(line);
                start = nl + 1;
            }
            if (start > 0) pending.erase(0, start);
            if (pending.size() > 65536) pending.clear();
        }
        if (!pending.empty()) onLine(trim(pending));
    });
    return true;
}

void killChild(Child& c) {
    if (c.hJob) TerminateJobObject(c.hJob, 1);
    else if (c.hProcess) TerminateProcess(c.hProcess, 1);
    if (c.hProcess) WaitForSingleObject(c.hProcess, 4000);
    if (c.reader.joinable()) c.reader.join();
    if (c.hProcess) { CloseHandle(c.hProcess); c.hProcess = nullptr; }
    if (c.hJob) { CloseHandle(c.hJob); c.hJob = nullptr; }
    if (c.hOutRead) { CloseHandle(c.hOutRead); c.hOutRead = nullptr; }
    if (c.hInWrite) { CloseHandle(c.hInWrite); c.hInWrite = nullptr; }
}

bool childExited(const Child& c, DWORD* code = nullptr) {
    if (!c.hProcess) return true;
    if (WaitForSingleObject(c.hProcess, 0) != WAIT_OBJECT_0) return false;
    if (code) GetExitCodeProcess(c.hProcess, code);
    return true;
}

struct AttemptState {
    std::mutex mu;
    std::string url;
    bool connected = false;
    std::string fatalReason;
    std::vector<std::string> errLines;
    void addErr(const std::string& line) {
        if (errLines.size() >= 10) errLines.erase(errLines.begin());
        errLines.push_back(line.size() > 300 ? line.substr(0, 300) : line);
    }
    std::string errTail() {
        std::string out;
        for (const std::string& e : errLines) {
            if (!out.empty()) out += " | ";
            out += e;
        }
        if (out.size() > 600) out = out.substr(0, 600) + "...";
        return out;
    }
};

}  // namespace

std::string findCloudflared(const std::string& explicitPath, const std::string& exeDir) {
    if (!explicitPath.empty()) return fileExistsW(toWide(explicitPath)) ? explicitPath : std::string();
    std::string env = envVar(L"SCENEFORGE_CLOUDFLARED");
    if (!env.empty() && fileExistsW(toWide(env))) return env;
    if (!exeDir.empty()) {
        const std::wstring dir = toWide(exeDir);
        const std::wstring cands[] = {dir + L"\\cloudflared.exe", dir + L"\\..\\cloudflared.exe", dir + L"\\tools\\cloudflared.exe"};
        for (const std::wstring& p : cands) if (fileExistsW(p)) return fromWide(p);
    }
    const wchar_t* fixed[] = {L"D:\\AI\\tools\\cloudflared\\cloudflared.exe", L"D:\\AI\\tools\\cloudflared\\cloudflared.exe"};
    if (fileExistsW(fixed[0])) return fromWide(fixed[0]);
    return searchPathW(L"cloudflared.exe");
}

std::string findSsh(const std::string& explicitPath) {
    if (!explicitPath.empty()) return fileExistsW(toWide(explicitPath)) ? explicitPath : std::string();
    std::string env = envVar(L"SCENEFORGE_SSH");
    if (!env.empty() && fileExistsW(toWide(env))) return env;
    wchar_t winDir[MAX_PATH];
    if (GetWindowsDirectoryW(winDir, MAX_PATH) > 0) {
        std::wstring p = std::wstring(winDir) + L"\\System32\\OpenSSH\\ssh.exe";
        if (fileExistsW(p)) return fromWide(p);
    }
    return searchPathW(L"ssh.exe");
}

std::string extractTunnelUrl(const std::string& line) {
    return extractUrlWithSuffix(line, {".trycloudflare.com", ".lhr.life", ".lhr.rocks", ".localhost.run"});
}

// ---------------------------------------------------------------- manager

struct TunnelManager::Impl {
    TunnelConfig cfg;
    std::atomic<bool> stopFlag{false};
    std::thread thread;
    mutable std::mutex statusMu;
    TunnelStatus st;

    void setStatus(const std::string& phase, const std::string& provider, const std::string& url, const std::string& error, const std::string& detail) {
        std::lock_guard<std::mutex> lk(statusMu);
        st.phase = phase;
        st.provider = provider;
        st.publicUrl = url;
        st.error = error;
        st.detail = detail;
    }

    // kind: 0 = failed, 1 = aborted by stop, 2 = was active and dropped
    struct AttemptResult {
        int kind = 0;
        std::string provider;
        std::string url;
        std::string error;
    };

    AttemptResult attempt(const std::string& provider, const std::string& exePath);
    void run();
    static void sleepInterruptible(const std::atomic<bool>& flag, int ms) {
        int waited = 0;
        while (waited < ms && !flag.load()) { Sleep(50); waited += 50; }
    }
};

TunnelManager::Impl::AttemptResult TunnelManager::Impl::attempt(const std::string& provider, const std::string& exePath) {
    AttemptResult res;
    res.provider = provider;
    if (exePath.empty()) {
        res.error = provider == "cloudflared" ? "cloudflared не найден (укажите --cloudflared <путь>)" : "ssh.exe не найден (укажите --ssh <путь>)";
        return res;
    }

    AttemptState state;
    const bool isSsh = (provider == "ssh");
    std::string args;
    if (isSsh) {
        args = "-T -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL "
               "-o ServerAliveInterval=30 -o ServerAliveCountMax=3 -o ExitOnForwardFailure=yes "
               "-o LogLevel=ERROR -o ConnectTimeout=15 -R 80:127.0.0.1:" + std::to_string(cfg.localPort) + " nokey@localhost.run";
    } else {
        args = "tunnel --url http://127.0.0.1:" + std::to_string(cfg.localPort) +
               " --no-autoupdate --protocol http2 --edge-ip-version 4";
    }

    auto onLine = [&](const std::string& raw) {
        std::string line = raw;
        // strip ANSI escapes
        std::string clean;
        clean.reserve(line.size());
        for (size_t i = 0; i < line.size(); i++) {
            if (line[i] == '\x1b' && i + 1 < line.size() && line[i + 1] == '[') {
                i += 2;
                while (i < line.size() && !((line[i] >= 'A' && line[i] <= 'Z') || (line[i] >= 'a' && line[i] <= 'z'))) i++;
                continue;
            }
            clean += line[i];
        }
        line = clean;
        std::string low = toLower(line);
        std::lock_guard<std::mutex> lk(state.mu);
        if (isSsh) {
            std::string u = extractUrlWithSuffix(line, {".lhr.life", ".lhr.rocks", ".localhost.run"});
            if (!u.empty()) {
                if (state.url.empty()) state.url = u;
                state.connected = true;
                return;
            }
            bool fatal = low.find("permission denied") != std::string::npos || low.find("connection refused") != std::string::npos ||
                         low.find("connection timed out") != std::string::npos || low.find("could not resolve hostname") != std::string::npos ||
                         low.find("remote port forwarding failed") != std::string::npos || low.find("operation timed out") != std::string::npos ||
                         low.find("network is unreachable") != std::string::npos || low.find("no route to host") != std::string::npos ||
                         low.find("kex_exchange_identification") != std::string::npos || low.find("banner exchange") != std::string::npos ||
                         low.find("connection closed by") != std::string::npos || low.find("connection reset") != std::string::npos;
            if (!state.connected) {
                if (line.find("http://") == std::string::npos && line.find("https://") == std::string::npos) {
                    if (low.find("error") != std::string::npos || low.find("denied") != std::string::npos || low.find("failed") != std::string::npos ||
                        low.find("refused") != std::string::npos || low.find("timed out") != std::string::npos || low.find("unavailable") != std::string::npos) {
                        state.addErr(trim(line));
                    }
                }
            }
            if (fatal && state.fatalReason.empty()) state.fatalReason = "SSH-соединение с localhost.run отклонено: " + trim(line);
        } else {
            std::string u = extractUrlWithSuffix(line, {".trycloudflare.com"});
            if (!u.empty() && state.url.empty()) state.url = u;
            if (low.find("registered tunnel connection") != std::string::npos) {
                state.connected = true;
                return;
            }
            bool keep = low.find("edge discovery") != std::string::npos || low.find("failed to request quick tunnel") != std::string::npos ||
                        low.find("failed to parse quick tunnel") != std::string::npos || low.find("error unmarshaling") != std::string::npos ||
                        low.find("failed to create quick tunnel") != std::string::npos || low.find("no such host") != std::string::npos ||
                        low.find("i/o timeout") != std::string::npos || low.find("connection refused") != std::string::npos ||
                        low.find("network is unreachable") != std::string::npos || low.find("failed to fetch features") != std::string::npos;
            if (keep) {
                std::string t = trim(line);
                if (state.errLines.empty() || state.errLines.back() != t) state.addErr(t);
            }
            if (!state.connected) {
                bool fatal = low.find("edge discovery: error") != std::string::npos || low.find("failed to request quick tunnel") != std::string::npos ||
                             low.find("failed to parse quick tunnel") != std::string::npos || low.find("error unmarshaling quicktunnel") != std::string::npos ||
                             low.find("failed to create quick tunnel") != std::string::npos || low.find("tcp connectivity") != std::string::npos ||
                             low.find("quic connectivity") != std::string::npos || low.find("cannot reach") != std::string::npos ||
                             low.find("error: allow outbound") != std::string::npos;
                if (fatal && state.fatalReason.empty()) {
                    state.fatalReason = "cloudflared не смог подключиться к Cloudflare edge (DNS/сеть/брандмауэр)";
                }
            }
        }
    };

    setStatus("starting", provider, "", "", isSsh ? "Запуск SSH-туннеля localhost.run..." : "Запуск cloudflared quick tunnel...");
    Child child;
    std::string spawnErr;
    if (!spawnChild(exePath, args, isSsh, child, spawnErr, onLine)) {
        res.error = provider + ": " + spawnErr;
        return res;
    }

    const auto startT = Clock::now();
    const int kUrlTimeoutSec = 25;
    const int kRegisterTimeoutSec = 15;
    bool urlAnnounced = false;
    auto urlDeadline = startT + std::chrono::seconds(kUrlTimeoutSec);

    for (;;) {
        if (stopFlag.load()) {
            killChild(child);
            res.kind = 1;
            res.error = "stopped";
            return res;
        }
        bool justGotUrl = false;
        bool connected = false, exited = false, timedOut = false;
        std::string fatalReason, detail, urlNow;
        DWORD exitCode = 0;
        {
            std::lock_guard<std::mutex> lk(state.mu);
            if (!state.url.empty() && !urlAnnounced) {
                urlAnnounced = true;
                justGotUrl = true;
                auto ext = Clock::now() + std::chrono::seconds(kRegisterTimeoutSec);
                if (ext > urlDeadline) urlDeadline = ext;
            }
            connected = state.connected;
            urlNow = state.url;
            fatalReason = state.fatalReason;
            detail = state.errTail();
            if (!connected && fatalReason.empty()) {
                DWORD code = 0;
                if (childExited(child, &code)) {
                    exited = true;
                    exitCode = code;
                } else if (Clock::now() > urlDeadline) {
                    timedOut = true;
                }
            }
        }
        if (connected) {
            res.kind = 2;  // becomes active below
            res.url = urlNow;
            break;
        }
        if (justGotUrl && !isSsh) {
            setStatus("connecting", provider, urlNow, "", "URL получен, ожидание регистрации соединения с Cloudflare...");
        }
        if (!fatalReason.empty()) {
            killChild(child);
            res.error = provider + ": " + fatalReason + (detail.empty() ? "" : " [" + detail + "]");
            return res;
        }
        if (exited) {
            killChild(child);
            res.error = provider + ": процесс завершился (код " + std::to_string((long long)exitCode) + ")" + (detail.empty() ? "" : " [" + detail + "]");
            return res;
        }
        if (timedOut) {
            bool haveUrl = !urlNow.empty();
            killChild(child);
            res.error = provider + (haveUrl ? ": соединение не зарегистрировано за " + std::to_string(kRegisterTimeoutSec) + " с"
                                            : ": публичный URL не получен за " + std::to_string(kUrlTimeoutSec) + " с") +
                        (detail.empty() ? "" : " [" + detail + "]");
            return res;
        }
        Sleep(50);
    }

    // Active: wait until the tunnel drops or stop is requested.
    setStatus("active", provider, res.url, "", isSsh ? "localhost.run (SSH-туннель)" : "Cloudflare quick tunnel (HTTPS)");
    while (!stopFlag.load()) {
        if (childExited(child)) break;
        Sleep(100);
    }
    DWORD code = 0;
    childExited(child, &code);
    bool wasStop = stopFlag.load();
    std::string detail;
    {
        std::lock_guard<std::mutex> lk(state.mu);
        detail = state.errTail();
    }
    killChild(child);
    if (wasStop) {
        res.kind = 1;
        res.error = "stopped";
        return res;
    }
    res.kind = 2;
    res.error = provider + ": туннель неожиданно закрылся (код " + std::to_string((long long)code) + ")" + (detail.empty() ? "" : " [" + detail + "]");
    return res;
}

void TunnelManager::Impl::run() {
    if (cfg.provider == "none") {
        setStatus("disabled", "", "", "", "Локальный режим: публичный туннель не используется");
        return;
    }
    struct Prov {
        std::string name;
        std::string exe;
    };
    std::vector<Prov> provs;
    std::string missing;
    auto addProv = [&](const std::string& name) {
        if (name == "cloudflared") {
            std::string exe = findCloudflared(cfg.cloudflaredPath, "");
            if (exe.empty()) missing += "cloudflared не найден; ";
            else provs.push_back({name, exe});
        } else if (name == "ssh") {
            std::string exe = findSsh(cfg.sshPath);
            if (exe.empty()) missing += "ssh.exe не найден (OpenSSH); ";
            else provs.push_back({name, exe});
        }
    };
    if (cfg.provider == "auto") {
        // localhost.run over OpenSSH starts in a few seconds and needs no extra downloads;
        // cloudflared is the fallback (and the explicit choice with --tunnel cloudflared).
        addProv("ssh");
        addProv("cloudflared");
    } else if (cfg.provider == "cloudflared" || cfg.provider == "ssh") {
        addProv(cfg.provider);
    } else {
        setStatus("error", "", "", "неизвестный провайдер туннеля '" + cfg.provider + "' (ожидается: auto, cloudflared, ssh, none)", "");
        return;
    }
    if (provs.empty()) {
        setStatus("error", "", "", "Не удалось найти инструмент для туннеля: " + missing +
                  "Установите cloudflared (D:\\AI\\tools\\cloudflared\\cloudflared.exe) или включите OpenSSH. "
                  "Можно также запустить с --no-tunnel и пробросить порт самостоятельно.", "");
        return;
    }

    for (;;) {
        if (stopFlag.load()) {
            setStatus("stopped", "", "", "", "Остановлено");
            return;
        }
        std::string passErrors;
        bool anyDropped = false;
        for (const Prov& p : provs) {
            if (stopFlag.load()) {
                setStatus("stopped", "", "", "", "Остановлено");
                return;
            }
            AttemptResult r = attempt(p.name, p.exe);
            if (r.kind == 1) {
                setStatus("stopped", "", "", "", "Остановлено");
                return;
            }
            if (r.kind == 2) {
                anyDropped = true;
                passErrors = r.error;
                break;  // was active, now dropped -> reconnect pass
            }
            passErrors += (passErrors.empty() ? "" : " | ") + r.error;
        }
        if (anyDropped) {
            setStatus("connecting", "", "", "", "Туннель переподключается... " + passErrors);
            sleepInterruptible(stopFlag, 1500);
            continue;
        }
        setStatus("error", "", "", "Не удалось поднять публичный туннель. " + passErrors +
                  " Проверьте доступ в интернет / DNS / брандмауэр. Можно запустить с --no-tunnel (локальный URL) "
                  "или указать свой туннель: --cloudflared <путь> / --ssh <путь>.", "");
        return;
    }
}

TunnelManager::TunnelManager() : impl_(new Impl()) {}
TunnelManager::~TunnelManager() {
    stop();
    delete impl_;
    impl_ = nullptr;
}

void TunnelManager::start(const TunnelConfig& cfg) {
    stop();
    impl_->cfg = cfg;
    impl_->stopFlag.store(false);
    {
        std::lock_guard<std::mutex> lk(impl_->statusMu);
        impl_->st = TunnelStatus();
        impl_->st.phase = "starting";
        impl_->st.detail = "Подготовка туннеля...";
    }
    impl_->thread = std::thread(&Impl::run, impl_);
}

void TunnelManager::stop() {
    if (!impl_) return;
    impl_->stopFlag.store(true);
    if (impl_->thread.joinable()) impl_->thread.join();
}

TunnelStatus TunnelManager::status() const {
    if (!impl_) return TunnelStatus();
    std::lock_guard<std::mutex> lk(impl_->statusMu);
    return impl_->st;
}

}  // namespace sf
