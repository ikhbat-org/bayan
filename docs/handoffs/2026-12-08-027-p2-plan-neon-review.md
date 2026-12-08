# 027 Phase 2 plan draft: Neon review (2026-12-08)
Status: addressed by the CCC session on feat/027-p2-plan-ccc (see the brief's Status line, `P2PLAN REVISED`); owner decisions open
Release: unscheduled (Phase 2 is after 0.5.0)
Sources: `docs/specs/027-concurrency/027-plan.md` (Phase 2 — Draft), `027-tasks.md` (Phase 2), spec 027 R15–R18c, P5
Reviewed: feat/027-p2-plan-ccc 253fdc5d3e (plan section + T200-T262). Reviewer: Neon (Gemini, agy gem-think).

To the CCC session: revise the plan and tasks for every HIGH and MEDIUM below, in place, on this branch. Owner decisions: do not decide them; list each under the plan's *Needs decision* with the options, and implement nothing that depends on them. LOWs: fix if cheap, else list under *Questions* in the brief. Push, then end with `P2PLAN REVISED <sha>` in the brief's Status line.

### (1) Traceability (Spec <-> Plan <-> Tasks)
worker[gem-think:neon-p2plan] n/a  write=0 read=3023446 in=349246 out=53775 total=3426467 ttl=- turns=16 quota
### (1) Traceability (Spec <-> Plan <-> Tasks)

- **Orphan tasks (tasks not tracing to a plan section):** None. Every task in T200-T262 maps to a Phase 2 plan section (note T259/T260 numbers are swapped in plan prose, L1).
- **Spec-to-task / Plan-to-task gaps:**
  - `Io.Evented(workers: n | .perCore)` lowering in `provide io:` and the runtime trap for dynamic `n < 1` (R15, P9): no task (H3).
  - Updating `t68Shape` and emitter `t68Relocate` for `Untrusted<T>`, `Mutex<T>`, `AsyncMutex<T>`, `Arc<T>`, `Atomic<T>`, capture-free functions, and `@sendable because` structs (R16, R17, P6, P10): no task (H2).
  - Worker thread shutdown/join on `main` return and nested `provide io:` exit (R15, P1): neither designed nor tasked (H6).
  - Enforcing `T: ISendable` on `Mutex<T>` / `AsyncMutex<T>` construction (`027-plan.md:955`): no task or `diag/` case (H1).
  - `Io.Simulated` `test` blocks (`027-plan.md:1038`), T245's runtime C test referenced by T260, and an end-to-end `package.byn` `workers:` / `bayan run` test (R17, P9): no task (M3).
  - Explain pages for `NotShareable`, `AtomicTypeNotSupported`, `ModuleVarNotSynchronized`, `ComputeRefArgument` (R14): no task (M2).
  - `package.byn` `workers:` code overrides for `compute` and `blocking` (R17): deferred to Needs decision 3 (acknowledged in plan Coverage check).
  - `@sendable because` C-handle case (R16): deferred to spec 023 #17 (acknowledged).
  - Coverage table drift: [027-tasks.md](../specs/027-concurrency/027-tasks.md#L842-L844) omits T201, T219, T226, T261 from `R14` and T223 from `R12c` (L2).

### (2) Task Order and Dependencies

Multiple dependency inversions and dangling leaves break execution order; see H5 and M5 below.

### (3) Real Files/Symbols Spot-Check (at `213dd77be6`) and Settled-Decision Consistency

- **Spot-checked (25+ symbols across 14 files, all real and line-accurate at `213dd77be6`):** `runtime/bayan-rt.c` (`byn_out_buf:294`, `byn_context:1485`, `byn_sym_add:2639`, `byn_sym_intern:2662`, `byn_rt_cpu_count:3712`, `byn_fiber_cache:4950`, `byn_sched_head`/`byn_sched_timers:5242-5249`, `byn_sched_now:5264`, `byn_sched_wait:5289`, `byn_loop_pfds:5441-5448`, `byn_loop_wake:5450`, `byn_sched_run:6014`, `byn_children_live:6083`, `byn_kill_all_children:6413`, `byn_cancel_cell_cancel:7427`, `byn_channel_open:7474`); `runtime/bayan-rt.h` (`byn_shield:971`, `byn_cancel_cell:994`); `src/semantics/region2.byn` (`itemHoldsBorrow:2608`, `t68Shape:2658`, `checkChannelItems:2709`); `src/semantics/effects.byn` (`t102EventedWorkers:457`, `callSuspends:663`); `src/semantics/builtins.byn:726`; `src/semantics/conversions.byn` (`isUniqueHandle:207`, `t6Find:217`); `src/semantics/binder2.byn` (`isCollectAll:1289`, `bindScopeOptions:1339`); `src/semantics/compile.byn` (`t11CheckAttributeList:1299`); `src/semantics/manifest.byn` (`t10PackageFields:522`, `t10Invalid:661`, `t10IsEnum:690`); `src/emitter/lowerfiber.byn` (`t56LowerScope:104`, `t56LowerSpawn:174`, `t76LowerShielded:266`); `src/emitter/cprint/program.byn:303`; `src/emitter/cprint/builtin.byn:212`; `src/driver/cc.byn:167`; `src/driver/audit.byn` (`t6Bypasses:87`); plus `docs/bayan-spec.md:705,1719`, `docs/bayan-library-tiers.md:82,106`, `BYN3217.md`, `BYN3221.md`, `BYN6013.md`, `builtins-027.test.byn`, `audit-t29.test.byn`, `fiber-scope.c`, `child-signal.c`.
- **Settled-decision / spec conflicts:**
  - P3 drops kqueue/epoll from Phase 2, reversing Phase 1 Decision 2 and the owner's 2026-12-02 decision in [027-spec.md](../specs/027-concurrency/027-spec.md#L306-L308) without placing it in Plan *Needs decision* (M6).
  - L064 verbatim uses `Mutex<i64>.new(0)` and `unlock(move g)`, violating Appendix A / §25 `T()` constructor spelling and conflicting with Plan Data/interfaces `Mutex(move T value)` and method `unlock(move this)` (H4).
  - `Atomic<T>.compareExchange(this, expect: T old, with: T new)` uses reserved keyword `with` (Appendix A) as a label, and `Atomic<T>` omits `unique` (M1).
  - `src/driver/audit.byn` is token-only, conflicting with T230's assumption that it can derive public-type sendability without full compilation (H7).

### (4) Testability of `done when` Lines

10 implementation tasks (T214, T221, T225, T235, T241, T245, T246, T255, T256, T257) name no test case or test block in `done when`; T220 and T224 do not name their `.test.byn` files; T222 does not actually start extra workers under Needs decision 1 (a) + lazy start (M4).

---

### Findings

#### HIGH

- **H1 | [027-plan.md](../specs/027-concurrency/027-plan.md#L791-L800), [027-plan.md](../specs/027-concurrency/027-plan.md#L955-L961), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L750-L752)**
  - **Defect:** Soundness bug in P10's `IShareable` rule. P10 declares `Mutex<T>` and `AsyncMutex<T>` unconditionally `IShareable` without requiring `T: ISendable`. Because `lock(this)` takes a read-only borrow and grants mutable access to `T` on another thread, passing a read-only borrow of `Mutex<Child>` into `scope(workers: .compute)` lets a compute worker mutate a worker-bound handle. P10 also omits `T: ISendable && IShareable` on `Arc<T>` under `ISendable`, omits `Sender<T>` from `IShareable`, and declares "a borrow of a shareable value" shareable without excluding mutable `Span<T>`. No task checks `T: ISendable` on `Mutex<T>` / `AsyncMutex<T>` construction.
  - **Suggested change:** Require `T: ISendable` for `Mutex<T>` and `AsyncMutex<T>` to be `IShareable` (and reject non-sendable `T` at `Mutex`/`AsyncMutex` construction with a `diag/` case in T241/T242); require `T: ISendable && IShareable` for `Arc<T>` in both predicates; explicitly classify `Sender<T>` (`IShareable` when `T: ISendable`) and mutable `Span<T>` (not `IShareable`).

- **H2 | [027-plan.md](../specs/027-concurrency/027-plan.md#L681), [027-plan.md](../specs/027-concurrency/027-plan.md#L696-L700), [027-plan.md](../specs/027-concurrency/027-plan.md#L790-L795), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L694-L698), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L729-L731)**
  - **Defect:** `t68Shape` (`src/semantics/region2.byn:2658-2704`) returns `-1` for `.untrusted`, `.function`, `@sendable because` structs holding non-relocatable fields, and any new built-in/handle type (`Mutex<T>`, `AsyncMutex<T>`, `Arc<T>`, `Atomic<T>`), while returning `0` for `.receiver`. This breaks P10 and the plan's own example (`spawn diffLines(move left, move right)` where `left: Untrusted<string>`). No task updates `t68Shape` or emitter `t68Relocate`.
  - **Suggested change:** Add explicit work in T224/T235/T246 (or a dedicated relocation task) to extend `t68Shape` and emitter relocation for `Untrusted<T>`, `Mutex<T>`, `AsyncMutex<T>`, `Arc<T>`, `Atomic<T>`, capture-free functions, and `@sendable because` handles, and remove `.receiver` from `t68Shape`.

- **H3 | [027-plan.md](../specs/027-concurrency/027-plan.md#L775-L785), [027-plan.md](../specs/027-concurrency/027-plan.md#L917-L919), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L677-L688)**
  - **Defect:** T221 only wires `package.byn` `workers:` into `main` (`program.byn:303`, `build.byn`). No task lowers `provide io: Io.Evented(workers: n | .perCore)` (including calling `byn_rt_cpu_count` for `.perCore`), nor emits the runtime trap for dynamic `n < 1` required by P9, nor tests that trap. Single-file `run/` cases in T222 (`workers-four-main`, `workers-percore`) have no `package.byn` and cannot work without `provide io:` lowering.
  - **Suggested change:** Add a task (or expand T221) to lower `Io.Evented(workers: n | .perCore)` in `provide io:` with the dynamic `n < 1` trap, plus a `run/io-evented-workers-dynamic-trap` case.

- **H4 | [027-plan.md](../specs/027-concurrency/027-plan.md#L835), [027-plan.md](../specs/027-concurrency/027-plan.md#L955-L960), [027-plan.md](../specs/027-concurrency/027-plan.md#L1004), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L553-L555), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L759-L760)**
  - **Defect:** T244 requires `diag/mutex-guard-across-suspend.byn` to use L064's counterexample verbatim (`Mutex<i64>.new(0)` and free-function `unlock(move g)`). Plan Data/interfaces defines `Mutex(move T value)` (matching Appendix A `T()`, no `.new()`) and method `public void unlock(move this)` (matching `docs/bayan-concurrency.md:251` `map.unlock()` and `Sender.close(move this)`), while P15 and `GuardAcrossSuspend` help text write free-function `unlock(move g)`. Verbatim L064 will fail name binding before `heldacross.byn` runs.
  - **Suggested change:** Standardize on `Mutex(move value)` and method `g.unlock()` across P15, `GuardAcrossSuspend` help text, and L064's proposed text before T154/T244.

- **H5 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L558-L561), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L614-L617), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L648-L671), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L689-L691), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L716-L718), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L738-L741), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L780-L794), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L811-L822)**
  - **Defect:** Broken dependency graph:
    1. T223 (`stdout-lines-whole`, `panic-two-workers`), T232 (`cancel-source-across-workers`, `channel-across-workers`), and T254 (`threadlocal-per-worker`) need two live workers via `.compute` (under Needs decision 1 (a)), yet none depends on T235 (`.compute` lowering); T223 also misses T214 (stdout lock), and T232 misses T221 (`byn_worker_start`).
    2. T238 (`symbol-intern-workers`) misses T215 (`Symbol.intern` lock) and T221; T250 (`Atomic<T>`) depends only on T224 (missing T201, T208/T217, and T235).
    3. T210 (`fiber-stays-on-worker.c`, L065) says T245 adds its `AsyncMutex` case, but T245 (`after: T208`) neither depends on T210 nor lists that file, and T157 (`after: T210, T156`) can prove L065 before T245 exists.
    4. T201 (`after: T200`) depends on T248's audit output (`ModuleVarNotSynchronized`) without listing T248; code-registering tasks (T225, T227, T234, T243, T250, T252, T253) do not depend on T201.
    5. T217 (`BYN_RUNTIME_VERSION` "bumped once") depends only on T216 (missing T211, T212, T214, T215) and precedes runtime ABI additions in T236, T245, T249, T250, T255, T256.
    6. T259 updates T205's rows without `after: T205`; T260 claims to test T208-T215 + T245 under TSan with `after: T215, T245` only (missing T210-T214); T262 ("every phase 2 case and P5 pass") omits T204, T205, T210, T214, T223, T230, T231, T232, T244, T249, T155, T157 from its transitive closure.
  - **Suggested change:** Repair all listed `after:` edges, move T248 before T201, move `T217` (or bump per ABI wave) past runtime ABI tasks, make T210 depend on T245 (or gate T157 on a follow-up task after both), and connect every leaf into T262.

