#pragma once

namespace HyprTransitions::Shaders {

    inline constexpr const char* FULLSCREEN_VERT = R"GLSL(#version 300 es
precision highp float;

layout(location = 0) in vec2 a_pos;
out vec2 v_uv;

void main() {
    v_uv = a_pos * 0.5 + 0.5;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
)GLSL";

    // Separable 13-tap Gaussian blur (7 hardware-bilinear fetches) operating on premultiplied RGBA.
    inline constexpr const char* BLUR_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform sampler2D u_tex;
uniform vec2 u_dir;

void main() {
    const float w0 = 0.19648255;
    const float w1 = 0.29690696;
    const float w2 = 0.09447039;
    const float w3 = 0.01038136;

    const float o1 = 0.47058824;
    const float o2 = 1.11764706;
    const float o3 = 1.82352941;

    vec4 sum = texture(u_tex, v_uv) * w0;
    sum += texture(u_tex, clamp(v_uv + u_dir * o1, vec2(0.0005), vec2(0.9995))) * w1;
    sum += texture(u_tex, clamp(v_uv - u_dir * o1, vec2(0.0005), vec2(0.9995))) * w1;
    sum += texture(u_tex, clamp(v_uv + u_dir * o2, vec2(0.0005), vec2(0.9995))) * w2;
    sum += texture(u_tex, clamp(v_uv - u_dir * o2, vec2(0.0005), vec2(0.9995))) * w2;
    sum += texture(u_tex, clamp(v_uv + u_dir * o3, vec2(0.0005), vec2(0.9995))) * w3;
    sum += texture(u_tex, clamp(v_uv - u_dir * o3, vec2(0.0005), vec2(0.9995))) * w3;

    fragColor = sum;
}
)GLSL";

    // Dual-scene scale/opacity compositor (Zoom Through & Zoom Out).
    inline constexpr const char* COMPOSITE_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform sampler2D u_texOld;
uniform sampler2D u_texNew;
uniform vec2 u_resolution;

uniform float u_oldScale;
uniform float u_oldAlpha;
uniform float u_newScale;
uniform float u_newAlpha;
uniform int u_newOnTop;
uniform int u_opaqueOutput;

vec4 sampleScaled(sampler2D tex, vec2 uv, float scale, float alpha) {
    if (alpha <= 0.0005 || scale <= 0.001) {
        return vec4(0.0);
    }

    vec2 suv = (uv - 0.5) / scale + 0.5;
    vec2 px = vec2(1.5) / max(u_resolution * scale, vec2(1.0));
    float mx = smoothstep(0.0, px.x, suv.x) * (1.0 - smoothstep(1.0 - px.x, 1.0, suv.x));
    float my = smoothstep(0.0, px.y, suv.y) * (1.0 - smoothstep(1.0 - px.y, 1.0, suv.y));
    float mask = mx * my;
    if (mask <= 0.0001) {
        return vec4(0.0);
    }

    vec4 c = texture(tex, clamp(suv, vec2(0.0), vec2(1.0)));
    return c * (alpha * mask);
}

vec4 blendOver(vec4 top, vec4 bottom) {
    return top + bottom * (1.0 - top.a);
}

void main() {
    vec4 sOld = sampleScaled(u_texOld, v_uv, u_oldScale, u_oldAlpha);
    vec4 sNew = sampleScaled(u_texNew, v_uv, u_newScale, u_newAlpha);

    vec4 combined = (u_newOnTop != 0) ? blendOver(sNew, sOld) : blendOver(sOld, sNew);

    if (u_opaqueOutput != 0) {
        fragColor = vec4(combined.rgb, 1.0);
    } else {
        fragColor = combined;
    }
}
)GLSL";

    // Dual-scene stylized workspace transitions:
    //   mode 0 = Bend (3D perspective cube-face hinge fold)
    //   mode 1 = Chromatic Portal (refractive RGB shockwave portal)
    inline constexpr const char* TRANSITION_FX_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform sampler2D u_texOld;
uniform sampler2D u_texNew;
uniform vec2 u_resolution;

uniform int u_mode;
uniform float u_progress;
uniform int u_reverse;
uniform int u_opaqueOutput;

float easeInOutCubic(float u) {
    u = clamp(u, 0.0, 1.0);
    return (u < 0.5) ? (4.0 * u * u * u) : (1.0 - pow(-2.0 * u + 2.0, 3.0) * 0.5);
}

float boundsMask(vec2 uv) {
    vec2 px = vec2(1.5) / max(u_resolution, vec2(1.0));
    float mx = smoothstep(0.0, px.x, uv.x) * (1.0 - smoothstep(1.0 - px.x, 1.0, uv.x));
    float my = smoothstep(0.0, px.y, uv.y) * (1.0 - smoothstep(1.0 - px.y, 1.0, uv.y));
    return mx * my;
}

vec4 sampleMasked(sampler2D tex, vec2 uv) {
    float m = boundsMask(uv);
    if (m <= 0.0001) return vec4(0.0);
    return texture(tex, clamp(uv, vec2(0.0), vec2(1.0))) * m;
}

// Mode 0: Canvas UI-inspired 3D Bend (perspective cube/sheet hinge across moving crease)
vec4 renderBend(vec2 uv) {
    float p = easeInOutCubic(u_progress);
    float dir = (u_reverse != 0) ? -1.0 : 1.0;

    // Work in canonical left-moving seam space, mirror X when reversing
    float x = (dir > 0.0) ? uv.x : (1.0 - uv.x);
    float seam = 1.0 - p; // Moves from 1.0 -> 0.0

    // Subtle global tilt/perspective squeeze near the fold edge
    float perspStrength = 0.24;
    vec4 col = vec4(0.0);
    float shade = 1.0;

    if (x < seam) {
        // Outgoing face turning away from camera (width shrinks from 1 -> 0)
        float w = max(seam, 0.0001);
        float localU = x / w;
        // Perspective depth increases away from the hinge seam
        float depth = (1.0 - localU) * sin(p * 1.5707963) * perspStrength;
        float sy = (uv.y - 0.5) / max(1.0 - depth, 0.35) + 0.5;
        // Subtle barrel curve right into the crease
        float curvedU = mix(localU, pow(localU, 1.0 + 0.35 * sin(p * 3.14159265)), 0.45);
        float sampleX = (dir > 0.0) ? curvedU : (1.0 - curvedU);
        col = sampleMasked(u_texOld, vec2(sampleX, sy));
        // Directional shading as face rotates away
        shade = mix(1.0, 0.38, p * (0.45 + 0.55 * (1.0 - localU)));
    } else {
        // Incoming face unfolding around the 3D hinge (width grows from 0 -> 1)
        float w = max(1.0 - seam, 0.0001);
        float localU = (x - seam) / w;
        float depth = localU * sin((1.0 - p) * 1.5707963) * perspStrength;
        float sy = (uv.y - 0.5) / max(1.0 - depth, 0.35) + 0.5;
        float curvedU = mix(localU, 1.0 - pow(1.0 - localU, 1.0 + 0.35 * sin(p * 3.14159265)), 0.45);
        float sampleX = (dir > 0.0) ? curvedU : (1.0 - curvedU);
        col = sampleMasked(u_texNew, vec2(sampleX, sy));
        shade = mix(0.42, 1.0, p + (1.0 - p) * (1.0 - localU) * 0.55);
    }

    // Subtle luminous crease highlight right along the moving 3D hinge
    float seamDist = abs(x - seam);
    float seamGlow = exp(-seamDist * 95.0) * sin(p * 3.14159265) * 0.28;
    vec3 lit = col.rgb * shade + vec3(0.655, 0.545, 0.980) * seamGlow * col.a;
    return vec4(lit, col.a);
}

