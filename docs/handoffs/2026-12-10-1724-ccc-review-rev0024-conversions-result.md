# Result: independent review of `feat/rev0024-conversions`
Status: done
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-1724-ccc-review-rev0024-conversions.md`; `docs/revisions/0024-numeric-conversions-and-dec.md`; spec §6.2
Brief: `docs/handoffs/2026-12-10-1724-ccc-review-rev0024-conversions.md`
Branch: `review/rev0024-conversions` (base 2c43b5909, merge a03c2be1c; not merged into `dev` or `main`)

Change under review: `git diff 22a947698..522a63a28 -- . ':!bootstrap/bayan.c'` (4 commits, 6ea0145cf source, ee5abda23
goldens, cb8b75e68 and 522a63a28 docs), checked against `docs/revisions/0024-numeric-conversions-and-dec.md` (as amended
by revision 0028 item 6) and spec §6.2.

Counts: 2 MEDIUM found / 2 fixed; 7 LOW found / 1 fixed (the question number), 6 to `work/todo.md`. No HIGH.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | src/semantics/fold.byn:245 (`foldCast`, integer → `f32`) | A constant integer converted to `f32` rounds twice, through `f64` then `f32`. The branch's log says the int → float rows "needed no change" and `run/int-to-float-rounding` pins them "folded and run-time alike", but its values do not hit a double-rounding case. | `f32(18014399583223809)` (2^54 + 2^30 + 1) folds to 2^54; `f32(n)` with the same value in a variable gives 2^54 + 2^31. Revision 0024 item 7 (round once) and D7 (comptime equals the compiled program bit for bit) are both broken. Same for `u64` (2^63 + 2^39 + 1). | ran: probe in `tmp/pr/r.byn` printed `1.801440065696563e16` at run time, `1.8014398509481984e16` folded | 58abb258b (`bigToF32`: cut to 53 bits rounding to odd, then one rounding), goldens 62d548167; case `run/int-to-f32-fold-once` |
| MEDIUM | tools/llm-eval.byn:120 (`wholeMember`) | A caller the diff does not show: it turns a JSON number into a count with `i64(v)` and relied on it saturating ("null when ... not whole"). With `I(x)` now trapping, a count beyond `i64` stops the eval. | A test report whose summary holds `"total": 1e300` (the report comes from the scored program's run) panics `llm-eval score` at line 120 instead of scoring "not passed". | ran: new test block failed with `value out of range for the target type, llm-eval.byn:120` before the fix | 70e7e7464 (`i64.tryFrom(v) ?? return null`; test block in the tool, `report-huge` row in `scripts/evals/llm-eval.test.sh`) |
| LOW | docs/bayan-questions.md (Q1328) | The merge left two Q1328 entries: `bayan mcp` (base) and `saturatingFrom` (this branch). `calls.byn` and `diag/saturating-from-invalid` cite the number. | Answering "Q1328" is ambiguous. | read | 40a07f202 (renumbered to Q1330, both questions get a summary row) |
| LOW | src/semantics/fold.byn:260 | `const k: u8 = u8(300.0)` / `const j: i64 = i64(0.0 / 0.0)` is BYN2219 ("must be a compile-time constant"), which hides the cause | A user sees a constness error for an out-of-range value | ran (`tmp/pc/c.byn`) | to todo |
| LOW | src/semantics/express.byn:185, src/emitter/cprint/data.byn:124 | An integer *literal* typed `f32` rounds through `f64` too (not the explicit conversion fixed above) | `let a: f32 = 18014399583223809` is 2^54 | ran | to todo |
| LOW | tests/cases/cli/SelfhostDriverT5Tests/RunAsCliAppOnEveryRunInput-2 and 7 more | The frozen old `run/arithmetic` input now traps at line 14; the CLI path no longer checks its last 6 lines (`run/arithmetic` itself still does) | Coverage loss in the CLI cases | read (diff of the expected files) | to todo (needs Q1329 (1)) |
| LOW | tools/selfhost/result-cache.byn:1445 | `entryNumber` uses `i64(v)`: a damaged entry beyond `i64` now traps instead of giving a value | Corrupt cache entry stops a cached test run | read | to todo |
| LOW | tools/coverage-gate.byn:387, tools/stryker-to-quality.byn:114 | `i64(value)` traps beyond `i64` instead of the tool's own error | A bad report crashes the tool rather than failing with `GateError`/`ConvertError` | read | to todo |
| LOW | docs/bayan-questions.md:257,480 | Q1323 has two entries (already on the base); nothing checks question numbers are unique | Same as the Q1328 collision | read | to todo |

Checked and found sound (no finding): `byn_f2ic_*` bounds for every type, including `i64`/`u64` where `MAX + 1.0` rounds to
2^63/2^64 and `v - MIN > -1.0` for values in (-1, 0) and at -2^63; traps in debug, safe and fast (ran); the `tryFrom`
fraction check emits a trapping cast but only behind `&&` after the range checks (ran: `i32.tryFrom(1e300)`,
`u64.tryFrom(1e300)`, `i32.tryFrom(nan)` are null, no trap); `foldSaturating` and `truncatedFloat` bounds;
`bigFromF64`/`bigTruncToU64` callers stay below 2^64; `.saturatingCast` reaches only the fold and the C printer (grep);
lib/std has no float → integer conversion (grep, and the driver's emitted C: 11 `byn_f2ic_` sites, all in
`semantics/bigint.byn` on clamped values and `driver/quality.byn` on a guarded ratio); the runtime header and
`src/driver/runtime.byn` agree (driver test). The branch marks no todo line resolved; `work/todo.md` lines "Float-to-int
conversion saturates in `bayan-rt.h`" (fixed by this branch, `run/float-to-int-trap-*`) and "`i64.tryFrom` of exactly
-2^63 gives `null`" (ran: gives -2^63 for `f64` and `f32`) were stale and are removed.

## Tests

Driver: `src/driver` built with the pinned bayan of the base commit (`PINNED_BAYAN_REF=2c43b5909 scripts/pinned-bayan.sh`).
Note: this mirror's `origin/dev` (00ccd4a1d) is behind the review base; a driver built with its seed ran `main` on a 1 MiB
fiber and segfaulted on 4 deep-recursion `diag/` cases, so every number below is from the base-seed build.

| Command | Result |
|---|---|
| `bayan test tests/cases --only run/` | 613 passed, 3 pending, 0 failed (616) |
| `--only diag/` | 1272 passed |
| `--only emit/` | 1 passed |
| `--only emit-c/SelfhostDefaultT10Tests/` | 718 passed |
| `--only emit-c/SelfhostEmitterParityTests/` | 361 passed |
| `--only emit-c/SelfhostEmitterT11Tests/` | 1376 passed |
| `--only emit-c/SelfhostEmitterT5Tests/` | 5 passed |
| `--only sem/SelfhostSemanticsT6Tests/` | 8 passed |
| `--only cli/SelfhostDefaultT1Tests/` | 372 passed |
| `--only cli/SelfhostDriverT5Tests/` | 761 passed |
| `--only cli/SelfhostDefaultT9Tests/` | 40 passed, 20 failed, 1 pending; the base driver fails the same 20 (toolchain cases: no zig, running as root) |
| `bayan test --package src src/semantics` | 458 passed |
| `bayan test --package src src/emitter` | 574 passed |
| `bayan test --package src src/driver` | 1161 passed, 17 failed, 3 pending; the base fails the same 17 plus one (permission tests as root, zig) |
| `bayan test tools/llm-eval.byn` | 1 passed |
| `bash runtime/tests/run.sh` | 40 ok, 0 failed, 16 skipped |
| `bash scripts/evals/llm-eval.test.sh` | not runnable here: every scoring needs zig (`cannot run zig env`), and ziglang.org is blocked from this container |
| `bash scripts/ci/golden-commit-check.sh 2c43b5909..HEAD` | clean (8 commits) |
| `bash scripts/ci/freeze-check.sh` | clean |
| `bash scripts/docs/check.sh` | exit 0 |

## Break-checks

- 58abb258b: `src/semantics/fold.byn` restored to the merge's version (same length: the fix replaces two lines with
  two), driver rebuilt: `run/int-to-f32-fold-once` failed (`actual line 2: 1.8014398509481984e16 ...`); fix restored.
- 70e7e7464: `wholeMember` body restored to `i64(v)` (file shorter by one line): the test block failed with
  `value out of range for the target type` at `llm-eval.byn:120`; fix restored.

## Conflicts resolved (merge a03c2be1c)

- `CHANGELOG.md`, `docs/bayan-progress-log.md`: kept both sides' entries.
- `tests/cases/emit/run-c.sha256`: regenerated with the merged driver (`BAYAN_UPDATE=1 ... --only emit/`).
- `tests/cases/FREEZE.tsv`: rewritten by `scripts/ci/freeze-check.sh --write`.

## Open points for the owner

- Q1329 and Q1330 (was Q1328 on the branch) are open; the conservative options are in force.
- `bootstrap/bayan.c` is not regenerated; the C seed still calls the saturating `byn_f2i_*`, which the runtime keeps.
- `dev` on this mirror is behind the review base; refresh it before landing.
- `scripts/evals/llm-eval.test.sh` (with its new `report-huge` row) needs a run on a host with zig.
