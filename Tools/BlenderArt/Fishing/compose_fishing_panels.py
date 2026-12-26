# -*- coding: utf-8 -*-
"""Compose annotated catalogue panels from the clean Blender/Cycles renders.

Run with the system Python (Pillow is available):
    python compose_fishing_panels.py

The CLEAN renders in previews/clean/ are never modified. This script only adds graphic-design
titles, state cards and authored-palette chips on top of (or below) those actual renders.
Typography is rendered at 2x and Lanczos-downsampled for crisp edges.
"""
from __future__ import annotations

import sys
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import fishing_spec as spec

PREV = spec.PREVIEWS
CLEAN = PREV / "clean"
FONTS = Path("C:/Windows/Fonts")
MSYH_B = str(FONTS / "msyhbd.ttc")
MSYH = str(FONTS / "msyh.ttc")
SEG_SB = str(FONTS / "seguisb.ttf")
SEG_B = str(FONTS / "segoeuib.ttf")
CONSOLAS = str(FONTS / "consola.ttf")
S = 2

CREAM = (255, 244, 227, 255)
SOFT = (248, 226, 198, 255)
GOLD = (255, 212, 92, 255)
FOOTER_BG = "#FFF2DF"


def rgba(h, a=255):
    if isinstance(h, tuple):
        return h
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), a)


@lru_cache(maxsize=None)
def font(path, size):
    return ImageFont.truetype(path, size * S)


