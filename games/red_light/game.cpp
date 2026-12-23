#include "game.hpp"

#include <algorithm>
#include <utility>

#include "characters.hpp"

// ---- players ------------------------------------------------------------------

bool Game::add_player(net::PlayerId id) {
    if (players_.size() >= rules::kMaxPlayers) return false;

    // First value in [0, count) that nobody uses yet, so newcomers look unique.
    auto first_unused = [this](std::size_t count, int Look::* field) {
        for (int i = 0; i < static_cast<int>(count); ++i) {
            const bool taken = std::any_of(players_.begin(), players_.end(), [&](const auto& entry) {
                return entry.second.look.*field == i;
            });
            if (!taken) return i;
        }
        return 0;
    };

    Player player;
    player.look.design = first_unused(kDesigns.size(), &Look::design);
    player.look.color = first_unused(kColors.size(), &Look::color);
    player.look.name = kDesigns[static_cast<std::size_t>(player.look.design)].name;
    players_[id] = player;
    return true;
}

void Game::remove_player(net::PlayerId id) {
    players_.erase(id);
    if (winner_ == id) winner_.reset();
    if (players_.empty() && phase_ != Phase::Lobby) enter(Phase::Lobby);
}

void Game::set_look(net::PlayerId id, Look look) {
    const auto it = players_.find(id);
    if (it == players_.end() || phase_ != Phase::Lobby) return;

    // These numbers come from a phone, so never trust them as array indexes.
    auto valid = [](int& index, std::size_t count) {
        index = std::clamp(index, 0, static_cast<int>(count) - 1);
    };
    valid(look.design, kDesigns.size());
    valid(look.hat, kHats.size());
    valid(look.color, kColors.size());
    if (look.name.empty()) look.name = kDesigns[static_cast<std::size_t>(look.design)].name;
    it->second.look = std::move(look);
}

void Game::set_holding(net::PlayerId id, bool holding) {
    if (const auto it = players_.find(id); it != players_.end()) it->second.holding = holding;
}

void Game::start(net::PlayerId who) {
    if (phase_ == Phase::Lobby && host() == who) enter(Phase::Countdown);
}

std::optional<net::PlayerId> Game::host() const {
    if (players_.empty()) return std::nullopt;
    return players_.begin()->first;  // ids only go up, so the smallest joined first
}

// ---- phases ---------------------------------------------------------------------

void Game::enter(Phase phase) {
    phase_ = phase;
    phase_t_ = 0;
    happenings_.push_back(PhaseChanged{phase});

    if (phase == Phase::Lobby || phase == Phase::Countdown) {
        winner_.reset();
        light_ = Light::Green;
        for (auto& [id, player] : players_) {  // back to the start line, keep the look
            const Look look = player.look;
            player = Player{};
            player.look = look;
        }
    }
    if (phase == Phase::Playing) set_light(Light::Green);
}

void Game::update(float dt) {
    phase_t_ += dt;

    switch (phase_) {
        case Phase::Lobby:
            break;  // waiting for the host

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
            if (phase_t_ >= rules::kWinnerSeconds) enter(Phase::Lobby);
            break;
    }
}

// ---- the light ------------------------------------------------------------------

void Game::set_light(Light light) {
    light_ = light;
    light_t_ = 0;
    switch (light) {  // random lengths, so nobody can count it out
        case Light::Green: light_length_ = random(1.5f, 4.5f); break;
        case Light::Warning: light_length_ = rules::kWarningSeconds; break;
        case Light::Red: light_length_ = random(2.0f, 3.5f); break;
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
        case Light::Warning: set_light(Light::Red); break;
        case Light::Red: set_light(Light::Green); break;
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

    // Red light: moving is fine during the grace period, then it's cheating.
    if (light_ == Light::Red && light_t_ > rules::kGrace) {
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