// Mode 1: Chromatic Portal (refractive RGB shockwave ring)
vec4 renderChromaticPortal(vec2 uv) {
    float p = easeInOutCubic(u_progress);
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 centered = (uv - 0.5) * vec2(aspect, 1.0);
    float dist = length(centered);
    vec2 radial = (dist > 0.0001) ? (centered / dist) : vec2(0.0);
    vec2 radialUV = vec2(radial.x / aspect, radial.y);

    float maxR = length(vec2(aspect * 0.5, 0.5)) + 0.12;
    float radius = (u_reverse != 0) ? mix(maxR, -0.08, p) : mix(-0.08, maxR, p);

    float bandW = 0.11;
    float signedD = dist - radius;
    float wave = exp(-(signedD * signedD) / (bandW * bandW * 0.35)) * sin(u_progress * 3.14159265);

    // Reveal mask: inside expanding ring (forward) or outside contracting ring (reverse)
    float reveal = (u_reverse != 0)
        ? smoothstep(-0.045, 0.045, signedD)
        : (1.0 - smoothstep(-0.045, 0.045, signedD));

    // Refractive pinch & RGB chromatic split across the shockwave ring
    float ca = wave * 0.022;
    vec2 oldWarp = uv - radialUV * (wave * 0.045);
    vec2 newScaleUV = (uv - 0.5) / mix(0.92, 1.0, p) + 0.5;
    vec2 newWarp = newScaleUV + radialUV * (wave * 0.035);

    vec4 cOld;
    cOld.r = sampleMasked(u_texOld, oldWarp + radialUV * ca).r;
    cOld.g = sampleMasked(u_texOld, oldWarp).g;
    cOld.b = sampleMasked(u_texOld, oldWarp - radialUV * ca).b;
    cOld.a = sampleMasked(u_texOld, oldWarp).a;

    vec4 cNew;
    cNew.r = sampleMasked(u_texNew, newWarp + radialUV * ca).r;
    cNew.g = sampleMasked(u_texNew, newWarp).g;
    cNew.b = sampleMasked(u_texNew, newWarp - radialUV * ca).b;
    cNew.a = sampleMasked(u_texNew, newWarp).a;

    vec4 mixed = mix(cOld, cNew, reveal);

    // Caustic violet-cyan shockwave rim glow
    float rim = exp(-(signedD * signedD) / 0.00055) * sin(u_progress * 3.14159265);
    vec3 glowCol = mix(vec3(0.655, 0.545, 0.980), vec3(0.30, 0.80, 0.96), 0.5 + 0.5 * radial.x);
    mixed.rgb += glowCol * rim * 0.65;
    mixed.a = clamp(mixed.a + rim * 0.35, 0.0, 1.0);
    return mixed;
}

void main() {
    vec4 res = (u_mode == 0) ? renderBend(v_uv) : renderChromaticPortal(v_uv);

    if (u_opaqueOutput != 0) {
        fragColor = vec4(res.rgb, 1.0);
    } else {
        fragColor = res;
    }
}
)GLSL";

    // Special Workspace Reveal & Hide Shader:
    //   mode 0 = Particle Scroll (Canvas UI-inspired sweeping micro-particle materialize/dissolve)
    //   mode 1 = Ember Dissolve (Original: organic FBM violet-ember burn-in / burn-out)
    inline constexpr const char* SPECIAL_FX_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform sampler2D u_tex;
uniform vec2 u_resolution;
uniform int u_mode;
uniform float u_progress; // [0, 1]
uniform float u_time;
uniform int u_revealing;  // 1 = materialize in, 0 = dissolve out
uniform vec3 u_accent;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * valueNoise(p);
        p = rot * p * 2.02 + vec2(17.1, 31.7);
        a *= 0.5;
    }
    return v;
}

float easeOutCubic(float u) {
    u = clamp(u, 0.0, 1.0);
    return 1.0 - pow(1.0 - u, 3.0);
}

// Mode 0: Canvas UI-inspired Particle Scroll for special workspace reveal/hide
vec4 renderParticleScroll(vec2 uv) {
    // p = 0 -> fully materialized, p = 1 -> fully dissolved
    float p = (u_revealing != 0) ? (1.0 - easeOutCubic(u_progress)) : pow(clamp(u_progress, 0.0, 1.0), 1.35);

    // Sweeping front travels vertically (bottom->top on reveal, top->bottom on hide) with organic noise wobble
    float wobble = (fbm(uv * vec2(7.0, 5.0) + vec2(0.0, u_time * 0.4)) - 0.5) * 0.14;
    float sweepCoord = (u_revealing != 0) ? (1.0 - uv.y) : uv.y;
    float front = mix(-0.24, 1.24, p);
    float distFromFront = sweepCoord + wobble - front;

    // 1. Intact region (behind dissolve wave / already materialized)
    float intactMask = smoothstep(-0.02, 0.07, distFromFront);
    vec4 intactCol = texture(u_tex, uv) * intactMask;

    // 2. Active particle cloud band (ahead of front, drifting upward/outward into sparkling dust)
    vec4 particles = vec4(0.0);
    float bandRegion = smoothstep(-0.32, -0.02, distFromFront) * (1.0 - smoothstep(0.02, 0.10, distFromFront));

    if (bandRegion > 0.001) {
        // Two layered particle grids (medium + fine dust) for rich sand/pixel-burst feel
        for (int layer = 0; layer < 2; ++layer) {
            float cellPx = (layer == 0) ? 7.0 : 4.0;
            vec2 gridRes = max(u_resolution / cellPx, vec2(1.0));

            // Back-project current pixel along particle drift velocity to find originating UI cell
            float burst = clamp((-distFromFront + 0.04) / 0.28, 0.0, 1.0);
            float driftMag = burst * burst * (layer == 0 ? 0.085 : 0.13);

            vec2 baseCell = floor(uv * gridRes);
            // Check 3x3 neighborhood so drifting particles move smoothly across cell boundaries
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    vec2 cell = baseCell + vec2(float(ox), float(oy));
                    vec2 rnd = hash22(cell + float(layer) * 71.3);
                    vec2 originUV = (cell + 0.5) / gridRes;
                    if (originUV.x < 0.0 || originUV.x > 1.0 || originUV.y < 0.0 || originUV.y > 1.0)
                        continue;

                    // Curl-like sideways scatter + upward buoyancy
                    float angle = (rnd.x - 0.5) * 2.6;
                    vec2 vel = vec2(sin(angle) * 0.7, -0.85 - rnd.y * 0.95);
                    if (u_revealing == 0) {
                        vel.y = -vel.y * 0.35 - 0.55; // gently drift upward on hide
                    }

                    vec2 pPos = originUV + vel * driftMag * (0.55 + 0.9 * rnd.y);
                    vec2 deltaPx = (uv - pPos) * u_resolution;
                    float pRad = cellPx * mix(0.55, 0.18, burst) * (0.7 + 0.5 * rnd.x);
                    float d = length(deltaPx);
                    float dotMask = smoothstep(pRad, pRad * 0.25, d);

                    if (dotMask > 0.001) {
                        vec4 src = texture(u_tex, originUV);
                        if (src.a > 0.02) {
                            float life = (1.0 - smoothstep(0.55, 1.0, burst)) * bandRegion;
                            float sparkle = 0.35 + 0.65 * sin(burst * 3.14159265);
                            vec3 pRgb = mix(src.rgb, u_accent * max(src.a, 0.6), sparkle * 0.48);
                            float w = dotMask * life * (layer == 0 ? 0.85 : 0.65);
                            particles += vec4(pRgb * w, src.a * w);
                        }
                    }
                }
            }
        }
    }

    particles = clamp(particles, vec4(0.0), vec4(1.0));
    // Composite intact UI over drifting particles (premultiplied alpha)
    return intactCol + particles * (1.0 - intactCol.a);
}

// Mode 1: Original — Ember Dissolve (organic FBM violet burn-in / burn-out)
vec4 renderEmberDissolve(vec2 uv) {
    float p = (u_revealing != 0) ? (1.0 - easeOutCubic(u_progress)) : clamp(u_progress, 0.0, 1.0);
    float n = fbm(uv * vec2(8.0, 5.0) + vec2(0.0, u_time * 0.35));
    float grad = mix(n, n * 0.72 + (1.0 - uv.y) * 0.28, 0.45);

    float thresh = mix(-0.12, 1.12, p);
    float keep = smoothstep(thresh - 0.03, thresh + 0.03, grad);

    vec4 src = texture(u_tex, uv);
    float edge = smoothstep(thresh - 0.075, thresh, grad) * (1.0 - smoothstep(thresh, thresh + 0.06, grad));
    float emberCore = exp(-pow((grad - thresh) / 0.018, 2.0));

    vec3 glow = u_accent * edge * 1.4 + vec3(0.96, 0.90, 1.0) * emberCore * 1.1;
    vec3 outRgb = src.rgb * keep + glow * src.a * sin(u_progress * 3.14159265);
    float outA = clamp(src.a * max(keep, edge * 0.85), 0.0, 1.0);
    return vec4(outRgb, outA);
}

