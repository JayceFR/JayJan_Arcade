#pragma once
// The rules of HOOK & HOPE: one-button fishing. No drawing and no networking, so it can be
// tested without a window (hook_hope_tests).
//
// Everyone sits in a boat that never moves. Hold the button and the hook sinks, let go and it
// comes up, and takes the first thing it touches on the way up. The heaviest catch wins.

#include <array>
#include <map>
#include <optional>
#include <random>
#include <string_view>
#include <variant>
#include <vector>

#include "minigame.hpp"

namespace hook_hope {

namespace rules {
inline constexpr float kWidth = 64, kDepth = 26;  // of the sea. y = 0 is the surface, down is +
inline constexpr float kSink = 12, kRise = 13;    // speed of an empty hook, per second
inline constexpr float kReach = 0.45f;            // the hook catches this far around it: generous
inline constexpr float kZapped = 1.2f;            // seconds a jellyfish stops you
inline constexpr float kSeconds = 60;
inline constexpr float kGolden = 15;              // the golden fish comes this long before the end
inline constexpr float kCountdownSeconds = 3, kWinnerSeconds = 6;
}  // namespace rules

enum class Kind { Sardine, Stripy, Puffer, Tuna, Angler, Golden, Jelly, Boot };

struct Species {
    std::string_view name;
    float weight;               // kg, every fish is up to 35% lighter or heavier
    float half_w, half_h;       // size: from the middle to the edge
    float top, bottom;          // how deep it lives
    float slow, fast;           // how quickly it swims
    float pull;                 // how fast it comes up, times kRise: big ones are hard work
    float number, per_player;   // how many there are
};

// In the order of Kind. The deeper, the heavier.
inline constexpr std::array<Species, 8> kSpecies = {{
    {"sardine", 1, 1.7f, 0.75f, 2.5f, 9, 3, 5.5f, 1, 5, 0.6f},
    {"stripy", 2.5f, 2.2f, 1.25f, 6, 14, 2.5f, 4.5f, 0.95f, 3, 0.45f},
    {"pufferfish", 4, 2, 1.55f, 10, 18, 1.5f, 2.5f, 0.85f, 2, 0.35f},
    {"tuna", 7, 3.6f, 1.45f, 14, 21, 5, 7.5f, 0.7f, 2, 0.25f},
    {"anglerfish", 11, 3.4f, 2.0f, 21, 23.2f, 1.5f, 2.6f, 0.55f, 1, 0.2f},
    {"GOLDEN FISH", 25, 5.4f, 2.6f, 16, 19.5f, 8, 8, 0.6f, 0, 0},  // only one, at the end
    {"jellyfish", 0, 1.5f, 1.6f, 7, 19, 0.7f, 1.4f, 0, 2, 0.15f},
    {"old boot", 0, 1.3f, 1.2f, 12, 23, 0.8f, 1.5f, 0.9f, 1, 0.1f},
}};
constexpr const Species& species(Kind kind) { return kSpecies[static_cast<std::size_t>(kind)]; }

struct Creature {
    int id;         // never used twice
    Kind kind;
    float x, y;     // its middle
    float speed;    // below 0 = to the left
    float home;     // the depth it swims around
    int weight;     // in units of 100 g, so that adding them up is exact
};

struct Fisher {
    Look look;
    float x;                         // where the line hangs
    float depth = 0;                 // of the hook
    bool holding = false;            // the button
    bool rising = false;             // the hook only catches on the way up
    float zapped = 0;                // seconds until the hook works again
    std::optional<Creature> hooked;  // on the way to the boat
    int weight = 0;                  // everything in the boat, in units of 100 g
    int caught = 0;                  // how many fish that are
    int best = 0;                    // the heaviest of them
    Kind best_kind = Kind::Sardine;
};

enum class Phase { Countdown, Playing, Winner, Over };

struct PhaseChanged { Phase phase; };
struct Dropped { net::PlayerId id; };                      // the hook goes into the water
struct Hooked { net::PlayerId id; Creature creature; };
struct Landed { net::PlayerId id; Creature creature; };    // it's in the boat
struct Zapped { net::PlayerId id; float x, y; };
struct GoldenAppeared {};
using Happening = std::variant<PhaseChanged, Dropped, Hooked, Landed, Zapped, GoldenAppeared>;

class Game {
public:
    explicit Game(const std::vector<Seat>& seats, unsigned seed = std::random_device{}());

    void button(net::PlayerId id, bool down);
    void remove_player(net::PlayerId id);
    void update(float dt);
    std::vector<Happening> take_happenings();  // everything since the last call

    Phase phase() const { return phase_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    float time_left() const;
    const std::map<net::PlayerId, Fisher>& fishers() const { return fishers_; }
    const std::vector<Creature>& sea() const { return sea_; }  // everything that isn't on a hook
    std::optional<net::PlayerId> winner() const { return winner_; }
    std::optional<net::PlayerId> leader() const;  // empty while nobody has a fish

    void put(Creature creature) { sea_.push_back(creature); }  // for the tests
    void empty_sea() { sea_.clear(); }                         // for one frame: new ones come in

private:
    void enter(Phase phase);
    float rnd(float low, float high);
    Creature make(Kind kind);  // comes in from the left or the right
    void swim(float dt);
    void fill_sea();
    void move_hook(net::PlayerId id, Fisher& fisher, float dt);
    void grab(net::PlayerId id, Fisher& fisher);
    void land(net::PlayerId id, Fisher& fisher);

    std::mt19937 rng_;
    std::map<net::PlayerId, Fisher> fishers_;
    std::vector<Creature> sea_;
    std::vector<Happening> happenings_;
    Phase phase_ = Phase::Countdown;
    float phase_t_ = 0, time_ = 0;
    int next_id_ = 0;
    int seats_;
    bool golden_came_ = false;
    std::optional<net::PlayerId> winner_;
};

}  // namespace hook_hope
