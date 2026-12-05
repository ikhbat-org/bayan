# 020 verifier: classes of the wp1 UNDECLARED rows

Status: draft
Release: unscheduled
Sources: wp1 verify run (tmp/w020/verify/<part>.txt), owner decision 2026-12-01

Totals before this branch: scripts 14421, parity 7632, bayan 2959, golden 176, runtime 6.

## Classes

| Class (prefix, how) | Part | Count | Verdict | Evidence |
| --- | --- | --- | --- | --- |
| docs/* read and missing (diagnostics 351, specs 259, laws 52, revisions 29, plans 28, decisions 13, audits 8, handoffs 6, export 5, misc, security, design, manifesto, docs/*.md) | scripts | ~830 | declare `docs` | scripts/docs/check.sh walks `find docs` (h); an awk scan (wp1 pid 405010) reads docs/specs |
| docs/specs, docs/bayan-style.md read | bayan | 2 | declare `docs` | src/driver/cinventory.byn |
| evals/llm read, missing | scripts | 956 | declare `evals/llm` | scripts/evals/llm-eval.test.sh, llm-sandbox.test.sh |
| editors/language-server, editors/vscode, editors/README.md | scripts | 173 | declare `editors` | scripts/release/editor-gate.sh:25, scripts/docs/prose-check.sh:26 |
| site/content, site/*.sh, site/gen | scripts | 64 | declare `site` | scripts/docs/prose-check.sh:30, scripts/ci/bash32-parse.test.sh:124 |
| work/ (done, status, archive, *.md) | scripts | 27 | declare `work` | scripts/evals/llm-eval.test.sh:517: `git status --porcelain --ignored --untracked-files=all` in the checkout refreshes its index and reads every tracked file (wp1 trace: pid 574154, cwd evals/llm/tasks, opens work/done/001-placeholder.md) |
| .github/workflows | scripts | 13 | declare `.github/workflows` | scripts/ci/install-dotnet.test.sh:69, scripts/selfhost/mutate-batch.test.sh:160, scripts/ci/inventory-check.sh:54 |
| examples/hello, examples/tally-lite | parity, bayan | 19 | declare both | tests/parity/cli-cli/build-writes-an-executable/steps:1, tally-lite-tests-pass/steps:1 |
| bench/*.sh | scripts | 7 | declare `bench` | scripts/ci/bash32-parse.test.sh:124 (git ls-files '*.sh') |
| bootstrap/bayan.c, bayan-rt.c, bayan-rt.h, README.md | scripts | 4 | declare `bootstrap` | scripts/ci/bootstrap-check.test.sh:45, prose-check.sh:26 |
| CHANGELOG.md, README.md, VERSION, global.json, .zig-version, tests/windows-known-failures.txt, .gitattributes, .gitignore | scripts | 8 | declare each | check.sh (h), prose-check.sh:20,26, install-dotnet.test.sh, install-zig.test.sh, known-failures.test.sh, git |
| tmp/<name>-test*/.git/objects/* missing, created-then-read (git object writes in a repo the test made) | scripts, parity | part of the per-test rows below | verifier gap, fixed | git writes `tmp_obj_*` (O_EXCL) then `link()`s it; the link branch of tracedCall marked every link foreign, so `createdDirs` refused the whole made repository. Fixed: a hard link of a file the run made stays the run's |
| tmp/bootstrap-check-test.*/ (repo/.cache/bayan 862, repo/.git refs 107 and objects 95, land/.cache/bayan 76) | scripts | 1337 missing, 34 created-then-read, 14 read | verifier gap, fixed by the hard-link fix | the test's `mktemp -d` and `git init` made every directory, so R3's made-directory excuse covers the lookups; git's first object `link()` marked the repository foreign and `createdDirs` refused all of it. R3 created-first missed it because the poisoned flag wins; Q1293 (b) `laterLookups` excuses only a path still the run's; `scratch` covers only the recorder's dir. Expect the rows gone on the next wp1 run |
| tmp/pre-push-test | scripts | 457 missing, 14 created-then-read | verifier gap, fixed by the hard-link fix | same excuse analysis; the repo is made at scripts/ci/pre-push.test.sh:9-12 |
| tmp/golden-commit-check-test | scripts | 348 missing, 2 created-then-read | verifier gap, fixed by the hard-link fix | same; repo made by scripts/ci/golden-commit-check.test.sh |
| tmp/release-cut-test (repo/.git/objects 152) | scripts | 333 missing, 4 created-then-read | verifier gap, fixed by the hard-link fix | same; repo made by scripts/release/cut.test.sh |
| tmp/freeze-check-test | scripts | 262 missing | verifier gap, fixed by the hard-link fix | same; repo made by scripts/ci/freeze-check.test.sh |
| tmp/reexport-check-test.* | scripts | 257 missing, 2 created-then-read | verifier gap, fixed by the hard-link fix | same; repo made by scripts/selfhost/reexport-check.test.sh |
| tmp/pre-merge-test | scripts | 235 missing, 13 created-then-read | verifier gap, fixed by the hard-link fix | same; repo made by scripts/ci/pre-merge.test.sh |
| tmp/bootstrap-fresh-test, open-dev-pr-test, pre-commit-test, ddc-test, preflight-test, script-tests-test, input-blobs-test | scripts | 216, 192, 90, 79, 49, 26, 24 missing; 12, 7, 2, 4, 2, 4, 0 created-then-read | verifier gap, fixed by the hard-link fix | same; each test's own `git init` repository |
| tmp/dist-test-*, tmp/llm-sandbox-test, tmp/glob-* | scripts | 111, 10, ~25 | verifier gap, Needs decision (symlink cascade) | the tests make symlinks on purpose (scripts/evals/llm-sandbox.test.sh:338 `ln -sfn`, lib/std/fs/glob.test.byn link loops), which poison every made directory above them; they stay UNDECLARED, which fails safe |
| tmp/parity/<class>/<case>/... under a made class dir | parity | ~6600 after the fix | verifier gap; picked: run in the scratch (done) | one symlink (git's `symlink("testing", .git/tXXX)` probe, or the cli-cli audit cases' `d/alias.byn`, `..` links) flips `createdDirs` of every made ancestor up to tmp/parity; every later rename source is then not own and its target foreign. R3 created-first, (b) `laterLookups` and `scratch` all miss it: the paths were made by the run but sit under a poisoned dir |
| tmp/cli/* | golden | most of 176 | verifier gap (same cascade, not traced) | cli cases that make links |
| tmp/zig-global read | scripts | 8092 | picked (a): fresh per recorded run (done) | scripts/ci/env.sh:12 sets it to the checkout's tmp/zig-global, which predates the run |
| tmp/cache/v1/runtime/*, tmp/golden-programs/* | bayan | most of 2959 | picked (a); Needs decision (src change) | src/driver/build.byn:757 (goldenEnv, BAYAN_CACHE tmp/cache), src/driver/goldenprograms.byn:5-6: cross-run caches that predate the run (mkdir EEXIST) |
| .git reads and misses | scripts, parity | many | picked (c); Needs decision | git in the tests reads the checkout's own repository |
| package.byn, build.zig, csharp, a, a.byn, evals/.git, evals/HEAD, work/.gitattributes, tests/.gitattributes missing | all | ~15 | real undeclared, no row | upward project and git discovery lookups of paths that do not exist; a row would key nothing |
| bootstrap/*.gch missing | scripts | 3 | real undeclared, no row | cc's precompiled-header probe beside each header |
| -lm, -lc, -lgcc, -lgcc_s, libgcc_s.so.1 missing | runtime, scripts | 6 | declared, absence-keyed (2026-12-03) | the linker probes each name as a file in its cwd (the checkout) after /usr/lib/gcc/x86_64-linux-gnu/12/. R3 created-first misses it: the run never makes the path. Q1293 (b) misses it: the path is not under `tmp/` and is never made later. `scratch` misses it: the cwd is the checkout, not the recorder's dir. The absence is a real input (a file named `-lm` there would be linked), so excusing it is unsound; input rows name each path and the key hashes it as `absent` (owner via Neon, 2026-12-03, option (c)) |
| tmp, tests, lib, docs, editors, evals read (the directory itself) | all | ~8 | real undeclared, no row | `mkdir("tmp") = -1 EEXIST` then a stat; stats of existing directories |
| out/test, Log, C:\w\X/tmp, C:\s/main | bayan | 4 | real undeclared, no row | test blocks probing relative and Windows-shaped paths that do not exist |
| .cache/bayan (CACHEDIR.TAG) created-then-read | scripts | 1 | real undeclared, Needs decision | scripts/pinned-bayan.sh:18-23 keeps the pinned compiler in <main checkout>/.cache/bayan/<sha>, a cache that predates the run; it writes CACHEDIR.TAG with a bare O_CREAT and reads it back. No row: the cache is keyed by the `dev` commit |

Verdict counts: declare 11 classes (18 rows); verifier gap 13 (8 per-test repository rows fixed by the hard-link fix, the symlink-read hole fixed, the parity cascade moved to the scratch, golden tmp/cli not traced, the deliberate-symlink tests under Needs decision, the linker cwd lookups declared absence-keyed 2026-12-03); picked 4 (zig-global and parity done; .git decided (d) and golden-programs decided 2026-12-03, both not built yet); real undeclared 5 (4 with no row, .cache/bayan decided 2026-12-03: moves with the .git split); not classified 0.

## Fixes

- tools/selfhost/result-cache.byn, tracedCall's link branch: `link`/`linkat` of a source that is not foreign and that createdByTree excuses does not mark the target foreign. A hard link holds bytes the run wrote and is never a directory, so no `..` passes through it. A symlink, or a hard link of a file the run did not make, still marks it. Kept trace tests/cases/result-cache/hard-link.trace; test "a hard link to a file the tree made keeps the made directory the tree's; one to an older file does not (020 wp1 undeclared, R3)". Without the `own` check, MERGE_HEAD comes back UNDECLARED and the test fails.
- tools/selfhost/result-cache.byn, createdByTree: a foreign path (or one below a foreign path) is refused before the exact `created` check. Every link's own path is in `created`, so a read through a run-made symlink to a file that predates the run (`notes/secret.md`) was excused. A call on the link itself (lstat, readlink: `own`) is still the run's. Kept trace symlink-read.trace; test "a read through a symlink the tree made is no read of the tree's own; the readlink of it is (020 wp1 undeclared, R3)". With the old order, verify exits 0 on the trace. Expect UNDECLARED counts to rise on the next wp1 run.
- Fixed (2026-12-04, item 4 verifier side, owner "record symlink targets from the trace at call time"): tools/selfhost/result-cache.byn records each `symlink`/`symlinkat` target as the trace makes it (`TraceState.links`, ended by `unlink`, `rename` or a new link) and walks every path through those links at the call (`linkedPath`), so a scratch link deleted or re-pointed before verify no longer excuses the read; links the trace did not make keep the on-disk walk. Kept traces symlink-deleted, -repointed, -chain, -loop, -own. Part (a), links under the recorder's scratch, is open.

## Picks (round 2)

Picked by Opus with a review critic (tmp/w020/critic-declare.out); Neon was unavailable.

| Class | Pick | Done here | Critic's risk |
| --- | --- | --- | --- |
| 1 tmp/zig-global | (a) fresh `ZIG_GLOBAL_CACHE_DIR` per recorded run | tools/selfhost/result-record.byn tracedRun sets it to `<scratch>/zig-global` in the part's env, before scripts/test.sh sources scripts/ci/env.sh, which keeps a caller's value (env.sh:9). Unrecorded runs keep tmp/zig-global. L071 test clause | every recorded run pays one cold libc and compiler_rt build; env.sh:4-5 records such rebuilds past the 300 s per-case limit (ci run 44276585184). The first golden or scripts case that links can time out and record a false failure: watch the next wp1 run |
| 2 .git | (c) throwaway repos | the six tests that `git init` their repo under tmp/ (scripts/ci/pre-push, golden-commit-check, freeze-check, pre-merge, scripts/selfhost/reexport-check, scripts/release/cut `.test.sh`) export `GIT_CEILING_DIRECTORIES="$root/tmp"`, `GIT_CONFIG_GLOBAL=/dev/null`, `GIT_CONFIG_NOSYSTEM=1`; the rest under Needs decision | a clone of the checkout reads .git again; a test git without `GIT_CEILING_DIRECTORIES` and isolated config reads outside its scratch |
| 3 tmp/cache, tmp/golden-programs | (a) per-run dirs | not done; see Needs decision | goldenprograms.byn hard-codes the dir; R6 names only `BAYAN_CACHE` |
| 4 symlink cascade | run the parity work dirs in the scratch | scripts/parity/run.sh takes `BAYAN_PARITY_DIR` (default tmp/parity); the recorder sets it to `<scratch>/parity`, where verify resolves links on disk (result-cache.byn `physicalPath`/`linkPath`). L071 test clause | text folding (option (b)) would excuse `link/..` reads landing in a pre-existing tmp/parity: not taken. Golden tmp/cli links are not moved |

## wp1 rerun (79e7a1fa4, 2026-12-02)

- scripts: rc=1 in 7071 s, UNDECLARED 161 (was 14421), UNRESOLVED 66380. Every UNDECLARED prefix falls in a class above: .git refs/objects/info 37 (class 2, Needs decision); tmp/glob-* 25 and tmp/llm-sandbox-test 10 (deliberate-symlink tests, Needs decision); .cache/bayan 4 (pinned compiler cache, Needs decision); tmp/zig-global 2 (tests that set their own zig cache); the rest single test-dir reads of the same symlink cascade. No new class.
- UNRESOLVED: 46678 `newfstatat`, 18869 `unlinkat`, 829 `openat`, all `*at()` calls relative to a dir fd the trace does not open: `rm -rf`/`find` walking through `F_DUPFD` copies, the verifier gap already in work/todo.md (fcntl `F_DUPFD`/`F_DUPFD_CLOEXEC`, `CLONE_FILES`). Unresolved rows bar the part, which fails safe.
- Two test failures, both fixed: scripts/parity/run.test.sh read tmp/parity while the recorder's `BAYAN_PARITY_DIR` pointed elsewhere (fixed here: the test unsets it); gen-driver-files.test.sh failed on dev itself (diagdocs.byn stale after the 028 BYN2241 doc revision, fixed on dev by fix/diagdocs-regen).
- golden: not verified. The traced run hit the 10800 s strace timeout (40e0a8627), and WSL went past its 15 GB cap (vmmemWSL 16.8 GB) and hung. See Needs decision.

## wp1 rerun after T13a rows (04ac3c621, 2026-12-03)

- scripts rc=1 in 1725 s, UNDECLARED 18; parity rc=1 in 557 s, UNDECLARED 16; runtime rc=1 in 27 s, UNDECLARED 1. Every part passed under the trace (result cache off). result-cache tests 19 passed; recorder proven.
- Every UNDECLARED line is one of the four T13a Needs-decision items: `tmp` read (1 per part), `tmp/result-record` and its `.git`/`HEAD` probes (parity), the checkout `.git` and `tmp/.git` walk-up (parity, 11), the deliberate-symlink tests (scripts, 17). No new class.
- Owner picks (2026-12-03) for the four items under "Needs decision" in the wp1 run 86ddf3bb2 section:
  1. Parity reads the checkout .git: (a). Built: scripts/parity/run.sh exports `GIT_CEILING_DIRECTORIES` at each case's work dir parent for the `cli-*` tools (the parity part's; the other tools' originals find the checkout through git, review-brief its `scripts/selfhost/specs.tsv`); test: scripts/parity/run.test.sh "git in a cli-* parity work directory found a repository above it".
  2. `tmp` read: (a). Built: verify takes a metadata-only call (the stat family, `access`/`faccessat`, `statx`; not `readlink`) on exactly `<top>/tmp` as no read; test: result-cache.byn "verify takes a metadata-only call on exactly tmp as no read, and still bars its listing, a readlink of it and a path below it (020 T13a item 2)".
  3. `tmp/result-record` read: (a). Built: the same excuse for exactly the scratch's parent; test: result-cache.byn "verify takes a metadata-only call on exactly the scratch's parent as no read, and still bars its listing, a readlink of it and a sibling of the scratch (020 T13a item 3)".
  4. Deliberate-symlink tests: (b), they stay UNDECLARED; the reason is in `work/todo.md` (the 020 verifier scratch-symlink entry).

Recorded in `docs/decisions/2026-12-02-014-owner-picks-028-020.md` (items 5 and 6).

- .git (class 2): (d), none of (a)–(c) below. The script tests that read the checkout's own .git (its `git ls-files` set, the commit `dev` names, `scripts/pinned-bayan.sh`) move to their own scripts part, which has no cache row and always runs. The script tests that read no checkout .git stay cacheable. Not built yet; two gaps to close when it is:
  - the eight tests not yet isolated (bootstrap-fresh, open-dev-pr, pre-commit, ddc, preflight, script-tests, input-blobs, bootstrap-check) are each either isolated like the six above or moved to the uncached part;
  - parity is not in class 2's list yet: check its scripts for .git reads before the split.
  - Built 2026-12-03 (T13c): `repo=(…)` in scripts/ci/script-tests.sh lists the script tests below; `no-repo`/`only-repo` filter a run or a list by it. scripts/test.sh runs the groups' `no-repo` files in the scripts part and their `only-repo` files in a new `repo` part (after scripts, before runtime, skipped on Windows), and a `never repo` row bars it. Every other file `script-tests.sh list` prints reads no checkout .git: the six isolated tests above, and install-dotnet (:71 names git only inside a grep pattern), memory-gate (:56 stubs pinned-bayan.sh in its copy), result-cache-nightly (:30-32, :54 grep text only), reexport-check (:85 stubs REEXPORT_RUNNER, so reexport-check.sh:354 never runs pinned-bayan.sh). The repo tests, each with the line that reads .git:
    - scripts/ci/bash32-parse.test.sh: `git -C "$root" ls-files` (:124).
    - scripts/ci/script-tests.test.sh: its scratch repo under `$root/tmp` has no `GIT_CEILING_DIRECTORIES` (:31), and its copy of script-tests.sh runs `git rev-parse` there.
    - scripts/ci/pre-commit.test.sh: scratch repo under tmp/ without the ceiling (:14).
    - scripts/ci/open-dev-pr.test.sh: scratch repo under tmp/ without the ceiling (:19); open-dev-pr.sh:20 runs git in it.
    - scripts/ci/bootstrap-fresh.test.sh: scratch repo under tmp/ without the ceiling (:21).
    - scripts/ci/bootstrap-check.test.sh: scratch repo under tmp/ without the ceiling (:51); :153 runs land.sh, which runs bayan-tool.sh (land.sh:33) and pinned-bayan.sh (land.sh:92).
    - scripts/ci/ddc.test.sh: scratch repo under tmp/ without the ceiling (:38).
    - scripts/ci/result-cache-bar.test.sh: scratch repo under tmp/ without the ceiling (:21).
    - scripts/dist.test.sh: scratch repo `$root/tmp/dist-test-$$/repo` without the ceiling (:47); dist.sh:49, :81 run `git -C` on it.
    - scripts/release/preflight.test.sh: scratch repo under tmp/ without the ceiling (:41).
    - scripts/release/release-workflow.test.sh: `git -C "$root" tag -l` (:26).
    - scripts/bayan-tool.test.sh: runs bayan-tool.sh (:16), which runs pinned-bayan.sh (bayan-tool.sh:23).
    - scripts/parity/run.test.sh: runs parity/run.sh per tool (:16); each tool's impl is `bash $ROOT/scripts/bayan-tool.sh …` (tests/parity/coverage-gate/impl).
    - scripts/test.test.sh: `git -C "$root" rev-parse HEAD` (:284).
    - scripts/selfhost/land-export.test.sh: runs land-export.sh (:64) on a dest under `$root/tmp` (:12); land-export.sh:54-55 `git -C "$dest" rev-parse`/`check-attr` walks up to the checkout.
    - scripts/ci/windows-paths.test.sh: `cd "$root" && git ls-files` (:36).
    - scripts/ci/input-blobs.test.sh: `cd "$root"; check` (:61-62) runs `git ls-files`/`git cat-file` (:15-16).
    - scripts/quality/coverage.test.sh: runs coverage.sh (:52), which runs bayan-tool.sh (coverage.sh:82).
    - scripts/quality/converters.test.sh: runs bayan-tool.sh (:19).
    - scripts/ci/llm-eval-smoke.test.sh: runs llm-eval-smoke.sh (:19, :31), whose :79, :85 run bayan-tool.sh and so pinned-bayan.sh.
    - scripts/evals/llm-eval.test.sh: `git rev-parse` (:8); pinned-bayan.sh (:268, :493).
    - scripts/evals/llm-sandbox.test.sh: `git rev-parse --git-common-dir` (:87), `git show` (:84).
    - scripts/sabk/sabk.test.sh: pinned-bayan.sh (:21).
  - Still open: the parity part (scripts/parity/run.sh cli-* against the driver) was not checked for .git reads.
- Key rows: (a) now. The declared-input rows stay as built and the lower reuse they give is accepted. Per-part keys (c) are the next 020 follow-up (`work/todo.md`); (b) is not taken.
- Golden part verification: (b), shard it; the four-shard wp1 run (`tmp/w020/golden-shards.sh`) is recorded below when it ends.

## Golden shards on wp1 (2026-12-02)

`tmp/w020/golden-shards.sh`, four shards in the Debian WSL; every shard's traced or rerun test result passed. Logs: `/home/sy/bayan-t13-<sha>/tmp-record-golden.<i>of4.log` on wp1.

| Shard | Commit | Seconds | UNDECLARED | UNRESOLVED |
| --- | --- | --- | --- | --- |
| 1/4 | e83fc2634 | 7465 | 7 | 96 |
| 2/4 | 968397215 | 4293 | 1551 | 8 |
| 3/4 | d4192238e | 8833 | 94 | 167 |
| 4/4 | 64583a2cd | 4365 | 7 | 14 |

Every UNDECLARED prefix falls in a class above; no new class.

| Prefix | Shards | Count | Class |
| --- | --- | --- | --- |
| tmp/cli/<test>/… missing, read, created-then-read | 2, 3 | 915 missing + 72 read (2); 81 read + 6 created-then-read (3) | golden tmp/cli links (Needs decision) |
| tmp/cache/v1/… read | 2 | 505 | class 3 |
| tmp/golden-programs/<hash>/… read | 2 | 27 | class 3 |
| tmp/p/<hash>, tmp/p/<hash>.case read | 2 | 13 | class 3: the per-case golden program scratch, hard-coded at src/driver/goldenprograms.byn:1895 |
| .git read; tmp/.git, tmp/HEAD missing | 2 | 7; 3 | class 2 |
| package.byn, build.zig, tmp/package.byn, tmp/build.zig, tmp/scaffold, tmp/racedir, tmp/output missing | all | 1–3 each | upward discovery lookups and probes of paths that do not exist (real undeclared, no row) |
| tmp read (the directory), tmp/bootstrap-build/bayan-stage1/… read | all | 1 each | directory stat; the stage-1 compiler under test, which predates the run |
| out/test created-then-read, probed-then-created | all | 1 each | test blocks probing a relative path (real undeclared, no row) |

The tmp/cache, tmp/golden-programs and tmp/p rows appear only in shard 2; why the other shards' cases read none was not traced (a warm clone is the likely cause). Under decision 9 they stay undeclared until class 3's per-run directories exist.

UNRESOLVED: `*at()` calls relative to a dir fd the trace does not open (shard 3: `N/tally`, `N/SHA256SUMS`, `N/BUILDINFO.json`, the T12 dist tests; shard 1: `N/program`, `N/arithmetic`; shard 2: six zig object files, `units.tsv`, `golden.log`). The same `F_DUPFD` verifier gap as the scripts part; they bar the part, which fails safe.

## wp1 run 86ddf3bb2 (2026-12-03)

Logs: `tmp/w020/record-86ddf3bb2/{scripts,parity,runtime}.log` (summary lines only; the recorder removed the traces, so every accessor below is inferred from the test sources, `inferred (source)`, and the next wp1 run confirms the rows). UNDECLARED: scripts 31, parity 24, runtime 1. The `repo` part was not run; `bayan` and `golden` have `never` rows. Rows added to scripts/selfhost/result-cache.tsv; the `.github/workflows` row widened to `.github`. The absence-keyed rows follow the 2026-12-03 `-lm` decision, which supersedes "a row would key nothing" for the root-level `build.zig`, `package.byn` and `csharp` probes in the classes table.

| Prefix | Part | Count | Resolution | Evidence |
| --- | --- | --- | --- | --- |
| tests/tooling, tests/tooling/mcp, tests/tooling/mcp/replay.test.sh, replay.sh read | scripts | 4 | `input tests/tooling` | inferred (source): scripts/ci/script-tests.sh:15 runs replay.test.sh, which runs replay.sh |
| lib read | scripts | 1 | `input lib` | inferred (source): scripts/docs/check.sh:109 `[ -d lib ]`, grep -r lib |
| .github read | scripts | 1 | `input .github` (was `.github/workflows`) | inferred (source): scripts/dotnet-env.test.sh:25-26 `[ -d .github ]`, `find .github` |
| csharp missing | scripts | 1 | `input csharp`, absence-keyed | inferred (source): scripts/docs/check.sh:109 `[ -d csharp ]` |
| tmp/bootstrap-build/bayan-stage1 read | scripts, parity | 1, 1 | `input tmp/bootstrap-build` | inferred (source): the BAYAN_EXE scripts/bootstrap-build.sh:13,32 writes; parity runs it per case (scripts/parity/run.sh:99), scripts first at scripts/ci/std-test-files.test.sh:20 |
| build.zig missing | scripts, parity | 1, 1 | `input build.zig`, absence-keyed | inferred (source): zig's upward build.zig lookup from its cwd (parity.log:170-176 continues to /home/sy/build.zig, /build.zig); parity cases run at scripts/parity/run.sh:99 |
| tmp/build.zig missing | parity, scripts | 1, 1 | `input tmp/build.zig`, absence-keyed | inferred (source): the same lookup from a cwd under tmp/ (parity: scripts/parity/run.sh:99; scripts.log:94466 accessor not traced, the row keys it either way) |
| tmp/result-record/build.zig missing | parity | 1 | `input tmp/result-record/build.zig`, absence-keyed | inferred (source): the same lookup from a case work dir in the recorder's scratch, scripts/parity/run.sh:60,99 |
| package.byn, tmp/package.byn, tmp/result-record/package.byn missing | parity | 3 | `input` each, absence-keyed | inferred (source): the driver's upward package lookup from a case work dir, scripts/parity/run.sh:99 (parity.log:912-916) |
| .git read, HEAD, objects, refs, config, index, info/exclude read; .git/commondir, tmp/result-record/{.git,.git/HEAD,HEAD}, tmp/{.git,.git/HEAD,HEAD} missing | parity | 14 | (c) parity case reads the checkout .git: Needs decision | inferred (source): `bayan dist` in a case work dir, src/driver/dist.byn:273-291 (`rev-parse --is-inside-work-tree`, `check-ignore -q package.byn`, `status --porcelain`) finds no repo below the checkout and walks up to it; cases tests/parity/cli-output/dist-writes-a-version-directory-and-latest and the other cli-output dist cases |
| tmp read | scripts, parity, runtime | 1, 1, 1 | Needs decision (class "real undeclared, no row") | inferred (source): scripts/test.sh:76 `mkdir -p "$root/tmp"` (line 86 of all three logs); runtime/tests/run.sh:22 too |
| tests read | scripts, parity | 1, 1 | `input tests` | inferred (source): scripts: tests/tooling/mcp/replay.test.sh:8 `cd …/../../..`; parity: parity.log:844 sits between the cli-cache cases' `tar` probes and `5/audit`, the `$WORK/audit` argument of tests/parity/cli-cli/audit-lists-every-bypass-with-its-reason/args, the first cli-cli audit case; the call itself not traced, the row keys it either way. Sound: no part writes under tests/ (the logs' TRACKED WRITE lines name none) |
| tmp/result-record read | parity | 1 | Needs decision | inferred (source): the recorder's own parent dir, read on the upward walk from a case work dir (scripts/parity/run.sh:60,99) |
| tmp/bootstrap-build read | scripts | 1 | `input tmp/bootstrap-build` (was `tmp/bootstrap-build/bayan-stage1`) | inferred (source): scripts.log:94464 sits after diagnostic-codes.test.sh's `4/ex-BYN*` lines and before nightly-modes.test.sh's `5/safe`, `5/fast`; between them scripts/ci/script-tests.sh:22 runs std-naming-lints.test.sh (:167) and selfhost-path-dirname-root-panic.test.sh (:44), each a `bayan build` with BAYAN_EXE the stage-1 driver in that directory. Sound: scripts/bootstrap-build.sh:31-37 writes the directory (stage 0, stage 1, the stage logs) before the run, and no recorded test writes it (bootstrap-build.test.sh passes `--out` under its mktemp dir) |
| tmp/.gitattributes missing | scripts | 1 | `input tmp/.gitattributes`, absence-keyed | inferred (source): scripts/selfhost/reexport-check.sh:114 `git hash-object --stdin-paths` on absolute paths under tmp/, run by scripts/selfhost/reexport-check.test.sh; git reads the .gitattributes of each directory from / down (scripts.log:16104-16108: /home, /home/sy, tmp; lines 16060-16130 around it are land-export.sh's work files and the test's repo fixture: Big.cs, reexport-check.sh, freeze-csharp.sh). A file there would change the blob ids, so its absence is an input |
| tmp/mcp-replay.*/…/ws/link (4), tmp/mcp-replay-test.*/sessions/one/workspace/link read, …/sessions/none/in.jsonl missing | scripts | 6 | Needs decision (deliberate symlink) | inferred (source): tests/tooling/mcp/replay.test.sh:30 `ln -s`; replay.sh copies the workspace with links kept |
| tmp/fs-copy-self/link.txt read, tmp/fs-real/missing missing | scripts | 2 | Needs decision (deliberate symlink) | inferred (source): lib/std/fs/fs.test.byn:68, :131, run by scripts/ci/std-test-files.test.sh:20 |
| tmp/glob-loop (1), tmp/glob-cross (6), tmp/glob-twice (2) | scripts | 9 | Needs decision (deliberate symlink) | inferred (source): lib/std/fs/glob.test.byn:93, :103, :106, :117, run by scripts/ci/std-test-files.test.sh:20 |
| VOLATILE /usr/bin/awk | parity (also scripts) | 1 (1) | `volatile /usr/bin/awk` | inferred (source): scripts/test.sh:104 (parity.log:2320; scripts.log:784) |
| VOLATILE /usr/bin/tail | runtime, parity (also scripts) | 1, 1 (1) | `volatile /usr/bin/tail` | inferred (source): scripts/test.sh:109 (runtime.log:1160), scripts/parity/run.sh:130 (parity.log:766; scripts.log:5482) |

