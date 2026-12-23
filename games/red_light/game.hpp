#pragma once
// The rules of Red Light / Green Light. No drawing and no networking in here,
// so the rules can be read, changed and tested on their own.
//
//   Lobby --host presses START--> Countdown (3, 2, 1) --> Playing --> Winner --> Lobby
//
// Everything runs on the game (main) thread.

#include <array>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <variant>
#include <vector>

#include "net/events.hpp"

namespace rules {
inline constexpr std::size_t kMaxPlayers = 8;
inline constexpr float kTrackLength = 115.0f;    // steps from start to finish
inline constexpr float kWalkSpeed = 7.0f;        // steps per second
inline constexpr float kGrace = 0.35f;           // seconds after red before moving counts
inline constexpr float kWarningSeconds = 0.8f;   // "TURNING..." between green and red
inline constexpr float kReturnSeconds = 0.9f;    // time to fly back to the start
inline constexpr float kCountdownSeconds = 3.0f;
inline constexpr float kWinnerSeconds = 6.0f;
}  // namespace rules

enum class Phase { Lobby, Countdown, Playing, Winner };
enum class Light { Green, Warning, Red };

// How a player looks: indexes into the tables in characters.hpp.
struct Look {
    std::u32string name;
    int design = 0;
    int hat = 0;
    int color = 0;
};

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
    explicit Game(unsigned seed = std::random_device{}()) : rng_(seed) {}

    // ---- what players do -----------------------------------------------------
    bool add_player(net::PlayerId id);  // false if the game is full
    void remove_player(net::PlayerId id);
    void set_look(net::PlayerId id, Look look);         // only in the lobby
    void set_holding(net::PlayerId id, bool holding);
    void start(net::PlayerId who);                      // only the host, only in the lobby

    // Advances the game by dt seconds.
    void update(float dt);

    // Everything that happened since the last call.
    std::vector<Happening> take_happenings();

    // ---- reading the state -----------------------------------------------------
    Phase phase() const { return phase_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    Light light() const { return light_; }
    const std::map<net::PlayerId, Player>& players() const { return players_; }
    std::optional<net::PlayerId> host() const;     // the longest-connected player
    std::optional<net::PlayerId> winner() const { return winner_; }

private:
    void enter(Phase phase);
    void set_light(Light light);
    void update_light(float dt);
    void update_player(net::PlayerId id, Player& player, float dt);
    float random(float low, float high);

    std::mt19937 rng_;
    std::map<net::PlayerId, Player> players_;  // sorted by id = by who joined first
    std::vector<Happening> happenings_;

    Phase phase_ = Phase::Lobby;
    float phase_t_ = 0;
    Light light_ = Light::Green;
    float light_t_ = 0;       // seconds since the light changed
    float light_length_ = 0;  // seconds until it changes again
    std::optional<net::PlayerId> winner_;
};
