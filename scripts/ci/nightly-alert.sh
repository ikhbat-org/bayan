#!/usr/bin/env bash
# Tells people a nightly failed: comments the run URL and the failed job names on the open issue titled
# `<workflow-name> is failing`, or opens that issue when none is open. Needs gh with GH_TOKEN (issues: write) and GH_REPO or a remote.
#   bash scripts/ci/nightly-alert.sh <workflow-name> <run-url> <failed-jobs>
# Any gh failure exits nonzero (a swallowed alert is the failure this script exists to prevent).
set -euo pipefail
[ $# = 3 ] || { echo "usage: nightly-alert.sh <workflow-name> <run-url> <failed-jobs>" >&2; exit 2; }
name=$1; url=$2; failed=$3
title="$name is failing"
body="$name failed: $url
Failed jobs: $failed"
list=$(gh issue list --state open --limit 100 --json number,title --jq '.[] | "\(.number)\t\(.title)"')
num=""
while IFS=$'\t' read -r n t; do
  if [ "$t" = "$title" ]; then num=$n; break; fi
done <<< "$list"
if [ -n "$num" ]; then
  gh issue comment "$num" --body "$body"
else
  gh issue create --title "$title" --body "$body"
fi
