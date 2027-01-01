#include "qr.h"

#include <algorithm>

namespace drop::qr {

namespace {

constexpr int kMaxVersion = 4;
constexpr int kDataCodewords[kMaxVersion] = {19, 34, 55, 80};
constexpr int kEcCodewords[kMaxVersion] = {7, 10, 15, 20};
constexpr int kAlignmentCenter[kMaxVersion] = {0, 18, 22, 26};

int gfMul(int x, int y)
{
    int z = 0;
    for (int i = 7; i >= 0; --i) {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        if ((y >> i) & 1)
            z ^= x;
    }
    return z;
}

std::vector<uint8_t> reedSolomonDivisor(int degree)
{
    std::vector<uint8_t> result(std::size_t(degree), 0);
    result[std::size_t(degree - 1)] = 1;
    int root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            result[std::size_t(j)] = uint8_t(gfMul(result[std::size_t(j)], root));
            if (j + 1 < degree)
                result[std::size_t(j)] ^= result[std::size_t(j + 1)];
        }
        root = gfMul(root, 0x02);
    }
    return result;
}

std::vector<uint8_t> reedSolomonRemainder(const std::vector<uint8_t>& data, const std::vector<uint8_t>& divisor)
{
    const int degree = int(divisor.size());
    std::vector<uint8_t> rem(std::size_t(degree), 0);
    for (uint8_t byte : data) {
        const uint8_t factor = uint8_t(byte ^ rem[0]);
        for (int i = 0; i < degree - 1; ++i)
            rem[std::size_t(i)] = rem[std::size_t(i + 1)];
        rem[std::size_t(degree - 1)] = 0;
        for (int i = 0; i < degree; ++i)
            rem[std::size_t(i)] ^= uint8_t(gfMul(divisor[std::size_t(i)], factor));
    }
    return rem;
}

} // namespace

std::vector<uint8_t> encode(const std::string& data, int& size)
{
    size = 0;
    int version = -1;
    for (int v = 1; v <= kMaxVersion; ++v) {
        if (int(data.size()) <= kDataCodewords[v - 1] - 2) {
            version = v;
            break;
        }
    }
    if (version < 0 || data.size() > 255)
        return {};

    const int dataCount = kDataCodewords[version - 1];
    const int ecCount = kEcCodewords[version - 1];

    std::vector<int> bits;
    bits.reserve(std::size_t(dataCount) * 8);
    auto appendBits = [&](int value, int length) {
        for (int i = length - 1; i >= 0; --i)
            bits.push_back((value >> i) & 1);
    };
    appendBits(0b0100, 4);
    appendBits(int(data.size()), 8);
    for (unsigned char c : data)
        appendBits(c, 8);
    const int capacityBits = dataCount * 8;
    appendBits(0, std::min(4, capacityBits - int(bits.size())));
    while (bits.size() % 8 != 0)
        bits.push_back(0);

    std::vector<uint8_t> codewords;
    for (std::size_t i = 0; i < bits.size(); i += 8) {
        uint8_t value = 0;
        for (int j = 0; j < 8; ++j)
            value = uint8_t((value << 1) | bits[i + std::size_t(j)]);
        codewords.push_back(value);
    }
    uint8_t pad = 0xEC;
    while (int(codewords.size()) < dataCount) {
        codewords.push_back(pad);
        pad = uint8_t(pad ^ (0xEC ^ 0x11));
    }
    const std::vector<uint8_t> ecc = reedSolomonRemainder(codewords, reedSolomonDivisor(ecCount));
    codewords.insert(codewords.end(), ecc.begin(), ecc.end());

    const int n = 17 + 4 * version;
    size = n;
    std::vector<uint8_t> modules(std::size_t(n * n), 0);
    std::vector<uint8_t> reserved(std::size_t(n * n), 0);
    auto setModule = [&](int x, int y, bool dark, bool reserve) {
        if (x < 0 || y < 0 || x >= n || y >= n)
            return;
        modules[std::size_t(y * n + x)] = dark ? 1 : 0;
        if (reserve)
            reserved[std::size_t(y * n + x)] = 1;
    };

    // Finder patterns with separators.
    auto drawFinder = [&](int cx, int cy) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                setModule(cx + dx, cy + dy, dist != 2 && dist != 4, true);
            }
        }
    };
    drawFinder(3, 3);
    drawFinder(n - 4, 3);
    drawFinder(3, n - 4);

    // Timing patterns.
    for (int i = 8; i <= n - 9; ++i) {
        setModule(i, 6, i % 2 == 0, true);
        setModule(6, i, i % 2 == 0, true);
    }

    // Alignment pattern (one bottom-right pattern for versions 2-4).
    if (version >= 2) {
        const int c = kAlignmentCenter[version - 1];
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                setModule(c + dx, c + dy, dist != 1, true);
            }
        }
    }

    // Dark module.
    setModule(8, n - 8, true, true);

    // Format information: error correction L (01), mask 0.
    const int formatData = (1 << 3) | 0;
    int formatRem = formatData;
    for (int i = 0; i < 10; ++i)
        formatRem = (formatRem << 1) ^ ((formatRem >> 9) * 0x537);
    const int formatBits = ((formatData << 10) | formatRem) ^ 0x5412;
    auto setFormat = [&](int x, int y, int bit) {
        setModule(x, y, ((formatBits >> bit) & 1) != 0, true);
    };
    for (int i = 0; i <= 5; ++i)
        setFormat(8, i, i);
    setFormat(8, 7, 6);
    setFormat(8, 8, 7);
    setFormat(7, 8, 8);
    for (int i = 9; i < 15; ++i)
        setFormat(14 - i, 8, i);
    for (int i = 0; i < 8; ++i)
        setFormat(n - 1 - i, 8, i);
    for (int i = 8; i < 15; ++i)
        setFormat(8, n - 15 + i, i);

    // Data and error correction bits, zigzag from the bottom right.
    std::size_t bitIndex = 0;
    const std::size_t totalBits = codewords.size() * 8;
    bool upward = true;
    for (int right = n - 1; right >= 1; right -= 2) {
        if (right == 6)
            right = 5;
        for (int step = 0; step < n; ++step) {
            const int y = upward ? n - 1 - step : step;
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                if (reserved[std::size_t(y * n + x)])
                    continue;
                bool dark = false;
                if (bitIndex < totalBits) {
                    dark = ((codewords[bitIndex >> 3] >> (7 - (bitIndex & 7))) & 1) != 0;
                    ++bitIndex;
                }
                // Mask 0: (x + y) % 2 == 0.
                if ((x + y) % 2 == 0)
                    dark = !dark;
                modules[std::size_t(y * n + x)] = dark ? 1 : 0;
            }
        }
        upward = !upward;
    }
    return modules;
}

} // namespace drop::qr
