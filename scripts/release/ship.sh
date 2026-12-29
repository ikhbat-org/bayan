#!/usr/bin/env bash
# Deterministic, parameterized Bayān release & branch shipping CLI.
# Usage: bash scripts/release/ship.sh <command> [args...]
#
# Commands:
#   merge-dev <branch>                      Clean --no-ff merge of <branch> into dev and push origin/dev
#   gates <X.Y.Z> [--rc N]                  Dispatch the release-only CI gates (release.yml dry run <X.Y.Z>-rc.N, ci.yml) on dev; needs dev == origin/dev
#   local-ci <run-id>                       On a macOS arm64 machine: run the macOS golden shards of that completed ci.yml run which GitHub canceled
#                                           before any runner took them, one at a time, and record each pass for cut and merge-release
#   cut <X.Y.Z> [--preflight] [--require-dev-gates]
#                                           Verify prereqs, cut release/<X.Y.Z> from dev, regen bootstrap, run checks, commit as 3 (release, expected output, bootstrap).
#                                           Skips dev gate check and remote preflight by default (release/<X.Y.Z> -> main PR is the single gate);
#                                           pass --require-dev-gates to enforce green dev runs (see "Local shards") or --preflight to run preflight.sh
#   preview <X.Y.Z>                         Run the local fast CI gates on release/<X.Y.Z> (checked out), push it (no PR), dispatch ci.yml and a release.yml dry run, print the run URLs
#   dry-run <X.Y.Z> [--dispatch] [--rc N]   Push release/<X.Y.Z> and open/reuse PR into main (optional workflow dispatch)
#   merge-release <X.Y.Z> [--pr N]          Verify PR checks are green, merge the PR into main (head release/<X.Y.Z>, else chore/release-<X.Y.Z>, or --pr N), fast-forward local main if it is not checked out elsewhere
#   tag <X.Y.Z>                             Verify green dry-run tree & create/push lightweight tag v<X.Y.Z> on origin/main (works from any checkout;
#                                           lightweight, so GitHub shows the merge commit's Verified badge, as v0.5.5 did)
#   pdfs <X.Y.Z>                            Build manifesto and book PDFs into dist/
#   next-dev <X.Y.Z>                        Verify previous release is tagged, merge origin/main to dev, bump to <X.Y.Z>-dev, push as 3 commits (start, expected output, bootstrap)
#   status                                  Show branch, VERSION, release branch/PR/checks, tag status, and recent runs
#
# Local shards: where a green ci.yml run is required (cut --require-dev-gates and merge-release), they also accept the newest ci.yml run of that commit when its
# only non-green jobs are macOS golden shards that GitHub canceled without ever giving them a runner, and `local-ci` recorded a pass
# of each one for that run and that exact tree. A job that started, any other job, and release.yml always need GitHub's own result.
# Records and logs: <git common dir>/bayan-local-ci/<run-id>/. They guard against mistakes, not against forgery.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"

cmd="${1:-help}"
shift || true

step="init"
cut_start_branch=""
cut_branch=""
cut_start_sha=""
cut_rollback=0
failed_reported=0

on_exit() {
  local rc=$?
  trap - EXIT
  if [ "$rc" -ne 0 ]; then
    if [ "$failed_reported" -eq 0 ]; then
      echo "ship: FAILED $cmd at $step" >&2
    fi
    if [ "$cut_rollback" -eq 1 ] && [ -n "$(git status --porcelain 2>/dev/null)" ]; then
      # cut.sh already edited files: keep them for inspection rather than carrying them onto the start branch
      echo "ship: $cut_branch keeps the uncommitted cut edits; fix and rerun, or discard:" >&2
      echo "  git checkout -f $cut_start_branch && git branch -D $cut_branch" >&2
    elif [ "$cut_rollback" -eq 1 ]; then
      local cur_b cur_sha
      cur_b="$(git rev-parse --abbrev-ref HEAD 2>/dev/null || true)"
      if [ -n "$cut_start_branch" ] && [ "$cut_start_branch" != "HEAD" ] && [ "$cur_b" != "$cut_start_branch" ]; then
        git checkout -q "$cut_start_branch" 2>/dev/null || true
      fi
      if [ -n "$cut_branch" ]; then
        cur_sha="$(git rev-parse --verify -q "$cut_branch^{commit}" 2>/dev/null || true)"
        if [ -n "$cut_start_sha" ] && [ "$cur_sha" = "$cut_start_sha" ]; then
          git branch -D "$cut_branch" >/dev/null 2>&1 || true
        fi
      fi
    fi
  fi
  exit "$rc"
}
trap on_exit EXIT

