# Bayān roadmap

Version: 0.6.0-dev (matches `bayan --version`)

State of `dev` at e08712c5da, 2027-01-02. This file is kept live: it is updated whenever a minor-release order or state changes, and checked at every release (`docs/RELEASING.md`; `scripts/release/cut.sh` refuses a roadmap dated before the previous release).

Release history is in [CHANGELOG.md](../CHANGELOG.md). What Bayān will not do is in [bayan-not-planned.md](bayan-not-planned.md). Optional improvements with no commitment are in [bayan-nice-to-have.md](bayan-nice-to-have.md).

## Priorities

When two items compete, the lower number wins:

1. **Safety:** no accepted program corrupts memory or races.
2. **Truth:** docs, `STATUS`, grammar, and the manifesto match the compiler.
3. **Identity:** root-and-pattern derivation, the idea Bayān was built on.
4. **Foundations:** what other work waits for (C headers, packages, `std`).
5. **Reach:** `kit`, IDEs, more targets.

Each row is marked **P0** (1.0 cannot ship without it), **P1** (planned for 1.0; moving it needs the owner) or **P2** (slips first, without blocking its series).

## Rules

1. Nothing is scheduled before what it needs.
2. Each series has one gate. The next series does not ship until it passes. Only work marked as parallel may start earlier.
3. Before every minor release, the full pre-minor gate must pass: **compiler audit**, **language-shape consistency audit**, **drift checks** (spec tags, `STATUS`, compiled manifesto examples, axiom-to-test table), **grammar and manifesto violation/approval check**, and **coverage/mutation ratchet** — with no open HIGH finding, saved under `docs/audits/<date>-<slug>/summary.md` with fix and guard commits recorded.
4. A feature lands with its golden, `STATUS` row, and spec-tag removal in one commit.
5. A nightly red for more than three days blocks the next release.
6. Every series keeps one patch free for blockers from Lawh, Midad, Dalil, and Harf. They do not wait for a later series.
7. Line, branch, and function/method coverage never drop. Every release raises at least one of them until the 100% gate in `0.12.4`.
8. Changes to `docs/bayan-grammar.md` or `docs/manifesto/bayan-manifesto.md` require explicit owner approval and are checked against the compiler at every release (`cut.sh` gate in `0.6.1`).
9. After each minor release, run a post-release **performance, parity, and memory-safety** (ASan/LSan/Fil-C) comparison against **C, Zig, Rust, Go, and C# NativeAOT**, saving the dated report under `docs/audits/<date>-<version>-post-release-parity.md` and feeding regressions or gaps into the next series.

## At a glance

| Series | Theme | Status | Gate | Roadmap file |
|---|---|---|---|---|
| **0.1–0.5** | C# bootstrap, self-hosting, .NET exit, concurrency | Shipped (`v0.5.11`, 2027-01-01) | Shipped | [0.1–0.5 history](roadmap/0.1-to-0.5-history.md) |
| **0.6** | Safe memory, owned `Text`, true docs, coverage & measured speed | Next (`0.6.0` on release branch) | The shape matrix accepts no unsafe program | [0.6 roadmap](roadmap/0.6.md) |
| **0.7** | Derivation and language completeness | Planned | Every manifesto example not marked `planned` compiles | [0.7 roadmap](roadmap/0.7.md) |
| **0.8** | C headers, packages, targets | Planned | Lawh, Midad, and Dalil build from a lockfile with no C compiler installed | [0.8 roadmap](roadmap/0.8.md) |
| **0.9** | `std` | Planned | A CLI tool and a TCP server use only `std` | [0.9 roadmap](roadmap/0.9.md) |
| **0.10** | One IR: borrow checker and comptime | Planned | The new checker passes the shape matrix, or the `0.10.1` fallback is taken | [0.10 roadmap](roadmap/0.10.md) |
| **0.11** | Core `kit`: TLS, HTTP, databases, web, `intl` | Planned | The reference web service runs | [0.11 roadmap](roadmap/0.11.md) |
| **0.12** | Toolchain, IDE, verification | Planned | Incremental rebuild under 100 ms on the reference project; 100% coverage & mutation gates green | [0.12 roadmap](roadmap/0.12.md) |
| **1.0** | Freeze | Planned | No spec section is unbuilt without a post-1.0 label | [1.0 roadmap](roadmap/1.0.md) |