void main() {
    if (u_mode == 1) {
        fragColor = renderEmberDissolve(v_uv);
    } else {
        fragColor = renderParticleScroll(v_uv);
    }
}
)GLSL";

    // Focused Window Effect: Canvas UI-inspired Flame Wrap
    // Wraps the active window's rounded-rect perimeter in molten violet (#a78bfa) fire,
    // tall licking flames off the top edge, shorter flames along sides/bottom, volumetric smoke,
    // molten ember hug, scorch contrast rim, and optional rising sparks.
    // Keeps window interior completely crisp and unobstructed.
    inline constexpr const char* FLAME_WRAP_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform vec2 u_resolution;
uniform vec4 u_box;           // (x, y, width, height) in physical monitor pixels (top-left origin)
uniform float u_time;
uniform float u_dpr;
uniform sampler2D u_maskTex;  // Live layer surface texture (alpha silhouette for stacked notifications)
uniform int u_hasMask;        // 1 = use u_maskTex alpha contour, 0 = sdRoundBox fallback

uniform vec3 u_flameColor;    // #4f8aff default
uniform float u_intensity;    // 0.40 (fire crest opacity/brightness)
uniform float u_spread;       // 17.0 (soft outer halo spread in CSS px)
uniform float u_smoke;        // 0.00
uniform float u_ember;        // 1.00
uniform float u_scorch;       // 0.00
uniform float u_sparks;       // 0.00
uniform float u_sparkSpeed;   // 1.00
uniform float u_sparkDensity; // 1.00
uniform float u_sparkSize;    // 0.35
uniform float u_turbulence;   // 0.11
uniform float u_turbScale;    // 0.75
uniform float u_turbReach;    // 10.0
uniform float u_radius;       // 20.0
uniform float u_speed;        // 0.35
uniform float u_height;       // 68.0
uniform float u_scale;        // 0.05 (noise detail)
uniform float u_rim;          // 0.00
uniform float u_opacity;      // 1.00 (tracks layer/window alpha)

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.53);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 m = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 5; ++i) {
        v += a * noise(p);
        p = m * p * 2.03 + vec2(13.7, 29.1);
        a *= 0.5;
    }
    return v;
}

// Signed distance to a rounded box centered at origin with half-size b and corner radius r
float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float sampleLayerAlpha(vec2 pPx) {
    vec2 luv = (pPx - u_box.xy) / max(u_box.zw, vec2(1.0));
    if (luv.x < 0.0 || luv.x > 1.0 || luv.y < 0.0 || luv.y > 1.0) {
        return 0.0;
    }
    return texture(u_maskTex, luv).a;
}

float maxRingAlpha(vec2 pPx, float radPx) {
    float m = 0.0;
    const float diag = 0.70710678;
    m = max(m, sampleLayerAlpha(pPx + vec2( radPx,  0.0)));
    m = max(m, sampleLayerAlpha(pPx + vec2(-radPx,  0.0)));
    m = max(m, sampleLayerAlpha(pPx + vec2( 0.0,  radPx)));
    m = max(m, sampleLayerAlpha(pPx + vec2( 0.0, -radPx)));
    m = max(m, sampleLayerAlpha(pPx + vec2( radPx * diag,  radPx * diag)));
    m = max(m, sampleLayerAlpha(pPx + vec2(-radPx * diag,  radPx * diag)));
    m = max(m, sampleLayerAlpha(pPx + vec2( radPx * diag, -radPx * diag)));
    m = max(m, sampleLayerAlpha(pPx + vec2(-radPx * diag, -radPx * diag)));
    return m;
}