Counts: 21 lines (scripts 13, parity 8) by 12 new `input` rows and the widened `.github` row; 2 `volatile` rows; test changes 0; (c) .git readers 14 (parity, Needs decision); Needs decision 21 (tmp 3, tmp/result-record 1, deliberate symlinks 17).

UNRESOLVED (scripts 47840, parity 83, runtime 85): the known `F_DUPFD` verifier gap above; no change.

Needs decision:

- Parity reads the checkout .git (14 lines, parity.log:1280-1306): `bayan dist` cases (src/driver/dist.byn:273-291) run git in a work dir with no repo of its own, and git walks up to the checkout. (a) scripts/parity/run.sh exports `GIT_CEILING_DIRECTORIES` at the work dir's parent, as the six isolated script tests do; `distReadSource` then returns null as it does today (tmp/ is ignored, `check-ignore` exits 0), so the expected output should not change. (b) Move the dist cases to the uncached `repo` part. (c) Leave parity barred.
- `tmp` read (scripts, parity, runtime; scripts/test.sh:76, runtime/tests/run.sh:22): a stat of the checkout's scratch dir. `input tmp` would hash what the run writes. (a) The verifier treats a metadata-only call on exactly `tmp` as no read (a verifier change). (b) Leave it: every part stays barred.
- `tmp/result-record` read (parity): the recorder's parent dir. Not declarable (the run writes below it). (a) The verifier's `scratch` excuse covers a metadata-only call on its parent. (b) Leave it.
- Deliberate-symlink tests (17 lines): tmp/mcp-replay* (tests/tooling/mcp/replay.test.sh:30, replay.sh), tmp/fs-copy-self and tmp/fs-real (lib/std/fs/fs.test.byn:68, :131), tmp/glob-* (lib/std/fs/glob.test.byn:93, :103, :106, :117). (a) Make the links under the recorder's scratch (a variable like `BAYAN_PARITY_DIR`), where verify resolves links on disk. (b) Leave them UNDECLARED, which fails safe.
- Every other VOLATILE line: no rows added (T13a brief 2026-12-03: only /usr/bin/awk and /usr/bin/tail here). Lines per tree prefix:

  | Prefix | parity | runtime | scripts |
  | --- | --- | --- | --- |
  | / (itself), /home (itself), /home/sy (itself), checkout root (itself) | 1 each | 1 each | 1 each |
  | /tmp | 4 | 1 | 1 |
  | /mnt/c | 290 | 116 | 174 |
  | /usr/local | 239 | 220 | 304 |
  | /usr/lib | 114 | 15 | 133 |
  | /usr/share | 96 | 0 | 24 |
  | /usr/bin (without awk, tail) | 44 | 25 | 70 |
  | /usr/sbin | 44 | 24 | 61 |
  | /usr/x86_64-linux-gnu | 15 | 25 | 30 |
  | /usr/games, /usr/lib32, /usr/lib64, /usr/libx32, /usr (itself), /usr/pyvenv.cfg | 13 | 2 | 12 |
  | /home/sy/bayan-tools (zig dir PATH misses) | 75 | 24 | 70 |
  | /home/sy/* other (build.zig, package.byn, .gitattributes probes) | 6 | 0 | 6 |
  | /home/build.zig, /home/package.byn, /home/.gitattributes | 2 | 0 | 2 |
  | /etc | 51 | 7 | 15 |
  | /lib (itself), /lib/x86_64-linux-gnu, /lib/tls, /lib/glibc-hwcaps, /lib/x86_64, /lib/libnuma.so, /lib/ld-musl-*, /lib64 | 21 | 22 | 96 |
  | /bin, /sbin | 11 | 5 | 7 |
  | /proc (itself), /proc/self, /proc/<pid>, /proc/filesystems, /proc/mounts, /proc/uptime | 9 | 3 | 150 |
  | /sys, /dev | 3 | 0 | 9 |
  | /.git, /HEAD, /build.zig, /package.byn | 5 | 0 | 1 |
  | /opt, /xdg, /elsewhere | 5 | 0 | 1 |

## wp1 rerun after the 86ddf3bb2 rows (560d9708b, 2026-12-03)

| Part | UNDECLARED at 04ac3c621 | UNDECLARED at 560d9708b |
| --- | --- | --- |
| scripts | 18 | 17, all deliberate-symlink tests (owner pick 4(b): they stay UNDECLARED until the verifier records link targets) |
| parity | 16 | 0 |
| runtime | 1 | 0 |

The result-cache tests passed (19), and the recorder is proven. Two untraced reruns failed. Neither is a recorder problem; both are dev regressions from plan 026:
- **parity `cli-cache`** (macOS too): `a-second-worktree-compiles-nothing`, `cache-stats-and-clean-cache` (`scripts:  0` expected, got 1) and `moving-a-project-keeps-its-cache-hits`. Project build keys and manifests are stored in `cache/v1/scripts`, and the key includes the project's root path, so `cache stats` counts them and a moved project or a second worktree adds entries. The fix goes to the review fix branch for `ab4a542..0fecebbb8`.
- **runtime `executable-path.c`** (Linux only, exit 139): the test defined `_POSIX_C_SOURCE` alone. glibc then hides `realpath`, so its implicit `int` return truncated the pointer. Fixed on `fix/exe-path-test-realpath` (`_XOPEN_SOURCE 700`), merged into dev; it passes on wp1 Debian and macOS.

## Needs decision

- Golden part verification: decided (b), shard it (2026-12-02). Done above: all four shards finish inside the timeout with WSL under its cap.

- .git (class 2), decided 2026-12-02 (above). The scripts-part tests that read the checkout's own .git need its real index or history, so a throwaway repo would test something else:
  - scripts/ci/bash32-parse.test.sh:124, scripts/ci/windows-paths.test.sh:36, scripts/ci/input-blobs.test.sh:15: `git ls-files` of the checkout (the tracked set is what they check).
  - scripts/ci/bootstrap-check.test.sh:72 (`git rev-parse dev`), scripts/evals/llm-eval.test.sh:8 and every test that runs scripts/pinned-bayan.sh: they build the commit `dev` names.
  - scripts/ci/script-tests.sh itself checks `dev` before the run.
  - Tests that make their own repo under tmp/: pre-push, golden-commit-check, freeze-check, pre-merge, reexport-check and release cut now export `GIT_CEILING_DIRECTORIES="$root/tmp"`, `GIT_CONFIG_GLOBAL=/dev/null` and `GIT_CONFIG_NOSYSTEM=1`, so git stops below the checkout's .git and reads no machine config. Not done: bootstrap-fresh, open-dev-pr, pre-commit, ddc, preflight, script-tests, input-blobs, bootstrap-check.
  - Options: (a) declare `.git`: the key changes on every commit. (b) Excuse it: unsound for history-dependent results. (c) Declare `.git/index` plus the refs these tests name: needs a verifier change to key part of .git.
- tmp/golden-programs and tmp/cache (class 3). src/driver/goldenprograms.byn:190 hard-codes `tmp/golden-programs`, and R6 names only `BAYAN_CACHE`. A per-run directory needs a `src/` change (a setting the recorder can point at its scratch), a bootstrap regen and an R6 change. Until then the bayan part stays barred, which fails safe. Excusing the dirs is unsound: a stale program hides compiler reads. **Decided 2026-12-03 (owner via Neon):** one `src/driver` scratch-root variable the recorder points at its scratch, covering `tmp/golden-programs`, `tmp/cache` and `tmp/p`, done with the tmp/cli item as one change and one bootstrap regen. Meanwhile `bayan` closes T13a with a `never` row.
- Linker cwd lookups (`-lm`, `-lc`, `-lgcc`, `-lgcc_s`, `libgcc_s.so.1`). (a) Link with the cwd in the recorder scratch: sound, but the runtime part and the scripts tests link from the checkout. (b) Excuse failed cwd lookups of `-l*` and `lib*.so*` names: unsound, since a file of that name would be linked. (c) An `input` row keyed on each name's absence. **Decided (c), owner via Neon 2026-12-03, done:** the names are paths in the checkout (the linker's cwd), so plain `input` rows cover them and `walkGroup` keys a missing one as `absent`; no verifier change was needed.
- The pinned compiler cache (<main checkout>/.cache/bayan). (a) The recorder points scripts/pinned-bayan.sh at a cache in its scratch: sound, but each recorded run builds the pinned compiler, and pinned-bayan.sh needs a variable for it. (b) Excuse it: unsound, since a stale binary hides its build. **Decided 2026-12-03 (owner via Neon): neither.** Every pinned-bayan.sh caller reads `dev` from .git and moves to the uncached part with the .git split; revisit only if a cacheable part calls it.
- Golden tmp/cli links (the class 4 cascade outside parity): the golden runner's cli case dirs stay under tmp/cli. Moving them into the scratch needs a `src/driver` change. **Decided 2026-12-03 (owner via Neon):** the same scratch-root variable as tmp/golden-programs; meanwhile `golden` closes T13a with a `never` row.
- Built 2026-12-04 (class 3, golden tmp/cli links, item 4 (a)): `BAYAN_SCRATCH_DIR` (src/driver/golden.byn `goldenScratchRoot`, relative refused with exit 2) roots tmp/cache, tmp/golden-programs, tmp/p and tmp/cli; tools/selfhost/result-record.byn sets it to its scratch; lib/std/fs/fs.test.byn, lib/std/fs/glob.test.byn and tests/tooling/mcp/replay.test.sh make their links under it. The bootstrap regen (at landing) and the removal of the `never` rows bayan and golden (after the confirming wp1 pass) are still to do.

## wp1 re-record with the scratch root (142c9c0628, 2026-12-04)

bayan part: rc=1 in 58 min, UNDECLARED 66 (was thousands under tmp/cache, tmp/golden-programs and tmp/p: the scratch root moved them). Four test failures: three 60 s timeouts while the four golden shards ran beside it, and T41b (`goldenprograms.byn` sliced scratch paths by `tmp/`, fixed in dfa2a4dd87). Golden shards: still running when this was written.

| Path (bayan part) | Lines | Verdict | Source and treatment |
| --- | --- | --- | --- |
| tmp/selfhost-bounds/key-*/cache/v1/..., key-builds/p/out/..., key-project-main/x | 59 | deliberate symlink, item 4 (a) | src/driver/bounds.byn `keyTools` links `bin1/cc`, `bin2/cc` in each key-* tree, which poisons every made directory above (class 4). `boundFresh` now roots the trees at `goldenScratchRoot()`, as fs/glob/mcp-replay did on 2026-12-04 |
| tmp/w/bayan-stage1 read | 1 | harness | the wp1 chain built into tmp/w, not the declared tmp/bootstrap-build; the confirming run uses `OUT=tmp/bootstrap-build` |
| tmp/sabk-law046/sweep.tsv missing | 1 | declared, absence-keyed | src/sabk/enc/encode.test.byn:315 reads the L046 sweep when present |
| tmp/l009 missing | 1 | declared, absence-keyed | src/driver/golden.byn:1283 clears it at the end of a driver test's golden run that made none |
| tmp/بيت missing | 1 | declared, absence-keyed | src/driver/golden-a040.test.byn:10 |
| C:\w\X/tmp/t9-fix/cs/post, C:\s/main broken missing | 2 | excused (2026-12-05) | Windows fixtures that are relative checkout paths off Windows (goldenexport.byn:3277, goldenprograms.byn:2472). An `input` row cannot hold them (`inCheckout` refuses `\` and `:`, which leave the checkout on Windows; the two rows first added refused the lists file and left the key unavailable), so the verifier's `windowsShaped` excuses a failed lookup whose first segment holds `\` or `:` when the run never makes it; one it makes or reads stays UNDECLARED |
| Log missing | 1 | declared, absence-keyed | a checkout-relative probe; the source is not pinned (the trace left with the recorder's scratch) |
| out/test probed-then-created | 1 | excused (Neon 2026-12-05: option b scoped to `out/test`) | src/driver/test.byn:660 `Io.createDirectory(<cwd>/out/test)` before writing results.json, never read back; the verifier's `scratchExcusable` now covers `out/test` as it does `tmp/`; a read under it, or any other `out/` path, stays UNDECLARED |

## wp1 confirming pass (e810b53ab1, 2026-12-05)

bayan part (rerun with `OUT=tmp/bootstrap-build`): UNDECLARED 0. Its rc=1 was not only the VOLATILE bars: `src/driver/test-pool.test.byn` `poolWatchPeak` (from dev, spec 029) calls `boundFresh`, which `uses env` since the scratch-root change, and did not declare it (BYN6002), so the driver test blocks did not compile. Fixed on the branch (74b6244b62). Golden shards 1/8 and 2/8:

| Path (golden part) | Lines | Verdict | Source and treatment |
| --- | --- | --- | --- |
| tmp/w/bayan-stage1 read | 1 per shard | harness | as in the 142c9c0628 table: the chain built into tmp/w |
| tmp/output missing | 1 per shard | declared, absence-keyed | src/driver/golden.byn:1283 clears it at the end of a golden run |
| tmp/style-cache missing | 1 (2/8) | declared, absence-keyed | the same cleanup loop |
| tmp/scaffold missing | 1 (4/8) | declared, absence-keyed | the same cleanup loop (golden.byn:1283; the scaffold cases make tmp/scaffold/new-<layout>, :2418) |
| out/test read | 1 (4/8) | excused (Neon 2026-12-05: option (a), tightened) | test.byn:660 `mkdir` gets EEXIST and stats the existing directory, because golden 2/8 ran earlier in the same clone and left out/test behind. The verifier now excuses a stat-family call (not access, not readlink) on exactly `<top>/out/test` after a `mkdir` of it failed with EEXIST; a stat without that mkdir, a listing, or anything under out/test stays UNDECLARED. Rejected: an input row (results.json holds elapsed time, so the key would churn on every developer checkout), and calling it a harness artifact (a warm checkout would still bar golden) |
| .git (commondir missing, config, HEAD, index, info/exclude, objects, refs), tmp/.git missing, tmp/.git/HEAD missing, tmp/HEAD missing | 12 (3/8) | fixed in the driver | the `dist` out case (golden.byn `goldenOut`) runs `bayan dist` in tmp/output/dist-layout/tally, and its `git -C … rev-parse --is-inside-work-tree` walked up to the checkout's .git. OutputTests.cs ran these cases in a fresh temp dir outside any work tree; the out cases now pass `GIT_CEILING_DIRECTORIES=<case dir>` as goldenexport.byn:686 does (2d4460e6b5). Expected output unchanged (tmp/ is ignored, so the source read was null either way) |

## wp1 final pass (74b6244b62, 2026-12-05)

golden 2/8: UNDECLARED 0. bayan part: UNDECLARED 38, all new, because the driver test blocks compiled for the first time (the poolWatchPeak fix):

| Path (bayan part) | Lines | Verdict | Source and treatment |
| --- | --- | --- | --- |
| .git (HEAD, commondir, config, objects, packs, commit-graph, refs, index, info/exclude), tmp/.git missing, tmp/.git/HEAD missing, tmp/HEAD missing | 32 | fixed in the test | src/driver/test-t29.test.byn:107 ran `test --changed` on tmp/test-t29/project, which was not a repository, so `git rev-parse` and `git diff HEAD` walked up to the checkout and read its .git; found with a logging git shim on the Mac. The block now makes its own repository and commits its sources first (48e27a9264), as the other `--changed` blocks do |
| tmp/no-such-file.byn, tmp/no-such-dir missing | 2 | declared, absence-keyed | src/driver/parser-t13.test.byn:33, :75 |
| tmp/byn-unobservable/package.byn missing | 1 | declared, absence-keyed (row on the directory) | src/driver/quality.byn:1222 compiles in memory at that directory |
| tmp/test-t29-no-such.byn, a.byn missing | 2 | declared, absence-keyed | test.byn:128 stats the path the option parser is given (test-t29.test.byn:81, :206) |
| tmp/walk-t29-no-such missing | 1 | declared, absence-keyed | src/driver/walk-t29.test.byn:36 |

Failing blocks, separate from the verdicts: "pool: a block no worker reached" fails on Linux on dev as well (sh prints `Killed`, and the pool appends that stderr since dev 9d018f50b8); fixed on dev (fix/pool-unreached-linux, merge e38e4ce2f9). "new, out, emit and quality cases pass over tests/cases" passed its 60 s block timeout under load with a cold zig cache.

golden 1/8, 4/8: UNDECLARED 0. golden 6/8 (run again after the 23:22Z chain restart, in the clone where the killed attempt had run): UNDECLARED 32, one class:

| Path (golden part) | Lines | Verdict | Source and treatment |
| --- | --- | --- | --- |
| tmp/run, tmp/run-build, and under them the work and build dirs of 10 run cases (run_assert-plain, run_enums, run_errors-main-fails, run_generics-types, run_interface-default-method, run_lambda-capture-no-alloc, run_list-sort, run_overflow-fast, run_path-file-name, run_slice-inclusive-max) read | 32 | declared, absence-keyed (rows on tmp/run and tmp/run-build) | the killed 22:47Z attempt left these trees; each case clears its own dir when it starts (golden.byn:2289 `deleteWorkDir`), which lists the leftover. The same class as tmp/output, tmp/style-cache and tmp/scaffold (the golden.byn:1283 cleanup loop); no failed cases |

Rerun of golden 6/8 at 75778d00e4 (the tmp/run rows, chain cJ, 2026-12-05 01:46–02:25Z, a fresh clone): UNDECLARED 0,
`result golden shard 6/8: pass (the traced run)`.

**Final state, T13a done (2026-12-05):** bayan part at 243f607e0f (chain cI) UNDECLARED 0; golden 1/8, 2/8, 3/8, 4/8,
5/8, 7/8 and 8/8 at 74b6244b62 UNDECLARED 0, each with its pass line; golden 6/8 at 75778d00e4 UNDECLARED 0. The commits
after 74b6244b62 touch only driver test blocks, `result-cache.tsv` rows and docs, so those shards stand for the branch.
Every chain's rc is 1 by design (the recorder exits 1 when it ran a traced pass); the verdict is the `undeclared=` count and the
pass line.