die() {
  echo "ship: $*" >&2
  echo "ship: FAILED $cmd at $step" >&2
  failed_reported=1
  exit 1
}
# split_commits <label> <start message>: commit the whole tree as up to three commits, so scripts/ci/pre-commit.sh and
# golden-commit-check.sh (pre-push) accept them (spec 019 R14): everything else as <start message>, then the expected files
# ("test: expected output for <label> (cause: <first commit>)", with FREEZE.tsv), then bootstrap/. `git add -f`: some
# tracked expected files sit under ignored directories (tests/cases/out/), where a plain `git add` exits 1.
split_commits() {
  local label=$1 msg=$2 all_changed exp_files start_files boot_files cause
  git add -A
  all_changed="$(git diff --cached --name-only)"
  exp_files="$(printf '%s\n' "$all_changed" | bash scripts/ci/golden-commit-check.sh --expected-paths)"
  start_files="$(printf '%s\n' "$all_changed" | grep -vxF -f <(printf '%s\n' "$exp_files") | grep -v '^bootstrap/' || true)"
  boot_files="$(printf '%s\n' "$all_changed" | grep '^bootstrap/' || true)"
  git reset -q
  if [ -n "$start_files" ]; then
    printf '%s\n' "$start_files" | git add -A -f --pathspec-from-file=-
  fi
  GIT_ALLOW_PROTECTED=1 git commit --allow-empty -q -m "$msg"
  cause="$(git rev-parse --short=12 HEAD)"
  if [ -n "$exp_files" ]; then
    printf '%s\n' "$exp_files" | git add -A -f --pathspec-from-file=-
    if [ -f tests/cases/FREEZE.tsv ]; then
      # pre-push's freeze-check refuses expected files the manifest does not list
      bash scripts/ci/freeze-check.sh --write
      git add -A -- tests/cases/FREEZE.tsv
    fi
    GIT_ALLOW_PROTECTED=1 git commit -q -m "test: expected output for $label (cause: $cause)"
  fi
  if [ -n "$boot_files" ]; then
    printf '%s\n' "$boot_files" | git add -A -f --pathspec-from-file=-
    GIT_ALLOW_PROTECTED=1 git commit -q -m "chore(bootstrap): regenerate for $label"
  fi
  [ -z "$(git status --porcelain)" ] || die "tree is dirty after splitting commits: $(git status --porcelain | head -n 5)"
}

require_clean() {
  [ -z "$(git status --porcelain)" ] || die "working tree is dirty; commit or stash changes first"
}
require_semver() {
  grep -Eqx '[0-9]+\.[0-9]+\.[0-9]+' <<<"$1" || die "'$1' is not X.Y.Z"
}

# ci_unstarted_shards <run-id>: the "i/n" of each macOS golden shard GitHub canceled without a runner, one per line. Dies unless the
# run is a completed ci.yml run whose every other job is success or skipped.
ci_unstarted_shards() {
  local id=$1 run jobs bad
  run="$(gh api "repos/{owner}/{repo}/actions/runs/$id")" || die "cannot read run $id"
  [ "$(jq -r '.path | split("@")[0]' <<<"$run")" = ".github/workflows/ci.yml" ] || die "run $id is not a ci.yml run"
  [ "$(jq -r .status <<<"$run")" = completed ] || die "ci.yml run $id has not completed"
  # one array of pages; the job count must match, so a short read never hides a failed job
  jobs="$(gh api --paginate "repos/{owner}/{repo}/actions/runs/$id/jobs?per_page=100" | jq -s '{total: (.[0].total_count // 0), jobs: [.[].jobs[]]}')" \
    || die "cannot read the jobs of run $id"
  jq -e '.total > 0 and .total == (.jobs | length)' <<<"$jobs" >/dev/null || die "incomplete job list for run $id"
  bad="$(jq -r '.jobs[] | select(.conclusion != "success" and .conclusion != "skipped")
    | select((.conclusion == "cancelled" and .runner_id == 0 and .steps == [] and (.name | test("^osx-arm64 golden [0-9]+/[0-9]+$"))) | not)
    | "\(.name): \(.conclusion // .status)"' <<<"$jobs")" || die "cannot parse the jobs of run $id"
  [ -z "$bad" ] || die "ci.yml run $id has jobs that a local run cannot replace:
$bad"
  jq -r '.jobs[] | select(.conclusion == "cancelled") | .name | sub("^osx-arm64 golden "; "")' <<<"$jobs"
}

# ci_run_commit <run-id>: the commit the run tested. A pull_request run tests the PR merged into main, so main must not have moved.
ci_run_commit() {
  local id=$1 run head pr c
  run="$(gh api "repos/{owner}/{repo}/actions/runs/$id")" || die "cannot read run $id"
  head="$(jq -r .head_sha <<<"$run")"
  if [ "$(jq -r .event <<<"$run")" != pull_request ]; then
    git cat-file -e "$head^{commit}" 2>/dev/null || git fetch -q origin "$head" || die "cannot fetch $head"
    printf '%s\n' "$head"
    return 0
  fi
  pr="$(jq -r '.pull_requests[0].number // ""' <<<"$run")"
  [ -n "$pr" ] || die "run $id names no pull request of this repo"
  git fetch -q origin main || die "cannot fetch main"
  git fetch -q origin "refs/pull/$pr/merge" || die "PR #$pr has no merge commit"
  c="$(git rev-parse FETCH_HEAD)"
  [ "$(git rev-parse "$c^2" 2>/dev/null)" = "$head" ] && [ "$(git rev-parse "$c^1")" = "$(git rev-parse origin/main)" ] \
    || die "PR #$pr or main moved since run $id; rerun CI"
  printf '%s\n' "$c"
}

