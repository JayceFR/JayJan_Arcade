// =============================================================================
// ASCII art look prototype for Red Light / Green Light.
// NOT the real game: 7 bots play automatically so you can see how it feels.
//
//   hold SPACE  walk as P1 ("YOU") R / G  force red / green light
//   C / V / H   change your character / colour / hat
//   ESC         quit
//
// How it's drawn:
//   1. Everything is written into a grid of characters (like a terminal).
//   2. The grid is rendered with a monospaced font into an off-screen texture.
//   3. That texture is drawn to the screen several times with effects:
//      glow (additive blur), screen shake, glitch slices, colour split,
//      scanlines and a vignette.
// =============================================================================

#include <raylib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr float kFontSize = 16.0f;
constexpr int kLanes = 8;
constexpr int kLaneTop = 12;        // first grid row of the lanes
constexpr int kLaneHeight = 4;      // figures are 4 rows tall
constexpr float kWalkSpeed = 7.0f;  // grid columns per second
constexpr float kGrace = 0.35f;     // seconds after red before moving counts

std::mt19937 rng{std::random_device{}()};
float rnd(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); }
int rndi(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); }

// ---- colour + noise helpers -------------------------------------------------

Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto lerp = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(x + (y - x) * t);
    };
    return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

float hash2(int x, int y) {
    unsigned h = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>(h ^ (h >> 16)) / 4294967295.0f;
}

// Smooth value noise in [0, 1].
float noise(float x, float y) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    const float top = hash2(xi, yi) + (hash2(xi + 1, yi) - hash2(xi, yi)) * fx;
    const float bot = hash2(xi, yi + 1) + (hash2(xi + 1, yi + 1) - hash2(xi, yi + 1)) * fx;
    return top + (bot - top) * fy;
}

// ---- the character grid -----------------------------------------------------

struct Cell {
    char32_t ch = U' ';
    Color color{};
};

struct Grid {
    int cols = 0, rows = 0;
    std::vector<Cell> cells;

    void resize(int c, int r) {
        cols = c;
        rows = r;
        cells.assign(static_cast<size_t>(c * r), Cell{});
    }
    void clear() { std::fill(cells.begin(), cells.end(), Cell{}); }

    // Spaces are transparent, so sprites don't erase what's behind them.
    void put(int x, int y, char32_t ch, Color color) {
        if (ch == U' ' || x < 0 || y < 0 || x >= cols || y >= rows) return;
        cells[static_cast<size_t>(y * cols + x)] = {ch, color};
    }
    void text(int x, int y, std::u32string_view s, Color color) {
        for (size_t i = 0; i < s.size(); ++i) put(x + static_cast<int>(i), y, s[i], color);
    }
};

// ---- game-ish state (just enough to animate) -----------------------------------

enum class Light { Green, Warning, Red };

struct Particle {
    float x, y, vx, vy, gravity, life, max_life;
    char32_t ch;
    Color color;
};

struct Player {
    int id = 0;
    // customisation (later: chosen on the phone)
    std::u32string name;
    int design = 0;       // index into kDesigns
    int hat = 0;          // index into kHats, 0 = none
    int color_index = 0;  // index into kNeon
    Color color{};
    bool human = false;
    float x = 0;
    bool walking = false;
    float anim = 0;
    float dust_timer = 0;
    // bot brain
    float nerve = 0;     // how long into the warning they keep walking
    float reaction = 0;  // how long after red they take to stop
    float pause = 0;     // random hesitation
    // caught: flying back to the start
    float caught_t = -1;
    float caught_from = 0;
    std::array<float, 5> trail{};  // previous positions for afterimages
    float trail_timer = 0;
};

const std::array<Color, kLanes> kNeon = {{
    {255, 60, 172, 255},   // hot pink
    {40, 230, 255, 255},   // cyan
    {160, 255, 60, 255},   // lime
    {255, 150, 30, 255},   // orange
    {170, 110, 255, 255},  // violet
    {255, 235, 60, 255},   // yellow
    {60, 140, 255, 255},   // electric blue
    {240, 240, 255, 255},  // white
}};

