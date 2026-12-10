# Brief (ccc): FFI gaps (a) and (c) from Lawh's window probe
Status: open
Release: unscheduled (after FFI spec 023 #17 is on dev; follow-up round)
Sources: ~/Developer/ikhbat.org/coordination.md Open lines "lawh → bayan: answer to the draw-callback question, plus FFI
gaps" (items (a), (c)) and "bayan → lawh: FFI sha for P3"; docs/specs/023-*/ (FFI spec, OQ10, §18 of docs/bayan-spec.md)

**Branch:** `fix/ffi-lawh-gaps`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

Written 2026-12-11 by the main session. The main session cannot see your screen; it reads only what you push. Push
after every step.

## Goal

FFI (spec 023, Q1341 C NULL) is on `dev`. Lawh, which builds a macOS window host on it, found two gaps it works around
today. Close both.

1. **(a) `@exportC` functions.**
   - An `@exportC` function cannot take pointer parameters (BYN1067), so an Objective-C method IMP
     (`void (*)(id self, SEL _cmd, NSRect dirty)`) cannot be written in Bayān. Allow the same pointer types an `extern c`
     declaration may take (`T*`, `T*?`, `c_void*`, `cstr`, `cstr?`) as `@exportC` parameters and results, with the same
     rules (NULL into a plain `T*` traps, `T*?` arrives as `null`).
   - `@exportC` signatures get the naming checks (BYN5004/BYN5006: three unlabeled parameters) that `extern c`
     declarations are exempt from. An exported C signature is fixed by its C caller: exempt it the same way.
2. **(c) `c_ulong` all-ones.**
   - `~` does not apply to `c_ulong` (BYN2883) and `0xffffffffffffffff` does not fit `c_ulong` (BYN2203), so
     `NSEventMaskAny` needs a `u64` parameter. Make `~` work on the unsigned C integer types (`c_ulong`, `c_uint`,
     `size_t`, …) as on `u64`, and let an integer literal that fits the type's width on the target fit it.
   - If `c_ulong`'s width is target-dependent (32-bit on Windows LLP64), say how the literal check handles it (the
     conservative choice: a literal must fit the narrowest target width, with a help line naming `~0`), as question
     FFL-1.

## How

1. Read `AGENTS.md`, `docs/bayan-spec.md` §18, the 023 spec/plan under `docs/specs/`, and find the checks by code:
   BYN1067, BYN5004, BYN5006, BYN2883, BYN2203 (`src/semantics/codes.byn`, `src/parser/`, `src/semantics/`).
2. Each change with cases: a `run/` case for an `@exportC` function taking and returning pointers called back from C
   (the existing `run/` FFI cases show how a C helper is linked); `diag/` cases proving the naming exemption and
   that a non-C pointer type is still refused; a `run/` case for `~` on `c_ulong` and the all-ones literal.
3. Expected outputs come from the compiler (`BAYAN_UPDATE=1 bayan test tests/cases --only '<kind>/<class>/'`), never
   typed by hand. Source, test inputs, expected outputs and `bootstrap/` regeneration go in separate commits; an
   expected-output commit names its cause sha. Never put a non-expected file in an expected-output commit.
4. Break-check each change: revert it (change the file's length), see its new case fail, restore with `git checkout --`.
5. Run `bayan test tests/cases --only 'diag/'`, `--only 'run/'`, `--only 'sem/'`, `--only 'cli/'`; regenerate
   `bootstrap/` last (`scripts/selfhost/land.sh` describes how), then `bash scripts/ci/bootstrap-check.sh`.
6. Spec §18 text for each change, `docs/diagnostics/` regenerated if a message changed, `CHANGELOG.md` Unreleased,
   `docs/bayan-progress-log.md`. Commit (conventional prefix, no AI attribution), push.

Questions go in the report numbered FFL-n, with the conservative choice implemented meanwhile.

## Report (last message)

The change per goal, the cases added, test counts per selector, break-check results, and any FFL-n questions.
