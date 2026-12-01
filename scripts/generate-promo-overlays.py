#!/usr/bin/env python3
"""
Generate manifest-driven glassmorphic HUD badge overlays + Intro & Outro cards
for the HyprShaders Transitions promo video (supports native 1080x1920 portrait
for TikTok / Reels / Shorts as well as 1280x720 landscape).

Reads `docs/showcase/manifest.json` dynamically so newly added effects in
EffectRegistry.hpp automatically receive properly numbered HUD overlays
(e.g. 01/20 .. 20/20) with zero manual edits.
"""

import argparse
import json
import os
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont


def load_font(size: int, bold: bool = False, mono: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    if mono:
        candidates = [
            "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Bold.ttf" if bold else "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Regular.ttf",
            "/usr/share/fonts/TTF/JetBrainsMono-Bold.ttf" if bold else "/usr/share/fonts/TTF/JetBrainsMono-Regular.ttf",
            "/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf" if bold else "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
        ]
    else:
        candidates = [
            "/usr/share/fonts/TTF/Inter-Bold.ttf" if bold else "/usr/share/fonts/TTF/Inter-Regular.ttf",
            "/usr/share/fonts/noto/NotoSans-Bold.ttf" if bold else "/usr/share/fonts/noto/NotoSans-Regular.ttf",
            "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf" if bold else "/usr/share/fonts/TTF/DejaVuSans.ttf",
            "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Bold.ttf" if bold else "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Regular.ttf",
        ]
    for c in candidates:
        if os.path.isfile(c):
            return ImageFont.truetype(c, size)
    return ImageFont.load_default()


def make_gradient_rect(w: int, h: int, c1: tuple[int, int, int, int], c2: tuple[int, int, int, int]) -> Image.Image:
    small = Image.new("RGBA", (64, 16))
    sp = small.load()
    for y in range(16):
        for x in range(64):
            t = (x * 0.8 + y * 0.2) / (63 * 0.8 + 15 * 0.2)
            sp[x, y] = tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(4))
    return small.resize((w, h), Image.Resampling.BILINEAR)


