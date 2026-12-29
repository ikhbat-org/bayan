# Design review 3: open questions and todo (Neon)
Status: received (gemini-web Neon, 2026-12-04); items await the owner's approval
Release: unscheduled
Sources: `docs/bayan-questions.md`, `work/todo.md`

`bayan-questions.md` and `todo.md` surface several live soundness bugs, real memory leaks, and concrete language papercuts that were not visible in the spec alone—plus a major backlog-hygiene bug in `todo.md` itself.

---

## Must fix

### 1. [Memory / `General` Allocator — Q1229] `List`/`Map`/`StrBuf` never free on scope exit under `General`

`Q1229` and the 2026-11-27 memory entry show that a `List` (and `StrBuf` on growth, plus `List.remove` / `become` payloads) never frees its buffer when leaving scope under the default `General` allocator—100 iterations of `re.findAll(...)` in a `for` loop peak at **1.24 GB on Linux** (vs. 11–16 MB for one call). That breaks §3.11's promise that `unique` values clean up once at scope exit and makes long-lived programs (like Rein or an HTTP server) leak unboundedly in loops.

```csharp
for i in 0..100 {
    let matches = re.findAll(text)   // unique List; buffer stays allocated until exit
}

```

* **Recommendation:** Emit deterministic `drop` frees for `List`, `Map`, `StrBuf`, and owned payloads at scope/loop-iteration exit under `General` (no-op under `Arena`), and fix `List.remove*` and `become` to drop overwritten elements/payloads. Stop allowing `StrBuf.append` after `view`/`finish` once `StrBuf.finish(move this)` lands so `StrBuf` can free old blocks too.


* **Confidence:** High (95%).

### 2. [Compiler Soundness — Q1287] `never … fails` calls allow undefined returns and use-after-move

Because ownership and flow mark the failing path after a `never … fails` call as unreachable (kept only to match the now-deleted `csharp-final`), safe code can compile with undefined behavior and missed move checks.

```csharp
i64 broken() {
    stop() catch {}   // stop() is `never fails E`; falls through with undefined i64!
}

```

* **Recommendation:** Take `Q1287` option (b) now: start the failing path of a `never … fails` call from the pre-call state, restore `BYN2611` and `BYN2781`, drop the false `BYN2405`, and stop keeping C# parity bugs now that 019b is done.


* **Confidence:** High (98%).

### 3. [Memory / Safety — `todo.md`] Six open use-after-free and invariant-bypass holes in region & write checks

Buried in `todo.md` are six real soundness holes in safe Bayān (each already has a repro probe in your worktrees):

* **Span-in-span / collection element alias:** `sp[0] = xs.span; xs.append(...); print(arr[0][0])` and `ys.append(xs.span); let t = ys[0]; grow xs; t[0]` both check clean and read freed memory.


* **`out` aliasing `ref`:** `grow(out sp[0], from: ref xs)` checks clean and writes freed storage (argument-order dependent).


* **Field reassignment in `changedFields`:** `obj.reset(obj.xs.span)` checks clean when `reset` reassigns `this.xs = List<i64>()`.


* **`Arena.reset()` through helpers or copies:** `void wipe(ref Arena a) { a.reset() }` and `var copy = arena; copy.reset()` check clean and cause UAF.


* **`requires` / `states` / `@sealed` bypasses:** Calling a `ref this` method on a guarded field inside a generic instance, or mutating through `mutableSpan()` of a guarded field, skips `BYN3216`/`BYN3208`.


* **Loop back-edge + `defer` early-exit UAF:** `for { defer use(s); xs.append(i); return if c; s = xs.span }` checks clean.


* **Recommendation:** Make `Arena` `unique` (so `var copy = arena` cannot alias it—only `ref Arena` can be passed, with a callee "resets param `i`" summary), replace `checkMutations`'s positional loop/defer rules with the structural definite-store walk Fable already triggered after review-18, and close the generic/`mutableSpan` guard bypasses before 0.5.0.


* **Confidence:** High (95%).

### 4. [020 Test Result Cache — `todo.md` & Q1306] Measured key cost makes `BAYAN_RESULT_CACHE=on` slower than `off`

`todo.md` shows the real numbers: `result-cache.byn key` takes **133.8 s / 607 MB RSS on mb1** (42.4 s / 336 MB on WSL), `fingerprint` takes **65 s / 273 MB**, and `scripts/test.sh` recomputes the key ~11 times per run (`--only runtime` took 6m01s, with **5m45s** spent in the cache tool), while `Q1306` leaves 4 of 5 undeclared-input classes barring parts.

