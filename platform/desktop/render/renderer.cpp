#include "render/renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace linie2 {

Renderer::Renderer() = default;

Renderer::~Renderer() {
    if (title_font_) TTF_CloseFont(title_font_);
    if (font_) TTF_CloseFont(font_);
    TTF_Quit();
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

bool Renderer::init(const char* title, int w, int h, bool fullscreen) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    if (!TTF_Init()) return false;

    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
    fullscreen_ = fullscreen;

    window_ = SDL_CreateWindow(title, w, h, flags);
    if (!window_) return false;

    renderer_ = SDL_CreateRenderer(window_, nullptr);
    if (!renderer_) return false;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

    width_ = w;
    height_ = h;
    update_size();
    return true;
}

void Renderer::update_size() {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    width_ = w;
    height_ = h;
}

void Renderer::toggle_fullscreen() {
    fullscreen_ = !fullscreen_;
    SDL_SetWindowFullscreen(window_, fullscreen_);
    update_size();
}

void Renderer::clear(SDL_Color c) {
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
    SDL_RenderClear(renderer_);
}

void Renderer::present() { SDL_RenderPresent(renderer_); }

void Renderer::draw_rect(SDL_FRect r, SDL_Color c) {
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
    SDL_RenderRect(renderer_, &r);
}

void Renderer::fill_rect(SDL_FRect r, SDL_Color c) {
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(renderer_, &r);
}

void Renderer::draw_line(float x1, float y1, float x2, float y2, SDL_Color c, float thickness) {
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
    if (thickness <= 1.0f) {
        SDL_RenderLine(renderer_, x1, y1, x2, y2);
        return;
    }
    // Thick line via filled rect along the line.
    float dx = x2 - x1, dy = y2 - y1;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-3f) return;
    float nx = -dy / len, ny = dx / len;
    float h = thickness * 0.5f;
    SDL_Vertex v[4];
    SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    v[0].position = {x1 + nx * h, y1 + ny * h}; v[0].color = fc;
    v[1].position = {x1 - nx * h, y1 - ny * h}; v[1].color = fc;
    v[2].position = {x2 - nx * h, y2 - ny * h}; v[2].color = fc;
    v[3].position = {x2 + nx * h, y2 + ny * h}; v[3].color = fc;
    int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer_, nullptr, v, 4, idx, 6);
}

void Renderer::fill_circle(float cx, float cy, float radius, SDL_Color c) {
    constexpr int segs = 28;
    SDL_Vertex v[segs + 1];
    SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    v[0].position = {cx, cy};
    v[0].color = fc;
    for (int i = 0; i < segs; ++i) {
        float a = (float)i / segs * 6.28318530718f;
        v[i + 1].position = {cx + std::cos(a) * radius, cy + std::sin(a) * radius};
        v[i + 1].color = fc;
    }
    int idx[segs * 3];
    for (int i = 0; i < segs; ++i) {
        idx[i * 3 + 0] = 0;
        idx[i * 3 + 1] = 1 + i;
        idx[i * 3 + 2] = 1 + ((i + 1) % segs);
    }
    SDL_RenderGeometry(renderer_, nullptr, v, segs + 1, idx, segs * 3);
}

void Renderer::draw_circle(float cx, float cy, float radius, SDL_Color c, float thickness) {
    constexpr int segs = 28;
    float prev_x = cx + radius, prev_y = cy;
    for (int i = 1; i <= segs; ++i) {
        float a = (float)i / segs * 6.28318530718f;
        float nx = cx + std::cos(a) * radius;
        float ny = cy + std::sin(a) * radius;
        draw_line(prev_x, prev_y, nx, ny, c, thickness);
        prev_x = nx; prev_y = ny;
    }
}

void Renderer::fill_polygon(const SDL_FPoint* pts, int n, SDL_Color c) {
    if (n < 3) return;
    SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    std::vector<SDL_Vertex> v(n);
    for (int i = 0; i < n; ++i) {
        v[i].position = pts[i];
        v[i].color = fc;
    }
    std::vector<int> idx;
    idx.reserve((n - 2) * 3);
    for (int i = 1; i < n - 1; ++i) {
        idx.push_back(0);
        idx.push_back(i);
        idx.push_back(i + 1);
    }
    SDL_RenderGeometry(renderer_, nullptr, v.data(), n, idx.data(), (int)idx.size());
}

namespace {

constexpr int kCornerSegs = 6;
constexpr int kRoundedMaxPts = 4 * (kCornerSegs + 1);

// Outline of a rounded rect, clockwise from the top-right arc. Writes
// kRoundedMaxPts points; radius is clamped to half the shorter side.
int rounded_outline(SDL_FRect r, float radius, SDL_FPoint* pts) {
    float rad = std::min(radius, std::min(r.w, r.h) * 0.5f);
    if (rad < 0.0f) rad = 0.0f;
    struct Corner { float cx, cy, a0; };
    const Corner corners[4] = {
        {r.x + r.w - rad, r.y + rad,       -90.0f},
        {r.x + r.w - rad, r.y + r.h - rad,   0.0f},
        {r.x + rad,       r.y + r.h - rad,  90.0f},
        {r.x + rad,       r.y + rad,       180.0f},
    };
    int n = 0;
    for (const Corner& c : corners) {
        for (int s = 0; s <= kCornerSegs; ++s) {
            float a = (c.a0 + 90.0f * (float)s / kCornerSegs) * 0.01745329252f;
            pts[n++] = {c.cx + std::cos(a) * rad, c.cy + std::sin(a) * rad};
        }
    }
    return n;
}

}  // namespace

