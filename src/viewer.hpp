#pragma once
#include "scene.hpp"
#include <string>

namespace sf {

// Startup options for the GUI application (sceneforge-gui.exe).
struct GuiOptions {
    std::string scenePath;           // scene file to open at startup (empty = look for an example / built-in)
    std::string clip;                // start with this clip (empty = timeline / autoplay)
    double time = 0.0;               // startup time (used when timeSet != 0)
    int timeSet = 0;
    bool pause = false;              // start paused
    bool mcp = false;                // serve MCP (JSON-RPC over stdio) while the window stays open
    std::string root;                // MCP root folder (default: current directory)
    int width = 1180, height = 800;  // initial client size
    std::string shotPath;            // if set: render a frame, save PNG, exit (automation)
    int shotFrames = 4;              // frames drawn before the automated screenshot
    const Scene* presetScene = nullptr;  // open this scene instead of a file (used by `sceneforge view`)
    bool noDialogs = false;          // never show modal message boxes (automation)
    // AI works tabs (one .sfwork.json file per work in the selected works folder)
    std::string worksDir;            // --works <dir>: override the works folder (not saved to settings)
    std::string settingsPath;        // --settings <file>: settings file with "worksDir" (default next to exe)
    std::string openWork;            // --open-work <id|title|file>: open this saved work at startup
    bool noWorks = false;            // --no-works: start in view-only mode (tabs disabled) without dialogs
    std::string windowShotPath;      // --shot-window <out.png>: capture the whole client area (with works tabs) and exit
};

// GUI application (Win32 + OpenGL 3.3): orbit camera, animation playback, menus, live MCP control.
// Returns process exit code.
int runGui(const GuiOptions& opts);

// Interactive OpenGL 3.3 viewer (Windows). Equivalent to runGui with a preset scene.
int runViewer(const Scene& scene);

}  // namespace sf
