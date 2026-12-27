#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace light_fingers {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;

Vec towards(float angle) { return {std::cos(angle), std::sin(angle)}; }

// From one angle to another the short way round, -pi to pi
float turn_between(float from, float to) { return std::remainder(to - from, 2 * kPi); }

}  // namespace

int Thief::carried() const {
    int sum = 0;
    for (const Loot& loot : sack) sum += loot.value;
    return sum;
}

int Thief::weight() const {
    int sum = 0;
    for (const Loot& loot : sack) sum += loot.weight;
    return sum;
}

Game::Game(const std::vector<Seat>& seats, unsigned seed)
    : rng_(seed),
      museum_(std::uniform_int_distribution<int>(0, Museum::kMaps - 1)(rng_)),
      loot_count_(static_cast<std::size_t>(loot_for(static_cast<int>(seats.size())))) {
    int index = 0;
    for (const Seat& seat : seats) {  // two rows of four at the hideout
        Thief thief;
        thief.look = seat.look;
        thief.at = {Museum::kHideout.x - 1.5f + static_cast<float>(index % 4), Museum::kHideout.y - 0.5f + static_cast<float>(index / 4 % 2)};
        thieves_.emplace(seat.id, std::move(thief));
        ++index;
    }
    place_guards(guards_for(index));
    while (loot_.size() < loot_count_) place_loot(false);
    enter(Phase::Countdown);
}

float Game::random(float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng_); }

// Every guard has their own part of the museum, from left to right, and walks the same
// round again and again. So thieves can learn it.
void Game::place_guards(int count) {
    const float part = static_cast<float>(Museum::kWidth) / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        Guard guard;
        const float middle = part * (static_cast<float>(i) + 0.5f);
        for (float strict = 1; guard.route.size() < 4; strict *= 0.98f) {  // always finds something
            const Vec point = museum_.random_floor(rng_);
            if (std::abs(point.x - middle) > part * 0.75f / strict) continue;
            if (length(point - Museum::kHideout) < 6 * strict) continue;
            if (!Museum::guards_allowed(static_cast<int>(point.x), static_cast<int>(point.y))) continue;
            const bool crowded = std::any_of(guard.route.begin(), guard.route.end(), [&](Vec other) { return length(other - point) < 4.5f * strict; });
            if (!crowded) guard.route.push_back(point);
        }
        guard.at = guard.route[0];
        guard.next = 1;
        guard.angle = random(-kPi, kPi);
        guards_.push_back(std::move(guard));
    }
}

void Game::place_loot(bool restock) {
    for (int tries = 0; tries < 200; ++tries) {
        const Vec at = museum_.random_floor(rng_);
        const float far = length(at - Museum::kHideout);
        if (far < 5) continue;
        if (std::any_of(loot_.begin(), loot_.end(), [&](const Loot& other) { return length(other.at - at) < 1.5f; })) continue;
        // Nothing appears right in front of anybody
        if (restock && std::any_of(thieves_.begin(), thieves_.end(), [&](const auto& entry) { return length(entry.second.at - at) < 5; })) continue;
        const bool gold = far > rules::kFarFromHideout && random(0, 1) < 0.5f;
        loot_.push_back(gold ? Loot{at, 300, 2} : Loot{at, 100, 1});
        return;
    }
    if (!restock) loot_count_ = loot_.size();  // full: don't try for ever
}

void Game::stick(net::PlayerId id, float x, float y) {
    if (const auto it = thieves_.find(id); it != thieves_.end()) it->second.stick = {x, y};
}

void Game::remove_player(net::PlayerId id) {
    const auto it = thieves_.find(id);
    if (it == thieves_.end()) return;
    for (Loot& loot : it->second.sack) {
        loot.at = it->second.at;
        if (museum_.at(loot.at) == Tile::Floor) loot_.push_back(loot);
    }
    for (Guard& guard : guards_) {
        if (guard.target == id) look_around(guard);
    }
    thieves_.erase(it);
    if (winner_ == id) winner_.reset();
}

std::vector<Happening> Game::take_happenings() { return std::exchange(happenings_, {}); }

float Game::time_left() const {
    if (phase_ == Phase::Countdown) return rules::kRoundSeconds;
    return phase_ == Phase::Playing ? std::max(0.0f, rules::kRoundSeconds - phase_t_) : 0;
}

void Game::enter(Phase phase) {
    phase_ = phase;
    phase_t_ = 0;
    if (phase == Phase::Winner) find_winner();
    happenings_.push_back(PhaseChanged{phase});
}