void main() {
    vec2 px = v_uv * u_resolution;
    vec2 boxPos = u_box.xy;
    vec2 boxSize = max(u_box.zw, vec2(4.0));
    vec2 boxCenter = boxPos + boxSize * 0.5;
    vec2 halfSize = boxSize * 0.5;

    float dpr = max(u_dpr, 1.0);
    float radius = clamp(u_radius * dpr, 0.0, min(halfSize.x, halfSize.y));
    vec2 rel = px - boxCenter;
    float sdf = sdRoundBox(rel, halfSize, radius);

    float maxReach = (max(u_height * 0.75, u_spread * 2.2) + u_turbReach * 1.5 + 12.0) * dpr;
    if (sdf > maxReach || sdf < -12.0 * dpr) {
        discard;
    }

    float outDist = max(sdf, 0.0);

    // Top-edge mask: smooth crest rises gently off the top edge and tapers cleanly before the rounded corners
    vec2 normRel = rel / max(halfSize, vec2(1.0));
    float horizTaper = 1.0 - smoothstep(0.72, 1.02, abs(normRel.x));
    float aboveTop = smoothstep(4.0 * dpr, -10.0 * dpr, px.y - boxPos.y) * horizTaper;

    // Smooth, low-frequency rolling wave + optional high-frequency detail (controlled by u_scale & u_turbulence)
    float t = u_time * max(u_speed, 0.01);
    float baseFreq = (0.0085 * max(u_turbScale, 0.1)) / dpr;
    vec2 pBase = px * baseFreq;

    float waveLow = noise(vec2(pBase.x * 1.35 + sin(t * 0.45) * 0.35, pBase.y * 0.75 + t * 1.15));
    float waveMid = fbm(pBase * (1.4 + u_scale * 2.2) + vec2(3.7, t * 1.85));
    float detailMix = clamp(u_scale * 1.4 + u_turbulence * 0.45, 0.0, 1.0);
    float nFlame = mix(waveLow, waveMid, detailMix);
    float nSmoke = fbm(pBase * 0.85 + vec2(-2.4, t * 0.9));

    // Top flame crest: height modulated smoothly by wave & turbulence
    float crestH = max(2.0, u_height * 0.42) * dpr;
    float crestMod = mix(0.62, 1.12, nFlame) + (nFlame - 0.5) * u_turbulence * 1.4;
    float effectiveTopH = max(crestH * crestMod, 1.0);
    float topPlume = (1.0 - smoothstep(0.0, effectiveTopH, outDist)) * aboveTop;
    float flameDensity = pow(clamp(topPlume * mix(0.75, 1.15, nFlame), 0.0, 1.0), 1.35) * u_intensity;

    // Gentle side/bottom turbulence licks (minimal when u_turbReach & u_turbulence are low)
    float sideH = max(1.0, u_turbReach * (0.35 + u_turbulence * 1.2)) * dpr;
    float sidePlume = (1.0 - smoothstep(0.0, sideH, outDist)) * (1.0 - aboveTop) * smoothstep(-1.0 * dpr, 1.5 * dpr, sdf);
    flameDensity += pow(clamp(sidePlume * nFlame, 0.0, 1.0), 1.6) * u_intensity * 0.30;

    // Optional volumetric smoke (0.0 when u_smoke == 0)
    float smokeDensity = 0.0;
    if (u_smoke > 0.001) {
        float smokeH = (effectiveTopH * 1.35 + u_turbReach * dpr) * mix(0.55, 1.15, nSmoke);
        float smokePlume = (1.0 - smoothstep(1.5 * dpr, max(smokeH, 1.0), outDist)) * smoothstep(-1.0 * dpr, 6.0 * dpr, sdf);
        smokeDensity = pow(clamp(smokePlume * nSmoke * 1.25, 0.0, 1.0), 1.4) * clamp(u_smoke * 0.28, 0.0, 0.65);
    }

    // Crisp rounded-rect ember hairline + soft outer glow spread.
    // When u_hasMask == 1 (stacked notifications in a single layer surface), compute
    // per-card borders & halos from the actual surface alpha silhouette so each card
    // gets its own border without drawing a single box across transparent gaps, and
    // opaque card interiors mask out any glow/flames behind them.
    float spreadPx = max(u_spread * 0.46, 1.5) * dpr;
    float emberFlicker = mix(1.0, 0.85 + 0.30 * nFlame, clamp(u_turbulence * 1.5, 0.0, 1.0));
    float crispBorder = 0.0;
    float outerHalo = 0.0;
    float interiorGuard = 1.0;

    if (u_hasMask != 0) {
        float centerA = sampleLayerAlpha(px);
        interiorGuard = (1.0 - smoothstep(0.08, 0.55, centerA)) * clamp(u_opacity, 0.0, 1.0);

        float rInner = max(1.25 * dpr, 1.0);
        float rOuter = max(2.6 * dpr, 2.0);
        float edgeNear = max(maxRingAlpha(px, rInner), maxRingAlpha(px, rOuter) * 0.55);
        crispBorder = edgeNear * (1.0 - smoothstep(0.08, 0.45, centerA));

        float h1 = maxRingAlpha(px, spreadPx * 0.45);
        float h2 = maxRingAlpha(px, spreadPx * 0.95);
        float h3 = maxRingAlpha(px, spreadPx * 1.55);
        outerHalo = (h1 * 0.55 + h2 * 0.30 + h3 * 0.15) * (1.0 - smoothstep(0.08, 0.55, centerA));

        flameDensity *= max(aboveTop, h2);
    } else {
        crispBorder = exp(-pow(sdf / (1.85 * dpr), 2.0));
        outerHalo = exp(-outDist / spreadPx) * smoothstep(-1.5 * dpr, 0.5 * dpr, sdf);
        interiorGuard = smoothstep(-2.2 * dpr, 0.4 * dpr, sdf) * clamp(u_opacity, 0.0, 1.0);
    }

    float borderGlow = crispBorder * u_ember * 0.82 * emberFlicker;
    float haloGlow = outerHalo * u_ember * 0.44 * emberFlicker;

    // Optional scorch halo (0.0 when u_scorch == 0)
    float scorchAlpha = 0.0;
    if (u_scorch > 0.001) {
        float scorchBand = exp(-pow((sdf - 2.5 * dpr) / (9.0 * dpr), 2.0)) * smoothstep(-1.0 * dpr, 2.0 * dpr, sdf);
        scorchAlpha = scorchBand * clamp(u_scorch * 0.32, 0.0, 0.55);
    }

    // Optional extra molten rim
    float rimGlow = exp(-pow(sdf / (1.4 * dpr), 2.0)) * u_rim * 0.65;

    // Color ramp: deep saturated halo -> vivid flameColor -> bright tinted border core
    vec3 deepCol = u_flameColor * 0.68;
    vec3 midCol  = u_flameColor;
    vec3 coreCol = mix(u_flameColor, vec3(0.92, 0.97, 1.0), 0.58);
    vec3 smokeCol = mix(vec3(0.03, 0.03, 0.06), u_flameColor * 0.25, 0.40);

    // Optional rising sparks (off when u_sparks == 0)
    float sparkVal = 0.0;
    if (u_sparks > 0.001 && sdf > 0.0 && sdf < max(crestH * 1.6, spreadPx * 2.5)) {
        float cell = max(14.0 * dpr / max(u_sparkDensity, 0.2), 6.0);
        vec2 spCoord = vec2(px.x + sin(px.y * 0.02 + t * 2.0) * 8.0 * dpr, px.y + u_time * (140.0 * max(u_sparkSpeed, 0.02)) * dpr);
        vec2 sc = floor(spCoord / cell);
        vec2 sf = fract(spCoord / cell) - 0.5;
        float r1 = hash21(sc);
        float r2 = hash21(sc + 19.7);
        if (r1 > 0.78) {
            vec2 jitter = (vec2(r1, r2) - 0.5) * 0.6;
            float d = length(sf - jitter);
            float sz = 0.14 * max(u_sparkSize, 0.1);
            sparkVal = smoothstep(sz, 0.0, d) * u_sparks * (1.0 - smoothstep(0.0, max(crestH * 1.5, spreadPx * 2.0), outDist));
        }
    }

    // Premultiplied compositing
    float darkA = clamp(max(scorchAlpha, smokeDensity), 0.0, 0.72);
    vec3 darkRgb = mix(vec3(0.02, 0.02, 0.04), smokeCol, clamp(smokeDensity / max(darkA, 0.001), 0.0, 1.0));
    vec4 res = vec4(darkRgb * darkA, darkA);

    vec3 firePremul = deepCol * (flameDensity * 0.95)
                    + midCol * (haloGlow * 0.90)
                    + coreCol * (borderGlow + rimGlow + sparkVal * 1.2);
    float fireA = clamp(flameDensity * 0.85 + haloGlow * 0.75 + borderGlow + rimGlow + sparkVal, 0.0, 1.0);

    vec3 finalRgb = firePremul + res.rgb * (1.0 - fireA * 0.80);
    float finalA = clamp(fireA + res.a * (1.0 - fireA), 0.0, 1.0);

    // Protect notification/window interior completely
    finalRgb *= interiorGuard;
    finalA *= interiorGuard;

    fragColor = vec4(finalRgb, finalA);
}
)GLSL";

    // Captured-Window Action Shader (Open, Close/Kill, Move-to-Workspace):
    //   mode 0 = holo-materialize     (Open: cyan-violet holographic laser scanline phase-in)
    //   mode 1 = warp-bloom           (Open: refractive RGB chromatic shockwave bloom)
    //   mode 2 = ember-ignite         (Open: organic FBM molten violet-cyan edge materialize)
    //   mode 3 = ember-vaporize       (Close: organic FBM plasma burn-away with rising sparks)
    //   mode 4 = singularity-collapse (Close: swirling refractive RGB vortex implosion)
    //   mode 5 = phase-shatter        (Close: fluid holographic horizontal light-filament de-rez)
    //   mode 6 = portal-eject         (Move WS: localized chromatic rift warp departure)
    inline constexpr const char* WINDOW_SNAPSHOT_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform sampler2D u_tex;
uniform vec2 u_resolution;
uniform vec4 u_box;       // (x, y, w, h) in physical monitor pixels (top-left origin)
uniform float u_rounding; // corner radius in physical px
uniform float u_dpr;
uniform int u_mode;
uniform float u_progress; // [0, 1]
uniform float u_time;
uniform vec3 u_accent;    // primary violet (#a78bfa)
uniform vec3 u_accent2;   // secondary cyan (#38bdf8)

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.53);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 m = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * noise(p);
        p = m * p * 2.02 + vec2(17.1, 31.7);
        a *= 0.5;
    }
    return v;
}

float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float easeOutCubic(float u) {
    u = clamp(u, 0.0, 1.0);
    float inv = 1.0 - u;
    return 1.0 - inv * inv * inv;
}

float easeInCubic(float u) {
    u = clamp(u, 0.0, 1.0);
    return u * u * u;
}

float easeInOutCubic(float u) {
    u = clamp(u, 0.0, 1.0);
    return (u < 0.5) ? (4.0 * u * u * u) : (1.0 - pow(-2.0 * u + 2.0, 3.0) * 0.5);
}

vec4 sampleClamped(vec2 uv) {
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return vec4(0.0);
    }
    return texture(u_tex, uv);
}

// Mode 0: Holo Materialize (Window Open)
vec4 renderHoloMaterialize(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float env = sin(u_progress * 3.14159265);

    // Subtle fast expansion from 0.94 -> 1.0
    float sc = mix(0.94, 1.0, p);
    vec2 rel = px - boxCenter;
    vec2 srcPx = boxCenter + rel / sc;
    vec2 srcUV = srcPx / u_resolution;
    vec2 winUV = (srcPx - boxPos) / boxSize;

    float sdf = sdRoundBox(rel, halfSize * sc, radius * sc);
    float insideBox = 1.0 - smoothstep(-1.0 * dpr, 1.5 * dpr, sdf);

    // Sweeping laser scanline from top (0) -> bottom (1) with organic noise ripple
    float wobble = (noise(vec2(winUV.x * 10.0, u_time * 3.5)) - 0.5) * 0.045;
    float scanY = mix(-0.10, 1.12, p);
    float distScan = (winUV.y + wobble) - scanY;

    // Behind scanline: resolved window with settling RGB chromatic convergence
    float reveal = 1.0 - smoothstep(-0.045, 0.025, distScan);
    float caPx = (1.0 - p) * 7.0 * dpr + exp(-abs(distScan) * 28.0) * 6.0 * dpr * env;
    vec2 caUV = vec2(caPx / u_resolution.x, 0.0);

    vec4 src;
    src.r = sampleClamped(srcUV + caUV).r;
    src.g = sampleClamped(srcUV).g;
    src.b = sampleClamped(srcUV - caUV).b;
    src.a = sampleClamped(srcUV).a;

    // Ahead of scanline: sleek translucent holographic blueprint ghost + fine scanlines
    float scanGrid = 0.65 + 0.35 * sin(px.y * (1.25 / dpr) + u_time * 18.0);
    float ghostBand = smoothstep(0.0, 0.04, distScan) * (1.0 - smoothstep(0.04, 0.36, distScan));
    float ghostAlpha = ghostBand * (1.0 - p) * 0.42 * scanGrid * src.a;
    vec3 ghostRgb = mix(u_accent2, u_accent, clamp(winUV.y, 0.0, 1.0)) * ghostAlpha * 1.15;

    // Laser scanline beam core + halo
    float beamCore = exp(-pow(distScan / 0.014, 2.0)) * insideBox * env;
    float beamHalo = exp(-pow(distScan / 0.065, 2.0)) * insideBox * env;
    vec3 beamCol = mix(u_accent2, vec3(0.95, 0.98, 1.0), 0.65) * beamCore * 1.25
                 + mix(u_accent, u_accent2, 0.55) * beamHalo * 0.48;

    // Crisp illuminated perimeter lock-in glow
    float borderLine = exp(-pow(sdf / (2.0 * dpr), 2.0)) * env;
    float borderSweep = smoothstep(0.18, -0.05, distScan);
    vec3 borderCol = mix(u_accent, u_accent2, 0.5 + 0.5 * sin(winUV.x * 6.28318 + u_time * 4.0)) * borderLine * borderSweep * 0.85;

    vec3 outRgb = src.rgb * reveal + ghostRgb + beamCol + borderCol;
    float outA = clamp(src.a * reveal + ghostAlpha + beamCore * 0.7 + borderLine * borderSweep * 0.5, 0.0, 1.0);
    return vec4(outRgb, outA);
}

