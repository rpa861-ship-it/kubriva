// SceneForge Connect — shared options for console and GUI modes.
#pragma once
#include <string>

namespace sf {

struct ConnectOptions {
    int port = 18765;
    std::string root;
    std::string token;
    std::string provider = "auto";  // auto | cloudflared | ssh | none
    std::string cloudflaredPath;
    std::string sshPath;
    bool console = false;
};

int runConnectConsole(const ConnectOptions& o);
int runConnectGui(const ConnectOptions& o);

}  // namespace sf
