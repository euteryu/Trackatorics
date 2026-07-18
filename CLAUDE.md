# CLAUDE.md — Trackatorics / Linie 2 Developer Notes

In-game title is **TRACKATORICS**; the repo, executable, and `linie2` namespace
keep the original *Linie 2* name.

## Build

**Toolchain:** MSYS2 / MinGW-w64 on Windows.

### From the MSYS2 MinGW 64-bit shell (recommended for Claude Code sessions)

```bash
# Must export PATH so cmake/make/g++ are all found — do this once per shell session
export PATH="/c/msys64/mingw64/bin:$PATH"

# From project root — configure (only needed when CMakeLists.txt changes)
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DLINIE2_BUILD_TESTS=ON

# Build (run from project root)
cd build && cmake --build . -j4 && cd ..

# Run game
build/Linie2.exe

# Run tests
ctest --test-dir build
```

### From a normal Windows terminal (cmd.exe / PowerShell)

```bat
build_full.bat
```

`build_full.bat` sets `PATH=C:\msys64\mingw64\bin;%PATH%` automatically.

**Do NOT call `build_full.bat` via `cmd.exe /c "..."` from inside MSYS2 bash** —
cmake is not in cmd.exe's PATH in that context and the build silently does nothing
(cmake_log.txt will show a stale run; BUILD_RC=0 is misleading).

**IMPORTANT:** Close `Linie2.exe` before rebuilding — MSYS2 linker will get
"Permission denied" if the exe is still running.

### Nintendo DS port (platform/nds)

