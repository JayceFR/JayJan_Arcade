#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <rlgl.h>

#include "characters.hpp"

namespace light_fingers {
namespace {

constexpr int kWidth = Screen::kWidth, kHeight = Screen::kHeight;
constexpr int kSharper = 2;  // the 3D picture is this much bigger than the screen

constexpr Color kSuspicious = {255, 165, 50, 255};
constexpr Color kAlarm = {255, 70, 60, 255};

char pick(std::string_view symbols, float random) {
    return symbols[static_cast<std::size_t>(random * (static_cast<float>(symbols.size()) - 0.01f))];
}

std::string dollars(int value) { return "$" + std::to_string(value); }

// ---- from picture to characters ----------------------------------------------------------
// The screen is a grid of 160 x 60 characters. For each one the shader looks at the picture of
// the room: what it's made of (hidden in the alpha channel) decides which characters are
// possible, how bright it is decides which of them, and the colour becomes its colour.
constexpr int kColumns = 160, kRows = 60;
constexpr int kDotsX = 2, kDotsY = 3;       // of the room's picture per character: 320 x 180
constexpr int kLetterW = 16, kLetterH = 24;  // pixels in letters_
constexpr std::string_view kLetters = " .,:;=+*#%H&-|\"'xo";  // the shader uses their numbers

constexpr const char* kToLetters = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;  // the room
uniform sampler2D letters;
out vec4 result;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

void main() {
    vec2 grid = vec2(160.0, 60.0);
    vec2 place = vec2(fragTexCoord.x, 1.0 - fragTexCoord.y) * grid;
    vec2 cell = floor(place), inside = fract(place);

    vec3 color = vec3(0.0);
    ivec2 corner = ivec2(cell) * ivec2(2, 3);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 2; ++x) color += texelFetch(texture0, ivec2(corner.x + x, 179 - corner.y - y), 0).rgb / 6.0;
    }
    int stuff = int(texelFetch(texture0, ivec2(corner.x, 179 - corner.y - 1), 0).a * 16.0);
    float bright = max(color.r, max(color.g, color.b)), random = hash(cell);

    int letter = 0;
    if (stuff == 0) {  // floor: the more light, the more ink
        const int ramp[7] = int[7](1, 1, 3, 4, 6, 7, 8);
        letter = ramp[int(clamp(bright * 8.0 + 0.5 * random - 0.4, 0.0, 6.0))];
    } else if (stuff == 1) letter = random < 0.6 ? 8 : random < 0.8 ? 9 : 10;  // wallpaper  # % H
    else if (stuff == 2) letter = random < 0.75 ? 3 : 4;                          // the top of a wall
    else if (stuff == 3) letter = random < 0.6 ? 8 : 5;                           // stone stands
    else if (stuff == 4) letter = mod(cell.x + 2.0 * mod(cell.y, 2.0), 4.0) < 1.0 ? 7 : 16;  // carpet  * x
    else if (stuff == 5) letter = random < 0.25 ? 14 : random < 0.5 ? 2 : random < 0.7 ? 15 : 0;  // grass
    else if (stuff == 8) letter = random < 0.3 ? 1 : random < 0.4 ? 2 : 0;   // street
    else if (stuff == 9) letter = mod(cell.x, 5.0) < 1.0 ? 13 : 1;           // pavement
    else if (stuff == 10) letter = random < 0.6 ? 7 : 17;                    // flowers  * o
    else if (stuff == 11) letter = 5;                                        // lines and borders
    else if (stuff == 6) letter = 5;   // edges
    else if (stuff == 7) letter = 13;

    float ink = texture(letters, vec2((float(letter) + inside.x) / 18.0, 1.0 - inside.y)).a;
    vec3 paper = color * 0.55;
    vec3 written = min(color * 2.0 + 0.06, vec3(1.0));
    result = vec4(mix(paper, written, ink), 1.0);
}
)";

// How big the players are drawn. At 0.78 they're a bit smaller than the guards.
constexpr float kPlayerSize = 0.78f;

// Paper leans away from us, so it's made taller to look right
constexpr float kStretch = 1.8f;
float height_of(Texture2D picture, float width) {
    return width * static_cast<float>(picture.height) / static_cast<float>(picture.width) * kStretch;
}

}  // namespace

