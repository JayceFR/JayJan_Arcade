#include "screen.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <rlgl.h>

#include "characters.hpp"

Color neon(int index) {
    const Neon& c = kColors[static_cast<std::size_t>(index)];
    return {c.r, c.g, c.b, 255};
}

Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto lerp = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(static_cast<float>(x) + static_cast<float>(y - x) * t);
    };
    return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

float hash2(int x, int y) {
    unsigned h = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>(h ^ (h >> 16)) / 4294967295.0f;
}

Screen::Screen() {
    // A font image only contains the characters we ask for: ASCII, accented Latin
    // letters (for names) and whatever the art uses.
    std::vector<int> codepoints;
    for (int c = 32; c < 127; ++c) codepoints.push_back(c);
    for (int c = 0xA0; c < 0x180; ++c) codepoints.push_back(c);
    for (const char32_t c : std::u32string_view(U"•░▒▓█▀▄┊╳✦‾♥")) codepoints.push_back(static_cast<int>(c));

    font_ = LoadFontEx("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 64,
                       codepoints.data(), static_cast<int>(codepoints.size()));
    if (font_.texture.id == 0) font_ = GetFontDefault();
    SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
    picture_ = LoadRenderTexture(kWidth, kHeight);
    SetTextureFilter(picture_.texture, TEXTURE_FILTER_BILINEAR);
}

Screen::~Screen() {
    UnloadRenderTexture(picture_);
    UnloadFont(font_);
}

Rectangle Screen::area() const {
    const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
    const float scale = std::min(w / kWidth, h / kHeight);
    return {(w - kWidth * scale) / 2, (h - kHeight * scale) / 2, kWidth * scale, kHeight * scale};
}

void Screen::text(const std::string& text, float x, float y, float size, Color color) {
    DrawTextEx(font_, text.c_str(), {x, y}, size, 0, color);
}

void Screen::centered(const std::string& text, float y, float size, Color color) {
    this->text(text, (kWidth - MeasureTextEx(font_, text.c_str(), size, 0).x) / 2, y, size, color);
}

void Screen::turned(const std::string& text, float x, float y, float degrees, float size, Color color) {
    const Vector2 measure = MeasureTextEx(font_, text.c_str(), size, 0);
    DrawTextPro(font_, text.c_str(), {x, y}, {measure.x / 2, measure.y / 2}, degrees, size, 0, color);
}

void Screen::turned(std::u32string_view text, float x, float y, float degrees, float size, Color color) {
    turned(to_utf8(text), x, y, degrees, size, color);
}

void Screen::sky(float time) {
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

void Screen::begin() {
    BeginTextureMode(picture_);
    ClearBackground({4, 4, 9, 255});
}

void Screen::end(Vector2 shake, float effects) {
    EndTextureMode();

    const Rectangle source = {0, 0, kWidth, -kHeight};  // render textures are upside down
    Rectangle target = area();
    target.x += shake.x;
    target.y += shake.y;
    BeginDrawing();
    ClearBackground(BLACK);
    // Copy as it is. Normal blending would apply the transparency a second time.
    rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM);
    DrawTexturePro(picture_.texture, source, target, {0, 0}, 0, WHITE);
    EndBlendMode();
    BeginBlendMode(BLEND_ADDITIVE);  // glow: faint shifted copies added on top
    for (const Vector2 o : {Vector2{-2, 0}, Vector2{2, 0}, Vector2{0, -2}, Vector2{0, 2},
                            Vector2{-4, -4}, Vector2{4, 4}}) {
        DrawTexturePro(picture_.texture, source, {target.x + o.x, target.y + o.y, target.width, target.height},
                       {0, 0}, 0, Fade(WHITE, 0.1f * effects));
    }
    EndBlendMode();
    for (int y = 0; y < GetScreenHeight(); y += 3) {
        DrawRectangle(0, y, GetScreenWidth(), 1, {0, 0, 0, static_cast<unsigned char>(70 * effects)});  // scanlines
    }
    EndDrawing();
}