// ---- characters --------------------------------------------------------------
// Every character is 5 wide x 4 tall:
//   row 0  top    hair / ears / helmet (replaced by a hat if one is chosen)
//   row 1  face   drawn a bit brighter than the body
//   row 2  torso  must start with '/' and end with '\' (the arms)
//   row 3  legs   shared by everyone, animated while walking
constexpr int kSpriteW = 5;
constexpr int kSpriteH = 4;

struct Design {
    std::u32string_view name, top, face, torso;
};

const std::array<Design, 8> kDesigns = {{
    {U"BOLT", U" _I_ ", U"[o_o]", U"/[#]\\"},     // robot
    {U"SHADE", U"~___ ", U"(¬_¬)", U"/)#(\\"},    // ninja
    {U"BONES", U" ___ ", U"(×_×)", U"/{=}\\"},    // skeleton
    {U"NEKO", U"/\\_/\\", U"(o.o)", U"/(~)\\"},  // cat
    {U"ZORG", U" \\ / ", U"(O_O)", U"/|v|\\"},    // alien
    {U"SIR", U" ,^, ", U"[-=-]", U"/|+|\\"},      // knight
    {U"BOO", U" .-. ", U"(° °)", U"/~~~\\"},      // ghost
    {U"IMP", U" ^ ^ ", U"(ò_ó)", U"/)V(\\"},      // demon
}};

// Hats replace the top row. Index 0 = no hat (use the character's own top).
const std::array<std::u32string_view, 6> kHats = {U"", U"\\^^^/", U"_|█|_", U" ‾‾‾ ", U" ||| ", U"@‾‾‾@"};
const std::array<std::u32string_view, 6> kHatNames = {U"no hat", U"crown",  U"top hat",
                                                      U"halo",   U"mohawk", U"headphones"};

constexpr std::u32string_view kLegsStand = U" / \\ ";
const std::array<std::u32string_view, 2> kLegsWalk = {U" /  >", U"  |\\ "};

enum class Pose { Stand, Walk, Cheer };
constexpr std::u32string_view kGlitchChars = U"#%&@$▓▒░╳?!";

struct World {
    Grid grid;
    int start_x = 8, finish_x = 0;
    Light light = Light::Green;
    float light_t = 0, light_len = 3;
    float time = 0;
    float eye_open = 0;
    float shake = 0, glitch = 0, flash = 0;
    int winner = -1;
    float winner_t = 0;
    std::vector<Player> players;
    std::vector<Particle> particles;
};

int lane_row(int lane) { return kLaneTop + lane * kLaneHeight; }

void set_light(World& w, Light light) {
    w.light = light;
    w.light_t = 0;
    switch (light) {
        case Light::Green:
            w.light_len = rnd(1.5f, 4.5f);
            break;
        case Light::Warning:
            w.light_len = 0.8f;
            for (auto& p : w.players) p.nerve = rnd(0.1f, 1.4f);
            break;
        case Light::Red:
            w.light_len = rnd(2.0f, 3.5f);
            w.shake = 0.4f;
            w.glitch = 0.35f;
            w.flash = 1.0f;
            for (auto& p : w.players) p.reaction = rnd(0.05f, 0.5f);
            break;
    }
}

void shatter(World& w, Player& p, int lane) {
    for (int row = 0; row < kSpriteH; ++row) {
        for (int col = 0; col < kSpriteW; ++col) {
            w.particles.push_back({p.x + col, static_cast<float>(lane_row(lane) + row),
                                   -rnd(12, 35), rnd(-8, 3), 10, 0, rnd(0.6f, 1.1f),
                                   kGlitchChars[static_cast<size_t>(rndi(0, 10))],
                                   rndi(0, 1) ? p.color : Color{255, 40, 60, 255}});
        }
    }
    p.caught_t = 0;
    p.caught_from = p.x;
    w.shake = std::max(w.shake, 0.25f);
    w.glitch = std::max(w.glitch, 0.2f);
}

