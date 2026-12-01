# HyprShaders Transitions — Effect Registry & Showcase Studio Architecture

This repository uses a **single-source-of-truth Effect Registry** that drives the native Hyprland plugin, static asset generation, and the public/local WebGL2 Showcase & Usage Studio from the exact same GLSL ES 3.00 shaders:

```
plugins/hyprshaders-transitions/src/TransitionShaders.hpp   (Verbatim GLSL ES 3.00 shaders)
plugins/hyprshaders-transitions/src/TransitionTypes.hpp     (Enums, parsers, timeline math)
plugins/hyprshaders-transitions/src/EffectRegistry.hpp      (Single declarative catalog of all 20 effects)
                │
                ├──► Hyprland Plugin (.so)
                ├──► test_timeline (validates registry ↔ parser round-trips)
                └──► render_showcase (headless EGL/GLES3 + ffmpeg)
                       ├──► docs/showcase/assets/<category>/<id>.webm
                       ├──► docs/showcase/assets/<category>/<id>-strip.png
                       ├──► docs/showcase/assets/<category>/<id>-poster.png
                       └──► docs/showcase/manifest.json ──► docs/showcase/index.html
```

---

## Local Dev Preview vs. Public Showcase Site

`docs/showcase/` is a **100% static, zero-dependency site** (HTML + CSS + ES Modules + `manifest.json` + PNG/WebM assets).

### Local Development Workflow
```sh
# 1. Full build + render all static videos/filmstrips + start local preview server:
./scripts/build-showcase.sh --serve

# 2. Fast GLSL iteration loop (<1s): re-exports verbatim C++ shaders into manifest.json
#    without re-encoding WebM videos — just refresh the browser tab to test live in WebGL2!
./scripts/build-showcase.sh --manifest-only

# 3. Re-render static .webm + filmstrip for a single effect or category:
./scripts/build-showcase.sh --filter ember-vaporize
./scripts/build-showcase.sh --filter window-close

# 4. Refresh scene fixtures from your active `awww` wallpaper (or live `grim` desktop):
./scripts/capture-fixtures.sh
./scripts/capture-fixtures.sh --live-ws

# 5. Render a single stitched promo reel (native 1080x1920 portrait for TikTok / Reels / Shorts,
#    automatically including every effect in EffectRegistry.hpp with bottom-right HUD counters):
./scripts/build-promo.sh
./scripts/build-promo.sh --landscape        # Optional 1280x720 widescreen promo
./scripts/build-promo.sh --tier top-level   # Optional top-level-only cut
```

### Deploying to a Showcase Domain
Publish the `docs/showcase/` directory directly to **GitHub Pages**, **Cloudflare Pages**, **Netlify**, or any static host — no bundler, Node runtime, or server backend required. All asset URLs in `manifest.json` are relative so the site works cleanly at `/` or under a subpath.

---

## Extending the Plugin & Studio

### Case A — Adding a New Effect to an Existing Action Category (Zero JS Changes!)

When adding a new effect mode to an existing shader program (`transition_fx`, `special_fx`, `window_snapshot`, or `window_reactive`), the WebGL2 studio picks it up **automatically from `manifest.json`** with zero HTML/CSS/JS edits.

1. **Shader (`plugins/hyprshaders-transitions/src/TransitionShaders.hpp`)**:
   - Add a new `u_mode == N` branch inside the target `#version 300 es` fragment shader.
   - Keep it valid GLSL ES 3.00 (validated via `glslangValidator`; identical in Hyprland GLES3 and WebGL2).
2. **Enum, Parser, & Validator (`plugins/hyprshaders-transitions/src/TransitionTypes.hpp`, `TransitionManager.cpp`, `main.cpp`)**:
   - Add the enum value and update `parse*()` / `*Name()` in `TransitionTypes.hpp`.
   - Map the enum to `N` in `TransitionManager.cpp` (e.g. `openEffectToMode()`, `closeEffectToMode()`).
   - Allow the new effect name string in the `CStringValue` validator in `main.cpp`.
3. **Registry (`plugins/hyprshaders-transitions/src/EffectRegistry.hpp`)**:
   - Increment the `std::array` count and append one `SEffectMeta` entry:
   ```cpp
   {
       .id              = "nova-burst",
       .label           = "Nova Burst",
       .category        = eEffectCategory::WINDOW_CLOSE,
       .categorySlug    = "window-close",
       .categoryLabel   = "Window Kill / Close",
       .tier            = "top-level",
       .keybindHint     = "SUPER + Q",
       .configKey       = "window_close_effect",
       .durationKey     = "window_close_duration",
       .shaderProgram   = "window_snapshot",
       .shaderMode      = 7,
       .defaultDuration = 0.34f,
       .supportsReverse = false,
       .forwardLabel    = "Kill",
       .reverseLabel    = "Kill",
       .styleTag        = "futuristic",
       .description     = "Short one-line description displayed on the card and docs site.",
   },
   ```
4. **Lua Stubs & Assets**:
   - Add the literal union entry to `plugins/hyprshaders-transitions/stubs/hyprshaders_transitions.meta.lua` (and optionally a preset in `examples/HyprShaders.lua`).
   - Run `./scripts/build-showcase.sh --filter nova-burst`.
   - `test_timeline` automatically asserts parser ↔ registry parity, `render_showcase` renders the `.webm`/poster/filmstrip and updates `manifest.json`, and `docs/showcase/index.html` immediately renders the new card & live WebGL2 inspector.

---

### Case B — Adding a Brand-New Action Category or Shader Program

If you introduce an entirely new shader program (e.g. `window_drag`) or new action category:

1. **C++ Plugin & Registry**:
   - Add the GLSL ES 3.00 fragment shader to `TransitionShaders.hpp` and compile/draw it in `TransitionShader.{hpp,cpp}`.
   - Add the `eEffectCategory` enum value + entries to `EffectRegistry.hpp`.
2. **Headless EGL Renderer (`plugins/hyprshaders-transitions/tools/render_showcase.cpp`)**:
   - Export the new shader string inside `writeManifest()` under `"shaders"`.
   - Add a `case eEffectCategory::NEW_CATEGORY:` branch inside `renderEffectFrame()`.
3. **WebGL2 Studio (`docs/showcase/studio.js`)**:
   - Register a renderer function under `SHADER_RENDERERS[programName] = (engine, effect, state) => { ... }` (`HyprShaderEngine` automatically compiles every shader present in `manifest.json` into `engine.progs[programName]`).
   - *(Optional)* Add custom live uniform sliders in `EXTRA_UNIFORM_SCHEMAS[effectId]` if the new shader exposes extra parameters beyond duration & primary/secondary accents.
4. **Build & Verify**:
   ```sh
   ./scripts/build-showcase.sh
   ```

---

## Removing an Effect

1. Delete its `SEffectMeta` entry from `plugins/hyprshaders-transitions/src/EffectRegistry.hpp` (and decrement the array size).
2. Remove its enum/parser/validator/shader mode in `TransitionTypes.hpp`, `TransitionShaders.hpp`, `TransitionShader.{hpp,cpp}`, `TransitionManager.cpp`, `main.cpp`, and `plugins/hyprshaders-transitions/stubs/hyprshaders_transitions.meta.lua`.
3. Remove stale files under `docs/showcase/assets/<category>/<id>.*` and run `./scripts/build-showcase.sh --manifest-only` (or re-render affected categories if shader mode indices shifted).
