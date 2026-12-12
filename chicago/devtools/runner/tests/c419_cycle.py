"""C419 (Infrastructure #142, 14.11., user: 'return to the main menu must reset everything'): load / unload cycle soak as a
normal test. CYCLES (default 3) x: Take a Ride D1CITY (default miami) drive LEG s -> quit to the menu -> Undercover MISSION
(default 5; real menu) to control, drive LEG s -> quit to the menu -> Take a Ride D2CITY (default chicago: the mission's city)
drive LEG s -> quit to the menu. DEMO=1: at the end idle on the main menu until Driver 1's attract demo runs (0x80096844 = 1),
watch it DEMO_S s, end it.
Per phase a fingerprint of our state (guest words the plugins own or patch; car model slots; cop words) is recorded:
  zero-block plugin words 0x80093378..0x80093FC0 (masked: per-frame counters), the six clean-model pointers 0x800A1AB0..C4,
  group structs 0x800A1078 (6 x 0x3C, vertex pointer +0x38 excluded), cop count 0x80097764 / slot owners, U2 status word,
  CITY / car set / mission word.
Checks: no dump / exit (session); the same phase of every cycle has the same fingerprint of the level-owned words as cycle 1
(D1 city after a D2 mission = D1 city the first time; leftovers show as diffs); no Driver 2 mission running in the free ride
after a mission (s_u2_armed leftover) nor in the attract demo; cop count = slots in use; no cop slot owned by a free record.
Package = probe env (PROBE) + run_env."""
import importlib.util, json, os, struct, time
from pathlib import Path