void update(World& w, float dt) {
    w.time += dt;
    w.shake = std::max(0.0f, w.shake - dt);
    w.glitch = std::max(0.0f, w.glitch - dt);
    w.flash = std::max(0.0f, w.flash - dt * 2.5f);

    if (IsKeyPressed(KEY_R)) set_light(w, Light::Red);
    if (IsKeyPressed(KEY_G)) set_light(w, Light::Green);

    // Light cycle
    w.light_t += dt;
    if (w.winner < 0 && w.light_t >= w.light_len) {
        set_light(w, w.light == Light::Green     ? Light::Warning
                     : w.light == Light::Warning ? Light::Red
                                                 : Light::Green);
    }

    // Eye opens on red, twitches during warning, sleeps on green.
    float target = 0.0f;
    if (w.light == Light::Warning) target = 0.12f + 0.1f * std::sin(w.time * 40.0f);
    if (w.light == Light::Red) target = 1.0f;
    w.eye_open += (target - w.eye_open) * std::min(1.0f, dt * 9.0f);

    // Winner celebration, then reset
    if (w.winner >= 0) {
        w.winner_t += dt;
        const Player& win = w.players[static_cast<size_t>(w.winner)];
        if (rnd(0, 1) < 0.6f) {
            w.particles.push_back({win.x + 2, static_cast<float>(lane_row(w.winner)), rnd(-12, 12),
                                   rnd(-18, -6), 14, 0, rnd(0.8f, 1.6f),
                                   U"*+x✦·"[static_cast<size_t>(rndi(0, 4))],
                                   kNeon[static_cast<size_t>(rndi(0, kLanes - 1))]});
        }
        if (w.winner_t > 4.0f) {
            for (auto& p : w.players) p.x = static_cast<float>(w.start_x);
            w.winner = -1;
            set_light(w, Light::Green);
        }
    }

    for (size_t i = 0; i < w.players.size(); ++i) {
        Player& p = w.players[i];
        const int lane = static_cast<int>(i);

        // Afterimage trail
        p.trail_timer += dt;
        if (p.trail_timer > 0.06f) {
            p.trail_timer = 0;
            std::rotate(p.trail.rbegin(), p.trail.rbegin() + 1, p.trail.rend());
            p.trail[0] = p.x;
        }

        if (w.winner >= 0) {
            p.walking = false;
            continue;
        }

        if (p.caught_t >= 0) {  // flying back to the start
            p.caught_t += dt;
            const float k = std::min(1.0f, p.caught_t / 0.9f);
            const float ease = 1 - (1 - k) * (1 - k) * (1 - k);
            p.x = p.caught_from + (w.start_x - p.caught_from) * ease;
            p.walking = false;
            if (k >= 1.0f) p.caught_t = -1;
            continue;
        }

        // Customisation (on the phone later, keyboard for now)
        if (p.human) {
            if (IsKeyPressed(KEY_C)) p.design = (p.design + 1) % static_cast<int>(kDesigns.size());
            if (IsKeyPressed(KEY_H)) p.hat = (p.hat + 1) % static_cast<int>(kHats.size());
            if (IsKeyPressed(KEY_V)) {
                p.color_index = (p.color_index + 1) % kLanes;
                p.color = kNeon[static_cast<size_t>(p.color_index)];
            }
        }

        // Decide whether to walk
        if (p.human) {
            p.walking = IsKeyDown(KEY_SPACE);
        } else {
            p.pause = std::max(0.0f, p.pause - dt);
            if (w.light == Light::Green) {
                if (p.pause <= 0 && rnd(0, 1) < dt * 0.4f) p.pause = rnd(0.2f, 0.7f);
                p.walking = p.pause <= 0;
            } else if (w.light == Light::Warning) {
                p.walking = p.walking && w.light_t < p.nerve;  // only already-walking bots continue
            } else {
                p.walking = p.walking && w.light_t < p.reaction;
            }
        }

        if (p.walking) {
            p.x += kWalkSpeed * dt;
            p.anim += dt;
            p.dust_timer += dt;
            if (p.dust_timer > 0.07f) {
                p.dust_timer = 0;
                w.particles.push_back({p.x + 1, static_cast<float>(lane_row(lane) + 3), -rnd(2, 6),
                                       -rnd(0, 2), 3, 0, rnd(0.4f, 0.8f),
                                       U".,'`"[static_cast<size_t>(rndi(0, 3))], p.color});
            }
        }

        if (w.light == Light::Red && w.light_t > kGrace && p.walking) shatter(w, p, lane);

        if (p.x >= w.finish_x) {
            w.winner = lane;
            w.winner_t = 0;
            w.flash = 0.6f;
        }
    }

    for (auto& pt : w.particles) {
        pt.vy += pt.gravity * dt;
        pt.x += pt.vx * dt;
        pt.y += pt.vy * dt;
        pt.life += dt;
    }
    std::erase_if(w.particles, [](const Particle& pt) { return pt.life >= pt.max_life; });
}

