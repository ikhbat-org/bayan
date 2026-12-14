#!/usr/bin/env bash
# what: Mac leftovers of the 2026-12-14 session (0.5.5 release work, specs 033/034 docs). Written 2026-12-14.
#   1. installed releases in ~/.local/opt/bayan-*-macos-arm64 older than the one ~/.local/bin/bayan links into.
#      Kept: the install bayan or bayan-lsp resolves into, any install whose X.Y.Z is not below the linked one's
#      (a new release or rc unpacked before the relink), names without a version, and any install a running
#      process uses (lsof). Refuses when bayan does not resolve into ~/.local/opt (a dev build, say).
#      SESSION1214_INSTALLS_ONLY=1 (test-only, set by session-2026-12-14.test.sh) stops after this step.
#   2. this session's branches, with safe branch removal from the dev checkout (git refuses a branch dev does not
#      hold; the dry run says which ones dev holds today).
#   3. the gate scratch directory /tmp/gate-fasan.* left by a sanitizer gate run, unless a process uses it.
# Worktrees are not handled here: scripts/cleanup/merged-worktree-backlog.sh removes merged ones.
# usage: bash scripts/cleanup/session-2026-12-14.sh [--execute|-e]
#   Dry run by default. Exit 1 when --execute was passed and a step was refused or failed.
set -euo pipefail
shopt -s nullglob

execute=0
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
failed=0
repo="$(cd "$(dirname "$0")/../.." && pwd -P)"

# in_use DIR: a process has a cwd, executable or open file under DIR. lsof exits 1 both for "no user" and for an
# error, so any message on stderr (or lsof missing) also counts as in use.
in_use() {
  local out err
  command -v lsof >/dev/null 2>&1 || return 0
  err=$(lsof -t +D "$1" 2>&1 >/dev/null || true)
  out=$(lsof -t +D "$1" 2>/dev/null || true)
  [ -n "$out" ] && return 0
  [ -n "$err" ] && return 0
  return 1
}

# base X.Y.Z of a version (drops a -rc1 or -dev suffix); empty when it is not one.
basever() { printf '%s' "$1" | sed -n 's/^\([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\).*/\1/p'; }

remove() {
  if rm -rf -- "$1"; then printf 'removed %s\n' "$1"
  else printf 'failed: %s. Left as is.\n' "$1"; failed=1; fi
}

echo "== 1. old installs"
opt="$HOME/.local/opt"
installdir() { local t; t=$(realpath "$HOME/.local/bin/$1" 2>/dev/null) || return 0; dirname "$t"; }
live=$(installdir bayan); lsp=$(installdir bayan-lsp)
livever=$(basename "${live:-x}"); livever=${livever#bayan-}; livever=${livever%-macos-arm64}; livebase=$(basever "$livever")
if [ -z "$live" ] || [ ! -d "$live" ] || [ "$(dirname "$live")" != "$(realpath "$opt" 2>/dev/null)" ] || [ -z "$livebase" ]; then
  printf 'refuse: ~/.local/bin/bayan does not resolve into an installed release in %s; installs left alone.\n' "$opt"; failed=1
else
  any=0
  for p in "$opt"/bayan-*-macos-arm64; do
    any=1
    if [ -L "$p" ] || [ ! -d "$p" ]; then printf 'keep:  %s (not a plain directory)\n' "$p"; continue; fi
    rp=$(realpath "$p")
    if [ "$rp" = "$live" ] || [ "$rp" = "$lsp" ]; then printf 'keep:  %s (linked from ~/.local/bin)\n' "$p"; continue; fi
    v=$(basename "$p"); v=${v#bayan-}; v=${v%-macos-arm64}
    vbase=$(basever "$v")
    if [ -z "$vbase" ]; then printf 'keep:  %s (no version in its name)\n' "$p"; continue; fi
    newest=$(printf '%s\n%s\n' "$vbase" "$livebase" | sort -V | tail -1)
    if [ "$vbase" = "$livebase" ] || [ "$newest" = "$vbase" ]; then
      printf 'keep:  %s (not older than the linked %s)\n' "$p" "$livever"; continue
    fi
    if in_use "$p"; then printf 'keep:  %s (in use)\n' "$p"; continue; fi
    if [ $execute = 1 ]; then remove "$p"
    else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
  done
  [ $any = 1 ] || printf 'skip:  no installs in %s\n' "$opt"
fi

if [ "${SESSION1214_INSTALLS_ONLY:-}" = 1 ]; then  # test-only: session-2026-12-14.test.sh stops here
  if [ $execute = 1 ] && [ $failed = 1 ]; then exit 1; fi
  exit 0
fi

echo "== 2. session branches (safe removal from the dev checkout)"
devwt=$(git -C "$repo" worktree list --porcelain | awk '/^worktree /{w=substr($0,10)} /^branch refs\/heads\/dev$/{print w}')
if [ -z "$devwt" ] || [ ! -d "$devwt" ]; then
  printf 'refuse: no worktree has dev checked out; branches left alone.\n'; failed=1
else
  for b in land/list-remove fix/lsan-ide-streams-row fix/styleenv-test-tempdir fix/nightly-modes-case-env \
           docs/session-2026-12-14 docs/session-2026-12-14-c docs/session-2026-12-14-d docs/session-2026-12-14-e \
           docs/session-2026-12-14-f docs/session-2026-12-14-g docs/session-2026-12-14-h \
           land/batch-1213b fix/l043-seed-202651; do
    if ! git -C "$devwt" rev-parse --verify --quiet "refs/heads/$b" >/dev/null; then
      printf 'skip:  branch %s no longer exists\n' "$b"; continue
    fi
    if [ $execute = 1 ]; then
      git -C "$devwt" branch -d "$b" || { printf '  refused (dev does not hold it yet). Left alone.\n'; failed=1; }
    elif git -C "$devwt" merge-base --is-ancestor "$b" dev; then printf 'would delete branch %s\n' "$b"
    else printf 'would keep branch %s (dev does not hold it yet; git would refuse)\n' "$b"; fi
  done
fi

echo "== 3. /tmp gate scratch"
found=0
for p in /tmp/gate-fasan.*; do
  [ -d "$p" ] && [ ! -L "$p" ] || continue
  found=1
  if in_use "$p"; then printf 'keep:  %s (in use)\n' "$p"; continue; fi
  if [ $execute = 1 ]; then remove "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done
[ $found = 1 ] || printf 'skip:  no /tmp/gate-fasan.* left\n'

echo "== remaining"
for p in "$opt"/bayan-*-macos-arm64; do printf '%s\n' "$p"; done
if [ $execute = 1 ] && [ $failed = 1 ]; then exit 1; fi
exit 0
