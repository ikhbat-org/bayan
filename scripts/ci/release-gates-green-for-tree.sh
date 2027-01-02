#!/usr/bin/env bash
# Exits 0 when a green release.yml dry run (pull_request or workflow_dispatch) exists for <tree-sha>: its headSha's
# tree equals <tree-sha>. release.yml's gates-reuse job runs this on a tag push so the seven verification gates
# (memory-gate, leak-check, filc, editor-gate, coverage, laws, ddc) do not rerun on the identical tree. Needs gh (actions: read),
# git, and jq.
#   bash scripts/ci/release-gates-green-for-tree.sh <tree-sha>
set -euo pipefail
[ $# = 1 ] && [ -n "$1" ] || { echo "usage: release-gates-green-for-tree.sh <tree-sha>" >&2; exit 2; }
tree=$1

runs_json="$(gh run list --workflow release.yml --json databaseId,headSha,conclusion,event,url --limit 50)"

remote="origin"
if ! git remote get-url origin >/dev/null 2>&1 && [ -n "${GITHUB_SERVER_URL:-}" ] && [ -n "${GITHUB_REPOSITORY:-}" ]; then
  remote="$GITHUB_SERVER_URL/$GITHUB_REPOSITORY.git"
fi

rows="$(printf '%s' "$runs_json" | jq -r '
  def f(x): if (x // "") == "" then "-" else (x | tostring) end;
  .[] | [f(.databaseId), f(.headSha), f(.conclusion), f(.event), f(.url)] | @tsv
')"

while IFS=$'\t' read -r run_id head_sha conclusion event run_url; do
  [ -n "$run_id" ] && [ "$run_id" != "-" ] || continue
  [ -n "$head_sha" ] && [ "$head_sha" != "-" ] || continue
  [ "$conclusion" = "success" ] || continue
  case "$event" in
    pull_request|workflow_dispatch) ;;
    *) continue ;;
  esac
  if ! git cat-file -e "$head_sha^{commit}" 2>/dev/null; then
    git fetch -q --depth=1 --no-tags "$remote" "$head_sha" 2>/dev/null || continue
  fi
  run_tree="$(git rev-parse "$head_sha^{tree}" 2>/dev/null || true)"
  if [ "$run_tree" = "$tree" ]; then
    jobs_json="$(gh run view "$run_id" --json jobs 2>/dev/null || true)"
    if [ -z "$jobs_json" ] || ! printf '%s' "$jobs_json" | jq -e '
      .jobs as $jobs |
      ["memory-gate", "leak-check", "filc", "editor-gate", "coverage", "laws", "ddc", "docs"] |
      all(. as $g |
        ($jobs | map(select(.name == $g or (.name | startswith($g + " (")) or (.name | startswith($g + " / "))))) as $m |
        ($m | any(.conclusion == "success")) and ($m | all(.conclusion == "success" or .conclusion == "skipped"))
      )
    ' >/dev/null 2>&1; then
      continue
    fi
    [ "$run_url" != "-" ] || run_url=""
    echo "release-gates: trusted run #$run_id ($event, sha ${head_sha:0:10}${run_url:+, $run_url}) matches tree $tree"
    exit 0
  fi
done <<<"$rows"

echo "release-gates: no green release.yml run (pull_request or workflow_dispatch) matches tree $tree: run a release dry run (PR into main or workflow_dispatch) first" >&2
exit 1
