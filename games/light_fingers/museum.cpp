#include "museum.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string_view>

namespace light_fingers {
namespace {

// The left half of every map; the right half is its mirror image.
//   # wall   o exhibit   v the hideout
constexpr std::array<std::array<std::string_view, Museum::kHeight>, Museum::kMaps> kHalves = {{
    {
        "################",
        "#......#........",
        "#......#........",
        "#..oo.......##..",
        "#......#....#...",
        "#......#....#...",
        "###..###....##..",
        "#...............",
        "#...............",
        "#..##..###..##..",
        "#..#.....#..#...",
        "#..#.....#......",
        "#........#..####",
        "#..o..o.......vv",
        "#.............vv",
        "################",
    },
    {
        "################",
        "#...........#...",
        "#...........#...",
        "#..####..#..#...",
        "#.....#..#......",
        "#.....#..#......",
        "#..o..#..####..#",
        "#...............",
        "#...............",
        "####..####..##..",
        "#........#..#...",
        "#........#......",
        "#..oo....#..####",
        "#.............vv",
        "#........o....vv",
        "################",
    },
    {
        "################",
        "#...............",
        "#...............",
        "#..##..##..##..#",
        "#..#....#..#....",
        "#..#....#..#....",
        "#.....oo......o.",
        "#...............",
        "#..#....#..#....",
        "#..#....#..#....",
        "#..##..##..##..#",
        "#...............",
        "#...........####",
        "#..oo...oo....vv",
        "#.............vv",
        "################",
    },
}};

int floor_int(float value) { return static_cast<int>(std::floor(value)); }

}  // namespace

float length(Vec a) { return std::hypot(a.x, a.y); }

Museum::Museum(int map) {
    for (const std::string_view row : kHalves.at(static_cast<std::size_t>(map))) {
        for (int x = 0; x < kWidth; ++x) {
            const char c = row[static_cast<std::size_t>(std::min(x, kWidth - 1 - x))];
            tiles_.push_back(c == '#' ? Tile::Wall : c == 'o' ? Tile::Exhibit : c == 'v' ? Tile::Hideout : Tile::Floor);
        }
    }
}

Tile Museum::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return Tile::Wall;
    return tiles_[static_cast<std::size_t>(y * kWidth + x)];
}

Tile Museum::at(Vec point) const { return at(floor_int(point.x), floor_int(point.y)); }

// Goes from tile to tile along the line, always over the edge that comes first. That way no
// tile is missed, and it's much faster than looking at many points on the line.
bool Museum::sees(Vec from, Vec to) const {
    int x = floor_int(from.x), y = floor_int(from.y);
    const int end_x = floor_int(to.x), end_y = floor_int(to.y);
    const Vec way = to - from;
    constexpr float never = std::numeric_limits<float>::infinity();
    // How far along the line (0 = from, 1 = to) the next edge is, and how far apart edges are
    const float gap_x = way.x == 0 ? never : 1 / std::abs(way.x), gap_y = way.y == 0 ? never : 1 / std::abs(way.y);
    float next_x = way.x == 0 ? never : (way.x > 0 ? static_cast<float>(x + 1) - from.x : from.x - static_cast<float>(x)) * gap_x;
    float next_y = way.y == 0 ? never : (way.y > 0 ? static_cast<float>(y + 1) - from.y : from.y - static_cast<float>(y)) * gap_y;
    while (x != end_x || y != end_y) {
        if (blocks(x, y)) return false;
        if (std::min(next_x, next_y) > 1) return true;  // rounding: we're there
        if (next_x < next_y) {
            x += way.x > 0 ? 1 : -1;
            next_x += gap_x;
        } else {
            y += way.y > 0 ? 1 : -1;
            next_y += gap_y;
        }
    }
    return true;
}

Vec Museum::push_out(Vec centre, float radius) const {
    for (int round = 0; round < 4; ++round) {  // in a corner, one push can lead into the next wall
        float deepest = 0;
        Vec push;
        for (int y = floor_int(centre.y - radius); y <= floor_int(centre.y + radius); ++y) {
            for (int x = floor_int(centre.x - radius); x <= floor_int(centre.x + radius); ++x) {
                if (!blocks(x, y)) continue;
                const auto left = static_cast<float>(x), top = static_cast<float>(y);
                const Vec closest = {std::clamp(centre.x, left, left + 1), std::clamp(centre.y, top, top + 1)};
                const Vec away = centre - closest;
                const float distance = length(away);
                if (distance == 0 || radius - distance <= deepest) continue;
                deepest = radius - distance;
                push = away * (deepest / distance);
            }
        }
        if (deepest < 0.0001f) break;
        centre = centre + push;
    }
    return centre;
}

// Wide enough for a whole person, not only for a line
bool Museum::straight_way(Vec from, Vec to, bool guard) const {
    const Vec way = to - from;
    const float distance = length(way);
    if (distance < 0.01f) return true;
    const Vec side = Vec{-way.y, way.x} * (0.36f / distance);
    for (float done = 0; done < distance + 0.2f; done += 0.2f) {
        const Vec middle = from + way * std::min(1.0f, done / distance);
        for (const Vec point : {middle - side, middle, middle + side}) {
            if (!walkable(floor_int(point.x), floor_int(point.y), guard)) return false;
        }
    }
    return true;
}

// Breadth-first search, starting at the goal: the first time a tile is reached is the
// shortest way. The search ends at `from`, and the tile we came from is the next step.
Vec Museum::next_step(Vec from, Vec to, bool guard) const {
    if (straight_way(from, to, guard)) return to;
    const int start_x = floor_int(from.x), start_y = floor_int(from.y);
    const int goal_x = floor_int(to.x), goal_y = floor_int(to.y);
    if (!walkable(goal_x, goal_y, guard)) return from;

    std::array<bool, kWidth * kHeight> seen{};
    std::array<int, kWidth * kHeight> queue{};
    std::size_t first = 0, last = 0;
    queue[last++] = goal_y * kWidth + goal_x;
    seen[static_cast<std::size_t>(queue[0])] = true;
    while (first < last) {
        const int tile = queue[first++], x = tile % kWidth, y = tile / kWidth;
        // Straight steps first, then the diagonal ones
        for (const auto [dx, dy] : {std::array{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}) {
            const int nx = x + dx, ny = y + dy;
            if (!walkable(nx, ny, guard)) continue;
            if (!walkable(nx, y, guard) || !walkable(x, ny, guard)) continue;  // don't cut corners
            const auto next = static_cast<std::size_t>(ny * kWidth + nx);
            if (seen[next]) continue;
            if (nx == start_x && ny == start_y) return {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            seen[next] = true;
            queue[last++] = static_cast<int>(next);
        }
    }
    return from;
}

Vec Museum::random_floor(std::mt19937& rng) const {
    std::uniform_int_distribution<int> column(1, kWidth - 2), row(1, kHeight - 2);
    while (true) {
        const int x = column(rng), y = row(rng);
        if (at(x, y) == Tile::Floor) return {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
    }
}

}  // namespace light_fingers
