# Changelog

All notable changes to Gality Engine will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased](https://github.com/moli0516/Gality/compare/v0.3.1...HEAD)

### Added — Shared-memory frame source

- **`SharedMemoryFrameSource`** (`src/render/SharedMemoryFrameSource.hpp`) — a
  header-only POSIX receiver that lets an external process publish RGBA frames
  into Gality. It opens an existing file read-only, maps it with
  `mmap(MAP_SHARED)` and never creates, resizes, truncates or unlinks it. The
  `FrameSource` contract, `FrameSourceLayer` and `TestPatternSource` are
  unchanged, and neither new header depends on SFML.
- **Channel contract** (`src/render/FrameShmLayout.hpp`) — single source of
  truth for the wire layout: a 64-byte little-endian header (`GALITYF1` magic,
  version 1, dimensions, RGBA8 pixel format, `frameIndex`, `timestampNs`,
  `maxFrameBytes`, `payloadOffset`) followed by tightly packed RGBA8 pixels, with
  `static_assert`s on the struct size and every field offset. Limits: file size
  between 64 bytes and 64 MiB, file size == `payloadOffset + maxFrameBytes`,
  documented default capacity 1920×1080×4 (file size 8,294,464 bytes); the
  resolution may change between frames within that capacity.
- **Synchronisation** — the writer holds `flock(LOCK_EX)` while initialising the
  header and around every header + payload update; `poll()` attempts
  `flock(LOCK_SH | LOCK_NB)` and returns `false` immediately when the lock is
  taken, so the main loop never blocks. Latest-wins with no queue: a frame is new
  when its `frameIndex` differs from the last one reported (a writer restarting
  at 1 is picked up, the same index is never reported twice), the payload is
  copied into a source-owned buffer so `FrameView::pixels` stays valid until the
  next `poll()`/`start()`/`stop()`, and an invalid header mid-stream leaves
  `latest()` intact.
- **Opt-in via `GALITY_FRAME_SHM=/path/to/channel.shm`** — unset, empty or `0`
  leaves it disabled (the default); it takes precedence over
  `GALITY_TEST_PATTERN`, which is then logged as ignored. The writer (the future
  `live-bridge`) must create the channel file first: if it is missing or invalid,
  the engine logs `[Boot] Shared memory frame source unavailable: <reason>`, does
  not attach the layer and boots normally. Non-POSIX targets get a compile-safe
  stub that reports an unsupported-platform error.
- **Tests** — `tests/shared_memory_frame_source.cpp` (with its own minimal POSIX
  writer helper) covers the layout asserts, every `start()` rejection path,
  valid attach, first poll, latest-wins, non-blocking reads against a writer
  holding `LOCK_EX`, view stability, resolution changes, writer restarts,
  mid-stream invalid headers and stop/re-attach idempotence; added to both CI
  C++ test loops.
- **Docs** — `docs/architecture.md` documents the wire layout table, flock rules,
  latest-wins semantics, limits, env var and failure behaviour, and
  `README.md` documents the launch flag.
- **Phase 2A scope** — engine-side receiver only: no Python `live-bridge` writer,
  no network/WebSocket transport, no LiveTalk adapter, no codec, no audio, no DSL
  keyword and no story/asset change.

### Added — FrameSource layer

- **Model-agnostic frame source interface** — `gality::FrameSource`
  (`start`/`stop`/`isRunning`/`poll`/`latest`) and `gality::FrameView`
  (tightly packed RGBA8 pixels, width, height, monotonic `frameIndex`).
  `src/render/FrameSource.hpp` has no SFML dependency, so future producers
  (Shared Memory, WebSocket, …) can implement it without touching the
  renderer. `poll()` must never block, and newer frames win: stale frames are
  dropped, never queued.
- **`FrameSourceLayer`** — polls the attached source once per frame from
  `GalityApp::update()` and uploads to its `sf::Texture` only when `poll()`
  reports a new frame (no upload happens otherwise). It draws fullscreen in
  `sceneBuffer` right after `layerRenderer.draw()` and before the dialogue box,
  so it sits under the UI and goes through transitions, PostFX and the FX chain.
  The layer holds a non-owning `FrameSource*`; `GalityApp` owns the source.
- **`TestPatternSource`** — built-in 320×180 @ 30 fps generator: rotating colour
  bars, a sweeping highlight band and a binary frame-counter strip along the
  bottom. Fixed rate, latest-wins, no threads and no sleeps — a stalled main
  loop jumps straight to the newest frame instead of replaying skipped ones.
- **Opt-in via `GALITY_TEST_PATTERN=1`** — unset, empty or `0` leaves the layer
  disabled, which is the default; no script, config or asset change is needed,
  so default behaviour and existing scripts are unchanged.
- **Tests** — `tests/frame_source.cpp` covers fixed-rate/latest-wins semantics,
  the encoded frame counter, upload-only-on-new-frame behaviour, visibility
  gating, texture resize and the fullscreen draw; added to the CI C++ test
  build/run loop.
- **Phase 1 scope** — interface, test pattern source and render layer only: no
  Shared Memory or WebSocket source, no DSL directive and no real avatar model.

### Added — Meta blackboard counters

- **Read-only engine counters (`meta.*`, `profile.*`)** — two-layer meta
  blackboard kept outside story variables, so rollback and normal save
  snapshots never capture it. Session counters (`meta.rollbacks`,
  `meta.saves`, `meta.autosaves`, `meta.loads`) are scoped to one save slot;
  profile counters (`profile.launches`, `profile.playthroughs`) are scoped to
  the installation. Scripts read them in `IF` conditions; the compiler and
  `validate_script.py` reject writes to reserved namespaces and unknown
  dotted namespaces, and the validator warns on unknown keys (which evaluate
  to 0). The registry lives in `src/core/MetaKeys.hpp`
  (`GALITY_META_COUNTERS(X)`).
- **Persistence** — manual saves and autosaves store the session counters as
  a top-level `"meta": {"version": 1, "counters": {...}}` block; saves written
  before this change load normally with every `meta.*` at 0, and a damaged
  block is ignored. A counter includes the save being written and only
  advances in memory when the write succeeds. Profile counters live in
  `saves/profile_meta.json` (versioned; atomic temp-file + rename write;
  missing or corrupt file falls back to zeros). `profile.launches` is counted
  and saved on every boot, and `profile.playthroughs` is saved immediately
  when a new game starts.
- **Profile CLI** — `--dump-profile-meta` prints the profile JSON and exits
  without opening a window or writing files; `--reset-profile-meta` rewrites
  the profile file with zeroed counters and then boots normally.
- **DebugOverlay Meta tab and scaling** — new read-only `Meta` tab lists every
  session and profile counter from the registry (live values, no inputs or SET
  buttons). DebugOverlay metrics and text sizes now scale from a 720p logical
  canvas (1x–3x via `uiScale`, 1.5x at 1080p) so the overlay stays legible at
  high resolutions.
- **Tests and docs** — `tests/meta_blackboard.cpp` (274 checks covering the
  registry, read routing, read-only writes, saturation, save/autosave
  round-trips, legacy saves, profile load/save/reset, CLI parsing and dump
  output); `devtools/tests/test_meta_namespace.py` (21 tests for the
  compiler/validator rules); CI runs both. `docs/script_language.md` documents
  script usage and `docs/architecture.md` documents the design, file formats,
  hooks and flags.

### Added — Auto-attached face parts

- **Naming-convention face parts** — when a node sets a base character
  (`char`, `char_left`/`char_center`/`char_right`), the compiler now looks for
  `<base>_blink.<ext>` and `<base>_mouth_open.<ext>` in the same directory with
  the same extension. Existing files are emitted as that slot's blink/mouth
  parts exactly as if written explicitly; missing files are skipped silently.
  Explicit `blink*`/`mouth*` directives (including empty values) override
  derivation, `overlay_*` is never derived, and existing scripts compile to
  identical JSON.

### Added — Mouth-only `speaking_char` directive

- **`speaking_char: left | center | right | none`** — declares which on-stage
  slot is speaking on this node and controls **only** mouth animation
  (typewriter- and voice-driven). It never changes `active_char`, the active
  slot, dim/tint colors, voice panning or blinking. Values are
  case-insensitive and whitespace-trimmed; empty or unknown values mean `none`.
  The directive is node-scoped (it does not persist), and a node without it
  keeps the previous behavior — the mouth follows the active slot — so existing
  scripts behave identically and compile to identical JSON. Narration (`旁白`)
  and protagonist (`我`) lines can now keep the persisted `active_char`
  highlight without opening that character's mouth. Choice, condition and
  action nodes ignore the directive exactly like `active_char`; naming a slot
  with no mouth part keeps every mouth closed. No new save state is added: the
  value is read from the node currently being displayed, so it stays correct
  after load, rollback and F1/F2 debug jumps. `validate_script.py` warns (never
  fails) on values outside `left`/`center`/`right`/`none`.
- **Tests** — `devtools/tests/test_speaking_char.py` covers compiler emission,
  case/whitespace normalization, `none` fallbacks, absent directives and the
  validator warning; `tests/layered_character_parts.cpp` covers
  `speaking_char: none` with a running typewriter, `speaking_char: left` while
  the active slot is `right`, the `active_char` fallback, non-persistence,
  identical active slot/dimming/tint, and load, rollback and F1/F2 debug jump.
- **Story usage** — the 30 nodes in `assets/scripts/main_story_multi.gality`
  where `我` or `旁白` speaks while a character is staged now declare
  `speaking_char: none`, so the staged character's mouth stays closed while
  someone off-screen talks.

### Fixed — renderer texture lifetime

- **Background/CG/character texture ownership** — `LayerRenderer` now keeps its
  own `std::shared_ptr<sf::Texture>` for the background, CG, and each character
  slot's base texture, so LRU cache eviction can no longer destroy a texture
  still bound to a sprite (which rendered white). Replacing or clearing a
  sprite releases the owned texture, and failed background/CG loads keep the
  previous valid texture/path instead of entering the 1×1 empty-texture state.

### Fixed — active_char none and F1/F2 debug jump

- **`active_char: none`** — explicit `none`, empty, or unknown values now clear
  the active slot in legacy mode too; when no slot is active, every visible
  character base and layered part renders with the inactive
  `(140, 140, 150, 220)` tint, no mouth animation plays, and voice stays
  centered.
- **F1/F2 debug jump** — DebugOverlay Node Jumper and NodeGraphViewer card
  jumps now reset presentation state (character stage/parts/active slot,
  blink/mouth controllers, background, CG, FX chain, weather, notifications,
  typewriter/auto/skip/hidden, voice and BGM) and clear rollback history before
  applying the target node, while keeping Blackboard variables and flags.
  Choice targets reset and show choices with no presentation applied.
- **Tests** — `tests/layered_character_parts.cpp` covers legacy `active_char`
  clearing, headless no-active-slot dimming for bases and parts, and
  debug-jump reset/history/variable behavior.
- **Docs** — `docs/script_language.md`, `docs/character_guide.md`, and
  `docs/architecture.md` updated for no-active-speaker dimming and F1/F2 jump
  behavior.

### Added — FX Registry

- **`FXBase` / `FXRegistry` / `FXChain`** — abstract effect interface, Meyers
  singleton factory registry with clear duplicate-name rejection, and an
  ordered chain that ping-pongs between two reusable logical-size
  `RenderTexture`s (no per-frame allocation). Effects render in logical
  1920×1080 coordinates and never use the window size.
- **Auto-registration** — `REGISTER_FX(ClassName, "name")` uses an inline
  variable for static-init-order safety; CMake globs `src/fx/*.hpp` into a
  generated `fx_modules.hpp` so adding a module needs no engine/source edit.
- **Example modules** — `vignette`, `film_grain`, `crt`,
  `chromatic_aberration`, and `color_tint` (tint/sepia) as header-only modules
  with embedded GLSL 1.20 shaders and pass-through fallback.
- **DSL** — node attribute `fx: <name> | key=value, key=value` plus
  `fx: clear` / `fx: none`; the compiler validates names/parameters,
  `validate_script.py` warns about unknown names, and the runtime logs and
  ignores unknown effects without crashing.
- **Persistence** — active FX chain is stored in `SaveSnapshot` / saves under
  `"fx"`; old saves without the field still load; rollback restores FX state;
  new game/return-to-title clears the chain.
- **Accessibility** — `film_grain`, `crt` and `chromatic_aberration` honor
  `reduceMotion` (freeze grain/pulse animation and disable CRT flicker);
  `FXBase` exposes an `effectiveShakeScale()` helper that returns `0` when
  `reduceMotion` is enabled.
- **Tests** — `tests/fx_registry.cpp` (registry, chain, ping-pong buffers,
  persistence, DSL parsing, accessibility) and `devtools/tests/test_fx_dsl.py`
  (compiler and validator `fx:` DSL tests).
- **Build & CI** — `build_dev.sh` macOS/Linux development build script
  (compile/validate selected script, pack assets, RelWithDebInfo
  `GALITY_DEV_BUILD=ON` build in `build-dev/`, package in `dist-dev/`);
  `.github/workflows/ci.yml` macOS job builds and runs `fx_registry` with the
  other C++ regression tests, and the Ubuntu job runs the Python unit tests
  including `test_fx_dsl.py`.
- **Docs** — new [FX Registry](docs/fx_registry.md) guide;
  `docs/script_language.md`, README, Roadmap and this Changelog updated.

### Fixed — Clean Clone Build & CI

- **Tracked placeholder character parts** — the four part PNGs referenced by
  `main_story_multi.gality` (`senior_normal_blink`,
  `senior_normal_mouth_open`, `junior_normal_blink`,
  `junior_normal_mouth_open`) are now tiny tracked placeholders. A clean clone
  can compile the story without local art; other character art stays ignored.
- **Clean-clone validation** — `validate_ignore.json` lists the intentionally
  untracked media resources so `validate_script.py` passes on a fresh checkout
  while still checking script structure and part files.
- **Font-less test runs** — C++ UI tests fall back to a system Unicode font when
  the untracked `assets/fonts/font.ttf` is absent.
- **CI** — `.github/workflows/ci.yml` runs Python compile/validate/tests on
  Ubuntu and the macOS build, app bundle verification, and C++ regression tests.

### Changed — Character Slot Persistence

- **`char_*` directives now persist across nodes** — unspecified slots stay on
  screen as documented; previously any dialogue node without a `char_*`
  directive cleared the entire character stage. Changing/removing a base still
  clears that slot's layered parts, and empty values clear individual slots.
- **New-run stage reset** — the character stage (bases and layered parts) is
  reset at the start of a new run: `node_01` after the `end_choice` loop, a new
  game from the title, and returning to the title.
- **Legacy opt-out** — add `@char_persistence legacy` before the first node in a
  `.gality` script to restore the old clear-on-omit behavior. The default is
  `persist`. `assets/scripts/main_story_multi.gality` opts into `legacy` to
  preserve its authored behavior.
- **Save compatibility** — snapshots record the char persistence mode; old
  saves without the field still load and default to `persist`. Script mode is
  derived from the loaded script.

### Added — Layered Character Parts

- **DSL directives** — per-slot `blink`, `mouth`, `overlay` (center shorthand)
  plus `blink_left`/`blink_center`/`blink_right`, `mouth_*` and `overlay_*`;
  empty values remove a part, parts persist between nodes, and changing/removing
  a base character clears that slot's parts unless re-specified in the same node
- **Rendering** — transparent part PNGs share the base sprite scale, position,
  bottom alignment and active/inactive dimming with draw order base → overlay →
  mouth → blink; at runtime, missing part files log once and fall back to the
  base sprite (the compiler rejects missing part files before runtime)
- **Blink controller** — per-slot randomized intervals and closed-frame duration,
  seeded deterministic mode for tests, paused during transitions
- **Mouth controller** — typewriter/voice driven open-close toggling for the
  active slot only, closing immediately when text completes or the node changes
- **Theme config** — optional `characterParts` block in `ui_theme.json` with
  `enabled`, `blink.minInterval`/`maxInterval`/`duration` and
  `mouth.enabled`/`interval`; existing configs load unchanged
- **Save / load / rollback** — `SaveSnapshot` and `SaveManager` persist part
  paths and char persistence mode; old saves without these fields still load;
  rollback restores part layers
- **Tooling** — compiler rejects missing part files, `validate_script.py`
  checks part resources, `devtools/scripts/gen_placeholder_character_parts.py`
  generates tiny placeholder PNGs, and `assets/scripts/layered_parts_demo.gality`
  provides a minimal demo script
- **Tests** — `tests/layered_character_parts.cpp` covers DSL/compiler parsing,
  ScriptLoader mapping, persist and legacy persistence/clearing, restart reset,
  save/load/rollback in both modes, deterministic blink/mouth timing, renderer
  draw order and missing-file fallback, theme defaults/round-trip, and a
  main-story regression proving legacy mode matches the old stage model
- **Docs** — Character Guide, Script Language, UI Theme and Roadmap updated

### Added — macOS App Bundle

- **`dist/Gality.app`** — `./build_game.sh` now produces a self-contained macOS app bundle
  (Info.plist, app icon, bundled & relinked Homebrew dylibs, ad-hoc code signing)
- **Writable data redirection** — saves / settings / screenshots go to
  `~/Library/Application Support/Gality/` when running from the bundle
- **Optional DMG** — `./build_game.sh --dmg` or `MAKE_DMG=1`
- **Optional signing identity** — `CODESIGN_IDENTITY` env var (default ad-hoc)

### Added — Dev-only UI Theme Editor

- **Visual theme editor (F3)** for `assets/config/ui_theme.json`, compiled only in Dev builds
  - Live preview using the real `DialogueBox`, `ChoiceUI` and `NotificationUI` classes
  - Inspector widgets: number scrub/typed fields, RGBA + hex color picker, dropdowns,
    checkboxes, text fields, nine-slice margin editor, dialogue button list
  - Direct manipulation on the preview: select, drag move, resize handles, Shift axis
    lock, arrow-key nudge (1 px, Shift = 10 px), optional 8 px snap-to-grid
  - Undo/redo history, dirty marker, Save / Discard / Cancel confirmation modal
  - Atomic save with `.bak` backup, validation, unknown-key and key-order preservation
  - Live reload of the real game UI after save
  - Dev builds prefer the loose `ui_theme.json`; Release builds are unchanged
  - Disabled inside the macOS `.app` bundle
- **Docs**: [docs/ui_editor.md](docs/ui_editor.md)

### Added — Dialogue HUD Button Nine-slice Images

- **Optional HUD button images** — `dialogueButtons.normalImage` and
  `dialogueButtons.hoverImage` use the existing nine-slice config structure;
  when disabled/missing, the existing solid-color fallback is unchanged
- **Rendering** — HUD buttons draw through `NineSliceSprite`, keeping centered
  labels, hit testing, hover behavior and text colors; hover/active uses the
  hover image
- **Editor** — Dialogue Buttons inspector gains Normal Image / Hover Image
  nine-slice sections (texture, margins, modes, pixel snap/scale, canvas and
  sliced previews) applied to all HUD buttons
- **Tooling/docs** — `ui_hud_button_normal.png` / `ui_hud_button_hover.png`
  (96×36, borders 16/16/12/12) added to the placeholder generator, sprite
  standard and validator coverage; `docs/ui_theme.md` documents the exact
  enabling values

### Added — Dialogue Text Layout & Main Menu Theme

- **Dialogue / name box text settings** — optional `dialogueBox.text.*` and
  `dialogueBox.nameBox.text.*` keys for color, font size, line spacing,
  padding, outline and shadow; text wraps/clips inside the padded rectangle and
  existing configs keep their old look
- **Dev editor text tools** — inspector fields for the new text keys plus a
  dashed padded-text overlay with draggable edge handles on the preview
- **Main menu theme section** — optional `mainMenu` in `ui_theme.json` controls
  title/subtitle/version text, large/small button groups, per-state colors and
  optional normal/hover nine-slice images; rendered by the real `TitleMenu`
  with background/BGM/particles still from `title_menu.json`
- **Dev editor Main Menu scene** — `Game UI` / `Main Menu` preview switch,
  real `TitleMenu` preview, selection/direct move, inspector editing and
  editable button labels
- **Menu button placeholder sprites** — `ui_menu_button_normal.png` /
  `ui_menu_button_hover.png` (240×72, borders 32/32/24/24) added to the sprite
  generator, validator and sprite standard
- **Tests** — `tests/ui_text_mainmenu.cpp` covers padding/color/outline,
  name alignment, main menu with/without images, theme round-trip and default
  layout fidelity

### Changed — Nine-slice Rendering Revamp

- **Rendering fixes** — nine-slice sprites now render from a single
  `sf::VertexArray` (one draw call, lazy rebuild) with pixel snapping,
  half-texel UV inset, border clamping/scaling for undersized targets, and
  real `getGlobalBounds()` reporting
- **Fixed** — nine-slice sprites rendered blank after the revamp because
  SFML 3 expects texture coordinates in texture pixels by default; the Dev
  editor preview also gained layer toggles (chapter notification off by default)
- **Optional config keys** — `edgeMode` (`stretch`|`tile`), `centerMode`
  (`stretch`|`tile`), `pixelSnap` (default `true`) and `pixelScale`
  (default `1.0`); existing `ui_theme.json` files work unchanged
- **Validation** — Dev UI theme editor validates modes, scale, border values
  and PNG border fit before saving, with three live sliced previews
- **UI Sprite Standard** — new [docs/ui_sprite_standard.md](docs/ui_sprite_standard.md),
  placeholder generator (`devtools/scripts/gen_placeholder_ui.py`) and
  validator (`devtools/scripts/validate_ui_sprites.py`, `--strict` supported)

### Planned

- **AI toolchain integration** — translation (DeepL), TTS (Azure), image (SD), dialogue (GPT-4)
- **WebAssembly build** — pending SFML Emscripten support
- **Cross-platform CI/CD pipeline** — GitHub Actions for Windows / macOS / Linux
- **itch.io release** — demo story distribution
- **Steam release preparation** — SDK integration, achievements, cloud saves
- **FX registry** — user-defined C++ `.hpp` modules
- **Notification system** — additional types (achievement banner, tip popup)

## [0.3.1]https://github.com/moli0516/Gality/compare/v0.3.0...v0.3.1 - 2026-09-19

### Added — Performance & Diagnostics

- **LRU Cache statistics** — hit / miss / eviction counters
  - `getHitCount()` / `getMissCount()` / `getEvictionCount()`
  - `getHitRate()` — computed hit rate
  - `getTotalAccesses()` — total access count
- **`estimateMemoryBytes()`** — sum of cached item sizes via user-provided estimator
- **`setCapacity()`** — runtime capacity adjustment with eviction
- **`forEach()`** — iterate all cached entries (for statistics)
- **`resetStats()`** — clear counters for testing
- **`setSizeEstimator()`** — custom size function for memory tracking
- **DebugOverlay Diagnostics tab** — cache statistics display
  - Size / capacity per cache
  - Hit rate (percentage)
  - Hit / miss / eviction counts
  - Estimated memory (MB)
  - Total cache memory across all caches

### Added — Build & Validation

- **`devtools/scripts/validate_script.py`** — static analysis tool
  - **Reachability analysis** — detect unreachable nodes / islands
  - **Dangling reference detection** — `-> node_X` where target doesn't exist
  - **Ending detection** — by naming convention (`*ending*`, `end_*`, `*_end`)
  - **Dead-end detection** — nodes with no outgoing transitions
  - **Missing resource detection** — `bg`, `bgm`, `cv`, `char_*` files
  - CLI flags:
    - `--ignore-unreachable` — comma-separated list of expected unreachable nodes
    - `--no-config` — skip loading config file
    - `--quiet` — only print errors (CI mode)
  - Exit codes: `0` = pass, `1` = issues found
  - Auto-loads `devtools/config/validate_ignore.json`
- **`devtools/config/validate_ignore.json`** — project-specific ignore rules
  - `unreachable` — list of intentional backup nodes
  - `missing_resources` — list of known-missing resources
- **Build pipeline integration** — script validation runs after `.gality` compilation
  - `build_dev.bat`: `[2/7] Validate compiled script`
  - `build_prod.bat`: `[2/7] Validate compiled script`
  - `build_game.sh`: `[2/5] Validate compiled script`
  - Build aborts (exit code 1) on validation failure
  - Prevents shipping builds with dangling references or missing resources

### Added — Shaders

- **`assets/shaders/code_rain.frag`** — Matrix-style falling code effect
  - GLSL 1.20 fragment shader
  - 48 columns × 32 rows grid
  - Per-column independent fall speed
  - Leading edge bright + trail decay
  - Configurable base color via `u_color` uniform
  - Optional horizontal glow bleed
  - Used in title menu

### Changed

- **Voice cache capacity**: 20 → **500**
  - Fixes continuous CV eviction during Skip mode
  - Console no longer floods with `[LRU Cache] Evicted` messages
- **Texture cache capacity**: 50 → **100**
  - Reduced eviction pressure for multi-slot character scenes
- **DebugOverlay Diagnostics tab** restructured with cache statistics
  - Uses `sf::RenderTexture` for reliable text clipping
  - Text no longer overflows panel boundary
  - Tab buttons remain visible during scroll

### Fixed

- **`sf::Int16` → `std::int16_t`** — SFML 3.x removed fixed-width typedefs
- **Voice cache overflow** — during Skip mode, every new CV evicted the oldest one (hit rate ~0%)
- **DebugOverlay text overflow** — switched from mask rectangles to `sf::RenderTexture` for guaranteed clipping
- **`code_rain.frag` missing file** — title menu was logging `Failed to load code rain shader` on startup

### Performance

- **Performance baseline established** via automated benchmark

  - 9 scenarios tested (baseline, character counts, effects, weather, long text)
  - All scenarios: **59+ FPS** with VSync disabled
  - Peak memory: **25.45 MB**
  - No cache evictions during normal play
- **Benchmark results** (Windows 11, MSVC 2022, Release, VSync OFF):


  | # | Test               | Avg FPS | Min FPS | P99 (ms) | Memory (MB) |
  | - | ------------------ | ------- | ------- | -------- | ----------- |
  | 1 | `baseline_static`  | 59.89   | 55.50   | 18.09    | 3.52        |
  | 2 | `single_character` | 59.54   | 57.85   | 17.40    | 7.31        |
  | 3 | `double_character` | 59.56   | 55.67   | 17.60    | 14.62       |
  | 4 | `triple_character` | 59.71   | 58.97   | 17.57    | 18.42       |
  | 5 | `glitch_effect`    | 59.87   | 59.26   | 17.38    | 21.94       |
  | 6 | `wave_rainbow`     | 59.76   | 59.10   | 17.58    | 21.94       |
  | 7 | `weather_sakura`   | 59.42   | 58.79   | 17.71    | 25.45       |
  | 8 | `weather_rain`     | 59.41   | 58.96   | 17.31    | 25.45       |
  | 9 | `long_text`        | 59.54   | 58.79   | 17.58    | 25.45       |
- **Bottleneck analysis**:

  - Weather system: ~0.5 FPS cost (particle updates + draws)
  - Cold start: `baseline_static` Min FPS 55.50 (first frame after shader compile)
  - No CPU or GPU bottleneck in normal gameplay

### Documentation

- **DEVLOG.md** updated with Day 5 (performance) and Day 6 (stability) entries
  - LRU cache enhancement details
  - Voice cache fix rationale
  - Full benchmark methodology
  - Test suite descriptions
  - Week 1 summary section

## [0.4.0] - 2026-09-21

### Added — CG System

- **CG overlay layer** — `LayerRenderer` now supports full-screen CG above characters
  - `setCG()` / `setCG(path, windowSize)` / `getCurrentCG()` / `hasCG()`
  - `cg: clear` and `cg: none` to remove CG
  - CG persists across nodes until explicitly cleared
- **DSL attribute** — `cg:` in `.gality` nodes
  - `gality_compiler.py` parses `cg` attribute
  - `StoryNode.cgImagePath` field
  - `ScriptLoader` reads `cg` to `cgImagePath`
- **Unlock tracking** — `cg_unlocked_<path>` written to `Blackboard`
- **Save/load integration** — `SaveSnapshot.cgImagePath`
  - `SaveManager` serializes and deserializes CG state
  - `StoryExecutor::updatePresentationState()` accepts `cg` parameter
  - `performRollback()` restores CG state
- **17 CG assets** — 7 scene CGs + 10 ending CGs
  - 666MB memory block, server room glitch, ghost behind, I'M STILL HERE
  - Library revelation, rooftop promise, datastream faces
  - 10 ending CGs (true, commercial, indie, academic, pointer, parasite, segfault, ascendance, survivor, reset)

### Added — Gallery UI

- **`GalleryUI`** — full CG gallery system
  - 5-column grid layout with 320×180 thumbnails
  - Full-screen viewer with `contain` scaling
  - Left / Right navigation between unlocked CGs
  - Mouse wheel + Up/Down key scrolling
  - Bottom fade mask + right-side scrollbar
  - Hover highlight + title display
  - ESC returns to grid, ESC again closes
- **`GalleryProgress`** — global persistent unlock tracking
  - `saves/gallery_progress.json` — independent of save slots
  - `GalleryProgress::unlock(key)` returns `bool` to distinguish new unlocks
  - `GalleryProgress::isUnlocked(key)` for lookup
  - Auto-saves on unlock
- **`gallery.json`** — data-driven CG list
  - `entries[]` with `path`, `title`, `unlockKey`
  - Auto-generates `unlockKey` if not provided
- **Title menu integration**
  - New `GALLERY` button
  - `SETTINGS` / `EXIT` now side-by-side
  - Adjusted button positions to avoid overlap

### Added — SFX System

- **`SoundRegistry`** — data-driven UI sound configuration
  - `assets/config/ui_sounds.json`
  - `enabled` global switch
  - `globalVolume` multiplier
  - Per-sound `path` and `volume`
- **`AudioManager::playSFX(key)`** — play by logical name
  - LRU cache for sound buffers (capacity 50)
  - Concurrent sound limit (8)
  - Auto-cleanup of stopped sounds
- **8 sound events**
  - `click`, `hover`, `transition`, `save`, `load`
  - `cg_unlock`, `choice`, `error`
- **SFX callbacks wired to all UI**
  - `DialogueBox` — button click, button hover
  - `TitleMenu` — button click, button hover
  - `SettingsUI` — tab, slider, dropdown, toggle, action button, confirm
  - `SaveLoadUI` — slot click, slot hover, empty slot error
  - `GalleryUI` — thumbnail click, viewer navigation, empty unlock error, hover
  - `TransitionSystem` — transition start

### Added — Notification System

- **`NotificationUI`** — data-driven notification system
  - Corner cards (info / success / warning / error)
  - Full-screen chapter cards
  - Slide-in / slide-out animations
  - Auto-queue (max 3 concurrent)
- **5 notification types**
  - `info` — blue accent
  - `success` — green accent
  - `warning` — yellow accent
  - `error` — red accent
  - `chapter` — gold, full-screen
- **Data-driven style** — all parameters from `ui_theme.json`
  - `corner` — width, height, padding, margins, accent width, font sizes, offsets, colors
  - `chapter` — overlay color, font sizes, title/subtitle colors, line width/height/offset/color
  - `sound` — per-type SFX key mapping
  - `timing` — maxActive, slideDuration, infoDuration, chapterDuration
- **DSL attribute** — `notify: <type> | <title> | <subtitle>`
  - `gality_compiler.py` parses `notify` attribute
  - `StoryNode` extended with `notifyType`, `notifyTitle`, `notifySubtitle`
  - `ScriptLoader` parses `|`-separated notify string
- **Auto CG unlock notification** — fires on first unlock
  - Uses `GalleryUI::getTitleForPath()` for CG title lookup
- **4 chapter cards** — 序幕 / 第一幕 / 第二幕 / 第三幕
- **7 story notifications** — info / warning / error at key narrative moments
- **10 ending achievements** — one per ending

### Added — Title Menu BGM Continuity

- **`TitleMenu::setVisible(show, keepBGM)`** — optional parameter
  - Gallery opens with `keepBGM = true`, so title BGM continues
  - Closing gallery returns to title without restarting BGM

### Changed

- **Gallery grid** — 4 columns → **5 columns**
  - `gridStartX` 100 → 80
  - Utilizes full screen width
- **`GalleryUI::handleKeyPressed()`** — added Up / Down scrolling in grid mode
- **`GalleryUI::handleMouseMove()`** — hover only triggers SFX on state change
- **`GalleryUI::handleMouseClick()`** — sets `selectedIndex` on unlock
- **`StoryNode`** — added `cgImagePath`, `notifyType`, `notifyTitle`, `notifySubtitle`
- **`SaveSnapshot`** — added `cgImagePath`
- **`StoryExecutor::updatePresentationState()`** — added `cg` parameter
- **`UITheme`** — added `NotificationStyle` with 4 sub-structs

### Fixed

- **`GalleryProgress`** — unlock state no longer depends on save slots
  - Previously required loading a save to see unlocked CGs
  - Now persisted in `saves/gallery_progress.json`
- **Gallery left/right navigation** — was empty placeholder, now functional
- **Gallery bottom clipping** — added fade mask + scrollbar
- **Gallery `getEntryIndexAt()`** — now accounts for `scrollOffset`

### Performance

- **SFX cache** — LRU, capacity 50, size estimator registered
- **Notification** — max 3 concurrent, auto-cleanup
- **Gallery thumbnails** — lazy-loaded, cached after first display
- **Gallery full texture** — released when closing viewer

### Documentation

- **CHANGELOG.md** — added 0.4.0 section
- **`ui_theme.json`** — added `notification` block with all style parameters
- **`ui_sounds.json`** — new file documenting all SFX keys
- **`gallery.json`** — new file listing all 17 CG entries

## [0.3.0]https://github.com/moli0516/Gality/compare/v0.2.0...v0.3.0 - 2026-09-17

### Added — Text Effects System

- **FontManager** singleton with dynamic font loading and graceful fallback
- **Text shadow** — configurable offset, color, and blending
- **Text outline** — 8-direction copy method (optional, disabled by default)
- **Rich inline tags**:
  - `<wave>` — vertical sine wave animation
  - `<rainbow>` — HSV color cycling
  - `<glitch>` — RGB chromatic aberration + jitter
  - `<speed=N>` — per-character typewriter interval
  - `<w=N>` — mid-text pause
- **Forced read system**:
  - `no_skip: true` node attribute prevents skipping during typewriter
  - `wait: N` node attribute forces mandatory delay after typewriter
  - Skip mode auto-stops on forced read nodes
  - Blinking red indicator in bottom-right corner during forced read

### Added — Nine-Slice UI System

- **`NineSliceSprite`** class with SFML 3.x compatibility
  - Uses `std::vector` instead of `std::array` to avoid default construction
  - Corner decorations, edge stretching, center scaling
  - Color and alpha control
- **Data-driven UI theme** (`ui_theme.json`) now supports nine-slice configuration
  - `backgroundImage` / `nameBoxImage` for dialogue box
  - `normalImage` / `hoverImage` for choice buttons
- Applied nine-slice to choice buttons in demo
- Dialogue box supports nine-slice (with AI-generated blue circuit board frame)

### Added — Custom UI Image System

- Extended `UITheme` to support per-element image configuration
- `NineSliceConfig` with `enabled`, `texturePath`, `left`, `right`, `top`, `bottom`
- Fallback to solid color when image fails to load

### Added — Tooling

- `devtools/private/trim_ui_assets.py` — auto-crop whitespace from AI-generated UI
- `devtools/private/measure_bounds.py` — detect nine-slice boundary candidates
- `devtools/private/crop_name_box.py` — horizontal frame cropping utility
- `devtools/scripts/gality_compiler.py` now parses `no_skip` and `wait` attributes

### Added — Demos

- `assets/scripts/test_day4.gality` — full Day 4 feature test
- `assets/scripts/test_fx.gality` — comprehensive text effects showcase
- `assets/scripts/text_effects_showcase.gality` — narrative effect recipes

### Changed

- `DialogueBox` refactored for full inline tag parsing
- `UITheme` extended with `TextShadowStyle`, `TextOutlineStyle`, `FontConfig`
- `StoryNode` extended with `noSkip`, `noSkipWait` fields
- `ScriptLoader` loads new node attributes
- Migrated all font loading to `FontManager` singleton

### Fixed

- `std::array<sf::Sprite, 9>` default construction issue (SFML 3.x)
- `NineSliceSprite` now uses `std::vector` to avoid default construction
- `localtime` warnings in `SafeTime.hpp`
- `NodeGraphViewer` unused parameter warnings

### Performance

- **60 FPS verified** with all text effects enabled
- Text shadow: 2x draws per glyph
- Text outline: 9x draws per glyph (disabled by default)
- Glitch: up to 3x draws per glitched glyph
- No frame drops during normal dialogue

### Documentation

- `docs/` updates for 16:9 aspect ratio
- Architecture documentation
- Performance tuning guide

## [0.2.0]https://github.com/moli0516/Gality/compare/v0.1.0...v0.2.0 - 2026-09-15

### Added — Core Engine

- Data-driven UI theme (`ui_theme.json`) with full hot reload
- **Save/Load system** with JSON snapshots
- **Time Machine Rollback** (128-step state snapshot stack)
- **Backlog UI** with scrollable history
- **Settings UI** (audio, graphics, system tabs)
- **Hot reload** for scripts and shaders (dev build)
- **Debug overlay** (`F1`) with 4 tabs: Blackboard, Node Jumper, Diagnostics, Console
- **Node graph viewer** (`F2`) with live node editing
- **Weather system** — rain, snow, sakura, none

### Added — Rendering

- 16:9 aspect ratio support
- Letterbox viewport calculation
- Dual-buffer offscreen compositor

### Added — Build System

- `build_dev.bat` — one-click develop build
- `build_prod.bat` — one-click product build
- `build_game.sh` — macOS/Linux build script
- Distribution packaging with runtime DLLs

### Changed

- Refactored `StoryNode` for multi-slot character rendering
- Improved `StoryExecutor` state machine
- README rewritten with feature tables

### Fixed

- Multiple `AudioManager` crossfade fixes
- Configuration persistence

## [0.1.0]https://github.com/moli0516/Gality/releases/tag/v0.1.0 - 2026-09-14

### Added — Initial Release

- **Core engine**: SFML 3.x, C++17
- **`.gality` DSL** + Python compiler (`gality_compiler.py`)
- **Asset packer** (`gality_packer.py`) with XOR encryption
- **Dialogue system** with typewriter effect
- **Choice system** with branching
- **Multi-slot character rendering** (Left / Center / Right)
- **Character dimming** for non-speaking characters
- **Transition system** with 4 mask types (diamond, wipe_left, dissolve, clock)
- **GLSL PostFX pipeline**: dual-pass Gaussian blur, screen shake
- **LRU texture cache** (capacity 50)
- **VSCode language extension** (`gality-language-support-1.0.0.vsix`)
- **~3000 node demo story** with 4 routes, 10 endings
- **Asset pack VFS** with O(1) offset lookups

### Infrastructure

- `vcpkg.json` for dependency management
- CMake 3.20+ build configuration
- GitHub repository initialized

[Unreleased]: https://github.com/moli0516/Gality/compare/v0.4.0...HEAD
[0.4.0]: https://github.com/moli0516/Gality/compare/v0.3.1...v0.4.0
[0.3.1]: https://github.com/moli0516/Gality/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/moli0516/Gality/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/moli0516/Gality/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/moli0516/Gality/releases/tag/v0.1.0