View::View(Screen& screen, const Game& game)
    : screen_(screen),
      papers_(screen),
      room_(game.museum()),
      room_picture_(LoadRenderTexture(kColumns * kDotsX, kRows * kDotsY)),
      letters_(LoadRenderTexture(kLetterW * static_cast<int>(kLetters.size()), kLetterH)),
      to_letters_(LoadShaderFromMemory(nullptr, kToLetters)),
      scene_(LoadRenderTexture(kWidth * kSharper, kHeight * kSharper)),
      guards_(game.guards().size()) {
    SetTextureFilter(scene_.texture, TEXTURE_FILTER_BILINEAR);
    load_letters();
    for (const auto& [id, thief] : game.thieves()) {
        papers_.add_thief(id, thief.look);
        thieves_[id].last = thief.at;
    }
    for (std::size_t i = 0; i < guards_.size(); ++i) guards_[i].last = game.guards()[i].at;

    // From above and a bit from the front. A small angle of view looks like a model on a table.
    constexpr float down = 58 * DEG2RAD, far = 70;
    camera_.target = {Museum::kWidth / 2.0f, 0, 8.35f};
    camera_.position = {camera_.target.x, far * std::sin(down), camera_.target.z + far * std::cos(down)};
    camera_.up = {0, 1, 0};
    camera_.fovy = 15.9f;
    camera_.projection = CAMERA_PERSPECTIVE;
}

View::~View() {
    UnloadRenderTexture(scene_);
    UnloadRenderTexture(room_picture_);
    UnloadRenderTexture(letters_);
    UnloadShader(to_letters_);
}

void View::load_letters() {
    BeginTextureMode(letters_);
    ClearBackground({255, 255, 255, 0});
    for (std::size_t i = 0; i < kLetters.size(); ++i) {
        screen_.turned(std::string(1, kLetters[i]), (static_cast<float>(i) + 0.5f) * kLetterW, kLetterH / 2.0f, 0, 25, WHITE);
    }
    EndTextureMode();
}

float View::rnd(float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng_); }

Vector2 View::to_pixels(Vec at, float height) const {
    return GetWorldToScreenEx({at.x, height, at.y}, camera_, kWidth, kHeight);
}

Vec View::mouse_on_map() const {
    const Rectangle area = screen_.area();
    const Vector2 mouse = GetMousePosition();
    const Vector2 pixel = {(mouse.x - area.x) / area.width * kWidth, (mouse.y - area.y) / area.height * kHeight};
    const Ray ray = GetScreenToWorldRayEx(pixel, camera_, kWidth, kHeight);
    const float until_floor = -ray.position.y / ray.direction.y;
    return {ray.position.x + ray.direction.x * until_floor, ray.position.z + ray.direction.z * until_floor};
}

// ---- the paper on the stage ------------------------------------------------------------------

// Paper isn't drawn by the room's shader, so its light is worked out here. `least` keeps
// things visible in the dark.
Color View::lit(const Game& game, Vec at, float least) const {
    float r = least * 0.86f, g = least * 0.9f, b = least * 1.1f;  // the moon is blue
    for (const Guard& guard : game.guards()) {
        const float strength = game.light(guard, at);
        const Color torch = torch_color(guard);
        r += strength * static_cast<float>(torch.r) / 255;
        g += strength * static_cast<float>(torch.g) / 255;
        b += strength * static_cast<float>(torch.b) / 255;
    }
    const float home = std::max(0.0f, 1 - length(at - Museum::kHideout) / 4);
    r += 0.5f * home, g += 0.32f * home, b += 0.1f * home;
    const auto byte = [](float value) { return static_cast<unsigned char>(255 * std::min(1.0f, value)); };
    return {byte(r), byte(g), byte(b), 255};
}

// Trees and hedges behind the museum, and street lamps in front of it
void View::add_garden() {
    for (int i = 0; i < 24; ++i) {
        const float a = hash2(i, 5), b = hash2(i, 6), size = 1.9f + 0.9f * a;
        const float x = -4 + 1.75f * static_cast<float>(i) + 0.8f * b;
        const auto shade = static_cast<unsigned char>(115 + 70 * b);
        stage_.push_back({papers_.tree(), {x, -1.3f - 1.2f * a}, 0, size, 1, 0.02f * std::sin(time_ + 5 * a), 1, {shade, shade, static_cast<unsigned char>(shade + 25), 255}});
    }
    for (int i = 0; i < 9; ++i) stage_.push_back({papers_.hedge(), {0.2f + 3.95f * static_cast<float>(i), -0.35f}, 0, 3.7f, 1, 0, 0.75f, {205, 205, 225, 255}});
    for (const float x : Room::kLamps) stage_.push_back({papers_.lamp(), {x, Room::kLampZ}, 0, 1, 1, 0, 0.75f, WHITE});
}

