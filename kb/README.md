# Knowledge database (C841)

Permanent, text-only memory of what the project tried, built, measured and deleted. Started by
Infrastructure #356 (09.12.2026) so old builds / test copies / levels / runner reports can be deleted
without losing what they taught us.

## Files
- `facts.jsonl`: one JSON object per line (UTF-8, no BOM, `
` line ends). Git-friendly; never hand-edit
  in a way that breaks one-object-per-line.
- `kb.py`: query + maintenance tool (no dependencies).

## Fact fields
| field | meaning |
|---|---|
| id | unique, stable (`lane-0279`, `chat-polish`, `del-devtest-infra279`, `del-runner-c190_replay`, `del-work-var_m49`, `decision-...`) |
| date | YYYY-MM-DD (first evidence) |
| kind | build, level, experiment, measure, decision, finding, tool |
| lane | `#NNN` for numbered lanes, else a chat/role name (Polish, EXP, QA-1, ...), may be empty |
| crows | C-row ids (`C841`) |
| title / text | short headline / the facts (verdicts, numbers, what a switch did, WORKLOG context) |
| numbers | {name: value} (sizes, run counts, verdict counts, FPS mentioned, ...) |
| hashes | exe / level md5[:8] (the project's 8-hex build id = md5 prefix) |
| switches | CHI_* / PSX_* names involved |
| deleted | [{path, size_mb, when}] what was removed (when = removal date, null = only proposed) |
| refs | where the full story lives (WORKLOG chat name, NOTES/ROADMAP, a kept file) |

## Query
```
python driver_personal/kb/kb.py search c190 replay exact          # ranked AND search, case-insensitive
python driver_personal/kb/kb.py search --crow C781 --kind measure   # filters: --crow --lane --kind --switch, -n, --long
python driver_personal/kb/kb.py lane 279                          # what did lane #279 do (+ what of it was deleted)
python driver_personal/kb/kb.py show del-devtest-infra279         # whole fact (an id prefix works)
python driver_personal/kb/kb.py stats | check                     # overview / schema + duplicate check (exit 1 on errors)
python driver_personal/kb/kb.py add --kind finding --lane 360 --crow C900 --title "..." --text "..."        [--switch CHI_X] [--hash 79690cc3] [--num fps=29.5] [--deleted devtest/infra360=512] [--ref "NOTES 'C900'"]
```
From Python: `import kb; kb.upsert([fact, ...])` replaces facts with the same id and writes atomically.

## Rules
- Facts only: no binaries, no screenshots, no dumps, no disc-derived data (no level bytes, no textures), no big tables.
  Keep a fact under ~4 KB; point to NOTES/ROADMAP/WORKLOG for the long story.
- Before deleting a build / test copy / level / report group, add (or update) its fact: what it was, verdict, numbers,
  exe/level hashes, switches, where documented, and the `deleted` entry with size. Set `when` once it is gone.
- Never delete facts; correct them by upserting the same id. Run `kb.py check` after edits.
- Seed / regeneration script for the 09.12. inventory: `devtest/infra356/tools/seed_kb.py` (lane facts from WORKLOG,
  one fact per cleanup group).
