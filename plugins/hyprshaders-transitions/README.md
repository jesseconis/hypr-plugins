# Hyprshaders Transitions Plugin (Hyprland 0.57.2)

Native C++23 Hyprland plugin providing **20 GPU-accelerated GLSL ES 3.00 effects** across workspace switches, special workspaces, common window management actions, and notification/overlay surfaces:

1. **Workspace switch transitions** (`effect`):
   - `chromatic-portal` — Expanding/contracting refractive RGB chromatic shockwave ring with violet-cyan caustic rim
   - `zoom-through` — Staggered camera zoom + separable 13-tap Gaussian blur + crossfade
   - `zoom-out` — Outgoing workspace shrinks cleanly away to reveal the incoming workspace
   - `bend` — 3D perspective cube-face hinge fold with directional shading and luminous crease sheen
2. **Special workspace reveal & hide** (`special_effect`, e.g. `SUPER + U`):
   - `ember-dissolve` — Organic 4-octave FBM noise burn-in/burn-out with incandescent molten edge
   - `particle-scroll` — Sweeping micro-particle materialize & dissolve
   - `none` — Hyprland default
3. **Window launch / open** (`window_open_effect`):
   - `holo-materialize` — Cyan-violet holographic laser scanline sweep with translucent blueprint phase-in
   - `warp-bloom` — Refractive RGB chromatic shockwave ring blooming outward into focus
   - `ember-ignite` — Organic FBM molten violet-cyan edge materialize
   - `none` — Hyprland default
4. **Window kill / close** (`window_close_effect`, e.g. `SUPER + Q`):
   - `ember-vaporize` — Organic FBM plasma combustion dissolve with upward thermal lift and rising sparks
   - `singularity-collapse` — Swirling refractive RGB gravitational vortex implosion finishing in a pinpoint flare
   - `phase-shatter` — Fluid horizontal holographic light-filament de-rez with chromatic streak dispersion
   - `none` — Hyprland default
5. **Window focus switch** (`window_focus_effect`, e.g. `SUPER + Arrows`, `ALT + Tab`):
   - `pulse-halo` — Fast kinetic violet-cyan energy ring and crisp border flare blooming outward
   - `prism-sweep` — Diagonal holographic glass sheen synchronized with a perimeter specular glint
   - `none` — Disabled
6. **Window maximize / fullscreen toggle** (`window_fullscreen_effect`, e.g. `SUPER + F`):
   - `shockwave-expand` — Chromatic triple-ring surge expanding to lock fullscreen edges or contracting on restore
   - `prism-flash` — Twin plasma arcs racing symmetrically around the rounded perimeter before converging
   - `none` — Disabled
7. **Window tile / float toggle** (`window_float_effect`, e.g. `SUPER + SHIFT + F`):
   - `levitate-ripple` — Dual outward anti-gravity ripples on float; inward magnetic snap-in on re-tile
   - `phase-ring` — Three phase-offset harmonic RGB chromatic contour waves around the window border
   - `none` — Disabled
8. **Window send to workspace** (`window_move_ws_effect`, e.g. `SUPER + CTRL/SHIFT + 1..9`):
   - `portal-eject` — Localized elliptical chromatic aperture rift warping the departing window out
   - `none` — Disabled
9. **Notification / overlay Flame Wrap** (`window_effect` + `flame_target`):
   - `flame-wrap` — Dynamic perimeter fire crest, soft outer halo, and molten ember border. Defaults to **`flame_target = "layer"`** matching **`flame_layer_regex = "^quickshell-notifications$"`** with per-card alpha masking (zero distraction on regular windows and zero idle GPU work when no notification is visible).
   - `none` — Disabled

## Build, Showcase Studio & Sandbox Test

```sh
./scripts/build-plugin.sh           # Builds plugin + content-hashed .so for safe hot-reload
./scripts/build-showcase.sh --serve # Renders all 20 static WebM/filmstrip assets & launches the WebGL2 Studio
./scripts/test-plugin-nested.sh     # Automated load/effects/unload stress test inside nested Hyprland
./scripts/demo-transitions.sh       # Live workspace + special + flame-wrap showcase on current session
```

See [docs/showcase-pipeline.md](../../docs/showcase-pipeline.md) for how the single-source-of-truth `EffectRegistry.hpp`, headless EGL renderer, and WebGL2 showcase website work — including step-by-step instructions for adding new effects.

## LuaLS Autocomplete & Type Checking (`hyprland.lua`)

