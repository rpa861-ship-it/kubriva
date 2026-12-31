// MCP Client — PNG decoder: zlib inflate (stored/fixed/dynamic Huffman) + PNG unfiltering.
#include "mcp_image.hpp"

#include <algorithm>
#include <cstring>

namespace sf {
namespace {

struct Inflate {
    const uint8_t* in = nullptr;
    size_t len = 0, pos = 0;
    uint32_t bitBuf = 0;
    int bitCnt = 0;
    std::vector<uint8_t> out;
    std::string err;

    bool need(int n) {
        while (bitCnt < n) {
            if (pos >= len) { err = "unexpected end of deflate stream"; return false; }
            bitBuf |= (uint32_t)in[pos++] << bitCnt;
            bitCnt += 8;
        }
        return true;
    }
    int bits(int n) {
        if (n == 0) return 0;
        if (!need(n)) return -1;
        int v = (int)(bitBuf & ((1u << n) - 1u));
        bitBuf >>= n;
        bitCnt -= n;
        return v;
    }
    void alignByte() { bitBuf = 0; bitCnt = 0; }

    struct Huff {
        int count[16];
        int symbol[320];
    };

    // Returns 0 for complete, >0 for incomplete (number of unused codes), <0 for over-subscribed.
    static int construct(Huff& h, const int* lengths, int n, bool allowIncomplete = false) {
        std::memset(h.count, 0, sizeof(h.count));
        for (int s = 0; s < n; s++) {
            if (lengths[s] < 0 || lengths[s] > 15) return -1;
            h.count[lengths[s]]++;
        }
        if (h.count[0] == n) return 0;  // no codes at all
        int left = 1;
        for (int len = 1; len <= 15; len++) {
            left <<= 1;
            left -= h.count[len];
            if (left < 0) return left;
        }
        int offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; len++) offs[len + 1] = offs[len] + h.count[len];
        for (int s = 0; s < n; s++) {
            if (lengths[s] != 0) h.symbol[offs[lengths[s]]++] = s;
        }
        if (left > 0 && !allowIncomplete) return left;
        return 0;
    }

    int decode(const Huff& h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; len++) {
            int b = bits(1);
            if (b < 0) return -1;
            code |= b;
            int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }

    bool stored() {
        alignByte();
        if (pos + 4 > len) { err = "truncated stored block"; return false; }
        int lo = in[pos] | (in[pos + 1] << 8);
        int nlo = in[pos + 2] | (in[pos + 3] << 8);
        pos += 4;
        if ((lo ^ 0xffff) != nlo) { err = "stored block length check failed"; return false; }
        if (pos + (size_t)lo > len) { err = "truncated stored block data"; return false; }
        if (out.size() + (size_t)lo > (size_t)128 * 1024 * 1024) { err = "inflated data too large"; return false; }
        out.insert(out.end(), in + pos, in + pos + lo);
        pos += (size_t)lo;
        return true;
    }

    bool fixedBlock() {
        int lengths[320];
        int i = 0;
        for (; i < 144; i++) lengths[i] = 8;
        for (; i < 256; i++) lengths[i] = 9;
        for (; i < 280; i++) lengths[i] = 7;
        for (; i < 288; i++) lengths[i] = 8;
        Huff lit, dist;
        if (construct(lit, lengths, 288) != 0) { err = "invalid fixed literal table"; return false; }
        for (i = 0; i < 32; i++) lengths[i] = 5;
        if (construct(dist, lengths, 32, true) < 0) { err = "invalid fixed distance table"; return false; }
        return codes(lit, dist);
    }