// Now and then a car drives by. When the alarm goes off, two police cars come and stay.
void View::add_street(const Game&) {
    for (const Car& car : cars_) {
        const float bump = 0.03f * std::abs(std::sin(car.x * 3));
        stage_.push_back({papers_.car(car.look), {car.x, Room::kStreet + (car.way > 0 ? 0.75f : 0.05f)}, bump, 2.9f, car.way, 0, 0.8f, {215, 215, 235, 255}});
    }
    if (alarm_ < 0) return;
    const float come = std::min(1.0f, alarm_ / 1.8f), late = (1 - come) * (1 - come);  // brakes softly
    const bool blue = std::fmod(time_, 0.5f) < 0.25f;
    stage_.push_back({papers_.police(blue, false), {8 - 16 * late, Room::kStreet + 0.6f}, 0, 3.1f, 1, 0, 0.85f, WHITE});
    stage_.push_back({papers_.police(!blue, true), {24 + 16 * late, Room::kStreet + 0.6f}, 0, 3.1f, 1, 0, 0.85f, WHITE});
}

void View::add_exhibits(const Game& game) {
    const Museum& museum = game.museum();
    for (int y = 0; y < Museum::kHeight; ++y) {
        for (int x = 0; x < Museum::kWidth; ++x) {
            const Vec at = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            if (museum.at(x, y) == Tile::Exhibit) {
                const int which = static_cast<int>(hash2(x + 3, y) * (Papers::kExhibits - 0.01f));
                stage_.push_back({papers_.exhibit(which), at, Room::kPedestal, 1.05f, 1, 0, 1, lit(game, at + Vec{0, 0.6f}, 0.75f)});
            }
            // Paintings on the walls we look at, not on every one
            const bool wall = museum.at(x, y) == Tile::Wall && y + 1 < Museum::kHeight && museum.at(x, y + 1) == Tile::Floor;
            if (wall && (x + 2 * y) % 3 == 0) {
                const int which = static_cast<int>(hash2(x, y + 9) * (Papers::kPaintings - 0.01f));
                const Vec front = {at.x, static_cast<float>(y) + 1.02f};
                stage_.push_back({papers_.painting(which), front, 0.1f, 0.98f, 1, 0, 0.9f, lit(game, front + Vec{0, 0.2f}, 0.8f)});
            }
        }
    }
}

// Lanterns, and a stack of coins for everybody: one coin for every $100.
void View::add_hideout(const Game& game) {
    for (const float x : {13.95f, 18.05f}) stage_.push_back({papers_.lantern(), {x, 14.75f}, 0, 0.75f, 1, 0.03f * std::sin(time_ * 2 + x), 1, WHITE});
    stage_.push_back({papers_.chest(), {Museum::kHideout.x, 13.15f}, 0, 1.5f, 1, 0, 1, WHITE});
    int index = 0;
    for (const auto& [id, thief] : game.thieves()) {
        const float x = index < 4 ? 14.15f + 0.36f * static_cast<float>(index) : 16.78f + 0.36f * static_cast<float>(index - 4);
        for (int coin = 0; coin < thief.banked / 100; ++coin) {
            const float wobble = 0.03f * std::sin(static_cast<float>(coin * 5 + index));
            stage_.push_back({papers_.coin(), {x + wobble, 13.2f + 0.0005f * static_cast<float>(coin)}, 0.065f * static_cast<float>(coin), 0.4f, 1, 0, 1,
                              mix(neon(thief.look.color), kGold, 0.2f)});
        }
        ++index;
    }
}

void View::add_loot(const Game& game) {
    for (const Loot& loot : game.loot()) {
        // It flies in an arc from where it was dropped
        const float t = loot.flying / rules::kFlies;
        const Vec at = loot.at + (loot.from - loot.at) * t;
        const float up = 4 * t * (1 - t) * 1.3f;
        if (loot.diamond()) {
            const float fall = std::max(0.0f, 1 - diamond_ / 0.6f);  // comes down from the sky
            stage_.push_back({papers_.diamond(), at, 0.35f + up + 9 * fall * fall + 0.12f * std::sin(time_ * 3), 1.45f, std::cos(time_ * 1.7f), 0, 1, WHITE});
            continue;
        }
        const bool gold = loot.value >= 300;
        const float bob = 0.5f + 0.5f * std::sin(time_ * 3 + loot.at.x * 3 + loot.at.y);
        const float width = gold ? 1.05f : 0.85f;
        stage_.push_back({gold ? papers_.gold() : papers_.cash(), at, 0.12f + 0.1f * bob + up, width, 1, 0.06f * std::sin(time_ * 2 + loot.at.x), 1, lit(game, loot.at, 0.92f)});
    }
}

