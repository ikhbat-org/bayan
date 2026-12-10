# Brief (ccc): callbacks task 5, stateless callback parameters (§18.1 rules 1, 4, 18)
Status: open
Release: unscheduled (after FFI spec 023 #17 is on dev)
Sources: docs/design/2026-12-10-stored-callbacks-options.md ("§18.1 Callbacks from C (draft)", the diagnostics table,
"Tasks for 023, in build order" item 5); ~/Developer/ikhbat.org/coordination.md Open line "lawh → bayan: answer to the
draw-callback question" (the acceptance case)

**Branch:** `feat/callbacks-stateless`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

Written 2026-12-11 by the main session. The main session cannot see your screen; it reads only what you push. Push
after every step.

## Goal

Tasks 1–3 (stored non-capturing function values, `Owned<dyn I>`, `trySend`), task 4 (FFI base) and task 6 (registry
runtime in C) are on `dev`. Build task 5: a function type may be the type of an `extern c` parameter (rule 1), it is a
plain C function pointer with nothing registered (rule 4), plus rule 18 as the design doc states it.

- The emitter passes a named function or a non-capturing lambda as a C function pointer of the matching C type.
- Diagnostics from the design doc's table: `externCallbackType` (a function type in an `extern` signature uses a
  non-C type, `fails` or `suspend`) and `externCallbackCaptures` (a capturing lambda passed to an `extern` function;
  help: move the state into a handler object and `reserve` it). Next free codes in the FFI range of
  `src/semantics/codes.byn`.
- Acceptance case from Lawh: an Objective-C method IMP, C type `void (*)(id self, SEL _cmd, NSRect dirty)`, passed to
  `class_addMethod` and called by C. Make the portable form a `run/` case: a C helper (linked as the existing `run/` FFI
  cases link theirs) that takes `void (*)(void*, void*, struct Rect)` and calls it twice; the Bayān side passes a named
  function and a non-capturing lambda and prints what it received. Key types (rules 2, 3) are task 7: do not build
  them; a function-typed parameter that mentions a key type is refused with a "not yet" diagnostic or left to the
  existing checks — say which in the report.

If an `@exportC` function with pointer parameters is needed to write the case and `fix/ffi-lawh-gaps` has not landed,
use `c_void*`-free shapes (numbers and `@cLayout` structs) and say so.

## How

1. Read `AGENTS.md`, `docs/bayan-spec.md` §9.4 and §18, the design doc sections above, and the FFI code by its codes
   (BYN288x in `src/semantics/codes.byn`, `src/semantics/declare2.byn`, `src/semantics/calls.byn`, the emitter's extern
   path under `src/emitter/`).
2. Spec §18.1 text for rules 1, 4, 18 (from the design doc's draft, adjusted to what is built).
3. Cases: the `run/` case above; `diag/` cases for each new diagnostic; a `diag/` case that a `fails` function and a
   `suspend` function are refused as the argument.
4. Expected outputs come from the compiler (`BAYAN_UPDATE=1 bayan test tests/cases --only '<kind>/<class>/'`), never
   typed by hand. Source, test inputs, expected outputs and `bootstrap/` regeneration go in separate commits; an
   expected-output commit names its cause sha.
5. Break-check each part: revert it (change the file's length), see its case fail, restore with `git checkout --`.
6. Run `bayan test tests/cases --only 'diag/'`, `--only 'run/'`, `--only 'sem/'`, `--only 'cli/'`; regenerate
   `bootstrap/` last (`scripts/selfhost/land.sh` describes how), then `bash scripts/ci/bootstrap-check.sh`.
7. `docs/diagnostics/` regenerated, `CHANGELOG.md` Unreleased, the design doc's task list marks item 5 built,
   `docs/bayan-progress-log.md`. Commit (conventional prefix, no AI attribution), push.

Questions go in the report numbered CB5-n, with the conservative choice implemented meanwhile.

## Report (last message)

The change by file, the cases, test counts per selector, break-check results, and any CB5-n questions.
