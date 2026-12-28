// Checks for the songs and the sounds, without a sound device. Run:
//   ./build/debug/audio/synth_tests
// With a folder as argument it also writes every song and sound there as a .wav file.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "audio/synth.hpp"

// Counts every allocation, because the audio thread must never make one.
static int allocations = 0;
void* operator new(std::size_t size) {
    ++allocations;
    if (void* memory = std::malloc(size)) return memory;
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }

using namespace audio;

namespace {

bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

using Samples = std::vector<float>;

Samples render(Synth& synth, float seconds) {
    const auto frames = static_cast<unsigned int>(seconds * kSampleRate);
    Samples samples(frames * 2);  // left and right
    synth.render(samples.data(), frames);
    return samples;
}

float peak(const Samples& samples) {
    float most = 0;
    for (const float s : samples) most = std::isfinite(s) ? std::max(most, std::abs(s)) : 1000;
    return most;
}

float loudness(const Samples& samples) {
    double sum = 0;
    for (const float s : samples) sum += static_cast<double>(s) * s;
    return static_cast<float>(std::sqrt(sum / static_cast<double>(samples.size())));
}

void write_wav(const std::string& path, const Samples& samples) {
    std::ofstream file(path, std::ios::binary);
    auto number = [&file](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) file.put(static_cast<char>(value >> (8 * i) & 0xFF));
    };
    const auto size = static_cast<std::uint32_t>(samples.size() * 2);
    file << "RIFF";
    number(36 + size, 4);
    file << "WAVEfmt ";
    number(16, 4), number(1, 2), number(2, 2), number(kSampleRate, 4), number(kSampleRate * 4, 4), number(4, 2), number(16, 2);
    file << "data";
    number(size, 4);
    for (const float s : samples) number(static_cast<std::uint32_t>(static_cast<int>(s * 32767)), 2);
}

}  // namespace

int main(int argc, char** argv) {
    const std::string folder = argc > 1 ? argv[1] : "";
    const auto synth = std::make_unique<Synth>();  // reads all songs, throws if one has a mistake
    check(true, "all songs can be read");
    check(peak(render(*synth, 0.5f)) == 0, "silent until something plays");

    const char* songs[] = {"none", "lobby", "voting", "red_light", "crater", "bamboom", "light_fingers", "hook_hope", "winner"};
    float quietest = 1, loudest = 0, highest = 0;
    for (int i = 1; i < static_cast<int>(Song::Count); ++i) {
        const auto fresh = std::make_unique<Synth>();
        fresh->handle({Command::Type::PlaySong, i, 0});
        const float seconds = fresh->song(static_cast<Song>(i)).seconds();
        const Samples samples = render(*fresh, seconds);
        std::cout << "        " << songs[i] << ": " << seconds << " s, loudness " << loudness(samples) << ", peak " << peak(samples) << "\n";
        quietest = std::min(quietest, loudness(samples));
        loudest = std::max(loudest, loudness(samples));
        highest = std::max(highest, peak(samples));
        if (!folder.empty()) write_wav(folder + "/song_" + songs[i] + ".wav", samples);
    }
    check(quietest > 0.05f && loudest < quietest * 2, "all songs are about equally loud");
    check(highest < 0.98f, "and never distort");
    check(std::abs(synth->song(Song::Voting).seconds() - 15) < 0.01f, "the voting song builds up for exactly the 15 seconds of the vote");
    check(synth->song(Song::Winner).seconds() <= 6.01f, "the winner song fits the winner screen");

    const char* sounds[] = {"join", "vote", "tick", "go", "slam", "logo", "logo_hit", "whoosh", "green_light", "warning", "red_light", "caught",
                            "fire", "explosion", "hurt", "died", "lava_alarm",
                            "bomb_given", "bomb_passed", "bump", "thud", "scrape", "boing", "crunch", "boo",
                            "coin", "cash_in", "huh", "hey", "sparkle", "siren",
                            "plop", "bite", "catch", "big_catch", "zap", "old_boot"};
    bool all_heard = true, all_end = true;
    for (int i = 0; i < static_cast<int>(Sound::Count); ++i) {
        const auto fresh = std::make_unique<Synth>();
        fresh->handle({Command::Type::PlaySound, i, 0});
        const Samples samples = render(*fresh, 2);
        all_heard = all_heard && peak(samples) > 0.08f && peak(samples) < 1;
        all_end = all_end && std::abs(samples.back()) == 0;
        if (!folder.empty()) write_wav(folder + "/sound_" + sounds[i] + ".wav", samples);
    }
    check(all_heard, "every sound can be heard");
    check(all_end, "and stops within 2 seconds");

    synth->handle({Command::Type::PlaySong, static_cast<int>(Song::Crater), 0});
    render(*synth, 1);
    synth->handle({Command::Type::Pause, 1, 0});
    render(*synth, 3);  // the echo fades
    check(peak(render(*synth, 0.5f)) < 0.001f, "pausing the music makes it silent");
    synth->handle({Command::Type::Pause, 0, 0});
    check(peak(render(*synth, 0.5f)) > 0.1f, "and it goes on afterwards");
    synth->handle({Command::Type::Mute, 1, 0});
    render(*synth, 0.1f);
    check(peak(render(*synth, 0.5f)) == 0, "mute silences everything");
    synth->handle({Command::Type::Mute, 0, 0});

    // The worst moment: a song and far more explosions than there are voices
    Samples second(kSampleRate * 2);
    allocations = 0;
    for (int i = 0; i < 40; ++i) synth->handle({Command::Type::PlaySound, static_cast<int>(Sound::Explosion), 0});
    const auto start = std::chrono::steady_clock::now();
    synth->render(second.data(), kSampleRate);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const int made = allocations;  // before the texts below make some themselves
    check(made == 0, "the audio thread never allocates memory");
    check(peak(second) <= 1, "40 explosions at once still don't go over the limit");
    std::cout << "        one second of sound takes " << ms << " ms to make\n";
    check(ms < 300, "fast enough");

    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