void View::add_thieves(const Game& game) {
    for (const auto& [id, thief] : game.thieves()) {
        const Walker& walker = thieves_[id];
        // Runners hop and rock, sneakers duck and sway slowly
        const float beat = walker.walked * (thief.running ? 3.6f : 5);
        const float hop = thief.running ? 0.22f * std::abs(std::sin(beat)) : 0;
        float tilt = thief.moving ? (thief.running ? 0.13f : 0.06f) * std::sin(beat) : 0.02f * std::sin(time_ * 2 + static_cast<float>(id));
        if (thief.shaken > rules::kShaken - 0.4f) tilt = 0.3f * std::sin(time_ * 30);
        if (thief.stunned > 0) tilt = 0.25f * std::sin(time_ * 14);
        const Color tint = lit(game, thief.at, 0.95f);

        // Away from us: we see their back. Otherwise they look scared when a guard is after them.
        const bool away = thief.moving && thief.way.y < -0.75f;
        const bool hunted = std::any_of(game.guards().begin(), game.guards().end(), [&](const Guard& guard) {
            return guard.target == id || (guard.notice > 0 && game.sees(guard, thief));
        });
        const bool blink = std::fmod(time_ + 1.7f * static_cast<float>(id), 3.6f) < 0.13f;
        const Face face = away ? Face::Back : hunted || thief.stunned > 0 ? Face::Scared : blink ? Face::Blink : Face::Normal;
        const bool stride = std::sin(beat) > 0;
        const Pose pose = !thief.moving ? Pose::Stand : thief.running ? (stride ? Pose::RunA : Pose::RunB) : (stride ? Pose::WalkA : Pose::WalkB);

        // Tiptoeing: the head sinks into the shoulders. The head follows the body a bit later.
        const bool sneaks = thief.moving && !thief.running;
        const float neck = kPlayerSize * ((sneaks ? 0.68f : 0.95f) + (thief.running ? 0.1f * std::sin(beat * 2 - 0.8f) : 0.03f * std::sin(time_ * 2.4f + static_cast<float>(id))));
        const float nod = tilt * 0.6f + (thief.moving ? 0.05f * std::sin(beat - 0.9f) : 0);
        const Vec shoulders = {-std::sin(tilt) * neck * walker.side, 0.02f};

        if (const int weight = thief.weight(); weight > 0) {  // the sack on their back
            const float size = kPlayerSize * std::min(1.45f, 0.75f + 0.09f * static_cast<float>(weight));
            stage_.push_back({papers_.sack(), thief.at + (away ? Vec{0, 0.05f} : Vec{-0.6f * kPlayerSize * walker.side, -0.04f}), 0.2f + hop, size, 1, tilt * 1.5f, 1, tint});
        }
        if (thief.has_diamond()) stage_.push_back({papers_.diamond(), thief.at + Vec{0, -0.02f}, neck + 2.3f * kPlayerSize + hop, 0.85f, std::cos(time_ * 2), 0, 1, WHITE});
        stage_.push_back({papers_.body(id, pose), thief.at, hop, 1.2f * kPlayerSize, walker.side, tilt, sneaks ? 0.85f : 1, tint});
        stage_.push_back({papers_.head(id, face), thief.at + shoulders, hop + neck, 1.65f * kPlayerSize, walker.side, nod, 1, tint});
    }
}

void View::add_guards(const Game& game) {
    for (std::size_t i = 0; i < guards_.size(); ++i) {
        const Guard& guard = game.guards()[i];
        const Walker& walker = guards_[i];
        const bool angry = guard.mood == Mood::Chase;
        const float beat = walker.walked * 3;
        stage_.push_back({papers_.guard(angry, std::sin(beat) > 0), guard.at, angry ? 0.18f * std::abs(std::sin(beat)) : 0, 1.55f, walker.side, 0.08f * std::sin(beat), 1, lit(game, guard.at, 1)});
    }
}

