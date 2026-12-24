"""gates C901 (Rio) in one process: i408_c901's chase (Survival Rio, 22 cops, SECS of game time in turbo), then its crash state loaded 3 x at normal speed."""
import os
os.environ["CITY"] = "rio"; os.environ["MODE"] = "chase"
import i408_c901 as C
SESSION = C.SESSION
def run(s):
    with s.fast(): C.chase(s)
    s.release()
    if s.p.poll() is None: C.M.start = lambda s: None; C.state(s)
