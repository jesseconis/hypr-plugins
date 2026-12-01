#pragma once

#include "TransitionShader.hpp"
#include "TransitionTypes.hpp"

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/helpers/signal/Signal.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprland/src/render/Framebuffer.hpp>
#include <hyprland/src/render/WindowRenderPresentation.hpp>
#include <hyprland/src/render/scene/SceneSelection.hpp>
#include <hyprland/src/render/types.hpp>

#include <functional>
#include <optional>
#include <regex>
#include <unordered_map>
#include <vector>

namespace Render {
    class IHyprRenderer;
    class CRenderContext;
}

namespace HyprTransitions {

    using TRenderWorkspaceSceneFn    = void (*)(Render::IHyprRenderer*, Render::CRenderContext&, PHLWORKSPACE, const Time::steady_tp&, Render::eSceneMode);
    using TRenderMonitorBackgroundFn = void (*)(Render::IHyprRenderer*, Render::CRenderContext&, PHLMONITOR, const Time::steady_tp&, PHLWORKSPACE, Render::eSceneMode);
    using TRenderWindowFn            = void (*)(Render::IHyprRenderer*, Render::CRenderContext&, PHLWINDOW, PHLMONITOR, const Render::SWindowRenderPresentation&,
                                     const Time::steady_tp&, bool, Render::eRenderPassMode, bool, bool);
    using TConfigReaderFn            = std::function<STransitionConfig()>;

    enum class eWindowAnimCategory : uint8_t {
        OPEN = 0,
        CLOSE,
        MOVE_WS,
        FOCUS,
        FULLSCREEN,
        FLOAT,
    };

    struct SWindowAnim {
        eWindowAnimCategory      category             = eWindowAnimCategory::OPEN;
        bool                     isSnapshot           = false;
        bool                     captured             = false;
        bool                     suppressNativeRender = false;
        bool                     fp16                 = false;
        int                      mode                 = 0;
        bool                     flag                 = true;
        float                    duration             = 0.30f;
        float                    rounding             = 16.0f;
        SColorRGB                accent               = {0.6549f, 0.5451f, 0.9804f};
        SColorRGB                accent2              = {0.2196f, 0.7412f, 0.9725f};
        Time::steady_tp          startTime;
        CBox                     lastGlobalBox;
        PHLWINDOWREF             winRef;
        PHLWORKSPACEREF          wsRef;
        SP<Render::IFramebuffer> fb;
    };

    struct SMonitorTransition {
        // Workspace switch transition
        bool                     active      = false;
        bool                     reverse     = false;
        bool                     newCaptured = false;
        bool                     fp16        = false;
        eTransitionScope         scope       = eTransitionScope::WINDOWS;
        STransitionConfig        cfg;
        Time::steady_tp          startTime;
        PHLWORKSPACEREF          oldWS;
        PHLWORKSPACEREF          newWS;
        SP<Render::IFramebuffer> oldFB;
        SP<Render::IFramebuffer> newFB;
        SP<Render::IFramebuffer> scratchFB;

        // Special workspace reveal / hide transition
        bool                     specialActive    = false;
        bool                     specialRevealing = true;
        bool                     specialCaptured  = false;
        bool                     specialFp16      = false;
        eSpecialEffect           specialEffect    = eSpecialEffect::PARTICLE_SCROLL;
        float                    specialDuration  = 0.50f;
        SColorRGB                specialAccent    = {0.6549f, 0.5451f, 0.9804f};
        Time::steady_tp          specialStartTime;
        PHLWORKSPACEREF          specialWS;
        SP<Render::IFramebuffer> specialFB;

        // Active window action animations + reusable FBO pool
        std::vector<SWindowAnim>              windowAnims;
        std::vector<SP<Render::IFramebuffer>> winFbPool;

        // Flame Wrap tracking (layer surfaces &/or focused window)
        std::vector<CBox>        lastFlameGlobalBoxes;
    };

    class CTransitionManager {
      public:
        CTransitionManager()  = default;
        ~CTransitionManager() = default;

        void init(TRenderWorkspaceSceneFn renderWorkspaceFn, TRenderMonitorBackgroundFn renderMonitorBackgroundFn, TRenderWindowFn renderWindowFn,
                  TConfigReaderFn configReader);
        void shutdown();

