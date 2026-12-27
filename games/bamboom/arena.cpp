#include "arena.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace bamboom {

float length(Vec a) { return std::hypot(a.x, a.y); }

Vec normal(Vec a) {
    const float size = length(a);
    return size > 0 ? a * (1 / size) : Vec{};
}

namespace {

int random(std::mt19937& rng, int low, int high) { return std::uniform_int_distribution<int>(low, high)(rng); }

struct Cell {
    int x, y;
};
const std::vector<std::vector<Cell>> kWalls = {
    {{0, 0}, {1, 0}, {2, 0}},          // lying
    {{0, 0}, {1, 0}, {2, 0}, {3, 0}},
    {{0, 0}, {0, 1}, {0, 2}},          // standing
    {{0, 0}, {1, 0}, {2, 0}, {0, 1}},  // corners
    {{0, 0}, {0, 1}, {0, 2}, {1, 2}},
};

}  // namespace

Arena::Arena(std::mt19937& rng) {
    // Now and then the first pieces leave no room for the others: then start again
    while (!build(rng)) {}
}

bool Arena::build(std::mt19937& rng) {
    tiles_.assign(static_cast<std::size_t>(kWidth * kHeight), Tile::Grass);
    for (int x = 0; x < kWidth; ++x) set_mirrored(x, 0, Tile::Tree);
    for (int y = 0; y < kHeight; ++y) set_mirrored(0, y, Tile::Tree);

    // Is everything within `gap` tiles free, and no spawn close by?
    auto free = [&](int x, int y, int gap) {
        for (int i = 0; i < 8; ++i) {
            if (length(spawn(i) - Vec{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f}) < 1.8f) return false;
        }
        for (int dy = -gap; dy <= gap; ++dy) {
            for (int dx = -gap; dx <= gap; ++dx) {
                if (at(x + dx, y + dy) != Tile::Grass) return false;
            }
        }
        return true;
    };

    // Only the top left quarter is chosen, the rest mirrors it. Between two obstacles there
    // are always at least two free tiles, so a panda fits everywhere.
    constexpr int w = kWidth / 2, h = kHeight / 2;
    int mushrooms = 0;
    auto plant_mushrooms = [&](int wanted) {
        for (int attempt = 0; attempt < 200 && mushrooms < wanted; ++attempt) {
            const int x = random(rng, 3, w - 2), y = random(rng, 3, h - 2);
            if (!free(x, y, 2)) continue;
            set_mirrored(x, y, Tile::Mushroom);
            ++mushrooms;
        }
    };
    plant_mushrooms(1);  // before the walls, or there may be no room left
    int walls = 0;
    for (int attempt = 0; attempt < 200 && walls < 2; ++attempt) {
        const auto& wall = kWalls[static_cast<std::size_t>(random(rng, 0, static_cast<int>(kWalls.size()) - 1))];
        const int left = random(rng, 3, w - 2), top = random(rng, 3, h - 2);
        const bool fits = std::all_of(wall.begin(), wall.end(), [&](Cell c) {
            return left + c.x < w - 1 && top + c.y < h - 1 && free(left + c.x, top + c.y, 2);
        });
        if (!fits) continue;
        for (const Cell c : wall) set_mirrored(left + c.x, top + c.y, Tile::Wall);
        ++walls;
    }
    plant_mushrooms(2);
    if (walls == 0 || mushrooms == 0) return false;

    // Bamboo grows in clumps, anywhere
    for (int clump = 0; clump < 7; ++clump) {
        int x = random(rng, 1, w - 1), y = random(rng, 1, h - 1);
        for (int i = 0; i < 4; ++i) {
            if (x > 0 && x < w && y > 0 && y < h && free(x, y, 0)) set_mirrored(x, y, Tile::Bamboo);
            (random(rng, 0, 1) ? x : y) += random(rng, 0, 1) ? 1 : -1;
        }
    }
    return true;
}

void Arena::set_mirrored(int x, int y, Tile tile) {
    for (const int mx : {x, kWidth - 1 - x}) {
        for (const int my : {y, kHeight - 1 - y}) tiles_[static_cast<std::size_t>(my * kWidth + mx)] = tile;
    }
}

Tile Arena::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return Tile::Tree;
    return tiles_[static_cast<std::size_t>(y * kWidth + x)];
}

void Arena::set(int x, int y, Tile tile) {
    if (x <= 0 || y <= 0 || x >= kWidth - 1 || y >= kHeight - 1) return;
    tiles_[static_cast<std::size_t>(y * kWidth + x)] = tile;
}

std::vector<Vec> Arena::bamboo_in(Vec centre, float radius) const {
    std::vector<Vec> found;
    for (int y = static_cast<int>(std::floor(centre.y - radius)); y <= static_cast<int>(std::floor(centre.y + radius)); ++y) {
        for (int x = static_cast<int>(std::floor(centre.x - radius)); x <= static_cast<int>(std::floor(centre.x + radius)); ++x) {
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            const Vec closest{std::clamp(centre.x, fx, fx + 1), std::clamp(centre.y, fy, fy + 1)};
            if (at(x, y) == Tile::Bamboo && length(centre - closest) < radius) found.push_back({fx + 0.5f, fy + 0.5f});
        }
    }
    return found;
}

std::optional<Arena::Contact> Arena::touch(Vec centre, float radius) const {
    std::optional<Contact> deepest;
    const float reach = radius + kMushroom - 0.5f;  // mushrooms stick out of their tile a little
    for (int y = static_cast<int>(std::floor(centre.y - reach)); y <= static_cast<int>(std::floor(centre.y + reach)); ++y) {
        for (int x = static_cast<int>(std::floor(centre.x - reach)); x <= static_cast<int>(std::floor(centre.x + reach)); ++x) {
            const Tile tile = at(x, y);
            if (tile == Tile::Grass || tile == Tile::Bamboo) continue;
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            const Vec middle{fx + 0.5f, fy + 0.5f};
            // The closest point: of the tile for trees and walls, simply the middle for a mushroom
            const bool round = tile == Tile::Mushroom;
            const Vec closest = round ? middle : Vec{std::clamp(centre.x, fx, fx + 1), std::clamp(centre.y, fy, fy + 1)};
            const float distance = length(centre - closest);
            const float depth = radius + (round ? kMushroom : 0) - distance;
            if (depth <= 0 || (deepest && deepest->depth >= depth)) continue;
            // Right inside a tile (which shouldn't happen): out through the top
            const Vec away = distance > 0 ? centre - closest : Vec{0, -1};
            deepest = Contact{normal(away), depth, x, y};
        }
    }
    return deepest;
}

Vec Arena::spawn(int index) {
    const float angle = (static_cast<float>(index) + 0.5f) * 6.2831853f / 8;
    return {kWidth / 2.0f + 9.8f * std::cos(angle), kHeight / 2.0f + 4.4f * std::sin(angle)};
}

}  // namespace bamboom
