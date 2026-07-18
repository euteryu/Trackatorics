#include "scenes/game_scene.hpp"

#define _USE_MATH_DEFINES
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <algorithm>
#include <random>

#include "app/application.hpp"
#include "render/easings.hpp"
#include "render/theme.hpp"

namespace linie2 {

namespace {
std::mt19937& effect_rng() {
    static std::mt19937 rng{0xCAFEBABE};
    return rng;
}
}  // namespace

void GameScene::spawn_confetti_() {
    auto w = game_.winner();
    if (!w) return;
    SDL_Color base = theme().player_colors[*w % 6];
    std::mt19937 rng(0xC0FFEE);
    std::uniform_real_distribution<float> u01(0.f, 1.f);
    int count = 220;
    confetti_.reserve(count);
    float bx = layout_.board_rect.x + layout_.board_rect.w * 0.5f;
    float by = layout_.board_rect.y + layout_.board_rect.h * 0.5f;
    for (int i = 0; i < count; ++i) {
        Confetti c;
        c.x = bx + (u01(rng) - 0.5f) * 60.0f;
        c.y = by - 20.0f;
        float angle = -static_cast<float>(M_PI) * 0.5f + (u01(rng) - 0.5f) * 1.4f;
        float speed = 280.0f + u01(rng) * 380.0f;
        c.vx = std::cos(angle) * speed;
        c.vy = std::sin(angle) * speed;
        c.spin = (u01(rng) - 0.5f) * 12.0f;
        c.rot  = u01(rng) * 6.28f;
        Uint8 r2 = (Uint8)std::min(255.0f, base.r * (0.6f + u01(rng) * 0.7f));
        Uint8 g2 = (Uint8)std::min(255.0f, base.g * (0.6f + u01(rng) * 0.7f));
        Uint8 b2 = (Uint8)std::min(255.0f, base.b * (0.6f + u01(rng) * 0.7f));
        c.color = {r2, g2, b2, 255};
        c.life = 4.5f + u01(rng) * 2.0f;
        confetti_.push_back(c);
    }
}

void GameScene::update_confetti_(float dt) {
    for (auto& c : confetti_) {
        c.vy += 360.0f * dt;
        c.vx *= std::pow(0.6f, dt);
        c.x  += c.vx * dt;
        c.y  += c.vy * dt;
        c.rot += c.spin * dt;
        c.life -= dt;
    }
    confetti_.erase(std::remove_if(confetti_.begin(), confetti_.end(),
        [](const Confetti& c) { return c.life <= 0.0f; }), confetti_.end());
}

void GameScene::draw_confetti_(Renderer& r) {
    for (const auto& c : confetti_) {
        float s = 6.0f;
        SDL_Color col = c.color;
        col.a = (Uint8)std::clamp(255.0f * std::min(1.0f, c.life), 0.0f, 255.0f);
        float cs = std::cos(c.rot) * s;
        float sn = std::sin(c.rot) * s;
        SDL_FPoint q[4] = {
            {c.x - cs, c.y - sn},
            {c.x + sn, c.y - cs},
            {c.x + cs, c.y + sn},
            {c.x - sn, c.y + cs},
        };
        r.fill_polygon(q, 4, col);
    }
}

void GameScene::draw_player_route_(Renderer& r, int playerIdx, float alpha_scale,
                                   float reveal_frac) {
    const Player& p = game_.players()[playerIdx];
    if (p.waypoints.size() < 2) return;
    SDL_Color col = theme().player_colors[p.color_idx % 6];
    col.a = static_cast<Uint8>(230 * alpha_scale);
    ViewMode vm = (view_t_ > 0.5f) ? ViewMode::Iso : ViewMode::TopDown;
    auto map = [&](Coord c) -> SDL_FPoint {
        return cell_center_screen(layout_, vm, view_t_, c);
    };
    float lw = std::max(3.0f, layout_.cell_size * 0.28f);
    int total = (int)p.waypoints.size();
    float revealed = std::clamp(reveal_frac, 0.0f, 1.0f) * (float)(total - 1);
    int   full_segs = (int)std::floor(revealed);
    float partial_t = revealed - (float)full_segs;
    SDL_FPoint prev = map(p.waypoints[0]);
    for (int i = 1; i <= full_segs; ++i) {
        SDL_FPoint cur = map(p.waypoints[i]);
        r.draw_line(prev.x, prev.y, cur.x, cur.y, col, lw);
        prev = cur;
    }
    if (full_segs < total - 1 && partial_t > 0.001f) {
        SDL_FPoint nxt = map(p.waypoints[full_segs + 1]);
        SDL_FPoint frac{prev.x + (nxt.x - prev.x) * partial_t,
                        prev.y + (nxt.y - prev.y) * partial_t};
        r.draw_line(prev.x, prev.y, frac.x, frac.y, col, lw);
    }
    SDL_Color dot_outer{255, 255, 255, static_cast<Uint8>(200 * alpha_scale)};
    for (int i = 0; i <= full_segs && i < total; ++i) {
        SDL_FPoint pt = map(p.waypoints[i]);
        r.fill_circle(pt.x, pt.y, std::max(5.0f, layout_.cell_size * 0.18f), dot_outer);
        r.fill_circle(pt.x, pt.y, std::max(3.0f, layout_.cell_size * 0.12f), col);
    }
}

void GameScene::draw_winning_route_(Renderer& r) {
    auto w = game_.winner();
    if (!w) return;
    draw_player_route_(r, *w, 1.0f, 1.0f);
}

// ── Particles: puffs (dust on tile place) and sparkles (stop-sign / contract)

void GameScene::spawn_puff_(float x, float y, SDL_Color c, int count) {
    auto& rng = effect_rng();
    std::uniform_real_distribution<float> u01(0.f, 1.f);
    particles_.reserve(particles_.size() + count);
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind     = Particle::Kind::Puff;
        p.x        = x + (u01(rng) - 0.5f) * 8.0f;
        p.y        = y + (u01(rng) - 0.5f) * 4.0f;
        float ang  = u01(rng) * 6.28318f;
        float spd  = 30.0f + u01(rng) * 60.0f;
        p.vx       = std::cos(ang) * spd;
        p.vy       = std::sin(ang) * spd - 12.0f;  // slight upward bias
        p.size     = 4.0f + u01(rng) * 4.0f;
        p.life_max = 0.45f + u01(rng) * 0.30f;
        p.life     = p.life_max;
        // Tint: blend player colour with warm dust
        SDL_Color dust{220, 210, 190, 200};
        p.color.r = (Uint8)((c.r + dust.r) / 2);
        p.color.g = (Uint8)((c.g + dust.g) / 2);
        p.color.b = (Uint8)((c.b + dust.b) / 2);
        p.color.a = 200;
        particles_.push_back(p);
    }
}

