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
    const float left = std::max(0.0f, party.vote_time_left());
    const bool hurry = left < 5;
    const Color clock = hurry ? Color{255, 90, 70, 255} : kGold;
    screen_.centered("WHAT DO WE PLAY?", 18, 50, kMint);
    screen_.turned(std::to_string(static_cast<int>(std::ceil(left))), kWidth - 90, 46, 0, hurry ? 72 : 60, clock);

    // Up to three games next to each other, more of them in two rows
    const int count = static_cast<int>(games_.size());
    const int rows = count > 3 ? 2 : 1, per_row = (count + rows - 1) / rows;
    constexpr float top = 88, bottom = 640, gap = 16;
    const float width = std::min(440.0f, (kWidth - 40 - gap * static_cast<float>(per_row - 1)) / static_cast<float>(per_row));
    constexpr float height = (bottom - top - gap) / 2;
    const float first = (top + bottom - height * static_cast<float>(rows) - gap * static_cast<float>(rows - 1)) / 2;
    int most = 1;
    for (int i = 0; i < count; ++i) most = std::max(most, party.votes_for(i));
    for (int i = 0; i < count; ++i) {
        const int row = i / per_row, in_row = std::min(per_row, count - row * per_row);
        const float middle = kWidth / 2 + (static_cast<float>(i % per_row) - static_cast<float>(in_row - 1) / 2) * (width + gap);
        draw_card(party, i, {middle - width / 2, first + static_cast<float>(row) * (height + gap), width, height}, party.votes_for(i) == most);
    }

    std::string thinking;
    for (const auto& [id, member] : party.members()) {
        if (!member.vote) thinking += (thinking.empty() ? "" : ", ") + to_utf8(member.look.name);
    }
    screen_.centered(thinking.empty() ? "Everyone has voted!" : "Still thinking: " + thinking, 652, 20,
                     thinking.empty() ? kMint : Fade(WHITE, 0.6f));
    // The time left as a bar that gets shorter
    const auto bar = static_cast<std::size_t>(std::ceil(left / Party::kVoteSeconds * 90));
    screen_.centered(std::string(bar, '='), 686, 20, clock);
}

// From top to bottom: the art, the name, the goal, and everyone who votes for it.
void View::draw_card(const Party& party, int game, Rectangle box, bool leading) {
    const GameInfo& info = *games_[static_cast<std::size_t>(game)];
    const Color color = neon(info.color);
    const float x = box.x + box.width / 2;

    // A frame made of characters
    constexpr float kLine = 16;
    const float letter = MeasureTextEx(screen_.font(), "-", kLine, 0).x;
    const int columns = static_cast<int>(box.width / letter) - 2, lines = static_cast<int>(std::round(box.height / kLine));
    const std::string edge = "+" + std::string(static_cast<std::size_t>(columns), '-') + "+";
    const std::string side = "|" + std::string(static_cast<std::size_t>(columns), ' ') + "|";
    const Color frame = Fade(color, leading ? 0.7f + 0.3f * std::sin(time_ * 6) : 0.3f);
    for (int line = 0; line < lines; ++line) {
        screen_.turned(line == 0 || line == lines - 1 ? edge : side, x, box.y + kLine * (static_cast<float>(line) + 0.5f), 0, kLine, frame);
    }

    // As big as it can be, but never wider than the card
    auto fitting = [&](std::string_view text, float size) {
        return std::min(size, (box.width - 40) / MeasureTextEx(screen_.font(), std::string(text).c_str(), 1, 0).x);
    };
    draw_art(info, {box.x + 20, box.y + 16, box.width - 40, 122}, 1);
    screen_.turned(std::string(info.name), x, box.y + 158, 0, fitting(info.name, 34), leading ? mix(color, WHITE, 0.4f) : color);
    screen_.turned(std::string(info.goal), x, box.y + 184, 0, fitting(info.goal, 16), Fade(WHITE, 0.75f));

    const int votes = party.votes_for(game);
    const float step = std::min(62.0f, (box.width - 24) / static_cast<float>(std::max(1, votes)));
    const float size = std::min(18.0f, step / 3.3f);
    float px = x - step * static_cast<float>(votes - 1) / 2;
    for (const auto& [id, member] : party.members()) {
        if (member.vote != game) continue;
        const Design& design = kDesigns[static_cast<std::size_t>(member.look.design)];
        const Hat& hat = kHats[static_cast<std::size_t>(member.look.hat)];
        const Color c = neon(member.look.color);
        const float y = box.y + 207 + 2 * std::sin(time_ * 5 + px);
        const float name_width = MeasureTextEx(screen_.font(), to_utf8(member.look.name).c_str(), 1, 0).x;
        screen_.turned(hat.art.empty() ? design.top : hat.art, px, y, 0, size, c);
        screen_.turned(design.face, px, y + size * 0.95f, 0, size, mix(c, WHITE, 0.6f));
        screen_.turned(member.look.name, px, box.y + 243, 0, std::min(12.0f, (step - 5) / std::max(name_width, 0.1f)), c);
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
