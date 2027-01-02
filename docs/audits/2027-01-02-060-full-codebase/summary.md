# 2027-01-02 Full-Codebase Audit (Post-0.6.0 / `dev` @ `0d2ed428ad`) — Summary & Status

Status: fixed (42/43 findings fixed on `fix/061-audit-all` for `0.6.1`; 1 LOW `RT-L4` tracked for owner approval)
Release: 0.6.0
Sources: src/, runtime/, tools/, docs/
Base commit: `0d2ed428ad` (`dev`)
Auditors: 5 parallel resumable `claude-worker` (`claude-opus-5-6`) sessions (`audit-060-frontend`, `audit-060-semantics`, `audit-060-emitter`, `audit-060-driver`, `audit-060-runtime-std`)

## Aggregate Counts

| Section | Worker Key | HIGH | MED | LOW | Total |
|---|---|---:|---:|---:|---:|
| Frontend (`src/lexer/`, `src/parser/`) | `audit-060-frontend` | 3 | 2 | 4 | 9 |
| Semantics (`src/semantics/`) | `audit-060-semantics` | 2 | 2 | 2 | 6 |
| Emitter (`src/emitter/`) | `audit-060-emitter` | 0 | 3 | 1 | 4 |
| Driver, Sabk & Tools (`src/driver/`, `src/sabk/`, `tools/`) | `audit-060-driver` | 2 | 7 | 6 | 15 |
| Runtime & Std (`runtime/`, `lib/std/`) | `audit-060-runtime-std` | 1 | 4 | 4 | 9 |
| **Total** | | **8** | **18** | **17** | **43** |

## Master Findings & Status Table

