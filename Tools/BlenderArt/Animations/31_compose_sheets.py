"""Compose the rendered pose frames into labelled, presentation-ready PNG sheets.
Run with system Python + Pillow from the repository root or anywhere:
    python Tools/BlenderArt/Animations/31_compose_sheets.py --out <Animations dir>
Inputs : <out>/_work/preview_frames/<view>/f###.png  (from 30_render_previews.py)
Outputs: <out>/previews/*.png
"""
import os, sys, argparse
from PIL import Image, ImageDraw, ImageFont

ap = argparse.ArgumentParser()
ap.add_argument("--out", required=True)
args = ap.parse_args()
OUT = args.out
FR = os.path.join(OUT, "_work", "preview_frames")
PV = os.path.join(OUT, "previews")
os.makedirs(PV, exist_ok=True)

F_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"
F_REG = r"C:\Windows\Fonts\msyh.ttc"
def font(path, size):
    return ImageFont.truetype(path, size)

BG = (10, 17, 24)
CARD = (17, 28, 39)
BORDER = (35, 52, 68)
WHITE = (238, 245, 250)
MUTED = (156, 176, 192)
DIM = (104, 126, 143)
PLANT_ACCENT = (157, 222, 94)
FISH_ACCENT = (107, 211, 240)
GOLD = (246, 190, 102)

PLANT_CAPS = {
    0:  ("READY — low carry crouch", "Left mitten presents the seedling bundle; right hand hovers, eyes on the paddy."),
    15: ("DIBBLE 1 — right-front", "Torso folds forward, knees bend and the right mitten descends to the soil."),
    30: ("LIFT — settle & re-centre", "Weight rises off the knees; right hand lifts while the torso turns toward centre."),
    45: ("DIBBLE 2 — deepest reach", "Torso pitch 77.6°, hips 11.8 cm below rest, right palm down to z = 0.21 m."),
    60: ("LIFT — breathe & carry", "Highest recovery of the cycle; shoulders open and the seedling bundle stays steady."),
    75: ("DIBBLE 3 — across to centre", "Softer third reach: torso turns left-to-centre, knees fold again, then loops."),
}
FISH_CAPS = {
    0:  ("READY — two-hand grip", "Soft knees, torso forward 15.8°, rod set forward-up; eyes on the float."),
    13: ("WIND-UP — rod raised up-right", "Weight rocks onto the rear foot, knees extend, rod lifts to about 68°; head stays up."),
    22: ("CAST — full extension", "Torso folds to 42.8°, hips sink 10.4 cm below rest, left knee bends to 90°, rod whips forward."),
    42: ("TUG 1 — pull back & up", "Arms haul the handle toward the chest; torso rocks upright and hips rise 6.4 cm from the cast."),
    58: ("TUG 2 — strongest lean-back", "Chest reaches −2.3°, both shoulders roll back, rod high at about 54°; weight on rear foot."),
    80: ("GIVE / RESET — back to ready", "Rod lowers and drifts forward again, easing into the seamless next cast."),
}

SPECS = {
    "Planting_pose": dict(
        title="PLANTING", title_cn="俯身插秧点种", accent=PLANT_ACCENT,
        subtitle="Original hand-authored skeletal loop  ·  KayKit Rogue rig  ·  30 fps  ·  frames 0–90  ·  3.000 s  ·  in-place root",
        badge="ORIGINAL  ·  3.000 s LOOP", caps=PLANT_CAPS, frames=[0, 15, 30, 45, 60, 75], cols=3,
        footer_left="Preview prop: stylised rice-seedling bundle — render-time aid only, NOT in the delivered FBX / GLB animation.",
        footer_right="Planting_pose_sheet.png  ·  AI Town player work animation", outname="Planting_pose_sheet.png"),
    "Planting_rigonly": dict(
        title="PLANTING", title_cn="纯骨骼预览 · 隐藏预览道具", accent=PLANT_ACCENT,
        subtitle="Rig-only pass  ·  skinned character + cape only  ·  30 fps  ·  frames 0–90  ·  3.000 s  ·  root static",
        badge="NO PROPS  ·  PURE SKELETON", caps=PLANT_CAPS, frames=[0, 15, 30, 45, 60, 75], cols=3,
        footer_left="Props hidden: torso, knees, shoulders, elbows and both mittens perform the action by themselves — every frame is real pose-bone deformation.",
        footer_right="Planting_rigonly_sheet.png  ·  AI Town player work animation", outname="Planting_rigonly_sheet.png"),
    "Fishing_pose": dict(
        title="FISHING", title_cn="双手持竿 · 上举前甩 · 两次提竿", accent=FISH_ACCENT,
        subtitle="Original hand-authored skeletal loop  ·  KayKit Rogue rig  ·  30 fps  ·  frames 0–90  ·  3.000 s  ·  in-place root",
        badge="ORIGINAL  ·  3.000 s LOOP", caps=FISH_CAPS, frames=[0, 13, 22, 42, 58, 80], cols=3,
        footer_left="Preview prop: bamboo rod with reel — render-time aid attached at the posed right palm; NOT in the delivered FBX / GLB animation.",
        footer_right="Fishing_pose_sheet.png  ·  AI Town player work animation", outname="Fishing_pose_sheet.png"),
    "Fishing_rigonly": dict(
        title="FISHING", title_cn="纯骨骼预览 · 隐藏预览道具", accent=FISH_ACCENT,
        subtitle="Rig-only pass  ·  skinned character + cape only  ·  30 fps  ·  frames 0–90  ·  3.000 s  ·  root static",
        badge="NO PROPS  ·  PURE SKELETON", caps=FISH_CAPS, frames=[0, 13, 22, 42, 58, 80], cols=3,
        footer_left="Props hidden: watch the two mittens lift and whip forward, the shoulders load, the chest pitch swing 45° and both knees pump through the loop.",
        footer_right="Fishing_rigonly_sheet.png  ·  AI Town player work animation", outname="Fishing_rigonly_sheet.png"),
    "Fishing_alt": dict(
        title="FISHING", title_cn="另一侧 3/4 机位复核", accent=FISH_ACCENT,
        subtitle="Alternate opposite-side camera  ·  rod preview visible  ·  30 fps  ·  3.000 s seamless loop",
        badge="ALT ANGLE  ·  QC VIEW", caps=FISH_CAPS, frames=[0, 13, 22, 42, 58, 80], cols=3,
        footer_left="Opposite-side view used to QC the two-hand stack on the handle and the weight shift: boots stay planted; rod is a render-only preview prop.",
        footer_right="Fishing_alt_sheet.png  ·  AI Town player work animation", outname="Fishing_alt_sheet.png"),
}


