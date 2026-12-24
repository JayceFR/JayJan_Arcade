#include "view.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include "characters.hpp"

namespace crater {

namespace {

constexpr float kCell = 4;  // one terrain cell is 4 x 4 pixels
constexpr int kWidth = Screen::kWidth, kHeight = Screen::kHeight;
static_assert(Terrain::kWidth * kCell == kWidth && Terrain::kHeight * kCell == kHeight);

constexpr Color kHeartRed = {255, 60, 90, 255};

// Text on the battlefield sits on a grid of 8 x 12 pixels: 2 x 3 terrain cells.
constexpr int kTextW = 2, kTextH = 3;
constexpr float kTextSize = 13;

// Every symbol always has the same colour.
Color symbol_color(char symbol) { return neon(symbol * 7 % 8); }

}  // namespace

View::View(Screen& screen) : screen_(screen), terrain_picture_(LoadRenderTexture(kWidth, kHeight)) {}

View::~View() { UnloadRenderTexture(terrain_picture_); }

void View::paint_terrain(const Terrain& terrain) {
    // How many of the cells under one character are solid, and which symbol they are
    struct Block {
        int solid = 0, top = 0, bottom = 0;
        char symbol = Terrain::kEmpty;
    };
    auto look = [&terrain](int column, int row) {
        Block block;
        for (int y = 0; y < kTextH; ++y) {
            for (int x = 0; x < kTextW; ++x) {
                const char symbol = terrain.at(column * kTextW + x, row * kTextH + y);
                if (symbol == Terrain::kEmpty) continue;
                block.symbol = symbol;
                ++block.solid;
                if (y == 0) ++block.top;
                if (y == kTextH - 1) ++block.bottom;
            }
        }
        return block;
    };
    constexpr int kHalf = kTextW * kTextH / 2;

    BeginTextureMode(terrain_picture_);
    ClearBackground(BLANK);
    for (int row = 0; row < Terrain::kHeight / kTextH; ++row) {
        for (int column = 0; column < Terrain::kWidth / kTextW; ++column) {
            const Block block = look(column, row);
            if (block.solid == 0) continue;
            const Color neon = symbol_color(block.symbol);
            char ch = block.symbol;
            Color color = mix({6, 6, 14, 255}, neon, 0.4f + 0.25f * hash2(column, row));  // inside

            if (block.solid < kHalf) {  // barely touched: a small mark on the right side
                ch = block.bottom > block.top ? '.' : block.top > block.bottom ? '\'' : ':';
                color = neon;
            } else if (look(column - 1, row).solid < kHalf || look(column + 1, row).solid < kHalf ||
                       look(column, row - 1).solid < kHalf || look(column, row + 1).solid < kHalf) {
                color = mix(neon, WHITE, 0.35f);  // the outline glows
            }
            DrawTextCodepoint(screen_.font(), ch,
                              {static_cast<float>(column * kTextW) * kCell, static_cast<float>(row * kTextH) * kCell - 1},
                              kTextSize, color);
        }
    }
    EndTextureMode();
    painted_version_ = terrain.version();
}

void View::draw_player(const Player& player) {
    if (player.safe > 0 && std::fmod(time_, 0.16f) < 0.07f) return;  // blinks after a hit

    const Tank& tank = player.tank;
    const Design& design = kDesigns[static_cast<std::size_t>(player.look.design)];
    const Hat& hat = kHats[static_cast<std::size_t>(player.look.hat)];
    const Color color = neon(player.look.color);
    const float cx = tank.x * kCell, cy = tank.y * kCell;
    const float radius = Tank::kRadius * kCell;  // 11 pixels
    const float turn = std::atan2(tank.up_x, -tank.up_y) * RAD2DEG;  // 0 = upright

    // The same character as in the other games, on treads: hat or ears, face, treads.
    // All turned with the surface.
    auto part = [&](std::u32string_view text, float up, float size, Color c) {
        screen_.turned(text, cx + tank.up_x * up, cy + tank.up_y * up, turn, size, c);
    };
    constexpr std::array<std::u32string_view, 3> treads = {U"(o0O)", U"(0Oo)", U"(Oo0)"};  // rolling
    const auto frame = static_cast<std::size_t>(static_cast<int>(std::floor(tank.driven / 1.5f)) % 3 + 3) % 3;
    part(treads[frame], -5, 14, color);
    part(hat.art.empty() ? design.top : hat.art, 20, 13, color);
    part(design.face, 8, 14, mix(color, WHITE, 0.7f));

    // Cannon: where the player aims, or forwards
    const float pull = std::hypot(tank.aim_x, tank.aim_y);
    const bool aiming = pull > 0.1f;
    const float forwards = static_cast<float>(tank.facing);
    const float dx = aiming ? tank.aim_x / pull : -tank.up_y * forwards;
    const float dy = aiming ? tank.aim_y / pull : tank.up_x * forwards;
    screen_.turned("=", cx + dx * (radius + 13), cy + dy * (radius + 13), std::atan2(dy, dx) * RAD2DEG, 17,
                player.shots == 0 ? Fade(color, 0.3f) : mix(color, WHITE, tank.armed ? 0.7f : 0.0f));
    if (aiming) draw_aim(tank, color);

    // Name, hearts and shots, on the side away from the ground
    // (and always inside the screen)
    const float lx = std::clamp(cx + tank.up_x * (radius + 40), 34.0f, kWidth - 34.0f);
    const float ly = std::clamp(cy + tank.up_y * (radius + 32), 16.0f, kHeight - 16.0f);
    screen_.turned(player.look.name, lx, ly - 7, 0, 13, mix(color, WHITE, 0.3f));
    for (int i = 0; i < rules::kHearts; ++i) {
        screen_.turned("♥", lx - 24 + 9 * static_cast<float>(i), ly + 6, 0, 14,
                    i < player.hearts ? kHeartRed : Fade(kHeartRed, 0.2f));
    }
    for (int i = 0; i < rules::kShots; ++i) {
        screen_.turned("!", lx + 8 + 7 * static_cast<float>(i), ly + 6, 0, 13,
                    i < player.shots ? kGold : Fade(kGold, 0.2f));
    }
}

// Dots along the path the rocket will really take. Short and dim while aiming, long
// and bright once the stick is all the way out.
void View::draw_aim(const Tank& tank, Color color) {
    const float pull = std::hypot(tank.aim_x, tank.aim_y);
    const Rocket start = Battle::launch(tank, tank.aim_x / pull, tank.aim_y / pull);
    const bool ready = tank.armed;
    const int dots = ready ? 14 : 2 + static_cast<int>(pull * 6);
    for (int i = 0; i < dots; ++i) {
        const float t = 0.07f + 0.025f * static_cast<float>(i);
        const float x = start.x + start.vx * t;
        const float y = start.y + start.vy * t + Rocket::kGravity * t * t / 2;
        const float fade = 1 - static_cast<float>(i) / static_cast<float>(dots + 3);
        const bool last = i == dots - 1;
        screen_.turned(last ? (ready ? "X" : "x") : ready ? "*" : "·", x * kCell, y * kCell, 0, last ? 18 : 15,
                    ready ? Fade(mix(color, WHITE, 0.6f), fade) : Fade(color, 0.6f * fade));
    }
}

void View::draw_rocket(const Rocket& rocket) {
    const float angle = std::atan2(rocket.vy, rocket.vx) * RAD2DEG;
    screen_.turned("=>", rocket.x * kCell, rocket.y * kCell, angle, 18, WHITE);
}

// A bubbling sea of characters, from this row down.
void View::draw_lava(float row) {
    constexpr std::string_view deep = "~=%#&@";
    constexpr float w = 10, h = 14;
    const float top = row * kCell;
    for (int x = 0; x < kWidth / static_cast<int>(w); ++x) {
        const float fx = static_cast<float>(x);
        const float wave = top + 5 * std::sin(fx * 0.25f + time_ * 2) + 3 * std::sin(fx * 0.6f - time_ * 3);
        screen_.text(x % 2 ? "~" : "^", fx * w, wave - h, 18, {255, 235, 130, 255});  // glowing surface
        for (int i = 0; wave + static_cast<float>(i) * h < kHeight; ++i) {
            const float fi = static_cast<float>(i);
            const float boil = 0.5f + 0.25f * (std::sin(fx * 0.3f + fi * 0.5f - time_ * 1.5f) +
                                               std::sin(fx * 0.17f - fi * 0.8f + time_ * 1.1f));
            const char ch = deep[static_cast<std::size_t>(std::clamp(boil, 0.0f, 0.99f) * 6)];
            const Color color = mix({120, 10, 20, 255}, {255, 150, 40, 255}, boil - fi * 0.03f);
            DrawTextCodepoint(screen_.font(), ch, {fx * w, wave + fi * h}, 16, color);
        }
    }
}

// ---- effects ----------------------------------------------------------------------

float View::rnd(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(rng_);
}

void View::explode(const Exploded& explosion) {
    shake_ = std::min(0.5f, shake_ + 0.3f);
    const float cx = explosion.x * kCell, cy = explosion.y * kCell;

    // The ground that was hit flies off as the characters it was made of
    for (const auto& chunk : explosion.chunks) {
        const float x = chunk.x * kCell, y = chunk.y * kCell;
        particles_.push_back({x, y, (x - cx) * rnd(4, 11) + rnd(-60, 60), (y - cy) * rnd(4, 11) - rnd(40, 200),
                              600, 0, rnd(0.6f, 1.3f), rnd(-500, 500), chunk.symbol, symbol_color(chunk.symbol)});
    }
    burst(cx, cy, 46, 330, "*#@%&+x", {255, 240, 160, 255}, {255, 70, 40, 255});
}

// Characters flying out in all directions, gone quickly. Slow ones get the inner colour.
void View::burst(float x, float y, int count, float speed, std::string_view symbols, Color inner, Color outer) {
    for (int i = 0; i < count; ++i) {
        const float angle = rnd(0, 2 * PI), fast = rnd(0.1f, 1);
        const auto symbol = static_cast<std::size_t>(rnd(0, static_cast<float>(symbols.size()) - 0.01f));
        particles_.push_back({x, y, std::cos(angle) * fast * speed, std::sin(angle) * fast * speed, 0, 0,
                              rnd(0.2f, 0.5f), 0, symbols[symbol], mix(inner, outer, fast)});
    }
}

void View::update(const Battle& battle, const std::vector<Happening>& happenings, float dt) {
    time_ += dt;
    shake_ = std::max(0.0f, shake_ - dt);
    for (const Happening& happening : happenings) {
        if (const auto* explosion = std::get_if<Exploded>(&happening)) explode(*explosion);
        if (const auto* died = std::get_if<Died>(&happening); died && battle.players().contains(died->id)) {
            const Color color = neon(battle.players().at(died->id).look.color);
            burst(died->x * kCell, died->y * kCell, 90, 420, "xoO0_()=", WHITE, color);
            shake_ = 0.5f;
        }
    }
    // Fireworks for the winner
    if (battle.phase() == Phase::Winner && battle.winner() && rnd(0, 1) < dt * 4) {
        const Color color = neon(static_cast<int>(rnd(0, 7.99f)));
        burst(rnd(150, kWidth - 150), rnd(80, 400), 60, 360, "*+x.o", WHITE, color);
    }

    smoke_timer_ += dt;
    if (smoke_timer_ > 0.015f) {
        smoke_timer_ = 0;
        for (const Rocket& r : battle.rockets()) {
            particles_.push_back({r.x * kCell - r.vx * 0.05f, r.y * kCell - r.vy * 0.05f, rnd(-15, 15), rnd(-15, 15), 0,
                                  0, rnd(0.25f, 0.5f), 0, "*+:."[static_cast<std::size_t>(rnd(0, 3.99f))],
                                  {255, 190, 90, 255}});
        }
    }

    for (Particle& p : particles_) {
        p.vy += p.gravity * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.age += dt;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.max_age; });
}