| ID | Section | Severity | Location | Summary | Status | Fix Commit(s) | Regression Test(s) |
|---|---|---|---|---|---|---|---|
| `FE-H1` | Frontend | HIGH | `src/parser/decls.byn:196,400`, `src/parser/parser.byn:406-418` | Attribute rollback drops `BYN1305` while leaving `depthExceeded` set, silently accepting broken files | Fixed | `d22cfff335`, `1544c821f7` | `tests/cases/diag/parse-attribute-depth-rollback.byn`, `src/parser/parser-t29.test.byn` |
| `FE-H2` | Frontend / Sem | HIGH | `src/parser/exprs.byn:275-281`, sema catch filter | `catch (a.b) - 1` parses `(a.b)` as filter and `-1` as fallback without rejecting non-error-variant filter in sema | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/catch-filter-not-variant.byn` |
| `FE-H3` | Frontend | HIGH | `src/lexer/lexer.byn:473-499`, `src/driver/format.byn:588-642` | `bayan format` (`lineComments` / `t8BlockCommentFix`) splits on `\n` only, turning `/* ...\r code */` into live code | Fixed | `38fa7f33d6` (+ `format.byn` follow-up) | `src/lexer/lexer-t29.test.byn` |
| `FE-M1` | Frontend | MED | `src/parser/types.byn:186-197`, `:46-50` | False `BYN1305` on flat list literal with 300 `a < b,` elements (`maxScanDepth`) | Fixed | `d22cfff335`, `111ee4a` (+ `diagdocs.byn`) | `src/parser/parser-t29.test.byn` |
| `FE-M2` | Frontend | MED | `src/parser/exprs.byn:549-553`, `src/parser/stmts2.byn:363-370` | `fail` takes operand across newline in expr or across blank line in stmt (grammar §6 also omits `fail`) | Fixed (parser) | `d22cfff335`, `1544c821f7` | `tests/cases/diag/parse-fail-newline-blank.byn` |
| `FE-L1` | Frontend | LOW | `src/parser/patterns.byn:33-62` | Blank line inside `or`/`and` pattern accepted outside brackets | Fixed | `d22cfff335`, `1544c821f7` | `tests/cases/diag/parse-pattern-blank-line.byn`, `src/parser/patterns-t29.test.byn` |
| `FE-L2` | Frontend | LOW | `src/lexer/source.byn:32-42`, `src/semantics/diag.byn:663-702` | Bare-CR line endings report all diagnostics on line 1 (`ensureLineStarts` / `lineIndex` counted only `0x0A`) | Fixed | `38fa7f33d6`, `111ee4a` | `src/lexer/source-t29.test.byn` |
| `FE-L3` | Frontend | LOW | `src/parser/decls2.byn:259-261`, `src/parser/decls.byn:1460-1461` | Blank line after `=` in field or `=>` in function accepted | Fixed | `d22cfff335`, `1544c821f7` | `tests/cases/diag/parse-decl-blank-line.byn` |
| `FE-L4` | Frontend / Docs | LOW | `docs/bayan-spec.md:96,106,2452`, `src/lexer/lexer.byn:752` | `b"text"` in spec §2.3 table not marked "not in 0.6" and not lexed | Fixed (docs) | `28160f9c27` | `docs/bayan-spec.md` |
| `SEM-H1` | Semantics | HIGH | `src/semantics/effects.byn:711` | `dyn F` closure box conversion carries no `alloc` effect → arena-allocated closure escapes arena (UAF) | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/closure-function-outlives-arena.byn` |
| `SEM-H2` | Semantics | HIGH | `src/semantics/effects.byn:235`, `src/semantics/region2.byn:1457-1458` | Allocating interface getter through `dyn ref` is not tied to arena → returned string escapes arena (UAF) | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/interface-getter-alloc-outlives-arena.byn` |
| `SEM-M1` | Semantics / Emit | MED | `src/semantics/region.byn:1088`, `region2.byn:5636`, `regionshare.byn:386`, `src/emitter/lowerdrop.byn:407` | `x = y with { owned: ... }` leaks replaced owning storage and bypasses borrow check | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/with-other-base-while-borrowed.byn`, `tests/cases/run/with-assign-drop.byn` |
| `SEM-M2` | Semantics | MED | `src/semantics/ownership.byn:1495,1569` | Panic-handler allocation check (`BYN4604`) misses closure boxes and allocating interface getters | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/panic-handler-closure-and-getter.byn` |
| `SEM-L1` | Semantics | LOW | `src/semantics/fold.byn:199`, `src/semantics/calls2.byn:1468` | Constant `requires` evaluation uses unbounded bigint without checking target integer range/overflow | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/requires-constant-overflow.byn` |
| `SEM-L2` | Semantics | LOW | `src/semantics/flow.byn:409-414` | Definite assignment joins `&&` branches, causing false `BYN3004` after `if a && get(out v)` | Fixed | `602a2ffcac`, `d4f3142aa8` | `tests/cases/diag/flow-and-out-assign.byn` |
| `EM-M1` | Emitter | MED | `src/emitter/ltree/ltree.byn:76,122` | `Untrusted<T>` `ownsHeap`/`verifyOwns` calls `dropsHandle` instead of recursing, leaking owning payloads | Fixed | `28e2da0542`, `6996966821` | `tests/cases/run/untrusted-owning-drop.byn`, `src/emitter/ltree/ltree-t29.test.byn` |
| `EM-M2` | Emitter | MED | `src/emitter/cprint/split.byn:317,399-402` | `--split-c` mis-scans `'"'` char literal as string start, omitting declarations and failing C compile | Fixed | `28e2da0542`, `6996966821` | `src/emitter/cprint/program-t29.test.byn` |
| `EM-M3` | Emitter | MED | `src/emitter/cprint/split.byn:110,128,237,264` | `--split-c` replaces non-ASCII bytes with `_`, causing C symbol collisions for equal-length non-ASCII variants | Fixed | `28e2da0542`, `6996966821` | `tests/cases/run/split-c-non-ascii-errors.byn` |
| `EM-L1` | Emitter | LOW | `src/emitter/cprint/expr.byn:226`, `src/emitter/cprint/program.byn:990,1019-1020` | Coverage counters (`byn_cov[id]++`) race across `.compute` workers (TSan UB, lost counts) | Fixed | `28e2da0542`, `6996966821` | `src/emitter/cprint/expr-t29.test.byn`, `src/emitter/cprint/program-t29.test.byn` |
| `DR-H1` | Driver | HIGH | `src/driver/cache.byn:424-455,1727-1773` | Program cache keys `@link` libraries by name only, reusing stale binaries after static lib changes | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-H2` | Driver | HIGH | `src/driver/cc.byn:698,715-716` | `bayan cc` uses 64 KiB/half bounded capture, silently truncating large stdout/stderr (e.g. `-E`) and exiting 0 | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-M1` | Driver | MED | `src/driver/deps.byn:55,109,433` | Clean pinned dependency with >128 KiB `git ls-files -v` output rejected as changed (`BYN0434`) | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-M2` | Driver | MED | `src/driver/mutate.byn:1040,1060,1246` | Mutation cache stores `.timeout` results, counting surviving mutants as killed on later runs | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-M3` | Tools (MCP) | MED | `tools/mcp/src/server/server.byn:861,1090` | MCP `workspaceStatStamp` skips sibling files / `src/build` / outer package modules, returning stale query answers | Fixed | `cbaef0deb7` | `tools/mcp/src/server/server.byn` |
| `DR-M4` | Driver | MED | `src/driver/query.byn:2773,2831` | Query index skips symlinked source files that the compiler reads, returning stale answers | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn`, `tools/mcp/src/server/server.byn` |
| `DR-M5` | Driver | MED | `src/driver/cache.byn:1267,1314,1354-1362` | `bayan cc -c` objects never evicted from zig cache (`zigDriverObject` only matches `main`/`bayan-rt`/`unit`) | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-M6` | Driver | MED | `src/driver/test.byn:717,857-859`, `src/driver/cache.byn:1620` | Killed `bayan test` runs leave `bayan-test-*` temp dirs permanently (prefix omitted from sweep list) | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-M7` | Driver | MED | `src/driver/dist.byn:94,528-560` | `dist --link-object` omits linked objects from `BUILDINFO.json` `inputs` hash | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-L1` | Driver | LOW | `src/driver/dist.byn:242,260` | Concurrent `dist --force` runs race on shared `dist/.{version}.tmp` staging dir and panic | Fixed | `cbaef0deb7` | End-to-end concurrent `dist --force` probe |
| `DR-L2` | Driver | LOW | `src/driver/build.byn:126-130,807` | `build --emit-c -o out.c` prints C to stdout and silently ignores `-o` | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-L3` | Driver | LOW | `src/driver/build.byn:165-171` | `--sanitize bogus m.byn` blames `m.byn` instead of `bogus` | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-L4` | Driver | LOW | `src/driver/dist.byn:65-69` | `dist --diagnostics yaml` says "unexpected argument" instead of `build`'s "unknown diagnostics format" | Fixed | `cbaef0deb7` | `src/driver/audit-060-driver.test.byn` |
| `DR-L5` | Driver | LOW | `src/driver/cache.byn:17-29` | With `HOME` and `BAYAN_CACHE` unset, creates `./Library/Caches/bayan` in working directory | Fixed | `cbaef0deb7` | End-to-end unset `HOME`/`BAYAN_CACHE` probe |
| `DR-L6` | Tools | LOW | `tools/hosts-step.byn:210-213` | `check` failure drops script stdout/stderr and prints only `result check rc=2 0s` | Fixed | `cbaef0deb7` | `tools/hosts-step.byn` |
| `RT-H1` | Runtime / Emit | HIGH | `src/emitter/cprint/func.byn:1070-1073` | `width:` formatting renders into fixed `uint8_t sb[1024]` with `BYN_WRITE_TRUNCATE`, silently truncating strings >1024 B | Fixed | `28e2da0542`, `6996966821` | `tests/cases/run/format-width-long.byn`, `tests/cases/run/format-width-cut-code-point.byn`, `src/emitter/cprint/func-t29.test.byn` |
| `RT-M1` | Runtime (POSIX) | MED | `runtime/bayan-rt.c:387-392,8881-8930,14026` | Setting `Process.cleanup` stops fatal signals reaching `Io.start` children | Fixed | `516248bce6`, `3dbc923a0a` | `tests/cases/run/process-cleanup-child-sigterm.byn`, `tests/cases/run/signals-close-child-sigterm.byn` |
| `RT-M2` | Runtime (Win) | MED | `runtime/bayan-rt.c:379` | Claimed console close/logoff/shutdown returns `TRUE` immediately before `.terminate` is handled | Fixed | `516248bce6` | Windows cross-compile clean (needs Windows host run) |
| `RT-M3` | Runtime (Win) | MED | `runtime/bayan-rt.c:14886,14932-14937` | `byn_stdin_win.iocp` pinned to first reader's port; wakes `.compute` fiber on wrong worker | Fixed | `516248bce6`, `3dbc923a0a` | `tests/cases/run/io-stdin-compute-worker.byn` |
| `RT-M4` | Runtime (Win) | MED | `runtime/bayan-rt.c:12096-12102` | Windows signal ring appends without coalescing and can evict `.terminate` | Fixed | `516248bce6` | Windows cross-compile clean (needs Windows host run) |
| `RT-L1` | Runtime (macOS) | LOW | `runtime/bayan-rt.c:6496` | `Fs.copy` to `/dev/null` fails because `ftruncate` failure on non-regular files is treated as fatal | Fixed | `516248bce6`, `3dbc923a0a` | `tests/cases/run/fs-copy-device.byn` |
| `RT-L2` | Runtime (Win) | LOW | `runtime/bayan-rt.c:5885-5886` | `byn_io_list_dir` calls `free(wpath)` before `GetLastError()`, risking wrong error code | Fixed | `516248bce6` | Windows cross-compile clean (needs Windows host run) |
| `RT-L3` | Docs | LOW | `docs/bayan-spec.md:1361,2049,2894-2895`, `work/todo.md:174,2161` | Spec & todo still say `Signals.open`/`Io.Hosted` panic on Windows and signals go to child process groups | Fixed | `28160f9c27` | `docs/bayan-spec.md`, `work/todo.md` |
| `RT-L4` | Std | LOW | `lib/std/collections/set.byn:100` | `Set.subtract` takes unlabelled `other` while siblings use `merge(with:)`, `filter(by:)`, `subtracted(by:)` | Tracked (needs owner approval — breaking API) | — | — |

## Notes

- `src/sabk/` and the shared `.o` cache (`t9ObjectKey` in `src/driver/cache.byn:2794`) were audited with no reproduced defects.
- 6,000 mutated frontend sources ran through `parse`, `parse --ast`, and `format` with 0 crashes and 0 hangs.
- `FE-M2` notes `docs/bayan-grammar.md` §6 omits `fail`; per repo rules, `docs/bayan-grammar.md` is not edited without explicit owner approval (tracked for owner sign-off).
