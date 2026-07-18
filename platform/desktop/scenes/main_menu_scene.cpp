#include "scenes/main_menu_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

#include "app/application.hpp"
#include "core/tile.hpp"
#include "render/theme.hpp"
#include "render/tile_renderer.hpp"
#include "scenes/game_scene.hpp"

namespace linie2 {

// Menu index → engine mode. Business is hidden until it has a real
// implementation (make_game_mode currently falls back to Classic for it).
static const GameMode kModeIds[]   = {GameMode::Classic, GameMode::Economy, GameMode::FirstClass};
static const char*    kModeNames[] = {"CLASSIC", "ECONOMY", "FIRST-CLASS"};
static const char*    kModeDescs[] = {
    "The original race \xe2\x80\x94 first conductor to complete their line wins",
    "Coins, tile market, auctions and player-to-player trading",
    "Timed contracts, express bonuses, concessions and rush hour \xe2\x80\x94 most VP wins",
};
static constexpr int   kModeCount = 3;
static constexpr float kModeDescH = 22.0f;  // description strip under MODE row

void MainMenuScene::enter(Application& app) {
    app.music().set_track(MusicTrack::Menu);
    theme_idx_ = get_theme_idx();
    rebuild_buttons_(app);
    ticker_x_ = layout_lp_w_;
}

void MainMenuScene::rebuild_buttons_(Application& app) {
    buttons_.clear();
    left_buttons_.clear();
    section_marks_.clear();
    int sw = app.renderer().width();
    int sh = app.renderer().height();

    float lp_w = sw * 0.54f;
    float rp_w = (float)sw - lp_w;
    float pw   = std::min(640.0f, rp_w * 0.90f);
    float px   = lp_w + (rp_w - pw) * 0.5f;
    layout_lp_w_ = lp_w;
    layout_px_   = px;
    layout_pw_   = pw;

    // Row heights scale with screen height for better readability on large displays.
    float bh        = std::clamp((float)sh * 0.055f, 40.0f, 52.0f);
    float gap        = 3.0f;
    float div_label  = std::clamp((float)sh * 0.036f, 28.0f, 38.0f);
    float div_bare   = 10.0f;

    // 5 sections × 10 rows (GAME MODE 1, GAME SETUP 3, AI DELAY 2, BOARD 1, SETTINGS 3)
    float total_h = div_label * 5 + (bh + gap) * 10 + div_bare + kModeDescH;

    float top_res = 64.0f;
    float bot_res = 60.0f;    // hint strip + bottom buffer
    float avail   = (float)sh - top_res - bot_res;
    float cy      = top_res + (avail - total_h) * 0.5f;
    if (cy < top_res + 4.0f) cy = top_res + 4.0f;
    layout_cy0_ = cy;

    float bw = pw;

    auto add = [&](const std::string& lbl, const std::string& val,
                   ButtonStyle style, float height,
                   std::function<void()> click,
                   std::function<void()> rclick = nullptr,
                   bool enabled = true) {
        Button b{};
        b.rect           = {px, cy, bw, height};
        b.label          = lbl;
        b.value          = val;
        b.style          = style;
        b.on_click       = std::move(click);
        b.on_right_click = std::move(rclick);
        b.enabled        = enabled;
        buttons_.push_back(b);
        cy += height + gap;
    };

    auto divider = [&](const char* label = nullptr) {
        section_marks_.push_back({cy, label ? std::string(label) : ""});
        cy += label ? div_label : div_bare;
    };

    // Every settings change gets an audible click — for VOLUME this doubles
    // as a live preview at the new level (sound plays after the change).
    auto sonic = [&app](std::function<void()> f) -> std::function<void()> {
        return [f = std::move(f), &app] { f(); app.audio().click(); };
    };

    auto val_btn = [&](const std::string& name, std::string val,
                       std::function<void()> inc, std::function<void()> dec,
                       bool enabled = true) {
        add(name, std::move(val), ButtonStyle::BoardRow, bh,
            sonic(std::move(inc)), sonic(std::move(dec)), enabled);
    };

    // ── GAME MODE ─────────────────────────────────────────────────────────────
    divider("GAME MODE");
    val_btn("MODE", kModeNames[game_mode_ % kModeCount],
        [this,&app]{ game_mode_ = (game_mode_ + 1) % kModeCount; rebuild_buttons_(app); },
        [this,&app]{ game_mode_ = (game_mode_ + kModeCount - 1) % kModeCount; rebuild_buttons_(app); });
    layout_mode_desc_y_ = cy;
    cy += kModeDescH;
    // Restart the description marquee (and remeasure — any rebuild may have
    // changed the selected mode or the panel width).
    mode_desc_t_ = 0.0f;
    mode_desc_w_ = 0.0f;

    // ── GAME SETUP ────────────────────────────────────────────────────────────
    divider("GAME SETUP");

    val_btn("PLAYERS", std::to_string(player_count_),
        [this,&app]{ player_count_ = (player_count_ % 5) + 2;
                     if (ai_count_ > player_count_) ai_count_ = player_count_;
                     rebuild_buttons_(app); },
        [this,&app]{ player_count_ = (player_count_ - 2 + 4) % 5 + 2;
                     if (ai_count_ > player_count_) ai_count_ = player_count_;
                     rebuild_buttons_(app); });

    val_btn("AI CONDUCTORS", std::to_string(ai_count_),
        [this,&app]{ ai_count_ = (ai_count_ + 1) % (player_count_ + 1);
                     rebuild_buttons_(app); },
        [this,&app]{ ai_count_ = (ai_count_ + player_count_) % (player_count_ + 1);
                     rebuild_buttons_(app); });

    // AI-only settings grey out when no AI conductors are aboard.
    const bool has_ai = ai_count_ > 0;

    static const char* kDiff[] = {"EASY", "NORMAL", "HARD", "EXPERT"};
    val_btn("AI DIFFICULTY", kDiff[ai_difficulty_],
        [this,&app]{ ai_difficulty_ = (ai_difficulty_ + 1) % 4; rebuild_buttons_(app); },
        [this,&app]{ ai_difficulty_ = (ai_difficulty_ + 3) % 4; rebuild_buttons_(app); },
        has_ai);

    // ── AI MOVE DELAY ─────────────────────────────────────────────────────────
    divider("AI MOVE DELAY");

    auto fmt_t = [](int v) {
        return std::to_string(v / 10) + "." + std::to_string(v % 10) + "s";
    };
    val_btn("MIN DELAY", fmt_t(ai_min_think_),
        [this,&app]{ ai_min_think_ = (ai_min_think_ % 20) + 1;
                     if (ai_max_think_ < ai_min_think_) ai_max_think_ = ai_min_think_;
                     rebuild_buttons_(app); },
        [this,&app]{ ai_min_think_ = (ai_min_think_ > 1) ? ai_min_think_ - 1 : 20;
                     if (ai_max_think_ < ai_min_think_) ai_max_think_ = ai_min_think_;
                     rebuild_buttons_(app); },
        has_ai);
    val_btn("MAX DELAY", fmt_t(ai_max_think_),
        [this,&app]{ ai_max_think_ = (ai_max_think_ % 20) + 1;
                     if (ai_max_think_ < ai_min_think_) ai_max_think_ = ai_min_think_;
                     rebuild_buttons_(app); },
        [this,&app]{ ai_max_think_ = (ai_max_think_ > 1) ? ai_max_think_ - 1 : 20;
                     if (ai_max_think_ < ai_min_think_) ai_max_think_ = ai_min_think_;
                     rebuild_buttons_(app); },
        has_ai);

    // ── BOARD ─────────────────────────────────────────────────────────────────
    divider("BOARD");

    val_btn("CITY LAYOUT", shuffled_layout_ ? "SHUFFLED" : "CLASSIC",
        [this,&app]{ shuffled_layout_ = !shuffled_layout_; rebuild_buttons_(app); },
        [this,&app]{ shuffled_layout_ = !shuffled_layout_; rebuild_buttons_(app); });

    // ── SETTINGS ─────────────────────────────────────────────────────────────
    divider("SETTINGS");

    auto fmt_vol = [](int v) -> std::string {
        if (v == 0) return "MUTE";
        return std::to_string(v * 10) + "%";
    };
    val_btn("VOLUME", fmt_vol(app.audio().volume_level()),
        [this,&app]{ int v = (app.audio().volume_level() + 1) % 11;
                     app.audio().set_volume_level(v);
                     app.music().set_volume_level(v); rebuild_buttons_(app); },
        [this,&app]{ int v = (app.audio().volume_level() + 10) % 11;
                     app.audio().set_volume_level(v);
                     app.music().set_volume_level(v); rebuild_buttons_(app); });

    static const char* kPresets[] = {"CLASSIC","WARM","COOL","EARTH","VIVID","PASTEL"};
    val_btn("PLAYER COLOURS", kPresets[color_preset_ % 6],
        [this,&app]{ color_preset_ = (color_preset_ + 1) % 6; rebuild_buttons_(app); },
        [this,&app]{ color_preset_ = (color_preset_ + 5) % 6; rebuild_buttons_(app); });

    val_btn("UI THEME", kThemeNames[theme_idx_ % kThemeCount],
        [this,&app]{
            theme_idx_ = (theme_idx_ + 1) % kThemeCount;
            set_theme(theme_idx_);
            rebuild_buttons_(app);
        },
        [this,&app]{
            theme_idx_ = (theme_idx_ + kThemeCount - 1) % kThemeCount;
            set_theme(theme_idx_);
            rebuild_buttons_(app);
        });

    divider();  // bare bottom rule

    // ── Left-panel action buttons (Board Train + Alight Train) ────────────────
    // Position: below the platform info board, above the ticker.
    {
        // Replicate the demo board geometry to find pib bottom.
        float avail_w_b = lp_w * 0.88f;
        float avail_h_b = (float)sh * 0.57f;
        float cs_d  = std::min(avail_w_b / 5.0f, avail_h_b / 4.0f);
        float by_b  = (float)sh * 0.03f + (avail_h_b - 4.0f * cs_d) * 0.5f;
        float sep_y = by_b + 4.0f * cs_d + 14.0f;
        float pib_y_v = sep_y + 14.0f;
        float pib_max_v = (float)sh - 64.0f - pib_y_v;
        float pib_h_v = (pib_max_v >= 72.0f) ? std::min(132.0f, pib_max_v) : 0.0f;

        float tkr_top   = (float)sh - 38.0f;   // ticker top (32px + 6px buffer)
        float lb_x      = lp_w * 0.08f;
        float lb_w      = lp_w * 0.84f;
        float lb_top    = pib_y_v + pib_h_v + 8.0f;
        float lb_avail  = tkr_top - lb_top - 6.0f;

        float bt_h  = std::clamp(lb_avail * 0.50f, 34.0f, 56.0f);
        float at_h  = std::clamp(lb_avail * 0.40f, 30.0f, 46.0f);
        float lgap  = (lb_avail - bt_h - at_h) / 3.0f;
        float bt_y  = lb_top + lgap;

        // "BOARD TRAIN" — primary action
        {
            Button b{};
            b.rect   = {lb_x, bt_y, lb_w, bt_h};
            b.label  = "\xe2\x96\xb6  BOARD TRAIN";
            b.style  = ButtonStyle::Primary;
            b.on_click = [&app, this]() {
                app.audio().click();
                GameConfig cfg;
                cfg.numPlayers       = player_count_;
                cfg.numAI            = std::min(ai_count_, player_count_);
                cfg.aiDifficulty     = ai_difficulty_;
                cfg.shuffleBuildings = shuffled_layout_;
                cfg.aiMinThinkSec    = ai_min_think_ * 0.1f;
                cfg.aiMaxThinkSec    = ai_max_think_ * 0.1f;
                cfg.colorPreset      = color_preset_;
                cfg.gameMode         = kModeIds[game_mode_ % kModeCount];
                cfg.enableMarket     = (cfg.gameMode == GameMode::Economy);
                cfg.seed             = (std::uint64_t)SDL_GetTicksNS();
                app.replace_scene(std::make_unique<GameScene>(cfg));
            };
            left_buttons_.push_back(std::move(b));
        }

        // "ALIGHT TRAIN" — quit
        {
            Button b{};
            b.rect   = {lb_x, bt_y + bt_h + lgap, lb_w, at_h};
            b.label  = "ALIGHT TRAIN";
            b.style  = ButtonStyle::Danger;
            b.on_click = [&app]() { app.quit(); };
            left_buttons_.push_back(std::move(b));
        }
    }
}

void MainMenuScene::handle_event(Application& app, const SDL_Event& e) {
    if (e.type == SDL_EVENT_WINDOW_RESIZED || e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        app.renderer().update_size();
        ticker_w_ = 0;
        rebuild_buttons_(app);
    }
    if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.key == SDLK_ESCAPE) app.quit();
        if (e.key.key == SDLK_F11) app.renderer().toggle_fullscreen();
        if (e.key.key == SDLK_RETURN)
            if (!left_buttons_.empty() && left_buttons_[0].on_click)
                left_buttons_[0].on_click();
    }
    // A fired callback may call rebuild_buttons_, invalidating these vectors —
    // stop iterating as soon as one consumes the event.
    for (auto& b : buttons_)      if (b.handle(e)) return;
    for (auto& b : left_buttons_) if (b.handle(e)) return;
}