- **H6 | [027-plan.md](../specs/027-concurrency/027-plan.md#L710-L719), [027-plan.md](../specs/027-concurrency/027-plan.md#L984-L987), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L642-L645), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L732-L734)**
  - **Defect:** P1 defines lazy worker thread startup (`byn_worker_start`), but specifies no shutdown/join protocol when `main` finishes or when a nested `provide io: Io.Evented(workers: n) { ... }` block ends. Phase 1 (`027-plan.md:278-280`) requires `provide io:` to tear down its scheduler before returning, and unjoined worker threads blocked in `poll` leak and race on process exit and under TSan (T260).
  - **Suggested change:** Specify `byn_worker_stop` (post stop messages to started I/O and compute workers and join threads) in P1, Data/interfaces, T208, and T236, with a test for nested `provide io: Io.Evented(workers: 4)`.

- **H7 | [027-plan.md](../specs/027-concurrency/027-plan.md#L812), [027-plan.md](../specs/027-concurrency/027-plan.md#L935-L936), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L708-L712)**
  - **Defect:** `src/driver/audit.byn:1-2` is token-only (`lexer.LexResult`, no parsing, package loading, or semantic checking; `t6Bypasses` already catches `@sendable because` from tokens). T230 assumes `audit.byn` alone can compute derived sendability for every public type, ignoring the architectural change of running full semantic compilation inside `bayan audit` and what happens on single files or type errors.
  - **Suggested change:** Either plan the driver compilation hookup, error behavior, and package-vs-file scope in P11/T230, or move sendability auditing out of token-only `bayan audit` (owner decision).

- **H8 | [027-plan.md](../specs/027-concurrency/027-plan.md#L847-L852), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L774-L794), [brief.md](2026-12-07-ccc-027-p2-plan.md#L61-L62)**
  - **Defect:** No module-level `var` storage was found outside entry-file `GlobalStatement` (`src/parser/decls.byn:342`). Deferring this discovery to T248 *after* T200 leaves T251 (`@threadLocal`) and T253 (§4.2) blocked if module-level `var` storage (binding, cross-module lookup, C global emission) does not yet exist, with no plan or tasks to build it.
  - **Suggested change:** Run the T248 audit before approving Phase 2; if module-level `var` storage is absent, add its prerequisite tasks (or split it into its own spec) before T251/T253.

#### MEDIUM

- **M1 | [027-plan.md](../specs/027-concurrency/027-plan.md#L842-L846), [027-plan.md](../specs/027-concurrency/027-plan.md#L963-L967), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L780-L781)**
  - **Defect:** `public struct Atomic<T>` omits `unique`, so assigning or passing an `Atomic<T>` by value silently copies an independent cell instead of sharing one. Also `compareExchange(this, expect: T old, with: T new)` uses Bayān's reserved keyword `with` (Appendix A) as a parameter label.
  - **Suggested change:** Declare `public struct unique Atomic<T>` and replace `with:` with a non-keyword label (e.g. `to:`) vetted against §10 particles and BYN50xx.

- **M2 | [027-plan.md](../specs/027-concurrency/027-plan.md#L886), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L677-L791)**
  - **Defect:** Missing explain pages, missing `lands with:` links, and incomplete `files:` lists:
    - No task creates explain pages for `NotShareable`, `AtomicTypeNotSupported`, `ModuleVarNotSynchronized`, or `ComputeRefArgument`.
    - T225, T234, and T243 emit live codes before their golden cases land without `lands with:` (violating `scripts/ci/diagnostic-codes.test.sh`, `027-tasks.md:18`).
    - `diag/io-evented-workers-zero` (T219), `diag/scope-workers-unknown` (T233), `diag/mutex-guard-escapes`/`-used-after-unlock` (T242), and re-recorded `diag/channel-borrowed-item`/`chunk-crosses-channel` (T226) are omitted from every task's `files:`.
    - T249 (`Arc<T>`) and T250 (`Atomic<T>`) list only `builtins.byn` and `bayan-rt.c` in `files:`, omitting `types.byn`, `conversions.byn`, `region2.byn`, `codes.byn`, emitter files, `bayan-rt.h`, explain pages, and their golden cases; T241 omits `src/semantics/effects.byn` despite adding `suspend` to `AsyncMutex.lock`.
  - **Suggested change:** Split T249 and T250 into semantics/emitter/runtime/case tasks, list every explain page and case in `files:`, add `src/semantics/effects.byn` to T241, and add `lands with:` on T225/T234/T243.

- **M3 | [027-plan.md](../specs/027-concurrency/027-plan.md#L780-L783), [027-plan.md](../specs/027-concurrency/027-plan.md#L1038), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L683-L688), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L735-L741), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L763-L771), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L814-L816)**
  - **Defect:** Plan-promised tests have no owning task:
    - Three `Io.Simulated` `test` blocks (`027-plan.md:1038`: `.compute` inline, `AsyncMutex` FIFO, `.compute` with virtual time) are absent from T238 and T247 despite T237 referencing T238.
    - T260 expects a T245 runtime C test to run under TSan, but T245 creates none.
    - No end-to-end test verifies `package.byn` `workers:` reaching a built binary or `bayan run` keeping 1 I/O worker + manifest compute size (T220 only unit-tests manifest parsing).
  - **Suggested change:** Add `runtime/tests/lock-threads.c` to T245, add the `Io.Simulated` `.test.byn` files to T238/T247, and add a `cli/` directory test for `package.byn` `workers:` under `bayan build` and `bayan run`.

- **M4 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L662-L664), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L683-L688), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L696-L698), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L729-L731), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L750-L752), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L763-L767), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L797-L805)**
  - **Defect:** 10 tasks (T214, T221, T225, T235, T241, T245, T246, T255, T256, T257) have no named golden case or test block in `done when` (and nothing anywhere tests T214's cross-worker stdin queue wakes or atomic coverage/stats counters). T220 and T224 say "test blocks" without naming a file. Also, under Needs decision 1 (a) + P1 lazy start, T222's `workers-four-main` and `workers-percore` never start workers 1..N.
  - **Suggested change:** Name proving cases/files in each task's `done when` (including a C test for T214 stdin wakes and T245 locks) and document what T222 verifies under lazy start.

- **M5 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L765-L767), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L777-L794)**
  - **Defect:** T246 (`after: T242, T245`) claims to lower P13 shared-place relocation for both `R18` and `R18b`, before `Arc<T>` (T249) and `@threadLocal` (T251) exist in the binder/AST.
  - **Suggested change:** Scope T246 to lock lowering plus the shared `byn_general` relocation helper, and wire `Arc` (T249) and `@threadLocal` stores (T251) to that helper in their own tasks.

