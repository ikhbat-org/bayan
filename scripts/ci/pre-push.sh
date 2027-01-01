#!/usr/bin/env bash
# Runs the ci script tests on a commit before it is pushed, in a throwaway checkout of that commit.
#   scripts/ci/pre-push.sh <sha>
# The git pre-push hook calls it when a push updates dev or main; a non-zero exit refuses the push (bypass once: git push --no-verify).
# A passing tree is recorded in tmp/pre-push/passed, so the same tree is not tested twice: a recorded tree skips the freeze check, the
# static checks and the tests, and still runs the checks that depend on the commit range (golden-commit-check, bootstrap-fresh).
# The tests run with the main checkout's ZIG_GLOBAL_CACHE_DIR (tmp/zig-global) unless the caller sets one, so the throwaway checkout
# does not start with a cold zig cache.
# Before the tests it runs scripts/ci/golden-commit-check.sh over the commits not yet on origin/dev or origin/main (skipped with neither),
# then scripts/ci/freeze-check.sh on <sha> when the commit has it and tests/cases/FREEZE.tsv, then scripts/ci/bootstrap-fresh.sh
# (the base's copy) over the same commits. In the checkout, before the tests, it runs ci's static checks (api-index, printer-boundary,
# libc-inventory, inventory), each present in the commit.
# PRE_PUSH_TEST_CMD names the test command, run in the checkout (default: /bin/bash scripts/ci/script-tests.sh quick, or bash if there is no /bin/bash).
# When PRE_PUSH_HOST is set, or `git config --get bayan.prepushHost` names a host (other than `local`), the test part runs on that host
# via `bash scripts/hosts/run.sh --host <H> --ref <sha> prepush` after the local range/freeze checks; PRE_PUSH_HOST=local forces local.
set -uo pipefail
root="$(git rev-parse --show-toplevel)" || { echo "pre-push: not in a git repo" >&2; exit 2; }
[ $# = 1 ] || { echo "usage: scripts/ci/pre-push.sh <sha>" >&2; exit 2; }
sha="$(git -C "$root" rev-parse --verify -q "$1^{commit}")" || { echo "pre-push: unknown commit '$1'" >&2; echo "usage: scripts/ci/pre-push.sh <sha>" >&2; exit 2; }
tree="$(git -C "$root" rev-parse "$sha^{tree}")"
# a push from a linked worktree exports GIT_DIR etc. for that worktree; the tests must act on the checkout's own repo
# shellcheck disable=SC2046
unset $(git rev-parse --local-env-vars)
state="$root/tmp/pre-push"
mkdir -p "$state"
# golden-update commits (spec 019 R14): the commits not yet on origin/dev or origin/main, with the script as in the pushed commit
base=""; published=()
for r in origin/dev origin/main; do
  b="$(git -C "$root" merge-base "$sha" "$r" 2>/dev/null)" || continue
  published+=("$r")
  if [ -z "$base" ] || [ "$(git -C "$root" rev-list --count "$b..$sha")" -lt "$(git -C "$root" rev-list --count "$base..$sha")" ]; then base="$b"; fi
done
if [ -n "$base" ] && git -C "$root" cat-file -e "$sha:scripts/ci/golden-commit-check.sh" 2>/dev/null; then
  git -C "$root" show "$sha:scripts/ci/golden-commit-check.sh" > "$state/golden-$$.sh"
  # the commits on origin/dev or origin/main are left out (a release merge into main reaches main's published history), when
  # the pushed script takes refs after the range: it says so to --supports-refs (a probe, not its usage comment's wording)
  bash "$state/golden-$$.sh" --supports-refs >/dev/null 2>&1 < /dev/null || published=()
  rc=0; (cd "$root" && bash "$state/golden-$$.sh" "$base..$sha" ${published[@]+"${published[@]}"}) || rc=$?
  rm -f "$state/golden-$$.sh"
  [ "$rc" = 0 ] || { echo "pre-push: FAILED golden-commit-check on ${sha:0:10}" >&2; exit "$rc"; }
fi
# a tree that already passed skips the checks that read only the tree (below); the range checks run regardless
passed=0; grep -qx "$tree" "$state/passed" 2>/dev/null && passed=1
# scripts/ci/pre-merge.sh records `freeze-check <tree> ok` in <git-common-dir>/bayan-checks-passed when the merged tree passed it
frz_ok=0
cd_="$(git -C "$root" rev-parse --git-common-dir 2>/dev/null || true)"
case "$cd_" in ("") ;; (/*) ;; (*) cd_="$root/$cd_" ;; esac
[ -n "$cd_" ] && grep -qx "freeze-check $tree ok" "$cd_/bayan-checks-passed" 2>/dev/null && frz_ok=1
# ci's Freeze check, on the commit's own manifest and script (0.4.0: 051d36320 pushed with three cases missing from FREEZE.tsv)
if [ $passed = 0 ] && [ $frz_ok = 1 ]; then
  echo "pre-push: freeze-check already passed for tree ${tree:0:10} (pre-merge), skipping"
elif [ $passed = 0 ] && git -C "$root" cat-file -e "$sha:scripts/ci/freeze-check.sh" 2>/dev/null && git -C "$root" cat-file -e "$sha:tests/cases/FREEZE.tsv" 2>/dev/null; then
  git -C "$root" show "$sha:scripts/ci/freeze-check.sh" > "$state/freeze-$$.sh"
  rc=0; (cd "$root" && bash "$state/freeze-$$.sh" "$sha") || rc=$?
  rm -f "$state/freeze-$$.sh"
  [ "$rc" = 0 ] || { echo "pre-push: FAILED freeze-check on ${sha:0:10}" >&2; exit "$rc"; }
fi
# bootstrap/ regenerated after the last compiler change of the unpublished commits (a hand merge skips land.sh: ci run
# 46192400472 went red on dev 205e5262f); the base's script, as land.sh runs the base's guard.sh, so a branch cannot loosen the
# `Bootstrap-unchanged` rule it is judged by; the commit's own when the base has none
fresh=""
for r in "$base" "$sha"; do
  [ -n "$base" ] && [ -z "$fresh" ] && git -C "$root" cat-file -e "$r:scripts/ci/bootstrap-fresh.sh" 2>/dev/null && fresh=$r
done
if [ -n "$fresh" ]; then
  git -C "$root" show "$fresh:scripts/ci/bootstrap-fresh.sh" > "$state/fresh-$$.sh"
  rc=0; (cd "$root" && bash "$state/fresh-$$.sh" "$base" "$sha") || rc=$?
  rm -f "$state/fresh-$$.sh"
  [ "$rc" = 0 ] || { echo "pre-push: FAILED bootstrap-fresh on ${sha:0:10}" >&2; exit "$rc"; }
fi
if [ $passed = 1 ]; then
  echo "pre-push: tree ${tree:0:10} of ${sha:0:10} already passed, skipping"; exit 0
fi
host="${PRE_PUSH_HOST:-}"
if [ -z "$host" ]; then
  host="$(git -C "$root" config --get bayan.prepushHost 2>/dev/null || true)"
fi
if [ -n "$host" ] && [ "$host" != "local" ]; then
  log="$root/tmp/hosts/$host-prepush-${sha:0:10}.log"
  rc=0
  (cd "$root" && bash scripts/hosts/run.sh --host "$host" --ref "$sha" prepush) || rc=$?
  if [ "$rc" = 0 ]; then
    echo "$tree" >> "$state/passed"
    exit 0
  fi
  echo "pre-push: FAILED on ${sha:0:10} (host $host; log: $log)" >&2
  echo "pre-push: to push anyway, once: git push --no-verify" >&2
  exit "$rc"
fi
cmd="${PRE_PUSH_TEST_CMD:-}"
if [ -z "$cmd" ]; then
  cmd="bash scripts/ci/script-tests.sh quick"; [ -x /bin/bash ] && cmd="/bin/bash scripts/ci/script-tests.sh quick"
fi
# the main checkout (a push from a linked worktree has another toplevel) keeps the zig cache the throwaway checkout would start without
main="$(cd "$root" && cd "$(git rev-parse --git-common-dir)/.." && pwd)" || main="$root"
# a tree the full suite passed on the test hosts (scripts/hosts/fan-suite.sh records it in the main checkout) skips the quick
# script tests, which that suite holds; the static checks below still run (decision 026 item 2, gain 3)
if grep -qx "$tree" "$main/tmp/pre-push/suite-passed" 2>/dev/null; then
  echo "pre-push: tree ${tree:0:10} passed the full suite (scripts/hosts/fan-suite.sh), script tests skipped"
  cmd=true
fi
export ZIG_GLOBAL_CACHE_DIR="${ZIG_GLOBAL_CACHE_DIR:-$main/tmp/zig-global}"
wt="$state/wt-$$"
out="$state/out-$$"
use_wt=1
cur_head="$(git -C "$root" rev-parse --verify -q HEAD 2>/dev/null || true)"
if [ "$cur_head" = "$sha" ] && [ -z "$(git -C "$root" status --porcelain 2>/dev/null)" ]; then
  use_wt=0
  wt="$root"
fi
cleanup() {
  if [ "$use_wt" = 1 ]; then
    chmod -R u+w "$wt" 2>/dev/null || true
    git -C "$root" worktree remove --force "$wt" >/dev/null 2>&1 || rm -rf "$wt"
    git -C "$root" worktree prune
  fi
  rm -f "$out"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
if [ "$use_wt" = 1 ]; then
  echo "pre-push: testing ${sha:0:10} in throwaway checkout (script tests)"
  git -C "$root" worktree add --detach -q "$wt" "$sha" || exit 1
else
  echo "pre-push: testing ${sha:0:10} in clean checkout (fast path, no worktree copy)"
fi
# ci's "other parts" static checks (ci.yml), on the checkout's own scripts and files, each when the commit has it (PR #1 went
# red on a stale 010-api.md line)
for c in api-index-check printer-boundary-check libc-inventory-check inventory-check; do
  [ -f "$wt/scripts/ci/$c.sh" ] || continue
  rc=0; (cd "$wt" && bash "scripts/ci/$c.sh") > "$out" 2>&1 || rc=$?
  [ "$rc" = 0 ] || { head -20 "$out" >&2; echo "pre-push: FAILED $c on ${sha:0:10}" >&2; exit "$rc"; }
done
(cd "$wt" && bash -c "$cmd") 2>&1 | tee "$out"
status=${PIPESTATUS[0]}
if [ "$status" = 0 ]; then
  echo "$tree" >> "$state/passed"
  exit 0
fi
echo "pre-push: FAILED on ${sha:0:10}" >&2
grep -E '^(FAIL|script-tests: FAILED)' "$out" >&2 || true
echo "pre-push: to push anyway, once: git push --no-verify" >&2
exit "$status"