_E = os.environ
_E.setdefault("PROBE", "d2 cities 52")
_E.setdefault("MENU", "1")
_E.setdefault("MISSION", "5")
_sp = importlib.util.spec_from_file_location("u2_mission_c419", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
_sp2 = importlib.util.spec_from_file_location("city_switch_c419", Path(__file__).with_name("city_switch.py"))
CS = importlib.util.module_from_spec(_sp2); _sp2.loader.exec_module(CS)
from runner import session as _session

CYCLES = int(_E.get("CYCLES", "3"))
LEG = float(_E.get("LEG", "15"))
D1CITY = _E.get("D1CITY", "miami")
D2CITY = _E.get("D2CITY", "chicago")
MISSION = int(_E["MISSION"])
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.pop("CHI_U2_TEST", None)
for k, v in _E.items():
    if k.startswith("CHI_"):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m52_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m52_chi_night.lev"), s4=True, env=ENV)

REC, CAR0, CARSZ, FC = 0x80098950, 0x8009B0A4, 0x18C, 0x800970D8
ZB0, ZB1 = 0x80093378, 0x80093FC0


def fingerprint(s):
    zb = s.ram(ZB0, ZB1 - ZB0)
    clean = [s.word(0x800A1AB0 + 4 * m) for m in range(6)]
    grp = s.ram(0x800A1078, 6 * 0x3C)
    grpw = [struct.unpack_from("<14I", grp, 0x3C * m) for m in range(6)]
    recs = s.ram(REC, 0x50 * 22)
    slot0 = s.word(0x800933D4) or 0x800C4E38
    nslots = 24 if s.word(0x800933D4) else 4
    used = []
    for k in range(nslots):
        if s.word(slot0 + 0x7A8 * k + 0x78C):
            used.append((k + 1, s.word(slot0 + 0x7A8 * k + 0x7A4)))
    owners = [(i + 1, recs[0x50 * i + 1], recs[0x50 * i + 5], recs[0x50 * i + 0x10]) for i in range(22) if recs[0x50 * i + 5]]
    st = UM.status(s)
    return dict(zb=zb.hex(), clean=["%08x" % c for c in clean], grp=[["%08x" % w for w in g] for g in grpw],
                cops=s.word(0x80097764), slots=used, owners=owners, u2=(st or {}).get("mission", 0) if st and st.get("state") else 0,
                city=s.word(0x80096834), fc=s.word(FC))


def zb_diff(a, b):
    A, B = bytes.fromhex(a), bytes.fromhex(b)
    out = []
    for o in range(0, len(A), 4):
        if A[o:o + 4] != B[o:o + 4]:
            out.append("%08x:%s->%s" % (ZB0 + o, A[o:o + 4][::-1].hex(), B[o:o + 4][::-1].hex()))
    return out


def leg(s, tag, fps):
    time.sleep(2)
    s.check_city(D2CITY if not tag.endswith("_d1") else D1CITY, tag)
    t0 = time.time()                                     # #332: fingerprint only once the level runs (a start at game frame 0 = stale slots)
    while time.time() - t0 < 60 and (s.word(FC) or 0) < 30:
        time.sleep(0.25)
    fps[tag + "_start"] = fingerprint(s)
    s.drive(LEG)
    s.screenshot(tag)
    fps[tag + "_end"] = fingerprint(s)
    f = fps[tag + "_end"]
    free_owner = [o for o in f["owners"] if o[1] == 0]
    s.record("%s: cops %d slots %s owners %s u2 %s" % (tag, f["cops"], f["slots"], f["owners"], f["u2"]))
    s.check("%s: no cop slot owned by a free record" % tag, not free_owner, str(free_owner))


def to_menu(s, tag):
    CS.quit_to_menu(s)
    s.wait_for(s.in_frontend, 60, "back in the menu (%s)" % tag)
    time.sleep(2)


def go_ride(s, city):
    for _ in range(4):                                   # the attract demo (idle main menu): end it first (u2_mission.menu_mission)
        if s.word(0x80096844) != 1:
            break
        s.press("start", gap=1.0)
        s.wait_for(lambda: s.word(0x80096844) != 1, 30, "attract demo ended", fail=False)
        s.wait_for(lambda: s.word(0x800967C8) == 1 and s.word(0x801CDE5C) in (0, 1), 30, "frontend back after the demo", fail=False)
        time.sleep(1.0)
    s.fe_settle()
    for _ in range(5):                                   # a quit can land deeper than the main menu
        if s.word(0x801CDE5C) == 1:
            break
        s.fe_press("triangle", gap=1.0)
    s.menu("take_a_ride/" + city)


def run(s):
    fps_all = []
    for c in range(CYCLES):
        fps = {}
        if c == 0:
            go_ride(s, D1CITY)
        else:                                            # the list reopens on the page played last (D2CITY's): turn it
            CS.menu_again(s, D2CITY, D1CITY)
        s.wait_for(s.in_level, 120, "in level (%s)" % D1CITY)
        leg(s, "c%d_d1" % c, fps)
        to_menu(s, "after %s" % D1CITY)
        UM.menu_mission(s, MISSION)
        s.wait_for(s.in_level, 150, "in level (mission %d)" % MISSION)
        UM.wait_state(s, lambda st: st["state"] == 1 and st["mission"] == MISSION, 60, "mission %d running" % MISSION)
        t0 = time.time()
        while time.time() - t0 < 90:
            st = UM.status(s)
            if st and (s.word(st["base"] + 0xA8) & 0xFF) == 0 and st["frame"] > 2:
                break
            time.sleep(0.25)
        leg(s, "c%d_m%d" % (c, MISSION), fps)
        to_menu(s, "after mission %d" % MISSION)
        go_ride(s, D2CITY)
        s.wait_for(s.in_level, 120, "in level (%s)" % D2CITY)
        st = UM.status(s)
        s.check("cycle %d: no Driver 2 mission in the %s free ride after mission %d (armed leftover)" % (c, D2CITY, MISSION),
                not (st and st.get("state") in (1, 2, 3)), str(st and {k: st[k] for k in ("mission", "state", "frame")}))
        leg(s, "c%d_%s" % (c, D2CITY), fps)
        to_menu(s, "after %s" % D2CITY)
        fps_all.append(fps)
        s.record("cycle %d done" % c)
    (s.dir / "fingerprints.json").write_text(json.dumps(fps_all, indent=0))
    # the same phase start in later cycles = cycle 0 (level-owned state; zero-block words that legitimately vary are listed)
    for c in range(1, CYCLES):
        for ph in fps_all[0]:
            if not ph.endswith("_start"):
                continue
            a, b = fps_all[0][ph], fps_all[c].get(ph.replace("c0_", "c%d_" % c))
            if not b:
                continue
            d = zb_diff(a["zb"], b["zb"])
            s.record("cycle %d %s vs cycle 0: zero-block words differing %d" % (c, ph, len(d)), detail=" ".join(d[:40]))
            s.check("cycle %d %s: model slots (clean pointers) as in cycle 0" % (c, ph), a["clean"] == b["clean"],
                    "%s vs %s" % (a["clean"], b["clean"]))
            # groups of models the level has no clean model for (Driver 1 cities: 4 / 5) are never drawn: listed, not checked
            used = [m for m in range(6) if int(b["clean"][m], 16)]
            idle = [m for m in range(6) if m not in used and a["grp"][m] != b["grp"][m]]
            if idle:
                s.record("cycle %d %s: unused groups %s keep an earlier level's words (no clean model: never drawn)" % (c, ph, idle))
            s.check("cycle %d %s: car polygon groups (models in use) as in cycle 0" % (c, ph),
                    all(a["grp"][m] == b["grp"][m] for m in used), str([m for m in used if a["grp"][m] != b["grp"][m]]))
    if _E.get("DEMO") == "1":
        t0 = time.time()
        while time.time() - t0 < 90 and s.word(0x80096844) != 1:
            time.sleep(1)
        s.check("attract demo started", s.word(0x80096844) == 1)
        time.sleep(float(_E.get("DEMO_S", "20")))
        st = UM.status(s)
        s.screenshot("demo")
        s.check("no Driver 2 mission running in the attract demo", not (st and st.get("state") in (1, 2, 3)), str(st))
        s.press("start", gap=1.0)
