# hypr-plugins

A Hyprland plugin monorepo configured for installation via [`hyprpm`](https://wiki.hypr.land/Plugins/Using-Plugins/#hyprpm).

## Plugins

| Plugin | Directory | Description |
| --- | --- | --- |
| **hyprshaders-transitions** | [`plugins/hyprshaders-transitions`](plugins/hyprshaders-transitions/README.md) | 20 GPU-accelerated GLSL ES 3.00 effects for workspace transitions, special workspaces, window actions (open/close/focus/fullscreen/float/move), and notification Flame Wrap |

## Installation via `hyprpm`

```sh
hyprpm add https://github.com/jesseconis/hypr-plugins
hyprpm enable hyprshaders-transitions
hyprpm reload
```

To update later:

```sh
hyprpm update
```

## Repository Layout

```text
hyprpm.toml                         Multi-plugin hyprpm manifest
plugins/
  hyprshaders-transitions/          C++23 Hyprland plugin, tests, LuaLS stubs & showcase renderer
scripts/                            Build, nested-Hyprland test, demo, showcase & promo tooling
docs/                               Showcase pipeline docs & static WebGL2 showcase studio
examples/                           Typed Hyprland Lua configuration examples
```

### Adding Another Plugin

1. Place the plugin source under `plugins/<plugin-name>/` with its own `CMakeLists.txt` (or build system).
2. Add a `[<plugin-name>]` table to [`hyprpm.toml`](hyprpm.toml) pointing `output` to the built `.so` and `build` to the build commands.
3. Users can then run `hyprpm update && hyprpm enable <plugin-name>`.

## Development & Tooling (`hyprshaders-transitions`)

```sh
./scripts/build-plugin.sh             # Build plugin + content-hashed .so for safe hot-reload
./scripts/test-plugin-nested.sh       # Automated load/effects/unload stress test in nested Hyprland
./scripts/build-showcase.sh --serve   # Render static assets & launch the local WebGL2 Showcase Studio
./scripts/demo-transitions.sh         # Live workspace + special + flame-wrap demo
./scripts/demo-window-actions.sh      # Isolated nested-desktop demo of all window action effects
./scripts/build-promo.sh              # Render 60fps portrait/landscape promo reel
```

See [`plugins/hyprshaders-transitions/README.md`](plugins/hyprshaders-transitions/README.md) for full plugin configuration and [`docs/showcase-pipeline.md`](docs/showcase-pipeline.md) for the single-source-of-truth shader registry and WebGL2 studio architecture.
