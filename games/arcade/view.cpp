#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "characters.hpp"

namespace arcade {
namespace {

constexpr float kWidth = Screen::kWidth;

std::string wins_text(int wins) { return std::to_string(wins) + (wins == 1 ? " WIN" : " WINS"); }

}  // namespace

View::View(Screen& screen, std::vector<const GameInfo*> games, std::string join_url)
    : screen_(screen), games_(std::move(games)), join_url_(std::move(join_url)) {}

void View::draw(const Party& party, float dt) {
    screen_.begin();
    draw_inside(party, dt);
    screen_.end();
}

void View::draw_inside(const Party& party, float dt) {
    time_ += dt;
    screen_.sky(time_);
    switch (party.phase()) {
        case Phase::Lobby: draw_lobby(party); break;
        case Phase::Voting: draw_voting(party); break;
        case Phase::Chosen: draw_chosen(party); break;
        case Phase::Playing: break;  // the game draws itself
    }
}

// ---- lobby ----------------------------------------------------------------------

void View::draw_lobby(const Party& party) {
    screen_.centered("J A Y J A N   A R C A D E", 45, 64, kMint);
    screen_.centered("Join on your phone:  " + join_url_, 145, 34, WHITE);

    int most_wins = 1;  // nobody leads with 0
    for (const auto& [id, member] : party.members()) most_wins = std::max(most_wins, member.wins);

    // Eight places, each with a big version of the character
    constexpr float slot = 150, line = 32;
    float x = (kWidth - slot * Party::kMaxPlayers) / 2 + slot / 2;
    for (const auto& [id, member] : party.members()) {
        const Design& design = kDesigns[static_cast<std::size_t>(member.look.design)];
        const Hat& hat = kHats[static_cast<std::size_t>(member.look.hat)];
        const Color color = neon(member.look.color);
        const bool leads = member.wins == most_wins;
        screen_.turned(wins_text(member.wins), x, 268, 0, leads ? 30 : 24, leads ? kGold : Fade(WHITE, 0.55f));

        const float top = 325 + 5 * std::sin(time_ * 3 + x);  // everyone bobs a little
        screen_.turned(hat.art.empty() ? design.top : hat.art, x, top, 0, 34, color);
        screen_.turned(design.face, x, top + line, 0, 34, mix(color, WHITE, 0.6f));
        screen_.turned(design.torso, x, top + line * 2, 0, 34, color);
        screen_.turned(U" / \\ ", x, top + line * 3, 0, 34, color);
        screen_.turned(member.look.name, x, 470, 0, 22, color);
        if (party.host() == id) screen_.turned("HOST", x, 496, 0, 18, kGold);
        x += slot;
    }
    for (std::size_t i = party.members().size(); i < Party::kMaxPlayers; ++i) {
        screen_.turned("+", x, 375, 0, 40, Fade(WHITE, 0.15f));
        x += slot;
    }

    const auto host = party.host();
    screen_.centered(host ? to_utf8(party.members().at(*host).look.name) + ", press START when everyone is in"
                          : "The first phone to join is the host",
                     570, 28, kGold);
    screen_.centered("Laptop: K keyboard player   ENTER start without phones   M sound   F11 fullscreen", 685, 14, GRAY);
}

// ---- voting ---------------------------------------------------------------------

void View::draw_voting(const Party& party) {
    screen_.centered("WHAT DO WE PLAY?", 28, 60, kMint);

    const float left = std::max(0.0f, party.vote_time_left());
    const bool hurry = left < 5;
    screen_.centered(std::to_string(static_cast<int>(std::ceil(left))), 98, hurry ? 72 : 60,
                     hurry ? Color{255, 90, 70, 255} : kGold);

    const int count = static_cast<int>(games_.size());
    int most = 1;
    for (int i = 0; i < count; ++i) most = std::max(most, party.votes_for(i));
    const float slot = std::min(620.0f, kWidth / static_cast<float>(count));
    for (int i = 0; i < count; ++i) {
        const float x = kWidth / 2 + (static_cast<float>(i) - static_cast<float>(count - 1) / 2) * slot;
        draw_card(party, i, x, slot, party.votes_for(i) == most);
    }

    std::string thinking;
    for (const auto& [id, member] : party.members()) {
        if (!member.vote) thinking += (thinking.empty() ? "" : ", ") + to_utf8(member.look.name);
    }
    screen_.centered(thinking.empty() ? "Everyone has voted!" : "Still thinking: " + thinking, 645, 20,
                     thinking.empty() ? kMint : Fade(WHITE, 0.6f));
    // The time left as a bar that gets shorter
    const auto bar = static_cast<std::size_t>(std::ceil(left / Party::kVoteSeconds * 90));
    screen_.centered(std::string(bar, '='), 684, 20, hurry ? Color{255, 90, 70, 255} : kGold);
}

void View::draw_card(const Party& party, int game, float x, float slot, bool leading) {
    const GameInfo& info = *games_[static_cast<std::size_t>(game)];
    const Color color = neon(info.color);

    // A frame made of characters
    const int columns = static_cast<int>((slot - 30) / MeasureTextEx(screen_.font(), "-", 16, 0).x) - 2;  // the more games, the narrower
    constexpr int rows = 26;
    constexpr float top = 185;
    const std::string edge = "+" + std::string(static_cast<std::size_t>(columns), '-') + "+";
    const std::string side = "|" + std::string(static_cast<std::size_t>(columns), ' ') + "|";
    const Color frame = Fade(color, leading ? 0.7f + 0.3f * std::sin(time_ * 6) : 0.3f);
    for (int row = 0; row <= rows; ++row) {
        screen_.turned(row == 0 || row == rows ? edge : side, x, top + 17 * static_cast<float>(row), 0, 16, frame);
    }

    draw_art(info, {x - slot / 2 + 40, top + 14, slot - 80, 185}, 1);
    const float name_size = std::min(46.0f, (slot - 50) / MeasureTextEx(screen_.font(), std::string(info.name).c_str(), 1, 0).x);
    screen_.turned(std::string(info.name), x, 418, 0, name_size, leading ? mix(color, WHITE, 0.4f) : color);
    const float goal_size = std::min(17.0f, (slot - 60) / MeasureTextEx(screen_.font(), std::string(info.goal).c_str(), 1, 0).x);
    screen_.turned(std::string(info.goal), x, 460, 0, goal_size, Fade(WHITE, 0.75f));

    // Everyone who votes for it stands here
    const float step = std::min(67.0f, (slot - 40) / static_cast<float>(std::max(1, party.votes_for(game))));
    float px = x - step * static_cast<float>(party.votes_for(game) - 1) / 2;
    for (const auto& [id, member] : party.members()) {
        if (member.vote != game) continue;
        const Design& design = kDesigns[static_cast<std::size_t>(member.look.design)];
        const Hat& hat = kHats[static_cast<std::size_t>(member.look.hat)];
        const Color c = neon(member.look.color);
        const float y = 515 + 3 * std::sin(time_ * 5 + px);
        screen_.turned(hat.art.empty() ? design.top : hat.art, px, y, 0, 22, c);
        screen_.turned(design.face, px, y + 21, 0, 22, mix(c, WHITE, 0.6f));
        screen_.turned(member.look.name, px, 575, 0, 13, c);
        px += step;
    }
}

// ---- the game that won ----------------------------------------------------------------

void View::draw_chosen(const Party& party) {
    const GameInfo& info = *games_[static_cast<std::size_t>(party.chosen())];
    const Color color = neon(info.color);
    const float t = party.phase_time();

    draw_art(info, {40, 50, kWidth - 80, 410}, t / 0.7f);  // fills in, character by character
    if (party.tied()) screen_.centered("It's a tie! Luck decides", 22, 24, Fade(WHITE, 0.7f));
    if (t < 0.5f) return;
    const float size = 120 + 80 * std::max(0.0f, 1 - (t - 0.5f) / 0.2f);  // slams into place
    screen_.turned(std::string(info.name), kWidth / 2, 530, 0, size, mix(WHITE, color, (t - 0.5f) * 2));
    screen_.centered(std::string(info.goal), 610, 28, WHITE);
    screen_.centered(std::string(info.controls), 655, 24, kGold);
}

void View::draw_art(const GameInfo& game, Rectangle box, float shown) {
    const auto rows = static_cast<float>(game.art.size()), columns = static_cast<float>(game.art.front().size());
    const float letter = MeasureTextEx(screen_.font(), "M", 100, 0).x / 100;  // width, for size 1
    const float size = std::min(box.width / (columns * letter), box.height / (rows * 0.95f));
    const Vector2 cell = {size * letter, size * 0.95f};
    const float left = box.x + (box.width - cell.x * columns) / 2;
    const float top = box.y + (box.height - cell.y * rows) / 2;

    for (std::size_t row = 0; row < game.art.size(); ++row) {
        const std::string_view line = game.art[row];
        for (std::size_t column = 0; column < line.size(); ++column) {
            const float random = hash2(static_cast<int>(column), static_cast<int>(row));
            if (line[column] == ' ' || random > shown) continue;
            const int color = game.art_colors.empty() ? game.color : game.art_colors[row][column] - '0';
            const float shimmer = 0.15f + 0.15f * std::sin(time_ * 3 + random * 20);
            DrawTextCodepoint(screen_.font(), line[column],
                              {left + cell.x * static_cast<float>(column), top + cell.y * static_cast<float>(row)},
                              size, mix(neon(color), WHITE, shimmer));
        }
    }
}

}  // namespace arcade
