// HyprShaders Transitions — Interactive WebGL2 Showcase, Usage Docs & Local Preview Studio
//
// Data-driven architecture:
//   - All effect metadata and verbatim `#version 300 es` GLSL fragment shaders are loaded
//     from `manifest.json` (exported directly from C++ EffectRegistry.hpp + TransitionShaders.hpp).
//   - Adding a new effect to an existing shader program requires ZERO changes here.
//   - Adding a brand-new shader program only requires registering a renderer function in
//     `SHADER_RENDERERS` below (and optionally custom sliders in `EXTRA_UNIFORM_SCHEMAS`).

const W = 1280;
const H = 720;

// WebGL2 vertex shader flipping V so v_uv.y = 0 at canvas top (matching Hyprland's top-left origin)
const WEBGL2_VERT = `#version 300 es
precision highp float;
layout(location = 0) in vec2 a_pos;
out vec2 v_uv;
void main() {
    v_uv = vec2(a_pos.x * 0.5 + 0.5, 0.5 - a_pos.y * 0.5);
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
`;

// Offscreen FBO vertex shader (no Y flip inside FBO-to-FBO passes)
const FBO_VERT = `#version 300 es
precision highp float;
layout(location = 0) in vec2 a_pos;
out vec2 v_uv;
void main() {
    v_uv = a_pos * 0.5 + 0.5;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
`;

const BLIT_FRAG = `#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 fragColor;
uniform sampler2D u_tex;
uniform vec4 u_srcRect;
uniform vec4 u_dstRect;
uniform float u_alpha;
void main() {
    vec2 local = (v_uv - u_dstRect.xy) / max(u_dstRect.zw, vec2(0.0001));
    if (local.x < 0.0 || local.x > 1.0 || local.y < 0.0 || local.y > 1.0) discard;
    vec2 suv = u_srcRect.xy + local * u_srcRect.zw;
    fragColor = texture(u_tex, suv) * u_alpha;
}
`;

const clamp01 = (v) => Math.max(0, Math.min(1, v));
const lerp = (a, b, t) => a + (b - a) * t;
const easePower3In = (u) => { u = clamp01(u); return u * u * u; };
const easePower3Out = (u) => { u = clamp01(u); const inv = 1 - u; return 1 - inv * inv * inv; };

function hexToRgb(hex) {
  const clean = hex.replace("#", "");
  if (clean.length !== 6) return [0.655, 0.545, 0.98];
  return [
    parseInt(clean.slice(0, 2), 16) / 255,
    parseInt(clean.slice(2, 4), 16) / 255,
    parseInt(clean.slice(4, 6), 16) / 255,
  ];
}

function normBox(b) {
  return [b.x / W, b.y / H, b.w / W, b.h / H];
}

function lerpBox(a, b, t) {
  return {
    x: lerp(a.x, b.x, t),
    y: lerp(a.y, b.y, t),
    w: lerp(a.w, b.w, t),
    h: lerp(a.h, b.h, t),
  };
}

// Mirrors TransitionTypes.hpp::evaluateTransition() for scale/blur workspace transitions
function evaluateScaleTransition(effectId, progress, duration, reverse, blurPx) {
  const totalDur = Math.max(duration, 0.05);
  const t = clamp01(progress) * totalDur;
  const out = {
    oldScale: 1, oldAlpha: 1, oldBlur: 0,
    newScale: 1, newAlpha: 1, newBlur: 0,
    newOnTop: true,
  };

  if (effectId === "zoom-through") {
    const overlap = (0.15 / 0.55) * totalDur;
    const segDur = Math.max(totalDur - overlap, 0.01);
    const e1 = easePower3In(t / segDur);
    const s2Started = t >= overlap;
    const e2 = s2Started ? easePower3Out((t - overlap) / segDur) : 0;
    const oldTarget = reverse ? 0.5 : 2.5;
    const newStart = reverse ? 2.5 : 0.5;
    out.oldScale = lerp(1.0, oldTarget, e1);
    out.oldAlpha = lerp(1.0, 0.0, e1);
    out.oldBlur = lerp(0.0, blurPx, e1);
    out.newScale = lerp(newStart, 1.0, e2);
    out.newAlpha = s2Started ? lerp(0.0, 1.0, e2) : 0;
    out.newBlur = s2Started ? lerp(blurPx, 0.0, e2) : blurPx;
    out.newOnTop = true;
  } else if (effectId === "zoom-out") {
    const u = clamp01(t / totalDur);
    if (!reverse) {
      const e = easePower3In(u);
      out.oldScale = lerp(1.0, 0.3, e);
      out.oldAlpha = lerp(1.0, 0.0, e);
      out.newOnTop = false;
    } else {
      const e = easePower3Out(u);
      out.newScale = lerp(0.3, 1.0, e);
      out.newAlpha = lerp(0.0, 1.0, e);
      out.newOnTop = true;
    }
  }
  return out;
}

