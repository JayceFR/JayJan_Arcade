#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace bamboom {

Game::Game(const std::vector<Seat>& seats, unsigned seed) : rng_(seed), arena_(rng_), solo_(seats.size() == 1) {
    std::vector<int> places = {0, 1, 2, 3, 4, 5, 6, 7};
    std::shuffle(places.begin(), places.end(), rng_);
    std::size_t next = 0;
    for (const Seat& seat : seats) {
        Panda panda;
        panda.look = seat.look;
        panda.at = Arena::spawn(places[next++ % places.size()]);
        pandas_.emplace(seat.id, panda);
    }
    enter(Phase::Countdown);
}

void Game::stick(net::PlayerId id, float x, float y) {
    const auto it = pandas_.find(id);
    if (it == pandas_.end()) return;
    Panda& panda = it->second;
    if (x != 0 || y != 0) {
        panda.aim = {x, y};
        return;
    }
    // Let go. A tap in the middle of the stick isn't a direction.
    if (length(panda.aim) > 0.1f) {
        panda.way = normal(panda.aim);
        panda.pace = 1;
        panda.rolling = true;  // during the countdown: it starts rolling on GO
    }
    panda.aim = {};
}

void Game::remove_player(net::PlayerId id) {
    pandas_.erase(id);
    if (winner_ == id) winner_.reset();
    for (std::size_t i = 0; i < bombs_.size();) {
        if (bombs_[i].holder != id) {
            ++i;
            continue;
        }
        // The bomb stays in the game, with enough time to do something about it
        bombs_.erase(bombs_.begin() + static_cast<std::ptrdiff_t>(i));
        if (const auto next = somebody_without_bomb()) {
            bombs_.push_back({*next, std::nullopt, 0});
            fuse_ = std::max(fuse_, 4.0f);
            happenings_.push_back(BombGiven{*next});
        }
    }
    if (pandas_.empty()) enter(Phase::Over);
    if (phase_ == Phase::Playing) check_winner();
}

std::vector<Happening> Game::take_happenings() { return std::exchange(happenings_, {}); }

bool Game::holds_bomb(net::PlayerId id) const {
    return std::any_of(bombs_.begin(), bombs_.end(), [id](const Bomb& bomb) { return bomb.holder == id; });
}

int Game::alive_count() const {
    return static_cast<int>(
        std::count_if(pandas_.begin(), pandas_.end(), [](const auto& entry) { return entry.second.alive; }));
}

// ---- rounds -------------------------------------------------------------------------

void Game::enter(Phase phase) {
    phase_ = phase;
    phase_t_ = 0;
    happenings_.push_back(PhaseChanged{phase});
}

void Game::check_winner() {
    if (alive_count() > (solo_ ? 0 : 1)) return;
    for (const auto& [id, panda] : pandas_) {
        if (panda.alive) winner_ = id;
    }
    bombs_.clear();
    enter(Phase::Winner);
}

void Game::update(float dt) {
    phase_t_ += dt;
    if (phase_ == Phase::Countdown && phase_t_ >= rules::kCountdownSeconds) enter(Phase::Playing);
    if (phase_ == Phase::Winner && phase_t_ >= rules::kWinnerSeconds) enter(Phase::Over);
    if (phase_ == Phase::Countdown || phase_ == Phase::Over) return;

    for (auto& [id, panda] : pandas_) {
        if (panda.alive) move(id, panda, dt);
        else move_ghost(panda, dt);
    }
    bump_pandas();
    grow_bamboo(dt);
    if (phase_ != Phase::Playing) return;
    nudge_pandas(dt);
    update_bombs(dt);
    check_winner();
}

// ---- the bomb -------------------------------------------------------------------------

std::optional<net::PlayerId> Game::somebody_without_bomb() {
    std::vector<net::PlayerId> choices;
    for (const auto& [id, panda] : pandas_) {
        if (panda.alive && !holds_bomb(id)) choices.push_back(id);
    }
    if (choices.empty()) return std::nullopt;
    return choices[std::uniform_int_distribution<std::size_t>(0, choices.size() - 1)(rng_)];
}

void Game::update_bombs(float dt) {
    if (!bombs_.empty()) {
        for (Bomb& bomb : bombs_) bomb.held += dt;
        fuse_ -= dt;
        if (fuse_ <= 0) blow_up();
        return;
    }
    next_bomb_ -= dt;
    if (next_bomb_ > 0) return;

    const int alive = alive_count();
    const float crowd = std::clamp(static_cast<float>(alive - 2) / 4, 0.0f, 1.0f);
    fuse_length_ = fuse_ = rules::kFuseShort + (rules::kFuseLong - rules::kFuseShort) * crowd;
    for (int i = 0; i < (alive >= rules::kTwoBombs ? 2 : 1); ++i) {
        const auto id = somebody_without_bomb();
        if (!id) break;
        bombs_.push_back({*id, std::nullopt, 0});
        happenings_.push_back(BombGiven{*id});
    }
}