## 0.6: safe memory, owned `Text`, true docs, coverage & measured speed

Details: [docs/roadmap/0.6.md](roadmap/0.6.md).

| Release | P | Work | Done when |
|---|---|---|---|
| 0.6.0 | P0 | Owned `Text` (spec 033). Before tagging: fix the manifesto's `xs.sorted()` and `order.format()` examples | LSan clean; no existing `string` code breaks |
| 0.6.1 | P0 | Computed `Map<string, _>` keys and `StrBuf` frees (Q1400, Q1380); drift, grammar & manifesto owner-approval guards (landed); native function & method coverage counters (landed); shared content-hashed per-module `.o` caching in `bayan build` (unblocking Lawh's 68-program `src/kit` rebuilds); CI & build speedups (OD1 narrow `dev`-PR `golden-osx-arm64` to `run/`, `cli/`, `emit/`; OD2 / Plan 029 route `golden-linux-x64` → `wp1` and `golden-win-x64` → `wlt1` behind fork-PR guard + `BAYAN_RUNNERS`; unified `stage1`/`.cache/bayan`/`bayan-rt.o` caches & reuse of verified dry-run artifacts on `v*` tag push; split `other-osx-arm64` + `-O0` stage-0 in `pinned-bayan.sh`); post-0.6.0 full Claude audit fixes with regression tests & mutations; track all 158/158 production `src/` files in `tests/quality-baseline.json` and raise production line coverage from 87.54% to ≥90% | Leak ratchet falls; shared `.o` cache hits across programs; CI/build speedups active; no open HIGH audit findings; 158/158 `src/` files tracked at ≥90% line coverage |
| 0.6.2 | P0 | **Remaining drift & audit guards:** spec-tag probes, `STATUS` generated from `src/`, compiled manifesto examples, axiom-to-test table, and per-minor compiler + language-shape consistency audit checklist | A stale tag, unapproved grammar/manifesto edit, or open HIGH audit finding stops the release |
| 0.6.3 | P0 | **Coverage ratchet & CI tail:** move the landing coverage ratchet check into CI; remaining CI tasks of spec 039; red nightlies fixed | CI fails on any coverage drop; every nightly is green |
| 0.6.4 | P0 | Finish the shape matrix (plan 062, stage 1); checker tests of spec 032, R3–R8 | Re-adding three old bugs makes it fail |
| 0.6.5 | P0 | Harden the checker: unknown means refuse; close the Q1439 data race (plan 062, stage 2) | No unsafe program accepted, Q1439's three approved shapes included |
| 0.6.6 | P1 | Leak-free by construction (spec 036, remaining parts); Q1399, Q1413, Q1438, Q1440 | No known non-arena leak class |
| 0.6.7 | P0 | Speed & parity harness: map, string, allocation, and sort benchmarks plus memory-safety/parity checks against C, Rust, Zig, Go, and C# NativeAOT (establishing the reusable post-release harness); fix `Map`; trace the December check-time jump | `Map` within 1.25x of Rust; check time near 7.5 s, or the rise explained; post-release harness repeatable |
| 0.6.8 | P1 | Concurrency tail (027), with module-level `var Mutex<T>`; rest of decision 037's 0.6 queue; open round-4 rows; lints Q1186–Q1189 | Tasks ticked; every row decided |
| 0.6.9 | — | Downstream blockers (Lawh, Midad, Dalil, Harf) | Downstream repos build |

## 0.7: derivation and language completeness

Details: [docs/roadmap/0.7.md](roadmap/0.7.md). **Needs:** `0.6.5`. Built-in derives do not need comptime (spec 023, OQ13): they generate Bayān source, which `bayan expand` prints. `#n` is an item of spec 023.

| Release | P | Work | Done when |
|---|---|---|---|
| 0.7.0 | P0 | Generic methods, `static abstract`, `Self`, `const N` parameters, type overloads, retroactive conformance (#12) | `b.pick(3)` compiles |
| 0.7.1 | P1 | Module-local extensions (revision 0037); migrate `src/semantics/` | Bootstrap stages identical |
| 0.7.2 | P0 | Attribute declarations (#8); enum and union members, `tryParse`, conformance (#11); `enum open`, `extensible` (#6); `embed` (#7, P1) | `T.tryParse(v.name) == v` for every case |
| 0.7.3 | P0 | Derive pass, `bayan expand`; `tryX` from `x() fails`; `x()` from `xInto`, including `format()`; `Display`, `Order`, `Id` (#20a); identifier-case transforms | Spliced output gives identical C |
| 0.7.4 | P0 | `Builder`, `Patch`, `Field`; `Secret<T>` (#4); `@derive(Json)` on the existing reader, checking `requires` | JSON fuzzing clean; no secret in derived output |
| 0.7.5 | P0 | `sorted`, `reversed`, lazy queries (#15a); `except` on sequences (#5) | `users except null` narrows to `User` |
| 0.7.6 | P1 | Operator overloading, remaining patterns, subjectless `switch` (#10); `checked(expr)`, `small` mode (#2); `requires` on aliases and generics (#3) | Goldens pass |
| 0.7.7 | P1 | `provide` for clock, random, console, and log; effect aliases; `fs.restricted` (#16a) | A test runs on a fake clock |
| 0.7.8 | P1 | Derived law tests (#19b, part 1) | A broken `==` fails its law test |
| 0.7.9 | — | Downstream blockers | Downstream repos build |

## 0.8: C headers, packages, targets

Details: [docs/roadmap/0.8.md](roadmap/0.8.md). **Needs:** nothing from `0.7`, so it can run alongside it. It comes before `std.net`, TLS, and HTTP by decision 013 (2026-11-28).

| Release | P | Work | Done when |
|---|---|---|---|
| 0.8.0 | P0 | C header import as a tool that writes a readable `extern c` file (plan v0.4, I01); linker flags in `package.byn`; `@packed`, layout checks | OpenSSL's headers import |
| 0.8.1 | P1 | C boundary tail (plan 006, W2, W3, W7, W8); `extern` contracts (from 032, R9); remaining callback keys | `tools/clint.byn` enforces the rules |
| 0.8.2 | P0 | `package.byn` v2; git and path dependencies; `package.lock.byn` with commit and content hashes; `--locked`, `--offline`, vendoring; `std.semver` | Same input, same resolution on every host |
| 0.8.3 | P0 | `bayan pkg`; `uses:` effect grants enforced; `bayan audit` per dependency; `kit` delivery: `lib/kit`, `import kit.*`, its own version | A dependency cannot use an effect it was not granted; a test `kit` module imports |
| 0.8.4 | P0 | `bayan cc` with a bundled toolchain; no separate zig install (spec 034, C–D) | A clean machine builds |
| 0.8.5 | P1 | Cross-builds for the six release targets | One host builds all six |
| 0.8.6 | P1 | Static and shared libraries with a C header; JauntyQ interop pilot | A C program links one on three OSes; a Bayān program runs a JauntyQ query |
| 0.8.7 | — | Downstream repos move to lockfiles | The series gate |

A public registry opens only after `0.8.3`.

## 0.9: `std`

Details: [docs/roadmap/0.9.md](roadmap/0.9.md). **Needs:** `0.7` (derives, operators, `provide`).

| Release | P | Work |
|---|---|---|
| 0.9.0 | P0 | `std.time` (spec 021, phases 1b–5) |
| 0.9.1 | P0 | `std.io` readers and writers; `Deque`, `PriorityQueue`, `BitSet` in `std.collections`. P2: `Ring`, `Pool`, `NonEmpty`, typed indices |
| 0.9.2 | P0 | `std.fs` `Dir` handles; atomic file save (**from Lawh**), walk/ignore (**from Midad**), glob (**from Dalil**); rest of `std.path`, `std.text` (normalization from Midad, case-fold from Dalil), and `std.regex` string members |
| 0.9.3 | P0 | `std.net` (**spec first, none exists**): TCP, UDP, DNS, Unix sockets; `std.signal` |
| 0.9.4 | P0 | `std.codec`; zero-allocation `std.json` (tape/writer patterns from Midad); `std.encoding` |
| 0.9.5 | P0 | `std.crypto` (checksums from Dalil), `std.random`, `std.uuid`, `std.uri` (from Midad) |
| 0.9.6 | P1 | `std.cli` with `@derive(Args)`; `std.config` with `@derive(Config)`; `std.log`; `std.event` |
| 0.9.7 | P0 | `std.db` interfaces; `@derive(Row)` |
| 0.9.8 | P1 | `std.test`: snapshots, `bench`, saved property and fuzz cases. Grammar, leak, and coverage pass over all of `std` |
| 0.9.9 | — | Downstream blockers |

## 0.10: one IR, for the borrow checker and comptime

Details: [docs/roadmap/0.10.md](roadmap/0.10.md). **Needs:** `0.6.5`. The shadow stage only reports, so it may start any time after that. It comes before `kit` so that new borrow errors reach less code.

| Release | P | Work | Done when |
|---|---|---|---|
| 0.10.0 | P1 | §12 revision: `TypeInfo`, `FieldInfo`, `this.[f]`, `Op<T, E>` | Owner approves the text |
| 0.10.1 | P0 | IR in shadow mode (plan 062, stage 3) | `src/`, `lib/`, and the goldens lower. **Go/no-go** |
| 0.10.2 | P0 | IR checks moves and borrows (stage 4) | Matrix clean; no more false rejections than before |
| 0.10.3 | P1 | IR places drops (stage 5) | ASan, LSan, and Fil-C clean |
| 0.10.4 | P1 | Comptime interpreter with step and memory budgets | Same result at compile time and run time |
| 0.10.5 | P1 | User-written `derivation`, `xOp`, library diagnostics, program queries, `build.byn` generators | A user-written derivation matches the built-in one |
| 0.10.6 | — | Downstream blockers | Downstream repos build |

**Fallbacks.** If `0.10.1` is a no-go, keep the `0.6.5` checker and run comptime on the AST. If comptime slips, 1.0 ships with built-in derives only.

## 0.11: core `kit`

Details: [docs/roadmap/0.11.md](roadmap/0.11.md). **Needs:** `0.8.0` (OpenSSL headers), `0.8.3` (`lib/kit` delivery), `0.9` (`net`, `crypto`, `db`, `time`).

| Release | P | Work |
|---|---|---|
| 0.11.0 | P0 | `kit.tls`: interface first, OpenSSL 3 as the first backend, a vendorable backend evaluated. `kit.crypto` |
| 0.11.1 | P0 | `kit.http` HTTP/1.1 client and server, in-process test client; `kit.mime`. P1: HTTP/2 |
| 0.11.2 | P0 | `kit.db.sqlite`, `kit.db.pg`, `kit.db.migrate`; `kit.tz` |
| 0.11.3 | P1 | The `markup` block; `kit.web`: `Html` sink, HTMX attributes, `@derive(Form)`, routes, sessions, CSRF |
| 0.11.4 | P1 | `kit.intl`, **from Lawh**: language tags, plurals, digits, number and date formats |
| 0.11.5 | P1 | App hardening levels (`hardening:` in `package.byn`, decision 013) |
| 0.11.6 | P0 | Reference web service on HTTP, TLS, and a database, with pages if `kit.web` ships; leak and load tests |
| 0.11.7 | — | Downstream blockers |

UI (`Lawh`), editor (`Midad`), file manager (`Dalil`), and TUI (`Harf`) stay in their own repos.

## 0.12: toolchain, IDE, verification

Details: [docs/roadmap/0.12.md](roadmap/0.12.md). **Needs:** `0.10.2` (the checker must be settled before its speed is tuned). No new syntax.

| Release | P | Work |
|---|---|---|
| 0.12.0 | P0 | Incremental checks and builds on the per-module C cache; arena memory returned to the OS; plan 015 LOWs; test-result cache (020) |
| 0.12.1 | P1 | Public syntax API and stable `bayan query` schema |
| 0.12.2 | P1 | LSP completeness; debugging in Visual Studio and VS Code |
| 0.12.3 | P1 | Remaining shell and Python ported to Bayān (specs 015, 035) |
| 0.12.4 | P0 | **100% line, branch, and function coverage** (except lines marked with a reason); mutation engine and score in CI (037, 011, 012); remaining law proofs (001 and later); diagnostics and compiler/consistency audit |
| 0.12.5 | P0 | Benchmark, memory, compile-time, and leak baselines locked. P2: LLM eval baseline (025) |
| 0.12.6 | P2 | `wasm32` with WASI (plan v0.4, I05) |
| 0.12.7 | P2 | `sabk` debug backend: arm64 macOS, then Linux, then wider coverage (024) |
| 0.12.8 | — | Downstream blockers |

`sabk` continues alongside at any time. It never blocks a release.

## 1.0

Details: [docs/roadmap/1.0.md](roadmap/1.0.md).

| Release | Work |
|---|---|
| rc.1 | Freeze syntax, semantics, `core`, `std`, CLI flags, exit codes, and JSON schemas. `kit` starts its own semver at 1.0 instead of freezing (library tiers §2). Nothing is deprecated, so nothing is removed |
| rc.2 | Check every spec section against the compiler: built, or labelled post-1.0 |
| rc.3 | Independent security, memory, consistency, and bootstrap audit, with diverse double-compiling |
| rc.4 | Docs, tour, cookbook, bayan.run, offline bundle; every snippet compiles |
| 1.0.0 | All six platform archives verified on clean machines |

## After 1.0

**First `kit` waves, in order:**
1. Web: WebSockets and SSE, `kit.jwt`, `kit.auth`, `kit.compress` (inflate from Dalil), `kit.cache`, `kit.cron`, `kit.otel`, OpenAPI; message catalogs from Lawh (Fluent, XLIFF, pseudo-locales).
2. Formats: `kit.csv`, `kit.toml`, `kit.yaml`, `kit.xml`, `kit.archive` (from Dalil), `kit.markdown`.
3. Rest: `kit.mail`, `kit.term` (from Harf or separate package), `kit.diff` (from Midad).

**Then, unscheduled:**
- Browser wasm (JS calls through `extern`), `wasm64`, WASI Preview 2, the JS emitter.
- Native mobile; freestanding and kernels.
- Prose translation (owner decision, 2026-12-04).
- Scripting extras: process pipelines, warm native cache. Basic scripts already run today.
- `kit.calendar` (Hijri): needs its authority design first (spec 021, T13).
- SIMD vector types.
- REPL, `bayan doc`, `bayan migrate`, `model test`, `kit.llm`, and the tiny-LLM work (040).
- The [parking lot](plans/2026-11-05-005-parking-lot.md), each item on its own trigger.

## Code from downstream repos (Lawh, Midad, Dalil, Harf)

| Source repo & module | Goes to | When |
|---|---|---|
| Lawh `src/kit/io` atomic save (~770 LOC) | `std.fs` | `0.9.2` |
| Lawh `src/kit/locale`: tags, plurals, digits, number & date formats | `kit.intl` | `0.11.4` |
| Lawh `src/kit/locale`: Fluent, XLIFF, catalogs, pseudo-locales | New `kit` module (name to decide) | After 1.0 |
| Lawh `src/kit/locale`: Hijri (Umm al-Qura) | `kit.calendar`, as one authority among several | After its design |
| Lawh `src/kit/css` (~4,400 LOC) | Stays in Lawh until a second user needs it | — |
| Lawh `src/kit/ui`, `platform`, `driver`, `live`, `version` | Stay in Lawh | — |
| Midad `src/project/ignore.byn`, `walk.byn`; `src/spell/normalization.byn` | `std.fs` / `std.text` | `0.9.2` |
| Midad `src/lsp/uri.byn`, `json-tape.byn`, `utf8-check.byn` | `std.uri` / `std.json` | `0.9.4`–`0.9.5` |
| Midad `src/git/line-diff.byn`, `line-match.byn`, `hunk.byn` | `kit.diff` | After 1.0 |
| Dalil `src/folder/glob.byn`, `src/find/case-fold.byn` | `std.path` / `std.fs` / `std.text` | `0.9.2` |
| Dalil `src/ops/sums.byn` | `std.crypto` | `0.9.5` |
| Dalil `src/ops/inflate.byn`, `archive.byn` | `kit.compress`, `kit.archive` | After 1.0 |
| Harf `src/harf/` (`terminal`, `caps`, `keys`, `grid`, `styled-line`) | `kit.term` (or stays separate package like Lawh) | After 1.0 |

Each move follows the same steps:
1. Review the API against the grammar and the library tiers. A home the tiers do not list needs a revision first.
2. Move the code with its tests, and bring it up to Bayān's coverage, fuzz, leak, and three-OS gates.
3. Check the licence and version of any bundled data, such as CLDR.
4. Switch the downstream repo to the Bayān module and delete its copy in the same change, so there is never a second copy to maintain.

Until then each repo keeps using its own code. Nothing waits for these moves.

## If time runs short

Cut in this order: P2 rows, then `kit.intl`, `kit.web`, HTTP/2, comptime (`0.10.4`–`0.10.5`), then the LSP extras. Never cut a P0 row, the guards, coverage, or the audit.

## Owner decisions

| # | Question | Recommended |
|---|---|---|
| 1 | Comptime: planned for 1.0, but allowed to slip (P1)? | Yes |
| 2 | The `kit` waves above after 1.0? | Yes |
| 3 | `sabk` as P2? It continues, as you decided, but blocks nothing | Yes |
| 4 | An open HIGH finding blocks a minor? | Yes |
| 5 | TLS in `kit`? Decision 013 says `std.tls`; the library tiers say `kit.tls` | `kit.tls`: TLS changes faster than `std` may |
| 6 | Spec 039's OD1: fewer macOS goldens on pull requests, all of them on `main` and weekly? | Yes |
| 7 | Spec 039's OD2: self-hosted runners for pull requests? | Approved (2027-01-02): plan security isolation first (fork-PR gating, ephemeral runners, no secrets on untrusted PRs) |
| 8 | `Map` within 1.25x of Rust as the `0.6.7` target? | Yes, as a first step |
| 9 | Lift `kit.intl` into 1.0, without message catalogs or Hijri? | Yes |
| 10 | Leave `kit.css` in Lawh? | Yes: `kit.web` sends CSS to browsers and does not need an engine |
| 11 | 100% coverage by `0.12.4`, with marked exceptions? | Yes: some lines cannot be reached by a test |
| 12 | The library tiers list `kit.ui` in Bayān, but Lawh is its own repo. Point that row at Lawh? | Yes |

## Keeping this file true

1. Update the `State of` line whenever the order or a state changes. `cut.sh` refuses a stale one.
2. Finish a release's rows in order. Work from one series file at a time.
3. Once `0.6.2` lands, CI checks that no row comes before what it needs and that every open spec item has a row or an "unscheduled" line.