// Upright in the room. Turning it round the upright axis makes it narrow, like real paper.
void View::draw_paper(const Paper& paper) const {
    const float turn = std::acos(std::clamp(paper.side, -1.0f, 1.0f));
    const Vector3 right = {std::cos(turn), 0, 0.3f * std::sin(turn)};
    const float c = std::cos(paper.tilt), s = std::sin(paper.tilt);
    // From the middle of the foot: across and up, both tilted a little
    const auto corner = [&](float across, float up, float u, float v) {
        const float a = across * c - up * s, b = across * s + up * c;
        rlTexCoord2f(u, v);
        rlVertex3f(paper.foot.x + right.x * a, paper.lift + b, paper.foot.y + right.z * a);
    };
    const float half = paper.width / 2, height = height_of(paper.picture, paper.width) * paper.taller;
    rlSetTexture(paper.picture.id);
    rlBegin(RL_QUADS);
    rlColor4ub(paper.tint.r, paper.tint.g, paper.tint.b, paper.tint.a);
    // Pictures that were painted on are upside down: v = 1 is the top
    corner(-half, height, 0, 1);
    corner(-half, 0, 0, 0);
    corner(half, 0, 1, 0);
    corner(half, height, 1, 1);
    rlEnd();
    rlSetTexture(0);
}

void View::draw_flat(Texture2D picture, Vec at, float width, float depth, Color color) const {
    constexpr float y = 0.02f;
    rlSetTexture(picture.id);
    rlBegin(RL_QUADS);
    rlColor4ub(color.r, color.g, color.b, color.a);
    rlTexCoord2f(0, 0), rlVertex3f(at.x - width / 2, y, at.y - depth / 2);
    rlTexCoord2f(0, 1), rlVertex3f(at.x - width / 2, y, at.y + depth / 2);
    rlTexCoord2f(1, 1), rlVertex3f(at.x + width / 2, y, at.y + depth / 2);
    rlTexCoord2f(1, 0), rlVertex3f(at.x + width / 2, y, at.y - depth / 2);
    rlEnd();
    rlSetTexture(0);
}

// The room and everything that's only light or shadow. This picture is never shown.
void View::draw_room(const Game& game) {
    room_.light(game, time_);
    BeginTextureMode(room_picture_);
    ClearBackground(BLACK);
    BeginMode3D(camera_);
    rlDisableBackfaceCulling();
    rlDisableColorBlend();  // alpha says what it's made of here, not how transparent it is
    room_.draw(time_, alarm_ >= 0);
    rlEnableColorBlend();

    rlColorMask(true, true, true, false);  // and that must stay
    rlDisableDepthMask();
    for (const auto& [id, thief] : game.thieves()) draw_flat(papers_.glow(), thief.at, 1.3f, 0.9f, {0, 0, 0, 230});
    for (const Guard& guard : game.guards()) draw_flat(papers_.glow(), guard.at, 1.5f, 1, {0, 0, 0, 230});
    const float beat = 0.85f + 0.15f * std::sin(time_ * 5);
    for (const Loot& loot : game.loot()) {
        if (loot.diamond()) draw_flat(papers_.glow(), loot.at, 6 * beat, 5 * beat, {90, 225, 255, 215});
    }
    for (const auto& [id, thief] : game.thieves()) {
        if (thief.has_diamond()) draw_flat(papers_.glow(), thief.at, 5 * beat, 4.2f * beat, {90, 225, 255, 200});
    }
    // Headlights, and the police
    for (const Car& car : cars_) draw_flat(papers_.glow(), {car.x + car.way * 3, Room::kStreet + (car.way > 0 ? 0.75f : 0.05f)}, 4.5f, 1.5f, {255, 235, 160, 200});
    if (alarm_ > 1) {
        const bool blue = std::fmod(time_, 0.5f) < 0.25f;
        for (const float x : {8.0f, 24.0f}) draw_flat(papers_.glow(), {x, 17.4f}, 13, 4.5f, (x < 16) == blue ? Color{60, 120, 255, 230} : Color{255, 50, 60, 230});
    }
    for (const Loot& loot : game.loot()) if (!loot.diamond()) draw_flat(papers_.glow(), loot.at, 2.2f, 1.8f, loot.value >= 300 ? Color{255, 190, 60, 150} : Color{70, 230, 110, 120});
    for (const Ring& ring : rings_) {  // how far running can be heard
        const float t = ring.age / 0.5f, size = 2 * rules::kHears * t;
        draw_flat(papers_.ring(), ring.at, size, size, Fade(ring.color, 0.75f * (1 - t)));
    }
    rlDrawRenderBatchActive();
    rlColorMask(true, true, true, true);
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    EndMode3D();
    EndTextureMode();
}

