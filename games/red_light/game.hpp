#pragma once
// The rules of Red Light / Green Light. No drawing and no networking in here,
// so the rules can be read, changed and tested on their own.
//
//   Countdown (3, 2, 1) --> Playing --> Winner --> Over
//
// One Game is one round. The lobby is the arcade's job.
//
// Everything runs on the game (main) thread.

#include <array>
#include <map>
#include <optional>
#include <random>
#include <variant>
#include <vector>

#include "minigame.hpp"

namespace red_light {

namespace rules {
inline constexpr float kTrackLength = 115.0f;    // steps from start to finish
inline constexpr float kWalkSpeed = 7.0f;        // steps per second
inline constexpr float kGrace = 0.35f;           // seconds after red before moving counts
// A warning comes before every red, but some are fake and go back to green. Its length is
// random, or players would learn to stop just before red.
inline constexpr float kFakeChance = 0.35f;
// Once it's red, nobody may move until it's green. Every red ends with a "wait for
// it", and then it's green or red again, and again: a trap for the impatient.
inline constexpr float kRedAgain = 0.5f;      // after a wait
inline constexpr float kWarningMin = 0.5f, kWarningMax = 1.3f;  // seconds, also of a wait
inline constexpr float kReturnSeconds = 0.9f;    // time to fly back to the start
inline constexpr float kCountdownSeconds = 3.0f;
inline constexpr float kWinnerSeconds = 6.0f;
}  // namespace rules

enum class Phase { Countdown, Playing, Winner, Over };
enum class Light { Green, Warning, Red, Wait };  // walking is allowed on the first two

struct Player {
    Look look;
    float distance = 0;     // steps from the start, 0 .. kTrackLength
    bool holding = false;   // is the phone's button down?
    bool walking = false;   // actually moving this frame
    bool frozen = false;    // caught: can't walk again until the next green
    float return_t = -1;    // seconds into flying back to the start; -1 = not flying
    float return_from = 0;  // where they were caught

    bool returning() const { return return_t >= 0; }
};

// Things that happened during update(). main.cpp reacts by messaging phones,
// the view reacts with particles, screen shake, ...
struct PhaseChanged {
    Phase phase;
};
struct LightChanged {
    Light light;
};
struct PlayerCaught {
    net::PlayerId id;
    float distance;
};
struct PlayerWon {
    net::PlayerId id;
};
using Happening = std::variant<PhaseChanged, LightChanged, PlayerCaught, PlayerWon>;

class Game {
public:
    explicit Game(const std::vector<Seat>& seats, unsigned seed = std::random_device{}());

    // ---- what players do -----------------------------------------------------
    void remove_player(net::PlayerId id);
    void set_holding(net::PlayerId id, bool holding);

    // Advances the game by dt seconds.
    void update(float dt);

    // Everything that happened since the last call.
    std::vector<Happening> take_happenings();

    // ---- reading the state -----------------------------------------------------
    Phase phase() const { return phase_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    Light light() const { return light_; }
    float light_time() const { return light_t_; }  // seconds since the light changed
    bool was_fake() const { return was_fake_; }    // this green came after a fake warning
    int reds() const { return reds_; }             // reds since the last green: 2 = red again
    const std::map<net::PlayerId, Player>& players() const { return players_; }
    std::optional<net::PlayerId> winner() const { return winner_; }

private:
    void enter(Phase phase);
    void set_light(Light light);
    void update_light(float dt);
    void update_player(net::PlayerId id, Player& player, float dt);
    float random(float low, float high);

    std::mt19937 rng_;
    std::map<net::PlayerId, Player> players_;
    std::vector<Happening> happenings_;

    Phase phase_ = Phase::Countdown;
    float phase_t_ = 0;
    Light light_ = Light::Green;
    float light_t_ = 0;       // seconds since the light changed
    float light_length_ = 0;  // seconds until it changes again
    bool was_fake_ = false;
    int reds_ = 0;
    std::optional<net::PlayerId> winner_;
};

}  // namespace red_light
