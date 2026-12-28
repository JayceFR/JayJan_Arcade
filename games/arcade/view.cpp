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
    : screen_(screen), games_(std::move(games)), join_url_(std::move(join_url)), qr_(qr::encode(join_url_)), logo_(screen) {}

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
    logo_.draw_still(kWidth / 2, 20, 12.5f, time_);
    draw_join(192, 214);

    int most_wins = 1;  // nobody leads with 0
    for (const auto& [id, member] : party.members()) most_wins = std::max(most_wins, member.wins);
    std::erase_if(joined_, [&](const auto& entry) { return !party.members().contains(entry.first); });

    // Eight places in two rows, each with a big version of the character
    constexpr float left = 372, slot = 218, top = 212, row = 172;
    std::size_t place = 0;
    for (const auto& [id, member] : party.members()) {
        joined_.try_emplace(id, time_);
        draw_member(party, id, member, left + slot * (static_cast<float>(place % 4) + 0.5f), top + row * static_cast<float>(place / 4), member.wins == most_wins);
        ++place;
    }
    for (std::size_t i = place; i < Party::kMaxPlayers; ++i) {  // free places: the outline of somebody
        const float x = left + slot * (static_cast<float>(i % 4) + 0.5f), y = top + row * static_cast<float>(i / 4) + 42;
        const Color faint = Fade({150, 160, 255, 255}, 0.16f);
        constexpr float line = 28;
        screen_.turned(" ... ", x, y, 0, 30, faint);
        screen_.turned("(? ?)", x, y + line, 0, 30, faint);
        screen_.turned("/:::\\", x, y + line * 2, 0, 30, faint);
        screen_.turned(" / \\ ", x, y + line * 3, 0, 30, faint);
        if (i == place && std::fmod(time_, 1.0f) < 0.6f) screen_.turned("YOU?", x, y + line * 3 + 36, 0, 20, Fade(kMint, 0.8f));
    }

    const auto host = party.host();
    const float pulse = 0.75f + 0.25f * std::sin(time_ * 4);
    if (host) {
        screen_.turned(">>  " + to_utf8(party.members().at(*host).look.name) + ", press START when everyone is in  <<", left + 2 * slot, 598, 0, 24, Fade(kGold, pulse));
    } else {
        screen_.turned("Scan the code. The first one in is the host!", left + 2 * slot, 598, 0, 24, Fade(kGold, pulse));
    }
    draw_ticker(642);
    screen_.centered("Laptop: K keyboard player   ENTER start without phones   M sound   F11 fullscreen", 696, 13, GRAY);
}

// How to get in: the QR code and the address. It's made of half blocks, two squares of the
// code in every character, the way terminals show them.
void View::draw_join(float middle_x, float top) {
    const bool blink = std::fmod(time_, 1.0f) < 0.5f;
    screen_.turned(blink ? "> SCAN TO JOIN <" : ">  SCAN TO JOIN  <", middle_x, top + 12, 0, 24, kGold);
    float below = top + 44;
    if (!qr_.empty()) {
        constexpr float square = 8;   // pixels
        constexpr int edge = 4;       // empty squares all around: scanners need them
        const int across = qr_.size + 2 * edge;
        const Font& font = screen_.font();
        const float size = square * static_cast<float>(font.baseSize) / static_cast<float>(GetGlyphInfo(font, U'█').advanceX);
        const float left = middle_x - square * static_cast<float>(across) / 2;
        // Dark on light, as on paper: many phones can't read it the other way round
        const auto light = [&](int x, int y) {
            x -= edge;
            y -= edge;
            return x < 0 || y < 0 || x >= qr_.size || y >= qr_.size || !qr_.dark(x, y);
        };
        for (int y = 0; y < across; y += 2) {
            for (int x = 0; x < across; ++x) {
                const Vector2 at = {left + square * static_cast<float>(x), below + square * static_cast<float>(y)};
                const bool upper = light(x, y), lower = light(x, y + 1);
                DrawTextCodepoint(font, U'█', at, size, {4, 4, 9, 255});  // or the sky would shine through
                if (upper || lower) DrawTextCodepoint(font, upper && lower ? U'█' : upper ? U'▀' : U'▄', at, size, {240, 240, 255, 255});
            }
        }
        below += square * static_cast<float>(across + 1) + 14;
    }
    screen_.turned(join_url_, middle_x, below + 6, 0, qr_.empty() ? 16 : 20, WHITE);
    screen_.turned("on the same Wi-Fi as this laptop", middle_x, below + 30, 0, 14, GRAY);
}

