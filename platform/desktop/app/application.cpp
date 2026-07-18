#include "app/application.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>

#include "scenes/main_menu_scene.hpp"

namespace linie2 {

namespace {

const char* find_font_path() {
    static const char* candidates[] = {
        "assets/fonts/UI.ttf",
        "C:/Windows/Fonts/consola.ttf",   // Consolas – monospace, modern
        "C:/Windows/Fonts/lucon.ttf",     // Lucida Console – monospace, fallback
        "C:/Windows/Fonts/cour.ttf",      // Courier New
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/calibri.ttf",
        "/Library/Fonts/Arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    };
    for (const char* p : candidates) {
        SDL_IOStream* io = SDL_IOFromFile(p, "rb");
        if (io) { SDL_CloseIO(io); return p; }
    }
    return nullptr;
}

}  // namespace

Application::Application() {}
Application::~Application() {}

void Application::replace_scene(std::unique_ptr<Scene> next) {
    next_scene_ = std::move(next);
}

int Application::run() {
    if (!renderer_.init("Trackatorics", 1600, 900, /*fullscreen*/ true)) {
        std::fprintf(stderr, "Renderer init failed: %s\n", SDL_GetError());
        return 1;
    }
    if (const char* fp = find_font_path()) {
        renderer_.load_font(fp, 22.0f);
        renderer_.load_title_font(fp, 52.0f);
    }
    audio_.init();
    music_.init();
    music_.set_volume_level(audio_.volume_level());

    scene_ = std::make_unique<MainMenuScene>();
    scene_->enter(*this);

    Uint64 prev = SDL_GetTicksNS();
    while (running_) {
        Uint64 now = SDL_GetTicksNS();
        float dt = (now - prev) / 1.0e9f;
        if (dt > 0.1f) dt = 0.1f;
        prev = now;

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running_ = false;
            else if (scene_) scene_->handle_event(*this, e);
        }

        if (scene_) scene_->update(*this, dt);
        music_.update(dt);
        if (scene_) scene_->render(*this, renderer_);
        renderer_.present();

        if (next_scene_) {
            if (scene_) scene_->exit(*this);
            scene_ = std::move(next_scene_);
            next_scene_.reset();
            scene_->enter(*this);
        }
    }
    return 0;
}

}  // namespace linie2