void MainMenuScene::update(Application& app, float dt) {
    anim_t_ += dt;
    static constexpr float kDemoLoop = 17.0f;
    demo_t_ = std::fmod(demo_t_ + dt, kDemoLoop);

    ticker_x_ -= dt * 62.0f;
    float w = layout_lp_w_ > 0 ? layout_lp_w_ : (float)app.renderer().width() * 0.54f;
    if (ticker_w_ > 0.0f && ticker_x_ < -ticker_w_) {
        ticker_x_ = w;
    }

    mode_desc_t_ += dt;
}

// ── Rendering helpers ─────────────────────────────────────────────────────────

namespace {

// Pre-authored demo board: 5 columns × 4 rows, tiles cascade in from above.
struct DemoTile { int row, col; Shape shape; int rot; float reveal_t; };
static const DemoTile kDemoBoard[] = {
    // Row 0 – top row, reveal left-to-right first
    {0, 0, Shape::Curve,              1, 0.00f},
    {0, 1, Shape::Straight,           0, 0.22f},
    {0, 2, Shape::DiagonalCurve,      0, 0.44f},
    {0, 3, Shape::Curve,              3, 0.66f},
    {0, 4, Shape::Straight,           1, 0.88f},
    // Row 1
    {1, 0, Shape::StraightLeftCurve,  0, 0.35f},
    {1, 1, Shape::Tree_Crossroad,     0, 0.57f},
    {1, 2, Shape::Tree_Roundabout,    1, 0.79f},
    {1, 3, Shape::StraightRightCurve, 0, 1.01f},
    {1, 4, Shape::Curve,              2, 1.23f},
    // Row 2
    {2, 0, Shape::Straight,           1, 0.70f},
    {2, 1, Shape::Curve,              2, 0.92f},
    {2, 2, Shape::Tree_Crossroad,     1, 1.14f},
    {2, 3, Shape::DoubleCurveY,       2, 1.36f},
    {2, 4, Shape::StraightLeftCurve,  3, 1.58f},
    // Row 3 – bottom row
    {3, 0, Shape::Curve,              3, 1.05f},
    {3, 1, Shape::DiagonalCurve,      1, 1.27f},
    {3, 2, Shape::Straight,           0, 1.49f},
    {3, 3, Shape::Curve,              0, 1.71f},
    {3, 4, Shape::Curve,              1, 1.93f},
};
static constexpr int kDemoBoardLen = 20;

// Streetcar route waypoints (14 stops, 13 segments through the 5×4 grid).
struct DemoWaypoint { int row, col; };
static const DemoWaypoint kDemoRoute[] = {
    {0,0},{0,1},{0,2},{1,2},{1,1},{2,1},
    {3,1},{3,2},{3,3},{2,3},{2,4},{1,4},{0,4},{0,3}
};
static constexpr int kDemoRouteLen = 14;

void draw_track_strip(Renderer& r, float x0, float x1, float y, float thickness) {
    SDL_Color ballast{22, 28, 40, 255};
    SDL_Color sleeper{55, 42, 26, 255};
    SDL_Color rail{128, 122, 106, 255};
    r.fill_rect({x0, y - thickness * 1.2f, x1 - x0, thickness * 2.4f}, ballast);
    int sleepers = std::max(2, (int)((x1 - x0) / (thickness * 1.6f)));
    for (int i = 0; i <= sleepers; ++i) {
        float xi = x0 + (float)i * (x1 - x0) / sleepers;
        r.draw_line(xi, y - thickness * 0.9f, xi, y + thickness * 0.9f, sleeper, thickness * 0.55f);
    }
    r.draw_line(x0, y - thickness * 0.35f, x1, y - thickness * 0.35f, rail, thickness * 0.22f);
    r.draw_line(x0, y + thickness * 0.35f, x1, y + thickness * 0.35f, rail, thickness * 0.22f);
}

void draw_vertical_rail(Renderer& r, float x, float y0, float y1) {
    SDL_Color sl{55, 42, 28, 255};
    SDL_Color rail{120, 114, 96, 255};
    if (theme().bg.r > 100) { sl={120,100,70,255}; rail={90,84,68,255}; }
    float gauge = 9.0f;
    for (float sy = y0; sy < y1; sy += 16.0f)
        r.draw_line(x - gauge - 2, sy, x + gauge + 2, sy, sl, 2.8f);
    r.draw_line(x - gauge*0.5f, y0, x - gauge*0.5f, y1, rail, 2.2f);
    r.draw_line(x + gauge*0.5f, y0, x + gauge*0.5f, y1, rail, 2.2f);
}

void draw_dept_section(Renderer& r, float px, float pw, float y,
                       const std::string& label) {
    if (label.empty()) {
        r.draw_line(px, y + 3.0f, px + pw, y + 3.0f, theme().panel_sep, 0.8f);
        return;
    }
    r.draw_line(px, y + 1.0f, px + pw, y + 1.0f, theme().panel_sep, 0.7f);
    float hy = y + 2.0f, hh = 26.0f;
    SDL_Color hdr_bg = theme().panel_bg;
    hdr_bg.r = (Uint8)std::max(0, (int)hdr_bg.r - 7);
    hdr_bg.g = (Uint8)std::max(0, (int)hdr_bg.g - 9);
    hdr_bg.b = (Uint8)std::max(0, (int)hdr_bg.b - 12);
    r.fill_rect({px, hy, pw, hh}, hdr_bg);
    r.fill_rect({px, hy, 4.0f, hh}, theme().text_accent);
    SDL_Color tail = theme().text_accent;
    tail.a = 70;
    r.fill_rect({px + pw - 4.0f, hy, 4.0f, hh}, tail);
    r.draw_text(label, px + 12.0f, hy + (hh - 18.0f) * 0.5f, theme().text_accent);
    r.draw_line(px, hy + hh, px + pw, hy + hh, theme().panel_sep, 0.7f);
}

void draw_departure_header(Renderer& r, float x, float w, float h, float anim_t,
                           const char* mode_label) {
    r.fill_rect({x, 0.0f, w, h}, {6, 7, 11, 255});
    float lamp_y = h * 0.40f;
    float lx     = x + 18.0f;
    for (int i = 0; i < 3; ++i)
        r.fill_circle(lx + i * 16.0f, lamp_y, 7.5f, {8, 8, 12, 255});
    r.fill_circle(lx,        lamp_y, 5.5f, {52, 10, 10, 255});
    r.fill_circle(lx + 16,   lamp_y, 5.5f, {52, 40, 10, 255});
    float g_pulse = 0.75f + 0.25f * std::sin(anim_t * 2.8f);
    r.fill_circle(lx + 32,   lamp_y, 5.5f,
                  {(Uint8)(28 * g_pulse), (Uint8)(190 * g_pulse), (Uint8)(60 * g_pulse), 255});
    r.fill_circle(lx + 32,   lamp_y, 10.0f,
                  {28, 190, 60, (Uint8)(40 * g_pulse)});
    r.fill_circle(lx + 31.0f, lamp_y - 2.2f, 2.0f, {255, 255, 255, 90});
    r.draw_text("TRACKATORICS CENTRAL",  x + 62.0f, h * 0.10f, {220, 210, 170, 255});
    r.draw_text(std::string("JOURNEY PLANNER  |  ") + mode_label + " MODE",
                x + 62.0f, h * 0.54f, {68, 80, 100, 255});
    std::time_t now = std::time(nullptr);
    std::tm* tm     = std::localtime(&now);
    char clk[12];
    std::snprintf(clk, sizeof(clk), "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec);
    float cw = 0, ch = 0;
    r.measure_text(clk, cw, ch);
    r.draw_text(clk, x + w - cw - 16.0f, h * 0.10f, {210, 168, 46, 255});
    r.draw_line(x, h - 3.5f, x + w, h - 3.5f, {140, 106, 32, 255}, 2.5f);
    r.draw_line(x, h - 0.5f, x + w, h - 0.5f, {60,  44, 12, 255}, 1.0f);
}

void draw_platform_board(Renderer& r, float x, float y, float w, float h,
                         int players, int ai, int diff, bool shuffled,
                         const char* mode_label) {
    static const char* kDiffs[] = {"EASY", "NORMAL", "HARD", "EXPERT"};
    SDL_Color bg = theme().panel_bg;
    bg.r = (Uint8)std::max(0, (int)bg.r - 6);
    bg.g = (Uint8)std::max(0, (int)bg.g - 8);
    bg.b = (Uint8)std::max(0, (int)bg.b - 12);
    r.fill_rect({x, y, w, h}, bg);
    r.draw_rect({x,        y,        w,     h    }, theme().text_accent);
    SDL_Color dim_acc = theme().text_accent;
    dim_acc.r /= 3; dim_acc.g /= 3; dim_acc.b /= 3; dim_acc.a = 200;
    r.draw_rect({x + 2.0f, y + 2.0f, w - 4, h - 4}, dim_acc);
    float hh = 22.0f;
    r.fill_rect({x, y, w, hh}, theme().panel_row_bg);
    r.fill_rect({x, y, 4.0f, hh}, theme().text_accent);
    r.draw_line(x, y + hh, x + w, y + hh, theme().text_accent, 0.8f);
    r.draw_text("NEXT DEPARTURE", x + 10.0f, y + 2.0f, theme().text_accent);
    float row_h = (h - hh - 8.0f) / 4.0f;
    float ry    = y + hh + 4.0f;
    float c1    = x + 12.0f;
    float c2    = x + w * 0.50f;
    SDL_Color kc = theme().hud_dim;
    SDL_Color vc = theme().hand_selected;
    auto row = [&](const char* key, const std::string& val) {
        r.draw_text(key, c1, ry, kc);
        r.draw_text(val.c_str(), c2, ry, vc);
        ry += row_h;
    };
    std::string ai_str = std::to_string(ai) + " x " + kDiffs[std::clamp(diff, 0, 3)];
    row("SERVICE   ", mode_label);
    row("PASSENGERS", std::to_string(players));
    row("AI ABOARD ", ai_str);
    row("CITY PLAN ", shuffled ? "SHUFFLED" : "CLASSIC");
}

static const char kTickerText[] =
    "TRACKATORICS CENTRAL  \xc2\xb7  Lay rail tiles to connect your route  "
    "\xc2\xb7  Every turn takes exactly two tile actions \xe2\x80\x94 no more, no fewer  "
    "\xc2\xb7  All passengers' hands are public knowledge  "
    "\xc2\xb7  Use exchanges to upgrade tiles already in play  "
    "\xc2\xb7  Hard AI scouts all opponents and blocks critical moves  "
    "\xc2\xb7  Expert AI deduces your secret line from your placements \xe2\x80\x94 and detours it  "
    "\xc2\xb7  Stop signs appear automatically beside required buildings  "
    "\xc2\xb7  Click \xe2\x97\x84 to decrease a setting  \xc2\xb7  Click \xe2\x96\xba to increase  "
    "\xc2\xb7  F11: fullscreen  \xc2\xb7  Enter: board train  \xc2\xb7  ";

}  // namespace

void MainMenuScene::render(Application& app, Renderer& r) {
    int sw = app.renderer().width();
    int sh = app.renderer().height();
    float lp_w = layout_lp_w_;
    float px   = layout_px_;
    float pw   = layout_pw_;

    // ── Background ────────────────────────────────────────────────────────────
    r.clear(theme().bg);

    SDL_Color diag = theme().bg;
    diag.r = (Uint8)std::min(255, (int)diag.r + 10);
    diag.g = (Uint8)std::min(255, (int)diag.g + 12);
    diag.b = (Uint8)std::min(255, (int)diag.b + 18);
    for (int i = -sh/40; i < (sw + sh) / 40 + 2; ++i)
        r.draw_line((float)i * 40.0f, 0, (float)i * 40.0f + (float)sh, (float)sh, diag, 1.2f);

    SDL_Color dot = theme().panel_sep;
    dot.a = 45;
    for (int gy = 0; gy < sh; gy += 36)
        for (int gx = 0; gx < sw; gx += 36)
            r.fill_circle((float)gx, (float)gy, 1.0f, dot);

    // ── Left Panel ────────────────────────────────────────────────────────────
    r.fill_rect({0, 0, lp_w, (float)sh}, theme().panel_bg);

    // ── Demo Cutscene ─────────────────────────────────────────────────────────
    {
        float avail_w = lp_w * 0.88f;
        float avail_h = (float)sh * 0.57f;
        float cs  = std::min(avail_w / 5.0f, avail_h / 4.0f);
        float td_w = 5.0f * cs, td_h = 4.0f * cs;
        float bx  = (lp_w - td_w) * 0.5f;
        float by  = (float)sh * 0.03f + (avail_h - td_h) * 0.5f;
        float bx_iso = bx + 2.25f * cs;
        float by_iso = by + 1.125f * cs;

        auto smooth_step = [](float t) { return t * t * (3.0f - 2.0f * t); };
        float vt = 0.0f;
        if      (demo_t_ < 3.0f)   vt = 0.0f;
        else if (demo_t_ < 4.0f)   vt = smooth_step((demo_t_ - 3.0f) / 1.0f);
        else if (demo_t_ < 9.0f)   vt = 1.0f;
        else if (demo_t_ < 10.0f)  vt = 1.0f - smooth_step((demo_t_ - 9.0f) / 1.0f);
        else                       vt = 0.0f;

        auto cell_map = [&](int rr, int cc, float drop_off) -> TileMap {
            TileMap td  = make_topdown_map(bx + cc*cs, by + rr*cs - drop_off, cs);
            TileMap iso = make_iso_map(bx_iso + (cc - rr)*cs*0.5f,
                                       by_iso + (cc + rr)*cs*0.25f - drop_off,
                                       cs * 0.5f, cs * 0.25f);
            return make_lerp_map(std::move(td), std::move(iso), vt);
        };

        auto cell_centre = [&](int rr, int cc) -> SDL_FPoint {
            SDL_FPoint td  = {bx + cc*cs + cs*0.5f, by + rr*cs + cs*0.5f};
            SDL_FPoint iso = {bx_iso + (cc - rr)*cs*0.5f, by_iso + (cc + rr)*cs*0.25f};
            return {td.x + (iso.x - td.x)*vt, td.y + (iso.y - td.y)*vt};
        };

        // Faint cell background grid.
        {
            SDL_Color cell_bg = theme().panel_bg;
            cell_bg.r = (Uint8)std::min(255, (int)cell_bg.r + 9);
            cell_bg.g = (Uint8)std::min(255, (int)cell_bg.g + 9);
            cell_bg.b = (Uint8)std::min(255, (int)cell_bg.b + 16);
            SDL_Color cell_border = theme().panel_sep;
            cell_border.a = 55;
            for (int rr = 0; rr < 4; ++rr) {
                for (int cc = 0; cc < 5; ++cc) {
                    TileMap xf = cell_map(rr, cc, 0.0f);
                    SDL_FPoint corners[4] = {xf(0,0), xf(1,0), xf(1,1), xf(0,1)};
                    r.fill_polygon(corners, 4, cell_bg);
                    r.draw_polygon(corners, 4, cell_border, 0.7f);
                }
            }
        }

        // Tile drop cascade — tiles also reverse-fly-up at end of loop.
        static constexpr float kMaxRevealT = 1.93f;
        for (int i = 0; i < kDemoBoardLen; ++i) {
            const DemoTile& tile = kDemoBoard[i];

            float anim_eff = std::clamp((demo_t_ - tile.reveal_t) / 0.35f, 0.0f, 1.0f);
            if (anim_eff <= 0.0f) continue;
            float drop_eff = (1.0f - anim_eff) * 58.0f;

            if (demo_t_ > 15.0f) {
                float rev_start = 15.0f + (kMaxRevealT - tile.reveal_t) * (0.80f / kMaxRevealT);
                float dis_t = std::clamp((demo_t_ - rev_start) / 0.20f, 0.0f, 1.0f);
                if (dis_t > 0.0f) {
                    anim_eff = 1.0f - dis_t;
                    drop_eff = dis_t * 58.0f;
                }
            }

            if (anim_eff <= 0.0f) continue;
            TileMap xf = cell_map(tile.row, tile.col, drop_eff);
            TileDrawOpts opts{};
            opts.anim_t         = anim_eff;
            opts.thickness_hint = std::max(2.0f, cs * 0.17f);
            opts.seed           = (float)(tile.row * 7 + tile.col * 13);
            draw_tile_geom(r, TileType{tile.shape, tile.rot}, xf, opts);
        }

        // Tram — visible during the Iso driving phase (4.5 → 9.0s).
        if (demo_t_ >= 4.5f && demo_t_ < 9.0f) {
            float car_t   = std::clamp((demo_t_ - 4.5f) / 4.0f, 0.0f, 1.0f);
            int   n_segs  = kDemoRouteLen - 1;
            float prog    = car_t * (float)n_segs;
            int   seg     = std::min((int)prog, n_segs - 1);
            float frac    = prog - (float)seg;

            SDL_FPoint p0 = cell_centre(kDemoRoute[seg].row,   kDemoRoute[seg].col);
            SDL_FPoint p1 = cell_centre(kDemoRoute[seg+1].row, kDemoRoute[seg+1].col);
            float sx = p0.x + (p1.x - p0.x) * frac;
            float sy = p0.y + (p1.y - p0.y) * frac;
            // Tiny vertical bob — sells "rolling stock" without being distracting.
            sy += std::sin(demo_t_ * 9.0f) * 0.6f;

            float dx = p1.x - p0.x, dy = p1.y - p0.y;
            float len = std::sqrt(dx*dx + dy*dy);
            if (len > 0.5f) { dx /= len; dy /= len; } else { dx = 1.0f; dy = 0.0f; }
            float nx = -dy, ny = dx;

            const float cr     = cs * 0.135f;
            const float L_along  = cr * 1.95f;   // half-length
            const float L_across = cr * 0.62f;   // half-width

            // Helper to project (along, across) — both in pixels — to screen.
            auto P = [&](float a, float b) -> SDL_FPoint {
                return {sx + dx * a + nx * b, sy + dy * a + ny * b};
            };

            // Palette
            SDL_Color body{240, 200, 40, 255};
            SDL_Color body_hi{255, 230, 110, 255};
            SDL_Color body_lo{170, 130, 20, 255};
            SDL_Color cab_col{180, 145, 30, 255};
            SDL_Color trim{30, 20, 8, 255};
            SDL_Color win_lit{220, 240, 250, 235};
            SDL_Color win_dark{50, 60, 80, 220};
            SDL_Color shadow{0, 0, 0, 80};
            SDL_Color metal{120, 130, 145, 255};

            // Drop shadow
            const float ox = 3.0f, oy = 4.0f;
            SDL_FPoint sh[8] = {
                P(-L_along*1.02f, -L_across*0.55f),
                P(-L_along*0.85f, -L_across*1.05f),
                P( L_along*0.85f, -L_across*1.05f),
                P( L_along*1.02f, -L_across*0.55f),
                P( L_along*1.02f,  L_across*0.55f),
                P( L_along*0.85f,  L_across*1.05f),
                P(-L_along*0.85f,  L_across*1.05f),
                P(-L_along*1.02f,  L_across*0.55f),
            };
            for (auto& q : sh) { q.x += ox; q.y += oy; }
            r.fill_polygon(sh, 8, shadow);

            // Bogies — small dark trucks at each end
            auto bogie = [&](float along) {
                SDL_FPoint q[4] = {
                    P(along - L_along*0.13f, -L_across*1.00f),
                    P(along + L_along*0.13f, -L_across*1.00f),
                    P(along + L_along*0.13f, -L_across*0.78f),
                    P(along - L_along*0.13f, -L_across*0.78f),
                };
                SDL_FPoint q2[4] = {
                    P(along - L_along*0.13f,  L_across*0.78f),
                    P(along + L_along*0.13f,  L_across*0.78f),
                    P(along + L_along*0.13f,  L_across*1.00f),
                    P(along - L_along*0.13f,  L_across*1.00f),
                };
                r.fill_polygon(q,  4, {26, 28, 34, 235});
                r.fill_polygon(q2, 4, {26, 28, 34, 235});
            };
            bogie( L_along * 0.50f);
            bogie(-L_along * 0.50f);

            // Body — chamfered octagon
            const float chf = 0.18f;
            SDL_FPoint body_oct[8] = {
                P(-L_along,                     -L_across*0.55f),
                P(-L_along + L_along*chf*0.7f,  -L_across),
                P( L_along - L_along*chf*0.7f,  -L_across),
                P( L_along,                     -L_across*0.55f),
                P( L_along,                      L_across*0.55f),
                P( L_along - L_along*chf*0.7f,   L_across),
                P(-L_along + L_along*chf*0.7f,   L_across),
                P(-L_along,                      L_across*0.55f),
            };
            r.fill_polygon(body_oct, 8, body);

            // Highlight + dark band
            SDL_FPoint hl[4] = {
                P(-L_along + L_along*chf*0.5f, -L_across*0.92f),
                P( L_along - L_along*chf*0.5f, -L_across*0.92f),
                P( L_along - L_along*chf*0.5f, -L_across*0.55f),
                P(-L_along + L_along*chf*0.5f, -L_across*0.55f),
            };
            r.fill_polygon(hl, 4, body_hi);
            SDL_FPoint dl[4] = {
                P(-L_along + L_along*chf*0.5f,  L_across*0.92f),
                P( L_along - L_along*chf*0.5f,  L_across*0.92f),
                P( L_along - L_along*chf*0.5f,  L_across*0.55f),
                P(-L_along + L_along*chf*0.5f,  L_across*0.55f),
            };
            r.fill_polygon(dl, 4, body_lo);
            r.draw_polygon(body_oct, 8, trim, 1.4f);

            // Window strip
            const int n_win = 5;
            const float w_full = L_along * 1.40f;
            const float w0     = -w_full * 0.5f;
            const float step   = w_full / (float)n_win;
            for (int i = 0; i < n_win; ++i) {
                float a0 = w0 + i * step + step * 0.12f;
                float a1 = w0 + (i + 1) * step - step * 0.12f;
                SDL_FPoint w[4] = {
                    P(a0, -L_across*0.30f), P(a1, -L_across*0.30f),
                    P(a1,  L_across*0.30f), P(a0,  L_across*0.30f),
                };
                r.fill_polygon(w, 4, (i & 1) ? win_dark : win_lit);
            }

            // Front cab + headlights
            SDL_FPoint cab_front[4] = {
                P(L_along - L_along*0.18f, -L_across*0.55f),
                P(L_along,                 -L_across*0.30f),
                P(L_along,                  L_across*0.30f),
                P(L_along - L_along*0.18f,  L_across*0.55f),
            };
            r.fill_polygon(cab_front, 4, cab_col);
            r.draw_polygon(cab_front, 4, trim, 1.0f);
            SDL_FPoint hL = P(L_along - L_along*0.02f, -L_across*0.18f);
            SDL_FPoint hR = P(L_along - L_along*0.02f,  L_across*0.18f);
            float hr = std::max(2.0f, cr * 0.16f);
            r.fill_circle(hL.x, hL.y, hr * 1.7f, {255, 240, 180, 60});
            r.fill_circle(hR.x, hR.y, hr * 1.7f, {255, 240, 180, 60});
            r.fill_circle(hL.x, hL.y, hr,        {255, 248, 200, 230});
            r.fill_circle(hR.x, hR.y, hr,        {255, 248, 200, 230});

            // Rear cab + tail-lights
            SDL_FPoint cab_rear[4] = {
                P(-L_along + L_along*0.16f, -L_across*0.55f),
                P(-L_along,                 -L_across*0.25f),
                P(-L_along,                  L_across*0.25f),
                P(-L_along + L_along*0.16f,  L_across*0.55f),
            };
            r.fill_polygon(cab_rear, 4, cab_col);
            r.draw_polygon(cab_rear, 4, trim, 1.0f);
            SDL_FPoint tL = P(-L_along + L_along*0.04f, -L_across*0.18f);
            SDL_FPoint tR = P(-L_along + L_along*0.04f,  L_across*0.18f);
            r.fill_circle(tL.x, tL.y, std::max(1.5f, cr*0.12f), {220, 70, 50, 220});
            r.fill_circle(tR.x, tR.y, std::max(1.5f, cr*0.12f), {220, 70, 50, 220});

            // Pantograph (we're in iso during this window)
            const float lift = cr * 0.45f;
            SDL_FPoint base_l = P(-L_along*0.10f, -L_across*0.18f);
            SDL_FPoint base_r = P( L_along*0.10f, -L_across*0.18f);
            SDL_FPoint top_l  = base_l;  top_l.y -= lift;
            SDL_FPoint top_r  = base_r;  top_r.y -= lift;
            r.draw_line(base_l.x, base_l.y, top_r.x, top_r.y, metal, 1.2f);
            r.draw_line(base_r.x, base_r.y, top_l.x, top_l.y, metal, 1.2f);
            SDL_FPoint bar_l = P(-L_along*0.18f, 0.0f);
            SDL_FPoint bar_r = P( L_along*0.18f, 0.0f);
            bar_l.y -= lift + 2.0f; bar_r.y -= lift + 2.0f;
            r.draw_line(bar_l.x, bar_l.y, bar_r.x, bar_r.y, metal, 1.6f);
        }

        // Title reveal overlay: [10–11s] fade in · [11–16s] hold · [16–17s] glitch+fade
        if (demo_t_ >= 10.0f) {
            float raw_alpha, glitch = 0.0f;
            if      (demo_t_ < 11.0f) raw_alpha = (demo_t_ - 10.0f);
            else if (demo_t_ < 16.0f) raw_alpha = 1.0f;
            else {
                glitch    = std::min(1.0f, (demo_t_ - 16.0f) / 0.5f);
                raw_alpha = 1.0f - (demo_t_ - 16.0f) / 1.0f;
            }
            raw_alpha = std::max(0.0f, raw_alpha);
            Uint8 ta = (Uint8)(raw_alpha * 255.0f);

            float tcx = lp_w * 0.5f;
            float tw = 0, th = 0;
            r.measure_text_large("TRACKATORICS", tw, th);
            float tcy = by + td_h * 0.5f - th * 0.5f;

            r.fill_rect({bx, by, td_w, td_h}, {0, 0, 0, (Uint8)(raw_alpha * 155.0f)});

            float rule_w = std::min(td_w * 0.92f, tw + 60.0f);
            r.fill_rect({tcx - rule_w * 0.5f, tcy - 10.0f, rule_w, 2.5f}, {210, 168, 46, ta});
            r.fill_rect({tcx - rule_w * 0.5f, tcy + th + 8.0f, rule_w, 2.5f}, {210, 168, 46, ta});

            if (glitch < 0.01f) {
                for (int g = 4; g >= 1; --g) {
                    float off = (float)g * 3.0f;
                    SDL_Color glow{185, 145, 20, (Uint8)(raw_alpha * 22.0f)};
                    r.draw_text_large_centered("TRACKATORICS", tcx + off, tcy, glow);
                    r.draw_text_large_centered("TRACKATORICS", tcx - off, tcy, glow);
                    r.draw_text_large_centered("TRACKATORICS", tcx, tcy + off * 0.4f, glow);
                }
                r.draw_text_large_centered("TRACKATORICS", tcx, tcy, {240, 205, 50, ta});
            } else {
                float split  = glitch * 16.0f;
                bool flicker = std::fmod(anim_t_ * 22.0f, 1.0f) < glitch * 0.45f;
                if (!flicker) {
                    r.draw_text_large_centered("TRACKATORICS", tcx + split, tcy, {255, 60,  60,  ta});
                    r.draw_text_large_centered("TRACKATORICS", tcx - split, tcy, {0,   220, 200, ta});
                    r.draw_text_large_centered("TRACKATORICS", tcx, tcy,
                                               {240, 205, 50, (Uint8)(ta / 2u)});
                }
                for (int g = 0; g < 4; ++g) {
                    float bar_y = tcy + th * 0.3f + g * 9.0f
                                + std::fmod(anim_t_ * 14.0f + g * 3.7f, 28.0f) - 14.0f;
                    r.fill_rect({bx, bar_y, td_w, 2.0f}, {210, 168, 46, (Uint8)(glitch * 55.0f)});
                }
            }
        }

        // Separator + platform info board.
        float sep_y  = by + td_h + 14.0f;
        draw_track_strip(r, lp_w * 0.18f, lp_w * 0.82f, sep_y, 4.0f);
        float pib_y  = sep_y + 14.0f;
        float pib_x  = lp_w * 0.08f;
        float pib_w  = lp_w * 0.84f;
        float pib_max = (float)sh - 64.0f - pib_y;
        if (pib_max >= 72.0f) {
            float pib_h = std::min(132.0f, pib_max);
            draw_platform_board(r, pib_x, pib_y, pib_w, pib_h,
                                player_count_, ai_count_, ai_difficulty_, shuffled_layout_,
                                kModeNames[game_mode_ % kModeCount]);
        }
        // Action buttons stay visible even when the info board doesn't fit —
        // they are clickable regardless (handle_event has no such gate).
        for (auto& b : left_buttons_) b.draw(r);
    }

    // Scrolling ticker — 32 px tall, 6 px bottom buffer.
    {
        constexpr float tkr_h = 32.0f;
        float tkr_sy = (float)sh - tkr_h - 6.0f;
        float tkr_ty = tkr_sy + (tkr_h - 22.0f) * 0.5f;
        r.fill_rect({0, tkr_sy, lp_w, tkr_h}, {6, 7, 11, 255});
        r.draw_line(0, tkr_sy, lp_w, tkr_sy, theme().panel_sep, 1.0f);

        if (ticker_w_ <= 0.0f) {
            float th = 0;
            r.measure_text(kTickerText, ticker_w_, th);
            ticker_x_ = lp_w;
        }

        SDL_Rect clip{0, (int)tkr_sy, (int)lp_w, (int)tkr_h};
        SDL_SetRenderClipRect(r.sdl(), &clip);
        r.draw_text(kTickerText, ticker_x_, tkr_ty, theme().hud_dim);
        SDL_SetRenderClipRect(r.sdl(), nullptr);
    }

    // ── Vertical Rail Divider ─────────────────────────────────────────────────
    draw_vertical_rail(r, lp_w, 0, (float)sh);

    // ── Right Panel ───────────────────────────────────────────────────────────
    r.fill_rect({lp_w + 10, 0, (float)(sw - (int)lp_w - 10), (float)sh}, theme().panel_bg);

    float hdr_h = 56.0f;
    draw_departure_header(r, lp_w + 10.0f, (float)sw - lp_w - 10.0f, hdr_h, anim_t_,
                          kModeNames[game_mode_ % kModeCount]);

    for (auto& sm : section_marks_)
        draw_dept_section(r, px, pw, sm.y, sm.label);

    for (auto& b : buttons_) b.draw(r);

    // One-line description of the selected mode, under the MODE row. When it
    // doesn't fit the panel it scrolls like a station announcement board:
    // hold at the start so the beginning is readable, glide left, and loop
    // seamlessly back round.
    if (layout_mode_desc_y_ > 0.0f) {
        const char* desc = kModeDescs[game_mode_ % kModeCount];
        float tx = px + 14.0f;
        float ty = layout_mode_desc_y_ + 2.0f;
        float avail = pw - 28.0f;
        if (mode_desc_w_ <= 0.0f) {
            float mh = 0;
            r.measure_text(desc, mode_desc_w_, mh);
        }
        if (mode_desc_w_ <= avail) {
            r.draw_text(desc, tx, ty, theme().hud_dim);
        } else {
            constexpr float kHold = 1.2f;    // readable pause at loop start
            constexpr float kSpeed = 55.0f;  // px/s, matches the ticker's feel
            constexpr float kGap = 72.0f;    // gap between looping copies
            float loop_w  = mode_desc_w_ + kGap;
            float cycle_s = kHold + loop_w / kSpeed;
            float tc      = std::fmod(mode_desc_t_, cycle_s);
            float off     = std::max(0.0f, (tc - kHold) * kSpeed);
            SDL_Rect clip{(int)tx, (int)layout_mode_desc_y_,
                          (int)avail, (int)kModeDescH};
            SDL_SetRenderClipRect(r.sdl(), &clip);
            r.draw_text(desc, tx - off, ty, theme().hud_dim);
            r.draw_text(desc, tx - off + loop_w, ty, theme().hud_dim);
            SDL_SetRenderClipRect(r.sdl(), nullptr);
        }
    }

    // ── Hint strip — 50 px tall, 8 px bottom buffer ───────────────────────────
    float hint_h = 50.0f;
    float hint_y = (float)sh - hint_h - 8.0f;
    r.fill_rect({lp_w + 10, hint_y, (float)(sw - (int)lp_w - 10), hint_h},
                theme().panel_row_bg);
    r.draw_line(lp_w + 10, hint_y, (float)sw, hint_y, theme().text_accent, 0.8f);

    float mid_x = lp_w + ((float)sw - lp_w) * 0.5f;
    r.draw_text_centered(
        "[ENTER] BOARD TRAIN  \xc2\xb7  [ESC] ALIGHT  \xc2\xb7  [F11] FULLSCREEN",
        mid_x, hint_y + 7.0f, theme().hud_dim);
    r.draw_text_centered(
        "CLICK \xe2\x97\x84 TO DECREASE  \xc2\xb7  CLICK \xe2\x96\xba TO INCREASE",
        mid_x, hint_y + 27.0f, theme().hud_dim);
}

}  // namespace linie2
