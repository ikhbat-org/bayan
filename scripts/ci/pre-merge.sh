#!/usr/bin/env bash
# The push checks, run while a merge into dev or main is being committed, so a merge the push would refuse is refused here.
#   scripts/ci/pre-merge.sh <branch>
# The global pre-merge-commit hook (and pre-commit, for a merge whose conflicts were resolved by hand) calls it from the top of
# the work tree, with the merged files in the index and the work tree; a non-zero exit leaves the merge in progress (one merged
# head per check; an octopus merge has each of its heads checked) (back out with `git merge --abort`, or fix it in place and `git commit`). Other branches: exit 0.
# Checks, each the one scripts/ci/pre-push.sh runs at push time (2026-11-30: five pushes of dev were refused after many merges):
#   golden-commit-check over the commits the merge brings in (HEAD..MERGE_HEAD, less what origin/dev or origin/main has),
#   freeze-check on the merged tree (worktree mode), bootstrap-fresh over the same commits, and scripts/docs/check.sh.
# Plus contract-diff-check (decision 022) over the same commits: a removed or weakened `expects`, `requires` or law
# Statement needs the owner's row in docs/decisions/contract-approvals.tsv on HEAD (not a push check). It runs, with the
# scripts/pinned-bayan.sh it calls, as HEAD has them (copied to tmp/), so a branch cannot replace its own gate; a HEAD
# without contract-diff-check.sh skips it.
# Plus the silent-revert guard: a file the merged head holds at an older version of HEAD's own history (tip:F != merge-base:F,
# tip:F != HEAD:F, tip:F == F at an earlier commit of HEAD) was reverted by the branch, as a `git reset --soft dev` after dev
# moved does (builder-o00y). Refused with the files and `git checkout <merge-base> -- F`; BAYAN_ALLOW_REVERT=1 skips it.
# A passed freeze-check is recorded per tree for pre-push.sh (see below). The script tests stay at push time (minutes). Skip once: git merge --no-verify.
# Exit 0 pass, 1 refused (the failing check's lines on stderr), 2 usage or git error.
set -uo pipefail
[ $# = 1 ] || { echo "usage: scripts/ci/pre-merge.sh <branch>" >&2; exit 2; }
case "$1" in (dev|main) ;; (*) exit 0 ;; esac
top="$(git rev-parse --show-toplevel 2> /dev/null)" || { echo "pre-merge: not in a git repo" >&2; exit 2; }
cd "$top" || exit 2
# the merged commits: MERGE_HEAD in pre-commit (one line per head); pre-merge-commit runs before git writes it, with
# GITHEAD_<sha> set per merged head. Every head is checked: env order is no merge order, so "the first" was any of them.
mh="$(git rev-parse -q --git-path MERGE_HEAD)"
if [ -s "$mh" ]; then merge_heads="$(sed -n 's/^\([0-9a-f]\{40,64\}\).*/\1/p' "$mh")"
else merge_heads="$(env | sed -n 's/^GITHEAD_\([0-9a-f]\{40,64\}\)=.*/\1/p' | LC_ALL=C sort -u)"; fi
[ -n "$merge_heads" ] || { echo "pre-merge: no merge in progress (no MERGE_HEAD, no GITHEAD_<sha>)" >&2; exit 2; }
head="$(git rev-parse -q --verify HEAD)" || { echo "pre-merge: no HEAD" >&2; exit 2; }
published=()
for r in origin/dev origin/main; do git rev-parse -q --verify "$r^{commit}" > /dev/null && published+=("$r"); done
failed=()
run() {
  local name="$1"; shift
  local out rc=0
  out="$("$@" 2>&1)" || rc=$?
  if [ "$rc" != 0 ]; then
    printf '%s\n' "$out" | grep -v '^golden-commit-check: [0-9a-f]*: allowed by' >&2
    failed+=("$name")
  fi
}
# contract-diff-check.sh and the pinned-bayan.sh it calls run as HEAD has them, copied to tmp/, never the merged tree's
# (a branch would judge itself); a HEAD without the gate skips it.
gate=""
if git cat-file -e "$head:scripts/ci/contract-diff-check.sh" 2> /dev/null; then
  gate="$top/tmp/pre-merge-gate/$$"
  trap 'rm -rf "$gate"' EXIT
  mkdir -p "$gate/scripts/ci" && git show "$head:scripts/ci/contract-diff-check.sh" > "$gate/scripts/ci/contract-diff-check.sh" \
    || { echo "pre-merge: cannot copy HEAD's contract-diff-check.sh to $gate" >&2; exit 2; }
  git show "$head:scripts/pinned-bayan.sh" > "$gate/scripts/pinned-bayan.sh" 2> /dev/null || rm -f "$gate/scripts/pinned-bayan.sh"
else
  echo "contract-diff-check: skipped, $1 has no scripts/ci/contract-diff-check.sh" >&2
fi
# revert_check <merge_head>: prints "<file>" lines for files the branch tip silently reverted to an older version of HEAD's
revert_check() {
  local tip="$1" base f tb c
  base="$(git merge-base "$head" "$tip" 2> /dev/null)" || return 0
  git diff --name-only --diff-filter=AM "$head" "$tip" | while IFS= read -r f; do
    tb="$(git rev-parse -q --verify "$tip:$f")" || continue
    [ "$tb" != "$(git rev-parse -q --verify "$base:$f" 2> /dev/null)" ] || continue  # the branch did not change it
    for c in $(git rev-list "$head" -- "$f"); do
      [ "$(git rev-parse -q --verify "$c:$f" 2> /dev/null)" = "$tb" ] && { echo "$f"; break; }
    done
  done
}
for merge_head in $merge_heads; do
  if [ "${BAYAN_ALLOW_REVERT:-}" != 1 ]; then
    reverted="$(revert_check "$merge_head")"
    if [ -n "$reverted" ]; then
      mb="$(git merge-base "$head" "$merge_head")"
      echo "silent-revert-guard: ${merge_head:0:10} puts these files back to an older version from $1's history:" >&2
      printf '  %s\n' $reverted >&2
      echo "  Fix: rebuild the branch on $1 (not git reset --soft), or per file: git checkout ${mb:0:10} -- <file>. Intended: BAYAN_ALLOW_REVERT=1." >&2
      failed+=("silent-revert-guard (${merge_head:0:10})")
    fi
  fi
  run "golden-commit-check (${merge_head:0:10})" bash scripts/ci/golden-commit-check.sh "$head..$merge_head" ${published[@]+"${published[@]}"}
  run "bootstrap-fresh (${merge_head:0:10})" bash scripts/ci/bootstrap-fresh.sh "$head" "$merge_head"
  [ -z "$gate" ] || run "contract-diff-check (${merge_head:0:10})" bash "$gate/scripts/ci/contract-diff-check.sh" "$head" "$merge_head"
done
# freeze-check reads the tree alone, so a pass on a clean work tree is recorded as `freeze-check <tree-sha> ok` in
# $(git rev-parse --git-common-dir)/bayan-checks-passed, and scripts/ci/pre-push.sh skips it for the same tree. The range
# checks (golden-commit-check, bootstrap-fresh) are not recorded: pre-push runs them over a wider range.
if [ -f tests/cases/FREEZE.tsv ]; then
  nfail=${#failed[@]}
  run freeze-check bash scripts/ci/freeze-check.sh
  if [ ${#failed[@]} = "$nfail" ] && git diff --quiet 2> /dev/null && [ -z "$(git ls-files --others --exclude-standard -- tests/cases 2> /dev/null)" ] \
    && mtree="$(git write-tree 2> /dev/null)"; then
    cd_="$(git rev-parse --git-common-dir 2> /dev/null)" && printf 'freeze-check %s ok\n' "$mtree" >> "$cd_/bayan-checks-passed"
  fi
fi
[ -f scripts/docs/check.sh ] && run docs-check bash scripts/docs/check.sh
[ ${#failed[@]} = 0 ] && exit 0
echo "pre-merge: refused the merge of $(for h in $merge_heads; do printf '%s ' "${h:0:10}"; done)into $1: ${failed[*]} failed (the push of $1 would refuse it)." >&2
echo "  The merge is still in progress: git merge --abort backs it out; fix the branch and merge again." >&2
echo "  A missing FREEZE.tsv row: bash scripts/ci/freeze-check.sh --write, then git add tests/cases/FREEZE.tsv and git commit." >&2
exit 1
