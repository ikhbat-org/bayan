# Review result (ccc): 020 T13b, commits 4df7f1581c..8dc6494515
Status: done; fixes on this branch, ready for the landing gate
Release: unscheduled (with 020 T13b, after 0.5.0)
Sources: docs/handoffs/2026-12-10-ccc-review-020-t13b.md (brief), docs/handoffs/2026-12-09-ccc-020-t13b-docs-part.md,
docs/specs/020-test-result-cache/020-tasks.md (T13b), docs/decisions/2026-11-14-004-answered-questions.md (Q1292 (b))

Scope: the diff `4df7f1581c..8dc6494515` and, since it ticks T13b, the shell side it relies on (849021b40: `scripts/test.sh`
docs part, `never docs` row). Two lenses: correctness, then consequence.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | scripts/test.sh:346 | With `quick` in the groups the docs part is dropped and the docs files run inside the scripts part, which stays cacheable (`scripts_docs` was set only under `--only scripts`). | `SCRIPT_TESTS_GROUPS=quick BAYAN_RESULT_CACHE=on bash scripts/test.sh`: a stored `scripts` pass is reused, so the docs group does not run, against T13b's "the docs group runs on every cache-on run" and Q1292 (b). | ran: probe on the test.test.sh cache stand-in printed `test: scripts reused ... not run (entry escripts)` | a818a4d16 |
| MEDIUM | scripts/test.test.sh:199 | "No script test runs twice" was covered only for docs vs `only-repo`; a docs-group file also listed in `unix` or `slow` runs in both the scripts and the docs part, and no test catches it (the groups table uses a stub `script-tests.sh` that only records arguments). | Someone adds `scripts/docs/check.sh` to `slow=(`: the scripts part and the docs part both run it; `test.test.sh` still passes. | ran: that edit, test.test.sh passed before the new check | 63901a1e4 (test) |
| LOW | scripts/test.sh:364 | The docs part runs `script-tests.sh docs` unfiltered (D020-2), so script-tests.sh's `dev` check (scripts/ci/script-tests.sh:79) runs and exits 2 on a clone with no local `dev`, though no docs-group test runs `pinned-bayan.sh`. Before T13b the docs files ran under `no-repo`, without the check. | `bash scripts/test.sh --only docs` in a single-branch clone: `test: docs FAIL 0s (exit 2)`. The repo part fails the same way there, so a full run is no worse. | ran: this container, rc 2, then passed with `PINNED_BAYAN_REF=HEAD` | todo |
| LOW | scripts/selfhost/result-cache.tsv:101 | The `never docs` reason names `.git` and Q1306 (d); the decision that bars docs is Q1292 (b) (docs inputs), and the docs tests keep off the checkout's `.git` (cut.test.sh sets `GIT_CEILING_DIRECTORIES`); only the `dev` check above reads it. | A reader takes the row to be a class-1 (.git) bar and drops it once `.git` is keyed. | read | todo |
| LOW | scripts/test.sh:344 | `--only scripts` with docs in the groups still stores its pass (docs tests included) under the key a default run looks up; that run then reports the reused scripts part with the docs tests counted in. Sound (a superset passed), the count is off. | A cache-on `--only scripts` run, then a default cache-on run: `test: scripts reused` names more tests than the part holds. | read | todo |
| LOW | docs/bayan-milestones.md:378 | Still lists T13b as deferred (the handoff left it to the dispatcher). | Milestones disagree with 020-tasks.md. | read | todo |

Tasks and questions checked: T13b's done-when, point by point, holds on the tree after the fixes (Linux split, `never docs`
row and barred lookup, macOS/Windows skip, caller's groups, no test twice, ci.yml unchanged, test.test.sh covers each).
D020-1 (branch) is housekeeping. D020-2 (`docs` unfiltered) follows T13b's text literally; its cost is the first LOW.
D020-3 (`--only scripts` folds docs back, `quick` has no docs part) is conservative for `--only scripts`; for `quick` it was
not, which is the first MEDIUM, now fixed the same way.

## Tests run

- `bash scripts/test.test.sh`: `test.test: all passed` (fixed tree).
- `bash scripts/ci/script-tests.test.sh`: all passed; `bash scripts/ci/bash32-parse.test.sh`: PASS.
- `bayan test tools/selfhost/result-cache.byn --only T13b --only "never row for repo"` (stage-1 from
  `scripts/bootstrap-build.sh`, cc): 2 passed.
- `PINNED_BAYAN_REF=HEAD BAYAN_EXE=<stage-1> bash scripts/test.sh --only docs`, cache off: `test: docs pass 45s`, 10 files.
  First run failed on `scripts/docs/check.sh`: the review brief lacked its Status/Release/Sources lines; added in this branch.
  Without `PINNED_BAYAN_REF`: `test: docs FAIL 0s (exit 2)` (the LOW above).
- Cache on: not run here; `result cache: key unavailable: toolchain zig: zig not found on PATH` (no zig in this container),
  and the docs part then ran unkeyed.

## Break-checks

- `scripts_docs=1` removed from the `quick` line: test.test.sh fails "--only scripts with quick in the groups reused a cached
  pass". Restored.
- `scripts/docs/check.sh` added to `slow=(`: test.test.sh fails "tests in two of the unix, slow and docs groups, so run by
  two parts: scripts/docs/check.sh". Restored.
- `never docs` row removed: the T13b Bayān block fails (exit 3). Restored.

## Open points for the owner

- D020-2: keep `script-tests.sh docs` as T13b says, or run `docs no-repo` so the docs part needs no local `dev` (it then
  reads no `.git` either, and the `never docs` reason would rest on Q1292 (b) alone).
- Cache-on runs of the docs and scripts parts on a host with zig (wp1 at merge), and `bash scripts/test.test.sh` under
  bash 3.2 on mb1 (the new check uses only `sort | uniq -d`).
