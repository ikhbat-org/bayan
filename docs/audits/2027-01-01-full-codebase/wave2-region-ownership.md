# Wave 2 Audit — Section 4: Region & Ownership (`src/semantics/region.byn`, `region2.byn`, `ctx.byn`)
Status: in progress (fix branch `fix/w2-region`)
Release: 0.5.11
Sources: subagent `8cdf11a3-b805-448d-818a-37d28acaa3b9` (`Gemini Neon (High)`) against `43005dca6c`

Verdict: **REQUEST CHANGES — 6 HIGH, 1 MED** across `src/semantics/region.byn`, `src/semantics/region2.byn`, and `src/semantics/ctx.byn`.

---

## Findings

1. **`W2-RG-1` [HIGH] `src/semantics/region2.byn:1611,1645-1657,1799,1834,455-465` — Function-value (`isInvoke`) `ref`/`out` error-lending bypass (`H3` gap)**
   - **Issue:** `addFailures` emits `StorePair{source:k, target:regionError}` with `lends:false`; `addLends` emits `lends:true` for `regionResult` only; `checkLambdaStores` and `checkFunctionRef` skip `pair.target < 0`; `callBorrow` calls `t41LentArgument` only if `pair.lends`.
   - **Repro:** `Span<i64> esc((ref List<i64>) -> i64 fails SpanErr f) { var xs=[1]; f(ref xs) catch(e) { return e.s }; return [] }` with `f` doing `fail SpanErr.e(xs.span)` → dangling `Span`, 0 diagnostics.
   - **Fix:** In `addLends` (`region2.byn:1645-1657`), also emit `StorePair{source:k, target:regionError, lends:true}` for `ref`/`out` params when `failureType(ref c, for: fn) is not null`.

2. **`W2-RG-2` [HIGH] `src/semantics/region2.byn:2929,4919,5286` (vs `4970,1303,4106,6032`) — `.ownedValue`/`.guardValue`/`.arcValue` missing in `storeRoot`/`isThisRooted`/`storedView` (`H4` & loan bypass)**
   - **Issue:** `.ownedValue`/`.guardValue`/`.arcValue` are omitted in `storeRoot` and `isThisRooted`, and `.ownedValue`/`.arcValue` are omitted in `storedView`.
   - **Repro:**
     - (a) `void f(ref Owned<Inner> b) { b.value.views.append(b.value.xs.span); b.value.xs.append(99) }` (`storeRoot==-1`, `storedView==b.value`, `storeThrough` has `holders==[]`, skips `t41StoredInOwner` & loans → UAF).
     - (b) `void g(ref Owned<List<Span<i64>>> b, ref List<i64> xs) { b.value.append(xs.span); xs.append(99) }` (no loan on `xs` → UAF).
     - (c) `void h(ref Mutex<Inner> m, ref StrBuf buf) { let g=m.lock(); g.value.s=buf.asString(); buf.append("x") }` (`storedView(g)==-1`, skips `storeThrough` & `r.summary` → no loan, no `buf->m` summary).
   - **Fix:** Add `.ownedValue`/`.guardValue`/`.arcValue` to `storeRoot` & `isThisRooted`, `.ownedValue`/`.arcValue` to `storedView`, and propagate `.guardValue` stores to `r.locals[g].owners` in `r.summary`.

3. **`W2-RG-3` [HIGH] `src/semantics/region2.byn:326,350-354` — `BYN3326` `refAndValue` misses `recv` vs `ref`/`out` arg aliasing**
   - **Issue:** For `k == -1`, lines `350-354` skip `fieldJ` absent from `changedFields(fn)` even when `byRef` is true; for `k >= 0`, line `326` never checks `j == -1` (`recv`).
   - **Repro:** `struct S { xs: List<i64> }` with `i64 evil(ref List<i64> out) { let sp=this.xs.span; out.clear(); return sp[0] }`; `var s=S{xs:[42]}; s.evil(ref s.xs)` (or `out s.xs`) → UAF, 0 diagnostics.
   - **Fix:** Do not skip `byRef` args at `350-354` when `touchedFields(fn)` includes `fieldJ` or is `null`; for `k >= 0`, also check `j == -1` against `touchedFields(fn)`.

