#!/usr/bin/env bash
# Exits 0 when a non-expired `laws-green-<tree>` artifact exists: a green full-tier laws run of that tree (laws-nightly.yml
# uploads it). release.yml's laws-reuse job runs it on a tag push. Needs gh with GH_TOKEN (actions: read) and jq.
#   bash scripts/ci/laws-green-for-tree.sh <tree-hash>
set -euo pipefail
[ $# = 1 ] || { echo "usage: laws-green-for-tree.sh <tree-hash>" >&2; exit 2; }
tree=$1
json=$(gh api "repos/$GITHUB_REPOSITORY/actions/artifacts?name=laws-green-$tree")
n=$(printf '%s' "$json" | jq '[.artifacts[] | select(.expired == false)] | length')
if [ "$(printf '%s' "$json" | jq '.total_count')" -gt 0 ] && [ "$n" -gt 0 ]; then exit 0; fi
echo "no green laws run for tree $tree: run the release dry run (PR into main or workflow_dispatch) first" >&2
exit 1
