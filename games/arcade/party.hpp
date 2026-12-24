#pragma once
// Everyone who is here, across all the games: who they are, how often they won, who the
// host is and what they vote for. No drawing and no networking (tests: tests.cpp).
//
//   Lobby --host presses START--> Voting --> Chosen (title card) --> Playing --> Lobby

#include <map>
#include <optional>
#include <random>
#include <vector>

#include "look.hpp"
#include "minigame.hpp"
#include "net/events.hpp"

namespace arcade {

enum class Phase { Lobby, Voting, Chosen, Playing };

struct Member {
    Look look;
    int wins = 0;
    std::optional<int> vote;  // index of a game
};

class Party {
public:
    static constexpr std::size_t kMaxPlayers = 8;
    static constexpr float kVoteSeconds = 15;
    static constexpr float kAllVotedSeconds = 2.5f;  // left when everyone has voted: time to change
    static constexpr float kChosenSeconds = 4;

    explicit Party(int game_count, unsigned seed = std::random_device{}())
        : game_count_(game_count), rng_(seed) {}

    bool add(net::PlayerId id);  // false if it's full
    void remove(net::PlayerId id);
    void set_look(net::PlayerId id, Look look);
    void start(net::PlayerId who);            // only the host, only in the lobby
    void vote(net::PlayerId id, int game);    // can be changed until the time is up
    void finish(std::optional<net::PlayerId> winner);  // the game is over: back to the lobby
    void update(float dt);

    Phase phase() const { return phase_; }
    const std::map<net::PlayerId, Member>& members() const { return members_; }
    std::optional<net::PlayerId> host() const;  // the longest-connected phone
    float vote_time_left() const { return time_left_; }
    float phase_time() const { return phase_t_; }  // seconds since the phase began
    int votes_for(int game) const;
    int chosen() const { return chosen_; }  // which game won the vote
    bool tied() const { return tied_; }     // did luck have to decide between several?
    std::vector<Seat> seats() const;        // everyone here, for starting a game

private:
    void enter(Phase phase);
    void count_votes();

    int game_count_;
    std::mt19937 rng_;
    std::map<net::PlayerId, Member> members_;  // sorted by id = by who joined first
    Phase phase_ = Phase::Lobby;
    float phase_t_ = 0;
    float time_left_ = 0;
    int chosen_ = 0;
    bool tied_ = false;
    std::size_t round_size_ = 0;  // how many started this round
};

}  // namespace arcade
