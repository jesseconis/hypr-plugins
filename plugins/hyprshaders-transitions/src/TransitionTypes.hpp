#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace HyprTransitions {

    enum class eTransitionEffect : uint8_t {
        ZOOM_THROUGH = 0,
        ZOOM_OUT,
        BEND,
        CHROMATIC_PORTAL,
    };

    enum class eSpecialEffect : uint8_t {
        NONE = 0,
        PARTICLE_SCROLL,
        EMBER_DISSOLVE,
    };

    enum class eWindowEffect : uint8_t {
        NONE = 0,
        FLAME_WRAP,
    };

    enum class eFlameTarget : uint8_t {
        LAYER = 0, // Matching layer surfaces (e.g. quickshell-notifications)
        WINDOW,    // Focused regular window client
        BOTH,      // Both matching layer surfaces and focused window
        NONE,      // Disabled
    };

    // Top-level window management actions (>= 2 options each)
    enum class eWindowOpenEffect : uint8_t {
        NONE = 0,
        HOLO_MATERIALIZE, // Sweeping cyan-violet holographic laser scanline phase-in
        WARP_BLOOM,       // Refractive RGB chromatic shockwave portal bloom
        EMBER_IGNITE,     // Organic FBM molten violet-cyan edge materialize
    };

    enum class eWindowCloseEffect : uint8_t {
        NONE = 0,
        EMBER_VAPORIZE,       // Organic FBM molten combustion dissolve with rising sparks
        SINGULARITY_COLLAPSE, // Swirling refractive RGB chromatic vortex implosion
        PHASE_SHATTER,        // Fluid high-tech chromatic horizontal light-filament de-rez
    };

    enum class eWindowFocusEffect : uint8_t {
        NONE = 0,
        PULSE_HALO,  // Fast kinetic energy ring + crisp border flare blooming outward
        PRISM_SWEEP, // Sleek diagonal holographic sheen + perimeter specular sweep
    };

    // Sub-level window management actions (>= 1 option each)
    enum class eWindowFullscreenEffect : uint8_t {
        NONE = 0,
        SHOCKWAVE_EXPAND, // Refractive chromatic caustic shockwave radiating/contracting on toggle
        PRISM_FLASH,      // Twin plasma arcs racing symmetrically around the window perimeter
    };

    enum class eWindowFloatEffect : uint8_t {
        NONE = 0,
        LEVITATE_RIPPLE, // Anti-gravity outward concentric ripples on float / magnetic snap-in on tile
        PHASE_RING,      // Harmonic RGB chromatic phase-shift ring hugging the rounded contour
    };

    enum class eWindowMoveWsEffect : uint8_t {
        NONE = 0,
        PORTAL_EJECT, // Localized chromatic rift portal warping the departing window away
    };

    enum class eTransitionScope : uint8_t {
        WINDOWS = 0, // Workspace windows only; live wallpaper + top bar stay steady
        WORKSPACE,   // Wallpaper + workspace windows zoom; top bar stays pinned on top
        FULL,        // Full composed monitor output transitions like a video cut
    };

    struct SColorRGB {
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
    };

    struct SFlameWrapConfig {
        SColorRGB flameColor      = {0.3100f, 0.5410f, 1.0000f}; // #4f8aff
        float     intensity       = 0.40f;
        float     spread          = 17.0f;
        float     smoke           = 0.0f;
        float     ember           = 1.00f;
        float     scorch          = 0.0f;
        float     sparks          = 0.0f;
        float     sparkSpeed      = 1.00f;
        float     sparkDensity    = 1.00f;
        float     sparkSize       = 0.35f;
        float     turbulence      = 0.11f;
        float     turbulenceScale = 0.75f;
        float     turbulenceReach = 10.0f;
        float     radius          = 20.0f;
        float     speed           = 0.35f;
        float     height          = 68.0f;
        float     scale           = 0.05f; // Noise detail (Canvas UI "Detail")
        float     rim             = 0.0f;
    };

    struct STransitionConfig {
        // Workspace transitions
        bool              enabled        = true;
        eTransitionEffect effect         = eTransitionEffect::ZOOM_THROUGH;
        eTransitionScope  scope          = eTransitionScope::WINDOWS;
        float             duration       = 0.55f; // Total transition duration in seconds
        float             blurPx         = 8.0f;  // Max Gaussian blur radius in CSS px
        float             oldScaleEnd    = 2.5f;  // Outgoing scale target (Zoom Through)
        float             newScaleStart  = 0.5f;  // Incoming scale start (Zoom Through)
        float             zoomOutScale   = 0.3f;  // Outgoing scale target (Zoom Out)
        float             overlapRatio   = 0.15f / 0.55f;
        bool              reverseOnPrev  = true;  // Reverse direction when moving to lower workspace ID
        bool              liveNew        = false; // Refresh incoming workspace FBO each frame

        // Special workspace transitions (reveal & hide)
        eSpecialEffect    specialEffect   = eSpecialEffect::PARTICLE_SCROLL;
        float             specialDuration = 0.50f;
        SColorRGB         specialAccent   = {0.6549f, 0.5451f, 0.9804f}; // #a78bfa

        // Flame Wrap effect (defaults to notification/overlay layers)
        eWindowEffect           windowEffect    = eWindowEffect::FLAME_WRAP;
        eFlameTarget            flameTarget     = eFlameTarget::LAYER;
        std::string             flameLayerRegex = "^quickshell-notifications$";
        SFlameWrapConfig        flame;

        // Window management action effects
        eWindowOpenEffect       windowOpenEffect         = eWindowOpenEffect::HOLO_MATERIALIZE;
        float                   windowOpenDuration       = 0.30f;
        eWindowCloseEffect      windowCloseEffect        = eWindowCloseEffect::EMBER_VAPORIZE;
        float                   windowCloseDuration      = 0.30f;
        eWindowFocusEffect      windowFocusEffect        = eWindowFocusEffect::PULSE_HALO;
        float                   windowFocusDuration      = 0.28f;
        eWindowFullscreenEffect windowFullscreenEffect   = eWindowFullscreenEffect::SHOCKWAVE_EXPAND;
        float                   windowFullscreenDuration = 0.32f;
        eWindowFloatEffect      windowFloatEffect        = eWindowFloatEffect::LEVITATE_RIPPLE;
        float                   windowFloatDuration      = 0.32f;
        eWindowMoveWsEffect     windowMoveWsEffect       = eWindowMoveWsEffect::PORTAL_EJECT;
        float                   windowMoveWsDuration     = 0.30f;
        SColorRGB               windowAccent             = {0.6549f, 0.5451f, 0.9804f}; // #a78bfa
        SColorRGB               windowAccent2            = {0.2196f, 0.7412f, 0.9725f}; // #38bdf8
    };

    struct SSceneTransform {
        float scale  = 1.0f;
        float alpha  = 1.0f;
        float blurPx = 0.0f;
    };

    struct STransitionFrame {
        eTransitionEffect effect   = eTransitionEffect::ZOOM_THROUGH;
        SSceneTransform   oldScene;
        SSceneTransform   newScene;
        bool              newOnTop = true;
        bool              reverse  = false;
        float             progress = 0.0f; // normalized [0, 1]
    };

    struct SSpecialFrame {
        eSpecialEffect effect    = eSpecialEffect::PARTICLE_SCROLL;
        SColorRGB      accent    = {0.6549f, 0.5451f, 0.9804f};
        float          progress  = 0.0f; // [0, 1]
        float          timeSec   = 0.0f;
        bool           revealing = true; // true: materialize, false: dissolve
    };

    struct SWindowSnapshotFrame {
        int       mode     = 0; // 0..6 (open: 0..2, close: 3..5, move-ws: 6)
        float     progress = 0.0f;
        float     timeSec  = 0.0f;
        float     rounding = 16.0f;
        SColorRGB accent   = {0.6549f, 0.5451f, 0.9804f};
        SColorRGB accent2  = {0.2196f, 0.7412f, 0.9725f};
    };

    struct SWindowReactiveFrame {
        int       mode     = 0; // 0..5 (focus: 0..1, fullscreen: 2..3, float: 4..5)
        float     progress = 0.0f;
        float     timeSec  = 0.0f;
        float     rounding = 16.0f;
        bool      flag     = true; // 1 = maximize/float, 0 = restore/tile
        SColorRGB accent   = {0.6549f, 0.5451f, 0.9804f};
        SColorRGB accent2  = {0.2196f, 0.7412f, 0.9725f};
    };

    inline float clamp01(float v) {
        return std::clamp(v, 0.0f, 1.0f);
    }

    inline float lerp(float a, float b, float t) {
        return a + (b - a) * t;
    }

    // GSAP "power3.in": u^3
    inline float easePower3In(float u) {
        u = clamp01(u);
        return u * u * u;
    }

    // GSAP "power3.out": 1 - (1 - u)^3
    inline float easePower3Out(float u) {
        u         = clamp01(u);
        float inv = 1.0f - u;
        return 1.0f - inv * inv * inv;
    }

    // GSAP "power3.inOut"
    inline float easePower3InOut(float u) {
        u = clamp01(u);
        if (u < 0.5f)
            return 4.0f * u * u * u;
        const float inv = -2.0f * u + 2.0f;
        return 1.0f - (inv * inv * inv) * 0.5f;
    }

    inline SColorRGB parseHexColor(std::string_view hex, SColorRGB fallback) {
        if (!hex.empty() && hex.front() == '#')
            hex.remove_prefix(1);
        if (hex.size() >= 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X'))
            hex.remove_prefix(2);
        if (hex.size() != 6)
            return fallback;

        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F')
                return 10 + (c - 'A');
            return -1;
        };

        int d[6];
        for (int i = 0; i < 6; ++i) {
            d[i] = hexVal(hex[i]);
            if (d[i] < 0)
                return fallback;
        }
        return {
            static_cast<float>((d[0] << 4) | d[1]) / 255.0f,
            static_cast<float>((d[2] << 4) | d[3]) / 255.0f,
            static_cast<float>((d[4] << 4) | d[5]) / 255.0f,
        };
    }

    inline eTransitionEffect parseEffect(std::string_view name) {
        if (name == "zoom-out" || name == "zoom_out" || name == "zoomout")
            return eTransitionEffect::ZOOM_OUT;
        if (name == "bend")
            return eTransitionEffect::BEND;
        if (name == "chromatic-portal" || name == "chromatic_portal" || name == "portal")
            return eTransitionEffect::CHROMATIC_PORTAL;
        return eTransitionEffect::ZOOM_THROUGH;
    }

    inline const char* effectName(eTransitionEffect effect) {
        switch (effect) {
            case eTransitionEffect::ZOOM_OUT: return "zoom-out";
            case eTransitionEffect::BEND: return "bend";
            case eTransitionEffect::CHROMATIC_PORTAL: return "chromatic-portal";
            case eTransitionEffect::ZOOM_THROUGH:
            default: return "zoom-through";
        }
    }

    inline eSpecialEffect parseSpecialEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eSpecialEffect::NONE;
        if (name == "ember-dissolve" || name == "ember_dissolve" || name == "ember")
            return eSpecialEffect::EMBER_DISSOLVE;
        return eSpecialEffect::PARTICLE_SCROLL;
    }

    inline const char* specialEffectName(eSpecialEffect effect) {
        switch (effect) {
            case eSpecialEffect::NONE: return "none";
            case eSpecialEffect::EMBER_DISSOLVE: return "ember-dissolve";
            case eSpecialEffect::PARTICLE_SCROLL:
            default: return "particle-scroll";
        }
    }

    inline eWindowEffect parseWindowEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowEffect::NONE;
        return eWindowEffect::FLAME_WRAP;
    }

    inline const char* windowEffectName(eWindowEffect effect) {
        switch (effect) {
            case eWindowEffect::NONE: return "none";
            case eWindowEffect::FLAME_WRAP:
            default: return "flame-wrap";
        }
    }

    inline eFlameTarget parseFlameTarget(std::string_view name) {
        if (name == "window")
            return eFlameTarget::WINDOW;
        if (name == "both")
            return eFlameTarget::BOTH;
        if (name == "none" || name == "off" || name.empty())
            return eFlameTarget::NONE;
        return eFlameTarget::LAYER;
    }

    inline const char* flameTargetName(eFlameTarget target) {
        switch (target) {
            case eFlameTarget::WINDOW: return "window";
            case eFlameTarget::BOTH: return "both";
            case eFlameTarget::NONE: return "none";
            case eFlameTarget::LAYER:
            default: return "layer";
        }
    }

    inline eWindowOpenEffect parseWindowOpenEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowOpenEffect::NONE;
        if (name == "warp-bloom" || name == "warp_bloom")
            return eWindowOpenEffect::WARP_BLOOM;
        if (name == "ember-ignite" || name == "ember_ignite")
            return eWindowOpenEffect::EMBER_IGNITE;
        return eWindowOpenEffect::HOLO_MATERIALIZE;
    }

    inline const char* windowOpenEffectName(eWindowOpenEffect effect) {
        switch (effect) {
            case eWindowOpenEffect::NONE: return "none";
            case eWindowOpenEffect::WARP_BLOOM: return "warp-bloom";
            case eWindowOpenEffect::EMBER_IGNITE: return "ember-ignite";
            case eWindowOpenEffect::HOLO_MATERIALIZE:
            default: return "holo-materialize";
        }
    }

    inline eWindowCloseEffect parseWindowCloseEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowCloseEffect::NONE;
        if (name == "singularity-collapse" || name == "singularity_collapse")
            return eWindowCloseEffect::SINGULARITY_COLLAPSE;
        if (name == "phase-shatter" || name == "phase_shatter")
            return eWindowCloseEffect::PHASE_SHATTER;
        return eWindowCloseEffect::EMBER_VAPORIZE;
    }

    inline const char* windowCloseEffectName(eWindowCloseEffect effect) {
        switch (effect) {
            case eWindowCloseEffect::NONE: return "none";
            case eWindowCloseEffect::SINGULARITY_COLLAPSE: return "singularity-collapse";
            case eWindowCloseEffect::PHASE_SHATTER: return "phase-shatter";
            case eWindowCloseEffect::EMBER_VAPORIZE:
            default: return "ember-vaporize";
        }
    }

    inline eWindowFocusEffect parseWindowFocusEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowFocusEffect::NONE;
        if (name == "prism-sweep" || name == "prism_sweep")
            return eWindowFocusEffect::PRISM_SWEEP;
        return eWindowFocusEffect::PULSE_HALO;
    }

    inline const char* windowFocusEffectName(eWindowFocusEffect effect) {
        switch (effect) {
            case eWindowFocusEffect::NONE: return "none";
            case eWindowFocusEffect::PRISM_SWEEP: return "prism-sweep";
            case eWindowFocusEffect::PULSE_HALO:
            default: return "pulse-halo";
        }
    }

    inline eWindowFullscreenEffect parseWindowFullscreenEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowFullscreenEffect::NONE;
        if (name == "prism-flash" || name == "prism_flash")
            return eWindowFullscreenEffect::PRISM_FLASH;
        return eWindowFullscreenEffect::SHOCKWAVE_EXPAND;
    }

    inline const char* windowFullscreenEffectName(eWindowFullscreenEffect effect) {
        switch (effect) {
            case eWindowFullscreenEffect::NONE: return "none";
            case eWindowFullscreenEffect::PRISM_FLASH: return "prism-flash";
            case eWindowFullscreenEffect::SHOCKWAVE_EXPAND:
            default: return "shockwave-expand";
        }
    }

    inline eWindowFloatEffect parseWindowFloatEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowFloatEffect::NONE;
        if (name == "phase-ring" || name == "phase_ring")
            return eWindowFloatEffect::PHASE_RING;
        return eWindowFloatEffect::LEVITATE_RIPPLE;
    }

    inline const char* windowFloatEffectName(eWindowFloatEffect effect) {
        switch (effect) {
            case eWindowFloatEffect::NONE: return "none";
            case eWindowFloatEffect::PHASE_RING: return "phase-ring";
            case eWindowFloatEffect::LEVITATE_RIPPLE:
            default: return "levitate-ripple";
        }
    }

    inline eWindowMoveWsEffect parseWindowMoveWsEffect(std::string_view name) {
        if (name == "none" || name == "off" || name.empty())
            return eWindowMoveWsEffect::NONE;
        return eWindowMoveWsEffect::PORTAL_EJECT;
    }

    inline const char* windowMoveWsEffectName(eWindowMoveWsEffect effect) {
        switch (effect) {
            case eWindowMoveWsEffect::NONE: return "none";
            case eWindowMoveWsEffect::PORTAL_EJECT:
            default: return "portal-eject";
        }
    }

    inline eTransitionScope parseScope(std::string_view name) {
        if (name == "full")
            return eTransitionScope::FULL;
        if (name == "workspace")
            return eTransitionScope::WORKSPACE;
        return eTransitionScope::WINDOWS;
    }

    inline const char* scopeName(eTransitionScope scope) {
        switch (scope) {
            case eTransitionScope::FULL: return "full";
            case eTransitionScope::WORKSPACE: return "workspace";
            case eTransitionScope::WINDOWS:
            default: return "windows";
        }
    }

    inline bool isScaleBlurEffect(eTransitionEffect effect) {
        return effect == eTransitionEffect::ZOOM_THROUGH || effect == eTransitionEffect::ZOOM_OUT;
    }

    // Evaluates exact GSAP-equivalent scene transforms at elapsed seconds t.
    inline STransitionFrame evaluateTransition(const STransitionConfig& cfg, float elapsedSec, bool reverse) {
        STransitionFrame frame;
        frame.effect  = cfg.effect;
        frame.reverse = reverse;

        const float totalDur = std::max(cfg.duration, 0.05f);
        const float t        = std::clamp(elapsedSec, 0.0f, totalDur);
        frame.progress       = clamp01(t / totalDur);

        if (cfg.effect == eTransitionEffect::ZOOM_THROUGH) {
            const float overlap = std::clamp(cfg.overlapRatio, 0.0f, 0.7f) * totalDur;
            const float segDur  = std::max(totalDur - overlap, 0.01f);

            const float u1 = clamp01(t / segDur);
            const float e1 = easePower3In(u1);

            const bool  s2Started = (t >= overlap);
            const float u2        = s2Started ? clamp01((t - overlap) / segDur) : 0.0f;
            const float e2        = s2Started ? easePower3Out(u2) : 0.0f;

            const float oldTarget = reverse ? std::max(cfg.newScaleStart, 0.05f) : std::max(cfg.oldScaleEnd, 0.05f);
            const float newStart  = reverse ? std::max(cfg.oldScaleEnd, 0.05f) : std::max(cfg.newScaleStart, 0.05f);

            frame.oldScene.scale  = lerp(1.0f, oldTarget, e1);
            frame.oldScene.alpha  = lerp(1.0f, 0.0f, e1);
            frame.oldScene.blurPx = lerp(0.0f, std::max(cfg.blurPx, 0.0f), e1);

            frame.newScene.scale  = lerp(newStart, 1.0f, e2);
            frame.newScene.alpha  = s2Started ? lerp(0.0f, 1.0f, e2) : 0.0f;
            frame.newScene.blurPx = s2Started ? lerp(std::max(cfg.blurPx, 0.0f), 0.0f, e2) : std::max(cfg.blurPx, 0.0f);

            frame.newOnTop = true;
            return frame;
        }

        if (cfg.effect == eTransitionEffect::ZOOM_OUT) {
            const float u        = clamp01(t / totalDur);
            const float minScale = std::max(cfg.zoomOutScale, 0.05f);

            if (!reverse) {
                const float e         = easePower3In(u);
                frame.oldScene.scale  = lerp(1.0f, minScale, e);
                frame.oldScene.alpha  = lerp(1.0f, 0.0f, e);
                frame.oldScene.blurPx = 0.0f;

                frame.newScene.scale  = 1.0f;
                frame.newScene.alpha  = 1.0f;
                frame.newScene.blurPx = 0.0f;

                frame.newOnTop = false;
            } else {
                const float e         = easePower3Out(u);
                frame.oldScene.scale  = 1.0f;
                frame.oldScene.alpha  = 1.0f;
                frame.oldScene.blurPx = 0.0f;

                frame.newScene.scale  = lerp(minScale, 1.0f, e);
                frame.newScene.alpha  = lerp(0.0f, 1.0f, e);
                frame.newScene.blurPx = 0.0f;

                frame.newOnTop = true;
            }
            return frame;
        }

        // BEND & CHROMATIC_PORTAL use frame.progress + frame.reverse in shader
        return frame;
    }

} // namespace HyprTransitions
