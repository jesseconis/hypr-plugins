#include "TransitionManager.hpp"
#include "TransitionTypes.hpp"

#include <hyprland/src/animation/WorkspaceAnimationController.hpp>
#include <hyprland/src/config/values/types/BoolValue.hpp>
#include <hyprland/src/config/values/types/FloatValue.hpp>
#include <hyprland/src/config/values/types/IntValue.hpp>
#include <hyprland/src/config/values/types/StringValue.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/desktop/state/WindowFadeout.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/WindowRenderPresentation.hpp>
#include <hyprland/src/render/scene/SceneSelection.hpp>
#include <hyprland/src/render/types.hpp>

#include <optional>
#include <string>

namespace {

    HANDLE g_pHandle = nullptr;

    UP<HyprTransitions::CTransitionManager> g_pManager;

    CFunctionHook* g_pChangeWorkspaceHook        = nullptr;
    CFunctionHook* g_pSetSpecialWorkspaceHook    = nullptr;
    CFunctionHook* g_pStartAnimationHook         = nullptr;
    CFunctionHook* g_pRenderWsWindowsHook        = nullptr;
    CFunctionHook* g_pRenderWsWindowsFSHook      = nullptr;
    CFunctionHook* g_pRenderWindowHook           = nullptr;
    CFunctionHook* g_pWindowOnUnmapHook          = nullptr;
    CFunctionHook* g_pWindowMoveToWsHook         = nullptr;
    CFunctionHook* g_pWindowFadeoutCreateHook    = nullptr;

    // Workspace transition options
    SP<Config::Values::CBoolValue>   g_cfgEnabled;
    SP<Config::Values::CStringValue> g_cfgEffect;
    SP<Config::Values::CStringValue> g_cfgScope;
    SP<Config::Values::CFloatValue>  g_cfgDuration;
    SP<Config::Values::CFloatValue>  g_cfgBlur;
    SP<Config::Values::CFloatValue>  g_cfgOldScale;
    SP<Config::Values::CFloatValue>  g_cfgNewScale;
    SP<Config::Values::CFloatValue>  g_cfgZoomOutScale;
    SP<Config::Values::CFloatValue>  g_cfgOverlap;
    SP<Config::Values::CBoolValue>   g_cfgReverseOnPrev;
    SP<Config::Values::CBoolValue>   g_cfgLiveNew;

    // Special workspace transition options
    SP<Config::Values::CStringValue> g_cfgSpecialEffect;
    SP<Config::Values::CFloatValue>  g_cfgSpecialDuration;
    SP<Config::Values::CStringValue> g_cfgSpecialAccent;

    // Flame Wrap options (defaults to notification/overlay layer surfaces)
    SP<Config::Values::CStringValue> g_cfgWindowEffect;
    SP<Config::Values::CStringValue> g_cfgFlameTarget;
    SP<Config::Values::CStringValue> g_cfgFlameLayerRegex;
    SP<Config::Values::CStringValue> g_cfgFlameColor;
    SP<Config::Values::CFloatValue>  g_cfgFlameIntensity;
    SP<Config::Values::CFloatValue>  g_cfgFlameSpread;
    SP<Config::Values::CFloatValue>  g_cfgFlameSmoke;
    SP<Config::Values::CFloatValue>  g_cfgFlameEmber;
    SP<Config::Values::CFloatValue>  g_cfgFlameScorch;
    SP<Config::Values::CFloatValue>  g_cfgFlameSparks;
    SP<Config::Values::CFloatValue>  g_cfgFlameSparkSpeed;
    SP<Config::Values::CFloatValue>  g_cfgFlameSparkDensity;
    SP<Config::Values::CFloatValue>  g_cfgFlameSparkSize;
    SP<Config::Values::CFloatValue>  g_cfgFlameTurbulence;
    SP<Config::Values::CFloatValue>  g_cfgFlameTurbScale;
    SP<Config::Values::CFloatValue>  g_cfgFlameTurbReach;
    SP<Config::Values::CFloatValue>  g_cfgFlameRadius;
    SP<Config::Values::CFloatValue>  g_cfgFlameSpeed;
    SP<Config::Values::CFloatValue>  g_cfgFlameHeight;
    SP<Config::Values::CFloatValue>  g_cfgFlameScale;
    SP<Config::Values::CFloatValue>  g_cfgFlameRim;

    // Window management action options
    SP<Config::Values::CStringValue> g_cfgWinOpenEffect;
    SP<Config::Values::CFloatValue>  g_cfgWinOpenDuration;
    SP<Config::Values::CStringValue> g_cfgWinCloseEffect;
    SP<Config::Values::CFloatValue>  g_cfgWinCloseDuration;
    SP<Config::Values::CStringValue> g_cfgWinFocusEffect;
    SP<Config::Values::CFloatValue>  g_cfgWinFocusDuration;
    SP<Config::Values::CStringValue> g_cfgWinFullscreenEffect;
    SP<Config::Values::CFloatValue>  g_cfgWinFullscreenDuration;
    SP<Config::Values::CStringValue> g_cfgWinFloatEffect;
    SP<Config::Values::CFloatValue>  g_cfgWinFloatDuration;
    SP<Config::Values::CStringValue> g_cfgWinMoveWsEffect;
    SP<Config::Values::CFloatValue>  g_cfgWinMoveWsDuration;
    SP<Config::Values::CStringValue> g_cfgWinAccent;
    SP<Config::Values::CStringValue> g_cfgWinAccent2;

