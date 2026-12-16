#!/usr/bin/env bash
# Tests scripts/ci/open-dev-pr.sh in a scratch repo under tmp/ with a local bare repo as origin, a gh stub on PATH (it logs
# its arguments and answers `pr list` from $t/open) and OPEN_DEV_PR_CHECK as the push checks (fails when the tip has bad.txt).
# Off dev is refused; dev at origin/dev sends nothing; --dry-run pushes nothing; a run pushes a new chore/dev-batch-<date>
# and opens a pull request into dev; with a batch pull request open it pushes there and opens none; a failing check or a
# diverged origin/dev pushes nothing.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/open-dev-pr-test"; rm -rf "$t"; mkdir -p "$t/repo/scripts/ci" "$t/bin"; cd "$t/repo"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null
printf '#!/bin/sh\necho "$*" >> "%s/gh.log"\n[ "$1 $2" = "pr list" ] && cat "%s/open"\nexit 0\n' "$t" "$t" > "$t/bin/gh"; chmod +x "$t/bin/gh"
export PATH="$t/bin:$PATH"
: > "$t/open"
export OPEN_DEV_PR_CHECK="bash $t/check.sh"
printf '#!/bin/sh\necho "$1" >> "%s/check.log"\n! git cat-file -e "$1:bad.txt" 2>/dev/null\n' "$t" > "$t/check.sh"
git init -q --bare "$t/origin.git"
git init -q -b dev .
cp "$root/scripts/ci/open-dev-pr.sh" scripts/ci/
git add -A; git commit -qm "chore: base"
git remote add origin "$t/origin.git"; git push -q origin dev
odp=scripts/ci/open-dev-pr.sh
remote_has() { git ls-remote --exit-code --heads origin "$1" > /dev/null 2>&1; }
day="$(date +%Y-%m-%d)"

out="$(bash $odp)" || fail "dev at origin/dev exited non-zero"
grep -q 'nothing to send' <<< "$out" || fail "no 'nothing to send': $out"

git checkout -q -b feat/x; rc=0; bash $odp > /dev/null 2>&1 || rc=$?; [ $rc = 1 ] || fail "off dev exited $rc"; git checkout -q dev

echo a > a.txt; git add a.txt; git commit -qm "feat: a"
out="$(bash $odp --dry-run)" || fail "--dry-run exited non-zero"
grep -q "would check .* chore/dev-batch-$day (1 commits" <<< "$out" || fail "dry run said: $out"
remote_has "chore/dev-batch-$day" && fail "--dry-run pushed"
[ ! -e "$t/check.log" ] || fail "--dry-run ran the check"

bash $odp > /dev/null || fail "a run exited non-zero"
[ "$(git ls-remote --heads origin "chore/dev-batch-$day" | cut -f1)" = "$(git rev-parse HEAD)" ] || fail "the tip is not on chore/dev-batch-$day"
grep -qx "$(git rev-parse HEAD)" "$t/check.log" || fail "the check did not run on the tip"
grep -q "^pr create --base dev --head chore/dev-batch-$day " "$t/gh.log" || fail "no pull request opened: $(cat "$t/gh.log")"
grep -q 'Create a merge commit' "$t/gh.log" || fail "the body does not say how to merge"

echo "7 chore/dev-batch-$day" > "$t/open"; : > "$t/gh.log"
echo b > b.txt; git add b.txt; git commit -qm "feat: b"
bash $odp > /dev/null || fail "an update exited non-zero"
[ "$(git ls-remote --heads origin "chore/dev-batch-$day" | cut -f1)" = "$(git rev-parse HEAD)" ] || fail "the open batch branch was not updated"
grep -q '^pr create' "$t/gh.log" && fail "a second pull request was opened"
: > "$t/open"

echo c > bad.txt; git add bad.txt; git commit -qm "feat: bad"
rc=0; bash $odp > /dev/null 2>&1 || rc=$?; [ $rc = 1 ] || fail "a failing check exited $rc"
remote_has "chore/dev-batch-$day-2" && fail "a failing check pushed"

git push -q origin HEAD~1:refs/heads/side; git fetch -q origin
git checkout -q -b other origin/side; echo d > d.txt; git add d.txt; git commit -qm "feat: d"; git push -q origin HEAD:dev; git checkout -q dev
rc=0; bash $odp > /dev/null 2> "$t/err" || rc=$?; [ $rc = 1 ] || fail "a diverged origin/dev exited $rc"
grep -q 'ff-only' "$t/err" || fail "the refusal does not say to fast-forward"
rm -rf "$t"
echo "open-dev-pr.test: ok"
