#!/usr/bin/env bash
# Deterministic, parameterized Bayān release & branch shipping CLI.
# Usage: bash scripts/release/ship.sh <command> [args...]
#
# Commands:
#   merge-dev <branch>              Clean --no-ff merge of <branch> into dev and push origin/dev
#   cut <X.Y.Z>                     Cut release X.Y.Z on release/<X.Y.Z>, regen bootstrap, run checks & commit
#   dry-run <X.Y.Z> [--rc N]        Merge release/<X.Y.Z> into main, push, dispatch release.yml (dry_run=true)
#   tag <X.Y.Z>                     Create & push annotated tag v<X.Y.Z> on main, check workflow & Pages
#   pdfs <X.Y.Z>                    Build manifesto and book PDFs into dist/
#   next-dev <X.Y.Z>                Merge main back to dev, bump to <X.Y.Z>-dev, regen bootstrap, commit & push
#   status                          Show branch, VERSION, latest tag, and latest CI/release runs
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"

die() { echo "ship: $*" >&2; exit 1; }
require_clean() {
  [ -z "$(git status --porcelain)" ] || die "working tree is dirty; commit or stash changes first"
}
require_semver() {
  grep -Eqx '[0-9]+\.[0-9]+\.[0-9]+' <<<"$1" || die "'$1' is not X.Y.Z"
}

cmd="${1:-help}"
shift || true

case "$cmd" in
  merge-dev)
    branch="${1:?usage: ship.sh merge-dev <branch>}"
    require_clean
    git rev-parse --verify -q "$branch^{commit}" >/dev/null || die "unknown branch '$branch'"
    git checkout dev
    git merge --no-ff "$branch" -m "merge: $branch into dev"
    git push origin dev
    echo "ship: merged $branch into dev and pushed origin/dev ($(git rev-parse --short HEAD))"
    ;;

  cut)
    v="${1:?usage: ship.sh cut <X.Y.Z>}"
    require_semver "$v"
    require_clean
    git checkout -B "release/$v" dev
    bash scripts/release/cut.sh "$v"
    bash scripts/dev.sh regen-bootstrap
    bash scripts/docs/check.sh
    bash scripts/ci/bootstrap-check.sh
    bash scripts/release/preflight.sh
    git add -A
    git commit -m "chore(release): $v"
    echo "ship: release/$v cut and verified at $(git rev-parse --short HEAD)"
    echo "next: bash scripts/release/ship.sh dry-run $v"
    ;;

  dry-run)
    v="${1:?usage: ship.sh dry-run <X.Y.Z> [--rc N]}"
    shift
    require_semver "$v"
    rc=1
    while [ $# -gt 0 ]; do
      case "$1" in
        --rc) rc="${2:?--rc requires a number}"; shift ;;
        *) die "unknown option '$1'" ;;
      esac
      shift
    done
    require_clean
    git rev-parse --verify -q "release/$v^{commit}" >/dev/null || die "branch release/$v not found; run 'ship.sh cut $v' first"
    git checkout main
    git merge --no-ff "release/$v" -m "release: $v"
    git push origin main
    gh workflow run release.yml --ref main -f dry_run=true -f "version=$v-rc.$rc"
    echo "ship: dispatched release.yml dry_run=true for $v-rc.$rc on main ($(git rev-parse --short HEAD))"
    echo "next: once green, run: bash scripts/release/ship.sh tag $v"
    ;;

  tag)
    v="${1:?usage: ship.sh tag <X.Y.Z>}"
    require_semver "$v"
    require_clean
    cur_branch="$(git rev-parse --abbrev-ref HEAD)"
    [ "$cur_branch" = "main" ] || die "must be on 'main' to tag (currently on '$cur_branch')"
    ver_file="$(tr -d '[:space:]' < VERSION)"
    [ "$ver_file" = "$v" ] || die "VERSION is '$ver_file', expected '$v'"
    git tag -a "v$v" -m "Bayān $v"
    git push origin "v$v"
    echo "ship: pushed tag v$v at $(git rev-parse --short HEAD)"
    gh run list --workflow pages.yml --limit 1 || true
    echo "next: bash scripts/release/ship.sh pdfs $v && bash scripts/release/ship.sh next-dev <next-X.Y.Z>"
    ;;

  pdfs)
    v="${1:?usage: ship.sh pdfs <X.Y.Z>}"
    require_semver "$v"
    bash scripts/release/docs-pdf.sh
    ls -lh "dist/bayan-manifesto-$v.pdf" "dist/bayan-book-$v.pdf" 2>/dev/null || true
    ;;

  next-dev)
    v="${1:?usage: ship.sh next-dev <X.Y.Z>}"
    require_semver "$v"
    require_clean
    git checkout dev
    git merge --no-ff main -m "merge: release into dev before $v-dev"
    bash scripts/release/next-dev.sh "$v"
    bash scripts/dev.sh regen-bootstrap
    bash scripts/docs/check.sh
    bash scripts/ci/bootstrap-check.sh
    git add -A
    GIT_ALLOW_PROTECTED=1 git commit -m "chore: start $v-dev"
    git push origin dev
    echo "ship: dev is now at $v-dev ($(git rev-parse --short HEAD)) and pushed"
    ;;

  status)
    echo "branch:  $(git rev-parse --abbrev-ref HEAD) ($(git rev-parse --short HEAD))"
    echo "VERSION: $(tr -d '[:space:]' < VERSION)"
    echo "last tag: $(git tag --list 'v*' --sort=-v:refname | head -n 1)"
    gh run list --limit 5 || true
    ;;

  help|-h|--help)
    sed -n '2,12p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    ;;

  *)
    die "unknown command '$cmd' (run 'bash scripts/release/ship.sh help')"
    ;;
esac
