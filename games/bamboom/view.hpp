#pragma once
// Draws the forest and the pandas, using nothing but text characters.
// Reads the game, never changes it.

#include <map>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <raylib.h>
// raylib's own header, not ours to fix: don't show its warnings
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <raymath.h>
#pragma GCC diagnostic pop

#include "game.hpp"
#include "screen.hpp"

namespace bamboom {

class View {
public:
    explicit View(Screen& screen);
    ~View();
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    void update(const Game& game, const std::vector<Happening>& happenings, float dt);
    void draw(const Game& game);

    Vec mouse_on_map() const;  // for the keyboard test player

private:
    struct Particle {  // positions in pixels
        float x, y, vx, vy, age, max_age, spin;
        char symbol;
        Color color;
    };
    struct Ball {  // how a panda is turned
        Quaternion turn = QuaternionIdentity();  // identity = the face looks at us
        Vec last;                                // where it was in the last frame
    };

    float rnd(float low, float high);
    void burst(Vec at, int count, float speed, std::string_view symbols, Color inner, Color outer);
    void paint_ground();   // into ground_
    void paint_sprites();  // into sprites_
    void paint_stone(float left, int seed);
    void paint_mushroom(float left, int seed);
    void paint_tree(float left, float lift, int seed);
    void paint_bamboo(float left, int seed);
    void draw_tile(const Game& game, int x, int y);
    void draw_petals();
    void draw_ball(const Panda& panda, const Ball& ball, bool bomb);
    void draw_labels(const Panda& panda, bool bomb, float fuse);  // name and bomb, never hidden
    void draw_ghost(const Panda& ghost);
    void draw_aim(const Panda& panda, const std::vector<Vec>& path);
    void draw_top(const Game& game);
    void draw_round_text(const Game& game);

    Screen& screen_;
    std::mt19937 rng_{std::random_device{}()};
    std::vector<Particle> particles_;
    std::map<net::PlayerId, Ball> balls_;
    float time_ = 0, shake_ = 0, dust_timer_ = 0;
    struct Pop {  // a word that floats up
        std::string text;
        float x, y, age;
        Color color;
    };
    std::vector<Pop> pops_;
    std::map<int, float> boinged_;  // when a mushroom was hit, by tile
    std::map<int, float> grown_;  // when bamboo came back, by tile
    std::vector<Vec> stumps_;     // where bamboo has ever been cut
    // Hundreds of characters each, so they're painted once at the start
    RenderTexture2D ground_{};
    RenderTexture2D sprites_{};   // stones, walls and bamboo, next to each other
};

}  // namespace bamboom
