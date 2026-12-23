#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include <rlgl.h>

#include "characters.hpp"

namespace {

// Everything is drawn at this size, then scaled to the window.
constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr float kFontSize = 16.0f;

// Grid layout, in characters.
constexpr int kFieldTop = 12;   // first row of the running field
constexpr int kFieldRows = 32;  // shared evenly between the players
constexpr int kStartCol = 10;
constexpr int kSpriteW = 5;
constexpr int kSpriteH = 4;

constexpr std::u32string_view kGlitchChars = U"#%&@$▓▒░╳?!";
constexpr std::u32string_view kLegsStand = U" / \\ ";
constexpr std::array<std::u32string_view, 2> kLegsWalk = {U" /  >", U"  |\\ "};

constexpr Color kCaughtRed = {255, 40, 60, 255};
constexpr Color kGold = {255, 230, 150, 255};

Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto lerp = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(x + (y - x) * t);
    };
    return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

Color neon(int index) {
    const Neon& c = kColors[static_cast<std::size_t>(index)];
    return {c.r, c.g, c.b, 255};
}

Color light_tint(Light light) {
    switch (light) {
        case Light::Green: return {20, 200, 140, 255};
        case Light::Warning: return {230, 170, 30, 255};
        case Light::Red: return {230, 30, 50, 255};
    }
    return WHITE;
}

// The light only matters while playing.
Light shown_light(const Game& game) {
    return game.phase() == Phase::Playing ? game.light() : Light::Green;
}

// A fixed "random" number in [0, 1] for each grid position.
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
    const float bottom = hash2(xi, yi + 1) + (hash2(xi + 1, yi + 1) - hash2(xi, yi + 1)) * fx;
    return top + (bottom - top) * fy;
}

}  // namespace

// ---- Grid ---------------------------------------------------------------------

void Grid::resize(int new_cols, int new_rows) {
    cols = new_cols;
    rows = new_rows;
    cells.assign(static_cast<std::size_t>(cols * rows), Cell{});
}

void Grid::clear() { std::fill(cells.begin(), cells.end(), Cell{}); }

void Grid::put(int x, int y, char32_t ch, Color color) {
    if (ch == U' ' || x < 0 || y < 0 || x >= cols || y >= rows) return;
    cells[static_cast<std::size_t>(y * cols + x)] = {ch, color};
}

void Grid::text(int x, int y, std::u32string_view s, Color color) {
    for (std::size_t i = 0; i < s.size(); ++i) put(x + static_cast<int>(i), y, s[i], color);
}

// ---- setup --------------------------------------------------------------------

View::View(std::string join_url) : join_url_(std::move(join_url)) {
    // A font image only contains the characters we ask for: ASCII, accented
    // Latin letters (for names) and whatever the art uses.
    std::vector<int> codepoints;
    for (int c = 32; c < 127; ++c) codepoints.push_back(c);
    for (int c = 0xA0; c < 0x180; ++c) codepoints.push_back(c);
    for (const char32_t c : std::u32string_view(U"•░▒▓█┊╳✦‾")) codepoints.push_back(static_cast<int>(c));

    font_ = LoadFontEx("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 64,
                       codepoints.data(), static_cast<int>(codepoints.size()));
    if (font_.texture.id == 0) font_ = GetFontDefault();
    SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);

    cell_ = {MeasureTextEx(font_, "M", kFontSize, 0).x, kFontSize};
    grid_.resize(static_cast<int>(kWidth / cell_.x), static_cast<int>(kHeight / cell_.y));

    scene_ = LoadRenderTexture(kWidth, kHeight);
    final_ = LoadRenderTexture(kWidth, kHeight);
    SetTextureFilter(final_.texture, TEXTURE_FILTER_BILINEAR);
}

View::~View() {
    UnloadRenderTexture(final_);
    UnloadRenderTexture(scene_);
    UnloadFont(font_);
}

// ---- helpers --------------------------------------------------------------------

float View::rnd(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(rng_);
}

char32_t View::pick(std::u32string_view chars) {
    return chars[std::uniform_int_distribution<std::size_t>(0, chars.size() - 1)(rng_)];
}