// =============================================================================
// Extensible Shader Renderer Registry
// =============================================================================
// Keyed by `effect.shaderProgram` from manifest.json.
// To support a brand-new shader program exported in manifest.json, register a
// handler `(engine, effect, state)` here.
const SHADER_RENDERERS = {
  composite(engine, effect, state) {
    const gl = engine.gl;
    const f = evaluateScaleTransition(effect.id, state.progress, state.duration, state.reverse, state.blur);
    const oldT = state.reverse ? engine.tex.workspace_b : engine.tex.workspace_a;
    const newT = state.reverse ? engine.tex.workspace_a : engine.tex.workspace_b;
    const dOld = f.oldAlpha > 0.001 ? engine.applyBlur(oldT, f.oldBlur, engine.blurOld) : oldT;
    const dNew = f.newAlpha > 0.001 ? engine.applyBlur(newT, f.newBlur, engine.blurNew) : newT;

    const p = engine.progs.composite;
    gl.viewport(0, 0, W, H);
    gl.disable(gl.BLEND);
    gl.useProgram(p);
    gl.bindVertexArray(engine.vao);
    engine.bindTex(0, dOld); gl.uniform1i(gl.getUniformLocation(p, "u_texOld"), 0);
    engine.bindTex(1, dNew); gl.uniform1i(gl.getUniformLocation(p, "u_texNew"), 1);
    gl.uniform2f(gl.getUniformLocation(p, "u_resolution"), W, H);
    gl.uniform1f(gl.getUniformLocation(p, "u_oldScale"), f.oldScale);
    gl.uniform1f(gl.getUniformLocation(p, "u_oldAlpha"), f.oldAlpha);
    gl.uniform1f(gl.getUniformLocation(p, "u_newScale"), f.newScale);
    gl.uniform1f(gl.getUniformLocation(p, "u_newAlpha"), f.newAlpha);
    gl.uniform1i(gl.getUniformLocation(p, "u_newOnTop"), f.newOnTop ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(p, "u_opaqueOutput"), 1);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  },

  transition_fx(engine, effect, state) {
    const gl = engine.gl;
    const oldT = state.reverse ? engine.tex.workspace_b : engine.tex.workspace_a;
    const newT = state.reverse ? engine.tex.workspace_a : engine.tex.workspace_b;

    const p = engine.progs.transition_fx;
    gl.viewport(0, 0, W, H);
    gl.disable(gl.BLEND);
    gl.useProgram(p);
    gl.bindVertexArray(engine.vao);
    engine.bindTex(0, oldT); gl.uniform1i(gl.getUniformLocation(p, "u_texOld"), 0);
    engine.bindTex(1, newT); gl.uniform1i(gl.getUniformLocation(p, "u_texNew"), 1);
    gl.uniform2f(gl.getUniformLocation(p, "u_resolution"), W, H);
    gl.uniform1i(gl.getUniformLocation(p, "u_mode"), effect.shaderMode);
    gl.uniform1f(gl.getUniformLocation(p, "u_progress"), clamp01(state.progress));
    gl.uniform1i(gl.getUniformLocation(p, "u_reverse"), state.reverse ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(p, "u_opaqueOutput"), 1);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  },

  special_fx(engine, effect, state) {
    const gl = engine.gl;
    engine.blit(engine.tex.workspace_a, [0, 0, 1, 1], [0, 0, 1, 1], 1.0, false);

    const p = engine.progs.special_fx;
    engine.enablePremulBlend();
    gl.useProgram(p);
    gl.bindVertexArray(engine.vao);
    engine.bindTex(0, engine.tex.special_ws); gl.uniform1i(gl.getUniformLocation(p, "u_tex"), 0);
    gl.uniform2f(gl.getUniformLocation(p, "u_resolution"), W, H);
    gl.uniform1i(gl.getUniformLocation(p, "u_mode"), effect.shaderMode);
    gl.uniform1f(gl.getUniformLocation(p, "u_progress"), clamp01(state.progress));
    gl.uniform1f(gl.getUniformLocation(p, "u_time"), state.timeSec);
    gl.uniform1i(gl.getUniformLocation(p, "u_revealing"), state.reverse ? 0 : 1);
    gl.uniform3fv(gl.getUniformLocation(p, "u_accent"), hexToRgb(state.accent1));
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  },

  window_snapshot(engine, effect, state) {
    const gl = engine.gl;
    const layout = engine.manifest.layout;
    engine.blit(engine.tex.desktop_base, [0, 0, 1, 1], [0, 0, 1, 1], 1.0, false);

    const p = engine.progs.window_snapshot;
    const b = layout.targetBox;
    engine.enablePremulBlend();
    gl.useProgram(p);
    gl.bindVertexArray(engine.vao);
    engine.bindTex(0, engine.tex.window_target); gl.uniform1i(gl.getUniformLocation(p, "u_tex"), 0);
    gl.uniform2f(gl.getUniformLocation(p, "u_resolution"), W, H);
    gl.uniform4f(gl.getUniformLocation(p, "u_box"), b.x, b.y, b.w, b.h);
    gl.uniform1f(gl.getUniformLocation(p, "u_rounding"), layout.rounding);
    gl.uniform1f(gl.getUniformLocation(p, "u_dpr"), 1.0);
    gl.uniform1i(gl.getUniformLocation(p, "u_mode"), effect.shaderMode);
    gl.uniform1f(gl.getUniformLocation(p, "u_progress"), clamp01(state.progress));
    gl.uniform1f(gl.getUniformLocation(p, "u_time"), state.timeSec);
    gl.uniform3fv(gl.getUniformLocation(p, "u_accent"), hexToRgb(state.accent1));
    gl.uniform3fv(gl.getUniformLocation(p, "u_accent2"), hexToRgb(state.accent2));
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  },

  window_reactive(engine, effect, state) {
    const gl = engine.gl;
    const layout = engine.manifest.layout;
    engine.blit(engine.tex.desktop_base, [0, 0, 1, 1], [0, 0, 1, 1], 1.0, false);

    let box = layout.targetBox;
    let rounding = layout.rounding;
    if (effect.category === "window-fullscreen") {
      const e = easePower3Out(state.progress);
      box = state.reverse ? lerpBox(layout.fullscreenBox, layout.targetBox, e) : lerpBox(layout.targetBox, layout.fullscreenBox, e);
      rounding = state.reverse ? lerp(0, layout.rounding, e) : lerp(layout.rounding, 0, e);
    } else if (effect.category === "window-float") {
      const e = easePower3Out(state.progress);
      box = state.reverse ? lerpBox(layout.floatBox, layout.targetBox, e) : lerpBox(layout.targetBox, layout.floatBox, e);
    }
    engine.blit(engine.tex.window_target, normBox(layout.targetBox), normBox(box), 1.0, true);

    const p = engine.progs.window_reactive;
    engine.enablePremulBlend();
    gl.useProgram(p);
    gl.bindVertexArray(engine.vao);
    gl.uniform2f(gl.getUniformLocation(p, "u_resolution"), W, H);
    gl.uniform4f(gl.getUniformLocation(p, "u_box"), box.x, box.y, box.w, box.h);
    gl.uniform1f(gl.getUniformLocation(p, "u_rounding"), rounding);
    gl.uniform1f(gl.getUniformLocation(p, "u_dpr"), 1.0);
    gl.uniform1i(gl.getUniformLocation(p, "u_mode"), effect.shaderMode);
    gl.uniform1f(gl.getUniformLocation(p, "u_progress"), clamp01(state.progress));
    gl.uniform1f(gl.getUniformLocation(p, "u_time"), state.timeSec);
    gl.uniform1i(gl.getUniformLocation(p, "u_flag"), state.reverse ? 0 : 1);
    gl.uniform3fv(gl.getUniformLocation(p, "u_accent"), hexToRgb(state.accent1));
    gl.uniform3fv(gl.getUniformLocation(p, "u_accent2"), hexToRgb(state.accent2));
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  },

  flame_wrap(engine, effect, state) {
    const gl = engine.gl;
    const layout = engine.manifest.layout;
    engine.blit(engine.tex.workspace_a, [0, 0, 1, 1], [0, 0, 1, 1], 1.0, false);
    engine.blit(engine.tex.notification, [0, 0, 1, 1], [0, 0, 1, 1], 1.0, true);

    const p = engine.progs.flame_wrap;
    const b = layout.notifBox;
    engine.enablePremulBlend();
    gl.useProgram(p);
    gl.bindVertexArray(engine.vao);
    gl.uniform1i(gl.getUniformLocation(p, "u_hasMask"), 0);
    gl.uniform2f(gl.getUniformLocation(p, "u_resolution"), W, H);
    gl.uniform4f(gl.getUniformLocation(p, "u_box"), b.x, b.y, b.w, b.h);
    gl.uniform1f(gl.getUniformLocation(p, "u_time"), state.timeSec);
    gl.uniform1f(gl.getUniformLocation(p, "u_dpr"), 1.0);
    gl.uniform3fv(gl.getUniformLocation(p, "u_flameColor"), hexToRgb(state.accent1));
    gl.uniform1f(gl.getUniformLocation(p, "u_intensity"), state.flameIntensity);
    gl.uniform1f(gl.getUniformLocation(p, "u_spread"), 12.0);
    gl.uniform1f(gl.getUniformLocation(p, "u_smoke"), 0.0);
    gl.uniform1f(gl.getUniformLocation(p, "u_ember"), 1.05);
    gl.uniform1f(gl.getUniformLocation(p, "u_scorch"), 0.0);
    gl.uniform1f(gl.getUniformLocation(p, "u_sparks"), state.flameSparks);
    gl.uniform1f(gl.getUniformLocation(p, "u_sparkSpeed"), 0.85);
    gl.uniform1f(gl.getUniformLocation(p, "u_sparkDensity"), 1.1);
    gl.uniform1f(gl.getUniformLocation(p, "u_sparkSize"), 0.4);
    gl.uniform1f(gl.getUniformLocation(p, "u_turbulence"), 0.6);
    gl.uniform1f(gl.getUniformLocation(p, "u_turbScale"), 1.6);
    gl.uniform1f(gl.getUniformLocation(p, "u_turbReach"), 6.0);
    gl.uniform1f(gl.getUniformLocation(p, "u_radius"), layout.notifRounding);
    gl.uniform1f(gl.getUniformLocation(p, "u_speed"), 0.95);
    gl.uniform1f(gl.getUniformLocation(p, "u_height"), state.flameHeight);
    gl.uniform1f(gl.getUniformLocation(p, "u_scale"), 0.55);
    gl.uniform1f(gl.getUniformLocation(p, "u_rim"), 0.0);
    gl.uniform1f(gl.getUniformLocation(p, "u_opacity"), 1.0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  },
};

// Optional per-effect extra uniform sliders (keyed by effect.id)
const EXTRA_UNIFORM_SCHEMAS = {
  "zoom-through": [
    { key: "blur", label: "Peak Blur", min: 0, max: 24, step: 0.5, fmt: (v) => `${v.toFixed(1)}px` },
  ],
  "flame-wrap": [
    { key: "flameIntensity", label: "Flame Intensity", min: 0, max: 2.5, step: 0.05, fmt: (v) => v.toFixed(2) },
    { key: "flameHeight", label: "Flame Height", min: 20, max: 220, step: 2, fmt: (v) => `${Math.round(v)}px` },
    { key: "flameSparks", label: "Rising Sparks", min: 0, max: 2.0, step: 0.05, fmt: (v) => v.toFixed(2) },
  ],
};

class HyprShaderEngine {
  constructor(canvas, manifest, images) {
    this.canvas = canvas;
    this.manifest = manifest;
    const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, premultipliedAlpha: true });
    if (!gl) throw new Error("WebGL2 is not available in this browser.");
    this.gl = gl;

    this.vao = gl.createVertexArray();
    gl.bindVertexArray(this.vao);
    const vbo = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    gl.bindVertexArray(null);

    // Compile all shaders declared in manifest.json dynamically
    this.progs = { blit: this._link(WEBGL2_VERT, BLIT_FRAG) };
    for (const [name, fragSrc] of Object.entries(manifest.shaders)) {
      const vertSrc = name === "blur" ? FBO_VERT : WEBGL2_VERT;
      this.progs[name] = this._link(vertSrc, fragSrc);
    }

    this.tex = {};
    for (const [k, img] of Object.entries(images)) {
      const premul = (k === "window_target" || k === "special_ws" || k === "notification");
      this.tex[k] = this._uploadImage(img, premul);
    }

    this.blurOld = this._makeBlurScratch(W / 2, H / 2);
    this.blurNew = this._makeBlurScratch(W / 2, H / 2);
  }

  _compile(type, src) {
    const gl = this.gl;
    const sh = gl.createShader(type);
    gl.shaderSource(sh, src);
    gl.compileShader(sh);
    if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
      const log = gl.getShaderInfoLog(sh);
      gl.deleteShader(sh);
      throw new Error(`GLSL compile error: ${log}`);
    }
    return sh;
  }

  _link(vsSrc, fsSrc) {
    const gl = this.gl;
    const vs = this._compile(gl.VERTEX_SHADER, vsSrc);
    const fs = this._compile(gl.FRAGMENT_SHADER, fsSrc);
    const prog = gl.createProgram();
    gl.attachShader(prog, vs);
    gl.attachShader(prog, fs);
    gl.linkProgram(prog);
    gl.deleteShader(vs);
    gl.deleteShader(fs);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
      throw new Error(`GLSL link error: ${gl.getProgramInfoLog(prog)}`);
    }
    return prog;
  }

  _uploadImage(img, premul) {
    const gl = this.gl;
    const t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
    gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, premul);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img);
    return t;
  }

  _makeBlurScratch(w, h) {
    const gl = this.gl;
    const makePair = () => {
      const tex = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      const fbo = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      return { fbo, tex };
    };
    return { a: makePair(), b: makePair(), w, h };
  }

  bindTex(unit, tex) {
    const gl = this.gl;
    gl.activeTexture(gl.TEXTURE0 + unit);
    gl.bindTexture(gl.TEXTURE_2D, tex);
  }

  enablePremulBlend() {
    const gl = this.gl;
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }

  applyBlur(srcTex, blurPx, scratch) {
    if (blurPx <= 0.35) return srcTex;
    const gl = this.gl;
    const p = this.progs.blur;
    gl.disable(gl.BLEND);
    gl.viewport(0, 0, scratch.w, scratch.h);
    gl.useProgram(p);
    gl.bindVertexArray(this.vao);
    gl.uniform1i(gl.getUniformLocation(p, "u_tex"), 0);

    gl.bindFramebuffer(gl.FRAMEBUFFER, scratch.a.fbo);
    this.bindTex(0, srcTex);
    gl.uniform2f(gl.getUniformLocation(p, "u_dir"), blurPx / W, 0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

    gl.bindFramebuffer(gl.FRAMEBUFFER, scratch.b.fbo);
    this.bindTex(0, scratch.a.tex);
    gl.uniform2f(gl.getUniformLocation(p, "u_dir"), 0, blurPx / H);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return scratch.b.tex;
  }

  blit(tex, srcRect, dstRect, alpha = 1.0, blend = true) {
    const gl = this.gl;
    const p = this.progs.blit;
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, W, H);
    if (blend) this.enablePremulBlend();
    else gl.disable(gl.BLEND);

    gl.useProgram(p);
    gl.bindVertexArray(this.vao);
    this.bindTex(0, tex);
    gl.uniform1i(gl.getUniformLocation(p, "u_tex"), 0);
    gl.uniform4fv(gl.getUniformLocation(p, "u_srcRect"), srcRect);
    gl.uniform4fv(gl.getUniformLocation(p, "u_dstRect"), dstRect);
    gl.uniform1f(gl.getUniformLocation(p, "u_alpha"), alpha);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  }

  draw(effect, state) {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, W, H);
    gl.clearColor(0.03, 0.03, 0.06, 1.0);
    gl.clear(gl.COLOR_BUFFER_BIT);

    const renderer = SHADER_RENDERERS[effect.shaderProgram];
    if (renderer) renderer(this, effect, state);
  }
}

