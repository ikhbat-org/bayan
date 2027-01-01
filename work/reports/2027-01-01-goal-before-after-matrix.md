# Bayān 0.5.11-dev Improvement Matrix (Before vs. After)

Date: 2027-01-01
Baseline commit: `dev` @ `58a51d0f41` (`0.5.11-dev`, post-`v0.5.10` release)
Final commit: `dev` @ `2535dbe346` (Waves 1–5 + `wlt1` bootstrap regen `bf7ccaaba3`) + `chore/quality-baseline-and-report`

## 1. Coverage & Mutation Matrix

| Metric | Before (`58a51d0f41`) | After (`2535dbe346`) | Delta |
| --- | --- | --- | --- |
| Baseline tracked `src/` files (`tests/quality-baseline.json`) | 111 | 111 | 0 |
| Files with line coverage | 107 / 111 (avg `95.72%`, min `6.78%`) | 107 / 111 (avg `95.72%`, min `6.78%`) | Guarded against regression in `land.sh` |
| Files with branch coverage | 103 / 111 (avg `91.04%`, min `1.72%`) | 103 / 111 (avg `91.04%`, min `1.72%`) | Guarded against regression in `land.sh` |
| Lowest 5 line-coverage files | `src/lexer/main.byn` (`6.78%`), `src/lexer/dump.byn` (`37.36%`), `src/driver/layout.byn` (`64.96%`), `src/semantics/states.byn` (`87.86%`), `src/parser/main.byn` (`88.14%`) | Same (baseline locked) | Protected by `land.sh` coverage/branch drop gate |
| Files with mutation score in baseline | 0 / 111 (`mutation: null` on all 111) | 1 / 111 (`src/lexer/source.byn`: `0.5046` combined; unit suite `266 killed / 40 survived / 17 timeout` = `86.9%` killed, golden `43 killed / 280 survived`) | First live `wlt1` mutation baseline recorded (`rc=0`, `8430s`) |
| `mutation.yml` nightly schedule | Disabled (cron commented out; `tasks` default `010-tasks.md` only) | Enabled bounded rotating `/16` nightly schedule (`240m`/`210m`/`30m` timeouts); empty `tasks` default uses 010+017; empty-report merge guard | Re-enabled & bounded |
| `mutate-batch.sh` / `mutate-nightly.sh` bugs | 0-build manifest fail (`:89`), `src/driver` skipped, deadline check before family-skip | Clean 0-build skip, guarded `REPORTS` glob, lazy `BAYAN_EXE`, explicit `src/driver` skip, family-skip before deadline; `mutate-batch.test.sh` `PASS` on `wlt1` (`rc=0`, `154s`) | 3 tooling bugs fixed & verified on `wlt1` |
| `land.sh` coverage-drop guard | Missing | Enforces line & branch coverage non-regression vs `tests/quality-baseline.json` before merge (`land.test.sh` passes) | Added |

## 2. Build, Test & Release Matrix

| Metric | Before (`58a51d0f41`) | After (`2535dbe346`) | Delta |
| --- | --- | --- | --- |
| `release.yml` tag wall time (`v0.5.10` run `53061252435`) | `25m18s` (`docs` waits on all 6 platform builds) | `linux-x64` split into `build-linux-x64`; `docs` depends only on `build-linux-x64` (`release-workflow.test.sh` & `package.test.sh` pass) | Unblocks `docs` from macOS/Windows build tail |
| `release.yml` PR #29 (`53040162372`) | 60 pass, 0 fail, 8 skip (`docs` waits on all 6; `authors` duplicate trigger) | `authors.yml` restricted to `[dev, main]`; `docs` unblocked from non-Linux targets | Removes duplicate `authors` runs on release PRs/tags |
| `mb1` stage-0+1 build (cold / dirty / cached) | `115.13s` / `29.50s` / `0.51s` | Unchanged (`bootstrap/bayan.c` & `bootstrap/bayan-rt.c` regenerated cleanly on `wlt1`) | `wlt1 regen` `301s` (`rc=0`) |
| `wlt1` `bench/baseline.sh` | Failing (`BYN3305` / `Q1445` on `provide allocator: arena` in `$W/sh/package.byn`) | **PASS** (`rc=0`, `467s`): `clean_build_selfhost_seconds 76.611`, `rebuild_one_file_seconds 75.188`, `size bayan 48049776`, golden sizes `1081072` / `1095016` / `1099272` | Fixed (`package.byn` `memoryLimit: "16G"`; `BYN_ALLOC_STATS` warning noted as `OD5`) |
| `wp1` full suite (`scripts/test.sh --jobs 6`, `mem 12G`) | **PASS** (`rc=0`, `5490s` / `1h31m39s`): `golden` `3307s`, `bayan` `558s`, `parity` `234s`, `scripts` `248s`, `repo` `961s`, `runtime` `95s`, `docs` `13s` | **ALL 7 PARTS PASS**: `golden` `3360s`, `bayan` `570s`, `parity` `235s`, `repo` `1013s`, `runtime` `95s`, `docs` `14s` (`2535dbe346`) + `scripts` `363s` (`rc=0`, `4b1b5bbb8d` after `through:` → `with:` fix in `src/driver/goldencache.byn`; `wlt1 regen` byte-identical `0 files`) | 7 / 7 green (`+1` `worker-inbox.c` runtime test, `+` exported-kind cache & `std-naming-lints` `through-ratchet: 840 <= 841`) |
| Spec 039 Phase 6 (`T6.1`–`T6.4`) | Open (not started) | `T6.3` landed (`src/driver/goldencache.byn` `golden-v2` caches exported kinds, preserving `CI`/`BAYAN_RESULT_CACHE=off` bypass); `T6.4` gated on `OD3` | `T6.3` complete |

