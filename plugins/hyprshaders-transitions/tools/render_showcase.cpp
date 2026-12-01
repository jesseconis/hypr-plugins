#include "EffectRegistry.hpp"
#include "TransitionShader.hpp"
#include "TransitionShaders.hpp"
#include "TransitionTypes.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <png.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace HyprTransitions;
namespace fs = std::filesystem;

namespace {

    int gWidth  = 1280;
    int gHeight = 720;

    // Exact scene layout coordinates matching scripts/generate-fixtures.py
    struct SSceneLayout {
        Hyprutils::Math::CBox anchorBox     = {24, 52, 604, 644};
        Hyprutils::Math::CBox targetBox     = {652, 52, 604, 644};
        Hyprutils::Math::CBox floatBox      = {360, 114, 560, 492};
        Hyprutils::Math::CBox fullscreenBox = {0, 0, 1280, 720};
        Hyprutils::Math::CBox specialBox    = {230, 96, 820, 528};
        Hyprutils::Math::CBox notifBox      = {902, 82, 354, 108};
        float                 rounding      = 16.0f;
        float                 notifRounding = 14.0f;

        static SSceneLayout forPortrait() {
            SSceneLayout l;
            l.anchorBox     = {40, 114, 1000, 684};
            l.targetBox     = {40, 826, 1000, 720};
            l.floatBox      = {96, 500, 888, 760};
            l.fullscreenBox = {0, 0, 1080, 1920};
            l.specialBox    = {60, 380, 960, 1060};
            l.notifBox      = {110, 270, 860, 188};
            l.rounding      = 24.0f;
            l.notifRounding = 22.0f;
            return l;
        }
    };

    // -------------------------------------------------------------------------
    // Headless EGL + GLES 3.0 Context (NVIDIA Device -> Surfaceless -> Default)
    // -------------------------------------------------------------------------
    struct SHeadlessEGL {
        EGLDisplay display = EGL_NO_DISPLAY;
        EGLContext context = EGL_NO_CONTEXT;
        EGLSurface surface = EGL_NO_SURFACE;

        bool init() {
            auto queryDevices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(eglGetProcAddress("eglQueryDevicesEXT"));
            auto getPlatDpy   = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));

            if (queryDevices && getPlatDpy) {
                EGLDeviceEXT devices[16];
                EGLint       numDevices = 0;
                if (queryDevices(16, devices, &numDevices) && numDevices > 0) {
                    for (EGLint i = 0; i < numDevices; ++i) {
                        EGLDisplay dpy = getPlatDpy(EGL_PLATFORM_DEVICE_EXT, devices[i], nullptr);
                        if (dpy != EGL_NO_DISPLAY && tryInitDisplay(dpy))
                            return true;
                    }
                }
            }

            if (getPlatDpy) {
                EGLDisplay dpy = getPlatDpy(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
                if (dpy != EGL_NO_DISPLAY && tryInitDisplay(dpy))
                    return true;
            }

            EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
            if (dpy != EGL_NO_DISPLAY && tryInitDisplay(dpy))
                return true;

            std::fprintf(stderr, "[render_showcase] Failed to initialize any headless EGL display\n");
            return false;
        }

        bool tryInitDisplay(EGLDisplay dpy) {
            EGLint major = 0, minor = 0;
            if (!eglInitialize(dpy, &major, &minor))
                return false;

            if (!eglBindAPI(EGL_OPENGL_ES_API)) {
                eglTerminate(dpy);
                return false;
            }

            const EGLint cfgAttribs[] = {
                EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                EGL_RED_SIZE, 8,
                EGL_GREEN_SIZE, 8,
                EGL_BLUE_SIZE, 8,
                EGL_ALPHA_SIZE, 8,
                EGL_NONE,
            };

            EGLConfig cfg    = nullptr;
            EGLint    numCfg = 0;
            if (!eglChooseConfig(dpy, cfgAttribs, &cfg, 1, &numCfg) || numCfg < 1) {
                // Retry without PBUFFER requirement (surfaceless)
                const EGLint slAttribs[] = {
                    EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                    EGL_RED_SIZE, 8,
                    EGL_GREEN_SIZE, 8,
                    EGL_BLUE_SIZE, 8,
                    EGL_ALPHA_SIZE, 8,
                    EGL_NONE,
                };
                if (!eglChooseConfig(dpy, slAttribs, &cfg, 1, &numCfg) || numCfg < 1) {
                    eglTerminate(dpy);
                    return false;
                }
            }

            const EGLint ctxAttribs[] = {
                EGL_CONTEXT_MAJOR_VERSION, 3,
                EGL_CONTEXT_MINOR_VERSION, 0,
                EGL_NONE,
            };

            EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttribs);
            if (ctx == EGL_NO_CONTEXT) {
                eglTerminate(dpy);
                return false;
            }

            // Try surfaceless first, then tiny PBuffer fallback
            if (eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
                display = dpy;
                context = ctx;
                surface = EGL_NO_SURFACE;
                return true;
            }

            const EGLint pbAttribs[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
            EGLSurface   pb          = eglCreatePbufferSurface(dpy, cfg, pbAttribs);
            if (pb != EGL_NO_SURFACE && eglMakeCurrent(dpy, pb, pb, ctx)) {
                display = dpy;
                context = ctx;
                surface = pb;
                return true;
            }

            if (pb != EGL_NO_SURFACE)
                eglDestroySurface(dpy, pb);
            eglDestroyContext(dpy, ctx);
            eglTerminate(dpy);
            return false;
        }

        void destroy() {
            if (display != EGL_NO_DISPLAY) {
                eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                if (surface != EGL_NO_SURFACE)
                    eglDestroySurface(display, surface);
                if (context != EGL_NO_CONTEXT)
                    eglDestroyContext(display, context);
                eglTerminate(display);
            }
            display = EGL_NO_DISPLAY;
            context = EGL_NO_CONTEXT;
            surface = EGL_NO_SURFACE;
        }