// =============================================================================
// Studio UI & Lua Config Builder State
// =============================================================================
const DEFAULT_SELECTED_BY_KEY = {
  effect: "chromatic-portal",
  special_effect: "ember-dissolve",
  window_open_effect: "holo-materialize",
  window_close_effect: "ember-vaporize",
  window_focus_effect: "pulse-halo",
  window_fullscreen_effect: "shockwave-expand",
  window_float_effect: "levitate-ripple",
  window_move_ws_effect: "portal-eject",
  window_effect: "flame-wrap",
};

const state = {
  manifest: null,
  images: null,
  engine: null,
  activeCategory: "all",
  cardViewMode: "video",
  autoplayAll: true,
  selectedConfig: { ...DEFAULT_SELECTED_BY_KEY },
  compareIds: [],
  cmpEngines: [],
  cmpPlaying: true,
  cmpProgress: 0,
  cmpSpeed: 1,
  // Live Inspector state
  inspEffect: null,
  playing: true,
  loop: true,
  speed: 1.0,
  progress: 0,
  reverse: false,
  duration: 0.35,
  accent1: "#a78bfa",
  accent2: "#38bdf8",
  blur: 8.0,
  flameIntensity: 1.15,
  flameHeight: 112,
  flameSparks: 0.35,
  dwellTimer: 0,
  timeSec: 0,
};

