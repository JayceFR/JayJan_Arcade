#include "view.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include <rlgl.h>

#include "characters.hpp"

namespace hook_hope {

// A drawing made of characters. Every character gets a darker square of its own colour behind
// it, so a fish is a solid body and not just some lines in the water.
struct Sprite {
    struct Ink {
        std::u32string_view symbols;
        Color color;
    };
    std::vector<std::u32string_view> lines;  // of the same length, looking to the right
    Color body;             // the characters that aren't in `inks`
    std::vector<Ink> inks;
};

namespace {

constexpr int kWidth = Screen::kWidth, kHeight = Screen::kHeight;
constexpr float kSurface = 190, kUnit = 20;  // pixels: where the water begins, and one unit of the rules
constexpr float kLetterRatio = 0.602f;       // how wide a character is, for size 1
constexpr float kRow = 0.94f;                // how far apart two lines are, for size 1
constexpr float kDepthPixels = rules::kDepth * kUnit;

constexpr Color kDeep = {6, 26, 66, 255};
constexpr Color kSunny = {255, 205, 70, 255};
constexpr Color kDanger = {255, 90, 70, 255};
constexpr Color kElectric = {190, 150, 255, 255};
constexpr Color kFoam = {205, 245, 255, 255};

// ---- the drawings -----------------------------------------------------------------------------

const Sprite kSardine = {
    {
        UR"(\\  .-""-. )",
        UR"( >#{::;:(o>)",
        UR"(//  `-..-' )",
    },
    {130, 205, 245, 255}, {{U":;", {215, 240, 255, 255}}, {U"o", WHITE}},
};
const Sprite kStripy = {
    {
        UR"(     _/##\_    )",
        UR"(|\ ,:||::||:-. )",
        UR"(|#>#:||::||:(o\)",
        UR"(|/ `:||::||:=_/)",
        UR"(     `\##/'    )",
    },
    {255, 125, 40, 255}, {{U"|", {250, 245, 235, 255}}, {U":", {255, 160, 60, 255}}, {U"o", WHITE}},
};
const Sprite kPuffer = {
    {
        UR"(    \ | | /    )",
        UR"(  \.-"""""-./  )",
        UR"(\-/::::::::(@)\)",
        UR"(>={:::.:.::::_>)",
        UR"(/-\.:.:.:.:~~-/)",
        UR"(  /`-.....-'\  )",
        UR"(    / | | \    )",
    },
    {250, 205, 75, 255}, {{U":", {255, 230, 130, 255}}, {U".~", {255, 245, 205, 255}}, {U"@", WHITE}},
};
const Sprite kTuna = {
    {
        UR"(             ,/|        )",
        UR"(\\       _.-'##|-.__    )",
        UR"( \\__.-''##########''-. )",
        UR"(  >##::::::::::::::(((O\)",
        UR"( //~~'-..:::::::::::::_/)",
        UR"(//       `'-,\\-''~~    )",
    },
    {85, 125, 235, 255}, {{U":", {175, 205, 250, 255}}, {U"(", {60, 85, 190, 255}}, {U"O", WHITE}, {U"~", {250, 215, 90, 255}}},
};
const Sprite kAngler = {
    {
        UR"(             ,--~~--.  )",
        UR"(        _.-~/###-.   \ )",
        UR"(|\   .-'#########'\  @ )",
        UR"(|#\-'#########(O)##\   )",
        UR"(|##>##############VVVV>)",
        UR"(|#/-.########/         )",
        UR"(|/   '-.######\^^^^^_  )",
        UR"(        '~~-\\_____/   )",
    },
    {150, 95, 175, 255}, {{U"@", {200, 255, 150, 255}}, {U"~", {190, 220, 140, 255}}, {U"V^", {250, 250, 230, 255}}, {U"O", {255, 240, 120, 255}}},
};
const Sprite kGoldenFish = {
    {
        UR"(              __/\/\/\_       )",
        UR"(\\\       _.-'$$$$$$$$'-._    )",
        UR"(\$\\\  _-'$*$*$*$*$*$*$*$'-.  )",
        UR"( \$$\\'$*$*$*$*$*$*$*$((@))$\ )",
        UR"(  }$$$$$*$*$*$*$*$*$*$$$$$$$$>)",
        UR"( /$$//.$*$*$*$*$*$*$*$$$$__/  )",
        UR"(/$///  `-.$*$*$*$*$*$*$_.-'   )",
        UR"(///       `'-.$$$$$$_.-'      )",
        UR"(              \/\/\/          )",
    },
    {255, 190, 40, 255}, {{U"*", {255, 250, 190, 255}}, {U"@", WHITE}, {U"\\/", {255, 140, 30, 255}}},
};
const Sprite kJelly = {
    {
        UR"(  _.---._  )",
        UR"( /:.:::.:\ )",
        UR"(|:.o:_:o.:|)",
        UR"('~"~"~"~"~')",
        UR"( ( ) ( ) ( )",
        UR"( ) ( ) ( ) )",
        UR"( ( ) ( ) ( )",
        UR"(  )   (    )",
    },
    {205, 110, 255, 255}, {{U"o_", WHITE}, {U":.", {235, 180, 255, 255}}},
};
const Sprite kBoot = {
    {
        UR"(.-----.   )",
        UR"(|#####|   )",
        UR"(|:####|__ )",
        UR"(|########\)",
        UR"('=u=uuuuu')",
    },
    {165, 115, 75, 255}, {{U"u=", {95, 80, 75, 255}}, {U":", {230, 210, 150, 255}}},
};
const Sprite kHull = {
    {
        UR"(\___________/)",
        UR"( \=#=====#=/ )",
    },
    {190, 125, 75, 255}, {{U"=", {165, 100, 60, 255}}, {U"#", {215, 150, 90, 255}}},
};
const Sprite kWreck = {
    {
        UR"(                 |\            )",
        UR"(          |     _|_\           )",
        UR"(          |\      |            )",
        UR"(    __    |_\     |     ____   )",
        UR"(   |##\___|_______|____/###|   )",
        UR"(    \#(o)##(o)##.  :#(o)##/    )",
        UR"(     \##=====##: .  .##==/     )",
        UR"(      '-########.: :###-'      )",
    },
    {75, 105, 135, 255}, {{U"o", {120, 170, 190, 255}}},
};
const Sprite kChest = {
    {
        UR"( .-----. )",
        UR"(/$*$o$*$\)",
        UR"([==[#]==])",
        UR"([_______])",
    },
    {175, 115, 65, 255}, {{U"$*o", {255, 215, 90, 255}}, {U"#", {240, 200, 90, 255}}},
};
const Sprite kCrab = {
    {
        UR"((\ o o /))",
        UR"( '(###)' )",
        UR"(  /\ /\  )",
    },
    {240, 90, 70, 255}, {{U"o", WHITE}},
};

const Sprite& sprite_of(Kind kind) {
    switch (kind) {
        case Kind::Sardine: return kSardine;
        case Kind::Stripy: return kStripy;
        case Kind::Puffer: return kPuffer;
        case Kind::Tuna: return kTuna;
        case Kind::Angler: return kAngler;
        case Kind::Golden: return kGoldenFish;
        case Kind::Jelly: return kJelly;
        case Kind::Boot: return kBoot;
    }
    return kBoot;
}

// How a drawing looks from the other side
char32_t mirrored(char32_t c) {
    constexpr std::u32string_view from = U"/\\()[]{}<>`'", to = U"\\/)(][}{><'`";
    const auto i = from.find(c);
    return i == std::u32string_view::npos ? c : to[i];
}

char32_t pick(std::u32string_view symbols, float random) {
    return symbols[static_cast<std::size_t>(random * (static_cast<float>(symbols.size()) - 0.01f))];
}

// ---- the sea --------------------------------------------------------------------------------------
// The sky and the water are a grid of 160 x 60 characters. The graphics card works out a picture
// (sun, clouds, waves, sunbeams, lamps), and for each place in the grid takes a character that
// fits: the brighter, the more ink.
constexpr int kLetterW = 16, kLetterH = 24;  // pixels in letters_
constexpr std::string_view kLetters = " .,:;=+*#%~-^\"o@";  // the shader uses their numbers
constexpr int kMaxLamps = 40;

constexpr const char* kSeaShader = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;  // the letters
uniform float time, gold;
uniform int lamp_count;
uniform vec4 lamps[40];       // x, y, radius
uniform vec4 lamp_colors[40];
out vec4 result;
float shine = 1.0;              // of the character only, not of what's behind it

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float cloudy(vec2 p) { return 0.55 * noise(p) + 0.3 * noise(p * 2.1 + 7.0) + 0.15 * noise(p * 4.3 + 3.0); }

const vec2 sun = vec2(1010.0, 178.0);

// Hills, `far` away
float hills(float x, float seed) { return cloudy(vec2(x * 0.008 + seed, seed)) ; }

vec3 sky(vec2 p, out int letter) {
    float h = p.y / 190.0, d = distance(p, sun);
    letter = -1;
    vec3 c = mix(vec3(0.05, 0.04, 0.20), vec3(0.36, 0.13, 0.38), smoothstep(0.0, 0.6, h));
    c = mix(c, vec3(0.92, 0.40, 0.26), smoothstep(0.45, 1.05, h));
    c += vec3(0.75, 0.33, 0.10) * exp(-d / 120.0) * 0.7;
    float cloud = smoothstep(0.52, 0.75, cloudy(vec2(p.x * 0.006 + time * 0.012, p.y * 0.034)));
    c = mix(c, mix(vec3(0.42, 0.22, 0.50), vec3(1.0, 0.58, 0.45), h), cloud * 0.6);
    if (d < 58.0) { c = mix(vec3(1.0, 0.93, 0.62), vec3(1.0, 0.66, 0.30), (p.y - sun.y + 58.0) / 100.0); letter = 8; }
    float star = hash(floor(p / vec2(8.0, 12.0)));
    if (h < 0.55 && star > 0.985 && cloud < 0.2) { shine = 3.0 + 2.0 * sin(time * 2.0 + star * 900.0); letter = star > 0.993 ? 6 : 14; }
    // Two rows of islands
    float back = 190.0 - 62.0 * max(0.0, hills(p.x, 3.0) - 0.36) / 0.4;
    if (p.y > back) { c = mix(vec3(0.38, 0.17, 0.42), vec3(0.62, 0.27, 0.40), h * 0.6); letter = 3; }
    float front = 190.0 - 62.0 * max(0.0, hills(p.x * 1.5, 11.0) - 0.50) / 0.4;
    if (p.y > front) { c = vec3(0.17, 0.08, 0.26); letter = 13; }
    return c;
}

// A whale far away, so only its shadow
float whale(vec2 p) {
    float way = mod(time * 14.0, 2300.0) - 500.0;
    vec2 q = p - vec2(way, 400.0 + 22.0 * sin(time * 0.25));
    q.y += 7.0 * sin(q.x * 0.018 - time * 0.9) * smoothstep(60.0, -190.0, q.x);
    float body = 1.0 - length(vec2(q.x / 165.0, q.y / (q.y > 0.0 ? 52.0 : 38.0)));
    float tail = min(1.0 - abs(q.x + 178.0) / 42.0, 1.0 - abs(abs(q.y) - (-(q.x + 150.0)) * 0.55) / 13.0);
    float stem = min(1.0 - abs(q.x + 130.0) / 52.0, 1.0 - abs(q.y) / 14.0);
    float fin = 1.0 - length(vec2((q.x - 40.0 + (q.y - 50.0) * 0.8) / 20.0, (q.y - 56.0) / 34.0));
    return max(max(body, tail), max(stem, fin));
}

vec3 water(vec2 p, float top, out int letter) {
    float d = (p.y - top) / 520.0;
    letter = -1;
    vec3 c = mix(vec3(0.05, 0.50, 0.60), vec3(0.03, 0.22, 0.47), smoothstep(0.0, 0.42, d));
    c = mix(c, vec3(0.018, 0.055, 0.19), smoothstep(0.30, 1.0, d));

    // Sunbeams, slanting away from the sun
    float across = p.x + (p.y - 190.0) * (p.x - sun.x) * -0.00055 + (p.y - 190.0) * 0.32;
    float beam = noise(vec2(across * 0.017 + time * 0.10, time * 0.12)) * noise(vec2(across * 0.045 - time * 0.16, 4.0));
    c += vec3(0.30, 0.52, 0.42) * smoothstep(0.24, 0.72, beam) * exp(-d * 2.3) * 1.15;
    // The light of the waves dances just under the surface
    float net = abs(noise(vec2(p.x * 0.028 + time * 0.35, p.y * 0.05 - time * 0.25)) - 0.5);
    c += vec3(0.25, 0.50, 0.45) * smoothstep(0.09, 0.0, net) * exp(-d * 6.5) * 0.7;
    // The sun on the water
    c += vec3(0.95, 0.48, 0.18) * exp(-abs(p.x - sun.x) / 70.0) * exp(-d * 9.0) * 0.8;

    // Behind everything: rocks, in two rows, and the whale between them
    float far = 590.0 - 150.0 * cloudy(vec2(p.x * 0.006, 21.0));
    float near = 690.0 - 170.0 * cloudy(vec2(p.x * 0.009, 57.0));
    if (p.y > far) { c = c * 0.70 + vec3(0.0, 0.015, 0.03); letter = 4; }
    if (whale(p) > 0.0 && p.y < far + 12.0) { c = c * 0.62; letter = 8; }
    if (p.y > near) { c = c * 0.55 + vec3(0.015, 0.02, 0.05); letter = 8; }

    c += vec3(0.30, 0.20, 0.02) * gold * (0.6 + 0.4 * sin(time * 3.0 + p.x * 0.01)) * (1.0 - 0.5 * d);
    for (int i = 0; i < lamp_count; ++i) {
        float far_away = distance(p, lamps[i].xy) / lamps[i].z;
        c += lamp_colors[i].rgb * exp(-far_away * far_away * 2.6) * 0.75;
    }

    // Sand, in small dunes
    float sand = 682.0 - 7.0 * sin(p.x * 0.011 + 1.0) - 4.0 * sin(p.x * 0.031);
    if (p.y > sand) {
        float ripple = 0.5 + 0.5 * sin(p.x * 0.06 + p.y * 0.35 + 3.0 * noise(p * 0.02));
        c = mix(vec3(0.34, 0.27, 0.30), vec3(0.62, 0.48, 0.38), ripple) * (0.75 + 0.25 * noise(p * 0.05));
        letter = ripple > 0.6 ? 5 : ripple > 0.3 ? 3 : 1;
    }
    return c;
}

void main() {
    vec2 place = vec2(fragTexCoord.x, fragTexCoord.y) * vec2(160.0, 60.0);
    vec2 cell = floor(place), inside = fract(place);
    vec2 p = (cell + 0.5) * vec2(8.0, 12.0);
    float top = 190.0 + 4.0 * sin(p.x * 0.012 + time * 1.1) + 3.0 * sin(p.x * 0.031 - time * 1.7);

    int letter;
    vec3 color;
    float random = hash(cell);
    if (p.y < top - 6.0) {
        color = sky(p, letter);
        if (letter < 0) {
            float bright = max(color.r, max(color.g, color.b));
            const int ramp[6] = int[6](0, 1, 1, 3, 3, 5);
            letter = ramp[int(clamp(bright * 6.0 + random - 0.8, 0.0, 5.0))];
        }
    } else if (p.y < top + 6.0) {  // the edge of the water
        color = mix(vec3(0.55, 0.92, 0.95), vec3(1.0, 0.75, 0.5), exp(-abs(p.x - sun.x) / 110.0));
        letter = sin(p.x * 0.05 + time * 2.0) > 0.0 ? 10 : 12;
    } else {
        color = water(p, top, letter);
        if (letter < 0) {
            float bright = max(color.r, max(color.g, color.b)) + 0.10 * noise(vec2(p.x * 0.02 + time * 0.3, p.y * 0.06));
            const int ramp[9] = int[9](0, 1, 1, 11, 10, 10, 5, 6, 7);
            letter = ramp[int(clamp(bright * 8.5 + 0.8 * random - 0.9, 0.0, 8.0))];
        }
    }

    float ink = texture(texture0, vec2((float(letter) + inside.x) / 16.0, 1.0 - inside.y)).a;
    vec3 paper = color * 0.62;
    vec3 written = min(color * 1.45 * shine + 0.03, vec3(1.0));
    result = vec4(mix(paper, written, ink), 1.0);
}
)";

float seconds(float time, float per_second) { return std::fmod(time * per_second, 1.0f); }

}  // namespace

std::string kilos(int weight) { return std::to_string(weight / 10) + "." + std::to_string(weight % 10) + " kg"; }

View::View(Screen& screen)
    : screen_(screen),
      letters_(LoadRenderTexture(kLetterW * static_cast<int>(kLetters.size()), kLetterH)),
      sea_(LoadShaderFromMemory(nullptr, kSeaShader)) {
    load_letters();
}

View::~View() {
    UnloadShader(sea_);
    UnloadRenderTexture(letters_);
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

void View::letter(char32_t symbol, float x, float y, float size, Color color) {
    DrawTextCodepoint(screen_.font(), static_cast<int>(symbol), {x - size * kLetterRatio / 2, y - size / 2}, size, color);
}

// The same waves as in the shader
float View::surface(float x) const {
    return kSurface + 4 * std::sin(x * 0.012f + time_ * 1.1f) + 3 * std::sin(x * 0.031f - time_ * 1.7f);
}

// ---- animation ------------------------------------------------------------------------------------

void View::splash(float x, int count, Color color) {
    for (int i = 0; i < count; ++i) {
        particles_.push_back({x + rnd(-8, 8), surface(x), rnd(-90, 90), rnd(-60, -40) * std::sqrt(static_cast<float>(count)), 620, 0,
                              rnd(0.5f, 1.1f), rnd(13, 20), pick(U"~'.*o:", rnd(0, 1)), mix(kFoam, color, rnd(0, 0.6f))});
    }
}

void View::update(const Game& game, const std::vector<Happening>& happenings, float dt) {
    time_ += dt;
    shake_ = std::max(0.0f, shake_ - dt);
    gold_banner_ += dt;

    for (const Happening& happening : happenings) {
        if (const auto* e = std::get_if<Dropped>(&happening); e && game.fishers().contains(e->id)) {
            splash(game.fishers().at(e->id).x * kUnit, 5, kFoam);
        }
        if (const auto* e = std::get_if<Hooked>(&happening)) {
            const float x = e->creature.x * kUnit, y = kSurface + e->creature.y * kUnit;
            for (int i = 0; i < 14; ++i) {
                particles_.push_back({x, y, rnd(-150, 150), rnd(-150, 110), -60, 0, rnd(0.4f, 0.8f), rnd(13, 20), pick(U"o°.*+", rnd(0, 1)), kFoam});
            }
            pops_.push_back({"!", x + 26, y - 20, 0, 40, kGold});
        }
        if (const auto* e = std::get_if<Landed>(&happening); e && game.fishers().contains(e->id)) {
            const float x = game.fishers().at(e->id).x * kUnit;
            const bool boot = e->creature.kind == Kind::Boot, golden = e->creature.kind == Kind::Golden;
            const Color color = sprite_of(e->creature.kind).body;
            splash(x, golden ? 90 : 10 + e->creature.weight / 4, golden ? kGold : kFoam);
            const float size = std::min(46.0f, 24 + 0.16f * static_cast<float>(e->creature.weight));
            pops_.push_back({boot ? "A BOOT?!" : "+" + kilos(e->creature.weight), std::clamp(x + 30, 80.0f, kWidth - 80.0f), 152, 0, boot ? 24 : size,
                             golden ? kGold : mix(color, WHITE, 0.45f)});
            landed_[e->id] = time_;
            piles_[e->id].push_back(e->creature.kind);
            if (e->creature.weight >= 70) shake_ = golden ? 0.6f : 0.2f;
        }
        if (const auto* e = std::get_if<Zapped>(&happening)) {
            const float x = e->x * kUnit, y = kSurface + e->y * kUnit;
            for (int i = 0; i < 26; ++i) {
                particles_.push_back({x, y, rnd(-260, 260), rnd(-260, 260), 0, 0, rnd(0.2f, 0.5f), rnd(14, 24), pick(U"*+xz/\\", rnd(0, 1)), mix(WHITE, kElectric, rnd(0, 1))});
            }
            pops_.push_back({"ZAP!", x, y - 30, 0, 38, kElectric});
        }
        if (std::holds_alternative<GoldenAppeared>(happening)) gold_banner_ = 0;
    }

    // Bubbles from the ground, from the fish and from hooks on their way down
    bool golden = false;
    for (const Creature& c : game.sea()) golden = golden || c.kind == Kind::Golden;
    for (const auto& [id, fisher] : game.fishers()) golden = golden || (fisher.hooked && fisher.hooked->kind == Kind::Golden);
    gold_ += ((golden ? 1.0f : 0.0f) - gold_) * std::min(1.0f, dt * 2);
    auto bubble = [&](float x, float y) {
        particles_.push_back({x, y, rnd(-6, 6), rnd(-30, -15), -45, 0, rnd(1.2f, 3.2f), rnd(10, 18), pick(U"o°.°", rnd(0, 1)), {150, 220, 240, 255}});
    };
    bubble_timer_ += dt;
    if (bubble_timer_ > 0.06f) {
        bubble_timer_ = 0;
        if (rnd(0, 1) < 0.12f) bubble(rnd(0, kWidth), 690);
        if (rnd(0, 1) < 0.5f) bubble(867 + rnd(-10, 10), 655);  // the chest
        for (const Creature& c : game.sea()) {
            if (c.kind != Kind::Boot && rnd(0, 1) < 0.012f) bubble((c.x + (c.speed > 0 ? 1.0f : -1.0f) * species(c.kind).half_w) * kUnit, kSurface + c.y * kUnit);
            if (c.kind == Kind::Golden) {
                particles_.push_back({c.x * kUnit + rnd(-100, 100), kSurface + c.y * kUnit + rnd(-45, 45), 0, 0, 25, 0, rnd(0.4f, 1), rnd(14, 24), pick(U"*+.✦", rnd(0, 1)), kGold});
            }
        }
        for (const auto& [id, fisher] : game.fishers()) {
            if (fisher.depth > 0.5f && (!fisher.rising || fisher.hooked)) bubble(fisher.x * kUnit + rnd(-4, 4), kSurface + fisher.depth * kUnit);
        }
    }
    if (game.phase() == Phase::Winner && game.winner() && rnd(0, 1) < dt * 5) {  // fireworks
        const float x = rnd(120, kWidth - 120), y = rnd(40, 130);
        const Color color = neon(static_cast<int>(rnd(0, 7.99f)));
        for (int i = 0; i < 45; ++i) {
            const float angle = rnd(0, 2 * PI), speed = rnd(40, 230);
            particles_.push_back({x, y, speed * std::cos(angle), speed * std::sin(angle), 90, 0, rnd(0.5f, 1.2f), rnd(14, 22), pick(U"*+x.o", rnd(0, 1)), mix(WHITE, color, rnd(0.3f, 1))});
        }
    }

    for (Particle& p : particles_) {
        p.vy += p.gravity * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.age += dt;
        // Bubbles burst at the surface
        if (p.gravity < 0 && p.y < surface(p.x) + 4) p.age = p.max_age;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.max_age; });
    for (Pop& pop : pops_) pop.age += dt;
    std::erase_if(pops_, [](const Pop& pop) { return pop.age > 1.1f; });
}

// ---- sprites ----------------------------------------------------------------------------------------

void View::draw_sprite(const Sprite& sprite, const Placed& placed) {
    const float cell_w = placed.size * kLetterRatio * placed.squash, cell_h = placed.size * kRow;
    const auto rows = static_cast<float>(sprite.lines.size()), columns = static_cast<float>(sprite.lines.front().size());

    rlPushMatrix();
    rlTranslatef(placed.at.x, placed.at.y, 0);
    rlRotatef(placed.turned, 0, 0, 1);
    // First all the squares behind the characters, then the characters
    for (const bool paper : {true, false}) {
        for (std::size_t row = 0; row < sprite.lines.size(); ++row) {
            const std::u32string_view line = sprite.lines[row];
            const float down = (static_cast<float>(row) + 0.5f) / rows;  // 0 = its back, 1 = its belly
            for (std::size_t column = 0; column < line.size(); ++column) {
                const char32_t symbol = line[column];
                if (symbol == U' ') continue;
                Color color = mix(sprite.body, WHITE, 0.22f * down);
                bool eye = false;
                for (const Sprite::Ink& ink : sprite.inks) {
                    if (ink.symbols.find(symbol) == std::u32string_view::npos) continue;
                    color = ink.color;
                    eye = symbol == U'o' || symbol == U'O' || symbol == U'@';
                }
                color = mix(color, kDeep, placed.dim);
                // The tail swings the most, the head hardly
                const float behind = 1 - (static_cast<float>(column) + 0.5f) / columns;
                const float side = placed.left ? -1.0f : 1.0f;
                float x = side * (static_cast<float>(column) + 0.5f - columns / 2) * cell_w;
                float y = (static_cast<float>(row) + 0.5f - rows / 2) * cell_h;
                y += placed.wiggle * behind * behind * std::sin(placed.phase + behind * 3.5f);
                x += placed.sway * down * down * std::sin(placed.phase - down * 4);
                if (paper) {
                    letter(U'█', x, y, placed.size * 1.02f, mix(color, {8, 10, 30, 255}, eye ? 0.9f : 0.42f + 0.2f * (1 - down)));
                } else {
                    letter(placed.left ? mirrored(symbol) : symbol, x, y, placed.size * 1.08f, mix(color, WHITE, 0.12f));
                }
            }
        }
    }
    rlPopMatrix();
}

void View::draw_creature(const Creature& creature, Vector2 at, bool hooked) {
    const Species& s = species(creature.kind);
    const Sprite& sprite = sprite_of(creature.kind);
    Placed placed;
    placed.at = at;
    // As big as in the rules, and heavier ones a bit bigger
    const float heavy = s.weight > 0 ? static_cast<float>(creature.weight) / (s.weight * 10) : 1;
    placed.size = 2 * s.half_w * kUnit / (static_cast<float>(sprite.lines.front().size()) * kLetterRatio) * (0.75f + 0.25f * heavy);
    placed.phase = time_ * (4 + 1.3f * std::abs(creature.speed)) + static_cast<float>(creature.id) * 2;
    placed.left = creature.speed < 0;
    placed.wiggle = placed.size * 0.55f;
    placed.dim = creature.kind == Kind::Golden ? 0 : 0.2f * std::clamp((at.y - kSurface) / kDepthPixels, 0.0f, 1.0f);
    switch (creature.kind) {
        case Kind::Jelly:
            placed.left = false;
            placed.wiggle = 0;
            placed.phase = time_ * 3 + static_cast<float>(creature.id);
            placed.sway = 9;
            placed.dim = 0;
            placed.squash = 1 + 0.12f * std::sin(placed.phase);  // it pumps
            break;
        case Kind::Boot:
            placed.wiggle = 0;
            placed.left = false;
            placed.turned = 25 * std::sin(time_ * 0.8f + static_cast<float>(creature.id));
            break;
        case Kind::Puffer: placed.wiggle *= 0.4f; break;
        default: break;
    }
    if (hooked) {  // hangs on the line with its mouth, and doesn't like it
        if (creature.kind != Kind::Boot) {
            placed.left = false;
            placed.turned = -90 + 9 * std::sin(time_ * 21);
            placed.wiggle *= 1.6f;
            placed.phase = time_ * 24;
        }
        placed.dim = 0;
    }
    draw_sprite(sprite, placed);
}

// ---- the picture ---------------------------------------------------------------------------------------

void View::draw_sea(const Game& game) {
    std::vector<Lamp> lamps;
    for (const auto& [id, fisher] : game.fishers()) {  // first, so that everyone always has theirs
        if (fisher.depth <= 0) continue;
        const bool zapped = fisher.zapped > 0;
        lamps.push_back({fisher.x * kUnit, kSurface + fisher.depth * kUnit, zapped ? 110.0f : 75.0f,
                         mix(BLACK, zapped ? kElectric : neon(fisher.look.color), zapped ? 0.5f + 0.5f * std::sin(time_ * 50) : 0.75f)});
    }
    auto shine = [&](const Creature& c, float x, float y) {
        const float pulse = 0.8f + 0.2f * std::sin(time_ * 3 + static_cast<float>(c.id));
        if (c.kind == Kind::Golden) lamps.push_back({x, y, 260, mix(BLACK, kSunny, 0.9f * pulse)});
        if (c.kind == Kind::Jelly) lamps.push_back({x, y, 95, mix(BLACK, kJelly.body, 0.75f * pulse)});
        if (c.kind == Kind::Angler) lamps.push_back({x + (c.speed > 0 ? 62.0f : -62.0f), y - 22, 90, mix(BLACK, {170, 255, 120, 255}, 0.8f * pulse)});
    };
    for (const auto& [id, fisher] : game.fishers()) {
        if (fisher.hooked) shine(*fisher.hooked, fisher.x * kUnit, kSurface + fisher.depth * kUnit);
    }
    for (const Creature& c : game.sea()) shine(c, c.x * kUnit, kSurface + c.y * kUnit);

    const int count = std::min(kMaxLamps, static_cast<int>(lamps.size()));
    std::array<Vector4, kMaxLamps> places{}, colors{};
    for (int i = 0; i < count; ++i) {
        const Lamp& lamp = lamps[static_cast<std::size_t>(i)];
        places[static_cast<std::size_t>(i)] = {lamp.x, lamp.y, lamp.radius, 0};
        colors[static_cast<std::size_t>(i)] = ColorNormalize(lamp.color);
    }
    SetShaderValue(sea_, GetShaderLocation(sea_, "time"), &time_, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sea_, GetShaderLocation(sea_, "gold"), &gold_, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sea_, GetShaderLocation(sea_, "lamp_count"), &count, SHADER_UNIFORM_INT);
    SetShaderValueV(sea_, GetShaderLocation(sea_, "lamps"), places.data(), SHADER_UNIFORM_VEC4, kMaxLamps);
    SetShaderValueV(sea_, GetShaderLocation(sea_, "lamp_colors"), colors.data(), SHADER_UNIFORM_VEC4, kMaxLamps);
    BeginShaderMode(sea_);
    const Texture2D& letters = letters_.texture;
    DrawTexturePro(letters, {0, 0, static_cast<float>(letters.width), static_cast<float>(letters.height)}, {0, 0, kWidth, kHeight}, {0, 0}, 0, WHITE);
    EndShaderMode();
}

// A wreck, corals, seaweed, a treasure and a crab. Nobody can catch any of them.
void View::draw_ground() {
    draw_sprite(kWreck, {.at = {300, 622}, .size = 15, .turned = -5, .dim = 0.45f});
    draw_sprite(kChest, {.at = {860, 668}, .size = 15, .turned = 4, .dim = 0.1f});
    const float walk = std::sin(time_ * 0.17f);
    draw_sprite(kCrab, {.at = {620 + 130 * walk, 683 - 2 * std::abs(std::sin(time_ * 9))}, .size = 13, .dim = 0.1f});

    // Seaweed: every leaf swings a bit later than the one below it
    constexpr std::array<Color, 3> greens = {{{40, 150, 95, 255}, {70, 185, 90, 255}, {30, 120, 110, 255}}};
    for (int i = 0; i < 26; ++i) {
        const float x = 20 + 49.5f * static_cast<float>(i) + 30 * hash2(i, 1);
        if ((x > 800 && x < 925) || (x > 215 && x < 400)) continue;
        const int leaves = 4 + static_cast<int>(9 * hash2(i, 2));
        for (int leaf = 0; leaf < leaves; ++leaf) {
            const float up = static_cast<float>(leaf);
            const float swing = up * 1.6f * std::sin(time_ * 1.2f + up * 0.35f + static_cast<float>(i));
            const Color color = mix(mix(greens[static_cast<std::size_t>(i % 3)], kDeep, 0.35f), {170, 235, 120, 255}, 0.4f * up / static_cast<float>(leaves));
            letter((leaf + i) % 2 ? U')' : U'(', x + swing, 692 - 12 * up, 21, color);
            if (leaf % 2 == i % 2) letter(leaf % 4 < 2 ? U'~' : U'\'', x + swing + ((leaf % 4 < 2) ? 8.0f : -8.0f), 690 - 12 * up, 18, color);
        }
    }
    // Corals: small trees of Y and v
    constexpr std::array<Color, 3> reds = {{{255, 105, 130, 255}, {255, 150, 90, 255}, {190, 110, 240, 255}}};
    constexpr std::array<std::u32string_view, 4> coral = {{U"* o * o", U"\\Y/ \\Y/", U" \\Y|Y/ ", U"  \\|/  "}};
    for (int i = 0; i < 9; ++i) {
        const float x = 70 + 143 * static_cast<float>(i) + 40 * hash2(i, 5);
        if (x > 800 && x < 925) continue;
        const Color color = mix(reds[static_cast<std::size_t>(i % 3)], kDeep, 0.3f);
        for (std::size_t row = 0; row < coral.size(); ++row) {
            for (std::size_t column = 0; column < coral[row].size(); ++column) {
                if (coral[row][column] == U' ') continue;
                letter(coral[row][column], x + 8 * static_cast<float>(column), 662 + 11 * static_cast<float>(row), 15, row == 0 ? mix(color, WHITE, 0.4f) : color);
            }
        }
    }
}

// The rod, the line and the hook, or what hangs on it
void View::draw_line(const Fisher& fisher, const Game&) {
    const float x = fisher.x * kUnit, sea = surface(x - 24);
    const bool pulling = fisher.hooked.has_value();
    const float bend = pulling ? 16 + 4 * std::sin(time_ * 20) : fisher.depth > 0 ? 3 : 0;
    const Color color = neon(fisher.look.color);

    // From the hand to the tip, bent when something pulls
    const Vector2 hand = {x - 22, sea - 34}, tip = {x, sea - 66 + bend}, over = {x - 8, sea - 76 + bend * 0.3f};
    Vector2 before = hand;
    for (int i = 1; i <= 7; ++i) {
        const float t = static_cast<float>(i) / 7, s = 1 - t;
        const Vector2 at = {s * s * hand.x + 2 * s * t * over.x + t * t * tip.x, s * s * hand.y + 2 * s * t * over.y + t * t * tip.y};
        const float angle = std::atan2(at.y - before.y, at.x - before.x) * RAD2DEG;
        screen_.turned("=", (at.x + before.x) / 2, (at.y + before.y) / 2, angle, 17 - 4 * t, {235, 190, 120, 255});
        before = at;
    }

    const float hook = fisher.depth > 0 ? kSurface + fisher.depth * kUnit : surface(x) - 14;
    const bool zapped = fisher.zapped > 0;
    const Color thread = zapped ? (seconds(time_, 14) < 0.5f ? WHITE : kElectric) : mix(color, WHITE, 0.35f);
    for (float y = tip.y + 6; y < hook - 8; y += 11) {
        const float shiver = pulling ? 1.5f * std::sin(time_ * 40 + y * 0.1f) : zapped ? 5 * std::sin(time_ * 60 + y * 0.4f) : 1.5f * std::sin(time_ * 2 + y * 0.02f);
        letter(zapped ? (static_cast<int>(y / 11) % 2 ? U'\\' : U'/') : U'|', x + shiver, y, 14, Fade(thread, 0.85f));
    }
    if (!fisher.hooked) {
        for (const Vector2 o : {Vector2{-1, 0}, Vector2{1, 0}, Vector2{0, 1}}) letter(U'J', x - 3 + o.x, hook + o.y, 27, {10, 12, 30, 255});
        letter(U'J', x - 3, hook, 27, mix(color, WHITE, 0.5f));
        return;
    }
    const Species& s = species(fisher.hooked->kind);
    const float hangs = fisher.hooked->kind == Kind::Boot ? s.half_h : s.half_w;
    // The higher it comes, the more of it is behind the water's edge: it's lifted in the end
    draw_creature(*fisher.hooked, {x, hook + hangs * kUnit * 0.9f}, true);
}

void View::draw_boat(net::PlayerId id, const Fisher& fisher, const Game& game) {
    const float x = fisher.x * kUnit - 24;
    const auto leader = game.leader();
    const float most = leader ? static_cast<float>(game.fishers().at(*leader).weight) : 1;
    const float load = 7 * static_cast<float>(fisher.weight) / std::max(most, 200.0f);  // a full boat lies deeper
    const float y = surface(x) - 6 + load;
    const float tilt = 3 * std::sin(time_ * 1.3f + x * 0.02f) + (fisher.hooked ? 4.0f : 0.0f);
    const Color color = neon(fisher.look.color);
    const auto landed = landed_.find(id);
    const float since = landed == landed_.end() ? 99 : time_ - landed->second;
    const bool happy = since < 0.8f || (game.phase() == Phase::Winner && game.winner() == id), zapped = fisher.zapped > 0;

    rlPushMatrix();
    rlTranslatef(x, y, 0);
    rlRotatef(tilt, 0, 0, 1);

    // The catch, piled up behind the seat
    const auto pile = piles_.find(id);
    if (pile != piles_.end()) {
        const std::size_t shown = std::min<std::size_t>(pile->second.size(), 6);
        for (std::size_t i = 0; i < shown; ++i) {
            const Kind kind = pile->second[pile->second.size() - shown + i];
            const float column = static_cast<float>(i < 3 ? i : i < 5 ? i - 3 : 0), row = i < 3 ? 0 : i < 5 ? 1 : 2;
            const Color fish = mix(sprite_of(kind).body, WHITE, 0.2f);
            screen_.turned(kind == Kind::Boot ? "L" : "<><", 12 + 15 * column + 7 * row, -17 - 10 * row, -14 + 28 * hash2(static_cast<int>(i), static_cast<int>(id)), 15, fish);
        }
    }

    // The fisher: the character from the lobby, sitting in the boat
    const Design& design = kDesigns[static_cast<std::size_t>(fisher.look.design)];
    const Hat& hat = kHats[static_cast<std::size_t>(fisher.look.hat)];
    std::u32string torso(design.torso), face(design.face);
    if (happy) {
        torso.front() = U'\\';
        torso.back() = U'/';
    }
    if (zapped) {
        face[1] = face[3] = U'x';
        if (seconds(time_, 14) < 0.5f) torso.front() = U'\\', torso.back() = U'/';
    }
    const float jump = happy ? 9 * std::abs(std::sin(time_ * 9)) : fisher.hooked ? 1.5f * std::sin(time_ * 20) : 0;
    const float px = -26 + (zapped ? rnd(-2, 2) : 0), py = -57 - jump;
    const std::array<std::u32string_view, 3> rows = {hat.art.empty() ? design.top : hat.art, face, torso};
    constexpr float size = 20;
    for (const bool paper : {true, false}) {
        for (std::size_t row = 0; row < rows.size(); ++row) {
            for (std::size_t column = 0; column < rows[row].size(); ++column) {
                const char32_t symbol = rows[row][column];
                // The face and the body are solid, also where they're empty
                if (symbol == U' ' && (row == 0 || !paper)) continue;
                const float cx = px + (static_cast<float>(column) - 2) * size * kLetterRatio, cy = py + static_cast<float>(row) * 17;
                const Color ink = zapped && seconds(time_, 14) < 0.5f ? WHITE : row == 1 ? mix(color, WHITE, 0.6f) : color;
                if (paper) letter(U'█', cx, cy, size, mix(ink, {12, 8, 34, 255}, 0.76f));
                else letter(symbol, cx, cy, size, ink);
            }
        }
    }
    draw_sprite(kHull, {.at = {0, 0}, .size = 15});
    screen_.turned(std::string(13, '~'), 0, -10, 0, 13, color);  // a stripe in their colour
    rlPopMatrix();

    // Water in front of the boat
    for (float w = x - 58; w <= x + 58; w += 8) {
        letter(seconds(w * 0.031f + time_, 1.4f) < 0.5f ? U'~' : U'^', w, surface(w) + 9, 15, Fade(kFoam, 0.8f));
    }
}

void View::draw_labels(net::PlayerId id, const Fisher& fisher, const Game& game) {
    const float x = std::clamp(fisher.x * kUnit - 34, 62.0f, kWidth - 62.0f);
    const bool first = game.leader() == id;
    const auto landed = landed_.find(id);
    const float since = landed == landed_.end() ? 99 : time_ - landed->second;
    const std::string weight = (first ? "*" : "") + kilos(fisher.weight) + (first ? "*" : "");
    const float size = (first ? 24.0f : 20.0f) + 12 * std::max(0.0f, 1 - since * 3);
    for (const bool shadow : {true, false}) {
        const float o = shadow ? 2.0f : 0.0f;
        screen_.turned(fisher.look.name, x + o, 82 + o, 0, 15, shadow ? Fade(BLACK, 0.7f) : mix(neon(fisher.look.color), WHITE, 0.25f));
        screen_.turned(weight, x + o, 101 + o, 0, size, shadow ? Fade(BLACK, 0.7f) : first ? kGold : WHITE);
    }
}

void View::draw_top(const Game& game) {
    if (game.phase() != Phase::Playing) return;
    const float left = game.time_left();
    const bool hurry = left <= 10;
    const float size = hurry ? 56 + 14 * std::fmod(left, 1.0f) : 48;
    const std::string text = std::to_string(static_cast<int>(std::ceil(left)));
    screen_.centered(text, 38 - size / 2 + 3, size, Fade(BLACK, 0.6f));
    screen_.centered(text, 35 - size / 2, size, hurry ? kDanger : kGold);
    if (gold_banner_ < 3) {
        const float pulse = 0.5f + 0.5f * std::sin(time_ * 14);
        const float big = 74 + 60 * std::max(0.0f, 1 - gold_banner_ * 4);
        const float fade = std::min(1.0f, 3 - gold_banner_);
        screen_.turned("* THE GOLDEN FISH! *", kWidth / 2 + 4, 334, 0, big, Fade(BLACK, 0.7f * fade));
        screen_.turned("* THE GOLDEN FISH! *", kWidth / 2, 330, 0, big, Fade(mix(kSunny, WHITE, pulse), fade));
    }
}

void View::draw_round_text(const Game& game) {
    const float t = game.phase_time();
    auto shadowed = [&](const std::string& text, float y, float size, Color color) {
        screen_.turned(text, kWidth / 2 + size * 0.04f, y + size * 0.04f, 0, size, Fade(BLACK, 0.75f * static_cast<float>(color.a) / 255));
        screen_.turned(text, kWidth / 2, y, 0, size, color);
    };
    switch (game.phase()) {
        case Phase::Countdown: {
            const float left = rules::kCountdownSeconds - t;
            const int number = std::max(1, static_cast<int>(std::ceil(left)));
            const float age = static_cast<float>(number) - left;  // 0 to 1 while this number shows
            shadowed(std::to_string(number), 400, 300 - 110 * age, Fade(kGold, 1 - 0.7f * age));
            shadowed("HOLD = the hook sinks     LET GO = it comes up", 565, 34, WHITE);
            shadowed("It takes the first thing it touches on the way up. The heaviest catch wins!", 605, 21, kGold);
            break;
        }
        case Phase::Playing:
            if (t < 0.9f) shadowed("FISH!", 400, 200, Fade(kMint, 1 - t / 0.9f));
            break;
        case Phase::Winner:
        case Phase::Over:
            if (!game.winner()) {
                shadowed("Nobody caught anything!", 400, 60, WHITE);
                break;
            }
            const Fisher& winner = game.fishers().at(*game.winner());
            shadowed(to_utf8(winner.look.name) + " WINS!", 340, 110, neon(winner.look.color));
            shadowed(kilos(winner.weight) + " with " + std::to_string(winner.caught) + " fish", 420, 40, WHITE);
            // The biggest single fish is something to be proud of too
            const Fisher* best = &winner;
            for (const auto& [id, fisher] : game.fishers()) {
                if (fisher.best > best->best) best = &fisher;
            }
            shadowed("Biggest fish: " + to_utf8(best->look.name) + ", " + std::string(species(best->best_kind).name) + ", " + kilos(best->best), 470, 28, kGold);
            break;
    }
}

void View::draw(const Game& game) {
    screen_.begin();
    draw_sea(game);
    draw_ground();

    // The big ones behind, so that the small ones can always be seen
    std::vector<const Creature*> order;
    for (const Creature& c : game.sea()) order.push_back(&c);
    std::sort(order.begin(), order.end(), [](const Creature* a, const Creature* b) {
        const float wa = species(a->kind).half_w, wb = species(b->kind).half_w;
        return wa != wb ? wa > wb : a->id < b->id;
    });
    for (const Creature* c : order) draw_creature(*c, {c->x * kUnit, kSurface + c->y * kUnit}, false);

    for (const auto& [id, fisher] : game.fishers()) draw_line(fisher, game);
    for (const auto& [id, fisher] : game.fishers()) draw_boat(id, fisher, game);
    for (const Particle& p : particles_) letter(p.symbol, p.x, p.y, p.size, Fade(p.color, 1 - p.age / p.max_age));
    for (const auto& [id, fisher] : game.fishers()) draw_labels(id, fisher, game);
    for (const Pop& pop : pops_) {
        const float y = pop.y - 42 * pop.age, fade = std::min(1.0f, 2.2f - 2 * pop.age);
        screen_.turned(pop.text, pop.x + 2, y + 2, 0, pop.size, Fade(BLACK, 0.7f * fade));
        screen_.turned(pop.text, pop.x, y, 0, pop.size, Fade(pop.color, fade));
    }
    draw_top(game);
    draw_round_text(game);
    screen_.end({rnd(-1, 1) * shake_ * 18, rnd(-1, 1) * shake_ * 18}, 0.45f);
}

}  // namespace hook_hope
