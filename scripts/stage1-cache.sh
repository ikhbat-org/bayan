#!/usr/bin/env bash
# The unified cross-worktree stage-1 cache shared by scripts/bootstrap-build.sh --cache, scripts/dev.sh, and scripts/test.sh
# (Spec 039 R13, R14). Built compilers live under <git-common-dir>/../.cache/stage1/<key> (the 6 newest, 2-hour active grace,
# CACHEDIR.TAG), keyed by `git rev-parse HEAD:<dir>` for src, bootstrap, lib and runtime plus the canonical toolchain identity
# (stage-0 C compiler + optimization flag, stage-1 C compiler / zig version) and `uname -sm`. bash 3.2.
#   stage1-cache.sh dir                      prints the shared cache directory
#   stage1-cache.sh stage0-opt [<cc...>]     prints the stage-0 optimization flag (-O0 for zig cc, -O1 for host cc)
#   stage1-cache.sh identity                 prints the canonical toolchain identity string
#   stage1-cache.sh key [<identity>]         prints the key (canonical identity when omitted); exit 1 when tree is dirty
#   stage1-cache.sh get <key> <dest>         copies the cached binary to <dest>; exit 1 on a miss
#   stage1-cache.sh put <key> <file>         stores <file>; never fails the caller (exit 0)
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root" || exit 2

common_dir="$(git rev-parse --git-common-dir 2>/dev/null || true)"
if [ -n "$common_dir" ]; then
  main="$(cd "$common_dir/.." && pwd)"
else
  main="$root"
fi
cdir="${BAYAN_STAGE1_CACHE:-$main/.cache/stage1}"

