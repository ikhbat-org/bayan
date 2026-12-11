# Brief (ccc): release the `List`/`Map` storage list-drop missed (Q1380 leftovers other than `StrBuf`)

Status: open
Release: unscheduled
Sources: board lines 18 and 29 (Lawh heap, Midad per-frame RSS, `~/Developer/ikhbat.org/coordination.md`); list-drop
landing `c55a83fa03` (plan `docs/plans/` list-drop entry, brief `docs/handoffs/2026-12-11-2054-ccc-list-drop.md`);
Q1229 (answered), Q1380 (`docs/bayan-questions.md`).

**Branch:** `feat/drop-leftovers`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
`c55a83fa03` releases `List` and `Map` storage held by locals and struct fields at scope end, on move and on
reassignment. Midad still grows ~1.2 KB per frame (46 MB at 4,000 frames, 60 MB at 16,000). The remaining leaks named at
landing, all of which this branch covers:
1. optionals, unions (enum payloads) and tuples that hold a `List`/`Map` (directly or through a struct);
2. temporaries: a call result holding a list that is never bound (`f().count`, `g(h())` by value, discarded results);
3. `m[k] = v` and `xs[i] = v`: the old element value when it holds a list;
4. generator locals and `scope { }` body locals.

**Out of scope:** `StrBuf` (Q1380 proper; the owner decides between a borrowing and a consuming `finish()`, see
`docs/handoffs/2026-12-11-owner-decisions-pending.md` §5). Do not release a `StrBuf` or anything only a `StrBuf` holds.

## How
1. Read `AGENTS.md`, spec §3.11 and §9.3, `docs/memory-leaks.md`, the list-drop plan and its emitter changes
   (`git log --first-parent -1 c55a83fa03`, then `git diff c55a83fa03^1 c55a83fa03 -- src/`), Q745 in
   `docs/decisions/2026-11-14-004-answered-questions.md`.
2. Write a short plan first as `docs/plans/2026-12-12-NNN-drop-leftovers.md` (next number): for each of the four kinds,
   where the value changes owner and whether the emitter drops, skips or zeroes it. Reuse list-drop's drop printer and
   moved-from zeroing; do not add a second mechanism.
3. Build it in `src/emitter/` (and `src/semantics/` only if a fact the emitter needs is missing). Values from a
   non-freeing allocator (arena) must keep working.
4. Tests:
   - a `run/` case per kind that shows the process does not grow (same machinery list-drop's cases use), and a `run/`
     case per kind that would double free if a move were missed, run under `--mode debug` (ownership checker).
   - expected output only from the compiler (`BAYAN_UPDATE=1 bayan test tests/cases --only '<kind>/<class>/'`), never
     typed by hand. Regenerate emit-c goldens and `emit/run-c.sha256`; `tests/cases/DIVERGENCES.tsv` rows for frozen
     goldens that change (`scripts/ci/freeze-check.sh`, then `--write`).
   - break-check: remove the new drop for one kind (change the file's length), see its case fail, restore.
5. Docs: `docs/memory-leaks.md` rows, Q1380 entry narrowed to `StrBuf` only, progress log, `CHANGELOG.md` Unreleased.
   Regenerate `bootstrap/bayan.c` as its own commit (`bash scripts/ci/bootstrap-check.sh`).
6. Commits split: source / test inputs / expected output (message names the cause sha) / docs / bootstrap. Conventional
   prefixes, no AI attribution. Run the selectors you touched, `src/emitter` test blocks, and
   `bash scripts/test.sh --only scripts`; the full suite runs on our side after collect.

## Report (last message)
The plan path, the table (kind → drop/skip/zero), files changed, test counts per selector, max RSS before/after for one
program per kind (Linux `/usr/bin/time -v`), break-check result, anything left open.
