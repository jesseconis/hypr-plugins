#include "EffectRegistry.hpp"
#include "TransitionShaders.hpp"
#include "TransitionTypes.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace HyprTransitions;

namespace {
    void expectNear(const char* label, float actual, float expected, float eps = 1e-4f) {
        if (std::fabs(actual - expected) > eps) {
            std::cerr << "FAIL [" << label << "]: expected " << expected << ", got " << actual << "\n";
            std::exit(1);
        }
    }

    void expectBool(const char* label, bool actual, bool expected) {
        if (actual != expected) {
            std::cerr << "FAIL [" << label << "]: expected " << expected << ", got " << actual << "\n";
            std::exit(1);
        }
    }

    void writeFile(const std::filesystem::path& path, const char* content) {
        std::ofstream out(path);
        if (!out) {
            std::cerr << "Failed to write " << path << "\n";
            std::exit(1);
        }
        out << content;
    }
} // namespace

int main(int argc, char** argv) {
    // 1. Zoom Through forward & reverse
    STransitionConfig cfg;
    cfg.effect        = eTransitionEffect::ZOOM_THROUGH;
    cfg.duration      = 0.55f;
    cfg.blurPx        = 8.0f;
    cfg.oldScaleEnd   = 2.5f;
    cfg.newScaleStart = 0.5f;
    cfg.overlapRatio  = 0.15f / 0.55f;

    {
        auto f = evaluateTransition(cfg, 0.0f, false);
        expectNear("zt.fwd.t0.oldScale", f.oldScene.scale, 1.0f);
        expectNear("zt.fwd.t0.oldAlpha", f.oldScene.alpha, 1.0f);
        expectNear("zt.fwd.t0.newAlpha", f.newScene.alpha, 0.0f);

        auto        f2 = evaluateTransition(cfg, 0.20f, false);
        const float e1 = 0.125f;
        const float e2 = 1.0f - std::pow(1.0f - 0.125f, 3.0f);
        expectNear("zt.fwd.t020.oldScale", f2.oldScene.scale, 1.0f + 1.5f * e1);
        expectNear("zt.fwd.t020.newScale", f2.newScene.scale, 0.5f + 0.5f * e2);

        auto fRev = evaluateTransition(cfg, 0.40f, true);
        expectNear("zt.rev.t040.oldScale", fRev.oldScene.scale, 0.5f);
        expectNear("zt.rev.t040.oldAlpha", fRev.oldScene.alpha, 0.0f);
    }

    // 2. Zoom Out forward & reverse
    cfg.effect       = eTransitionEffect::ZOOM_OUT;
    cfg.duration     = 0.40f;
    cfg.zoomOutScale = 0.3f;
    {
        auto fMid = evaluateTransition(cfg, 0.20f, false);
        expectNear("zo.fwd.mid.oldScale", fMid.oldScene.scale, 1.0f - 0.7f * 0.125f);
        expectBool("zo.fwd.newOnTop", fMid.newOnTop, false);

        auto fRev = evaluateTransition(cfg, 0.20f, true);
        expectBool("zo.rev.newOnTop", fRev.newOnTop, true);
    }

    // 3. Hex color parsing & Flame Wrap defaults
    {
        auto c = parseHexColor("#a78bfa", {0, 0, 0});
        expectNear("hex.r", c.r, 167.0f / 255.0f, 1e-3f);
        expectNear("hex.g", c.g, 139.0f / 255.0f, 1e-3f);
        expectNear("hex.b", c.b, 250.0f / 255.0f, 1e-3f);

        SFlameWrapConfig fl;
        expectNear("flame.intensity", fl.intensity, 0.40f);
        expectNear("flame.spread", fl.spread, 17.0f);
        expectNear("flame.smoke", fl.smoke, 0.0f);
        expectNear("flame.ember", fl.ember, 1.00f);
        expectNear("flame.scorch", fl.scorch, 0.0f);
        expectNear("flame.height", fl.height, 68.0f);
        expectNear("flame.scale", fl.scale, 0.05f);
        expectNear("flame.radius", fl.radius, 20.0f);
        expectNear("flame.speed", fl.speed, 0.35f);
        expectNear("flame.sparks", fl.sparks, 0.0f);

        STransitionConfig defCfg;
        expectBool("flame.defaultTarget.layer", defCfg.flameTarget == eFlameTarget::LAYER, true);
        expectBool("flame.defaultRegex", defCfg.flameLayerRegex == "^quickshell-notifications$", true);
        expectBool("flame.parseWindow", parseFlameTarget("window") == eFlameTarget::WINDOW, true);
        expectBool("flame.parseBoth", parseFlameTarget("both") == eFlameTarget::BOTH, true);
        expectBool("flame.parseNone", parseFlameTarget("none") == eFlameTarget::NONE, true);
    }

    // 4. Effect name round-trips
    for (auto eff : {eTransitionEffect::ZOOM_THROUGH, eTransitionEffect::ZOOM_OUT, eTransitionEffect::BEND, eTransitionEffect::CHROMATIC_PORTAL}) {
        if (parseEffect(effectName(eff)) != eff) {
            std::cerr << "FAIL [effect round-trip]: " << effectName(eff) << "\n";
            return 1;
        }
    }

    // 6. Window management action effect round-trips
    for (auto eff : {eWindowOpenEffect::NONE, eWindowOpenEffect::HOLO_MATERIALIZE, eWindowOpenEffect::WARP_BLOOM, eWindowOpenEffect::EMBER_IGNITE}) {
        if (parseWindowOpenEffect(windowOpenEffectName(eff)) != eff) {
            std::cerr << "FAIL [open round-trip]: " << windowOpenEffectName(eff) << "\n";
            return 1;
        }
    }
    for (auto eff : {eWindowCloseEffect::NONE, eWindowCloseEffect::EMBER_VAPORIZE, eWindowCloseEffect::SINGULARITY_COLLAPSE, eWindowCloseEffect::PHASE_SHATTER}) {
        if (parseWindowCloseEffect(windowCloseEffectName(eff)) != eff) {
            std::cerr << "FAIL [close round-trip]: " << windowCloseEffectName(eff) << "\n";
            return 1;
        }
    }
    for (auto eff : {eWindowFocusEffect::NONE, eWindowFocusEffect::PULSE_HALO, eWindowFocusEffect::PRISM_SWEEP}) {
        if (parseWindowFocusEffect(windowFocusEffectName(eff)) != eff) {
            std::cerr << "FAIL [focus round-trip]: " << windowFocusEffectName(eff) << "\n";
            return 1;
        }
    }
    for (auto eff : {eWindowFullscreenEffect::NONE, eWindowFullscreenEffect::SHOCKWAVE_EXPAND, eWindowFullscreenEffect::PRISM_FLASH}) {
        if (parseWindowFullscreenEffect(windowFullscreenEffectName(eff)) != eff) {
            std::cerr << "FAIL [fullscreen round-trip]: " << windowFullscreenEffectName(eff) << "\n";
            return 1;
        }
    }
    for (auto eff : {eWindowFloatEffect::NONE, eWindowFloatEffect::LEVITATE_RIPPLE, eWindowFloatEffect::PHASE_RING}) {
        if (parseWindowFloatEffect(windowFloatEffectName(eff)) != eff) {
            std::cerr << "FAIL [float round-trip]: " << windowFloatEffectName(eff) << "\n";
            return 1;
        }
    }
    for (auto eff : {eWindowMoveWsEffect::NONE, eWindowMoveWsEffect::PORTAL_EJECT}) {
        if (parseWindowMoveWsEffect(windowMoveWsEffectName(eff)) != eff) {
            std::cerr << "FAIL [move-ws round-trip]: " << windowMoveWsEffectName(eff) << "\n";
            return 1;
        }
    }

    // 7. EffectRegistry single-source-of-truth validation
    for (const auto& entry : EFFECT_REGISTRY) {
        if (entry.id.empty() || entry.label.empty() || entry.categorySlug.empty() || entry.configKey.empty() || entry.shaderProgram.empty()) {
            std::cerr << "FAIL [registry metadata empty]: " << entry.id << "\n";
            return 1;
        }
        bool matched = false;
        switch (entry.category) {
            case eEffectCategory::WORKSPACE: matched = (effectName(parseEffect(entry.id)) == entry.id); break;
            case eEffectCategory::SPECIAL: matched = (specialEffectName(parseSpecialEffect(entry.id)) == entry.id); break;
            case eEffectCategory::WINDOW_OPEN: matched = (windowOpenEffectName(parseWindowOpenEffect(entry.id)) == entry.id); break;
            case eEffectCategory::WINDOW_CLOSE: matched = (windowCloseEffectName(parseWindowCloseEffect(entry.id)) == entry.id); break;
            case eEffectCategory::WINDOW_FOCUS: matched = (windowFocusEffectName(parseWindowFocusEffect(entry.id)) == entry.id); break;
            case eEffectCategory::WINDOW_FULLSCREEN: matched = (windowFullscreenEffectName(parseWindowFullscreenEffect(entry.id)) == entry.id); break;
            case eEffectCategory::WINDOW_FLOAT: matched = (windowFloatEffectName(parseWindowFloatEffect(entry.id)) == entry.id); break;
            case eEffectCategory::WINDOW_MOVE_WS: matched = (windowMoveWsEffectName(parseWindowMoveWsEffect(entry.id)) == entry.id); break;
            case eEffectCategory::NOTIFICATION: matched = (windowEffectName(parseWindowEffect(entry.id)) == entry.id); break;
        }
        if (!matched) {
            std::cerr << "FAIL [registry parser mismatch]: " << entry.id << "\n";
            return 1;
        }
    }

    // Dump all embedded GLSL shaders for glslangValidator verification
    if (argc == 3 && std::string(argv[1]) == "--dump-shaders") {
        std::filesystem::path dir(argv[2]);
        std::filesystem::create_directories(dir);
        writeFile(dir / "fullscreen.vert", Shaders::FULLSCREEN_VERT);
        writeFile(dir / "blur.frag", Shaders::BLUR_FRAG);
        writeFile(dir / "composite.frag", Shaders::COMPOSITE_FRAG);
        writeFile(dir / "transition_fx.frag", Shaders::TRANSITION_FX_FRAG);
        writeFile(dir / "special_fx.frag", Shaders::SPECIAL_FX_FRAG);
        writeFile(dir / "flame_wrap.frag", Shaders::FLAME_WRAP_FRAG);
        writeFile(dir / "window_snapshot.frag", Shaders::WINDOW_SNAPSHOT_FRAG);
        writeFile(dir / "window_reactive.frag", Shaders::WINDOW_REACTIVE_FRAG);
    }

    std::cout << "All transition, special, window-action, and flame-wrap unit tests passed.\n";
    return 0;
}