- **M6 | [027-plan.md](../specs/027-concurrency/027-plan.md#L724-L728), [027-plan.md](../specs/027-concurrency/027-plan.md#L801-L804), [027-plan.md](../specs/027-concurrency/027-plan.md#L1074-L1104), [027-spec.md](../specs/027-concurrency/027-spec.md#L306-L308), [brief.md](2026-12-07-ccc-027-p2-plan.md#L54-L58)**
  - **Defect:** P3 defers kqueue/epoll out of Phase 2 (reversing Phase 1 Decision 2 and the owner's 2026-12-02 spec decision), and P9/P10 retire BYN6013, BYN3217, and BYN3221 (re-recording Phase 1 cases including T164). Both appear only in `brief.md` Questions 2-3, not in `027-plan.md` *Needs decision (phase 2)*, which T200's gate checks.
  - **Suggested change:** Add both decisions to `027-plan.md` *Needs decision (phase 2)* so T200 gates on them.

- **M7 | [027-plan.md](../specs/027-concurrency/027-plan.md#L779-L785), [027-plan.md](../specs/027-concurrency/027-plan.md#L805-L812), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L680-L682), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L702-L704)**
  - **Defect:** P11 cites `t11CheckAttributeList` (`src/semantics/compile.byn:1299`) for `@sendable` on "a type declaration", but `compile.byn:1309-1315` only checks `isStruct` and `isTest`, ignoring `union`, `enum`, and `type distinct`. P9/T220 also leave unspecified whether `workers:` in a library (`kind: .lib`) manifest is rejected (R12: "Libraries never choose an `Io`").
  - **Suggested change:** State in T227 that `t11CheckAttributeList` is extended to all nominal type declarations (`struct`, `union`, `enum`, `type distinct`) and rejects `@sendable` elsewhere with BYN1016; specify in P9/T220 whether `workers:` is disallowed in `kind: .lib` manifests.

#### LOW

- **L1 | [027-plan.md](../specs/027-concurrency/027-plan.md#L885), [027-plan.md](../specs/027-concurrency/027-plan.md#L938), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L632)**
  - **Defect:** Three references cite `T260` for memory bounds, but `T259` is `Bounds` and `T260` is `ThreadSanitizer run`.
  - **Suggested change:** Change `T260` to `T259` at all three sites.

- **L2 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L842-L844)**
  - **Defect:** Coverage table omits T201, T219, T226, T261 from `R14` and T223 from `R12c`.
  - **Suggested change:** Add those task IDs to the `R14` and `R12c` rows.

- **L3 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L10), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L713-L715), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L738-L741), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L759-L762), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L768-L771)**
  - **Defect:** T231 (4 cases), T238 (11 cases), T244 (5 cases), and T247 (5 cases) list 2 cases in `files:` and add the rest in `done when` prose ("added the same way"), violating `027-tasks.md:10`'s 2-file rule.
  - **Suggested change:** Split into 2-case tasks as in Phase 1, or explicitly relax the rule for case-only tasks.

