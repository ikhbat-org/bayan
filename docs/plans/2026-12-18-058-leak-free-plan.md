# Plan: ending the leak cycle in 0.5.8 (and closing it in 0.6)

Status: active (2026-12-18); Neon reviewed the root cause and the task list (ordering, missing owner holes, verifier scope, risk)
Release: unscheduled (part 1 targets 0.5.8, part 2 targets 0.6; set to 0.5.8 after the 0.5.7 cut)
Sources: owner request 2026-12-18 ("put an end to these memory leaks"); Lawh handoff `~/Developer/ikhbat.org/handoff/lawh-leaks-056/README.md`; `docs/memory-leaks.md`; `docs/specs/036-leak-free-by-construction/036-spec.md`; `docs/specs/033-owned-text/033-spec.md`; decision 030 (arena release reverted); Neon (neon-think1) analysis of 2026-12-18

## Why leaks keep appearing

1. **Freeing is opt-in per construct.** Four separate drop paths in the emitter: `List`/`Map` (`ldNoteDrop`, `ldOwnsHeap` in `src/emitter/lowerdrop.byn`), runtime handles (`t81NoteDrop`), narrow `string` locals (`ldNoteTextDecl`) and arenas (only `using let`, `src/emitter/lowerstmt.byn:95-97`). A new type or expression shape leaks until someone adds a case, so every feature brings new leaks.
2. **Temporaries are dropped by allowlist.** `ldMarkTemporary` and `ldMarkCallOperands` skip builtins, `.invoke`, inner calls that `fail`, outer calls whose result is not self-contained (`string`, span, `Owned`, type parameter, handle), loop conditions, `for` iterables and `switch` subjects.
3. **Two types cannot be freed safely yet.** `Arena` is copyable, so an automatic free caused use-after-free and was reverted (decision 030). `string` mixes borrowed and owned text, so a dropped `List<string>` cannot free its strings.
4. **The leak check runs late, on the wrong programs.** LeakSanitizer runs in the release workflow only, over `run/` cases that do not exercise these shapes, with 181+ rows tolerated in `lsan-ratchet.tsv`. Consumers (Lawh, Midad) find the leaks first.

## Part 1, 0.5.8: stop new leaks and fix Lawh's

Order (Neon review): unify the owners first, then default-drop, so the temporary rule is written once over one table.

