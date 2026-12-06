#!/usr/bin/env bash
# Dry run of 015 on a fixture repo: a branch at dev's tip and an unmerged branch are kept, a merged branch whose
# worktree path holds a space is listed for removal, and nothing is removed.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "$0")/../.." && pwd)"
r="$root/tmp/cleanup-015-test"
rm -rf "$r" && mkdir -p "$r" && cd "$r"
export GIT_ALLOW_PROTECTED=1  # fixture repo: its dev branch is the subject under test
git init -q -b dev
git commit -q --allow-empty -m base
git branch merged && git switch -q merged && git commit -q --allow-empty -m m && git switch -q dev && git merge -q --no-ff merged -m mm
git branch fresh
git branch open && git switch -q open && git commit -q --allow-empty -m o && git switch -q dev
mkdir -p .worktrees tmp/wt
git worktree add -q ".worktrees/with space" merged
git worktree add -q .worktrees/fresh fresh
git worktree add -q tmp/wt/open open
out="$(bash "$root/scripts/cleanup/015-spec-010-merge-and-013.sh")"
left="$(git worktree list | wc -l | tr -d ' ')"
cd "$root"; rm -rf "$r"
fail() { echo "FAIL: $1"; echo "$out"; exit 1; }
grep -qx 'would: git worktree remove .worktrees/with space' <<<"$out" || fail "merged worktree with a space not listed"
grep -qx 'would: git branch -d merged' <<<"$out" || fail "merged branch not listed"
grep -q '^keep:  .worktrees/fresh (fresh is at dev, no commits of its own)$' <<<"$out" || fail "branch at dev's tip not kept"
grep -q '^keep:  tmp/wt/open (open not in dev)$' <<<"$out" || fail "unmerged branch not kept"
grep -q 'branch -d fresh' <<<"$out" && fail "branch at dev's tip listed for deletion"
[ "$left" = 4 ] || fail "dry run changed the worktrees ($left left)"
echo PASS
