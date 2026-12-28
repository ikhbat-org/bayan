# What a Bayān build guarantees

Status: current (2026-12-26, `dev` for 0.5.9); kept by hand, update it with the change that moves a claim
Release: 0.5.9 (not yet released)
Sources: `docs/bayan-spec.md` (§0 rule 9, §4.4, §9, §13, §14, §17, §18), `docs/bayan-questions.md`, `docs/memory-leaks.md`, `docs/STATUS.md`, `scripts/hardening/`, `.github/workflows/ddc.yml`, `docs/handoffs/digests/2026-12-20-0430-night-7-verifier.md`

This page says what Bayān checks, what it trusts, and what it does not claim. Each claim names where it comes from.
It is a summary: the spec is the source of truth, and an open question there overrides a sentence here.

## What a build guarantees

Checks are never a build-mode option (spec §0 rule 9, revision 0022). Outside `unsafe` and FFI, every build of a
program that compiles has these.

Checked at compile time:

- **Ownership.** A `unique` value moves with `move` and is disposed of exactly once; using a moved value is an error
  (spec §9.3; BYN3223, BYN3203).
- **Borrows and regions.** A borrow cannot be stored anywhere that outlives its region, and a value cannot be changed
  structurally while a borrow into it is alive (spec §9.4 rules 3 and 5; BYN3305, BYN3306, BYN3323). Loans are tracked
  per root local, not per field, which rejects some correct programs (Q78). Since 0.5.9 the payload of an error counts
  like that of a `union`, also when a spawned call fails its `scope` with it: 0.5.8 accepted an error with text of an
  arena that outlived the arena. Also since 0.5.9 a writable view is exclusive (BYN3327, Q1320), and changing a place
  that a name or a task still views is an error (BYN3323/3326/3324; Q1436).
- **Effects.** A function's effects are checked against its `uses` clause (spec §14; `docs/STATUS.md` row "effects").
  Only `alloc` can be provided by a handler today; the other effects are partial (`docs/STATUS.md`, "Effects").
- **Typestate.** States declared in a `states` block are checked (spec §3.17; built, `docs/STATUS.md` row "typestate").
- **Bypasses are written down.** Every bypass of a safety rule needs `because "…"` (spec §4.4; BYN8003):
  `@allow(X)`, `xUnchecked()`, `trustUnchecked()`, `unsafe because "…" { … }`. `bayan audit` lists them (spec §19.3).
- **Untrusted input.** `Untrusted<T>` cannot reach `Io.run` or `Io.runBatch` without `trust(…)` (Q60, BYN8103).

Checked at run time, in every build mode:

- **Bounds.** Every index is checked; the compiler removes only checks it proves redundant (spec §9.7).
- **Overflow.** Integer and `dec` overflow traps; `+% -% *%` wrap and `+| -| *|` saturate on purpose (spec §6.1, §17).
- **`expects`.** A violated precondition panics on every call; a constant argument that violates it is a compile error
  (spec §7.9).
- **`requires`.** A value of a type with `requires` cannot be built in an invalid state: construction fails with a
  recoverable `ValidationError<T>` (spec §7.9).
- **Process ceiling.** A program stops with a panic when its footprint passes `BAYAN_MAX_MEMORY` (4 GiB unset)
  (spec §9.9).
- **Debug builds only:** an owner table catches a second owner or a use of a moved value and panics with both
  locations (spec §9.3; Q66). Safe and fast builds compile it out.

A panic aborts the process; no scope catches it, and only `defer panicking` handlers and `Panic.handler` run
(spec §13.8, §7.6).

## Memory

- **Ownership and release.** A value is freed when its owner's scope ends, when it is moved into an owner that frees it,
  or when an owning place is assigned over (spec §9.3). Since 0.5.8 a call result or interpolation that is only read is
  released at the end of its statement, and the exceptions are explicit (`src/emitter/lowerdrop.byn`,
  `ldMarkCallOperands`; `docs/memory-leaks.md` "Leak shapes"). Since 0.5.9 so is a value that `move x` hands to a
  parameter that only borrows (Q1437).
