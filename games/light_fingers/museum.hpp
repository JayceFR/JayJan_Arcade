#pragma once
// The museum, seen from above: a grid of tiles. One tile is one game unit.

#include <random>
#include <vector>

namespace light_fingers {

struct Vec {
    float x = 0, y = 0;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s}; }
float length(Vec a);

enum class Tile { Floor, Wall, Exhibit, Hideout };  // walls and exhibits stop people and light

class Museum {
public:
    static constexpr int kWidth = 32, kHeight = 16, kMaps = 3;
    static constexpr Vec kHideout = {16, 14};  // the middle of the hideout, where everyone starts

    explicit Museum(int map);

    Tile at(int x, int y) const;  // everything outside is wall
    Tile at(Vec point) const;
    bool blocks(int x, int y) const { return at(x, y) == Tile::Wall || at(x, y) == Tile::Exhibit; }

    // Nothing in between? The tile that `to` is in doesn't count, so walls can be lit too.
    bool sees(Vec from, Vec to) const;
    // Pushes a round thing out of the walls.
    Vec push_out(Vec centre, float radius) const;
    // Where to walk now to get to `to`, round all corners. Returns `from` if there's no way.
    // Guards stay away from the hideout, see guards_allowed.
    Vec next_step(Vec from, Vec to, bool guard) const;

    // Not in the hideout and not right in front of it, or they'd catch everybody who gets out.
    static bool guards_allowed(int x, int y) { return y < 12 || x < 11 || x > 20; }

    Vec random_floor(std::mt19937& rng) const;  // the middle of a floor tile, never the hideout

private:
    bool walkable(int x, int y, bool guard) const { return !blocks(x, y) && (!guard || guards_allowed(x, y)); }
    bool straight_way(Vec from, Vec to, bool guard) const;

    std::vector<Tile> tiles_;  // row by row
};

}  // namespace light_fingers
