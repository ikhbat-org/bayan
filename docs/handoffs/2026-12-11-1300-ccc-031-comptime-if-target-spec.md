# Brief (ccc): spec 031 — `comptime if` on the target (spec draft only)

Status: open
Release: 0.5.3 or later (owner 2026-12-11: `@link os:` first, then `comptime if`)
Sources: owner decision 2026-12-11 (`@link os:` then `comptime if`); Lawh ask on `~/Developer/ikhbat.org/coordination.md` (per-OS key convention)

**Branch:** `docs/031-comptime-if-target`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
Write the spec (WHAT, no implementation) for the first slice of `comptime if`: branching on the build target, as
`docs/bayan-spec.md` §12.4 l.1714 already promises (`comptime if target.os is .windows { … }` replaces `#if`; all
branches are type-checked for all targets). Owner decision 2026-12-11: `@link(..., os:)` (§18, l.2566) ships first
(done, on `dev`); `comptime if` is "the later general mechanism" and is queued as separate spec work. Consumer: Lawh
keeps an AppKit backend beside a Linux one in `kit.platform` and today needs `@link(os:)` per block (the cross-repo
board is not in this repo; take the need from §18 and this brief).

The slice: `comptime if` whose condition reads only target constants (`target.os`, `target.arch`, and whatever §12
already names; check `Target.os` in `src/` for the spelling the compiler exposes today, e.g. `grep -rn 'Target.os' src/driver/*.test.byn`),
at statement level and at declaration (item) level, with `else if` / `else`. General comptime evaluation (§12, spec 023
row 21: `comptime { }`, `comptime for`, reflection, step budgets) stays out of scope; say so.

## How
1. Read `AGENTS.md`, `docs/bayan-spec.md` §12 (l.1690–1740), §18 (`@link`, l.2540–2600), §2.4, Appendix A (settled
   decisions: do not re-propose them), `docs/specs/023-spec-catch-up/023-spec.md` row 21, and one existing spec as the
   format model: `docs/specs/030-generators/030-spec.md`.
2. Write `docs/specs/031-comptime-if-target/031-spec.md` with: Status `draft`; Context; numbered requirements R1…
   (each testable: syntax accepted where, what a non-taken branch still checks — §12.4 says all branches type-check for
   all targets, so state how a branch naming an `extern c` block with `@link(framework:)` behaves on Linux — what is
   emitted and linked, how `@link(os:)` relates (redundant inside a target branch? both allowed?), interaction with
   `uses` effects, the formatter, the LSP, `bayan test` on each target, cross-compilation `--target`);
   diagnostics needed (describe them; codes are assigned at implementation, range 2000–3999 or 5000–5999 per
   `AGENTS.md`); `## Law candidates` if one fits (e.g. "for every target, a program's emitted C contains no code from a
   branch whose condition is false for that target"); `## Open questions` for every real choice, each with 2–3
   options, examples in Bayān syntax (type-first locals, no `fn`, names like Aisha/Bilal, "Salam, world!"), and the
   most conservative option marked. Do not frame Bayān by comparison to C# (owner rule).
3. Add a `docs/bayan-questions.md` entry only if a spec gap outside 031 turns up. Add one progress-log entry in
   `docs/bayan-progress-log.md`. No source changes.
4. Check: `bash scripts/ci/docs-check.sh` if it exists (stale status tags are refused; VERSION is 0.5.x). Commit
   (`docs(031): …`, no AI attribution), push the branch.

## Report (last message)
The spec path, the R# list in one line each, the open questions with their options, and anything unclear.
