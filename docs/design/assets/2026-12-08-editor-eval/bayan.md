<!-- Research worker report, 2026-12-08, read-only audit. Raw; not edited. -->


Summary:
1. Bayān is not ready for an editor. It has no way to call C (`extern`/`unsafe` exist only in the spec), so HarfBuzz, FreeType, GPU, windowing and tree-sitter are all out of reach.
2. Inline assembly is in the spec's Deferred appendix. The native backend (sabk) is an internal arm64 Mach-O phase 1 that the CLI cannot invoke.
3. The standard library covers files, globbing, JSON, linear-time regex and simple case mapping. It has no grapheme clusters, BiDi, normalization, character width, file watching, sockets or rope.
4. Fibers, channels and streamed child processes (what an LSP client needs) are complete only on the unmerged `feat/027-effects` branch, planned for 0.5.0. Threads come in phase 2; FFI comes in spec 023 phase 4, which has no tasks written.
5. The largest program is the compiler itself (about 125k lines, rebuilds itself in about 33 s, with no incremental build). Runtime speed is close to C. Of the 15 editor prerequisites ranked below, 1 is present, 7 partial and 7 missing.

---

# Bayān readiness for a Zed-like editor (assembly + Bayān)

Checkout: worktree `feat/027-effects` at eb2d7bbf71 (2026-12-08), 710 commits ahead of `dev` (a8f29318f6). `VERSION` is 0.4.4-dev; the installed `bayan` is 0.4.4. This is the first pass, so there is no diff against an earlier one.

## 1. C interop / FFI and assembly

- **FFI: missing.** `docs/bayan-spec.md` §18 is titled "FFI (not in 0.4)". It describes `extern c {}`, `@link`, `@cLayout`, `@exportC`, `T*`, `cstr`, `CImport`, and C callbacks switching to the thread stack. `docs/STATUS.md:120-121` marks `extern` and `unsafe` as spec-only. The 0.3.0 note there says `extern c {…}` is BYN1001 and an `unsafe {}` block is BYN1002.
  - Today the parser has `parseExternDecl` and modifier bits (`src/parser/decls.byn`, `nodes.byn:164`).
  - The only goldens are rejections (`tests/cases/diag/pointer-outside-extern.diag`, BYN1067).
  - Nothing in `src/emitter` lowers an extern.
  - I could not run a probe program: `bayan check /dev/stdin` returned BYN2014, and writing a scratch file would break the read-only rule.
- **Callbacks from C into Bayān: missing.** This is spec-only (§18 line 2538). Storing callbacks is also blocked inside the language: no function-typed fields or return types, and no `dyn (A -> B)` (§3.16, "Self-hosting gaps", spec lines 622-623).
- **Struct layout and pointers:** `@cLayout` and `@packed` are spec or plan items only (roadmap plan v0.2a lists `@packed`). `bitcast` on non-plain types needs `unsafe`, which does not exist yet.
- **Linking flags:** there is no `@link` and no `build.addCSource`. The driver passes its own C flags, for example `-g` at `src/driver/cc.byn:172`.
- **Where FFI is scheduled:** spec 023 item #17, phase 4. Its own done-when line is "A Bayān package links and calls a C library through `extern c`" (`docs/specs/023-spec-catch-up/023-spec.md:82,113-116`). The spec is approved, but the roadmap says "tasks not written" (`docs/bayan-roadmap.md:113`). Concurrency phase 3 (`@blocking` externs) waits on it: `027-tasks.md:546` says "after spec 023 #17 (`extern c`) has landed".
- **Assembly:** "SIMD types, inline assembly" are listed in spec Appendix B, Deferred (`bayan-spec.md:3019`).
  - Sabk (spec 024, "Status: done", phase 1) contains an arm64 encoder, a Mach-O writer and a register allocator under `src/sabk/` (2,052 source lines). The roadmap says "nothing in the driver or emitter calls it yet".
  - The `.s` files under `src/sabk/testdata/` are fixtures for checking the encoder.
  - The runtime itself has asm fiber switching (`runtime/bayan-rt.c` on this branch; the latest commit is about the asm fiber backend under Fil-C).
  - The only practical way to get hand-written asm into a program would be patching the C runtime. That is not supported.

## 2. Std library coverage for an editor

`lib/std/` totals 2,796 lines, including tests. Builtins are listed from `src/semantics`.