// ---- drawing into the grid ----------------------------------------------------

Color light_tint(Light light) {
    switch (light) {
        case Light::Green: return {20, 200, 140, 255};
        case Light::Warning: return {230, 170, 30, 255};
        case Light::Red: return {230, 30, 50, 255};
    }
    return WHITE;
}

void draw_background(World& w) {
    Grid& g = w.grid;
    const Color tint = light_tint(w.light);
    constexpr std::u32string_view ramp = U" .·:-=+*#";

    for (int y = 0; y < g.rows; ++y) {
        for (int x = 0; x < g.cols; ++x) {
            if (y < kLaneTop - 2) {  // sky: twinkling stars
                const float h = hash2(x, y);
                if (h > 0.985f) {
                    const float tw = 0.5f + 0.5f * std::sin(w.time * 3.0f + h * 100.0f);
                    g.put(x, y, tw > 0.8f ? U'+' : U'.',
                          Fade(Color{150, 170, 255, 255}, 0.2f + 0.6f * tw));
                }
                continue;
            }
            // flowing noise field behind the lanes
            const float n = noise(x * 0.07f + w.time * 0.5f, y * 0.25f - w.time * 0.2f);
            const float n2 = n * n;
            const auto idx = static_cast<size_t>(n2 * (ramp.size() - 1));
            g.put(x, y, ramp[idx], Fade(tint, 0.08f + 0.22f * n2));
        }
    }
}

void draw_eye(World& w, float aspect) {
    Grid& g = w.grid;
    const float cx = g.cols / 2.0f, cy = 4.6f, rx = 30.0f, ry = 3.9f;
    const float open = w.eye_open;
    const float look = w.light == Light::Red ? std::sin(w.time * 1.7f) : 0.0f;
    const float px = cx + look * rx * 0.45f, py = cy;
    const Color tint = light_tint(w.light);

    for (int y = static_cast<int>(cy - ry - 2); y <= static_cast<int>(cy + ry + 1); ++y) {
        for (int x = static_cast<int>(cx - rx); x <= static_cast<int>(cx + rx); ++x) {
            const float nx = (x - cx) / rx, ny = (y - cy) / ry;
            if (std::abs(nx) > 1) continue;
            const float lid = open * (1 - nx * nx);  // half-height of the opening

            if (std::abs(ny) < lid) {
                // Inside the eye: pupil, iris, sclera
                const float dx = (x - px) / (ry * aspect), dy = (y - py) / ry;
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d < 0.3f) {
                    g.put(x, y, U'█', Color{25, 0, 8, 255});
                } else if (d < 0.85f) {
                    const float a = std::atan2(dy, dx) + w.time * 0.8f;
                    constexpr std::u32string_view rays = U"-\\|/";
                    const auto k = static_cast<size_t>(std::fmod(std::abs(a) * 4 / 3.14159f, 4.0f));
                    const float pulse = 0.75f + 0.25f * std::sin(w.time * 10);
                    g.put(x, y, rays[k],
                          Fade(mix(Color{255, 200, 80, 255}, tint, (d - 0.3f) / 0.55f), pulse));
                } else {
                    const bool vein = noise(x * 0.45f, y * 0.9f) > 0.7f;
                    g.put(x, y, vein ? U'~' : U'·',
                          vein ? Color{200, 40, 50, 200} : Color{210, 200, 190, 140});
                }
            } else if (std::abs(ny) < lid + 0.24f) {
                // Eyelid edge: pick a character that follows the curve's slope
                const float slope = 2 * open * nx * ry / rx;  // rows per column
                char32_t ch = ny < 0 ? U'_' : U'-';
                if (slope > 0.3f) ch = ny < 0 ? U'\\' : U'/';
                if (slope < -0.3f) ch = ny < 0 ? U'/' : U'\\';
                g.put(x, y, ch, mix(Color{150, 150, 175, 255}, tint, 0.4f + 0.6f * open));
            } else if (x % 3 == 0 && std::abs(nx) < 0.85f) {
                // Lashes: point up when open, droop down when asleep
                const bool asleep = open < 0.3f;
                const bool row_ok = asleep ? (ny > lid + 0.2f && ny < lid + 0.5f)
                                           : (ny < 0 && ny > -(lid + 0.55f));
                if (row_ok) {
                    const bool left = nx < -0.3f, right = nx > 0.3f;
                    char32_t ch = U'|';
                    if (left) ch = asleep ? U'/' : U'\\';
                    if (right) ch = asleep ? U'\\' : U'/';
                    g.put(x, y, ch, Fade(Color{140, 140, 165, 255}, 0.75f));
                }
            }
        }
    }
    // Specular highlight
    if (open > 0.5f) g.put(static_cast<int>(px - 2), static_cast<int>(py - 1), U'•', WHITE);

    // Red light: the gaze sweeps the field as a scanning beam
    if (w.light == Light::Red) {
        const float beam_x = cx + look * (g.cols * 0.42f);
        for (int y = kLaneTop; y < kLaneTop + kLanes * kLaneHeight; ++y) {
            for (int x = static_cast<int>(beam_x) - 3; x <= static_cast<int>(beam_x) + 3; ++x) {
                const float fall = 1 - std::abs(x - beam_x) / 4.0f;
                g.put(x, y, fall > 0.6f ? U'▒' : U'░', Fade(Color{255, 30, 50, 255}, 0.25f * fall));
            }
        }
        // dotted line from the eye down to the beam
        for (int i = 0; i < 12; ++i) {
            const float t = i / 12.0f;
            g.put(static_cast<int>(px + (beam_x - px) * t), static_cast<int>(cy + ry + t * 8),
                  U'·', Fade(Color{255, 60, 70, 255}, 0.6f));
        }
    }
}