BlocksDS via the Wonderful toolchain, installed at `C:\msys64\opt\wonderful`.
One-time setup: run `platform\nds\setup_shared.bat` (creates `shared\core` /
`shared\ai` junctions to `src/` — junctions store absolute paths, so rerun it
after moving/renaming the repo; the Makefile errors clearly if they're gone).

```bash
# Non-interactive build from any shell (this is what Claude Code should use):
C:/msys64/usr/bin/bash -c 'export PATH=/usr/bin:/opt/wonderful/bin:$PATH; \
  export WONDERFUL_TOOLCHAIN=/opt/wonderful; \
  export BLOCKSDS=/opt/wonderful/thirdparty/blocksds/core; \
  export TMPDIR=/tmp TMP=/tmp TEMP=/tmp; \
  cd /c/Users/minse/Desktop/Linie3/platform/nds && make -j4'
```

Output: `platform/nds/Trackatorics.nds`. Test in melonDS
(`C:\Users\minse\Downloads\melonDS-1.1-windows-x86_64\`). Notes:
- Core is compiled with `-fno-exceptions` on DS — the 5 fatal-error guards in
  core use `LINIE2_PANIC` (`src/core/panic.hpp`): throws under `__EXCEPTIONS`
  (desktop, tests assert on the types), printf+abort on DS. Don't add naked
  `throw` to `src/core` / `src/ai`.
- picolibc, not newlib: use `printf`/`sprintf` (no `iprintf`/`siprintf`).
- `platform/nds/preview/` — desktop harness that compiles the DS renderer
  (ds_gfx + ds_views + ds_menu) against a stubbed `nds.h` and dumps every
  screen (board zoom/overview/grab, die-roll overlay, main menu,
  economy-placeholder menu, pause, game-over standings, plus the top-screen
  HUD and top-screen menu art) as BMP→2× PNG; fastest way to iterate on DS
  visuals without an emulator (build cmd in harness.cpp header). Artifacts
  are gitignored.
- The menu backdrop is animated (ambient tram, twinkling stars, blinking
  signal): while on `Screen::MainMenu` the bottom screen redraws every other
  frame (`draw_main_menu` takes an `anim` frame counter); everything else
  stays dirty-flag driven. RGB15 components are 5-bit — keep values ≤31 or
  the color silently wraps (a 32 in the blue channel reads as yellow-green).
- **Screen flow** (`main.cpp` state machine): `Screen::MainMenu` (setup:
  players 2-4, AI 0..players, difficulty, mode) → `Screen::Playing`. START
  opens the pause overlay (Resume / Main Menu); GameOver shows an overlay
  (Rematch / Main Menu). Menu/pause/game-over live in `ds_menu.*`. Economy is
  shown in the mode selector but `mode_playable()` is false → START reads
  "SOON" and won't launch (no DS Economy UI yet).
- **DS gameplay UI**: bottom/touch = zoomable board (SELECT = fit-all
  overview, D-pad pan) + wood sidebar (numbered hand slots, GRAB/PLACE tool
  toggle, END/ROLL context button). Top = fully bitmap-drawn HUD (header bar,
  phase chip, conductors card, your-route card, status strip) + minimap w/
  viewport rect. `dsv::draw_hud` paints the WHOLE top screen and calls
  `draw_minimap` itself — no separate minimap call, no game log rendered.
  Stop-sign red dots render on the stop TILE only, never on building tiles
  (board and minimap both).
  - **Die roll**: ROLL starts a tumbling-die overlay (`roll` state in
    main.cpp, `dsv::draw_die_overlay`): ~0.6 s tumble with bounce, then the
    real result + pulsing gold ring, then `drive()` applies. A / touch skips
    ahead. AI driving rolls play the same animation; `g.roll_die()` is
    called ONCE up front and the result cached in `roll.result`.
  - **Dev tabs** (DS equivalent of desktop dev mode): two mini tabs `FAST` /
    `LENS` in the board viewport's bottom-left corner (`kDevTab*` consts,
    `touch_to_dev_tab` — hit-test runs BEFORE `touch_to_cell`, and works
    during AI turns). FAST (also KEY_Y): AI beat 26→4 frames + AI die tumble
    skipped — pacing only, no search-depth change. LENS: heatmap of
    `explain_ai_moves` over the board on the HUMAN's laying turn only (it's
    a hint tool; AI turns are skipped to avoid double thinks) — amber
    stipple by rank, digits on top 5, green outline = the AI's pick. Cached
    by state signature (`lens_sig` in main.cpp: turn/actions/staged/player);
    each recompute is one full AI think, so expect a brief hitch on Expert.
  - **Grab tool** (`View::pan_mode`): in GRAB mode a touch-drag on the board
    pans and never places; PLACE mode taps place/exchange. Both modes: D-pad
    pans, sidebar always tappable. Drag state (`dragging`/`last_px/py`) lives
    in `main.cpp`, ended on `keysUp() & KEY_TOUCH`.
  - START is pause, NOT end-turn — turn ends via the END button or KEY_A;
    driving rolls via ROLL button or KEY_A (`do_primary` lambda).
- Both screens are double-buffered shadow canvases (`dsg::flush_main` /
  `flush_sub` once per redraw, overlays drawn before the flush) — repaints
  never flicker. The console (BG0) is still initialized but ONLY as a
  panic-printf sink; nothing else may printf to the top screen — all top
  chrome goes through `dsg::sub_*` with the shared `SP_*` palette (fixed
  entries set in `init_video`, `SP_CAR0..+5` player colors in `init_views`).
- Pixel font (`ds_gfx` `kGlyphs`) is full A-Z (case-folded) + 0-9 + `.-/:?`
  — NO `=` `,` `()` `>` etc.; use `:` or `-` in UI strings. Prims:
  `draw_text[_sh]`/`text_width`/`draw_button`/`fill_bevel`/`fill_vgrad`
  (16bpp bottom) and `sub_text[_sh]`/`sub_fill`/`sub_outline` (8bpp top).
  Font is 3px wide — M/N/H are disambiguated by which rows are full (N=row1,
  H=row2, M=rows1+2); keep that scheme if editing letters.
- VRAM map: main = BG3 16bpp bitmap (bank A); sub = BG0 console (tiles 0, map
  base 31) + BG3 8bpp bitmap at 64 KB (bank C) — mind these if adding layers.
- **Audio** (`ds_audio.*`): music = maxmod tracker modules in
  `platform/nds/audio/` (role-named for production swaps: `music_menu.mod`,
  `music_classic.xm`, `music_economy.mod` — replace the file, keep the
  basename, rebuild; mmutil turns basenames into `MOD_MUSIC_*` ids and the
  Makefile globs `.mod/.xm/.it/.s3m/.wav`). Track mapping in
  `dsa::set_track`: Menu; Laying AND Driving → the one Classic module;
  Economy module wired but only plays once DS Economy mode ships. Pause
  overlay holds music via `dsa::set_music_paused` (mmPause/mmResume);
  GameOver = mmStop + Win fanfare. Uses `arm7_maxmod.elf` (the default) +
  `-lmm9`/`libs/maxmod` LIBDIR. SFX are PSG square-wave scripts (no sampled
  SFX yet — drop `.wav`s in audio/ and mmutil makes `SFX_*` ids). X = mute.
  `dsa::update()` must run every vblank. Not compiled into the preview
  harness. NOTE: mmutil warns "Invalid instrument 15" on the current
  economy .mod — benign (those notes just don't sound), swap the file if
  audible gaps bother anyone.

## Architecture

```
src/core/    Pure game logic — no SDL, fully unit-tested   (SHARED desktop+NDS)
src/ai/      Heuristic AI (Easy/Normal/Hard/Expert) + economy AI (SHARED)
platform/desktop/   SDL3 Windows build (everything below)
  render/    SDL3 rendering — board, tiles, HUD, theme system
  ui/        Button widget
  scenes/    Scene state machine (MainMenuScene, GameScene)
  app/       Application shell, audio (procedural SFX), music (MP3 streaming)
  main.cpp
platform/nds/       Nintendo DS Lite port (BlocksDS / libnds, no SDL) —
             own Makefile (Wonderful shell), source/, gfx/, nitrofs/.
             Classic + Economy modes only. Never include SDL or
             platform/desktop headers here; shared code is src/core + src/ai.
tests/       doctest unit tests (desktop toolchain)
tools/       economy_sim — headless AI-vs-AI balance simulator (no SDL)
```

Include-path convention: `"core/..."`/`"ai/..."` resolve from `src/`;
`"render/..."`/`"scenes/..."`/`"app/..."`/`"ui/..."` resolve from
`platform/desktop/` (both are include roots in CMakeLists). NDS build root:
`platform/nds/` with `make` from the Wonderful/BlocksDS shell
(`C:\msys64\opt\wonderful` — BlocksDS at `/opt/blocksds/core` inside it).

Key data flow: `GameScene` owns a `Game` value, calls `draw_board_and_hud()`
each frame passing a `DrawParams` struct. All rendering state flows through
`DrawParams`; `GameScene` owns animation/overlay state.

Game modes use a strategy pattern: `IGameMode` in `src/core/mode/`, with
`ClassicMode`, `EconomyMode`, `FirstClassMode` classes created by
`make_game_mode()`. `GameMode::Business` exists in the enum but is
**unimplemented** — the factory falls back to Classic, and the main menu hides
it from the mode selector (`kModeIds`/`kModeNames` mapping in
`main_menu_scene.cpp`).

## Key Features Implemented

### Core rules
- `check_placement` / `check_exchange` in `rules.cpp`
- Connection-preservation exchange: any tile can replace another if all old
  connections are present in the new tile. Stop-sign tiles CAN be exchanged.
- **Staging:** `try_place` / `try_exchange` mutate the board immediately but
  record a `StagedAction` with a soft `is_valid` flag; two-tile combos may be
  individually invalid and become valid together. `all_staged_valid()` gates
  end turn. `Game::try_undo_last()` (Z) unstages the most recent action;
  `Board::unregister_stop(char)` cleans up auto-placed stop signs.
- **Exactly 2 actions per turn:** `kMaxActions = 2`. The UI (Space key and
  End Turn button in `GameScene`) refuses to end the turn while actions remain
  AND `Game::has_any_legal_move()` is true. Ending early is allowed only when
  the player is genuinely stuck (then pass/elimination rules apply). Core
  `end_turn()` itself stays permissive — unit tests and AI fallback paths call
  it with fewer actions; the gate lives in the scene layer, same pattern as
  the `all_staged_valid()` gate.
- `Game::has_any_legal_move()` in `game.cpp`: early-exit scan of hand ×
  rotations × playable cells for any valid placement/exchange, skipping cells
  already staged this turn.
- `tile_market_price(TileType)` in `rules.cpp`: 2-exit→3, 3-exit→5, 4-exit→7,
  roundabout→8. Uses `effective_ports().count()`.

### AI
- Four difficulties: Easy / Normal / Hard / **Expert**
  (`difficulty_from_int(int)` in heuristic_ai.hpp is the one sanctioned
  int→enum conversion — clamps 0..3; never `static_cast` a raw config int).
- `enumerate_legal_moves(g, include_exchanges=true)` — scans both empty cells
  (placement) and occupied cells (exchange). File-local to `heuristic_ai.cpp`.
- Hard AI: A* route planner with `node_cap = aiMaxThinkSec * 6000` clamped
  [500, 60000]. Falls back to greedy only on pathologically blocked boards.
  Blocking reads opponents' TRUE hidden line/route cards (`true_card_models`)
  — a deliberate cheat, kept for back-compat.
- **Expert AI** = Hard's plan+blocking scorer fed by **fair-play inference**
  instead of card peeks, plus two extras (all in `expert_scores`):
  - `infer_opponent_line` (`src/ai/opponent_inference.*`): scores every
    (line, route-variant) hypothesis by how tightly the opponent's own
    placements hug the corridor terminal→stops→terminal; needs ≥2 placed
    tiles, confidence-gated (≥0.12). Evidence comes from
    `PlacedTile::placed_by` (set in try_place/try_exchange; -1 = terminal;
    survives undo/exchange naturally). Opponent hands stay readable — the
    menu ticker declares hands public; only line/route cards are secret.
  - Disruption pass (`apply_disruption`): for the top-10 candidate moves,
    copies the Board, applies the tile, re-plans each inferred opponent's
    route; every extra tile forced onto their route lowers the candidate's
    score (weight 5 heads-up / 2 in multiplayer; +50% when the tile is a
    non-swappable Tree — those can never be exchanged away, so the detour is
    permanent).
  - Scarcity tiebreak (`scarcity_penalty`, ≤5 by design — must stay below the
    10-per-plan-step scale): saves rare/many-connection tiles for cells that
    need them.
  - Disruption is OFF in round-limited modes (`uses_round_limit()`): the
    clock ends the game there, so sabotage tempo is worth strictly less than
    own-route progress (sim-verified: it stranded everyone in laying).
  - Head-to-head (scratchpad h2h sim, 90 games total, seats alternated):
    Expert ≈ 56% vs cheating Hard — fair play beats perfect information. Vs
    humans (who can't peek) Expert is strictly the strongest tier. Expert's
    fallback is plan-only → Easy, never Hard (must never touch hidden cards).
- `heuristic_ai.cpp` is structured as score-all-moves functions
  (`plan_scores`, `expert_scores`, `easy_scores`, `effective_scores` = the
  Expert→Hard→Normal→Easy fallback chain) + `best_scored` argmin.
  `pick_ai_move` and the public `explain_ai_moves` (dev-mode AI lens; returns
  `AIMoveInsight` best-first with a `chosen` flag) share the same chain —
  keep them in lockstep; a unit test asserts chosen == pick_ai_move's
  decision (all four difficulties).
- Easy: prefers placements, exchanges as fallback.
- Exchange moves get +12 score penalty to prefer placement when both are legal.
- **Economy AI** (`src/ai/economy_ai.*`): everything keys on **gaps** — empty
  cells of the AI's planned route that no hand tile can fill
  (`uncovered_empty_cells`). Market buys only fill gaps (Easy needs a 2-gap
  tile, Normal/Hard 1); sells offload useless tiles when coin-poor; auction
  ceilings scale with gaps covered (`auction_max_bid`, junk tiles get
  0/0.2/0.34× denial bids by difficulty), keeping a coin reserve (10/7/4).
  Normal/Hard AI also *initiates* trades (`propose_ai_trade`, throttled ~1 in
  3 turns): offers its least-useful tile + coin sweetener for a gap-filling
  tile. Trade acceptance (`ai_accept_trade`) values tiles at market price +
  2×route-usefulness premium, thresholds 60/80/100%.
- Trade proposals go out at **end of turn, after placements** (see
  `ai_step_`); market actions are skipped while own trade is pending —
  otherwise the proposer voids its own offer.
- `TradeOffer` carries `offer_tiles`/`request_tiles` **snapshots**; hands
  mutate between proposal and response, so `try_accept_trade` re-resolves by
  shape and fails gracefully (clearing the offer) if tiles/coins are gone.
  UI renders the snapshots, never the stored indices.
- `tools/economy_sim.cpp` (`economy_sim [games] [players] [difficulty]
  [economy|classic|firstclass]`, built with tests): full headless AI games,
  prints turns/coins/market/trade/auction stats; `firstclass` prints VP
  sources, contract claim/delivery rates, express hit rate, and end-of-game
  player states. Use it to re-check balance after touching mode numbers.
- **First Class AI** (`src/ai/first_class_ai.*`): `pick_contract_claim` —
  shared by GameScene and the sim. Claims only contracts whose endpoints are
  ALL on the AI's own route (Easy tolerates 1 off-route as a weakness) —
  the placement AI never detours, so off-route endpoints are undeliverable.
  Claims are paced (1 held contract + 1 per 5 rounds) so express windows
  aren't dead on arrival. Known limit: AI lays track slower than the round
  limit expects (~20+ rounds vs human ~10), so AI-vs-AI games see few
  deliveries; improving AI route-completion speed is the open follow-up.

### Privacy / dev mode
- During LayingTrack, other players' line numbers and routes are hidden in the
  HUD Conductors list (shown as `L?`). Terminal tile colors are hidden too.
- Backtick (`` ` ``) toggles dev mode — reveals all hidden info, shows
  amber `[ DEV MODE ]` badge on board. Dev mode does NOT change AI pacing —
  it is the reveal + dev-tooling gate only; speed is exclusively `F`/FAST.
- `F` toggles AI fast-forward (`fast_ai_` in GameScene) — collapses ONLY the
  AI presentation pacing (think-gap beats → 0–0.05 s, auction bid beat 0.6 s
  → 0.05 s) for quick AI-vs-AI runthroughs. No info reveal, no reduction in
  AI search depth. Cyan `[ FAST AI ]` badge on board (hidden while dev mode
  is on — the dev FAST button shows the state instead).
- **Dev mini buttons:** while dev mode is on, two clickable 96×20 buttons
  stack under the `[ DEV MODE ]` badge (`dev_button_rect_(idx)` — keep the
  hit-test and `draw_dev_buttons_` in sync): `LENS` toggles the AI lens,
  `FAST` toggles fast-forward. They are clickable **during AI turns** (the
  hit-test runs before the `is_ai` early-break in `handle_event`).
- **AI lens** (`ai_lens_`, `L` key or LENS button, dev mode only): heatmap of
  every candidate move the placement AI is weighing for the active player
  (acts as a hint on human turns). Backed by `explain_ai_moves()` in
  `src/ai/heuristic_ai.*` — same scorer/fallback chain as `pick_ai_move`, so
  the highlighted PICK always matches what the AI would play (unit-tested
  parity). Cached per `lens_sig_` state hash; recomputes synchronously once
  per action. Draws per-cell heat quads (hot = better), rank numbers on the
  top 8 cells, a pulsing green outline + `PICK` on the chosen cell, a green
  ring on the chosen hand tile, and a legend strip at the board's bottom edge.

### Rendering
- `DrawParams.dev_mode` flows into `draw_buildings()`, `draw_hud()`, and the
  terminal tile color assignment in `draw_board_and_hud()`.
- Theme system in `src/render/theme.hpp` — `kThemeNames`/`kThemeCount`,
  switchable from the menu (UI THEME row).
- Hand tile grid: 5-tile row, tiles ~90 px.
- Building lime-green highlight: active player's required route stops highlighted
  unless it's an AI turn (hidden in non-dev mode).
- Economy mode: coin counts shown in active card and other-player rows.
- The CONTROLS strip (END TURN button + key hints) renders in **every** mode;
  mode-specific panels (Economy market / First Class contracts) stack above
  it. `compute_layout` takes `mode_panel_reserve` (128 Economy, 180 First
  Class — set in `recompute_layout_`) and exposes `L.sidebar_panel_bottom`,
  which both the panel drawing (hud_renderer) and the hit-test helpers
  (game_scene) must use as their bottom bound to stay in sync.
- Board view toggles Top-Down / ISO 3D (V key).

### Animations / overlays
- Stop flash: expanding red ring on auto-placed stop sign.
- Route trace: 0→1 reveal over 1.5 s when player enters driving.
- AI thinking indicator: pulsing lamp + animated dots.
- Confetti celebration on win.
- **Pause freezes the sim**: `update()` early-returns while `paused_` or
  `show_help_` (after the music-track selection) — AI beats, auction timers,
  slot machine, particles all halt and resume cleanly. In-flight AI futures
  finish in the background; restart paths call `sync_ai_future_()` first.
- **Conductor's Manual** (help overlay): keycap-styled single-column
  reference with vertical mouse-wheel/arrow scrolling (`help_scroll_`,
  scrollbar, all row heights derived from `measure_text` — the font is 22 pt,
  never hardcode row heights) — gameplay keys, view/general keys, TESTING &
  DEV keys, plus a mode-specific section (Classic/Economy/First Class).
  Opened with `H` anytime or the "Conductor's Manual" pause-menu button
  (reset `help_scroll_` on open); closes on H/ESC/click. In
  `handle_event` the `show_help_` branch runs FIRST (above `paused_`) so the
  manual can layer over the pause menu and closing returns to it. Pause panel
  height derives from `kPauseButtonCount` (game_scene.hpp) — bump it when
  adding pause buttons.
- Auction overlay: full-screen dimmed modal with tile preview, player bid rows,
  RAISE/PASS buttons (human), auto-bid delay (AI).
- Trade overlay: shown to trade recipient on their turn — ACCEPT/REJECT buttons.
- Economy driving uses a slot machine (Space) instead of a plain die roll.

### Button widget (src/ui/button)
- `Button::handle()` returns **true when a click callback fired**. A callback
  may rebuild the vector that owns the button (the menu settings rows do), so
  callers MUST stop iterating the moment it returns true. Internally the
  callable is copied to a local before invoking and no member is touched after
  it fires — do not "simplify" this away.
- `Button::enabled` — disabled BoardRow buttons render dimmed without the
  ◄ ► affordances and ignore all input.
- **Modern styling (2026-07):** draw() renders rounded-rect bodies with a
  vertical gradient, layered soft shadow, glass top edge, hover glow ring and
  a 2 px hover lift / press sink. Micro-interactions are **self-clocked**
  (`hover_t`/`press_t` eased inside draw() via SDL_GetTicks) and hover is
  re-derived from `SDL_GetMouseState` each draw, so containers may rebuild
  their button vectors without losing hover state. BoardRow value-box
  geometry (120 px, ◄ left-half / ► right-half) must stay in lockstep with
  the hit-test in handle(); the hovered half gets a soft highlight.
- Renderer primitives for this live in renderer.hpp: `fill_rounded_rect`,
  `fill_rounded_rect_vgrad` (smooth per-vertex vertical gradient),
  `draw_rounded_rect`.

### Background music (src/app/music)
- `Music` streams looping MP3s via `third_party/dr_mp3.h` (public-domain
  single header) + one `SDL_OpenAudioDeviceStream` pull-callback per track —
  no SDL3_mixer, no extra DLLs. Files live in `assets/music/`:
  `menu.mp3`, `gameplay_laying.mp3`, `gameplay_driving.mp3`, `pause.mp3`.
- Scenes pick the track: MainMenu enter → Menu; `GameScene::update` selects
  Pause when paused, Driving once ANY player has reached phase 2 (Driving or
  Finished, or game phase Driving/GameOver — sticky for the rest of the game),
  else Laying. `set_track` crossfades (~1 s); faded-out tracks pause their
  logical device and resume where they left off (pause music does this).
- Volume: menu VOLUME row and the M mute key drive BOTH `app.audio()` and
  `app.music()` — keep them in sync when adding new volume UI.
- Thread model: the dr_mp3 decoder is touched only by the audio-thread pull
  callback; the main thread only sets stream gains and pause/resume. Don't
  add main-thread decoder access without locking.

### Main menu
- Railway aesthetic: animated demo board with tram cutscene, departure-board
  right panel, scrolling ticker, track-rail dividers.
- Mode selector cycles CLASSIC / ECONOMY / FIRST-CLASS (Business hidden — see
  Architecture). A one-line description strip renders under the MODE row
  (`kModeDescs`, `layout_mode_desc_y_`); when the text is wider than the
  panel it marquee-scrolls station-announcement style (hold 1.2 s → glide →
  seamless wrap; `mode_desc_t_`/`mode_desc_w_`, reset in `rebuild_buttons_`).
- Selected mode is reflected in the departure header line and the
  NEXT DEPARTURE board's SERVICE row.
- Every settings change plays the audio click — for the VOLUME row this
  doubles as a live preview at the new level.
- AI DIFFICULTY / MIN DELAY / MAX DELAY rows are disabled when
  AI CONDUCTORS is 0.
- Settings: Players, AI count/difficulty, AI move delay, City layout,
  Volume (0–10), Player colours (6 presets), UI Theme, Game Mode.

### Economy mode (GameMode::Economy)
Full coin-based tile economy layered on top of Classic rules:

**Coin income table:**
| Event | Δ Coins |
|---|---|
| Game start | +15 each |
| End turn (placed ≥1 tile) | +1 |
| Placement triggers a building stop sign | +3 |
| Driving past a stop sign | +2 |
| Finish 1st / 2nd / 3rd | +8 / +5 / +3 |
| Buy from market | −price |
| Sell to market | +⌊price/2⌋ |
| Win auction | −bid |

**Market:** 3 face-up tiles with prices. Click a market tile to select it,
then click a hand tile to replace it (costs coins). SELL button: click it then
click a hand tile to sell for half-price. In Economy mode, `try_market_swap()`
is blocked — use `try_market_buy()` / `try_market_sell()` instead.
Free tile draw at end of turn reduced to 1 (from 2 in Classic).

**Auction:** triggers every 5 turns (`turn_count_ % 5 == 0`). Draws a tile from
deck, starts `GamePhase::Auction`. Players bid or pass in turn order (Open
Ascending English). After all pass, winner pays and receives tile.
`Game::continue_after_auction()` must be called by scene after resolution.

**Direct trades:** `Game::try_initiate_trade(TradeOffer)` proposes a tile+coin
swap. Recipient sees an overlay on their turn with ACCEPT/REJECT.
`try_counter_trade()` rejects original and proposes a counter.

### First Class mode (GameMode::FirstClass)
Round-limited victory-point scoring with an open contract pool — players click
a pool slot to claim contracts (`FirstClassMode::try_claim_contract`, contract
pool hit-testing in `GameScene`). Players track `vp` on `Player`. See
`src/core/mode/first_class_mode.*`.

Into-the-Breach design pillar: **perfect information + telegraphing** — every
threat/opportunity is visible before it resolves. Four interlocking rules:

- **Departure timers** — pool contracts carry `departs_in` (staggered
  `kDepartMin..kDepartMax`, cycled via `pool_draw_counter_`); ticked in
  `on_round_end`, expired offers leave and the pool refills. HUD shows a
  green/amber/red countdown bar along each slot's bottom edge.
- **Express windows** — `try_claim_contract` stamps
  `deadline_round = round + kExpressWindowBase (6) + vp_value`; delivering
  on/before it pays `+kExpressBonus` (2 VP). Portfolio footer shows `A→B·n`
  (rounds left) colored by urgency; gray = express missed (base VP only).
- **Interchange bonus** — `+kInterchangeBonus` (1 VP) per delivered endpoint
  matching an endpoint the player already delivered
  (`delivered_endpoints_` map in the mode). Rewards hub networks.
- **Rush hour** — seeded rotation (`rush_schedule_`, one building per
  `kRushPeriod` = 2 rounds, computed from `round_count`, so fully
  deterministic). `rush_building_now/next` accessors. Concession fee at the
  rush building is `kRushConcessionVP` (2 VP, else 1); deliveries touching it
  pay `+kRushDeliveryBonus` (2 VP); *claiming* the concession there (placing
  the stop tile during its rush window) pays `+kRushClaimBonus` (2 VP,
  undo-safe via `rush_claim_paid_`) — the laying-phase timing play that makes
  the telegraph actionable. Board draws a pulsing amber outline +
  RUSH badge (`draw_buildings` takes `pulse_phase`); the contract panel shows
  a `RUSH: X  NEXT: Y` strip and amber-tints rush endpoints in pool slots.

The rush strip adds 16 px above the pool slots — `contract_slot_screen_rect_`
in `game_scene.cpp` must stay in sync with `draw_first_class_contract_panel`.
AI claims go through `pick_contract_claim` (src/ai/first_class_ai.cpp).

Structural rules that differ from Classic (balance-sim driven):
- **Round limits 30/26/23/20** (2/3/4/5-6 players). The old 20/17/14/12
  ended every AI game with zero contract deliveries.
- **Elimination does NOT forfeit VP** — `compute_winner` counts eliminated
  players (they just stop taking turns); game-over overlay ranks them by VP
  like everyone else. Note: elimination sets `PlayerState::Finished` +
  `eliminated` flag in core.
- **No last-player-standing auto-win** in round-limited modes — the
  `advance_turn_` fast-path in game.cpp is gated on `!uses_round_limit()`;
  otherwise two stalled AIs ended the whole game before anyone drove.
- `FirstClassMode::vp_breakdown(player)` tallies VP by source (contracts /
  express / interchange / rush / concession / finish, + delivery count);
  invariant: fields sum to `Player::vp`. Shown on the game-over screen and
  in the sim.

## GameConfig fields

| Field | Default | Notes |
|---|---|---|
| `numPlayers` | 2 | 2–6 |
| `numAI` | 1 | first N players are AI |
| `aiDifficulty` | 1 | 0=Easy, 1=Normal, 2=Hard, 3=Expert |
| `shuffleBuildings` | false | randomises building layout |
| `aiMinThinkSec` | 0.4 | min UI delay before AI move |
| `aiMaxThinkSec` | 1.2 | max UI delay |
| `colorPreset` | 0 | 0–5, permutation of 6 player colors |
| `seed` | 0xC0FFEE | RNG seed (menu uses `SDL_GetTicksNS()`) |
| `gameMode` | Classic | Classic/Economy/FirstClass (Business enum value unimplemented → Classic) |
| `enableMarket` | false | auto-set true when gameMode==Economy |

## Game phase machine

`Setup` → `LayingTrack` ⇌ `Driving` → `GameOver`
                ↓ (every 5 turns in Economy)
            `Auction` → (continue_after_auction) → back to prior phase

`GamePhase` and `PlayerState` are separate enums. A player's `PlayerState` can
be `Driving` while the game `GamePhase` is `Auction`.

## Player state machine

`LayingTrack` → `Driving` → `Finished`
                         ↘ `Eliminated` (consecutive passes ≥ 3)

`PlayerState` and per-player data live in `Player` (player.hpp).
Economy fields on `Player`: `coins{0}`; First Class: `vp`.

## Testing

Unit tests cover: tile connectivity, rule checks, staging/undo,
`has_any_legal_move`, AI move enumeration, market, round counting.
Run with `ctest --test-dir build` or `build/linie2_tests.exe`.