- **The ownership verifier.** After lowering, `ldVerifyFunction` checks that every expression making an owning value is
  moved, returned, bound, stored or held by a cleanup, and stops the build with an internal error otherwise (Q1412).
  It is off by default and on in golden runs, which set `BAYAN_VERIFY_OWNERSHIP=1`; `bayan test` on test blocks runs it
  only with that variable set. Its allowlist holds only known gaps and may
  only shrink (Q1412). On its first golden run it found 6 classes of real leaks and 4 blind spots of its own
  (`docs/handoffs/digests/2026-12-20-0430-night-7-verifier.md`).
- **What still leaks by design today:**
  - A `string` does not record whether it owns its block, so strings held in a released `List`, `Map` or struct are not
    freed (Q31; `docs/memory-leaks.md` "Known gaps", spec 033 `Text` in 0.6). Two shapes are: a local `List<string>`
    given only fresh text, and (since 0.5.9) a local list of structs given only struct literals whose `string` fields
    are fresh text, when nothing copies an item or its text out (Q1400).
  - A string result that is not always fresh text (a literal, parameter, field, slice, or mixed return paths) is not
    released by its caller (Q1400).
  - A `StrBuf` whose text was viewed hands its block over and nothing frees it (spec 036 R1, Q1380).
  - A temporary passed to an `extern` function, or borrowed by a result that is stored or returned directly (Q1399).
- **Deep values are released with a bounded stack** (Q1413, 0.5.9), when the type holds itself through `List`, `Map` or
  `Owned<T>`. One that holds itself through an `Owned<dyn I>`, a `Result` or an error payload still recurses once per
  level, so about a million levels overflow an 8 MB stack.
- **Measured.** Measured 2026-12-20: 0 bytes leaked by all 19 `run/leak-shape-*` cases under LeakSanitizer (landing train 65..66 on dev 029924ce41). `scripts/hardening/leak-shape-gaps.tsv` has no
  rows, so any byte leaked by a `run/leak-shape-*` case fails `sanitize.sh --leak-shapes`.
- **The LSan ratchet.** `scripts/hardening/lsan-ratchet.tsv` records the bytes each `run/` case and runtime program leaks
  under LeakSanitizer, with no suppressions; rows only go down, and raising one is a reviewed hand edit. It holds
  165 rows today, the largest `io-run-input` at 600,015 bytes.

## What is trusted

A bug in any of these can break every guarantee above.

- **The C seed.** `bootstrap/bayan.c` is the self-hosted compiler as C (`bootstrap/README.md`). Every build of the
  compiler starts from it, and `scripts/selfhost/land.sh` regenerates it from `src/` (AGENTS.md).
- **The front end.** The compiler in `src/` does the checks above. Since 019b there is no second implementation to
  compare against: the C# compiler is frozen at the tag `csharp-final`
  (`docs/decisions/2026-11-23-011-csharp-archive.md`) and serves only as a reference to read and as the DDC input below.
- **The C compiler.** The host C11 compiler or zig builds the seed, the runtime and every program's emitted C
  (AGENTS.md).
- **The runtime.** `runtime/bayan-rt.c` and `bayan-rt.h`, copied byte for byte into `bootstrap/` (`bootstrap/README.md`).
  Allocation, fibers, I/O, child processes and signals live there.
- **libc.** The runtime calls the C library and, on Windows, the Win32 API (`runtime/libc-uses.txt` lists the names).
- **Diverse double-compiling.** The weekly `ddc` job (`.github/workflows/ddc.yml`, `scripts/ci/ddc.sh`), also required
  by every release, builds the C# compiler from `csharp-final`, builds the self-hosted compiler of that tree with it,
  and fails unless the C it emits for `src/driver` equals that tree's `bootstrap/bayan.c`; it then runs the laws in
  `scripts/ci/ddc-laws.txt` (one today, L027). It proves that the seed at `csharp-final` was not tampered with
  relative to its source. It proves nothing about today's seed, which later compilers produced from later sources, nor
  about the C compiler that both sides used.

