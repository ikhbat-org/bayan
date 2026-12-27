# Bayān roadmap

Version: 0.5.9-dev (matches `bayan --version`)

State of `dev` at 5601af44a7, 2026-12-22. This is the audit snapshot, not the next release candidate. This file is kept live: it is updated whenever an order or state below changes, and checked at every release (`docs/RELEASING.md`, Cutting a release; `scripts/release/cut.sh` refuses a roadmap dated before the previous release). Release history is in [CHANGELOG.md](../CHANGELOG.md). What Bayān will not do is in [bayan-not-planned.md](bayan-not-planned.md). Optional improvements with no commitment are in [bayan-nice-to-have.md](bayan-nice-to-have.md).

Bayān compiles itself. Release 0.3.0 made the self-hosted compiler the `bayan` you download (`CHANGELOG.md`, 0.3.0). Release 0.4.0 completes the .NET exit (spec 019): the compiler, its tests and the language server are Bayān, built from `bootstrap/bayan.c` with a C compiler, and the C# compiler is archived as the tag `csharp-final`. The next goals are spec 023 (catch-up), sabk and the tooling ports.

## Where we are

| Release | Date | Tag | State | Source |
|---|---|---|---|---|
| 0.1.0 | 2026-11-02 | `v0.1.0` | shipped | `CHANGELOG.md` `[0.1.0]` |
| 0.2.0 | 2026-11-06 | `v0.2.0` | shipped | `CHANGELOG.md` `[0.2.0]` |
| 0.3.0 | 2026-11-14 | `v0.3.0` | shipped | `CHANGELOG.md` `[0.3.0]` |
| 0.3.1 | 2026-11-15 | `v0.3.1` | shipped | `CHANGELOG.md` `[0.3.1]` |
| 0.3.2 | 2026-11-16 | `v0.3.2` | shipped | `CHANGELOG.md` `[0.3.2]` |
| 0.4.0 | 2026-11-24 | `v0.4.0` | tagged; the GitHub release stays a draft | `CHANGELOG.md` `[0.4.0]` |
| 0.4.1 | 2026-11-27 | `v0.4.1` | prerelease | `CHANGELOG.md` `[0.4.1]` |
| 0.4.2 | 2026-11-28 | `v0.4.2` | prerelease | `CHANGELOG.md` `[0.4.2]` |
| 0.4.3 | 2026-12-02 | `v0.4.3` | cut at eed14699f (spec 028 done); the owner tags and pushes | `CHANGELOG.md` `[0.4.3]` |
| 0.4.4 | 2026-12-05 | `v0.4.4` | shipped | `CHANGELOG.md` `[0.4.4]` |
| 0.5.0 | 2026-12-09 | `v0.5.0` | tagged; the release run failed, nothing was published; 0.5.1 replaces it | `CHANGELOG.md` `[0.5.0]` |
| 0.5.1 | 2026-12-10 | `v0.5.1` | tagged | `CHANGELOG.md` `[0.5.1]` |
| 0.5.2 | 2026-12-11 | `v0.5.2` | tagged | `CHANGELOG.md` `[0.5.2]` |
| 0.5.3 | 2026-12-12 | `v0.5.3` | tagged: spec 027 phase 2 (compute workers, `Mutex`, `Arc`, `Atomic`), `dec`, `List.appendAll` and `reserve`, the float text engine, `List` and `Map` storage freed at scope end | `CHANGELOG.md` `[0.5.3]` |
| 0.5.4 | 2026-12-12 | `v0.5.4` | tagged: type-first local and loop bindings (L22) | `CHANGELOG.md` `[0.5.4]` |
| 0.5.5 | 2026-12-14 | `v0.5.5` | cut from `dev` at 7c21618c5a: memory safeguards (`BAYAN_MAX_MEMORY` ceiling, string frees of plan 034, the LeakSanitizer ratchet, BYN3903), `comptime if` over the build target (spec 031), `Os`/`Arch` enums; tagged | `CHANGELOG.md` `[0.5.5]` |
| 0.5.6 | 2026-12-17 | `v0.5.6` | cut from `dev` at 0c8cae5a7f: the per-program memory ceiling (plan 036), BYN1844 for `X is { } k`, list, map, `Owned<dyn I>` and spawn-handle leak fixes, BYN3206; tagged | `CHANGELOG.md` `[0.5.6]` |
| 0.5.7 | 2026-12-18 | `v0.5.7` | cut from `dev` at 7576e68f9d (decision 032): §18.1 callbacks with state, `p.value`, `File`, `Fs.entries`, `std.regex` flags and Unicode classes, `List` queries, `Test.skip`, closures on owned `dyn` function types; `bayan cc` phase A, the per-module C cache, the fiber test runner and Q1379 moved to 0.5.8 | `CHANGELOG.md` `[0.5.7]` |
| 0.5.8 | — | `v0.5.8` (not yet tagged) | On hold: the first release PR (#26) closed after gate failures. Work to fix and verify the gates is underway for a new candidate from repaired `dev`. Approved scope: most of the leak-free plan 058 and the ownership verifier, the `with` and `into` particles (decision 033), typed holes, `where T : struct`, `List.select`, `Io.Hosted`, `Signals.open`, `Process.cleanup`, `bayan cc` phase A, the per-module C cache (`--split-c`), the fiber test runner with its Windows pool, glibc 2.28 Linux builds, the seed at `-O1`; nothing trimmed (owner, 2026-12-21) | [Release recovery plan](plans/2026-12-22-059-release-058-recovery.md) |

### 0.1.0: the C# compiler (M0 — Skeleton to M12 — CLI completeness and machine-readable output)

Source: `CHANGELOG.md` `[0.1.0]`, `docs/bayan-milestones.md` (Milestones).

| Milestone | What it delivered |
|---|---|
| M0 — Skeleton | Solution, AOT CLI, diagnostics renderer, golden harness, CI |
| M1 — Lexer | UTF-8 lexer, BYN1003–BYN1044, `bayan lex`, `bayan explain` |
| M2 — Parser | AST, recovery, BYN1000, BYN1100, BYN1103, BYN1110, BYN1203, BYN1204, BYN1206, BYN1213, BYN1214, BYN1223, BYN1224, BYN1300–BYN1403, BYN1814, BYN1815, parse and diag goldens |
| M3 — Semantics I: names, types, mutability | Names, types, mutability, flow, error sets; 95 diagnostics |
| M4 — C backend: hello world | Lowering, C backend, runtime, `bayan build` and `run` |
| M5 — Errors | Error-handling goldens, `Result<T, E>`, non-exhaustive catch |
| M6 — Memory basics | Memory goldens, region analysis BYN3305, BYN3306, BYN3323, BYN3326 |
| M7 — Tests | `bayan test`, one child process per test |
| M8 — tally-lite (exit criterion) | The v0.1 exit criterion, met |
| M9 — `bayan new` and `bayan init` | Project scaffolding, `package.byn` reader, project builds |
| M10 — Build outputs: `out/` and `dist/` | `--target`, `test --json`, `dist`, `clean` |
| M11 — Global cache and worktrees | Shared build cache, worktree reuse, cache stats |
| M12 — CLI completeness and machine-readable output | Colour, `bayan doctor`, `test --changed`, `--version`, `--diagnostics json`, exit codes 0–4 |

It also holds specs 001–010 and 013 and design round 3 (revisions 0002–0010). Archives: linux-x64, linux-arm64, macos-arm64, macos-x64, windows-x64, windows-arm64, with SHA256SUMS (`CHANGELOG.md` `[0.1.0]`).

### 0.2.0: Bayān compiles itself

Source: `CHANGELOG.md` `[0.2.0]`. The released binary was still the C# compiler.

| Item | What it delivered |
|---|---|
| Spec 011, self-hosted emitter | `src/emitter/` emits the same C as the C# backend, byte for byte (L024, L025) |
| Spec 012, self-hosted driver and bootstrap | `src/driver/`; stage 1, 2 and 3 emit identical C; `bootstrap/bayan.c` builds a compiler with only a C compiler (L028) |
| Spec 014, `Path` module | `Path.combine`, `directoryName`, `fullPath` agree with .NET (L026); `tests/windows-known-failures.txt` is empty |
| `bayan-lsp` and CLI memory bounds | `bayan-lsp` peaks at 81 MB where it passed 200 GB; test output, program cache and C compiler runs are capped |
| Move to the Ikhbat Foundation | Repository at `github.com/ikhbat-org/bayan`; home page `https://bayan.run` |

### 0.3.0: the self-hosted compiler is the default (spec 017)

Source: `CHANGELOG.md` `[0.3.0]`, `docs/specs/017-selfhost-default/017-tasks.md` (22 of 22 ticked).

| Item | What it delivered |
|---|---|
| Spec 017, self-hosted default | (Status line still says approved.) The released `bayan` is stage 2, built by the C# compiler's stage 1; `bayan version` prints `bayan X.Y.Z (selfhost)` |
| Spec 016, std library in the binary | `import std.<name>` loads modules from `lib/std/` (BYN2051, BYN2053); `std.json` is the first module |
| Revisions 0020–0023 | Versioned spec, agreement and doer nouns, contract hardening, syntax freeze (`CHANGELOG.md` `[0.3.0]` Revisions) |
| Spec 018, revision 0021 checker parts | (Status line still says approved.) Lint BYN5903, BYN5904, BYN5911, BYN5912 and word classes, landed in all three parts (`docs/revisions/0021-agreement-word-classes-doer-nouns.md`, `docs/specs/018-rev-0021-checker/018-tasks.md`: 11 of 11 ticked) |
| Signature clause order | `where`, `expects`, `uses`, `becomes`, `fails`; the old order is BYN1104 (`CHANGELOG.md` `[0.3.0]` Changed) |
| Runtime and release hardening | `Io.randomU64()`, SipHash-1-3 map hashing, bounded `Io.run` capture, prebuilt runtime object, release workflow gates, `docs/RELEASING.md` |
| License | ISL-P 1.2 with the ISL-OE 1.2 output exception |

Known limits of 0.3.0: Windows expects no failing test; archives do not include `bayan-lsp` (`CHANGELOG.md` `[0.3.0]` Known limits). The stage-2 build peak of 2.94 GB is named in the release notes (`docs/bayan-progress-log.md`, 2026-11-12 decisions).

### 0.3.2: the style guide

Source: `CHANGELOG.md` `[0.3.2]`. `bayan format` is a layout engine, `bayan fix` applies the style lints BYN1901, BYN1911–BYN1932 (spec 022), and bayan.run publishes the release docs, the roadmap and the manifesto.

### 0.4.0: the .NET exit (spec 019)

Source: `CHANGELOG.md` `[0.4.0]`, `docs/specs/019-dotnet-exit/019-tasks.md`. 019a moved the C# test outputs into goldens, the language server into Bayān and CI onto `bootstrap/bayan.c`; 019b archived the C# compiler as `csharp-final` (`docs/decisions/2026-11-23-011-csharp-archive.md`) and removed it (930ba7deb). Archives hold `bayan-lsp` beside `bayan`. Sabk phase 1 (spec 024) is in the tree, not yet reachable from the command line.

### 0.4.1: 0.4.0 audit fixes (prerelease)

Source: `CHANGELOG.md` `[0.4.1]`, `docs/misc/2026-11-25-v0.4.0-audit.md`, `docs/plans/2026-11-25-019-audit-040-highs.md`. 15 of the audit's 20 HIGH findings (region, ownership, effects, typestate, `fail` narrowing, raw strings, evals sandbox) and a batch of its MEDIUMs are fixed. The five open HIGHs (07 #3, 07 #4, 09 #1, 09 #3, 10 #2) are the first item of 0.4.2.

### 0.4.2: the last five 0.4.0 audit HIGHs

Source: `CHANGELOG.md` `[0.4.2]`. All 20 audit HIGHs are now fixed. Each of the five fixed here has a regression golden that fails on 0.4.1:

| HIGH | What broke | Golden |
|---|---|---|
| 07 #3 | a mutable `Span` wrote through a `let` | `diag/span-let-write`, `diag/span-arg-not-a-place` |
| 07 #4 | `requires` field checks missed `ref`/`out` and nested fields | `diag/checked-field-write-indirect`, `diag/field-write-outside-indirect` |
| 09 #1 | string-to-bytes evaluated its operand twice | `run/string-to-bytes-once` |
| 09 #3 | compound assignment through `xs[i].f` evaluated twice | `run/compound-assign-target-once` |
| 10 #2 | `bayan run` started a stale binary | `run/script-run-moved-panic` (path), `cli/SelfhostDefaultT9Tests/AScriptThatImportsAModuleOfItsOwnRunsTheEditedModule-script-imports` (import); the `--package` part has a `cache.byn` test block, no golden |

Also in 0.4.2: short `bayan --help` and `bayan help <command>`, `bayan parse` syntax check, laws L031 and L038 enacted.

### 0.4.3: units, `Duration` and `Uptime` (spec 028)

Source: `CHANGELOG.md` `[0.4.3]`, `docs/specs/028-units-duration-uptime/028-spec.md` (Status: done). Units of measure with literal suffixes, the six time units and `Duration` in `core`, `std.time.Uptime` on a suspend-counting monotonic clock; `Millis` is removed (breaking). Law L051 (unit erasure) enacted and proven. Cut at eed14699f, the 028 close, not the `dev` tip (owner, 2026-12-02).

## Next releases

The order below follows the sources where they give one and the dependencies where they do not. Nothing here has a calendar date. The syntax freeze of revision 0023 is over: it ended when 019a landed on `dev` at 3a58221a1, 2026-11-23 (spec 019 R29; `docs/revisions/0023-syntax-freeze-provisional-sections.md`).

| Order | Item | State today | Source |
|---|---|---|---|
| 0 | 0.4.2, the five open 0.4.0 audit HIGHs | **Done in 0.4.2** (2026-11-28): all five fixed, each with a regression golden that fails on 0.4.1 (see the 0.4.2 section above) | `docs/misc/2026-11-25-v0.4.0-audit.md` (HIGH rows 07 #3, 07 #4, 09 #1, 09 #3, 10 #2), `CHANGELOG.md` `[0.4.1]` Known limits |
| 1 | Revision 0024, numeric conversions | text written and applied (rev 0024); part 1 (every rule but `dec`, with revision 0028 item 6) is on `dev` (merged 2026-12-10); part 2 (`dec`) is on `dev` and ships in 0.5.3 (open choices Q1375–Q1378) | `docs/revisions/0024-numeric-conversions-and-dec.md`, `docs/bayan-spec.md` line 8, `docs/decisions/2026-11-14-004-answered-questions.md` Questions 1274, `docs/plans/2026-11-12-008-release-prep-and-process.md` |
| 2 | Plan 015, Q31 memory follow-ups | Phases A, B and D are merged into `dev`; phase C (emit arena) is deferred by the user. Left open: the LOWs below | `docs/plans/2026-11-14-015-q31-followups.md`, `docs/bayan-progress-log.md` (2026-11-14), `work/todo.md` lines 776–800 |
| 3 | Spec 019, the .NET exit, in two parts | **Done with the removal commit 930ba7deb (`chore(019b): remove the C# compiler`, 2026-11-24).** 019a landed on `dev` at 3a58221a1, 2026-11-23 (`dotnet test` no longer runs on `dev`; the syntax freeze of revision 0023 is over); 019b archived the C# compiler as the tag `csharp-final` and removed it. **019a**: C# test outputs become goldens, the language server moves to Bayān, CI builds from `bootstrap/bayan.c`. **019b**: the C# compiler is archived (an annotated tag `csharp-final` and a decision doc with the restore command, removal in its own commit) and stays frozen for diverse double-compiling. Estimate 4–7 weeks for both | `docs/specs/019-dotnet-exit/019-spec.md`, `019-plan.md`, `019-tasks.md`; `docs/bayan-milestones.md` (Target: zero dependencies), `docs/decisions/2026-11-16-006-after-022-roadmap-decisions.md` (proposed) |
| 3b | Spec 023, catch-up | Spec approved (2026-11-16/17), plan drafted, tasks not written. The C FFI item (#17: `extern c`, `@cLayout`, C NULL, BYN8403–BYN8424, BYN8433, BYN8434) shipped in 0.5.2 with stateless C callbacks; callbacks that carry state (spec §18.1 registry) are not built. Brings the self-hosted compiler, std and tooling up to the spec; phases 1–4 are needed for 0.4. Runs alongside sabk after 019a | `docs/specs/023-spec-catch-up/023-spec.md` |
| 4 | Spec 020, test-result cache | **Done in 0.4.4** (2026-12-05): 31 of 35 tasks; the cache is off by default (`BAYAN_RESULT_CACHE=on` opts in). Deferred: T2 (parallel golden prebuild), T13b (docs part), T15 (nightly verifier first run), T16 (Windows offload cache) | `docs/specs/020-test-result-cache/020-spec.md` (Decisions 1–8, Open question 1), `020-tasks.md` |
| 5 | Sabk, native debug backend (`bayan build --backend native`) | Sabk phase 1 started (spec 024), 2026-11-17: arm64 encoder, Mach-O writer, SIR, linear-scan allocator and soundness checker under `src/sabk/`, tested end to end on arm64 macOS; nothing in the driver or emitter calls it yet. Scheduled by the user 2026-11-16 to run in parallel with spec 023 (catch-up). `c` stays the default path; LLVM stays for release builds | `docs/plans/2026-11-05-005-parking-lot.md` (B04), `docs/bayan-milestones.md` (Target: zero dependencies) |
| 5b | `bayan cc`, Bayān's own `zig cc`-style C driver (owner 2026-12-14: replaces `zig cc` for users; sabk stays a debug backend) | **Phase A ships in 0.5.8** (`bayan cc` passes C sources to the compiler the driver finds, with `--target` and Bayān's mode flags; `bayan doctor` reports it). Phase B (the release carries clang/LLVM and per-target link inputs built from upstream sources, so a fresh machine builds and cross-builds with nothing else installed) is next, from 0.5.9; Q1409 is revisited there (owner, 2026-12-19). Later, optional: own linker and link stubs behind the same command (spec 024 decisions) | owner 2026-12-14; `docs/specs/034-bayan-cc/`; `docs/specs/024-sabk-native-backend/024-spec.md` (Decisions, 2026-12-14); `docs/decisions/2026-12-18-032-release-057-scope-and-owner-picks.md` |
| 6 | Spec 015, tooling ports | 15 of 17 tasks ticked; T15 (the Q1140 lock around `q-ranges.tsv` and `IoError.alreadyExists`; `guard-checks`, `coverage-gate` and `wave-brief` are ported) and T17 (`replay`) open. 012 is done, so the original wait is over | `docs/specs/015-tooling/015-tasks.md`, `docs/decisions/2026-11-02-002-tooling-port-rules.md` (its shell rule superseded by `docs/decisions/2026-11-28-012-scripts-speed-interop-hardening-wasm.md`: new scripts are Bayān) |
| 7 | Round-4 design work, A1 and A2 addenda | 42 inventory rows open and 2 open as conflicts. Batches 1–8 landed as revisions 0019–0023; the rest wait for evidence or a user decision | `docs/bayan-design-round-4-inventory.md`, `docs/revisions/0019-round-4-batches-1-8-consistency.md`, `docs/revisions/a2-lessons-mid-flight.md`, `docs/revisions/0016-addendum-a1-midflight.md`, `docs/revisions/0017-addendum-a2-diagnostic-codes.md` |
| 8 | Concurrency, `scope` and `spawn` | Design confirmed, removed from §13 by revision 0023 (placeholder). **Phase 1 is in 0.5.1 (tagged)** (`scope`, `spawn`, fibers on one worker, cancellation, channels, streamed children, effects, IDE, Windows). Phase 2 is on `dev` and ships in 0.5.3 (compute workers, `Io.Evented(workers:)`, `Mutex`, `AsyncMutex`, `Arc`, `Atomic`); its module storage, `@threadLocal`, watchdog and deadlock detector are open (`027-tasks.md` T251–T258, T263–T265); the Fil-C fiber backend (plan 030, option (c)), planned for 0.5.1 (owner, 2026-12-09), is not built at 3502922d89; `async` and `await` stay reserved in the lexer | `docs/bayan-concurrency.md`, `docs/specs/027-concurrency/`, `docs/misc/2026-11-04-design-inputs-review.md`, `work/todo.md` (A12) |
| 8b | Spec 029 parallel tests; spec 030 generators | **In 0.5.1 (tagged).** 029: the worker pool, `@serial` and `Test.tempDir()` are built; interrupt forwarding (T5, T6, T9) and the assert diff (T15, T17, T18) are built for 0.5.2; T16 is open. 030: `Seq<T>` and `yield` are built (revision 0029) | `docs/specs/029-parallel-tests-assert-diff/`, `docs/specs/030-generators/` |
| 9 | Std items the spec tags as after v0.1 | `std.regex` (task T14 of spec 015), `std.text` members (`words`, `graphemes`, `normalized`, `Base64`), `matches(re)` and `replaced(re, by:)` | `docs/bayan-spec.md` §15.4 and the lines "After v0.1", `docs/revisions/0011-regex-after-v0-1-and-validation-error-instantiations.md` |
| 10 | Release plans v0.2a, v0.2b, v0.3, v0.4 | Written 2026-11-05, gated on round 4 (v0.2a, v0.2b) and on toolchain phase 2 (v0.4). Their version labels predate the 0.2.0 and 0.3.0 numbering | `docs/plans/2026-11-05-001-v0.2a-loop.md` to `-004-v0.4-interop.md` |
| 11 | Prose translation (spec §22: `bayan format --prose`, `--from-prose`, `bayan-prose`) | Post-1.0; not scheduled before the 1.0 release | `docs/bayan-spec.md` §22, owner decision 2026-12-04 (L13) |
| 12 | 0.5.9 | Planned. **First:** the early release of a spilled list-element field (Midad, `handoff/midad-bayan-2026-12-19/`; reproduced on 0.5.8) and `sigprocmask` in `byn_spawn_posix` blocking the process's signals on macOS (Midad, 2026-12-23). **Breaking, together in this release (owner, 2026-12-23):** decision 035 items 1 (a plain function parameter is for the call only), 4 (`Instant`, no `Time` alias) and 7b (`@discardable`, not breaking), and one renumbering of every `BYN` code (spec 038) as the last change before the freeze. **Also:** particles P2 and P3 (decision 033); freeing the temporaries the 2026-12-21 use-after-free fix keeps (item 8, built on `worker/free-kept-temps`, lands after the 0.5.8 cut); Q1413 (iterative release of deep values), Q1415 and Q1417 (`if let` over an owned optional); Q1418 (the leak ratchet measured without the stack scan); the `viewOf(makeList(..).span)` verifier gap; `bayan cc` phase B (in work on `feat/bayan-cc-bundled`; the release does not wait for the bundled compiler); `skills/bayan/SKILL.md`; a program-generator fuzzer (with 0.6); the `bootstrap/bayan.c` split; `with: ref c` | `docs/decisions/2026-12-19-033-particles-p1-p6.md`, `docs/decisions/2026-12-20-035-owner-open-decisions.md`, `docs/plans/2026-12-18-058-leak-free-plan.md`, `docs/bayan-guarantees.md` |
| 13 | 0.6 | Planned: computed `Map<string,_>` keys freed (Q1400); module-local extensions (draft revision 0037, P5) and the `semantics` migration to them | `docs/revisions/0037-module-local-extensions.md`, `docs/decisions/2026-12-20-035-owner-open-decisions.md` |

### Open follow-ups

| Follow-up | State | Source |
|---|---|---|
| Rev 0021 naming lints, Q1186–Q1189 | "Decision needed" in the Questions with no later decision entry; Q1190 (option A) and Q1191 (std skipped) were settled on 2026-11-11 | `docs/decisions/2026-11-14-004-answered-questions.md` lines 3264–3276, `docs/bayan-progress-log.md` lines 63, 435 |
| Plan 015 LOWs | `test`, `mutate` and `dist` still build with the frontend alive; `--emit-c` runs in the arena for no gain; `t42SummaryInArena` has no `c.sink` guard | `work/todo.md` lines 777, 781, 800 |
| mmap arena chunks | `bayan-rt.c` large arena chunks through `mmap` and `munmap`, so macOS returns freed arenas to the OS | `work/todo.md` line 778 |
| Mutation CI | The `mutation` workflow stays disabled; `ci` and `laws-nightly` are re-enabled | `docs/bayan-progress-log.md`, "CI repair before 0.3.0" |
| After 0.3.0 list | Q1229 (`List` and `Map` storage freed at scope end, ships in 0.5.3; `StrBuf`, Q1380, open), Q1272, Q1273, the General allocator (Q31) arena per phase, parser and ownership depth (BYN1xxx "nested too deep") | `docs/decisions/2026-11-14-004-answered-questions.md` (Decided by the user 2026-11-12, "After 0.3.0") |
| `authors` CI | **Green** on `dev` (runs of 2026-12-15 and 2026-12-16); the 2026-11-03 failure no longer reproduces | `gh run list --workflow authors.yml --branch dev` |

## Pending specs and plans

Slots: "(proposed)" marks a dependency-order proposal. A slot without it comes from the source named.

### Specs

| Id | Title | Status in the source | What is left | Depends on | Proposed slot |
|---|---|---|---|---|---|
| 015 | Tooling | decided (2026-11-02); ports wait for 012 (S1) | T12–T15, T17 of 17 | 012 (done); `std.regex` (T14) before T15; `Io.run` streaming (Q1141) before T17 | After spec 019 (proposed) |
| 019 | .NET exit | approved (text drafted 2026-11-17, owner to review) | 123 of 124 tasks | 0.3.0 tag | After 0.3.0 (`docs/decisions/2026-11-14-004-answered-questions.md`) |
| 020 | Test-result cache | done for 0.4.4 (2026-12-05) | T2, T13b, T15, T16 (deferred) | none | After 0.4.4 |
| 011 | Self-hosted emitter | draft (rev 3) | T16, the batch mutation run for `tests/quality-baseline.json` | mutation CI (disabled) | No slot |
| 012 | Self-hosted bootstrap | approved | T22, the driver batch mutation; parked by the user 2026-11-06 | mutation CI (disabled) | No slot |
| 032 | Safe C borrowings | draft (2026-12-13), owner asked for it as a later item | R1–R11 and OQ1–OQ4; nothing built | 0.5.6 shipped; OQ answers | After 0.5.6 (proposed) |
| 001 | Self-hosted lexer | implemented (laws L001–L004 await enactment) (`docs/specs/001-self-hosted-lexer/001-spec.md` line 2) | T25, T27, T29, T31: prove L001–L004 via /prove, all unticked (`docs/specs/001-self-hosted-lexer/001-tasks.md` lines 49, 51, 53, 55). The laws are enacted (`docs/laws/001-lexer-equivalence.md` and 002–004 say `status: enacted`), though T24, T26, T28, T30 are unticked | T25 needs T21, T27 needs T21, T29 needs T16, T31 needs T13 | no slot |

### Plans

| Id | Title | Status in the source | What is left | Depends on | Proposed slot |
|---|---|---|---|---|---|
| 015 (2026-11-14) | Q31 follow-ups | phases A, B, D merged into `dev`; C deferred | Phase C, the LOWs in the table above, the one-time VM full suite and `/code-review low --fix`, the unrun cleanup script `scripts/cleanup/q31-followups.sh` | Phase C needs a `keep` arena design | Phase C: no slot |
| 006 | In-band errors and the C boundary | "Plan only" | W0 shipped as plan 007; W1 (runtime audit), W2, W3, W7, W8 not checked | none known | No slot |
| v0.2a | Fast loop, inspection, testing | dated 2026-11-05 | 10 items plus TinyCC `bayan run`, `@packed`, `@derive(Decode)` | Round-4 batch merged; A2 baselines | After round 4 (proposed) |
| v0.2b | IDE and syntax API | dated 2026-11-05 | all items | Round-4 batch; v0.2a item 2 (module cache) | After v0.2a (`002-v0.2b-ide.md`) |
| v0.3 | Packages and supply chain | dated 2026-11-05 | all items | v0.2a merged; before any public registry | After v0.2a (`003-v0.3-packages.md`) |
| v0.4 | Interop and targets | dated 2026-11-05 | all items | Toolchain phase 2: `cc bootstrap/bayan.c`, clang, gcc, TinyCC drivers | After toolchain phase 2 (`004-v0.4-interop.md`) |
| 005 | Parking lot | evidence-triggered | Each row waits for its trigger | triggers | No slot (see `docs/bayan-not-planned.md`) |

Not listed as pending: plan 000 (an index) and plan r4-section-10 (appended to the round-4 draft §10).

### Done, with a stale `Status:` line

| Spec or plan | Status line says | Evidence it is done |
|---|---|---|
| 002 Ownership and law alignment | done (L005–L008 await enactment) | `docs/laws/005`–`008` say `status: enacted` |
| Plan 2026-11-02-003 Move to Ikhbat | waiting for approval | `CHANGELOG.md` `[0.2.0]` Changed (repository moved) |
| Plan 2026-10-21-001 Design round 2 | "awaiting approval" | `docs/decisions/2026-11-14-004-answered-questions.md` Question 101 (decisions "superseded by design round 2 C1"); `docs/plans/2026-10-22-002-design-round-3.md` takes round 2 as input and wins over it |
| Plan 2026-10-22-002 Design round 3 | no status line | `CHANGELOG.md` `[0.1.0]` Added (revisions 0002–0010) |
| Plans 007, 009, 010, 011, 012, 013, 014 | approved or closed | 007: `docs/bayan-progress-log.md` (Phase A and B); 009, 011: `CHANGELOG.md` `[0.3.0]`; 010: closed, gate failed (see not-planned); 012–014: `docs/bayan-progress-log.md` and merges on `dev` |
| Plan 008 Release prep | approved | `CHANGELOG.md` `[0.3.0]` Changed (release gates) |
