#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <functional>
#include <string>

#include "render/renderer.hpp"

namespace linie2 {

enum class ButtonStyle { Normal, Primary, Danger, Setting, BoardRow };

struct Button {
    SDL_FRect rect{};
    std::string label;
    std::string value;   // right-column value for BoardRow style
    std::function<void()> on_click;
    std::function<void()> on_right_click;  // optional: decrement for settings
    ButtonStyle style{ButtonStyle::Normal};
    bool enabled{true};  // disabled: dimmed, ignores input

    bool hovered{false};
    bool pressed{false};

    // Micro-interaction easing state (hover glow / lift, press sink).
    // Self-clocked inside draw() so callers don't thread dt through; hover is
    // re-derived from the live mouse position each draw, so containers that
    // rebuild their buttons never lose hover state.
    float hover_t{0.0f};
    float press_t{0.0f};
    std::uint64_t last_anim_ms{0};

    // Returns true if a click callback fired. Callers whose callbacks may
    // rebuild the button container MUST stop iterating when this returns true.
    bool handle(const SDL_Event& e);
    void draw(Renderer& r);
};

}  // namespace linie2