def compose(view, sp):
    files = [os.path.join(FR, view, f"f{f:03d}.png") for f in sp["frames"]]
    for p in files:
        if not os.path.exists(p):
            raise FileNotFoundError(p)
    im0 = Image.open(files[0]).convert("RGB")
    pw, ph = im0.size
    cols = sp["cols"]; rows = (len(files) + cols - 1) // cols
    M = 48; GAP = 22; LABEL_H = 132
    W = M * 2 + cols * pw + (cols - 1) * GAP
    H_HEAD = 168; FOOT_H = 70
    H = H_HEAD + rows * (ph + LABEL_H) + (rows - 1) * GAP + FOOT_H + 22
    accent = sp["accent"]
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    # subtle top decorative accent line
    d.rectangle([0, 0, W, 6], fill=accent)
    # header
    f_title = font(F_BOLD, 54)
    f_cn = font(F_BOLD, 34)
    f_sub = font(F_REG, 24)
    f_badge = font(F_BOLD, 21)
    x = M; y = 32
    d.text((x, y), sp["title"], font=f_title, fill=accent)
    tw = d.textlength(sp["title"], font=f_title)
    d.text((x + tw + 24, y + 13), "· " + sp["title_cn"], font=f_cn, fill=WHITE)
    # badge right
    bw = d.textlength(sp["badge"], font=f_badge) + 36
    bx = W - M - bw
    d.rounded_rectangle([bx, y + 9, W - M, y + 55], radius=23, fill=(18, 33, 44), outline=accent, width=2)
    d.text((bx + 18, y + 19), sp["badge"], font=f_badge, fill=accent)
    d.text((M, 108), sp["subtitle"], font=f_sub, fill=MUTED)
    d.line([(M, H_HEAD - 16), (W - M, H_HEAD - 16)], fill=BORDER, width=2)

    f_small = font(F_BOLD, 21)
    f_head = font(F_BOLD, 30)
    f_desc = font(F_REG, 22)
    for i, (p, fr) in enumerate(zip(files, sp["frames"])):
        r, c = divmod(i, cols)
        tx = M + c * (pw + GAP)
        ty = H_HEAD + r * (ph + LABEL_H + GAP)
        # caption
        t = fr / 30.0
        d.text((tx + 4, ty + 2), f"FRAME {fr:02d}  ·  t = {t:.2f} s  ·  pose {i + 1}/6", font=f_small, fill=accent)
        head, desc = sp["caps"][fr]
        d.text((tx + 4, ty + 29), head, font=f_head, fill=WHITE)
        # word-wrap the description to the panel width (max 2 lines at 22 px)
        words = desc.split()
        lines = []
        cur = ""
        for w in words:
            test = (cur + " " + w).strip()
            if d.textlength(test, font=f_desc) <= pw - 10:
                cur = test
            else:
                if cur:
                    lines.append(cur)
                cur = w
        if cur:
            lines.append(cur)
        if len(lines) > 2:
            raise ValueError(f"caption too long for one panel: {view} f{fr}: {len(lines)} lines")
        for li, line in enumerate(lines):
            d.text((tx + 4, ty + 68 + li * 27), line, font=f_desc, fill=MUTED)
        # image with rounded corners + border
        card = Image.new("RGB", (pw, ph), CARD)
        card.paste(Image.open(p).convert("RGB"), (0, 0))
        mask = Image.new("L", (pw, ph), 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, pw - 1, ph - 1], radius=16, fill=255)
        img.paste(card, (tx, ty + LABEL_H), mask)
        d.rounded_rectangle([tx, ty + LABEL_H, tx + pw - 1, ty + LABEL_H + ph - 1], radius=16, outline=BORDER, width=2)
    # footer
    fy = H - FOOT_H + 8
    f_foot = font(F_REG, 21)
    f_footb = font(F_BOLD, 21)
    d.text((M, fy), sp["footer_left"], font=f_foot, fill=MUTED)
    rw = d.textlength(sp["footer_right"], font=f_footb)
    d.text((W - M - rw, fy), sp["footer_right"], font=f_footb, fill=DIM)
    out = os.path.join(PV, sp["outname"])
    img.save(out, optimize=True)
    print("SHEET", sp["outname"], img.size, os.path.getsize(out))


for view, sp in SPECS.items():
    compose(view, sp)
print("SHEETS DONE")