void GameScene::spawn_sparkle_(float x, float y, SDL_Color c, int count) {
    auto& rng = effect_rng();
    std::uniform_real_distribution<float> u01(0.f, 1.f);
    particles_.reserve(particles_.size() + count);
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind     = Particle::Kind::Sparkle;
        p.x        = x;
        p.y        = y;
        float ang  = u01(rng) * 6.28318f;
        float spd  = 40.0f + u01(rng) * 90.0f;
        p.vx       = std::cos(ang) * spd;
        p.vy       = std::sin(ang) * spd - 30.0f;
        p.size     = 3.0f + u01(rng) * 3.0f;
        p.spin     = (u01(rng) - 0.5f) * 14.0f;
        p.rot      = u01(rng) * 6.28f;
        p.life_max = 0.55f + u01(rng) * 0.30f;
        p.life     = p.life_max;
        p.color    = c;
        particles_.push_back(p);
    }
}

void GameScene::update_particles_(float dt) {
    for (auto& p : particles_) {
        p.life -= dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        if (p.kind == Particle::Kind::Puff) {
            // Drag + slight gravity. Puffs slow and rise gently.
            p.vx *= std::pow(0.10f, dt);
            p.vy = p.vy * std::pow(0.10f, dt) + 18.0f * dt;
            p.size += dt * 8.0f;  // expand as they drift
        } else {
            // Sparkles: gravity + spin
            p.vy += 180.0f * dt;
            p.rot += p.spin * dt;
        }
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
        [](const Particle& p) { return p.life <= 0.0f; }), particles_.end());
}

void GameScene::draw_particles_(Renderer& r) {
    for (const auto& p : particles_) {
        float t = std::clamp(p.life / p.life_max, 0.0f, 1.0f);
        if (p.kind == Particle::Kind::Puff) {
            // Soft circle, fading + growing
            float a_t  = ease_out_cubic(t);
            Uint8 a    = (Uint8)(p.color.a * a_t);
            SDL_Color c{p.color.r, p.color.g, p.color.b, a};
            r.fill_circle(p.x, p.y, p.size, c);
        } else {
            // Diamond sparkle
            float a    = (Uint8)(p.color.a * t);
            SDL_Color c{p.color.r, p.color.g, p.color.b, (Uint8)a};
            float s    = p.size * (0.5f + 0.5f * t);
            float cs2  = std::cos(p.rot) * s;
            float sn2  = std::sin(p.rot) * s;
            SDL_FPoint q[4] = {
                {p.x - cs2, p.y - sn2},
                {p.x + sn2, p.y - cs2},
                {p.x + cs2, p.y + sn2},
                {p.x - sn2, p.y + cs2},
            };
            r.fill_polygon(q, 4, c);
        }
    }
}