void Game::blow_up() {
    for (const Bomb& bomb : std::exchange(bombs_, {})) {
        Panda& panda = pandas_.at(bomb.holder);
        panda.alive = false;
        panda.rolling = false;
        panda.ghost_wait = 1.5f;
        happenings_.push_back(Blasted{bomb.holder, panda.at});
        for (const Vec& bamboo : arena_.bamboo_in(panda.at, rules::kBlast)) {
            cut_bamboo(bamboo);
            happenings_.push_back(BambooBlasted{bamboo});
        }
    }
    next_bomb_ = rules::kNextBomb;
}

void Game::try_pass(net::PlayerId from, net::PlayerId to) {
    if (holds_bomb(to)) return;
    for (Bomb& bomb : bombs_) {
        if (bomb.holder != from || bomb.held < rules::kNoPass) continue;
        if (bomb.from == to && bomb.held < rules::kNoTagBack) continue;
        bomb = {to, from, 0};
        happenings_.push_back(BombPassed{from, to, (pandas_.at(from).at + pandas_.at(to).at) * 0.5f});
        return;
    }
}

// ---- rolling ------------------------------------------------------------------------------

void Game::move(net::PlayerId id, Panda& panda, float dt) {
    panda.boost = std::max(0.0f, panda.boost - dt);
    if (!panda.rolling) return;
    if (panda.pace < 1) {
        panda.pace -= rules::kSlowing * dt;
        if (panda.pace <= 0) {
            panda.rolling = false;
            return;
        }
    }
    // In small steps, so it can't jump over anything
    float left = panda.pace * rules::kSpeed * (holds_bomb(id) ? rules::kHolderSpeed : 1) * (panda.boost > 0 ? rules::kBoostSpeed : 1) * dt;
    while (left > 0 && panda.rolling) {
        const float step = std::min(left, kPathStep);
        panda.at = panda.at + panda.way * step;
        left -= step;
        const float pace = panda.pace;
        hit_obstacles(panda);
        left *= panda.pace / pace;  // the rest of this frame is slower too
        for (const Vec& bamboo : arena_.bamboo_in(panda.at, rules::kRadius * 0.6f)) {  // yum
            cut_bamboo(bamboo);
            panda.boost = rules::kBoostSeconds;
            happenings_.push_back(BambooEaten{id, bamboo});
        }
    }
}

void Game::cut_bamboo(Vec at) {
    arena_.set(static_cast<int>(at.x), static_cast<int>(at.y), Tile::Grass);
    stumps_.push_back({at, rules::kRegrow});
}

void Game::grow_bamboo(float dt) {
    std::erase_if(stumps_, [&](Stump& stump) {
        stump.seconds -= dt;
        if (stump.seconds > 0) return false;
        for (const auto& [id, panda] : pandas_) {  // not under somebody
            if (panda.alive && length(panda.at - stump.at) < 1.5f) return false;
        }
        arena_.set(static_cast<int>(stump.at.x), static_cast<int>(stump.at.y), Tile::Bamboo);
        happenings_.push_back(BambooGrown{stump.at});
        return true;
    });
}

std::optional<Game::Hit> Game::bounce(const Arena& arena, Vec& at, Vec& way, float& pace) {
    auto contact = arena.touch(at, rules::kRadius);
    if (!contact) return std::nullopt;
    if (dot(way, contact->normal) < 0 && !arena.touch(at - way * kPathStep, rules::kRadius)) {
        // It's a little too far in already, and on something round that would change the angle.
        // Go back to where it first touched: halve the distance until it's close enough.
        float inside = 0, outside = kPathStep;
        for (int i = 0; i < 8; ++i) {
            const float half = (inside + outside) / 2;
            (arena.touch(at - way * half, rules::kRadius) ? inside : outside) = half;
        }
        contact = arena.touch(at - way * inside, rules::kRadius);
        at = at - way * outside;
    } else {
        at = at + contact->normal * contact->depth;
    }
    const Hit hit = {*contact, arena.at(contact->x, contact->y), std::max(0.0f, -dot(way, contact->normal))};
    if (hit.into <= 0) return hit;

    const Vec along = way + contact->normal * hit.into;  // without the part into the wall
    if (hit.tile == Tile::Mushroom) {
        way = normal(along + contact->normal * hit.into);  // mirrored, like light
        pace = std::min(pace, rules::kReboundMushroom);
    } else if (hit.into < rules::kScrape) {
        way = normal(along);
    } else {
        const Vec speed = along + contact->normal * (hit.into * rules::kWallBounce);
        pace *= length(speed);
        way = normal(speed);
    }
    return hit;
}