| # | Task | Spec 036 | State |
|---|---|---|---|
| 1 | **Leak-shape corpus** (`tests/cases/run/leak-shape-*`): an owning temporary (`List`, `Map`, `Owned<dyn I>`, interpolated `string`, `File`, handles) in every operand position (argument, receiver, loop condition, `for` iterable and user iterator, `switch` and `catch` subject) × every outer result kind (`i64`, `string`, `List`, `Owned`, `fails`, closure call, builtin), loops, arenas, Lawh's three probes. Each runs enough iterations for a leak to break its bound and must be 0 bytes under LSan; a shape not fixed yet keeps its case, marked as a known gap, never silently passing | gate | done (lead-ng37; gaps in `scripts/hardening/leak-shape-gaps.tsv`) |
| 2 | **`Arena` is a `unique` handle,** freed at scope exit on every path; copies refused, `move` transfers it, `using let` still works (Lawh #1) | R2 | done (14334a389c, lead-9svp) |
| 3 | **One drop table:** fold runtime handles (`t81Droppable`) and arenas into `ltree.ownsHeap` / `ldReleaseHelper`, and walk handles inside structs, `List`, `Map` and `T?` | R1 | done (2feeaec148; lock and `Arc` payloads worker drop-table, see "Task 3 design") |
| 4 | **Default-drop temporaries:** invert the allowlist in `ldMarkTemporary` / `ldMarkCallOperands`. Every owning rvalue gets a statement-scoped owner unless moved or returned; "may borrow" comes from the borrow checker's lend/escape result, not emitter heuristics (`ldSelfContained`); a borrowed temporary lives to the end of its binding's scope, never past a loop iteration (Lawh #2, `twice(make(n))`) | R1 | steps 1–4 done 2026-12-21: steps 1–3 (Neon, train 102..103, 1e3d0186b5; ASan + LSan clean) covered fresh builtin results (`ldFreshBuiltin`, `ldFreshMember`), fresh composites (`ldFreshComposite`), and builtin arguments (denylist of storing builtins); step 4 replaced `ldSelfContained` in `ldMarkCallOperands`/`ldMarkBoundCall`/`ldVerifyGap` with `semantics.typeMayBorrow` and borrow-checker `callMayKeep`/`callMayStore` summaries (`leak-shape-region-args`). Not a task 4 gap: a `Map<string, _>` stores its keys as views, so a computed key's buffer is kept (Q1400, 0.6) |
| 5 | **Owner holes** listed in `src/emitter/lowerdrop.byn:11-17`: `Owned<T>` (non-`dyn`), `Owned<dyn I>` by-value parameters dropped by the callee, `Result` payloads, error values outside a simple `catch` (R3), `StrBuf`, blocks nested in `scope` bodies, unbound parts of `switch move`, `for` user-iterator spills | R1, R3 | done 2026-12-20, ahead of 4 (Neon, one hole at a time): `Owned<T>` boxes (81), nested `scope` blocks (78), `switch move` parts (87), user-iterator spills (88), error values and `Result` payloads (93). Left for 0.6 by name: a `StrBuf` viewed or passed (Q1380), a `Result` or error value copied, passed or stored in a field, `switch move` parts under `not`/`or`/builtin steps |
| 6 | **Emitter verifier:** after lowering, every `ownsHeap` non-place expression is moved, returned or attached to a cleanup, otherwise an internal error at build time. 0.5.8 scope: the `ownsHeap` types, with a tracked exemption list (`string`, and whatever of 5 is not done) that may only shrink | R1 | done (62, reviewed 74): on in golden runs; off in `bayan test` until Q1415 (0.5.9) |
| 7 | **Landing gate:** the landing queue runs the leak-shape group and every new or changed `run/` case under LSan, plus ASan, on bayan-test01 and refuses any byte; `lsan-ratchet.tsv` may only shrink. Task 4 lands only with ASan + LSan (+ Fil-C where available) green on `leak-shape-*` and `run/` | gate | done (ASan + LSan over `leak-shape-*` and changed `run/` cases in `sanitize.sh --leak-shapes --also`, `in-clone.sh`, `land-branch.sh`) |
| 8 | 0.5.7 notes tell users to write `using let` for arenas, and list the temporary shapes still leaking | — | with the 0.5.7 cut |

Exit bar for 0.5.8 (each checkable): every leak-shape case at 0 bytes except the named known gaps; Lawh's three probes flat over 20,000 iterations except the `List<string>` strings (Part 2); the verifier on for the compiler and std with its exemption list; the ratchet shorter than 0.5.7's.

## Part 2, 0.6: the remaining class

| # | Task | Spec |
|---|---|---|
| 8a | Whatever of task 5 is left, each by name | 036 R1, R3, R5 (`t68Writable` child arenas) |
| 8 | Owned `Text` vs borrowed `string`, with `bayan fix` migration: closes strings in containers, struct fields, error payloads and the last of Q31 | 036 R4, spec 033 |
| 9 | `lsan-ratchet.tsv` to zero rows; the ratchet becomes "no row allowed" | 036 |
| 10 | Nightly generated-program fuzzer under LSan (random nesting of calls, loops, arenas, containers, `catch`) | gate |

## Risks

- **Biggest risk (Neon):** default-drop frees something still borrowed (use-after-free), or extends a temporary past a loop iteration (silent growth). Mitigation: "may borrow" from the borrow checker, lifetimes never cross a loop iteration, and task 4 lands only with ASan + LSan green on the corpus and `run/`.
- A unique `Arena` breaks programs that copy one. Mitigation: a clear diagnostic with `move` or `ref` as the fix, and a `bayan fix` rule if the copies are common in Lawh and Midad.

## Task 3 design

State on 2026-12-20. Commit 2feeaec148 (2026-12-19) already made `ltree.dropsHandle` (src/emitter/ltree/ltree.byn) the one list of runtime handles: `t81Droppable` is a forwarder to it, `ltree.ownsHeap` counts every handle it names (an `Arena` included, spec 036 R2), and `ldReleaseHelper` (src/emitter/cprint/drop.byn) drops a handle through `t86DropCall` wherever it sits, walking struct fields, `List` elements, `Map` keys and values, optionals, tuples, fixed arrays, union payloads and `Result` values. Map overwrite (`m[k] = v`), `remove`, `clear` and list `clear` go through the same helper. So the table and the generator exist; what was left is below.

One predicate, one generator. `ltree.ownsHeap` decides whether a value owns anything a drop must release (heap storage or a handle, at any depth); `ldReleaseHelper` emits the C that releases it, recursing through the same shapes and calling `t86DropCall` for a handle leaf. Every place that frees a value calls these two, never a list of its own.

What this task changes. A lock's or an `Arc`'s `T` was the one container the walk did not enter: `t291PayloadDrops` kept its own short list (a lock, an `Arc`, a `Sender`, a `CancelSource`), and `byn_mutex_free` freed the block without touching the `T`. So an `Arc` of a struct holding a `Sender` kept its channel open forever, and the buffers of a `Mutex<List<T>>` or `Arc<Map<K, V>>` leaked. Now `t291PayloadDrops` is `ltree.ownsHeap`, the last `Arc` handle's drop runs `ldReleaseHelper` on its `T`, and a `Mutex<T>` or `AsyncMutex<T>` whose `T` owns something gets a `bynh_mutex_free_<T>` helper that releases the `T` before the block is freed. The `T` was relocated into `byn_general` by `t246Shared`, so the release frees exactly the copy the lock holds; strings stay out (Q31, Part 2).

What stays split, and why. A handle local still drops through its own cleanup (`.dropHandle`, `t81NoteDrop`) and other owning locals through `.releaseLocal`: the handle path has placement rules a merge would have to keep (a `File` or `Arena` in a `scope` body waits for the join, a `Child` drop is a suspend point, `move` clears the pointer). Both end in the same C (`t86DropCall`), so this is a split in cleanup kinds, not in the table. `ldHoldsFile` is a second walk over the same shapes for one question (does the value hold a `File`, which decides whether a `scope` body may release it); folding it into a parameterized `ownsHeap` walk is a follow-up. A `Task<T>` stays out of the table: its scope frees it.

Cases: `run/file-container-drop-closes` (a `File` in a struct field, `List` elements, a `Map` value written over and dropped, an optional dropped and set to `null`) and `run/arc-mutex-payload-drop` (a `Sender` in a struct in an `Arc`, `Sender`s in a list in a `Mutex`, list buffers in a `Mutex` and an `Arc<Map>`). A `File` cannot sit in a lock or an `Arc` (BYN6017), so the shared containers are observed through channels and LSan.