// The rules measure steps; the screen measures columns.
float View::column(const Player& player) const {
    const float finish = static_cast<float>(grid_.cols - 9);
    const float progress = std::min(1.0f, player.distance / rules::kTrackLength);
    return kStartCol + (finish - kStartCol) * progress;
}

// Splits the field into one equal band per player, with the figure centred.
int View::lane_top(std::size_t index, std::size_t count) const {
    const int band = kFieldRows / static_cast<int>(std::max<std::size_t>(count, 1));
    return kFieldTop + band * static_cast<int>(index) + (band - kSpriteH) / 2;
}

int View::lane_of(const Game& game, net::PlayerId id) const {
    const auto& players = game.players();
    const auto it = players.find(id);
    return lane_top(static_cast<std::size_t>(std::distance(players.begin(), it)), players.size());
}

// ---- animation --------------------------------------------------------------------

void View::update(const Game& game, const std::vector<Happening>& happenings, float dt) {
    time_ += dt;
    shake_ = std::max(0.0f, shake_ - dt);
    glitch_ = std::max(0.0f, glitch_ - dt);
    flash_ = std::max(0.0f, flash_ - dt * 2.5f);

    // Big reactions to things that just happened
    for (const Happening& happening : happenings) {
        if (const auto* light = std::get_if<LightChanged>(&happening);
            light && light->light == Light::Red) {
            shake_ = 0.4f;
            glitch_ = 0.35f;
            flash_ = 1.0f;
        }
        if (std::holds_alternative<PlayerWon>(happening)) flash_ = 0.6f;
        if (const auto* caught = std::get_if<PlayerCaught>(&happening);
            caught && game.players().contains(caught->id)) {
            // The figure shatters into glitch characters
            Player where;
            where.distance = caught->distance;
            const Color color = neon(game.players().at(caught->id).look.color);
            const int top = lane_of(game, caught->id);
            for (int row = 0; row < kSpriteH; ++row) {
                for (int col = 0; col < kSpriteW; ++col) {
                    particles_.push_back({column(where) + col, static_cast<float>(top + row),
                                          -rnd(12, 35), rnd(-8, 3), 10, 0, rnd(0.6f, 1.1f),
                                          pick(kGlitchChars), rnd(0, 1) < 0.5f ? color : kCaughtRed});
                }
            }
            shake_ = std::max(shake_, 0.25f);
            glitch_ = std::max(glitch_, 0.2f);
        }
    }

    // The eye sleeps on green, twitches on the warning and opens on red.
    const Light light = shown_light(game);
    float target = 0.0f;
    if (light == Light::Warning) target = 0.12f + 0.1f * std::sin(time_ * 40.0f);
    if (light == Light::Red) target = 1.0f;
    eye_open_ += (target - eye_open_) * std::min(1.0f, dt * 9.0f);

    // Trails and dust
    std::erase_if(motion_, [&](const auto& entry) { return !game.players().contains(entry.first); });
    for (const auto& [id, player] : game.players()) {
        const float x = column(player);
        auto [it, is_new] = motion_.try_emplace(id);
        Motion& motion = it->second;
        if (is_new) motion.trail.fill(x);

        motion.trail_timer += dt;
        if (motion.trail_timer > 0.06f) {
            motion.trail_timer = 0;
            std::rotate(motion.trail.rbegin(), motion.trail.rbegin() + 1, motion.trail.rend());
            motion.trail[0] = x;
        }
        if (!player.walking) continue;
        motion.walk_time += dt;
        motion.dust_timer += dt;
        if (motion.dust_timer > 0.07f) {
            motion.dust_timer = 0;
            particles_.push_back({x + 1, static_cast<float>(lane_of(game, id) + 3), -rnd(2, 6),
                                  -rnd(0, 2), 3, 0, rnd(0.4f, 0.8f), pick(U".,'`"),
                                  neon(player.look.color)});
        }
    }

    // Fireworks for the winner
    if (game.winner() && rnd(0, 1) < dt * 40) {
        const Player& winner = game.players().at(*game.winner());
        particles_.push_back({column(winner) + 2, static_cast<float>(lane_of(game, *game.winner())),
                              rnd(-30, 8), rnd(-18, -6), 14, 0, rnd(0.8f, 1.6f), pick(U"*+x✦·"),
                              neon(static_cast<int>(rnd(0, kColors.size() - 0.01f)))});
    }

    for (Particle& p : particles_) {
        p.vy += p.gravity * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.life += dt;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.life >= p.max_life; });
}

