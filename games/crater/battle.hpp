#pragma once
// The rules of Crater: rounds, hearts, aiming, rockets, explosions, lava. No drawing
// and no networking, so it can be tested on its own (tests.cpp).
//
//   Countdown --> Playing --> Winner --> Over
//
// One Battle is one round. The lobby is the arcade's job.
//
// Three hits and you're out. Touching the lava is the end right away. The lava rises
// until one player is left.

#include <map>
#include <optional>
#include <random>
#include <variant>
#include <vector>

#include "minigame.hpp"
#include "tank.hpp"
#include "terrain.hpp"

namespace crater {

namespace rules {
inline constexpr int kHearts = 3;
inline constexpr int kShots = 3;                 // rockets you can fire quickly after each other
inline constexpr float kReloadSeconds = 1.4f;    // to get ONE shot back
inline constexpr float kSafeSeconds = 0.8f;      // after losing a heart
inline constexpr float kFullPull = 0.92f;        // the aim stick is "all the way" from here
inline constexpr float kRecoil = 55;             // firing in the air pushes you the other way

inline constexpr float kCountdownSeconds = 3;
inline constexpr float kWinnerSeconds = 6;
inline constexpr float kLavaStart = Terrain::kHeight - 1.0f;  // row where it begins
inline constexpr float kLavaTop = 18;            // and where it stops
inline constexpr float kLavaDelay = 10;          // seconds before it starts rising
inline constexpr float kLavaSpeed = 1.5f;        // rows per second: about 110 s to the top
}  // namespace rules

struct Rocket {
    // Distances in cells, speeds in cells per second.
    static constexpr float kSpeed = 105;
    static constexpr float kGravity = 45;       // less than a tank's, so shots fly quite straight
    static constexpr float kCraterRadius = 7;
    static constexpr float kHurtRadius = 9;     // tanks this close lose a heart
    static constexpr float kPushRadius = 13;    // tanks this close are thrown away
    static constexpr float kPushSpeed = 105;

    net::PlayerId owner = 0;
    float x = 0, y = 0;
    float vx = 0, vy = 0;
    float age = 0;  // seconds
};

enum class Phase { Countdown, Playing, Winner, Over };

struct Player {
    Look look;
    Tank tank;
    bool alive = false;     // has a tank on the map
    int hearts = rules::kHearts;
    int shots = rules::kShots;
    float reload = 0;       // seconds until the next shot is back
    float safe = 0;         // seconds that nothing can hurt it
};

// Things that happened during update(), for effects and messages to the phones.
struct PhaseChanged {
    Phase phase;
};
struct Fired {
    net::PlayerId id;
};
struct Exploded {
    struct Chunk {
        float x, y;
        char symbol;
    };
    float x, y;
    std::vector<Chunk> chunks;  // some of the ground that was blown away
};
struct HeartLost {
    net::PlayerId id;
};
struct Died {
    net::PlayerId id;
    float x, y;
};
struct Armed {  // the aim stick reached the end: letting go now fires
    net::PlayerId id;
};
using Happening = std::variant<PhaseChanged, Fired, Exploded, HeartLost, Died, Armed>;

class Battle {
public:
    explicit Battle(const std::vector<Seat>& seats, unsigned seed = std::random_device{}());

    void remove_player(net::PlayerId id);

    void drive(net::PlayerId id, float stick_x);

    // The aim stick moved. Pulling it all the way and letting go fires. Letting go
    // from anywhere else cancels, so players can aim in peace.
    void aim(net::PlayerId id, float x, float y);

    void update(float dt);
    std::vector<Happening> take_happenings();

    const Terrain& terrain() const { return terrain_; }
    const std::map<net::PlayerId, Player>& players() const { return players_; }
    const std::vector<Rocket>& rockets() const { return rockets_; }

    Phase phase() const { return phase_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    float lava() const { return lava_; }           // the row where the lava begins
    std::optional<net::PlayerId> winner() const { return winner_; }  // empty = a draw

    // Where a rocket fired by this tank in this direction (length 1) starts.
    static Rocket launch(const Tank& tank, float direction_x, float direction_y);

private:
    friend struct BattleTest;  // lets tests.cpp build special situations

    void enter(Phase phase);
    void drop_in(Player& player);
    void update_player(net::PlayerId id, Player& player, float dt);
    void check_winner();
    void fire(net::PlayerId id, Player& player);
    bool move_rocket(Rocket& rocket, float dt);  // false when it's gone
    void explode(const Rocket& rocket);
    void die(net::PlayerId id, Player& player);
    int alive_count() const;

    std::mt19937 rng_;
    Terrain terrain_;
    std::map<net::PlayerId, Player> players_;
    std::vector<Rocket> rockets_;
    std::vector<Happening> happenings_;

    Phase phase_ = Phase::Countdown;
    float phase_t_ = 0;
    float lava_ = rules::kLavaStart;
    bool solo_ = false;  // a round with one player: practice, ends when they die
    std::optional<net::PlayerId> winner_;
};

}  // namespace crater
