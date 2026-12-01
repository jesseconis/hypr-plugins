#include "TransitionShader.hpp"
#include "TransitionShaders.hpp"

#ifndef HYPRTRANSITIONS_STANDALONE
#include <hyprland/src/debug/log/Logger.hpp>
#else
#include <cstdio>
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace HyprTransitions {

    namespace {
        struct SGLStateGuard {
            GLint     program      = 0;
            GLint     vao          = 0;
            GLint     arrayBuf     = 0;
            GLint     activeTex    = GL_TEXTURE0;
            GLint     tex0         = 0;
            GLint     tex1         = 0;
            GLint     drawFB       = 0;
            GLint     readFB       = 0;
            GLint     viewport[4]  = {0, 0, 0, 0};
            GLboolean scissorTest  = GL_FALSE;
            GLboolean blendEnabled = GL_FALSE;
            GLint     blendSrcRGB  = GL_ONE;
            GLint     blendDstRGB  = GL_ZERO;
            GLint     blendSrcA    = GL_ONE;
            GLint     blendDstA    = GL_ZERO;
            GLboolean colorMask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};

            SGLStateGuard() {
                glGetIntegerv(GL_CURRENT_PROGRAM, &program);
                glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
                glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuf);
                glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTex);
                glActiveTexture(GL_TEXTURE0);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0);
                glActiveTexture(GL_TEXTURE1);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex1);
                glActiveTexture(static_cast<GLenum>(activeTex));
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFB);
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFB);
                glGetIntegerv(GL_VIEWPORT, viewport);
                scissorTest  = glIsEnabled(GL_SCISSOR_TEST);
                blendEnabled = glIsEnabled(GL_BLEND);
                glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRGB);
                glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRGB);
                glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
                glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
                glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
            }

            ~SGLStateGuard() {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFB));
                glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFB));
                glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
                if (scissorTest)
                    glEnable(GL_SCISSOR_TEST);
                else
                    glDisable(GL_SCISSOR_TEST);
                if (blendEnabled)
                    glEnable(GL_BLEND);
                else
                    glDisable(GL_BLEND);
                glBlendFuncSeparate(static_cast<GLenum>(blendSrcRGB), static_cast<GLenum>(blendDstRGB), static_cast<GLenum>(blendSrcA), static_cast<GLenum>(blendDstA));
                glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex0));
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex1));
                glActiveTexture(static_cast<GLenum>(activeTex));
                glBindVertexArray(static_cast<GLuint>(vao));
                glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuf));
                glUseProgram(static_cast<GLuint>(program));
            }
        };

        void allocScratchAttachment(GLuint& fbo, GLuint& tex, int w, int h, bool fp16) {
            if (!tex)
                glGenTextures(1, &tex);
            if (!fbo)
                glGenFramebuffers(1, &fbo);

            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

            if (fp16)
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            else
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        }

        void bindLinearClamped2D(GLenum unit, GLuint tex) {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
    } // namespace

    void SBlurScratch::ensure(int w, int h, bool fp16) {
        w = std::max(w, 1);
        h = std::max(h, 1);
        if (fboA && fboB && width == w && height == h && isFp16 == fp16)
            return;

        allocScratchAttachment(fboA, texA, w, h, fp16);
        allocScratchAttachment(fboB, texB, w, h, fp16);
        width  = w;
        height = h;
        isFp16 = fp16;
    }

    void SBlurScratch::destroy() {
        if (fboA)
            glDeleteFramebuffers(1, &fboA);
        if (fboB)
            glDeleteFramebuffers(1, &fboB);
        if (texA)
            glDeleteTextures(1, &texA);
        if (texB)
            glDeleteTextures(1, &texB);
        fboA = fboB = texA = texB = 0;
        width = height = 0;
        isFp16         = false;
    }

    CTransitionShader::~CTransitionShader() {
        destroy();
    }

    GLuint CTransitionShader::compileStage(GLenum type, const char* src) {
        GLuint sh = glCreateShader(type);
        glShaderSource(sh, 1, &src, nullptr);
        glCompileShader(sh);

        GLint ok = GL_FALSE;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            GLint len = 0;
            glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
            std::string log(static_cast<size_t>(std::max(len, 1)), '\0');
            glGetShaderInfoLog(sh, len, nullptr, log.data());
#ifndef HYPRTRANSITIONS_STANDALONE
            Log::logger->log(Log::ERR, "hyprshaders-transitions", "Shader compile failed: {}", log);
#else
            std::fprintf(stderr, "[hyprshaders-transitions] Shader compile failed: %s\n", log.c_str());
#endif
            glDeleteShader(sh);
            return 0;
        }
        return sh;
    }

    GLuint CTransitionShader::linkProgram(const char* vertSrc, const char* fragSrc) {
        GLuint vs = compileStage(GL_VERTEX_SHADER, vertSrc);
        if (!vs)
            return 0;
        GLuint fs = compileStage(GL_FRAGMENT_SHADER, fragSrc);
        if (!fs) {
            glDeleteShader(vs);
            return 0;
        }

        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glLinkProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint ok = GL_FALSE;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) {
            GLint len = 0;
            glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
            std::string log(static_cast<size_t>(std::max(len, 1)), '\0');
            glGetProgramInfoLog(prog, len, nullptr, log.data());
#ifndef HYPRTRANSITIONS_STANDALONE
            Log::logger->log(Log::ERR, "hyprshaders-transitions", "Program link failed: {}", log);
#else
            std::fprintf(stderr, "[hyprshaders-transitions] Program link failed: %s\n", log.c_str());
#endif
            glDeleteProgram(prog);
            return 0;
        }
        return prog;
    }

    bool CTransitionShader::init() {
        if (m_initialized)
            return true;

        SGLStateGuard guard;

        m_blurProg     = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::BLUR_FRAG);
        m_compProg     = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::COMPOSITE_FRAG);
        m_fxProg       = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::TRANSITION_FX_FRAG);
        m_specialProg  = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::SPECIAL_FX_FRAG);
        m_flameProg    = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::FLAME_WRAP_FRAG);
        m_winSnapProg  = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::WINDOW_SNAPSHOT_FRAG);
        m_winReactProg = linkProgram(Shaders::FULLSCREEN_VERT, Shaders::WINDOW_REACTIVE_FRAG);

        if (!m_blurProg || !m_compProg || !m_fxProg || !m_specialProg || !m_flameProg || !m_winSnapProg || !m_winReactProg) {
            destroy();
            return false;
        }

        m_uBlurTex = glGetUniformLocation(m_blurProg, "u_tex");
        m_uBlurDir = glGetUniformLocation(m_blurProg, "u_dir");

        m_uCompTexOld     = glGetUniformLocation(m_compProg, "u_texOld");
        m_uCompTexNew     = glGetUniformLocation(m_compProg, "u_texNew");
        m_uCompResolution = glGetUniformLocation(m_compProg, "u_resolution");
        m_uCompOldScale   = glGetUniformLocation(m_compProg, "u_oldScale");
        m_uCompOldAlpha   = glGetUniformLocation(m_compProg, "u_oldAlpha");
        m_uCompNewScale   = glGetUniformLocation(m_compProg, "u_newScale");
        m_uCompNewAlpha   = glGetUniformLocation(m_compProg, "u_newAlpha");
        m_uCompNewOnTop   = glGetUniformLocation(m_compProg, "u_newOnTop");
        m_uCompOpaqueOut  = glGetUniformLocation(m_compProg, "u_opaqueOutput");

        m_uFxTexOld     = glGetUniformLocation(m_fxProg, "u_texOld");
        m_uFxTexNew     = glGetUniformLocation(m_fxProg, "u_texNew");
        m_uFxResolution = glGetUniformLocation(m_fxProg, "u_resolution");
        m_uFxMode       = glGetUniformLocation(m_fxProg, "u_mode");
        m_uFxProgress   = glGetUniformLocation(m_fxProg, "u_progress");
        m_uFxReverse    = glGetUniformLocation(m_fxProg, "u_reverse");
        m_uFxOpaqueOut  = glGetUniformLocation(m_fxProg, "u_opaqueOutput");

        m_uSpTex        = glGetUniformLocation(m_specialProg, "u_tex");
        m_uSpResolution = glGetUniformLocation(m_specialProg, "u_resolution");
        m_uSpMode       = glGetUniformLocation(m_specialProg, "u_mode");
        m_uSpProgress   = glGetUniformLocation(m_specialProg, "u_progress");
        m_uSpTime       = glGetUniformLocation(m_specialProg, "u_time");
        m_uSpRevealing  = glGetUniformLocation(m_specialProg, "u_revealing");
        m_uSpAccent     = glGetUniformLocation(m_specialProg, "u_accent");

        m_uFlResolution = glGetUniformLocation(m_flameProg, "u_resolution");
        m_uFlBox        = glGetUniformLocation(m_flameProg, "u_box");
        m_uFlTime       = glGetUniformLocation(m_flameProg, "u_time");
        m_uFlDpr        = glGetUniformLocation(m_flameProg, "u_dpr");
        m_uFlMaskTex    = glGetUniformLocation(m_flameProg, "u_maskTex");
        m_uFlHasMask    = glGetUniformLocation(m_flameProg, "u_hasMask");
        m_uFlColor      = glGetUniformLocation(m_flameProg, "u_flameColor");
        m_uFlIntensity  = glGetUniformLocation(m_flameProg, "u_intensity");
        m_uFlSpread     = glGetUniformLocation(m_flameProg, "u_spread");
        m_uFlSmoke      = glGetUniformLocation(m_flameProg, "u_smoke");
        m_uFlEmber      = glGetUniformLocation(m_flameProg, "u_ember");
        m_uFlScorch     = glGetUniformLocation(m_flameProg, "u_scorch");
        m_uFlSparks     = glGetUniformLocation(m_flameProg, "u_sparks");
        m_uFlSparkSpd   = glGetUniformLocation(m_flameProg, "u_sparkSpeed");
        m_uFlSparkDens  = glGetUniformLocation(m_flameProg, "u_sparkDensity");
        m_uFlSparkSize  = glGetUniformLocation(m_flameProg, "u_sparkSize");
        m_uFlTurb       = glGetUniformLocation(m_flameProg, "u_turbulence");
        m_uFlTurbScale  = glGetUniformLocation(m_flameProg, "u_turbScale");
        m_uFlTurbReach  = glGetUniformLocation(m_flameProg, "u_turbReach");
        m_uFlRadius     = glGetUniformLocation(m_flameProg, "u_radius");
        m_uFlSpeed      = glGetUniformLocation(m_flameProg, "u_speed");
        m_uFlHeight     = glGetUniformLocation(m_flameProg, "u_height");
        m_uFlScale      = glGetUniformLocation(m_flameProg, "u_scale");
        m_uFlRim        = glGetUniformLocation(m_flameProg, "u_rim");
        m_uFlOpacity    = glGetUniformLocation(m_flameProg, "u_opacity");

        m_uWsTex        = glGetUniformLocation(m_winSnapProg, "u_tex");
        m_uWsResolution = glGetUniformLocation(m_winSnapProg, "u_resolution");
        m_uWsBox        = glGetUniformLocation(m_winSnapProg, "u_box");
        m_uWsRounding   = glGetUniformLocation(m_winSnapProg, "u_rounding");
        m_uWsDpr        = glGetUniformLocation(m_winSnapProg, "u_dpr");
        m_uWsMode       = glGetUniformLocation(m_winSnapProg, "u_mode");
        m_uWsProgress   = glGetUniformLocation(m_winSnapProg, "u_progress");
        m_uWsTime       = glGetUniformLocation(m_winSnapProg, "u_time");
        m_uWsAccent     = glGetUniformLocation(m_winSnapProg, "u_accent");
        m_uWsAccent2    = glGetUniformLocation(m_winSnapProg, "u_accent2");

        m_uWrResolution = glGetUniformLocation(m_winReactProg, "u_resolution");
        m_uWrBox        = glGetUniformLocation(m_winReactProg, "u_box");
        m_uWrRounding   = glGetUniformLocation(m_winReactProg, "u_rounding");
        m_uWrDpr        = glGetUniformLocation(m_winReactProg, "u_dpr");
        m_uWrMode       = glGetUniformLocation(m_winReactProg, "u_mode");
        m_uWrProgress   = glGetUniformLocation(m_winReactProg, "u_progress");
        m_uWrTime       = glGetUniformLocation(m_winReactProg, "u_time");
        m_uWrFlag       = glGetUniformLocation(m_winReactProg, "u_flag");
        m_uWrAccent     = glGetUniformLocation(m_winReactProg, "u_accent");
        m_uWrAccent2    = glGetUniformLocation(m_winReactProg, "u_accent2");

        static constexpr std::array<GLfloat, 8> kQuadVerts = {
            -1.0f, -1.0f,
             1.0f, -1.0f,
            -1.0f,  1.0f,
             1.0f,  1.0f,
        };

        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVerts), kQuadVerts.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(GLfloat), nullptr);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        m_initialized = true;
        return true;
    }

    void CTransitionShader::destroy() {
        m_scratchOld.destroy();
        m_scratchNew.destroy();
        if (m_vbo)
            glDeleteBuffers(1, &m_vbo);
        if (m_vao)
            glDeleteVertexArrays(1, &m_vao);
        if (m_blurProg)
            glDeleteProgram(m_blurProg);
        if (m_compProg)
            glDeleteProgram(m_compProg);
        if (m_fxProg)
            glDeleteProgram(m_fxProg);
        if (m_specialProg)
            glDeleteProgram(m_specialProg);
        if (m_flameProg)
            glDeleteProgram(m_flameProg);
        if (m_winSnapProg)
            glDeleteProgram(m_winSnapProg);
        if (m_winReactProg)
            glDeleteProgram(m_winReactProg);
        m_vbo = m_vao = m_blurProg = m_compProg = m_fxProg = m_specialProg = m_flameProg = m_winSnapProg = m_winReactProg = 0;
        m_initialized                                                                                                     = false;
    }

    GLuint CTransitionShader::applyBlurIfNeeded(GLuint srcTex, float blurPx, int fullW, int fullH, bool fp16, SBlurScratch& scratch) {
        if (blurPx <= 0.35f || !srcTex)
            return srcTex;

        const int halfW = std::max(fullW / 2, 1);
        const int halfH = std::max(fullH / 2, 1);
        scratch.ensure(halfW, halfH, fp16);

        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glViewport(0, 0, halfW, halfH);
        glUseProgram(m_blurProg);
        glBindVertexArray(m_vao);
        glUniform1i(m_uBlurTex, 0);

        glBindFramebuffer(GL_FRAMEBUFFER, scratch.fboA);
        bindLinearClamped2D(GL_TEXTURE0, srcTex);
        glUniform2f(m_uBlurDir, blurPx / static_cast<float>(fullW), 0.0f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        glBindFramebuffer(GL_FRAMEBUFFER, scratch.fboB);
        bindLinearClamped2D(GL_TEXTURE0, scratch.texA);
        glUniform2f(m_uBlurDir, 0.0f, blurPx / static_cast<float>(fullH));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        return scratch.texB;
    }

    void CTransitionShader::draw(GLuint oldTex, GLuint newTex, const Hyprutils::Math::Vector2D& pixelSize, float monitorScale, const STransitionFrame& frame, bool opaqueOutput, bool fp16) {
        if (!init() || !oldTex || !newTex)
            return;

        const int fullW = static_cast<int>(std::round(pixelSize.x));
        const int fullH = static_cast<int>(std::round(pixelSize.y));
        if (fullW <= 0 || fullH <= 0)
            return;

        SGLStateGuard guard;

        if (isScaleBlurEffect(frame.effect)) {
            const float  scaleMul   = std::max(monitorScale, 1.0f);
            const GLuint drawTexOld = (frame.oldScene.alpha > 0.001f) ? applyBlurIfNeeded(oldTex, frame.oldScene.blurPx * scaleMul, fullW, fullH, fp16, m_scratchOld) : oldTex;
            const GLuint drawTexNew = (frame.newScene.alpha > 0.001f) ? applyBlurIfNeeded(newTex, frame.newScene.blurPx * scaleMul, fullW, fullH, fp16, m_scratchNew) : newTex;

            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(guard.drawFB));
            glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(guard.readFB));
            glViewport(0, 0, fullW, fullH);
            glDisable(GL_SCISSOR_TEST);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

            if (opaqueOutput) {
                glDisable(GL_BLEND);
            } else {
                glEnable(GL_BLEND);
                glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            }

            glUseProgram(m_compProg);
            glBindVertexArray(m_vao);

            bindLinearClamped2D(GL_TEXTURE0, drawTexOld);
            glUniform1i(m_uCompTexOld, 0);
            bindLinearClamped2D(GL_TEXTURE1, drawTexNew);
            glUniform1i(m_uCompTexNew, 1);

            glUniform2f(m_uCompResolution, static_cast<float>(fullW), static_cast<float>(fullH));
            glUniform1f(m_uCompOldScale, frame.oldScene.scale);
            glUniform1f(m_uCompOldAlpha, frame.oldScene.alpha);
            glUniform1f(m_uCompNewScale, frame.newScene.scale);
            glUniform1f(m_uCompNewAlpha, frame.newScene.alpha);
            glUniform1i(m_uCompNewOnTop, frame.newOnTop ? 1 : 0);
            glUniform1i(m_uCompOpaqueOut, opaqueOutput ? 1 : 0);

            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            return;
        }

        // Stylized workspace transitions: BEND (0), CHROMATIC_PORTAL (1)
        const int fxMode = (frame.effect == eTransitionEffect::BEND) ? 0 : 1;

        glViewport(0, 0, fullW, fullH);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

        if (opaqueOutput) {
            glDisable(GL_BLEND);
        } else {
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }

        glUseProgram(m_fxProg);
        glBindVertexArray(m_vao);

        bindLinearClamped2D(GL_TEXTURE0, oldTex);
        glUniform1i(m_uFxTexOld, 0);
        bindLinearClamped2D(GL_TEXTURE1, newTex);
        glUniform1i(m_uFxTexNew, 1);

        glUniform2f(m_uFxResolution, static_cast<float>(fullW), static_cast<float>(fullH));
        glUniform1i(m_uFxMode, fxMode);
        glUniform1f(m_uFxProgress, frame.progress);
        glUniform1i(m_uFxReverse, frame.reverse ? 1 : 0);
        glUniform1i(m_uFxOpaqueOut, opaqueOutput ? 1 : 0);

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void CTransitionShader::drawSpecial(GLuint tex, const Hyprutils::Math::Vector2D& pixelSize, const SSpecialFrame& frame) {
        if (!init() || !tex)
            return;

        const int fullW = static_cast<int>(std::round(pixelSize.x));
        const int fullH = static_cast<int>(std::round(pixelSize.y));
        if (fullW <= 0 || fullH <= 0)
            return;

        SGLStateGuard guard;

        glViewport(0, 0, fullW, fullH);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(m_specialProg);
        glBindVertexArray(m_vao);

        bindLinearClamped2D(GL_TEXTURE0, tex);
        glUniform1i(m_uSpTex, 0);
        glUniform2f(m_uSpResolution, static_cast<float>(fullW), static_cast<float>(fullH));
        glUniform1i(m_uSpMode, frame.effect == eSpecialEffect::EMBER_DISSOLVE ? 1 : 0);
        glUniform1f(m_uSpProgress, frame.progress);
        glUniform1f(m_uSpTime, frame.timeSec);
        glUniform1i(m_uSpRevealing, frame.revealing ? 1 : 0);
        glUniform3f(m_uSpAccent, frame.accent.r, frame.accent.g, frame.accent.b);

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void CTransitionShader::drawFlameWrap(const Hyprutils::Math::Vector2D& pixelSize, const Hyprutils::Math::CBox& windowPixelBox, float monitorScale, float timeSec,
                                          float opacity, GLuint maskTex, const SFlameWrapConfig& cfg) {
        if (!init() || opacity <= 0.005f)
            return;

        const int fullW = static_cast<int>(std::round(pixelSize.x));
        const int fullH = static_cast<int>(std::round(pixelSize.y));
        if (fullW <= 0 || fullH <= 0 || windowPixelBox.w <= 2.0 || windowPixelBox.h <= 2.0)
            return;

        SGLStateGuard guard;

        glViewport(0, 0, fullW, fullH);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(m_flameProg);
        glBindVertexArray(m_vao);

        if (maskTex != 0) {
            bindLinearClamped2D(GL_TEXTURE0, maskTex);
            glUniform1i(m_uFlMaskTex, 0);
            glUniform1i(m_uFlHasMask, 1);
        } else {
            glUniform1i(m_uFlHasMask, 0);
        }

        glUniform2f(m_uFlResolution, static_cast<float>(fullW), static_cast<float>(fullH));
        glUniform4f(m_uFlBox, static_cast<float>(windowPixelBox.x), static_cast<float>(windowPixelBox.y), static_cast<float>(windowPixelBox.w),
                    static_cast<float>(windowPixelBox.h));
        glUniform1f(m_uFlTime, timeSec);
        glUniform1f(m_uFlDpr, std::max(monitorScale, 1.0f));

        glUniform3f(m_uFlColor, cfg.flameColor.r, cfg.flameColor.g, cfg.flameColor.b);
        glUniform1f(m_uFlIntensity, cfg.intensity);
        glUniform1f(m_uFlSpread, cfg.spread);
        glUniform1f(m_uFlSmoke, cfg.smoke);
        glUniform1f(m_uFlEmber, cfg.ember);
        glUniform1f(m_uFlScorch, cfg.scorch);
        glUniform1f(m_uFlSparks, cfg.sparks);
        glUniform1f(m_uFlSparkSpd, cfg.sparkSpeed);
        glUniform1f(m_uFlSparkDens, cfg.sparkDensity);
        glUniform1f(m_uFlSparkSize, cfg.sparkSize);
        glUniform1f(m_uFlTurb, cfg.turbulence);
        glUniform1f(m_uFlTurbScale, cfg.turbulenceScale);
        glUniform1f(m_uFlTurbReach, cfg.turbulenceReach);
        glUniform1f(m_uFlRadius, cfg.radius);
        glUniform1f(m_uFlSpeed, cfg.speed);
        glUniform1f(m_uFlHeight, cfg.height);
        glUniform1f(m_uFlScale, cfg.scale);
        glUniform1f(m_uFlRim, cfg.rim);
        glUniform1f(m_uFlOpacity, std::clamp(opacity, 0.0f, 1.0f));

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void CTransitionShader::drawWindowSnapshot(GLuint tex, const Hyprutils::Math::Vector2D& pixelSize, const Hyprutils::Math::CBox& windowPixelBox, float monitorScale,
                                               const SWindowSnapshotFrame& frame) {
        if (!init() || !tex)
            return;

        const int fullW = static_cast<int>(std::round(pixelSize.x));
        const int fullH = static_cast<int>(std::round(pixelSize.y));
        if (fullW <= 0 || fullH <= 0 || windowPixelBox.w <= 2.0 || windowPixelBox.h <= 2.0)
            return;

        SGLStateGuard guard;

        glViewport(0, 0, fullW, fullH);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(m_winSnapProg);
        glBindVertexArray(m_vao);

        bindLinearClamped2D(GL_TEXTURE0, tex);
        glUniform1i(m_uWsTex, 0);
        glUniform2f(m_uWsResolution, static_cast<float>(fullW), static_cast<float>(fullH));
        glUniform4f(m_uWsBox, static_cast<float>(windowPixelBox.x), static_cast<float>(windowPixelBox.y), static_cast<float>(windowPixelBox.w),
                    static_cast<float>(windowPixelBox.h));
        glUniform1f(m_uWsRounding, std::max(frame.rounding, 0.0f));
        glUniform1f(m_uWsDpr, std::max(monitorScale, 1.0f));
        glUniform1i(m_uWsMode, frame.mode);
        glUniform1f(m_uWsProgress, clamp01(frame.progress));
        glUniform1f(m_uWsTime, frame.timeSec);
        glUniform3f(m_uWsAccent, frame.accent.r, frame.accent.g, frame.accent.b);
        glUniform3f(m_uWsAccent2, frame.accent2.r, frame.accent2.g, frame.accent2.b);

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void CTransitionShader::drawWindowReactive(const Hyprutils::Math::Vector2D& pixelSize, const Hyprutils::Math::CBox& windowPixelBox, float monitorScale,
                                               const SWindowReactiveFrame& frame) {
        if (!init())
            return;

        const int fullW = static_cast<int>(std::round(pixelSize.x));
        const int fullH = static_cast<int>(std::round(pixelSize.y));
        if (fullW <= 0 || fullH <= 0 || windowPixelBox.w <= 2.0 || windowPixelBox.h <= 2.0)
            return;

        SGLStateGuard guard;

        glViewport(0, 0, fullW, fullH);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(m_winReactProg);
        glBindVertexArray(m_vao);

        glUniform2f(m_uWrResolution, static_cast<float>(fullW), static_cast<float>(fullH));
        glUniform4f(m_uWrBox, static_cast<float>(windowPixelBox.x), static_cast<float>(windowPixelBox.y), static_cast<float>(windowPixelBox.w),
                    static_cast<float>(windowPixelBox.h));
        glUniform1f(m_uWrRounding, std::max(frame.rounding, 0.0f));
        glUniform1f(m_uWrDpr, std::max(monitorScale, 1.0f));
        glUniform1i(m_uWrMode, frame.mode);
        glUniform1f(m_uWrProgress, clamp01(frame.progress));
        glUniform1f(m_uWrTime, frame.timeSec);
        glUniform1i(m_uWrFlag, frame.flag ? 1 : 0);
        glUniform3f(m_uWrAccent, frame.accent.r, frame.accent.g, frame.accent.b);
        glUniform3f(m_uWrAccent2, frame.accent2.r, frame.accent2.g, frame.accent2.b);

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

} // namespace HyprTransitions
