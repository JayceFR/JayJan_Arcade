#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "characters.hpp"

namespace bamboom {
namespace {

constexpr int kWidth = Screen::kWidth, kHeight = Screen::kHeight;
constexpr float kTile = 45;           // pixels
constexpr Vec kCorner = {10, 82};     // the map's corner. Above it is room for the timer
constexpr float kBall = 27;           // a panda's radius in pixels

// Every sprite stands on its tile, with room above it. The tile's middle is here:
constexpr int kSpriteW = 64, kSpriteH = 96, kVariants = 6;
constexpr float kFootX = 32, kFootY = 70;
constexpr int kMushrooms = 0, kTrees = kVariants, kLowTrees = 2 * kVariants, kBamboo = 3 * kVariants, kStones = 4 * kVariants;
constexpr int kSprites = 5 * kVariants;

constexpr Color kFire = {255, 90, 50, 255};
constexpr Color kLeaf = {110, 235, 90, 255};

Vector2 to_pixels(Vec at) {
    return {kCorner.x + at.x * kTile, kCorner.y + at.y * kTile};
}

int variant(int x, int y) { return static_cast<int>(hash2(x, y) * (kVariants - 0.01f)); }

char pick(std::string_view symbols, float random) {
    return symbols[static_cast<std::size_t>(random * (static_cast<float>(symbols.size()) - 0.01f))];
}

// The colour of a point on a panda. (0, 0, 1) is the nose, y is down, the length is 1.
enum class Fur { White, Black, Band };
Fur fur(Vector3 p) {
    auto near = [p](float x, float y, float z, float size) {
        const Vector3 spot = Vector3Normalize({x, y, z});
        return Vector3DotProduct(p, spot) > std::cos(size);
    };
    const float side = std::abs(p.x);  // left and right are the same
    auto both = [&](float x, float y, float z, float size) {
        const Vector3 spot = Vector3Normalize({x, y, z});
        return side * spot.x + p.y * spot.y + p.z * spot.z > std::cos(size);
    };
    if (both(0.72f, -0.72f, 0.2f, 0.42f)) return Fur::Black;                                 // ears
    if (both(0.36f, -0.1f, 0.92f, 0.09f)) return Fur::White;                                  // a sparkle in the eyes
    if (both(0.42f, -0.02f, 0.88f, 0.25f) || near(0, 0.42f, 0.9f, 0.16f)) return Fur::Black;  // eyes, nose
    if (p.z < 0 && p.z > -0.4f) return Fur::Band;                                             // scarf
    if (both(0.6f, 0.5f, -0.65f, 0.4f)) return Fur::Black;                                    // legs
    return Fur::White;
}

}  // namespace

View::View(Screen& screen)
    : screen_(screen),
      ground_(LoadRenderTexture(kWidth, kHeight)),
      sprites_(LoadRenderTexture(kSpriteW * kSprites, kSpriteH)) {
    paint_ground();
    paint_sprites();
}

View::~View() {
    UnloadRenderTexture(ground_);
    UnloadRenderTexture(sprites_);
}

float View::rnd(float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng_); }

Vec View::mouse_on_map() const {
    const Rectangle area = screen_.area();
    const Vector2 mouse = GetMousePosition();
    const Vec pixel = {(mouse.x - area.x) / area.width * kWidth, (mouse.y - area.y) / area.height * kHeight};
    return (pixel - kCorner) * (1 / kTile);
}

// ---- the forest: painted once -------------------------------------------------------------

