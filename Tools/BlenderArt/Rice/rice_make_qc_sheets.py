"""Compose the two labelled 5-view QC sheets from the per-angle Cycles renders.
Run with any Python 3 + Pillow (does not need Blender):
  python Tools/BlenderArt/Rice/rice_make_qc_sheets.py
Inputs : Art/Created/Production/Rice/Previews_QC/{stage}_{view}.png
Outputs: Art/Created/Production/Rice/Previews_QC/QC_Sheet_Rice_{Unripe,Mature}.png
"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "Art", "Created", "Production", "Rice", "Previews_QC"))
VIEWS = [("front", "FRONT  az 0 / elev 9"), ("threequarter", "3/4 HERO  az 28 / elev 18"), ("right", "RIGHT  az 98 / elev 11"),
         ("back", "BACK  az 197 / elev 14"), ("top", "TOP-DOWN  az 20 / elev 55")]


def font(name, size):
    try:
        return ImageFont.truetype(os.path.join(r"C:\Windows\Fonts", name), size)
    except Exception:
        return ImageFont.load_default()


def main():
    f_small = font("segoeui.ttf", 30)
    f_head = font("segoeuib.ttf", 44)
    f_info_title = font("segoeuib.ttf", 40)
    f_info_body = font("segoeui.ttf", 25)
    T, pad, head, lbl, cols, rows = 760, 24, 104, 52, 3, 2
    W = cols * T + (cols + 1) * pad
    H = head + rows * (T + lbl) + (rows + 1) * pad
    for stage in ("unripe", "mature"):
        sheet = Image.new("RGB", (W, H), (37, 35, 33))
        d = ImageDraw.Draw(sheet)
        title = "RICE / UNRIPE  -  foliage stage QC" if stage == "unripe" else "RICE / MATURE  -  fruiting stage QC"
        d.text((pad + 4, 26), title, font=f_head, fill=(250, 236, 214))
        for i, (v, lab) in enumerate(VIEWS):
            r, c = divmod(i, cols)
            x = pad + c * (T + pad)
            y = head + pad + r * (T + lbl + pad)
            im = Image.open(os.path.join(OUT, f"{stage}_{v}.png")).convert("RGB").resize((T, T), Image.LANCZOS)
            sheet.paste(im, (x, y))
            d.text((x + 4, y + T + 8), lab, font=f_small, fill=(240, 225, 204))
        x = pad + 2 * (T + pad)
        y = head + pad + (T + lbl + pad)
        d.rectangle((x + 8, y + 8, x + T - 8, y + T - 8), outline=(127, 105, 83), width=3)
        lines = ["AI Town  /  player-grown rice",
                 "render: Blender 5.2.3 LTS, Cycles (RTX 5070 Ti, OPTIX)",
                 "art: original procedural geometry + flat PBR colours",
                 "studio: warm sun key + fill / rim area lights + sand sweep",
                 "QC lighting: sweep self-lit (emission 0.35) and turned",
                 "per view so every angle has a clean warm backdrop",
                 "views: front, 3/4, right, back, top (both stages)"]
        ty = y + 78
        for li, t in enumerate(lines):
            if li == 0:
                d.text((x + 46, ty), t, font=f_info_title, fill=(250, 236, 214))
                ty += 82
            else:
                d.text((x + 46, ty), t, font=f_info_body, fill=(219, 201, 180))
                ty += 56
        fn = os.path.join(OUT, f"QC_Sheet_Rice_{'Unripe' if stage == 'unripe' else 'Mature'}.png")
        sheet.save(fn, optimize=True)
        print(fn, sheet.size)


if __name__ == "__main__":
    main()
