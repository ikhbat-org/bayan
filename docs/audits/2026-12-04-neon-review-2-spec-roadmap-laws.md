# Design review 2: spec, milestones, roadmap, std API shape, laws (Neon)
Status: received (gemini-web Neon, 2026-12-04); items await the owner's approval
Release: unscheduled
Sources: `docs/bayan-spec.md`, `docs/bayan-milestones.md`, `docs/bayan-roadmap.md`, `docs/handoffs/2026-12-04-std-api-shape.md`, L059–L061, L063–L065

Got all 10 files (`bayan-spec.md`, `bayan-milestones.md`, `bayan-roadmap.md`, `2026-12-04-std-api-shape.md`, and laws `L059`–`L061`, `L063`–`L065`). (`L062`, `laws/README.md`, `bayan-questions.md`, `CHANGELOG.md`, and `work/todo.md` were not in this batch.)

Below is the review of **Language Design (ranked by user pain)**, **Laws L059–L065**, **2026-12-04 std API shape**, and **Roadmap**, respecting Appendix A unless a real defect is identified.

---

## Must fix

### 1. [Language Design — Appendix A defect] Mandatory argument particles break on ordinary APIs — including the spec's own

Appendix A entry: "Argument particles `from to until through at by for as`; a particle appears at most once per signature".

Requiring every parameter after the first to use one of 8 English prepositions (BYN5004/5006/5008) forces unnatural names on everyday multi-argument functions (`connect(host, port)`, `lerp(a, b, t)`, `createUser(email, password)`). Your own parser port had to contort helpers into `ref this` methods to dodge it, and `bayan-spec.md` itself breaks the rule in `readLine(max:)`, `Channel.open(capacity:)`, `Date(year:month:day:)`, `Time(hour:minute:)`, and `bulkCopy(ref this, rows, ignoreConstraints)`.

```csharp
// Today: impossible to write cleanly without inventing a bogus preposition
// or wrapping parameters in a one-off struct.
void connect(string host, u16 port)              // BYN5006: missing particle
string readLine(ref this, max: i64 limit)        // spec §13.7 uses a required label `max:`, not a particle

```

* **Recommendation:** Keep the 8 particles as the idiomatic choice where a preposition fits, but allow any required parameter after the first to be passed by its parameter name (`connect(host, port: 443)`, `readLine(max: 4096)`). Make BYN5006 require *either* a particle *or* a named label at the call site, not one of 8 fixed words.
* **Confidence:** High (95%).

### 2. [Language Design — Memory / Regions] `StrBuf.finish()` borrowing its buffer + no `borrows none` causes constant borrow workarounds

In §3.5 and §9.4, `buf.finish()` returns a **borrow** of the local `StrBuf` (just like `buf.view`), and any function returning a `string` that takes a borrowed argument is assumed to borrow that argument. Across your own lexer, parser, and semantics ports, this forced repeated `$"{...}"` copy workarounds just to return freshly built strings from helpers.

```csharp
string decodeEscapes(ReadOnlySpan<u8> raw) uses alloc {
    var buf = StrBuf(capacity: raw.length)
    // ... append decoded bytes ...
    return buf.finish()   // BYN3003: borrows local `buf`!
}
// Even if you fix that, callers see the returned `string` as borrowing `raw` (BYN3004 in loops).

```

* **Recommendation:**
1. Make `buf.finish(move this)` consume `StrBuf` and return a detached `string` owned by `context.allocator` (no extra copy in arenas; `buf.view` stays the non-consuming borrow).
2. Add `borrows none` (or infer no-borrow when a function allocates a fresh return) so functions taking `ReadOnlySpan<u8>` or `string` do not falsely pin their caller's buffer.


* **Confidence:** High (95%).

### 3. [Language Design — Consistency] `bayan-spec.md` contradicts itself on 5 concrete language rules

These are direct internal bugs in `bayan-spec.md` that will trip both users and compiler writers:

* **§11 const generic syntax:** Line 1 writes `struct Ring<T, const i32 N>` (type-first) while the constraint table 5 lines below writes `const N: i32` (name-first).


* **§4.1 vs §8/§14 `private` on module functions:** §4.1 defines `private` strictly as "visible to the declaring type" (not file-private) and unmarked as "module (directory)", yet §8 and §14 rely on "private functions" inferring error sets and effects — leaving unclear whether module-visible functions infer or whether `private` is allowed at module scope.