// ---- putting it on screen ----------------------------------------------------------

Vector2 View::mouse_in_cells() const {
    const Rectangle area = screen_.area();
    const Vector2 mouse = GetMousePosition();
    return {(mouse.x - area.x) / area.width * Terrain::kWidth,
            (mouse.y - area.y) / area.height * Terrain::kHeight};
}

void View::draw_round_text(const Battle& battle) {
    const float t = battle.phase_time();
    switch (battle.phase()) {
        case Phase::Countdown: {
            const float left = rules::kCountdownSeconds - t;
            const int number = std::max(1, static_cast<int>(std::ceil(left)));
            const float age = static_cast<float>(number) - left;  // 0 to 1 while this number shows
            const float size = 360 - 140 * age;
            screen_.centered(std::to_string(number), kHeight / 2.0f - size / 2, size, Fade(kGold, 1 - 0.7f * age));
            break;
        }
        case Phase::Playing:
            if (t < 0.8f) screen_.centered("GO!", 250, 200, Fade(kMint, 1 - t / 0.8f));
            if (t > rules::kLavaDelay && t < rules::kLavaDelay + 3 && std::fmod(t, 0.5f) < 0.35f) {
                screen_.centered("THE LAVA IS RISING", 60, 50, {255, 120, 40, 255});
            }
            break;
        case Phase::Winner:
        case Phase::Over:
            if (battle.winner()) {
                const Look& look = battle.players().at(*battle.winner()).look;
                screen_.centered(to_utf8(look.name) + " WINS!", 270, 110, neon(look.color));
            } else {
                screen_.centered("NOBODY SURVIVED", 280, 90, {255, 120, 40, 255});
            }
            break;
    }
}

void View::draw(const Battle& battle) {
    if (battle.terrain().version() != painted_version_) paint_terrain(battle.terrain());

    screen_.begin();
    screen_.sky(time_);
    DrawTextureRec(terrain_picture_.texture, {0, 0, kWidth, -kHeight}, {0, 0}, WHITE);
    for (const auto& [id, player] : battle.players()) {
        if (player.alive) draw_player(player);
    }
    for (const Rocket& rocket : battle.rockets()) draw_rocket(rocket);
    draw_lava(battle.lava());
    for (const Particle& p : particles_) {
        const char text[2] = {p.symbol, 0};
        screen_.turned(text, p.x, p.y, p.spin * p.age, 15, Fade(p.color, 1 - p.age / p.max_age));
    }
    draw_round_text(battle);
    screen_.end({rnd(-1, 1) * shake_ * 22, rnd(-1, 1) * shake_ * 22});
}

}  // namespace crater
