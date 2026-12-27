#pragma once
// The museum building in 3D: one mesh that never changes, and a shader that lights it.
// One tile is one unit. x goes right, z towards us, y up.

#include <vector>

#include <raylib.h>

#include "game.hpp"

namespace light_fingers {

class Room {
public:
    static constexpr float kWallHeight = 0.9f, kFrontHeight = 0.3f, kPedestal = 0.45f;

    explicit Room(const Museum& museum);
    ~Room();
    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;

    // Works out where the torches shine. Before drawing, once per picture.
    void light(const Game& game, float time);
    void draw(float time) const;  // between BeginMode3D and EndMode3D

private:
    static constexpr int kDots = 8;  // the light is worked out for 8 x 8 points per tile
    static constexpr int kColumns = Museum::kWidth * kDots, kRows = Museum::kHeight * kDots;

    Mesh mesh_{};
    Material material_{};
    std::vector<Color> torches_;  // what the guards light up, sent to the graphics card
};

Color torch_color(const Guard& guard);

}  // namespace light_fingers
