# Bayan — agent instructions

Loaded into every session: keep it under 5 KB, rules only. Reasons and history go to the linked docs. How to trim: `docs/handoffs/2026-12-23-agents-trim-guide.md`.

## Where things are

These files are large (the spec alone is about 360 KB). Search them (semble with `content: "docs"`, or `rg`) and read only the sections the task touches.

- Source of truth: `docs/bayan-spec.md`; Appendix A lists settled decisions, do not re-propose them. Spec gaps go to `docs/bayan-questions.md`, with the most conservative option implemented meanwhile (answered: `docs/decisions/2026-11-14-004-answered-questions.md`).
- Plans: `docs/bayan-milestones.md`, `docs/bayan-roadmap.md`. Decisions: `docs/decisions/`. Library placement: `docs/bayan-library-tiers.md`.
- Traps to know first: `docs/lessons/for-ai.md` (short, read it whole). Add one only under its rules: capped, re-checked every release.
- Working rules, layout, conventions, pushing: `docs/bayan-contributing.md`; from decision to release: `docs/bayan-dev-process.md`.

## Code

- Bayān is self-hosted: the compiler is `src/` (driver, lexer, parser, semantics, emitter, sabk), built from the C seed `bootstrap/bayan.c` with a C11 compiler or zig. No parser generators. The C# compiler is gone (tag `csharp-final`); `dotnet` runs only in the weekly ddc job and the Visual Studio extension build.
- Lexer works over UTF-8 bytes; tokens are structs; positions are byte offsets (`TextSpan`).
- The `in` parameter modifier is redundant (spec §10): leave it out of new code.
- Diagnostic codes `BYN####`: first digit 0 project, 1 syntax, 2 names and types, 3 values, 4 control flow and failure, 5 naming, 6 effects and concurrency, 7 states and contracts, 8 trust and C, 9 compiler and target; `x8xx` old spelling, `x9xx` lint. Number one with `alloc-id.sh diag --group NNN` (contributing, *Diagnostics*).
- Before writing a walk, watcher, cache, child-process capture or input recursion, read *Rules* in `docs/memory-leaks.md`. Its *Release gate* must pass before any release.
- Scripts: search for an existing one first (semble, `structure-audit.js --scripts`) and extend it with a flag. New ones are parameterized Bayān programs in `tools/<area>/`. They print counts and exceptions only (failed case names, the first differing line); full logs go to `tmp/`.
- Spec 010 work lands only through `scripts/selfhost/land.sh`. Port, do not invent: no fallbacks for unported siblings; expected lines come from the C# reference (`csharp-final`), never typed by hand (`docs/decisions/2026-10-28-001-spec-010-landing-gate-and-lessons.md`). Tooling ports: `docs/decisions/2026-11-02-002-tooling-port-rules.md`.

## Tests

- Run only the selectors a change touches: `bayan test tests/cases --only '<kind>/<class>/'`. `BAYAN_UPDATE=1` before it rewrites expected files. Every new diagnostic needs a `diag/` case, every runtime feature a `run/` case.
- All parts: `bash scripts/test.sh` (`--only <part>` for one), never on mb1.
- **No heavy runs on mb1, the working machine**: no test suites, golden runs, mutation runs, `pre-push.sh`, or size/stress probes. There, run only single small fixed cases with `BAYAN_MAX_MEMORY=512M`, never anything whose size comes from input or a loop count: a leaking probe once reached 71.5 GB and froze it, and macOS has no working `ulimit -v`. Exceptions need the owner's permission.
- Full, Windows and mutation runs go to wp1 or wlt1 (Linux: the Debian WSL on wp1), Linux ones under a cap: `systemd-run --user --scope -p MemoryMax=4G <cmd>` for one program, `MemoryMax=12G` with `--jobs 8` for the whole `scripts/test.sh` (4G gets OOM-killed). `git config bayan.prepushHost wp1` must be set on mb1.

## Sessions

- Scratch goes in `tmp/` (gitignored).
- Read `work/status/current.md` first. Keep working without the owner: never stop to ask for a new session; compaction handles long ones.
- Before ending a session or merging: load the `finish` skill (`.claude/skills/finish/`): progress log, changelog, handoff.
- Each turn rereads the whole context: run independent reads and searches in one turn. Cap output (`git log --oneline -20`, `--stat` before a diff). Search `work/todo.md` and other big files, never read them whole.
- Lawh and Midad depend on Bayān (bayan → lawh → midad); never edit another repo's files. They move their own Bayān pins. Don't read the coordination board at session start: load it with the `board` skill (`.claude/skills/board/`) after a merge or release, before an ask to another repo, or when the user mentions it.
