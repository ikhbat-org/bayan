# Working on Bayān: rules, stack, layout and conventions

Version: 0.5.11-dev (matches `bayan --version`)

How compiler work is done. The language: `docs/bayan-spec.md`; agent rules: `AGENTS.md`; this file holds only what neither says. Milestones: `docs/bayan-milestones.md`. How a change travels from decision to release, and which machine does what: `docs/bayan-dev-process.md`.

## Ground rules

- The spec (`docs/bayan-spec.md`) is the source of truth; Appendix A holds settled decisions (`AGENTS.md`). Gaps go to `docs/bayan-questions.md`; implement the most conservative option until answered.
- **Checker exemptions (spec 032 R2):** no new checker rule or checker exemption is added because a program needs it; rewrite the program, or open a spec question in `docs/bayan-questions.md` with a counterexample. Bug fixes to existing rules are not affected.
- At the end of every working session write a progress-log fragment `docs/progress-log.d/<date>-<slug>.md`, and for a user-visible change a changelog fragment `changelog.d/<date>-<slug>.md` (first line `section: Added|Changed|Fixed|Removed`, then the bullet). Never edit `CHANGELOG.md` or `docs/bayan-progress-log.md` directly: `scripts/release/cut.sh` folds the fragments in with `scripts/docs/assemble-fragments.sh --write`, and `docs/check.sh` validates their syntax.
- Small, test-backed steps; a milestone must pass its CI acceptance criteria.

## Stack and constraints

Stack and lexer rules are in `AGENTS.md`; beyond them:

- Hand-written lexer; recursive-descent parser with Pratt-style expressions.
- C output is **C11**, compiled by `zig cc` from `PATH` (else `cc`, `clang` or `gcc`) or by `BAYAN_CC` (an absolute path or a command name on PATH; a relative path is refused, exit 4). Defaults: `-std=c11 -fwrapv -ffp-contract=off`; `fast` wraps, `debug`/`safe` check (M4).
- CI targets: Linux x64, macOS arm64, Windows x64.

## Repository layout

Other top-level directories: `bench/`, `dist/`, `editors/`, `scripts/`, `site/`, `suq/`, `work/`.

```
bayan/
  src/                      the compiler in Bayān: lexer, parser, semantics, emitter, sabk, driver
  runtime/                  bayan-rt.h / bayan-rt.c: panic, print, bounds checks, arena, list
    tests/                  the runtime's C tests
  bootstrap/                bayan.c and the runtime, the C that builds the self-hosted compiler
  lib/std/                  the standard library written in Bayān
  tools/                    lex-diff and the Bayān tool scripts
  tests/                    tests both compilers share
    cases/
      lex/        *.byn → *.tokens
      parse/      *.byn → *.ast
      diag/       *.byn → *.diag        (expected diagnostics, exact text)
      run/        *.byn → *.stdout      (+ optional *.exitcode)
                  (and diag-json, emit, manifest, new, out, quality, style, typed)
    parity/
  docs/
    bayan-spec.md
    diagnostics/BYN1005.md …            one file per diagnostic code (`bayan explain`)
  examples/
    hello/main.byn
    tally-lite/…
```

Plan 017 (2026-11-15) moved the tree (last pre-move commit `c31c55b6`); done records keep old paths, `git log --follow` crosses it.

| Before | After |
|---|---|
| `src/Bayan.*/` | `csharp/Bayan.*/` |
| `tests/Bayan.Tests/` | `csharp/tests/Bayan.Tests/` |
| `tests/Bayan.Tests/Selfhost*.cs` | `src/tests/Selfhost*.cs` |
| `src/runtime/` | `runtime/` |
| `tests/native/` | `runtime/tests/` |
| `selfhost/` | `src/` |
| `tests/cases/`, `tests/parity/` | unchanged |

<!-- prose-check: off -->
Spec 019b removed `csharp/`, `src/tests/*.cs`, `Bayan.slnx`, the C# language server and the two C# tools, kept in tag `csharp-final` (`docs/decisions/2026-11-23-011-csharp-archive.md`).
<!-- prose-check: on -->

## Conventions

### Diagnostics

