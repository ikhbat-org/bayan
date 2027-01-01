#!/usr/bin/env bash
# Classifies changed paths for docs-only PR short-circuiting in .github/workflows/ci.yml (spec 039 R3, plan 024 step 4).
# Shell exception: runs before any compiler is built (decision 2026-11-28-012).
#   bash scripts/ci/changes.sh --stdin
#   bash scripts/ci/changes.sh [--event <event_name>] <base> <head>
# Prints `docs_only=true` iff:
#   - the event is pull_request (or --stdin is used),
#   - at least one path changed, and
#   - every changed path is under docs/ (with no `..` segment) or is README.md or CHANGELOG.md.
# Otherwise prints `docs_only=false` (push, workflow_dispatch, empty diff, or git diff error fail closed to false).
# Exit 0 on classification, 2 on usage error. bash 3.2.
set -euo pipefail

usage() {
  echo "usage: changes.sh --stdin | changes.sh [--event <event>] <base> <head>" >&2
  exit 2
}

is_doc_path() {
  case "/$1/" in
    (*/../*) return 1 ;;
  esac
  case "$1" in
    (docs/*|README.md|CHANGELOG.md) return 0 ;;
    (*) return 1 ;;
  esac
}

classify_stream() {
  local count=0 p
  while IFS= read -r p || [ -n "$p" ]; do
    p="${p%$'\r'}"
    [ -n "$p" ] || continue
    count=$((count + 1))
    if ! is_doc_path "$p"; then
      echo "docs_only=false"
      return 0
    fi
  done
  if [ "$count" -eq 0 ]; then
    echo "docs_only=false"
  else
    echo "docs_only=true"
  fi
}

mode=""
event="pull_request"
while [ $# -gt 0 ]; do
  case "$1" in
    (--stdin)
      [ -z "$mode" ] || usage
      mode=stdin
      shift
      ;;
    (--event)
      [ $# -ge 2 ] || usage
      event="$2"
      shift 2
      ;;
    (-*)
      usage
      ;;
    (*)
      break
      ;;
  esac
done

if [ "$mode" = stdin ]; then
  [ $# -eq 0 ] || usage
  if [ "$event" != pull_request ]; then
    echo "docs_only=false"
    exit 0
  fi
  classify_stream
  exit 0
fi

if [ "$event" != pull_request ]; then
  echo "docs_only=false"
  exit 0
fi

[ $# -eq 2 ] || usage
base="$1"
head="$2"
if [ -z "$base" ] || [ -z "$head" ]; then
  echo "changes: missing base or head ref; failing closed to docs_only=false" >&2
  echo "docs_only=false"
  exit 0
fi

diff_out=""
if ! diff_out="$(git -c core.quotepath=off diff --name-only "$base...$head" 2>/dev/null)"; then
  echo "changes: git diff $base...$head failed; failing closed to docs_only=false" >&2
  echo "docs_only=false"
  exit 0
fi

classify_stream <<<"$diff_out"
