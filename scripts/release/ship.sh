#!/usr/bin/env bash
# Deterministic, parameterized Bayān release & branch shipping CLI.
# Usage: bash scripts/release/ship.sh <command> [args...]
#
# Commands:
#   merge-dev <branch>                      Clean --no-ff merge of <branch> into dev and push origin/dev
#   gates <X.Y.Z> [--rc N]                  Dispatch the release-only CI gates (release.yml dry run <X.Y.Z>-rc.N, ci.yml) on dev; needs dev == origin/dev
#   cut <X.Y.Z>                             Needs green gates (release.yml dry run + ci.yml) on dev's exact commit. Verify prereqs, cut release/<X.Y.Z> from dev, regen bootstrap, run checks, commit as 3 (release, expected output, bootstrap)
#   preview <X.Y.Z>                         Run the local fast CI gates on release/<X.Y.Z> (checked out), push it (no PR), dispatch ci.yml and a release.yml dry run, print the run URLs
#   dry-run <X.Y.Z> [--dispatch] [--rc N]   Push release/<X.Y.Z> and open/reuse PR into main (optional workflow dispatch)
#   merge-release <X.Y.Z> [--pr N]          Verify PR checks are green, merge the PR into main (head release/<X.Y.Z>, else chore/release-<X.Y.Z>, or --pr N), fast-forward local main if it is not checked out elsewhere
#   tag <X.Y.Z>                             Verify green dry-run tree & create/push lightweight tag v<X.Y.Z> on origin/main (works from any checkout;
#                                           lightweight, so GitHub shows the merge commit's Verified badge, as v0.5.5 did)
#   pdfs <X.Y.Z>                            Build manifesto and book PDFs into dist/
#   next-dev <X.Y.Z>                        Verify previous release is tagged, merge origin/main to dev, bump to <X.Y.Z>-dev, push as 3 commits (start, expected output, bootstrap)
#   status                                  Show branch, VERSION, release branch/PR/checks, tag status, and recent runs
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

  cut)
    step="args"
    v="${1:?usage: ship.sh cut <X.Y.Z>}"
    require_semver "$v"
    step="require_clean"
    require_clean
    step="verify-dev"
    git rev-parse --verify -q "dev^{commit}" >/dev/null || die "branch 'dev' not found"
    start_b="$(git rev-parse --abbrev-ref HEAD)"
    dev_sha="$(git rev-parse "dev^{commit}")"
    step="release-gates"
    short="$(git rev-parse --short "$dev_sha")"
    for spec in "release.yml:--event workflow_dispatch:release.yml dry run" "ci.yml::ci.yml run"; do
      wf="${spec%%:*}"; rest="${spec#*:}"; ev="${rest%%:*}"; label="${rest#*:}"
      # shellcheck disable=SC2086
      runs="$(gh run list --workflow "$wf" --branch dev $ev --limit 30 --json headSha,conclusion,url 2>/dev/null || true)"
      green="$(printf '%s' "$runs" | jq -r --arg s "$dev_sha" '[.[]? | select(.headSha == $s and .conclusion == "success")] | length' 2>/dev/null || echo 0)"
      [ "${green:-0}" -gt 0 ] || die "no green $label of dev $short: run 'bash scripts/release/ship.sh gates $v' and wait for it"
    done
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
    step="preflight"
    bash scripts/release/preflight.sh --host "${PREFLIGHT_HOSTS:-bt01}"
    step="commit"
    split_commits "$v" "chore(release): $v"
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
    [ -z "$bad_checks" ] || die "PR #$pr_num has non-green checks:
$bad_checks"
    step="merge-pr"
    gh pr merge "$pr_num" --merge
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
      bash scripts/hosts/run.sh --host "$regen_host" --worktree "$root" --commit "chore(bootstrap): regenerate for $v-dev" regen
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
    sed -n '2,14p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    ;;

  *)
    die "unknown command '$cmd' (run 'bash scripts/release/ship.sh help')"
    ;;
esac
