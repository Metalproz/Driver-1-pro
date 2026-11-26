"""#211 C648 (user probe 58: 'lines between joined polygons, e.g. the Miami car loaded normally: hood / roof / back'):
renderer shots of the player car. Probe-58 env (+ I211_ENV="K=V,K=V" in the session env, so PSX_* overrides win over the
probe's run_env), Take a Ride CITY (default miami) [TOD=night], car standing at the start; for each VIEW
(chase | left | right | back | bumper, default chase,left,back) FRAMES present_shots (the renderer's own output at its
scale = what the player sees) + one 1x screenshot. DRIVE=s drives straight with a present_shot every 0.5 s.
Renderer / scale / PGXP from RUNNER_SETTINGS_FILE (e.g. the user's probe-58 settings.toml), supersampling via
CHI_FEATURES_ON=driver.personal:supersample-edges. Records only; the verdict comes from the shots (contact sheet)."""
import os, time
from runner import session as _session
ENV = _session.probe_env("d2 cities 58")
for kv in os.environ.get("I211_ENV", "").split(","):
    if "=" in kv:
        k, v = kv.split("=", 1); ENV[k] = v
SESSION = dict(day="var_m57_chi_day.lev", night="var_m57_chi_night.lev", s4=True, dev_mode=True, env=ENV,
               copy=os.environ.get("I211_COPY", "infra211a"), port=4465, build="build-test")
CITY = os.environ.get("CITY", "miami")
VIEWS = [v for v in os.environ.get("VIEWS", "chase,left,back").split(",") if v]
FRAMES = int(os.environ.get("FRAMES", "2"))
# Driver 1 pad bits (set_input mask is active-low 0xFFFF): L1 / R1 look left / right, L1+R1 look back (bit numbers as BTN)
BTN = _session.BTN if hasattr(_session, "BTN") else {}


def hires(s, name):
    try:
        q0 = s.d.cmd("present_shot_seq").get("seq", 0)
        s.d.cmd("present_shot", path=str(s.dir / ("%s_hi.png" % name)))
        t_ = time.time()
        while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t_ < 5:
            time.sleep(0.05)
    except Exception as ex:
        s.record("hires", ok=False, detail=str(ex)[:120])
    if os.environ.get("RAW", "1") == "1":     # the internal-resolution display (VRAM image at the renderer's scale, pre-AA)
        try:
            s.d.cmd("screenshot_hires", path=str(s.dir / ("%s_raw.png" % name)))
        except Exception as ex:
            s.record("raw", ok=False, detail=str(ex)[:120])


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("TOD") == "night" else ""))
    s.wait_world(what="start")
    if os.environ.get("NM") == "1":                     # police: Invincibility + NIGHTMARE (chasers spawn around the car)
        s.poke32(0x8009681C, 1); s.poke32(0x800933C8, 1)
    time.sleep(float(os.environ.get("SETTLE", "3")))
    hold = {"chase": (), "left": ("l1",), "right": ("r1",), "back": ("l1", "r1")}
    for v in VIEWS:
        btns = hold.get(v, ())
        if btns:
            s.hold(*btns); time.sleep(0.8)
        for f in range(FRAMES):
            hires(s, "%s_f%d" % (v, f))
            if f == 0:
                s.screenshot("%s_1x" % v)
            time.sleep(0.4)
        if btns:
            s.release(); time.sleep(0.6)
    # PGXPSET="tol:cpu;tol:cpu" = live PGXP variants (debug cmd pgxp), one chase shot + geom_correction stats each
    for k, ps in enumerate(p for p in os.environ.get("PGXPSET", "").split(";") if p):
        tol, cpu = ps.split(":")
        r = s.d.cmd("pgxp", tolerance=float(tol), cpu_mode=int(cpu))
        time.sleep(1.0)
        g0 = s.d.cmd("geom_correction"); time.sleep(1.0); g1 = s.d.cmd("geom_correction")
        p0, p1 = g0.get("pgxp", {}), g1.get("pgxp", {})
        dl = {kk: p1.get(kk, 0) - p0.get(kk, 0) for kk in ("lookups", "dataflow_hit", "fallback_hit", "native",
                                                          "value_mismatch", "trunc_reject", "tolerance_reject")}
        c6 = {kk: g1.get("c648", {}).get(kk, 0) - g0.get("c648", {}).get(kk, 0) for kk in ("hits", "moved")}
        s.record("pgxp%d" % k, detail="set %s -> %s; per s %s; c648 %s" % (ps, {kk: r.get(kk) for kk in ("tolerance", "cpu_mode")}, dl, c6))
        hires(s, "pgxp%d_%s" % (k, ps.replace(":", "_").replace("-", "m").replace(".", "p")))
    secs = float(os.environ.get("DRIVE", "0"))
    if secs > 0:
        heading = s.car(0)[3]
        n = [0]

        def tick(ss):
            n[0] += 1
            if n[0] % 2 == 0:
                hires(ss, "drive_%02d" % (n[0] // 2))
                ss.screenshot("drive_%02d_1x" % (n[0] // 2))      # the PS1 1x picture of the same moment (software shadow)
        s.drive(secs, heading, on_tick=tick)
    s.check("alive", s.alive())
