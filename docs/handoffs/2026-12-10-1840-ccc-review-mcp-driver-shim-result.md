# Review result (ccc): `feat/mcp-driver-shim` (`bayan mcp` driver shim, plan 021 T4, Q1328)
Status: done; fixes on `review/mcp-driver-shim`, ready for the landing gate
Release: unscheduled
Sources: docs/handoffs/2026-12-10-1840-ccc-review-mcp-driver-shim.md (brief), docs/plans/2026-11-27-021-tooling.md (T4),
docs/bayan-questions.md (Q1328), docs/tooling.md, work/tasklist.md (T22)

Scope: `git diff 3a6598aa5..2bf26b369^2 -- . ':!bootstrap/bayan.c'` (the feat side, 435dca71b, 3121c1c43, 656a35225). Two
lenses: correctness, then consequence.

**The change is already on `dev`.** `land/mcp-shim` (merged into dev as 5bc552467) carries the same work. `src/driver/mcp.byn`,
`main.byn`, the cases, `replay.sh` and the docs are byte-identical on both sides. Dev also has a macOS fix (40f9a2076,
`replay.test.sh` links to `/usr/bin/false` when there is no `/bin/false`). The merge 2bf26b369 therefore changes no file:
`git diff 2bf26b369^1 2bf26b369` is empty. What this branch adds over dev is the review's own commits.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | src/driver/mcp.byn:110-111, 61-83 | The relay itself had no automated test. The empty stderr write that flushes each reply (Q1328 (f)) and the feed cancel once the server exits (Q1328 (d)) are checked only by `replay.sh --driver`, which no suite or CI job runs. The `cli/McpShimTests` cases cover help and not-found only. | A change that drops the flush makes every MCP client wait forever for its first reply, and every automated test still passes. | ran: the driver built without `Io.stderr.write("")` passes `cli/McpShimTests` (3/3) and `replay.test.sh`; only a hand-run `replay.sh --driver` fails | b46e10003 (case), c6267b00d (expected) |
| LOW | CHANGELOG.md:7, docs/bayan-progress-log.md:20, work/todo.md:2076 | The landing merge of this change (5bc552467) left a stray diff3 `\|\|\|\|\|\|\| 592196e58e` line in three files. No content was lost (diffed against both parents). | Rendered docs show a conflict marker. A later merge of those hunks is harder to read. | read: `git grep` on dev; `git diff 5bc552467^1 5bc552467` | 2251d4a13 |
| LOW | scripts/ci/golden-commit-allow.txt | The feat side's 3121c1c43 puts `tests/tooling/mcp/child-on-path/out.jsonl` in the same commit as golden expected files. Dev landed the same content split (4a1a1c430, 96858a626). | `golden-commit-check.sh 73df61638..HEAD` refuses the branch, so it cannot land. | ran: exit 1 naming 3121c1c43 | 8349b3324 (listed: already published, so it cannot be split) |
| LOW | src/driver/mcp.byn:99 | A line `mcpRelay` cannot read (over the limit, or not UTF-8) ends that relay and closes its pipe, so the server dies of SIGPIPE. This corrects the earlier todo line, which said the server blocks on a full pipe and the shim hangs. | A `$BAYAN_MCP` server other than `bayan-mcp` loses its session to one stray byte in a log line. | ran: a stub writing `\xff` to stderr, and a stub writing a 17 MB stdout line with stdin held open, both give `ended by signal 13`, exit 1, no hang | todo |
| LOW | src/driver/mcp.byn:110 | The relay rewrites line ends: CR LF becomes LF, and a last line without a newline gets one. | Not a byte-for-byte pass-through, as docs/tooling.md:31 suggests. | ran: `printf 'a\r\n'` arrives as `a\n`; `noeol` arrives as `noeol\n` | todo |
| LOW | tests/tooling/mcp/replay.sh:78 | The live check `wait`s for the shim with no limit after closing its stdin, and ignores its exit code. | A shim that does not exit on EOF hangs the replay instead of failing it. | read | todo |
| LOW | docs/tooling.md:31 | "The server's exit code is the command's" leaves out two cases that exit 1: a server ended by a signal, and a stdout line that was not relayed. | Users read a wrong contract. | read (`mcpEnd`) | todo |