function loadImage(src) {
  return new Promise((resolve, reject) => {
    const img = new Image();
    img.onload = () => resolve(img);
    img.onerror = () => reject(new Error(`Failed to load ${src}`));
    img.src = src;
  });
}

function selectForConfig(effect) {
  state.selectedConfig[effect.configKey] = effect.id;
  syncSelectedConfigUI();
}

function syncSelectedConfigUI() {
  document.querySelectorAll(".card").forEach((card) => {
    const eff = state.manifest.effects.find((x) => x.id === card.dataset.id);
    if (!eff) return;
    const isSelected = state.selectedConfig[eff.configKey] === eff.id;
    card.classList.toggle("selected-cfg", isSelected);
    const btn = card.querySelector(".btn-use-cfg");
    if (btn) {
      btn.textContent = isSelected ? "✓ Selected" : "Use in Config";
      btn.classList.toggle("btn-selected", isSelected);
      btn.classList.toggle("btn-ghost", !isSelected);
    }
  });
  if (state.inspEffect) {
    const isSel = state.selectedConfig[state.inspEffect.configKey] === state.inspEffect.id;
    const btn = document.getElementById("btnInspSelectCfg");
    btn.textContent = isSel ? "✓ Selected in Config" : "Use in Config";
    btn.classList.toggle("btn-selected", isSel);
    btn.classList.toggle("btn-ghost", !isSel);
  }
}

