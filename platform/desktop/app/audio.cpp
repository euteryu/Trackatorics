#include "app/audio.hpp"

#define _USE_MATH_DEFINES
#include <algorithm>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace linie2 {

Audio::Audio() = default;
Audio::~Audio() { shutdown(); }

bool Audio::init() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    SDL_AudioSpec spec{};
    spec.format   = SDL_AUDIO_F32;
    spec.channels = 1;
    spec.freq     = sample_rate_;
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                        &spec, nullptr, nullptr);
    if (!stream_) return false;
    device_ = SDL_GetAudioStreamDevice(stream_);
    SDL_ResumeAudioDevice(device_);
    return true;
}

void Audio::shutdown() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

namespace {

// Apply a fast-attack/exponential-decay envelope and append samples to `buf`.
void synth_tone(std::vector<float>& buf, int sample_rate, float freq, float dur,
                float vol, float attack = 0.005f, float release = 0.20f) {
    int n = (int)(dur * sample_rate);
    int prev = (int)buf.size();
    buf.resize(prev + n);
    for (int i = 0; i < n; ++i) {
        float t = (float)i / sample_rate;
        float env;
        if (t < attack) env = t / attack;
        else            env = std::exp(-(t - attack) / release);
        float s = std::sin(2.0f * (float)M_PI * freq * t) * env * vol;
        buf[prev + i] += s;
    }
}

void clip(std::vector<float>& buf) {
    for (auto& s : buf) s = std::clamp(s, -1.0f, 1.0f);
}

}  // namespace

void Audio::play_blip_(float freq, float dur, float vol) {
    if (muted_ || !stream_ || volume_ <= 0.001f) return;
    std::vector<float> buf;
    synth_tone(buf, sample_rate_, freq, dur, vol * volume_);
    clip(buf);
    SDL_PutAudioStreamData(stream_, buf.data(), (int)(buf.size() * sizeof(float)));
}

void Audio::play_two_tone_(float f1, float f2, float dur, float vol) {
    if (muted_ || !stream_ || volume_ <= 0.001f) return;
    std::vector<float> buf;
    synth_tone(buf, sample_rate_, f1, dur * 0.5f, vol * volume_);
    std::vector<float> tail;
    synth_tone(tail, sample_rate_, f2, dur * 0.6f, vol * volume_);
    buf.insert(buf.end(), tail.begin(), tail.end());
    clip(buf);
    SDL_PutAudioStreamData(stream_, buf.data(), (int)(buf.size() * sizeof(float)));
}

void Audio::play_chord_(const float* freqs, int n, float dur, float vol) {
    if (muted_ || !stream_ || volume_ <= 0.001f) return;
    std::vector<float> buf;
    for (int i = 0; i < n; ++i) {
        synth_tone(buf, sample_rate_, freqs[i], dur, (vol * volume_) / std::sqrt((float)n));
    }
    clip(buf);
    SDL_PutAudioStreamData(stream_, buf.data(), (int)(buf.size() * sizeof(float)));
}

void Audio::play_sweep_(float f0, float f1, float dur, float vol) {
    if (muted_ || !stream_ || volume_ <= 0.001f) return;
    int n = (int)(dur * sample_rate_);
    std::vector<float> buf(n, 0.0f);
    float phase = 0.0f;
    float v = vol * volume_;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / sample_rate_;
        float ft = (float)i / n;
        float f = f0 + (f1 - f0) * ft;
        phase += 2.0f * (float)M_PI * f / sample_rate_;
        float env;
        if (t < 0.01f) env = t / 0.01f;
        else           env = std::exp(-(t - 0.01f) / (dur * 0.6f));
        buf[i] = std::sin(phase) * env * v;
    }
    clip(buf);
    SDL_PutAudioStreamData(stream_, buf.data(), (int)(buf.size() * sizeof(float)));
}

void Audio::click()      { play_blip_(880.0f,  0.05f, 0.30f); }
void Audio::rotate()     { play_blip_(660.0f,  0.04f, 0.25f); }
void Audio::place()      { play_two_tone_(523.0f, 784.0f, 0.18f, 0.40f); }
void Audio::exchange()   { play_two_tone_(784.0f, 523.0f, 0.18f, 0.40f); }
void Audio::stop_sign()  {
    float chord[] = {660.0f, 880.0f};
    play_chord_(chord, 2, 0.30f, 0.40f);
}
void Audio::route_done() {
    float chord[] = {523.25f, 659.25f, 783.99f};  // C major
    play_chord_(chord, 3, 0.55f, 0.45f);
}
void Audio::die_roll()   { play_sweep_(220.0f, 1100.0f, 0.20f, 0.30f); }
void Audio::win()        {
    float chord[] = {392.0f, 523.25f, 659.25f, 783.99f};
    play_chord_(chord, 4, 1.4f, 0.45f);
}
void Audio::undo()       { play_blip_(330.0f, 0.10f, 0.30f); }
void Audio::turn_end()   { play_blip_(523.25f, 0.08f, 0.20f); }

}  // namespace linie2
