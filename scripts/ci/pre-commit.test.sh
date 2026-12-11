#!/usr/bin/env bash
# Tests scripts/ci/pre-commit.sh through real commits in a scratch repo under tmp/, its hooks directory holding a pre-commit
# hook that calls it, as the global hook does. golden-commit-check.sh is the real one; freeze-check.sh is a stub whose --write
# appends one row per run to tests/cases/FREEZE.tsv.
# A source-only commit runs no freeze write; a commit of expected files gets FREEZE.tsv staged into it; a commit mixing expected
# and other files is refused, naming the other file, and nothing is committed.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/pre-commit-test"; rm -rf "$t"; mkdir -p "$t/repo/scripts/ci" "$t/hooks"; cd "$t/repo"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0="$t/hooks"
printf '#!/bin/sh\nexec bash scripts/ci/pre-commit.sh\n' > "$t/hooks/pre-commit"; chmod +x "$t/hooks/pre-commit"
git init -q -b feat/x .
printf 'tmp/\n' > .gitignore
cp "$root/scripts/ci/pre-commit.sh" "$root/scripts/ci/golden-commit-check.sh" scripts/ci/
printf '#!/usr/bin/env bash\n[ "$1" = --write ] || exit 2\necho "row $(ls tests/cases/lex | tr "\\n" " ")" >> tests/cases/FREEZE.tsv\n' > scripts/ci/freeze-check.sh
mkdir -p tests/cases/lex src
echo base > tests/cases/FREEZE.tsv; echo 0 > src/a.byn
git add -A; git commit -q --no-verify -m "chore: base"

echo 1 > src/a.byn; git add -A
git commit -qm "feat: source" > /dev/null 2> "$t/err" || fail "a source commit was refused: $(cat "$t/err")"
[ "$(cat tests/cases/FREEZE.tsv)" = base ] || fail "a source commit wrote FREEZE.tsv"

echo t > tests/cases/lex/a.tokens; git add -A
git commit -qm "test: expected of T1" > /dev/null 2> "$t/err" || fail "a golden commit was refused: $(cat "$t/err")"
git show --name-only --format= HEAD | grep -x tests/cases/FREEZE.tsv >/dev/null || fail "FREEZE.tsv is not in the golden commit"
git show HEAD:tests/cases/FREEZE.tsv | grep '^row a.tokens' >/dev/null || fail "the committed FREEZE.tsv lacks the new row"
git diff --quiet HEAD -- tests/cases/FREEZE.tsv || fail "FREEZE.tsv differs from the commit after it"

before="$(git rev-parse HEAD)"
echo 2 > src/a.byn; echo u > tests/cases/lex/b.tokens; git add -A
rc=0; git commit -qm "feat: both" > /dev/null 2> "$t/err" || rc=$?
[ $rc != 0 ] || fail "a source+golden commit was made"
grep -q 'other: src/a.byn' "$t/err" || fail "the refusal does not name the other file: $(cat "$t/err")"
[ "$(git rev-parse HEAD)" = "$before" ] || fail "a refused commit moved HEAD"

git reset -q; git add tests/cases/lex/b.tokens; echo v > tests/cases/lex/c.tokens; echo local >> tests/cases/FREEZE.tsv
git commit -qm "test: expected of T2" > /dev/null 2> "$t/err" || fail "a golden commit beside untracked cases was refused: $(cat "$t/err")"
grep -q 'not staged: tests/cases/FREEZE.tsv' "$t/err" || fail "the skipped rewrite does not say why: $(cat "$t/err")"
git show --name-only --format= HEAD | grep -x tests/cases/FREEZE.tsv >/dev/null && fail "FREEZE.tsv was staged with unstaged edits beside the commit"
[ "$(tail -n 1 tests/cases/FREEZE.tsv)" = local ] || fail "the skipped rewrite still wrote FREEZE.tsv"
rm -rf "$t"
echo "pre-commit.test: ok"
