#pragma once
// The picture everything is drawn on, and the look all games share: the font, the
// neon colours, the glow and the scanlines.
//
//   screen.begin();
//   screen.centered("HELLO", 100, 40, kGold);
//   screen.end();

#include <string>
#include <string_view>

#include <raylib.h>

inline constexpr Color kGold = {255, 230, 150, 255};
inline constexpr Color kMint = {60, 255, 190, 255};

Color neon(int index);                   // a player colour from characters.hpp
Color mix(Color a, Color b, float t);    // t = 0 gives a, 1 gives b
float hash2(int x, int y);               // a fixed "random" number in [0, 1] for each position

class Screen {
public:
    // Everything is drawn at this size, then scaled to the window.
    static constexpr int kWidth = 1280, kHeight = 720;

    Screen();  // the raylib window must already be open
    ~Screen();
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;

    void begin();
    // Adds the effects and shows the picture. `effects` = how strong the glow and the scanlines
    // are: 1 suits thin glowing letters, a detailed picture needs less.
    void end(Vector2 shake = {0, 0}, float effects = 1);

    const Font& font() const { return font_; }
    Rectangle area() const;  // where the picture is in the window: the biggest 16:9 that fits

    // ---- drawing text ---------------------------------------------------------------
    void text(const std::string& text, float x, float y, float size, Color color);
    void centered(const std::string& text, float y, float size, Color color);
    // Centred on (x, y) and turned by `degrees`.
    void turned(const std::string& text, float x, float y, float degrees, float size, Color color);
    void turned(std::u32string_view text, float x, float y, float degrees, float size, Color color);
    // Faint drifting characters, so the background isn't empty but stays out of the way.
    void sky(float time);

private:
    Font font_{};
    RenderTexture2D picture_{};
};
