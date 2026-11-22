"""C265 (#64) probe: Driver 1's flag words on the main menu, during the attract demo, after it, and in a Take a Ride level."""
import sys, time, os
sys.path.insert(0, "D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools")
from runner.session import Session
W = [0x80096844, 0x80096870, 0x80096784, 0x80096874, 0x80096894, 0x80096898, 0x800967E8, 0x80096F80, 0x80097074, 0x8009D8E4]
s = Session("c265_flags", day=os.environ["DAY44"], night=os.environ["NIGHT44"], copy="infra64c", port=4467, build="build-wip")
def show(t):
    print("%-10s scr %d mark %08X ingame %d %s" % (t, s.word(0x801CDE5C), s.word(0x800932C8), s.in_level(),
          " ".join("%X=%X" % (a & 0xFFFF, s.word(a)) for a in W)), flush=True)
with s:
    s.fe_press("triangle"); time.sleep(2)
    s.poke32(0x8009D8E4, 1)
    show("menu")
    t = time.time()
    while time.time() - t < 60 and s.word(0x801CDE5C) == 1 and not s.in_level():
        time.sleep(0.5)
    show("left menu")
    time.sleep(8); show("demo")
    s.fe_press("start"); time.sleep(4); show("after")
    time.sleep(4); show("after2")
    s.fe_press("triangle"); time.sleep(2); show("after3")