| Need | State | Evidence |
|---|---|---|
| Files read/write, copy, rename, mtime | present | `Io.readFile/readText/writeFile/createDirectory/listDir`, `Fs.copy/rename/fileSize/modified/realPath` |
| Directory walk | partial | `Io.listDir`; `std.fs.glob` (`lib/std/fs/glob.byn`, 64-level limit, sorts with insertion sort) |
| File watching | missing | no inotify/FSEvents/ReadDirectoryChangesW in `runtime/bayan-rt.c`; listed as an FFI need in `docs/handoffs/2026-11-23-rein-ide-needs.md` P1 |
| Processes | dev: blocking only; branch: streamed | dev has `Io.run/runBatch`, which wait for exit. The branch has `Io.start`, line streaming and stdin write (`tests/cases/run/child-stream-lines.byn`, `child-stream-fixed-size.byn`) |
| JSON | present | `lib/std/json/reader.byn`, `value.byn` (`Json.encode`) |
| Regex | present (RE2-style) | `lib/std/regex/regex.byn`, 706 lines, Pike VM, no backreferences or lookaround |
| UTF-8 | present | strings are UTF-8, `runes`, `Utf8.decode`, `utf16` view |
| Case mapping | partial | simple mappings from UnicodeData 16.0 (`bayan-rt.c:728`); no full or special casing found |
| Graphemes, normalization, BiDi, East Asian width | missing | spec line 212: "not in 0.4: … `graphemes`"; §16.4 puts `normalized`, `words`, `graphemes` in `std.text`, which does not exist. I found no BiDi or width code. The lexer only rejects BiDi control characters (spec line 76) |
| Collections | partial | `List`, `Map` (SipHash), `StrBuf` with `insert`; no rope, gap buffer or tree |
| Time | present (0.4.3) | `Time.now`, `Io.monotonicNanos`, `std.time.Uptime`, `Duration` (spec 028) |
| Threads | missing | spec 027 phase 2 has 2 of 97 tasks ticked |
| Fibers, channels, cancel | branch only | spec 027 phase 1: "complete at 164 of 164 phase 1 tasks" (`027-tasks.md:582`). The `dev` runtime has 0 matches for "fiber"; this branch has 373 |
| Async I/O | branch only | `Io.Evented`, single worker (027 R12) |
| Allocators, arenas | partial | `Arena` with `reset`, `context.allocator`, `provide` limited to `alloc` (STATUS:43). `Pool`, `FixedBuffer`, `Page` from §9.2 are not in the builtins list |
| Sockets | missing | the handoff marks them missing |

## 3. Language maturity

| Area | State | Evidence |
|---|---|---|
| Generics | partial | §11 "(partial in 0.4: no generic methods on types, no calls to generic interface methods)" |
| Interfaces | present | §3.15 has no 0.4 limitation tag |
| Closures | partial (major gap) | §3.16: captures by copy only, cannot be stored or returned, no `dyn`, no `where/select` |
| Error handling | present | error sets, `fails`/`try`/`catch`, `Result` (M5); extensible error sets in spec 026 |
| Ownership | present | `unique`, moves, region analysis, debug-mode owner checks (§9.3) |
| `unsafe` | missing | STATUS:121 |
| Comptime | missing | §12 "(not in 0.4)" |
| Derivations, `@derive` | missing | STATUS:64 |
| Compile speed | slow | `bench/results/32330daf-baseline.txt` (dated 2026-11-05): clean self-build 32.6 s, one-file rebuild 30.3 s, against the §21.3 target of "under 100 ms" |
| Debug info | partial | `#line` back to `.byn` (`src/emitter/cprint/cctx.byn:92`), `-g`, so lldb/gdb step through the C. No native DWARF |
| Profiler | missing (none found) | only `bench/` scripts and the `BYN_ALLOC_STATS` counters |
| Package manager, lockfile | missing | `deps` is a known manifest key (`src/semantics/manifest.byn:523`), but I found no resolver. The lockfile is spec-only (STATUS:62) |
| Platforms | present | release archives for linux, macos and windows, each on x64 and arm64 (`CHANGELOG.md` 0.1.0) |
| WASM | partial | `wasm32-wasi`, `main` only (`src/driver/cc.byn:29-63`); any `suspend` function is BYN6012 on wasm32 (spec line 1830) |

## 4. Tooling