        ~SHeadlessEGL() {
            destroy();
        }
    };

    // -------------------------------------------------------------------------
    // PNG I/O via libpng (loads straight into premultiplied RGBA8 GL textures)
    // -------------------------------------------------------------------------
    struct SImageRGBA {
        int                  w = 0;
        int                  h = 0;
        std::vector<uint8_t> pixels;
    };

    bool loadPNG(const fs::path& path, SImageRGBA& out, bool premultiply) {
        FILE* fp = std::fopen(path.c_str(), "rb");
        if (!fp) {
            std::fprintf(stderr, "[render_showcase] Cannot open PNG: %s\n", path.c_str());
            return false;
        }

        png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
        if (!png) {
            std::fclose(fp);
            return false;
        }
        png_infop info = png_create_info_struct(png);
        if (!info || setjmp(png_jmpbuf(png))) {
            png_destroy_read_struct(&png, &info, nullptr);
            std::fclose(fp);
            return false;
        }

        png_init_io(png, fp);
        png_read_info(png, info);

        const png_uint_32 w      = png_get_image_width(png, info);
        const png_uint_32 h      = png_get_image_height(png, info);
        const png_byte    ct     = png_get_color_type(png, info);
        const png_byte    depth  = png_get_bit_depth(png, info);

        if (depth == 16)
            png_set_strip_16(png);
        if (ct == PNG_COLOR_TYPE_PALETTE)
            png_set_palette_to_rgb(png);
        if (ct == PNG_COLOR_TYPE_GRAY && depth < 8)
            png_set_expand_gray_1_2_4_to_8(png);
        if (png_get_valid(png, info, PNG_INFO_tRNS))
            png_set_tRNS_to_alpha(png);
        if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA)
            png_set_gray_to_rgb(png);

        png_read_update_info(png, info);

        out.w = static_cast<int>(w);
        out.h = static_cast<int>(h);
        out.pixels.resize(static_cast<size_t>(w) * h * 4);

        std::vector<png_bytep> rows(h);
        for (png_uint_32 y = 0; y < h; ++y)
            rows[y] = out.pixels.data() + static_cast<size_t>(y) * w * 4;

        png_read_image(png, rows.data());
        png_destroy_read_struct(&png, &info, nullptr);
        std::fclose(fp);

        if (premultiply) {
            for (size_t i = 0; i < out.pixels.size(); i += 4) {
                const uint32_t a = out.pixels[i + 3];
                if (a < 255) {
                    out.pixels[i + 0] = static_cast<uint8_t>((out.pixels[i + 0] * a + 127) / 255);
                    out.pixels[i + 1] = static_cast<uint8_t>((out.pixels[i + 1] * a + 127) / 255);
                    out.pixels[i + 2] = static_cast<uint8_t>((out.pixels[i + 2] * a + 127) / 255);
                }
            }
        }
        return true;
    }

    bool savePNG(const fs::path& path, int w, int h, const uint8_t* rgba) {
        fs::create_directories(path.parent_path());
        FILE* fp = std::fopen(path.c_str(), "wb");
        if (!fp)
            return false;

        png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
        if (!png) {
            std::fclose(fp);
            return false;
        }
        png_infop info = png_create_info_struct(png);
        if (!info || setjmp(png_jmpbuf(png))) {
            png_destroy_write_struct(&png, &info);
            std::fclose(fp);
            return false;
        }

        png_init_io(png, fp);
        png_set_IHDR(png, info, static_cast<png_uint_32>(w), static_cast<png_uint_32>(h), 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                     PNG_FILTER_TYPE_DEFAULT);
        png_write_info(png, info);

        std::vector<png_bytep> rows(static_cast<size_t>(h));
        for (int y = 0; y < h; ++y)
            rows[static_cast<size_t>(y)] = const_cast<png_bytep>(rgba + static_cast<size_t>(y) * w * 4);

        png_write_image(png, rows.data());
        png_write_end(png, nullptr);
        png_destroy_write_struct(&png, &info);
        std::fclose(fp);
        return true;
    }

    GLuint uploadTexture(const SImageRGBA& img) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
        return tex;
    }

    // -------------------------------------------------------------------------
    // Simple Blit / Subrect Compositor Shader (for drawing background & moving windows)
    // -------------------------------------------------------------------------
    class CBlitHelper {
      public:
        bool init() {
            static constexpr const char* kBlitFrag = R"GLSL(#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 fragColor;
uniform sampler2D u_tex;
uniform vec4 u_srcRect; // normalized (x, y, w, h)
uniform vec4 u_dstRect; // normalized (x, y, w, h)
uniform float u_alpha;
void main() {
    vec2 local = (v_uv - u_dstRect.xy) / max(u_dstRect.zw, vec2(0.0001));
    if (local.x < 0.0 || local.x > 1.0 || local.y < 0.0 || local.y > 1.0) {
        discard;
    }
    vec2 suv = u_srcRect.xy + local * u_srcRect.zw;
    fragColor = texture(u_tex, suv) * u_alpha;
}
)GLSL";
            GLuint vs = compile(GL_VERTEX_SHADER, Shaders::FULLSCREEN_VERT);
            GLuint fs = compile(GL_FRAGMENT_SHADER, kBlitFrag);
            if (!vs || !fs)
                return false;
            m_prog = glCreateProgram();
            glAttachShader(m_prog, vs);
            glAttachShader(m_prog, fs);
            glLinkProgram(m_prog);
            glDeleteShader(vs);
            glDeleteShader(fs);

            GLint ok = GL_FALSE;
            glGetProgramiv(m_prog, GL_LINK_STATUS, &ok);
            if (!ok)
                return false;

            m_uTex     = glGetUniformLocation(m_prog, "u_tex");
            m_uSrcRect = glGetUniformLocation(m_prog, "u_srcRect");
            m_uDstRect = glGetUniformLocation(m_prog, "u_dstRect");
            m_uAlpha   = glGetUniformLocation(m_prog, "u_alpha");

            static constexpr std::array<GLfloat, 8> kVerts = {-1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f};
            glGenVertexArrays(1, &m_vao);
            glGenBuffers(1, &m_vbo);
            glBindVertexArray(m_vao);
            glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
            glBufferData(GL_ARRAY_BUFFER, sizeof(kVerts), kVerts.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(GLfloat), nullptr);
            glBindVertexArray(0);
            return true;
        }

        void blitFull(GLuint tex, float alpha = 1.0f, bool blend = false) const {
            blitRect(tex, {0, 0, 1, 1}, {0, 0, 1, 1}, alpha, blend);
        }

        void blitRect(GLuint tex, const Hyprutils::Math::CBox& srcNorm, const Hyprutils::Math::CBox& dstNorm, float alpha = 1.0f, bool blend = true) const {
            glViewport(0, 0, gWidth, gHeight);
            glDisable(GL_SCISSOR_TEST);
            if (blend) {
                glEnable(GL_BLEND);
                glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            } else {
                glDisable(GL_BLEND);
            }
            glUseProgram(m_prog);
            glBindVertexArray(m_vao);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex);
            glUniform1i(m_uTex, 0);
            glUniform4f(m_uSrcRect, static_cast<float>(srcNorm.x), static_cast<float>(srcNorm.y), static_cast<float>(srcNorm.w), static_cast<float>(srcNorm.h));
            glUniform4f(m_uDstRect, static_cast<float>(dstNorm.x), static_cast<float>(dstNorm.y), static_cast<float>(dstNorm.w), static_cast<float>(dstNorm.h));
            glUniform1f(m_uAlpha, alpha);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }

        ~CBlitHelper() {
            if (m_vbo)
                glDeleteBuffers(1, &m_vbo);
            if (m_vao)
                glDeleteVertexArrays(1, &m_vao);
            if (m_prog)
                glDeleteProgram(m_prog);
        }

      private:
        static GLuint compile(GLenum type, const char* src) {
            GLuint s = glCreateShader(type);
            glShaderSource(s, 1, &src, nullptr);
            glCompileShader(s);
            GLint ok = GL_FALSE;
            glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                glDeleteShader(s);
                return 0;
            }
            return s;
        }

        GLuint m_prog     = 0;
        GLuint m_vao      = 0;
        GLuint m_vbo      = 0;
        GLint  m_uTex     = -1;
        GLint  m_uSrcRect = -1;
        GLint  m_uDstRect = -1;
        GLint  m_uAlpha   = -1;
    };

    Hyprutils::Math::CBox normBox(const Hyprutils::Math::CBox& b) {
        return {b.x / gWidth, b.y / gHeight, b.w / gWidth, b.h / gHeight};
    }

    Hyprutils::Math::CBox lerpBox(const Hyprutils::Math::CBox& a, const Hyprutils::Math::CBox& b, float t) {
        return {
            lerp(static_cast<float>(a.x), static_cast<float>(b.x), t),
            lerp(static_cast<float>(a.y), static_cast<float>(b.y), t),
            lerp(static_cast<float>(a.w), static_cast<float>(b.w), t),
            lerp(static_cast<float>(a.h), static_cast<float>(b.h), t),
        };
    }

    // Downscale RGBA8 image cleanly with box filter for crisp posters & filmstrips
    std::vector<uint8_t> downscaleRGBA(const uint8_t* src, int srcW, int srcH, int dstW, int dstH) {
        std::vector<uint8_t> out(static_cast<size_t>(dstW) * dstH * 4, 255);
        const float          sx = static_cast<float>(srcW) / dstW;
        const float          sy = static_cast<float>(srcH) / dstH;
        for (int y = 0; y < dstH; ++y) {
            const int y0 = std::clamp(static_cast<int>(y * sy), 0, srcH - 1);
            const int y1 = std::clamp(static_cast<int>((y + 1) * sy), y0 + 1, srcH);
            for (int x = 0; x < dstW; ++x) {
                const int x0 = std::clamp(static_cast<int>(x * sx), 0, srcW - 1);
                const int x1 = std::clamp(static_cast<int>((x + 1) * sx), x0 + 1, srcW);
                uint32_t  r = 0, g = 0, b = 0, a = 0, cnt = 0;
                for (int yy = y0; yy < y1; ++yy) {
                    const uint8_t* row = src + static_cast<size_t>(yy) * srcW * 4;
                    for (int xx = x0; xx < x1; ++xx) {
                        r += row[xx * 4 + 0];
                        g += row[xx * 4 + 1];
                        b += row[xx * 4 + 2];
                        a += row[xx * 4 + 3];
                        ++cnt;
                    }
                }
                const size_t idx = (static_cast<size_t>(y) * dstW + x) * 4;
                out[idx + 0]     = static_cast<uint8_t>(r / cnt);
                out[idx + 1]     = static_cast<uint8_t>(g / cnt);
                out[idx + 2]     = static_cast<uint8_t>(b / cnt);
                out[idx + 3]     = static_cast<uint8_t>(a / cnt);
            }
        }
        return out;
    }

    std::string jsonEscape(std::string_view s) {
        std::string out;
        out.reserve(s.size() + 32);
        for (char c : s) {
            switch (c) {
                case '\"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (static_cast<unsigned char>(c) < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                        out += buf;
                    } else {
                        out.push_back(c);
                    }
                    break;
            }
        }
        return out;
    }

    void writeManifest(const fs::path& outDir, const SSceneLayout& layout) {
        std::ostringstream js;
        js << "{\n";
        js << "  \"version\": \"0.4.0\",\n";
        js << "  \"resolution\": { \"width\": " << gWidth << ", \"height\": " << gHeight << " },\n";
        js << "  \"fixtures\": {\n";
        js << "    \"wallpaper\": \"fixtures/wallpaper.png\",\n";
        js << "    \"workspace_a\": \"fixtures/workspace_a.png\",\n";
        js << "    \"workspace_b\": \"fixtures/workspace_b.png\",\n";
        js << "    \"desktop_base\": \"fixtures/desktop_base.png\",\n";
        js << "    \"window_target\": \"fixtures/window_target.png\",\n";
        js << "    \"special_ws\": \"fixtures/special_ws.png\",\n";
        js << "    \"notification\": \"fixtures/notification.png\"\n";
        js << "  },\n";
        js << "  \"layout\": {\n";
        auto emitBox = [&](const char* name, const Hyprutils::Math::CBox& b, bool comma) {
            js << "    \"" << name << "\": { \"x\": " << b.x << ", \"y\": " << b.y << ", \"w\": " << b.w << ", \"h\": " << b.h << " }" << (comma ? "," : "") << "\n";
        };
        emitBox("anchorBox", layout.anchorBox, true);
        emitBox("targetBox", layout.targetBox, true);
        emitBox("floatBox", layout.floatBox, true);
        emitBox("fullscreenBox", layout.fullscreenBox, true);
        emitBox("specialBox", layout.specialBox, true);
        emitBox("notifBox", layout.notifBox, true);
        js << "    \"rounding\": " << layout.rounding << ",\n";
        js << "    \"notifRounding\": " << layout.notifRounding << "\n";
        js << "  },\n";

        js << "  \"shaders\": {\n";
        js << "    \"blur\": \"" << jsonEscape(Shaders::BLUR_FRAG) << "\",\n";
        js << "    \"composite\": \"" << jsonEscape(Shaders::COMPOSITE_FRAG) << "\",\n";
        js << "    \"transition_fx\": \"" << jsonEscape(Shaders::TRANSITION_FX_FRAG) << "\",\n";
        js << "    \"special_fx\": \"" << jsonEscape(Shaders::SPECIAL_FX_FRAG) << "\",\n";
        js << "    \"flame_wrap\": \"" << jsonEscape(Shaders::FLAME_WRAP_FRAG) << "\",\n";
        js << "    \"window_snapshot\": \"" << jsonEscape(Shaders::WINDOW_SNAPSHOT_FRAG) << "\",\n";
        js << "    \"window_reactive\": \"" << jsonEscape(Shaders::WINDOW_REACTIVE_FRAG) << "\"\n";
        js << "  },\n";

        js << "  \"effects\": [\n";
        for (size_t i = 0; i < EFFECT_REGISTRY.size(); ++i) {
            const auto& e      = EFFECT_REGISTRY[i];
            const auto  prefix = std::string("assets/") + std::string(e.categorySlug) + "/" + std::string(e.id);
            js << "    {\n";
            js << "      \"id\": \"" << jsonEscape(e.id) << "\",\n";
            js << "      \"label\": \"" << jsonEscape(e.label) << "\",\n";
            js << "      \"category\": \"" << jsonEscape(e.categorySlug) << "\",\n";
            js << "      \"categoryLabel\": \"" << jsonEscape(e.categoryLabel) << "\",\n";
            js << "      \"tier\": \"" << jsonEscape(e.tier) << "\",\n";
            js << "      \"keybind\": \"" << jsonEscape(e.keybindHint) << "\",\n";
            js << "      \"configKey\": \"" << jsonEscape(e.configKey) << "\",\n";
            js << "      \"durationKey\": \"" << jsonEscape(e.durationKey) << "\",\n";
            js << "      \"shaderProgram\": \"" << jsonEscape(e.shaderProgram) << "\",\n";
            js << "      \"shaderMode\": " << e.shaderMode << ",\n";
            js << "      \"defaultDuration\": " << e.defaultDuration << ",\n";
            js << "      \"supportsReverse\": " << (e.supportsReverse ? "true" : "false") << ",\n";
            js << "      \"forwardLabel\": \"" << jsonEscape(e.forwardLabel) << "\",\n";
            js << "      \"reverseLabel\": \"" << jsonEscape(e.reverseLabel) << "\",\n";
            js << "      \"styleTag\": \"" << jsonEscape(e.styleTag) << "\",\n";
            js << "      \"description\": \"" << jsonEscape(e.description) << "\",\n";
            js << "      \"assets\": {\n";
            js << "        \"video\": \"" << prefix << ".webm\",\n";
            js << "        \"poster\": \"" << prefix << "-poster.png\",\n";
            js << "        \"filmstrip\": \"" << prefix << "-strip.png\"\n";
            js << "      }\n";
            js << "    }" << (i + 1 < EFFECT_REGISTRY.size() ? "," : "") << "\n";
        }
        js << "  ]\n";
        js << "}\n";

        fs::create_directories(outDir);
        std::ofstream out(outDir / "manifest.json");
        out << js.str();
    }

    struct SFixtures {
        GLuint wallpaper    = 0;
        GLuint workspaceA   = 0;
        GLuint workspaceB   = 0;
        GLuint desktopBase  = 0;
        GLuint windowTarget = 0;
        GLuint specialWS    = 0;
        GLuint notification = 0;

        bool load(const fs::path& dir) {
            auto loadOne = [&](const char* name, GLuint& dst, bool premul) -> bool {
                SImageRGBA img;
                if (!loadPNG(dir / name, img, premul))
                    return false;
                dst = uploadTexture(img);
                return dst != 0;
            };
            return loadOne("wallpaper.png", wallpaper, false) &&
                   loadOne("workspace_a.png", workspaceA, false) &&
                   loadOne("workspace_b.png", workspaceB, false) &&
                   loadOne("desktop_base.png", desktopBase, false) &&
                   loadOne("window_target.png", windowTarget, true) &&
                   loadOne("special_ws.png", specialWS, true) &&
                   loadOne("notification.png", notification, true);
        }

        ~SFixtures() {
            GLuint texs[] = {wallpaper, workspaceA, workspaceB, desktopBase, windowTarget, specialWS, notification};
            for (GLuint t : texs)
                if (t)
                    glDeleteTextures(1, &t);
        }
    };

    void renderEffectFrame(CTransitionShader& shader, const CBlitHelper& blit, const SFixtures& fx, const SSceneLayout& layout, const SEffectMeta& meta,
                           float progress, bool reverse, float timeSec) {
        const Hyprutils::Math::Vector2D res{static_cast<double>(gWidth), static_cast<double>(gHeight)};
        const SColorRGB                 accent1{0.6549f, 0.5451f, 0.9804f}; // #a78bfa
        const SColorRGB                 accent2{0.2196f, 0.7412f, 0.9725f}; // #38bdf8
        const float                     dpr = (gHeight > gWidth) ? 1.45f : 1.0f;

        glClearColor(0.03f, 0.03f, 0.06f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        switch (meta.category) {
            case eEffectCategory::WORKSPACE: {
                STransitionConfig cfg;
                cfg.effect   = parseEffect(meta.id);
                cfg.duration = meta.defaultDuration;
                const auto   frame = evaluateTransition(cfg, progress * cfg.duration, reverse);
                const GLuint oldT  = reverse ? fx.workspaceB : fx.workspaceA;
                const GLuint newT  = reverse ? fx.workspaceA : fx.workspaceB;
                shader.draw(oldT, newT, res, dpr, frame, true, false);
                break;
            }
            case eEffectCategory::SPECIAL: {
                blit.blitFull(fx.workspaceA, 1.0f, false);
                SSpecialFrame sf;
                sf.effect    = parseSpecialEffect(meta.id);
                sf.accent    = accent1;
                sf.progress  = progress;
                sf.timeSec   = timeSec;
                sf.revealing = !reverse;
                shader.drawSpecial(fx.specialWS, res, sf);
                break;
            }
            case eEffectCategory::WINDOW_OPEN:
            case eEffectCategory::WINDOW_CLOSE:
            case eEffectCategory::WINDOW_MOVE_WS: {
                blit.blitFull(fx.desktopBase, 1.0f, false);
                SWindowSnapshotFrame wf;
                wf.mode     = meta.shaderMode;
                wf.progress = progress;
                wf.timeSec  = timeSec;
                wf.rounding = layout.rounding;
                wf.accent   = accent1;
                wf.accent2  = accent2;
                shader.drawWindowSnapshot(fx.windowTarget, res, layout.targetBox, dpr, wf);
                break;
            }
            case eEffectCategory::WINDOW_FOCUS: {
                blit.blitFull(fx.desktopBase, 1.0f, false);
                blit.blitFull(fx.windowTarget, 1.0f, true);
                SWindowReactiveFrame rf;
                rf.mode     = meta.shaderMode;
                rf.progress = progress;
                rf.timeSec  = timeSec;
                rf.rounding = layout.rounding;
                rf.flag     = true;
                rf.accent   = accent1;
                rf.accent2  = accent2;
                shader.drawWindowReactive(res, layout.targetBox, dpr, rf);
                break;
            }
            case eEffectCategory::WINDOW_FULLSCREEN: {
                blit.blitFull(fx.desktopBase, 1.0f, false);
                const float e     = easePower3Out(progress);
                const auto  box   = reverse ? lerpBox(layout.fullscreenBox, layout.targetBox, e) : lerpBox(layout.targetBox, layout.fullscreenBox, e);
                const float round = reverse ? lerp(0.0f, layout.rounding, e) : lerp(layout.rounding, 0.0f, e);
                blit.blitRect(fx.windowTarget, normBox(layout.targetBox), normBox(box), 1.0f, true);

                SWindowReactiveFrame rf;
                rf.mode     = meta.shaderMode;
                rf.progress = progress;
                rf.timeSec  = timeSec;
                rf.rounding = round;
                rf.flag     = !reverse;
                rf.accent   = accent1;
                rf.accent2  = accent2;
                shader.drawWindowReactive(res, box, dpr, rf);
                break;
            }
            case eEffectCategory::WINDOW_FLOAT: {
                blit.blitFull(fx.desktopBase, 1.0f, false);
                const float e   = easePower3Out(progress);
                const auto  box = reverse ? lerpBox(layout.floatBox, layout.targetBox, e) : lerpBox(layout.targetBox, layout.floatBox, e);
                blit.blitRect(fx.windowTarget, normBox(layout.targetBox), normBox(box), 1.0f, true);

                SWindowReactiveFrame rf;
                rf.mode     = meta.shaderMode;
                rf.progress = progress;
                rf.timeSec  = timeSec;
                rf.rounding = layout.rounding;
                rf.flag     = !reverse;
                rf.accent   = accent1;
                rf.accent2  = accent2;
                shader.drawWindowReactive(res, box, dpr, rf);
                break;
            }
            case eEffectCategory::NOTIFICATION: {
                blit.blitFull(fx.workspaceA, 1.0f, false);
                blit.blitFull(fx.notification, 1.0f, true);

                SFlameWrapConfig fc;
                fc.flameColor      = accent1;
                fc.intensity       = 1.20f;
                fc.spread          = 14.0f;
                fc.height          = (gHeight > gWidth) ? 145.0f : 112.0f;
                fc.scale           = 0.55f;
                fc.speed           = 0.95f;
                fc.radius          = layout.notifRounding / dpr;
                fc.ember           = 1.08f;
                fc.turbulence      = 0.62f;
                fc.turbulenceScale = 1.60f;
                fc.turbulenceReach = 7.0f;
                fc.sparks          = 0.55f;
                shader.drawFlameWrap(res, layout.notifBox, dpr, timeSec, 1.0f, 0, fc);
                break;
            }
        }
    }

} // namespace

