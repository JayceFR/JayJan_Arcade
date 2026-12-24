#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <string_view>

namespace crater {

// ---- the grid -----------------------------------------------------------------

char Terrain::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return kEmpty;
    return cells_[static_cast<std::size_t>(x + y * kWidth)];
}

void Terrain::set(int x, int y, char symbol) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    cells_[static_cast<std::size_t>(x + y * kWidth)] = symbol;
    ++version_;
}

void Terrain::disc(float centre_x, float centre_y, float radius, char symbol) {
    const int left = static_cast<int>(std::floor(centre_x - radius));
    const int right = static_cast<int>(std::ceil(centre_x + radius));
    const int top = static_cast<int>(std::floor(centre_y - radius));
    const int bottom = static_cast<int>(std::ceil(centre_y + radius));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            // Is the middle of this cell inside the circle?
            const float dx = static_cast<float>(x) + 0.5f - centre_x;
            const float dy = static_cast<float>(y) + 0.5f - centre_y;
            if (dx * dx + dy * dy <= radius * radius) set(x, y, symbol);
        }
    }
}

// ---- drawing giant symbols --------------------------------------------------------

namespace {

constexpr float kPenRadius = 4.5f;  // half the thickness of a line
constexpr float kGap = 9;           // free space between symbols: room for a tank

// Draws lines and curves into the terrain with a round pen. Coordinates go from
// -1 to 1 across the symbol, so every symbol can be drawn at any size.
class Pen {
public:
    Pen(Terrain& terrain, char symbol, float x, float y, float half_width, float half_height)
        : terrain_(terrain), symbol_(symbol), x_(x), y_(y), half_w_(half_width), half_h_(half_height) {}

    void dot(float x, float y, float radius = kPenRadius) {
        terrain_.disc(x_ + x * half_w_, y_ + y * half_h_, radius, symbol_);
    }
    void line(float x1, float y1, float x2, float y2) {
        const int steps = steps_for(std::hypot((x2 - x1) * half_w_, (y2 - y1) * half_h_));
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            dot(x1 + (x2 - x1) * t, y1 + (y2 - y1) * t);
        }
    }
    // Part of an oval. Angles in degrees: 0 = right, 90 = down, 180 = left.
    void arc(float cx, float cy, float rx, float ry, float from, float to) {
        constexpr float kToRadians = 3.14159265f / 180;
        const float length = std::abs(to - from) * kToRadians * std::max(rx * half_w_, ry * half_h_);
        const int steps = steps_for(length);
        for (int i = 0; i <= steps; ++i) {
            const float angle =
                (from + (to - from) * static_cast<float>(i) / static_cast<float>(steps)) * kToRadians;
            dot(cx + rx * std::cos(angle), cy + ry * std::sin(angle));
        }
    }
    void oval(float cx, float cy, float rx, float ry) { arc(cx, cy, rx, ry, 0, 360); }

private:
    static int steps_for(float length) { return std::max(1, static_cast<int>(length)); }

    Terrain& terrain_;
    char symbol_;
    float x_, y_, half_w_, half_h_;
};

void draw_symbol(Pen& pen, char symbol) {
    switch (symbol) {
        case 'O':
        case 'o': pen.oval(0, 0, 1, 1); break;
        case '*': pen.dot(0, 0, 5.5f); break;
        case '8':
            pen.oval(0, -0.52f, 0.85f, 0.48f);
            pen.oval(0, 0.48f, 1, 0.52f);
            break;
        case 'S':
        case '$':
            pen.arc(0, -0.5f, 1, 0.5f, -30, -270);
            pen.arc(0, 0.5f, 1, 0.5f, -90, 150);
            if (symbol == '$') pen.line(0, -1.25f, 0, 1.25f);
            break;
        case '3':
            pen.arc(-0.1f, -0.5f, 1, 0.5f, -150, 90);
            pen.arc(-0.1f, 0.5f, 1, 0.5f, -90, 150);
            break;
        case '@':
            pen.arc(0, 0, 1, 1, 75, 360);
            pen.oval(0, 0, 0.34f, 0.34f);
            pen.arc(0.67f, 0, 0.33f, 0.4f, 0, 180);
            break;
        case '&':
            pen.oval(-0.2f, -0.55f, 0.5f, 0.45f);
            pen.line(-0.55f, -0.25f, 1, 1);
            pen.arc(-0.2f, 0.4f, 0.8f, 0.6f, 250, 0);
            pen.line(0.6f, 0.4f, 0.95f, 0);
            break;
        case '#':
            pen.line(-0.4f, -1, -0.4f, 1);
            pen.line(0.4f, -1, 0.4f, 1);
            pen.line(-1, -0.4f, 1, -0.4f);
            pen.line(-1, 0.4f, 1, 0.4f);
            break;
        case '%':
            // Small circles, so a tank fits between them and the bar
            pen.oval(-0.74f, -0.7f, 0.26f, 0.28f);
            pen.oval(0.74f, 0.7f, 0.26f, 0.28f);
            pen.line(0.8f, -1, -0.8f, 1);
            break;
        case '?':
            pen.arc(0, -0.45f, 0.9f, 0.55f, 180, 430);
            pen.line(0.3f, 0.07f, 0, 0.4f);
            pen.dot(0, 1, 5.5f);
            break;
        case '{':
        case '}': {
            const float side = symbol == '{' ? 1 : -1;  // } is { mirrored
            for (const float half : {-1.0f, 1.0f}) {
                pen.line(side, half, 0.1f * side, 0.85f * half);
                pen.line(0.1f * side, 0.85f * half, 0.1f * side, 0.25f * half);
                pen.line(0.1f * side, 0.25f * half, -side, 0);
            }
            break;
        }
        case '<':
        case '>': {
            const float side = symbol == '<' ? 1 : -1;
            pen.line(side, -1, -side, 0);
            pen.line(-side, 0, side, 1);
            break;
        }
        case '~':
            pen.arc(-0.5f, 0, 0.5f, 1, 180, 360);
            pen.arc(0.5f, 0, 0.5f, 1, 180, 0);
            break;
        case '=':
            pen.line(-1, -1, 1, -1);
            pen.line(-1, 1, 1, 1);
            break;
        case '+':
            pen.line(-1, 0, 1, 0);
            pen.line(0, -1, 0, 1);
            break;
        case 'X':
            pen.line(-1, -1, 1, 1);
            pen.line(1, -1, -1, 1);
            break;
        default: break;
    }
}

