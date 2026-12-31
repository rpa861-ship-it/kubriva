// SceneForge — QR Code generator (byte mode, ECC level M, versions 1..10).
// Self-contained: bitstream, Reed-Solomon over GF(256), module placement, mask selection.
#include "qrcode.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace sf {
namespace {

// Level M tables (index = version).
const int kEccPerBlock[11] = {0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26};
const int kNumBlocks[11] = {0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
const int kMaxVersion = 10;

int rawDataModules(int ver) {
    int result = (16 * ver + 128) * ver + 64;
    if (ver >= 2) {
        int numAlign = ver / 7 + 2;
        result -= (25 * numAlign - 10) * numAlign - 55;
        if (ver >= 7) result -= 36;
    }
    return result;
}

int dataCodewords(int ver) {
    return rawDataModules(ver) / 8 - kEccPerBlock[ver] * kNumBlocks[ver];
}

uint8_t rsMul(uint8_t x, uint8_t y) {
    int z = 0;
    for (int i = 7; i >= 0; i--) {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        z ^= ((y >> i) & 1) * x;
    }
    return (uint8_t)z;
}

std::vector<uint8_t> rsDivisor(int degree) {
    std::vector<uint8_t> result((size_t)degree, 0);
    result[(size_t)degree - 1] = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; i++) {
        for (int j = 0; j < degree; j++) {
            result[(size_t)j] = rsMul(result[(size_t)j], root);
            if (j + 1 < degree) result[(size_t)j] ^= result[(size_t)j + 1];
        }
        root = rsMul(root, 0x02);
    }
    return result;
}

std::vector<uint8_t> rsRemainder(const std::vector<uint8_t>& data, const std::vector<uint8_t>& divisor) {
    std::vector<uint8_t> result(divisor.size(), 0);
    for (uint8_t b : data) {
        uint8_t factor = b ^ result[0];
        result.erase(result.begin());
        result.push_back(0);
        for (size_t i = 0; i < result.size(); i++) result[i] ^= rsMul(divisor[i], factor);
    }
    return result;
}

std::vector<uint8_t> addEccAndInterleave(int ver, const std::vector<uint8_t>& data) {
    int numBlocks = kNumBlocks[ver];
    int blockEccLen = kEccPerBlock[ver];
    int rawCw = rawDataModules(ver) / 8;
    int numShortBlocks = numBlocks - rawCw % numBlocks;
    int shortBlockLen = rawCw / numBlocks;
    std::vector<uint8_t> rsDiv = rsDivisor(blockEccLen);

    // Every block is stored with a placeholder byte in front of the ECC part so that all blocks
    // have the same length; the placeholder of short blocks is skipped while interleaving.
    std::vector<std::vector<uint8_t>> blocks;
    size_t k = 0;
    for (int i = 0; i < numBlocks; i++) {
        int datLen = shortBlockLen - blockEccLen + (i < numShortBlocks ? 0 : 1);
        std::vector<uint8_t> dat(data.begin() + (std::ptrdiff_t)k, data.begin() + (std::ptrdiff_t)(k + (size_t)datLen));
        k += (size_t)datLen;
        std::vector<uint8_t> ecc = rsRemainder(dat, rsDiv);
        if (i < numShortBlocks) dat.push_back(0);
        dat.insert(dat.end(), ecc.begin(), ecc.end());
        blocks.push_back(std::move(dat));
    }
    std::vector<uint8_t> result;
    result.reserve((size_t)rawCw);
    for (int i = 0; i < shortBlockLen + 1; i++) {
        for (int j = 0; j < numBlocks; j++) {
            if (i != shortBlockLen - blockEccLen || j >= numShortBlocks) result.push_back(blocks[(size_t)j][(size_t)i]);
        }
    }
    return result;
}

struct Grid {
    int size = 0;
    std::vector<uint8_t> mod;
    std::vector<uint8_t> fn;
    Grid(int s) : size(s), mod((size_t)s * s, 0), fn((size_t)s * s, 0) {}
    bool at(int x, int y) const { return mod[(size_t)y * size + x] != 0; }
    void setFn(int x, int y, bool dark) {
        mod[(size_t)y * size + x] = dark ? 1 : 0;
        fn[(size_t)y * size + x] = 1;
    }
    void setData(int x, int y, bool dark) {
        if (!fn[(size_t)y * size + x]) mod[(size_t)y * size + x] = dark ? 1 : 0;
    }
    bool isFn(int x, int y) const { return fn[(size_t)y * size + x] != 0; }
};

bool getBit(int v, int i) { return ((v >> i) & 1) != 0; }

void drawFinder(Grid& g, int cx, int cy) {
    for (int dy = -4; dy <= 4; dy++) {
        for (int dx = -4; dx <= 4; dx++) {
            int dist = std::max(std::abs(dx), std::abs(dy));
            int x = cx + dx, y = cy + dy;
            if (x >= 0 && x < g.size && y >= 0 && y < g.size) g.setFn(x, y, dist != 2 && dist != 4);
        }
    }
}

void drawAlignment(Grid& g, int cx, int cy) {
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            g.setFn(cx + dx, cy + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
}

std::vector<int> alignmentPositions(int ver) {
    std::vector<int> pos;
    if (ver == 1) return pos;
    int size = ver * 4 + 17;
    int numAlign = ver / 7 + 2;
    int step = (ver * 8 + numAlign * 3 + 5) / (numAlign * 4 - 4) * 2;
    pos.push_back(6);
    std::vector<int> tail;
    for (int i = 0, p = size - 7; i < numAlign - 1; i++, p -= step) tail.push_back(p);
    pos.insert(pos.end(), tail.rbegin(), tail.rend());
    return pos;
}

// Format information for ECC level M (format bits value 0), mask index msk.
void drawFormatBits(Grid& g, int msk) {
    int data = msk;  // ECC M = 0b00
    int rem = data;
    for (int i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    int bits = ((data << 10) | rem) ^ 0x5412;
    for (int i = 0; i <= 5; i++) g.setFn(8, i, getBit(bits, i));
    g.setFn(8, 7, getBit(bits, 6));
    g.setFn(8, 8, getBit(bits, 7));
    g.setFn(7, 8, getBit(bits, 8));
    for (int i = 9; i < 15; i++) g.setFn(14 - i, 8, getBit(bits, i));
    for (int i = 0; i < 8; i++) g.setFn(g.size - 1 - i, 8, getBit(bits, i));
    for (int i = 8; i < 15; i++) g.setFn(8, g.size - 15 + i, getBit(bits, i));
    g.setFn(8, g.size - 8, true);  // dark module
}

void drawVersion(Grid& g, int ver) {
    if (ver < 7) return;
    int rem = ver;
    for (int i = 0; i < 12; i++) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
    int bits = (ver << 12) | rem;
    for (int i = 0; i < 18; i++) {
        bool bit = getBit(bits, i);
        int a = g.size - 11 + i % 3;
        int b = i / 3;
        g.setFn(a, b, bit);
        g.setFn(b, a, bit);
    }
}

void drawFunctionPatterns(Grid& g, int ver) {
    for (int i = 0; i < g.size; i++) {
        g.setFn(6, i, i % 2 == 0);
        g.setFn(i, 6, i % 2 == 0);
    }
    drawFinder(g, 3, 3);
    drawFinder(g, g.size - 4, 3);
    drawFinder(g, 3, g.size - 4);
    std::vector<int> ap = alignmentPositions(ver);
    int na = (int)ap.size();
    for (int i = 0; i < na; i++) {
        for (int j = 0; j < na; j++) {
            if ((i == 0 && j == 0) || (i == 0 && j == na - 1) || (i == na - 1 && j == 0)) continue;
            drawAlignment(g, ap[(size_t)i], ap[(size_t)j]);
        }
    }
    drawFormatBits(g, 0);  // dummy, replaced after mask selection
    drawVersion(g, ver);
}

void drawCodewords(Grid& g, const std::vector<uint8_t>& data) {
    size_t bitIdx = 0;
    const size_t totalBits = data.size() * 8;
    for (int right = g.size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < g.size; vert++) {
            for (int j = 0; j < 2; j++) {
                int x = right - j;
                bool upward = ((right + 1) & 2) == 0;
                int y = upward ? g.size - 1 - vert : vert;
                if (!g.isFn(x, y)) {
                    bool bit = false;
                    if (bitIdx < totalBits) bit = ((data[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1) != 0;
                    g.setData(x, y, bit);
                    bitIdx++;
                }
            }
        }
    }
}

bool maskBit(int mask, int x, int y) {
    switch (mask) {
        case 0: return (x + y) % 2 == 0;
        case 1: return y % 2 == 0;
        case 2: return x % 3 == 0;
        case 3: return (x + y) % 3 == 0;
        case 4: return (x / 3 + y / 2) % 2 == 0;
        case 5: return (x * y) % 2 + (x * y) % 3 == 0;
        case 6: return ((x * y) % 2 + (x * y) % 3) % 2 == 0;
        default: return ((x + y) % 2 + (x * y) % 3) % 2 == 0;
    }
}

void applyMask(Grid& g, int mask) {
    for (int y = 0; y < g.size; y++)
        for (int x = 0; x < g.size; x++)
            if (!g.isFn(x, y) && maskBit(mask, x, y)) g.mod[(size_t)y * g.size + x] ^= 1;
}

// Penalty scoring (ISO/IEC 18004): N1 runs, N2 blocks, N3 finder-like patterns, N4 balance.
struct RunHistory {
    int h[7] = {0, 0, 0, 0, 0, 0, 0};
    void add(int len, int size) {
        if (h[0] == 0) len += size;  // light border before the first run
        for (int i = 6; i >= 1; i--) h[i] = h[i - 1];
        h[0] = len;
    }
    int countPatterns() const {
        int n = h[1];
        bool core = n > 0 && h[2] == n && h[3] == n * 3 && h[4] == n && h[5] == n;
        return (core && h[0] >= n * 4 && h[6] >= n ? 1 : 0) + (core && h[6] >= n * 4 && h[0] >= n ? 1 : 0);
    }
};

int penaltyScore(const Grid& g) {
    int result = 0;
    const int size = g.size;
    auto addHistory = [&](RunHistory& rh, int len) { rh.add(len, size); };
    // Rows
    for (int y = 0; y < size; y++) {
        bool runColor = false;
        int runX = 0;
        RunHistory rh;
        for (int x = 0; x < size; x++) {
            bool c = g.at(x, y);
            if (c == runColor) {
                runX++;
                if (runX == 5) result += 3;
                else if (runX > 5) result += 1;
            } else {
                addHistory(rh, runX);
                if (!runColor) result += rh.countPatterns() * 40;
                runColor = c;
                runX = 1;
            }
        }
        if (runColor) { addHistory(rh, runX); runX = 0; }
        addHistory(rh, runX + size);
        result += rh.countPatterns() * 40;
    }
    // Columns
    for (int x = 0; x < size; x++) {
        bool runColor = false;
        int runY = 0;
        RunHistory rh;
        for (int y = 0; y < size; y++) {
            bool c = g.at(x, y);
            if (c == runColor) {
                runY++;
                if (runY == 5) result += 3;
                else if (runY > 5) result += 1;
            } else {
                addHistory(rh, runY);
                if (!runColor) result += rh.countPatterns() * 40;
                runColor = c;
                runY = 1;
            }
        }
        if (runColor) { addHistory(rh, runY); runY = 0; }
        addHistory(rh, runY + size);
        result += rh.countPatterns() * 40;
    }
    // 2x2 blocks of the same color
    for (int y = 0; y < size - 1; y++) {
        for (int x = 0; x < size - 1; x++) {
            bool c = g.at(x, y);
            if (c == g.at(x + 1, y) && c == g.at(x, y + 1) && c == g.at(x + 1, y + 1)) result += 3;
        }
    }
    // Dark/light balance
    int dark = 0;
    for (uint8_t v : g.mod) dark += v ? 1 : 0;
    int total = size * size;
    int k = (std::abs(dark * 20 - total * 10) + total - 1) / total - 1;
    if (k > 0) result += k * 10;
    return result;
}

}  // namespace

bool qrEncode(const std::string& text, QrCode& out) {
    out = QrCode();
    const size_t n = text.size();
    int ver = 0;
    for (int v = 1; v <= kMaxVersion; v++) {
        int ccBits = v <= 9 ? 8 : 16;
        int capBits = dataCodewords(v) * 8 - 4 - ccBits;
        if ((long)n * 8 <= capBits) { ver = v; break; }
    }
    if (ver == 0) return false;

    const int dataCw = dataCodewords(ver);
    // Bitstream: mode 0100 (byte), character count, bytes, terminator, byte align, pad codewords.
    std::vector<uint8_t> bits;  // fully packed bytes, last byte zero-padded
    int bitLen = 0;
    auto appendBits = [&](uint32_t val, int count) {
        for (int i = count - 1; i >= 0; i--) {
            if ((bitLen & 7) == 0) bits.push_back(0);
            if ((val >> i) & 1u) bits.back() |= (uint8_t)(1u << (7 - (bitLen & 7)));
            bitLen++;
        }
    };
    appendBits(0x4, 4);
    appendBits((uint32_t)n, ver <= 9 ? 8 : 16);
    for (unsigned char c : text) appendBits(c, 8);
    const int capBits = dataCw * 8;
    for (int i = 0; i < 4 && bitLen < capBits; i++) appendBits(0, 1);
    while (bitLen % 8 != 0) appendBits(0, 1);
    for (int pad = 0; (int)bits.size() < dataCw; pad++) bits.push_back((pad & 1) == 0 ? 0xEC : 0x11);

    std::vector<uint8_t> codewords = addEccAndInterleave(ver, bits);
    const int size = ver * 4 + 17;
    Grid g(size);
    drawFunctionPatterns(g, ver);
    drawCodewords(g, codewords);

    int bestMask = 0, bestPenalty = 0;
    for (int m = 0; m < 8; m++) {
        applyMask(g, m);
        drawFormatBits(g, m);
        int p = penaltyScore(g);
        if (m == 0 || p < bestPenalty) { bestPenalty = p; bestMask = m; }
        applyMask(g, m);  // undo
    }
    applyMask(g, bestMask);
    drawFormatBits(g, bestMask);

    out.version = ver;
    out.size = size;
    out.mask = bestMask;
    out.modules = g.mod;
    return true;
}

std::string qrToAscii(const QrCode& qr, int quiet) {
    if (qr.size <= 0) return std::string();
    if (quiet < 0) quiet = 0;
    const int total = qr.size + quiet * 2;
    std::string out;
    out.reserve((size_t)total * (size_t)(total * 2 + 1));
    for (int y = -quiet; y < qr.size + quiet; y++) {
        for (int x = -quiet; x < qr.size + quiet; x++) {
            out += qr.module(x, y) ? "##" : "  ";
        }
        out += '\n';
    }
    return out;
}

}  // namespace sf
