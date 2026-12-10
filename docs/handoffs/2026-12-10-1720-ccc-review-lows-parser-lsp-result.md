# Result: independent review of `fix/lows-parser-lsp`
Status: done
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-1720-ccc-review-lows-parser-lsp.md`
Brief: `docs/handoffs/2026-12-10-1720-ccc-review-lows-parser-lsp.md`. Branch `review/lows-parser-lsp`, merge 1a6bb8b3a.
Reviewed range: `00ccd4a1d..origin/fix/lows-parser-lsp` (23 commits, 629e6d5d7..bce2c5430), bootstrap excluded.
Host: Linux container, as root. Compiler built from `bootstrap/` as `scripts/pinned-bayan.sh` does, then `src/driver` with it.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | `editors/language-server/sessions/nested-bin-dist-tmp-indexed/` (e5ff4f3ee) | The session's `workspace/` was never committed: the root `.gitignore` drops `bin/`, `dist/` and `tmp/`, so only `in.jsonl`/`out.jsonl` landed. | Every clone replays it against an empty root: `workspace/symbol` gets `[]` and the root `dist/new2.byn` is loaded. The replay (`l044.law.test.sh`, editor gate) fails on every machine except the author's. | ran: replay at the merge, 2 of 66 differ (this and the root-only one); a fresh clone of f375ff342~1 differs, of f375ff342 is same | f375ff342 (fixture rebuilt from `out.jsonl` plus three root-level files that must stay skipped; `record.sh` re-records an identical `out.jsonl`; `sessions/.gitignore` re-includes the names) |
| MEDIUM | `editors/language-server/src/workspace/workspace.byn:742-780, 880` (86f50aa84) | The too-large set used `key(uri)` unfolded, while `find`/`index` fold keys (`caseless` on macOS and Windows). The todo line it closes is about another URI spelling. | macOS/Windows: buffer `Big.byn` dropped as too large; a watcher event or folder walk for `big.byn` loads the disk text over the editor's buffer, and `unmarkTooLarge` under the other case returns false. | ran: new test block fails before the fix and with it reverted | 9ecb968be |
| LOW | `editors/language-server/src/workspace/workspace.byn:742` (86f50aa84) | `drop`'s doc comment was left above `isTooLargeBuffer`, so `drop` had none and the other got two. | — | read | 9ecb968be |
| LOW | `editors/language-server/src/server/server.byn:863` | Dropped-buffer path still copies each full change to UTF-16 in the message arena to size it. | N full changes that stay too large keep N copies until the message ends. | read | work/todo.md |
| LOW | `editors/language-server/src/workspace/workspace.byn:1025` vs `:659` | Nested roots: the walk skips `bin`/`dist`/`tmp` under the inner root; `isExcludedKey` does not. | A watcher event loads `inner/bin/x.byn` the walk left out. | read | work/todo.md |
| LOW | `editors/language-server/src/indexer/indexer.byn:431` | `nameAt` copies the parser's contextual-keyword list as strings. | A new contextual keyword is missed by the indexer. | read | work/todo.md |
| LOW | `editors/language-server/src/workspace/workspace.byn:1244` | `modulePath` stats every ancestor per call, once per plain import; falls back to the last `/src/` above a found package root. | Extra stats per hover/definition; a file outside the package's `src/` gets a module named across the package boundary (as before). | read | work/todo.md |
| LOW | `docs/bayan-spec.md:461` | §3.13 names only `extensible union error` as BYN1044; d4d8e9bd7 adds `extensible error union`. | Spec and parser disagree on paper. | read | work/todo.md |

Checked and held: `wrap` backtick handling (test block asserts three shapes), BYN1044 for `extensible error union` (golden recorded from the implementation, 5cd99d858), bare `#:io` wording (af71d1e86), restart-set test, t29 fixture cleanup (no `tmp/parser-t29` left after the run), macOS awk TOTAL row (fixture test runs on Linux too), stdin read error exits 1 (ran: `bayan-lsp < /` exits 1 with one stderr line), `bayan check` in `editors/language-server` passes (0 errors), `record.sh` reader errors (record.test.sh). The "not reproducible" todo annotations checked: `parseBody` already tests `p.kind() == .endOfFile` (`src/parser/stmts.byn:472`); `--many --time` is a usage error (`src/parser/main.byn:110-113`). The C# reference (`csharp-final`) is not on this mirror, so the C#-parity claims (`DiagnosticRenderer.Words`, Parser.cs lines) were not re-read.

## Tests (after the fixes)

| command | result |
|---|---|
| `bayan test tests/cases --only 'diag/'` | 1273 passed |
| `bayan test tests/cases --only 'parse/'` | 937 passed |
| `bayan test tests/cases --only 'lex/'` | 20100 passed |
| `bayan test --package src src/lexer` / `src/parser` | 27 / 70 passed |
| bayan-lsp blocks: `bounds`, `server`, `workspace` | 38 + 1 pending (pre-existing), 10, 11 passed |
| `editors/language-server/sessions/l044.law.test.sh` | 65 of 66 same; `close-keeps-doc-when-reload-denied` differs because chmod does not deny root (as the branch's own log says) |
| read-error and package-mode check of l044 (run by hand, the script stops at the session failure) | exit 1; `bayan check` exit 0 |
| `editors/language-server/sessions/record.test.sh` | PASS |
| `scripts/ci/golden-commit-check.sh 00ccd4a1d..HEAD` | clean (62 commits) |
| `scripts/ci/freeze-check.sh` | ok (57178 frozen files) |

## Break-checks
- 9ecb968be: `folded(...)` removed from the four too-large key sites (file 67034 → 67002 bytes): the new block fails; `git checkout --` restored it.
- f375ff342: fresh `git clone --shared` at f375ff342~1: the session differs; at f375ff342: same.

## Conflicts resolved in the merge
- `CHANGELOG.md`, `docs/bayan-progress-log.md`, `work/todo.md`: both sides kept. `dev` already carried stray `||||||| 592196e58e` lines in all three (from an earlier merge on `dev`); the merge removes them, and the CHANGELOG's `### Fixed` (std.path glob) entry now sits with this branch's entry.
- `work/todo.md`: the `glob.byn:31-58` line (fixed by `fix/lows-std` on dev) and the realPath test line (fixed here, a6499dc09) both dropped; dev's annotated regex line kept.
- `tests/cases/FREEZE.tsv`: `cases cli 4498` (dev) and `cases diag 1273` (branch); `freeze-check.sh` passes.

## Open points for the owner
- The replay still cannot pass as root (`close-keeps-doc-when-reload-denied`); CI runs it as a normal user.
- `bootstrap/bayan.c` is not regenerated; the landing does it.
- l044.law.test.sh's two extra checks run only when every session matches, so a root run never reaches them.