- Every diagnostic: a `BYN####` code, span, message, optional **help** and optional **fix** (replacement text plus span). The scheme is spec §21.1.
- Numbering a new error: pick the kind of mistake (first digit), the topic (second) and the group (third) from `scripts/docs/data/diagnostic-groups.tsv`; when two fit, the construct wins. Then `scripts/agents/alloc-id.sh diag --group NNN --for <note>` gives the lowest free number. Pass `--digit 1` for "no such X", `--digit 2` for "X twice, or in conflict", `--digit 0` for the group's general error. A warning or note goes in `x9xx`, an old or foreign spelling in `x8xx`. A new group needs a revision. `scripts/ci/diagnostic-map.test.sh` checks this.
- Rendered (fixed by the renderer tests in `src/semantics/diag.test.byn` and `src/lexer/diagnostics-t29.test.byn`):

```
error BYN3100: `total` is immutable

  12 │     total += line.price;
     │     ^^^^^ declared with `let` on line 9
     │
  help: declare it with `var` if it should change
     │  9 │     var total = 0;
```

- `docs/diagnostics/BYN####.md` per code (why, example, fix); `bayan explain BYN3100` prints it.

### Golden tests

- One input per case, expected output beside it; `bash scripts/test.sh` runs all.
- Expected files (diffs reviewed like code) and what needs a `diag/` or `run/` case: `AGENTS.md`.
- A commit that changes expected files changes nothing else and names its cause (spec 019 R14, `scripts/ci/golden-commit-check.sh`). Writer auto-commits split themselves by the same rule (`.claude/worker.json` `splitCommand`), and `worker.js land` runs the check before merging (`prelandCommand`).

### C emission

- Names: `byn_<module>_<name>`; struct `T` → `typedef struct byn_<module>_T byn_<module>_T;`.
- `string` → `typedef struct { const uint8_t* ptr; int64_t len; } byn_str;`, literals static arrays.
- `Span<T>` → `{ T* ptr; int64_t len; }`, one instantiation per element type.
- `byn_panic(const char* msg, const char* file, int line)` prints `panic: <msg>` and location, then `abort()`.
- `debug`/`safe`: `__builtin_add_overflow` and friends, panicking on overflow; `fast`: plain arithmetic, `-fwrapv`.
- **Bounds checks in every mode** (spec principle 9); remove only checks proven redundant (start with `for (let i in 0..xs.length) xs[i]`).
- Emit `#line` so debuggers show `.byn` lines.

## Testing the compiler itself

- Golden tests for every phase, above.
<!-- prose-check: off -->
- The lexer and parser face untrusted input. The C# fuzzer (`tools/Bayan.SyntaxFuzz`) left with the C# compiler; no Bayān one yet.
<!-- prose-check: on -->
- Mutation: `bayan test --mutate` (spec 013); runs go to wp1/wlt1.
- Reproducibility: CI compiles `examples/` twice and diffs the C bytes.

## Long-running scripts

A script that can run longer than a minute prints a start line, a progress line at least every 60 s (or every N units), each failure as it happens, and a summary with the time. The output is flushed as it is produced and written to a log that can be tailed (`tail -f`). A silent multi-hour step is not acceptable (`scripts/ci/nightly-modes.sh` and `scripts/release/preflight.sh` are the models).

## Before a push

The ci job's script tests are one list, `scripts/ci/script-tests.sh`; `.github/workflows/ci.yml` reaches it through `scripts/test.sh` (its `scripts` part) and runs no script test of its own. Run it under macOS's system bash, as the macOS job does. With no group it runs both `unix` (ci splits it into `fast`, the other-parts job, and `slow`, its own job) and `docs` (Linux only):

```
/bin/bash scripts/ci/script-tests.sh
```

Pushes to `dev` or `main` run `scripts/ci/pre-push.sh <sha>` through git's pre-push hook: the hook checks the pushed commit out under `tmp/pre-push/`, runs the script tests there, and refuses the push if they fail (`--no-verify` bypasses it once). By hand: `scripts/ci/pre-push.sh HEAD`; a tree that already passed is skipped.

The same checks run earlier, through the owner's global hooks:

