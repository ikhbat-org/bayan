# Memory and disk leaks

Version: 0.6.0-dev (matches `bayan --version`)

Every Bayan memory or disk leak found so far, what caused it, and the rule that keeps it
from coming back. Read this before writing anything that walks directories, watches files,
caches, buffers child output, recurses on input, or runs for longer than one command.

## Incidents

| Date | What happened | Cause | Fix |
|---|---|---|---|
| 2026-10 (twice), 2026-11-06 | `bayan-lsp` grew past 200 GB on mb1 and the machine killed parallel workers | `Workspace.IndexFolder` indexed every `.byn` under the root: 2.33M files, 1.27M of them in `.worktrees/` and 1.05M in `tmp/`. The client's `**/*.byn` watcher then loaded every new mutant and staging copy. | `fix/lsp-index-bound` (100fbcba): skip hidden, `tmp` and build dirs and symlinks, ignore watcher events there, budgets of 20k files / 256 Mi chars / 4 MiB per file. Peak on the real repo dropped to 41–81 MB. |
| 2026-11-05 | Long mutation recordings crashed the test host on mb1 | Homebrew dotnet GC crash under long runs | Run them on wp1 |
| 2026-11-06 audit | 66.9 GB in 132 `.worktrees`, 18.4 GB in `tmp/ignored-*` | Worktrees with test output under `tmp/` could never be retired | `cow-worktree.js`: files under a `CACHEDIR.TAG` dir no longer block removal; Bayan tags its caches |
| 2026-11-18 | zig's global cache reached 500+ GB on mb1 | `zig cc` used zig's default global cache, which zig never trims | 019 T17d: the driver's own `<cache>/zig`, `o/` capped at 2000 entries, none younger than 10 minutes removed (catalog below) |

## Rules

1. **Every walk is bounded.** A directory walk skips hidden dirs, `tmp`, `.worktrees`, build
   output and symlinks, and has a file, byte and directory budget. Cross the budget → stop and
   log one line, never keep going.
2. **Every watcher filters like the walk.** An event for a path the walk would skip is ignored.
3. **Every cache evicts.** It has a size or entry cap with LRU eviction (`programs/` and `runtime/` share one cap), a sweep for staging
   left by killed processes, and a `CACHEDIR.TAG` in `v1/` (never the `$BAYAN_CACHE` root, which a user may share).
4. **Child output is never buffered whole.** Keep a head and tail (`BoundedCapture`), or
   stream it. Waits after a kill have a timeout.
5. **Recursion on input has a depth cap** (lexer, parser, type walks). Past the cap: a
   diagnostic, not a stack overflow.
6. **Retained per-item state is proportional and counted.** A budget counts what is kept, not
   just its source size. Closed or unopened documents keep only what the index needs.
7. **Temp dirs are removed in `finally` and swept on start** (entries older than 24 h), because
   a killed process never runs its `finally`.
8. **Long-lived processes get a memory-bound test** that fails when the bound breaks. No release
   ships without them green (see *Release gate*). 2026-11-20 (Decision, Fable for the owner, spec 019 T43): the golden
   runner bound is sampled on shard 1/12 of `tests/cases` by the release gate and on the full tree every night
   (`laws-nightly.yml` job `golden-bound`, `scripts/ci/nightly-modes.sh --mode bound`, Linux and macOS): a hosted runner
   took 889 s for one twelfth of the tree at `--jobs 3`, so the full tree needs about 3 hours there.
9. **Builds don't leave servers behind.** Scripts that run `dotnet` set
   `MSBUILDDISABLENODEREUSE=1` and `DOTNET_CLI_USE_MSBUILD_SERVER=0`.

## Process ceiling

Since plan 033 (owner, 2026-12-13, after a 100,000-line probe reached 71.5 GB and froze mb1) every Bayan program, the
compiler included, panics when its process footprint passes a ceiling instead of taking the machine down:

```
panic: memory limit exceeded: this process holds 4.1 GB, the limit is 4 GB (set BAYAN_MAX_MEMORY, e.g. 16G, or 0 for no limit)
```

- **Default:** 4 GiB. A self-build of the compiler peaks at about 1.7 GB resident (Linux x64, 2026-12-13).
- **Variable:** `BAYAN_MAX_MEMORY`, read once: bytes, or a number with `K`, `M` or `G` (either case, 1024-based); `0` is no
  limit; a value that is not a size keeps the fallback below and prints one `bayan: BAYAN_MAX_MEMORY=<value> is not a size; using
  4G` line (naming the fallback).
- **Order (plan 036):** `Memory.setLimit(bytes)` in code, then `BAYAN_MAX_MEMORY` when set and not empty, then the package's
  `memoryLimit` (`package.byn`, baked into the executable; not allowed in a library), then 4 GiB. `Memory.limit()` reads the
  ceiling in force (`0` for none); a trip after `Memory.setLimit` ends `(set by Memory.setLimit)`. The compiler's own
  `src/package.byn` sets `memoryLimit: "16G"`.
