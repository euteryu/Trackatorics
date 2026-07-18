#include "ds_gfx.h"

#include <cstring>

namespace dsg {

static u16 main_shadow[256 * 192];
u16* fb = main_shadow;
static u16* main_vram = nullptr;
static u8 sub_shadow[256 * 192];
static u16* sub_vram = nullptr;

static int clip_x0 = 0, clip_y0 = 0, clip_x1 = 256, clip_y1 = 192;

void init_video() {
    // Board (main engine) on the physical bottom screen so touch maps to it.
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    int bg = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    main_vram = bgGetGfxPtr(bg);
    lcdMainOnBottom();

    // Top screen: console text on BG0, 8bpp minimap bitmap on BG3 underneath.
    // Bank C is 128 KB: console tiles at 0, console map at 62 KB (mapBase 31),
    // bitmap at 64 KB (mapBase 4 in 16 KB units) — no overlaps.
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    int sbg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    sub_vram = bgGetGfxPtr(sbg);
    consoleInit(nullptr, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0,
                false /*sub engine*/, true);

    // Fixed sub-screen UI palette (player colors come from dsv::init_views).
    set_sub_palette(SP_MAP_BORDER,   6, 6, 9);
    set_sub_palette(SP_MAP_EMPTY,    5, 7, 6);
    set_sub_palette(SP_MAP_TILE,    20, 20, 19);
    set_sub_palette(SP_MAP_BUILDING, 16, 11, 5);
    set_sub_palette(SP_MAP_TERMINAL, 12, 12, 15);
    set_sub_palette(SP_MAP_STOP,    30, 6, 6);
    set_sub_palette(SP_VIEW,        31, 31, 31);
    set_sub_palette(SP_BG,           1, 2, 4);
    set_sub_palette(SP_BG2,          2, 3, 6);
    set_sub_palette(SP_BG3,          3, 4, 9);
    set_sub_palette(SP_FRAME,       11, 13, 18);
    set_sub_palette(SP_PANEL,        3, 4, 8);
    set_sub_palette(SP_PANEL_LT,     7, 9, 15);
    set_sub_palette(SP_PANEL_DK,     2, 2, 5);
    set_sub_palette(SP_SHADOW,       0, 0, 2);
    set_sub_palette(SP_TEXT,        27, 29, 31);
    set_sub_palette(SP_DIM,         13, 15, 20);
    set_sub_palette(SP_GOLD,        31, 26, 8);
    set_sub_palette(SP_GOLD_DK,     18, 14, 4);
    set_sub_palette(SP_GREEN,       10, 28, 12);
    set_sub_palette(SP_RED,         30, 8, 8);
    set_sub_palette(SP_AMBER,       31, 20, 6);
    set_sub_palette(SP_CYAN,        12, 26, 31);

    std::memset(sub_shadow, 0, sizeof(sub_shadow));
    flush_sub();
    flush_main();
}

void flush_main() {
    const u32* src = reinterpret_cast<const u32*>(main_shadow);
    u32* dst = reinterpret_cast<u32*>(main_vram);
    for (int i = 0; i < 256 * 192 / 2; ++i) dst[i] = src[i];
}

void set_clip(int x, int y, int w, int h) {
    clip_x0 = x; clip_y0 = y; clip_x1 = x + w; clip_y1 = y + h;
    if (clip_x0 < 0) clip_x0 = 0;
    if (clip_y0 < 0) clip_y0 = 0;
    if (clip_x1 > 256) clip_x1 = 256;
    if (clip_y1 > 192) clip_y1 = 192;
}

void fill_rect(int x, int y, int w, int h, u16 c) {
    int x0 = x < clip_x0 ? clip_x0 : x;
    int y0 = y < clip_y0 ? clip_y0 : y;
    int x1 = x + w > clip_x1 ? clip_x1 : x + w;
    int y1 = y + h > clip_y1 ? clip_y1 : y + h;
    for (int yy = y0; yy < y1; ++yy) {
        u16* row = fb + yy * 256;
        for (int xx = x0; xx < x1; ++xx) row[xx] = c;
    }
}

void rect_outline(int x, int y, int w, int h, u16 c) {
    fill_rect(x, y, w, 1, c);
    fill_rect(x, y + h - 1, w, 1, c);
    fill_rect(x, y, 1, h, c);
    fill_rect(x + w - 1, y, 1, h, c);
}

void fill_vgrad(int x, int y, int w, int h, int r0, int g0, int b0,
                int r1, int g1, int b1) {
    if (h <= 0) return;
    int div = h > 1 ? h - 1 : 1;
    for (int r = 0; r < h; ++r) {
        u16 c = rgb(r0 + (r1 - r0) * r / div, g0 + (g1 - g0) * r / div,
                    b0 + (b1 - b0) * r / div);
        fill_rect(x, y + r, w, 1, c);
    }
}

// 3 bits per row (MSB = left pixel), 5 rows per glyph.
struct Glyph { char ch; u8 rows[5]; };
static const Glyph kGlyphs[] = {
    {'0', {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'1', {0b010, 0b110, 0b010, 0b010, 0b111}},
    {'2', {0b110, 0b001, 0b010, 0b100, 0b111}},
    {'3', {0b110, 0b001, 0b010, 0b001, 0b110}},
    {'4', {0b101, 0b101, 0b111, 0b001, 0b001}},
    {'5', {0b111, 0b100, 0b110, 0b001, 0b110}},
    {'6', {0b011, 0b100, 0b111, 0b101, 0b111}},
    {'7', {0b111, 0b001, 0b010, 0b010, 0b010}},
    {'8', {0b111, 0b101, 0b111, 0b101, 0b111}},
    {'9', {0b111, 0b101, 0b111, 0b001, 0b110}},
    {'A', {0b010, 0b101, 0b111, 0b101, 0b101}},
    {'B', {0b110, 0b101, 0b110, 0b101, 0b110}},
    {'C', {0b011, 0b100, 0b100, 0b100, 0b011}},
    {'D', {0b110, 0b101, 0b101, 0b101, 0b110}},
    {'E', {0b111, 0b100, 0b110, 0b100, 0b111}},
    {'F', {0b111, 0b100, 0b110, 0b100, 0b100}},
    {'G', {0b011, 0b100, 0b101, 0b101, 0b011}},
    {'H', {0b101, 0b101, 0b111, 0b101, 0b101}},
    {'I', {0b111, 0b010, 0b010, 0b010, 0b111}},
    {'J', {0b011, 0b001, 0b001, 0b101, 0b010}},
    {'K', {0b101, 0b101, 0b110, 0b101, 0b101}},
    {'L', {0b100, 0b100, 0b100, 0b100, 0b111}},
    {'M', {0b101, 0b111, 0b111, 0b101, 0b101}},
    {'N', {0b101, 0b111, 0b101, 0b101, 0b101}},
    {'O', {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'P', {0b110, 0b101, 0b110, 0b100, 0b100}},
    {'Q', {0b111, 0b101, 0b101, 0b111, 0b001}},
    {'R', {0b110, 0b101, 0b110, 0b101, 0b101}},
    {'S', {0b011, 0b100, 0b010, 0b001, 0b110}},
    {'T', {0b111, 0b010, 0b010, 0b010, 0b010}},
    {'U', {0b101, 0b101, 0b101, 0b101, 0b111}},
    {'V', {0b101, 0b101, 0b101, 0b101, 0b010}},
    {'W', {0b101, 0b101, 0b111, 0b111, 0b101}},
    {'X', {0b101, 0b101, 0b010, 0b101, 0b101}},
    {'Y', {0b101, 0b101, 0b010, 0b010, 0b010}},
    {'Z', {0b111, 0b001, 0b010, 0b100, 0b111}},
    {'?', {0b110, 0b001, 0b010, 0b000, 0b010}},
    {'.', {0b000, 0b000, 0b000, 0b000, 0b010}},
    {'-', {0b000, 0b000, 0b111, 0b000, 0b000}},
    {'/', {0b001, 0b001, 0b010, 0b100, 0b100}},
    {':', {0b000, 0b010, 0b000, 0b010, 0b000}},
};

static const Glyph* find_glyph(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');  // uppercase only
    for (const auto& gl : kGlyphs)
        if (gl.ch == ch) return &gl;
    return nullptr;
}

void draw_glyph(int x, int y, char ch, u16 c, int scale) {
    const Glyph* g = find_glyph(ch);
    if (!g) return;
    for (int r = 0; r < 5; ++r)
        for (int b = 0; b < 3; ++b)
            if ((g->rows[r] >> (2 - b)) & 1)
                fill_rect(x + b * scale, y + r * scale, scale, scale, c);
}

int text_width(const char* s, int scale) {
    int n = 0;
    for (const char* p = s; *p; ++p) ++n;
    return n > 0 ? n * 4 * scale - scale : 0;  // 3px glyph + 1px gap, no trailing gap
}

void draw_text(int x, int y, const char* s, u16 c, int scale) {
    for (const char* p = s; *p; ++p, x += 4 * scale)
        if (*p != ' ') draw_glyph(x, y, *p, c, scale);
}

void draw_text_sh(int x, int y, const char* s, u16 c, u16 sh, int scale) {
    int off = scale >= 3 ? 2 : 1;
    draw_text(x + off, y + off, s, sh, scale);
    draw_text(x, y, s, c, scale);
}

void fill_bevel(int x, int y, int w, int h, u16 base, u16 lt, u16 dk) {
    fill_rect(x, y, w, h, base);
    fill_rect(x, y, w, 1, lt);
    fill_rect(x, y, 1, h, lt);
    fill_rect(x, y + h - 1, w, 1, dk);
    fill_rect(x + w - 1, y, 1, h, dk);
}

void draw_button(int x, int y, int w, int h, const char* label, bool hot,
                 bool enabled) {
    // Gradient endpoints + edge colors per state.
    int r0, g0, b0, r1, g1, b1;
    u16 edge_lt, edge_dk;
    if (!enabled)  { r0 = 7;  g0 = 8;  b0 = 10; r1 = 4;  g1 = 5;  b1 = 7;
                     edge_lt = rgb(10, 11, 13); edge_dk = rgb(2, 3, 4); }
    else if (hot)  { r0 = 10; g0 = 20; b0 = 29; r1 = 4;  g1 = 10; b1 = 17;
                     edge_lt = rgb(18, 28, 31); edge_dk = rgb(2, 6, 10); }
    else           { r0 = 13; g0 = 15; b0 = 20; r1 = 5;  g1 = 7;  b1 = 10;
                     edge_lt = rgb(18, 20, 25); edge_dk = rgb(2, 3, 5); }

    // Soft drop shadow under the body.
    fill_rect(x + 2, y + h, w - 3, 1, rgb(1, 1, 2));
    // Chamfered gradient body (corners cut for a rounded read).
    int div = h > 1 ? h - 1 : 1;
    for (int r = 0; r < h; ++r) {
        int in = (r == 0 || r == h - 1) ? 2 : (r == 1 || r == h - 2) ? 1 : 0;
        u16 c = rgb(r0 + (r1 - r0) * r / div, g0 + (g1 - g0) * r / div,
                    b0 + (b1 - b0) * r / div);
        fill_rect(x + in, y + r, w - 2 * in, 1, c);
    }
    // Edges: light top + glass line, dark bottom.
    fill_rect(x + 2, y, w - 4, 1, edge_lt);
    fill_rect(x + 3, y + 1, w - 6, 1,
              rgb((r0 + 31) / 2, (g0 + 31) / 2, (b0 + 31) / 2));
    fill_rect(x + 2, y + h - 1, w - 4, 1, edge_dk);
    fill_rect(x, y + 2, 1, h - 4, edge_lt);
    fill_rect(x + w - 1, y + 2, 1, h - 4, edge_dk);
    if (hot) {
        // Glow ring just outside the chamfer.
        u16 gl = rgb(22, 30, 31);
        fill_rect(x + 2, y - 1, w - 4, 1, gl);
        fill_rect(x + 2, y + h, w - 4, 1, gl);
        fill_rect(x - 1, y + 2, 1, h - 4, gl);
        fill_rect(x + w, y + 2, 1, h - 4, gl);
    }

    int scale = 2;
    if (text_width(label, scale) > w - 4) scale = 1;
    int tw = text_width(label, scale);
    u16 tc = enabled ? (hot ? rgb(31, 31, 31) : rgb(27, 29, 31)) : rgb(13, 14, 16);
    draw_text_sh(x + (w - tw) / 2, y + (h - 5 * scale) / 2, label, tc,
                 rgb(1, 2, 3), scale);
}

void sub_px(int x, int y, u8 pal_idx) {
    if (x < 0 || x >= 256 || y < 0 || y >= 192) return;
    sub_shadow[y * 256 + x] = pal_idx;
}

void sub_fill(int x, int y, int w, int h, u8 pal_idx) {
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx) sub_px(xx, yy, pal_idx);
}

void sub_outline(int x, int y, int w, int h, u8 pal_idx) {
    sub_fill(x, y, w, 1, pal_idx);
    sub_fill(x, y + h - 1, w, 1, pal_idx);
    sub_fill(x, y, 1, h, pal_idx);
    sub_fill(x + w - 1, y, 1, h, pal_idx);
}

void sub_glyph(int x, int y, char ch, u8 pal_idx, int scale) {
    const Glyph* g = find_glyph(ch);
    if (!g) return;
    for (int r = 0; r < 5; ++r)
        for (int b = 0; b < 3; ++b)
            if ((g->rows[r] >> (2 - b)) & 1)
                sub_fill(x + b * scale, y + r * scale, scale, scale, pal_idx);
}

void sub_text(int x, int y, const char* s, u8 pal_idx, int scale) {
    for (const char* p = s; *p; ++p, x += 4 * scale)
        if (*p != ' ') sub_glyph(x, y, *p, pal_idx, scale);
}

void sub_text_sh(int x, int y, const char* s, u8 pal_idx, u8 sh, int scale) {
    int off = scale >= 3 ? 2 : 1;
    sub_text(x + off, y + off, s, sh, scale);
    sub_text(x, y, s, pal_idx, scale);
}

void set_sub_palette(int idx, int r, int g, int b) {
    BG_PALETTE_SUB[idx] = RGB15(r, g, b);
}

void flush_sub() {
    // Copy the shadow canvas to VRAM in 16-bit units (byte writes to VRAM
    // are dropped by the hardware).
    const u16* src = reinterpret_cast<const u16*>(sub_shadow);
    for (int i = 0; i < 256 * 192 / 2; ++i) sub_vram[i] = src[i];
}

}  // namespace dsg
