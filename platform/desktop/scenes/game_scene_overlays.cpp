#include "scenes/game_scene.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "app/application.hpp"
#include "core/mode/first_class_mode.hpp"
#include "core/rules.hpp"
#include "render/theme.hpp"
#include "render/tile_renderer.hpp"
#include "scenes/main_menu_scene.hpp"

namespace linie2 {

void GameScene::rebuild_pause_buttons_(Application& app) {
    pause_buttons_.clear();
    int sw = app.renderer().width();
    int sh = app.renderer().height();
    float bw = 380.0f, bh = 50.0f, gap = 9.0f;
    float cx = sw * 0.5f - bw * 0.5f;
    float panel_h = 56.0f + kPauseButtonCount * (bh + gap) - gap + 44.0f;
    float y = sh * 0.5f - panel_h * 0.5f + 56.0f + 10.0f;

    auto add = [&](const std::string& label, ButtonStyle style, std::function<void()> fn) {
        Button b{};
        b.rect = {cx, y, bw, bh};
        b.label = label;
        b.style = style;
        b.on_click = std::move(fn);
        pause_buttons_.push_back(b);
        y += bh + gap;
    };
    add("Resume Journey",     ButtonStyle::Primary, [this]() { paused_ = false; });
    add("Conductor's Manual  [H]", ButtonStyle::Normal, [this]() {
        show_help_ = true;
        help_scroll_ = 0.0f;
    });
    add("Toggle 3D View",     ButtonStyle::Normal,  [this]() {
        view_target_ = (view_target_ == ViewMode::TopDown) ? ViewMode::Iso : ViewMode::TopDown;
    });
    add("Restart Game",       ButtonStyle::Normal,  [this]() {
        sync_ai_future_();
        cfg_.seed = (std::uint64_t)SDL_GetTicksNS();
        game_ = Game::create(cfg_);
        sel_hand_ = -1; sel_rot_ = 0;
        anim_ = AnimState{};
        paused_ = false;
    });
    add("Main Menu",          ButtonStyle::Normal,  [&app]() { app.replace_scene(std::make_unique<MainMenuScene>()); });
    add("End of Line (Quit)", ButtonStyle::Danger,  [&app]() { app.quit(); });
}

void GameScene::draw_overlay_(Application& app, Renderer& r) {
    int sw = app.renderer().width();
    int sh = app.renderer().height();

    if (!paused_ && !show_help_) return;

    r.fill_rect({0, 0, (float)sw, (float)sh}, {0, 0, 0, 190});

    for (int gy = 0; gy < sh; gy += 32)
        for (int gx = 0; gx < sw; gx += 32)
            r.fill_circle((float)gx, (float)gy, 1.0f, {255, 255, 255, 7});

    if (paused_ && !show_help_) {
        float bw = 380.0f, bh = 50.0f, gap = 9.0f;
        float panel_w = bw + 60.0f;
        float panel_h = 56.0f + kPauseButtonCount * (bh + gap) - gap + 44.0f;
        float px = sw * 0.5f - panel_w * 0.5f;
        float py = sh * 0.5f - panel_h * 0.5f;

        r.fill_rect({px + 5, py + 5, panel_w, panel_h}, {0, 0, 0, 140});
        r.fill_rect({px, py, panel_w, panel_h}, {10, 13, 20, 255});
        r.draw_rect({px, py, panel_w, panel_h}, {180, 148, 64, 255});
        r.draw_rect({px + 4, py + 4, panel_w - 8, panel_h - 8}, {80, 66, 30, 90});

        SDL_Color rivet{180, 148, 64, 255};
        for (auto [rx, ry] : std::initializer_list<std::pair<float,float>>{
                {px+13, py+13}, {px+panel_w-13, py+13},
                {px+13, py+panel_h-13}, {px+panel_w-13, py+panel_h-13}}) {
            r.fill_circle(rx, ry, 6.0f, {6, 8, 14, 255});
            r.fill_circle(rx, ry, 5.0f, rivet);
            r.fill_circle(rx - 1.5f, ry - 1.5f, 2.0f, {255, 230, 160, 120});
        }

        float hdr_h = 56.0f;
        r.fill_rect({px, py, panel_w, hdr_h}, {14, 20, 34, 255});
        r.draw_line(px + 8, py + hdr_h, px + panel_w - 8, py + hdr_h, {180, 148, 64, 255}, 2.0f);

        auto lamp = [&](float lx, float ly, SDL_Color col) {
            r.fill_circle(lx, ly, 8.0f, {4, 6, 10, 255});
            r.fill_circle(lx, ly, 6.5f, col);
            r.fill_circle(lx - 2.0f, ly - 2.5f, 2.5f, {255, 255, 255, 140});
        };
        lamp(px + 30, py + hdr_h * 0.5f, {200, 60, 60, 255});
        lamp(px + panel_w - 30, py + hdr_h * 0.5f, {200, 60, 60, 255});

        float ry_top = py + 14.0f;
        float ry_bot = py + hdr_h - 14.0f;
        float rx0 = px + 50, rx1 = px + panel_w - 50;
        int sleepers = (int)((rx1 - rx0) / 14.0f);
        for (int i = 0; i <= sleepers; ++i) {
            float sx = rx0 + i * (rx1 - rx0) / sleepers;
            r.draw_line(sx, ry_top - 3, sx, ry_bot + 3, {60, 48, 30, 255}, 2.5f);
        }
        r.draw_line(rx0, ry_top, rx1, ry_top, {150, 138, 110, 255}, 2.0f);
        r.draw_line(rx0, ry_bot, rx1, ry_bot, {150, 138, 110, 255}, 2.0f);

        r.draw_text_centered("TRACKATORICS", sw * 0.5f, py + 12.0f, {210, 175, 70, 255});
        r.draw_text_centered("PLATFORM HOLD", sw * 0.5f, py + 30.0f, {130, 108, 50, 255});

        for (auto& b : pause_buttons_) b.draw(r);

        r.draw_text_centered("ESC  —  resume journey",
            sw * 0.5f, py + panel_h - 22.0f, {80, 100, 130, 255});
        return;
    }

    if (show_help_) {
        float pw = std::min(780.0f, (float)sw - 40.0f);
        float ph = std::min(660.0f, (float)sh - 30.0f);
        float px = sw * 0.5f - pw * 0.5f;
        float py = sh * 0.5f - ph * 0.5f;

        // Panel body — same railway styling as the pause board.
        r.fill_rect({px + 6, py + 6, pw, ph}, {0, 0, 0, 140});
        r.fill_rect({px, py, pw, ph}, {10, 13, 20, 250});
        r.draw_rect({px, py, pw, ph}, {180, 148, 64, 255});
        r.draw_rect({px + 4, py + 4, pw - 8, ph - 8}, {80, 66, 30, 90});

        float hdr_h = 52.0f;
        r.fill_rect({px, py, pw, hdr_h}, {14, 20, 34, 255});
        r.draw_line(px + 8, py + hdr_h, px + pw - 8, py + hdr_h, {180, 148, 64, 255}, 2.0f);
        r.draw_text_centered("CONDUCTOR'S MANUAL", sw * 0.5f, py + 6.0f, {220, 180, 70, 255});
        r.draw_text_centered("controls  \xc2\xb7  features  \xc2\xb7  testing",
                             sw * 0.5f, py + 30.0f, {130, 108, 50, 255});

        // All vertical metrics derive from the real font height — the font is
        // 22 pt, so hardcoded 20 px rows overlap. Content scrolls vertically
        // inside the viewport between header and footer.
        float mw = 0, line_h = 0;
        r.measure_text("Hg", mw, line_h);
        float row_h  = line_h + 10.0f;   // entry row pitch
        float cap_h  = line_h + 6.0f;    // keycap height

        float foot_h   = 42.0f;
        float view_top = py + hdr_h + 6.0f;
        float view_bot = py + ph - foot_h;
        float view_h   = view_bot - view_top;

        help_scroll_ = std::clamp(help_scroll_, 0.0f, std::max(0.0f, help_scroll_max_));

        SDL_Rect clip{(int)(px + 6), (int)view_top, (int)(pw - 12), (int)view_h};
        SDL_SetRenderClipRect(r.sdl(), &clip);

        float x0      = px + 36.0f;
        float key_col = 170.0f;                 // keycap column width
        float right   = px + pw - 36.0f;
        float y       = view_top + 6.0f - help_scroll_;
        float y_start = y;

        auto keycap = [&](float x, float yy, const char* k) -> float {
            float tw = 0, th = 0;
            r.measure_text(k, tw, th);
            float bw = tw + 14.0f;
            r.fill_rect({x, yy + cap_h - 3.0f, bw, 3.0f}, {8, 10, 16, 255});   // base
            r.fill_rect({x, yy, bw, cap_h - 2.0f}, {36, 44, 62, 255});
            r.draw_rect({x, yy, bw, cap_h - 2.0f}, {120, 132, 160, 255});
            r.draw_text(k, x + 7.0f, yy + (cap_h - 2.0f - th) * 0.5f, {228, 234, 246, 255});
            return bw;
        };
        auto section = [&](const char* title) {
            y += 14.0f;
            r.draw_text(title, x0, y, {210, 175, 70, 255});
            float tw = 0, th = 0;
            r.measure_text(title, tw, th);
            r.draw_line(x0 + tw + 12.0f, y + line_h * 0.55f, right, y + line_h * 0.55f,
                        {80, 66, 30, 200}, 1.0f);
            y += row_h + 2.0f;
        };
        auto entry = [&](std::initializer_list<const char*> keys, const char* desc) {
            float kx = x0;
            for (const char* k : keys) kx += keycap(kx, y, k) + 5.0f;
            r.draw_text(desc, x0 + key_col, y + (cap_h - 2.0f - line_h) * 0.5f,
                        theme().hud_text);
            y += row_h;
        };
        auto note = [&](const char* txt) {
            r.fill_circle(x0 + key_col - 14.0f, y + line_h * 0.55f, 2.2f,
                          {130, 108, 50, 255});
            r.draw_text(txt, x0 + key_col, y, theme().hud_dim);
            y += row_h - 4.0f;
        };

        section("PHASE 1 \xc2\xb7 LAYING TRACK");
        entry({"CLICK"},      "hand tile \xe2\x80\x94 select it");
        entry({"R", "WHEEL"}, "rotate the selected tile");
        entry({"CLICK"},      "empty cell \xe2\x80\x94 place tile (2 per turn)");
        entry({"CLICK"},      "occupied cell \xe2\x80\x94 exchange tile");
        entry({"Z"},          "undo the last staged tile");
        entry({"SPACE"},      "end turn (or the END TURN button)");

        section("PHASE 2 \xc2\xb7 DRIVING");
        if (game_.economy_mode())
            entry({"SPACE"},  "slot machine \xe2\x80\x94 press to lock the roll");
        else
            entry({"SPACE"},  "roll the die (H = drive to next stop)");
        entry({"T"},          "spend a re-roll token (2 per game)");

        if (game_.economy_mode()) {
            section("ECONOMY MODE");
            note("Market: click a slot, then a hand tile, to buy");
            note("SELL, then a hand tile \xe2\x80\x94 pays half price");
            note("Auction every 5 turns \xe2\x80\x94 RAISE or PASS");
            note("Trade offers pop up at the start of your turn");
        } else if (game_.first_class_mode()) {
            section("FIRST CLASS MODE");
            note("Click a pool contract to claim it");
            note("Deliver before its deadline for the express bonus");
            note("The amber RUSH building pays extra VP");
            note("Most VP when the round limit ends wins");
        } else {
            section("CLASSIC MODE");
            note("Connect both terminals through your stops, then");
            note("drive the line \xe2\x80\x94 first conductor to finish wins");
        }

        section("VIEW & SOUND");
        entry({"V"},   "top-down / 3D isometric view");
        entry({"M"},   "mute audio");
        entry({"F11"}, "fullscreen");

        section("GENERAL");
        entry({"H"},     "this manual (also in the pause menu)");
        entry({"ESC"},   "pause / resume");
        entry({"ENTER"}, "play again (after game over)");

        section("TESTING & DEV");
        entry({"`"}, "dev mode \xe2\x80\x94 reveal info + dev buttons");
        entry({"F"}, "fast AI \xe2\x80\x94 collapse AI move pacing");
        entry({"L"}, "AI lens heatmap (dev mode only)");
        note("In dev mode, LENS / FAST buttons appear under");
        note("the DEV badge. The lens paints every move the");
        note("AI weighs \xe2\x80\x94 hot = better \xe2\x80\x94 and marks its pick.");

        float content_h = (y + 10.0f) - y_start;
        help_scroll_max_ = std::max(0.0f, content_h - view_h);

        SDL_SetRenderClipRect(r.sdl(), nullptr);

        // Scrollbar (only when there is something to scroll).
        if (help_scroll_max_ > 0.0f) {
            float tx = px + pw - 14.0f;
            r.fill_rect({tx, view_top, 6.0f, view_h}, {30, 36, 50, 255});
            float th2 = std::max(36.0f, view_h * view_h / content_h);
            float ty2 = view_top + (view_h - th2) * (help_scroll_ / help_scroll_max_);
            r.fill_rect({tx, ty2, 6.0f, th2}, {180, 148, 64, 255});
        }

        // Footer
        r.fill_rect({px, view_bot, pw, foot_h}, {14, 20, 34, 255});
        r.draw_line(px + 8, view_bot, px + pw - 8, view_bot, {80, 66, 30, 220}, 1.0f);
        const char* foot = help_scroll_max_ > 0.0f
            ? "SCROLL: wheel / arrow keys   \xc2\xb7   CLOSE: H, ESC or click"
            : "CLOSE: H, ESC or click";
        r.draw_text_centered(foot, sw * 0.5f, view_bot + (foot_h - line_h) * 0.5f,
                             {110, 130, 160, 255});
    }
}

void GameScene::rebuild_over_buttons_(Application& app) {
    over_buttons_.clear();
    int sw = app.renderer().width();
    int sh = app.renderer().height();
    float bw = 240.0f, bh = 50.0f, gap = 20.0f;
    float total_w = bw * 2 + gap;
    float cx = sw * 0.5f - total_w * 0.5f;
    float y = sh - 96.0f;

    Button b{};
    b.rect = {cx, y, bw, bh};
    b.label = "Play Again  [Enter]";
    b.style = ButtonStyle::Primary;
    b.on_click = [this]() {
        sync_ai_future_();
        cfg_.seed = (std::uint64_t)SDL_GetTicksNS();
        game_ = Game::create(cfg_);
        sel_hand_ = -1; sel_rot_ = 0;
        anim_ = AnimState{};
        confetti_.clear();
        celebration_spawned_ = false;
        int n = (int)game_.players().size();
        traced_.assign(n, false);
        prev_state_.assign(n, (int)PlayerState::LayingTrack);
        prev_step_.assign(n, 0);
        prev_active_ = game_.active_player_index();
        route_trace_player_ = -1; route_trace_t_ = 1.0f;
        stop_flash_coord_ = std::nullopt; stop_flash_t_ = 0.0f;
    };
    over_buttons_.push_back(b);

    Button b2{};
    b2.rect = {cx + bw + gap, y, bw, bh};
    b2.label = "Main Menu  [Esc]";
    b2.style = ButtonStyle::Normal;
    b2.on_click = [&app]() { app.replace_scene(std::make_unique<MainMenuScene>()); };
    over_buttons_.push_back(b2);
    (void)sh;
}

void GameScene::draw_post_game_(Application& app, Renderer& r) {
    int sw = app.renderer().width();
    int sh = app.renderer().height();

    r.fill_rect({0, 0, (float)sw, (float)sh}, {0, 0, 0, 200});

    for (int gy = 0; gy < sh; gy += 30)
        for (int gx = 0; gx < sw; gx += 30)
            r.fill_circle((float)gx, (float)gy, 1.0f, {255, 255, 255, 8});

    float pw = std::min(720.0f, sw * 0.78f);
    float ph = std::min(560.0f, sh * 0.82f);
    float px = sw * 0.5f - pw * 0.5f;
    float py = sh * 0.5f - ph * 0.5f - 30.0f;

    r.fill_rect({px + 6, py + 6, pw, ph}, {0, 0, 0, 130});
    r.fill_rect({px, py, pw, ph}, {12, 16, 24, 255});
    r.draw_rect({px, py, pw, ph}, {180, 148, 64, 255});
    r.draw_rect({px + 4, py + 4, pw - 8, ph - 8}, {80, 66, 30, 90});

    float hdr_h = 60.0f;
    r.fill_rect({px, py, pw, hdr_h}, {18, 24, 36, 255});
    r.draw_line(px + 8, py + hdr_h, px + pw - 8, py + hdr_h, {180, 148, 64, 255}, 2.0f);

    r.draw_text_centered("FINAL STANDINGS", sw * 0.5f, py + 12.0f, {220, 180, 70, 255});
    r.draw_text_centered("Trackatorics  ·  inaugural trip complete",
                         sw * 0.5f, py + 36.0f, {130, 110, 70, 255});

    bool is_first_class = game_.first_class_mode();
    struct Row { int idx; int rank_score; };
    std::vector<Row> rows;
    rows.reserve(game_.players().size());
    for (int i = 0; i < (int)game_.players().size(); ++i) {
        const Player& q = game_.players()[i];
        int rs;
        if (is_first_class) {
            // VP descending — encode -vp so sort ascending puts highest first.
            // Elimination does not forfeit earned VP in this mode (matches
            // FirstClassMode::compute_winner).
            rs = -q.vp;
        } else if (q.eliminated) {
            rs = 9000 + i;
        } else if (q.state == PlayerState::Finished && q.finish_rank > 0) {
            rs = q.finish_rank;
        } else if (q.state == PlayerState::Driving) {
            int total = (int)q.waypoints.size();
            int prog = q.next_required_index;
            rs = 1000 + (total - prog);
        }
        else rs = 5000 + i;
        rows.push_back({i, rs});
    }
    std::sort(rows.begin(), rows.end(),
              [](const Row& a, const Row& b) { return a.rank_score < b.rank_score; });

    float cy = py + hdr_h + 18.0f;
    float lh = 42.0f;
    float col_x_pos    = px + 30.0f;
    float col_x_color  = px + 70.0f;
    float col_x_name   = px + 100.0f;
    float col_x_line   = px + 270.0f;
    float col_x_tiles  = px + 360.0f;
    float col_x_status = px + 470.0f;

    r.draw_text("#",      col_x_pos,    cy, {130, 110, 70, 255});
    r.draw_text("Name",   col_x_name,   cy, {130, 110, 70, 255});
    r.draw_text("Line",   col_x_line,   cy, {130, 110, 70, 255});
    r.draw_text(is_first_class ? "VP" : "Tiles",  col_x_tiles,  cy, {130, 110, 70, 255});
    r.draw_text("Status", col_x_status, cy, {130, 110, 70, 255});
    cy += 24.0f;
    r.draw_line(px + 24, cy, px + pw - 24, cy, {80, 70, 50, 255}, 1.0f);
    cy += 6.0f;

    for (int rank = 0; rank < (int)rows.size(); ++rank) {
        const Player& q = game_.players()[rows[rank].idx];
        SDL_Color qc = theme().player_colors[q.color_idx % 6];
        std::string pos = std::to_string(rank + 1);
        SDL_Color pos_col = (rank == 0) ? SDL_Color{220, 180, 70, 255} : theme().hud_text;
        r.draw_text(pos + ".", col_x_pos, cy, pos_col);
        r.fill_rect({col_x_color, cy + 2.0f, 18.0f, 18.0f}, qc);
        r.draw_rect({col_x_color, cy + 2.0f, 18.0f, 18.0f}, {255, 255, 255, 60});
        std::string nm = q.name + (q.is_ai ? "  (AI)" : "");
        r.draw_text(nm, col_x_name, cy, theme().hud_text);
        r.draw_text("L" + std::to_string(q.line.line), col_x_line, cy, theme().hud_text);
        if (is_first_class) {
            std::string vp_s = std::to_string(q.vp) + " VP";
            r.draw_text(vp_s, col_x_tiles, cy, {180, 220, 110, 255});
            // Where the VP came from — skip zero sources to keep it short.
            if (auto* fc = as_first_class(game_.mode())) {
                const auto& bd = fc->vp_breakdown(rows[rank].idx);
                std::string src;
                auto add = [&](const char* label, int v) {
                    if (v <= 0) return;
                    if (!src.empty()) src += "  ·  ";
                    src += std::string(label) + " " + std::to_string(v);
                };
                add("contracts", bd.contracts);
                add("express", bd.express);
                add("interchange", bd.interchange);
                add("rush", bd.rush);
                add("fees", bd.concession);
                add("finish", bd.finish);
                if (!src.empty())
                    r.draw_text(src, col_x_name, cy + 20.0f, {110, 120, 105, 255});
            }
        } else {
            r.draw_text(std::to_string(q.tiles_placed), col_x_tiles, cy, theme().hud_text);
        }
        std::string status;
        SDL_Color sc;
        if (q.eliminated) {
            status = "ELIMINATED";  sc = {220, 80, 80, 255};
        } else if (is_first_class) {
            // First Class: status reflects role rather than finish-order winner.
            if (rank == 0) { status = "WINNER"; sc = {220, 200, 70, 255}; }
            else { status = "Tier " + std::to_string(rank + 1); sc = theme().hud_dim; }
        } else if (q.state == PlayerState::Finished && q.finish_rank > 0) {
            status = (q.finish_rank == 1) ? "WON" : ("Finished #" + std::to_string(q.finish_rank));
            sc = {180, 220, 100, 255};
        } else if (q.state == PlayerState::Driving) {
            int total = (int)q.waypoints.size() - 1;
            status = "Driving  " + std::to_string(q.next_required_index) + "/" + std::to_string(total);
            sc = {100, 200, 220, 255};
        } else {
            status = "Still laying"; sc = theme().hud_dim;
        }
        r.draw_text(status, col_x_status, cy, sc);
        cy += lh;
    }

    int total_tiles = 0;
    for (const auto& q : game_.players()) total_tiles += q.tiles_placed;
    std::string footer = "Game length: " + std::to_string(game_.turn_count()) +
                         " turns   ·   Total tiles laid: " + std::to_string(total_tiles);
    r.draw_text_centered(footer, sw * 0.5f, py + ph - 36.0f, {140, 160, 190, 255});

    // Rebuild only when absent — rebuilding every frame would reset the
    // buttons' hover/press animation state (cleared on window resize).
    if (over_buttons_.empty()) rebuild_over_buttons_(app);
    for (auto& b : over_buttons_) b.draw(r);
}

// ── Economy: Auction overlay ──────────────────────────────────────────────────

void GameScene::handle_auction_click_(float mx, float my, Application& /*app*/) {
    const AuctionState& au = game_.auction();
    if (!au.active) return;
    int sw = app_ ? app_->renderer().width() : 1280;
    int sh = app_ ? app_->renderer().height() : 720;

    float pw = 580.0f, ph = 420.0f;
    float px = sw * 0.5f - pw * 0.5f;
    float py = sh * 0.5f - ph * 0.5f;

    // Only human players can interact
    int bidder = au.next_bidder;
    if (bidder < 0 || bidder >= (int)game_.players().size()) return;
    if (game_.players()[bidder].is_ai) return;

    // RAISE button: bottom-left of action row
    float btn_y = py + ph - 68.0f;
    float raise_x = pw * 0.5f - 90.0f + px;
    SDL_FRect raise_btn{raise_x, btn_y, 80.0f, 36.0f};
    SDL_FRect pass_btn{raise_x + 100.0f, btn_y, 80.0f, 36.0f};
    SDL_FRect minus_btn{raise_x - 48.0f, btn_y + 6.0f, 28.0f, 24.0f};
    SDL_FRect plus_btn{raise_x + 182.0f, btn_y + 6.0f, 28.0f, 24.0f};

    auto hit = [&](SDL_FRect r) {
        return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
    };

    if (hit(minus_btn)) {
        if (auction_raise_amount_ > 0) --auction_raise_amount_;
    } else if (hit(plus_btn)) {
        ++auction_raise_amount_;
    } else if (hit(raise_btn)) {
        int bid = au.current_bid + 1 + auction_raise_amount_;
        auto rr = game_.try_auction_bid(bidder, bid);
        if (rr.ok) {
            auction_raise_amount_ = 0;
            status_msg_ = "Bid: " + std::to_string(bid) + " coins";
            status_timer_ = 1.5f;
            // Auction may resolve immediately if all others had passed
        } else {
            status_msg_ = rr.reason;
            status_timer_ = 1.5f;
        }
    } else if (hit(pass_btn)) {
        game_.try_auction_pass(bidder);
        auction_raise_amount_ = 0;
        // Resolution detected by update() via phase_ still == Auction && !auction_.active
    }
}

void GameScene::draw_auction_overlay_(Application& app, Renderer& r) {
    const AuctionState& au = game_.auction();
    if (!au.active) return;

    int sw = app.renderer().width();
    int sh = app.renderer().height();

    // Entrance animation: ease-out slide down from above.
    float t = auction_overlay_t_;
    float ease = t * t * (3.0f - 2.0f * t); // smoothstep
    Uint8 bg_alpha = (Uint8)(180 * ease);
    r.fill_rect({0, 0, (float)sw, (float)sh}, {0, 0, 0, bg_alpha});

    float pw = 580.0f, ph = 420.0f;
    float slide = (1.0f - ease) * -38.0f;
    float px = sw * 0.5f - pw * 0.5f;
    float py = sh * 0.5f - ph * 0.5f + slide;
    Uint8 panel_alpha = (Uint8)(255 * ease);

    // Panel shadow + body
    SDL_Color shadow{0, 0, 0, (Uint8)(120 * ease)};
    r.fill_rect({px + 6, py + 6, pw, ph}, shadow);
    r.fill_rect({px, py, pw, ph}, {14, 18, 28, panel_alpha});
    r.draw_rect({px, py, pw, ph}, {200, 170, 50, panel_alpha});
    r.draw_rect({px + 4, py + 4, pw - 8, ph - 8}, {90, 76, 30, (Uint8)(90 * ease)});

    // Rivets
    SDL_Color rivet{180, 148, 64, panel_alpha};
    for (auto [rx2, ry2] : std::initializer_list<std::pair<float,float>>{
            {px+13, py+13}, {px+pw-13, py+13},
            {px+13, py+ph-13}, {px+pw-13, py+ph-13}}) {
        r.fill_circle(rx2, ry2, 6.0f, {6, 8, 14, panel_alpha});
        r.fill_circle(rx2, ry2, 5.0f, rivet);
        r.fill_circle(rx2 - 1.5f, ry2 - 1.5f, 2.0f, {255, 230, 160, (Uint8)(120 * ease)});
    }

    // Header
    float hh = 56.0f;
    r.fill_rect({px, py, pw, hh}, {18, 24, 38, panel_alpha});
    r.draw_line(px + 8, py + hh, px + pw - 8, py + hh, {200, 170, 50, panel_alpha}, 2.0f);
    r.draw_text_large_centered("AUCTION", px + pw * 0.5f, py + 10.0f, {220, 190, 60, panel_alpha});

    // Tile preview
    float tile_sz = 80.0f;
    float tile_x = px + pw * 0.5f - tile_sz * 0.5f;
    float tile_y = py + hh + 16.0f;
    r.fill_rect({tile_x - 4, tile_y - 4, tile_sz + 8, tile_sz + 8}, {26, 34, 50, 255});
    r.draw_rect({tile_x - 4, tile_y - 4, tile_sz + 8, tile_sz + 8}, {200, 170, 50, 255});
    TileDrawOpts opts;
    opts.thickness_hint = tile_sz * 0.16f;
    TileMap txf = make_topdown_map(tile_x, tile_y, tile_sz);
    draw_tile_geom(r, au.tile, txf, opts);
    int tile_price = tile_market_price(au.tile);
    r.draw_text_centered("Market value: " + std::to_string(tile_price) + " coins",
                         px + pw * 0.5f, tile_y + tile_sz + 6.0f, {180, 160, 80, 255});

    // Current bid
    std::string bid_str = au.current_bid == 0 ? "No bids yet"
                        : "Current bid: " + std::to_string(au.current_bid) + " coins";
    r.draw_text_centered(bid_str, px + pw * 0.5f, tile_y + tile_sz + 26.0f, {220, 220, 120, 255});

    // Player rows
    float row_y = tile_y + tile_sz + 50.0f;
    float row_h = 26.0f;
    for (int i = 0; i < (int)game_.players().size(); ++i) {
        const Player& pl = game_.players()[i];
        if (pl.state == PlayerState::Finished) continue;
        SDL_Color pc = theme().player_colors[pl.color_idx % 6];
        r.fill_circle(px + 30.0f, row_y + 13.0f, 7.0f, pc);
        r.draw_text(pl.name, px + 46.0f, row_y, theme().hud_text);

        std::string coins_str = std::to_string(pl.coins) + "c";
        r.draw_text(coins_str, px + pw * 0.5f, row_y, {230, 200, 50, 255});

        if (i == au.next_bidder) {
            r.draw_text("← YOUR TURN", px + pw * 0.5f + 80.0f, row_y, {80, 200, 255, 255});
        } else if (au.passed[i]) {
            r.draw_text("PASSED", px + pw * 0.5f + 80.0f, row_y, {150, 80, 80, 255});
        } else if (i == au.highest_bidder) {
            r.draw_text("WINNING", px + pw * 0.5f + 80.0f, row_y, {80, 220, 100, 255});
        }
        row_y += row_h;
    }

    // Action row (only shown when it's a human's turn)
    int bidder = au.next_bidder;
    bool human_turn = bidder >= 0 && bidder < (int)game_.players().size() &&
                      !game_.players()[bidder].is_ai;

    float btn_y = py + ph - 68.0f;
    float raise_x = pw * 0.5f - 90.0f + px;

    auto btn_bg = [&](int btn_id, SDL_Color base, SDL_Color hover_tint) -> SDL_Color {
        if (auction_hover_btn_ != btn_id) return base;
        return SDL_Color{
            (Uint8)std::min(255, base.r + hover_tint.r),
            (Uint8)std::min(255, base.g + hover_tint.g),
            (Uint8)std::min(255, base.b + hover_tint.b),
            base.a};
    };

    if (human_turn) {
        int bid_amount = au.current_bid + 1 + auction_raise_amount_;
        std::string bid_lbl = "RAISE (" + std::to_string(bid_amount) + ")";

        // − button
        SDL_Color minus_bg = btn_bg(0, {40, 40, 60, 255}, {30, 30, 40, 0});
        r.fill_rect({raise_x - 48.0f, btn_y + 6.0f, 28.0f, 24.0f}, minus_bg);
        r.draw_rect({raise_x - 48.0f, btn_y + 6.0f, 28.0f, 24.0f},
                    auction_hover_btn_ == 0 ? SDL_Color{200, 200, 255, 255} : theme().panel_border);
        r.draw_text_centered("−", raise_x - 34.0f, btn_y + 8.0f, theme().hud_text);

        // RAISE button
        SDL_Color raise_bg = btn_bg(1, {40, 80, 40, 255}, {25, 50, 25, 0});
        SDL_Color raise_bd = auction_hover_btn_ == 1 ? SDL_Color{120, 230, 100, 255} : SDL_Color{80, 180, 80, 255};
        r.fill_rect({raise_x, btn_y, 80.0f, 36.0f}, raise_bg);
        r.draw_rect({raise_x, btn_y, 80.0f, 36.0f}, raise_bd);
        r.draw_text_centered(bid_lbl, raise_x + 40.0f, btn_y + 8.0f, {180, 240, 160, 255});

        // + button
        SDL_Color plus_bg = btn_bg(3, {40, 40, 60, 255}, {30, 30, 40, 0});
        r.fill_rect({raise_x + 182.0f, btn_y + 6.0f, 28.0f, 24.0f}, plus_bg);
        r.draw_rect({raise_x + 182.0f, btn_y + 6.0f, 28.0f, 24.0f},
                    auction_hover_btn_ == 3 ? SDL_Color{200, 200, 255, 255} : theme().panel_border);
        r.draw_text_centered("+", raise_x + 182.0f + 14.0f, btn_y + 8.0f, theme().hud_text);

        // PASS button
        SDL_Color pass_bg = btn_bg(2, {60, 30, 30, 255}, {50, 25, 25, 0});
        SDL_Color pass_bd = auction_hover_btn_ == 2 ? SDL_Color{230, 100, 100, 255} : SDL_Color{180, 80, 80, 255};
        r.fill_rect({raise_x + 100.0f, btn_y, 80.0f, 36.0f}, pass_bg);
        r.draw_rect({raise_x + 100.0f, btn_y, 80.0f, 36.0f}, pass_bd);
        r.draw_text_centered("PASS", raise_x + 140.0f, btn_y + 8.0f, {240, 160, 140, 255});
    } else {
        r.draw_text_centered("Waiting for other players...", px + pw * 0.5f, btn_y + 8.0f,
                             theme().hud_dim);
    }
}

// ── Economy: Trade overlay ────────────────────────────────────────────────────

void GameScene::draw_trade_overlay_(Application& app, Renderer& r) {
    const TradeOffer& offer = game_.pending_trade();
    if (!offer.pending) return;

    int sw = app.renderer().width();
    int sh = app.renderer().height();

    float t = trade_overlay_t_;
    float ease = t * t * (3.0f - 2.0f * t);
    Uint8 bg_alpha = (Uint8)(160 * ease);
    r.fill_rect({0, 0, (float)sw, (float)sh}, {0, 0, 0, bg_alpha});

    float pw = 600.0f, ph = 360.0f;
    float slide = (1.0f - ease) * 32.0f; // slide in from below
    float px = sw * 0.5f - pw * 0.5f;
    float py = sh * 0.5f - ph * 0.5f + slide;
    Uint8 panel_alpha = (Uint8)(255 * ease);

    r.fill_rect({px + 5, py + 5, pw, ph}, {0, 0, 0, (Uint8)(100 * ease)});
    r.fill_rect({px, py, pw, ph}, {14, 18, 28, panel_alpha});
    r.draw_rect({px, py, pw, ph}, {100, 170, 220, panel_alpha});

    // Rivets
    SDL_Color rivet{80, 140, 200, panel_alpha};
    for (auto [rx2, ry2] : std::initializer_list<std::pair<float,float>>{
            {px+11, py+11}, {px+pw-11, py+11},
            {px+11, py+ph-11}, {px+pw-11, py+ph-11}})
        r.fill_circle(rx2, ry2, 4.5f, rivet);

    float hh = 50.0f;
    r.fill_rect({px, py, pw, hh}, {16, 22, 36, panel_alpha});
    r.draw_line(px + 8, py + hh, px + pw - 8, py + hh, {100, 170, 220, panel_alpha}, 1.5f);
    r.draw_text_centered("INCOMING TRADE OFFER", px + pw * 0.5f, py + 10.0f,
                         {140, 200, 255, panel_alpha});

    const Player& from = game_.players()[offer.from_player];
    r.draw_text_centered(from.name + " offers:", px + pw * 0.5f, py + hh + 12.0f,
                         theme().hud_text);

    // Show offered tiles (snapshots — hand indices may be stale by now)
    float tile_sz = 48.0f, tgap = 8.0f;
    float tx0 = px + pw * 0.5f - ((int)offer.offer_tiles.size() * (tile_sz + tgap)) * 0.5f;
    float ty0 = py + hh + 34.0f;
    for (int k = 0; k < (int)offer.offer_tiles.size(); ++k) {
        float tx = tx0 + k * (tile_sz + tgap);
        r.fill_rect({tx - 2, ty0 - 2, tile_sz + 4, tile_sz + 4}, {26, 34, 50, 255});
        r.draw_rect({tx - 2, ty0 - 2, tile_sz + 4, tile_sz + 4}, theme().panel_border);
        TileDrawOpts o2; o2.thickness_hint = tile_sz * 0.16f;
        TileMap txf = make_topdown_map(tx, ty0, tile_sz);
        draw_tile_geom(r, offer.offer_tiles[k], txf, o2);
    }
    if (offer.offer_coins > 0) {
        r.draw_text_centered("+" + std::to_string(offer.offer_coins) + " coins",
                             px + pw * 0.5f, ty0 + tile_sz + 4.0f, {230, 200, 50, 255});
    }

    // Requested tiles label
    r.draw_text_centered("In exchange for:", px + pw * 0.5f, ty0 + tile_sz + 28.0f,
                         theme().hud_dim);

    float tx1 = px + pw * 0.5f - ((int)offer.request_tiles.size() * (tile_sz + tgap)) * 0.5f;
    float ty1 = ty0 + tile_sz + 48.0f;
    for (int k = 0; k < (int)offer.request_tiles.size(); ++k) {
        float tx = tx1 + k * (tile_sz + tgap);
        r.fill_rect({tx - 2, ty1 - 2, tile_sz + 4, tile_sz + 4}, {26, 34, 50, 255});
        r.draw_rect({tx - 2, ty1 - 2, tile_sz + 4, tile_sz + 4}, theme().panel_border);
        TileDrawOpts o3; o3.thickness_hint = tile_sz * 0.16f;
        TileMap txf2 = make_topdown_map(tx, ty1, tile_sz);
        draw_tile_geom(r, offer.request_tiles[k], txf2, o3);
    }

    // Accept / Reject buttons
    float btn_y = py + ph - 56.0f;
    float accept_x = px + pw * 0.5f - 90.0f;
    float reject_x = px + pw * 0.5f + 10.0f;

    bool ha = (trade_hover_btn_ == 0), hr = (trade_hover_btn_ == 1);
    SDL_Color accept_bg{(Uint8)(30 + ha*30), (Uint8)(70 + ha*40), (Uint8)(30 + ha*10), 255};
    SDL_Color accept_bd = ha ? SDL_Color{120, 230, 110, 255} : SDL_Color{80, 180, 80, 255};
    r.fill_rect({accept_x, btn_y, 80.0f, 36.0f}, accept_bg);
    r.draw_rect({accept_x, btn_y, 80.0f, 36.0f}, accept_bd);
    r.draw_text_centered("ACCEPT", accept_x + 40.0f, btn_y + 8.0f, {180, 240, 160, 255});

    SDL_Color reject_bg{(Uint8)(70 + hr*40), (Uint8)(30 + hr*10), (Uint8)(30 + hr*10), 255};
    SDL_Color reject_bd = hr ? SDL_Color{240, 110, 100, 255} : SDL_Color{180, 80, 80, 255};
    r.fill_rect({reject_x, btn_y, 80.0f, 36.0f}, reject_bg);
    r.draw_rect({reject_x, btn_y, 80.0f, 36.0f}, reject_bd);
    r.draw_text_centered("REJECT", reject_x + 40.0f, btn_y + 8.0f, {240, 160, 140, 255});
}

}  // namespace linie2