* **§3.3 vs §19.1 `core` shadowing:** §3.3 says a user type named `Symbol` does *not* replace the built-in, while §19.1's bare-type lookup order puts step 2 (`own module`) *above* step 3 (`core`).


* **§21.5 BYN1061 vs `027` signatures:** BYN1061 rejects writing a plain `this` receiver without a state, yet `027-plan.md` writes `cancel(this)` and `share(this)`.


* **Intro & §25 C# compatibility claim:** Page 1 and §25 claim "A zero-allocation subset of C# is valid Bayan", which is false: `;`, `if (x)`, `T x = ...` locals, `(T)x` casts, `x == null`, `/* */`, and `AsSpan()` are all compile errors today.


* **Recommendation:** Fix all five in one spec cleanup revision: pick `const i32 N` (matching declarations) or `const N: i32`, define `private` on module-level items as file-private (and say "non-public functions infer" in §8/§14), forbid shadowing `core` types in §19.1, drop `this` from `cancel()`/`share()`, and reword §25 to "Zero-allocation C# maps 1:1 to Bayān; `bayan format` rewrites C# input forms automatically."
* **Confidence:** High (98%).

### 4. [Laws L061, L064, L065] Three proposed laws are wrong, incomplete, or untestable as written

Now that the exact law files are here:

* **L061 (`061-child-process-never-survives-its-owner.md`):** Too strong and internally inconsistent. It demands "every live child's process tree is gone before the process exits" for "every process abort", which is impossible on POSIX under kernel OOM/`SIGKILL` or stack-overflow `SIGSEGV`, and contradicts `byn_kill_all_children()` sending `SIGKILL` without waiting. Narrow to Bayān-handled aborts (`panic`, allocator OOM) and split drop semantics (kill + bounded wait) from abort semantics (signal sent before `abort()`).


* **L064 (`064-no-os-lock-across-a-suspend-point.md`):** Enumerates only 5 suspend points and misses `scope` exit, `Io.start`, `Child` drop, `Io.stdin.read*`, `spawn` under `limit:`, `AsyncMutex.lock`, and **any call to a `suspend` function (declared or inferred)**. Also its counterexample uses non-Bayān syntax (`Mutex<i64>.new(0)` and free `unlock(move g)` instead of `Mutex<i64>(0)` and `g.unlock()`). Rewrite the statement around the `suspend` effect generally, and fix the counterexample.


* **L065 (`065-fiber-stays-on-its-worker.md`):** Bundles a hard invariant ("a fiber resumes on the worker that started it") with a racy scheduling heuristic ("new work goes to the least-loaded worker"). Cut the load-balancing clause from L065 so it stays a clean, deterministic invariant.


* **Recommendation:** Amend L061, L064, and L065 before enacting, fill in the blank `scope:` headers (and add `src/emitter/` to L059 and L060), and add two missing laws: **no child-arena escape** (tested via arena poison-on-free) and **cancel runs `defer`/`defer canceling` and skips `defer failing (e)**`.


* **Confidence:** High (95%).

---

## Should improve

### 5. [Language Design — Appendix A defect] Two opposite type-position orders + `:` overloaded 4 ways

Appendix A entry: "names before types in local bindings, types before names in fields, parameters, returns and payloads".

Switching between `let w: Grams = 0g` / `for x: Token in xs` (name-first) and `Grams weight(Order order)` / `Token t => ...` (type-first) is the first surprise every newcomer hits — and `:` simultaneously means type annotation (`let x: i32`), field value (`{ x: 1 }`), call label (`from: a`), and generic bound (`where T : I`). Even §11 slipped up on it.

```csharp
i64 total(List<Item> items) {       // type-first
    var sum: i64 = 0                // name-first
    for item: Item in items {       // name-first
        let price = apply(item, by: Item x => x.cents)   // type-first again!
        sum += price
    }
    return sum
}

```

