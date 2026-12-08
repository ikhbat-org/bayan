#!/bin/bash
# Remote branch cleanup, written 2026-12-09 from the remote-branch audit (tmp/branch-audit.out).
# Deletes finished branches on origin. Every branch is checked at run time:
#   - origin still points at the audited sha (the push uses --force-with-lease, so a moved branch is refused);
#   - its content is in origin/dev, origin/feat/027-effects or origin/main (ancestor, or every commit
#     patch-equivalent per `git cherry`), except chore/019-export, which has its own check (section 3).
# Kept on purpose (not listed): dev, main, feat/027-effects, feat/030-generators (merging to dev now),
# feat/027-p2-w{1,2,3}-*-ccc (phase-2 CCC wave briefs), feat/ci-compiler-once, feat/ci-timed-shards,
# feat/ci-timed-shards-ccc (unmerged CI work, plan 024).
#
# Usage: bash scripts/cleanup/remote-branches-2026-12-09.sh                                    # dry run
#        bash scripts/cleanup/remote-branches-2026-12-09.sh --execute --delete-remote-branches # act
set -euo pipefail

execute=0; delete_remote=0
for a in "$@"; do
  case "$a" in
    -e|--execute) execute=1 ;;
    --delete-remote-branches) delete_remote=1 ;;
    *) echo "unknown argument: $a" >&2; exit 2 ;;
  esac
done

repo=$(git rev-parse --show-toplevel)
cd "$repo"
git remote get-url origin >/dev/null 2>&1 || { echo "refuse: no origin remote"; exit 1; }

echo "== 1. fetch origin (prune)"
git fetch -q --prune origin

failed=0
# A run with --execute but without the second flag only prints.
act=0; [ "$execute" = 1 ] && [ "$delete_remote" = 1 ] && act=1
[ "$execute" = 1 ] && [ "$delete_remote" = 0 ] && echo "note: --execute without --delete-remote-branches deletes nothing"

contained() { # sha -> prints where its content is, returns 1 when nowhere
  local sha=$1 t
  for t in origin/dev origin/feat/027-effects origin/main; do
    git rev-parse --verify --quiet "$t" >/dev/null || continue
    if git merge-base --is-ancestor "$sha" "$t"; then echo "ancestor of $t"; return 0; fi
    if [ "$(git cherry "$t" "$sha" | grep -c '^+' || true)" = 0 ]; then echo "patch-equivalent in $t"; return 0; fi
  done
  return 1
}

superseded_019() { # every non-csharp file the branch added is in origin/dev or was deleted there later
  local sha=$1 mb f missing=0
  mb=$(git merge-base origin/dev "$sha")
  while IFS= read -r f; do
    case "$f" in csharp/*) continue ;; esac
    git cat-file -e "origin/dev:$f" 2>/dev/null && continue
    [ -n "$(git log -1 --format=%h --diff-filter=D origin/dev -- "$f")" ] && continue
    echo "  still unique: $f"; missing=1
  done < <(git diff --name-only --diff-filter=A "$mb" "$sha")
  [ "$missing" = 0 ]
}

delete_one() { # branch audited-sha reason
  local b=$1 want=$2 reason=$3 have
  have=$(git rev-parse --verify --quiet "refs/remotes/origin/$b" || true)
  if [ -z "$have" ]; then echo "skip:  $b no longer on origin"; return; fi
  if [ "$have" != "$want" ]; then echo "refuse: $b moved (${have:0:10}, audited ${want:0:10}). Left alone."; failed=1; return; fi
  echo "delete $b (${want:0:10}): $reason"
  if [ "$act" = 1 ]; then
    git push -q --force-with-lease="refs/heads/$b:$want" origin ":refs/heads/$b" || { echo "  push refused. Left alone."; failed=1; }
  fi
}

echo "== 2. branches whose content is in dev, feat/027-effects or main"
while read -r b sha; do
  if where=$(contained "$sha"); then delete_one "$b" "$sha" "$where"
  else echo "refuse: $b has commits in none of origin/dev, origin/feat/027-effects, origin/main. Left alone."; failed=1; fi
done <<'EOF'
feat/027-bounds-ccc 3056f592bd84f822986f9987696972fbd62e1b30
feat/027-ide-ccc 41dfc05ea0a34585785a6750156c8801263482f8
feat/027-laws-enact 89b4a2f4e8d680db942eaca9cee151791df1e6d0
feat/027-p2-plan-ccc e8adbfda433e76331278c4724921515c089a67fb
feat/027-q1326-stdin bd2bb627a2cbed9794fba1eea267f24dd7c41cc1
feat/027-shield-ccc 95767592cda0da68c51d9bbcc2ce7a13a7995795
feat/027-w1a-scope-ccc 7e045713e9c062289e3b6b4d6615ec2a639b6727
feat/027-w1b-semantics-ccc af8ce6b3b8d43b30d8318f1c857ec46afccea514
feat/027-w1c-runtime-ccc 9f395e76e49cdc7a46b80a4a79853272707900b6
feat/027-w1d-win-stdin-ccc 7e09243964bebd10ea4df4c5ca21ae8e41bf23d2
feat/027-w2a-deadlines-ccc 80cb93456e8b0266b883c57da8adf85d3ea8d619
feat/027-w2b-cancel-channels-ccc eea12defadadb058892a1e5c7715ecde9a416270
feat/027-w3a-io-impls-ccc 831dd1de1a4508909187cdd50ec151cffc945d2e
feat/027-w3b-stdin-child-ccc bc25432280682ea54c6676cc4e65d3be35e30199
feat/if-let-ccc b021962cb0a84ae56f89e3cc6358221736fa868d
chore/dev-batch-2026-12-08 824a65db52908c42cfc66701291a6ec3a85ac369
feat/029-t15-wp1 13a1e1e89d03a8db93592419d8aaef9a643eb774
docs/release-0.4.4-draft 4c7a81f8208edc3bc97c169d89895308f6b3d014
EOF

echo "== 3. chore/019-export (C# export work, superseded by 019b)"
s019=e0cf66ea9ebbd67ec455c8e2d5b0a3666592cf85
if git rev-parse --verify --quiet "refs/remotes/origin/chore/019-export" >/dev/null; then
  if superseded_019 "$s019"; then delete_one chore/019-export "$s019" "every non-csharp file it added is in origin/dev or was deleted there later"
  else echo "refuse: chore/019-export adds files origin/dev never had. Left alone."; failed=1; fi
else echo "skip:  chore/019-export no longer on origin"; fi

echo "== 4. remaining remote branches"
git for-each-ref --format='  %(refname:short)' refs/remotes/origin/ | grep -v '^  origin$'
[ "$act" = 1 ] || echo "dry run: nothing deleted"
if [ "$execute" = 1 ] && [ "$failed" = 1 ]; then exit 1; fi
exit 0
