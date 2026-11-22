"""C204 (f) SPU survey (Infrastructure #30): Take a Ride CITY (NIGHT=1: night), drive a little, then dump the whole SPU
RAM (512 KB, spu_ram) to <run>/spu.bin and record: zero runs >= 1 KB (free candidates), the reverb work area (spu_status),
the voices' sample start addresses (spu_voices), and the plugin's SPU placement log lines. Offline analysis only; no
checks besides alive."""
import json, os, time

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); time.sleep(2.0)
    s.drive(6.0)
    s.record("bank bases", detail=" ".join("%d:%05X" % (b, s.word(0x800BD484 + 4 * b)) for b in range(8)))
    st = s.d.cmd("spu_status")
    s.record("spu_status", detail=json.dumps(st)[:600])
    v = s.d.cmd("spu_voices")
    starts = sorted({x.get("start") for x in (v.get("voices", []) if isinstance(v, dict) else []) if x.get("start")})
    s.record("voice starts", detail=" ".join(starts)[:600])
    data = bytearray()
    for a in range(0, 0x80000, 4096):
        r = s.d.cmd("spu_ram", addr=a, len=4096)
        data += bytes.fromhex(r.get("hex", "")) if isinstance(r, dict) else b""
    (s.dir / "spu.bin").write_bytes(bytes(data))
    runs, i, n = [], 0, len(data)
    while i < n:
        if data[i:i + 16] == b"\0" * 16:
            j = i
            while j < n and data[j:j + 16] == b"\0" * 16:
                j += 16
            if j - i >= 1024:
                runs.append((i, j - i))
            i = j
        else:
            i += 16
    s.record("zero runs", detail="%d bytes dumped; %s" % (len(data), ", ".join("0x%05X+%d" % r for r in runs)[:900]),
             runs=runs)
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=lambda p: p.stat().st_mtime)
    src = logs[-1] if logs else s.copy_dir / "run.log"
    lines = [l.strip() for l in open(src, errors="replace") if any(k in l for k in ("SPU", "spu", "bank", "tail", "car_sfx", "SNDB", "siren"))]
    for l in lines[-25:]:
        s.record("log", detail=l[:300])
    s.check("alive", s.alive())
