#pragma once
// Low-level DS drawing: screen/VRAM setup, a 16bpp software canvas on the
// bottom (touch) screen, an 8bpp shadow canvas for the top-screen minimap,
// and a 3x5 micro font (digits + building letters) for in-canvas labels.
#include <nds.h>

namespace dsg {

// Main engine → bottom screen: MODE_5 BG3 16bpp bitmap (the board).
// Sub engine → top screen: console text (BG0) over an 8bpp bitmap (BG3).
void init_video();

// Bottom-screen canvas. Stride 256, 16bpp; colors need BIT(15) set.
// Drawing goes to a shadow buffer; flush_main() blits it to VRAM in one go
// (call once per redraw, right after drawing) so repaints never flicker.
extern u16* fb;
void flush_main();

inline u16 rgb(int r, int g, int b) { return RGB15(r, g, b) | BIT(15); }

// Clip rect applied by the drawing helpers below (screen coords).
void set_clip(int x, int y, int w, int h);

void fill_rect(int x, int y, int w, int h, u16 c);
void rect_outline(int x, int y, int w, int h, u16 c);
// Vertical gradient fill; endpoints are RGB15 components (0..31).
void fill_vgrad(int x, int y, int w, int h, int r0, int g0, int b0,
                int r1, int g1, int b1);

// 3x5 micro font, scaled by `scale`. Full A-Z (case-folded), 0-9, . - / : ?
void draw_glyph(int x, int y, char ch, u16 c, int scale);
void draw_text(int x, int y, const char* s, u16 c, int scale);
// Text with a 1px (2px at scale>=3) drop shadow underneath.
void draw_text_sh(int x, int y, const char* s, u16 c, u16 sh, int scale);
int text_width(const char* s, int scale);

// Filled rect with light top/left + dark bottom/right edge (cheap depth).
void fill_bevel(int x, int y, int w, int h, u16 base, u16 lt, u16 dk);
// Labeled button: chamfered gradient body, drop shadow, centered auto-scaled
// text. hot = highlighted, enabled = false renders dimmed.
void draw_button(int x, int y, int w, int h, const char* label, bool hot,
                 bool enabled);

// ── Top screen (sub engine) 8bpp canvas ─────────────────────────────────
// VRAM only accepts 16-bit writes, so drawing goes to a shadow buffer in
// main RAM and flush_sub() copies it out (call after top-screen changes).
void sub_px(int x, int y, u8 pal_idx);
void sub_fill(int x, int y, int w, int h, u8 pal_idx);
void sub_outline(int x, int y, int w, int h, u8 pal_idx);
// Micro font on the sub canvas (same 3x5 glyph set as the bottom screen).
void sub_glyph(int x, int y, char ch, u8 pal_idx, int scale);
void sub_text(int x, int y, const char* s, u8 pal_idx, int scale);
void sub_text_sh(int x, int y, const char* s, u8 pal_idx, u8 sh, int scale);
void set_sub_palette(int idx, int r, int g, int b);  // RGB15 components
void flush_sub();

// Shared sub-screen palette indices. The fixed UI/minimap entries are set by
// init_video(); SP_CAR0..SP_CAR0+5 (player colors) by dsv::init_views().
enum : u8 {
    SP_CLEAR = 0,
    // Minimap cells.
    SP_MAP_BORDER, SP_MAP_EMPTY, SP_MAP_TILE, SP_MAP_BUILDING,
    SP_MAP_TERMINAL, SP_MAP_STOP, SP_VIEW,
    // Chrome: backdrop ramp, panels, text, accents.
    SP_BG, SP_BG2, SP_BG3, SP_FRAME,
    SP_PANEL, SP_PANEL_LT, SP_PANEL_DK, SP_SHADOW,
    SP_TEXT, SP_DIM, SP_GOLD, SP_GOLD_DK,
    SP_GREEN, SP_RED, SP_AMBER, SP_CYAN,
    SP_CAR0  // ..SP_CAR0+5 = player colors
};

}  // namespace dsg
