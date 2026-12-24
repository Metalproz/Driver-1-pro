"""summ.py GAMELOG [M]: per chase (split at 'route built') : frames, route reached, lat/dev/lag, tilt beyond D2, set-backs, stuck, hits, events."""
import re,sys
segs=[];cur=None
for l in open(sys.argv[1],encoding="latin1"):
    if "driver.chicago:" not in l: continue
    m=re.search(r"route built: CUT(\d+) sub (\d+) from sim frame (\d+), (\d+) frames",l)
    if m:
        if cur and not cur["r"] and cur["k"]==(int(m[1]),int(m[2])): continue
        cur=dict(k=(int(m[1]),int(m[2])),n=int(m[4]),r=[],up={},ev=[]);segs.append(cur);continue
    if not cur: continue
    m=re.search(r"U2 C386 f(\d+) car \d+ route (\d+)\.\d+ D2 now (-?\d+) lag (-?\d+) lat (-?\d+) dev (-?\d+) v (-?\d+) vt (-?\d+) wa (-?\d+) thr (-?\d+)",l)
    if m:
        v=tuple(map(int,m.groups()))
        if cur["r"] and v[0]<cur["r"][-1][0]: cur=dict(k=cur["k"],n=cur["n"],r=[],up={},ev=[]);segs.append(cur)
        cur["r"].append(v);continue
    m=re.search(r"C443L f(\d+) r (\d+) lat (-?\d+) car (-?\d+) (-?\d+) (-?\d+) rt (-?\d+) (-?\d+) (-?\d+) up (-?\d+)",l)
    if m: cur["up"][int(m[1])]=tuple(map(int,m.groups()));continue
    if re.search(r"set back onto|stuck \(|reversing \(try|K-turn| hit \(\+|summary|contact|failed|complete",l): cur["ev"].append(l.split("driver.chicago:")[1].strip())
for c in segs:
    r=c["r"]
    if not r: print(c["k"],"no frames");continue
    ev=c["ev"]
    sb=[e for e in ev if "set back onto" in e];st=[e for e in ev if "stuck (" in e or "reversing (try" in e or "K-turn" in e];h=[e for e in ev if " hit (+" in e and "player" not in e]
    lats=[x[4] for x in r]
    up=[(f,u[9],u[1]) for f,u in sorted(c["up"].items()) if u[9]<2900]
    s=[e for e in ev if "C443" in e and "summary" in e]
    b=re.search(r"beyond Driver 2's own tilt (\d+)",s[-1]) if s else None
    print("M%d sub %d: route %d frames, reached %d in %d frames (f%d-%d) | lat avg %d max %d | dev max %d | lag max %d end %d | hits %d (max +%s) | SET-BACKS %d | rescues %d | up<2900 %d | beyond D2 %s"%(*c["k"],c["n"],r[-1][1],len(r),r[0][0],r[-1][0],sum(lats)/len(lats),max(lats),max(x[5] for x in r),max(x[3] for x in r),r[-1][3],len(h),max([int(re.search(r"\+(\d+)",e)[1]) for e in h] or [0]),len(sb),len(st),len(up),b[1] if b else "?"))
    for e in sb+st: print("     ",e[:170])
    # episodes with lat>600 or tilt
    ep=[];
    for x in r:
        u=c["up"].get(x[0]);bad=x[4]>600 or (u and u[9]<2900)
        if bad:
            if ep and x[0]-ep[-1][1]<=15: ep[-1][1]=x[0];ep[-1][3]=x[1];ep[-1][4]=max(ep[-1][4],x[4]);ep[-1][5]=min(ep[-1][5],u[9] if u else 9999)
            else: ep.append([x[0],x[0],x[1],x[1],x[4],u[9] if u else 9999,x[6]])
    for e in ep: print("      off/tilt f%d-%d route %d-%d lat max %d up min %d v0 %d"%tuple(e))
