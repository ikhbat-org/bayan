# Wave 2 Audit — Section 3: Semantics Types & Effects (`src/semantics/` excl. `region*.byn`)
Status: in progress (fix branch `fix/w2-sem`)
Release: 0.5.11
Sources: subagent `1e02ca2e-3113-4b75-b7de-5f0bfd16837b` (`Gemini Neon (High)`) against `43005dca6c`

Verdict: **REQUEST CHANGES — 7 HIGH, 3 MED** across `src/semantics/` (excluding `region.byn` and `region2.byn`).

---

## Findings

1. **`W2-SE-1` [HIGH] `src/semantics/declare2.byn:1265-1302` (`cycle`) — Recursive by-value struct bypass**
   - **Issue:** Missing `.result` and `.untrusted` arms let by-value recursive types bypass `recursiveByValue` → infinite-size C struct.
   - **Repro:** `struct S { Result<S, IoError> r }` or `struct S { Untrusted<S> u }`.
   - **Fix:** Append `c.resultTypes[idx].value`/`.error` and `c.untrustedTypes[idx]` to `parts`.

2. **`W2-SE-2` [HIGH] `src/semantics/generators.byn:881-915` (`heldGenerators`) — Recursive generator state bypass**
   - **Issue:** Missing `.unionType`, `.result`, `.untrusted`, `.state`, `.errorSet`, and `.errorUnion` arms let a non-droppable generator cycle bypass `checkGeneratorCycles` → infinite-size state struct.
   - **Repro:** `union W { case s(Seq<i64>) }; Seq<i64> g() { ... let W w = ...; yield 0 }`.
   - **Fix:** Recurse into those container kinds (with `seen` guard).

3. **`W2-SE-3` [HIGH] `src/semantics/compile.byn:1079,2833-2842` (`t11PropertyBounds`) — Stack overflow on cyclic `type distinct`**
   - **Issue:** `t11DeclarePairwise` runs before `checkStructShape` (`compile.byn:1185`), and `t11PropertyBounds` recurses on `type distinct` targets without a `seen` guard → stack overflow.
   - **Repro:** `type A = distinct B; type B = distinct A; property "p"(A x) {}`.
   - **Fix:** Pass a `seen` list and return `false` on cycles.

4. **`W2-SE-4` [HIGH] `src/semantics/types.byn:1414-1444` (`occurs`) — Open generic types misclassified as closed**
   - **Issue:** Missing `.untrusted`, `.pointer`, `.range`, and `.result`'s `.error` breaks generic inference (`calls.byn:1637`) and makes `structIsGeneric`/`functionIsGeneric` (`symbols.byn:958-995`) return `false` for open types.
   - **Repro:** `void f<T>(Untrusted<T> x) {}` or `Box<Untrusted<T>>` / `Box<T*>` / `Box<Result<i32, T>>`.
   - **Fix:** Add the missing arms and check `c.resultTypes[...].error`.

5. **`W2-SE-5` [HIGH] `src/semantics/effects.byn:136,1126-1178` (`analyzeEffects`, `t42HoldsChild`) — Dropped `Child` misses `suspend` effect**
   - **Issue:** `t42HoldsChild` omits `.result`/`.errorSet`/`.errorUnion`, and `analyzeEffects` skips `functionIsInstance` while `t42HoldsChild` returns `false` for `.typeParam` (`t23Visible:583` reads the template) → dropped `Child` misses `suspend` (violates `BYN6003`/`BYN6413`/`BYN8443`/`BYN9104`).
   - **Repro:** `void f(move Result<Child, IoError> r) {}` or `void f<T>(move T x) {}` called with `Child`.
   - **Fix:** Handle `.result`/`.errorSet`/`.errorUnion` in `t42HoldsChild` and propagate `suspend` for instances whose substituted `move`/`ref` params hold `Child`.

6. **`W2-SE-6` [HIGH] `src/semantics/ownership.byn:1517-1525,1579-1617` (`t24CheckHandler`, `t24AllocatingFunction`) — Panic/cleanup allocation check bypass**
   - **Issue:** `t24AllocatingFunction` omits 19 allocating builtins present in `t23Builtin` (`effects.byn:1219-1255`: `ioOpen`, `ioCreate`, `ioCreateFile`, `ioAppend`, `ioOpenUntrusted`, `ioMap`, `fileReadAll`, `fileReadAllBytes`, `signalsOpen`, `ioStart`, `ioStdinReadLine`, `childReaderReadLine`, `senderSend`, `senderTrySend`, `cancelSourceNew`, `channelOpen`, `mutexNew`, `asyncMutexNew`, `arcNew`), and `t24CheckHandler` ignores `c.allocates[fn]` for user calls (unlike `t24CheckCleanupEffects:1427`).
   - **Repro:** `defer panicking { helper() }` or `Panic.handler = helper` where `helper` allocates.
   - **Fix:** Sync builtin list and check `c.allocates[callee]`/`c.usesSuspend[callee]`.

7. **`W2-SE-7` [HIGH] `src/semantics/ownership.byn:664-671` (`t24Expr` `.call`) — Narrowed unique handle use-after-move**
   - **Issue:** `moveThis` checks `t24IsMovable(receiver)` without `t24StripConversions` (unlike line 672). For a narrowed unique builtin (`empties == true`), `t24CheckConsumed:979` returns without marking the local moved → use-after-move missed.
   - **Repro:** `Child? ch = ...; if ch is not null { ch.wait(); ch.wait(); }`.
   - **Fix:** Strip conversions before `t24IsMovable` and `bLocals` lookup.

8. **`W2-SE-8` [MED] `src/semantics/heldacross.byn:54-76,151-162,246-261` (`checkHeldAcross`) — Lock guard held across `suspend` gaps**
   - **Issue:**
     - (a) `t243MayLock`/`t243HoldsGuard` ignore guards inside tuples/structs/results (`let p = (m.lock(), 1); Fiber.sleep(...)`);
     - (b) `t243Suspends` misses `Child` locals inside `defer` bodies (drop suspends while outer guards stay live);
     - (c) `.breakStmt`/`.continueStmt` uses innermost `w.loops` instead of jump target for labeled loops.
   - **Fix:** Walk aggregate types, detect `Child` decls in `t243Suspends`, and key loop stacks by `JumpTarget`.

9. **`W2-SE-9` [MED] `src/semantics/heldacross.byn:526-539` (`t276CopyRoot`) — Atomic mutation through narrowed copy**
   - **Issue:** Omits `.conversion`, so a narrowed borrowed `S?` bypasses `checkAtomicThroughCopy` (mutating a copy).
   - **Repro:** `if s is not null { s.count.add(1) }` where `s` has `borrowsSubject`.
   - **Fix:** Add `case .conversion: return t276CopyRoot(ref c, for: c.bConversions[i].operand)`.

10. **`W2-SE-10` [MED] `src/semantics/express3.byn:1798-1862` (`bindWith`) — `@cLayout` function-pointer check skipped in `with`**
    - **Issue:** Skips `cFunctionFieldOfField` / `checkCFunctionFieldValue` (present in `bindStructLiteral:1710-1715`), allowing `s with { cb: ... }` to bypass the `@cLayout` C function-pointer check.
    - **Fix:** Run `checkCFunctionFieldValue` on updated fields.

---

## Scope & Verification Notes

- Settled decision Q187 (interface getter witness skip, locked in Wave 1 `M5`) intentionally excluded.
- `binder2.byn` `bindWhileLet` verified safe (wrapped at lines 575–596 with `endLoopNarrowings`/`checkBackEdge`).