// A mown meadow in light and dark squares, with flowers and a big paw print in the middle.
void View::paint_ground() {
    constexpr float w = 7.5f, h = 9;
    BeginTextureMode(ground_);
    ClearBackground(BLANK);
    const Vector2 start = to_pixels({0.5f, 0.5f}), end = to_pixels({Arena::kWidth - 0.5f, Arena::kHeight - 0.5f});
    for (float y = start.y; y < end.y; y += h) {
        for (float x = start.x; x < end.x; x += w) {
            const Vec map = (Vec{x + w / 2, y + h / 2} - kCorner) * (1 / kTile);
            const int cx = static_cast<int>(x), cy = static_cast<int>(y);
            const float random = hash2(cx, cy), other = hash2(cy + 500, cx);
            const bool even = (static_cast<int>(map.x / 2) + static_cast<int>(map.y / 2)) % 2 == 0;

            // The paw: one big pad and four toes
            const Vec from_middle = map - Vec{Arena::kWidth / 2.0f, Arena::kHeight / 2.0f};
            auto inside = [&](float px, float py, float rx, float ry) {
                return std::hypot((from_middle.x - px) / rx, (from_middle.y - py) / ry) < 1;
            };
            const float side = std::abs(from_middle.x);
            const bool paw = inside(0, 1, 1.9f, 1.4f) || std::hypot((side - 0.85f) / 0.65f, (from_middle.y + 1.5f) / 0.9f) < 1 ||
                             std::hypot((side - 2.35f) / 0.6f, (from_middle.y + 0.5f) / 0.8f) < 1;

            const float light = (even ? 0.4f : 0.28f) + 0.3f * other + (paw ? 0.4f : 0);
            DrawRectangleRec({x, y, w + 1, h + 1}, mix({8, 34, 24, 255}, {26, 84, 48, 255}, (even ? 0.5f : 0.32f) + (paw ? 0.6f : 0)));
            char symbol = pick(".,'`:;\"v", random);
            Color color = mix({24, 100, 56, 255}, {120, 220, 100, 255}, light);
            if (random > 0.988f) {  // flowers
                symbol = '*';
                color = other < 0.4f ? Color{255, 150, 205, 255} : other < 0.7f ? kGold : Color{240, 240, 255, 255};
            }
            DrawTextCodepoint(screen_.font(), symbol, {x, y - 1}, random > 0.988f ? 17.0f : 12.0f, color);
        }
    }
    EndTextureMode();
}

void View::paint_sprites() {
    BeginTextureMode(sprites_);
    ClearBackground(BLANK);
    for (int i = 0; i < kVariants; ++i) {
        const auto left = [i](int kind) { return static_cast<float>((kind + i) * kSpriteW); };
        paint_mushroom(left(kMushrooms), i);
        paint_stone(left(kStones), i);
        paint_tree(left(kTrees), 15, i + 20);
        paint_tree(left(kLowTrees), 2, i + 40);
        paint_bamboo(left(kBamboo), i);
    }
    EndTextureMode();
}

// A block of stone, seen a little from the front: a light top with moss, a darker front.
void View::paint_stone(float left, int seed) {
    constexpr float height = 17, half = kTile / 2;
    const float x0 = left + kFootX - half, top = kFootY - half - height;
    constexpr Color dark = {20, 16, 36, 255}, stone = {205, 195, 245, 255};
    DrawRectangleRec({x0 - 1, top, kTile + 2, kTile}, mix(dark, stone, 0.45f));
    DrawRectangleRec({x0 - 1, top + kTile, kTile + 2, height}, mix(dark, stone, 0.12f));
    constexpr float w = 7.5f, h = 7.75f;
    for (int row = 0; row < 8; ++row) {
        for (int column = 0; column < 6; ++column) {
            const float random = hash2(column + seed * 31, row + seed * 17);
            const Vector2 at = {x0 + static_cast<float>(column) * w, top + static_cast<float>(row) * h - 1};
            if (row < 6) {
                const bool moss = hash2(column / 2 + seed * 13, row / 2 + seed) > 0.72f;
                DrawTextCodepoint(screen_.font(), moss ? '"' : pick("@&%#", random), at, 12, moss ? Color{120, 225, 110, 255} : mix(stone, WHITE, 0.4f * random));
            } else {
                DrawTextCodepoint(screen_.font(), pick("#%=H", random), at, 12, mix(dark, stone, 0.35f + 0.2f * random));
            }
        }
    }
}