// Mode 1: Warp Bloom (Window Open — chromatic-portal inspired)
vec4 renderWarpBloom(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float env = sin(u_progress * 3.14159265);

    vec2 rel = px - boxCenter;
    float maxR = length(halfSize) * 1.18 + 24.0 * dpr;
    float dist = length(rel);
    vec2 radial = (dist > 0.001) ? (rel / dist) : vec2(0.0);

    float ringR = mix(0.0, maxR, p);
    float signedD = dist - ringR;
    float bandW = max(min(halfSize.x, halfSize.y) * 0.24, 24.0 * dpr);
    float wave = exp(-(signedD * signedD) / (bandW * bandW * 0.40)) * env;

    // Rapid fluid zoom from 0.78 -> 1.0 with refractive pinch near the shockwave
    float sc = mix(0.78, 1.0, p);
    vec2 warpedRel = rel / sc - radial * (wave * 24.0 * dpr);
    vec2 srcUV = (boxCenter + warpedRel) / u_resolution;

    float caPx = (wave * 11.0 + (1.0 - p) * 5.0) * dpr;
    vec2 caUV = (radial * caPx) / u_resolution;

    vec4 c;
    c.r = sampleClamped(srcUV + caUV).r;
    c.g = sampleClamped(srcUV).g;
    c.b = sampleClamped(srcUV - caUV).b;
    c.a = sampleClamped(srcUV).a;

    // Inside expanding portal reveals window smoothly
    float reveal = 1.0 - smoothstep(-bandW * 0.45, bandW * 0.35, signedD);
    float globalFade = smoothstep(0.0, 0.18, u_progress);
    float mask = reveal * globalFade;

    // Luminous violet-cyan caustic shockwave rim
    float rim = exp(-(signedD * signedD) / max(pow(10.0 * dpr, 2.0), 1.0)) * env;
    float softGlow = exp(-(signedD * signedD) / max(pow(26.0 * dpr, 2.0), 1.0)) * env;
    vec3 ringCol = mix(u_accent, u_accent2, 0.5 + 0.5 * radial.x);
    vec3 caustic = ringCol * (rim * 0.95 + softGlow * 0.38) + vec3(0.95, 0.96, 1.0) * rim * 0.35;

    // Clip ring glow gently beyond outer reach
    float outerFade = 1.0 - smoothstep(maxR * 0.82, maxR * 1.15, dist);
    caustic *= outerFade;

    vec3 outRgb = c.rgb * mask + caustic;
    float outA = clamp(c.a * mask + (rim * 0.55 + softGlow * 0.20) * outerFade, 0.0, 1.0);
    return vec4(outRgb, outA);
}

// Mode 2: Ember Ignite (Window Open — ember-dissolve inspired)
vec4 renderEmberIgnite(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float env = sin(u_progress * 3.14159265);

    // Subtle lift into place
    float sc = mix(0.965, 1.0, p);
    vec2 srcPx = boxCenter + (px - boxCenter) / sc;
    vec2 srcUV = srcPx / u_resolution;
    vec2 winUV = (srcPx - boxPos) / boxSize;

    vec4 src = sampleClamped(srcUV);
    if (src.a <= 0.002) {
        return vec4(0.0);
    }

    // Radial + FBM organic ignition from center outward
    float radialBias = 1.0 - clamp(length((winUV - 0.5) * 1.35), 0.0, 1.0);
    float n = fbm(winUV * vec2(7.0, 5.5) + vec2(0.0, -u_time * 0.65));
    float field = mix(n, radialBias, 0.38);

    float thresh = mix(1.12, -0.14, p);
    float keep = smoothstep(thresh - 0.035, thresh + 0.035, field);

    float edge = smoothstep(thresh - 0.095, thresh, field) * (1.0 - smoothstep(thresh, thresh + 0.065, field));
    float core = exp(-pow((field - thresh) / 0.020, 2.0));

    vec3 emberCol = mix(u_accent, u_accent2, n) * edge * 1.55 + vec3(0.96, 0.94, 1.0) * core * 1.25;
    vec3 outRgb = src.rgb * keep + emberCol * src.a * env;
    float outA = clamp(src.a * max(keep, edge * 0.90), 0.0, 1.0);
    return vec4(outRgb, outA);
}

// Mode 3: Ember Vaporize (Window Close/Kill — ember-dissolve + rising sparks)
vec4 renderEmberVaporize(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = clamp(u_progress, 0.0, 1.0);
    float env = sin(p * 3.14159265);

    // Slight thermal lift as the window burns away upward
    float liftPx = easeInCubic(p) * 26.0 * dpr;
    vec2 rel = px - boxCenter;
    float sc = mix(1.0, 0.96, easeInCubic(p));
    vec2 srcPx = boxCenter + vec2(rel.x, rel.y + liftPx) / sc;
    vec2 srcUV = srcPx / u_resolution;
    vec2 winUV = (srcPx - boxPos) / boxSize;

    vec4 src = sampleClamped(srcUV);

    float n = fbm(winUV * vec2(7.5, 6.0) + vec2(1.3, u_time * 0.9));
    // Bias burn from bottom-edges upward
    float grad = mix(n, n * 0.65 + (1.0 - clamp(winUV.y, 0.0, 1.0)) * 0.35, 0.48);

    float thresh = mix(-0.14, 1.14, p);
    float keep = smoothstep(thresh - 0.035, thresh + 0.035, grad);

    float edge = smoothstep(thresh - 0.10, thresh, grad) * (1.0 - smoothstep(thresh, thresh + 0.065, grad));
    float core = exp(-pow((grad - thresh) / 0.020, 2.0));

    vec3 glow = mix(u_accent, u_accent2, clamp(1.0 - n * 1.2, 0.0, 1.0)) * edge * 1.65
              + vec3(0.98, 0.93, 1.0) * core * 1.35;

    // Fine rising ember sparks drifting slightly above the combustion zone
    float sparkVal = 0.0;
    float sdf = sdRoundBox(rel, halfSize + vec2(28.0 * dpr), radius);
    if (sdf < 40.0 * dpr) {
        float cell = 11.0 * dpr;
        vec2 sp = vec2(px.x + sin(px.y * 0.025 + u_time * 5.0) * 7.0 * dpr, px.y + p * 110.0 * dpr);
        vec2 scCell = floor(sp / cell);
        vec2 sf = fract(sp / cell) - 0.5;
        float r1 = hash21(scCell);
        float r2 = hash21(scCell + 23.1);
        if (r1 > 0.72) {
            vec2 jit = (vec2(r1, r2) - 0.5) * 0.55;
            float d = length(sf - jit);
            float dotM = smoothstep(0.16, 0.0, d);
            // Only emit sparks near recently burned region inside/above box
            vec2 originUV = (px + vec2(0.0, p * 55.0 * dpr)) / u_resolution;
            float origA = sampleClamped(originUV).a;
            float burnProx = smoothstep(thresh - 0.35, thresh - 0.02, grad) * (1.0 - smoothstep(thresh - 0.02, thresh + 0.15, grad));
            sparkVal = dotM * origA * burnProx * env * 1.4;
        }
    }

    vec3 sparkCol = mix(u_accent, vec3(1.0, 0.95, 1.0), 0.55) * sparkVal;
    vec3 outRgb = src.rgb * keep + glow * src.a * env + sparkCol;
    float outA = clamp(src.a * max(keep, edge * 0.90) + sparkVal * 0.65, 0.0, 1.0);
    return vec4(outRgb, outA);
}

