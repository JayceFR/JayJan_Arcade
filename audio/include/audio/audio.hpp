#pragma once
// Music and sound effects for the games. Call these from the game thread only: they
// put a command in the ring buffer, and the audio thread does the work.
//
//   audio::Device device;              // once, in main
//   audio::play(audio::Song::Crater);
//   audio::play(audio::Sound::Fire);

#include "audio/synth.hpp"

namespace audio {

// Turns the sound on for as long as it exists. Without a sound device everything
// still works, just silently.
class Device {
public:
    Device();
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
};

void play(Song song);          // from the start, at normal speed. Song::None = silence
void play(Sound sound);
void set_speed(float speed);   // of the music: 1 = normal. Fine to call every frame
void pause_music(bool paused);
void toggle_mute();

}  // namespace audio
