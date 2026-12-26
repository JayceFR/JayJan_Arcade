#include "audio/audio.hpp"

#include <cmath>

#include <raylib.h>

#include "audio/ring_buffer.hpp"

namespace audio {
namespace {

// raylib only takes a plain function as callback, so what it needs has to be global.
RingBuffer<Command, 64> commands;  // game thread -> audio thread

Synth& synth() {  // used by the audio thread, but created by Device before that starts
    static Synth instance;
    return instance;
}

AudioStream stream{};  // the rest is only used by the game thread
float last_speed = 1;
bool muted = false;

// AUDIO thread: called whenever the sound device needs more samples.
void fill(void* buffer, unsigned int count) {
    while (const auto command = commands.try_pop()) synth().handle(*command);
    synth().render(static_cast<float*>(buffer), count);
}

}  // namespace

Device::Device() {
    synth();
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    SetAudioStreamBufferSizeDefault(512);  // about 12 ms: sounds come right away
    stream = LoadAudioStream(kSampleRate, 32, 2);  // 32-bit floats, stereo
    SetAudioStreamCallback(stream, fill);
    PlayAudioStream(stream);
}

Device::~Device() {
    if (!IsAudioDeviceReady()) return;
    UnloadAudioStream(stream);  // after this fill() isn't called any more
    CloseAudioDevice();
}

void play(Song song) {
    last_speed = 1;
    commands.try_push({Command::Type::PlaySong, static_cast<int>(song), 0});
}

void play(Sound sound) { commands.try_push({Command::Type::PlaySound, static_cast<int>(sound), 0}); }

void set_speed(float speed) {
    if (std::abs(speed - last_speed) < 0.01f) return;  // too small to hear
    if (commands.try_push({Command::Type::Speed, 0, speed})) last_speed = speed;
}

void pause_music(bool paused) { commands.try_push({Command::Type::Pause, paused, 0}); }

void toggle_mute() {
    muted = !muted;
    commands.try_push({Command::Type::Mute, muted, 0});
}

}  // namespace audio
