"""Exploration: the High Scores screens (Infrastructure #9 helper). SEQ = space separated presses, screenshot after each."""
import os, time
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.press("triangle"); time.sleep(2)
    for _ in range(7):
        s.press("right", gap=0.8)
    for k, b in enumerate(os.environ.get("SEQ", "cross down down cross").split()):
        if b.startswith("wait"):
            time.sleep(float(b[4:])); continue
        s.press(b, gap=1.5)
        s.screenshot("s%02d_%s" % (k, b))
    s.record("words", detail="type %#x row %d count %d" % (s.word(0x801CECB8), s.word(0x801CEC5C), s.word(0x801D2F28)))
    s.check("alive", s.alive())