void View::draw_member(const Party& party, net::PlayerId id, const Member& member, float x, float top, bool leads) {
    const Design& design = kDesigns[static_cast<std::size_t>(member.look.design)];
    const Hat& hat = kHats[static_cast<std::size_t>(member.look.hat)];
    const Color color = neon(member.look.color);
    constexpr float size = 30, line = 28;

    // New here: drops in from above, and stars fly
    const float here = time_ - joined_[id];
    const float drop = here < 0.35f ? 1 - here / 0.35f : 0;
    if (here > 0.3f && here < 0.9f) {
        const float age = (here - 0.3f) / 0.6f;
        for (int i = 0; i < 12; ++i) {
            const float angle = static_cast<float>(i) * 2 * PI / 12;
            screen_.turned(i % 2 ? "*" : "+", x + std::cos(angle) * 110 * age, top + 90 + std::sin(angle) * 80 * age, 0, 24, Fade(color, 1 - age));
        }
    }
    // Everyone bobs a little, and now and then somebody jumps
    const float turn = std::fmod(time_ * 0.3f + hash2(static_cast<int>(id), 7), 1.0f);
    const float jump = turn < 0.08f ? 16 * std::sin(turn / 0.08f * PI) : 0;
    const float y = top + 42 + 4 * std::sin(time_ * 3 + x) - jump - 260 * drop * drop;

    screen_.turned(leads ? "✦ " + wins_text(member.wins) + " ✦" : wins_text(member.wins), x, top + 12, 0, leads ? 22 : 18, leads ? kGold : Fade(WHITE, 0.5f));
    screen_.turned(hat.art.empty() ? design.top : hat.art, x, y, 0, size, color);
    screen_.turned(design.face, x, y + line, 0, size, mix(color, WHITE, 0.6f));
    screen_.turned(design.torso, x, y + line * 2, 0, size, color);
    screen_.turned(jump > 0 ? U" | | " : U" / \\ ", x, y + line * 3, 0, size, color);
    screen_.turned("‾‾‾‾‾‾‾", x, top + 42 + line * 3 + 26, 0, 22, Fade(color, 0.35f));  // something to stand on
    screen_.turned(member.look.name, x, top + 158, 0, 20, color);
    if (party.host() == id) screen_.turned("HOST", x - 78, top + 52, -14, 15, kGold);  // like a sticker
}

// A line of news that runs from right to left for ever.
void View::draw_ticker(float y) {
    struct Piece {
        std::string text;
        Color color;
    };
    std::vector<Piece> pieces = {{"NOW PLAYING:   ", WHITE}};
    for (const GameInfo* game : games_) {
        pieces.push_back({std::string(game->name), neon(game->color)});
        pieces.push_back({"   *   ", Fade(WHITE, 0.5f)});
    }
    pieces.push_back({"UP TO 8 PLAYERS   *   WIN A ROUND, GET A WIN   *   YOUR PHONE IS THE CONTROLLER   *   ", Fade(WHITE, 0.75f)});

    constexpr float size = 20;
    float total = 0;
    for (const Piece& piece : pieces) total += MeasureTextEx(screen_.font(), piece.text.c_str(), size, 0).x;
    const std::string rule(200, '=');  // more than fits, so it reaches both edges
    screen_.text(rule, 0, y - 15, 13, Fade(kMint, 0.3f));
    screen_.text(rule, 0, y + 24, 13, Fade(kMint, 0.3f));
    for (float x = -std::fmod(time_ * 70, total); x < kWidth; ) {
        for (const Piece& piece : pieces) {
            const float width = MeasureTextEx(screen_.font(), piece.text.c_str(), size, 0).x;
            if (x + width > 0 && x < kWidth) screen_.text(piece.text, x, y, size, piece.color);
            x += width;
        }
    }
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

    draw_art(info, {x - slot / 2 + 24, top + 14, slot - 48, 185}, 1);
    const float name_size = std::min(46.0f, (slot - 50) / MeasureTextEx(screen_.font(), std::string(info.name).c_str(), 1, 0).x);
    screen_.turned(std::string(info.name), x, 418, 0, name_size, leading ? mix(color, WHITE, 0.4f) : color);
    // With many games there's only room for the goal on two lines
    std::vector<std::string> lines = {std::string(info.goal)};
    auto fitting = [&] {
        float size = 17;
        for (const std::string& line : lines) size = std::min(size, (slot - 50) / MeasureTextEx(screen_.font(), line.c_str(), 1, 0).x);
        return size;
    };
    if (fitting() < 13) {
        std::size_t space = info.goal.find(' ', info.goal.size() / 2);
        if (space == std::string_view::npos) space = info.goal.rfind(' ');
        if (space != std::string_view::npos) lines = {std::string(info.goal.substr(0, space)), std::string(info.goal.substr(space + 1))};
    }
    float y_goal = lines.size() == 1 ? 460.0f : 452.0f;
    for (const std::string& line : lines) {
        screen_.turned(line, x, y_goal, 0, fitting(), Fade(WHITE, 0.75f));
        y_goal += 18;
    }

    // Everyone who votes for it stands here, in two rows when it gets full
    const int votes = party.votes_for(game);
    const int per_row = slot > 67 * static_cast<float>(votes) + 40 ? std::max(1, votes) : 4;
    const bool two_rows = votes > per_row;
    const float size = std::min(22.0f, two_rows || per_row == 4 ? (slot - 40) / 4 / 3.3f : 22.0f);
    const float step = std::min(67.0f, 3.3f * size);
    int place = 0;
    for (const auto& [id, member] : party.members()) {
        if (member.vote != game) continue;
        const int row = place / per_row, in_row = std::min(per_row, votes - row * per_row);
        const float px = x + (static_cast<float>(place % per_row) - static_cast<float>(in_row - 1) / 2) * step;
        const Design& design = kDesigns[static_cast<std::size_t>(member.look.design)];
        const Hat& hat = kHats[static_cast<std::size_t>(member.look.hat)];
        const Color c = neon(member.look.color);
        const float y = (two_rows ? 502 + 64 * static_cast<float>(row) : 515) + 3 * std::sin(time_ * 5 + px);
        const float name_width = MeasureTextEx(screen_.font(), to_utf8(member.look.name).c_str(), 1, 0).x;
        screen_.turned(hat.art.empty() ? design.top : hat.art, px, y, 0, size, c);
        screen_.turned(design.face, px, y + size * 0.95f, 0, size, mix(c, WHITE, 0.6f));
        screen_.turned(member.look.name, px, y + size * 0.95f + 24, 0, std::min(13.0f, (step - 5) / std::max(name_width, 0.1f)), c);
        ++place;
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
