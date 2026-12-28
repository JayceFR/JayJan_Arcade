#include "qr.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

// How a QR code is made:
//   1. The text becomes 44 bytes: a short header, the text, then filler.
//   2. 26 more bytes are calculated from those (Reed-Solomon). With them a phone can
//      repair the code when part of it is unreadable.
//   3. The fixed parts are drawn: three big corner squares, a small one, two dotted lines.
//   4. The bits of the 70 bytes fill everything else, in a zigzag from the bottom right.
//   5. A pattern ("mask") flips some of those squares, so there are no big plain areas,
//      and 15 bits next to the corners say which pattern was used.

namespace arcade::qr {
namespace {

constexpr int kDataBytes = 44, kRepairBytes = 26;

// ---- step 2: Reed-Solomon -----------------------------------------------------------
// The bytes are numbers in a "field" of 256 values where adding is XOR and multiplying
// is done like this (the 0x11D keeps the result in one byte):
std::uint8_t multiply(std::uint8_t a, std::uint8_t b) {
    int result = 0;
    for (int bit = 7; bit >= 0; --bit) {
        result = (result << 1) ^ ((result >> 7) * 0x11D);
        result ^= ((b >> bit) & 1) * a;
    }
    return static_cast<std::uint8_t>(result);
}

// What's left over when the data is divided by a fixed polynomial: those are the repair bytes.
std::array<std::uint8_t, kRepairBytes> repair_bytes(const std::vector<std::uint8_t>& data) {
    std::array<std::uint8_t, kRepairBytes> divisor{};
    divisor.back() = 1;
    std::uint8_t root = 1;
    for (int i = 0; i < kRepairBytes; ++i) {
        for (std::size_t j = 0; j < divisor.size(); ++j) {
            divisor[j] = multiply(divisor[j], root);
            if (j + 1 < divisor.size()) divisor[j] ^= divisor[j + 1];
        }
        root = multiply(root, 2);
    }
    std::array<std::uint8_t, kRepairBytes> rest{};
    for (const std::uint8_t byte : data) {
        const std::uint8_t factor = byte ^ rest.front();
        std::rotate(rest.begin(), rest.begin() + 1, rest.end());
        rest.back() = 0;
        for (std::size_t j = 0; j < rest.size(); ++j) rest[j] ^= multiply(divisor[j], factor);
    }
    return rest;
}

// ---- the picture ----------------------------------------------------------------------
struct Grid {
    std::array<bool, kSize * kSize> dark{}, fixed{};  // fixed = not for data

    static std::size_t index(int x, int y) { return static_cast<std::size_t>(y * kSize + x); }
    void set_fixed(int x, int y, bool is_dark) {
        dark[index(x, y)] = is_dark;
        fixed[index(x, y)] = true;
    }
};

bool flips(int mask, int x, int y) {
    switch (mask) {
        case 0: return (x + y) % 2 == 0;
        case 1: return y % 2 == 0;
        case 2: return x % 3 == 0;
        case 3: return (x + y) % 3 == 0;
        case 4: return (x / 3 + y / 2) % 2 == 0;
        case 5: return x * y % 2 + x * y % 3 == 0;
        case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
        default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

// Step 5: which mask, and that the repair level is M. 5 bits, protected by 10 more.
void draw_format(Grid& grid, int mask) {
    const int data = mask;  // level M is 00, in front of the 3 bits of the mask
    int rest = data;
    for (int i = 0; i < 10; ++i) rest = (rest << 1) ^ ((rest >> 9) * 0x537);
    const int bits = ((data << 10) | rest) ^ 0x5412;
    const auto bit = [bits](int i) { return ((bits >> i) & 1) != 0; };

    // Once around the top left corner ...
    for (int i = 0; i <= 5; ++i) grid.set_fixed(8, i, bit(i));
    grid.set_fixed(8, 7, bit(6));
    grid.set_fixed(8, 8, bit(7));
    grid.set_fixed(7, 8, bit(8));
    for (int i = 9; i < 15; ++i) grid.set_fixed(14 - i, 8, bit(i));
    // ... and once more, split over the other two
    for (int i = 0; i < 8; ++i) grid.set_fixed(kSize - 1 - i, 8, bit(i));
    for (int i = 8; i < 15; ++i) grid.set_fixed(8, kSize - 15 + i, bit(i));
    grid.set_fixed(8, kSize - 8, true);  // always dark
}

// Step 3.
void draw_fixed_parts(Grid& grid) {
    for (int i = 0; i < kSize; ++i) {  // the dotted lines
        grid.set_fixed(6, i, i % 2 == 0);
        grid.set_fixed(i, 6, i % 2 == 0);
    }
    // Squares inside squares: a ring is light when it's `light` or `light + 2` away from the middle
    const auto square = [&grid](int middle_x, int middle_y, int reach, int light) {
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                const int x = middle_x + dx, y = middle_y + dy, ring = std::max(std::abs(dx), std::abs(dy));
                if (x < 0 || x >= kSize || y < 0 || y >= kSize) continue;
                grid.set_fixed(x, y, ring != light && ring != light + 2);
            }
        }
    };
    square(3, 3, 4, 2);
    square(kSize - 4, 3, 4, 2);
    square(3, kSize - 4, 4, 2);
    square(kSize - 7, kSize - 7, 2, 1);  // the small one
    draw_format(grid, 0);                // only to keep the places free for now
}

// Step 4.
void draw_data(Grid& grid, const std::vector<std::uint8_t>& bytes) {
    std::size_t next = 0;  // which bit
    for (int right = kSize - 1; right >= 1; right -= 2) {  // two columns at a time
        if (right == 6) right = 5;                         // the dotted line is in the way
        for (int step = 0; step < kSize; ++step) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const int y = upward ? kSize - 1 - step : step;
                if (grid.fixed[Grid::index(x, y)] || next >= bytes.size() * 8) continue;
                grid.dark[Grid::index(x, y)] = ((bytes[next / 8] >> (7 - next % 8)) & 1) != 0;
                ++next;
            }
        }
    }
}