## 3. Nightly CI, Redundancy & GitHub Issues Matrix

| Workflow / Issue | Before (`58a51d0f41`) | After (`2535dbe346`) | Notes |
| --- | --- | --- | --- |
| `result-cache-nightly.yml` (Issue #19) | Failing nightly (`UNDECLARED: .git read`, alerts on `cancelled`, unguarded `dirname "$(command -v zig)"`) | Fixed: `depIsRepoRoot` uses metadata-only `Fs.info(..., followingLinks: false)`, `result-cache.byn` excuses exact `<top>/.git` stat (+ unit test), dropped `cancelled` alert, guarded `zig` dirname (7/7 local checks pass) | Ready to close Issue #19 after next green nightly |
| `laws-nightly.yml` | Failing (`52959298545`, `52740542427`, `52515121785` on `main`) | Resolved on `main` via `v0.5.10` (`T1.6` `goldenKept` + `dev` resolution) | Verified landed in `v0.5.10` |
| `bench-nightly.yml` | Failing 19+ nights (`BYN3305` on generated `package.byn`; missing failure logs) | Fixed: `bench/baseline.sh` passes on `wlt1` (`rc=0`, `467s`); `bench-nightly.yml` now uploads `tmp/bench/baseline-*/*.log` | `BYN_ALLOC_STATS` build warning tracked under `OD5` |
| `authors.yml` | Runs redundantly on both `push` + `pull_request` for release branches & tags | Restricted `push:` to `branches: [dev, main]` | Deduplicated |
| `release.yml` `docs` job | Waits on all 6 platform builds | Depends only on `build-linux-x64` | Faster release critical path |
| `editor-gate.yml` | Audited for redundancy | Confirmed non-redundant (separate VS Code / LSP editor packaging gate); left intact | Verified |

## 4. Test Flakes, Lingering Work & Async Tail

| Area | Before (`58a51d0f41`) | After (`2535dbe346`) |
| --- | --- | --- |
| Known CI/test flakes (`work/todo.md`) | `child-drop-evented`, `interrupt.c` / `test-interrupt.test.byn`, `result-canary.byn:1579`, `wave-brief.test.sh:150,166,171` | Fixed: `interrupt.c` (15/15 pass) & `test-interrupt.test.byn` use ack files + descendant-scoped PID cleanup; `result-canary.byn` isolates per-run scratch dirs (`--jobs 3` 3/3 pass); `wave-brief.test.sh` & `child-drop-evented.byn` confirmed passing & pruned from `work/todo.md` |
| Active worktrees & unpushed fix branches | 4 `.pi` worktrees + 3 fix branches untriaged | Audited: all 4 `.pi` worktrees already `prunable`; `fix/lsan-leaks`, `fix/result-cache-windows`, `fix/windows-harness-scripts` already merged into `dev` |
| Async / Concurrency tail (Spec 027) | Open Phase 2/3 tail & `work/todo.md` items | Landed: `BYN6206` names `out` + `ref` (incl. docs & `compute-ref-argument.diag` + `FREEZE.tsv`), `byn_scope_cancel_child` drains self-worker inbox + `w->canceling` UAF guard (`runtime/tests/worker-inbox.c` 1/1 pass), `bayan build` `#!` sets `oneIoWorker`, §13 docs synced |
