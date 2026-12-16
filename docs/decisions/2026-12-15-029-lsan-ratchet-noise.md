# 029 — LSan ratchet: why it keeps failing, and the fix
Status: resolved: (e)+(b) implemented, (f) already active, (a) per-PR run left open
Date: 2026-12-15
Release: unscheduled (planned 0.5.6)
Sources: release dry runs 49496847035 and 49513038235 (leak-check job logs); wp1 drift runs at dev fb902facff (`tmp/memsafe/drift/`); Neon (neon-think2, two rounds, 2026-12-15); `scripts/hardening/lsan-ratchet.tsv`; `work/todo.md` (LOW, PR #21 leak-check, 2026-12-14)

## Question
The `leak-check` release job failed on four release dry runs in four days, and each time rows were raised. Dry run
49513038235 (dev fb902facff) was over on 10 rows: 8 by 16–80 B (`channel-map-arena-reset` 218 → 282,
`l072-order-ref-slot-rehash` 208 → 272, `list-remove-owned` 96 → 128, …) and two memory-limit cases
(`memory-limit-env-over-baked_main`, `memory-set-limit-off`) at 210,763,792 B against 152,043,536 B one run earlier.

## Measured (wp1, dev fb902facff, one driver, golden `run/`, four runs)
- Same build, same host: identical. Two runs with today's options: 0 of 623 keys differ. Two with
  `use_stacks=0:use_registers=0`: 0 differ. Run to run on one host is not the noise.
- The two option sets differ on 30 keys by +5 to +630 B (total +3,182 B). On 5 of the 7 small rows CI flagged, CI's
  number equals wp1 with `use_stacks=0:use_registers=0`: rows seeded on wp1 do not match the CI runner.
- The memory-limit cases gave 210,763,792 B in all four wp1 runs, but CI gave 152,043,536 B at 2789a6e600 and
  210,763,792 B at fb902facff with no compiler, runtime, library or test change between: on CI they vary.
- `leak-check` runs only in `release.yml`. No PR or dev merge runs it, so leak changes pile up until a release.

## Options
- (a) Run the leak check on every PR into dev (golden `run/` took ~2 min on wp1 at `--jobs 4`; the CI job also builds
  the driver). A row change shows up in the PR that causes it and is updated there.
- (b) Record rows only from the CI runner (the job uploads the measured table as an artifact; never seed on wp1).
- (c) `use_stacks=0:use_registers=0`: wp1 agrees with CI more often; risk: parked fibers at exit add bytes
  (`mutex-store-survives-fiber` 348 → 967).
- (d) A 64 B tolerance per row.
- (e) Leave the two memory-limit stress cases out of the ratchet (`# skip <key>` lines).
- (f) A case with no row must leak 0 bytes (already the rule).
- (g) Keep raising rows (what was done four times).

Neon's final pick: (a), (f), (e), (b); drop (d) and (c).
My pick: the same, with one guard: if two back-to-back CI runs differ on a normal case, add a tolerance for that key
only.

## Meanwhile
Branch `fix/lsan-rc21-rows` raises the 10 rows to the 49513038235 counts (option g). Superseded once (a)+(b)+(e) land.