// A round red cap with white dots, on a short stem.
void View::paint_mushroom(float left, int seed) {
    const float cx = left + kFootX, cy = kFootY - 7;
    constexpr float rx = 28, ry = 25;
    DrawEllipse(static_cast<int>(cx) + 3, static_cast<int>(kFootY) + 13, 24, 11, Fade(BLACK, 0.45f));  // shadow
    DrawRectangleRec({cx - 11, cy + 8, 22, 24}, {150, 130, 120, 255});
    for (int i = 0; i < 3; ++i) screen_.turned("|||", cx, cy + 27 - 5 * static_cast<float>(i), 0, 14, {250, 235, 215, 255});
    DrawEllipse(static_cast<int>(cx), static_cast<int>(cy), rx - 1, ry - 1, {120, 14, 34, 255});
    // Where the dots are: x, y and size, all for a cap of size 1
    const float turn = 6.28f * hash2(seed, 3);
    constexpr float w = 5, h = 5.6f;
    for (int row = -5; row <= 5; ++row) {
        for (int column = -6; column <= 6; ++column) {
            const float px = static_cast<float>(column) * w / rx, py = static_cast<float>(row) * h / ry;
            if (px * px + py * py > 1) continue;
            bool dot = std::hypot(px + 0.05f, py + 0.12f) < 0.24f;
            for (int i = 0; i < 5; ++i) {
                const float angle = turn + static_cast<float>(i) * 6.28f / 5;
                dot = dot || std::hypot(px - 0.68f * std::cos(angle), py - 0.68f * std::sin(angle)) < 0.2f;
            }
            const float light = std::clamp(0.55f - 0.3f * px - 0.5f * py, 0.0f, 1.0f);
            const Color color = dot ? mix({200, 170, 180, 255}, WHITE, light) : mix({165, 20, 40, 255}, {255, 95, 70, 255}, light);
            DrawTextCodepoint(screen_.font(), dot ? '@' : pick("%&8#", hash2(column + seed * 31, row)), {cx + px * rx - 3, cy + py * ry - 6}, 10.5f, color);
        }
    }
}

// A cherry tree: a round cloud of blossom, lit from the top left.
void View::paint_tree(float left, float lift, int seed) {
    const float cx = left + kFootX, cy = kFootY - lift;
    constexpr float radius = 27;
    if (lift > 5) {  // the trunk
        DrawRectangleRec({cx - 5, cy, 10, lift + 21}, {60, 34, 44, 255});
        for (float y = cy; y < cy + lift + 14; y += 7) screen_.turned("|#", cx, y + 6, 0, 12, {150, 95, 85, 255});
    }
    DrawCircleV({cx, cy}, radius - 2, {92, 26, 66, 255});
    constexpr float w = 5.5f, h = 6;
    for (int row = -5; row <= 5; ++row) {
        for (int column = -5; column <= 5; ++column) {
            const float random = hash2(column + seed * 31, row + seed * 17), other = hash2(row + seed * 7, column + 90);
            const float px = static_cast<float>(column) * w / radius, py = static_cast<float>(row) * h / radius;
            if (px * px + py * py > 0.82f + 0.25f * random) continue;  // a ragged edge
            const float light = std::clamp(0.5f - 0.35f * px - 0.5f * py + 0.35f * (other - 0.5f), 0.0f, 1.0f);
            const Color color = other > 0.94f ? Color{255, 245, 190, 255} : mix({175, 50, 115, 255}, {255, 205, 228, 255}, light);
            DrawTextCodepoint(screen_.font(), pick("@&%*o8", random), {cx + px * radius - 3, cy + py * radius - 6}, 11, color);
        }
    }
}

// Five thick canes with a tuft of leaves: a snack, not a wall.
void View::paint_bamboo(float left, int seed) {
    constexpr Vec places[] = {{-9, -9}, {8, -6}, {-15, 4}, {1, 5}, {15, 10}};
    int cane = 0;
    for (const Vec place : places) {
        const float random = hash2(seed * 11 + cane, 3), front = (place.y + 9) / 19;
        const float x = left + kFootX + place.x + 3 * random, foot = kFootY + place.y + 8;
        const float height = 30 + 12 * hash2(cane, seed + 40);
        const Color green = mix({40, 150, 75, 255}, {150, 225, 85, 255}, 0.2f + 0.6f * front + 0.2f * random);
        DrawRectangleRec({x - 3.5f, foot - height, 7, height}, mix(green, BLACK, 0.45f));
        DrawRectangleRec({x - 2.5f, foot - height, 3, height}, green);
        for (float up = 4; up < height; up += 10) screen_.turned("=", x, foot - up, 0, 15, mix(green, {20, 80, 50, 255}, 0.55f));
        for (int i = 0; i < 5; ++i) {  // a tuft at the top, like a little palm
            const float b = hash2(seed + 80, i + cane * 9);
            const float way = -150 + 30 * static_cast<float>(i);  // degrees, fanned out upwards
            const Color leaf = mix({60, 190, 80, 255}, {170, 240, 95, 255}, 0.3f * front + 0.6f * b);
            screen_.turned("~", x + 8 * std::cos(way * DEG2RAD), foot - height + 7 * std::sin(way * DEG2RAD), way, 17, leaf);
        }
        ++cane;
    }
}

