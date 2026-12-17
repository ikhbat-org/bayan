#!/usr/bin/env bash
# Tests scripts/ci/pre-push.sh in a scratch repo under tmp/, with a stub in place of the real 90 s script-tests run
# (PRE_PUSH_TEST_CMD, which pre-push.sh runs in the checkout; this test never runs script-tests.sh).
# A pass exits 0 and records the tree; the same tree again skips; a failure exits non-zero; the temp checkout is gone after
# either; it runs from a copy elsewhere under tmp/; a bad sha or no argument exits 2; a tree in tmp/pre-push/suite-passed skips the tests.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/pre-push-test"; rm -rf "$t"; mkdir -p "$t/scripts/ci"; cd "$t"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1  # git never reaches the checkout's .git or the machine's config (020 wp1 undeclared)
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null  # not the machine's commit hooks
git init -q -b scratch .
printf 'tmp/\n' > .gitignore
cp "$root/scripts/ci/pre-push.sh" scripts/ci/
echo one > file; git add -A; git commit -qm "test: one"; one="$(git rev-parse HEAD)"
echo two > file; git commit -qam "test: two"; two="$(git rev-parse HEAD)"
git commit -q --allow-empty -m "test: same tree"; same="$(git rev-parse HEAD)"
pp=scripts/ci/pre-push.sh
# the stub fails when the checked-out file says "two"; it also shows it ran on the commit, not on the working tree
echo dirty > file
export PRE_PUSH_TEST_CMD='echo ran "$(cat file)" >> "'"$t"'/ran"; ! grep -qx two file || { echo "FAIL stub"; exit 1; }'
leftover() { [ -z "$(ls -d tmp/pre-push/wt-* 2>/dev/null)" ] && ! git worktree list --porcelain | grep -qF "worktree $t/tmp/pre-push/wt-"; }

rc=0; bash $pp "$one" >/dev/null 2>&1 || rc=$?; [ $rc = 0 ] || fail "a passing commit exited $rc"
grep -qx "$(git rev-parse "$one^{tree}")" tmp/pre-push/passed || fail "the passed tree was not recorded"
grep -qx 'ran one' ran || fail "the test did not run on the commit's files"
leftover || fail "the checkout is left after a pass"
[ "$(cat file)" = dirty ] || fail "the working tree was touched"

rc=0; out="$(bash $pp "$one" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "a passed tree exited $rc"
[ "$(($(wc -l < ran)))" = 1 ] || fail "a passed tree ran the tests again"
[ "$(($(wc -l <<<"$out")))" = 1 ] || fail "the skip is not one line: $out"

rc=0; out="$(bash $pp "$two" 2>&1)" || rc=$?; [ $rc != 0 ] || fail "a failing stub exited 0"
grep -q -- '--no-verify' <<<"$out" || fail "the failure does not name --no-verify: $out"
leftover || fail "the checkout is left after a failure"
rc=0; bash $pp "$same" >/dev/null 2>&1 || rc=$?; [ $rc != 0 ] || fail "a failed tree was recorded as passed"
# a tree in tmp/pre-push/suite-passed (scripts/hosts/fan-suite.sh: the full suite passed on the test hosts) skips the tests:
# the stub that fails on "two" does not run
n0="$(($(wc -l < ran)))"
git rev-parse "$two^{tree}" > tmp/pre-push/suite-passed
rc=0; out="$(bash $pp "$two" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "a suite-passed tree exited $rc: $out"
grep -q 'passed the full suite (scripts/hosts/fan-suite.sh), script tests skipped' <<<"$out" || fail "the suite-passed skip is not named: $out"
[ "$(($(wc -l < ran)))" = "$n0" ] || fail "a suite-passed tree ran the tests"
rm -f tmp/pre-push/suite-passed; grep -vx "$(git rev-parse "$two^{tree}")" tmp/pre-push/passed > tmp/pre-push/p2 || true; mv tmp/pre-push/p2 tmp/pre-push/passed

