#pragma once
// Draws the battlefield, using nothing but text characters.
// Reads the battle, never changes it.

#include <random>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "battle.hpp"
#include "screen.hpp"

namespace crater {

class View {
public:
    explicit View(Screen& screen);
    ~View();
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    void update(const Battle& battle, const std::vector<Happening>& happenings, float dt);
    void draw(const Battle& battle);

    // Where the mouse is, in cells (for the keyboard test player).
    Vector2 mouse_in_cells() const;

private:
    struct Particle {  // positions in pixels
        float x, y, vx, vy, gravity, age, max_age, spin;
        char symbol;
        Color color;
    };

    float rnd(float low, float high);
    void explode(const Exploded& explosion);
    void burst(float x, float y, int count, float speed, std::string_view symbols, Color inner, Color outer);
    void draw_rocket(const Rocket& rocket);
    void draw_aim(const Tank& tank, Color color);
    void paint_terrain(const Terrain& terrain);  // into terrain_picture_
    void draw_player(const Player& player);
    void draw_lava(float row);
    void draw_round_text(const Battle& battle);

    Screen& screen_;
    std::mt19937 rng_{std::random_device{}()};
    std::vector<Particle> particles_;
    float time_ = 0, shake_ = 0, smoke_timer_ = 0;
    // Drawing thousands of characters is slow, so the terrain is painted once and
    // reused until it changes.
    RenderTexture2D terrain_picture_{};
    unsigned painted_version_ = 0;
};

}  // namespace crater
