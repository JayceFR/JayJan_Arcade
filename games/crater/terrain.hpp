#pragma once
// The ground: a grid of cells. A solid cell holds the character it is made of,
// an empty one holds kEmpty.
//
// x goes right and y goes DOWN, like the screen. (0, 0) is the top-left cell.
// One cell is 1 x 1 in game units, so x = 12.5 is halfway across column 12.
// Outside the grid everything is empty: tanks can fall out of the bottom.

#include <cstddef>
#include <vector>

namespace crater {

class Terrain {
public:
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 180;
    static constexpr char kEmpty = 0;

    Terrain() : cells_(static_cast<std::size_t>(kWidth) * kHeight, kEmpty) {}

    char at(int x, int y) const;
    bool solid(int x, int y) const { return at(x, y) != kEmpty; }
    void set(int x, int y, char symbol);

    // Fills a circle. With kEmpty it digs a hole: exactly what a rocket will do.
    void disc(float centre_x, float centre_y, float radius, char symbol);

    // Replaces everything with a random map of giant symbols. The same seed gives
    // the same map.
    void generate(unsigned seed);

    // Goes up whenever a cell changes, so the view knows when to redraw.
    unsigned version() const { return version_; }

private:
    // The whole grid in one flat array, one row after another.
    std::vector<char> cells_;
    unsigned version_ = 0;
};

}  // namespace crater