// ── Score popups: "+3 coins" / "+5 VP" floating text ─────────────────────────

void GameScene::spawn_score_popup_(float x, float y, std::string text, SDL_Color c) {
    ScorePopup pop;
    pop.x = x;
    pop.y = y;
    pop.vy = -42.0f;
    pop.life_max = 1.4f;
    pop.life     = pop.life_max;
    pop.color    = c;
    pop.text     = std::move(text);
    score_popups_.push_back(std::move(pop));
}

void GameScene::update_score_popups_(float dt) {
    for (auto& p : score_popups_) {
        p.life -= dt;
        // Drift up — slightly slower as time passes.
        float t  = 1.0f - std::clamp(p.life / p.life_max, 0.0f, 1.0f);
        float damp = 1.0f - 0.7f * t;
        p.y += p.vy * dt * damp;
    }
    score_popups_.erase(std::remove_if(score_popups_.begin(), score_popups_.end(),
        [](const ScorePopup& p) { return p.life <= 0.0f; }), score_popups_.end());
}

void GameScene::draw_score_popups_(Renderer& r) {
    for (const auto& p : score_popups_) {
        float t  = std::clamp(p.life / p.life_max, 0.0f, 1.0f);
        // Fade-in fast, hold, fade-out slow.
        float in_t  = std::clamp((1.0f - t) * 5.0f, 0.0f, 1.0f);
        float out_t = std::clamp(t * 1.4f, 0.0f, 1.0f);
        float alpha = std::min(in_t, out_t);
        // Slight scale-in pop using ease_out_back; subtle wobble for liveliness.
        float scale_e = ease_out_back(in_t);
        float wobble  = (1.0f - in_t) * std::sin((1.0f - in_t) * 18.0f) * 2.0f;

        float tw = 0, th = 0;
        r.measure_text_large(p.text, tw, th);
        float draw_y = p.y - th * 0.5f * scale_e;
        float draw_x = p.x;

        // Layered shadow underneath for weight.
        SDL_Color sh{0, 0, 0, (Uint8)(170 * alpha)};
        for (int k = 1; k <= 3; ++k) {
            r.draw_text_large_centered(p.text, draw_x + (float)k, draw_y + (float)k * 1.0f, sh);
        }
        // Bright main color.
        SDL_Color c = p.color;
        c.a = (Uint8)(255 * alpha);
        r.draw_text_large_centered(p.text, draw_x + wobble, draw_y, c);
        // Inner highlight (slight upward offset) for sheen.
        SDL_Color hi{(Uint8)std::min(255, c.r + 50),
                     (Uint8)std::min(255, c.g + 50),
                     (Uint8)std::min(255, c.b + 50),
                     (Uint8)(130 * alpha)};
        r.draw_text_large_centered(p.text, draw_x + wobble, draw_y - 1.0f, hi);
    }
}

// ── Detect coin/VP deltas and spawn popups at appropriate locations ───────────

void GameScene::detect_score_deltas_() {
    int n = (int)game_.players().size();
    if ((int)prev_coins_.size() != n) prev_coins_.assign(n, 0);
    if ((int)prev_vp_.size()    != n) prev_vp_.assign(n, 0);

    for (int i = 0; i < n; ++i) {
        const Player& q = game_.players()[i];
        int dc = q.coins - prev_coins_[i];
        int dv = q.vp    - prev_vp_[i];
        // Find a good anchor: streetcar position when driving, otherwise the
        // player's HUD location (active card for active, row otherwise).
        auto hud_anchor = [&]() -> std::pair<float,float> {
            if (i == game_.active_player_index()) {
                return {layout_.active_card_rect.x + layout_.active_card_rect.w * 0.5f,
                        layout_.active_card_rect.y + 70.0f};
            }
            // Other player row anchor
            int active_idx = game_.active_player_index();
            int row_idx = 0;
            for (int qi = 0; qi < i; ++qi)
                if (qi != active_idx) ++row_idx;
            float ry = layout_.active_card_rect.y + layout_.active_card_rect.h + 8.0f
                     + row_idx * (layout_.other_player_row_h + 2.0f);
            return {layout_.right_panel.x + layout_.right_panel.w - 60.0f, ry + 14.0f};
        };
        auto anchor = [&]() -> std::pair<float,float> {
            if (q.streetcar) {
                ViewMode vm = (view_t_ > 0.5f) ? ViewMode::Iso : ViewMode::TopDown;
                SDL_FPoint pt = cell_center_screen(layout_, vm, view_t_, *q.streetcar);
                return {pt.x, pt.y - 30.0f};
            }
            return hud_anchor();
        };
        if (dc > 0) {
            auto [x, y] = anchor();
            spawn_score_popup_(x, y, "+" + std::to_string(dc) + " coins", {240, 210, 70, 255});
        } else if (dc < 0 && i == game_.active_player_index()) {
            // Spending coins (buying tile, paying auction): subdued grey popup.
            auto [x, y] = hud_anchor();
            spawn_score_popup_(x, y, std::to_string(dc) + " coins", {180, 180, 180, 255});
        }
        if (dv > 0) {
            auto [x, y] = anchor();
            spawn_score_popup_(x, y + 18.0f,
                "+" + std::to_string(dv) + " VP", {180, 230, 110, 255});
        }
        prev_coins_[i] = q.coins;
        prev_vp_[i]    = q.vp;
    }
}

