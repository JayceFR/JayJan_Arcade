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

enum class Song { None, Lobby, Voting, RedLight, Crater, Winner, Count };
enum class Sound {
    Join, Vote, Tick, Go, Slam,                 // arcade
    GreenLight, Warning, RedLight, Caught,      // Red Light
    Fire, Explosion, Hurt, Died, LavaAlarm,     // Crater
    Count
};

// What the game thread can ask for. A simple struct, so it fits in the ring buffer.
struct Command {
    enum class Type { PlaySong, PlaySound, Speed, Pause, Mute } type;
    int which = 0;     // a Song or a Sound, or 1/0 for on/off
    float value = 0;   // the speed: 1 = normal
};

enum class Wave { Square, Pulse, Thin, Bass, Triangle, Noise };

struct Note {
    Wave wave = Wave::Square;
    float hz = 440, end_hz = 440;  // slides from one to the other
    float seconds = 0.1f;
    float volume = 0.2f;
    float fade_to = 0;             // part of the volume that's left at the end
    float delay = 0;               // seconds before it starts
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
    float phase_ = 0;                        // 0 to 1: where in the wave we are
    float step_ = 0, slide_ = 1;             // how far phase_ moves, and how that changes
    float noise_ = 0;
    std::uint32_t random_ = 0x1234567;
};

// A song is a grid: every step (1/16 of a bar) each track can start something.
struct Pattern {
    static constexpr std::size_t kTracks = 4;  // lead, chords, bass, drums
    struct Step {
        enum class Type { Keep, Start, Stop } type = Type::Keep;
        float hz = 0;
        int steps = 0;   // how long the note lasts
        char drum = 0;   // K kick, S snare, H hi-hat
    };
    float bpm = 120;
    bool loop = true;
    std::array<std::vector<Step>, kTracks> tracks;  // all the same length
};

// Written as text in songs.cpp.
std::array<Pattern, static_cast<std::size_t>(Song::Count)> load_songs();

class Synth {
public:
    Synth();  // allocates. Nothing after this does.

    // Both are called on the audio thread: no waiting, no locks, no allocations.
    void handle(const Command& command);
    void render(float* samples, unsigned int count);

private:
    void play(Sound sound);
    void add(const Note& note);
    void next_step();
    float music();

    std::array<Pattern, static_cast<std::size_t>(Song::Count)> songs_;
    const Pattern* song_ = nullptr;
    std::size_t step_ = 0;
    float until_step_ = 0;  // samples until the next step
    float speed_ = 1;
    bool paused_ = false, muted_ = false;

    std::array<Voice, Pattern::kTracks> tracks_;
    std::array<Voice, 16> effects_;
    // Volumes glide instead of jumping, because a jump is heard as a click
    float music_gain_ = 1, master_gain_ = 1;
    float smooth_ = 0;
    std::array<float, kSampleRate * 27 / 100> echo_{};
    std::size_t echo_at_ = 0;
};

}  // namespace audio
