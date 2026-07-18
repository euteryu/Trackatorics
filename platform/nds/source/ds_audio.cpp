#include "ds_audio.h"

#include <maxmod9.h>
#include <nds.h>

#include "soundbank.h"
#include "soundbank_bin.h"

namespace dsa {

// Module volume, 0..1024. Modules are mixed on the ARM7; keep headroom so
// the PSG SFX cut through.
static constexpr int kMusicVol = 640;

static bool muted = false;
static bool music_paused = false;

// ── Music: maxmod tracker modules ───────────────────────────────────────
static constexpr u32 kNoModule = 0xFFFFFFFFu;
static u32 cur_module = kNoModule;

static u32 module_for(Track t) {
    switch (t) {
        case Track::Menu:    return MOD_MUSIC_MENU;
        case Track::Laying:
        case Track::Driving: return MOD_MUSIC_CLASSIC;
        case Track::Economy: return MOD_MUSIC_ECONOMY;
        case Track::None:    break;
    }
    return kNoModule;
}

void set_track(Track t) {
    u32 m = module_for(t);
    if (m == cur_module) return;
    if (cur_module != kNoModule) mmStop();
    cur_module = m;
    music_paused = false;  // a fresh module always starts audible
    if (m != kNoModule) mmStart(m, MM_PLAY_LOOP);
}

void set_music_paused(bool p) {
    if (p == music_paused || cur_module == kNoModule) return;
    music_paused = p;
    if (p) mmPause();
    else   mmResume();
}

// ── One-shot SFX: tiny scripts of (freq, vol, frames) on one PSG channel ─
struct SfxStep { u16 freq; u8 vol; u8 frames; u8 duty; };
static SfxStep sfx_script[4];
static int sfx_ch = -1, sfx_len = 0, sfx_idx = 0, sfx_timer = 0;

static void sfx_stop() {
    if (sfx_ch >= 0) { soundKill(sfx_ch); sfx_ch = -1; }
    sfx_len = 0;
}

static void sfx_start_step() {
    const SfxStep& s = sfx_script[sfx_idx];
    sfx_ch = soundPlayPSG((DutyCycle)s.duty, s.freq, muted ? 0 : s.vol, 64);
    sfx_timer = s.frames;
}

void init() {
    soundEnable();
    mmInitDefaultMem((mm_addr)soundbank_bin);
    mmLoad(MOD_MUSIC_MENU);
    mmLoad(MOD_MUSIC_CLASSIC);
    mmLoad(MOD_MUSIC_ECONOMY);
    mmSetModuleVolume(kMusicVol);
}

bool toggle_mute() {
    muted = !muted;
    mmSetModuleVolume(muted ? 0 : kMusicVol);
    if (muted) sfx_stop();
    return muted;
}

void update() {
    if (sfx_len > 0 && --sfx_timer <= 0) {
        if (sfx_ch >= 0) { soundKill(sfx_ch); sfx_ch = -1; }
        if (++sfx_idx < sfx_len) sfx_start_step();
        else sfx_len = 0;
    }
}

void sfx(Sfx s) {
    if (muted) return;
    sfx_stop();
    auto put = [&](int i, u16 f, u8 v, u8 fr, u8 duty) {
        sfx_script[i] = {f, v, fr, duty};
    };
    switch (s) {
        case Sfx::Click:    put(0, 1047, 18, 2, DutyCycle_50); sfx_len = 1; break;
        case Sfx::Place:    put(0, 262, 24, 3, DutyCycle_50);
                            put(1, 196, 16, 3, DutyCycle_50); sfx_len = 2; break;
        case Sfx::Exchange: put(0, 330, 20, 3, DutyCycle_50);
                            put(1, 440, 20, 3, DutyCycle_50); sfx_len = 2; break;
        case Sfx::Invalid:  put(0, 330, 20, 4, DutyCycle_50);
                            put(1, 262, 16, 5, DutyCycle_50); sfx_len = 2; break;
        case Sfx::Undo:     put(0, 440, 18, 3, DutyCycle_50);
                            put(1, 330, 14, 3, DutyCycle_50); sfx_len = 2; break;
        case Sfx::EndTurn:  put(0, 523, 18, 3, DutyCycle_50);
                            put(1, 392, 14, 4, DutyCycle_50); sfx_len = 2; break;
        case Sfx::DieTick:  put(0, 660, 12, 2, DutyCycle_50); sfx_len = 1; break;
        case Sfx::DieLand:  put(0, 880, 24, 3, DutyCycle_50);
                            put(1, 1319, 20, 5, DutyCycle_50); sfx_len = 2; break;
        case Sfx::Start:    put(0, 392, 22, 5, DutyCycle_50);
                            put(1, 523, 22, 5, DutyCycle_50);
                            put(2, 659, 22, 8, DutyCycle_50); sfx_len = 3; break;
        case Sfx::Pause:    put(0, 262, 16, 4, DutyCycle_50); sfx_len = 1; break;
        case Sfx::Win:      put(0, 523, 24, 5, DutyCycle_50);
                            put(1, 659, 24, 5, DutyCycle_50);
                            put(2, 784, 24, 5, DutyCycle_50);
                            put(3, 1047, 26, 12, DutyCycle_50); sfx_len = 4; break;
    }
    sfx_idx = 0;
    sfx_start_step();
}

}  // namespace dsa
