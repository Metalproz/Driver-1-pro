"""C909: Driver 1 style city pictures, made on the player's PC from their own discs (build_package.py c909_assets, CHI_C909=1).

    python make_c909.py OUT_DIR [NAME ...]     -> NAME.4bit (128 x 228, 14592 B) + NAME.clut (16 colours, 32 B) + NAME.png

One process per picture (two at a time): a picture that fails or is not made in time is left out, the others are not touched.
The discs come through chicago/inputs.py + psxiso.py as for make_c206.py; needs numpy, scipy, Pillow only."""
import subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent
CITIES = {"CHICAGO": "city_chicago.py", "HAVANA": "city_havana.py", "VEGAS": "city_vegas.py", "RIO": "city_rio.py", "NEWTOWN": "city_newtown.py"}
TIMEOUT = 300


def one(name, out):
    t = time.time(); files = [out / (name + e) for e in (".4bit", ".clut")]
    try:
        r = subprocess.run([sys.executable, str(HERE / CITIES[name]), str(out)], cwd=str(HERE), stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace", timeout=TIMEOUT)
        err = "" if r.returncode == 0 else ((r.stderr or r.stdout).strip().splitlines() or ["exit code %d" % r.returncode])[-1][:200]
    except (OSError, subprocess.SubprocessError) as e:
        err = str(e)[:200]
    if not err and [f.stat().st_size if f.exists() else 0 for f in files] != [14592, 32]: err = "wrong or missing output"
    if err:
        for f in files: f.unlink(missing_ok=True)
    print("C909 %-8s %5.1f s  %s" % (name, time.time() - t, "FAILED: " + err if err else "ok"), flush=True)
    return not err


def main(out, names=None):
    out = Path(out).resolve(); out.mkdir(parents=True, exist_ok=True); t = time.time(); names = list(names or CITIES)
    with ThreadPoolExecutor(2) as ex: ok = sum(ex.map(lambda n: one(n, out), names))
    print("C909: %d of %d pictures in %.1f s" % (ok, len(names), time.time() - t), flush=True)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