* **Recommendation:** If keeping Appendix A, at least fix typed lambda params to `x: Item => ...` (they are local bindings, just like `for`) and fix §11 to one form (`const i32 N`). If you are ever willing to revisit this before 1.0, uniform `name: Type` everywhere (or C#-uniform `let i64 sum = 0`) eliminates a permanent cognitive split.
* **Confidence:** High (85%).

### 6. [Language Design — Numerics] Float-to-int saturates and turns `NaN` into `0`, while every other narrowing traps

In §6.2, every integer and `dec` narrowing conversion (`i32(bigI64)`, `u8(negI32)`, `i32(bigDec)`) traps on out-of-range in every build mode, **except** float-to-integer (`i32(f64)`), which silently saturates and maps `NaN` to `0`. That breaks Principle 4 (predictability) and Principle 9 (checks stay on), silently masking `NaN` bugs.

```csharp
let x = i32(0.0 / 0.0)    // silently becomes 0!
let y = i32(1e30)         // silently becomes 2147483647!
let z = i32(10_000_000_000i64)  // traps

```

* **Recommendation:** Since rev 0024 isn't implemented yet, make `i32(x)` from float trap on `NaN`/out-of-range just like every other narrowing conversion (and offer an explicit saturating form like `i32.saturatingFrom(x)` if needed).


* **Confidence:** High (90%).

### 7. [Language Design — Error Handling — Appendix A note] `try` lowest precedence breaks common `assert` and `if` expressions

Appendix A entry: "`try` covers the whole expression to its right".

Because `try` binds looser than `==`, `+`, and `&&`, the two most natural expressions users write fail to compile:

```csharp
assert try parse("42") == 42          // parses as `try (parse("42") == 42)` -> compile error!
let total = try a() + try b()         // parses as `try (a() + try b())` -> compile error!
// Forced spelling:
assert (try parse("42")) == 42

```

* **Recommendation:** At minimum, verify BYN1054's fix-it inserts parentheses cleanly around the `try` call in `assert try f() == x`. Better (if you ever revisit the Appendix A entry): let `try` bind tighter than comparison/boolean operators (`==`, `!=`, `&&`, `||`) while staying looser than `.` and `[]` (or keep it prefix-unary like Swift/Zig where `try a() + try b()` just works).
* **Confidence:** Medium-High (80%).

### 8. [Language Design — Grammar Checker] English POS rules (`BYN5001`, `BYN5014`) hurt scripts, private code, and non-English names

§2.1 explicitly allows Arabic and Unicode identifiers, and scripts have no `package.byn` — yet §5.2 enforces `BYN50xx` morphological rules (like `-ed` never taking `ref this`, BYN5001) on *all* code and warns via `BYN5014` on any word not in `package.byn`'s English `grammar` dictionary. False positives on English roots (`seed`, `feed`, `embed`, `need`) and friction in standalone scripts will frustrate new users.

* **Recommendation:** Restrict `BYN5014` and strict `-ed` checks to `public` declarations in packages (never in scripts or private helpers), and explicitly document that non-ASCII identifiers bypass English POS classification.
* **Confidence:** High (85%).

### 9. [Modules & 2026-12-04 std API shape] Bare imported types (`§19.1`) work well, with two edge cases to tighten

The 2026-12-04 decision (`import std.regex` bringing `Regex` into bare scope while functions stay prefixed like `fs.glob`) is a clean fix for `regex.Regex.parse`, largely because Bayān's strict casing (`PascalCase` types vs `camelCase` modules) prevents `regex` and `Regex` from ever colliding. Two sharp edges remain:

* **Silent shadowing inside multi-file modules:** Because step 2 (`own module`) beats step 4 (`plain imports`), adding a helper `struct Match` in `fileB.byn` silently hijacks `Match` from `import std.regex` in `fileA.byn` with no diagnostic. Emit a warning/error when a module-local type shadows a bare-imported type used bare in the same file.


* **`import std.time as t` vs unit suffixes:** Clarify in §19.1 / §3.4 whether `import std.time as t` suppresses calendar unit suffixes (`1d`, `1mo`) or only bare type names (`Days`, `Months`).


* **Namespace structs:** `2026-12-04-std-api-shape.md` shows `Json`, `Base64`, and `Glob` are empty field-less structs. That reads great with bare types (`Json.parse`, `Base64.encode`) — just make sure users cannot accidentally instantiate `Json {}` or pass a `Json` value around (mark namespace types `@noDefault` or `private` constructor).


* **Confidence:** High (90%).

### 10. [Laws L063] Broaden L063 beyond "parent local" and "sibling"

`063-sibling-borrows-are-exclusive.md` only states "a parent local" in its Statement and calls the law "Sibling borrows". Expand the statement to cover `ref` parameters, method receivers (`spawn obj.mutate()`), struct fields, and mutable `Span<T>`, and rename it to **Concurrent borrows are exclusive** (covering parent+child and sibling+sibling equally).

* **Confidence:** High (90%).

### 11. [Roadmap] Reconcile stale roadmap state, pause `sabk` until 0.5.0, and split `dec` from rev 0024

`bayan-roadmap.md` (dated 2026-12-02) still lists 0.4.2 and Spec 019 in "Next releases", says Spec 020 has "0 of 31 tasks ticked", says Concurrency is still a placeholder, and omits 029 entirely. Beyond cleaning up the tracker, three order-of-work changes will save you months:

1. **Pause `sabk` (`--backend native`) until 0.5.0 ships.** You already have fast native builds across 6 targets via C11 + prebuilt runtime. Running `sabk` in parallel with `027` (concurrency), `023` (catch-up), and `024` (numerics) doubles backend churn before the language semantics settle.


2. **Split `dec` out of rev 0024.** Ship the numeric conversion soundness fixes (trapping narrowing, `tryFrom`, IEEE `totalOrder`) immediately, and defer 128-bit `dec` arithmetic until a real consumer needs it.


3. **Move `extern c` (023 #17) ahead of `015` tooling ports and `sabk`.** `extern c` unlocks Rein Phase 3 (libgit2/pty), `kit.tls`, and real-world adoption far more than porting the last two repo scripts (`replay`, etc.).



* **Confidence:** High (85%).

---

## Nice to have

### 12. [Language Design — Ergonomics] Field-disjoint borrows + `if let`

* **Field-disjoint borrows (§9.4 rule 5):** Tracking loans per root local rather than per field (`f(ref s.a, s.b.span)` fails BYN3005) bit your lexer port and will bite every parser/game/server struct. Moving to field-level loan tracking is a huge ergonomic win without adding lifetime annotations.


* **`if let` (Appendix B):** You already ship `while let x = expr { … }` (§7.4) and have `let x = expr ?? return` (§7.2), yet checking an optional call result without returning early forces `let x = f(); if x is not null { … }` or `if (f() is { } x)`. Adding `if let x = expr { … }` pairs cleanly with `while let`.


* **Confidence:** High (85%).

### 13. [Language Design — Roadmap Cut] Move Prose Translation (§22) explicitly to post-1.0 / `bayan-not-planned` for 0.x

§22 (`bayan format --prose` / `--from-prose`) has zero blocking consumers and high coupling to every syntax change. Marking it explicitly post-1.0 keeps the spec focused on what makes Bayān competitive with Rust/Zig/Go.

* **Confidence:** High (90%).

### 14. [Language Design — Typestate] Document why `becomes` rejects `ref` parameters (BYN7011)

§3.17 rule 11 forbids calling a `becomes` method on a `ref` parameter (BYN7011), which is sound (otherwise a callee could change a caller's static state through aliasing), but new users will immediately try writing `void payAndLog(ref Order.placed o)`. Add a one-line example in §3.17 showing the idiomatic `move Order.placed -> Order.paid` pattern.

* **Confidence:** High (85%).

---

## The three changes I would make first (across this batch)

1. **Relax the mandatory particle rule (BYN5006) to allow required named labels beside the 8 particles, and fix `StrBuf.finish(move this)` + `borrows none`.** These are the two highest-pain language design warts that already hurt your own compiler ports and contradict `bayan-spec.md`'s own stdlib signatures.


2. **Fix the 5 internal spec contradictions (§11 `const` generics, §4.1 `private` module functions, §3.3 vs §19.1 `core` shadowing, BYN1061 vs `this`, §25 C# claim) and rewrite L061, L064, L065 before enacting them.** Clean invariants and a self-consistent spec prevent wasted implementation and golden churn.


3. **Update `bayan-roadmap.md` to actual `dev` state, pause `sabk` until 0.5.0 lands, and sequence work as `029` (parallel tests + signals) → `027` Phase 1 (concurrency for Rein) → `023` #17 (`extern c`).** That gets Bayān to a real, fast, concurrent 0.5.0 without splitting effort across two backends.