- **Language server:** `bayan-lsp`, 6,421 lines (`editors/language-server/`). It handles completion, definition, hover, rename, signatureHelp, documentSymbol, workspace/symbol, diagnostics and didChangeWatchedFiles. It peaked at 81 MB (roadmap, 0.2.0).
- **Formatter and fixes:** `bayan format` and `bayan fix` (0.3.2).
- **Tests:** `bayan test` with coverage, mutation and leak-checking. The test-result cache (spec 020) has 0 of 31 tasks done.
- **Editors:** a VS Code extension and a Visual Studio one (`editors/vscode`, `editors/visualstudio`).
- **Docs:** a 3,025-line spec, STATUS, DIAGNOSTICS and `bayan explain`. `bayan doc` is not built (023 #24).

## 5. Gaps and what is in flight

- **Spec 027 (concurrency):** "Status: draft"; phase 1 ships in 0.5.0 and phase 2 comes after it (`027-parity.md:4`). Phase 1 is done on this branch and not merged into dev. Phase 2 (one worker per core, `Arc`, `Mutex`) has its plan approved (T142) and 95 tasks open. The phase 3 plan (T143, blocking externs) cannot start until FFI exists.
- **0.5.0:** 027 phase 1 plus 023's units and `Uptime` (027-spec D1). Units already shipped in 0.4.3.
- **Spec 023 (catch-up):** approved 2026-11-16/17, no calendar date. Its phases cover numerics and tooling blockers (1), `provide`, `Io.Simulated` and property tests (2), closures, events and `std.time` (3), FFI and `@derive` (4), and the rest after the 0.4 cut (5-6).
- **Roadmap order:** rev 0024 numeric conversions, then plan 015, then 023 alongside sabk, then 020, sabk, 015 tooling, round-4 design, concurrency, `std.text`/`graphemes`, plan v0.4 "Interop and targets". "Nothing here has a calendar date" (`docs/bayan-roadmap.md:105`).
- **Dated releases so far:** 0.1.0 on 2026-11-02 through 0.4.3 on 2026-12-02. That is about one release a week, but most of the work went into self-hosting.
- **First consumer:** the IDE work already chose Bayān only for the core and left the UI to the web side: "Not needed from Bayan: UI (Monaco, xterm.js…), syntax highlighting (vscode-textmate)" (`docs/handoffs/2026-11-23-rein-ide-needs.md`).

## 6. Largest real programs

- **The compiler:** non-test source lines are lexer 4,279, parser 13,055, semantics 51,467, emitter 14,274, driver 40,236 and sabk 2,052, about 125k in total, plus about 33k of tests. `bootstrap/bayan.c` is 16.4 MB.
- **Other Bayān code:** tools and examples about 22.7k lines (`tools/selfhost/result-cache.byn` is 7,297), the language server 6.4k, std 2.8k.
- **Compiler build performance:** stage 2 self-build took 33.46 s on macOS arm64 (`docs/bayan-progress-log.md:679`). Peak memory was 2.94 GB at 0.3.0 and about 1.0-1.4 GB after plan 014 (`progress-log:282,292`).
- **Runtime benchmarks** (`bench/results/32330daf.txt`, ratio to C, lower is better): hash 1.05x, parse 0.75x.
- **027 IDE ping benchmark** (Linux, `progress-log:31`): median 27-29 µs per ping, 1.9 MB peak memory.
- **Interactive programs:** none exist. No GUI, terminal UI or long-running text-editing program was found.

## 7. What Bayān needs before an editor makes sense (ranked)

| # | Requirement | State | Evidence |
|---|---|---|---|
| 1 | C FFI (`extern c`, `@link`, pointers, `unsafe`) | missing | §18; STATUS:120-121; 023 #17 has no tasks |
| 2 | C-to-Bayān callbacks and stored function values (event loop, tree-sitter, platform delegates) | missing | §18 l.2538; §3.16 gaps |
| 3 | `@cLayout`/`@packed` struct layout (GPU vertex buffers, OS structs) | missing | §18; plan v0.2a |
| 4 | Text shaping and BiDi (HarfBuzz, fribidi/ICU); needs #1 | missing | no `std.text`; no FFI |
| 5 | Grapheme clusters, normalization, East Asian width | missing | spec l.212, §16.4 |
| 6 | Rope or piece-table and generic containers with methods | partial | `List`/`Map` only; no generic methods on types (§11) |
| 7 | Streamed child stdio for an LSP client | partial (branch) | 027 phase 1, unmerged; 0.5.0 |
| 8 | Fibers, channels, cancellation | partial (branch) | `027-tasks.md:582` |
| 9 | OS threads for parse and highlight off the UI thread | missing | 027 phase 2, 2 of 97 tasks |
| 10 | File watching | missing | handoff P1, needs FFI |
| 11 | Linking asm objects or inline asm | missing | Appendix B; sabk not wired in |
| 12 | Fast edit-compile loop | missing | 30 s rebuild against 100 ms target |
| 13 | Debugger support | partial | `#line` + `-g` through C |
| 14 | Third-party packages and lockfile (tree-sitter grammars, bindings) | missing | STATUS:62 |
| 15 | Files, JSON, regex, time | present | `lib/std/*`, Io/Fs builtins |

Verdict: the bottleneck is #1-#3. Without FFI, every GPU, window, font, shaping and parsing dependency would have to be reimplemented in assembly, or the editor written in C with Bayān used only for logic. Even that split needs FFI, because Bayān cannot export to C or import from it today. A sensible start would be after spec 023 phase 4 lands and 027 phase 2 merges, and the docs give neither a date.

Not fixed, just noticed: the stdlib table in STATUS.md says it is generated from `csharp/…/BuiltinMembers.cs`, which no longer exists after 019b. It is out of date: it lacks `Fs.*` and `Io.start`.
