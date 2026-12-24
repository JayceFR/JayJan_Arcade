#pragma once
// The rules of Crater: who is where, aiming, rockets, explosions. No drawing and
// no networking, so it can be tested on its own (tests.cpp).

#include <map>
#include <random>
#include <variant>
#include <vector>

#include "net/events.hpp"
#include "tank.hpp"
#include "terrain.hpp"

struct Rocket {
    // Distances in cells, speeds in cells per second.
    static constexpr float kSpeed = 105;
    static constexpr float kGravity = 45;       // less than a tank's, so shots fly quite straight
    static constexpr float kCraterRadius = 7;
    static constexpr float kPushRadius = 13;    // tanks this close are thrown away
    static constexpr float kPushSpeed = 105;
    static constexpr float kReloadSeconds = 0.7f;
    static constexpr float kFullPull = 0.92f;   // the aim stick is "all the way" from here

    net::PlayerId owner = 0;
    float x = 0, y = 0;
    float vx = 0, vy = 0;
    float age = 0;  // seconds
};

// Things that happened during update(), for sounds, effects and phone vibration.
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
struct TankHit {
    net::PlayerId id, by;
};
struct Armed {  // the aim stick reached the end: letting go now fires
    net::PlayerId id;
};
using Happening = std::variant<Fired, Exploded, TankHit, Armed>;

class Battle {
public:
    explicit Battle(unsigned seed = std::random_device{}());

    void new_map();  // also drops everyone in again
    void respawn_all();
    void add_player(net::PlayerId id);
    void remove_player(net::PlayerId id);

    void drive(net::PlayerId id, float stick_x);

    // The aim stick moved. Pulling it all the way and letting go fires. Letting go
    // from anywhere else cancels, so players can aim in peace.
    void aim(net::PlayerId id, float x, float y);

    void update(float dt);
    std::vector<Happening> take_happenings();

    const Terrain& terrain() const { return terrain_; }
    const std::map<net::PlayerId, Tank>& tanks() const { return tanks_; }
    const std::vector<Rocket>& rockets() const { return rockets_; }

    // Where a rocket fired by this tank in this direction (length 1) starts.
    static Rocket launch(const Tank& tank, float direction_x, float direction_y);

private:
    friend struct BattleTest;  // lets tests.cpp build special situations

    void respawn(Tank& tank);
    void fire(net::PlayerId id, Tank& tank);
    bool move_rocket(Rocket& rocket, float dt);  // false when it's gone
    void explode(const Rocket& rocket);

    std::mt19937 rng_;
    Terrain terrain_;
    std::map<net::PlayerId, Tank> tanks_;
    std::vector<Rocket> rockets_;
    std::vector<Happening> happenings_;
};
