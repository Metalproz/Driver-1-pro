"""car_sheets.py - labelled contact sheets (<= 20 cars) of the rendered car thumbnails (Design, C157).
    python car_sheets.py CARS_OUT_DIR SHEET_DIR"""
import sys, json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

GROUPS = [("d1_sheet1_miami_sf", [("d1", "miami"), ("d1", "sf")]),
          ("d1_sheet2_la_ny", [("d1", "la"), ("d1", "ny")]),
          ("d1_sheet3_newtown_interview_training", [("d1", "newtown"), ("d1", "interview"), ("d1", "training")]),
          ("d2_sheet1_chicago_havana", [("d2", "chicago"), ("d2", "havana")]),
          ("d2_sheet2_vegas_rio", [("d2", "vegas"), ("d2", "rio")])]
CITY = {"sf": "San Francisco", "ny": "New York", "la": "Los Angeles", "miami": "Miami", "newtown": "Newtown (CREDITS)",
        "interview": "Interview", "training": "Training", "chicago": "Chicago", "havana": "Havana", "vegas": "Las Vegas", "rio": "Rio"}
ROLE = {0: "cop", 1: "traffic 1", 2: "traffic 2", 3: "traffic 3", 4: "traffic 4", 8: "special 8", 9: "special 9", 10: "special 10",
        11: "special 11", 12: "secret car"}


def font(n):
    for f in ("arial.ttf", "C:/Windows/Fonts/arial.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(f, n)
        except Exception:
            pass
    return ImageFont.load_default()


def main():
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    ix = json.loads((src / "index.json").read_text())
    names = {k: v["name"] for k, v in json.loads((Path(__file__).parent / "car_names.json").read_text()).items()}
    for name, cities in GROUPS:
        items = [(fn, v) for fn, v in sorted(ix.items(), key=lambda kv: (kv[1]["game"], [c for _, c in cities].index(kv[1]["city"]) if (kv[1]["game"], kv[1]["city"]) in cities else 99, kv[1]["model"]))
                 if (v["game"], v["city"]) in cities and not v["same_as"]]
        cols = 4
        tw, th, lab = 300, 188, 40
        rows = (len(items) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * tw + 10, rows * (th + lab) + 10), (28, 30, 36))
        d = ImageDraw.Draw(sheet)
        for i, (fn, v) in enumerate(items):
            im = Image.open(src / fn).resize((tw, th), Image.Resampling.LANCZOS)
            x, y = 5 + (i % cols) * tw, 5 + (i // cols) * (th + lab)
            sheet.paste(im, (x, y))
            title = "%s m%02d" % (CITY[v["city"]], v["model"])
            sub = names.get(fn, "") or (ROLE.get(v["model"], "player %d" % v["model"]) if v["game"] == "d2" else "")
            d.text((x + 6, y + th + 3), title, fill=(240, 240, 240), font=font(15))
            d.text((x + 6, y + th + 21), sub[:44], fill=(160, 200, 255), font=font(13))
        sheet.save(out / (name + ".png"))
        print(name, len(items))


main()
