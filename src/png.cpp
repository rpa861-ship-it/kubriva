// SceneForge - PNG writer (zlib/deflate compressed, adaptive row filters), file IO helpers, base64
#include "scene.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace sf {

static uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    for (size_t i = 0; i < len; i++) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

static uint32_t adler32(const uint8_t* data, size_t len) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; i++) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

static void putU32BE(std::string& out, uint32_t v) {
    out += (char)((v >> 24) & 0xFF);
    out += (char)((v >> 16) & 0xFF);
    out += (char)((v >> 8) & 0xFF);
    out += (char)(v & 0xFF);
}

static void addChunk(std::string& out, const char type[4], const std::string& data) {
    putU32BE(out, (uint32_t)data.size());
    std::string body(type, 4);
    body += data;
    out += body;
    uint32_t crc = crc32Update(0xFFFFFFFFu, (const uint8_t*)body.data(), body.size()) ^ 0xFFFFFFFFu;
    putU32BE(out, crc);
}

// ---------------------------------------------------------------------------
// DEFLATE compressor (zlib wrapper): LZ77 + fixed Huffman codes.
// ---------------------------------------------------------------------------
namespace {

struct BitWriter {
    std::string out;
    uint32_t buf = 0;
    int bits = 0;
    void writeBits(uint32_t v, int n) {
        buf |= (v & ((1u << n) - 1u)) << bits;
        bits += n;
        while (bits >= 8) {
            out += (char)(buf & 0xFF);
            buf >>= 8;
            bits -= 8;
        }
    }
    // DEFLATE Huffman codes are packed most-significant bit first.
    void writeCode(uint32_t code, int n) {
        for (int i = n - 1; i >= 0; i--) writeBits((code >> i) & 1u, 1);
    }
    void flush() {
        if (bits > 0) {
            out += (char)(buf & 0xFF);
            buf = 0;
            bits = 0;
        }
    }
};

inline void emitFixedLit(BitWriter& bw, int sym) {
    if (sym <= 143) bw.writeCode(0x30u + (uint32_t)sym, 8);
    else if (sym <= 255) bw.writeCode(0x190u + (uint32_t)(sym - 144), 9);
    else if (sym <= 279) bw.writeCode((uint32_t)(sym - 256), 7);
    else bw.writeCode(0xC0u + (uint32_t)(sym - 280), 8);
}

static const int kLenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const int kLenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const int kDistBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};
static const int kDistExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

inline void emitMatch(BitWriter& bw, int len, int dist) {
    int li = 0;
    while (li < 28 && len >= kLenBase[li + 1]) li++;
    emitFixedLit(bw, 257 + li);
    if (kLenExtra[li] > 0) bw.writeBits((uint32_t)(len - kLenBase[li]), kLenExtra[li]);
    int di = 0;
    while (di < 29 && dist >= kDistBase[di + 1]) di++;
    bw.writeCode((uint32_t)di, 5);
    if (kDistExtra[di] > 0) bw.writeBits((uint32_t)(dist - kDistBase[di]), kDistExtra[di]);
}

std::string zlibCompress(const uint8_t* data, size_t len) {
    BitWriter bw;
    bw.out.reserve(len / 2 + 64);
    bw.out += (char)0x78;
    bw.out += (char)0x9C;  // zlib header: deflate, default level, valid FCHECK
    // one final block with fixed Huffman codes: BFINAL=1, BTYPE=01
    bw.writeBits(1, 1);
    bw.writeBits(1, 2);

    const int kHashBits = 15;
    const int kHashSize = 1 << kHashBits;
    const int kWindow = 32768;
    const int kMinMatch = 3;
    const int kMaxMatch = 258;
    const int kMaxChain = 48;
    std::vector<int> head((size_t)kHashSize, -1);
    std::vector<int> prev((size_t)kWindow, -1);
    const int n = (int)len;

    auto hashAt = [&](int p) -> int {
        uint32_t v = (uint32_t)data[p] | ((uint32_t)data[p + 1] << 8) | ((uint32_t)data[p + 2] << 16);
        return (int)((v * 2654435761u) >> (32 - kHashBits));
    };
    auto insert = [&](int p) {
        if (p + 2 >= n) return;
        int h = hashAt(p);
        prev[(size_t)(p & (kWindow - 1))] = head[(size_t)h];
        head[(size_t)h] = p;
    };

    int pos = 0;
    while (pos < n) {
        int bestLen = 0, bestDist = 0;
        if (pos + kMinMatch <= n) {
            int h = hashAt(pos);
            int cand = head[(size_t)h];
            int chains = 0;
            int maxLen = std::min(kMaxMatch, n - pos);
            while (cand >= 0 && pos - cand <= kWindow && chains < kMaxChain) {
                chains++;
                // quick reject using the byte after the current best match
                if (bestLen == 0 || data[cand + bestLen] == data[pos + bestLen]) {
                    int l = 0;
                    while (l < maxLen && data[cand + l] == data[pos + l]) l++;
                    if (l > bestLen) {
                        bestLen = l;
                        bestDist = pos - cand;
                        if (l >= maxLen) break;
                    }
                }
                int pv = prev[(size_t)(cand & (kWindow - 1))];
                if (pv >= cand) break;
                cand = pv;
            }
        }
        if (bestLen >= kMinMatch) {
            emitMatch(bw, bestLen, bestDist);
            for (int k = 0; k < bestLen; k++) insert(pos + k);
            pos += bestLen;
        } else {
            emitFixedLit(bw, data[pos]);
            insert(pos);
            pos++;
        }
    }
    emitFixedLit(bw, 256);  // end of block
    bw.flush();

    std::string z;
    z.reserve(bw.out.size() + 4);
    z += bw.out;
    putU32BE(z, adler32(data, len));
    return z;
}