// The richest. With the same amount, whoever had it first.
void Game::find_winner() {
    for (const auto& [id, thief] : thieves_) {
        if (thief.banked == 0) continue;
        if (winner_) {
            const Thief& best = thieves_.at(*winner_);
            if (thief.banked < best.banked || (thief.banked == best.banked && thief.banked_at >= best.banked_at)) continue;
        }
        winner_ = id;
    }
}

void Game::update(float dt) {
    phase_t_ += dt;
    switch (phase_) {
        case Phase::Countdown:
            if (phase_t_ >= rules::kCountdownSeconds) enter(Phase::Playing);
            return;
        case Phase::Winner:
            if (phase_t_ >= rules::kWinnerSeconds) enter(Phase::Over);
            return;
        case Phase::Over: return;
        case Phase::Playing: break;
    }
    if (phase_t_ >= rules::kRoundSeconds || thieves_.empty()) {
        enter(Phase::Winner);
        return;
    }

    for (auto& [id, thief] : thieves_) {
        move(id, thief, dt);
        collect(id, thief);
    }
    for (Guard& guard : guards_) update_guard(guard, dt);

    if (loot_.size() < loot_count_) {
        restock_ -= dt;
        if (restock_ <= 0) {
            place_loot(true);
            restock_ = rules::kRestock;
        }
    }
}

// ---- thieves ------------------------------------------------------------------------------

void Game::move(net::PlayerId id, Thief& thief, float dt) {
    thief.stunned = std::max(0.0f, thief.stunned - dt);
    const float pull = length(thief.stick);
    thief.moving = pull > 0.15f && thief.stunned == 0;  // a resting thumb isn't a step
    thief.running = thief.moving && pull >= rules::kRunFrom;
    if (!thief.moving) return;

    thief.way = thief.stick * (1 / pull);
    const float slower = std::max(rules::kSlowest, 1 - rules::kSlowerPerWeight * static_cast<float>(thief.weight()));
    const float speed = (thief.running ? rules::kRun : rules::kTiptoe) * slower;
    thief.at = museum_.push_out(thief.at + thief.way * (speed * dt), rules::kRadius);

    thief.next_step = std::max(0.0f, thief.next_step - dt);
    if (thief.running && thief.next_step == 0) {
        thief.next_step = rules::kStepSeconds;
        if (!safe(thief)) make_noise(id, thief.at);
    }
}

void Game::collect(net::PlayerId id, Thief& thief) {
    if (museum_.at(thief.at) == Tile::Hideout) {
        const int value = thief.carried();
        if (value == 0) return;
        thief.banked += value;
        thief.banked_at = phase_t_;
        thief.sack.clear();
        happenings_.push_back(Banked{id, value});
        return;
    }
    if (thief.stunned > 0) return;
    std::erase_if(loot_, [&](const Loot& loot) {
        if (length(loot.at - thief.at) > rules::kReach) return false;
        thief.sack.push_back(loot);
        happenings_.push_back(PickedUp{id, loot.value, loot.at});
        return true;
    });
}

void Game::make_noise(net::PlayerId id, Vec at) {
    happenings_.push_back(Noise{id, at});
    for (Guard& guard : guards_) {
        if (guard.mood == Mood::Chase || guard.ignores > 0) continue;
        const float distance = length(guard.at - at);
        if (distance > (museum_.sees(guard.at, at) ? rules::kHears : rules::kHearsThroughWalls)) continue;
        if (guard.mood != Mood::Curious) {
            guard.wait = rules::kStartled;
            happenings_.push_back(Heard{guard.at});
        }
        guard.mood = Mood::Curious;
        guard.goal = at;
    }
}

void Game::catch_thief(net::PlayerId id, Thief& thief) {
    happenings_.push_back(Caught{id, thief.at, thief.carried()});
    // Everything falls out of the sack, in a circle
    const auto count = static_cast<float>(thief.sack.size());
    float index = 0;
    for (Loot loot : thief.sack) {
        const float far = count == 1 ? 0 : 0.5f + 0.1f * count;
        loot.at = thief.at + towards(2 * kPi * index / count) * far;
        // Not behind a wall and not in the hideout
        if (!museum_.sees(thief.at, loot.at)) loot.at = thief.at;
        loot.at = museum_.push_out(loot.at, 0.25f);
        if (museum_.at(loot.at) != Tile::Floor) loot.at = thief.at;
        loot_.push_back(loot);
        ++index;
    }
    thief.sack.clear();
    thief.at = Museum::kHideout;
    thief.stunned = rules::kStunned;
    thief.moving = thief.running = false;
}

