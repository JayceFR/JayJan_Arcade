// Checks for the lobby, the wins and the voting. No window, no phones. Run:
//   ./build/debug/games/arcade/arcade_tests

#include <iostream>
#include <string>

#include "party.hpp"
#include "qr.hpp"

using arcade::Party;
using arcade::Phase;

namespace {

bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

void wait(Party& party, float seconds) {
    for (float t = 0; t < seconds; t += 1.0f / 60) party.update(1.0f / 60);
}

Party party_of(net::PlayerId count, unsigned seed = 1) {
    Party party(2, seed);
    for (net::PlayerId id = 1; id <= count; ++id) party.add(id);
    return party;
}

void lobby() {
    std::cout << "Lobby\n";
    Party p = party_of(8);
    check(!p.add(9), "a ninth player doesn't fit");
    p.start(2);
    check(p.phase() == Phase::Lobby && p.host() == net::PlayerId{1}, "only the host can start");
    p.remove(1);
    p.start(2);
    check(p.phase() == Phase::Voting, "when the host leaves the next one takes over");

    Party keyboard = party_of(0);
    keyboard.add(kKeyboard);
    check(keyboard.host() == kKeyboard, "the keyboard player can be host alone");
    keyboard.add(1);
    check(keyboard.host() == net::PlayerId{1}, "but a phone goes first");
}

void voting() {
    std::cout << "\nVoting\n";
    Party p = party_of(3);
    p.vote(1, 1);
    check(!p.members().at(1).vote, "no voting in the lobby");
    p.start(1);
    p.vote(1, 0);
    p.vote(2, 0);
    p.vote(2, 1);
    p.vote(2, 7);
    p.vote(9, 1);
    check(p.votes_for(0) == 1 && p.votes_for(1) == 1, "votes can be changed, nonsense is ignored");
    wait(p, Party::kAllVotedSeconds + 1);
    check(p.phase() == Phase::Voting, "it waits for the last one");
    p.vote(3, 1);
    wait(p, Party::kAllVotedSeconds + 0.1f);
    check(p.phase() == Phase::Chosen && p.chosen() == 1 && !p.tied(), "everyone voted: it ends early, most votes wins");
    p.vote(3, 0);
    check(p.votes_for(0) == 1, "too late to change");
    wait(p, Party::kChosenSeconds + 0.1f);
    check(p.phase() == Phase::Playing && p.seats().size() == 3, "then the game starts");

    bool seen[2] = {}, all_tied = true, timed_out = true;
    for (unsigned seed = 0; seed < 20; ++seed) {
        Party silent = party_of(2, seed);
        silent.start(1);
        wait(silent, Party::kVoteSeconds + 0.1f);
        timed_out = timed_out && silent.phase() == Phase::Chosen;
        all_tied = all_tied && silent.tied();
        seen[silent.chosen()] = true;
    }
    check(timed_out && all_tied && seen[0] && seen[1], "nobody votes: the timer ends it and luck picks any game");
}

void play(Party& p, std::optional<net::PlayerId> winner) {
    p.start(1);
    wait(p, Party::kVoteSeconds + Party::kChosenSeconds + 0.2f);
    p.finish(winner);
}

void wins() {
    std::cout << "\nWins\n";
    Party p = party_of(2);
    play(p, 2);
    play(p, 2);
    play(p, 1);
    play(p, std::nullopt);
    check(p.phase() == Phase::Lobby && p.members().at(1).wins == 1 && p.members().at(2).wins == 2,
          "wins add up over the rounds");
    p.finish(1);
    check(p.members().at(1).wins == 1, "no wins outside a game");
    play(p, 9);
    check(p.members().size() == 2, "a winner who already left is ignored");

    Party solo = party_of(1);
    play(solo, 1);
    check(solo.members().at(1).wins == 0, "playing alone doesn't count");
    solo.start(1);
    solo.remove(1);
    check(solo.phase() == Phase::Lobby, "everybody left: back to the lobby");
}

// The code for one address, as made by another program (the Python library "qrcode").
void qr_code() {
    std::cout << "QR code\n";
    const char* expected[] = {
        "#######.#.#.#..##...#.#######",
        "#.....#...##.##.#.....#.....#",
        "#.###.#.##.#..#######.#.###.#",
        "#.###.#..##...#..#..#.#.###.#",
        "#.###.#..#######.#..#.#.###.#",
        "#.....#.#..##..#......#.....#",
        "#######.#.#.#.#.#.#.#.#######",
        ".........#.##.###............",
        "#.#...##.#..###..##....#..#.#",
        "...##....###.##..#.#.##....##",
        "...#.##.#####..#...##.#.###.#",
        "#....#..#...##...#.#..#......",
        ".##.#####..#.#.###...##.....#",
        "##...#.#.##.#...#..#.##...###",
        ".#....#.....###.####.#.#.#..#",
        "###.......#.#.###.##...##....",
        "####..#####.###..###.###.#..#",
        ".#.##..#..##.##..###..#..####",
        "###.#.#.....#..#...##..#....#",
        "....#..#...###...#.#..#......",
        "#####.#.####.#.###.#######.#.",
        "........##..#...#..##...###.#",
        "#######.##.####.###.#.#.#...#",
        "#.....#....##.###.#.#...#....",
        "#.###.#..######..########..#.",
        "#.###.#...##..#..##.#..##..#.",
        "#.###.#.###.#..#.......##.###",
        "#.....#...#.##...#..#..#.....",
        "#######.##########.##.##....#",
    };
    const arcade::qr::Code code = arcade::qr::encode("http://192.168.1.23:8080", 1);
    bool same = code.size == 29;
    for (int y = 0; same && y < code.size; ++y) {
        for (int x = 0; x < code.size; ++x) same = same && code.dark(x, y) == (expected[y][x] == '#');
    }
    check(same, "every square is where a real QR code has it");
    check(arcade::qr::encode("http://192.168.1.23:8080").mask == 1, "and it picks the same pattern each time");
    check(!arcade::qr::encode(std::string(42, 'x')).empty(), "42 characters fit");
    check(arcade::qr::encode(std::string(43, 'x')).empty(), "43 don't: no code, only the address");
}

}  // namespace

int main() {
    lobby();
    voting();
    wins();
    qr_code();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
