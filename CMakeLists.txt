cmake_minimum_required(VERSION 3.21)
project(Linie2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

option(LINIE2_BUILD_TESTS "Build unit tests" ON)

# Prefer system-installed SDL3 + SDL3_ttf (e.g. msys2 pacman), fall back to FetchContent.
find_package(SDL3      CONFIG QUIET)
find_package(SDL3_ttf  CONFIG QUIET)

if(NOT SDL3_FOUND OR NOT SDL3_ttf_FOUND)
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    if(NOT SDL3_FOUND)
        set(SDL_SHARED ON  CACHE BOOL "" FORCE)
        set(SDL_STATIC OFF CACHE BOOL "" FORCE)
        set(SDL_TEST   OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.2.10 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(SDL3)
    endif()
    if(NOT SDL3_ttf_FOUND)
        set(SDLTTF_VENDORED ON  CACHE BOOL "" FORCE)
        set(SDLTTF_SAMPLES  OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3_ttf
            GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
            GIT_TAG release-3.2.0 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(SDL3_ttf)
    endif()
endif()

# --- Core game logic library (renderer-free, testable) ---
add_library(linie2_core STATIC
    src/core/tile.cpp
    src/core/board.cpp
    src/core/rules.cpp
    src/core/pathfinding.cpp
    src/core/route_planner.cpp
    src/core/deck.cpp
    src/core/cards.cpp
    src/core/player.cpp
    src/core/game.cpp
    src/core/mode/game_mode.cpp
    src/core/mode/classic_mode.cpp
    src/core/mode/economy_mode.cpp
    src/core/mode/first_class_mode.cpp
    src/ai/heuristic_ai.cpp
    src/ai/opponent_inference.cpp
    src/ai/economy_ai.cpp
    src/ai/first_class_ai.cpp
)
target_include_directories(linie2_core PUBLIC src)

# --- Game executable (desktop / SDL3 — lives in platform/desktop) ---
add_executable(Linie2 WIN32
    platform/desktop/main.cpp
    platform/desktop/app/application.cpp
    platform/desktop/app/audio.cpp
    platform/desktop/app/music.cpp
    platform/desktop/render/renderer.cpp
    platform/desktop/render/tile_renderer.cpp
    platform/desktop/render/board_renderer.cpp
    platform/desktop/render/board_draw.cpp
    platform/desktop/render/hud_renderer.cpp
    platform/desktop/scenes/main_menu_scene.cpp
    platform/desktop/scenes/game_scene.cpp
    platform/desktop/scenes/game_scene_overlays.cpp
    platform/desktop/scenes/game_scene_effects.cpp
    platform/desktop/ui/button.cpp
    platform/desktop/ui/panel.cpp
)
target_link_libraries(Linie2 PRIVATE linie2_core SDL3::SDL3 SDL3_ttf::SDL3_ttf)
target_include_directories(Linie2 PRIVATE src platform/desktop third_party)

# Copy assets next to the binary
add_custom_command(TARGET Linie2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:Linie2>/assets"
)

# Copy SDL3 / SDL3_ttf DLLs next to the exe (Windows runtime requirement).
# $<TARGET_RUNTIME_DLLS:...> expands to the full list automatically (CMake 3.21+).
add_custom_command(TARGET Linie2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy -t "$<TARGET_FILE_DIR:Linie2>"
        $<TARGET_RUNTIME_DLLS:Linie2>
    COMMAND_EXPAND_LISTS
)

if(LINIE2_BUILD_TESTS)
    enable_testing()
    add_executable(linie2_tests tests/test_main.cpp)
    target_link_libraries(linie2_tests PRIVATE linie2_core)
    target_include_directories(linie2_tests PRIVATE third_party src)
    add_test(NAME linie2_tests COMMAND linie2_tests)

    # Headless AI-vs-AI balance simulator (manual tool, not a ctest).
    add_executable(economy_sim tools/economy_sim.cpp)
    target_link_libraries(economy_sim PRIVATE linie2_core)
    target_include_directories(economy_sim PRIVATE src)
endif()