* **Recommendation:** Pass a single computed key file from `key` into `lookup`/`store`, hash files in-process (not 100-file `sha256sum` subshells), hash only the active `cc` root, and resolve `Q1306` classes (2)–(5) before enabling `020` on any dev gate.


* **Confidence:** High (95%).

---

## Should improve

### 5. [Language Ergonomics — T40a–h Eval Writers] Real-user friction list from 80 eval tasks

The T40a–h eval writers hit the exact papercuts first-time Bayān users hit—all concrete, small, and high-impact:

* **`public const` doesn't parse (`Q520`):** Modules cannot export constants.


* **`Map<K, List<T>>` cannot be mutated in place:** `m[k].append(x)` is `BYN2106`, and `ref m.slot(k)` fails `BYN2785` because `List` isn't treated as defaultable despite `take()` having an empty list.


* **`??` operator precedence:** `??` binds looser than `||` and `>`, surprising anyone coming from C#/Swift/Rust.


* **`bayan format` corruption bugs:** `requires a < b at .field` formats into invalid `at.field`, `||` inside `!(...)` is missed under `.words`, and `BYN1041` drops comments before `else`.


* **Missing spec'd basics:** `f64` lacks `rounded()`/`floor`/`ceiling`/`truncated()`, `List<T>` lacks `contains` and `sort(by:)`, `for (k, v) in map` doesn't narrow optional `v`, and `return cond ? a : b` inside `catch switch` fails with `expected string, found bool`.


* **`module.Type { ... }` fails (`Q431`):** Now partly eased by bare imported types, but still breaks on disambiguated `mod.Type { ... }` struct literals.


* **Recommendation:** Bundle these 6 items into a focused "0.4.x ergonomics pass" (ahead of `sabk` and tooling ports); fixing `Map.slot` for `List`, `public const`, `??` precedence, and the `at .field` formatter bug removes the biggest daily annoyances.


* **Confidence:** High (90%).

### 6. [028 & 026 Semantics Edges] Core unit leakage and dropped extensible error marks

Two subtle type-system bugs from recent specs are still open in `todo.md`:

* **028 T8 core unit scoping:** `m.Nanoseconds` resolves through *any* imported module `m` (because core units sit in every module's `types` map), and a user type named `Seconds` silently hides the core unit.


* **026 extensible error marks:** An inferred `fails` set and calls through a function type (`fails Marked`) drop the extensible mark (downgrading `BYN2412` to `BYN2410`), and `fails M1, M2` vs `fails M2, M1` intern as distinct types.


* **Recommendation:** Keep core units in `core` only (never injected into every module's exported `types` map), reject shadowing core types, sort marks in `internMarkedFunction`, and preserve extensible marks through inferred `fails` and function types.


* **Confidence:** High (90%).

### 7. [Runtime Hygiene — `todo.md`] C11 UB, fd leaks, and Windows symlink deletion

Three small `runtime/bayan-rt.c` bugs worth closing before 027 adds concurrency:

* **C11 UB on empty slices:** Passing `ptr == NULL, len == 0` to `memcpy`/`memchr`/`memmove`/`fwrite` in `bayan-rt.c` and `bynh_replace_*` is UB under C11 (and triggers UBSan / aggressive clang optimizations).


* **Child fd inheritance:** `byn_io_open` uses `fopen` without `"e"` (`O_CLOEXEC`), and Windows `CreateProcessW` uses `bInheritHandles = TRUE` without `PROC_THREAD_ATTRIBUTE_HANDLE_LIST`, leaking parent handles into children.


* **Windows symlink wipe (`Q1084`):** `Io.remove` calls `DeleteFileW`, fails on directory symlinks/junctions, and `clean`/`sweepStale` then recurses into and deletes the link target's contents.


* **Recommendation:** Guard zero-length `mem*` calls with `if (len > 0)`, add `"e"`/`O_CLOEXEC` and Windows handle lists when touching `bayan-rt.c` for `029`/`027`, and check `FILE_ATTRIBUTE_REPARSE_POINT` before recursing on Windows.


* **Confidence:** High (95%).

### 8. [Repo Hygiene] `todo.md` puts ~500 live items under `## Dropped`, and `bayan-questions.md` mixes dead 009/010 stubs with live decisions

In `todo.md`, `## Dropped` says `(nothing yet)` and is immediately followed by hundreds of live audit bugs, 020/026/028 issues, and open design items—making real bugs invisible. Meanwhile, `bayan-questions.md` still carries ~25 finished 009/010 porting notes (`Q430`–`Q720`, citing deleted C# files and temporary `struct T5`/`T7`/`T9` shims) right beside active language questions.

* **Recommendation:** Split `todo.md` cleanly into `Now` (soundness/correctness), `Later` (deferred features/perf), and actual `Dropped`, delete obsolete `csharp/`-only entries now that `csharp-final` is archived, and archive `Q430`–`Q720` out of `bayan-questions.md`.


* **Confidence:** High (95%).

---

## Quick picks on the live `bayan-questions.md` items

| Q | Topic | Recommendation | Sure? |
| --- | --- | --- | --- |
| Q60 | Taint sources | Wrap `Io.stdin` (new reads), `args`, and `Json.parse` first; don't wrap `Io.readFile` until `PathSegment` / `Dir` land

 | 85% |
| Q64 / Q68 | `take()` on structs / L006 `.copy` | Keep `take()` on `List`/`Map`/`StrBuf` + optionals; narrow L006 wording to types with `.copy`

 | 90% |
| Q69 / Q70 | `move x switch` / `when` guard mutation | Keep `(move x) switch` and keep `BYN2791` (read-only `when` guards)

 | 90% |
| Q114 / Q1289 | Writable `Span` from `let` or temp | Close Q114 (superseded by `.span`/`.mutableSpan()` + 0.4.2); keep Q1289 conservative (reject temps)

 | 95% |
| Q344 | `==` on error set with non-eq payload | Keep `BYN2208` (reject) — code-only equality would lie about payload inequality

 | 95% |
| Q371 | Unordered `HashMap` | Keep `Map` only; deterministic iteration is a superpower for self-hosting and tests

 | 95% |
| Q1160 / Q1161 | `series(by:until:)` / `Period` SQL Replaced 2026-12-26 by the owner (decision 037): `interval`. | Keep `until:` only; keep two integer columns (`months`, `days`) for Postgres

 | 85% |
| Q1272 / Q1273 | `expects` messages / `BYN6008` purity | Reword `BYN2320`/`2321` to say `expects`; schedule `BYN6008` purity check

 | 90% |
| Q1280 | Trailing comma in param lists | Allow it in the grammar—matches wrapped arguments and literals

 | 85% |
| Q1288 | Multi-module script cache | Keep conservative (recompile on local imports) unless frontend time exceeds ~100 ms

 | 85% |

---

## Nice to have

### 9. [Diagnostics — Q81] Switch "declared on line N" messages to secondary spans

`Diagnostic.Related` already exists and renders, and was held back only to keep JSON parity with C#. Now that 019b retired C#, convert those 8 binder sites (`BYN2104`, etc.) to proper secondary spans so editors and `bayan check` highlight both locations cleanly.

* **Confidence:** High (90%).

### 10. [Numerics — Q547 & `todo.md`] Fix `f64` `-2^63` edge and `foldCast` double-rounding

`i64.tryFrom(-9223372036854775808.0)` returns `null` due to `(min-1, max+1)` rounding in `f64`, and `foldCast` to `f32` double-rounds via `f64` (`Q547`). Fold both into the rev 0024 numeric-conversion pass.

* **Confidence:** High (90%).

### 11. [Tooling — `todo.md`] Fix `bayan doctor` / `--emit-c` stray `a.o` and `--color auto` `isatty`

New users told to run `bayan doctor` first currently get a stray `a.o` in their working directory and no terminal colour under `--color auto` unless `BAYAN_TERMINAL` is set. Adding an internal `isatty` check and probing into a temp dir fixes the first-5-minutes impression.

* **Confidence:** High (90%).

---

## The three changes I would make first (from these two files)

1. **Fix `General` scope-exit drops for `List`/`Map`/`StrBuf` (`Q1229`) and close the `never … fails` (`Q1287`) + `Arena`/span region UAF holes.** Those are real leaks and memory-safety bugs in safe Bayān today.


2. **Fix the 6 T40 eval-writer papercuts (`Map.slot` for `List`, `public const`, `??` precedence, `at .field` formatter bug, `f64` rounding, `028` core-unit leakage).** They are small, self-contained fixes that immediately make writing real Bayān code feel twice as smooth.


3. **Fix `020`'s repeated 133 s key recomputation (compute once per run, hash in-process) and clean up `todo.md` (`## Dropped`) + `bayan-questions.md` (`Q430`–`Q720`)** so live soundness bugs stop getting buried under archived C#-port notes.