void View::draw_tile(const Game& game, int x, int y) {
    const Tile tile = game.arena().at(x, y);
    if (tile == Tile::Grass) return;
    int kind = kMushrooms;
    if (tile == Tile::Bamboo) kind = kBamboo;
    else if (tile == Tile::Wall) kind = kStones;
    else if (y == Arena::kHeight - 1) kind = kLowTrees;  // or they'd hide pandas behind them
    else if (x == 0 || y == 0 || x == Arena::kWidth - 1) kind = kTrees;
    const Vector2 middle = to_pixels({static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f});
    const float source = static_cast<float>((kind + variant(x, y)) * kSpriteW);

    // The wind: everything leans a little, the top the furthest. Drawn in slices.
    // Bamboo that has just come back shoots up out of the ground.
    float wind = 0, grown = 1;
    const bool stiff = kind == kMushrooms || kind == kStones;
    if (!stiff) wind = std::sin(time_ * 1.6f + middle.x * 0.01f + middle.y * 0.013f) * (kind == kBamboo ? 4.0f : 2.0f);
    if (const auto it = grown_.find(y * Arena::kWidth + x); kind == kBamboo && it != grown_.end()) {
        const float t = std::min(1.0f, (time_ - it->second) / 0.45f);
        grown = t * (1 + 0.6f * (1 - t));  // a little too high, then back
    }
    // A mushroom that was hit gets squashed and springs back
    float wide = 1;
    if (const auto it = boinged_.find(y * Arena::kWidth + x); kind == kMushrooms && it != boinged_.end()) {
        const float t = time_ - it->second;
        const float spring = 0.35f * std::exp(-7 * t) * std::cos(24 * t);
        wide = 1 + spring;
        grown = 1 - spring;
    }
    const int slices = stiff ? 1 : 6;
    const float slice = static_cast<float>(kSpriteH) / static_cast<float>(slices), bottom = middle.y + (kSpriteH - kFootY);
    for (int i = 0; i < slices; ++i) {
        const float from = static_cast<float>(i) * slice, up = 1 - static_cast<float>(i) / 6;
        // Pictures that were painted on are upside down, so read from the other end
        DrawTexturePro(sprites_.texture, {source, kSpriteH - from - slice, kSpriteW, -slice},
                       {middle.x - kFootX * wide + wind * up * up, bottom - (kSpriteH - from) * grown, kSpriteW * wide, slice * grown}, {0, 0}, 0, WHITE);
    }
}

// Blossom drifting across the whole picture.
void View::draw_petals() {
    for (int i = 0; i < 45; ++i) {
        const float a = hash2(i, 1), b = hash2(i, 2), c = hash2(i, 3);
        const float x = std::fmod(a * kWidth + time_ * (18 + 25 * b) + 25 * std::sin(time_ * 0.8f + 9 * c), static_cast<float>(kWidth));
        const float y = std::fmod(b * kHeight + time_ * (14 + 18 * c), static_cast<float>(kHeight));
        screen_.turned(c < 0.5f ? "'" : ",", x, y, time_ * 90 * (a - 0.5f) + 360 * b, 20, {255, 175, 215, 190});
    }
}

// ---- pandas -------------------------------------------------------------------------------

