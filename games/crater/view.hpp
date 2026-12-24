#pragma once
// Draws the battlefield, using nothing but text characters.
// Reads the battle, never changes it.

#include <random>
#include <string>
#include <vector>

#include <raylib.h>

#include "battle.hpp"

class View {
public:
    // The raylib window must already be open.
    explicit View(std::string join_url);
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
    void draw_rocket(const Rocket& rocket);
    void draw_aim(const Tank& tank, Color color);
    void draw_sky();
    void paint_terrain(const Terrain& terrain);  // into terrain_picture_
    void draw_tank(net::PlayerId id, const Tank& tank);
    void draw_text(const std::string& text, float x, float y, float size, Color color);
    // Centred on (x, y) and turned by `degrees`.
    void draw_turned(const char* text, float x, float y, float degrees, float size, Color color);
    Rectangle picture_on_window() const;

    std::string join_url_;
    std::mt19937 rng_{std::random_device{}()};
    std::vector<Particle> particles_;
    float shake_ = 0, smoke_timer_ = 0;
    Font font_{};
    RenderTexture2D scene_{};
    // Drawing thousands of characters is slow, so the terrain is painted once and
    // reused until it changes.
    RenderTexture2D terrain_picture_{};
    unsigned painted_version_ = 0;
};
