#pragma once
//
// Tiny inline easing utilities. These are the difference between animations
// that feel "made of math" and animations that feel "made by a human".
//
// All functions take t in [0, 1] and return the eased value (also in [0, 1]
// for the basic curves; the *_back / *_elastic variants briefly leave [0, 1]
// for overshoot/undershoot — that's the point).
//
#include <cmath>

namespace linie2 {

inline float ease_linear(float t) { return t; }

inline float ease_out_quad(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }

inline float ease_in_out_quad(float t) {
    return t < 0.5f ? 2.0f * t * t : 1.0f - 0.5f * (2.0f - 2.0f * t) * (2.0f - 2.0f * t);
}

inline float ease_out_cubic(float t) {
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

inline float ease_in_out_cubic(float t) {
    return t < 0.5f
        ? 4.0f * t * t * t
        : 1.0f - 0.5f * (2.0f - 2.0f * t) * (2.0f - 2.0f * t) * (2.0f - 2.0f * t);
}

inline float ease_out_quart(float t) {
    float u = 1.0f - t;
    return 1.0f - u * u * u * u;
}

// Slight overshoot then settle — perfect for "things landing on the table".
// k controls how aggressive the overshoot is; 1.7 is a nice default ~10% overshoot.
inline float ease_out_back(float t, float k = 1.70158f) {
    float u = t - 1.0f;
    return 1.0f + (k + 1.0f) * u * u * u + k * u * u;
}

// Bouncy — three-step decaying bounce. Nice for big-impact landings; can be
// gratuitous for everything.
inline float ease_out_bounce(float t) {
    constexpr float n1 = 7.5625f;
    constexpr float d1 = 2.75f;
    if (t < 1.0f / d1)        return n1 * t * t;
    else if (t < 2.0f / d1) { t -= 1.5f / d1; return n1 * t * t + 0.75f; }
    else if (t < 2.5f / d1) { t -= 2.25f / d1; return n1 * t * t + 0.9375f; }
    else                   { t -= 2.625f / d1; return n1 * t * t + 0.984375f; }
}

// Springy elastic out — wibbles past the target then settles. Use sparingly.
inline float ease_out_elastic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    constexpr float c4 = 6.28318530718f / 3.0f;  // (2π)/3
    return std::pow(2.0f, -10.0f * t) * std::sin((t * 10.0f - 0.75f) * c4) + 1.0f;
}

// Smoothstep — gentle ease-in-and-out, no overshoot.
inline float smoothstep01(float t) { return t * t * (3.0f - 2.0f * t); }
inline float smootherstep01(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

// Lerp helper.
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

}  // namespace linie2
