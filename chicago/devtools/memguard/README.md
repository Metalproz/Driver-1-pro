# memguard (#286): ownership map + shadow write guard (TEST ONLY, never in a probe)

Work folder `MG_DIR` (default devtest/infra286): `bin/` = FRONTEND / MCARD / IVIEW / CRED.BIN from the disc, `guard/`, `mg/`.
`MG_EXE` = patched exe, `MG_PKG` = probe package, `MG_GEN` = its generated/ folder.

1. `scan.py` (refs.json) -> `patchmap.py` (patch runs, Driver 1 references into caves) -> `lits.py` -> `mkmap.py` (guard/objects.txt)
   -> `mkmemmap.py` (memmap.csv). `tables.py` = project RAM tables with REAL extents vs every project word (C721 / C758 class):
   run it before an exe window (`EXE=<new exe>`); the only known hits are G754 / W754 / G679 in SHD.
2. Private build: copy psxrecomp/runtime, `apply_guard.py <copy>` + `apply_vram.py <copy>` (copy memguard.c), build with
   `-O2 -gline-tables-only -DPSX_MEMGUARD` (no LTO). Env: `PSX_MEMGUARD=objects.txt PSX_MEMGUARD_OUT=<table>`;
   `PSX_MEMGUARD_PLANT=<frame>` = proof (2 planted violations).
3. `sumguard.py TABLE..` (violations against the current map), `region.py` (above mallocptr, overlays not resident, DTM / tape / stack /
   IRQ stack), `caps.py`, `growth.py D1 D2`, `vram.py` (host VRAM rects overwritten later by the guest). `tour.py` = the runner test.