// ---- drawing into the grid ------------------------------------------------------------

void View::draw_background(Color tint) {
    constexpr std::u32string_view ramp = U" .·:-=+*#";  // from empty to dense

    for (int y = 0; y < grid_.rows; ++y) {
        for (int x = 0; x < grid_.cols; ++x) {
            if (y < kFieldTop - 2) {  // sky: twinkling stars
                const float h = hash2(x, y);
                if (h > 0.985f) {
                    const float twinkle = 0.5f + 0.5f * std::sin(time_ * 3.0f + h * 1000.0f);
                    grid_.put(x, y, twinkle > 0.8f ? U'+' : U'.',
                              Fade(Color{150, 170, 255, 255}, 0.2f + 0.6f * twinkle));
                }
                continue;
            }
            const float n = noise(x * 0.07f + time_ * 0.5f, y * 0.25f - time_ * 0.2f);
            const float n2 = n * n;
            grid_.put(x, y, ramp[static_cast<std::size_t>(n2 * (ramp.size() - 1))],
                      Fade(tint, 0.08f + 0.22f * n2));
        }
    }
}

void View::draw_eye(Color tint, bool red) {
    const float aspect = cell_.y / cell_.x;  // characters are taller than wide
    const float cx = grid_.cols / 2.0f, cy = 4.6f, rx = 30.0f, ry = 3.9f;
    const float open = eye_open_;
    const float look = red ? std::sin(time_ * 1.7f) : 0.0f;
    const float px = cx + look * rx * 0.45f;  // pupil

    for (int y = 0; y <= static_cast<int>(cy + ry + 1); ++y) {
        for (int x = static_cast<int>(cx - rx); x <= static_cast<int>(cx + rx); ++x) {
            const float nx = (x - cx) / rx, ny = (y - cy) / ry;
            if (std::abs(nx) > 1) continue;
            const float lid = open * (1 - nx * nx);  // half-height of the opening

            if (std::abs(ny) < lid) {  // inside: pupil, iris, white of the eye
                const float dx = (x - px) / (ry * aspect);
                const float d = std::sqrt(dx * dx + ny * ny);
                if (d < 0.3f) {
                    grid_.put(x, y, U'█', Color{25, 0, 8, 255});
                } else if (d < 0.85f) {
                    constexpr std::u32string_view rays = U"-\\|/";
                    const float angle = std::atan2(ny, dx) + time_ * 0.8f;
                    const auto ray = static_cast<std::size_t>(std::abs(angle) * 4 / PI) % 4;
                    const float pulse = 0.75f + 0.25f * std::sin(time_ * 10);
                    grid_.put(x, y, rays[ray],
                              Fade(mix(Color{255, 200, 80, 255}, tint, (d - 0.3f) / 0.55f), pulse));
                } else {
                    const bool vein = noise(x * 0.45f, y * 0.9f) > 0.7f;
                    grid_.put(x, y, vein ? U'~' : U'·',
                              vein ? Color{200, 40, 50, 200} : Color{210, 200, 190, 140});
                }
            } else if (std::abs(ny) < lid + 0.24f) {  // eyelid, following the curve's slope
                const float slope = 2 * open * nx * ry / rx;
                char32_t ch = ny < 0 ? U'_' : U'-';
                if (slope > 0.3f) ch = ny < 0 ? U'\\' : U'/';
                if (slope < -0.3f) ch = ny < 0 ? U'/' : U'\\';
                grid_.put(x, y, ch, mix(Color{150, 150, 175, 255}, tint, 0.4f + 0.6f * open));
            } else if (x % 3 == 0 && std::abs(nx) < 0.85f) {  // lashes: droop when asleep
                const bool asleep = open < 0.3f;
                const bool here = asleep ? (ny > lid + 0.2f && ny < lid + 0.5f)
                                         : (ny < 0 && ny > -(lid + 0.55f));
                if (!here) continue;
                char32_t ch = U'|';
                if (nx < -0.3f) ch = asleep ? U'/' : U'\\';
                if (nx > 0.3f) ch = asleep ? U'\\' : U'/';
                grid_.put(x, y, ch, Fade(Color{140, 140, 165, 255}, 0.75f));
            }
        }
    }
    if (open > 0.5f) grid_.put(static_cast<int>(px - 2), static_cast<int>(cy - 1), U'•', WHITE);
    if (!red) return;

    // The gaze sweeps the field as a scanning beam
    const float beam = cx + look * (grid_.cols * 0.42f);
    for (int y = kFieldTop; y < kFieldTop + kFieldRows; ++y) {
        for (int x = static_cast<int>(beam) - 3; x <= static_cast<int>(beam) + 3; ++x) {
            const float strength = std::max(0.0f, 1 - std::abs(x - beam) / 4.0f);
            grid_.put(x, y, strength > 0.6f ? U'▒' : U'░',
                      Fade(Color{255, 30, 50, 255}, 0.25f * strength));
        }
    }
}

