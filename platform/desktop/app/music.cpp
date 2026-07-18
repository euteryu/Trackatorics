#include "app/music.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>
#include <vector>

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO   // files are loaded through SDL, decoded from memory
#include "dr_mp3.h"

namespace linie2 {

namespace {

constexpr float kFadeSec = 1.0f;

constexpr const char* kTrackFiles[] = {
    "assets/music/menu.mp3",              // MusicTrack::Menu
    "assets/music/gameplay_laying.mp3",   // MusicTrack::Laying
    "assets/music/gameplay_driving.mp3",  // MusicTrack::Driving
    "assets/music/pause.mp3",             // MusicTrack::Pause
};
constexpr int kTrackCount = 4;

// MusicTrack::Menu.. → 0..3; None → -1.
int track_index(MusicTrack t) { return (int)t - 1; }

}  // namespace

struct Music::Impl {
    struct Track {
        std::vector<Uint8> bytes;          // compressed mp3, kept for streaming
        drmp3 dec{};
        bool dec_ok{false};
        SDL_AudioStream* stream{nullptr};
        float gain{0.0f};                  // current fade gain 0..1
        float target{0.0f};                // fade destination 0 or 1
        bool  resumed{false};              // logical device currently running
    };

    Track tracks[kTrackCount];
    MusicTrack current{MusicTrack::None};
    float master{0.8f};                    // volume_level 8 default, like Audio
    bool  muted{false};

    // Pull callback (audio thread). The decoder is touched only here once the
    // stream's device is resumed; the main thread only flips gains and
    // pause/resume, so no extra locking is needed.
    static void SDLCALL pull_cb(void* userdata, SDL_AudioStream* stream,
                                int additional_amount, int /*total_amount*/) {
        Track* t = static_cast<Track*>(userdata);
        if (!t->dec_ok || additional_amount <= 0) return;
        const int frame_bytes = (int)sizeof(float) * (int)t->dec.channels;
        int frames_needed = (additional_amount + frame_bytes - 1) / frame_bytes;
        float buf[4096];
        const int chunk_frames = (int)(sizeof(buf) / sizeof(float)) / (int)t->dec.channels;
        while (frames_needed > 0) {
            int ask = std::min(frames_needed, chunk_frames);
            drmp3_uint64 got = drmp3_read_pcm_frames_f32(&t->dec, (drmp3_uint64)ask, buf);
            if (got == 0) {
                // End of file — loop.
                if (!drmp3_seek_to_pcm_frame(&t->dec, 0)) break;
                got = drmp3_read_pcm_frames_f32(&t->dec, (drmp3_uint64)ask, buf);
                if (got == 0) break;
            }
            SDL_PutAudioStreamData(stream, buf, (int)got * frame_bytes);
            frames_needed -= (int)got;
        }
    }

    bool load_track(Track& t, const char* rel_path) {
        // Try relative to cwd first (how fonts load), then next to the exe.
        size_t size = 0;
        void* data = SDL_LoadFile(rel_path, &size);
        if (!data) {
            const char* base = SDL_GetBasePath();
            if (base) {
                std::string full = std::string(base) + rel_path;
                data = SDL_LoadFile(full.c_str(), &size);
            }
        }
        if (!data) return false;
        t.bytes.assign((Uint8*)data, (Uint8*)data + size);
        SDL_free(data);

        if (!drmp3_init_memory(&t.dec, t.bytes.data(), t.bytes.size(), nullptr))
            return false;
        t.dec_ok = true;

        SDL_AudioSpec spec{};
        spec.format   = SDL_AUDIO_F32;
        spec.channels = (int)t.dec.channels;
        spec.freq     = (int)t.dec.sampleRate;
        t.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                             &spec, pull_cb, &t);
        if (!t.stream) {
            drmp3_uninit(&t.dec);
            t.dec_ok = false;
            return false;
        }
        SDL_SetAudioStreamGain(t.stream, 0.0f);
        // Device stream starts paused — resumed on first fade-in.
        return true;
    }

    void apply_gain(Track& t) {
        if (!t.stream) return;
        SDL_SetAudioStreamGain(t.stream, muted ? 0.0f : t.gain * master);
    }
};

Music::Music() : impl_(std::make_unique<Impl>()) {}
Music::~Music() { shutdown(); }

bool Music::init() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    bool any = false;
    for (int i = 0; i < kTrackCount; ++i)
        any |= impl_->load_track(impl_->tracks[i], kTrackFiles[i]);
    return any;
}

void Music::shutdown() {
    for (auto& t : impl_->tracks) {
        if (t.stream) {
            SDL_DestroyAudioStream(t.stream);  // also closes the logical device
            t.stream = nullptr;
        }
        if (t.dec_ok) {
            drmp3_uninit(&t.dec);
            t.dec_ok = false;
        }
    }
}

void Music::set_track(MusicTrack t) {
    if (t == impl_->current) return;
    impl_->current = t;
    int want = track_index(t);
    for (int i = 0; i < kTrackCount; ++i) {
        Impl::Track& tr = impl_->tracks[i];
        tr.target = (i == want) ? 1.0f : 0.0f;
        if (i == want && tr.stream && !tr.resumed) {
            SDL_ResumeAudioStreamDevice(tr.stream);
            tr.resumed = true;
        }
    }
}

void Music::update(float dt) {
    float step = dt / kFadeSec;
    for (auto& t : impl_->tracks) {
        if (!t.stream) continue;
        if (t.gain < t.target)      t.gain = std::min(t.target, t.gain + step);
        else if (t.gain > t.target) t.gain = std::max(t.target, t.gain - step);
        impl_->apply_gain(t);
        // Fully faded out — stop pulling (track holds its position for later).
        if (t.resumed && t.gain <= 0.0f && t.target <= 0.0f) {
            SDL_PauseAudioStreamDevice(t.stream);
            t.resumed = false;
        }
    }
}

void Music::set_volume_level(int v) {
    v = std::clamp(v, 0, 10);
    impl_->master = v * 0.10f;
}

void Music::set_muted(bool m) { impl_->muted = m; }

}  // namespace linie2
