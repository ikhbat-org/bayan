# FFI program state, C struct pointers, output at C `exit()`: design options

Snapshot: 2026-12-11; not maintained. Asked by the main session for the owner (brief
`docs/handoffs/2026-12-11-2100-ccc-ffi-state-pointers.md`). Lawh ran C callbacks against AppKit on dev 18105cdc84 and
found three gaps (its breaks (b)–(e)); its repros are in `docs/handoffs/assets/2026-12-11-lawh-breaks/`. Inputs: spec
§4.2, §8, §13.9, §13.10, §18, §18.1 and Appendix A; spec 027's phase 2 plan and tasks (P17, T263–T265, T251, T276);
`docs/design/2026-12-10-stored-callbacks-options.md` (round 1 Q5 and round 2 (e)2, (e)6); `runtime/bayan-rt.c`.
No `src/` change.

## Verdict

| Gap | Today | Conservative pick | Owner decision needed |
|---|---|---|---|
| 1. Program-level mutable state | none exists; BYN2013 + BYN2001 in the entry module, BYN2015 elsewhere | **already decided**: §4.2 (rev 0029) module `Atomic`/`Mutex`/`@threadLocal` plus §18.1's registry; build them, no new language | which to build first for Lawh P6; whether to reopen §4.2 or round 1 Q5 (not recommended) |
| 2. Through a `T*` to a `@cLayout` struct | no read, no write, no address-of; a `memcpy` workaround runs | **(a)** `p.value` as a place, in `unsafe` only, `T*?` narrowed first | yes: (a), (b) or both |
| 3. `print` lost at C `exit()` | the runtime's own 16 KiB buffer is never flushed | **bug**, not a design question: flush it from `atexit`; recorded in `work/todo.md` | no |
| try/catch report | `fails`, `try`, `catch` run | the report is half right: there is no `try { } catch { }` block, by design (§8) | no |

## How the claims were checked

Built with `bash scripts/bootstrap-build.sh` on this branch's base (e17473e828; stage 1 reports `bayan 0.5.1`). Each
probe is `tmp/probes/<name>/main.byn`, run with `bayan run main.byn` (stage 1; stage 0 gave the same output on every
probe). Local bindings are name-first on `dev` (`let w: i64`, `const limit: i64 = 5`): `let i64 w` is BYN1043 there.
The examples below use the `dev` form; `feat/l22-land` turns them type-first. Examples of proposed syntax were not
compiled; the "Today" tables were.

## 1. Program-level mutable state

### Today

| Probe | Result (stage 1, quoted) |
|---|---|
| `global-var` (Lawh) | `error BYN2013: the program has two entry points` at `var count: i64 = 0`, then `error BYN2001: `count` is not defined` in `bump` and `helper` |
| `global-let` (Lawh), `let limit: i64 = 5` | the same pair: BYN2013, BYN2001 |
| `let-nonconst`, `let limit: i64 = five()` | the same pair: BYN2013, BYN2001 |
| `global-atomic` (Lawh) | the same pair: BYN2013, BYN2001 |
| `global-struct-static` (Lawh) | `error BYN1004: expected a field, property, constructor or method, found keyword `var`` |
| `lib-var`: `var` and `let` in a non-entry module | `error BYN2015: top-level statements are allowed only in the entry module` on each |
| `threadlocal`: `@threadLocal var count: i64 = 0` | `error BYN1069: attribute `@threadLocal` is not allowed before a statement` |
| `atomic-local`: `let a = Atomic(i64(0))` inside `main` | the compiler panics: `panic: no C type for Atomic<i64>` at `emitter/cprint/common.byn:167` (todo line added) |
| `const-global`: `const limit: i64 = 5` read from a function | works, prints `5` |
| `heap-state` (Lawh): state in a `calloc`'d `@cLayout` struct | `error BYN2212: `State*` cannot be indexed`, four times; see gap 2 |
| `state-memcpy`: the same state through `memcpy` | works, prints `2` |

The brief's "module-level `var` gives BYN2001" is accurate but incomplete: in the entry module a top-level `var` or
`let` is a statement of the synthesized `main` (spec §4.2), so the program then has two entry points (BYN2013) and the
name is a local of that synthesized `main`, which no function sees (BYN2001). A file that declares `void main()` cannot
have top-level statements at all.

### What the spec says and why

