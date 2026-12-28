#include "splash.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include <rlgl.h>

#include "audio/audio.hpp"
#include "characters.hpp"

namespace arcade {
namespace {

// The big letters, 5 dots wide and 7 high.
struct Letter {
    char name;
    std::array<std::string_view, 7> dots;
};
constexpr std::array<Letter, 8> kLetters = {{
    {'J', {"  ###", "   # ", "   # ", "   # ", "#  # ", "#  # ", " ##  "}},
    {'A', {" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'Y', {"#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'N', {"#   #", "##  #", "# # #", "#  ##", "#   #", "#   #", "#   #"}},
    {'R', {"#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"}},
    {'C', {" ####", "#    ", "#    ", "#    ", "#    ", "#    ", " ####"}},
    {'D', {"#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "}},
    {'E', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"}},
}};
constexpr std::array<std::string_view, 2> kWords = {"JAYJAN", "ARCADE"};

constexpr int kDotWidth = 2;                 // characters per dot
constexpr int kColumns = (6 * 5 + 5) * kDotWidth, kWordRows = 7, kGapRows = 2;
constexpr float kSize = 27, kLine = 24;      // of one character of the logo
constexpr float kTop = 92, kTopQuick = 172;  // the short version has nothing below it, so it's in the middle
constexpr std::string_view kScramble = "@#%&$8?*+=<>/\\";

// The colours go from top to bottom, like a sunset: one for each word.
constexpr std::array<std::array<Color, 2>, 2> kSunset = {{
    {{{255, 240, 150, 255}, {255, 70, 170, 255}}},
    {{{130, 255, 230, 255}, {120, 100, 255, 255}}},
}};

float ease_out(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

// Where a point is on the way from the top left corner (0) to the bottom right one (1).
float diagonal(Vector2 at) { return (at.x / Screen::kWidth + at.y / Screen::kHeight) / 2; }

constexpr float kWaveEnds = 1.2f;  // a bit past the corner, so its tail leaves the picture too

char scrambled(int a, int b) { return kScramble[static_cast<std::size_t>(hash2(a, b) * 13.99f)]; }

}  // namespace

Splash::Splash(Screen& screen) : screen_(screen) {
    // Which characters are part of a letter? Remembered to know where the shadow shows.
    std::array<std::array<bool, kColumns + 2>, 2 * kWordRows + kGapRows + 1> taken{};
    std::vector<Cell> letters;
    for (std::size_t word = 0; word < kWords.size(); ++word) {
        for (std::size_t i = 0; i < kWords[word].size(); ++i) {
            const char name = kWords[word][i];
            const Letter& letter = *std::find_if(kLetters.begin(), kLetters.end(), [name](const Letter& l) { return l.name == name; });
            for (int y = 0; y < kWordRows; ++y) {
                for (int x = 0; x < 5 * kDotWidth; ++x) {
                    if (letter.dots[static_cast<std::size_t>(y)][static_cast<std::size_t>(x / kDotWidth)] != '#') continue;
                    const int column = static_cast<int>(i) * 6 * kDotWidth + x, row = static_cast<int>(word) * (kWordRows + kGapRows) + y;
                    const Color color = mix(kSunset[word][0], kSunset[word][1], static_cast<float>(y) / (kWordRows - 1));
                    // Every big letter is made of itself
                    letters.push_back({column, row, static_cast<int>(i), name, color, false, hash2(column, row)});
                    taken[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] = true;
                }
            }
        }
    }
    for (const Cell& cell : letters) {  // a shadow below and to the right
        const int column = cell.column + 1, row = cell.row + 1;
        if (taken[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)]) continue;
        cells_.push_back({column, row, cell.letter, ':', mix(cell.color, {10, 8, 40, 255}, 0.72f), true, cell.luck});
    }
    cells_.insert(cells_.end(), letters.begin(), letters.end());  // letters are drawn over the shadows
}

void Splash::play(Kind kind) {
    kind_ = kind;
    playing_ = true;
    t_ = 0;
    audio::play(kind == Kind::Intro ? audio::Sound::Logo : audio::Sound::Whoosh);
}

void Splash::update(float dt) {
    if (!playing_) return;
    const bool before = t_ < timing().slam;
    t_ += dt;
    if (kind_ == Kind::Intro && before && t_ >= timing().slam) audio::play(audio::Sound::LogoHit);
    if (t_ >= timing().end) playing_ = false;
}

float Splash::wave_in() const { return (t_ - timing().sweep) / timing().sweep_takes * kWaveEnds; }
float Splash::wave_out() const { return (t_ - timing().leave) / (timing().end - timing().leave) * kWaveEnds; }

void Splash::draw(const std::function<void()>& behind) {
    const Timing& time = timing();
    // A knock when the logo is complete, and a small one for every letter that slams in
    float knock = t_ >= time.slam ? 10 * std::exp(-(t_ - time.slam) * 9) : 0;
    for (int i = 0; i < 6 && kind_ == Kind::Intro; ++i) {
        const float since = t_ - (kFirstLetter + kLetterGap * static_cast<float>(i) + kLetterFlies);
        if (since >= 0) knock += 5 * std::exp(-since * 22);
    }
    const Vector2 shake = {knock * std::sin(t_ * 71), knock * std::cos(t_ * 53)};

    screen_.begin();
    if (t_ > time.leave && behind) {
        // The lobby, and over it the part the wave hasn't reached: everything below a slanted line
        behind();
        const float reach = 2 * wave_out();
        const Vector2 a = {reach * Screen::kWidth, 0}, b = {0, reach * Screen::kHeight}, far = {2.0f * Screen::kWidth, 2.0f * Screen::kHeight};
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        DrawTriangle(a, b, {b.x + far.x, b.y + far.y}, {4, 4, 9, 255});
        DrawTriangle(a, {b.x + far.x, b.y + far.y}, {a.x + far.x, a.y + far.y}, {4, 4, 9, 255});
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    } else {
        screen_.sky(t_ + (kind_ == Kind::Quick ? 40.0f : 0.0f));
    }
    if (kind_ == Kind::Intro && t_ < 0.45f) {  // the screen switches on: a line that grows from the middle
        const auto length = static_cast<std::size_t>(std::min(1.0f, t_ / 0.2f) * 60) * 2 + 1;
        screen_.turned(std::string(length, '='), Screen::kWidth / 2.0f, Screen::kHeight / 2.0f, 0, 18, Fade(WHITE, 1 - t_ / 0.45f));
    }
    draw_bulbs();
    draw_logo();
    if (kind_ == Kind::Intro) {
        draw_sparks();
        draw_players();
    }
    draw_wave(wave_in());
    draw_wave(wave_out());
    screen_.end(shake);
}

void Splash::draw_logo() {
    const Timing& time = timing();
    const Font& font = screen_.font();
    const float letter_width = MeasureTextEx(font, "M", kSize, 0).x;
    const float left = (Screen::kWidth - letter_width * kColumns) / 2;
    const float top = kind_ == Kind::Intro ? kTop : kTopQuick;
    const int flicker = static_cast<int>(t_ * 20);  // scrambled characters change 20 times a second
    const float in = wave_in(), out = wave_out();
    // A stripe of light runs over the logo once it's complete
    const float shine = (t_ - time.slam) / 0.55f * (kColumns + 24) - 12;

    for (const Cell& cell : cells_) {
        const float column = static_cast<float>(cell.column), row = static_cast<float>(cell.row);
        Vector2 at = {left + column * letter_width, top + row * kLine};
        const float place = diagonal(at);
        if (t_ > time.leave && place < out) continue;  // the wave took it away
        Color color = cell.color;
        int symbol = cell.symbol;
        float size = kSize, alpha = 1, landed = 0;  // landed: seconds since it's in its place

        if (slams(cell)) {
            // The whole big letter comes at once: from far too big, faster and faster
            const float starts = kFirstLetter + kLetterGap * static_cast<float>(cell.letter);
            if (t_ < starts) continue;
            const float flown = std::min(1.0f, (t_ - starts) / kLetterFlies);
            const float zoom = 1 + 3.2f * (1 - flown * flown);
            const Vector2 middle = {left + (static_cast<float>(cell.letter) * 6 + 2.5f) * kDotWidth * letter_width, top + kLine * kWordRows / 2};
            at = {middle.x + (at.x - middle.x) * zoom, middle.y + (at.y - middle.y) * zoom};
            size *= zoom;
            alpha = 0.25f + 0.75f * flown;
            landed = t_ - starts - kLetterFlies;
        } else {
            // The wave leaves it behind: scrambled at first, and sliding after the wave
            const float behind = (in - place) / 0.13f;
            if (behind < 0) continue;
            if (behind < 1) {
                const float slide = 1 - ease_out(behind);
                at.x -= 80 * slide;
                at.y -= 45 * slide;
                symbol = scrambled(cell.column * 31 + flicker, cell.row);
                if (!cell.shadow) color = WHITE;
            }
            landed = (behind - 1) * 0.13f * time.sweep_takes / kWaveEnds;
        }
        if (landed >= 0 && !cell.shadow) {
            const float flash = std::max(0.0f, 1 - landed / 0.22f);  // white when it lands
            const float stripe = std::max(0.0f, 1 - std::abs(column + row * 1.4f - shine) / 5);
            color = mix(color, WHITE, std::max(flash, stripe));
            if (hash2(cell.column + flicker * 7, cell.row + flicker) > 0.992f) {  // now and then one glitches
                symbol = kScramble[static_cast<std::size_t>(cell.luck * 13.99f)];
                color = WHITE;
            }
        }
        DrawTextCodepoint(font, symbol, at, size, Fade(color, alpha));
        if (!cell.shadow) DrawTextCodepoint(font, symbol, {at.x + 1.5f * size / kSize, at.y}, size, Fade(color, alpha));  // bold
    }

    // A line between the two words grows from the middle
    const float grown = std::clamp((t_ - time.slam + 0.25f) / 0.3f, 0.0f, 1.0f);
    const Vector2 line_at = {Screen::kWidth / 2.0f, top + kLine * (static_cast<float>(kWordRows) + 0.5f * kGapRows) + 2};
    if (grown > 0 && (t_ < time.leave || diagonal(line_at) > out)) {
        const auto length = static_cast<std::size_t>(grown * 34) * 2 + 1;
        std::string line(length, '=');
        for (std::size_t i = 0; i < length; i += 4) line[i] = '*';
        screen_.turned(line, line_at.x, line_at.y, 0, 22, Fade(kGold, 0.75f));
    }

    // When it's complete a ring of stars bursts out from the middle
    const float burst = t_ - time.slam;
    if (burst >= 0 && burst < 0.6f) {
        const Vector2 middle = {Screen::kWidth / 2.0f, top + kLine * (2 * kWordRows + kGapRows) / 2};
        for (int i = 0; i < 64; ++i) {
            const float angle = static_cast<float>(i) * 2 * PI / 64, far = ease_out(burst / 0.6f);
            screen_.turned(i % 2 ? "*" : "+", middle.x + std::cos(angle) * 900 * far, middle.y + std::sin(angle) * 520 * far, 0, 30, Fade(i % 2 ? kGold : WHITE, 1 - burst / 0.6f));
        }
    }
}

void Splash::draw_still(float middle_x, float top, float size, float time) const {
    const Font& font = screen_.font();
    const float letter_width = MeasureTextEx(font, "M", size, 0).x, line = size * kLine / kSize;
    const float left = middle_x - letter_width * kColumns / 2;
    const float shine = std::fmod(time, 6.0f) / 0.7f * (kColumns + 24) - 12;  // every 6 seconds
    const int flicker = static_cast<int>(time * 20);
    for (const Cell& cell : cells_) {
        const float column = static_cast<float>(cell.column), row = static_cast<float>(cell.row);
        const Vector2 at = {left + column * letter_width, top + row * line};
        Color color = cell.color;
        int symbol = cell.symbol;
        if (!cell.shadow) {
            color = mix(color, WHITE, std::max(0.0f, 1 - std::abs(column + row * 1.4f - shine) / 5));
            if (hash2(cell.column + flicker * 7, cell.row + flicker) > 0.996f) {
                symbol = kScramble[static_cast<std::size_t>(cell.luck * 13.99f)];
                color = WHITE;
            }
        }
        DrawTextCodepoint(font, symbol, at, size, color);
        if (!cell.shadow) DrawTextCodepoint(font, symbol, {at.x + 1, at.y}, size, color);
    }
}

// The wave: slanted lines of characters from edge to edge, bright at the front and fading behind.
void Splash::draw_wave(float front) const {
    if (front < -0.05f || front > kWaveEnds + 0.2f) return;
    constexpr float width = 20, height = 24, tail = 0.17f;
    const int flicker = static_cast<int>(t_ * 30);
    for (int y = 0; y <= Screen::kHeight / static_cast<int>(height); ++y) {
        for (int x = 0; x <= Screen::kWidth / static_cast<int>(width); ++x) {
            const Vector2 at = {static_cast<float>(x) * width, static_cast<float>(y) * height};
            const float behind = front - diagonal(at);
            if (behind < 0 || behind > tail) continue;
            if (behind < 0.022f) {  // the front itself
                DrawTextCodepoint(screen_.font(), '/', at, 30, WHITE);
                DrawTextCodepoint(screen_.font(), '/', {at.x + 2, at.y}, 30, WHITE);
                continue;
            }
            const float faded = behind / tail;
            if (hash2(x + flicker, y * 7) < faded * 0.9f) continue;  // thinner and thinner
            const Color color = mix(mix(kGold, {255, 70, 170, 255}, faded * 2), {120, 100, 255, 255}, faded * 2 - 1);
            DrawTextCodepoint(screen_.font(), scrambled(x * 13 + flicker, y), at, 24, Fade(color, 1 - faded));
        }
    }
}

// Sparks fly from every big letter that slams in.
void Splash::draw_sparks() {
    const float letter_width = MeasureTextEx(screen_.font(), "M", kSize, 0).x;
    const float left = (Screen::kWidth - letter_width * kColumns) / 2;
    for (int i = 0; i < 6; ++i) {
        const float age = t_ - (kFirstLetter + kLetterGap * static_cast<float>(i) + kLetterFlies);
        if (age < 0 || age > 0.55f) continue;
        const Vector2 middle = {left + (static_cast<float>(i) * 6 + 2.5f) * kDotWidth * letter_width, kTop + kLine * kWordRows / 2};
        for (int k = 0; k < 18; ++k) {
            const float angle = hash2(i * 40 + k, 1) * 2 * PI, speed = 260 + 520 * hash2(i * 40 + k, 2);
            const Vector2 at = {middle.x + std::cos(angle) * speed * age, middle.y + std::sin(angle) * speed * age * 0.7f + 900 * age * age};
            const Color color = mix(WHITE, kSunset[0][k % 2], age / 0.55f);
            DrawTextCodepoint(screen_.font(), scrambled(i * 40 + k, 3), at, 22, Fade(color, 1 - age / 0.55f));
        }
    }
}

// A frame of light bulbs chasing each other, like on an old arcade sign.
void Splash::draw_bulbs() {
    const Timing& time = timing();
    const float dim = std::min(1.0f, t_ * 4);
    constexpr float margin = 26, gap = 34;
    constexpr int across = static_cast<int>((Screen::kWidth - 2 * margin) / gap), down = static_cast<int>((Screen::kHeight - 2 * margin) / gap);
    const int total = 2 * (across + down);
    const int step = static_cast<int>(t_ * 9);
    for (int i = 0; i < total; ++i) {
        Vector2 at;  // clockwise from the top left
        if (i < across) at = {margin + gap * static_cast<float>(i), margin};
        else if (i < across + down) at = {Screen::kWidth - margin, margin + gap * static_cast<float>(i - across)};
        else if (i < 2 * across + down) at = {Screen::kWidth - margin - gap * static_cast<float>(i - across - down), Screen::kHeight - margin};
        else at = {margin, Screen::kHeight - margin - gap * static_cast<float>(i - 2 * across - down)};
        const float place = diagonal(at);
        if ((t_ > time.leave && place < wave_out()) || (kind_ == Kind::Quick && place > wave_in())) continue;
        const bool lit = (i + total - step % total) % 4 == 0 || (t_ >= time.slam && t_ < time.slam + 0.12f);
        screen_.turned(lit ? "*" : "o", at.x, at.y, 0, lit ? 26 : 16, Fade(lit ? kGold : Color{120, 110, 255, 255}, (lit ? 1.0f : 0.4f) * dim));
    }
}

// Everybody you can be hops in under the logo.
void Splash::draw_players() {
    const Timing& time = timing();
    constexpr float size = 26, line = 24, slot = 118;
    for (std::size_t i = 0; i < kDesigns.size(); ++i) {
        const float since = t_ - (time.slam - 0.55f + 0.07f * static_cast<float>(i));
        if (since < 0) continue;
        const Design& design = kDesigns[i];
        const Color color = neon(static_cast<int>(i));
        const float x = Screen::kWidth / 2.0f + slot * (static_cast<float>(i) - 3.5f);
        // Up from below with a little overshoot, then they keep hopping
        const float in = std::min(1.0f, since / 0.35f);
        const float rise = 1 - (1 - in) * (1 - in) * (1 - 2.2f * in);
        const float hop = in >= 1 ? 9 * std::abs(std::sin((since - 0.35f) * 5 + static_cast<float>(i) * 0.6f)) : 0;
        const float top = 548 + 230 * (1 - rise) - hop;
        if (t_ > time.leave && diagonal({x, top + 40}) < wave_out()) continue;
        screen_.turned(design.top, x, top, 0, size, color);
        screen_.turned(design.face, x, top + line, 0, size, mix(color, WHITE, 0.6f));
        screen_.turned(design.torso, x, top + 2 * line, 0, size, color);
        screen_.turned(std::fmod(since * 5, 2.0f) < 1 ? U" / \\ " : U" | | ", x, top + 3 * line, 0, size, color);
    }
    // The words below are typed, one character at a time
    constexpr std::string_view words = "GRAB YOUR PHONE  *  PICK A GAME  *  WIN";
    const float typed = (t_ - time.slam - 0.15f) * 45;
    if (typed > 0 && t_ < time.leave) {
        const std::string shown(words.substr(0, std::min(words.size(), static_cast<std::size_t>(typed))));
        const std::string all(words);
        const float x = (Screen::kWidth - MeasureTextEx(screen_.font(), all.c_str(), 24, 0).x) / 2;
        screen_.text(shown + (std::fmod(t_, 0.4f) < 0.2f ? "_" : ""), x, 664, 24, WHITE);
    }
}

}  // namespace arcade