// A real ball: for every character, find the point of the ball that's there, turn it back
// to where it is on the panda, and look up the fur.
void View::draw_ball(const Panda& panda, const Ball& ball, bool bomb) {
    constexpr float radius = kBall;
    constexpr float w = 3.8f, h = 4.3f, size = 7.6f;
    const Vector2 foot = to_pixels(panda.at);
    const Vector2 centre = {foot.x, foot.y - 5};
    DrawEllipse(static_cast<int>(foot.x) + 3, static_cast<int>(foot.y) + 9, kBall, kBall * 0.8f, Fade(BLACK, 0.45f));  // shadow
    DrawCircleV(centre, radius, {24, 20, 36, 255});  // nothing shines through
    const Color own = neon(panda.look.color);
    const Quaternion back = QuaternionInvert(ball.turn);
    const bool flash = bomb && std::fmod(time_, 0.3f) < 0.15f;
    // Round ears stick out while it sits and looks at us
    if (!panda.rolling) {
        for (const float side : {-1.0f, 1.0f}) {
            DrawCircleV({centre.x + side * 19, centre.y - 20}, 8, {24, 20, 36, 255});
            screen_.turned("@", centre.x + side * 19, centre.y - 21, side * 30, 23, mix(own, BLACK, 0.45f));
        }
    }

    for (int row = -7; row <= 7; ++row) {
        for (int column = -8; column <= 8; ++column) {
            const float x = static_cast<float>(column) * w, y = static_cast<float>(row) * h;
            const float px = x / radius, py = y / radius, flat = px * px + py * py;
            if (flat > 1) continue;
            const Vector3 seen = {px, py, std::sqrt(1 - flat)};
            const Fur here = fur(Vector3RotateByQuaternion(seen, back));

            const float light = 0.55f + 0.45f * std::clamp(0.8f * seen.z - 0.3f * px - 0.5f * py, 0.0f, 1.0f);
            char symbol = '@';
            Color color = mix(BLACK, {250, 250, 255, 255}, light);
            if (here == Fur::Black) {
                symbol = '#';
                color = {30, 26, 46, 255};
            }
            if (here == Fur::Band || (flat > 0.84f && here != Fur::Black)) {  // the scarf and the outline show whose it is
                symbol = here == Fur::Band ? '%' : '0';
                color = mix(BLACK, own, here == Fur::Band ? 0.4f + 0.6f * light : 1);
            }
            if (flash) color = mix(color, kFire, 0.6f);
            DrawTextCodepoint(screen_.font(), symbol, {centre.x + x - size * 0.3f, centre.y + y - size / 2}, size, color);
        }
    }
}

void View::draw_labels(const Panda& panda, bool bomb, float fuse) {
    const Vector2 foot = to_pixels(panda.at);
    const Vector2 at = {foot.x, foot.y - 5};
    const Color own = neon(panda.look.color);
    const Hat& hat = kHats[static_cast<std::size_t>(panda.look.hat)];
    if (!hat.art.empty() && !bomb) screen_.turned(hat.art, at.x, at.y - 32, 0, 19, own);
    screen_.turned(panda.look.name, at.x + 1, at.y + 38, 0, 16, BLACK);
    screen_.turned(panda.look.name, at.x, at.y + 37, 0, 16, mix(own, WHITE, 0.3f));
    if (!bomb) return;

    // The bomb on its head, and sparks running round it. Faster when there's little time.
    const float hurry = 1 + 2 * std::clamp(1 - fuse / 5, 0.0f, 1.0f);
    const float jump = 3 * std::abs(std::sin(time_ * 5 * hurry));
    screen_.turned("(@)", at.x, at.y - 34 - jump, 0, 26, mix({255, 170, 60, 255}, kFire, 0.5f + 0.5f * std::sin(time_ * 9 * hurry)));
    screen_.turned(std::fmod(time_, 0.2f) < 0.1f ? "*" : "+", at.x + 9, at.y - 52 - jump, time_ * 400, 22, kGold);
    for (int i = 0; i < 12; ++i) {
        const float angle = static_cast<float>(i) * 2 * PI / 12 + time_ * 2.5f * hurry;
        screen_.turned(i % 3 == 0 ? "*" : ".", at.x + 39 * std::cos(angle), at.y + 39 * std::sin(angle), 0, 18, kFire);
    }
}

void View::draw_ghost(const Panda& ghost) {
    const Vector2 at = to_pixels(ghost.at);
    const float y = at.y - 5 + 4 * std::sin(time_ * 3 + at.x * 0.02f);
    // Brighter when it can nudge somebody again
    const float strength = ghost.ghost_wait > 0 ? 0.25f : 0.5f;
    const Color color = Fade(mix(neon(ghost.look.color), WHITE, 0.5f), strength);
    screen_.turned("@.-.@", at.x, y - 13, 0, 17, color);
    screen_.turned("(x_x)", at.x, y, 0, 17, color);
    screen_.turned(std::fmod(time_, 0.6f) < 0.3f ? "/~~~\\" : "\\~~~/", at.x, y + 13, 0, 17, color);
    screen_.turned(ghost.look.name, at.x, y + 28, 0, 12, color);
}

