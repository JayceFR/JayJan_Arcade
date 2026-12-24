#include "view.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include <rlgl.h>

namespace {

constexpr float kCell = 4;  // one terrain cell is 4 x 4 pixels
constexpr int kWidth = static_cast<int>(Terrain::kWidth * kCell);    // 1280
constexpr int kHeight = static_cast<int>(Terrain::kHeight * kCell);  // 720

constexpr std::array<Color, 8> kNeon = {{{255, 60, 172, 255}, {40, 230, 255, 255},
                                         {160, 255, 60, 255}, {255, 150, 30, 255},
                                         {170, 110, 255, 255}, {255, 235, 60, 255},
                                         {60, 140, 255, 255}, {240, 240, 255, 255}}};
constexpr std::array<const char*, 8> kFaces = {"o_o", "¬_¬", "×_×", "o.o",
                                               "O_O", "-=-", "°-°", "ò_ó"};

Color mix(Color a, Color b, float t) {
    auto lerp = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(static_cast<float>(x) + static_cast<float>(y - x) * t);
    };
    return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), 255};
}

// Text on the battlefield sits on a grid of 8 x 12 pixels: 2 x 3 terrain cells.
constexpr int kTextW = 2, kTextH = 3;
constexpr float kTextSize = 13;

// Every symbol always has the same colour.
Color symbol_color(char symbol) {
    return kNeon[static_cast<std::size_t>(symbol * 7 % 8)];
}

// A fixed "random" number in [0, 1] for each cell.
float hash2(int x, int y) {
    unsigned h = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>(h ^ (h >> 16)) / 4294967295.0f;
}

}  // namespace

View::View(std::string join_url) : join_url_(std::move(join_url)) {
    std::vector<int> codepoints;
    for (int c = 32; c < 127; ++c) codepoints.push_back(c);
    for (int c = 0xA0; c < 0x100; ++c) codepoints.push_back(c);
    font_ = LoadFontEx("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 64,
                       codepoints.data(), static_cast<int>(codepoints.size()));
    if (font_.texture.id == 0) font_ = GetFontDefault();
    SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
    scene_ = LoadRenderTexture(kWidth, kHeight);
    SetTextureFilter(scene_.texture, TEXTURE_FILTER_BILINEAR);
    terrain_picture_ = LoadRenderTexture(kWidth, kHeight);
}

View::~View() {
    UnloadRenderTexture(terrain_picture_);
    UnloadRenderTexture(scene_);
    UnloadFont(font_);
}

void View::draw_text(const std::string& text, float x, float y, float size, Color color) {
    DrawTextEx(font_, text.c_str(), {x, y}, size, 0, color);
}

void View::draw_turned(const char* text, float x, float y, float degrees, float size, Color color) {
    const Vector2 measure = MeasureTextEx(font_, text, size, 0);
    DrawTextPro(font_, text, {x, y}, {measure.x / 2, measure.y / 2}, degrees, size, 0, color);
}

// Faint drifting characters, so the background isn't empty but stays out of the way.
void View::draw_sky() {
    const float time = static_cast<float>(GetTime());
    constexpr std::string_view ramp = " .:-=+";
    for (int y = 0; y < kHeight / 16; ++y) {
        for (int x = 0; x < kWidth / 10; ++x) {
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            const float wave = std::sin(fx * 0.07f + time * 0.3f) + std::sin(fy * 0.19f - time * 0.2f) +
                               std::sin((fx + fy) * 0.05f + time * 0.15f);
            const float level = std::clamp(wave / 3, 0.0f, 0.999f);
            const char ch = ramp[static_cast<std::size_t>(level * 6)];
            if (ch == ' ') continue;
            DrawTextCodepoint(font_, ch, {fx * 10, fy * 16}, 14, Fade({110, 120, 255, 255}, 0.05f + 0.13f * level));
        }
    }
}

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
            DrawTextCodepoint(font_, ch,
                              {static_cast<float>(column * kTextW) * kCell, static_cast<float>(row * kTextH) * kCell - 1},
                              kTextSize, color);
        }
    }
    EndTextureMode();
    painted_version_ = terrain.version();
}