void View::draw_scene(const Game& game) {
    stage_.clear();
    add_garden();
    add_street(game);
    add_exhibits(game);
    add_hideout(game);
    add_loot(game);
    add_thieves(game);
    add_guards(game);
    std::stable_sort(stage_.begin(), stage_.end(), [](const Paper& a, const Paper& b) { return a.foot.y < b.foot.y; });

    BeginTextureMode(scene_);
    ClearBackground(BLACK);
    BeginShaderMode(to_letters_);
    SetShaderValueTexture(to_letters_, GetShaderLocation(to_letters_, "letters"), letters_.texture);
    DrawTexturePro(room_picture_.texture, {0, 0, kColumns * kDotsX, -kRows * kDotsY}, {0, 0, kWidth * kSharper, kHeight * kSharper}, {0, 0}, 0, WHITE);
    EndShaderMode();

    BeginMode3D(camera_);
    rlDisableBackfaceCulling();  // paper has two sides
    // The room once more, but only how far away it is: walls hide who's behind them
    rlColorMask(false, false, false, false);
    room_.draw(time_, alarm_ >= 0);
    rlColorMask(true, true, true, true);
    for (const Paper& paper : stage_) draw_paper(paper);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    EndMode3D();
    EndTextureMode();
}

// ---- effects ---------------------------------------------------------------------------------

void View::burst(Vec at, int count, float speed, std::string_view symbols, Color color) {
    const Vector2 middle = to_pixels(at, 0.6f);
    for (int i = 0; i < count; ++i) {
        const float angle = rnd(0, 2 * PI), fast = rnd(0.2f, 1) * speed;
        particles_.push_back({middle.x, middle.y, std::cos(angle) * fast, std::sin(angle) * fast, 0, rnd(0.3f, 0.8f),
                              pick(symbols, rnd(0, 1)), mix(color, WHITE, rnd(0, 0.5f))});
    }
}

void View::pop(const std::string& text, Vec at, Color color) {
    const Vector2 pixel = to_pixels(at, 3);
    if (pops_.size() < 12) pops_.push_back({text, pixel.x, pixel.y, 0, color});
}

void View::step(Walker& walker, Vec at, float dt) {
    const Vec moved = at - walker.last;
    walker.last = at;
    const float distance = length(moved);
    if (distance > 1) return;  // caught: that wasn't a step
    walker.walked += distance;
    if (std::abs(moved.x) > 0.3f * distance && distance > 0.001f) walker.wants = moved.x > 0 ? 1.0f : -1.0f;
    walker.side += (walker.wants - walker.side) * std::min(1.0f, 12 * dt);  // always finishes the turn
}