- **L4 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L558-L561), [brief.md](2026-12-07-ccc-027-p2-plan.md#L59-L60)**
  - **Defect:** T157 hedges on whether `laws-check.js --run` can execute a runtime C test. `scripts/selfhost/pre-push-laws.sh:24-26` runs each law's `check:` command via `bash -c`, so a C test invocation works if `laws-check.js` matches.
  - **Suggested change:** Verify `laws-check.js --run` against a `check:` shell command and remove the conditional fallback in T157.

- **L5 | [027-tasks.md](../specs/027-concurrency/027-tasks.md#L713), [027-tasks.md](../specs/027-concurrency/027-tasks.md#L725)**
  - **Defect:** `src/emitter/lowerfiber.byn:182-184` panics on method spawns (`receiver != -1`). T231/T234 check receiver sendability (which passes `diag/` tests), but no Phase 2 task notes or removes the emitter panic for accepted `.compute` method spawns.
  - **Suggested change:** Document method-spawn lowering as out of scope (or add a task for method-spawn thunks).

---

### (5) Owner Decisions Required Before Work Starts (12 total)

**Already in `027-plan.md` Needs decision 1-6 (with judgement):**
1. **Plain `spawn` placement:** Pick **(a)** (parent's worker). Option (b) breaks R2 local borrowing and makes `@threadLocal` worker affinity depend on argument types. Change my mind: if sockets are long delayed and a real non-socket workload needs multi-worker I/O (even then, prefer explicit `scope(workers: .io)`).
2. **`ref` arguments into `.compute`:** Pick **(a)** (reject). R2 exclusivity does not protect a non-thread-safe parent allocator if the child grows a `List`/`Map`/`string` through `ref`. Change my mind: only if restricted to non-allocating fixed-layout `ISendable` referents.
3. **Code overrides for `compute`/`blocking`:** Pick **(a)** (`Io.Evented(workers:, compute:, blocking:)`). Option (b) contradicts R17's explicit text ("code may override any"). Change my mind: if you want to amend R17 to manifest-only.
4. **`bayan audit` sendability baseline:** Pick **(a)** (sorted listing, diff two runs) now, deferring a checked-in baseline to an API-diff spec. Change my mind: if CI needs single-command regression gating in Phase 2 (see also decision 10 below).
5. **Guard and `Arc<T>` value access:** Pick **(a)** (`.value` member) permanently and amend design §6. Transparent forwarding (b) introduces method-name collisions (`unlock`, `share`) and cannot coexist with `.value` under Appendix A's one-spelling rule. Change my mind: if Bayān commits to a general `IDeref` forwarding mechanism across smart handles.
6. **Deadlock detector reach (R18c):** Pick **(a)** (`join`/scope/`AsyncMutex` + whole-program wait). Channel ends move freely across fibers/collections, making per-fiber tracking brittle. Change my mind: if Rein IDE hits partial channel deadlocks in practice.

**Additional decisions not in `027-plan.md` Needs decision:**
7. **P3 dropping kqueue/epoll from Phase 2** (reverses Phase 1 Decision 2 and 2026-12-02 spec decision): Pick **agree with P3** (keep per-worker `poll`, ship kqueue/epoll with sockets), since without sockets each worker polls only a handful of fds. Change my mind: if you want the completion-loop abstraction validated on kqueue/epoll before sockets start.
8. **Retiring BYN6013, BYN3217, BYN3221** (re-recording Phase 1 cases including T164): Pick **agree** (R9 explicitly says `ISendable` replaces BYN3217; BYN6013 is Phase-1-only). Change my mind: if you want BYN3217 kept as a specialized borrow-specific code.
9. **L064 & guard API syntax (`Mutex(move v)` + `g.unlock()` vs L064's `Mutex<i64>.new(0)` + `unlock(move g)`):** Pick **`Mutex(move value)` and method `g.unlock()`** (consistent with Appendix A `T()` and `Sender.close(move this)`) and amend L064 + P15. Change my mind: if you prefer a free function `unlock(move g)` to avoid method-forwarding collisions under decision 5 (b).
10. **`bayan audit` compiling vs staying token-only (H7):** Pick **keep `bayan audit` compiling when checking sendability (or add `bayan audit --api` / `bayan check --sendable`)** rather than silently turning a fast token scanner into a full compiler invocation that fails on broken files. Change my mind: if `bayan audit` is already intended to require a compiling package.
11. **`Atomic<T>` `unique` and `compareExchange` label (M1):** Pick **`struct unique Atomic<T>`** and non-keyword label (e.g. `compareExchange(expect:, to:)`). Change my mind: if you intentionally want `Atomic<T>` to be copyable (not recommended).
12. **Module-level `var` storage prerequisite (H8):** Confirm before approving Phase 2 whether module-level `var` storage already exists; if not, pick **implement module-level `var` storage as an explicit prerequisite before T251/T253** rather than discovering it mid-phase in T248. Change my mind: if `@threadLocal` is restricted to entry-file globals in Phase 2.

{"high":8,"medium":7,"low":5,"owner_decisions":12}
