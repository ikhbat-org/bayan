#!/usr/bin/env bash
# The local stage-1 cache shared by scripts/bootstrap-build.sh --cache and scripts/test.sh: built compilers kept in
# <root>/tmp/stage1-cache/<key> (the 3 newest), keyed by `git rev-parse HEAD:<dir>` for src, bootstrap, lib and runtime plus an
# identity string the caller names (the C compiler, or the pinned bayan's path). bash 3.2.
#   stage1-cache.sh key <identity>   prints the key; exit 1 and no output when the tree is dirty under those directories or cannot be named
#   stage1-cache.sh get <key> <dest> copies the cached binary to <dest>; exit 1 on a miss
#   stage1-cache.sh put <key> <file> stores <file>; never fails the caller (exit 0)
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root" || exit 2
cdir="$root/tmp/stage1-cache"
case "${1:-}" in
  (key)
    [ $# = 2 ] || exit 2
    [ -z "$(git status --porcelain -- src bootstrap lib runtime 2>/dev/null)" ] || exit 1
    ids=""
    for d in src bootstrap lib runtime; do ids="$ids$(git rev-parse -q --verify "HEAD:$d" 2>/dev/null) "; done
    case "$ids" in (*"  "*|" "*) exit 1 ;; esac
    printf '%s\n%s\n%s\n' "$ids" "$2" "$(uname -sm)" | git hash-object --stdin ;;
  (get)
    [ $# = 3 ] && [ -n "$2" ] || exit 2
    [ -x "$cdir/$2/bin" ] && cp "$cdir/$2/bin" "$3" && { touch "$cdir/$2"; exit 0; }
    exit 1 ;;
  (put)
    [ $# = 3 ] && [ -n "$2" ] || exit 2
    tmpd=""
    # a failed store is no failure; a concurrent run of the same key may have stored it first
    mkdir -p "$cdir" && tmpd="$(mktemp -d "$cdir/.new.XXXXXX")" && cp "$3" "$tmpd/bin" && { [ -d "$cdir/$2" ] || mv "$tmpd" "$cdir/$2" 2>/dev/null || true; }
    [ -z "$tmpd" ] || rm -rf "$tmpd"
    n=0; for d in $(ls -t "$cdir" 2>/dev/null); do n=$((n+1)); [ $n -le 3 ] || rm -rf "${cdir:?}/$d"; done
    exit 0 ;;
  (*) echo "stage1-cache.sh: usage: key <identity> | get <key> <dest> | put <key> <file>" >&2; exit 2 ;;
esac