function buildCategoryPills() {
  const wrap = document.getElementById("categoryPills");
  const cats = new Map();
  for (const e of state.manifest.effects) {
    if (!cats.has(e.category)) cats.set(e.category, { label: e.categoryLabel, count: 0 });
    cats.get(e.category).count++;
  }

  const allBtn = document.createElement("button");
  allBtn.className = "cat-pill active";
  allBtn.dataset.cat = "all";
  allBtn.innerHTML = `All <span class="count">${state.manifest.effects.length}</span>`;
  wrap.appendChild(allBtn);

  for (const [slug, info] of cats.entries()) {
    const btn = document.createElement("button");
    btn.className = "cat-pill";
    btn.dataset.cat = slug;
    btn.innerHTML = `${info.label} <span class="count">${info.count}</span>`;
    wrap.appendChild(btn);
  }

  wrap.addEventListener("click", (ev) => {
    const btn = ev.target.closest(".cat-pill");
    if (!btn) return;
    state.activeCategory = btn.dataset.cat;
    wrap.querySelectorAll(".cat-pill").forEach((b) => b.classList.toggle("active", b === btn));
    renderGallery();
  });
}

function renderGallery() {
  const gallery = document.getElementById("gallery");
  gallery.innerHTML = "";

  const groups = new Map();
  for (const e of state.manifest.effects) {
    if (state.activeCategory !== "all" && e.category !== state.activeCategory) continue;
    if (!groups.has(e.category)) groups.set(e.category, { meta: e, items: [] });
    groups.get(e.category).items.push(e);
  }

  for (const [, grp] of groups.entries()) {
    const sec = document.createElement("section");
    sec.innerHTML = `
      <div class="section-head">
        <h2>${grp.meta.categoryLabel} <span class="badge tier-${grp.meta.tier}">${grp.meta.tier.toUpperCase()}</span></h2>
        <span class="section-meta">${grp.meta.keybind} · <code>${grp.meta.configKey}</code></span>
      </div>
      <div class="cards-grid"></div>
    `;
    const grid = sec.querySelector(".cards-grid");

    for (const e of grp.items) {
      const isSelected = state.selectedConfig[e.configKey] === e.id;
      const cmpChecked = state.compareIds.includes(e.id);
      const card = document.createElement("article");
      card.className = `card${isSelected ? " selected-cfg" : ""}`;
      card.dataset.id = e.id;

      let mediaHtml = "";
      let mediaCls = "card-media";
      if (state.cardViewMode === "video") {
        mediaHtml = `
          <video src="${e.assets.video}" poster="${e.assets.poster}" loop muted playsinline ${state.autoplayAll ? "autoplay" : ""}></video>
          <span class="media-overlay-btn">⚡ Live WebGL2</span>
        `;
      } else if (state.cardViewMode === "filmstrip") {
        mediaCls += " filmstrip-mode";
        mediaHtml = `<img src="${e.assets.filmstrip}" alt="${e.label} 5-frame filmstrip" loading="lazy" />`;
      } else {
        mediaHtml = `
          <img src="${e.assets.poster}" alt="${e.label}" loading="lazy" />
          <span class="media-overlay-btn">⚡ Live WebGL2</span>
        `;
      }

      card.innerHTML = `
        <div class="${mediaCls}">${mediaHtml}</div>
        <div class="card-body">
          <div class="card-top">
            <div>
              <h3 class="card-title">${e.label}</h3>
              <div class="card-id">${e.configKey} = "${e.id}"</div>
            </div>
            <div class="badges">
              <span class="badge">${e.styleTag}</span>
            </div>
          </div>
          <p class="card-desc">${e.description}</p>
          <div class="card-footer">
            <button class="btn small btn-use-cfg ${isSelected ? "btn-selected" : "btn-ghost"}">${isSelected ? "✓ Selected" : "Use in Config"}</button>
            <label class="cmp-check">
              <input type="checkbox" ${cmpChecked ? "checked" : ""} />
              <span>Compare</span>
            </label>
          </div>
        </div>
      `;

      const mediaEl = card.querySelector(".card-media");
      mediaEl.addEventListener("click", () => openInspector(e));
      if (state.cardViewMode === "video" && !state.autoplayAll) {
        const vid = mediaEl.querySelector("video");
        mediaEl.addEventListener("mouseenter", () => vid.play().catch(() => {}));
        mediaEl.addEventListener("mouseleave", () => vid.pause());
      }

      card.querySelector(".btn-use-cfg").addEventListener("click", () => selectForConfig(e));

      card.querySelector(".cmp-check input").addEventListener("change", (ev) => {
        if (ev.target.checked) {
          if (state.compareIds.length >= 3) {
            const removed = state.compareIds.shift();
            const oldCb = document.querySelector(`.card[data-id="${removed}"] .cmp-check input`);
            if (oldCb) oldCb.checked = false;
          }
          state.compareIds.push(e.id);
        } else {
          state.compareIds = state.compareIds.filter((id) => id !== e.id);
        }
        updateCompareButton();
      });

      grid.appendChild(card);
    }

    gallery.appendChild(sec);
  }
}