local_ci_dir() { printf '%s/bayan-local-ci/%s\n' "$(cd "$(git rev-parse --git-common-dir)" && pwd)" "$1"; }
sha256_of() { if command -v sha256sum >/dev/null 2>&1; then sha256sum < "$1"; else shasum -a 256 < "$1"; fi | cut -d' ' -f1; }
# shard_log_passed <log> <i/n>: test.sh's own summary says that this golden shard passed.
shard_log_passed() {
  [ "$(tail -n 1 "$1" 2>/dev/null)" = "test: all passed" ] && grep -Eq "^test: golden +pass .*, shard $2\$" "$1"
}

# local_ci_accept <run-id>: prints the shards replaced by local passes; dies if one lacks a valid record for this run and tree.
local_ci_accept() {
  local id=$1 shards commit tree dir s f
  shards="$(ci_unstarted_shards "$id")" || exit 1
  [ -n "$shards" ] || die "ci.yml run $id is not green, and no unstarted macOS golden shard explains it"
  commit="$(ci_run_commit "$id")" || exit 1
  tree="$(git rev-parse "$commit^{tree}")" || die "cannot read the tree of $commit"
  dir="$(local_ci_dir "$id")"
  for s in $shards; do
    f="$dir/shard-${s%/*}-of-${s#*/}"
    [ -f "$f.pass" ] && [ -f "$f.log" ] || die "macOS golden shard $s of run $id has no local pass: run 'bash scripts/release/ship.sh local-ci $id'"
    [ "$(cat "$f.pass")" = "run=$id shard=$s tree=$tree log=$(sha256_of "$f.log")" ] && shard_log_passed "$f.log" "$s" \
      || die "the local record of shard $s does not match run $id, its tree or its log: run 'bash scripts/release/ship.sh local-ci $id' again"
  done
  printf '%s\n' "$shards"
}