    SP<IPC::Socket1::SCommand> g_ctlStatusCmd;

    HyprTransitions::STransitionConfig readConfig() {
        HyprTransitions::STransitionConfig cfg;
        if (g_cfgEnabled)
            cfg.enabled = g_cfgEnabled->value();
        if (g_cfgEffect)
            cfg.effect = HyprTransitions::parseEffect(g_cfgEffect->value());
        if (g_cfgScope)
            cfg.scope = HyprTransitions::parseScope(g_cfgScope->value());
        if (g_cfgDuration)
            cfg.duration = g_cfgDuration->value();
        if (g_cfgBlur)
            cfg.blurPx = g_cfgBlur->value();
        if (g_cfgOldScale)
            cfg.oldScaleEnd = g_cfgOldScale->value();
        if (g_cfgNewScale)
            cfg.newScaleStart = g_cfgNewScale->value();
        if (g_cfgZoomOutScale)
            cfg.zoomOutScale = g_cfgZoomOutScale->value();
        if (g_cfgOverlap)
            cfg.overlapRatio = g_cfgOverlap->value();
        if (g_cfgReverseOnPrev)
            cfg.reverseOnPrev = g_cfgReverseOnPrev->value();
        if (g_cfgLiveNew)
            cfg.liveNew = g_cfgLiveNew->value();

        if (g_cfgSpecialEffect)
            cfg.specialEffect = HyprTransitions::parseSpecialEffect(g_cfgSpecialEffect->value());
        if (g_cfgSpecialDuration)
            cfg.specialDuration = g_cfgSpecialDuration->value();
        if (g_cfgSpecialAccent)
            cfg.specialAccent = HyprTransitions::parseHexColor(g_cfgSpecialAccent->value(), cfg.specialAccent);

        if (g_cfgWindowEffect)
            cfg.windowEffect = HyprTransitions::parseWindowEffect(g_cfgWindowEffect->value());
        if (g_cfgFlameTarget)
            cfg.flameTarget = HyprTransitions::parseFlameTarget(g_cfgFlameTarget->value());
        if (g_cfgFlameLayerRegex)
            cfg.flameLayerRegex = g_cfgFlameLayerRegex->value();
        if (g_cfgFlameColor)
            cfg.flame.flameColor = HyprTransitions::parseHexColor(g_cfgFlameColor->value(), cfg.flame.flameColor);
        if (g_cfgFlameIntensity)
            cfg.flame.intensity = g_cfgFlameIntensity->value();
        if (g_cfgFlameSpread)
            cfg.flame.spread = g_cfgFlameSpread->value();
        if (g_cfgFlameSmoke)
            cfg.flame.smoke = g_cfgFlameSmoke->value();
        if (g_cfgFlameEmber)
            cfg.flame.ember = g_cfgFlameEmber->value();
        if (g_cfgFlameScorch)
            cfg.flame.scorch = g_cfgFlameScorch->value();
        if (g_cfgFlameSparks)
            cfg.flame.sparks = g_cfgFlameSparks->value();
        if (g_cfgFlameSparkSpeed)
            cfg.flame.sparkSpeed = g_cfgFlameSparkSpeed->value();
        if (g_cfgFlameSparkDensity)
            cfg.flame.sparkDensity = g_cfgFlameSparkDensity->value();
        if (g_cfgFlameSparkSize)
            cfg.flame.sparkSize = g_cfgFlameSparkSize->value();
        if (g_cfgFlameTurbulence)
            cfg.flame.turbulence = g_cfgFlameTurbulence->value();
        if (g_cfgFlameTurbScale)
            cfg.flame.turbulenceScale = g_cfgFlameTurbScale->value();
        if (g_cfgFlameTurbReach)
            cfg.flame.turbulenceReach = g_cfgFlameTurbReach->value();
        if (g_cfgFlameRadius)
            cfg.flame.radius = g_cfgFlameRadius->value();
        if (g_cfgFlameSpeed)
            cfg.flame.speed = g_cfgFlameSpeed->value();
        if (g_cfgFlameHeight)
            cfg.flame.height = g_cfgFlameHeight->value();
        if (g_cfgFlameScale)
            cfg.flame.scale = g_cfgFlameScale->value();
        if (g_cfgFlameRim)
            cfg.flame.rim = g_cfgFlameRim->value();

        if (g_cfgWinOpenEffect)
            cfg.windowOpenEffect = HyprTransitions::parseWindowOpenEffect(g_cfgWinOpenEffect->value());
        if (g_cfgWinOpenDuration)
            cfg.windowOpenDuration = g_cfgWinOpenDuration->value();
        if (g_cfgWinCloseEffect)
            cfg.windowCloseEffect = HyprTransitions::parseWindowCloseEffect(g_cfgWinCloseEffect->value());
        if (g_cfgWinCloseDuration)
            cfg.windowCloseDuration = g_cfgWinCloseDuration->value();
        if (g_cfgWinFocusEffect)
            cfg.windowFocusEffect = HyprTransitions::parseWindowFocusEffect(g_cfgWinFocusEffect->value());
        if (g_cfgWinFocusDuration)
            cfg.windowFocusDuration = g_cfgWinFocusDuration->value();
        if (g_cfgWinFullscreenEffect)
            cfg.windowFullscreenEffect = HyprTransitions::parseWindowFullscreenEffect(g_cfgWinFullscreenEffect->value());
        if (g_cfgWinFullscreenDuration)
            cfg.windowFullscreenDuration = g_cfgWinFullscreenDuration->value();
        if (g_cfgWinFloatEffect)
            cfg.windowFloatEffect = HyprTransitions::parseWindowFloatEffect(g_cfgWinFloatEffect->value());
        if (g_cfgWinFloatDuration)
            cfg.windowFloatDuration = g_cfgWinFloatDuration->value();
        if (g_cfgWinMoveWsEffect)
            cfg.windowMoveWsEffect = HyprTransitions::parseWindowMoveWsEffect(g_cfgWinMoveWsEffect->value());
        if (g_cfgWinMoveWsDuration)
            cfg.windowMoveWsDuration = g_cfgWinMoveWsDuration->value();
        if (g_cfgWinAccent)
            cfg.windowAccent = HyprTransitions::parseHexColor(g_cfgWinAccent->value(), cfg.windowAccent);
        if (g_cfgWinAccent2)
            cfg.windowAccent2 = HyprTransitions::parseHexColor(g_cfgWinAccent2->value(), cfg.windowAccent2);
        return cfg;
    }

