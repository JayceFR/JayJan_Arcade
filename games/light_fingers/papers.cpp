#include "papers.hpp"

#include <algorithm>
#include <cmath>

#include <rlgl.h>

#include "characters.hpp"

namespace light_fingers {
namespace {

constexpr Color kEdge = {250, 246, 235, 255};
constexpr Color kInk = {17, 14, 32, 255};
constexpr float kLetter = 48, kLetterW = 28.9f, kLine = 42, kMargin = 16;  // pixels

}  // namespace

// An empty picture that's big enough, ready to paint on.
RenderTexture2D Papers::begin(const Lines& art) {
    std::size_t columns = 0;
    for (const std::u32string& line : art) columns = std::max(columns, line.size());
    const float width = static_cast<float>(columns) * kLetterW + 2 * kMargin, height = static_cast<float>(art.size()) * kLine + 2 * kMargin;
    const RenderTexture2D target = LoadRenderTexture(static_cast<int>(width), static_cast<int>(height));
    BeginTextureMode(target);
    ClearBackground({kEdge.r, kEdge.g, kEdge.b, 0});
    // Normal blending would make half-transparent edges too transparent
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM_SEPARATE);
    return target;
}

RenderTexture2D Papers::finish(RenderTexture2D target) {
    EndBlendMode();
    EndTextureMode();
    GenTextureMipmaps(&target.texture);  // smaller copies, so it doesn't flicker when drawn small
    SetTextureFilter(target.texture, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(target.texture, TEXTURE_WRAP_CLAMP);
    return target;
}

// Every line is cut out from its first to its last character. First all of it a bit too big
// in white, then in the paper's colour, then the characters.
RenderTexture2D Papers::print(const Lines& art, Color paper, const Ink& ink) {
    const RenderTexture2D target = begin(art);
    for (const float grow : {11.0f, 5.0f}) {
        for (std::size_t row = 0; row < art.size(); ++row) {
            const std::size_t first = art[row].find_first_not_of(U' '), last = art[row].find_last_not_of(U' ');
            if (first == std::u32string::npos) continue;
            const Rectangle strip = {kMargin + static_cast<float>(first) * kLetterW - grow, kMargin + static_cast<float>(row) * kLine - grow,
                                     static_cast<float>(last - first + 1) * kLetterW + 2 * grow, kLine + 2 * grow};
            DrawRectangleRounded(strip, 0.4f, 8, grow > 10 ? kEdge : paper);
        }
    }
    for (std::size_t row = 0; row < art.size(); ++row) {
        for (std::size_t column = 0; column < art[row].size(); ++column) {
            const char32_t symbol = art[row][column];
            if (symbol == U' ') continue;
            for (const float thick : {-1.6f, 0.0f, 1.6f}) {  // bold, to be seen from the sofa
                screen_.turned(std::u32string(1, symbol), kMargin + (static_cast<float>(column) + 0.5f) * kLetterW + thick,
                               kMargin + (static_cast<float>(row) + 0.5f) * kLine, 0, kLetter, ink(row, symbol));
            }
        }
    }
    return finish(target);
}

// Slanted characters at the edge, like / and \, only get paper on the inner side. So the
// shape follows the drawing instead of being a box.
RenderTexture2D Papers::cut_out(const Lines& art, const CellInk& behind, const CellInk& ink) {
    const RenderTexture2D target = begin(art);
    rlDisableBackfaceCulling();  // the triangles go both ways round
    const auto at = [&](std::size_t row, int column) {
        return column < 0 || column >= static_cast<int>(art[row].size()) ? U' ' : art[row][static_cast<std::size_t>(column)];
    };
    const auto letter = [&](char32_t symbol, float x, float y, Color color) { screen_.turned(std::u32string(1, symbol), x, y, 0, kLetter, color); };

    for (int layer = 0; layer < 3; ++layer) {  // the white edge, the paper, the characters
        for (std::size_t row = 0; row < art.size(); ++row) {
            for (int column = 0; column < static_cast<int>(art[row].size()); ++column) {
                const char32_t symbol = at(row, column);
                if (symbol == U' ') continue;
                const float left = kMargin + static_cast<float>(column) * kLetterW, top = kMargin + static_cast<float>(row) * kLine;
                const float right = left + kLetterW, bottom = top + kLine, x = (left + right) / 2, y = (top + bottom) / 2;
                if (layer == 2) {
                    for (const float thick : {-1.8f, 0.0f, 1.8f}) letter(symbol, x + thick, y, ink(row, static_cast<std::size_t>(column), symbol));
                    continue;
                }
                if (layer == 0) {
                    for (int i = 0; i < 12; ++i) {
                        const float angle = static_cast<float>(i) * 2 * PI / 12;
                        letter(symbol, x + 8 * std::cos(angle), y + 8 * std::sin(angle), kEdge);
                    }
                }
                const bool from_left = at(row, column - 1) == U' ', to_right = at(row, column + 1) == U' ';
                std::array<Vector2, 4> corners = {{{left, top}, {right, top}, {right, bottom}, {left, bottom}}};
                if (from_left && symbol == U'/') corners[0] = {right, top};
                else if (from_left && symbol == U'\\') corners[3] = {right, bottom};
                else if (to_right && symbol == U'\\') corners[1] = {left, top};
                else if (to_right && symbol == U'/') corners[2] = {left, bottom};
                else if (from_left && to_right) continue;  // stands alone: an antenna
                else if (std::u32string_view(U"._-~,^'\"").find(symbol) != std::u32string_view::npos) corners[0].y = corners[1].y = y;
                else if (from_left) corners[0].x = corners[3].x = x - 3;
                else if (to_right) corners[1].x = corners[2].x = x + 3;
                const Color color = layer == 0 ? kEdge : behind(row, static_cast<std::size_t>(column), symbol);
                DrawTriangle(corners[0], corners[3], corners[2], color);
                DrawTriangle(corners[0], corners[2], corners[1], color);
                for (std::size_t i = 0; layer == 0 && i < 4; ++i) {  // grown by a thick outline
                    DrawLineEx(corners[i], corners[(i + 1) % 4], 16, color);
                    DrawCircleV(corners[i], 8, color);
                }
            }
        }
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    return finish(target);
}

Papers::Papers(Screen& screen) : screen_(screen) {
    const auto plain = [](Color color) { return [color](std::size_t, char32_t) { return color; }; };
    // One colour, but some characters have their own
    const auto with = [](Color color, std::u32string_view special, Color other) {
        return [=](std::size_t, char32_t symbol) { return special.find(symbol) == std::u32string_view::npos ? color : other; };
    };

    for (const bool angry : {false, true}) {
        for (const bool step : {false, true}) {
            guards_[(angry ? 2u : 0u) + (step ? 1u : 0u)] = print(
                {U" _===_ ", U" [_*_] ", angry ? U" (>~<) " : U" (o~o) ", U"/|#:#|\\", step ? U"  / |  " : U"  | \\  "}, angry ? Color{95, 28, 60, 255} : Color{36, 52, 128, 255},
                [angry](std::size_t row, char32_t symbol) {
                    if (symbol == U'*' || symbol == U':') return kGold;
                    if (row == 2) return symbol == U'~' ? Color{205, 135, 85, 255} : Color{255, 222, 190, 255};
                    return angry && row < 2 ? Color{255, 130, 120, 255} : Color{185, 210, 255, 255};
                });
        }
    }
    sack_ = print({U" \\=/ ", U"/ $ \\", U"\\___/"}, {88, 54, 30, 255}, with({205, 145, 85, 255}, U"$", kGold));
    cash_ = print({U"[=$=]", U"[=$=]"}, {18, 92, 48, 255}, with({95, 215, 120, 255}, U"$", {215, 255, 200, 255}));
    gold_ = print({U"  /=\\  ", U"/=\\/=\\ "}, {150, 88, 12, 255}, with({255, 205, 80, 255}, U"=", {255, 240, 150, 255}));
    coin_ = print({U"(=)"}, {95, 95, 95, 255}, plain(WHITE));  // gets its colour when it's drawn
    lantern_ = print({U" _A_ ", U"|:*:|", U"|_*_|"}, {105, 55, 22, 255}, with({215, 130, 60, 255}, U"*:", {255, 240, 160, 255}));
    chest_ = print({U" ________ ", U"/        \\", U"|$$o$$o$$|", U"[===[]===]", U"[________]"}, {92, 48, 24, 255}, with({215, 135, 70, 255}, U"$o", {255, 225, 110, 255}));
    tree_ = print({U"   ,@,   ", U"  @&@@@  ", U" @@@@&@@ ", U"@@&@@@@&@", U" @@@&@@@ ", U"   |H|   "}, {16, 50, 40, 255}, [](std::size_t row, char32_t symbol) {
        if (row == 5) return Color{175, 120, 85, 255};
        return symbol == U'&' ? Color{150, 235, 150, 255} : Color{70, 170, 115, 255};
    });

    diamond_ = print({U" /=^=\\ ", U"<=<*>=>", U" \\\\V// ", U"   V   "}, {20, 105, 140, 255}, with({150, 240, 255, 255}, U"*^", WHITE));
    lamp_ = print({U"/===\\", U"\\***/", U"  |  ", U"  |  ", U"  |  ", U" _|_ "}, {40, 38, 62, 255}, with({150, 150, 190, 255}, U"*", {255, 235, 150, 255}));
    hedge_ = print({U"@&@@&@@@&@@&@", U"&@@@&@@&@@@@&"}, {14, 46, 36, 255}, with({62, 150, 100, 255}, U"&", {110, 200, 120, 255}));
    // Cars from the side, driving to the right
    const Lines car = {U"    ______     ", U" __/__|___\\___ ", U"|=   -|-    =*)", U"'-(@)-----(@)-'"};
    constexpr Color paints[] = {{150, 40, 60, 255}, {30, 105, 110, 255}, {125, 85, 30, 255}};
    for (std::size_t i = 0; i < cars_.size(); ++i) cars_[i] = print(car, paints[i], with({235, 225, 235, 255}, U"*", {255, 245, 170, 255}));
    for (const bool left : {false, true}) {
        for (const bool blue : {false, true}) {
            const std::u32string light = blue ? U"     _[#*]_    " : U"     _[*#]_    ";
            const Lines art = left ? Lines{light, U" __/___|__\\__ ", U"(*=   POLICE =|", U"'-(@)-----(@)-'"}
                                   : Lines{light, U" __/__|___\\__ ", U"|= POLICE   =*)", U"'-(@)-----(@)-'"};
            police_[(blue ? 1u : 0u) + (left ? 2u : 0u)] = print(art, {38, 50, 96, 255}, [blue](std::size_t row, char32_t symbol) {
                if (row == 0 && symbol == U'*') return blue ? Color{90, 170, 255, 255} : Color{255, 80, 80, 255};
                if (row == 0) return Color{120, 120, 150, 255};
                return symbol == U'*' ? Color{255, 245, 170, 255} : Color{235, 240, 255, 255};
            });
        }
    }

    exhibits_[0] = print({U"  )_(  ", U" /~~~\\ ", U"( ~~~ )", U" \\___/ "}, {24, 62, 104, 255}, with({95, 195, 245, 255}, U"~", WHITE));  // a vase
    exhibits_[1] = print({U"  ,@@, ", U" (-_-) ", U"  ) (  ", U" /___\\ "}, {78, 78, 104, 255}, plain({225, 225, 240, 255}));             // a marble head
    exhibits_[2] = print({U"  _____ ", U" / O   \\", U"/  _VVV/", U"|_/^^^^ "}, {84, 68, 52, 255}, with({240, 225, 185, 255}, U"O", {255, 110, 90, 255}));  // old bones
    exhibits_[3] = print({U" _____ ", U"(| 1 |)", U" \\___/ ", U" __H__ "}, {112, 72, 14, 255}, with({255, 200, 70, 255}, U"1", WHITE));  // a cup

    const auto framed = [&](const std::u32string& top, const std::u32string& bottom, Color first, Color second) {
        return print({U"+-------+", U"|" + top + U"|", U"|" + bottom + U"|", U"+-------+"}, {58, 34, 46, 255}, [=](std::size_t row, char32_t symbol) {
            if (row == 0 || row == 3 || symbol == U'|') return Color{255, 205, 95, 255};
            return row == 1 ? first : second;
        });
    };
    paintings_[0] = framed(U"   O   ", U"~~~~~~~", {255, 165, 90, 255}, {110, 150, 255, 255});  // a sunset
    paintings_[1] = framed(U" /\\  * ", U"/  \\/\\_", {200, 210, 255, 255}, {150, 170, 235, 255});  // mountains
    paintings_[2] = framed(U" /\\_/\\ ", U" (o.o) ", {255, 180, 95, 255}, {255, 215, 165, 255});   // a very important cat
    paintings_[3] = framed(U"## () %", U"==[]= &", {255, 95, 105, 255}, {90, 220, 200, 255});     // modern art

    // Two pictures that are calculated point by point. They're only light: the room turns
    // them into characters.
    constexpr int size = 128;
    Image glow = GenImageColor(size, size, BLANK), ring = GenImageColor(size, size, BLANK);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float far = std::hypot(static_cast<float>(x) - 63.5f, static_cast<float>(y) - 63.5f) / 63.5f;
            const float soft = std::max(0.0f, 1 - far);
            const float line = std::max(0.0f, 1 - std::abs(far - 0.9f) / 0.1f);
            ImageDrawPixel(&glow, x, y, {255, 255, 255, static_cast<unsigned char>(255 * soft * soft)});
            ImageDrawPixel(&ring, x, y, {255, 255, 255, static_cast<unsigned char>(255 * line)});
        }
    }
    glow_ = LoadTextureFromImage(glow);
    ring_ = LoadTextureFromImage(ring);
    UnloadImage(glow);
    UnloadImage(ring);
    SetTextureFilter(glow_, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(ring_, TEXTURE_FILTER_BILINEAR);
}

Papers::~Papers() {
    for (const auto& [id, pictures] : thieves_) {
        for (const RenderTexture2D& picture : pictures.heads) UnloadRenderTexture(picture);
        for (const RenderTexture2D& picture : pictures.bodies) UnloadRenderTexture(picture);
    }
    for (const RenderTexture2D& picture : guards_) UnloadRenderTexture(picture);
    for (const RenderTexture2D& picture : {sack_, cash_, gold_, coin_, lantern_, chest_, tree_, diamond_, lamp_, hedge_}) UnloadRenderTexture(picture);
    for (const RenderTexture2D& picture : cars_) UnloadRenderTexture(picture);
    for (const RenderTexture2D& picture : police_) UnloadRenderTexture(picture);
    for (const RenderTexture2D& picture : exhibits_) UnloadRenderTexture(picture);
    for (const RenderTexture2D& picture : paintings_) UnloadRenderTexture(picture);
    UnloadTexture(glow_);
    UnloadTexture(ring_);
}

// The character everybody knows from the lobby, as a puppet.
void Papers::add_thief(net::PlayerId id, const Look& look) {
    const Color own = neon(look.color);
    const Design& design = kDesigns[static_cast<std::size_t>(look.design)];
    const Head& head = kHeads[static_cast<std::size_t>(look.design)];
    const Hat& hat = kHats[static_cast<std::size_t>(look.hat)];
    const auto stuffing = [](char32_t symbol) { return std::u32string_view(U"@#%&").find(symbol) != std::u32string_view::npos; };
    Puppet puppet;

    for (std::size_t which = 0; which < puppet.heads.size(); ++which) {
        const Face face = static_cast<Face>(which);
        Lines art(head.art.begin(), head.art.end());
        if (!hat.art.empty()) art[0].replace(2, 5, hat.art);
        if (face == Face::Back) {
            for (std::size_t row = 2; row < 5; ++row) {  // only hair: everything between the edges
                const std::size_t first = art[row].find_first_not_of(U' ') + 1, last = art[row].find_last_not_of(U' ');
                for (std::size_t column = first; column < last; ++column) art[row][column] = U'#';
            }
        } else {
            std::u32string left(head.left), right(head.right);
            if (face == Face::Blink) left[1] = right[1] = U'-';
            if (face == Face::Scared) left[1] = right[1] = U'O';
            art[2].replace(1, 3, left).replace(5, 3, right);
        }
        const auto on_hat = [&](std::size_t row, std::size_t column) { return row == 0 && column >= 2 && column < 7 && !hat.art.empty(); };
        const auto eye = [&](std::size_t row, char32_t symbol) { return row == 2 && !stuffing(symbol) && symbol != U'|'; };
        puppet.heads[which] = cut_out(art,
            [&](std::size_t row, std::size_t column, char32_t symbol) {
                if (eye(row, symbol)) return kInk;
                if (on_hat(row, column)) return Color{120, 78, 20, 255};
                return mix(mix(own, WHITE, 0.12f), kInk, 0.22f + 0.09f * static_cast<float>(row));  // darker at the bottom: round
            },
            [&](std::size_t row, std::size_t column, char32_t symbol) {
                if (eye(row, symbol)) return WHITE;
                if (on_hat(row, column)) return kGold;
                if (stuffing(symbol)) return mix(own, WHITE, 0.5f - 0.1f * static_cast<float>(row));
                const bool mouth = row >= 3 && symbol != U'/' && symbol != U'\\' && symbol != U'|';
                return mouth ? WHITE : mix(own, WHITE, 0.6f);
            });
    }
    for (std::size_t which = 0; which < puppet.bodies.size(); ++which) {
        Lines art(kBodies[which].begin(), kBodies[which].end());
        art[0].replace(2, 3, design.torso.substr(1, 3));
        puppet.bodies[which] = cut_out(art,
            [&](std::size_t row, std::size_t, char32_t) { return mix(own, kInk, row == 2 ? 0.75f : 0.5f + 0.08f * static_cast<float>(row)); },
            [&](std::size_t row, std::size_t, char32_t symbol) {
                if (row == 0 && design.torso.substr(1, 3).find(symbol) != std::u32string_view::npos) return WHITE;
                return mix(own, WHITE, stuffing(symbol) ? 0.15f : 0.5f);
            });
    }
    thieves_[id] = puppet;
}

}  // namespace light_fingers