// Mode 4: Singularity Collapse (Window Close/Kill — chromatic vortex implosion)
vec4 renderSingularityCollapse(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = clamp(u_progress, 0.0, 1.0);
    float e = easeInCubic(p);
    float env = sin(p * 3.14159265);

    vec2 rel = px - boxCenter;
    float maxR = length(halfSize) + 12.0 * dpr;
    float dist = length(rel);
    float normD = dist / max(maxR, 1.0);
    vec2 radial = (dist > 0.001) ? (rel / dist) : vec2(0.0);

    // Gravitational radial pull + sleek angular vortex twist
    float shrink = mix(1.0, 0.04, e);
    float twist = e * 1.45 * (1.0 - smoothstep(0.0, 1.2, normD));
    float ct = cos(twist);
    float st = sin(twist);
    mat2 rot = mat2(ct, -st, st, ct);

    vec2 warpedRel = (rot * rel) / max(shrink, 0.02);
    vec2 srcUV = (boxCenter + warpedRel) / u_resolution;

    // Chromatic RGB pull along the implosion vector
    float caPx = (e * 18.0 + env * 8.0) * dpr;
    vec2 caUV = (radial * caPx) / u_resolution;

    vec4 c;
    c.r = sampleClamped(srcUV + caUV).r;
    c.g = sampleClamped(srcUV).g;
    c.b = sampleClamped(srcUV - caUV).b;
    c.a = sampleClamped(srcUV).a;

    float bodyFade = 1.0 - smoothstep(0.68, 0.96, p);

    // Contracting event-horizon shockwave ring
    float ringR = mix(maxR * 0.92, 0.0, easeInOutCubic(p));
    float ringD = dist - ringR;
    float ringCore = exp(-(ringD * ringD) / max(pow(7.0 * dpr, 2.0), 1.0)) * env;
    float ringGlow = exp(-(ringD * ringD) / max(pow(22.0 * dpr, 2.0), 1.0)) * env;

    // Final pinpoint starburst flash right as singularity snaps shut
    float flashPhase = smoothstep(0.62, 0.85, p) * (1.0 - smoothstep(0.85, 1.0, p));
    float coreStar = exp(-dist / max(18.0 * dpr * (1.1 - p), 2.0)) * flashPhase;
    float crossFlare = exp(-abs(rel.y) / (2.2 * dpr)) * exp(-abs(rel.x) / (65.0 * dpr)) * flashPhase * 0.85;

    vec3 vortexCol = mix(u_accent, u_accent2, 0.5 + 0.5 * radial.x);
    vec3 glowRgb = vortexCol * (ringCore * 1.15 + ringGlow * 0.45)
                 + vec3(0.95, 0.96, 1.0) * (coreStar * 1.45 + crossFlare + ringCore * 0.4);

    vec3 outRgb = c.rgb * bodyFade + glowRgb;
    float outA = clamp(c.a * bodyFade + ringCore * 0.65 + coreStar * 0.8 + crossFlare * 0.5, 0.0, 1.0);
    return vec4(outRgb, outA);
}

// Mode 5: Phase Shatter (Window Close/Kill — fluid horizontal holographic light-filament de-rez)
vec4 renderPhaseShatter(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = clamp(u_progress, 0.0, 1.0);
    float e = easeInCubic(p);
    float env = sin(p * 3.14159265);

    vec2 winUV = (px - boxPos) / boxSize;

    // Silky thin horizontal ribbon bands (3px-6px high) — sleek holographic filaments, zero chunky blocks!
    float bandH = 3.5 * dpr;
    float rowIdx = floor(px.y / bandH);
    float r1 = hash21(vec2(rowIdx, 11.7));
    float r2 = hash21(vec2(rowIdx, 47.3));

    // Stagger each filament's dissolution smoothly
    float localP = clamp((p - r1 * 0.30) / 0.70, 0.0, 1.0);
    float localE = easeInCubic(localP);

    float dir = (r2 > 0.5) ? 1.0 : -1.0;
    float slidePx = dir * localE * (95.0 + r1 * 140.0) * dpr;

    vec2 samplePx = vec2(px.x - slidePx, px.y);
    vec2 sampleUV = samplePx / u_resolution;

    // Vivid chromatic RGB separation along the streak direction
    float caPx = (4.0 + localE * 22.0) * dpr;
    vec2 caUV = vec2(caPx / u_resolution.x, 0.0);

    vec4 c;
    c.r = sampleClamped(sampleUV + caUV).r;
    c.g = sampleClamped(sampleUV).g;
    c.b = sampleClamped(sampleUV - caUV).b;
    c.a = sampleClamped(sampleUV).a;

    float fade = 1.0 - smoothstep(0.25, 1.0, localP);
    float streakGlow = sin(localP * 3.14159265) * c.a;
    vec3 tint = mix(u_accent, u_accent2, r2);

    vec3 outRgb = c.rgb * fade + tint * streakGlow * 0.65 * (0.4 + 0.6 * r1);
    float outA = clamp(c.a * fade + streakGlow * 0.30, 0.0, 1.0);
    return vec4(outRgb, outA);
}

// Mode 6: Portal Eject (Window Send to Workspace — localized chromatic aperture warp)
vec4 renderPortalEject(vec2 px, vec2 boxPos, vec2 boxSize, vec2 boxCenter, vec2 halfSize, float radius, float dpr) {
    float p = clamp(u_progress, 0.0, 1.0);
    float e = easeInOutCubic(p);
    float env = sin(p * 3.14159265);

    vec2 rel = px - boxCenter;
    // Normalized elliptical coordinates matching the window's aspect ratio
    vec2 normRel = rel / max(halfSize, vec2(1.0));
    float ellDist = length(normRel);
    vec2 radial = (ellDist > 0.001) ? (normRel / ellDist) : vec2(0.0);

    // Window rapidly compresses horizontally & vertically into a glowing hyperspace aperture
    vec2 scaleXY = vec2(mix(1.0, 0.06, easeInCubic(p)), mix(1.0, 0.14, easeInCubic(p)));
    vec2 samplePx = boxCenter + rel / max(scaleXY, vec2(0.03));
    vec2 sampleUV = samplePx / u_resolution;

    float caPx = (env * 14.0 + e * 10.0) * dpr;
    vec2 caUV = (radial * caPx) / u_resolution;

    vec4 c;
    c.r = sampleClamped(sampleUV + caUV).r;
    c.g = sampleClamped(sampleUV).g;
    c.b = sampleClamped(sampleUV - caUV).b;
    c.a = sampleClamped(sampleUV).a;

    float bodyAlpha = 1.0 - smoothstep(0.55, 0.90, p);

    // Aperture portal ring opens quickly then snaps shut
    float portalR = mix(0.15, 0.92, sin(p * 3.14159265));
    float ringD = ellDist - portalR;
    float ringCore = exp(-(ringD * ringD) / 0.0028) * env;
    float ringHalo = exp(-(ringD * ringD) / 0.022) * env;

    vec3 portalCol = mix(u_accent2, u_accent, 0.5 + 0.5 * sin(atan(normRel.y, normRel.x) * 2.0 + u_time * 8.0));
    vec3 glowRgb = portalCol * (ringCore * 1.2 + ringHalo * 0.45) + vec3(0.95, 0.97, 1.0) * ringCore * 0.45;

    vec3 outRgb = c.rgb * bodyAlpha + glowRgb;
    float outA = clamp(c.a * bodyAlpha + ringCore * 0.65 + ringHalo * 0.25, 0.0, 1.0);
    return vec4(outRgb, outA);
}