    using TChangeWorkspaceFn = void (*)(Monitor::CMonitor*, const PHLWORKSPACE&, bool, bool, bool);
    void hkChangeWorkspace(Monitor::CMonitor* thisptr, const PHLWORKSPACE& pWorkspace, bool internal, bool noMouseMove, bool noFocus) {
        auto orig = reinterpret_cast<TChangeWorkspaceFn>(g_pChangeWorkspaceHook->m_original);
        if (!g_pManager || !thisptr || internal) {
            orig(thisptr, pWorkspace, internal, noMouseMove, noFocus);
            return;
        }

        auto       pMonitor = thisptr->m_self.lock();
        const auto cfg      = readConfig();
        const bool started  = pMonitor ? g_pManager->onBeforeWorkspaceChange(pMonitor, pWorkspace, cfg) : false;

        orig(thisptr, pWorkspace, internal, noMouseMove, noFocus);

        if (pMonitor)
            g_pManager->onAfterWorkspaceChange(pMonitor, pWorkspace, started);
    }

    using TSetSpecialWorkspaceFn = void (*)(Monitor::CMonitor*, const PHLWORKSPACE&, bool);
    void hkSetSpecialWorkspace(Monitor::CMonitor* thisptr, const PHLWORKSPACE& pWorkspace, bool noFocus) {
        auto orig = reinterpret_cast<TSetSpecialWorkspaceFn>(g_pSetSpecialWorkspaceHook->m_original);
        if (!g_pManager || !thisptr) {
            orig(thisptr, pWorkspace, noFocus);
            return;
        }

        auto       pMonitor = thisptr->m_self.lock();
        const auto cfg      = readConfig();
        const bool started  = pMonitor ? g_pManager->onBeforeSpecialWorkspaceChange(pMonitor, pWorkspace, cfg) : false;

        orig(thisptr, pWorkspace, noFocus);

        if (pMonitor)
            g_pManager->onAfterSpecialWorkspaceChange(pMonitor, pWorkspace, started);
    }

    using TStartAnimationFn = void (*)(PHLWORKSPACE, Animation::Workspace::eAnimationType, bool, bool, std::optional<std::string>);
    void hkStartAnimation(PHLWORKSPACE ws, Animation::Workspace::eAnimationType type, bool left, bool instant, std::optional<std::string> style) {
        auto orig = reinterpret_cast<TStartAnimationFn>(g_pStartAnimationHook->m_original);
        if (g_pManager && g_pManager->shouldSuppressWorkspaceAnim())
            instant = true;
        orig(ws, type, left, instant, std::move(style));
    }

    using TRenderWorkspaceWindowsModeFn = void (*)(Render::IHyprRenderer*, Render::CRenderContext&, PHLMONITOR, PHLWORKSPACE, const Time::steady_tp&, Render::eSceneMode);
    void hkRenderWorkspaceWindows(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace, const Time::steady_tp& now,
                                  Render::eSceneMode mode) {
        if (g_pManager && ctx.m_mode == Render::RENDER_MODE_NORMAL && g_pManager->shouldSkipWorkspaceWindows(pMonitor, pWorkspace))
            return;
        reinterpret_cast<TRenderWorkspaceWindowsModeFn>(g_pRenderWsWindowsHook->m_original)(thisptr, ctx, pMonitor, pWorkspace, now, mode);
    }

    void hkRenderWorkspaceWindowsFS(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace, const Time::steady_tp& now,
                                    Render::eSceneMode mode) {
        if (g_pManager && ctx.m_mode == Render::RENDER_MODE_NORMAL && g_pManager->shouldSkipWorkspaceWindows(pMonitor, pWorkspace))
            return;
        reinterpret_cast<TRenderWorkspaceWindowsModeFn>(g_pRenderWsWindowsFSHook->m_original)(thisptr, ctx, pMonitor, pWorkspace, now, mode);
    }

    void hkRenderWindow(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLWINDOW pWindow, PHLMONITOR pMonitor,
                        const Render::SWindowRenderPresentation& pres, const Time::steady_tp& now, bool decoration, Render::eRenderPassMode mode, bool ignorePosition,
                        bool standalone) {
        if (g_pManager && ctx.m_mode == Render::RENDER_MODE_NORMAL && g_pManager->shouldSkipWindow(pWindow))
            return;
        reinterpret_cast<HyprTransitions::TRenderWindowFn>(g_pRenderWindowHook->m_original)(thisptr, ctx, std::move(pWindow), std::move(pMonitor), pres, now, decoration, mode,
                                                                                            ignorePosition, standalone);
    }