function updateCompareButton() {
  const btn = document.getElementById("btnCompare");
  document.getElementById("cntCompare").textContent = state.compareIds.length;
  btn.disabled = state.compareIds.length < 2;
}

function updateSingleLuaSnippet() {
  const e = state.inspEffect;
  if (!e) return;
  const lines = [
    "hl.config({",
    "  plugin = {",
    "    hyprshaders_transitions = {",
    `      ${e.configKey} = "${e.id}",`,
  ];
  if (e.durationKey) lines.push(`      ${e.durationKey} = ${state.duration.toFixed(2)},`);
  if (e.category.startsWith("window-")) {
    lines.push(`      window_accent = "${state.accent1}",`);
    lines.push(`      window_accent_secondary = "${state.accent2}",`);
  } else if (e.category === "special") {
    lines.push(`      special_accent = "${state.accent1}",`);
  } else if (e.id === "zoom-through") {
    lines.push(`      blur = ${state.blur.toFixed(1)},`);
  } else if (e.id === "flame-wrap") {
    lines.push(`      flame_color = "${state.accent1}",`);
    lines.push(`      flame_intensity = ${state.flameIntensity.toFixed(2)},`);
    lines.push(`      flame_height = ${Math.round(state.flameHeight)},`);
    lines.push(`      flame_sparks = ${state.flameSparks.toFixed(2)},`);
  }
  lines.push("    },", "  },", "})");
  document.getElementById("luaSnippet").textContent = lines.join("\n");
}

function openInspector(effect) {
  closeCompare();
  state.inspEffect = effect;
  state.progress = 0;
  state.reverse = false;
  state.playing = true;
  state.dwellTimer = 0;
  state.duration = effect.defaultDuration;

  document.getElementById("inspector").classList.remove("hidden");
  document.getElementById("inspTitle").textContent = `${effect.categoryLabel} · ${effect.label}`;
  document.getElementById("inspDesc").textContent = effect.description;
  document.getElementById("inspBadges").innerHTML = `
    <span class="badge tier-${effect.tier}">${effect.tier.toUpperCase()}</span>
    <span class="badge">${effect.keybind}</span>
    <span class="badge">${effect.shaderProgram} (mode ${effect.shaderMode})</span>
  `;
  document.getElementById("inspFilmstrip").src = effect.assets.filmstrip;
  document.getElementById("rngDuration").value = state.duration;
  document.getElementById("lblDuration").textContent = `${state.duration.toFixed(2)}s`;
  document.getElementById("btnPlayPause").textContent = "Pause";

  const dirBtn = document.getElementById("btnToggleDir");
  if (effect.supportsReverse) {
    dirBtn.classList.remove("hidden");
    dirBtn.textContent = `Switch to ${effect.reverseLabel}`;
  } else {
    dirBtn.classList.add("hidden");
  }

  // Render schema-driven extra uniform controls
  const extra = document.getElementById("extraUniforms");
  extra.innerHTML = "";
  const schemas = EXTRA_UNIFORM_SCHEMAS[effect.id] || [];
  for (const s of schemas) {
    const label = document.createElement("label");
    label.className = "slider-label";
    label.innerHTML = `<span>${s.label}</span><code>${s.fmt(state[s.key])}</code>`;
    const input = document.createElement("input");
    input.type = "range";
    input.min = s.min;
    input.max = s.max;
    input.step = s.step;
    input.value = state[s.key];
    input.addEventListener("input", (ev) => {
      state[s.key] = parseFloat(ev.target.value);
      label.querySelector("code").textContent = s.fmt(state[s.key]);
      updateSingleLuaSnippet();
    });
    extra.appendChild(label);
    extra.appendChild(input);
  }

  syncSelectedConfigUI();
  updateSingleLuaSnippet();
  document.getElementById("inspector").scrollIntoView({ behavior: "smooth", block: "start" });
}

function openCompare() {
  if (state.compareIds.length < 2) return;
  document.getElementById("inspector").classList.add("hidden");
  state.inspEffect = null;

  const grid = document.getElementById("compareGrid");
  grid.innerHTML = "";
  state.cmpEngines = [];
  state.cmpProgress = 0;
  state.cmpPlaying = true;
  document.getElementById("btnCmpPlayPause").textContent = "Pause";

  for (const id of state.compareIds) {
    const eff = state.manifest.effects.find((x) => x.id === id);
    if (!eff) continue;
    const tile = document.createElement("div");
    tile.className = "compare-tile";
    tile.innerHTML = `
      <canvas width="1280" height="720"></canvas>
      <div class="compare-tile-foot">
        <strong>${eff.label}</strong>
        <span class="card-id">${eff.configKey} = "${eff.id}"</span>
      </div>
    `;
    grid.appendChild(tile);
    const engine = new HyprShaderEngine(tile.querySelector("canvas"), state.manifest, state.images);
    state.cmpEngines.push({ eff, engine });
  }

  document.getElementById("compareStage").classList.remove("hidden");
  document.getElementById("compareStage").scrollIntoView({ behavior: "smooth", block: "start" });
}

