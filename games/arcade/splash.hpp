#pragma once
// The JAYJAN ARCADE logo, made of characters. The long version plays when the arcade
// starts, the short one every time a game is over and it's back to the lobby.
//
//   splash.play(Splash::Kind::Intro);
//   each frame, while splash.playing():  splash.update(dt);  splash.draw(lobby);

#include <functional>
#include <vector>

#include "screen.hpp"

namespace arcade {

class Splash {
public:
    enum class Kind { Intro, Quick };

    explicit Splash(Screen& screen);

    void play(Kind kind);  // also starts its sound
    void stop() { playing_ = false; }
    bool playing() const { return playing_; }
    void update(float dt);
    // `behind` draws what comes after the logo (the lobby). At the end a wave of characters
    // runs from the top left corner to the bottom right and uncovers it.
    void draw(const std::function<void()>& behind);
    // The finished logo, standing still, in any size: for the lobby. `size` is the height of
    // one of its characters, `time` makes a stripe of light run over it now and then.
    void draw_still(float middle_x, float top, float size, float time) const;

    // Seconds. A wave brings the logo in from the corner, starting at `sweep` and taking
    // `sweep_takes`. It's complete at `slam`, a second wave takes it away from `leave` to `end`.
    // In the long version the wave only brings ARCADE: the letters of JAYJAN slam in one by
    // one before it, the first at `kFirstLetter` and then every `kLetterGap`.
    struct Timing {
        float sweep, sweep_takes, slam, leave, end;
    };
    static constexpr Timing kIntro = {1.42f, 0.42f, 1.9f, 3.5f, 4.0f};
    static constexpr Timing kQuick = {0.0f, 0.36f, 0.4f, 0.85f, 1.3f};
    static constexpr float kFirstLetter = 0.3f, kLetterGap = 0.17f, kLetterFlies = 0.14f;

private:
    // One character of the logo. The big letters are 5 x 7 dots, every dot is two characters.
    struct Cell {
        int column, row;     // in characters, over both words
        int letter;          // 0 to 5: which big letter of its word
        int symbol;          // what it is in the end
        Color color;
        bool shadow;         // the darker copy behind the letters
        float luck;          // 0 to 1, its own for every cell
    };

    const Timing& timing() const { return kind_ == Kind::Intro ? kIntro : kQuick; }
    float wave_in() const;   // how far the waves are: 0 = top left corner, 1 = bottom right
    float wave_out() const;
    bool slams(const Cell& cell) const { return kind_ == Kind::Intro && cell.row < 7; }
    void draw_logo();
    void draw_wave(float front) const;
    void draw_sparks();
    void draw_bulbs();
    void draw_players();

    Screen& screen_;
    std::vector<Cell> cells_;
    Kind kind_ = Kind::Intro;
    bool playing_ = false;
    float t_ = 0;
};

}  // namespace arcade
