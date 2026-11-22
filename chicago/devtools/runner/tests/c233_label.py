"""C233 (Infrastructure #55 07.11., user review of probe 43): the Interview car group is called "Interview", not
"Interview (beta)". Take a Ride -> Interview (opens on the car groups, needs car packs) -> the guest memory written by the
plugin's menu tables holds "Interview" and no "Interview (beta)"; one screenshot of the group screen.
CHI_C233=0 (runtime) = the old label: then the check expects "Interview (beta)"."""
import os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c213_menu import SESSION   # same package env (newest probe + C206 + car packs)


def _find(s, needle):
    hits = []
    for base, size in ((0x80000000, 0x200000), (0x9F000000, 0xA0000)):
        for a in range(base, base + size, 0x10000):
            b = s.d.ram(a, 0x10000)
            k = b.find(needle)
            while k >= 0 and len(hits) < 8:
                hits.append(a + k)
                k = b.find(needle, k + 1)
    return hits


def run(s):
    old = os.environ.get("CHI_C233") == "0"
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.fe_press(b)
    time.sleep(1.5)
    for _ in range(5):                                   # page 1: Miami, SF, LA, NY, Newtown, Interview
        s.fe_press("down", gap=0.6)
    s.fe_press("cross"); time.sleep(4)
    s.screenshot("interview_groups")
    beta = _find(s, b"Interview (beta)\0")
    plain = _find(s, b"Interview\0")
    s.record("labels", detail="'Interview (beta)' at %s, 'Interview' at %s" % ([hex(a) for a in beta], [hex(a) for a in plain]))
    if old:
        s.check("old label (CHI_C233=0)", bool(beta), "%d hits" % len(beta))
    else:
        s.check("no 'Interview (beta)'", not beta, "%d hits" % len(beta))
        s.check("'Interview' written", bool(plain), "%d hits" % len(plain))