void draw_character(Grid& g, int x, int y, const Player& p, Pose pose, Color color) {
    const Design& d = kDesigns[static_cast<size_t>(p.design)];
    Color face = mix(color, WHITE, 0.55f);
    face.a = color.a;

    g.text(x, y, p.hat == 0 ? d.top : kHats[static_cast<size_t>(p.hat)], color);
    g.text(x, y + 1, d.face, face);
    if (pose == Pose::Cheer) {  // arms up
        std::u32string torso(d.torso);
        torso.front() = U'\\';
        torso.back() = U'/';
        g.text(x, y + 2, torso, color);
    } else {
        g.text(x, y + 2, d.torso, color);
    }
    const auto legs = pose == Pose::Walk ? kLegsWalk[static_cast<size_t>(p.anim * 8) % 2] : kLegsStand;
    g.text(x, y + 3, legs, color);
}

void draw_lanes(World& w) {
    Grid& g = w.grid;
    for (size_t i = 0; i < w.players.size(); ++i) {
        const Player& p = w.players[i];
        const int top = lane_row(static_cast<int>(i));

        g.text(1, top + 1, std::u32string_view(p.name).substr(0, 6), p.color);
        for (int x = w.start_x; x < w.finish_x; x += 2) g.put(x, top + 3, U'·', Fade(p.color, 0.15f));
        for (int row = 0; row < kSpriteH; ++row) g.put(w.start_x - 1, top + row, U'┊', Fade(WHITE, 0.2f));

        // Finish line: pulsing checker
        const float pulse = 0.6f + 0.4f * std::sin(w.time * 4 + i);
        for (int row = 0; row < kSpriteH; ++row) {
            const bool odd = (row + static_cast<int>(i)) % 2;
            g.put(w.finish_x + 3, top + row, odd ? U'▓' : U'░', Fade(Color{255, 230, 150, 255}, pulse));
            g.put(w.finish_x + 4, top + row, odd ? U'░' : U'▓', Fade(Color{255, 230, 150, 255}, pulse));
        }
    }
}

