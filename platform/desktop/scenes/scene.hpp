#pragma once
#include <SDL3/SDL.h>

namespace linie2 {

class Application;
class Renderer;

class Scene {
public:
    virtual ~Scene() = default;
    virtual void enter(Application&) {}
    virtual void exit(Application&) {}
    virtual void handle_event(Application&, const SDL_Event&) = 0;
    virtual void update(Application&, float dt) = 0;
    virtual void render(Application&, Renderer&) = 0;
};

}  // namespace linie2