void GameScene::draw_die_animation_(Renderer& r) {
    if (die_anim_t_ <= 0.0f) return;
    float t = die_anim_t_;
    constexpr float kSpinEnd   = 0.55f;   // through 0..0.55 we cycle faces
    constexpr float kSettleEnd = 0.72f;   // 0.55..0.72 = scale bounce on the real face
    constexpr float kFadeEnd   = 1.0f;    // 0.72..1.0  = hold + fade out

    // What face should be visible right now.
    DieFace shown = die_anim_face_;
    if (t < kSpinEnd) {
        static const DieFace faces[] = {DieFace::N1, DieFace::N2, DieFace::N3,
                                        DieFace::N4, DieFace::Stop};
        int idx = (int)(t * 60.0f) % 5;
        shown = faces[idx];
    }

    // Visual envelope.
    float scale = 1.0f;
    float wobble = 0.0f;
    Uint8 alpha  = 255;
    if (t < kSpinEnd) {
        wobble = std::sin(t * 38.0f) * 5.0f;
        scale  = 1.0f + 0.05f * std::sin(t * 22.0f);
    } else if (t < kSettleEnd) {
        float s = (t - kSpinEnd) / (kSettleEnd - kSpinEnd);
        scale   = 1.0f + 0.18f * (1.0f - s) * std::sin(s * 12.0f);
    } else {
        float s = (t - kSettleEnd) / (kFadeEnd - kSettleEnd);
        alpha = (Uint8)(std::clamp(1.0f - s, 0.0f, 1.0f) * 255.0f);
    }

    // Geometry: top-right of the board area.
    const float box = 78.0f;
    float bx = layout_.board_rect.x + layout_.board_rect.w - box - 18.0f + wobble;
    float by = layout_.board_rect.y + 18.0f;
    float draw_w = box * scale;
    float draw_h = box * scale;
    float dx = bx + (box - draw_w) * 0.5f;
    float dy = by + (box - draw_h) * 0.5f;

    SDL_Color body  {245, 240, 228, alpha};
    SDL_Color body_d{215, 205, 188, alpha};
    SDL_Color border{30, 22, 8, alpha};
    SDL_Color pip   {28, 28, 32, alpha};

    // Shadow.
    r.fill_rect({dx + 4, dy + 5, draw_w, draw_h},
                {0, 0, 0, (Uint8)(110 * alpha / 255)});
    // Body + bevel.
    r.fill_rect({dx, dy, draw_w, draw_h}, body);
    r.fill_rect({dx + draw_w * 0.06f, dy + draw_h * 0.06f,
                 draw_w * 0.88f, draw_h * 0.88f}, body_d);
    r.draw_rect({dx, dy, draw_w, draw_h}, border);

    float cx = dx + draw_w * 0.5f;
    float cy = dy + draw_h * 0.5f;
    float pip_r = draw_w * 0.085f;
    float off   = draw_w * 0.24f;
    auto pp = [&](float px, float py) {
        r.fill_circle(px, py, pip_r, pip);
        r.fill_circle(px - pip_r * 0.3f, py - pip_r * 0.3f,
                      pip_r * 0.35f, {255, 255, 255, alpha});
    };
    switch (shown) {
        case DieFace::N1:
            pp(cx, cy);
            break;
        case DieFace::N2:
            pp(cx - off, cy - off); pp(cx + off, cy + off);
            break;
        case DieFace::N3:
            pp(cx - off, cy - off); pp(cx, cy); pp(cx + off, cy + off);
            break;
        case DieFace::N4:
            pp(cx - off, cy - off); pp(cx + off, cy - off);
            pp(cx - off, cy + off); pp(cx + off, cy + off);
            break;
        case DieFace::Stop: {
            // Red "STOP" octagon nested inside the die face.
            SDL_Color stop_red{220, 60, 50, alpha};
            float rad = draw_w * 0.32f;
            SDL_FPoint oct[8];
            for (int i = 0; i < 8; ++i) {
                float a = (M_PI / 8.0f) + i * (M_PI / 4.0f);
                oct[i].x = cx + std::cos(a) * rad;
                oct[i].y = cy + std::sin(a) * rad;
            }
            r.fill_polygon(oct, 8, stop_red);
            r.draw_polygon(oct, 8, {255, 255, 255, alpha}, 1.5f);
            r.draw_text_centered("H", cx, cy - 10.0f, {255, 255, 255, alpha});
            break;
        }
    }
}

