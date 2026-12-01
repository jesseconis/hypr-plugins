#include "TransitionManager.hpp"
#include "TransitionPassElement.hpp"

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/managers/SessionLockManager.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/ClearPassElement.hpp>
#include <hyprland/src/render/scene/SceneSelection.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

#include <hyprutils/utils/ScopeGuard.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <drm_fourcc.h>
#include <format>

namespace HyprTransitions {

    namespace {
        float elapsedSeconds(const Time::steady_tp& start, const Time::steady_tp& now) {
            return std::chrono::duration<float>(now - start).count();
        }
    } // namespace

    void CTransitionManager::init(TRenderWorkspaceSceneFn renderWorkspaceFn, TRenderMonitorBackgroundFn renderMonitorBackgroundFn, TRenderWindowFn renderWindowFn,
                                  TConfigReaderFn configReader) {
        m_renderWorkspaceFn = renderWorkspaceFn;
        m_renderMonitorBgFn = renderMonitorBackgroundFn;
        m_renderWindowFn    = renderWindowFn;
        m_configReader      = std::move(configReader);
        m_epoch             = Time::steadyNow();

        m_renderStageListener      = Event::bus()->m_events.render.stage.listen([this](Event::SRenderStageEvent event) { onRenderStage(event); });
        m_monitorDestroyListener   = Event::bus()->m_events.monitor.destroyMon.listen([this](PHLMONITOR pMonitor) { onMonitorDestroyed(pMonitor); });
        m_monitorRemovedListener   = Event::bus()->m_events.monitor.preRemoved.listen([this](PHLMONITOR pMonitor) { onMonitorDestroyed(pMonitor); });
        m_windowOpenListener       = Event::bus()->m_events.window.open.listen([this](PHLWINDOW pWindow) { onWindowOpen(pWindow); });
        m_windowActiveListener     = Event::bus()->m_events.window.active.listen([this](PHLWINDOW pWindow, Desktop::eFocusReason) { onWindowFocus(pWindow); });
        m_windowFullscreenListener = Event::bus()->m_events.window.fullscreen.listen([this](PHLWINDOW pWindow) { onWindowFullscreen(pWindow); });
        m_windowFloatListener      = Event::bus()->m_events.window.floating.listen([this](PHLWINDOW pWindow) { onWindowFloat(pWindow); });
    }

    void CTransitionManager::shutdown() {
        m_renderStageListener.reset();
        m_monitorDestroyListener.reset();
        m_monitorRemovedListener.reset();
        m_windowOpenListener.reset();
        m_windowActiveListener.reset();
        m_windowFullscreenListener.reset();
        m_windowFloatListener.reset();
        m_lastFocusedWin.reset();

        if (g_pHyprRenderer && g_pHyprRenderer->type() == Render::IHyprRenderer::RT_GL) {
            if (auto gl = g_pHyprRenderer->glBackend()) {
                gl->makeEGLCurrent();
                m_shader.destroy();
            }
        }
        m_transitions.clear();
    }

    void CTransitionManager::onMonitorDestroyed(PHLMONITOR pMonitor) {
        if (!pMonitor)
            return;
        m_transitions.erase(pMonitor->m_id);
    }

    bool CTransitionManager::ensureFramebuffer(PHLMONITOR pMonitor, SP<Render::IFramebuffer>& fb, const char* name, bool& outFp16) {
        if (!pMonitor || !g_pHyprRenderer)
            return false;

        auto gl = g_pHyprRenderer->glBackend();
        if (!gl)
            return false;
        gl->makeEGLCurrent();

        const int w = static_cast<int>(std::round(pMonitor->m_pixelSize.x));
        const int h = static_cast<int>(std::round(pMonitor->m_pixelSize.y));
        if (w <= 0 || h <= 0)
            return false;

        const bool wantFp16 = pMonitor->useFP16() && g_pHyprRenderer->fp16Supported();
        DRMFormat  fmt      = wantFp16 ? DRM_FORMAT_ABGR16161616F : DRM_FORMAT_ARGB8888;
        outFp16             = wantFp16;

        if (!fb)
            fb = g_pHyprRenderer->createFB(name);
        if (!fb)
            return false;

        const bool needsAlloc = !fb->isAllocated() || static_cast<int>(std::round(fb->m_size.x)) != w || static_cast<int>(std::round(fb->m_size.y)) != h || fb->m_drmFormat != fmt;
        if (needsAlloc) {
            if (!fb->alloc(w, h, fmt)) {
                if (wantFp16) {
                    outFp16 = false;
                    fmt     = DRM_FORMAT_ARGB8888;
                    if (!fb->alloc(w, h, fmt)) {
                        m_lastNote = "fb-alloc-failed-fallback";
                        return false;
                    }
                } else {
                    m_lastNote = "fb-alloc-failed";
                    return false;
                }
            }
        }
        fb->setImageDescription(pMonitor->workBufferImageDescription());

        return fb->isAllocated() && fb->getTexture() && fb->getTexture()->m_texID != 0;
    }

