# Design review 4: Appendix A audit and remaining deltas (Neon)
Status: received (gemini-web Neon, 2026-12-04); items await the owner's approval
Release: unscheduled
Sources: reviews 1–3; spec Appendix A

Acknowledged — Claude taking `027` arena streaming (#1) and the unified `027`/`029` child table (#5) leaves the Appendix A audit, a small set of cross-document deltas, and an updated top-three list below. (Note: `L062` was not in the upload batch, so `L062` was checked against `027-spec.md`'s law candidate only.)

---

## Appendix A audit of the 17 Turn-1 items (and Turn-2 language items)

None of the **17 Turn-1 items** directly contradicts a settled Appendix A decision, with one soft border and four Turn-2 items that explicitly challenge Appendix A entries:

* **Turn-1 #8 (line-sensitive `spawn`):** Soft tension with Appendix A's waqf newline rules (`return`, `break`, `continue`, `fail` take their operand on the same line). Keep the same-line rule if you want strict waqf uniformity, and keep only the recommendation to add a teaching diagnostic for `spawn { ... }`.


* **Turn-1 #1–#7 and #9–#17:** All clear of Appendix A. In particular, #2 (`Fiber.checkCanceled()` → `uses suspend`) uses the existing closed effect list, #6 (colorless `Io.stdin`) upholds Appendix A's `scope`/`spawn` colorless-fiber entry, and #14 (lint/note on `defer failing (e)`) leaves `027` D3 intact.


* **Turn-2 #1 (mandatory argument particles, BYN5006) — challenges Appendix A:** *"Argument particles `from to until through at by for as`; a particle appears at most once per signature (§10)"*. Real defect: the spec itself breaks this rule (`readLine(max:)`, `Channel.open(capacity:)`, `Date(year:month:day:)`, `Time(hour:minute:)`, `bulkCopy`) and the self-hosted parser port had to twist helpers into `ref this` methods to satisfy it.


* **Turn-2 #5 (type-first declarations vs name-first locals) — touches Appendix A:** *"names before types in local bindings, types before names in fields, parameters, returns and payloads"*. Keep Appendix A if you prefer, and fix only the two real spec inconsistencies: §11 (`const i32 N` vs `const N: i32`) and typed lambda parameters (`Token t =>` vs `for x: Token`).


* **Turn-2 #7 (`try` lowest precedence) — challenges Appendix A:** *"`try` covers the whole expression to its right (§8)"*. Real defect: everyday expressions like `assert try parse("42") == 42` and `try a() + try b()` fail to compile without extra parentheses.


* **Turn-2 #8 (`BYN5001` / `BYN5014` English POS rules on all code) — challenges Appendix A:** *"BYN50xx rules cover all code, BYN51xx the public API; domain words go in `grammar` (§5.2, §19.2)"*. Real defect: already corroborated by `todo.md`'s revision-0023 naming review note, which flags `BYN5001` as failing the mechanical test (`read`, `set`, `split`) and recommends demoting it to `BYN51xx`.



---

## Remaining deltas across the full doc set

All earlier Must fix / Should improve / Nice to have items from Turns 2 and 3 stand; only the three additional cross-doc findings below are new.

### Must fix

#### 1. [Spec §7.7 / §14 / §21.5 vs Appendix A] `provide allocator:` is a live synonym for `provide alloc:`

Appendix A bans synonyms ("One spelling per construct: synonyms are banned"), yet `bayan-spec.md` §7.7 writes `provide allocator: arena`, §14 says "only `alloc` and `allocator`", §21.5 rewrites `context (allocator: a)` to `provide allocator: a`, and `todo.md` A32 says `allocator:` should be an input form rewriting to `alloc:`.

```csharp
// Spec §7.7 & §21.5 today (conflicts with §14's `alloc` handler name and todo A32):
provide allocator: arena { … }
// Canonical under §14:
provide alloc: arena { … }

```

* **Recommendation:** Pick `provide alloc:` as the single canonical spelling across §7.7, §14, and §21.5, and make `provide allocator:` an input form with a fix-it (closing `todo.md` A32).


* **Confidence:** High (95%).

### Should improve

#### 2. [Spec §14 vs `todo.md` T40g] Clarify effect polymorphism when a function-typed parameter declares `uses`

In `todo.md` (T40g), passing a function matching `i64 -> i64 uses console` into a `public` function with no `uses` clause compiled without error, because §14 only specifies polymorphism for parameters with *no* `uses` clause and stays silent on parameters that *declare* a `uses` bound.

* **Recommendation:** State explicitly in §14 that a parameter with a declared `uses E` bound is *not* effect-polymorphic — calling it inside the callee requires the callee itself to declare `uses E` (just like calling a stored function local).


* **Confidence:** High (90%).

### Nice to have

#### 3. [Spec §7.2 / Appendix B vs `todo.md`] Align `if let` status across spec and backlog

`bayan-spec.md` §7.2 and Appendix B still mark `if let` as deferred, while `todo.md` records that you already approved queueing it on 2026-11-15 to cover ~240 `is { } k` sites.

* **Recommendation:** Move `if let` out of Appendix B into the active post-0.4 ergonomics queue alongside `public const` and `Map.slot` for `List`.


* **Confidence:** High (95%).

---

## The three changes I would make first (updated across all files)

With Claude already taking `027` arena streaming (#1) and the unified `027`/`029` child table (#5):

1. **Fix safe-language memory leaks and soundness holes first: `Q1229` (`General` scope-exit drops for `List`/`Map`/`StrBuf`), `Q1287` (`never … fails` undefined return / missed `BYN2781`), and the open `Arena`/span region UAF probes in `todo.md`.** A `for` loop allocating a `List` currently peaks at 1.24 GB on Linux over 100 iterations, and safe code has known UAF paths — fixing these before `027` adds long-lived concurrent fibers avoids compounding leaks and memory bugs across the whole runtime.


2. **Eliminate `mayCancel` from `027` (make `Fiber.checkCanceled()` `uses suspend` + add pure `Fiber.isCanceled()`), lock down `CancelSource` as `unique` + `share()` over an atomic RC cell, and amend `L061`/`L064`/`L065` before emitter tasks T54+ land.** This avoids whole-program indirect-call ABI pollution, reconciles the 2026-12-02 spec/plan drift, and ensures the concurrency laws are actually provable.


3. **Fix `020`'s key overhead and counterproductive rules (compute key once per run, hash in-process, per-unit R10 admission, stop wiping `BAYAN_CACHE` on `on` misses, un-defer T2 parallel prebuild) and sequence `029` → `027` Phase 1 ahead of `sabk`.** Right now `020` spends 5m45s hashing on a 6m run and wipes compiled binaries on every miss, while pausing `sabk` until 0.5.0 keeps your focus on shipping a fast, sound, concurrent 0.5.0 for Rein.