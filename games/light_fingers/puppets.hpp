#pragma once
// The players in big: every character of the lobby (characters.hpp) as a paper puppet, with a
// big head and a small body. In the same order as kDesigns there.
//
// In the heads, LLL and RRR are the eyes. The symbols @ # % & are what the puppet is made of,
// everything else on the inside is part of the face.

#include <array>
#include <string_view>

#include "characters.hpp"

namespace light_fingers {

struct Head {
    std::array<std::u32string_view, 5> art;  // 9 wide. A hat replaces the middle of the first line
    std::u32string_view left, right;         // the eyes
};

inline constexpr std::array<Head, 8> kHeads = {{
    {{U"   _I_   ", U"/#######\\", U"|LLL#RRR|", U"|##===##|", U"\\#######/"}, U"[o]", U"[o]"},            // BOLT
    {{U"~~.---.  ", U"/%%%%%%%\\", U"|LLL%RRR|", U"|#######|", U" \\#####/ "}, U"(¬)", U"(¬)"},           // SHADE
    {{U" .-----. ", U"/@@@@@@@\\", U"|LLL@RRR|", U"\\@@@^@@@/", U" |H|H|H| "}, U"(×)", U"(×)"},           // BONES
    {{U"/\\     /\\", U"/@@@@@@@\\", U"|LLL@RRR|", U"=@@\\w/@@=", U" \\@@@@@/ "}, U"(•)", U"(•)"},        // NEKO
    {{U" o     o ", U"/@\\@@@/@\\", U"|LLL@RRR|", U" \\@@~@@/ ", U"  \\@@@/  "}, U"(O)", U"(O)"},         // ZORG
    {{U"   ,^,   ", U"/#######\\", U"|LLL|RRR|", U"|#:::::#|", U"\\###|###/"}, U"[=]", U"[=]"},           // SIR
    {{U"  .---.  ", U"/@@@@@@@\\", U"|LLL@RRR|", U"|@@@o@@@|", U"|@@@@@@@|"}, U"(°)", U"(°)"},            // BOO
    {{U"\\^     ^/", U"/@@@@@@@\\", U"|LLL@RRR|", U"\\@vVVVv@/", U" \\@@@@@/ "}, U"(ò)", U"(ó)"},         // IMP
}};
static_assert(kHeads.size() == kDesigns.size(), "every character in characters.hpp needs a head here");

enum class Face { Normal, Blink, Scared, Back, Count };

// 7 wide. TTT is the middle of the character's own torso.
enum class Pose { Stand, WalkA, WalkB, RunA, RunB, Count };
inline constexpr std::array<std::array<std::u32string_view, 3>, static_cast<std::size_t>(Pose::Count)> kBodies = {{
    {U"/#TTT#\\", U"\"|%%%|\"", U" (_|_) "},
    {U"/#TTT#\\", U"\"|%%%|\"", U"(_/ \\_)"},
    {U"/#TTT#\\", U"\"|%%%|\"", U"  (|_) "},
    {U"\\#TTT#/", U" |%%%| ", U"(_/ \\_)"},  // arms in the air
    {U"\\#TTT#/", U" |%%%| ", U"  (|_) "},
}};

}  // namespace light_fingers
