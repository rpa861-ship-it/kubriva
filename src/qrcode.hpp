// SceneForge — QR Code generator (byte mode, error correction level M, versions 1..10, no dependencies)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sf {

struct QrCode {
    int version = 0;               // 1..10
    int size = 0;                  // modules per side (21..57), without quiet zone
    int mask = 0;                  // chosen mask pattern 0..7
    std::vector<uint8_t> modules;  // size * size, 1 = dark, row-major (y * size + x)

    bool module(int x, int y) const {
        return x >= 0 && y >= 0 && x < size && y < size && modules[(size_t)y * (size_t)size + (size_t)x] != 0;
    }
};

// Encode text (raw bytes, UTF-8/ASCII) in byte mode with ECC Medium.
// Picks the smallest version 1..10 that fits. Max payload: 213 bytes (version 10-M).
// Returns false if the text does not fit (out is left untouched / cleared).
bool qrEncode(const std::string& text, QrCode& out);

// Text render of a QR code for debugging / terminal output: '#' dark, ' ' light, quiet-zone modules border.
std::string qrToAscii(const QrCode& qr, int quiet = 4);

}  // namespace sf
