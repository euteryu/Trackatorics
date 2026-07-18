#pragma once
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <string>
#include <string_view>

namespace linie2 {

class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(const char* title, int w, int h, bool fullscreen);

    SDL_Window*  window()   const noexcept { return window_; }
    SDL_Renderer* sdl()     const noexcept { return renderer_; }

    int width()  const noexcept { return width_; }
    int height() const noexcept { return height_; }
    void update_size();
    void toggle_fullscreen();

    void clear(SDL_Color c);
    void present();

    void draw_rect(SDL_FRect r, SDL_Color c);
    void fill_rect(SDL_FRect r, SDL_Color c);
    void draw_line(float x1, float y1, float x2, float y2, SDL_Color c, float thickness = 1.0f);
    void fill_circle(float cx, float cy, float radius, SDL_Color c);
    void draw_circle(float cx, float cy, float radius, SDL_Color c, float thickness = 1.0f);
    // Convex polygon fill (n >= 3). Triangulates as a fan.
    void fill_polygon(const SDL_FPoint* pts, int n, SDL_Color c);
    void draw_polygon(const SDL_FPoint* pts, int n, SDL_Color c, float thickness = 1.0f);

    // Rounded rectangles (radius clamped to half the shorter side).
    void fill_rounded_rect(SDL_FRect r, float radius, SDL_Color c);
    // Smooth vertical gradient from `top` at r.y to `bottom` at r.y + r.h.
    void fill_rounded_rect_vgrad(SDL_FRect r, float radius, SDL_Color top, SDL_Color bottom);
    void draw_rounded_rect(SDL_FRect r, float radius, SDL_Color c, float thickness = 1.0f);

    // Text rendering: lazy-initialised font from a TTF file.
    bool load_font(const char* path, float ptSize);
    bool load_title_font(const char* path, float ptSize);

    // Draws `text` with top-left at (x,y).
    void draw_text(std::string_view text, float x, float y, SDL_Color c);
    // Draws `text` centered horizontally on (cx, y).
    void draw_text_centered(std::string_view text, float cx, float y, SDL_Color c);
    // Returns rendered text width/height in pixels.
    void measure_text(std::string_view text, float& w, float& h);

    // Large title font variants (falls back to regular font if title font not loaded).
    void draw_text_large(std::string_view text, float x, float y, SDL_Color c);
    void draw_text_large_centered(std::string_view text, float cx, float y, SDL_Color c);
    void measure_text_large(std::string_view text, float& w, float& h);

private:
    SDL_Window*   window_   {nullptr};
    SDL_Renderer* renderer_ {nullptr};
    TTF_Font*     font_      {nullptr};
    TTF_Font*     title_font_{nullptr};
    int width_  {1280};
    int height_ {720};
    bool fullscreen_ {false};
};

}  // namespace linie2
