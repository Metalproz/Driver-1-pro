"""C268 U1: copy Driver 2's MISSIONS.BLK from the player's registered D2 disc to chicago/work/u2_missions.blk (git-ignored;
disc-derived, never committed) for the offline core tests (build.sh). Prints the path."""
import hashlib, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import inputs, psxiso  # noqa: E402
MD5 = "91e5f17917a1e94c46f6733342b42bda"
out = os.path.join(os.path.dirname(HERE), "work", "u2_missions.blk")
if not (os.path.exists(out) and hashlib.md5(open(out, "rb").read()).hexdigest() == MD5):
    img = inputs.disc_path("d2_disc1", required=False) or inputs.disc_path("d2_disc2", required=False)
    if not img:
        sys.exit("no Driver 2 disc registered (inputs.py register IMAGE.cue)")
    with psxiso.Disc(img) as d:
        data = d.get("DRIVER2/MISSIONS/MISSIONS.BLK")
    if hashlib.md5(data).hexdigest() != MD5:
        sys.exit("MISSIONS.BLK differs from Driver 2 USA v1.1")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "wb").write(data)
print(out)