# run_capped <MB> <log> <command...>: the command's exit status; kills its process tree and returns 137 above the memory cap
# (macOS has no working ulimit -v; a leaking program froze a machine on 2026-12-13).
run_capped() {
  local cap=$1 log=$2 p out mb rc=0
  shift 2
  "$@" > "$log" 2>&1 &
  p=$!
  while kill -0 "$p" 2>/dev/null; do
    sleep "${LOCAL_CI_POLL_S:-3}"
    out="$(ps -axo pid=,ppid=,rss= 2>/dev/null | awk -v r="$p" '{pp[$1]=$2; m[$1]=$3}
      END {for (k in pp) {q=k; c=0; while (q>1 && q!=r && c++<60) q=pp[q]; if (q==r) {s+=m[k]; l=l" "k}} print int(s/1024) l}' || true)"
    mb="${out%% *}"
    if [ "${mb:-0}" -gt "$cap" ]; then
      # shellcheck disable=SC2086
      kill -9 ${out#* } 2>/dev/null || true
      wait "$p" 2>/dev/null || true
      echo "ship: killed at ${mb} MB (cap $cap MB)" >> "$log"
      return 137
    fi
  done
  wait "$p" || rc=$?
  return "$rc"
}

# Brings an existing local main up to origin/main by fast-forward only; never switches the checked-out branch.
sync_local_main() {
  git rev-parse --verify -q refs/heads/main >/dev/null || return 0
  local lm om
  lm="$(git rev-parse refs/heads/main)"
  om="$(git rev-parse origin/main)"
  [ "$lm" != "$om" ] || return 0
  git merge-base --is-ancestor "$lm" "$om" || die "local main ($lm) is not an ancestor of origin/main ($om); reconcile it first"
  if grep -qx 'branch refs/heads/main' <<<"$(git worktree list --porcelain)"; then
    if [ "$(git rev-parse --abbrev-ref HEAD)" = "main" ]; then
      git merge --ff-only origin/main
    else
      echo "ship: local main is checked out in another worktree; left at ${lm:0:10} (fast-forward it there)" >&2
    fi
  else
    git update-ref -m "ship: fast-forward main" refs/heads/main "$om" "$lm"
  fi
}

find_pr_json() {
  local head_br="$1"
  gh pr list --state open --base main --head "$head_br" --json number,url,state --limit 1 2>/dev/null || echo "[]"
}

case "$cmd" in
  merge-dev)
    step="args"
    branch="${1:?usage: ship.sh merge-dev <branch>}"
    step="require_clean"
    require_clean
    step="verify-branch"
    git rev-parse --verify -q "$branch^{commit}" >/dev/null || die "unknown branch '$branch'"
    step="checkout-dev"
    git checkout dev
    step="merge"
    git merge --no-ff "$branch" -m "merge: $branch into dev"
    step="push"
    git push origin dev
    echo "ship: merged $branch into dev and pushed origin/dev ($(git rev-parse --short HEAD))"
    ;;

  local-ci)
    step="args"
    id="${1:?usage: ship.sh local-ci <run-id>}"
    grep -Eqx '[0-9]+' <<<"$id" || die "'$id' is not a run id"
    [ "$(uname -s)/$(uname -m)" = Darwin/arm64 ] || die "local-ci replaces macOS arm64 jobs; run it on such a machine"
    step="read-run"
    shards="$(ci_unstarted_shards "$id")" || { failed_reported=1; exit 1; }
    [ -n "$shards" ] || { echo "ship: run $id has no unstarted macOS golden shard; nothing to run"; exit 0; }
    commit="$(ci_run_commit "$id")" || { failed_reported=1; exit 1; }
    tree="$(git rev-parse "$commit^{tree}")"
    step="prepare"
    dir="$(local_ci_dir "$id")"
    mkdir -p "$dir" "$root/tmp"
    w="$(mktemp -d "$root/tmp/local-ci.XXXXXX")"
    mkdir "$w/home" "$w/artifact"
    # what golden-osx-arm64 does in ci.yml: a clean checkout of the tested commit, its zig, the compiler that this CI run built
    git init -q "$w/repo"
    git -c core.hooksPath=/dev/null push -q "$w/repo" "$commit:refs/heads/tested"
    git -C "$w/repo" checkout -q --detach "$commit"
    gh run download "$id" -n compiler-osx-arm64 -D "$w/artifact" || die "run $id's compiler artifact is gone (kept 1 day); rerun CI"
    mkdir -p "$w/repo/tmp/bootstrap-build"
    tar -xf "$w/artifact/compiler.tar" -C "$w/repo/tmp/bootstrap-build" bayan-stage1
    base_path=/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
    clean_env=(env -i HOME="$w/home" USER="${USER:-ci}" LOGNAME="${USER:-ci}" SHELL=/bin/bash LANG=en_US.UTF-8 TMPDIR="${TMPDIR:-/tmp}" CI=true)
    zig_dir="$(cd "$w/repo" && "${clean_env[@]}" PATH="$base_path" bash scripts/ci/install-zig.sh "$w/zig" | tail -n 1)"
    [ -n "$zig_dir" ] || die "install-zig.sh named no directory"
    step="run-shards"
    failed=""
    for s in $shards; do
      f="$dir/shard-${s%/*}-of-${s#*/}"
      rm -f "$f.pass"
      echo "ship: macOS golden shard $s of ${commit:0:10}: running (log $f.log)"
      rc=0
      ( cd "$w/repo" && run_capped "${LOCAL_CI_MEM_MB:-24000}" "$f.log" "${clean_env[@]}" PATH="$zig_dir:$base_path" \
          PINNED_BAYAN_REF=HEAD BAYAN_CC_TIMEOUT_S=1800 BAYAN_TEST_TIMEOUT_MS=300000 SCRIPT_TESTS_GROUPS=fast BAYAN_RESULT_CACHE=off \
          BAYAN_EXE="$w/repo/tmp/bootstrap-build/bayan-stage1" bash scripts/test.sh --only golden --shard "$s" ) || rc=$?
      # the tests must not have changed what they tested
      if [ "$rc" -eq 0 ] && shard_log_passed "$f.log" "$s" && [ "$(git -C "$w/repo" rev-parse 'HEAD^{tree}')" = "$tree" ] \
        && [ -z "$(git -C "$w/repo" status --porcelain --untracked-files=no)" ]; then
        printf 'run=%s shard=%s tree=%s log=%s\n' "$id" "$s" "$tree" "$(sha256_of "$f.log")" > "$f.pass"
        echo "ship: shard $s PASS"
      else
        failed="$failed $s"
        echo "ship: shard $s FAIL (exit $rc)" >&2
      fi
    done
    [ -z "$failed" ] || die "local shards failed:$failed (scratch kept: $w)"
    rm -rf "$w"
    echo "next: 'bash scripts/release/ship.sh cut <X.Y.Z>' or 'merge-release <X.Y.Z>' now accepts run $id"
    ;;

  cut)
    step="args"
    v="${1:?usage: ship.sh cut <X.Y.Z> [--preflight] [--require-dev-gates]}"
    shift
    require_semver "$v"
    run_preflight=0
    require_dev_gates=0
    while [ $# -gt 0 ]; do
      case "$1" in
        --preflight) run_preflight=1 ;;
        --require-dev-gates) require_dev_gates=1 ;;
        *) die "unknown option '$1'" ;;
      esac
      shift
    done
    step="require_clean"
    require_clean
    step="verify-dev"
    git rev-parse --verify -q "dev^{commit}" >/dev/null || die "branch 'dev' not found"
    start_b="$(git rev-parse --abbrev-ref HEAD)"
    dev_sha="$(git rev-parse "dev^{commit}")"
    local_shards=""
    run_id=""
    if [ "$require_dev_gates" -eq 1 ]; then
      step="release-gates"
      short="$(git rev-parse --short "$dev_sha")"
      for spec in "release.yml:--event workflow_dispatch:release.yml dry run" "ci.yml::ci.yml run"; do
        wf="${spec%%:*}"; rest="${spec#*:}"; ev="${rest%%:*}"; label="${rest#*:}"
        # shellcheck disable=SC2086
        runs="$(gh run list --workflow "$wf" --branch dev $ev --limit 30 --json databaseId,headSha,conclusion,url 2>/dev/null || true)"
        green="$(printf '%s' "$runs" | jq -r --arg s "$dev_sha" '[.[]? | select(.headSha == $s and .conclusion == "success")] | length' 2>/dev/null || echo 0)"
        [ "${green:-0}" -eq 0 ] || continue
        run_id=""
        # only the newest run counts: an older one must not hide a later failure
        [ "$wf" != ci.yml ] || run_id="$(printf '%s' "$runs" | jq -r --arg s "$dev_sha" '[.[]? | select(.headSha == $s)][0].databaseId // ""' 2>/dev/null || true)"
        [ -n "$run_id" ] || die "no green $label of dev $short: run 'bash scripts/release/ship.sh gates $v' and wait for it"
        echo "ship: no green $label of dev $short; checking run $run_id for local shards"
        local_shards="$(local_ci_accept "$run_id")" || { failed_reported=1; exit 1; }
        local_shards="$(tr '\n' ' ' <<<"$local_shards" | sed 's/ *$//')"
        echo "ship: ci.yml run $run_id accepted; macOS golden shards passed locally: $local_shards"
      done
    else
      echo "ship: skipping dev gate check (release/$v -> main PR is the single verification gate; pass --require-dev-gates to enforce)"
    fi
    step="cut-check"
    git checkout -q "$dev_sha"
    cut_start_branch="$start_b"
    cut_rollback=1
    bash scripts/release/cut.sh --check "$v"
    git checkout -q "$start_b"
    cut_rollback=0

    step="create-branch"
    ! git rev-parse --verify -q "refs/heads/release/$v" >/dev/null || die "branch release/$v already exists; finish it or delete it first"
    cut_branch="release/$v"
    cut_start_sha="$dev_sha"
    cut_rollback=1
    git checkout -b "release/$v" dev
    step="cut"
    bash scripts/release/cut.sh "$v"
    step="regen-bootstrap"
    bash scripts/dev.sh regen-bootstrap
    step="docs-check"
    bash scripts/docs/check.sh
    step="bootstrap-check"
    bash scripts/ci/bootstrap-check.sh
    if [ "$run_preflight" -eq 1 ]; then
      step="preflight"
      bash scripts/release/preflight.sh --host "${PREFLIGHT_HOSTS:-bt01}"
    else
      echo "ship: skipping remote preflight (release/$v -> main PR is the single verification gate; pass --preflight to run preflight.sh)"
    fi
    step="commit"
    msg="chore(release): $v"
    [ -z "$local_shards" ] || msg="$msg

