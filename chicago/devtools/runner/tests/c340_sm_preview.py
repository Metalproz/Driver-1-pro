"""C340 (Infrastructure #109, user 11.11. probe 48): the Driver 2 Missions select shows Driver 2's pictures exactly as Free
Ride (Take a Ride) does, not Driver 1's cover.

Reads LA2's picture slot + CLUT (C206 classify: which package picture is up, quad in the right colour mode) on every row:
  Free Ride (reference): page 2 rows Chicago / Havana / Las Vegas / Rio -> CHICAGO / HAVANA / VEGAS / RIO, its page row
          'Driver 1 cities' -> D1CITIES; page 1's 'Driver 2 cities' -> D2CITIES
  Select Mission root: 'Driver 1 Missions' -> D1CITIES, 'Driver 2 Missions' -> D2CITIES (C340; before: D1CITIES)
  every Driver 2 mission page: each mission row -> its city's picture (the page title's city), the More / Back row ->
          D2CITIES; the Driver 1 pages' page rows -> D1CITIES, their mission rows keep LA2 (unchanged)
Package = probe 49's env; runtime CHI_C340=1 (default OFF until #109's window; CHI_C340=0 = the old behaviour for the A/B).
Run (devtools): python -m runner run c340_sm_preview --build build-infra109 --copy infra109 --port 4410"""
import importlib.util, os, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env, PAGE_TITLE, MENU_CURSOR, StepFailed  # noqa: E402

os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
ENV = probe_env("d2 cities 49")
ENV.setdefault("CHI_C340", "1")
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, env=ENV)
_h = Path(__file__).resolve().parent


def _mod(name):
    sp = importlib.util.spec_from_file_location("c340_" + name, str(_h / (name + ".py")))
    m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
    return m


CITY_PIC = {"Chicago": "CHICAGO", "Havana": "HAVANA", "Las Vegas": "VEGAS", "Rio": "RIO"}


def title(s, M):
    return M.cstr(s, s.word(PAGE_TITLE))


def turn(s, M, row, what):
    s.cursor_to(row, what)
    t = s.word(PAGE_TITLE)
    s.fe_press("cross", gap=1.0)
    s.wait_for(lambda: s.word(PAGE_TITLE) != t, 10, "page turn (%s)" % what)
    time.sleep(1.0)


def walk(s, P, la2, A):
    """[(cursor row, picture)] of the page's rows in cursor order (one lap)"""
    out, t0 = [], time.time()
    while time.time() - t0 < 120:
        time.sleep(0.7)
        cur = s.word(MENU_CURSOR)
        if out and cur == out[0][0]:
            return out
        out.append((cur, A.classify(s, P, la2)))
        s.fe_press("down", gap=0.5)
    raise StepFailed("page walk did not come round")


def run(s):
    A = _mod("c206_previews")
    M = _mod("c288_menu")
    P = A.pics(s)
    s.check("package pictures", {"CHICAGO", "HAVANA", "VEGAS", "RIO", "D1CITIES", "D2CITIES"} <= set(P), " ".join(P))
    M.to_main(s)
    # Free Ride reference
    s.main_to(5); s.fe_press("cross"); time.sleep(1.5); s.wait_city_list()
    s.cursor_to(2, "LA"); time.sleep(0.8)
    la2 = A.slot(s)
    s.cursor_to(7, "Driver 2 cities"); time.sleep(0.8)
    ref = {"page1 'Driver 2 cities'": A.classify(s, P, la2)}
    turn(s, M, 7, "Driver 2 cities")
    for r, n in enumerate(("Chicago", "Havana", "Las Vegas", "Rio", "page2 'Driver 1 cities'")):
        s.cursor_to(r, n); time.sleep(0.8)
        ref[n] = A.classify(s, P, la2)
    s.screenshot("freeride_d1cities_row")
    s.record("free ride", detail=str(ref))
    s.check("Free Ride reference (C206)", ref == {"page1 'Driver 2 cities'": "D2CITIES", "Chicago": "CHICAGO", "Havana": "HAVANA",
            "Las Vegas": "VEGAS", "Rio": "RIO", "page2 'Driver 1 cities'": "D1CITIES"}, str(ref))
    s.fe_press("triangle", gap=1.5)
    # Select Mission
    M.sm_open(s)
    s.cursor_to(0, "Driver 1 Missions"); time.sleep(0.8)
    g1 = A.classify(s, P, la2)
    s.screenshot("sm_root_d1")
    s.cursor_to(1, "Driver 2 Missions"); time.sleep(0.8)
    g2 = A.classify(s, P, la2)
    s.screenshot("sm_root_d2")
    off = os.environ.get("CHI_C340") == "0"
    s.check("Select Mission 'Driver 1 Missions' = D1CITIES", g1 == "D1CITIES", g1)
    s.check("Select Mission 'Driver 2 Missions' = %s (Free Ride's 'Driver 2 cities' cover)" % ("D1CITIES (C340 off)" if off else "D2CITIES"),
            g2 == ("D1CITIES" if off else "D2CITIES"), g2)
    if off:
        return
    turn(s, M, 1, "Driver 2 Missions")
    pages, bad = 0, []
    while pages < 14:
        t = title(s, M)
        if t == "Select Mission":
            break
        city = next((c for c in CITY_PIC if t.startswith(c)), None)
        rows = walk(s, P, la2, A)
        last = max(r for r, _ in rows)
        for r, g in rows:
            want = "D2CITIES" if r == last else CITY_PIC.get(city)
            if g != want:
                bad.append("%s row %d: %s (want %s)" % (t, r, g, want))
        s.record("page", detail="%s: %s" % (t, rows))
        s.screenshot("d2_page%d" % pages)
        pages += 1
        turn(s, M, last, "page row of " + t)
    s.check("Driver 2 mission pages: mission rows = their city's Free Ride picture, page rows = D2CITIES",
            pages >= 4 and not bad, "%d pages; %s" % (pages, bad[:8]))
    # Driver 1 pages: page rows D1CITIES, mission rows unchanged (LA2)
    turn(s, M, 0, "Driver 1 Missions")
    t = title(s, M)
    rows = walk(s, P, la2, A)
    last = max(r for r, _ in rows)
    s.record("page", detail="%s: %s" % (t, rows))
    s.check("Driver 1 page: page row = D1CITIES, mission rows = LA2 (unchanged)",
            all(g == ("D1CITIES" if r == last else "LA2") for r, g in rows), "%s: %s" % (t, rows))
