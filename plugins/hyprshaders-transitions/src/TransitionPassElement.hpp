#pragma once

#include "TransitionShader.hpp"
#include "TransitionTypes.hpp"

#include <hyprland/src/render/Framebuffer.hpp>
#include <hyprland/src/render/pass/PassElement.hpp>

namespace HyprTransitions {

    enum class ePassKind : uint8_t {
        WORKSPACE_TRANSITION = 0,
        SPECIAL_TRANSITION,
        WINDOW_FLAME_WRAP,
        WINDOW_SNAPSHOT,
        WINDOW_REACTIVE,
    };

    class CTransitionPassElement : public IPassElement {
      public:
        struct SData {
            ePassKind                  kind         = ePassKind::WORKSPACE_TRANSITION;
            CTransitionShader*         shader       = nullptr;
            SP<Render::IFramebuffer>   oldFB;
            SP<Render::IFramebuffer>   newFB;
            SP<Render::ITexture>       maskTex;
            STransitionFrame           frame;
            SSpecialFrame              specialFrame;
            SWindowSnapshotFrame       winSnapFrame;
            SWindowReactiveFrame       winReactFrame;
            CBox                       windowPixelBox;
            CBox                       logicalBounds;
            SFlameWrapConfig           flameCfg;
            float                      flameOpacity = 1.0f;
            float                      timeSec      = 0.0f;
            bool                       opaqueOutput = false;
            bool                       fp16         = false;
        };

        explicit CTransitionPassElement(SData data);
        ~CTransitionPassElement() override = default;

        std::vector<UP<IPassElement>> draw(Render::CRenderContext& ctx) override;
        bool                          needsLiveBlur(Render::CRenderContext& ctx) override;
        bool                          needsPrecomputeBlur(Render::CRenderContext& ctx) override;
        bool                          undiscardable(Render::CRenderContext& ctx) override;
        bool                          requiresFullDamage(Render::CRenderContext& ctx) override;
        bool                          disableSimplification(Render::CRenderContext& ctx) override;
        std::optional<CBox>           boundingBox(Render::CRenderContext& ctx) override;
        CRegion                       opaqueRegion(Render::CRenderContext& ctx) override;

        const char*                   passName() override {
            return "CTransitionPassElement";
        }

        ePassElementType type() override {
            return EK_CUSTOM;
        }

      private:
        SData m_data;
    };

} // namespace HyprTransitions
