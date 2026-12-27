#pragma once
// The bamboo forest, seen from above: a grid of tiles. One tile is one game unit.

#include <optional>
#include <random>
#include <vector>

namespace bamboom {

struct Vec {
    float x = 0, y = 0;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y; }
float length(Vec a);
Vec normal(Vec a);  // the same direction with length 1. (0, 0) stays (0, 0)

enum class Tile { Grass, Tree, Wall, Mushroom, Bamboo };

class Arena {
public:
    static constexpr int kWidth = 28, kHeight = 14;

    // A new map every time: walls, mushrooms and bamboo, the same in all four corners so it's fair.
    explicit Arena(std::mt19937& rng);

    Tile at(int x, int y) const;  // everything outside is trees
    void set(int x, int y, Tile tile);  // no effect on the wall around the map
    // The tiles with bamboo that a circle touches.
    std::vector<Vec> bamboo_in(Vec centre, float radius) const;

    // Where a round thing touches a tree, a wall or a mushroom. Only the deepest contact.
    // Bamboo is no obstacle.
    struct Contact {
        Vec normal;   // points away from the tile
        float depth;  // how far it's inside
        int x, y;     // which tile
    };
    std::optional<Contact> touch(Vec centre, float radius) const;

    static constexpr float kMushroom = 0.55f;  // radius: they're round, everything else is square

    static Vec spawn(int index);        // 8 places around the middle, always free

private:
    bool build(std::mt19937& rng);  // false: not everything fitted
    void set_mirrored(int x, int y, Tile tile);

    std::vector<Tile> tiles_;  // row by row
};

}  // namespace bamboom
