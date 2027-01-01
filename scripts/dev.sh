#!/usr/bin/env bash
# Ergonomic developer & AI-agent entrypoint for Bayān.
# Usage: bash scripts/dev.sh <command> [args...]
#   doctor            Check pinned zig, C compiler, branch, and cache health
#   build             Build stage-1 compiler via scripts/bootstrap-build.sh --cache
#   test <selector>   Run targeted golden cases (e.g. run/map-clear, diag/, emit/)
#   leaks <file.byn>  Compile a single .byn program and run macOS leaks or Linux LSan
#   regen-bootstrap   Sync bootstrap/bayan-rt.{c,h} and regenerate bootstrap/bayan.c
#   check             Run bootstrap-check.sh and docs/check.sh
#   worktrees         List worktrees with ahead/behind counts relative to dev
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

cmd="${1:-help}"
shift || true

stage1_bin() {
  local s1="$root/tmp/bootstrap-build/bayan-stage1"
  local exe=""
  case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) exe=.exe ;; esac
  s1="${s1}${exe}"
  mkdir -p "$root/tmp/bootstrap-build"

  # Fast path 1: clean tree hit in unified cross-worktree stage1-cache (~0.6s, Spec 039 R13).
  local sc="$root/scripts/stage1-cache.sh"
  local ckey=""
  ckey="$(bash "$sc" key 2>/dev/null)" || ckey=""
  if [ -n "$ckey" ] && bash "$sc" get "$ckey" "$s1"; then
    echo "$s1"
    return 0
  fi

  # Fast path 2: bootstrap/ is clean, src/ changed -> reuse cached stage 0 via pinned-bayan.sh (~48s vs ~115s;
  # with BAYAN_SPLIT_C=1 default for dirty dev builds, per-module .o reuse cuts single-module edits to ~13s).
  if [ -z "$(git status --porcelain -- bootstrap 2>/dev/null)" ] && [ -x "$root/scripts/pinned-bayan.sh" ]; then
    bash "$root/scripts/hosts/env-check.sh" --zig >&2
    local s0
    s0="$(PINNED_BAYAN_REF=HEAD bash "$root/scripts/pinned-bayan.sh")"
    if BAYAN_SPLIT_C="${BAYAN_SPLIT_C:-1}" "$s0" build --mode safe --package src -o "$s1" "$root/src/driver" >"$root/tmp/bootstrap-build/stage1.log" 2>&1; then
      [ -z "$ckey" ] || bash "$sc" put "$ckey" "$s1"
      echo "$s1"
      return 0
    fi
    tail -n 30 "$root/tmp/bootstrap-build/stage1.log" >&2
    return 1
  fi

  # Full path: bootstrap/ itself changed -> full two-stage bootstrap build.
  bash "$root/scripts/bootstrap-build.sh" --cache
}

case "$cmd" in
  doctor)
    echo "repo:   $root"
    echo "branch: $(git rev-parse --abbrev-ref HEAD) ($(git rev-parse --short HEAD))"
    bash "$root/scripts/hosts/env-check.sh" --zig --cc
    cdir="$(bash "$root/scripts/stage1-cache.sh" dir)"
    if [ -d "$cdir" ]; then
      echo "cache:  $(find "$cdir" -maxdepth 1 -mindepth 1 -type d ! -name '.*' | wc -l | tr -d ' ') stage-1 entry(s) ($cdir)"
    else
      echo "cache:  cold (run: bash scripts/dev.sh build)"
    fi
    ;;

  build)
    s1="$(stage1_bin)"
    echo "stage1: $s1"
    ;;

  test)
    [ $# -ge 1 ] || { echo "usage: bash scripts/dev.sh test <selector> [more selectors...]" >&2; exit 2; }
    s1="$(stage1_bin)"
    args=()
    for sel in "$@"; do args+=(--only "$sel"); done
    BAYAN_EXE="$s1" "$s1" test tests/cases "${args[@]}" --jobs 8
    ;;

  leaks)
    src="${1:?usage: bash scripts/dev.sh leaks <file.byn>}"
    [ -f "$src" ] || { echo "dev.sh leaks: file not found: $src" >&2; exit 2; }
    s1="$(stage1_bin)"
    tmpd="$(mktemp -d "$root/tmp/dev-leaks.XXXXXX")"
    trap 'rm -rf "$tmpd"' EXIT
    cp "$src" "$tmpd/main.byn"
    case "$(uname -s)" in
      Darwin)
        "$s1" build "$tmpd/main.byn" -o "$tmpd/prog"
        leaks -quiet --atExit -- "$tmpd/prog"
        ;;
      Linux)
        "$s1" build --emit-c --mode safe "$tmpd/main.byn" > "$tmpd/prog.c"
        cc -std=c11 -O1 -g -fsanitize=address,leak -DBYN_NDEBUG -fwrapv -ffp-contract=off \
          "$tmpd/prog.c" "$root/runtime/bayan-rt.c" -I"$root/runtime" -lm -lpthread -o "$tmpd/prog"
        ASAN_OPTIONS=detect_leaks=1 "$tmpd/prog"
        ;;
      *)
        echo "dev.sh leaks: unsupported OS $(uname -s); use Linux LSan or macOS leaks" >&2
        exit 2
        ;;
    esac
    ;;

  regen-bootstrap)
    if [ -f "$root/scripts/selfhost/gen-driver-files.sh" ]; then
      bash "$root/scripts/selfhost/gen-driver-files.sh" --write
    fi
    s1="$(stage1_bin)"
    cp "$root/runtime/bayan-rt.c" "$root/bootstrap/bayan-rt.c"
    cp "$root/runtime/bayan-rt.h" "$root/bootstrap/bayan-rt.h"
    "$s1" build --emit-c --mode safe --package src src/driver > "$root/bootstrap/bayan.c"
    echo "regenerated bootstrap/bayan.c ($(wc -l < "$root/bootstrap/bayan.c" | tr -d ' ') lines)"
    ;;

  check)
    bash "$root/scripts/ci/bootstrap-check.sh"
    bash "$root/scripts/docs/check.sh"
    ;;

  worktrees)
    git worktree list --porcelain | awk '
      /^worktree / { wt=$2 }
      /^HEAD / { head=$2 }
      /^branch / { br=$2; sub("^refs/heads/", "", br) }
      /^detached/ { br="(detached)" }
      /^$/ { print wt "\t" br "\t" head; wt=""; br=""; head="" }
      END { if (wt != "") print wt "\t" br "\t" head }
    ' | while IFS=$'\t' read -r wt br head; do
      ahead=$(git rev-list --count dev.."$head" 2>/dev/null || echo "?")
      behind=$(git rev-list --count "$head"..dev 2>/dev/null || echo "?")
      printf "%-58s  %-30s  +%s/-%s vs dev\n" "$wt" "$br" "$ahead" "$behind"
    done
    ;;

  help|-h|--help)
    sed -n '2,10p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    ;;

  *)
    echo "dev.sh: unknown command '$cmd' (run: bash scripts/dev.sh help)" >&2
    exit 2
    ;;
esac
