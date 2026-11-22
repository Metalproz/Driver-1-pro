"""C233 comparison sheet: old (full cover) vs new D2CITIES crop, 4:3 screen shape (2x tall, 4x wide)."""
import sys, os, subprocess
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, str(Path(__file__).parent / "previews"))
import make_c206 as m
tiles = []
for lab, v in (("old (probe 43, whole cover)", "0"), ("new (crop at row %d)" % m.D2_CROP_BOTTOM, str(m.D2_CROP_BOTTOM))):
    os.environ["CHI_C206_D2CROP"] = v
    idx, pal = m.v7_pages()["D2CITIES"]
    rgb = np.array(pal, np.uint8)[idx]
    tiles.append((lab, Image.fromarray(rgb).resize((m.W * 4, m.H * 2), Image.Resampling.NEAREST)))
ref = Image.open(m.D2_COVER_REF).convert("RGB"); ref = ref.resize((round(ref.width*456/ref.height), 456))
tiles.insert(0, ("user reference", ref))
wd = sum(t.width for _, t in tiles) + 16 * 4
img = Image.new("RGB", (wd, 500), (46, 50, 62)); d = ImageDraw.Draw(img); x = 16
for lab, t in tiles:
    img.paste(t, (x, 32)); d.text((x, 10), lab, fill=(230, 230, 230)); x += t.width + 16
out = Path(__file__).parent / "out" / "c233_d2crop_sheet.png"; img.save(out); print(out)