// The way it will really roll, with the rebound, and a ring where it will stop.
void View::draw_aim(const Panda& panda, const std::vector<Vec>& path) {
    const Color color = mix(neon(panda.look.color), WHITE, 0.45f);
    constexpr std::size_t gap = 5, start = 8;
    for (std::size_t i = start; i + 1 < path.size(); i += gap) {
        const Vector2 at = to_pixels(path[i]);
        const Vec way = path[i + 1] - path[i];
        const float fade = 0.9f - 0.45f * static_cast<float>(i) / static_cast<float>(path.size());
        // The dots run along it
        const bool bright = static_cast<int>(time_ * 14) % 4 == static_cast<int>(i / gap) % 4;
        screen_.turned(">", at.x, at.y - 3, std::atan2(way.y, way.x) * RAD2DEG, bright ? 28.0f : 21.0f, Fade(color, fade));
    }
    if (path.empty()) return;
    const Vector2 rest = to_pixels(path.back());
    screen_.turned("( )", rest.x, rest.y - 4, 0, 34 + 4 * std::sin(time_ * 8), Fade(color, 0.8f));
    screen_.turned("x", rest.x, rest.y - 3, 0, 20, Fade(color, 0.8f));
}

// ---- effects ----------------------------------------------------------------------------------

void View::burst(Vec at, int count, float speed, std::string_view symbols, Color inner, Color outer) {
    const Vector2 middle = to_pixels(at);
    constexpr float up = 5;
    for (int i = 0; i < count; ++i) {
        const float angle = rnd(0, 2 * PI), fast = rnd(0.1f, 1);
        const auto symbol = static_cast<std::size_t>(rnd(0, static_cast<float>(symbols.size()) - 0.01f));
        particles_.push_back({middle.x, middle.y - up, std::cos(angle) * fast * speed, std::sin(angle) * fast * speed, 0,
                              rnd(0.25f, 0.7f), rnd(-400, 400), symbols[symbol], mix(inner, outer, fast)});
    }
}