void View::draw_tank(net::PlayerId id, const Tank& tank) {
    const std::size_t look = id % kNeon.size();
    const Color color = kNeon[look];
    const float cx = tank.x * kCell, cy = tank.y * kCell;
    const float radius = Tank::kRadius * kCell;  // 11 pixels
    const float turn = std::atan2(tank.up_x, -tank.up_y) * RAD2DEG;  // 0 = upright

    // Face on top, treads on the ground, both turned with the surface
    draw_turned(kFaces[look], cx + tank.up_x * 9, cy + tank.up_y * 9, turn, 17, mix(color, WHITE, 0.7f));
    constexpr std::array<const char*, 3> treads = {"(o0O)", "(0Oo)", "(Oo0)"};  // rolling
    const auto frame = static_cast<std::size_t>(static_cast<int>(std::floor(tank.driven / 1.5f)) % 3 + 3) % 3;
    draw_turned(treads[frame], cx - tank.up_x * 5, cy - tank.up_y * 5, turn, 14, color);

    // Cannon: points where the player aims, or straight up
    const float power = std::min(1.0f, std::hypot(tank.aim_x, tank.aim_y));
    const bool aiming = power > 0.1f;
    const float dx = aiming ? tank.aim_x / power : tank.up_x;
    const float dy = aiming ? tank.aim_y / power : tank.up_y;
    draw_turned("=", cx + dx * (radius + 12), cy + dy * (radius + 12), std::atan2(dy, dx) * RAD2DEG, 17,
                tank.reload > 0 ? Fade(color, 0.35f) : mix(color, WHITE, tank.armed ? 0.7f : 0.0f));

    // Name on the side away from the ground, so it's readable upside down too
    const std::string name = id == 0 ? "KEYS" : "P" + std::to_string(id);
    draw_turned(name.c_str(), cx + tank.up_x * (radius + 27), cy + tank.up_y * (radius + 25), 0, 13,
                mix(color, WHITE, 0.3f));

    if (aiming) draw_aim(tank, color);
}

// Dots along the path the rocket will really take. Short and dim while aiming, long
// and bright once the stick is all the way out.
void View::draw_aim(const Tank& tank, Color color) {
    const float pull = std::hypot(tank.aim_x, tank.aim_y);
    const Rocket start = Battle::launch(tank, tank.aim_x / pull, tank.aim_y / pull);
    const bool ready = tank.armed && tank.reload <= 0;
    const int dots = ready ? 14 : 2 + static_cast<int>(pull * 6);
    for (int i = 0; i < dots; ++i) {
        const float t = 0.07f + 0.025f * static_cast<float>(i);
        const float x = start.x + start.vx * t;
        const float y = start.y + start.vy * t + Rocket::kGravity * t * t / 2;
        const float fade = 1 - static_cast<float>(i) / static_cast<float>(dots + 3);
        const bool last = i == dots - 1;
        draw_turned(last ? (ready ? "X" : "x") : ready ? "*" : "·", x * kCell, y * kCell, 0, last ? 18 : 15,
                    ready ? Fade(mix(color, WHITE, 0.6f), fade) : Fade(color, 0.6f * fade));
    }
}

void View::draw_rocket(const Rocket& rocket) {
    const float angle = std::atan2(rocket.vy, rocket.vx) * RAD2DEG;
    draw_turned("=>", rocket.x * kCell, rocket.y * kCell, angle, 18,
                mix(kNeon[rocket.owner % kNeon.size()], WHITE, 0.5f));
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
    // Fire: fast at first, gone quickly
    constexpr std::string_view fire = "*#@%&+x";
    for (int i = 0; i < 46; ++i) {
        const float angle = rnd(0, 2 * PI), speed = rnd(30, 330);
        const Color hot = mix({255, 240, 160, 255}, {255, 70, 40, 255}, speed / 330);
        particles_.push_back({cx, cy, std::cos(angle) * speed, std::sin(angle) * speed, 0, 0, rnd(0.2f, 0.5f), 0,
                              fire[static_cast<std::size_t>(rnd(0, 6.99f))], hot});
    }
}

