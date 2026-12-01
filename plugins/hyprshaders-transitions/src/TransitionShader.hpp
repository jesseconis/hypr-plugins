#pragma once

#include "TransitionTypes.hpp"
#include <GLES3/gl32.h>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <cstdint>

namespace HyprTransitions {

    struct SBlurScratch {
        GLuint fboA   = 0;
        GLuint texA   = 0;
        GLuint fboB   = 0;
        GLuint texB   = 0;
        int    width  = 0;
        int    height = 0;
        bool   isFp16 = false;

        void   ensure(int w, int h, bool fp16);
        void   destroy();
    };

    class CTransitionShader {
      public:
        CTransitionShader() = default;
        ~CTransitionShader();

        CTransitionShader(const CTransitionShader&)            = delete;
        CTransitionShader& operator=(const CTransitionShader&) = delete;

        bool init();
        void destroy();
        bool isValid() const {
            return m_initialized;
        }

        // Workspace transitions (Zoom Through, Zoom Out, Bend, Chromatic Portal)
        void draw(GLuint oldTex, GLuint newTex, const Hyprutils::Math::Vector2D& pixelSize, float monitorScale, const STransitionFrame& frame, bool opaqueOutput, bool fp16);

        // Special workspace reveal / hide (Particle Scroll, Ember Dissolve)
        void drawSpecial(GLuint tex, const Hyprutils::Math::Vector2D& pixelSize, const SSpecialFrame& frame);

        // Active window / notification layer effect (Flame Wrap)
        void drawFlameWrap(const Hyprutils::Math::Vector2D& pixelSize, const Hyprutils::Math::CBox& windowPixelBox, float monitorScale, float timeSec,
                           float opacity, GLuint maskTex, const SFlameWrapConfig& cfg);

        // Captured-window transitions (Open, Close/Kill, Move-to-Workspace)
        void drawWindowSnapshot(GLuint tex, const Hyprutils::Math::Vector2D& pixelSize, const Hyprutils::Math::CBox& windowPixelBox, float monitorScale,
                                const SWindowSnapshotFrame& frame);

        // Live-window kinetic reactive overlays (Focus, Fullscreen/Maximize, Float/Tile)
        void drawWindowReactive(const Hyprutils::Math::Vector2D& pixelSize, const Hyprutils::Math::CBox& windowPixelBox, float monitorScale,
                                const SWindowReactiveFrame& frame);

      private:
        GLuint compileStage(GLenum type, const char* src);
        GLuint linkProgram(const char* vertSrc, const char* fragSrc);
        GLuint applyBlurIfNeeded(GLuint srcTex, float blurPx, int fullW, int fullH, bool fp16, SBlurScratch& scratch);

        bool         m_initialized = false;
        GLuint       m_blurProg    = 0;
        GLuint       m_compProg    = 0;
        GLuint       m_fxProg      = 0;
        GLuint       m_specialProg = 0;
        GLuint       m_flameProg   = 0;
        GLuint       m_winSnapProg = 0;
        GLuint       m_winReactProg = 0;
        GLuint       m_vao         = 0;
        GLuint       m_vbo         = 0;

        // Blur uniforms
        GLint        m_uBlurTex = -1;
        GLint        m_uBlurDir = -1;

        // Scale/blur composite uniforms
        GLint        m_uCompTexOld     = -1;
        GLint        m_uCompTexNew     = -1;
        GLint        m_uCompResolution = -1;
        GLint        m_uCompOldScale   = -1;
        GLint        m_uCompOldAlpha   = -1;
        GLint        m_uCompNewScale   = -1;
        GLint        m_uCompNewAlpha   = -1;
        GLint        m_uCompNewOnTop   = -1;
        GLint        m_uCompOpaqueOut  = -1;

        // Stylized transition uniforms (Bend, Chromatic Portal)
        GLint        m_uFxTexOld     = -1;
        GLint        m_uFxTexNew     = -1;
        GLint        m_uFxResolution = -1;
        GLint        m_uFxMode       = -1;
        GLint        m_uFxProgress   = -1;
        GLint        m_uFxReverse    = -1;
        GLint        m_uFxOpaqueOut  = -1;

        // Special workspace uniforms
        GLint        m_uSpTex        = -1;
        GLint        m_uSpResolution = -1;
        GLint        m_uSpMode       = -1;
        GLint        m_uSpProgress   = -1;
        GLint        m_uSpTime       = -1;
        GLint        m_uSpRevealing  = -1;
        GLint        m_uSpAccent     = -1;

        // Flame Wrap uniforms
        GLint        m_uFlResolution = -1;
        GLint        m_uFlBox        = -1;
        GLint        m_uFlTime       = -1;
        GLint        m_uFlDpr        = -1;
        GLint        m_uFlMaskTex    = -1;
        GLint        m_uFlHasMask    = -1;
        GLint        m_uFlColor      = -1;
        GLint        m_uFlIntensity  = -1;
        GLint        m_uFlSpread     = -1;
        GLint        m_uFlSmoke      = -1;
        GLint        m_uFlEmber      = -1;
        GLint        m_uFlScorch     = -1;
        GLint        m_uFlSparks     = -1;
        GLint        m_uFlSparkSpd   = -1;
        GLint        m_uFlSparkDens  = -1;
        GLint        m_uFlSparkSize  = -1;
        GLint        m_uFlTurb       = -1;
        GLint        m_uFlTurbScale  = -1;
        GLint        m_uFlTurbReach  = -1;
        GLint        m_uFlRadius     = -1;
        GLint        m_uFlSpeed      = -1;
        GLint        m_uFlHeight     = -1;
        GLint        m_uFlScale      = -1;
        GLint        m_uFlRim        = -1;
        GLint        m_uFlOpacity    = -1;

        // Window snapshot action uniforms
        GLint        m_uWsTex        = -1;
        GLint        m_uWsResolution = -1;
        GLint        m_uWsBox        = -1;
        GLint        m_uWsRounding   = -1;
        GLint        m_uWsDpr        = -1;
        GLint        m_uWsMode       = -1;
        GLint        m_uWsProgress   = -1;
        GLint        m_uWsTime       = -1;
        GLint        m_uWsAccent     = -1;
        GLint        m_uWsAccent2    = -1;

        // Window reactive action uniforms
        GLint        m_uWrResolution = -1;
        GLint        m_uWrBox        = -1;
        GLint        m_uWrRounding   = -1;
        GLint        m_uWrDpr        = -1;
        GLint        m_uWrMode       = -1;
        GLint        m_uWrProgress   = -1;
        GLint        m_uWrTime       = -1;
        GLint        m_uWrFlag       = -1;
        GLint        m_uWrAccent     = -1;
        GLint        m_uWrAccent2    = -1;

        SBlurScratch m_scratchOld;
        SBlurScratch m_scratchNew;
    };

} // namespace HyprTransitions