void draw_players(World& w) {
    Grid& g = w.grid;
    for (size_t i = 0; i < w.players.size(); ++i) {
        const Player& p = w.players[i];
        const int top = lane_row(static_cast<int>(i));
        const int x = static_cast<int>(std::round(p.x));

        if (p.caught_t >= 0) {  // glitching back to start
            for (int row = 0; row < kSpriteH; ++row)
                for (int col = 0; col < kSpriteW; ++col)
                    if (rnd(0, 1) < 0.7f)
                        g.put(x + col, top + row, kGlitchChars[static_cast<size_t>(rndi(0, 10))],
                              rndi(0, 1) ? p.color : Color{255, 40, 60, 255});
            continue;
        }

        // Afterimages while moving
        if (p.walking) {
            for (size_t t = 1; t < p.trail.size(); ++t) {
                const int tx = static_cast<int>(std::round(p.trail[t]));
                if (tx < x) draw_character(g, tx, top, p, Pose::Stand, Fade(p.color, 0.25f / t));
            }
        }

        Pose pose = Pose::Stand;
        if (w.winner == static_cast<int>(i)) pose = Pose::Cheer;
        else if (p.walking) pose = Pose::Walk;

        Color c = p.color;
        if (w.light == Light::Red && !p.walking) c = mix(p.color, Color{200, 230, 255, 255}, 0.45f);  // frozen
        draw_character(g, x, top, p, pose, c);
    }
}

void draw_particles(World& w) {
    for (const auto& pt : w.particles) {
        const float k = 1 - pt.life / pt.max_life;
        w.grid.put(static_cast<int>(std::round(pt.x)), static_cast<int>(std::round(pt.y)), pt.ch,
                   Fade(pt.color, k));
    }
}

// ---- rendering the grid + post effects -----------------------------------------

void render_grid(const Grid& g, const Font& font, Vector2 cell) {
    for (int y = 0; y < g.rows; ++y) {
        for (int x = 0; x < g.cols; ++x) {
            const Cell& c = g.cells[static_cast<size_t>(y * g.cols + x)];
            if (c.ch == U' ') continue;
            DrawTextCodepoint(font, static_cast<int>(c.ch), {x * cell.x, y * cell.y}, kFontSize, c.color);
        }
    }
}

