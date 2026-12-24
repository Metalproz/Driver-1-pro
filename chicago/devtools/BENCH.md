# Fast tests and the bench (workers only)

**Fast runner:** put `RUNNER_FAST=1 RUNNER_STATES=1` in front of any `python -m runner run ...`.
- (Always on: the package comes from a cache, ~1 s instead of ~110 s, log `devtest/_cache/pkg/log.txt`; `RUNNER_PKGCACHE=0` builds it.)
- `=1` safe: boot, menus and loading run in turbo until the first level is there; the test itself at normal speed.
- `=2` the whole test in turbo. Tests about pictures as presented, sound or host time are held at 1, start-up and pacing tests run without it (`runner/fast.py`: NORMAL, OFF).
- `RUNNER_STATES=1` with either: skip most of the boot with a cached state.
- Inside a test, `with s.fast():` marks a stretch that only waits. While turbo is on, `time.time()` / `time.sleep()` count game time.
- Off (default) = nothing changes. **Never use it for:** speed / FPS / lag, frame pacing, freeze and stall detection, sound timing, series of presented pictures, boot and menu bugs.

**Bench:** a game that stays loaded.
```
python bench.py open --build devtest/infraNNN/build_x --port 45NN CHI_MYSWITCH=1     (takes a game slot; closes itself after 3 idle min)
python bench.py go havana-night            python bench.py go chase-chicago          python bench.py go m16
python bench.py go rio 95054 -158999 90 cops damage=2000       python bench.py go D:/.../dev/dumps/2026...   (a user snapshot: read only)
python bench.py poke 0x80097708=0x1000     python bench.py read 0x800970D8:4         python bench.py shot name
python bench.py run 300 "60:cross 30:cross+left"                python bench.py save near_the_bug ; python bench.py load near_the_bug
python bench.py ab CHI_MYSWITCH=1 --at chase-chicago --frames 900 --shots 200,400,600
python bench.py test c190_replay CITY=rio  python bench.py close                     python bench.py names
```
- One game process = one start (a city, an arena, a mission, on foot): states that begin there (chase, spots, your own `save`s) come back in
  ~0.3 s; `go` to another start restarts the game by itself (~20 s). The plugins keep level data outside the states, so two starts are never mixed.
- States belong to one exe + package + settings + switches; another build makes its own. A user snapshot folder is only read (position, city, damage, cheats).
- `ab` / `set` restart the game (switches are read once at start) and load the SAME state with the switch off and on. A switch that acts while a level loads needs `ab ... --fresh` (each side starts the level itself).
- `ab`: "all equal" means equal. A small difference of car 0 only is NOT proof: with a switch that does nothing, Chicago (day, night, chase) and
  mission 7 still differed between two processes (first at frame 177-318, a few units), Miami, Rio and Havana were equal. Then read the `control`
  line, and compare inside one process (`load`, `poke`, `run`, `repeat 3`: identical every time in 10 of 10).
- Also: two different builds cannot share a state. A switch that
  changes the plugins' memory blocks cannot either: `ab` then says NOT THE SAME STATE and compares two own starts (pictures only).
  A switch that also changes the package costs one package build (~110 s) the first time.
- The final proof of a fix is still one normal run: no RUNNER_FAST, no state.

## gates.py: the standard probe gates with one command
```
python gates.py --build devtest/infraNNN/build_x --entry devtest/infraNNN/probeNN_entry.json            the full set
python gates.py ... --quick                 4 jobs that catch a broken build     python gates.py ... --only c904,c190     python gates.py --list
python gates.py ... --extra my_tests.txt    the probe's own tests, one per line: LABEL TEST [K=V ...] (TEST = runner test or .py path)
python gates.py ... --set CHI_X=0           the same gates with a switch changed (does the gate notice?)
```
- One game slot per job, as many jobs at once as slot.py allows, each lane with its own copy (devtest/infra411/run0-2) and port (4511 / 4711 / 4811).
- PASS = first time, no failed check, no dump, no FATAL / PRIM OVER / C117 / unknown command in game.log. A FAIL runs once more, both results are shown.
- A PASS is remembered for exe + build files + package + environment + test files; `--again` ignores that. LOAD = the PC was too busy, not a PASS.
- A test file that does not load fails before it takes a slot. Slot files, crash states and results: devtest/infra411/{corpus,out,results.json}: keep that folder.
