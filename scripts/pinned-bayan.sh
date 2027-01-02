#!/usr/bin/env bash
# Prints the path of the pinned bayan: the CLI built from the tip of `dev` (every commit there is a merge), cached by the content
# of its seed (bootstrap/bayan.c, bayan-rt.c, bayan-rt.h) in <main checkout>/.cache/bayan/<key>/, so a commit outside bootstrap/ reuses it. Gates and tooling run this binary, never the working tree's (spec 015 handoff,
# decision T2), so a broken compiler change cannot disable the gate meant to catch it. The compiler's own tests still use
# the working tree. A failed build exits 1 naming the commit and the build log; there is no fallback.
# Usage: pinned-bayan.sh
#   PINNED_BAYAN_REF    the ref to pin (default dev, or origin/dev when the clone has no local dev; CI's mutation run, checked out at the dev commit it measures, passes HEAD)
#   PINNED_BAYAN        tests only: the binary to print instead; it must be executable
#   BAYAN_PINNED_CACHE  optional host-shared cache directory (default <main checkout>/.cache/bayan)
set -euo pipefail

if [ -n "${PINNED_BAYAN:-}" ]; then
  [ -x "$PINNED_BAYAN" ] || { echo "pinned-bayan: PINNED_BAYAN=$PINNED_BAYAN is not an executable" >&2; exit 1; }
  echo "$PINNED_BAYAN"; exit 0
fi
ref="${PINNED_BAYAN_REF:-dev}"
# a clone made with --branch <x> has origin/dev but no local dev: the default then pins origin/dev; an explicit
# PINNED_BAYAN_REF is used as given
if [ -z "${PINNED_BAYAN_REF:-}" ] && ! git rev-parse -q --verify "dev^{commit}" > /dev/null; then ref=origin/dev; fi
sha="$(git rev-parse -q --verify "$ref^{commit}")" || { echo "pinned-bayan: no commit for '$ref'" >&2; exit 1; }
main="$(cd "$(git rev-parse --git-common-dir)/.." && pwd -P)"  # shared by every worktree of the repo
pdir="${BAYAN_PINNED_CACHE:-$main/.cache/bayan}"
# the key: the blob hashes of the three seed files at the commit, hashed together; the commit itself is not part of it
seed=""
for f in bayan.c bayan-rt.c bayan-rt.h; do
  b="$(git rev-parse -q --verify "$sha:bootstrap/$f")" || { echo "pinned-bayan: $sha ($ref) has no bootstrap/$f" >&2; exit 1; }
  seed="$seed$b "
done
# A machine with zig only (the wlt1 test host): zig's C compiler, without the checks it adds by default, at -O0 as
# scripts/stage1-cache.sh's stage0-opt.
cc=("${CC:-cc}"); opt=-O1
command -v "${cc[0]}" > /dev/null || ! command -v zig > /dev/null || { cc=(zig cc -fno-sanitize=undefined); opt=-O0; }
key="$(printf %s "${seed}${opt#-}" | git hash-object --stdin)"  # the stage-0 level is in the key: a build at another level misses
cache="$pdir/$key"
exe=bayan; case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) exe=bayan.exe ;; esac
# CACHEDIR.TAG marks the pinned cache as a disposable cache (worktree removal, backups skip it): written under a temporary
# name and moved into place, on every run, and never fatal.
tag="$pdir/CACHEDIR.TAG"
[ -f "$tag" ] || { mkdir -p "$(dirname "$tag")" && printf %s\\n "Signature: 8a477f597d28d172789f06886806bc55" "# This file is a cache directory tag created by pinned-bayan.sh." > "$tag.$$" && mv -f "$tag.$$" "$tag"; } 2>/dev/null || rm -f "$tag.$$" 2>/dev/null || true
touch -c "$cache" 2>/dev/null || true  # mark the pin used before anything else can rank it for eviction
if [ -e "$cache" ] && [ ! -x "$cache/bin/$exe" ]; then
  echo "pinned-bayan: $cache exists but holds no bin/$exe; remove it and rerun" >&2; exit 1
fi
if [ ! -x "$cache/bin/$exe" ]; then
  # Built from bootstrap/ read out of the commit with `git archive` (no clone, no checkout): the caller's tree, index and
  # worktrees are never touched. The compiler is the commit's bootstrap/bayan.c, built with the C compiler and the safe-mode
  # flags of bootstrap/README.md (no .NET); its version stamp comes from those seed contents, so the key names the seed.
  build="$pdir/.build-$key-$$"
  mkdir -p "$build/src" "$build/bin"
  trap 'rm -rf "$build"; exit 1' INT TERM
  log="$build/build.log"
  if ! { git archive "$sha" bootstrap | tar -x -C "$build/src" && "${cc[@]}" -std=c11 "$opt" -DBYN_NDEBUG -fwrapv -ffp-contract=off "$build/src/bootstrap/bayan.c" "$build/src/bootstrap/bayan-rt.c" -lm -o "$build/bin/$exe"; } > "$log" 2>&1; then
    echo "pinned-bayan: building bayan at $sha ($ref) failed; log: $log" >&2; exit 1
  fi
  rm -rf "$build/src"  # only bin/ is used (the version is stamped at build time); nothing reads the seed copy afterwards
  mkdir -p "$(dirname "$cache")"
  # A concurrent build of the same seed may have won: then mv nests ours inside the cache (exit 0), so drop it.
  mv "$build" "$cache" 2>/dev/null || true
  [ -d "$cache/$(basename "$build")" ] && rm -rf "${cache:?}/$(basename "$build")"
  [ -d "$build" ] && rm -rf "$build"
  [ -x "$cache/bin/$exe" ] || { echo "pinned-bayan: could not move $build to $cache" >&2; exit 1; }
  trap - INT TERM
  # Keep the 3 most recently used commits (never the one just built, nor any used within 2 hours: another run may be
  # executing it); other builds' leftovers go only once an hour old.
  touch "$cache"
  n=0
  for d in $(ls -t "$pdir"); do
    case "$d" in .*|CACHEDIR.TAG) continue ;; CACHEDIR.TAG.*) [ -n "$(find "$pdir/$d" -mmin -120)" ] || rm -f "$pdir/$d"; continue ;; esac
    n=$((n+1)); [ "$n" -le 3 ] || [ "$d" = "$key" ] || [ -n "$(find "$pdir/$d" -maxdepth 0 -mmin -120)" ] || rm -rf "${pdir:?}/$d"
  done
  find "$pdir" -maxdepth 1 -name '.build-*' -mmin +60 -exec rm -rf {} + 2>/dev/null || true
fi
touch -c "$cache"  # last-use order, which the eviction above follows
echo "$cache/bin/$exe"