class Panel:
    def __init__(self, w, h, raw=None, footer=0, footer_bg=FOOTER_BG):
        self.w, self.h = w, h
        self.img = Image.new("RGB", (w, h), rgba(footer_bg)[:3])
        if raw is not None:
            im = Image.open(raw).convert("RGB")
            if im.size != (w, h - footer):
                raise ValueError(f"unexpected raw size {im.size}, wanted {(w, h - footer)}")
            self.img.paste(im, (0, 0))
        self.ov = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.ov)

    def rect(self, box, radius, fill, outline=None, width=1):
        x0, y0, x1, y1 = box
        self.d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=radius * S, fill=rgba(fill), outline=rgba(outline) if outline else None, width=width * S)

    def ellipse(self, cx, cy, rx, ry, fill, outline=None, width=1):
        self.d.ellipse([(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S], fill=rgba(fill), outline=rgba(outline) if outline else None, width=width * S)

    def line(self, x0, y0, x1, y1, fill, width=1):
        self.d.line([x0 * S, y0 * S, x1 * S, y1 * S], fill=rgba(fill), width=width * S)

    def text(self, x, baseline, text, path, size, fill, anchor="ls", shadow=None):
        f = font(path, size)
        if shadow:
            dx, dy, col = shadow
            self.d.text(((x + dx) * S, (baseline + dy) * S), text, font=f, fill=rgba(col), anchor=anchor)
        self.d.text((x * S, baseline * S), text, font=f, fill=rgba(fill), anchor=anchor)

    def tracked(self, x, baseline, text, path, size, fill, tracking=2.0, right=False, center=False, shadow=None):
        f = font(path, size)
        widths = [f.getlength(ch) / S for ch in text]
        total = sum(widths) + tracking * (len(text) - 1)
        if right:
            x -= total
        if center:
            x -= total / 2.0
        for ch, w in zip(text, widths):
            if shadow:
                dx, dy, col = shadow
                self.d.text(((x + dx) * S, (baseline + dy) * S), ch, font=f, fill=rgba(col), anchor="ls")
            self.d.text((x * S, baseline * S), ch, font=f, fill=rgba(fill), anchor="ls")
            x += w + tracking
        return total

    def finish(self, path):
        ov = self.ov.resize((self.w, self.h), Image.Resampling.LANCZOS)
        out = Image.alpha_composite(self.img.convert("RGBA"), ov).convert("RGB")
        out.save(path, "PNG", optimize=True)
        return out


# ---------------------------------------------------------------------------
# Reusable graphics
# ---------------------------------------------------------------------------
def draw_brand(p, text, x=90, baseline=74, size=24, fill=GOLD, right=False):
    p.tracked(x, baseline, text, SEG_SB, size, fill, tracking=3.0, right=right)


def draw_glossy_badge(p, cx, cy, outer, inner, r_outer=25, r_inner=15):
    p.ellipse(cx, cy, r_outer, r_outer, outer)
    p.ellipse(cx, cy, r_inner, r_inner, inner)
    # tiny catchlight echoes the fish eyes and the lacquered toy finish
    p.ellipse(cx + r_inner * 0.33, cy - r_inner * 0.36, r_inner * 0.26, r_inner * 0.26, (255, 252, 236, 235))


def draw_state_card(p, x, y, w, h, fill, outer, inner, title, sub, title_ink=(255, 248, 233), sub_ink=(255, 232, 190)):
    p.rect((x, y, x + w, y + h), h // 2, fill)
    cy = y + h / 2
    draw_glossy_badge(p, x + 56, cy, outer, inner)
    p.text(x + 100, y + 55, title, MSYH_B, 38, title_ink)
    p.text(x + 102, y + 84, sub, MSYH, 21, sub_ink)


def draw_palette_two_rows(p, start_x, step, cy, header_y, swatches, header="AUTHORED PALETTE  ·  sRGB"):
    """Swatches = [(name, #hex, outline_or_None)]: header, material name, chip, hex.

    Vertical rhythm for a 156 px footer: header baseline = footer_top+22,
    name baseline = cy-34, chip centre = footer_top+80, hex baseline = cy+47.
    (An earlier draft put the header on the same baseline as the names; rejected visually.)
    """
    p.tracked(start_x, header_y, header, SEG_SB, 16, "#927057", tracking=2.2)
    for i, (name, col, outline) in enumerate(swatches):
        cx = start_x + i * step + 23
        p.text(cx, cy - 34, name.upper(), SEG_SB, 15, "#84644D", anchor="ms")
        p.ellipse(cx, cy, 23, 23, col, outline=outline, width=2)
        p.ellipse(cx - 8, cy - 9, 5, 5, (255, 255, 255, 72))
        p.text(cx, cy + 47, col.upper(), CONSOLAS, 18, "#4D3425", anchor="ms")


# ---------------------------------------------------------------------------
# 1. Fish pair poster
# ---------------------------------------------------------------------------
def compose_fish_pair():
    W, Hraw, Hfoot = 1680, 1080, 152
    p = Panel(W, Hraw + Hfoot, raw=CLEAN / "fish_states_raw.png", footer=Hfoot, footer_bg="#FFF2DF")
    # deliberate cream footer boundary hairline
    p.line(86, Hraw + 1, W - 86, Hraw + 1, (231, 187, 128, 150), width=2)
    shadow = (0, 2, (42, 24, 12, 120))
    draw_brand(p, "AI TOWN   /   FISHING PACK   /   ORDINARY FISH", x=88, baseline=72, size=24)
    draw_brand(p, "FISHING SERIES  ·  01", x=W - 88, baseline=72, size=20, fill=(255, 232, 178, 215), right=True)
    p.text(84, 160, "普通鱼 · 两态一览", MSYH_B, 72, CREAM, shadow=shadow)
    p.text(90, 211, "同一拓扑、两套独立 PBR 材质    |    从青灰银蓝的未熟，到暖橙金色的成熟", MSYH, 29, SOFT, shadow=(0, 1, (42, 24, 12, 95)))
    y = Hraw + 29
    draw_state_card(p, 131, y, 640, 96, "#0E6576", "#A3E2E7", "#1A8096", "未熟待收", "UNRIPE   ·   青灰 / 银蓝   ·   3,364 tris", title_ink=(245, 253, 251), sub_ink=(180, 234, 237))
    draw_state_card(p, 911, y, 640, 96, "#C24A2D", "#FFD45C", "#E86824", "成熟可收", "RIPE   ·   暖橙 / 金色   ·   3,364 tris", title_ink=(255, 249, 236), sub_ink=(255, 226, 166))
    return p.finish(PREV / "fish_states.png")


# ---------------------------------------------------------------------------
# 2. Single-state posters (unripe / ripe)
# ---------------------------------------------------------------------------
def compose_single(state, out_name, cn_title, cn_sub, card_fill, outer, inner, title_ink, sub_ink, sub_card):
    W, Hraw, Hfoot = 1500, 1060, 156
    p = Panel(W, Hraw + Hfoot, raw=CLEAN / f"fish_{state.lower()}_raw.png", footer=Hfoot, footer_bg="#FFF2DF")
    p.line(72, Hraw + 1, W - 72, Hraw + 1, (231, 187, 128, 150), width=2)
    shadow = (0, 2, (38, 22, 12, 125))
    draw_brand(p, "AI TOWN   /   FISHING PACK   /   ORDINARY FISH", x=72, baseline=65, size=23)
    draw_brand(p, "STATE 01  ·  UNRIPE" if state == "Unripe" else "STATE 02  ·  RIPE", x=W - 72, baseline=65, size=20,
               fill=(255, 232, 178, 215) if state == "Unripe" else (255, 224, 160, 225), right=True)
    p.text(68, 145, cn_title, MSYH_B, 64, CREAM, shadow=shadow)
    p.text(74, 193, cn_sub, MSYH, 27, SOFT, shadow=(0, 1, (38, 22, 12, 100)))
    y = Hraw + 31
    draw_state_card(p, 72, y, 640, 94, card_fill, outer, inner, "未熟待收" if state == "Unripe" else "成熟可收", sub_card, title_ink=title_ink, sub_ink=sub_ink)
    if state == "Unripe":
        sw = [("BODY", "#43788C", None), ("FLANK", "#7FB8C8", None), ("BELLY", "#F5ECD5", "#D8C3A5"),
              ("FIN", "#276D84", None), ("EDGE", "#92DBE0", "#9BC1C7")]
    else:
        sw = [("BODY", "#E86824", None), ("FLANK", "#FFA736", "#E6B168"), ("BELLY", "#FFEFC4", "#DCC69A"),
              ("FIN", "#E44F36", None), ("EDGE", "#FFD45C", "#D9B45A")]
    draw_palette_two_rows(p, 818, 122, Hraw + 80, Hraw + 22, sw)
    return p.finish(PREV / out_name)


# ---------------------------------------------------------------------------
# 3. Wooden rod + bobber poster
# ---------------------------------------------------------------------------
def compose_rod():
    W, Hraw, Hfoot = 1760, 1088, 156
    p = Panel(W, Hraw + Hfoot, raw=CLEAN / "rod_bobber_raw.png", footer=Hfoot, footer_bg="#FFF2DF")
    p.line(92, Hraw + 1, W - 92, Hraw + 1, (231, 187, 128, 150), width=2)
    shadow = (0, 2, (45, 25, 12, 125))
    draw_brand(p, "AI TOWN   /   FISHING PACK   /   WOODEN TACKLE", x=92, baseline=68, size=23)
    draw_brand(p, "TACKLE SERIES  ·  02", x=W - 92, baseline=68, size=20, fill=(255, 232, 178, 215), right=True)
    p.text(88, 150, "蜂蜜胡桃 · 木质钓竿", MSYH_B, 68, CREAM, shadow=shadow)
    p.text(94, 199, "原创车削木握把  ·  镀金飞钓线轴  ·  弓形渐细竿身  ·  红白浮漂（独立网格）", MSYH, 28, SOFT, shadow=(0, 1, (45, 25, 12, 100)))
    y = Hraw + 31
    draw_state_card(p, 92, y, 660, 94, "#5A3524", "#F2BE55", "#58B9B3", "蜂蜜胡桃 · 钓具一组", "ORIGINAL WOODEN ROD  ·  FLY REEL + BOBBER", title_ink=(255, 246, 228), sub_ink=(255, 219, 168))
    sw = [("GRIP", "#C68B4A", "#A66F35"), ("SHAFT", "#9D5C2F", None), ("WALNUT", "#6E3F2C", None),
          ("CORAL", "#E25743", None), ("LINE", "#58B9B3", None), ("BRASS", "#F2BE55", "#D0A244"), ("BRONZE", "#B77A35", None)]
    draw_palette_two_rows(p, 948, 108, Hraw + 80, Hraw + 22, sw)
    return p.finish(PREV / "rod_bobber.png")


# ---------------------------------------------------------------------------
# 4. Waterline context view (title on raw render, no footer)
# ---------------------------------------------------------------------------
def compose_waterline():
    p = Panel(1680, 1080, raw=CLEAN / "fish_at_waterline_raw.png")
    shadow = (0, 2, (10, 26, 24, 150))
    draw_brand(p, "AI TOWN   /   FISHING PACK   /   WATERLINE VIEW", x=88, baseline=70, size=24, fill=(255, 222, 132, 255))
    draw_brand(p, "IN-CONTEXT  ·  03", x=1680 - 88, baseline=70, size=20, fill=(228, 246, 213, 230), right=True)
    p.text(84, 156, "水面展示 · 露出上半身也一眼可辨", MSYH_B, 62, (255, 247, 226, 255), shadow=shadow)
    p.text(90, 208, "鱼体网格完整、不透明；由不透明水面遮挡下半身，仅上半身即可读出两态配色与鳍形", MSYH, 28, (219, 243, 224, 255), shadow=(0, 1, (10, 26, 24, 120)))
    return p.finish(PREV / "fish_at_waterline.png")


def main():
    out = []
    out.append(("fish_states.png", compose_fish_pair()))
    out.append(("fish_unripe.png", compose_single("Unripe", "fish_unripe.png", "普通鱼 · 未熟待收", "青灰 / 银蓝的未熟态  ·  UNRIPE STATE",
                                                   "#0E6576", "#A3E2E7", "#1A8096", (245, 253, 251), (180, 234, 237), "COOL & SILVERY  ·  青灰银蓝  ·  3,364 tris")))
    out.append(("fish_ripe.png", compose_single("Ripe", "fish_ripe.png", "普通鱼 · 成熟可收", "暖橙 / 金色的成熟态  ·  RIPE STATE",
                                                 "#C24A2D", "#FFD45C", "#E86824", (255, 249, 236), (255, 226, 166), "WARM & GOLDEN  ·  暖橙金色  ·  3,364 tris")))
    out.append(("rod_bobber.png", compose_rod()))
    out.append(("fish_at_waterline.png", compose_waterline()))
    for name, img in out:
        print(f"[compose] {name}: {img.size[0]}x{img.size[1]} mode={img.mode}", flush=True)
    print("FISHING_COMPOSE_OK", flush=True)


if __name__ == "__main__":
    main()
