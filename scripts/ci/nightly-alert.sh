#!/usr/bin/env bash
# Tells people a nightly failed: comments the run URL and the failed job names on the open issue titled
# `<workflow-name> is failing`, or opens that issue when none is open. Needs gh with GH_TOKEN (issues: write) and GH_REPO or a remote.
#   bash scripts/ci/nightly-alert.sh <workflow-name> <run-url> <failed-jobs> [--suite <failures>] [--tracking <failures>]
# Any gh failure exits nonzero (a swallowed alert is the failure this script exists to prevent).
set -euo pipefail
usage() { echo "usage: nightly-alert.sh <workflow-name> <run-url> <failed-jobs> [--suite <failures>] [--tracking <failures>]" >&2; exit 2; }
[ $# -ge 3 ] || usage
name=$1; url=$2; failed=$3
shift 3
suite=""; tracking=""; has_buckets=0
while [ $# -gt 0 ]; do
  case "$1" in
    (--suite) [ $# -ge 2 ] || usage; suite=$2; has_buckets=1; shift 2 ;;
    (--tracking) [ $# -ge 2 ] || usage; tracking=$2; has_buckets=1; shift 2 ;;
    (*) usage ;;
  esac
done
title="$name is failing"
body="$name failed: $url
Failed jobs: $failed"
if [ "$has_buckets" -eq 1 ]; then
  body="$body
Suite failures: ${suite:-none}
Tracking failures (UNDECLARED/SOUNDNESS): ${tracking:-none}"
fi
list=$(gh issue list --state open --search "$title in:title" --limit 100 --json number,title --jq '.[] | "\(.number)\t\(.title)"')
num=""
while IFS=$'\t' read -r n t; do
  if [ "$t" = "$title" ]; then num=$n; break; fi
done <<< "$list"
if [ -n "$num" ]; then
  gh issue comment "$num" --body "$body"
else
  gh issue create --title "$title" --body "$body"
fi