- §4.2: module-level `let` must be a compile-time constant (`const` is the declared form). **A mutable module-level
  `var` must be `Atomic<T>`, `Mutex<T>` or `@threadLocal`** (rev 0029, owner-approved with spec 027 phase 2). Such a
  `var` is module storage in any module, with a constant initializer; any other top-level `var` outside the entry
  module is BYN6023. No runtime static initializers.
- Why: §13.9's sendable rules say only channels, `.compute` scopes and `Arc<T>` cross threads. A plain module `var` is
  reachable from every worker at once, which is exactly a shared mutable place with no lock. `Atomic`, `Mutex` and
  `@threadLocal` are the three shapes that are safe by construction (§13.10). Contents live in the general heap,
  never in an arena.
- Effects: `uses` (§14) has a closed list and no `global`/`state` effect; module storage is not an effect.
- Build state: none of it exists. Spec 027 T248 found "Bayān has no module-level `var` today"; the tasks are T263
  (binding), T264 (lowering), T265 (case), T276 (`Atomic` runtime), T251 (`@threadLocal`), all open.
- C callbacks with state: §18.1 (owner, 2026-12-10) puts callback state in one runtime registry. The user data C gets
  is a generation-checked key, never a Bayān pointer (round 1 Q5 (a)). Round 2 (e)2 already noted that "a mutable
  module-level `var` needs `Atomic`, `Mutex` or `@threadLocal`", and (e)6 that AppKit delegates keep the key in an
  ivar under a separate macOS spec. Rules 2, 3 and 5–17 are not built on `dev`; runtime work is on
  `feat/callbacks-registry-c`. `Owned<dyn I>` is built (`run/owned-dyn-handlers.byn`).

Lawh's need (P6, board 2026-12-11): a `drawRect:` IMP gets only `self` and must reach the app's node tree.

### Options

| Option | Fits §13.9 | Reopens a decision | Cost |
|---|---|---|---|
| (a) none: C-side slots only | yes | no | none; Lawh keeps a C-side table |
| (b) any module `var`, behind `unsafe` or an effect | no | §4.2 rev 0029, §14's closed list | semantics + a race story |
| (c) module `Atomic`/`Mutex`/`@threadLocal` (§4.2) | yes, by construction | no (already the spec) | 027 T263–T265, T276, T251 |
| (d) typed user-data box, `Box.leak(v) -> c_void*` | no (a raw pointer to a Bayān value) | round 1 Q5 (a) | small, but unsound |
| (d′) §18.1 registry key as the box | yes (rule 15, 17) | no (already the spec) | 023 callback tasks 6–8 |

