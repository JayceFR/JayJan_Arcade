#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace hook_hope {

Game::Game(const std::vector<Seat>& seats, unsigned seed) : rng_(seed), seats_(static_cast<int>(seats.size())) {
    const float slot = rules::kWidth / static_cast<float>(std::max<std::size_t>(seats.size(), 1));
    float x = slot / 2;
    for (const Seat& seat : seats) {
        Fisher fisher;
        fisher.look = seat.look;
        fisher.x = x;
        fishers_.emplace(seat.id, fisher);
        x += slot;
    }
    fill_sea();
    for (Creature& creature : sea_) creature.x = rnd(0, rules::kWidth);  // the first ones are there already
    enter(Phase::Countdown);
}

float Game::rnd(float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng_); }

void Game::button(net::PlayerId id, bool down) {
    if (const auto it = fishers_.find(id); it != fishers_.end()) it->second.holding = down;
}

void Game::remove_player(net::PlayerId id) {
    const auto it = fishers_.find(id);
    if (it == fishers_.end()) return;
    if (it->second.hooked) sea_.push_back(*it->second.hooked);  // lucky fish
    fishers_.erase(it);
    if (winner_ == id) winner_.reset();
    if (fishers_.empty()) enter(Phase::Over);
}

std::vector<Happening> Game::take_happenings() { return std::exchange(happenings_, {}); }

float Game::time_left() const {
    if (phase_ == Phase::Countdown) return rules::kSeconds;
    return phase_ == Phase::Playing ? std::max(0.0f, rules::kSeconds - phase_t_) : 0;
}

std::optional<net::PlayerId> Game::leader() const {
    std::optional<net::PlayerId> first;
    for (const auto& [id, fisher] : fishers_) {
        if (fisher.weight == 0) continue;
        // Equally heavy: whoever has the biggest fish
        const Fisher* other = first ? &fishers_.at(*first) : nullptr;
        if (!other || std::pair(fisher.weight, fisher.best) > std::pair(other->weight, other->best)) first = id;
    }
    return first;
}

void Game::enter(Phase phase) {
    if (phase == Phase::Winner) {
        // What's on a hook when the time is up still counts
        for (auto& [id, fisher] : fishers_) {
            if (fisher.hooked) land(id, fisher);
        }
        winner_ = leader();
    }
    phase_ = phase;
    phase_t_ = 0;
    happenings_.push_back(PhaseChanged{phase});
}

void Game::update(float dt) {
    if (phase_ == Phase::Over) return;
    phase_t_ += dt;
    time_ += dt;
    swim(dt);
    fill_sea();
    if (phase_ == Phase::Countdown && phase_t_ >= rules::kCountdownSeconds) enter(Phase::Playing);
    if (phase_ == Phase::Winner && phase_t_ >= rules::kWinnerSeconds) enter(Phase::Over);
    if (phase_ == Phase::Winner) {  // everyone pulls up their empty hook
        for (auto& [id, fisher] : fishers_) fisher.depth = std::max(0.0f, fisher.depth - rules::kRise * dt);
    }
    if (phase_ != Phase::Playing) return;

    if (!golden_came_ && time_left() <= rules::kGolden) {
        golden_came_ = true;
        sea_.push_back(make(Kind::Golden));
        happenings_.push_back(GoldenAppeared{});
    }
    // Two hooks can't touch the same fish at once, so the order doesn't matter much
    for (auto& [id, fisher] : fishers_) move_hook(id, fisher, dt);
    if (time_left() <= 0) enter(Phase::Winner);
}

// ---- the sea ----------------------------------------------------------------------------

Creature Game::make(Kind kind) {
    const Species& s = species(kind);
    const bool left = rnd(0, 1) < 0.5f;
    Creature creature{};
    creature.id = next_id_++;
    creature.kind = kind;
    creature.home = creature.y = rnd(s.top, s.bottom);
    creature.speed = rnd(s.slow, s.fast) * (left ? 1.0f : -1.0f);
    // Not all at the edge at once
    const float outside = s.half_w + (kind == Kind::Golden ? 0 : rnd(0, 6));
    creature.x = left ? -outside : rules::kWidth + outside;
    creature.weight = static_cast<int>(std::round(s.weight * 10 * rnd(0.65f, 1.35f)));
    return creature;
}

