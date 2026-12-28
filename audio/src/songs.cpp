// The music, written as text. A song is made of sections, a section of bars, and a bar
// is 16 steps.
//
//   chords  one name per bar (or two): Am, Fmaj7, G, E7 ... Everything except the
//           melody follows these, so a new song only needs chords and a tune.
//   lead    the melody:  C4, F#5, Bb3 = start this note (4 = the octave, A4 = 440 Hz)
//                        .  = the note goes on      -  = silence
//
// The others are patterns of one character per step, repeated until the section is over:
//   bass    1 = the chord's lowest note, 3 5 7 = that step of the chord, 8 = an octave up
//   arp     1 2 3 4 5 6 = the notes of the chord from low to high, one at a time
//   stabs   x = all notes of the chord together
//   kick, snare, hat   x = hit, o = soft snare or open hi-hat
//   fill    replaces the snare in the last bar

#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>

#include "audio/synth.hpp"

namespace audio {
namespace {

struct Section {
    std::string chords;
    int bars = 0;
    std::string lead = "";
    bool harmony = false;  // a second voice sings along below the lead
    std::string bass = "", arp = "", stabs = "", kick = "", snare = "", hat = "", fill = "";
    float bright_from = 0.8f, bright_to = 0.8f;  // the filter opens or closes over the section
};

// ---- reading notes and chords ------------------------------------------------------
// Notes are counted in half steps, the way MIDI does it: 69 = A4 = 440 Hz, 12 = one octave.

float to_hz(int note) { return 440 * std::pow(2.0f, static_cast<float>(note - 69) / 12); }

// Reads "F#" or "Bb" from the front of `text` and removes it. 0 = C ... 11 = B.
int read_letter(std::string& text) {
    constexpr int half_steps[] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G
    if (text.empty() || text[0] < 'A' || text[0] > 'G') throw std::invalid_argument("bad note in song: " + text);
    int note = half_steps[text[0] - 'A'];
    text.erase(0, 1);
    if (!text.empty() && (text[0] == '#' || text[0] == 'b')) {
        note += text[0] == '#' ? 1 : -1;
        text.erase(0, 1);
    }
    return (note + 12) % 12;
}

int read_note(std::string text) {
    const int letter = read_letter(text);
    if (text.size() != 1 || text[0] < '1' || text[0] > '7') throw std::invalid_argument("bad octave in song: " + text);
    return letter + (text[0] - '0' + 1) * 12;
}

struct Chord {
    int root;                // 0 to 11
    std::vector<int> tones;  // half steps above the root
};

Chord read_chord(std::string text) {
    const int root = read_letter(text);
    if (text == "") return {root, {0, 4, 7}};
    if (text == "m") return {root, {0, 3, 7}};
    if (text == "7") return {root, {0, 4, 7, 10}};
    if (text == "m7") return {root, {0, 3, 7, 10}};
    if (text == "maj7") return {root, {0, 4, 7, 11}};
    if (text == "m6") return {root, {0, 3, 7, 9}};
    throw std::invalid_argument("unknown kind of chord in song: " + text);
}

std::vector<std::string> split(const std::string& text) {
    std::istringstream stream(text);
    std::vector<std::string> words;
    for (std::string word; stream >> word;) words.push_back(word);
    return words;
}

// The lead's note, or the closest note of the chord clearly below it
int below(int note, const Chord& chord) {
    for (int lower = note - 3; lower > note - 12; --lower) {
        for (const int tone : chord.tones) {
            if ((lower - chord.root - tone) % 12 == 0) return lower;
        }
    }
    return note - 12;
}

// ---- turning sections into steps ------------------------------------------------------

void add_section(Pattern& song, const Section& section) {
    const std::size_t count = static_cast<std::size_t>(section.bars) * 16, first = song.steps.size();
    song.steps.resize(first + count);
    auto at = [&](std::size_t i) -> Pattern::Step& { return song.steps[first + i]; };

    const std::vector<std::string> chord_names = split(section.chords);
    if (chord_names.empty() || count % chord_names.size() != 0) throw std::invalid_argument("chords don't fit: " + section.chords);
    std::vector<Chord> chords;
    for (const std::string& name : chord_names) chords.push_back(read_chord(name));
    const std::size_t chord_steps = count / chords.size();
    auto chord_at = [&](std::size_t i) -> const Chord& { return chords[i / chord_steps]; };

    // How long something started at i lasts: until `next(j)` says that something else happens
    auto length = [&](std::size_t i, auto next) {
        std::size_t end = i + 1;
        while (end < count && !next(end)) ++end;
        return static_cast<int>(end - i);
    };
    auto symbol = [](const std::string& pattern, std::size_t i) { return pattern.empty() ? '.' : pattern[i % pattern.size()]; };
    for (const std::string* pattern : {&section.bass, &section.arp, &section.stabs, &section.kick, &section.snare, &section.hat, &section.fill}) {
        if (pattern->size() % 16 != 0) throw std::invalid_argument("a pattern isn't a whole number of bars: " + *pattern);
    }

    const std::vector<std::string> lead = split(section.lead);
    if (!lead.empty() && lead.size() != count) throw std::invalid_argument("the melody has " + std::to_string(lead.size()) + " steps instead of " + std::to_string(count) + ": " + section.lead);
    for (std::size_t i = 0; i < lead.size(); ++i) {
        if (lead[i] == "." || lead[i] == "-") continue;
        const int note = read_note(lead[i]);
        const int steps = length(i, [&](std::size_t j) { return lead[j] != "."; });
        at(i).lead = {to_hz(note), steps};
        if (section.harmony) at(i).harmony = {to_hz(below(note, chord_at(i))), steps};
    }

    for (std::size_t i = 0; i < count; ++i) {
        Pattern::Step& step = at(i);
        const Chord& chord = chord_at(i);
        if (const char c = symbol(section.bass, i); c != '.' && c != '-') {
            const int root = chord.root >= 4 ? 36 + chord.root : 48 + chord.root;  // from E2 up to D#3
            int up = 0;
            if (c == '3') up = chord.tones[1];
            if (c == '5') up = 7;
            if (c == '7') up = 10;
            if (c == '8') up = 12;
            step.bass = {to_hz(root + up), length(i, [&](std::size_t j) { return symbol(section.bass, j) != '.'; })};
        }
        if (const char c = symbol(section.arp, i); c >= '1' && c <= '9') {
            const auto n = static_cast<std::size_t>(c - '1');
            const int octave = static_cast<int>(n / chord.tones.size());
            step.arp = {to_hz(60 + chord.root + chord.tones[n % chord.tones.size()] + 12 * octave), 1};
        }
        if (symbol(section.stabs, i) == 'x') {
            const int steps = length(i, [&](std::size_t j) { return symbol(section.stabs, j) != '.' || j % chord_steps == 0; });
            for (std::size_t n = 0; n < 3; ++n) {
                // With four notes the lowest is left out: the bass plays that one already.
                // All between G3 and F#4, so that chords flow into each other.
                int note = 60 + chord.root + chord.tones[n + chord.tones.size() - 3];
                while (note > 66) note -= 12;
                step.chord[n] = {to_hz(note), steps};
            }
        }
        const bool last_bar = i >= count - 16;
        step.kick = symbol(section.kick, i);
        step.snare = last_bar && !section.fill.empty() ? symbol(section.fill, i) : symbol(section.snare, i);
        step.hat = symbol(section.hat, i);
        step.bright = section.bright_from + (section.bright_to - section.bright_from) * static_cast<float>(i) / static_cast<float>(count);
    }
}

// ---- the songs ---------------------------------------------------------------------------

// A sunny disco groove.
Pattern lobby() {
    Pattern song{.bpm = 118, .loop = true, .swing = 0.14f, .swing_unit = 1, .steps = {}};
    const std::string bass = "1..1..8.1..1.58.", stabs = "x..x..x.-.x..x.-";
    const std::string kick = "x...x...x...x...", clap = "....x.......x...", hat = "x.oxx.oxx.oxx.ox";
    const std::string hook = "A4 . . C5 . . E5 . . C5 . . D5 . C5 . "
                             "B4 . . D5 . . G5 . . D5 . . E5 . D5 . "
                             "G5 . . E5 . . B4 . - . B4 . D5 . E5 . "
                             "E5 . . . C5 . A4 . . . - . E5 . G5 . "
                             "A5 . . G5 . . E5 . . C5 . . D5 . E5 . "
                             "D5 . . B4 . . G4 . - . G4 . A4 . B4 . "
                             "E5 . . D5 . . B4 . . G4 . . B4 . D5 . "
                             "C5 . . B4 . . A4 . . . . . - . . . ";
    const std::string lift = "F5 . F5 . - . F5 . E5 . D5 . . . A4 . "
                             "G5 . G5 . - . G5 . F5 . E5 . . . B4 . "
                             "A5 . A5 . - . A5 . G5 . F5 . . . C5 . "
                             "B5 . . A5 . . G5 . . D5 . . G5 . B5 . "
                             "A5 . . . F5 . D5 . - . F5 . A5 . F5 . "
                             "G5 . . . E5 . B4 . - . E5 . G5 . E5 . "
                             "F5 . . E5 . . F5 . . G5 . . A5 . . . "
                             "G#5 . . . B5 . . . G#5 . E5 . - . . . ";
    const std::string circle = "Fmaj7 G Em7 Am7 ";

    add_section(song, {.chords = circle, .bars = 4, .bass = bass, .arp = "1.3.2.4.3.5.4.3.", .stabs = stabs, .kick = kick,
                       .hat = hat, .fill = "....x.......x.xx", .bright_from = 0.35f, .bright_to = 0.8f});
    add_section(song, {.chords = circle + circle, .bars = 8, .lead = hook, .bass = bass, .stabs = stabs, .kick = kick,
                       .snare = clap, .hat = hat, .fill = "....x..x..x.xxxx"});
    add_section(song, {.chords = "Dm7 Em7 Fmaj7 G Dm7 Em7 Fmaj7 E7", .bars = 8, .lead = lift, .harmony = true,
                       .bass = "1.1.8.1.1.1.8.5.", .arp = "1234543212345432", .stabs = "x.....x.....x...", .kick = kick,
                       .snare = clap, .hat = "xxoxxxoxxxoxxxox", .fill = "x..x..x.x.x.xxxx", .bright_from = 0.6f, .bright_to = 1});
    // The band drops out, then everything builds up again
    add_section(song, {.chords = circle, .bars = 4, .bass = "1...............", .arp = "1234543212345432",
                       .stabs = "x...............", .snare = "................", .hat = "....x.......x...",
                       .fill = "o.o.o.o.oooxxxxx", .bright_from = 0.2f, .bright_to = 1});
    add_section(song, {.chords = circle + circle, .bars = 8, .lead = hook, .harmony = true, .bass = bass,
                       .arp = "4.5.6.5.4.5.6.5.", .stabs = stabs, .kick = kick, .snare = clap, .hat = "xxoxxxoxxxoxxxox",
                       .fill = "....x..x..xxxxxx", .bright_from = 0.85f, .bright_to = 1});
    return song;
}

// A quiz show clock that gets more nervous. 8 bars at 128 are exactly the 15 seconds of
// the vote: the drum roll ends when the time is up.
Pattern voting() {
    Pattern song{.bpm = 128, .loop = true, .swing = 0, .swing_unit = 1, .steps = {}};
    add_section(song, {.chords = "Dm Dm", .bars = 2,
                       .lead = "D5 . - . A4 . - . D5 . - . E5 . F5 . "
                               "E5 . - . D5 . - . A4 . - . . . . . ",
                       .bass = "1.-.....1.-.....", .arp = "1.2.3.2.1.2.3.2.", .hat = "x...x...x...x...",
                       .bright_from = 0.3f, .bright_to = 0.45f});
    add_section(song, {.chords = "Bb C", .bars = 2,
                       .lead = "F5 . - . D5 . - . F5 . - . G5 . A5 . "
                               "G5 . - . E5 . - . C5 . - . D5 . E5 . ",
                       .bass = "1.-.1.-.1.-.1.5.", .arp = "1232123212321232", .kick = "x...x...x...x...",
                       .hat = "x.x.x.x.x.x.x.x.", .bright_from = 0.45f, .bright_to = 0.6f});
    add_section(song, {.chords = "Gm Dm", .bars = 2,
                       .lead = "Bb5 . . A5 . . G5 . . F5 . . G5 . D5 . "
                               "A5 . . G5 . . F5 . . E5 . . F5 . D5 . ",
                       .harmony = true, .bass = "1.8.1.8.1.8.1.8.", .arp = "1234321234321234", .stabs = "x..x..x.....x...",
                       .kick = "x...x...x...x...", .snare = "....x.......x...", .hat = "x.xxx.xxx.xxx.xx",
                       .bright_from = 0.6f, .bright_to = 0.8f});
    add_section(song, {.chords = "A A7", .bars = 2,
                       .lead = "C#5 . E5 . A5 . E5 . C#5 . E5 . G5 . E5 . "
                               "A5 . A5 . A5 . A5 . A5 A5 A5 A5 A5 A5 A5 A5 ",
                       .harmony = true, .bass = "1.1.1.1.1.1.1.1.1111111111111111", .arp = "1234567654321234",
                       .stabs = "x...x...x...x...x.x.x.x.x.x.x.x.", .kick = "x...x...x...x...x.x.x.x.x.x.x.x.",
                       .snare = "o...o...o.o.o.o.", .hat = "xxxxxxxxxxxxxxxx", .fill = "o.o.o.o.xxxxxxxx",
                       .bright_from = 0.8f, .bright_to = 1});
    return song;
}

// Tiptoeing past a sleeping guard, in swing. It stops dead on red.
Pattern red_light() {
    Pattern song{.bpm = 126, .loop = true, .swing = 0.3f, .swing_unit = 2, .steps = {}};
    const std::string snaps = "....o.......x...", brushes = "x...x.x.x...x.x.";
    add_section(song, {.chords = "Em7 Em7 Am6 Em7 C B7 Em7 B7", .bars = 8,
                       .lead = "E4 - G4 - B4 - . . A#4 - B4 - . . . . "
                               "E4 - G4 - B4 - . . E5 . . . D5 . B4 . "
                               "A4 - C5 - E5 - . . D#5 - E5 - . . . . "
                               "G4 - B4 - E5 . . . D5 . B4 . G4 . . . "
                               "C5 - . . E5 - . . G5 . F#5 . E5 . C5 . "
                               "B4 - . . D#5 - . . F#5 . E5 . D#5 . B4 . "
                               "E5 - B4 - G4 - B4 - E5 - F#5 - G5 . . . "
                               "F#5 . . . D#5 . . . B4 . . . - . . . ",
                       .bass = "1.-.5.-.8.-.5.-.", .stabs = "......x-......x-", .kick = "x.......x.......",
                       .snare = snaps, .hat = brushes, .fill = "....x...x.x.x.x.", .bright_from = 0.6f, .bright_to = 0.7f});
    add_section(song, {.chords = "Am6 Em7 B7 Em7 Am6 Em7 C B7", .bars = 8,
                       .lead = "C5 . E5 . A5 . . . G#5 . A5 . - . E5 . "
                               "B4 . E5 . G5 . . . F#5 . G5 . - . E5 . "
                               "D#5 . F#5 . A5 . . . G5 . F#5 . D#5 . B4 . "
                               "E5 . - . B4 . - . E4 . - . - . . . "
                               "A5 . . . E5 . C5 . A4 . C5 . E5 . A5 . "
                               "G5 . . . E5 . B4 . G4 . B4 . E5 . G5 . "
                               "E5 . G5 . C6 . B5 . - . G5 . E5 . C5 . "
                               "B4 . D#5 . F#5 . A5 . B5 . . . - . . . ",
                       .harmony = true, .bass = "1.-.3.-.5.-.8.-.", .arp = "....3.4.....4.3.", .stabs = "..x-......x-..x-",
                       .kick = "x.....x.x.......", .snare = snaps, .hat = "x.x.x.x.x.x.x.x.", .fill = "x...x...x.x.xxxx",
                       .bright_from = 0.7f, .bright_to = 0.9f});
    return song;
}

// A chase with a galloping bass. It gets faster while the lava rises.
Pattern crater() {
    Pattern song{.bpm = 150, .loop = true, .swing = 0, .swing_unit = 1, .steps = {}};
    const std::string gallop = "1.111.111.111.58", kick = "x.x...x.x.x...x.", snare = "....x.......x...";
    const std::string riff = "E5 . E5 . G5 . E5 . B5 . . A5 . . G5 . "
                             "E5 . E5 . G5 . E5 . D5 . . E5 . . B4 . "
                             "C5 . C5 . E5 . C5 . G5 . . F#5 . . E5 . "
                             "F#5 . . . A5 . . . D6 . . C6 . . A5 . "
                             "E5 . E5 . G5 . E5 . B5 . . A5 . . G5 . "
                             "E5 . E5 . G5 . A5 . B5 . . D6 . . B5 . "
                             "C6 . . B5 . . G5 . E5 . G5 . C6 . . . "
                             "B5 . . . F#5 . . . D#5 . F#5 . B5 . . . ";
    const std::string riff_chords = "Em Em C D Em Em C B";

    add_section(song, {.chords = riff_chords, .bars = 8, .lead = riff, .bass = gallop, .stabs = "x.......x.....x.",
                       .kick = kick, .snare = snare, .hat = "x.x.x.x.x.x.x.x.", .fill = "x..x..x.x.x.xxxx",
                       .bright_from = 0.6f, .bright_to = 0.8f});
    // Long heroic notes over a wide beat
    add_section(song, {.chords = "Am Em C D Am Em C B7", .bars = 8,
                       .lead = "C6 . . . . . B5 . A5 . . . E5 . . . "
                               "B5 . . . . . A5 . G5 . . . B4 . . . "
                               "G5 . . . . . A5 . G5 . E5 . C5 . E5 . "
                               "F#5 . . . . . G5 . A5 . . . D5 . . . "
                               "E5 . A5 . C6 . . . B5 . A5 . E5 . A5 . "
                               "G5 . B5 . E6 . . . D6 . B5 . G5 . B5 . "
                               "C6 . . . . . D6 . E6 . . . C6 . . . "
                               "D#6 . . . . . . . B5 . A5 . F#5 . D#5 . ",
                       .harmony = true, .bass = "1..1..1.1..1..5.", .arp = "1232123212321232", .stabs = "x...............",
                       .kick = "x.....x...x.....", .snare = "........x.......", .hat = "x.x.x.o.x.x.x.o.",
                       .fill = "o.o.o.o.xxxxxxxx", .bright_from = 0.7f, .bright_to = 1});
    // Fingers on fire
    add_section(song, {.chords = "Em D C B Em D C B", .bars = 8,
                       .lead = "E5 G5 B5 G5 E5 G5 B5 G5 E6 B5 G5 B5 E6 B5 G5 B5 "
                               "D5 F#5 A5 F#5 D5 F#5 A5 F#5 D6 A5 F#5 A5 D6 A5 F#5 A5 "
                               "C5 E5 G5 E5 C5 E5 G5 E5 C6 G5 E5 G5 C6 G5 E5 G5 "
                               "B4 D#5 F#5 D#5 B4 D#5 F#5 D#5 B5 F#5 D#5 F#5 B5 A5 F#5 D#5 "
                               "E5 . . B5 . . E6 . . B5 . . G5 . B5 . "
                               "D5 . . A5 . . D6 . . A5 . . F#5 . A5 . "
                               "C5 . . G5 . . C6 . . G5 . . E5 . G5 . "
                               "D#5 . F#5 . B5 . F#5 . D#6 . . . B5 . . . ",
                       .bass = "1.1.1.1.1.1.8.8.", .stabs = "x..x..x.x..x..x.", .kick = "x...x...x...x...",
                       .snare = snare, .hat = "..o...o...o...o.", .fill = "x.x.x.x.xxxxxxxx", .bright_from = 0.75f, .bright_to = 1});
    add_section(song, {.chords = riff_chords, .bars = 8, .lead = riff, .harmony = true, .bass = gallop,
                       .arp = "4.5.6.5.4.5.6.5.", .stabs = "x..x..x.x..x..x.", .kick = kick, .snare = snare,
                       .hat = "xxoxxxoxxxoxxxox", .fill = "x..x..x.xxxxxxxx", .bright_from = 0.9f, .bright_to = 1});
    return song;
}

// Rolling downhill: a bouncy oompah that trips over its own feet. It gets faster while the
// fuse burns.
Pattern bamboom() {
    Pattern song{.bpm = 138, .loop = true, .swing = 0.16f, .swing_unit = 2, .steps = {}};
    const std::string oompah = "1...5...1...5...", offbeat = "..x-..x-..x-..x-";
    const std::string kick = "x.......x.......", snare = "....x.......x...", hat = "x.x.x.x.x.x.x.x.";
    const std::string tune = "G4 . B4 . D5 . B4 . G5 . . . D5 . B4 . "
                             "C5 . E5 . G5 . E5 . C6 . . . G5 . E5 . "
                             "D5 . D#5 . E5 . D5 . B4 . D5 . G5 . . . "
                             "A5 . F#5 . D5 . F#5 . A5 . - . D5 . - . "
                             "G4 . B4 . D5 . B4 . G5 . . . B5 . G5 . "
                             "E5 . G5 . C6 . G5 . E6 . . . C6 . G5 . "
                             "D6 . B5 . G5 . B5 . A5 . F#5 . D5 . F#5 . "
                             "G5 . - . D5 . - . G5 . . . - . . . ";
    const std::string tune_chords = "G G C C G G D7 D7 G G C C G D7 G G";

    add_section(song, {.chords = tune_chords, .bars = 8, .lead = tune, .bass = oompah, .stabs = offbeat, .kick = kick,
                       .snare = snare, .hat = hat, .fill = "x...x...x.x.xxxx", .bright_from = 0.6f, .bright_to = 0.8f});
    // Something is sneaking up
    add_section(song, {.chords = "Em Em B7 B7 Em Em A7 D7", .bars = 8,
                       .lead = "E5 . - . E5 . F#5 . G5 . - . E5 . - . "
                               "B4 . - . E5 . - . G5 . F#5 . E5 . - . "
                               "D#5 . - . D#5 . E5 . F#5 . - . B4 . - . "
                               "A5 . . . F#5 . . . D#5 . . . B4 . . . "
                               "E5 . - . E5 . F#5 . G5 . - . B5 . - . "
                               "E6 . . . D6 . B5 . G5 . B5 . E5 . - . "
                               "C#5 . E5 . A5 . E5 . C#6 . . . A5 . E5 . "
                               "D5 . F#5 . A5 . C6 . D6 . . . - . . . ",
                       .harmony = true, .bass = "1.8.1.8.1.8.1.8.", .arp = "....3.4.....4.3.", .stabs = "x.....x-....x.x-",
                       .kick = "x...x...x...x...", .snare = "..o...x...o...x.", .hat = "xxx.xxx.xxx.xxx.",
                       .fill = "x.x.x.x.xxxxxxxx", .bright_from = 0.5f, .bright_to = 1});
    add_section(song, {.chords = tune_chords, .bars = 8, .lead = tune, .harmony = true, .bass = "1.8.5.8.1.8.5.8.",
                       .arp = "4.5.6.5.4.5.6.5.", .stabs = offbeat, .kick = "x...x...x...x...", .snare = snare,
                       .hat = "x.o.x.o.x.o.x.o.", .fill = "x..x..x.xxxxxxxx", .bright_from = 0.8f, .bright_to = 1});
    return song;
}

// Soft shoes on a marble floor: a walking bass, finger snaps and a tune that stops to listen.
// It gets faster while a guard is after somebody.
Pattern light_fingers() {
    Pattern song{.bpm = 116, .loop = true, .swing = 0.3f, .swing_unit = 2, .steps = {}};
    const std::string walk = "1...3...5...7...", snaps = "....x.......x...", brushes = "x...x.x.x...x.x.";
    const std::string tune = "D4 . - . F4 . - . A4 . G#4 . A4 . - . "
                             "- - - - D5 . - . C5 . A4 . F4 . - . "
                             "G4 . - . Bb4 . - . D5 . C#5 . D5 . - . "
                             "- - - - E5 . - . C#5 . A4 . G4 . - . "
                             "D4 . - . F4 . - . A4 . G#4 . A4 . D5 . "
                             "F5 . . . D5 . - . Bb4 . - . G#4 . - . "
                             "A4 . C#5 . E5 . G5 . E5 . C#5 . A4 . G4 . "
                             "D4 . . . - . - . D5 . D4 . - . - . ";
    const std::string tune_chords = "Dm7 Dm7 Gm7 A7 Dm7 Bb7 A7 Dm7";

    add_section(song, {.chords = tune_chords, .bars = 8, .lead = tune, .bass = walk, .stabs = "......x-......x-",
                       .kick = "x.......x.......", .snare = snaps, .hat = brushes, .fill = "....x...x.x.x.x.", .bright_from = 0.5f, .bright_to = 0.7f});
    add_section(song, {.chords = "Gm7 Dm7 A7 Dm7 Gm7 Dm7 Bb7 A7", .bars = 8,
                       .lead = "Bb5 . . . A5 . G5 . - . D5 . G5 . - . "
                               "A5 . . . F5 . D5 . - . A4 . D5 . - . "
                               "C#5 . E5 . G5 . . . F5 . E5 . C#5 . - . "
                               "D5 . - . F5 . - . A5 . . . - . . . "
                               "D5 . G5 . Bb5 . . . A5 . G5 . D5 . - . "
                               "F5 . A5 . D6 . . . C6 . A5 . F5 . - . "
                               "D5 . F5 . G#5 . F5 . Bb5 . . . G#5 . F5 . "
                               "E5 . . . C#5 . . . A4 . . . - . . . ",
                       .harmony = true, .bass = "1.-.3.-.5.-.8.-.", .arp = "....3.4.....4.3.", .stabs = "x.....x-....x.x-",
                       .kick = "x.....x.x.......", .snare = snaps, .hat = "x.x.x.x.x.x.x.x.", .fill = "x...x...x.x.xxxx",
                       .bright_from = 0.6f, .bright_to = 0.9f});
    add_section(song, {.chords = tune_chords, .bars = 8, .lead = tune, .harmony = true, .bass = walk, .arp = "4...5...6...5...",
                       .stabs = "..x-..x-..x-..x-", .kick = "x.......x.......", .snare = snaps, .hat = brushes,
                       .fill = "x..x..x.x.x.xxxx", .bright_from = 0.7f, .bright_to = 0.9f});
    return song;
}

// A lazy afternoon in a boat, with a calypso beat. It hurries up when the golden fish comes.
Pattern hook_hope() {
    Pattern song{.bpm = 116, .loop = true, .swing = 0.1f, .swing_unit = 1, .steps = {}};
    const std::string bass = "1..5..8.1..5..8.", offbeat = "..x-..x-..x-..x-", kick = "x.....x.x.....x.";
    const std::string rim = "...o..o...o.x...", shaker = "x.xxx.xxx.xxx.xx";
    const std::string tune = "E5 . . G5 . . E5 . C5 . . E5 . . G5 . "
                             "A5 . . G5 . . F5 . A4 . . C5 . . F5 . "
                             "G5 . . F5 . . D5 . B4 . . D5 . . F5 . "
                             "E5 . . . - . G4 . C5 . E5 . - . . . "
                             "C6 . . B5 . . A5 . E5 . . A5 . . C6 . "
                             "A5 . . G5 . . F5 . C5 . . F5 . . A5 . "
                             "B5 . . A5 . . G5 . F5 . D5 . B4 . D5 . "
                             "C5 . . . - . E5 . C5 . . . - . . . ";
    const std::string tune_chords = "C F G C Am F G C";

    add_section(song, {.chords = tune_chords, .bars = 8, .lead = tune, .bass = bass, .stabs = offbeat, .kick = kick,
                       .snare = rim, .hat = shaker, .fill = "...o..o.x.x.xxxx", .bright_from = 0.6f, .bright_to = 0.8f});
    // Out on the open sea: long notes, sung by two
    add_section(song, {.chords = "F G Em Am F G C C", .bars = 8,
                       .lead = "A5 . . . . . C6 . A5 . . . F5 . . . "
                               "B5 . . . . . D6 . B5 . . . G5 . . . "
                               "G5 . . . . . B5 . G5 . . . E5 . . . "
                               "A5 . . . - . E5 . A5 . B5 . C6 . . . "
                               "A5 . . . . . F5 . A5 . . . C6 . . . "
                               "B5 . . A5 . . G5 . D5 . . G5 . . B5 . "
                               "C6 . . . - . G5 . E5 . . G5 . . C6 . "
                               "G5 . . E5 . . C5 . - . . . - . . . ",
                       .harmony = true, .bass = "1.....1.5.....8.", .arp = "1.2.3.4.3.2.3.4.", .stabs = "x.....x.....x...",
                       .kick = kick, .snare = rim, .hat = shaker, .fill = "x..x..x.x.x.xxxx", .bright_from = 0.7f, .bright_to = 1});
    add_section(song, {.chords = tune_chords, .bars = 8, .lead = tune, .harmony = true, .bass = bass,
                       .arp = "4.5.6.5.4.5.6.5.", .stabs = offbeat, .kick = "x...x...x...x...", .snare = rim, .hat = "x.oxx.oxx.oxx.ox",
                       .fill = "x..x..x.xxxxxxxx", .bright_from = 0.8f, .bright_to = 1});
    return song;
}

// Played once: exactly as long as the winner screen.
Pattern winner() {
    Pattern song{.bpm = 160, .loop = false, .swing = 0, .swing_unit = 1, .steps = {}};
    add_section(song, {.chords = "C C F Am F G", .bars = 3,
                       .lead = "G4 . C5 . E5 . G5 . . . E5 . G5 . . . "
                               "A5 . . . G5 . F5 . E5 . . . C5 . E5 . "
                               "F5 . A5 . C6 . A5 . G5 . B5 . D6 . . . ",
                       .harmony = true, .bass = "1...1...1.1.5.8.", .arp = "1234543212345432", .stabs = "x..x..x.x..x..x.",
                       .kick = "x...x...x...x...", .snare = "....x.......x...", .hat = "x.o.x.o.x.o.x.o.",
                       .fill = "x...x...xxxxxxxx", .bright_from = 0.8f, .bright_to = 1});
    add_section(song, {.chords = "C", .bars = 1, .lead = "E6 . . . . . . . . . . . . . . . ", .harmony = true,
                       .bass = "1...............", .arp = "1234567654321...", .stabs = "x...............",
                       .kick = "x..x..x.........", .snare = "x..x..x.........", .hat = "o...............",
                       .bright_from = 1, .bright_to = 0.4f});
    return song;
}

}  // namespace

std::array<Pattern, static_cast<std::size_t>(Song::Count)> load_songs() {
    return {Pattern{}, lobby(), voting(), red_light(), crater(), bamboom(), light_fingers(), hook_hope(), winner()};  // in the order of enum Song
}

}  // namespace audio
