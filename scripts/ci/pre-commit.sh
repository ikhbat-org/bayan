#!/usr/bin/env bash
# Commit-time checks on a task branch, so a commit the dev merge (scripts/ci/pre-merge.sh) and the push would refuse is fixed
# while it is the last commit.
#   scripts/ci/pre-commit.sh
# The global pre-commit hook calls it from the top of the work tree for every commit that is not a merge and not on dev or main.
# Only a commit that stages an expected file (scripts/ci/golden-commit-check.sh --expected-paths) is checked:
#   - it may stage no other file than expected files and tests/cases/FREEZE.tsv (spec 019 R14: goldens in their own commit);
#     refused otherwise, naming the other files;
#   - tests/cases/FREEZE.tsv is rewritten (scripts/ci/freeze-check.sh --write) and staged, so the commit carries the rows of the
#     files it adds or changes (spec 028 and 0.4.0 were pushed without them); skipped, with a warning, while tests/cases has
#     unstaged or untracked changes, since the rewrite reads the worktree.
# The commit message must still name the cause (a sha, Q### or T##); scripts/ci/pre-merge.sh checks that at the merge.
# Skip once: git commit --no-verify.
# Exit 0 pass, 1 refused, 2 git error.
set -uo pipefail
top="$(git rev-parse --show-toplevel 2> /dev/null)" || { echo "pre-commit: not in a git repo" >&2; exit 2; }
cd "$top" || exit 2
manifest=tests/cases/FREEZE.tsv
staged="$(git -c core.quotepath=off diff --cached --name-only --no-renames)" || exit 2
[ -n "$staged" ] || exit 0
expected="$(printf '%s\n' "$staged" | bash scripts/ci/golden-commit-check.sh --expected-paths)" || exit 2
expected="$(printf '%s\n' "$expected" | grep -v -x -F "$manifest")"
[ -n "$expected" ] || exit 0
others="$(printf '%s\n' "$staged" | grep -v -x -F -f <(printf '%s\n' "$expected" "$manifest"))"
if [ -n "$others" ]; then
  {
    echo "pre-commit: this commit stages expected files and other files; expected output goes in its own commit (spec 019 R14)."
    printf '%s\n' "$others" | head -n 5 | sed 's/^/  other: /'
    [ "$(printf '%s\n' "$others" | wc -l)" -gt 5 ] && echo "  ..."
    echo "  Commit the other files first (git restore --staged tests/cases), then the expected files with a message naming the cause."
  } >&2
  exit 1
fi
[ -f "$manifest" ] || exit 0
# freeze-check.sh --write reads the worktree, so rows written over unstaged or untracked case files would not be this commit's
# rows, and staging FREEZE.tsv would take its unstaged edits along: leave the rows to pre-merge.sh then.
unstaged="$( { git -c core.quotepath=off diff --name-only -- tests/cases; git -c core.quotepath=off ls-files --others --exclude-standard -- tests/cases; } | head -n 3)"
if [ -n "$unstaged" ]; then
  {
    echo "pre-commit: tests/cases has changes outside this commit, so $manifest is not rewritten; scripts/ci/pre-merge.sh checks its rows at the merge."
    printf '%s\n' "$unstaged" | sed 's/^/  not staged: /'
  } >&2
  exit 0
fi
bash scripts/ci/freeze-check.sh --write > /dev/null || { echo "pre-commit: freeze-check.sh --write failed" >&2; exit 1; }
git diff --quiet -- "$manifest" && exit 0
git add -- "$manifest" || exit 2
echo "pre-commit: staged the $manifest rows of this commit's expected files"
exit 0