// ── AI just-placed cell glow ─────────────────────────────────────────────────

void GameScene::draw_ai_place_glow_(Renderer& r) {
    if (ai_place_glow_t_ <= 0.0f || !ai_place_glow_coord_) return;
    float t = ai_place_glow_t_;
    SDL_Color base = theme().player_colors[ai_place_glow_color_idx_ % 6];
    ViewMode vm = (view_t_ > 0.5f) ? ViewMode::Iso : ViewMode::TopDown;
    SDL_FPoint center = cell_center_screen(layout_, vm, view_t_, *ai_place_glow_coord_);
    // Two expanding rings, staggered.
    for (int k = 0; k < 2; ++k) {
        float phase = std::fmod(t + k * 0.4f, 1.0f);
        if (phase > 0.95f) continue;
        float radius = layout_.cell_size * (0.30f + phase * 0.70f);
        float thick  = std::max(2.5f, layout_.cell_size * 0.06f);
        Uint8 alpha  = (Uint8)(220 * (1.0f - phase));
        SDL_Color ring{base.r, base.g, base.b, alpha};
        // Approximate ring as N small line segments.
        const int seg = 36;
        for (int i = 0; i < seg; ++i) {
            float a0 = (float)i / seg * 2.0f * (float)M_PI;
            float a1 = (float)(i + 1) / seg * 2.0f * (float)M_PI;
            r.draw_line(center.x + std::cos(a0) * radius, center.y + std::sin(a0) * radius,
                        center.x + std::cos(a1) * radius, center.y + std::sin(a1) * radius,
                        ring, thick);
        }
    }
}

// ── Smooth streetcar movement (visual lerp through waypoints) ────────────────

void GameScene::update_streetcar_smoothing_(float dt) {
    int n = (int)game_.players().size();
    if ((int)visual_drive_t_.size() != n) {
        visual_drive_t_.assign(n, 0.0f);
        prev_drive_idx_.assign(n, 0);
        drive_delay_.assign(n, 0.0f);
    }
    for (int i = 0; i < n; ++i) {
        const Player& q = game_.players()[i];
        if (q.state != PlayerState::Driving || q.waypoints.empty()) {
            visual_drive_t_[i] = (float)q.next_required_index;
            prev_drive_idx_[i] = q.next_required_index;
            drive_delay_[i]    = 0.0f;
            continue;
        }
        // Detect a fresh advance — let the die roll animation read first
        // before the streetcar starts visibly moving.
        if (q.next_required_index > prev_drive_idx_[i]) {
            drive_delay_[i] = 0.45f;
            prev_drive_idx_[i] = q.next_required_index;
        }
        if (drive_delay_[i] > 0.0f) {
            drive_delay_[i] = std::max(0.0f, drive_delay_[i] - dt);
            continue;
        }
        float target = (float)q.next_required_index;
        if (target < visual_drive_t_[i]) visual_drive_t_[i] = target;
        else if (visual_drive_t_[i] < target) {
            float remaining = target - visual_drive_t_[i];
            float speed = 6.0f + remaining * 2.0f;
            visual_drive_t_[i] = std::min(target, visual_drive_t_[i] + dt * speed);
        }
    }
}