inline int paethPredictor(int a, int b, int c) {
    int p = a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

// Filter raw scanlines (adaptive: per row choose None/Sub/Up/Average/Paeth).
void filterScanlines(int w, int h, int channels, const uint8_t* data, std::string& raw) {
    const int rowBytes = w * channels;
    raw.clear();
    raw.reserve((size_t)h * (1 + (size_t)rowBytes));
    std::vector<uint8_t> cand[5];
    for (int f = 0; f < 5; f++) cand[f].resize((size_t)rowBytes);
    for (int y = 0; y < h; y++) {
        const uint8_t* cur = data + (size_t)y * rowBytes;
        const uint8_t* up = y > 0 ? data + (size_t)(y - 1) * rowBytes : nullptr;
        int bestFilter = 0;
        long bestScore = -1;
        for (int f = 0; f < 5; f++) {
            long score = 0;
            uint8_t* out = cand[f].data();
            for (int i = 0; i < rowBytes; i++) {
                int x = cur[i];
                int a = i >= channels ? cur[i - channels] : 0;
                int b = up ? up[i] : 0;
                int c = (up && i >= channels) ? up[i - channels] : 0;
                int v;
                switch (f) {
                    case 0: v = x; break;
                    case 1: v = x - a; break;
                    case 2: v = x - b; break;
                    case 3: v = x - ((a + b) >> 1); break;
                    default: v = x - paethPredictor(a, b, c); break;
                }
                uint8_t u = (uint8_t)(v & 0xFF);
                out[i] = u;
                score += (u < 128) ? u : (256 - u);
            }
            if (bestScore < 0 || score < bestScore) {
                bestScore = score;
                bestFilter = f;
            }
        }
        raw += (char)bestFilter;
        raw.append((const char*)cand[bestFilter].data(), (size_t)rowBytes);
    }
}

}  // namespace

std::string encodePng(int w, int h, int channels, const uint8_t* data) {
    if (w <= 0 || h <= 0 || (channels != 3 && channels != 4) || !data) return "";
    std::string out;
    const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    out.append((const char*)sig, 8);

    // IHDR
    std::string ihdr;
    putU32BE(ihdr, (uint32_t)w);
    putU32BE(ihdr, (uint32_t)h);
    ihdr += (char)8;                    // bit depth
    ihdr += (char)(channels == 4 ? 6 : 2);  // color type
    ihdr += (char)0; ihdr += (char)0; ihdr += (char)0;  // compression, filter, interlace
    addChunk(out, "IHDR", ihdr);

    std::string raw;
    filterScanlines(w, h, channels, data, raw);
    std::string z = zlibCompress((const uint8_t*)raw.data(), raw.size());
    addChunk(out, "IDAT", z);
    addChunk(out, "IEND", "");
    return out;
}

bool writeFileBytes(const std::string& path, const void* data, size_t size) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)data, (std::streamsize)size);
    return (bool)f;
}

bool readFileBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamsize sz = f.tellg();
    if (sz < 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize((size_t)sz);
    if (sz > 0 && !f.read((char*)out.data(), sz)) return false;
    return true;
}

static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const uint8_t* data, size_t len) {
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    size_t i = 0;
    while (i + 3 <= len) {
        uint32_t v = ((uint32_t)data[i] << 16) | ((uint32_t)data[i + 1] << 8) | data[i + 2];
        out += B64[(v >> 18) & 63]; out += B64[(v >> 12) & 63]; out += B64[(v >> 6) & 63]; out += B64[v & 63];
        i += 3;
    }
    if (i + 1 == len) {
        uint32_t v = (uint32_t)data[i] << 16;
        out += B64[(v >> 18) & 63]; out += B64[(v >> 12) & 63]; out += "==";
    } else if (i + 2 == len) {
        uint32_t v = ((uint32_t)data[i] << 16) | ((uint32_t)data[i + 1] << 8);
        out += B64[(v >> 18) & 63]; out += B64[(v >> 12) & 63]; out += B64[(v >> 6) & 63]; out += '=';
    }
    return out;
}

bool base64Decode(const std::string& in, std::vector<uint8_t>& out) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    out.clear();
    uint32_t buf = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        int v = val(c);
        if (v < 0) return false;
        buf = (buf << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((uint8_t)((buf >> bits) & 0xFF));
        }
    }
    return true;
}

}  // namespace sf
