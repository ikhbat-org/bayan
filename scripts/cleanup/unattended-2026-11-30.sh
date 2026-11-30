#!/usr/bin/env bash
# Written 2026-11-30 by the unattended session on specs 020 (result cache) and 028 (units), plus review fixes.
# Worktrees and branches merged into dev go to scripts/cleanup/merged-worktree-backlog.sh, which computes its targets
# at run time; this script runs it (same flags), then:
#   backup/* branches: the pre-split/pre-reword copies of worker branches this session re-committed by area. Each is
#     deleted only when its tree is also the tree of a commit on dev (the re-split landed with the same content);
#     the rest are listed and kept. Needs --execute --delete-backup-branches.
#   repo tmp/: refutation and arena-verify scratch (tmp/verify-arena, tmp/refute-1130b), the rc-*.byn merge copies
#   worktree tmp/: the bundles sent to wp1 (tmp/wp1), the push-gate logs, the result-cache trace fixtures; the ignored
#     out/test/results.json that kept worker.js land from landing the T7 worker
#   /Users/sy/dotfiles/.worktrees/chore-repo-merge-hooks (git worktree remove, its branch merged)
# Kept on purpose: tmp/w020, tmp/w028, tmp/t10 (criteria and dispatch scripts the progress log cites).
# Dry run by default. --execute / -e acts.
set -euo pipefail

execute=0; branches=0; pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1; pass+=("$a") ;;
    --delete-worktree-scratch) pass+=("$a") ;;
    --delete-backup-branches) branches=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: run from a checkout on dev (here: %s).\n' "$(git branch --show-current)"; exit 1
fi
repo=$(cd "$(git rev-parse --git-common-dir)/.." && pwd)
failed=0

# 1. merged worktrees and branches
bash "$(dirname "${BASH_SOURCE[0]}")/merged-worktree-backlog.sh" ${pass[@]+"${pass[@]}"} || failed=1

# 2. backup branches whose tree landed on dev
dev_trees=$(git log dev --since=2026-11-20 --format=%T)
for b in $(git for-each-ref --format='%(refname:short)' \
    'refs/heads/backup/t020-*' 'refs/heads/backup/t028-*' 'refs/heads/backup/rv1130-*' \
    'refs/heads/backup/region-reset-*' 'refs/heads/backup/fuzz-s*' 'refs/heads/backup/unpin-diag-*' \
    'refs/heads/backup/rv1129-*'); do
  t=$(git rev-parse "$b^{tree}")
  if ! printf '%s\n' "$dev_trees" | grep -qx "$t"; then
    printf 'keep:  %s (its tree is on no dev commit since 2026-11-20; compare by hand)\n' "$b"; continue
  fi
  if [ $execute = 1 ] && [ $branches = 1 ]; then git branch -D "$b" >/dev/null; printf 'deleted %s (was %s)\n' "$b" "$(git rev-parse --short "$t")"
  else printf 'would delete %s (tree on dev; needs --execute --delete-backup-branches)\n' "$b"; fi
done

# remove_scratch PATH...: each path under $repo, refused when git tracks it in the checkout that holds it.
remove_scratch() {
  local p rel top
  for p in "$@"; do
    rel=${p#"$repo"/}
    [ -e "$p" ] || { printf 'skip:  %s gone\n' "$rel"; continue; }
    top=$(git -C "$(dirname "$p")" rev-parse --show-toplevel 2>/dev/null) || top=$repo
    if git -C "$top" ls-files --error-unmatch -- "${p#"$top"/}" >/dev/null 2>&1; then
      printf 'refuse: %s is tracked by git. Propose it as a commit instead. Left alone.\n' "$rel"; failed=1; continue
    fi
    if [ $execute = 1 ]; then rm -rf "$p"; printf 'removed %s\n' "$rel"
    else printf 'would remove %s (%s)\n' "$rel" "$(du -sh "$p" | cut -f1)"; fi
  done
}

# 3. repo and worktree tmp/ scratch (globs expand at run time)
shopt -s nullglob
remove_scratch "$repo"/tmp/verify-arena "$repo"/tmp/refute-1130b \
  "$repo"/.worktrees/*/tmp/rc-*.byn "$repo"/.worktrees/*/tmp/wp1 \
  "$repo"/.worktrees/*/tmp/push-gate "$repo"/tmp/refute-trace "$repo"/tmp/rv5-*.log \
  "$repo"/.worktrees/*/tmp/result-cache-t4 "$repo"/.worktrees/worker-t028-t7/out/test/results.json \
  "$repo"/.worktrees/*/tmp/rv5-* "$repo"/.worktrees/fix-trace-refuse-unprefixed/tmp "$repo"/tmp/audit-rv6 \
  "$repo"/.worktrees/worker-t10-tables/out/test/results.json "$repo"/../tmp/neon-asks

# 4. outside this repo: the dotfiles worktree of the merge-hook change (its branch merged there); git removes it
d=/Users/sy/dotfiles/.worktrees/chore-repo-merge-hooks
if [ -d "$d" ]; then
  if [ $execute = 1 ]; then git -C /Users/sy/dotfiles worktree remove "$d" && printf 'removed worktree %s\n' "$d" || failed=1
  else printf 'would remove worktree %s (git -C /Users/sy/dotfiles worktree remove)\n' "$d"; fi
fi

printf 'left in tmp/: %s entries\n' "$(ls "$repo/tmp" | wc -l | tr -d ' ')"
if [ $failed = 1 ]; then exit 1; fi
exit 0
