#pragma once
#include <memory>

#include "app/audio.hpp"
#include "app/music.hpp"
#include "render/renderer.hpp"
#include "scenes/scene.hpp"

namespace linie2 {

class Application {
public:
    Application();
    ~Application();

    int run();

    Renderer& renderer() noexcept { return renderer_; }
    Audio&    audio()    noexcept { return audio_; }
    Music&    music()    noexcept { return music_; }

    // Replace the active scene. Old scene's exit() is called and it's destroyed
    // at end of the current frame.
    void replace_scene(std::unique_ptr<Scene> next);

    void quit() noexcept { running_ = false; }

private:
    Renderer renderer_;
    Audio    audio_;
    Music    music_;
    std::unique_ptr<Scene> scene_;
    std::unique_ptr<Scene> next_scene_;
    bool running_{true};
};

}  // namespace linie2