function closeCompare() {
  document.getElementById("compareStage").classList.add("hidden");
  state.cmpEngines = [];
}

function openModal(title, text) {
  document.getElementById("modalTitle").textContent = title;
  document.getElementById("modalText").value = text;
  document.getElementById("modalStatus").textContent = "";
  document.getElementById("exportDialog").showModal();
}

function generateFullLuaConfig() {
  const lines = [
    "hl.config({",
    "  plugin = {",
    "    hyprshaders_transitions = {",
    "      enabled = true,",
  ];

  // Emit one selected effect per unique configKey in registry order
  const emitted = new Set();
  for (const e of state.manifest.effects) {
    if (emitted.has(e.configKey)) continue;
    const chosenId = state.selectedConfig[e.configKey] || e.id;
    const chosen = state.manifest.effects.find((x) => x.configKey === e.configKey && x.id === chosenId) || e;
    emitted.add(e.configKey);

    lines.push(`      ${chosen.configKey} = "${chosen.id}",`);
    if (chosen.durationKey) {
      lines.push(`      ${chosen.durationKey} = ${chosen.defaultDuration.toFixed(2)},`);
    }
    if (chosen.configKey === "effect") {
      lines.push('      scope = "full",');
      if (chosen.id === "zoom-through") lines.push(`      blur = ${state.blur.toFixed(1)},`);
    }
    if (chosen.configKey === "special_effect") {
      lines.push(`      special_accent = "${state.accent1}",`);
    }
    if (chosen.configKey === "window_effect") {
      lines.push('      flame_target = "layer",');
      lines.push('      flame_layer_regex = "^quickshell-notifications$",');
      lines.push(`      flame_color = "${state.accent1}",`);
    }
  }

  lines.push(`      window_accent = "${state.accent1}",`);
  lines.push(`      window_accent_secondary = "${state.accent2}",`);
  lines.push("    },", "  },", "})");
  return lines.join("\n");
}

// Animation loop
let lastTs = performance.now();
function tick(now) {
  const dt = Math.min((now - lastTs) / 1000, 0.05);
  lastTs = now;
  state.timeSec += dt;

  if (state.inspEffect && state.engine) {
    const eff = state.inspEffect;
    if (state.playing) {
      if (eff.category === "notification") {
        state.progress = (state.timeSec % eff.defaultDuration) / eff.defaultDuration;
      } else if (state.dwellTimer > 0) {
        state.dwellTimer -= dt;
        if (state.dwellTimer <= 0) {
          if (eff.supportsReverse) state.reverse = !state.reverse;
          state.progress = 0;
        }
      } else {
        state.progress += (dt * state.speed) / Math.max(state.duration, 0.05);
        if (state.progress >= 1.0) {
          state.progress = 1.0;
          if (state.loop) state.dwellTimer = 0.55;
          else {
            state.playing = false;
            document.getElementById("btnPlayPause").textContent = "Play";
          }
        }
      }
      document.getElementById("rngScrub").value = Math.round(state.progress * 1000);
      document.getElementById("lblScrub").textContent = `${Math.round(state.progress * 100)}%`;
    }

    document.getElementById("hudProgress").textContent = `t = ${state.progress.toFixed(2)}`;
    document.getElementById("hudDirection").textContent = state.reverse ? eff.reverseLabel : eff.forwardLabel;
    if (eff.supportsReverse) {
      document.getElementById("btnToggleDir").textContent = `Switch to ${state.reverse ? eff.forwardLabel : eff.reverseLabel}`;
    }

    state.engine.draw(eff, state);
  }

  if (state.cmpEngines.length > 0) {
    if (state.cmpPlaying) {
      state.cmpProgress += (dt * state.cmpSpeed) / 0.55;
      if (state.cmpProgress > 1.25) state.cmpProgress = 0;
      const p = clamp01(state.cmpProgress);
      document.getElementById("rngCmpScrub").value = Math.round(p * 1000);
      document.getElementById("lblCmpScrub").textContent = `${Math.round(p * 100)}%`;
    }
    const p = clamp01(state.cmpProgress);
    for (const { eff, engine } of state.cmpEngines) {
      engine.draw(eff, { ...state, progress: p, reverse: false, duration: eff.defaultDuration });
    }
  }

  requestAnimationFrame(tick);
}

