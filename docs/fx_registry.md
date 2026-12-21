# FX Registry

**Extensible, auto-registering post-processing effects for Gality Engine.**

The FX Registry replaces hard-coded one-off screen effects with a plugin model:
drop a header-only `.hpp` module under `src/fx/`, register it with
`REGISTER_FX`, and use it from a `.gality` script with `fx:`. No engine file
needs to be edited.

---

## Table of Contents

1. [Quick Start](#1-quick-start)
2. [Architecture](#2-architecture)
3. [Writing an FX Module](#3-writing-an-fx-module)
4. [Parameters](#4-parameters)
5. [Lifecycle](#5-lifecycle)
6. [DSL Syntax](#6-dsl-syntax)
7. [Built-in Example Modules](#7-built-in-example-modules)
8. [Accessibility](#8-accessibility)
9. [Persistence: Save / Load / Rollback](#9-persistence-save--load--rollback)
10. [Limits and Behaviour](#10-limits-and-behaviour)

---

## 1. Quick Start

1. Create `src/fx/MyEffect.hpp`.
2. Derive from `FXBase`, implement its virtual methods, and register it:

```cpp
#pragma once
#include <SFML/Graphics.hpp>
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
        // Draw a full-frame pass. `logicalSize` is always 1920x1080 by default,
        // never the OS window size.
        (void)logicalSize;
        drawFrame(input, output, nullptr); // replace with a shader pass
    }

    void stop() override { active_ = false; }

private:
    bool active_ = false;
    float amount_ = 0.5f;
};

REGISTER_FX(MyEffectFX, "my_effect");
```

3. Use it in a script:

```gality
[node_scene]
fx: my_effect | amount=0.8
旁白: 畫面套用了自訂特效。
-> next

[node_normal]
fx: clear
旁白: 關閉所有特效。
-> next
```

Rebuild with CMake. The build globs `src/fx/*.hpp`, generates
`fx_modules.hpp`, and compiles the module into the engine automatically.

---

## 2. Architecture

```
src/fx/*.hpp
    │  CMake configure step (cmake/generate_fx_modules.cmake)
    ▼
build/generated/fx_modules.hpp   (generated include list)
    │  #include'd by main.cpp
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
| `defaultParams()` | Default parameter map |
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
  when the name is empty or already registered; existing registration wins.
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
  `RenderTexture` is allocated per frame.
- `activeStates()` / `restore(states)` serialize and rebuild the active chain
  for save/load and rollback.
- Unknown names log one warning and are skipped; they never crash.

---

## 3. Writing an FX Module

### Rules

- One `.hpp` file under `src/fx/` per module.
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

```cpp
void apply(const sf::Texture& input, sf::RenderTarget& output,
           sf::Vector2u logicalSize) override {
    if (!ensureShader()) { drawFrame(input, output, nullptr); return; }
    shader_.setUniform("u_amount", amount_);
    shader_.setUniform("u_resolution", sf::Glsl::Vec2(
        static_cast<float>(logicalSize.x),
        static_cast<float>(logicalSize.y)));
    drawFrame(input, output, &shader_);
}
```

---

## 4. Parameters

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

## 5. Lifecycle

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

## 6. DSL Syntax

Node attribute in `.gality`:

```gality
fx: <name>
fx: <name> | key=value, key2=value2
fx: clear
fx: none
```

Rules:

- `<name>` starts with an ASCII letter, then letters, digits, `_` or `-`.
- Parameters are comma-separated `key=value` pairs after `|`.
- Parameter keys are identifiers (`[A-Za-z_][A-Za-z0-9_]*`); values are
  non-empty strings (numbers, booleans, colors, mode names).
- The compiler validates the syntax and rejects malformed directives with a
  non-zero exit code.
- The compiler cannot see C++ registrations. `validate_script.py` scans
  `src/fx/*.hpp` for `REGISTER_FX` names and warns about unknown ones; the
  engine also logs a runtime warning and ignores the unknown effect.

Effects are **persistent**: an effect stays active across nodes until another
`fx:` adds/replaces an effect or `fx: clear` / `fx: none` removes everything.
To layer effects, add them over consecutive nodes:

```gality
[node_1]
fx: vignette | strength=0.5
旁白: 先套用暗角。
-> node_2

[node_2]
fx: film_grain | intensity=0.15
旁白: 再加一層底片顆粒（暗角仍在）。
-> node_3
```

See [Script Language](script_language.md#fx--fx-registry-effects) for the DSL
reference.

---

## 7. Built-in Example Modules

| File | Registry name | Parameters (defaults) | Notes |
|---|---|---|---|
| `VignetteFX.hpp` | `vignette` | `strength=0.55`, `radius=0.45`, `softness=0.55` | Darkens edges |
| `FilmGrainFX.hpp` | `film_grain` | `intensity=0.12`, `speed=10`, `grain=2` | Animated noise; frozen under `reduceMotion` |
| `CRTFX.hpp` | `crt` | `curvature=0.08`, `scanlines=0.25`, `lines=270`, `flicker=0` | Scanlines + curvature; flicker disabled under `reduceMotion` |
| `ChromaticAberrationFX.hpp` | `chromatic_aberration` | `strength=2`, `angle=0`, `animate=false`, `speed=2` | RGB split; pulse frozen under `reduceMotion` |
| `ColorTintFX.hpp` | `color_tint` | `mode=sepia`, `color=#ffb347`, `strength=0.6` | `mode=sepia` or `mode=tint` |

`strength`/`grain` values are in logical pixels and never depend on the
window size.

---

## 8. Accessibility

Effects that animate or flash must honor
`ConfigManager::config.accessibility.reduceMotion` and
`ConfigManager::config.accessibility.screenShakeScale`:

- `FXBase::motionReduced()` reflects `reduceMotion`.
- `FXBase::effectiveShakeScale()` returns `0` when `reduceMotion` is enabled,
  otherwise `screenShakeScale`.
- Built-in motion effects freeze their animation time when `reduceMotion` is
  enabled and disable flicker/pulsing.
- Screen shake (PostFX) already applies the same accessibility settings.

When writing a module, check `motionReduced()` in `update()` and/or `apply()`
before advancing time or flashing brightness.

---

## 9. Persistence: Save / Load / Rollback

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

---

## 10. Limits and Behaviour

- Effects run **after** `PostFX` (blur, brightness/gamma, shake) and **before**
  UI overlays, so vignettes/grain apply to the scene while the title menu,
  settings, save/load and debug UI remain readable.
- Existing `PostFX` behavior is unchanged to keep existing scripts identical.
- Shaders are compiled lazily and cached per instance; changing a shader
  requires a rebuild/restart (HotReloader still reloads `PostFX` only).
- Each active effect costs one full-frame pass. Prefer a small chain (1–3
  effects); the ping-pong buffers are full 1920×1080 textures.
- `fx:` carries one directive per node; use consecutive nodes to add effects.
- There is no per-effect "stop by name" DSL directive — use `fx: clear` /
  `fx: none`, or the `FXChain::stop(name)` API from C++.
- If shaders are unavailable (or a module's shader fails to compile), the
  module logs once and passes the frame through unchanged.
- Parameter keys are not schema-validated at compile time (the compiler does
  not know each module's parameters). Each module clamps/falls back on invalid
  values.

---

## Related Documents

- [Script Language](script_language.md)
- [Architecture](architecture.md)
- [Roadmap](roadmap.md)
- [CHANGELOG](../CHANGELOG.md)
