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
#include "puppets.hpp"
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
    Texture2D head(net::PlayerId id, Face face) const { return thieves_.at(id).heads[static_cast<std::size_t>(face)].texture; }
    Texture2D body(net::PlayerId id, Pose pose) const { return thieves_.at(id).bodies[static_cast<std::size_t>(pose)].texture; }
    // Two pictures: the legs change while they walk
    Texture2D guard(bool angry, bool step) const { return guards_[(angry ? 2u : 0u) + (step ? 1u : 0u)].texture; }
    Texture2D sack() const { return sack_.texture; }
    Texture2D cash() const { return cash_.texture; }
    Texture2D gold() const { return gold_.texture; }
    Texture2D coin() const { return coin_.texture; }
    Texture2D lantern() const { return lantern_.texture; }
    Texture2D chest() const { return chest_.texture; }
    Texture2D diamond() const { return diamond_.texture; }
    static constexpr int kCars = 3;
    Texture2D car(int which) const { return cars_[static_cast<std::size_t>(which)].texture; }
    Texture2D police(bool blue, bool left) const { return police_[(blue ? 1u : 0u) + (left ? 2u : 0u)].texture; }
    Texture2D lamp() const { return lamp_.texture; }
    Texture2D hedge() const { return hedge_.texture; }
    Texture2D tree() const { return tree_.texture; }
    Texture2D exhibit(int which) const { return exhibits_[static_cast<std::size_t>(which)].texture; }
    Texture2D painting(int which) const { return paintings_[static_cast<std::size_t>(which)].texture; }
    Texture2D glow() const { return glow_; }  // white in the middle, fading out
    Texture2D ring() const { return ring_; }

private:
    using Lines = std::vector<std::u32string>;
    using Ink = std::function<Color(std::size_t row, char32_t symbol)>;
    RenderTexture2D print(const Lines& art, Color paper, const Ink& ink);
    // Cut out exactly along the figure, and with a colour behind every character.
    using CellInk = std::function<Color(std::size_t row, std::size_t column, char32_t symbol)>;
    RenderTexture2D cut_out(const Lines& art, const CellInk& behind, const CellInk& ink);
    RenderTexture2D finish(RenderTexture2D target);
    static RenderTexture2D begin(const Lines& art);

    struct Puppet {
        std::array<RenderTexture2D, static_cast<std::size_t>(Face::Count)> heads;
        std::array<RenderTexture2D, static_cast<std::size_t>(Pose::Count)> bodies;
    };

    Screen& screen_;
    std::map<net::PlayerId, Puppet> thieves_;
    std::array<RenderTexture2D, 4> guards_;
    RenderTexture2D sack_, cash_, gold_, coin_, lantern_, chest_, tree_, diamond_, lamp_, hedge_;
    std::array<RenderTexture2D, kCars> cars_;
    std::array<RenderTexture2D, 4> police_;  // looking left too, or its name would be mirrored
    std::array<RenderTexture2D, kExhibits> exhibits_;
    std::array<RenderTexture2D, kPaintings> paintings_;
    Texture2D glow_, ring_;
};

}  // namespace light_fingers
