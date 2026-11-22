"""#200 C597 (user probe 56 F6: 'the map screen on a Driver 1 map shows lines'): Take a Ride CITY (frisco | rio | miami ..),
pause -> Show Map (c483_map.open_map), wait, then the player's view (HIRES=1: present_shot = the user's screen.png) and the
native screenshot; PANS=n optional pan steps (right) with a shot each. infra200a / 4465, probe-56 env."""
import os, time
import importlib.util
from pathlib import Path
from runner import session as _session
_sp = importlib.util.spec_from_file_location("c483_i200", Path(__file__).with_name("c483_map.py"))
M = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(M)
ENV = _session.probe_env("d2 cities 56")
SESSION = dict(day="var_m56c_chi_day.lev", night="var_m56c_chi_night.lev", s4=True, dev_mode=True, env=ENV,
               copy="infra200a", port=4465, build="build-test")
CITY = os.environ.get("CITY", "frisco")


def hires(s, name):
    try:
        q0 = s.d.cmd("present_shot_seq").get("seq", 0)
        s.d.cmd("present_shot", path=str(s.dir / (name + "_hi.png")))
        t_ = time.time()
        while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t_ < 5:
            time.sleep(0.05)
    except Exception as ex:
        s.record("hires", ok=False, detail=str(ex)[:120])


def run(s):
    s.menu("take_a_ride/" + CITY); s.wait_world(what=CITY)
    time.sleep(2)
    M.open_map(s)
    time.sleep(1.5)
    s.check("map open", s.word(M.FLAG) == 1, str(M.words(s)))
    s.screenshot("map")
    hires(s, "map")
    if os.environ.get("GPU") == "1":                       # one GPU frame of the map screen (psx_gpu_frame)
        import sys, json as _json
        sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools")
        import psx_gpu_frame as g
        with g.DebugConn(port=s.port) as cn:
            sp = cn.ring_span()
            s.record("ring", detail=str(sp)[:200])
            for k, fr_ in enumerate(range(sp["newest"], sp["newest"] - 4, -1)):
                try:
                    d_ = g.capture(cn, frame=fr_, verify_ring=False)
                    (s.dir / ("map_gpu%d.json" % k)).write_text(_json.dumps(d_))
                except Exception as ex:
                    s.record("gpu%d" % k, ok=False, detail=str(ex)[:120])
        s.record("gpu", detail="prims %d" % len(d_.get("prims") or []))
    for k in range(int(os.environ.get("PANS", "0"))):
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << M.BITS["right"])))
        time.sleep(0.4)
        s.d.cmd("clear_input"); time.sleep(0.8)
        s.screenshot("pan%d" % k); hires(s, "pan%d" % k)
