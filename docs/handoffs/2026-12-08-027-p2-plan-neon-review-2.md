# 027 Phase 2 plan: Neon re-review (2026-12-08)
Status: addressed by the CCC session on feat/027-p2-plan-ccc (see the brief's Status line, `P2PLAN REVISED-2`); owner decisions open
Release: unscheduled (Phase 2 is after 0.5.0)
Sources: `docs/specs/027-concurrency/027-plan.md` (Phase 2 — Draft), `027-tasks.md` (Phase 2), the first review
Reviewed: feat/027-p2-plan-ccc 6122a2bdd8 against the first review (2026-12-08-027-p2-plan-neon-review.md). Reviewer: Neon (agy gem-think).

To the CCC session: fix the open H5 and M2 remainders and NH1, NM1, NM2 in place. For NM3, phrase each listed task "per Needs decision N" and gate T154 on T200; do not pick answers. Push, then end with `P2PLAN REVISED-2 <sha>` in the brief's Status line.

### Status of Earlier HIGH and MEDIUM Findings

- **H1** (`IShareable` soundness for `Mutex`/`AsyncMutex`/`Arc`/`Sender`/`Span`; `Mutex<NonSendable>` check): **fixed** - [027-plan.md], [027-tasks.md], [027-tasks.md] (T224, T274).
- **H2** (`t68Shape` and `t68Relocate` updates for new `ISendable` types): **fixed** - [027-plan.md], [027-tasks.md] (T270), [027-tasks.md] (T271). (The added `@sendable because` shape rule introduces a new contradiction; see NM1.)
- **H3** (`provide io: Io.Evented(workers:)` lowering and dynamic `< 1` trap): **fixed** - [027-plan.md], [027-tasks.md] (T266), [027-tasks.md] (T268).
- **H4** (L064 vs Plan P15/Diagnostics vs Data/interfaces `Mutex`/`unlock` syntax): **fixed** - [027-plan.md], [027-plan.md], [027-plan.md], [027-tasks.md], [027-tasks.md]. (T154's gating on Needs decision 9 is tracked in NM3.)
- **H5** (Broken/missing dependencies and dangling leaves): **partly fixed** - [027-tasks.md] (T235, T271, T238). Dangling leaves, T201->T248, T210->T273, T217, T223->T214/T215/T238, T232->T238, T254->T238, T259->T205, T260, and T262 are fixed. **Remaining open HIGH:** neither T235, T238, nor T271 depends on **T221** (`src/emitter/cprint/program.byn`, which emits `byn_worker_start(io, compute)` and `byn_worker_stop()` around `main`), so T238, T271, and transitively T223, T232, T247, and T282 can run before `main` ever starts the compute pool. **Suggested change:** add `T221` to T235's `after:` list (or to T238 and T271).
- **H6** (Worker shutdown/join lifecycle): **fixed** - [027-plan.md], [027-tasks.md] (T267), [027-tasks.md] (T268).
- **H7** (`bayan audit` token-only vs T230 sendability listing): **fixed** - [027-plan.md], [027-plan.md], [027-tasks.md] (T230).
- **H8** (Module-level `var` storage prerequisite): **fixed** - [027-plan.md], [027-plan.md] (Needs decision 12), [027-tasks.md] (T248), [027-tasks.md] (T263-T265). (The new `Mutex<T>` constant-initializer design gap is tracked in NM2.)
- **M1** (`Atomic<T>` `unique` and `compareExchange` label): **fixed** - [027-plan.md], [027-plan.md], [027-plan.md].
- **M2** (Missing explain pages, `lands with:`, and `files:` entries): **partly fixed** - [027-tasks.md] (T250), [027-tasks.md] (T275), [027-tasks.md] (T252, T253). Explain pages, `lands with:`, T279 (`effects.byn`), and the T249/T250 split are added. **Remaining open MEDIUM:** T250's `files:` omits `src/semantics/types.byn` (required to add the `Atomic<T>` handle kind, unlike T241/T249); T252 and T253 omit `src/semantics/codes.byn` and their explain pages from `files:`; T275 omits `runtime/bayan-rt.h` (despite `027-plan.md:1051` placing `byn_arc` in `runtime/bayan-rt.h`). **Suggested change:** add those missing files (splitting T252/T253 into code + case/page tasks under the 2-file rule if needed).
- **M3** (Missing `Io.Simulated` test blocks, T245 C test, manifest/CLI test): **fixed** - [027-tasks.md] (T281), [027-tasks.md] (T272), [027-tasks.md] (T273), [027-tasks.md] (T286).
- **M4** (Untestable `done when` lines on original 10 tasks + T220/T224/T222): **fixed** - [027-tasks.md], [027-tasks.md], [027-tasks.md].
- **M5** (T246 lowering shared places before `Arc`/`@threadLocal` exist): **fixed** - [027-tasks.md] (T246), [027-tasks.md] (T275), [027-tasks.md] (T264).
- **M6** (P3 kqueue/epoll deferral and code retirements omitted from *Needs decision*): **fixed** - [027-plan.md], [027-tasks.md].
- **M7** (`@sendable` on non-struct nominal types; `workers:` in `kind: .lib` manifests): **fixed** - [027-plan.md], [027-plan.md], [027-tasks.md] (T220, T269), [027-tasks.md] (T227, T283).

---

### New Findings Introduced by the Revision

#### HIGH

- **NH1 | [027-tasks.md], [027-tasks.md]**
  - **Defect:** Circular `lands with:` / `after:` deadlock between T250 and T282. T250 (`Atomic<T>` type) declares `lands with: T282`, while T282 (`Arc` and `Atomic` cases) declares `after: T275, T276, T238` and `lands with: T250`. Because T279, T224, T225, T234, T235, T238, T274, T275, and T276 all depend (directly or transitively) on T250, T250 cannot land before T282 while T282 cannot run until T250 and ~20 downstream tasks have landed. This happened because T282 bundles the compile-time `diag/atomic-type-not-supported` + `AtomicTypeNotSupported` page with the runtime `run/arc-shared-read` and `run/atomic-counter` cases.
  - **Suggested change:** Split `diag/atomic-type-not-supported.{byn,diag}` and the `AtomicTypeNotSupported` page into a dedicated task (`after: T250 - lands with: T250`), and remove `lands with: T250` from T282.

#### MEDIUM

- **NM1 | [027-plan.md], [027-plan.md], [027-tasks.md]**
  - **Defect:** P10 (`027-plan.md:827-829`) and T228 (`027-tasks.md:764-765`) reject any `@sendable because` type that contains a field with `t68Shape == -1`. At `213dd77be6` (`src/semantics/region2.byn:2668`), `t68Shape` returns `-1` for `Child`, `ChildStdin`, and `ChildReader` (and has no case for future C pointers `T*`). This directly contradicts P11 line 841 ("makes the type sendable whatever its fields hold") and line 845 ("until then [spec 023 #17] the clause admits only the built-in non-sendable handles"): only `Receiver<T>` has shape 0, so `@sendable because` would reject `Child`/`ChildStdin`/`ChildReader` in Phase 2.
  - **Suggested change:** Give runtime-heap handles (`Child`, `ChildStdin`, `ChildReader`, and future `T*`) `t68Shape == 0` (matching P10's own rationale for `.receiver`: relocation shape is separate from thread-crossing derivation), and revise P11 line 841 to state that `@sendable because` still requires fields to be relocatable (rejecting `Owned<T>` and borrows).

- **NM2 | [027-plan.md], [027-plan.md], [027-tasks.md]**
  - **Defect:** Under Needs decision 12 (a), P17 and T263-T264 specify that a module-level `var` of type `Mutex<T>` compiles to "one C global each, constant initializer only" (§4.2 "no runtime static initializers"). However, P10 (`027-plan.md:826`) and P12 (`027-plan.md:850, 1020`) represent `Mutex<T>` as a heap-allocated `byn_mutex*` created by `Mutex(move value) uses alloc`. A heap allocation cannot be emitted as a C static constant initializer, so design §6's `var buckets: Mutex<Map<ApiKey, Bucket>> = Mutex([])` cannot lower as T264 specifies. (Minor: T263 and T264 also omit a forward reference to T265 in `done when`.)
  - **Suggested change:** Specify a static-initializable C representation for module-level `Mutex<T>` (e.g., an inline static `byn_mutex` initialized with `PTHREAD_MUTEX_INITIALIZER`/`SRWLOCK_INIT` and constant-initialized payload `T`, whose pointer/handle refers to that static storage with no drop) or restrict constant-initialized module-level `Mutex<T>` accordingly and test it in T265; add `T265` to T263/T264's `done when`.

- **NM3 | [027-tasks.md], [027-tasks.md], [027-tasks.md], [027-tasks.md], [027-tasks.md], [027-tasks.md]**
  - **Defect:** Tasks assume answers to open owner decisions:
    - **T154** (`enact L064`, `027-tasks.md:551-553`) has `after: T2` (not `after: T200`) and hardcodes Needs decision 9 (a) (`Mutex(move value)` and `g.unlock()`), so it can run and enact L064 before the owner decides 9.
    - **T218** and **T266** have no conditional hook for Needs decision 3 (a) (`compute:`/`blocking:` overrides on `Io.Evented`).
    - **T280** and **T226** unconditionally retire BYN3217 and re-record `channel-borrowed-item`/`chunk-crosses-channel` without handling Needs decision 8 (b) (keeping BYN3217).
    - **T241**, **T242**, and **T246** hardcode Needs decision 9 (a) (`Mutex(move value)`, `g.unlock()`), and **T250** hardcodes Needs decision 11 (a) (`unique`), rather than phrasing "per Needs decision N".
    - **T252** and **T254** omit the "under Needs decision 12 (a); under 12 (b) closed with the owner's note" guard that T263-T265, T251, and T253 include.
  - **Suggested change:** Gate T154 on `T200` (with `done when` phrased "per Needs decision 9"), add conditional phrasing to T226/T280 (decision 8), T241/T242/T246 (decision 9), T250 (decision 11), and T252/T254 (decision 12), and note where decision 3 (a) extends T218/T266.

---

### Owner Decisions Check

- All 12 owner decisions are listed under [027-plan.md] *Needs decision (phase 2)* and gated by T200 ([027-tasks.md]).
- Tasks assuming an answer before resolution: T154 (bypasses T200, assumes 9 (a)); T218/T266 (assume 3 (b)); T226/T280 (assume 8 (a)); T241/T242/T246 (assume 9 (a)); T250 (assumes 11 (a)); T252/T254 (assume 12 (a)). Details in NM3.

{"fixed":13,"open_high":1,"open_medium":1,"new_high":1,"new_medium":3}
