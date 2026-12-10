# Review result (ccc): `fix/lows-runtime-driver`, commits 3176f1a7d..0f98db1e2
Status: done; fixes on `review/lows-runtime-driver`, ready for the landing gate (0 HIGH / 0 MEDIUM open)
Release: unscheduled
Sources: docs/handoffs/2026-12-10-1830-ccc-review-lows-runtime-driver.md (brief), docs/handoffs/2026-12-10-1642-lows-runtime-driver.md,
the branch's progress-log entry, `work/todo.md`

Scope: `git diff 3176f1a7d..0f98db1e2 -- . ':!bootstrap/bayan.c'` (11 commits, 17 files: runtime/, src/driver/{main,cache,runtime}.byn,
their tests, docs). Merged into `review/lows-runtime-driver` (8ac768f5c) with no conflict. Two lenses: correctness, then consequence.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | runtime/tests/child-drop-notice.c:73 | The fiber case's `fiber live:0` asserts nothing: `byn_child_live_count` walks the live list, which `byn_child_drop` empties whatever happens to the child; the comment says the sleep lets the loop reap the orphan, which no line checks. | The orphan sweep in `byn_loop_poll` stops dropping orphans (or the sleep is removed): the test still prints `fiber live:0` and passes, while the new stderr line promises a reap on the next poll. | ran: the driver with the sleep removed printed `fiber live:0`, `ok`; with `if (c->orphan && 0)` at bayan-rt.c:5838 the same | 8a8538669 (test), 8b957938a (expected) |
| MEDIUM | runtime/bayan-rt.c:3333 | The new EROFS branch of `byn_io_remove` counts a path as gone when `stat` fails with ENOENT; `stat` follows links, so a dangling symbolic link (which exists) reports success. .NET's Unix `FileExists`, which `DeleteFile` calls there, falls back to `LStat`, so the EROFS `IOException` stands. | `Io.remove` of a dangling link on a read-only mount returns no error; the caller takes the link as removed and it is still there. | ran: probe with `unlink` stubbed to EROFS, `dangling 0`, link still present | 607756903 (fix + test), f41c35f5a (expected) |
| LOW | src/driver/main.byn:378 | `asksHelp` skips only values of options listed in the command's help; `--package <dir>` and the internal `--schemata-files`, `--golden-case` are not listed. | `bayan build --package -h a.byn` prints the build help, exit 0. | ran | todo |
| LOW | src/driver/main.byn:364 | `helpTakesValue`: on a two-name line (`-o, --output <file>`) the first name ends at `,` and reads as a flag. Only `-h, --help` has two names today. | A later `-o, --output <file>` line: `bayan build -o -h` prints help again. | read | todo |
| LOW | src/driver/cache.byn:525,529 | `t9ReadTrimmed` reads a file without a wide BOM twice (`Io.readFile`, then `Io.readText`). | A writer between the reads: the text compared is not the bytes checked for a BOM. | read | todo |
| LOW | runtime/tests/run.sh:217 | io-read-release skips on any `unsupported`, so a glibc 2.33+ build whose probe `#elif` (io-read-release.c:18) stops matching is a skip where Linux glibc used to fail. | The probe condition is broken by an edit: run.sh reports a skip, not a failure. | read | todo |

Todo lines the branch marks resolved, each checked on the tree:

- Q1326 `byn_io_read_stdin_some` doc: header says C tests only; `grep` finds callers only in runtime/tests (io-read-some.c, stdin-read.c, stdin-read-win.c). Real.
- 027 T110 "reaped later": stderr line now says which (bayan-rt.c:7195-7202); tested by child-drop-notice.c, whose fiber half this review strengthened (MEDIUM above).
- musl io-read-release: skip on `unsupported`, checked by run.test.sh via `-DBYN_TEST_NO_HEAP_PROBE` (passes). Real; cost is the last LOW.
- `asksHelp` option value and `help --help`: ran `build -o -h a.byn` (builds `-h`), `test --only -h` (value), `help --help`/`help -h` (general help, exit 0). Real; tested in help.test.byn.
- `Panic.onPanic` comments: none left in runtime/. Real.
- `byn_release`, `Path.fullPath` working-directory panics: header comments added; the Path.fullPath line stays open, as the branch says.
- list/arena growth overflow: checked at bayan-rt.c:2405-2408 (`__builtin_mul_overflow`) and 1508-1510 (arena take). Real (already fixed before the branch).
- unused path-case helpers: `-Werror=unused-function` passes with gcc (run.sh) and clang (`-Wall -Wextra`: 0 warnings). Real.
- runtime-properties take/skip tautology: now checks pointers, UTF-8 validity and rune count. Real.
- 012 T1 LOW 7 and 9 (`// stub: T5`, `// stub: T2`): no `stub: T` left in src/driver/main.byn. Real.
- 012 T20 EROFS: ported, with the MEDIUM above fixed.
- 017 T9 rows 8 (UTF-16/32 BOM) and 9 (unsearchable parent): tested in cache-bom.test.byn and cache-t29.test.byn; pass as `nobody`.

Consequence lens, nothing found beyond the table: no new shared state or signal-handler code (the child line is built from a
`const char*` before the existing `fprintf`); `kill`/`unlink` stubs live only in their test drivers; `t9DirectoryExists` callers
(cache.byn, 20 sites) only gain `false` for paths under an unsearchable parent; Windows `Fs.modified` opens with
`FILE_FLAG_BACKUP_SEMANTICS`, so a directory still stats there.

## Tests run

- `bash runtime/tests/run.sh` (gcc, root): 43 ok, 0 failed, 16 skipped, before and after the fixes.
- `bash runtime/tests/run.test.sh`: all `ok`, before and after the fixes.
- `bayan test --package src src/driver --only t9ReadTrimmed --only help --only "driver t29"` as `nobody` (setpriv), driver built
  from this branch by the bootstrap seed: 129 passed, 0 failed. As root the t29 permission test fails (root reads 000 entries),
  the same on the base.
- `bayan test tests/cases --only <sel>` with this branch's driver and with a driver built from the review base 3a6598aa5 (root, no zig):
  `cli/SelfhostDefaultT9Tests/` 40 passed / 20 failed, `cli/SelfhostDriverT1Tests/` 196 / 8, `cli/SelfhostDefaultT1Tests/` 372 / 0,
  `cli/SelfhostDriverT5Tests/` 761 / 0, `cli/SelfhostDefaultT5Tests/` 19 / 20; the failing case names are identical to the base's.
- `bash scripts/ci/golden-commit-check.sh 3176f1a7d..HEAD`: clean (27 commits).
- `bash scripts/selfhost/gen-driver-files.sh --check`: clean after 607756903.

## Break-checks

- child-drop-notice: sleep removed, and separately `if (c->orphan && 0)` at bayan-rt.c:5838: `fiber registered after poll:1`, so
  run.sh's expected `:0` fails; restored with `git checkout --`.
- io-remove-erofs: bayan-rt.c reverted to the branch's `stat`-only check (`git stash`): `dangling-link 0` against the expected `5`;
  restored.

## Conflicts

None: the merge of `fix/lows-runtime-driver` into this branch applied cleanly.

## Open points for the owner

- `t9WideText` (cache.byn:590) writes one U+FFFD when a pending high surrogate and an odd last byte both end a UTF-16 file; whether
  .NET's decoder writes one or two was not checked (no `dotnet` here). Not counted as a finding.
- The EROFS port follows .NET's Unix `DeleteFile`/`FileExists` as recalled (Stat, then LStat); the source was not opened here either.
- `bootstrap/bayan-rt.{h,c}` and `bootstrap/bayan.c` are not regenerated; the landing does it.