## What is not claimed

- **No functional correctness.** `expects`, `requires` and typestate check the rules a program states; nothing proves
  that a program does what its author meant (spec §7.9).
- **Nothing inside `unsafe because` or FFI.** Raw pointers, pointer arithmetic, `bitcast` on non-plain types and
  `extern` calls need `unsafe`, where region checks do not apply and pointers may alias (spec §9.7, §9.3). C code
  reached through `extern c` (spec §18) is trusted as written.
- **No stack bound.** Deep recursion in the program can overflow the stack, and so can the release of a value nested through an `Owned<dyn I>`,
  a `Result` or an error payload (Q1413).
- **Concurrency.** Phase 1 runs all fibers on one worker thread (spec §13). In phase 2, only channels, `.compute`
  scopes and `Arc<T>` cross threads, and what crosses is checked by the derived `ISendable`/`IShareable` properties
  (spec §13.9; BYN6403, BYN6404). `@sendable because "…"` overrides the derivation. Module storage shared between
  workers, `@threadLocal`, the watchdog and the deadlock detector are not built (`docs/STATUS.md` row "scope / spawn").

## Known holes

Open questions where a check is missing or weaker than the spec, by number:

- **Q66:** the debug owner table does not track storage inside optionals, unions, arrays or collection elements.
- **Q1381 (2):** a store through a `ref` parameter, `ref this` or a mutable span is not relocated out of a fiber's
  arena; BYN6416 rejects the heap-holding cases ASan caught, and the general fix is open.
- **Q1381 (3):** an `Atomic<T>` reached through a copied loop or pattern binding lost updates; the writes are rejected
  (BYN3223) until locals holding one are bound by address.
- **Q1399:** a temporary borrowed by a result that is stored or returned directly, or passed to `extern`, leaks.
- **Q1400:** non-fresh string results and strings in containers leak (spec 033).
- **Q1380 / spec 036 R1:** a viewed `StrBuf` block is never freed.
- **Q1437:** `move x` into a parameter that only borrows is released, but a call that may keep it and `extern` stay as Q1399.
- **Q1438:** built strings of a `List<string>` that is cleared, replaced or lent to tasks leak.
- **Q1440:** a new list passed straight to a task (`spawn rl([[1]])`) leaks when the `spawn` is in a loop or another block inside
  the `scope`, or the task may keep the list or return a borrow; directly in the `scope` it is freed.
- **Q1443:** text from a builtin (`Io.readText`, `Path.combine`) held by a local, or from a function that can fail, leaks (spec 033).
- **Q1439, data race:** `xs[0]` read while a task writes `xs` through a writable view, and two tasks with writable views of the
  same plain items, are accepted, as in 0.5.8. **Across two threads too:** beside a plain task that writes `xs` through a
  writable view, a `.compute` child in a nested scope, or in a function a sibling task calls, may read `xs` (or `h.xs`) with no
  diagnostic. A store into what a task reads (`h.xs[0] = 4`) is BYN3323.
- **Q1412:** the ownership verifier is off by default outside golden runs, test blocks included; its allowlist holds known gaps.
- **Q1444 (refused although correct), lambdas:** when the program has a lambda that stores what it is passed, or text it
  builds, through what it captured (`(v) => { s[0] = v }`), a call of any function value with the same parameter types may
  run it. So a function that passes such a value text of its own arena or buffer is an error (BYN3305), even when its
  callers never pass it that lambda. Store `v.copy()` in the lambda. A lambda that stores a view it is passed in a list of
  views (`Span<ReadOnlySpan<i64>>`), or a view of one `ref` parameter in another, is an error itself.
- **Q1444 (refused although correct):** `go(k, into: held.mutableSpan(), with: b.span)` with `dyn ref IKeep k`, where `go`
  calls `k.keep(into, with: v)`, is an error (BYN3327). The method that runs is not known, so the compiler assumes it may
  store the view in `k`. Take the concrete type, or call the method directly.
