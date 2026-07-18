#pragma once
// Audio for the DS port. Music = tracker modules (platform/nds/audio/*,
// maxmod soundbank compiled into the ROM): menu theme, Classic gameplay
// theme (laying AND driving share it), Economy gameplay theme (wired now,
// used once Economy mode ships). SFX = PSG one-shot square-wave scripts (no
// sampled SFX yet). Not compiled into the desktop preview harness.

namespace dsa {

// Laying/Driving both map to the Classic gameplay module (one track for the
// whole match, per design); Economy is for the future DS Economy mode.
enum class Track { None, Menu, Laying, Driving, Economy };

enum class Sfx {
    Click,     // UI tap / selection
    Place,     // tile placed
    Exchange,  // tile exchanged
    Invalid,   // rejected action
    Undo,      // action unstaged
    EndTurn,   // turn handed over
    DieTick,   // die tumble face change
    DieLand,   // die settled
    Start,     // departure jingle (game launch / rematch)
    Pause,     // pause opened
    Win,       // game over fanfare
};

void init();                     // call once after dsg::init_video()
void update();                   // call once per frame (vblank)
void set_track(Track t);         // switch music; no-op if same module
void set_music_paused(bool p);   // pause overlay: hold the module silently
void sfx(Sfx s);
bool toggle_mute();              // returns true if now muted

}  // namespace dsa
