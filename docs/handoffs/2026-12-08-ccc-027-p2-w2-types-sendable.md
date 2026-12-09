# Handoff to a cloud session (ccc): spec 027 phase 2 wave 2, `Io.Evented` sizes, lock/`Arc`/`Atomic` types, sendable
Status: open
Release: unscheduled (phase 2, merges after 0.5.0 ships)
Sources: docs/specs/027-concurrency/027-tasks.md (sections "Phase 2" from T218 and "Sendable and shareable (plan P10,
P11)"), docs/specs/027-concurrency/027-plan.md (*Phase 2 — Approved*: Decisions P9–P11, *Data / interfaces (phase 2)*,
*Testing (phase 2)*)

Written 2026-12-08 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-p2-w2-types-ccc`, cut from `feat/027-effects` with phase 1 complete and the phase 2 plan approved by the owner
(T142). Read `AGENTS.md` first, then this file, then `027-spec.md` (R14, R16, R18, R18b), the plan's *Phase 2 —
Approved* section whole, and `docs/memory-leaks.md`.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Gate and parallel waves

The owner decided on 2026-12-08 to cut 0.5.0 after phase 1 and run phase 2 on ccc now. This branch merges into
`feat/027-effects` only after 0.5.0 has shipped; do not tick T200. Two other sessions run at the same time:

- wave 1, `feat/027-p2-w1-workers-ccc`: runtime C only (`runtime/`, `src/driver/runtime.byn` regen). Do not edit
  `runtime/`.
- wave 3, `feat/027-p2-w3-docs-ccc`: `docs/bayan-spec.md`, `docs/revisions/`, `docs/bayan-concurrency.md`,
  `docs/bayan-library-tiers.md`, `docs/memory-leaks.md`. Do not edit those files.

The phase 2 codes are already reserved (T201, on this branch): BYN6017 NotSendable, BYN6018 NotShareable, BYN6019
SendableContractBroken, BYN6020 GuardAcrossSuspend, BYN6021 ThreadLocalBorrowAcrossSuspend, BYN6022
AtomicTypeNotSupported, BYN6023 ModuleVarNotSynchronized, BYN6024 ComputeRefArgument. When a code gets its
descriptor in `src/semantics/codes.byn`, delete its `plan` line in `docs/diagnostics-allocated.txt` (that file's header
says so) and run `bash scripts/docs/gen-diagnostics.sh --write`. Each new code gets its `docs/diagnostics/` page here.

## Tasks, in order

Read each task line in 027-tasks.md whole; it is the acceptance. Line numbers in task lines are from commit 213dd77be6;
find each symbol by name.

1. T218 `Io.Evented` arguments, T219 BYN6011 for a constant below 1, T294 re-record BYN6013's cases, T277 retire
   BYN6013's page.
2. T220 manifest `workers:` block, T269 manifest cases.
3. T241 lock types, T249 `Arc<T>`, T250 `Atomic<T>`, T287 `AtomicTypeNotSupported` with T288.
4. T279 `AsyncMutex.lock` suspends, plus the built-in test blocks.
5. T224 derivation with T278, then T270 relocation shapes.
6. T225 channel items ask the derivation, with T280 and T231; then T226 retires the BYN3217 and BYN3221 pages.
7. T227 `@sendable` with T283, T228 `@sendable because`, T229 audit bypass list, T230 `bayan audit --sendable`.

Not yours: T221, T266, T222 (sizes reaching the runtime need wave 1's workers), the `.compute`, lock-runtime,
`@threadLocal`, module-storage and watchdog sections, and every `run/` case that needs more than one worker. In T228,
the C-handle case stays `.pending` until spec 023 #17, as the task line says.

## Rules

- The plan's Decisions are the source. Port, do not invent; no fallback for an unported sibling.
- With `Io.Evented(workers: 1)`, every existing `run/` case keeps its output. Diagnostics change only where a task line
  says they do (BYN6013, BYN3217, BYN3221).
- Build the compiler with `bash scripts/bootstrap-build.sh` and use its stage 1 as `BAYAN_EXE`. Run only the selectors a
  task touches: `bayan test tests/cases --only '<kind>/<class>/'`, `bayan test --package src src/semantics --only ...`.
  Do not regenerate `bootstrap/bayan.c`; the main session does that when it merges.
- Expected files come from running with `BAYAN_UPDATE=1`, never typed by hand. Read each recorded `.diag` against the
  plan before committing it.
- Source and tests in separate commits. Every new diagnostic has a `diag/` case and a page.
- Break-test each new check: break it, watch its case fail, `git checkout --` the file, and say which case failed.
- The `in` parameter modifier is redundant (spec §10): leave it out of new code.
- Tick each task in 027-tasks.md as it lands. Push only this branch; do not merge, rebase onto other branches, or
  force-push.

## Status

Status line (edit in place, newest state only): tasks 1–7 landed (T218–T231, T241, T249, T250, T269, T270, T277–T280,
T283, T287, T288, T294); this wave is done.

Build: `bash scripts/bootstrap-build.sh` (stage 1), then each change built with the previous binary
(`<bayan> build --mode safe --package src -o tmp/bayanN src/driver`, about 65 s).

- T218 (source in the T218/T219 commit): `WorkerCount` (`enum WorkerCount { perCore }`, made last in `t9Concurrency`,
  named in types and expressions like `ChildStream`); `Io.Evented(workers:, compute:, blocking:)`, three `i64`
  parameters bound by `t218BindWorkerSize` (`calls.byn`): `.perCore` against `WorkerCount`, anything else alone, kept
  if a `WorkerCount`, else converted to `i64` (another type is BYN2202 against `i64`). A size not given binds as a
  `BDefault` (as `Io.run`'s options), for T266's lowering to read as "manifest, else `.perCore`/64". The phase 1
  emitter (`bynh_io_evented`) is untouched: it still traps on a workers value other than 1 at run time (T266).
- T219/T294/T277: `t102EventedWorkers` reports BYN6011 for each constant size below 1; BYN6013 no longer reported
  (descriptor kept). New `diag/io-evented-workers-zero` (each of the three names, `.perCore`, `WorkerCount.perCore`,
  run-time values and no arguments accepted). `diag/io-evented-workers` re-recorded (only `workers: 0`, now BYN6011);
  `diag/provide-io-checked`'s `main` changed from `workers: 2` to `workers: 0` so the case still proves the check
  visits `provide io:` (BYN6011). BYN6013's page says retired and names BYN6011; BYN6011's page names the sizes;
  `src/driver/diagdocs.byn` regenerated (`gen-driver-files.sh diagdocs`). Break: `< 1.0` → `< 0.0` in
  `t102EventedWorkers`; `diag/io-evented-workers-zero` failed. Runs: `diag/io-evented` 2/2, `diag/provide-io` 1/1,
  `diag/provide-unknown-handler` 1/1, the nine `run/` cases that use `Io.Evented` all pass,
  `cli/SelfhostDefaultT1Tests/` 372/372.
- T220/T269: `Manifest.workersIo`, `workersCompute`, `workersBlocking` (`i64?`, null is `.perCore`; defaults null,
  null, 64), `t10BindWorkers`; `workers:` in a `kind: .lib` manifest is BYN3102 at the value. Seven test blocks
  "manifest t220: …" (17/17 with the t29 blocks). Cases `manifest/workers-bad-value`, `manifest/workers-in-lib`;
  `manifest/unknown-field` re-recorded (its help lists `workers`). Break: `>= 1` → `>= 0` in `t10WorkerSize`;
  `manifest/workers-bad-value` failed. Runs: `manifest/` 23/23.

- T241/T249/T250/T287/T279 (source commit 82f0f481f, case adb28d2cc): six new `HandleKind`s (`mutex`, `mutexGuard`,
  `asyncMutex`, `asyncMutexGuard`, `arc`, `atomic`), all `unique` through `isUniqueHandle`; type names resolved in
  `typeresolve.byn` after user types (one type argument, BYN2023 otherwise). Constructors `Mutex`, `AsyncMutex`,
  `Arc`, `Atomic` bound by `t241BindSyncNew` (`calls2.byn`): `T` from the expected handle, else the argument (as
  `Owned(value)`), then one builtin function per kind and `T` (`t241SyncNew`, `move` parameter except `Atomic`).
  Members in `t9MemberShape`: `lock()`, `unlock(move this)`, `share()`, `load`, `store(_)`, `add(_)` (integers only),
  `exchange(_)`, `compareExchange(expect:, to:)` (`T9Member` gained a second parameter). `.value`: `guardValue`
  (writable: `checkWritable` returns true), `arcValue` (read-only, BYN2106 with its own label); both are places in
  `t24IsPlace`, `isBorrowedPlace`, `argPath`, `t41Roots`. Effects: `AsyncMutex.lock` `suspend`; the three
  heap constructors `alloc`. BYN6022 `AtomicTypeNotSupported` live (written type in `typeresolve.byn`, inferred in
  `t241BindSyncNew`), page, plan row removed, `DIAGNOSTICS.md` regenerated. Test blocks "builtins 027 phase 2: …"
  (four: the types bind; a wrong argument to each is refused; each `Io.Evented` size as `i64` and `WorkerCount`;
  another type refused). Breaks: `t287AtomicItem` always true → `diag/atomic-type-not-supported` failed; the
  `suspend` row of `asyncMutexLock` removed → "builtins 027 phase 2: `Mutex`, … bind" failed. Runs: `src/semantics`
  test blocks 467/467 (one run had "cli t29: compiles outside and inside projects" fail; it passed alone and on the
  rerun, so it looks like a shared temp directory between parallel blocks), `diag/` 1116/1116, `run/` 547 passed, 3
  pending.

- T224/T278/T270 (source 74a865ca9, tests 313256b98): `src/semantics/sendable.byn`, `sendableCheck` and
  `shareableCheck` (`isSendable`, `isShareable`), memoized in `Ctx` (`sendableMemo`, `shareableMemo`), each a
  `SendCheck { ok, path, type }`. Sendable: primitives, enums, units; structs, unions, tuples, `List`, `Map`,
  optionals, arrays, `Result`, error sets and `Untrusted<T>` by their parts; `Sender<T>`, `Mutex<T>`, `AsyncMutex<T>`
  by `T`; `Arc<T>` when `T` is sendable and shareable; `Atomic<T>`, `CancelSource`. Not: type parameters, `dyn`
  references, functions, `Owned`, state handles, tasks, guards, `Receiver`, `Child` and its streams, other builtins; a
  root `t68Shape` gives below 0. Shareable is the same walk with `Span`/text views admitted read-only and `Owned`
  refused. The path starts at the outermost named type (`.field`, `.case.field`, `.name`/`.itemN`), else is the
  whole type. T270: `t68Shape` gives `Untrusted<T>` its `T`'s shape, 0 for the child handles and the four sync
  handles; `t68Relocate` (`emitter/cprint/fiber.byn`) relocates `Untrusted<T>` as its `T` (one case: without it a
  shape the semantics accepts reached the emitter's unsupported arm; this touches T271's file, the `.compute` work
  should check it). 21 test blocks "sendable t278: …" and "sendable t270: …". Breaks: builtin handles always sendable
  → two t278 blocks failed; `Untrusted` shape -1 → two t270 blocks failed.
- T225/T280/T231/T226 (source 5438511dc, tests bfb13f25d): `checkChannelItems` (`region2.byn`) reports BYN6017
  `NotSendable` from `sendableCheck` ("`{0}` can't move to another thread: `{1}` is `{2}`"); `itemHoldsBorrow` gone;
  BYN3217 and BYN3221 no longer reported, pages say retired. Re-recorded (T280): `diag/channel-borrowed-containers`,
  `channel-borrowed-item`, `channel-task-item`, `channel-unrelocatable-item`, `chunk-crosses-channel`,
  `stdin-chunk-crosses-channel` (each BYN3217/BYN3221 line now BYN6017 with a path); `chunk-escapes-buffer` comment
  only. New: `not-sendable-field-path`, `not-sendable-generic-item`, `not-sendable-receiver`,
  `not-sendable-child-handle`. Break: skip the report when the item itself is the offender → seven diag cases failed.
- T227/T283/T228 (source 03f757316, tests 6564cd4a8): `@sendable` on a struct, union, enum or `type distinct`
  (elsewhere, or with arguments, BYN1016 `modifierNotAllowed`); `t227CheckSendable` runs after `declare`: a bare mark
  whose type fails is BYN6019 `SendableContractBroken` at the attribute with the path; `@sendable because "…"` fills
  `sendableBecause`, which admits `Receiver` and the child handles, but a borrow or unrelocatable field is still
  BYN6017 at the attribute. Cases `sendable-contract-broken`, `sendable-on-function`, `sendable-because-empty`
  (BYN8001), `sendable-because-relocatable` (added beyond T228's list: the borrow half of the rule),
  `sendable-because-c-handle` (empty `.diag` + `.pending`: a C handle type needs spec 023 #17). Breaks: contract
  report off → `sendable-contract-broken` failed; `vouched` ignored → `sendable-because-relocatable` failed.
- T229: `t6Bypasses` already lists `@sendable because` (the attribute is a construct like `@allow`); test block
  "audit t229: …" in `audit-t29.test.byn`. Break: skip a `@sendable` construct → that block failed.
- T230 (source c57989927): `bayan audit --sendable <path>` compiles like `bayan check` (fails with its diagnostics,
  exit 1), then prints `semantics.sendableListing`: each public struct, union, enum and `type distinct` of the
  package's modules (std and generic instances left out), `Name  sendable` or `Name  not sendable: `path` is
  `type``, sorted, a type outside the entry module as `module.Name`, then a count line. Plain `bayan audit` is
  unchanged (token-only). `bayan help audit` gained one paragraph. Blocks "audit t230: …" (sorted listing, a package
  that does not compile) run the driver through `BAYAN_EXE`. Break: no sort → the sorted block failed.
- Runs (bayan10): `src/semantics` test blocks 488 (the flaky "cli t29: compiles outside and inside projects" passed alone), `src/driver --only 'audit t2'` 3/3, `diag/` 1124 passed 1 pending,
  `run/` 547 passed 3 pending, `cli/` explain cases (ExplainsEveryDocumentedCode re-recorded for the new pages).

Not run: the full suite, Windows, mutation runs. No lowering for the new types (T246, T276, T291): a program using
them passes `check` but its C build is not supported yet.

For each task: the commits (source, tests), what the new cases check, the break you made and the case that failed, and
the runs (selectors, counts). Say what was not run.

## Questions

Spec gaps and design choices you had to make go here, each with the option you implemented (the most conservative
one) and the alternatives. Number them P2W2-1, P2W2-2, ….

- P2W2-1: an `Io.Evented` size not given binds as a `BDefault`; implemented: "manifest, else `.perCore`/64" is left
  to T266's lowering, and the phase 1 emitter still traps on `workers` other than 1. Alternative: fill the manifest
  value in the binder.
- P2W2-2: `Atomic<bool>.add` — implemented: no `add` on `bool` (unknown member). Alternatives: `add` as `or`, or a
  separate `fetchOr`.
- P2W2-3: function types — implemented: neither sendable nor shareable, shape -1, since the type does not say whether
  the value captures anything. Alternative: a capture-free function type marked in the type.
- P2W2-4: the message when the item itself is the offender reads "`Child` can't move to another thread: `Child` is
  `Child`" — implemented as the design's one format. Alternative: a shorter message variant when path = type.
- P2W2-5: a generic `@sendable struct Box<T> { T value }` fails its contract (`T` is a type parameter, not
  sendable). Implemented: refuse (conservative). Alternative: check the contract per instantiation, or read it as
  "sendable when `T` is".
- P2W2-6: `@sendable` on an interface member is not checked (left as before). Alternative: refuse it as on a
  function.
- P2W2-7: `bayan audit --sendable` lists generic templates by their template (so a `T` field reads "not sendable")
  and counts only `public` types. Alternative: list module-level types too, or leave generics out.
