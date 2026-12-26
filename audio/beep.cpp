// EXERCISE 9, part 2: make a sound from another thread.
//
// SPACE plays a beep, UP and DOWN change the note. Run:  ./build/debug/audio/beep
//
// Two threads work here:
//   main thread    the window and the keys. Sends PlayNote commands.
//   audio thread   created by raylib. Calls fill() about 90 times per second, and has
//                  to be done within about 11 ms or you hear a crackle.

#include <cmath>

#include <raylib.h>

#include "audio/ring_buffer.hpp"

namespace {

constexpr int kSampleRate = 44100;  // samples per second
constexpr int kFramesPerFill = 512;

struct PlayNote {
    float frequency;  // Hz: how often the wave repeats per second. 440 = the note A.
    float seconds;
};

// raylib only takes a plain function as callback, so what both threads need is global.
[[maybe_unused]] audio::RingBuffer<PlayNote, 16> commands;

// Runs on the AUDIO thread: no mutex, no new, no printing, no waiting.
void fill(void* buffer, unsigned int frames) {
    auto* samples = static_cast<float*>(buffer);  // each one from -1 to 1

    // TODO 4: what does the sound have to remember from one call to the next? Only this
    // thread uses it, so `static` variables in here are fine and don't need to be atomic.

    // TODO 5: take every waiting command out of `commands`. The newest note wins.

    for (unsigned int i = 0; i < frames; ++i) {
        // TODO 6: a square wave while the note lasts, silence after it:
        //   - phase goes from 0 to 1 once per wave, so it moves frequency / kSampleRate
        //     per sample. Jump back by 1 when it reaches 1.
        //   - first half of the wave: +volume, second half: -volume. 0.2 is loud enough!
        // Extra: let the volume fade to 0 during the note. Hear the click disappear?
        samples[i] = 0;
    }
}

}  // namespace

int main() {
    InitWindow(640, 240, "beep");
    SetTargetFPS(60);
    InitAudioDevice();
    SetAudioStreamBufferSizeDefault(kFramesPerFill);
    AudioStream stream = LoadAudioStream(kSampleRate, 32, 1);  // 32-bit floats, mono
    SetAudioStreamCallback(stream, fill);
    PlayAudioStream(stream);

    int note = 0;  // half steps above the A
    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_UP)) ++note;
        if (IsKeyPressed(KEY_DOWN)) --note;
        const float frequency = 440 * std::pow(2.0f, static_cast<float>(note) / 12);  // 12 = one octave

        if (IsKeyPressed(KEY_SPACE)) {
            // TODO 3: send a PlayNote to the audio thread.
        }

        BeginDrawing();
        ClearBackground(BLACK);
        DrawText(IsAudioDeviceReady() ? "SPACE beep    UP/DOWN change note" : "No sound device found", 40, 60, 24, GREEN);
        DrawText(TextFormat("%.0f Hz", static_cast<double>(frequency)), 40, 120, 40, WHITE);
        EndDrawing();
    }

    // Stop the audio thread from calling fill() before anything it uses goes away
    UnloadAudioStream(stream);
    CloseAudioDevice();
    CloseWindow();
}
