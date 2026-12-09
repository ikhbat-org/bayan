# Brief (ccc): stored callbacks and closures, design options

**Branch:** push to the `claude/` branch this session gets. Do not merge, do not touch `dev` or `main`, never `.github/`.

## Goal
A design-options document, no compiler code: how a Bayān program **stores** a callback for later, the way an
editor or UI kit must (an event handler kept in a node table, a reply handler kept until an LSP response arrives, a
timer callback). Output: `docs/design/2026-12-10-stored-callbacks-options.md`, for the owner to pick an option.

Users: Lawh (private UI kit; node table with event handlers) and Midad (editor; LSP client over child processes).
They need: a handler stored in a struct field or a `List`/`Map`, called later, possibly capturing state.

## How
1. Read `AGENTS.md`, then in `docs/bayan-spec.md`: §3.16 (lambdas, function types; "A stored lambda is
   non-capturing (a function pointer) or an explicit `dyn (A -> B)` allocated from `context.allocator`"; `move`
   captures), §9.4 (borrow rules), §14 (effects, `uses` as an upper bound), §16 (`Event<T>`), §18 (FFI, callbacks
   into C), Appendix A (settled decisions: do not re-propose them). Also `docs/bayan-library-tiers.md` and
   `docs/design/2026-12-08-editor-in-bayan-evaluation.md`.
2. Establish what **0.5 implements today**, with evidence: grep `src/` (parser, semantics, emitter) and
   `tests/cases/` for function-typed fields, `dyn`, `move`, lambdas outside function bodies, function-typed
   `List`/`Map` elements. For each, cite a test case path that compiles or the BYN code that rejects it. Write small
   probes in `tmp/` only if the toolchain builds in the session (`bash scripts/test.sh --help`; the C seed
   `bootstrap/bayan.c` builds with a C11 compiler); say plainly which claims are from reading only.
3. Write 2–3 options that fit the spec as written (each: what the user writes, a short example in Bayān syntax
   type-first with no `fn`, what the compiler must add, memory/ownership story, effects story, FFI interaction with
   §18 callbacks, cost in rough tasks, what it forecloses). Include "spec as written, implement the missing part" as
   one option. Examples use names like Aisha/Bilal and "Salam, world!". Do not frame Bayān by comparison to C#.
4. End with a recommendation and the questions only the owner can answer, each with the options as (a)/(b)/(c) in
   plain language.
5. Gaps found in the spec: list them in the doc under *Spec gaps* (do not edit `docs/bayan-spec.md` or
   `docs/bayan-questions.md`).
6. Commit (`docs:` prefix, no AI attribution), push.

## Report (last message)
The doc path, the options in one line each, the recommendation, and which "0.5 implements" claims were checked by
running code vs. reading.