int main(int argc, char** argv) {
    fs::path    fixturesDir  = "docs/showcase/fixtures";
    fs::path    outDir       = "docs/showcase";
    fs::path    promoOut     = "";
    fs::path    hudDir       = "";
    fs::path    previewDir   = "";
    std::string filter       = "all";
    std::string tierFilter   = "all";
    bool        manifestOnly = false;
    bool        noVideo      = false;
    bool        portrait     = false;
    bool        noIntro      = false;
    int         fps          = 60;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--fixtures" && i + 1 < argc)
            fixturesDir = argv[++i];
        else if (arg == "--out" && i + 1 < argc)
            outDir = argv[++i];
        else if (arg == "--promo-out" && i + 1 < argc)
            promoOut = argv[++i];
        else if (arg == "--hud-dir" && i + 1 < argc)
            hudDir = argv[++i];
        else if (arg == "--save-preview" && i + 1 < argc)
            previewDir = argv[++i];
        else if (arg == "--filter" && i + 1 < argc)
            filter = argv[++i];
        else if (arg == "--tier" && i + 1 < argc)
            tierFilter = argv[++i];
        else if (arg == "--fps" && i + 1 < argc)
            fps = std::clamp(std::atoi(argv[++i]), 15, 120);
        else if (arg == "--portrait")
            portrait = true;
        else if (arg == "--no-intro")
            noIntro = true;
        else if (arg == "--manifest-only")
            manifestOnly = true;
        else if (arg == "--no-video")
            noVideo = true;
        else if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: render_showcase [--fixtures DIR] [--out DIR] [--portrait] [--filter all|cat|id] [--tier all|top-level|sub-level]\n"
                         "                       [--fps 60] [--manifest-only] [--no-video] [--promo-out FILE.mp4 --hud-dir DIR]\n";
            return 0;
        }
    }

    if (portrait) {
        gWidth  = 1080;
        gHeight = 1920;
    }

    SSceneLayout layout = portrait ? SSceneLayout::forPortrait() : SSceneLayout{};

    if (promoOut.empty()) {
        writeManifest(outDir, layout);
        std::cout << "[render_showcase] Wrote manifest: " << (outDir / "manifest.json") << " (" << EFFECT_REGISTRY.size() << " effects)\n";
        if (manifestOnly)
            return 0;
    }

    SHeadlessEGL egl;
    if (!egl.init())
        return 1;

    CTransitionShader shader;
    CBlitHelper       blit;
    if (!shader.init() || !blit.init()) {
        std::fprintf(stderr, "[render_showcase] Failed to compile GLES3 shaders\n");
        return 1;
    }

    SFixtures fx;
    if (!fx.load(fixturesDir)) {
        std::fprintf(stderr, "[render_showcase] Failed to load fixtures from %s\n", fixturesDir.c_str());
        return 1;
    }

    // Create gWidth x gHeight RGBA8 offscreen FBO
    GLuint fbo = 0, colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, gWidth, gHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[render_showcase] Offscreen FBO incomplete!\n");
        return 1;
    }

    std::vector<uint8_t> frameBuf(static_cast<size_t>(gWidth) * gHeight * 4);

    // -------------------------------------------------------------------------
    // Mode A: Single Stitched Promo Reel (Portrait TikTok/Reels/Shorts or Landscape)
    // -------------------------------------------------------------------------
    if (!promoOut.empty()) {
        fs::create_directories(promoOut.parent_path());

        std::vector<const SEffectMeta*> selected;
        for (const auto& meta : EFFECT_REGISTRY) {
            if (tierFilter != "all" && meta.tier != tierFilter)
                continue;
            if (filter != "all" && filter != meta.id && filter != meta.categorySlug)
                continue;
            selected.push_back(&meta);
        }
        if (selected.empty()) {
            std::fprintf(stderr, "[render_showcase] No effects matched filter=%s tier=%s\n", filter.c_str(), tierFilter.c_str());
            return 1;
        }

        auto loadOptTex = [&](const fs::path& p, bool premul) -> GLuint {
            if (hudDir.empty() || !fs::exists(p))
                return 0;
            SImageRGBA img;
            if (!loadPNG(p, img, premul))
                return 0;
            return uploadTexture(img);
        };

        std::ostringstream cmd;
        cmd << "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s " << gWidth << "x" << gHeight << " -r " << fps
            << " -i - -c:v libx264 -preset medium -crf 18 -pix_fmt yuv420p -movflags +faststart -an \"" << promoOut.string() << "\"";

        FILE* pipe = popen(cmd.str().c_str(), "w");
        if (!pipe) {
            std::fprintf(stderr, "[render_showcase] Failed to spawn ffmpeg for promo %s\n", promoOut.c_str());
            return 1;
        }

        const float dt          = 1.0f / static_cast<float>(fps);
        float       t           = 0.0f;
        uint64_t    totalFrames = 0;

        auto writeCurrentFbo = [&]() {
            glFinish();
            glReadPixels(0, 0, gWidth, gHeight, GL_RGBA, GL_UNSIGNED_BYTE, frameBuf.data());
            std::fwrite(frameBuf.data(), 1, frameBuf.size(), pipe);
            ++totalFrames;
        };

        // Optional Intro Title Card
        if (!noIntro) {
            GLuint introTex = loadOptTex(hudDir / "intro.png", false);
            if (introTex) {
                const int introF = static_cast<int>(std::round(1.25f * fps));
                const int fadeF  = static_cast<int>(std::round(0.22f * fps));
                for (int f = 0; f < introF; ++f) {
                    float a = 1.0f;
                    if (f < fadeF)
                        a = easePower3Out(static_cast<float>(f) / fadeF);
                    else if (f >= introF - fadeF)
                        a = easePower3Out(static_cast<float>(introF - 1 - f) / fadeF);

                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glClearColor(0.03f, 0.03f, 0.06f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    blit.blitFull(introTex, a, true);
                    writeCurrentFbo();
                    if (!previewDir.empty() && f == introF / 2)
                        savePNG(previewDir / "preview_intro.png", gWidth, gHeight, frameBuf.data());
                    t += dt;
                }
                glDeleteTextures(1, &introTex);
            }
        }

        // Render every selected effect sequentially with its bottom-right glassmorphic HUD badge
        for (size_t idx = 0; idx < selected.size(); ++idx) {
            const auto& meta   = *selected[idx];
            GLuint      hudTex = loadOptTex(hudDir / (std::string("hud_") + std::string(meta.id) + ".png"), true);

            const float animSec   = std::clamp(meta.defaultDuration * 1.40f, 0.48f, 0.80f);
            const int   dwellPre  = static_cast<int>(std::round(0.20f * fps));
            const int   animF     = static_cast<int>(std::round(animSec * fps));
            const int   dwellMid  = static_cast<int>(std::round(0.26f * fps));
            const int   dwellPost = static_cast<int>(std::round(0.22f * fps));
            const int   hudFadeF  = static_cast<int>(std::round(0.14f * fps));

            int clipTotalF = 0;
            if (meta.category == eEffectCategory::NOTIFICATION)
                clipTotalF = static_cast<int>(std::round(1.90f * fps));
            else if (meta.supportsReverse)
                clipTotalF = dwellPre + animF + dwellMid + animF + dwellPost;
            else
                clipTotalF = dwellPre + animF + dwellMid + dwellPost;

            int clipFrame = 0;
            auto emitClipFrame = [&](float prog, bool rev) {
                float hudAlpha = 1.0f;
                if (clipFrame < hudFadeF)
                    hudAlpha = easePower3Out(static_cast<float>(clipFrame) / std::max(hudFadeF, 1));
                else if (clipFrame >= clipTotalF - hudFadeF)
                    hudAlpha = easePower3Out(static_cast<float>(clipTotalF - 1 - clipFrame) / std::max(hudFadeF, 1));

                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                renderEffectFrame(shader, blit, fx, layout, meta, prog, rev, t);
                if (hudTex)
                    blit.blitFull(hudTex, hudAlpha, true);
                writeCurrentFbo();

                if (!previewDir.empty() && !rev && std::fabs(prog - 0.45f) < (1.0f / std::max(animF, 1))) {
                    if (meta.id == "chromatic-portal" || meta.id == "ember-vaporize" || meta.id == "holo-materialize" || meta.id == "flame-wrap") {
                        savePNG(previewDir / (std::string("preview_") + std::string(meta.id) + ".png"), gWidth, gHeight, frameBuf.data());
                    }
                }
                ++clipFrame;
                t += dt;
            };

            if (meta.category == eEffectCategory::NOTIFICATION) {
                for (int f = 0; f < clipTotalF; ++f)
                    emitClipFrame(static_cast<float>(f) / std::max(clipTotalF - 1, 1), false);
            } else {
                for (int f = 0; f < dwellPre; ++f)
                    emitClipFrame(0.0f, false);
                for (int f = 0; f < animF; ++f)
                    emitClipFrame(static_cast<float>(f) / std::max(animF - 1, 1), false);
                for (int f = 0; f < dwellMid; ++f)
                    emitClipFrame(1.0f, false);
                if (meta.supportsReverse) {
                    for (int f = 0; f < animF; ++f)
                        emitClipFrame(static_cast<float>(f) / std::max(animF - 1, 1), true);
                    for (int f = 0; f < dwellPost; ++f)
                        emitClipFrame(1.0f, true);
                } else {
                    for (int f = 0; f < dwellPost; ++f)
                        emitClipFrame(1.0f, false);
                }
            }

            if (hudTex)
                glDeleteTextures(1, &hudTex);

            std::cout << "  [" << (idx + 1) << "/" << selected.size() << "] " << meta.categorySlug << "/" << meta.id << " (" << clipTotalF << " frames)\n";
        }

        // Optional Outro Card
        if (!noIntro) {
            GLuint outroTex = loadOptTex(hudDir / "outro.png", false);
            if (outroTex) {
                const int outroF = static_cast<int>(std::round(1.45f * fps));
                const int fadeF  = static_cast<int>(std::round(0.24f * fps));
                for (int f = 0; f < outroF; ++f) {
                    float a = 1.0f;
                    if (f < fadeF)
                        a = easePower3Out(static_cast<float>(f) / fadeF);
                    else if (f >= outroF - fadeF)
                        a = easePower3Out(static_cast<float>(outroF - 1 - f) / fadeF);

                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glClearColor(0.03f, 0.03f, 0.06f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    blit.blitFull(outroTex, a, true);
                    writeCurrentFbo();
                    t += dt;
                }
                glDeleteTextures(1, &outroTex);
            }
        }

        const int rc = pclose(pipe);
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &colorTex);
        shader.destroy();

        if (rc != 0) {
            std::fprintf(stderr, "[render_showcase] ffmpeg exited with %d\n", rc);
            return 1;
        }

        const float secs = static_cast<float>(totalFrames) / static_cast<float>(fps);
        std::cout << "[render_showcase] Promo reel complete: " << promoOut << " (" << gWidth << "x" << gHeight << " @ " << fps << "fps, " << secs << "s, "
                  << selected.size() << " effects)\n";
        return 0;
    }

    // -------------------------------------------------------------------------
    // Mode B: Per-Effect Static Assets (.webm + 5-frame filmstrip + poster)
    // -------------------------------------------------------------------------
    size_t renderedCount = 0;

    for (const auto& meta : EFFECT_REGISTRY) {
        if (tierFilter != "all" && meta.tier != tierFilter)
            continue;
        if (filter != "all" && filter != meta.id && filter != meta.categorySlug)
            continue;

        const fs::path catDir     = outDir / "assets" / std::string(meta.categorySlug);
        const fs::path videoPath  = catDir / (std::string(meta.id) + ".webm");
        const fs::path posterPath = catDir / (std::string(meta.id) + "-poster.png");
        const fs::path stripPath  = catDir / (std::string(meta.id) + "-strip.png");
        fs::create_directories(catDir);

        // 1. Render 5-frame horizontal contact filmstrip + peak hero poster
        const int                      kTileW = portrait ? 216 : 384;
        const int                      kTileH = portrait ? 384 : 216;
        constexpr int                  kGap   = 4;
        constexpr std::array<float, 5> kStops = {0.14f, 0.32f, 0.50f, 0.68f, 0.86f};
        const int                      stripW = kTileW * 5 + kGap * 4;
        std::vector<uint8_t>           stripBuf(static_cast<size_t>(stripW) * kTileH * 4, 255);
        for (size_t p = 0; p < stripBuf.size(); p += 4) {
            stripBuf[p + 0] = 22;
            stripBuf[p + 1] = 24;
            stripBuf[p + 2] = 40;
            stripBuf[p + 3] = 255;
        }

        for (int s = 0; s < 5; ++s) {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            renderEffectFrame(shader, blit, fx, layout, meta, kStops[static_cast<size_t>(s)], false, kStops[static_cast<size_t>(s)] * 2.2f);
            glFinish();
            glReadPixels(0, 0, gWidth, gHeight, GL_RGBA, GL_UNSIGNED_BYTE, frameBuf.data());

            auto      thumb = downscaleRGBA(frameBuf.data(), gWidth, gHeight, kTileW, kTileH);
            const int xOff  = s * (kTileW + kGap);
            for (int y = 0; y < kTileH; ++y) {
                std::memcpy(stripBuf.data() + (static_cast<size_t>(y) * stripW + xOff) * 4, thumb.data() + static_cast<size_t>(y) * kTileW * 4,
                            static_cast<size_t>(kTileW) * 4);
            }

            if (s == 2) {
                const int pw     = portrait ? 360 : 640;
                const int ph     = portrait ? 640 : 360;
                auto      poster = downscaleRGBA(frameBuf.data(), gWidth, gHeight, pw, ph);
                savePNG(posterPath, pw, ph, poster.data());
            }
        }
        savePNG(stripPath, stripW, kTileH, stripBuf.data());

        // 2. Render exact 60fps looping WebM video via ffmpeg pipe
        if (!noVideo) {
            std::ostringstream cmd;
            cmd << "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s " << gWidth << "x" << gHeight << " -r " << fps
                << " -i - -c:v libvpx-vp9 -b:v 0 -crf 28 -deadline good -cpu-used 4 -pix_fmt yuv420p -an \"" << videoPath.string() << "\"";

            FILE* pipe = popen(cmd.str().c_str(), "w");
            if (!pipe) {
                std::fprintf(stderr, "[render_showcase] Failed to spawn ffmpeg for %s\n", std::string(meta.id).c_str());
                return 1;
            }

            auto emitFrame = [&](float prog, bool rev, float tSec) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                renderEffectFrame(shader, blit, fx, layout, meta, prog, rev, tSec);
                glFinish();
                glReadPixels(0, 0, gWidth, gHeight, GL_RGBA, GL_UNSIGNED_BYTE, frameBuf.data());
                std::fwrite(frameBuf.data(), 1, frameBuf.size(), pipe);
            };

            const float dt = 1.0f / static_cast<float>(fps);
            float       t  = 0.0f;

            if (meta.category == eEffectCategory::NOTIFICATION) {
                const int totalFrames = static_cast<int>(std::round(meta.defaultDuration * fps));
                for (int f = 0; f < totalFrames; ++f) {
                    emitFrame(static_cast<float>(f) / std::max(totalFrames - 1, 1), false, t);
                    t += dt;
                }
            } else {
                const float animSec  = std::clamp(meta.defaultDuration * 1.35f, 0.42f, 0.85f);
                const int   dwellPre = static_cast<int>(std::round(0.30f * fps));
                const int   animF    = static_cast<int>(std::round(animSec * fps));
                const int   dwellMid = static_cast<int>(std::round(0.45f * fps));

                for (int f = 0; f < dwellPre; ++f) {
                    emitFrame(0.0f, false, t);
                    t += dt;
                }
                for (int f = 0; f < animF; ++f) {
                    emitFrame(static_cast<float>(f) / std::max(animF - 1, 1), false, t);
                    t += dt;
                }
                for (int f = 0; f < dwellMid; ++f) {
                    emitFrame(1.0f, false, t);
                    t += dt;
                }

                if (meta.supportsReverse) {
                    for (int f = 0; f < animF; ++f) {
                        emitFrame(static_cast<float>(f) / std::max(animF - 1, 1), true, t);
                        t += dt;
                    }
                    for (int f = 0; f < dwellPre; ++f) {
                        emitFrame(1.0f, true, t);
                        t += dt;
                    }
                }
            }

            const int rc = pclose(pipe);
            if (rc != 0) {
                std::fprintf(stderr, "[render_showcase] ffmpeg exited with %d for %s\n", rc, std::string(meta.id).c_str());
                return 1;
            }
        }

        ++renderedCount;
        std::cout << "  [" << renderedCount << "] " << meta.categorySlug << "/" << meta.id << " -> strip + poster" << (noVideo ? "" : " + webm") << "\n";
    }

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &colorTex);
    shader.destroy();

    std::cout << "[render_showcase] Completed " << renderedCount << " effects.\n";
    return 0;
}
