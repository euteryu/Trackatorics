#include "ds_menu.h"

#include <cstdio>
#include <cstring>

#include "ds_gfx.h"
#include "ds_views.h"

using namespace linie2;

namespace dsm {

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

const char* diff_name(int d) {
    static const char* n[] = {"EASY", "NORMAL", "HARD", "EXPERT"};
    return n[clampi(d, 0, 3)];
}
const char* mode_name(int m) { return m == 1 ? "ECONOMY" : "CLASSIC"; }
bool mode_playable(int m) { return m == 0; }  // Economy UI not built yet

void build_config(const Setup& s, GameConfig& cfg) {
    cfg.numPlayers   = s.players;
    cfg.numAI        = clampi(s.ai, 0, s.players);
    cfg.aiDifficulty = s.difficulty;
    cfg.gameMode     = GameMode::Classic;  // Economy is a menu placeholder
    cfg.enableMarket = false;
}

void change_row(Setup& s, int row, int dir) {
    switch (row) {
        case ROW_PLAYERS:
            s.players = clampi(s.players + dir, 2, 4);
            if (s.ai > s.players) s.ai = s.players;
            break;
        case ROW_AI:   s.ai = clampi(s.ai + dir, 0, s.players); break;
        case ROW_DIFF: s.difficulty = clampi(s.difficulty + dir, 0, 3); break;
        case ROW_MODE: s.mode = clampi(s.mode + dir, 0, 1); break;
        default: break;
    }
}

// ── Layout constants (draw + hit-test share these) ──────────────────────
static constexpr int kRowY0 = 44, kRowStep = 22;
static inline int row_y(int r) { return kRowY0 + r * kRowStep; }
static constexpr int kLArrowX = 138, kRArrowX = 234, kArrowW = 16, kArrowH = 16;
static constexpr int kValCenter = 194;
static constexpr int kValBoxX = 156, kValBoxW = 76;
static constexpr int kStartX = 78, kStartY = 134, kStartW = 100, kStartH = 22;

// Solid triangle, dir<0 points left, dir>0 points right.
static void tri(int x, int y, int w, int h, int dir, u16 c) {
    int mid = (h - 1) / 2;
    for (int r = 0; r < h; ++r) {
        int dist = r > mid ? r - mid : mid - r;
        int width = w - (mid ? w * dist / mid : 0);
        if (width < 1) width = 1;
        if (dir > 0) dsg::fill_rect(x, y + r, width, 1, c);
        else         dsg::fill_rect(x + w - width, y + r, width, 1, c);
    }
}

// ── 50% stipple dim over the whole bottom screen (fake alpha) ───────────
static void dim_screen() {
    dsg::set_clip(0, 0, 256, 192);
    for (int y = 0; y < 192; ++y)
        for (int x = (y & 1); x < 256; x += 2)
            dsg::fill_rect(x, y, 1, 1, dsg::rgb(1, 1, 3));
}

// Overlay panel: cast shadow + gradient body + double outline.
static void panel(int x, int y, int w, int h) {
    dsg::fill_rect(x + 3, y + 4, w, h, dsg::rgb(0, 0, 1));
    dsg::fill_vgrad(x, y, w, h, 8, 10, 16, 3, 4, 8);
    dsg::rect_outline(x, y, w, h, dsg::rgb(17, 21, 28));
    dsg::rect_outline(x + 1, y + 1, w - 2, h - 2, dsg::rgb(5, 7, 12));
}

static void centered(int y, const char* s, u16 c, int scale) {
    dsg::draw_text_sh((256 - dsg::text_width(s, scale)) / 2, y, s, c,
                      dsg::rgb(1, 1, 3), scale);
}

// ── Animated night-depot backdrop (menu) ────────────────────────────────
// Sky with twinkling stars above, station platform + rails below, and an
// ambient tram rolling across under a catenary wire.
static void draw_tram(int tx, unsigned anim) {
    const int w = 52, by = 169;  // body top; wheels rest on the rail at 184
    if (tx + w < -12 || tx > 268) return;
    // Pantograph reaching the wire (drawn as a small inverted V + shoe).
    int px = tx + w / 2;
    for (int k = 0; k < 5; ++k) {
        dsg::fill_rect(px - 4 + k, 168 - k, 1, 1, dsg::rgb(9, 9, 11));
        dsg::fill_rect(px + 4 - k, 168 - k, 1, 1, dsg::rgb(9, 9, 11));
    }
    dsg::fill_rect(px - 3, 163, 6, 1, dsg::rgb(12, 12, 14));
    // Chamfered cream body with a red skirt.
    dsg::fill_rect(tx + 1, by, w - 2, 13, dsg::rgb(27, 24, 18));
    dsg::fill_rect(tx, by + 1, w, 11, dsg::rgb(27, 24, 18));
    dsg::fill_rect(tx + 2, by, w - 4, 1, dsg::rgb(11, 11, 12));  // roof
    dsg::fill_rect(tx, by + 9, w, 3, dsg::rgb(22, 5, 4));        // skirt
    // Window band: dark glass, most windows lit warm (one flickers).
    dsg::fill_rect(tx + 3, by + 3, w - 6, 5, dsg::rgb(4, 6, 10));
    for (int k = 0; k < 4; ++k) {
        bool lit = ((anim >> 5) + k) % 7 != 0;
        if (lit)
            dsg::fill_rect(tx + 5 + k * 12, by + 4, 8, 3, dsg::rgb(30, 26, 10));
    }
    // Headlight + widening glow cone ahead of the tram.
    dsg::fill_rect(tx + w - 2, by + 6, 2, 2, dsg::rgb(31, 30, 20));
    dsg::fill_rect(tx + w, by + 5, 4, 4, dsg::rgb(14, 13, 7));
    dsg::fill_rect(tx + w + 4, by + 4, 5, 6, dsg::rgb(8, 8, 5));
    dsg::fill_rect(tx + w + 9, by + 3, 6, 8, dsg::rgb(4, 4, 3));
    // Wheels.
    dsg::fill_rect(tx + 7, 181, 4, 3, dsg::rgb(3, 3, 4));
    dsg::fill_rect(tx + w - 11, 181, 4, 3, dsg::rgb(3, 3, 4));
}

static void draw_backdrop(unsigned anim) {
    dsg::set_clip(0, 0, 256, 192);
    // Night sky.
    dsg::fill_vgrad(0, 0, 256, 158, 1, 2, 6, 6, 8, 16);
    // Twinkling stars (deterministic scatter, brightness cycles).
    for (int i = 0; i < 26; ++i) {
        int x = (i * 97 + 13) & 255;
        int y = (i * 53 + 7) % 48;
        int b = 13 + (int)(((anim >> 4) + i) % 4) * 5;
        dsg::fill_rect(x, y, 1, 1, dsg::rgb(b, b, b > 29 ? 31 : b + 2));
    }
    // Platform edge + track bed.
    dsg::fill_rect(0, 158, 256, 1, dsg::rgb(11, 12, 15));
    dsg::fill_rect(0, 159, 256, 1, dsg::rgb(5, 6, 8));
    dsg::fill_vgrad(0, 160, 256, 32, 3, 3, 5, 2, 2, 3);
    // Ballast speckle.
    for (int i = 0; i < 42; ++i)
        dsg::fill_rect((i * 37 + 5) & 255, 163 + (i * 11) % 27, 1, 1,
                       dsg::rgb(5, 5, 6));
    // Catenary wire, rail, sleepers.
    dsg::fill_rect(0, 162, 256, 1, dsg::rgb(7, 8, 10));
    for (int x = 4; x < 256; x += 12)
        dsg::fill_rect(x, 186, 6, 3, dsg::rgb(6, 4, 3));
    dsg::fill_rect(0, 184, 256, 1, dsg::rgb(14, 15, 17));
    dsg::fill_rect(0, 185, 256, 1, dsg::rgb(7, 8, 9));
    // Ambient tram crossing left→right.
    draw_tram((int)((anim / 2) % 328) - 62, anim);
    // Blinking signal at the platform's right end.
    dsg::fill_rect(247, 150, 2, 8, dsg::rgb(6, 6, 7));
    dsg::fill_rect(244, 140, 8, 10, dsg::rgb(3, 3, 4));
    bool go = ((anim >> 6) & 1) == 0;
    dsg::fill_rect(246, 142, 4, 3, go ? dsg::rgb(8, 3, 3) : dsg::rgb(30, 6, 6));
    dsg::fill_rect(246, 146, 4, 3, go ? dsg::rgb(8, 28, 10) : dsg::rgb(3, 8, 4));
}

// ── Main menu ───────────────────────────────────────────────────────────
static void draw_row(const Setup& s, int r, int sel) {
    int y = row_y(r);
    bool on = (r == sel);
    if (on) {
        dsg::fill_vgrad(10, y - 4, 236, kRowStep - 2, 6, 10, 16, 3, 5, 9);
        dsg::fill_rect(10, y - 4, 3, kRowStep - 2, dsg::rgb(28, 22, 6));
        dsg::rect_outline(10, y - 4, 236, kRowStep - 2, dsg::rgb(11, 15, 22));
    }

    const char* label = r == ROW_PLAYERS ? "PLAYERS"
                      : r == ROW_AI      ? "AI"
                      : r == ROW_DIFF    ? "SKILL" : "MODE";
    dsg::draw_text_sh(20, y, label, on ? dsg::rgb(29, 30, 31) : dsg::rgb(19, 21, 25),
                      dsg::rgb(1, 1, 3), 2);

    char val[16];
    if (r == ROW_PLAYERS)   sprintf(val, "%d", s.players);
    else if (r == ROW_AI)   sprintf(val, "%d", s.ai);
    else if (r == ROW_DIFF) strcpy(val, diff_name(s.difficulty));
    else                    strcpy(val, mode_name(s.mode));

    // Inset value plate between the arrows.
    dsg::fill_bevel(kValBoxX, y - 3, kValBoxW, 16, dsg::rgb(2, 3, 6),
                    dsg::rgb(1, 1, 3), dsg::rgb(9, 11, 18));
    bool dim = (r == ROW_MODE && !mode_playable(s.mode));
    u16 vc = dim ? dsg::rgb(20, 14, 6) : dsg::rgb(31, 31, 28);
    dsg::draw_text(kValCenter - dsg::text_width(val, 2) / 2, y, val, vc, 2);

    u16 ac = on ? dsg::rgb(26, 30, 31) : dsg::rgb(14, 19, 24);
    tri(kLArrowX + 1, y, kArrowW, kArrowH, -1, dsg::rgb(1, 1, 3));
    tri(kLArrowX, y - 1, kArrowW, kArrowH, -1, ac);
    tri(kRArrowX + 1, y, kArrowW, kArrowH, +1, dsg::rgb(1, 1, 3));
    tri(kRArrowX, y - 1, kArrowW, kArrowH, +1, ac);
}

void draw_main_menu(const Setup& s, int sel, unsigned anim) {
    draw_backdrop(anim);

    centered(7, "TRACKATORICS", dsg::rgb(31, 26, 8), 3);
    // Flourish rule with diamond finials under the title.
    int tw = dsg::text_width("TRACKATORICS", 3);
    int fx = (256 - tw) / 2;
    dsg::fill_rect(fx, 25, tw, 1, dsg::rgb(18, 14, 4));
    dsg::fill_rect(fx - 4, 24, 3, 3, dsg::rgb(24, 19, 6));
    dsg::fill_rect(fx + tw + 1, 24, 3, 3, dsg::rgb(24, 19, 6));
    centered(30, "TRAM NETWORK TACTICS", dsg::rgb(14, 16, 21), 1);

    for (int r = 0; r < 4; ++r) draw_row(s, r, sel);

    bool can = mode_playable(s.mode);
    dsg::draw_button(kStartX, kStartY, kStartW, kStartH,
                     can ? "START" : "SOON", sel == ROW_START, can);
}

// Sub-canvas helpers for the top screens (art direction matches the bottom
// screen: night sky, gold accents, card panels).
static void sub_centered(int y, const char* s, u8 col, int scale) {
    dsg::sub_text_sh((256 - dsg::text_width(s, scale)) / 2, y, s, col,
                     dsg::SP_SHADOW, scale);
}

static void sub_backdrop_menu() {
    dsg::sub_fill(0, 0, 256, 72, dsg::SP_BG);
    dsg::sub_fill(0, 72, 256, 60, dsg::SP_BG2);
    dsg::sub_fill(0, 132, 256, 60, dsg::SP_BG3);
    for (int x = 0; x < 256; x += 2) {           // dithered band seams
        dsg::sub_px(x + 1, 71, dsg::SP_BG2);
        dsg::sub_px(x, 72, dsg::SP_BG);
        dsg::sub_px(x + 1, 131, dsg::SP_BG3);
        dsg::sub_px(x, 132, dsg::SP_BG2);
    }
    for (int i = 0; i < 28; ++i)
        dsg::sub_px((i * 89 + 31) & 255, (i * 61 + 11) % 120,
                    i % 5 == 0 ? dsg::SP_DIM : dsg::SP_FRAME);
}

static void sub_card_menu(int x, int y, int w, int h) {
    dsg::sub_fill(x + 2, y + h, w, 2, dsg::SP_SHADOW);
    dsg::sub_fill(x, y, w, h, dsg::SP_PANEL);
    dsg::sub_outline(x, y, w, h, dsg::SP_PANEL_LT);
    dsg::sub_fill(x + 1, y + 1, w - 2, h - 2, dsg::SP_PANEL);
    dsg::sub_fill(x + 1, y + 1, w - 2, 1, dsg::SP_PANEL_LT);
}

void draw_main_menu_top(const Setup& s) {
    char buf[40];
    sub_backdrop_menu();

    // Title block with flourish rule + diamond finials.
    sub_centered(14, "TRACKATORICS", dsg::SP_GOLD, 3);
    int tw = dsg::text_width("TRACKATORICS", 3);
    int fx = (256 - tw) / 2;
    dsg::sub_fill(fx, 32, tw, 1, dsg::SP_GOLD_DK);
    dsg::sub_fill(fx - 4, 31, 3, 3, dsg::SP_GOLD);
    dsg::sub_fill(fx + tw + 1, 31, 3, 3, dsg::SP_GOLD);
    sub_centered(38, "TRAM NETWORK TACTICS", dsg::SP_DIM, 1);

    // How-to card.
    sub_card_menu(28, 54, 200, 46);
    dsg::sub_text(36, 59, "HOW TO PLAY", dsg::SP_GOLD_DK, 1);
    dsg::sub_fill(36, 67, 184, 1, dsg::SP_PANEL_LT);
    dsg::sub_text(36, 72, "LAY TRACK BETWEEN YOUR TERMINALS", dsg::SP_TEXT, 1);
    dsg::sub_text(36, 81, "THROUGH YOUR SECRET STOPS - THEN", dsg::SP_TEXT, 1);
    dsg::sub_text(36, 90, "DRIVE YOUR LINE HOME FIRST.", dsg::SP_TEXT, 1);

    // Live setup summary card.
    sub_card_menu(28, 108, 200, 34);
    dsg::sub_text(36, 113, "NEXT DEPARTURE", dsg::SP_GOLD_DK, 1);
    dsg::sub_fill(36, 121, 184, 1, dsg::SP_PANEL_LT);
    sprintf(buf, "%d PLAYERS - %d AI - %s - %s", s.players, s.ai,
            diff_name(s.difficulty), mode_name(s.mode));
    dsg::sub_text(36, 126, buf, dsg::SP_TEXT, 1);
    if (!mode_playable(s.mode))
        dsg::sub_text(36, 135, "ECONOMY LINE OPENS SOON", dsg::SP_AMBER, 1);
    else
        dsg::sub_text(36, 135, "ALL ABOARD - READY TO DEPART", dsg::SP_GREEN, 1);

    // Touch hint with down-pointing arrows.
    sub_centered(154, "SET UP ON THE TOUCH SCREEN BELOW", dsg::SP_DIM, 1);
    for (int k = 0; k < 4; ++k) {
        dsg::sub_fill(67 + k, 162 + k, 8 - 2 * k, 1, dsg::SP_GOLD);
        dsg::sub_fill(181 + k, 162 + k, 8 - 2 * k, 1, dsg::SP_GOLD);
    }

    // Rail motif along the bottom edge (mirrors the bottom screen platform).
    for (int x = 4; x < 256; x += 12)
        dsg::sub_fill(x, 180, 6, 3, dsg::SP_PANEL_LT);
    dsg::sub_fill(0, 176, 256, 1, dsg::SP_FRAME);
    dsg::sub_fill(0, 184, 256, 1, dsg::SP_FRAME);

    dsg::flush_sub();
}

int main_menu_touch(int px, int py, int& dir) {
    dir = 0;
    if (px >= kStartX && px < kStartX + kStartW &&
        py >= kStartY && py < kStartY + kStartH)
        return ROW_START;
    for (int r = 0; r < 4; ++r) {
        int y = row_y(r);
        if (py >= y - 4 && py < y + kRowStep - 4) {
            if (px >= 140) dir = px < kValCenter ? -1 : +1;
            else           dir = 0;
            return r;
        }
    }
    return -1;
}

// ── Pause overlay ───────────────────────────────────────────────────────
static constexpr int kPResumeY = 84, kPQuitY = 118, kPBtnX = 64,
                     kPBtnW = 128, kPBtnH = 26;

void draw_pause(int sel) {
    dim_screen();
    panel(48, 40, 160, 112);
    centered(50, "PAUSED", dsg::rgb(31, 29, 20), 3);
    int tw = dsg::text_width("PAUSED", 3);
    dsg::fill_rect((256 - tw) / 2, 68, tw, 1, dsg::rgb(20, 17, 6));
    dsg::draw_button(kPBtnX, kPResumeY, kPBtnW, kPBtnH, "RESUME", sel == 0, true);
    dsg::draw_button(kPBtnX, kPQuitY, kPBtnW, kPBtnH, "MAIN MENU", sel == 1, true);
}

int pause_touch(int px, int py) {
    if (px >= kPBtnX && px < kPBtnX + kPBtnW) {
        if (py >= kPResumeY && py < kPResumeY + kPBtnH) return PAUSE_RESUME;
        if (py >= kPQuitY && py < kPQuitY + kPBtnH)     return PAUSE_QUIT;
    }
    return PAUSE_NONE;
}

// ── Game-over overlay ───────────────────────────────────────────────────
static constexpr int kGReY = 112, kGMeY = 140, kGBtnX = 64, kGBtnW = 128,
                     kGBtnH = 22;

void draw_game_over(const Game& g, int sel) {
    dim_screen();
    panel(32, 18, 192, 156);
    centered(26, "GAME OVER", dsg::rgb(31, 24, 10), 3);
    int tw = dsg::text_width("GAME OVER", 3);
    dsg::fill_rect((256 - tw) / 2, 44, tw, 1, dsg::rgb(20, 15, 5));

    // Standings: finishers by rank, then DNFs, eliminated players last.
    int n = (int)g.players().size();
    if (n > 6) n = 6;
    int order[6];
    auto key = [&](int i) {
        const Player& p = g.players()[i];
        if (p.finish_rank > 0) return p.finish_rank;
        return p.eliminated ? 90 + p.id : 50 + p.id;
    };
    for (int i = 0; i < n; ++i) order[i] = i;
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && key(order[j]) < key(order[j - 1]); --j) {
            int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }

    static const char* kPlace[] = {"1ST", "2ND", "3RD", "4TH", "5TH", "6TH"};
    for (int i = 0; i < n; ++i) {
        const Player& p = g.players()[order[i]];
        int y = 52 + i * 14;
        if (p.finish_rank == 1)  // winner row: soft gold band
            dsg::fill_vgrad(40, y - 3, 176, 13, 9, 8, 3, 5, 4, 2);
        char rank[4];
        sprintf(rank, "%d.", i + 1);
        dsg::draw_text(46, y, rank, dsg::rgb(18, 20, 24), 1);
        dsg::fill_rect(60, y - 1, 7, 7, dsv::player_color16(p.color_idx));
        dsg::rect_outline(60, y - 1, 7, 7, dsg::rgb(1, 1, 2));
        dsg::draw_text(74, y, p.name.c_str(), dsg::rgb(28, 29, 30), 1);
        const char* st = p.finish_rank > 0 ? kPlace[(p.finish_rank - 1) % 6]
                       : p.eliminated      ? "OUT" : "DNF";
        u16 sc = p.finish_rank == 1 ? dsg::rgb(31, 26, 8)
               : p.finish_rank > 0  ? dsg::rgb(22, 24, 27)
                                    : dsg::rgb(14, 15, 18);
        dsg::draw_text(210 - dsg::text_width(st, 1), y, st, sc, 1);
    }

    dsg::draw_button(kGBtnX, kGReY, kGBtnW, kGBtnH, "REMATCH", sel == 0, true);
    dsg::draw_button(kGBtnX, kGMeY, kGBtnW, kGBtnH, "MAIN MENU", sel == 1, true);
}

int game_over_touch(int px, int py) {
    if (px >= kGBtnX && px < kGBtnX + kGBtnW) {
        if (py >= kGReY && py < kGReY + kGBtnH) return GO_REMATCH;
        if (py >= kGMeY && py < kGMeY + kGBtnH) return GO_MENU;
    }
    return GO_NONE;
}

}  // namespace dsm
