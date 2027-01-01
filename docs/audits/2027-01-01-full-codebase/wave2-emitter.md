# Wave 2 Audit — Section 5: C Emitter (`src/emitter/`)
Status: in progress (fix branch `fix/w2-emitter`)
Release: 0.5.11
Sources: subagent `7b35cc36-5dcf-4c89-b75d-8e7d6a303e98` (`Gemini Carbon (High)`) against `43005dca6c`

Verdict: **REQUEST CHANGES — 1 HIGH, 3 MED** across `src/emitter/` (cross-checked against `runtime/bayan-rt.c` and `src/semantics/`).

---

## Findings

1. **`W2-EM-1` [HIGH] `src/emitter/cprint/drop.byn:399-405` (`ldResultReleaseHelper`) — Helper-name collision between shared and non-shared `Result` error types**
   - **Issue:** `name` is `bynh_rel_{key(type)}_e{tag}`: `key` drops the `error` type for `.result`, and `errorHelperTag` keys only on `errorOwningVariants(error)`, while `c.sharedErrors` is keyed by the full `Result` `Type` handle (`src/emitter/lowererror.byn`).
   - **Repro:** `error E1 { hold(List<i64>) }; error E2 { empty }` with `Result<List<i64>, E1>` in `c.sharedErrors` (built from a copied error local) and `Result<List<i64>, E1 | E2>` not shared (built only from fresh `E1.hold(...)`). Both resolve to the same `bynh_rel_res_list_i64_e_<code_of_E1.hold>`: non-shared emitted first causes double-free/UAF on the shared `Result`'s error payload; shared emitted first leaks the non-shared error payload.
   - **Fix:** Include sharedness in the helper name (`let s = c.sharedErrors.contains(type) ? "_s" : ""` → `bynh_rel_{key}_e{tag}{s}`).

2. **`W2-EM-2` [MED] `src/emitter/cprint/types.byn:316-318` (`t7SlotSignature`) & `:524` (`t7VtableThunks`) — Interface vtable slot signature ignores inline `Atomic<T>` pass-by-pointer**
   - **Issue:** `t7SlotSignature` checks only `modifier == .refKeyword || .outKeyword`, unlike `frameSignature` (`src/emitter/cprint/func.byn`, `semantics.paramByPointer`) and `t7FunctionSignature` (`types.byn`, `semantics.typeByPointer`), and `t7VtableThunks` forwards `a{k}` verbatim to the witness function.
   - **Repro:** `struct S { Atomic<i64> n }; interface I { void inc(S s) }; struct Impl : I { void inc(S s) { s.n.add(1) } }`, called via `dyn ref I` (or a closure interface with such a parameter). Emits invalid C: slot takes `S` by value while witness expects `S*`.
   - **Fix:** Replace `byRef` in `t7SlotSignature` with `semantics.paramByPointer(ref c, by: parameters[k])`.

3. **`W2-EM-3` [MED] `src/emitter/cprint/builtin.byn:437` (`listReplace`) — Three emitted-C UB bugs in `bynh_replace_*`**
   - **Issue:**
     - (a) `end = at.item3 ? at.item2 + 1 : at.item2;` — signed `int64_t` overflow UB before `byn_slice_check` (compare `listRemoveThrough` checking `l->len - 1` before `end++`).
     - (b) `int64_t len = l->len - (end - start) + items.len;` — unchecked signed `int64_t` overflow before `byn_list_reserve` (compare `listAppendAll`/`listReserve`).
     - (c) `items.len > 0 && items.ptr >= l->ptr && items.ptr < l->ptr + l->cap` — omits `l->ptr &&`, comparing against `NULL` when replacing into an empty list (compare `listAppendAll`, which guards `l->ptr &&`).
   - **Repro:** `xs.replace(0..=i64.max, [1])` or `[].replace(0..0, [1])` (and oversized `items`).
   - **Fix:** Validate `at.item2` against `l->len - 1` before `+ 1`; guard `items.len > INT64_MAX - (l->len - (end - start))`; add `l->ptr &&` before the overlap check.

4. **`W2-EM-4` [MED] `src/emitter/cprint/split.byn:126-135` (`splitTypeSuffix`) & `:149` (`errorSymSuffix`) — `--split-c` name collisions on generic/cross-module `error E<T>` types**
   - **Issue:** `splitTypeSuffix` returns only unqualified `.name` for `.structType`/`.enumType`/`.unionType` (dropping module `cName` and generic `typeArgs`).
   - **Repro:** `--split-c` with `error Bad<T> { failed(T x) }` instantiated for `Box<i64>` and `Box<string>` (or `modA.Foo` and `modB.Foo`) emits duplicate `BYN_ERR_<mod>__Bad_Box__failed` macros and duplicate union members `e_<mod>__Bad_Box__failed` in `struct byn_err` → invalid C.
   - **Fix:** Include module `cName` and recursive `typeArgs` in `splitTypeSuffix`.

---

## Scope & Verification Notes

- Verified non-bugs (not reported): `t68Relocate` on maps (`byn_map_copy` in `runtime/bayan-rt.c:5129-5157` compacts dead slots), `t56JoinHelper` kept tasks (`byn_task_keep` marks `joined` and `byn_task_join` panics on re-join), `listquery.byn`/`callbacks.byn` helper keys (semantics always uses empty `effects`), `t6ExternWrapper` `t{i} = NULL` (`out` is the only modifier allowed on `extern c`), `out == NULL` in `ioReadFile`/`hexDecode`/etc. (`lowerFailingCall` always supplies a temp for non-void failing calls).