// How hard is this one to scan? Counts what scanners don't like: long lines and blocks of one
// colour, shapes that look like the corner squares, and far more dark than light or the reverse.
int trouble(const Grid& grid) {
    int result = 0, dark_squares = 0;
    for (int pass = 0; pass < 2; ++pass) {  // rows, then columns
        for (int a = 0; a < kSize; ++a) {
            int run = 0, history = 0;  // history: the last 11 squares as bits
            bool colour = false;
            for (int b = 0; b < kSize; ++b) {
                const bool is_dark = pass == 0 ? grid.dark[Grid::index(b, a)] : grid.dark[Grid::index(a, b)];
                run = is_dark == colour && b > 0 ? run + 1 : 1;
                colour = is_dark;
                if (run == 5) result += 3;
                else if (run > 5) ++result;
                history = ((history << 1) | (is_dark ? 1 : 0)) & 0x7FF;
                if (b >= 10 && (history == 0b10111010000 || history == 0b00001011101)) result += 40;
            }
        }
    }
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const bool colour = grid.dark[Grid::index(x, y)];
            dark_squares += colour ? 1 : 0;
            if (x + 1 < kSize && y + 1 < kSize && colour == grid.dark[Grid::index(x + 1, y)] &&
                colour == grid.dark[Grid::index(x, y + 1)] && colour == grid.dark[Grid::index(x + 1, y + 1)]) {
                result += 3;
            }
        }
    }
    const int percent = dark_squares * 100 / (kSize * kSize);
    return result + std::abs(percent - 50) / 5 * 10;
}

Grid with_mask(Grid grid, int mask) {
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const std::size_t i = Grid::index(x, y);
            if (!grid.fixed[i] && flips(mask, x, y)) grid.dark[i] = !grid.dark[i];
        }
    }
    draw_format(grid, mask);
    return grid;
}

}  // namespace

Code encode(std::string_view text, int mask) {
    if (text.size() > kMaxText) return {};

    // Step 1. Header: 4 bits "these are bytes", 8 bits how many.
    std::vector<bool> bits;
    const auto add = [&bits](unsigned value, int count) {
        for (int i = count - 1; i >= 0; --i) bits.push_back(((value >> i) & 1) != 0);
    };
    add(0b0100, 4);
    add(static_cast<unsigned>(text.size()), 8);
    for (const char c : text) add(static_cast<unsigned char>(c), 8);
    add(0, 4);  // the end. The text is 42 bytes at most, so this always fits and ends on a whole byte
    std::vector<std::uint8_t> bytes(bits.size() / 8);
    for (std::size_t i = 0; i < bits.size(); ++i) bytes[i / 8] = static_cast<std::uint8_t>((bytes[i / 8] << 1) | (bits[i] ? 1 : 0));
    for (std::uint8_t filler = 0xEC; bytes.size() < kDataBytes; filler ^= 0xEC ^ 0x11) bytes.push_back(filler);

    const auto repair = repair_bytes(bytes);
    bytes.insert(bytes.end(), repair.begin(), repair.end());

    Grid plain;
    draw_fixed_parts(plain);
    draw_data(plain, bytes);

    Grid best = with_mask(plain, std::max(mask, 0));
    int best_mask = std::max(mask, 0);
    for (int m = 1; m < 8 && mask < 0; ++m) {
        const Grid grid = with_mask(plain, m);
        if (trouble(grid) < trouble(best)) {
            best = grid;
            best_mask = m;
        }
    }
    return {kSize, best_mask, std::vector<bool>(best.dark.begin(), best.dark.end())};
}

}  // namespace arcade::qr
