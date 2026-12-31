# 2026-12-31 — Plug 4 LSan leaks, update 0.5.10 ratchet rows, and refresh `emit/run-c.sha256`

## Summary
- Fixed 4 real memory leaks surfaced by WSL `lsan` preflight:
  1. `assert-diff-array` (1612B/12): added `byn_panic_with_diff_bufs` in `runtime/bayan-rt.{h,c}` (synced to `bootstrap/bayan-rt.{h,c}` and `src/driver/runtime.byn`) and updated `diffPanic` in `src/emitter/cprint/func.byn` to release all 4 `byn_strbuf_temp` writers before `longjmp`.
  2. `std-set` (272B/5): allowed `.map` in `src/emitter/lowerkeep.byn` `.forStmt` and `.mapRemove` in `src/emitter/lowerdrop.byn` `ldBorrowReadOnly` so `Set<T>.subtract` passes `ldReadsOnly` soundly and drops temporary `Set` arguments.
  3. `optional-chaining` (32B/1): added `ldIsOptionalChain`/`ldOptionalChainNoStore` in `src/emitter/lowerdrop.byn` so temporary `?.` subjects drop cleanly without double-freeing locals or escaping borrows.
  4. `extern-c-variadic` (70B/3): added `.utf8Decode` to `ldReadsText` in `src/emitter/lowerdrop.byn`.
- Added the 5 new 0.5.10 Spec 033 unowned-`string` test cases (`fiber-own-arena-handles`, `file-append`, `for-range-local`, `fs-rename-same-file`, `io-map`) to `scripts/hardening/lsan-ratchet.tsv`.
- Regenerated `bootstrap/bayan.c`, `tests/cases/emit/run-c.sha256`, and `tests/cases/FREEZE.tsv`.

## Verification
- `wp1 regen` (`rc=0`, 173s) + `stage2` build on `wp1` WSL.
- Targeted `sanitize.sh --lsan` on `wp1` WSL with `stage2`: `assert-diff-array`, `std-set`, `optional-chaining`, `extern-c-variadic` all `1 passed, 0 failed; leaking 0 keys, 0 bytes; over ratchet 0`.
- `emit/run-c` updated and verified green on `wp1` WSL.
