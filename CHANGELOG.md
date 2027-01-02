# Changelog

## [Unreleased]

## [0.6.0] - 2027-01-02

Bayān 0.6.0 introduces the owned `Text` type alongside borrowed `string` views (Spec 033), providing deterministic scope-exit and reassignment frees with zero regressions on existing `string` code.

### Highlights
- **Owned `Text` type (Spec 033):** New `Text` built-in type (`Text("…")` or `"…".copy()` when `Text` is expected) that follows §9.3 unique ownership and frees its buffer deterministically on scope exit, reassignment, and container/struct drop — verified leak-free (0 bytes leaked across 52 LSan leak-shape cases and 1,000,000-reassignment memory bound).
- **Zero-copy `Text` → `string` borrowing:** A `Text` value is accepted anywhere a `string` is expected as a region-checked borrow with full read parity (`length`, `runes`, `bytes`, `lines`, slicing, `==`/`!=`/`<`/`<=`/`>`/`>=`, interpolation, and `string` methods) and no extra allocation.
- **New diagnostics (`BYN2308`, `BYN3308`):** `BYN2308` flags storing a borrowed `string` where `Text` is required with a `.copy()` fix-it; `BYN3308` rejects holding a `string` view of a temporary `Text` dropped at statement end.

### Before you upgrade
- **`std.text` struct renamed from `Text` to `Unicode` (clean break, no alias).** Core `0.6.0` adds the owned UTF-8 string type `Text`, so `std.text`'s static Unicode utility struct is now `Unicode` (module name stays `std.text`). Calling the old `Text.<member>` (e.g. `Text.graphemes(s)`, `Text.normalized(s, as: .nfc)`) reports `BYN2801` with an automatic fix — run `bayan fix` to rewrite call sites to `Unicode.<member>`. Existing `string` code continues to compile and run unchanged.

### Known limits
Existing `string`-returning producers (`lowercased()`, `replaced()`, interpolation `$"…"`, etc.) remain `string` in 0.6.0 to preserve compatibility; computed `Map<string, _>` key frees (`Q1400`) and `StrBuf` backing frees (`Q1380`) follow in 0.6.1.

### Added
- Added `Text`, an owned, immutable text type (spec 033, first stage). `Text(x)` makes one, as does `s.copy()` where a `Text` is expected. It moves, is freed once when it is assigned over or its owner is dropped, and is accepted wherever a `string` is expected, as a borrow. Operations that return a new `string` are unchanged.
- Added `BYN2308`: a `string` where a `Text` is expected; `bayan fix` appends `.copy()`.
- Added `BYN3308`: a `string` that keeps a view of a `Text` dropped at the end of its statement.

### Changed
- Renamed `std.text`'s static Unicode utility struct from `Text` to `Unicode` (module name stays `std.text`) to avoid clashing with core `Text`; old `Text.<member>` calls report `BYN2801` with a `bayan fix` rewrite to `Unicode.<member>`.

### Revisions
- none

### Status changes
- none

## [0.5.11] - 2027-01-01

Bayān 0.5.11 is a patch release fixing a `BYN3305` borrow-checker regression on `Callbacks.call`, two high-severity runtime bugs, and whole-compiler `emitter` golden timeouts.

### Highlights
- **Borrow checker (`BYN3305`):** Fixed a false-positive `BYN3305` error when calling `Callbacks.call` / `Callbacks.callShared` with a lambda that captures a plain-value `ReadOnlySpan` and passes it to the callback target without storing it, while preserving escape checks for writable `Span` and borrow-carrying element types such as `ReadOnlySpan<string>`.
- **Runtime hardening:** Fixed panic shield unwinding in `byn_panic_catch` / `byn_panic_resume` (saving and unwinding active shields before `longjmp` and clearing panic state on catch return) and race-free `.compute` idle-worker deadlock detection (`remote_resident` atomic tracking on `byn_worker_set`).
- **Compiler goldens (`T6.4`):** Built whole-compiler `emitter` golden programs with `--mode fast --split-c`, eliminating single-TU `-O2` OOMs under 12 GB while preserving `-O2` runtime speed.
- **Full-codebase audit hardening (Wave 1 + Wave 2):** Fixed 61 compiler, emitter, driver, and runtime soundness and performance issues (`move` closure region/borrowing soundness, receiver-vs-ref aliasing, non-place allocator tracking, C emitter `Result` drop / `--split-c` / `List.replace` fixes, C runtime stack-waiter UAF & cancel-race fixes, parser depth caps & O(N²) eliminations).

### Before you upgrade
Nothing.

### Known limits
No new limits beyond 0.5.10.

### Fixed
- Fixed a false-positive `BYN3305` error when calling `Callbacks.call` / `Callbacks.callShared` with a lambda that captures a `Span` / `ReadOnlySpan` and passes it to a method on the callback target without storing it; `t41Stores` now inspects the lambda's actual capture-to-parameter stores and excludes non-storable `Span` arguments from the generic builtin fallback.
- Fixed runtime panic shield unwinding (`byn_panic_catch` / `byn_panic_resume` now save and unwind the active shield stack before `longjmp` and clear panic state on catch return) and race-free `.compute` idle-worker deadlock detection (`remote_resident` atomic tracking on `byn_worker_set`).
- Built whole-compiler `emitter` golden programs with `--mode fast --split-c` (Spec 039 `T6.4`), eliminating single-TU `-O2` OOMs under 12 GB while keeping `-O2` execution speed (`SitesJsonMatchesTheCSharpOnEveryRunInput-sites json` passes in 67s).
- `BYN6206` now names both `out` and `ref` parameters, `byn_scope_cancel_child` drains the calling worker's inbox when canceling a fiber on the same worker (with a `w->canceling` guard against `s->children` UAF), and `bayan build` sets `oneIoWorker` on `#!` script builds.
- `depIsRepoRoot` now uses metadata-only `Fs.info(..., followingLinks: false)` instead of `Io.listDir` on `.git`, and the local golden cache (`golden-v2`, Spec 039 `T6.3`) now caches exported kinds.
- Fixed nightly CI (`result-cache-nightly.yml`, `bench/baseline.sh`, `mutation.yml`), deduplicated `authors.yml` triggers, unblocked `release.yml`'s `docs` job from waiting on non-Linux builds, fixed `interrupt` and `result-canary` test flakes, and added a coverage-drop check to `scripts/selfhost/land.sh`.
- Fixed 61 compiler, emitter, driver, and runtime soundness/performance issues surfaced by the 2027-01-01 full-codebase audits (Wave 1: 17 findings `F1`–`F2`, `A1`–`A2`, `H1`–`H4`, `M1`–`M7`; Wave 2: 44/44 findings across Frontend, Driver/Sabk, Semantics Types/Effects/Ownership, Region Analysis, C Emitter, and C Runtime), with regression tests across `tests/cases/diag/`, `tests/cases/run/`, `src/**/*.test.byn`, and `runtime/tests/`.
- Fixed `move` closure region/borrowing soundness (`BYN3305`/`BYN3306` capture-store, capture-to-capture, ref-param, error-payload, and return-view lending; same-aggregate self-borrow; per-closure lending provenance), receiver-vs-ref aliasing (`BYN3326`), non-place allocator tracking, and early-exit `defer` before `t.join()`.
- Fixed C emitter `Result` release helper collisions (`shared` vs owned error payloads), `dyn` interface `Atomic<T>` pointer-passing, `List.replace` bounds/overflow/overlap UB, and `--split-c` generic/cross-module error symbol collisions.
- Fixed C runtime stack-waiter UAF on `Io.Blocking` deadlock panics, Windows signal/stdin cancel races, cancel-cell spin-lock ordering, and `byn_fiber_cancel` drain ordering (verified under ASan+UBSan and TSan).
- Capped `else if`, `comptime`, and cast nesting depths (`BYN1305`) and eliminated quadratic O(N²) passes in lexer/parser/diagnostics/lints.

### Revisions
- none

### Status changes
- none

## [0.5.10] - 2026-12-31

Bayan 0.5.10 refines `dyn ref` borrow checking, adds optional chaining, `extern "C"` variadics, module-level `var Atomic<T>`, Win32 hosted runtime parity, `bayan-mcp` code-graph tools, and closes compiler/runtime memory leaks across the release gate.

### Highlights

- **Borrow checker (`dyn ref` precision):** `dyn ref` interface calls now summarize actual implementing methods instead of conservatively merging every `ref` and value parameter, removing false-positive BYN3305/BYN3326/BYN3327 rejections across dynamic interface dispatch.
- **Language & stdlib polish:** Optional chaining (`?.`), `extern "C"` variadic functions, module-level `var Atomic<T>`, and Wave 3.3 language/stdlib ergonomics.
- **Runtime & platform:** Win32 hosted signals, multi-worker compute pool, and hosted runtime parity.
- **Tooling & MCP:** `bayan-mcp` code-graph tools and bundled distribution, `bayan test --mutate` JSON/fix-it improvements, and `format`/`fix` arena hardening.
- **Memory safety & leaks:** Closed four LeakSanitizer leaks in the compiler/runtime, fixed golden runner RSS regression, and hardened the Linux, macOS, and Windows release memory gates.

### Before you upgrade

Nothing. Code that compiles on 0.5.9 continues to compile on 0.5.10, and some `dyn ref` call patterns rejected by 0.5.9 are now accepted.

### Known limits

- Generic methods remain unimplemented (BYN9200).
- Strings stored in containers and non-fresh string results still leak by design until 0.6.0.
- `bayan bundle --dev` builds ad-hoc-signed macOS apps only; release signing/notarization is not built yet.

### Added
- `bayan-mcp` (`tools/mcp/`) now supports the standard MCP `initialize` / `notifications/initialized` handshake (revisions `2024-11-05`, `2025-03-26`, `2025-06-18`, `2025-11-25`, plus `ping`) alongside stateless `2026-07-28` (`server/discover`), adds four compiler-backed read-only code-graph tools (`symbols`, `definition`, `references`, `callees`) backed by `bayan query` with deterministic JSON and `limit`/`maxBytes` caps, and exits 1 on stdin read errors. `bayan mcp` now looks for `bayan-mcp` beside the running `bayan` binary before `PATH` (Q1328).
- `std.collections` (`import std.collections`): `Set<T>` (`where T : struct`), an insertion-ordered set of unique keys with `empty`, `create(from:)`, `add`, `addAll`, `remove`, `clear`, `contains`, `containsAll`, `containsAny`, `equals`, `merge`/`merged`, `filter`/`filtered`, `subtract`/`subtracted`, `elements`, `copy`, and `copy(to: arena)`.
- `assertPanics(() -> void body)` and `assertPanics(() -> void body, with: string text)` (also spelled `Test.assertPanics`): runs `body` and verifies that it panics (and optionally that the panic message contains `text`), after running inner `defer panicking` handlers.
- `File Io.append(string path)` (Q1390): opens or creates a file for appending without truncating existing contents, with atomic end-of-file writes (`O_APPEND` on POSIX, `OVERLAPPED` `0xFFFFFFFF`/`0xFFFFFFFF` on Windows).
- `Fs.rename(path, to: target, replacing: false)` (and `replacing: true`) now succeeds everywhere when `path` and `target` name the same file or directory entry, including case-only renames on case-insensitive file systems (Q1423).
- Trailing commas are now accepted before `)` in parameter lists (`void book(i64 room, i64 nights,)`, Q1280).
- Unsuffixed whole-number literals now adopt `dec` from their context (`let dec total = 0`, `price * 3`, `3 * price`, Q1377).
- `I.saturatingFrom(x)` on integer types now accepts integer operands as well as floats, clamping to `I`'s bounds at compile time and run time (Q1333).
- `dec(x)` on a runtime float (or suffixed float literal) now reports BYN2304 with help text naming `dec.fromF64(x, digits: n)` and no placeholder fix-it; unsuffixed float literals keep their `0.1dec` fix-it (Q1376).
- Optional chaining `?.` (spec §3.6, T31 B1): evaluates the receiver once, short-circuits the rest of the postfix chain and its arguments when null, flattens `V?` (never `V??`), covers `try` across the full postfix chain, allows `void` non-`ref this` members as statements, rejects `ref this` mutation through `?.` (`BYN3104`) and `move this` (`BYN3204`), and warns `BYN2921` with a machine-applicable fix-it to `.` on provably non-null receivers.
- Zero-length array clang initialization (`src/emitter/cprint/`): aggregates whose first C member is a zero-length array (`u8[0] = []`, structs/tuples/nested arrays starting with a zero-length array, `BDefault`, constructors, release helpers, map slots, and task joins) now emit `{}` instead of `{0}`, fixing `BYN9003` C compilation failures under clang.
- `bayan check` in a project (`src/driver/commands.byn`, `src/semantics/`): now compiles and checks `tests/` (and module `*.test.byn` / `test` blocks) alongside `src/` while continuing to require `main` (`BYN0203`) for app packages.
- `bayan test --mutate --json`: prints one structured JSON mutation report (`summary`, `surviving` with byte/line spans and `suggestedCase`, and structured `warnings` such as `markedMutantKilled`) to stdout, writes `out/test/results.json` alongside `out/test/bayan-quality.json` inside packages, preserves default text output without `--json`, and preserves non-zero exit codes on `minMutation` threshold misses (Spec 040 R1).
- Deterministic call-site wrong-label replacement fix-its (`src/semantics/calls.byn`): passing a wrong particle or own-name label in an unambiguous positional slot now emits structured `mismatch` (`kind: "label"`, `expected`, `actual`) and a machine-applicable `fixes` replacement span (`BYN2501`), and omitted-label `BYN5104` diagnostics also carry `mismatch` (`kind: "label"`) in `--diagnostics json` (Spec 040 R2).
Bundled `bayan-mcp` (and `bayan-mcp.exe` on Windows) alongside `bayan` and `bayan-lsp` in release archives, added incremental workspace code-graph index caching (`<BAYAN_CACHE>/v1/query/` plus a bounded in-memory response cache in `bayan-mcp`), and added the read-only `unused` code-graph tool (`bayan query unused` and MCP `unused`).
Added C variadic `...` declarations and calls in `extern c` blocks (spec §18, Harf B2), allowing trailing `, ...` after at least one fixed parameter, validating C-ABI variadic arguments with C default argument promotions (`f32`/`c_float` to `double`, sub-`int` integers and `bool` to `int`), and emitting direct C variadic prototypes and call sites without `static inline` wrappers.
Added module-level `public const` and `private const` visibility (decision 037, Q520, Q1316) so modules can export constants while unmarked and `private` constants remain module-private; added `List.removeFirst()`, which removes and returns the first element by shifting the remaining elements left and panics on an empty list (matching `List.removeLast()`); and added `Io.stdout.flush()` (and `Io.stderr.flush()`, requiring `uses console`), which works under `Io.Hosted` by draining the 16 KiB stdout buffer and calling `fflush` synchronously under `byn_out_lock` (failure policy: returns `void`, matching `print`/`Io.stdout.write`, discarding buffered bytes on write error or terminating via `SIGPIPE` on a closed Unix pipe; backpressure policy: blocks the calling OS thread—including the active `Io.turn()` / host thread under `Io.Hosted`—until the OS accepts the bytes rather than suspending).
Implemented module-level `var Atomic<T>` storage (spec §4.2, 027 T263) with explicit or inferred `Atomic<T>(constExpr)` initializers and optional `public`/`private` visibility, emitted as lock-free static C globals usable across functions, modules, concurrent fibers, and `Process.cleanup` handlers without heap allocation or locks.
Added Spec 040 Phase 0–1 AI-era tooling runway: `bayan query` operations `sig`, `members [--include-derived]`, `effects`, `state-graph`, and `callers` with `--budget <tokens>` truncation; suppressible typestate reachability (`BYN7902`) and dead-sink (`BYN7903`) warnings on `private` and `@sealed` structs with `@allow(BYN####) because "…"`; `Io.openUntrusted(Untrusted<string>)` returning `Untrusted<File>` with tainted read methods (`size`, `read`, `readAll`, `readAllBytes`, `identity`); `tools/llm-eval.byn` `--mode plain|oracle`, `--max-turns`, `--surface code|prose`, `errorHistogram`, and anti-hack guardrails; and the deterministic `tools/eval/bayan-extract.byn` AST/source harvester.
- Warning `BYN8901` (`needlessUnsafe`) with a machine-applicable fix-it removing `unsafe because "…" { … }` wrappers that contain no unsafe operation (Spec 032 R1).
- `--sanitize [address|undefined|thread|leak,...]` flag on `bayan build`, `bayan run`, and `bayan test`, plus `BAYAN_CFLAGS_EXTRA` environment variable support with isolated build-cache keys (Plan 020 step 11).
- Emitted-C static linter `tools/clint.byn` and `-O2` clang/gcc non-null trap verifier `scripts/hardening/nonnull-o2.sh` (Plan 020 step 9, Spec 032 R10).
- Complete runtime libc boundary audit (`docs/security/runtime-libc-audit.md`) with automated libc/Zig pin, `setlocale`, and sentinel-surface checks (`scripts/ci/runtime-libc-audit.test.sh`), interior-NUL rejection in `Env.get`, and tightened `errno`/clock checks in `runtime/bayan-rt.c` (Plan 006 W1).
Implemented Windows `Io.Hosted` (Q1403) with a helper thread watching the owning worker's IOCP and re-posting non-control packets for `Io.turn()`, and Windows `Signals.open` (Q1406) mapping console control events (`CTRL_C`/`CTRL_BREAK` to `.interrupt`, `CTRL_CLOSE`/`CTRL_LOGOFF`/`CTRL_SHUTDOWN` to `.terminate`) into a bounded ring buffer with IOCP wakeups.
- `--link-object <file>` on `bayan run`, `bayan test` and `bayan dist` links an extra object file (Q1419).
- Qualified struct literals `geo.Spot { … }` (Q431) and generic type aliases (`type Predicate<T> = …`).
- `core.<Name>` names a `core` type even when your module declares the same name (Q1313); such a declaration draws the warning BYN2912.
- `@cases` accepts any `const` list (Q1329); `assert` on arrays shows the first differing element (Q1372).
- `{d, digits: n}` for `dec` interpolation (Q1378); float `digits:` is no longer capped at 15 (BYN2313).
- `Fs.swap`, `Fs.caseRule` and `Io.map`.

### Fixed
- Reduced `bayan format` peak RSS by scoping `restyle` operator probes, `layout` rounds/checks, and `packageNames` scans in `Arena`s (`src/semantics/types.byn` alone: 247.8 MB -> 19.8 MB; in `src/`: 414.3 MB -> 71.7 MB), and wrapped `bayan fix` per-file and per-root processing in `Arena`s.
- Fixed per-message memory leaks in `bayan lsp` by reading, handling, and framing each JSON-RPC message inside a per-message `Arena` and removing dead retained document storage.
`.compute` tasks spawned inside `provide io: Io.Hosted(…)` now run on the compute worker pool and wake the host when complete instead of running inline on `Io.turn()`.
Enforced workspace file/character budgets in `bayan-lsp` `open()`, capped and evicted `tooLargeKeys`/`tooLargeArena`, and fixed `Workspace` arena teardown/reset ordering; accounted untimed `Io.run` capture buffers against `BAYAN_MAX_MEMORY`; added `Library`/`target`/`out`/`build` skips and file/byte/directory budgets to the driver walk (`bayan format`/`audit`); and capped parser recursion depth with diagnostic `BYN1305` instead of overflowing the stack.
Windows programs can now start multiple worker threads (I/O and `.compute` pools) with per-worker I/O completion ports instead of panicking on worker 1+.
- `dyn ref` calls in library packages now use conformer borrow summaries for non-public interfaces and during `bayan test` (`includeTests: true`), avoiding false `BYN3305`/`BYN3326`/`BYN3327` borrow errors when all conformers are closed.
- Fixed memory leaks in `assert` array-diff panic formatting (`byn_panic_with_diff_bufs`), temporary `Set<T>` arguments passed to `Set.subtract`, temporary subjects of optional chains (`?.`), and temporary `Utf8.decode` text values.
- A `for` over a local `Range` variable no longer panics.
- `Owned<S>` converts to `Owned<dyn I>?`.

### Revisions
- none

### Status changes
- none

## [0.5.9] - 2026-12-29

Bayān 0.5.9 closes memory-safety holes in views and borrows, and changes a few parts of the language that let mistakes through. Code that 0.5.8 accepted may need small edits.

### Highlights
- A value with a live writable view, a field that is replaced while something views it, and a task's views are now protected; code that read freed memory is refused.
- New in the standard library: much more of `Fs` (links, `info`, clone, extended attributes, safe rename and create) and Unicode text operations in `std.text`.
- Language: `try` is a prefix operator (`try f() + 1`), `e.name` names an error's case, `case not null let x` binds a present optional, `@discardable` on builder methods, and a required parameter without a particle is labeled by its own name.
- Tools: `bayan bundle --dev` builds a macOS app, and `bayan build --link-object` links object files.
- A list or map moves between tasks without copying its storage, and more temporaries are freed. The borrow checker rechecks functions only when a dependency changes.

### Before you upgrade
"Moving from 0.5.8 to 0.5.9" in `site/content/whats-new.page` has before and after examples.
- Every diagnostic code has a new number. Scripts, CI checks and `@allow(BYN…)` that name a code need the new one; `bayan explain <old code>` gives it. Replace all numbers in one pass, since many old numbers now name another diagnostic.
- `Time` is now `Instant` (`Instant.now()`); `Time` is kept for a time of day. (BYN2001)
- A plain function parameter is for the call only; take `dyn` to keep it. (BYN3318)
- A value with a live writable view cannot be read or viewed another way. (BYN3327)
- Changing what is viewed or borrowed is refused in more places: through writable views, methods, function values and tasks. (BYN3305, BYN3323, BYN3326, BYN3324)
- A method on `this` cannot take `ref` to a field of `this` (`fill(to: ref other)`): take the value out, pass the local and put it back (`var x = other.take()` … `other = move x`). (BYN3326)
- A list cannot be replaced inside a `for` loop over it, even when the loop returns on the next line: record a flag or the index, and replace it after the loop. (BYN3323)
- A view of a narrowed optional field borrows the field: setting it to `null` or appending to it while the view lives, or passing part of it to a method that may change it, is an error. (BYN3323, BYN3326)
- An error payload that borrows from an arena cannot be stored past it, failed with, passed on by `try` or returned in a `Result` out of its block, also from a spawned call or a partial `catch`; some programs need `.copy(to: …)`. (BYN3305, BYN3306)
- More stores are checked: through writable views, `dyn ref` and function values, including under `provide allocator:`. Some correct programs are refused too. (BYN3305, BYN3323, BYN3327)
- A task that holds `this`, a field or a map entry of it keeps that storage; a view returned by a method on `this` keeps the field borrowed. (BYN3323, BYN3324, BYN6214)
- In a script, a top-level `defer` keeps what it reads borrowed to the end of the script. (BYN3323)
- While a task holds a writable slice of a list, a write elsewhere in the list is refused too: views are compared by field, not by range. (BYN3323)
- `move this` needs a value you own, and a closure cannot move a capture out. (BYN3204)
- After `this.finish()`, a `move this` method that uses `this` up, `this` cannot be read. (BYN3203)
- Calling `close`, `wait` or `unlock` on a handle in a field, tuple item or list element of a `let` is an error; declare it with `var`. (BYN3100)
- `stop() catch { … }` on a `never … fails` call: the handler starts from the state before the call, the code after it is checked as reachable, and a handler that gives no value where one is needed is an error. (BYN3203, BYN4403, BYN2325, BYN4003)
- A struct whose state payload owns storage is unique (BYN3223); `switch move` on a copyable error value lends its payload (BYN3325).
- `case { } x` is now `case not null let x`; `bayan fix` rewrites it. (BYN1844)
- A comparison, `&&` or `||` after `catch` needs parentheses. (BYN1304)
- `Io.stdin.readAll()` and `readAllBytes()` return untrusted values. (BYN8103)
- A constant that does not fit its integer conversion is a compile error. (BYN2313)
- A struct of only `static` members is never constructed. (BYN2208)
- `expects` and `requires` must be pure. (BYN7203)
- Interface implementations keep the interface's labels (BYN2715); a parameter's name may not repeat another's particle (BYN5102).
- `bayan cc` refuses a `.byn` input; build it with `bayan build`, linking C objects with `--link-object`.
- Behavior: regex `\s` matches all Unicode spaces, `Fs.entries` marks Finder-hidden files as `hidden` on macOS, `bayan test --only` that would run nothing fails, a second `join` of a task panics, BYN5905 is now a warning on public members only, and there are new warnings for `through` on a value that does not end a range (BYN5931) and for parameter names such as `source` and `via` (BYN5932).

