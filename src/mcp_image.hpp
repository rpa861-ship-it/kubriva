// MCP Client — tiny PNG decoder (8-bit, non-interlaced) for previewing images returned by MCP tools.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sf {

// Decodes an 8-bit PNG (color types 0/2/3/4/6, non-interlaced) into RGBA8 pixels (top-to-bottom).
bool decodePngBytes(const uint8_t* data, size_t len, int& w, int& h, std::vector<uint8_t>& rgba, std::string& err);

}  // namespace sf
