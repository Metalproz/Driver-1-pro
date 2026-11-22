"""C590 D5 (Infrastructure #198 round 3, user rule B): Driver 2's city ambience zones (CHI_C590_AMB, package asset u2_ambience.bin
built with CHI_C590_AMB=1). Take a Ride CITY (NIGHT=1), the listener held at a zone spot by the test aid CHI_C590AMB_CAM="x,z" (Driver 2
units; default per city below), then SECS of SPU voices as WAV (tap 3) + the SPU event ring. MAXQ=1 = the Mods option 'Max Quality
(PC only)' (test aid CHI_C590_MAXQ=1): Driver 2's up to 4 zones; else the PS1 path: one zone while 3 effect channels are idle.
Checks: ON = at least one zone on (PS1 path: never more than one at a time; MAXQ at a multi-zone spot: >= 2); OFF = none."""
import json, os, re, time

CITY = os.environ.get("CITY", "rio")
NIGHT = os.environ.get("NIGHT") == "1"
SECS = float(os.environ.get("SECS", "8"))
MAXQ = os.environ.get("MAXQ") == "1"
SPOT = {"rio": "-140000,-372000", "vegas": "192350,896100", "havana": "331800,-343500", "chicago": "53250,-220000"}
from runner import session as _session
ENV = _session.probe_env()
ENV["CHI_C590_AMB"] = os.environ.get("CHI_C590_AMB", "1")
ENV["CHI_C590AMB_CAM"] = os.environ.get("CHI_C590AMB_CAM", SPOT.get(CITY, ""))
ENV["CHI_C590_MAXQ"] = "1" if MAXQ else "0"
ENV["CHI_U2_LOG"] = "1"
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True, env=ENV)
TAG = "%s_%s_%s" % (CITY, "night" if NIGHT else "day", "maxq" if MAXQ else "ps1")


def glog(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY)
    time.sleep(SECS)
    s.screenshot(TAG)
    path, m = s.audio(TAG + "_amb", secs=SECS, tap=3)
    (s.dir / ("%s_spu_events.json" % TAG)).write_text(json.dumps(s.d.cmd("spu_events", count=4096)))
    time.sleep(2.0)
    on = glog(s, "C590 D5 f")
    ons = [l for l in on if " on (" in l]
    slots = {re.search(r"slot (\d)", l).group(1) for l in ons if re.search(r"slot (\d)", l)}
    s.record("zones", detail="%d starts, slots %s | %s" % (len(ons), sorted(slots), (glog(s, "C590 D5 city") + glog(s, "C590 D5 ambience lump") + ons)[-6:]))
    want = ENV["CHI_C590_AMB"] == "1"
    if not want:
        s.check("C590 D5 %s off: no zone" % TAG, not ons, str(ons[-2:]))
    elif MAXQ:
        s.check("C590 D5 %s Max Quality: Driver 2's zones (>= %d at once)" % (TAG, int(os.environ.get("MINZ", "2"))),
                len(slots) >= int(os.environ.get("MINZ", "2")), "slots %s wav %s" % (sorted(slots), m))
    else:
        s.check("C590 D5 %s PS1 path: one zone" % TAG, len(ons) >= 1 and slots <= {"0"}, "slots %s wav %s" % (sorted(slots), m))