### Known limits
- Some values are still not freed: strings held in lists, maps and structs, some temporaries borrowed by a stored result, and a viewed `StrBuf` block.
- A write to an item of a list while a task reads that list is now BYN3323. Reading an item while a task writes the list through a writable view, and two tasks with writable views of the same items, are still accepted, as in 0.5.8. So is a `.compute` child in a nested scope, or in a function a sibling task calls, reading a list that a task writes through a writable view.
- Releasing a deeply nested value through an `Owned<dyn I>`, a `Result` or an error payload can still overflow the stack.
- The full list is "Known holes" in `docs/bayan-guarantees.md`.

### Fixed
- Debug builds: the ownership checker's bookkeeping for a value moved or returned now releases the owning storage in the payload of a struct's current state, as it does for a union's.
- `StrBuf` growth checks its capacity arithmetic: an append that would pass the largest block size panics with `out of memory` instead of overflowing.
- `if let ys = f()` and `while let ys = f()` release the value when `f` returns an optional that owns storage (`List<T>?`, `Map<K, V>?`, a struct holding one): at the end of the `if`, or of each pass of the loop, however it is left. It leaked before (Q1417).
- Releasing a deeply nested value no longer overflows the stack when its type holds itself through a `List`, a `Map` or an `Owned<T>` box: a chain of 300,000 nodes is released in bounded stack (Q1413).
- `Owned(move x)` and `Untrusted(move x)` take their type from `x`. Without an expected type, or with an optional one (`next: Owned(move top)`), the compiler stopped with "cannot lower BoundErrorExpr".
- A list that a call returns is released when only its `.span` is read: `total(makeList(16).span)`, `let w = makeList(16).span`.
- Compiling a `std.regex` pattern that ignores case no longer leaks the strings of its case mappings.
- A box made by `Owned(…)` that nothing keeps (an argument, a member read) is released with its statement; it leaked before.
- A value holding a `File` that a call reads from a place (`pick(docs[0].holder, at: docs[0].index)`, a map entry, or a local wrapped into an optional parameter) is no longer released when the statement ends. It was freed twice, so the program read garbage or crashed. A fresh value wrapped into an optional parameter was also released twice.
- On macOS, `Io.start(…, directory:)` on a compute worker no longer blocks the signals of the whole process: `wait()` sees the child exit, and SIGTERM, SIGINT and SIGHUP work again.
- Spec §13.7 and §13.8 now say what the runtime does on POSIX: dropping a running `Child`, or an abort, kills the child alone, not the processes it started.
- In a `void` function, `catch (Set.variant)` of a set's only case no longer fails to build with an internal error (BYN9003).
- `bayan clean`, `bayan dist` and `bayan bundle` on Windows remove a link or junction to a directory without deleting what it points to (Q1084).
- Help texts and machine fixes that did not compile now do: `.copy()` for a list (a `Map` or `StrBuf` names its allocator), `let _ = f()`, `f64(…)` for a conversion, `Text.graphemes(s)`. BYN2802 offers interpolation only, BYN7104 names the `expects` clause of a function, BYN1105 covers a trailing comma, and BYN1501 lists every attribute.
- An implementation whose parameter labels differ from the interface's is BYN2715. It crashed the compiler, or swapped arguments silently. The object's own name may still differ.
- A parameter's name may not repeat another parameter's particle (BYN5102), and a type argument `bool` no longer turns a parameter into a flag.
- When a later argument, element or field fails with `try`, the values already made in that expression are released.
- The help for `try` before a `switch`, and for `catch` after a chain, no longer suggests code that does not compile.
- Memory safety, found by an adversarial review:
  - A view of a value that `if let` or `while let` binds from a call (`if let a = make() { kept = a.span }`) can no longer be kept past the block, where it read freed memory: BYN3305. The same holds for giving such a value, or an item of a new list in a `for` loop, to a task that outlives the block.
  - `f() catch own` and `f() ?? own` read in place (`(f() catch own).length`) no longer free `own`; the value the call returned is still released.
  - `if let a = c ? make() : null` no longer leaks the list.
- The compiler no longer crashes with a stack overflow on a loop whose body nests about 26 blocks or more.
- The leak ratchet no longer hides a leak behind a stale address on a stack or in a register: the LeakSanitizer run ignores both (Q1418).
- `send(move xs)` leaked the sender's list, and so did a task that returned a list it was given.
- A `Sender` inside a list is now closed when its `send` fails or is canceled, or when the channel is dropped with the list still in it. Its channel stayed open before, and a `receive` on it could wait forever.
- `trySend` of a list without `move` on a full channel gave back the sender's own list, which was then freed twice; it gives back a copy.
- `trySend` from two threads at once could lose or repeat an item: it did not take the channel's lock (runtime 40).
- `bayan test --only <selector>` that selects only `@nightly` tests without `--nightly` now fails with a message instead of passing with nothing run (Q1330).
- Memory safety, found by an adversarial review:
  - A closure can no longer move a captured value out (BYN3204): a second call found it gone, or freed it again. Declare it `var` and use `take()`.
  - A struct whose state payload owns storage (`opened(List<i64> buf)`) is unique, like a struct with such a field: copying it freed the list twice. Its payload is now released, and changing the state while a view of the payload is in use is BYN3323.
  - `switch move` on a copyable error value binds views of its payload, which cannot be moved (BYN3325).
  - A `Sender`, lock guard or child process used after it was closed, unlocked or waited for panics with a clear message; it crashed before.
- Debug builds no longer crash when tasks on several workers own lists: the ownership checker's table now has a lock.
- `Io.run` and `Io.start` are safe to use from several threads at once:
  - A program no longer inherits the pipes of a program that another thread is starting. `Io.run` could wait for output until that unrelated program ended.
  - Every program run with `timeout:` is now stopped when this process is interrupted. Two that started at the same moment could take the same entry, and one was forgotten.
  - Writing input to a program that does not read it can no longer end this process with `SIGPIPE` while another thread does the same.
- `Io.run` and interrupts:
  - A program started by `Io.run` on a worker thread can be ended by a signal. It started with every signal blocked, so a passed `timeout:` ended it only after the two seconds of grace, and `kill` had no effect.
  - When Ctrl-C ends a program while its threads start others with a `timeout:`, none of those is left running.
  - A file that `Io.read` or `Io.write` has open is no longer given to a program started meanwhile by another thread.
  - A program started without a standard input or output gives its own children working ones.
  - Up to 256 programs with a `timeout:` may run at once (was 8).
- `BAYAN_UPDATE=1` leaves an expected file alone when its case already passes, so a refresh on Linux no longer writes the host name into files made on macOS.
- Four kinds of unnamed value no longer leak: the lists in `for xs in [make(1), make(2)]`, the value of `f() ?? v` read for a field, the list behind `let w = words()[3]`, and a list passed to `Hex.encode` or `Io.run` (Q1415).
- Two tasks that read the same struct no longer count as writing it: `spawn peek(h)` twice, then `h.xs.mutableSpan()` after the `scope`, was BYN3323.
- A change in one arm of an `if` or a `switch` no longer ends a borrow that only a sibling arm uses (spec 9.4 rule 5). A loop that the borrow outlives, or a `defer`, still ends it.
- Constructing a built-in namespace struct (`Hex {}`, `Utf8 {}`, `Fs()`) is BYN2208, as for a declared one; it was "unknown type" or "cannot be called".
- Changing the place an `if let` or `case` binding views while a task still reads the binding is BYN3323; it compiled and could free what the task read.
- A `join()` in an assignment (`n = t.join()`, `n += t.join()`) ends the task's borrows, as one in a `let` does.
- A task that is given a view (`xs.span`, a slice) or an item that owns storage holds the place it comes from until it ends: clearing, growing, replacing or moving that place is BYN3323 or BYN3324. It compiled and the task read freed memory. The same goes for a change in a `defer` of the `scope` and in a `while` loop around the `spawn`.
- `s = t.join()` keeps what the task's arguments lent, as `let s = t.join()` does: changing it before the last use of `s` is BYN3323.
- Memory safety, a name that views a field while the field is replaced:
  - `if let ns = names { reset(); ns[0] }`, where `reset()` replaces the field `names`, read freed memory. It is now BYN3323, as are the same mistake in `while let`, a `switch` arm, `not null let`, a loop, a view or a closure, through a nested field, a list or map item or an `Owned`, and when a free function, a function value or a writable `dyn ref` makes the change. Use the name before the call, copy it, or `take()` the field. A call that changes only other fields stays legal.
  - One call can no longer take such a name, or a method receiver inside a struct, beside the struct by `ref` when the callee replaces the field (`t.cells.replaceIn(t: ref t)`): BYN3326.
- **Replacing an item while its storage is borrowed is refused through a view too (Q1436).** `let v = s[0].span`, then `s[0] = [7]`, `s[0].append(1)`, `fill(s)` or a lambda that stores into `s`, then `v[0]` read freed memory when `s` was a `Span` of lists; it is now BYN3323, also inside `for row in s`.
- **A method called on `this` that replaces a field or an item of it ends borrows of that field (Q1436).** `let v = items[0].span`, `put()`, `v[0]`, where `put` does `items[0] = [7]` or `items = []`, read freed memory; it is now BYN3323.
- `count(move x)`, where `count` only borrows its parameter, releases `x` when the statement ends. It leaked before, and a `Sender` handed over this way never ended its channel (Q1437).
- A local list of structs releases the text its items hold when every item is appended as a struct literal with freshly built text (`rows.append(Row { name: $"row {i}" })`) and items are only read field by field. Other strings held in lists, maps and structs are still not freed (Q1400).
- **A `switch` on a new value with a `not null let x` arm released nothing when a guard failed or another arm ran.** `switch find(n) { case not null let xs when xs.length > 5: … default: … }` leaked the list. A `switch` expression with a plain result (a number, `bool`, enum) now also releases a new subject such an arm owns.
- A view of a narrowed `T?` borrows the optional: in `if o.xs is not null { let t = spawn sum(o.xs.span) … }`, `o.xs = null` before the task ends is BYN3323, and so is appending to a narrowed list while a local views it. Both compiled and could read freed memory.
- Passing part of a narrowed field to a method that may change it (`table.serve(table.guest.name)`) is BYN3326, as it is for a field that is not optional: copy the value into a local first. It compiled, and could read freed memory.
- A task given a `let` that holds a view of one field (`let s = h.data.span`) leaves the other fields of `h` free, as `spawn sum(h.data.span)` does.
- A task may borrow the first local of a script: `let List<i64> xs = [1, 2, 3]`, then `spawn size(xs.span)` in a top-level `scope`, was BYN3305, though the same code in `main` compiled.
- A top-level `defer` runs after the script's last statement, and the borrow check now knows it: changing a list that a `defer` before it reads through a view is BYN3323, as in `main`. It compiled, and could read freed memory.
- A task that views one field (`spawn sum(h.xs.span)`) leaves the other fields of the struct free: `h.ys = [2]` and `h.ys.append(3)` were BYN3323.
- Storing into a list or array that a task views (`h.xs[0] = 4`, `h.names[0] = "b"`, `bump(ref h.xs[0])`, a method that does so, or a writable view of it) is BYN3323, as it was when the task was given the struct. It compiled, and was a data race under `scope(workers: .compute)`.
- A new list or map passed straight to a task (`spawn rows([[1]])`) is freed when the `scope` ends; it leaked. One passed in a loop inside the `scope` still leaks.
- An item read through a `Span` (`show(s[0], by: set(s))`) is read before a later argument or operand changes it. The C compiler chose the order, so the call could see the new value, or panic when the item was a list that had been emptied (L072).
- The path given to `Io.readText`, `Fs.readLink` and `Fs.realPath`, and the text they return when the same statement only reads it, are released. So is an empty text read from a file or standard input, a new value sent as `tx.send(make() catch other)`, and a caught error passed only to functions that read it.
- The failing path of `try` or `catch` on a call of a `never … fails` function starts from the state before the call. `i64 f() { stop() catch {} }` compiled and returned garbage; it is an error now. A value moved before the call is moved in the handler and in a `defer failing` (BYN3203), a null check is not proven by such a call, and code after `stop() catch {}` is no longer reported as unreachable (Q1287).
- Cap oversized background worker reports in Bayān's Pi sessions so a large diffstat cannot fill the model's context in one turn.
- `spawn` of a method, constructor, built-in or function value is now error BYN6207 instead of a compiler panic; write a module-level function that makes the call and spawn that. A `spawn` in a lambda body without its own `scope` is BYN6203.
- Inside a `move this` method, a use of `this` or its fields after another `move this` method was called on it is BYN3203, also through a branch, a loop or a `defer`. It read a value that was already used up (Q1420).
- Reject access to a receiver field a spawned task holds by `ref`, mutation of a field while a view returned by a method on `this` still borrows it, and consuming method calls while a view still borrows the receiver.
- The borrow check now sees these stores, which compiled and could read freed memory. What is stored must live as long as where it is kept (BYN3305), and may not change while it is used (BYN3323):
  - through a writable `dyn ref` or a function value held in a tuple, a list, an optional or a local;
  - by a type's own body for an interface method that has a default body, called through `dyn ref`, a type parameter or another default body;
  - of an item copied out of a list of views (`let x = mid[0]`, `for s in spans`), which still views what the item views;
  - through the result of a call (`same(into)[0] = v`) when several parameters may be the target;
  - of text a function or method builds while its caller has `provide allocator: arena` in force, into what the caller passed by `ref`, as `ref this`, as a writable `Span` or as `dyn ref`;
  - of text a function value builds under such a `provide`: a function used as a value or a lambda that stores it in its own parameter (`apply(ref xs, with: fill)`), and one that returns it to a function that stores it (`put(ref xs, with: () => $"…")`). A parameter's type need not say `uses alloc`, so any function or lambda of the program with the same parameter types that allocates counts.
- A lambda that stores the text it is passed, or text it builds, through what it captured (`(v) => { s[0] = v }`) is still allowed, but a call of a function value that may be that lambda now counts as storing it: passing it text of an arena or a buffer that ends sooner is refused (BYN3305). Any function value with the same parameter types counts, so a function may be refused because of a lambda elsewhere in the program; store `v.copy()` in the lambda.
- A function that stores a view of one `ref` parameter in another can no longer be used as a function value (BYN3305), nor can a lambda do so: its type does not tell the callers.
- `unsafe because` does not turn off the check on what a callee allocates and stores under a `provide` written there (Q1445). To keep what a function builds under an arena, let it return the text and store a copy made outside the `provide`.
- `for (_, v) in counts() { … }` releases the storage of the map the call returned; it leaked. Text built for its keys still does (`docs/bayan-guarantees.md`).
- Two errors about the same type in a `.compute` scope (BYN6403, BYN6404) could name it with damaged text in the second one: the compiler read memory it had freed.
- A store through a narrowed optional (`if held is not null { held[0] = [4, 5, 6] }`) releases the value it replaces, as it does for any other place. So does one through a span a call returns (`all(ref s)[0] = v`).
- A temporary borrowed by a `var` local (`var xs = wrap(fresh().span)`) is released at the end of the block when parts of the local are read or passed as `ref` (`read(ref xs[i])`), unless the function called could keep a view of it.
- An error whose payload owns storage (`held(List<i64> items)`) is freed only when no other place can hold it. A function
  that returned or failed with an error it was lent, such as `Bad pass(Bad e) => e`, `fail this.e` or a `Result` made from
  a parameter, handed its caller a second name for the same storage; the caller freed it, and the first name then read
  freed memory or freed it again. 0.5.8 has the bug too. Such an error now stays allocated instead.
- An error held in a local that is only passed to functions that read it is freed at the end of its block; it leaked.
- On Linux, `scripts/hardening/sanitize.sh --leak-shapes` fails when the C compiler cannot build and run an AddressSanitizer
  program. It printed `skipped` and passed, so the release gate could pass with nothing checked.
- `Fs.entries` on macOS checks each record a file system returns before reading it, and reports an error for one that does
  not hold what it says it does.
- A task that holds `this`, a field of it, or a map entry of it (`spawn bump(ref nums.slot(1))`) now keeps that storage: passing `ref this` on, calling a method that changes the field, storing an item, or using the map before the task ends is refused (BYN3323, BYN6214, BYN3324). These programs compiled before and could read freed memory.
- A spawn in one arm of an `if` or `switch` no longer refuses a change in the other arm, unless a loop runs both.
- A function that stores a view through a writable `Span` (`void keep(Span<ReadOnlySpan<i64>> into, with ReadOnlySpan<i64> v) { into[0] = v }`), or into a `ref List<...>?` narrowed by `is not null`, is now known to its callers as storing it. A caller whose list would outlive the stored view's source, or that changes that source while the list is used, is refused (BYN3305, BYN3323). These programs compiled before and could read freed memory (Q1444).
- A lambda may no longer store its own `Span` parameter through a captured `Span` (BYN3305): write a loop in its place, or store a copy.
- Two new refusals come with this. A text view (`sb.view`), arena text or an array literal that a helper stores into a longer-lived list through a writable `Span` is refused (BYN3305). So is passing one value as `dyn ref I` next to a writable view of a list, when the function calls a method that could store one in the other (BYN3327): the compiler cannot see which type's method runs, so it assumes the store. Call the method on the value itself, or take the type instead of `dyn ref I`.
- Copying items between two lists is not affected: merging, sorting, swapping or copying `string` and view items between two lists, or two fields of one `this`, through `mutableSpan()` compiles. An item keeps a borrow of what it points into, not of the list it was read from, so `into[0] = from[0]` on two span locals now also compiles when the source list is freed first (it was BYN3305 before).
- Calls through `dyn ref` and interface methods now summarize all conforming implementations (plus default interface bodies) instead of falling back to assuming every argument is stored into every writable argument, and the fallback skips pairs whose source cannot borrow or whose target has no room for a borrow.
- A postfix `if`/`unless` condition now follows execution order in borrow-liveness checking: a borrow used in the condition is no longer treated as used after a modification in the guarded statement (`s.b = null if p.value.path != now`), unless an enclosing loop can re-enter the condition; conversely, a borrow used in the guarded statement after a modification in its postfix condition is still rejected (BYN3323).
- Temporary owners viewed through `.bytes`, `.span`, or slicing (`[a..b]`) — including interpolations (`$"...".bytes`), fresh text or lists returned by function calls, and method receivers — are now released at the end of their statement (or enclosing block when bound to a non-escaping local) instead of leaking.
- The borrow check now follows what the payload of an error borrows, as it does for a `union`. A program could build text under `provide allocator: arena`, keep it in an error and read it after the arena was freed; 0.5.8 accepts that. Refused now:
  - storing such an error in something that outlives the arena, directly, in a called function, through a function value or from a `catch` (BYN3305);
  - failing with it, passing it on with `try`, or returning it in a `Result`, out of the arena's block (BYN3306). That includes `try Io.run(…)` in the block, since `IoError.signaled` holds the child's output. `defer failing (e)` that stores `e` is checked too.
- The same check now covers a spawned call: a `scope` fails with its error whether the task is joined or not, so the error cannot carry memory of an arena that ends before the caller reads it (BYN3306, or BYN3305 at the `catch` that keeps it). An error a task takes from its own `ref` argument counts at `join()` too. A payload that is copied when the call ends goes into the allocator the call was spawned with, and the check does not count on a copy, so failing with text from an arena of the enclosing function needs a `.copy(to: …)`.
- `catch (Set.variant)` passes the cases it does not handle on to the caller, so they are checked like those of `try` (BYN3306). Only what they can hold counts: a `catch` that handles the one case with text may stand in an arena.
- An error that borrows nothing from the arena may leave it: a literal, a number, a case without a payload, or text copied with `.copy(to: outer)`. The error of a function value or an `extern` function counts as borrowing any argument it could hold, since its body is not known; call the function by its name, or catch the error and fail with a new one.
- Closed the remaining arena-escape use-after-free paths (Q1444): storing arena-allocated data through `dyn F` closures, non-mutating methods on structs/interfaces/generics holding writable views, cross-package `dyn ref` calls, `Callbacks.call` registrations (including pre-`.arm()`, branch/defer/catch/`ref`-param key overwrites), and spawned tasks sharing a provided arena or receiving a `Callbacks` key or a read-only `dyn ref` backed by a writable view.
- Guarded `t25FreesStorage` in region analysis against cyclic struct, union, and error types so invalid self-containing types emit `BYN2036` instead of overflowing the compiler stack.