void View::draw_lanes(const Game& game) {
    const int finish = grid_.cols - 4;
    for (int y = kFieldTop; y < kFieldTop + kFieldRows; ++y) {
        grid_.put(kStartCol - 1, y, U'┊', Fade(WHITE, 0.25f));
        const Color pulse = Fade(kGold, 0.6f + 0.4f * std::sin(time_ * 4 + y * 0.3f));
        grid_.put(finish, y, y % 2 ? U'▓' : U'░', pulse);
        grid_.put(finish + 1, y, y % 2 ? U'░' : U'▓', pulse);
    }

    for (const auto& [id, player] : game.players()) {
        const int top = lane_of(game, id);
        const Color color = neon(player.look.color);
        grid_.text(1, top + 1, player.look.name, color);
        if (game.phase() == Phase::Lobby && game.host() == id) grid_.text(1, top + 2, U"HOST", kGold);
        for (int x = kStartCol; x < finish; x += 2) grid_.put(x, top + 3, U'·', Fade(color, 0.15f));
    }
}

void View::draw_character(int x, int y, const Look& look, Pose pose, float walk_time, Color color) {
    const Design& design = kDesigns[static_cast<std::size_t>(look.design)];
    const Hat& hat = kHats[static_cast<std::size_t>(look.hat)];
    Color face = mix(color, WHITE, 0.55f);
    face.a = color.a;

    std::u32string torso(design.torso);
    if (pose == Pose::Cheer) {  // arms up
        torso.front() = U'\\';
        torso.back() = U'/';
    }
    const auto legs =
        pose == Pose::Walk ? kLegsWalk[static_cast<std::size_t>(walk_time * 8) % 2] : kLegsStand;

    grid_.text(x, y, hat.art.empty() ? design.top : hat.art, color);
    grid_.text(x, y + 1, design.face, face);
    grid_.text(x, y + 2, torso, color);
    grid_.text(x, y + 3, legs, color);
}

void View::draw_players(const Game& game) {
    for (const auto& [id, player] : game.players()) {
        const int top = lane_of(game, id);
        const int x = static_cast<int>(std::round(column(player)));
        const Color color = neon(player.look.color);

        if (player.returning()) {  // a glitching blur flying back to the start
            for (int row = 0; row < kSpriteH; ++row) {
                for (int col = 0; col < kSpriteW; ++col) {
                    if (rnd(0, 1) < 0.7f) {
                        grid_.put(x + col, top + row, pick(kGlitchChars),
                                  rnd(0, 1) < 0.5f ? color : kCaughtRed);
                    }
                }
            }
            continue;
        }

        const auto found = motion_.find(id);
        const Motion motion = found == motion_.end() ? Motion{} : found->second;
        if (player.walking) {  // afterimages
            for (std::size_t i = motion.trail.size() - 1; i > 0; --i) {
                const int trail_x = static_cast<int>(std::round(motion.trail[i]));
                if (trail_x < x && trail_x >= kStartCol) {
                    draw_character(trail_x, top, player.look, Pose::Stand, 0, Fade(color, 0.25f / i));
                }
            }
        }

        Pose pose = player.walking ? Pose::Walk : Pose::Stand;
        if (game.winner() == id) pose = Pose::Cheer;
        const bool icy = shown_light(game) == Light::Red && !player.walking;
        draw_character(x, top, player.look, pose, motion.walk_time,
                       icy ? mix(color, Color{200, 230, 255, 255}, 0.45f) : color);
    }
}

