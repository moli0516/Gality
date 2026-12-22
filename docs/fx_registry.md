# FX Registry

**Built-in post-processing effects and extensible, auto-registering C++ effect modules.**

The FX Registry gives every story node an optional `fx:` attribute. Five
effects ship built in and can be used from a `.gality` script with no C++ at
all. Engine developers can add new effects by dropping a header-only `.hpp`
module under `src/fx/` and registering it with `REGISTER_FX` — no engine file
needs to be edited.

---

## Table of Contents

1. [Use the Built-in Effects from a Script](#1-use-the-built-in-effects-from-a-script)
2. [Write Your First Custom Effect](#2-write-your-first-custom-effect)
3. [Troubleshooting](#3-troubleshooting)
4. [Limits and Honest Notes](#4-limits-and-honest-notes)
5. [Architecture (Reference)](#5-architecture-reference)
6. [Writing an FX Module (Reference)](#6-writing-an-fx-module-reference)
7. [Parameters (Reference)](#7-parameters-reference)
8. [Lifecycle (Reference)](#8-lifecycle-reference)
9. [DSL Syntax (Reference)](#9-dsl-syntax-reference)
10. [Built-in Module Reference](#10-built-in-module-reference)
11. [Accessibility](#11-accessibility)
12. [Persistence: Save / Load / Rollback](#12-persistence-save--load--rollback)

---

## 1. Use the Built-in Effects from a Script

**You do not need C++ to use the built-in effects.** Add one `fx:` line to a
node in your `.gality` script.

### The five built-in effects

| Effect name | Parameters (defaults and valid ranges) | What it does |
|---|---|---|
| `vignette` | `strength=0.55` (0–1), `radius=0.45` (0–1), `softness=0.55` (0.01–1) | Darkens the edges of the frame |
| `film_grain` | `intensity=0.12` (0–1), `speed=10` (0–120), `grain=2` (1–64 logical pixels) | Animated monochrome grain; frozen under `reduceMotion` |
| `crt` | `curvature=0.08` (0–0.5), `scanlines=0.25` (0–1), `lines=270` (1–1000), `flicker=0` (0–0.5) | CRT scanlines and slight barrel curvature; flicker disabled under `reduceMotion` |
| `chromatic_aberration` | `strength=2` (0–64 logical pixels), `angle=0` (degrees), `animate=false` (`true`/`false`), `speed=2` (0–60) | RGB channel separation; pulse frozen under `reduceMotion` |
| `color_tint` | `mode=sepia` (`sepia` or `tint`), `color=#ffb347` (`#RRGGBB` or `RRGGBB`), `strength=0.6` (0–1) | Sepia grading, or a color tint when `mode=tint` (`color` is used only for `tint`) |

Notes verified in the module code (`src/fx/*.hpp`):

- Parameter names are lowercase and case-sensitive.
- Numeric values are clamped to the ranges above. Values that are not valid
  numbers fall back to the default. Unknown parameter names are ignored.
- Booleans accept `true`/`1`/`yes`/`on` and `false`/`0`/`no`/`off`
  (case-insensitive).
- `color` accepts `#RRGGBB` or `RRGGBB`; an invalid color falls back to the
  default `#ffb347`.
- For `color_tint`, `mode=tint` is matched case-insensitively; any other value
  behaves as `sepia`.
- `chromatic_aberration`'s `strength` and `film_grain`'s `grain` are in
  **logical pixels** (the logical frame is 1920×1080), never window pixels.

### Copy-paste: one effect

```gality
@start fx_demo

[fx_demo]
fx: vignette | strength=0.6, radius=0.45, softness=0.55
旁白: 畫面角落變暗了。
-> fx_demo
```

Save, compile, validate, and run with the commands in
[Write Your First Custom Effect](#2-write-your-first-custom-effect) or your
usual build workflow (`./build_dev.sh` / `build_dev.bat`).

### Copy-paste: layer effects over consecutive nodes

Effects are **persistent**: an effect stays active across nodes until another
`fx:` adds or replaces an effect, or `fx: clear` / `fx: none` removes
everything. To layer effects, add them over consecutive nodes:

```gality
@start layer_demo

[layer_vignette]
fx: vignette | strength=0.5
旁白: 先套用暗角。
-> layer_grain

[layer_grain]
fx: film_grain | intensity=0.15, grain=2
旁白: 再加一層底片顆粒；暗角仍然有效。
-> layer_clear

[layer_clear]
fx: clear
旁白: 關閉所有畫面特效。
-> layer_clear
```

- The chain runs in the order effects were added: `vignette`, then
  `film_grain`.
- Starting the **same name** again replaces/restarts that effect in place
  (its position in the chain is kept; it is not added twice). For example,
  `fx: vignette | strength=0.9` on a later node updates the existing vignette.
- Only one `fx:` directive is kept per node; if a node has two `fx:` lines, the
  **last one wins**. Layer effects by putting them on separate consecutive
  nodes.

### Copy-paste: turn everything off

```gality
@start fx_off

[fx_off]
fx: none
旁白: fx: none 與 fx: clear 完全相同。
-> fx_off
```

`fx: clear` and `fx: none` are equivalent (case-insensitive). They stop every
active effect and empty the chain. Use them **without parameters** — writing
`fx: clear | strength=0.5` is not a clear; the compiler treats `clear` as an
effect name, `validate_script.py` warns that it is unknown, and the runtime
ignores it. Without a `clear` / `none`, effects are not removed automatically.

### Persistence across nodes and saves

- Across nodes: the FX chain persists; a node with no `fx:` leaves the chain
  unchanged.
- Across saves: the active chain (names and parameters, in order) is written to
  save slots under the JSON key `"fx"` and restored when the slot is loaded.
  Older saves without an `"fx"` field load with an empty chain.
- Rollback: Time Machine snapshots include FX state, so rolling back restores
  the chain that was active at that story point.
- Starting a new game, returning to the title, and the end-of-story return to
  title clear the chain.

Details are in
[Persistence: Save / Load / Rollback](#12-persistence-save--load--rollback).

### `reduceMotion` behavior

Set `accessibility.reduceMotion` to `true` in `assets/config/settings.json`
(or **Settings → Graphics → Reduce Motion**). The built-in effects respond as
follows:

| Effect | With `reduceMotion` enabled |
|---|---|
| `vignette` | Static anyway (no animation) |
| `film_grain` | Animation time is frozen — the grain is still visible, but it does not flicker |
| `crt` | Flicker is forced to `0` (even if `flicker` is set) and the animation time is frozen |
| `chromatic_aberration` | With `animate=true`, the pulse is frozen at the base `strength` |
| `color_tint` | Static anyway (no animation) |

Screen shake (`PostFX`, the `shake:` attribute) also honors `reduceMotion` and
`accessibility.screenShakeScale`; see [Accessibility](#11-accessibility).

---

## 2. Write Your First Custom Effect

This section is for engine developers who want a new effect that is not one of
the five built-ins. You need a working C++ build (see the README Quick Start)
and a macOS/Linux shell. The example below was copied from
`src/fx/VignetteFX.hpp`, renamed, and its shader changed; it was then built
with the exact commands shown here.

### Step 1 — Copy an existing module

```bash
cp src/fx/VignetteFX.hpp src/fx/MyEffectFX.hpp
```

Every module is a single header-only `.hpp` file under `src/fx/`. CMake
collects all `src/fx/*.hpp` files (except `FXBase.hpp`, `FXParams.hpp`,
`FXRegistry.hpp` and `FXChain.hpp`) into `generated/fx_modules.hpp`, so no
engine or source-list edit is needed.

### Step 2 — Rename it and change the shader

Edit `src/fx/MyEffectFX.hpp` so it contains:

```cpp
#pragma once
// ============================================================================
// my_effect — example custom FX module
//
// Parameters:
//   amount  float 0..1   edge darkening amount (default 0.5)
// ============================================================================

#include <SFML/Graphics.hpp>
#include <iostream>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class MyEffectFX : public FXBase {
public:
    const char* name() const override { return "my_effect"; }

    FXParams defaultParams() const override {
        return {{"amount", "0.5"}};
    }

    void start(const FXParams& params) override {
        const FXParams p = resolveParams(params);
        amount_ = fxClamp(parseFXFloat(p, "amount", 0.5f), 0.0f, 1.0f);
        active_ = true;
    }

    void update(float) override {}

    bool isActive() const override { return active_; }

    void apply(const sf::Texture& input, sf::RenderTarget& output,
               sf::Vector2u logicalSize) override {
        (void)logicalSize;
        if (!ensureShader()) {
            drawFrame(input, output, nullptr);
            return;
        }
        shader_.setUniform("u_amount", amount_);
        drawFrame(input, output, &shader_);
    }

    void stop() override { active_ = false; }

private:
    bool ensureShader() {
        if (shaderChecked_) return shaderLoaded_;
        shaderChecked_ = true;
        if (!sf::Shader::isAvailable()) return false;
        shaderLoaded_ = shader_.loadFromMemory(kShader, sf::Shader::Type::Fragment);
        if (!shaderLoaded_) {
            std::cerr << "[MyEffectFX] Warning: shader failed to compile; using pass-through."
                      << std::endl;
        }
        return shaderLoaded_;
    }

    static constexpr const char* kShader = R"GLSL(#version 120
uniform sampler2D texture;
uniform float u_amount;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 color = texture2D(texture, uv);
    vec2 centered = uv - vec2(0.5);
    float dist = length(centered) * 1.41421356;
    float edge = smoothstep(0.45, 1.0, dist);
    color.rgb = mix(color.rgb, vec3(0.0), edge * u_amount);
    gl_FragColor = color;
}
)GLSL";

    sf::Shader shader_;
    bool shaderChecked_ = false;
    bool shaderLoaded_ = false;
    bool active_ = false;
    float amount_ = 0.5f;
};

REGISTER_FX(MyEffectFX, "my_effect");
```

What changed compared with `VignetteFX.hpp`:

- Class/file renamed to `MyEffectFX` / `MyEffectFX.hpp`.
- `name()` and the second argument of `REGISTER_FX` are both `"my_effect"`.
- The parameter set is now a single `amount` (0–1, default `0.5`).
- The shader darkens pixels toward black near the edges using `u_amount`.

The registry name in `name()` and in `REGISTER_FX(..., "my_effect")` must match
the name you write in the script's `fx:` attribute (case-sensitive).

### Step 3 — Rebuild with CMake

Re-run CMake configure (this regenerates `generated/fx_modules.hpp`) and build:

```bash
cmake -B build-dev -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGALITY_DEV_BUILD=ON
cmake --build build-dev --config RelWithDebInfo --parallel
```

`./build_dev.sh` wraps the same configure/build step (plus script compilation,
validation, asset packing and `dist-dev/` packaging); see `./build_dev.sh --help`.

### Step 4 — Test with a small `.gality` file

Create `assets/scripts/my_fx_demo.gality`:

```gality
@start demo

[demo]
fx: my_effect | amount=0.8
旁白: 自訂特效正在運作。
-> demo
```

Compile and validate it from the repository root:

```bash
python3 devtools/scripts/gality_compiler.py \
    assets/scripts/my_fx_demo.gality assets/scripts/demo_long.json
python3 devtools/scripts/validate_script.py assets/scripts/demo_long.json
```

`validate_script.py` scans `src/fx/*.hpp` for `REGISTER_FX` names and should
print `[OK] All FX directives reference registered modules`.

### Step 5 — Package and run

Package the dev build and launch it:

```bash
./build_dev.sh --gality assets/scripts/my_fx_demo.gality
cd dist-dev && ./gality
```

`build_dev.sh` compiles the selected `.gality` file to
`assets/scripts/demo_long.json`, validates it, packs `data.pak`, builds the
engine into `build-dev/`, and assembles `dist-dev/`. The run command is also
printed at the end of the build.

---

## 3. Troubleshooting

| Symptom | Likely cause and fix |
|---|---|
| **Effect does not appear in game** | You added the `.hpp` but did not re-run CMake configure, so `generated/fx_modules.hpp` does not include it. Run `cmake -B build-dev -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGALITY_DEV_BUILD=ON` (or `./build_dev.sh`) and rebuild. Also check that the script name, `name()`, and `REGISTER_FX(ClassName, "name")` all match exactly (names are case-sensitive). |
| **`validate_script.py` prints an unknown FX warning** | Output looks like `[WARN] 1 unknown FX name(s):` followed by `- <node>: fx = <name>`. The name was not found by scanning `src/fx/*.hpp` for `REGISTER_FX(Class, "name")` — check spelling, capitalization, that the module is under `src/fx/`, and that it calls `REGISTER_FX`. The compiler cannot see C++ registrations; this is only a warning. |
| **Runtime warning for an unknown effect** | The engine prints `[FXChain] Warning: unknown FX '<name>' (ignored)` (once per unknown name) and skips it without crashing. Fix the name or rebuild so the module is registered; `fx: clear` / `fx: none` are handled separately and are not unknown effects. |
| **Shader failed; frame looks unchanged (pass-through)** | The engine prints `[<Class>] Warning: shader failed to compile; using pass-through.` once and draws the frame unchanged. Check GLSL 1.20 syntax (see the next row). If OpenGL shaders are unavailable (`sf::Shader::isAvailable()` is false), the module silently passes the frame through. |
| **Graphics error: wrong GLSL version** | SFML 3 in this repository uses GLSL 1.20 shaders: start with `#version 120`, use `texture2D(...)`, `gl_TexCoord[0].xy`, `gl_FragColor`, and keep `uniform sampler2D texture;`. GLSL 3.30 syntax (`in`/`out`, `texture()`, `#version 330 core`) fails to compile and the module falls back to pass-through. |
| **Effect scales wrong or breaks when resizing the window** | Do not use the window size (`window.getSize()` or hard-coded window dimensions). `apply()` receives `logicalSize` (1920×1080 by default); compute pixel offsets and resolutions from `logicalSize.x` / `logicalSize.y`, as `ChromaticAberrationFX` does. |
| **Duplicate name error at startup** | `[FXRegistry] Error: duplicate FX name '<name>' rejected (existing registration kept)`. Two headers registered the same name; the first registration wins. Rename one, or remove the duplicate. An empty name logs `[FXRegistry] Error: refusing to register FX with empty name`. |
| **Script fails to compile on `fx:`** | The compiler reports `[GalityCompiler] Error: ...` and exits with code 1. Common messages: `Invalid FX name '<name>'`, `Invalid FX parameter '<item>' (expected key=value)`, `Invalid FX parameter key '<key>'`, `Empty value for FX parameter '<key>'`, `Empty FX parameter`. See [DSL Syntax (Reference)](#9-dsl-syntax-reference) for the exact rules and examples. |
| **`fx: clear` did not clear anything** | Make sure `clear` or `none` is the entire value. `fx: clear \| strength=0.5` gives a name of `clear` with parameters, which is treated as an unknown effect. Use `fx: clear` or `fx: none` alone. |
| **Two effects on one node only shows the second** | The compiler keeps one `fx:` per node (the last one wins). Put the effects on consecutive nodes so the chain layers them. |

---

## 4. Limits and Honest Notes

- **One `fx:` per node.** If a node contains more than one `fx:` line, the
  last one wins. Use consecutive nodes to layer effects.
- **No per-effect stop in the DSL.** `fx: clear` and `fx: none` stop all
  effects. There is no `fx: stop <name>` syntax; C++ code can call
  `FXChain::stop(name)`.
- **Each active effect costs one full-frame pass.** The chain uses two
  reusable 1920×1080 `RenderTexture`s (ping-pong) allocated once for the
  logical size, with no per-frame allocation, but every active effect still
  renders a full frame. Prefer small chains (1–3 effects).
- **Effects apply to the dialogue box too.** The render order is: scene
  (background, characters/CG, dialogue box, choices, weather) → transition →
  `PostFX` → FX chain → title/save-load/backlog/settings/gallery/notification
  and dev overlays. So `fx:` affects the scene, characters, weather, the
  transition frame, the dialogue box and choice buttons. The title menu,
  save/load UI, backlog, settings, gallery, notifications and debug UI are
  drawn after the FX pass and are not affected.
- **`PostFX` is unchanged.** Blur, brightness/gamma and screen shake keep
  their existing behavior; FX runs after `PostFX`. Existing scripts without
  `fx:` behave as before.
- **Shaders reload only on restart.** Built-in module shaders are embedded in
  the C++ header, loaded lazily on first `apply()`, and cached. The dev
  `HotReloader` reloads the script JSON and the `PostFX` shader file, not FX
  modules. Changing an FX header or its shader requires a rebuild and restart.
- **CI covers macOS only for the C++ engine.** `.github/workflows/ci.yml`
  builds `Gality.app` and runs the C++ regression tests (including
  `fx_registry`) on macOS. The Ubuntu job runs the Python compiler, validator
  and Python unit tests only — there is no Linux C++ build or runtime test in
  CI.
- **Unknown effects and invalid parameters never crash.** Unknown names log a
  warning and are skipped; unknown parameter keys are ignored by modules, and
  invalid parameter values fall back to defaults (then clamp). Parameter keys
  are not validated against a schema at compile time because the compiler
  cannot see C++ modules.
- **Not implemented yet — data-driven FX.** A no-C++ layer (presets, external
  shader files and parameter tweening) is planned but **not implemented**.
  Today, custom effects require a C++ header under `src/fx/` and a rebuild.

---

## 5. Architecture (Reference)

```
src/fx/*.hpp
    │  CMake configure step (cmake/generate_fx_modules.cmake)
    ▼
<build-dir>/generated/fx_modules.hpp   (generated include list)
    │  #include'd by main.cpp when present
    ▼
REGISTER_FX → FXRegistry singleton (Meyers singleton, name → factory)
    │
    ▼
FXChain (ordered active effects, two reusable 1920x1080 RenderTextures)
    │  ping-pong passes in logical coordinates
    ▼
logicalFrame → letterbox view → window
```

### `FXBase`

Abstract interface (see `src/fx/FXBase.hpp`):

| Member | Purpose |
|---|---|
| `name()` | Registry-facing effect name |
| `defaultParams()` | Default parameter map (may be empty) |
| `start(params)` | Parse parameters and activate |
| `update(dt)` | Advance animation state |
| `isActive()` | Whether the chain should apply/keep this effect |
| `apply(input, output, logicalSize)` | Render one full-frame pass |
| `stop()` | Deactivate/reset |
| `resolveParams(overrides)` | Merge defaults with script overrides |
| `motionReduced()` | Reads `ConfigManager::config.accessibility.reduceMotion` |
| `effectiveShakeScale()` | Accessibility shake scale (0 when motion reduced) |
| `drawFrame(input, output, shader)` | Draw a full-frame textured sprite |

### `FXRegistry`

Singleton declared in `src/fx/FXRegistry.hpp`.

- `instance()` — Meyers singleton, safe against static-initialization order.
- `registerFactory(name, factory)` — returns `false` and logs a clear error
  when the name is empty, the factory is null, or the name is already
  registered; the existing registration wins.
- `create(name)` — returns a new instance or `nullptr` for unknown names.
- `listNames()` — sorted list of registered names.
- `has(name)` — membership check.

`REGISTER_FX(ClassName, "name")` creates an inline variable in a unique
namespace, so a header-only module included from several translation units
still registers exactly once. Because header-only modules are not independent
translation units, the build explicitly includes every module through the
generated `fx_modules.hpp`; otherwise the linker could drop the registration.

### `FXChain`

Declared in `src/fx/FXChain.hpp`.

- Effects are stored in insertion order.
- Starting a name that is already active restarts it in place (order preserved).
- `apply()` ping-pongs between two reusable logical-size `RenderTexture`s; no
  `RenderTexture` is allocated per frame. The chain clears each destination
  before calling the module; modules draw a full-frame pass.
- `activeStates()` / `restore(states)` serialize and rebuild the active chain
  for save/load and rollback.
- Unknown names log one warning (tracked per chain instance) and are skipped;
  they never crash.
- `stop(name)` removes one effect; `clear()` stops and removes all effects.

---

## 6. Writing an FX Module (Reference)

### Rules

- One `.hpp` file under `src/fx/` per module. (`FXBase.hpp`, `FXParams.hpp`,
  `FXRegistry.hpp` and `FXChain.hpp` are excluded from the auto-generated
  include list; every other `.hpp` under `src/fx/` is treated as a module.)
- Include only the public `FXBase` API, SFML and standard headers.
- **Never use the window size.** `apply()` receives `logicalSize`
  (1920×1080 by default); all coordinates and pixel offsets use logical pixels.
- Shaders must be GLSL 1.20 compatible (SFML 3 in this repo uses
  `#version 120`, `texture2D`, `gl_TexCoord[0].xy`, `gl_FragColor`). See
  `assets/shaders/` and `src/render/PostFX.hpp`.
- Embed shader source in the header **or** load it through `AssetPack` the same
  way `PostFX` does. Embedded shaders work in packaged builds with no extra
  asset entries.
- Keep the shader load lazy (on first `apply` or `start`) and fall back to
  pass-through if the shader fails to compile or shaders are unavailable. Do
  not crash.
- `apply()` draws a full-frame pass into `output`. The chain clears the target
  before calling; modules do not need to clear, though clearing is harmless.
- Implement `stop()` so `isActive()` becomes `false`.

### Shader example

From the verified `MyEffectFX` module above:

```cpp
void apply(const sf::Texture& input, sf::RenderTarget& output,
           sf::Vector2u logicalSize) override {
    (void)logicalSize;
    if (!ensureShader()) {
        drawFrame(input, output, nullptr);
        return;
    }
    shader_.setUniform("u_amount", amount_);
    drawFrame(input, output, &shader_);
}
```

Pass `logicalSize` to the shader whenever you need pixel coordinates (as
`ChromaticAberrationFX` and `FilmGrainFX` do); that is how effects stay
resolution-independent and never use the window size.

---

## 7. Parameters (Reference)

`FXParams` is `std::map<std::string, std::string>` (`src/fx/FXParams.hpp`).
Script parameters arrive as strings and are parsed with helpers:

| Helper | Purpose |
|---|---|
| `parseFXFloat(params, key, fallback)` | Float with fallback |
| `parseFXInt(params, key, fallback)` | Integer with fallback |
| `parseFXBool(params, key, fallback)` | `true/1/yes/on`, `false/0/no/off` |
| `parseFXColorHex(params, key, fallback)` | `#RRGGBB` or `RRGGBB` → `0xRRGGBB` |
| `parseFXParams("k=v, k2=v2")` | Parse a parameter string |
| `formatFXParams(params)` | Format sorted parameters |
| `fxClamp(value, lo, hi)` | Clamp a float |

In `start()`, call `resolveParams(params)` so omitted keys use
`defaultParams()`. Invalid values fall back to the default (or the fallback
passed to the parser). Unknown keys are ignored.

---

## 8. Lifecycle (Reference)

```
script node with fx: name | params
    │
    ▼
FXChain::start(name, params)  →  FXRegistry::create(name) → instance->start(params)
    │
    ▼ each frame
FXChain::update(dt)           →  instance->update(dt)
    │
    ▼ each frame (render)
FXChain::apply(input, output, logicalSize)
    → buffer A: instance->apply(input, A)
    → buffer B: instance->apply(A, B)
    → copy final buffer into logicalFrame
    │
    ▼
fx: clear / fx: none          →  instance->stop() for every effect, chain emptied
```

`fx: clear` and `fx: none` are equivalent. Stopping all effects removes them
from the chain and from saved state.

---

## 9. DSL Syntax (Reference)

Node attribute in `.gality`:

```gality
fx: <name>
fx: <name> | key=value, key2=value2
fx: clear
fx: none
```

Rules (verified against `devtools/scripts/gality_compiler.py`):

- `<name>` starts with an ASCII letter, then letters, digits, `_` or `-`:
  regex `^[A-Za-z][A-Za-z0-9_-]*$`. Names are case-sensitive at runtime and
  registry names are lowercase; `fx: Vignette` compiles but `validate_script.py`
  warns it is unknown and the engine ignores it.
- Parameters are comma-separated `key=value` pairs after `|`.
- Parameter keys are identifiers (`[A-Za-z_][A-Za-z0-9_]*`); values are
  non-empty strings (numbers, booleans, colors, mode names). Whitespace around
  names, keys and values is trimmed, and surrounding double quotes on a value
  are stripped. The compiler normalizes the stored value to
  `name | key=value, key2=value2`.
- `clear` and `none` are equivalent and case-insensitive (`NONE` works);
  the compiler stores them as `clear`. They must be the entire value — they
  cannot take parameters.
- An empty `fx:` value (or `fx:` followed only by spaces) is ignored by the
  compiler/runtime (no change to the chain).
- `fx:` is the standard spelling; `fx = ...` is also accepted because the
  compiler's attribute parser accepts `:` or `=` for node attributes.
- Only one `fx:` is kept per node; if repeated in the same node, the last one
  wins. The compiler accepts attributes in any order within a node (including
  after the dialogue line), but this reference recommends putting attributes
  before dialogue.
- `fx:` is independent of `trans:` / `duration:`. Both take effect when the
  node is entered; the transition animates the background change while the FX
  pass applies to the rendered frame (including transition frames).
- The compiler validates the **syntax** of `fx:` and rejects malformed values
  with exit code 1. It cannot see C++ registrations, so it does not check
  whether `<name>` is registered and does not schema-check parameter keys.
  `validate_script.py` scans `src/fx/*.hpp` for `REGISTER_FX` names and warns
  about unknown names; the engine logs a runtime warning and ignores the
  unknown effect.

### Invalid example and actual compiler output

```gality
[node_bad]
fx: vignette | strength
旁白: 缺少 =value。
-> node_bad
```

```text
$ python3 devtools/scripts/gality_compiler.py bad.gality /tmp/out.json
[GalityCompiler] Error: Invalid FX parameter 'strength' (expected key=value)
$ echo $?
1
```

Other real error messages:

| Input after `fx:` | Compiler output |
|---|---|
| `9bad` | `[GalityCompiler] Error: Invalid FX name '9bad'` |
| `bad name` | `[GalityCompiler] Error: Invalid FX name 'bad name'` |
| `-crt` | `[GalityCompiler] Error: Invalid FX name '-crt'` |
| `vignette \| 9key=0.5` | `[GalityCompiler] Error: Invalid FX parameter key '9key'` |
| `vignette \| strength=` | `[GalityCompiler] Error: Empty value for FX parameter 'strength'` |
| `vignette \| strength=0.5,` | `[GalityCompiler] Error: Empty FX parameter` |

Unknown-name warning from `validate_script.py`:

```text
[WARN] 1 unknown FX name(s):
  - n: fx = my_effect
```

`fx: clear | strength=0.5` compiles (as name `clear` with a parameter), then
`validate_script.py` warns `unknown FX name(s)` for `clear`, and the engine
ignores it. Use plain `fx: clear` or `fx: none`.

See [Script Language](script_language.md#fx--fx-registry-effects) for the node
attribute reference.

---

## 10. Built-in Module Reference

| File | Registry name | Parameters (defaults) | Notes |
|---|---|---|---|
| `src/fx/VignetteFX.hpp` | `vignette` | `strength=0.55` (0–1), `radius=0.45` (0–1), `softness=0.55` (0.01–1) | Darkens edges |
| `src/fx/FilmGrainFX.hpp` | `film_grain` | `intensity=0.12` (0–1), `speed=10` (0–120), `grain=2` (1–64) | Animated noise; frozen under `reduceMotion` |
| `src/fx/CRTFX.hpp` | `crt` | `curvature=0.08` (0–0.5), `scanlines=0.25` (0–1), `lines=270` (1–1000), `flicker=0` (0–0.5) | Scanlines + curvature; flicker disabled under `reduceMotion` |
| `src/fx/ChromaticAberrationFX.hpp` | `chromatic_aberration` | `strength=2` (0–64), `angle=0` (degrees), `animate=false` (bool), `speed=2` (0–60) | RGB split; pulse frozen under `reduceMotion` |
| `src/fx/ColorTintFX.hpp` | `color_tint` | `mode=sepia`, `color=#ffb347`, `strength=0.6` (0–1) | `mode=sepia` or `mode=tint` |

The pixel-valued parameters (`chromatic_aberration`'s `strength` and
`film_grain`'s `grain`) are in logical pixels and never depend on the window
size. All five modules embed GLSL 1.20 shaders and fall back to pass-through if
the shader fails to compile or shaders are unavailable.

---

## 11. Accessibility

Effects that animate or flash must honor
`ConfigManager::config.accessibility.reduceMotion` and
`ConfigManager::config.accessibility.screenShakeScale`:

- `FXBase::motionReduced()` reflects `reduceMotion`.
- `FXBase::effectiveShakeScale()` returns `0` when `reduceMotion` is enabled,
  otherwise `screenShakeScale`. This helper is available to custom modules; the
  five built-in modules do not use it (they only honor `reduceMotion`).
- The built-in motion effects freeze their animation time when `reduceMotion`
  is enabled and disable flicker/pulsing:
  - `film_grain` — grain animation frozen (grain remains visible)
  - `crt` — `flicker` forced to `0`; animation time frozen
  - `chromatic_aberration` — with `animate=true`, pulse frozen at base
    `strength` (animation time not advanced)
- Screen shake (`PostFX`) already applies the same accessibility settings:
  `reduceMotion` disables it completely, otherwise `screenShakeScale` scales
  the intensity.
- Both settings live in `assets/config/settings.json` under `accessibility`
  and are exposed in **Settings → Graphics**.

When writing a module, check `motionReduced()` in `update()` and/or `apply()`
before advancing time or flashing brightness.

---

## 12. Persistence: Save / Load / Rollback

Effects are **not** considered transient: the active FX chain is persisted.

- `SaveSnapshot::fxStates` stores `{name, params}` entries in chain order.
- `SaveManager` writes them under the JSON key `"fx"` as an array of
  `{ "name": ..., "params": { ... } }` objects.
- Loading restores the chain via `FXChain::restore()`. Unknown or no-longer
  compiled effects are skipped safely with a warning.
- Old saves without an `"fx"` field load normally with an empty chain.
- Rollback snapshots include `fxStates`; rolling back restores the FX chain at
  that point in the story.
- Starting a new game, returning to the title, or ending to the title clears
  the FX chain.
- Autosaves include the current FX chain.

---

## Related Documents

- [Script Language](script_language.md)
- [Architecture](architecture.md)
- [Roadmap](roadmap.md)
- [CHANGELOG](../CHANGELOG.md)