LuaLS type definitions live in [stubs/hyprshaders_transitions.meta.lua](stubs/hyprshaders_transitions.meta.lua) and merge directly into Hyprland's `HL.ConfigOpt` and `HL.ConfigValueTypes`. A ready-to-use typed preset module is also provided in [examples/HyprShaders.lua](../../examples/HyprShaders.lua).

Add `plugins/hyprshaders-transitions/stubs` to `~/.config/hypr/.luarc.json`:

```json
{
  "workspace": {
    "library": [
      "/usr/share/hypr/stubs",
      "/path/to/hypr-plugins/plugins/hyprshaders-transitions/stubs"
    ]
  }
}
```

## Load / Unload

Via `hyprpm` (recommended):

```sh
hyprpm add https://github.com/jesseconis/hypr-plugins
hyprpm enable hyprshaders-transitions
hyprpm reload
```

Or manually from a local build:

```sh
hyprctl plugin load "$(pwd)/plugins/hyprshaders-transitions/build/hyprshaders-transitions.so"
hyprctl hyprshaders-transitions
hyprctl plugin unload "$(pwd)/plugins/hyprshaders-transitions/build/hyprshaders-transitions.so"
```

## Configuration (`~/.config/hypr/hyprland.lua`)

```lua
hl.config({
    plugin = {
        hyprshaders_transitions = {
            enabled = true,

            -- Workspace switch transition
            effect = "chromatic-portal", -- zoom-through | zoom-out | bend | chromatic-portal
            scope = "full",              -- windows | workspace | full
            duration = 0.35,
            blur = 8.0,
            old_scale = 2.5,
            new_scale = 0.5,
            zoom_out_scale = 0.3,
            overlap = 0.2727,
            reverse_on_prev = true,
            live_new = false,

            -- Special workspace reveal & hide (SUPER + U)
            special_effect = "ember-dissolve", -- particle-scroll | ember-dissolve | none
            special_duration = 0.35,
            special_accent = "#a78bfa",

            -- Window management actions
            window_open_effect = "holo-materialize",        -- holo-materialize | warp-bloom | ember-ignite | none
            window_open_duration = 0.30,
            window_close_effect = "ember-vaporize",         -- ember-vaporize | singularity-collapse | phase-shatter | none
            window_close_duration = 0.30,
            window_focus_effect = "pulse-halo",             -- pulse-halo | prism-sweep | none
            window_focus_duration = 0.28,
            window_fullscreen_effect = "shockwave-expand",  -- shockwave-expand | prism-flash | none
            window_fullscreen_duration = 0.32,
            window_float_effect = "levitate-ripple",        -- levitate-ripple | phase-ring | none
            window_float_duration = 0.32,
            window_move_ws_effect = "portal-eject",         -- portal-eject | none
            window_move_ws_duration = 0.30,
            window_accent = "#a78bfa",
            window_accent_secondary = "#38bdf8",

            -- Notification / overlay Flame Wrap (defaults to quickshell-notifications)
            window_effect = "flame-wrap", -- flame-wrap | none
            flame_target = "layer",       -- layer | window | both | none
            flame_layer_regex = "^quickshell-notifications$",
            flame_color = "#a78bfa",
            flame_intensity = 0.45,
            flame_spread = 10.0,
            flame_height = 95.0,
            flame_scale = 0.50,
            flame_speed = 0.85,
            flame_radius = 10.0,
            flame_ember = 1.05,
            flame_sparks = 1.65,
        },
    },
})
```

## Live Switching Examples

```sh
# Workspace transitions:
hyprctl eval 'hl.config({ plugin = { hyprshaders_transitions = { effect = "chromatic-portal", scope = "full", duration = 0.35 } } })'
hyprctl eval 'hl.config({ plugin = { hyprshaders_transitions = { effect = "bend", scope = "full", duration = 0.55 } } })'

# Window management actions:
hyprctl eval 'hl.config({ plugin = { hyprshaders_transitions = { window_open_effect = "warp-bloom", window_close_effect = "singularity-collapse" } } })'
hyprctl eval 'hl.config({ plugin = { hyprshaders_transitions = { window_focus_effect = "prism-sweep", window_fullscreen_effect = "prism-flash", window_float_effect = "phase-ring" } } })'

# Special workspace reveal & hide:
hyprctl eval 'hl.config({ plugin = { hyprshaders_transitions = { special_effect = "ember-dissolve", special_duration = 0.35 } } })'
hyprctl eval 'hl.config({ plugin = { hyprshaders_transitions = { special_effect = "particle-scroll", special_duration = 0.50 } } })'
```