// A huge 3, 2, 1 made of shimmering characters.
void View::draw_countdown(float seconds_left) {
    using Digit = std::array<std::string_view, 5>;
    static constexpr std::array<Digit, 3> digits = {{
        {".#.", "##.", ".#.", ".#.", "###"},
        {"###", "..#", "###", "#..", "###"},
        {"###", "..#", "###", "..#", "###"},
    }};
    constexpr int kPixelW = 8, kPixelH = 4;  // each '#' above becomes a block this big

    const int number = std::clamp(static_cast<int>(std::ceil(seconds_left)), 1, 3);
    const Digit& digit = digits[static_cast<std::size_t>(number - 1)];
    const float age = number - seconds_left;  // 0 -> 1 while this number shows
    const Color color = mix(WHITE, neon(number == 3 ? 1 : number == 2 ? 5 : 0), age * 3);

    const int left = (grid_.cols - 3 * kPixelW) / 2;
    const int top = kFieldTop + (kFieldRows - 5 * kPixelH) / 2;
    for (int y = 0; y < 5 * kPixelH; ++y) {
        for (int x = 0; x < 3 * kPixelW; ++x) {
            const std::string_view line = digit[static_cast<std::size_t>(y / kPixelH)];
            if (line[static_cast<std::size_t>(x / kPixelW)] != '#') continue;
            if (rnd(0, 1) < (age - 0.6f) * 2) continue;  // crumbles away at the end
            grid_.put(left + x, top + y, pick(U"#%&@$▓▒"), color);
        }
    }
}

// ---- big text --------------------------------------------------------------------------

void View::draw_centered(const std::string& text, float y, float size, Color color, float jitter) {
    // Letter by letter, so each one can shake on its own.
    int count = 0;
    int* letters = LoadCodepoints(text.c_str(), &count);
    const float step = MeasureTextEx(font_, "M", size, 0).x + size / 10;
    float x = (kWidth - step * count) / 2;
    for (int i = 0; i < count; ++i) {
        DrawTextCodepoint(font_, letters[i], {x + rnd(-jitter, jitter), y + rnd(-jitter, jitter)},
                          size, color);
        x += step;
    }
    UnloadCodepoints(letters);
}

void View::draw_banner(const Game& game) {
    const float y = 9.5f * kFontSize;
    switch (game.phase()) {
        case Phase::Lobby: {
            draw_centered("RED LIGHT / GREEN LIGHT", y, 34, light_tint(Light::Green));
            // Dark box so the text stays readable, to the right of the waiting players
            DrawRectangle(170, 385, kWidth - 340, 125, Fade(Color{5, 5, 9, 255}, 0.8f));
            draw_centered("Join on your phone:  " + join_url_, 400, 30, WHITE);
            const std::string hint =
                game.host() ? to_utf8(game.players().at(*game.host()).look.name) +
                                  ", press START on your phone when everyone is in"
                            : "The first phone to join is the host";
            draw_centered(hint, 460, 22, kGold);
            break;
        }
        case Phase::Countdown:
            draw_centered("GET READY", y, 40, kGold);
            break;
        case Phase::Playing:
            if (game.light() == Light::Green) {
                draw_centered("GREEN LIGHT", y, 40, light_tint(Light::Green));
            } else if (game.light() == Light::Warning) {
                const bool dim = std::sin(time_ * 30) > 0;
                draw_centered("TURNING . . .", y, 40, Fade(light_tint(Light::Warning), dim ? 0.4f : 1));
            } else {
                draw_centered("RED LIGHT", y, 40, light_tint(Light::Red), 2.5f);
            }
            break;
        case Phase::Winner:
            if (game.winner()) {
                const Look& look = game.players().at(*game.winner()).look;
                draw_centered(to_utf8(look.name) + " WINS!", y, 40, neon(look.color));
            } else {
                draw_centered("FINISHED!", y, 40, kGold);  // the winner disconnected
            }
            break;
    }
}

// ---- putting it on screen -----------------------------------------------------------------