void Game::hit_obstacles(Panda& panda) {
    for (int i = 0; i < 4; ++i) {  // in a corner it touches more than one thing
        Vec still;  // pushed while it's at rest: no direction
        const auto hit = bounce(arena_, panda.at, panda.rolling ? panda.way : still, panda.pace);
        if (!hit) return;
        if (hit->into < 0.02f) continue;  // only sliding along
        const Vec edge = panda.at - hit->contact.normal * rules::kRadius;
        if (hit->tile == Tile::Mushroom) {
            happenings_.push_back(Boinged{edge, {static_cast<float>(hit->contact.x) + 0.5f, static_cast<float>(hit->contact.y) + 0.5f}});
        } else {
            happenings_.push_back(Bounced{edge, hit->tile == Tile::Wall, hit->into < rules::kScrape});
        }
    }
}

std::vector<Vec> Game::path(net::PlayerId id) const {
    const auto it = pandas_.find(id);
    if (it == pandas_.end() || !it->second.alive || length(it->second.aim) <= 0.1f) return {};
    std::vector<Vec> points;
    Vec at = it->second.at, way = normal(it->second.aim);
    const float speed = rules::kSpeed * (holds_bomb(id) ? rules::kHolderSpeed : 1);
    float pace = 1;
    while (points.size() < 400) {  // 40 tiles: longer than the map, so it always hits something
        at = at + way * kPathStep;
        if (pace < 1) {  // slower with every step: v * v goes down evenly with the distance
            const float squared = pace * pace - 2 * rules::kSlowing * kPathStep / speed;
            if (squared <= 0) break;
            pace = std::sqrt(squared);
        }
        bounce(arena_, at, way, pace);
        points.push_back(at);
    }
    return points;
}

void Game::bump_pandas() {
    for (auto a = pandas_.begin(); a != pandas_.end(); ++a) {
        for (auto b = std::next(a); b != pandas_.end(); ++b) {
            Panda &one = a->second, &two = b->second;
            if (!one.alive || !two.alive) continue;
            const Vec between = two.at - one.at;
            const float distance = length(between);
            if (distance >= 2 * rules::kRadius) continue;

            // Apart again
            const Vec away = distance > 0 ? between * (1 / distance) : Vec{1, 0};
            const Vec push = away * (rules::kRadius - distance / 2);
            const Vec speed_one = one.rolling ? one.way * one.pace : Vec{}, speed_two = two.rolling ? two.way * two.pace : Vec{};
            one.at = one.at - push;
            two.at = two.at + push;
            // Both bounce off, unless they were already moving apart
            if (dot(speed_one - speed_two, away) > 0.01f) {
                happenings_.push_back(Bumped{one.at + away * rules::kRadius});
                one.way = away * -1;
                two.way = away;
                one.rolling = two.rolling = true;
                one.pace = two.pace = rules::kReboundPanda;
            }
            hit_obstacles(one);
            hit_obstacles(two);

            const bool one_had_it = holds_bomb(a->first);
            try_pass(a->first, b->first);
            if (!one_had_it) try_pass(b->first, a->first);
        }
    }
}

// ---- ghosts --------------------------------------------------------------------------------

// Through rocks and bamboo: only the edge of the map stops them.
void Game::move_ghost(Panda& ghost, float dt) {
    if (!ghost.rolling) return;
    const Vec next = ghost.at + ghost.way * (rules::kSpeed * rules::kGhostSpeed * dt);
    constexpr float edge = 1 + rules::kRadius;
    ghost.at = {std::clamp(next.x, edge, Arena::kWidth - edge), std::clamp(next.y, edge, Arena::kHeight - edge)};
    if (ghost.at.x != next.x) ghost.way.x *= -1;  // bounces too
    if (ghost.at.y != next.y) ghost.way.y *= -1;
}

void Game::nudge_pandas(float dt) {
    for (auto& [ghost_id, ghost] : pandas_) {
        if (ghost.alive) continue;
        ghost.ghost_wait = std::max(0.0f, ghost.ghost_wait - dt);
        for (auto& [id, panda] : pandas_) {
            if (ghost.ghost_wait > 0 || !panda.alive || !panda.rolling) continue;
            const Vec from_ghost = panda.at - ghost.at;
            if (length(from_ghost) >= 2 * rules::kRadius) continue;
            // A little to the left or the right: away from the ghost
            const float side = panda.way.x * from_ghost.y - panda.way.y * from_ghost.x;
            const float turn = side >= 0 ? rules::kGhostTurn : -rules::kGhostTurn;
            const float c = std::cos(turn), s = std::sin(turn);
            panda.way = {panda.way.x * c - panda.way.y * s, panda.way.x * s + panda.way.y * c};
            ghost.ghost_wait = rules::kGhostWait;
            happenings_.push_back(Nudged{ghost_id, id, panda.at});
        }
    }
}

}  // namespace bamboom
