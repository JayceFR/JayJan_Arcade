#pragma once
// Draws the game. It reads the Game and never changes it: anything that only
// exists to look good (particles, trails, screen shake) lives here.
//
//   1. draw everything into a grid of characters, like a terminal
//   2. render the grid into an off-screen picture (scene_)
//   3. add effects on top: glow, shake, glitch, scanlines (final_)
//   4. scale the result to the window, so it also fills a TV

#include <array>
#include <map>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "game.hpp"
#include "screen.hpp"

namespace red_light {

struct Grid {
    struct Cell {
        char32_t ch = U' ';
        Color color{};
    };
    int cols = 0, rows = 0;
    std::vector<Cell> cells;

    void resize(int new_cols, int new_rows);
    void clear();
    void put(int x, int y, char32_t ch, Color color);  // spaces are transparent
    void text(int x, int y, std::u32string_view s, Color color);
};

class View {
public:
    explicit View(Screen& screen);
    ~View();
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    void update(const Game& game, const std::vector<Happening>& happenings, float dt);
    void draw(const Game& game);

private:
    struct Particle {
        float x, y, vx, vy, gravity, life, max_life;
        char32_t ch;
        Color color;
    };
    struct Motion {  // per-player animation
        float walk_time = 0, dust_timer = 0, trail_timer = 0;
        std::array<float, 5> trail{};  // previous columns, for afterimages
    };
    enum class Pose { Stand, Walk, Cheer };

    float rnd(float low, float high);
    char32_t pick(std::u32string_view chars);
    float column(const Player& player) const;           // grid column of a player
    int lane_top(std::size_t index, std::size_t count) const;  // first grid row of a lane
    int lane_of(const Game& game, net::PlayerId id) const;

    void draw_background(Color tint);
    void draw_eye(Color tint, bool red);
    void draw_lanes(const Game& game);
    void draw_players(const Game& game);
    void draw_character(int x, int y, const Look& look, Pose pose, float walk_time, Color color);
    void draw_countdown(float seconds_left);
    void draw_banner(const Game& game);
    void draw_centered(const std::string& text, float y, float size, Color color, float jitter = 0);
    void compose();  // step 3
    void present();  // step 4

    Screen& screen_;
    std::mt19937 rng_{std::random_device{}()};
    const Font& font_;
    Vector2 cell_{};  // size of one character in pixels
    Grid grid_;
    RenderTexture2D scene_{}, final_{};

    float time_ = 0, eye_open_ = 0;
    float shake_ = 0, glitch_ = 0, flash_ = 0;
    std::map<net::PlayerId, Motion> motion_;
    std::vector<Particle> particles_;
};

}  // namespace red_light
