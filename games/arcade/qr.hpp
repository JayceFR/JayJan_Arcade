#pragma once
// Makes a QR code, so phones can scan the address instead of typing it.
//
//   const qr::Code code = qr::encode("http://192.168.1.23:8080");
//   if (code.dark(x, y)) ...   // x and y from 0 to code.size - 1
//
// Kept small on purpose: always "version 3" (29 x 29 squares) with error correction
// level M, which holds up to 42 characters. That's plenty for an address on the Wi-Fi.

#include <string_view>
#include <vector>

namespace arcade::qr {

inline constexpr int kSize = 29;
inline constexpr std::size_t kMaxText = 42;

struct Code {
    int size = 0;  // 0 = the text was too long
    int mask = 0;  // which of the 8 patterns was laid over it (see qr.cpp)
    std::vector<bool> squares;

    bool empty() const { return size == 0; }
    bool dark(int x, int y) const { return squares[static_cast<std::size_t>(y * size + x)]; }
};

// `mask` from 0 to 7 forces that pattern (for the tests), -1 picks the one that's easiest to scan.
Code encode(std::string_view text, int mask = -1);

}  // namespace arcade::qr
