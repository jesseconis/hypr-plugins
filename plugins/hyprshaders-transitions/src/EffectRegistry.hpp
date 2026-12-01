#pragma once

#include "TransitionTypes.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace HyprTransitions {

    enum class eEffectCategory : uint8_t {
        WORKSPACE = 0,
        SPECIAL,
        WINDOW_OPEN,
        WINDOW_CLOSE,
        WINDOW_FOCUS,
        WINDOW_FULLSCREEN,
        WINDOW_FLOAT,
        WINDOW_MOVE_WS,
        NOTIFICATION,
    };

    // Single source of truth for every effect exposed by hyprshaders-transitions.
    // Used by:
    //   1. Standalone tests (validates round-trip parsing against TransitionTypes.hpp)
    //   2. Headless EGL static asset renderer (plugin/tools/render_showcase.cpp)
    //   3. Interactive WebGL2 Showcase & Docs Studio (docs/showcase/manifest.json)
    //
    // To add or remove an effect, update TransitionTypes.hpp, TransitionShaders.hpp,
    // main.cpp, and this table, then run ./scripts/build-showcase.sh.
    struct SEffectMeta {
        std::string_view id;
        std::string_view label;
        eEffectCategory  category;
        std::string_view categorySlug;
        std::string_view categoryLabel;
        std::string_view tier;          // "top-level" | "sub-level" | "overlay"
        std::string_view keybindHint;   // e.g. "SUPER + Q"
        std::string_view configKey;     // e.g. "window_close_effect"
        std::string_view durationKey;   // e.g. "window_close_duration" (empty for continuous overlays)
        std::string_view shaderProgram; // "composite" | "transition_fx" | "special_fx" | "flame_wrap" | "window_snapshot" | "window_reactive"
        int              shaderMode;    // u_mode value in shader (or -1 for composite/flame)
        float            defaultDuration;
        bool             supportsReverse;
        std::string_view forwardLabel;
        std::string_view reverseLabel;
        std::string_view styleTag;      // "futuristic" | "geometric" | "scale" | "overlay"
        std::string_view description;
    };

    inline constexpr std::array<SEffectMeta, 20> EFFECT_REGISTRY = {{
        // ---------------------------------------------------------------------
        // 1. Workspace Switch Transitions (4)
        // ---------------------------------------------------------------------
        {
            .id              = "zoom-through",
            .label           = "Zoom Through",
            .category        = eEffectCategory::WORKSPACE,
            .categorySlug    = "workspace",
            .categoryLabel   = "Workspace Switch",
            .tier            = "top-level",
            .keybindHint     = "SUPER + 1..9 / Scroll",
            .configKey       = "effect",
            .durationKey     = "duration",
            .shaderProgram   = "composite",
            .shaderMode      = 0,
            .defaultDuration = 0.45f,
            .supportsReverse = true,
            .forwardLabel    = "Next WS",
            .reverseLabel    = "Prev WS",
            .styleTag        = "scale",
            .description     = "Staggered camera zoom with separable 13-tap Gaussian blur and smooth crossfade.",
        },
        {
            .id              = "zoom-out",
            .label           = "Zoom Out",
            .category        = eEffectCategory::WORKSPACE,
            .categorySlug    = "workspace",
            .categoryLabel   = "Workspace Switch",
            .tier            = "top-level",
            .keybindHint     = "SUPER + 1..9 / Scroll",
            .configKey       = "effect",
            .durationKey     = "duration",
            .shaderProgram   = "composite",
            .shaderMode      = 1,
            .defaultDuration = 0.40f,
            .supportsReverse = true,
            .forwardLabel    = "Next WS",
            .reverseLabel    = "Prev WS",
            .styleTag        = "scale",
            .description     = "Outgoing workspace shrinks cleanly away to reveal the incoming workspace underneath.",
        },
        {
            .id              = "bend",
            .label           = "Bend (3D Hinge)",
            .category        = eEffectCategory::WORKSPACE,
            .categorySlug    = "workspace",
            .categoryLabel   = "Workspace Switch",
            .tier            = "top-level",
            .keybindHint     = "SUPER + 1..9 / Scroll",
            .configKey       = "effect",
            .durationKey     = "duration",
            .shaderProgram   = "transition_fx",
            .shaderMode      = 0,
            .defaultDuration = 0.55f,
            .supportsReverse = true,
            .forwardLabel    = "Next WS",
            .reverseLabel    = "Prev WS",
            .styleTag        = "futuristic",
            .description     = "3D perspective cube-face hinge fold with directional shading and luminous crease sheen.",
        },
        {
            .id              = "chromatic-portal",
            .label           = "Chromatic Portal",
            .category        = eEffectCategory::WORKSPACE,
            .categorySlug    = "workspace",
            .categoryLabel   = "Workspace Switch",
            .tier            = "top-level",
            .keybindHint     = "SUPER + 1..9 / Scroll",
            .configKey       = "effect",
            .durationKey     = "duration",
            .shaderProgram   = "transition_fx",
            .shaderMode      = 1,
            .defaultDuration = 0.45f,
            .supportsReverse = true,
            .forwardLabel    = "Expand",
            .reverseLabel    = "Contract",
            .styleTag        = "futuristic",
            .description     = "Expanding/contracting refractive RGB chromatic shockwave ring with violet-cyan caustic rim.",
        },

        // ---------------------------------------------------------------------
        // 2. Special Workspace Reveal & Hide (2)
        // ---------------------------------------------------------------------
        {
            .id              = "particle-scroll",
            .label           = "Particle Scroll",
            .category        = eEffectCategory::SPECIAL,
            .categorySlug    = "special",
            .categoryLabel   = "Special Workspace",
            .tier            = "top-level",
            .keybindHint     = "SUPER + U",
            .configKey       = "special_effect",
            .durationKey     = "special_duration",
            .shaderProgram   = "special_fx",
            .shaderMode      = 0,
            .defaultDuration = 0.50f,
            .supportsReverse = true,
            .forwardLabel    = "Reveal",
            .reverseLabel    = "Hide",
            .styleTag        = "futuristic",
            .description     = "Sweeping micro-particle wave that materializes and dissolves the special workspace scratchpad.",
        },
        {
            .id              = "ember-dissolve",
            .label           = "Ember Dissolve",
            .category        = eEffectCategory::SPECIAL,
            .categorySlug    = "special",
            .categoryLabel   = "Special Workspace",
            .tier            = "top-level",
            .keybindHint     = "SUPER + U",
            .configKey       = "special_effect",
            .durationKey     = "special_duration",
            .shaderProgram   = "special_fx",
            .shaderMode      = 1,
            .defaultDuration = 0.42f,
            .supportsReverse = true,
            .forwardLabel    = "Reveal",
            .reverseLabel    = "Hide",
            .styleTag        = "futuristic",
            .description     = "Organic 4-octave FBM noise burn-in/burn-out with incandescent violet molten plasma edge.",
        },

        // ---------------------------------------------------------------------
        // 3. Window Launch / Open (3)
        // ---------------------------------------------------------------------
        {
            .id              = "holo-materialize",
            .label           = "Holo Materialize",
            .category        = eEffectCategory::WINDOW_OPEN,
            .categorySlug    = "window-open",
            .categoryLabel   = "Window Launch / Open",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Return / App Launch",
            .configKey       = "window_open_effect",
            .durationKey     = "window_open_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 0,
            .defaultDuration = 0.34f,
            .supportsReverse = false,
            .forwardLabel    = "Launch",
            .reverseLabel    = "Launch",
            .styleTag        = "futuristic",
            .description     = "Cyan-violet holographic laser scanline sweep with blueprint ghost preview and chromatic convergence.",
        },
        {
            .id              = "warp-bloom",
            .label           = "Warp Bloom",
            .category        = eEffectCategory::WINDOW_OPEN,
            .categorySlug    = "window-open",
            .categoryLabel   = "Window Launch / Open",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Return / App Launch",
            .configKey       = "window_open_effect",
            .durationKey     = "window_open_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 1,
            .defaultDuration = 0.34f,
            .supportsReverse = false,
            .forwardLabel    = "Launch",
            .reverseLabel    = "Launch",
            .styleTag        = "futuristic",
            .description     = "Refractive RGB chromatic shockwave ring blooming outward from center as the window snaps into focus.",
        },
        {
            .id              = "ember-ignite",
            .label           = "Ember Ignite",
            .category        = eEffectCategory::WINDOW_OPEN,
            .categorySlug    = "window-open",
            .categoryLabel   = "Window Launch / Open",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Return / App Launch",
            .configKey       = "window_open_effect",
            .durationKey     = "window_open_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 2,
            .defaultDuration = 0.34f,
            .supportsReverse = false,
            .forwardLabel    = "Launch",
            .reverseLabel    = "Launch",
            .styleTag        = "futuristic",
            .description     = "Organic FBM molten violet-cyan energy edge that rapidly knits the opening window into existence.",
        },

        // ---------------------------------------------------------------------
        // 4. Window Kill / Close (3)
        // ---------------------------------------------------------------------
        {
            .id              = "ember-vaporize",
            .label           = "Ember Vaporize",
            .category        = eEffectCategory::WINDOW_CLOSE,
            .categorySlug    = "window-close",
            .categoryLabel   = "Window Kill / Close",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Q",
            .configKey       = "window_close_effect",
            .durationKey     = "window_close_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 3,
            .defaultDuration = 0.36f,
            .supportsReverse = false,
            .forwardLabel    = "Kill",
            .reverseLabel    = "Kill",
            .styleTag        = "futuristic",
            .description     = "Organic FBM plasma combustion dissolve with upward thermal lift and rising luminous sparks.",
        },
        {
            .id              = "singularity-collapse",
            .label           = "Singularity Collapse",
            .category        = eEffectCategory::WINDOW_CLOSE,
            .categorySlug    = "window-close",
            .categoryLabel   = "Window Kill / Close",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Q",
            .configKey       = "window_close_effect",
            .durationKey     = "window_close_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 4,
            .defaultDuration = 0.36f,
            .supportsReverse = false,
            .forwardLabel    = "Kill",
            .reverseLabel    = "Kill",
            .styleTag        = "futuristic",
            .description     = "Swirling refractive RGB gravitational vortex implosion finishing in a pinpoint starburst flare.",
        },
        {
            .id              = "phase-shatter",
            .label           = "Phase Shatter",
            .category        = eEffectCategory::WINDOW_CLOSE,
            .categorySlug    = "window-close",
            .categoryLabel   = "Window Kill / Close",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Q",
            .configKey       = "window_close_effect",
            .durationKey     = "window_close_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 5,
            .defaultDuration = 0.34f,
            .supportsReverse = false,
            .forwardLabel    = "Kill",
            .reverseLabel    = "Kill",
            .styleTag        = "futuristic",
            .description     = "Fluid horizontal holographic light-filament de-rez with opposing chromatic streak dispersion.",
        },

        // ---------------------------------------------------------------------
        // 5. Window Focus Switch (2)
        // ---------------------------------------------------------------------
        {
            .id              = "pulse-halo",
            .label           = "Pulse Halo",
            .category        = eEffectCategory::WINDOW_FOCUS,
            .categorySlug    = "window-focus",
            .categoryLabel   = "Window Focus Switch",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Arrows / ALT + Tab",
            .configKey       = "window_focus_effect",
            .durationKey     = "window_focus_duration",
            .shaderProgram   = "window_reactive",
            .shaderMode      = 0,
            .defaultDuration = 0.30f,
            .supportsReverse = false,
            .forwardLabel    = "Focus",
            .reverseLabel    = "Focus",
            .styleTag        = "futuristic",
            .description     = "Fast kinetic violet-cyan energy ring and crisp border flare blooming outward on focus.",
        },
        {
            .id              = "prism-sweep",
            .label           = "Prism Sweep",
            .category        = eEffectCategory::WINDOW_FOCUS,
            .categorySlug    = "window-focus",
            .categoryLabel   = "Window Focus Switch",
            .tier            = "top-level",
            .keybindHint     = "SUPER + Arrows / ALT + Tab",
            .configKey       = "window_focus_effect",
            .durationKey     = "window_focus_duration",
            .shaderProgram   = "window_reactive",
            .shaderMode      = 1,
            .defaultDuration = 0.32f,
            .supportsReverse = false,
            .forwardLabel    = "Focus",
            .reverseLabel    = "Focus",
            .styleTag        = "futuristic",
            .description     = "Diagonal holographic glass sheen synchronized with a bright specular glint racing along the border.",
        },

        // ---------------------------------------------------------------------
        // 6. Window Maximize / Fullscreen Toggle (2)
        // ---------------------------------------------------------------------
        {
            .id              = "shockwave-expand",
            .label           = "Shockwave Expand",
            .category        = eEffectCategory::WINDOW_FULLSCREEN,
            .categorySlug    = "window-fullscreen",
            .categoryLabel   = "Maximize / Fullscreen",
            .tier            = "sub-level",
            .keybindHint     = "SUPER + F",
            .configKey       = "window_fullscreen_effect",
            .durationKey     = "window_fullscreen_duration",
            .shaderProgram   = "window_reactive",
            .shaderMode      = 2,
            .defaultDuration = 0.36f,
            .supportsReverse = true,
            .forwardLabel    = "Maximize",
            .reverseLabel    = "Restore",
            .styleTag        = "futuristic",
            .description     = "Chromatic triple-ring surge expanding to lock the fullscreen edges, or contracting on restore.",
        },
        {
            .id              = "prism-flash",
            .label           = "Prism Flash",
            .category        = eEffectCategory::WINDOW_FULLSCREEN,
            .categorySlug    = "window-fullscreen",
            .categoryLabel   = "Maximize / Fullscreen",
            .tier            = "sub-level",
            .keybindHint     = "SUPER + F",
            .configKey       = "window_fullscreen_effect",
            .durationKey     = "window_fullscreen_duration",
            .shaderProgram   = "window_reactive",
            .shaderMode      = 3,
            .defaultDuration = 0.36f,
            .supportsReverse = true,
            .forwardLabel    = "Maximize",
            .reverseLabel    = "Restore",
            .styleTag        = "futuristic",
            .description     = "Twin plasma arcs racing symmetrically around the rounded perimeter before converging in a border flash.",
        },

        // ---------------------------------------------------------------------
        // 7. Window Tile / Float Toggle (2)
        // ---------------------------------------------------------------------
        {
            .id              = "levitate-ripple",
            .label           = "Levitate Ripple",
            .category        = eEffectCategory::WINDOW_FLOAT,
            .categorySlug    = "window-float",
            .categoryLabel   = "Tile / Float Toggle",
            .tier            = "sub-level",
            .keybindHint     = "SUPER + SHIFT + F",
            .configKey       = "window_float_effect",
            .durationKey     = "window_float_duration",
            .shaderProgram   = "window_reactive",
            .shaderMode      = 4,
            .defaultDuration = 0.36f,
            .supportsReverse = true,
            .forwardLabel    = "Float",
            .reverseLabel    = "Re-Tile",
            .styleTag        = "futuristic",
            .description     = "Dual outward anti-gravity ripples and underglow on float; inward magnetic snap-in on re-tile.",
        },
        {
            .id              = "phase-ring",
            .label           = "Phase Ring",
            .category        = eEffectCategory::WINDOW_FLOAT,
            .categorySlug    = "window-float",
            .categoryLabel   = "Tile / Float Toggle",
            .tier            = "sub-level",
            .keybindHint     = "SUPER + SHIFT + F",
            .configKey       = "window_float_effect",
            .durationKey     = "window_float_duration",
            .shaderProgram   = "window_reactive",
            .shaderMode      = 5,
            .defaultDuration = 0.36f,
            .supportsReverse = true,
            .forwardLabel    = "Float",
            .reverseLabel    = "Re-Tile",
            .styleTag        = "futuristic",
            .description     = "Three phase-offset harmonic RGB chromatic contour waves oscillating around the window perimeter.",
        },

        // ---------------------------------------------------------------------
        // 8. Window Send to Workspace (1)
        // ---------------------------------------------------------------------
        {
            .id              = "portal-eject",
            .label           = "Portal Eject",
            .category        = eEffectCategory::WINDOW_MOVE_WS,
            .categorySlug    = "window-move-ws",
            .categoryLabel   = "Send to Workspace",
            .tier            = "sub-level",
            .keybindHint     = "SUPER + CTRL/SHIFT + 1..9",
            .configKey       = "window_move_ws_effect",
            .durationKey     = "window_move_ws_duration",
            .shaderProgram   = "window_snapshot",
            .shaderMode      = 6,
            .defaultDuration = 0.36f,
            .supportsReverse = false,
            .forwardLabel    = "Eject",
            .reverseLabel    = "Eject",
            .styleTag        = "futuristic",
            .description     = "Localized elliptical chromatic aperture rift that warps the departing window to its target workspace.",
        },

        // ---------------------------------------------------------------------
        // 9. Notification / Overlay Continuous Effect (1)
        // ---------------------------------------------------------------------
        {
            .id              = "flame-wrap",
            .label           = "Flame Wrap",
            .category        = eEffectCategory::NOTIFICATION,
            .categorySlug    = "notification",
            .categoryLabel   = "Notification / Overlay",
            .tier            = "overlay",
            .keybindHint     = "quickshell-notifications",
            .configKey       = "window_effect",
            .durationKey     = "",
            .shaderProgram   = "flame_wrap",
            .shaderMode      = 0,
            .defaultDuration = 2.40f,
            .supportsReverse = false,
            .forwardLabel    = "Animate",
            .reverseLabel    = "Animate",
            .styleTag        = "overlay",
            .description     = "Dynamic perimeter fire crest, soft outer halo, and per-card alpha-masked ember border on notifications.",
        },
    }};

} // namespace HyprTransitions