void draw_banner(const World& w, const Font& font) {
    const char* text = w.light == Light::Green     ? "GREEN LIGHT"
                       : w.light == Light::Warning ? "TURNING . . ."
                                                   : "RED LIGHT";
    if (w.winner >= 0) text = TextFormat("PLAYER %d WINS", w.winner + 1);
    const float size = 40;
    Color color = w.winner >= 0 ? kNeon[static_cast<size_t>(w.winner)] : light_tint(w.light);
    if (w.light == Light::Warning && std::sin(w.time * 30) > 0) color = Fade(color, 0.4f);

    const Vector2 measure = MeasureTextEx(font, text, size, 4);
    float x = (kScreenW - measure.x) / 2;
    const float y = 9.0f * kFontSize;
    // draw letter by letter so red light can jitter each one
    for (const char* ch = text; *ch; ++ch) {
        const char letter[2] = {*ch, 0};
        const float jitter = w.light == Light::Red && w.winner < 0 ? 2.5f : 0.0f;
        DrawTextEx(font, letter, {x + rnd(-jitter, jitter), y + rnd(-jitter, jitter)}, size, 0, color);
        x += MeasureTextEx(font, letter, size, 0).x + 4;
    }
}

}  // namespace

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(kScreenW, kScreenH, "Red Light / Green Light - ASCII prototype");
    SetTargetFPS(60);

    // Monospaced font with the box/block characters we use.
    std::vector<int> codepoints;
    for (int c = 32; c < 127; ++c) codepoints.push_back(c);
    auto add = [&codepoints](std::u32string_view text) {
        for (char32_t c : text) codepoints.push_back(static_cast<int>(c));
    };
    add(U"·•░▒▓█▀▄┊╳✦");
    for (const auto& d : kDesigns) {
        add(d.top);
        add(d.face);
        add(d.torso);
    }
    for (const auto& hat : kHats) add(hat);
    Font font = LoadFontEx("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 64,
                           codepoints.data(), static_cast<int>(codepoints.size()));
    if (font.texture.id == 0) font = GetFontDefault();
    SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);

    const Vector2 cell = {MeasureTextEx(font, "M", kFontSize, 0).x, kFontSize};
    const float aspect = cell.y / cell.x;  // cells are taller than wide

    World w;
    w.grid.resize(static_cast<int>(kScreenW / cell.x), static_cast<int>(kScreenH / cell.y));
    w.finish_x = w.grid.cols - 9;
    std::array<int, kLanes> designs = {0, 1, 2, 3, 4, 5, 6, 7};
    std::shuffle(designs.begin(), designs.end(), rng);
    for (int i = 0; i < kLanes; ++i) {
        Player p;
        p.id = i;
        p.human = (i == 0);
        p.design = designs[static_cast<size_t>(i)];
        p.hat = rndi(0, 1) ? 0 : rndi(1, static_cast<int>(kHats.size()) - 1);
        p.color_index = i;
        p.color = kNeon[static_cast<size_t>(i)];
        p.name = p.human ? U"YOU" : std::u32string(kDesigns[static_cast<size_t>(p.design)].name);
        p.x = static_cast<float>(w.start_x);
        p.trail.fill(p.x);
        w.players.push_back(p);
    }
    set_light(w, Light::Green);

    RenderTexture2D scene = LoadRenderTexture(kScreenW, kScreenH);
    const Rectangle src = {0, 0, static_cast<float>(kScreenW), -static_cast<float>(kScreenH)};

    while (!WindowShouldClose()) {
        update(w, GetFrameTime());

        // 1. Build the character grid
        w.grid.clear();
        draw_background(w);
        draw_eye(w, aspect);
        draw_lanes(w);
        draw_players(w);
        draw_particles(w);
        const Player& you = w.players[0];
        std::u32string hud = U"[SPACE] walk   [C] character   [V] colour   [H] hat   [R]/[G] light"
                             U"      YOU: ";
        hud += kDesigns[static_cast<size_t>(you.design)].name;
        hud += U" + ";
        hud += kHatNames[static_cast<size_t>(you.hat)];
        w.grid.text(1, w.grid.rows - 1, hud, Fade(WHITE, 0.4f));

        // 2. Render it into an off-screen texture
        BeginTextureMode(scene);
        ClearBackground({5, 5, 9, 255});
        render_grid(w.grid, font, cell);
        draw_banner(w, font);
        EndTextureMode();

        // 3. Composite with effects
        BeginDrawing();
        ClearBackground(BLACK);
        const Vector2 shake = {rnd(-1, 1) * w.shake * 14, rnd(-1, 1) * w.shake * 14};
        DrawTextureRec(scene.texture, src, shake, WHITE);

        BeginBlendMode(BLEND_ADDITIVE);  // glow: blurred copies added on top
        for (const Vector2 o : {Vector2{-2, 0}, Vector2{2, 0}, Vector2{0, -2}, Vector2{0, 2},
                                Vector2{-4, -4}, Vector2{4, 4}}) {
            DrawTextureRec(scene.texture, src, {shake.x + o.x, shake.y + o.y}, Fade(WHITE, 0.12f));
        }
        if (w.flash > 0) {  // colour split when the light turns red
            DrawTextureRec(scene.texture, src, {shake.x + 6 * w.flash, shake.y}, Fade(RED, 0.5f * w.flash));
            DrawTextureRec(scene.texture, src, {shake.x - 6 * w.flash, shake.y}, Fade(BLUE, 0.5f * w.flash));
        }
        EndBlendMode();

        if (w.glitch > 0) {  // horizontal glitch slices
            for (int i = 0; i < 7; ++i) {
                const float y = rnd(0, kScreenH), h = rnd(4, 28);
                const Rectangle slice = {0, kScreenH - y - h, static_cast<float>(kScreenW), -h};
                DrawTextureRec(scene.texture, slice, {rnd(-50, 50) * w.glitch / 0.35f, y}, WHITE);
            }
        }
        if (w.flash > 0) DrawRectangle(0, 0, kScreenW, kScreenH, Fade(RED, 0.18f * w.flash));

        for (int y = 0; y < kScreenH; y += 3) DrawRectangle(0, y, kScreenW, 1, {0, 0, 0, 70});  // scanlines
        DrawRectangleGradientV(0, 0, kScreenW, 110, {0, 0, 0, 200}, {0, 0, 0, 0});  // vignette
        DrawRectangleGradientV(0, kScreenH - 110, kScreenW, 110, {0, 0, 0, 0}, {0, 0, 0, 200});
        DrawRectangleGradientH(0, 0, 140, kScreenH, {0, 0, 0, 200}, {0, 0, 0, 0});
        DrawRectangleGradientH(kScreenW - 140, 0, 140, kScreenH, {0, 0, 0, 0}, {0, 0, 0, 200});
        EndDrawing();
    }

    UnloadRenderTexture(scene);
    UnloadFont(font);
    CloseWindow();
}
