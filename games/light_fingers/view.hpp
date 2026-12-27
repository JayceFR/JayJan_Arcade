#pragma once
// Draws the museum at night as a small 3D model with paper people in it, all of it
// made of characters like everything in the arcade.
// Reads the game, never changes it.
//
//   Room    the building: one 3D mesh, lit by the moon, the lanterns and the guards' torches.
//           It's never shown as it is: a shader turns it into a grid of characters
//   Papers  every cut-out picture: ASCII art on paper
//   View    puts it all together, with the names and numbers on top

#include <map>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "game.hpp"
#include "papers.hpp"
#include "room.hpp"
#include "screen.hpp"

namespace light_fingers {

class View {
public:
    View(Screen& screen, const Game& game);
    ~View();
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    void update(const Game& game, const std::vector<Happening>& happenings, float dt);
    void draw(const Game& game);

    Vec mouse_on_map() const;  // for the keyboard test player

private:
    struct Particle {  // positions in pixels
        float x, y, vx, vy, age, max_age;
        char symbol;
        Color color;
    };
    struct Ring {  // a noise
        Vec at;
        float age;
        Color color;
    };
    struct Pop {  // a word that floats up
        std::string text;
        float x, y, age;
        Color color;
    };
    struct Walker {  // how a paper figure moves
        Vec last;
        float walked = 0;  // tiles
        float side = 1;    // 1 = looks to the right, -1 = to the left, in between = turning
        float wants = 1;   // the side it turns to
    };
    // One upright piece of paper. They're drawn from back to front.
    struct Paper {
        Texture2D picture;
        Vec foot;
        float lift, width;
        float side = 1, tilt = 0;  // tilt in radians
        float taller = 1;
        Color tint = WHITE;
    };

    float rnd(float low, float high);
    Vector2 to_pixels(Vec at, float height = 0) const;
    void burst(Vec at, int count, float speed, std::string_view symbols, Color color);
    void pop(const std::string& text, Vec at, Color color);
    void step(Walker& walker, Vec at, float dt);

    Color lit(const Game& game, Vec at, float least) const;  // the light that falls on paper there
    void add_garden();
    void add_street(const Game& game);
    void add_exhibits(const Game& game);
    void add_hideout(const Game& game);
    void add_loot(const Game& game);
    void add_thieves(const Game& game);
    void add_guards(const Game& game);
    void draw_paper(const Paper& paper) const;
    struct Car {
        float x, way;  // way: 1 = to the right
        int look;
    };
    void draw_flat(Texture2D picture, Vec at, float width, float depth, Color color) const;  // on the floor
    void draw_room(const Game& game);    // into room_picture_, small and smooth
    void draw_scene(const Game& game);   // that as characters, and the papers in it
    void load_letters();
    void draw_labels(const Game& game);
    void draw_top(const Game& game);
    void draw_round_text(const Game& game);

    Screen& screen_;
    Papers papers_;
    Room room_;
    RenderTexture2D room_picture_;  // a few dots for every character
    RenderTexture2D letters_;       // all characters the room is made of, side by side
    Shader to_letters_;
    RenderTexture2D scene_;  // twice as big as the screen, which makes the edges smooth
    Camera3D camera_{};
    std::vector<Paper> stage_;
    std::vector<Particle> particles_;
    std::vector<Ring> rings_;
    std::vector<Pop> pops_;
    std::map<net::PlayerId, Walker> thieves_;
    std::vector<Walker> guards_;
    std::vector<Car> cars_;
    float next_car_ = 1;    // seconds
    float alarm_ = -1;      // seconds since the alarm went off, -1 = quiet
    float diamond_ = 10;    // seconds since the diamond appeared
    float time_ = 0, shake_ = 0;
    std::mt19937 rng_{std::random_device{}()};
};

}  // namespace light_fingers