void GameScene::draw_turn_banner_(Renderer& r, Application& app) {
    if (turn_banner_t_ <= 0.0f || turn_banner_player_ < 0) return;
    if (turn_banner_player_ >= (int)game_.players().size()) return;

    const Player& q  = game_.players()[turn_banner_player_];
    SDL_Color    pc  = theme().player_colors[q.color_idx % 6];

    // Three-phase animation: slide in (0..0.25), hold (0.25..0.65), slide out (0.65..1.0)
    float t = turn_banner_t_;
    float slide_x;       // 0 = on screen at target, 1 = fully off-screen right
    float alpha;
    if (t < 0.25f) {
        float s = t / 0.25f;
        slide_x = 1.0f - ease_out_back(s, 1.4f);
        alpha   = ease_out_quad(s);
    } else if (t < 0.65f) {
        slide_x = 0.0f;
        alpha   = 1.0f;
    } else {
        float s = (t - 0.65f) / 0.35f;
        slide_x = s * s;  // ease-in into off-screen
        alpha   = 1.0f - s;
    }

    int sw = app.renderer().width();
    int sh = app.renderer().height();
    (void)sh;

    // Banner geometry: a rounded rectangle sitting near the top-center of the
    // BOARD area (not overlapping the right panel).
    const float bw = 460.0f;
    const float bh = 78.0f;
    float bx_target = layout_.board_rect.x + (layout_.board_rect.w - bw) * 0.5f;
    float by        = layout_.board_rect.y + 24.0f;
    float bx        = bx_target + slide_x * (sw - bx_target + 20.0f);

    // Shadow
    r.fill_rect({bx + 5, by + 6, bw, bh}, {0, 0, 0, (Uint8)(120 * alpha)});

    // Body — dark plate with a colour stripe on the leading (left) edge.
    SDL_Color body_bg{18, 22, 32, (Uint8)(245 * alpha)};
    SDL_Color border {180, 148, 64, (Uint8)(200 * alpha)};
    r.fill_rect({bx, by, bw, bh}, body_bg);
    r.draw_rect({bx, by, bw, bh}, border);
    r.fill_rect({bx, by, 12.0f, bh}, {pc.r, pc.g, pc.b, (Uint8)(255 * alpha)});

    // Inner bevel
    r.draw_rect({bx + 4, by + 4, bw - 8, bh - 8},
                {pc.r, pc.g, pc.b, (Uint8)(70 * alpha)});

    // Player marker dot
    float dot_x = bx + 36.0f;
    float dot_y = by + bh * 0.5f;
    r.fill_circle(dot_x, dot_y, 14.0f,
                  {pc.r, pc.g, pc.b, (Uint8)(255 * alpha)});
    r.fill_circle(dot_x, dot_y, 9.0f,
                  {(Uint8)(pc.r * 0.5f), (Uint8)(pc.g * 0.5f),
                   (Uint8)(pc.b * 0.5f), (Uint8)(255 * alpha)});
    // Line number on the marker
    SDL_Color line_col{255, 255, 255, (Uint8)(220 * alpha)};
    r.draw_text_centered(std::to_string(q.line.line), dot_x, dot_y - 10.0f, line_col);

    // Caption
    std::string title = q.is_ai ? "CPU TURN" : "YOUR TURN";
    SDL_Color title_col{220, 200, 110, (Uint8)(255 * alpha)};
    r.draw_text(title, bx + 64.0f, by + 12.0f, title_col);

    // Subtitle: player name
    std::string name = q.name;
    SDL_Color name_col{(Uint8)std::min(255, pc.r + 40),
                       (Uint8)std::min(255, pc.g + 40),
                       (Uint8)std::min(255, pc.b + 40), (Uint8)(255 * alpha)};
    r.draw_text(name, bx + 64.0f, by + 36.0f, name_col);

    // Tiny route hint on the right (line label, never the actual route in
    // non-dev so we don't leak info to spectators).
    std::string side = "L" + std::to_string(q.line.line);
    float sw2 = 0, sh2 = 0;
    r.measure_text(side, sw2, sh2);
    r.draw_text(side, bx + bw - sw2 - 18.0f, by + bh * 0.5f - sh2 * 0.5f,
                {pc.r, pc.g, pc.b, (Uint8)(220 * alpha)});
}