    using TWindowOnUnmapFn = void (*)(Desktop::View::CWindow*);
    void hkWindowOnUnmap(Desktop::View::CWindow* thisptr) {
        auto orig = reinterpret_cast<TWindowOnUnmapFn>(g_pWindowOnUnmapHook->m_original);
        if (!g_pManager || !thisptr) {
            orig(thisptr);
            return;
        }
        auto       win     = thisptr->m_self.lock();
        const auto cfg     = readConfig();
        const bool started = win ? g_pManager->onBeforeWindowUnmap(win, cfg) : false;

        orig(thisptr);

        if (win)
            g_pManager->onAfterWindowUnmap(win, started);
    }

    using TWindowMoveToWsFn = void (*)(Desktop::View::CWindow*, PHLWORKSPACE);
    void hkWindowMoveToWorkspace(Desktop::View::CWindow* thisptr, PHLWORKSPACE pWorkspace) {
        auto orig = reinterpret_cast<TWindowMoveToWsFn>(g_pWindowMoveToWsHook->m_original);
        if (g_pManager && thisptr) {
            if (auto win = thisptr->m_self.lock()) {
                g_pManager->onBeforeWindowMoveToWorkspace(win, pWorkspace, readConfig());
            }
        }
        orig(thisptr, std::move(pWorkspace));
    }

    using TWindowFadeoutCreateFn = SP<Desktop::CWindowFadeout> (*)(PHLWINDOW, SP<Render::IFramebuffer>, float, SP<Render::IFramebuffer>);
    SP<Desktop::CWindowFadeout> hkWindowFadeoutCreate(PHLWINDOW window, SP<Render::IFramebuffer> snapshot, float sourceAlpha, SP<Render::IFramebuffer> workspaceSnapshot) {
        if (g_pManager && g_pManager->shouldSuppressWindowFadeout())
            sourceAlpha = 0.0f;
        return reinterpret_cast<TWindowFadeoutCreateFn>(g_pWindowFadeoutCreateHook->m_original)(std::move(window), std::move(snapshot), sourceAlpha,
                                                                                                std::move(workspaceSnapshot));
    }

    void* findExactSymbol(const std::string& searchName, const std::string& requiredSub1, const std::string& requiredSub2 = "") {
        const auto matches = HyprlandAPI::findFunctionsByName(g_pHandle, searchName);
        for (const auto& m : matches) {
            if (m.demangled.find(requiredSub1) == std::string::npos)
                continue;
            if (!requiredSub2.empty() && m.demangled.find(requiredSub2) == std::string::npos)
                continue;
            return m.address;
        }
        return nullptr;
    }

