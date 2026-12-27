#include "game.hpp"

#include <algorithm>
#include <utility>

namespace red_light {

// ---- players ------------------------------------------------------------------

Game::Game(const std::vector<Seat>& seats, unsigned seed) : rng_(seed) {
    for (const Seat& seat : seats) players_[seat.id].look = seat.look;
    enter(Phase::Countdown);
}

void Game::remove_player(net::PlayerId id) {
    players_.erase(id);
    if (winner_ == id) winner_.reset();
    if (players_.empty()) enter(Phase::Over);
}

void Game::set_holding(net::PlayerId id, bool holding) {
    if (const auto it = players_.find(id); it != players_.end()) it->second.holding = holding;
}

// ---- phases ---------------------------------------------------------------------

void Game::enter(Phase phase) {
    phase_ = phase;
    phase_t_ = 0;
    happenings_.push_back(PhaseChanged{phase});

    if (phase == Phase::Playing) set_light(Light::Green);
}

void Game::update(float dt) {
    phase_t_ += dt;

    switch (phase_) {
        case Phase::Countdown:
            if (phase_t_ >= rules::kCountdownSeconds) enter(Phase::Playing);
            break;

        case Phase::Playing: {
            update_light(dt);
            for (auto& [id, player] : players_) update_player(id, player, dt);

            // If several cross the line in the same frame, the furthest wins.
            const auto best = std::max_element(
                players_.begin(), players_.end(), [](const auto& a, const auto& b) {
                    return a.second.distance < b.second.distance;
                });
            if (best != players_.end() && best->second.distance >= rules::kTrackLength) {
                winner_ = best->first;
                happenings_.push_back(PlayerWon{best->first});
                for (auto& [id, player] : players_) player.walking = false;
                enter(Phase::Winner);
            }
            break;
        }

        case Phase::Winner:
            if (phase_t_ >= rules::kWinnerSeconds) enter(Phase::Over);
            break;

        case Phase::Over:
            break;
    }
}

// ---- the light ------------------------------------------------------------------

void Game::set_light(Light light) {
    was_fake_ = light == Light::Green && light_ == Light::Warning;
    if (light == Light::Green) reds_ = 0;
    if (light == Light::Red) ++reds_;
    light_ = light;
    light_t_ = 0;
    switch (light) {  // random lengths, so nobody can count it out
        case Light::Green: light_length_ = random(1.5f, 4.5f); break;
        case Light::Warning:
        case Light::Wait: light_length_ = random(rules::kWarningMin, rules::kWarningMax); break;
        case Light::Red: light_length_ = reds_ == 1 ? random(2.0f, 3.5f) : random(1.0f, 2.5f); break;
    }
    if (light == Light::Green) {
        for (auto& [id, player] : players_) player.frozen = false;
    }
    happenings_.push_back(LightChanged{light});
}

void Game::update_light(float dt) {
    light_t_ += dt;
    if (light_t_ < light_length_) return;
    switch (light_) {
        case Light::Green: set_light(Light::Warning); break;
        case Light::Warning:
            // Only decided now, so nothing on the screen can give it away early
            set_light(random(0, 1) < rules::kFakeChance ? Light::Green : Light::Red);
            break;
        case Light::Red: set_light(Light::Wait); break;
        case Light::Wait: set_light(random(0, 1) < rules::kRedAgain ? Light::Red : Light::Green); break;
    }
}

// ---- walking and getting caught ----------------------------------------------------

void Game::update_player(net::PlayerId id, Player& player, float dt) {
    if (player.returning()) {
        player.walking = false;
        player.return_t += dt;
        const float k = std::min(1.0f, player.return_t / rules::kReturnSeconds);
        const float left = (1 - k) * (1 - k) * (1 - k);  // fast at first, then slows down
        player.distance = player.return_from * left;
        if (k >= 1.0f) player.return_t = -1;
        return;
    }

    player.walking = player.holding && !player.frozen;
    if (!player.walking) return;

    // Moving is fine for a moment after the first red. After that it's cheating until green.
    const bool grace = light_ == Light::Red && reds_ == 1 && light_t_ <= rules::kGrace;
    if ((light_ == Light::Red || light_ == Light::Wait) && !grace) {
        happenings_.push_back(PlayerCaught{id, player.distance});
        player.walking = false;
        player.frozen = true;  // or holding the button would get them caught again and again
        player.return_t = 0;
        player.return_from = player.distance;
        return;
    }

    player.distance += rules::kWalkSpeed * dt;
}

// ---- helpers ----------------------------------------------------------------------

std::vector<Happening> Game::take_happenings() {
    return std::exchange(happenings_, {});
}

float Game::random(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(rng_);
}

}  // namespace red_light
