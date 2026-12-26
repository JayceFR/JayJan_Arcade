// The music, written as text. One bar is 16 steps:
//
//   C4, F#5, Bb3   start this note (4 = the octave, A4 = 440 Hz)
//   .              nothing new: the note goes on
//   -              silence
//   K S H          drums: kick, snare, hi-hat

#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>

#include "audio/synth.hpp"

namespace audio {
namespace {

struct SongText {
    float bpm;
    bool loop;
    std::string lead, chords, bass, drums;
};

std::string times(int count, const std::string& bar) {
    std::string all;
    for (int i = 0; i < count; ++i) all += bar + " ";
    return all;
}

SongText lobby() {
    const std::string bass = "A2 . A2 . . . A2 . E2 . . . G2 . A2 . "
                             "F2 . F2 . . . F2 . C3 . . . E2 . F2 . "
                             "C3 . C3 . . . C3 . G2 . . . E2 . C3 . "
                             "G2 . G2 . . . G2 . D3 . . . F2 . G2 . ";
    const std::string chords = times(2, "A3 E4 A4 E4 C5 E4 A4 E4") + times(2, "F3 C4 F4 C4 A4 C4 F4 C4") +
                               times(2, "C4 E4 G4 E4 C5 E4 G4 E4") + times(2, "B3 D4 G4 D4 B4 D4 G4 D4");
    return {116, true,
            "A4 . . C5 . . E5 . D5 . C5 . A4 . . . "
            "F4 . . A4 . . C5 . A4 . G4 . F4 . . . "
            "G4 . . C5 . . E5 . G5 . E5 . C5 . . . "
            "D5 . . B4 . . G4 . A4 . B4 . D5 . . . "
            "E5 . . E5 . . A5 . G5 . E5 . C5 . . . "
            "F5 . . E5 . . C5 . A4 . C5 . F5 . . . "
            "E5 . D5 . C5 . G4 . . . C5 . E5 . . . "
            "D5 . . . B4 . . . G4 . A4 . B4 . - . ",
            times(2, chords), times(2, bass), times(8, "K . H . S . H . K K H . S . H H")};
}

SongText voting() {
    return {132, true,
            "D5 . A4 . D5 . E5 . F5 . E5 . D5 . A4 . "
            "D5 . Bb4 . D5 . E5 . F5 . D5 . Bb4 . F4 . "
            "E5 . C5 . E5 . F5 . G5 . F5 . E5 . C5 . "
            "E5 . C#5 . A4 . C#5 . E5 . G5 . A5 . - . ",
            times(2, "- . D4 . - . F4 .") + times(2, "- . D4 . - . F4 .") + times(2, "- . C4 . - . E4 .") +
                times(2, "- . C#4 . - . E4 ."),
            times(4, "D2 . D3 .") + times(4, "Bb2 . Bb3 .") + times(4, "C2 . C3 .") + times(4, "A2 . A3 ."),
            times(4, "K . H H . . H . S . H H . . H .")};
}

// Tiptoeing. It stops dead on red.
SongText red_light() {
    const std::string em = "E3 - . . B2 - . . E3 - . . G2 - B2 - ";
    const std::string b7 = "B2 - . . F#2 - . . B2 - . . D#3 - F#3 - ";
    auto stabs = [](const std::string& note) { return times(4, "- . " + note + " -"); };
    return {124, true,
            "E4 - G4 - B4 - . . A#4 - B4 - . . . . "
            "E4 - G4 - B4 - . . E5 . . . D5 . B4 . "
            "A4 - C5 - E5 - . . D#5 - E5 - . . . . "
            "G4 - B4 - E5 . . . D5 . B4 . G4 . . . "
            "C5 - . . E5 - . . G5 . F#5 . E5 . C5 . "
            "B4 - . . D#5 - . . F#5 . E5 . D#5 . B4 . "
            "E5 - B4 - G4 - B4 - E5 - F#5 - G5 . . . "
            "F#5 . . . D#5 . . . B4 . . . - . . . ",
            stabs("G4") + stabs("G4") + stabs("C4") + stabs("G4") + stabs("G4") + stabs("A4") + stabs("G4") + stabs("A4"),
            em + em + "A2 - . . E3 - . . A2 - . . C3 - E3 - " + em + "C3 - . . G2 - . . C3 - . . E3 - G3 - " + b7 + em + b7,
            times(8, "K . H . S . H . K . H . S . H H")};
}

// A chase. It gets faster while the lava rises.
SongText crater() {
    auto gallop = [](const std::string& n) { return times(4, n + " . " + n + " " + n); };
    return {148, true,
            "E5 . . . B4 . E5 . G5 . F#5 . E5 . B4 . "
            "D5 . . . B4 . D5 . G5 . . . F#5 . D5 . "
            "F#5 . . . D5 . A4 . F#5 . E5 . D5 . A4 . "
            "C5 . . . A4 . C5 . E5 . D5 . C5 . A4 . "
            "E5 . E5 . G5 . E5 . B5 . . . A5 . G5 . "
            "G5 . G5 . E5 . C5 . G5 . . . F#5 . E5 . "
            "F#5 . F#5 . A5 . F#5 . D5 . E5 . F#5 . A5 . "
            "B5 . . . A5 . . . F#5 . . . D#5 . . . ",
            times(4, "E4 B3 G4 B3") + times(4, "D4 B3 G4 B3") + times(4, "D4 A3 F#4 A3") + times(4, "E4 A3 C4 A3") +
                times(4, "E4 B3 G4 B3") + times(4, "E4 C4 G4 C4") + times(4, "D4 A3 F#4 A3") + times(4, "D#4 B3 F#4 B3"),
            gallop("E2") + gallop("G2") + gallop("D2") + gallop("A2") + gallop("E2") + gallop("C3") + gallop("D3") + gallop("B2"),
            times(8, "K . H . S . H K K . H . S . H S")};
}

// Played once: exactly as long as the winner screen.
SongText winner() {
    return {160, false,
            "G4 . C5 . E5 . G5 . . . E5 . G5 . . . "
            "A5 . . . G5 . E5 . C5 . . . . . . . "
            "F5 . A5 . C6 . A5 . G5 . E5 . G5 . . . "
            "C6 . . . . . . . . . . . - . . . ",
            times(4, "C4 E4 G4 E4") + times(4, "C4 E4 G4 E4") + times(2, "C4 F4 A4 F4") + times(2, "B3 D4 G4 D4") +
                "C4 E4 G4 C5 E5 G5 C5 E5 G5 . . . - . . . ",
            "C3 . . . G2 . . . C3 . . . G2 . . . C3 . . . G2 . . . C3 . . . E3 . . . "
            "F2 . . . C3 . . . G2 . . . B2 . . . C3 . . . . . . . . . . . - . . . ",
            times(3, "K . H . S . H . K . H . S . S S") + "K . . . K . . . K . . . . . . . "};
}

float to_hz(const std::string& name) {
    constexpr int half_steps[] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G, counted from C
    std::size_t at = 0;
    if (name.empty() || name[0] < 'A' || name[0] > 'G') throw std::invalid_argument("bad note in song: " + name);
    int note = half_steps[name[at++] - 'A'];
    if (at < name.size() && name[at] == '#') ++note, ++at;
    else if (at < name.size() && name[at] == 'b') --note, ++at;
    if (at + 1 != name.size() || name[at] < '0' || name[at] > '8') throw std::invalid_argument("bad note in song: " + name);
    const int octave = name[at] - '0';
    // Every half step is the 12th root of 2 higher; 12 of them double the frequency
    return 440 * std::pow(2.0f, static_cast<float>(note - 9 + (octave - 4) * 12) / 12);
}

std::vector<Pattern::Step> read_track(const std::string& text, bool drums) {
    using Step = Pattern::Step;
    std::vector<Step> steps;
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        Step step;
        if (word == "-") {
            step.type = Step::Type::Stop;
        } else if (word != ".") {
            step.type = Step::Type::Start;
            if (drums) step.drum = word[0];
            else step.hz = to_hz(word);
        }
        steps.push_back(step);
    }
    // A note lasts until something else happens
    for (std::size_t i = 0; i < steps.size(); ++i) {
        std::size_t end = i + 1;
        while (end < steps.size() && steps[end].type == Step::Type::Keep) ++end;
        steps[i].steps = static_cast<int>(end - i);
    }
    return steps;
}

Pattern read_song(const SongText& text) {
    Pattern song;
    song.bpm = text.bpm;
    song.loop = text.loop;
    song.tracks = {read_track(text.lead, false), read_track(text.chords, false), read_track(text.bass, false),
                   read_track(text.drums, true)};
    for (const auto& track : song.tracks) {
        if (track.size() != song.tracks[0].size()) throw std::invalid_argument("a song has tracks of different lengths");
    }
    return song;
}

}  // namespace

std::array<Pattern, static_cast<std::size_t>(Song::Count)> load_songs() {
    // In the order of enum Song. The first one is None: no tracks.
    return {Pattern{}, read_song(lobby()), read_song(voting()), read_song(red_light()), read_song(crater()), read_song(winner())};
}

}  // namespace audio