// ---- guards -------------------------------------------------------------------------------

float Game::light(const Guard& guard, Vec point) const {
    const Vec way = point - guard.at;
    const float distance = length(way);
    if (distance >= rules::kLightLength) return 0;
    if (distance > 0.01f && std::abs(turn_between(guard.angle, std::atan2(way.y, way.x))) > rules::kLightHalf) return 0;
    if (!museum_.sees(guard.at, point)) return 0;
    return 1 - 0.8f * distance / rules::kLightLength;
}

void Game::look_around(Guard& guard) {
    guard.mood = Mood::LookAround;
    guard.wait = rules::kLookAround;
    guard.look_from = guard.angle;
    guard.target.reset();
    guard.notice = 0;
}

bool Game::walk(Guard& guard, Vec to, float speed, float dt) {
    if (length(to - guard.at) < 0.15f) return true;
    const Vec way = museum_.next_step(guard.at, to, true) - guard.at;
    const float distance = length(way);
    if (distance < 0.001f) return true;  // there's no way: as if we were there
    const float turn = turn_between(guard.angle, std::atan2(way.y, way.x));
    guard.angle += std::clamp(turn, -rules::kTurn * dt, rules::kTurn * dt);
    if (std::abs(turn) > 1) return false;  // turn round first
    guard.at = guard.at + way * (std::min(speed * dt, distance) / distance);
    return false;
}

// Decides who to chase: the closest thief in the light, after looking for a moment.
void Game::look_for_thieves(Guard& guard, float dt) {
    std::optional<net::PlayerId> closest;
    float distance = 1000;
    for (const auto& [id, thief] : thieves_) {
        const float d = length(thief.at - guard.at);
        if (safe(thief) || d >= distance || light(guard, thief.at) <= 0) continue;
        closest = id;
        distance = d;
    }
    if (!closest) {
        guard.notice = std::max(0.0f, guard.notice - dt);
        return;
    }
    if (guard.mood == Mood::Chase) {  // whoever is closest now. Run past somebody to get rid of the guard
        if (guard.target != closest) happenings_.push_back(Spotted{*closest, guard.at});
        guard.target = closest;
        guard.lost = 0;
        return;
    }
    if (guard.notice == 0) happenings_.push_back(Noticed{*closest});
    guard.notice += dt / rules::kNotice * (2 - distance / rules::kLightLength);
    if (guard.notice < 1) return;
    guard.mood = Mood::Chase;
    guard.target = closest;
    guard.lost = 0;
    guard.wait = 0;
    happenings_.push_back(Spotted{*closest, guard.at});
}

void Game::update_guard(Guard& guard, float dt) {
    guard.ignores = std::max(0.0f, guard.ignores - dt);
    look_for_thieves(guard, dt);
    switch (guard.mood) {
        case Mood::Patrol:
            if (guard.notice > 0) break;  // stops: "is there somebody?"
            if (walk(guard, guard.route[guard.next], rules::kPatrol, dt)) guard.next = (guard.next + 1) % guard.route.size();
            break;
        case Mood::Curious:
            guard.wait = std::max(0.0f, guard.wait - dt);
            if (guard.wait == 0 && guard.notice == 0 && walk(guard, guard.goal, rules::kCurious, dt)) {
                look_around(guard);
                guard.ignores = rules::kIgnores;
            }
            break;
        case Mood::LookAround: {
            guard.wait -= dt;
            const float done = 1 - guard.wait / rules::kLookAround;
            if (guard.notice == 0) guard.angle = guard.look_from + 1.1f * std::sin(done * 2 * kPi);
            if (guard.wait <= 0) guard.mood = Mood::Patrol;
            break;
        }
        case Mood::Chase: {
            const auto it = guard.target ? thieves_.find(*guard.target) : thieves_.end();
            if (it == thieves_.end() || safe(it->second)) {
                look_around(guard);
                break;
            }
            guard.lost += dt;
            // For a moment they still know where the thief went, then only where they lost them
            if (guard.lost < 0.4f) guard.goal = it->second.at;
            const bool arrived = walk(guard, guard.goal, rules::kChase, dt);
            if (guard.lost > rules::kLoses || (arrived && guard.lost >= 0.4f)) look_around(guard);
            break;
        }
    }

    // Touching a guard is never a good idea
    for (auto& [id, thief] : thieves_) {
        if (safe(thief) || length(thief.at - guard.at) > rules::kRadius + rules::kGuardRadius || !museum_.sees(guard.at, thief.at)) continue;
        catch_thief(id, thief);
        look_around(guard);
    }
}

}  // namespace light_fingers
