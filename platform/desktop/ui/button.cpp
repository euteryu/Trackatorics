#include "ui/button.hpp"

#include <algorithm>
#include <cmath>

#include "render/theme.hpp"

namespace linie2 {

namespace {
bool inside(SDL_FRect r, float x, float y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}
}

bool Button::handle(const SDL_Event& e) {
    if (!enabled) { hovered = false; pressed = false; return false; }
    // Callbacks are copied to locals before invoking: a callback may rebuild
    // the container that owns this button, destroying it mid-call. No member
    // may be touched after a callback fires.
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        hovered = inside(rect, e.motion.x, e.motion.y);
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (e.button.button == SDL_BUTTON_LEFT && inside(rect, e.button.x, e.button.y)) {
            // For value-box buttons: ◄ left-half = decrement, ► right-half = increment.
            if (style == ButtonStyle::BoardRow && !value.empty()) {
                constexpr float vbox_w = 120.0f;
                float vbox_x   = rect.x + rect.w - vbox_w - 10.0f;
                float vbox_mid = vbox_x + vbox_w * 0.5f;
                if (e.button.x >= vbox_x) {
                    auto cb = (e.button.x < vbox_mid) ? on_right_click : on_click;
                    if (cb) { cb(); return true; }
                    return false;
                }
            }
            pressed = true;
        }
        if (e.button.button == SDL_BUTTON_RIGHT && inside(rect, e.button.x, e.button.y)) {
            auto cb = on_right_click;
            if (cb) { cb(); return true; }
        }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
        bool fire = pressed && inside(rect, e.button.x, e.button.y);
        pressed = false;
        if (fire) {
            auto cb = on_click;
            if (cb) { cb(); return true; }
        }
    }
    return false;
}

namespace {

// Blend c toward white (f > 0) or black (f < 0). |f| in [0,1].
SDL_Color shade(SDL_Color c, float f) {
    float target = f > 0.0f ? 255.0f : 0.0f;
    float t = std::fabs(f);
    return {(Uint8)(c.r + (target - c.r) * t),
            (Uint8)(c.g + (target - c.g) * t),
            (Uint8)(c.b + (target - c.b) * t), c.a};
}

}  // namespace