    bool CTransitionManager::captureWorkspace(PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace, SP<Render::IFramebuffer>& fb, eTransitionScope scope, bool& outFp16) {
        if (!pMonitor || !pWorkspace || !g_pHyprRenderer)
            return false;
        if (g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return false;
        if (m_capturingSnapshot || g_pHyprRenderer->context().active())
            return false;

        if (!ensureFramebuffer(pMonitor, fb, "hyprshaders-transition-ws", outFp16))
            return false;

        const int   w               = static_cast<int>(std::round(pMonitor->m_pixelSize.x));
        const int   h               = static_cast<int>(std::round(pMonitor->m_pixelSize.y));
        const bool  prevForceRender = pWorkspace->m_forceRendering;
        const auto  prevOffset      = pWorkspace->m_renderOffset ? pWorkspace->m_renderOffset->value() : Vector2D{0, 0};
        const auto  prevOffsetGoal  = pWorkspace->m_renderOffset ? pWorkspace->m_renderOffset->goal() : Vector2D{0, 0};
        const bool  prevOffsetAnim  = pWorkspace->m_renderOffset && pWorkspace->m_renderOffset->isBeingAnimated();
        const float prevAlpha       = pWorkspace->m_alpha ? pWorkspace->m_alpha->value() : 1.0f;
        const float prevAlphaGoal   = pWorkspace->m_alpha ? pWorkspace->m_alpha->goal() : 1.0f;
        const bool  prevAlphaAnim   = pWorkspace->m_alpha && pWorkspace->m_alpha->isBeingAnimated();

        m_capturingSnapshot = true;
        Hyprutils::Utils::CScopeGuard guard([&] {
            m_capturingSnapshot          = false;
            pWorkspace->m_forceRendering = prevForceRender;
            if (pWorkspace->m_renderOffset && !prevOffsetAnim)
                pWorkspace->m_renderOffset->setValueAndWarp(prevOffsetGoal);
            else if (pWorkspace->m_renderOffset)
                pWorkspace->m_renderOffset->setValueAndWarp(prevOffset);
            if (pWorkspace->m_alpha && !prevAlphaAnim)
                pWorkspace->m_alpha->setValueAndWarp(prevAlphaGoal);
            else if (pWorkspace->m_alpha)
                pWorkspace->m_alpha->setValueAndWarp(prevAlpha);
        });

        pWorkspace->m_forceRendering = true;
        if (pWorkspace->m_renderOffset)
            pWorkspace->m_renderOffset->setValueAndWarp({0.0, 0.0});
        if (pWorkspace->m_alpha)
            pWorkspace->m_alpha->setValueAndWarp(1.0f);

        CRegion fakeDamage = {0.0, 0.0, static_cast<double>(w), static_cast<double>(h)};
        if (!g_pHyprRenderer->beginFullFakeRender(pMonitor, fakeDamage, fb))
            return false;

        auto&      ctx               = g_pHyprRenderer->context();
        ctx.m_data.blockScreenShader = true;
        const auto now               = Time::steadyNow();

        if (scope == eTransitionScope::WINDOWS) {
            g_pHyprRenderer->addPassElement(ctx, makeUnique<CClearPassElement>(CClearPassElement::SClearData{CHyprColor{0.f, 0.f, 0.f, 0.f}}));
            if (m_renderWorkspaceFn)
                m_renderWorkspaceFn(g_pHyprRenderer.get(), ctx, pWorkspace, now, Render::eSceneMode::WORKSPACE_WINDOWS);
        } else if (scope == eTransitionScope::WORKSPACE) {
            g_pHyprRenderer->addPassElement(ctx, makeUnique<CClearPassElement>(CClearPassElement::SClearData{CHyprColor{0.f, 0.f, 0.f, 1.f}}));
            if (m_renderMonitorBgFn)
                m_renderMonitorBgFn(g_pHyprRenderer.get(), ctx, pMonitor, now, pWorkspace, Render::eSceneMode::WORKSPACE_WITH_SHELL);
            if (m_renderWorkspaceFn)
                m_renderWorkspaceFn(g_pHyprRenderer.get(), ctx, pWorkspace, now, Render::eSceneMode::WORKSPACE_WINDOWS);
        } else {
            g_pHyprRenderer->addPassElement(ctx, makeUnique<CClearPassElement>(CClearPassElement::SClearData{CHyprColor{0.f, 0.f, 0.f, 1.f}}));
            if (m_renderWorkspaceFn)
                m_renderWorkspaceFn(g_pHyprRenderer.get(), ctx, pWorkspace, now, Render::eSceneMode::WORKSPACE_WITH_SHELL);
        }

        g_pHyprRenderer->endRender();
        return true;
    }

    SP<Render::IFramebuffer> CTransitionManager::acquireWindowFB(SMonitorTransition& tr) {
        if (!tr.winFbPool.empty()) {
            auto fb = std::move(tr.winFbPool.back());
            tr.winFbPool.pop_back();
            return fb;
        }
        return nullptr;
    }

    void CTransitionManager::releaseWindowFB(SMonitorTransition& tr, SP<Render::IFramebuffer>& fb) {
        if (!fb)
            return;
        if (tr.winFbPool.size() < 6)
            tr.winFbPool.push_back(std::move(fb));
        else
            fb.reset();
    }

    bool CTransitionManager::captureWindow(PHLMONITOR pMonitor, PHLWINDOW pWindow, SP<Render::IFramebuffer>& fb, bool& outFp16) {
        if (!pMonitor || !Desktop::View::validMapped(pWindow) || !g_pHyprRenderer || !m_renderWindowFn)
            return false;
        if (g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return false;
        if (m_capturingSnapshot || g_pHyprRenderer->context().active())
            return false;

        if (!ensureFramebuffer(pMonitor, fb, "hyprshaders-transition-win", outFp16))
            return false;

        const int w = static_cast<int>(std::round(pMonitor->m_pixelSize.x));
        const int h = static_cast<int>(std::round(pMonitor->m_pixelSize.y));

        m_capturingSnapshot = true;
        Hyprutils::Utils::CScopeGuard guard([&] { m_capturingSnapshot = false; });

        CRegion fakeDamage = {0.0, 0.0, static_cast<double>(w), static_cast<double>(h)};
        if (!g_pHyprRenderer->beginFullFakeRender(pMonitor, fakeDamage, fb))
            return false;

        auto& ctx                    = g_pHyprRenderer->context();
        ctx.m_data.blockScreenShader = true;
        const auto now               = Time::steadyNow();

        g_pHyprRenderer->addPassElement(ctx, makeUnique<CClearPassElement>(CClearPassElement::SClearData{CHyprColor{0.f, 0.f, 0.f, 0.f}}));

        Render::SWindowRenderPresentation pres;
        pres.workspaceOffset          = {0.0, 0.0};
        pres.floatingOffset           = {0.0, 0.0};
        pres.workspaceAlpha           = 1.0f;
        pres.alpha                    = 1.0f;
        pres.fadeAlpha                = 1.0f;
        pres.workspaceOffsetAnimating = false;
        pres.alphaVisible             = true;
        pres.workspaceScene           = false;

        m_renderWindowFn(g_pHyprRenderer.get(), ctx, pWindow, pMonitor, pres, now, true, Render::RENDER_PASS_ALL, false, true);

        g_pHyprRenderer->endRender();
        return true;
    }

    bool CTransitionManager::captureInFlightTransition(PHLMONITOR pMonitor, SMonitorTransition& tr, SP<Render::IFramebuffer>& dstFB, bool& outFp16) {
        if (!pMonitor || !tr.active || !tr.oldFB || !tr.newFB || !g_pHyprRenderer)
            return false;
        if (g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return false;
        if (m_capturingSnapshot || g_pHyprRenderer->context().active())
            return false;

        auto gl = g_pHyprRenderer->glBackend();
        if (!gl)
            return false;

        if (!ensureFramebuffer(pMonitor, dstFB, "hyprshaders-transition-inflight", outFp16))
            return false;

        auto oldTex = tr.oldFB->getTexture();
        auto newTex = tr.newFB->getTexture();
        if (!oldTex || !newTex || !oldTex->m_texID || !newTex->m_texID)
            return false;

        gl->makeEGLCurrent();
        auto* glFB = dynamic_cast<Render::GL::CGLFramebuffer*>(dstFB.get());
        if (!glFB)
            return false;

        const float elapsed = elapsedSeconds(tr.startTime, Time::steadyNow());
        const auto  frame   = evaluateTransition(tr.cfg, elapsed, tr.reverse);

        GLint prevDrawFB = 0;
        GLint prevReadFB = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFB);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevReadFB);

        glBindFramebuffer(GL_FRAMEBUFFER, glFB->getFBID());
        if (tr.scope == eTransitionScope::WINDOWS) {
            glClearColor(0.f, 0.f, 0.f, 0.f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        m_shader.draw(oldTex->m_texID, newTex->m_texID, pMonitor->m_pixelSize, pMonitor->m_scale, frame, tr.scope != eTransitionScope::WINDOWS, outFp16);

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFB));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevReadFB));
        return true;
    }

    bool CTransitionManager::onBeforeWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewWorkspace, const STransitionConfig& cfg) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        ++m_hookCalls;

        if (!cfg.enabled || !*PANIMS || !pMonitor || !pNewWorkspace) {
            m_lastNote = "skip-disabled";
            return false;
        }
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL) {
            m_lastNote = "skip-not-gl";
            return false;
        }
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked()) {
            m_lastNote = "skip-locked";
            return false;
        }

        auto pOldWorkspace = pMonitor->m_activeWorkspace;
        if (!pOldWorkspace || pOldWorkspace == pNewWorkspace) {
            m_lastNote = "skip-same-ws";
            return false;
        }

        auto& tr = m_transitions[pMonitor->m_id];

        bool capturedOld = false;
        bool fp16        = false;

        if (tr.active && tr.newCaptured && tr.scope == cfg.scope) {
            if (captureInFlightTransition(pMonitor, tr, tr.scratchFB, fp16)) {
                std::swap(tr.oldFB, tr.scratchFB);
                capturedOld = true;
            }
        }

        if (!capturedOld)
            capturedOld = captureWorkspace(pMonitor, pOldWorkspace, tr.oldFB, cfg.scope, fp16);

        if (!capturedOld) {
            tr.active = false;
            return false;
        }

        bool reverse = false;
        if (cfg.reverseOnPrev) {
            const auto newNum = pNewWorkspace->numberedID();
            const auto oldNum = pOldWorkspace->numberedID();
            if (newNum.has_value() && oldNum.has_value())
                reverse = (*newNum < *oldNum);
        }

        tr.active      = true;
        tr.reverse     = reverse;
        tr.newCaptured = false;
        tr.fp16        = fp16;
        tr.scope       = cfg.scope;
        tr.cfg         = cfg;
        tr.startTime   = Time::steadyNow();
        tr.oldWS       = pOldWorkspace;
        tr.newWS       = pNewWorkspace;

        ++m_startedCount;
        m_lastNote              = reverse ? "started-reverse" : "started-forward";
        m_suppressWorkspaceAnim = true;
        return true;
    }

    void CTransitionManager::onAfterWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewWorkspace, bool started) {
        m_suppressWorkspaceAnim = false;
        if (!started || !pMonitor)
            return;

        if (pNewWorkspace) {
            if (pNewWorkspace->m_renderOffset)
                pNewWorkspace->m_renderOffset->setValueAndWarp({0.0, 0.0});
            if (pNewWorkspace->m_alpha)
                pNewWorkspace->m_alpha->setValueAndWarp(1.0f);
        }

        if (g_pHyprRenderer)
            g_pHyprRenderer->damageMonitor(pMonitor);
    }

    bool CTransitionManager::onBeforeSpecialWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewSpecial, const STransitionConfig& cfg) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");

        if (!cfg.enabled || cfg.specialEffect == eSpecialEffect::NONE || !*PANIMS || !pMonitor)
            return false;
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return false;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return false;

        auto pOldSpecial = pMonitor->m_activeSpecialWorkspace;
        if (pOldSpecial == pNewSpecial)
            return false;

        auto& tr = m_transitions[pMonitor->m_id];

        if (pNewSpecial != nullptr) {
            // Reveal special workspace: capture on RENDER_PRE once active
            tr.specialActive    = true;
            tr.specialRevealing = true;
            tr.specialCaptured  = false;
            tr.specialEffect    = cfg.specialEffect;
            tr.specialDuration  = std::max(cfg.specialDuration, 0.05f);
            tr.specialAccent    = cfg.specialAccent;
            tr.specialStartTime = Time::steadyNow();
            tr.specialWS        = pNewSpecial;

            ++m_specialStartedCount;
            m_lastNote              = "special-reveal";
            m_suppressWorkspaceAnim = true;
            return true;
        }

        // Hide special workspace: capture outgoing special workspace before Hyprland clears it
        bool fp16 = false;
        if (!captureWorkspace(pMonitor, pOldSpecial, tr.specialFB, eTransitionScope::WINDOWS, fp16)) {
            tr.specialActive = false;
            return false;
        }

        tr.specialActive    = true;
        tr.specialRevealing = false;
        tr.specialCaptured  = true;
        tr.specialFp16      = fp16;
        tr.specialEffect    = cfg.specialEffect;
        tr.specialDuration  = std::max(cfg.specialDuration, 0.05f);
        tr.specialAccent    = cfg.specialAccent;
        tr.specialStartTime = Time::steadyNow();
        tr.specialWS        = pOldSpecial;

        ++m_specialStartedCount;
        m_lastNote              = "special-hide";
        m_suppressWorkspaceAnim = true;
        return true;
    }

    void CTransitionManager::onAfterSpecialWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewSpecial, bool started) {
        m_suppressWorkspaceAnim = false;
        if (!started || !pMonitor)
            return;

        if (pNewSpecial) {
            if (pNewSpecial->m_renderOffset)
                pNewSpecial->m_renderOffset->setValueAndWarp({0.0, 0.0});
            if (pNewSpecial->m_alpha)
                pNewSpecial->m_alpha->setValueAndWarp(1.0f);
            if (pMonitor->m_specialFade)
                pMonitor->m_specialFade->setValueAndWarp(1.0f);
        } else {
            if (pMonitor->m_specialFade)
                pMonitor->m_specialFade->setValueAndWarp(0.0f);
        }

        if (g_pHyprRenderer)
            g_pHyprRenderer->damageMonitor(pMonitor);
    }

    bool CTransitionManager::shouldSkipWorkspaceWindows(PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace) const {
        if (!pMonitor || !pWorkspace || m_capturingSnapshot)
            return false;
        auto it = m_transitions.find(pMonitor->m_id);
        if (it == m_transitions.end())
            return false;
        const auto& tr = it->second;

        if (pWorkspace == pMonitor->m_activeSpecialWorkspace) {
            return tr.specialActive && tr.specialRevealing && tr.specialCaptured;
        }
        return tr.active && tr.newCaptured && tr.scope == eTransitionScope::WINDOWS;
    }

    bool CTransitionManager::shouldSkipWindow(PHLWINDOW pWindow) const {
        if (!pWindow || m_capturingSnapshot)
            return false;
        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor)
            return false;
        auto it = m_transitions.find(pMonitor->m_id);
        if (it == m_transitions.end())
            return false;
        for (const auto& anim : it->second.windowAnims) {
            if (anim.suppressNativeRender && anim.winRef.lock() == pWindow)
                return true;
        }
        return false;
    }

    namespace {
        int openEffectToMode(eWindowOpenEffect eff) {
            switch (eff) {
                case eWindowOpenEffect::WARP_BLOOM: return 1;
                case eWindowOpenEffect::EMBER_IGNITE: return 2;
                case eWindowOpenEffect::HOLO_MATERIALIZE:
                default: return 0;
            }
        }

        int closeEffectToMode(eWindowCloseEffect eff) {
            switch (eff) {
                case eWindowCloseEffect::SINGULARITY_COLLAPSE: return 4;
                case eWindowCloseEffect::PHASE_SHATTER: return 5;
                case eWindowCloseEffect::EMBER_VAPORIZE:
                default: return 3;
            }
        }

        int focusEffectToMode(eWindowFocusEffect eff) {
            return (eff == eWindowFocusEffect::PRISM_SWEEP) ? 1 : 0;
        }

        int fullscreenEffectToMode(eWindowFullscreenEffect eff) {
            return (eff == eWindowFullscreenEffect::PRISM_FLASH) ? 3 : 2;
        }

        int floatEffectToMode(eWindowFloatEffect eff) {
            return (eff == eWindowFloatEffect::PHASE_RING) ? 5 : 4;
        }

        bool isWindowOnVisibleWS(PHLMONITOR pMonitor, PHLWINDOW pWindow) {
            if (!pMonitor || !pWindow || !pWindow->m_workspace)
                return false;
            return (pWindow->m_workspace == pMonitor->m_activeWorkspace) ||
                   (pMonitor->m_activeSpecialWorkspace && pWindow->m_workspace == pMonitor->m_activeSpecialWorkspace);
        }

        bool isWorkspaceTransitionLive(SMonitorTransition& tr, const Time::steady_tp& now) {
            if (!tr.active)
                return false;
            const float totalDur = std::max(tr.cfg.duration, 0.05f);
            if (elapsedSeconds(tr.startTime, now) >= totalDur) {
                tr.active = false;
                return false;
            }
            return true;
        }

        bool hasLifecycleAnimForWindow(const SMonitorTransition& tr, const PHLWINDOW& pWindow, const Time::steady_tp& now) {
            for (const auto& a : tr.windowAnims) {
                if ((a.category == eWindowAnimCategory::OPEN || a.category == eWindowAnimCategory::CLOSE) && a.winRef.lock() == pWindow &&
                    elapsedSeconds(a.startTime, now) < a.duration)
                    return true;
            }
            return false;
        }
    } // namespace

    void CTransitionManager::onWindowOpen(PHLWINDOW pWindow) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        if (!Desktop::View::validMapped(pWindow) || !*PANIMS)
            return;
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return;

        const auto cfg = m_configReader ? m_configReader() : STransitionConfig{};
        if (!cfg.enabled || cfg.windowOpenEffect == eWindowOpenEffect::NONE)
            return;

        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor || !isWindowOnVisibleWS(pMonitor, pWindow))
            return;

        const auto now = Time::steadyNow();
        auto&      tr  = m_transitions[pMonitor->m_id];
        if (isWorkspaceTransitionLive(tr, now))
            return;

        SWindowAnim anim;
        anim.category             = eWindowAnimCategory::OPEN;
        anim.isSnapshot           = true;
        anim.captured             = false;
        anim.suppressNativeRender = true;
        anim.mode                 = openEffectToMode(cfg.windowOpenEffect);
        anim.duration             = std::max(cfg.windowOpenDuration, 0.05f);
        anim.rounding             = pWindow->presentation().rounding();
        anim.accent               = cfg.windowAccent;
        anim.accent2              = cfg.windowAccent2;
        anim.startTime            = now;
        anim.lastGlobalBox        = pWindow->geometricBox(Desktop::View::IGeometric::GEOMETRIC_GOAL);
        anim.winRef               = pWindow;
        anim.wsRef                = pWindow->m_workspace;

        tr.windowAnims.push_back(std::move(anim));
        ++m_winStartedCount;
        m_lastNote = std::string("win-open:") + windowOpenEffectName(cfg.windowOpenEffect);
        g_pHyprRenderer->damageMonitor(pMonitor);
    }

    bool CTransitionManager::onBeforeWindowUnmap(PHLWINDOW pWindow, const STransitionConfig& cfg) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        if (!cfg.enabled || cfg.windowCloseEffect == eWindowCloseEffect::NONE || !*PANIMS)
            return false;
        if (!Desktop::View::validMapped(pWindow) || !g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return false;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return false;

        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor || !isWindowOnVisibleWS(pMonitor, pWindow))
            return false;

        const CBox box = pWindow->getWindowMainSurfaceBox();
        if (box.w < 24.0 || box.h < 24.0)
            return false;

        const auto now = Time::steadyNow();
        auto&      tr  = m_transitions[pMonitor->m_id];
        if (isWorkspaceTransitionLive(tr, now))
            return false;

        // Clear any prior animations bound to this closing window
        for (auto it = tr.windowAnims.begin(); it != tr.windowAnims.end();) {
            if (it->winRef.lock() == pWindow) {
                releaseWindowFB(tr, it->fb);
                it = tr.windowAnims.erase(it);
            } else {
                ++it;
            }
        }

        auto fb   = acquireWindowFB(tr);
        bool fp16 = false;
        if (!captureWindow(pMonitor, pWindow, fb, fp16)) {
            releaseWindowFB(tr, fb);
            return false;
        }

        SWindowAnim anim;
        anim.category             = eWindowAnimCategory::CLOSE;
        anim.isSnapshot           = true;
        anim.captured             = true;
        anim.suppressNativeRender = true;
        anim.fp16                 = fp16;
        anim.mode                 = closeEffectToMode(cfg.windowCloseEffect);
        anim.duration             = std::max(cfg.windowCloseDuration, 0.05f);
        anim.rounding             = pWindow->presentation().rounding();
        anim.accent               = cfg.windowAccent;
        anim.accent2              = cfg.windowAccent2;
        anim.startTime            = now;
        anim.lastGlobalBox        = box;
        anim.winRef               = pWindow;
        anim.wsRef                = pWindow->m_workspace;
        anim.fb                   = std::move(fb);

        tr.windowAnims.push_back(std::move(anim));
        ++m_winStartedCount;
        m_lastNote              = std::string("win-close:") + windowCloseEffectName(cfg.windowCloseEffect);
        m_suppressWindowFadeout = true;
        return true;
    }

    void CTransitionManager::onAfterWindowUnmap(PHLWINDOW pWindow, bool started) {
        m_suppressWindowFadeout = false;
        if (!started || !pWindow)
            return;
        if (auto& a = pWindow->presentation().alpha(Desktop::View::WINDOW_ALPHA_FADE))
            a->setValueAndWarp(0.0f);
        if (auto pMonitor = pWindow->m_monitor.lock(); pMonitor && g_pHyprRenderer)
            g_pHyprRenderer->damageMonitor(pMonitor);
    }

    void CTransitionManager::onBeforeWindowMoveToWorkspace(PHLWINDOW pWindow, PHLWORKSPACE pNewWorkspace, const STransitionConfig& cfg) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        if (!cfg.enabled || cfg.windowMoveWsEffect == eWindowMoveWsEffect::NONE || !*PANIMS)
            return;
        if (!Desktop::View::validMapped(pWindow) || !pNewWorkspace || !pWindow->m_workspace || pWindow->m_workspace == pNewWorkspace)
            return;
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return;

        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor || pWindow->m_workspace != pMonitor->m_activeWorkspace)
            return;

        const CBox box = pWindow->getWindowMainSurfaceBox();
        if (box.w < 24.0 || box.h < 24.0)
            return;

        const auto now = Time::steadyNow();
        auto&      tr  = m_transitions[pMonitor->m_id];
        if (isWorkspaceTransitionLive(tr, now))
            return;

        auto fb   = acquireWindowFB(tr);
        bool fp16 = false;
        if (!captureWindow(pMonitor, pWindow, fb, fp16)) {
            releaseWindowFB(tr, fb);
            return;
        }

        SWindowAnim anim;
        anim.category             = eWindowAnimCategory::MOVE_WS;
        anim.isSnapshot           = true;
        anim.captured             = true;
        anim.suppressNativeRender = false;
        anim.fp16                 = fp16;
        anim.mode                 = 6; // portal-eject
        anim.duration             = std::max(cfg.windowMoveWsDuration, 0.05f);
        anim.rounding             = pWindow->presentation().rounding();
        anim.accent               = cfg.windowAccent;
        anim.accent2              = cfg.windowAccent2;
        anim.startTime            = now;
        anim.lastGlobalBox        = box;
        anim.winRef               = pWindow;
        anim.wsRef                = pWindow->m_workspace;
        anim.fb                   = std::move(fb);

        tr.windowAnims.push_back(std::move(anim));
        ++m_winStartedCount;
        m_lastNote = std::string("win-move-ws:") + windowMoveWsEffectName(cfg.windowMoveWsEffect);
        g_pHyprRenderer->damageMonitor(pMonitor);
    }

    void CTransitionManager::onWindowFocus(PHLWINDOW pWindow) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        if (!Desktop::View::validMapped(pWindow)) {
            m_lastFocusedWin.reset();
            return;
        }
        auto prev        = m_lastFocusedWin.lock();
        m_lastFocusedWin = pWindow;
        if (prev == pWindow || !*PANIMS)
            return;
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return;

        const auto cfg = m_configReader ? m_configReader() : STransitionConfig{};
        if (!cfg.enabled || cfg.windowFocusEffect == eWindowFocusEffect::NONE)
            return;

        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor || !isWindowOnVisibleWS(pMonitor, pWindow))
            return;

        const auto now = Time::steadyNow();
        auto&      tr  = m_transitions[pMonitor->m_id];
        if (isWorkspaceTransitionLive(tr, now))
            return;

        // Avoid double-firing a focus halo on a window actively playing its OPEN/CLOSE animation
        if (hasLifecycleAnimForWindow(tr, pWindow, now))
            return;

        // Replace any existing FOCUS overlay on this monitor so fast switching stays crisp
        std::erase_if(tr.windowAnims, [](const SWindowAnim& a) { return a.category == eWindowAnimCategory::FOCUS; });

        SWindowAnim anim;
        anim.category             = eWindowAnimCategory::FOCUS;
        anim.isSnapshot           = false;
        anim.captured             = true;
        anim.suppressNativeRender = false;
        anim.mode                 = focusEffectToMode(cfg.windowFocusEffect);
        anim.flag                 = true;
        anim.duration             = std::max(cfg.windowFocusDuration, 0.05f);
        anim.rounding             = pWindow->presentation().rounding();
        anim.accent               = cfg.windowAccent;
        anim.accent2              = cfg.windowAccent2;
        anim.startTime            = now;
        anim.lastGlobalBox        = pWindow->getWindowMainSurfaceBox();
        anim.winRef               = pWindow;
        anim.wsRef                = pWindow->m_workspace;

        tr.windowAnims.push_back(std::move(anim));
        ++m_winStartedCount;
        m_lastNote = std::string("win-focus:") + windowFocusEffectName(cfg.windowFocusEffect);
        g_pHyprRenderer->damageMonitor(pMonitor);
    }

    void CTransitionManager::onWindowFullscreen(PHLWINDOW pWindow) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        if (!Desktop::View::validMapped(pWindow) || !*PANIMS)
            return;
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return;

        const auto cfg = m_configReader ? m_configReader() : STransitionConfig{};
        if (!cfg.enabled || cfg.windowFullscreenEffect == eWindowFullscreenEffect::NONE)
            return;

        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor || !isWindowOnVisibleWS(pMonitor, pWindow))
            return;

        const auto now = Time::steadyNow();
        auto&      tr  = m_transitions[pMonitor->m_id];
        // Avoid spurious fullscreen events emitted during window map or unmap/close
        if (hasLifecycleAnimForWindow(tr, pWindow, now))
            return;

        std::erase_if(tr.windowAnims, [&](const SWindowAnim& a) { return a.category == eWindowAnimCategory::FULLSCREEN && a.winRef.lock() == pWindow; });

        const bool isFs = Fullscreen::controller() ? Fullscreen::controller()->isFullscreen(pWindow) : false;

        SWindowAnim anim;
        anim.category             = eWindowAnimCategory::FULLSCREEN;
        anim.isSnapshot           = false;
        anim.captured             = true;
        anim.suppressNativeRender = false;
        anim.mode                 = fullscreenEffectToMode(cfg.windowFullscreenEffect);
        anim.flag                 = isFs;
        anim.duration             = std::max(cfg.windowFullscreenDuration, 0.05f);
        anim.rounding             = pWindow->presentation().rounding();
        anim.accent               = cfg.windowAccent;
        anim.accent2              = cfg.windowAccent2;
        anim.startTime            = now;
        anim.lastGlobalBox        = pWindow->getWindowMainSurfaceBox();
        anim.winRef               = pWindow;
        anim.wsRef                = pWindow->m_workspace;

        tr.windowAnims.push_back(std::move(anim));
        ++m_winStartedCount;
        m_lastNote = std::string("win-fullscreen:") + windowFullscreenEffectName(cfg.windowFullscreenEffect) + (isFs ? ":on" : ":off");
        g_pHyprRenderer->damageMonitor(pMonitor);
    }

    void CTransitionManager::onWindowFloat(PHLWINDOW pWindow) {
        static auto PANIMS = CConfigValue<Hyprlang::INT>("animations:enabled");
        if (!Desktop::View::validMapped(pWindow) || !*PANIMS)
            return;
        if (!g_pHyprRenderer || g_pHyprRenderer->type() != Render::IHyprRenderer::RT_GL)
            return;
        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
            return;

        const auto cfg = m_configReader ? m_configReader() : STransitionConfig{};
        if (!cfg.enabled || cfg.windowFloatEffect == eWindowFloatEffect::NONE)
            return;

        auto pMonitor = pWindow->m_monitor.lock();
        if (!pMonitor || !isWindowOnVisibleWS(pMonitor, pWindow))
            return;

        const auto now = Time::steadyNow();
        auto&      tr  = m_transitions[pMonitor->m_id];
        if (hasLifecycleAnimForWindow(tr, pWindow, now))
            return;

        std::erase_if(tr.windowAnims, [&](const SWindowAnim& a) { return a.category == eWindowAnimCategory::FLOAT && a.winRef.lock() == pWindow; });

        const bool isFloat = pWindow->isFloating();

        SWindowAnim anim;
        anim.category             = eWindowAnimCategory::FLOAT;
        anim.isSnapshot           = false;
        anim.captured             = true;
        anim.suppressNativeRender = false;
        anim.mode                 = floatEffectToMode(cfg.windowFloatEffect);
        anim.flag                 = isFloat;
        anim.duration             = std::max(cfg.windowFloatDuration, 0.05f);
        anim.rounding             = pWindow->presentation().rounding();
        anim.accent               = cfg.windowAccent;
        anim.accent2              = cfg.windowAccent2;
        anim.startTime            = now;
        anim.lastGlobalBox        = pWindow->getWindowMainSurfaceBox();
        anim.winRef               = pWindow;
        anim.wsRef                = pWindow->m_workspace;

        tr.windowAnims.push_back(std::move(anim));
        ++m_winStartedCount;
        m_lastNote = std::string("win-float:") + windowFloatEffectName(cfg.windowFloatEffect) + (isFloat ? ":float" : ":tile");
        g_pHyprRenderer->damageMonitor(pMonitor);
    }

    bool CTransitionManager::matchesFlameLayer(const std::string& ns, const std::string& pattern) {
        if (ns.empty() || pattern.empty())
            return false;
        if (pattern != m_cachedLayerRegexStr) {
            m_cachedLayerRegexStr = pattern;
            try {
                m_cachedLayerRegex      = std::regex(pattern, std::regex::ECMAScript | std::regex::optimize);
                m_cachedLayerRegexValid = true;
            } catch (const std::regex_error&) {
                m_cachedLayerRegex.reset();
                m_cachedLayerRegexValid = false;
            }
        }
        if (!m_cachedLayerRegexValid || !m_cachedLayerRegex.has_value())
            return false;
        try {
            return std::regex_search(ns, *m_cachedLayerRegex);
        } catch (const std::regex_error&) {
            return false;
        }
    }

    void CTransitionManager::emitFlameWrapPass(Render::CRenderContext& ctx, PHLMONITOR pMonitor, SMonitorTransition& tr, const CBox& globalBox, float opacity,
                                               SP<Render::ITexture> maskTex, const SFlameWrapConfig& flameCfg, const Time::steady_tp& now) {
        if (!pMonitor || opacity <= 0.005f || globalBox.w <= 16.0 || globalBox.h <= 16.0)
            return;

        const bool coversMonitor = (globalBox.w >= pMonitor->m_size.x - 2.0 && globalBox.h >= pMonitor->m_size.y - 2.0);
        if (coversMonitor)
            return;

        const double localX = globalBox.x - pMonitor->m_position.x;
        const double localY = globalBox.y - pMonitor->m_position.y;
        const double scale  = std::max<double>(pMonitor->m_scale, 1.0);

        const double padTop   = static_cast<double>(std::max(flameCfg.height * 0.75f, flameCfg.spread * 2.2f) + flameCfg.turbulenceReach * 1.5f + 16.0f);
        const double padSides = static_cast<double>(flameCfg.spread * 2.2f + flameCfg.turbulenceReach * 1.2f + 14.0f);

        const double bx0 = std::max(0.0, localX - padSides);
        const double by0 = std::max(0.0, localY - padTop);
        const double bx1 = std::min(pMonitor->m_size.x, localX + globalBox.w + padSides);
        const double by1 = std::min(pMonitor->m_size.y, localY + globalBox.h + padSides);
        if (bx1 <= bx0 || by1 <= by0)
            return;

        CBox localBounds{bx0, by0, bx1 - bx0, by1 - by0};

        CTransitionPassElement::SData data;
        data.kind           = ePassKind::WINDOW_FLAME_WRAP;
        data.shader         = &m_shader;
        data.windowPixelBox = CBox{localX * scale, localY * scale, globalBox.w * scale, globalBox.h * scale};
        data.logicalBounds  = localBounds;
        data.flameCfg       = flameCfg;
        data.flameOpacity   = std::clamp(opacity, 0.0f, 1.0f);
        data.maskTex        = std::move(maskTex);
        data.timeSec        = elapsedSeconds(m_epoch, now);

        tr.lastFlameGlobalBoxes.push_back(CBox{
            pMonitor->m_position.x + localBounds.x,
            pMonitor->m_position.y + localBounds.y,
            localBounds.w,
            localBounds.h,
        });
        ++m_flameDrawnFrames;
        g_pHyprRenderer->addPassElement(ctx, makeUnique<CTransitionPassElement>(std::move(data)));
    }

    void CTransitionManager::onRenderStage(Event::SRenderStageEvent event) {
        if (m_capturingSnapshot || !event.monitor)
            return;

        auto       pMonitor = event.monitor;
        const auto now      = Time::steadyNow();
        const auto liveCfg  = m_configReader ? m_configReader() : STransitionConfig{};

        if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked()) {
            auto it = m_transitions.find(pMonitor->m_id);
            if (it != m_transitions.end()) {
                it->second.active        = false;
                it->second.specialActive = false;
                for (auto& a : it->second.windowAnims)
                    releaseWindowFB(it->second, a.fb);
                it->second.windowAnims.clear();
                it->second.lastFlameGlobalBoxes.clear();
            }
            return;
        }

        auto       it        = m_transitions.find(pMonitor->m_id);
        const bool hasEntry  = (it != m_transitions.end());
        const bool wantFlame = liveCfg.enabled && liveCfg.windowEffect == eWindowEffect::FLAME_WRAP && liveCfg.flameTarget != eFlameTarget::NONE &&
                               pMonitor->m_dpmsStatus && g_pHyprRenderer && g_pHyprRenderer->type() == Render::IHyprRenderer::RT_GL;

        if (!hasEntry && !wantFlame)
            return;

        auto& tr = m_transitions[pMonitor->m_id];

        // 1. RENDER_PRE: advance timers & capture pending snapshots
        if (event.stage == RENDER_PRE) {
            tr.lastFlameGlobalBoxes.clear();

            if (tr.active) {
                const float elapsed  = elapsedSeconds(tr.startTime, now);
                const float totalDur = std::max(tr.cfg.duration, 0.05f);
                if (elapsed >= totalDur) {
                    tr.active = false;
                    if (g_pHyprRenderer)
                        g_pHyprRenderer->damageMonitor(pMonitor);
                } else if (!tr.newCaptured || tr.cfg.liveNew) {
                    auto pNewWS = tr.newWS.lock();
                    if (!pNewWS)
                        pNewWS = pMonitor->m_activeWorkspace;
                    if (pNewWS && captureWorkspace(pMonitor, pNewWS, tr.newFB, tr.scope, tr.fp16)) {
                        tr.newCaptured = true;
                    } else if (!tr.newCaptured) {
                        tr.active = false;
                    }
                }
            }

            if (tr.specialActive) {
                const float spElapsed = elapsedSeconds(tr.specialStartTime, now);
                if (spElapsed >= tr.specialDuration) {
                    tr.specialActive = false;
                    if (g_pHyprRenderer)
                        g_pHyprRenderer->damageMonitor(pMonitor);
                } else if (tr.specialRevealing && !tr.specialCaptured) {
                    auto pSpWS = tr.specialWS.lock();
                    if (!pSpWS)
                        pSpWS = pMonitor->m_activeSpecialWorkspace;
                    if (pSpWS && captureWorkspace(pMonitor, pSpWS, tr.specialFB, eTransitionScope::WINDOWS, tr.specialFp16)) {
                        tr.specialCaptured = true;
                    } else {
                        tr.specialActive = false;
                    }
                }
            }

            // Advance & capture pending window action animations
            bool anyWinExpired = false;
            for (auto itAnim = tr.windowAnims.begin(); itAnim != tr.windowAnims.end();) {
                auto& anim = *itAnim;
                if (anim.isSnapshot && !anim.captured) {
                    auto win = anim.winRef.lock();
                    if (!Desktop::View::validMapped(win) || win->m_monitor.lock() != pMonitor) {
                        releaseWindowFB(tr, anim.fb);
                        itAnim        = tr.windowAnims.erase(itAnim);
                        anyWinExpired = true;
                        continue;
                    }

                    // Snap built-in popin/fade to goal so our capture is razor-sharp at full final geometry
                    win->finishAnimation();
                    if (auto& a = win->presentation().alpha(Desktop::View::WINDOW_ALPHA_FADE))
                        a->setValueAndWarp(1.0f);

                    const CBox box = win->getWindowMainSurfaceBox();
                    if (box.w < 24.0 || box.h < 24.0) {
                        releaseWindowFB(tr, anim.fb);
                        itAnim        = tr.windowAnims.erase(itAnim);
                        anyWinExpired = true;
                        continue;
                    }

                    anim.fb = acquireWindowFB(tr);
                    if (captureWindow(pMonitor, win, anim.fb, anim.fp16)) {
                        anim.captured      = true;
                        anim.startTime     = now;
                        anim.lastGlobalBox = box;
                        anim.rounding      = win->presentation().rounding();
                        ++itAnim;
                    } else {
                        releaseWindowFB(tr, anim.fb);
                        itAnim        = tr.windowAnims.erase(itAnim);
                        anyWinExpired = true;
                    }
                    continue;
                }

                const float wElapsed = elapsedSeconds(anim.startTime, now);
                if (wElapsed >= anim.duration) {
                    releaseWindowFB(tr, anim.fb);
                    itAnim        = tr.windowAnims.erase(itAnim);
                    anyWinExpired = true;
                    continue;
                }
                ++itAnim;
            }
            if (anyWinExpired && g_pHyprRenderer)
                g_pHyprRenderer->damageMonitor(pMonitor);
            return;
        }

        // 2. Inject custom pass elements during RENDER_POST_WINDOWS / RENDER_LAST_MOMENT
        if (event.context.has_value()) {
            auto& ctx = event.context->get();
            if (ctx.m_mode == Render::RENDER_MODE_NORMAL) {
                const bool wantWindowFlame = wantFlame && (liveCfg.flameTarget == eFlameTarget::WINDOW || liveCfg.flameTarget == eFlameTarget::BOTH);
                const bool wantLayerFlame  = wantFlame && (liveCfg.flameTarget == eFlameTarget::LAYER || liveCfg.flameTarget == eFlameTarget::BOTH);

                // 2a. Focused Window Flame Wrap (at RENDER_POST_WINDOWS)
                if (event.stage == RENDER_POST_WINDOWS && wantWindowFlame && !tr.active) {
                    if (auto focus = Desktop::focusState()) {
                        auto win = focus->window();
                        if (Desktop::View::validMapped(win) && win->m_monitor.lock() == pMonitor) {
                            const bool onVisibleWS = (win->m_workspace == pMonitor->m_activeWorkspace) ||
                                                     (pMonitor->m_activeSpecialWorkspace && win->m_workspace == pMonitor->m_activeSpecialWorkspace);
                            const bool hiddenBySpecialDissolve = tr.specialActive && (win->m_workspace == pMonitor->m_activeSpecialWorkspace);
                            if (onVisibleWS && !hiddenBySpecialDissolve) {
                                emitFlameWrapPass(ctx, pMonitor, tr, win->getWindowMainSurfaceBox(), 1.0f, nullptr, liveCfg.flame, now);
                            }
                        }
                    }
                }

                // 2b. Workspace switch transition
                if (tr.active && tr.newCaptured) {
                    const eRenderStage injectStage = (tr.scope == eTransitionScope::FULL) ? RENDER_LAST_MOMENT : RENDER_POST_WINDOWS;
                    if (event.stage == injectStage) {
                        const float elapsed = elapsedSeconds(tr.startTime, now);

                        CTransitionPassElement::SData data;
                        data.kind         = ePassKind::WORKSPACE_TRANSITION;
                        data.shader       = &m_shader;
                        data.oldFB        = tr.oldFB;
                        data.newFB        = tr.newFB;
                        data.frame        = evaluateTransition(tr.cfg, elapsed, tr.reverse);
                        data.opaqueOutput = (tr.scope != eTransitionScope::WINDOWS);
                        data.fp16         = tr.fp16;

                        ++m_drawnFrames;
                        g_pHyprRenderer->addPassElement(ctx, makeUnique<CTransitionPassElement>(std::move(data)));
                    }
                }

                // 2c. Special workspace reveal / hide transition
                if (event.stage == RENDER_POST_WINDOWS && tr.specialActive && tr.specialCaptured) {
                    const float spElapsed = elapsedSeconds(tr.specialStartTime, now);
                    const float progress  = clamp01(spElapsed / std::max(tr.specialDuration, 0.05f));

                    CTransitionPassElement::SData data;
                    data.kind                   = ePassKind::SPECIAL_TRANSITION;
                    data.shader                 = &m_shader;
                    data.newFB                  = tr.specialFB;
                    data.specialFrame.effect    = tr.specialEffect;
                    data.specialFrame.accent    = tr.specialAccent;
                    data.specialFrame.progress  = progress;
                    data.specialFrame.timeSec   = elapsedSeconds(m_epoch, now);
                    data.specialFrame.revealing = tr.specialRevealing;
                    data.fp16                   = tr.specialFp16;

                    ++m_specialDrawnFrames;
                    g_pHyprRenderer->addPassElement(ctx, makeUnique<CTransitionPassElement>(std::move(data)));
                }

                // 2c-bis. Window management action transitions & reactive overlays
                if (event.stage == RENDER_POST_WINDOWS && !tr.active && !tr.windowAnims.empty()) {
                    const double scale   = std::max<double>(pMonitor->m_scale, 1.0);
                    const float  timeSec = elapsedSeconds(m_epoch, now);

                    for (auto& anim : tr.windowAnims) {
                        if (!anim.captured)
                            continue;

                        // Check workspace visibility for workspace-scoped departures
                        if (auto ws = anim.wsRef.lock()) {
                            const bool wsVisible = (ws == pMonitor->m_activeWorkspace) ||
                                                   (pMonitor->m_activeSpecialWorkspace && ws == pMonitor->m_activeSpecialWorkspace);
                            if (!wsVisible)
                                continue;
                        }

                        // Reactive overlays track live animating window geometry each frame
                        if (!anim.isSnapshot) {
                            if (auto win = anim.winRef.lock(); Desktop::View::validMapped(win) && win->m_monitor.lock() == pMonitor) {
                                anim.lastGlobalBox = win->getWindowMainSurfaceBox();
                                anim.rounding      = win->presentation().rounding();
                            }
                        }

                        const CBox& gBox = anim.lastGlobalBox;
                        if (gBox.w <= 4.0 || gBox.h <= 4.0)
                            continue;

                        const double localX = gBox.x - pMonitor->m_position.x;
                        const double localY = gBox.y - pMonitor->m_position.y;
                        const float  prog   = clamp01(elapsedSeconds(anim.startTime, now) / std::max(anim.duration, 0.05f));

                        const double pad = anim.isSnapshot ? 240.0 : 96.0;
                        const double bx0 = std::max(0.0, localX - pad);
                        const double by0 = std::max(0.0, localY - pad);
                        const double bx1 = std::min(pMonitor->m_size.x, localX + gBox.w + pad);
                        const double by1 = std::min(pMonitor->m_size.y, localY + gBox.h + pad);
                        if (bx1 <= bx0 || by1 <= by0)
                            continue;

                        CTransitionPassElement::SData data;
                        data.shader         = &m_shader;
                        data.windowPixelBox = CBox{localX * scale, localY * scale, gBox.w * scale, gBox.h * scale};
                        data.logicalBounds  = CBox{bx0, by0, bx1 - bx0, by1 - by0};
                        data.fp16           = anim.fp16;

                        if (anim.isSnapshot) {
                            data.kind                  = ePassKind::WINDOW_SNAPSHOT;
                            data.newFB                 = anim.fb;
                            data.winSnapFrame.mode     = anim.mode;
                            data.winSnapFrame.progress = prog;
                            data.winSnapFrame.timeSec  = timeSec;
                            data.winSnapFrame.rounding = static_cast<float>(anim.rounding * scale);
                            data.winSnapFrame.accent   = anim.accent;
                            data.winSnapFrame.accent2  = anim.accent2;
                        } else {
                            data.kind                   = ePassKind::WINDOW_REACTIVE;
                            data.winReactFrame.mode     = anim.mode;
                            data.winReactFrame.progress = prog;
                            data.winReactFrame.timeSec  = timeSec;
                            data.winReactFrame.rounding = static_cast<float>(anim.rounding * scale);
                            data.winReactFrame.flag     = anim.flag;
                            data.winReactFrame.accent   = anim.accent;
                            data.winReactFrame.accent2  = anim.accent2;
                        }

                        ++m_winDrawnFrames;
                        g_pHyprRenderer->addPassElement(ctx, makeUnique<CTransitionPassElement>(std::move(data)));
                    }
                }

                // 2d. Notification / Overlay Layer Surface Flame Wrap (at RENDER_LAST_MOMENT, after top & overlay layers!)
                if (event.stage == RENDER_LAST_MOMENT && wantLayerFlame && !(tr.active && tr.scope == eTransitionScope::FULL)) {
                    for (const auto& layerVec : pMonitor->m_layerSurfaceLayers) {
                        for (const auto& lsRef : layerVec) {
                            auto ls = lsRef.lock();
                            if (!Desktop::View::validMapped(ls) || ls->isHiddenByFullscreen(pMonitor))
                                continue;
                            if (!matchesFlameLayer(ls->m_namespace, liveCfg.flameLayerRegex))
                                continue;

                            float layerAlpha = 1.0f;
                            if (const auto& aVar = ls->alpha().get(Desktop::View::LS_ALPHA_FADE))
                                layerAlpha = aVar->value();
                            if (layerAlpha <= 0.01f)
                                continue;

                            SP<Render::ITexture> layerTex;
                            if (auto res = ls->resource()) {
                                if (res->m_current.texture && res->m_current.texture->m_texID != 0 && res->m_current.texture->m_type != Render::TEXTURE_EXTERNAL)
                                    layerTex = res->m_current.texture;
                            }

                            CBox box = ls->logicalBox().value_or(CBox{
                                pMonitor->m_position.x + ls->m_geometry.x,
                                pMonitor->m_position.y + ls->m_geometry.y,
                                ls->m_geometry.w,
                                ls->m_geometry.h,
                            });
                            emitFlameWrapPass(ctx, pMonitor, tr, box, layerAlpha, std::move(layerTex), liveCfg.flame, now);
                        }
                    }
                }
            }
        }

        // 3. RENDER_POST: drive next frame for active animations (zero idle damage when no notification/transition is active)
        if (event.stage == RENDER_POST) {
            bool needFullDamage = false;
            if (tr.active) {
                const float elapsed  = elapsedSeconds(tr.startTime, now);
                const float totalDur = std::max(tr.cfg.duration, 0.05f);
                if (elapsed >= totalDur)
                    tr.active = false;
                needFullDamage = true;
            }
            if (tr.specialActive) {
                const float spElapsed = elapsedSeconds(tr.specialStartTime, now);
                if (spElapsed >= tr.specialDuration)
                    tr.specialActive = false;
                needFullDamage = true;
            }
            if (!tr.windowAnims.empty()) {
                for (auto itAnim = tr.windowAnims.begin(); itAnim != tr.windowAnims.end();) {
                    if (itAnim->captured && elapsedSeconds(itAnim->startTime, now) >= itAnim->duration) {
                        releaseWindowFB(tr, itAnim->fb);
                        itAnim = tr.windowAnims.erase(itAnim);
                    } else {
                        ++itAnim;
                    }
                }
                needFullDamage = true;
            }

            if (needFullDamage && g_pHyprRenderer) {
                g_pHyprRenderer->damageMonitor(pMonitor);
            } else if (!tr.lastFlameGlobalBoxes.empty() && pMonitor->m_dpmsStatus && g_pHyprRenderer) {
                for (const auto& box : tr.lastFlameGlobalBoxes)
                    g_pHyprRenderer->damageBox(box);
            }
        }
    }

    std::string CTransitionManager::statusSummary(const STransitionConfig& cfg) const {
        size_t activeWs  = 0;
        size_t activeSp  = 0;
        size_t activeWin = 0;
        for (const auto& [id, tr] : m_transitions) {
            if (tr.active)
                ++activeWs;
            if (tr.specialActive)
                ++activeSp;
            activeWin += tr.windowAnims.size();
        }
        return std::format(
            "enabled={} effect={} scope={} duration={:.2f}s special_effect={} special_duration={:.2f}s "
            "win_open={} win_close={} win_focus={} win_fullscreen={} win_float={} win_move_ws={} "
            "window_effect={} flame_target={} flame_layer_regex={} "
            "active_ws={} active_special={} active_win={} ws_started={} ws_frames={} special_started={} special_frames={} win_started={} win_frames={} flame_frames={} last={}",
            cfg.enabled, effectName(cfg.effect), scopeName(cfg.scope), cfg.duration, specialEffectName(cfg.specialEffect), cfg.specialDuration,
            windowOpenEffectName(cfg.windowOpenEffect), windowCloseEffectName(cfg.windowCloseEffect), windowFocusEffectName(cfg.windowFocusEffect),
            windowFullscreenEffectName(cfg.windowFullscreenEffect), windowFloatEffectName(cfg.windowFloatEffect), windowMoveWsEffectName(cfg.windowMoveWsEffect),
            windowEffectName(cfg.windowEffect), flameTargetName(cfg.flameTarget), cfg.flameLayerRegex, activeWs, activeSp, activeWin, m_startedCount, m_drawnFrames,
            m_specialStartedCount, m_specialDrawnFrames, m_winStartedCount, m_winDrawnFrames, m_flameDrawnFrames, m_lastNote);
    }

} // namespace HyprTransitions
