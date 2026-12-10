# Brief (ccc): design doc, `dyn (A -> B)` closures as sugar on `Owned<dyn I>`

Status: done (`docs/design/2026-12-10-closures-on-owned-dyn.md`)
Release: unscheduled (design only; no code)
Sources: docs/design/2026-12-10-stored-callbacks-options.md (*Option A*, *Option B*, *Spec gaps*, *Owner decisions
(2026-12-10)*, *Spec text (owner picks, round 2)*); docs/bayan-spec.md §3.15, §3.16, §10, §16.1, §18

**Branch:** `docs/closures-design`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

The owner decided (2026-12-10) to build stored non-capturing functions (option C) and `Owned<dyn I>` (option B) now,
and to add `dyn (A -> B)` closures later as compiler sugar lowered onto B. Callbacks tasks 1–3 (stored functions,
`Owned<dyn I>` with a drop-and-size vtable and a recorded allocator, `Sender.trySend`) are merged on `dev`. This brief
writes the design for the closure layer so it can be specified and built when a consumer (Lawh's node table, Midad)
needs many one-off stateful callbacks. No compiler, runtime or test changes.

## How

1. Read `AGENTS.md`, the design doc above in full, the spec sections listed, and the merged implementation of
   `Owned<dyn I>` (`git log --oneline -S"byn_owned_new" -- src runtime`; the semantics and emitter files it touches),
   the cases `tests/cases/run/owned-dyn-*.byn`, `tests/cases/diag/owned-dyn*.byn`,
   `tests/cases/run/function-value-stored.byn`, `tests/cases/diag/function-value-stored-captures.byn`.
2. Write `docs/design/2026-12-10-closures-on-owned-dyn.md` (snapshot header like the stored-callbacks doc). Sections:
   - **Lowering.** How a `move` lambda becomes a hidden struct holding its captures plus a one-method interface impl,
     boxed as `Owned<dyn (A -> B)>`; what `dyn (A -> B)` is in the type system (an interface type, a distinct type,
     or an alias); how a call `f(x)` on it lowers; how a non-capturing function value converts to it. Show the lowered
     Bayān for two examples (a click counter, Midad's injectable clock) using the example rules in the spec
     (type-first, no `fn`).
   - **Rules to settle**, each with 2–3 options, the trade-off and a pick: mutable `move` captures of a `var` (spec
     gap 4 in the design doc); copy (closures are `unique` like handler objects, owner Q4); allocator (the closure
     records it as `Owned<T>` does); `ref`/`out` parameters in a closure's type (owner Q3 applies); errors and
     `throws` in the signature; capture of borrowed values (`string` views, `ref` locals) and the diagnostic for each;
     `suspend` closures and fibers; equality and `Debug` output.
   - **Diagnostics.** Each new error or warning with a proposed message; leave codes as `BYN????` (numbers are
     assigned at implementation; check `docs/diagnostics/` for the next free 2xxx code and name it only as a hint).
   - **Tests.** The `run/` and `diag/` cases the build will need, by name, one line each, plus a leak bound like
     `bounds/owned-dyn-no-leak`.
   - **Tasks.** Build order, each task one or two files with a done-when line.
   - **Questions for the owner.** Only choices the doc cannot settle from the decided rules, each with both options,
     an example and a pick. Plain language.
   Never contradict Appendix A of the spec or the owner decisions in the design doc; where the merged implementation
   differs from the design doc's text, follow the code and say so.
3. Add one line to `docs/bayan-questions.md` only for a spec gap the doc does not resolve. Add an entry to
   `docs/bayan-progress-log.md`. Set this brief's `Status:` to done with the doc path. Commit (conventional prefix,
   `docs:`; no AI attribution), push the branch.

## Report (last message)

The doc path, the picks per rule in one line each, the questions left for the owner, and anything in the merged
`Owned<dyn I>` code that blocks the lowering.