void Button::draw(Renderer& r) {
    // Hover from the live mouse position: containers rebuild their button
    // vectors freely, so event-driven hover state alone goes stale.
    float mx = 0, my = 0;
    SDL_GetMouseState(&mx, &my);
    hovered = enabled && inside(rect, mx, my);

    // Self-clocked easing: ~120 ms hover glow, ~50 ms press sink.
    std::uint64_t now = SDL_GetTicks();
    float dt = last_anim_ms ? std::min(0.05f, (float)(now - last_anim_ms) / 1000.0f)
                            : 0.016f;
    last_anim_ms = now;
    auto ease_to = [&](float& v, float target, float sec) {
        float step = dt / sec;
        if (v < target)      v = std::min(target, v + step);
        else if (v > target) v = std::max(target, v - step);
    };
    ease_to(hover_t, hovered ? 1.0f : 0.0f, 0.12f);
    ease_to(press_t, (pressed && hovered) ? 1.0f : 0.0f, 0.05f);
    float ht = hover_t * hover_t * (3.0f - 2.0f * hover_t);  // smoothstep

    // ── Departure-board row style (settings rows) ─────────────────────────────
    if (style == ButtonStyle::BoardRow) {
        SDL_FRect row{rect.x, rect.y, rect.w, rect.h - 1.0f};
        float rad = 8.0f;

        // Resting card + hover gradient that eases in.
        r.fill_rounded_rect(row, rad, theme().panel_row_alt);
        if (enabled && ht > 0.01f) {
            SDL_Color top = shade(theme().panel_row_bg,  0.06f);
            SDL_Color bot = shade(theme().panel_row_bg, -0.04f);
            top.a = (Uint8)(255 * ht);
            bot.a = (Uint8)(255 * ht);
            r.fill_rounded_rect_vgrad(row, rad, top, bot);
            SDL_Color bd = theme().text_accent;
            bd.a = (Uint8)(120 * ht);
            r.draw_rounded_rect(row, rad, bd, 1.0f);
            // Accent pill on the left edge.
            SDL_Color pill = theme().text_accent;
            pill.a = (Uint8)(230 * ht);
            r.fill_rounded_rect({row.x + 5.0f, row.y + row.h * 0.5f - 9.0f, 3.0f, 18.0f},
                                1.5f, pill);
        }

        const bool hi = enabled && (hovered || pressed);
        SDL_Color lbl_col = hi ? theme().hud_text : theme().hud_dim;
        if (!enabled) lbl_col.a = 110;
        float ty = rect.y + (rect.h - 18.0f) * 0.5f;
        r.draw_text(label, rect.x + 14.0f, ty, lbl_col);

        if (!value.empty()) {
            // Geometry mirrors the hit-test in handle() — do not drift.
            float vbox_w = 120.0f;
            float vbox_x = rect.x + rect.w - vbox_w - 10.0f;
            float vbox_y = rect.y + 4.0f;
            float vbox_h = rect.h - 9.0f;
            SDL_FRect vbox{vbox_x, vbox_y, vbox_w, vbox_h};

            SDL_Color vborder = hi ? theme().text_accent : theme().hand_border;
            SDL_Color vtext   = hi ? theme().hand_selected : theme().hud_text;
            if (!enabled) { vborder.a = 90; vtext.a = 110; }
            SDL_Color vtop = shade(theme().hand_bg,  0.05f);
            SDL_Color vbot = shade(theme().hand_bg, -0.06f);
            r.fill_rounded_rect_vgrad(vbox, 7.0f, vtop, vbot);

            // Affordance preview: soft-light the half the cursor would click
            // (◄ decrement / ► increment).
            if (hi && mx >= vbox_x) {
                bool left_half = mx < vbox_x + vbox_w * 0.5f;
                SDL_FRect half{left_half ? vbox_x : vbox_x + vbox_w * 0.5f,
                               vbox_y, vbox_w * 0.5f, vbox_h};
                r.fill_rounded_rect(half, 7.0f, {255, 255, 255, (Uint8)(20 * ht)});
            }
            r.draw_rounded_rect(vbox, 7.0f, vborder, 1.0f);

            // Disabled rows drop the ◄ ► affordances — they don't respond.
            std::string vs = enabled ? "\xe2\x97\x84 " + value + " \xe2\x96\xba" : value;
            r.draw_text_centered(vs, vbox_x + vbox_w * 0.5f,
                                 vbox_y + (vbox_h - 18.0f) * 0.5f, vtext);

            // Leader dots between label and value box.
            float lw = 0, lh = 0;
            r.measure_text(label, lw, lh);
            float d0 = rect.x + 14.0f + lw + 8.0f;
            float d1 = vbox_x - 6.0f;
            float dy = rect.y + rect.h * 0.5f;
            SDL_Color dc = theme().panel_sep;
            dc.a = 120;
            for (float dx = d0; dx < d1; dx += 7.0f)
                r.fill_circle(dx, dy, 1.1f, dc);
        }
        return;
    }

    // ── Action buttons (Normal / Primary / Danger / Setting) ─────────────────
    SDL_Color base, border, indicator, text_col;
    switch (style) {
        case ButtonStyle::Primary:
            base      = {16, 84, 42, 255};
            border    = {55, 190, 95, 255};
            indicator = {90, 240, 130, 255};
            text_col  = {205, 255, 215, 255};
            break;
        case ButtonStyle::Danger:
            base      = {104, 22, 22, 255};
            border    = {190, 62, 62, 255};
            indicator = {240, 88, 88, 255};
            text_col  = {255, 205, 205, 255};
            break;
        case ButtonStyle::Setting:
            base      = {22, 30, 46, 255};
            border    = {78, 108, 158, 255};
            indicator = {210, 172, 72, 255};
            text_col  = {206, 196, 158, 255};
            break;
        default:
            base      = {28, 38, 54, 255};
            border    = {72, 94, 128, 255};
            indicator = {100, 134, 180, 255};
            text_col  = theme().hud_text;
            break;
    }

    // Hover lifts the body 2 px off its shadow; press sinks it back 1.5 px.
    float lift = -2.0f * ht + 1.5f * press_t;
    float rad  = std::min(10.0f, rect.h * 0.24f);
    SDL_FRect body{rect.x, rect.y + lift, rect.w, rect.h};

    // Soft two-layer shadow anchored at the resting position (parallax depth).
    r.fill_rounded_rect({rect.x - 2.0f, rect.y + 6.0f, rect.w + 4.0f, rect.h},
                        rad + 2.0f, {0, 0, 0, (Uint8)(24 + 14 * ht)});
    r.fill_rounded_rect({rect.x, rect.y + 3.0f, rect.w, rect.h},
                        rad, {0, 0, 0, (Uint8)(55 + 20 * ht)});

    // Body: vertical gradient, brightening on hover, dimming on press.
    float glow = 0.10f * ht - 0.08f * press_t;
    SDL_Color top = shade(base,  0.16f + glow);
    SDL_Color bot = shade(base, -0.10f + glow * 0.5f);
    r.fill_rounded_rect_vgrad(body, rad, top, bot);

    // Glass edge: thin lit line along the inside top.
    r.draw_line(body.x + rad * 0.8f, body.y + 1.5f,
                body.x + body.w - rad * 0.8f, body.y + 1.5f,
                {255, 255, 255, (Uint8)(28 + 40 * ht)}, 1.2f);

    // Border + hover glow ring.
    SDL_Color bd = shade(border, 0.25f * ht);
    r.draw_rounded_rect(body, rad, bd, 1.1f);
    if (ht > 0.02f) {
        SDL_Color halo = border;
        halo.a = (Uint8)(55 * ht);
        r.draw_rounded_rect({body.x - 2.5f, body.y - 2.5f, body.w + 5.0f, body.h + 5.0f},
                            rad + 2.5f, halo, 2.0f);
    }

    // Railway signal lamp, brightening with hover.
    float lcx = body.x + 17.0f;
    float lcy = body.y + body.h * 0.5f;
    r.fill_circle(lcx, lcy, 8.0f, {(Uint8)indicator.r, (Uint8)indicator.g,
                                   (Uint8)indicator.b, (Uint8)(30 + 70 * ht)});
    r.fill_circle(lcx, lcy, 5.0f, {0, 0, 0, 110});
    r.fill_circle(lcx, lcy, 4.0f, shade(indicator, 0.15f * ht));
    r.fill_circle(lcx - 1.2f, lcy - 1.8f, 1.8f, {255, 255, 255, 140});

    // Label, centered in the space right of the lamp.
    float text_cx = body.x + 28.0f + (body.w - 28.0f) * 0.5f;
    SDL_Color tc = shade(text_col, 0.12f * ht);
    r.draw_text_centered(label, text_cx, body.y + body.h * 0.5f - 10.0f, tc);
}

}  // namespace linie2
