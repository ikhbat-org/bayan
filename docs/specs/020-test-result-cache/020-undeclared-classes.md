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
| work/ (done, status, archive, *.md) | scripts | 27 | declare `work` | wp1 trace; reading test not pinned |
| .github/workflows | scripts | 13 | declare `.github/workflows` | scripts/ci/install-dotnet.test.sh:69, scripts/selfhost/mutate-batch.test.sh:160, scripts/ci/inventory-check.sh:54 |
| examples/hello, examples/tally-lite | parity, bayan | 19 | declare both | tests/parity/cli-cli/build-writes-an-executable/steps:1, tally-lite-tests-pass/steps:1 |
| bench/*.sh | scripts | 7 | declare `bench` | scripts/ci/bash32-parse.test.sh:124 (git ls-files '*.sh') |
| bootstrap/bayan.c, bayan-rt.c, bayan-rt.h, README.md | scripts | 4 | declare `bootstrap` | scripts/ci/bootstrap-check.test.sh:45, prose-check.sh:26 |
| CHANGELOG.md, README.md, VERSION, global.json, .zig-version, tests/windows-known-failures.txt, .gitattributes, .gitignore | scripts | 8 | declare each | check.sh (h), prose-check.sh:20,26, install-dotnet.test.sh, install-zig.test.sh, known-failures.test.sh, git |
| tmp/<name>-test*/.git/objects/* missing, created-then-read (git object writes in a repo the test made) | scripts, parity | part of the tmp/ rows | verifier gap, fixed | git writes `tmp_obj_*` (O_EXCL) then `link()`s it; the link branch of tracedCall marked every link foreign, so `createdDirs` refused the whole made repository. Fixed: a hard link of a file the run made stays the run's |
| tmp/parity/<class>/<case>/... under a made class dir | parity | ~6600 after the fix | verifier gap, Needs decision | one symlink (git's `symlink("testing", .git/tXXX)` probe, or the cli-cli audit cases' `d/alias.byn`, `..` links) flips `createdDirs` of every made ancestor up to tmp/parity; every later rename source is then not own and its target foreign. R3 created-first, (b) `laterLookups` and `scratch` all miss it: the paths were made by the run but sit under a poisoned dir |
| tmp/cli/* | golden | most of 176 | verifier gap (same cascade, not traced) | cli cases that make links |
| tmp/zig-global read | scripts | 8092 | Needs decision | scripts/ci/env.sh:12 sets it to the checkout's tmp/zig-global, which predates the run |
| tmp/cache/v1/runtime/*, tmp/golden-programs/* | bayan | most of 2959 | Needs decision | src/driver/build.byn:757 (goldenEnv, BAYAN_CACHE tmp/cache), src/driver/goldenprograms.byn:5-6: cross-run caches that predate the run (mkdir EEXIST) |
| .git reads and misses | scripts, parity | many | Needs decision | git in the tests reads the checkout's own repository |
| tmp/bootstrap-check-test* missing | scripts | 1337 | not classified | not traced on this branch |
| package.byn, build.zig, csharp, a, a.byn, evals/.git, evals/HEAD, work/.gitattributes, tests/.gitattributes missing | all | ~15 | real undeclared, no row | upward project and git discovery lookups of paths that do not exist; a row would key nothing |
| bootstrap/*.gch missing | scripts | 3 | real undeclared, no row | cc's precompiled-header probe beside each header |
| -lm, -lc, -lgcc, -lgcc_s, libgcc_s.so.1 missing | runtime, scripts | 6 | real undeclared, no row | the linker probes each name relative to the cwd after /usr/lib/gcc/x86_64-linux-gnu/12/ |
| tmp, tests, lib, docs, editors, evals read (the directory itself) | all | ~8 | real undeclared, no row | `mkdir("tmp") = -1 EEXIST` then a stat; stats of existing directories |
| out/test, Log, C:\w\X/tmp, C:\s/main | bayan | 4 | real undeclared, no row | test blocks probing relative and Windows-shaped paths that do not exist |
| .cache/bayan created-then-read | scripts | 1 | not classified | |

Verdict counts: declare 11 classes (18 rows); verifier gap 3 (1 fixed); Needs decision 4 (plus the cascade); real undeclared 5, no row; not classified 2.

## Fix

tools/selfhost/result-cache.byn, tracedCall's link branch: `link`/`linkat` of a source that is not foreign and that createdByTree excuses does not mark the target foreign. A hard link holds bytes the run wrote and is never a directory, so no `..` passes through it. A symlink, or a hard link of a file the run did not make, still marks it. Kept trace tests/cases/result-cache/hard-link.trace; test "a hard link to a file the tree made keeps the made directory the tree's; one to an older file does not (020 wp1 undeclared, R3)". Without the `own` check, MERGE_HEAD comes back UNDECLARED and the test fails.

## Needs decision

- tmp/zig-global. (a) The recorder gives each run a fresh ZIG_GLOBAL_CACHE_DIR in its scratch (tools/selfhost/result-record.byn, outside this branch): sound, but each run rebuilds libc and compiler_rt. (b) Excuse it: unsound, because a zig cache hit hides the toolchain reads. (c) Declare it as an input: the key changes on every run.
- .git. (a) Declare `.git`: the key changes on every commit. (b) Excuse the checkout's .git: unsound for tests whose result depends on history (refs, `dev`). (c) Run git-reading tests on a clone in scratch: a test change.
- tmp/cache and tmp/golden-programs. (a) The bayan part uses a BAYAN_CACHE and golden-programs dir under the recorder scratch (R6): sound, but slower. (b) Excuse them: unsound, because a stale program hides compiler reads.
- Symlink cascade under a made directory. (a) On unlink of a foreign symlink, clear `createdDirs` flags no other foreign path holds (needs a count per directory): sound for git's probe, since nothing resolves through the link after it is gone. Lookups made while it existed were already judged. It does not cover the cli-cli audit cases, whose `..` links stay. (b) Excuse the paths a rename makes from a bare O_CREAT temp under a poisoned dir: unsound once a `..` link can fold the temp's path onto an old file. (c) Leave it: thousands of rows per night.