void Game::swim(float dt) {
    for (Creature& creature : sea_) {
        creature.x += creature.speed * dt;
        const auto phase = static_cast<float>(creature.id);
        const float swing = creature.kind == Kind::Golden ? 2.5f : creature.kind == Kind::Jelly ? 1.2f : 0.35f;
        creature.y = creature.home + swing * std::sin(time_ * 1.1f + phase);
        // The golden fish stays until somebody has it
        if (creature.kind == Kind::Golden) {
            const float edge = species(Kind::Golden).half_w;
            if (creature.x < -edge) creature.speed = std::abs(creature.speed);
            if (creature.x > rules::kWidth + edge) creature.speed = -std::abs(creature.speed);
        }
    }
    std::erase_if(sea_, [](const Creature& c) { return c.x < -12 || c.x > rules::kWidth + 12; });
}

void Game::fill_sea() {
    for (std::size_t i = 0; i < kSpecies.size(); ++i) {
        const auto kind = static_cast<Kind>(i);
        const int wanted = static_cast<int>(kSpecies[i].number + kSpecies[i].per_player * static_cast<float>(seats_));
        const auto here = std::count_if(sea_.begin(), sea_.end(), [kind](const Creature& c) { return c.kind == kind; });
        for (auto n = here; n < wanted; ++n) sea_.push_back(make(kind));
    }
}

// ---- hooks --------------------------------------------------------------------------------

void Game::move_hook(net::PlayerId id, Fisher& fisher, float dt) {
    fisher.zapped = std::max(0.0f, fisher.zapped - dt);
    if (fisher.hooked) {  // comes up by itself, whatever the button does
        fisher.depth -= rules::kRise * species(fisher.hooked->kind).pull * dt;
        fisher.hooked->x = fisher.x;
        fisher.hooked->y = fisher.depth;
        if (fisher.depth <= 0) land(id, fisher);
        return;
    }
    if (fisher.holding && fisher.zapped <= 0) {
        if (fisher.depth <= 0) happenings_.push_back(Dropped{id});
        fisher.rising = false;
        fisher.depth = std::min(rules::kDepth - 0.8f, fisher.depth + rules::kSink * dt);
    } else {
        fisher.rising = fisher.depth > 0;
        fisher.depth = std::max(0.0f, fisher.depth - rules::kRise * dt);
        if (fisher.rising && fisher.zapped <= 0) grab(id, fisher);
    }
}

void Game::grab(net::PlayerId id, Fisher& fisher) {
    const auto touched = std::find_if(sea_.begin(), sea_.end(), [&](const Creature& c) {
        const Species& s = species(c.kind);
        const float dx = (c.x - fisher.x) / (s.half_w + rules::kReach), dy = (c.y - fisher.depth) / (s.half_h + rules::kReach);
        return dx * dx + dy * dy < 1;
    });
    if (touched == sea_.end()) return;
    if (touched->kind == Kind::Jelly) {  // stays where it is, and the hook comes up empty
        fisher.zapped = rules::kZapped;
        happenings_.push_back(Zapped{id, fisher.x, fisher.depth});
        return;
    }
    fisher.hooked = *touched;
    sea_.erase(touched);
    happenings_.push_back(Hooked{id, *fisher.hooked});
}

void Game::land(net::PlayerId id, Fisher& fisher) {
    const Creature creature = *fisher.hooked;
    fisher.hooked.reset();
    fisher.depth = 0;
    fisher.rising = false;
    fisher.weight += creature.weight;
    if (creature.weight > 0) ++fisher.caught;
    if (creature.weight > fisher.best) {
        fisher.best = creature.weight;
        fisher.best_kind = creature.kind;
    }
    happenings_.push_back(Landed{id, creature});
}

}  // namespace hook_hope