# Stage-0 compiler selection matching scripts/bootstrap-build.sh.
resolve_s0_cc() {
  local exe=""
  case "$(uname -s)" in (MINGW*|MSYS*|CYGWIN*) exe=.exe ;; esac
  if [ -n "${CC:-}" ]; then s0_cc=($CC)
  elif [ -z "$exe" ] && command -v cc >/dev/null 2>&1; then s0_cc=(cc)
  elif command -v zig >/dev/null 2>&1; then s0_cc=(zig cc)
  elif command -v cc >/dev/null 2>&1; then s0_cc=(cc)
  else s0_cc=(none)
  fi
  local ccname="${s0_cc[0]##*/}"
  ccname="$(printf '%s' "${ccname##*\\}" | tr 'A-Z' 'a-z')"
  case "${ccname%.exe}" in (zig) s0_cc+=(-mcpu=baseline) ;; esac
}

stage0_opt_for() {
  if [ -n "${BOOTSTRAP_STAGE0_OPT:-}" ]; then
    echo "$BOOTSTRAP_STAGE0_OPT"
    return
  fi
  local first="${1:-}"
  if [ -z "$first" ]; then
    resolve_s0_cc
    first="${s0_cc[0]}"
  fi
  local ccname="${first##*/}"
  ccname="$(printf '%s' "${ccname##*\\}" | tr 'A-Z' 'a-z')"
  # Spec 039 R14: zig cc compiles bootstrap/bayan.c ~5x faster at -O0 than -O1 with lower total stage-0+1 wall time.
  case "${ccname%.exe}" in
    (zig) echo "-O0" ;;
    (*)   echo "-O1" ;;
  esac
}

# Stage-1 C compiler identity matching src/driver/cc.byn ($BAYAN_CC, else zig, else cc/clang/gcc).
s1_cc_identity() {
  local n
  if [ -n "${BAYAN_CC:-}" ]; then echo "BAYAN_CC=$BAYAN_CC $($BAYAN_CC --version 2>&1 | head -n 1)"; return; fi
  if command -v zig >/dev/null 2>&1; then echo "zig $(zig version 2>&1 | head -n 1)"; return; fi
  for n in cc clang gcc; do
    if command -v "$n" >/dev/null 2>&1; then echo "$n $("$n" --version 2>&1 | head -n 1)"; return; fi
  done
  echo none
}

canonical_identity() {
  resolve_s0_cc
  local opt s0v s1id
  opt="$(stage0_opt_for "${s0_cc[0]}")"
  if [ "${s0_cc[0]}" = none ]; then s0v=none
  else s0v="$("${s0_cc[@]}" --version 2>&1 | head -n 1)"; fi
  s1id="$(s1_cc_identity)"
  printf 's0=%s stage0%s s0v=%s s1=%s' "${s0_cc[*]}" "$opt" "$s0v" "$s1id"
}

write_tag() {
  local tag="$cdir/CACHEDIR.TAG"
  [ -f "$tag" ] || {
    mkdir -p "$cdir" \
      && printf '%s\n' "Signature: 8a477f597d28d172789f06886806bc55" "# This file is a cache directory tag created by stage1-cache.sh." > "$tag.$$" \
      && mv -f "$tag.$$" "$tag"
  } 2>/dev/null || rm -f "$tag.$$" 2>/dev/null || true
}

case "${1:-}" in
  (dir)
    echo "$cdir" ;;
  (stage0-opt)
    shift
    stage0_opt_for "${1:-}" ;;
  (identity)
    canonical_identity
    echo ;;
  (key)
    [ $# -le 2 ] || exit 2
    [ -z "$(git status --porcelain -- src bootstrap lib runtime 2>/dev/null)" ] || exit 1
    ids=""
    for d in src bootstrap lib runtime; do ids="$ids$(git rev-parse -q --verify "HEAD:$d" 2>/dev/null) "; done
    case "$ids" in (*"  "*|" "*) exit 1 ;; esac
    id="${2:-$(canonical_identity)}"
    printf '%s\n%s\n%s\n' "$ids" "$id" "$(uname -sm)" | git hash-object --stdin ;;
  (get)
    [ $# = 3 ] && [ -n "$2" ] || exit 2
    write_tag
    if [ -x "$cdir/$2/bin" ] && cp "$cdir/$2/bin" "$3"; then
      touch -c "$cdir/$2" 2>/dev/null || true
      exit 0
    fi
    exit 1 ;;
  (put)
    [ $# = 3 ] && [ -n "$2" ] || exit 2
    tmpd=""
    write_tag
    # a failed store is no failure; a concurrent run of the same key may have stored it first
    mkdir -p "$cdir" && tmpd="$(mktemp -d "$cdir/.new.XXXXXX")" && cp "$3" "$tmpd/bin" && { [ -d "$cdir/$2" ] || mv "$tmpd" "$cdir/$2" 2>/dev/null || true; }
    [ -z "$tmpd" ] || rm -rf "$tmpd"
    touch -c "$cdir/$2" 2>/dev/null || true
    # Keep 6 newest entries across worktrees, with 2-hour active grace matching pinned-bayan.sh (Spec 039 R13).
    n=0
    for d in $(ls -t "$cdir" 2>/dev/null); do
      case "$d" in
        (.*|CACHEDIR.TAG) continue ;;
        (CACHEDIR.TAG.*) [ -n "$(find "$cdir/$d" -maxdepth 0 -mmin -120 2>/dev/null)" ] || rm -f "$cdir/$d"; continue ;;
      esac
      n=$((n+1))
      [ "$n" -le 6 ] || [ "$d" = "$2" ] || [ -n "$(find "$cdir/$d" -maxdepth 0 -mmin -120 2>/dev/null)" ] || rm -rf "${cdir:?}/$d"
    done
    find "$cdir" -maxdepth 1 -name '.new.*' -mmin +60 -exec rm -rf {} + 2>/dev/null || true
    exit 0 ;;
  (*) echo "stage1-cache.sh: usage: dir | stage0-opt [<cc...>] | identity | key [<identity>] | get <key> <dest> | put <key> <file>" >&2; exit 2 ;;
esac