    bool dynamicBlock() {
        int hlit = bits(5);
        if (hlit < 0) return false;
        hlit += 257;
        int hdist = bits(5);
        if (hdist < 0) return false;
        hdist += 1;
        int hclen = bits(4);
        if (hclen < 0) return false;
        hclen += 4;
        if (hlit > 286 || hdist > 30) { err = "bad dynamic block header"; return false; }
        static const int order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        int lengths[320];
        std::memset(lengths, 0, sizeof(lengths));
        for (int i = 0; i < hclen; i++) {
            int v = bits(3);
            if (v < 0) return false;
            lengths[order[i]] = v;
        }
        Huff lencode;
        int e = construct(lencode, lengths, 19);
        if (e != 0) { err = "invalid code-length table"; return false; }
        int index = 0;
        int total = hlit + hdist;
        while (index < total) {
            int sym = decode(lencode);
            if (sym < 0) { err = "bad code-length symbol"; return false; }
            if (sym < 16) {
                lengths[index++] = sym;
            } else {
                int rep = 0, val = 0;
                if (sym == 16) {
                    if (index == 0) { err = "repeat with no previous length"; return false; }
                    val = lengths[index - 1];
                    rep = bits(2);
                    if (rep < 0) return false;
                    rep += 3;
                } else if (sym == 17) {
                    rep = bits(3);
                    if (rep < 0) return false;
                    rep += 3;
                } else if (sym == 18) {
                    rep = bits(7);
                    if (rep < 0) return false;
                    rep += 11;
                } else {
                    err = "bad repeat symbol";
                    return false;
                }
                if (index + rep > total) { err = "code lengths overflow"; return false; }
                while (rep--) lengths[index++] = val;
            }
        }
        Huff lit, dist;
        e = construct(lit, lengths, hlit);
        if (e != 0) { err = "invalid literal/length table"; return false; }
        e = construct(dist, lengths + hlit, hdist, true);
        if (e < 0) { err = "invalid distance table"; return false; }
        return codes(lit, dist);
    }

    bool codes(const Huff& lit, const Huff& dist) {
        static const int lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                      35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const int lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                     3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const int dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                      257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static const int dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                     7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int sym = decode(lit);
            if (sym < 0) { err = "invalid literal/length code"; return false; }
            if (sym < 256) {
                out.push_back((uint8_t)sym);
            } else if (sym == 256) {
                return true;
            } else {
                sym -= 257;
                if (sym >= 29) { err = "invalid length code"; return false; }
                int extra = bits(lext[sym]);
                if (extra < 0) return false;
                int length = lbase[sym] + extra;
                int dsym = decode(dist);
                if (dsym < 0 || dsym >= 30) { err = "invalid distance code"; return false; }
                int dextra = bits(dext[dsym]);
                if (dextra < 0) return false;
                int distance = dbase[dsym] + dextra;
                if (distance <= 0 || (size_t)distance > out.size()) { err = "distance beyond output buffer"; return false; }
                if (out.size() + (size_t)length > (size_t)128 * 1024 * 1024) { err = "inflated data too large"; return false; }
                for (int i = 0; i < length; i++) out.push_back(out[out.size() - (size_t)distance]);
            }
        }
    }

    bool run(const uint8_t* data, size_t n) {
        if (n < 6) { err = "truncated zlib header"; return false; }
        if ((data[0] & 0x0f) != 8) { err = "unsupported zlib compression method"; return false; }
        if ((((unsigned)data[0] << 8) | data[1]) % 31 != 0) { err = "bad zlib header check"; return false; }
        if (data[1] & 0x20) { err = "zlib preset dictionary is not supported"; return false; }
        in = data;
        len = n;
        pos = 2;
        for (;;) {
            int bfinal = bits(1);
            int btype = bits(2);
            if (bfinal < 0 || btype < 0) return false;
            bool ok = false;
            if (btype == 0) ok = stored();
            else if (btype == 1) ok = fixedBlock();
            else if (btype == 2) ok = dynamicBlock();
            else { err = "invalid deflate block type"; return false; }
            if (!ok) return false;
            if (bfinal) break;
        }
        return true;
    }
};

uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

}  // namespace