    void registerConfigValues() {
        using namespace Config::Values;

        g_cfgEnabled = makeShared<CBoolValue>("plugin:hyprshaders_transitions:enabled", "Master enable for workspace, special, and window effects", true);
        g_cfgEffect  = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:effect", "Workspace transition: zoom-through, zoom-out, bend, or chromatic-portal",
            std::string{"zoom-through"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "zoom-through" || v == "zoom-out" || v == "bend" || v == "chromatic-portal")
                    return {};
                return std::unexpected("Expected zoom-through, zoom-out, bend, or chromatic-portal");
            }});
        g_cfgScope = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:scope", "Transition layer scope: windows, workspace, or full", std::string{"windows"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "windows" || v == "workspace" || v == "full")
                    return {};
                return std::unexpected("Expected 'windows', 'workspace', or 'full'");
            }});
        g_cfgDuration     = makeShared<CFloatValue>("plugin:hyprshaders_transitions:duration", "Total workspace transition duration in seconds", 0.55f,
                                                SFloatValueOptions{.min = 0.05f, .max = 5.0f});
        g_cfgBlur         = makeShared<CFloatValue>("plugin:hyprshaders_transitions:blur", "Peak Gaussian blur radius in CSS px", 8.0f,
                                            SFloatValueOptions{.min = 0.0f, .max = 64.0f});
        g_cfgOldScale     = makeShared<CFloatValue>("plugin:hyprshaders_transitions:old_scale", "Outgoing target scale for zoom-through", 2.5f,
                                                SFloatValueOptions{.min = 0.1f, .max = 10.0f});
        g_cfgNewScale     = makeShared<CFloatValue>("plugin:hyprshaders_transitions:new_scale", "Incoming starting scale for zoom-through", 0.5f,
                                                SFloatValueOptions{.min = 0.05f, .max = 5.0f});
        g_cfgZoomOutScale = makeShared<CFloatValue>("plugin:hyprshaders_transitions:zoom_out_scale", "Outgoing target scale for zoom-out", 0.3f,
                                                    SFloatValueOptions{.min = 0.05f, .max = 1.0f});
        g_cfgOverlap      = makeShared<CFloatValue>("plugin:hyprshaders_transitions:overlap", "Overlap delay fraction (0.15/0.55 = 0.2727)", 0.15f / 0.55f,
                                               SFloatValueOptions{.min = 0.0f, .max = 0.7f});
        g_cfgReverseOnPrev =
            makeShared<CBoolValue>("plugin:hyprshaders_transitions:reverse_on_prev", "Reverse transition direction when switching to a lower workspace ID", true);
        g_cfgLiveNew      = makeShared<CBoolValue>("plugin:hyprshaders_transitions:live_new", "Re-capture incoming workspace every frame during transition", false);

        // Special workspace reveal / hide
        g_cfgSpecialEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:special_effect", "Special workspace reveal/hide effect: particle-scroll, ember-dissolve, or none",
            std::string{"particle-scroll"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "particle-scroll" || v == "ember-dissolve" || v == "none")
                    return {};
                return std::unexpected("Expected 'particle-scroll', 'ember-dissolve', or 'none'");
            }});
        g_cfgSpecialDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:special_duration", "Special workspace transition duration in seconds", 0.50f,
                                                       SFloatValueOptions{.min = 0.05f, .max = 5.0f});
        g_cfgSpecialAccent   = makeShared<CStringValue>("plugin:hyprshaders_transitions:special_accent", "Accent hex color for special workspace particles/embers",
                                                      std::string{"#a78bfa"});

        // Flame Wrap effect (defaults to notification/overlay layers matching ^quickshell-notifications$)
        g_cfgWindowEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_effect", "Flame Wrap effect enable: flame-wrap or none", std::string{"flame-wrap"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "flame-wrap" || v == "none")
                    return {};
                return std::unexpected("Expected 'flame-wrap' or 'none'");
            }});
        g_cfgFlameTarget = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:flame_target", "Flame Wrap target: layer, window, both, or none", std::string{"layer"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "layer" || v == "window" || v == "both" || v == "none")
                    return {};
                return std::unexpected("Expected 'layer', 'window', 'both', or 'none'");
            }});
        g_cfgFlameLayerRegex   = makeShared<CStringValue>("plugin:hyprshaders_transitions:flame_layer_regex",
                                                        "ECMAScript regex matching layer surface namespaces for Flame Wrap", std::string{"^quickshell-notifications$"});
        g_cfgFlameColor        = makeShared<CStringValue>("plugin:hyprshaders_transitions:flame_color", "Flame Wrap hex color", std::string{"#4f8aff"});
        g_cfgFlameIntensity    = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_intensity", "Flame Wrap top flame crest intensity", 0.40f,
                                                      SFloatValueOptions{.min = 0.0f, .max = 3.0f});
        g_cfgFlameSpread       = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_spread", "Flame Wrap soft outer halo spread in CSS px", 17.0f,
                                                   SFloatValueOptions{.min = 1.0f, .max = 120.0f});
        g_cfgFlameSmoke        = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_smoke", "Flame Wrap smoke intensity", 0.0f,
                                                  SFloatValueOptions{.min = 0.0f, .max = 4.0f});
        g_cfgFlameEmber        = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_ember", "Flame Wrap ember glow intensity", 1.00f,
                                                  SFloatValueOptions{.min = 0.0f, .max = 4.0f});
        g_cfgFlameScorch       = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_scorch", "Flame Wrap border scorch contrast", 0.0f,
                                                   SFloatValueOptions{.min = 0.0f, .max = 3.0f});
        g_cfgFlameSparks       = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_sparks", "Flame Wrap rising sparks intensity", 0.0f,
                                                   SFloatValueOptions{.min = 0.0f, .max = 3.0f});
        g_cfgFlameSparkSpeed   = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_spark_speed", "Flame Wrap spark rise speed", 1.00f,
                                                       SFloatValueOptions{.min = 0.01f, .max = 4.0f});
        g_cfgFlameSparkDensity = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_spark_density", "Flame Wrap spark density", 1.00f,
                                                         SFloatValueOptions{.min = 0.1f, .max = 5.0f});
        g_cfgFlameSparkSize    = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_spark_size", "Flame Wrap spark size", 0.35f,
                                                      SFloatValueOptions{.min = 0.1f, .max = 3.0f});
        g_cfgFlameTurbulence   = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_turbulence", "Flame Wrap turbulence strength", 0.11f,
                                                       SFloatValueOptions{.min = 0.0f, .max = 3.0f});
        g_cfgFlameTurbScale    = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_turbulence_scale", "Flame Wrap noise frequency scale", 0.75f,
                                                      SFloatValueOptions{.min = 0.1f, .max = 5.0f});
        g_cfgFlameTurbReach    = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_turbulence_reach", "Flame Wrap side/smoke turbulence reach px", 10.0f,
                                                      SFloatValueOptions{.min = 0.0f, .max = 200.0f});
        g_cfgFlameRadius       = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_radius", "Flame Wrap corner radius px", 20.0f,
                                                   SFloatValueOptions{.min = 0.0f, .max = 80.0f});
        g_cfgFlameSpeed        = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_speed", "Flame Wrap animation speed", 0.35f,
                                                  SFloatValueOptions{.min = 0.01f, .max = 5.0f});
        g_cfgFlameHeight       = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_height", "Flame Wrap top flame height px", 68.0f,
                                                   SFloatValueOptions{.min = 2.0f, .max = 500.0f});
        g_cfgFlameScale        = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_scale", "Flame Wrap noise detail (Canvas UI Detail)", 0.05f,
                                                  SFloatValueOptions{.min = 0.0f, .max = 3.0f});
        g_cfgFlameRim          = makeShared<CFloatValue>("plugin:hyprshaders_transitions:flame_rim", "Flame Wrap sharp border rim intensity", 0.0f,
                                                SFloatValueOptions{.min = 0.0f, .max = 3.0f});

        // Window management action effects
        g_cfgWinOpenEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_open_effect", "Window launch/open effect: holo-materialize, warp-bloom, ember-ignite, or none",
            std::string{"holo-materialize"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "holo-materialize" || v == "warp-bloom" || v == "ember-ignite" || v == "none")
                    return {};
                return std::unexpected("Expected 'holo-materialize', 'warp-bloom', 'ember-ignite', or 'none'");
            }});
        g_cfgWinOpenDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:window_open_duration", "Window open animation duration in seconds", 0.30f,
                                                       SFloatValueOptions{.min = 0.05f, .max = 3.0f});

        g_cfgWinCloseEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_close_effect", "Window kill/close effect: ember-vaporize, singularity-collapse, phase-shatter, or none",
            std::string{"ember-vaporize"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "ember-vaporize" || v == "singularity-collapse" || v == "phase-shatter" || v == "none")
                    return {};
                return std::unexpected("Expected 'ember-vaporize', 'singularity-collapse', 'phase-shatter', or 'none'");
            }});
        g_cfgWinCloseDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:window_close_duration", "Window close animation duration in seconds", 0.30f,
                                                        SFloatValueOptions{.min = 0.05f, .max = 3.0f});

        g_cfgWinFocusEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_focus_effect", "Window focus change effect: pulse-halo, prism-sweep, or none", std::string{"pulse-halo"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "pulse-halo" || v == "prism-sweep" || v == "none")
                    return {};
                return std::unexpected("Expected 'pulse-halo', 'prism-sweep', or 'none'");
            }});
        g_cfgWinFocusDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:window_focus_duration", "Window focus animation duration in seconds", 0.28f,
                                                        SFloatValueOptions{.min = 0.05f, .max = 3.0f});

        g_cfgWinFullscreenEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_fullscreen_effect", "Window maximize/fullscreen toggle effect: shockwave-expand, prism-flash, or none",
            std::string{"shockwave-expand"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "shockwave-expand" || v == "prism-flash" || v == "none")
                    return {};
                return std::unexpected("Expected 'shockwave-expand', 'prism-flash', or 'none'");
            }});
        g_cfgWinFullscreenDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:window_fullscreen_duration", "Window fullscreen animation duration in seconds",
                                                             0.32f, SFloatValueOptions{.min = 0.05f, .max = 3.0f});

        g_cfgWinFloatEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_float_effect", "Window tile/float toggle effect: levitate-ripple, phase-ring, or none",
            std::string{"levitate-ripple"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "levitate-ripple" || v == "phase-ring" || v == "none")
                    return {};
                return std::unexpected("Expected 'levitate-ripple', 'phase-ring', or 'none'");
            }});
        g_cfgWinFloatDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:window_float_duration", "Window float/tile animation duration in seconds", 0.32f,
                                                        SFloatValueOptions{.min = 0.05f, .max = 3.0f});

        g_cfgWinMoveWsEffect = makeShared<CStringValue>(
            "plugin:hyprshaders_transitions:window_move_ws_effect", "Window send-to-workspace departure effect: portal-eject or none", std::string{"portal-eject"},
            SStringValueOptions{.validator = [](const Config::STRING& v) -> std::expected<void, std::string> {
                if (v == "portal-eject" || v == "none")
                    return {};
                return std::unexpected("Expected 'portal-eject' or 'none'");
            }});
        g_cfgWinMoveWsDuration = makeShared<CFloatValue>("plugin:hyprshaders_transitions:window_move_ws_duration", "Window move-to-workspace animation duration in seconds",
                                                         0.30f, SFloatValueOptions{.min = 0.05f, .max = 3.0f});

        g_cfgWinAccent  = makeShared<CStringValue>("plugin:hyprshaders_transitions:window_accent", "Primary accent hex color for window action shaders",
                                                   std::string{"#a78bfa"});
        g_cfgWinAccent2 = makeShared<CStringValue>("plugin:hyprshaders_transitions:window_accent_secondary", "Secondary accent hex color for window action shaders",
                                                   std::string{"#38bdf8"});

        for (auto& val : std::initializer_list<SP<IValue>>{
                 g_cfgEnabled,            g_cfgEffect,                g_cfgScope,           g_cfgDuration,          g_cfgBlur,
                 g_cfgOldScale,           g_cfgNewScale,              g_cfgZoomOutScale,    g_cfgOverlap,           g_cfgReverseOnPrev,
                 g_cfgLiveNew,            g_cfgSpecialEffect,         g_cfgSpecialDuration, g_cfgSpecialAccent,     g_cfgWindowEffect,
                 g_cfgFlameTarget,        g_cfgFlameLayerRegex,       g_cfgFlameColor,      g_cfgFlameIntensity,    g_cfgFlameSpread,
                 g_cfgFlameSmoke,         g_cfgFlameEmber,            g_cfgFlameScorch,     g_cfgFlameSparks,       g_cfgFlameSparkSpeed,
                 g_cfgFlameSparkDensity,  g_cfgFlameSparkSize,        g_cfgFlameTurbulence, g_cfgFlameTurbScale,    g_cfgFlameTurbReach,
                 g_cfgFlameRadius,        g_cfgFlameSpeed,            g_cfgFlameHeight,     g_cfgFlameScale,        g_cfgFlameRim,
                 g_cfgWinOpenEffect,      g_cfgWinOpenDuration,       g_cfgWinCloseEffect,  g_cfgWinCloseDuration,  g_cfgWinFocusEffect,
                 g_cfgWinFocusDuration,   g_cfgWinFullscreenEffect,   g_cfgWinFullscreenDuration, g_cfgWinFloatEffect, g_cfgWinFloatDuration,
                 g_cfgWinMoveWsEffect,    g_cfgWinMoveWsDuration,     g_cfgWinAccent,       g_cfgWinAccent2,
             }) {
            HyprlandAPI::addConfigValueV2(g_pHandle, val);
        }
    }

    std::string computeClientAbiHash() {
        auto stripPatch = [](const char* ver) -> std::string {
            std::string_view v = ver;
            if (!v.contains('.'))
                return std::string{v};
            return std::string{v.substr(0, v.find_last_of('.'))};
        };
        return std::format("{}_aq_{}_hu_{}_hg_{}_hc_{}_hlg_{}", GIT_COMMIT_HASH, stripPatch(AQUAMARINE_VERSION), stripPatch(HYPRUTILS_VERSION),
                           stripPatch(HYPRGRAPHICS_VERSION), stripPatch(HYPRCURSOR_VERSION), stripPatch(HYPRLANG_VERSION));
    }

} // namespace

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    g_pHandle = handle;

    const std::string serverHash = __hyprland_api_get_hash();
    const std::string clientHash = computeClientAbiHash();
    if (serverHash != clientHash) {
        HyprlandAPI::addNotification(handle, "[hyprshaders-transitions] Hyprland ABI mismatch! Rebuild plugin against current Hyprland headers.",
                                     CHyprColor{1.0, 0.2, 0.2, 1.0}, 5000);
        throw std::runtime_error("[hyprshaders-transitions] Version mismatch (server=" + serverHash + ", client=" + clientHash + ")");
    }

    registerConfigValues();

    void* renderWsSceneAddr = findExactSymbol("renderWorkspace", "Render::IHyprRenderer::renderWorkspace(", "Render::eSceneMode)");
    void* renderMonBgAddr   = findExactSymbol("renderMonitorBackground", "Render::IHyprRenderer::renderMonitorBackground(", "Render::eSceneMode)");
    void* renderWindowAddr  = findExactSymbol("renderWindow", "Render::IHyprRenderer::renderWindow(", "Render::eRenderPassMode");
    if (!renderWsSceneAddr) {
        throw std::runtime_error("[hyprshaders-transitions] Failed to locate Render::IHyprRenderer::renderWorkspace(..., eSceneMode)");
    }

    g_pManager = makeUnique<HyprTransitions::CTransitionManager>();
    g_pManager->init(reinterpret_cast<HyprTransitions::TRenderWorkspaceSceneFn>(renderWsSceneAddr),
                     reinterpret_cast<HyprTransitions::TRenderMonitorBackgroundFn>(renderMonBgAddr),
                     reinterpret_cast<HyprTransitions::TRenderWindowFn>(renderWindowAddr), &readConfig);

    // 1. Hook Monitor::CMonitor::changeWorkspace
    void* changeWsAddr = findExactSymbol("changeWorkspace", "Monitor::CMonitor::changeWorkspace(");
    if (!changeWsAddr) {
        g_pManager->shutdown();
        g_pManager.reset();
        throw std::runtime_error("[hyprshaders-transitions] Failed to locate Monitor::CMonitor::changeWorkspace");
    }
    g_pChangeWorkspaceHook = HyprlandAPI::createFunctionHook(handle, changeWsAddr, reinterpret_cast<void*>(&hkChangeWorkspace));
    if (!g_pChangeWorkspaceHook || !g_pChangeWorkspaceHook->hook()) {
        g_pManager->shutdown();
        g_pManager.reset();
        throw std::runtime_error("[hyprshaders-transitions] Failed to hook Monitor::CMonitor::changeWorkspace");
    }

    // 2. Hook Monitor::CMonitor::setSpecialWorkspace (for particle-scroll / ember-dissolve on reveal & hide)
    void* setSpecialAddr = findExactSymbol("setSpecialWorkspace", "Monitor::CMonitor::setSpecialWorkspace(");
    if (setSpecialAddr) {
        g_pSetSpecialWorkspaceHook = HyprlandAPI::createFunctionHook(handle, setSpecialAddr, reinterpret_cast<void*>(&hkSetSpecialWorkspace));
        if (g_pSetSpecialWorkspaceHook)
            g_pSetSpecialWorkspaceHook->hook();
    }

    // 3. Hook Animation::Workspace::startAnimation (suppress built-in fade/slide during custom transitions)
    void* startAnimAddr = findExactSymbol("startAnimation", "Animation::Workspace::startAnimation(");
    if (startAnimAddr) {
        g_pStartAnimationHook = HyprlandAPI::createFunctionHook(handle, startAnimAddr, reinterpret_cast<void*>(&hkStartAnimation));
        if (g_pStartAnimationHook)
            g_pStartAnimationHook->hook();
    }

    // 4. Hook renderWorkspaceWindows / renderWorkspaceWindowsFullscreen (eSceneMode overloads)
    void* renderWsWinAddr = findExactSymbol("renderWorkspaceWindows", "Render::IHyprRenderer::renderWorkspaceWindows(", "Render::eSceneMode)");
    if (renderWsWinAddr) {
        g_pRenderWsWindowsHook = HyprlandAPI::createFunctionHook(handle, renderWsWinAddr, reinterpret_cast<void*>(&hkRenderWorkspaceWindows));
        if (g_pRenderWsWindowsHook)
            g_pRenderWsWindowsHook->hook();
    }

    void* renderWsWinFSAddr = findExactSymbol("renderWorkspaceWindowsFullscreen", "Render::IHyprRenderer::renderWorkspaceWindowsFullscreen(", "Render::eSceneMode)");
    if (renderWsWinFSAddr) {
        g_pRenderWsWindowsFSHook = HyprlandAPI::createFunctionHook(handle, renderWsWinFSAddr, reinterpret_cast<void*>(&hkRenderWorkspaceWindowsFS));
        if (g_pRenderWsWindowsFSHook)
            g_pRenderWsWindowsFSHook->hook();
    }

    // 5. Hook renderWindow, CWindow::onUnmap, and CWindow::moveToWorkspace for window action transitions
    if (renderWindowAddr) {
        g_pRenderWindowHook = HyprlandAPI::createFunctionHook(handle, renderWindowAddr, reinterpret_cast<void*>(&hkRenderWindow));
        if (g_pRenderWindowHook)
            g_pRenderWindowHook->hook();
    }

    void* windowOnUnmapAddr = findExactSymbol("unmapWindow", "Desktop::View::CWindow::unmapWindow()");
    if (!windowOnUnmapAddr)
        windowOnUnmapAddr = findExactSymbol("onUnmap", "Desktop::View::CWindow::onUnmap()");
    if (windowOnUnmapAddr) {
        g_pWindowOnUnmapHook = HyprlandAPI::createFunctionHook(handle, windowOnUnmapAddr, reinterpret_cast<void*>(&hkWindowOnUnmap));
        if (g_pWindowOnUnmapHook)
            g_pWindowOnUnmapHook->hook();
    }

    void* windowMoveWsAddr = findExactSymbol("moveToWorkspace", "Desktop::View::CWindow::moveToWorkspace(");
    if (windowMoveWsAddr) {
        g_pWindowMoveToWsHook = HyprlandAPI::createFunctionHook(handle, windowMoveWsAddr, reinterpret_cast<void*>(&hkWindowMoveToWorkspace));
        if (g_pWindowMoveToWsHook)
            g_pWindowMoveToWsHook->hook();
    }

    void* windowFadeoutAddr = findExactSymbol("create", "Desktop::CWindowFadeout::create(");
    if (windowFadeoutAddr) {
        g_pWindowFadeoutCreateHook = HyprlandAPI::createFunctionHook(handle, windowFadeoutAddr, reinterpret_cast<void*>(&hkWindowFadeoutCreate));
        if (g_pWindowFadeoutCreateHook)
            g_pWindowFadeoutCreateHook->hook();
    }

    g_ctlStatusCmd = HyprlandAPI::registerHyprCtlCommand(
        handle, IPC::Socket1::SCommand{
                    .name    = "hyprshaders-transitions",
                    .match   = IPC::Socket1::COMMAND_MATCH_PREFIX,
                    .handler = [](const IPC::Socket1::SRequest&) -> IPC::Socket1::SResponse {
                        if (!g_pManager)
                            return IPC::Socket1::SResponse{"not initialized"};
                        return IPC::Socket1::SResponse{g_pManager->statusSummary(readConfig())};
                    },
                });

    Log::logger->log(
        Log::INFO, "hyprshaders-transitions",
        "Loaded v0.4.0 (hooks: changeWs={}, setSpecial={}, startAnim={}, renderWin={}, renderWinFS={}, renderWindow={}, onUnmap={}, moveWs={}, monBg={})",
        g_pChangeWorkspaceHook != nullptr, g_pSetSpecialWorkspaceHook != nullptr, g_pStartAnimationHook != nullptr, g_pRenderWsWindowsHook != nullptr,
        g_pRenderWsWindowsFSHook != nullptr, g_pRenderWindowHook != nullptr, g_pWindowOnUnmapHook != nullptr, g_pWindowMoveToWsHook != nullptr,
        renderMonBgAddr != nullptr);

    return {"hyprshaders-transitions", "GPU workspace, special-workspace, window management action transitions, and notification Flame Wrap", "jesseconis", "0.4.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    if (g_ctlStatusCmd) {
        HyprlandAPI::unregisterHyprCtlCommand(g_pHandle, g_ctlStatusCmd);
        g_ctlStatusCmd.reset();
    }
    if (g_pWindowFadeoutCreateHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pWindowFadeoutCreateHook);
        g_pWindowFadeoutCreateHook = nullptr;
    }
    if (g_pWindowMoveToWsHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pWindowMoveToWsHook);
        g_pWindowMoveToWsHook = nullptr;
    }
    if (g_pWindowOnUnmapHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pWindowOnUnmapHook);
        g_pWindowOnUnmapHook = nullptr;
    }
    if (g_pRenderWindowHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pRenderWindowHook);
        g_pRenderWindowHook = nullptr;
    }
    if (g_pRenderWsWindowsFSHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pRenderWsWindowsFSHook);
        g_pRenderWsWindowsFSHook = nullptr;
    }
    if (g_pRenderWsWindowsHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pRenderWsWindowsHook);
        g_pRenderWsWindowsHook = nullptr;
    }
    if (g_pStartAnimationHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pStartAnimationHook);
        g_pStartAnimationHook = nullptr;
    }
    if (g_pSetSpecialWorkspaceHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pSetSpecialWorkspaceHook);
        g_pSetSpecialWorkspaceHook = nullptr;
    }
    if (g_pChangeWorkspaceHook) {
        HyprlandAPI::removeFunctionHook(g_pHandle, g_pChangeWorkspaceHook);
        g_pChangeWorkspaceHook = nullptr;
    }
    if (g_pManager) {
        g_pManager->shutdown();
        g_pManager.reset();
    }
}
