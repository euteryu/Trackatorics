#pragma once
#include <SDL3/SDL.h>

namespace linie2 {

// Tiny procedural sound bank. All sounds are synthesized at runtime as short
// float32 mono waveforms — no asset deps.
class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool init();
    void shutdown();

    bool muted() const noexcept { return muted_; }
    void set_muted(bool m) noexcept { muted_ = m; }
    void toggle_muted() noexcept { muted_ = !muted_; }

    int  volume_level() const noexcept { return volume_level_; }     // 0..10
    void set_volume_level(int v) noexcept {
        volume_level_ = v < 0 ? 0 : (v > 10 ? 10 : v);
        volume_ = volume_level_ * 0.10f;
    }

    void click();        // tile selection
    void rotate();       // R / wheel
    void place();        // tile placed
    void exchange();     // tile exchanged
    void stop_sign();    // stop sign auto-placed
    void route_done();   // player completed route
    void die_roll();     // dice rolled
    void win();          // game over for winner
    void undo();         // undo a placement
    void turn_end();     // turn passes to next player

private:
    void play_blip_(float freq_hz, float dur_sec, float vol = 0.45f);
    // Envelope-mixed pair: a quick attack-decay tone with optional second freq.
    void play_two_tone_(float f1, float f2, float dur, float vol = 0.4f);
    void play_chord_(const float* freqs, int n, float dur, float vol = 0.4f);
    void play_sweep_(float f0, float f1, float dur, float vol = 0.45f);

    SDL_AudioStream* stream_{nullptr};
    SDL_AudioDeviceID device_{0};
    int  sample_rate_{44100};
    bool muted_{false};
    int   volume_level_{8};    // 0..10
    float volume_{0.8f};       // multiplier applied to all play_*
};

}  // namespace linie2
