# Result: independent review of `fix/lows-scripts-ci`
Status: done
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-1721-ccc-review-lows-scripts-ci.md`; branch `review/lows-scripts-ci`

Range reviewed: `00ccd4a1d..21050e8f5` (22 commits, 40 files under `scripts/ci/`, `work/todo.md`, the progress log), merged
into `review/lows-scripts-ci` as db53a3f88. Lenses: correctness, then consequence (callers, platforms, races).

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | `scripts/ci/fixpoint-check.sh:50` (branch) | The new "a date src/ holds is let pass" rule is checked on the bare date, so any dated text in `src/` written today (a `///` note, a review date) turns off the today's-date scan for that day. | An emitter change that writes the build date lands on a day `src/` mentions that date; L027's proof passes it. Today it applies: `src/driver/golden.byn:4010` holds `2026-12-10`. | ran: a C file holding `"2026-12-10"` passes the branch's `--compare` (rc 0) and fails the base's (rc 1) | 1969e0785 |
| LOW | `scripts/ci/nightly-modes.sh:71-78` | The pid file is empty between `mkdir "$lock"` and the pid write; a second run then takes the lock as stale. | Two runs started together both remove `tmp/nightly-modes/`. | read | work/todo.md |
| LOW | `scripts/ci/freeze-check.sh:135,142` | 64-hex ids are accepted, but the refusal text still says "40-hex". | Misleading message only. | read | work/todo.md |
| LOW | `scripts/ci/uptime-guard-check.sh:37` | The body scan starts on the line after the definition; a one-line body is not scanned and the "body" runs to the next column-0 `}`. | A one-line `byn_uptime_os` with the wrong clock can pass. | read | work/todo.md |
| LOW | `scripts/ci/golden-commit-check.sh:49` | Only 7–40 hex tokens count as a sha; a 64-hex SHA-256 id is not a cause. | A golden commit naming its cause by a full SHA-256 id is refused. | read | work/todo.md |
| LOW | `scripts/ci/install-zig.test.sh:97` | The narrowed `zig_ok` passes a download whose URL is in a variable. | `curl -LO "$ZIG_URL"` in a workflow is not caught. | read | work/todo.md |

HIGH 0, MEDIUM 1 (fixed), LOW 5 (to `work/todo.md`).

The fix: a date counts as covered only when `src/` holds it with the same text around it, meaning the whole run of
`[A-Za-z0-9 ,:().+-]` that holds it, with outer spaces trimmed. Every occurrence in the C must be covered. The branch's own
cases still pass: `Revision 0028 (<today>)` and `2001-02-03T04:05:06Z` in both. `bootstrap/bayan.c` passes the scan.

Todo lines the branch marks resolved: I checked each struck line against its commit's test (the diff above). Each fix has a
case in its `*.test.sh`, and all of those pass here. I did not re-derive the 19 "not reproducible" lines one by one.

## Tests (linux x64, root container, driver built from `bootstrap/` as `pinned-bayan.sh` does)

- Passed, 21 of the 22 touched `*.test.sh`: bash32-parse, bootstrap-fresh, check-authors, golden-commit-check, freeze-check,
  inventory-check, libc-inventory-check, llm-eval-smoke, pre-merge, input-blobs, install-zig, result-cache-bar,
  script-tests, uptime-guard-check, fixpoint-check (with the new case), pre-commit, nightly-modes, diagnostic-codes-dup,
  diagnostic-codes, std-source, pre-push.
- Failed, 1: `env.test.sh` (chmod 555 does not stop root's rm). The base 00ccd4a1d fails it the same way here, and the
  branch already filed it in `work/todo.md`.
- `bash scripts/ci/golden-commit-check.sh 00ccd4a1d..HEAD`: clean (61 commits).
- No golden cases or Bayān `test` blocks were touched, so none were run.

## Break-checks

- `fixpoint-check.sh` reverted to the branch's version (`git stash`), new test case kept: `fixpoint-check.test.sh` fails with
  `FAIL: a build stamp passed because a src/ comment holds the same date`. Restored, and it passes.

## Conflicts resolved

- `docs/bayan-progress-log.md` and `work/todo.md`: I kept both sides' entries. In todo, the `019 T16e … 8th column` line
  is kept only in the branch's struck form.
- The review branch's base (2c43b5909, ahead of the mirror's `origin/dev` 00ccd4a1d) already has a stray committed
  `||||||| 592196e58e` marker line in both files. I removed it in the merge commit.

## Open points for the owner

- `docs/lessons/for-ai.md`, which the brief names, does not exist in this tree.
- The branch's four new todo lines stay open: the authors check is red on dev, DIVERGENCES.tsv line 80,
  test-git-identity.test.sh fails, and some tests fail only as root.
- `fixpoint-check` still passes a stamp whose surrounding text matches text in `src/` exactly. That gap comes with any
  "src/ holds it" exemption.