# a copy elsewhere under tmp/ finds the repo from the cwd, not from its own path
mkdir -p tmp/copy/a/b; cp $pp tmp/copy/a/b/p.sh; rm tmp/pre-push/passed
rc=0; bash tmp/copy/a/b/p.sh "$one" >/dev/null 2>&1 || rc=$?; [ $rc = 0 ] || fail "a copy under tmp/ exited $rc"
grep -qx "$(git rev-parse "$one^{tree}")" tmp/pre-push/passed || fail "a copy under tmp/ did not record in the repo's tmp/pre-push"
[ ! -e tmp/copy/a/tmp ] || fail "a copy under tmp/ wrote state beside itself"

# a push from a linked worktree exports its GIT_DIR into the hook; the tests must run on the checkout's repo, not on it
rm tmp/pre-push/passed; head0="$(git rev-parse HEAD)"; n0="$(git rev-list --count HEAD)"
rc=0; GIT_DIR="$t/.git" PRE_PUSH_TEST_CMD='git rev-parse --absolute-git-dir > "'"$t"'/gitdir"; git commit -q --allow-empty -m "test: leak"' bash $pp "$one" >/dev/null 2>&1 || rc=$?
[ $rc = 0 ] || fail "a push with GIT_DIR set exited $rc"
grep -q '/worktrees/wt-' gitdir || fail "the tests ran on the pushing repo's git dir: $(cat gitdir)"
[ "$(git rev-parse HEAD)" = "$head0" ] && [ "$(git rev-list --count HEAD)" = "$n0" ] || fail "the tests committed to the pushing repo"