def draw_gradient_border(canvas: Image.Image, box: tuple[int, int, int, int], radius: int, thickness: int) -> Image.Image:
    x, y, w, h = box
    grad = make_gradient_rect(w, h, (167, 139, 250, 245), (56, 189, 248, 245))
    mask = Image.new("L", (w, h), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle((0, 0, w - 1, h - 1), radius=radius, fill=255)
    md.rounded_rectangle((thickness, thickness, w - 1 - thickness, h - 1 - thickness), radius=max(1, radius - thickness), fill=0)
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    layer.paste(grad, (x, y), mask)
    return Image.alpha_composite(canvas, layer)


def render_hud(w: int, h: int, effect: dict, index: int, total: int, portrait: bool) -> Image.Image:
    """Crisp frosted-glass bottom-right HUD badge: Category · Effect Name · (i/N)."""
    canvas = Image.new("RGBA", (w, h), (0, 0, 0, 0))

    if portrait:
        # Positioned in bottom-right with generous TikTok/Reels safe margins
        card_w = 660
        card_h = 164
        margin_r = 40
        margin_b = 160
        rad = 22
        pad_x = 28
        f_cat = load_font(20, bold=True, mono=True)
        f_cnt = load_font(20, bold=True, mono=True)
        f_name = load_font(38, bold=True, mono=False)
        f_sub = load_font(19, bold=False, mono=True)
        border_w = 3
    else:
        card_w = 480
        card_h = 114
        margin_r = 26
        margin_b = 26
        rad = 16
        pad_x = 20
        f_cat = load_font(14, bold=True, mono=True)
        f_cnt = load_font(14, bold=True, mono=True)
        f_name = load_font(26, bold=True, mono=False)
        f_sub = load_font(13, bold=False, mono=True)
        border_w = 2

    x = w - margin_r - card_w
    y = h - margin_b - card_h

    # Ambient neon shadow halo behind the HUD pill
    glow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.rounded_rectangle((x - 4, y - 4, x + card_w + 4, y + card_h + 6), radius=rad + 4, fill=(8, 10, 24, 195))
    glow = glow.filter(ImageFilter.GaussianBlur(14 if portrait else 9))
    canvas = Image.alpha_composite(canvas, glow)

    # Dark glass pill body
    body = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    bd = ImageDraw.Draw(body)
    bd.rounded_rectangle((x, y, x + card_w, y + card_h), radius=rad, fill=(9, 12, 24, 228))

    # Left vertical neon accent bar inside pill
    accent_bar_h = card_h - (36 if portrait else 26)
    accent_bar_y = y + (18 if portrait else 13)
    accent_bar_w = 6 if portrait else 4
    bar_grad = make_gradient_rect(accent_bar_w, accent_bar_h, (167, 139, 250, 255), (56, 189, 248, 255))
    body.paste(bar_grad, (x + (16 if portrait else 12), accent_bar_y), bar_grad)
    canvas = Image.alpha_composite(canvas, body)

    # Gradient border
    canvas = draw_gradient_border(canvas, (x, y, card_w, card_h), rad, border_w)

    # Crisp text content (use RGBA mode so translucent badge fills alpha-blend instead of overwriting alpha)
    d = ImageDraw.Draw(canvas, "RGBA")
    tx = x + pad_x + (10 if portrait else 6)

    # Row 1: Category (left) + Counter pill "01 / 20" (right)
    cat_txt = effect["categoryLabel"].upper()
    cnt_txt = f"{index:02d} / {total:02d}"
    cnt_w = int(d.textlength(cnt_txt, font=f_cnt))
    pill_px = 14 if portrait else 10
    pill_py = 6 if portrait else 4
    pill_w = cnt_w + pill_px * 2
    pill_h = (32 if portrait else 24)
    pill_x = x + card_w - pad_x - pill_w
    pill_y = y + (18 if portrait else 12)

    d.rounded_rectangle((pill_x, pill_y, pill_x + pill_w, pill_y + pill_h), radius=pill_h // 2, fill=(167, 139, 250, 48), outline=(167, 139, 250, 210), width=max(1, border_w - 1))
    d.text((pill_x + pill_px, pill_y + pill_py - 1), cnt_txt, font=f_cnt, fill=(216, 202, 255, 255))

    d.text((tx, pill_y + pill_py - 1), cat_txt, font=f_cat, fill=(56, 189, 248, 255))

    # Row 2: Bold Effect Name
    name_y = y + (56 if portrait else 40)
    d.text((tx, name_y), effect["label"], font=f_name, fill=(242, 247, 255, 255))

    # Row 3: Config slug & keybind hint
    sub_y = y + (112 if portrait else 78)
    sub_txt = f'{effect["configKey"]} = "{effect["id"]}"'
    d.text((tx, sub_y), sub_txt, font=f_sub, fill=(154, 172, 210, 235))

    return canvas


def render_title_card(wallpaper: Image.Image, w: int, h: int, total: int, categories: list[str], portrait: bool, is_outro: bool) -> Image.Image:
    """Broadcast-grade dark glassmorphic Intro / Outro card composited over the real wallpaper."""
    base = wallpaper.filter(ImageFilter.GaussianBlur(18 if portrait else 12))
    scrim = Image.new("RGBA", (w, h), (6, 8, 18, 178))
    canvas = Image.alpha_composite(base, scrim)

    # Radial violet-cyan ambient glow behind center card
    glow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    if portrait:
        gd.ellipse((120, 560, 960, 1260), fill=(167, 139, 250, 72))
        gd.ellipse((180, 740, 980, 1380), fill=(56, 189, 248, 56))
    else:
        gd.ellipse((240, 120, 1040, 600), fill=(167, 139, 250, 70))
    glow = glow.filter(ImageFilter.GaussianBlur(75))
    canvas = Image.alpha_composite(canvas, glow)

    # Center frosted card
    cw = int(w * (0.86 if portrait else 0.76))
    ch = int(h * (0.45 if portrait else 0.60))
    cx = (w - cw) // 2
    cy = (h - ch) // 2
    rad = 32 if portrait else 22

    panel = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    pd = ImageDraw.Draw(panel)
    pd.rounded_rectangle((cx, cy, cx + cw, cy + ch), radius=rad, fill=(10, 13, 28, 228))
    canvas = Image.alpha_composite(canvas, panel)
    canvas = draw_gradient_border(canvas, (cx, cy, cw, ch), rad, 3 if portrait else 2)

    d = ImageDraw.Draw(canvas, "RGBA")
    f_eyebrow = load_font(24 if portrait else 16, bold=True, mono=True)
    f_hero = load_font(76 if portrait else 52, bold=True, mono=False)
    f_sub = load_font(30 if portrait else 20, bold=False, mono=False)
    f_chip = load_font(17 if portrait else 13, bold=True, mono=True)

    def draw_centered(y_pos: int, txt: str, font: ImageFont.ImageFont, fill: tuple[int, int, int, int]):
        tw = d.textlength(txt, font=font)
        d.text((w / 2 - tw / 2, y_pos), txt, font=font, fill=fill)

    if not is_outro:
        draw_centered(cy + int(ch * 0.11), "NATIVE HYPRLAND 0.57+ PLUGIN", f_eyebrow, (56, 189, 248, 255))
        draw_centered(cy + int(ch * 0.21), "HYPRSHADERS", f_hero, (244, 248, 255, 255))
        draw_centered(cy + int(ch * 0.37), f"{total} GPU-Accelerated GLSL Effects", f_sub, (196, 181, 253, 255))

        # Accent divider bar
        bar_w = int(cw * 0.36)
        bar_h = 5 if portrait else 4
        bar_y = cy + int(ch * 0.48)
        bar = make_gradient_rect(bar_w, bar_h, (167, 139, 250, 255), (56, 189, 248, 255))
        canvas.paste(bar, ((w - bar_w) // 2, bar_y), bar)

        # Dynamic width-aware wrapped category chips strictly inside card bounds
        gap_x = 12 if portrait else 10
        gap_y = 14 if portrait else 10
        px_pad = 16 if portrait else 12
        chip_h = 38 if portrait else 28
        max_row_w = cw - (84 if portrait else 64)

        rows: list[list[tuple[str, int]]] = []
        cur_row: list[tuple[str, int]] = []
        cur_w = 0
        for lbl in categories:
            w_i = int(d.textlength(lbl, font=f_chip)) + px_pad * 2
            needed = w_i if not cur_row else (cur_w + gap_x + w_i)
            if cur_row and needed > max_row_w:
                rows.append(cur_row)
                cur_row = [(lbl, w_i)]
                cur_w = w_i
            else:
                cur_row.append((lbl, w_i))
                cur_w = needed
        if cur_row:
            rows.append(cur_row)

        total_rows_h = len(rows) * chip_h + max(0, len(rows) - 1) * gap_y
        region_top = bar_y + bar_h + (26 if portrait else 18)
        region_bot = cy + ch - (36 if portrait else 24)
        start_y = region_top + max(0, (region_bot - region_top - total_rows_h) // 2)

        for row_idx, row_items in enumerate(rows):
            row_w = sum(wi for _, wi in row_items) + gap_x * (len(row_items) - 1)
            cur_x = (w - row_w) // 2
            cur_y = start_y + row_idx * (chip_h + gap_y)
            for txt, cw_i in row_items:
                d.rounded_rectangle(
                    (cur_x, cur_y, cur_x + cw_i, cur_y + chip_h),
                    radius=chip_h // 2,
                    fill=(24, 30, 58, 232),
                    outline=(167, 139, 250, 155),
                    width=2 if portrait else 1,
                )
                d.text((cur_x + px_pad, cur_y + (8 if portrait else 6)), txt, font=f_chip, fill=(224, 236, 255, 248))
                cur_x += cw_i + gap_x
    else:
        draw_centered(cy + int(ch * 0.16), "OPEN SOURCE · GLSL ES 3.00", f_eyebrow, (56, 189, 248, 255))
        draw_centered(cy + int(ch * 0.29), "HYPRSHADERS", f_hero, (244, 248, 255, 255))
        draw_centered(cy + int(ch * 0.48), f"All {total} Effects · Live WebGL2 Playground", f_sub, (196, 181, 253, 255))
        bar_w = int(cw * 0.36)
        bar_h = 5 if portrait else 4
        bar = make_gradient_rect(bar_w, bar_h, (167, 139, 250, 255), (56, 189, 248, 255))
        canvas.paste(bar, ((w - bar_w) // 2, cy + int(ch * 0.61)), bar)
        draw_centered(cy + int(ch * 0.70), "github.com/jesseconis/hyprshaders", f_eyebrow, (226, 236, 252, 245))

    return canvas


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--manifest", default="docs/showcase/manifest.json")
    ap.add_argument("--fixtures", required=True, help="Fixtures dir containing wallpaper.png")
    ap.add_argument("--out", required=True, help="Output directory for HUD PNGs & intro/outro cards")
    ap.add_argument("--portrait", action="store_true")
    ap.add_argument("--tier", default="all", help="all | top-level | sub-level | overlay")
    ap.add_argument("--filter", default="all", help="all | category slug | effect id")
    args = ap.parse_args()

    manifest = json.loads(Path(args.manifest).read_text())
    effects = [
        e for e in manifest["effects"]
        if (args.tier == "all" or e["tier"] == args.tier)
        and (args.filter == "all" or e["category"] == args.filter or e["id"] == args.filter)
    ]

    if not effects:
        print("[promo-overlays] No matching effects for filter/tier!", file=sys.stderr)
        return 1

    w, h = (1080, 1920) if args.portrait else (1280, 720)
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    wp = Image.open(Path(args.fixtures) / "wallpaper.png").convert("RGBA").resize((w, h), Image.Resampling.LANCZOS)

    # Deduplicated ordered category labels for the intro chips
    cats: list[str] = []
    for e in effects:
        lbl = e["categoryLabel"]
        if lbl not in cats:
            cats.append(lbl)

    render_title_card(wp, w, h, len(effects), cats, args.portrait, is_outro=False).save(out_dir / "intro.png")
    render_title_card(wp, w, h, len(effects), cats, args.portrait, is_outro=True).save(out_dir / "outro.png")

    total = len(effects)
    for idx, eff in enumerate(effects, start=1):
        hud = render_hud(w, h, eff, idx, total, args.portrait)
        hud.save(out_dir / f"hud_{eff['id']}.png")

    print(f"[promo-overlays] Generated intro, outro, and {total} bottom-right HUD overlays ({w}x{h}) in {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
