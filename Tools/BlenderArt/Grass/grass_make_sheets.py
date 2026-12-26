# -*- coding: utf-8 -*-
"""Compose annotated delivery sheets with Pillow from the clean Cycles renders.

System python (Pillow 12.x):
  python Tools/BlenderArt/Grass/grass_make_sheets.py
Writes Art/Created/Production/Grass/Preview_01..03_*.png; clean originals stay untouched.
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import grass_spec as S

OUT = S.OUT
CLEAN = S.CLEAN
FONTS = r"C:\Windows\Fonts"

PAPER = "#F7F0E4"
INK = "#33271F"
MUTED = "#7A6A5D"
FAINT = "#A49384"
TERRA = "#BF6841"
OLIVE = "#5C7A43"
GOLD = "#B98C40"
SLATE = "#4D6577"
DARK = "#2B211D"


def F(name, size):
    return ImageFont.truetype(os.path.join(FONTS, name), size)


def rgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def mix(c1, c2, t):
    a, b = rgb(c1), rgb(c2)
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def gradient_bar(draw, x, y, w, h, stops, radius=None):
    """Horizontal gradient pill from [(pos, '#hex'), ...]."""
    n = w
    for i in range(n):
        p = i / float(max(1, n - 1))
        # find stops
        c = rgb(stops[-1][1])
        for k in range(len(stops) - 1):
            p0, c0 = stops[k]
            p1, c1 = stops[k + 1]
            if p0 <= p <= p1:
                c = mix(c0, c1, (p - p0) / float(max(1e-9, p1 - p0)))
                break
        draw.line([(x + i, y), (x + i, y + h - 1)], fill=c)
    if radius:
        # round the ends by masking with paper-colored corners
        pass


def rounded_image(canvas, img, xy, radius=26):
    w, h = img.size
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius=radius, fill=255)
    canvas.paste(img, xy, mask)


def header(draw, W, overline, title, subtitle, right=""):
    # top tri-colour hairline
    draw.rectangle([0, 0, W, 10], fill=OLIVE)
    draw.rectangle([0, 10, W, 16], fill=GOLD)
    draw.rectangle([0, 16, W, 20], fill=TERRA)
    draw.text((96, 58), overline, font=F("consolab.ttf", 27), fill=TERRA)
    draw.text((92, 96), title, font=F("msyhbd.ttc", 76), fill=INK)
    draw.text((96, 202), subtitle, font=F("msyh.ttc", 31), fill=MUTED)
    if right:
        f = F("consola.ttf", 26)
        for i, line in enumerate(right.split("\n")):
            w = draw.textlength(line, font=f)
            draw.text((W - 96 - w, 64 + i * 36), line, font=f, fill=MUTED)


def save(canvas, name):
    path = os.path.join(OUT, name)
    canvas.save(path, optimize=True)
    print("WROTE", path, canvas.size, os.path.getsize(path))
    return path


def draw_wrapped(draw, text, x, y, maxw, font, fill, line_h=38, max_lines=3):
    """Greedy character wrap for mixed CJK / latin text; returns next y."""
    lines, cur = [], ""
    for ch in text:
        if ch == "\n":
            lines.append(cur); cur = ""; continue
        trial = cur + ch
        if draw.textlength(trial, font=font) > maxw and cur:
            if ch in "，。；、：）》」』】！？":
                lines.append(trial); cur = ""
            else:
                lines.append(cur); cur = ch
        else:
            cur = trial
    if cur:
        lines.append(cur)
    for ln in lines[:max_lines]:
        draw.text((x, y), ln, font=font, fill=fill)
        y += line_h
    return y


# ---------------------------------------------------------------------------
# 01 - palette triptych
# ---------------------------------------------------------------------------
def sheet_palette():
    W = 2600
    H = 2000
    img = Image.open(os.path.join(CLEAN, "Clean_01_PaletteTriptych.png")).convert("RGB")
    canvas = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(canvas)
    header(d, W, "P12  ·  AI TOWN  /  ORIGINAL GROUNDCOVER KIT  /  BATCH 01–02",
           "原创草被样板 · 同一暖光下的三套配色",
           "短草 ×3 · 丰茂 ×2 · 干草 ×2 ｜ 7 件全部原创程序化建模 · 1,424 tris · 单 mesh / 单槽 Grass_Blade",
           right="Blender 5.2.3 LTS · Cycles OPTIX\n2400 × 1350 · 128 spp · AgX")
    OX, OY = 100, 252
    rounded_image(canvas, img, (OX, OY), 26)
    cols = [
        ("meadow", "草甸 · 明绿", "MEADOW  /  SUNLIT", "SM_Grass_Lush_A 领衔 + Short_A / B / C",
         "根深墨绿 → 叶尖蜜金；宽折脊迎着暖阳，整片可铺开。"),
        ("forest", "林下 · 深绿", "FOREST SHADE  /  COOL", "SM_Grass_Lush_B 领衔 + Short_A / B / C",
         "墨绿根 → 青绿冷尖；同一套网格，只换色板即成林荫。"),
        ("dry", "干草 · 暖金", "DRY HAY  /  GOLDEN", "SM_Grass_Dry_A / Dry_B + 少量 Short_A 试色",
         "细长折叶、小穗与芒：稻草与野燕麦之间的枯金层次。"),
    ]
    centers = [OX + 422, OX + 1210, OX + 1998]
    colw = 750
    base_y = OY + 1350 + 34
    for (pk, cn, en, assets, desc), cx in zip(cols, centers):
        pal = S.PALETTES[pk]["main"]
        x0 = cx - colw // 2
        gradient_bar(d, x0, base_y + 4, colw, 12, pal)
        d.text((x0, base_y + 30), cn, font=F("msyhbd.ttc", 44), fill=INK)
        enw = d.textlength(en, font=F("consolab.ttf", 25))
        d.text((x0 + colw - enw, base_y + 42), en, font=F("consolab.ttf", 25), fill=rgb(pal[2][1]))
        d.text((x0, base_y + 94), assets, font=F("msyh.ttc", 30), fill=INK)
        d.text((x0, base_y + 138), desc, font=F("msyh.ttc", 26), fill=MUTED)
    fy = H - 62
    d.line([(96, fy - 16), (W - 96, fy - 16)], fill="#DCCDB9", width=2)
    d.text((96, fy), "预览配色仅作风格展示：颜色由预览材质现场读取 UV0 / COLOR_0 驱动，不是烤进贴图的最终色。交付 GLB / FBX 为中性灰占位材质；土台、灯光为预览道具。",
           font=F("msyh.ttc", 26), fill=FAINT)
    return save(canvas, "Preview_01_PaletteTriptych.png")


# ---------------------------------------------------------------------------
# 02 - flowers + reeds detail
# ---------------------------------------------------------------------------
def badge(d, x, y, n, r=24, fill=DARK, fg="#FFF8EC"):
    d.ellipse([x - r - 3, y - r - 3, x + r + 3, y + r + 3], fill="#F7EAD8")
    d.ellipse([x - r, y - r, x + r, y + r], fill=fill)
    f = F("consolab.ttf", int(r * 1.18))
    bb = d.textbbox((0, 0), str(n), font=f)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text((x - tw / 2 - bb[0], y - th / 2 - bb[1]), str(n), font=f, fill=fg)


def sheet_flowers():
    W = 2600
    H = 2080
    img = Image.open(os.path.join(CLEAN, "Clean_02_FlowersReeds.png")).convert("RGB")
    canvas = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(canvas)
    header(d, W, "P12  ·  WILDFLOWERS & REEDS  /  DETAIL STUDY",
           "野花与湿生线条 · 暖光细节",
           "3 种五瓣野花（独立细茎 · 金黄花心 · 2–3 朵） + 2 种香蒲 / 芦苇（细长折叶 · 棕褐穗棒）｜972 tris",
           right="Blender 5.2.3 LTS · Cycles OPTIX\n2400 × 1500 · 128 spp · AgX")
    OX, OY = 100, 252
    rounded_image(canvas, img, (OX, OY), 26)
    # numbered pins inside the photo (full-resolution clean coordinates)
    pins = {1: (1105, 790), 2: (1420, 790), 3: (940, 922), 4: (898, 178), 5: (1510, 160)}
    for n, (px, py) in pins.items():
        badge(d, OX + px, OY + py, n, r=25)
    legend = [
        (1, "SM_Flower_White_A", "星白雏菊 · 176 tris · 2 朵 / 5 瓣", "#8A725A"),
        (2, "SM_Flower_Pink_A", "桃粉野花 · 180 tris · 2 朵 / 5 瓣", "#C96786"),
        (3, "SM_Flower_Yellow_A", "暖黄毛茛 · 173 tris · 3 朵 / 5 瓣", "#D29A26"),
        (4, "SM_Reed_A", "香蒲·烛穗 · 185 tris · 8 边棕棒", "#A45F33"),
        (5, "SM_Reed_B", "芦苇·垂穗 · 258 tris · 双垂穗 + 芒", "#7B8F46"),
    ]
    base_y = OY + 1500 + 32
    colw = 2400 // 5
    for i, (n, aid, cn, accent) in enumerate(legend):
        x0 = OX + i * colw
        # accent tick
        d.rounded_rectangle([x0 + 26, base_y + 4, x0 + 34, base_y + 100], radius=4, fill=rgb(accent))
        badge(d, x0 + 72, base_y + 30, n, r=22, fill=INK)
        d.text((x0 + 112, base_y + 12), aid, font=F("consolab.ttf", 27), fill=INK)
        d.text((x0 + 56, base_y + 62), cn.replace(" · ", " · ", 1), font=F("msyh.ttc", 27), fill=MUTED)
    fy = H - 64
    d.line([(96, fy - 16), (W - 96, fy - 16)], fill="#DCCDB9", width=2)
    d.text((96, fy), "全不透明低模：花瓣 / 花心 / 茎叶分槽（Flower_Petal · Flower_Heart · Flower_Foliage）；芦苇 / 香蒲分槽（Reed_Foliage · Reed_Spike）。颜色由 UE 材质驱动，预览仅演示可调色。",
           font=F("msyh.ttc", 26), fill=FAINT)
    return save(canvas, "Preview_02_FlowersReeds.png")


# ---------------------------------------------------------------------------
# 03 - attribute passes
# ---------------------------------------------------------------------------
def sheet_attrs():
    W = 2500
    H = 2300
    canvas = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(canvas)
    header(d, W, "P12  ·  VERTEX ATTRIBUTE PASSES  /  DATA CONTRACT QC",
           "颜色不烘死：把风动与渐变交给属性",
           "同一批原创网格 · 只把预览材质切成纯发射单通道（Standard 视图，无灯光 / 无曝光偏移）｜ clean 原图留在 Previews_Clean/",
           right="Blender 5.2.3 LTS · Cycles OPTIX\n1800 × 1200 · 192 spp · Standard")
    panels = [
        ("Clean_03_Attr_Height_R.png", "R", TERRA, "R · 全局高度权重  Height",
         "COLOR_0.R = (z − zmin) / (zmax − zmin)：整件资产 0→1；根暗、最高叶尖亮，低处外叶自然偏暗。"),
        ("Clean_03_Attr_Wind_G.png", "G", "#5C8844", "G · 风权重  Wind  ≡ UV0.v",
         "每片叶 / 茎由根 0 → 尖 1（≈ u^1.35–1.58）；花茎尖 0.90、花瓣 0.90→1.0、花心 0.90；芦苇穗棒 0.93→1.0。"),
        ("Clean_03_Attr_Random_B.png", "B", "#4F739B", "B · 逐元素随机  Per-element ID",
         "COLOR_0.B ∈ 0.05–0.95，一片叶 / 一瓣花 / 一个花心内恒定：给 UE 做色相偏移、亮度差异或风相位抖动。"),
        ("Clean_03_Attr_RawRGB.png", "RGB", "#9A6A52", "RGB · COLOR_0 原始通道合成",
         "R→红、G→绿、B→蓝：根部蓝紫，叶尖随高度 / 风权重变黄青，花头与芦苇穗棒呈高权重的亮色。A 恒为 1。"),
    ]
    pw, ph = 1140, 760
    mx, gap = 78, 64
    top0 = 246
    row_gap = 205
    for i, (fn, tag, col, title, desc) in enumerate(panels):
        row, col_i = divmod(i, 2)
        x = mx + col_i * (pw + gap)
        y = top0 + row * (ph + row_gap + 42)
        img = Image.open(os.path.join(CLEAN, fn)).convert("RGB").resize((pw, ph), Image.LANCZOS)
        rounded_image(canvas, img, (x, y), 24)
        d.rounded_rectangle([x, y + ph + 20, x + 92, y + ph + 74], radius=14, fill=rgb(col) if tag != "RGB" else rgb("#5C5850"))
        if tag == "RGB":
            gradient_bar(d, x + 4, y + ph + 24, 84, 8, [(0.0, "#7D4A4A"), (0.33, "#5E7C4B"), (0.66, "#4E6D96"), (1.0, "#B49B57")])
            d.rounded_rectangle([x + 4, y + ph + 38, x + 88, y + ph + 68], radius=10, fill=rgb("#3A332E"))
        tw = d.textlength(tag, font=F("consolab.ttf", 28))
        d.text((x + 46 - tw / 2, y + ph + 30), tag, font=F("consolab.ttf", 28), fill="#FFF9EE")
        d.text((x + 112, y + ph + 18), title, font=F("msyhbd.ttc", 40), fill=INK)
        draw_wrapped(d, desc, x, y + ph + 86, pw - 6, F("msyh.ttc", 27), MUTED, line_h=38, max_lines=2)
    fy = H - 112
    d.line([(78, fy - 18), (W - 78, fy - 18)], fill="#DCCDB9", width=2)
    d.text((78, fy), "GLB 实测：COLOR_0 为 RGBA · uint16 normalized · LINEAR（无 sRGB 编码），A≡1；R 与 glTF +Y 高度相关系数 ≈ 1.000，G 与 Blender 源风权重仅差 uint16 量化；B 为逐元素常数。",
           font=F("msyh.ttc", 25), fill=FAINT)
    d.text((78, fy + 38), "注：TEXCOORD_0 原始 GLB 中 u 不变、v = 1 − wind（导出器 V 翻转）；风权重请取 COLOR_0.G，或按导入器 V 约定还原 UV0.v。完整实测见 Grass_QA.json / manifest.md。",
           font=F("msyh.ttc", 25), fill=FAINT)
    return save(canvas, "Preview_03_Attributes.png")


if __name__ == "__main__":
    sheet_palette()
    sheet_flowers()
    sheet_attrs()
    print("DONE")
