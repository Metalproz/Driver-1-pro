"""prep_cars_src.py - collect the 11 LEVs + 4 LCFs the car renderer needs into WORK_DIR/lev (Design, C157).
Driver 1 levels from setup_cache (+ CREDITS / TRAIN from the Driver 1 disc image), Driver 2 levels from setup_cache.
    python prep_cars_src.py WORK_DIR
Then:  python render_cars.py WORK_DIR out/cars   (CAR_PAINT unset = each texture's default CLUT)"""
import sys, shutil
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parents[2] / "chicago"))
import psxiso, inputs

work = Path(sys.argv[1]) / "lev"
work.mkdir(parents=True, exist_ok=True)
cache = Path(__file__).parents[3] / "setup_cache" / "inputs"
for n in ("MIAMI", "FRISCO", "LA", "NEWYORK", "IVIEW"):
    shutil.copy(cache / "d1_usa_v11" / ("d1_%s.lev" % n), work / ("d1_%s.LEV" % n))
with psxiso.Disc(inputs.disc_path("d1")) as d:
    for n in ("CREDITS", "TRAIN"):
        (work / ("d1_%s.LEV" % n)).write_bytes(d.get("/DRIVER/LEVELS/%s.LEV" % n))
for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO"):
    shutil.copy(cache / "d2_usa_v11" / ("d2_%s.LEV" % n), work / ("d2_%s.LEV" % n))
    shutil.copy(cache / "d2_usa_v11" / ("d2_%s.LCF" % n), work / ("d2_%s.LCF" % n))
print("ready:", work)
