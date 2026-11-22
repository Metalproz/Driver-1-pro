"""C371 (Infrastructure #115): Driver 2's mission bars in Driver 1's look - the DamageBar (hits on a ram / lead target: M11 / M13 /
M14 / M19 / M26 / M28 / M34 / M38) through Driver 1's own target damage bar (struct 0x800BE9C4, drawn by the frame's HUD block
0x80025AF0), the ProxyBar (tail distance: M4 / M10 / M18) drawn under the Felony bar. MISSION=n (default 13), FOLLOW=d2 (u2_aids_b
trail gap), RAM=1 (aid mode 2 = ram cycles: hits), SECS. Checks: the core's bar (status dmgbar / proxy) and Driver 1's struct agree
(active, max, position), screenshots 'bar_*'."""
import os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "13"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c371", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_U2_CUTPLAY"] = _E.get("CHI_U2_CUTPLAY", "1")
for k in list(_E):
    if k.startswith("CHI_U2_") or k.startswith("CHI_C35") or k.startswith("CHI_C37"):
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)
BAR_DMG, BAR_FEL, D1M = 0x800BE9C4, 0x800BE998, 0x800C6F04


def bar(s, a):
    b = s.ram(a, 0x1C)
    x, y, w, h, pos, mx = struct.unpack_from("<6h", b, 4)          # D2 PERCENTAGE_BAR: tag, xpos, ypos, width, height, position, max
    fl, act = struct.unpack_from("<ii", b, 0x14)
    return dict(x=x, y=y, w=w, h=h, pos=pos, max=mx, flags=fl, active=act)


def run(s):
    secs = float(_E.get("SECS", "20"))
    follow = int(_E.get("FOLLOW", "3000"))
    UM.menu_mission(s, UM.MISSION, confirm=False)
    for _ in range(3):
        s.fe_press("cross", gap=0.2)
        if s.wait_for(lambda: s.word(0x801CDE5C) != 2 or s.in_level(), 8, "mission row confirmed", poll=0.05, fail=False):
            break
    t0 = time.time()
    while time.time() - t0 < 120:
        try:
            st = UM.status(s)
        except Exception:
            st = None
        if st and st["mission"] == UM.MISSION and st["frame"] >= 2 and (s.word(st["base"] + 0xA8) & 0xFF) == 0:
            break
        time.sleep(0.05)
    st = UM.status(s)
    if follow and st["ptype"] == 1:
        UM.poke(s, st["base"] + 0xA4, (0xA5 << 24) | ((2 if _E.get("RAM") == "1" else 1) << 16) | follow)
    seen = []
    t1 = time.time()
    shot = 0
    while time.time() - t1 < secs:
        st = UM.status(s)
        if not st or st["state"] not in (1,):
            break
        mx, pos, prox = struct.unpack("<3i", s.ram(st["base"] + 256 + 172, 12))   # U2State dmgbar_max / dmgbar_pos / proxy_dist
        b = bar(s, BAR_DMG)
        seen.append((round(time.time() - t1, 1), mx, pos, prox, int(prox > 0), b["active"], b["max"], b["pos"]))
        if time.time() - t1 > 2 + 4 * shot and shot < 3:
            s.screenshot("bar_%d" % shot); shot += 1
        time.sleep(0.3)
    s.record("bar samples (t, core max, core pos, proxy, proxy on, D1 active, D1 max, D1 pos)", detail=str(seen[:5] + seen[-5:]))
    s.record("felony bar struct", detail=str(bar(s, BAR_FEL)))
    s.record("damage bar struct", detail=str(bar(s, BAR_DMG)))
    dm = [x for x in seen if x[1] > 0]
    if _E.get("EXPECT") == "damage":
        s.check("Driver 2's DamageBar shown through Driver 1's bar (max / position agree)", dm and all(x[5] == 1 and x[6] == x[1] and x[7] == x[2] for x in dm),
                str(dm[-3:]))
    if _E.get("EXPECT") == "proxy":
        pr = [x for x in seen if x[4]]
        s.check("Driver 2's ProxyBar shown", len(pr) > 3, str(seen[-3:]))