void View::update(const Game& game, const std::vector<Happening>& happenings, float dt) {
    time_ += dt;
    shake_ = std::max(0.0f, shake_ - dt);
    const auto color_of = [&](net::PlayerId id) {
        const auto it = game.thieves().find(id);
        return it == game.thieves().end() ? WHITE : neon(it->second.look.color);
    };
    for (const Happening& happening : happenings) {
        if (const auto* e = std::get_if<PickedUp>(&happening)) {
            burst(e->at, 8, 110, "$+.", kGold);
            pop("+" + dollars(e->value), e->at, kGold);
        }
        if (const auto* e = std::get_if<Banked>(&happening)) {
            burst(Museum::kHideout, 20 + e->value / 25, 260, "$$*+", kMint);
            pop(dollars(e->value) + " SAFE!", Museum::kHideout + Vec{rnd(-2, 2), -0.8f}, color_of(e->id));
        }
        if (const auto* e = std::get_if<Noise>(&happening)) rings_.push_back({e->at, 0, color_of(e->id)});
        if (const auto* e = std::get_if<Heard>(&happening)) pop("huh?", e->guard, kSuspicious);
        if (const auto* e = std::get_if<Spotted>(&happening)) pop("HEY!", e->guard, kAlarm);
        if (const auto* e = std::get_if<Bumped>(&happening)) {
            burst(e->at, e->value > 0 ? 24 : 8, 210, "$*+!", color_of(e->by));
            pop(e->value > 0 ? "BONK! -" + dollars(e->value) : "BONK!", e->at, color_of(e->by));
            shake_ = std::max(shake_, 0.12f);
        }
        if (std::holds_alternative<AlarmStarted>(happening)) alarm_ = 0;
        if (const auto* e = std::get_if<DiamondAppeared>(&happening)) {
            diamond_ = 0;
            burst(e->at, 60, 330, "*+<>.", {120, 235, 255, 255});
        }
        if (const auto* e = std::get_if<Caught>(&happening)) {
            burst(e->at, 45, 300, "*x$#!", kAlarm);
            pop("CAUGHT!", e->at, kAlarm);
            shake_ = 0.3f;
        }
    }

    diamond_ += dt;
    if (alarm_ >= 0) alarm_ += dt;
    next_car_ -= dt;
    if (next_car_ < 0 && alarm_ < 0) {
        const float way = rnd(0, 1) < 0.5f ? 1.0f : -1.0f;
        cars_.push_back({way > 0 ? -5.0f : 37.0f, way, static_cast<int>(rnd(0, Papers::kCars - 0.01f))});
        next_car_ = rnd(3, 8);
    }
    for (Car& car : cars_) car.x += car.way * 7.5f * dt;
    std::erase_if(cars_, [](const Car& car) { return car.x < -6 || car.x > 38; });

    for (const auto& [id, thief] : game.thieves()) step(thieves_[id], thief.at, dt);
    for (std::size_t i = 0; i < guards_.size(); ++i) {
        step(guards_[i], game.guards()[i].at, dt);
        // Guards look where their light goes, also when they stand still
        const float look = std::cos(game.guards()[i].angle);
        if (std::abs(look) > 0.2f) guards_[i].wants = look > 0 ? 1.0f : -1.0f;
    }
    if (game.phase() == Phase::Winner && game.winner() && rnd(0, 1) < dt * 5) {
        burst({rnd(3, 29), rnd(2, 13)}, 45, 320, "$$*+", neon(static_cast<int>(rnd(0, 7.99f))));
    }
    for (Particle& p : particles_) {
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.vx *= 1 - 2.5f * dt;
        p.vy *= 1 - 2.5f * dt;
        p.age += dt;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.max_age; });
    for (Ring& ring : rings_) ring.age += dt;
    std::erase_if(rings_, [](const Ring& ring) { return ring.age > 0.5f; });
    for (Pop& p : pops_) p.age += dt;
    std::erase_if(pops_, [](const Pop& p) { return p.age > 1; });
}

// ---- names and numbers -------------------------------------------------------------------------

void View::draw_labels(const Game& game) {
    const auto label = [&](const std::string& text, float x, float y, float size, Color color) {
        for (const Vector2 o : {Vector2{-1.5f, 0}, Vector2{1.5f, 0}, Vector2{0, -1.5f}, Vector2{0, 2}}) screen_.turned(text, x + o.x, y + o.y, 0, size, {10, 8, 24, 255});
        screen_.turned(text, x, y, 0, size, color);
    };
    for (const auto& [id, thief] : game.thieves()) {
        const Vector2 head = to_pixels(thief.at, kPlayerSize * (thief.has_diamond() ? 4.7f : 3.3f)), foot = to_pixels(thief.at + Vec{0, 0.32f});
        if (thief.weight() > 0) label(dollars(thief.carried()), head.x, head.y - 9, 19, kGold);
        if (game.museum().at(thief.at) != Tile::Hideout) label(to_utf8(thief.look.name), foot.x, foot.y + 4, 13, mix(neon(thief.look.color), WHITE, 0.3f));
        if (thief.stunned > 0) label("@ * @", head.x, head.y, 18, kGold);
    }
    for (const Guard& guard : game.guards()) {
        const Vector2 hand = to_pixels(guard.at + Vec{std::cos(guard.angle), std::sin(guard.angle)} * 0.75f, 0.75f);
        label("*", hand.x, hand.y + 5, 34 + 3 * std::sin(time_ * 15), torch_color(guard));
        const Vector2 head = to_pixels(guard.at, 2.7f);
        if (guard.mood == Mood::Chase) label("!", head.x, head.y - 14 - 5 * std::abs(std::sin(time_ * 12)), 46, kAlarm);
        else if (guard.notice > 0 || guard.mood == Mood::Curious) label("?", head.x, head.y - 12, 32 + 14 * guard.notice, kSuspicious);  // bigger the surer they are
        else if (guard.mood == Mood::LookAround) label("...", head.x, head.y - 10, 24, WHITE);
    }
}

// ---- putting it on screen ----------------------------------------------------------------------