void main() {
    vec2 px = v_uv * u_resolution;
    vec2 boxPos = u_box.xy;
    vec2 boxSize = max(u_box.zw, vec2(4.0));
    vec2 boxCenter = boxPos + boxSize * 0.5;
    vec2 halfSize = boxSize * 0.5;
    float dpr = max(u_dpr, 1.0);
    float radius = clamp(u_rounding, 0.0, min(halfSize.x, halfSize.y));

    vec4 res = vec4(0.0);
    if (u_mode == 0) {
        res = renderHoloMaterialize(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    } else if (u_mode == 1) {
        res = renderWarpBloom(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    } else if (u_mode == 2) {
        res = renderEmberIgnite(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    } else if (u_mode == 3) {
        res = renderEmberVaporize(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    } else if (u_mode == 4) {
        res = renderSingularityCollapse(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    } else if (u_mode == 5) {
        res = renderPhaseShatter(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    } else {
        res = renderPortalEject(px, boxPos, boxSize, boxCenter, halfSize, radius, dpr);
    }

    fragColor = res;
}
)GLSL";

    // Live-Window Kinetic Reactive Shader (Focus, Fullscreen/Maximize, Float/Tile):
    // Tracks the live animating window geometry without interrupting interaction or obscuring text.
    //   mode 0 = pulse-halo       (Focus: fast outward kinetic ring + luminous perimeter flare)
    //   mode 1 = prism-sweep      (Focus: diagonal holographic glass sheen + synced edge glint)
    //   mode 2 = shockwave-expand (Fullscreen: expanding/contracting chromatic shockwave + corner surge)
    //   mode 3 = prism-flash      (Fullscreen: twin plasma arcs racing symmetrically around perimeter)
    //   mode 4 = levitate-ripple  (Float/Tile: dual anti-gravity ripples on float / magnetic snap-in on tile)
    //   mode 5 = phase-ring       (Float/Tile: harmonic RGB chromatic phase-shift contour wave)
    inline constexpr const char* WINDOW_REACTIVE_FRAG = R"GLSL(#version 300 es
precision highp float;

in vec2 v_uv;
out vec4 fragColor;

uniform vec2 u_resolution;
uniform vec4 u_box;       // (x, y, w, h) in physical monitor pixels (top-left origin)
uniform float u_rounding; // corner radius in physical px
uniform float u_dpr;
uniform int u_mode;
uniform float u_progress; // [0, 1]
uniform float u_time;
uniform int u_flag;       // directional flag (1 = maximize/float, 0 = restore/tile)
uniform vec3 u_accent;    // primary violet (#a78bfa)
uniform vec3 u_accent2;   // secondary cyan (#38bdf8)

float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float easeOutCubic(float u) {
    u = clamp(u, 0.0, 1.0);
    float inv = 1.0 - u;
    return 1.0 - inv * inv * inv;
}

float easeOutQuad(float u) {
    u = clamp(u, 0.0, 1.0);
    return 1.0 - (1.0 - u) * (1.0 - u);
}

// Mode 0: Pulse Halo (Window Focus)
vec4 renderPulseHalo(vec2 rel, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float fade = (1.0 - u_progress) * smoothstep(0.0, 0.12, u_progress);
    float sdf = sdRoundBox(rel, halfSize, radius);

    // Expanding shockwave ring outside window border
    float ringPos = mix(0.0, 42.0 * dpr, p);
    float ringW = mix(3.2, 8.5, p) * dpr;
    float ring = exp(-pow((sdf - ringPos) / ringW, 2.0)) * smoothstep(-2.0 * dpr, 1.5 * dpr, sdf);

    // Crisp hugging border flare (keeps interior completely untouched)
    float borderFlare = exp(-pow(sdf / (2.4 * dpr), 2.0));
    float innerSoft = exp(-abs(sdf) / (9.0 * dpr)) * smoothstep(-10.0 * dpr, 0.0, sdf) * (1.0 - smoothstep(0.0, 4.0 * dpr, sdf)) * 0.25;

    float angle = atan(rel.y, rel.x);
    vec3 col = mix(u_accent, u_accent2, 0.5 + 0.5 * cos(angle * 2.0 - u_progress * 4.5));

    vec3 rgb = col * (ring * 0.95 + borderFlare * 0.90 + innerSoft)
             + vec3(0.95, 0.97, 1.0) * (borderFlare * 0.35 + ring * 0.20);
    rgb *= fade;
    float a = clamp((ring * 0.45 + borderFlare * 0.55) * fade, 0.0, 1.0);
    return vec4(rgb, a);
}

// Mode 1: Prism Sweep (Window Focus)
vec4 renderPrismSweep(vec2 rel, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float env = sin(u_progress * 3.14159265);
    float sdf = sdRoundBox(rel, halfSize, radius);

    vec2 norm = rel / max(halfSize, vec2(1.0));
    // Diagonal sweep coordinate from top-left (-1.5) to bottom-right (+1.5)
    float diag = (norm.x * 0.72 + norm.y * 0.52);
    float sweepPos = mix(-1.45, 1.45, p);
    float d = diag - sweepPos;

    float inside = 1.0 - smoothstep(-1.0 * dpr, 1.5 * dpr, sdf);
    // Subtle chromatic RGB diagonal sheen inside window (very lightweight so text stays crisp)
    float sheenR = exp(-pow((d - 0.045) / 0.16, 2.0));
    float sheenG = exp(-pow(d / 0.14, 2.0));
    float sheenB = exp(-pow((d + 0.045) / 0.16, 2.0));
    vec3 prismSheen = (u_accent * sheenR + vec3(0.85, 0.95, 1.0) * sheenG * 0.75 + u_accent2 * sheenB) * inside * 0.18 * env;

    // Bright synchronized glint racing right along the window perimeter
    float borderMask = exp(-pow(sdf / (2.5 * dpr), 2.0));
    float haloMask = exp(-abs(sdf) / (11.0 * dpr)) * smoothstep(-2.0 * dpr, 2.0 * dpr, sdf);
    float glint = exp(-pow(d / 0.24, 2.0));

    vec3 edgeCol = mix(u_accent, u_accent2, clamp(0.5 + d * 2.0, 0.0, 1.0));
    vec3 edgeGlow = (edgeCol * (borderMask * 1.15 + haloMask * 0.55) + vec3(0.96, 0.98, 1.0) * borderMask * 0.45) * (0.28 + 0.95 * glint) * env;

    vec3 rgb = prismSheen + edgeGlow;
    float a = clamp((borderMask * (0.3 + 0.6 * glint) + haloMask * 0.35 * glint) * env + sheenG * inside * 0.08 * env, 0.0, 1.0);
    return vec4(rgb, a);
}

// Mode 2: Shockwave Expand (Window Fullscreen / Maximize Toggle)
vec4 renderShockwaveExpand(vec2 rel, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float env = sin(u_progress * 3.14159265);
    float sdf = sdRoundBox(rel, halfSize, radius);

    // Works vividly both for tiled windows AND true edge-to-edge fullscreen windows (where sdf <= 0 on screen):
    // - Entering fullscreen (u_flag=1): chromatic wave surges from interior outward to lock onto the full perimeter
    // - Exiting fullscreen (u_flag=0): chromatic wave contracts from outside onto the restored tiled border
    float minHalf = min(halfSize.x, halfSize.y);
    float innerStart = -min(minHalf * 0.42, 180.0 * dpr);
    float ringPos = (u_flag != 0) ? mix(innerStart, 28.0 * dpr, p) : mix(64.0 * dpr, -14.0 * dpr, p);

    // RGB chromatic triple-ring separation
    float ca = 6.5 * dpr * env;
    float w = mix(5.0, 13.0, p) * dpr;
    float rBand = exp(-pow((sdf - (ringPos + ca)) / w, 2.0));
    float gBand = exp(-pow((sdf - ringPos) / (w * 0.85), 2.0));
    float bBand = exp(-pow((sdf - (ringPos - ca)) / w, 2.0));

    // Corner energy surges (4 corners of the window, visible inside monitor bounds even in fullscreen)
    vec2 norm = abs(rel) / max(halfSize, vec2(1.0));
    float cornerBoost = smoothstep(0.55, 0.98, min(norm.x, norm.y));

    // Crisp locking perimeter glow (symmetric across sdf=0 so edge-to-edge fullscreen gets a vivid inner neon bevel)
    float lockBorder = exp(-pow((sdf + 2.0 * dpr) / (3.2 * dpr), 2.0)) * (0.70 + 0.60 * cornerBoost);
    float innerRim = exp(-max(-sdf, 0.0) / (26.0 * dpr)) * (1.0 - smoothstep(-1.0 * dpr, 2.0 * dpr, sdf)) * (0.28 + 0.35 * cornerBoost);

    vec3 ringRgb = u_accent * rBand * 0.95 + vec3(0.92, 0.96, 1.0) * gBand * 0.55 + u_accent2 * bBand * 0.95;
    vec3 borderCol = mix(u_accent, u_accent2, (u_flag != 0) ? p : (1.0 - p));
    vec3 rgb = (ringRgb * 0.82 + borderCol * (lockBorder * 1.15 + innerRim) + vec3(0.96, 0.98, 1.0) * lockBorder * 0.40) * env;

    float a = clamp(((rBand + gBand + bBand) * 0.24 + lockBorder * 0.60 + innerRim * 0.45) * env, 0.0, 1.0);
    return vec4(rgb, a);
}

// Mode 3: Prism Flash (Window Fullscreen / Maximize Toggle)
vec4 renderPrismFlash(vec2 rel, vec2 halfSize, float radius, float dpr) {
    float p = easeOutQuad(u_progress);
    float env = sin(u_progress * 3.14159265);
    float sdf = sdRoundBox(rel, halfSize, radius);

    // Symmetric angular tracer racing from 0 -> PI on both halves of the perimeter
    float ang = atan(rel.y, rel.x); // [-PI, PI]
    float halfAng = mod(ang + 3.14159265, 3.14159265) / 3.14159265; // [0, 1] twice around perimeter
    float head = (u_flag != 0) ? p : (1.0 - p);

    // Distance behind moving plasma arc head (wrapping smoothly)
    float delta = fract(head - halfAng);
    float trail = exp(-delta * 4.8) * (1.0 - smoothstep(0.75, 0.98, delta));
    float headSpark = exp(-pow(min(delta, 1.0 - delta) / 0.04, 2.0));

    // Slightly inset peak so arcs are unmistakably bright even along monitor-edge fullscreen borders
    float borderLine = exp(-pow((sdf + 2.5 * dpr) / (3.4 * dpr), 2.0));
    float rimAura = exp(-abs(sdf + 3.0 * dpr) / (18.0 * dpr));

    // Final convergence flash across full border
    float converge = smoothstep(0.62, 0.86, u_progress) * (1.0 - smoothstep(0.86, 1.0, u_progress));

    vec3 arcCol = mix(u_accent, u_accent2, trail);
    vec3 rgb = arcCol * (borderLine * (trail * 1.40 + converge * 1.00) + rimAura * (trail * 0.62 + converge * 0.35))
             + vec3(0.96, 0.98, 1.0) * (borderLine * headSpark * 1.25 + borderLine * converge * 0.70);
    rgb *= env;

    float a = clamp((borderLine * (trail * 0.78 + headSpark * 0.72 + converge * 0.62) + rimAura * trail * 0.36) * env, 0.0, 1.0);
    return vec4(rgb, a);
}

// Mode 4: Levitate Ripple (Window Tile / Float Toggle)
vec4 renderLevitateRipple(vec2 rel, vec2 halfSize, float radius, float dpr) {
    float p = easeOutCubic(u_progress);
    float env = sin(u_progress * 3.14159265);
    float sdf = sdRoundBox(rel, halfSize, radius);

    float maxSpread = 56.0 * dpr;
    float r1, r2;
    if (u_flag != 0) {
        // Floating: dual anti-gravity ripples radiating outward
        r1 = mix(2.0 * dpr, maxSpread, p);
        r2 = mix(-4.0 * dpr, maxSpread * 0.68, clamp((u_progress - 0.14) / 0.86, 0.0, 1.0));
    } else {
        // Re-tiling: magnetic snap-in ripples converging onto the border
        r1 = mix(maxSpread, 0.0, p);
        r2 = mix(maxSpread * 0.62, 0.0, clamp((u_progress - 0.10) / 0.90, 0.0, 1.0));
    }

    float outside = smoothstep(-2.0 * dpr, 2.0 * dpr, sdf);
    float wave1 = exp(-pow((sdf - r1) / (4.5 * dpr), 2.0)) * outside;
    float wave2 = exp(-pow((sdf - r2) / (3.8 * dpr), 2.0)) * outside * smoothstep(0.10, 0.25, u_progress);

    // Subtle levitation underglow (stronger under bottom edge when floating, uniform lock when tiling)
    float bottomBias = (u_flag != 0) ? mix(0.65, 1.35, smoothstep(-halfSize.y, halfSize.y, rel.y)) : 1.0;
    float halo = exp(-max(sdf, 0.0) / (22.0 * dpr)) * outside * bottomBias * 0.45;
    float border = exp(-pow(sdf / (2.2 * dpr), 2.0));

    vec3 primary = (u_flag != 0) ? u_accent2 : u_accent;
    vec3 secondary = (u_flag != 0) ? u_accent : u_accent2;

    vec3 rgb = primary * (wave1 * 1.05 + halo)
             + secondary * (wave2 * 0.85 + border * 0.80)
             + vec3(0.95, 0.98, 1.0) * (border * 0.35 + wave1 * 0.25);
    rgb *= env;

    float a = clamp((wave1 * 0.55 + wave2 * 0.42 + border * 0.50 + halo * 0.40) * env, 0.0, 1.0);
    return vec4(rgb, a);
}

// Mode 5: Phase Ring (Window Tile / Float Toggle — harmonic RGB chromatic contour wave)
vec4 renderPhaseRing(vec2 rel, vec2 halfSize, float radius, float dpr) {
    float env = sin(u_progress * 3.14159265);
    float sdf = sdRoundBox(rel, halfSize, radius);
    float ang = atan(rel.y, rel.x);

    float dir = (u_flag != 0) ? 1.0 : -1.0;
    float phase = u_progress * 10.0 * dir;

    // Three phase-offset harmonic waves dancing around the rounded window contour
    float offR = (sin(ang * 3.0 + phase) * 5.0 + 5.0) * dpr * env;
    float offG = (sin(ang * 3.0 + phase + 2.094) * 5.0 + 5.0) * dpr * env;
    float offB = (sin(ang * 3.0 + phase + 4.188) * 5.0 + 5.0) * dpr * env;

    float w = 3.2 * dpr;
    float bandR = exp(-pow((sdf - offR) / w, 2.0));
    float bandG = exp(-pow((sdf - offG) / w, 2.0));
    float bandB = exp(-pow((sdf - offB) / w, 2.0));

    float softHalo = exp(-abs(sdf) / (16.0 * dpr)) * smoothstep(-3.0 * dpr, 2.0 * dpr, sdf) * 0.40;

    vec3 rgb = (u_accent * bandR * 1.05 + vec3(0.88, 0.94, 1.0) * bandG * 0.55 + u_accent2 * bandB * 1.05
             + mix(u_accent, u_accent2, 0.5 + 0.5 * sin(ang * 2.0 + phase)) * softHalo) * env;

    float a = clamp(((bandR + bandG + bandB) * 0.30 + softHalo * 0.50) * env, 0.0, 1.0);
    return vec4(rgb, a);
}

void main() {
    vec2 px = v_uv * u_resolution;
    vec2 boxPos = u_box.xy;
    vec2 boxSize = max(u_box.zw, vec2(4.0));
    vec2 boxCenter = boxPos + boxSize * 0.5;
    vec2 halfSize = boxSize * 0.5;
    float dpr = max(u_dpr, 1.0);
    float radius = clamp(u_rounding, 0.0, min(halfSize.x, halfSize.y));
    vec2 rel = px - boxCenter;

    vec4 res = vec4(0.0);
    if (u_mode == 0) {
        res = renderPulseHalo(rel, halfSize, radius, dpr);
    } else if (u_mode == 1) {
        res = renderPrismSweep(rel, halfSize, radius, dpr);
    } else if (u_mode == 2) {
        res = renderShockwaveExpand(rel, halfSize, radius, dpr);
    } else if (u_mode == 3) {
        res = renderPrismFlash(rel, halfSize, radius, dpr);
    } else if (u_mode == 4) {
        res = renderLevitateRipple(rel, halfSize, radius, dpr);
    } else {
        res = renderPhaseRing(rel, halfSize, radius, dpr);
    }

    fragColor = res;
}
)GLSL";

} // namespace HyprTransitions::Shaders