Checked and not counted:
- SIGPIPE: child-stdin writes ignore it (`byn_child_pipe_write`).
- Server exit with the client's stdin open: the shim exits with the server's code (ran: exit 3 passed through, stdin a held FIFO).
- Signal: a `kill -9` server gives exit 1 and a message.
- A server that closes its stdin while 5 MB is fed: exit 0.
- Not found: exit 2. A directory as `BAYAN_MCP`: exit 1 with the error.
- `bayan mcp --help` and `-h` print the driver's help; `--color` and `--ascii` are taken by the driver; other arguments, `--` included, pass through.
- Windows: `Io.start` adds PATHEXT to a bare `bayan-mcp`, and the stdin reader has a cancel path (`byn_stdin_win_cancel`). Read only; not run.
- The stderr write flushes stdout (`byn_io_write` calls `byn_stdout_flush`).
- Memory per line is bounded by the arena.
- T22 claims "28 sessions pass through it": ran, 28/28.

## Fix

`cli/McpShimTests/RelaysAReplyWhileStdinIsOpen` (os: macos linux) is a Bayān program that plays both ends. It builds itself as
`server`, then starts `$BAYAN_EXE mcp serve` with `BAYAN_MCP` set to it. `bayan run` cannot be the server: it holds its program's
output until exit. With the shim's stdin still open, it must get:
- the reply to `ping 1` within 20 s;
- after `quit`, the end of output and exit code 7, each within 20 s.

Expected lines were recorded with `BAYAN_UPDATE=1`, not typed. EXPORT.tsv row updated to 4 cases; FREEZE.tsv rewritten by
`freeze-check.sh --write`.

## Tests (linux x64, stage 1 built from `src/` by stage 0 of `bootstrap/bayan.c`)

| command | result |
|---|---|
| `bayan test tests/cases --only 'cli/McpShimTests/'` | 4 passed (3 before the fix) |
| `bayan test --package src src/driver --only 'help: '` | 6 passed |
| `bash tests/tooling/mcp/replay.test.sh` | ok |
| `bash tests/tooling/mcp/replay.sh` | 28 sessions passed |
| `bash tests/tooling/mcp/replay.sh --driver` | 28 sessions passed through bayan mcp |
| `bash scripts/ci/golden-commit-check.sh 73df61638..HEAD` | clean (8 commits); 1 refused before 8349b3324 |
| `bash scripts/ci/golden-commit-check.test.sh` | ok |
| `bash scripts/ci/freeze-check.sh` | ok (57179 frozen files) |
| `bash scripts/docs/check.sh` | exit 0 (140 prose warnings, not failing, plan 022) |

## Break-checks

Each edit changes the file's length; restored with `git checkout --` afterwards.
- `src/driver/mcp.byn` without `Io.stderr.write("")` (flush): the new case fails, `actual line 1: client: (no reply), stdin open` (3 passed, 1 failed). `replay.sh --driver` fails its live check.
- `src/driver/mcp.byn` without the `stop.cancel()` after a normal wait: the new case fails (`client: (no end), stdin open`, `client: no exit`, exit 1).

## Conflicts resolved (step 1)

Five files conflicted: `CHANGELOG.md`, `docs/bayan-progress-log.md`, `tests/cases/FREEZE.tsv`, `tests/tooling/mcp/replay.test.sh`
and `work/tasklist.md`. In every hunk dev's side already held the feat side's content, landed through `land/mcp-shim`:
- CHANGELOG and progress log: both sides had dropped the same base text.
- FREEZE: dev's count includes `CcRelativeTests`.
- replay.test.sh: dev has the macOS `false` fix.
- tasklist: dev's line adds the session id.

So dev's side was kept as-is.

## Open points for the owner

- The merge only adds history: its tree equals dev. If the feat commits are not wanted in dev's history, cherry-pick this
  branch's review commits (b46e10003, c6267b00d, 2251d4a13, 0a6926203 and the docs commit) onto dev without the merge. Then
  8349b3324 is not needed either.
- Allow-listing 3121c1c43 goes against the allow file's own rule ("a new mixed commit is split, not listed"). It was listed
  because the commit is published and the brief requires the merge.
- The new case is limited to Linux and macOS: it is unverified on Windows (no Windows host here).
- Q1328 is still open (lookup, child plus relay, stderr-write flush).
- The brief names `docs/lessons/for-ai.md`, which does not exist in this tree.