- **Test processes:** `bayan test`, mutation runs and the golden runner give each test process `BAYAN_MAX_MEMORY=2G` unless its
  package sets `memoryLimit` (a run case's `.env` wins). An inherited `BAYAN_MAX_MEMORY` reaches neither them nor the C compiler;
  `bayan run` passes it on.
- **What counts:** the footprint the OS reports (macOS `phys_footprint`, Linux `VmRSS + VmSwap`, Windows `PrivateUsage`),
  read after every `min(64 MiB, limit/16)` bytes a thread asks the general allocator or an arena for. wasm32 is not checked.
- **After a trip:** the panic is an ordinary one; the ceiling first rises by 256 MiB, so a leak that keeps going trips again.
- **Raising it for big builds or data:** `BAYAN_MAX_MEMORY=16G bayan build …`, or `0` to turn it off. The sanitizer and
  Fil-C cells (`scripts/hardening/sanitize.sh`, `filc.sh`) export `BAYAN_MAX_MEMORY=0`.
- **It is not a test cap.** Heavy runs still go to wp1 under `systemd-run --user --scope -p MemoryMax=…` (AGENTS.md).
- **Tests:** `run/memory-limit-exceeded` (64M), `run/memory-limit-off`, `run/memory-limit-malformed`, the size parser and the
  plan 036 order in `runtime/tests/memory-limit.c`, `run/memory-set-limit`, `run/memory-set-limit-off`, `run/memory-limit-baked`,
  `run/memory-limit-env-over-baked`, `manifest/memory-limit-*`, and the gate block `bound: memory-ceiling` (dies with the message,
  peak under 200 MB).

## Catalog (2026-11-06 audit)

Severity: HIGH = unbounded growth reachable in normal use; MEDIUM = bounded only by input size
or by luck; LOW = small or one-shot. Source reports: `tmp/leak-audit/*.out` (scratch, not kept).

### bayan-lsp

| Sev | Leak | Status |
|---|---|---|
| HIGH | Whole-tree indexing, watcher loads mutants (incident above) | fixed, `fix/lsp-index-bound` |
| HIGH | Close re-read files from disk and kept them forever, ignoring exclusions and budgets | fixed, `fix/review-2026-11-06-1` |
| HIGH | Retained state per file is 10–80× its text (tokens, diagnostics kept for closed files) | fixed, `fix/lsp-leaks` L1 |
| HIGH | Stack overflow from nested interpolation (Lexer) and member chains (`TypeOfReceiver`) | fixed, `fix/lsp-leaks` L2 |
| MEDIUM | `_chars` budget drifted on edits and reloads | fixed, `fix/review-2026-11-06-1` |
| MEDIUM | Folder delete or rename left the old subtree indexed and skipped the new one | fixed, `fix/lsp-leaks` L3 |
| MEDIUM | `Invalidate` kept replaced documents alive (2.9× after watcher storms) | fixed, `fix/lsp-leaks` L4 |
| MEDIUM | No cap on open-buffer size (32 MB didOpen → 1.09 GB) | fixed, `fix/lsp-leaks` L5 |
| MEDIUM | No cap on diagnostics; JSON-RPC body buffer never shrank | fixed, `fix/lsp-leaks` L6 |
| LOW | Body allocated from the header up front (256 MiB); truncated stream crashed | fixed, `fix/lsp-leaks` L7 |
| LOW | Walk time unbounded on roots with few `.byn` files | fixed, `fix/lsp-leaks` L8 |
| LOW | One file through two paths (symlink) became two documents | fixed, `fix/lsp-leaks` L9 |

### CLI and compiler

The C# CLI rows of the 2026-11-06 audit (M1–M7, the compiler identity memo, the compile slots, `AstDump`) left with the C#
compiler in spec 019b; they are in this file at the tag `csharp-final`. The self-hosted driver's bounds are the `bound: `
blocks of `src/driver/bounds.byn` (release gate, second line).

| Sev | Leak | Status |
|---|---|---|
| MEDIUM | Parser and ownership analysis recurse with input depth | parser fixed (Wave 2.2): `src/parser/` caps recursion at `maxParseDepth = 512` (`maxScanDepth = 256` for speculative type scanning) and reports `BYN1305` (`tests/cases/diag/parse-nesting-too-deep.byn`); ownership analysis recursion still open |

### Native runtime and selfhost

| Sev | Leak | Status |
|---|---|---|
| HIGH | `General` allocator never frees (Q31); selfhost stage1 reached 2.4 GB | decided: option (a), an arena per phase (Q31 note). Done for `mutate` re-binds (plan 012, `schemataRebinds`/`schemataMarkOf`: an arena per site): `std-json.byn` 2,490 MB → 23 MB, all run inputs in one process 5,541 MB → 179 MB (max RSS, macOS, 2026-11-13; `SelfhostDefaultT10Tests.MutateOfALargeInputStaysBounded` (C# test, removed by 019b; archived at csharp-final)). Done for the region-summary fixpoint and the cache size reads (plan 013): `check` of the driver 2,629 → 781 MB (macOS), 2,705 → 840 MB (Linux); `doctor` over 64 × 4 MB 543 → 33 MB; `src/driver/bounds.byn` "bound: check of the driver stays under its plan 014 bound" and "bound: doctor of a 256 MB cache stays under 100 MB". Done for `analyzeRegions` and every summary pass, each run in an arena, undone and rerun in `General` when it fills a `changedFields` memo entry or a diagnostic (plan 014), and `sweepStale` tests the prefix before building paths: max RSS of bayan alone (fake zig), macOS / Linux, check 743 → 396 / 841 → 472 MB, `--emit-c` 1,026 → 678 / 1,155 → 786 MB, `build` 1,072 → 699 / 1,168 → 798 MB (2026-11-14). The 1.7 GB `build` figure was the `zig cc -O2` child (1,663 MB), not bayan. Linux break-tests of `src/driver/bounds.byn` "bound: check of the driver stays under its plan 014 bound" (bound 560 MB, bayan-test01, 2026-11-14): region arena off 628 MB, summary arena off 2,506 MB; both fail. `t42AnalyzeRegions` and `t42SummaryInArena` stay in `General` when a bag is the sink (plan 015; without it 10 of the 73 earlier bagged region cases print freed memory, the bagged `tests/cases/sem/SelfhostSemanticsT25Tests/RegionsInABagKeepTheirDiagnostics*` cases). Done for the frontend before the C compiler (plan 015 phase B): `build` (without `--emit-c`, which stays in `General`, 1,038 → 689 MB on macOS) and `run` compile, emit and prepare the output in one arena freed before `t9Build` starts zig, keeping only the C source, output path, program name, verbose `shown` line and timings; on Linux bayan holds 21/29 MB when zig starts (was about 800 MB) and bayan + zig peak 2,241 → 1,437 MB, bayan alone 831 → 977 MB (arena lists keep every grown capacity); macOS keeps freed chunks charged to the process, so it gains nothing there (bayan alone 700 → 1,010 MB); `src/driver/bounds.byn` "bound: build frees the frontend before the C compiler starts" (Linux, bound 100 MB; 788/801 MB with the arena reverted). Done for `analyzeEffects` (plan 015 phase D, `t42AnalyzeEffects`: an arena, rerun in `General` on any diagnostic): `check` of the driver 466–471 → 422–434 MB (Linux), 393 → 388 MB (macOS). Open: `t6EmitFunction` (175 MB), `test`/`mutate`/`dist` still build with the frontend alive, macOS chunk release (`work/todo.md`). Done for `List` and `Map` locals under `General` (Q1229, plan 031, decision 021): an owning local releases its `List` or `Map` storage (also inside structs) when its block ends, on `move`, on return and when a place holding one is assigned over; an 800 KB `List<i64>` filled 2000 times peaked at 1,569,668 KB as a local, moved into a field or assigned over, 13,016–13,052 KB after (Linux x86-64, safe); `src/driver/bounds.byn` "bound: list-drop: …" (bound 64 MB); the driver's self-build (`build --emit-c` of `src/driver`) 1,261,120 → 989,888 KB. Done for optionals, unions, tuples and fixed arrays holding one, call results never bound, `m[k] = v` and `a[i] = v`, and `scope` body locals (Q1380 leftovers, plan 032): 500 rounds of 800 KB lists peaked at 1,177,868 KB held by an optional, a union and a tuple, 785,804 KB as unbound call results, 785,488 KB stored over map entries and array elements, 393,864 KB as `scope` body locals; after, 3,920 / 3,152 / 6,224 / 2,560 KB (Linux x86-64, safe, 2026-12-12); `src/driver/bounds.byn` "bound: drop-leftovers: …" (bound 64 MB each). Still leaking: `StrBuf` (Q1380), `Owned<T>` (fixed 2026-12-20, plan 058 task 5), `Result` and error values holding a list, parts a `switch move` arm does not bind, call results in loop conditions, iterables and switch subjects or read into a string or span. Done for interpolation temporaries and plain local strings (plan 034): a `var string` local whose every stored value is an interpolation or a literal and whose every read copies or compares frees its old block on reassignment, and the interpolation's temporary no longer abandons growth blocks (bound "bound: string-frees: …", 64 MB; its before/after peaks are recorded when it runs on wp1). Still leaking after plan 034: struct fields, including `ref this` fields (until 0.6), list elements, map values and tuple items; parameters of any modifier; locals that fail rules 1 to 5; the last value of every owned-text local when its block ends; strings from `StrBuf.finish()`/`asString` of a user `StrBuf` and user `StrBuf` growth (Q745, Q1380); interpolation results never stored in an owned-text local (their growth blocks are freed, the final block is not). Spec 033 in 0.6.0: a `Text` (`Text(x)`, or `.copy()` where a `Text` is expected) frees its block when it is assigned over and when its owner is dropped, as a local, field, list element, map value, optional, tuple item or union payload (`leak-shape-text-reassign`, `leak-shape-text-exits`, `leak-shape-text-places`; `src/driver/bounds.byn` "bound: text: …", 64 MB); the operations that return an allocated `string` are unchanged until spec 033 R5, so the `string` leaks above stay |
| HIGH | zig's global cache grew without bound (500+ GB on mb1, 2026-11-18) | fixed, 019 T17d: with `ZIG_GLOBAL_CACHE_DIR` unset the driver gives each `zig cc` `<cache>/zig` and, before the compile, removes the oldest entries of its `o/` by write time past `zigCacheEntries` = 2000 (each build adds one or two entries, so this keeps about 1000 recent builds, the same order as the 4000-program cap), never one written in the last 10 minutes (`zigCacheMinAge`, `evict`'s guard, so a concurrent `zig cc` keeps its entry; zig's own libc and compiler_rt entries may age out and be rebuilt); a set `ZIG_GLOBAL_CACHE_DIR` is passed through and never trimmed |
| MEDIUM | 012 driver `.bayan-staging-*` left beside output; dSYM, non-recursive remove | fixed, 017 T9: the driver stages under the cache's `v1/tmp/` and `sweepStale` removes what a dead build left |
| MEDIUM | `Io.run` buffers child output whole, then copies (2× peak) | fixed, 008 W1 (Q1227) & Wave 2.2: with `timeout:`, `Io.run` keeps each stream's first and last 64 KiB around one `… N bytes omitted …` line, as `BoundedCapture` does; a test printing until killed peaks at 39 MB through the stage-2 driver (40416 KB, the highest of three runs on macOS, 2026-11-12; bound 300 MB; was 4619 MB; `src/driver/bounds.byn` "bound: a test printing until killed stays under 300 MB and reports the elided bytes"). Without `timeout:` every byte is still kept, by design, and Wave 2.2 accounts `byn_capture_add`/`byn_bytes_reserve` through `byn_mem_note` so `BAYAN_MAX_MEMORY` caps untimed capture (`bound: untimed Io.run capture respects BAYAN_MAX_MEMORY`); exported golden program runs (spec 019 T17b2c, `goldenProgramRun`) capture whole output, bounded by the case time limit only (their case child is killed at it, the runner's capture of that child staying at 64 KiB per half) |
| MEDIUM | `StrBuf` growth abandons old blocks (Q745 by design); ~2× under `General` | fixed 2026-12-22 (Q1380) for blocks nothing viewed: a `StrBuf` owns its block wherever it lives (local, list element, result, by `ref`) and grows it in place; `finish()`/`view` marks the block itself (one byte past its capacity), after which growth takes a fresh block and the viewed one stays with its text |
| MEDIUM | `Symbol` intern table never shrinks (spec 008 R10, by design) | accepted |
| LOW | Error paths in `byn_io_read*`/`list_dir` skip frees; `io_read` buffer not shrunk | fixed for error paths (`runtime/bayan-rt.c`: `byn_io_read`, `byn_io_read_text`, `byn_io_read_stdin*` call `byn_release` on failure, `byn_io_list_dir` calls `byn_list_dir_free` on failure; regular files pre-size to `st_size + 1`); unseekable `io_read` geometric growth is not shrunk (accepted, ≤ 2×) |
| LOW | Arena resize always copies (≤ 2× geometric) | accepted |
| LOW | Caught panic skips `byn_arena_free` of unwound frames | open, todo |
| LOW | Owned payload in an error `Result` never dropped (Q311) | fixed for caught errors, `fix/q311-error-payload-drop` (2026-12-15): a `catch` handler releases the `List` and `Map` fields of the caught error's case when it ends (fall-through, `return`, `break`, `continue`; a failure exit keeps it, so `fail e` hands it on), through `bynh_rel_err_<codes>` helpers. LSan on wp1: `run/validation-error-composed` 160 → 0, `validation-error-partial` 160 → 0, `validation-violations` 320 → 0 bytes; `run/error-payload-drop` (1000 caught 100-element lists) 64 bytes, 1,024,192 with the release off. Still leaking: a handler that may keep the error (returns, stores or passes it, `move`, a lambda, `switch move`), a handler in a generator or a `scope` body, a non-rethrow failure out of a handler, an error value held outside a `catch` handler, and string fields (spec 033) |
| LOW | Every program leaked its argument array (`byn_args`), each `fuzz` input was copied and never freed, `Regex.matches` dropped its match slots (32 bytes per call) | fixed, `fix/lsan-byn-args` (2026-12-15): the runtime frees the array at exit (`byn_args_free` via `atexit`), the emitter borrows the fuzz input from the runtime, `matches` holds the result in a local; LSan over the golden `run/` cases on wp1: 623 → 181 leaking programs, ratchet lowered to match. Still leaking: strings (99.98% of the measured bytes; spec 033) and the small list, map, arena and channel leaks in the 181 rows |
| LOW | `Owned<dyn I>` moved into a struct field or list element never dropped (`run/owned-dyn-debug`, 24 bytes under LSan) | fixed, `feat/owned-dyn-cleanup` (Q1329 (6b)): an `Owned<dyn I>` in a field, list element, map value or optional is released with its owner and its vtable `drop` releases what the conformer holds; ratchet row removed; 10,000 rounds of two boxes holding 8 KB lists peak at 1,696 KB (162,288 KB with an empty vtable `drop`; macOS arm64, safe, 2026-12-15); `src/driver/bounds.byn` "bound: owned-dyn-field-no-leak: …" (bound 16 MB) |
| MEDIUM | Golden runner (`bayan test tests/cases`, spec 019): the runner and its `--golden-worker` children over the full cases tree, child output, scratch dirs | bounded, 019 T9a/T9b: runner and each worker under 15 MB, no scratch dir left in `tmp/` (macOS arm64, 2026-11-17: runner 9.3–10.0 MB, largest worker 9.6–9.8 MB; Linux x64 VM, one run: runner 9.4 MB, largest worker 9.6 MB; `tmp/cache` is the program cache, kept, not scratch); in the *Release gate*. 2026-11-21 (019 golden-mem): the runner kept 5.4 KB a case for 422 bytes of JSON (the report's ~60 JSON pieces a case, a second copy of the results and of the case list, a field list per listed line); the report is now built in an arena, each JSON entry in one of its own, so the runner's max RSS with a fake driver (macOS arm64, `--jobs 2`) went diag/ 13,136 → 12,736 KB, lex/ 141,984 → 48,752 KB, full tree 265,888 → 88,560 KB, shard 1/12 29,568 → 13,408 KB; the full tree is still over 15 MB (about 1.9 KB a case: the results, the JSON held whole and its `StrBuf` growth); test block "the runner over 12000 generated cases …" (bound 56 MB, 83,040 KB with the change reverted). Decision 2026-11-21 (owner): the full-tree runner bound is 15 MB + 2 KB per case (about 95 MB at 41,125 cases), shard 1/12 keeps 15 MB; the worker bound stays 15 MB while its growth is measured (the bound test prints the worker `k:next` and the case indexes of its running batch at its peak); streaming the results is in `work/todo.md`. The worker peak was set by staged cli inputs (`goldenCliPlace` kept every input file of a case): it now holds one file at a time, and `FeaturesMatchesTheCSharpCli-13` (7,615,584 bytes in 253 files) went from a largest worker of 21,840 KB to 3,600–4,144 KB, runner 10,944–11,248 KB (macOS arm64, 2026-11-21, three runs; test block "bound: cli/SelfhostDefaultT2Tests/FeaturesMatchesTheCSharpCli-13 …") |
| — | Sabk (spec 024 phase 1): object buffers, liveness, allocation and the soundness check | bounded by construction: the Mach-O writer holds one growing buffer per object and nothing else (T6; `List` has no capacity argument, `macho/writer.byn:169`); liveness (T8) and the checker (T11) are iterative worklists, and nothing in `src/sabk/` recurses over input (`ra/lower.byn:11`); the end-to-end test writes only `tmp/sabk/` |
| — | Fiber stacks (spec 027 Decision 1): 1 MiB reserved per fiber (`BYN_FIBER_STACK`) plus a guard page, committed on touch; freed stacks go to a per-thread cache of 16 (`BYN_FIBER_CACHE_MAX`), the rest are unmapped | bounded by `scope(limit:)` and the cache: resident stack is what the live fibers touched plus what the 16 cached stacks touched before (the cache does not release pages, so at most 16 MiB stays after a burst of full stacks). Linux x86-64, 2026-12-08 (ccc), 10,000 spawns each filling and reading back a 16 KiB `stackalloc`: `limit: 8` peaks at 1,696–1,700 KB, uncapped at 202,264 KB; with 512 KiB per child, `limit: 8` 5,672 KB, `limit: 64` 34,572 KB, and the same for a cache of 0, 16 or 64 (the peak follows the live fibers); after a `limit: 64` burst of 512 KiB children the process keeps 1,728 / 9,984 / 34,756 KB with a cache of 0 / 16 / 64; 10,000 16 KiB spawns take about 365 ms with no cache and 275 ms with 16 (64: no faster). When a program uses fibers, `main` runs on one of these stacks too, so a `stackalloc` of 1 MiB there faults on the guard page. `src/driver/bounds.byn` "bound: 10,000 spawns under limit: 8 stay under 10 MB" |
| — | Child arenas (spec 027 R2, Decision 5): each spawned child allocates from its own arena, freed when it ends; its result is relocated into the parent | bounded per live child: 10,000 children building 64 strings each peak at 1,700 KB, 1,024 strings each at 2,016 KB (Linux x86-64, 2026-12-08); a kept arena would add about 10,000 × the child's allocation. In the spawn bound above |
| — | Child pipes and chunk reads (spec 027 R10, R11, Q1326 (c)): `Child`/`ChildReader.read(to:)` and `Io.stdin.read(to:)` read into the caller's buffer; `readLine(max:)` keeps a read-ahead of at most 64 KiB (`BYN_CHILD_CHUNK`) plus the line, at most `max` + 2 bytes | bounded: no allocation per chunk (4 malloc calls for 1 MB and for 100 MB of stdin, 25 for 1 MB and 100 MB through both child reads, LD_PRELOAD count, 2026-12-08); 100 MB through a long-lived child peaks at 1,836–1,840 KB with `read(to:)` (64 KiB buffer; 4 KiB: 1,716–1,728 KB) and 1,848–1,852 KB with `readLine(max: 1048576)` on 64-byte lines, each line in an arena reset after it; lines of 1 MiB with the same `max` peak at 3,820–3,828 KB; 100 MB of stdin through `main` peaks at 1,532–1,536 KB (Linux x86-64). A `readLine` loop that keeps its lines in `main`'s `General` grows with the input (132,936 KB for 100 MB; the Q31 row; handoff 2026-12-08 BND-1). `src/driver/bounds.byn` "bound: a child streaming 100 MB through read(to:) …", "… through readLine …", "bound: stdin streamed through main …" |
| — | Worker inboxes (spec 027 phase 2, plan P1, built): one mutex-protected FIFO of message nodes per worker; a wake from another worker is a node naming the fiber by id, freed when drained | bounded by construction (rule 6): each fiber has at most one wake message in flight (a flag on the fiber), so an inbox holds at most one node per resident fiber plus one per pending cancel; a message for a fiber that ended is dropped, not kept; the inbox is freed when `byn_worker_stop` joins its worker. Checked by `runtime/tests/worker-inbox.c` (T293) and `worker-stop.c` (T267); memory bound pending T259, in the block "bound: 10,000 .compute spawns under limit: 8 …" T259 adds to `src/driver/bounds.byn` |
| — | Per-worker stack caches (spec 027 phase 2, plan P1, built): each worker keeps its own cache of freed fiber stacks, as phase 1's one cache (the fiber-stack row above) | bounded: at most `BYN_FIBER_CACHE_MAX` (16) stacks per started worker, so 16 × (started I/O workers + started compute workers) cached stacks, each at most what it touched (1 MiB reserved); workers start lazily, so a program that places nothing elsewhere keeps phase 1's 16; a stopped worker's cache is freed by `byn_worker_stop`. Checked by `worker-stop.c` (T267); bound pending T259, counted in "bound: 10,000 .compute spawns under limit: 8 …" |
| — | The compute pool (spec 027 phase 2, R17, plan P6; runtime T236, `byn_scope_spawn_compute`): compute worker threads, each `.compute` child in its own child arena on its compute worker; the arena is freed on the parent's worker after `join()` relocates the result (`byn_task_release`, `byn_task_free_all`) or the scope drops it; a first failure's payload keeps its arena in the scope until the payload is read (`byn_scope_release_arena`, and `byn_scope_exit` when it returns no failure); a dropped failure's payload and its arena are freed when its end message is drained | bounded: at most `compute:` threads (the manifest's or `Io.Evented`'s size, `.perCore` by default), started lazily and joined when their `provide io:` block ends; live child arenas at most the scope's `limit:` (rule 6), as phase 1's child-arena row; a 100 MB result crosses once, relocated into the parent. Checked by `run/compute-limit` (T238) and `worker-stop.c`; bound pending T259: "bound: 10,000 .compute spawns under limit: 8 …" and "bound: 100 MB through a channel from a compute child …" (`src/driver/bounds.byn`, measured with `scripts/release/peak-rss.sh`; T296 records the numbers) |
| — | Child slot table (spec 027 phase 2, plan P7, built): process-wide slots read by the abort path and the signal forwarder without a lock; each slot holds a pid, a reaped flag and the program text truncated to 120 bytes; chunks are never freed | bounded by the peak number of live children, not by the number started: a slot is released when its child is reaped and reused by the next; the chunks stay until exit (a signal handler may read them), so the table keeps its peak size. Checked by `runtime/tests/child-table-signal.c` (T213); bound pending T259 (no block yet: T259 names none for the table; a slot is a pid, a flag and at most 120 bytes of text) |
| — | Kept symbol arrays (spec 027 phase 2, plan P8, built): when `byn_sym_add` grows the symbol table's arrays, the old ones are kept until exit so a reader on another worker holding the old pointer stays valid | bounded (rule 6): the kept arrays of a geometric growth total at most the final size again, so the table costs at most twice its final arrays; the table itself never shrinks, as the `Symbol` intern row above (spec 008 R10). Checked by `runtime/tests/symbol-intern-threads.c` (T215); bound pending T259 (no block yet) |
| — | Debug watchdog thread (spec 027 phase 2, R18c, plan P18, not built): one thread under `BYN_DEBUG` when the program has `suspend`, waking every 10 ms to read each worker's atomic counters | bounded by construction: one thread and a fixed set of counters per worker; it reports once per occurrence and keeps no history; absent from safe and fast builds and off under `Io.Simulated` and `Io.Blocking`. To be checked by `runtime/tests/watchdog.c` (T258, not written yet); bound pending T259 (no block yet) |
| — | Stored-callback registry (spec §18.1, 0.5.7; `byn_cb_*` in `runtime/bayan-rt.c`): one slot per `Callbacks.reserve`, holding the moved `Owned<dyn I>`; slots live in chunks that never move, allocated on demand | bounded by the live registrations: a released slot is reused (its generation bumps), and the chunks stay until exit; the key index caps the count at 2^32 (2^16 on 32-bit targets), past which `reserve` panics `callback registry full`; when `main` returns the registry closes and a debug build reports each live registration that is not permanent as `callback leak` (rule 20). Checked by `runtime/tests/callbacks-registry.c`, `callbacks-grow.c`, `callbacks-close-at-exit.c` |

### Tests and tooling

| Sev | Leak | Status |
|---|---|---|
| HIGH | `.worktrees` with `tmp/cache` could not be retired (66.9 GB) | fixed, `cow-worktree.js` CACHEDIR.TAG rule; Bayan tags its program cache and `pinned-bayan.sh` its `.cache/bayan` (`fix/cachedir-tag`) |
| HIGH | `tmp/ignored-*` parked output never removed (18.4 GB) | cleanup script |
| HIGH | Orphaned MSBuild nodes and VBCSCompiler (~4.5 GB) | fixed, `fix/tooling-bounds` T3 |
| MEDIUM | Test temp dirs not deleted (T8) or not deleted on kill | fixed, `fix/tooling-bounds` T1 (finally + 24 h sweep) |
| MEDIUM | `.cache/bayan/<sha>` from `pinned-bayan.sh` never evicted | fixed, T2: newest 3 kept, `src` dropped |
| MEDIUM | 47,228 empty 6-char dirs in `$TMPDIR`, creator unknown | open: investigate |
| LOW | `land.sh` leaves `tmp/land-*`; `dotnet-diagnostic-*` sockets; old pre-v1 cache | cleanup script; todo |
| — | Test result store (spec 020, `tools/selfhost/result-cache.byn`, `~/.cache/bayan-results` or `BAYAN_RESULT_CACHE_DIR`) | bounded by construction (R22): `BAYAN_RESULT_CACHE_MAX_MB` cap, 512 MB when unset, evicted least recently used across parts after every write; at most 8 entries per part; staging older than 24 h swept; entries written to staging and moved in by an atomic rename; the store root carries `CACHEDIR.TAG`; in the *Release gate* (the four `(R22)` blocks) |
| — | Verifier run scratch (spec 020 T13, `tools/selfhost/result-record.byn`): `<root>/tmp/result-record/<part>.<nanos>/`, the full `strace -f` trace of a part (up to 3 h) and a fresh `BAYAN_CACHE` with its zig cache | bounded: the run removes its scratch when it ends (pass, fail, timeout, refusal), `--keep-trace <dir>` first moving the trace out; each run first removes scratch there older than 24 h; `tmp/result-record` holds a CACHEDIR.TAG; test blocks "the run's scratch is removed when it ends and tagged …" and "a trace with no exit of its root process …" |
| — | MCP server (`tools/mcp/`, plan 021 T4): one process for a whole client session, its children and their output | bounded: each request is read and handled in its own arena (the reader keeps only its 64 KiB chunk; a line over 1 MiB is drained, not kept; blank lines reuse one line buffer); children run through `Io.run` with `timeout:` (120 s, `test` 600 s), so each stream keeps its first and last 64 KiB; `tests/tooling/mcp/bound.sh`: 2,000 requests (`server/discover`, `tools/list`, `explain`) peak at 1,776 KB on macOS arm64 (2026-12-02) / 2,912 KB on Linux x64 (wp1, 2026-12-30), within 1 MiB of 200 requests, and 100 blank lines of 1 MB peak at 3,760 KB / 3,604 KB (bound 8 MiB); in the *Release gate* (`scripts/release/memory-gate.sh`). The `bayan mcp` shim (`src/driver/mcp.byn`) relays stdin in reads of 64 KiB into one stack buffer and each server line in its own arena, capped at 16 MiB (stdout) and 1 MiB (stderr); covered in `tests/tooling/mcp/bound.sh` (`<= 8 MiB` peak, `< 1 MiB` growth; Linux x64 wp1, 2026-12-30: 2,848 KB for 200 requests, 2,912 KB for 2,000) |
| — | Built-in LSP (`bayan lsp`, `src/driver/lsp.byn`): stdio JSON-RPC session backed by `semantics.create` | bounded (2026-12-29, Wave 2.1): each message is read, handled, and framed in a per-message `Arena` using a fixed 64 KiB `LspReader`, with each analysis in an inner `Arena` and no document text retained between messages; `src/driver/bounds.byn` "bound: bayan lsp handles 500x64 KB didChange messages under 64 MB" (Linux x64 wp1, 2026-12-30: 8,080 KB peak, 504 replies, 502 clean; in the *Release gate*) |

## Leak shapes (release 0.5.8)

Before 0.5.8 a temporary was released only where a case had been added for it (an operand of a call returning a plain or
self-contained value, a `for` over a call's list), and every other shape leaked until someone found it: Lawh lost 1.4 GB to
`twice(make(1000))` on 0.5.6 (handoff lawh-leaks-056). Since 0.5.8 the release is the default and the exceptions are
explicit (`src/emitter/lowerdrop.byn`, `ldMarkCallOperands`): a call result or interpolation that a call, a builtin member
or a comparison only reads is released at the end of its statement, unless the reader may keep it
(`src/emitter/lowerkeep.byn`, `ldCallKeeps`: its result, its error or a place it can write to has room for a view, and its
body does not prove that it only reads the operand; anything not proved counts as kept), in which case it is still released when that result is only
read within the statement. Builtin functions and members release their arguments only from an allowlist of those that
read or copy them, and never one passed to a `move` parameter. Loop conditions release
theirs once they have their value, switch subjects after the switch, and `try`/`catch` values and interpolations are held
like call results.

`tests/cases/run/leak-shape-*.byn` is the corpus: an owning temporary (`List`, `Map`, `Owned<dyn I>`, interpolated text) in
each operand position (argument, receiver, `while` condition, `for` iterable, `switch` subject, a call `catch` handles,
comparison) under each kind of outer call (returning `i64`, `string`, a `List`, an `Owned<dyn I>`, a type parameter; one
that `fails`; a closure; a builtin), Q31's `let s = $"{i}"` in a loop, and Lawh's three probes. Each shape loops 10,000
rounds of 8 KB or more (80 MB if it leaked, over the 64 MB bounds of `src/driver/bounds.byn`).
`bash scripts/hardening/sanitize.sh --leak-shapes [--also <file>]` (Linux; elsewhere
it prints `leak-shapes: skipped …` and passes; on Linux a C compiler that cannot build and run an ASan program fails it) runs the group under ASan + LeakSanitizer and fails on any ASan finding or
any leaked byte, except a known gap leaking exactly its row of `scripts/hardening/leak-shape-gaps.tsv` (a gap that leaks
less fails too, so the row and this table follow a fix). With `--also <file>` (one `run/<case>` per line), it also runs
those extra cases under ASan + LSan, requiring 0 bytes unless listed in `scripts/hardening/lsan-ratchet.tsv` (lower is
allowed). It prints a progress line every 60 s. `scripts/agents/land-branch.sh` runs it with the branch's new/changed
`tests/cases/run/*.byn` cases (`scripts/hosts/run.sh … leakshapes [run/<case>...]`), and it is in the *Release gate* below.
A new temporary shape adds a case to the group in the same branch.

### Known gaps

| Q | Shape | Case | Why not released |
|---|---|---|---|
| Q1399 | A temporary whose reader's result may borrow it, when that result is stored in a field/list or returned directly (not bound to a `let`/`var`): `return bag(n).head()` | (none: documented only) | Bound results (`let s = bag(n).head()`, `let r = same($"{i}")`, `leak-shape-borrowed-result`) now hold the temporary in a hidden local released when the binding's block ends; direct stores and returns stay conservative until call results have a region |
| Q1399 | A temporary borrowed by a local that is assigned again (`f = reader(fresh().span)`: the assigned value's temporary), tested for `null`, looped over with `for`, or passed as `ref` to a function that could store a view of it elsewhere; any such temporary in a function with a lambda | (none; `lowerdrop-verify.test.byn` checks that they are not released) | The local is released at the end of its block and the temporary after its last use, which is known only when every use reads the local or a part of it, or passes it as `ref` to a function whose other operands, errors and result have no room for a view (`leak-shape-borrowed-by-var`, `ldBorrowReadOnly`) |
| Q1399 | A temporary passed to an `extern` function | (none: documented only) | `extern` functions stay conservative; by-value (non-`move`) arguments to `dyn F` closure calls (`leak-shape-closure`) are borrowed for the call and released at the end of the statement |
| Q1400 | Non-fresh string results (literals, parameters, fields, slices, or functions with mixed return paths) and strings in containers | (none: documented only) | Text a local holds from a builtin (`let t = try Io.readText(p)`, Q1443) or from a function that can fail is not released either; read in the statement that made it, it is (`leak-shape-read-text`). Functions whose every return path yields a fresh block (interpolation, local `StrBuf.finish()`, or another fresh-text call) now release statement-scoped results (`leak-shape-string-result`, `leak-shape-string-result-live`); non-fresh returns and strings in containers stay spec 033 (`Text`, 0.6) |
| Q1400 | A `string` key that the body of a `for` over a map keeps (`all.append(k)`, `best = e.key`, `return k`) | `map-string-keys-kept` | The map frees its own keys on remove, clear and drop (`leak-shape-map-string-keys`), so a key the body may keep is a copy, and a `string` has no owner; closes with spec 033 (`Text`). Keys only read are not copied |
| spec 036 R1 (Q1380) | A `StrBuf` block whose text was viewed (`finish()`, `view`), unless a fresh-text rule (Q1400) frees the text | `strbuf-own-views` | The text may outlive the buffer (revision 0018), and a `string` has no owner; closes with spec 033 (`Text`). Blocks nothing viewed are freed with their `StrBuf` (`leak-shape-strbuf`, `leak-shape-strbuf-places`) |
| spec 033 | Strings held in a `List<string>` (or map, struct) that is released, except owned-text `List<string>` and `List<S>` locals (Q1400 G2) | (none: documented only) | Plain `let`/`var` `List<string>` locals initialized empty, populated only via `append` of fresh text or interpolations with holes, and read only via `.length`, `joined(by:)`, or `xs[i]` and `for x in xs` items that are only compared or copied (`leak-shape-text-list`) now release each element with `byn_str_release` before freeing the buffer; so does a local `List<S>` of a struct that owns no storage, when each `append` is given a literal `S { … }` whose `string` fields are all such text and items are read only field by field (`leak-shape-text-structs`); escaping lists (`text-list-kept`, `text-structs-kept`), maps, structs outside such a list, a struct made before the `append`, nested structs, and the copies a channel, task or `Mutex` makes of the texts inside a value moved between tasks stay spec 033. From 0.6.0 a `List<Text>`, a `Map<K, Text>` or a struct with a `Text` field frees its texts (`leak-shape-text-places`); one that holds `string` is unchanged until R5. A second owner or a use after `move` of a `Text` in a debug build (R11) is covered by `runtime/tests/text-owned.c` |
| spec 036 R3 | Copied, passed, or stored `Result` whose error payload alone owns storage (`Holder { r: refuse(n) }`, `List<Result<i64, Bad>>`, `let b = a`, `code(r)`) and non-fresh or copied error values (`let e = r.err`, `let e2 = e` with `e2` kept or returned, an error a lambda captures, `takeErr(e)` unless `takeErr` is proved only to read it, a call that returns or fails with an error it was lent: `Bad pass(Bad e) => e`, `fail this.e`, also when caught), and the old error when a `ref` error parameter is assigned over. When an error put into or taken out of a `Result` whose value owns storage may be shared, every `Result` of that type leaves its error allocated | (none: documented only) | Error values are copyable, so a copy shares the payload's storage, and an error is released only where no other place can hold it (`src/emitter/lowererror.byn`; before 0.5.9 a call's error always counted as its caller's own, a use after free: `error-payload-shared`); only single-owner shapes (caught errors, `try`-propagated errors caught later, fresh read-only `Result` and error locals, locals only passed to calls that read them, and temporary `Result`/error call results: `leak-shape-returned-errors`, `leak-shape-result`, `leak-shape-error-value`, `leak-shape-error-payloads`) release safely without double free |
| spec 033 | Text built for the payload of an error (`fail Bad.text($"…")`) that a `catch` binds or keeps, such as `Bad e => { sink.append(e) }`, or that a spawned call fails with | (none: documented only) | The payload is a `string`, which has no owner, so its block stays allocated until its allocator goes: 36 bytes for one error appended to a list, with the same C before and after the error borrow check of 0.5.9. In an arena it goes with the arena. Unchanged by `Text` in 0.6.0: the interpolation still makes a `string` until R5 |

## Release gate

No Bayan product (compiler, runtime, LSP, VS Code extension, tools) is released while any of
these fail:

```sh
"$BAYAN_EXE" test --package editors/language-server/src editors/language-server/src/bounds     # LSP walk, budgets, retention, depth, buffers
"$BAYAN_EXE" test -v --package src src/driver --only 'bound: '    # CLI capture, cache eviction, walks, timeouts, fibers, child streams
"$BAYAN_EXE" test tests/cases --only cli/SelfhostDefaultT12Tests/TheInputsHashDoesNotFollowLinks  # inputs hash skips links
bash scripts/pinned-bayan.test.sh                                  # pinned build cache eviction
"$BAYAN_EXE" test tools/selfhost/result-cache.byn --only '(R22)'  # test result store: size cap, per-part cap, staging sweep
bash tests/tooling/mcp/bound.sh                                  # bayan-mcp: 2,000 requests under its peak RSS bound
bash scripts/hardening/sanitize.sh --leak-shapes                 # leak shapes: ASan + LSan over run/leak-shape-* (plus --also for changed run/ cases), 0 bytes but the known gaps
env BAYAN_GOLDEN_BOUND_SHARD="$bound_shard" BAYAN_TEST_TIMEOUT_MS="$bound_ms" "$BAYAN_EXE" test --package src src/driver --only 'a run over tests/cases keeps the runner and each worker under 15 MB and leaves no scratch directory'  # golden runner bound: shard 1/12, 45 min
```

The `leak-check` job of `release.yml` (Linux, beside the gate, not one of its commands) runs `bash scripts/hardening/sanitize.sh --lsan`:
the golden `run/` cases and the runtime C tests under LeakSanitizer, no suppressions, each program's leaked bytes against its row in
`scripts/hardening/lsan-ratchet.tsv` (plan 035). A program leaking more than its row, or any other ASan error, fails the job (exit 3).
`--lsan-update` rewrites the file with the measured values and drops programs that leak nothing; it never raises a row, so a
raise is a hand edit in the diff. Rows only go down.

The first line runs the bound blocks of `editors/language-server/src/bounds/bounds.byn` (spec 019 T38a, R22) with no .NET;
they are pending on Windows (no `sh` or `ps`), and on Linux and macOS the gate fails when any is pending or none passed.
The block "16 messages of 2 MiB read and 16 written …" allows less than eight messages (16384 KB, half the 32768 KB a
kept message per read adds at 16) of growth on macOS for the reads and for the writes, two (4096 KB) elsewhere (spec 019 T43,
2026-11-20; macOS raised from 8192 KB 2026-11-21). The hosted macos-15 runner grew 6288 KB on the reads and 4160 KB on the writes
(release dry run 44688158908), then 13392, 11760 and 8912 KB on the reads with no transport or runtime change (44825766493,
44835983809, 44851112492). On macOS arm64 a scratch copy of the block, its input framed once and
moved into the transport (0.5 GB resident at 256 messages instead of 3 GB, which the loaded machine paged out), grew on the
reads 16, 496 and 16 KB at 16 messages, 1376, 1792 and 1616 KB at 64, 528, 1616 and -3056 KB at 256; the writes alone (no
input held beside them) grew 1184, 2640 and 32 KB at 16, 1520, 2128 and 3104 KB at 64, 2896, 3584 and 3408 KB at 256. Kept
messages would add 32768, 131072 and 524288 KB: the growth stays flat as the count rises sixteenfold, so it is the allocator
keeping pages, not a message kept. Break: the server kept each message read in a list; the block failed in 6 of 8 runs at
+32928 to +33248 KB on the reads; the 2 passes came under heavier memory pressure (swap 5.5 of 7 GB), the kept pages
compressed out of the resident set that `ps` reads.

The `tests/tooling/mcp/bound.sh` line is the bayan-mcp and `bayan mcp` bound (plan 021 T4, Wave 2.1): it builds `tools/mcp/` with `$BAYAN_EXE` and runs
2,000 requests through both `bayan-mcp` and the `"$BAYAN_EXE" mcp` relay shim under `scripts/release/peak-rss.sh`, failing past 8 MiB or on 1 MiB of growth from 200 requests.

`.github/workflows/ci.yml`'s `leak-shapes-linux-x64` job also runs `bash scripts/hardening/sanitize.sh --leak-shapes` and
`bash scripts/hardening/sanitize.sh --tools` (ASan + LSan smoke for `bayan`, `bayan-lsp`, and `bayan-mcp`) on Linux on every
non-docs CI run, uploading `tmp/tools-lsan-measured.tsv` and sanitizer logs.

The second line runs the `bound: ` test blocks of `src/driver/bounds.byn` (spec 019 T28, R9, R15): the bounds
the C# bound tests checked before 019b, with the same numbers, measured by
`scripts/release/peak-rss.sh`, which samples the peak and, when `/usr/bin/time` exists, takes it from time's max RSS instead (a process that exits before the first sample still has one). They are pending on Windows (no `sh` or `ps`) and the Linux-only C-compiler row is pending
elsewhere; on Linux and macOS the gate fails when none of them passed. The `bound: evict …` blocks run the driver's evict over
the trees of `tests/cases/bounds/evict/`, exported from the C# evict before 019b (spec 019 T28 part 2).
The macOS bound of "bound: check of the driver stays under its plan 014 bound" is 520 MB (spec 019 T43, 2026-11-20; was 480):
the bound follows the size of src/driver, as the check reads the whole package. Plan 014 set 480 on 396 MB for `selfhost/driver`
at 780,342 bytes of `.byn` (package `selfhost` 3,441,419 bytes); at 905c0cd61 src/driver is 1,745,700 bytes (package `src`
4,950,529 bytes) and peaked at 481 MB on the hosted macos-15 runner (release dry run 44688158908) and at 429, 486, 299, 318 and
290 MB in five runs on macOS arm64 (stage-1 driver, loaded machine), so the peak per source byte fell. 486 MB plus 5%, rounded
up to the next 10. Windows (1,700) is unchanged.
The Linux bound is 590 MB (2026-12-02; was 560): at 4c0859803 src/driver is 1,969,254 bytes and peaked at 561 MB in three
runs on Debian WSL (wp1, stage-1 driver) and at 561 MB on the hosted ubuntu runner (ci 46829388485), which failed the old
bound by 1 MB. 285 MB of peak per MB of source, against 278 for macOS at 905c0cd61: growth of the source, not a leak.
The macOS bound is 560 MB (2026-12-03, plan 026 steps 2–4; was 520): src/driver at 2,023,612 bytes peaked at 522, 521 and
528 MB in three runs on macOS arm64 (stage-1 driver, loaded machine). 528 MB plus 5%, rounded up to the next 10. 261 MB of
peak per MB of source, under the 278 at 905c0cd61: growth of the source, not a leak.
561 MB plus 5%, rounded up to the next 10.

The second line also names the spec 027 blocks (R14, T132): "bound: 10,000 spawns under limit: 8 stay under 10 MB", "bound:
a child streaming 100 MB through read(to:) stays under 10 MB", "… through readLine stays under 10 MB" and "bound: stdin
streamed through main stays under 10 MB". It runs with `-v`, which lists each passing block, and on Linux and macOS the gate
fails unless each of the four is listed as passed (a renamed, removed or pending one fails it). Their bounds, 10 MB each,
are the Linux x86-64 peaks (1.5–1.9 MB, 2026-12-08) plus 5%, rounded up to the next 10 MB; not measured on macOS.

The third line runs the cli cases `TheInputsHashDoesNotFollowLinks` and `-2` (the M4 row, exported from the C# tests before 019b); the gate fails unless both passed.

The fifth line runs the four `(R22)` test blocks of `tools/selfhost/result-cache.byn` (spec 020 T17): a size cap of 0 or not a whole number is a usage error; nine stores for one part leave eight; a store over its cap is evicted least recently used first, across parts; staging older than 24 hours is swept. They run offline on every host, and the gate fails unless all four passed.

The last line is the `src/driver/golden.byn` test block "a run over tests/cases keeps the runner and each worker
under 15 MB and leaves no scratch directory" (spec 019 R9): a run of `$BAYAN_EXE test tests/cases` keeps the runner and
each `--golden-worker` under 15 MB of resident set and leaves no scratch directory in `tmp/`. Measured on macOS arm64
(2026-11-17, four runs): runner 9.3–10.0 MB, largest worker 9.6–9.8 MB; Linux x64 (bayan-test01, 2026-11-17, one run from a fresh clone): runner 9.4 MB, largest worker 9.6 MB. `tmp/cache` (the program cache the runner names, CACHEDIR.TAG) is kept between runs and is not counted as scratch. Without
`BAYAN_TEST_TIMEOUT_MS` (it needs minutes) or on Windows (no `sh` or `ps`) the block reports pending; the gate fails a
pending result on Linux and macOS. `BAYAN_EXE` is the self-hosted driver; when it is unset, the gate builds `src/driver`
with the pinned bayan at `HEAD` into `tmp/memory-gate/`.

`BAYAN_GOLDEN_BOUND_SHARD` (`i/n`) has the block sample one shard: the sampled run gets it as `BAYAN_TEST_SHARD`; empty or
unset, the full tree; another form fails the block, naming the variable. The gate sets `bound_shard=1/12` and
`bound_ms=2700000` (45 minutes); `memory-gate.sh --full` samples the full tree with the caller's `BAYAN_TEST_TIMEOUT_MS`.
2026-11-20 (spec 019 T43): release dry run 44688158908 gave the full tree 10 minutes and the block failed on both hosts
after 590 s ("the sampled run did not end"); a hosted runner took 889 s for shard 11/12 at `--jobs 3` (ci.yml, osx-arm64),
so the full tree needs about 3 hours there. Decision 2026-11-20 (Fable for the owner): the release gate samples shard 1/12,
and `laws-nightly.yml`'s `golden-bound` job samples the full tree every night on ubuntu-24.04 and macos-15
(`scripts/ci/nightly-modes.sh --mode bound`, 5 hours for the block, 330 minutes for the job; not run when `release.yml`
calls the workflow). A block that ran and failed is reported once, as failed; "did not run (no test matched)" means no
test ran.
Measured 2026-11-20 (macOS arm64, stage-1 driver at 602bf44ad, shard 1/12): sampled run exit 0, runner 9,904 KB,
largest worker 13,680 KB, under the 15 MB bound. An earlier run that day (483 s) gave runner 73,680 KB and worker
133,104 KB; 019-t43a fixed it: each case frees its allocations when it ends, and the case listing peaks at 10.7 MB, not 45 MB.

`bash scripts/release/memory-gate.sh` runs this block and names every failing command; `release.yml`'s
`memory-gate` job runs it on Linux and macOS, and no draft release is made without it. The VS Code
extension and `bayan-lsp` are gated by `scripts/release/editor-gate.sh` (`.github/workflows/editor-gate.yml`):
it runs the `LanguageServer` tests and packages the extension (`vsce package`, size bound), on every push to
`dev` and before a release (`release.yml`'s `release` job needs it); there is no manual pre-packaging step. The
extension itself is not exercised headless on a runner.
`scripts/release/memory-gate.test.sh` fails when the script and this block drift apart.

plus, for a release that changes the runtime or selfhost: `leaks --atExit` over the run goldens
on macOS (2026-11-06: ≤ 3.6 KB per golden; 2026-11-12 through stage 2: median 16 B, max 1.1 MB in `io-run-input.byn`; probes show a `List`'s last buffer left allocated at exit, in any function, Q1228 and Q1229) and peak RSS of a selfhost build of `src/`
(2026-11-12: 2.94 GB for `src/driver`, Q1228; 2026-11-14, 0.3.0 at `bootstrap/bayan.c` regenerated for the release: 1.69 GB, median of 3 on macOS (1,656,848,384, 1,688,387,584 and 1,693,663,232 bytes, 34 s each); record the number in the release notes; a rise over 20 % blocks until explained).

A new long-running component, cache, walk or watcher adds its bound test to this list in the
same branch.
