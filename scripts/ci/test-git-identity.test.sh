#!/usr/bin/env bash
# A fixture-making test script run with GIT_DIR/GIT_WORK_TREE/GIT_INDEX_FILE pointing at an outer repository (as under a
# git hook) leaves that repository untouched: no commit, no config entry, no index change.
#   bash scripts/ci/test-git-identity.test.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT; mkdir "$t/outer"
fail() { echo "FAIL $1"; exit 1; }
git -C "$t/outer" init -q -b outer
git -C "$t/outer" commit -q --allow-empty -m "test: outer"
before="$(cat "$t/outer/.git/config"; git -C "$t/outer" rev-parse HEAD; git -C "$t/outer" count-objects)"
for s in selfhost/guard-checks selfhost/wp1-test cleanup/015-spec-010-merge-and-013; do
  GIT_DIR="$t/outer/.git" GIT_WORK_TREE="$t/outer" GIT_INDEX_FILE="$t/outer/.git/index" \
    bash "$root/scripts/$s.test.sh" > "$t/out" 2>&1 || { cat "$t/out"; fail "$s fails with an outer GIT_DIR set"; }
done
after="$(cat "$t/outer/.git/config"; git -C "$t/outer" rev-parse HEAD; git -C "$t/outer" count-objects)"
[ "$before" = "$after" ] || fail "an outer repository changed"
echo "ok: no new commit in the outer repository"
git -C "$t/outer" config --local user.email > /dev/null 2>&1 && fail "the outer repository got a user.email"
echo "ok: no user.email in the outer config"
[ -z "$(git -C "$t/outer" status --porcelain)" ] || fail "the outer work tree changed"
echo "ok: the outer work tree is clean"
