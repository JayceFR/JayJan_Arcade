#pragma once
// Makes all the sound of the arcade with maths: no audio files. It doesn't know about
// threads or speakers, so it can be tested without either (synth_tests.cpp).
//
//   song (text) -> notes -> voices (waves that start, fade and stop) -> samples

#include <array>
#include <cstdint>
#include <vector>

namespace audio {

inline constexpr int kSampleRate = 44100;  // samples per second

enum class Song { None, Lobby, Voting, RedLight, Crater, Bamboom, LightFingers, HookHope, Winner, Count };
enum class Sound {
    Join, Vote, Tick, Go, Slam, Logo, LogoHit, Whoosh,  // arcade
    GreenLight, Warning, RedLight, Caught,      // Red Light
    Fire, Explosion, Hurt, Died, LavaAlarm,     // Crater
    BombGiven, BombPassed, Bump, Thud, Scrape, Boing, Crunch, Boo,  // Bamboom
    Coin, CashIn, Huh, Hey, Sparkle, Siren,     // Light Fingers
    Plop, Bite, Catch, BigCatch, Zap, OldBoot,  // Hook & Hope
    Count
};

// What the game thread can ask for. A simple struct, so it fits in the ring buffer.
struct Command {
    enum class Type { PlaySong, PlaySound, Speed, Pause, Mute } type;
    int which = 0;     // a Song or a Sound, or 1/0 for on/off
    float value = 0;   // the speed: 1 = normal
};

enum class Wave { Square, Pulse, Thin, Saw, Bass, Triangle, Sine, Noise };

struct Note {
    Wave wave = Wave::Square;
    float hz = 440, end_hz = 440;  // slides from one to the other
    float seconds = 0.1f;
    float volume = 0.2f;
    float fade_to = 0;             // part of the volume that's left at the end
    float delay = 0;               // seconds before it starts
    float detune = 0;              // adds a second wave this much higher (0.01 = 1%): fatter
    float vibrato = 0;             // how much a long note wobbles, 0.01 = 1%
};

// Plays one note.
class Voice {
public:
    void start(const Note& note);
    void stop() { left_ = 0; }
    bool active() const { return left_ > 0; }
    int samples_left() const { return left_; }
    float next();  // the next sample

private:
    Note note_;
    int delay_ = 0, left_ = 0, length_ = 1;  // in samples
    float wave(float phase, float step) const;

    float phase_ = 0, phase2_ = 0;           // 0 to 1: where in the wave we are
    float step_ = 0, slide_ = 1;             // how far phase_ moves, and how that changes
    float noise_ = 0;
    std::uint32_t random_ = 0x1234567;
};

// A song is a list of steps, 16 per bar. Every step can start something on each track.
struct Pattern {
    struct Tone {
        float hz = 0;   // 0 = nothing starts here
        int steps = 0;  // how long it lasts
    };
    struct Step {
        Tone lead, harmony, arp, bass;
        std::array<Tone, 3> chord;
        char kick = '.', snare = '.', hat = '.';
        float bright = 1;  // 0 to 1: how open the filter over the chords and the arp is
    };
    float bpm = 120;
    bool loop = true;
    float swing = 0;     // 0 = straight. Higher = the off-beats come later
    int swing_unit = 1;  // in steps: 1 swings the 16th notes, 2 the 8th notes
    std::vector<Step> steps;

    float seconds() const { return static_cast<float>(steps.size()) * 60 / bpm / 4; }
};

// Written as text in songs.cpp.
std::array<Pattern, static_cast<std::size_t>(Song::Count)> load_songs();

class Synth {
public:
    Synth();  // allocates. Nothing after this does.

    // Both are called on the audio thread: no waiting, no locks, no allocations.
    void handle(const Command& command);
    // Stereo: samples holds 2 * frames numbers, left, right, left, right, ...
    void render(float* samples, unsigned int frames);

    const Pattern& song(Song which) const { return songs_[static_cast<std::size_t>(which)]; }

private:
    void play(Sound sound);
    void add(const Note& note);
    void next_step();
    struct Stereo {
        float left = 0, right = 0;
    };
    Stereo music();

    std::array<Pattern, static_cast<std::size_t>(Song::Count)> songs_;
    const Pattern* song_ = nullptr;
    std::size_t step_ = 0;                // the next step to play
    float until_step_ = 0;  // samples until the next step
    float speed_ = 1;
    bool paused_ = false, muted_ = false;

    // The band
    Voice lead_, harmony_, bass_, kick_, click_, snare_, snap_, hat_;
    std::array<Voice, 2> arp_;            // left and right take turns
    std::array<Voice, 6> chord_;          // three notes, each once left and once right
    std::array<Voice, 16> effects_;

    // Volumes glide instead of jumping, because a jump is heard as a click
    float music_gain_ = 1, master_gain_ = 1;
    float duck_ = 0;                      // 1 right after a kick: the others make room for it
    float bright_ = 1;
    Stereo soft_, soft2_;                 // filter memory for the chords and the arp
    float hat_before_ = 0;
    std::vector<Stereo> echo_;
    std::size_t echo_at_ = 0;
};

}  // namespace audio
