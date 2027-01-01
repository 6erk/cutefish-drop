// Small QR Code encoder (byte mode, error correction level L, versions 1-4).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace drop::qr {

// Returns `size * size` modules (1 = dark), row by row. Empty when the data
// does not fit in versions 1-4 (78 bytes).
std::vector<uint8_t> encode(const std::string& data, int& size);

} // namespace drop::qr
