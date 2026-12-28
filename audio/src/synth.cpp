#include "audio/synth.hpp"

#include <algorithm>
#include <cmath>

namespace audio {
namespace {

constexpr float kRate = kSampleRate;
constexpr float kGlide = 1 / (kRate * 0.008f);  // volumes take 8 ms from 0 to 1

int to_samples(float seconds) { return static_cast<int>(seconds * kRate); }

// The edges of a digital square or saw wave make harsh extra tones. This rounds off the
// two samples around an edge ("PolyBLEP"). phase: how far past the edge we are, 0 to 1.
float round_edge(float phase, float step) {
    if (phase < step) {
        const float t = phase / step;
        return t + t - t * t - 1;
    }
    if (phase > 1 - step) {
        const float t = (phase - 1) / step;
        return t * t + t + t + 1;
    }
    return 0;
}

float pulse(float phase, float step, float width) {
    float falling = phase - width;
    if (falling < 0) falling += 1;
    // Centred around 0 whatever the width is
    return (phase < width ? 1.0f : -1.0f) + round_edge(phase, step) - round_edge(falling, step) + 1 - 2 * width;
}

float glide(float value, float target) { return value < target ? std::min(value + kGlide, target) : std::max(value - kGlide, target); }

}  // namespace

// ---- one note -------------------------------------------------------------------

void Voice::start(const Note& note) {
    note_ = note;
    delay_ = to_samples(note.delay);
    length_ = std::max(1, to_samples(note.seconds));
    left_ = length_;
    phase_ = 0;
    phase2_ = 0.37f;  // somewhere else, or both waves start as one loud one
    step_ = note.hz / kRate;
    // Multiplying by this once per sample ends exactly at end_hz
    slide_ = std::pow(note.end_hz / note.hz, 1 / static_cast<float>(length_));
}

float Voice::wave(float phase, float step) const {
    const float triangle = 4 * std::abs(phase - 0.5f) - 1;
    switch (note_.wave) {
        case Wave::Square: return pulse(phase, step, 0.5f);
        case Wave::Pulse: return pulse(phase, step, 0.25f) * 0.8f;                 // brighter
        case Wave::Thin: return pulse(phase, step, 0.125f) * 0.7f;                 // nasal
        case Wave::Saw: return 2 * phase - 1 - round_edge(phase, step);            // full, for chords
        case Wave::Bass: return std::clamp(triangle * 2.2f, -1.0f, 1.0f);          // heard on small speakers too
        case Wave::Triangle: return triangle;                                      // soft
        case Wave::Sine: return std::sin(phase * 6.2831853f);
        case Wave::Noise: return noise_;                                           // a new random height per wave
    }
    return 0;
}

float Voice::next() {
    if (left_ <= 0) return 0;
    if (delay_ > 0) {
        --delay_;
        return 0;
    }
    const auto played = static_cast<float>(length_ - left_);

    float step = step_;
    if (note_.vibrato > 0) {  // starts after 0.15 s, like a singer
        const float seconds = played / kRate;
        step *= 1 + note_.vibrato * std::clamp((seconds - 0.15f) * 5, 0.0f, 1.0f) * std::sin(seconds * 36);
    }
    phase_ += step;
    step_ *= slide_;
    if (phase_ >= 1) {
        phase_ -= std::floor(phase_);
        random_ ^= random_ << 13;  // "xorshift": cheap random numbers
        random_ ^= random_ >> 17;
        random_ ^= random_ << 5;
        noise_ = static_cast<float>(random_ >> 16) / 32768.0f - 1;
    }
    float sample = wave(phase_, step);
    if (note_.detune > 0) {
        const float step2 = step * (1 + note_.detune);
        phase2_ += step2;
        phase2_ -= std::floor(phase2_);
        sample = (sample + wave(phase2_, step2)) * 0.6f;
    }

    const float rest = static_cast<float>(left_) / static_cast<float>(length_);  // 1 -> 0
    const float fade = note_.fade_to + (1 - note_.fade_to) * rest * rest;        // fast first, like a real string
    const float start = std::min(1.0f, played * kGlide * 4);
    const float end = std::min(1.0f, static_cast<float>(left_) * kGlide);
    --left_;
    return sample * note_.volume * fade * start * end;
}

// ---- commands ----------------------------------------------------------------------

Synth::Synth() : songs_(load_songs()), echo_(static_cast<std::size_t>(to_samples(1))) {}

void Synth::handle(const Command& command) {
    switch (command.type) {
        case Command::Type::PlaySong: {
            for (Voice* voice : {&lead_, &harmony_, &bass_, &arp_[0], &arp_[1]}) voice->stop();
            for (Voice& voice : chord_) voice.stop();
            const Pattern& song = songs_[static_cast<std::size_t>(command.which)];
            song_ = song.steps.empty() ? nullptr : &song;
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
        case Sound::Logo:  // the start: a thump and a higher note for each letter of JAYJAN, then ARCADE sweeps in
            for (int i = 0; i < 6; ++i) {
                constexpr float notes[] = {262, 330, 392, 523, 659, 784};
                const float lands = 0.44f + 0.17f * static_cast<float>(i);  // as in splash.hpp
                add({Square, notes[i], notes[i], 0.14f, 0.14f, 0.2f, lands});
                add({Triangle, 150, 50, 0.12f, 0.5f, 0, lands});
            }
            add({Noise, 400, 7000, 0.45f, 0.2f, 1, 1.42f});
            break;
        case Sound::LogoHit:  // and a chord when it's complete
            for (const float note : {523.0f, 659.0f, 784.0f, 1047.0f}) add({Pulse, note, note, 1.3f, 0.2f, 0, 0});
            add({Noise, 3000, 80, 0.6f, 0.4f, 0, 0});
            add({Triangle, 190, 38, 0.6f, 0.6f, 0, 0});
            break;
        case Sound::Whoosh:  // the short logo between two rounds: in, thump, two notes
            add({Noise, 400, 7000, 0.4f, 0.22f, 1, 0});
            add({Triangle, 170, 45, 0.4f, 0.6f, 0, 0.4f});
            add({Pulse, 784, 784, 0.12f, 0.2f, 0.3f, 0.42f});
            add({Pulse, 1047, 1047, 0.4f, 0.2f, 0, 0.52f});
            add({Noise, 7000, 400, 0.4f, 0.14f, 0, 0.85f});  // and out again
            break;

        case Sound::GreenLight:
            add({Pulse, 523, 523, 0.07f, 0.22f, 0.4f, 0});
            add({Pulse, 659, 659, 0.07f, 0.22f, 0.4f, 0.06f});
            add({Pulse, 784, 784, 0.18f, 0.22f, 0, 0.12f});
            break;
        case Sound::Warning:
            add({Square, 740, 740, 0.08f, 0.2f, 0, 0});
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

        case Sound::BombGiven:  // whistles down, then lands
            add({Pulse, 1500, 420, 0.35f, 0.18f, 0.8f, 0});
            add({Triangle, 180, 60, 0.2f, 0.45f, 0, 0.35f});
            break;
        case Sound::BombPassed:
            add({Square, 440, 1320, 0.1f, 0.2f, 0.6f, 0});
            add({Pulse, 1320, 1760, 0.14f, 0.22f, 0, 0.09f});
            break;
        case Sound::Bump:  // boing
            add({Triangle, 170, 420, 0.1f, 0.4f, 0.6f, 0});
            add({Triangle, 420, 200, 0.12f, 0.3f, 0, 0.1f});
            break;
        case Sound::Thud: add({Triangle, 140, 60, 0.09f, 0.3f, 0, 0}); break;
        case Sound::Scrape: add({Noise, 5200, 2600, 0.16f, 0.17f, 0, 0}); break;
        case Sound::Boing:  // a spring: up, then wobbling
            add({Triangle, 150, 620, 0.12f, 0.4f, 0.8f, 0});
            add({Triangle, 620, 480, 0.3f, 0.3f, 0, 0.12f, 0, 0.09f});
            break;
        case Sound::Crunch:
            for (int i = 0; i < 3; ++i) add({Noise, 9000, 1500, 0.05f, 0.2f, 0, 0.035f * static_cast<float>(i)});
            break;
        case Sound::Boo: add({Triangle, 520, 330, 0.4f, 0.22f, 0.3f, 0, 0, 0.04f}); break;

        case Sound::Coin:
            add({Pulse, 988, 988, 0.05f, 0.18f, 0.6f, 0});
            add({Pulse, 1319, 1319, 0.18f, 0.2f, 0, 0.05f});
            break;
        case Sound::CashIn:  // ka-ching
            add({Noise, 6000, 2500, 0.06f, 0.25f, 0, 0});
            add({Pulse, 1047, 1047, 0.08f, 0.2f, 0.5f, 0.07f});
            add({Pulse, 1568, 1568, 0.1f, 0.2f, 0.5f, 0.14f});
            add({Pulse, 2093, 2093, 0.35f, 0.2f, 0, 0.22f});
            break;
        case Sound::Huh: add({Triangle, 210, 340, 0.2f, 0.4f, 0.2f, 0}); break;  // a question
        case Sound::Hey:
            add({Square, 392, 415, 0.09f, 0.24f, 0.7f, 0});
            add({Square, 784, 740, 0.28f, 0.26f, 0, 0.09f});
            break;
        case Sound::Sparkle:  // up a chord, very high
            for (int i = 0; i < 5; ++i) {
                constexpr float notes[] = {1047, 1319, 1568, 2093, 2637};
                add({Triangle, notes[i], notes[i], 0.3f, 0.24f, 0, 0.06f * static_cast<float>(i)});
            }
            break;
        case Sound::Siren:
            for (int i = 0; i < 3; ++i) {
                add({Square, 660, 660, 0.25f, 0.15f, 0.8f, 0.5f * static_cast<float>(i)});
                add({Square, 495, 495, 0.25f, 0.15f, 0.8f, 0.5f * static_cast<float>(i) + 0.25f});
            }
            break;

        case Sound::Plop: add({Triangle, 620, 170, 0.11f, 0.3f, 0, 0}); break;
        case Sound::Bite:  // two quick tugs
            add({Triangle, 330, 660, 0.06f, 0.35f, 0.5f, 0});
            add({Triangle, 440, 990, 0.09f, 0.35f, 0, 0.08f});
            break;
        case Sound::Catch:  // out of the water
            add({Noise, 5200, 1400, 0.16f, 0.16f, 0, 0});
            add({Pulse, 784, 784, 0.06f, 0.17f, 0.5f, 0.03f});
            add({Pulse, 1175, 1175, 0.16f, 0.18f, 0, 0.09f});
            break;
        case Sound::BigCatch:
            add({Noise, 4200, 700, 0.4f, 0.25f, 0, 0});
            for (int i = 0; i < 4; ++i) {
                constexpr float notes[] = {523, 659, 784, 1047};
                add({Pulse, notes[i], notes[i], i == 3 ? 0.4f : 0.09f, 0.2f, i == 3 ? 0 : 0.6f, 0.05f + 0.08f * static_cast<float>(i), 0.006f});
            }
            break;
        case Sound::Zap:
            for (int i = 0; i < 5; ++i) add({Saw, 1500, 90, 0.05f, 0.2f, 0.4f, 0.06f * static_cast<float>(i)});
            add({Noise, 9000, 3000, 0.3f, 0.14f, 0, 0});
            break;
        case Sound::OldBoot:  // wah, wah
            add({Square, 311, 294, 0.18f, 0.18f, 0.6f, 0});
            add({Square, 233, 196, 0.4f, 0.2f, 0, 0.2f, 0, 0.03f});
            break;
        case Sound::Count: break;
    }
}

// ---- music --------------------------------------------------------------------------

void Synth::next_step() {
    if (step_ >= song_->steps.size()) {
        if (!song_->loop) {
            song_ = nullptr;  // what still sounds fades out by itself
            return;
        }
        step_ = 0;
    }
    using enum Wave;
    const Pattern::Step& step = song_->steps[step_];
    const float step_seconds = 60 / song_->bpm / 4 / speed_;
    auto length = [&](const Pattern::Tone& tone) { return step_seconds * static_cast<float>(tone.steps); };

    // {wave, from hz, to hz, seconds, volume, volume left at the end, delay, detune, vibrato}
    if (const auto& t = step.lead; t.hz > 0) lead_.start({Pulse, t.hz, t.hz, length(t), 0.27f, 0.45f, 0, 0.006f, 0.008f});
    if (const auto& t = step.harmony; t.hz > 0) harmony_.start({Pulse, t.hz, t.hz, length(t), 0.14f, 0.4f, 0, 0.004f, 0.006f});
    if (const auto& t = step.bass; t.hz > 0) bass_.start({Bass, t.hz, t.hz, length(t), 0.15f, 0.45f, 0});
    if (const auto& t = step.arp; t.hz > 0) arp_[step_ % 2].start({Thin, t.hz, t.hz, step_seconds * 2.5f, 0.2f, 0, 0});
    for (std::size_t i = 0; i < step.chord.size(); ++i) {
        const auto& t = step.chord[i];
        if (t.hz <= 0) continue;
        // Slightly different left and right: that is what makes it sound wide
        chord_[i * 2].start({Saw, t.hz * 0.997f, t.hz * 0.997f, length(t), 0.1f, 0.35f, 0, 0.007f});
        chord_[i * 2 + 1].start({Saw, t.hz * 1.003f, t.hz * 1.003f, length(t), 0.1f, 0.35f, 0, 0.009f});
    }
    bright_ = step.bright;

    if (step.kick != '.') {
        kick_.start({Sine, 230, 48, 0.2f, 0.7f, 0, 0});
        click_.start({Noise, 6000, 2000, 0.012f, 0.25f, 0, 0});
        duck_ = 1;
    }
    if (step.snare != '.') {  // x = snare, o = soft
        const float volume = step.snare == 'x' ? 1.0f : 0.45f;
        snare_.start({Noise, 16000, 9000, 0.17f, 0.34f * volume, 0, 0});
        snap_.start({Triangle, 330, 170, 0.09f, 0.35f * volume, 0, 0});
    }
    if (step.hat != '.') {  // x = closed, o = open: rings longer
        const bool open = step.hat == 'o';
        hat_.start({Noise, 40000, 40000, open ? 0.16f : 0.04f, open ? 0.2f : 0.16f, 0, 0});
    }

    // Swing: the first half of each pair gets longer, the second half shorter
    const bool first_half = static_cast<int>(step_) / song_->swing_unit % 2 == 0;
    until_step_ += step_seconds * kRate * (first_half ? 1 + song_->swing : 1 - song_->swing);
    ++step_;
}

Synth::Stereo Synth::music() {
    music_gain_ = glide(music_gain_, paused_ ? 0.0f : 1.0f);
    Stereo dry;
    float sing = 0;  // the part that gets an echo
    if (!paused_ || music_gain_ > 0) {  // when it's paused, everything stays exactly where it is
        if (song_ && until_step_ <= 0) next_step();
        until_step_ -= 1;

        // Everything ducks for the kick and comes back within 0.2 s: the "pumping" of dance music
        duck_ = std::max(0.0f, duck_ - 1 / (kRate * 0.2f));
        const float room = 1 - 0.65f * duck_ * duck_;

        // Chords and arp go through a filter: when it closes they sound far away
        Stereo wide;
        for (std::size_t i = 0; i < chord_.size(); i += 2) {
            wide.left += chord_[i].next();
            wide.right += chord_[i + 1].next();
        }
        const float a = arp_[0].next(), b = arp_[1].next();
        wide.left += a + b * 0.35f;
        wide.right += b + a * 0.35f;
        const float open = 0.05f + 0.75f * bright_ * bright_;
        soft_.left += (wide.left - soft_.left) * open;
        soft_.right += (wide.right - soft_.right) * open;
        soft2_.left += (soft_.left - soft2_.left) * open;
        soft2_.right += (soft_.right - soft2_.right) * open;

        const float lead = lead_.next(), harmony = harmony_.next();
        const float noise = hat_.next();
        const float hat = noise - hat_before_ * 0.8f;  // keeps only the high, crisp part
        hat_before_ = noise;
        const float middle = lead * (0.8f + 0.2f * room) + bass_.next() * room + kick_.next() + click_.next() +
                             snare_.next() + snap_.next();
        dry.left = middle + soft2_.left * room + harmony * 0.9f + hat * 0.6f;
        dry.right = middle + soft2_.right * room + harmony * 0.4f + hat;
        sing = lead + harmony + (soft2_.left + soft2_.right) * 0.3f;
    }
    dry.left *= music_gain_;
    dry.right *= music_gain_;

    // Echo that jumps between left and right, three steps apart so it lands in the rhythm
    const std::size_t distance = song_ ? static_cast<std::size_t>(kRate * std::min(0.9f, 60 / song_->bpm / 4 * 3)) : echo_.size() / 3;
    const Stereo old = echo_[(echo_at_ + echo_.size() - distance) % echo_.size()];
    echo_[echo_at_] = {sing * music_gain_ + old.right * 0.4f, old.left * 0.4f + sing * music_gain_ * 0.15f};
    echo_at_ = (echo_at_ + 1) % echo_.size();
    return {dry.left + old.left * 0.32f, dry.right + old.right * 0.6f};
}

void Synth::render(float* samples, unsigned int frames) {
    for (unsigned int i = 0; i < frames; ++i) {
        const Stereo band = music();
        float effects = 0;
        for (Voice& voice : effects_) effects += voice.next();
        master_gain_ = glide(master_gain_, muted_ ? 0.0f : 1.0f);
        // tanh never goes above 1, however much happens at once
        samples[i * 2] = std::tanh(band.left * 0.95f + effects) * master_gain_;
        samples[i * 2 + 1] = std::tanh(band.right * 0.95f + effects) * master_gain_;
    }
}

}  // namespace audio