rc=0; bash $pp deadbeef >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "a bad sha exited $rc, not 2"
rc=0; bash $pp >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "no argument exited $rc, not 2"
# a release merge into main reaches main's published commits; a mixed golden commit among them is not judged again (0.4.0:
# be206ed35, 17dd378f5), a new one still is
git checkout -q -- file; rm -f tmp/pre-push/passed
cp "$root/scripts/ci/golden-commit-check.sh" scripts/ci/; mkdir -p tests/cases/diag; echo a > tests/cases/diag/a.diag
git add scripts/ci tests; git commit -qm "test: golden script"
git checkout -q -b mainline; echo b > tests/cases/diag/a.diag; echo b > file; git commit -qam "test: published mixed"
git update-ref refs/remotes/origin/main HEAD
git checkout -q scratch; echo 1 > d1; git add d1; git commit -qm "test: dev 1"; echo 2 > d2; git add d2; git commit -qm "test: dev 2"
git update-ref refs/remotes/origin/dev HEAD
git checkout -q mainline; git merge -q --no-ff scratch -m "test: release merge"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "a release merge over a published mixed commit exited $rc: $out"
echo c > tests/cases/diag/a.diag; echo c > file; git commit -qam "test: unpublished mixed"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc != 0 ] || fail "an unpublished mixed commit exited 0"
grep -q 'FAILED golden-commit-check' <<<"$out" || fail "the refusal does not name golden-commit-check: $out"
# a commit whose FREEZE.tsv does not match its tree is refused (0.4.0: 051d36320)
git reset -q --hard HEAD~1; rm -f tmp/pre-push/passed
cp "$root/scripts/ci/freeze-check.sh" scripts/ci/; printf 'cases\tdiag\t0\n' > tests/cases/FREEZE.tsv
git add scripts/ci tests; git commit -qm "test: freeze manifest"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc != 0 ] || fail "a commit with a stale FREEZE.tsv exited 0"
grep -q 'FAILED freeze-check' <<<"$out" || fail "the refusal does not name freeze-check: $out"
# a compiler change with no later bootstrap/ regeneration is refused (ci 46192400472 on dev 205e5262f), and passes once regenerated
git reset -q --hard HEAD~1; rm -f tmp/pre-push/passed
cp "$root/scripts/ci/bootstrap-fresh.sh" scripts/ci/; git add scripts/ci; git commit -qm "test: fresh script"
mkdir -p src/driver bootstrap; echo x > src/driver/a.byn; git add src; git commit -qm "test: compiler change"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc != 0 ] || fail "a stale bootstrap exited 0"
grep -q 'FAILED bootstrap-fresh' <<<"$out" || fail "the refusal does not name bootstrap-fresh: $out"
echo c > bootstrap/bayan.c; git add bootstrap; git commit -qm "test: regenerate"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "a regenerated bootstrap exited $rc: $out"
# ci's static checks run from the commit, not the working tree (PR #1: a stale 010-api.md line); a failing one is refused and
# its tree not recorded, and the tests do not run after it
rm -f tmp/pre-push/passed ran
printf 'grep -qx ok api.md || { echo "api-index-check: stale"; exit 1; }\n' > scripts/ci/api-index-check.sh
echo bad > api.md; git add scripts/ci api.md; git commit -qm "test: stale api index"
echo ok > api.md
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc != 0 ] || fail "a commit failing api-index-check exited 0"
grep -q 'FAILED api-index-check' <<<"$out" || fail "the refusal does not name api-index-check: $out"
grep -q 'api-index-check: stale' <<<"$out" || fail "the refusal does not show the check's output: $out"
[ ! -e ran ] || fail "the tests ran after a failed static check"
[ ! -e tmp/pre-push/passed ] || fail "a tree failing a static check was recorded"
leftover || fail "the checkout is left after a failed static check"
git commit -qam "test: fresh api index"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "a commit passing api-index-check exited $rc: $out"
# the golden script is asked whether it takes refs (--supports-refs), not grepped: a reworded usage comment keeps the exclusion
git checkout -q -b probe; rm -f tmp/pre-push/passed
sed 's/<head> \[<ref>\.\.\.\]/<head> [<published ref>...]/' "$root/scripts/ci/golden-commit-check.sh" > scripts/ci/golden-commit-check.sh
git commit -qam "test: reworded golden usage"
git checkout -q -b pubmix; echo r > tests/cases/diag/a.diag; echo r > file; git commit -qam "test: published mixed 2"
git update-ref refs/remotes/origin/main HEAD
git checkout -q probe; for i in 3 4 5; do git commit -q --allow-empty -m "test: dev $i"; done; git update-ref refs/remotes/origin/dev HEAD
git merge -q --no-ff pubmix -m "test: merge published"  # nearer to origin/dev: the mixed commit is in the range, left out by the ref
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "a reworded golden usage dropped the published-ref exclusion: $out"
# bootstrap-fresh runs as of the base: a pushed commit that loosens the script is still judged by the published one
rm -f tmp/pre-push/passed; git update-ref refs/remotes/origin/dev HEAD
printf 'exit 0\n' > scripts/ci/bootstrap-fresh.sh; echo y > src/driver/a.byn; git commit -qam "test: loosen fresh, compiler change"
rc=0; out="$(bash $pp "$(git rev-parse HEAD)" 2>&1)" || rc=$?; [ $rc != 0 ] || fail "a loosened bootstrap-fresh.sh judged its own commit"
grep -q 'FAILED bootstrap-fresh' <<<"$out" || fail "the loosened-script refusal does not name bootstrap-fresh: $out"
# a tree that already passed skips the tree-only checks (freeze check, tests) and still runs the range checks (golden-commit-check,
# bootstrap-fresh), each a counting stub; the tests see the main checkout's zig cache, or the caller's
cd "$root/tmp"; t2="$root/tmp/pre-push-test2"; rm -rf "$t2"; mkdir -p "$t2/scripts/ci" "$t2/tests/cases"; cd "$t2"
git init -q -b scratch .; printf 'tmp/\n' > .gitignore; cp "$root/scripts/ci/pre-push.sh" scripts/ci/
printf 'cases\n' > tests/cases/FREEZE.tsv
printf '[ "$1" = --supports-refs ] && exit 0\necho g >> "%s/log"\n' "$t2" > scripts/ci/golden-commit-check.sh
printf 'echo f >> "%s/log"\n' "$t2" > scripts/ci/freeze-check.sh
printf 'echo b >> "%s/log"\n' "$t2" > scripts/ci/bootstrap-fresh.sh
echo one > file; git add -A; git commit -qm "test: base"; git update-ref refs/remotes/origin/dev HEAD
echo two > file; git commit -qam "test: head"; head2="$(git rev-parse HEAD)"
count() { grep -c "^$1\$" "$t2/log" || true; }
export PRE_PUSH_TEST_CMD='echo t >> "'"$t2"'/log"; echo "$ZIG_GLOBAL_CACHE_DIR" > "'"$t2"'/zig"'
unset ZIG_GLOBAL_CACHE_DIR
rc=0; bash scripts/ci/pre-push.sh "$head2" >/dev/null 2>&1 || rc=$?; [ $rc = 0 ] || fail "the first run exited $rc"
[ "$(cat zig)" = "$t2/tmp/zig-global" ] || fail "the tests got ZIG_GLOBAL_CACHE_DIR '$(cat zig)', not the main checkout's tmp/zig-global"
rc=0; bash scripts/ci/pre-push.sh "$head2" >/dev/null 2>&1 || rc=$?; [ $rc = 0 ] || fail "the second run exited $rc"
[ "$(count g)" = 2 ] && [ "$(count b)" = 2 ] || fail "a passed tree skipped a range check: g=$(count g) b=$(count b)"
[ "$(count f)" = 1 ] && [ "$(count t)" = 1 ] || fail "a passed tree ran a tree-only check again: f=$(count f) t=$(count t)"
rm -f zig; rc=0; ZIG_GLOBAL_CACHE_DIR="$t2/mine" bash scripts/ci/pre-push.sh "$(git rev-parse HEAD~1)" >/dev/null 2>&1 || rc=$?
[ $rc = 0 ] && [ "$(cat zig)" = "$t2/mine" ] || fail "the caller's ZIG_GLOBAL_CACHE_DIR was not kept"
# a range check still refuses a passed tree
printf 'exit 1\n' > scripts/ci/bootstrap-fresh.sh; git commit -qam "test: failing fresh script"; git update-ref refs/remotes/origin/dev HEAD; git commit -q --allow-empty -m "test: same tree again"
echo "$(git rev-parse HEAD^{tree})" >> tmp/pre-push/passed
rc=0; bash scripts/ci/pre-push.sh "$(git rev-parse HEAD)" >/dev/null 2>&1 || rc=$?; [ $rc != 0 ] || fail "a passed tree skipped bootstrap-fresh"
# a tree whose freeze-check pre-merge recorded (`freeze-check <tree> ok` in <git-common-dir>/bayan-checks-passed) skips only the
# freeze-check: the range checks and the tests still run; another tree's line does not skip it
printf 'echo b >> "%s/log"\n' "$t2" > scripts/ci/bootstrap-fresh.sh; git commit -qam "test: ok fresh"; git update-ref refs/remotes/origin/dev HEAD
echo three > file; git commit -qam "test: premerged"; git commit -q --allow-empty -m "test: premerged same tree"; pm="$(git rev-parse HEAD)"
rm -f tmp/pre-push/passed; : > log
echo "freeze-check $(git rev-parse "$pm~2^{tree}") ok" > .git/bayan-checks-passed
rc=0; bash scripts/ci/pre-push.sh "$pm" >/dev/null 2>&1 || rc=$?; [ $rc = 0 ] || fail "premerged-other-tree run exited $rc"
[ "$(count f)" = 1 ] || fail "another tree's record skipped freeze-check: f=$(count f)"
rm -f tmp/pre-push/passed; : > log
echo "freeze-check $(git rev-parse "$pm^{tree}") ok" > .git/bayan-checks-passed
rc=0; out="$(bash scripts/ci/pre-push.sh "$pm" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "premerged run exited $rc: $out"
[ "$(count f)" = 0 ] || fail "a pre-merge-recorded tree ran freeze-check"
[ "$(count g)" = 1 ] && [ "$(count b)" = 1 ] && [ "$(count t)" = 1 ] || fail "a premerged tree skipped more than freeze-check: g=$(count g) b=$(count b) t=$(count t)"
grep -q 'freeze-check already passed' <<<"$out" || fail "the skip is not announced: $out"
# a record of another check name does not skip it
rm -f tmp/pre-push/passed; : > log; echo "other-check $(git rev-parse "$pm^{tree}") ok" > .git/bayan-checks-passed
rc=0; bash scripts/ci/pre-push.sh "$pm" >/dev/null 2>&1 || rc=$?; [ "$(count f)" = 1 ] || fail "a record of another check skipped freeze-check"
# host offload: PRE_PUSH_HOST / bayan.prepushHost runs scripts/hosts/run.sh prepush; PRE_PUSH_HOST=local forces local
cd "$root/tmp"; t3="$root/tmp/pre-push-test3"; rm -rf "$t3"; mkdir -p "$t3/scripts/ci" "$t3/scripts/hosts"; cd "$t3"
git init -q -b scratch .; printf 'tmp/\n' > .gitignore; cp "$root/scripts/ci/pre-push.sh" scripts/ci/
printf '#!/usr/bin/env bash\necho "$*" >> "%s/host.log"\nexit "${STUB_RUN_RC:-0}"\n' "$t3" > scripts/hosts/run.sh
chmod +x scripts/hosts/run.sh
echo one > file; git add -A; git commit -qm "test: host1"; h1="$(git rev-parse HEAD)"
echo two > file; git commit -qam "test: host2"; h2="$(git rev-parse HEAD)"
export PRE_PUSH_TEST_CMD='echo local >> "'"$t3"'/local.log"'
# 1. host success via bayan.prepushHost records the tree and skips local tests
git config bayan.prepushHost wp1
rc=0; out="$(bash scripts/ci/pre-push.sh "$h1" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "host success exited $rc: $out"
grep -qx "$(git rev-parse "$h1^{tree}")" tmp/pre-push/passed || fail "host success did not record passed tree"
grep -qx -- "--host wp1 --ref $h1 prepush" host.log || fail "host run.sh args wrong: $(cat host.log)"
[ ! -e local.log ] || fail "host offload ran local tests"
# 2. host failure refuses, prints log path, and does not record the tree
rc=0; out="$(STUB_RUN_RC=1 bash scripts/ci/pre-push.sh "$h2" 2>&1)" || rc=$?; [ $rc = 1 ] || fail "host failure exited $rc: $out"
grep -q "tmp/hosts/wp1-prepush-${h2:0:10}.log" <<<"$out" || fail "host failure did not print log path: $out"
! grep -qx "$(git rev-parse "$h2^{tree}")" tmp/pre-push/passed || fail "host failure recorded passed tree"
# 3. PRE_PUSH_HOST=local overrides bayan.prepushHost and runs locally
rc=0; out="$(PRE_PUSH_HOST=local bash scripts/ci/pre-push.sh "$h2" 2>&1)" || rc=$?; [ $rc = 0 ] || fail "PRE_PUSH_HOST=local exited $rc: $out"
grep -qx local local.log || fail "PRE_PUSH_HOST=local did not run local tests"
grep -qx "$(git rev-parse "$h2^{tree}")" tmp/pre-push/passed || fail "PRE_PUSH_HOST=local did not record passed tree"
unset PRE_PUSH_TEST_CMD
echo "pre-push.test: all passed"
