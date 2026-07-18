// Desktop harness: runs a few AI turns, renders both DS screens through the
// real ds_gfx/ds_views code (against the local nds.h stub), dumps BMPs.
// Build (MinGW, from this dir; build the desktop project first for the lib):
//   g++ -std=c++20 -O1 -I . -I ../../../src -I ../include harness.cpp \
//       ../source/ds_gfx.cpp ../source/ds_views.cpp ../source/ds_menu.cpp \
//       ../../../build/liblinie2_core.a -o preview.exe
// Then: ./preview.exe 40   and   powershell -File topng.ps1   for 2x PNGs.
#include <cstdio>
#include <random>

#include "ai/heuristic_ai.hpp"
#include "core/game.hpp"
#include "ds_gfx.h"
#include "ds_menu.h"
#include "ds_views.h"

using namespace linie2;

static void write_bmp(const char* path, int w, int h,
                      void (*px)(int, int, int&, int&, int&)) {
    FILE* f = fopen(path, "wb");
    int row = ((w * 3 + 3) / 4) * 4;
    int data = row * h;
    unsigned char hdr[54] = {'B', 'M'};
    auto put32 = [&](int off, unsigned v) {
        hdr[off] = v & 255; hdr[off + 1] = (v >> 8) & 255;
        hdr[off + 2] = (v >> 16) & 255; hdr[off + 3] = (v >> 24) & 255;
    };
    put32(2, 54 + data); put32(10, 54); put32(14, 40);
    put32(18, w); put32(22, h);
    hdr[26] = 1; hdr[28] = 24;
    put32(34, data);
    fwrite(hdr, 1, 54, f);
    for (int y = h - 1; y >= 0; --y) {
        for (int x = 0; x < w; ++x) {
            int r, g, b;
            px(x, y, r, g, b);
            unsigned char p[3] = {(unsigned char)b, (unsigned char)g,
                                  (unsigned char)r};
            fwrite(p, 1, 3, f);
        }
        for (int p = w * 3; p < row; ++p) fputc(0, f);
    }
    fclose(f);
}

static void main_px(int x, int y, int& r, int& g, int& b) {
    u16 c = FAKE_MAIN_VRAM[y * 256 + x];
    r = (c & 31) << 3; g = ((c >> 5) & 31) << 3; b = ((c >> 10) & 31) << 3;
}

static void sub_px8(int x, int y, int& r, int& g, int& b) {
    const u8* shadow = reinterpret_cast<const u8*>(FAKE_SUB_VRAM);
    u16 c = BG_PALETTE_SUB[shadow[y * 256 + x]];
    r = (c & 31) << 3; g = ((c >> 5) & 31) << 3; b = ((c >> 10) & 31) << 3;
}

int main(int argc, char** argv) {
    int turns = argc > 1 ? atoi(argv[1]) : 30;

    dsg::init_video();

    GameConfig cfg;
    cfg.numPlayers = 2;
    cfg.numAI = 1;  // player 1 "human" is driven by the AI below anyway
    cfg.aiDifficulty = 1;
    cfg.seed = 0xC0FFEE;
    Game g = Game::create(cfg);
    std::mt19937_64 rng(cfg.seed);

    for (int t = 0; t < turns && g.phase() != GamePhase::GameOver; ++t) {
        const Player& p = g.active_player();
        if (p.state == PlayerState::LayingTrack) {
            while (g.actions_left() > 0) {
                AIDecision d = pick_ai_move(g, difficulty_from_int(1), rng(), 1500);
                bool ok = false;
                if (d.kind == AIDecision::Kind::Place)
                    ok = g.try_place(d.handIndex, d.rotation, d.coord).ok;
                else if (d.kind == AIDecision::Kind::Exchange)
                    ok = g.try_exchange(d.handIndex, d.rotation, d.coord).ok;
                if (!ok) break;
            }
            g.end_turn();
        } else if (p.state == PlayerState::Driving) {
            g.drive(g.roll_die());
            if (g.phase() != GamePhase::GameOver) g.end_turn();
        } else {
            g.end_turn();
        }
    }

    dsv::init_views(g);
    dsv::View v;
    dsv::scroll_to(v, Coord{7, 7});
    v.cursor = Coord{6, 6};

    dsv::draw_bottom(g, v);
    dsg::flush_main();
    dsv::draw_hud(g, v, "welcome aboard");
    write_bmp("bottom_zoom.bmp", 256, 192, main_px);
    write_bmp("top_hud.bmp", 256, 192, sub_px8);

    v.overview = true;
    dsv::draw_bottom(g, v);
    dsg::flush_main();
    dsv::draw_hud(g, v, "overview");
    write_bmp("bottom_over.bmp", 256, 192, main_px);

    // Grab-mode gameplay (tool button highlighted).
    v.overview = false;
    v.pan_mode = true;
    dsv::draw_bottom(g, v);
    dsg::flush_main();
    write_bmp("bottom_grab.bmp", 256, 192, main_px);

    // Settled die overlay (result ring visible).
    v.pan_mode = false;
    dsv::draw_bottom(g, v);
    dsv::draw_die_overlay(v, DieFace::N3, 40, true);
    dsg::flush_main();
    write_bmp("roll.bmp", 256, 192, main_px);

    // Dev tools: FAST+LENS tabs lit, AI heatmap over the board.
    if (g.phase() == GamePhase::LayingTrack) {
        v.fast_ai = v.ai_lens = true;
        auto lens = explain_ai_moves(g, Difficulty::Normal, 1500);
        dsv::draw_bottom(g, v);
        dsv::draw_ai_lens(v, lens.data(), (int)lens.size());
        dsg::flush_main();
        write_bmp("lens.bmp", 256, 192, main_px);
        v.fast_ai = v.ai_lens = false;
    }

    // Main menu (bottom screen). anim=200 puts the ambient tram mid-screen.
    dsm::Setup setup;
    setup.players = 3; setup.ai = 2; setup.difficulty = 2; setup.mode = 0;
    dsm::draw_main_menu(setup, dsm::ROW_DIFF, 200);
    dsg::flush_main();
    dsm::draw_main_menu_top(setup);
    write_bmp("menu.bmp", 256, 192, main_px);
    write_bmp("top_menu.bmp", 256, 192, sub_px8);

    // Menu with Economy (placeholder) selected → START shows SOON.
    setup.mode = 1;
    dsm::draw_main_menu(setup, dsm::ROW_MODE, 200);
    dsg::flush_main();
    write_bmp("menu_economy.bmp", 256, 192, main_px);

    // Pause overlay over the board.
    v.pan_mode = false;
    dsv::draw_bottom(g, v);
    dsm::draw_pause(0);
    dsg::flush_main();
    write_bmp("pause.bmp", 256, 192, main_px);

    // Game-over standings overlay (whatever state the sim reached).
    dsv::draw_bottom(g, v);
    dsm::draw_game_over(g, 0);
    dsg::flush_main();
    write_bmp("gameover.bmp", 256, 192, main_px);

    printf("done, %d turns simulated, phase %d\n", g.turn_count(),
           (int)g.phase());
    return 0;
}