char mirrored(char symbol) {
    switch (symbol) {
        case '{': return '}';
        case '}': return '{';
        case '<': return '>';
        case '>': return '<';
        default: return symbol;
    }
}

struct Box {
    float x, y, half_w, half_h;
};

}  // namespace

// ---- making a map ----------------------------------------------------------------

void Terrain::generate(unsigned seed) {
    std::mt19937 rng(seed);
    auto random = [&rng](float low, float high) {
        return std::uniform_real_distribution<float>(low, high)(rng);
    };
    auto pick = [&rng](std::string_view symbols) {
        return symbols[std::uniform_int_distribution<std::size_t>(0, symbols.size() - 1)(rng)];
    };

    std::fill(cells_.begin(), cells_.end(), kEmpty);
    ++version_;

    std::vector<Box> placed;  // including the thickness of the lines
    std::string used_symbols;  // to prefer ones that aren't on the map yet

    auto draw = [&](char symbol, float x, float y, float half_w, float half_h) {
        Pen pen(*this, symbol, x, y, half_w, half_h);
        draw_symbol(pen, symbol);
        placed.push_back({x, y, half_w + kPenRadius, half_h * (symbol == '$' ? 1.25f : 1) + kPenRadius});
    };
    auto fits = [&placed](const Box& box) {
        if (box.x - box.half_w < kGap || box.x + box.half_w > kWidth / 2.0f - kGap / 2) return false;
        if (box.y - box.half_h < 14 || box.y + box.half_h > kHeight - 3) return false;
        return std::none_of(placed.begin(), placed.end(), [&box](const Box& other) {
            return std::abs(box.x - other.x) < box.half_w + other.half_w + kGap &&
                   std::abs(box.y - other.y) < box.half_h + other.half_h + kGap;
        });
    };
    // Tries random places on the left half, and draws a twin on the right half so
    // no side has an advantage.
    auto scatter = [&](std::string_view symbols, int count, int attempts, float min_w, float max_w,
                       float min_h, float max_h) {
        for (int i = 0; i < attempts && count > 0; ++i) {
            const char symbol = pick(symbols);
            float w = random(min_w, max_w), h = random(min_h, max_h);
            if (symbol == '@') w = h = std::max({w, h, 27.0f});  // or tanks don't fit inside
            const float x = random(10, 155), y = random(20, 170);
            const float extra = symbol == '$' ? 1.25f : 1;
            if (!fits({x, y, w + kPenRadius, h * extra + kPenRadius})) continue;
            if (used_symbols.find(symbol) != std::string::npos && i < attempts / 2) continue;  // variety
            used_symbols += symbol;
            draw(symbol, x, y, w, h);
            draw(mirrored(symbol), kWidth - x, y, w, h);
            --count;
        }
    };

    // One big symbol in the middle, then smaller and smaller ones around it
    const float size = random(26, 32);
    draw(pick("@&8#%$X"), kWidth / 2.0f, random(60, 120), size, size);
    scatter("@&8#%?S3{}$", 3, 3000, 21, 28, 25, 31);
    scatter("~=<>+XO", 3, 1500, 18, 24, 10, 15);
    scatter("o", 2, 500, 9, 11, 9, 11);
    scatter("*", 4, 500, 1, 1, 1, 1);
}

}  // namespace crater