### Changed
- Recorded how to retry the 0.5.8 macOS checks when GitHub cannot assign a hosted runner, without bypassing the release gates.
- `bayan test --mutate` mutates only the project's own code. Each site in std or a dependency cost a whole-program recompile, so a project with dependencies looked hung (Midad). It prints `mutate: N sites in M files` and `mutate: type-checking mutant k/N` on stderr (spec §19.2, §20).
- `scripts/release/cut.sh` refuses a release without `changelog.d/summary.md` (highlights, what to do before upgrading, known limits) and puts it above the change list, so the release notes open with it. `ship.sh next-dev` no longer stops at the bootstrap commit when it regenerates on another host.
- A comparison, `&&` or `||` in a `catch` fallback must be inside parentheses (BYN1304): `ready() catch false && on` meant `ready() catch (false && on)`. `bayan format` adds the parentheses without changing the meaning, and `catch (…)` around an operator expression is now that fallback (Q1314).
- Every diagnostic code has a new number whose digits have a meaning (spec §21.1, "Reading a code"): the first digit is the kind of mistake, the second the topic, the third the group, and `x8xx` is an old or foreign spelling, `x9xx` a lint. This happens once. `bayan explain <old code>` names the new one, and the site has the whole table. **Before you upgrade:** a script or CI check that looks for a `BYN` number, in text or in `--diagnostics json`, needs the new one, and so does `@allow(BYN…)`. Replace all numbers in one pass: many old numbers now name another diagnostic (old BYN3004 is BYN3323, and BYN3004 is a read before assignment).
- BYN7103 (a contract that is not `bool`) names the clause it is about: an `expects` clause is no longer called a `requires` clause (Q1272).
- Converting a constant that does not fit to an integer type is now a compile-time error (BYN2313) instead of a panic on every run: `u8(300.0)`, `u8(-1.0)`, `i32(1.0 / 0.0)`, and also `u8(200 + 100)` or a constant's name (Q1332).
- On macOS `Fs.entries` now reports `hidden` for files with the Finder's hidden flag (`chflags hidden`), not only for dot files (Q1392).
- **Breaking:** the built-in moment type is `Instant` (`Instant.now()`, `Instant.fromNanos(n)`); `Time` is gone, with no alias, and is kept for a time of day. Code that still says `Time` gets an error whose help names `Instant` (decision 035).
- **Breaking:** a plain function parameter is for the call only. Storing it, returning it inside a value or capturing it in a stored closure is the new error BYN3318, where it happens. To keep a function, take `dyn (A -> B)` (decision 035). In return, a `dyn` closure can now be passed as a plain function to any Bayān function, and a lambda held in a local can be passed to a builder inside a loop.
- **Breaking:** a `move this` method can no longer be called on part of a value or on a borrowed one (`bag.items.finish()`, or a parameter that is not `move`): BYN3204, as `move` of the same place. Such code could read freed memory. Call it on a local variable that owns the value. The built-in `close`, `join`, `wait` and `unlock` still work on a field, tuple item or list element that can be written.
- The name `if let` or `while let` binds to a call's result now owns it, so it can be moved, closed or given to a `move this` method.
- `take()` works on an optional of any unique type, a struct that holds a `Sender` or a `List` too; it was refused for structs (BYN3205).
- Joining a task a second time through a list, a field or a loop variable panics ("join of a task that was already joined"); it read freed memory. `for t in tasks { t.join() }` works as before (runtime 38).
- Moving a list or map between tasks no longer copies its storage: `send(move xs)` and `receive()`, a `move` argument of a `spawn` with `workers: .compute`, and a result that `join()` returns hand the buffer over. Handing over 100,000 integers through a channel takes under a microsecond (0.14 ms before). A `string` inside is still copied, by `send`, and again by a `receive()` in a child task. For 100,000 structs with a string, `send` takes longer (2.3 ms, 1.4 ms before) and `receive()` in `main` almost nothing (2.4 ms before); when a child receives them, the two together take about a quarter longer than before.
- `guard.value.items.take()` and `removeLast()` on a `Mutex` or `AsyncMutex` can be returned or stored past the guard; BYN3306 refused it, so programs had to copy.
- Constructing a struct whose members are all `static` (`Tools {}`, `Tools()`) is now an error (BYN2208). A struct with no members is still constructible (Q1315).
- A required parameter without a particle is labeled by its own name: `void transfer(i64 amount, i64 fee)` compiles and is called `transfer(7, fee: 2)`. It was an error before (BYN5004 and BYN5006, both retired). A call that leaves the label out is BYN5104. `bayan check` suggests a particle for the names `source`, `src`, `destination`, `dest`, `via` and `using` (BYN5932, `particles.ownName`).
- `bayan check` now warns when `through` labels something that is not the last value of a range (BYN5931, `particles.through`), and says what to write instead. Set `lints: ["particles.through": .none]` in `package.byn` to turn it off. Builds are not affected.
- `bayan check --count-lint <name>` prints how often a style lint fires, whatever its severity.
- BYN5905 (`sorted` on a `ref this` member) is a warning now and checks only `public` members of `public` structs, as decided on 2026-12-04.
- An `expects` clause and a `requires` rule must be pure (BYN7203): no printing, files, waiting or other effect, and in `expects` no new memory. Move such a check into the body: `fail .unknownAccount unless lookup(payer)`.
- In `std.regex`, `\s` and `\S` now cover every Unicode `White_Space` rune (the vertical tab, U+00A0 and U+3000 included), as `\w`, `\d` and `\b` already cover all scripts (Q1391).
- The spec now says that struct literal fields are evaluated in written order (Q1324) and no longer lists `where` and `select` on a list as lazy (Q1393).
- `Io.stdin.readAll()` and `Io.stdin.readAllBytes()` now return untrusted values, as `readLine` does: clear the mark with `.trustUnchecked() because "…"` after checking them. `Untrusted(x)` of an already untrusted `x` is now `x` (Q60).
- `try` is a prefix operator over the call after it and what is chained to that call (spec §8, approved in revision 0028):
  - `try f() + 1`, `try f() + try g()`, `assert try f() == 42` and `try f() ?? 0` compile without parentheses. Code that has them compiles as before.
  - A failing call in the middle of a chain is handled: `try load().port`.
  - BYN4305 now means "`try` on an operand that cannot fail", such as `try !f()` or `try (f() + 1)`. Its fix moves `try` to the call that fails.