void Renderer::fill_rounded_rect_vgrad(SDL_FRect r, float radius,
                                       SDL_Color top, SDL_Color bottom) {
    SDL_FPoint pts[kRoundedMaxPts];
    int n = rounded_outline(r, radius, pts);

    auto col_at = [&](float y) -> SDL_FColor {
        float t = (y - r.y) / std::max(1.0f, r.h);
        t = std::clamp(t, 0.0f, 1.0f);
        return {(top.r + (bottom.r - top.r) * t) / 255.f,
                (top.g + (bottom.g - top.g) * t) / 255.f,
                (top.b + (bottom.b - top.b) * t) / 255.f,
                (top.a + (bottom.a - top.a) * t) / 255.f};
    };

    SDL_Vertex v[kRoundedMaxPts + 1];
    v[0].position = {r.x + r.w * 0.5f, r.y + r.h * 0.5f};
    v[0].color    = col_at(r.y + r.h * 0.5f);
    for (int i = 0; i < n; ++i) {
        v[i + 1].position = pts[i];
        v[i + 1].color    = col_at(pts[i].y);
    }
    int idx[kRoundedMaxPts * 3];
    for (int i = 0; i < n; ++i) {
        idx[i * 3 + 0] = 0;
        idx[i * 3 + 1] = 1 + i;
        idx[i * 3 + 2] = 1 + ((i + 1) % n);
    }
    SDL_RenderGeometry(renderer_, nullptr, v, n + 1, idx, n * 3);
}

void Renderer::fill_rounded_rect(SDL_FRect r, float radius, SDL_Color c) {
    fill_rounded_rect_vgrad(r, radius, c, c);
}

void Renderer::draw_rounded_rect(SDL_FRect r, float radius, SDL_Color c, float thickness) {
    SDL_FPoint pts[kRoundedMaxPts];
    int n = rounded_outline(r, radius, pts);
    draw_polygon(pts, n, c, thickness);
}

void Renderer::draw_polygon(const SDL_FPoint* pts, int n, SDL_Color c, float thickness) {
    if (n < 2) return;
    for (int i = 0; i < n; ++i) {
        const auto& a = pts[i];
        const auto& b = pts[(i + 1) % n];
        draw_line(a.x, a.y, b.x, b.y, c, thickness);
    }
}

bool Renderer::load_font(const char* path, float ptSize) {
    if (font_) { TTF_CloseFont(font_); font_ = nullptr; }
    font_ = TTF_OpenFont(path, ptSize);
    return font_ != nullptr;
}

bool Renderer::load_title_font(const char* path, float ptSize) {
    if (title_font_) { TTF_CloseFont(title_font_); title_font_ = nullptr; }
    title_font_ = TTF_OpenFont(path, ptSize);
    return title_font_ != nullptr;
}

void Renderer::draw_text_large(std::string_view text, float x, float y, SDL_Color c) {
    TTF_Font* f = title_font_ ? title_font_ : font_;
    if (!f || text.empty()) return;
    SDL_Surface* surf = TTF_RenderText_Blended(f, text.data(), text.size(), c);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    SDL_FRect dst{x, y, (float)surf->w, (float)surf->h};
    if (tex) { SDL_RenderTexture(renderer_, tex, nullptr, &dst); SDL_DestroyTexture(tex); }
    SDL_DestroySurface(surf);
}

void Renderer::draw_text_large_centered(std::string_view text, float cx, float y, SDL_Color c) {
    float w, h;
    measure_text_large(text, w, h);
    draw_text_large(text, cx - w * 0.5f, y, c);
}

void Renderer::measure_text_large(std::string_view text, float& w, float& h) {
    TTF_Font* f = title_font_ ? title_font_ : font_;
    w = 0; h = 0;
    if (!f || text.empty()) return;
    int iw = 0, ih = 0;
    TTF_GetStringSize(f, text.data(), text.size(), &iw, &ih);
    w = (float)iw; h = (float)ih;
}

void Renderer::draw_text(std::string_view text, float x, float y, SDL_Color c) {
    if (!font_ || text.empty()) return;
    SDL_Surface* surf = TTF_RenderText_Blended(font_, text.data(), text.size(), c);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    SDL_FRect dst{x, y, (float)surf->w, (float)surf->h};
    if (tex) {
        SDL_RenderTexture(renderer_, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_DestroySurface(surf);
}

void Renderer::draw_text_centered(std::string_view text, float cx, float y, SDL_Color c) {
    float w, h;
    measure_text(text, w, h);
    draw_text(text, cx - w * 0.5f, y, c);
}

void Renderer::measure_text(std::string_view text, float& w, float& h) {
    w = 0; h = 0;
    if (!font_ || text.empty()) return;
    int iw = 0, ih = 0;
    TTF_GetStringSize(font_, text.data(), text.size(), &iw, &ih);
    w = (float)iw;
    h = (float)ih;
}

}  // namespace linie2