4. **`W2-RG-4` [HIGH] `src/semantics/region.byn:2000-2013` — `builtinBorrow` omits `.mapCopy`/`.strBufCopy` from no-arg allocating switch**
   - **Issue:** Both `.mapCopy` and `.strBufCopy` are omitted from the no-arg allocating switch (`2009-2011`), though present in the `argExprs.length > 0` switch (`2000`). Both fall to `default:` returning `receiver` without `r.contexts[last]`.
   - **Repro:** `Map<string,i64> leak(Map<string,i64> m) { using let a=Arena(); provide allocator: a { return m.copy() } }` (same for `StrBuf.copy()`) → escapes freed arena `a`.
   - **Fix:** Add `.mapCopy` and `.strBufCopy` to `region.byn:2009-2011`.

5. **`W2-RG-5` [HIGH] `src/semantics/region2.byn:671-695` (vs `1895`) — `callBorrow` omits `.fileReadAll` from ambient-allocator union list**
   - **Issue:** `callBorrow` omits `.fileReadAll` from the ambient-allocator union list despite `t41BuiltinFresh` (`1895`). Non-`List` results (`containsList == false` at `667`) lose the arena region.
   - **Repro:** `using let a=Arena(); provide allocator: a { return f.readAll() }` → escapes freed arena `a`.
   - **Fix:** Add `|| builtin == .fileReadAll` at `region2.byn:672-693`.

6. **`W2-RG-6` [HIGH] `src/semantics/region2.byn:2403-2452,6431-6452`, `src/semantics/region.byn:1199-1203` — Non-place allocator expressions dropped in `allocatorRoots`**
   - **Issue:** `allocatorRoots` returns `(true, [])` for non-place allocator expressions (calls, builtins, span indexes); `checkSpawnBorrows` never reads `exprRegions(allocator)`, and `contextStmt` stores those empty `roots` into `r.contextRoots` (skipping the reverse-drop-order check at `region2.byn:2278-2285`).
   - **Repro:** `scope { { using let a=Arena(); provide allocator: asAlloc(ref a) { spawn worker() } } }` (`worker` allocates) → `a` freed while `worker` runs.
   - **Fix:** Union `exprRegions(allocator).owners` (and check `.regions` depths vs `scope`) in `checkSpawnBorrows` (`6431-6452`) and include them in `r.contextRoots` (`region.byn:1201-1203`).

7. **`W2-RG-7` [MED] `src/semantics/region2.byn:6503-6504,6524-6525,6545-6546,6177-6182,7264-7317` — `spawnJoinEnd` shortens `borrowEnd` past early-exit `defer`**
   - **Issue:** `spawnJoinEnd` shortens `borrowEnd` to `t.join().end` without accounting for early exits before `t.join()` running an earlier `defer` (whose `runsAt` is `block.end - 1 >= borrowEnd`, so skipped).
   - **Repro:** `scope { var xs=[1,2]; let t=spawn reader(xs); defer { xs.append(3) }; if cond { return }; let _=t.join() }` → `defer` mutates `xs` before `scope` joins `t`.
   - **Fix:** Do not shorten `borrowEnd` past `end` for deferred statements (or when any `defer`/early exit/`try` sits between `spawn` and `t.join()`).

---

## Scope & Verification Notes

- Verified clean (no regressions in Wave 1 fixes): `M6` (`closureLambdas`/`closureProvenance`/`closureLends`/`lambdaLends`), `H2` (`checkLambdaStores` aside from `W2-RG-1`), and `F1`/`F2` (`keyReserved`/`ownerEncloses`/`callbackHandlerOwner` aside from `W2-RG-6`).
