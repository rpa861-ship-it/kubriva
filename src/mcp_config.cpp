// Kubriva — MCP config JSON builders and the universal "kubriva-mcp.json" config.
#include "mcp_config.hpp"
#include "json.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace sf {
namespace {

bool readTextUtf8(const std::string& path, std::string& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamoff sz = f.tellg();
    if (sz < 0) return false;
    out.resize((size_t)sz);
    f.seekg(0, std::ios::beg);
    if (sz > 0 && !f.read(&out[0], (std::streamsize)sz)) return false;
    return true;
}

bool writeTextUtf8(const std::string& path, const std::string& data) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), (std::streamsize)data.size());
    return (bool)f;
}

std::string absolutePath(const std::string& p) {
    std::error_code ec;
    fs::path fp = fs::u8path(p);
    if (fp.is_absolute()) return fp.lexically_normal().u8string();
    fs::path a = fs::absolute(fp, ec);
    return ec ? fp.u8string() : a.lexically_normal().u8string();
}

bool ensureUsableDir(const std::string& dir, std::string& err) {
    if (dir.empty()) { err = "empty directory path"; return false; }
    std::error_code ec;
    fs::path p = fs::u8path(dir);
    if (!fs::exists(p, ec)) {
        fs::create_directories(p, ec);
        if (ec) { err = "cannot create directory '" + dir + "': " + ec.message(); return false; }
    }
    if (!fs::is_directory(p, ec)) { err = "not a directory: " + dir; return false; }
    fs::path probe = p / fs::u8path(".sfwrite_probe.tmp");
    {
        std::ofstream f(probe, std::ios::binary | std::ios::trunc);
        if (!f) { err = "directory is not writable: " + dir; return false; }
        f.put('x');
        if (!f) { err = "directory is not writable: " + dir; return false; }
    }
    fs::remove(probe, ec);
    return true;
}

std::string lowerAscii(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool endsWithNoCase(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    return lowerAscii(s.substr(s.size() - suffix.size())) == lowerAscii(suffix);
}

}  // namespace

std::string mcpConfigFileName() { return "kubriva-mcp.json"; }

std::string mcpConfigAltFileName(int i) {
    return i == 0 ? std::string("kubriva-mcp.json") : ("kubriva-mcp-" + std::to_string(i) + ".json");
}

bool mcpIsUniversalConfigFile(const std::string& file) {
    if (file.empty()) return false;
    std::string text;
    if (!readTextUtf8(file, text)) return false;
    if (text.size() > 256 * 1024) return false;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text.erase(0, 3);
    Json j;
    JsonError je;
    if (!parseJson(text, j, je) || !j.isObject()) return false;
    const Json* f = j.get("format");
    // Also recognize configs generated before the rename ("sceneforge.mcp").
    return f && f->isString() && (f->str == "kubriva.mcp" || f->str == "sceneforge.mcp");
}

std::string mcpFindUniversalConfig(const std::string& dir) {
    if (dir.empty()) return std::string();
    fs::path dp = fs::u8path(dir);
    std::error_code ec;
    for (int i = 0; i < 100; i++) {
        fs::path cand = dp / fs::u8path(mcpConfigAltFileName(i));
        if (fs::exists(cand, ec) && fs::is_regular_file(cand, ec) && mcpIsUniversalConfigFile(cand.u8string())) return cand.u8string();
    }
    return std::string();
}

std::string mcpServersConfigJson(const std::string& root, const std::string& worksDir, const std::string& mcpExe) {
    Json args = Json::array();
    args.push("--root"); args.push(root); args.push("--works"); args.push(worksDir);
    Json srv = Json::object();
    srv.set("command", mcpExe);
    srv.set("args", args);
    srv.set("cwd", root);
    srv.set("timeout", 120);
    Json servers = Json::object();
    servers.set("kubriva", srv);
    Json j = Json::object();
    j.set("mcpServers", servers);
    return j.dump(2) + "\n";
}

std::string mcpOpencodeConfigJson(const std::string& root, const std::string& worksDir, const std::string& mcpExe) {
    Json cmd = Json::array();
    cmd.push(mcpExe); cmd.push("--root"); cmd.push(root); cmd.push("--works"); cmd.push(worksDir);
    Json entry = Json::object();
    entry.set("type", "local");
    entry.set("command", cmd);
    entry.set("enabled", true);
    Json mcp = Json::object();
    mcp.set("kubriva", entry);
    Json j = Json::object();
    j.set("mcp", mcp);
    return j.dump(2) + "\n";
}