**(a) None; keep C-side user data.** What runs today: an `@exportC` function reaches state only through C, and since
gap 2 blocks reading through a pointer, only via the `memcpy` workaround below (probe `state-memcpy`: two calls of
`bump` on a `calloc`'d `State`, then a read back, print `2`).

```csharp
@cLayout struct State {
    c_long count
}

extern c {
    @cName("memcpy") c_void* load(State* to, State* from, c_size n)
    @cName("memcpy") c_void* store(State* to, readonly State* from, c_size n)
}

@exportC("probe_bump") void bump(State* s) {
    var cur = [State { count: c_long(0) }]
    unsafe because "s is the calloc'd state, one State" {
        let _ = load(cur.mutableSpan().pointer, s, c_size(8))
        let next = [State { count: c_long(i64(cur[0].count) + 1) }]
        let _ = store(s, next.span.pointer, c_size(8))
    }
}
```

Costs nothing; forecloses nothing. The state can hold only C types (no `List`, no `string`), so Lawh's node tree
cannot live there: P6 stays blocked.

**(b) Any module `var`, gated by `unsafe` or a new effect.**

```csharp
var nodes: List<Node> = []                        // today BYN2013/BYN2015; under (b) legal module storage

@exportC("lawh_draw_rect") void drawRect(c_void* self, c_void* cmd, CGRect dirty) {
    unsafe because "AppKit calls this on the main thread only" {
        paint(nodes, dirty)
    }
}
```

or `void paint() uses global { … }`. Cheapest to write and to explain to a C programmer. It reopens §4.2 (rev 0029)
and adds a word to `uses`' closed list (§14). It breaks §13.9: a plain `var` is a shared mutable place that every
worker reaches, and neither `unsafe` nor an effect says which thread touches it, so the sendable check has nothing to
hold on to. It also needs a runtime initializer story for `[]` (§4.2 forbids runtime static initializers).
**Not recommended.**

**(c) Module `Atomic<T>`, `Mutex<T>`, `@threadLocal` (the spec as written).**

```csharp
@threadLocal var nodes: List<Node> = []           // one copy per worker; AppKit calls on the main thread = worker 0
var redraws: Atomic<i64> = Atomic(0)

@exportC("lawh_draw_rect") void drawRect(c_void* self, c_void* cmd, CGRect dirty) {
    let _ = redraws.add(1)
    paint(nodes, dirty)
}
```

No `unsafe`, no new rule. A C callback runs on the thread stack and cannot suspend (§18, §18.1 rule 1), so a
`@threadLocal` borrow never meets BYN6021. Costs the 027 phase 2 tasks above, about 5 worker tasks; T276 (`Atomic`)
also fixes the compiler panic on a local `Atomic`. Forecloses nothing. Its limit: a callback on a foreign thread sees
that thread's `@threadLocal` copy, which for AppKit (main thread only) does not arise. It also lets app state escape
the registry's ownership model: `nodes` lives until exit and is never handed to a handler.

**(d) A typed user-data box (`Box.leak(v) -> c_void*`, `Box<T>.from(p)`).**

```csharp
let p = Box.leak(App { nodes: [] })              // owned App moved to the heap; C gets c_void*
@exportC("lawh_draw_rect") void drawRect(c_void* self, c_void* cmd, CGRect dirty) {
    unsafe because "self's ivar holds the Box" {
        let app = Box<App>.from(ivar(self))       // trusts C to hand back the right pointer, once, alive
    }
}
```

This is round 1 Q5 (b) under another name, which the owner rejected on 2026-12-10 for (a), a key only. A raw pointer
gives no generation check (a stale pointer is a use after free), no type check (`from` trusts C), and no thread
check, so it is not sendable-sound: §13.9 counts no pointer as sendable, and nothing stops a foreign-thread C call
from using it. Choosing (d) reopens Q5.

**(d′) The registry key as the box (§18.1, decided).** The same shape as (d) with the checks built in:

```csharp
interface IDraw {
    void draw(ref this, CGRect dirty)
}

struct Canvas : IDraw {
    List<Node> nodes
    void draw(ref this, CGRect dirty) { … }
}

@exportC("lawh_draw_rect") void drawRect(c_void* self, c_void* cmd, CGRect dirty) {
    let key = viewKey(self)                       // ScopedKey<IDraw> kept in the view's ivar (round 2 (e)6)
    Callbacks.call(key, else: (), h => h.draw(dirty))
}
```

Fits §13.9: `Reserved` and `Registration<U>` are not sendable (rule 15), and every call checks generation, thread
and re-entry (rule 13). Costs 023 callback tasks 6–8 (registry runtime, key types, `Callbacks.call`), the first in
progress on `feat/callbacks-registry-c`, plus the separate macOS spec for the ivar. Forecloses nothing.

### Recommendation

Decide nothing new: (c) and (d′) are both the spec. For Lawh P6 the owner picks which to build first: (d′) matches
the decided callback model and is already in progress; (c) is smaller per task but leaves state outside the registry.
Meanwhile Lawh keeps its state C-side (a). Reject (b) and (d): each reopens a recorded decision and neither fits
§13.9.

## 2. Reading and writing through a C pointer; address-of

### Today

| Probe | Result (stage 1, quoted) |
|---|---|
| `ptr-field`: `p.location` on `NSRange*` | `error BYN2003: `location` is not a member of `NSRange*`` |
| `ptr-deref`: `*p = NSRange { … }` | `error BYN1002: expected an expression, found `*`` (a parse error, not BYN2212 as the brief has it) |
| `ptr-index`, `heap-state`: `p[0] = …`, `p[0].location` | `error BYN2212: `NSRange*` cannot be indexed` |
| `extern-ref` (Lawh): `void takeContext(ref ObserverContext ctx)` in `extern c` | `error BYN2881: `ref` cannot cross the C boundary in a parameter of `takeContext`` (help: "an extern parameter takes `out` only, for C's `T**`") |
| `extern-out-struct`: `@cName("memset") c_void* fill(out DivT d, c_int c, c_size n)` | works: C gets `DivT*`, prints `0 0` |
| `export-out`: `@exportC` with `out NSRange actual` | `error BYN2881: `out` cannot cross the C boundary in a parameter of `firstRect`` |
| `span-workaround`: write through `NSRange*?` with `memcpy` from `[r].span.pointer`, read back into `mutableSpan().pointer` | works, prints `3 4`; the `null` call writes nothing |

So: an `extern` call can already take `out T` of a `@cLayout` struct (C sees `T*`), but not `ref T`; an `@exportC`
function or a C callback type takes neither; and no Bayān code reads or writes the pointee of a `T*`. The help text of
BYN2881 ("`out` only, for C's `T**`") undersells what runs: `out DivT` is `DivT*`.

Rules touched: §18 (pointer types allowed only at the C boundary; `@exportC` refuses `out`, BYN2881; Q1341: a C NULL
into a plain `T*` traps, `T*?` arrives as `null` and must be narrowed); §18.1 rule 1 (callback parameters are C
types); §9.7 (`unsafe`); §4.4 (`because`).

The `callback-nullable-type` repro (BYN2888 on `c_void*?` in a callback type) is tracked separately as T26
(`fix-callback-nullable`), not here; option (a) and (b) assume it lands.

### Options

**(a) `p.value` as a place, in `unsafe` only.** For `T*` where `T` is a `@cLayout` struct or a C scalar, `p.value`
reads the pointee and `p.value = v` or `p.value.field = v` writes it; `readonly T*` allows reads only. `T*?` must be
narrowed first (Q1341); `p.value` on an un-narrowed `T*?` is the existing optional-member error. No arithmetic, no
indexing.

```csharp
@exportC("lawh_first_rect") CGRect firstRect(c_void* self, c_void* cmd, NSRange range, NSRange*? actual) {
    unsafe because "actual is AppKit's NSRangePointer, one NSRange or NULL" {
        if actual is not null {
            actual.value = range
        }
    }
    return rectFor(range)
}
```

`.value` matches `MutexGuard.value` and `Arc.value` (§13.10), a reference to the content. Cost: one member in
semantics (a place, only in `unsafe`, a new code otherwise), the emitter's `(*p)`, a `diag/` and a `run/` case: 1–2
worker tasks. It touches only §18's pointer bullet. Forecloses nothing; pointer arithmetic stays out. Lawh's `[0]`
spelling is rejected because indexing invites `p[1]`.

**(b) `out T` and `ref T` parameters at the C boundary, mapped to `T*`.** Extend what `extern` already does for `out`
to `ref` (read-write, for `CFRunLoopObserverContext*`), and allow both in `@exportC` signatures and callback types. The
wrapper turns C's pointer into the parameter; no `unsafe` in the body.

```csharp
extern c {
    c_void* CFRunLoopObserverCreate(c_void*? alloc, c_ulong activities, bool repeats, c_long order,
        (c_void*, c_ulong, c_void*?) -> void callout, ref ObserverContext context)
}

@exportC("lawh_first_rect") CGRect firstRect(c_void* self, c_void* cmd, NSRange range, out NSRange? actual) {
    actual = range                                // a NULL actual: the write is dropped
    return rectFor(range)
}
```

Safe code, and a C-shaped signature. Costs: lifting BYN2881 in three places; `out` in a callback type needs the
definite-assignment check for lambda bodies (round 1 Q3); a C NULL into `out T` must either trap (Q1341's rule, which
breaks AppKit's legal NULL `actualRange`) or need a new nullable form (`out T?` meaning "pointer may be NULL", not
"the value may be null"), which overloads `?`. C keeping the pointer after the call (an API that stores the context)
is undetectable, so `ref` across C stays an `unsafe` promise like every `extern` call. 2–3 worker tasks. Forecloses
nothing, but the `out T?` reading would be hard to take back.

**(c) `C.addressOf(ref x)` inside `unsafe`, valid for the call.**

```csharp
var ctx = ObserverContext { version: c_long(0), info: null }
unsafe because "CFRunLoopObserverCreate copies the context during the call" {
    let obs = CFRunLoopObserverCreate(null, c_ulong(1), true, c_long(0), onRunLoop, C.addressOf(ref ctx))
}
```

Covers the address-of half only (reading a C-owned pointee still needs (a)). The "valid for the call" rule is a new
region (§9.4) the checker must enforce on an expression that is only legal as a call argument; today
`[ctx].span.pointer` already gives the same `ObserverContext*` for the life of the array, in `unsafe` (probe
`span-workaround`). 1–2 tasks; adds a second way to get a pointer.

### Recommendation

Conservative pick: **(a)**. It is one `unsafe` primitive, it covers read, write and NULL (through `T*?`), and binding
authors wrap it once in a safe API, as §18 intends. Address-of needs nothing new: `[x].span.pointer` /
`mutableSpan().pointer` already give a `T*` in `unsafe`. (b) can come later as safe sugar over (a); decide its NULL
form then. Meanwhile Lawh uses the `memcpy` workaround (probe `span-workaround`), which runs today.

## 3. Output lost when C calls `exit()`

**Cause (read and ran).** `print` does not write to libc's `stdout`. It appends to the runtime's own buffer,
`static uint8_t byn_out_buf[1 << 14]` (`runtime/bayan-rt.c:392`), under `byn_out_lock`. That buffer is handed to
`fwrite(stdout)` only by `byn_stdout_flush` (`runtime/bayan-rt.c:430`): when it fills, before any stderr write, on a
panic or abort, and when `main` returns (the emitted `byn_stdout_flush(); return …;` of
`src/emitter/cprint/program.byn`). C `exit()` runs `atexit` handlers and flushes libc's `FILE` buffers; `fflush(NULL)`
does the same. Neither touches `byn_out_buf`, so up to 16 KiB of printed text is lost. Probe `exit-stdout` (Lawh's)
prints nothing with exit code 0; probe `exit-flush-workaround`, which declares `extern c { void byn_stdout_flush() }`
and calls it before `exit(0)`, prints `hello from stdout`.

**Bug, not a design choice.** Nothing in the spec allows `print` output to be dropped at a normal process exit; §13.10
promises only that one `print` is never split. The runtime already uses `atexit` (`byn_stats_write`,
`byn_loop_port_close`). The fix is an `atexit(byn_stdout_flush)` registered at startup, with care for one case: `exit()`
called while another worker holds `byn_out_lock` would deadlock, so the hook should try the lock and flush without it
(or skip) when it cannot take it. `_exit` and `abort` from C still lose the buffer, as for any C program's `stdio`.
No `stdout.flush()` member is needed for this. Recorded as a `work/todo.md` line, not a question. Workaround until it
lands: the `extern` declaration of `byn_stdout_flush` above (it is an internal runtime symbol, not an API).

## try/catch report

Lawh's probe worker wrote "no try/catch on this dev build (used `T? ?? panic`)". Spec §8's error model is a `fails`
clause on the function, `fail .x` to leave with an error, the prefix `try f()` to propagate, and postfix `catch`
forms at the call site (`f() catch value`, `catch return …`, `catch switch { … }`, `catch { … }`); there is no
`try { … } catch { … }` block and there never was meant to be. On `dev` this runs: probe `try-catch2` (a `fails
ProbeError` function, `(try parse(s)) * 2`, `catch -1` and `catch switch`) prints `6 -2`. So the report is right
that C#'s block form is absent and wrong that error handling is missing; `f() catch panic(…)` or
`f() catch return …` replace `?? panic`. One real lag: `return try parse(s) * 2` is still
`error BYN1054: `try` covers `parse(s) * 2`, which cannot fail` on `dev`, whereas spec §8 (revision 0028, L8,
2026-12-04) makes `try` a prefix operator over the postfix chain, so the line is legal; `feat/l22-land`'s explain page
for BYN1054 already describes the new rule, so the fix appears to land with it (read, not run on that branch).

## Questions for the owner

1. **Program state for C callbacks (gap 1).** Both answers are already in the spec. Which is built first for Lawh
   P6? (a) the §18.1 registry (023 callback tasks 6–8, in progress); (b) §4.2 module storage (027 T263–T265, T276,
   T251); (c) both in parallel. Reopening §4.2 for a plain module `var` (option (b) above) or round 1 Q5 for a raw
   user-data box (option (d)) is not recommended.
2. **Pointees at the C boundary (gap 2).** (a) `p.value` in `unsafe` (conservative); (b) `out`/`ref T` at the
   boundary mapped to `T*`, with a NULL form to choose; (c) `C.addressOf(ref x)`; or (a) now and (b) later as sugar.

No new entries were added to `docs/bayan-questions.md`; this doc holds both questions.

## Unverified

- Nothing was run on macOS or against AppKit; the pointer probes use `calloc`/`memcpy`/`memset` on Linux.
- The `try` prefix rule on `feat/l22-land` was read from its explain page, not compiled.
- Option examples (`p.value`, `out NSRange?` in `@exportC`, `C.addressOf`, `Box`, `uses global`, `Callbacks.call`)
  are proposals or unbuilt spec text and were not compiled.