- **Breaking: a value with a live writable view is out of reach.** While `let s = xs.mutableSpan()`, a `Span<T>` from a slice or a writable `dyn ref` is still used later, any other use of `xs` (a read, `xs.length`, another view) is BYN3327, and one call cannot take a writable view of a list and the list. Taking a writable view of a list of lists while another borrow is live is BYN3323. Before, `let v = xs[0].span; s[0] = [7]; print($"{v[0]}")` compiled and read freed memory. Use the view (`s.length`), or use `xs` before it or after its last use (Q1320).
- `bayan cc` refuses a `.byn` input and says to build it with `bayan build`, linking C objects with `--link-object` (before: the C compiler's own error).
- **Breaking:** `close`, `wait` and `unlock` on a field, tuple item or list element (`link.sender.close()`) need a place that can be written: through a `let` or a plain `move` parameter it is BYN3100, as other changes of it are. Declare the variable with `var`. Closing a whole `let` still works (Q1435).
- `bayan check` is faster on large programs: about 17 s instead of 42 s of processor time on the compiler itself. The 42 s is the 0.5.9 development version before this change, not the released 0.5.8. The borrow check looks at a function again only when something it depends on has changed.

### Added
- `bayan build --link-object <file>` links an object file or static library, such as the Objective-C glue `bayan cc -c glue.m -o glue.o` makes. `bayan cc` takes `--cpu baseline|native` as `bayan build` does and shares its zig cache, so `bayan clean --cache` covers both. When no C compiler can build for a target, `build`, `run`, `test`, `dist` and `cc` all report BYN9106, which says what is missing and how to fix it (before: an uncoded `bayan:` line).
- `scripts/release/ship.sh local-ci <run-id>` runs, on an Apple silicon Mac, the macOS golden shards that GitHub canceled for lack of a runner; `cut` and `merge-release` accept those recorded passes in place of the missing jobs, and nothing else.
- `skills/bayan/SKILL.md`: a short guide for AI agents that write Bayān, with examples that CI compiles.
- `bayan bundle --dev` builds a package into an ad-hoc-signed macOS app, `out/<mode>/<target>/<name>.app`, so a program can test what macOS gives only to apps (notifications, the Dock, permissions). The identifier comes from `bundle: Bundle { id: "org.example.tally" }` in `package.byn` or from `--id`. A `locales` directory of the package goes with it. Release bundles are not built yet.
- `@discardable` on a builder method lets a caller leave out its result: `ui.label(text, to: row)` needs no `let _ =`. It is only for a `ref this` method that cannot fail and returns a struct of plain values, such as an id (decision 035).
- `e.name` is the name of an error's case, as on an enum: `"timeout"` for `DbError.timeout`, payload or not. It works on a caught error and on `Result.err`, so a failure report needs no mapping of its own. Where the case is known and has a payload field named `name`, that field is still what `e.name` reads.
- `Fs.clone(path, to: target)` makes a copy that shares its disk blocks with the original until one changes, on APFS (macOS). Elsewhere it fails `IoError.unsupported`; it never copies the bytes itself.
- `Io.create(path, replacing: false)` makes a file only if nothing has the name, and fails `IoError.alreadyExists` otherwise.
- `Fs.syncDirectory(path)` flushes a folder to disk, so a rename in it lasts through a power cut. On Windows, which has no such call, it only checks the path.
- On macOS `Fs.entries` reads a folder many entries at a time (`getattrlistbulk`) instead of asking for each name: about half the time on a folder of 2,131 files, with the same results.
- Extended attributes on macOS and Linux: `Fs.extendedAttribute(path, name:)`, `Fs.setExtendedAttribute(path, name:, to:)`, `Fs.extendedAttributes(path)` and `Fs.removeExtendedAttribute(path, name:)`. On Windows they fail `IoError.unsupported`.
- `Fs.info(path)` gives a `FileInfo`: kind (file, directory, link, fifo, socket, device), size, times, mode, device and file number. `followingLinks: false` reads a link itself.
- `Fs.readLink(path)` reads the text of a link; `Fs.symlink(path, to: target)` makes one.
- `Fs.rename(path, to: target, replacing: false)` fails `IoError.alreadyExists` when the target exists and moves nothing. The system decides in one step, so no other program can take the name in between. A file system that cannot do this fails `unsupported`.
- **`not null let x` in `switch` arms and nested patterns.** `case not null let guest:` matches a present optional and binds it as a `T`; it also works in a `switch` expression, `Pair { a: not null let x }` and `.booked(not null let guest)`. `case { } x:` is now BYN1844, and `bayan fix` rewrites it (Q1387).
- `import std.text` has Unicode text operations that depend on no language or machine (Unicode 16.0.0): `Text.uppercased`, `lowercased` and `titlecased` with the full mappings (`ß` gives `SS`, a final `Σ` gives `ς`), `Text.caseFolded` and `Text.equalsCaseless(a, to: b)`, `Text.normalized(s, as: .nfc)` or `.nfd` and `Text.isNormalized`, `Text.graphemes(s)` for the characters a reader sees, and the simple case mappings of one `rune`. Text with nothing to change is returned without a copy, by all but `titlecased`.

### Revisions
- 0038 — Diagnostic codes that can be read (`docs/revisions/0038-diagnostic-codes.md`)

### Status changes
- BYN3104 (cannot modify this value) (Features): new, built
- Naming checks BYN5003, BYN5005, BYN5905, BYN5902 (Other features): new, built
- Style lints BYN1901, BYN1911–BYN1932 and `bayan fix` (Other features): new, built
- `Fs.rename` and `Io.create` with `replacing: false`, `Fs.syncDirectory`, `Fs.info`, `Fs.readLink`, `Fs.symlink`, extended attributes, `Fs.clone` (Other features): new, built; run on macOS only so far
- `std.text` (Other features): new, partial

## [0.5.8] - 2026-12-23

### Fixed
- A plain `let a = Arena()` is freed when its block ends (it leaked its slabs; Lawh leak #1). `Arena` is now `unique` (spec 036 R2, Q1317): `let b = a` is BYN2780 (write `move a`, or pass it by `ref`), a moved arena is freed once by its new owner, and a returned one by the caller.
- A capturing lambda passed to a `ref this` method's plain function-typed parameter (a nested builder, `ui.column(by: (ref u) => u.text(name))`) is no longer BYN3002: its environment is lent for the call only. What its captures borrow, a function-typed `out` argument and `dyn` parameters are still checked (Q367).
- Call temporaries are released by default (release 0.5.8): a `List`, `Map`, `Owned<dyn I>` or interpolated string passed to a call, method, builtin member, closure or comparison, or used in a `while` condition, `switch` subject, `try`/`catch` value or `for` over a string's bytes, is freed at the end of its statement unless the region summaries say the reader may keep it (Lawh's `twice(make(1000))`). Known gaps Q1399 (a borrowing result that is bound) and Q1400 (text a call returns) are listed in `docs/memory-leaks.md`; `scripts/hardening/sanitize.sh --leak-shapes` runs the `run/leak-shape-*` corpus under LeakSanitizer in landings and the release gate.
- Calling a public generic of another module or package with your own type no longer panics with "internal error: instantiating a generic reported BYN2005" when the generic calls an interface method that your type implements without `public`. A generic's body is checked for access once, in its own module.
- A program that only drops an `Arena` (or a `File`/other handle) no longer runs `main` as a scheduled fiber with a worker pool; only ops that need the scheduler do (regression from spec 036 R2).
- A lambda passed to a plain function parameter that the callee stores into a `ref` struct field, a `ref List<F>` or a returned struct is no longer treated as lent for the call only; storing a capturing one is BYN3223 again, where it was a use after free. A builder that only calls its parameter (`ui.column(by: (ref u) => u.text(n))`) is still accepted, even when `Ui` holds closures (Q367).
- The landing queue prunes finished test clones on a host whose disk floor refuses a landing, before each retry (`in-clone.sh prune`, `run.sh ... prune`); the driver interrupt test counts only its own sleepers, not every `sleep` on the host.
- Landing: git 2.39 (Debian 12, wp1) reports a held index.lock during the merge into dev as "Unable to write index" and leaves MERGE_HEAD; the landing now treats that as transient and aborts the leftover merge before retrying (entries 36 and 40).
- The four known leak-shape gaps of 0.5.8 are closed: a call result handed to a `move this` method and a borrowed `switch` subject are released (Q1401); a temporary a `let`/`var` binding borrows lives to the end of the binding's block when the binding cannot escape (Q1399); a plain owning argument to a `dyn F` closure call is released after the call (Q1399); the text a fresh-text function returns (an interpolation, a local `StrBuf.finish()`) is released when the caller only reads it (Q1400, new runtime `byn_str_release`). `scripts/hardening/leak-shape-gaps.tsv` has no rows left.
- `sanitize.sh --leak-shapes`: the ASan probe runs under `setarch -R`, a file-size cap and a 30 s timeout, like the runners; on wp1 WSL (kernel 6.18) the bare probe looped on `AddressSanitizer:DEADLYSIGNAL` and wrote 17.6 GB of log.
- A runtime handle held in a struct field, a `List` element, a `Map` value, an optional, a tuple or a union payload (`Sender`, `Receiver`, `Mutex`, `AsyncMutex`, their guards, `Arc`, `CancelSource`, `Child`, `ChildReader`, `ChildStdin`) is now dropped when the value holding it is (it leaked, and a `Sender` kept its channel open forever). Spec 036 R1: one drop table (`ltree.dropsHandle`) serves locals and containers.
- The parser test `parser t29: main routes its arguments` no longer removes the shared `tmp/parser-t29` directory, which raced with a test running in parallel and failed it on macOS CI.
- `Result` values and their error payloads are released (release 0.5.8, spec 036 R1, R3): a `Result` local, call result or error value holding a `List`, `Map` or owned text frees it when its block ends; `run/leak-shape-result` and `run/leak-shape-error-value` leak 0 bytes under LeakSanitizer (65.5 MB and 16.4 MB before).
- `ship.sh dry-run` runs the pull request's range checks (`golden-commit-check.sh`, `bootstrap-fresh.sh` over `main..release/<v>`) before it pushes, so a range the PR would refuse is caught locally.
- A `StrBuf()` local only grown, measured or cleared frees its block when its block ends, on any exit (release 0.5.8, spec 036 R1; runtime version 33: `BYN_WRITE_OWN`, `byn_strbuf_own`, `byn_strbuf_view`). A view (`finish()`, `view`) hands the block to the text, and a buffer copied, passed, moved, returned or stored is left alone; `run/leak-shape-strbuf` leaks 0 bytes under LeakSanitizer (65.5 MB before).
- A note that names a type declared `struct unique` now spells the declaration that way (it said `unique struct`).
- Temporaries inside a `defer`, `defer failing` or `defer canceling` body are released at the end of their statement on every exit path; before, each one leaked (Q1414).
- Single-owner error values outside `catch` now release their owning payloads (plan 058 task 5, spec 036 R3): fresh read-only error locals (constructed, returned, reassigned, switched, or passed to `fail`) and temporary error call results release their `List`/`Map` payloads via `ldScanResults` and `ldTempOwns`, with `ldHandOver` clearing the local on `fail`; copied/passed/stored error values and `Result`s remain documented gaps to avoid double free (`run/leak-shape-error-payloads`).
- `lib/std/json` tests release a 10,000-level tree instead of a 1,000,000-level one, whose recursive release overflowed the stack now that `assert` temporaries are released (Q1413: iterative release proposed for 0.5.9).
- Full-scope landings run the script tests (with the docs check) after golden, so a stale generated file such as `src/semantics/stdsource.byn` no longer lands.
- Assigning over an existing entry of a `Map`, an element of a `List`, or a field inside a lock's content now releases the old value instead of leaking it. Plan 058 task 5.
- The last `Arc<T>` handle and a dropped `Mutex<T>` or `AsyncMutex<T>` now release what their `T` owns, through the same drop table as any other value: a `Sender` in a struct inside an `Arc` ends its channel (it stayed open forever), and the `List` and `Map` buffers inside a lock or an `Arc` are freed (they leaked). Plan 058 task 3.
- Non-`dyn` `Owned<T>` boxes are now released with their owner (as locals, in struct fields, collections, optionals, on assignment over, and with moves clearing the old owner): the payload's owned storage is released first, then the box is freed with its recorded allocator via `byn_owned_release` (Q1329 (6b), plan 058 task 5).
- Owning locals of blocks nested inside a `scope` body (and places assigned over inside a `scope` body) are now released at their block exit on every path instead of leaking (plan 058 task 5).
- Building an `Arc`, `Mutex` or `AsyncMutex` from a moved list, map or struct no longer leaks the original: buffers already in the general allocator are taken in place, and strings copied into the shared value are released when it drops (Q1416).
- `switch move` subjects whose arms bind an owning part through an `and` pattern, a property getter, or an error pattern now release the rest of the subject temporary at arm exit instead of leaking it (plan 058 task 5).
- A `for` loop over a user iterator (`IIndexable` or `IEnumerator`) returned as an rvalue now releases its spilled iterable when the loop ends on every exit path; before, its owned storage leaked.
- The API index lists the new `cleanup` and `split` defaults; landings run `api-index-check.sh` as CI does, and the Fil-C job uploads its logs when it fails.
- CI on dev: `run/ffi-clayout-function-field` no longer has a Linux-only `fopencookie` arm, so its `emit/run-c` digest is the same on every host and Fil-C passes; `runtime/libc-uses.txt` lists the condition-variable, console-handler and atomic calls 0.5.8 added; landings run all four static index checks of the CI's "other parts" job.
- Fresh builtin results, fresh struct, tuple, union and list literals, and arguments of builtin calls that only read them are released at the end of their statement (leak plan 058 task 4, steps 1 to 3).
- Tests: `run/ffi-callback-foreign-thread-panics` declares `pthread_t` as a pointer, as `run/ffi-callback-nullable` does; under Fil-C an integer handle lost its capability and `pthread_join` trapped whenever the main thread reached it first.
- The Fil-C hardening run leaves out cases marked with a `.filc-slow` sidecar (the 2,000-iteration `run/leak-shape-map` and `run/leak-shape-list-control`, which timed out under Fil-C's runtime and stay covered by the ASan/LSan leak-shape gate), and lists them as excluded.
- Memory: three 0.5.8 use-after-frees from the statement-temporary release are fixed: a `for` loop over a call's list, a `switch` arm that stores a string binding, and `where`/`select`/`first`/`firstWhere` over a call's list no longer free a temporary the statement still holds views of.
- Tests: the `BAYAN_TEST_PROGRESS` driver test checks the run-start line on Linux only, where the progress monitor can reach the runner's stderr.
- Memory: a fresh owning argument to a user function is now freed at the end of the statement whenever the borrow checker shows the result cannot borrow it (plan 058 task 4 step 4); before, only arguments of a few self-contained types were.
- Tests: the ownership test `DebugCCompilesStandalone` gives its hand compile of the runtime 10 minutes; zig on a cold Windows runner took longer than 120 s.
- Tests: the in-process `--jobs 4` golden driver test runs under `Io.Evented`, so on Windows its workers start (a test block's simulated scheduler starts no child).
- `bayan test` on Windows: a failing or panicking test block in the worker pool is reported as such; the pool read the block's negative exit status as no result ("worker stopped while running this block").
- Memory: the call operands that a `for` iterable, a `switch` with a view binding or a `where`/`select`/`first` receiver keep alive are released when the enclosing block ends, where no view can escape the block (a function's top-level block with no `defer`, in a function that returns, fails with and stores out no borrow); elsewhere they are still kept.
- Memory: hardened `ldFnMayEscapeBorrow` in the C emitter so block-lifetime release of kept `for`-iterable / `switch` / list-query operands stays conservative (keeps the temporary) when the function body assigns to or mutates a non-local (module-level `var`), creates a lambda/closure, uses `move`, contains a `spawn` or `scope`, or calls a function that `callMayStore` / `extern` marks as potentially storing a borrowed argument.
- Memory: a function that only says `catch panic("…")` no longer keeps the text a `for` loop's items view; a loop that stores an item through a mutable `Span<string>` parameter now does keep it (it could have been freed too early).
- Memory: the text a call makes for an interpolation hole (`print($"{label(id)}")`) and `joined` text that is only read are freed at the end of the statement.
- Memory: a list query with a lambda that captures nothing (`xs.where((s) => s.length > 0)`) no longer keeps the text that views in the same function read, and `$"{ok ? label(id) : "-"}"` frees the text of the arm that ran.
- Q1400 (G4, G5): read-only `let` string locals initialized from a fresh-text call or `List<string>.joined` are released with `byn_str_release` at block exit when no view escapes, and `ldComputeFreshText` marks interface methods whose every witness is fresh (covering generic instantiations calling interface methods).
- Release preflight: the nightly modes skip the coverage file for cases that end by SIGTERM (exit 143), know the function pointer `p` of the C function-pointer thunks, and list `abort` among the direct libc calls of emitted C; `tools/selfhost/result-cache.byn` empties the window arena before `rehome`, which BYN3005 refused.
- Updated the self-hosted emitter API index to match the ownership helpers in 0.5.8.
- A `StrBuf` frees its storage wherever it lives: in a `List`, returned, passed by `ref`, or over a caller's span. Before, only a local used in place did, and every other one leaked each block it grew out of. Text taken with `finish()` or `view` stays valid as before.
- Memory: text made for a call is freed after the statement only when the types of the call leave no room to keep it, or when the callee's body proves it only reads it. Before, a store through an error payload, a local span or `dyn ref`, a narrowed optional, a type parameter, an interface's default method or a closure given a list could be missed, and the text was freed too early. Only 0.5.8 development builds were affected.
- Memory: text made for a call is also kept when the statement stores a view of it through a list copied by `appendAll` or `replace` (`xs.appendAll(split(line()))`), through a span that a function value returns, or through a function held by an object behind an interface. Only 0.5.8 development builds freed it too early.
- Memory: text made for a call (`put(slots, by: label(id))`) or for a `for` loop's items is kept when the callee or the loop can store it through a plain parameter that reaches the caller's storage: a `Span<string>` (also inside a tuple, optional, list, generic struct or lambda capture) or a `dyn ref`. It was freed at the end of the statement while the caller's array still pointed to it. Only 0.5.8 development builds had this.
- A local `List<string>` filled only by `append` of text made on the spot (an interpolation with a hole, a call that returns new text, `joined`) now frees its strings when its block ends; until now it freed only its buffer. The list may be read with `.length`, `joined(by:)`, `xs[i]` and `for x in xs`, as long as each item is only compared, measured or copied into other text. A list that is passed on, returned, given a literal, or whose item is stored elsewhere keeps its strings, as before (Q1400, G2).
- Debug builds no longer panic with `second owner of List<…>` on correct code that returns or fails with an owned local inside an optional, a union, an array, a `Result` or an error (`return best` in a function returning `List<i64>?`; `std.regex` `findAll` run twice). The ownership checker kept its record of the local after the value was handed over, so the next owner of the same block looked like a second one. No program had two owners; safe and fast builds are unchanged.

### Changed
- `bayan test --jobs N` reports live progress on stderr when `BAYAN_TEST_PROGRESS=1` (set by `scripts/test.sh` and `scripts/hosts/in-clone.sh`): `golden: prebuild start, N programs, J jobs`, `prebuild i/N` and `i/N done, F failed` every 60 s (the latter also every 500 cases), `run start`, and `golden: FAIL <case>` as each failure happens; stdout and the summary are unchanged.
- The build cache orders entries for eviction with a stable merge sort (O(N log N)) instead of an insertion sort, so trimming a cache of tens of thousands of entries stays fast (design `docs/design/2026-12-19-per-module-c-cache.md`, Neon's finding 7).
- `bayan cc` without `--mode` now adds the C dialect flags `bayan build` uses (`-std=c11 -fwrapv -ffp-contract=off`) after the target flags, but not `-w` or any optimization flag (Q1408).
- CI now caches the pinned zig installation and `tmp/zig-global` (`ZIG_GLOBAL_CACHE_DIR`), skips re-downloading zig when already present, and retries network fetches (`curl`, `apt-get`, and `git fetch`).
- The landing queue retries transient failures (git locks, network, a host short of memory), lands docs-and-scripts-only branches without golden, runs leak shapes on a second host while golden runs, and lands two or more pending entries as one merge train (`LANDQ_TRAIN=1`, default; one by one when the train fails); design `docs/design/2026-12-19-faster-landings.md`.
- `bayan test tests/cases --jobs N`: golden workers claim cases one at a time (`claim-<i>`, read from 100-line `chunk-<c>` files) instead of taking the fixed `i mod N` slices, so no worker runs on alone at the end; a case with no result names the worker that claimed it (Q1411 (d)).
- `bayan test <cases dir>` no longer runs two prebuild passes over the exported (`emit-c`, `sem`, `lex`, `parse`) cases before any case starts: a worker builds a case's program the first time a case needs it, in a `--golden-build` child, outside the case's time limit, and one process per program at a time (a `<key>.lock` beside the entry in `golden-programs`). Each case's program key is computed once per run instead of twice. `--golden-prebuild` is gone.
- `bayan test tests/cases`: the golden workers claim the cases that failed last time first, then the slowest first under `--jobs N` (fastest first with one worker), from a run history in `tmp/golden-history.tsv` (one line per case, rewritten each run, capped at 100,000 lines); the shared prebuild programs are dealt slowest first by their recorded build times, so the emitter programs start at once in a cold run. The report keeps case order. Each worker checks the `$BAYAN_EXE` driver once instead of once or twice per case.
- Linux release binaries (`bayan`, `bayan-lsp`, x64 and arm64) are built with zig for glibc 2.28 (were GLIBC_2.39) and the release fails when a binary needs a newer glibc (`scripts/release/glibc-check.sh`; decision 034). User builds are unchanged.
- Docs: decision 033 on argument particles. A replacement or fill value takes `by` only; `with` is a companion, configuration, service or context. The grammar guide §8 and the BYN5005, BYN5006, BYN5008 and BYN5108 pages carry a role table: one question per particle, with what it is used for and not for.
- Docs list all ten argument particles (`with` and `into` added) in the site pages and the library tiers and shorthands notes, and the spec's §3.16 *Placement* sentence now matches BYN2822 (fields, list and array elements and map values may hold a non-capturing function).
- Golden test hosts: the clones of a host now share one program cache, `~/code/.hosts/bayan-cache` (`BAYAN_SHARED_CACHE`: the golden-programs and the `BAYAN_CACHE` their builds use); `scripts/hosts/run.sh --no-shared-cache` opts out. The 3-day age sweep still bounds it. `BAYAN_GOLDEN_PROGRAM_BUILD` overrides the flags after `build` of a golden program (default `--mode fast`).
- Decision 035 records the owner's answers to eight open decisions (plain function parameters are for the call only; `Instant` for a moment, with no `Time` alias; `@discardable` narrowly; Q1404, Q1405, Q1410 answered). `ship.sh cut` runs the release preflight on bayan-test01 only; wp1's Git Bash check is manual.
- Leak plan 058: task 5 (owner holes) is done; what it leaves for 0.6 is named in the plan. Digest 9.
- The landing queue's `leakshapes` gate (`sanitize.sh --leak-shapes`, `land-branch.sh`, `in-clone.sh`) now runs ASan + LSan over `run/leak-shape-*` and every new or changed `tests/cases/run/*.byn` case on the branch (failing on any ASan finding or leak over `leak-shape-gaps.tsv` / `lsan-ratchet.tsv`).
- Landings run the Bayān test blocks (`scripts/test.sh --only bayan`) after the script tests; three blocks had fallen behind dev unseen.
- The spec specifies optional chaining `?.` (§3.6: evaluation once, flattening, no `ref this` members, `try` over the chain, BYN2248 on a non-null receiver); it is still not in 0.5. `docs/tooling.md` documents the agent loop `bayan format && bayan check --diagnostics json`.
- Docs: the spec, style guide and grammar name the mapping query `select` everywhere (no `tryMap`/`mapAsync`), the formatting interface `IDisplay`, use `at:` not `on:` and an `i64` `lineCount` in the style examples, allow the `I` prefix on interfaces in the naming guideline, and list `equals` among an `Untrusted` value's clean facts (LLM-oracle handoff, Phase A).
- Stage 0 (the C seed `bootstrap/bayan.c`) builds at `-O1` in `scripts/bootstrap-build.sh` and `scripts/pinned-bayan.sh` (cold bootstrap 58.8 s vs 66.2 s, same emit-c speed); the pinned-build and stage-1 cache keys include the level, so old builds miss. The final compiler keeps its level.
- `bayan test` now runs golden cases and test blocks in a fiber pool of worker processes on Windows (Q1411 b), matching `--jobs` concurrency on POSIX.
- `ship.sh gates <X.Y.Z>` dispatches the release-only CI gates (`release.yml` dry run, `ci.yml`) on `dev`, and `ship.sh cut` refuses unless both already ran green on dev's exact commit.

### Added
- `Io.Hosted(by:)`, `IHost` and `Io.turn()` (spec §18.1 rules 23–24), POSIX: `provide io: Io.Hosted(by: Owned(host)) { … }` runs the block's fibers only inside `Io.turn()`, which never blocks and runs at most 64 fibers; a runtime helper thread polls the block's descriptors, wake pipe and earliest timer and calls the host's `wake`, so a UI loop no longer polls. `Io.turn()` outside such a block panics; on Windows `Io.Hosted` panics (Q1403). Open choices: Q1402. Runtime version 33.
- `where T : struct` (copyable constraint, spec §11): parsed alone or with interface bounds; a unique type argument is BYN3226; inside the body `T` copies without BYN2780.
- `bayan cc [--target <name>] [--mode <mode>] [--] <args>…` runs the C compiler `bayan build` uses (`BAYAN_CC`, else `zig cc`, else `cc`, `clang` or `gcc`) with the build's target flags and, with `--mode`, its C flags for that mode, so C and Objective-C glue builds for any Bayān target without calling `zig cc` by hand (spec 034 phase A).
- `bayan test <cases dir>` remembers passing golden cases (`run`, `diag`, `diag-json`, `lex`, `parse`, `typed`, `manifest`) in `<BAYAN_CACHE>/v1/golden-results/` under a key over the driver, runtime, lib/std and the case's files, and reports them `passed … (cached)` with `◆ N passed (M cached)`; `--no-cache`, `CI`, `BAYAN_UPDATE`, coverage and mutation bypass it (docs/design/2026-12-19-golden-result-cache.md).
- The ownership verifier (plan 058 task 6): after lowering, every expression making a value that owns storage must be moved, returned, bound, stored or held by a cleanup, else an internal error names its span; off by default until the compiler's own findings are fixed (Q1412), with the known gaps Q1399, `dyn F` closure arguments and Q1401 allowlisted.
- Style lint `params.resultStruct` (BYN5109, off by default, `bayan check` only): reports a function with more than one `out` parameter, or a `ref` parameter that is only ever assigned whole; return a value or a result struct instead (decision 033 P6, spec §10, §19.2).
- `docs/design/2026-12-19-particles-with-into.md`: why 0.5.8 added the `with` and `into` particles and the `through` lint (BYN5108), with the language before and after.
- Two particles join the closed set (spec §10, grammar guide §8): `with` (a companion, configuration or replacement value, `render(page, with: options)`) and `into` (the container a call fills in place, `format(value, into: ref buffer)`). `with` stays a keyword elsewhere and is a label only before `:` or a parameter's type. The style lint `particles.through` (BYN5108, `bayan check` only, off by default for now) reports a `through` parameter that is `ref`/`out` or has no order (Q1407).
- `Process.cleanup = f`: a restore hook that runs at most once when `main` returns or fails, on a panic (after `Panic.handler`) and on an unclaimed SIGINT, SIGTERM, SIGHUP or SIGQUIT (or a Windows console event), before the process ends by the signal. Set it beside `Panic.handler` in the leading statements of `main` (§7.6).
- `Signals.open([.resize, .terminate, …])` returns a `SignalReceiver` whose `receive()` parks until a claimed signal arrives (SIGWINCH, SIGTSTP, SIGCONT, SIGINT, SIGTERM, SIGHUP, SIGQUIT as `Signal` cases); repeats coalesce, a second claim fails `alreadyExists`, dropping the receiver restores the previous dispositions, and `Signals.stopNow()` raises SIGSTOP (§13.11). POSIX only for now; on Windows `Signals.open` panics (Q1406).
- `bayan build --split-c` / `bayan run --split-c` (or `BAYAN_SPLIT_C=1`), opt-in and not in the usage text yet: the C is emitted as `bayan-prog.h`, `prog-data.c`, `prog-helpers.c`, one `m-<module>.c` per module and `prog-main.c`; each unit's object is cached under `<cache>/objects/` (its own 20,000-entry cap, bytes shared with `$BAYAN_CACHE_MAX_MB`), so a rebuild after editing one module's bodies recompiles only that unit (`-v` prints `objects: N compiled, M reused`). Without the flag the emitted C is unchanged.
- `BAYAN_TEST_TIMINGS=<file>` makes a golden run of `bayan test` write one TSV line per case: case, bayan ms, C-compile ms, link ms, run ms, cache hit (y/n/-), total ms, phase (prebuild/run). Under it a program's C is compiled and linked in two calls so they are timed apart; unset, nothing changes.
- `--diagnostics json` now emits optional `mismatch` and `related` (capped at 16) fields, with initial emitters for BYN2202, BYN3004, and BYN6002.
- `docs/bayan-guarantees.md`: what a Bayān build checks at compile and run time, what leaks by design, what is trusted (the C seed, the C compiler, the runtime, libc, the front end, DDC), what is not claimed, the known holes by question number, and how each part is tested.
- `--diagnostics json` now emits a `hole` payload on BYN2249 typed-hole diagnostics (`expected`, `uses`, `fails`, `scope` capped at 64 nearest-first, and reserved `fits: []`), and `bayan check --allow-holes` exits 0 when holes are the only errors (LLM-oracle B2 part 2).
- `List<T>.select<U>((T) -> U) -> List<U>` maps elements to a new list (unreserving `select`, inheriting the closure's effects including `suspend`), and `list.map(…)` reports BYN2230 with a machine-applicable fix to `select`.
- Draft revision 0037, module-local extensions (decision 033 P5), for owner review.
- Typed holes (`???`): lexed as a primary expression, reported with BYN2249 and the context's expected type without cascading errors (LLM-oracle B2 part 1).
- Documented the 0.5.8 release recovery, including the CI evidence required before cutting, tagging, and publishing a release.

### Revisions
- 0037 — Module-local extensions (decision 033 P5) (`docs/revisions/0037-module-local-extensions.md`)

### Status changes
- none

## [0.5.7] - 2026-12-18

### Added
- `Test.skip(reason)` (asked by Lawh): ends the running `test` block as skipped, after its `defer` bodies; `bayan test` reports it as skipped with the reason, counts it in the summary (`1 skipped`) and the JSON `skipped`, and the run still exits 0 when nothing failed. Outside a statement directly in a `test` block it is BYN2876. Cases `run/test-skip.test.byn`, `diag/test-skip-outside.test.byn`. `BYN_RUNTIME_VERSION` is 22; error codes unchanged.
- `List` queries that take a function (asked by Lawh): `where(pred)` returns a new list of the matching elements, `first(pred)` and `first()` return `T?`, `any(pred)` a `bool`, `count(pred)` an `i64`, and `sort(by: (a, b) => a.key < b.key)` sorts in place and stable by a "goes before" function. `pred` is a lambda, `it` or a named function (`nodes.first(it.focused)`). `where` and `first` on a list whose elements hold a `List`, `Map`, `StrBuf` or `Owned` are BYN2784; `sort()` on an element without `<` is BYN2003 with a fix to `sort(by:)`. Open choices: Q1393. Runtime: `byn_sort_ctx`, `BYN_RUNTIME_VERSION` 19. Cases `run/list-query`, `run/list-query-capture-borrow`, `diag/list-query-misuse`.
- `p.value` through a C pointer (spec §18, owner decision 2b (a) of 2026-12-13, Lawh break (c)): inside `unsafe because`, `p.value` of a `T*` to a `@cLayout` struct or a C scalar reads the pointee, and `p.value = v` or `p.value.field = v` writes it where C sees it; read-only through `readonly T*` (BYN2106), a `T*?` is narrowed first, BYN8007 outside `unsafe`. No address-of, arithmetic or indexing. Replaces the `memcpy` workaround.
- Callbacks with state (spec §18.1, owner decision 2a (a) of 2026-12-13): `Callbacks.reserve(move handler)` moves an `Owned<dyn I>` into the program's callback registry and returns a `Reserved<K>`; C gets `reserved.key` as its user data, and the function C calls reaches the handler with `Callbacks.call(key, else: value, h => …)`, which panics on a released key, on another thread, and on re-entering a `ref this` call. Key types `ScopedKey<I>`, `UnregisterKey<I>` (`reserved.arm(value, unregister: f)` returns a `Registration<U>` that unregisters when dropped, also from a struct field) and `PermanentKey<I>` (`reserved.permanent()`). `K?` as an `extern` result or `out` parameter takes C NULL as `null` (decision 2a-1 (i)), so an empty Objective-C ivar reads as no state. New errors BYN2894 (a key type outside an `extern` signature or a trampoline's parameter), BYN2895 (a callback naming a key type without one user-data parameter) and BYN2896 (a `Reserved` armed in the wrong form). Open surface choices: Q1389. `NotifyKey`, `OnceKey` and `PostKey<P>` are not built yet.
- `File`, an open file in std (`docs/design/2026-12-17-std-file-handle.md`, asked by Midad): `Io.open(path)` and `Io.create(path)` return a `unique` `File` that closes when its owner ends; `size()`, `read(at:, to:)` (a positional read that fills the buffer unless the file ends and returns the count), `write(bytes)`, `sync()` and `identity()` (`(size, modified, device, file)`), on POSIX and Windows. Cases `run/file-open-read`, `run/file-identity`, `run/file-create-write`, `run/file-drop-closes`, `run/file-read-negative-offset`. `BYN_RUNTIME_VERSION` is 16; error codes unchanged.
- A `File` no name holds now closes in every statement, not only where list temporaries are held: in `while` and `do … while` conditions and `switch` subjects (once they have their value), `defer` bodies and `scope` bodies, and inside a struct, list or tuple a failing call returned (`(try openSource(p)).size`). In a `scope` body a struct or list holding a `File` closes at the end of a nested block or when assigned over, a `switch move` subject with its arm, and a `File` local of the body's own block only after the join (a task borrowing it read a closed file before). New error BYN3225: a `spawn` argument holding a `File` no local holds, for a parameter the task only borrows. Runtime: a write past `INT64_MAX` fails `invalidInput`, a negative read offset is refused, `modified` (also `Fs.modified`) saturates instead of overflowing, `fstat` retries `EINTR`; `BYN_RUNTIME_VERSION` is 17. Cases `run/file-temporaries-close`, `run/file-scope-body-closes`, `diag/spawn-file-temporary`, `diag/generator-file-local`, runtime test `file-bounds.c`.
- `dyn (A -> B)` closures (spec §3.16, design `docs/design/2026-12-10-closures-on-owned-dyn.md`, asked by Lawh): `struct Row { dyn (i64 -> void uses console) clicked }` filled with `move n => { count += n }`, a named function or a lambda that captures nothing, and called as `row.clicked(1)`. A closure is owned and `unique`, boxed from `context.allocator` and released with its owner; a `move` lambda moves the `var` and unique values it captures in (BYN2781 on a later read). New diagnostics BYN2897–BYN2899, BYN2908, BYN2909; `move` before a lambda of a plain function type is now BYN2908 instead of BYN2782. A closure place passes as a plain function argument without allocation, except to a callee that could keep it (Q1396). Debug view `dyn (F) at main.byn:9:18`.
- `bayan test --mutate` (spec 037): covering tests run fastest-first (by baseline time); `--since <ref>` (as `--base`) with `--changed` mutates only changed files; a content-hashed per-mutant result cache under the build cache's `mutate/` reuses unchanged results (`--no-cache` or `BAYAN_RESULT_CACHE=off` bypasses it). `bayan mutate --jobs` starts its workers with `Io.start` instead of `sh`, so Windows runs them too.
- `bayan lsp`, an experimental self-hosted LSP server over stdio (initialize, shutdown, exit, didOpen/didChange/didClose, publishDiagnostics).
- `tools/hosts.byn` and `tools/hosts-step.byn` (spec 035): driver- and host-side test-host runners. `scripts/ci/script-tests.sh` runs the script tests in a bounded worker pool.
- `std.regex` (asked by Midad): `Match.groupSpan(i)` gives a group's byte offsets, and `find(text, from: i)` searches from a byte offset without slicing, so `^` and `\b` still see the whole text.
- `std.regex` flags (asked by Midad): a leading `(?i)`, `(?m)` or `(?im)`, and scoped `(?i:…)`/`(?m:…)`. `(?i)` matches literals and class ranges in either case by Unicode simple case mapping (`(?i)é` matches `É`, `(?i)[α-ω]` matches `Λ`; `(?i)σ` does not match `ς`); `(?m)` lets `^` and `$` match at each `\n`. A flag group after the start (`a(?i)b`) and other flags are refused as `unsupported`.
- Landing queue for worker branches (build process): `scripts/agents/land-queue.sh add|run|status|retry|drop` lands entries in order through `scripts/agents/land-branch.sh` (merge dev, runtime-version renumbering by `resolve-rtver.sh`, golden `--update`, bootstrap regen only at landing, `--no-ff` into dev) and pushes; one runner under a lock, a heartbeat, `status` flags STALLED, a failed entry records its reason and the queue moves on. Replaces the `tmp/land-*.sh` scripts.
- `Fs.entries(path)` (`docs/design/2026-12-17-std-dir-entries.md`, asked by Dalil): a folder's entries in one call as a `List<DirEntry>`, each with `name`, `kind` (`EntryKind`: `file`, `directory`, `symlink`, `other`), `size`, `modified` and `hidden` (a leading `.` on POSIX, `FILE_ATTRIBUTE_HIDDEN` on Windows), sorted by name; links are reported, not followed. Case `run/fs-entries`. `BYN_RUNTIME_VERSION` is 19; error codes unchanged.
- `Fs.entries` and `File` checked on Windows (NTFS): new case `run/fs-entries-windows` (`attrib +h` hidden, a dotfile not hidden, a non-ASCII name). The runtime no longer warns about an unused time helper on either OS (`BYN_RUNTIME_VERSION` 23; error codes unchanged).

### Changed
- `std.regex`: `\w`, `\d` and `\b` are Unicode (UTS #18 simple word characters: letters, marks, decimal digits, connector punctuation of every script), not ASCII, so `\w+` matches Arabic and `\d` Arabic-Indic or Devanagari digits (Q1391). For ASCII only write `[A-Za-z0-9_]` or `[0-9]`; `\s` stays ASCII.
- BYN2022 for a `dyn` closure lent as a plain function now names the workaround: pass it as `dyn F` to a parameter typed `dyn F`, or call through a helper that keeps nothing (Q1396).
- `p.value` on a `T*` now also reaches a Bayān number with an exact C equivalent (`u8` … `i64`, `f32`, `f64`); `bool*` stays BYN2003 (Q1397).

### Fixed
- Review fixes for `bayan lsp` and the 057 prep tools: LSP caps its header (64 KiB), open documents (256, 64 MiB) and analyzes each change in an arena, counts positions in UTF-16 code units (or `utf-8` when the client offers it), reads `Content-Length` in any case and percent-decodes file URIs; the Fil-C gate fails on golden failures; the mutate cache is written atomically and capped at 20000 entries, and a Windows worker's stderr keeps 1 MiB head and tail; `hosts` validates `--jobs`, `--disk-gb`, `--mem` and `--ref`, reads only the last 64 KiB of a fan log; `script-tests.sh` kills its workers on INT/TERM.
- Callbacks with state (spec §18.1, review findings): `Callbacks.call` on a released key or from a foreign thread panics even after the registry closed (it returned the `else:` value); the registry grows past 4096 registrations in chunks that never move (the limit is now the key index, 2^32, or 2^16 on 32-bit targets); the exit of a call checks the key's generation. `BYN_RUNTIME_VERSION` is 25. Cases `run/ffi-callback-unregister-notifies`, `run/ffi-callback-reserve-in-call`, `run/ffi-callback-call-after-close`, runtime test `callbacks-grow.c`. Not done: stdcall trampolines for callbacks (x64 only today).
- `p.value` on a C pointer: a compound assign, or a write whose right side advances `ref p`, evaluates the pointer once (`getPtr().value += 1` called `getPtr()` twice); `p.value.arr[0..2]` is a writable span unless `p` is `readonly T*`.
- The §18.1 callback diagnostics BYN2894, BYN2895 and BYN2896 and the key-in-FFI help texts start with a verb (the help-language law); a `let` whose initializer never returns gets no text companion release after its panic; the L038 position scan no longer slices inside a UTF-8 character; `scripts/test.sh` gives each `bayan` test block 5 minutes (`BAYAN_TEST_TIMEOUT_MS`) so L025 is not killed at 60 s.
- `std.regex`: `(?i)`/`(?m)` directives are refused after any atom (a scoped `(?i:…)` or `(?:)` included) by an explicit leading flag; `(?i)` class ranges now fold Garay, Medefaidrin and the whole Adlam block; `(?i)ß` matches `ẞ` as `(?i)ẞ` matches `ß`; case folding of ASCII runes allocates no strings.
- `Fs.entries` (review fixes, `BYN_RUNTIME_VERSION` 29): POSIX reads each entry with `fstatat` on the open folder instead of `lstat` on a joined path, so a name whose joined path would pass `PATH_MAX` is listed; on Windows the path is made full with `GetFullPathNameW` first, so `Fs.entries("C:")` lists the drive's working folder rather than `C:\`, a folder path reaching `MAX_PATH` gets the `\\?\` (`\\?\UNC\`) prefix (a path that already has one is not prefixed twice), and an AF_UNIX socket or WSL fifo or device reparse point is `.other` rather than a file; a size past the `i64` range saturates instead of wrapping.
- CI and release: the Fil-C gate passes the Fil-C clang through `FILC_CC` instead of `filc.sh --compiler <path>` (`--compiler` takes no value, so the step exited 2).
- `assert` with a call that leaves out a default argument no longer panics the compiler (`slice out of range` in `lowerassert`, reported by Midad): a left-out default is not shown in the assert's diagram. `Utf8.decode(b, invalid: .replace)` inside an `assert` no longer fails with BYN4001: the runtime header declares the builtin `Utf8Invalid` (`BYN_RUNTIME_VERSION` 18).
- Callbacks with state (spec §18.1): the registry is thread-safe, so workers that reserve at once no longer share a slot and a call from a foreign thread panics `callback on a foreign thread` without racing the owner; a `Callbacks.call` body that aliases the handler or captures it in a lambda counts as `ref this` and panics `callback re-entered` on re-entry; when `main` returns the registry closes and a debug build reports each live registration that is not permanent as `callback leak: reserved at F:L` (rule 20), and a `test` block that leaves one fails; `bitcast` converts a key to and from a pointer-sized type; BYN2894 also covers union payloads and written type arguments, where a key type argument made the compiler panic.
- A lambda that moved or read a captured unique value no longer emitted an undeclared `own_(…)` slot in debug and safe C, and a closure's debug view takes its place from a `byn_str` in the table instead of calling `strlen`; the libc inventory check passes on `closure-debug` and `closure-moves-unique` again.
- The release Fil-C gate (`scripts/hardening/filc.sh`) no longer fails on output Fil-C changes without a memory-safety finding: its programs link a native `abort()` (`scripts/hardening/filc-abort.c`, exit 134 without Fil-C's "abort() called" trailer), it also runs `// mode: debug` cases and finds the fiber stub on a `.test.byn` case's stdout, and fiber-stub (unchecked) cases leave the golden counts; Fil-C safety errors are still findings.
- `ship.sh cut` commits the release as three commits (release, expected output, bootstrap), like `next-dev`; the single commit was refused by the pre-commit hook (spec 019 R14) after a passing preflight.
- The `std-010-regex-notice-boards` eval task refuses `(?s)` instead of `(?i)`, which `Regex.parse` accepts since the inline flags landed; the task keeps its `unsupported` case.
- The golden case `run/ffi-callback-workers` runs on Unix only (`// os: unix`), like the other compute-worker cases: Windows has no worker threads beyond worker 0 yet (spec 027 phase 2), so it panicked there before reaching the registry.
- `std.regex` builds again: the ASCII letter test in `addCases` compared a `u32` with rune literals (BYN2208), and the embedded std source (`src/semantics/stdsource.byn`) now carries the regex changes since 36e581f334; the `(?:)(?i)a` refusal offset in its test is 4.
- The `BYN2876` and `BYN2909` explanation examples report only their own code.
- The driver test `mutation-runner: statuses, reach, the first failure, timeouts and the mark` accepts either covering test as the one that kills `inc`: since spec 037 R5 sorts covering tests by baseline time, two tests that take about the same may run in either order (it failed on CI, passed on wp1).
- `scripts/ci/result-cache-nightly.test.sh` checks the `Checkout dev` steps with `sed` and `grep` instead of an `awk` exit status, which failed on ubuntu-latest.
- `scripts/ci/result-cache-nightly.test.sh` runs without `pipefail`: its checks pipe into `grep -q` or an `awk` that stops reading early, and the writer then dies of SIGPIPE, which failed the test at random on CI.
- The parser test `parser t29: main routes its arguments` no longer removes the shared `tmp/parser-t29` directory, which raced with a test running in parallel and failed it on macOS CI.

### Revisions
- none

### Status changes
- C FFI and stored callbacks (`Callbacks`, `p.value`) (Other features): new, partial
- `File` (`Io.open`, `Io.create`) (Other features): new, built
- `Fs.entries`, `DirEntry` (Other features): new, built
- `List` queries (`where`, `first`, `any`, `count`, `sort(by:)`) (Other features): new, partial
- `Test.skip(reason)` (Other features): new, built
- `dyn (A -> B)` closures (Other features): new, built
- `std.regex` (Other features): new, built
- `std.time` (Other features): new, partial

### Known limits

Memory that 0.5.7 does not free yet (measured with LeakSanitizer on Linux; 0.5.8 fixes the first two, the plan is
`docs/plans/2026-12-18-058-leak-free-plan.md`):

- **`let a = Arena()` is never freed** (Q1317). Write `using let a = Arena()`: it is freed at the end of the scope.
  Lawh's probe, 2,000 arenas: 3.7 GB peak memory with `let`, about 5 MB with `using let`. In 0.5.8 an `Arena` is a unique handle,
  freed at scope end and refused when copied.
- **Some call results that are never bound are not freed** when they are a `List`, a `Map`, an `Owned<dyn I>` or an
  interpolated `string`, in these places: a `while` condition, a `for` iterable, a `switch` subject, the call a `catch`
  handles, an argument to a call that `fails` or to a closure or builtin member, a builtin member's receiver, a
  comparison. Bind the result with `let` first (`let xs = make(n)`), and it is freed at the end of its scope. The
  common shape is fixed: `twice(make(1000))`, an owned result passed straight into a call that returns an owned value,
  is freed (Lawh's probe: 1.4 MB over 20,000 calls, 166 MB in 0.5.6).
- **Still open after 0.5.8:** a bound result that borrows a temporary (`let s = bag(n).head()`, Q1399), a temporary
  handed to a `move this` method or a `switch` that binds part of it (Q1401), and the text a call returns or a dropped
  `List<string>` holds (Q1400, Q31; spec 033 `Text`, 0.6).

## [0.5.6] - 2026-12-16

### Added
- A per-program memory ceiling (plan 036, spec §9.9): `memoryLimit: "16G"` in an app's `package.byn` bakes the ceiling into the executable (BYN3105 for a malformed size, BYN3106 in a library), and `Memory.setLimit(bytes)` and `Memory.limit()` set and read it from code (`env` effect). Order: `Memory.setLimit`, then `BAYAN_MAX_MEMORY`, then `memoryLimit`, then 4 GiB. The compiler sets `memoryLimit: "16G"`.

### Changed
- `bayan test`, mutation runs and the golden runner give each test process `BAYAN_MAX_MEMORY=2G` unless its package sets `memoryLimit`; an inherited `BAYAN_MAX_MEMORY` is no longer passed to test processes or to the C compiler (`bayan run` still passes it).
- **Breaking:** `X is { } k` is an error, BYN1093 (revision 0036, #123): bind an optional with `if let`, `while let` or `?? return`. The file still parses and is checked, so `bayan fix` rewrites it with BYN1080's fixes; outside `bayan fix` BYN1080 is no longer reported. The `optionals.bind` lint setting is accepted and ignored until 0.5.7.

### Fixed
- Memory leaks in generated programs: lists and maps built or taken from a temporary are released on every exit path (`return`, `break`, failed `switch move` guards, `for` over a temporary), `Owned<dyn I>` values in lists, maps and optionals are released, an error payload is dropped (Q311), the cancel source handed to a `spawn` is dropped unless it is borrowed, and the CLI frees its argument list, fuzz input and regex match slots. Eight list and map `run/` cases now leak 0 bytes (`list-drop-composite` was 84,720 B); the LSan ratchet fell from 623 to about 170 keys.
- More leaks: a channel's or sender's child arena is released when it moves, `Map.clear()` drops the values it removes, and a temporary `CancelSource` is dropped; two error paths in the runtime and nine runtime C test drivers no longer leak.
- Release gates (decision 031): the leak gate skips the two 152 MB stress rows and takes its rows from a CI artifact (decision 029 (e) and (b)); the Fil-C gate lists the six fiber cases on an `excluded (no Fil-C fiber backend)` line instead of exiting 3.
- `send` and `trySend` of a unique-handle place (a variable, field, index, map entry or `this`) without `move` is an error, BYN2308, because the sender kept a handle that the receiver also owned. A temporary such as `s.share()` needs no `move`.
- A `File`, or a value holding one, that nothing names now closes at the end of the statement when an expression statement discards it or an `is` whose pattern binds nothing tests it (`(try openOptionalFile(p)) is not null` left the file open). The runtime refuses `File` offsets past a 32-bit `off_t` instead of truncating them, clamps a Windows file size to `INT64_MAX`, and takes a FILETIME's epoch difference in unsigned arithmetic (`BYN_RUNTIME_VERSION` 24).

### Tooling
- `scripts/dev.sh` rebuilds `src/` reusing stage 0 (about 3.9x faster); `scripts/release/ship.sh` runs the release steps; `docs/bayan-architecture.md` and `docs/bayan-build-process.md` describe the compiler and the build, test and release process.
- CI: `actions/cache@v5`, `.zig-version` in the cache keys; `dist.sh` and `memory-gate.sh` check for zig and a C compiler first.

### Known limits
- Leaks remain in `Arena` reassignment (an `Arena` is not a unique handle yet, Q1317; decision 030), `Owned<T>` and `Result` payloads, `Arc`, `Mutex` and channel contents, a few `Map` values and `AsyncMutex` contents that hold a `CancelSource`, and about 99% of the leaked bytes are strings (spec 033, an owned `Text` type, leads 0.5.7). They are listed in `work/todo.md`.

### Revisions
- 0036 — `X is { } k` is an error (#123 step 3) (`docs/revisions/0036-empty-pattern-bind-error.md`)

### Status changes
- none

## [0.5.5] - 2026-12-14

### Added
- `comptime if` over the build target (spec 031, §12.4): `comptime if Target.os is .macos { … } else if Target.os is .linux or .windows { … } else { … }` as a statement or a file-level item (functions, types, `extern c` blocks with `@link`). Every branch is checked on every build; only the taken branch reaches the C (no code, literal, prototype or `@link` line of another), and a test in a branch not taken counts as skipped for other targets. New diagnostics: BYN1092 (placement), BYN2900 (condition, fix `==` → `is`), BYN2902 (used or `public` where a branch does not cover the target), BYN2903 (per-target declarations that differ), BYN2904 (branch never taken, warning), BYN2905 (`@link` `os:` that never applies), BYN2906 (no build target), BYN2907 (redundant `os:`, warning, removed by `bayan fix` and `bayan format`).
- A process memory ceiling (plan 033, spec §9.9): every program, the compiler included, panics with `memory limit exceeded: this process holds … GB, the limit is …` when its footprint passes `BAYAN_MAX_MEMORY` (default 4G; `K`/`M`/`G` suffixes; `0` for no limit). Raise it for big builds with `BAYAN_MAX_MEMORY=16G`. Run cases can set env through a `.env` file.
- Built-in enums `Os` (`linux`, `macos`, `windows`, `wasi`) and `Arch` (`x64`, `arm64`, `wasm32`), with `Os.values`, `switch` exhaustiveness and case-name text.
- `scripts/hardening/sanitize.sh --lsan` and the release job `leak-check`: LeakSanitizer over the golden `run/` cases and the runtime tests, with the bytes each leaks held to a per-program ratchet (`scripts/hardening/lsan-ratchet.tsv`) that can only go down (plan 035).
- BYN3224 (warning): a `string` local or field rebuilt from its own text inside a `for` or `while` loop (`s = $"{s}…"`) copies all of it on every pass; append to a `StrBuf` instead.

### Fixed
- A generator body now releases the `List` or `Map` a call returns when only a by-value read uses it (`yield sum(fill(i))`, `let s = sum(fill(i))`): `let`/`var`, expression, assignment and `yield` statements hold it in a temporary released before the step suspends (Q1380 leftovers; `run/list-drop-scope-body` leaked 3,200 bytes under LSan, now 0).
- Interpolations no longer leak their growth blocks (the temporary writer grows in place), and a plain `var string` local rebuilt from interpolations or literals frees its old block on reassignment (Q31, plan 034). String fields stay leaking until 0.6.
- A generic function with `scope(cancel:/limit:/timeout:/until:)` or `shield(timeout:)` whose operand reads its own locals, instantiated twice, no longer panics the C emitter (`key not found in map`, `emitter/cprint/expr.byn:255`): each instance lowers its own option operands.

### Changed
- `bayan format`, `bayan fix` and a single-file `check` stop their climb for a `package.byn` at the repository root (the first directory with a `.git` entry), as a script's climb already did: a `package.byn` above a repository is no longer found from inside it (spec §19.2).
- **Breaking** (spec 031): `Target.os` is an `Os` and `Target.arch` an `Arch`, no longer `string`. A use as a string is BYN2901 with a fix (`Target.os == "macos"` → `Target.os is .macos`, a string position → `$"{Target.os}"`); `bayan fix` migrates. Without `--target`, a C compiler with no Bayān OS or architecture fails the C compile of a program that reads them (Q1371). Runtime version 14.
- Float text comes from the runtime's own engine (float F3, `docs/float.md`): `string(x)`, `$"{x}"`, `{x, digits: n}`, `f64.tryParse`/`f32.tryParse` and the compiler's float literals no longer call `snprintf`, `strtod` or a locale. Runtime version 15.
- `string(x)` is the shortest text at every f64 power of two: `2^-24` prints `5.960464477539063e-8`, not `5.9604644775390625e-8` (F1-1).
- `string(x)` on an f32 compares against f32 neighbours: `7.038531e-26` and `1.5474251e26` print with 8 digits, not 9 (F1-2).
- An f32 literal rounds once, from its text, as `f32.tryParse` does: `16777217.000000001f` is `16777218`, not `16777216` (F1-3).
- `{x, digits: n}` rounds ties to even (revision 0030): `{0.5, digits: 0}` is `0`, `{2.5, digits: 0}` is `2`, `{0.125, digits: 2}` is `0.12`.
- `{x, digits: n}` rounds the exact binary value once: `{0.15, digits: 1}` is `0.1` and `{2.55, digits: 1}` is `2.5`, not `0.2` and `2.6` (F1-4).
- `{x, digits: n}` keeps the sign of a negative value that rounds to zero and of `-0.0`: `{-0.0, digits: 2}` is `-0.00`, `{-0.5, digits: 0}` is `-0`.
- `{x, digits: n}` always prints fixed notation: `{1e20, digits: 2}` is `100000000000000000000.00`, not `1e20`.
- `{x, digits: n}` on an f32 prints the f32's own value: `{f32(1e20), digits: 2}` is `100000002004087734272.00`, not `1.0000000200408773e20` (F1-5).

### Revisions
- none

### Status changes
- none

## [0.5.4] - 2026-12-12

### Changed
- Local and loop bindings put the type first (L22): `let T x`, `var T x`, `const T x` and `for T x in e` are the forms; `let x: T` and `for x: T in e` are input forms (BYN1043) and `bayan format` rewrites them. A typed local with no keyword is an input form too; its fix writes `var` when the block assigns it later, `let` otherwise. `bayan format --input-forms` applies only the BYN1043 fixes.

### Revisions
- 0035 — Type-first local and loop bindings (L22) (`docs/revisions/0035-l22-type-first-locals.md`)

### Status changes
- none

## [0.5.3] - 2026-12-12

Programs can use every core: `scope(workers: .compute)` runs children on compute workers, and `Mutex`, `AsyncMutex`, `Arc` and `Atomic` share state between them (spec 027 phase 2). `dec` is a 128-bit decimal type. `List<T>.appendAll` and `reserve` grow a list in one step, and `List` and `Map` storage is freed at the end of its block. The runtime gains a float text engine, not yet used by `string(x)`. `@link(..., os:)`, listed here, was already in the 0.5.2 compiler but missing from its notes.

### Known limits
- Spec 027 phase 2 is partial: module storage shared between workers, `@threadLocal`, the watchdog and the deadlock detector are not built (`docs/specs/027-concurrency/027-tasks.md` T251–T258, T263–T265 open); sockets belong to a separate spec.
- Only `List` and `Map` storage is released at scope end: `StrBuf` (Q1380), optionals, unions, tuples and temporaries are not yet.
- The float text engine is not wired in: `string(x)`, `{x, digits: n}` and `tryParse` move to it in F3 (`docs/float.md`).
- `dec` has open choices Q1375–Q1378 (`docs/bayan-questions.md`).
- Fibers still have no Fil-C backend: `scripts/hardening/filc.sh` lists fiber cases as unchecked.
- C callbacks that carry state (the spec §18.1 registry) are not built; stateless callbacks only, as in 0.5.2.

### Added
- `provide io: Io.Evented(workers:, compute:, blocking:)` starts its own worker set when the block starts and stops and joins it when the block ends (spec 027 R15, P1, P9): each size is evaluated once, `.perCore` is the machine's core count, a size not given is the manifest's, and a size below 1 known only at run time traps with BYN6011's message ("`workers` must be at least 1"); the phase 1 trap for `workers:` other than 1 is gone.
- `scope(workers: .compute)` runs its children on the compute pool (spec 027 R17, P6): `move` arguments are relocated into the child's own arena at the spawn, and the result and a failure's payload are relocated into the parent's allocator at `join()` or where the scope's failure is read, on the parent's thread. A built program's `main` starts its workers with the `workers:` sizes of `package.byn` (`.perCore`, `.perCore`, 64 by default) and joins them when `main` returns; `bayan run` uses one I/O worker. `Fiber.checkCanceled()` sees a cancel sent from another worker. `Uptime` and `Symbol` are sendable.
- Runtime (spec 027 R17, P6): `byn_scope_spawn_compute` and `byn_scope_spawn_compute_task` place a `.compute` child on the least-loaded compute worker, where it runs with `context.allocator` on its own arena; its end reaches the parent's worker as a message, and the arena is kept for the parent to relocate the result or the failure's payload. Under `Io.Blocking` and `Io.Simulated` the child runs inline.
- Concurrency phase 2 (spec 027 R16, R17): `scope(workers: .compute)` is accepted (another value is BYN2202). Each `spawn` in it is checked: a `move` argument or receiver, the result type and each error set must be sendable (`NotSendable`, BYN6017), a read-only argument or receiver shareable (`NotShareable`, BYN6018), and a `ref` or `out` argument or `ref this` is `ComputeRefArgument` (BYN6024).
- `List<T>.appendAll(items)` appends a `ReadOnlySpan<T>` (or a list) with one growth and one bulk copy, a span of the list itself included; `List<T>.reserve(n)` makes room for `n` more elements, a negative `n` panics. Elements that own memory are BYN2784 for `appendAll`, as for `copy()`.
- Locks (spec 027 phase 2, T242–T244): a `MutexGuard<T>` borrows its `Mutex<T>`, so storing it past the mutex is BYN3002, returning it BYN3003, and a view of `g.value` used after `g.unlock()` BYN3006. A `Mutex` guard alive at a suspend point (a call that uses `suspend`, directly or through a function value, `join()`, a `spawn` under `scope(limit:)`, the end of a `scope`, a `defer` body or `Child` drop that suspends) is BYN6020 `GuardAcrossSuspend` (law L064).
- Locks run (spec 027 phase 2, T245, T246): `Mutex(move value)`, `lock()`, `g.value` and `g.unlock()` on the OS lock; a second `lock()` by the holding thread panics, naming the mutex's declaration and the first lock, instead of hanging. `AsyncMutex<T>` parks waiters in FIFO order, unwinds a waiter on cancel, may be held across a suspend point, and hands off to the next waiter on its own worker. The content of a `Mutex` or `AsyncMutex` lives in the general heap: values stored into it (constructor, assignment, `append`, a range replace, a map key) are relocated there first (plan P13), so a store from a fiber that has ended reads back intact.
- `Mutex<T>`, `AsyncMutex<T>` and `Arc<T>` contents must be sendable (BYN6017), and an `Arc<T>`'s shareable (BYN6018 `NotShareable`) (spec 027 T274).
- `Arc<T>` (spec 027 T275, T291): `Arc(move value)`, `share()` and read-only `a.value`; the last handle's drop, on whichever thread, frees the block, and drops a lock, `Arc`, `Sender` or `CancelSource` held in it.
- `Atomic<T>` for `bool` and the integer types (spec 027 T276): `load()`, `store(_)`, `add(_)` (returns the old value), `exchange(_)` and `compareExchange(expect:, to:)`, all sequentially consistent, on the cell in place (a local, a field, an `Arc`'s content); a borrowed `Atomic` parameter reaches the caller's cell.
- Locks review (spec 027 phase 2, Q1381): BYN6020 also covers a guard a loop body leaves alive into its next iteration (or past a `break`) and the guards of generic functions; a place in a lock's content that holds heap data passed as `ref`/`out`, used as a `ref this` receiver or lent as a mutable span is BYN6025 `SharedPlaceLent`; `add`, `store`, `exchange` or `compareExchange` on an `Atomic` in a loop or pattern variable's copy is BYN2780; a function taking an `Atomic`-holding parameter can be used as a function value.
- Runtime: a float text engine by unrounded scaling (a port of Go's `internal/strconv`; `docs/float.md` F2): shortest round-trip printing, `{x, digits: n}` from the exact value and correctly rounded parsing, with no libc, no allocation and one 696-entry power-of-ten table (`tools/float/gen-pow10.sh`, checked by `tools/float/verify-pow10.sh`). Not used yet: `string(x)`, `{x, digits: n}` and `tryParse` move to it in F3. Its checks: `sh tests/float/engine.sh`, `ENGINE=preview sh tests/float/run.sh`.
- `dec` (spec §3.1, §6.2, revision 0024): a 128-bit decimal in .NET `System.Decimal`'s layout (96-bit coefficient, sign, scale `0..=28`). Literals keep their written scale (`1.50dec` prints `1.50` and equals `1.5dec`); `+ - * / %` and unary `-` round once to nearest, ties to even, and trap on overflow and division by zero in every build mode; `dec(n)` from integers, `I(d)` truncating with a range trap, `f64(d)`/`f32(d)`, `I.tryFrom(d)`; `d.rounded(digits: n)` (ties away from zero), `d.floor()`, `d.ceiling()`; `dec.tryParse(text)`, `dec.fromF64(x, digits: n)`, `dec.tryFromF64(x, digits: n)`; `string(d)` and `{d}`. `dec(0.1)` is BYN2206 with the fix `0.1dec`, `dec(x)` on a run-time float BYN2206 with the fix `dec.fromF64(x, digits: n)`; a literal past 28 fractional digits or `2^96 - 1` is BYN2203; `dec` is not a `Map` key (BYN2760, BYN2831). `decimal` stays BYN2022, now with the help to write `dec`. Open choices: Q1375–Q1378.
- Property tests (spec §20, Q1373): `property "name" (T a, …) { … }` runs 100 generated cases, the same every run, over integer, `bool` and `type distinct` integer parameters whose `requires` rules are ranges of `it`; a failing case is shrunk, and the block reports the first failing case and the smallest, then fails with the smallest case's output. A parameter with no generator is BYN2873; `@cases` or `@pairwise` on a property is BYN2874.
- Fuzz tests (spec §20, Q1374): `fuzz "name" (string s) { … }` runs 500 generated UTF-8 inputs, the same every run, each saved in the block's `Test.tempDir()` directory before it runs in a child of the test program; a failing input is minimized, both are kept and printed, and the block fails with the smallest input's output. Another parameter list is BYN2875; BYN2874 covers `@cases` and `@pairwise` on a fuzz test too.
- Enum bodies (spec §3.13, Q1370): after the members, an enum may declare `static` functions and `const` constants, with `public` or `private`, called as `E.named("a")` and read as `E.limit`. An instance function, property, field or constructor there is BYN1091; a static or constant named after a member or `count`, `values`, `fromOrdinal` or `parse` is BYN2006. bayan-lsp indexes `enum` declarations, so completion on `E.` offers them.
- `IoError.alreadyExists` (case 14, spec 015 T15, Q1140): `Fs.rename` onto a non-empty directory fails with it (EEXIST/ENOTEMPTY; on Windows also onto any existing directory), where it failed `.other`. `IoError` is extensible, so a `catch switch` over it already has a fallback arm; not breaking (spec 026 R13). Later built-in codes shift by one (`Utf8Error` 15, `ParseError` 16–17, `DeadlineError` 18, `ChannelError` 19, user variants from 20); `BYN_RUNTIME_VERSION` is 13 (dev had taken 12 for `dec` and the property and fuzz tests). Case `run/fs-rename-exists`.
- `tools/wave-brief.byn` holds the Q1140 lock around `q-ranges.tsv` again, as the Python's flock did: a `<q-ranges.tsv>.lock` directory holding `pid`, taken by renaming a temp directory onto it, released by renaming it away, taken over after 10 minutes. Briefs written at once no longer share a range or drop a row; a run that waits says so on stderr.

### Fixed
- Memory (Q1380 leftovers, plan 032): the `List` and `Map` storage plan 031 left allocated is freed too: an optional, union, tuple or fixed array holding one (directly or through a struct) releases it like a struct does; a call result read only through a member, field, index or a plain parameter (`f().length`, `sum(f())`) or discarded is released at the end of its statement; `m[k] = v` and `a[i] = v` free the value they replace; and a local of a `scope` body is released once the scope has joined its children. 500 rounds of 800 KB lists peaked at 394 MB to 1.18 GB per kind, now under 7 MB. Assigning over an optional, union, tuple or array that holds one while a borrow of it is alive is BYN3004, as for a list, and so is assigning over the subject of a pattern binding that still uses its storage (`if let cur = o { o = null; print(cur.length) }`; before, it read freed memory, also for a struct's list field). `StrBuf` is still never released (Q1380).
- Memory (Q1229, plan 031): `List` and `Map` storage is freed. A local, owning `switch move` binding or `move` parameter that holds a `List`, a `Map` or a struct with one releases it through its own allocator when its block ends (every exit), `move x`, `return x` and a local in a `fail` payload hand it over, and assigning over such a place (a local, field, `ref` parameter or list element) frees the old value; under an arena nothing changes. An 800 KB `List<i64>` filled 2000 times peaked at 1.57 GB as a local, moved into a field or assigned over, now 13 MB. Two checker rules follow: assigning over such a place while a borrow of it is alive is BYN3004, and an existing unique value in an error payload needs `move` (BYN2780), except a local named in `fail`, which moves. Not yet released: `StrBuf` (Q1380), optionals, unions, tuples and temporaries.
- Runtime: `print` output still buffered when C code calls `exit()` (AppKit's terminate, an `extern c` `exit`) is flushed by an `atexit` handler instead of being lost; the handler skips the flush if another thread holds the output lock.
- C FFI (spec §18, Q1369): `@exportC("sym")` takes the pointer types an `extern c` signature may take (`T*`, `T*?`, `cstr`, `cstr?`, `c_void*`) and is exempt from the particle rule (BYN5004, BYN5006); its C symbol is a real C name, reached through a wrapper that traps on a C NULL into a plain `T*` or `cstr` (BYN2884 for a symbol that is not an identifier). `~` applies to unsigned C integers (`c_ulong`, `c_uint`, `c_size`, …), so `~c_ulong(0)` is all its bits set; a `c_ulong` literal beyond 32 bits names `~c_ulong(0)` in its help (BYN2203).

### Changed
- Spec §20 and §21.2 (spec 029 T14): parallel test blocks and their source-order report, `Test.tempDir()` and the `bayan test --jobs N` defaults are documented; the assert diff and `@serial` already were.
- FFI (spec §18, Q1365, Q1366): a `@cLayout` struct takes `T*` and `T*?` fields of any C pointee (a NULL read into a plain `T*` traps; BYN2881 for a pointee C cannot take), and `span.pointer` of an empty span is a non-null address aligned for the element, so `write(fd, s.pointer, 0)` and `memcpy` with length 0 take it (every supported libc accepts a non-null pointer there). A pointer nested in a field's type (`List<c_void*>`) stays BYN1067.

### Revisions
- 0034 — Concurrency phase 2: workers, sending and sharing, locks and shared state (`docs/revisions/0034-concurrency-phase-2.md`)

### Status changes
- `dec` (Features): spec-only → built
- `fuzz` (Keywords not built): spec-only → partial
- `property` (Keywords not built): spec-only → partial
- Doctests (spec §20): `bayan test` compiles and runs the fenced code blocks of `///` doc comments, each as a test named `doc <declaration> #<n>` at the fence's line. `assert` lines report as in a `test` block, a `// prints: …` line checks what the doctest printed since the previous check, and a fence tagged other than bare or `bayan` (` ```text `) is skipped (Q1368).

## [0.5.2] - 2026-12-11

Packages can use other packages from a path on disk (`Dep { name, path, rev }`), and Bayan code can call C (`extern c`, spec 023). Function values that capture nothing can be stored in fields and collections, and a failed `==` assert prints a diff. One breaking change: a float-to-integer conversion traps instead of saturating.

### Known limits
- Stored function values cannot capture state: a capturing lambda stored in a field, list or map is BYN3223, and `dyn (A -> B)` closures are a design only (`docs/design/2026-12-10-closures-on-owned-dyn.md`).
- C calls back into Bayan through stateless functions only: the callback registry, key types and `Io.Hosted` of spec §18.1 (rules 2, 3, 5–17, 19–24) are not built, so a C API that needs per-callback state takes a stateless function and finds its state some other way. `@exportC` is checked but nothing is exported.
- Path dependencies only: no registry and no lockfile; `rev` is the pin (spec §19.2).
- Spec 027 phase 2 is not built (`Mutex`, `scope(workers:)`, sockets): every program runs on one worker thread.
- Fibers still have no Fil-C backend: `scripts/hardening/filc.sh` lists fiber cases as unchecked.
- Interrupt forwarding in `bayan test --jobs` was run on Linux only; the macOS and Windows runs are owed (spec 029 T5, T6). The assert diff covers strings and structs; spec 029 T16 (printing every type, maps in key order) is open.

### Added
- Path dependencies (spec §19.2, `path` sources only): `deps: [Dep { name: "local/lawh", path: "../lawh", rev: "v0.4.0" }]` in `package.byn`, imported under the name's last part (`import lawh.kit.ui`). An optional `rev` (a tag or a full commit sha) is checked against the dependency's git checkout on every build. `--dep <name>=<path>`, the `BAYAN_DEPS` variable and a git-ignored `package.local.byn` point a dependency at another directory; `--dep-unpinned <name>` and `BAYAN_DEPS_UNPINNED` skip the `rev` check while working on both packages. `bayan dist` requires a `rev` on every dependency and records each one's commit in `BUILDINFO.json`. `bayan deps` lists every dependency, transitive ones included, as `name path rev` lines for setup scripts.
- C FFI (spec §18, spec 023 #17): `extern c { … }` blocks declare C functions and constants with the C types (`c_int`, `c_long`, `c_size`, `c_double`, …), `cstr`, `T*` and the nullable `T*?`; calls go inside `unsafe because "…"`. `@link("m")` and `@link(framework: "AppKit")` link a library, `@cName` names the C symbol, `@cLayout` structs keep C field order, and `bitcast<T>(x)` reinterprets same-size values. A Bayan type that cannot cross the boundary is BYN2881; the FFI codes are BYN2880–BYN2889.
- Stateless C callbacks (spec §18.1 rules 1, 4 and 18): an `extern c` parameter may have a function type with C-type parameters and no `fails` or `suspend`, and the argument is a named function or a lambda that captures nothing, passed as a plain C function pointer. A function type that cannot be a C callback is BYN2888, a capturing lambda BYN2889, and a callback whose effects exceed the parameter's `uses` BYN6005.
- A failed `assert a == b` on strings or structs prints a line diff of the two sides, with a caret under the first difference on a long single line (spec 029 T15, T17, T18).
- `bayan test --jobs`, the golden runner and `bayan mutate` workers forward SIGINT, SIGTERM and SIGHUP to their worker processes (spec 029 T5, T6, T9).
- `bayan mcp [--root <dir>] [--allow-write]` (experimental) runs the MCP server `bayan-mcp` (`$BAYAN_MCP`, else `bayan-mcp` on `PATH`) over stdio; exit 2 when it is not found. `bayan help mcp` describes it.
- Testing (spec §20): `@cases(name)` takes a `const` list of single values from the test's file; `@pairwise` runs an all-pairs set over a test's `bool` and enum parameters (BYN2851, BYN2852); `@nightly` test blocks run only with the new `bayan test --nightly` and are reported as skipped otherwise.
- Stored callbacks (callbacks tasks 1–3): a non-capturing function value can be stored in a struct field, a list or array element or a map value. A capturing lambda stored in one is BYN3223. Function types and lambda parameters take `ref` and `out`, and a lambda repeats the type's modifier (BYN2853).
- `Owned<dyn I>`: an owned box of any conformer, converted from `Owned<S>` and called through a vtable that carries `drop` and the size. Every `Owned<T>` records its allocator, and an `Owned<dyn I>` local is released with it when its block ends.
- `Sender.trySend(value)`: queues the value if the channel has room and returns `none`; otherwise it returns the value. It never suspends.

### Fixed
- C FFI (spec §18, Q1341): `T*?` and `cstr?` in an `extern c` signature take C NULL as `null`; a NULL arriving in a plain `T*` or `cstr` traps in every build mode; two pointers of one type compare with `==`/`!=`. A bare `@exportC`/`@cName` is BYN2301 (missing symbol), not BYN1016.
- C FFI (spec §18, review batch 2): `@cName` must be a C identifier (BYN2884) and appear once per function (BYN2885); `bitcast` through `c_long`/`c_ulong` is BYN2886 and their constants keep to 32 bits (Q1340); an extern constant is declared without `const` in C; a run-time conversion into a C integer type (`c_int(n)`) no longer fails to link. The FFI codes are BYN2880–BYN2886.
- Path dependencies (Lawh smoke test): a dependency's files are checked against the grammar words of its own `package.byn`, not the consumer's, so a consumer no longer gets BYN5014 for words the dependency declares (the consumer's own words are not widened); `package.byn` and `package.local.byn` are never compiled as module sources, so `bayan run demo/window/main.byn` beside its own `package.byn` builds instead of failing BYN1012 at `package.byn:1:1`.
- `tools/fuzz/region-gen-check.sh` (fibers family) no longer fills the disk: each case's build leaves the cache after the case, a passing case's run outputs are removed, a kept finding's outputs are cut to 1 MiB, and `No space left on device` (or under 64 MiB free) stops the run with exit 2 instead of being counted as build failures and output differences.
- `bayan mutate`: an empty `BAYAN_MUTATE_JOBS` counts as unset (one job), not as a bad job count; the `--jobs` workers' directory has an unguessable `bayan-mutate-jobs-*` name, so a crashed run's leftovers are swept, and each worker touches it before every mutant; `bayan test --mutate` makes its work directory again before each unmutated test run, so a directory another process swept no longer leaves every mutant not reached.
- `tools/mutate-plan.byn`: each alternative of a `{a,b}` task-file pattern takes its own path or file-name rule (`{a.byn,src/x/b.byn}` matched `a.byn` against the whole path), and a tasks file that cannot be read for another reason than a missing file names the real error instead of `[Errno 2] No such file or directory`.
- `tools/fuzz/region-meta.byn`: a chanwrap divergence whose form refuses its `Channel<Task<i32>>` open (BYN3217) is reduced again; BYN3217 had been missing from the codes the reducer accepts.
- `std.path` `Glob.matches` (and `fs.glob`): nested `{…}` groups no longer copy the pattern once per level (4,000 nested groups: under 16 MB where they took about 320 MB), a run of unclosed `{` is scanned once instead of once per `{`, and `fs.glob` sorts its result in O(n log n). The `fs.glob` doc comment now says which directories and entries it skips without reporting them.
- Lexer, parser and language server review LOWs (fix/lows-parser-lsp): diagnostic prose keeps backticked code on one line when it wraps (Q505); `extensible error union` is BYN1044 with a fix, as `extensible union error` was; a bare `#:io` reads "`#:io` is not an `Io` choice" (BYN1083). bayan-lsp offers `extensible` in completion and indexes `union error extensible type { … }` as `type`. It no longer reloads a buffer dropped as too large when a watcher event spells its URI differently or a folder walk reaches it. It indexes `bin`, `dist` and `tmp` below the top level, as `format` and `audit` do, and names modules from the package root's `src`. A full-sync change keeps no copy in the message arena, and a read error on stdin exits 1.
- Test result cache tools (`tools/selfhost/`): `lookup` keeps an entry it cannot read and deletes only a corrupt one; the store refuses a symlinked `v1/tmp` and a path behind a prefix it cannot resolve; `shadow` reports an entry it could not remove; the R13 guard reads `.yaml` workflows and wants the off export before a gate script's first command; the verifier judges a `..` after a link anywhere in the checkout by where it lands, keys files made through a scratch link as their reads are keyed, swaps made-ness on a `RENAME_EXCHANGE` and excuses UNC-shaped probes; `result-record` refuses a symlinked `tmp/result-record` and gives the untraced rerun only what the traced run left of the part's 3 h bound.
- `scripts/release/peak-rss.sh` reads the peak from `/usr/bin/time` (GNU `-f %M`, BSD `-l`) when it exists, so a process that exits before the first 10 ms sample no longer reports a peak of 0 KB (the `bound: a child streaming 100 MB through read(to:)` failure of CI run 48421472770); ci.yml installs GNU time on Linux runners that lack it.
- A function named like an imported module (`string text(Session s)` beside a reachable `kit.ui.text`) used with a member access (`text.width`) is BYN3222, where the compiler panicked with `cannot lower BoundErrorExpr` (Midad); a member access on a function is BYN2003.
- A program with any `spawn` runs `main` on a fiber the size of the thread stack (`RLIMIT_STACK`, else 8 MiB), not the 1 MiB of a spawned fiber, so deep recursion in `main` no longer hits the guard page (SIGBUS).

### Changed
- `cstr` is now a built-in type name (spec §18, the C string type of `c"…"` literals). A type declared as `cstr` already failed BYN2008 (type names are PascalCase); its help now says the name is reserved for the built-in type.
- Breaking (revision 0028 item 6, revision 0024): `I(x)` from `f32` or `f64` to an integer type truncates toward zero and traps in every build mode on `nan`, `±inf` or a value out of `I`'s range, like every other narrowing; it used to saturate. `I.saturatingFrom(x)` is the new saturating form (`nan` becomes `0`), and `I.tryFrom(x)` on a float is now `null` on a nonzero fraction too (`u8.tryFrom(255.5)` was `255`). Migrate: write `I.saturatingFrom(x)` where the old clamping was meant.
- Driver and runtime: `-h`/`--help` as an option's value (`bayan build -o -h`, `bayan test --only -h`) is that value, not a help request, and `bayan help --help` prints the general help; the build cache reads a `program.sha256` with a UTF-16 or UTF-32 byte order mark and treats a path under an unsearchable directory as missing; `Io.remove` on a read-only file system is no error for a missing path; a dropped child that outlives its kill-wait is reported as not reaped (Io.Blocking) or reaped only on a later event-loop poll, no longer "reaped later".
- A `BAYAN_CC` whose first word is a relative path with a directory part (`./cc`, `scripts/cc-wrap.sh`) is refused by `build`, `run`, `test` and `doctor` with exit 4: it broke builds started from another directory and its changes did not invalidate the program cache. Give an absolute path or a command name found on PATH; the C# compiler accepted it. A compiler found through a relative `PATH` entry (`.`, `bin`) is now an absolute path.

### Revisions
- 0030 — `digits:` on floats (`docs/revisions/0030-float-digits.md`); draft, not applied
- 0031 — `case:` on floats (`docs/revisions/0031-float-case.md`); draft, not applied
- 0032 — A notation option for floats (`docs/revisions/0032-float-notation.md`); draft, not applied
- 0033 — Float parse guarantees (`docs/revisions/0033-float-parse-guarantees.md`); draft, not applied

### Status changes
- none

## [0.5.1] - 2026-12-10

The first published release of the 0.5.0 work: v0.5.0 was tagged, its release run failed, and no release was published from it. Everything listed under 0.5.0 ships in 0.5.1.

### Fixed
- `bayan test` over golden cases: each `--golden-prebuild` process now frees every case's build when the case ends, as the golden workers do. Without it a prebuild process held every build of its batch, about 4.6 GB each, and four at once used up the 16 GB release runner (release run 48334011764). Measured on shard 1/12: 78.5 MB per prebuild process; the memory-gate test now bounds it at 116 MB.
- `scripts/ci/uptime-guard-check.sh` (law L058) follows the clock split of spec 027 R12b: `byn_uptime_os` reads the platform clock under each of the three guards, and the one `byn_uptime_now` reads it, or the scheduler's virtual clock under `Io.Simulated`. L058's statement says the same.
- `runtime/tests/child-abort.c` restores SIGPIPE's default action in the child of its SIGPIPE case, so the case passes under a runner that ignores SIGPIPE.
- `scripts/ci/install-zig.sh` unpacks the Windows zig archive with Windows' own `tar.exe` when `unzip` is missing.
- L043 (C# reexport parity): divergence rows for the 027 help-text changes, the `io` effect in BYN6007, the `if let` help and the error-table growth of 027 T32.

### Revisions
- none

### Status changes
- none

## [0.5.0] - 2026-12-09

### Added
- Concurrency, spec 027 phase 1: `scope { … }` and `scope(timeout:)` with `spawn`, fibers on one worker (`Fiber.yieldNow()`, `Fiber.sleep(for:)`, `Fiber.checkCanceled()`, `Fiber.isCanceled`), cancellation with `shield` and `defer canceling`, channels, the `suspend` effect, streamed child processes (`Io.start`, split stdout/stderr readers, a combined chunk read) and suspending stdin reads, with `Untrusted` results. Every entry point runs on the event loop with one worker; a script can choose `#:io evented` or `#:io blocking`. New diagnostics BYN3220, BYN3221, BYN6009–6013 and BYN6015, each with an explain page.
- Windows streamed child processes (spec 027 T123): child pipes run on the completion port, so a read, a write and a wait suspend only the fiber that made them.
- Language server under concurrency (spec 027): a ping is answered while a fiber waits on a child process, three fibers stream at once, and cancelling a scope kills its child. Covered by tests and an `ide-ping` benchmark on Linux, macOS and Windows.
- A write to a child's stdin after the child closed it fails `closed` and the process gets no SIGPIPE; a child that writes to a closed pipe still dies of SIGPIPE although the parent ignores it. On a fatal signal in the parent, each live child is sent the same signal (the child's process group is not signaled).
- Generators (spec 030, revision 0029): a function declared `Seq<T>` whose body holds `yield e` returns a value a `for` loop steps; the compiler turns it into a state-machine struct, with no allocation and no stack switch. v1 generators are free or `static` non-generic functions with by-value parameters, no `defer`, `using` or `fails`, and no borrow held across a `yield`. New diagnostics BYN1090 and BYN2838–2850, each with an explain page.
- `if let name = expr { … } else { … }` (spec §7.2): binds a `T?` result for the hit branch, with `else if` and `else`. `if let` on a value that is not `T?` is BYN2246, a second condition or binding is BYN1086, and `unless let` is BYN1087.
- `bayan test --jobs N` runs test blocks on a pool of worker processes, with a progress line naming every running block and a report in source order (spec 029). `@serial because "…"` on a test block runs it alone after the parallel ones (BYN2837 elsewhere). `Test.tempDir()` gives each block its own directory, and the std tests use it.
- `scripts/hardening/filc.sh --compiler` runs the Fil-C release gate on the compiler built from source (decision 020).


### Changed
- Breaking (spec 027): `sleep(for:)` is now `Fiber.sleep(for: Duration)`, a suspend point with the `suspend` effect; the wall-clock `sleep(until:)` stays in `std.time`.
- Breaking (spec 027): the `#:io threaded` directive is now `#:io evented`; the old form is read as `#:io evented` and reported as BYN1082.
- Breaking (Q1326): `Io.stdin.read(to:)` now takes an `Untrusted<Span<u8>>` buffer and returns the filled part as an `Untrusted<ReadOnlySpan<u8>>?` view of it (`null` at end of input, an empty buffer traps), as `ChildReader.read` does; it is `uses console, suspend`. The old form `let n = Io.stdin.read(to: span)` returned a count. Migrate: `let chunk = Io.stdin.read(to: Untrusted(span))`, then `chunk.trustUnchecked() because "…"` for the bytes, and `.length` of those for the count.
- Breaking (spec §9.4 rule 9, L072): a call's arguments take effect left to right, the receiver `this` first. An argument that lends its place (by `ref`, or by value with a `string`, `List`, `Map`, `StrBuf`, optional or struct holding one) may not be changed by a later argument of the same call: BYN3004. `f(ref c, by: g(ref c))` stays legal; a receiver changed by an argument and `b.m(ref b)` (BYN3005) follow the same order. Migrate: store the changing argument in a local before the call.
- Narrowing (spec §7.2, plan 028): a narrowing carries out of a bare `{ … }` block, and a narrowed `T?` path passes as `T` in every `T?` position, not only in call arguments. Null tests on a narrowed path (`is null`, `is not null`, `??`, `??=`, `if let`, `while let`) compile with the warning BYN2248; on a path declared `T` they stay errors. `p.take()` on a narrowed `p` returns the payload `T` and ends the narrowing, and BYN2247 is no longer reported.
- The help on a use of a `T?` that may be null suggests `if let value = b { … }` where it suggested `if (b is { } value)`.
- `bayan test --jobs 1` runs the blocks in the compiler process, so it works where there is no `sh`; `tools/llm-eval.byn` passes it.
- Host builds with `zig cc` ask for the baseline CPU of the platform (`-mcpu=baseline`), so a binary runs on any x86-64 or arm64 machine of its kind; zig had tuned for the build machine, and a compiler built once in CI died with `Illegal instruction` on other runners. `--cpu native` on `build`, `run`, `test` and `dist` asks for the tuning; it is an error with a `--target` other than the host, and baseline and native builds are cached apart. `scripts/bootstrap-build.sh` passes `-mcpu=baseline` when it compiles stage 0 with zig (Q1322).

### Known limits
- Spec 027 phase 2 is not built: `Mutex` and `AsyncMutex`, `scope(workers:)` and `.compute` offload, `Io.Evented(workers:)`, sockets and `.perCore`. Every program runs on one worker thread.
- Fibers have no Fil-C backend: under Fil-C a case that creates a fiber panics with "fibers are not supported on this target", and `scripts/hardening/filc.sh` lists such cases as unchecked and fails on them. The backend, one OS thread per fiber, is planned for 0.5.1.
- `bayan test --jobs` does not forward an interrupt to the workers (spec 029 T5, T6, T9) and stays serial on Windows and with `--mutate`. The diff on a failed `==` (spec 029 T15–T18) is not built.
- Generators are v1: no `Seq<string>` or other borrowing item, no generic or method generators, no fallible generators, no `defer` or `using` in the body, and `Seq<T>` cannot be a parameter or field type (spec 030, out of scope).
- Marked `partial` in `docs/STATUS.md`: `except` (sequence form), `provide` (only `alloc`), `extensible` (user-declared marker), `law`, `context` (block form), build modes (`small` is deferred), `tryX` (a hand-written one is checked, none is derived), and the effects `suspend`, `net`, `fs`, `clock`, `random`, `env`, `process` and `console` (only `alloc` has a handler).

### Revisions
- 0029 — Generators (`yield` iterators), v1 (`docs/revisions/0029-generators.md`)

### Status changes
- `yield` (Keywords not built): spec-only → built
- `scope` / `spawn` concurrency (Other features): spec-only → built

## [0.4.4] - 2026-12-05

### Added
- Test result cache (spec 020). `BAYAN_RESULT_CACHE=on scripts/test.sh` reuses a part's recorded pass when every declared input, by content, is unchanged, and says which commit and host it came from; about 5% of reused parts are rerun as a check. Default is `off`; release, pre-push, laws and `main` gates force it off. The nightly job that checks the declared inputs under `strace` (`.github/workflows/result-cache-nightly.yml`) is written but has not run yet (spec 020 T15, deferred). `bayan run tools/selfhost/result-cache.byn -- stats` lists the store and `-- clean` empties it.
- `bayan test --jobs N` runs up to N test blocks at once on hosts with `sh` (spec 029): a progress line names every running block, and the report matches a serial run of the same blocks. Windows and `--mutate` stay serial; `--mutate` says so.
- Concurrency syntax from revision 0027 is parsed: `scope`, `shield`, `spawn` and `defer canceling`. `async` and `await` get BYN1081 pointing to `scope`/`spawn`. The `#:io` file directive is read: `#:io threaded` is BYN1082 (not built yet), an unknown choice is BYN1083, and `#:io` outside the entry file is BYN1084. `bayan new --script` writes no `#:io` line.
- Build-cache keys use the compiler's identity, its version plus the running executable's sha256, so a rebuilt compiler of the same version does not reuse stale outputs (plan 026, Q1148).


### Changed
- A plain `import std.regex` makes the module's own public types usable bare: `Regex.parse(p)`, `Base64.encode(b)`, `Glob.matches(…)`. Functions and constants stay qualified, `regex.Regex` stays legal, and `import m as x` brings in nothing bare. Lookup order: type parameters, own module, core, plain imports. A name two imports export is an error only where it is written bare (BYN2035). The opt-in lint `imports.qualified` (BYN1085) reports bare imported types and `bayan fix` qualifies them (plan 027).

### Known limits
- Revision 0027 concurrency is spec text and parsing only: a program that uses `scope`, `shield` or `spawn` parses but does not build yet.

### Revisions
- 0027 — Concurrency: `scope`, `spawn`, cancellation, streamed child processes (`docs/revisions/0027-concurrency.md`)
- 0028 — Owner approvals of 2026-12-04 (language and library part) (`docs/revisions/0028-approvals-2026-12-04.md`)

### Status changes
- none

## [0.4.3] - 2026-12-02

### Added
- Units of measure (spec 028). `unit Grams(g): i64` declares a base unit with a literal suffix, `unit Kilograms(kg) = 1000 g` a scaled one; `250ms`-style literals, implicit conversion to a finer unit, explicit `floor<U>()`/`ceiling<U>()`/`rounded<U>()` to a coarser one, `U(raw)` and `S(u)` to wrap and unwrap, same-family arithmetic and comparison, and formatting with the symbol. A bare literal for a unit type is BYN3203; compound units (`Meters / Seconds`) are refused.
- The six time units (`ns`, `us`, `ms`, `s`, `min`, `h`) and `Duration` (= `Nanoseconds`) in `core`, with no `import`.
- `std.time.Uptime`: `Uptime.now()` reads a monotonic clock that counts suspend time (`CLOCK_BOOTTIME`, `mach_continuous_time`, `QueryInterruptTimePrecise`) under `uses clock`; `Uptime ± Duration` and `Uptime - Uptime` are typed, `Uptime + Uptime` is refused.
- `t += d` and `t -= d` on an `Uptime` place, with `d` a `Duration` or a coarser time unit (spec 028 R15, Q1307); the place is evaluated once. `t += start` stays BYN2208.
- Law L051 (unit erasure) is enacted and proven.


### Changed
- `IoError` is extensible (revision 0025, breaking): a `switch` or `catch switch` over it needs a fallback arm, even when it names every case, else BYN2412. Add `_ => …` or `IoError e => …`. A later case added to `IoError` then reaches that arm and breaks no program. `union error extensible Name { … }` marks a user set the same way.
- `Millis` is removed (spec 028 R17, breaking): `Io.run(timeout:)` takes a `Duration?` and `IoError.timeout` carries `Duration after`, and a program that names `Millis` gets BYN2002 (unknown type). Write `Milliseconds(n)` or `n ms` (or any `Duration`, such as `5s`) where `Millis(n)` was.

### Revisions
- 0025 — Extensible error sets (`docs/revisions/0025-extensible-error-sets.md`): `IoError` is extensible (BYN2412); the user-declared `extensible` marker is still partial (spec 026)
- 0026 — Units, `Duration` and `Uptime` (`docs/revisions/0026-units-duration-uptime.md`)

### Status changes
- units (Features): spec-only → built
- `extensible` (Keywords not built): spec-only → partial (spec 026 in progress)

## [0.4.2] - 2026-11-28

All five 0.4.0 audit HIGHs left open in 0.4.1 are fixed, each with a regression golden that fails on 0.4.1.

### Known limits
- Audit 05 #8 (`become` payloads) is still fixed in part: a payload that borrows a parameter is missing from the caller's summary, and `lowerBecome` does not free the old payload (`work/todo.md`).
- The Known limits of 0.4.0 still apply.

### Added
- `bayan --help` prints a short help grouped by task, and `bayan help <command>` (or `<command> --help`) prints that command's options.
- `bayan parse <file>` without `--ast` checks syntax: diagnostics on stderr, exit 1 if any. `bayan lex --json <file>` prints the lexer's JSON.
- Laws L031 (no exit code on a failed wait) and L038 (format is idempotent and meaning-preserving) are enacted.


### Changed
- A writable `Span` argument must be a writable place (Q1289, breaking). A function result or a map value passed as `Span<T>` is BYN2106 (`fill(make())`, `fill(m["a"])`); before, a temporary was accepted.
- A slice of a value that is not a writable place (a `let`, a parameter, a readonly field, a temporary, a map value) is a `ReadOnlySpan`: writing through it is BYN2106, passing it as `Span<T>` is BYN2202 (audit 07 #3). A slice of a `var` stays writable.
- A `let` list or array passed as `Span<T>` is BYN2104, as a direct element write is (audit 07 #3).
- `bayan dist --target all` skips `wasm32` with a note; `--target wasm32` still fails with BYN4001.
- The version line is `bayan <version>`, without `(selfhost)`.

### Fixed
- An operand read after a call that takes it by `ref` or `ref this` sees the call's effect: `bump(ref n) + n` adds the new `n` (HF-0002).
- The `requires` field check (BYN3216, BYN3208) covers `ref` and `out` arguments and nested fields (audit 07 #4).
- A field write on a `type distinct` value no longer panics the checker; its `requires` clauses are checked as a struct's are.
- The implicit string-to-bytes conversion and compound assignment through `xs[i].f` evaluate their operand once (audit 09 #1, #3).
- `bayan run` no longer starts a stale binary after a script's imported module changes: the cache key adds the script's full path and `--package` root, and a script that imports a module of its own is not remembered; its C compile is still cached (audit 10 #2, Q1288).
- In debug mode a `StrBuf.over(span)` no longer panics "second owner of StrBuf": debug mode does not claim the bytes it borrows, so `var b = StrBuf.over(xs.mutableSpan())` then `b.append("hi")` runs (audit 09 M7).
- `List.sort` swaps elements with `memcpy`, so it runs under Fil-C (HF-0003).
- BYN2311 no longer tells you to declare a `var` with `let` when a slice of it is written through a `Span` (`curve(scores[1..3], by: 5)`, `let j: Span<i32> = xs[0..2]`); following that advice made the program fail to compile. A slice that is only read still gets the warning.
- Audit LOWs in the lexer, parser, driver, std glob and regex, language server and release archives (audit 03 #1, #2, #4, #5; 04 #4–#6; 10 #5, #9, #10; 13 #5, #7, #9; 14 #3–#5, #7, #8; 15 #1, #2, #5).

### Revisions
- none

### Status changes
- BYN2106 (cannot modify this value) (Features): new, built

## [0.4.1] - 2026-11-27

A prerelease of fixes from the 0.4.0 release audit (`docs/misc/2026-11-25-v0.4.0-audit.md`): 15 of its 20 HIGH findings and a batch of its MEDIUMs.

### Known limits
- Five audit HIGHs are still open and go into 0.4.2: a mutable `Span` can write through a `let` binding (07 #3); `requires` field checks miss `ref`/`out` arguments and nested fields (07 #4); the implicit string-to-bytes conversion and compound assignment through `xs[i].f` evaluate an operand twice (09 #1, #3); a `#!` script's cache key leaves out its imported modules, so `bayan run` can start a stale binary (10 #2).
- Audit 05 #8 (`become` payloads) is fixed in part: a payload that borrows a parameter is missing from the caller's summary, and `lowerBecome` does not free the old payload (`work/todo.md`).
- The Known limits of 0.4.0 still apply.

### Fixed
- Region analysis: borrows carried across loop iterations, returned through `out` or as `Span?`, made from `context.allocator` strings, kept by `.copy()`, mutated across loop back-edges, `defer` reads and `Span[i]` stores, and `become` payloads are now checked (audit 05 #1–#5, #8).
- Ownership: moves inside `defer` and the value of `return xs` before cleanups run are tracked (audit 05 #6, #7).
- Effects: a function that calls a declared-`uses` function before an undeclared effect now gets BYN6004 (audit 06 #1).
- Interface conformance compares receiver states, `move this` and declared error sets (audit 06 #2); `defer` bodies and branch joins see the state after `become` (audit 06 #3).
- A branch that ends in `fail` narrows the rest of the block, as `return` does (audit 08 #2).
- A raw string whose text shares the closing `"""` line keeps that text (audit 04 #3).
- A getter named like a method reports BYN2006 instead of panicking the checker.
- The LLM evaluation sandbox: launcher outputs no longer write through candidate-controlled paths, `CDPATH` is cleared, and pending or skipped tests no longer count as passing (audit 16 #1, #2).
- Audit MEDIUMs across the runtime, lexer, parser, semantics, emitter, driver, std and language server, in 13 lands (merge 814a091f5); the review LOWs are in `work/todo.md`.
- CI: the `Regex.findAll` memory bound holds its matches long enough to be sampled, and eight parse-error `diag/` cases moved into their own package directories for CLI parity.

### Revisions
- none

### Status changes
- none

## [0.4.0] - 2026-11-24

Bayān no longer needs .NET (spec 019). The compiler, its test suite and the language server are Bayān programs, built from `bootstrap/bayan.c` with a C compiler.
The C# compiler is removed from the tree; its last state is the tag `csharp-final`, kept buildable for diverse double-compiling.

### Known limits
- The Visual Studio extension (`editors/visualstudio`) still builds with .NET; `dotnet` also runs in the weekly `ddc` workflow, which rebuilds the compiler from `csharp-final`.
- Sabk (spec 024) is in the tree but not reachable from the command line; `bayan build` uses the C backend.

### Added
- `bayan test tests/cases` runs the golden cases itself, one line per failing case with its first differing line; `scripts/test.sh` runs every part of the suite (golden cases, Bayān `test` blocks, CLI parity, script tests, runtime C tests), `--only <part>` for one (spec 019a).
- Expected outputs that came from the C# compiler are golden files, frozen at the `v0.3.2` tag (spec 019a).
- `bayan-lsp` is a Bayān program (`editors/language-server/src`) and answers the same requests as the C# server did, with its memory bounds in the release gate (spec 019a).
- CI, the laws gate and the release build start from `bootstrap/bayan.c` with no .NET SDK (spec 019a).
- `.github/workflows/ddc.yml`: a weekly diverse double-compiling check against `csharp-final` (spec 019b).
- `std.regex`, `std.encoding` `Base64`, and glob matching in `std.fs` and `std.path` (spec 015 T13, T14, T16).
- `tools/*.byn` ports of `gen-lowercase`, `quality-baseline`, `report-paths`, `coverage-missing`, `stryker-to-quality` and `manifest-builds` (spec 015).
- Evaluation set for LLM-written Bayān, with a nightly recheck (`llm-eval-nightly.yml`, spec 025, partial).
- Specs 026 (extensible error sets), 027 (concurrency, `scope` and `spawn`) and 028 (units, `Duration`, `Uptime`), as documents; none is built yet.
- Release archives hold `bayan-lsp` (`bayan-lsp.exe` on Windows) beside `bayan`, the Bayān language server built by that release's own `bayan` (spec 019 R37); `scripts/dist.sh` builds it too and records it in `BUILD-INFO`.
- sabk phase 1 (spec 024), not yet reachable from the command line: an arm64 encoder checked against the reference assembler, a Mach-O object writer, a linear-scan register allocator and an independent soundness checker under `src/sabk/`. Laws L046 (encoder output equals the assembler's) and L047 (allocation is sound) hold.


### Changed
- Revision 0024, numeric conversions and `dec`, is applied to the spec text; the compiler does not implement it yet.
- Directory links are followed by their real path.
- macOS `bayan-lsp` memory bounds read the `vmmap` footprint minus freed malloc caches (T43).

### Removed
- The C# compiler (`csharp/`) and its xUnit suite, in commit 930ba7deb; restore steps are in `docs/decisions/2026-11-23-011-csharp-archive.md` (spec 019b).
- `scripts/selfhost/shard-test.sh` and its test are retired (spec 019 T48b); `wp1-test.sh` takes a `scripts/test.sh` part and runs `bootstrap-build.sh` then `scripts/test.sh`.

### Revisions
- 0024 — Numeric conversions and `dec` (`docs/revisions/0024-numeric-conversions-and-dec.md`)

### Status changes
- `dec` (Features): new, spec-only

## [0.3.2] - 2026-11-16

The style guide ships: `bayan format` is a layout engine in both compilers, and `bayan fix` applies nine style lints.
bayan.run publishes this release's docs, the roadmap and the manifesto, built by a site generator written in Bayān.

### Added
- `.github/workflows/pages.yml` builds `site/` with the compiler from the same commit (every example is run and checked) and publishes it to GitHub Pages on each push to `main`, for bayan.run.
- Style guide (`docs/bayan-style.md`, spec 022): every layout rule and lint has a Do and a Don't example, and a test checks that the formatter turns each Don't into its Do.
- `bayan format` is a layout engine, in the C# CLI and in the self-hosted driver, with byte-identical output. It wraps lists and chains at `style.width`, aligns runs, and keeps or drops trailing commas.
- `package.byn` `style` takes `width`, `align`, `trailingCommas` (`.multiline` or `.never`) and `lints`. `braces`, `maxLine` and a bool `trailingCommas` are manifest errors that name the new knob.
- Style lints BYN1072–BYN1080, reported by `bayan check` with a severity per lint (`functions.length` is off by default), and `bayan fix [<path>…]`, which applies their fixes.
- `.git-blame-ignore-revs` names the format commit 2b80105c.
- Site docs: the release docs are published as `docs/<version>/` pages through a Markdown renderer written in Bayān (`site/gen/markdown.byn`), with a sidebar, a table of contents per page and an index. The roadmap is published as `roadmap.html`; the header links Roadmap and Docs and shows the version.
- Site look: light and dark themes with a toggle (mockups b and c of the redesign).
- The Bayān manifesto (`docs/manifesto/bayan-manifesto.md`, edition 1, with its figures) is a release doc, published as `manifesto.html` and linked from every page's footer.
- `book.html` holds every book chapter on one page for printing; `style.css` has a print stylesheet.
- `scripts/release/docs-pdf.sh` prints the manifesto and the book to `dist/bayan-manifesto-<version>.pdf` and `dist/bayan-book-<version>.pdf` with headless Chrome, for the GitHub release.
- `scripts/ci/pre-push.sh`, run by the git pre-push hook for pushes to `dev` or `main`, runs the ci script tests on the pushed commit in a throwaway checkout.
- `scripts/cleanup/run-all.sh` runs every cleanup script with grouped flags (dry run by default).


### Changed
- README: "A taste of the language" is now four small iftar programs: errors with a payload (the iftar keeps its own seat count, so a caller only asks for seats), effects in a signature (`uses fs, alloc`, with the BYN6002 message), typestate (`states`, `becomes`, with the BYN7001 message) and an arena with `provide`. Each was run on the dev compiler.
- Roadmap: 019 is split into 019a and 019b, 023 (spec catch-up) is added, sabk follows 019a, and the roadmap is checked and updated at every release.
- 13 `src/` files and `site/gen` are reformatted with the release formatter; an intermediate stage-2 build had put a space before labels after a `?:` argument.
- `src/`, `lib/` and `examples/` are reformatted with `bayan format` and `bayan fix` (2b80105c). `src/` grows from 69,705 to 88,439 lines.

### Revisions
- none

### Status changes
- Reformat of `src/`, `lib/` and `examples/` (Other features): new, built
- Style guide (Other features): new, built
- Style knobs `width`, `align`, `trailingCommas`, `lints` (Other features): new, built
- Style lints BYN1072–BYN1080 and `bayan fix` (Other features): new, built
- `bayan format` layout engine (Other features): new, built

## [0.3.1] - 2026-11-15

### Added
- Every doc says what it is (plan 016, decision 2026-11-14-003). Release docs carry `Version: X.Y.Z` and are bumped by `set-version.sh`, `next-dev.sh` and `cut.sh` (`bayan_release_docs` in `scripts/release/version.sh`); record docs (specs, plans, decisions, revisions, audits, laws, handoffs, the progress log) carry `Status:`, `Release:` and `Sources:`; snapshot docs carry `Snapshot:`. `docs/diagnostics/BYN*.md` stay unheaded for now: they are embedded in the compiler.
- `docs/specs/README.md`, the spec index (built, in progress, to be built, rejected), generated by `scripts/docs/gen-spec-index.sh`.
- `docs/bayan-feature-history.md`: where each SPEC section came from, each revision that changed it and why, the release that built it, and the features not built with reasons. A new revision adds its row in the same commit.
- `scripts/docs/check.sh` guards: (a) covers every release doc, (c) the spec index, (h) record and snapshot headers and a doc of no kind, (i) every revision cited in the feature history and every SPEC section with a row (`scripts/docs/check-history.sh`).
- `bayan-X.Y.Z-docs.tar.gz` ships every release doc, CHANGELOG, the spec index and the feature history.


### Changed
- Repository layout (plan 017): the C# compiler moved from `src/` to `csharp/`, the Bayān compiler from `selfhost/` to `src/`, the runtime from `src/runtime/` to `runtime/` (its C tests from `tests/native/` to `runtime/tests/`). Tests sit beside their code: `csharp/tests/Bayan.Tests/`, with the Bayān compiler's `Selfhost*` classes in `src/tests/` built into the same assembly; shared golden cases and parity fixtures stay in `tests/`. Moves are their own commits, so `git log --follow` crosses them; the mapping is in `docs/bayan-contributing.md`.

### Fixed
- The macOS ci job: macOS's `/bin/bash` 3.2 closed a `$( … )` at a bare `pat)` case arm, so `bash -n` passed and the script died when it ran. Case arms inside substitutions now read `(pat)`, and `scripts/ci/bash32-parse.test.sh` checks every tracked `.sh` on every OS (plus `bash -n` under bash 3.2 on macOS). `scripts/ci/script-tests.sh` is the one script-test list for ci and local runs.
- `CliMemoryBoundsTests` M1 flaked on loaded hosts: it now prints 1 KiB lines under a 6 s timeout, so a stalled binary still fills the kept 128 KiB.
- `scripts/selfhost/mutate-batch.sh` on Windows: report paths resolve against the Windows repo root and are keyed by `/`.
- `scripts/release/cut.sh` treats `scripts/cleanup/` as history when it looks for a leftover `-dev` version.

### Revisions
- none

### Status changes
- none

## [0.3.0] - 2026-11-14

The released `bayan` is now the self-hosted compiler: stage 2, built from `selfhost/` by the C# compiler's stage 1.
`import std.json` is the first module of the std library shipped inside the binary.

### Known limits
- Windows: no test is expected to fail; `tests/windows-known-failures.txt` lists none.
- Release archives do not include `bayan-lsp`.

### Added
- License: ISL-P 1.2 with the ISL-OE 1.2 output exception (`LICENSE.md`, `NOTICE.md`); release archives ship both.
- `Io.randomU64()` (`uses random`): 64 bits from the operating system's random source, the same one the map hash seed uses.
- Spec 016: `import std.<name>` loads a std module shipped inside the `bayan` binary (`lib/std/`), from a script, a file or a project, in the C# and the self-hosted compiler alike; a package's own `std/` cannot shadow it, an unknown module lists the ones that exist (BYN2032), a std module that imports a package module is BYN2033, and diagnostics inside std source point at `<std>/…` paths.
- `import std.json`, the first std module: a pull reader (`JsonReader.over`, `next`, `JsonToken`), the tree `JsonValue` from `Json.parse` (`Untrusted`, fails `JsonError` with offset, line and column; nesting past 128 is `tooDeep`) and `Json.encode(v, indent:)` in the layout of Python's `json.dumps`, which fails `JsonError` on an infinite or NaN number (`nonFinite`) and on a tree nested past 128 levels (`nestedTooDeep`).
- Lint BYN5103: a line starting with a joining token (`.`, `?.`, `??`, `&&`, `||`, `and`, `or`, `catch`, `fails`, …) must be indented deeper than its statement's first line; `bayan format` applies the fix.
- Versioned docs (`docs/RELEASING.md`). `VERSION` holds the version and `scripts/release/set-version.sh` sets its mirrors and the `Version:` header of SPEC, GRAMMAR, STYLE, DIAGNOSTICS and STATUS. The generated `docs/DIAGNOSTICS.md` (every code: live, plan, reserved, retired) and `docs/STATUS.md` (hand-kept feature rows, generated keyword and stdlib rows) come from `scripts/docs/gen-diagnostics.sh` and `gen-status.sh`. `scripts/docs/check.sh` (in CI) fails on a stale header, revision range, generated doc or mirror. `cut.sh` and `next-dev.sh` prepare a release and the next `-dev`. Every release archive carries the six docs under `share/doc/bayan/`, and the release adds `bayan-X.Y.Z-docs.tar.gz`.
- Docs reorganized: `docs/bayan-handoff.md` is split into `docs/bayan-milestones.md`, `docs/bayan-questions.md` (open questions), `docs/bayan-progress-log.md`, `docs/bayan-contributing.md` and dated answered-question decisions under `docs/decisions/`. New: `docs/bayan-roadmap.md` (what comes next, pending specs and when), `docs/bayan-not-planned.md` (rejected items and why) and `docs/bayan-nice-to-have.md`. 0.x GitHub releases are marked prereleases.


### Changed
- Builds compile the runtime once per toolchain and flag set and link it; the program cache key now includes the C compiler's identity (its version output and its path and last write time), so the first build after upgrading or touching the C compiler is cold. A remembered script compiles again once after the C compiler changes.
- `Io.run(…, timeout:)` keeps each stream's first and last 64 KiB around one `… N bytes omitted …` line, as the C# test runner does; a test that prints until it is killed peaks at 39 MB through the self-hosted driver (was 4.6 GB). `IoError.timeout` and `IoError.signaled` carry the output captured before the kill, and `bayan test` prints it after `timed out after N s`.
- `bayan-lsp` stops descending past a fixed nesting depth and reports one diagnostic there instead of overflowing the stack.
- Releases: the release workflow takes a `dry_run` input and refuses to publish an `-rc` tag or a dispatch; the full test tier and an editor memory gate (`bayan-lsp` tests, `vsce package` size bound) are required jobs; every workflow installs zig 0.17.0 through `scripts/ci/install-zig.sh`; `cut.sh` refuses, before changing anything, while a tracked file still holds the previous `-dev` version.
- Releases now ship the self-hosted compiler (stage 2, built by the C# compiler's stage 1) as `bayan`; `bayan version` prints `bayan X.Y.Z (selfhost)`. Release archives do not include `bayan-lsp`, which is unchanged.
- Signature clause order is now `where`, `expects`, `uses`, `becomes`, `fails` (round 4 §1), for function types too (`() -> T uses alloc fails DbError`); the old order is BYN1065, and `bayan format` reorders it.
- `scripts/selfhost/shard-test.sh` takes `--host NAME=SPEED[:SLICES[:THREADS]]` for vm, wp1, wlt1 and mb1 (default still vm and wp1, now at the measured speeds 0.91 and 0.52): it packs by serial seconds plus parallel seconds over threads, with the serial classes read from the `DisableParallelization` collections in `tests/Bayan.Tests`; it runs two slices as two systemd units on one VM start; and it passes `-- xUnit.MaxParallelThreads=N` to every test process. `times` merges several trx files. `wp1-test.sh` takes `WIN_HOST` (wlt1, with zig on PATH, writing to its own `tmp/<host>/`), `WIN_THREADS` and `WIN_TRX`.
- `ensures` is no longer reserved and can be used as an identifier (revision 0019, round-4 batch 1); BYN0012 no longer fires on it.

### Fixed
- An empty write to stdout no longer passes a null pointer to `memcpy` (debug builds on Linux aborted with exit 134).
- `bayan audit` (which of a file and its links it lists) and `dist/latest/` (which of two equal-precedence versions such as `1.0.0-rc.2` and `1.0.0-rc.2+meta` it picks) take the first name in ordinal order instead of following the file system's directory order, so Linux (ext4) gives the same answer as macOS.
- `bayan test --coverage` no longer counts the lines of an imported std module (`<std>/...`) in the summary, `bayan-quality.json` or the `test: Tests { lines: N }` gate.
- `bayan test --mutate` recreates its work directory when something removes it mid-run, and reads a reach file that was removed as "no sites" instead of failing the run.

### Security

- Runtime (audit `docs/security/2026-11-06-runtime-audit.md`): an arena allocation near `i64.max` bytes panics "arena
  allocation is too large" instead of rounding to a negative size and returning a short block (heap overflow).
- Map and `Symbol` hashing is SipHash-1-3 keyed by 128 bits from the OS CSPRNG (`arc4random_buf`, `getrandom`,
  `BCryptGenRandom`), replacing FNV-1a seeded from the clock and pid; the fixed key under `--test` is zero.
- Slice bounds `^n` and inclusive ends reject out-of-range values before computing, with no signed overflow; `replaced`,
  `joined` and list growth check their size arithmetic and panic "too long".
- `Io.stdin.readAll()` rejects input that is not UTF-8 (`invalidUtf8`), as `Io.readText` does; the new
  `Io.stdin.readAllBytes()` returns the rest of stdin as `List<u8>`, unvalidated, and fails with `IoError` like
  `Io.readFile`.

### Revisions
- 0020 — Versioned spec, 2026-11-04 style standard, AUDIT fixes (`docs/revisions/0020-versioned-spec-and-audit-fixes.md`)
- 0021 — Agreement, word classes and doer nouns (`docs/revisions/0021-agreement-word-classes-doer-nouns.md`)
- 0022 — Contract hardening and documentation consistency (`docs/revisions/0022-contract-hardening-doc-consistency.md`)
- 0023 — Syntax freeze to 0.3.0, provisional sections, §13 placeholder (`docs/revisions/0023-syntax-freeze-provisional-sections.md`)

### Status changes
- docs/STATUS.md is new since v0.2.0; every row is new

## [0.2.0] - 2026-11-06

Bayan compiles itself: the self-hosted lexer, parser, checker, emitter and driver in `selfhost/` build a `bayan` that
builds itself again, with byte-identical C at every stage. The released binary is still the C# compiler.

### Known limits
- The self-hosted driver ports `lex`, `parse`, `types`, `check`, `build`, `run`, `version` and `help`; `test`, `format`,
  `dist`, `doctor`, `new`/`init`, `clean` and `bayan-lsp` are C# only.
- The self-hosted `bayan run` fails on a program whose output is not UTF-8 (Q1065, until `Io.run` takes raw output).
- Windows: one known failure, the 1 MB emitter speed test (`tests/windows-known-failures.txt`).
- `bayan dist --target all` still fails on wasm32 (WASM is v0.3).

### Added

- Spec 011: the self-hosted C emitter (`selfhost/emitter/`). It emits the same C as the C# backend, byte for byte, on
  every `run/` golden and on generated programs in each build mode (law L024), and never panics on checked input
  (L025). One module writes C text, and the C it relies on beyond C11 is listed (`011-c-inventory.md`).
- Spec 012: the self-hosted driver (`selfhost/driver/`) and the three-stage bootstrap: the C# compiler builds stage 1,
  stage 1 builds stage 2, stage 2 builds stage 3, and their emitted C is identical. The golden suite runs against stage
  2 (L028). `bootstrap/bayan.c` and its README build a compiler with only a C compiler, no Zig and no .NET.

- Spec 014: `Path.combine` (two strings or a `span<string>`), `Path.directoryName` (`string?`, null for a root), `Path.fullPath` and the existing `Path.isRooted`, `Path.relative` and `Path.fileName` agree with .NET's `Path.*` on each OS (Law L026, `StdPathLawTests`); the self-hosted checker calls them, so `tests/windows-known-failures.txt` is empty. Questions 900–1006


### Changed

- The repository moved to `github.com/ikhbat-org/bayan` (Ikhbat Foundation); home page `https://bayan.run`.
- A release now waits for the memory and disk gate of `docs/memory-leaks.md` (`scripts/release/memory-gate.sh`, run on Linux and macOS by `release.yml`).

### Fixed

- `bayan-lsp` no longer indexes every `.byn` under the workspace: hidden directories (`.git`, `.worktrees`, `.bayan-staging-*`), `tmp`, build output and symbolic links are skipped, the server ignores file watcher events for the same paths, and disk indexing stops at 20,000 files, 256 Mi characters or 4 MiB per file. A repo with 2.3 million `.byn` copies drove it past 200 GB; it now peaks at 81 MB. Removing files frees room under the index limits for files indexed later, a second root can still be indexed, the character total stays exact across edits, nested roots and closed buffers follow the same exclusion and size rules, and symbolic-linked files are skipped.
- Test and script disk and memory bounds: the test project removes the scratch directories of killed hosts after a day and the T8 fixture deletes its own; `scripts/pinned-bayan.sh` keeps the newest 3 cached commits, drops the build's source checkout and cleans up on INT/TERM; the scripts that run `dotnet` set `MSBUILDDISABLENODEREUSE=1` and `DOTNET_CLI_USE_MSBUILD_SERVER=0` so MSBuild nodes no longer outlive the run (`scripts/dotnet-env.test.sh` checks it).
- The CLI no longer grows without bound: `bayan test` keeps only the first and last 64 KiB of a test's output (M1); a mutant's discarded output is not buffered (M2); `bayan format` skips dot-directories, `tmp`, `node_modules`, `bin`, `obj`, `dist` and links leaving the directory (M3); `bayan dist` does not follow links when hashing inputs (M4); the program cache is trimmed to 2 GiB and 4000 entries, least recently used first, `BAYAN_CACHE_MAX_MB` overrides (M5); temporary directories older than an hour are swept before a build (M6); a C compiler run is killed after 10 minutes, `BAYAN_CC_TIMEOUT_S` overrides (M7).
- The program cache (`v1/` under the cache root, the directory bayan owns) and `.cache/bayan` (the pinned build) carry a `CACHEDIR.TAG`, so worktree removal and backup tools treat them as disposable caches.
- `bayan-lsp` memory and robustness limits:
  - Closed and disk documents keep only their text, line starts and top-level symbols (about 10 bytes per character: measured 10.00 over 8,388,744 characters of symbol-dense code, 10.07 in another run); tokens, locals, outline and diagnostics are recomputed when a request needs them.
  - Deeply nested string interpolation (over 256 levels) and long receiver chains no longer overflow the stack.
  - Deleting or renaming a folder removes its documents from the index; a created folder is indexed with the usual rules.
  - The symbol index is released on every change instead of holding replaced documents until the next request.
  - An open buffer over 4 MiB is not analysed or indexed; it gets one warning instead.
  - Diagnostics are capped at 1000 per file plus a "N more problems not shown" entry, and the response buffer shrinks again after a message over 1 MiB.
  - Messages are limited to 64 MiB and read in chunks, so a false `Content-Length` header no longer allocates up front; a truncated message ends the session like end of input.
  - Folder walks stop after 200,000 directories and also skip `Library`, `target`, `out` and `build`.
  - Symbolic links in root and document paths are resolved, so `/tmp/x` and `/private/tmp/x` are one document.

## [0.1.0] - 2026-11-02

First release: milestones M0–M12 of the handoff's "What v0.1 is". Compiler archives for linux-x64, linux-arm64,
macos-arm64, macos-x64, windows-x64 and windows-arm64, with SHA256SUMS.

### Known limits
- Windows is a preview: 82 tests fail there (spec 013 T19, `tests/windows-known-failures.txt`).
- `bayan dist --target all` fails on wasm32: the runtime needs `sys/wait.h`, signals and `pipe` (WASM is v0.3).
- No `List.sort(by:)` (only primitive lists sort) and no format specifiers such as `{x,8}` (spec Appendix B).
- Laws L018 "No parser panic" and L023 "No checker panic" are proved but stay proposed (C# parser counterexamples).
- The compiler is still the C# implementation; the self-hosted lexer, parser and checker are in `selfhost/`, the emitter is spec 011.

### Added
- Compiler releases: a `v*` tag builds the NativeAOT compiler on each target's runner (`.github/workflows/release.yml`) and opens a draft GitHub Release with `bayan-<version>-<target>` archives, SHA256SUMS and this section as notes (`scripts/release/package.sh`)
- Spec 013 (partial, T19 Windows and T27 open): test tooling. `bayan test --mutate` over mutant schemata (one build holds every mutant, chosen at run time; mutants that would not type-check are never emitted and are counted apart), an external mode that runs a given command per mutant, documented operators counted one by one, survivors with file, line, column, original and mutated text and a suggested case, `@unobservable because "…"` marks, timing per report. `bayan test --coverage` with compiler-inserted counters for lines, branches and `fails` paths; instrumented runs keep output and exit code, normal builds' C is byte-identical. Terminal summary, `bayan-quality.json` and a per-line listing; package minimums fail a run below them; a one-line coverage summary on plain Debug `bayan test`. Spec 010 guard gates on coverage of a task's files; `land.sh` records coverage raise-only in `tests/quality-baseline.json`; mutation runs in batches (`scripts/selfhost/mutate-batch.sh`, nightly `.github/workflows/mutation.yml`, shards merged into one baseline update). Coverage and mutation reports for C# `src/`. Verified on macOS and Linux; Windows (wp1) fails 82 tests, `docs/specs/013-test-tooling/013-results.md`
- Spec 010: the type checker in Bayan (`selfhost/semantics/`, driver `bayan-check`): names, types, overloads, interfaces, lambdas, error flow, effects, flow, ownership, regions, the project manifest and the lints, plus `--types` (same JSON as `bayan types`), `--many`, `--golden`, `--spans` and `--time`. Checked against `bayan check` and `bayan types` on every `diag/` and `typed/` golden, 79 generator seeds and a 1 MB program (1.42 times `bayan check`). Law L022 "Binder equivalence" enacted; law L023 "No checker panic" proved and kept proposed (C# parser counterexamples, Q662–Q663). Tooling in `scripts/selfhost/` (wave briefs, guard, mutation-exempt checks, review briefs, land). Questions 520–738
- Spec 009: the parser in Bayan (`selfhost/parser/`): recursive-descent parser, syntax-tree unions over `Owned<…>` nodes, literal decoders, `--ast` S-expression dump, span-bounds walker and `bayan-parse` driver (`<path>|-`, `--many`, `--time`, `--codes`) sharing `selfhost/lexer/`, checked for byte-identical dumps, diagnostics and exit codes against `bayan parse --ast` on every `parse/` golden, every `BYN1` `diag/` golden and seeded valid and corrupted program corpora (266 `SelfhostParser*` tests). Law L017 "Parser equivalence" enacted; law L018 "No parser panic" proven and kept proposed (C# counterexamples, Q509–Q510). Questions 430–510
- Spec 008: `Symbol` and `Map` keys (revision 0013). `Symbol`, a copyable 4-byte interned identifier: `==` by ID, ordering by text, default the symbol of `""`; string literals convert where a `Symbol` is expected (one sorted literal table in `.rodata`), any other `string` is BYN2832 with a fix to `Symbol.intern(…)`; `Symbol.intern` (`uses alloc`, BYN2612 in a panic handler) keeps its text for the whole run; `sym.text` and interpolation give the text. `Map` keys may be `Symbol`, tuples and structs of keys (BYN2831 names the part that is not a key; BYN2760's help lists the new kinds), hashed field by field so padding never splits equal keys. `HashMap<K, V>` is BYN2830 with a fix to `Map<K, V>`. Laws L015 "Interning is identity on text" and L016 "Equal keys are one entry". Questions 371–381
- Spec 008 review fixes: a typed `const` of `Symbol` is accepted (was BYN2219), `switch` on a `Symbol` takes string-literal cases, a `Symbol` struct field prints quoted under `as: .debug` like a `string` field, and a struct `Map` key that fails inside a generic instantiation reports BYN2831 at the use site (R9).
- Spec 007: lambdas and function types (revision 0012). `A -> B` function types with `fails` and `uses`, as parameter, alias and local types (BYN2822 elsewhere); module functions as values (particles dropped from the type; BYN2824 for built-ins, generics, methods, constructors and variants); lambdas `x => …`, `(a, b) => …`, `() => …` with expression or block bodies, typed from the expected function type (BYN2218, BYN2820); `it` for a one-parameter lambda argument (BYN2029 nested or in `requires`), `.member` as a lambda is BYN2823; captures of `let` values and plain parameters by copy (BYN2821 for `var`, `ref`/`out`/`in` and `this`), lambda values kept inside their frame and loop iteration (BYN3002/BYN3003); positional calls through values, `try`/`catch` for `fails` types; effect-polymorphic function-typed parameters and a `uses` bound on function-typed locals (BYN6005); `A => B` in a type (BYN1055) and `delegate` (BYN1028) rewritten by `bayan format`; a code and environment pointer pair in C with no allocation. Laws L013 "Direct and indirect calls agree" and L014 "Capture by copy never aliases the source". Questions 345–369
- Spec 007 review fixes: nested function types with `fails` or `uses` get distinct C types (was BYN4001), a lambda passed into a call through a function value charges its effects to the caller (BYN6002), a call through a non-local function value evaluates it once, and inferred collection element types of a function type are BYN2822.
- Review fixes for round 3 and revision 0011: generic `ref T` replacement over a type with states reports BYN7012 at the call (was an internal error); overflow panics in `padded`; receivers of list `sort`/`replace` evaluated once; inference over a narrowed `ref` local; code-point-safe width cut and escaped rune `.debug`; empty `Hex.encode`, lone trailing `\r` in `lines`; `StrBuf.over` counted as allocating; aliasing `replace` frees its copy; error `==` compares payloads; `ValidationError<a.Point>` and `ValidationError<b.Point>` kept apart in exhaustiveness and named with their module when they would read alike (also `a.Err` beside `b.Err`); `==` on an error set whose case holds a payload without equality is BYN2208 instead of a compiler crash (bare cases still compare the code); BYN7012 from a generic body reported once
- Revision 0011: `ValidationError` needs its type argument (BYN2023 for the bare name); different instantiations of one generic error set compose and are matched by type; diagnostics print error-set type arguments; `matches(re)`, `replaced(re, by:)` and `Rule.pattern` move to `std.regex` after v0.1 (linear-time engine)
- Design round 3 (plan `docs/plans/2026-10-22-002-design-round-3.md`, revisions 0002–0010): semicolon-free termination with waqf rules (BYN1040–1042, BYN1053) and `bayan format` (renamed from `fmt`, which now prints a hint); type-first declarations with `name: Type` and `-> T` as input forms; `@attr` attributes, `because` bypasses and `bayan audit`; `bayan features --used`; particles and `T(x)` conversions; `type distinct`, `requires` at construction, `@sealed`, `@positional`; typestate with `this is .s`, `becomes` on `ref this` only (BYN7003, BYN7009–7012); `fail` and `assert fails`; named payloads on `union error` cases with `catch switch` binding; `Panic.handler`, `print(…, to: .stderr)`; the J72 renames under BYN2230 with call-shape fixes; string views (`span`, `mutableSpan()`, `runes`, `utf16`, `lines`, `parts`), `position`/`count`, trimming and case; `StrBuf.insert`, `FormatSpec` and two-parameter `Display.formatInto`; `string(x, as:)`, `Hex.encode`/`decode`, `Utf8.decode`/`tryDecode`; `Utf8Error` and `ParseError` payloads; `ValidationError<T>` with every violation; BYN5007 for `Log.<level>`; one verb lexicon shared by BYN5014 and the help-language test; Sūq coverage doc, friction log and `suq/fail/` corpus
- Spec 006: interfaces and iterators. `where T : I, J` constraints with monomorphized static dispatch; `dyn ref I` and `dyn ref readonly I` fat pointers with vtables; default methods; associated types (`type Item;`); struct conformance; `for … in` over user `IIndexable` and `IEnumerator` types (`current` and `get` return `Item` by value); BYN2800-2816; BYN3006 (a value moved or taken while a span or `dyn ref` still borrows it); law L012 (static and dynamic dispatch agree) enacted with its proof
- Spec 005 terminal style: one `Style` (palette and symbols) for every human-facing line; colour decided per stream from `--color`, `NO_COLOR`, `FORCE_COLOR`, `TERM=dumb`, `COLORTERM` and `BAYAN_THEME`; `--ascii` and a locale fallback; `+++`/`---` fix markers and related spans in diagnostics, prose wrapped at the terminal width; errors capped at 20 (`--all`); build/check/run summaries and failure footers with `explain:` hints, `-v` phase timings; `bayan test -v` also lists passing and pending tests; `bayan test` header, failure blocks, summary and rerun hint, `--only`; `todo()` pending tests (child exit 4, `pending` in JSON); comparison values on failed assertions; `bayan doctor` layout; a progress line on slow steps; CLI text in one `Messages` table; help text starts with a verb; law L011 (colour adds only escapes)
- Spec 004: arguments named like their parameter (`start`, `tok.start`) count as named, and swapped ones are BYN2307; contextual declaration keywords (`error`, `flags`, `type`, `law` and eight more usable as names; `law` no longer reserved); integer literal inference for unannotated `var`; `bayan types` typed dump; methods returning spans of their own fields; `string.from`/`tryFrom`/`invalidUtf8At` with `Utf8Error`; `catch { block }` (BYN2611); `const` string arrays; `List.removeRange`; integer hex formatting (`string(n, as: .hex)` from round 3); laws L009 and L010 enacted; a `catch` brace body of `name = value` fields with no `;` is a struct literal
- Spec 003: `x.take()` on `List`, `Map`, `StrBuf` and optionals of them (BYN2788); `switch (move x)` with owning pattern bindings (BYN2789, and BYN2790 for overlapping bindings that own storage, BYN2791 for a `when` guard that mutates an owning binding); a debug-build runtime ownership checker; a seeded ownership program generator; law L008 enacted with its proof, L006 amended with `take()` and `switch (move x)` rows
- Spec 002: `unique` collections with `move` and `.copy(to:)` (BYN2780-2784, BYN2762 retired); Map API per spec §16 (`map[k]`, `getOr`, `slot`, BYN2785); `bayan lex --json` and stdin for both lexers on shared Unicode tables; `Untrusted<T>`, `trust` and `Io.runBatch` (BYN2786, BYN2787); BYN2311 never-reassigned `var` lint; proofs for laws L001-L004
- Reserved keywords `law`, `requires`, `ensures` (BYN0012 as identifiers; handoff addendum 002)
- Solution, AOT CLI, diagnostics renderer, golden harness, CI workflow
- UTF-8 lexer, BYN0001-0016 with docs, bayan lex/explain
- M2 parser: AST, recovery, BYN1001-1016, parse/diag goldens
- M3 semantics: names, types, mutability, flow analysis, error sets; 95 diagnostics BYN2001-3001
- M4: lowering, C backend, runtime, bayan build/run, run goldens
- M5: error-handling run goldens, Result<T, E>, non-exhaustive catch diag
- M6: memory run goldens, region analysis BYN3002-3005
- M7: bayan test with per-test child processes
- M8: tally-lite example; v0.1 exit criterion met
- ReadOnlySpan<T>, BYN2310, shortest round-trip float formatting
- `--diagnostics json` and exit codes 0-4
- bayan new/init, package.byn reader, project builds, scripts
- out/ and dist/ layouts, --target, test --json, dist and clean (M10)
- shared build cache with worktree reuse, script reuse and cache stats (M11)
- M12b CLI completeness: color, bayan doctor, test --changed, --version with commit
- Spec 001 self-hosting step 1: `main` args and exit codes, `[ExitCode]`, attributes, `Io` files/streams/`listDir`/`run`
- Growable `StrBuf()`, `$"…"` as a string anywhere; plain enums, enums with data, static const arrays
- Tagged unions with payload patterns and exhaustive `switch`; user generics (monomorphized); `Map<K,V>`; `Owned<T>` recursive data
- BYN2762: copying a `Map` or `StrBuf` out of a place is rejected (shared heap storage)
- `tools/lex-diff` (first tool in Bayan), `tools/Bayan.UnicodeGen`, and the Bayan lexer in `selfhost/lexer/` checked against the C# lexer

### Fixed
- Windows `Io.run`: names with an extension are found, `.bat`/`.cmd` are refused; arguments are read as UTF-8 from `GetCommandLineW`
- I/O errors report the errno of the call that failed, including `fclose`; programs without tests never get the fixed test hash seed
