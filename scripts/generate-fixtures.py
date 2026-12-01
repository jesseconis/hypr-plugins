#!/usr/bin/env python3
"""
Generate high-resolution 1280x720 desktop scene fixtures for the
hyprshaders-transitions static asset renderer and WebGL2 Interactive Docs Studio.

Automatically detects your active `awww` wallpaper (falling back to
~/Pictures/wallpapers or a synthetic cyberpunk skyline for headless CI) and
composes realistic glassmorphic blurred Hyprland windows matching your desktop
aesthetics (rounding, violet-cyan gradient borders, top bar, Neovim, Telemetry,
Browser, Shell, Special scratchpad, and Quickshell notification toast).
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1280, 720
SCALE = 1.0

# Exact coordinates shared with plugins/hyprshaders-transitions/tools/render_showcase.cpp
LANDSCAPE_LAYOUT = {
    "w": 1280,
    "h": 720,
    "scale": 1.0,
    "bar": (16, 8, 1248, 32),
    "anchor": (24, 52, 604, 644),
    "target": (652, 52, 604, 644),
    "special": (230, 96, 820, 528),
    "notif": (902, 82, 354, 108),
    "rounding": 16,
    "special_rounding": 18,
    "notif_rounding": 14,
}

# Native 9:16 portrait layout (1080x1920) optimized for TikTok / Reels / Shorts:
# Vertically stacked windows with generous bottom safe zone for HUD + TikTok UI.
PORTRAIT_LAYOUT = {
    "w": 1080,
    "h": 1920,
    "scale": 1.45,
    "bar": (32, 34, 1016, 52),
    "anchor": (40, 114, 1000, 684),
    "target": (40, 826, 1000, 720),
    "special": (60, 380, 960, 1060),
    "notif": (110, 270, 860, 188),
    "rounding": 24,
    "special_rounding": 28,
    "notif_rounding": 22,
}

ANCHOR_BOX = LANDSCAPE_LAYOUT["anchor"]
TARGET_BOX = LANDSCAPE_LAYOUT["target"]
SPECIAL_BOX = LANDSCAPE_LAYOUT["special"]
NOTIF_BOX = LANDSCAPE_LAYOUT["notif"]
BAR_BOX = LANDSCAPE_LAYOUT["bar"]
ROUNDING = LANDSCAPE_LAYOUT["rounding"]
SPECIAL_ROUNDING = LANDSCAPE_LAYOUT["special_rounding"]
NOTIF_ROUNDING = LANDSCAPE_LAYOUT["notif_rounding"]


def detect_wallpaper(explicit: str | None) -> Path | None:
    if explicit:
        p = Path(explicit).expanduser()
        if p.is_file():
            return p
    try:
        out = subprocess.check_output(["awww", "query"], text=True, stderr=subprocess.DEVNULL)
        for line in out.splitlines():
            if "image:" in line:
                cand = Path(line.split("image:", 1)[1].strip())
                if cand.is_file():
                    return cand
    except Exception:
        pass

    wp_dir = Path.home() / "Pictures" / "wallpapers"
    preferred = wp_dir / "neon-city-futuristic-city-cyber-city-cyberpunk-cityscape-5k-5120x2160-8801.jpg"
    if preferred.is_file():
        return preferred
    if wp_dir.is_dir():
        for ext in ("*.jpg", "*.png", "*.webp"):
            matches = sorted(wp_dir.glob(ext))
            if matches:
                return matches[0]
    return None


def make_synthetic_wallpaper() -> Image.Image:
    """Clean neon-cyberpunk gradient skyline fallback for headless CI."""
    img = Image.new("RGBA", (W, H), (8, 10, 22, 255))
    draw = ImageDraw.Draw(img)
    for y in range(H):
        t = y / H
        r = int(10 + 38 * (1 - abs(t - 0.55) * 1.4) + 18 * t)
        g = int(12 + 18 * (1 - t) + 28 * (t ** 2))
        b = int(28 + 68 * (1 - abs(t - 0.5) * 1.2))
        draw.line([(0, y), (W, y)], fill=(max(0, min(255, r)), max(0, min(255, g)), max(0, min(255, b)), 255))

    # Glowing neon horizon glow
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((140, 220, 1140, 620), fill=(167, 139, 250, 95))
    gd.ellipse((320, 320, 1220, 740), fill=(56, 189, 248, 85))
    glow = glow.filter(ImageFilter.GaussianBlur(70))
    img = Image.alpha_composite(img, glow)

    # Stylized distant skyline silhouettes
    sky = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sky)
    towers = [
        (30, 360, 120), (140, 290, 95), (245, 340, 110), (370, 250, 130),
        (515, 310, 95), (620, 220, 140), (775, 295, 115), (905, 240, 125),
        (1045, 315, 105), (1165, 275, 95),
    ]
    for tx, ty, tw in towers:
        sd.rectangle((tx, ty, tx + tw, H), fill=(10, 13, 28, 235))
        for wy in range(ty + 18, H - 24, 22):
            for wx in range(tx + 12, tx + tw - 16, 20):
                if (wx * 7 + wy * 13) % 5 != 0:
                    col = (56, 189, 248, 130) if (wx + wy) % 3 == 0 else (167, 139, 250, 120)
                    sd.rectangle((wx, wy, wx + 8, wy + 10), fill=col)
    img = Image.alpha_composite(img, sky)
    return img


def load_wallpaper(path: Path | None) -> Image.Image:
    if path and path.is_file():
        src = Image.open(path).convert("RGBA")
        # Cover-crop to 1280x720
        sr = src.width / src.height
        dr = W / H
        if sr > dr:
            new_h = H
            new_w = int(round(H * sr))
        else:
            new_w = W
            new_h = int(round(W / sr))
        src = src.resize((new_w, new_h), Image.Resampling.LANCZOS)
        left = (new_w - W) // 2
        top = (new_h - H) // 2
        return src.crop((left, top, left + W, top + H))
    return make_synthetic_wallpaper()


def load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = [
        "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Bold.ttf" if bold else "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Regular.ttf",
        "/usr/share/fonts/TTF/JetBrainsMono-Bold.ttf" if bold else "/usr/share/fonts/TTF/JetBrainsMono-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf" if bold else "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
        "/usr/share/fonts/noto/NotoSansMono-Bold.ttf" if bold else "/usr/share/fonts/noto/NotoSansMono-Regular.ttf",
        "/usr/share/fonts/Adwaita/AdwaitaMono-Bold.ttf" if bold else "/usr/share/fonts/Adwaita/AdwaitaMono-Regular.ttf",
    ]
    for c in candidates:
        if os.path.isfile(c):
            return ImageFont.truetype(c, size)
    return ImageFont.load_default()


def draw_top_bar(canvas: Image.Image, active_ws: int) -> Image.Image:
    """Subtle Quickshell/Waybar glassmorphic top status bar."""
    bar = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(bar)
    bx, by, bw, bh = BAR_BOX
    rad = int(round(12 * SCALE))
    d.rounded_rectangle((bx, by, bx + bw, by + bh), radius=rad, fill=(10, 12, 24, 195), outline=(167, 139, 250, 105), width=max(1, int(round(SCALE))))

    f_sm = load_font(int(round(12 * SCALE)), bold=True)
    f_reg = load_font(int(round(12 * SCALE)), bold=False)

    pill_h = int(round(20 * SCALE))
    pill_y = by + (bh - pill_h) // 2
    pill_w = int(round(24 * SCALE))
    pill_gap = int(round(8 * SCALE))
    text_y = pill_y + int(round(3 * SCALE))

    # Workspace pills
    for ws in range(1, 6):
        px = bx + int(round(16 * SCALE)) + (ws - 1) * (pill_w + pill_gap)
        if ws == active_ws:
            d.rounded_rectangle((px, pill_y, px + pill_w, pill_y + pill_h), radius=int(round(7 * SCALE)), fill=(167, 139, 250, 230))
            d.text((px + int(round(8 * SCALE)), text_y), str(ws), font=f_sm, fill=(10, 12, 22, 255))
        else:
            d.rounded_rectangle((px, pill_y, px + pill_w, pill_y + pill_h), radius=int(round(7 * SCALE)), fill=(28, 32, 54, 165))
            d.text((px + int(round(8 * SCALE)), text_y), str(ws), font=f_reg, fill=(175, 188, 215, 225))

    # Center clock
    clk = "HYPR · 120Hz" if W < H else "TUE 09:00 · HYPR"
    clk_w = int(draw_text_width(d, clk, f_sm))
    d.text((W // 2 - clk_w // 2, text_y), clk, font=f_sm, fill=(234, 242, 250, 242))

    # Right telemetry pills
    r_pad = int(round(14 * SCALE))
    p2_txt = "SHADERS ON"
    p2_w = int(draw_text_width(d, p2_txt, f_sm)) + int(round(22 * SCALE))
    p2_x = bx + bw - r_pad - p2_w
    d.rounded_rectangle((p2_x, pill_y, p2_x + p2_w, pill_y + pill_h), radius=int(round(7 * SCALE)), fill=(32, 24, 54, 195), outline=(167, 139, 250, 135), width=1)
    d.text((p2_x + int(round(11 * SCALE)), text_y), p2_txt, font=f_sm, fill=(196, 181, 253, 255))

    if W >= H:
        p1_txt = "GPU 120Hz"
        p1_w = int(draw_text_width(d, p1_txt, f_sm)) + int(round(22 * SCALE))
        p1_x = p2_x - int(round(10 * SCALE)) - p1_w
        d.rounded_rectangle((p1_x, pill_y, p1_x + p1_w, pill_y + pill_h), radius=int(round(7 * SCALE)), fill=(22, 32, 52, 195), outline=(56, 189, 248, 135), width=1)
        d.text((p1_x + int(round(11 * SCALE)), text_y), p1_txt, font=f_sm, fill=(56, 189, 248, 255))

    return Image.alpha_composite(canvas, bar)


def draw_text_width(draw: ImageDraw.ImageDraw, text: str, font: ImageFont.ImageFont) -> float:
    return draw.textlength(text, font=font)


def make_gradient_border(w: int, h: int, radius: int, thickness: int, active: bool) -> Image.Image:
    """Crates a diagonal violet->cyan rounded border image."""
    grad = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    if active:
        c1, c2 = (167, 139, 250, 245), (56, 189, 248, 245)
    else:
        c1, c2 = (74, 82, 118, 170), (54, 62, 92, 160)

    # Build fast 1D diagonal gradient via small image + bilinear resize
    small = Image.new("RGBA", (64, 64))
    sp = small.load()
    for y in range(64):
        for x in range(64):
            t = (x + y) / 126.0
            sp[x, y] = tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(4))
    grad = small.resize((w, h), Image.Resampling.BILINEAR)

    mask = Image.new("L", (w, h), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle((0, 0, w - 1, h - 1), radius=radius, fill=255)
    md.rounded_rectangle((thickness, thickness, w - 1 - thickness, h - 1 - thickness), radius=max(1, radius - thickness), fill=0)

    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.paste(grad, (0, 0), mask)
    return out


def render_glass_window(
    backdrop: Image.Image,
    box: tuple[int, int, int, int],
    rounding: int,
    active: bool,
    kind: str,
    isolated_canvas: bool = False,
) -> Image.Image:
    """Render a realistic blurred glassmorphic window either onto a full transparent 1280x720 layer or directly."""
    x, y, w, h = box
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))

    # Subtle drop shadow
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shadow)
    sd.rounded_rectangle((x, y + 6, x + w, y + h + 6), radius=rounding, fill=(2, 4, 12, 145))
    shadow = shadow.filter(ImageFilter.GaussianBlur(14))
    if not isolated_canvas:
        layer = Image.alpha_composite(layer, shadow)

    # Frosted glass interior sampled & blurred from the wallpaper backdrop
    crop = backdrop.crop((x, y, x + w, y + h)).filter(ImageFilter.GaussianBlur(14))
    tint = Image.new("RGBA", (w, h), (11, 14, 26, 212 if active else 200))
    glass = Image.alpha_composite(crop, tint)

    # Window UI contents (scaled cleanly for both 1280x720 desktop & 1080x1920 mobile portrait!)
    S = SCALE
    def sc(v: float) -> int:
        return int(round(v * S))

    draw = ImageDraw.Draw(glass, "RGBA")
    f_title = load_font(sc(13), bold=True)
    f_code = load_font(sc(13), bold=False)
    f_bold = load_font(sc(13), bold=True)
    f_lg = load_font(sc(18), bold=True)

    hdr_h = sc(38)
    draw.rectangle((0, 0, w, hdr_h), fill=(18, 22, 40, 232))
    draw.line([(0, hdr_h), (w, hdr_h)], fill=(167, 139, 250, 75), width=max(1, sc(1)))
    # Traffic-light cyber dots
    for i, col in enumerate(((244, 114, 182, 240), (167, 139, 250, 240), (56, 189, 248, 240))):
        dx = sc(16 + i * 18)
        dy = sc(14)
        dr = sc(10)
        draw.ellipse((dx, dy, dx + dr, dy + dr), fill=col)

    if kind == "neovim":
        draw.text((sc(80), sc(11)), "NEOVIM  │  TransitionShaders.hpp  │  GLSL ES 3.00", font=f_title, fill=(196, 181, 253, 255))
        lines = [
            (" 1", "vec4 ", "renderChromaticPortal", "(vec2 uv, float p) {"),
            (" 2", "  float ", "dist", " = length((uv - 0.5) * vec2(aspect, 1.0));"),
            (" 3", "  float ", "radius", " = mix(-0.08, maxR, easeInOutCubic(p));"),
            (" 4", "  float ", "wave", " = exp(-pow((dist - radius) / 0.065, 2.0));"),
            (" 5", "  // ", "Refractive RGB split + violet-cyan shockwave", ""),
            (" 6", "  vec3 ", "glow", " = mix(u_accent, u_accent2, 0.5 + 0.5 * r.x);"),
            (" 7", "  return ", "vec4", "(mix(cOld, cNew, reveal) + glow * rim, 1.0);"),
            (" 8", "}", "", ""),
            (" 9", "", "", ""),
            ("10", "vec4 ", "renderEmberVaporize", "(vec2 px, vec4 box, float p) {"),
            ("11", "  float ", "n", " = fbm(winUV * vec2(7.5, 6.0) + u_time);"),
            ("12", "  float ", "thresh", " = mix(-0.14, 1.14, p);"),
            ("13", "  float ", "core", " = exp(-pow((grad - thresh) / 0.02, 2.0));"),
            ("14", "  vec3 ", "embers", " = u_accent * edge * 1.6 + sparks;"),
            ("15", "  return ", "vec4", "(src.rgb * keep + embers, outA);"),
            ("16", "}", "", ""),
            ("17", "", "", ""),
            ("18", "vec4 ", "renderHoloMaterialize", "(vec2 px, float p) {"),
            ("19", "  float ", "scanY", " = mix(-0.10, 1.12, easeOutCubic(p));"),
            ("20", "  vec3 ", "beam", " = mix(u_accent2, vec3(1.0), 0.65) * core;"),
            ("21", "  return ", "vec4", "(src.rgb * reveal + ghost + beam, outA);"),
            ("22", "}", "", ""),
        ]
        y0 = sc(54)
        foot_h = sc(34)
        line_step = sc(24)
        for ln, kw, ident, rest in lines:
            if y0 + line_step > h - foot_h - sc(8):
                break
            draw.text((sc(18), y0), ln, font=f_code, fill=(100, 112, 148, 220))
            draw.line([(sc(48), y0), (sc(48), y0 + sc(20))], fill=(55, 65, 98, 140), width=1)
            cx = sc(60)
            if kw == "  // ":
                draw.text((cx, y0), kw + ident, font=f_code, fill=(138, 152, 192, 220))
            else:
                draw.text((cx, y0), kw, font=f_bold, fill=(244, 114, 182, 255))
                cx += int(draw.textlength(kw, font=f_bold))
                draw.text((cx, y0), ident, font=f_bold, fill=(56, 189, 248, 255))
                cx += int(draw.textlength(ident, font=f_bold))
                draw.text((cx, y0), rest, font=f_code, fill=(226, 236, 250, 245))
            y0 += line_step
        draw.rectangle((0, h - foot_h, w, h), fill=(18, 22, 42, 242))
        draw.rounded_rectangle((sc(12), h - foot_h + sc(6), sc(92), h - sc(6)), radius=sc(5), fill=(74, 222, 128, 235))
        draw.text((sc(22), h - foot_h + sc(8)), "NORMAL", font=f_bold, fill=(10, 14, 24, 255))
        draw.text((sc(106), h - foot_h + sc(8)), "main*  │  0 errors  │  GLES 3.00  │  120 FPS", font=f_code, fill=(186, 200, 232, 235))

    elif kind == "telemetry":
        draw.text((sc(80), sc(11)), "GPU TELEMETRY  │  HYPRSHADERS-TRANSITIONS", font=f_title, fill=(56, 189, 248, 255))
        metrics = [
            ("GPU FRAME TIME", "0.42 ms", 0.78, (56, 189, 248, 255)),
            ("SHADER PIPELINE", "GLES 3.2", 0.90, (167, 139, 250, 255)),
            ("FBO POOL USAGE", "38.4 MB", 0.44, (244, 114, 182, 255)),
            ("IDLE GPU LOAD", "0.00 %", 0.08, (74, 222, 128, 255)),
        ]
        y0 = sc(56)
        step_m = min(sc(54), max(sc(42), (h - sc(310)) // 4)) if W < H else sc(56)
        for label, val, pct, col in metrics:
            draw.text((sc(24), y0), label, font=f_bold, fill=(200, 212, 238, 240))
            val_w = int(draw.textlength(val, font=f_bold))
            draw.text((w - sc(24) - val_w, y0), val, font=f_bold, fill=col)
            bar_y = y0 + sc(22)
            bar_h = sc(12)
            draw.rounded_rectangle((sc(24), bar_y, w - sc(24), bar_y + bar_h), radius=sc(6), fill=(26, 31, 54, 220))
            bar_w = max(sc(16), int((w - sc(48)) * pct))
            draw.rounded_rectangle((sc(24), bar_y, sc(24) + bar_w, bar_y + bar_h), radius=sc(6), fill=col)
            y0 += step_m

        # Action catalog card
        card_top = y0 + sc(6)
        draw.rounded_rectangle((sc(20), card_top, w - sc(20), h - sc(20)), radius=sc(12), fill=(16, 20, 38, 215), outline=(56, 189, 248, 85), width=max(1, sc(1)))
        draw.text((sc(36), card_top + sc(14)), "ACTIVE SHADER ACTIONS", font=f_title, fill=(196, 181, 253, 255))
        rows = [
            ("Launch", "holo-materialize · warp-bloom · ember-ignite", (56, 189, 248, 255)),
            ("Kill", "ember-vaporize · singularity · phase-shatter", (244, 114, 182, 255)),
            ("Focus", "pulse-halo · prism-sweep", (167, 139, 250, 255)),
            ("Fullscreen", "shockwave-expand · prism-flash", (56, 189, 248, 255)),
            ("Float/Tile", "levitate-ripple · phase-ring", (167, 139, 250, 255)),
            ("Move WS", "portal-eject", (251, 191, 36, 255)),
        ]
        avail_h = (h - sc(28)) - (card_top + sc(44))
        row_step = min(sc(38), max(sc(26), avail_h // len(rows)))
        ry = card_top + sc(44)
        for act, vals, col in rows:
            if ry + sc(18) > h - sc(24):
                break
            draw.ellipse((sc(36), ry + sc(4), sc(44), ry + sc(12)), fill=col)
            draw.text((sc(54), ry), f"{act:<11}", font=f_bold, fill=(234, 242, 250, 255))
            draw.text((sc(156), ry), vals, font=f_code, fill=(170, 185, 220, 235))
            ry += row_step

    elif kind == "browser":
        draw.text((sc(80), sc(11)), "HELIUM  │  hyprshaders.dev/showcase", font=f_title, fill=(56, 189, 248, 255))
        hero_b = sc(242)
        draw.rounded_rectangle((sc(24), sc(56), w - sc(24), hero_b), radius=sc(14), fill=(24, 22, 54, 232), outline=(167, 139, 250, 145), width=max(2, sc(2)))
        draw.text((sc(48), sc(78)), "HYPRSHADERS", font=load_font(sc(28), bold=True), fill=(196, 181, 253, 255))
        draw.text((sc(48), sc(118)), "GPU-Accelerated Compositor Effects for Hyprland", font=f_title, fill=(56, 189, 248, 255))
        draw.text((sc(48), sc(150)), "Single-source GLSL ES 3.00 shaders running natively", font=f_code, fill=(210, 220, 245, 235))
        draw.text((sc(48), sc(172)), "in Hyprland AND live in the WebGL2 docs studio.", font=f_code, fill=(210, 220, 245, 235))
        draw.rounded_rectangle((sc(48), sc(198), sc(196), sc(226)), radius=sc(8), fill=(167, 139, 250, 240))
        draw.text((sc(66), sc(204)), "Explore Effects", font=f_bold, fill=(10, 12, 24, 255))

        cards = [
            ("Chromatic Portal", "Refractive RGB shockwave", (56, 189, 248, 255)),
            ("Ember Dissolve", "Organic FBM plasma burn", (167, 139, 250, 255)),
            ("Holo Materialize", "Laser scanline phase-in", (244, 114, 182, 255)),
            ("Flame Wrap", "Alpha-masked toast glow", (74, 222, 128, 255)),
        ]
        gap = sc(16)
        cw = (w - sc(48) - gap) // 2
        ch = min(sc(138), (h - hero_b - sc(48) - gap) // 2)
        for idx, (ctitle, cdesc, col) in enumerate(cards):
            cx = sc(24) + (idx % 2) * (cw + gap)
            cy = hero_b + sc(20) + (idx // 2) * (ch + gap)
            draw.rounded_rectangle((cx, cy, cx + cw, cy + ch), radius=sc(12), fill=(18, 22, 42, 225), outline=(col[0], col[1], col[2], 125), width=max(1, sc(1)))
            draw.rounded_rectangle((cx + sc(16), cy + sc(16), cx + sc(56), cy + sc(24)), radius=sc(4), fill=col)
            draw.text((cx + sc(16), cy + sc(38)), ctitle, font=f_lg, fill=(238, 244, 255, 255))
            draw.text((cx + sc(16), cy + sc(70)), cdesc, font=f_code, fill=(165, 180, 215, 230))

    elif kind == "shell":
        draw.text((sc(80), sc(11)), "HYPERSHELL  │  ~/gh/jesseconis/hyprshaders", font=f_title, fill=(244, 114, 182, 255))
        lines = [
            ("❯ ", "./scripts/build-showcase.sh", (56, 189, 248, 255)),
            ("  ", "[100%] Built target hyprshaders-transitions.so", (74, 222, 128, 255)),
            ("  ", "[100%] Built target render_showcase (EGL/GLES3)", (74, 222, 128, 255)),
            ("  ", "All 20 EffectRegistry checks passed.", (74, 222, 128, 255)),
            ("", "", (200, 200, 200, 255)),
            ("❯ ", "render_showcase --fps 60 --out docs/showcase", (167, 139, 250, 255)),
            ("  ", "[1/20]  workspace/chromatic-portal    OK", (220, 232, 250, 240)),
            ("  ", "[2/20]  special/ember-dissolve        OK", (220, 232, 250, 240)),
            ("  ", "[3/20]  window-open/holo-materialize  OK", (220, 232, 250, 240)),
            ("  ", "[4/20]  window-close/ember-vaporize   OK", (220, 232, 250, 240)),
            ("  ", "[5/20]  window-focus/pulse-halo       OK", (220, 232, 250, 240)),
            ("  ", "[6/20]  window-fullscreen/shockwave   OK", (220, 232, 250, 240)),
            ("  ", "[7/20]  window-float/levitate-ripple  OK", (220, 232, 250, 240)),
            ("  ", "[8/20]  window-move-ws/portal-eject   OK", (220, 232, 250, 240)),
            ("", "", (200, 200, 200, 255)),
            ("❯ ", "docs/showcase/index.html ready!", (56, 189, 248, 255)),
        ]
        y0 = sc(56)
        step_s = sc(29)
        for pfx, text, col in lines:
            if y0 + step_s > h - sc(16):
                break
            draw.text((sc(22), y0), pfx, font=f_bold, fill=(167, 139, 250, 255))
            draw.text((sc(46), y0), text, font=f_code, fill=col)
            y0 += step_s

    elif kind == "special":
        draw.text((sc(80), sc(11)), "SPECIAL SCRATCHPAD (SUPER + U)", font=f_title, fill=(196, 181, 253, 255))
        draw.text((sc(28), sc(62)), "QUICK SCRATCHPAD", font=load_font(sc(22), bold=True), fill=(238, 244, 255, 255))
        draw.text((sc(28), sc(94)), "Press SUPER + U to materialize or dissolve this overlay.", font=f_code, fill=(172, 188, 224, 240))
        items = [
            ("[✓]", "Chromatic Portal workspace transition", (56, 189, 248, 255)),
            ("[✓]", "Ember Dissolve special workspace burn-in/out", (167, 139, 250, 255)),
            ("[✓]", "13 window launch / kill / focus / FS / float shaders", (74, 222, 128, 255)),
            ("[✓]", "Single-source GLSL ES 3.00 -> Plugin + WebGL2", (251, 191, 36, 255)),
        ]
        y0 = sc(148)
        for tag, txt, col in items:
            if y0 + sc(54) > h - sc(24):
                break
            draw.rounded_rectangle((sc(28), y0, w - sc(28), y0 + sc(54)), radius=sc(10), fill=(20, 25, 48, 225), outline=(col[0], col[1], col[2], 115), width=max(1, sc(1)))
            draw.text((sc(44), y0 + sc(17)), tag, font=f_bold, fill=col)
            draw.text((sc(88), y0 + sc(17)), txt, font=f_code, fill=(234, 242, 250, 250))
            y0 += sc(70)

    elif kind == "notification":
        # Solid opaque dark glass card (alpha=255) so underlying window text never bleeds through
        draw.rectangle((0, 0, w, h), fill=(13, 16, 30, 255))
        ib = sc(18)
        isz = h - ib * 2
        # Pre-blended violet tint over (13, 16, 30) with full alpha=255
        draw.rounded_rectangle((ib, ib, ib + isz, ib + isz), radius=sc(14), fill=(42, 39, 72, 255), outline=(167, 139, 250, 255), width=max(2, sc(2)))
        cx, cy = ib + isz // 2, ib + isz // 2
        r_out, r_in = int(isz * 0.30), int(isz * 0.09)
        star = [
            (cx, cy - r_out), (cx + r_in, cy - r_in), (cx + r_out, cy), (cx + r_in, cy + r_in),
            (cx, cy + r_out), (cx - r_in, cy + r_in), (cx - r_out, cy), (cx - r_in, cy - r_in),
        ]
        draw.polygon(star, fill=(196, 181, 253, 255))
        tx = ib + isz + sc(18)
        draw.text((tx, sc(20)), "HyprShaders Ready", font=load_font(sc(16), bold=True), fill=(238, 244, 255, 255))
        draw.text((tx, sc(48)), "Flame Wrap active on notifications", font=load_font(sc(13), bold=False), fill=(182, 198, 232, 255))
        draw.text((tx, sc(74)), "just now · quickshell", font=load_font(sc(11), bold=False), fill=(128, 148, 190, 255))

    # Clip glass interior to rounded rect mask
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), radius=rounding, fill=255)
    clipped = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    clipped.paste(glass, (0, 0), mask)

    # Crisp gradient border
    border = make_gradient_border(w, h, rounding, max(2, sc(3 if active else 2)), active)
    clipped = Image.alpha_composite(clipped, border)

    layer.paste(clipped, (x, y), clipped)
    return layer


def main() -> int:
    global W, H, SCALE, ANCHOR_BOX, TARGET_BOX, SPECIAL_BOX, NOTIF_BOX, BAR_BOX, ROUNDING, SPECIAL_ROUNDING, NOTIF_ROUNDING

    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="docs/showcase/fixtures", help="Output fixtures directory")
    ap.add_argument("--wallpaper", default=None, help="Optional explicit wallpaper image path")
    ap.add_argument("--portrait", action="store_true", help="Generate native 1080x1920 9:16 portrait fixtures")
    args = ap.parse_args()

    cfg = PORTRAIT_LAYOUT if args.portrait else LANDSCAPE_LAYOUT
    W, H, SCALE = cfg["w"], cfg["h"], cfg["scale"]
    BAR_BOX = cfg["bar"]
    ANCHOR_BOX = cfg["anchor"]
    TARGET_BOX = cfg["target"]
    SPECIAL_BOX = cfg["special"]
    NOTIF_BOX = cfg["notif"]
    ROUNDING = cfg["rounding"]
    SPECIAL_ROUNDING = cfg["special_rounding"]
    NOTIF_ROUNDING = cfg["notif_rounding"]

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    wp_path = detect_wallpaper(args.wallpaper)
    mode_lbl = f"portrait {W}x{H}" if args.portrait else f"landscape {W}x{H}"
    print(f"[fixtures] Mode: {mode_lbl} | Wallpaper: {wp_path if wp_path else '<synthetic cyberpunk skyline>'}")
    wp_raw = load_wallpaper(wp_path)

    # 1. wallpaper.png (with subtle top bar)
    wallpaper = draw_top_bar(wp_raw, active_ws=1)
    wallpaper.save(out_dir / "wallpaper.png")

    # 2. desktop_base.png (wallpaper + anchor Neovim window)
    win_anchor = render_glass_window(wallpaper, ANCHOR_BOX, ROUNDING, active=False, kind="neovim", isolated_canvas=False)
    desktop_base = Image.alpha_composite(wallpaper, win_anchor)
    desktop_base.save(out_dir / "desktop_base.png")

    # 3. window_target.png (isolated transparent RGBA layer of hero Telemetry window)
    win_target_iso = render_glass_window(wallpaper, TARGET_BOX, ROUNDING, active=True, kind="telemetry", isolated_canvas=True)
    win_target_iso.save(out_dir / "window_target.png")

    # 4. workspace_a.png (Workspace 1: Neovim + Telemetry)
    win_target_shadow = render_glass_window(wallpaper, TARGET_BOX, ROUNDING, active=True, kind="telemetry", isolated_canvas=False)
    ws_a = Image.alpha_composite(desktop_base, win_target_shadow)
    ws_a.save(out_dir / "workspace_a.png")

    # 5. workspace_b.png (Workspace 2: Helium Browser + HyperShell)
    wp2 = draw_top_bar(wp_raw, active_ws=2)
    win_b1 = render_glass_window(wp2, ANCHOR_BOX, ROUNDING, active=True, kind="browser", isolated_canvas=False)
    win_b2 = render_glass_window(wp2, TARGET_BOX, ROUNDING, active=False, kind="shell", isolated_canvas=False)
    ws_b = Image.alpha_composite(Image.alpha_composite(wp2, win_b1), win_b2)
    ws_b.save(out_dir / "workspace_b.png")

    # 6. special_ws.png (isolated transparent RGBA scratchpad)
    special = render_glass_window(ws_a, SPECIAL_BOX, SPECIAL_ROUNDING, active=True, kind="special", isolated_canvas=True)
    special.save(out_dir / "special_ws.png")

    # 7. notification.png (isolated transparent RGBA Quickshell notification toast)
    notif = render_glass_window(ws_a, NOTIF_BOX, NOTIF_ROUNDING, active=True, kind="notification", isolated_canvas=True)
    notif.save(out_dir / "notification.png")

    print(f"[fixtures] Generated 7 {mode_lbl} fixtures in {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
