#!/usr/bin/env bash
# Tests scripts/ci/bootstrap-fresh.sh in a scratch repo under tmp/: no compiler change passes; a src/ or runtime/ change with
# no later bootstrap/bayan.c commit fails and names the commit; one commit changing both passes; a regeneration before a later
# src/ change fails; a src/tests or runtime/tests change alone passes; a runtime change with its bootstrap/ copy
# passes; a .test.byn change passes; a stale side line older than the last regeneration fails; a --no-ff merge of a stale branch fails;
# a later `Bootstrap-unchanged: <sha>` trailer commit passes, one before a later src/ change or with no sha fails;
# a main-line trailer does not cover a stale side line merged by hand, nor a side-line trailer a later main-line change; a trailer naming no commit fails, and does not hide an earlier valid one; bad args exit 2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/bootstrap-fresh-test"; rm -rf "$t"; mkdir -p "$t"; cd "$t"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null
bf="$root/scripts/ci/bootstrap-fresh.sh"
edit() { for f in "$@"; do mkdir -p "$(dirname "$f")"; echo "$RANDOM$RANDOM" >> "$f"; done; git add -A; git commit -q -m "edit $*"; }
check() { # name base exit [text]
  rc=0; out="$(bash "$bf" "$2" HEAD 2>&1)" || rc=$?
  [ "$rc" = "$3" ] || fail "$1: exit $rc, wanted $3: $out"
  [ -z "${4:-}" ] || grep -q -F -e "$4" <<<"$out" || fail "$1: no '$4' in: $out"
}
git init -q -b dev .
edit src/driver/a.byn runtime/bayan-rt.c bootstrap/bayan.c docs/x.md
b0=$(git rev-parse HEAD)
edit docs/x.md
check "docs only" "$b0" 0
edit src/driver/a.byn
stale=$(git rev-parse HEAD)
check "src without regen" "$b0" 1 "${stale:0:10} changes src/"
edit bootstrap/bayan.c
check "src then regen" "$b0" 0
b1=$(git rev-parse HEAD)
edit src/driver/a.byn bootstrap/bayan.c
check "one commit with both" "$b1" 0
b2=$(git rev-parse HEAD)
edit bootstrap/bayan.c
edit runtime/bayan-rt.c
check "regen then runtime change" "$b2" 1 "changes src/ or runtime/"
b3=$(git rev-parse HEAD)
edit src/tests/x.cs runtime/tests/t.c
check "tests only" "$b3" 0
edit runtime/bayan-rt.c bootstrap/bayan-rt.c
check "runtime change with its bootstrap copy, bayan.c unchanged" "$b3" 0
b3=$(git rev-parse HEAD)
edit src/driver/x.test.byn
check "a .test.byn file only" "$b3" 0
b4=$(git rev-parse HEAD)
git switch -q -c fix/x
edit src/driver/a.byn
git switch -q dev
git merge -q --no-ff fix/x -m "Merge fix/x"
check "hand merge of a stale branch" "$b4" 1 "regenerates bootstrap/"
edit bootstrap/bayan.c
b5=$(git rev-parse HEAD)
# a stale side line dated before the main line's regeneration, merged by hand
git switch -q -c fix/y "$b5"
GIT_COMMITTER_DATE="2001-01-01T00:00:00" edit src/driver/a.byn
git switch -q dev
edit src/driver/b.byn bootstrap/bayan.c
git merge -q --no-ff fix/y -m "Merge fix/y"
check "an older stale side line" "$b5" 1 "changes src/"
edit bootstrap/bayan.c
b6=$(git rev-parse HEAD)
edit src/driver/bounds.byn
git commit -q --allow-empty -m "chore(bootstrap): regenerated, no change" -m "Bootstrap-unchanged: $(git rev-parse --short=9 HEAD)"
check "src then an unchanged trailer" "$b6" 0
edit src/driver/a.byn
check "an unchanged trailer before a later src change" "$b6" 1 "changes src/"
git commit -q --allow-empty -m "chore(bootstrap): regenerated, no change" -m "Bootstrap-unchanged:"
check "a trailer with no sha" "$b6" 1 "changes src/"
trail() { git commit -q --allow-empty -m "chore(bootstrap): regenerated, no change" -m "Bootstrap-unchanged: $1"; }
edit bootstrap/bayan.c
b7=$(git rev-parse HEAD)
# the side line forks after the covered change and before its trailer, and the main line changes no src/ after the fork,
# so the merge commit equals the side line under src/ and is not itself a src change
edit src/driver/a.byn
git switch -q -c fix/s
edit src/driver/s.byn
git switch -q dev
trail "$(git rev-parse --short=9 HEAD)"
git merge -q --no-ff fix/s -m "Merge fix/s"
check "a trailer on the main line, a stale side line forked before it merged by hand" "$b7" 1 "changes src/"
edit bootstrap/bayan.c
b8=$(git rev-parse HEAD)
# the side line changes only src/tests, so the merge equals the main line under the checked paths and is no src change of its own
git switch -q -c fix/t
edit src/tests/t.byn
trail "$(git rev-parse --short=9 HEAD)"
git switch -q dev
edit src/driver/a.byn
git merge -q --no-ff fix/t -m "Merge fix/t"
check "a trailer on a side line, a later main-line src change" "$b8" 1 "changes src/"
edit bootstrap/bayan.c
b9=$(git rev-parse HEAD)
edit src/driver/a.byn
trail 0000000
check "a trailer naming no commit" "$b9" 1 "changes src/"
trail "$(git rev-parse --short=9 HEAD~1)"
check "a later trailer naming the src change" "$b9" 0
# the base is a published side line (a release branch) merged twice: its regeneration came in with the first merge, its
# later runtime change and trailer with the second; the first merge is the range's bootstrap/ commit and must not hide the base
git switch -q -c rel/z
edit bootstrap/bayan.c
git switch -q dev
git merge -q --no-ff rel/z -m "Merge rel/z"
git switch -q rel/z
edit runtime/bayan-rt.c
trail "$(git rev-parse --short=9 HEAD)"
b10=$(git rev-parse HEAD)
git switch -q dev
git merge -q --no-ff rel/z -m "Merge rel/z again"
check "a twice-merged published side line, its trailer at the base" "$b10" 0
# a valid trailer is not hidden by a later invalid one
b12=$(git rev-parse HEAD)
edit src/driver/a.byn; trail "$(git rev-parse --short=9 HEAD)"; edit docs/x.md; trail 0000000
check "a valid trailer before a later invalid one" "$b12" 0
rc=0; bash "$bf" HEAD > /dev/null 2>&1 || rc=$?; [ "$rc" = 2 ] || fail "one arg: exit $rc, wanted 2"
rc=0; bash "$bf" nosuch HEAD > /dev/null 2>&1 || rc=$?; [ "$rc" = 2 ] || fail "unknown commit: exit $rc, wanted 2"
echo "bootstrap-fresh.test: ok"
