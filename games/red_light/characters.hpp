#pragma once
// What a player can look like. Used by the phone lobby (names to pick from)
// and by the view (the actual art). To add a character, hat or colour, add a
// line here: everything else picks it up.

#include <array>
#include <string>
#include <string_view>

// Every character is 5 wide x 4 tall:
//   row 0  top    hair / ears / helmet (replaced by a hat if one is chosen)
//   row 1  face   drawn a bit brighter than the body
//   row 2  torso  starts with '/' and ends with '\' (the arms)
//   row 3  legs   shared by everyone, see view.cpp
struct Design {
    std::u32string_view name, top, face, torso;
};

inline constexpr std::array<Design, 8> kDesigns = {{
    {U"BOLT", U" _I_ ", U"[o_o]", U"/[#]\\"},     // robot
    {U"SHADE", U"~___ ", U"(¬_¬)", U"/)#(\\"},    // ninja
    {U"BONES", U" ___ ", U"(×_×)", U"/{=}\\"},    // skeleton
    {U"NEKO", U"/\\_/\\", U"(o.o)", U"/(~)\\"},   // cat
    {U"ZORG", U" \\ / ", U"(O_O)", U"/|v|\\"},    // alien
    {U"SIR", U" ,^, ", U"[-=-]", U"/|+|\\"},      // knight
    {U"BOO", U" .-. ", U"(° °)", U"/~~~\\"},      // ghost
    {U"IMP", U" ^ ^ ", U"(ò_ó)", U"/)V(\\"},      // demon
}};

struct Hat {
    std::string_view name;
    std::u32string_view art;  // replaces the top row; empty = no hat
};

inline constexpr std::array<Hat, 6> kHats = {{
    {"none", U""},
    {"crown", U"\\^^^/"},
    {"top hat", U"_|█|_"},
    {"halo", U" ‾‾‾ "},
    {"mohawk", U" ||| "},
    {"headphones", U"@‾‾‾@"},
}};

struct Neon {
    std::string_view name;
    std::string_view css;  // for the phone
    unsigned char r, g, b;  // for the laptop (same colour)
};

inline constexpr std::array<Neon, 8> kColors = {{
    {"pink", "#ff3cac", 255, 60, 172},
    {"cyan", "#28e6ff", 40, 230, 255},
    {"lime", "#a0ff3c", 160, 255, 60},
    {"orange", "#ff961e", 255, 150, 30},
    {"violet", "#aa6eff", 170, 110, 255},
    {"yellow", "#ffeb3c", 255, 235, 60},
    {"blue", "#3c8cff", 60, 140, 255},
    {"white", "#f0f0ff", 240, 240, 255},
}};

// Text for the phone is UTF-8; the art uses one char32_t per character.
inline std::string to_utf8(std::u32string_view text) {
    std::string out;
    for (const char32_t c : text) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {  // our art never goes above U+FFFF
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}