void View::update(const Game& game, const std::vector<Happening>& happenings, float dt) {
    time_ += dt;
    shake_ = std::max(0.0f, shake_ - dt);
    for (const Happening& happening : happenings) {
        if (const auto* e = std::get_if<Blasted>(&happening)) {
            burst(e->at, 130, 560, "*#@%&+xoO", {255, 245, 180, 255}, {255, 70, 40, 255});
            burst(e->at, 40, 240, "@0#", WHITE, {90, 85, 120, 255});  // fur
            shake_ = 0.6f;
        }
        if (const auto* e = std::get_if<BombPassed>(&happening)) burst(e->at, 26, 260, "*+!", kGold, kFire);
        if (const auto* e = std::get_if<BombGiven>(&happening); e && game.pandas().contains(e->id)) {
            burst(game.pandas().at(e->id).at, 30, 220, "*!@", kGold, kFire);
        }
        if (const auto* e = std::get_if<Bumped>(&happening)) burst(e->at, 10, 170, "+x*", WHITE, kGold);
        if (const auto* e = std::get_if<Bounced>(&happening)) {
            const Color color = e->stone ? Color{205, 195, 245, 255} : Color{255, 150, 205, 255};
            burst(e->at, e->scrape ? 6 : 12, e->scrape ? 90.0f : 150.0f, e->stone ? ".:'*" : "',*", WHITE, color);
        }
        if (const auto* e = std::get_if<Boinged>(&happening)) {
            burst(e->at, 16, 260, "o*+", WHITE, {255, 95, 70, 255});
            boinged_[static_cast<int>(e->mushroom.y) * Arena::kWidth + static_cast<int>(e->mushroom.x)] = time_;
            const Vector2 at = to_pixels(e->mushroom);
            if (pops_.size() < 6) pops_.push_back({"BOING!", at.x, at.y - 30, 0, {255, 170, 150, 255}});
        }
        if (const auto* e = std::get_if<BambooEaten>(&happening)) {
            burst(e->at, 22, 230, "/\\|~=", kLeaf, {190, 255, 110, 255});
            stumps_.push_back(e->at);
            const Vector2 at = to_pixels(e->at);
            constexpr const char* words[] = {"NOM", "CRUNCH", "YUM", "nom nom"};
            if (pops_.size() < 6) pops_.push_back({words[static_cast<std::size_t>(rnd(0, 3.99f))], at.x, at.y - 30, 0, {200, 255, 120, 255}});
        }
        if (const auto* e = std::get_if<BambooBlasted>(&happening)) {
            burst(e->at, 12, 260, "/\\|~=", kLeaf, {190, 255, 110, 255});
            stumps_.push_back(e->at);
        }
        if (const auto* e = std::get_if<BambooGrown>(&happening)) {
            grown_[static_cast<int>(e->at.y) * Arena::kWidth + static_cast<int>(e->at.x)] = time_;
            std::erase_if(stumps_, [&](Vec stump) { return length(stump - e->at) < 0.1f; });
        }
        if (const auto* e = std::get_if<Nudged>(&happening)) burst(e->at, 12, 110, "~o", WHITE, {170, 180, 255, 255});
    }

    dust_timer_ += dt;
    const bool dust = dust_timer_ > 0.05f;
    if (dust) dust_timer_ = 0;
    for (const auto& [id, panda] : game.pandas()) {
        const auto [it, is_new] = balls_.try_emplace(id);
        Ball& ball = it->second;
        if (is_new) ball.last = panda.at;
        const Vec moved = panda.at - ball.last;
        ball.last = panda.at;
        if (const float distance = length(moved); distance > 0.001f) {
            // The axis lies flat, across the way it rolls. Turns slower than a real ball, or
            // the face would only be a blur.
            const Vector3 axis = {-moved.y / distance, moved.x / distance, 0};
            ball.turn = QuaternionMultiply(QuaternionFromAxisAngle(axis, distance * kTile / kBall * 0.6f), ball.turn);
            ball.turn = QuaternionNormalize(ball.turn);
            if (dust && panda.alive) {
                const Vector2 at = to_pixels(panda.at);
                const bool bomb = game.holds_bomb(id), boost = panda.boost > 0;
                for (int i = 0; i < (boost ? 3 : 1); ++i) {  // leaves fly while it's boosted
                    particles_.push_back({at.x + rnd(-12, 12), at.y + rnd(-6, 14), 0, -12, 0, boost ? 0.6f : 0.45f, boost ? 300.0f : 0.0f,
                                          bomb ? '*' : boost ? '~' : '.', bomb ? kFire : boost ? kLeaf : mix(neon(panda.look.color), WHITE, 0.3f)});
                }
            }
        } else {
            ball.turn = QuaternionSlerp(ball.turn, QuaternionIdentity(), std::min(1.0f, 9 * dt));  // looks up again
        }
    }
    if (game.phase() == Phase::Winner && game.winner() && rnd(0, 1) < dt * 4) {  // fireworks
        burst({rnd(3, 25), rnd(2, 12)}, 60, 360, "*+x.o", WHITE, neon(static_cast<int>(rnd(0, 7.99f))));
    }

    for (Particle& p : particles_) {
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.vx *= 1 - 2.5f * dt;  // seen from above things hardly fall, they slow down
        p.vy *= 1 - 2.5f * dt;
        p.age += dt;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.max_age; });
    for (Pop& pop : pops_) pop.age += dt;
    std::erase_if(pops_, [](const Pop& pop) { return pop.age > 0.7f; });
}

// ---- putting it on screen ------------------------------------------------------------------------

// The strip above the map: the time in the middle, and a fuse on each side burning towards it.
void View::draw_top(const Game& game) {
    if (game.phase() != Phase::Playing) return;
    const int alive = game.alive_count();
    screen_.text(std::to_string(alive) + (alive == 1 ? " panda" : " pandas left"), 24, 18, 26, Fade(WHITE, 0.85f));
    if (game.bombs().empty()) {
        screen_.centered("next bomb ...", 14, 34, Fade(kGold, 0.6f + 0.3f * std::sin(time_ * 8)));
        return;
    }
    if (game.bombs().size() > 1) {
        const std::string text = std::to_string(game.bombs().size()) + " BOMBS!";
        screen_.text(text, kWidth - 24 - MeasureTextEx(screen_.font(), text.c_str(), 30, 0).x, 16, 30, kFire);
    }

    const float left = std::max(0.0f, game.fuse());
    const bool hurry = left < 4;
    const int tenths = static_cast<int>(std::ceil(left * 10));
    const float size = hurry ? 60 + 10 * std::fmod(left, 1.0f) : 58;
    screen_.centered(std::to_string(tenths / 10) + "." + std::to_string(tenths % 10), 32 - size / 2, size, hurry ? kFire : kGold);
    constexpr float y = 34, gap = 95, step = 10;
    const float letter = MeasureTextEx(screen_.font(), "=", 100, 0).x / 100;  // width, for size 1
    const float rope = 24 * left / game.fuse_length();
    const std::string pieces(static_cast<std::size_t>(rope), '=');
    const float width = step * static_cast<float>(pieces.size());
    for (const float side : {-1.0f, 1.0f}) {
        screen_.turned(pieces, kWidth / 2 + side * (gap + width / 2), y, 0, step / letter, {200, 170, 125, 255});
        screen_.turned(std::fmod(time_, 0.1f) < 0.05f ? "*" : "X", kWidth / 2 + side * (gap + step * rope + 4), y, time_ * 500, 30, kFire);
    }
}