std::string mcpUniversalConfigJson(const std::string& root, const std::string& worksDir, const std::string& mcpExe) {
    Json j = Json::object();
    j.set("format", "kubriva.mcp");
    j.set("version", 1);
    j.set("generatedBy", "Kubriva");
    j.set("worksDir", worksDir);
    j.set("root", root);
    // mcpServers.kubriva (mcp-client / Claude Desktop / Cursor)
    {
        Json args = Json::array();
        args.push("--root"); args.push(root); args.push("--works"); args.push(worksDir);
        Json srv = Json::object();
        srv.set("command", mcpExe);
        srv.set("args", args);
        srv.set("cwd", root);
        srv.set("timeout", 120);
        Json servers = Json::object();
        servers.set("kubriva", srv);
        j.set("mcpServers", servers);
    }
    // mcp.kubriva (OpenCode)
    {
        Json cmd = Json::array();
        cmd.push(mcpExe); cmd.push("--root"); cmd.push(root); cmd.push("--works"); cmd.push(worksDir);
        Json entry = Json::object();
        entry.set("type", "local");
        entry.set("command", cmd);
        entry.set("enabled", true);
        Json mcp = Json::object();
        mcp.set("kubriva", entry);
        j.set("mcp", mcp);
    }
    return j.dump(2) + "\n";
}

bool mcpWriteUniversalConfigTo(const std::string& outDirIn, const std::string& worksDirIn, const std::string& rootIn,
                               const std::string& mcpExeIn, std::string& outPath, std::string& err) {
    outPath.clear();
    err.clear();
    if (outDirIn.empty()) { err = "empty works folder path"; return false; }
    if (worksDirIn.empty()) { err = "empty works folder path"; return false; }
    if (!ensureUsableDir(outDirIn, err)) return false;
    std::string dir = absolutePath(outDirIn);
    std::string works = absolutePath(worksDirIn);
    std::string root = rootIn.empty() ? std::string() : absolutePath(rootIn);
    std::string exe = mcpExeIn.empty() ? std::string() : absolutePath(mcpExeIn);
    fs::path dp = fs::u8path(dir);
    std::error_code ec;
    fs::path target;
    for (int i = 0; i < 100; i++) {
        fs::path cand = dp / fs::u8path(mcpConfigAltFileName(i));
        if (!fs::exists(cand, ec)) { target = cand; break; }
        if (mcpIsUniversalConfigFile(cand.u8string())) { target = cand; break; }  // ours: overwrite in place
    }
    if (target.empty()) { err = "cannot choose a file name for the MCP config in '" + dir + "'"; return false; }

    std::string text = mcpUniversalConfigJson(root, works, exe);
    std::string old;
    std::string full = target.u8string();
    if (!(readTextUtf8(full, old) && old == text)) {
        if (!writeTextUtf8(full, text)) { err = "cannot write MCP config '" + full + "'"; return false; }
    }
    outPath = full;
    return true;
}

bool mcpWriteUniversalConfig(const std::string& dir, const std::string& root, const std::string& mcpExe,
                             std::string& outPath, std::string& err) {
    return mcpWriteUniversalConfigTo(dir, dir, root, mcpExe, outPath, err);
}

bool mcpRemoveUniversalConfigs(const std::string& dirIn, std::vector<std::string>& removed, std::string& err) {
    removed.clear();
    err.clear();
    if (dirIn.empty()) return true;
    fs::path dp = fs::u8path(dirIn);
    std::error_code ec;
    if (!fs::exists(dp, ec) || !fs::is_directory(dp, ec)) return true;
    std::vector<fs::path> victims;
    for (fs::directory_iterator it(dp, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        std::string low = lowerAscii(it->path().filename().u8string());
        if (low.rfind("kubriva-mcp", 0) != 0 || !endsWithNoCase(low, ".json")) continue;
        if (mcpIsUniversalConfigFile(it->path().u8string())) victims.push_back(it->path());
    }
    for (const auto& v : victims) {
        std::error_code e3;
        if (fs::remove(v, e3) && !e3) {
            removed.push_back(v.u8string());
        } else {
            if (!err.empty()) err += "; ";
            err += "cannot delete MCP config '" + v.u8string() + "'";
        }
    }
    return err.empty();
}

}  // namespace sf
