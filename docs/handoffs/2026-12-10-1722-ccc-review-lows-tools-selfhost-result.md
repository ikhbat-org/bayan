# Result: independent review of `fix/lows-tools-selfhost`
Status: done
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-1722-ccc-review-lows-tools-selfhost.md`

Brief: `docs/handoffs/2026-12-10-1722-ccc-review-lows-tools-selfhost.md`. Branch `review/lows-tools-selfhost`, fast-forwarded
to `origin/dev` (00ccd4a1d), then `fix/lows-tools-selfhost` (d7723ea99) merged with `--no-ff`. Reviewed range:
`3176f1a7d..d7723ea99` (18 commits; tools/selfhost/result-cache.byn, tools/selfhost/result-record.byn, work/todo.md,
CHANGELOG.md, progress log).

Counts: HIGH 0. MEDIUM 1 found, 1 fixed. LOW 9 found, 9 to `work/todo.md`.

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | tools/selfhost/result-cache.byn:2665 `foldedPath` | 17c71b3b4 walks every checkout path that has a `..` through `physicalPath`. That also resolves the links after the last `..`, the final one included, even for no-follow calls. | A read of `tmp/x/../ln/run/f` through an undeclared checkout link `ln` (to declared `tests/cases`) passes verify, and so does `readlink("tmp/x/../ln")`. Written as `tmp/ln/run/f`, the same read is UNDECLARED, and dev bars both. Retargeting the link changes the read without changing the key. | ran: probe traces in `tmp/probe` through this branch's tool and dev's (`tmp/rc-dev.byn`): branch says "every read declared", dev says `UNDECLARED: golden tmp/probe/ln/run/... read` | 29ce63885 |
| LOW | tools/selfhost/result-record.byn:193, result-canary.byn:210 | The "verbatim" copies of `insideCheckout`/`physicalPath` lack `physicalWalk`'s refusal of a blocked prefix. | The recorder's and canary's R21 refusals still judge a store behind an EACCES/ELOOP prefix by its text. A path the process cannot resolve it also cannot write through, so this is defence in depth. | read | todo |
| LOW | tools/selfhost/result-cache.byn:1578, :1583 | If `sha256sum` cannot run, `why` is set and lookup deletes the entry. | Under EMFILE or a fork failure, a sound entry is deleted. The removed todo line still holds for digest failures. | read | todo |
| LOW | tools/selfhost/result-record.byn:549, :570 | `rootExited` and verify each still get the whole `limit`. | Traced run + rerun stay within one bound, but verify can add a second. The header (:25) says it cannot. | read | todo |
| LOW | tools/selfhost/result-record.byn:556 | The `left <= 0` branch has no test. | A regression in the skip path goes unseen. | read | todo |
| LOW | tools/selfhost/result-record.byn:919 | The rerun-bound test has 1 s of margin (3 s sleep under a 4 s bound). | On a loaded host the traced run times out (`exit -1`), and `lines[0]` fails. | read | todo |
| LOW | tools/selfhost/result-cache.byn:2665 | The link a path climbs out of with `..` is never judged as an input. Only where the path lands is. | An undeclared `tmp/ln` retargeted between runs. This predates the branch: the text fold dropped the link too. | read | todo |
| LOW | tools/selfhost/result-cache.byn:3104 `judgedPath` | `created` is keyed by the resolved path, while `made`, `foreign` and the rename/unlink bookkeeping use the trace path. | A rename or `link` over a file created through a pre-existing scratch link is missed at the resolved key. The recorder's scratch starts empty, so this needs a link the trace did not make. | read | todo |
| LOW | tools/selfhost/result-cache.byn:3159 `windowsShaped` | The UNC `\\server\x` is excused, but `a\b` is barred because it is a legal name off Windows, which the UNC shape is too. | The two get inconsistent verdicts. Folded into the owner pick already open on `a\b`. | read | todo |
| LOW | tools/selfhost/result-canary.byn:1579 | The subdirectory smoke test reruns the smoke test in a child, and both build in `tmp/result-canary/smoke<n>`. Pre-existing; the file is untouched by the branch. | 31/32 at the default `--jobs`: `cannot open output file .../smoke8/probe`. 32/32 with `--jobs 1`. | ran | todo |

Todo lines the branch marks resolved were checked against the code and its tests. Each new test was read and the
touched blocks were run. The read-error line is fixed for file reads only; see the digest LOW above. The `..` lines
are fixed, and the MEDIUM above was introduced by that fix.

## Tests (Linux x86_64 cloud box, root, cc build of `bootstrap/bayan.c`, zig 0.17.0 from PyPI on PATH)

- `bayan test tools/selfhost/result-cache.byn`: 147/147 on the merge, then 148/148 with the fix (one new test).
- `bayan test tools/selfhost/result-record.byn`: 21/21.
- `bayan test tools/selfhost/result-canary.byn`: 31/32 at the default jobs (the pre-existing flake above), 32/32 with `--jobs 1`.
- `bash scripts/test.test.sh`: all passed. `bash scripts/ci/result-cache-nightly.test.sh`: passed.
- `bash scripts/ci/golden-commit-check.sh origin/dev..HEAD`: clean (56 commits).
- No golden cases are touched by the diff, so no `tests/cases` selector applies.

## Break-checks

- 29ce63885: with the `foldedPath` hunk reverted to `return physical ? physicalPath(path) : flat` and the new test
  kept, `--only 'checkout link after'` failed 0/1 (the `..` form printed "every read declared"). Restored, it passed 1/1.

## Conflicts

None. The merge applied cleanly onto `origin/dev`.

## Open points for the owner

- `a\b` versus `\\server\x` in `windowsShaped`: one pick for both (todo line).
- `bootstrap/bayan.c` was not regenerated and is not part of this change.
