"""C278 (Infrastructure #84 09.11., user probe 45: 'Ping Pong / Ping Pong Ultra: at some angles a touch counts as a normal crash;
any car touching any car from any side or angle must ping-pong'). Angle / side grid: Take a Ride CITY, the player held at the
level start, then (plugin test aid CHI_C278_TEST, frame-exact) a traffic car parked DIST ahead and OFF to the side with heading
PHI relative to the player's, the player sent straight at it with speed V (coasting). Per trial the plugin's per-frame contact
log (CHI_C193_LOG=1: 'C193C f i j dvi dvj side' = each car's one-frame velocity change while their corner quads touch) gives
the biggest velocity change of the pair during the contact (the sling); the target's top speed after it is sampled too.
PP = the PPM word list (0 = Driver 1, 16 = PING PONG, 48 = PING PONG ULTRA): one pass per value. A touch 'pings' when its
sling >= PING (default 900000 ~ the C197 floor 0xF0000 x the normal: an unscaled Driver 1 contact is far below; ULTRA x 2).
Checks (PP > 0): every cell that touched pings. Env: CITY (default miami), PP, PHIS (deg), OFFS, V, DIST, SECS, PING."""
import math, os, re, time
from pathlib import Path
from runner import session as _session

os.environ.setdefault("CHI_C193_LOG", "0")
CMD = os.environ.get("C278_FILE", str(Path(__file__).resolve().parents[5] / "devtest" / "infra84_cmd" / "c278_cmd.txt"))
ENV = _session.probe_env()
ENV["CHI_C278_TEST"] = CMD
os.makedirs(os.path.dirname(CMD), exist_ok=True)
if os.path.exists(CMD):
    os.remove(CMD)
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "miami")
PPS = [int(v, 0) for v in os.environ.get("PP", "0,16,48").split(",")]
PHIS = [int(v) for v in os.environ.get("PHIS", "0,45,90,135,180,225,270,315").split(",")]
OFFS = [int(v) for v in os.environ.get("OFFS", "-500,-250,0,250,500").split(",")]
V = int(os.environ.get("V", "350000"))
DIST = int(os.environ.get("DIST", "1500"))
SECS = float(os.environ.get("SECS", "1.2"))
PING = int(os.environ.get("PING", "500000"))
CARS, SZ, REC, FC = 0x8009B0A4, 0x18C, 0x80098950, 0x800970D8


def setw(s, a, v):
    for k, b in enumerate((v & 0xFFFFFFFF).to_bytes(4, "little")):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def pick_target(s):
    raw = s.ram(REC, 0x50 * 22)
    for i in range(21, -1, -1):
        st, m = raw[0x50 * i + 1], raw[0x50 * i + 0x10] & 7
        if st and 2 <= m <= 4 and raw[0x50 * i] == i:
            return i + 1
    return None


def speed(s, k):
    vx, vy, vz = (int.from_bytes(s.ram(CARS + SZ * k + 0x40 + 4 * j, 4), "little", signed=True) for j in range(3))
    return math.hypot(vx, vz)


def log_tail(s, pos):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    if not logs:
        return "", pos
    f = open(logs[-1], "rb"); f.seek(pos); t = f.read(); f.close()
    return t.decode(errors="replace"), pos + len(t)


def run(s):
    setw(s, 0x8009681C, 1)                                    # INVINCIBILITY (the player never wrecks across the grid)
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    x0, y0, z0, h0, _ = s.car(0)
    s.record("start", detail="%s player (%d, %d, %d) heading %.0f deg" % (CITY, x0, y0, z0, math.degrees(h0)))
    _, pos = log_tail(s, 0)
    res = {}
    seq = 1
    for pp in PPS:
        setw(s, 0x800937F8, pp)
        for phi in PHIS:
            for off in OFFS:
                s._write_pose(x0, y0, z0, h0); time.sleep(0.5)
                s._release_pose(); time.sleep(0.25)
                k = pick_target(s)
                if not k:
                    s.record("trial", ok=False, detail="no traffic car"); continue
                _, pos = log_tail(s, pos)
                open(CMD, "w").write("%d %d %d %d %d %d" % (seq, k, DIST, off, phi, V))
                txt, t = "", time.time()
                while time.time() - t < 6.0 and ("C278R %d " % seq) not in txt:
                    time.sleep(0.2)
                    more, pos = log_tail(s, pos); txt += more
                m = re.search(r"C278R %d target top (\d+) player dv (\d+) first (\d+)" % seq, txt)
                seq += 1
                top, pdv, first = (int(m.group(1)), int(m.group(2)), int(m.group(3))) if m else (-1, -1, -1)
                res[(pp, phi, off)] = (first > 0, top, pdv, first)
                s.record("trial", detail="PP %d phi %3d off %4d car %d: first contact +%d, target top %d, player dv %d"
                         % (pp, phi, off, k, first, top, pdv))
    setw(s, 0x800937F8, 0)
    base = {c[1:]: r for c, r in res.items() if c[0] == 0 and r[0]}
    for pp in PPS:
        if not pp:
            continue
        cells = {c[1:]: r for c, r in res.items() if c[0] == pp}
        touched = {c: r for c, r in cells.items() if r[0]}
        # a ping = the target flies off much faster than the same Driver 1 touch (or than PING when the baseline missed)
        weak = sorted((c, r[1], base[c][1] if c in base else None) for c, r in touched.items()
                      if r[1] < max(PING, 2.5 * (base[c][1] if c in base else 0)))
        tops = sorted(r[1] for r in touched.values())
        s.record("summary PP %d" % pp, detail="%d cells, %d touched, target top p10 %d p50 %d; weak %s; no contact %s" % (
            len(cells), len(touched), tops[len(tops) // 10] if tops else -1, tops[len(tops) // 2] if tops else -1, weak,
            sorted(c for c, r in cells.items() if not r[0])))
        s.check("PP %d: every touch pings (target >= max(PING, 2.5 x Driver 1's))" % pp, touched and not weak, str(weak))
    s.check("alive", s.alive())