void View::draw_round_text(const Game& game) {
    const float t = game.phase_time();
    switch (game.phase()) {
        case Phase::Countdown: {
            const float left = rules::kCountdownSeconds - t;
            const int number = std::max(1, static_cast<int>(std::ceil(left)));
            const float age = static_cast<float>(number) - left;  // 0 to 1 while this number shows
            const float size = 360 - 140 * age;
            screen_.centered(std::to_string(number), kHeight / 2.0f - size / 2, size, Fade(kGold, 1 - 0.7f * age));
            screen_.centered("Pull the stick, let go to roll. Eat bamboo to go faster. Don't keep the bomb!", 22, 24, WHITE);
            break;
        }
        case Phase::Playing:
            if (t < 0.8f) screen_.centered("ROLL!", 260, 200, Fade(kMint, 1 - t / 0.8f));
            break;
        case Phase::Winner:
        case Phase::Over:
            if (game.winner()) {
                const Look& look = game.pandas().at(*game.winner()).look;
                screen_.centered(to_utf8(look.name) + " WINS!", 290, 110, neon(look.color));
            } else {
                screen_.centered("BAMBOOM!", 290, 110, kFire);
            }
            break;
    }
}

void View::draw(const Game& game) {
    screen_.begin();
    DrawTextureRec(ground_.texture, {0, 0, kWidth, -kHeight}, {0, 0}, WHITE);
    for (const Vec& stump : stumps_) {
        const Vector2 at = to_pixels(stump);
        for (const Vec o : {Vec{-13, 6}, Vec{2, 12}, Vec{13, 3}, Vec{-6, -7}, Vec{9, -10}}) screen_.turned("o", at.x + o.x, at.y + o.y, 0, 14, {165, 215, 100, 255});
    }

    // From back to front, so that what's closer covers what's behind it
    std::vector<std::pair<float, net::PlayerId>> pandas;
    for (const auto& [id, panda] : game.pandas()) {
        if (panda.alive) pandas.push_back({panda.at.y, id});
    }
    std::sort(pandas.begin(), pandas.end());
    std::size_t next = 0;
    for (int y = 0; y < Arena::kHeight; ++y) {
        for (; next < pandas.size() && pandas[next].first < static_cast<float>(y) + 0.5f; ++next) {
            const net::PlayerId id = pandas[next].second;
            draw_ball(game.pandas().at(id), balls_[id], game.holds_bomb(id));
        }
        for (int x = 0; x < Arena::kWidth; ++x) draw_tile(game, x, y);
    }

    for (const auto& [id, panda] : game.pandas()) {
        if (panda.alive) draw_labels(panda, game.holds_bomb(id), game.fuse());
        else draw_ghost(panda);
        draw_aim(panda, game.path(id));
    }
    for (const Particle& p : particles_) {
        const char text[2] = {p.symbol, 0};
        screen_.turned(text, p.x, p.y, p.spin * p.age, 17, Fade(p.color, 1 - p.age / p.max_age));
    }
    for (const Pop& pop : pops_) screen_.turned(pop.text, pop.x, pop.y - 45 * pop.age, 0, 22, Fade(pop.color, 1 - pop.age / 0.7f));
    draw_petals();
    draw_top(game);
    draw_round_text(game);
    screen_.end({rnd(-1, 1) * shake_ * 22, rnd(-1, 1) * shake_ * 22});
}

}  // namespace bamboom
