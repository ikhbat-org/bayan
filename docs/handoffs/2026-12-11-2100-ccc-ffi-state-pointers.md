# Brief (ccc): design doc — program-level state, C struct pointers, output at C exit (Lawh callbacks probe)
Status: open
Release: unscheduled (design only; the owner decides before any build)
Sources: `docs/bayan-spec.md` §4 (references), §12 (modules), §18 (FFI, Q1341 nullable pointers), `docs/design/2026-12-10-stored-callbacks-options.md`, `docs/bayan-questions.md`

**Branch:** `docs/ffi-state-pointers`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

Written 2026-12-11 by the main session. It reads only what you push: push after every step.

## Goal

Lawh (a native UI library in Bayān) ran C callbacks against AppKit on bayan dev 18105cdc84. Everything worked. It also found
three gaps that are language-design questions for the owner, not bugs to fix. Write one design doc,
`docs/design/2026-12-11-ffi-state-and-pointers.md`, that gives the owner options for each, with Bayān examples and the
conservative option marked. Do not change `src/`.

1. **Program-level mutable state.** Module-level `var`, `let` of a non-constant value and `Atomic` give BYN2001; `static var`
   in a struct gives BYN1004. A C callback (an `@exportC` function, capturing nothing) has nowhere to keep state except a
   C-side slot (ObjC associated objects, a `void*` user-data argument). Lawh's repros: `global-var`, `global-let`,
   `global-atomic`, `global-struct-static`, `heap-state` (text below). Cover: what the spec says today and why
   (effects, `uses` clauses, sendable/thread rules in spec 027), options such as (a) none, keep user-data pointers;
   (b) module `var` behind an effect (`uses global`?) or only in `unsafe`; (c) `Atomic`/`Mutex` module constants only
   (initialised once, thread-safe); (d) a typed user-data box: a `@cLayout`-free handle that turns an owned Bayān value into
   `c_void*` and back (`Box.leak(v) -> c_void*`, `Box<T>.from(p)`). Say which fits spec 027's sendable rules.
2. **Reading and writing through a C pointer to a `@cLayout` struct; address-of.** `p.field` on `NSRange*` is BYN2003,
   `*p = v` BYN2212; `ref` across C is BYN2881, so a Bayān local cannot be handed to C as `T*`. AppKit's
   `firstRectForCharacterRange:actualRange:` must write through `NSRangePointer`. Options such as (a) `unsafe` deref
   (`unsafe { p.value = r }`, `p.value` read) on `T*` of a `@cLayout`/C type; (b) `out T` parameters in extern and callback
   signatures mapped to `T*`; (c) a `C.addressOf(ref x)` inside `unsafe` scoped to the call. Note the NULL rule
   (Q1341: `T*?` must be narrowed first).
3. **Output lost at C `exit()`.** `print` output vanishes when C code calls `exit()` (AppKit's terminate), even after
   `fflush(NULL)`. Find out why from `runtime/bayan-rt.c` (Bayān's own stdout buffer?) and say whether this is a bug
   (then it is a `work/todo.md` line with the cause, not an owner question) or a design choice (an `atexit` flush? a
   documented `stdout.flush()`?).

Also: Lawh's probe worker reported "no try/catch on this dev build (used `T? ?? panic`)". Check the spec's error model
(`fails`, `try`) against the compiler in one paragraph and say whether that report is right.

## How
1. Read `AGENTS.md`, the spec sections above, `docs/design/2026-12-10-stored-callbacks-options.md` (the format to follow:
   options table, examples, conservative pick) and spec 027's sendable rules.
2. Check each "today" claim by building the compiler (`bash scripts/bootstrap-build.sh`) and checking small programs in
   `tmp/`; quote the real diagnostic. Never guess a code or message.
3. Each option: a Bayān example (type-first locals: `let Grams w = ...` is the new normal form on `feat/l22-land`; use
   whichever form `dev` accepts and say so), what it costs, what it forecloses, which existing rule it touches.
4. New questions go into `docs/bayan-questions.md` only if the doc cannot hold them; use the next free number after the
   highest on `dev` plus 10 (other branches are taking the next ones), and say so in the report.
5. `bash scripts/docs/check.sh` must exit 0. Progress log entry. Commit (`docs:` prefix, no AI attribution), push.

## Lawh's repro sources (copied verbatim, `lawh/tmp/callbacks-probe/breaks/`)
See the files attached below this brief in `docs/handoffs/assets/2026-12-11-lawh-breaks/` (copied by the main session).

## Report (last message)
The doc path, one line per gap with the conservative option, the stdout cause, the try/catch answer, anything unverified.
