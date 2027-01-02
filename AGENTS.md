# Bayan — agent instructions

Keep under 5 KB, rules only (reasons/history go to linked docs).

## Where things are

Search large docs (`docs/bayan-spec.md` ~360 KB, `work/todo.md`) with `semble` (`content: "docs"`) or `rg`; read only relevant sections.

- Source of truth: `docs/bayan-spec.md` (Appendix A lists settled decisions; do not re-propose them). Spec gaps go to `docs/bayan-questions.md` with the most conservative option implemented meanwhile (answered: `docs/decisions/2026-11-14-004-answered-questions.md`). Items tagged `(not in 0.x)` or spec-only in docs are not implemented; do not use them.
- Plans & layout: `docs/bayan-milestones.md`, `docs/bayan-roadmap.md`, `docs/decisions/`, `docs/bayan-library-tiers.md`, `docs/bayan-contributing.md`, `docs/bayan-dev-process.md`. `docs/export/` is generated—never hand-edit it; regenerate instead.
- Protected docs: `docs/bayan-grammar.md` and `docs/manifesto/bayan-manifesto.md` require explicit owner approval before editing and must be verified against the language at each release (`cut.sh` enforces this).
- Traps to know first: `docs/lessons/for-ai.md` (short, read whole; additions follow its capped rules).

## Code

- Self-hosted compiler in `src/` (driver, lexer, parser, semantics, emitter, sabk), built from C seed `bootstrap/bayan.c` with C11 or zig. No parser generators. C# compiler is gone (tag `csharp-final`); `dotnet` runs only in weekly ddc and the VS extension build.
- Lexer operates on UTF-8 bytes; tokens are structs; positions are byte offsets (`TextSpan`).
- Omit redundant `in` parameter modifier in new code (spec §10).
- Formatting & fixes: `bayan format [--check] [--input-forms] <path>` rewrites input forms and `package.byn` style; `bayan fix [<path>...]` applies style-lint fixes without formatting.
- JSON output: `--diagnostics json` on `check`/`build`/`run`/`test`/`dist`; `--json` on `test` (JSON report) and `lex`.
- Diagnostics `BYN####`: first digit 0 project, 1 syntax, 2 names/types, 3 values, 4 control flow/failure, 5 naming, 6 effects/concurrency, 7 states/contracts, 8 trust/C, 9 compiler/target; `x8xx` old spelling, `x9xx` lint. Allocate IDs with `alloc-id.sh diag --group NNN`.
- Before writing a walk, watcher, cache, child-process capture, or input recursion, read *Rules* in `docs/memory-leaks.md` (its *Release gate* must pass before any release).
- Scripts: search existing scripts first (`semble`) and extend with a flag. New scripts are parameterized Bayān programs in `tools/<area>/` printing counts and exceptions only (failed case names, first differing line); full logs go to `tmp/`.
- Spec 010 work lands only via `scripts/selfhost/land.sh`. Port, do not invent: no fallbacks for unported siblings; expected lines come from `csharp-final`, never hand-typed (`docs/decisions/2026-10-28-001-spec-010-landing-gate-and-lessons.md`, `docs/decisions/2026-11-02-002-tooling-port-rules.md`).

## Tests

- Run only affected selectors: `bayan test tests/cases --only '<kind>/<class>/'` (`BAYAN_UPDATE=1` rewrites expected files). New diagnostics require a `diag/` case; new runtime features require a `run/` case.
- Full suite: `bash scripts/test.sh` (`--only <part>` for one), never on `mb1`.
- **No heavy runs on `mb1` (working machine):** no test suites, golden runs, mutation runs, `pre-push.sh`, or size/stress probes. Run only single small fixed cases with `BAYAN_MAX_MEMORY=512M` (never input/loop-sized probes: a leak once hit 71.5 GB and froze it; macOS has no `ulimit -v`). Exceptions require owner approval.
- Heavy/Windows/mutation runs go to `wp1` or `wlt1` (Linux: Debian WSL on `wp1`), capped via `systemd-run --user --scope -p MemoryMax=4G <cmd>` for one program and `MemoryMax=12G` with `--jobs 8` for `scripts/test.sh` (`4G` OOMs). `git config bayan.prepushHost wp1` must be set on `mb1`.

## Sessions & coordination

- Start at `work/status/current.md`; scratch goes in `tmp/` (gitignored).
- Before merging or ending: add `docs/progress-log.d/<date>-<slug>.md` and (if user-visible) `changelog.d/<date>-<slug>.md` (`section: Added|Changed|Fixed|Removed`); never edit `CHANGELOG.md` or `docs/bayan-progress-log.md` directly. Put unfinished handoffs under `## Handoff` in `work/status/current.md` (<40 lines, remove when done) and unfixed items in `work/todo.md`.
- Dependency direction: bayan → lawh → midad; never edit another repo's files (they move their own Bayān pins). Do not read `~/Developer/ikhbat.org/coordination.md` at session start; follow `.agents/skills/board/SKILL.md` after a merge/release, before an ask to another repo, or when mentioned.
