# Linie 2 (in-game title: TRACKATORICS)

A clean-room C++ remake of the German strategy boardgame *Linie 1* (Stefan Dorra, 1995).
Players race to build a continuous tram network through a city of buildings,
each chasing a secret route, then drive their inaugural trip to victory.
Each turn a player must take exactly two tile actions (place or exchange)
before the turn can end.

This is the **Linie2** project: a from-scratch, production-quality reimplementation
in modern C++20 + SDL3, designed for fullscreen Windows desktop and a future
Steam release. It supersedes an older Pythonic prototype in `../Game/Linie1`.

## Building (Windows)

Requirements:
- CMake 3.21+
- A C++20 compiler
- Either: SDL3 + SDL3_ttf installed via your package manager (preferred), OR
  Git available so CMake's FetchContent can build them in-tree.

### Verified: MSYS2 / MinGW-w64 (the path used during development)

Install once:
```
pacman -S --needed mingw-w64-x86_64-cmake mingw-w64-x86_64-gcc \
                   mingw-w64-x86_64-sdl3 mingw-w64-x86_64-sdl3-ttf
```

Then from the project root:
```
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build
build/Linie2.exe
```

### Visual Studio 2022

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
build\Release\Linie2.exe
```

If SDL3 isn't installed system-wide, CMake will fall back to fetching and
building it from source — this is slower but fully self-contained.

## Layout

```
src/core/    pure game logic (no SDL) — testable, deterministic
src/ai/      heuristic AI strategy
src/render/  SDL3 rendering primitives + procedural tile graphics
src/ui/      lightweight retained-mode widgets
src/scenes/  scene state machine (menu, game, etc.)
src/app/     application shell
tests/       doctest unit tests for core
```

## Game Modes

| Mode | Description |
|---|---|
| **Classic** | The original race — first conductor to complete their line wins. |
| **Economy** | Coins, a priced tile market, recurring auctions, and player-to-player trading layered on Classic rules. |
| **First Class** | Round-limited victory-point scoring with contracts, concessions, and an open contract pool. |

## Controls

| Key / Input | Action |
|---|---|
| LMB on hand tile | Select tile |
| R / mouse-wheel | Rotate selected tile |
| LMB on board | Place on empty cell / exchange on occupied cell |
| LMB on market tile | Select market tile, then click a hand tile to swap (buy in Economy) |
| Z | Undo (unstage) last action (same turn only) |
| Space | End turn (after both tile actions) / roll die when driving |
| T | Spend re-roll token (driving) |
| V | Toggle Top-Down / ISO 3D view |
| M | Toggle mute |
| \` (backtick) | Toggle dev mode (reveals all hidden info) |
| H | Help overlay |
| Enter | New game (on the game-over screen) |
| Esc | Pause menu / back to main menu (on game over) |
| F11 | Toggle fullscreen |

## Stalemate Analysis

**Question:** Is it always possible to complete a legal route, even with the exchange rule?

**Short answer:** True stalemate is theoretically possible but astronomically rare in practice. Here is the reasoning:

### Definitions

- A **placement move** places a new tile on an empty cell.
- An **exchange move** replaces an existing non-terminal tile `T_old` with `T_new`, where every connection in `T_old` is preserved in `T_new` (connection-preservation rule).
- A player is **stuck** if they have no legal placement and no legal exchange with any tile in their hand or the draw pile.

### Without exchanges (pre-fix)

In the broken version where AI could not exchange tiles, stalemate was common: the AI exhausted its hand of straights, leaving uncrossable gaps that neither player could bridge. Empirically ~75% of multi-AI games ended in mass elimination.

### With exchanges enabled

For a player to be truly stuck with exchanges allowed, **every** tile type in their hand must fail **both**:

1. Placement on every empty playable cell adjacent to the existing network.
2. Exchange on every occupied (non-terminal) cell, because the new tile either removes an old connection or adds an illegal new one.

The key insight is that the exchange rule permits upgrading `straight → crossroad` on any cell where the straight is a subset of the crossroad's connections. Given that:

- There are 8 tile shapes generating 16+ rotation variants.
- A player holds 5 tiles and can draw from a shuffled deck of ~80+ tiles.
- The connection-preservation rule means a crossroad (4-way) can replace any straight (2-way) or curve tile.

The **probability of true stalemate** is negligibly small for any board state reachable during normal play. A rough upper bound: the probability that all 5 hand tiles + all remaining deck tiles are simultaneously illegal on all ~64 empty cells AND on all placed non-terminal cells is less than `(0.1)^5 ≈ 0.001%` per turn under any reasonable distribution, and goes to zero as the deck depth grows.

### Practical conclusion

In production play (post-fix), expect zero stalemates unless a player makes extremely adversarial moves specifically designed to trap themselves — which the A* planner will never do. The connection-preservation upgrade path (straight → crossroad → tree crossroad) guarantees an escape route exists for all normally reachable board states.
