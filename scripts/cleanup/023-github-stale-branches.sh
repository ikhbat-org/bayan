#!/bin/bash
# what: delete GitHub branches whose commits are all in origin/dev or origin/main, plus one named throwaway.
# Written 2026-12-04 from the branch audit (tmp/hosts/branch-audit.sh). The owner runs it; agents never do.
#   bash scripts/cleanup/023-github-stale-branches.sh                               # dry run
#   bash scripts/cleanup/023-github-stale-branches.sh --execute --delete-remote     # deletes on GitHub
# Every claim is checked at run time: a branch is deleted only when its current GitHub tip is an ancestor of
# origin/dev or origin/main (or, for the throwaway, still the exact sha audited). A branch that moved is left alone.
set -euo pipefail
repo=$(git rev-parse --show-toplevel)
execute=0; remote=0
for a in "$@"; do case $a in --execute|-e) execute=1;; --delete-remote) remote=1;; *) echo "unknown flag $a"; exit 2;; esac; done

# 1. candidates
merged="chore/dev-batch-2026-11-30 chore/dev-batch-2026-11-30-2 chore/dev-batch-2026-12-04 chore/worker-019-t41
chore/worker-025-t6 docs/site-0.4.3 feat/019-dotnet-exit feat/019b-csharp-removal feat/025-llm-eval-set release/0.4.3"
throwaway="test/025-t6-broken-ref:ecda063d337c150ca0b5fa327f8a16f621ab8148"
# Kept on purpose: dev, main; chore/019-export (81 commits of the C# exporter found nowhere else); the live 027,
# ccc and bare-types branches.

git -C "$repo" fetch -q origin
del=()
# 2. merged branches: tip must be an ancestor of origin/dev or origin/main
for b in $merged; do
  tip=$(git -C "$repo" ls-remote --heads origin "refs/heads/$b" | cut -f1)
  if [ -z "$tip" ]; then echo "skip $b: already gone"; continue; fi
  if git -C "$repo" merge-base --is-ancestor "$tip" origin/dev || git -C "$repo" merge-base --is-ancestor "$tip" origin/main; then
    echo "delete $b ($tip, merged)"; del+=("$b")
  else
    echo "refuse $b: tip $tip has commits outside origin/dev and origin/main"
  fi
done
# 3. the throwaway: only at the audited sha
b=${throwaway%%:*}; want=${throwaway#*:}
tip=$(git -C "$repo" ls-remote --heads origin "refs/heads/$b" | cut -f1)
if [ -z "$tip" ]; then echo "skip $b: already gone"
elif [ "$tip" = "$want" ]; then echo "delete $b ($tip, throwaway for 025 T6)"; del+=("$b")
else echo "refuse $b: moved to $tip since the audit"; fi

# 4. act
if [ $execute = 0 ] || [ $remote = 0 ]; then echo "dry run: ${#del[@]} to delete; rerun with --execute --delete-remote"; exit 0; fi
for b in ${del[@]+"${del[@]}"}; do git -C "$repo" push origin --delete "$b"; done
git -C "$repo" fetch -q --prune origin
echo "left on GitHub:"; git -C "$repo" ls-remote --heads origin | cut -f2 | sed 's|refs/heads/|  |'