// The time in the middle, and what everybody has in the hideout: up to four on each side.
void View::draw_top(const Game& game) {
    DrawRectangleGradientV(0, 0, kWidth, 125, {8, 7, 20, 245}, {8, 7, 20, 0});
    int most = 1;
    for (const auto& [id, thief] : game.thieves()) most = std::max(most, thief.banked);
    int index = 0;
    for (const auto& [id, thief] : game.thieves()) {
        constexpr float slot = 134;
        const float x = 72 + slot * static_cast<float>(index % 4) + (index >= 4 ? 740.0f : 0.0f);
        const Color own = neon(thief.look.color);
        const bool leads = thief.banked == most;
        screen_.turned(thief.look.name, x, 24, 0, thief.look.name.size() > 9 ? 15.0f : 20.0f, own);
        screen_.turned(dollars(thief.banked), x, 52, 0, leads ? 30.0f : 25.0f, leads ? kGold : Fade(WHITE, 0.8f));
        ++index;
    }
    if (game.phase() != Phase::Playing) return;
    const int left = static_cast<int>(std::ceil(game.time_left()));
    const bool hurry = left <= static_cast<int>(rules::kAlarm);
    const std::string seconds = std::to_string(left % 60);
    screen_.centered(std::to_string(left / 60) + ":" + (seconds.size() < 2 ? "0" : "") + seconds, 12,
                     hurry ? 52 + 8 * std::fmod(game.time_left(), 1.0f) : 52, hurry ? kAlarm : kGold);
}

void View::draw_round_text(const Game& game) {
    const float t = game.phase_time();
    switch (game.phase()) {
        case Phase::Countdown: {
            const float left = rules::kCountdownSeconds - t;
            const int number = std::max(1, static_cast<int>(std::ceil(left)));
            const float age = static_cast<float>(number) - left;  // 0 to 1 while this number shows
            const float size = 340 - 120 * age;
            screen_.centered(std::to_string(number), 330 - size / 2, size, Fade(kGold, 1 - 0.7f * age));
            break;
        }
        case Phase::Playing:
            if (t < 1) screen_.centered("GO STEAL!", 270, 150, Fade(kMint, 1 - t));
            if (diamond_ < 1.8f) screen_.centered("THE DIAMOND!", 290, 110, Fade({140, 240, 255, 255}, 1.8f - diamond_));
            if (alarm_ >= 0 && alarm_ < 1.8f && std::fmod(alarm_, 0.4f) < 0.28f) screen_.centered("ALARM! GET OUT!", 290, 110, kAlarm);
            break;
        case Phase::Winner:
        case Phase::Over:
            DrawRectangle(0, 250, kWidth, 210, Fade(BLACK, 0.7f));
            if (game.winner()) {
                const Thief& thief = game.thieves().at(*game.winner());
                screen_.centered(to_utf8(thief.look.name) + " WINS!", 265, 110, neon(thief.look.color));
                screen_.centered("got away with " + dollars(thief.banked), 385, 46, kGold);
            } else {
                screen_.centered("NOBODY GOT AWAY", 290, 90, kAlarm);
            }
            break;
    }
}

void View::draw(const Game& game) {
    draw_room(game);
    draw_scene(game);
    screen_.begin();
    DrawTexturePro(scene_.texture, {0, 0, kWidth * kSharper, -kHeight * kSharper}, {0, 0, kWidth, kHeight}, {0, 0}, 0, WHITE);
    for (int i = 0; i < 26; ++i) {  // fireflies in the garden
        const float a = hash2(i, 41), b = hash2(i, 42), blink = std::sin(time_ * (1 + a) + 9 * b);
        const Vec at = {-3 + 38 * a + 0.7f * std::sin(time_ * 0.5f + 7 * b), -2.6f + 2.4f * b + 0.3f * std::sin(time_ * 0.8f + 5 * a)};
        const Vector2 pixel = to_pixels(at, 0.9f);
        if (blink > 0) screen_.turned("*", pixel.x, pixel.y, 0, 13, Fade({215, 255, 130, 255}, blink));
    }
    draw_labels(game);
    for (const Particle& p : particles_) {
        const char text[2] = {p.symbol, 0};
        screen_.turned(text, p.x, p.y, 200 * p.age, 20, Fade(p.color, 1 - p.age / p.max_age));
    }
    for (const Pop& p : pops_) screen_.turned(p.text, p.x, p.y - 35 * p.age, 0, 26, Fade(p.color, 1 - p.age));
    draw_top(game);
    draw_round_text(game);
    screen_.end({rnd(-1, 1) * shake_ * 18, rnd(-1, 1) * shake_ * 18}, 0.35f);
}

}  // namespace light_fingers
