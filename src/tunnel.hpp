// SceneForge — public tunnel manager for sceneforge-connect.exe.
// Providers: Cloudflare quick tunnel (cloudflared) and localhost.run (OpenSSH reverse tunnel).
// Both are child processes with pipes; no console windows; killed cleanly on stop.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace sf {

struct TunnelConfig {
    int localPort = 0;
    std::string provider = "auto";  // auto | cloudflared | ssh | none
    std::string cloudflaredPath;    // explicit path or "" = auto-detect
    std::string sshPath;            // explicit path or "" = auto-detect
};

struct TunnelStatus {
    std::string phase = "stopped";  // stopped | disabled | starting | connecting | active | error
    std::string provider;           // cloudflared | ssh
    std::string publicUrl;          // https://host (no trailing slash)
    std::string error;              // diagnostics when phase == error
    std::string detail;             // human-readable detail line
};

// Tool discovery (returns UTF-8 path or "" when not found).
std::string findCloudflared(const std::string& explicitPath, const std::string& exeDir);
std::string findSsh(const std::string& explicitPath);

// Extract a public tunnel URL from a log line (known provider domains only).
std::string extractTunnelUrl(const std::string& line);

class TunnelManager {
public:
    TunnelManager();
    ~TunnelManager();
    TunnelManager(const TunnelManager&) = delete;
    TunnelManager& operator=(const TunnelManager&) = delete;

    // Starts the tunnel in a background thread (non-blocking). Replaces any previous tunnel.
    void start(const TunnelConfig& cfg);
    // Signals stop and waits for the background thread and child processes to finish.
    void stop();
    TunnelStatus status() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace sf
