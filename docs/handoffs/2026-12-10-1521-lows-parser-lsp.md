# Brief (ccc): review LOWs in the lexer, parser and language server

Status: open
Release: unscheduled
Sources: `work/todo.md`, every open line naming `src/lexer/`, `src/parser/` or `editors/language-server/` (about 14)

**Branch:** `fix/lows-parser-lsp`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

Clear the review LOWs filed against the lexer, the parser and the language server. For each line: reproduce it first;
fix it if it still holds; if it no longer holds, say why in the report. Stay inside `src/lexer/`, `src/parser/`,
`editors/language-server/` and their cases: other branches are changing `src/semantics/`, `src/driver/`, the emitter
and the runtime now. A LOW that needs a change there stays open with one sentence why. A fix that changes a diagnostic
needs its `diag/` case; a new diagnostic takes the next free code from `docs/diagnostics-allocated.txt`, with its page.

## How

1. Read `AGENTS.md`. `grep -nE "src/(lexer|parser)/|editors/language-server" work/todo.md` for the list. Never guess a
   name.
2. Build the compiler: `cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c
   bootstrap/bayan-rt.c -lm -o tmp/s0`, then `tmp/s0 build --package src -o tmp/bayan src/driver`. The language
   server's own tests: find how it is built and tested (its README or `scripts/`), and run those.
3. Each fix gets a test that fails before the fix (a `test` block, a `parse/`/`diag/` case, or an LSP session case).
   Run only the selectors you touch. Expected files only via `BAYAN_UPDATE=1`, never typed.
4. Break-check each fix: undo it (change the file's length), see its test fail, restore with `git checkout --`.
5. Commits: source + test inputs in one commit, expected files in a separate commit whose message names the source
   commit's sha. Conventional prefixes, no AI attribution. Do not regenerate `bootstrap/`. Remove each fixed line from
   `work/todo.md` (mark the not-reproducible ones with a short reason), `CHANGELOG.md` line, `docs/bayan-progress-log.md`
   entry. Push the branch.

## Report (last message)

Per todo line: fixed (commit sha, test, break-check result), not reproducible (why), or left open (why). Test counts.
