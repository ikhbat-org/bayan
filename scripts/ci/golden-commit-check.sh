#!/usr/bin/env bash
# Refuses a commit range with a golden-update commit that breaks spec 019 R14 (decision 006 §2).
#   scripts/ci/golden-commit-check.sh <base>..<head> [<ref>...]
# Commits reachable from any <ref> are left out (pre-push passes origin/dev and origin/main: published commits are not re-judged).
# Every non-merge commit in the range is checked (merge commits are skipped, as are the commits listed in
# scripts/ci/golden-commit-allow.txt as of <head>):
#   - it changes no expected file: passes;
#   - it changes an expected file and any file that is neither an expected file nor the manifest: refused;
#   - it changes only expected files (and the manifest) and its message names no cause: refused.
# Decision 006 gives no exact form for either term, so this script fixes them:
#   expected file: a file under tests/cases/ with one of the extensions the README there lists as expected output
#     (.tokens .ast .diag .jsonl .types .stdout .stderr .exitcode .tree .color .plain .ascii), tests/cases/out/results-fail.json,
#     or any expected.* file of an exported case directory (T17c: expected.golden, expected.sections, expected.c, ...).
#   manifest: tests/cases/FREEZE.tsv (it may not exist yet).
#   cause: the message holds a 7-40 hex commit sha containing a digit (all digits only when it names a commit here), a question number Q### or Q####, or a task reference T<digits>
#     with an optional lowercase suffix (T21, T41b, T123).
# Exit 0 clean, 1 refused (sha, subject and reason on stderr), 2 usage or git error.
#   scripts/ci/golden-commit-check.sh --supports-refs   (exit 0; an older copy exits 2)
#   scripts/ci/golden-commit-check.sh --expected-paths
# reads repo-relative paths on stdin and prints those a golden-update commit may hold (expected files and the manifest):
# the split rule of `worker.js` auto-commits (.claude/worker.json splitCommand), so both use this one definition.
set -uo pipefail
manifest=tests/cases/FREEZE.tsv
is_expected() {
  case "$1" in
    (tests/cases/out/results-fail.json|tests/cases/emit/run-c.sha256) return 0 ;;
    (tests/cases/*/expected.*) return 0 ;;
    (tests/cases/*.tokens|tests/cases/*.ast|tests/cases/*.diag|tests/cases/*.jsonl|tests/cases/*.types|tests/cases/*.stdout|\
     tests/cases/*.stderr|tests/cases/*.exitcode|tests/cases/*.tree|tests/cases/*.color|tests/cases/*.plain|tests/cases/*.ascii) return 0 ;;
  esac
  return 1
}
# --supports-refs exits 0: pre-push.sh probes it before passing refs after the range (a copy without it exits 2, usage).
[ "${1-}" = --supports-refs ] && [ $# -eq 1 ] && exit 0
if [ "${1-}" = --expected-paths ]; then
  [ $# -eq 1 ] || { echo "usage: scripts/ci/golden-commit-check.sh --expected-paths < paths" >&2; exit 2; }
  while IFS= read -r f || [ -n "$f" ]; do
    [ -n "$f" ] || continue
    if is_expected "$f" || [ "$f" = "$manifest" ]; then printf '%s\n' "$f"; fi
  done
  exit 0
fi
[ $# -ge 1 ] && [[ "$1" == ?*..?* ]] || { echo "usage: scripts/ci/golden-commit-check.sh <base>..<head> [<ref>...]" >&2; exit 2; }
range="$1"; shift
has_cause() {
  local tok
  grep -Eq '(^|[^[:alnum:]])(Q[0-9]{3,4}|T[0-9]+[a-z]*)([^[:alnum:]]|$)' <<<"$(git log -1 --format=%B "$1")" && return 0
  # split into words first: a grep -o boundary match ate the separator, so a sha right after another hex word was skipped
  for tok in $(git log -1 --format=%B "$1" | tr -c '[:alnum:]' '\n' | grep -xE '[0-9a-f]{7,40}'); do
    case "$tok" in
      (*[a-f]*[0-9]*|*[0-9]*[a-f]*) return 0 ;;
      (*[a-f]*) ;;
      # digits only (a date such as 20261117): a cause only when it names a commit here
      (*) git rev-parse -q --verify "$tok^{commit}" >/dev/null 2>&1 && return 0 ;;
    esac
  done
  return 1
}
commits=$(git rev-list --reverse --no-merges "$range" ${1:+--not} "$@") || { echo "golden-commit-check: bad range '$range'" >&2; exit 2; }
allowed=" $(git show "${range##*..}:scripts/ci/golden-commit-allow.txt" 2>/dev/null | sed 's/#.*//' | tr -s ' \t\n' '   ') "
bad=0; n=0
for c in $commits; do
  n=$((n + 1))
  case "$allowed" in (*" $c "*) echo "golden-commit-check: $(git log -1 --format='%h' "$c"): allowed by scripts/ci/golden-commit-allow.txt"; continue ;; esac
  exp=0; other=0
  while IFS= read -r f; do
    [ -n "$f" ] || continue
    if is_expected "$f"; then exp=1; elif [ "$f" != "$manifest" ]; then other=1; fi
  done <<EOT
$(git -c core.quotepath=off diff-tree -r --root --no-commit-id --name-only "$c")
EOT
  [ $exp = 1 ] || continue
  reason=""
  if [ $other = 1 ]; then reason="changes an expected file together with a file that is not an expected file or the manifest"
  elif ! has_cause "$c"; then reason="changes only expected files but its message names no cause (a commit sha, Q### or a task id like T41b)"; fi
  if [ -n "$reason" ]; then
    echo "golden-commit-check: $(git log -1 --format='%h %s' "$c"): $reason" >&2
    bad=$((bad + 1))
  fi
done
[ $bad = 0 ] || { echo "golden-commit-check: $bad commit(s) refused in $range" >&2; exit 1; }
echo "golden-commit-check: clean ($n commits in $range)"
