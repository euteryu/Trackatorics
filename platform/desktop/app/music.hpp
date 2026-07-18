#pragma once
#include <memory>

namespace linie2 {

// Which background track should be playing. Selected by the active scene;
// transitions crossfade (~1 s) and paused tracks resume where they left off.
enum class MusicTrack { None, Menu, Laying, Driving, Pause };

// Streaming MP3 background-music player on top of SDL3 audio. Each track gets
// its own logical device stream fed by a pull callback that decodes with
// dr_mp3 (third_party/dr_mp3.h) — no extra DLLs. Tracks loop seamlessly.
// Missing files degrade to silence, never to an error.
class Music {
public:
    Music();
    ~Music();
    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;

    bool init();       // load assets/music/*.mp3, prepare streams (all silent)
    void shutdown();

    // Crossfades from the current track. No-op when already playing t.
    void set_track(MusicTrack t);

    // Ramp fades and apply gains — call once per frame.
    void update(float dt);

    // Mirrors Audio's 0..10 volume setting and mute flag.
    void set_volume_level(int v);
    void set_muted(bool m);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace linie2
