"""DrumBuddy: Kit-Grafik aus einem Gesamtbild erzeugen.

Schneidet jedes Instrument pixelgenau aus EINEM Gesamtbild aus, erzeugt dazu
eine leuchtende Aktiv-Version und schreibt layout.json (Kit-Layout v1 plus
die Felder "background" und "image_active").

Aufruf:
    python make_kit_ui.py <gesamt.png> <shapes.json> <ausgabeordner>

Danach layout.json und den Ordner ui/ neben die kit.json des Kits kopieren.
Benötigt nur für dieses Werkzeug Pillow (pip install pillow). Das Plugin
selbst bekommt dadurch keine neue Abhängigkeit.
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

PAD = 28                    # Rand um jedes Instrument für den Leuchtschein
ORANGE = (255, 148, 21)     # Recorder-Orange #ff9415
GLOW_ALPHA = 235            # Stärke des Scheins (0-255)
BRIGHTEN = 1.35             # Aufhellung im Aktiv-Zustand
TINT = 0.18                 # Orange-Tönung im Aktiv-Zustand


def build_mask(size, shapes):
    mask = Image.new("L", size, 0)
    draw = ImageDraw.Draw(mask)
    for s in shapes:
        kind = s["type"]
        if kind == "ellipse":
            cx, cy, rx, ry = s["cx"], s["cy"], s["rx"], s["ry"]
            draw.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=255)
        elif kind == "drum":
            cx, rx = s["cx"], s["rx"]
            ct, rt, cb, rb = s["top_cy"], s["top_ry"], s["bottom_cy"], s["bottom_ry"]
            draw.ellipse([cx - rx, ct - rt, cx + rx, ct + rt], fill=255)
            draw.ellipse([cx - rx, cb - rb, cx + rx, cb + rb], fill=255)
            draw.rectangle([cx - rx, ct, cx + rx, cb], fill=255)
        elif kind == "polygon":
            draw.polygon([tuple(p) for p in s["points"]], fill=255)
        else:
            raise ValueError(f"Unbekannte Form: {kind}")
    return mask.filter(ImageFilter.GaussianBlur(1.2))  # weiche Kante


def main(source, shapes_file, out_dir):
    out = Path(out_dir)
    (out / "ui").mkdir(parents=True, exist_ok=True)
    spec = json.loads(Path(shapes_file).read_text(encoding="utf-8"))
    full = Image.open(source).convert("RGBA")
    width, height = full.size

    full.convert("RGB").save(out / "ui" / "background.jpg", quality=92)

    items = []
    for iid, inst in spec["instruments"].items():
        mask = build_mask(full.size, inst["shapes"])
        box = mask.getbbox()
        if not box:
            raise ValueError(f"{iid}: leere Form")
        left, top, right, bottom = box
        left, top = max(0, left - PAD), max(0, top - PAD)
        right, bottom = min(width, right + PAD), min(height, bottom + PAD)
        box = (left, top, right, bottom)
        m = mask.crop(box)

        normal = full.crop(box)
        normal.putalpha(m)
        normal.save(out / "ui" / f"{iid}.png")

        lit = ImageEnhance.Brightness(full.crop(box).convert("RGB")).enhance(BRIGHTEN)
        lit = Image.blend(lit, Image.new("RGB", lit.size, ORANGE), TINT).convert("RGBA")
        lit.putalpha(m)
        ring = m.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(10))
        ring = ImageChops.multiply(ring, Image.new("L", m.size, GLOW_ALPHA))
        active = Image.new("RGBA", m.size, ORANGE + (0,))
        active.putalpha(ring)
        active.alpha_composite(lit)
        active.save(out / "ui" / f"{iid}_active.png")

        items.append({
            "instrument_id": iid,
            "image": f"ui/{iid}.png",
            "image_active": f"ui/{iid}_active.png",
            "x": left, "y": top, "width": right - left, "height": bottom - top,
            "z": inst.get("z", 0),
        })

    layout = {
        "layout_version": 1,
        "canvas_width": width,
        "canvas_height": height,
        "background": "ui/background.jpg",
        "instruments": items,
    }
    (out / "layout.json").write_text(json.dumps(layout, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"{len(items)} Instrumente geschrieben nach {out}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3])
