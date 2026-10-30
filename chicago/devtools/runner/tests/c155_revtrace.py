"""C155 (b) helper: who sets the music voices' reverb? Launch with PSX_WTRACE_BOOT=0x000CFFC8,0x000CFFCC (libspu's
reverb-on voice shadow that SpuFlush copies to 0x1F801D98 / 9A); Take a Ride in CITY (default havana) and record the
boot write-trace entries (pc / ra / value) into revtrace.json, plus spu_status eon."""
import json, os, time

SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(5)
    st = s.d.cmd("spu_status")
    out = {"eon": st.get("eon")}
    for c in ("wtrace_boot_stats", "wtrace_boot_summary", "wtrace_boot_dump"):
        try:
            out[c] = s.d.cmd(c)
        except Exception as e:
            out[c] = str(e)
    (s.dir / "revtrace.json").write_text(json.dumps(out, indent=1)[:2000000])
    s.record("revtrace", detail=json.dumps(out.get("wtrace_boot_summary"))[:1500])