- **Q1444 (refused although correct), function values under an arena:** under `provide allocator: arena`, a call of a
  function value counts as doing what any function used as a value, or any lambda, with the same parameter types does. So
  `f(ref xs)` is an error (BYN3305) when one of those stores text it builds in its parameter, even if `f` is never that
  one. Make the call outside the `provide`, call the function by its name, or give the parameters a type of their own.
- **Errors of a function value (refused although correct):** the error of a failing function value or `extern` function
  counts as borrowing every argument that can hold what the error does, and, when the callee may allocate, the allocator
  in force. So `try f(text)` with `text` of a local arena is an error (BYN3306) even if `f` fails only with literals.
  Call the function by its name, or catch the error and fail with a new one.
- **Text built for a map's key:** text built where it becomes a key (`m[$"key {i}"] = i`) is not freed with a map that a
  call returned, whether the map is bound with `let` or looped over directly (memory grows, no unsafe read): the map does
  not record which keys it owns, and a literal key must not be freed. The map's own storage is freed
  (`run/for-temp-map-released`).
- **Q1402:** `wake()` of an `Io.Hosted` host runs on the runtime's helper thread with nothing checked about what it
  touches, so a `wake()` that writes state the host thread reads is a data race; keep it to posting a wakeup.
- **Q1413 (rest):** releasing a value nested through an `Owned<dyn I>`, a `Result` or an error payload can overflow the stack.
- **`run/for-temp-list-kept-items`:** leaks 176 bytes under LeakSanitizer (`scripts/hardening/lsan-ratchet.tsv`).

## How each part is tested

`bash scripts/test.sh` runs all parts (AGENTS.md); full runs go to wp1 or wlt1, never the working machine.

- **Golden cases** (`tests/cases/<kind>/`), by file count: `diag` 3,358
  (each diagnostic has one), `emit-c` 33,867, `sem` 31,286, `run` 2,299 (each runtime feature has one), `parse` 3,168,
  `manifest` 86, `cli` 28,543, `lex` 50,276, `programs` 19, `typed` 36. The ported compiler's expected lines came from the C# compiler, never typed by hand (AGENTS.md).
- **Bayān test blocks:** `test` blocks in `.byn` sources, run by `bayan test`; the ownership verifier runs on
  them only with `BAYAN_VERIFY_OWNERSHIP=1` (Q1412).
- **CLI parity:** `scripts/parity/run.sh` per `tests/parity/cli-*` (`scripts/test.sh` header).
- **Script tests:** the `*.test.sh` beside each script.
- **Runtime C tests:** `runtime/tests/`, 141 files, with `runtime/tests/runtime-version.c` tracking each runtime version.
- **Sanitizers.** `scripts/hardening/sanitize.sh` builds the `run/` cases and runtime tests under UBSan and ASan, and
  under LeakSanitizer for the ratchet. `--leak-shapes` runs on the landing host after the golden run and is in the
  release gate (`docs/memory-leaks.md`). Recently: ASan was clean on the 30 `run/scope-*` cases after a temporary
  released inside a fiber scope garbled a child's output, and the ratchet fell for `std-regex-flags`
  (9,668 → 4,816 bytes) (verifier digest, 2026-12-20).
- **Mutation runs.** `scripts/hardening/safety-mutate.sh` breaks accepted `run/` cases (use after move, borrow escape,
  write while borrowed, effect outside `uses`, untrusted to trusted) and fails on a mutant the checker accepts; its
  recorded smoke run on `run/region-` killed 6 of 6. `bayan test --mutate` grades the tests instead.
- **Other hardening:** `fuzz.sh`, `differential.sh`, `determinism.sh` and the Fil-C build (`filc.sh`) in
  `scripts/hardening/`.
- **DDC:** weekly and per release, as above.
- **Neon reviews:** a Gemini reviewer reads design notes and branches before landing. Recently it found the Q367 (e)
  soundness gap in lambda environments held by fields and containers
  (`docs/progress-log.d/2026-12-19-lambda-kept-in-holder.md`) and reviewed each leak-gap fix of Q1399–Q1401
  (`docs/progress-log.d/2026-12-19-leak-gaps-closed.md`).
