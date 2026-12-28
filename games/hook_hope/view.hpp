#pragma once
// Draws the sea, the fish and the boats, using nothing but text characters.
// Reads the game, never changes it.

#include <map>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "game.hpp"
#include "screen.hpp"

namespace hook_hope {

std::string kilos(int weight);  // "8.3 kg"

struct Sprite;  // a drawing made of characters, see view.cpp

class View {
public:
    explicit View(Screen& screen);
    ~View();
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    void update(const Game& game, const std::vector<Happening>& happenings, float dt);
    void draw(const Game& game);

private:
    struct Particle {  // positions in pixels
        float x, y, vx, vy, gravity, age, max_age, size;
        char32_t symbol;
        Color color;
    };
    struct Pop {  // a word that floats up
        std::string text;
        float x, y, age, size;
        Color color;
    };
    struct Placed {  // how a sprite is put on the screen
        Vector2 at;            // its middle
        float size;            // of a character
        float turned = 0;      // degrees
        bool left = false;     // looks to the left
        float wiggle = 0;      // how far the tail swings, in pixels
        float phase = 0;       // of the wiggle
        float sway = 0;        // how far the lower rows swing sideways
        float dim = 0;         // 0 = full colour, 1 = the colour of deep water
        float squash = 1;      // times as wide
    };
    struct Lamp { float x, y, radius; Color color; };  // lights up the water around it

    float rnd(float low, float high);
    void letter(char32_t symbol, float x, float y, float size, Color color);  // around its middle
    float surface(float x) const;  // where the waves are, in pixels
    void load_letters();
    void splash(float x, int count, Color color);
    void draw_sprite(const Sprite& sprite, const Placed& placed);
    void draw_creature(const Creature& creature, Vector2 at, bool hooked);
    void draw_sea(const Game& game);
    void draw_ground();
    void draw_line(const Fisher& fisher, const Game& game);
    void draw_boat(net::PlayerId id, const Fisher& fisher, const Game& game);
    void draw_labels(net::PlayerId id, const Fisher& fisher, const Game& game);
    void draw_top(const Game& game);
    void draw_round_text(const Game& game);

    Screen& screen_;
    RenderTexture2D letters_;  // every character the sea is made of, next to each other
    Shader sea_;
    std::mt19937 rng_{std::random_device{}()};
    std::vector<Particle> particles_;
    std::vector<Pop> pops_;
    std::map<net::PlayerId, float> landed_;  // when somebody last got something
    std::map<net::PlayerId, std::vector<Kind>> piles_;  // what lies in the boats
    float time_ = 0, shake_ = 0, bubble_timer_ = 0;
    float gold_ = 0;           // 0 to 1: the sea glows while the golden fish is there
    float gold_banner_ = 99;   // seconds since it came
};

}  // namespace hook_hope