        bool onBeforeWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewWorkspace, const STransitionConfig& cfg);
        void onAfterWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewWorkspace, bool started);

        bool onBeforeSpecialWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewSpecial, const STransitionConfig& cfg);
        void onAfterSpecialWorkspaceChange(PHLMONITOR pMonitor, PHLWORKSPACE pNewSpecial, bool started);

        bool onBeforeWindowUnmap(PHLWINDOW pWindow, const STransitionConfig& cfg);
        void onAfterWindowUnmap(PHLWINDOW pWindow, bool started);
        void onBeforeWindowMoveToWorkspace(PHLWINDOW pWindow, PHLWORKSPACE pNewWorkspace, const STransitionConfig& cfg);

        bool shouldSuppressWorkspaceAnim() const {
            return m_suppressWorkspaceAnim;
        }

        bool shouldSuppressWindowFadeout() const {
            return m_suppressWindowFadeout;
        }

        bool isCapturingSnapshot() const {
            return m_capturingSnapshot;
        }

        bool        shouldSkipWorkspaceWindows(PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace) const;
        bool        shouldSkipWindow(PHLWINDOW pWindow) const;
        std::string statusSummary(const STransitionConfig& cfg) const;

      private:
        void onRenderStage(Event::SRenderStageEvent event);
        void onMonitorDestroyed(PHLMONITOR pMonitor);
        void onWindowOpen(PHLWINDOW pWindow);
        void onWindowFocus(PHLWINDOW pWindow);
        void onWindowFullscreen(PHLWINDOW pWindow);
        void onWindowFloat(PHLWINDOW pWindow);

        SP<Render::IFramebuffer> acquireWindowFB(SMonitorTransition& tr);
        void                     releaseWindowFB(SMonitorTransition& tr, SP<Render::IFramebuffer>& fb);

        bool ensureFramebuffer(PHLMONITOR pMonitor, SP<Render::IFramebuffer>& fb, const char* name, bool& outFp16);
        bool captureWorkspace(PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace, SP<Render::IFramebuffer>& fb, eTransitionScope scope, bool& outFp16);
        bool captureWindow(PHLMONITOR pMonitor, PHLWINDOW pWindow, SP<Render::IFramebuffer>& fb, bool& outFp16);
        bool captureInFlightTransition(PHLMONITOR pMonitor, SMonitorTransition& tr, SP<Render::IFramebuffer>& dstFB, bool& outFp16);
        bool matchesFlameLayer(const std::string& ns, const std::string& pattern);
        void emitFlameWrapPass(Render::CRenderContext& ctx, PHLMONITOR pMonitor, SMonitorTransition& tr, const CBox& globalBox, float opacity,
                               SP<Render::ITexture> maskTex, const SFlameWrapConfig& flameCfg, const Time::steady_tp& now);

        CTransitionShader                                 m_shader;
        std::unordered_map<MONITORID, SMonitorTransition> m_transitions;

        CHyprSignalListener                               m_renderStageListener;
        CHyprSignalListener                               m_monitorDestroyListener;
        CHyprSignalListener                               m_monitorRemovedListener;
        CHyprSignalListener                               m_windowOpenListener;
        CHyprSignalListener                               m_windowActiveListener;
        CHyprSignalListener                               m_windowFullscreenListener;
        CHyprSignalListener                               m_windowFloatListener;

        PHLWINDOWREF                                      m_lastFocusedWin;
        Time::steady_tp                                   m_epoch;
        bool                                              m_capturingSnapshot     = false;
        bool                                              m_suppressWorkspaceAnim = false;
        bool                                              m_suppressWindowFadeout = false;
        TRenderWorkspaceSceneFn                           m_renderWorkspaceFn     = nullptr;
        TRenderMonitorBackgroundFn                        m_renderMonitorBgFn     = nullptr;
        TRenderWindowFn                                   m_renderWindowFn        = nullptr;
        TConfigReaderFn                                   m_configReader;

        std::string                                       m_cachedLayerRegexStr;
        std::optional<std::regex>                         m_cachedLayerRegex;
        bool                                              m_cachedLayerRegexValid = false;

        uint64_t                                          m_hookCalls             = 0;
        uint64_t                                          m_startedCount          = 0;
        uint64_t                                          m_drawnFrames           = 0;
        uint64_t                                          m_specialStartedCount   = 0;
        uint64_t                                          m_specialDrawnFrames    = 0;
        uint64_t                                          m_winStartedCount       = 0;
        uint64_t                                          m_winDrawnFrames        = 0;
        uint64_t                                          m_flameDrawnFrames      = 0;
        std::string                                       m_lastNote              = "idle";
    };

} // namespace HyprTransitions