- **Commit on a task branch:** `scripts/ci/pre-commit.sh` refuses a commit that stages expected files together with any other file, and stages the `tests/cases/FREEZE.tsv` rows of a golden commit.
- **Merge into `dev` or `main`:** `scripts/ci/pre-merge.sh` runs golden-commit-check, freeze-check, bootstrap-fresh, contract-diff-check and `scripts/docs/check.sh` on the merge, in about 20 s. A refusal leaves the merge in progress: `git merge --abort` backs it out.

**Contract-diff gate (decision 022).** `scripts/ci/contract-diff-check.sh` compares each changed `.byn` outside `tests/` (through `bayan dump-contracts`, the base's pinned driver) and each changed `docs/laws/NNN-*.md` between the merge base and the branch. A new `expects` or `requires`, or added top-level `&&` terms, pass. It refuses a removed clause (a rename counts as removed), a dropped `&&` term, a new top-level `||` term, any other edit to a contract's expression (moving a bound either way included), a file that no longer parses, a deleted law or `## Statement`, and any non-whitespace edit inside a law's `## Statement`. The owner approves a refused change by committing, on `dev` before the merge, a row `<path>\t<symbol or law NNN>\t<branch>\t<date>\t<note>` to `docs/decisions/contract-approvals.tsv`, with the path and symbol as the refusal line prints them (`<file>` for a file that does not parse). The gate reads that file from `dev`, never from the branch, so a branch cannot approve itself; a merge whose diff changes `contract-approvals.tsv` is refused (never approvable), except `dev` into `main`, so the owner adds a row by a direct commit on `dev` (not a merge, which pre-merge does not check). For `dev` into `main` the rows of `dev`'s own file count too, whatever branch they name. Branch names are the local branches at the merged commit plus remote-tracking ones with the remote stripped. A new `||` clause beside every kept term counts as narrowed; a `||` that replaces a term is loosened. Pre-merge runs the gate and `scripts/pinned-bayan.sh` as `dev` (or `main`) has them, from `tmp/`, so a branch cannot swap either; the dumper is the pinned bayan of the newest commit at or before the base that touches `bootstrap/` (cached across dev tips). A base without `scripts/ci/contract-diff-check.sh`, or whose bayan has no `dump-contracts`, skips the gate (the latter skips `.byn` files only; laws are still checked) with a `contract-diff-check: skipped, …` line.

Since 2026-12-17 (owner) the coordinator pushes `dev` itself, after each landing and its bootstrap regen (`scripts/agents/land-queue.sh` does it); `main`, tags and force pushes stay the owner's, and releases go by pull request `dev` → `main`. The batch flow below is the fallback when a push to `dev` is refused.

`dev` reaches origin by pull request (owner, 2026-11-30):

1. `bash scripts/ci/open-dev-pr.sh` from the `dev` checkout runs `pre-push.sh` on the tip, pushes it to `chore/dev-batch-<date>`, and opens the pull request into `dev` (`--dry-run` shows what it would do).
2. ci.yml runs on the pull request, not on a push to `dev`, so each batch is tested once. By hand on `dev`: `gh workflow run ci.yml --ref dev`.
3. The owner merges with **Create a merge commit**, never squash or rebase, so every task merge and its commits stay in `dev`; the task merges then sit on the batch's side of the merge commit, so first-parent tools (`git log --first-parent dev`) see one merge per batch.
4. Then the `dev` checkout runs `git merge --ff-only origin/dev`.

Before asking the owner to merge `main` and dispatch a release dry run, run `bash scripts/release/preflight.sh` and get all PASS. It runs the release workflow's Linux steps that ci.yml does not, `scripts/release/memory-gate.sh`, the full laws tier and the nightly modes of `laws-nightly.yml`, here by default (`--host local`) or on wp1 with `--host wp1` (the current branch's commit, through `scripts/selfhost/wp1-test.sh`; wp1 runs Windows, where memory-gate's bound blocks are pending); `--dry-run` lists them.

macOS ships bash 3.2: a `$( … )`, `<( … )` or `>( … )` body parses only when its line runs, so a bare `pat)` case arm closes the substitution; `bash -n` passes and the script dies later. Inside one, write `(pat)`. `scripts/ci/bash32-parse.test.sh` enforces this on every tracked `.sh` on every OS.

### Allocating IDs across branches

`scripts/agents/alloc-id.sh q|rt|diag [--group NNN [--digit 0|1|2]] --for <note>` prints the next free question number (`q`), runtime version (`rt`) or BYN code of a group (`diag`). It reads dev and every unmerged `worker/`, `feat/` and `fix/` branch with `git show` (no checkout) and records each answer in `.git/bayan-id-reservations` (git-ignored, locked), so parallel branches never take the same ID. Use it instead of "last + 1".

### Landing worker branches

Worker branches land into `dev` through one queue, never through ad-hoc `tmp/land-*.sh` scripts or waiters:

```
bash scripts/agents/land-queue.sh add <worker-id> <host> <clone> <cause-sha> "merge: … (worker/<id>)"
nohup bash scripts/agents/land-queue.sh run > /dev/null 2>&1 &   # the single runner; exits when the queue is empty
bash scripts/agents/land-queue.sh status                         # exit 1 and a STALLED line when something is stuck
bash scripts/agents/land-queue.sh retry <id> | drop <id>         # <id>: entry number or worker id
```

The runner lands entries in order with `scripts/agents/land-branch.sh` and pushes `dev` after each: it merges `dev` into the branch (runtime-version clashes are renumbered by `scripts/agents/resolve-rtver.sh` through `alloc-id.sh rt`; generated files take `dev`'s side and are regenerated; CHANGELOG, progress log and questions keep both sides; any other conflict fails the entry), runs golden with `--update` on the host and commits the expected files naming the cause, regenerates the bootstrap (only landings regenerate; workers never do), merges `dev` again if it moved, and merges the branch into `dev` with `--no-ff`. A failed entry is recorded with its reason (`CONFLICT <file>`, `GOLDEN FAILED`, `REGEN FAILED`, `DISK FLOOR on <host>`, …) (a stopped merge is backed out of its worktree) and the next entry runs. State, per-entry logs and `results.tsv` are under `.git/bayan-land-queue/`. Transient failures (a lock, the network, a host short of memory) are retried instead of failing the entry; a branch that touches only docs, fragments, `site/`, `.github/` or `scripts/` runs the docs check and script tests instead of golden, leak shapes and regen; leak shapes run on a second host while golden runs; and with two or more entries pending the runner lands them as one merge train (`LANDQ_TRAIN=0` turns it off), falling back to one by one when the train fails (design `docs/design/2026-12-19-faster-landings.md`). A second `run` refuses while the first is alive (a lock directory holding its pid; nothing matches process command lines). `status` flags a heartbeat older than 5 minutes, an entry running over 90 minutes, and pending entries with no runner.

The merge guard (`scripts/ci/pre-merge.sh`) also refuses a merge whose branch silently reverts dev: a file the branch changed that now equals an older version from dev's history (typical after `git reset --soft dev` on a stale tree). It lists the files; fix with `git checkout <merge-base> -- <file>` or rebuild the branch on dev. A deliberate revert: `BAYAN_ALLOW_REVERT=1 git merge ...`.

## Writing docs

These rules cover every user-facing page (`README.md`, `site/content/`, `bootstrap/README.md`, `editors/README.md`, release docs with a `Version:` header); records keep their text (handoffs, audits, plans, decisions, revisions, progress log, released `CHANGELOG.md` sections).

1. A pattern over a list: `bayan-<version>-<os>-<arch>.tar.gz` (`.zip` on Windows), not six archive names.
2. Say each thing once, where a reader looks for it; link from elsewhere.
3. The current version only; history lives in `CHANGELOG.md`.
4. Bayān on its own terms: no comparison with another language explains a rule; the `from-*.page` guides are the exception.
5. Show, then tell: a real-world example first (code when the point is code), a table for two or more dimensions, a diagram when one beats a paragraph.
6. Clear, plain words: short sentences, the concrete thing named, no filler; `scripts/docs/prose-words.txt` lists the rejected words.