ci.yml run $run_id: GitHub had no macOS runner for golden shards $local_shards; they passed in a local run (ship.sh local-ci)."
    split_commits "$v" "$msg"
    cut_rollback=0
    echo "ship: release/$v cut and verified at $(git rev-parse --short HEAD)"
    echo "next: bash scripts/release/ship.sh dry-run $v"
    ;;

  gates)
    step="args"
    v="${1:?usage: ship.sh gates <X.Y.Z> [--rc N]}"
    shift
    require_semver "$v"
    rcn=1
    while [ $# -gt 0 ]; do
      case "$1" in
        --rc) rcn="${2:?--rc requires a number}"; shift ;;
        *) die "unknown option '$1'" ;;
      esac
      shift
    done
    step="verify-dev"
    git fetch -q origin dev
    [ "$(git rev-parse "dev^{commit}")" = "$(git rev-parse "origin/dev^{commit}")" ] \
      || die "local dev differs from origin/dev; push or pull so the gates run on the commit you will cut"
    short="$(git rev-parse --short dev)"
    step="dispatch"
    gh workflow run release.yml --ref dev -f dry_run=true -f "version=$v-rc.$rcn"
    gh workflow run ci.yml --ref dev
    step="run-urls"
    for wf in release.yml ci.yml; do
      url=""
      for _ in 1 2 3 4 5 6 7 8 9 10; do
        url="$(gh run list --workflow "$wf" --branch dev --event workflow_dispatch --limit 1 --json url --jq '.[0].url // ""' 2>/dev/null || true)"
        [ -z "$url" ] || break
        sleep 2
      done
      echo "ship: $wf run: ${url:-(not listed yet: gh run list --workflow $wf --branch dev)}"
    done
    echo "next: once both runs are green on $short, run: bash scripts/release/ship.sh cut $v"
    ;;

  preview)
    step="args"
    v="${1:?usage: ship.sh preview <X.Y.Z>}"
    require_semver "$v"
    step="require_clean"
    require_clean
    step="verify-release-branch"
    git rev-parse --verify -q "release/$v^{commit}" >/dev/null || die "branch release/$v not found; run 'ship.sh cut $v' first"
    [ "$(git rev-parse --abbrev-ref HEAD)" = "release/$v" ] || die "check out release/$v first (the gates run on the working tree)"
    step="check-authors"
    bash scripts/ci/check-authors.sh "release/$v"
    step="docs-check"
    bash scripts/docs/check.sh
    step="check-tag"
    tag_ver="$(git show "release/$v:VERSION" | tr -d '[:space:]')"
    bash scripts/release/package.sh check-tag "v$tag_ver"
    step="fetch-main"
    git fetch -q origin main
    step="golden-commit-check"
    bash scripts/ci/golden-commit-check.sh "origin/main..release/$v"
    step="bootstrap-fresh"
    bash scripts/ci/bootstrap-fresh.sh origin/main "release/$v"
    step="push-release-branch"
    git push -u origin "release/$v"
    step="dispatch"
    gh workflow run ci.yml --ref "release/$v"
    gh workflow run release.yml --ref "release/$v" -f dry_run=true -f "version=$v-rc.1"
    step="run-urls"
    for wf in ci.yml release.yml; do
      url=""
      for _ in 1 2 3 4 5 6 7 8 9 10; do
        url="$(gh run list --workflow "$wf" --branch "release/$v" --event workflow_dispatch --limit 1 --json url --jq '.[0].url // ""' 2>/dev/null || true)"
        [ -z "$url" ] || break
        sleep 2
      done
      echo "ship: $wf run: ${url:-(not listed yet: gh run list --workflow $wf --branch release/$v)}"
    done
    echo "next: once both runs are green, run: bash scripts/release/ship.sh dry-run $v"
    ;;

  dry-run)
    step="args"
    v="${1:?usage: ship.sh dry-run <X.Y.Z> [--dispatch] [--rc N]}"
    shift
    require_semver "$v"
    rc=1
    dispatch=0
    while [ $# -gt 0 ]; do
      case "$1" in
        --dispatch) dispatch=1 ;;
        --rc) rc="${2:?--rc requires a number}"; dispatch=1; shift ;;
        *) die "unknown option '$1'" ;;
      esac
      shift
    done
    step="require_clean"
    require_clean
    step="verify-release-branch"
    git rev-parse --verify -q "release/$v^{commit}" >/dev/null || die "branch release/$v not found; run 'ship.sh cut $v' first"
    ver_on_br="$(git show "release/$v:VERSION" 2>/dev/null | tr -d '[:space:]' || true)"
    [ "$ver_on_br" = "$v" ] || die "release/$v VERSION is '$ver_on_br', expected '$v'"
    rel_commit="$(git log "dev..release/$v" --format='%s' | grep -Fx "chore(release): $v" | sed -n 1p || true)"
    [ -n "$rel_commit" ] || die "release/$v has no commit 'chore(release): $v' beyond dev"

    # The PR's range-checks job runs these two over main..release; dev CI never does, so run them here first
    # (PR #25 failed on them on 2026-12-19 after dev CI was green).
    step="range-checks"
    git fetch -q origin main
    bash scripts/ci/golden-commit-check.sh "origin/main..release/$v" | grep -v ': allowed by ' \
      || die "golden-commit-check refuses origin/main..release/$v (the PR's range-checks job would fail)"
    bash scripts/ci/bootstrap-fresh.sh origin/main "release/$v" \
      || die "bootstrap-fresh refuses origin/main..release/$v (the PR's range-checks job would fail)"

    step="push-release-branch"
    git push -u origin "release/$v"
    step="ensure-pr"
    pr_url="$(gh pr list --state open --base main --head "release/$v" --json url --jq '.[0].url // ""' 2>/dev/null || true)"
    if [ -z "$pr_url" ]; then
      pr_url="$(gh pr create --base main --head "release/$v" --title "release: $v" --body "Release $v dry run.")"
    fi
    echo "ship: PR for release/$v -> main: $pr_url"
    if [ "$dispatch" -eq 1 ]; then
      step="dispatch"
      gh workflow run release.yml --ref "release/$v" -f dry_run=true -f "version=$v-rc.$rc"
      echo "ship: dispatched release.yml dry_run=true for $v-rc.$rc on release/$v"
    fi
    echo "next: once PR checks are green, run: bash scripts/release/ship.sh merge-release $v"
    ;;

  merge-release)
    step="args"
    v="${1:?usage: ship.sh merge-release <X.Y.Z> [--pr N]}"
    shift
    require_semver "$v"
    pr_num=""
    while [ $# -gt 0 ]; do
      case "$1" in
        --pr) pr_num="${2:?--pr requires a number}"; shift ;;
        *) die "unknown option '$1'" ;;
      esac
      shift
    done
    if [ -n "$pr_num" ]; then
      grep -Eqx '[0-9]+' <<<"$pr_num" || die "--pr '$pr_num' is not a number"
    fi
    step="require_clean"
    require_clean
    step="find-pr"
    if [ -n "$pr_num" ]; then
      found="$(gh pr list --state open --base main --json number --limit 200 --jq ".[] | select(.number == $pr_num) | .number" 2>/dev/null || true)"
      [ -n "$found" ] || die "PR #$pr_num is not an open PR into main"
    else
      tried=""
      for head_br in "release/$v" "chore/release-$v"; do
        tried="${tried:+$tried, }$head_br"
        pr_num="$(gh pr list --state open --base main --head "$head_br" --json number --jq '.[0].number // ""' 2>/dev/null || true)"
        [ -z "$pr_num" ] || break
      done
      [ -n "$pr_num" ] || die "no open PR into main with head $tried; name one with --pr N"
    fi
    step="check-pr-status"
    st_expr='(if (.conclusion // "") != "" then .conclusion elif (.state // "") != "" then .state elif (.status // "") != "" then .status else "PENDING" end)'
    rollup="$(gh pr view "$pr_num" --json statusCheckRollup --jq '.statusCheckRollup // []')"
    [ "$(printf '%s' "$rollup" | jq 'length')" -gt 0 ] || die "PR #$pr_num has no status checks yet"
    bad_checks="$(printf '%s' "$rollup" | jq -r '
      .[] |
      '"$st_expr"' as $st |
      select($st != "SUCCESS" and $st != "NEUTRAL" and $st != "SKIPPED") |
      "\(.name // .context // "check"): \($st)"
    ')"
    if [ -n "$bad_checks" ]; then
      # anything but a canceled macOS golden shard is final
      if grep -Evq '^osx-arm64 golden [0-9]+/[0-9]+: CANCELLED$' <<<"$bad_checks"; then
        die "PR #$pr_num has non-green checks:
