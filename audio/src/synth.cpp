#include "audio/synth.hpp"

#include <algorithm>
#include <cmath>

namespace audio {
namespace {

constexpr float kRate = kSampleRate;
constexpr float kGlide = 1 / (kRate * 0.008f);  // volumes take 8 ms from 0 to 1

int to_samples(float seconds) { return static_cast<int>(seconds * kRate); }

float glide(float value, float target) { return value < target ? std::min(value + kGlide, target) : std::max(value - kGlide, target); }

}  // namespace

// ---- one note -------------------------------------------------------------------

void Voice::start(const Note& note) {
    note_ = note;
    delay_ = to_samples(note.delay);
    length_ = std::max(1, to_samples(note.seconds));
    left_ = length_;
    phase_ = 0;
    step_ = note.hz / kRate;
    // Multiplying by this once per sample ends exactly at end_hz
    slide_ = std::pow(note.end_hz / note.hz, 1 / static_cast<float>(length_));
}

float Voice::next() {
    if (left_ <= 0) return 0;
    if (delay_ > 0) {
        --delay_;
        return 0;
    }

    phase_ += step_;
    step_ *= slide_;
    if (phase_ >= 1) {
        phase_ -= std::floor(phase_);
        random_ ^= random_ << 13;  // "xorshift": cheap random numbers
        random_ ^= random_ >> 17;
        random_ ^= random_ << 5;
        noise_ = static_cast<float>(random_ >> 16) / 32768.0f - 1;
    }

    const float triangle = 4 * std::abs(phase_ - 0.5f) - 1;
    float wave = 0;
    switch (note_.wave) {
        case Wave::Square: wave = phase_ < 0.5f ? 1.0f : -1.0f; break;
        case Wave::Pulse: wave = phase_ < 0.25f ? 1.0f : -0.33f; break;   // brighter
        case Wave::Thin: wave = phase_ < 0.125f ? 1.0f : -0.14f; break;   // quiet and nasal
        case Wave::Triangle: wave = triangle; break;                      // soft
        case Wave::Bass: wave = std::clamp(triangle * 2.2f, -1.0f, 1.0f); break;  // heard on small speakers too
        case Wave::Noise: wave = noise_; break;                           // a new random height per wave
    }

    const float done = 1 - static_cast<float>(left_) / static_cast<float>(length_);
    const float fade = 1 + (note_.fade_to - 1) * done;
    const float start = std::min(1.0f, static_cast<float>(length_ - left_) * kGlide * 3);
    const float end = std::min(1.0f, static_cast<float>(left_) * kGlide);
    --left_;
    return wave * note_.volume * fade * start * end;
}

// ---- commands ----------------------------------------------------------------------

Synth::Synth() : songs_(load_songs()) {}

void Synth::handle(const Command& command) {
    switch (command.type) {
        case Command::Type::PlaySong: {
            for (Voice& voice : tracks_) voice.stop();
            const Pattern& song = songs_[static_cast<std::size_t>(command.which)];
            song_ = song.tracks[0].empty() ? nullptr : &song;
            step_ = 0;
            until_step_ = 0;
            speed_ = 1;
            paused_ = false;
            break;
        }
        case Command::Type::PlaySound: play(static_cast<Sound>(command.which)); break;
        case Command::Type::Speed: speed_ = std::clamp(command.value, 0.25f, 4.0f); break;
        case Command::Type::Pause: paused_ = command.which != 0; break;
        case Command::Type::Mute: muted_ = command.which != 0; break;
    }
}

void Synth::add(const Note& note) {
    // A free voice, or else the one that's nearly done
    const auto voice = std::min_element(effects_.begin(), effects_.end(),
                                        [](const Voice& a, const Voice& b) { return a.samples_left() < b.samples_left(); });
    voice->start(note);
}

void Synth::play(Sound sound) {
    using enum Wave;
    // {wave, from hz, to hz, seconds, volume, volume left at the end, delay}
    switch (sound) {
        case Sound::Join:
            add({Pulse, 523, 523, 0.08f, 0.25f, 0.3f, 0});
            add({Pulse, 784, 784, 0.16f, 0.25f, 0, 0.07f});
            break;
        case Sound::Vote:
            add({Square, 660, 660, 0.05f, 0.16f, 0.5f, 0});
            add({Square, 990, 990, 0.1f, 0.16f, 0, 0.05f});
            break;
        case Sound::Tick: add({Square, 880, 880, 0.09f, 0.2f, 0, 0}); break;
        case Sound::Go:
            add({Square, 1320, 1320, 0.4f, 0.18f, 0, 0});
            add({Pulse, 1760, 1760, 0.4f, 0.14f, 0, 0});
            break;
        case Sound::Slam:  // the title of the game slams into place after half a second
            add({Noise, 300, 6000, 0.5f, 0.12f, 1, 0});
            add({Noise, 3000, 80, 0.7f, 0.5f, 0, 0.5f});
            add({Triangle, 190, 38, 0.7f, 0.7f, 0, 0.5f});
            break;

        case Sound::GreenLight:
            add({Pulse, 523, 523, 0.07f, 0.22f, 0.4f, 0});
            add({Pulse, 659, 659, 0.07f, 0.22f, 0.4f, 0.06f});
            add({Pulse, 784, 784, 0.18f, 0.22f, 0, 0.12f});
            break;
        case Sound::Warning:
            for (int i = 0; i < 4; ++i) add({Square, 740, 740, 0.07f, 0.16f, 0, 0.19f * static_cast<float>(i)});
            break;
        case Sound::RedLight:  // two notes that clash
            add({Square, 156, 150, 0.6f, 0.28f, 0.2f, 0});
            add({Square, 165, 158, 0.6f, 0.28f, 0.2f, 0});
            add({Noise, 4000, 200, 0.25f, 0.3f, 0, 0});
            break;
        case Sound::Caught:
            add({Square, 520, 90, 0.45f, 0.25f, 0.3f, 0});
            add({Noise, 9000, 700, 0.3f, 0.2f, 0, 0});
            break;

        case Sound::Fire:
            add({Square, 950, 170, 0.17f, 0.2f, 0, 0});
            add({Noise, 7000, 900, 0.1f, 0.2f, 0, 0});
            break;
        case Sound::Explosion:
            add({Noise, 5000, 130, 0.5f, 0.5f, 0, 0});
            add({Triangle, 150, 34, 0.4f, 0.6f, 0, 0});
            break;
        case Sound::Hurt: add({Square, 420, 130, 0.22f, 0.25f, 0, 0.03f}); break;
        case Sound::Died:
            add({Square, 700, 55, 0.9f, 0.28f, 0, 0});
            add({Noise, 6000, 100, 0.8f, 0.35f, 0, 0});
            break;
        case Sound::LavaAlarm:
            for (int i = 0; i < 3; ++i) add({Square, 392, 587, 0.45f, 0.14f, 0.6f, 0.55f * static_cast<float>(i)});
            break;
        case Sound::Count: break;
    }
}

// ---- music --------------------------------------------------------------------------

void Synth::next_step() {
    const std::size_t length = song_->tracks[0].size();
    if (step_ >= length) {
        if (!song_->loop) {
            song_ = nullptr;
            return;
        }
        step_ = 0;
    }
    const float step_seconds = 60 / song_->bpm / 4 / speed_;

    for (std::size_t i = 0; i < Pattern::kTracks; ++i) {
        const Pattern::Step& step = song_->tracks[i][step_];
        if (step.type == Pattern::Step::Type::Keep) continue;
        tracks_[i].stop();
        if (step.type == Pattern::Step::Type::Stop) continue;
        const float seconds = step_seconds * static_cast<float>(step.steps);
        using enum Wave;
        if (i == 0) tracks_[i].start({Pulse, step.hz, step.hz, seconds, 0.17f, 0.35f, 0});
        if (i == 1) tracks_[i].start({Thin, step.hz, step.hz, seconds, 0.13f, 0.2f, 0});
        if (i == 2) tracks_[i].start({Bass, step.hz, step.hz, seconds, 0.17f, 0.5f, 0});
        if (step.drum == 'K') tracks_[i].start({Triangle, 170, 42, 0.14f, 0.55f, 0, 0});
        if (step.drum == 'S') tracks_[i].start({Noise, 9000, 5000, 0.12f, 0.2f, 0, 0});
        if (step.drum == 'H') tracks_[i].start({Noise, 20000, 20000, 0.035f, 0.1f, 0, 0});
    }
    ++step_;
    until_step_ += step_seconds * kRate;
}

float Synth::music() {
    music_gain_ = glide(music_gain_, paused_ ? 0.0f : 1.0f);
    float dry = 0;
    if (!paused_ || music_gain_ > 0) {  // when it's paused, everything stays exactly where it is
        if (song_ && until_step_ <= 0) next_step();
        until_step_ -= 1;
        for (Voice& voice : tracks_) dry += voice.next();
    }
    // Takes the sharpest edges off, and hides the small jump when one note cuts off another
    smooth_ += (dry * music_gain_ - smooth_) * 0.55f;

    float& old = echo_[echo_at_];  // what was played 0.27 s ago
    const float out = smooth_ + old * 0.3f;
    old = smooth_ + old * 0.35f;
    echo_at_ = (echo_at_ + 1) % echo_.size();
    return out;
}

void Synth::render(float* samples, unsigned int count) {
    for (unsigned int i = 0; i < count; ++i) {
        float sum = music();
        for (Voice& voice : effects_) sum += voice.next();
        master_gain_ = glide(master_gain_, muted_ ? 0.0f : 1.0f);
        samples[i] = std::tanh(sum) * master_gain_;  // never above 1, however much happens at once
    }
}

}  // namespace audio
