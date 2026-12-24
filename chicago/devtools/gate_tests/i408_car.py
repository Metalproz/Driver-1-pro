"""#408 C616: slot 2 with car A (Chicago), quit, ride with car B, load the slot, picture, Restart, picture; the car's rows against the state's."""
import glob, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
import i381_slots as I
SESSION = I.SESSION; A = int(os.environ.get("CARA", "0")); B = int(os.environ.get("CARB", "54"))
def rows(s):
    c, v = s.word(0x800A1AB0), s.word(0x8008A6CC); return dict(model=s.ram(c, 256) if c else b"", cos=s.ram(0x800A0E20, 100), wheels=s.ram(0x800A0E60, 32), sound=s.ram(0x800BCA74, 256))
def run(s):
    from city_switch import quit_to_menu, menu_again
    s.menu("take_a_ride/chicago/car=%d" % A); s.wait_world(what="A"); I.inv(s); s.drive(2); s.release(); time.sleep(2); I.slot(s, "save", 2); a = rows(s); s.screenshot("1_A")
    import gate_menu; gate_menu.switch(s, "chicago", "chicago", car=B)
    s.wait_world(what="B"); s.drive(2); s.release(); b = rows(s); s.screenshot("2_B"); s.check("B is another car", b["model"] != a["model"] and b["cos"] != a["cos"], str([k for k in a if a[k] != b[k]]))
    def same(tag):
        r = rows(s); d = [k for k in a if a[k] != r[k]]; s.check(tag + ": the state's car (model, body, wheels, sound rows)", not [k for k in d if k != "sound"], "differ %s" % d)
    m = len(I.log(s)); I.slot(s, "load", 2); time.sleep(1); s.screenshot("3_loaded"); same("loaded"); s.record("log", detail=" | ".join(l[16:140] for l in I.log(s)[m:].splitlines() if "C616" in l or "C157" in l)[:900])
    s.drive(4); s.release(); s.screenshot("4_driven"); s.check("alive", s.alive(3.0)); I.restart(s); time.sleep(2); s.wait_world(what="restart"); s.screenshot("5_restart"); same("restart"); s.drive(3); s.release(); s.screenshot("6_restart_driven"); s.check("alive after the restart", s.alive(3.0))
