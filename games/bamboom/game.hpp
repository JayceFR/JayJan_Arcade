#pragma once
// The rules of BAMBOOM: rolling pandas and a ticking bomb. No drawing and no networking,
// so it can be tested without a window (bamboom_tests).
//
// A flick makes a panda roll until it hits something: then it rebounds and slows down. Touching passes the bomb on. When the
// time is up, whoever has it is out and somebody else gets a new one. The last panda wins.

#include <map>
#include <optional>
#include <random>
#include <variant>
#include <vector>

#include "arena.hpp"
#include "minigame.hpp"

namespace bamboom {

namespace rules {
inline constexpr float kRadius = 0.6f;       // of a panda, in tiles
inline constexpr float kSpeed = 9;           // tiles per second
inline constexpr float kHolderSpeed = 1.13f; // times faster, or running away is too easy

// Walls and trees obey physics: the speed along the wall stays, of the speed into it only a
// bit comes back. Straight on that's a small rebound, at an angle it goes on along the wall.
inline constexpr float kWallBounce = 0.45f;  // of the speed into the wall
inline constexpr float kScrape = 0.5f;       // flatter than 30 degrees: slides along at full speed
// After a real collision a panda gets slower and slower, and stops. Only a new flick gets it
// going again, at full speed. Off a mushroom or a panda it rolls back with this speed:
inline constexpr float kReboundMushroom = 0.8f, kReboundPanda = 0.8f;  // times kSpeed
inline constexpr float kSlowing = 0.75f;     // lost per second, times kSpeed

inline constexpr float kFuseLong = 15, kFuseShort = 8;  // seconds: with 6 or more pandas, with 2
inline constexpr int kTwoBombs = 6;          // from this many pandas on there are two bombs
inline constexpr float kFirstBomb = 1.5f, kNextBomb = 2;  // seconds without a bomb
inline constexpr float kNoPass = 0.3f;       // a new holder can't pass it on right away
inline constexpr float kNoTagBack = 1;       // and for this long not to whoever it came from
inline constexpr float kBlast = 3;           // tiles: a blast clears the bamboo, nothing else

// Pandas eat bamboo while they roll over it. It never stops them, it makes them faster.
inline constexpr float kBoostSpeed = 1.35f;  // times faster
inline constexpr float kBoostSeconds = 1;
inline constexpr float kRegrow = 9;          // seconds until eaten bamboo is back

// Ghosts are out for a reason: they can only turn a rolling panda a little, now and then.
inline constexpr float kGhostSpeed = 0.75f;  // times kSpeed
inline constexpr float kGhostTurn = 0.25f;   // radians: 14 degrees
inline constexpr float kGhostWait = 4;       // seconds until the same ghost can do it again

inline constexpr float kCountdownSeconds = 3, kWinnerSeconds = 6;
}  // namespace rules

struct Panda {
    Look look;
    Vec at;
    Vec way;               // the direction it rolls or last rolled in, length 1
    bool rolling = false;
    float pace = 1;        // times the normal speed. Below 1 = it hit something and is slowing down
    Vec aim;               // where the stick is; (0, 0) = nobody touches it
    bool alive = true;     // dead = a ghost
    float boost = 0;       // seconds it's still faster, from eating bamboo
    float ghost_wait = 0;  // seconds until this ghost can nudge again
};

struct Bomb {
    net::PlayerId holder;
    std::optional<net::PlayerId> from;  // who passed it on
    float held = 0;                     // seconds since the holder got it
};

enum class Phase { Countdown, Playing, Winner, Over };

struct PhaseChanged { Phase phase; };
struct BombGiven { net::PlayerId id; };                       // fell from the sky
struct BombPassed { net::PlayerId from, to; Vec at; };
struct Blasted { net::PlayerId id; Vec at; };
struct Bumped { Vec at; };                                    // two pandas
struct Bounced { Vec at; bool stone, scrape; };               // off a wall, or the trees
struct Boinged { Vec at; Vec mushroom; };
struct BambooEaten { net::PlayerId id; Vec at; };
struct BambooBlasted { Vec at; };
struct BambooGrown { Vec at; };
struct Nudged { net::PlayerId ghost, panda; Vec at; };
using Happening = std::variant<PhaseChanged, BombGiven, BombPassed, Blasted, Bumped, Bounced, Boinged, BambooEaten,
                               BambooBlasted, BambooGrown, Nudged>;

class Game {
public:
    explicit Game(const std::vector<Seat>& seats, unsigned seed = std::random_device{}());

    // The stick moved. Letting go of it, (0, 0), rolls the way it was pulled last.
    void stick(net::PlayerId id, float x, float y);
    void remove_player(net::PlayerId id);
    void update(float dt);
    std::vector<Happening> take_happenings();  // everything since the last call

    Phase phase() const { return phase_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    const Arena& arena() const { return arena_; }
    const std::map<net::PlayerId, Panda>& pandas() const { return pandas_; }
    const std::vector<Bomb>& bombs() const { return bombs_; }  // they all blow up together
    float fuse() const { return fuse_; }                       // seconds left
    float fuse_length() const { return fuse_length_; }
    bool holds_bomb(net::PlayerId id) const;
    int alive_count() const;
    // Where this panda would roll if the stick was let go now, a point every kPathStep tiles.
    // Ends where it comes to rest. Empty when nobody aims.
    static constexpr float kPathStep = 0.1f;
    std::vector<Vec> path(net::PlayerId id) const;
    std::optional<net::PlayerId> winner() const { return winner_; }

    // If it touches something: out of it, and the new way and speed if it was moving in.
    struct Hit {
        Arena::Contact contact;
        Tile tile;
        float into;  // 1 = straight on, 0 = only touching
    };
    static std::optional<Hit> bounce(const Arena& arena, Vec& at, Vec& way, float& pace);

private:
    void enter(Phase phase);
    void check_winner();
    void update_bombs(float dt);
    std::optional<net::PlayerId> somebody_without_bomb();
    void blow_up();
    void move(net::PlayerId id, Panda& panda, float dt);
    void move_ghost(Panda& ghost, float dt);
    void hit_obstacles(Panda& panda);
    void cut_bamboo(Vec at);  // it grows back later
    void grow_bamboo(float dt);
    void bump_pandas();
    void try_pass(net::PlayerId from, net::PlayerId to);
    void nudge_pandas(float dt);

    std::mt19937 rng_;
    Arena arena_;
    std::map<net::PlayerId, Panda> pandas_;
    std::vector<Bomb> bombs_;
    struct Stump {
        Vec at;
        float seconds;  // until it's back
    };
    std::vector<Stump> stumps_;
    std::vector<Happening> happenings_;
    Phase phase_ = Phase::Countdown;
    float phase_t_ = 0;
    float fuse_ = 0, fuse_length_ = 1;
    float next_bomb_ = rules::kFirstBomb;
    bool solo_;  // one player, just trying it out: it goes on until the first blast
    std::optional<net::PlayerId> winner_;
};

}  // namespace bamboom