void GameScene::draw_ai_thinking_(Renderer& r) {
    if (game_.phase() == GamePhase::GameOver) return;
    if (!game_.active_player().is_ai) return;
    if (ai_timer_ <= 0.0f) return;

    float t = ai_timer_;
    SDL_Color pcol = theme().player_colors[game_.active_player().color_idx % 6];

    // Bubble geometry: bottom-left of the board area.
    const float bw = 168.0f, bh = 38.0f;
    float bx = layout_.board_rect.x + 14.0f;
    float by = layout_.board_rect.y + layout_.board_rect.h - bh - 14.0f;

    // Soft drop shadow.
    r.fill_rect({bx + 3, by + 4, bw, bh}, {0, 0, 0, 110});

    // Cloud body — central rect plus four bumps so it reads as a thought
    // bubble instead of a flat pill.
    SDL_Color body_bg{30, 36, 50, 235};
    SDL_Color body_bd{(Uint8)std::min(255, pcol.r + 40),
                      (Uint8)std::min(255, pcol.g + 40),
                      (Uint8)std::min(255, pcol.b + 40), 230};
    r.fill_rect({bx, by, bw, bh}, body_bg);
    r.fill_circle(bx,           by + bh * 0.5f, bh * 0.45f, body_bg);
    r.fill_circle(bx + bw,      by + bh * 0.5f, bh * 0.45f, body_bg);
    r.fill_circle(bx + bw*0.30f, by,            bh * 0.30f, body_bg);
    r.fill_circle(bx + bw*0.70f, by,            bh * 0.30f, body_bg);
    r.fill_circle(bx + bw*0.30f, by + bh,       bh * 0.28f, body_bg);
    r.fill_circle(bx + bw*0.70f, by + bh,       bh * 0.28f, body_bg);
    r.draw_rect({bx, by, bw, bh}, body_bd);

    // Trailing tail bubbles toward the active player's tram (or right side).
    float tail_x_target = layout_.board_rect.x + layout_.board_rect.w * 0.5f;
    float tail_y_target = by - 30.0f;
    float dx = tail_x_target - (bx + bw * 0.5f);
    float dy = tail_y_target - (by + bh * 0.5f);
    float len = std::sqrt(dx*dx + dy*dy);
    if (len > 0.5f) { dx /= len; dy /= len; } else { dx = 0; dy = -1; }
    for (int i = 0; i < 3; ++i) {
        float d = 22.0f + i * 14.0f;
        float rsz = 5.5f - i * 1.2f;
        float bob = std::sin(t * 4.0f + i * 0.6f) * 1.5f;
        r.fill_circle(bx + bw * 0.5f + dx * d,
                      by + bh * 0.5f + dy * d + bob,
                      rsz, body_bg);
        r.draw_circle(bx + bw * 0.5f + dx * d,
                      by + bh * 0.5f + dy * d + bob,
                      rsz, body_bd, 1.0f);
    }

    // Player marker dot inside the bubble.
    r.fill_circle(bx + 16.0f, by + bh * 0.5f, 8.0f, pcol);
    r.fill_circle(bx + 16.0f, by + bh * 0.5f, 5.0f,
                  {(Uint8)(pcol.r * 0.5f), (Uint8)(pcol.g * 0.5f),
                   (Uint8)(pcol.b * 0.5f), 255});

    // Caption + animated dots.
    SDL_Color tx{220, 215, 200, 255};
    r.draw_text("CPU thinking", bx + 32.0f, by + 11.0f, tx);
    int dots_n = 1 + ((int)(t * 4.0f)) % 4;
    std::string dots(dots_n, '.');
    r.draw_text(dots, bx + 32.0f + 100.0f, by + 11.0f,
                {pcol.r, pcol.g, pcol.b, 255});
}

// ── Economy Mode Slot Machine ──────────────────────────────────────────────
// A horizontal gauge with 5 segments (1,2,3,4,H). A needle oscillates back
// and forth. The player presses Space to lock the needle, which determines
// the die face. After locking there's a brief settle animation, then the
// result is applied.

static const DieFace kSlotFaces[] = {
    DieFace::N1, DieFace::N2, DieFace::N3, DieFace::N4, DieFace::Stop
};
static const int kSlotCount = 5;

// The needle position is a sawtooth mapped through a sine so it feels like
// a bouncing pendulum. Returns 0..1 position across the gauge.
static float slot_needle_pos(float t) {
    // Speeds up subtly over time to add tension.
    float freq = 1.4f + t * 0.25f;
    return 0.5f + 0.5f * std::sin(t * freq * (float)(2.0 * M_PI));
}

DieFace GameScene::slot_current_face_() const {
    float pos = slot_needle_pos(slot_t_);
    int idx = std::clamp((int)(pos * kSlotCount), 0, kSlotCount - 1);
    return kSlotFaces[idx];
}

void GameScene::start_slot_machine_() {
    slot_active_  = true;
    slot_t_       = 0.0f;
    slot_locked_  = false;
    slot_lock_t_  = 0.0f;
    slot_result_  = DieFace::N1;
    status_msg_   = "Press SPACE to lock!";
    status_timer_ = 4.0f;
}

void GameScene::update_slot_machine_(float dt) {
    if (!slot_active_) return;
    if (!slot_locked_) {
        slot_t_ += dt;
    } else {
        slot_lock_t_ += dt;
        if (slot_lock_t_ >= 0.7f) {
            finish_slot_machine_();
        }
    }
}