bool decodePngBytes(const uint8_t* data, size_t len, int& w, int& h, std::vector<uint8_t>& rgba, std::string& err) {
    w = h = 0;
    rgba.clear();
    err.clear();
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (len < 33 || std::memcmp(data, sig, 8) != 0) { err = "not a PNG file"; return false; }
    uint32_t width = 0, height = 0;
    int bitDepth = 0, colorType = 0, interlace = 0;
    bool haveIhdr = false;
    std::vector<uint8_t> idat, palette, trns;
    size_t pos = 8;
    while (pos + 12 <= len) {
        uint32_t clen = be32(data + pos);
        if (clen > len - pos - 12) { err = "truncated PNG chunk"; return false; }
        const uint8_t* type = data + pos + 4;
        const uint8_t* cdata = data + pos + 8;
        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (clen < 13) { err = "bad IHDR"; return false; }
            width = be32(cdata);
            height = be32(cdata + 4);
            bitDepth = cdata[8];
            colorType = cdata[9];
            interlace = cdata[12];
            haveIhdr = true;
        } else if (std::memcmp(type, "PLTE", 4) == 0) {
            palette.assign(cdata, cdata + clen);
        } else if (std::memcmp(type, "tRNS", 4) == 0) {
            trns.assign(cdata, cdata + clen);
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), cdata, cdata + clen);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (size_t)clen;
    }
    if (!haveIhdr) { err = "missing IHDR"; return false; }
    if (width == 0 || height == 0 || width > 16384 || height > 16384) { err = "unsupported PNG dimensions"; return false; }
    if (bitDepth != 8) { err = "unsupported PNG bit depth (only 8-bit is supported)"; return false; }
    if (interlace != 0) { err = "interlaced PNG is not supported"; return false; }
    int channels = 0;
    if (colorType == 0) channels = 1;
    else if (colorType == 2) channels = 3;
    else if (colorType == 3) channels = 1;
    else if (colorType == 4) channels = 2;
    else if (colorType == 6) channels = 4;
    else { err = "unsupported PNG color type"; return false; }
    if (idat.empty()) { err = "missing IDAT"; return false; }

    Inflate inf;
    if (!inf.run(idat.data(), idat.size())) { err = "zlib: " + inf.err; return false; }

    size_t rowBytes = (size_t)width * (size_t)channels;
    size_t need = (size_t)height * (rowBytes + 1);
    if (inf.out.size() < need) { err = "not enough image data"; return false; }
    std::vector<uint8_t> cur(rowBytes, 0), prev(rowBytes, 0);
    rgba.resize((size_t)width * (size_t)height * 4);
    size_t src = 0;
    for (uint32_t y = 0; y < height; y++) {
        int filter = inf.out[src++];
        const uint8_t* scan = inf.out.data() + src;
        src += rowBytes;
        for (size_t x = 0; x < rowBytes; x++) {
            int a = x >= (size_t)channels ? cur[x - channels] : 0;
            int b = prev[x];
            int c = x >= (size_t)channels ? prev[x - channels] : 0;
            int v = scan[x];
            switch (filter) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) >> 1; break;
                case 4: v += paeth(a, b, c); break;
                default: err = "bad PNG row filter"; return false;
            }
            cur[x] = (uint8_t)(v & 0xFF);
        }
        uint8_t* dst = rgba.data() + (size_t)y * (size_t)width * 4;
        for (uint32_t x = 0; x < width; x++) {
            uint8_t* px = dst + (size_t)x * 4;
            if (colorType == 6) {
                const uint8_t* s = cur.data() + (size_t)x * 4;
                px[0] = s[0]; px[1] = s[1]; px[2] = s[2]; px[3] = s[3];
            } else if (colorType == 2) {
                const uint8_t* s = cur.data() + (size_t)x * 3;
                px[0] = s[0]; px[1] = s[1]; px[2] = s[2]; px[3] = 255;
            } else if (colorType == 0) {
                uint8_t g = cur[x];
                px[0] = px[1] = px[2] = g; px[3] = 255;
            } else if (colorType == 4) {
                px[0] = px[1] = px[2] = cur[(size_t)x * 2]; px[3] = cur[(size_t)x * 2 + 1];
            } else {  // palette
                uint8_t idx = cur[x];
                size_t off = (size_t)idx * 3;
                if (off + 2 < palette.size()) { px[0] = palette[off]; px[1] = palette[off + 1]; px[2] = palette[off + 2]; }
                else { px[0] = px[1] = px[2] = 0; }
                px[3] = idx < trns.size() ? trns[idx] : 255;
            }
        }
        std::swap(cur, prev);
        std::fill(cur.begin(), cur.end(), 0);
    }
    w = (int)width;
    h = (int)height;
    return true;
}

}  // namespace sf
