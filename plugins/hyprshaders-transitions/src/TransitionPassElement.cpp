#include "TransitionPassElement.hpp"

#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/render/Context.hpp>

namespace HyprTransitions {

    CTransitionPassElement::CTransitionPassElement(SData data) : m_data(std::move(data)) {}

    std::vector<UP<IPassElement>> CTransitionPassElement::draw(Render::CRenderContext& ctx) {
        if (!m_data.shader)
            return {};

        auto pMonitor = ctx.m_data.pMonitor.lock();
        if (!pMonitor)
            return {};

        if (m_data.kind == ePassKind::WORKSPACE_TRANSITION) {
            if (!m_data.oldFB || !m_data.newFB)
                return {};
            auto oldTex = m_data.oldFB->getTexture();
            auto newTex = m_data.newFB->getTexture();
            if (!oldTex || !newTex || !oldTex->m_texID || !newTex->m_texID)
                return {};

            m_data.shader->draw(oldTex->m_texID, newTex->m_texID, pMonitor->m_pixelSize, pMonitor->m_scale, m_data.frame, m_data.opaqueOutput, m_data.fp16);
            return {};
        }

        if (m_data.kind == ePassKind::SPECIAL_TRANSITION) {
            if (!m_data.newFB)
                return {};
            auto tex = m_data.newFB->getTexture();
            if (!tex || !tex->m_texID)
                return {};

            m_data.shader->drawSpecial(tex->m_texID, pMonitor->m_pixelSize, m_data.specialFrame);
            return {};
        }

        if (m_data.kind == ePassKind::WINDOW_FLAME_WRAP) {
            const GLuint maskTexID = (m_data.maskTex && m_data.maskTex->m_type != Render::TEXTURE_EXTERNAL) ? m_data.maskTex->m_texID : 0;
            m_data.shader->drawFlameWrap(pMonitor->m_pixelSize, m_data.windowPixelBox, pMonitor->m_scale, m_data.timeSec, m_data.flameOpacity, maskTexID,
                                         m_data.flameCfg);
            return {};
        }

        if (m_data.kind == ePassKind::WINDOW_SNAPSHOT) {
            if (!m_data.newFB)
                return {};
            auto tex = m_data.newFB->getTexture();
            if (!tex || !tex->m_texID)
                return {};

            m_data.shader->drawWindowSnapshot(tex->m_texID, pMonitor->m_pixelSize, m_data.windowPixelBox, pMonitor->m_scale, m_data.winSnapFrame);
            return {};
        }

        if (m_data.kind == ePassKind::WINDOW_REACTIVE) {
            m_data.shader->drawWindowReactive(pMonitor->m_pixelSize, m_data.windowPixelBox, pMonitor->m_scale, m_data.winReactFrame);
            return {};
        }

        return {};
    }

    bool CTransitionPassElement::needsLiveBlur(Render::CRenderContext&) {
        return false;
    }

    bool CTransitionPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
        return false;
    }

    bool CTransitionPassElement::undiscardable(Render::CRenderContext&) {
        return true;
    }

    bool CTransitionPassElement::requiresFullDamage(Render::CRenderContext&) {
        return m_data.kind == ePassKind::WORKSPACE_TRANSITION || m_data.kind == ePassKind::SPECIAL_TRANSITION;
    }

    bool CTransitionPassElement::disableSimplification(Render::CRenderContext&) {
        return true;
    }

    std::optional<CBox> CTransitionPassElement::boundingBox(Render::CRenderContext& ctx) {
        if ((m_data.kind == ePassKind::WINDOW_FLAME_WRAP || m_data.kind == ePassKind::WINDOW_SNAPSHOT || m_data.kind == ePassKind::WINDOW_REACTIVE) &&
            m_data.logicalBounds.w > 0 && m_data.logicalBounds.h > 0)
            return m_data.logicalBounds;
        if (auto pMonitor = ctx.m_data.pMonitor.lock())
            return CBox{0, 0, pMonitor->m_size.x, pMonitor->m_size.y};
        return std::nullopt;
    }

    CRegion CTransitionPassElement::opaqueRegion(Render::CRenderContext& ctx) {
        if (m_data.kind != ePassKind::WORKSPACE_TRANSITION || !m_data.opaqueOutput)
            return {};
        if (auto pMonitor = ctx.m_data.pMonitor.lock())
            return CRegion{0.0, 0.0, pMonitor->m_size.x, pMonitor->m_size.y};
        return {};
    }

} // namespace HyprTransitions