void GameScene::finish_slot_machine_() {
    slot_active_ = false;
    // Apply the locked face directly (bypassing random roll).
    if (app_) app_->audio().die_roll();
    die_anim_face_ = slot_result_;
    die_anim_t_    = 0.001f;
    int n = game_.drive(slot_result_);
    status_msg_ = "Locked " + std::string(slot_result_ == DieFace::Stop ? "H"
                  : std::to_string((int)slot_result_)) + " — moved " + std::to_string(n);
    status_timer_ = 1.6f;
    const Player& p = game_.active_player();
    if (p.streetcar) {
        const auto& slot = game_.board().at(*p.streetcar);
        if (slot && slot->has_stop_sign) {
            stop_flash_coord_ = *p.streetcar;
            stop_flash_t_ = 1.0f;
            if (app_) app_->audio().stop_sign();
        }
    }
    if (app_ && game_.phase() == GamePhase::GameOver) app_->audio().win();
}

void GameScene::draw_slot_machine_(Renderer& r) {
    // Draw a horizontal gauge panel centred on screen.
    // Centre the panel on the board area.
    float bx = layout_.board_rect.x;
    float by = layout_.board_rect.y;
    float bw = layout_.board_rect.w;
    float bh = layout_.board_rect.h;

    constexpr float kW  = 480.0f;
    constexpr float kH  = 120.0f;
    float px = bx + (bw - kW) * 0.5f;
    float py = by + bh * 0.5f - 80.0f;

    // Panel background
    SDL_Color bg{20, 20, 30, 230};
    SDL_Color border{180, 160, 80, 255};
    r.fill_rect({px - 4, py - 4, kW + 8, kH + 8}, border);
    r.fill_rect({px, py, kW, kH}, bg);

    // Title
    SDL_Color title_c{230, 210, 100, 255};
    r.draw_text_large_centered("SKILL ROLL", px + kW * 0.5f, py + 8.0f, title_c);

    // Segment strips
    constexpr float segW = kW / kSlotCount;
    static const SDL_Color kSegColors[kSlotCount] = {
        {60, 180, 60, 255},   // 1 — green (low, safe)
        {80, 200, 80, 255},   // 2
        {200, 190, 60, 255},  // 3 — yellow (medium)
        {220, 130, 40, 255},  // 4 — orange (high)
        {200, 60,  60, 255},  // H — red (stop!)
    };
    static const char* kSegLabels[kSlotCount] = {"1","2","3","4","H"};
    float segY = py + 30.0f;
    float segH = 50.0f;
    for (int i = 0; i < kSlotCount; ++i) {
        float sx = px + i * segW;
        SDL_Color c = kSegColors[i];
        // Dim segments that aren't the current one when locked.
        if (slot_locked_) {
            int locked_idx = std::clamp((int)(slot_needle_pos(slot_t_) * kSlotCount),
                                        0, kSlotCount - 1);
            if (i != locked_idx) c = {(Uint8)(c.r/3), (Uint8)(c.g/3), (Uint8)(c.b/3), 255};
        }
        r.fill_rect({sx + 2, segY, segW - 4, segH}, c);
        SDL_Color lc{255,255,255,255};
        r.draw_text_large_centered(kSegLabels[i], sx + segW * 0.5f, segY + segH * 0.5f - 10.0f, lc);
    }

    // Needle
    float pos = slot_locked_ ? slot_needle_pos(slot_t_) : slot_needle_pos(slot_t_);
    // After locking, add a small wobble that damps out.
    if (slot_locked_) {
        float damp = 1.0f - slot_lock_t_ / 0.7f;
        pos += std::sin(slot_lock_t_ * 30.0f) * 0.04f * damp;
        pos = std::clamp(pos, 0.0f, 1.0f);
    }
    float nx = px + pos * kW;
    SDL_Color needleC = slot_locked_ ? SDL_Color{255, 80, 80, 255} : SDL_Color{255, 255, 80, 255};
    r.fill_rect({nx - 3, segY - 4, 6, segH + 8}, needleC);
    // Needle tip triangle (top)
    for (int d = 0; d < 8; ++d) {
        float tw = (4.0f - d * 0.5f) * 2.0f;
        r.fill_rect({nx - tw * 0.5f, segY - 4.0f - d * 1.5f, tw, 2.0f}, needleC);
    }

    // Instruction label
    SDL_Color hint_c = slot_locked_ ? SDL_Color{200, 200, 200, 180} : SDL_Color{255, 240, 100, 255};
    const char* hint = slot_locked_ ? "Locking..." : "Press SPACE to lock!";
    r.draw_text_centered(hint, px + kW * 0.5f, py + kH - 18.0f, hint_c);
}

}  // namespace linie2
