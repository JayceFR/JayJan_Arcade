#pragma once
// The paper cut-outs: thieves, guards, loot and the things in the museum. All of them are
// ASCII art printed on coloured paper with a white edge, painted once at the start.

#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <raylib.h>

#include "look.hpp"
#include "net/events.hpp"
#include "screen.hpp"

namespace light_fingers {

class Papers {
public:
    explicit Papers(Screen& screen);
    ~Papers();
    Papers(const Papers&) = delete;
    Papers& operator=(const Papers&) = delete;

    void add_thief(net::PlayerId id, const Look& look);

    static constexpr int kExhibits = 4, kPaintings = 4;
    // Two pictures each: the legs change while they walk
    Texture2D thief(net::PlayerId id, bool step) const { return thieves_.at(id)[step].texture; }
    Texture2D guard(bool angry, bool step) const { return guards_[(angry ? 2u : 0u) + (step ? 1u : 0u)].texture; }
    Texture2D sack() const { return sack_.texture; }
    Texture2D cash() const { return cash_.texture; }
    Texture2D gold() const { return gold_.texture; }
    Texture2D coin() const { return coin_.texture; }
    Texture2D lantern() const { return lantern_.texture; }
    Texture2D chest() const { return chest_.texture; }
    Texture2D tree() const { return tree_.texture; }
    Texture2D exhibit(int which) const { return exhibits_[static_cast<std::size_t>(which)].texture; }
    Texture2D painting(int which) const { return paintings_[static_cast<std::size_t>(which)].texture; }
    Texture2D glow() const { return glow_; }  // white in the middle, fading out
    Texture2D ring() const { return ring_; }

private:
    using Lines = std::vector<std::u32string>;
    using Ink = std::function<Color(std::size_t row, char32_t symbol)>;
    RenderTexture2D print(const Lines& art, Color paper, const Ink& ink);

    Screen& screen_;
    std::map<net::PlayerId, std::array<RenderTexture2D, 2>> thieves_;
    std::array<RenderTexture2D, 4> guards_;
    RenderTexture2D sack_, cash_, gold_, coin_, lantern_, chest_, tree_;
    std::array<RenderTexture2D, kExhibits> exhibits_;
    std::array<RenderTexture2D, kPaintings> paintings_;
    Texture2D glow_, ring_;
};

}  // namespace light_fingers
