// SceneForge Connect — console mode (--console): prints URLs and waits for stdin EOF.
#include "connect.hpp"
#include "http_mcp.hpp"
#include "mcp.hpp"
#include "tunnel.hpp"
#include "version.hpp"

#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

namespace sf {

int runConnectConsole(const ConnectOptions& o) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    McpRenderPolicy pol;
    pol.enabled = true;
    mcpSetRenderPolicy(pol);

    HttpMcpConfig hc;
    hc.rootDir = o.root;
    hc.token = o.token;
    hc.port = o.port;
    hc.portTries = 24;
    HttpMcpServer server;
    std::string err;
    if (!server.start(hc, err)) {
        std::fprintf(stderr, "sceneforge-connect: cannot start HTTP server: %s\n", err.c_str());
        return 1;
    }

    std::printf("SceneForge Connect " SF_VERSION "\n");
    std::printf("PORT=%d\n", server.port());
    std::printf("LOCAL_MCP_URL=%s\n", server.localMcpUrl().c_str());
    std::printf("LOCAL_HELPER_URL=%s\n", server.localHelperUrl().c_str());
    std::printf("ROOT=%s\n", o.root.c_str());
    std::fflush(stdout);

    TunnelManager tm;
    if (o.provider != "none") {
        TunnelConfig tc;
        tc.localPort = server.port();
        tc.provider = o.provider;
        tc.cloudflaredPath = o.cloudflaredPath;
        tc.sshPath = o.sshPath;
        tm.start(tc);
        for (;;) {
            TunnelStatus st = tm.status();
            if (st.phase == "active") {
                server.setPublicUrl(st.publicUrl);
                std::printf("TUNNEL=%s\n", st.provider.c_str());
                std::printf("PUBLIC_URL=%s\n", st.publicUrl.c_str());
                std::printf("MCP_URL=%s\n", server.publicMcpUrl().c_str());
                std::printf("HELPER_URL=%s\n", server.publicHelperUrl().c_str());
                std::printf("READY\n");
                std::fflush(stdout);
                break;
            }
            if (st.phase == "error" || st.phase == "disabled" || st.phase == "stopped") {
                std::printf("TUNNEL=error\n");
                std::printf("TUNNEL_ERROR=%s\n", st.error.c_str());
                std::fflush(stdout);
                tm.stop();
                server.stop();
                return 2;
            }
#ifdef _WIN32
            Sleep(100);
#endif
        }
    } else {
        std::printf("TUNNEL=none\n");
        std::printf("MCP_URL=%s\n", server.localMcpUrl().c_str());
        std::printf("HELPER_URL=%s\n", server.localHelperUrl().c_str());
        std::printf("READY\n");
        std::fflush(stdout);
    }

    // Serve until stdin closes (EOF) -> clean shutdown, exit code 0.
#ifdef _WIN32
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    char buf[1024];
    for (;;) {
        DWORD n = 0;
        if (hIn == nullptr || hIn == INVALID_HANDLE_VALUE) break;
        if (!ReadFile(hIn, buf, sizeof(buf), &n, nullptr) || n == 0) break;
    }
#else
    char buf[256];
    while (std::fread(buf, 1, sizeof(buf), stdin) > 0) {}
#endif
    tm.stop();
    server.stop();
    return 0;
}

}  // namespace sf
