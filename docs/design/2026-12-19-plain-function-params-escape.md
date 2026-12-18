# Can a callee keep a plain function parameter? (2026-12-19)

Snapshot: 2026-12-19, the question as put to the owner.

Status: **open for the owner.** Option A is in force, and its soundness fix is being built (worker lead-api-tnxb).
Reviewed by Neon on 2026-12-19.

## Background

A plain (non-`dyn`) function value in Bayān borrows the frame that made it. It is a code pointer plus an environment
pointer, and the environment lives in that frame (spec §3.16 *Lifetime*). `dyn` function values are the owned form,
the one that can be stored.

Lawh asked for nested UI builders to compile:

```bayan
struct Ui {
    List<string> lines
    void text(ref this, string s) { this.lines.append(s) }
    void column(ref this, by ((ref Ui) -> void) body) { body(ref this) }
}

for name in names {
    ui.column(by: (ref u) => u.text(name))      // was BYN3002, now accepted
}
```

These calls used to fail with BYN3002. The compiler assumed that the lambda's environment could flow into `this`, so
it might outlive the loop iteration. The 0.5.8 change (Q367 (e), `src/semantics/region2.byn` `t41Stores`) says
instead: a plain function argument's environment does **not** flow into `this` or into a `ref`/`out` argument,
unless that argument can itself hold a function.

## The case you were asked about

A callee *can* keep a plain function parameter. It does so by assigning it to a function-typed `out` (or `ref`)
argument:

```bayan
void keep(by (() -> void) g, to out (() -> void) h) { h = g }

var (() -> void) h = nothing
for i in 0..2 {
    let n = $"{i}"
    keep(by: () => print(n), to: out h)   // BYN3002 today: h would point at a dead iteration's `n`
}
h()
```

## What Neon found: the rule in 0.5.8 has holes

Since Callbacks task 1, a plain function type is also allowed in a **struct field**, in a **`List<F>`** and in an
**array `F[N]`**. The new rule strips the environment whenever the target or the result is not *directly* a function
type. That lets three callees keep a capturing lambda past its frame, a use-after-free:

```bayan
struct Row { (() -> void) f }
void stash(ref Row r, by (() -> void) g) { r.f = g }              // kept through a ref struct
void add(ref List<() -> void> xs, by (() -> void) g) { xs.append(g) }   // kept through a ref list
Row wrap(by (() -> void) g) => Row { f: g }                          // kept through the result
```

Each of these, called in a loop with `() => print(n)` and kept outside the loop, is accepted today on `stage/058`.
It must be refused. This has not reached dev or any release: it is only on `stage/058`, which lands through the
queue. It will not land before the fix.

## Options

| | Rule | Example | Cost and effect |
|---|---|---|---|
| **A** (in force, plus the fix) | A callee may keep a plain function parameter in anything that can hold a function. The **call site** checks it: the environment flows into a target or result whose type can hold a function (`t41HoldsFunction`). | `keep(by: () => print(n), to: out h)` is BYN3002 at the call; `keep(by: nothing, to: out h)` is fine. | About 10 lines. No breakage: `lib/` and `src/` have no function-typed `ref`/`out` parameters. **Catch:** if Lawh's `Ui` also holds `List<dyn (() -> void)> handlers`, `Ui` "can hold a function", and `ui.column(by: …)` in a loop is refused again. |
| **B** | Plain function parameters **never escape**. Storing one anywhere (`ref`/`out`, field, list, array, `move` capture) is an error **in the callee**. To keep a function, take `dyn`. | `void keep(by (() -> void) g, to out (() -> void) h) { h = g }` gets an error in `keep`, with "take `move dyn (() -> void)`". | Medium: one callee check. No breakage found in `lib/` and `src/`. Call sites then never need the conservative assumption, so Lawh's `Ui` works even with stored `dyn` handlers. A table of named functions has to be built from a field, not from a parameter. |
| **C** | Swift-style `escaping` marker: parameters are non-escaping by default (as in B), and `by escaping (() -> void) g` may be kept and is checked at the call site (as in A). | `void keep(by escaping (() -> void) g, to out (() -> void) h)` | High: grammar, parser, formatter, type equality, spec and docs. Nothing in our code needs it today. |
| **D** | Undo the stored plain function types from Callbacks task 1: only `dyn F` may be stored in fields, lists and arrays. | `struct Row { dyn (() -> void) f }` | High. It reverses an owner decision (2026-12-10) and breaks `callbacks-023`. |

## Recommendations

- **Neon:** A now, with the fix, since it is required for soundness either way. Move to **B** if Lawh's real `Ui`
  (stored `dyn` handlers *and* nested builders) is refused under A. C is not worth the syntax while nothing needs it.
- **Mine:** **B**, decided now rather than later.
  - It is the rule the spec sentence already states ("the callee cannot keep a plain function parameter"), so the
    language matches its own description.
  - It is the simplest mental model: plain means borrowed for the call, and `dyn` means kept.
  - It makes Lawh's builders work whatever `Ui` stores.
  - The error appears where the mistake is, in the callee, rather than at every call site.
  - The cost is one check, and our code has nothing to migrate.
- Until you decide: A with the fix (sound and conservative). If `Ui` shapes are refused, the worker records it in
  the run case and as a question.

## Tests that pin it

- `diag/` cases for `stash`, `add` and `wrap`, each in a loop: refused.
- `diag/`: `keep` into `out` in a loop. Refused, with BYN3002 under A or a callee error under B.
- `run/`: a `Ui` with `List<dyn (() -> i64)> handlers` plus `ui.column(by: (ref u) => u.text(n))` in a loop.
- `run/`: a named function or a capture-free lambda passed to `stash` or `keep`. Accepted under A; under B, `stash`
  itself is refused, so this case becomes a `dyn` one.

## Outcome of the fix (lead-api-tnxb, merged into `stage/058` as a085a3de43, 02:10)

Option A with the soundness fix is in force:
- **Holes closed.** `stash` into a `ref Row` field, `append` into a `ref List<F>`, and `wrap` returning a `Row` are
  each BYN3223 when called in a loop with a capturing lambda. A second hole is closed too: a builder lambda that
  captures a capturing `g` and stores it was accepted and is now BYN3223.
- **Lawh's `Ui` shape compiles.** That is `List<dyn (() -> i64)> handlers`, plus `ui.column(by: (ref u) => u.text(n))`
  and a forwarding `section(…)` in a loop (`run/lambda-builder-ref-this-loop`). The refinement: when the callee only
  calls the parameter (`body(ref this)`), the caller drops only the environment of the lambda written in place.
- **Cost (a narrowing).** A lambda first held in a local and then passed (`let f = …; ui.column(by: f)`) no longer
  gets this relief. Option B would remove that limitation, because the callee could never keep the parameter.
- Follow-up: the §3.16 *Placement* sentence ("a field or list of a function type is BYN2822") is stale since
  Callbacks task 1, and needs rewording.