void View::draw(const Game& game) {
    const Color tint = light_tint(shown_light(game));

    grid_.clear();
    draw_background(tint);
    draw_eye(tint, shown_light(game) == Light::Red);
    draw_lanes(game);
    draw_players(game);
    for (const Particle& p : particles_) {
        grid_.put(static_cast<int>(std::round(p.x)), static_cast<int>(std::round(p.y)), p.ch,
                  Fade(p.color, 1 - p.life / p.max_life));
    }
    if (game.phase() == Phase::Countdown) {
        draw_countdown(rules::kCountdownSeconds - game.phase_time());
    }

    BeginTextureMode(scene_);
    ClearBackground({5, 5, 9, 255});
    for (int y = 0; y < grid_.rows; ++y) {
        for (int x = 0; x < grid_.cols; ++x) {
            const Grid::Cell& c = grid_.cells[static_cast<std::size_t>(y * grid_.cols + x)];
            if (c.ch == U' ') continue;
            DrawTextCodepoint(font_, static_cast<int>(c.ch), {x * cell_.x, y * cell_.y}, kFontSize,
                              c.color);
        }
    }
    draw_banner(game);
    EndTextureMode();

    compose();
    present();
}

void View::compose() {
    // Render textures are stored upside down, hence the negative height.
    const Rectangle whole = {0, 0, kWidth, -kHeight};
    const Vector2 shake = {rnd(-1, 1) * shake_ * 14, rnd(-1, 1) * shake_ * 14};
    const Texture2D& scene = scene_.texture;

    BeginTextureMode(final_);
    ClearBackground(BLACK);
    DrawTextureRec(scene, whole, shake, WHITE);

    BeginBlendMode(BLEND_ADDITIVE);  // glow: faint shifted copies added on top
    for (const Vector2 o : {Vector2{-2, 0}, Vector2{2, 0}, Vector2{0, -2}, Vector2{0, 2},
                            Vector2{-4, -4}, Vector2{4, 4}}) {
        DrawTextureRec(scene, whole, {shake.x + o.x, shake.y + o.y}, Fade(WHITE, 0.12f));
    }
    if (flash_ > 0) {  // colour split
        DrawTextureRec(scene, whole, {shake.x + 6 * flash_, shake.y}, Fade(RED, 0.5f * flash_));
        DrawTextureRec(scene, whole, {shake.x - 6 * flash_, shake.y}, Fade(BLUE, 0.5f * flash_));
    }
    EndBlendMode();

    if (glitch_ > 0) {  // horizontal slices torn sideways
        for (int i = 0; i < 7; ++i) {
            const float y = rnd(0, kHeight), h = rnd(4, 28);
            DrawTextureRec(scene, {0, kHeight - y - h, kWidth, -h},
                           {rnd(-50, 50) * glitch_ / 0.35f, y}, WHITE);
        }
    }
    if (flash_ > 0) DrawRectangle(0, 0, kWidth, kHeight, Fade(RED, 0.18f * flash_));

    for (int y = 0; y < kHeight; y += 3) DrawRectangle(0, y, kWidth, 1, {0, 0, 0, 70});  // scanlines
    const Color dark = {0, 0, 0, 150}, clear = {0, 0, 0, 0};                             // vignette
    DrawRectangleGradientV(0, 0, kWidth, 80, dark, clear);
    DrawRectangleGradientV(0, kHeight - 60, kWidth, 60, clear, dark);
    DrawRectangleGradientH(0, 0, 60, kHeight, dark, clear);
    DrawRectangleGradientH(kWidth - 60, 0, 60, kHeight, clear, dark);
    EndTextureMode();
}

void View::present() {
    const float window_w = static_cast<float>(GetScreenWidth());
    const float window_h = static_cast<float>(GetScreenHeight());
    const float scale = std::min(window_w / kWidth, window_h / kHeight);  // keep 16:9
    const Rectangle target = {(window_w - kWidth * scale) / 2, (window_h - kHeight * scale) / 2,
                              kWidth * scale, kHeight * scale};
    BeginDrawing();
    ClearBackground(BLACK);
    // Copy the picture as it is. Normal blending would apply its transparency a
    // second time and make everything darker.
    rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM);
    DrawTexturePro(final_.texture, {0, 0, kWidth, -kHeight}, target, {0, 0}, 0, WHITE);
    EndBlendMode();
    EndDrawing();
}
