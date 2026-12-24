#include "party.hpp"

#include <algorithm>
#include <utility>

namespace arcade {

// ---- players ------------------------------------------------------------------

bool Party::add(net::PlayerId id) {
    if (members_.size() >= kMaxPlayers) return false;
    std::vector<Look> taken;
    for (const auto& [other, member] : members_) taken.push_back(member.look);
    members_[id].look = unused_look(taken);
    return true;
}

void Party::remove(net::PlayerId id) {
    members_.erase(id);
    if (members_.empty() && phase_ != Phase::Lobby) enter(Phase::Lobby);
}

void Party::set_look(net::PlayerId id, Look look) {
    if (const auto it = members_.find(id); it != members_.end()) it->second.look = make_valid(std::move(look));
}

std::optional<net::PlayerId> Party::host() const {
    // Ids only go up, so the smallest joined first. The keyboard test player is only the
    // host when there are no phones.
    for (const auto& [id, member] : members_) {
        if (id != kKeyboard) return id;
    }
    if (members_.empty()) return std::nullopt;
    return kKeyboard;
}

std::vector<Seat> Party::seats() const {
    std::vector<Seat> all;
    for (const auto& [id, member] : members_) all.push_back({id, member.look});
    return all;
}

// ---- voting --------------------------------------------------------------------

void Party::start(net::PlayerId who) {
    if (phase_ == Phase::Lobby && host() == who) enter(Phase::Voting);
}

void Party::vote(net::PlayerId id, int game) {
    const auto it = members_.find(id);
    if (phase_ != Phase::Voting || it == members_.end() || game < 0 || game >= game_count_) return;
    it->second.vote = game;
}

int Party::votes_for(int game) const {
    return static_cast<int>(
        std::count_if(members_.begin(), members_.end(), [game](const auto& entry) { return entry.second.vote == game; }));
}

// Most votes wins. When several games have the most (or nobody voted), luck decides.
void Party::count_votes() {
    int most = 0;
    for (int game = 0; game < game_count_; ++game) most = std::max(most, votes_for(game));
    std::vector<int> best;
    for (int game = 0; game < game_count_; ++game) {
        if (votes_for(game) == most) best.push_back(game);
    }
    tied_ = best.size() > 1;
    chosen_ = best[std::uniform_int_distribution<std::size_t>(0, best.size() - 1)(rng_)];
}

// ---- phases ---------------------------------------------------------------------

void Party::enter(Phase phase) {
    phase_ = phase;
    phase_t_ = 0;
    if (phase == Phase::Voting) {
        time_left_ = kVoteSeconds;
        for (auto& [id, member] : members_) member.vote.reset();
    }
    if (phase == Phase::Chosen) count_votes();
    if (phase == Phase::Playing) round_size_ = members_.size();
}

void Party::finish(std::optional<net::PlayerId> winner) {
    if (phase_ != Phase::Playing) return;
    // Beating nobody doesn't count
    if (winner && round_size_ > 1) {
        if (const auto it = members_.find(*winner); it != members_.end()) ++it->second.wins;
    }
    enter(Phase::Lobby);
}

void Party::update(float dt) {
    phase_t_ += dt;
    if (phase_ == Phase::Voting) {
        time_left_ -= dt;
        const bool all_voted = std::all_of(members_.begin(), members_.end(),
                                           [](const auto& entry) { return entry.second.vote.has_value(); });
        if (all_voted) time_left_ = std::min(time_left_, kAllVotedSeconds);
        if (time_left_ <= 0) enter(Phase::Chosen);
    } else if (phase_ == Phase::Chosen && phase_t_ >= kChosenSeconds) {
        enter(Phase::Playing);
    }
}

}  // namespace arcade