void View::update(const Battle& battle, const std::vector<Happening>& happenings, float dt) {
    shake_ = std::max(0.0f, shake_ - dt);
    for (const Happening& happening : happenings) {
        if (const auto* explosion = std::get_if<Exploded>(&happening)) explode(*explosion);
    }

    smoke_timer_ += dt;
    if (smoke_timer_ > 0.015f) {
        smoke_timer_ = 0;
        for (const Rocket& r : battle.rockets()) {
            particles_.push_back({r.x * kCell - r.vx * 0.05f, r.y * kCell - r.vy * 0.05f, rnd(-15, 15), rnd(-15, 15), 0,
                                  0, rnd(0.25f, 0.5f), 0, "*+:."[static_cast<std::size_t>(rnd(0, 3.99f))],
                                  kNeon[r.owner % kNeon.size()]});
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

// Biggest 16:9 area that fits the window.
Rectangle View::picture_on_window() const {
    const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
    const float scale = std::min(w / kWidth, h / kHeight);
    return {(w - kWidth * scale) / 2, (h - kHeight * scale) / 2, kWidth * scale, kHeight * scale};
}

Vector2 View::mouse_in_cells() const {
    const Rectangle area = picture_on_window();
    const Vector2 mouse = GetMousePosition();
    return {(mouse.x - area.x) / area.width * Terrain::kWidth,
            (mouse.y - area.y) / area.height * Terrain::kHeight};
}

void View::draw(const Battle& battle) {
    if (battle.terrain().version() != painted_version_) paint_terrain(battle.terrain());

    BeginTextureMode(scene_);
    ClearBackground({4, 4, 9, 255});
    draw_sky();
    DrawTextureRec(terrain_picture_.texture, {0, 0, kWidth, -kHeight}, {0, 0}, WHITE);
    for (const auto& [id, tank] : battle.tanks()) draw_tank(id, tank);
    for (const Rocket& rocket : battle.rockets()) draw_rocket(rocket);
    for (const Particle& p : particles_) {
        const char text[2] = {p.symbol, 0};
        draw_turned(text, p.x, p.y, p.spin * p.age, 15, Fade(p.color, 1 - p.age / p.max_age));
    }
    draw_text("CRATER   Join: " + join_url_, 14, 8, 18, WHITE);
    draw_text("A/D drive   hold mouse far away + let go to fire   G new map   R respawn", 14, 30, 13, GRAY);
    EndTextureMode();

    const Rectangle source = {0, 0, kWidth, -kHeight};  // render textures are upside down
    Rectangle area = picture_on_window();
    area.x += rnd(-1, 1) * shake_ * 22;
    area.y += rnd(-1, 1) * shake_ * 22;
    BeginDrawing();
    ClearBackground(BLACK);
    rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);  // copy as is, no double transparency
    BeginBlendMode(BLEND_CUSTOM);
    DrawTexturePro(scene_.texture, source, area, {0, 0}, 0, WHITE);
    EndBlendMode();
    BeginBlendMode(BLEND_ADDITIVE);  // glow
    for (const Vector2 o : {Vector2{-2, 0}, Vector2{2, 0}, Vector2{0, -2}, Vector2{0, 2},
                            Vector2{-4, -4}, Vector2{4, 4}}) {
        DrawTexturePro(scene_.texture, source, {area.x + o.x, area.y + o.y, area.width, area.height},
                       {0, 0}, 0, Fade(WHITE, 0.1f));
    }
    EndBlendMode();
    for (int y = 0; y < GetScreenHeight(); y += 3) {
        DrawRectangle(0, y, GetScreenWidth(), 1, {0, 0, 0, 70});  // scanlines
    }
    EndDrawing();
}
