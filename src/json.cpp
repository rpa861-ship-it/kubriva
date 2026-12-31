#include "json.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

namespace sf {

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += (char)c;
                }
        }
    }
    return out;
}

static void dumpValue(const Json& v, std::string& out, int indent, int depth) {
    auto newline = [&](int d) {
        if (indent >= 0) {
            out += '\n';
            out.append((size_t)(indent * d), ' ');
        }
    };
    switch (v.type) {
        case Json::Null: out += "null"; break;
        case Json::Bool: out += v.b ? "true" : "false"; break;
        case Json::Number: {
            double d = v.num;
            if (!std::isfinite(d)) { out += "null"; break; }
            if (d == (double)(long long)d && std::fabs(d) < 1e15) {
                out += std::to_string((long long)d);
            } else {
                char buf[40];
                std::snprintf(buf, sizeof(buf), "%.10g", d);
                out += buf;
            }
            break;
        }
        case Json::String: out += '"'; out += jsonEscape(v.str); out += '"'; break;
        case Json::Array: {
            if (v.arr.empty()) { out += "[]"; break; }
            out += '[';
            for (size_t i = 0; i < v.arr.size(); i++) {
                if (i) out += ',';
                newline(depth + 1);
                dumpValue(v.arr[i], out, indent, depth + 1);
            }
            newline(depth);
            out += ']';
            break;
        }
        case Json::Object: {
            if (v.obj.empty()) { out += "{}"; break; }
            out += '{';
            for (size_t i = 0; i < v.obj.size(); i++) {
                if (i) out += ',';
                newline(depth + 1);
                out += '"'; out += jsonEscape(v.obj[i].first); out += "\":";
                if (indent >= 0) out += ' ';
                dumpValue(v.obj[i].second, out, indent, depth + 1);
            }
            newline(depth);
            out += '}';
            break;
        }
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpValue(*this, out, indent, 0);
    return out;
}

// ---------------- Parser ----------------

namespace {
struct Parser {
    const std::string& s;
    size_t i = 0;
    int line = 1, col = 1;
    JsonError err;
    int depth = 0;
    static constexpr int MAX_DEPTH = 256;

    explicit Parser(const std::string& text) : s(text) {}

    bool fail(const std::string& msg) {
        if (err.message.empty()) {
            err.message = msg;
            err.line = line;
            err.col = col;
        }
        return false;
    }
    void advance() {
        if (i < s.size()) {
            if (s[i] == '\n') { line++; col = 1; } else { col++; }
            i++;
        }
    }
    void skipWs() {
        while (i < s.size()) {
            char c = s[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') advance();
            else break;
        }
    }
    bool parseValue(Json& out) {
        skipWs();
        if (i >= s.size()) return fail("unexpected end of input");
        char c = s[i];
        if (c == '{') return parseObject(out);
        if (c == '[') return parseArray(out);
        if (c == '"') {
            out.type = Json::String;
            return parseString(out.str);
        }
        if (c == 't') return literal("true", out, true);
        if (c == 'f') return literal("false", out, false);
        if (c == 'n') return literal("null", out, nullptr);
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
        return fail(std::string("unexpected character '") + c + "'");
    }
    bool literal(const char* lit, Json& out, bool b) {
        size_t n = std::strlen(lit);
        if (s.compare(i, n, lit) != 0) return fail(std::string("invalid literal, expected '") + lit + "'");
        for (size_t k = 0; k < n; k++) advance();
        out = Json(b);
        return true;
    }
    bool literal(const char* lit, Json& out, std::nullptr_t) {
        size_t n = std::strlen(lit);
        if (s.compare(i, n, lit) != 0) return fail("invalid literal, expected 'null'");
        for (size_t k = 0; k < n; k++) advance();
        out = Json(nullptr);
        return true;
    }
    bool parseNumber(Json& out) {
        size_t start = i;
        if (s[i] == '-') advance();
        if (i >= s.size()) return fail("invalid number");
        if (s[i] == '0') {
            advance();
        } else if (s[i] >= '1' && s[i] <= '9') {
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') advance();
        } else {
            return fail("invalid number");
        }
        if (i < s.size() && s[i] == '.') {
            advance();
            if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("invalid number: expected digit after '.'");
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') advance();
        }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            advance();
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) advance();
            if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("invalid number: bad exponent");
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') advance();
        }
        std::string tok = s.substr(start, i - start);
        char* endp = nullptr;
        out.type = Json::Number;
        out.num = std::strtod(tok.c_str(), &endp);
        if (!endp || *endp != '\0') return fail("invalid number '" + tok + "'");
        return true;
    }
    static bool hexVal(char c, unsigned& v) {
        if (c >= '0' && c <= '9') { v = c - '0'; return true; }
        if (c >= 'a' && c <= 'f') { v = 10 + (c - 'a'); return true; }
        if (c >= 'A' && c <= 'F') { v = 10 + (c - 'A'); return true; }
        return false;
    }
    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    }
    bool parseHex4(unsigned& cp) {
        cp = 0;
        for (int k = 0; k < 4; k++) {
            if (i >= s.size()) return fail("unterminated \\u escape");
            unsigned v;
            if (!hexVal(s[i], v)) return fail("invalid \\u escape");
            cp = (cp << 4) | v;
            advance();
        }
        return true;
    }
    bool parseString(std::string& out) {
        out.clear();
        advance();  // opening quote
        while (true) {
            if (i >= s.size()) return fail("unterminated string");
            unsigned char c = (unsigned char)s[i];
            if (c == '"') { advance(); return true; }
            if (c == '\\') {
                advance();
                if (i >= s.size()) return fail("unterminated escape");
                char e = s[i];
                switch (e) {
                    case '"': out += '"'; advance(); break;
                    case '\\': out += '\\'; advance(); break;
                    case '/': out += '/'; advance(); break;
                    case 'b': out += '\b'; advance(); break;
                    case 'f': out += '\f'; advance(); break;
                    case 'n': out += '\n'; advance(); break;
                    case 'r': out += '\r'; advance(); break;
                    case 't': out += '\t'; advance(); break;
                    case 'u': {
                        advance();
                        unsigned cp;
                        if (!parseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            // surrogate pair
                            if (i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                                advance(); advance();
                                unsigned lo;
                                if (!parseHex4(lo)) return false;
                                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                                } else {
                                    cp = 0xFFFD;
                                }
                            } else {
                                cp = 0xFFFD;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return fail(std::string("invalid escape '\\") + e + "'");
                }
            } else if (c < 0x20) {
                return fail("control character in string");
            } else {
                out += (char)c;
                advance();
            }
        }
    }
    bool parseArray(Json& out) {
        if (++depth > MAX_DEPTH) return fail("nesting too deep");
        out.type = Json::Array;
        out.arr.clear();
        advance();  // [
        skipWs();
        if (i < s.size() && s[i] == ']') { advance(); depth--; return true; }
        while (true) {
            Json v;
            if (!parseValue(v)) return false;
            out.arr.push_back(std::move(v));
            skipWs();
            if (i >= s.size()) return fail("unterminated array (missing ']')");
            if (s[i] == ',') { advance(); continue; }
            if (s[i] == ']') { advance(); depth--; return true; }
            return fail(std::string("expected ',' or ']' in array, got '") + s[i] + "'");
        }
    }
    bool parseObject(Json& out) {
        if (++depth > MAX_DEPTH) return fail("nesting too deep");
        out.type = Json::Object;
        out.obj.clear();
        advance();  // {
        skipWs();
        if (i < s.size() && s[i] == '}') { advance(); depth--; return true; }
        while (true) {
            skipWs();
            if (i >= s.size()) return fail("unterminated object (missing '}')");
            if (s[i] != '"') return fail(std::string("expected string key in object, got '") + s[i] + "'");
            std::string key;
            if (!parseString(key)) return false;
            skipWs();
            if (i >= s.size() || s[i] != ':') return fail("expected ':' after object key");
            advance();
            Json v;
            if (!parseValue(v)) return false;
            // duplicate keys: last one wins
            bool replaced = false;
            for (auto& kv : out.obj) if (kv.first == key) { kv.second = std::move(v); replaced = true; break; }
            if (!replaced) out.obj.emplace_back(std::move(key), std::move(v));
            skipWs();
            if (i >= s.size()) return fail("unterminated object (missing '}')");
            if (s[i] == ',') { advance(); continue; }
            if (s[i] == '}') { advance(); depth--; return true; }
            return fail(std::string("expected ',' or '}' in object, got '") + s[i] + "'");
        }
    }
};
}  // namespace

bool parseJson(const std::string& text, Json& out, JsonError& err) {
    Parser p(text);
    // strip UTF-8 BOM
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) {
        p.i = 3;
    }
    bool ok = p.parseValue(out);
    if (ok) {
        p.skipWs();
        if (p.i < text.size()) {
            p.fail("unexpected trailing content after JSON value");
            ok = false;
        }
    }
    if (!ok) err = p.err;
    return ok;
}

size_t levenshtein(const std::string& a, const std::string& b) {
    const size_t n = a.size(), m = b.size();
    std::vector<size_t> prev(m + 1), cur(m + 1);
    for (size_t j = 0; j <= m; j++) prev[j] = j;
    for (size_t i = 1; i <= n; i++) {
        cur[0] = i;
        for (size_t j = 1; j <= m; j++) {
            size_t cost = (std::tolower((unsigned char)a[i - 1]) == std::tolower((unsigned char)b[j - 1])) ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, cur);
    }
    return prev[m];
}

std::string closestMatch(const std::string& word, const std::vector<std::string>& candidates, size_t maxDist) {
    std::string best;
    size_t bestD = maxDist + 1;
    for (auto& c : candidates) {
        size_t d = levenshtein(word, c);
        if (d < bestD) { bestD = d; best = c; }
    }
    return best;
}

}  // namespace sf
