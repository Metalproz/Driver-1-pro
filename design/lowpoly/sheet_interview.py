import sys, os; sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from make_interview import *
from PIL import Image, ImageDraw
import render_cars as rc
rc.W, rc.H = 280, 150
class T: idx = {}; palette = lambda s, a, b: None
t = T(); ents = cm.car_entries(LEVS["d1_IVIEW"]); W = 280
im = Image.new("RGB", (4 * W + 40, 2 * 172 + 10), (40, 42, 50)); d = ImageDraw.Draw(im)
for r, e in enumerate((6, 8)):
    V, P = cm.decode(ents[e]["clean"]); vt, polys, nb = build(np.array(V, float), P); lo = lg.write_blob(vt, polys)
    d.text((8, r * 172 + 4), "Interview e%02d  high v%d p%d (flat shaded: its texture pages are not in the level) | slim low v%d p%d" % (e, len(V), len(P), len(vt.pts), len(polys)), fill=(235, 235, 235))
    for k, blob in enumerate((ents[e]["clean"], lo)):
        for j, (yw, pt) in enumerate(((90, 4), (38, 16))):
            img, info = rc.render(blob, t, yaw=yw, pitch=pt); im.paste(rc.compose(img, info), (8 + (k * 2 + j) * (W + 8), r * 172 + 20))
im.save("out/lowpoly/C227_interview_e06_e08.png")
