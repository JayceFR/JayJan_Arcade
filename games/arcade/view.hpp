#pragma once
// Draws what's between the games: the lobby, the voting and the title card of the game
// that won. Games draw themselves.

#include <string>
#include <vector>

#include "minigame.hpp"
#include "party.hpp"
#include "screen.hpp"

namespace arcade {

class View {
public:
    View(Screen& screen, std::vector<const GameInfo*> games, std::string join_url);

    void draw(const Party& party, float dt);
    // The same without starting and showing the picture, for when something is drawn over it.
    void draw_inside(const Party& party, float dt);

private:
    void draw_lobby(const Party& party);
    void draw_voting(const Party& party);
    void draw_card(const Party& party, int game, float x, float slot, bool leading);
    void draw_chosen(const Party& party);
    // Draws the art as big as fits in this box. `shown` (0 to 1) is how many of its
    // characters are there already.
    void draw_art(const GameInfo& game, Rectangle box, float shown);

    Screen& screen_;
    std::vector<const GameInfo*> games_;
    std::string join_url_;
    float time_ = 0;
};

}  // namespace arcade