function wireControls() {
  document.getElementById("btnQuickStart").addEventListener("click", () => {
    document.getElementById("quickStart").classList.toggle("hidden");
  });

  document.getElementById("cardViewMode").addEventListener("click", (ev) => {
    const btn = ev.target.closest("button");
    if (!btn) return;
    state.cardViewMode = btn.dataset.mode;
    document.querySelectorAll("#cardViewMode button").forEach((b) => b.classList.toggle("active", b === btn));
    renderGallery();
  });

  document.getElementById("chkAutoplayAll").addEventListener("change", (ev) => {
    state.autoplayAll = ev.target.checked;
    renderGallery();
  });

  document.getElementById("btnInspSelectCfg").addEventListener("click", () => {
    if (state.inspEffect) selectForConfig(state.inspEffect);
  });

  document.getElementById("btnCloseInspector").addEventListener("click", () => {
    document.getElementById("inspector").classList.add("hidden");
    state.inspEffect = null;
  });

  document.getElementById("btnPlayPause").addEventListener("click", () => {
    state.playing = !state.playing;
    if (state.playing && state.progress >= 1.0) state.progress = 0;
    document.getElementById("btnPlayPause").textContent = state.playing ? "Pause" : "Play";
  });

  document.getElementById("btnReplay").addEventListener("click", () => {
    state.progress = 0;
    state.dwellTimer = 0;
    state.playing = true;
    document.getElementById("btnPlayPause").textContent = "Pause";
  });

  document.getElementById("btnToggleDir").addEventListener("click", () => {
    state.reverse = !state.reverse;
    state.progress = 0;
    state.dwellTimer = 0;
    state.playing = true;
    document.getElementById("btnPlayPause").textContent = "Pause";
  });

  document.getElementById("rngScrub").addEventListener("input", (ev) => {
    state.playing = false;
    state.dwellTimer = 0;
    state.progress = parseInt(ev.target.value, 10) / 1000;
    document.getElementById("lblScrub").textContent = `${Math.round(state.progress * 100)}%`;
    document.getElementById("btnPlayPause").textContent = "Play";
  });

  document.getElementById("speedSeg").addEventListener("click", (ev) => {
    const btn = ev.target.closest("button");
    if (!btn) return;
    state.speed = parseFloat(btn.dataset.speed);
    document.querySelectorAll("#speedSeg button").forEach((b) => b.classList.toggle("active", b === btn));
  });

  document.getElementById("chkLoop").addEventListener("change", (ev) => {
    state.loop = ev.target.checked;
  });

  document.getElementById("rngDuration").addEventListener("input", (ev) => {
    state.duration = parseFloat(ev.target.value);
    document.getElementById("lblDuration").textContent = `${state.duration.toFixed(2)}s`;
    updateSingleLuaSnippet();
  });

  document.getElementById("colAccent1").addEventListener("input", (ev) => {
    state.accent1 = ev.target.value;
    updateSingleLuaSnippet();
  });

  document.getElementById("colAccent2").addEventListener("input", (ev) => {
    state.accent2 = ev.target.value;
    updateSingleLuaSnippet();
  });

  document.getElementById("btnCopySingleLua").addEventListener("click", () => {
    openModal("hyprland.lua Snippet", document.getElementById("luaSnippet").textContent);
  });

  document.getElementById("btnCompare").addEventListener("click", openCompare);
  document.getElementById("btnCloseCompare").addEventListener("click", closeCompare);
  document.getElementById("btnCmpPlayPause").addEventListener("click", () => {
    state.cmpPlaying = !state.cmpPlaying;
    document.getElementById("btnCmpPlayPause").textContent = state.cmpPlaying ? "Pause" : "Play";
  });
  document.getElementById("btnCmpReplay").addEventListener("click", () => {
    state.cmpProgress = 0;
    state.cmpPlaying = true;
    document.getElementById("btnCmpPlayPause").textContent = "Pause";
  });
  document.getElementById("rngCmpScrub").addEventListener("input", (ev) => {
    state.cmpPlaying = false;
    state.cmpProgress = parseInt(ev.target.value, 10) / 1000;
    document.getElementById("lblCmpScrub").textContent = `${Math.round(state.cmpProgress * 100)}%`;
    document.getElementById("btnCmpPlayPause").textContent = "Play";
  });
  document.getElementById("cmpSpeedSeg").addEventListener("click", (ev) => {
    const btn = ev.target.closest("button");
    if (!btn) return;
    state.cmpSpeed = parseFloat(btn.dataset.speed);
    document.querySelectorAll("#cmpSpeedSeg button").forEach((b) => b.classList.toggle("active", b === btn));
  });

  document.getElementById("btnCopyLua").addEventListener("click", () => {
    openModal("Generated hyprland.lua Config", generateFullLuaConfig());
  });
  document.getElementById("btnCloseModal").addEventListener("click", () => document.getElementById("exportDialog").close());
  document.getElementById("btnModalCopy").addEventListener("click", async () => {
    const txt = document.getElementById("modalText").value;
    try {
      await navigator.clipboard.writeText(txt);
      document.getElementById("modalStatus").textContent = "Copied to clipboard!";
    } catch {
      document.getElementById("modalText").select();
      document.execCommand("copy");
      document.getElementById("modalStatus").textContent = "Selected & copied!";
    }
  });
}

async function boot() {
  try {
    const res = await fetch("manifest.json", { cache: "no-store" });
    if (!res.ok) throw new Error(`HTTP ${res.status} fetching manifest.json`);
    state.manifest = await res.json();

    // Ensure every configKey in manifest has a valid initial selection
    for (const e of state.manifest.effects) {
      const cur = state.selectedConfig[e.configKey];
      const exists = state.manifest.effects.some((x) => x.configKey === e.configKey && x.id === cur);
      if (!exists) state.selectedConfig[e.configKey] = e.id;
    }

    const entries = await Promise.all(
      Object.entries(state.manifest.fixtures).map(async ([k, src]) => [k, await loadImage(src)])
    );
    state.images = Object.fromEntries(entries);
    state.engine = new HyprShaderEngine(document.getElementById("glCanvas"), state.manifest, state.images);

    buildCategoryPills();
    wireControls();
    renderGallery();
    document.getElementById("footerStats").textContent =
      `v${state.manifest.version} · ${state.manifest.effects.length} effects · ${Object.keys(state.manifest.shaders).length} GLSL ES 3.00 shaders`;
    requestAnimationFrame(tick);
  } catch (err) {
    document.getElementById("gallery").innerHTML = `
      <div class="loading-banner">
        Failed to initialize WebGL2 studio: <code>${err.message}</code><br/>
        Serve this directory over HTTP (e.g. <code>./scripts/build-showcase.sh --serve</code>).
      </div>
    `;
  }
}

boot();
