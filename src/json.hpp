// SceneForge — minimal JSON value, parser and serializer (no external deps)
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <cstdint>

namespace sf {

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;  // preserves key order

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool v) : type(Bool), b(v) {}
    Json(int v) : type(Number), num(v) {}
    Json(int64_t v) : type(Number), num((double)v) {}
    Json(uint32_t v) : type(Number), num(v) {}
    Json(double v) : type(Number), num(v) {}
    Json(float v) : type(Number), num(v) {}
    Json(const char* s) : type(String), str(s) {}
    Json(std::string s) : type(String), str(std::move(s)) {}

    static Json array() { Json j; j.type = Array; return j; }
    static Json object() { Json j; j.type = Object; return j; }

    bool isNull() const { return type == Null; }
    bool isBool() const { return type == Bool; }
    bool isNumber() const { return type == Number; }
    bool isString() const { return type == String; }
    bool isArray() const { return type == Array; }
    bool isObject() const { return type == Object; }

    // Object access
    const Json* get(const std::string& key) const {
        if (type != Object) return nullptr;
        for (auto& kv : obj) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    Json* getMut(const std::string& key) {
        if (type != Object) return nullptr;
        for (auto& kv : obj) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    bool has(const std::string& key) const { return get(key) != nullptr; }
    void set(const std::string& key, Json v) {
        if (type != Object) { type = Object; obj.clear(); }
        for (auto& kv : obj) if (kv.first == key) { kv.second = std::move(v); return; }
        obj.emplace_back(key, std::move(v));
    }
    void push(Json v) {
        if (type != Array) { type = Array; arr.clear(); }
        arr.push_back(std::move(v));
    }
    size_t size() const { return type == Array ? arr.size() : (type == Object ? obj.size() : 0); }

    // Convenience getters with defaults
    double number(double def = 0.0) const { return type == Number ? num : def; }
    std::string string(const std::string& def = "") const { return type == String ? str : def; }
    bool boolean(bool def = false) const { return type == Bool ? b : def; }

    std::string dump(int indent = -1) const;
};

struct JsonError {
    std::string message;
    int line = 0, col = 0;
};

bool parseJson(const std::string& text, Json& out, JsonError& err);
std::string jsonEscape(const std::string& s);

// Levenshtein distance (for "did you mean" suggestions)
size_t levenshtein(const std::string& a, const std::string& b);
// Returns the closest candidate within maxDist, or "" if none.
std::string closestMatch(const std::string& word, const std::vector<std::string>& candidates, size_t maxDist = 3);

}  // namespace sf
