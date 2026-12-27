#pragma once
// The rules of LIGHT FINGERS: thieves, loot and guards with torches. No drawing and no
// networking, so it can be tested without a window (light_fingers_tests).
//
// Money only counts in the hideout. The more a thief carries, the slower they are. Tiptoeing is
// silent, running can be heard. Whoever a guard catches drops everything and is back at the hideout.

#include <cstddef>
#include <map>
#include <optional>
#include <random>
#include <variant>
#include <vector>

#include "minigame.hpp"
#include "museum.hpp"

namespace light_fingers {

namespace rules {
inline constexpr float kRoundSeconds = 90;
inline constexpr float kCountdownSeconds = 3, kWinnerSeconds = 6;

// Thieves
inline constexpr float kRadius = 0.34f;      // tiles
inline constexpr float kRunFrom = 0.7f;      // how far the stick is pulled: less is tiptoeing
inline constexpr float kRun = 4.7f, kTiptoe = 2.4f;  // tiles per second
inline constexpr float kSlowerPerWeight = 0.07f, kSlowest = 0.5f;
inline constexpr float kStunned = 1.2f;      // seconds after being caught
inline constexpr float kStepSeconds = 0.4f;  // a runner makes a noise this often

// Loot
inline constexpr float kReach = 0.65f;       // tiles
inline constexpr float kFarFromHideout = 10;     // tiles: only out there is gold
inline constexpr float kRestock = 1.5f;      // seconds until something new appears

// Guards
inline constexpr float kGuardRadius = 0.4f;
inline constexpr float kLightLength = 5;  // tiles
inline constexpr float kLightHalf = 0.45f;   // radians to each side: 52 degrees wide in all
inline constexpr float kNotice = 0.5f;       // seconds in the light until "!". Half of it up close
inline constexpr float kHears = 4.5f, kHearsThroughWalls = 2.5f;  // tiles
inline constexpr float kPatrol = 1.9f, kCurious = 2.6f, kChase = 4.1f;  // tiles per second
inline constexpr float kTurn = 4.5f;         // radians per second
inline constexpr float kStartled = 0.4f;     // seconds a guard stands still after hearing something
inline constexpr float kLookAround = 1.8f;
inline constexpr float kIgnores = 5;         // seconds without listening after a false alarm
inline constexpr float kLoses = 1.5f;        // seconds without seeing the thief
}  // namespace rules

struct Loot {
    Vec at;
    int value;   // dollars
    int weight;
};

struct Thief {
    Look look;
    Vec at;
    Vec stick;              // (0, 0) = nobody touches it
    Vec way = {0, -1};      // where they walk or last walked, length 1
    bool moving = false, running = false;
    float stunned = 0;      // seconds
    float next_step = 0;    // seconds until the next noise
    std::vector<Loot> sack;
    int banked = 0;         // dollars in the hideout
    float banked_at = 0;    // when the last money came in: that decides a tie

    int carried() const;
    int weight() const;
};

enum class Mood { Patrol, Curious, Chase, LookAround };

struct Guard {
    Vec at;
    float angle = 0;           // where the light points, radians. 0 = right, y is down
    Mood mood = Mood::Patrol;
    std::vector<Vec> route;    // walked round and round
    std::size_t next = 0;
    Vec goal;                  // where they heard or last saw somebody
    float wait = 0;            // seconds standing still
    float look_from = 0;       // the angle they look around from
    float ignores = 0;         // seconds until they listen again
    float notice = 0;          // 0 to 1: how sure they are to see somebody
    std::optional<net::PlayerId> target;
    float lost = 0;            // seconds since they saw the target
};

enum class Phase { Countdown, Playing, Winner, Over };

struct PhaseChanged { Phase phase; };
struct PickedUp { net::PlayerId id; int value; Vec at; };
struct Banked { net::PlayerId id; int value; };
struct Noise { net::PlayerId id; Vec at; };
struct Heard { Vec guard; };
struct Noticed { net::PlayerId id; };            // in the light, but there's still time
struct Spotted { net::PlayerId id; Vec guard; };
struct Caught { net::PlayerId id; Vec at; int value; };
using Happening = std::variant<PhaseChanged, PickedUp, Banked, Noise, Heard, Noticed, Spotted, Caught>;

class Game {
public:
    explicit Game(const std::vector<Seat>& seats, unsigned seed = std::random_device{}());

    void stick(net::PlayerId id, float x, float y);
    void remove_player(net::PlayerId id);
    void update(float dt);
    std::vector<Happening> take_happenings();  // everything since the last call

    Phase phase() const { return phase_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    float time_left() const;                       // seconds of stealing
    const Museum& museum() const { return museum_; }
    const std::map<net::PlayerId, Thief>& thieves() const { return thieves_; }
    const std::vector<Guard>& guards() const { return guards_; }
    const std::vector<Loot>& loot() const { return loot_; }
    std::optional<net::PlayerId> winner() const { return winner_; }

    // How bright a guard's light is at a point, 0 to 1. Above 0 = a thief can be seen there.
    // The view draws exactly this, so what looks dark is dark.
    float light(const Guard& guard, Vec point) const;

    static int guards_for(int players) { return players <= 4 ? 3 : 4; }
    static int loot_for(int players) { return 10 + 2 * players; }

private:
    void enter(Phase phase);
    float random(float low, float high);
    void place_guards(int count);
    void place_loot(bool restock);
    void move(net::PlayerId id, Thief& thief, float dt);
    void collect(net::PlayerId id, Thief& thief);
    void make_noise(net::PlayerId id, Vec at);
    void update_guard(Guard& guard, float dt);
    void look_for_thieves(Guard& guard, float dt);
    bool walk(Guard& guard, Vec to, float speed, float dt);  // true = arrived
    void look_around(Guard& guard);
    void catch_thief(net::PlayerId id, Thief& thief);
    bool safe(const Thief& thief) const { return thief.stunned > 0 || museum_.at(thief.at) == Tile::Hideout; }
    void find_winner();

    std::mt19937 rng_;
    Museum museum_;
    std::map<net::PlayerId, Thief> thieves_;
    std::vector<Guard> guards_;
    std::vector<Loot> loot_;
    std::size_t loot_count_;  // how much lies around at the start, and is restocked to
    float restock_ = rules::kRestock;
    std::vector<Happening> happenings_;
    Phase phase_ = Phase::Countdown;
    float phase_t_ = 0;
    std::optional<net::PlayerId> winner_;
};

}  // namespace light_fingers