$bad_checks"
      fi
      step="local-shards"
      pr_head="$(gh pr view "$pr_num" --json headRefOid --jq .headRefOid)"
      run_id="$(gh run list --workflow ci.yml --event pull_request --commit "$pr_head" --limit 1 --json databaseId --jq '.[0].databaseId // ""')"
      [ -n "$run_id" ] || die "PR #$pr_num has non-green checks and no ci.yml run of its head:
$bad_checks"
      local_shards="$(local_ci_accept "$run_id")" || { failed_reported=1; exit 1; }
      [ "$(sed -E 's/^osx-arm64 golden (.*): CANCELLED$/\1/' <<<"$bad_checks" | sort -u)" = "$(sort -u <<<"$local_shards")" ] \
        || die "PR #$pr_num's canceled checks are not those of ci.yml run $run_id:
$bad_checks"
      echo "ship: ci.yml run $run_id accepted; macOS golden shards passed locally: $(tr '\n' ' ' <<<"$local_shards")"
      step="merge-pr"
      gh pr merge "$pr_num" --merge --match-head-commit "$pr_head"
    else
      step="merge-pr"
      gh pr merge "$pr_num" --merge
    fi
    step="update-local-main"
    git fetch origin main
    sync_local_main
    echo "ship: merged PR #$pr_num into main ($(git rev-parse --short origin/main))"
    echo "next: bash scripts/release/ship.sh tag $v"
    ;;

  tag)
    step="args"
    v="${1:?usage: ship.sh tag <X.Y.Z>}"
    require_semver "$v"
    step="require_clean"
    require_clean
    step="verify-main"
    git fetch origin main
    main_sha="$(git rev-parse origin/main)"
    sync_local_main
    step="verify-version"
    ver_file="$(git show origin/main:VERSION | tr -d '[:space:]')"
    [ "$ver_file" = "$v" ] || die "VERSION on origin/main is '$ver_file', expected '$v'"
    step="verify-tag-absent"
    if git rev-parse --verify -q "refs/tags/v$v" >/dev/null; then
      die "tag v$v already exists locally"
    fi
    if [ -n "$(git ls-remote --tags origin "refs/tags/v$v" 2>/dev/null)" ]; then
      die "tag v$v already exists on origin"
    fi

    step="verify-dry-run"
    target_tree="$(git rev-parse 'origin/main^{tree}')"
    runs_json="$(gh run list --workflow release.yml --json databaseId,headSha,conclusion,event,url --limit 30)"
    matched_run=""
    while IFS=$'\t' read -r run_id head_sha conclusion event run_url; do
      [ -n "$run_id" ] || continue
      [ "$conclusion" = "success" ] || continue
      case "$event" in pull_request|workflow_dispatch) ;; *) continue ;; esac
      if ! git cat-file -e "$head_sha^{commit}" 2>/dev/null; then
        git fetch -q origin "$head_sha" 2>/dev/null || continue
      fi
      run_tree="$(git rev-parse "$head_sha^{tree}" 2>/dev/null || true)"
      if [ "$run_tree" = "$target_tree" ]; then
        matched_run="run #$run_id ($event, sha ${head_sha:0:10}${run_url:+, $run_url})"
        break
      fi
    done < <(printf '%s' "$runs_json" | jq -r '.[] | [.databaseId, .headSha, (.conclusion // ""), (.event // ""), (.url // "")] | @tsv')
    [ -n "$matched_run" ] || die "no successful release.yml dry run (pull_request or workflow_dispatch) found matching tree $target_tree; run one on main: gh workflow run release.yml --ref main -f dry_run=true -f version=$v-rc.N"
    echo "ship: trusted dry run: $matched_run"

    step="create-push-tag"
    git tag "v$v" "$main_sha"
    git push origin "v$v"
    echo "ship: pushed tag v$v at ${main_sha:0:10}"
    gh run list --workflow pages.yml --limit 1 || true
    echo "next: bash scripts/release/ship.sh pdfs $v && bash scripts/release/ship.sh next-dev <next-X.Y.Z>"
    ;;

  pdfs)
    step="args"
    v="${1:?usage: ship.sh pdfs <X.Y.Z>}"
    require_semver "$v"
    step="docs-pdf"
    bash scripts/release/docs-pdf.sh
    ls -lh "dist/bayan-manifesto-$v.pdf" "dist/bayan-book-$v.pdf" 2>/dev/null || true
    ;;

  next-dev)
    step="args"
    v="${1:?usage: ship.sh next-dev <X.Y.Z>}"
    require_semver "$v"
    step="require_clean"
    require_clean
    step="verify-prev-tagged"
    git fetch origin main --tags
    prev_ver="$(git show origin/main:VERSION 2>/dev/null | tr -d '[:space:]' || true)"
    [ -n "$prev_ver" ] || die "could not read VERSION from origin/main"
    remote_main="$(git rev-parse origin/main)"
    tag_commit="$(git rev-parse --verify -q "refs/tags/v$prev_ver^{commit}" 2>/dev/null || true)"
    [ -n "$tag_commit" ] || die "tag v$prev_ver does not exist locally after fetch"
    [ "$tag_commit" = "$remote_main" ] || die "tag v$prev_ver ($tag_commit) does not point to origin/main ($remote_main)"
    if [ -z "$(git ls-remote --tags origin "refs/tags/v$prev_ver" 2>/dev/null)" ]; then
      die "tag v$prev_ver does not exist on origin"
    fi

    step="checkout-dev"
    [ "$(git rev-parse --abbrev-ref HEAD)" = "dev" ] || git checkout dev
    git fetch origin dev
    step="merge-main"
    if ! git merge --no-ff origin/main -m "merge: release into dev before $v-dev"; then
      git merge --abort 2>/dev/null || true
      die "merging origin/main into dev conflicts; merge aborted. Resolve it by hand (git merge origin/main), then rerun"
    fi
    step="next-dev"
    bash scripts/release/next-dev.sh "$v"
    step="docs-check"
    bash scripts/docs/check.sh
    step="split-commits"
    # three commits, so scripts/ci/golden-commit-check.sh (pre-push) accepts them: golden-update commits hold only expected files
    split_commits "$v-dev" "chore: start $v-dev"
    step="regen-bootstrap"
    regen_host="${PRE_PUSH_HOST:-}"
    if [ -z "$regen_host" ]; then
      regen_host="$(git config --get bayan.prepushHost 2>/dev/null || true)"
    fi
    if [ -n "$regen_host" ] && [ "$regen_host" != "local" ]; then
      # deliberate commit on dev, as in the local branch below: the pre-commit hook refuses it without the variable
      GIT_ALLOW_PROTECTED=1 bash scripts/hosts/run.sh --host "$regen_host" --worktree "$root" --commit "chore(bootstrap): regenerate for $v-dev" regen
    else
      base_short="$(git rev-parse --short=9 HEAD)"
      bash scripts/dev.sh regen-bootstrap
      git add -A -- bootstrap/
      if git diff --cached --quiet; then
        # a regeneration with no diff: the trailer tells scripts/ci/bootstrap-fresh.sh it ran (as land.sh does)
        GIT_ALLOW_PROTECTED=1 git commit -q --allow-empty -m "chore(bootstrap): regenerate for $v-dev, C unchanged" -m "Bootstrap-unchanged: $base_short"
      else
        GIT_ALLOW_PROTECTED=1 git commit -q -m "chore(bootstrap): regenerate for $v-dev"
      fi
    fi
    [ -z "$(git status --porcelain)" ] || die "regeneration left the tree dirty: $(git status --porcelain | head -n 5)"
    step="bootstrap-check"
    bash scripts/ci/bootstrap-check.sh
    step="freeze-check"
    bash scripts/ci/freeze-check.sh HEAD || die "freeze-check refused HEAD; fix tests/cases/FREEZE.tsv"
    step="golden-commit-check"
    bash scripts/ci/golden-commit-check.sh origin/dev..HEAD origin/dev origin/main
    step="push"
    git push origin dev
    echo "ship: dev is now at $v-dev ($(git rev-parse --short HEAD)) and pushed"
    ;;

  status)
    step="status"
    ver="$(tr -d '[:space:]' < VERSION)"
    rel_ver="${ver%-dev}"
    echo "branch:   $(git rev-parse --abbrev-ref HEAD) ($(git rev-parse --short HEAD))"
    echo "VERSION:  $ver"
    echo "last tag: $(git tag --list 'v*' --sort=-v:refname | head -n 1)"
    if git rev-parse --verify -q "release/$rel_ver^{commit}" >/dev/null; then
      echo "release/$rel_ver: exists ($(git rev-parse --short "release/$rel_ver"))"
    else
      echo "release/$rel_ver: missing"
    fi
    if git rev-parse --verify -q "refs/tags/v$rel_ver" >/dev/null; then
      echo "tag v$rel_ver: exists"
    else
      echo "tag v$rel_ver: missing"
    fi
    pr_info="$(gh pr list --state all --base main --head "release/$rel_ver" --json number,state,url,statusCheckRollup --limit 1 2>/dev/null || echo "[]")"
    pr_line="$(printf '%s' "$pr_info" | jq -r '
      if length == 0 then "none"
      else .[0] as $p |
        ($p.statusCheckRollup // []) as $c |
        ($c | length) as $tot |
        ([$c[] | select((if (.conclusion // "") != "" then .conclusion elif (.state // "") != "" then .state elif (.status // "") != "" then .status else "PENDING" end) as $st | $st == "SUCCESS" or $st == "NEUTRAL" or $st == "SKIPPED")] | length) as $ok |
        "#\($p.number) (\($p.state)) \($p.url) [checks: \($ok)/\($tot) green]"
      end
    ' 2>/dev/null || echo "unavailable")"
    echo "PR release/$rel_ver -> main: $pr_line"
    gh run list --limit 5 || true
    ;;

  help|-h|--help)
    sed -n '2,26p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    ;;

  *)
    die "unknown command '$cmd' (run 'bash scripts/release/ship.sh help')"
    ;;
esac
